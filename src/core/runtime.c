#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <nautilite/nautilite.h>
#include "internal.h"

int nautilite_run(const char* path, char* const argv[]) {
    (void)path;
    (void)argv;

    int pid = create_process();
    if (pid < 0) {
        return -1;
    }

    if (pid != 0) {
        execve(path, argv, NULL);
        perror("execve");
    }

    

    return 0;
}