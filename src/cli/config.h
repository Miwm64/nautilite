#ifndef NAUTILITE_CONFIG_H
#define NAUTILITE_CONFIG_H

#include <stdbool.h>
#include <stdint.h>

#include <nautilite/nautilite.h>

struct nautilite_config {
    struct {
        bool pid;
        bool uts;
        bool net;
        bool mnt;
    } namespaces;
    struct {
        uint64_t memory_bytes;
        int pids_max;
        int cpu_percent;
    } limits;
    struct nautilite_filesystem* filesystem;
};

void free_config(struct nautilite_config* config);
int load_config(const char* path, struct nautilite_config* config);
const char* unsupported_setting(const struct nautilite_config* config);

#endif
