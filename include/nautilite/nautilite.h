#ifndef NAUTILITE_H
#define NAUTILITE_H

enum termination_type { TERMINATION_EXITED, TERMINATION_SIGNALED };

// Interpretation of value depends on the termination type.
struct nautilite_result {
    enum termination_type type;
    int value;
};


/**
 * Runs the specified executable and waits for its termination.
 *
 * @param path   Path to the executable.
 * @param argv   Argument vector, including argv[0].
 * @param result Receives the exit code or signal number only on success.
 *
 * @return 0 on successful supervision, -1 on failure with errno set.
 *         If execve fails, errno contains the error reported by the child.
 *         A nonzero child exit status is not a failure.
 */
int nautilite_run(const char* path, char* const argv[], struct nautilite_result* result);

#endif
