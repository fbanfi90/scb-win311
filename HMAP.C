/* HMAP.C - fixed-capacity open-addressing hash map (linear probing). */
#include <string.h>
#include "hmap.h"

int hmap_init(hmap *m, u32 max_entries)
{
    u32 cap = 16;
    u32 i;

    /* Load factor at most 3/4. */
    while (cap - cap / 4 <= max_entries)
        cap <<= 1;

    m->cap = cap;
    m->mask = cap - 1;
    m->count = 0;
    m->keys = (u8 SCB_HUGE *)scb_halloc(cap * 8);
    m->vals = (u32 SCB_HUGE *)scb_halloc(cap * 4);
    m->used = (u8 SCB_HUGE *)scb_halloc(cap);
    if (m->keys == NULL || m->vals == NULL || m->used == NULL)
    {
        hmap_free(m);
        return -1;
    }
    for (i = 0; i < cap; ++i)
        m->used[i] = 0;
    return 0;
}

void hmap_free(hmap *m)
{
    scb_hfree(m->keys);
    scb_hfree(m->vals);
    scb_hfree(m->used);
    m->keys = NULL;
    m->vals = NULL;
    m->used = NULL;
}

static u32 slot_of(const hmap *m, const u8 *k)
{
    u32 h = ((u32)k[0] | ((u32)k[1] << 8) | ((u32)k[2] << 16) |
             ((u32)k[3] << 24)) ^
            ((u32)k[4] | ((u32)k[5] << 8) | ((u32)k[6] << 16) |
             ((u32)k[7] << 24));
    h *= 0x9E3779B1UL;
    h ^= h >> 15;
    return h & m->mask;
}

/* Find the slot holding key, or the empty slot where it would go.
 * An 8-byte key never straddles a 64 KB boundary (8 divides 65536), so
 * a far pointer to it is safe. */
static u32 find(const hmap *m, const u8 *key)
{
    u32 i = slot_of(m, key);
    for (;;)
    {
        if (!m->used[i])
            return i;
        if (memcmp((const u8 *)(m->keys + i * 8), key, 8) == 0)
            return i;
        i = (i + 1) & m->mask;
    }
}

u32 SCB_HUGE *hmap_get(hmap *m, const u8 *key)
{
    u32 i = find(m, key);
    return m->used[i] ? &m->vals[i] : (u32 SCB_HUGE *)0;
}

void hmap_set(hmap *m, const u8 *key, u32 val)
{
    u32 i = find(m, key);
    if (!m->used[i])
    {
        m->used[i] = 1;
        memcpy((u8 *)(m->keys + i * 8), key, 8);
        ++m->count;
    }
    m->vals[i] = val;
}
