#ifndef VOIDC_NETDB_H
#define VOIDC_NETDB_H

#include <sys/socket.h>

#define AI_PASSIVE      0x0001
#define AI_NUMERICHOST  0x0004

#define EAI_NONAME      (-2)
#define EAI_AGAIN       (-3)
#define EAI_FAIL        (-4)
#define EAI_FAMILY      (-6)
#define EAI_MEMORY      (-10)

struct addrinfo {
    int              ai_flags;
    int              ai_family;
    int              ai_socktype;
    int              ai_protocol;
    socklen_t        ai_addrlen;
    struct sockaddr *ai_addr;
    char            *ai_canonname;
    struct addrinfo *ai_next;
};

#ifdef __cplusplus
extern "C" {
#endif

int getaddrinfo(
    const char *node,
    const char *service,
    const struct addrinfo *hints,
    struct addrinfo **res
);
void freeaddrinfo(struct addrinfo *res);

#ifdef __cplusplus
}
#endif

#endif
