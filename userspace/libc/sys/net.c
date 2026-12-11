#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <voidos/syscall.h>

#define VOIDC_SOCK_FD_BASE  0x8000
#define VOIDC_SOCK_INIT_CAP 16U
#define VOIDC_SOCK_MAX_CAP  512U

enum {
    SOCK_STATE_FREE      = 0,
    SOCK_STATE_NEW       = 1,
    SOCK_STATE_BOUND     = 2,
    SOCK_STATE_LISTENING = 3,
    SOCK_STATE_CONNECTED = 4
};

typedef struct {
    int       State;
    int       KernelHandle;
    uint16_t  BoundPort;
    uint16_t  Reserved;
    int       LastError;
} VOIDC_SOCK_SLOT;

static VOIDC_SOCK_SLOT *g_socks = NULL;
static size_t g_socks_cap = 0U;
static pthread_mutex_t g_socks_lock = PTHREAD_MUTEX_INITIALIZER;

// ====== sock_grow_locked_private ======

static int sock_grow_locked_private(void) {
    if (g_socks_cap >= VOIDC_SOCK_MAX_CAP) {
        return 0;
    }
    size_t next_cap = g_socks_cap ? (g_socks_cap * 2U) : VOIDC_SOCK_INIT_CAP;
    if (next_cap > VOIDC_SOCK_MAX_CAP) {
        next_cap = VOIDC_SOCK_MAX_CAP;
    }
    VOIDC_SOCK_SLOT *fresh = (VOIDC_SOCK_SLOT *)calloc(next_cap, sizeof(VOIDC_SOCK_SLOT));
    if (!fresh) {
        return 0;
    }
    if (g_socks && g_socks_cap > 0U) {
        memcpy(fresh, g_socks, g_socks_cap * sizeof(VOIDC_SOCK_SLOT));
        free(g_socks);
    }
    g_socks = fresh;
    g_socks_cap = next_cap;
    return 1;
}

// ====== sock_alloc_locked_private ======

static int sock_alloc_locked_private(size_t *idx_out) {
    for (size_t i = 0U; i < g_socks_cap; ++i) {
        if (g_socks[i].State == SOCK_STATE_FREE) {
            *idx_out = i;
            return 1;
        }
    }
    if (!sock_grow_locked_private()) {
        return 0;
    }
    for (size_t i = 0U; i < g_socks_cap; ++i) {
        if (g_socks[i].State == SOCK_STATE_FREE) {
            *idx_out = i;
            return 1;
        }
    }
    return 0;
}

// ====== voidc_sock_is_fd ======

int voidc_sock_is_fd(int fd) {
    return fd >= VOIDC_SOCK_FD_BASE
        && fd < (VOIDC_SOCK_FD_BASE + (int)VOIDC_SOCK_MAX_CAP);
}

// ====== inet_pton ======

int inet_pton(int af, const char *src, void *dst) {
    if (af != AF_INET) {
        errno = EAFNOSUPPORT;
        return -1;
    }
    if (!src
        || !dst
    ) {
        return 0;
    }

    uint8_t octets[4] = {0, 0, 0, 0};
    const char *p = src;
    for (int part = 0; part < 4; ++part) {
        if (*p < '0' || *p > '9') {
            return 0;
        }
        if (*p == '0' && p[1] >= '0' && p[1] <= '9') {
            return 0;
        }
        uint32_t val = 0U;
        while (*p >= '0' && *p <= '9') {
            val = val * 10U + (uint32_t)(*p - '0');
            if (val > 255U) {
                return 0;
            }
            ++p;
        }
        octets[part] = (uint8_t)val;
        if (part < 3) {
            if (*p != '.') {
                return 0;
            }
            ++p;
        }
    }
    if (*p != '\0') {
        return 0;
    }
    memcpy(dst, octets, 4U);
    return 1;
}

// ====== inet_ntop ======

