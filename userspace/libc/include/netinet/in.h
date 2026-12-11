#ifndef VOIDC_NETINET_IN_H
#define VOIDC_NETINET_IN_H

#include <stdint.h>
#include <sys/socket.h>

typedef uint32_t in_addr_t;
typedef uint16_t in_port_t;

#define IPPROTO_IP       0
#define IPPROTO_TCP      6
#define IPPROTO_UDP      17

#define INADDR_ANY       ((in_addr_t)0x00000000U)
#define INADDR_LOOPBACK  ((in_addr_t)0x7f000001U)
#define INET_ADDRSTRLEN  16

struct in_addr {
    in_addr_t s_addr;
};

struct sockaddr_in {
    sa_family_t     sin_family;
    in_port_t       sin_port;
    struct in_addr  sin_addr;
    uint8_t         sin_zero[8];
};

static inline uint16_t htons(uint16_t v) {
    return (uint16_t)((v >> 8) | (v << 8));
}

static inline uint16_t ntohs(uint16_t v) {
    return htons(v);
}

static inline uint32_t htonl(uint32_t v) {
    return ((v & 0x000000FFU) << 24)
        | ((v & 0x0000FF00U) << 8)
        | ((v & 0x00FF0000U) >> 8)
        | ((v & 0xFF000000U) >> 24);
}

static inline uint32_t ntohl(uint32_t v) {
    return htonl(v);
}

#endif
