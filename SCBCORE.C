/* SCBCORE.C - SCB mode, ported from scb.c to 16-bit-safe C89.
 *
 * Buffers are huge (may exceed 64 KB).  Every 16-byte block starts at a
 * multiple of 16 from the start of its buffer, and 16 divides 65536, so a
 * block never straddles a segment: it is safe to address it with an
 * ordinary far pointer (BLK below), which keeps the inner loops fast.
 *
 * Details of the reference implementation (64-bit size_t) reproduced
 * here for byte-identical output:
 *  - The truncated hash is bytes_to_int(): in[15-i] << 8*i summed in a
 *    64-bit size_t.  Shifts by 64 or more (max_hash > 8) contribute
 *    nothing in the reference build (gcc -O3, verified), so the map key
 *    is the last min(max_hash, 8) bytes of the hash.
 *  - The counter bytes are (count >> 8*j) & 0xFF of a 64-bit count; for
 *    j >= 8 they are 0 in the reference build (verified).  The count
 *    itself never reaches 2^32 here, so bytes j >= 4 are 0 too.
 *  - The decryption map stores pointers into the output buffer (here:
 *    offsets), so a looked-up block is read as it is *now*, which matters
 *    for the final, ciphertext-stolen block.
 */
#include <string.h>
#include "aes.h"
#include "sha256.h"
#include "hmap.h"
#include "scbcore.h"

#define BLK(base, i) ((u8 *)((base) + (u32)(i) * 16))

typedef struct scb_run
{
    aes128_ctx aes;
    const u8 *key;
    int mc, mh;
    hmap map;
    scb_stats *st;
} scb_run;

/* bytes_to_int(in, max) of scb.c as an 8-byte little-endian integer. */
static void fold_hash(const u8 *in, int max, u8 *out)
{
    int i;

    memset(out, 0, 8);
    for (i = 0; i < max && i < 8; ++i)
        out[i] = in[15 - i];
}

static void enc_block(scb_run *r, const u8 *p, u8 *c)
{
    u8 hash[32], key[8], blk[16];
    u32 SCB_HUGE *slot;
    u32 count;
    int j;

    sha256_16(p, hash);
    fold_hash(hash, r->mh, key);
    slot = hmap_get(&r->map, key);

    if (slot == 0)
    {
        aes128_encrypt(&r->aes, p, c);
        hmap_set(&r->map, key, 0);
    }
    else
    {
        count = *slot;
        memcpy(blk, hash, 16);
        for (j = 0; j < r->mc; ++j)
            blk[15 - r->mh - j] = (u8)(j < 4 ? (count >> (8 * j)) & 0xFF : 0);
        for (j = 0; j < 16 - r->mc - r->mh; ++j)
            blk[j] = 0;
        for (j = 0; j < 16; ++j)
            blk[j] ^= r->key[j];
        aes128_encrypt(&r->aes, blk, c);
        *slot = count + 1;
        ++r->st->repeats;
    }
}

static void dec_block(scb_run *r, const u8 *c, u8 SCB_HUGE *out, u32 off)
{
    u8 x[16], hash[32], key[8];
    u8 *p = (u8 *)(out + off);
    u32 SCB_HUGE *slot;
    int j, rep;

    aes128_decrypt(&r->aes, c, p);
    for (j = 0; j < 16; ++j)
        x[j] = (u8)(p[j] ^ r->key[j]);

    rep = 1;
    for (j = 0; j < 16 - (r->mc + r->mh); ++j)
    {
        if (x[j] != 0)
        {
            rep = 0;
            break;
        }
    }

    fold_hash(x, r->mh, key);
    slot = hmap_get(&r->map, key);

    if (rep && slot != 0)
    {
        memmove(p, (u8 *)(out + *slot), 16);
        ++r->st->repeats;
    }
    else
    {
        sha256_16(p, hash);
        fold_hash(hash, r->mh, key);
        hmap_set(&r->map, key, off);
    }
}

