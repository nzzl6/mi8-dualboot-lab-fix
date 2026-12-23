#pragma once
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>

enum WebGLEvent {
    WG_DEVICE = 1, WG_NO_DEVICE, WG_ANGLE_SET, WG_ANGLE_FAMILY,
    WG_MSL_OK, WG_MSL_FAILED, WG_REGISTRATION_EXCEPTION, WG_END
};

static inline void webglEvent(enum WebGLEvent event)
{
    int saved = errno;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd >= 0) {
        struct sockaddr_in address = {0};
        address.sin_family = AF_INET;
        address.sin_port = htons(8765);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        unsigned char code = event;
        sendto(fd, &code, 1, MSG_DONTWAIT, (struct sockaddr *)&address, sizeof(address));
        close(fd);
    }
    errno = saved;
}
