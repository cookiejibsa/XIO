// Compile : gcc -Wall -Wextra -g -o step3 step3.c util.c

#include "util.h"
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <poll.h>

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
    if (argc < 2) {
        put_str(2, "usage: ");
        put_str(2, argv[0]);
        put_str(2, " <binary> [args...]\n");
        return 1;
    }

    const char *binary = argv[1];

    int err;
    int fd_in[2];
    int fd_out[2];
    struct pollfd fds[2];
    int ret;
    pid_t pid;
    int status;
    char buf[4096];
    size_t total_in = 0;
    size_t total_out = 0;
    ssize_t n;
    int exit_code;
    int sig;

    // 파이프 실패 (반환 -1이 들어옴)
    if (pipe(fd_in) || pipe(fd_out)) {
        err = errno;
        put_str(2, "[wrapper] pipe error: errno=");
        put_num(2, err);
        put_str(2, "\n");
        return 1;
    }

    pid = fork();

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
    else if (pid == 0) {
        // dup2 실패
        if (dup2(fd_in[0], 0) == -1 || dup2(fd_out[1], 1) == -1) {
            err = errno;
            put_str(2, "[wrapper] dup2 error: errno=");
            put_num(2, err);
            put_str(2, "\n");
            _exit(127);
        }

        close(fd_in[0]);
        close(fd_in[1]);  
        close(fd_out[0]);
        close(fd_out[1]);

        execve(binary, &argv[1], envp);
        // execve 실패
        err = errno;
        put_str(2, "[wrapper] exec error: errno=");
        put_num(2, err);
        put_str(2, "\n");
        _exit(127);
    } else {
        close(fd_in[0]);
        close(fd_out[1]);

        fds[0].fd = 0;
        fds[0].events = POLLIN;
        fds[1].fd = fd_out[0];
        fds[1].events = POLLIN;

        while (1) {
            // 둘 다 닫히면 루프 종료
            if (fds[0].fd == -1 && fds[1].fd == -1) {
                break;
            }

            ret = poll(fds, 2, -1);
            if (ret < 0) {
                err = errno;
                if (err == EINTR) {
                    continue;
                }

                put_str(2, "[wrapper] poll error: errno=");
                put_num(2, err);
                put_str(2, "\n");

                break;
            }

            // 래퍼 표준 입력 처리
            if (fds[0].fd != -1 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
                n = read(0, buf, sizeof(buf));

                if (n > 0) {
                    if (write_all(fd_in[1], buf, n)) {
                        err = errno;
                        put_str(2, "[wrapper] write error: errno=");
                        put_num(2, err);
                        put_str(2, "\n");
                        // 입력 종료 처리
                        close(fd_in[1]);
                        fd_in[1] = -1;
                        fds[0].fd = -1;
                    } else {
                        total_in += n;
                    }
                } else if (n == 0) {
                    // 입력 종료 처리 (EOF)
                    close(fd_in[1]);
                    fd_in[1] = -1;
                    fds[0].fd = -1;
                } else {
                    err = errno;
                    if (err != EINTR) {
                        put_str(2, "[wrapper] read error: errno=");
                        put_num(2, err);
                        put_str(2, "\n");
                        // 입력 종료 처리
                        close(fd_in[1]);
                        fd_in[1] = -1;
                        fds[0].fd = -1;
                    }
                }
            }

            // 자식 표준 출력 처리
            if (fds[1].fd != -1 && (fds[1].revents & (POLLIN | POLLHUP | POLLERR))) {
                n = read(fd_out[0], buf, sizeof(buf));
                if (n < 0) {
                    err = errno;
                    if (err != EINTR) {
                        put_str(2, "[wrapper] read error: errno=");
                        put_num(2, err);
                        put_str(2, "\n");
                        break;
                    }
                } else if (n == 0) {
                    // EOF
                    break;
                } else {
                    if (write_all(1, buf, n)) {
                        err = errno;
                        put_str(2, "[wrapper] write error: errno=");
                        put_num(2, err);
                        put_str(2, "\n");
                        break;
                    }
                    total_out += n;
                }
            }
        }

        // 중복 close 방지
        if (fd_in[1] != -1) close(fd_in[1]);
        if (fd_out[0] != -1) close(fd_out[0]);

        put_str(2, "[wrapper] relayed in=");
        put_num(2, total_in);
        put_str(2, " out=");
        put_num(2, total_out);
        put_str(2, " bytes\n");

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
        if (WIFEXITED(status)) {
            exit_code = WEXITSTATUS(status);
            put_str(2, "[wrapper] exited with code ");
            put_num(2, exit_code);
            put_str(2, "\n");
            return exit_code;
        }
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
    
    return 0;
}   