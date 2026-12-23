#ifndef VOIDC_STDDEF_H
#define VOIDC_STDDEF_H

#if defined(_WIN64)
typedef unsigned long long size_t;
typedef long long ptrdiff_t;
#else
typedef unsigned long size_t;
typedef long ptrdiff_t;
#endif

#ifndef __cplusplus
#ifndef NULL
#define NULL ((void *)0)
#endif
#else
#ifndef NULL
#define NULL nullptr
#endif
#endif

#define offsetof(type, member) __builtin_offsetof(type, member)

#endif
