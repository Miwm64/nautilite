#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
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

int configure_cgroup(const struct nautilite_cgroup *cg,  const struct nautilite_limits *limits) {
    char value[64];

    if (limits->ram_size_max != 0) {
        snprintf(value, sizeof(value), "%" PRIu64, limits->ram_size_max);
        if (write_control_file(cg->fd, "memory.max", value) == -1) {
            return -1;
        }
    }

    if (limits->pids_max != 0) {
        snprintf(value, sizeof(value), "%d", limits->pids_max);
        if (write_control_file(cg->fd, "pids.max", value) == -1) {
            return -1;
        }
    }

    if (limits->cpu_percent != 0) {
        const uint64_t quota = (uint64_t)limits->cpu_percent * 1000;
        snprintf(value, sizeof(value), "%" PRIu64 " 100000", quota);

        if (write_control_file(cg->fd, "cpu.max", value) == -1) {
            return -1;
        }
    }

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
