/* Adapter for ios-linuxkit 628e71ded1f042e9ec34fe3adab828f1d767654d. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include "fs/poll.h"
#include <unistd.h>
#include "fs/dev.h"
#include "fs/devices.h"
#include "fs/dyndev.h"
#include "fs/real.h"
#include "kernel/errno.h"

static const struct {
    const char *guest;
    const char *host;
} devices[] = {
    {"/dev/ttyBCM", "/dev/mi8-gnss-raw"},
    {"/dev/bbd_control", "/dev/mi8-gnss-control"},
    {"/dev/mi8-gnss-standby", "/dev/mi8-gnss-standby"},
};

#define FIRST_MINOR 16
#define DEVICE_COUNT (sizeof(devices) / sizeof(devices[0]))

dev_t_ mi8_gnss_devnum(const char *path)
{
    for (unsigned i = 0; i < DEVICE_COUNT; ++i)
        if (!strcmp(path, devices[i].guest))
            return dev_make(DYN_DEV_MAJOR, FIRST_MINOR + i);
    return 0;
}

static struct fd_ops gnss_raw_ops, gnss_control_ops;

static ssize_t gnss_control_write(struct fd *fd, const void *data, size_t size)
{
    ssize_t result = realfs_fdops.write(fd, data, size);
    const char *path = getenv("MI8_GNSS_READY_PATH");
    if (!path || result < 0 || (size_t)result != size) return result;
    if (size >= 9 && !memcmp(data, "ESW:READY", 9)) {
        int marker = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (marker >= 0) close(marker);
        else if (errno != EEXIST) perror("mi8gnss-device: readiness marker");
    } else if ((size >= 12 && !memcmp(data, "ESW:NOTREADY", 12)) ||
               (size >= 11 && !memcmp(data, "ESW:CRASHED", 11))) {
        unlink(path);
    }
    return result;
}


bool mi8_gnss_raw_fd(struct fd *fd)
{
    return fd->ops == &gnss_raw_ops;
}

static int gnss_raw_poll(struct fd *fd)
{
    int bytes = 0;
    int events = fd->flags & (O_RDWR_ | O_WRONLY_) ? POLL_WRITE : 0;
    if (!(fd->flags & O_WRONLY_)) {
        if (ioctl(fd->real_fd, FIONREAD, &bytes) < 0) return POLL_ERR;
        if (bytes > 0) events |= POLL_READ;
    }
    return events;
}

static int gnss_open(int major, int minor, struct fd *fd)
{
    unsigned i = minor - FIRST_MINOR;
    if (major != DYN_DEV_MAJOR || i >= DEVICE_COUNT)
        return _ENODEV;

    int flags = O_CLOEXEC | O_NOFOLLOW;
    if (fd->flags & O_RDWR_) flags |= O_RDWR;
    else if (fd->flags & O_WRONLY_) flags |= O_WRONLY;
    else flags |= O_RDONLY;
    if (fd->flags & O_NONBLOCK_) flags |= O_NONBLOCK;

    int host = open(devices[i].host, flags);
    int status = host < 0 ? errno_map() : 0;
    fprintf(stderr, "mi8gnss-device: %s flags=%x open=%d\n", devices[i].host, flags, status);
    if (host < 0) {
        fd->ops = &realfs_fdops;
        return status;
    }
    struct stat info;
    if (fstat(host, &info) < 0) {
        int error = errno_map();
        close(host);
        return error;
    }
    if (!S_ISCHR(info.st_mode)) {
        close(host);
        return _ENODEV;
    }

    /* The initial descriptor is the guest root's device placeholder. */
    close(fd->real_fd);
    fd->real_fd = host;
    /* Includes the realfs poll callback, so epoll uses a real host fd. */
    fd->ops = i == 0 ? &gnss_raw_ops : i == 1 ? &gnss_control_ops : &realfs_fdops;
    return 0;
}

static struct dev_ops gnss_device = { .open = gnss_open };

int mi8_gnss_register_devices(void)
{
    gnss_raw_ops = realfs_fdops;
    gnss_raw_ops.poll = gnss_raw_poll;
    gnss_control_ops = realfs_fdops;
    gnss_control_ops.write = gnss_control_write;
    for (unsigned i = 0; i < DEVICE_COUNT; ++i) {
        int result = dyn_dev_register(&gnss_device, DEV_CHAR, DYN_DEV_MAJOR,
                                      FIRST_MINOR + i);
        if (result < 0) return result;
    }
    return 0;
}
