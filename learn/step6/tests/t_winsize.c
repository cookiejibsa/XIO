// 자기 터미널(fd 0)의 창 크기를 출력
#include <stdio.h>
#include <sys/ioctl.h>
int main(void) { struct winsize ws; if (ioctl(0, TIOCGWINSZ, &ws) == -1) { perror("TIOCGWINSZ"); return 1; } printf("rows=%d cols=%d\n", ws.ws_row, ws.ws_col); return 0; }
