#include <err.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <unistd.h>
#include <linux/sched.h>
#include <sys/syscall.h>
#include <sys/wait.h>

#include "internal.h"


pid_t create_process() {
    struct clone_args args = {.exit_signal = SIGCHLD};
    const long res = syscall(SYS_clone3, &args, sizeof(args));

    return (pid_t)res;
}

int wait_process(pid_t pid, int* status) {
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
