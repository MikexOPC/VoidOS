#include "kernel/net/net.h"
#include "kernel/security/random.h"
#include "kernel/sync/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL net_host line %d\n", __LINE__); \
        exit(1); \
    } \
} while (0)

static __declspec(align(4096)) uint8_t heap_arena[160U * 4096U];
static KERNEL_HEAP test_heap;

// ====== stub_logs_and_random_for_host ======

int kernel_text(const char *t) { (void)t; return 1; }
int kernel_number(unsigned long long n) { (void)n; return 1; }
int kernel_log(int level, const char *t) { (void)level; (void)t; return 1; }

static uint64_t mock_rng_state = 0xD1B54A32D192ED03ULL;

int kernel_random_ready(void) { return 1; }

int kernel_random_u64(uint64_t *out)
{
    if (!out)
        return 0;
    mock_rng_state += 0x9E3779B97F4A7C15ULL;
    uint64_t z = mock_rng_state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    *out = z ^ (z >> 31);
    return 1;
}

// ====== mock_nic ======

#define MOCK_Q_CAP 32U

typedef struct {
    uint8_t   Data[KERNEL_NET_MAX_FRAME_BYTES];
    uint32_t  Len;
} MOCK_FRAME;

typedef struct {
    MOCK_FRAME  Rx[MOCK_Q_CAP];
    uint32_t    RxHead;
    uint32_t    RxTail;
    uint32_t    RxCount;
    MOCK_FRAME  Tx[MOCK_Q_CAP];
    uint32_t    TxCount;
    uint32_t    TxWithIrqEnabled;
    uint32_t    WaitEvents;
    void (*OnTx)(void *nic_ptr, const uint8_t *frame, uint32_t len);
    void (*OnWait)(void *nic_ptr);
} MOCK_NIC;

static MOCK_NIC mock_nic;
static KERNEL_NET_DEVICE mock_dev;
static const uint8_t CLIENT_MAC[6] = {0x52U, 0x54U, 0x00U, 0x12U, 0x34U, 0x56U};
static const uint8_t GW_MAC[6]     = {0x52U, 0x55U, 0x0AU, 0x00U, 0x02U, 0x02U};
static const uint8_t BAD_MAC[6]    = {0xDEU, 0xADU, 0xBEU, 0xEFU, 0x00U, 0x01U};

#define IP4(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

static void mock_rx_push(const uint8_t *frame, uint32_t len)
{
    CHECK(mock_nic.RxCount < MOCK_Q_CAP && len <= KERNEL_NET_MAX_FRAME_BYTES);
    memcpy(mock_nic.Rx[mock_nic.RxTail].Data, frame, len);
    mock_nic.Rx[mock_nic.RxTail].Len = len;
    mock_nic.RxTail = (mock_nic.RxTail + 1U) % MOCK_Q_CAP;
    ++mock_nic.RxCount;
}

static int mock_send_frame(void *ctx, const uint8_t *frame, uint32_t len)
{
    MOCK_NIC *nic = (MOCK_NIC *)ctx;
    CHECK(ks_irq_state() != 0);
    ++nic->TxWithIrqEnabled;
    if (nic->TxCount < MOCK_Q_CAP && len <= KERNEL_NET_MAX_FRAME_BYTES) {
        memcpy(nic->Tx[nic->TxCount].Data, frame, len);
        nic->Tx[nic->TxCount].Len = len;
        ++nic->TxCount;
    }
    ++mock_dev.TxPackets;
    if (nic->OnTx)
        nic->OnTx(nic, frame, len);
    return KERNEL_NET_OK;
}

static int mock_poll_rx(void *ctx, uint8_t *buf, uint32_t cap, uint32_t *len_out)
{
    MOCK_NIC *nic = (MOCK_NIC *)ctx;
    if (!nic->RxCount)
        return KERNEL_NET_ERR_EMPTY;
    MOCK_FRAME *f = &nic->Rx[nic->RxHead];
    uint32_t take = f->Len < cap ? f->Len : cap;
    memcpy(buf, f->Data, take);
    *len_out = take;
    nic->RxHead = (nic->RxHead + 1U) % MOCK_Q_CAP;
    --nic->RxCount;
    ++mock_dev.RxPackets;
    return KERNEL_NET_OK;
}

static int mock_link_up(void *ctx)
{
    (void)ctx;
    return 1;
}

static void mock_wait_event(void *ctx, uint32_t timeout_ms)
{
    MOCK_NIC *nic = (MOCK_NIC *)ctx;
    (void)timeout_ms;
    CHECK(ks_irq_state() != 0);
    ++nic->WaitEvents;
    if (nic->OnWait)
        nic->OnWait(nic);
}

static const KERNEL_NET_OPS mock_ops = {
    mock_send_frame,
    mock_poll_rx,
    mock_link_up,
    mock_wait_event,
};

// ====== packet_builders ======

static void push_arp_frame(uint16_t op, const uint8_t smac[6], uint32_t sip, const uint8_t tmac[6], uint32_t tip)
{
    uint8_t arp[28];
    uint8_t eth[64];
    uint32_t alen = knet_arp_build(arp, sizeof(arp), op, smac, sip, tmac, tip);
    CHECK(alen > 0U);
    uint32_t elen = knet_eth_build(eth, sizeof(eth), CLIENT_MAC, smac, KNET_ETHERTYPE_ARP, arp, alen);
    CHECK(elen > 0U);
    mock_rx_push(eth, elen);
}

static void push_udp_frame(
    const uint8_t smac[6],
    uint32_t sip,
    uint32_t dip,
    uint16_t sport,
    uint16_t dport,
    const uint8_t *payload,
    uint32_t plen
)
{
    uint8_t udp[1480];
    uint8_t ip[1500];
    uint8_t eth[1514];
    uint32_t ulen = knet_udp_build(udp, sizeof(udp), sip, dip, sport, dport, payload, plen);
    CHECK(ulen > 0U);
    uint32_t ilen = knet_ipv4_build(ip, sizeof(ip), sip, dip, KNET_IP_PROTO_UDP, 1U, udp, ulen);
    CHECK(ilen > 0U);
    uint32_t elen = knet_eth_build(eth, sizeof(eth), CLIENT_MAC, smac, KNET_ETHERTYPE_IPV4, ip, ilen);
    CHECK(elen > 0U);
    mock_rx_push(eth, elen);
}