const char *inet_ntop(int af, const void *src, char *dst, socklen_t size) {
    if (af != AF_INET) {
        errno = EAFNOSUPPORT;
        return NULL;
    }
    if (!src
        || !dst
        || size < INET_ADDRSTRLEN
    ) {
        errno = EINVAL;
        return NULL;
    }
    const uint8_t *b = (const uint8_t *)src;
    int n = snprintf(dst, (size_t)size, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    if (n < 0 || (socklen_t)n >= size) {
        errno = ERANGE;
        return NULL;
    }
    return dst;
}

// ====== inet_addr ======

in_addr_t inet_addr(const char *cp) {
    struct in_addr a = {0};
    if (inet_pton(AF_INET, cp, &a) != 1) {
        return (in_addr_t)0xFFFFFFFFU;
    }
    return a.s_addr;
}

// ====== socket ======

int socket(int domain, int type, int protocol) {
    if (domain != AF_INET) {
        errno = EAFNOSUPPORT;
        return -1;
    }
    if (type != SOCK_STREAM) {
        errno = EOPNOTSUPP;
        return -1;
    }
    if (protocol != 0
        && protocol != IPPROTO_TCP
    ) {
        errno = EPROTONOSUPPORT;
        return -1;
    }

    pthread_mutex_lock(&g_socks_lock);
    size_t idx = 0U;
    if (!sock_alloc_locked_private(&idx)) {
        pthread_mutex_unlock(&g_socks_lock);
        errno = EMFILE;
        return -1;
    }
    g_socks[idx].State = SOCK_STATE_NEW;
    g_socks[idx].KernelHandle = -1;
    g_socks[idx].BoundPort = 0U;
    g_socks[idx].LastError = 0;
    pthread_mutex_unlock(&g_socks_lock);
    return VOIDC_SOCK_FD_BASE + (int)idx;
}

// ====== bind ======

int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    if (!addr
        || addrlen < (socklen_t)sizeof(struct sockaddr_in)
        || addr->sa_family != AF_INET
    ) {
        errno = EINVAL;
        return -1;
    }
    const struct sockaddr_in *in = (const struct sockaddr_in *)addr;
    uint16_t host_port = ntohs(in->sin_port);
    if (host_port == 0U) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&g_socks_lock);
    size_t idx = (size_t)(sockfd - VOIDC_SOCK_FD_BASE);
    if (idx >= g_socks_cap
        || g_socks[idx].State != SOCK_STATE_NEW
    ) {
        pthread_mutex_unlock(&g_socks_lock);
        errno = EINVAL;
        return -1;
    }
    g_socks[idx].BoundPort = host_port;
    g_socks[idx].State = SOCK_STATE_BOUND;
    pthread_mutex_unlock(&g_socks_lock);
    return 0;
}

// ====== listen ======

int listen(int sockfd, int backlog) {
    (void)backlog;
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    pthread_mutex_lock(&g_socks_lock);
    size_t idx = (size_t)(sockfd - VOIDC_SOCK_FD_BASE);
    if (idx >= g_socks_cap
        || g_socks[idx].State != SOCK_STATE_BOUND
    ) {
        pthread_mutex_unlock(&g_socks_lock);
        errno = EINVAL;
        return -1;
    }
    uint16_t port = g_socks[idx].BoundPort;
    pthread_mutex_unlock(&g_socks_lock);

    int64_t handle = void_syscall(SYS_NET_TCP_LISTEN, (uint64_t)port, 0UL, 0UL);
    if (handle <= 0) {
        errno = EADDRINUSE;
        return -1;
    }

    pthread_mutex_lock(&g_socks_lock);
    g_socks[idx].KernelHandle = (int)handle;
    g_socks[idx].State = SOCK_STATE_LISTENING;
    pthread_mutex_unlock(&g_socks_lock);
    return 0;
}

// ====== accept ======

