#ifndef INTERNAL_H
#define INTERNAL_H

#include <sys/types.h>

int wait_process(pid_t pid, int* status);
pid_t create_process();

#endif
