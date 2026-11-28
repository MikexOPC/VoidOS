#include "net.h"
#include "kernel/diagnostics/log.h"
#include "kernel/mm/heap/heap.h"
#include "kernel/security/random.h"
#include "kernel/sync/internal.h"

#define KNET_ARP_CACHE_CAP  64U
#define KNET_TCP_MAX_CONNS  32U
#define KNET_TCP_RX_CAP     8192U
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
    uint16_t  Pad;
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
    KNET_ARP_ENTRY      Arp[KNET_ARP_CACHE_CAP];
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
    KNET_TCP_CONN       Tcp[KNET_TCP_MAX_CONNS];
} KERNEL_NET_STATE;

static KERNEL_NET_STATE knet_state;
static const uint8_t KNET_BCAST_MAC[6] = {0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU};
static const uint8_t KNET_ZERO_MAC[6] = {0U, 0U, 0U, 0U, 0U, 0U};

// ====== net_enter_private ======

static int net_enter_private(void)
{
    if (!knet_state.Ready || !knet_state.Lock.Ready)
        return 0;
    for (uint32_t attempt = 0; attempt < 1000000U; ++attempt) {
        uint64_t saved_if = ks_irq_save();
        KERNEL_LOCK_CONTEXT *context = kernel_lock_current_context();
        if (!context) {
            ks_irq_restore(saved_if);
            return 0;
        }
        KERNEL_LOCK_GUARD guard = {0};
        if (!kernel_lock_acquire(&knet_state.Lock, context, &guard)) {
            ks_irq_restore(saved_if);
            return 0;
        }
        if (!knet_state.Ready) {
            (void)kernel_lock_release(context, &guard);
            ks_irq_restore(saved_if);
            return 0;
        }
        if (!knet_state.IoBusy) {
            knet_state.IoBusy = 1U;
            if (!kernel_lock_release(context, &guard))
                ks_fail_stop("NET_LOCK_RELEASE_FAILED");
            ks_irq_restore(saved_if);
            return 1;
        }
        if (!kernel_lock_release(context, &guard))
            ks_fail_stop("NET_LOCK_RELEASE_FAILED");
        ks_irq_restore(saved_if);
        ks_pause();
    }
    return 0;
}

// ====== net_leave_private ======

static void net_leave_private(void)
{
    uint64_t saved_if = ks_irq_save();
    KERNEL_LOCK_CONTEXT *context = kernel_lock_current_context();
    if (!context)
        ks_fail_stop("NET_LOCK_CONTEXT_MISSING");
    KERNEL_LOCK_GUARD guard = {0};
    if (!kernel_lock_acquire(&knet_state.Lock, context, &guard))
        ks_fail_stop("NET_LOCK_REACQUIRE_FAILED");
    knet_state.IoBusy = 0U;
    if (!kernel_lock_release(context, &guard))
        ks_fail_stop("NET_LOCK_RELEASE_FAILED");
    ks_irq_restore(saved_if);
}

// ====== clock_ms_private ======

static uint32_t ticks_for_ms_private(uint32_t ms)
{
    uint64_t ticks = ((uint64_t)ms * (uint64_t)knet_state.Clock.Hz) / 1000ULL;
    return ticks ? (uint32_t)ticks : 1U;
}

static uint32_t elapsed_ms_private(uint32_t start_ticks)
{
    if (!knet_state.HasClock)
        return 0U;
    uint32_t dt = kernel_clock_elapsed(&knet_state.Clock, start_ticks);
    return (uint32_t)(((uint64_t)dt * 1000ULL) / (uint64_t)knet_state.Clock.Hz);
}

// ====== wait_expired_private ======

static int wait_expired_private(uint32_t start_ticks, uint32_t limit_ticks, uint32_t spin, uint32_t fallback_spins)
{
    if (knet_state.HasClock)
        return kernel_clock_elapsed(&knet_state.Clock, start_ticks) >= limit_ticks;
    return spin >= fallback_spins;
}

// ====== net_random_u64_private ======

static uint64_t net_random_u64_private(void)
{
    uint64_t value = 0ULL;
    if (kernel_random_ready() && kernel_random_u64(&value))
        return value;
    uint32_t tick = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &tick);
    uint64_t mac_mix = 0ULL;
    if (knet_state.Dev) {
        for (uint32_t i = 0; i < 6U; ++i)
            mac_mix = (mac_mix << 8) | (uint64_t)knet_state.Dev->Mac[i];
    }
    knet_state.RngFallback += 0x9E3779B97F4A7C15ULL ^ ((uint64_t)tick << 17) ^ mac_mix;
    uint64_t z = knet_state.RngFallback;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// ====== mac_is_unicast_private ======

static int mac_is_unicast_private(const uint8_t mac[6])
{
    if ((mac[0] & 1U) != 0U)
        return 0;
    uint8_t any = 0U;
    for (uint32_t i = 0; i < 6U; ++i)
        any |= mac[i];
    return any != 0U;
}

// ====== arp_store_private ======

static void arp_store_private(uint32_t ip, const uint8_t mac[6])
{
    if (!ip)
        return;
    for (uint32_t i = 0; i < KNET_ARP_CACHE_CAP; ++i) {
        if (knet_state.Arp[i].Valid && knet_state.Arp[i].Ip == ip) {
            for (uint32_t j = 0; j < 6U; ++j)
                knet_state.Arp[i].Mac[j] = mac[j];
            return;
        }
    }
    uint32_t slot = knet_state.ArpCursor % KNET_ARP_CACHE_CAP;
    knet_state.ArpCursor = (slot + 1U) % KNET_ARP_CACHE_CAP;
    knet_state.Arp[slot].Ip = ip;
    for (uint32_t j = 0; j < 6U; ++j)
        knet_state.Arp[slot].Mac[j] = mac[j];
    knet_state.Arp[slot].Valid = 1U;
}

