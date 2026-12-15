#ifndef INTERNAL_H
#define INTERNAL_H

long create_process();
void exec_program(const char *path, char *const argv[], char *const envp[]);


#endif
