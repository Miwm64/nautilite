#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "internal.h"

_Static_assert(sizeof(struct child_error) <= PIPE_BUF, "child error must fit in one atomic write");

_Noreturn void child_fail(int fd, struct child_error report) {
    while (write(fd, &report, sizeof(report)) == -1 && errno == EINTR) {
    }
    _exit(EXIT_FAILURE);
}

int read_child_report(int fd, int* status, struct nautilite_result* result) {
    struct child_error report;
    size_t used = 0;
    while (used < sizeof(report)) {
        const ssize_t n = read(fd, (char*)&report + used, sizeof(report) - used);
        if (n == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            if (used == 0) {
                return 0;
            }
            errno = EIO;
            return -1;
        }
        used += (size_t)n;
    }
    if (report.stage == NAUTILITE_NONE) {
        *status = report.status;
        return 0;
    }
    result->failure = report.stage;
    memcpy(result->detail, report.detail, sizeof(result->detail));
    errno = report.error;
    return -1;
}
