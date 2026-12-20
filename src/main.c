// Compile : gcc -Wall -Wextra -O2 -g -Iinclude -o build/main src/main.c src/io.c

#define _GNU_SOURCE

// 커스텀 헤더
#include "io.h"

// C 표준 헤더
#include <errno.h>
#include <signal.h>
#include <stdlib.h>

// POSIX 기본 시스템 인터페이스 헤더
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

// 시스템/커널 저수준 타입 및 제어 헤더
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>

#define BUF_SIZE 0x1000
#define SIGNAL_NAME(n) case n: return #n;

const char *signame(int sig) {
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

// 셀프 파이프 쓰는 쪽
static int sig_pipe_w = -1;

// 시그널 핸들러: 시그널 번호 1바이트를 파이프에 씀
static void on_signal(int sig) {
    if (sig_pipe_w < 0) return;
    int err = errno;
    unsigned char b = (unsigned char)sig;
    ssize_t r = write(sig_pipe_w, &b, 1);
    (void)r;
    errno = err;
}

// 바깥 터미널 크기를 안쪽 터미널에 복사
static void sync_winsize(int master_fd) {
    struct winsize ws;
    if (ioctl(0, TIOCGWINSZ, &ws) < 0) fputf(2, "Error: ioctl - TIOCGWINSZ (%d)\n", errno);
    else if (ioctl(master_fd, TIOCSWINSZ, &ws) < 0) fputf(2, "Error: ioctl - TIOCSWINSZ (%d)\n", errno);
}

int main(int argc, char *argv[], char *envp[]) {
    int err; // 레이스 컨디션 방지 errno 저장
    int exit_code;
    int sig;
    // 바이너리가 인자로 전달됐는지 확인
    if (argc < 2) {
        fputf(2, "Usage: %s <binary> [args...]\n", argv[0]);
        return 1;
    }
    // 바이너리 경로
    const char *binary = argv[1];
    // pty 준비
    int master_fd = posix_openpt(O_RDWR | O_NOCTTY);
    if (master_fd < 0) {
        err = errno;
        fputf(2, "Error: posix_openpt (%d)\n", err);
        return 1;
    }
    if (grantpt(master_fd) < 0) {
        err = errno;
        fputf(2, "Error: grantpt (%d)\n", err);
        close(master_fd);
        return 1;
    }
    if (unlockpt(master_fd) < 0) {
        err = errno;
        fputf(2, "Error: unlockpt (%d)\n", err);
        close(master_fd);
        return 1;
    }
    const char *slave_name = ptsname(master_fd);
    if (slave_name == NULL) {
        err = errno;
        fputf(2, "Error: ptsname (%d)\n", err);
        close(master_fd);
        return 1;
    }
    // 터미널 창 크기 설정
    if (isatty(0)) {
        sync_winsize(master_fd);
    }
    // 포크
    pid_t pid = fork();
    if (pid < 0) {
        err = errno;
        fputf(2, "Error: fork (%d)\n", err);
        close(master_fd);
        return 1;
    }
    // 대상 바이너리
    else if (pid == 0) {
        // 표준 에러 파일 디스크립터 저장 및 master 파일 디스크립터 닫기
        int errfd = fcntl(2, F_DUPFD_CLOEXEC, 3);
        close(master_fd);
        // pty 적용
        if (setsid() < 0) {
            err = errno;
            fputf(errfd, "Error: setsid (%d)\n", err);
            _exit(127); // 정리 작업 생략하고 바로 종료 위해서
        }
        int slave_fd = open(slave_name, O_RDWR);
        if (slave_fd < 0) {
            err = errno;
            fputf(errfd, "Error: open (%d)\n", err);
            _exit(127);            
        }
        if (ioctl(slave_fd, TIOCSCTTY, 0) < 0) {
            err = errno;
            fputf(errfd, "Error: ioctl - TIOCSCTTY (%d)\n", err);
            _exit(127);
        }
        if (dup2(slave_fd, 0) < 0 || dup2(slave_fd, 1) < 0 || dup2(slave_fd, 2) < 0) {
            err = errno;
            fputf(errfd, "Error: dup2 (%d)\n", err);
            _exit(127);
        }
        if (slave_fd > 2) {
            close(slave_fd);
        }
        // 바이너리로 교체
        execve(binary, &argv[1], envp);
        // execve 실패 시
        err = errno;
        if (err == ENOENT) {
            fputf(errfd, "Error: exec - %s: not found (%d)\n", binary, err);
            _exit(127);
        }
        else if (err == EACCES) {
            fputf(errfd, "Error: exec - %s: permission denied (%d)\n", binary, err);
            _exit(126);
        }
        else if (err == ENOEXEC) {
            fputf(errfd, "Error: exec - %s: cannot execute (%d)\n", binary, err);
            _exit(126);
        }
        else {
            fputf(errfd, "Error: exec (%d)\n", err);
            _exit(127);
        }
    }
    // 래퍼
    else {
        // 셀프 파이프
        int sp[2];
        if (pipe2(sp, O_CLOEXEC | O_NONBLOCK) < 0) {
            err = errno;
            fputf(2, "Error: pipe2 (%d)\n", err);
            sp[0] = sp[1] = -1;
        }
        sig_pipe_w = sp[1];
        // 핸들러 등록
        if (sp[0] >= 0) {
            struct sigaction sa = {.sa_handler = on_signal}; // 나머지 필드는 0
            sigemptyset(&sa.sa_mask);
            sa.sa_flags = 0; // SA_RESTART 끄기
            int sigs[] = {SIGWINCH, SIGTERM, SIGINT, SIGQUIT, SIGHUP};
            for (int i=0; i<5; i++) {
                if (sigaction(sigs[i], &sa, NULL) == -1) {
                    err = errno;
                    fputf(2, "Error: sigaction (%d)\r\n", err);
                }
            }
        }
        // EPIPE 등록 - 프로그램 죽음 방지
        signal(SIGPIPE, SIG_IGN);
        // 폴링 준비
        struct pollfd fds[3];
        fds[0].fd = 0;
        fds[0].events = POLLIN;
        fds[1].fd = master_fd;
        fds[1].events = POLLIN;
        fds[2].fd = sp[0];
        fds[2].events = POLLIN;
        // 바이너리 입출력 데이터
        char buf[BUF_SIZE];
        int end_err = 0;
        ssize_t n;
        ssize_t bytes_in = 0;
        ssize_t bytes_out = 0;
        // 터미널 설정
        struct termios orig;
        struct termios raw;
        int raw_on = 0;
        if (isatty(0)) {
            if (tcgetattr(0, &orig) < 0) {
                err = errno;
                fputf(2, "Error: tcgetattr (%d)\n", err);
            }
            else {
                raw = orig;
                cfmakeraw(&raw);
                if (tcsetattr(0, TCSAFLUSH, &raw) < 0) {
                    err = errno;
                    fputf(2, "Error: tcsetattr (%d)\n", err);
                }
                else raw_on = 1;
            }
        }
        while (1) {
            // 이벤트 멀티플렉싱
            if (poll(fds, 3, -1) < 0) {
                err = errno;
                if (err == EINTR) continue;
                fputf(2, "Error: poll (%d)\r\n", err);
                end_err = 1;
                break;
            }
            // 입력 발생
            if (fds[0].fd > -1 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
                int close_in = 0;
                n = read(0, buf, BUF_SIZE);
                if (n > 0) {
                    if (writen(master_fd, buf, n) == 0) {
                        bytes_in += n;
                    }
                    else {
                        err = errno;
                        fputf(2, "Error: write (%d)\r\n", err);
                        close_in = 1;
                    }
                }
                else if (n == 0) close_in = 1;
                else {
                    err = errno;
                    if (err != EINTR) {
                        fputf(2, "Error: read (%d)\r\n", err);
                        close_in = 1;
                    }
                }
                // 입력 종료 시
                if (close_in) {
                    if (writen(master_fd, "\x04", 1) < 0) {
                        err = errno;
                        fputf(2, "Error: write (%d)\r\n", err);
                    }
                    fds[0].fd = -1;
                }
            }
            // 출력 발생
            if (fds[1].fd > -1 && (fds[1].revents & (POLLIN | POLLHUP | POLLERR))) {
                n = read(master_fd, buf, BUF_SIZE);
                if (n > 0) {
                    if (writen(1, buf, n) == 0) {
                        bytes_out += n;
                    }
                }
                else if (n == 0) break;
                else {
                    err = errno;
                    if (err == EINTR) continue;
                    if (err == EIO) break;
                    fputf(2, "Error: read (%d)\r\n", err);
                    end_err = 1;
                    break;
                }
            }
            // 시그널 발생
            if (fds[2].fd != -1 && (fds[2].revents & POLLIN)) {
                unsigned char sigs_buf[0x40];
                ssize_t k = read(sp[0], sigs_buf, sizeof(sigs_buf));
                for (ssize_t j=0; j<k; j++) {
                    int s2 = sigs_buf[j];
                    if (s2 == SIGWINCH) {
                        if (isatty(0)) sync_winsize(master_fd);
                    }
                    else {
                        if (kill(-pid, s2) < 0 && errno != ESRCH) {
                            err = errno;
                            fputf(2, "Error: kill (%d)\r\n", err);
                        }
                    }
                }
            }
        }
        // 터미널 복원
        if (raw_on) {
            if (tcsetattr(0, TCSAFLUSH, &orig) < 0) {
                err = errno;
                fputf(2, "Error: tcsetattr (%d)\n", err);
            }
        }
        // 핸들러 복구
        if (sp[0] != -1) {
            struct sigaction sa_dfl = {.sa_handler = SIG_DFL};
            sigemptyset(&sa_dfl.sa_mask);
            sa_dfl.sa_flags = 0;
            int sigs[] = {SIGWINCH, SIGTERM, SIGINT, SIGQUIT, SIGHUP};
            for (int i=0; i<5; i++) {
                sigaction(sigs[i], &sa_dfl, NULL);
            }
            // 파이프 닫기
            sig_pipe_w = -1;
            close(sp[0]);
            close(sp[1]);
        }
        // 오류로 종료 시 master 파일 디스크립터를 먼저 닫음
        if (end_err) close(master_fd);
        // 입출력 보고
        fputf(2, "Relayed in=%ld out=%ld bytes\n", bytes_in, bytes_out);
        // 바이너리 수거
        int status;
        while (waitpid(pid, &status, 0) < 0) {
            err = errno;
            if (err != EINTR) {
                fputf(2, "Error: waitpid (%d)\n", err);
                if (!end_err) close(master_fd);
                return 1;
            }
        }
        if (!end_err) close(master_fd);
        // 정상 종료 시
        if (WIFEXITED(status)) {
            exit_code = WEXITSTATUS(status);
            fputf(2, "Exited with code %d\n", exit_code);
            return exit_code;
        }
        // 시그널 종료 시
        if (WIFSIGNALED(status)) {
            sig = WTERMSIG(status);
            fputf(2, "Killed by signal %d (%s)", sig, signame(sig));
            // 코어 덤프 여부
            if (WCOREDUMP(status)) fputf(2, " (core dumped)");
            fputf(2, "\n");
            return 128+sig;
        }
    }
}