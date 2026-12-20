// fd 0, 1, 2가 터미널인지 stderr로 보고
#include <stdio.h>
#include <unistd.h>
int main(void) {
    fprintf(stderr, "isatty: stdin=%d stdout=%d stderr=%d\n", isatty(0), isatty(1), isatty(2));
    return 0;
}
