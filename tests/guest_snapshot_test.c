/* Comparing guest memory with kept bytes where it lies: the answers must be the
 * ones a checked copy and a comparison would give, on synthetic memory only. */
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gpu/guest_snapshot.h"
#include "kernel.h"
#include "xbox_memory_layout.h"

typedef void (*recomp_func_t)(void);

recomp_func_t recomp_lookup(uint32_t address) { (void)address; return NULL; }
recomp_func_t recomp_lookup_manual(uint32_t address) { (void)address; return NULL; }

#define CHECK(ok, what) do { \
    if (!(ok)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, (what)); return 0; } \
} while (0)

enum { PAGE = 4096, TRACK = GUEST_BOUNDS_TRACK_IF_REGISTERED };

typedef struct Kept {
    uint32_t va;
    size_t bytes;
    uint8_t *copy;
    GuestSpanIdentity identity;
    uint64_t epoch;
} Kept;

static uint8_t *guest(uint32_t va)
{
    return (uint8_t *)((uintptr_t)xbox_GetMemoryOffset() + va);
}

static int keep(Kept *kept, uint32_t va, size_t bytes)
{
    kept->va = va;
    kept->bytes = bytes;
    kept->epoch = 0;
    free(kept->copy);
    kept->copy = malloc(bytes);
    return kept->copy && gpu_guest_copy(va, bytes, kept->copy, TRACK,
                                        &kept->identity) == GUEST_COPY_OK;
}

static GuestMatch compare(Kept *kept)
{
    GuestKeptSpan span;
    span.va = kept->va;
    span.bytes = kept->bytes;
    span.kept = kept->copy;
    span.identity = &kept->identity;
    return gpu_guest_compare(&span, 1, TRACK, &kept->epoch);
}

/* What the renderers did before: copy, then compare identity and bytes. */
static int copy_then_compare(const Kept *kept)
{
    GuestSpanIdentity now;
    uint8_t *copy = malloc(kept->bytes);
    int same = copy && gpu_guest_copy(kept->va, kept->bytes, copy, TRACK, &now) ==
                           GUEST_COPY_OK &&
               now.layout == kept->identity.layout &&
               now.allocation == kept->identity.allocation &&
               now.bounds == kept->identity.bounds &&
               !memcmp(copy, kept->copy, kept->bytes);
    free(copy);
    return same;
}

static void fill(uint32_t va, size_t bytes)
{
    size_t i;
    for (i = 0; i < bytes; ++i)
        guest(va)[i] = (uint8_t)(i * 167u + (i >> 8));
}

static int test_every_byte(uint32_t block)
{
    Kept kept = {0};
    size_t bytes, at;

    fill(block, 53248 + 256);
    for (bytes = 1; bytes <= 200; ++bytes) {
        uint32_t va = block + (uint32_t)(bytes * 7 % 61);
        CHECK(keep(&kept, va, bytes) && compare(&kept) == GUEST_MATCH_SAME,
              "unchanged bytes match at any size and alignment");
        for (at = 0; at < bytes; ++at) {
            guest(va)[at] ^= 0x10;
            CHECK(compare(&kept) == GUEST_MATCH_DIFFERENT, "one changed bit is seen");
            guest(va)[at] ^= 0x10;
        }
        guest(va - 1)[0] ^= 1;
        guest(va)[bytes] ^= 1;
        CHECK(compare(&kept) == GUEST_MATCH_SAME, "bytes outside the range do not count");
        guest(va - 1)[0] ^= 1;
        guest(va)[bytes] ^= 1;
    }
    CHECK(keep(&kept, block, 53248), "keep a texture of the usual size");
    for (at = 0; at < 53248; at += 331) {
        guest(block)[at] ^= 0x80;
        CHECK(compare(&kept) == GUEST_MATCH_DIFFERENT && !copy_then_compare(&kept),
              "a change anywhere in a larger range is seen");
        guest(block)[at] ^= 0x80;
        CHECK(compare(&kept) == GUEST_MATCH_SAME && copy_then_compare(&kept),
              "and its return too");
    }
    free(kept.copy);
    return 1;
}

