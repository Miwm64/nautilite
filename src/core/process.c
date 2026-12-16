#include <errno.h>
#include <unistd.h>
#include <nautilite/nautilite.h>
#include <linux/sched.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <signal.h>
#include <stdbool.h>
#include <sys/wait.h>

#include "internal.h"

/* create process
 * returns:
 * -1 on error,
 * 0 in child process,
 * pid of child in the parent process
*/
long create_process() {
    struct clone_args args = {
        .exit_signal = SIGCHLD
    };
    const long res = syscall(SYS_clone3, &args, sizeof(args));

    return (pid_t)res;
}

// calls execve
void exec_program(const char *path, char *const argv[], char *const envp[]) {
    execve(path, argv, envp);
    return;
}

int wait_process(pid_t pid, int *status) {
    while (true) {
        const pid_t res = waitpid(pid, status, 0);
        if (res == -1) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        return 0;
    }
}
