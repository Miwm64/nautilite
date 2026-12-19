#ifndef NAUTILITE_CONFIG_H
#define NAUTILITE_CONFIG_H

#include <nautilite/nautilite.h>

struct nautilite_config {
    struct nautilite_namespaces namespaces;
    struct nautilite_limits limits;
    struct nautilite_filesystem* filesystem;
    struct nautilite_security security;
    char** environment;
};

void free_config(struct nautilite_config* config);
int load_config(const char* path, struct nautilite_config* config);

#endif
