#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <err.h>

int clone(char*);

int main(int argc, char* argv[]) {
    if (argc < 2) {
        return 2;
    }
    int res = clone(argv[1]);
    return res;
}

int clone(char* cmd) {
    pid_t pid = fork();
    if (pid == -1) {
        return 1;
    }

    if (pid == 0) {
        printf("i am the child, pid=%d\n", getpid());

        char *argv[] = {cmd, NULL};
        char *envp[] = {NULL};

        execve(cmd, argv, envp);
        perror("execve");

        return 0;
    } else {
        printf("i am the parent, pid=%d\n", getpid());
        return 0;
    }
}
