// Compile : gcc -Wall -Wextra -O2 -g -o step5 step5.c util.c

#define _GNU_SOURCE
#include "util.h"
#include <sys/types.h>
#include <unistd.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <poll.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>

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

static void make_raw(struct termios *t) {
    t->c_iflag &= ~(ICRNL | IXON | INLCR | IGNCR | ISTRIP | BRKINT | IGNBRK | PARMRK);
    t->c_oflag &= ~OPOST;
    t->c_cflag &= ~(CSIZE | PARENB);
    t->c_cflag |= CS8;
    t->c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    t->c_cc[VMIN] = 1;
    t->c_cc[VTIME] = 0;
}

int main(int argc, char *argv[], char *envp[]) {
    int err;
    int exit_code;
    int sig;

    if (argc < 2) {
        putf(2, "usage: %s <binary> [args...]\n", argv[0]);
        return 1;
    }
    // 프로그램 경로
    const char *binary = argv[1];
    
    // pty 준비
    int master_fd = posix_openpt(O_RDWR | O_NOCTTY);
    if (master_fd < 0) {
        err = errno;
        putf(2, "[wrapper] posix_openpt error: errno=%d\n", err);
        return 1;
    }
    if (grantpt(master_fd) < 0) {
        err = errno;
        putf(2, "[wrapper] grantpt error: errno=%d\n", err);
        close(master_fd);
        return 1;
    }
    if (unlockpt(master_fd) < 0) {
        err = errno;
        putf(2, "[wrapper] unlockpt error: errno=%d\n", err);
        close(master_fd);
        return 1;
    }
    char *slave_name = ptsname(master_fd);
    if (!slave_name) {
        err = errno;
        putf(2, "[wrapper] ptsname error: errno=%d\n", err);
        close(master_fd);
        return 1;
    }
    // 터미널 창 크기 설정
    struct winsize ws;
    if (isatty(0)) {
        if (ioctl(0, TIOCGWINSZ, &ws) == -1) {
            err = errno;
            putf(2, "[wrapper] TIOCGWINSZ error: errno=%d\n", err);      
        }
        else if (ioctl(master_fd, TIOCSWINSZ, &ws) == -1) {
            err = errno;
            putf(2, "[wrapper] TIOCSWINSZ error: errno=%d\n", err);
        }
    }
    pid_t pid = fork();
    if (pid < 0) {
        err = errno;
        putf(2, "[wrapper] fork error: errno=%d\n", err);
        close(master_fd);
        return 1;
    }
    
    // 대상 바이너리
    if (pid == 0) {
        int errfd = fcntl(2, F_DUPFD_CLOEXEC, 3);
        close(master_fd);
        if (setsid() == -1) {
            err = errno;
            putf(errfd, "[wrapper] setsid error: errno=%d\n", err);
            _exit(127);
        }
        int slave_fd = open(slave_name, O_RDWR);
        if (slave_fd == -1) {
            err = errno;
            putf(errfd, "[wrapper] open error: errno=%d\n", err);
            _exit(127);
        }
        if (ioctl(slave_fd, TIOCSCTTY, 0) == -1) {
            err = errno;
            putf(errfd, "[wrapper] ioctl error: errno=%d\n", err);
            _exit(127);
        }
        if (dup2(slave_fd, 0) == -1 || dup2(slave_fd, 1) == -1 || dup2(slave_fd, 2) == -1) {
            err = errno;
            putf(errfd, "[wrapper] dup2 error: errno=%d\n", err);
            _exit(127);
        }
        if (slave_fd > 2) {
            close(slave_fd);
        }
        execve(binary, &argv[1], envp);
        // execve 실패 시
        err = errno;
        putf(errfd, "[wrapper] exec error: errno=%d\r\n", err);
        _exit(err == ENOENT ? 127 : 126);
    }
    // 프로그램 래퍼
    else {
        struct pollfd fds[2];
        fds[0].fd = 0;
        fds[0].events = POLLIN;
        fds[1].fd = master_fd;
        fds[1].events = POLLIN;
        char buf[BUF_SIZE];
        int end_error = 0;
        ssize_t n;
        ssize_t total_in = 0;
        ssize_t total_out = 0;
        struct termios orig;
        struct termios raw;
        int raw_on = 0;
        if (isatty(0)) {
            if (tcgetattr(0, &orig) == -1) {
                err = errno;
                putf(2, "[wrapper] tcgetattr error: errno=%d\n", err);
            }
            else {
                raw = orig;
                make_raw(&raw);
                if (tcsetattr(0, TCSAFLUSH, &raw) == -1) {
                    err = errno;
                    putf(2, "[wrapper] tcsetattr error: errno=%d\n", err);
                }
                else {
                    raw_on = 1;
                }
            }
        }
        while (1) {
            if (poll(fds, 2, -1) == -1) {
                err = errno;
                if (err == EINTR) {
                    continue;
                }
                putf(2, "[wrapper] poll error: errno=%d\r\n", err);
                end_error = 1;
                break;
            }
            // 읽기 발생
            if (fds[0].fd != -1 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
                int close_in = 0;
                n = read(0, buf, BUF_SIZE);
                if (n > 0) {
                    if (write_all(master_fd, buf, n) == 0) {
                        total_in += n;
                    }
                    else {
                        err = errno;
                        putf(2, "[wrapper] write error: errno=%d\r\n", err);
                        close_in = 1;
                    }
                }
                else if (n == 0) {
                    close_in = 1;
                }
                else {
                    err = errno;
                    if (err != EINTR) {
                        putf(2, "[wrapper] read error: errno=%d\r\n", err);
                        close_in = 1;
                    }
                }
                if (close_in) {
                    if (write_all(master_fd, "\x04", 1) == -1) {
                        err = errno;
                        putf(2, "[wrapper] write error: errno=%d\r\n", err);
                    }
                    fds[0].fd = -1;
                }
            }
            // 출력 처리
            if (fds[1].fd != -1 && (fds[1].revents & (POLLIN | POLLHUP | POLLERR))) {
                n = read(master_fd, buf, BUF_SIZE);
                if (n > 0) {
                    if (write_all(1, buf, n) == 0) {
                        total_out += n;
                    }
                    else {
                        err = errno;
                        putf(2, "[wrapper] write error: errno=%d\r\n", err);
                        end_error = 1;
                        break;
                    }
                }
                else if (n == 0) {
                    break;
                }
                else {
                    err = errno;
                    if (err == EIO) {
                        break;
                    }
                    else if (err != EINTR) {
                        putf(2, "[wrapper] read error: errno=%d\r\n", err);
                        end_error = 1;
                        break;
                    }
                }
            }
        }
        if (raw_on) {
            if (tcsetattr(0, TCSAFLUSH, &orig) == -1) {
                err = errno;
                putf(2, "[wrapper] tcsetattr error: errno=%d\n\n", err);
            }
        }
        if (end_error) {
            close(master_fd);
        }
        // 입출력 보고
        putf(2, "[wrapper] relayed in=%ld out=%ld bytes\n", total_in, total_out);
        // 바이너리 수거
        int status;
        while (waitpid(pid, &status, 0) == -1) {
            err = errno;
            if (err != EINTR) {
                putf(2, "[wrapper] waitpid error: errno=%d\n", err);
                if (!end_error) {
                    close(master_fd);
                }
                return 1;
            }
        }
        if (!end_error) {
            close(master_fd);
        }
        // 정상 종료 시
        if (WIFEXITED(status)) {
            exit_code = WEXITSTATUS(status);
            putf(2, "[wrapper] exited with code %d\n", exit_code);
            return exit_code;
        }
        // 시그널 종료 시
        if (WIFSIGNALED(status)) {
            sig = WTERMSIG(status);
            putf(2, "[wrapper] killed by signal %d (%s)", sig, sig_name(sig));
            // 코어 덤프 여부
            if (WCOREDUMP(status)) {
                putf(2, " (core dumped)");
            }
            putf(2, "\n");
            return 128+sig;
        }
    }
}