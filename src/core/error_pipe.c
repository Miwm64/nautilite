#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <unistd.h>

#include "internal.h"

struct child_error {
    enum nautilite_failure stage;
    int error;
};

_Static_assert(sizeof(struct child_error) <= PIPE_BUF, "child error must fit in one atomic write");

_Noreturn void child_fail(int fd, enum nautilite_failure stage, int error) {
    const struct child_error report = {stage, error};
    while (write(fd, &report, sizeof(report)) == -1 && errno == EINTR) {
    }
    _exit(EXIT_FAILURE);
}

int read_child_error(int fd, enum nautilite_failure* stage) {
    struct child_error report;
    size_t used = 0;
    while (used < sizeof(report)) {
        const ssize_t n = read(fd, (char*)&report + used, sizeof(report) - used);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0) {
            if (used == 0)
                return 0; // Successful exec closes the pipe.
            errno = EIO;
            return -1;
        }
        used += (size_t)n;
    }
    *stage = report.stage;
    errno = report.error;
    return -1;
}