// ====== arp_lookup_private ======

static int arp_lookup_private(uint32_t ip, uint8_t mac_out[6])
{
    for (uint32_t i = 0; i < KNET_ARP_CACHE_CAP; ++i) {
        if (knet_state.Arp[i].Valid && knet_state.Arp[i].Ip == ip) {
            for (uint32_t j = 0; j < 6U; ++j)
                mac_out[j] = knet_state.Arp[i].Mac[j];
            return 1;
        }
    }
    return 0;
}

// ====== send_eth_private ======

static int send_eth_private(const uint8_t dst_mac[6], uint16_t ethertype, const uint8_t *payload, uint32_t len)
{
    if (!knet_state.Dev || !knet_state.Dev->Ops || !knet_state.Dev->Ops->SendFrame)
        return KERNEL_NET_ERR_IO;
    uint8_t frame[KERNEL_NET_MAX_FRAME_BYTES];
    uint32_t flen = knet_eth_build(frame, sizeof(frame), dst_mac, knet_state.Dev->Mac, ethertype, payload, len);
    if (!flen)
        return KERNEL_NET_ERR_PARAM;
    return knet_state.Dev->Ops->SendFrame(knet_state.Dev->Context, frame, flen);
}

// ====== send_ipv4_mac_private ======

static int send_ipv4_mac_private(
    const uint8_t dst_mac[6],
    uint32_t src_ip,
    uint32_t dst_ip,
    uint8_t proto,
    const uint8_t *payload,
    uint32_t payload_len
)
{
    uint8_t ip_pkt[KERNEL_NET_MTU];
    uint16_t id = ++knet_state.NextIdent;
    uint32_t ilen = knet_ipv4_build(ip_pkt, sizeof(ip_pkt), src_ip, dst_ip, proto, id, payload, payload_len);
    if (!ilen)
        return KERNEL_NET_ERR_PARAM;
    return send_eth_private(dst_mac, KNET_ETHERTYPE_IPV4, ip_pkt, ilen);
}

// ====== handle_frame_private ======

