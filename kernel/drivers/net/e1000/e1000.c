#include "e1000.h"

// ====== e1000_elapsed_private ======

static uint32_t e1000_elapsed_private(const E1000_TRANSPORT *t, uint32_t start, uint32_t now)
{
    return (now - start) & t->ClockMask;
}

// ====== e1000_ticks_for_ms_private ======

static uint32_t e1000_ticks_for_ms_private(const E1000_TRANSPORT *t, uint32_t ms)
{
    if (!t->ClockHz)
        return ms * 1000U;
    uint64_t ticks = ((uint64_t)ms * (uint64_t)t->ClockHz) / 1000ULL;
    uint32_t max_safe = t->ClockMask / 2U;
    if (ticks == 0ULL)
        ticks = 1ULL;
    if (ticks >= max_safe)
        ticks = max_safe - 1U;
    return (uint32_t)ticks;
}

// ====== e1000_delay_ms_private ======

static void e1000_delay_ms_private(const E1000_TRANSPORT *t, uint32_t ms)
{
    if (!t->ClockRead || !t->ClockHz)
        return;
    uint32_t start = 0U;
    uint32_t now = 0U;
    uint32_t limit = e1000_ticks_for_ms_private(t, ms);
    if (!t->ClockRead(t->Context, &start))
        return;
    for (uint32_t spin = 0; spin < 2000000U; ++spin) {
        if (!t->ClockRead(t->Context, &now))
            break;
        if (e1000_elapsed_private(t, start, now) >= limit)
            break;
    }
}

// ====== e1000_virt_to_phys_private ======

static int e1000_virt_to_phys_private(
    const E1000_TRANSPORT *t,
    const uint8_t *base_virt,
    uint64_t base_phys_fallback,
    const void *ptr,
    uint64_t *phys_out
)
{
    if (!ptr || !phys_out)
        return 0;
    if (t->VirtToPhys)
        return t->VirtToPhys(t->Context, (uintptr_t)ptr, phys_out);
    uint64_t off = (uint64_t)((const uint8_t *)ptr - base_virt);
    *phys_out = base_phys_fallback + off;
    return 1;
}

// ====== e1000_mac_valid_private ======

static int e1000_mac_valid_private(const uint8_t mac[6])
{
    int all_zero = 1;
    int all_ff = 1;
    for (uint32_t i = 0; i < 6U; ++i) {
        if (mac[i] != 0x00U)
            all_zero = 0;
        if (mac[i] != 0xFFU)
            all_ff = 0;
    }
    return !all_zero && !all_ff && (mac[0] & 1U) == 0U;
}

// ====== e1000_read_eeprom_private ======

// Intel 8254x SDM §13.4.4 / 82574 Datasheet §10.2.2.6: EERD word read.
static int e1000_read_eeprom_private(const E1000_TRANSPORT *t, uint8_t addr, uint16_t *word_out)
{
    uint32_t addr_shift = t->IsE1000e ? 2U : 8U;
    uint32_t done_bit = t->IsE1000e ? (1U << 1) : (1U << 4);
    uint32_t cmd = 1U | ((uint32_t)addr << addr_shift);
    if (!t->Write32(t->Context, E1000_REG_EERD, cmd))
        return 0;

    uint32_t start = 0U;
    uint32_t now = 0U;
    int has_clock = t->ClockRead && t->ClockRead(t->Context, &start);
    uint32_t limit = e1000_ticks_for_ms_private(t, 20U);

    for (uint32_t spin = 0; spin < 100000U; ++spin) {
        uint32_t val = 0U;
        if (!t->Read32(t->Context, E1000_REG_EERD, &val))
            return 0;
        if ((val & done_bit) != 0U) {
            *word_out = (uint16_t)(val >> 16);
            return 1;
        }
        if (has_clock && t->ClockRead(t->Context, &now) &&
            e1000_elapsed_private(t, start, now) >= limit)
            break;
    }
    return 0;
}

// ====== e1000_read_mac_private ======

