#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <nautilite/nautilite.h>
#include "internal.h"
#include <sys/wait.h>

// static helper declarations
static int child_run(const char* path, char* const argv[]);
static int parent_run(pid_t pid, struct nautilite_result* result);

/*
 * main library function
 * takes program names, params
*/
int nautilite_run(const char* path, char* const argv[], struct nautilite_result* result) {
    const pid_t pid = create_process();
    switch(pid) {
        case -1:
            return -1;
        case 0:
            return child_run(path, argv);
        default:
            return parent_run(pid, result);
    }
}

static int child_run(const char* path, char* const argv[]) {
    exec_program(path, argv, NULL);
    return -1;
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
    } else if (WIFSIGNALED(status)) {
        result->type = TERMINATION_SIGNALED;
        result->value = WTERMSIG(status);
    }

    return 0;
}
