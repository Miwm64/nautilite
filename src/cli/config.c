#include <err.h>
#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tomlc17.h>
#include <unistd.h>

#include "config.h"

void free_config(struct nautilite_config* config) {
    if (config->environment) {
        for (size_t i = 0; config->environment[i]; ++i) {
            free(config->environment[i]);
        }
        free((void*)config->environment);
        config->environment = NULL;
    }

    struct nautilite_filesystem* fs = config->filesystem;
    if (!fs) {
        return;
    }
    for (size_t i = 0; i < fs->count; ++i) {
        free((void*)fs->rules[i].path);
    }
    free(fs->rules);
    free(fs);
    config->filesystem = NULL;
}

static const struct passwd* invoking_user(void) {
    uid_t uid = getuid();
    const char* sudo_uid = getenv("SUDO_UID");
    if (uid == 0 && sudo_uid) {
        if (!*sudo_uid || strspn(sudo_uid, "0123456789") != strlen(sudo_uid)) {
            return NULL;
        }
        errno = 0;
        unsigned long value = strtoul(sudo_uid, NULL, 10);
        if (errno || (uid_t)value != value) {
            return NULL;
        }
        uid = (uid_t)value;
    }
    return getpwuid(uid);
}

static char* expand_path(const toml_datum_t* value) {
    if (value->type != TOML_STRING || strlen(value->u.s) != (size_t)value->u.str.len) {
        return NULL;
    }

    const char* path = value->u.s;
    char expanded[PATH_MAX];
    if (strncmp(path, "~/", 2) == 0) {
        const struct passwd* user = invoking_user();
        if (!user || !path[2]) {
            return NULL;
        }
        const char* home = strcmp(user->pw_dir, "/") == 0 ? "" : user->pw_dir;
        int n = snprintf(expanded, sizeof(expanded), "%s%s", home, path + 1);
        if (n < 0 || (size_t)n >= sizeof(expanded)) {
            return NULL;
        }
        path = expanded;
    }
    if (path[0] != '/' || strlen(path) >= PATH_MAX) {
        return NULL;
    }
    for (const char* part = path + 1;;) {
        size_t len = strcspn(part, "/");
        if (!len || len > NAME_MAX || (len == 1 && part[0] == '.') ||
            (len == 2 && strncmp(part, "..", 2) == 0)) {
            return NULL;
        }
        if (!part[len]) {
            break;
        }
        part += len + 1;
    }
    return strdup(path);
}

static bool rules_conflict(const struct nautilite_fs_rule* a, const struct nautilite_fs_rule* b) {
    if (strcmp(a->path, b->path) == 0) {
        return a->action == b->action || a->action == NAUTILITE_DENY ||
               b->action == NAUTILITE_DENY ||
               (a->action != NAUTILITE_NOEXEC && b->action != NAUTILITE_NOEXEC);
    }

    // Check the shorter path as the potential parent.
    if (strlen(a->path) > strlen(b->path)) {
        return rules_conflict(b, a);
    }
    size_t len = strlen(a->path);
    if (strncmp(a->path, b->path, len) != 0 || b->path[len] != '/') {
        return false;
    }
    return a->action == NAUTILITE_DENY ||
           (a->action == NAUTILITE_READONLY && b->action == NAUTILITE_ALLOW);
}

static int parse_rules(struct nautilite_filesystem* fs, const char* key,
                       const toml_datum_t* array) {
    static const char* const names[] = {[NAUTILITE_ALLOW] = "allow",
                                        [NAUTILITE_READONLY] = "readonly",
                                        [NAUTILITE_DENY] = "deny",
                                        [NAUTILITE_TMPFS] = "tmpfs",
                                        [NAUTILITE_NOEXEC] = "noexec"};
    size_t action = 0;
    while (action < sizeof(names) / sizeof(*names) && strcmp(key, names[action]) != 0) {
        ++action;
    }
    if (action == sizeof(names) / sizeof(*names) || array->type != TOML_ARRAY) {
        return -1;
    }
    if (!array->u.arr.size) {
        return 0;
    }
    struct nautilite_fs_rule* rules =
        reallocarray(fs->rules, fs->count + (size_t)array->u.arr.size, sizeof(*rules));
    if (!rules) {
        return -1;
    }
    fs->rules = rules;
    for (int i = 0; i < array->u.arr.size; ++i) {
        char* path = expand_path(&array->u.arr.elem[i]);
        if (!path) {
            return -1;
        }
        struct nautilite_fs_rule rule = {.action = (enum nautilite_fs_action)action, .path = path};
        for (size_t j = 0; j < fs->count; ++j) {
            if (rules_conflict(&rules[j], &rule)) {
                free(path);
                return -1;
            }
        }
        rules[fs->count++] = rule;
    }
    return 0;
}

