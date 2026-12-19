#include <stdio.h>

#include <nautilite/nautilite.h>

int main(int argc, char** argv) {
    if (argc < 2) {
        (void)fprintf(stderr, "Укажите путь к программе\n");
        return 2;
    }

    const struct nautilite_options options = {.limits.timeout_ms = 1000};
    struct nautilite_result result;
    if (nautilite_run(argv[1], argv + 1, &options, &result) == -1) {
        perror("nautilite_run");
        return 125;
    }

    if (result.timed_out) {
        return 124;
    }
    return result.type == TERMINATION_SIGNALED ? 128 + result.value : result.value;
}
