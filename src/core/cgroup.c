#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>

#include <nautilite/nautilite.h>
#include "internal.h"

int create_cgroup(struct nautilite_cgroup *cg) {
    snprintf(cg->path, sizeof(cg->path),
         "/sys/fs/cgroup/nautilite/container-%d", getpid());

    if (mkdir(cg->path, 0755) == -1) {
        return -1;
    }

    return 0;
}

int configure_cgroup(const struct nautilite_cgroup *cg, const struct nautilite_limits *limits) {
    return 0;
}