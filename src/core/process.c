#include <errno.h>
#include <inttypes.h>
#include <linux/sched.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include "internal.h"

static uint64_t namespace_flags(const struct nautilite_namespaces* ns);

pid_t create_process(const struct nautilite_namespaces* ns, int cgroup_fd) {
    struct clone_args args = {
        .flags = namespace_flags(ns),
        .exit_signal = SIGCHLD
    };
    if (cgroup_fd >= 0) {
        args.flags |= CLONE_INTO_CGROUP;
        args.cgroup = (uint64_t)cgroup_fd;
    }

    const long res = syscall(SYS_clone3, &args, sizeof(args));

    return (pid_t)res;
}

int wait_process(pid_t pid, int* status) {
    while (true) {
        const pid_t res = waitpid(pid, status, 0);
        if (res == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        return 0;
    }
}


static uint64_t namespace_flags(const struct nautilite_namespaces* ns) {
    uint64_t flags = 0;

    if (ns->pid) {
        flags |= CLONE_NEWPID;
    }
    if (ns->uts) {
        flags |= CLONE_NEWUTS;
    }
    if (ns->net) {
        flags |= CLONE_NEWNET;
    }
    if (ns->mnt) {
        flags |= CLONE_NEWNS;
    }

    return flags;
}
