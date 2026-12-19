#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include <unistd.h>

#include "internal.h"
#include <nautilite/nautilite.h>

static _Noreturn void child_run(const char* path, char* const argv[],
                                const struct nautilite_options* options, const char* root,
                                int pipe_write_fd, const struct supervision* state);
static int parent_run(const pid_t pid, struct nautilite_result* result, int pipe_read_fd,
                      const struct supervision* state);
static int make_mounts_private(const struct nautilite_namespaces* ns);
static bool has_limits(const struct nautilite_limits* limits);


static void runtime_detail(struct nautilite_result* result, const char* operation,
                           const char* path) {
    const int error = errno;
    (void)snprintf(result->detail, sizeof(result->detail), "%s%.*s", operation,
                   (int)sizeof(result->detail) - 1 - (int)strlen(operation), path);
    errno = error;
}

static int validate_options(const struct nautilite_options* options,
                            struct nautilite_result* result) {
    if (options->limits.timeout_ms < 0) {
        result->failure = NAUTILITE_SETUP;
        runtime_detail(result, "negative timeout", "");
        errno = EINVAL;
        return -1;
    }
    if (options->filesystem && !options->namespaces.mnt) {
        result->failure = NAUTILITE_SETUP;
        errno = EINVAL;
        return -1;
    }

    if (options->namespaces.pid && options->limits.pids_max == 1) {
        result->failure = NAUTILITE_SETUP;
        runtime_detail(result, "PID namespace requires pids_max >= 2 for init and command", "");
        errno = EINVAL;
        return -1;
    }
    return 0;
}

static int setup_cgroup(struct nautilite_cgroup* cg, const struct nautilite_limits* limits,
                        struct nautilite_result* result) {
    if (!has_limits(limits)) {
        return 0;
    }
    if (create_cgroup(cg) == -1) {
        runtime_detail(result, "create cgroup ", cg->path);
        return -1;
    }
    if (configure_cgroup(cg, limits) == -1) {
        runtime_detail(result, "configure cgroup ", cg->path);
        return -1;
    }
    return 0;
}

int nautilite_run(const char* path, char* const argv[], const struct nautilite_options* options,
                  struct nautilite_result* result) {
    result->detail[0] = '\0';
    result->failure = NAUTILITE_RUNTIME;
    if (validate_options(options, result) == -1) {
        return -1;
    }

    struct supervision state = {
        .timeout_ms = options->limits.timeout_ms,
        .own_group = options->limits.timeout_ms && !options->namespaces.pid,
    };
    if (begin_supervision(&state) == -1) {
        return -1;
    }
    char root[] = "/tmp/nautilite.XXXXXX";
    int rc = -1;
    struct nautilite_cgroup cg = {.fd = -1};
    if (setup_cgroup(&cg, &options->limits, result) == -1) {
        goto cleanup_cgroup;
    }

    if (options->filesystem && !mkdtemp(root)) {
        goto cleanup_cgroup;
    }

    // Successful execve closes the write end in the command process.
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) == -1) {
        goto cleanup_root;
    }

    state.start_ns = monotonic_ns();
    const pid_t pid = create_process(&options->namespaces, cg.fd);
    switch (pid) {
    case -1: {
        runtime_detail(result, "clone3", "");
        const int saved_errno = errno;
        close(pipefd[1]);
        close(pipefd[0]);
        errno = saved_errno;
        goto cleanup_root;
    }
    case 0: {
        close(pipefd[0]);
        if (cg.fd >= 0) {
            close(cg.fd);
        }
        child_run(path, argv, options, root, pipefd[1], &state);
    }
    default: {
        close(pipefd[1]);
        rc = parent_run(pid, result, pipefd[0], &state);
    }
    }

cleanup_root:
    if (options->filesystem) {
        const int saved_errno = errno;
        if (rmdir(root) == -1 && rc == 0) {
            runtime_detail(result, "remove temporary root ", root);
            result->failure = NAUTILITE_RUNTIME;
            rc = -1;
        } else {
            errno = saved_errno;
        }
    }
cleanup_cgroup:
    if (cg.fd >= 0) {
        const int saved_errno = errno;
        if (destroy_cgroup(&cg) == -1 && rc == 0) {
            runtime_detail(result, "destroy cgroup ", cg.path);
            result->failure = NAUTILITE_RUNTIME;
            rc = -1;
        } else {
            errno = saved_errno;
        }
    }
    end_supervision(&state);
    return rc;
}

