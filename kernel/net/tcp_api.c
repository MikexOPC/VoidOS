#include "internal.h"

// ====== kernel_net_tcp_open ======

int kernel_net_tcp_open(uint64_t owner_pid, uint32_t dst_ip, uint16_t dst_port, uint32_t timeout_ms) {
    if (!owner_pid || !dst_ip || !dst_port) {
        return KERNEL_NET_ERR_PARAM;
    }
    if (!knet_enter_internal()) {
        return KERNEL_NET_ERR_IO;
    }
    int lock_held = 1;

    if (!knet_state.Dev || !knet_state.Configured) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    if (knet_tcp_count_owned_locked_internal(owner_pid) >= KNET_TCP_MAX_PER_PID) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }

    uint8_t dst_mac[6];
    int rc = knet_arp_resolve_locked_internal(dst_ip, dst_mac, 1500U, &lock_held);
    if (rc != KERNEL_NET_OK) {
        if (lock_held) {
            knet_leave_internal();
        }
        return rc;
    }

    int slot_idx = knet_tcp_alloc_slot_locked_internal();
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
    if (!gen) {
        gen = ++knet_state.NextTcpGen;
    }

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    for (uint32_t i = 0; i < sizeof(*c); ++i) {
        ((uint8_t *)c)[i] = 0U;
    }
    c->OwnerPid = owner_pid;
    c->Gen = gen;
    c->State = KNET_TCP_SYN_SENT;
    c->RemoteIp = dst_ip;
    for (uint32_t i = 0; i < 6U; ++i) {
        c->RemoteMac[i] = dst_mac[i];
    }
    c->LocalPort = knet_ephemeral_port_internal();
    c->RemotePort = dst_port;
    c->PeerWindow = KNET_TCP_MSS;
    uint32_t isn = (uint32_t)knet_random_u64_internal();
    if (!isn) {
        isn = 1U;
    }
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
    if (knet_state.HasClock) {
        (void)kernel_clock_now(&knet_state.Clock, &start);
    }
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 3000U);

    for (uint32_t attempt = 0; attempt < 2U; ++attempt) {
        c = knet_tcp_lookup_slot_locked_internal(slot, owner_pid, gen);
        if (!c) {
            knet_leave_internal();
            return KERNEL_NET_ERR_IO;
        }
        (void)knet_send_ipv4_mac_internal(c->RemoteMac, knet_state.Ip, c->RemoteIp, KNET_IP_PROTO_TCP, syn_seg, slen);
        uint32_t step_limit = limit / 2U;
        if (!step_limit) {
            step_limit = 1U;
        }
        uint32_t step_start = 0U;
        if (knet_state.HasClock) {
            (void)kernel_clock_now(&knet_state.Clock, &step_start);
        }
        for (uint32_t spin = 0; !knet_wait_expired_internal(step_start, step_limit, spin, 250000U); ++spin) {
            uint32_t rx = knet_poll_locked_internal();
            c = knet_tcp_lookup_slot_locked_internal(slot, owner_pid, gen);
            if (!c) {
                knet_leave_internal();
                return KERNEL_NET_ERR_IO;
            }
            if (c->State == KNET_TCP_ESTABLISHED) {
                knet_leave_internal();
                return (int)(slot + 1U);
            }
            if (c->State == KNET_TCP_PEER_CLOSED) {
                break;
            }
            if (!rx) {
                if (!knet_yield_wait_internal()) {
                    return KERNEL_NET_ERR_IO;
                }
            }
        }
        c = knet_tcp_lookup_slot_locked_internal(slot, owner_pid, gen);
        if (!c ||
            c->State == KNET_TCP_PEER_CLOSED ||
            (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, start) >= limit)
        ) {
            break;
        }
    }

    c = knet_tcp_lookup_slot_locked_internal(slot, owner_pid, gen);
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

