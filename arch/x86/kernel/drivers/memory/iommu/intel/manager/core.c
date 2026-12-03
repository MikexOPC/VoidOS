#include "manager.h"

#define X86_VTD_PT_TRACK_MAX 256U

typedef struct {
    uint64_t   Phys;
    uint64_t  *Virt;
} X86_VTD_PT_MAP;

static X86_VTD_PT_MAP vtd_pt_track[X86_VTD_PT_TRACK_MAX];
static uint32_t vtd_pt_track_count;

// ====== read_u16_le_private ======

static uint16_t read_u16_le_private(const uint8_t *p)
{
    return (uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8);
}

// ====== read_u32_le_private ======

static uint32_t read_u32_le_private(const uint8_t *p)
{
    return (uint32_t)p[0]
        | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16)
        | ((uint32_t)p[3] << 24);
}

// ====== read_u64_le_private ======

static uint64_t read_u64_le_private(const uint8_t *p)
{
    return (uint64_t)read_u32_le_private(p)
        | ((uint64_t)read_u32_le_private(p + 4U) << 32);
}

// ====== x86_vtd_parse_dmar ======

// Intel VT-d Spec Rev. 5.0 §8.1-§8.4: ACPI DMAR header, DRHD (type 0), RMRR (type 1).
int x86_vtd_parse_dmar(const uint8_t *bytes, uint32_t length, X86_VTD_DMAR_SUMMARY *out)
{
    if (!bytes || !out || length < 48U || length > X86_VTD_DMAR_MAX_BYTES)
        return 0;
    if (read_u32_le_private(bytes) != X86_VTD_DMAR_SIG)
        return 0;
    uint32_t declared_len = read_u32_le_private(bytes + 4U);
    if (declared_len < 48U || declared_len > length)
        return 0;

    uint8_t sum = 0U;
    for (uint32_t i = 0; i < declared_len; ++i)
        sum = (uint8_t)(sum + bytes[i]);
    if (sum != 0U)
        return 0;

    X86_VTD_DMAR_SUMMARY res = {0};
    res.HostAddressWidth = (uint32_t)bytes[36] + 1U;

    uint32_t pos = 48U;
    while (pos < declared_len) {
        if (declared_len - pos < 4U)
            return 0;
        uint16_t type = read_u16_le_private(bytes + pos);
        uint16_t rec_len = read_u16_le_private(bytes + pos + 2U);
        if (rec_len < 4U || rec_len > declared_len - pos)
            return 0;

        if (type == X86_VTD_DMAR_DRHD) {
            if (rec_len < 16U)
                return 0;
            uint8_t flags = bytes[pos + 4U];
            uint16_t seg = read_u16_le_private(bytes + pos + 6U);
            uint64_t base = read_u64_le_private(bytes + pos + 8U);
            if (!base || (base & 4095ULL) != 0ULL)
                return 0;
            if (res.DrhdCount == 0U || (flags & 1U) != 0U) {
                res.DrhdBase = base;
                res.Segment = seg;
                res.DrhdFlags = flags;
            }
            ++res.DrhdCount;
        } else if (type == X86_VTD_DMAR_RMRR) {
            ++res.RmrrCount;
        }
        pos += rec_len;
    }

    *out = res;
    return 1;
}

// ====== flush_range_private ======

static void flush_range_private(const X86_VTD_MANAGER *mgr, const void *addr, size_t bytes)
{
    if (!mgr->Coherent && mgr->Ops.Clflush)
        mgr->Ops.Clflush(mgr->Ops.Context, addr, bytes);
}

// ====== wait_gsts_bit_private ======

static int wait_gsts_bit_private(const X86_VTD_MANAGER *mgr, uint32_t mask, uint32_t expected)
{
    uint32_t start = 0U;
    uint32_t now = 0U;
    int has_clock = mgr->Ops.ClockRead && mgr->Ops.ClockRead(mgr->Ops.Context, &start);
    uint32_t limit = mgr->Ops.ClockHz ? (mgr->Ops.ClockHz / 10U) : 100000U;
    if (mgr->Ops.ClockMask && limit >= mgr->Ops.ClockMask / 2U)
        limit = mgr->Ops.ClockMask / 4U;

    for (uint32_t spin = 0; spin < 200000U; ++spin) {
        uint32_t gsts = 0U;
        if (!mgr->Ops.Read32(mgr->Ops.Context, X86_VTD_REG_GSTS, &gsts))
            return 0;
        if ((gsts & mask) == expected)
            return 1;
        if (has_clock && mgr->Ops.ClockRead(mgr->Ops.Context, &now) &&
            ((now - start) & mgr->Ops.ClockMask) >= limit)
            break;
    }
    return 0;
}