static int e1000_read_mac_private(const E1000_TRANSPORT *t, uint8_t mac_out[6])
{
    uint32_t ral = 0U;
    uint32_t rah = 0U;
    if (t->Read32(t->Context, E1000_REG_RAL0, &ral) &&
        t->Read32(t->Context, E1000_REG_RAH0, &rah) &&
        (rah & E1000_RAH_AV) != 0U) {
        mac_out[0] = (uint8_t)(ral & 0xFFU);
        mac_out[1] = (uint8_t)((ral >> 8) & 0xFFU);
        mac_out[2] = (uint8_t)((ral >> 16) & 0xFFU);
        mac_out[3] = (uint8_t)((ral >> 24) & 0xFFU);
        mac_out[4] = (uint8_t)(rah & 0xFFU);
        mac_out[5] = (uint8_t)((rah >> 8) & 0xFFU);
        if (e1000_mac_valid_private(mac_out))
            return 1;
    }

    uint16_t w0 = 0U;
    uint16_t w1 = 0U;
    uint16_t w2 = 0U;
    if (!e1000_read_eeprom_private(t, 0U, &w0) ||
        !e1000_read_eeprom_private(t, 1U, &w1) ||
        !e1000_read_eeprom_private(t, 2U, &w2))
        return 0;

    mac_out[0] = (uint8_t)(w0 & 0xFFU);
    mac_out[1] = (uint8_t)(w0 >> 8);
    mac_out[2] = (uint8_t)(w1 & 0xFFU);
    mac_out[3] = (uint8_t)(w1 >> 8);
    mac_out[4] = (uint8_t)(w2 & 0xFFU);
    mac_out[5] = (uint8_t)(w2 >> 8);
    if (!e1000_mac_valid_private(mac_out))
        return 0;

    ral = (uint32_t)mac_out[0]
        | ((uint32_t)mac_out[1] << 8)
        | ((uint32_t)mac_out[2] << 16)
        | ((uint32_t)mac_out[3] << 24);
    rah = (uint32_t)mac_out[4]
        | ((uint32_t)mac_out[5] << 8)
        | E1000_RAH_AV;
    return t->Write32(t->Context, E1000_REG_RAL0, ral) &&
        t->Write32(t->Context, E1000_REG_RAH0, rah);
}

// ====== e1000_send_frame_private ======

static int e1000_send_frame_private(void *context, const uint8_t *frame, uint32_t length)
{
    E1000_DEVICE *dev = (E1000_DEVICE *)context;
    if (!dev || !dev->Ready || !frame || length < KERNEL_NET_ETH_HEADER_BYTES ||
        length > KERNEL_NET_MAX_FRAME_BYTES)
        return KERNEL_NET_ERR_PARAM;

    const E1000_TRANSPORT *t = &dev->Transport;
    uint32_t idx = dev->TxTail;
    volatile E1000_TX_DESC *desc = &dev->TxRing[idx];

    uint32_t start = 0U;
    uint32_t now = 0U;
    int has_clock = t->ClockRead && t->ClockRead(t->Context, &start);
    uint32_t limit = e1000_ticks_for_ms_private(t, 200U);

    for (uint32_t spin = 0; (desc->Status & E1000_TXD_STAT_DD) == 0U; ++spin) {
        if (spin >= 200000U || (has_clock && t->ClockRead(t->Context, &now) &&
            e1000_elapsed_private(t, start, now) >= limit))
            return KERNEL_NET_ERR_TIMEOUT;
    }

    uint8_t *buf = dev->TxBufs + (size_t)idx * E1000_BUF_BYTES;
    for (uint32_t i = 0; i < length; ++i)
        buf[i] = frame[i];

    desc->Length = (uint16_t)length;
    desc->Cso = 0U;
    desc->Css = 0U;
    desc->Special = 0U;
    desc->Status = 0U;
    desc->Cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS;
    t->Barrier(t->Context);

    uint32_t next_tail = (idx + 1U) % E1000_RING_SIZE;
    dev->TxTail = next_tail;
    if (!t->Write32(t->Context, E1000_REG_TDT, next_tail))
        return KERNEL_NET_ERR_IO;

    has_clock = t->ClockRead && t->ClockRead(t->Context, &start);
    for (uint32_t spin = 0; (desc->Status & E1000_TXD_STAT_DD) == 0U; ++spin) {
        if (spin >= 200000U || (has_clock && t->ClockRead(t->Context, &now) &&
            e1000_elapsed_private(t, start, now) >= limit))
            return KERNEL_NET_ERR_TIMEOUT;
    }

    ++dev->NetDevice.TxPackets;
    dev->NetDevice.TxBytes += length;
    return KERNEL_NET_OK;
}

// ====== e1000_poll_rx_private ======

