#include "io.h"
#include <unistd.h>
#include <errno.h>

#define SUCCESS 0
#define FAILED -1

int writen(int fd, const char *buf, long len) {
    long written = 0;
    ssize_t result;
    while (written < len) {
        result = write(fd, buf+written, len-written);
        if (result == 0) {
            errno = EIO;
            return FAILED;
        }
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return FAILED;
        }
        written += result;
    }
    return SUCCESS;
}

#define LONG_MAX_DIGITS 19

int putnum(int fd, long n) {
    char buf[LONG_MAX_DIGITS+1];
    int idx = sizeof(buf);
    unsigned long un = (n < 0) ? (unsigned long)(-(n+1))+1 : (unsigned long)n; // 연산을 위해 부호없는 정수화
    do {
        buf[--idx] = '0' + (un % 10); // buf를 뒤 부터 채움
        un /= 10;
    } while (un > 0);
    if (n < 0) buf[--idx] = '-';
    return writen(fd, &buf[idx], sizeof(buf)-idx);
}

// 인자 저장본: rdx, rcx, r8, r9, rsp, rsp+0x8, rsp+0x10, ...
static unsigned long next_arg(unsigned long *regs, unsigned long *stack, int *arg_i) {
    int k = (*arg_i)++;
    return k < 4 ? regs[k] : stack[k - 4]; // 4번째 가변 인자부터는 스택에서 꺼냄
}

// 서식 해석 및 출력 본문
static int fputf_body(int fd, const char *fmt, unsigned long *regs, unsigned long *stack) {
    int idx = 0;
    int arg_i = 0;
    while (fmt[idx] != '\0') {
        if (fmt[idx] != '%') {
            idx++;
            continue;
        }
        // 이전 내용 출력
        if (idx > 0 && writen(fd, fmt, idx) < 0) return FAILED;
        const char *spec = fmt + idx + 1; // '%' 다음 오는 지정자
        int spec_len; // '%ld'의 경우 지정자가 2글자이므로 필요
        if (spec[0] == 'd') {
            // int는 하위 4바이트만 사용
            if (putnum(fd, (long)(int)next_arg(regs, stack, &arg_i)) < 0) return FAILED;
            spec_len = 1;
        }
        else if (spec[0] == 'l' && spec[1] == 'd') {
            if (putnum(fd, next_arg(regs, stack, &arg_i)) < 0) return FAILED;
            spec_len = 2;
        }
        else if (spec[0] == 's') {
            const char *str = (const char *)next_arg(regs, stack, &arg_i);
            if (str == 0) str = "(null)";
            long str_len = 0;
            while (str[str_len] != '\0') str_len++;
            if (writen(fd, str, str_len) < 0) return FAILED;
            spec_len = 1;
        }
        else if (spec[0] == '%') {
            if (writen(fd, "%", 1) < 0) return FAILED;
            spec_len = 1;
        }
        else {
            const char err_msg[] = "\n*** fputf error: Unknown specifier ***\n";
            writen(2, err_msg, sizeof(err_msg) - 1);
            return FAILED;
        }
        fmt = spec + spec_len; // 서식 지정자 뒤로 이동
        idx = 0;
    }
    if (idx > 0 && writen(fd, fmt, idx) < 0) return FAILED;
    return SUCCESS;
}

// 터미널이면 색상으로 감싸서 출력
__attribute__((used))
int fputf_(int fd, const char *fmt, unsigned long *regs, unsigned long *stack) {
    int color = isatty(fd);
    if (color) writen(fd, FPUTF_COLOR, sizeof(FPUTF_COLOR) - 1);
    int ret = fputf_body(fd, fmt, regs, stack);
    if (color) writen(fd, COLOR_RESET, sizeof(COLOR_RESET) - 1);
    return ret;
}

__asm__(
    ".text\n"
    ".globl fputf\n"
    ".type fputf, @function\n"
    "fputf:\n"
    "    endbr64\n"
    "    push %r9\n"
    "    push %r8\n"
    "    push %rcx\n"
    "    push %rdx\n"
    "    mov  %rsp, %rdx\n"         // regs
    "    lea  40(%rsp), %rcx\n"     // stack
    "    sub  $8, %rsp\n"           // 정렬
    "    call fputf_\n"
    "    add  $40, %rsp\n"          // 스택 되돌리기
    "    ret\n"
    ".size fputf, .-fputf\n"
);
