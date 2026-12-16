#include "internal.h"
#include <err.h>
#include <errno.h>
#include <nautilite/nautilite.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

// static helper declarations
static _Noreturn void child_run(const char* path, char* const argv[]);
static int parent_run(pid_t pid, struct nautilite_result* result);

/*
 * main library function
 * takes program names, params
 */
int nautilite_run(const char* path, char* const argv[], struct nautilite_result* result) {
    const pid_t pid = create_process();
    switch (pid) {
    case -1:
        return -1;
    case 0:
        child_run(path, argv);
    default:
        return parent_run(pid, result);
    }
}

static _Noreturn void child_run(const char* path, char* const argv[]) {
    execve(path, argv, NULL);

    const int err = errno;
    warn("execve failed");
    _exit(err == ENOENT ? 127 : 126);
}

static int parent_run(pid_t pid, struct nautilite_result* result) {
    int status;
    const int res = wait_process(pid, &status);
    if (res == -1) {
        return res;
    }

    if (WIFEXITED(status)) {
        result->type = TERMINATION_EXITED;
        result->value = WEXITSTATUS(status);
    }
    else if (WIFSIGNALED(status)) {
        result->type = TERMINATION_SIGNALED;
        result->value = WTERMSIG(status);
    }
    else {
        errno = EIO;
        return -1;
    }

    return 0;
}
