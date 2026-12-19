#include <errno.h>
#include <grp.h>
#include <stdio.h>
#include <unistd.h>

#include "internal.h"

static int failed(struct child_error* report, const char* operation) {
    const int error = errno;
    snprintf(report->detail, sizeof(report->detail), "%s", operation);
    errno = error;
    return -1;
}

int setup_security(const struct nautilite_security* security, struct child_error* report) {
    const uid_t uid = security->set_identity ? security->uid : getuid();
    const gid_t gid = security->set_identity ? security->gid : getgid();
    if (!uid || !gid || uid == (uid_t)-1 || gid == (gid_t)-1) {
        errno = EINVAL;
        return failed(report, "require non-root uid and gid");
    }

    if ((geteuid() == 0 || uid != geteuid() || gid != getegid() || uid != getuid() ||
         gid != getgid()) &&
        setgroups(0, NULL) == -1)
        return failed(report, "setgroups");
    if (setresgid(gid, gid, gid) == -1)
        return failed(report, "setresgid");
    if (setresuid(uid, uid, uid) == -1)
        return failed(report, "setresuid");
    return 0;
}