static void handle_frame_private(const uint8_t *frame, uint32_t len)
{
    KNET_ETH_INFO eth;
    if (!knet_eth_parse(frame, len, &eth))
        return;

    const uint8_t *l3 = frame + eth.PayloadOffset;
    uint32_t l3_len = eth.PayloadLen;

    if (eth.EtherType == KNET_ETHERTYPE_ARP) {
        KNET_ARP_INFO arp;
        if (!knet_arp_parse(l3, l3_len, &arp))
            return;
        int valid_sender = arp.SenderIp != 0U && arp.SenderIp != 0xFFFFFFFFU &&
            mac_is_unicast_private(arp.SenderMac) &&
            (!knet_state.Configured ||
             (arp.SenderIp != knet_state.Ip &&
              (arp.SenderIp & knet_state.Mask) == (knet_state.Ip & knet_state.Mask)));
        if (arp.Opcode == 2U && valid_sender &&
            knet_state.ArpWaitActive && arp.SenderIp == knet_state.ArpWaitIp) {
            arp_store_private(arp.SenderIp, arp.SenderMac);
        } else if (arp.Opcode == 1U && valid_sender &&
                   knet_state.Configured && arp.TargetIp == knet_state.Ip) {
            uint8_t reply[28];
            uint32_t rlen = knet_arp_build(
                reply, sizeof(reply), 2U,
                knet_state.Dev->Mac, knet_state.Ip,
                arp.SenderMac, arp.SenderIp
            );
            if (rlen)
                (void)send_eth_private(arp.SenderMac, KNET_ETHERTYPE_ARP, reply, rlen);
        }
        return;
    }

    if (eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;

    KNET_IPV4_INFO ip;
    if (!knet_ipv4_parse(l3, l3_len, &ip))
        return;

    const uint8_t *l4 = l3 + ip.HeaderLen;
    uint32_t l4_len = ip.PayloadLen;

    if (ip.Protocol == KNET_IP_PROTO_ICMP) {
        KNET_ICMP_INFO icmp;
        if (!knet_icmp_parse(l4, l4_len, &icmp))
            return;
        if (icmp.IcmpType == KNET_ICMP_ECHO_REQUEST && knet_state.Configured && ip.DstIp == knet_state.Ip) {
            uint8_t reply[1480];
            uint32_t rlen = knet_icmp_build_echo(
                reply, sizeof(reply), KNET_ICMP_ECHO_REPLY,
                icmp.Id, icmp.Seq, l4 + 8U, icmp.PayloadLen
            );
            if (rlen)
                (void)send_ipv4_mac_private(eth.Src, knet_state.Ip, ip.SrcIp, KNET_IP_PROTO_ICMP, reply, rlen);
        } else if (icmp.IcmpType == KNET_ICMP_ECHO_REPLY && knet_state.PingWaitActive &&
                   ip.SrcIp == knet_state.PingWaitIp &&
                   icmp.Id == knet_state.PingWaitId && icmp.Seq == knet_state.PingWaitSeq) {
            knet_state.PingReplyReceived = 1U;
        }
        return;
    }

    if (ip.Protocol == KNET_IP_PROTO_UDP) {
        KNET_UDP_INFO udp;
        if (!knet_udp_parse(l4, l4_len, &udp))
            return;
        if (knet_state.UdpWaitActive && udp.DstPort == knet_state.UdpWaitPort &&
            !knet_state.UdpWaitReceived &&
            (!knet_state.UdpWaitSrcPort || udp.SrcPort == knet_state.UdpWaitSrcPort) &&
            (!knet_state.UdpWaitSrcIp ||
             (ip.SrcIp == knet_state.UdpWaitSrcIp &&
              (!knet_state.Configured || ip.DstIp == knet_state.Ip)))) {
            uint32_t copy_len = udp.PayloadLen;
            if (copy_len > KNET_UDP_WAIT_CAP)
                copy_len = KNET_UDP_WAIT_CAP;
            for (uint32_t i = 0; i < copy_len; ++i)
                knet_state.UdpWaitData[i] = l4[8U + i];
            knet_state.UdpWaitLen = copy_len;
            knet_state.UdpWaitReceived = 1U;
        }
        return;
    }

    if (ip.Protocol == KNET_IP_PROTO_TCP && knet_state.Configured && ip.DstIp == knet_state.Ip) {
        KNET_TCP_INFO tcp;
        if (!knet_tcp_parse(ip.SrcIp, ip.DstIp, l4, l4_len, &tcp))
            return;
        for (uint32_t i = 0; i < KNET_TCP_MAX_CONNS; ++i) {
            KNET_TCP_CONN *c = &knet_state.Tcp[i];
            if (c->State == KNET_TCP_CLOSED || c->RemoteIp != ip.SrcIp ||
                c->RemotePort != tcp.SrcPort || c->LocalPort != tcp.DstPort)
                continue;

            if ((tcp.Flags & KNET_TCP_RST) != 0U) {
                if (c->State == KNET_TCP_SYN_SENT) {
                    if ((tcp.Flags & KNET_TCP_ACK) != 0U && tcp.Ack == c->SndNxt)
                        c->State = KNET_TCP_PEER_CLOSED;
                } else if (tcp.Seq == c->RcvNxt) {
                    c->State = KNET_TCP_PEER_CLOSED;
                } else {
                    // RFC 5961 §3.2: in-window non-exact RST triggers a Challenge ACK; out-of-window RST is dropped.
                    uint32_t rcv_wnd = KNET_TCP_RX_CAP - c->RxCount;
                    if (rcv_wnd > 0U && (uint32_t)(tcp.Seq - c->RcvNxt) < rcv_wnd) {
                        uint8_t ack_seg[20];
                        uint32_t alen = knet_tcp_build(
                            ack_seg, sizeof(ack_seg), knet_state.Ip, c->RemoteIp,
                            c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                            KNET_TCP_ACK, (uint16_t)rcv_wnd, NULL, 0U
                        );
                        if (alen)
                            (void)send_ipv4_mac_private(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, ack_seg, alen);
                    }
                }
                return;
            }
            if (c->State == KNET_TCP_SYN_SENT) {
                if ((tcp.Flags & (KNET_TCP_SYN | KNET_TCP_ACK)) == (KNET_TCP_SYN | KNET_TCP_ACK) &&
                    tcp.Ack == c->SndNxt) {
                    c->SndUna = tcp.Ack;
                    c->RcvNxt = tcp.Seq + 1U;
                    c->State = KNET_TCP_ESTABLISHED;
                    uint8_t ack_seg[20];
                    uint32_t alen = knet_tcp_build(
                        ack_seg, sizeof(ack_seg), knet_state.Ip, c->RemoteIp,
                        c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                        KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
                    );
                    if (alen)
                        (void)send_ipv4_mac_private(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, ack_seg, alen);
                }
                return;
            }

            if ((tcp.Flags & KNET_TCP_ACK) != 0U) {
                if ((int32_t)(tcp.Ack - c->SndUna) > 0 && (int32_t)(c->SndNxt - tcp.Ack) >= 0)
                    c->SndUna = tcp.Ack;
            }

            int need_ack = 0;
            if (tcp.PayloadLen > 0U && tcp.Seq == c->RcvNxt && c->RxBuf) {
                const uint8_t *pay = l4 + tcp.HeaderLen;
                uint32_t space = KNET_TCP_RX_CAP - c->RxCount;
                uint32_t take = tcp.PayloadLen < space ? tcp.PayloadLen : space;
                for (uint32_t k = 0; k < take; ++k) {
                    c->RxBuf[c->RxTail] = pay[k];
                    c->RxTail = (c->RxTail + 1U) % KNET_TCP_RX_CAP;
                }
                c->RxCount += take;
                c->RcvNxt += take;
                need_ack = 1;
            }
            if ((tcp.Flags & KNET_TCP_FIN) != 0U && tcp.Seq + tcp.PayloadLen == c->RcvNxt) {
                c->RcvNxt += 1U;
                c->State = KNET_TCP_PEER_CLOSED;
                need_ack = 1;
            }
            if (need_ack) {
                uint8_t ack_seg[20];
                uint32_t alen = knet_tcp_build(
                    ack_seg, sizeof(ack_seg), knet_state.Ip, c->RemoteIp,
                    c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                    KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
                );
                if (alen)
                    (void)send_ipv4_mac_private(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, ack_seg, alen);
            }
            return;
        }
    }
}

// ====== poll_locked_private ======

static void poll_locked_private(void)
{
    if (!knet_state.Dev || !knet_state.Dev->Ops || !knet_state.Dev->Ops->PollRx)
        return;
    uint8_t frame[KERNEL_NET_MAX_FRAME_BYTES];
    for (uint32_t burst = 0; burst < 32U; ++burst) {
        uint32_t len = 0U;
        int rc = knet_state.Dev->Ops->PollRx(knet_state.Dev->Context, frame, sizeof(frame), &len);
        if (rc != KERNEL_NET_OK || len < KERNEL_NET_ETH_HEADER_BYTES)
            break;
        handle_frame_private(frame, len);
    }
}

// ====== kernel_net_poll ======

void kernel_net_poll(void)
{
    if (!net_enter_private())
        return;
    poll_locked_private();
    net_leave_private();
}

// ====== dhcp_exchange_private ======

static int dhcp_exchange_private(void)
{
    uint32_t xid = (uint32_t)net_random_u64_private();
    if (!xid)
        xid = 1U;
    uint8_t dhcp_tx[320];
    uint8_t udp_tx[360];

    // Step 1: DHCP DISCOVER -> OFFER
    uint32_t dlen = knet_dhcp_build_discover(dhcp_tx, sizeof(dhcp_tx), knet_state.Dev->Mac, xid);
    if (!dlen)
        return 0;
    uint32_t ulen = knet_udp_build(
        udp_tx, sizeof(udp_tx), 0U, 0xFFFFFFFFU,
        KNET_DHCP_CLIENT_PORT, KNET_DHCP_SERVER_PORT, dhcp_tx, dlen
    );
    if (!ulen)
        return 0;

    KNET_DHCP_REPLY offer = {0};
    int got_offer = 0;
    for (uint32_t attempt = 0; attempt < 3U && !got_offer; ++attempt) {
        knet_state.UdpWaitActive = 1U;
        knet_state.UdpWaitSrcIp = 0U;
        knet_state.UdpWaitPort = KNET_DHCP_CLIENT_PORT;
        knet_state.UdpWaitSrcPort = KNET_DHCP_SERVER_PORT;
        knet_state.UdpWaitLen = 0U;
        knet_state.UdpWaitReceived = 0U;

        (void)send_ipv4_mac_private(KNET_BCAST_MAC, 0U, 0xFFFFFFFFU, KNET_IP_PROTO_UDP, udp_tx, ulen);

        uint32_t start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &start);
        uint32_t limit = ticks_for_ms_private(1000U);
        for (uint32_t spin = 0; spin < 200000U; ++spin) {
            poll_locked_private();
            if (knet_state.UdpWaitReceived) {
                KNET_DHCP_REPLY rep;
                if (knet_dhcp_parse_reply(knet_state.UdpWaitData, knet_state.UdpWaitLen, &rep) &&
                    rep.Xid == xid && rep.MsgType == KNET_DHCP_OFFER && rep.YourIp != 0U) {
                    offer = rep;
                    got_offer = 1;
                    break;
                }
                knet_state.UdpWaitReceived = 0U;
            }
            if (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit)
                break;
        }
        knet_state.UdpWaitActive = 0U;
    }
    if (!got_offer)
        return 0;

    // Step 2: DHCP REQUEST -> ACK
    uint32_t server_ip = offer.ServerIp ? offer.ServerIp : offer.GatewayIp;
    dlen = knet_dhcp_build_request(dhcp_tx, sizeof(dhcp_tx), knet_state.Dev->Mac, xid, offer.YourIp, server_ip);
    if (!dlen)
        return 0;
    ulen = knet_udp_build(
        udp_tx, sizeof(udp_tx), 0U, 0xFFFFFFFFU,
        KNET_DHCP_CLIENT_PORT, KNET_DHCP_SERVER_PORT, dhcp_tx, dlen
    );
    if (!ulen)
        return 0;

    KNET_DHCP_REPLY ack = {0};
    int got_ack = 0;
    for (uint32_t attempt = 0; attempt < 3U && !got_ack; ++attempt) {
        knet_state.UdpWaitActive = 1U;
        knet_state.UdpWaitSrcIp = server_ip;
        knet_state.UdpWaitPort = KNET_DHCP_CLIENT_PORT;
        knet_state.UdpWaitSrcPort = KNET_DHCP_SERVER_PORT;
        knet_state.UdpWaitLen = 0U;
        knet_state.UdpWaitReceived = 0U;

        (void)send_ipv4_mac_private(KNET_BCAST_MAC, 0U, 0xFFFFFFFFU, KNET_IP_PROTO_UDP, udp_tx, ulen);

        uint32_t start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &start);
        uint32_t limit = ticks_for_ms_private(1000U);
        for (uint32_t spin = 0; spin < 200000U; ++spin) {
            poll_locked_private();
            if (knet_state.UdpWaitReceived) {
                KNET_DHCP_REPLY rep;
                if (knet_dhcp_parse_reply(knet_state.UdpWaitData, knet_state.UdpWaitLen, &rep) &&
                    rep.Xid == xid && rep.MsgType == KNET_DHCP_ACK && rep.YourIp != 0U) {
                    ack = rep;
                    got_ack = 1;
                    break;
                }
                knet_state.UdpWaitReceived = 0U;
            }
            if (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit)
                break;
        }
        knet_state.UdpWaitActive = 0U;
    }
    if (!got_ack)
        return 0;

    knet_state.Ip = ack.YourIp;
    knet_state.Mask = ack.SubnetMask ? ack.SubnetMask : 0xFFFFFF00U;
    knet_state.Gateway = ack.GatewayIp ? ack.GatewayIp : offer.GatewayIp;
    knet_state.Dns = ack.DnsIp ? ack.DnsIp : offer.DnsIp;
    knet_state.DhcpServer = server_ip;
    knet_state.Configured = 1U;
    return 1;
}

