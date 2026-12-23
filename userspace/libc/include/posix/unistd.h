#ifndef VOIDC_UNISTD_H
#define VOIDC_UNISTD_H

#include <stddef.h>
#include <stdint.h>

typedef long ssize_t;
typedef int64_t pid_t;
#ifndef VOIDC_OFF_T_DEFINED
#define VOIDC_OFF_T_DEFINED
typedef int64_t off_t;
#endif
typedef uint32_t useconds_t;

#define STDIN_FILENO   0
#define STDOUT_FILENO  1
#define STDERR_FILENO  2

#define SEEK_SET       0
#define SEEK_CUR       1
#define SEEK_END       2

#ifdef __cplusplus
extern "C" {
#endif

ssize_t read(int fd, void *buf, size_t count);
ssize_t write(int fd, const void *buf, size_t count);
int close(int fd);
off_t lseek(int fd, off_t offset, int whence);
int dup(int oldfd);
int dup2(int oldfd, int newfd);
int unlink(const char *path);
int rmdir(const char *path);
int pipe(int fds[2]);
pid_t getpid(void);
void _exit(int status) __attribute__((noreturn));
int sched_yield(void);
int usleep(useconds_t usec);
unsigned int sleep(unsigned int seconds);
char *getcwd(char *buf, size_t size);
int chdir(const char *path);

#ifdef __cplusplus
}
#endif

#endif
