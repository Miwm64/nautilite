#include <errno.h>
#include <nautilite/nautilite.h>
#include "internal.h"

int nautilite_run(const char* path, char* const argv[]) {
    (void)path;
    (void)argv;

    errno = ENOSYS;
    create_process();
    return -1;
}