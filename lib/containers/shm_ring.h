#ifndef OS_LIB_CONTAINERS_SHM_RING_H
#define OS_LIB_CONTAINERS_SHM_RING_H

#include <stddef.h>
#include <stdint.h>
#include "lib/memory/copy.h"

#ifdef _MSC_VER
#include <intrin.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

// ====== shm_ring_contract ======

#define OS_SHM_RING_MAGIC         0x564F5352U  // "VOSR"
#define OS_SHM_RING_VERSION       1U
#define OS_SHM_RING_HEADER_BYTES  192U
#define OS_SHM_RING_SLOT_HDR      8U
#define OS_SHM_RING_MIN_SLOTS     2U
#define OS_SHM_RING_MAX_SLOTS     1024U
#define OS_SHM_RING_MIN_SLOT_SIZE 16U
#define OS_SHM_RING_MAX_SLOT_SIZE 4096U

#define OS_SHM_RING_OK            0
#define OS_SHM_RING_ERR_PARAM     (-1)
#define OS_SHM_RING_ERR_EMPTY     (-2)
#define OS_SHM_RING_ERR_FULL      (-3)
#define OS_SHM_RING_ERR_SMALL     (-4)
#define OS_SHM_RING_ERR_CORRUPT   (-5)

typedef struct {
    // Cache line 0 (0..63): immutable configuration written once at init.
    uint32_t  Magic;
    uint32_t  Version;
    uint32_t  SlotCount;
    uint32_t  SlotSize;
    uint32_t  Flags;
    uint32_t  Pad0[11];
    // Cache line 1 (64..127): producer-owned monotonic index.
    uint32_t  Head;
    uint32_t  Pad1[15];
    // Cache line 2 (128..191): consumer-owned monotonic index.
    uint32_t  Tail;
    uint32_t  Pad2[15];
} OS_SHM_RING_HEADER;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(OS_SHM_RING_HEADER) == OS_SHM_RING_HEADER_BYTES, "SHM ring header size");
_Static_assert(offsetof(OS_SHM_RING_HEADER, Head) == 64U, "SHM ring Head cache line");
_Static_assert(offsetof(OS_SHM_RING_HEADER, Tail) == 128U, "SHM ring Tail cache line");
#endif

// Private per-endpoint view: caches validated geometry outside SHM to prevent TOCTOU tampering.
typedef struct {
    volatile OS_SHM_RING_HEADER  *Header;
    uint8_t                      *Data;
    uint32_t                      SlotCount;
    uint32_t                      SlotMask;
    uint32_t                      SlotSize;
    uint32_t                      MaxPayload;
    uint32_t                      LocalIndex;
    uint32_t                      IsProducer;
} OS_SHM_RING_VIEW;

// ====== os_shm_ring_load_acquire_u32 ======

static inline uint32_t os_shm_ring_load_acquire_u32(const volatile uint32_t *ptr)
{
#ifdef _MSC_VER
    // Intel SDM Vol. 3A, §8.2.2 (x86-64 TSO): aligned 32-bit loads have acquire semantics; compiler barrier prevents reordering.
    uint32_t value = *ptr;
    _ReadWriteBarrier();
    return value;
#else
    return __atomic_load_n(ptr, __ATOMIC_ACQUIRE);
#endif
}

// ====== os_shm_ring_store_release_u32 ======

static inline void os_shm_ring_store_release_u32(volatile uint32_t *ptr, uint32_t value)
{
#ifdef _MSC_VER
    // Intel SDM Vol. 3A, §8.2.2 (x86-64 TSO): aligned 32-bit stores have release semantics; compiler barrier prevents reordering.
    _ReadWriteBarrier();
    *ptr = value;
#else
    __atomic_store_n(ptr, value, __ATOMIC_RELEASE);
#endif
}

// ====== os_shm_ring_valid_geometry ======

static inline int os_shm_ring_valid_geometry(uint32_t slot_count, uint32_t slot_size, size_t *total_out)
{
    if (slot_count < OS_SHM_RING_MIN_SLOTS || slot_count > OS_SHM_RING_MAX_SLOTS)
        return 0;
    if ((slot_count & (slot_count - 1U)) != 0U)
        return 0;
    if (slot_size < OS_SHM_RING_MIN_SLOT_SIZE || slot_size > OS_SHM_RING_MAX_SLOT_SIZE)
        return 0;
    if ((slot_size & 7U) != 0U)
        return 0;
    size_t payload_bytes = (size_t)slot_count * (size_t)slot_size;
    if (payload_bytes > SIZE_MAX - OS_SHM_RING_HEADER_BYTES)
        return 0;
    if (total_out)
        *total_out = OS_SHM_RING_HEADER_BYTES + payload_bytes;
    return 1;
}

// ====== os_shm_ring_required_bytes ======

static inline size_t os_shm_ring_required_bytes(uint32_t slot_count, uint32_t slot_size)
{
    size_t total = 0U;
    if (!os_shm_ring_valid_geometry(slot_count, slot_size, &total))
        return 0U;
    return total;
}

// ====== os_shm_ring_init ======

