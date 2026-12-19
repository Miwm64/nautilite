#include <limits.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "config.h"
#include <cmocka.h>

static int load(const char* text, struct nautilite_config* config) {
    char path[] = "config.XXXXXX";
    int fd = mkstemp(path);
    assert_true(fd >= 0);
    FILE* file = fdopen(fd, "w");
    assert_non_null(file);
    assert_true(fputs(text, file) >= 0);
    assert_int_equal(fclose(file), 0);
    int rc = load_config(path, config);
    assert_int_equal(unlink(path), 0);
    return rc;
}

static void defaults(void** state) {
    (void)state;
    struct nautilite_config config = {.limits.pids_max = 1};
    assert_int_equal(load("", &config), 0);
    assert_int_equal(config.limits.cpu_percent, 0);
    assert_int_equal(config.limits.pids_max, 0);
    assert_int_equal(config.limits.memory_bytes, 0);
    assert_null(unsupported_setting(&config));
    assert_int_equal(load("namespaces.net = false # disabled", &config), 0);
    assert_null(unsupported_setting(&config));
}

static void valid(void** state) {
    (void)state;
    struct nautilite_config config;
    assert_int_equal(load("[namespaces]\npid=true\nuts=false\nnet=true\nmnt=true\n"
                          "[limits]\nmemory_bytes=9223372036854775807\npids_max=2147483647",
                          &config),
                     0);
    assert_true(config.namespaces.pid);
    assert_false(config.namespaces.uts);
    assert_true(config.namespaces.net);
    assert_true(config.namespaces.mnt);
    assert_int_equal(config.limits.memory_bytes, INT64_MAX);
    assert_int_equal(config.limits.pids_max, INT_MAX);
    assert_null(unsupported_setting(&config));
    assert_int_equal(load("limits.pids_max=1", &config), 0);
    assert_null(unsupported_setting(&config));
    assert_int_equal(load("limits.memory_bytes=1", &config), 0);
    assert_null(unsupported_setting(&config));
    assert_int_equal(load("limits.cpu_percent=1600", &config), 0);
    assert_int_equal(config.limits.cpu_percent, 1600);
    assert_null(unsupported_setting(&config));
}

static void invalid(void** state) {
    (void)state;
    const char* cases[] = {
        "[limits",
        "[unknown]",
        "[namespaces.extra]",
        "pid=true",
        "limits=[]",
        "namespaces.pid=1",
        "namespaces.user=true",
        "limits.ram=1",
        "limits.pids_max=0",
        "limits.cpu_percent=0",
        "limits.cpu_percent=-1",
        "limits.cpu_percent=2147483648",
        "limits.cpu_percent=0.5",
        "limits.memory_bytes=-1",
        "limits.pids_max=2147483648",
        "limits.memory_bytes=9223372036854775808",
        "limits.memory_bytes='1'",
        "limits.pids_max=1.5",
        "[limits]\npids_max=1\npids_max=2",
        "namespaces.uts=true\nlimits.pids_max=-1",
    };
    struct nautilite_config config = {.limits.pids_max = 42};
    assert_int_equal(load_config("./missing/config.toml", &config), -1);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        assert_int_equal(load(cases[i], &config), -1);
        assert_int_equal(config.limits.pids_max, 42);
        assert_false(config.namespaces.uts);
    }
}

int main(void) {
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(defaults),
        cmocka_unit_test(valid),
        cmocka_unit_test(invalid),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