int kernel_net_tcp_listen(uint64_t owner_pid, uint16_t local_port) {
    if (!owner_pid || !local_port) {
        return KERNEL_NET_ERR_PARAM;
    }
    if (!knet_enter_internal()) {
        return KERNEL_NET_ERR_IO;
    }
    if (!knet_state.Dev || !knet_state.Configured) {
        knet_leave_internal();
        return KERNEL_NET_ERR_PARAM;
    }
    if (knet_tcp_count_owned_locked_internal(owner_pid) >= KNET_TCP_MAX_PER_PID) {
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

    int slot_idx = knet_tcp_alloc_slot_locked_internal();
    if (slot_idx < 0) {
        knet_leave_internal();
        return KERNEL_NET_ERR_FULL;
    }
    uint32_t slot = (uint32_t)slot_idx;
    uint32_t gen = ++knet_state.NextTcpGen;
    if (!gen) {
        gen = ++knet_state.NextTcpGen;
    }

    KNET_TCP_CONN *c = &knet_state.Tcp[slot];
    for (uint32_t i = 0; i < sizeof(*c); ++i) {
        ((uint8_t *)c)[i] = 0U;
    }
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
) {
    if (!owner_pid || listen_handle < 1) {
        return KERNEL_NET_ERR_PARAM;
    }
    if (!knet_enter_internal()) {
        return KERNEL_NET_ERR_IO;
    }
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
    if (knet_state.HasClock) {
        (void)kernel_clock_now(&knet_state.Clock, &start);
    }
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 2500U);

    for (uint32_t spin = 0; !knet_wait_expired_internal(start, limit, spin, 500000U); ++spin) {
        uint32_t rx = knet_poll_locked_internal();
        l = knet_tcp_lookup_slot_locked_internal(listen_slot, owner_pid, listen_gen);
        if (!l || l->State != KNET_TCP_LISTEN) {
            knet_leave_internal();
            return KERNEL_NET_ERR_IO;
        }
        for (uint32_t i = 0; i < knet_state.TcpCap; ++i) {
            KNET_TCP_CONN *ch = &knet_state.Tcp[i];
            if (ch->PendingAccept &&
                ch->ListenSlot == listen_slot &&
                ch->ListenGen == listen_gen &&
                (ch->State == KNET_TCP_ESTABLISHED || ch->State == KNET_TCP_PEER_CLOSED)
            ) {
                ch->PendingAccept = 0U;
                if (peer_ip_out) {
                    *peer_ip_out = ch->RemoteIp;
                }
                if (peer_port_out) {
                    *peer_port_out = ch->RemotePort;
                }
                knet_leave_internal();
                return (int)(i + 1U);
            }
        }
        if (!rx) {
            if (!knet_yield_wait_internal()) {
                return KERNEL_NET_ERR_IO;
            }
        }
    }
    knet_leave_internal();
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_tcp_send ======

int kernel_net_tcp_send(uint64_t owner_pid, int handle, const uint8_t *data, uint32_t len, uint32_t timeout_ms) {
    if (!owner_pid || handle < 1 || (!data && len > 0U)) {
        return KERNEL_NET_ERR_PARAM;
    }
    if (!knet_enter_internal()) {
        return KERNEL_NET_ERR_IO;
    }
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
    if (rto_ms > timeout_eff) {
        rto_ms = timeout_eff;
    }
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
        c = knet_tcp_lookup_slot_locked_internal(slot, owner_pid, gen);
        if (!c || c->State != KNET_TCP_ESTABLISHED) {
            knet_leave_internal();
            return acked_bytes ? (int)acked_bytes : KERNEL_NET_ERR_IO;
        }
        int zero_wnd = (c->PeerWindow == 0U);
        uint32_t wnd = zero_wnd ? 1U : (uint32_t)c->PeerWindow;
        if (wnd > KNET_TCP_MAX_WINDOW) {
            wnd = KNET_TCP_MAX_WINDOW;
        }

        while (next_send < len && (next_send - acked_bytes) < wnd) {
            uint32_t avail = wnd - (next_send - acked_bytes);
            uint32_t chunk = len - next_send;
            if (chunk > KNET_TCP_MSS) {
                chunk = KNET_TCP_MSS;
            }
            if (chunk > avail) {
                chunk = avail;
            }
            uint8_t flags = KNET_TCP_ACK;
            if (!zero_wnd && (next_send + chunk == len || (next_send + chunk - acked_bytes) >= wnd)) {
                flags |= KNET_TCP_PSH;
            }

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
            if ((int32_t)((base_seq + next_send) - c->SndNxt) > 0) {
                c->SndNxt = base_seq + next_send;
            }
        }

        uint32_t rx = knet_poll_locked_internal();
        c = knet_tcp_lookup_slot_locked_internal(slot, owner_pid, gen);
        if (!c) {
            knet_leave_internal();
            return acked_bytes ? (int)acked_bytes : KERNEL_NET_ERR_IO;
        }
        if ((int32_t)(c->SndUna - base_seq) > 0) {
            uint32_t now_acked = (uint32_t)(c->SndUna - base_seq);
            if (now_acked > len) {
                now_acked = len;
            }
            if (now_acked > acked_bytes) {
                if (knet_state.HasClock && rtt_tracking && (int32_t)(c->SndUna - rtt_seq) >= 0) {
                    uint32_t elapsed_ticks = kernel_clock_elapsed(&knet_state.Clock, rtt_start);
                    uint32_t hz = knet_state.Clock.Hz ? knet_state.Clock.Hz : 1000U;
                    uint32_t sample_ms = (uint32_t)(((uint64_t)elapsed_ticks * 1000ULL) / (uint64_t)hz);
                    knet_tcp_rtt_update_internal(c, sample_ms);
                    rto_ms = c->RtoMs;
                    rtt_tracking = 0;
                }
                acked_bytes = now_acked;
                retransmits = 0U;
                wait_spins = 0U;
                c->DupAckCount = 0U;
                if (knet_state.HasClock) {
                    (void)kernel_clock_now(&knet_state.Clock, &retrans_start);
                }
                if (acked_bytes >= len) {
                    break;
                }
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
            if (knet_state.HasClock) {
                (void)kernel_clock_now(&knet_state.Clock, &retrans_start);
            }
            continue;
        }
        uint32_t rto_ticks = knet_ticks_for_ms_internal(rto_ms);
        if (!rto_ticks) {
            rto_ticks = 1U;
        }
        if (knet_wait_expired_internal(retrans_start, rto_ticks, wait_spins, 250000U)) {
            ++retransmits;
            rtt_tracking = 0;
            if (retransmits > KNET_TCP_MAX_RETRANS ||
                (knet_state.HasClock && kernel_clock_elapsed(&knet_state.Clock, total_start) >= limit)
            ) {
                knet_leave_internal();
                return KERNEL_NET_ERR_TIMEOUT;
            }
            if (!zero_wnd) {
                rto_ms *= 2U;
                if (rto_ms > KNET_TCP_RTO_MAX_MS) {
                    rto_ms = KNET_TCP_RTO_MAX_MS;
                }
                c->RtoMs = rto_ms;
            }
            next_send = acked_bytes;
            wait_spins = 0U;
            if (knet_state.HasClock) {
                (void)kernel_clock_now(&knet_state.Clock, &retrans_start);
            }
            continue;
        }
        ++wait_spins;
        if (!rx) {
            if (!knet_yield_wait_internal()) {
                return KERNEL_NET_ERR_IO;
            }
        }
    }
    knet_leave_internal();
    return (int)acked_bytes;
}

// ====== kernel_net_tcp_recv ======

int kernel_net_tcp_recv(uint64_t owner_pid, int handle, uint8_t *out, uint32_t cap, uint32_t timeout_ms) {
    if (!owner_pid || handle < 1 || !out || !cap) {
        return KERNEL_NET_ERR_PARAM;
    }
    if (!knet_enter_internal()) {
        return KERNEL_NET_ERR_IO;
    }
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
    if (knet_state.HasClock) {
        (void)kernel_clock_now(&knet_state.Clock, &start);
    }
    uint32_t limit = knet_ticks_for_ms_internal(timeout_ms ? timeout_ms : 2500U);

    for (uint32_t spin = 0; !knet_wait_expired_internal(start, limit, spin, 500000U); ++spin) {
        uint32_t rx = knet_poll_locked_internal();
        c = knet_tcp_lookup_slot_locked_internal(slot, owner_pid, gen);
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
            knet_tcp_ooo_drain_internal(c);
            if (c->FinPending && c->RcvNxt == c->FinSeq && c->State == KNET_TCP_ESTABLISHED) {
                c->RcvNxt += 1U;
                c->State = KNET_TCP_PEER_CLOSED;
                c->FinPending = 0U;
            }
            uint32_t new_space = KNET_TCP_RX_CAP - c->RxCount;
            if (c->RcvNxt != prev_rcv_nxt ||
                (c->State == KNET_TCP_ESTABLISHED && old_space < KNET_TCP_MSS && new_space >= KNET_TCP_MSS)
            ) {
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
            if (!knet_yield_wait_internal()) {
                return KERNEL_NET_ERR_IO;
            }
        }
    }
    knet_leave_internal();
    return KERNEL_NET_ERR_TIMEOUT;
}

// ====== kernel_net_tcp_close ======

int kernel_net_tcp_close(uint64_t owner_pid, int handle) {
    if (!owner_pid || handle < 1) {
        return KERNEL_NET_ERR_PARAM;
    }
    if (!knet_enter_internal()) {
        return KERNEL_NET_ERR_IO;
    }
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
    knet_tcp_close_slot_locked_internal(slot, owner_pid, gen, 1, &lock_held);
    if (lock_held) {
        knet_leave_internal();
    }
    return KERNEL_NET_OK;
}

// ====== kernel_net_close_owned ======

void kernel_net_close_owned(uint64_t owner_pid) {
    if (!owner_pid || !knet_enter_internal()) {
        return;
    }
    int lock_held = 1;
    for (uint32_t i = 0; i < knet_state.TcpCap && lock_held; ++i) {
        KNET_TCP_CONN *c = &knet_state.Tcp[i];
        if (c->State != KNET_TCP_CLOSED && c->OwnerPid == owner_pid) {
            knet_tcp_close_slot_locked_internal(i, owner_pid, c->Gen, 0, &lock_held);
        }
    }
    if (lock_held) {
        knet_leave_internal();
    }
}
