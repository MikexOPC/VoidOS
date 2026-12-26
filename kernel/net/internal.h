#ifndef OS_KERNEL_NET_INTERNAL_H
#define OS_KERNEL_NET_INTERNAL_H

#include "net.h"
#include "kernel/diagnostics/log.h"
#include "kernel/mm/heap/heap.h"
#include "kernel/security/random.h"
#include "kernel/sync/internal.h"

#define KNET_ARP_INIT_CAP   64U
#define KNET_ARP_MAX_CAP    512U   // Bounded LAN neighbor cache; grows dynamically on heap.
#define KNET_TCP_INIT_CAP   32U
#define KNET_TCP_MAX_CAP    1024U  // Dynamic TCP table upper bound on heap.
#define KNET_TCP_MAX_PER_PID 64U   // Per-process socket quota to prevent local table exhaustion DoS.
#define KNET_TCP_RX_CAP     8192U
#define KNET_TCP_RX_MASK    (KNET_TCP_RX_CAP - 1U)
#define KNET_TCP_OOO_BITMAP (KNET_TCP_RX_CAP / 8U)
#define KNET_TCP_MSS        1400U
#define KNET_TCP_MAX_WINDOW 16384U
#define KNET_TCP_RTO_INIT_MS 1000U
#define KNET_TCP_RTO_MIN_MS  200U
#define KNET_TCP_RTO_MAX_MS  3000U
#define KNET_TCP_MAX_RETRANS 4U
#define KNET_TCP_LISTEN_BACKLOG 8U   // Max pending unaccepted children per LISTEN socket.
#define KNET_TCP_TIME_WAIT_MS   2000U // Bounded 2*MSL TIME_WAIT duration in milliseconds.
#define KNET_TCP_TIME_WAIT_POLLS 64U // Fallback reap threshold when no clock is attached.
// RFC 5961 §10 / RFC 4443 §2.4: per-second rate-limits for Challenge ACK and ICMP Echo replies.
#define KNET_CHALLENGE_ACK_LIMIT 100U
#define KNET_ICMP_REPLY_LIMIT    50U
#define KNET_SYN_COOKIE_EPOCH_MS 64000U
#define KNET_UDP_WAIT_CAP   1500U
#define KNET_MAX_WAITERS    4U     // Concurrent ICMP/UDP/ARP waiter slots (lock released during WaitEvent).

#define KNET_TCP_CLOSED      0U
#define KNET_TCP_SYN_SENT    1U
#define KNET_TCP_ESTABLISHED 2U
#define KNET_TCP_PEER_CLOSED 3U
#define KNET_TCP_LISTEN      4U
#define KNET_TCP_SYN_RCVD    5U
#define KNET_TCP_TIME_WAIT   6U

typedef struct {
    uint64_t  OwnerPid;
    uint32_t  Gen;
    uint32_t  State;
    uint32_t  RemoteIp;
    uint8_t   RemoteMac[6];
    uint16_t  LocalPort;
    uint16_t  RemotePort;
    uint16_t  PeerWindow;
    uint32_t  SndUna;
    uint32_t  SndNxt;
    uint32_t  RcvNxt;
    uint8_t  *RxBuf;
    uint32_t  RxHead;
    uint32_t  RxTail;
    uint32_t  RxCount;
    uint8_t  *RxOooBuf;
    uint32_t  RxOooCount;
    uint32_t  FinPending;
    uint32_t  FinSeq;
    uint32_t  SrttMs;
    uint32_t  RttvarMs;
    uint32_t  RtoMs;
    uint32_t  DupAckCount;
    uint32_t  PendingAccept;
    uint32_t  ListenSlot;
    uint32_t  ListenGen;
    uint32_t  TimeWaitStart;
    uint32_t  TimeWaitSpins;
} KNET_TCP_CONN;

typedef struct {
    uint32_t  Ip;
    uint8_t   Mac[6];
    uint16_t  Valid;
} KNET_ARP_ENTRY;

typedef struct {
    uint32_t  Active;
    uint32_t  TargetIp;
} KNET_ARP_WAITER;

typedef struct {
    uint32_t  Active;
    uint32_t  TargetIp;
    uint16_t  Id;
    uint16_t  Seq;
    uint32_t  Received;
} KNET_PING_WAITER;

