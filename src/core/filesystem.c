#include <errno.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include "internal.h"

static int make_dirs(const char* path) {
    char dir[PATH_MAX];
    if (path[0] != '/' || strlen(path) >= sizeof(dir)) {
        errno = EINVAL;
        return -1;
    }
    strcpy(dir, path + 1);
    for (char* part = dir;;) {
        char* slash = strchr(part, '/');
        if (slash)
            *slash = '\0';
        if (!*part || !strcmp(part, ".") || !strcmp(part, "..")) {
            errno = EINVAL;
            return -1;
        }
        if (mkdir(dir, 0755) == -1 && errno != EEXIST)
            return -1;
        if (!slash)
            return 0;
        *slash = '/';
        part = slash + 1;
    }
}

int setup_filesystem(const char* root, const struct nautilite_filesystem* fs) {
    if (mount("tmpfs", root, "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755") == -1 || chdir(root) == -1)
        return -1;

    for (size_t i = 0; i < fs->count; ++i) {
        if (make_dirs(fs->rules[i].path) == -1)
            return -1;
    }
    return 0;
}
