// Compile : gcc -Wall -Wextra -g -o step0 step0.c

#include <unistd.h>
#include <errno.h>

#define BUF_SIZE 4096

long my_strlen(const char *s);
int write_all(int fd, const char *buf, long len);
int put_str(int fd, const char *buf);
int put_num(int fd, long n);

int main(void) {
    char buf[BUF_SIZE];
    long total_copied = 0;
    ssize_t read_len;

    while (1) {
        read_len = read(STDIN_FILENO, buf, BUF_SIZE);
        if (read_len < 0) {
            if (errno == EINTR) {
                continue;
            }
            int err = errno;
            put_str(STDERR_FILENO, "read error: errno=");
            put_num(STDERR_FILENO, err);
            put_str(STDERR_FILENO, "\n");
            return 1;
        }
        if (read_len == 0) {
            break;
        }
        if (write_all(STDOUT_FILENO, buf, read_len) < 0) {
            return 1;
        }
        total_copied += read_len;
    }

    put_str(STDERR_FILENO, "copied ");
    put_num(STDERR_FILENO, total_copied);
    put_str(STDERR_FILENO, " bytes\n");

    return 0;
}

// 널 문자 전까지의 길이
long my_strlen(const char *s) {
    long len = 0;

    while (s[len] != '\0') {
        len++;
    }

    return len;
}

// 주어진 길이만큼 출력 (성공 시 0, 실패 시 -1)
int write_all(int fd, const char *buf, long len) {
    long written = 0;

    while (written < len) {
        ssize_t result = write(fd, buf + written, len - written);
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            int err = errno;
            put_str(STDERR_FILENO, "write error: errno=");
            put_num(STDERR_FILENO, err);
            put_str(STDERR_FILENO, "\n");
            return -1;
        }
        written += result;
    }

    return 0;
}

// 문자열 출력
int put_str(int fd, const char *buf) {
    long len = my_strlen(buf);
    return write_all(fd, buf, len);
}

// 10진수 출력
int put_num(int fd, long n) {
    char buf[21];
    int idx = 20;
    buf[idx] = '\0';

    unsigned long un = (n < 0) ? (unsigned long)(-(n + 1)) + 1 : (unsigned long)n;

    do {
        buf[--idx] = '0' + (un % 10);
        un /= 10;
    } while (un > 0);

    if (n < 0) {
        buf[--idx] = '-';
    }

    return write_all(fd, &buf[idx], 21 - idx);
}