static void push_tcp_frame_wnd(
    const uint8_t smac[6],
    uint32_t sip,
    uint32_t dip,
    uint16_t sport,
    uint16_t dport,
    uint32_t seq,
    uint32_t ack,
    uint8_t flags,
    uint16_t window,
    const uint8_t *payload,
    uint32_t plen
)
{
    uint8_t tcp[1460];
    uint8_t ip[1500];
    uint8_t eth[1514];
    uint32_t tlen = knet_tcp_build(tcp, sizeof(tcp), sip, dip, sport, dport, seq, ack, flags, window, payload, plen);
    CHECK(tlen > 0U);
    uint32_t ilen = knet_ipv4_build(ip, sizeof(ip), sip, dip, KNET_IP_PROTO_TCP, 2U, tcp, tlen);
    CHECK(ilen > 0U);
    uint32_t elen = knet_eth_build(eth, sizeof(eth), CLIENT_MAC, smac, KNET_ETHERTYPE_IPV4, ip, ilen);
    CHECK(elen > 0U);
    mock_rx_push(eth, elen);
}

static void push_tcp_frame(
    const uint8_t smac[6],
    uint32_t sip,
    uint32_t dip,
    uint16_t sport,
    uint16_t dport,
    uint32_t seq,
    uint32_t ack,
    uint8_t flags,
    const uint8_t *payload,
    uint32_t plen
)
{
    push_tcp_frame_wnd(smac, sip, dip, sport, dport, seq, ack, flags, 8192U, payload, plen);
}

static void build_dhcp_reply(uint8_t out[300], uint32_t xid, uint8_t msg_type, uint32_t your_ip, uint32_t srv_ip)
{
    memset(out, 0, 300);
    out[0] = 2U;
    out[1] = 1U;
    out[2] = 6U;
    out[4] = (uint8_t)(xid >> 24);
    out[5] = (uint8_t)(xid >> 16);
    out[6] = (uint8_t)(xid >> 8);
    out[7] = (uint8_t)(xid);
    out[16] = (uint8_t)(your_ip >> 24);
    out[17] = (uint8_t)(your_ip >> 16);
    out[18] = (uint8_t)(your_ip >> 8);
    out[19] = (uint8_t)(your_ip);
    memcpy(out + 28, CLIENT_MAC, 6);
    out[236] = 99U;
    out[237] = 130U;
    out[238] = 83U;
    out[239] = 99U;
    uint32_t o = 240U;
    out[o++] = 53U; out[o++] = 1U; out[o++] = msg_type;
    out[o++] = 54U; out[o++] = 4U;
    out[o++] = (uint8_t)(srv_ip >> 24); out[o++] = (uint8_t)(srv_ip >> 16);
    out[o++] = (uint8_t)(srv_ip >> 8);  out[o++] = (uint8_t)(srv_ip);
    out[o++] = 1U; out[o++] = 4U; out[o++] = 255U; out[o++] = 255U; out[o++] = 255U; out[o++] = 0U;
    out[o++] = 3U; out[o++] = 4U; out[o++] = 10U; out[o++] = 0U; out[o++] = 2U; out[o++] = 2U;
    out[o++] = 6U; out[o++] = 4U; out[o++] = 10U; out[o++] = 0U; out[o++] = 2U; out[o++] = 3U;
    out[o++] = 255U;
}

// ====== test_dhcp_responder ======

static uint32_t observed_dhcp_xid;
static uint32_t dhcp_step;

static void dhcp_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    (void)nic_ptr;
    KNET_ETH_INFO eth;
    KNET_IPV4_INFO ip;
    KNET_UDP_INFO udp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;
    const uint8_t *l3 = frame + eth.PayloadOffset;
    if (!knet_ipv4_parse(l3, eth.PayloadLen, &ip) || ip.Protocol != KNET_IP_PROTO_UDP)
        return;
    const uint8_t *l4 = l3 + ip.HeaderLen;
    if (!knet_udp_parse(l4, ip.PayloadLen, &udp) || udp.DstPort != KNET_DHCP_SERVER_PORT || udp.PayloadLen < 244U)
        return;
    const uint8_t *dhcp = l4 + 8U;
    uint32_t xid = ((uint32_t)dhcp[4] << 24) | ((uint32_t)dhcp[5] << 16) | ((uint32_t)dhcp[6] << 8) | (uint32_t)dhcp[7];
    observed_dhcp_xid = xid;
    uint8_t rep[300];
    if (dhcp_step == 0U) {
        build_dhcp_reply(rep, xid, KNET_DHCP_OFFER, IP4(10, 0, 2, 15), IP4(10, 0, 2, 2));
        push_udp_frame(GW_MAC, IP4(10, 0, 2, 2), IP4(255, 255, 255, 255), 67U, 68U, rep, sizeof(rep));
        dhcp_step = 1U;
    } else if (dhcp_step == 1U) {
        // First inject a spoofed ACK from wrong server IP (must be rejected), then real ACK.
        build_dhcp_reply(rep, xid, KNET_DHCP_ACK, IP4(10, 0, 2, 99), IP4(10, 0, 2, 99));
        push_udp_frame(BAD_MAC, IP4(10, 0, 2, 99), IP4(255, 255, 255, 255), 67U, 68U, rep, sizeof(rep));
        build_dhcp_reply(rep, xid, KNET_DHCP_ACK, IP4(10, 0, 2, 15), IP4(10, 0, 2, 2));
        push_udp_frame(GW_MAC, IP4(10, 0, 2, 2), IP4(255, 255, 255, 255), 67U, 68U, rep, sizeof(rep));
        dhcp_step = 2U;
    }
}

// ====== test_arp_responder ======

static void arp_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    (void)nic_ptr;
    KNET_ETH_INFO eth;
    KNET_ARP_INFO arp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_ARP)
        return;
    if (!knet_arp_parse(frame + eth.PayloadOffset, eth.PayloadLen, &arp) || arp.Opcode != 1U)
        return;
    if (arp.TargetIp == IP4(10, 0, 2, 2) || arp.TargetIp == IP4(10, 0, 2, 3))
        push_arp_frame(2U, GW_MAC, arp.TargetIp, CLIENT_MAC, IP4(10, 0, 2, 15));
}