static int e1000_poll_rx_private(void *context, uint8_t *frame_out, uint32_t capacity, uint32_t *length_out)
{
    E1000_DEVICE *dev = (E1000_DEVICE *)context;
    if (!dev || !dev->Ready || !frame_out || !capacity || !length_out)
        return KERNEL_NET_ERR_PARAM;

    const E1000_TRANSPORT *t = &dev->Transport;
    t->Barrier(t->Context);

    for (uint32_t steps = 0; steps < E1000_RING_SIZE; ++steps) {
        uint32_t idx = dev->RxCur;
        volatile E1000_RX_DESC *desc = &dev->RxRing[idx];
        uint8_t status = desc->Status;
        if ((status & E1000_RXD_STAT_DD) == 0U)
            return KERNEL_NET_ERR_EMPTY;

        uint16_t len = desc->Length;
        uint8_t errors = desc->Errors;
        int deliver = 0;
        if (errors == 0U && (status & E1000_RXD_STAT_EOP) != 0U &&
            len >= KERNEL_NET_ETH_HEADER_BYTES && len <= capacity && len <= E1000_BUF_BYTES) {
            const uint8_t *buf = dev->RxBufs + (size_t)idx * E1000_BUF_BYTES;
            for (uint32_t i = 0; i < len; ++i)
                frame_out[i] = buf[i];
            *length_out = len;
            ++dev->NetDevice.RxPackets;
            dev->NetDevice.RxBytes += len;
            deliver = 1;
        } else {
            ++dev->NetDevice.RxDrops;
        }

        desc->Status = 0U;
        desc->Errors = 0U;
        desc->Length = 0U;
        t->Barrier(t->Context);

        dev->RxCur = (idx + 1U) % E1000_RING_SIZE;
        (void)t->Write32(t->Context, E1000_REG_RDT, idx);
        if (deliver)
            return KERNEL_NET_OK;
    }
    return KERNEL_NET_ERR_EMPTY;
}

// ====== e1000_link_up_private ======

static int e1000_link_up_private(void *context)
{
    E1000_DEVICE *dev = (E1000_DEVICE *)context;
    if (!dev || !dev->Ready)
        return 0;
    uint32_t status = 0U;
    if (!dev->Transport.Read32(dev->Transport.Context, E1000_REG_STATUS, &status))
        return 0;
    int up = (status & E1000_STATUS_LU) != 0U;
    dev->NetDevice.LinkUp = up ? 1U : 0U;
    return up;
}

// ====== e1000_wait_event_private ======

static void e1000_wait_event_private(void *context, uint32_t timeout_ms)
{
    E1000_DEVICE *dev = (E1000_DEVICE *)context;
    if (!dev || !dev->Ready)
        return;
    const E1000_TRANSPORT *t = &dev->Transport;
    t->Barrier(t->Context);
    if ((dev->RxRing[dev->RxCur].Status & E1000_RXD_STAT_DD) != 0U)
        return;
    if (t->IrqEnabled && t->WaitIrq && t->IrqSeq) {
        uint64_t prev_seq = t->IrqSeq(t->Context);
        t->WaitIrq(t->Context, prev_seq, timeout_ms);
    } else if (t->WaitIrq) {
        t->WaitIrq(t->Context, 0ULL, timeout_ms);
    }
}

static const KERNEL_NET_OPS e1000_ops = {
    e1000_send_frame_private,
    e1000_poll_rx_private,
    e1000_link_up_private,
    e1000_wait_event_private
};

// ====== kernel_e1000_device_supported ======

int kernel_e1000_device_supported(uint16_t vendor_id, uint16_t device_id, uint32_t *is_e1000e_out)
{
    if (vendor_id != E1000_VENDOR_INTEL)
        return 0;
    uint32_t is_e1000e = 0U;
    switch (device_id) {
    case E1000_DEV_82540EM:
    case E1000_DEV_82545EM:
    case E1000_DEV_82543GC:
    case E1000_DEV_82547EI:
        is_e1000e = 0U;
        break;
    case E1000_DEV_82574L:
    case E1000_DEV_82577LM:
    case E1000_DEV_I217LM:
    case E1000_DEV_I219LM:
    case E1000_DEV_I219V:
    case E1000_DEV_I219LM4:
        is_e1000e = 1U;
        break;
    default:
        return 0;
    }
    if (is_e1000e_out)
        *is_e1000e_out = is_e1000e;
    return 1;
}

// ====== kernel_e1000_init ======

