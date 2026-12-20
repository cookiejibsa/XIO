// step0.c에서 가져온 입출력 함수 모음

#include "util.h"
#include <unistd.h>
#include <errno.h>

// 널 문자 전까지의 길이 (putf의 %s 처리용, 파일 내부 전용)
static long my_strlen(const char *s) {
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

// 형식 출력: %d (int), %ld (long), %s (문자열), %% ('%' 글자)
//   인자 위치 (x86-64 리눅스): fd = rdi, fmt = rsi, 가변 인자는 rdx, rcx, r8, r9, 그다음은 스택.

// 다음 가변 인자 꺼내기: 처음 4개는 레지스터 저장본, 그다음부터는 스택
static unsigned long next_arg(unsigned long *regs, unsigned long *stack, int *arg_i) {
    int k = (*arg_i)++;
    return k < 4 ? regs[k] : stack[k - 4];
}

// 실제 구현. regs = [rdx, rcx, r8, r9] 저장본, stack = 다섯 번째 가변 인자 위치
// 아래 어셈블리에서만 부르므로 used: 컴파일러가 "아무도 안 부르네" 하고 지우지 못하게 함
int putf_impl(int fd, const char *fmt, unsigned long *regs, unsigned long *stack);

__attribute__((used))
int putf_impl(int fd, const char *fmt, unsigned long *regs, unsigned long *stack) {
    int i = 0;          // 아직 출력하지 않은 일반 글자 수
    int arg_i = 0;      // 다음에 꺼낼 인자 번호

    while (fmt[i] != '\0') {
        if (fmt[i] != '%') {
            i++;
            continue;
        }

        // 앞에 모인 일반 글자 출력
        if (i > 0 && write_all(fd, fmt, i) < 0) return -1;

        const char *spec = fmt + i + 1;     // '%' 바로 다음 글자
        int spec_len;                       // 지정자가 차지하는 글자 수

        if (spec[0] == 'd') {
            // int는 8바이트 칸의 하위 4바이트만 의미 있음 (상위는 0이거나 쓰레기)
            if (put_num(fd, (long)(int)next_arg(regs, stack, &arg_i)) < 0) return -1;
            spec_len = 1;
        } else if (spec[0] == 'l' && spec[1] == 'd') {
            if (put_num(fd, (long)next_arg(regs, stack, &arg_i)) < 0) return -1;
            spec_len = 2;
        } else if (spec[0] == 's') {
            const char *str = (const char *)next_arg(regs, stack, &arg_i);
            if (str == 0) str = "(null)";
            if (write_all(fd, str, my_strlen(str)) < 0) return -1;
            spec_len = 1;
        } else if (spec[0] == '%') {
            if (write_all(fd, "%", 1) < 0) return -1;
            spec_len = 1;
        } else {
            // 모르는 지정자이거나 문자열이 '%'로 끝남: '%'만 그대로 출력하고
            // 다음 글자부터는 일반 글자로 취급
            if (write_all(fd, "%", 1) < 0) return -1;
            spec_len = 0;
        }

        fmt = spec + spec_len;
        i = 0;
    }

    if (i > 0 && write_all(fd, fmt, i) < 0) return -1;
    return 0;
}

// 진입부: C 함수가 아니라 파일 바깥에 쓴 순수 어셈블리.
// (naked 함수 + '...'이면 gcc -O0이 호출자의 스택에 레지스터를 저장하는 코드를 몰래 넣음)
//
//   진입 직후      [rsp] = 돌아갈 주소, [rsp+8] = 다섯 번째 가변 인자
//   push 4번 후    [rsp] = rdx, [rsp+8] = rcx, [rsp+16] = r8, [rsp+24] = r9, [rsp+32] = 돌아갈 주소
//   → regs = rsp, stack = rsp + 40
//   call 직전 rsp는 16의 배수여야 함: 진입 직후 16k+8, push 4번(32바이트) 후에도 16k+8 → 8 더 뺌
//   전역 변수가 아니라 스택에 저장하므로, 실행 도중 시그널 핸들러가 또 불러도 섞이지 않음
__asm__(
    ".text\n"
    ".globl putf\n"
    ".type putf, @function\n"
    "putf:\n"
    "    endbr64\n"
    "    push %r9\n"
    "    push %r8\n"
    "    push %rcx\n"
    "    push %rdx\n"
    "    mov  %rsp, %rdx\n"         // 3번째 인자 regs
    "    lea  40(%rsp), %rcx\n"     // 4번째 인자 stack
    "    sub  $8, %rsp\n"           // 정렬
    "    call putf_impl\n"          // edi(fd), rsi(fmt)는 그대로 전달
    "    add  $40, %rsp\n"          // sub 8 + push 32 되돌리기
    "    ret\n"
    ".size putf, .-putf\n"
);
