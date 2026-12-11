#include <exception>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <typeinfo>
#include <unwind.h>

#include "unwind_dwarf.h"

extern "C" void *void_rtti_upcast(
    const void *obj,
    const std::type_info *thrown_type,
    const std::type_info *catch_type
);
extern "C" void **__voidc_eh_stack_slot(void);

namespace std {

// ====== std::exception ======

exception::~exception() noexcept {}

const char *exception::what() const noexcept {
    return "std::exception";
}

// ====== std::terminate ======

[[noreturn]] void terminate() noexcept {
    abort();
}

} // namespace std

namespace {

// Itanium C++ ABI §2.2.1: "GNUCC++\0" exception class.
constexpr uint64_t CXX_EXCEPTION_CLASS = 0x474E5543432B2B00ULL;

struct alignas(16) CxaException {
    std::type_info         *ExceptionType;
    void                  (*ExceptionDestructor)(void *);
    void                  (*UnexpectedHandler)();
    void                  (*TerminateHandler)();
    CxaException           *NextException;
    int                     HandlerCount;
    int                     HandlerSwitchValue;
    const char             *ActionRecord;
    const char             *LanguageSpecificData;
    void                   *CatchTemp;
    void                   *AdjustedPtr;
    _Unwind_Exception       UnwindHeader;
};

static_assert(sizeof(CxaException) % 16U == 0U, "CxaException must keep thrown object 16-byte aligned");

// Per-thread active caught exception stack stored in TCB (MSR_FS_BASE).
CxaException *&caught_stack_ref() noexcept {
    return *reinterpret_cast<CxaException **>(__voidc_eh_stack_slot());
}

// ====== header_from_thrown / header_from_unwind ======

CxaException *header_from_thrown(void *thrown_obj) noexcept {
    return reinterpret_cast<CxaException *>(thrown_obj) - 1;
}

CxaException *header_from_unwind(_Unwind_Exception *exc) noexcept {
    uintptr_t addr = reinterpret_cast<uintptr_t>(exc) - offsetof(CxaException, UnwindHeader);
    return reinterpret_cast<CxaException *>(addr);
}

void *thrown_from_header(CxaException *hdr) noexcept {
    return static_cast<void *>(hdr + 1);
}

// ====== cxa_cleanup_callback ======

void cxa_cleanup_callback(_Unwind_Reason_Code, _Unwind_Exception *exc) {
    CxaException *hdr = header_from_unwind(exc);
    void *obj = thrown_from_header(hdr);
    if (hdr->ExceptionDestructor != nullptr) {
        hdr->ExceptionDestructor(obj);
    }
    free(hdr);
}

// ====== encoded_size_private ======

size_t encoded_size_private(uint8_t encoding) noexcept {
    switch (encoding & 0x0fU) {
    case DW_EH_PE_udata2:
    case DW_EH_PE_sdata2:
        return 2U;
    case DW_EH_PE_udata4:
    case DW_EH_PE_sdata4:
        return 4U;
    case DW_EH_PE_absptr:
    case DW_EH_PE_udata8:
    case DW_EH_PE_sdata8:
        return 8U;
    default:
        return 0U;
    }
}

} // namespace

// ====== __cxa_allocate_exception ======

extern "C" void *__cxa_allocate_exception(size_t thrown_size) {
    if (thrown_size > (static_cast<size_t>(-1) - sizeof(CxaException))) {
        std::terminate();
    }
    void *raw = calloc(1U, sizeof(CxaException) + thrown_size);
    if (raw == nullptr) {
        std::terminate();
    }
    return thrown_from_header(static_cast<CxaException *>(raw));
}

// ====== __cxa_free_exception ======

extern "C" void __cxa_free_exception(void *thrown_object) {
    if (thrown_object != nullptr) {
        free(header_from_thrown(thrown_object));
    }
}

// ====== __cxa_throw ======

extern "C" void __cxa_throw(
    void *thrown_object,
    std::type_info *tinfo,
    void (*dest)(void *)
) {
    CxaException *hdr = header_from_thrown(thrown_object);
    hdr->ExceptionType = tinfo;
    hdr->ExceptionDestructor = dest;
    hdr->UnwindHeader.exception_class = CXX_EXCEPTION_CLASS;
    hdr->UnwindHeader.exception_cleanup = cxa_cleanup_callback;
    hdr->HandlerCount = 0;
    hdr->AdjustedPtr = thrown_object;

    (void)_Unwind_RaiseException(&hdr->UnwindHeader);
    std::terminate();
}

// ====== __cxa_begin_catch ======

