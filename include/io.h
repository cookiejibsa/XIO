#ifndef UTIL_IO_H
#define UTIL_IO_H

// 터미널 색상 (ANSI 이스케이프 시퀀스)
#define COLOR_RESET   "\033[0m"
#define COLOR_RED     "\033[91m"
#define COLOR_GREEN   "\033[92m"
#define COLOR_YELLOW  "\033[93m"
#define COLOR_BLUE    "\033[94m"
#define COLOR_MAGENTA "\033[95m"
#define COLOR_CYAN    "\033[96m"
#define COLOR_WHITE   "\033[97m"

// fputf 출력 색상 (출력 대상이 터미널일 때만 적용)
// 컴파일 시 -DFPUTF_COLOR=COLOR_RED 처럼 바꿀 수 있음
#ifndef FPUTF_COLOR
#define FPUTF_COLOR COLOR_CYAN
#endif

/**
 * @brief 지정한 길이만큼 끝까지 출력
 * 
 * @param fd 출력할 대상 파일 디스크립터 번호
 * @param buf 출력할 내용이 담긴 버퍼 포인터
 * @param len 출력할 길이
 * @return 성공 0 / 실패 -1 (errno 참고)
 */
int writen(int fd, const char *buf, long len);

/**
 * @brief 숫자를 문자(열)로 출력
 * 
 * @param fd 출력할 대상 파일 디스크립터 번호
 * @param n 출력할 숫자
 * @return 성공 0 / 실패 -1 (errno 참고)
 */
int putnum(int fd, long n);

/**
 * @brief 지정한 포맷에 맞춰 기본 템플릿과 인자를 문자(열)로 출력
 *        fd가 터미널이면 FPUTF_COLOR 색으로 출력 (파일, 파이프에는 색상 코드를 넣지 않음)
 * 
 * @param fd 출력할 대상 파일 디스크립터 번호
 * @param fmt 출력할 템플릿 및 포맷: 정수 %d / 긴 정수 %ld / 문자(열) %s / '%' %%
 * @param ... 포맷에 지정될 값
 * @return 성공 0 / 실패 -1 (errno 참고)
 */
int fputf(int fd, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#endif