// Only the command process returns.
static void run_namespace_init(int pipe_write_fd, const struct supervision* state) {
    const pid_t command = fork();
    if (command == -1) {
        child_fail(pipe_write_fd, (struct child_error){.stage = NAUTILITE_SETUP,
                                                       .error = errno,
                                                       .detail = "fork sandbox command"});
    }
    if (command > 0) {
        int status;
        if (wait_process(command, &status, state, NULL) == -1) {
            child_fail(pipe_write_fd, (struct child_error){.stage = NAUTILITE_RUNTIME,
                                                           .error = errno,
                                                           .detail = "wait for sandbox command"});
        }
        // Exiting namespace init also terminates surviving descendants.
        if (WIFEXITED(status)) {
            _exit(WEXITSTATUS(status));
        }
        struct child_error report_status = {.stage = NAUTILITE_NONE, .status = status};
        ssize_t n;
        do {
            n = write(pipe_write_fd, &report_status, sizeof(report_status));
        } while (n == -1 && errno == EINTR);
        _exit(n == sizeof(report_status) ? 0 : 125);
    }
}

static _Noreturn void child_run(const char* path, char* const argv[],
                                const struct nautilite_options* options, const char* root,
                                int pipe_write_fd, const struct supervision* state) {
    if (state->own_group && setpgid(0, 0) == -1) {
        child_fail(
            pipe_write_fd,
            (struct child_error){.stage = NAUTILITE_SETUP, .error = errno, .detail = "setpgid"});
    }
    char cwd[PATH_MAX];
    const bool relative = path[0] != '/';
    if (options->filesystem && !getcwd(cwd, sizeof(cwd))) {
        if (relative) {
            child_fail(pipe_write_fd,
                       (struct child_error){.stage = NAUTILITE_EXEC, .error = errno});
        }
        cwd[0] = '\0';
    }

    struct child_error report = {.stage = NAUTILITE_SETUP, .detail = "make '/' private"};
    if (make_mounts_private(&options->namespaces) == -1 ||
        setup_filesystem(root, options->filesystem, options->namespaces.pid, &report) == -1 ||
        setup_security(&options->security, &report) == -1) {
        report.error = errno;
        child_fail(pipe_write_fd, report);
    }

    if (close_range(3, ~0U, CLOSE_RANGE_CLOEXEC) == -1) {
        child_fail(pipe_write_fd, (struct child_error){.stage = NAUTILITE_SETUP,
                                                       .error = errno,
                                                       .detail = "close_range"});
    }

    // Resolve the original directory inside the new root only.
    if (options->filesystem && cwd[0] && chdir(cwd) == -1 && relative) {
        report.stage = NAUTILITE_EXEC;
        report.error = errno;
        (void)snprintf(report.detail, sizeof(report.detail), "chdir '%.*s'",
                       (int)sizeof(report.detail) - 10, cwd);
        child_fail(pipe_write_fd, report);
    }

    if (options->namespaces.pid) {
        run_namespace_init(pipe_write_fd, state);
    }
    end_supervision(state);
    execve(path, argv, options->environment);
    child_fail(pipe_write_fd, (struct child_error){.stage = NAUTILITE_EXEC, .error = errno});
}

static int parent_run(pid_t pid, struct nautilite_result* result, int pipe_read_fd,
                      const struct supervision* state) {
    // The command and init share the pipe. An earlier exec error takes priority.
    int status;
    const int waited = wait_process(pid, &status, state, result);
    const int rc = waited == -1 ? -1 : read_child_report(pipe_read_fd, &status, result);
    const int error = errno;
    close(pipe_read_fd);
    if (rc == -1) {
        errno = error;
        return -1;
    }

    if (WIFEXITED(status)) {
        result->type = TERMINATION_EXITED;
        result->value = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result->type = TERMINATION_SIGNALED;
        result->value = WTERMSIG(status);
    } else {
        errno = EIO;
        return -1;
    }

    result->failure = NAUTILITE_NONE;
    return 0;
}


static int make_mounts_private(const struct nautilite_namespaces* ns) {
    if (ns->mnt || ns->pid) {
        if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) == -1) {
            return -1;
        }
    }
    return 0;
}

static bool has_limits(const struct nautilite_limits* limits) {
    return limits->ram_size_max != 0 || limits->pids_max != 0 || limits->cpu_percent != 0;
}