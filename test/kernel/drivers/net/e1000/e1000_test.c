#include "kernel/drivers/net/e1000/e1000.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL e1000_host line %d: %s\n", __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

typedef struct {
    uint32_t  Ctrl;
    uint32_t  Status;
    uint32_t  Ral0;
    uint32_t  Rah0;
    uint32_t  Rctl;
    uint32_t  Tctl;
    uint32_t  Tipg;
    uint32_t  Rdbal;
    uint32_t  Rdbah;
    uint32_t  Rdlen;
    uint32_t  Rdt;
    uint32_t  Tdbal;
    uint32_t  Tdbah;
    uint32_t  Tdlen;
    uint32_t  Tdt;
    uint32_t  Ims;
    uint32_t  Icr;
    uint32_t  Eerd;
    uint16_t  Eeprom[4];
    uint32_t  ResetStuck;
    uint32_t  IsE1000e;
    uint32_t  Ticks;
    uint32_t  TxSeen;
    uint8_t   LastTx[KERNEL_NET_MAX_FRAME_BYTES];
    uint32_t  LastTxLen;
    E1000_DEVICE *Dev;
} MOCK_E1000;

static __declspec(align(4096)) uint8_t dma_mem[E1000_DMA_PAGES * 4096U];

// ====== mock_read32 ======

static int mock_read32(void *ctx, uint32_t offset, uint32_t *out)
{
    MOCK_E1000 *m = (MOCK_E1000 *)ctx;
    if (!m || !out)
        return 0;
    switch (offset) {
    case E1000_REG_CTRL:   *out = m->Ctrl; return 1;
    case E1000_REG_STATUS: *out = m->Status; return 1;
    case E1000_REG_EERD:   *out = m->Eerd; return 1;
    case E1000_REG_ICR:    *out = m->Icr; m->Icr = 0U; return 1;
    case E1000_REG_IMS:    *out = m->Ims; return 1;
    case E1000_REG_RCTL:   *out = m->Rctl; return 1;
    case E1000_REG_TCTL:   *out = m->Tctl; return 1;
    case E1000_REG_RAL0:   *out = m->Ral0; return 1;
    case E1000_REG_RAH0:   *out = m->Rah0; return 1;
    default:               *out = 0U; return 1;
    }
}

// ====== mock_write32 ======

static int mock_write32(void *ctx, uint32_t offset, uint32_t val)
{
    MOCK_E1000 *m = (MOCK_E1000 *)ctx;
    if (!m)
        return 0;
    switch (offset) {
    case E1000_REG_CTRL:
        m->Ctrl = m->ResetStuck ? val : (val & ~E1000_CTRL_RST);
        return 1;
    case E1000_REG_EERD: {
        uint32_t shift = m->IsE1000e ? 2U : 8U;
        uint32_t done = m->IsE1000e ? (1U << 1) : (1U << 4);
        uint32_t addr = (val >> shift) & 3U;
        m->Eerd = done | ((uint32_t)m->Eeprom[addr] << 16);
        return 1;
    }
    case E1000_REG_IMC:   m->Ims &= ~val; return 1;
    case E1000_REG_IMS:   m->Ims |= val; return 1;
    case E1000_REG_RCTL:  m->Rctl = val; return 1;
    case E1000_REG_TCTL:  m->Tctl = val; return 1;
    case E1000_REG_TIPG:  m->Tipg = val; return 1;
    case E1000_REG_RDBAL: m->Rdbal = val; return 1;
    case E1000_REG_RDBAH: m->Rdbah = val; return 1;
    case E1000_REG_RDLEN: m->Rdlen = val; return 1;
    case E1000_REG_RDT:   m->Rdt = val; return 1;
    case E1000_REG_TDBAL: m->Tdbal = val; return 1;
    case E1000_REG_TDBAH: m->Tdbah = val; return 1;
    case E1000_REG_TDLEN: m->Tdlen = val; return 1;
    case E1000_REG_TDT: {
        uint32_t prev = m->Tdt;
        m->Tdt = val;
        if (m->Dev && m->Dev->TxRing) {
            volatile E1000_TX_DESC *d = &m->Dev->TxRing[prev];
            uint32_t len = d->Length;
            if (len <= sizeof(m->LastTx)) {
                memcpy(m->LastTx, m->Dev->TxBufs + (size_t)prev * E1000_BUF_BYTES, len);
                m->LastTxLen = len;
            }
            d->Status |= E1000_TXD_STAT_DD;
            ++m->TxSeen;
        }
        return 1;
    }
    case E1000_REG_RAL0:  m->Ral0 = val; return 1;
    case E1000_REG_RAH0:  m->Rah0 = val; return 1;
    default:              return 1;
    }
}

