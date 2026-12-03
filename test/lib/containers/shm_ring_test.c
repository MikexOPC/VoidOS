#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lib/containers/shm_ring.h"

// ====== test_init_and_attach_validation ======

static void test_init_and_attach_validation(void)
{
    _Alignas(64) uint8_t buf[4096];
    OS_SHM_RING_VIEW view;

    // Invalid alignment, non-power-of-two slot counts, invalid slot sizes, undersized buffers.
    assert(os_shm_ring_init(buf + 1, sizeof(buf) - 1, 8U, 64U) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_init(buf, sizeof(buf), 1U, 64U) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_init(buf, sizeof(buf), 3U, 64U) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_init(buf, sizeof(buf), 2048U, 64U) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_init(buf, sizeof(buf), 8U, 8U) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_init(buf, sizeof(buf), 8U, 20U) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_init(buf, OS_SHM_RING_HEADER_BYTES + 8U * 64U - 1U, 8U, 64U) == OS_SHM_RING_ERR_PARAM);

    assert(os_shm_ring_init(buf, sizeof(buf), 8U, 64U) == OS_SHM_RING_OK);
    assert(os_shm_ring_attach(&view, buf, OS_SHM_RING_HEADER_BYTES + 8U * 64U - 1U, 0) == OS_SHM_RING_ERR_CORRUPT);

    // Corrupted magic/version must be rejected on attach.
    OS_SHM_RING_HEADER *hdr = (OS_SHM_RING_HEADER *)buf;
    hdr->Version = 99U;
    assert(os_shm_ring_attach(&view, buf, sizeof(buf), 0) == OS_SHM_RING_ERR_CORRUPT);
    hdr->Version = OS_SHM_RING_VERSION;
    hdr->Magic = 0U;
    assert(os_shm_ring_attach(&view, buf, sizeof(buf), 0) == OS_SHM_RING_ERR_CORRUPT);
}

// ====== test_roundtrip_and_wrap ======

static void test_roundtrip_and_wrap(void)
{
    _Alignas(64) uint8_t buf[4096];
    OS_SHM_RING_VIEW prod;
    OS_SHM_RING_VIEW cons;
    assert(os_shm_ring_init(buf, sizeof(buf), 16U, 128U) == OS_SHM_RING_OK);
    assert(os_shm_ring_attach(&prod, buf, sizeof(buf), 1) == OS_SHM_RING_OK);
    assert(os_shm_ring_attach(&cons, buf, sizeof(buf), 0) == OS_SHM_RING_OK);

    // Role enforcement: consumer cannot push, producer cannot pop.
    uint8_t tmp[128] = {0};
    uint32_t out_len = 0U;
    assert(os_shm_ring_push(&cons, tmp, 4U, NULL) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_pop(&prod, tmp, sizeof(tmp), &out_len) == OS_SHM_RING_ERR_PARAM);
    assert(os_shm_ring_pop(&cons, tmp, sizeof(tmp), &out_len) == OS_SHM_RING_ERR_EMPTY);

    // 10,000 messages across many wrap-arounds with varying payload lengths (0..120).
    for (uint32_t round = 0U; round < 10000U; ++round) {
        uint8_t msg[120];
        uint32_t len = round % 121U;
        for (uint32_t k = 0U; k < len; ++k)
            msg[k] = (uint8_t)((round + k * 17U) & 0xFFU);
        int wake = -1;
        assert(os_shm_ring_push(&prod, msg, len, &wake) == OS_SHM_RING_OK);
        assert(wake == 1);

        uint8_t rx[120];
        memset(rx, 0xCC, sizeof(rx));
        uint32_t rx_len = 0xFFFFFFFFU;
        assert(os_shm_ring_pop(&cons, rx, sizeof(rx), &rx_len) == OS_SHM_RING_OK);
        assert(rx_len == len);
        if (len > 0U)
            assert(memcmp(rx, msg, len) == 0);
    }

    // Fill all 16 slots and verify needs_wake only on first push, then FULL on 17th.
    for (uint32_t i = 0U; i < 16U; ++i) {
        int wake = -1;
        uint8_t b = (uint8_t)i;
        assert(os_shm_ring_push(&prod, &b, 1U, &wake) == OS_SHM_RING_OK);
        assert(wake == (i == 0U ? 1 : 0));
    }
    assert(os_shm_ring_push(&prod, tmp, 1U, NULL) == OS_SHM_RING_ERR_FULL);
    for (uint32_t i = 0U; i < 16U; ++i) {
        uint8_t b = 0xFFU;
        assert(os_shm_ring_pop(&cons, &b, 1U, &out_len) == OS_SHM_RING_OK);
        assert(out_len == 1U && b == (uint8_t)i);
    }
    assert(os_shm_ring_pop(&cons, tmp, sizeof(tmp), &out_len) == OS_SHM_RING_ERR_EMPTY);
}

