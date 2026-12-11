#include "internal.h"

KERNEL_NET_STATE knet_state;
static const uint8_t KNET_BCAST_MAC[6] = {0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU};
static const uint8_t KNET_ZERO_MAC[6] = {0U, 0U, 0U, 0U, 0U, 0U};

// ====== knet_enter_internal ======

int knet_enter_internal(void)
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

// ====== knet_try_enter_internal ======

int knet_try_enter_internal(void)
{
    if (!knet_state.Ready || !knet_state.Lock.Ready)
        return 0;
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
    int acquired = 0;
    if (knet_state.Ready && !knet_state.IoBusy) {
        knet_state.IoBusy = 1U;
        acquired = 1;
    }
    if (!kernel_lock_release(context, &guard))
        ks_fail_stop("NET_LOCK_RELEASE_FAILED");
    ks_irq_restore(saved_if);
    return acquired;
}

// ====== knet_leave_internal ======

void knet_leave_internal(void)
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

// ====== knet_yield_wait_internal ======

int knet_yield_wait_internal(void)
{
    knet_leave_internal();
    knet_wait_rx_internal();
    return knet_enter_internal();
}

// ====== knet_ticks_for_ms_internal ======

uint32_t knet_ticks_for_ms_internal(uint32_t ms)
{
    uint64_t ticks = ((uint64_t)ms * (uint64_t)knet_state.Clock.Hz) / 1000ULL;
    return ticks ? (uint32_t)ticks : 1U;
}

// ====== elapsed_ms_private ======

static uint32_t elapsed_ms_private(uint32_t start_ticks)
{
    if (!knet_state.HasClock)
        return 0U;
    uint32_t dt = kernel_clock_elapsed(&knet_state.Clock, start_ticks);
    return (uint32_t)(((uint64_t)dt * 1000ULL) / (uint64_t)knet_state.Clock.Hz);
}

// ====== knet_wait_expired_internal ======

int knet_wait_expired_internal(uint32_t start_ticks, uint32_t limit_ticks, uint32_t spin, uint32_t fallback_spins)
{
    if (knet_state.HasClock)
        return kernel_clock_elapsed(&knet_state.Clock, start_ticks) >= limit_ticks;
    return spin >= fallback_spins;
}

// ====== knet_random_u64_internal ======

uint64_t knet_random_u64_internal(void)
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

// ====== knet_rate_allow_internal ======

