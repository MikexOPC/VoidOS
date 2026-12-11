#ifdef VOIDC_UNWIND_HOST_TEST
#include "userspace/libc/cxx/unwind_dwarf.h"
#else
#include "unwind_dwarf.h"
#endif

#include <stdlib.h>
#include <string.h>

#ifndef VOIDC_UNWIND_HOST_TEST
extern "C" {
extern const uint8_t __eh_frame_start[];
extern const uint8_t __eh_frame_end[];
}
#endif

namespace {

// DWARF v4 §7.23: Call Frame Instruction opcodes.
constexpr uint8_t DW_CFA_nop                = 0x00U;
constexpr uint8_t DW_CFA_set_loc            = 0x01U;
constexpr uint8_t DW_CFA_advance_loc1       = 0x02U;
constexpr uint8_t DW_CFA_advance_loc2       = 0x03U;
constexpr uint8_t DW_CFA_advance_loc4       = 0x04U;
constexpr uint8_t DW_CFA_offset_extended    = 0x05U;
constexpr uint8_t DW_CFA_restore_extended   = 0x06U;
constexpr uint8_t DW_CFA_undefined          = 0x07U;
constexpr uint8_t DW_CFA_same_value         = 0x08U;
constexpr uint8_t DW_CFA_register           = 0x09U;
constexpr uint8_t DW_CFA_remember_state     = 0x0aU;
constexpr uint8_t DW_CFA_restore_state      = 0x0bU;
constexpr uint8_t DW_CFA_def_cfa            = 0x0cU;
constexpr uint8_t DW_CFA_def_cfa_register   = 0x0dU;
constexpr uint8_t DW_CFA_def_cfa_offset     = 0x0eU;
constexpr uint8_t DW_CFA_offset_extended_sf = 0x11U;
constexpr uint8_t DW_CFA_def_cfa_sf         = 0x12U;
constexpr uint8_t DW_CFA_def_cfa_offset_sf  = 0x13U;
constexpr uint8_t DW_CFA_GNU_args_size      = 0x2eU;

enum RegRuleKind : uint8_t {
    RULE_SAME = 0U,
    RULE_UNDEFINED = 1U,
    RULE_OFFSET = 2U,
    RULE_REGISTER = 3U
};

struct RegRule {
    RegRuleKind Kind;
    int64_t     Value;
};

struct CfaState {
    uint64_t CfaReg;
    int64_t  CfaOffset;
    RegRule  Regs[DWARF_REG_COUNT];
};

constexpr size_t MAX_STATE_STACK = 8U;

// ====== read_u8 / u16 / u32 / u64 ======

bool read_u8(const uint8_t **ptr, const uint8_t *end, uint8_t *out) {
    if (*ptr >= end) {
        return false;
    }
    *out = **ptr;
    ++(*ptr);
    return true;
}

bool read_u16(const uint8_t **ptr, const uint8_t *end, uint16_t *out) {
    if (static_cast<size_t>(end - *ptr) < 2U) {
        return false;
    }
    uint16_t v = 0U;
    memcpy(&v, *ptr, 2U);
    *ptr += 2U;
    *out = v;
    return true;
}

bool read_u32(const uint8_t **ptr, const uint8_t *end, uint32_t *out) {
    if (static_cast<size_t>(end - *ptr) < 4U) {
        return false;
    }
    uint32_t v = 0U;
    memcpy(&v, *ptr, 4U);
    *ptr += 4U;
    *out = v;
    return true;
}

bool read_u64(const uint8_t **ptr, const uint8_t *end, uint64_t *out) {
    if (static_cast<size_t>(end - *ptr) < 8U) {
        return false;
    }
    uint64_t v = 0ULL;
    memcpy(&v, *ptr, 8U);
    *ptr += 8U;
    *out = v;
    return true;
}

// ====== parse_cie_private ======

bool parse_cie_private(
    const uint8_t *cie_start,
    const uint8_t *eh_end,
    VOID_DWARF_FDE *out,
    uint8_t *lsda_enc_out
) {
    const uint8_t *p = cie_start;
    uint32_t len32 = 0U;
    if (!read_u32(&p, eh_end, &len32)
        || len32 == 0U
    ) {
        return false;
    }
    uint64_t len = len32;
    if (len32 == 0xffffffffU) {
        if (!read_u64(&p, eh_end, &len)) {
            return false;
        }
    }
    if (len > static_cast<uint64_t>(eh_end - p)) {
        return false;
    }
    const uint8_t *cie_end = p + len;

    uint32_t cie_id = 0U;
    uint8_t version = 0U;
    if (!read_u32(&p, cie_end, &cie_id)
        || cie_id != 0U
        || !read_u8(&p, cie_end, &version)
        || (version != 1U && version != 3U)
    ) {
        return false;
    }

    const char *aug = reinterpret_cast<const char *>(p);
    while (p < cie_end && *p != 0U) {
        ++p;
    }
    if (p >= cie_end) {
        return false;
    }
    ++p;

    uint64_t code_align = 0ULL;
    int64_t data_align = 0LL;
    uint64_t ra_reg = 0ULL;
    if (!void_dwarf_read_uleb128(&p, cie_end, &code_align)
        || !void_dwarf_read_sleb128(&p, cie_end, &data_align)
    ) {
        return false;
    }
    if (version == 1U) {
        uint8_t ra8 = 0U;
        if (!read_u8(&p, cie_end, &ra8)) {
            return false;
        }
        ra_reg = ra8;
    } else {
        if (!void_dwarf_read_uleb128(&p, cie_end, &ra_reg)) {
            return false;
        }
    }

    uint8_t fde_enc = DW_EH_PE_absptr;
    uint8_t lsda_enc = DW_EH_PE_omit;
    uint64_t personality = 0ULL;

    if (aug[0] == 'z') {
        uint64_t aug_len = 0ULL;
        if (!void_dwarf_read_uleb128(&p, cie_end, &aug_len)
            || aug_len > static_cast<uint64_t>(cie_end - p)
        ) {
            return false;
        }
        const uint8_t *aug_end = p + aug_len;
        for (const char *a = aug + 1; *a != '\0'; ++a) {
            if (*a == 'L') {
                if (!read_u8(&p, aug_end, &lsda_enc)) {
                    return false;
                }
            } else if (*a == 'P') {
                uint8_t p_enc = 0U;
                if (!read_u8(&p, aug_end, &p_enc)
                    || !void_dwarf_read_encoded(&p, aug_end, p_enc, &personality)
                ) {
                    return false;
                }
            } else if (*a == 'R') {
                if (!read_u8(&p, aug_end, &fde_enc)) {
                    return false;
                }
            } else if (*a == 'S') {
                continue;
            } else {
                return false;
            }
        }
        p = aug_end;
    }

    out->CieInitStart = p;
    out->CieInitEnd = cie_end;
    out->CodeAlign = code_align;
    out->DataAlign = data_align;
    out->RaReg = ra_reg;
    out->Personality = personality;
    out->FdeEnc = fde_enc;
    *lsda_enc_out = lsda_enc;
    return true;
}

// ====== exec_cfa_program_private ======

bool exec_cfa_program_private(
    const uint8_t *inst_start,
    const uint8_t *inst_end,
    const VOID_DWARF_FDE *fde,
    const CfaState *initial_state,
    uint64_t target_pc,
    uint64_t *cur_pc,
    CfaState *state
) {
    CfaState stack[MAX_STATE_STACK];
    size_t stack_depth = 0U;
    const uint8_t *p = inst_start;

    while (p < inst_end && *cur_pc <= target_pc) {
        uint8_t op = 0U;
        if (!read_u8(&p, inst_end, &op)) {
            return false;
        }
        uint8_t high = op & 0xc0U;
        uint8_t low = op & 0x3fU;

        if (high == 0x40U) {
            *cur_pc += static_cast<uint64_t>(low) * fde->CodeAlign;
            continue;
        }
        if (high == 0x80U) {
            uint64_t uoff = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &uoff)) {
                return false;
            }
            if (low < DWARF_REG_COUNT) {
                state->Regs[low].Kind = RULE_OFFSET;
                state->Regs[low].Value = static_cast<int64_t>(uoff) * fde->DataAlign;
            }
            continue;
        }
        if (high == 0xc0U) {
            if (low < DWARF_REG_COUNT && initial_state != nullptr) {
                state->Regs[low] = initial_state->Regs[low];
            }
            continue;
        }

