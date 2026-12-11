#ifndef VOIDC_STDDEF_H
#define VOIDC_STDDEF_H

typedef unsigned long size_t;
typedef long ptrdiff_t;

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
