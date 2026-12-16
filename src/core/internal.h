#ifndef INTERNAL_H
#define INTERNAL_H
int wait_process(pid_t pid, int *status);

long create_process();
void exec_program(const char *path, char *const argv[], char *const envp[]);
int wait_process(pid_t pid, int *status);

#endif
