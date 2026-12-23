/* Persist only numeric USB transitions; no serial numbers or pairing traffic. */
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <signal.h>
#include <string.h>

/* Report counts only. Never copy host requests, serials or pair records. */
static void previous_mux(void)
{
    int fd = open("/var/tmp/usbmux.log", O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    struct stat st;
    if (fd < 0) {
        perror("mi8usb-history");
        return;
    }
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_nlink != 1) {
        close(fd);
        return;
    }
    if (st.st_size > 262144)
        lseek(fd, -262144, SEEK_END);
    FILE *f = fdopen(fd, "r");
    if (!f) {
        close(fd);
        return;
    }
    char line[1024];
    unsigned opens=0, refused=0, service=0, resets=0, other=0, versions=0;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "the computer's usbmux, version")) versions++;
        if (!strstr(line, "-> 62078 ")) continue;
        if (strstr(line, " open")) opens++;
        else if (strstr(line, " refused")) refused++;
        else if (strstr(line, "the service closed it")) service++;
        else if (strstr(line, "reset by the computer")) resets++;
        else other++;
    }
    fclose(f);
    fprintf(stderr, "mi8usb-history: versions=%u open=%u refused=%u service_closed=%u host_reset=%u other=%u\n",
            versions, opens, refused, service, resets, other);
}

/* Numeric status only. No commands, identifiers, logs or network listener on Wi-Fi. */
static int local_status(void)
{
    struct sockaddr_in addr = { .sin_len = sizeof(addr), .sin_family = AF_INET,
        .sin_port = htons(8766), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) return -1;
    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) || listen(server, 2) ||
        fcntl(server, F_SETFL, O_NONBLOCK) < 0) {
        close(server);
        return -1;
    }
    return server;
}

int main(void)
{
    int last = -999, fd = -1;
    signal(SIGPIPE, SIG_IGN);
    previous_mux();
    int server = local_status();
    for (;;) {
        int stage;
        size_t n = sizeof(stage);
        if (sysctlbyname("kern.mi8_usb_stage", &stage, &n, NULL, 0) || n != sizeof(stage))
            return 1;
        int client = server < 0 ? -1 : accept(server, NULL, NULL);
        if (client >= 0) {
            char request[1024];
            struct timeval timeout = { .tv_usec = 150000 };
            if (setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
                recv(client, request, sizeof(request), 0) > 0)
                dprintf(client, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                        "Cache-Control: no-store\r\nConnection: close\r\n\r\nMi 8 USB stage = %d\n", stage);
            close(client);
        }
        if (stage != last) {
            if (fd < 0)
                fd = open("/private/var/log/mi8-usb.log", O_RDWR | O_APPEND | O_CREAT | O_NOFOLLOW, 0600);
            struct stat st;
            if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_nlink != 1) {
                perror("mi8usb-status: open");
                return 1;
            }
            if (last == -999) {
                char data[1025];
                off_t start = st.st_size > 1024 ? st.st_size - 1024 : 0;
                ssize_t got = pread(fd, data, 1024, start);
                if (got >= 0) {
                    data[got] = 0;
                    for (char *p = data; *p;) {
                        long long when;
                        int old;
                        if (sscanf(p, "%lld stage=%d", &when, &old) == 2)
                            fprintf(stderr, "mi8usb-status: previous %lld stage=%d\n", when, old);
                        while (*p && *p++ != '\n') {}
                    }
                }
            }
            fprintf(stderr, "mi8usb-status: current stage=%d\n", stage);
            if (st.st_size >= 1024 * 1024)
                return 0;
            if (dprintf(fd, "%lld stage=%d\n", (long long)time(NULL), stage) < 0 || fsync(fd))
                return 1;
            last = stage;
        }
        usleep(250000);
    }
}