int kernel_e1000_init(
    E1000_DEVICE *dev,
    const E1000_TRANSPORT *transport,
    uint8_t *dma_pages,
    uint64_t dma_phys_fallback
)
{
    if (!dev || !transport || !transport->Read32 || !transport->Write32 ||
        !transport->Barrier || !dma_pages)
        return KERNEL_NET_ERR_PARAM;

    for (size_t i = 0; i < sizeof(*dev); ++i)
        ((uint8_t *)dev)[i] = 0U;
    dev->Transport = *transport;

    const E1000_TRANSPORT *t = &dev->Transport;
    uint32_t icr = 0U;
    uint32_t ctrl = 0U;

    // Intel 8254x SDM §14.3 / 82574 Datasheet §10.2.2.1: mask IRQs and trigger software reset.
    if (!t->Write32(t->Context, E1000_REG_IMC, 0xFFFFFFFFU) ||
        !t->Read32(t->Context, E1000_REG_ICR, &icr) ||
        !t->Read32(t->Context, E1000_REG_CTRL, &ctrl) ||
        !t->Write32(t->Context, E1000_REG_CTRL, ctrl | E1000_CTRL_RST))
        return KERNEL_NET_ERR_IO;

    e1000_delay_ms_private(t, 2U);

    uint32_t start = 0U;
    uint32_t now = 0U;
    int has_clock = t->ClockRead && t->ClockRead(t->Context, &start);
    uint32_t limit = e1000_ticks_for_ms_private(t, 100U);
    int reset_done = 0;
    for (uint32_t spin = 0; spin < 200000U; ++spin) {
        if (!t->Read32(t->Context, E1000_REG_CTRL, &ctrl))
            return KERNEL_NET_ERR_IO;
        if ((ctrl & E1000_CTRL_RST) == 0U) {
            reset_done = 1;
            break;
        }
        if (has_clock && t->ClockRead(t->Context, &now) &&
            e1000_elapsed_private(t, start, now) >= limit)
            break;
    }
    if (!reset_done)
        return KERNEL_NET_ERR_TIMEOUT;

    if (!t->Write32(t->Context, E1000_REG_IMC, 0xFFFFFFFFU) ||
        !t->Read32(t->Context, E1000_REG_ICR, &icr))
        return KERNEL_NET_ERR_IO;

    // Force Link Up (SLU), clear LRST/PHY_RST/VME.
    ctrl = (ctrl | E1000_CTRL_SLU) & ~(E1000_CTRL_LRST | E1000_CTRL_PHY_RST | E1000_CTRL_VME);
    if (!t->Write32(t->Context, E1000_REG_CTRL, ctrl))
        return KERNEL_NET_ERR_IO;

    uint8_t mac[6] = {0};
    if (!e1000_read_mac_private(t, mac))
        return KERNEL_NET_ERR_IO;

    // Clear Multicast Table Array (128 dwords at 0x5200..0x53FC).
    for (uint32_t i = 0; i < 128U; ++i) {
        if (!t->Write32(t->Context, E1000_REG_MTA_BASE + i * 4U, 0U))
            return KERNEL_NET_ERR_IO;
    }

    // Zero descriptor page (page 0).
    for (uint32_t i = 0; i < 4096U; ++i)
        dma_pages[i] = 0U;

    dev->RxRing = (volatile E1000_RX_DESC *)(dma_pages + 0U);
    dev->TxRing = (volatile E1000_TX_DESC *)(dma_pages + 512U);
    dev->RxBufs = dma_pages + 4096U;
    dev->TxBufs = dma_pages + 4096U + (size_t)E1000_RING_SIZE * E1000_BUF_BYTES;

    uint64_t rx_ring_phys = 0ULL;
    uint64_t tx_ring_phys = 0ULL;
    if (!e1000_virt_to_phys_private(t, dma_pages, dma_phys_fallback, (const void *)dev->RxRing, &rx_ring_phys) ||
        !e1000_virt_to_phys_private(t, dma_pages, dma_phys_fallback, (const void *)dev->TxRing, &tx_ring_phys))
        return KERNEL_NET_ERR_IO;

    for (uint32_t i = 0; i < E1000_RING_SIZE; ++i) {
        uint64_t rx_phys = 0ULL;
        uint64_t tx_phys = 0ULL;
        if (!e1000_virt_to_phys_private(t, dma_pages, dma_phys_fallback,
                dev->RxBufs + (size_t)i * E1000_BUF_BYTES, &rx_phys) ||
            !e1000_virt_to_phys_private(t, dma_pages, dma_phys_fallback,
                dev->TxBufs + (size_t)i * E1000_BUF_BYTES, &tx_phys))
            return KERNEL_NET_ERR_IO;
        dev->RxRing[i].Addr = rx_phys;
        dev->RxRing[i].Status = 0U;
        dev->TxRing[i].Addr = tx_phys;
        dev->TxRing[i].Status = E1000_TXD_STAT_DD;
        dev->TxRing[i].Cmd = 0U;
    }
    t->Barrier(t->Context);

    // Program RX ring (Intel 8254x SDM §14.4: write RDT after RCTL.EN is set).
    if (!t->Write32(t->Context, E1000_REG_RDBAL, (uint32_t)(rx_ring_phys & 0xFFFFFFFFULL)) ||
        !t->Write32(t->Context, E1000_REG_RDBAH, (uint32_t)(rx_ring_phys >> 32)) ||
        !t->Write32(t->Context, E1000_REG_RDLEN, E1000_RING_SIZE * sizeof(E1000_RX_DESC)) ||
        !t->Write32(t->Context, E1000_REG_RDH, 0U) ||
        !t->Write32(t->Context, E1000_REG_RCTL, E1000_RCTL_EN | E1000_RCTL_BAM | E1000_RCTL_BSIZE_2048 | E1000_RCTL_SECRC) ||
        !t->Write32(t->Context, E1000_REG_RDT, E1000_RING_SIZE - 1U))
        return KERNEL_NET_ERR_IO;

    // Program TX ring (§14.5).
    uint32_t tipg = 10U | (8U << 10) | (6U << 20);
    uint32_t tctl = E1000_TCTL_EN | E1000_TCTL_PSP | (0x10U << E1000_TCTL_CT_SHIFT) | (0x40U << E1000_TCTL_COLD_SHIFT);
    if (!t->Write32(t->Context, E1000_REG_TDBAL, (uint32_t)(tx_ring_phys & 0xFFFFFFFFULL)) ||
        !t->Write32(t->Context, E1000_REG_TDBAH, (uint32_t)(tx_ring_phys >> 32)) ||
        !t->Write32(t->Context, E1000_REG_TDLEN, E1000_RING_SIZE * sizeof(E1000_TX_DESC)) ||
        !t->Write32(t->Context, E1000_REG_TDH, 0U) ||
        !t->Write32(t->Context, E1000_REG_TDT, 0U) ||
        !t->Write32(t->Context, E1000_REG_TIPG, tipg) ||
        !t->Write32(t->Context, E1000_REG_TCTL, tctl))
        return KERNEL_NET_ERR_IO;

    if (t->IrqEnabled) {
        (void)t->Write32(t->Context, E1000_REG_RDTR, 0U);
        (void)t->Write32(t->Context, E1000_REG_RADV, 0U);
        (void)t->Write32(t->Context, E1000_REG_ITR, 0U);
        (void)t->Write32(t->Context, E1000_REG_IMS, E1000_ICR_RXT0 | E1000_ICR_LSC | E1000_ICR_RXO);
        (void)t->Read32(t->Context, E1000_REG_ICR, &icr);
    }

    dev->NetDevice.Ops = &e1000_ops;
    dev->NetDevice.Context = dev;
    for (uint32_t i = 0; i < 6U; ++i)
        dev->NetDevice.Mac[i] = mac[i];
    dev->NetDevice.Mtu = KERNEL_NET_MTU;
    dev->RxCur = 0U;
    dev->TxTail = 0U;
    dev->Ready = 1U;
    // Wait up to 600 ms for link-up autonegotiation (e.g. 82540EM PHY autoneg timer).
    uint32_t link_start = 0U;
    uint32_t link_now = 0U;
    int link_clock = t->ClockRead && t->ClockRead(t->Context, &link_start);
    uint32_t link_limit = e1000_ticks_for_ms_private(t, 600U);
    for (uint32_t spin = 0; spin < 200000U; ++spin) {
        if (e1000_link_up_private(dev))
            break;
        if (link_clock && t->ClockRead(t->Context, &link_now) &&
            e1000_elapsed_private(t, link_start, link_now) >= link_limit)
            break;
    }
    return KERNEL_NET_OK;
}

// ====== kernel_e1000_handle_irq ======

void kernel_e1000_handle_irq(E1000_DEVICE *dev)
{
    if (!dev || !dev->Ready)
        return;
    uint32_t icr = 0U;
    (void)dev->Transport.Read32(dev->Transport.Context, E1000_REG_ICR, &icr);
}
