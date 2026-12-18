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
};

static void check_process(void** state) {
    const struct process_case* test = *state;
    struct nautilite_result result;

    assert_int_equal(nautilite_run(test->argv[0], test->argv, &result), 0);
    assert_int_equal(result.type, test->type);
    assert_int_equal(result.value, test->value);
}

int main(int argc, char** argv) {
    if (argc != 3)
        return 1;

    char* helper = argv[2];
    struct process_case cases[] = {
        {"exit_zero", {"/bin/true"}, TERMINATION_EXITED, 0},
        {"exit_one", {"/bin/false"}, TERMINATION_EXITED, 1},
        {"exit_42", {"/bin/sh", "-c", "exit 42"}, TERMINATION_EXITED, 42},
        {"exit_255", {"/bin/sh", "-c", "exit 255"}, TERMINATION_EXITED, 255},
        {"sigterm", {"/bin/sh", "-c", "kill -TERM $$"}, TERMINATION_SIGNALED, SIGTERM},
        {"sigkill", {"/bin/sh", "-c", "kill -KILL $$"}, TERMINATION_SIGNALED, SIGKILL},
        {"missing", {"./missing"}, TERMINATION_EXITED, 127},
        {"non_executable", {"./non_executable"}, TERMINATION_EXITED, 126},
        {"directory", {"."}, TERMINATION_EXITED, 126},
        {"invalid_format", {"./invalid_format"}, TERMINATION_EXITED, 126},
        {"multiple_args", {helper, "multiple", "first", "second"}, TERMINATION_EXITED, 0},
        {"spaced_arg", {helper, "spaces", "two words"}, TERMINATION_EXITED, 0},
        {"empty_arg", {helper, "empty", ""}, TERMINATION_EXITED, 0},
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