int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    pthread_mutex_lock(&g_socks_lock);
    size_t idx = (size_t)(sockfd - VOIDC_SOCK_FD_BASE);
    if (idx >= g_socks_cap
        || g_socks[idx].State != SOCK_STATE_LISTENING
        || g_socks[idx].KernelHandle <= 0
    ) {
        pthread_mutex_unlock(&g_socks_lock);
        errno = EINVAL;
        return -1;
    }
    int lhandle = g_socks[idx].KernelHandle;
    pthread_mutex_unlock(&g_socks_lock);

    struct {
        uint32_t Ip;
        uint16_t Port;
        uint16_t Reserved;
    } peer = {0U, 0U, 0U};

    int64_t ch = void_syscall(
        SYS_NET_TCP_ACCEPT,
        (uint64_t)(uint32_t)lhandle,
        5000UL,
        (uint64_t)(uintptr_t)&peer
    );
    if (ch <= 0) {
        errno = EAGAIN;
        return -1;
    }

    pthread_mutex_lock(&g_socks_lock);
    size_t new_idx = 0U;
    if (!sock_alloc_locked_private(&new_idx)) {
        pthread_mutex_unlock(&g_socks_lock);
        (void)void_syscall(SYS_NET_TCP_CLOSE, (uint64_t)(uint32_t)ch, 0UL, 0UL);
        errno = EMFILE;
        return -1;
    }
    g_socks[new_idx].State = SOCK_STATE_CONNECTED;
    g_socks[new_idx].KernelHandle = (int)ch;
    g_socks[new_idx].BoundPort = 0U;
    g_socks[new_idx].LastError = 0;
    pthread_mutex_unlock(&g_socks_lock);

    if (addr
        && addrlen
        && *addrlen >= (socklen_t)sizeof(struct sockaddr_in)
    ) {
        struct sockaddr_in *in = (struct sockaddr_in *)addr;
        memset(in, 0, sizeof(*in));
        in->sin_family = AF_INET;
        in->sin_port = htons(peer.Port);
        in->sin_addr.s_addr = htonl(peer.Ip);
        *addrlen = (socklen_t)sizeof(struct sockaddr_in);
    }
    return VOIDC_SOCK_FD_BASE + (int)new_idx;
}

// ====== connect ======

int connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    if (!addr
        || addrlen < (socklen_t)sizeof(struct sockaddr_in)
        || addr->sa_family != AF_INET
    ) {
        errno = EINVAL;
        return -1;
    }
    const struct sockaddr_in *in = (const struct sockaddr_in *)addr;
    uint32_t host_ip = ntohl(in->sin_addr.s_addr);
    uint16_t host_port = ntohs(in->sin_port);

    int64_t handle = void_syscall(SYS_NET_TCP_OPEN, (uint64_t)host_ip, (uint64_t)host_port, 3000UL);
    if (handle <= 0) {
        errno = ECONNREFUSED;
        return -1;
    }

    pthread_mutex_lock(&g_socks_lock);
    size_t idx = (size_t)(sockfd - VOIDC_SOCK_FD_BASE);
    if (idx >= g_socks_cap
        || g_socks[idx].State == SOCK_STATE_FREE
    ) {
        pthread_mutex_unlock(&g_socks_lock);
        (void)void_syscall(SYS_NET_TCP_CLOSE, (uint64_t)(uint32_t)handle, 0UL, 0UL);
        errno = EBADF;
        return -1;
    }
    g_socks[idx].KernelHandle = (int)handle;
    g_socks[idx].State = SOCK_STATE_CONNECTED;
    pthread_mutex_unlock(&g_socks_lock);
    return 0;
}

// ====== send / recv ======

ssize_t send(int sockfd, const void *buf, size_t len, int flags) {
    (void)flags;
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    if (!buf && len > 0U) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&g_socks_lock);
    size_t idx = (size_t)(sockfd - VOIDC_SOCK_FD_BASE);
    if (idx >= g_socks_cap
        || g_socks[idx].State != SOCK_STATE_CONNECTED
        || g_socks[idx].KernelHandle <= 0
    ) {
        pthread_mutex_unlock(&g_socks_lock);
        errno = ENOTCONN;
        return -1;
    }
    int handle = g_socks[idx].KernelHandle;
    pthread_mutex_unlock(&g_socks_lock);

    int64_t rc = void_syscall(
        SYS_NET_TCP_SEND,
        (uint64_t)(uint32_t)handle,
        (uint64_t)(uintptr_t)buf,
        (uint64_t)len
    );
    if (rc < 0) {
        errno = EIO;
        return -1;
    }
    return (ssize_t)rc;
}

ssize_t recv(int sockfd, void *buf, size_t len, int flags) {
    (void)flags;
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    if (!buf && len > 0U) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&g_socks_lock);
    size_t idx = (size_t)(sockfd - VOIDC_SOCK_FD_BASE);
    if (idx >= g_socks_cap
        || g_socks[idx].State != SOCK_STATE_CONNECTED
        || g_socks[idx].KernelHandle <= 0
    ) {
        pthread_mutex_unlock(&g_socks_lock);
        errno = ENOTCONN;
        return -1;
    }
    int handle = g_socks[idx].KernelHandle;
    pthread_mutex_unlock(&g_socks_lock);

    int64_t rc = void_syscall(
        SYS_NET_TCP_RECV,
        (uint64_t)(uint32_t)handle,
        (uint64_t)(uintptr_t)buf,
        (uint64_t)len
    );
    if (rc < 0) {
        errno = EIO;
        return -1;
    }
    return (ssize_t)rc;
}

