#ifndef INTERNAL_H
#define INTERNAL_H

#include <linux/limits.h>
#include <signal.h>
#include <sys/types.h>

#include <nautilite/nautilite.h>


struct child_error {
    enum nautilite_failure stage;
    int error;
    int status;
    char detail[NAUTILITE_DETAIL_SIZE];
};

_Noreturn void child_fail(int fd, struct child_error report);
int read_child_report(int fd, int* status, struct nautilite_result* result);

// Returns the child's PID in the parent, 0 in the child, or -1 on error.
pid_t create_process(const struct nautilite_namespaces* ns, int cgroup_fd);

struct supervision {
    sigset_t watched, original;
    struct sigaction saved[5];
    int64_t start_ns;
    int timeout_ms;
    bool own_group;
};

int64_t monotonic_ns(void);
int begin_supervision(struct supervision* state);
void end_supervision(const struct supervision* state);
int wait_process(pid_t pid, int* status, const struct supervision* state,
                 struct nautilite_result* result);

int setup_security(const struct nautilite_security* security, struct child_error* report);

int setup_filesystem(const char* root, const struct nautilite_filesystem* fs, bool pid,
                     struct child_error* report);

struct nautilite_cgroup {
    char path[PATH_MAX];
    int fd;
};

int create_cgroup(struct nautilite_cgroup* cg);

int configure_cgroup(const struct nautilite_cgroup* cg, const struct nautilite_limits* limits);

int destroy_cgroup(struct nautilite_cgroup* cg);

#endif