static int setup(scb_run *r, const u8 *key, u32 len, int mc, int mh,
                 scb_stats *st)
{
    if (len < 16)
        return SCB_ERR_SHORT;
    if (mc < 1 || mh < 1 || mc + mh > 16)
        return SCB_ERR_PARAMS;
    r->key = key;
    r->mc = mc;
    r->mh = mh;
    r->st = st;
    st->blocks = (len + 15) / 16;
    st->repeats = 0;
    st->distinct = 0;
    aes128_init(&r->aes, key);
    if (hmap_init(&r->map, st->blocks) != 0)
        return SCB_ERR_NOMEM;
    return SCB_OK;
}

static int finish(scb_run *r, int ret)
{
    r->st->distinct = r->map.count;
    hmap_free(&r->map);
    return ret;
}

int scb_encrypt(const u8 *key, const u8 SCB_HUGE *ptx, u8 SCB_HUGE *ctx,
                u32 len, int max_count, int max_hash, scb_stats *st,
                scb_progress_fn progress, void *user)
{
    scb_run r;
    u32 l, i, m;
    u8 block[16];
    int ret = setup(&r, key, len, max_count, max_hash, st);
    if (ret != SCB_OK)
        return ret;

    l = st->blocks;
    for (i = 0; i + 1 < l; ++i)
    {
        enc_block(&r, BLK(ptx, i), BLK(ctx, i));
        if (progress != 0 && (i % SCB_PROGRESS_STEP) == 0 &&
            progress(user, i, l))
            return finish(&r, SCB_ERR_CANCEL);
    }

    m = len % 16;
    if (m == 0)
    {
        enc_block(&r, BLK(ptx, l - 1), BLK(ctx, l - 1));
    }
    else
    {
        /* Ciphertext stealing, exactly as scb.c. */
        memset(block, 0, 16);
        memcpy(BLK(ctx, l - 1), BLK(ctx, l - 2), (unsigned)m);
        memcpy(block, BLK(ptx, l - 1), (unsigned)m);
        memcpy(block + m, BLK(ctx, l - 2) + m, (unsigned)(16 - m));
        enc_block(&r, block, BLK(ctx, l - 2));
    }
    if (progress != 0)
        progress(user, l, l);
    return finish(&r, SCB_OK);
}

int scb_decrypt(const u8 *key, const u8 SCB_HUGE *ctx, u8 SCB_HUGE *ptx,
                u32 len, int max_count, int max_hash, scb_stats *st,
                scb_progress_fn progress, void *user)
{
    scb_run r;
    u32 l, i, m;
    u8 block[16];
    int ret = setup(&r, key, len, max_count, max_hash, st);
    if (ret != SCB_OK)
        return ret;

    l = st->blocks;
    for (i = 0; i + 1 < l; ++i)
    {
        dec_block(&r, BLK(ctx, i), ptx, i * 16);
        if (progress != 0 && (i % SCB_PROGRESS_STEP) == 0 &&
            progress(user, i, l))
            return finish(&r, SCB_ERR_CANCEL);
    }

    m = len % 16;
    if (m == 0)
    {
        dec_block(&r, BLK(ctx, l - 1), ptx, (l - 1) * 16);
    }
    else
    {
        memset(block, 0, 16);
        memcpy(BLK(ptx, l - 1), BLK(ptx, l - 2), (unsigned)m);
        memcpy(block, BLK(ctx, l - 1), (unsigned)m);
        memcpy(block + m, BLK(ptx, l - 2) + m, (unsigned)(16 - m));
        dec_block(&r, block, ptx, (l - 2) * 16);
    }
    if (progress != 0)
        progress(user, l, l);
    return finish(&r, SCB_OK);
}

u32 scb_block_diff(const u8 SCB_HUGE *a, const u8 SCB_HUGE *b, u32 len)
{
    u32 i, n = len / 16, d = 0;
    const u8 *pa;
    const u8 *pb;
    int j;

    /* Written out by hand: memcmp() on BLK() here crashes MSVC 1.x. */
    for (i = 0; i < n; ++i)
    {
        pa = BLK(a, i);
        pb = BLK(b, i);
        for (j = 0; j < 16; ++j)
        {
            if (pa[j] != pb[j])
            {
                ++d;
                break;
            }
        }
    }
    return d;
}

u32 scb_mem_needed(u32 len)
{
    u32 blocks = (len + 15) / 16;
    u32 cap = 16;
    while (cap - cap / 4 <= blocks)
        cap <<= 1;
    return cap * 13;
}
