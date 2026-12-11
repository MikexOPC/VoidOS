#include "internal.h"

// ====== tcp_grow_table_locked_private ======

static int tcp_grow_table_locked_private(void)
{
    KERNEL_HEAP *heap = knet_state.Heap;
    if (!heap || knet_state.TcpCap >= KNET_TCP_MAX_CAP)
        return 0;
    uint32_t new_cap = knet_state.TcpCap ? (knet_state.TcpCap * 2U) : KNET_TCP_INIT_CAP;
    if (new_cap > KNET_TCP_MAX_CAP)
        new_cap = KNET_TCP_MAX_CAP;
    size_t new_bytes = (size_t)new_cap * sizeof(KNET_TCP_CONN);
    KNET_TCP_CONN *table = (KNET_TCP_CONN *)kernel_heap_alloc(heap, new_bytes, 16U);
    if (!table)
        return 0;
    for (size_t i = 0; i < new_bytes; ++i)
        ((uint8_t *)table)[i] = 0U;
    if (knet_state.Tcp && knet_state.TcpCap) {
        size_t old_bytes = (size_t)knet_state.TcpCap * sizeof(KNET_TCP_CONN);
        for (size_t i = 0; i < old_bytes; ++i)
            ((uint8_t *)table)[i] = ((const uint8_t *)knet_state.Tcp)[i];
        (void)kernel_heap_free(heap, knet_state.Tcp);
    }
    knet_state.Tcp = table;
    knet_state.TcpCap = new_cap;
    return 1;
}

// ====== tcp_count_owned_locked_private ======

static uint32_t tcp_count_owned_locked_private(uint64_t owner_pid)
{
    uint32_t count = 0U;
    if (!knet_state.Tcp || !owner_pid)
        return 0U;
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State != KNET_TCP_CLOSED && c->State != KNET_TCP_TIME_WAIT && c->OwnerPid == owner_pid)
            ++count;
    }
    return count;
}

// ====== tcp_lookup_slot_locked_private ======

static KNET_TCP_CONN *tcp_lookup_slot_locked_private(uint32_t slot, uint64_t owner_pid, uint32_t gen)
{
    if (!knet_state.Tcp || slot >= knet_state.TcpCap)
        return NULL;
    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid || c->Gen != gen)
        return NULL;
    return c;
}

// ====== tcp_free_slot_buffers_private ======

static void tcp_free_slot_buffers_private(KNET_TCP_CONN *c)
{
    KERNEL_HEAP *heap = knet_state.Heap;
    if (heap && c->RxBuf)
        (void)kernel_heap_free(heap, c->RxBuf);
    if (heap && c->RxOooBuf)
        (void)kernel_heap_free(heap, c->RxOooBuf);
    c->RxBuf = NULL;
    c->RxOooBuf = NULL;
    c->RxHead = 0U;
    c->RxTail = 0U;
    c->RxCount = 0U;
    c->RxOooCount = 0U;
    c->FinPending = 0U;
}

// ====== tcp_rotl64_private ======

static uint64_t tcp_rotl64_private(uint64_t x, uint32_t b)
{
    return (x << b) | (x >> (64U - b));
}

// ====== tcp_siphash24_private ======

// Aumasson & Bernstein (2012) SipHash-2-4 over three 64-bit input words for RFC 4987 SYN cookies.
static uint64_t tcp_siphash24_private(uint64_t k0, uint64_t k1, uint64_t m0, uint64_t m1, uint64_t m2)
{
    uint64_t v0 = k0 ^ 0x736f6d6570736575ULL;
    uint64_t v1 = k1 ^ 0x646f72616e646f6dULL;
    uint64_t v2 = k0 ^ 0x6c7967656e657261ULL;
    uint64_t v3 = k1 ^ 0x7465646279746573ULL;
    uint64_t msg[3] = { m0, m1, m2 };
    for (uint32_t i = 0U; i < 3U; ++i) {
        v3 ^= msg[i];
        for (uint32_t r = 0U; r < 2U; ++r) {
            v0 += v1; v1 = tcp_rotl64_private(v1, 13U); v1 ^= v0; v0 = tcp_rotl64_private(v0, 32U);
            v2 += v3; v3 = tcp_rotl64_private(v3, 16U); v3 ^= v2;
            v0 += v3; v3 = tcp_rotl64_private(v3, 21U); v3 ^= v0;
            v2 += v1; v1 = tcp_rotl64_private(v1, 17U); v1 ^= v2; v2 = tcp_rotl64_private(v2, 32U);
        }
        v0 ^= msg[i];
    }
    v2 ^= 0xffULL;
    for (uint32_t r = 0U; r < 4U; ++r) {
        v0 += v1; v1 = tcp_rotl64_private(v1, 13U); v1 ^= v0; v0 = tcp_rotl64_private(v0, 32U);
        v2 += v3; v3 = tcp_rotl64_private(v3, 16U); v3 ^= v2;
        v0 += v3; v3 = tcp_rotl64_private(v3, 21U); v3 ^= v0;
        v2 += v1; v1 = tcp_rotl64_private(v1, 17U); v1 ^= v2; v2 = tcp_rotl64_private(v2, 32U);
    }
    return v0 ^ v1 ^ v2 ^ v3;
}

// ====== tcp_syn_cookie_epoch_private ======

static uint32_t tcp_syn_cookie_epoch_private(void)
{
    if (knet_state.HasClock) {
        uint32_t period = knet_ticks_for_ms_internal(KNET_SYN_COOKIE_EPOCH_MS);
        uint32_t now = 0U;
        if (period > 0U
            && kernel_clock_now(&knet_state.Clock, &now)
            && kernel_clock_elapsed(&knet_state.Clock, knet_state.SynCookieEpochTicks) >= period
        ) {
            knet_state.SynCookieEpoch = (knet_state.SynCookieEpoch + 1U) & 31U;
            knet_state.SynCookieEpochTicks = now;
        }
    }
    return knet_state.SynCookieEpoch & 31U;
}

// ====== tcp_syn_cookie_compute_private ======

