#include <err.h>
#include <errno.h>
#include <stdio.h>

#include <nautilite/nautilite.h>

enum nautilite_exit_code {
    NAUTILITE_USAGE = 2,
    NAUTILITE_RUNTIME_ERROR = 125,
    NAUTILITE_CANNOT_EXEC = 126,
    NAUTILITE_NOT_FOUND = 127,
};


static int error_exit_code(int error) {
    switch (error) {
    case ENOENT:
    case ENOTDIR:
        return NAUTILITE_NOT_FOUND;
    case EACCES:
    case ENOEXEC:
    case EISDIR:
    case ETXTBSY:
    case ELOOP:
    case ENAMETOOLONG:
    case E2BIG:
        return NAUTILITE_CANNOT_EXEC;
    default:
        return NAUTILITE_RUNTIME_ERROR;
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        (void)fprintf(stderr, "Usage: nautilite <program> [args...]\n");
        return NAUTILITE_USAGE;
    }

    struct nautilite_result result;

    if (nautilite_run(argv[1], argv + 1, &result) == -1) {
        const int code = error_exit_code(errno);
        warn("cannot run %s", argv[1]);
        return code;
    }

    if (result.type == TERMINATION_SIGNALED) {
        // Follow the shell convention for signal termination.
        return result.value + 128;
    }
    return result.value;
}
