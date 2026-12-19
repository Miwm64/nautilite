#include <string.h>

int main(int argc, char** argv) {
    if (argc == 4 && strcmp(argv[1], "multiple") == 0) {
        return strcmp(argv[2], "first") != 0 || strcmp(argv[3], "second") != 0;
    }

    if (argc == 3 && strcmp(argv[1], "spaces") == 0) {
        return strcmp(argv[2], "two words") != 0;
    }

    if (argc == 3 && strcmp(argv[1], "empty") == 0) {
        return argv[2][0] != '\0';
    }

    return 1;
}
