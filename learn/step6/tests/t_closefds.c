// 표준 입출력을 모두 닫은 뒤 1초 더 일하고 종료 코드 0으로 끝남
#include <unistd.h>
int main(void) {
    write(1, "closing\n", 8);
    close(0);
    close(1);
    close(2);
    sleep(1);
    return 0;
}
