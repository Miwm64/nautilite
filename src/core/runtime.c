#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <nautilite/nautilite.h>
#include "internal.h"
#include <sys/wait.h>

// static helper declarations
static int child_run(const char* path, char* const argv[]);
static int parent_run(const char* path, char* const argv[], int pid);


/*
 * main library function
 * takes program names, params
*/
int nautilite_run(const char* path, char* const argv[]) {
    int pid = create_process();
    switch(pid) {
        case -1:
            return -1;
        case 0:
            return child_run(path, argv);
        default:
            return parent_run(path, argv, pid);
    }
}

static int child_run(const char* path, char* const argv[]) {
    exec_program(path, argv, NULL);
    return -1;
}

static int parent_run(const char* path, char* const argv[], int pid) {
    int wstatus;

    int res = waitpid(pid, &wstatus, 0);
    if (res == -1) {
        return -1;
    }

    return 0;
}