typedef struct {
    uint32_t  Active;
    uint32_t  SrcIp;
    uint16_t  DstPort;
    uint16_t  SrcPort;
    uint32_t  Len;
    uint32_t  Received;
    uint8_t   Data[KNET_UDP_WAIT_CAP];
} KNET_UDP_WAITER;

typedef struct {
    KERNEL_LOCK         Lock;
    uint32_t            Ready;
    uint32_t            IoBusy;
    KERNEL_HEAP        *Heap;
    KERNEL_NET_DEVICE  *Dev;
    KERNEL_CLOCK        Clock;
    uint32_t            HasClock;
    uint32_t            Configured;
    uint32_t            Ip;
    uint32_t            Mask;
    uint32_t            Gateway;
    uint32_t            Dns;
    uint32_t            DhcpServer;
    uint16_t            NextIdent;
    uint16_t            NextPingSeq;
    uint32_t            NextTcpGen;
    KNET_ARP_ENTRY     *Arp;
    uint32_t            ArpCap;
    uint32_t            ArpCount;
    uint32_t            ArpCursor;
    KNET_ARP_WAITER     ArpWaiters[KNET_MAX_WAITERS];
    KNET_PING_WAITER    PingWaiters[KNET_MAX_WAITERS];
    KNET_UDP_WAITER     UdpWaiters[KNET_MAX_WAITERS];
    uint64_t            RngFallback;
    uint64_t            SynCookieSecret[2];
    uint32_t            SynCookieEpoch;
    uint32_t            SynCookieEpochTicks;
    uint32_t            ChallengeAckTicks;
    uint32_t            ChallengeAckCount;
    uint32_t            IcmpReplyTicks;
    uint32_t            IcmpReplyCount;
    KNET_TCP_CONN      *Tcp;
    uint32_t            TcpCap;
} KERNEL_NET_STATE;

extern KERNEL_NET_STATE knet_state;

int      knet_enter_internal(void);
int      knet_try_enter_internal(void);
void     knet_leave_internal(void);
int      knet_yield_wait_internal(void);
uint32_t knet_ticks_for_ms_internal(uint32_t ms);
int      knet_wait_expired_internal(uint32_t start_ticks, uint32_t limit_ticks, uint32_t spin, uint32_t fallback_spins);
uint64_t knet_random_u64_internal(void);
int      knet_rate_allow_internal(uint32_t *window_ticks, uint32_t *count, uint32_t limit);
int      knet_send_ipv4_mac_internal(
    const uint8_t dst_mac[6],
    uint32_t src_ip,
    uint32_t dst_ip,
    uint8_t proto,
    const uint8_t *payload,
    uint32_t payload_len
);
int      knet_send_tcp_segment_internal(
    const uint8_t dst_mac[6],
    uint32_t src_ip,
    uint32_t dst_ip,
    uint16_t src_port,
    uint16_t dst_port,
    uint32_t seq,
    uint32_t ack,
    uint8_t flags,
    uint16_t window,
    const uint8_t *payload,
    uint32_t payload_len
);
uint32_t knet_poll_locked_internal(void);
void     knet_wait_rx_internal(void);
int      knet_arp_resolve_locked_internal(uint32_t target_ip, uint8_t mac_out[6], uint32_t timeout_ms, int *lock_held);
uint16_t knet_ephemeral_port_internal(void);
void     knet_tcp_handle_segment_internal(
    const KNET_IPV4_INFO *ip,
    const uint8_t src_mac[6],
    const uint8_t *l4,
    uint32_t l4_len
);
void     knet_tcp_reap_time_wait_internal(void);
uint32_t knet_tcp_count_owned_locked_internal(uint64_t owner_pid);
KNET_TCP_CONN *knet_tcp_lookup_slot_locked_internal(uint32_t slot, uint64_t owner_pid, uint32_t gen);
int      knet_tcp_alloc_slot_locked_internal(void);
void     knet_tcp_close_slot_locked_internal(uint32_t slot, uint64_t owner_pid, uint32_t gen, int drain_poll, int *lock_held);
void     knet_tcp_ooo_drain_internal(KNET_TCP_CONN *c);
void     knet_tcp_rtt_update_internal(KNET_TCP_CONN *c, uint32_t sample_ms);

#endif
