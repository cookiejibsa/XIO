// step0.c에서 가져온 입출력 함수 모음

#include <unistd.h>
#include <errno.h>

#include "util.h"

// 널 문자 전까지의 길이
long my_strlen(const char *s) {
    long len = 0;

    while (s[len] != '\0') {
        len++;
    }

    return len;
}

// len 바이트를 전부 쓸 때까지 반복 (성공 0, 실패 -1 + errno 보존)
int write_all(int fd, const char *buf, long len) {
    long written = 0;

    while (written < len) {
        ssize_t result = write(fd, buf + written, len - written);
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        written += result;
    }

    return 0;
}

// 널로 끝나는 문자열 출력
int put_str(int fd, const char *s) {
    return write_all(fd, s, my_strlen(s));
}

// 10진수 출력 (long 최대 19자리 + 부호 1자리 = 20칸, 널 문자 없음)
int put_num(int fd, long n) {
    char buf[20];
    int idx = 20;

    unsigned long un = (n < 0) ? (unsigned long)(-(n + 1)) + 1 : (unsigned long)n;

    do {
        buf[--idx] = '0' + (un % 10);
        un /= 10;
    } while (un > 0);

    if (n < 0) {
        buf[--idx] = '-';
    }

    return write_all(fd, &buf[idx], 20 - idx);
}
