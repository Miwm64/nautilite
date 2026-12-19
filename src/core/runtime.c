#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/wait.h>
#include <sys/mount.h>
#include <unistd.h>
#include <stdlib.h>

#include "internal.h"
#include <nautilite/nautilite.h>

static _Noreturn void child_run(const char* path, char* const argv[], const struct nautilite_namespaces* ns, int pipe_write_fd);
static int parent_run(const pid_t pid, struct nautilite_result* result, int pipe_read_fd);
static int setup_namespaces(const struct nautilite_namespaces* ns);

int nautilite_run(const char* path, char* const argv[], const struct nautilite_options* options, struct nautilite_result* result) {
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) == -1) {
        return -1;
    }

    const pid_t pid = create_process(&options->namespaces);
    switch (pid) {
    case -1: {
        const int saved_errno = errno;
        close(pipefd[1]);
        close(pipefd[0]);
        errno = saved_errno;
        return -1;
    }
    case 0: {
        close(pipefd[0]);
        child_run(path, argv, &options->namespaces ,pipefd[1]);
    }
    default: {
        close(pipefd[1]);
        return parent_run(pid, result, pipefd[0]);
    }
    }
}

static _Noreturn void child_run(const char* path, char* const argv[], const struct nautilite_namespaces* ns, int pipe_write_fd) {
    int res = setup_namespaces(ns);
    if (res == -1) {

    }
    execve(path, argv, NULL);

    const int err = errno;
    // write() can be interrupted by a signal, hence the while loop
    while (write(pipe_write_fd, &err, sizeof(err)) == -1 && errno == EINTR) {
    }

    // Avoid flushing inherited stdio buffers and running parent exit handlers.
    _exit(EXIT_FAILURE);
}

static int parent_run(const pid_t pid, struct nautilite_result* result, int pipe_read_fd) {
    int child_errno;
    ssize_t bytes_read;

    // read() can be interrupted by a signal, hence the while loop
    while ((bytes_read = read(pipe_read_fd, &child_errno, sizeof(child_errno))) == -1 &&
           errno == EINTR) {
    }

    const int read_errno = errno;
    close(pipe_read_fd);

    // Reap the child even if reading its error failed.
    int status;
    if (wait_process(pid, &status) == -1) {
        return -1;
    }

    // error propagation
    if (bytes_read == -1) {
        errno = read_errno;
        return -1;
    }

    if (bytes_read == sizeof(child_errno)) {
        errno = child_errno;
        return -1;
    }

    if (bytes_read != 0) {
        errno = EIO;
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

    return 0;
}


static int setup_namespaces(const struct nautilite_namespaces* ns) {
    if (ns->mnt) {
        if (mount(NULL, "/", NULL,
                  MS_REC | MS_PRIVATE, NULL) == -1) {
            return -1;
        }
    }
    return 0;
}