#include "events.h"
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static void serve(int events, int client, const char *page, size_t length)
{
    char request[4096] = {0};
    size_t used = 0;
    struct timeval timeout = {3, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    while (used < sizeof(request) - 1 && !strstr(request, "\r\n\r\n")) {
        ssize_t n = read(client, request + used, sizeof(request) - used - 1);
        if (n <= 0) return;
        used += n;
    }
    if (!strncmp(request, "GET /status ", 12)) {
        static unsigned seen;
        unsigned char data[2];
        for (int i = 0; i < 128; i++) {
            ssize_t n = recv(events, data, sizeof(data), MSG_DONTWAIT);
            if (n < 0) break;
            if (n == 1 && data[0] > 0 && data[0] < WG_END)
                seen |= 1u << data[0];
        }
        dprintf(client, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                "Cache-Control: no-store\r\nConnection: close\r\n\r\n%u\n", seen);
        return;
    }
    if (strncmp(request, "GET / ", 6) && strncmp(request, "GET /?api=webgl ", 16)
        && strncmp(request, "GET /?api=webgl2 ", 17)) {
        dprintf(client, "HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
        return;
    }
    dprintf(client, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
            "Cache-Control: no-store\r\nConnection: close\r\nContent-Length: %zu\r\n\r\n", length);
    while (length) {
        ssize_t n = write(client, page, length);
        if (n <= 0) return;
        page += n;
        length -= n;
    }
}

int main(void)
{
    static char page[32768];
    FILE *input = fopen("/redwood/bin/webgl-probe.html", "rb");
    if (!input) return 1;
    size_t length = fread(page, 1, sizeof(page), input);
    int ok = length && feof(input) && !ferror(input);
    fclose(input);
    if (!ok) return 2;
    signal(SIGPIPE, SIG_IGN);
    int server = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8765);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (server < 0 || bind(server, (struct sockaddr *)&addr, sizeof(addr)) || listen(server, 4)) {
        perror("webgl-probe bind/listen");
        return 3;
    }
    int events = socket(AF_INET, SOCK_DGRAM, 0);
    if (events < 0 || bind(events, (struct sockaddr *)&addr, sizeof(addr))) {
        perror("webgl-probe event socket");
        return 5;
    }
    fprintf(stderr, "webgl-probe: loopback ready\n");
    for (;;) {
        int client = accept(server, NULL, NULL);
        if (client < 0) return 4;
        serve(events, client, page, length);
        close(client);
    }
}
