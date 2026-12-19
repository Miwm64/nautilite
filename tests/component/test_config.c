#include <limits.h>
#include <pwd.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    assert_false(config.security.set_identity);
    assert_int_equal(load("[security]\nuid=123\ngid=456", &config), 0);
    assert_true(config.security.set_identity);
    assert_int_equal(config.security.uid, 123);
    assert_int_equal(config.security.gid, 456);
    assert_int_equal(config.limits.cpu_percent, 0);
    assert_int_equal(config.limits.pids_max, 0);
    assert_int_equal(config.limits.timeout_ms, 0);
    assert_int_equal(config.limits.ram_size_max, 0);
    assert_int_equal(load("namespaces.net = false # disabled", &config), 0);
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
    assert_int_equal(config.limits.ram_size_max, INT64_MAX);
    assert_int_equal(config.limits.pids_max, INT_MAX);
    assert_int_equal(load("limits.pids_max=1", &config), 0);
    assert_int_equal(load("limits.memory_bytes=1", &config), 0);
    assert_int_equal(load("limits.cpu_percent=1600", &config), 0);
    assert_int_equal(config.limits.cpu_percent, 1600);
    assert_int_equal(load("limits.timeout_ms=250", &config), 0);
    assert_int_equal(config.limits.timeout_ms, 250);
}

#define FS_CONFIG "namespaces.mnt=true\n[filesystem]\n"

static void filesystem(void** state) {
    (void)state;
    struct nautilite_config config = {0};
    assert_int_equal(load("namespaces.mnt=true", &config), 0);
    assert_null(config.filesystem);
    assert_int_equal(load(FS_CONFIG, &config), 0);
    assert_non_null(config.filesystem);
    assert_int_equal(config.filesystem->count, 0);
    free_config(&config);
    assert_null(config.filesystem);

    assert_int_equal(load(FS_CONFIG "allow=['~/projects','/data set']\n"
                                    "readonly=['~/Documents']\n"
                                    "deny=['~/projects/secrets']\n"
                                    "tmpfs=['/tmp']\n"
                                    "noexec=['~/projects/downloads','/tmp']",
                          &config),
                     0);
    const struct passwd* user = getpwuid(getuid());
    assert_non_null(user);
    const char* home = strcmp(user->pw_dir, "/") == 0 ? "" : user->pw_dir;
    const struct nautilite_fs_rule expected[] = {
        {NAUTILITE_ALLOW, "/projects"},     {NAUTILITE_ALLOW, "/data set"},
        {NAUTILITE_READONLY, "/Documents"}, {NAUTILITE_DENY, "/projects/secrets"},
        {NAUTILITE_TMPFS, "/tmp"},          {NAUTILITE_NOEXEC, "/projects/downloads"},
        {NAUTILITE_NOEXEC, "/tmp"}};
    assert_int_equal(config.filesystem->count, sizeof(expected) / sizeof(*expected));
    for (size_t i = 0; i < config.filesystem->count; ++i) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s%s", i == 1 || i == 4 || i == 6 ? "" : home,
                 expected[i].path);
        assert_int_equal(config.filesystem->rules[i].action, expected[i].action);
        assert_string_equal(config.filesystem->rules[i].path, path);
    }
    free_config(&config);
    assert_int_equal(load("[filesystem]\nallow=[]\ndeny=['/data']\nreadonly=['/database']\n"
                          "[namespaces]\nmnt=true",
                          &config),
                     0);
    assert_int_equal(config.filesystem->count, 2);
    free_config(&config);
}

static void invalid_filesystem(void** state) {
    (void)state;
    const char* cases[] = {
        "[filesystem]",
        "namespaces.mnt=false\nfilesystem.allow=['/data']",
        "namespaces.mnt=true\nfilesystem=[]",
        FS_CONFIG "unknown=[]",
        FS_CONFIG "allow='/data'",
        FS_CONFIG "readonly=['/a',1]",
        FS_CONFIG "deny=['']",
        FS_CONFIG "tmpfs=['relative']",
        FS_CONFIG "allow=['/']",
        FS_CONFIG "allow=['~/']",
        FS_CONFIG "allow=['~other/a']",
        FS_CONFIG "allow=['~/../a']",
        FS_CONFIG "allow=['/a/.']",
        FS_CONFIG "allow=['/a//b']",
        FS_CONFIG "allow=['/a/']",
        FS_CONFIG "allow=['/a','/a']",
        FS_CONFIG "allow=['/a']\nreadonly=['/a']",
        FS_CONFIG "deny=['/a']\nnoexec=['/a']",
        FS_CONFIG "allow=['/a']\ntmpfs=['/a']",
        FS_CONFIG "deny=['/a']\nallow=['/a/b']",
        FS_CONFIG "allow=['/a/b']\ndeny=['/a']",
        FS_CONFIG "allow=['/a/b']\nreadonly=['/a']",
    };
    struct nautilite_config config = {0};
    assert_int_equal(load(FS_CONFIG "allow=['/keep']", &config), 0);
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        assert_int_equal(load(cases[i], &config), -1);
        assert_string_equal(config.filesystem->rules[0].path, "/keep");
    }
    free_config(&config);
}

static void invalid(void** state) {
    (void)state;
    const char* cases[] = {
        "[limits",
        "[unknown]",
        "environment=1",
        "[environment]\nA='a'\n[environment]\nB='b'",
        "environment.A=1",
        "environment.A=true",
        "environment.A=[]",
        "[environment.set]",
        "[environment]\nOK='yes'\n'A=B'='no'",
        "[environment]\n''='no'",
        "environment.A=\"a\\u0000b\"",
        "[security]",
        "security.uid=1",
        "security.gid=1",
        "security.uid=0\nsecurity.gid=1",
        "security.uid=1\nsecurity.gid=-1",
        "security.uid=4294967295\nsecurity.gid=1",
        "security.uid=1\nsecurity.gid=4294967296",
        "security.uid=1\nsecurity.other=2",
        "[namespaces.extra]",
        "pid=true",
        "limits=[]",
        "namespaces.pid=1",
        "namespaces.user=true",
        "limits.ram=1",
        "limits.pids_max=0",
        "limits.timeout_ms=0",
        "limits.timeout_ms=-1",
        "limits.timeout_ms=2147483648",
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
        cmocka_unit_test(filesystem),
        cmocka_unit_test(invalid_filesystem),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