// RFC 4987 §3.6: 5-bit 64s epoch (bits 31:27), 3-bit MSS index (bits 26:24), 24-bit SipHash-2-4 tag (bits 23:0).
static uint32_t tcp_syn_cookie_compute_private(
    uint32_t src_ip,
    uint32_t dst_ip,
    uint16_t src_port,
    uint16_t dst_port,
    uint32_t client_isn,
    uint32_t epoch
)
{
    if (knet_state.SynCookieSecret[0] == 0ULL
        && knet_state.SynCookieSecret[1] == 0ULL
    ) {
        knet_state.SynCookieSecret[0] = knet_random_u64_internal();
        knet_state.SynCookieSecret[1] = knet_random_u64_internal();
    }
    uint64_t m0 = ((uint64_t)src_ip << 32) | (uint64_t)dst_ip;
    uint64_t m1 = ((uint64_t)src_port << 48) | ((uint64_t)dst_port << 32) | (uint64_t)client_isn;
    uint64_t m2 = (uint64_t)(epoch & 31U);
    uint64_t tag = tcp_siphash24_private(
        knet_state.SynCookieSecret[0], knet_state.SynCookieSecret[1], m0, m1, m2);
    uint32_t cookie = ((epoch & 31U) << 27) | (7U << 24) | ((uint32_t)tag & 0x00FFFFFFU);
    return cookie ? cookie : 1U;
}

// ====== tcp_syn_cookie_verify_private ======

static int tcp_syn_cookie_verify_private(
    uint32_t src_ip,
    uint32_t dst_ip,
    uint16_t src_port,
    uint16_t dst_port,
    uint32_t client_isn,
    uint32_t cookie
)
{
    uint32_t now_epoch = tcp_syn_cookie_epoch_private();
    uint32_t prev_epoch = (now_epoch + 31U) & 31U;
    uint32_t c_now = tcp_syn_cookie_compute_private(src_ip, dst_ip, src_port, dst_port, client_isn, now_epoch);
    uint32_t c_prev = tcp_syn_cookie_compute_private(src_ip, dst_ip, src_port, dst_port, client_isn, prev_epoch);
    uint32_t diff_now = cookie ^ c_now;
    uint32_t diff_prev = cookie ^ c_prev;
    return (diff_now == 0U || diff_prev == 0U) ? 1 : 0;
}

// ====== knet_tcp_reap_time_wait_internal ======

// RFC 9293 §3.10.7.4: expire TIME_WAIT slots after bounded 2*MSL window.
void knet_tcp_reap_time_wait_internal(void)
{
    if (!knet_state.Tcp || !knet_state.TcpCap)
        return;
    uint32_t limit = knet_ticks_for_ms_internal(KNET_TCP_TIME_WAIT_MS);
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State != KNET_TCP_TIME_WAIT && c->State != KNET_TCP_SYN_RCVD)
            continue;
        int expired = 0;
        if (knet_state.HasClock) {
            if (kernel_clock_elapsed(&knet_state.Clock, c->TimeWaitStart) >= limit)
                expired = 1;
        } else {
            ++c->TimeWaitSpins;
            if (c->TimeWaitSpins >= KNET_TCP_TIME_WAIT_POLLS)
                expired = 1;
        }
        if (expired) {
            tcp_free_slot_buffers_private(c);
            c->OwnerPid = 0ULL;
            c->PendingAccept = 0U;
            c->State = KNET_TCP_CLOSED;
        }
    }
}

// ====== tcp_alloc_slot_locked_private ======

static int tcp_alloc_slot_locked_private(void)
{
    knet_tcp_reap_time_wait_internal();
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        if (knet_state.Tcp[i].State == KNET_TCP_CLOSED)
            return (int)i;
    }
    uint32_t prev_cap = knet_state.TcpCap;
    if (tcp_grow_table_locked_private())
        return (int)prev_cap;

    // Table at ceiling: recycle the oldest TIME_WAIT slot under pressure.
    int best = -1;
    uint32_t best_age = 0U;
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State != KNET_TCP_TIME_WAIT)
            continue;
        uint32_t age = knet_state.HasClock
            ? kernel_clock_elapsed(&knet_state.Clock, c->TimeWaitStart)
            : c->TimeWaitSpins;
        if (best < 0 || age >= best_age) {
            best = (int)i;
            best_age = age;
        }
    }
    if (best >= 0) {
        knet_state.Tcp[best].OwnerPid = 0ULL;
        knet_state.Tcp[best].PendingAccept = 0U;
        knet_state.Tcp[best].State = KNET_TCP_CLOSED;
    }
    return best;
}

// ====== tcp_close_slot_locked_private ======

static void tcp_close_slot_locked_private(uint32_t slot, uint64_t owner_pid, uint32_t gen, int drain_poll, int *lock_held)
{
    KNET_TCP_CONN *c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
    if (!c)
        return;

    if (c->State == KNET_TCP_LISTEN) {
        for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
            KNET_TCP_CONN *ch = &knet_state.Tcp[i];
            if (ch->State != KNET_TCP_CLOSED && ch->PendingAccept &&
                ch->ListenSlot == slot && ch->ListenGen == gen) {
                if (ch->RemoteIp != 0U) {
                    (void)knet_send_tcp_segment_internal(
                        ch->RemoteMac, knet_state.Ip, ch->RemoteIp,
                        ch->LocalPort, ch->RemotePort, ch->SndNxt, ch->RcvNxt,
                        KNET_TCP_RST | KNET_TCP_ACK, 0U, NULL, 0U
                    );
                }
                tcp_free_slot_buffers_private(ch);
                ch->PendingAccept = 0U;
                ch->OwnerPid = 0ULL;
                ch->State = KNET_TCP_CLOSED;
            }
        }
        c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
        if (!c)
            return;
        tcp_free_slot_buffers_private(c);
        c->PendingAccept = 0U;
        c->OwnerPid = 0ULL;
        c->State = KNET_TCP_CLOSED;
        return;
    }

    int enter_time_wait = 0;
    if (c->State == KNET_TCP_ESTABLISHED && c->RxCount > 0U) {
        // RFC 2525 §2.17: closing with unread RX data sends RST so the peer does not assume delivery.
        (void)knet_send_tcp_segment_internal(
            c->RemoteMac, knet_state.Ip, c->RemoteIp,
            c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
            KNET_TCP_RST | KNET_TCP_ACK, 0U, NULL, 0U
        );
    } else if (c->State == KNET_TCP_ESTABLISHED || c->State == KNET_TCP_PEER_CLOSED) {
        enter_time_wait = 1;
        uint32_t fin_seq = c->SndNxt;
        c->SndNxt += 1U;
        uint16_t fin_wnd = (uint16_t)(KNET_TCP_RX_CAP - c->RxCount);
        (void)knet_send_tcp_segment_internal(
            c->RemoteMac, knet_state.Ip, c->RemoteIp,
            c->LocalPort, c->RemotePort, fin_seq, c->RcvNxt,
            KNET_TCP_FIN | KNET_TCP_ACK, fin_wnd, NULL, 0U
        );
        if (drain_poll) {
            uint32_t start = 0U;
            if (knet_state.HasClock)
                (void)kernel_clock_now(&knet_state.Clock, &start);
            uint32_t limit = knet_ticks_for_ms_internal(50U);
            uint32_t half = limit / 2U;
            int retransmitted = 0;
            for (uint32_t spin = 0; !knet_wait_expired_internal(start, limit, spin, 16U); ++spin) {
                uint32_t rx = knet_poll_locked_internal();
                c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
                if (!c || (c->State == KNET_TCP_PEER_CLOSED && (int32_t)(c->SndUna - c->SndNxt) >= 0))
                    break;
                if (!retransmitted &&
                    ((knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= half) ||
                     (!knet_state.HasClock && spin == 8U))) {
                    (void)knet_send_tcp_segment_internal(
                        c->RemoteMac, knet_state.Ip, c->RemoteIp,
                        c->LocalPort, c->RemotePort, fin_seq, c->RcvNxt,
                        KNET_TCP_FIN | KNET_TCP_ACK, fin_wnd, NULL, 0U
                    );
                    retransmitted = 1;
                }
                if (!rx) {
                    if (!knet_yield_wait_internal()) {
                        if (lock_held)
                            *lock_held = 0;
                        return;
                    }
                    c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
                    if (!c)
                        return;
                }
            }
        }
    }

    c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
    if (!c)
        return;
    tcp_free_slot_buffers_private(c);
    c->PendingAccept = 0U;
    c->OwnerPid = 0ULL;
    if (enter_time_wait) {
        c->State = KNET_TCP_TIME_WAIT;
        c->TimeWaitSpins = 0U;
        c->TimeWaitStart = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &c->TimeWaitStart);
    } else {
        c->State = KNET_TCP_CLOSED;
    }
}

