#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc != 4) {
        return 1;
    }
    const uid_t uid = (uid_t)strtoul(argv[1], NULL, 10);
    const gid_t gid = (gid_t)strtoul(argv[2], NULL, 10);
    uid_t ru, eu, su;
    gid_t rg, eg, sg;
    if (getresuid(&ru, &eu, &su) || ru != uid || eu != uid || su != uid ||
        getresgid(&rg, &eg, &sg) || rg != gid || eg != gid || sg != gid) {
        return 2;
    }
    if (argv[3][0] == '1' && getgroups(0, NULL) != 0) {
        return 3;
    }
    if (prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) != 1) {
        return 4;
    }
    if (setuid(0) != -1 || (errno != EPERM && errno != EINVAL)) {
        return 5;
    }
    FILE* status = fopen("/proc/self/status", "r");
    if (!status) {
        return 6;
    }
    char line[256];
    while (fgets(line, sizeof(line), status)) {
        fputs(line, stdout);
    }
    return fclose(status) != 0;
}
