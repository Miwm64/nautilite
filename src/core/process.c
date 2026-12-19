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
    struct clone_args args = {.flags = namespace_flags(ns), .exit_signal = SIGCHLD};
    if (cgroup_fd >= 0) {
        args.flags |= CLONE_INTO_CGROUP;
        args.cgroup = (uint64_t)cgroup_fd;
    }

    const long res = syscall(SYS_clone3, &args, sizeof(args));

    return (pid_t)res;
}

static const int signals[] = {SIGHUP, SIGINT, SIGQUIT, SIGTERM, SIGCHLD};

static void signal_handler(int signo) {
    (void)signo;
}

static void restore_signals(const struct supervision* state, size_t count) {
    const int error = errno;
    while (count > 0) {
        --count;
        sigaction(signals[count], &state->saved[count], NULL);
    }
    sigprocmask(SIG_SETMASK, &state->original, NULL);
    errno = error;
}

void end_supervision(const struct supervision* state) {
    restore_signals(state, sizeof(signals) / sizeof(signals[0]));
}

int begin_supervision(struct supervision* state) {
    sigemptyset(&state->watched);
    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i) {
        sigaddset(&state->watched, signals[i]);
    }
    if (sigprocmask(SIG_BLOCK, &state->watched, &state->original) == -1) {
        return -1;
    }

    // PID 1 accepts forwarded signals only with a handler installed.
    struct sigaction action = {.sa_handler = signal_handler, .sa_flags = SA_NOCLDSTOP};
    sigemptyset(&action.sa_mask);
    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i) {
        if (sigaction(signals[i], &action, &state->saved[i]) == -1) {
            restore_signals(state, i);
            return -1;
        }
    }
    return 0;
}

int wait_process(pid_t pid, bool reap_all, int* status, const struct supervision* state) {
    for (;;) {
        // Namespace init also reaps adopted children.
        const pid_t done = waitpid(reap_all ? -1 : pid, status, WNOHANG);
        if (done == pid) {
            return 0;
        }
        if (done > 0) {
            continue;
        }
        if (done == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        siginfo_t info;
        const int sig = sigwaitinfo(&state->watched, &info);
        if (sig == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        // Terminal-generated signals already reach the foreground group.
        if (sig != SIGCHLD && info.si_code != SI_KERNEL) {
            (void)kill(pid, sig);
        }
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
    if (ns->mnt || ns->pid) {
        flags |= CLONE_NEWNS;
    }

    return flags;
}
