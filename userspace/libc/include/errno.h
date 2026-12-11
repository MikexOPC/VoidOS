#ifndef VOIDC_ERRNO_H
#define VOIDC_ERRNO_H

#define EPERM     1
#define ENOENT    2
#define EIO       5
#define EBADF     9
#define EAGAIN    11
#define ENOMEM    12
#define EACCES    13
#define EFAULT    14
#define EEXIST    17
#define EINVAL    22
#define EMFILE    24
#define EPIPE     32
#define ERANGE          34
#define ENOSYS          38
#define ENOTSOCK        88
#define EPROTONOSUPPORT 93
#define EOPNOTSUPP      95
#define EAFNOSUPPORT    97
#define EADDRINUSE      98
#define EISCONN         106
#define ENOTCONN        107
#define ETIMEDOUT       110
#define ECONNREFUSED    111

#ifdef __cplusplus
extern "C" {
#endif

int *__voidc_errno_location(void);
#define errno (*__voidc_errno_location())

#ifdef __cplusplus
}
#endif

#endif
