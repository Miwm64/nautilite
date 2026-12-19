#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <cmocka.h>
#include <nautilite/nautilite.h>

struct process_case {
    const char* name;
    char* argv[5];
    enum termination_type type;
    int value;
    int expected_errno;
};

static void check_process(void** state) {
    const struct process_case* test = *state;
    struct nautilite_result result;

    errno = 0;
    const int rc =
        nautilite_run(test->argv[0], test->argv, &(struct nautilite_options){0}, &result);
    const int saved_errno = errno;
    if (test->expected_errno) {
        assert_int_equal(rc, -1);
        assert_int_equal(result.failure, NAUTILITE_EXEC);
        assert_int_equal(saved_errno, test->expected_errno);
        return;
    }

    assert_int_equal(rc, 0);
    assert_int_equal(result.type, test->type);
    assert_int_equal(result.value, test->value);
}

int main(int argc, char** argv) {
    if (argc != 3) {
        return 1;
    }

    char* helper = argv[2];
    struct process_case cases[] = {
        {"exit_zero", {"/bin/true"}, TERMINATION_EXITED, 0, 0},
        {"exit_one", {"/bin/false"}, TERMINATION_EXITED, 1, 0},
        {"exit_42", {"/bin/sh", "-c", "exit 42"}, TERMINATION_EXITED, 42, 0},
        {"exit_126", {"/bin/sh", "-c", "exit 126"}, TERMINATION_EXITED, 126, 0},
        {"exit_127", {"/bin/sh", "-c", "exit 127"}, TERMINATION_EXITED, 127, 0},
        {"exit_255", {"/bin/sh", "-c", "exit 255"}, TERMINATION_EXITED, 255, 0},
        {"forward_term",
         {"/bin/sh", "-c", "trap 'exit 42' TERM; kill -TERM $PPID; while :; do :; done"},
         TERMINATION_EXITED,
         42,
         0},
        {"sigterm", {"/bin/sh", "-c", "kill -TERM $$"}, TERMINATION_SIGNALED, SIGTERM, 0},
        {"sigkill", {"/bin/sh", "-c", "kill -KILL $$"}, TERMINATION_SIGNALED, SIGKILL, 0},
        {"missing", {"./missing"}, .expected_errno = ENOENT},
        {"non_executable", {"./non_executable"}, .expected_errno = EACCES},
        {"directory", {"."}, .expected_errno = EACCES},
        {"invalid_format", {"./invalid_format"}, .expected_errno = ENOEXEC},
        {"multiple_args", {helper, "multiple", "first", "second"}, TERMINATION_EXITED, 0, 0},
        {"spaced_arg", {helper, "spaces", "two words"}, TERMINATION_EXITED, 0, 0},
        {"empty_arg", {helper, "empty", ""}, TERMINATION_EXITED, 0, 0},
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            const struct CMUnitTest tests[] = {
                {.name = cases[i].name, .test_func = check_process, .initial_state = &cases[i]},
            };
            return cmocka_run_group_tests(tests, NULL, NULL);
        }
    }

    return 1;
}
