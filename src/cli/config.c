#include <err.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <tomlc17.h>

#include "config.h"

static int parse_table(const char* path, const char* name, const toml_datum_t* table,
                       struct nautilite_config* config) {
    const bool namespaces = strcmp(name, "namespaces") == 0;
    if ((!namespaces && strcmp(name, "limits") != 0) || table->type != TOML_TABLE) {
        warnx("%s: unknown or invalid table '%s'", path, name);
        return -1;
    }

    for (int i = 0; i < table->u.tab.size; ++i) {
        const char* key = table->u.tab.key[i];
        const toml_datum_t* value = &table->u.tab.value[i];
        if (strlen(key) != (size_t)table->u.tab.len[i]) {
            warnx("%s: invalid key in '%s'", path, name);
            return -1;
        }
        if (namespaces) {
            if (value->type != TOML_BOOLEAN) {
                warnx("%s: expected boolean for '%s.%s'", path, name, key);
                return -1;
            }
            if (strcmp(key, "pid") == 0)
                config->namespaces.pid = value->u.boolean;
            else if (strcmp(key, "uts") == 0)
                config->namespaces.uts = value->u.boolean;
            else if (strcmp(key, "net") == 0)
                config->namespaces.net = value->u.boolean;
            else if (strcmp(key, "mnt") == 0)
                config->namespaces.mnt = value->u.boolean;
            else {
                warnx("%s: unknown key '%s.%s'", path, name, key);
                return -1;
            }
        } else {
            if (value->type != TOML_INT64 || value->u.int64 <= 0) {
                warnx("%s: expected positive integer for '%s.%s'", path, name, key);
                return -1;
            }
            if (strcmp(key, "memory_bytes") == 0)
                config->limits.memory_bytes = (uint64_t)value->u.int64;
            else if (strcmp(key, "pids_max") == 0) {
                if (value->u.int64 > INT_MAX) {
                    warnx("%s: limits.pids_max exceeds %d", path, INT_MAX);
                    return -1;
                }
                config->limits.pids_max = (int)value->u.int64;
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
        if (parse_table(path, name, &root->u.tab.value[i], &parsed) != 0)
            goto done;
    }
    *config = parsed;
    rc = 0;
done:
    toml_free(doc);
    return rc;
}

const char* unsupported_setting(const struct nautilite_config* config) {
    if (config->namespaces.pid)
        return "namespaces.pid";
    if (config->namespaces.uts)
        return "namespaces.uts";
    if (config->namespaces.net)
        return "namespaces.net";
    if (config->namespaces.mnt)
        return "namespaces.mnt";
    if (config->limits.memory_bytes)
        return "limits.memory_bytes";
    if (config->limits.pids_max)
        return "limits.pids_max";
    return NULL;
}