static inline int os_shm_ring_init(void *base, size_t mapped_bytes, uint32_t slot_count, uint32_t slot_size)
{
    if (!base || (((uintptr_t)base & 63U) != 0U))
        return OS_SHM_RING_ERR_PARAM;
    size_t required = 0U;
    if (!os_shm_ring_valid_geometry(slot_count, slot_size, &required) || mapped_bytes < required)
        return OS_SHM_RING_ERR_PARAM;
    os_mem_zero(base, required);
    OS_SHM_RING_HEADER *hdr = (OS_SHM_RING_HEADER *)base;
    hdr->Version = OS_SHM_RING_VERSION;
    hdr->SlotCount = slot_count;
    hdr->SlotSize = slot_size;
    hdr->Flags = 0U;
    hdr->Head = 0U;
    hdr->Tail = 0U;
    os_shm_ring_store_release_u32(&hdr->Magic, OS_SHM_RING_MAGIC);
    return OS_SHM_RING_OK;
}

// ====== os_shm_ring_attach ======

static inline int os_shm_ring_attach(OS_SHM_RING_VIEW *view, void *base, size_t mapped_bytes, int is_producer)
{
    if (!view || !base || (((uintptr_t)base & 63U) != 0U) || mapped_bytes < OS_SHM_RING_HEADER_BYTES)
        return OS_SHM_RING_ERR_PARAM;
    volatile OS_SHM_RING_HEADER *hdr = (volatile OS_SHM_RING_HEADER *)base;
    // Single-fetch immutable header fields into private locals before validating.
    uint32_t magic = os_shm_ring_load_acquire_u32(&hdr->Magic);
    uint32_t version = hdr->Version;
    uint32_t slot_count = hdr->SlotCount;
    uint32_t slot_size = hdr->SlotSize;
    if (magic != OS_SHM_RING_MAGIC || version != OS_SHM_RING_VERSION)
        return OS_SHM_RING_ERR_CORRUPT;
    size_t required = 0U;
    if (!os_shm_ring_valid_geometry(slot_count, slot_size, &required) || mapped_bytes < required)
        return OS_SHM_RING_ERR_CORRUPT;

    view->Header = hdr;
    view->Data = (uint8_t *)base + OS_SHM_RING_HEADER_BYTES;
    view->SlotCount = slot_count;
    view->SlotMask = slot_count - 1U;
    view->SlotSize = slot_size;
    view->MaxPayload = slot_size - OS_SHM_RING_SLOT_HDR;
    view->IsProducer = is_producer ? 1U : 0U;
    view->LocalIndex = is_producer
        ? os_shm_ring_load_acquire_u32(&hdr->Head)
        : os_shm_ring_load_acquire_u32(&hdr->Tail);
    return OS_SHM_RING_OK;
}

// ====== os_shm_ring_push ======

static inline int os_shm_ring_push(OS_SHM_RING_VIEW *view, const void *payload, uint32_t len, int *needs_wake_out)
{
    if (!view || !view->Header || !view->IsProducer || (!payload && len > 0U))
        return OS_SHM_RING_ERR_PARAM;
    if (len > view->MaxPayload)
        return OS_SHM_RING_ERR_PARAM;
    // Use private LocalIndex for Head so a hostile consumer cannot corrupt our write cursor.
    uint32_t head = view->LocalIndex;
    uint32_t tail = os_shm_ring_load_acquire_u32(&view->Header->Tail);
    uint32_t used = head - tail;
    if (used >= view->SlotCount)
        return OS_SHM_RING_ERR_FULL;

    uint8_t *slot = view->Data + (size_t)(head & view->SlotMask) * (size_t)view->SlotSize;
    volatile uint32_t *slot_hdr = (volatile uint32_t *)slot;
    slot_hdr[0] = len;
    slot_hdr[1] = head;
    if (len > 0U)
        os_mem_copy(slot + OS_SHM_RING_SLOT_HDR, payload, (size_t)len);

    uint32_t next_head = head + 1U;
    view->LocalIndex = next_head;
    os_shm_ring_store_release_u32(&view->Header->Head, next_head);
    if (needs_wake_out)
        *needs_wake_out = (used == 0U) ? 1 : 0;
    return OS_SHM_RING_OK;
}

// ====== os_shm_ring_pop ======

static inline int os_shm_ring_pop(OS_SHM_RING_VIEW *view, void *out, uint32_t out_cap, uint32_t *len_out)
{
    if (!view || !view->Header || view->IsProducer || (!out && out_cap > 0U))
        return OS_SHM_RING_ERR_PARAM;
    // Use private LocalIndex for Tail so a hostile producer cannot corrupt our read cursor.
    uint32_t tail = view->LocalIndex;
    uint32_t head = os_shm_ring_load_acquire_u32(&view->Header->Head);
    uint32_t avail = head - tail;
    if (avail == 0U)
        return OS_SHM_RING_ERR_EMPTY;
    if (avail > view->SlotCount)
        return OS_SHM_RING_ERR_CORRUPT;

    const uint8_t *slot = view->Data + (size_t)(tail & view->SlotMask) * (size_t)view->SlotSize;
    // Single-fetch Len into local register before bounds validation (anti-TOCTOU).
    uint32_t len = *(const volatile uint32_t *)slot;
    if (len > view->MaxPayload)
        return OS_SHM_RING_ERR_CORRUPT;
    if (len > out_cap)
        return OS_SHM_RING_ERR_SMALL;
    if (len > 0U)
        os_mem_copy(out, slot + OS_SHM_RING_SLOT_HDR, (size_t)len);
    if (len_out)
        *len_out = len;

    uint32_t next_tail = tail + 1U;
    view->LocalIndex = next_tail;
    os_shm_ring_store_release_u32(&view->Header->Tail, next_tail);
    return OS_SHM_RING_OK;
}

#ifdef __cplusplus
}
#endif

#endif
