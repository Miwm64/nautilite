#include <errno.h>
#include <unistd.h>
#include <nautilite/nautilite.h>
#include <linux/sched.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <signal.h>

long create_process() {
    struct clone_args args = {
        .exit_signal = SIGCHLD
    };
    long res = syscall(SYS_clone3, &args, sizeof(args));

    return res;
}

void exec_program(const char *path, char *const argv[], char *const envp[]) {
    execve(path, argv, envp);
    return;
}