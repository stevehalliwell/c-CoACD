#ifndef COACD_CDT_CAP_SCRATCH_H
#define COACD_CDT_CAP_SCRATCH_H

#include <stddef.h>

typedef struct cdt_cap_scratch {
    unsigned char *data;
    size_t capacity, used, peak;
} cdt_cap_scratch;

/* Borrow a slice. The caller aligns the base to each requested alignment.
   Failed requests leave the cursor unchanged. Live slices never move. */
static inline void *cdt_cap_take(cdt_cap_scratch *scratch, size_t count, size_t width, size_t align)
{
    if (!scratch->data || scratch->used > scratch->capacity || !width || !align) return NULL;
    const size_t pad = (align - scratch->used % align) % align;
    const size_t left = scratch->capacity - scratch->used;
    if (pad > left || count > (left - pad) / width) return NULL;
    void *result = scratch->data + scratch->used + pad;
    scratch->used += pad + count * width;
    if (scratch->used > scratch->peak) scratch->peak = scratch->used;
    return result;
}

#endif
