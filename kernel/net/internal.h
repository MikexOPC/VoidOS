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
#define KNET_TCP_RX_CAP     8192U
#define KNET_TCP_MSS        1400U
#define KNET_TCP_MAX_WINDOW 16384U
#define KNET_UDP_WAIT_CAP   1500U

#define KNET_TCP_CLOSED      0U
#define KNET_TCP_SYN_SENT    1U
#define KNET_TCP_ESTABLISHED 2U
#define KNET_TCP_PEER_CLOSED 3U

typedef struct {
    uint64_t  OwnerPid;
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
} KNET_TCP_CONN;

typedef struct {
    uint32_t  Ip;
    uint8_t   Mac[6];
    uint16_t  Valid;
} KNET_ARP_ENTRY;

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
    KNET_ARP_ENTRY     *Arp;
    uint32_t            ArpCap;
    uint32_t            ArpCount;
    uint32_t            ArpCursor;
    uint32_t            ArpWaitActive;
    uint32_t            ArpWaitIp;
    // Active ICMP Echo Reply waiter
    uint32_t            PingWaitActive;
    uint32_t            PingWaitIp;
    uint16_t            PingWaitId;
    uint16_t            PingWaitSeq;
    uint32_t            PingReplyReceived;
    // Active UDP response waiter (owned storage, never a caller stack pointer)
    uint32_t            UdpWaitActive;
    uint32_t            UdpWaitSrcIp;
    uint16_t            UdpWaitPort;
    uint16_t            UdpWaitSrcPort;
    uint32_t            UdpWaitLen;
    uint32_t            UdpWaitReceived;
    uint8_t             UdpWaitData[KNET_UDP_WAIT_CAP];
    uint64_t            RngFallback;
    KNET_TCP_CONN      *Tcp;
    uint32_t            TcpCap;
} KERNEL_NET_STATE;

extern KERNEL_NET_STATE knet_state;

int      knet_enter_internal(void);
void     knet_leave_internal(void);
uint32_t knet_ticks_for_ms_internal(uint32_t ms);
int      knet_wait_expired_internal(uint32_t start_ticks, uint32_t limit_ticks, uint32_t spin, uint32_t fallback_spins);
uint64_t knet_random_u64_internal(void);
int      knet_send_ipv4_mac_internal(
    const uint8_t dst_mac[6],
    uint32_t src_ip,
    uint32_t dst_ip,
    uint8_t proto,
    const uint8_t *payload,
    uint32_t payload_len
);
uint32_t knet_poll_locked_internal(void);
void     knet_wait_rx_internal(void);
int      knet_arp_resolve_locked_internal(uint32_t target_ip, uint8_t mac_out[6], uint32_t timeout_ms);
uint16_t knet_ephemeral_port_internal(void);
void     knet_tcp_handle_segment_internal(const KNET_IPV4_INFO *ip, const uint8_t *l4, uint32_t l4_len);

#endif