// RFC 5961 §10 / RFC 4443 §2.4: fixed-window per-second rate limiter.
int knet_rate_allow_internal(uint32_t *window_ticks, uint32_t *count, uint32_t limit)
{
    if (!window_ticks
        || !count
        || !limit
    ) {
        return 0;
    }
    if (knet_state.HasClock) {
        uint32_t now = 0U;
        uint32_t period = knet_ticks_for_ms_internal(1000U);
        if (kernel_clock_now(&knet_state.Clock, &now)) {
            if (*count == 0U
                || (period > 0U && kernel_clock_elapsed(&knet_state.Clock, *window_ticks) >= period)
            ) {
                *window_ticks = now;
                *count = 0U;
            }
        }
    }
    if (*count >= limit) {
        return 0;
    }
    ++(*count);
    return 1;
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

// ====== arp_grow_locked_private ======

static int arp_grow_locked_private(void)
{
    KERNEL_HEAP *heap = knet_state.Heap;
    if (!heap || knet_state.ArpCap >= KNET_ARP_MAX_CAP)
        return 0;
    uint32_t new_cap = knet_state.ArpCap ? (knet_state.ArpCap * 2U) : KNET_ARP_INIT_CAP;
    if (new_cap > KNET_ARP_MAX_CAP)
        new_cap = KNET_ARP_MAX_CAP;
    size_t new_bytes = (size_t)new_cap * sizeof(KNET_ARP_ENTRY);
    KNET_ARP_ENTRY *table = (KNET_ARP_ENTRY *)kernel_heap_alloc(heap, new_bytes, 16U);
    if (!table)
        return 0;
    for (size_t i = 0; i < new_bytes; ++i)
        ((uint8_t *)table)[i] = 0U;
    if (knet_state.Arp && knet_state.ArpCap) {
        size_t old_bytes = (size_t)knet_state.ArpCap * sizeof(KNET_ARP_ENTRY);
        for (size_t i = 0; i < old_bytes; ++i)
            ((uint8_t *)table)[i] = ((const uint8_t *)knet_state.Arp)[i];
        (void)kernel_heap_free(heap, knet_state.Arp);
    }
    knet_state.Arp = table;
    knet_state.ArpCap = new_cap;
    return 1;
}

// ====== arp_store_private ======

static void arp_store_private(uint32_t ip, const uint8_t mac[6])
{
    if (!ip)
        return;
    if (!knet_state.Arp && !arp_grow_locked_private())
        return;
    for (uint32_t i = 0; i < knet_state.ArpCap; ++i) {
        if (knet_state.Arp[i].Valid && knet_state.Arp[i].Ip == ip) {
            for (uint32_t j = 0; j < 6U; ++j)
                knet_state.Arp[i].Mac[j] = mac[j];
            return;
        }
    }
    uint32_t slot = knet_state.ArpCap;
    for (uint32_t i = 0; i < knet_state.ArpCap; ++i) {
        if (!knet_state.Arp[i].Valid) {
            slot = i;
            break;
        }
    }
    if (slot == knet_state.ArpCap) {
        uint32_t old_cap = knet_state.ArpCap;
        if (arp_grow_locked_private()) {
            slot = old_cap;
        } else {
            slot = knet_state.ArpCursor % knet_state.ArpCap;
            knet_state.ArpCursor = (slot + 1U) % knet_state.ArpCap;
        }
    }
    if (!knet_state.Arp[slot].Valid)
        ++knet_state.ArpCount;
    knet_state.Arp[slot].Ip = ip;
    for (uint32_t j = 0; j < 6U; ++j)
        knet_state.Arp[slot].Mac[j] = mac[j];
    knet_state.Arp[slot].Valid = 1U;
}

// ====== arp_lookup_private ======

static int arp_lookup_private(uint32_t ip, uint8_t mac_out[6])
{
    if (!knet_state.Arp || !knet_state.ArpCap)
        return 0;
    for (uint32_t i = 0; i < knet_state.ArpCap; ++i) {
        if (knet_state.Arp[i].Valid && knet_state.Arp[i].Ip == ip) {
            for (uint32_t j = 0; j < 6U; ++j)
                mac_out[j] = knet_state.Arp[i].Mac[j];
            return 1;
        }
    }
    return 0;
}

// ====== arp_waiting_for_private ======

static int arp_waiting_for_private(uint32_t ip)
{
    for (uint32_t i = 0; i < KNET_MAX_WAITERS; ++i) {
        if (knet_state.ArpWaiters[i].Active && knet_state.ArpWaiters[i].TargetIp == ip)
            return 1;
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

// ====== knet_send_ipv4_mac_internal ======

int knet_send_ipv4_mac_internal(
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

// ====== knet_send_tcp_segment_internal ======

int knet_send_tcp_segment_internal(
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
)
{
    if (!knet_state.Dev || !knet_state.Dev->Ops || !knet_state.Dev->Ops->SendFrame)
        return KERNEL_NET_ERR_IO;
    uint8_t frame[KERNEL_NET_MAX_FRAME_BYTES];
    uint32_t tlen = knet_tcp_build(
        frame + 34U,
        (uint32_t)sizeof(frame) - 34U,
        src_ip,
        dst_ip,
        src_port,
        dst_port,
        seq,
        ack,
        flags,
        window,
        payload,
        payload_len
    );
    if (!tlen || 20U + tlen > KERNEL_NET_MTU)
        return KERNEL_NET_ERR_PARAM;

    // Build IPv4 header directly at frame + 14 (RFC 791) to avoid intermediate seg/ip_pkt copies.
    uint16_t total_len = (uint16_t)(20U + tlen);
    uint16_t id = ++knet_state.NextIdent;
    uint8_t *ip = frame + 14U;
    ip[0] = 0x45U;
    ip[1] = 0x00U;
    ip[2] = (uint8_t)(total_len >> 8);
    ip[3] = (uint8_t)(total_len & 0xFFU);
    ip[4] = (uint8_t)(id >> 8);
    ip[5] = (uint8_t)(id & 0xFFU);
    ip[6] = 0x40U;
    ip[7] = 0x00U;
    ip[8] = 64U;
    ip[9] = KNET_IP_PROTO_TCP;
    ip[10] = 0U;
    ip[11] = 0U;
    ip[12] = (uint8_t)(src_ip >> 24);
    ip[13] = (uint8_t)(src_ip >> 16);
    ip[14] = (uint8_t)(src_ip >> 8);
    ip[15] = (uint8_t)(src_ip & 0xFFU);
    ip[16] = (uint8_t)(dst_ip >> 24);
    ip[17] = (uint8_t)(dst_ip >> 16);
    ip[18] = (uint8_t)(dst_ip >> 8);
    ip[19] = (uint8_t)(dst_ip & 0xFFU);
    uint32_t sum = 0U;
    for (uint32_t i = 0; i < 20U; i += 2U)
        sum += ((uint32_t)ip[i] << 8) | (uint32_t)ip[i + 1U];
    while (sum >> 16)
        sum = (sum & 0xFFFFU) + (sum >> 16);
    uint16_t csum = (uint16_t)(~sum);
    ip[10] = (uint8_t)(csum >> 8);
    ip[11] = (uint8_t)(csum & 0xFFU);

    // Build Ethernet II header directly at frame + 0.
    for (uint32_t i = 0; i < 6U; ++i) {
        frame[i] = dst_mac[i];
        frame[6U + i] = knet_state.Dev->Mac[i];
    }
    frame[12] = (uint8_t)(KNET_ETHERTYPE_IPV4 >> 8);
    frame[13] = (uint8_t)(KNET_ETHERTYPE_IPV4 & 0xFFU);

    uint32_t frame_len = 14U + (uint32_t)total_len;
    if (frame_len < 60U) {
        for (uint32_t i = frame_len; i < 60U; ++i)
            frame[i] = 0U;
        frame_len = 60U;
    }
    return knet_state.Dev->Ops->SendFrame(knet_state.Dev->Context, frame, frame_len);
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
        if (arp.Opcode == 2U && valid_sender && arp_waiting_for_private(arp.SenderIp)) {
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
            if (knet_rate_allow_internal(&knet_state.IcmpReplyTicks, &knet_state.IcmpReplyCount, KNET_ICMP_REPLY_LIMIT)) {
                uint8_t reply[1480];
                uint32_t rlen = knet_icmp_build_echo(
                    reply, sizeof(reply), KNET_ICMP_ECHO_REPLY,
                    icmp.Id, icmp.Seq, l4 + 8U, icmp.PayloadLen
                );
                if (rlen)
                    (void)knet_send_ipv4_mac_internal(eth.Src, knet_state.Ip, ip.SrcIp, KNET_IP_PROTO_ICMP, reply, rlen);
            }
        } else if (icmp.IcmpType == KNET_ICMP_ECHO_REPLY) {
            for (uint32_t i = 0; i < KNET_MAX_WAITERS; ++i) {
                KNET_PING_WAITER *w = &knet_state.PingWaiters[i];
                if (w->Active && !w->Received && ip.SrcIp == w->TargetIp &&
                    icmp.Id == w->Id && icmp.Seq == w->Seq) {
                    w->Received = 1U;
                    break;
                }
            }
        }
        return;
    }

    if (ip.Protocol == KNET_IP_PROTO_UDP) {
        KNET_UDP_INFO udp;
        if (!knet_udp_parse(l4, l4_len, &udp))
            return;
        for (uint32_t i = 0; i < KNET_MAX_WAITERS; ++i) {
            KNET_UDP_WAITER *w = &knet_state.UdpWaiters[i];
            if (!w->Active || w->Received || udp.DstPort != w->DstPort)
                continue;
            if (w->SrcPort && udp.SrcPort != w->SrcPort)
                continue;
            if (w->SrcIp && (ip.SrcIp != w->SrcIp || (knet_state.Configured && ip.DstIp != knet_state.Ip)))
                continue;
            uint32_t copy_len = udp.PayloadLen;
            if (copy_len > KNET_UDP_WAIT_CAP)
                copy_len = KNET_UDP_WAIT_CAP;
            for (uint32_t k = 0; k < copy_len; ++k)
                w->Data[k] = l4[8U + k];
            w->Len = copy_len;
            w->Received = 1U;
            break;
        }
        return;
    }

    if (ip.Protocol == KNET_IP_PROTO_TCP && knet_state.Configured && ip.DstIp == knet_state.Ip)
        knet_tcp_handle_segment_internal(&ip, eth.Src, l4, l4_len);
}

// ====== knet_poll_locked_internal ======

uint32_t knet_poll_locked_internal(void)
{
    knet_tcp_reap_time_wait_internal();
    if (!knet_state.Dev || !knet_state.Dev->Ops || !knet_state.Dev->Ops->PollRx)
        return 0U;
    uint8_t frame[KERNEL_NET_MAX_FRAME_BYTES];
    uint32_t processed = 0U;
    for (uint32_t burst = 0; burst < 32U; ++burst) {
        uint32_t len = 0U;
        int rc = knet_state.Dev->Ops->PollRx(knet_state.Dev->Context, frame, sizeof(frame), &len);
        if (rc != KERNEL_NET_OK || len < KERNEL_NET_ETH_HEADER_BYTES)
            break;
        handle_frame_private(frame, len);
        ++processed;
    }
    return processed;
}

// ====== knet_wait_rx_internal ======

void knet_wait_rx_internal(void)
{
    KERNEL_NET_DEVICE *dev = knet_state.Dev;
    if (dev && dev->Ops && dev->Ops->WaitEvent)
        dev->Ops->WaitEvent(dev->Context, 10U);
    else
        ks_pause();
}

// ====== kernel_net_poll ======

void kernel_net_poll(void)
{
    if (!knet_enter_internal())
        return;
    (void)knet_poll_locked_internal();
    knet_leave_internal();
}

// ====== kernel_net_try_poll ======

void kernel_net_try_poll(void)
{
    if (!knet_try_enter_internal())
        return;
    (void)knet_poll_locked_internal();
    knet_leave_internal();
}

// ====== dhcp_exchange_private ======

static int dhcp_exchange_private(void)
{
    uint32_t xid = (uint32_t)knet_random_u64_internal();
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

    KNET_UDP_WAITER *w = &knet_state.UdpWaiters[0];
    KNET_DHCP_REPLY offer = {0};
    int got_offer = 0;
    for (uint32_t attempt = 0; attempt < 3U && !got_offer; ++attempt) {
        w->Active = 1U;
        w->SrcIp = 0U;
        w->DstPort = KNET_DHCP_CLIENT_PORT;
        w->SrcPort = KNET_DHCP_SERVER_PORT;
        w->Len = 0U;
        w->Received = 0U;

        (void)knet_send_ipv4_mac_internal(KNET_BCAST_MAC, 0U, 0xFFFFFFFFU, KNET_IP_PROTO_UDP, udp_tx, ulen);

        uint32_t start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &start);
        uint32_t limit = knet_ticks_for_ms_internal(1000U);
        for (uint32_t spin = 0; spin < 200000U; ++spin) {
            uint32_t rx = knet_poll_locked_internal();
            if (w->Received) {
                KNET_DHCP_REPLY rep;
                if (knet_dhcp_parse_reply(w->Data, w->Len, &rep) &&
                    rep.Xid == xid && rep.MsgType == KNET_DHCP_OFFER && rep.YourIp != 0U) {
                    offer = rep;
                    got_offer = 1;
                    break;
                }
                w->Received = 0U;
            }
            if (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit)
                break;
            if (!rx)
                knet_wait_rx_internal();
        }
        w->Active = 0U;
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
        w->Active = 1U;
        w->SrcIp = server_ip;
        w->DstPort = KNET_DHCP_CLIENT_PORT;
        w->SrcPort = KNET_DHCP_SERVER_PORT;
        w->Len = 0U;
        w->Received = 0U;

        (void)knet_send_ipv4_mac_internal(KNET_BCAST_MAC, 0U, 0xFFFFFFFFU, KNET_IP_PROTO_UDP, udp_tx, ulen);

        uint32_t start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &start);
        uint32_t limit = knet_ticks_for_ms_internal(1000U);
        for (uint32_t spin = 0; spin < 200000U; ++spin) {
            uint32_t rx = knet_poll_locked_internal();
            if (w->Received) {
                KNET_DHCP_REPLY rep;
                if (knet_dhcp_parse_reply(w->Data, w->Len, &rep) &&
                    rep.Xid == xid && rep.MsgType == KNET_DHCP_ACK && rep.YourIp != 0U) {
                    ack = rep;
                    got_ack = 1;
                    break;
                }
                w->Received = 0U;
            }
            if (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit)
                break;
            if (!rx)
                knet_wait_rx_internal();
        }
        w->Active = 0U;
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

    if (heap) {
        size_t arp_bytes = (size_t)KNET_ARP_INIT_CAP * sizeof(KNET_ARP_ENTRY);
        size_t tcp_bytes = (size_t)KNET_TCP_INIT_CAP * sizeof(KNET_TCP_CONN);
        knet_state.Arp = (KNET_ARP_ENTRY *)kernel_heap_alloc(heap, arp_bytes, 16U);
        if (knet_state.Arp) {
            for (size_t i = 0; i < arp_bytes; ++i)
                ((uint8_t *)knet_state.Arp)[i] = 0U;
            knet_state.ArpCap = KNET_ARP_INIT_CAP;
        }
        knet_state.Tcp = (KNET_TCP_CONN *)kernel_heap_alloc(heap, tcp_bytes, 16U);
        if (knet_state.Tcp) {
            for (size_t i = 0; i < tcp_bytes; ++i)
                ((uint8_t *)knet_state.Tcp)[i] = 0U;
            knet_state.TcpCap = KNET_TCP_INIT_CAP;
        }
    }

    if (dhcp_exchange_private()) {
        (void)(kernel_text("KERNEL_NET_IP: ") && kernel_number(knet_state.Ip) &&
            kernel_text("\nKERNEL_NET_GW: ") && kernel_number(knet_state.Gateway) &&
            kernel_text("\nKERNEL_NET_DNS: ") && kernel_number(knet_state.Dns) &&
            kernel_text("\n") && kernel_log(0, "KERNEL_NET_DHCP_OK"));
    } else {
        (void)kernel_log(2, "KERNEL_NET_DHCP_TIMEOUT");
    }
    knet_state.SynCookieSecret[0] = knet_random_u64_internal();
    knet_state.SynCookieSecret[1] = knet_random_u64_internal();
    if (knet_state.HasClock) {
        (void)kernel_clock_now(&knet_state.Clock, &knet_state.SynCookieEpochTicks);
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
    if (!knet_enter_internal())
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
    knet_leave_internal();
    return 1;
}

// ====== knet_arp_resolve_locked_internal ======

int knet_arp_resolve_locked_internal(uint32_t target_ip, uint8_t mac_out[6], uint32_t timeout_ms, int *lock_held)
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

    int wslot = -1;
    for (uint32_t i = 0; i < KNET_MAX_WAITERS; ++i) {
        if (!knet_state.ArpWaiters[i].Active) {
            wslot = (int)i;
            break;
        }
    }
    if (wslot < 0)
        return KERNEL_NET_ERR_FULL;

    uint8_t arp[28];
    uint32_t alen = knet_arp_build(
        arp, sizeof(arp), 1U,
        knet_state.Dev->Mac, knet_state.Ip,
        KNET_ZERO_MAC, next_hop
    );
    if (!alen)
        return KERNEL_NET_ERR_PARAM;

    knet_state.ArpWaiters[wslot].TargetIp = next_hop;
    knet_state.ArpWaiters[wslot].Active = 1U;

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 1000U);

    for (uint32_t attempt = 0; attempt < 2U; ++attempt) {
        (void)send_eth_private(KNET_BCAST_MAC, KNET_ETHERTYPE_ARP, arp, alen);
        uint32_t step_limit = limit / 2U;
        if (!step_limit)
            step_limit = 1U;
        uint32_t step_start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &step_start);
        for (uint32_t spin = 0; !knet_wait_expired_internal(step_start, step_limit, spin, 100000U); ++spin) {
            uint32_t rx = knet_poll_locked_internal();
            if (arp_lookup_private(next_hop, mac_out)) {
                knet_state.ArpWaiters[wslot].Active = 0U;
                return KERNEL_NET_OK;
            }
            if (!rx) {
                if (!knet_yield_wait_internal()) {
                    if (lock_held)
                        *lock_held = 0;
                    return KERNEL_NET_ERR_IO;
                }
            }
        }
        if (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit) {
            knet_state.ArpWaiters[wslot].Active = 0U;
            return KERNEL_NET_ERR_TIMEOUT;
        }
    }
    knet_state.ArpWaiters[wslot].Active = 0U;
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_arp_resolve ======

int kernel_net_arp_resolve(uint32_t target_ip, uint8_t mac_out[6], uint32_t timeout_ms)
{
    if (!mac_out || !target_ip)
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    int lock_held = 1;
    int rc = knet_arp_resolve_locked_internal(target_ip, mac_out, timeout_ms, &lock_held);
    if (lock_held)
        knet_leave_internal();
    return rc;
}

// ====== kernel_net_send_ipv4 ======

int kernel_net_send_ipv4(uint32_t dst_ip, uint8_t proto, const uint8_t *payload, uint32_t payload_len)
{
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    int lock_held = 1;
    uint8_t dst_mac[6];
    int rc = knet_arp_resolve_locked_internal(dst_ip, dst_mac, 1000U, &lock_held);
    if (rc == KERNEL_NET_OK)
        rc = knet_send_ipv4_mac_internal(dst_mac, knet_state.Ip, dst_ip, proto, payload, payload_len);
    if (lock_held)
        knet_leave_internal();
    return rc;
}

// ====== kernel_net_ping ======

int kernel_net_ping(uint32_t target_ip, uint32_t timeout_ms, uint32_t *rtt_ms_out)
{
    if (!target_ip)
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    int lock_held = 1;

    if (!knet_state.Dev || !knet_state.Configured) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    uint8_t dst_mac[6];
    int rc = knet_arp_resolve_locked_internal(target_ip, dst_mac, 1000U, &lock_held);
    if (rc != KERNEL_NET_OK) {
        if (lock_held)
            knet_leave_internal();
        return rc;
    }

    int wslot = -1;
    for (uint32_t i = 0; i < KNET_MAX_WAITERS; ++i) {
        if (!knet_state.PingWaiters[i].Active) {
            wslot = (int)i;
            break;
        }
    }
    if (wslot < 0) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }

    uint16_t id = (uint16_t)knet_random_u64_internal();
    if (!id)
        id = 1U;
    uint16_t seq = ++knet_state.NextPingSeq;
    uint8_t payload[16] = {'V','o','i','d','O','S','-','I','C','M','P','-','P','I','N','G'};
    uint8_t icmp[64];
    uint32_t ilen = knet_icmp_build_echo(icmp, sizeof(icmp), KNET_ICMP_ECHO_REQUEST, id, seq, payload, sizeof(payload));
    if (!ilen) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    knet_state.PingWaiters[wslot].TargetIp = target_ip;
    knet_state.PingWaiters[wslot].Id = id;
    knet_state.PingWaiters[wslot].Seq = seq;
    knet_state.PingWaiters[wslot].Received = 0U;
    knet_state.PingWaiters[wslot].Active = 1U;

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);

    rc = knet_send_ipv4_mac_internal(dst_mac, knet_state.Ip, target_ip, KNET_IP_PROTO_ICMP, icmp, ilen);
    if (rc != KERNEL_NET_OK) {
        knet_state.PingWaiters[wslot].Active = 0U;
        knet_leave_internal();
        return rc;
    }

    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 2000U);
    rc = KERNEL_NET_ERR_TIMEOUT;
    for (uint32_t spin = 0; !knet_wait_expired_internal(start, limit, spin, 400000U); ++spin) {
        uint32_t rx = knet_poll_locked_internal();
        if (knet_state.PingWaiters[wslot].Received) {
            if (rtt_ms_out)
                *rtt_ms_out = elapsed_ms_private(start);
            rc = KERNEL_NET_OK;
            break;
        }
        if (!rx) {
            if (!knet_yield_wait_internal())
                return KERNEL_NET_ERR_IO;
        }
    }
    knet_state.PingWaiters[wslot].Active = 0U;
    knet_leave_internal();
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
    uint32_t timeout_ms,
    int *lock_held
)
{
    if (!knet_state.Dev || !knet_state.Configured || !dst_ip || !req || !resp_out || !resp_len_out)
        return KERNEL_NET_ERR_PARAM;

    uint8_t dst_mac[6];
    int rc = knet_arp_resolve_locked_internal(dst_ip, dst_mac, 1000U, lock_held);
    if (rc != KERNEL_NET_OK)
        return rc;

    int wslot = -1;
    for (uint32_t i = 0; i < KNET_MAX_WAITERS; ++i) {
        if (!knet_state.UdpWaiters[i].Active) {
            wslot = (int)i;
            break;
        }
    }
    if (wslot < 0)
        return KERNEL_NET_ERR_FULL;

    uint8_t udp[1480];
    uint32_t ulen = knet_udp_build(udp, sizeof(udp), knet_state.Ip, dst_ip, src_port, dst_port, req, req_len);
    if (!ulen)
        return KERNEL_NET_ERR_PARAM;

    KNET_UDP_WAITER *w = &knet_state.UdpWaiters[wslot];
    w->SrcIp = dst_ip;
    w->DstPort = src_port;
    w->SrcPort = dst_port;
    w->Len = 0U;
    w->Received = 0U;
    w->Active = 1U;

    rc = knet_send_ipv4_mac_internal(dst_mac, knet_state.Ip, dst_ip, KNET_IP_PROTO_UDP, udp, ulen);
    if (rc != KERNEL_NET_OK) {
        w->Active = 0U;
        return rc;
    }

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 2000U);

    for (uint32_t spin = 0; !knet_wait_expired_internal(start, limit, spin, 400000U); ++spin) {
        uint32_t rx = knet_poll_locked_internal();
        if (w->Received) {
            uint32_t copy_len = w->Len;
            if (copy_len > resp_cap)
                copy_len = resp_cap;
            for (uint32_t i = 0; i < copy_len; ++i)
                resp_out[i] = w->Data[i];
            *resp_len_out = copy_len;
            w->Active = 0U;
            return KERNEL_NET_OK;
        }
        if (!rx) {
            if (!knet_yield_wait_internal()) {
                if (lock_held)
                    *lock_held = 0;
                return KERNEL_NET_ERR_IO;
            }
        }
    }
    w->Active = 0U;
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
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    int lock_held = 1;
    int rc = udp_exchange_locked_private(
        dst_ip, src_port, dst_port, req, req_len,
        resp_out, resp_cap, resp_len_out, timeout_ms, &lock_held
    );
    if (lock_held)
        knet_leave_internal();
    return rc;
}