// ====== kernel_net_start ======

int kernel_net_start(KERNEL_HEAP *heap, KERNEL_NET_DEVICE *dev, const KERNEL_CLOCK *clock)
{
    for (uint32_t i = 0; i < sizeof(knet_state); ++i)
        ((uint8_t *)&knet_state)[i] = 0U;
    if (!dev)
        return 1;

    if (!kernel_lock_initialize(&knet_state.Lock, KERNEL_NET_LOCK_RANK))
        return 0;

    knet_state.Heap = heap;
    knet_state.Dev = dev;
    if (clock && clock->Read && clock->Hz) {
        knet_state.Clock = *clock;
        knet_state.HasClock = 1U;
    }

    if (dhcp_exchange_private()) {
        (void)(kernel_text("KERNEL_NET_IP: ") && kernel_number(knet_state.Ip) &&
            kernel_text("\nKERNEL_NET_GW: ") && kernel_number(knet_state.Gateway) &&
            kernel_text("\nKERNEL_NET_DNS: ") && kernel_number(knet_state.Dns) &&
            kernel_text("\n") && kernel_log(0, "KERNEL_NET_DHCP_OK"));
    } else {
        (void)kernel_log(2, "KERNEL_NET_DHCP_TIMEOUT");
    }
    knet_state.Ready = 1U;
    return 1;
}

