#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include <nautilite/nautilite.h>
#include "internal.h"

int create_cgroup(struct nautilite_cgroup *cg) {
    snprintf(cg->path, sizeof(cg->path),
         "/sys/fs/cgroup/nautilite/container-%d", getpid());

    if (mkdir(cg->path, 0755) == -1) {
        return -1;
    }
    cg->fd = open(cg->path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (cg->fd == -1) {
        const int saved_errno = errno;
        rmdir(cg->path);
        errno = saved_errno;
        return -1;
    }

    return 0;
}

static int write_control_file(int dirfd, const char* name, const char* value) {
    const int fd = openat(dirfd, name, O_WRONLY | O_CLOEXEC);
    if (fd == -1)
        return -1;

    const size_t len = strlen(value);
    ssize_t written;
    do {
        written = write(fd, value, len);
    } while (written == -1 && errno == EINTR);

    if (written == -1 || (size_t)written != len) {
        const int saved_errno = written == -1 ? errno : EIO;
        close(fd);
        errno = saved_errno;
        return -1;
    }
    return close(fd);
}

int configure_cgroup(const struct nautilite_cgroup *cg, const struct nautilite_limits *limits) {
    return 0;
}

int destroy_cgroup(struct nautilite_cgroup *cg) {
    int saved_errno = 0;
    if (cg->fd >= 0 && close(cg->fd) == -1)
        saved_errno = errno;
    cg->fd = -1;

    const int rc = rmdir(cg->path);
    if (saved_errno != 0) {
        errno = saved_errno;
        return -1;
    }
    return rc;
}
