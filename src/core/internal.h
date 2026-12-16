#ifndef INTERNAL_H
#define INTERNAL_H

static long create_process();
static void exec_program(const char *path, char *const argv[], char *const envp[]);
static int wait_process(pid_t pid, int *status);

#endif
