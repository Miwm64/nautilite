#include <nautilite/nautilite.h>
#include <errno.h>


int nautilite_run(const char *path, char *const argv[]) {
    (void)path;
    (void)argv;

    errno = ENOSYS;
    return -1;
}