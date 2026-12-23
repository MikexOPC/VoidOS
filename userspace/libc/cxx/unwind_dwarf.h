#ifndef VOIDC_UNWIND_DWARF_H
#define VOIDC_UNWIND_DWARF_H

#include <stddef.h>
#include <stdint.h>

#ifdef VOIDC_UNWIND_HOST_TEST
#include "userspace/libc/include/runtime/unwind.h"
#else
#include <unwind.h>
#endif

// System V AMD64 ABI Fig. 3.36: DWARF registers 0..16.
#define DWARF_REG_RAX    0U
#define DWARF_REG_RDX    1U
#define DWARF_REG_RCX    2U
#define DWARF_REG_RBX    3U
#define DWARF_REG_RSI    4U
#define DWARF_REG_RDI    5U
#define DWARF_REG_RBP    6U
#define DWARF_REG_RSP    7U
#define DWARF_REG_R8     8U
#define DWARF_REG_R9     9U
#define DWARF_REG_R10    10U
#define DWARF_REG_R11    11U
#define DWARF_REG_R12    12U
#define DWARF_REG_R13    13U
#define DWARF_REG_R14    14U
#define DWARF_REG_R15    15U
#define DWARF_REG_RIP    16U
#define DWARF_REG_COUNT  17U

// LSB Core §10.5: DW_EH_PE_* pointer encodings.
#define DW_EH_PE_absptr   0x00U
#define DW_EH_PE_uleb128  0x01U
#define DW_EH_PE_udata2   0x02U
#define DW_EH_PE_udata4   0x03U
#define DW_EH_PE_udata8   0x04U
#define DW_EH_PE_sleb128  0x09U
#define DW_EH_PE_sdata2   0x0aU
#define DW_EH_PE_sdata4   0x0bU
#define DW_EH_PE_sdata8   0x0cU
#define DW_EH_PE_pcrel    0x10U
#define DW_EH_PE_indirect 0x80U
#define DW_EH_PE_omit     0xffU

typedef struct {
    uint64_t  Regs[DWARF_REG_COUNT];
    uint64_t  Cfa;
    uint64_t  RegionStart;
    uint64_t  Lsda;
    uint64_t  Personality;
} VOID_UNWIND_CONTEXT;

typedef struct {
    const uint8_t  *CieInitStart;
    const uint8_t  *CieInitEnd;
    const uint8_t  *FdeInstStart;
    const uint8_t  *FdeInstEnd;
    uint64_t        CodeAlign;
    int64_t         DataAlign;
    uint64_t        RaReg;
    uint64_t        PcBegin;
    uint64_t        PcRange;
    uint64_t        Personality;
    uint64_t        Lsda;
    uint8_t         FdeEnc;
    uint8_t         Reserved[7];
} VOID_DWARF_FDE;

#ifdef __cplusplus
extern "C" {
#endif

int void_dwarf_read_uleb128(const uint8_t **ptr, const uint8_t *end, uint64_t *out);
int void_dwarf_read_sleb128(const uint8_t **ptr, const uint8_t *end, int64_t *out);
int void_dwarf_read_encoded(
    const uint8_t **ptr,
    const uint8_t *end,
    uint8_t encoding,
    uint64_t *out
);
int void_dwarf_find_fde(
    const uint8_t *eh_start,
    const uint8_t *eh_end,
    uint64_t target_pc,
    VOID_DWARF_FDE *fde_out
);
int void_dwarf_step_frame(
    const VOID_DWARF_FDE *fde,
    uint64_t target_pc,
    VOID_UNWIND_CONTEXT *ctx
);

#ifndef VOIDC_UNWIND_HOST_TEST
void void_unwind_restore_context(const VOID_UNWIND_CONTEXT *ctx) __attribute__((noreturn));
#endif

#ifdef __cplusplus
}
#endif

#endif