// ====== tcp_ooo_clear_range_private ======

static void tcp_ooo_clear_range_private(KNET_TCP_CONN *c, uint32_t start_seq, uint32_t len)
{
    if (!c->RxOooBuf || !c->RxOooCount || !len)
        return;
    uint8_t *bitmap = c->RxOooBuf + KNET_TCP_RX_CAP;
    for (uint32_t k = 0U; k < len && c->RxOooCount > 0U; ++k) {
        uint32_t idx = (start_seq + k) & KNET_TCP_RX_MASK;
        uint8_t mask = (uint8_t)(1U << (idx & 7U));
        if ((bitmap[idx >> 3] & mask) != 0U) {
            bitmap[idx >> 3] &= (uint8_t)(~mask);
            --c->RxOooCount;
        }
    }
}

// ====== tcp_ooo_drain_private ======

static void tcp_ooo_drain_private(KNET_TCP_CONN *c)
{
    if (!c->RxBuf || !c->RxOooBuf || !c->RxOooCount)
        return;
    uint8_t *bitmap = c->RxOooBuf + KNET_TCP_RX_CAP;
    while (c->RxOooCount > 0U && c->RxCount < KNET_TCP_RX_CAP) {
        uint32_t idx = c->RcvNxt & KNET_TCP_RX_MASK;
        uint8_t mask = (uint8_t)(1U << (idx & 7U));
        if ((bitmap[idx >> 3] & mask) == 0U)
            break;
        c->RxBuf[c->RxTail] = c->RxOooBuf[idx];
        c->RxTail = (c->RxTail + 1U) & KNET_TCP_RX_MASK;
        ++c->RxCount;
        ++c->RcvNxt;
        bitmap[idx >> 3] &= (uint8_t)(~mask);
        --c->RxOooCount;
    }
}

// ====== tcp_ooo_store_private ======

static void tcp_ooo_store_private(KNET_TCP_CONN *c, uint32_t seq, const uint8_t *pay, uint32_t len)
{
    if (!len || !knet_state.Heap)
        return;
    if (!c->RxOooBuf) {
        size_t bytes = KNET_TCP_RX_CAP + KNET_TCP_OOO_BITMAP;
        uint8_t *buf = (uint8_t *)kernel_heap_alloc(knet_state.Heap, bytes, 16U);
        if (!buf)
            return;
        for (size_t i = 0; i < bytes; ++i)
            buf[i] = 0U;
        c->RxOooBuf = buf;
        c->RxOooCount = 0U;
    }
    uint8_t *bitmap = c->RxOooBuf + KNET_TCP_RX_CAP;
    for (uint32_t k = 0U; k < len; ++k) {
        uint32_t idx = (seq + k) & KNET_TCP_RX_MASK;
        uint8_t mask = (uint8_t)(1U << (idx & 7U));
        c->RxOooBuf[idx] = pay[k];
        if ((bitmap[idx >> 3] & mask) == 0U) {
            bitmap[idx >> 3] |= mask;
            ++c->RxOooCount;
        }
    }
}

// ====== tcp_rtt_update_private ======

// RFC 6298 §2: smoothed RTT, RTT variance and clamped RTO calculation.
static void tcp_rtt_update_private(KNET_TCP_CONN *c, uint32_t sample_ms)
{
    if (sample_ms == 0U)
        sample_ms = 1U;
    if (c->SrttMs == 0U) {
        c->SrttMs = sample_ms;
        c->RttvarMs = sample_ms / 2U;
        if (c->RttvarMs == 0U)
            c->RttvarMs = 1U;
    } else {
        uint32_t delta = sample_ms > c->SrttMs ? (sample_ms - c->SrttMs) : (c->SrttMs - sample_ms);
        c->RttvarMs = (3U * c->RttvarMs + delta) / 4U;
        c->SrttMs = (7U * c->SrttMs + sample_ms) / 8U;
    }
    uint32_t k_var = 4U * c->RttvarMs;
    if (k_var < 50U)
        k_var = 50U;
    uint32_t rto = c->SrttMs + k_var;
    if (rto < KNET_TCP_RTO_MIN_MS)
        rto = KNET_TCP_RTO_MIN_MS;
    if (rto > KNET_TCP_RTO_MAX_MS)
        rto = KNET_TCP_RTO_MAX_MS;
    c->RtoMs = rto;
}

// ====== knet_tcp_handle_segment_internal ======