// ====== test_dns_responder ======

static uint16_t observed_dns_txids[2];
static uint16_t observed_dns_sports[2];
static uint32_t dns_queries_seen;

static void dns_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    arp_on_tx(nic_ptr, frame, len);
    KNET_ETH_INFO eth;
    KNET_IPV4_INFO ip;
    KNET_UDP_INFO udp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;
    const uint8_t *l3 = frame + eth.PayloadOffset;
    if (!knet_ipv4_parse(l3, eth.PayloadLen, &ip) || ip.Protocol != KNET_IP_PROTO_UDP)
        return;
    const uint8_t *l4 = l3 + ip.HeaderLen;
    if (!knet_udp_parse(l4, ip.PayloadLen, &udp) || udp.DstPort != 53U || udp.PayloadLen < 12U)
        return;
    const uint8_t *q = l4 + 8U;
    uint16_t txid = (uint16_t)(((uint16_t)q[0] << 8) | q[1]);
    if (dns_queries_seen < 2U) {
        observed_dns_txids[dns_queries_seen] = txid;
        observed_dns_sports[dns_queries_seen] = udp.SrcPort;
    }
    ++dns_queries_seen;

    uint8_t resp[64];
    memset(resp, 0, sizeof(resp));
    uint32_t qlen = udp.PayloadLen;
    CHECK(qlen + 16U <= sizeof(resp));
    memcpy(resp, q, qlen);
    resp[2] = 0x81U; resp[3] = 0x80U;
    resp[6] = 0x00U; resp[7] = 0x01U;
    uint32_t o = qlen;
    resp[o++] = 0xC0U; resp[o++] = 0x0CU;
    resp[o++] = 0x00U; resp[o++] = 0x01U;
    resp[o++] = 0x00U; resp[o++] = 0x01U;
    resp[o++] = 0x00U; resp[o++] = 0x00U; resp[o++] = 0x00U; resp[o++] = 60U;
    resp[o++] = 0x00U; resp[o++] = 0x04U;

    // First inject a spoofed DNS response from attacker IP 10.0.2.99 (must be ignored).
    resp[o] = 6U; resp[o + 1U] = 6U; resp[o + 2U] = 6U; resp[o + 3U] = 6U;
    push_udp_frame(BAD_MAC, IP4(10, 0, 2, 99), IP4(10, 0, 2, 15), 53U, udp.SrcPort, resp, o + 4U);

    // Then inject the real DNS response from 10.0.2.3:53 -> 93.184.216.34.
    resp[o] = 93U; resp[o + 1U] = 184U; resp[o + 2U] = 216U; resp[o + 3U] = 34U;
    push_udp_frame(GW_MAC, IP4(10, 0, 2, 3), IP4(10, 0, 2, 15), 53U, udp.SrcPort, resp, o + 4U);
}

// ====== test_tcp_responder ======

static uint32_t tcp_peer_seq = 0x70001000U;
static uint32_t last_syn_isn;
static uint16_t last_client_port;
static uint32_t last_client_seq_after_syn;
static uint32_t challenge_acks_seen;
static uint32_t rst_tx_seen;

static void tcp_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    arp_on_tx(nic_ptr, frame, len);
    KNET_ETH_INFO eth;
    KNET_IPV4_INFO ip;
    KNET_TCP_INFO tcp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;
    const uint8_t *l3 = frame + eth.PayloadOffset;
    if (!knet_ipv4_parse(l3, eth.PayloadLen, &ip) || ip.Protocol != KNET_IP_PROTO_TCP)
        return;
    const uint8_t *l4 = l3 + ip.HeaderLen;
    if (!knet_tcp_parse(ip.SrcIp, ip.DstIp, l4, ip.PayloadLen, &tcp))
        return;
    if ((tcp.Flags & KNET_TCP_RST) != 0U) {
        ++rst_tx_seen;
    } else if ((tcp.Flags & KNET_TCP_SYN) != 0U) {
        last_syn_isn = tcp.Seq;
        last_client_port = tcp.SrcPort;
        last_client_seq_after_syn = tcp.Seq + 1U;
        push_tcp_frame(
            GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
            tcp_peer_seq, tcp.Seq + 1U, KNET_TCP_SYN | KNET_TCP_ACK, NULL, 0U
        );
    } else if (tcp.PayloadLen > 0U) {
        push_tcp_frame(
            GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
            tcp_peer_seq + 1U, tcp.Seq + tcp.PayloadLen, KNET_TCP_ACK, NULL, 0U
        );
    } else if ((tcp.Flags & KNET_TCP_ACK) != 0U && !(tcp.Flags & KNET_TCP_FIN)) {
        ++challenge_acks_seen;
    }
}

static int concurrent_wait_ok;

static void concurrent_on_wait(void *nic_ptr)
{
    (void)nic_ptr;
    // Lock MUST be released during WaitEvent: another caller (info + background try_poll) must succeed immediately.
    KERNEL_NET_INFO live_info = {0};
    CHECK(kernel_net_info(&live_info) && live_info.Present == 1U);
    const uint8_t wake_pay[] = "WAKE";
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        tcp_peer_seq + 1U, last_client_seq_after_syn, KNET_TCP_PSH | KNET_TCP_ACK, wake_pay, 4U
    );
    kernel_net_try_poll();
    concurrent_wait_ok = 1;
}

// ====== test_pipelined_tcp_responder ======

static uint32_t pipe_bytes_received;
static uint32_t pipe_segs_before_ack;
static uint32_t pipe_ack_seq;
static uint16_t pipe_client_port;
static int      pipe_ack_pending;

