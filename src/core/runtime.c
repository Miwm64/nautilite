#include <errno.h>
#include <fcntl.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include <unistd.h>

#include "internal.h"
#include <nautilite/nautilite.h>

static _Noreturn void child_run(const char* path, char* const argv[],
                                const struct nautilite_namespaces* ns, int pipe_write_fd);
static int parent_run(const pid_t pid, struct nautilite_result* result, int pipe_read_fd);
static int setup_namespaces(const struct nautilite_namespaces* ns);
static bool has_limits(const struct nautilite_limits* limits);


int nautilite_run(const char* path, char* const argv[], const struct nautilite_options* options,
                  struct nautilite_result* result) {
    result->failure = NAUTILITE_RUNTIME;
    if (options->filesystem) {
        result->failure = NAUTILITE_SETUP;
        errno = ENOTSUP;
        return -1;
    }

    struct nautilite_cgroup cg = {.fd = -1};
    if (has_limits(&options->limits)) {
        if (create_cgroup(&cg) == -1)
            return -1;

        if (configure_cgroup(&cg, &options->limits) == -1)
            goto cleanup_cgroup;
    }


    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) == -1) {
        goto cleanup_cgroup;
    }

    const pid_t pid = create_process(&options->namespaces, cg.fd);
    switch (pid) {
    case -1: {
        const int saved_errno = errno;
        close(pipefd[1]);
        close(pipefd[0]);
        errno = saved_errno;
        goto cleanup_cgroup;
    }
    case 0: {
        close(pipefd[0]);
        if (cg.fd >= 0) {
            close(cg.fd);
        }
        child_run(path, argv, &options->namespaces, pipefd[1]);
    }
    default: {
        close(pipefd[1]);
        if (parent_run(pid, result, pipefd[0]) == -1)
            goto cleanup_cgroup;

        if (cg.fd >= 0 && destroy_cgroup(&cg) == -1) {
            result->failure = NAUTILITE_RUNTIME;
            return -1;
        }

        return 0;
    }
    }

cleanup_cgroup:
    if (cg.fd >= 0) {
        const int saved_errno = errno;
        destroy_cgroup(&cg);
        errno = saved_errno;
    }
    return -1;
}

static _Noreturn void child_run(const char* path, char* const argv[],
                                const struct nautilite_namespaces* ns, int pipe_write_fd) {
    if (setup_namespaces(ns) == -1) {
        child_fail(pipe_write_fd, (struct child_error){.stage = NAUTILITE_SETUP, .error = errno});
    }

    execve(path, argv, NULL);
    child_fail(pipe_write_fd, (struct child_error){.stage = NAUTILITE_EXEC, .error = errno});
}

static int parent_run(pid_t pid, struct nautilite_result* result, int pipe_read_fd) {
    enum nautilite_failure stage = NAUTILITE_RUNTIME;
    const int rc = read_child_error(pipe_read_fd, &stage);
    const int read_errno = errno;
    close(pipe_read_fd);

    // Reap the child even if reading its error failed.
    int status;
    if (wait_process(pid, &status) == -1) {
        return -1;
    }

    if (rc == -1) {
        result->failure = stage;
        errno = read_errno;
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


static int setup_namespaces(const struct nautilite_namespaces* ns) {
    if (ns->mnt) {
        if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) == -1) {
            return -1;
        }
    }
    return 0;
}

static bool has_limits(const struct nautilite_limits* limits) {
    return limits->ram_size_max != 0 || limits->pids_max != 0 || limits->cpu_percent != 0;
}