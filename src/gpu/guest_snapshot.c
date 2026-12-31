#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <emmintrin.h>

#include <stdint.h>

#include "guest_snapshot.h"
#include "kernel.h"
#include "xbox_memory_layout.h"

static int guest_data_span(uint32_t va, size_t bytes, uint64_t *physical)
{
    uint64_t mapped = xbox_GetMappedSize();
    uint64_t end;
    uint64_t relative;
    uint64_t tiled_size = mapped < XBOX_CONTIG_SIZE ? mapped : XBOX_CONTIG_SIZE;

    if (!mapped || !va || !bytes || bytes > XBOX_CONTIG_SIZE)
        return 0;
    end = (uint64_t)va + bytes;
    if (va < XBOX_CONTIG_BASE && (uint64_t)va < mapped * (1ull + XBOX_NUM_MIRRORS)) {
        relative = va % mapped;
        if (end > XBOX_CONTIG_BASE || bytes > mapped - relative)
            return 0;
        *physical = relative;
        return 1;
    }
    if (va >= XBOX_CONTIG_BASE &&
        (uint64_t)va < (uint64_t)XBOX_CONTIG_BASE + XBOX_CONTIG_SIZE) {
        relative = (uint64_t)va - XBOX_CONTIG_BASE;
        if (bytes > XBOX_CONTIG_SIZE - relative)
            return 0;
        *physical = relative;
        return 2;
    }
    if (va >= XBOX_TILED_BASE &&
        (uint64_t)va < (uint64_t)XBOX_TILED_BASE + tiled_size) {
        relative = (uint64_t)va - XBOX_TILED_BASE;
        if (bytes > tiled_size - relative)
            return 0;
        *physical = relative;
        return 2;
    }
    return 0;
}

uint64_t gpu_guest_allocation_identity(uint32_t va, uint32_t *remaining)
{
    uint64_t physical;
    int domain = guest_data_span(va, 1, &physical);

    if (domain == 1)
        return xbox_HeapBlockIdentity((uint32_t)physical, remaining);
    if (domain == 2)
        return xbox_ContiguousBlockIdentity(XBOX_CONTIG_BASE + (uint32_t)physical,
                                            remaining);
    if (remaining)
        *remaining = 0;
    return 0;
}

GuestCopyResult gpu_guest_copy(uint32_t va, size_t bytes, void *destination,
                               int bounds_policy, GuestSpanIdentity *identity)
{
    GuestSpanIdentity before = {0};
    GuestSpanIdentity after = {0};
    uint32_t remaining;
    uint32_t after_remaining;
    uintptr_t offset = (uintptr_t)xbox_GetMemoryOffset();
    uintptr_t host;
    uint64_t physical;
    SIZE_T copied = 0;

    if (!destination || !guest_data_span(va, bytes, &physical) ||
        offset > UINTPTR_MAX - va)
        return GUEST_COPY_INVALID;
    host = offset + va;
    if (bytes > UINTPTR_MAX - host)
        return GUEST_COPY_INVALID;
    before.layout = xbox_MemoryLayoutGeneration();
    if (!before.layout)
        return GUEST_COPY_INVALID;
    before.allocation = gpu_guest_allocation_identity(va, &remaining);
    if (remaining && (!before.allocation || bytes > remaining))
        return GUEST_COPY_SHORT;
    if (bounds_policy != GUEST_BOUNDS_IGNORE) {
        before.bounds = xbox_GuestBoundsIdentity(va, &remaining);
        if (!before.bounds && bounds_policy == GUEST_BOUNDS_REQUIRED)
            return GUEST_COPY_UNREGISTERED;
        if (before.bounds && bytes > remaining)
            return GUEST_COPY_SHORT;
    }
    if (!ReadProcessMemory(GetCurrentProcess(), (const void *)host, destination,
                           bytes, &copied) ||
        copied != bytes)
        return GUEST_COPY_UNREADABLE;
    after.layout = xbox_MemoryLayoutGeneration();
    after.allocation = gpu_guest_allocation_identity(va, &after_remaining);
    if (bounds_policy != GUEST_BOUNDS_IGNORE)
        after.bounds = xbox_GuestBoundsIdentity(va, &remaining);
    if (before.layout != after.layout || before.allocation != after.allocation ||
        before.bounds != after.bounds ||
        (after_remaining && bytes > after_remaining) ||
        (after.bounds && bytes > remaining))
        return GUEST_COPY_CHANGED;
    if (identity)
        *identity = before;
    return GUEST_COPY_OK;
}