static void pipe_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    arp_on_tx(nic_ptr, frame, len);
    KNET_ETH_INFO eth;
    KNET_IPV4_INFO ip;
    KNET_TCP_INFO tcp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;
    const uint8_t *l3 = frame + eth.PayloadOffset;
    if (!knet_ipv4_parse(l3, eth.PayloadLen, &ip) || ip.Protocol != KNET_IP_PROTO_TCP)
        return;
    const uint8_t *l4 = l3 + ip.HeaderLen;
    if (!knet_tcp_parse(ip.SrcIp, ip.DstIp, l4, ip.PayloadLen, &tcp))
        return;
    if ((tcp.Flags & KNET_TCP_SYN) != 0U) {
        pipe_client_port = tcp.SrcPort;
        push_tcp_frame(
            GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
            tcp_peer_seq, tcp.Seq + 1U, KNET_TCP_SYN | KNET_TCP_ACK, NULL, 0U
        );
    } else if (tcp.PayloadLen > 0U) {
        pipe_bytes_received += tcp.PayloadLen;
        ++pipe_segs_before_ack;
        pipe_ack_seq = tcp.Seq + tcp.PayloadLen;
        if (pipe_bytes_received >= 4000U)
            pipe_ack_pending = 1;
    }
}

static void pipe_on_wait(void *nic_ptr)
{
    (void)nic_ptr;
    if (pipe_ack_pending) {
        pipe_ack_pending = 0;
        push_tcp_frame(
            GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, pipe_client_port,
            tcp_peer_seq + 1U, pipe_ack_seq, KNET_TCP_ACK, NULL, 0U
        );
    }
}

// ====== main ======

// ====== fast_retx_on_tx ======

static uint32_t fast_retx_dropped_seq;
static uint32_t fast_retx_seen;
static uint32_t fast_retx_data_tx;
static uint32_t fast_retx_peer_seq = 0x50000000U;

static void fast_retx_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    (void)nic_ptr;
    KNET_ETH_INFO eth;
    KNET_IPV4_INFO ip;
    KNET_TCP_INFO tcp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;
    if (!knet_ipv4_parse(frame + eth.PayloadOffset, eth.PayloadLen, &ip) || ip.Protocol != KNET_IP_PROTO_TCP)
        return;
    const uint8_t *l4 = frame + eth.PayloadOffset + ip.HeaderLen;
    if (!knet_tcp_parse(ip.SrcIp, ip.DstIp, l4, ip.PayloadLen, &tcp))
        return;
    if ((tcp.Flags & KNET_TCP_SYN) != 0U) {
        fast_retx_peer_seq += 0x10000U;
        last_client_port = tcp.SrcPort;
        last_client_seq_after_syn = tcp.Seq + 1U;
        push_tcp_frame_wnd(
            GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
            fast_retx_peer_seq, tcp.Seq + 1U, KNET_TCP_SYN | KNET_TCP_ACK, 4096U, NULL, 0U
        );
        return;
    }
    if (tcp.PayloadLen > 0U) {
        ++fast_retx_data_tx;
        if (fast_retx_data_tx == 1U) {
            // Drop first segment to trigger out-of-order dup-ACKs on segment #2.
            fast_retx_dropped_seq = tcp.Seq;
            return;
        }
        if (fast_retx_data_tx == 2U) {
            // Send 3 duplicate ACKs for fast_retx_dropped_seq.
            for (uint32_t d = 0; d < 3U; ++d) {
                push_tcp_frame_wnd(
                    GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
                    fast_retx_peer_seq + 1U, fast_retx_dropped_seq, KNET_TCP_ACK, 4096U, NULL, 0U
                );
            }
            return;
        }
        if (tcp.Seq == fast_retx_dropped_seq) {
            ++fast_retx_seen;
            push_tcp_frame_wnd(
                GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
                fast_retx_peer_seq + 1U, fast_retx_dropped_seq + 2800U, KNET_TCP_ACK, 4096U, NULL, 0U
            );
        }
    }
}

// ====== zwnd_on_tx ======

static uint32_t zwnd_probe_len;
static uint32_t zwnd_total_acked;
static uint32_t zwnd_peer_seq = 0x60000000U;

static void zwnd_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    (void)nic_ptr;
    KNET_ETH_INFO eth;
    KNET_IPV4_INFO ip;
    KNET_TCP_INFO tcp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;
    if (!knet_ipv4_parse(frame + eth.PayloadOffset, eth.PayloadLen, &ip) || ip.Protocol != KNET_IP_PROTO_TCP)
        return;
    const uint8_t *l4 = frame + eth.PayloadOffset + ip.HeaderLen;
    if (!knet_tcp_parse(ip.SrcIp, ip.DstIp, l4, ip.PayloadLen, &tcp))
        return;
    if ((tcp.Flags & KNET_TCP_SYN) != 0U) {
        zwnd_peer_seq += 0x10000U;
        last_client_port = tcp.SrcPort;
        last_client_seq_after_syn = tcp.Seq + 1U;
        push_tcp_frame_wnd(
            GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
            zwnd_peer_seq, tcp.Seq + 1U, KNET_TCP_SYN | KNET_TCP_ACK, 4096U, NULL, 0U
        );
        return;
    }
    if (tcp.PayloadLen > 0U) {
        if (zwnd_probe_len == 0U) {
            zwnd_probe_len = tcp.PayloadLen;
            // Reopen peer window to 4096 bytes after receiving the 1-byte probe.
            push_tcp_frame_wnd(
                GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
                zwnd_peer_seq + 1U, tcp.Seq + tcp.PayloadLen, KNET_TCP_ACK, 4096U, NULL, 0U
            );
            zwnd_total_acked += tcp.PayloadLen;
        } else {
            push_tcp_frame_wnd(
                GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
                zwnd_peer_seq + 1U, tcp.Seq + tcp.PayloadLen, KNET_TCP_ACK, 4096U, NULL, 0U
            );
            zwnd_total_acked += tcp.PayloadLen;
        }
    }
}

// ====== server_on_tx ======

static uint32_t srv_synack_seen;
static uint32_t srv_synack_seq;
static uint32_t srv_synack_ack;
static uint32_t srv_fin_seen;
static uint32_t srv_fin_seq;
static uint32_t srv_rst_seen;
static uint32_t srv_pure_ack_seen;
static uint8_t  srv_tx_buf[64];
static uint32_t srv_tx_len;
static uint32_t srv_cli_next_seq;

