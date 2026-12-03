#include "arch/x86/kernel/drivers/memory/iommu/intel/manager/manager.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL vtd_manager_host line %d: %s\n", __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

#define MOCK_PAGES 64U
static __declspec(align(4096)) uint8_t mock_pool[MOCK_PAGES * 4096U];

typedef struct {
    uint64_t  Cap;
    uint64_t  Ecap;
    uint32_t  Gsts;
    uint64_t  Rtaddr;
    uint32_t  Fsts;
    uint32_t  CcmdCount;
    uint32_t  IotlbCount;
    uint32_t  ClflushCount;
    uint32_t  NextPage;
} MOCK_VTD_HW;

static int mock_r32(void *ctx, uint32_t off, uint32_t *out)
{
    MOCK_VTD_HW *hw = (MOCK_VTD_HW *)ctx;
    if (off == X86_VTD_REG_GSTS) { *out = hw->Gsts; return 1; }
    if (off == X86_VTD_REG_FSTS) { *out = hw->Fsts; return 1; }
    *out = 0U;
    return 1;
}

static int mock_w32(void *ctx, uint32_t off, uint32_t val)
{
    MOCK_VTD_HW *hw = (MOCK_VTD_HW *)ctx;
    if (off == X86_VTD_REG_GCMD) {
        if (val & X86_VTD_GCMD_SRTP)
            hw->Gsts |= X86_VTD_GSTS_RTPS;
        if (val & X86_VTD_GCMD_TE)
            hw->Gsts |= X86_VTD_GSTS_TES;
    }
    return 1;
}

static int mock_r64(void *ctx, uint32_t off, uint64_t *out)
{
    MOCK_VTD_HW *hw = (MOCK_VTD_HW *)ctx;
    if (off == X86_VTD_REG_CAP) { *out = hw->Cap; return 1; }
    if (off == X86_VTD_REG_ECAP) { *out = hw->Ecap; return 1; }
    if (off == X86_VTD_REG_RTADDR) { *out = hw->Rtaddr; return 1; }
    *out = 0ULL;
    return 1;
}

static int mock_w64(void *ctx, uint32_t off, uint64_t val)
{
    MOCK_VTD_HW *hw = (MOCK_VTD_HW *)ctx;
    if (off == X86_VTD_REG_RTADDR)
        hw->Rtaddr = val;
    else if (off == X86_VTD_REG_CCMD && (val & X86_VTD_CCMD_ICC))
        ++hw->CcmdCount;
    else if (off == (0x10U * 16U + 8U) && (val & X86_VTD_IOTLB_IVT))
        ++hw->IotlbCount;
    return 1;
}

static void *mock_alloc_page(void *ctx, uint64_t *phys_out)
{
    MOCK_VTD_HW *hw = (MOCK_VTD_HW *)ctx;
    if (hw->NextPage >= MOCK_PAGES)
        return NULL;
    uint32_t idx = hw->NextPage++;
    *phys_out = 0x200000ULL + (uint64_t)idx * 4096ULL;
    return mock_pool + (size_t)idx * 4096U;
}

static void mock_clflush(void *ctx, const void *addr, size_t bytes)
{
    MOCK_VTD_HW *hw = (MOCK_VTD_HW *)ctx;
    (void)addr;
    (void)bytes;
    ++hw->ClflushCount;
}

static void *phys_to_virt_mock(uint64_t phys)
{
    CHECK(phys >= 0x200000ULL);
    uint64_t idx = (phys - 0x200000ULL) / 4096ULL;
    CHECK(idx < MOCK_PAGES);
    return mock_pool + (size_t)idx * 4096U;
}

