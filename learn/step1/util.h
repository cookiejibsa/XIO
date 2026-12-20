#ifndef UTIL_H
#define UTIL_H

// 반환값 규칙: 성공 0, 실패 -1 (실패 이유는 errno에 그대로 남는다)
// 이 함수들은 에러 메시지를 출력하지 않는다. 출력 여부는 호출한 쪽이 정한다.

long my_strlen(const char *s);
int write_all(int fd, const char *buf, long len);
int put_str(int fd, const char *s);
int put_num(int fd, long n);

#endif