// ====== knet_ephemeral_port_internal ======

uint16_t knet_ephemeral_port_internal(void)
{
    for (uint32_t attempt = 0; attempt < 64U; ++attempt) {
        uint16_t p = (uint16_t)(49152U + (uint16_t)(knet_random_u64_internal() % 16384U));
        int in_use = 0;
        for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
            if (knet_state.Tcp[i].State != KNET_TCP_CLOSED && knet_state.Tcp[i].LocalPort == p) {
                in_use = 1;
                break;
            }
        }
        for (uint32_t i = 0; i < KNET_MAX_WAITERS && !in_use; ++i) {
            if (knet_state.UdpWaiters[i].Active && knet_state.UdpWaiters[i].DstPort == p)
                in_use = 1;
        }
        if (!in_use)
            return p;
    }
    return (uint16_t)(49152U + (uint16_t)(knet_random_u64_internal() % 16384U));
}

// ====== kernel_net_dns_resolve ======

int kernel_net_dns_resolve(const char *hostname, uint32_t host_len, uint32_t *ip_out, uint32_t timeout_ms)
{
    if (!hostname || !host_len || !ip_out)
        return KERNEL_NET_ERR_PARAM;

    if (knet_parse_ipv4((const uint8_t *)hostname, host_len, ip_out))
        return KERNEL_NET_OK;

    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;

    if (!knet_state.Dev || !knet_state.Configured || !knet_state.Dns) {
        knet_leave_internal();
        return KERNEL_NET_ERR_IO;
    }

    uint16_t tx_id = (uint16_t)knet_random_u64_internal();
    if (!tx_id)
        tx_id = 1U;
    uint8_t query[320];
    uint32_t qlen = knet_dns_build_query(query, sizeof(query), tx_id, (const uint8_t *)hostname, host_len);
    if (!qlen) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    uint8_t resp[512];
    uint32_t rlen = 0U;
    uint16_t sport = knet_ephemeral_port_internal();
    int lock_held = 1;
    int rc = udp_exchange_locked_private(
        knet_state.Dns, sport, 53U,
        query, qlen, resp, sizeof(resp), &rlen,
        timeout_ms ? timeout_ms : 2500U, &lock_held
    );
    if (lock_held)
        knet_leave_internal();
    if (rc != KERNEL_NET_OK)
        return rc;

    if (!knet_dns_parse_response(resp, rlen, tx_id, ip_out))
        return KERNEL_NET_ERR_IO;
    return KERNEL_NET_OK;
}