void knet_tcp_handle_segment_internal(
    const KNET_IPV4_INFO *ip,
    const uint8_t src_mac[6],
    const uint8_t *l4,
    uint32_t l4_len
)
{
    if (!knet_state.Tcp || !knet_state.TcpCap)
        return;
    KNET_TCP_INFO tcp;
    if (!knet_tcp_parse(ip->SrcIp, ip->DstIp, l4, l4_len, &tcp))
        return;
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State == KNET_TCP_CLOSED || c->State == KNET_TCP_LISTEN ||
            c->RemoteIp != ip->SrcIp || c->RemotePort != tcp.SrcPort || c->LocalPort != tcp.DstPort)
            continue;

        if (c->State == KNET_TCP_TIME_WAIT) {
            if ((tcp.Flags & (KNET_TCP_SYN | KNET_TCP_ACK | KNET_TCP_RST)) == KNET_TCP_SYN) {
                // RFC 9293 §3.10.7.4: recycle TIME_WAIT on fresh SYN for a listening socket.
                c->OwnerPid = 0ULL;
                c->PendingAccept = 0U;
                c->State = KNET_TCP_CLOSED;
                break;
            }
            if ((tcp.Flags & KNET_TCP_FIN) != 0U) {
                (void)knet_send_tcp_segment_internal(
                    c->RemoteMac, knet_state.Ip, c->RemoteIp,
                    c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                    KNET_TCP_ACK, 0U, NULL, 0U
                );
                c->TimeWaitSpins = 0U;
                if (knet_state.HasClock)
                    (void)kernel_clock_now(&knet_state.Clock, &c->TimeWaitStart);
            }
            return;
        }

        if (c->State == KNET_TCP_SYN_RCVD) {
            if ((tcp.Flags & KNET_TCP_RST) != 0U) {
                if (tcp.Seq == c->RcvNxt) {
                    tcp_free_slot_buffers_private(c);
                    c->PendingAccept = 0U;
                    c->OwnerPid = 0ULL;
                    c->State = KNET_TCP_CLOSED;
                }
                return;
            }
            if ((tcp.Flags & (KNET_TCP_SYN | KNET_TCP_ACK)) == KNET_TCP_SYN &&
                tcp.Seq + 1U == c->RcvNxt) {
                (void)knet_send_tcp_segment_internal(
                    c->RemoteMac, knet_state.Ip, c->RemoteIp,
                    c->LocalPort, c->RemotePort, c->SndUna, c->RcvNxt,
                    KNET_TCP_SYN | KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
                );
                return;
            }
            if ((tcp.Flags & KNET_TCP_ACK) != 0U && tcp.Ack == c->SndNxt) {
                if (!c->RxBuf) {
                    if (!knet_state.Heap)
                        return;
                    c->RxBuf = (uint8_t *)kernel_heap_alloc(knet_state.Heap, KNET_TCP_RX_CAP, 16U);
                    if (!c->RxBuf) {
                        c->PendingAccept = 0U;
                        c->OwnerPid = 0ULL;
                        c->State = KNET_TCP_CLOSED;
                        return;
                    }
                }
                c->SndUna = tcp.Ack;
                c->PeerWindow = tcp.Window ? tcp.Window : KNET_TCP_MSS;
                c->State = KNET_TCP_ESTABLISHED;
            } else {
                return;
            }
        }

        if ((tcp.Flags & KNET_TCP_RST) != 0U) {
            if (c->State == KNET_TCP_SYN_SENT) {
                if ((tcp.Flags & KNET_TCP_ACK) != 0U && tcp.Ack == c->SndNxt)
                    c->State = KNET_TCP_PEER_CLOSED;
            } else if (tcp.Seq == c->RcvNxt) {
                c->State = KNET_TCP_PEER_CLOSED;
            } else {
                // RFC 5961 §3.2 / §10: in-window non-exact RST triggers a rate-limited Challenge ACK.
                uint32_t rcv_wnd = KNET_TCP_RX_CAP - c->RxCount;
                if (rcv_wnd > 0U
                    && (uint32_t)(tcp.Seq - c->RcvNxt) < rcv_wnd
                    && knet_rate_allow_internal(&knet_state.ChallengeAckTicks, &knet_state.ChallengeAckCount, KNET_CHALLENGE_ACK_LIMIT)
                ) {
                    (void)knet_send_tcp_segment_internal(
                        c->RemoteMac, knet_state.Ip, c->RemoteIp,
                        c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                        KNET_TCP_ACK, (uint16_t)rcv_wnd, NULL, 0U
                    );
                }
            }
            return;
        }
        if (c->State == KNET_TCP_SYN_SENT) {
            if ((tcp.Flags & (KNET_TCP_SYN | KNET_TCP_ACK)) == (KNET_TCP_SYN | KNET_TCP_ACK) &&
                tcp.Ack == c->SndNxt) {
                c->SndUna = tcp.Ack;
                c->RcvNxt = tcp.Seq + 1U;
                c->PeerWindow = tcp.Window ? tcp.Window : KNET_TCP_MSS;
                c->State = KNET_TCP_ESTABLISHED;
                (void)knet_send_tcp_segment_internal(
                    c->RemoteMac, knet_state.Ip, c->RemoteIp,
                    c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                    KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
                );
            }
            return;
        }

        if ((tcp.Flags & KNET_TCP_ACK) != 0U) {
            if ((int32_t)(tcp.Ack - c->SndUna) > 0 && (int32_t)(c->SndNxt - tcp.Ack) >= 0) {
                c->SndUna = tcp.Ack;
                c->DupAckCount = 0U;
            } else if (tcp.Ack == c->SndUna &&
                (int32_t)(c->SndNxt - c->SndUna) > 0 &&
                tcp.PayloadLen == 0U &&
                (tcp.Flags & KNET_TCP_FIN) == 0U &&
                tcp.Window == c->PeerWindow) {
                ++c->DupAckCount;
            }
            c->PeerWindow = tcp.Window;
        }

        int need_ack = 0;
        if (tcp.PayloadLen > 0U && c->RxBuf) {
            const uint8_t *pay = l4 + tcp.HeaderLen;
            uint32_t plen = tcp.PayloadLen;
            uint32_t seg_seq = tcp.Seq;
            int32_t rel = (int32_t)(seg_seq - c->RcvNxt);

            if (rel < 0) {
                uint32_t trim = (uint32_t)(-rel);
                if (trim >= plen) {
                    plen = 0U;
                    need_ack = 1;
                } else {
                    pay += trim;
                    plen -= trim;
                    seg_seq += trim;
                    rel = 0;
                }
            }

            if (plen > 0U) {
                uint32_t space = KNET_TCP_RX_CAP - c->RxCount;
                if (rel == 0) {
                    uint32_t take = plen < space ? plen : space;
                    tcp_ooo_clear_range_private(c, seg_seq, take);
                    for (uint32_t k = 0; k < take; ++k) {
                        c->RxBuf[c->RxTail] = pay[k];
                        c->RxTail = (c->RxTail + 1U) & KNET_TCP_RX_MASK;
                    }
                    c->RxCount += take;
                    c->RcvNxt += take;
                    tcp_ooo_drain_private(c);
                    // Always ACK (including zero-window advertisement when space == 0).
                    need_ack = 1;
                } else {
                    // RFC 9293 §3.10.7.4: buffer in-window out-of-order segment and send immediate dup-ACK.
                    uint32_t urel = (uint32_t)rel;
                    if (urel < space) {
                        uint32_t max_store = space - urel;
                        uint32_t take = plen < max_store ? plen : max_store;
                        tcp_ooo_store_private(c, seg_seq, pay, take);
                    }
                    need_ack = 1;
                }
            }
        }
        if ((tcp.Flags & KNET_TCP_FIN) != 0U) {
            uint32_t fin_seq = tcp.Seq + tcp.PayloadLen;
            if (fin_seq == c->RcvNxt) {
                c->RcvNxt += 1U;
                c->State = KNET_TCP_PEER_CLOSED;
                c->FinPending = 0U;
                need_ack = 1;
            } else if ((int32_t)(fin_seq - c->RcvNxt) > 0 &&
                (uint32_t)(fin_seq - c->RcvNxt) <= KNET_TCP_RX_CAP) {
                c->FinPending = 1U;
                c->FinSeq = fin_seq;
                need_ack = 1;
            }
        }
        if (c->FinPending && c->RcvNxt == c->FinSeq && c->State == KNET_TCP_ESTABLISHED) {
            c->RcvNxt += 1U;
            c->State = KNET_TCP_PEER_CLOSED;
            c->FinPending = 0U;
            need_ack = 1;
        }
        if (need_ack) {
            (void)knet_send_tcp_segment_internal(
                c->RemoteMac, knet_state.Ip, c->RemoteIp,
                c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
            );
        }
        return;
    }

    // RFC 9293 §3.10.7.2 & RFC 4987 §3.6: passive open or stateless SYN-cookie ACK on LISTEN socket.
    if (!src_mac) {
        return;
    }
    int is_syn = ((tcp.Flags & (KNET_TCP_SYN | KNET_TCP_ACK | KNET_TCP_RST)) == KNET_TCP_SYN);
    int is_ack = ((tcp.Flags & (KNET_TCP_SYN | KNET_TCP_ACK | KNET_TCP_RST)) == KNET_TCP_ACK);
    if (!is_syn
        && !is_ack
    ) {
        return;
    }
    int listen_idx = -1;
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *l = &knet_state.Tcp[i];
        if (l->State == KNET_TCP_LISTEN && l->LocalPort == tcp.DstPort) {
            listen_idx = (int)i;
            break;
        }
    }
    if (listen_idx < 0 || !knet_state.Heap)
        return;

    knet_tcp_reap_time_wait_internal();
    uint32_t listen_slot = (uint32_t)listen_idx;
    uint32_t listen_gen = knet_state.Tcp[listen_slot].Gen;
    uint64_t owner_pid = knet_state.Tcp[listen_slot].OwnerPid;

    if (is_ack) {
        if (!tcp_syn_cookie_verify_private(
                ip->SrcIp, knet_state.Ip, tcp.SrcPort, tcp.DstPort, tcp.Seq - 1U, tcp.Ack - 1U)
        ) {
            return;
        }
        int child_idx = tcp_alloc_slot_locked_private();
        if (child_idx < 0) {
            return;
        }
        uint8_t *rx_buf = (uint8_t *)kernel_heap_alloc(knet_state.Heap, KNET_TCP_RX_CAP, 16U);
        if (!rx_buf) {
            return;
        }
        uint32_t gen = ++knet_state.NextTcpGen;
        if (!gen) {
            gen = ++knet_state.NextTcpGen;
        }
        KNET_TCP_CONN *ch = &knet_state.Tcp[child_idx];
        for (uint32_t i = 0; i < sizeof(*ch); ++i) {
            ((uint8_t *)ch)[i] = 0U;
        }
        ch->OwnerPid = owner_pid;
        ch->Gen = gen;
        ch->State = KNET_TCP_ESTABLISHED;
        ch->RemoteIp = ip->SrcIp;
        for (uint32_t i = 0; i < 6U; ++i) {
            ch->RemoteMac[i] = src_mac[i];
        }
        ch->LocalPort = tcp.DstPort;
        ch->RemotePort = tcp.SrcPort;
        ch->PeerWindow = tcp.Window ? tcp.Window : KNET_TCP_MSS;
        ch->SndUna = tcp.Ack;
        ch->SndNxt = tcp.Ack;
        ch->RcvNxt = tcp.Seq;
        ch->RxBuf = rx_buf;
        ch->RtoMs = KNET_TCP_RTO_INIT_MS;
        ch->PendingAccept = 1U;
        ch->ListenSlot = listen_slot;
        ch->ListenGen = listen_gen;
        return;
    }

    uint32_t pending = 0U;
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *ch = &knet_state.Tcp[i];
        if (ch->State != KNET_TCP_CLOSED && ch->PendingAccept &&
            ch->ListenSlot == listen_slot && ch->ListenGen == listen_gen) {
            ++pending;
        }
    }
    if (pending >= KNET_TCP_LISTEN_BACKLOG) {
        // Backlog full (SYN flood): reply with stateless cryptographic SYN cookie (zero slot/heap allocation).
        uint32_t cookie = tcp_syn_cookie_compute_private(
            ip->SrcIp, knet_state.Ip, tcp.SrcPort, tcp.DstPort, tcp.Seq, tcp_syn_cookie_epoch_private());
        (void)knet_send_tcp_segment_internal(
            src_mac, knet_state.Ip, ip->SrcIp,
            tcp.DstPort, tcp.SrcPort, cookie, tcp.Seq + 1U,
            KNET_TCP_SYN | KNET_TCP_ACK, (uint16_t)KNET_TCP_RX_CAP, NULL, 0U
        );
        return;
    }

    int child_idx = tcp_alloc_slot_locked_private();
    if (child_idx < 0) {
        uint32_t cookie = tcp_syn_cookie_compute_private(
            ip->SrcIp, knet_state.Ip, tcp.SrcPort, tcp.DstPort, tcp.Seq, tcp_syn_cookie_epoch_private());
        (void)knet_send_tcp_segment_internal(
            src_mac, knet_state.Ip, ip->SrcIp,
            tcp.DstPort, tcp.SrcPort, cookie, tcp.Seq + 1U,
            KNET_TCP_SYN | KNET_TCP_ACK, (uint16_t)KNET_TCP_RX_CAP, NULL, 0U
        );
        return;
    }

    uint32_t gen = ++knet_state.NextTcpGen;
    if (!gen)
        gen = ++knet_state.NextTcpGen;

    KNET_TCP_CONN *ch = &knet_state.Tcp[child_idx];
    for (uint32_t i = 0; i < sizeof(*ch); ++i)
        ((uint8_t *)ch)[i] = 0U;
    ch->OwnerPid = owner_pid;
    ch->Gen = gen;
    ch->State = KNET_TCP_SYN_RCVD;
    ch->RemoteIp = ip->SrcIp;
    for (uint32_t i = 0; i < 6U; ++i)
        ch->RemoteMac[i] = src_mac[i];
    ch->LocalPort = tcp.DstPort;
    ch->RemotePort = tcp.SrcPort;
    ch->PeerWindow = tcp.Window ? tcp.Window : KNET_TCP_MSS;
    uint32_t isn = (uint32_t)knet_random_u64_internal();
    if (!isn)
        isn = 1U;
    ch->SndUna = isn;
    ch->SndNxt = isn + 1U;
    ch->RcvNxt = tcp.Seq + 1U;
    // Defer 8 KiB RxBuf allocation until ESTABLISHED to limit SYN flood heap pressure.
    ch->RxBuf = NULL;
    ch->TimeWaitStart = 0U;
    ch->TimeWaitSpins = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &ch->TimeWaitStart);
    ch->RtoMs = KNET_TCP_RTO_INIT_MS;
    ch->PendingAccept = 1U;
    ch->ListenSlot = listen_slot;
    ch->ListenGen = listen_gen;

    (void)knet_send_tcp_segment_internal(
        ch->RemoteMac, knet_state.Ip, ch->RemoteIp,
        ch->LocalPort, ch->RemotePort, ch->SndUna, ch->RcvNxt,
        KNET_TCP_SYN | KNET_TCP_ACK, (uint16_t)KNET_TCP_RX_CAP, NULL, 0U
    );
}