int gpu_guest_identity_still_valid(uint32_t va, size_t bytes, int bounds_policy,
                                   const GuestSpanIdentity *expected)
{
    uint32_t remaining;
    uint64_t allocation;
    uint64_t bounds = 0;

    if (!expected || !expected->layout ||
        xbox_MemoryLayoutGeneration() != expected->layout)
        return 0;
    allocation = gpu_guest_allocation_identity(va, &remaining);
    if (allocation != expected->allocation || (remaining && bytes > remaining))
        return 0;
    if (bounds_policy != GUEST_BOUNDS_IGNORE) {
        bounds = xbox_GuestBoundsIdentity(va, &remaining);
        if ((!bounds && bounds_policy == GUEST_BOUNDS_REQUIRED) ||
            (bounds && bytes > remaining))
            return 0;
    }
    return bounds == expected->bounds &&
           xbox_MemoryLayoutGeneration() == expected->layout;
}

/*
 * Whether live guest memory equals the kept bytes. Other threads may write the
 * guest memory meanwhile, so each guest byte is read once. memcmp does not
 * promise that: reading a difference a second time, to order it, could end the
 * comparison as "equal" with the rest unread.
 */
static __declspec(noinline) int live_bytes_equal(const uint8_t *live,
                                                 const uint8_t *kept, size_t bytes)
{
    const __m128i zero = _mm_setzero_si128();
    unsigned i;

    for (; bytes >= 64; bytes -= 64, live += 64, kept += 64) {
        __m128i difference = zero;
        for (i = 0; i < 64; i += 16)
            difference = _mm_or_si128(difference, _mm_xor_si128(
                _mm_loadu_si128((const __m128i *)(live + i)),
                _mm_loadu_si128((const __m128i *)(kept + i))));
        if (_mm_movemask_epi8(_mm_cmpeq_epi8(difference, zero)) != 0xFFFF)
            return 0;
    }
    for (; bytes; --bytes, ++live, ++kept)
        if (*(const volatile uint8_t *)live != *kept)
            return 0;
    return 1;
}

/*
 * A fault while reading [first, end). ReadProcessMemory leaves a guard page
 * armed, but a direct read disarms it, so put the guard back; the caller then
 * takes the checked copy, which rejects the page.
 */
static int live_read_fault(const EXCEPTION_RECORD *record, uintptr_t first,
                           uintptr_t end)
{
    MEMORY_BASIC_INFORMATION info;
    uintptr_t address;
    DWORD old;

    if ((record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION &&
         record->ExceptionCode != EXCEPTION_IN_PAGE_ERROR &&
         record->ExceptionCode != EXCEPTION_GUARD_PAGE) ||
        record->NumberParameters < 2)
        return EXCEPTION_CONTINUE_SEARCH;
    address = record->ExceptionInformation[1];
    if (address < first || address >= end)
        return EXCEPTION_CONTINUE_SEARCH;
    if (record->ExceptionCode == EXCEPTION_GUARD_PAGE &&
        (VirtualQuery((const void *)address, &info, sizeof info) != sizeof info ||
         !VirtualProtect((void *)address, 1, info.Protect | PAGE_GUARD, &old)))
        return EXCEPTION_CONTINUE_SEARCH;
    return EXCEPTION_EXECUTE_HANDLER;
}

static GuestMatch compare_live(uint32_t va, size_t bytes, const void *kept)
{
    const uint8_t *live = (const uint8_t *)((uintptr_t)xbox_GetMemoryOffset() + va);

    __try {
        return live_bytes_equal(live, (const uint8_t *)kept, bytes)
             ? GUEST_MATCH_SAME : GUEST_MATCH_DIFFERENT;
    } __except (live_read_fault(GetExceptionInformation()->ExceptionRecord,
                                (uintptr_t)live, (uintptr_t)live + bytes)) {
        return GUEST_MATCH_UNKNOWN;
    }
}

static int kept_spans_valid(const GuestKeptSpan *spans, unsigned count,
                            int bounds_policy)
{
    uint64_t physical;
    unsigned i;

    for (i = 0; i < count; ++i)
        if (!spans[i].kept || !guest_data_span(spans[i].va, spans[i].bytes, &physical) ||
            !gpu_guest_identity_still_valid(spans[i].va, spans[i].bytes,
                                            bounds_policy, spans[i].identity))
            return 0;
    return count != 0;
}

GuestMatch gpu_guest_compare(const GuestKeptSpan *spans, unsigned count,
                             int bounds_policy, uint64_t *checked_epoch)
{
    uint64_t epoch = xbox_MemoryIdentityEpoch();
    GuestMatch match = GUEST_MATCH_SAME;
    unsigned i;

    if (*checked_epoch != epoch) {
        if (!kept_spans_valid(spans, count, bounds_policy))
            return GUEST_MATCH_UNKNOWN;
        *checked_epoch = epoch;
    }
    for (i = 0; i < count && match == GUEST_MATCH_SAME; ++i)
        match = compare_live(spans[i].va, spans[i].bytes, spans[i].kept);
    /* As the copy does: the same allocation before and after the read. */
    if (xbox_MemoryIdentityEpoch() != epoch &&
        !kept_spans_valid(spans, count, bounds_policy))
        return GUEST_MATCH_UNKNOWN;
    return match;
}
