// Compile : gcc -Wall -Wextra -g -o step2 step2.c util.c

#include "util.h"
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>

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
    int fd[2];
    pid_t pid;
    int status;
    char buf[4096];
    size_t total_relayed = 0;
    ssize_t n;
    int exit_code;
    int sig;

    // 파이프 실패 (반환 -1이 들어옴)
    if (pipe(fd)) {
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
        close(fd[0]);
        close(fd[1]);
        return 1;
    }
    else if (pid == 0) {
        // dup2 실패
        if (dup2(fd[1], 1) == -1) {
            err = errno;
            put_str(2, "[wrapper] dup2 error: errno=");
            put_num(2, err);
            put_str(2, "\n");
            _exit(127);
        }
        
        close(fd[0]);
        close(fd[1]);

        execve(binary, &argv[1], envp);
        // execve 실패
        err = errno;
        put_str(2, "[wrapper] exec error: errno=");
        put_num(2, err);
        put_str(2, "\n");
        _exit(127);
    } else {
        close(fd[1]);
        while (1) {
            n = read(fd[0], buf, sizeof(buf));

            if (n < 0) {
                // 읽기 실패
                err = errno;
                if (err == EINTR) continue;
                put_str(2, "[wrapper] read error: errno=");
                put_num(2, err);
                put_str(2, "\n");
                break;
            }
            if (n == 0) {
                // EOF
                break;
            }
            if (write_all(1, buf, n)) {
                // write_all 실패
                err = errno;
                put_str(2, "[wrapper] write error: errno=");
                put_num(2, err);
                put_str(2, "\n");
                break;
            }

            total_relayed += n;
        }
        close(fd[0]);

        put_str(2, "[wrapper] relayed ");
        put_num(2, total_relayed);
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