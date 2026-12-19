#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/openat2.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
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

static int bind_dir(int source, int target, uint64_t flags) {
    int tree = open_tree(source, "", AT_EMPTY_PATH | OPEN_TREE_CLONE | OPEN_TREE_CLOEXEC);
    if (tree < 0)
        return -1;

    struct mount_attr attr = {.attr_set = MOUNT_ATTR_NOSUID | MOUNT_ATTR_NODEV | flags};
    int rc = mount_setattr(tree, "", AT_EMPTY_PATH, &attr, sizeof(attr));
    if (rc == 0)
        rc = move_mount(tree, "", target, "", MOVE_MOUNT_F_EMPTY_PATH | MOVE_MOUNT_T_EMPTY_PATH);
    int error = errno;
    close(tree);
    errno = error;
    return rc;
}

static const char* const system_dirs[] = {"/usr", "/bin", "/sbin", "/lib", "/lib64", NULL};

static int open_dir(const char* path) {
    const struct open_how how = {.flags = O_PATH | O_DIRECTORY | O_CLOEXEC,
                                 .resolve = RESOLVE_NO_SYMLINKS};
    return (int)syscall(SYS_openat2, AT_FDCWD, path, &how, sizeof(how));
}

static int bind_host(const char* path, uint64_t flags) {
    int source = open_dir(path);
    if (source < 0)
        return -1;
    int target = open_dir(path + 1);
    if (target < 0 || bind_dir(source, target, flags) == -1)
        return -1;
    close(source);
    close(target);
    return 0;
}

static int mount_system(void) {
    for (size_t i = 0; system_dirs[i]; ++i) {
        const char* path = system_dirs[i];
        char link[PATH_MAX];
        ssize_t n = readlink(path, link, sizeof(link) - 1);
        if (n >= 0) {
            link[n] = '\0';
            if (symlink(link, path + 1) == -1)
                return -1;
            continue;
        }
        if (errno == ENOENT && i != 0)
            continue;
        if (errno != EINVAL || make_dirs(path) == -1)
            return -1;
        if (bind_host(path, MOUNT_ATTR_RDONLY) == -1)
            return -1;
    }
    return 0;
}

static bool beneath(const char* path, const char* parent) {
    size_t n = strlen(parent);
    return strncmp(path, parent, n) == 0 && (!path[n] || path[n] == '/');
}

static bool reserved(const char* path) {
    for (size_t i = 0; system_dirs[i]; ++i) {
        if (beneath(path, system_dirs[i]))
            return true;
    }
    return beneath(path, "/proc") || beneath(path, "/.old_root");
}

static int compare_rules(const void* lhs, const void* rhs) {
    const struct nautilite_fs_rule* a = lhs;
    const struct nautilite_fs_rule* b = rhs;
    return strcmp(a->path, b->path);
}

int setup_filesystem(const char* root, const struct nautilite_filesystem* fs) {
    if (mount("tmpfs", root, "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755") == -1 || chdir(root) == -1)
        return -1;

    for (size_t i = 0; i < fs->count; ++i) {
        if (!fs->rules[i].path || reserved(fs->rules[i].path)) {
            errno = EINVAL;
            return -1;
        }
        if (make_dirs(fs->rules[i].path) == -1)
            return -1;
    }
    if (mount_system() == -1)
        return -1;

    // The child has a private copy. Mount parents before their descendants.
    if (fs->count > 1)
        qsort(fs->rules, fs->count, sizeof(*fs->rules), compare_rules);
    for (size_t i = 0; i < fs->count; ++i) {
        const struct nautilite_fs_rule* rule = &fs->rules[i];
        if (rule->action == NAUTILITE_ALLOW || rule->action == NAUTILITE_READONLY) {
            uint64_t flags = rule->action == NAUTILITE_READONLY ? MOUNT_ATTR_RDONLY : 0;
            if (bind_host(rule->path, flags) == -1)
                return -1;
        }
    }
    return 0;
}