// ====== invalidate_context_private ======

static int invalidate_context_private(const X86_VTD_MANAGER *mgr, uint32_t domain_id)
{
    uint64_t cmd = X86_VTD_CCMD_ICC;
    if (domain_id == 0U)
        cmd |= X86_VTD_CCMD_GLOBAL;
    else
        cmd |= X86_VTD_CCMD_DOMAIN | ((uint64_t)(domain_id & 0xFFFFU));

    if (!mgr->Ops.Write64(mgr->Ops.Context, X86_VTD_REG_CCMD, cmd))
        return 0;

    for (uint32_t spin = 0; spin < 200000U; ++spin) {
        uint64_t val = 0ULL;
        if (!mgr->Ops.Read64(mgr->Ops.Context, X86_VTD_REG_CCMD, &val))
            return 0;
        if ((val & X86_VTD_CCMD_ICC) == 0ULL)
            return 1;
    }
    return 0;
}

// ====== invalidate_iotlb_private ======

static int invalidate_iotlb_private(const X86_VTD_MANAGER *mgr, uint32_t domain_id)
{
    uint64_t cmd = X86_VTD_IOTLB_IVT | X86_VTD_IOTLB_DR | X86_VTD_IOTLB_DW;
    if (domain_id == 0U)
        cmd |= X86_VTD_IOTLB_GLOBAL;
    else
        cmd |= X86_VTD_IOTLB_DOMAIN | (((uint64_t)(domain_id & 0xFFFFU)) << 32);

    if (!mgr->Ops.Write64(mgr->Ops.Context, mgr->IotlbRegOffset, cmd))
        return 0;

    for (uint32_t spin = 0; spin < 200000U; ++spin) {
        uint64_t val = 0ULL;
        if (!mgr->Ops.Read64(mgr->Ops.Context, mgr->IotlbRegOffset, &val))
            return 0;
        if ((val & X86_VTD_IOTLB_IVT) == 0ULL)
            return 1;
    }
    return 0;
}

// ====== alloc_zero_page_private ======

static uint64_t *alloc_zero_page_private(const X86_VTD_MANAGER *mgr, uint64_t *phys_out)
{
    uint64_t phys = 0ULL;
    void *page = mgr->Ops.AllocPage(mgr->Ops.Context, &phys);
    if (!page || !phys || (phys & 4095ULL) != 0ULL)
        return NULL;
    uint8_t *p = (uint8_t *)page;
    for (uint32_t i = 0; i < 4096U; ++i)
        p[i] = 0U;
    flush_range_private(mgr, page, 4096U);
    *phys_out = phys;
    return (uint64_t *)page;
}

// ====== x86_vtd_manager_init ======

int x86_vtd_manager_init(X86_VTD_MANAGER *mgr, uint64_t drhd_base, const X86_VTD_MGR_OPS *ops)
{
    if (!mgr || !drhd_base || !ops || !ops->Read32 || !ops->Write32 ||
        !ops->Read64 || !ops->Write64 || !ops->AllocPage)
        return 0;

    for (size_t i = 0; i < sizeof(*mgr); ++i)
        ((uint8_t *)mgr)[i] = 0U;
    vtd_pt_track_count = 0U;
    mgr->Ops = *ops;
    mgr->DrhdBase = drhd_base;

    if (!ops->Read64(ops->Context, X86_VTD_REG_CAP, &mgr->Cap) ||
        !ops->Read64(ops->Context, X86_VTD_REG_ECAP, &mgr->Ecap))
        return 0;

    // Intel VT-d 5.0 §10.4.2 CAP.SAGAW [12:8]: bit 10 = 48-bit 4-level, bit 9 = 39-bit 3-level.
    if ((mgr->Cap & (1ULL << 10)) != 0ULL) {
        mgr->Levels = 4U;
        mgr->AwField = 2U;
    } else if ((mgr->Cap & (1ULL << 9)) != 0ULL) {
        mgr->Levels = 3U;
        mgr->AwField = 1U;
    } else {
        return 0;
    }

    uint32_t nd_code = (uint32_t)(mgr->Cap & 7ULL);
    uint32_t hw_domains = 16U << (nd_code * 2U);
    mgr->MaxDomains = hw_domains < X86_VTD_MGR_MAX_DOMAINS ? hw_domains : X86_VTD_MGR_MAX_DOMAINS;
    if (mgr->MaxDomains < 2U)
        return 0;

    // Intel VT-d 5.0 §10.4.3 ECAP: bit 0 = Coherency, bits [17:8] = IRO (IOTLB reg = IRO*16 + 8).
    mgr->Coherent = (uint32_t)(mgr->Ecap & 1ULL);
    uint32_t iro = (uint32_t)((mgr->Ecap >> 8) & 0x3FFULL);
    if (!iro)
        return 0;
    mgr->IotlbRegOffset = iro * 16U + 8U;

    // Allocate global 4 KiB Root Table (all 256 bus entries Present=0 -> deny-by-default).
    mgr->RootTableVirt = alloc_zero_page_private(mgr, &mgr->RootTablePhys);
    if (!mgr->RootTableVirt)
        return 0;

    uint32_t gsts = 0U;
    if (!ops->Read32(ops->Context, X86_VTD_REG_GSTS, &gsts))
        return 0;

    // Publish Root Table Pointer (RTADDR + GCMD.SRTP -> wait GSTS.RTPS).
    if (!ops->Write64(ops->Context, X86_VTD_REG_RTADDR, mgr->RootTablePhys))
        return 0;
    uint32_t cmd_srtp = (gsts & X86_VTD_GSTS_PRESERVE) | X86_VTD_GCMD_SRTP;
    if (!ops->Write32(ops->Context, X86_VTD_REG_GCMD, cmd_srtp) ||
        !wait_gsts_bit_private(mgr, X86_VTD_GSTS_RTPS, X86_VTD_GSTS_RTPS))
        return 0;

    // Global Context-Cache and IOTLB invalidation before enabling translation (§10.4.4).
    if (!invalidate_context_private(mgr, 0U) || !invalidate_iotlb_private(mgr, 0U))
        return 0;

    if (!ops->Read32(ops->Context, X86_VTD_REG_GSTS, &gsts))
        return 0;
    uint32_t cmd_te = (gsts & X86_VTD_GSTS_PRESERVE) | X86_VTD_GCMD_TE;
    if (!ops->Write32(ops->Context, X86_VTD_REG_GCMD, cmd_te) ||
        !wait_gsts_bit_private(mgr, X86_VTD_GSTS_TES, X86_VTD_GSTS_TES))
        return 0;

    mgr->Ready = 1U;
    return 1;
}

