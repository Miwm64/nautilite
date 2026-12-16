#ifndef NAUTILITE_H
#define NAUTILITE_H

enum termination_type {
    TERMINATION_EXITED,
    TERMINATION_SIGNALED
};

struct nautilite_result {
    enum termination_type type;
    int value;
};

int nautilite_run(const char* path, char* const argv[], struct nautilite_result* result);

#endif