        switch (op) {
        case DW_CFA_nop:
            break;
        case DW_CFA_set_loc: {
            uint64_t addr = 0ULL;
            if (!void_dwarf_read_encoded(&p, inst_end, fde->FdeEnc, &addr)) {
                return false;
            }
            *cur_pc = addr;
            break;
        }
        case DW_CFA_advance_loc1: {
            uint8_t d = 0U;
            if (!read_u8(&p, inst_end, &d)) {
                return false;
            }
            *cur_pc += static_cast<uint64_t>(d) * fde->CodeAlign;
            break;
        }
        case DW_CFA_advance_loc2: {
            uint16_t d = 0U;
            if (!read_u16(&p, inst_end, &d)) {
                return false;
            }
            *cur_pc += static_cast<uint64_t>(d) * fde->CodeAlign;
            break;
        }
        case DW_CFA_advance_loc4: {
            uint32_t d = 0U;
            if (!read_u32(&p, inst_end, &d)) {
                return false;
            }
            *cur_pc += static_cast<uint64_t>(d) * fde->CodeAlign;
            break;
        }
        case DW_CFA_offset_extended: {
            uint64_t reg = 0ULL;
            uint64_t uoff = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)
                || !void_dwarf_read_uleb128(&p, inst_end, &uoff)
            ) {
                return false;
            }
            if (reg < DWARF_REG_COUNT) {
                state->Regs[reg].Kind = RULE_OFFSET;
                state->Regs[reg].Value = static_cast<int64_t>(uoff) * fde->DataAlign;
            }
            break;
        }
        case DW_CFA_offset_extended_sf: {
            uint64_t reg = 0ULL;
            int64_t soff = 0LL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)
                || !void_dwarf_read_sleb128(&p, inst_end, &soff)
            ) {
                return false;
            }
            if (reg < DWARF_REG_COUNT) {
                state->Regs[reg].Kind = RULE_OFFSET;
                state->Regs[reg].Value = soff * fde->DataAlign;
            }
            break;
        }
        case DW_CFA_restore_extended: {
            uint64_t reg = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)) {
                return false;
            }
            if (reg < DWARF_REG_COUNT && initial_state != nullptr) {
                state->Regs[reg] = initial_state->Regs[reg];
            }
            break;
        }
        case DW_CFA_undefined: {
            uint64_t reg = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)) {
                return false;
            }
            if (reg < DWARF_REG_COUNT) {
                state->Regs[reg].Kind = RULE_UNDEFINED;
            }
            break;
        }
        case DW_CFA_same_value: {
            uint64_t reg = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)) {
                return false;
            }
            if (reg < DWARF_REG_COUNT) {
                state->Regs[reg].Kind = RULE_SAME;
            }
            break;
        }
        case DW_CFA_register: {
            uint64_t reg = 0ULL;
            uint64_t reg2 = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)
                || !void_dwarf_read_uleb128(&p, inst_end, &reg2)
            ) {
                return false;
            }
            if (reg < DWARF_REG_COUNT) {
                state->Regs[reg].Kind = RULE_REGISTER;
                state->Regs[reg].Value = static_cast<int64_t>(reg2);
            }
            break;
        }
        case DW_CFA_remember_state:
            if (stack_depth >= MAX_STATE_STACK) {
                return false;
            }
            stack[stack_depth++] = *state;
            break;
        case DW_CFA_restore_state:
            if (stack_depth == 0U) {
                return false;
            }
            *state = stack[--stack_depth];
            break;
        case DW_CFA_def_cfa: {
            uint64_t reg = 0ULL;
            uint64_t uoff = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)
                || !void_dwarf_read_uleb128(&p, inst_end, &uoff)
            ) {
                return false;
            }
            state->CfaReg = reg;
            state->CfaOffset = static_cast<int64_t>(uoff);
            break;
        }
        case DW_CFA_def_cfa_sf: {
            uint64_t reg = 0ULL;
            int64_t soff = 0LL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)
                || !void_dwarf_read_sleb128(&p, inst_end, &soff)
            ) {
                return false;
            }
            state->CfaReg = reg;
            state->CfaOffset = soff * fde->DataAlign;
            break;
        }
        case DW_CFA_def_cfa_register: {
            uint64_t reg = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &reg)) {
                return false;
            }
            state->CfaReg = reg;
            break;
        }
        case DW_CFA_def_cfa_offset: {
            uint64_t uoff = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &uoff)) {
                return false;
            }
            state->CfaOffset = static_cast<int64_t>(uoff);
            break;
        }
        case DW_CFA_def_cfa_offset_sf: {
            int64_t soff = 0LL;
            if (!void_dwarf_read_sleb128(&p, inst_end, &soff)) {
                return false;
            }
            state->CfaOffset = soff * fde->DataAlign;
            break;
        }
        case DW_CFA_GNU_args_size: {
            uint64_t ignored = 0ULL;
            if (!void_dwarf_read_uleb128(&p, inst_end, &ignored)) {
                return false;
            }
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

} // namespace

