#include <errno.h>
#include <grp.h>
#include <linux/capability.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "internal.h"

static int failed(struct child_error* report, const char* operation) {
    const int error = errno;
    (void)snprintf(report->detail, sizeof(report->detail), "%s", operation);
    errno = error;
    return -1;
}

static int drop_bounding_set(struct __user_cap_header_struct* header, struct child_error* report) {
    struct __user_cap_data_struct caps[2] = {0};
    if (syscall(SYS_capget, header, caps) == -1) {
        return failed(report, "capget");
    }
    // Ordinary callers cannot change the bounding set.
    if (geteuid() != 0 && !(caps[0].effective & (1U << CAP_SETPCAP))) {
        return 0;
    }

    for (int cap = 0;; ++cap) {
        if (prctl(PR_CAPBSET_READ, cap, 0, 0, 0) == -1) {
            if (errno == EINVAL && cap > CAP_SETPCAP) {
                return 0;
            }
            return failed(report, "PR_CAPBSET_READ");
        }
        if (prctl(PR_CAPBSET_DROP, cap, 0, 0, 0) == -1) {
            return failed(report, "PR_CAPBSET_DROP");
        }
    }
}

int setup_security(const struct nautilite_security* security, struct child_error* report) {
    const uid_t uid = security->set_identity ? security->uid : getuid();
    const gid_t gid = security->set_identity ? security->gid : getgid();
    if (!uid || !gid || uid == (uid_t)-1 || gid == (gid_t)-1) {
        errno = EINVAL;
        return failed(report, "require non-root uid and gid");
    }

    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == -1) {
        return failed(report, "PR_SET_NO_NEW_PRIVS");
    }

    struct __user_cap_header_struct header = {.version = _LINUX_CAPABILITY_VERSION_3};
    if (drop_bounding_set(&header, report) == -1) {
        return -1;
    }
    if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) == -1) {
        return failed(report, "PR_CAP_AMBIENT_CLEAR_ALL");
    }

    if ((geteuid() == 0 || uid != geteuid() || gid != getegid() || uid != getuid() ||
         gid != getgid()) &&
        setgroups(0, NULL) == -1) {
        return failed(report, "setgroups");
    }
    if (setresgid(gid, gid, gid) == -1) {
        return failed(report, "setresgid");
    }
    if (setresuid(uid, uid, uid) == -1) {
        return failed(report, "setresuid");
    }
    const struct __user_cap_data_struct empty[2] = {0};
    if (syscall(SYS_capset, &header, empty) == -1) {
        return failed(report, "capset");
    }
    return 0;
}
