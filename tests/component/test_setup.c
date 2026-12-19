#include <errno.h>
#include <signal.h>
#include <unistd.h>

#include <nautilite/nautilite.h>

// Exercise the child error pipe without requiring namespace privileges.
pid_t __wrap_create_process(const struct nautilite_namespaces* ns, int cgroup_fd) {
    (void)ns;
    if (cgroup_fd != -1) {
        errno = EINVAL;
        return -1;
    }
    return fork();
}

static int mount_error = EACCES;

int __wrap_mount(const char* source, const char* target, const char* type, unsigned long flags,
                 const void* data) {
    (void)source;
    (void)target;
    (void)type;
    (void)flags;
    (void)data;
    errno = mount_error;
    return mount_error ? -1 : 0;
}

static int check_init(void) {
    mount_error = 0;
    struct nautilite_options options = {.namespaces.pid = true};
    struct nautilite_result result;
    char* argv[] = {"/bin/sh", "-c", "exit 143", NULL};
    if (nautilite_run(argv[0], argv, &options, &result) || result.type != TERMINATION_EXITED ||
        result.value != 143) {
        return 1;
    }
    argv[2] = "kill -TERM $$";
    if (nautilite_run(argv[0], argv, &options, &result) || result.type != TERMINATION_SIGNALED ||
        result.value != SIGTERM) {
        return 1;
    }
    if (nautilite_run("/missing-command", argv, &options, &result) != -1 ||
        result.failure != NAUTILITE_EXEC || errno != ENOENT) {
        return 1;
    }
    options.limits.pids_max = 1;
    return !(nautilite_run(argv[0], argv, &options, &result) == -1 &&
             result.failure == NAUTILITE_SETUP && errno == EINVAL);
}

int main(int argc, char** argv_in) {
    (void)argv_in;
    if (argc == 2) {
        return check_init();
    }
    const struct nautilite_options options = {.namespaces.mnt = true};
    struct nautilite_result result;
    char* argv[] = {"/bin/true", NULL};
    const int rc = nautilite_run(argv[0], argv, &options, &result);
    return !(rc == -1 && errno == EACCES && result.failure == NAUTILITE_SETUP);
}
