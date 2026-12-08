/* HMAP.H - fixed-capacity open-addressing hash map: 8-byte key -> u32.
 *
 * Replaces tidwall's hashmap.c from the reference code.  The table never
 * grows: it is sized once for the maximum number of entries (one per
 * 16-byte block), and lives in huge memory so it can exceed 64 KB.
 */
#ifndef HMAP_H
#define HMAP_H

#include "scbtypes.h"

typedef struct hmap
{
    u32 cap;                /* power of two, > max entries */
    u32 mask;
    u32 count;
    u8  SCB_HUGE *keys;     /* cap * 8 bytes */
    u32 SCB_HUGE *vals;     /* cap * 4 bytes */
    u8  SCB_HUGE *used;     /* cap bytes */
} hmap;

int  hmap_init(hmap *m, u32 max_entries);   /* 0 = ok, -1 = no memory */
void hmap_free(hmap *m);

/* Pointer to the value stored for key, or NULL if absent. */
u32 SCB_HUGE *hmap_get(hmap *m, const u8 *key);

/* Insert or replace. */
void hmap_set(hmap *m, const u8 *key, u32 val);

#endif
