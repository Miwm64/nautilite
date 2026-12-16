#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <err.h>
#include "nautilite/nautilite.h"

enum nautilite_exit_code {
    NAUTILITE_USAGE = 2,
    NAUTILITE_RUNTIME_ERROR = 125,
    NAUTILITE_CANNOT_EXEC = 126,
    NAUTILITE_NOT_FOUND = 127,
};


int main(int argc, char** argv) {
    if (argc < 2) {
        return NAUTILITE_USAGE;
    }

    struct nautilite_result result;

    int res = nautilite_run(argv[1], argv+1, &result);
    if (res == -1) {
        warn("run failed");
        return NAUTILITE_RUNTIME_ERROR;
    }

    return 0;
}