// ====== kernel_net_tcp_open ======

int kernel_net_tcp_open(uint64_t owner_pid, uint32_t dst_ip, uint16_t dst_port, uint32_t timeout_ms)
{
    if (!owner_pid || !dst_ip || !dst_port)
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    int lock_held = 1;

    if (!knet_state.Dev || !knet_state.Configured) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    if (tcp_count_owned_locked_private(owner_pid) >= KNET_TCP_MAX_PER_PID) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }

    uint8_t dst_mac[6];
    int rc = knet_arp_resolve_locked_internal(dst_ip, dst_mac, 1500U, &lock_held);
    if (rc != KERNEL_NET_OK) {
        if (lock_held)
            knet_leave_internal();
        return rc;
    }

    int slot_idx = tcp_alloc_slot_locked_private();
    if (slot_idx < 0) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }
    uint32_t slot = (uint32_t)slot_idx;

    KERNEL_HEAP *heap = knet_state.Heap;
    if (!heap) {
        knet_leave_internal();
        return KERNEL_NET_ERR_IO;
    }
    uint8_t *rx_buf = (uint8_t *)kernel_heap_alloc(heap, KNET_TCP_RX_CAP, 16U);
    if (!rx_buf) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }

    uint32_t gen = ++knet_state.NextTcpGen;
    if (!gen)
        gen = ++knet_state.NextTcpGen;

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    for (uint32_t i = 0; i < sizeof(*c); ++i)
        ((uint8_t *)c)[i] = 0U;
    c->OwnerPid = owner_pid;
    c->Gen = gen;
    c->State = KNET_TCP_SYN_SENT;
    c->RemoteIp = dst_ip;
    for (uint32_t i = 0; i < 6U; ++i)
        c->RemoteMac[i] = dst_mac[i];
    c->LocalPort = knet_ephemeral_port_internal();
    c->RemotePort = dst_port;
    c->PeerWindow = KNET_TCP_MSS;
    uint32_t isn = (uint32_t)knet_random_u64_internal();
    if (!isn)
        isn = 1U;
    c->SndUna = isn;
    c->SndNxt = c->SndUna + 1U;
    c->RxBuf = rx_buf;
    c->RtoMs = KNET_TCP_RTO_INIT_MS;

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
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 3000U);

    for (uint32_t attempt = 0; attempt < 2U; ++attempt) {
        c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
        if (!c) {
            knet_leave_internal();
            return KERNEL_NET_ERR_IO;
        }
        (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, syn_seg, slen);
        uint32_t step_limit = limit / 2U;
        if (!step_limit)
            step_limit = 1U;
        uint32_t step_start = 0U;
        if (knet_state.HasClock)
            (void)kernel_clock_now(&knet_state.Clock, &step_start);
        for (uint32_t spin = 0; !knet_wait_expired_internal(step_start, step_limit, spin, 250000U); ++spin) {
            uint32_t rx = knet_poll_locked_internal();
            c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
            if (!c) {
                knet_leave_internal();
                return KERNEL_NET_ERR_IO;
            }
            if (c->State == KNET_TCP_ESTABLISHED) {
                knet_leave_internal();
                return (int)(slot + 1U);
            }
            if (c->State == KNET_TCP_PEER_CLOSED)
                break;
            if (!rx) {
                if (!knet_yield_wait_internal())
                    return KERNEL_NET_ERR_IO;
            }
        }
        c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
        if (!c || c->State == KNET_TCP_PEER_CLOSED ||
            (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit))
            break;
    }

    c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
    if (c) {
        c->OwnerPid = 0ULL;
        c->State = KNET_TCP_CLOSED;
        c->RxBuf = NULL;
        (void)kernel_heap_free(heap, rx_buf);
    }
    knet_leave_internal();
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_tcp_listen ======

