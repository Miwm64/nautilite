#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <nautilite/nautilite.h>
#include "internal.h"
#include <sys/wait.h>

int child_run(const char* path, char* const argv[]);
int parent_run(const char* path, char* const argv[], int pid);

int nautilite_run(const char* path, char* const argv[]) {
    (void)path;
    (void)argv;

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

int child_run(const char* path, char* const argv[]) {
    execve(path, argv, NULL);
    perror("execve");
}

int parent_run(const char* path, char* const argv[], int pid) {
    int wstatus;
    int res = waitpid(pid, &wstatus, 0);
    return 0;
}