// ====== kernel_net_info ======

int kernel_net_info(KERNEL_NET_INFO *out)
{
    if (!out)
        return 0;
    for (uint32_t i = 0; i < sizeof(*out); ++i)
        ((uint8_t *)out)[i] = 0U;
    if (!net_enter_private())
        return 1;
    if (knet_state.Dev) {
        for (uint32_t i = 0; i < 6U; ++i)
            out->Mac[i] = knet_state.Dev->Mac[i];
        out->Ip = knet_state.Ip;
        out->Mask = knet_state.Mask;
        out->Gateway = knet_state.Gateway;
        out->Dns = knet_state.Dns;
        out->Present = 1U;
        out->Configured = knet_state.Configured;
        out->LinkUp = (knet_state.Dev->Ops && knet_state.Dev->Ops->LinkUp)
            ? (uint32_t)(knet_state.Dev->Ops->LinkUp(knet_state.Dev->Context) != 0)
            : 0U;
        out->TxPackets = knet_state.Dev->TxPackets;
        out->RxPackets = knet_state.Dev->RxPackets;
    }
    net_leave_private();
    return 1;
}

// ====== arp_resolve_locked_private ======

static int arp_resolve_locked_private(uint32_t target_ip, uint8_t mac_out[6], uint32_t timeout_ms)
{
    if (!knet_state.Dev || !knet_state.Configured || !mac_out || !target_ip)
        return KERNEL_NET_ERR_PARAM;

    if (target_ip == 0xFFFFFFFFU) {
        for (uint32_t i = 0; i < 6U; ++i)
            mac_out[i] = 0xFFU;
        return KERNEL_NET_OK;
    }

    uint32_t next_hop = ((target_ip & knet_state.Mask) == (knet_state.Ip & knet_state.Mask))
        ? target_ip
        : knet_state.Gateway;
    if (!next_hop)
        return KERNEL_NET_ERR_IO;

    if (arp_lookup_private(next_hop, mac_out))
        return KERNEL_NET_OK;

    uint8_t arp[28];
    uint32_t alen = knet_arp_build(
        arp, sizeof(arp), 1U,
        knet_state.Dev->Mac, knet_state.Ip,
        KNET_ZERO_MAC, next_hop
    );
    if (!alen)
        return KERNEL_NET_ERR_PARAM;

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = ticks_for_ms_private(timeout_ms ? timeout_ms : 1000U);

    knet_state.ArpWaitActive = 1U;
    knet_state.ArpWaitIp = next_hop;

    for (uint32_t attempt = 0; attempt < 2U; ++attempt) {
        (void)send_eth_private(KNET_BCAST_MAC, KNET_ETHERTYPE_ARP, arp, alen);
        uint32_t step_limit = limit / 2U;
        if (!step_limit)
            step_limit = 1U;
        uint32_t step_start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &step_start);
        for (uint32_t spin = 0; !wait_expired_private(step_start, step_limit, spin, 100000U); ++spin) {
            poll_locked_private();
            if (arp_lookup_private(next_hop, mac_out)) {
                knet_state.ArpWaitActive = 0U;
                knet_state.ArpWaitIp = 0U;
                return KERNEL_NET_OK;
            }
        }
        if (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit) {
            knet_state.ArpWaitActive = 0U;
            knet_state.ArpWaitIp = 0U;
            return KERNEL_NET_ERR_TIMEOUT;
        }
    }
    knet_state.ArpWaitActive = 0U;
    knet_state.ArpWaitIp = 0U;
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_arp_resolve ======

int kernel_net_arp_resolve(uint32_t target_ip, uint8_t mac_out[6], uint32_t timeout_ms)
{
    if (!mac_out || !target_ip)
        return KERNEL_NET_ERR_PARAM;
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;
    int rc = arp_resolve_locked_private(target_ip, mac_out, timeout_ms);
    net_leave_private();
    return rc;
}

// ====== kernel_net_send_ipv4 ======

int kernel_net_send_ipv4(uint32_t dst_ip, uint8_t proto, const uint8_t *payload, uint32_t payload_len)
{
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;
    uint8_t dst_mac[6];
    int rc = arp_resolve_locked_private(dst_ip, dst_mac, 1000U);
    if (rc == KERNEL_NET_OK)
        rc = send_ipv4_mac_private(dst_mac, knet_state.Ip, dst_ip, proto, payload, payload_len);
    net_leave_private();
    return rc;
}

// ====== kernel_net_ping ======

