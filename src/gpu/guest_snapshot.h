#ifndef BRUTEFORCE_GPU_GUEST_SNAPSHOT_H
#define BRUTEFORCE_GPU_GUEST_SNAPSHOT_H

#include <stddef.h>
#include <stdint.h>

typedef struct GuestSpanIdentity {
    uint64_t layout;
    uint64_t allocation;
    uint64_t bounds;
} GuestSpanIdentity;

typedef enum GuestCopyResult {
    GUEST_COPY_OK,
    GUEST_COPY_INVALID,
    GUEST_COPY_SHORT,
    GUEST_COPY_UNREGISTERED,
    GUEST_COPY_CHANGED,
    GUEST_COPY_UNREADABLE
} GuestCopyResult;

enum GuestBoundsPolicy {
    GUEST_BOUNDS_IGNORE,
    GUEST_BOUNDS_REQUIRED,
    GUEST_BOUNDS_TRACK_IF_REGISTERED
};

/* Guest bytes kept earlier by gpu_guest_copy, with the identity it gave. */
typedef struct GuestKeptSpan {
    uint32_t va;
    size_t bytes;
    const void *kept;
    const GuestSpanIdentity *identity;
} GuestKeptSpan;

typedef enum GuestMatch {
    GUEST_MATCH_UNKNOWN,        /* not the same allocation any more, or unreadable */
    GUEST_MATCH_DIFFERENT,
    GUEST_MATCH_SAME
} GuestMatch;

GuestCopyResult gpu_guest_copy(uint32_t va, size_t bytes, void *destination,
                               int bounds_policy, GuestSpanIdentity *identity);
uint64_t gpu_guest_allocation_identity(uint32_t va, uint32_t *remaining);
int gpu_guest_identity_still_valid(uint32_t va, size_t bytes, int bounds_policy,
                                   const GuestSpanIdentity *expected);

/*
 * Compare guest memory with kept bytes, every byte, without copying it first.
 * SAME means what a gpu_guest_copy of each span followed by a comparison of its
 * bytes and identity would have found. It never reports a problem: after UNKNOWN,
 * take the checked copy, which rejects the range or explains why.
 *
 * *checked_epoch holds the identity epoch at which these identities were last
 * found valid; start with 0. Nothing is looked up again until the epoch moves.
 */
GuestMatch gpu_guest_compare(const GuestKeptSpan *spans, unsigned count,
                             int bounds_policy, uint64_t *checked_epoch);

#endif