// ====== test_hostile_toctou_tampering ======

static void test_hostile_toctou_tampering(void)
{
    size_t bytes = os_shm_ring_required_bytes(8U, 64U);
    assert(bytes == OS_SHM_RING_HEADER_BYTES + 8U * 64U);
    uint8_t *buf = (uint8_t *)_aligned_malloc(bytes, 64U);
    assert(buf != NULL);

    OS_SHM_RING_VIEW prod;
    OS_SHM_RING_VIEW cons;
    assert(os_shm_ring_init(buf, bytes, 8U, 64U) == OS_SHM_RING_OK);
    assert(os_shm_ring_attach(&prod, buf, bytes, 1) == OS_SHM_RING_OK);
    assert(os_shm_ring_attach(&cons, buf, bytes, 0) == OS_SHM_RING_OK);

    // 1. Hostile peer overwrites SlotCount & SlotSize in SHM after attach.
    OS_SHM_RING_HEADER *hdr = (OS_SHM_RING_HEADER *)buf;
    hdr->SlotCount = 999999U;
    hdr->SlotSize = 0xFFFFFFFFU;
    uint8_t msg[8] = "SAFE_OK";
    assert(os_shm_ring_push(&prod, msg, 7U, NULL) == OS_SHM_RING_OK);
    uint8_t rx[64] = {0};
    uint32_t rx_len = 0U;
    assert(os_shm_ring_pop(&cons, rx, sizeof(rx), &rx_len) == OS_SHM_RING_OK);
    assert(rx_len == 7U && memcmp(rx, "SAFE_OK", 7U) == 0);

    // 2. Hostile producer sets Head beyond SlotCount -> consumer detects CORRUPT without OOB read.
    hdr->Head = cons.LocalIndex + 8U + 3U;
    assert(os_shm_ring_pop(&cons, rx, sizeof(rx), &rx_len) == OS_SHM_RING_ERR_CORRUPT);

    // 3. Hostile producer writes an out-of-range slot length (> MaxPayload) -> CORRUPT.
    hdr->Head = cons.LocalIndex + 1U;
    uint8_t *slot = buf + OS_SHM_RING_HEADER_BYTES + (size_t)(cons.LocalIndex & 7U) * 64U;
    *(volatile uint32_t *)slot = 57U; // MaxPayload is 64 - 8 = 56
    assert(os_shm_ring_pop(&cons, rx, sizeof(rx), &rx_len) == OS_SHM_RING_ERR_CORRUPT);

    // 4. Buffer too small -> ERR_SMALL without advancing Tail.
    *(volatile uint32_t *)slot = 16U;
    assert(os_shm_ring_pop(&cons, rx, 8U, &rx_len) == OS_SHM_RING_ERR_SMALL);
    assert(os_shm_ring_pop(&cons, rx, 16U, &rx_len) == OS_SHM_RING_OK);
    assert(rx_len == 16U);

    // 5. Hostile consumer corrupts Tail ahead of Head -> producer sees used >= SlotCount -> FULL.
    hdr->Tail = prod.LocalIndex + 5U;
    assert(os_shm_ring_push(&prod, msg, 7U, NULL) == OS_SHM_RING_ERR_FULL);

    _aligned_free(buf);
}

// ====== main ======

int main(void)
{
    test_init_and_attach_validation();
    test_roundtrip_and_wrap();
    test_hostile_toctou_tampering();
    printf("PASS: shm_ring_host\n");
    return 0;
}
