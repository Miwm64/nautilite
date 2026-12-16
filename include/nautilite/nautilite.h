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
 * @param result Receives the child's termination information.
 *
 * @return 0 on successful supervision, -1 on failure with errno set.
 *         A nonzero child exit status is not a failure.
 */
int nautilite_run(const char* path, char* const argv[], struct nautilite_result* result);

#endif
