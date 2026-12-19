#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "internal.h"
#include <nautilite/nautilite.h>

int create_cgroup(struct nautilite_cgroup* cg) {
    const int length =
        snprintf(cg->path, sizeof(cg->path), "/sys/fs/cgroup/nautilite/container-%d", getpid());
    if (length < 0) {
        return -1;
    }
    if ((size_t)length >= sizeof(cg->path)) {
        errno = ENAMETOOLONG;
        return -1;
    }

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

enum { VALUE_SIZE = 64 };

static int write_control_file(int dir_fd, const char* name, int length, const char* value) {
    if (length < 0) {
        return -1;
    }
    if (length >= VALUE_SIZE) {
        errno = EOVERFLOW;
        return -1;
    }
    const int fd = openat(dir_fd, name, O_WRONLY | O_CLOEXEC);
    if (fd == -1) {
        return -1;
    }

    const size_t len = (size_t)length;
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

int configure_cgroup(const struct nautilite_cgroup* cg, const struct nautilite_limits* limits) {
    char value[VALUE_SIZE];

    if (limits->ram_size_max != 0) {
        const int length = snprintf(value, sizeof(value), "%" PRIu64, limits->ram_size_max);
        if (write_control_file(cg->fd, "memory.max", length, value) == -1) {
            return -1;
        }
    }

    if (limits->pids_max != 0) {
        const int length = snprintf(value, sizeof(value), "%d", limits->pids_max);
        if (write_control_file(cg->fd, "pids.max", length, value) == -1) {
            return -1;
        }
    }

    if (limits->cpu_percent != 0) {
        const uint64_t quota = (uint64_t)limits->cpu_percent * 1000;
        const int length = snprintf(value, sizeof(value), "%" PRIu64 " 100000", quota);

        if (write_control_file(cg->fd, "cpu.max", length, value) == -1) {
            return -1;
        }
    }

    return 0;
}

static int remove_cgroup(const struct nautilite_cgroup* cg) {
    if (rmdir(cg->path) == 0) {
        return 0;
    }
    if (errno != EBUSY) {
        return -1;
    }

    // Descendants may outlive the command without a PID namespace.
    if (write_control_file(cg->fd, "cgroup.kill", 1, "1") == -1) {
        return -1;
    }
    const struct timespec delay = {.tv_nsec = 10000000};
    for (int attempt = 0; attempt < 100; ++attempt) {
        nanosleep(&delay, NULL);
        if (rmdir(cg->path) == 0) {
            return 0;
        }
        if (errno != EBUSY) {
            return -1;
        }
    }
    return -1;
}

int destroy_cgroup(struct nautilite_cgroup* cg) {
    const int rc = remove_cgroup(cg);
    const int error = errno;
    const int closed = cg->fd >= 0 ? close(cg->fd) : 0;
    cg->fd = -1;
    if (rc == -1) {
        errno = error;
        return -1;
    }
    return closed;
}
