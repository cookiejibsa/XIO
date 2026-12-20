// 자기 프로세스의 시그널 상태(무시/핸들러가 설정된 시그널, 막힌 시그널)를 출력
#define _GNU_SOURCE
#include <stdio.h>
#include <signal.h>
#include <string.h>
int main(void) {
    sigset_t blocked;
    sigprocmask(SIG_BLOCK, NULL, &blocked);
    int any = 0;
    for (int s = 1; s < 32; s++) {
        struct sigaction sa;
        if (s == SIGKILL || s == SIGSTOP) continue;
        sigaction(s, NULL, &sa);
        if (sa.sa_handler == SIG_IGN) { printf("signal %d (%s): IGNORED\n", s, sigabbrev_np(s)); any = 1; }
        else if (sa.sa_handler != SIG_DFL) { printf("signal %d (%s): HANDLER\n", s, sigabbrev_np(s)); any = 1; }
        if (sigismember(&blocked, s)) { printf("signal %d (%s): BLOCKED\n", s, sigabbrev_np(s)); any = 1; }
    }
    if (!any) printf("all signals default, none blocked\n");
    return 0;
}
