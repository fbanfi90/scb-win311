/* SCBCORE.H - SCB mode [AES-128, [.]_tau o SHA-256], bit-compatible with
 * scb.c from https://github.com/fbanfi90/scb (scb_file enc / enc+ / dec).
 *
 * max_count = sigma / 8, max_hash = tau / 8, as in the reference CLI:
 * 1 <= max_count, 1 <= max_hash, max_count + max_hash <= 16.
 */
#ifndef SCBCORE_H
#define SCBCORE_H

#include "scbtypes.h"

#define SCB_OK          0
#define SCB_ERR_SHORT  (-1)     /* input shorter than 16 bytes */
#define SCB_ERR_PARAMS (-2)     /* invalid max_count / max_hash */
#define SCB_ERR_NOMEM  (-8)
#define SCB_ERR_CANCEL (-10)

/* Called every SCB_PROGRESS_STEP blocks; return nonzero to cancel. */
typedef int (*scb_progress_fn)(void *user, u32 done, u32 total);
#define SCB_PROGRESS_STEP 128

typedef struct scb_stats
{
    u32 blocks;     /* number of 16-byte blocks, ceil(len / 16) */
    u32 repeats;    /* blocks encoded / decoded as repetitions */
    u32 distinct;   /* distinct truncated hashes seen */
} scb_stats;

int scb_encrypt(const u8 *key, const u8 SCB_HUGE *ptx, u8 SCB_HUGE *ctx,
                u32 len, int max_count, int max_hash, scb_stats *st,
                scb_progress_fn progress, void *user);

int scb_decrypt(const u8 *key, const u8 SCB_HUGE *ctx, u8 SCB_HUGE *ptx,
                u32 len, int max_count, int max_hash, scb_stats *st,
                scb_progress_fn progress, void *user);

/* Number of complete 16-byte blocks that differ (block_diff in util.h). */
u32 scb_block_diff(const u8 SCB_HUGE *a, const u8 SCB_HUGE *b, u32 len);

/* Bytes of working memory scb_encrypt / scb_decrypt allocate. */
u32 scb_mem_needed(u32 len);

#endif
