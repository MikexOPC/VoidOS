#ifndef OS_KERNEL_DRIVERS_NET_E1000_H
#define OS_KERNEL_DRIVERS_NET_E1000_H

#include <stddef.h>
#include <stdint.h>
#include "kernel/drivers/net/net_device.h"

// ====== e1000_hardware_constants ======

// Intel PCI/PCI-X GbE SDM (8254x Rev 4.0) & Intel 82574 Datasheet (Rev 2.6, §10).
#define E1000_VENDOR_INTEL      0x8086U

#define E1000_DEV_82540EM       0x100EU
#define E1000_DEV_82545EM       0x100FU
#define E1000_DEV_82543GC       0x1004U
#define E1000_DEV_82547EI       0x1019U
#define E1000_DEV_82574L        0x10D3U
#define E1000_DEV_82577LM       0x10EAU
#define E1000_DEV_I217LM        0x153AU
#define E1000_DEV_I219LM        0x15B7U
#define E1000_DEV_I219V         0x15B8U
#define E1000_DEV_I219LM4       0x15BCU

// MMIO register offsets (BAR0).
#define E1000_REG_CTRL          0x0000U
#define E1000_REG_STATUS        0x0008U
#define E1000_REG_EERD          0x0014U
#define E1000_REG_ICR           0x00C0U
#define E1000_REG_ITR           0x00C4U
#define E1000_REG_IMS           0x00D0U
#define E1000_REG_IMC           0x00D8U
#define E1000_REG_RCTL          0x0100U
#define E1000_REG_TCTL          0x0400U
#define E1000_REG_TIPG          0x0410U
#define E1000_REG_RDBAL         0x2800U
#define E1000_REG_RDBAH         0x2804U
#define E1000_REG_RDLEN         0x2808U
#define E1000_REG_RDH           0x2810U
#define E1000_REG_RDT           0x2818U
#define E1000_REG_RDTR          0x2820U
#define E1000_REG_RADV          0x282CU
#define E1000_REG_TDBAL         0x3800U
#define E1000_REG_TDBAH         0x3804U
#define E1000_REG_TDLEN         0x3808U
#define E1000_REG_TDH           0x3810U
#define E1000_REG_TDT           0x3818U
#define E1000_REG_MTA_BASE      0x5200U
#define E1000_REG_RAL0          0x5400U
#define E1000_REG_RAH0          0x5404U

// CTRL bits (§13.4.1).
#define E1000_CTRL_LRST         (1U << 3)
#define E1000_CTRL_SLU          (1U << 6)
#define E1000_CTRL_RST          (1U << 26)
#define E1000_CTRL_VME          (1U << 30)
#define E1000_CTRL_PHY_RST      (1U << 31)

// STATUS bits (§13.4.2).
#define E1000_STATUS_LU         (1U << 1)

// ICR / IMS / IMC bits (§13.4.17).
#define E1000_ICR_TXDW          (1U << 0)
#define E1000_ICR_LSC           (1U << 2)
#define E1000_ICR_RXO           (1U << 6)
#define E1000_ICR_RXT0          (1U << 7)

// RCTL bits (§13.4.22).
#define E1000_RCTL_EN           (1U << 1)
#define E1000_RCTL_BAM          (1U << 15)
#define E1000_RCTL_BSIZE_2048   (0U << 16)
#define E1000_RCTL_SECRC        (1U << 26)

// TCTL bits (§13.4.33).
#define E1000_TCTL_EN           (1U << 1)
#define E1000_TCTL_PSP          (1U << 3)
#define E1000_TCTL_CT_SHIFT     4U
#define E1000_TCTL_COLD_SHIFT   12U

// RAH0 bit 31 = Address Valid (§13.4.35).
#define E1000_RAH_AV            (1U << 31)

// Legacy RX descriptor status bits (§3.2.3.1).
#define E1000_RXD_STAT_DD       (1U << 0)
#define E1000_RXD_STAT_EOP      (1U << 1)

// Legacy TX descriptor command & status bits (§3.3.3.1).
#define E1000_TXD_CMD_EOP       (1U << 0)
#define E1000_TXD_CMD_IFCS      (1U << 1)
#define E1000_TXD_CMD_RS        (1U << 3)
#define E1000_TXD_STAT_DD       (1U << 0)

#define E1000_RING_SIZE         32U
#define E1000_BUF_BYTES         2048U
#define E1000_DMA_PAGES         33U

typedef struct {
    uint64_t  Addr;
    uint16_t  Length;
    uint16_t  Checksum;
    uint8_t   Status;
    uint8_t   Errors;
    uint16_t  Special;
} E1000_RX_DESC;

typedef struct {
    uint64_t  Addr;
    uint16_t  Length;
    uint8_t   Cso;
    uint8_t   Cmd;
    uint8_t   Status;
    uint8_t   Css;
    uint16_t  Special;
} E1000_TX_DESC;

_Static_assert(sizeof(E1000_RX_DESC) == 16U, "E1000_RX_DESC must be 16 bytes");
_Static_assert(sizeof(E1000_TX_DESC) == 16U, "E1000_TX_DESC must be 16 bytes");

typedef struct {
    void     *Context;
    int      (*Read32)(void *context, uint32_t offset, uint32_t *value_out);
    int      (*Write32)(void *context, uint32_t offset, uint32_t value);
    int      (*ClockRead)(void *context, uint32_t *ticks_out);
    void     (*Barrier)(void *context);
    int      (*VirtToPhys)(void *context, uintptr_t virt, uint64_t *phys_out);
    uint32_t  ClockMask;
    uint32_t  ClockHz;
    uint32_t  IsE1000e;
    void     (*WaitIrq)(void *context, uint64_t prev_seq, uint32_t timeout_ms);
    uint64_t (*IrqSeq)(void *context);
    uint32_t  IrqEnabled;
} E1000_TRANSPORT;

typedef struct {
    KERNEL_NET_DEVICE      NetDevice;
    E1000_TRANSPORT        Transport;
    volatile E1000_RX_DESC *RxRing;
    volatile E1000_TX_DESC *TxRing;
    uint8_t               *RxBufs;
    uint8_t               *TxBufs;
    uint32_t               RxCur;
    uint32_t               TxTail;
    uint32_t               Ready;
    uint32_t               Reserved;
} E1000_DEVICE;

int kernel_e1000_device_supported(uint16_t vendor_id, uint16_t device_id, uint32_t *is_e1000e_out);
int kernel_e1000_init(E1000_DEVICE *dev, const E1000_TRANSPORT *transport, uint8_t *dma_pages, uint64_t dma_phys_fallback);
void kernel_e1000_handle_irq(E1000_DEVICE *dev);

#endif
