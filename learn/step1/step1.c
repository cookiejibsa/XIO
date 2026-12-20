// Compile : gcc -Wall -Wextra -g -o step1 step1.c util.c

#include "util.h"
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>

#define SIGNAL_NAME(n) case n: return #n;

const char *sig_name(int sig) {
    switch (sig) {
        SIGNAL_NAME(SIGHUP)
        SIGNAL_NAME(SIGINT)
        SIGNAL_NAME(SIGQUIT)
        SIGNAL_NAME(SIGILL)
        SIGNAL_NAME(SIGTRAP)
        SIGNAL_NAME(SIGABRT)
        SIGNAL_NAME(SIGBUS)
        SIGNAL_NAME(SIGFPE)
        SIGNAL_NAME(SIGKILL)
        SIGNAL_NAME(SIGSEGV)
        SIGNAL_NAME(SIGPIPE)
        SIGNAL_NAME(SIGALRM)
        SIGNAL_NAME(SIGTERM)
        default: return "UNKNOWN";
    }
}

int main(int argc, char *argv[], char *envp[]) {
    // 인자 없음
    if (argc < 2) {
        put_str(2, "usage: ");
        put_str(2, argv[0]);
        put_str(2, " <binary> [args...]\n");

        return 1;
    }

    const char *binary = argv[1];

    // 프로세스 복제
    pid_t pid;
    pid = fork();

    // 복제 실패
    if (pid < 0) {
        int err = errno;

        put_str(2, "[wrapper] fork error: errno=");
        put_num(2, err);
        put_str(2, "\n");

        return 1;
    }
    
    // 자식 프로세스 영역
    else if (pid == 0) {
        execve(binary, &argv[1], envp);
        // 실패
        int err = errno;

        put_str(2, "[wrapper] exec error: errno=");
        put_num(2, err);
        put_str(2, "\n");

        _exit(127);
    }
    
    // 부모 프로세스 영역
    else {
        int status;

        // 블로킹 대기
        while (waitpid(pid, &status, 0) < 0) {
            // EINTR 처리
            if (errno == EINTR) {
                continue;
            }

            // 대기 실패 (EINTR이 아닌 진짜 에러)
            int err = errno;

            put_str(2, "[wrapper] waitpid error: errno=");
            put_num(2, err);
            put_str(2, "\n");

            return 1;
        }

        // 정상 종료
        if (WIFEXITED(status)) {
            int exit_code = WEXITSTATUS(status);

            put_str(2, "[wrapper] exited with code ");
            put_num(2, exit_code);
            put_str(2, "\n");

            return exit_code;
        }

        // 시그널 종료
        else if (WIFSIGNALED(status)) {            
            int sig = WTERMSIG(status);
            
            put_str(2, "[wrapper] killed by signal ");
            put_num(2, sig);
            put_str(2, " (");
            put_str(2, sig_name(sig));
            put_str(2, ")");
            
            // 코어 덤프 여부
            if (WCOREDUMP(status)) {
                put_str(2, " (core dumped)");
            }

            put_str(2, "\n");

            return 128+sig;
        }
    }
    
    return 0;
}