// ====== void_dwarf_read_uleb128 ======

extern "C" int void_dwarf_read_uleb128(
    const uint8_t **ptr,
    const uint8_t *end,
    uint64_t *out
) {
    uint64_t result = 0ULL;
    unsigned int shift = 0U;
    for (unsigned int i = 0U; i < 10U; ++i) {
        uint8_t byte = 0U;
        if (!read_u8(ptr, end, &byte)) {
            return 0;
        }
        result |= static_cast<uint64_t>(byte & 0x7fU) << shift;
        if ((byte & 0x80U) == 0U) {
            *out = result;
            return 1;
        }
        shift += 7U;
    }
    return 0;
}

// ====== void_dwarf_read_sleb128 ======

extern "C" int void_dwarf_read_sleb128(
    const uint8_t **ptr,
    const uint8_t *end,
    int64_t *out
) {
    uint64_t result = 0ULL;
    unsigned int shift = 0U;
    uint8_t byte = 0U;
    for (unsigned int i = 0U; i < 10U; ++i) {
        if (!read_u8(ptr, end, &byte)) {
            return 0;
        }
        result |= static_cast<uint64_t>(byte & 0x7fU) << shift;
        shift += 7U;
        if ((byte & 0x80U) == 0U) {
            if (shift < 64U && (byte & 0x40U) != 0U) {
                result |= (~0ULL << shift);
            }
            *out = static_cast<int64_t>(result);
            return 1;
        }
    }
    return 0;
}

