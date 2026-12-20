// Compile : gcc -Wall -Wextra -g -o step3 step3.c util.c

#include "util.h"
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>

#define BUF_SIZE 4096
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
    int err; // errno 담는 변수
    int fd_in[2]; // 입력 용 파이프
    int fd_out[2]; // 출력 용 파이프
    pid_t pid; // pid 담아 래퍼/바이너리 구분
    struct pollfd fds[2]; // poll 구조체
    ssize_t n; // 읽기/쓰기 바이트 수
    char buf[BUF_SIZE]; // 데이터 버퍼
    size_t total_in = 0; // 입력한 총 데이터 바이트 수
    size_t total_out = 0; // 출력한 총 데이터 바이트 수
    int close_in; // 입력 종료 여부
    int status; // waitpid 결과 저장
    int exit_code; // 종료 코드
    int sig; // 시그널 종료 코드
    // 실행할 바이너리 안주어짐
    if (argc < 2) {
        put_str(2, "usage: ");
        put_str(2, argv[0]);
        put_str(2, " <binary> [args...]\n");
        return 1;
    }
    const char *binary = argv[1];
    // 파이프 실패 시
    if (pipe(fd_in) == -1 || pipe(fd_out) == -1) {
        err = errno;
        put_str(2, "[wrapper] pipe error: errno=");
        put_num(2, err);
        put_str(2, "\n");
        return 1;
    }
    pid = fork();
    // 포크 실패 시
    if (pid < 0) {
        err = errno;
        put_str(2, "[wrapper] fork error: errno=");
        put_num(2, err);
        put_str(2, "\n");
        close(fd_in[0]);
        close(fd_in[1]);
        close(fd_out[0]);
        close(fd_out[1]);
        return 1;
    }
    // 바이너리에서
    else if (pid == 0) {
        // 안쓰는 끝 닫기
        close(fd_in[1]);
        close(fd_out[0]);
        // dup2 실패
        if (dup2(fd_in[0], 0) == -1 || dup2(fd_out[1], 1) == -1) {
            err = errno;
            put_str(2, "[wrapper] dup2 error: errno=");
            put_num(2, err);
            put_str(2, "\n");
            close(fd_in[0]);
            close(fd_out[1]);
            _exit(127);
        }
        // 원본 닫기
        close(fd_in[0]);
        close(fd_out[1]);
        // 바이너리로 교체
        execve(binary, &argv[1], envp);
        // 실패 시
        err = errno;
        put_str(2, "[wrapper] exec error: errno=");
        put_num(2, err);
        put_str(2, "\n");
        _exit(127);
    }
    // 래퍼에서
    else {
        // 안쓰는 끝 닫기
        close(fd_in[0]);
        close(fd_out[1]);
        // 감시 등록
        fds[0].fd = 0;
        fds[0].events = POLLIN;
        fds[1].fd = fd_out[0];
        fds[1].events = POLLIN;
        // 폴 루프
        while (1) {
            // 둘 다 닫히면 종료
            if (fds[0].fd == -1 && fds[1].fd == -1) {
                break;
            }
            // poll 실패 시
            if (poll(fds, 2, -1) < 0) {
                err = errno;
                if (errno == EINTR) {
                    continue;
                }
                put_str(2, "[wrapper] poll error: errno=");
                put_num(2, err);
                put_str(2, "\n");
                break;
            }
            // 래퍼 표준 입력 처리
            if (fds[0].fd != -1 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
                close_in = 0;
                n = read(0, buf, BUF_SIZE);
                // 정상적으로 입력됐을 때
                if (n > 0) {
                    // 바이너리에게 입력 전달하기
                    if (write_all(fd_in[1], buf, n) == -1) {
                        // 실패 시
                        err = errno;
                        put_str(2, "[wrapper] write error: errno=");
                        put_num(2, errno);
                        put_str(2, "\n");
                        // 입력 종료 처리
                        close_in = 1;
                    }
                    // 잘 써넣음
                    else {
                        total_in += n;
                    }
                }
                // 입력 종료 처리 (EOF)
                else if (n == 0) {
                    close_in = 1;
                }
                // 오류 발생 시
                else {
                    err = errno;
                    if (err != EINTR) {
                        put_str(2, "[wrapper] read error: errno=");
                        put_num(2, err);
                        put_str(2, "\n");
                        // 입력 종료 처리
                        close_in = 1;
                    }
                }
                if (close_in) {
                    close(fd_in[1]);
                    fd_in[1] = -1;
                    fds[0].fd = -1;
                }
            }
            // 바이너리 표준 출력 처리
            if (fds[1].fd != -1 && (fds[1].revents & (POLLIN | POLLHUP | POLLERR))) {
                n = read(fd_out[0], buf, BUF_SIZE);
                // 정상적으로 입력 받았을 때
                if (n > 0) {
                    // 표준 출력하기
                    if (write_all(1, buf, n) == -1) {
                        // 실패 시
                        err = errno;
                        put_str(2, "[wrapper] write error: errno=");
                        put_num(2, err);
                        put_str(2, "\n");
                        break;
                    }
                    total_out += n;
                }
                // EOF 처리
                else if (n == 0) {
                    break;
                }
                // 오류 시
                else {
                    err = errno;
                    if (err != EINTR) {
                        put_str(2, "[wrapper] read error: errno=");
                        put_num(2, err);
                        put_str(2, "\n");
                        break;
                    }
                }
            }
        }
        // fd 닫기
        if (fd_in[1] != -1) close(fd_in[1]);
        if (fd_out[0] != -1) close(fd_out[0]);
        // 입출력 보고
        put_str(2, "[wrapper] relayed in=");
        put_num(2, total_in);
        put_str(2, " out=");
        put_num(2, total_out);
        put_str(2, " bytes\n");
        // 바이너리 수거
        while (waitpid(pid, &status, 0) < 0) {
            err = errno;
            if (err == EINTR) {
                continue;
            }
            put_str(2, "[wrapper] waitpid error: errno=");
            put_num(2, err);
            put_str(2, "\n");
            return 1;
        }
        // 정상 종료 시
        if (WIFEXITED(status)) {
            exit_code = WEXITSTATUS(status);
            put_str(2, "[wrapper] exited with code ");
            put_num(2, exit_code);
            put_str(2, "\n");
            return exit_code;
        }
        // 시그널 종료 시
        if (WIFSIGNALED(status)) {
            sig = WTERMSIG(status);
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
}