extern "C" void *__cxa_begin_catch(void *exc_ptr) {
    auto *uexc = static_cast<_Unwind_Exception *>(exc_ptr);
    CxaException *hdr = header_from_unwind(uexc);
    if (hdr->HandlerCount < 0) {
        // Re-caught after __cxa_rethrow.
        hdr->HandlerCount = -hdr->HandlerCount;
    } else if (hdr->HandlerCount == 0) {
        CxaException *&stack = caught_stack_ref();
        hdr->NextException = stack;
        stack = hdr;
        hdr->HandlerCount = 1;
    } else {
        ++hdr->HandlerCount;
    }
    return hdr->AdjustedPtr ? hdr->AdjustedPtr : thrown_from_header(hdr);
}

// ====== __cxa_end_catch ======

extern "C" void __cxa_end_catch(void) {
    CxaException *&stack = caught_stack_ref();
    CxaException *hdr = stack;
    if (hdr == nullptr) {
        return;
    }
    if (hdr->HandlerCount < 0) {
        // Exception was rethrown; keep it alive until outer catch finishes.
        hdr->HandlerCount = -hdr->HandlerCount - 1;
        if (hdr->HandlerCount == 0) {
            stack = hdr->NextException;
            hdr->NextException = nullptr;
        }
        return;
    }
    --hdr->HandlerCount;
    if (hdr->HandlerCount == 0) {
        stack = hdr->NextException;
        hdr->NextException = nullptr;
        void *obj = thrown_from_header(hdr);
        if (hdr->ExceptionDestructor != nullptr) {
            hdr->ExceptionDestructor(obj);
        }
        free(hdr);
    }
}

// ====== __cxa_rethrow ======

extern "C" void __cxa_rethrow(void) {
    CxaException *hdr = caught_stack_ref();
    if (hdr == nullptr) {
        std::terminate();
    }
    hdr->HandlerCount = -hdr->HandlerCount;
    (void)_Unwind_RaiseException(&hdr->UnwindHeader);
    std::terminate();
}

// ====== __gxx_personality_v0 ======