// ====== void_dwarf_read_encoded ======

extern "C" int void_dwarf_read_encoded(
    const uint8_t **ptr,
    const uint8_t *end,
    uint8_t encoding,
    uint64_t *out
) {
    if (encoding == DW_EH_PE_omit) {
        *out = 0ULL;
        return 1;
    }
    uintptr_t field_addr = reinterpret_cast<uintptr_t>(*ptr);
    uint64_t val = 0ULL;
    uint8_t fmt = encoding & 0x0fU;

    switch (fmt) {
    case DW_EH_PE_absptr:
    case DW_EH_PE_udata8:
    case DW_EH_PE_sdata8:
        if (!read_u64(ptr, end, &val)) {
            return 0;
        }
        break;
    case DW_EH_PE_uleb128:
        if (!void_dwarf_read_uleb128(ptr, end, &val)) {
            return 0;
        }
        break;
    case DW_EH_PE_sleb128: {
        int64_t sv = 0LL;
        if (!void_dwarf_read_sleb128(ptr, end, &sv)) {
            return 0;
        }
        val = static_cast<uint64_t>(sv);
        break;
    }
    case DW_EH_PE_udata2: {
        uint16_t u16 = 0U;
        if (!read_u16(ptr, end, &u16)) {
            return 0;
        }
        val = u16;
        break;
    }
    case DW_EH_PE_sdata2: {
        uint16_t u16 = 0U;
        if (!read_u16(ptr, end, &u16)) {
            return 0;
        }
        val = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int16_t>(u16)));
        break;
    }
    case DW_EH_PE_udata4: {
        uint32_t u32 = 0U;
        if (!read_u32(ptr, end, &u32)) {
            return 0;
        }
        val = u32;
        break;
    }
    case DW_EH_PE_sdata4: {
        uint32_t u32 = 0U;
        if (!read_u32(ptr, end, &u32)) {
            return 0;
        }
        val = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(u32)));
        break;
    }
    default:
        return 0;
    }

    uint8_t app = encoding & 0x70U;
    if (app == DW_EH_PE_pcrel) {
        if (val != 0ULL) {
            val = static_cast<uint64_t>(field_addr) + val;
        }
    } else if (app != 0x00U) {
        return 0;
    }

    if ((encoding & DW_EH_PE_indirect) != 0U && val != 0ULL) {
        val = *reinterpret_cast<const uint64_t *>(static_cast<uintptr_t>(val));
    }

    *out = val;
    return 1;
}

// ====== void_dwarf_find_fde ======