static void server_on_tx(void *nic_ptr, const uint8_t *frame, uint32_t len)
{
    (void)nic_ptr;
    KNET_ETH_INFO eth;
    KNET_IPV4_INFO ip;
    KNET_TCP_INFO tcp;
    if (!knet_eth_parse(frame, len, &eth) || eth.EtherType != KNET_ETHERTYPE_IPV4)
        return;
    if (!knet_ipv4_parse(frame + eth.PayloadOffset, eth.PayloadLen, &ip) || ip.Protocol != KNET_IP_PROTO_TCP)
        return;
    const uint8_t *l4 = frame + eth.PayloadOffset + ip.HeaderLen;
    if (!knet_tcp_parse(ip.SrcIp, ip.DstIp, l4, ip.PayloadLen, &tcp))
        return;
    if ((tcp.Flags & (KNET_TCP_SYN | KNET_TCP_ACK)) == (KNET_TCP_SYN | KNET_TCP_ACK)) {
        ++srv_synack_seen;
        srv_synack_seq = tcp.Seq;
        srv_synack_ack = tcp.Ack;
        return;
    }
    if ((tcp.Flags & KNET_TCP_RST) != 0U) {
        ++srv_rst_seen;
        return;
    }
    if ((tcp.Flags & KNET_TCP_FIN) != 0U) {
        ++srv_fin_seen;
        srv_fin_seq = tcp.Seq;
        return;
    }
    if (tcp.PayloadLen > 0U) {
        uint32_t take = tcp.PayloadLen;
        if (srv_tx_len + take > sizeof(srv_tx_buf))
            take = (uint32_t)sizeof(srv_tx_buf) - srv_tx_len;
        if (take > 0U) {
            memcpy(srv_tx_buf + srv_tx_len, l4 + tcp.HeaderLen, take);
            srv_tx_len += take;
        }
        push_tcp_frame(
            GW_MAC, ip.DstIp, ip.SrcIp, tcp.DstPort, tcp.SrcPort,
            srv_cli_next_seq, tcp.Seq + tcp.PayloadLen, KNET_TCP_ACK, NULL, 0U
        );
        return;
    }
    if (tcp.Flags == KNET_TCP_ACK)
        ++srv_pure_ack_seen;
}