static int test_two_spans(uint32_t block)
{
    GuestSpanIdentity identity[2];
    uint8_t copies[2][512];
    GuestKeptSpan spans[2];
    uint64_t epoch = 0;
    unsigned i;

    fill(block, 4 * PAGE);
    for (i = 0; i < 2; ++i) {
        spans[i].va = block + i * 2 * PAGE;
        spans[i].bytes = sizeof copies[i];
        spans[i].kept = copies[i];
        spans[i].identity = &identity[i];
        CHECK(gpu_guest_copy(spans[i].va, spans[i].bytes, copies[i], TRACK,
                             &identity[i]) == GUEST_COPY_OK, "keep a source and a palette");
    }
    CHECK(gpu_guest_compare(spans, 2, TRACK, &epoch) == GUEST_MATCH_SAME, "both match");
    for (i = 0; i < 2; ++i) {
        guest(spans[i].va)[511] ^= 1;
        CHECK(gpu_guest_compare(spans, 2, TRACK, &epoch) == GUEST_MATCH_DIFFERENT,
              "a change in either range is seen");
        guest(spans[i].va)[511] ^= 1;
    }
    CHECK(gpu_guest_compare(spans, 0, TRACK, &epoch) != GUEST_MATCH_DIFFERENT,
          "no range differs from nothing");
    return 1;
}

static int guarded(uint32_t va)
{
    MEMORY_BASIC_INFORMATION info;
    return VirtualQuery(guest(va), &info, sizeof info) == sizeof info &&
           (info.Protect & PAGE_GUARD) != 0;
}

static int test_protection(uint32_t block)
{
    static const DWORD protections[] = { PAGE_READWRITE | PAGE_GUARD, PAGE_NOACCESS };
    Kept kept = {0};
    DWORD old, ignored;
    unsigned i, page, again;

    fill(block, 4 * PAGE);
    CHECK(keep(&kept, block + 100, 3 * PAGE) && compare(&kept) == GUEST_MATCH_SAME,
          "keep a range over four pages");
    for (i = 0; i < 2; ++i)
        for (page = 0; page < 4; ++page) {
            CHECK(VirtualProtect(guest(block + page * PAGE), PAGE, protections[i], &old),
                  "protect one page");
            for (again = 0; again < 3; ++again) {
                CHECK(compare(&kept) == GUEST_MATCH_UNKNOWN,
                      "a page that may not be read is no match, every time");
                CHECK(i || guarded(block + page * PAGE), "a guard page stays guarded");
                CHECK(!copy_then_compare(&kept), "and the checked copy rejects it");
            }
            CHECK(VirtualProtect(guest(block + page * PAGE), PAGE, old, &ignored),
                  "restore the page");
            CHECK(compare(&kept) == GUEST_MATCH_SAME, "the range matches again");
        }
    CHECK(VirtualProtect(guest(block), PAGE, PAGE_READONLY, &old) &&
          compare(&kept) == GUEST_MATCH_SAME &&
          VirtualProtect(guest(block), PAGE, old, &ignored), "read-only memory can be read");
    free(kept.copy);
    return 1;
}

static int test_lifetimes(void)
{
    Kept kept = {0}, mirrored = {0};
    uint32_t heap = xbox_HeapAlloc(2 * PAGE, PAGE), other;
    uint64_t epoch;

    CHECK(heap, "allocate a heap texture");
    fill(heap, PAGE);
    CHECK(keep(&kept, heap + 64, 1024) && compare(&kept) == GUEST_MATCH_SAME &&
          keep(&mirrored, heap + 64 + (uint32_t)xbox_GetMappedSize(), 1024) &&
          compare(&mirrored) == GUEST_MATCH_SAME, "keep it and its RAM mirror");
    epoch = kept.epoch;
    CHECK(epoch == xbox_MemoryIdentityEpoch() && compare(&kept) == GUEST_MATCH_SAME &&
          kept.epoch == epoch, "the lookup is remembered while no allocation changes");
    other = xbox_HeapAlloc(256, 16);
    CHECK(other && xbox_MemoryIdentityEpoch() != epoch &&
          compare(&kept) == GUEST_MATCH_SAME && kept.epoch != epoch,
          "another allocation only costs a new lookup");
    CHECK(xbox_GuestBoundsRegister(heap + 64, 1024) &&
          compare(&kept) == GUEST_MATCH_UNKNOWN && !copy_then_compare(&kept),
          "newly registered bounds are a new identity");
    CHECK(xbox_GuestBoundsUnregister(heap + 64) && compare(&kept) == GUEST_MATCH_SAME,
          "removing them restores the old one");
    guest(heap + 64)[5] ^= 1;
    CHECK(compare(&mirrored) == GUEST_MATCH_DIFFERENT, "a write shows through the mirror");
    guest(heap + 64)[5] ^= 1;
    xbox_HeapFree(heap);
    CHECK(compare(&kept) == GUEST_MATCH_UNKNOWN && !copy_then_compare(&kept) &&
          compare(&mirrored) == GUEST_MATCH_UNKNOWN, "freed memory is no match");
    CHECK(xbox_HeapAlloc(2 * PAGE, PAGE) == heap, "reuse the same address");
    fill(heap, PAGE);
    CHECK(!memcmp(guest(heap + 64), kept.copy, 1024) &&
          compare(&kept) == GUEST_MATCH_UNKNOWN && !copy_then_compare(&kept) &&
          compare(&kept) == GUEST_MATCH_UNKNOWN, "nor is reused memory with equal bytes");
    free(kept.copy);
    free(mirrored.copy);
    return 1;
}