int kernel_net_tcp_listen(uint64_t owner_pid, uint16_t local_port)
{
    if (!owner_pid || !local_port)
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    if (!knet_state.Dev || !knet_state.Configured) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    if (tcp_count_owned_locked_private(owner_pid) >= KNET_TCP_MAX_PER_PID) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }

    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State == KNET_TCP_LISTEN && c->LocalPort == local_port) {
            knet_leave_internal();
            return KERNEL_NET_ERR_FULL;
        }
    }

    int slot_idx = tcp_alloc_slot_locked_private();
    if (slot_idx < 0) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }
    uint32_t slot = (uint32_t)slot_idx;
    uint32_t gen = ++knet_state.NextTcpGen;
    if (!gen)
        gen = ++knet_state.NextTcpGen;

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    for (uint32_t i = 0; i < sizeof(*c); ++i)
        ((uint8_t *)c)[i] = 0U;
    c->OwnerPid = owner_pid;
    c->Gen = gen;
    c->State = KNET_TCP_LISTEN;
    c->LocalPort = local_port;

    knet_leave_internal();
    return (int)(slot + 1U);
}

// ====== kernel_net_tcp_accept ======

int kernel_net_tcp_accept(
    uint64_t owner_pid,
    int listen_handle,
    uint32_t timeout_ms,
    uint32_t *peer_ip_out,
    uint16_t *peer_port_out
)
{
    if (!owner_pid || listen_handle < 1)
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    uint32_t listen_slot = (uint32_t)(listen_handle - 1);
    if (!knet_state.Tcp || listen_slot >= knet_state.TcpCap) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    KNET_TCP_CONN *l = &knet_state.Tcp[listen_slot];
    if (l->State != KNET_TCP_LISTEN || l->OwnerPid != owner_pid) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    uint32_t listen_gen = l->Gen;

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 2500U);

    for (uint32_t spin = 0; !knet_wait_expired_internal(start, limit, spin, 500000U); ++spin) {
        uint32_t rx = knet_poll_locked_internal();
        l = tcp_lookup_slot_locked_private(listen_slot, owner_pid, listen_gen);
        if (!l || l->State != KNET_TCP_LISTEN) {
            knet_leave_internal();
            return KERNEL_NET_ERR_IO;
        }
        for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
            KNET_TCP_CONN *ch = &knet_state.Tcp[i];
            if (ch->PendingAccept && ch->ListenSlot == listen_slot && ch->ListenGen == listen_gen &&
                (ch->State == KNET_TCP_ESTABLISHED || ch->State == KNET_TCP_PEER_CLOSED)) {
                ch->PendingAccept = 0U;
                if (peer_ip_out)
                    *peer_ip_out = ch->RemoteIp;
                if (peer_port_out)
                    *peer_port_out = ch->RemotePort;
                knet_leave_internal();
                return (int)(i + 1U);
            }
        }
        if (!rx) {
            if (!knet_yield_wait_internal())
                return KERNEL_NET_ERR_IO;
        }
    }
    knet_leave_internal();
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_tcp_send ======

