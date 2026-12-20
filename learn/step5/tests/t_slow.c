// 1초 간격으로 3줄 출력
#include <stdio.h>
#include <unistd.h>
int main(void) {
    for (int i = 1; i <= 3; i++) {
        printf("line %d\n", i);
        sleep(1);
    }
    return 0;
}
