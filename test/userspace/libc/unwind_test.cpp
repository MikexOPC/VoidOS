#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

#define VOIDC_UNWIND_HOST_TEST 1
#include "userspace/libc/cxx/unwind_dwarf.h"

namespace {

void push_u8(uint8_t *buf, size_t *len, uint8_t v) {
    buf[(*len)++] = v;
}

void push_u32(uint8_t *buf, size_t *len, uint32_t v) {
    memcpy(buf + *len, &v, 4U);
    *len += 4U;
}

void push_u64(uint8_t *buf, size_t *len, uint64_t v) {
    memcpy(buf + *len, &v, 8U);
    *len += 8U;
}

// ====== test_leb128 ======

void test_leb128() {
    const uint8_t u_enc[] = {0xe5U, 0x8eU, 0x26U};
    const uint8_t *p = u_enc;
    uint64_t uval = 0ULL;
    assert(void_dwarf_read_uleb128(&p, u_enc + sizeof(u_enc), &uval) == 1);
    assert(uval == 624485ULL);
    assert(p == u_enc + sizeof(u_enc));

    const uint8_t s_enc[] = {0x78U}; // -8 in SLEB128
    p = s_enc;
    int64_t sval = 0LL;
    assert(void_dwarf_read_sleb128(&p, s_enc + sizeof(s_enc), &sval) == 1);
    assert(sval == -8LL);

    // Negative: truncated and overlong (> 10 bytes) LEB128 must fail cleanly.
    const uint8_t bad_trunc[] = {0x80U, 0x80U};
    p = bad_trunc;
    assert(void_dwarf_read_uleb128(&p, bad_trunc + sizeof(bad_trunc), &uval) == 0);

    const uint8_t bad_long[12] = {
        0x81U, 0x81U, 0x81U, 0x81U, 0x81U, 0x81U,
        0x81U, 0x81U, 0x81U, 0x81U, 0x81U, 0x01U
    };
    p = bad_long;
    assert(void_dwarf_read_uleb128(&p, bad_long + sizeof(bad_long), &uval) == 0);
}

// ====== test_fde_and_step_frame ======

void test_fde_and_step_frame() {
    uint8_t eh[256] = {};
    size_t n = 0U;

    // Build a real x86-64 CIE at offset 0.
    size_t cie_len_pos = n;
    push_u32(eh, &n, 0U);                 // length placeholder
    size_t cie_body_start = n;
    push_u32(eh, &n, 0U);                 // cie_id = 0
    push_u8(eh, &n, 1U);                  // version = 1
    push_u8(eh, &n, 'z');                 // augmentation "zR"
    push_u8(eh, &n, 'R');
    push_u8(eh, &n, 0U);
    push_u8(eh, &n, 1U);                  // code_align = 1
    push_u8(eh, &n, 0x78U);               // data_align = -8 (SLEB128)
    push_u8(eh, &n, 16U);                 // ra_reg = 16 (rip)
    push_u8(eh, &n, 1U);                  // aug_len = 1
    push_u8(eh, &n, DW_EH_PE_udata8);     // fde_enc = udata8
    // Initial instructions: DW_CFA_def_cfa(rsp=7, 8), DW_CFA_offset(rip=16, 1*-8)
    push_u8(eh, &n, 0x0cU);
    push_u8(eh, &n, 7U);
    push_u8(eh, &n, 8U);
    push_u8(eh, &n, 0x80U | 16U);
    push_u8(eh, &n, 1U);
    uint32_t cie_len = static_cast<uint32_t>(n - cie_body_start);
    memcpy(eh + cie_len_pos, &cie_len, 4U);

    // Build an FDE for pc = [0x401000, 0x401080) with frame pointer prologue.
    size_t fde_len_pos = n;
    push_u32(eh, &n, 0U);                 // length placeholder
    size_t fde_body_start = n;
    push_u32(eh, &n, static_cast<uint32_t>(fde_body_start - cie_len_pos)); // cie_id
    push_u64(eh, &n, 0x401000ULL);        // pc_begin
    push_u64(eh, &n, 0x80ULL);            // pc_range
    push_u8(eh, &n, 0U);                  // aug_len = 0
    // At +1: push rbp -> def_cfa_offset 16, offset rbp(6) = 2*-8 (-16)
    push_u8(eh, &n, 0x40U | 1U);
    push_u8(eh, &n, 0x0eU);
    push_u8(eh, &n, 16U);
    push_u8(eh, &n, 0x80U | 6U);
    push_u8(eh, &n, 2U);
    // At +4: mov rbp, rsp -> def_cfa_register rbp(6)
    push_u8(eh, &n, 0x40U | 3U);
    push_u8(eh, &n, 0x0dU);
    push_u8(eh, &n, 6U);
    uint32_t fde_len = static_cast<uint32_t>(n - fde_body_start);
    memcpy(eh + fde_len_pos, &fde_len, 4U);

    // Zero terminator.
    push_u32(eh, &n, 0U);

    VOID_DWARF_FDE fde = {};
    assert(void_dwarf_find_fde(eh, eh + n, 0x400fffULL, &fde) == 0);
    assert(void_dwarf_find_fde(eh, eh + n, 0x401080ULL, &fde) == 0);
    assert(void_dwarf_find_fde(eh, eh + n, 0x401020ULL, &fde) == 1);
    assert(fde.PcBegin == 0x401000ULL && fde.PcRange == 0x80ULL);

    // Simulated stack frame: [saved_rbp, saved_rip]
    uint64_t fake_stack[4] = {0ULL, 0x1122334455667788ULL, 0x402222ULL, 0ULL};
    VOID_UNWIND_CONTEXT ctx = {};
    ctx.Regs[DWARF_REG_RBP] = reinterpret_cast<uint64_t>(&fake_stack[1]);
    ctx.Regs[DWARF_REG_RSP] = reinterpret_cast<uint64_t>(&fake_stack[0]);
    ctx.Regs[DWARF_REG_RIP] = 0x401020ULL;

    assert(void_dwarf_step_frame(&fde, 0x401020ULL, &ctx) == 1);
    assert(ctx.Regs[DWARF_REG_RBP] == 0x1122334455667788ULL);
    assert(ctx.Regs[DWARF_REG_RIP] == 0x402222ULL);
    assert(ctx.Regs[DWARF_REG_RSP] == reinterpret_cast<uint64_t>(&fake_stack[3]));
}

// ====== test_malformed_inputs ======

void test_malformed_inputs() {
    VOID_DWARF_FDE fde = {};

    // Truncated length header.
    const uint8_t tiny[2] = {0x10U, 0x00U};
    assert(void_dwarf_find_fde(tiny, tiny + sizeof(tiny), 0x1000ULL, &fde) == 0);

    // Declared record length exceeds buffer.
    const uint8_t huge_len[8] = {0xffU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U};
    assert(void_dwarf_find_fde(huge_len, huge_len + sizeof(huge_len), 0x1000ULL, &fde) == 0);

    // Out-of-bounds CIE back-pointer.
    const uint8_t bad_cie_ptr[8] = {0x04U, 0x00U, 0x00U, 0x00U, 0x7fU, 0x00U, 0x00U, 0x00U};
    assert(void_dwarf_find_fde(bad_cie_ptr, bad_cie_ptr + sizeof(bad_cie_ptr), 0x1000ULL, &fde) == 0);

    // Unknown CFA opcode & unbalanced restore_state.
    const uint8_t bad_cfa[] = {0x0bU}; // DW_CFA_restore_state on empty stack
    VOID_DWARF_FDE bad_fde = {};
    bad_fde.CodeAlign = 1ULL;
    bad_fde.DataAlign = -8LL;
    bad_fde.RaReg = 16ULL;
    bad_fde.CieInitStart = bad_cfa;
    bad_fde.CieInitEnd = bad_cfa + sizeof(bad_cfa);
    VOID_UNWIND_CONTEXT ctx = {};
    assert(void_dwarf_step_frame(&bad_fde, 0ULL, &ctx) == 0);
}

} // namespace

// ====== main ======

int main() {
    test_leb128();
    test_fde_and_step_frame();
    test_malformed_inputs();
    puts("USERSPACE_LIBC_UNWIND_HOST_OK");
    return 0;
}
