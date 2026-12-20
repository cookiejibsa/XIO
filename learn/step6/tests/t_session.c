// 자신의 pid, 프로세스 그룹, 세션, 제어 터미널 정보를 stderr로 출력
#define _GNU_SOURCE
#include <stdio.h>
#include <unistd.h>
int main(void) {
    char *tty = ttyname(0);
    fprintf(stderr, "pid=%d ppid=%d pgid=%d sid=%d tty=%s foreground_pgid=%d\n",
            getpid(), getppid(), getpgrp(), getsid(0), tty ? tty : "(none)", tcgetpgrp(0));
    return 0;
}
