#ifndef NAUTILITE_H
#define NAUTILITE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

enum termination_type { TERMINATION_EXITED, TERMINATION_SIGNALED };

enum nautilite_failure { NAUTILITE_NONE, NAUTILITE_RUNTIME, NAUTILITE_SETUP, NAUTILITE_EXEC };

#define NAUTILITE_DETAIL_SIZE 1024

struct nautilite_result {
    enum termination_type type;
    // Exit code or signal number on success. See failure on error.
    int value;
    enum nautilite_failure failure;
    char detail[NAUTILITE_DETAIL_SIZE];
    bool timed_out;
    double elapsed_seconds;
    double cpu_seconds;
    long peak_rss_kib;
};

struct nautilite_namespaces {
    // PID isolation also creates a private mount namespace for /proc.
    bool pid;
    bool uts;
    bool net;
    bool mnt;
};

// Zero leaves the corresponding limit unset.
struct nautilite_limits {
    uint64_t ram_size_max;
    int pids_max;
    int cpu_percent;
    int timeout_ms;
};

enum nautilite_fs_action {
    NAUTILITE_ALLOW,
    NAUTILITE_READONLY,
    NAUTILITE_DENY,
    NAUTILITE_TMPFS,
    NAUTILITE_NOEXEC
};

struct nautilite_fs_rule {
    enum nautilite_fs_action action;
    const char* path;
};

struct nautilite_filesystem {
    // The caller owns the rule array and paths throughout nautilite_run().
    struct nautilite_fs_rule* rules;
    size_t count;
};

struct nautilite_security {
    uid_t uid;
    gid_t gid;
    bool set_identity;
};

struct nautilite_options {
    struct nautilite_namespaces namespaces;
    struct nautilite_limits limits;
    // NULL keeps the existing root filesystem.
    const struct nautilite_filesystem* filesystem;
    struct nautilite_security security;
    char* const* environment;
};


/**
 * Runs the specified executable and waits for its termination.
 * Only standard input, output and error are inherited across execve.
 *
 * @param path   Path to the executable.
 * @param argv   Argument vector, including argv[0].
 * @param options nautilite_options, specifying restrictions.
 * @param result Receives the failure stage on error or the termination status on success.
 *
 * @return 0 on successful supervision, -1 on failure with errno set.
 *         If execve fails, errno contains the error reported by the child.
 *         A nonzero child exit status is not a failure.
 */
int nautilite_run(const char* path, char* const argv[], const struct nautilite_options* options,
                  struct nautilite_result* result);

#endif