extern "C" int void_dwarf_find_fde(
    const uint8_t *eh_start,
    const uint8_t *eh_end,
    uint64_t target_pc,
    VOID_DWARF_FDE *fde_out
) {
    if (eh_start == nullptr
        || eh_end == nullptr
        || eh_start >= eh_end
        || fde_out == nullptr
    ) {
        return 0;
    }

    const uint8_t *p = eh_start;
    while (p < eh_end) {
        uint32_t len32 = 0U;
        if (!read_u32(&p, eh_end, &len32)) {
            return 0;
        }
        if (len32 == 0U) {
            return 0;
        }
        uint64_t len = len32;
        if (len32 == 0xffffffffU) {
            if (!read_u64(&p, eh_end, &len)) {
                return 0;
            }
        }
        if (len > static_cast<uint64_t>(eh_end - p)) {
            return 0;
        }
        const uint8_t *rec_end = p + len;
        const uint8_t *cie_id_ptr = p;
        uint32_t cie_id = 0U;
        if (!read_u32(&p, rec_end, &cie_id)) {
            return 0;
        }
        if (cie_id == 0U) {
            p = rec_end;
            continue;
        }

        if (cie_id > static_cast<uint64_t>(cie_id_ptr - eh_start)) {
            return 0;
        }
        const uint8_t *cie_ptr = cie_id_ptr - cie_id;

        VOID_DWARF_FDE candidate = {};
        uint8_t lsda_enc = DW_EH_PE_omit;
        if (!parse_cie_private(cie_ptr, eh_end, &candidate, &lsda_enc)) {
            return 0;
        }

        uint64_t pc_begin = 0ULL;
        uint64_t pc_range = 0ULL;
        if (!void_dwarf_read_encoded(&p, rec_end, candidate.FdeEnc, &pc_begin)
            || !void_dwarf_read_encoded(&p, rec_end, candidate.FdeEnc & 0x0fU, &pc_range)
        ) {
            return 0;
        }

        if (target_pc >= pc_begin
            && target_pc < pc_begin + pc_range
        ) {
            uint64_t lsda = 0ULL;
            if (lsda_enc != DW_EH_PE_omit) {
                uint64_t aug_len = 0ULL;
                if (!void_dwarf_read_uleb128(&p, rec_end, &aug_len)
                    || aug_len > static_cast<uint64_t>(rec_end - p)
                ) {
                    return 0;
                }
                const uint8_t *aug_end = p + aug_len;
                if (aug_len > 0U) {
                    if (!void_dwarf_read_encoded(&p, aug_end, lsda_enc, &lsda)) {
                        return 0;
                    }
                }
                p = aug_end;
            } else {
                // If CIE had 'z' augmentation without 'L', FDE still carries aug_len (usually 0).
                if (candidate.FdeEnc != DW_EH_PE_absptr || candidate.Personality != 0ULL) {
                    uint64_t aug_len = 0ULL;
                    if (void_dwarf_read_uleb128(&p, rec_end, &aug_len)
                        && aug_len <= static_cast<uint64_t>(rec_end - p)
                    ) {
                        p += aug_len;
                    }
                }
            }
            candidate.PcBegin = pc_begin;
            candidate.PcRange = pc_range;
            candidate.Lsda = lsda;
            candidate.FdeInstStart = p;
            candidate.FdeInstEnd = rec_end;
            *fde_out = candidate;
            return 1;
        }

        p = rec_end;
    }

    return 0;
}

// ====== void_dwarf_step_frame ======

