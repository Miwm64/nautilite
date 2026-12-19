#include <errno.h>
#include <fcntl.h>
#include <linux/openat2.h>
#include <stdio.h>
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
    memcpy(dir, path + 1, strlen(path + 1) + 1);
    for (char* part = dir;;) {
        char* slash = strchr(part, '/');
        if (slash) {
            *slash = '\0';
        }
        if (!*part || !strcmp(part, ".") || !strcmp(part, "..")) {
            errno = EINVAL;
            return -1;
        }
        if (mkdir(dir, 0755) == -1 && errno != EEXIST) {
            return -1;
        }
        if (!slash) {
            return 0;
        }
        *slash = '/';
        part = slash + 1;
    }
}

static int bind_dir(int source, struct mount_attr attr, int target) {
    int tree = open_tree(source, "", AT_EMPTY_PATH | OPEN_TREE_CLONE | OPEN_TREE_CLOEXEC);
    if (tree < 0) {
        return -1;
    }

    attr.attr_set |= MOUNT_ATTR_NOSUID | MOUNT_ATTR_NODEV;
    int rc = mount_setattr(tree, "", AT_EMPTY_PATH, &attr, sizeof(attr));
    if (rc == 0) {
        rc = move_mount(tree, "", target, "", MOVE_MOUNT_F_EMPTY_PATH | MOVE_MOUNT_T_EMPTY_PATH);
    }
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
    if (source < 0) {
        return -1;
    }
    int target = open_dir(path + 1);
    if (target < 0 || bind_dir(source, (struct mount_attr){.attr_set = flags}, target) == -1) {
        return -1;
    }
    close(source);
    close(target);
    return 0;
}

static int setup_error(struct child_error* report, const char* operation, const char* path) {
    int error = errno;
    (void)snprintf(report->detail, sizeof(report->detail), "%s '%s'", operation, path);
    errno = error;
    return -1;
}

static int mount_system(struct child_error* report) {
    for (size_t i = 0; system_dirs[i]; ++i) {
        const char* path = system_dirs[i];
        char link[PATH_MAX];
        ssize_t n = readlink(path, link, sizeof(link) - 1);
        if (n >= 0) {
            link[n] = '\0';
            if (symlink(link, path + 1) == -1) {
                return setup_error(report, "create symlink", path);
            }
            continue;
        }
        if (errno == ENOENT && i != 0) {
            continue;
        }
        if (errno != EINVAL || make_dirs(path) == -1) {
            return setup_error(report, "prepare mount", path);
        }
        if (bind_host(path, MOUNT_ATTR_RDONLY) == -1) {
            return setup_error(report, "bind mount", path);
        }
    }
    return 0;
}

static bool is_beneath(const char* path, const char* parent) {
    size_t n = strlen(parent);
    return strncmp(path, parent, n) == 0 && (!path[n] || path[n] == '/');
}

static bool reserved(const char* path) {
    for (size_t i = 0; system_dirs[i]; ++i) {
        if (is_beneath(path, system_dirs[i])) {
            return true;
        }
    }
    return is_beneath(path, "/proc") || is_beneath(path, "/.old_root");
}

static int compare_rules(const void* lhs, const void* rhs) {
    const struct nautilite_fs_rule* a = lhs;
    const struct nautilite_fs_rule* b = rhs;
    int order = strcmp(a->path, b->path);
    return order ? order : (int)a->action - (int)b->action;
}

static int restrict_dir(const struct nautilite_fs_rule* rule, uint64_t flags) {
    int target = open_dir(rule->path + 1);
    if (target < 0) {
        return -1;
    }
    int rc;
    if (rule->action == NAUTILITE_NOEXEC) {
        rc = bind_dir(target, (struct mount_attr){.attr_set = MOUNT_ATTR_NOEXEC}, target);
    } else {
        char fdpath[64];
        (void)snprintf(fdpath, sizeof(fdpath), "/proc/self/fd/%d", target);
        unsigned long opts = MS_NOSUID | MS_NODEV;
        if (flags & MOUNT_ATTR_NOEXEC) {
            opts |= MS_NOEXEC;
        }
        if (rule->action == NAUTILITE_DENY) {
            opts |= MS_RDONLY | MS_NOEXEC;
        }
        rc = mount("tmpfs", fdpath, "tmpfs", opts,
                   rule->action == NAUTILITE_DENY ? "mode=0000" : "mode=1777");
    }
    int error = errno;
    close(target);
    errno = error;
    return rc;
}

