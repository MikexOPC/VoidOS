#include <stddef.h>
#include <stdint.h>
#include <typeinfo>

// Itanium C++ ABI §2.9.4, §2.9.5, §2.9.7: RTTI descriptors and __dynamic_cast.
namespace std {

// ====== std::type_info::~type_info ======

type_info::~type_info() {}

} // namespace std

namespace __cxxabiv1 {

class __fundamental_type_info : public std::type_info {
public:
    ~__fundamental_type_info() override;
};

class __array_type_info : public std::type_info {
public:
    ~__array_type_info() override;
};

class __function_type_info : public std::type_info {
public:
    ~__function_type_info() override;
};

class __enum_type_info : public std::type_info {
public:
    ~__enum_type_info() override;
};

class __class_type_info : public std::type_info {
public:
    ~__class_type_info() override;

    virtual bool __search_public_base(
        const void *obj,
        const __class_type_info *dst,
        const void **found_out,
        bool *ambiguous_out
    ) const;
};

class __si_class_type_info : public __class_type_info {
public:
    ~__si_class_type_info() override;

    const __class_type_info *__base_type;

    bool __search_public_base(
        const void *obj,
        const __class_type_info *dst,
        const void **found_out,
        bool *ambiguous_out
    ) const override;
};

struct __base_class_type_info {
    const __class_type_info *__base_type;
    long                     __offset_flags;

    enum __offset_flags_masks {
        __virtual_mask = 0x1,
        __public_mask  = 0x2,
        __offset_shift = 8
    };
};

class __vmi_class_type_info : public __class_type_info {
public:
    ~__vmi_class_type_info() override;

    unsigned int            __flags;
    unsigned int            __base_count;
    __base_class_type_info  __base_info[1];

    enum __flags_masks {
        __non_diamond_repeat_mask = 0x1,
        __diamond_shaped_mask     = 0x2
    };

    bool __search_public_base(
        const void *obj,
        const __class_type_info *dst,
        const void **found_out,
        bool *ambiguous_out
    ) const override;
};

class __pbase_type_info : public std::type_info {
public:
    ~__pbase_type_info() override;

    unsigned int          __flags;
    const std::type_info *__pointee;
};

class __pointer_type_info : public __pbase_type_info {
public:
    ~__pointer_type_info() override;
};

class __pointer_to_member_type_info : public __pbase_type_info {
public:
    ~__pointer_to_member_type_info() override;

    const __class_type_info *__context;
};

// ====== out-of-line key functions (emit ABI vtables) ======

__fundamental_type_info::~__fundamental_type_info() {}
__array_type_info::~__array_type_info() {}
__function_type_info::~__function_type_info() {}
__enum_type_info::~__enum_type_info() {}
__class_type_info::~__class_type_info() {}
__si_class_type_info::~__si_class_type_info() {}
__vmi_class_type_info::~__vmi_class_type_info() {}
__pbase_type_info::~__pbase_type_info() {}
__pointer_type_info::~__pointer_type_info() {}
__pointer_to_member_type_info::~__pointer_to_member_type_info() {}

// ====== record_match_private ======

static void record_match_private(
    const void *candidate,
    const void **found_out,
    bool *ambiguous_out
) {
    if (*found_out == nullptr) {
        *found_out = candidate;
    } else if (*found_out != candidate) {
        *ambiguous_out = true;
    }
}

// ====== __class_type_info::__search_public_base ======

bool __class_type_info::__search_public_base(
    const void *obj,
    const __class_type_info *dst,
    const void **found_out,
    bool *ambiguous_out
) const {
    if (*this == *dst) {
        record_match_private(obj, found_out, ambiguous_out);
        return true;
    }
    return false;
}

// ====== __si_class_type_info::__search_public_base ======

bool __si_class_type_info::__search_public_base(
    const void *obj,
    const __class_type_info *dst,
    const void **found_out,
    bool *ambiguous_out
) const {
    if (*this == *dst) {
        record_match_private(obj, found_out, ambiguous_out);
        return true;
    }
    if (__base_type == nullptr) {
        return false;
    }
    return __base_type->__search_public_base(obj, dst, found_out, ambiguous_out);
}

// ====== __vmi_class_type_info::__search_public_base ======

bool __vmi_class_type_info::__search_public_base(
    const void *obj,
    const __class_type_info *dst,
    const void **found_out,
    bool *ambiguous_out
) const {
    if (*this == *dst) {
        record_match_private(obj, found_out, ambiguous_out);
        return true;
    }

    bool any_found = false;
    for (unsigned int i = 0U; i < __base_count; ++i) {
        const __base_class_type_info &base = __base_info[i];
        if ((base.__offset_flags & __base_class_type_info::__public_mask) == 0
            || base.__base_type == nullptr
        ) {
            continue;
        }
        ptrdiff_t offset = static_cast<ptrdiff_t>(
            base.__offset_flags >> __base_class_type_info::__offset_shift
        );
        if ((base.__offset_flags & __base_class_type_info::__virtual_mask) != 0) {
            const char *vtable_ptr = *reinterpret_cast<const char *const *>(obj);
            offset = *reinterpret_cast<const ptrdiff_t *>(vtable_ptr + offset);
        }
        const void *base_obj = reinterpret_cast<const char *>(obj) + offset;
        if (base.__base_type->__search_public_base(base_obj, dst, found_out, ambiguous_out)) {
            any_found = true;
            if (*ambiguous_out) {
                return true;
            }
        }
    }
    return any_found;
}

} // namespace __cxxabiv1