// ====== x86_vtd_manager_attach ======

int x86_vtd_manager_attach(X86_VTD_MANAGER *mgr, uint8_t bus, uint8_t dev, uint8_t fn, uint32_t *domain_id_out)
{
    if (!mgr || !mgr->Ready || dev >= 32U || fn >= 8U || !domain_id_out)
        return 0;

    // Return existing domain if BDF was already attached.
    for (uint32_t i = 0; i < mgr->DomainCount; ++i) {
        if (mgr->Domains[i].Active &&
            mgr->Domains[i].Bus == bus &&
            mgr->Domains[i].Device == dev &&
            mgr->Domains[i].Function == fn) {
            *domain_id_out = mgr->Domains[i].DomainId;
            return 1;
        }
    }

    if (mgr->DomainCount + 1U >= mgr->MaxDomains || mgr->DomainCount >= X86_VTD_MGR_MAX_DOMAINS)
        return 0;

    // Allocate Context Table for this bus on demand.
    if (!mgr->ContextVirt[bus]) {
        uint64_t ctx_phys = 0ULL;
        uint64_t *ctx_virt = alloc_zero_page_private(mgr, &ctx_phys);
        if (!ctx_virt)
            return 0;
        mgr->ContextVirt[bus] = ctx_virt;
        mgr->ContextPhys[bus] = ctx_phys;

        // Intel VT-d 5.0 §9.1: Root Entry = { Lo: (CTP | P), Hi: 0 }.
        uint64_t *root_entry = &mgr->RootTableVirt[(size_t)bus * 2U];
        root_entry[1] = 0ULL;
        root_entry[0] = (ctx_phys & ~4095ULL) | 1ULL;
        flush_range_private(mgr, root_entry, 16U);
    }

    uint64_t sl_top_phys = 0ULL;
    uint64_t *sl_top_virt = alloc_zero_page_private(mgr, &sl_top_phys);
    if (!sl_top_virt)
        return 0;

    uint32_t slot = mgr->DomainCount;
    uint32_t did = slot + 1U;
    X86_VTD_MGR_DOMAIN *dom = &mgr->Domains[slot];
    dom->Active = 1U;
    dom->DomainId = did;
    dom->Bus = bus;
    dom->Device = dev;
    dom->Function = fn;
    dom->TopTableVirt = sl_top_virt;
    dom->TopTablePhys = sl_top_phys;
    ++mgr->DomainCount;

    // Intel VT-d 5.0 §9.2: Context Entry = { Lo: (SLPTPTR | T=00b | P=1), Hi: (DID<<8 | AW) }.
    uint32_t devfn = ((uint32_t)dev << 3) | (uint32_t)fn;
    uint64_t *ctx_entry = &mgr->ContextVirt[bus][(size_t)devfn * 2U];
    ctx_entry[1] = (((uint64_t)did & 0xFFFFULL) << 8) | (uint64_t)mgr->AwField;
    ctx_entry[0] = (sl_top_phys & ~4095ULL) | 1ULL;
    flush_range_private(mgr, ctx_entry, 16U);

    if (!invalidate_context_private(mgr, 0U) || !invalidate_iotlb_private(mgr, 0U))
        return 0;

    *domain_id_out = did;
    return 1;
}