static int parse_table(const char* path, const char* name, const toml_datum_t* table,
                       struct nautilite_config* config) {
    const bool namespaces = strcmp(name, "namespaces") == 0;
    const bool filesystem = strcmp(name, "filesystem") == 0;
    const bool environment = strcmp(name, "environment") == 0;
    const bool security = strcmp(name, "security") == 0;
    if (security && (table->type != TOML_TABLE || table->u.tab.size != 2)) {
        warnx("%s: security requires uid and gid", path);
        return -1;
    }
    if ((!environment && !security && !namespaces && !filesystem && strcmp(name, "limits") != 0) ||
        table->type != TOML_TABLE) {
        warnx("%s: unknown or invalid table '%s'", path, name);
        return -1;
    }

    if (environment) {
        if (config->environment) {
            warnx("%s: duplicate environment table", path);
            return -1;
        }
        config->environment = (char**)calloc((size_t)table->u.tab.size + 1, sizeof(char*));
        if (!config->environment) {
            warn("allocate environment");
            return -1;
        }
    }
    if (filesystem && !config->filesystem) {
        config->filesystem = calloc(1, sizeof(*config->filesystem));
        if (!config->filesystem) {
            return -1;
        }
    }
    for (int i = 0; i < table->u.tab.size; ++i) {
        const char* key = table->u.tab.key[i];
        const toml_datum_t* value = &table->u.tab.value[i];
        if (strlen(key) != (size_t)table->u.tab.len[i]) {
            warnx("%s: invalid key in '%s'", path, name);
            return -1;
        }
        if (environment) {
            if (!*key || strchr(key, '=') || value->type != TOML_STRING ||
                strlen(value->u.s) != (size_t)value->u.str.len) {
                warnx("%s: invalid environment entry '%s'", path, key);
                return -1;
            }
            const size_t key_len = strlen(key);
            const size_t value_len = strlen(value->u.s);
            char* entry = malloc(key_len + value_len + 2);
            if (!entry) {
                warn("allocate environment entry");
                return -1;
            }
            memcpy(entry, key, key_len + 1);
            entry[key_len] = '=';
            memcpy(entry + key_len + 1, value->u.s, value_len + 1);
            config->environment[i] = entry;
        } else if (security) {
            if (value->type != TOML_INT64 || value->u.int64 <= 0 || value->u.int64 >= UINT32_MAX ||
                (strcmp(key, "uid") != 0 && strcmp(key, "gid") != 0)) {
                warnx("%s: invalid security.%s (expected non-root uid and gid)", path, key);
                return -1;
            }
            if (strcmp(key, "uid") == 0) {
                config->security.uid = (uid_t)value->u.int64;
            } else {
                config->security.gid = (gid_t)value->u.int64;
            }
            config->security.set_identity = true;
        } else if (filesystem) {
            if (parse_rules(config->filesystem, key, value) != 0) {
                warnx("%s: invalid or conflicting filesystem.%s", path, key);
                return -1;
            }
        } else if (namespaces) {
            if (value->type != TOML_BOOLEAN) {
                warnx("%s: expected boolean for '%s.%s'", path, name, key);
                return -1;
            }
            if (strcmp(key, "pid") == 0) {
                config->namespaces.pid = value->u.boolean;
            } else if (strcmp(key, "uts") == 0) {
                config->namespaces.uts = value->u.boolean;
            } else if (strcmp(key, "net") == 0) {
                config->namespaces.net = value->u.boolean;
            } else if (strcmp(key, "mnt") == 0) {
                config->namespaces.mnt = value->u.boolean;
            } else {
                warnx("%s: unknown key '%s.%s'", path, name, key);
                return -1;
            }
        } else {
            if (value->type != TOML_INT64 || value->u.int64 <= 0) {
                warnx("%s: expected positive integer for '%s.%s'", path, name, key);
                return -1;
            }
            if (strcmp(key, "memory_bytes") == 0) {
                config->limits.ram_size_max = (uint64_t)value->u.int64;
            } else if (strcmp(key, "pids_max") == 0 || strcmp(key, "cpu_percent") == 0 ||
                       strcmp(key, "timeout_ms") == 0) {
                if (value->u.int64 > INT_MAX) {
                    warnx("%s: limits.%s exceeds %d", path, key, INT_MAX);
                    return -1;
                }
                if (strcmp(key, "pids_max") == 0) {
                    config->limits.pids_max = (int)value->u.int64;
                } else if (strcmp(key, "timeout_ms") == 0) {
                    config->limits.timeout_ms = (int)value->u.int64;
                } else {
                    config->limits.cpu_percent = (int)value->u.int64;
                }
            } else {
                warnx("%s: unknown key '%s.%s'", path, name, key);
                return -1;
            }
        }
    }
    return 0;
}

int load_config(const char* path, struct nautilite_config* config) {
    FILE* file = fopen(path, "r");
    if (!file) {
        warn("cannot open '%s'", path);
        return -1;
    }
    toml_result_t doc = toml_parse_file(file);
    (void)fclose(file);
    struct nautilite_config parsed = {0};
    int rc = -1;
    if (!doc.ok) {
        warnx("%s: %s", path, doc.errmsg);
        goto done;
    }
    const toml_datum_t* root = &doc.toptab;
    for (int i = 0; i < root->u.tab.size; ++i) {
        const char* name = root->u.tab.key[i];
        if (strlen(name) != (size_t)root->u.tab.len[i]) {
            warnx("%s: invalid table name", path);
            goto done;
        }
        if (parse_table(path, name, &root->u.tab.value[i], &parsed) != 0) {
            goto done;
        }
    }
    if (parsed.filesystem && !parsed.namespaces.mnt) {
        warnx("%s: filesystem requires namespaces.mnt=true", path);
        goto done;
    }
    *config = parsed;
    rc = 0;
done:
    if (rc != 0) {
        free_config(&parsed);
    }
    toml_free(doc);
    return rc;
}
