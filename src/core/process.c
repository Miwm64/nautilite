#include <errno.h>
#include <nautilite/nautilite.h>


int nautilite_run(const char* path, char* const argv[]) {
    (void)path;
    (void)argv;

    errno = ENOSYS;
    return -1;
}