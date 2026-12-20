// 줄바꿈 없는 프롬프트 출력 후 입력 대기
#include <stdio.h>
int main(void) {
    char buf[64];
    printf("name: ");
    if (fgets(buf, sizeof buf, stdin) == NULL)
        return 1;
    printf("hi, %s", buf);
    return 0;
}