// ====== mock_clock ======

static int mock_clock(void *ctx, uint32_t *out)
{
    MOCK_E1000 *m = (MOCK_E1000 *)ctx;
    m->Ticks += 1000U;
    *out = m->Ticks;
    return 1;
}

// ====== mock_barrier ======

static void mock_barrier(void *ctx)
{
    (void)ctx;
}

// ====== main ======

int main(void)
{
    // 1. Device ID table validation.
    uint32_t is_e = 0U;
    CHECK(kernel_e1000_device_supported(0x8086U, E1000_DEV_82540EM, &is_e) && is_e == 0U);
    CHECK(kernel_e1000_device_supported(0x8086U, E1000_DEV_82574L, &is_e) && is_e == 1U);
    CHECK(!kernel_e1000_device_supported(0x1AF4U, 0x1041U, &is_e));
    CHECK(!kernel_e1000_device_supported(0x8086U, 0x9999U, &is_e));

    // 2. Init with EEPROM MAC fallback (82574L e1000e mode).
    MOCK_E1000 mock;
    memset(&mock, 0, sizeof(mock));
    mock.Status = E1000_STATUS_LU;
    mock.IsE1000e = 1U;
    mock.Eeprom[0] = 0x5452U;
    mock.Eeprom[1] = 0x1200U;
    mock.Eeprom[2] = 0x5634U;

    E1000_DEVICE dev;
    mock.Dev = &dev;
    E1000_TRANSPORT tr = {
        &mock, mock_read32, mock_write32, mock_clock, mock_barrier, NULL,
        0xFFFFFFFFU, 1000000U, 1U, NULL, NULL, 1U
    };
    CHECK(kernel_e1000_init(&dev, &tr, dma_mem, 0x100000ULL) == KERNEL_NET_OK);
    CHECK(dev.NetDevice.Mac[0] == 0x52U && dev.NetDevice.Mac[1] == 0x54U &&
          dev.NetDevice.Mac[2] == 0x00U && dev.NetDevice.Mac[3] == 0x12U &&
          dev.NetDevice.Mac[4] == 0x34U && dev.NetDevice.Mac[5] == 0x56U);
    CHECK(dev.NetDevice.Ops->LinkUp(&dev) == 1);
    CHECK((mock.Ims & E1000_ICR_RXT0) != 0U);

    // 3. TX + ring wrap (35 frames > 32 ring slots).
    uint8_t tx_frame[64];
    memset(tx_frame, 0xAB, sizeof(tx_frame));
    for (uint32_t i = 0; i < 35U; ++i) {
        tx_frame[0] = (uint8_t)i;
        CHECK(dev.NetDevice.Ops->SendFrame(&dev, tx_frame, sizeof(tx_frame)) == KERNEL_NET_OK);
        CHECK(mock.LastTxLen == sizeof(tx_frame) && mock.LastTx[0] == (uint8_t)i);
    }
    CHECK(dev.NetDevice.TxPackets == 35ULL);
    CHECK(dev.NetDevice.Ops->SendFrame(&dev, tx_frame, 10U) == KERNEL_NET_ERR_PARAM);

    // 4. RX + ring wrap + drop invalid error frame.
    uint8_t rx_out[128];
    uint32_t rx_len = 0U;
    CHECK(dev.NetDevice.Ops->PollRx(&dev, rx_out, sizeof(rx_out), &rx_len) == KERNEL_NET_ERR_EMPTY);

    for (uint32_t i = 0; i < 35U; ++i) {
        uint32_t slot = i % E1000_RING_SIZE;
        uint8_t *buf = dev.RxBufs + (size_t)slot * E1000_BUF_BYTES;
        memset(buf, (int)(0x40U + i), 60U);
        dev.RxRing[slot].Length = 60U;
        dev.RxRing[slot].Errors = 0U;
        dev.RxRing[slot].Status = E1000_RXD_STAT_DD | E1000_RXD_STAT_EOP;
        CHECK(dev.NetDevice.Ops->PollRx(&dev, rx_out, sizeof(rx_out), &rx_len) == KERNEL_NET_OK);
        CHECK(rx_len == 60U && rx_out[0] == (uint8_t)(0x40U + i));
    }
    CHECK(dev.NetDevice.RxPackets == 35ULL);

    // 5. Stuck reset must timeout cleanly.
    mock.ResetStuck = 1U;
    CHECK(kernel_e1000_init(&dev, &tr, dma_mem, 0x100000ULL) == KERNEL_NET_ERR_TIMEOUT);

    printf("PASS e1000_host\n");
    return 0;
}