// ====== __dynamic_cast ======

// Itanium C++ ABI §2.9.7: dynamic_cast runtime entry point.
extern "C" void *__dynamic_cast(
    const void *sub,
    const __cxxabiv1::__class_type_info *src,
    const __cxxabiv1::__class_type_info *dst,
    ptrdiff_t src2dst_offset
) {
    (void)src;
    (void)src2dst_offset;
    if (sub == nullptr
        || dst == nullptr
    ) {
        return nullptr;
    }

    // Itanium C++ ABI §2.5.2: vtable[-2] = offset_to_top, vtable[-1] = complete object type_info.
    const uintptr_t *vtable = *reinterpret_cast<const uintptr_t *const *>(sub);
    ptrdiff_t offset_to_top = static_cast<ptrdiff_t>(vtable[-2]);
    const auto *whole_type = reinterpret_cast<const __cxxabiv1::__class_type_info *>(vtable[-1]);
    const void *whole_ptr = reinterpret_cast<const char *>(sub) + offset_to_top;

    if (whole_type == nullptr) {
        return nullptr;
    }
    if (*whole_type == *dst) {
        return const_cast<void *>(whole_ptr);
    }

    const void *found = nullptr;
    bool ambiguous = false;
    (void)whole_type->__search_public_base(whole_ptr, dst, &found, &ambiguous);
    if (ambiguous) {
        return nullptr;
    }
    return const_cast<void *>(found);
}

// ====== void_rtti_upcast ======

extern "C" void *void_rtti_upcast(
    const void *obj,
    const std::type_info *thrown_type,
    const std::type_info *catch_type
) {
    if (obj == nullptr
        || thrown_type == nullptr
        || catch_type == nullptr
    ) {
        return nullptr;
    }
    if (*thrown_type == *catch_type) {
        return const_cast<void *>(obj);
    }
    // Check if thrown_type and catch_type are class types (via dynamic_cast on type_info itself).
    const auto *src_cls = dynamic_cast<const __cxxabiv1::__class_type_info *>(thrown_type);
    const auto *dst_cls = dynamic_cast<const __cxxabiv1::__class_type_info *>(catch_type);
    if (src_cls == nullptr
        || dst_cls == nullptr
    ) {
        return nullptr;
    }
    const void *found = nullptr;
    bool ambiguous = false;
    (void)src_cls->__search_public_base(obj, dst_cls, &found, &ambiguous);
    if (ambiguous) {
        return nullptr;
    }
    return const_cast<void *>(found);
}
