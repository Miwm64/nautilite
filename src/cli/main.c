#include <err.h>
#include <errno.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config.h"
#include <nautilite/nautilite.h>

enum nautilite_exit_code {
    NAUTILITE_USAGE = 2,
    NAUTILITE_RUNTIME_ERROR = 125,
    NAUTILITE_CANNOT_EXEC = 126,
    NAUTILITE_NOT_FOUND = 127,
};


static int error_exit_code(int error) {
    switch (error) {
    case ENOENT:
    case ENOTDIR:
        return NAUTILITE_NOT_FOUND;
    case EACCES:
    case ENOEXEC:
    case EISDIR:
    case ETXTBSY:
    case ELOOP:
    case ENAMETOOLONG:
    case E2BIG:
        return NAUTILITE_CANNOT_EXEC;
    default:
        return NAUTILITE_RUNTIME_ERROR;
    }
}

static uint32_t sudo_id(const char* name) {
    const char* text = getenv(name);
    if (!text || !*text || strspn(text, "0123456789") != strlen(text)) {
        return 0;
    }
    const unsigned long value = strtoul(text, NULL, 10);
    return value < UINT32_MAX ? (uint32_t)value : 0;
}

int main(int argc, char** argv) {
    static const struct option options[] = {
        {"help", no_argument, NULL, 'h'},
        {"config", required_argument, NULL, 'c'},
        {0},
    };
    const char* path = NULL;
    int opt;
    opterr = 0;
    while ((opt = getopt_long(argc, argv, "+:hc:", options, NULL)) != -1) {
        switch (opt) {
        case 'h':
            (void)puts("Usage: nautilite [options] [--] PROGRAM [ARG...]\n"
                       "\n  -h, --help         Show help\n"
                       "  -c, --config FILE  Load TOML settings");
            return 0;
        case 'c':
            if (path || !*optarg) {
                warnx("%s", path ? "duplicate config option" : "empty config path");
                return NAUTILITE_USAGE;
            }
            path = optarg;
            break;
        case ':':
            warnx("option '%s' requires an argument", argv[optind - 1]);
            return NAUTILITE_USAGE;
        default:
            warnx("unknown option '%s'", argv[optind - 1]);
            return NAUTILITE_USAGE;
        }
    }

    char** command = argv + optind;
    if (!command[0] || !*command[0]) {
        warnx("missing program");
        return NAUTILITE_USAGE;
    }

    struct nautilite_config config = {0};
    if (path && load_config(path, &config) == -1) {
        return NAUTILITE_USAGE;
    }

    if (!config.security.set_identity && geteuid() == 0) {
        config.security.uid = sudo_id("SUDO_UID");
        config.security.gid = sudo_id("SUDO_GID");
        if (!config.security.uid || !config.security.gid) {
            warnx("running as root requires non-root security.uid and security.gid or sudo "
                  "credentials");
            free_config(&config);
            return NAUTILITE_USAGE;
        }
        config.security.set_identity = true;
    }

    struct nautilite_options run_options = {.environment = config.environment,
                                            .security = config.security,
                                            .filesystem = config.filesystem,
                                            .namespaces =
                                                {
                                                    config.namespaces.pid,
                                                    config.namespaces.uts,
                                                    config.namespaces.net,
                                                    config.namespaces.mnt,
                                                },
                                            .limits = {
                                                .ram_size_max = config.limits.memory_bytes,
                                                .pids_max = config.limits.pids_max,
                                                .cpu_percent = config.limits.cpu_percent,
                                            }};
    struct nautilite_result result;

    const int rc = nautilite_run(command[0], command, &run_options, &result);
    free_config(&config);
    if (rc == -1) {
        if (result.failure == NAUTILITE_SETUP) {
            warn("child setup failed: %s", result.detail);
            return NAUTILITE_RUNTIME_ERROR;
        }
        const int code =
            result.failure == NAUTILITE_EXEC ? error_exit_code(errno) : NAUTILITE_RUNTIME_ERROR;
        if (result.failure == NAUTILITE_EXEC && result.detail[0]) {
            warn("cannot run %s: %s", command[0], result.detail);
        } else if (result.failure == NAUTILITE_EXEC) {
            warn("execve '%s'", command[0]);
        } else if (result.detail[0]) {
            warn("%s", result.detail);
        } else {
            warn("cannot run %s", command[0]);
        }
        return code;
    }

    if (result.type == TERMINATION_SIGNALED) {
        // Follow the shell convention for signal termination.
        return result.value + 128;
    }
    return result.value;
}
