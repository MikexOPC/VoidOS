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

// ====== tcp_close_slot_locked_private ======

static void tcp_close_slot_locked_private(uint32_t slot, uint64_t owner_pid, uint32_t gen, int drain_poll, int *lock_held)
{
    KNET_TCP_CONN *c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
    if (!c)
        return;

    if (c->State == KNET_TCP_ESTABLISHED && c->RxCount > 0U) {
        // RFC 2525 §2.17: closing with unread RX data sends RST so the peer does not assume delivery.
        uint8_t rst_seg[20];
        uint32_t rlen = knet_tcp_build(
            rst_seg, sizeof(rst_seg), knet_state.Ip, c->RemoteIp,
            c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
            KNET_TCP_RST | KNET_TCP_ACK, 0U, NULL, 0U
        );
        if (rlen)
            (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, rst_seg, rlen);
    } else if (c->State == KNET_TCP_ESTABLISHED || c->State == KNET_TCP_PEER_CLOSED) {
        uint8_t fin_seg[20];
        uint32_t fin_seq = c->SndNxt;
        c->SndNxt += 1U;
        uint32_t flen = knet_tcp_build(
            fin_seg, sizeof(fin_seg), knet_state.Ip, c->RemoteIp,
            c->LocalPort, c->RemotePort, fin_seq, c->RcvNxt,
            KNET_TCP_FIN | KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
        );
        if (flen)
            (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, fin_seg, flen);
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
                if (!retransmitted && flen &&
                    ((knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= half) ||
                     (!knet_state.HasClock && spin == 8U))) {
                    (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, fin_seg, flen);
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
    KERNEL_HEAP *heap = knet_state.Heap;
    if (heap && c->RxBuf)
        (void)kernel_heap_free(heap, c->RxBuf);
    c->RxBuf = NULL;
    c->OwnerPid = 0ULL;
    c->State = KNET_TCP_CLOSED;
}

// ====== knet_tcp_handle_segment_internal ======

void knet_tcp_handle_segment_internal(const KNET_IPV4_INFO *ip, const uint8_t *l4, uint32_t l4_len)
{
    if (!knet_state.Tcp || !knet_state.TcpCap)
        return;
    KNET_TCP_INFO tcp;
    if (!knet_tcp_parse(ip->SrcIp, ip->DstIp, l4, l4_len, &tcp))
        return;
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State == KNET_TCP_CLOSED || c->RemoteIp != ip->SrcIp ||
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
                        (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, ack_seg, alen);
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
                uint8_t ack_seg[20];
                uint32_t alen = knet_tcp_build(
                    ack_seg, sizeof(ack_seg), knet_state.Ip, c->RemoteIp,
                    c->LocalPort, c->RemotePort, c->SndNxt, c->RcvNxt,
                    KNET_TCP_ACK, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount), NULL, 0U
                );
                if (alen)
                    (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, ack_seg, alen);
            }
            return;
        }

        if ((tcp.Flags & KNET_TCP_ACK) != 0U) {
            if ((int32_t)(tcp.Ack - c->SndUna) > 0 && (int32_t)(c->SndNxt - tcp.Ack) >= 0)
                c->SndUna = tcp.Ack;
            c->PeerWindow = tcp.Window;
        }

        int need_ack = 0;
        if (tcp.PayloadLen > 0U && c->RxBuf) {
            if (tcp.Seq == c->RcvNxt) {
                const uint8_t *pay = l4 + tcp.HeaderLen;
                uint32_t space = KNET_TCP_RX_CAP - c->RxCount;
                uint32_t take = tcp.PayloadLen < space ? tcp.PayloadLen : space;
                for (uint32_t k = 0; k < take; ++k) {
                    c->RxBuf[c->RxTail] = pay[k];
                    c->RxTail = (c->RxTail + 1U) % KNET_TCP_RX_CAP;
                }
                c->RxCount += take;
                c->RcvNxt += take;
                // Always ACK (including zero-window advertisement when space == 0).
                need_ack = 1;
            } else {
                // RFC 9293 §3.10.7.4: out-of-order or duplicate segment triggers immediate dup-ACK.
                need_ack = 1;
            }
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
                (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, ack_seg, alen);
        }
        return;
    }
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

    uint8_t dst_mac[6];
    int rc = knet_arp_resolve_locked_internal(dst_ip, dst_mac, 1500U, &lock_held);
    if (rc != KERNEL_NET_OK) {
        if (lock_held)
            knet_leave_internal();
        return rc;
    }

    int slot_idx = -1;
    for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
        if (knet_state.Tcp[i].State == KNET_TCP_CLOSED) {
            slot_idx = (int)i;
            break;
        }
    }
    if (slot_idx < 0) {
        uint32_t prev_cap = knet_state.TcpCap;
        if (!tcp_grow_table_locked_private()) {
            knet_leave_internal();
            return KERNEL_NET_ERR_FULL;
        }
        slot_idx = (int)prev_cap;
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
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid) {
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
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 3000U);
    uint32_t step_limit = limit / 2U;
    if (!step_limit)
        step_limit = 1U;
    uint32_t total_start = 0U;
    uint32_t retrans_start = 0U;
    if (knet_state.HasClock) {
        (void)kernel_clock_now(&knet_state.Clock, &total_start);
        retrans_start = total_start;
    }
    uint32_t retransmits = 0U;
    uint32_t wait_spins = 0U;

    while (acked_bytes < len) {
        c = tcp_lookup_slot_locked_private(slot, owner_pid, gen);
        if (!c || c->State != KNET_TCP_ESTABLISHED) {
            knet_leave_internal();
            return acked_bytes ? (int)acked_bytes : KERNEL_NET_ERR_IO;
        }
        uint32_t wnd = c->PeerWindow ? (uint32_t)c->PeerWindow : KNET_TCP_MSS;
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
            if (next_send + chunk == len || (next_send + chunk - acked_bytes) >= wnd)
                flags |= KNET_TCP_PSH;

            uint8_t seg[1440];
            uint32_t slen = knet_tcp_build(
                seg, sizeof(seg), knet_state.Ip, c->RemoteIp,
                c->LocalPort, c->RemotePort, base_seq + next_send, c->RcvNxt,
                flags, (uint16_t)(KNET_TCP_RX_CAP - c->RxCount),
                data + next_send, chunk
            );
            if (!slen) {
                knet_leave_internal();
                return KERNEL_NET_ERR_PARAM;
            }
            (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, seg, slen);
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
                acked_bytes = now_acked;
                retransmits = 0U;
                wait_spins = 0U;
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
        if (knet_wait_expired_internal(retrans_start, step_limit, wait_spins, 250000U)) {
            ++retransmits;
            if (retransmits >= 2U ||
                (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, total_start) >= limit)) {
                knet_leave_internal();
                return KERNEL_NET_ERR_TIMEOUT;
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
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid) {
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
            uint32_t take = c->RxCount < cap ? c->RxCount : cap;
            for (uint32_t i = 0; i < take; ++i) {
                out[i] = c->RxBuf[c->RxHead];
                c->RxHead = (c->RxHead + 1U) % KNET_TCP_RX_CAP;
            }
            c->RxCount -= take;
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
    if (c->State == KNET_TCP_CLOSED || c->OwnerPid != owner_pid) {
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