int kernel_net_tcp_send(uint64_t owner_pid, int handle, const uint8_t *data, uint32_t len, uint32_t timeout_ms)
{
    if (!owner_pid || handle < 1 || (!data && len > 0U))
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    uint32_t slot = (uint32_t)(handle - 1);
    if (!knet_state.Tcp || slot >= knet_state.TcpCap) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid || c->PendingAccept) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    if (c->State != KNET_TCP_ESTABLISHED) {
        knet_leave_internal();
        return KERNEL_NET_ERR_IO;
    }

    uint32_t gen = c->Gen;
    uint32_t base_seq = c->SndNxt;
    uint32_t acked_bytes = 0U;
    uint32_t next_send = 0U;
    uint32_t timeout_eff = timeout_ms ? timeout_ms : 3000U;
    uint32_t limit = knet_ticks_for_ms_internal(timeout_eff);
    uint32_t rto_ms = c->RtoMs ? c->RtoMs : KNET_TCP_RTO_INIT_MS;
    if (rto_ms > timeout_eff)
        rto_ms = timeout_eff;
    uint32_t total_start = 0U;
    uint32_t retrans_start = 0U;
    if (knet_state.HasClock) {
        (void)kernel_clock_now(&knet_state.Clock, &total_start);
        retrans_start = total_start;
    }
    uint32_t retransmits = 0U;
    uint32_t wait_spins = 0U;
    int rtt_tracking = 0;
    uint32_t rtt_seq = 0U;
    uint32_t rtt_start = 0U;
    c->DupAckCount = 0U;

    while (acked_bytes < len) {
        c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
        if (!c || c->State != KNET_TCP_ESTABLISHED) {
            knet_leave_internal();
            return acked_bytes ? (int)acked_bytes : KERNEL_NET_ERR_IO;
        }
        int zero_wnd = (c->PeerWindow == 0U);
        uint32_t wnd = zero_wnd ? 1U : (uint32_t)c->PeerWindow;
        if (wnd > KNET_TCP_MAX_WINDOW)
            wnd = KNET_TCP_MAX_WINDOW;

        while (next_send < len && (next_send - acked_bytes) < wnd) {
            uint32_t avail = wnd - (next_send - acked_bytes);
            uint32_t chunk = len - next_send;
            if (chunk > KNET_TCP_MSS)
                chunk = KNET_TCP_MSS;
            if (chunk > avail)
                chunk = avail;
            uint8_t flags = KNET_TCP_ACK;
            if (!zero_wnd && (next_send + chunk == len || (next_send + chunk - acked_bytes) >= wnd))
                flags |= KNET_TCP_PSH;

            int send_rc = knet_send_tcp_segment_internal(
                c->RemoteMac, knet_state.Ip, c->RemoteIp,
                c->LocalPort, c->RemotePort, base_seq + next_send, c->RcvNxt,
                flags, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount),
                data + next_send, chunk
            );
            if (send_rc == KERNEL_NET_ERR_PARAM) {
                knet_leave_internal();
                return KERNEL_NET_ERR_PARAM;
            }
            if (knet_state.HasClock && !rtt_tracking && retransmits == 0U && !zero_wnd) {
                rtt_tracking = 1;
                rtt_seq = base_seq + next_send + chunk;
                (void)kernel_clock_now(&knet_state.Clock, &rtt_start);
            }
            next_send += chunk;
            if ((int32_t)((base_seq + next_send) - c->SndNxt) > 0)
                c->SndNxt = base_seq + next_send;
        }

        uint32_t rx = knet_poll_locked_internal();
        c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
        if (!c) {
            knet_leave_internal();
            return acked_bytes ? (int)acked_bytes : KERNEL_NET_ERR_IO;
        }
        if ((int32_t)(c->SndUna - base_seq) > 0) {
            uint32_t now_acked = (uint32_t)(c->SndUna - base_seq);
            if (now_acked > len)
                now_acked = len;
            if (now_acked > acked_bytes) {
                if (knet_state.HasClock && rtt_tracking && (int32_t)(c->SndUna - rtt_seq) >= 0) {
                    uint32_t elapsed_ticks = kernel_clock_elapsed(&knet_state.Clock, rtt_start);
                    uint32_t hz = knet_state.Clock.Hz ? knet_state.Clock.Hz : 1000U;
                    uint32_t sample_ms = (uint32_t)(((uint64_t)elapsed_ticks * 1000ULL) / (uint64_t)hz);
                    tcp_rtt_update_private(c, sample_ms);
                    rto_ms = c->RtoMs;
                    rtt_tracking = 0;
                }
                acked_bytes = now_acked;
                retransmits = 0U;
                wait_spins = 0U;
                c->DupAckCount = 0U;
                if (knet_state.HasClock)
                    (void)kernel_clock_now(&knet_state.Clock, &retrans_start);
                if (acked_bytes >= len)
                    break;
                continue;
            }
        }
        if (c->State != KNET_TCP_ESTABLISHED) {
            knet_leave_internal();
            return acked_bytes ? (int)acked_bytes : KERNEL_NET_ERR_IO;
        }
        // RFC 5681 §3.2: Fast Retransmit on 3 duplicate ACKs while data is in flight.
        if (c->DupAckCount >= 3U && next_send > acked_bytes) {
            c->DupAckCount = 0U;
            rtt_tracking = 0;
            uint32_t rem = len - acked_bytes;
            uint32_t chunk = rem > KNET_TCP_MSS ? KNET_TCP_MSS : rem;
            (void)knet_send_tcp_segment_internal(
                c->RemoteMac, knet_state.Ip, c->RemoteIp,
                c->LocalPort, c->RemotePort, base_seq + acked_bytes, c->RcvNxt,
                KNET_TCP_ACK | KNET_TCP_PSH, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount),
                data + acked_bytes, chunk
            );
            wait_spins = 0U;
            if (knet_state.HasClock)
                (void)kernel_clock_now(&knet_state.Clock, &retrans_start);
            continue;
        }
        uint32_t rto_ticks = knet_ticks_for_ms_internal(rto_ms);
        if (!rto_ticks)
            rto_ticks = 1U;
        if (knet_wait_expired_internal(retrans_start, rto_ticks, wait_spins, 250000U)) {
            ++retransmits;
            rtt_tracking = 0;
            if (retransmits > KNET_TCP_MAX_RETRANS ||
                (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, total_start) >= limit)) {
                knet_leave_internal();
                return KERNEL_NET_ERR_TIMEOUT;
            }
            if (!zero_wnd) {
                rto_ms *= 2U;
                if (rto_ms > KNET_TCP_RTO_MAX_MS)
                    rto_ms = KNET_TCP_RTO_MAX_MS;
                c->RtoMs = rto_ms;
            }
            next_send = acked_bytes;
            wait_spins = 0U;
            if (knet_state.HasClock)
                (void)kernel_clock_now(&knet_state.Clock, &retrans_start);
            continue;
        }
        ++wait_spins;
        if (!rx) {
            if (!knet_yield_wait_internal())
                return KERNEL_NET_ERR_IO;
        }
    }
    knet_leave_internal();
    return (int)acked_bytes;
}