// ====== voidc_sock_close / shutdown ======

int voidc_sock_close(int sockfd) {
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    pthread_mutex_lock(&g_socks_lock);
    size_t idx = (size_t)(sockfd - VOIDC_SOCK_FD_BASE);
    if (idx >= g_socks_cap
        || g_socks[idx].State == SOCK_STATE_FREE
    ) {
        pthread_mutex_unlock(&g_socks_lock);
        errno = EBADF;
        return -1;
    }
    int handle = g_socks[idx].KernelHandle;
    memset(&g_socks[idx], 0, sizeof(g_socks[idx]));
    pthread_mutex_unlock(&g_socks_lock);

    if (handle > 0) {
        (void)void_syscall(SYS_NET_TCP_CLOSE, (uint64_t)(uint32_t)handle, 0UL, 0UL);
    }
    return 0;
}

int shutdown(int sockfd, int how) {
    (void)how;
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    return 0;
}

// ====== setsockopt / getsockopt ======

int setsockopt(int sockfd, int level, int optname, const void *optval, socklen_t optlen) {
    (void)level;
    (void)optname;
    (void)optval;
    (void)optlen;
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    return 0;
}

int getsockopt(int sockfd, int level, int optname, void *optval, socklen_t *optlen) {
    (void)level;
    if (!voidc_sock_is_fd(sockfd)) {
        errno = ENOTSOCK;
        return -1;
    }
    if (optname == SO_ERROR
        && optval
        && optlen
        && *optlen >= (socklen_t)sizeof(int)
    ) {
        *(int *)optval = 0;
        *optlen = (socklen_t)sizeof(int);
        return 0;
    }
    errno = EINVAL;
    return -1;
}

// ====== getaddrinfo / freeaddrinfo ======

int getaddrinfo(
    const char *node,
    const char *service,
    const struct addrinfo *hints,
    struct addrinfo **res
) {
    if (!res) {
        return EAI_FAIL;
    }
    *res = NULL;
    if (hints
        && hints->ai_family != AF_UNSPEC
        && hints->ai_family != AF_INET
    ) {
        return EAI_FAMILY;
    }

    uint16_t port = 0U;
    if (service && service[0] != '\0') {
        long p = strtol(service, NULL, 10);
        if (p < 0 || p > 65535) {
            return EAI_NONAME;
        }
        port = (uint16_t)p;
    }

    struct in_addr addr = {0};
    if (!node || node[0] == '\0') {
        addr.s_addr = (hints && (hints->ai_flags & AI_PASSIVE))
            ? htonl(INADDR_ANY)
            : htonl(INADDR_LOOPBACK);
    } else if (inet_pton(AF_INET, node, &addr) != 1) {
        if (hints && (hints->ai_flags & AI_NUMERICHOST)) {
            return EAI_NONAME;
        }
        uint32_t host_ip = 0U;
        int64_t rc = void_syscall(
            SYS_NET_RESOLVE,
            (uint64_t)(uintptr_t)node,
            (uint64_t)strlen(node),
            (uint64_t)(uintptr_t)&host_ip
        );
        if (rc != 0) {
            return EAI_NONAME;
        }
        addr.s_addr = htonl(host_ip);
    }

    struct addrinfo *ai = (struct addrinfo *)calloc(1U, sizeof(struct addrinfo));
    struct sockaddr_in *sin = (struct sockaddr_in *)calloc(1U, sizeof(struct sockaddr_in));
    if (!ai || !sin) {
        free(ai);
        free(sin);
        return EAI_MEMORY;
    }
    sin->sin_family = AF_INET;
    sin->sin_port = htons(port);
    sin->sin_addr = addr;

    ai->ai_family = AF_INET;
    ai->ai_socktype = SOCK_STREAM;
    ai->ai_protocol = IPPROTO_TCP;
    ai->ai_addrlen = (socklen_t)sizeof(struct sockaddr_in);
    ai->ai_addr = (struct sockaddr *)sin;
    ai->ai_next = NULL;
    *res = ai;
    return 0;
}

void freeaddrinfo(struct addrinfo *res) {
    while (res) {
        struct addrinfo *next = res->ai_next;
        free(res->ai_addr);
        free(res->ai_canonname);
        free(res);
        res = next;
    }
}
