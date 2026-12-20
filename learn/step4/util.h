#ifndef UTIL_H
#define UTIL_H

// 반환값 규칙: 성공 0, 실패 -1 (실패 이유는 errno에 그대로 남는다)
// 이 함수들은 에러 메시지를 출력하지 않는다. 출력 여부는 호출한 쪽이 정한다.

int write_all(int fd, const char *buf, long len);
int put_num(int fd, long n);

// 형식 출력 (x86-64 리눅스 전용, va_arg 없이 레지스터/스택에서 인자를 직접 꺼냄)
//   지원: %d (int), %ld (long), %s (문자열, NULL이면 "(null)"), %% ('%' 글자)
//   그 밖의 지정자는 글자 그대로 출력됨 (예: "%x" → "%x")
//   format 속성 덕분에 컴파일러가 printf처럼 인자 타입을 검사해 줌
int putf(int fd, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#endif
