#include <string.h>
#include <unistd.h>


int main(void) {
    char* text = "Hello, World!\n";
    write(1, text, strlen(text));
    return 0;
}