int kernel_net_ping(uint32_t target_ip, uint32_t timeout_ms, uint32_t *rtt_ms_out)
{
    if (!target_ip)
        return KERNEL_NET_ERR_PARAM;
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;

    int rc = KERNEL_NET_ERR_PARAM;
    if (!knet_state.Dev || !knet_state.Configured) {
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }

    uint8_t dst_mac[6];
    rc = arp_resolve_locked_private(target_ip, dst_mac, 1000U);
    if (rc != KERNEL_NET_OK) {
        net_leave_private();
        return rc;
    }

    uint16_t id = (uint16_t)net_random_u64_private();
    if (!id)
        id = 1U;
    uint16_t seq = ++knet_state.NextPingSeq;
    uint8_t payload[16] = {'V','o','i','d','O','S','-','I','C','M','P','-','P','I','N','G'};
    uint8_t icmp[64];
    uint32_t ilen = knet_icmp_build_echo(icmp, sizeof(icmp), KNET_ICMP_ECHO_REQUEST, id, seq, payload, sizeof(payload));
    if (!ilen) {
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }

    knet_state.PingWaitActive = 1U;
    knet_state.PingWaitIp = target_ip;
    knet_state.PingWaitId = id;
    knet_state.PingWaitSeq = seq;
    knet_state.PingReplyReceived = 0U;

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);

    rc = send_ipv4_mac_private(dst_mac, knet_state.Ip, target_ip, KNET_IP_PROTO_ICMP, icmp, ilen);
    if (rc != KERNEL_NET_OK) {
        knet_state.PingWaitActive = 0U;
        net_leave_private();
        return rc;
    }

    uint32_t limit = ticks_for_ms_private(timeout_ms ? timeout_ms : 2000U);
    rc = KERNEL_NET_ERR_TIMEOUT;
    for (uint32_t spin = 0; !wait_expired_private(start, limit, spin, 400000U); ++spin) {
        poll_locked_private();
        if (knet_state.PingReplyReceived) {
            if (rtt_ms_out)
                *rtt_ms_out = elapsed_ms_private(start);
            rc = KERNEL_NET_OK;
            break;
        }
    }
    knet_state.PingWaitActive = 0U;
    net_leave_private();
    return rc;
}

// ====== udp_exchange_locked_private ======

