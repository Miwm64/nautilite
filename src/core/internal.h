#ifndef INTERNAL_H
#define INTERNAL_H

#include <sys/types.h>

// Returns the child's PID in the parent, 0 in the child, or -1 on error.
pid_t create_process(void);

// Waits for the child, retrying on EINTR.
// Stores the wait status and returns 0 on success, -1 on failure.
int wait_process(pid_t pid, int* status);

#endif