// ====== find_domain_private ======

static X86_VTD_MGR_DOMAIN *find_domain_private(X86_VTD_MANAGER *mgr, uint32_t domain_id)
{
    if (!mgr || !mgr->Ready || !domain_id || domain_id > mgr->DomainCount)
        return NULL;
    X86_VTD_MGR_DOMAIN *dom = &mgr->Domains[domain_id - 1U];
    return (dom->Active && dom->DomainId == domain_id) ? dom : NULL;
}

// ====== child_table_map_private ======

static uint64_t *pt_lookup_virt_private(uint64_t phys)
{
    for (uint32_t i = 0; i < vtd_pt_track_count; ++i) {
        if (vtd_pt_track[i].Phys == phys)
            return vtd_pt_track[i].Virt;
    }
    return NULL;
}

static uint64_t *ensure_sl_child_private(const X86_VTD_MANAGER *mgr, uint64_t *parent, uint32_t idx)
{
    uint64_t entry = parent[idx];
    if ((entry & X86_VTD_SL_READ) != 0ULL) {
        return pt_lookup_virt_private(entry & 0x000FFFFFFFFFF000ULL);
    }
    if (vtd_pt_track_count >= X86_VTD_PT_TRACK_MAX)
        return NULL;
    uint64_t child_phys = 0ULL;
    uint64_t *child_virt = alloc_zero_page_private(mgr, &child_phys);
    if (!child_virt)
        return NULL;
    vtd_pt_track[vtd_pt_track_count].Phys = child_phys;
    vtd_pt_track[vtd_pt_track_count].Virt = child_virt;
    ++vtd_pt_track_count;

    parent[idx] = (child_phys & 0x000FFFFFFFFFF000ULL) | X86_VTD_SL_READ | X86_VTD_SL_WRITE;
    flush_range_private(mgr, &parent[idx], sizeof(uint64_t));
    return child_virt;
}

// ====== x86_vtd_manager_map_phys ======

int x86_vtd_manager_map_phys(X86_VTD_MANAGER *mgr, uint32_t domain_id, uint64_t phys_base, uint32_t pages, int writable)
{
    X86_VTD_MGR_DOMAIN *dom = find_domain_private(mgr, domain_id);
    if (!dom || !pages || (phys_base & 4095ULL) != 0ULL)
        return 0;

    uint64_t max_iova = (mgr->Levels == 4U) ? (1ULL << 48) : (1ULL << 39);
    uint64_t leaf_flags = X86_VTD_SL_READ | (writable ? X86_VTD_SL_WRITE : 0ULL);

    for (uint32_t p = 0; p < pages; ++p) {
        uint64_t addr = phys_base + (uint64_t)p * 4096ULL;
        if (addr >= max_iova)
            return 0;

        uint64_t *table = dom->TopTableVirt;
        if (mgr->Levels == 4U) {
            uint32_t l4 = (uint32_t)((addr >> 39) & 0x1FFU);
            table = ensure_sl_child_private(mgr, table, l4);
            if (!table)
                return 0;
        }
        uint32_t l3 = (uint32_t)((addr >> 30) & 0x1FFU);
        table = ensure_sl_child_private(mgr, table, l3);
        if (!table)
            return 0;

        uint32_t l2 = (uint32_t)((addr >> 21) & 0x1FFU);
        table = ensure_sl_child_private(mgr, table, l2);
        if (!table)
            return 0;

        uint32_t l1 = (uint32_t)((addr >> 12) & 0x1FFU);
        table[l1] = (addr & 0x000FFFFFFFFFF000ULL) | leaf_flags;
        flush_range_private(mgr, &table[l1], sizeof(uint64_t));
    }

    return invalidate_iotlb_private(mgr, domain_id);
}

// ====== x86_vtd_manager_fault_status ======

uint32_t x86_vtd_manager_fault_status(const X86_VTD_MANAGER *mgr)
{
    if (!mgr || !mgr->Ready)
        return 0U;
    uint32_t fsts = 0U;
    if (!mgr->Ops.Read32(mgr->Ops.Context, X86_VTD_REG_FSTS, &fsts))
        return 0xFFFFFFFFU;
    return fsts;
}