static int udp_exchange_locked_private(
    uint32_t dst_ip,
    uint16_t src_port,
    uint16_t dst_port,
    const uint8_t *req,
    uint32_t req_len,
    uint8_t *resp_out,
    uint32_t resp_cap,
    uint32_t *resp_len_out,
    uint32_t timeout_ms
)
{
    if (!knet_state.Dev || !knet_state.Configured || !dst_ip || !req || !resp_out || !resp_len_out)
        return KERNEL_NET_ERR_PARAM;

    uint8_t dst_mac[6];
    int rc = arp_resolve_locked_private(dst_ip, dst_mac, 1000U);
    if (rc != KERNEL_NET_OK)
        return rc;

    uint8_t udp[1480];
    uint32_t ulen = knet_udp_build(udp, sizeof(udp), knet_state.Ip, dst_ip, src_port, dst_port, req, req_len);
    if (!ulen)
        return KERNEL_NET_ERR_PARAM;

    knet_state.UdpWaitActive = 1U;
    knet_state.UdpWaitSrcIp = dst_ip;
    knet_state.UdpWaitPort = src_port;
    knet_state.UdpWaitSrcPort = dst_port;
    knet_state.UdpWaitLen = 0U;
    knet_state.UdpWaitReceived = 0U;

    rc = send_ipv4_mac_private(dst_mac, knet_state.Ip, dst_ip, KNET_IP_PROTO_UDP, udp, ulen);
    if (rc != KERNEL_NET_OK) {
        knet_state.UdpWaitActive = 0U;
        return rc;
    }

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = ticks_for_ms_private(timeout_ms ? timeout_ms : 2000U);

    for (uint32_t spin = 0; !wait_expired_private(start, limit, spin, 400000U); ++spin) {
        poll_locked_private();
        if (knet_state.UdpWaitReceived) {
            uint32_t copy_len = knet_state.UdpWaitLen;
            if (copy_len > resp_cap)
                copy_len = resp_cap;
            for (uint32_t i = 0; i < copy_len; ++i)
                resp_out[i] = knet_state.UdpWaitData[i];
            *resp_len_out = copy_len;
            knet_state.UdpWaitActive = 0U;
            return KERNEL_NET_OK;
        }
    }
    knet_state.UdpWaitActive = 0U;
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_udp_exchange ======

int kernel_net_udp_exchange(
    uint32_t dst_ip,
    uint16_t src_port,
    uint16_t dst_port,
    const uint8_t *req,
    uint32_t req_len,
    uint8_t *resp_out,
    uint32_t resp_cap,
    uint32_t *resp_len_out,
    uint32_t timeout_ms
)
{
    if (!dst_ip || !req || !resp_out || !resp_len_out)
        return KERNEL_NET_ERR_PARAM;
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;
    int rc = udp_exchange_locked_private(
        dst_ip, src_port, dst_port, req, req_len,
        resp_out, resp_cap, resp_len_out, timeout_ms
    );
    net_leave_private();
    return rc;
}

// ====== next_ephemeral_port_private ======

static uint16_t next_ephemeral_port_private(void)
{
    for (uint32_t attempt = 0; attempt < 64U; ++attempt) {
        uint16_t p = (uint16_t)(49152U + (uint16_t)(net_random_u64_private() % 16384U));
        int in_use = 0;
        for (uint32_t i = 0; i < KNET_TCP_MAX_CONNS; ++i) {
            if (knet_state.Tcp[i].State != KNET_TCP_CLOSED && knet_state.Tcp[i].LocalPort == p) {
                in_use = 1;
                break;
            }
        }
        if (!in_use)
            return p;
    }
    return (uint16_t)(49152U + (uint16_t)(net_random_u64_private() % 16384U));
}

// ====== kernel_net_dns_resolve ======

int kernel_net_dns_resolve(const char *hostname, uint32_t host_len, uint32_t *ip_out, uint32_t timeout_ms)
{
    if (!hostname || !host_len || !ip_out)
        return KERNEL_NET_ERR_PARAM;

    if (knet_parse_ipv4((const uint8_t *)hostname, host_len, ip_out))
        return KERNEL_NET_OK;

    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;

    if (!knet_state.Dev || !knet_state.Configured || !knet_state.Dns) {
        net_leave_private();
        return KERNEL_NET_ERR_IO;
    }

    uint16_t tx_id = (uint16_t)net_random_u64_private();
    if (!tx_id)
        tx_id = 1U;
    uint8_t query[320];
    uint32_t qlen = knet_dns_build_query(query, sizeof(query), tx_id, (const uint8_t *)hostname, host_len);
    if (!qlen) {
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }

    uint8_t resp[512];
    uint32_t rlen = 0U;
    uint16_t sport = next_ephemeral_port_private();
    int rc = udp_exchange_locked_private(
        knet_state.Dns, sport, 53U,
        query, qlen, resp, sizeof(resp), &rlen,
        timeout_ms ? timeout_ms : 2500U
    );
    net_leave_private();
    if (rc != KERNEL_NET_OK)
        return rc;

    if (!knet_dns_parse_response(resp, rlen, tx_id, ip_out))
        return KERNEL_NET_ERR_IO;
    return KERNEL_NET_OK;
}

// ====== tcp_close_slot_locked_private ======

static void tcp_close_slot_locked_private(KNET_TCP_CONN *c, int drain_poll)
{
    if (c->State == KNET_TCP_CLOSED)
        return;

    if (c->State == KNET_TCP_ESTABLISHED || c->State == KNET_TCP_PEER_CLOSED) {
        uint8_t fin_seg[20];
        uint32_t flen = knet_tcp_build(
            fin_seg, sizeof(fin_seg), knet_state.Ip, c->RemoteIp,
            c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
            KNET_TCP_FIN | KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
        );
        if (flen)
            (void)send_ipv4_mac_private(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, fin_seg, flen);
        if (drain_poll) {
            for (uint32_t i = 0; i < 1000U; ++i)
                poll_locked_private();
        }
    }

    KERNEL_HEAP *heap = knet_state.Heap;
    if (heap && c->RxBuf)
        (void)kernel_heap_free(heap, c->RxBuf);
    c->RxBuf = NULL;
    c->OwnerPid = 0ULL;
    c->State = KNET_TCP_CLOSED;
}

// ====== kernel_net_tcp_open ======

int kernel_net_tcp_open(uint64_t owner_pid, uint32_t dst_ip, uint16_t dst_port, uint32_t timeout_ms)
{
    if (!owner_pid || !dst_ip || !dst_port)
        return KERNEL_NET_ERR_PARAM;
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;

    if (!knet_state.Dev || !knet_state.Configured) {
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }

    uint8_t dst_mac[6];
    int rc = arp_resolve_locked_private(dst_ip, dst_mac, 1500U);
    if (rc != KERNEL_NET_OK) {
        net_leave_private();
        return rc;
    }

    int slot = -1;
    for (uint32_t i = 0; i < KNET_TCP_MAX_CONNS; ++i) {
        if (knet_state.Tcp[i].State == KNET_TCP_CLOSED) {
            slot = (int)i;
            break;
        }
    }
    if (slot < 0) {
        net_leave_private();
        return KERNEL_NET_ERR_FULL;
    }

    KERNEL_HEAP *heap = knet_state.Heap;
    if (!heap) {
        net_leave_private();
        return KERNEL_NET_ERR_IO;
    }
    uint8_t *rx_buf = (uint8_t *)kernel_heap_alloc(heap, KNET_TCP_RX_CAP, 16U);
    if (!rx_buf) {
        net_leave_private();
        return KERNEL_NET_ERR_FULL;
    }

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    for (uint32_t i = 0; i < sizeof(*c); ++i)
        ((uint8_t *)c)[i] = 0U;
    c->OwnerPid = owner_pid;
    c->State = KNET_TCP_SYN_SENT;
    c->RemoteIp = dst_ip;
    for (uint32_t i = 0; i < 6U; ++i)
        c->RemoteMac[i] = dst_mac[i];
    c->LocalPort = next_ephemeral_port_private();
    c->RemotePort = dst_port;
    uint32_t isn = (uint32_t)net_random_u64_private();
    if (!isn)
        isn = 1U;
    c->SndUna = isn;
    c->SndNxt = c->SndUna + 1U;
    c->RxBuf = rx_buf;

    uint8_t syn_seg[20];
    uint32_t slen = knet_tcp_build(
        syn_seg, sizeof(syn_seg), knet_state.Ip, c->RemoteIp,
        c->LocalPort, c->RemotePort, c->SndUna, 0U,
        KNET_TCP_SYN, (uint16_t)KNET_TCP_RX_CAP, NULL, 0U
    );
    if (!slen) {
        c->OwnerPid = 0ULL;
        c->State = KNET_TCP_CLOSED;
        c->RxBuf = NULL;
        (void)kernel_heap_free(heap, rx_buf);
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = ticks_for_ms_private(timeout_ms ? timeout_ms : 3000U);

    for (uint32_t attempt = 0; attempt < 2U; ++attempt) {
        (void)send_ipv4_mac_private(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, syn_seg, slen);
        uint32_t step_limit = limit / 2U;
        if (!step_limit)
            step_limit = 1U;
        uint32_t step_start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &step_start);
        for (uint32_t spin = 0; !wait_expired_private(step_start, step_limit, spin, 250000U); ++spin) {
            poll_locked_private();
            if (c->State == KNET_TCP_ESTABLISHED) {
                net_leave_private();
                return slot + 1;
            }
            if (c->State == KNET_TCP_PEER_CLOSED)
                break;
        }
        if (c->State == KNET_TCP_PEER_CLOSED ||
            (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit))
            break;
    }

    c->OwnerPid = 0ULL;
    c->State = KNET_TCP_CLOSED;
    c->RxBuf = NULL;
    (void)kernel_heap_free(heap, rx_buf);
    net_leave_private();
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_tcp_send ======

int kernel_net_tcp_send(uint64_t owner_pid, int handle, const uint8_t *data, uint32_t len, uint32_t timeout_ms)
{
    if (!owner_pid || handle < 1 || (uint32_t)handle > KNET_TCP_MAX_CONNS || (!data && len > 0U))
        return KERNEL_NET_ERR_PARAM;
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;

    KNET_TCP_CONN *c = &knet_state.Tcp[handle - 1];
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid) {
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }
    if (c->State != KNET_TCP_ESTABLISHED) {
        net_leave_private();
        return KERNEL_NET_ERR_IO;
    }

    uint32_t sent = 0U;
    uint32_t limit = ticks_for_ms_private(timeout_ms ? timeout_ms : 3000U);
    while (sent < len) {
        uint32_t chunk = len - sent;
        if (chunk > 1400U)
            chunk = 1400U;
        uint32_t seq_start = c->SndNxt;
        c->SndNxt += chunk;

        uint8_t seg[1440];
        uint32_t slen = knet_tcp_build(
            seg, sizeof(seg), knet_state.Ip, c->RemoteIp,
            c->LocalPort, c->RemotePort, seq_start, c->RcvNxt,
            KNET_TCP_PSH | KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount),
            data + sent, chunk
        );
        if (!slen) {
            net_leave_private();
            return KERNEL_NET_ERR_PARAM;
        }

        uint32_t start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &start);

        int acked = 0;
        for (uint32_t attempt = 0; attempt < 2U && !acked; ++attempt) {
            (void)send_ipv4_mac_private(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, seg, slen);
            uint32_t step_limit = limit / 2U;
            if (!step_limit)
                step_limit = 1U;
            uint32_t step_start = 0U;
            if (knet_state.HasClock)
                (void)kernel_clock_now(&knet_state.Clock, &step_start);
            for (uint32_t spin = 0; !wait_expired_private(step_start, step_limit, spin, 250000U); ++spin) {
                poll_locked_private();
                if ((int32_t)(c->SndUna - c->SndNxt) >= 0) {
                    acked = 1;
                    break;
                }
                if (c->State == KNET_TCP_CLOSED) {
                    net_leave_private();
                    return KERNEL_NET_ERR_IO;
                }
            }
            if (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit)
                break;
        }
        if (!acked) {
            net_leave_private();
            return KERNEL_NET_ERR_TIMEOUT;
        }
        sent += chunk;
    }
    net_leave_private();
    return (int)sent;
}