int main(void)
{
    CHECK(kernel_heap_init(&test_heap, heap_arena, 160U));

    memset(&mock_nic, 0, sizeof(mock_nic));
    memset(&mock_dev, 0, sizeof(mock_dev));
    memcpy(mock_dev.Mac, CLIENT_MAC, 6);
    mock_dev.Ops = &mock_ops;
    mock_dev.Context = &mock_nic;

    // 1. DHCP with CSPRNG XID and spoofed ACK rejection.
    mock_nic.OnTx = dhcp_on_tx;
    CHECK(kernel_net_start(&test_heap, &mock_dev, NULL));
    KERNEL_NET_INFO info;
    CHECK(kernel_net_info(&info));
    CHECK(info.Configured == 1U);
    CHECK(info.Ip == IP4(10, 0, 2, 15));
    CHECK(info.Gateway == IP4(10, 0, 2, 2));
    CHECK(info.Dns == IP4(10, 0, 2, 3));
    uint32_t old_predictable_xid = 0x564F4944U ^ ((uint32_t)CLIENT_MAC[4] << 8) ^ CLIENT_MAC[5];
    CHECK(observed_dhcp_xid != old_predictable_xid && observed_dhcp_xid != 0U);

    // 2. Anti-ARP poisoning: unsolicited ARP reply & IPv4 src must NOT poison gateway MAC.
    mock_nic.OnTx = NULL;
    push_arp_frame(2U, BAD_MAC, IP4(10, 0, 2, 2), CLIENT_MAC, IP4(10, 0, 2, 15));
    const uint8_t dummy[4] = {1, 2, 3, 4};
    push_udp_frame(BAD_MAC, IP4(10, 0, 2, 2), IP4(10, 0, 2, 15), 9999U, 9999U, dummy, sizeof(dummy));
    kernel_net_poll();

    mock_nic.OnTx = arp_on_tx;
    uint8_t resolved_mac[6] = {0};
    CHECK(kernel_net_arp_resolve(IP4(10, 0, 2, 2), resolved_mac, 100U) == KERNEL_NET_OK);
    CHECK(memcmp(resolved_mac, GW_MAC, 6) == 0);

    // 3. DNS source IP filtering + non-predictable TXID / ephemeral port.
    mock_nic.OnTx = dns_on_tx;
    uint32_t dns_ip1 = 0U, dns_ip2 = 0U;
    CHECK(kernel_net_dns_resolve("example.com", 11U, &dns_ip1, 100U) == KERNEL_NET_OK);
    CHECK(dns_ip1 == IP4(93, 184, 216, 34));
    CHECK(kernel_net_dns_resolve("example.com", 11U, &dns_ip2, 100U) == KERNEL_NET_OK);
    CHECK(dns_ip2 == IP4(93, 184, 216, 34));
    CHECK(observed_dns_txids[0] != 0x4201U);
    CHECK(observed_dns_txids[1] != (uint16_t)(observed_dns_txids[0] + 1U));
    CHECK(observed_dns_sports[1] != (uint16_t)(observed_dns_sports[0] + 1U));

    // 4. TCP PID ownership isolation + process-exit cleanup + no heap leak.
    KERNEL_HEAP_STATS before_tcp = kernel_heap_stats(&test_heap);
    KERNEL_HEAP_STATS after_cleanup = {0};
    mock_nic.OnTx = tcp_on_tx;
    int h1 = kernel_net_tcp_open(10ULL, IP4(93, 184, 216, 34), 80U, 100U);
    CHECK(h1 >= 1);
    CHECK(last_syn_isn != (0x10000000U + 64000U));

    // Foreign PID 20 must be denied send, recv, and close on PID 10's socket.
    const uint8_t msg[] = "GET / HTTP/1.0\r\n\r\n";
    uint8_t rx_buf[64] = {0};
    CHECK(kernel_net_tcp_send(20ULL, h1, msg, (uint32_t)(sizeof(msg) - 1U), 100U) == KERNEL_NET_ERR_PARAM);
    CHECK(kernel_net_tcp_recv(20ULL, h1, rx_buf, sizeof(rx_buf), 100U) == KERNEL_NET_ERR_PARAM);
    CHECK(kernel_net_tcp_close(20ULL, h1) == KERNEL_NET_ERR_PARAM);
    CHECK(kernel_net_tcp_open(0ULL, IP4(93, 184, 216, 34), 80U, 100U) == KERNEL_NET_ERR_PARAM);

    // Owner PID 10 still works normally.
    CHECK(kernel_net_tcp_send(10ULL, h1, msg, (uint32_t)(sizeof(msg) - 1U), 100U) == (int)(sizeof(msg) - 1U));

    // 5. TCP RST RFC 5961 §3.2: out-of-window dropped, in-window triggers challenge ACK, exact closes.
    uint32_t expected_rcv_nxt = tcp_peer_seq + 1U;
    uint32_t acks_before = challenge_acks_seen;
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        expected_rcv_nxt + 20000U, last_client_seq_after_syn, KNET_TCP_RST, NULL, 0U
    );
    kernel_net_poll();
    CHECK(challenge_acks_seen == acks_before);

    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        expected_rcv_nxt + 10U, last_client_seq_after_syn, KNET_TCP_RST, NULL, 0U
    );
    kernel_net_poll();
    CHECK(challenge_acks_seen == acks_before + 1U);

    // Connection must still receive payload after spoofed RSTs.
    const uint8_t reply_pay[] = "OK";
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        expected_rcv_nxt, last_client_seq_after_syn, KNET_TCP_PSH | KNET_TCP_ACK, reply_pay, 2U
    );
    CHECK(kernel_net_tcp_recv(10ULL, h1, rx_buf, sizeof(rx_buf), 100U) == 2);
    CHECK(rx_buf[0] == 'O' && rx_buf[1] == 'K');

    // Exact-match RST closes peer side cleanly (recv returns 0 EOF).
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        expected_rcv_nxt + 2U, last_client_seq_after_syn, KNET_TCP_RST, NULL, 0U
    );
    CHECK(kernel_net_tcp_recv(10ULL, h1, rx_buf, sizeof(rx_buf), 100U) == 0);

    // Process exit cleanup releases owned sockets and heap memory with zero leaks.
    kernel_net_close_owned(10ULL);
    after_cleanup = kernel_heap_stats(&test_heap);
    CHECK(after_cleanup.FreePages == before_tcp.FreePages);
    CHECK(after_cleanup.Objects == before_tcp.Objects);
    CHECK(mock_nic.TxWithIrqEnabled > 0U);

    // 6. Pipelined TCP TX (3 segments in flight before single cumulative ACK) + WaitEvent IRQ path.
    mock_nic.OnTx = pipe_on_tx;
    mock_nic.OnWait = pipe_on_wait;
    mock_nic.WaitEvents = 0U;
    pipe_bytes_received = 0U;
    pipe_segs_before_ack = 0U;
    pipe_ack_pending = 0;
    int hpipe = kernel_net_tcp_open(55ULL, IP4(93, 184, 216, 34), 80U, 100U);
    CHECK(hpipe >= 1);
    static uint8_t big_payload[4000];
    memset(big_payload, 0x5A, sizeof(big_payload));
    CHECK(kernel_net_tcp_send(55ULL, hpipe, big_payload, sizeof(big_payload), 100U) == 4000);
    CHECK(pipe_segs_before_ack == 3U);
    CHECK(mock_nic.WaitEvents >= 1U);
    kernel_net_close_owned(55ULL);
    mock_nic.OnWait = NULL;

    // 7. Dynamic TCP table growth beyond old fixed 32-slot limit + clean release.
    mock_nic.OnTx = tcp_on_tx;
    int handles[40];
    for (uint32_t i = 0; i < 40U; ++i) {
        handles[i] = kernel_net_tcp_open(77ULL, IP4(93, 184, 216, 34), 80U, 100U);
        CHECK(handles[i] >= 1);
    }
    CHECK(handles[39] > 32);
    KERNEL_HEAP_STATS with_40 = kernel_heap_stats(&test_heap);
    kernel_net_close_owned(77ULL);
    KERNEL_HEAP_STATS after_40 = kernel_heap_stats(&test_heap);
    CHECK(after_40.Objects == with_40.Objects - 40U);

    // 8. Lock released during WaitEvent + background kernel_net_try_poll + dup-ACK + RST on unread close.
    mock_nic.OnTx = tcp_on_tx;
    int hconc = kernel_net_tcp_open(88ULL, IP4(93, 184, 216, 34), 80U, 100U);
    CHECK(hconc >= 1);

    // Out-of-order segment must trigger immediate dup-ACK.
    uint32_t dup_before = challenge_acks_seen;
    const uint8_t ooo[] = "OOO";
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        tcp_peer_seq + 101U, last_client_seq_after_syn, KNET_TCP_PSH | KNET_TCP_ACK, ooo, 3U
    );
    kernel_net_try_poll();
    CHECK(challenge_acks_seen == dup_before + 1U);

    // Blocking recv releases lock during WaitEvent so concurrent info + try_poll succeed without ERR_IO.
    concurrent_wait_ok = 0;
    mock_nic.OnWait = concurrent_on_wait;
    uint8_t wake_buf[8] = {0};
    CHECK(kernel_net_tcp_recv(88ULL, hconc, wake_buf, sizeof(wake_buf), 100U) == 4);
    CHECK(concurrent_wait_ok == 1);
    CHECK(memcmp(wake_buf, "WAKE", 4) == 0);
    mock_nic.OnWait = NULL;

    // Closing with unread RX data must emit RST (RFC 2525 §2.17).
    const uint8_t unread[] = "UNREAD";
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        tcp_peer_seq + 5U, last_client_seq_after_syn, KNET_TCP_PSH | KNET_TCP_ACK, unread, 6U
    );
    kernel_net_try_poll();
    uint32_t rst_before = rst_tx_seen;
    CHECK(kernel_net_tcp_close(88ULL, hconc) == KERNEL_NET_OK);
    CHECK(rst_tx_seen == rst_before + 1U);

    // 9. Out-of-order RX reassembly + partial overlap + out-of-order FIN + zero heap leak.
    KERNEL_HEAP_STATS before_ooo = kernel_heap_stats(&test_heap);
    mock_nic.OnTx = tcp_on_tx;
    int hooo = kernel_net_tcp_open(99ULL, IP4(93, 184, 216, 34), 80U, 100U);
    CHECK(hooo >= 1);
    uint32_t ooo_base = tcp_peer_seq + 1U;
    // Deliver seg #2 ("WORLD") and seg #3 ("!END"+FIN) before seg #1, plus overlapping "LO" at +3.
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        ooo_base + 5U, last_client_seq_after_syn, KNET_TCP_PSH | KNET_TCP_ACK, (const uint8_t *)"WORLD", 5U
    );
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        ooo_base + 10U, last_client_seq_after_syn, KNET_TCP_FIN | KNET_TCP_ACK, (const uint8_t *)"!END", 4U
    );
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        ooo_base + 3U, last_client_seq_after_syn, KNET_TCP_ACK, (const uint8_t *)"LOW", 3U
    );
    kernel_net_poll();
    // Now deliver missing head ("HEL") -> full stream reassembles and OOO FIN closes peer side.
    push_tcp_frame(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        ooo_base, last_client_seq_after_syn, KNET_TCP_PSH | KNET_TCP_ACK, (const uint8_t *)"HEL", 3U
    );
    uint8_t reassembled[32] = {0};
    CHECK(kernel_net_tcp_recv(99ULL, hooo, reassembled, sizeof(reassembled), 100U) == 14);
    CHECK(memcmp(reassembled, "HELLOWORLD!END", 14) == 0);
    // Peer FIN was delivered out-of-order and must now yield clean EOF (0).
    CHECK(kernel_net_tcp_recv(99ULL, hooo, reassembled, sizeof(reassembled), 100U) == 0);
    CHECK(kernel_net_tcp_close(99ULL, hooo) == KERNEL_NET_OK);
    KERNEL_HEAP_STATS after_ooo = kernel_heap_stats(&test_heap);
    CHECK(after_ooo.FreePages == before_ooo.FreePages);
    CHECK(after_ooo.Objects == before_ooo.Objects);

    // 10. RFC 5681 Fast Retransmit on 3 duplicate ACKs.
    mock_nic.OnTx = fast_retx_on_tx;
    fast_retx_dropped_seq = 0U;
    fast_retx_seen = 0U;
    fast_retx_data_tx = 0U;
    int hfr = kernel_net_tcp_open(101ULL, IP4(93, 184, 216, 34), 80U, 100U);
    CHECK(hfr >= 1);
    static uint8_t fr_payload[2800];
    memset(fr_payload, 0x3C, sizeof(fr_payload));
    CHECK(kernel_net_tcp_send(101ULL, hfr, fr_payload, sizeof(fr_payload), 100U) == 2800);
    CHECK(fast_retx_seen == 1U);
    kernel_net_close_owned(101ULL);

    // 11. Zero-window probe (1 byte only) followed by window reopen.
    mock_nic.OnTx = zwnd_on_tx;
    zwnd_probe_len = 0U;
    zwnd_total_acked = 0U;
    int hzw = kernel_net_tcp_open(102ULL, IP4(93, 184, 216, 34), 80U, 100U);
    CHECK(hzw >= 1);
    // Peer shrinks window to 0 before client sends.
    push_tcp_frame_wnd(
        GW_MAC, IP4(93, 184, 216, 34), IP4(10, 0, 2, 15), 80U, last_client_port,
        zwnd_peer_seq + 1U, last_client_seq_after_syn, KNET_TCP_ACK, 0U, NULL, 0U
    );
    kernel_net_poll();
    CHECK(kernel_net_tcp_send(102ULL, hzw, (const uint8_t *)"ABCDEF", 6U, 100U) == 6);
    CHECK(zwnd_probe_len == 1U);
    CHECK(zwnd_total_acked == 6U);
    kernel_net_close_owned(102ULL);

    // 12. TCP server listen + 3-way handshake + accept + bidirectional recv/send.
    KERNEL_HEAP_STATS before_srv = kernel_heap_stats(&test_heap);
    mock_nic.OnTx = server_on_tx;
    srv_synack_seen = 0U;
    srv_fin_seen = 0U;
    srv_rst_seen = 0U;
    srv_pure_ack_seen = 0U;
    srv_tx_len = 0U;
    memset(srv_tx_buf, 0, sizeof(srv_tx_buf));

    CHECK(kernel_net_tcp_listen(200ULL, 0U) == KERNEL_NET_ERR_PARAM);
    int hl = kernel_net_tcp_listen(200ULL, 8080U);
    CHECK(hl >= 1);
    CHECK(kernel_net_tcp_listen(201ULL, 8080U) == KERNEL_NET_ERR_FULL);

    const uint32_t cli_ip = IP4(10, 0, 2, 50);
    const uint16_t cli_port = 40001U;
    const uint32_t cli_isn = 50000U;
    push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), cli_port, 8080U, cli_isn, 0U, KNET_TCP_SYN, NULL, 0U);
    kernel_net_poll();
    CHECK(srv_synack_seen == 1U);
    CHECK(srv_synack_ack == cli_isn + 1U);

    // Complete 3-way handshake with piggybacked client payload.
    const uint8_t cli_msg[] = "HELLO_SRV";
    srv_cli_next_seq = cli_isn + 1U + 9U;
    push_tcp_frame(
        GW_MAC, cli_ip, IP4(10, 0, 2, 15), cli_port, 8080U,
        cli_isn + 1U, srv_synack_seq + 1U, KNET_TCP_PSH | KNET_TCP_ACK, cli_msg, 9U
    );
    uint32_t peer_ip = 0U;
    uint16_t peer_port = 0U;
    int hc = kernel_net_tcp_accept(200ULL, hl, 100U, &peer_ip, &peer_port);
    CHECK(hc >= 1);
    CHECK(peer_ip == cli_ip);
    CHECK(peer_port == cli_port);

    uint8_t srv_rx[32] = {0};
    CHECK(kernel_net_tcp_recv(200ULL, hc, srv_rx, sizeof(srv_rx), 100U) == 9);
    CHECK(memcmp(srv_rx, "HELLO_SRV", 9) == 0);
    CHECK(kernel_net_tcp_send(200ULL, hc, (const uint8_t *)"WORLD_CLI", 9U, 100U) == 9);
    CHECK(srv_tx_len == 9U);
    CHECK(memcmp(srv_tx_buf, "WORLD_CLI", 9) == 0);

    // 13. TIME_WAIT on clean close: retransmitted peer FIN receives ACK, then slot reaps.
    CHECK(kernel_net_tcp_close(200ULL, hc) == KERNEL_NET_OK);
    CHECK(srv_fin_seen >= 1U);
    uint32_t acks_before_fin = srv_pure_ack_seen;
    push_tcp_frame(
        GW_MAC, cli_ip, IP4(10, 0, 2, 15), cli_port, 8080U,
        srv_cli_next_seq, srv_fin_seq + 1U, KNET_TCP_FIN | KNET_TCP_ACK, NULL, 0U
    );
    kernel_net_poll();
    CHECK(srv_pure_ack_seen == acks_before_fin + 1U);

    // Expire TIME_WAIT after fallback poll threshold (64 polls without clock).
    for (uint32_t p = 0U; p < 70U; ++p)
        kernel_net_poll();
    acks_before_fin = srv_pure_ack_seen;
    push_tcp_frame(
        GW_MAC, cli_ip, IP4(10, 0, 2, 15), cli_port, 8080U,
        srv_cli_next_seq, srv_fin_seq + 1U, KNET_TCP_FIN | KNET_TCP_ACK, NULL, 0U
    );
    kernel_net_poll();
    CHECK(srv_pure_ack_seen == acks_before_fin);

    // 14. Closing listener resets and frees pending unaccepted SYN_RCVD children with zero leaks.
    push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), 40002U, 8080U, 60000U, 0U, KNET_TCP_SYN, NULL, 0U);
    push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), 40003U, 8080U, 70000U, 0U, KNET_TCP_SYN, NULL, 0U);
    kernel_net_poll();
    uint32_t rsts_before_close = srv_rst_seen;
    CHECK(kernel_net_tcp_close(200ULL, hl) == KERNEL_NET_OK);
    CHECK(srv_rst_seen == rsts_before_close + 2U);
    KERNEL_HEAP_STATS after_srv = kernel_heap_stats(&test_heap);
    CHECK(after_srv.FreePages == before_srv.FreePages);
    CHECK(after_srv.Objects == before_srv.Objects);

    // 15. Per-PID TCP socket quota (64/PID) prevents local DoS without blocking other PIDs.
    KERNEL_HEAP_STATS before_quota = kernel_heap_stats(&test_heap);
    for (uint16_t i = 0U; i < 64U; ++i)
        CHECK(kernel_net_tcp_listen(300ULL, (uint16_t)(9000U + i)) >= 1);
    CHECK(kernel_net_tcp_listen(300ULL, 9064U) == KERNEL_NET_ERR_FULL);
    CHECK(kernel_net_tcp_open(300ULL, IP4(93, 184, 216, 34), 80U, 100U) == KERNEL_NET_ERR_FULL);
    CHECK(kernel_net_tcp_listen(301ULL, 9064U) >= 1);
    kernel_net_close_owned(300ULL);
    kernel_net_close_owned(301ULL);
    KERNEL_HEAP_STATS after_quota = kernel_heap_stats(&test_heap);
    // Table may have grown from 64 to 128 entries; object count must return to baseline.
    CHECK(after_quota.Objects == before_quota.Objects);

    // 16. D-004: Cryptographic SYN cookies under backlog saturation + Challenge ACK / ICMP rate-limits.
    int hl2 = kernel_net_tcp_listen(400ULL, 8081U);
    CHECK(hl2 >= 1);
    for (uint16_t i = 0U; i < 8U; ++i) {
        push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), (uint16_t)(41000U + i), 8081U,
            80000U + (uint32_t)i * 100U, 0U, KNET_TCP_SYN, NULL, 0U);
    }
    kernel_net_poll();
    // 9th SYN overflows the 8-slot backlog -> stateless cryptographic SYN cookie SYN|ACK.
    uint32_t synacks_before = srv_synack_seen;
    push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), 41999U, 8081U, 99000U, 0U, KNET_TCP_SYN, NULL, 0U);
    kernel_net_poll();
    CHECK(srv_synack_seen == synacks_before + 1U);
    uint32_t cookie_isn = srv_synack_seq;
    // Forged ACK with wrong cookie must NOT establish a connection.
    push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), 41999U, 8081U, 99001U, (cookie_isn ^ 1U) + 1U, KNET_TCP_ACK, NULL, 0U);
    kernel_net_poll();
    CHECK(kernel_net_tcp_accept(400ULL, hl2, 1U, NULL, NULL) == KERNEL_NET_ERR_TIMEOUT);
    // Genuine ACK with valid cookie establishes and is accepted immediately.
    push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), 41999U, 8081U, 99001U, cookie_isn + 1U, KNET_TCP_ACK, NULL, 0U);
    kernel_net_poll();
    uint32_t c_ip = 0U;
    uint16_t c_port = 0U;
    int hc2 = kernel_net_tcp_accept(400ULL, hl2, 10U, &c_ip, &c_port);
    CHECK(hc2 >= 1 && c_ip == cli_ip && c_port == 41999U);

    // Challenge ACK rate-limit (RFC 5961 §10): capped at 100 per window.
    uint32_t cacks_before = srv_pure_ack_seen;
    for (uint32_t r = 0U; r < 120U; ++r) {
        push_tcp_frame(GW_MAC, cli_ip, IP4(10, 0, 2, 15), 41999U, 8081U, 99002U + (r & 7U), cookie_isn + 1U, KNET_TCP_RST, NULL, 0U);
        kernel_net_poll();
    }
    CHECK((srv_pure_ack_seen - cacks_before) <= 100U);
    CHECK(kernel_net_tcp_close(400ULL, hc2) == KERNEL_NET_OK);
    CHECK(kernel_net_tcp_close(400ULL, hl2) == KERNEL_NET_OK);

    printf("PASS net_host\n");
    return 0;
}