static void test_dmar_parser(void)
{
    uint8_t dmar[80];
    memset(dmar, 0, sizeof(dmar));
    dmar[0] = 'D'; dmar[1] = 'M'; dmar[2] = 'A'; dmar[3] = 'R';
    uint32_t len = 64U;
    memcpy(dmar + 4, &len, 4);
    dmar[36] = 38U; // HAW = 39
    // DRHD at offset 48 (16 bytes)
    uint16_t type = 0U, rlen = 16U;
    memcpy(dmar + 48, &type, 2);
    memcpy(dmar + 50, &rlen, 2);
    dmar[52] = 1U; // INCLUDE_PCI_ALL
    uint64_t base = 0xFED90000ULL;
    memcpy(dmar + 56, &base, 8);
    uint8_t sum = 0U;
    for (uint32_t i = 0; i < len; ++i)
        sum = (uint8_t)(sum + dmar[i]);
    dmar[9] = (uint8_t)(0U - sum);

    X86_VTD_DMAR_SUMMARY out = {0};
    CHECK(x86_vtd_parse_dmar(dmar, len, &out));
    CHECK(out.DrhdCount == 1U && out.RmrrCount == 0U && out.DrhdBase == 0xFED90000ULL && out.HostAddressWidth == 39U);

    // Bad checksum must fail.
    dmar[9] ^= 1U;
    CHECK(!x86_vtd_parse_dmar(dmar, len, &out));
}

static void test_multi_device_isolation(void)
{
    MOCK_VTD_HW hw;
    memset(&hw, 0, sizeof(hw));
    // CAP: ND=2 (256 domains), SAGAW bit 9 = 39-bit 3-level.
    hw.Cap = 2ULL | (1ULL << 9);
    // ECAP: C=0 (requires CLFLUSH), IRO=0x10.
    hw.Ecap = (0x10ULL << 8);

    X86_VTD_MGR_OPS ops = {
        &hw, mock_r32, mock_w32, mock_r64, mock_w64, mock_alloc_page, NULL, mock_clflush, NULL, 0U, 0U
    };
    X86_VTD_MANAGER mgr;
    CHECK(x86_vtd_manager_init(&mgr, 0xFED90000ULL, &ops));
    CHECK(mgr.Levels == 3U && mgr.AwField == 1U);
    CHECK((hw.Gsts & (X86_VTD_GSTS_RTPS | X86_VTD_GSTS_TES)) == (X86_VTD_GSTS_RTPS | X86_VTD_GSTS_TES));
    CHECK(hw.CcmdCount >= 1U && hw.IotlbCount >= 1U && hw.ClflushCount >= 1U);

    // Attach two distinct PCI devices (00:02.0 and 00:03.0) -> distinct Domain IDs.
    uint32_t did_a = 0U, did_b = 0U;
    CHECK(x86_vtd_manager_attach(&mgr, 0U, 2U, 0U, &did_a));
    CHECK(x86_vtd_manager_attach(&mgr, 0U, 3U, 0U, &did_b));
    CHECK(did_a == 1U && did_b == 2U);

    // Unattached device 00:04.0 must remain Present=0 (deny-by-default).
    CHECK(mgr.ContextVirt[0][(4U * 8U) * 2U] == 0ULL);

    // Map 0x00500000 (2 pages) ONLY into domain A; verify present in A and absent in B.
    CHECK(x86_vtd_manager_map_phys(&mgr, did_a, 0x00500000ULL, 2U, 1));
    uint64_t *l3_a = mgr.Domains[0].TopTableVirt;
    CHECK((l3_a[0] & X86_VTD_SL_READ) != 0ULL);
    uint64_t *l2_a = (uint64_t *)phys_to_virt_mock(l3_a[0] & ~4095ULL);
    uint64_t *l1_a = (uint64_t *)phys_to_virt_mock(l2_a[2] & ~4095ULL);
    // 0x500000 -> L2 idx 2 (0x400000), L1 idx 0x100 (256)
    CHECK(l1_a[256] == (0x00500000ULL | X86_VTD_SL_READ | X86_VTD_SL_WRITE));
    CHECK(l1_a[257] == (0x00501000ULL | X86_VTD_SL_READ | X86_VTD_SL_WRITE));
    CHECK(l1_a[258] == 0ULL);

    // Domain B must have zero mappings (strict cross-device isolation).
    CHECK(mgr.Domains[1].TopTableVirt[0] == 0ULL);
}

int main(void)
{
    test_dmar_parser();
    test_multi_device_isolation();
    printf("PASS vtd_manager_host\n");
    return 0;
}