extern "C" int void_dwarf_step_frame(
    const VOID_DWARF_FDE *fde,
    uint64_t target_pc,
    VOID_UNWIND_CONTEXT *ctx
) {
    if (fde == nullptr
        || ctx == nullptr
    ) {
        return 0;
    }

    CfaState initial = {};
    initial.CfaReg = DWARF_REG_RSP;
    initial.CfaOffset = 8LL;
    uint64_t cur_pc = fde->PcBegin;

    if (!exec_cfa_program_private(
        fde->CieInitStart,
        fde->CieInitEnd,
        fde,
        nullptr,
        ~0ULL,
        &cur_pc,
        &initial
    )) {
        return 0;
    }

    CfaState state = initial;
    cur_pc = fde->PcBegin;
    if (!exec_cfa_program_private(
        fde->FdeInstStart,
        fde->FdeInstEnd,
        fde,
        &initial,
        target_pc,
        &cur_pc,
        &state
    )) {
        return 0;
    }

    if (state.CfaReg >= DWARF_REG_COUNT) {
        return 0;
    }
    uint64_t cfa = static_cast<uint64_t>(
        static_cast<int64_t>(ctx->Regs[state.CfaReg]) + state.CfaOffset
    );
    ctx->Cfa = cfa;

    uint64_t next_regs[DWARF_REG_COUNT];
    memcpy(next_regs, ctx->Regs, sizeof(next_regs));
    next_regs[DWARF_REG_RSP] = cfa;

    for (uint32_t r = 0U; r < DWARF_REG_COUNT; ++r) {
        if (r == DWARF_REG_RSP) {
            continue;
        }
        if (state.Regs[r].Kind == RULE_OFFSET) {
            uint64_t addr = static_cast<uint64_t>(
                static_cast<int64_t>(cfa) + state.Regs[r].Value
            );
            next_regs[r] = *reinterpret_cast<const uint64_t *>(static_cast<uintptr_t>(addr));
        } else if (state.Regs[r].Kind == RULE_REGISTER) {
            uint64_t src = static_cast<uint64_t>(state.Regs[r].Value);
            if (src < DWARF_REG_COUNT) {
                next_regs[r] = ctx->Regs[src];
            }
        }
    }

    if (fde->RaReg < DWARF_REG_COUNT) {
        next_regs[DWARF_REG_RIP] = next_regs[fde->RaReg];
    }

    memcpy(ctx->Regs, next_regs, sizeof(next_regs));
    return 1;
}

#ifndef VOIDC_UNWIND_HOST_TEST

// ====== _Unwind_Context accessors ======

extern "C" _Unwind_Word _Unwind_GetGR(struct _Unwind_Context *context, int index) {
    auto *ctx = reinterpret_cast<VOID_UNWIND_CONTEXT *>(context);
    if (ctx == nullptr
        || index < 0
        || static_cast<uint32_t>(index) >= DWARF_REG_COUNT
    ) {
        return 0ULL;
    }
    return ctx->Regs[index];
}

extern "C" void _Unwind_SetGR(
    struct _Unwind_Context *context,
    int index,
    _Unwind_Word new_value
) {
    auto *ctx = reinterpret_cast<VOID_UNWIND_CONTEXT *>(context);
    if (ctx == nullptr
        || index < 0
        || static_cast<uint32_t>(index) >= DWARF_REG_COUNT
    ) {
        return;
    }
    ctx->Regs[index] = new_value;
}

extern "C" _Unwind_Ptr _Unwind_GetIP(struct _Unwind_Context *context) {
    auto *ctx = reinterpret_cast<VOID_UNWIND_CONTEXT *>(context);
    return ctx ? ctx->Regs[DWARF_REG_RIP] : 0ULL;
}

extern "C" void _Unwind_SetIP(struct _Unwind_Context *context, _Unwind_Ptr new_value) {
    auto *ctx = reinterpret_cast<VOID_UNWIND_CONTEXT *>(context);
    if (ctx != nullptr) {
        ctx->Regs[DWARF_REG_RIP] = new_value;
    }
}

extern "C" _Unwind_Ptr _Unwind_GetLanguageSpecificData(struct _Unwind_Context *context) {
    auto *ctx = reinterpret_cast<VOID_UNWIND_CONTEXT *>(context);
    return ctx ? ctx->Lsda : 0ULL;
}

extern "C" _Unwind_Ptr _Unwind_GetRegionStart(struct _Unwind_Context *context) {
    auto *ctx = reinterpret_cast<VOID_UNWIND_CONTEXT *>(context);
    return ctx ? ctx->RegionStart : 0ULL;
}

extern "C" void _Unwind_DeleteException(struct _Unwind_Exception *exc) {
    if (exc != nullptr
        && exc->exception_cleanup != nullptr
    ) {
        exc->exception_cleanup(_URC_FOREIGN_EXCEPTION_CAUGHT, exc);
    }
}

// ====== unwind_phase2_private ======