// ====== kernel_net_tcp_recv ======

int kernel_net_tcp_recv(uint64_t owner_pid, int handle, uint8_t *out, uint32_t cap, uint32_t timeout_ms)
{
    if (!owner_pid || handle < 1 || !out || !cap)
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    uint32_t slot = (uint32_t)(handle - 1);
    if (!knet_state.Tcp || slot >= knet_state.TcpCap) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid || c->PendingAccept) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    if (!c->RxBuf) {
        knet_leave_internal();
        return KERNEL_NET_ERR_IO;
    }
    uint32_t gen = c->Gen;

    uint32_t start = 0U;
    if (knet_state.HasClock)
        (void)kernel_clock_now(&knet_state.Clock, &start);
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 2500U);

    for (uint32_t spin = 0; !knet_wait_expired_internal(start, limit, spin, 500000U); ++spin) {
        uint32_t rx = knet_poll_locked_internal();
        c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
        if (!c || !c->RxBuf) {
            knet_leave_internal();
            return KERNEL_NET_ERR_IO;
        }
        if (c->RxCount > 0U) {
            uint32_t old_space = KNET_TCP_RX_CAP - c->RxCount;
            uint32_t take = c->RxCount < cap ? c->RxCount : cap;
            for (uint32_t i = 0; i < take; ++i) {
                out[i] = c->RxBuf[c->RxHead];
                c->RxHead = (c->RxHead + 1U) & KNET_TCP_RX_MASK;
            }
            c->RxCount -= take;
            uint32_t prev_rcv_nxt = c->RcvNxt;
            tcp_ooo_drain_private(c);
            if (c->FinPending && c->RcvNxt == c->FinSeq && c->State == KNET_TCP_ESTABLISHED) {
                c->RcvNxt += 1U;
                c->State = KNET_TCP_PEER_CLOSED;
                c->FinPending = 0U;
            }
            uint32_t new_space = KNET_TCP_RX_CAP - c->RxCount;
            if (c->RcvNxt != prev_rcv_nxt ||
                (c->State == KNET_TCP_ESTABLISHED && old_space < KNET_TCP_MSS && new_space >= KNET_TCP_MSS)) {
                (void)knet_send_tcp_segment_internal(
                    c->RemoteMac, knet_state.Ip, c->RemoteIp,
                    c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                    KNET_TCP_ACK, (uint16_t)new_space, NULL, 0U
                );
            }
            knet_leave_internal();
            return (int)take;
        }
        if (c->State == KNET_TCP_PEER_CLOSED) {
            knet_leave_internal();
            return 0;
        }
        if (!rx) {
            if (!knet_yield_wait_internal())
                return KERNEL_NET_ERR_IO;
        }
    }
    knet_leave_internal();
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_tcp_close ======

int kernel_net_tcp_close(uint64_t owner_pid, int handle)
{
    if (!owner_pid || handle < 1)
        return KERNEL_NET_ERR_PARAM;
    if (!knet_enter_internal())
        return KERNEL_NET_ERR_IO;
    uint32_t slot = (uint32_t)(handle - 1);
    if (!knet_state.Tcp || slot >= knet_state.TcpCap) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid || c->PendingAccept) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    uint32_t gen = c->Gen;
    int lock_held = 1;
    tcp_close_slot_locked_private(slot, owner_pid, gen, 1, &lock_held);
    if (lock_held)
        knet_leave_internal();
    return KERNEL_NET_OK;
}

// ====== kernel_net_close_owned ======

void kernel_net_close_owned(uint64_t owner_pid)
{
    if (!owner_pid || !knet_enter_internal())
        return;
    int lock_held = 1;
    for (uint32_t i = 0; i < knet_state.TcpCap && lock_held; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State != KNET_TCP_CLOSED && c->OwnerPid == owner_pid)
            tcp_close_slot_locked_private(i, owner_pid, c->Gen, 0, &lock_held);
    }
    if (lock_held)
        knet_leave_internal();
}
