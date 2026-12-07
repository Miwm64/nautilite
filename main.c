#include <string.h>
#include <unistd.h>


int main(void) {
    char* text = "Hello, World!\n";
    long s = write(1, text, strlen(text));
    if (s == 0) {
        return 1;
    }
    return 0;
}