// ====== kernel_net_tcp_recv ======

int kernel_net_tcp_recv(uint64_t owner_pid, int handle, uint8_t *out, uint32_t cap, uint32_t timeout_ms)
{
    if (!owner_pid || handle < 1 || (uint32_t)handle > KNET_TCP_MAX_CONNS || !out || !cap)
        return KERNEL_NET_ERR_PARAM;
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;

    KNET_TCP_CONN *c = &knet_state.Tcp[handle - 1];
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid) {
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }
    if (!c->RxBuf) {
        net_leave_private();
        return KERNEL_NET_ERR_IO;
    }

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = ticks_for_ms_private(timeout_ms ? timeout_ms : 2500U);

    for (uint32_t spin = 0; !wait_expired_private(start, limit, spin, 500000U); ++spin) {
        poll_locked_private();
        if (c->RxCount > 0U) {
            uint32_t take = c->RxCount < cap ? c->RxCount : cap;
            for (uint32_t i = 0; i < take; ++i) {
                out[i] = c->RxBuf[c->RxHead];
                c->RxHead = (c->RxHead + 1U) % KNET_TCP_RX_CAP;
            }
            c->RxCount -= take;
            net_leave_private();
            return (int)take;
        }
        if (c->State == KNET_TCP_PEER_CLOSED) {
            net_leave_private();
            return 0;
        }
    }
    net_leave_private();
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_tcp_close ======

int kernel_net_tcp_close(uint64_t owner_pid, int handle)
{
    if (!owner_pid || handle < 1 || (uint32_t)handle > KNET_TCP_MAX_CONNS)
        return KERNEL_NET_ERR_PARAM;
    if (!net_enter_private())
        return KERNEL_NET_ERR_IO;

    KNET_TCP_CONN *c = &knet_state.Tcp[handle - 1];
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid) {
        net_leave_private();
        return KERNEL_NET_ERR_PARAM;
    }
    tcp_close_slot_locked_private(c, 1);
    net_leave_private();
    return KERNEL_NET_OK;
}

// ====== kernel_net_close_owned ======

void kernel_net_close_owned(uint64_t owner_pid)
{
    if (!owner_pid || !net_enter_private())
        return;
    for (uint32_t i = 0; i < KNET_TCP_MAX_CONNS; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State != KNET_TCP_CLOSED && c->OwnerPid == owner_pid)
            tcp_close_slot_locked_private(c, 0);
    }
    net_leave_private();
}