static int apply_rule(const struct nautilite_fs_rule* rules, size_t i) {
    const struct nautilite_fs_rule* rule = &rules[i];
    uint64_t flags = 0;
    bool host = false;
    // The nearest mount determines the backing directory. Noexec carries down.
    for (size_t j = 0; j < i; ++j) {
        if (!is_beneath(rule->path, rules[j].path)) {
            continue;
        }
        enum nautilite_fs_action parent = rules[j].action;
        if (parent == NAUTILITE_DENY ||
            (parent == NAUTILITE_READONLY && rule->action == NAUTILITE_ALLOW) ||
            (!strcmp(rule->path, rules[j].path) &&
             (rule->action != NAUTILITE_NOEXEC || parent == NAUTILITE_NOEXEC))) {
            errno = EINVAL;
            return -1;
        }
        if (parent == NAUTILITE_NOEXEC) {
            flags |= MOUNT_ATTR_NOEXEC;
        } else {
            host = parent != NAUTILITE_TMPFS;
        }
    }

    // Only populate private tmpfs directories. Host targets must already exist.
    if (!host && make_dirs(rule->path) == -1) {
        return -1;
    }
    if (rule->action == NAUTILITE_ALLOW || rule->action == NAUTILITE_READONLY) {
        if (rule->action == NAUTILITE_READONLY) {
            flags |= MOUNT_ATTR_RDONLY;
        }
        return bind_host(rule->path, flags);
    }
    return restrict_dir(rule, flags);
}

static int prepare_root(const char* root, const struct nautilite_filesystem* fs,
                        struct child_error* report) {
    if (mount("tmpfs", root, "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755") == -1 ||
        chdir(root) == -1) {
        return setup_error(report, "prepare tmpfs root", root);
    }

    for (size_t i = 0; i < fs->count; ++i) {
        if ((unsigned)fs->rules[i].action > NAUTILITE_NOEXEC || !fs->rules[i].path ||
            reserved(fs->rules[i].path)) {
            errno = EINVAL;
            return setup_error(report, "validate rule", fs->rules[i].path ? fs->rules[i].path : "");
        }
        if (make_dirs(fs->rules[i].path) == -1) {
            return setup_error(report, "create directory", fs->rules[i].path);
        }
    }
    if (mount_system(report) == -1) {
        return -1;
    }

    if (!fs->count) {
        return 0;
    }
    struct nautilite_fs_rule* rules = reallocarray(NULL, fs->count, sizeof(*rules));
    if (!rules) {
        return setup_error(report, "allocate rules for", root);
    }
    memcpy(rules, fs->rules, fs->count * sizeof(*rules));
    // Apply parent mounts before their descendants.
    qsort(rules, fs->count, sizeof(*rules), compare_rules);
    int rc = 0;
    static const char* const operations[] = {[NAUTILITE_ALLOW] = "bind mount",
                                             [NAUTILITE_READONLY] = "bind mount read-only",
                                             [NAUTILITE_DENY] = "mask",
                                             [NAUTILITE_NOEXEC] = "set noexec on",
                                             [NAUTILITE_TMPFS] = "mount tmpfs at"};
    for (size_t i = 0; i < fs->count; ++i) {
        if (apply_rule(rules, i) == -1) {
            rc = setup_error(report, operations[rules[i].action], rules[i].path);
            break;
        }
    }
    free(rules);
    return rc;
}

static int mount_proc(const char* target, struct child_error* report) {
    if (mount("proc", target, "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) == -1) {
        return setup_error(report, "mount procfs at", "/proc");
    }
    return 0;
}

int setup_filesystem(const char* root, const struct nautilite_filesystem* fs, bool pid,
                     struct child_error* report) {
    if (!fs) {
        return pid ? mount_proc("/proc", report) : 0;
    }

    // Sandbox parents must remain traversable after dropping the launcher identity.
    const mode_t mask = umask(0022);
    const int rc = prepare_root(root, fs, report);
    umask(mask);
    if (rc == -1) {
        return -1;
    }

    if (pid) {
        if (mkdir("proc", 0555) == -1) {
            return setup_error(report, "create directory", "/proc");
        }
        if (mount_proc("proc", report) == -1) {
            return -1;
        }
    }

    if (mkdir(".old_root", 0700) == -1 || syscall(SYS_pivot_root, ".", ".old_root") == -1) {
        return setup_error(report, "pivot_root", root);
    }
    if (chdir("/") == -1 || umount2("/.old_root", MNT_DETACH) == -1 || rmdir("/.old_root") == -1) {
        return setup_error(report, "detach old root", "/.old_root");
    }

    // Keep the child error pipe available until execve.
    if (close_range(3, ~0U, CLOSE_RANGE_CLOEXEC) == -1) {
        return setup_error(report, "mark descriptors close-on-exec for", "/");
    }
    return 0;
}
