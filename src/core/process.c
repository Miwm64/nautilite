#include <errno.h>
#include <inttypes.h>
#include <linux/sched.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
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

int64_t monotonic_ns(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

static double seconds(struct timeval time) {
    return (double)time.tv_sec + (double)time.tv_usec / 1e6;
}

static void signal_command(pid_t pid, int sig, bool group) {
    // The child may still be starting its process group.
    if (!group || kill(-pid, sig) == -1) {
        (void)kill(pid, sig);
    }
}

int wait_process(pid_t pid, int* status, const struct supervision* state,
                 struct nautilite_result* result) {
    const int64_t deadline = state->start_ns + (int64_t)state->timeout_ms * 1000000;
    bool timed_out = false;
    for (;;) {
        // Namespace init also reaps adopted children.
        struct rusage usage;
        const pid_t done = wait4(result ? pid : -1, status, WNOHANG, &usage);
        if (done == pid) {
            if (result) {
                result->timed_out = timed_out;
                result->elapsed_seconds = (double)(monotonic_ns() - state->start_ns) / 1e9;
                result->cpu_seconds = seconds(usage.ru_utime) + seconds(usage.ru_stime);
                result->peak_rss_kib = usage.ru_maxrss;
            }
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
        struct timespec timeout;
        const bool timed = result && state->timeout_ms && !timed_out;
        if (timed) {
            const int64_t left = deadline - monotonic_ns();
            if (left <= 0) {
                signal_command(pid, SIGKILL, state->own_group);
                timed_out = true;
                continue;
            }
            timeout.tv_sec = left / 1000000000;
            timeout.tv_nsec = left % 1000000000;
        }
        siginfo_t info;
        const int sig = sigtimedwait(&state->watched, &info, timed ? &timeout : NULL);
        if (sig == -1) {
            if (errno == EINTR || errno == EAGAIN) {
                continue;
            }
            return -1;
        }
        // Terminal-generated signals already reach the foreground group.
        if (sig != SIGCHLD && (state->own_group || info.si_code != SI_KERNEL)) {
            signal_command(pid, sig, state->own_group);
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
