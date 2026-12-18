#define _GNU_SOURCE

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "internal.h"
#include <nautilite/nautilite.h>

static _Noreturn void child_run(const char* path, char* const argv[], int pipe_write_fd);
static int parent_run(pid_t pid, struct nautilite_result* result, int pipe_read_fd);


int nautilite_run(const char* path, char* const argv[], struct nautilite_result* result) {
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) == -1) {
        return -1;
    }

    const pid_t pid = create_process();
    switch (pid) {
    case -1: {
        int saved_errno = errno;
        close(pipefd[1]);
        close(pipefd[0]);
        errno = saved_errno;
        return -1;
    }
    case 0: {
        close(pipefd[0]);
        child_run(path, argv, pipefd[1]);
    }
    default: {
        close(pipefd[1]);
        return parent_run(pid, result, pipefd[0]);
    }
    }
}

static _Noreturn void child_run(const char* path, char* const argv[], int pipe_write_fd) {
    execve(path, argv, NULL);

    const int err = errno;
    warn("execve failed");

    // Avoid flushing inherited stdio buffers and running parent exit handlers.
    _exit(err == ENOENT ? 127 : 126);
}

static int parent_run(pid_t pid, struct nautilite_result* result, int pipe_read_fd) {
    int status;
    const int res = wait_process(pid, &status);
    if (res == -1) {
        return res;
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

    return 0;
}