static _Unwind_Reason_Code unwind_phase2_private(
    struct _Unwind_Exception *exc,
    VOID_UNWIND_CONTEXT *ctx
) {
    for (unsigned int depth = 0U; depth < 256U; ++depth) {
        uint64_t ip = ctx->Regs[DWARF_REG_RIP];
        if (ip == 0ULL) {
            return _URC_FATAL_PHASE2_ERROR;
        }
        VOID_DWARF_FDE fde = {};
        if (!void_dwarf_find_fde(__eh_frame_start, __eh_frame_end, ip - 1ULL, &fde)) {
            return _URC_FATAL_PHASE2_ERROR;
        }
        ctx->RegionStart = fde.PcBegin;
        ctx->Lsda = fde.Lsda;
        ctx->Personality = fde.Personality;

        if (fde.Personality != 0ULL) {
            auto personality = reinterpret_cast<_Unwind_Personality_Fn>(
                static_cast<uintptr_t>(fde.Personality)
            );
            _Unwind_Action action = _UA_CLEANUP_PHASE;
            if (ctx->Regs[DWARF_REG_RSP] == exc->private_2) {
                action |= _UA_HANDLER_FRAME;
            }
            _Unwind_Reason_Code rc = personality(
                1,
                action,
                exc->exception_class,
                exc,
                reinterpret_cast<struct _Unwind_Context *>(ctx)
            );
            if (rc == _URC_INSTALL_CONTEXT) {
                void_unwind_restore_context(ctx);
            }
            if (rc != _URC_CONTINUE_UNWIND) {
                return _URC_FATAL_PHASE2_ERROR;
            }
        }

        if (!void_dwarf_step_frame(&fde, ip - 1ULL, ctx)) {
            return _URC_FATAL_PHASE2_ERROR;
        }
    }
    return _URC_FATAL_PHASE2_ERROR;
}

// ====== void_unwind_raise_impl ======

extern "C" _Unwind_Reason_Code void_unwind_raise_impl(
    struct _Unwind_Exception *exc,
    VOID_UNWIND_CONTEXT *initial_ctx
) {
    if (exc == nullptr
        || initial_ctx == nullptr
    ) {
        return _URC_FATAL_PHASE1_ERROR;
    }

    // Phase 1: search for a handler without mutating initial_ctx.
    VOID_UNWIND_CONTEXT search = *initial_ctx;
    bool found_handler = false;

    for (unsigned int depth = 0U; depth < 256U; ++depth) {
        uint64_t ip = search.Regs[DWARF_REG_RIP];
        if (ip == 0ULL) {
            return _URC_END_OF_STACK;
        }
        VOID_DWARF_FDE fde = {};
        if (!void_dwarf_find_fde(__eh_frame_start, __eh_frame_end, ip - 1ULL, &fde)) {
            return _URC_END_OF_STACK;
        }
        search.RegionStart = fde.PcBegin;
        search.Lsda = fde.Lsda;
        search.Personality = fde.Personality;

        if (fde.Personality != 0ULL) {
            auto personality = reinterpret_cast<_Unwind_Personality_Fn>(
                static_cast<uintptr_t>(fde.Personality)
            );
            _Unwind_Reason_Code rc = personality(
                1,
                _UA_SEARCH_PHASE,
                exc->exception_class,
                exc,
                reinterpret_cast<struct _Unwind_Context *>(&search)
            );
            if (rc == _URC_HANDLER_FOUND) {
                exc->private_1 = fde.Personality;
                exc->private_2 = search.Regs[DWARF_REG_RSP];
                found_handler = true;
                break;
            }
            if (rc != _URC_CONTINUE_UNWIND) {
                return _URC_FATAL_PHASE1_ERROR;
            }
        }

        if (!void_dwarf_step_frame(&fde, ip - 1ULL, &search)) {
            return _URC_FATAL_PHASE1_ERROR;
        }
    }

    if (!found_handler) {
        return _URC_END_OF_STACK;
    }

    // Phase 2: execute cleanups and transfer control to the handler landing pad.
    VOID_UNWIND_CONTEXT phase2 = *initial_ctx;
    return unwind_phase2_private(exc, &phase2);
}

// ====== void_unwind_resume_impl ======

extern "C" void void_unwind_resume_impl(
    struct _Unwind_Exception *exc,
    VOID_UNWIND_CONTEXT *initial_ctx
) {
    if (exc == nullptr
        || initial_ctx == nullptr
    ) {
        abort();
    }
    uint64_t ip = initial_ctx->Regs[DWARF_REG_RIP];
    VOID_DWARF_FDE fde = {};
    if (ip == 0ULL
        || !void_dwarf_find_fde(__eh_frame_start, __eh_frame_end, ip - 1ULL, &fde)
        || !void_dwarf_step_frame(&fde, ip - 1ULL, initial_ctx)
    ) {
        abort();
    }
    (void)unwind_phase2_private(exc, initial_ctx);
    abort();
}

#endif