typedef struct Writer {
    uint32_t va;
    volatile LONG stop;
} Writer;

static DWORD WINAPI toggle_bytes(void *context)
{
    Writer *writer = context;
    volatile uint8_t *at = guest(writer->va);
    while (!writer->stop) {
        *at ^= 0xFF;
        at[64] ^= 0xFF;
    }
    return 0;
}

static DWORD WINAPI change_allocations(void *context)
{
    Writer *writer = context;
    while (!writer->stop)
        xbox_HeapFree(xbox_HeapAlloc(64, 16));
    return 0;
}

static int run_against(LPTHREAD_START_ROUTINE work, uint32_t va, Kept *kept,
                       GuestMatch expected)
{
    Writer writer;
    HANDLE thread;
    unsigned i, wrong = 0;

    writer.va = va;
    writer.stop = 0;
    thread = CreateThread(NULL, 0, work, &writer, 0, NULL);
    if (!thread)
        return 0;
    for (i = 0; i < 400000; ++i)
        wrong += compare(kept) != expected;
    InterlockedExchange(&writer.stop, 1);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    return wrong == 0;
}

static int test_other_threads(uint32_t block)
{
    Kept kept = {0};

    fill(block, PAGE);
    CHECK(keep(&kept, block, 1024), "keep a range that another thread writes");
    guest(block)[1023] ^= 1;
    CHECK(run_against(toggle_bytes, block, &kept, GUEST_MATCH_DIFFERENT),
          "bytes that come and go never hide a lasting difference");
    fill(block, PAGE);
    CHECK(run_against(change_allocations, 0, &kept, GUEST_MATCH_SAME),
          "allocations elsewhere never make an unchanged range uncertain");
    free(kept.copy);
    return 1;
}

int main(int argc, char **argv)
{
    Kept kept = {0};
    FILE *file;
    long length;
    void *image;
    uint32_t block;

    if (argc != 2 || !(file = fopen(argv[1], "rb"))) {
        fprintf(stderr, "usage: guest_snapshot_test <synthetic.xbe>\n");
        return 2;
    }
    fseek(file, 0, SEEK_END);
    length = ftell(file);
    fseek(file, 0, SEEK_SET);
    image = malloc((size_t)length);
    if (!image || fread(image, 1, (size_t)length, file) != (size_t)length ||
        !xbox_MemoryLayoutInit(image, (size_t)length)) {
        fprintf(stderr, "cannot prepare guest memory\n");
        return 2;
    }
    fclose(file);
    free(image);
    block = xbox_ContiguousAlloc(64 * PAGE, PAGE);
    if (!block || !test_every_byte(block + 64) || !test_two_spans(block) ||
        !test_protection(block) || !test_lifetimes() || !test_other_threads(block))
        return 1;
    if (!keep(&kept, block, 256) || compare(&kept) != GUEST_MATCH_SAME)
        return 1;
    xbox_MemoryLayoutShutdown();
    if (compare(&kept) != GUEST_MATCH_UNKNOWN) {
        fprintf(stderr, "FAIL: memory that is no longer mapped must not match\n");
        return 1;
    }
    puts("guest memory compared in place: ok");
    return 0;
}
