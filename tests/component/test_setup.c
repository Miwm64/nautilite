#include <errno.h>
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

int __wrap_mount(const char* source, const char* target, const char* type, unsigned long flags,
                 const void* data) {
    (void)source;
    (void)target;
    (void)type;
    (void)flags;
    (void)data;
    errno = EACCES;
    return -1;
}

int main(void) {
    const struct nautilite_options options = {.namespaces.mnt = true};
    struct nautilite_result result;
    char* argv[] = {"/bin/true", NULL};
    const int rc = nautilite_run(argv[0], argv, &options, &result);
    return !(rc == -1 && errno == EACCES && result.failure == NAUTILITE_SETUP);
}