// Itanium C++ ABI §2.5 & GCC LSDA (.gcc_except_table) personality routine.
extern "C" _Unwind_Reason_Code __gxx_personality_v0(
    int version,
    _Unwind_Action actions,
    _Unwind_Exception_Class exception_class,
    struct _Unwind_Exception *exception_object,
    struct _Unwind_Context *context
) {
    if (version != 1
        || exception_object == nullptr
        || context == nullptr
    ) {
        return _URC_FATAL_PHASE1_ERROR;
    }

    uint64_t lsda_addr = _Unwind_GetLanguageSpecificData(context);
    if (lsda_addr == 0ULL) {
        return _URC_CONTINUE_UNWIND;
    }

    const uint8_t *p = reinterpret_cast<const uint8_t *>(static_cast<uintptr_t>(lsda_addr));
    const uint8_t *lsda_limit = p + 65536U;
    uint64_t region_start = _Unwind_GetRegionStart(context);
    uint64_t ip = _Unwind_GetIP(context);
    if (ip == 0ULL || ip < region_start + 1ULL) {
        return _URC_CONTINUE_UNWIND;
    }
    uint64_t ip_offset = (ip - 1ULL) - region_start;

    // 1. Parse LSDA header.
    uint8_t lp_enc = *p++;
    uint64_t lp_start = region_start;
    if (lp_enc != DW_EH_PE_omit) {
        if (!void_dwarf_read_encoded(&p, lsda_limit, lp_enc, &lp_start)) {
            return _URC_FATAL_PHASE1_ERROR;
        }
    }

    uint8_t ttype_enc = *p++;
    const uint8_t *ttype_end = nullptr;
    if (ttype_enc != DW_EH_PE_omit) {
        uint64_t ttype_off = 0ULL;
        if (!void_dwarf_read_uleb128(&p, lsda_limit, &ttype_off)) {
            return _URC_FATAL_PHASE1_ERROR;
        }
        ttype_end = p + ttype_off;
    }

    uint8_t cs_enc = *p++;
    uint64_t cs_table_len = 0ULL;
    if (!void_dwarf_read_uleb128(&p, lsda_limit, &cs_table_len)) {
        return _URC_FATAL_PHASE1_ERROR;
    }
    const uint8_t *cs_end = p + cs_table_len;
    const uint8_t *action_table = cs_end;

    // 2. Find call-site entry covering ip_offset.
    uint64_t landing_pad = 0ULL;
    uint64_t action_entry = 0ULL;
    bool cs_found = false;

    while (p < cs_end) {
        uint64_t cs_start = 0ULL;
        uint64_t cs_len = 0ULL;
        uint64_t cs_lp = 0ULL;
        uint64_t cs_act = 0ULL;
        if (!void_dwarf_read_encoded(&p, cs_end, cs_enc, &cs_start)
            || !void_dwarf_read_encoded(&p, cs_end, cs_enc, &cs_len)
            || !void_dwarf_read_encoded(&p, cs_end, cs_enc, &cs_lp)
            || !void_dwarf_read_uleb128(&p, cs_end, &cs_act)
        ) {
            return _URC_FATAL_PHASE1_ERROR;
        }
        if (ip_offset >= cs_start
            && ip_offset < cs_start + cs_len
        ) {
            landing_pad = (cs_lp != 0ULL) ? (lp_start + cs_lp) : 0ULL;
            action_entry = cs_act;
            cs_found = true;
            break;
        }
    }

    if (!cs_found || landing_pad == 0ULL) {
        return _URC_CONTINUE_UNWIND;
    }

    // 3. Cleanup-only landing pad (action_entry == 0).
    if (action_entry == 0ULL) {
        if ((actions & _UA_SEARCH_PHASE) != 0) {
            return _URC_CONTINUE_UNWIND;
        }
        _Unwind_SetGR(context, DWARF_REG_RAX, reinterpret_cast<uint64_t>(exception_object));
        _Unwind_SetGR(context, DWARF_REG_RDX, 0ULL);
        _Unwind_SetIP(context, landing_pad);
        return _URC_INSTALL_CONTEXT;
    }

    // 4. Walk action chain to match catch clauses.
    CxaException *hdr = (exception_class == CXX_EXCEPTION_CLASS)
        ? header_from_unwind(exception_object)
        : nullptr;
    void *thrown_obj = hdr ? thrown_from_header(hdr) : nullptr;
    size_t ttype_entry_size = encoded_size_private(ttype_enc);

    const uint8_t *act = action_table + (action_entry - 1U);
    bool has_cleanup = false;
    int64_t matched_switch = 0LL;
    void *matched_ptr = thrown_obj;
    bool handler_matched = false;

    for (unsigned int step = 0U; step < 64U; ++step) {
        int64_t ttype_idx = 0LL;
        int64_t next_off = 0LL;
        if (!void_dwarf_read_sleb128(&act, lsda_limit, &ttype_idx)) {
            return _URC_FATAL_PHASE1_ERROR;
        }
        const uint8_t *next_field_pos = act;
        if (!void_dwarf_read_sleb128(&act, lsda_limit, &next_off)) {
            return _URC_FATAL_PHASE1_ERROR;
        }

        if (ttype_idx == 0LL) {
            has_cleanup = true;
        } else if (ttype_idx > 0LL
            && ttype_end != nullptr
            && ttype_entry_size > 0U
        ) {
            const uint8_t *entry_ptr = ttype_end - static_cast<size_t>(ttype_idx) * ttype_entry_size;
            uint64_t raw_tinfo = 0ULL;
            if (!void_dwarf_read_encoded(&entry_ptr, ttype_end, ttype_enc, &raw_tinfo)) {
                return _URC_FATAL_PHASE1_ERROR;
            }
            if (raw_tinfo == 0ULL) {
                // catch (...) matches everything.
                matched_switch = ttype_idx;
                matched_ptr = thrown_obj;
                handler_matched = true;
                break;
            }
            if (hdr != nullptr) {
                const auto *catch_type = reinterpret_cast<const std::type_info *>(
                    static_cast<uintptr_t>(raw_tinfo)
                );
                void *upcast = void_rtti_upcast(thrown_obj, hdr->ExceptionType, catch_type);
                if (upcast != nullptr) {
                    matched_switch = ttype_idx;
                    matched_ptr = upcast;
                    handler_matched = true;
                    break;
                }
            }
        }

        if (next_off == 0LL) {
            break;
        }
        act = next_field_pos + next_off;
    }

    if ((actions & _UA_SEARCH_PHASE) != 0) {
        if (handler_matched) {
            if (hdr != nullptr) {
                hdr->AdjustedPtr = matched_ptr;
            }
            return _URC_HANDLER_FOUND;
        }
        return _URC_CONTINUE_UNWIND;
    }

    // Phase 2: install handler or cleanup landing pad.
    if (handler_matched && (actions & _UA_HANDLER_FRAME) != 0) {
        if (hdr != nullptr) {
            hdr->AdjustedPtr = matched_ptr;
        }
        _Unwind_SetGR(context, DWARF_REG_RAX, reinterpret_cast<uint64_t>(exception_object));
        _Unwind_SetGR(context, DWARF_REG_RDX, static_cast<uint64_t>(matched_switch));
        _Unwind_SetIP(context, landing_pad);
        return _URC_INSTALL_CONTEXT;
    }

    if (has_cleanup) {
        _Unwind_SetGR(context, DWARF_REG_RAX, reinterpret_cast<uint64_t>(exception_object));
        _Unwind_SetGR(context, DWARF_REG_RDX, 0ULL);
        _Unwind_SetIP(context, landing_pad);
        return _URC_INSTALL_CONTEXT;
    }

    return _URC_CONTINUE_UNWIND;
}
