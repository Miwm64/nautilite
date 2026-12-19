#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "internal.h"
#include <cmocka.h>

static int setup(void** state) {
    struct nautilite_cgroup* cg = calloc(1, sizeof(*cg));
    assert_non_null(cg);
    strcpy(cg->path, "cgroup.XXXXXX");
    assert_non_null(mkdtemp(cg->path));
    cg->fd = open(cg->path, O_DIRECTORY | O_RDONLY);
    assert_true(cg->fd >= 0);
    *state = cg;
    return 0;
}

static int teardown(void** state) {
    struct nautilite_cgroup* cg = *state;
    unlinkat(cg->fd, "memory.max", 0);
    unlinkat(cg->fd, "pids.max", 0);
    unlinkat(cg->fd, "cpu.max", 0);
    assert_int_equal(destroy_cgroup(cg), 0);
    assert_int_equal(cg->fd, -1);
    free(cg);
    return 0;
}

static void control_file(int dirfd, const char* name) {
    int fd = openat(dirfd, name, O_CREAT | O_EXCL | O_WRONLY, 0600);
    assert_true(fd >= 0);
    assert_int_equal(close(fd), 0);
}

static void check_value(int dirfd, const char* name, const char* expected) {
    char value[64] = {0};
    int fd = openat(dirfd, name, O_RDONLY);
    assert_true(fd >= 0);
    assert_int_equal(read(fd, value, sizeof(value)), strlen(expected));
    assert_int_equal(close(fd), 0);
    assert_string_equal(value, expected);
}

static struct nautilite_cgroup* busy;
int __real_rmdir(const char* path);

int __wrap_rmdir(const char* path) {
    if (busy) {
        assert_string_equal(path, busy->path);
        if (mock_type(int)) {
            errno = EBUSY;
            return -1;
        }
        check_value(busy->fd, "cgroup.kill", "1");
        assert_int_equal(unlinkat(busy->fd, "cgroup.kill", 0), 0);
        busy = NULL;
    }
    return __real_rmdir(path);
}

static void busy_cleanup(void** state) {
    busy = *state;
    control_file(busy->fd, "cgroup.kill");
    will_return(__wrap_rmdir, 1);
    will_return(__wrap_rmdir, 1);
    will_return(__wrap_rmdir, 0);
    assert_int_equal(destroy_cgroup(busy), 0);
    struct nautilite_cgroup* cg = *state;
    assert_int_equal(cg->fd, -1);
    free(cg);
}

static void limits(void** state) {
    struct nautilite_cgroup* cg = *state;
    control_file(cg->fd, "memory.max");
    control_file(cg->fd, "pids.max");
    control_file(cg->fd, "cpu.max");
    const struct nautilite_limits limits = {
        .ram_size_max = 8589934592ULL, .pids_max = 64, .cpu_percent = 50};
    assert_int_equal(configure_cgroup(cg, &limits), 0);
    check_value(cg->fd, "memory.max", "8589934592");
    check_value(cg->fd, "pids.max", "64");
    check_value(cg->fd, "cpu.max", "50000 100000");
}

static void cpu_only(void** state) {
    struct nautilite_cgroup* cg = *state;
    struct nautilite_limits limits = {0};
    assert_int_equal(configure_cgroup(cg, &limits), 0);
    limits.cpu_percent = INT_MAX;
    assert_int_equal(configure_cgroup(cg, &limits), -1);
    assert_int_equal(errno, ENOENT);
    control_file(cg->fd, "cpu.max");
    assert_int_equal(configure_cgroup(cg, &limits), 0);
    check_value(cg->fd, "cpu.max", "2147483647000 100000");
}

static struct clone_args captured;

long __wrap_syscall(long number, ...) {
    assert_int_equal(number, SYS_clone3);
    va_list args;
    va_start(args, number);
    captured = *va_arg(args, struct clone_args*);
    va_end(args);
    return 42;
}

static void clone_flags(void** state) {
    (void)state;
    const struct nautilite_namespaces ns = {.pid = true};
    assert_int_equal(create_process(&ns, -1), 42);
    assert_int_equal(captured.flags, CLONE_NEWPID | CLONE_NEWNS);
    assert_int_equal(captured.exit_signal, SIGCHLD);
    const int fds[] = {0, 7};
    for (size_t i = 0; i < 2; ++i) {
        assert_int_equal(create_process(&ns, fds[i]), 42);
        assert_int_equal(captured.flags, CLONE_NEWPID | CLONE_NEWNS | CLONE_INTO_CGROUP);
        assert_int_equal(captured.cgroup, fds[i]);
    }
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test_setup_teardown(limits, setup, teardown),
        cmocka_unit_test_setup_teardown(cpu_only, setup, teardown),
        cmocka_unit_test(clone_flags),
        cmocka_unit_test_setup(busy_cleanup, setup),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
