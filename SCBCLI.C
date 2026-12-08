/* SCBCLI.C - command-line SCB, same core as the Windows GUI.
 *
 *   SCBCLI enc|enc+|dec max_count max_hash key_file in_file out_file
 *
 * Same semantics as scb_file from the reference repository, except that
 * the output file is given explicitly (DOS has 8.3 file names).
 * Builds as a 16-bit DOS program (large model) or with any C compiler.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scbcore.h"

#define CHUNK 16384u

static int read_file(const char *path, u8 SCB_HUGE **buf, u32 *len)
{
    FILE *f = fopen(path, "rb");
    long size;
    u32 done = 0;
    unsigned n;

    if (f == NULL)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0)
    {
        fclose(f);
        return -1;
    }
    *len = (u32)size;
    *buf = (u8 SCB_HUGE *)scb_halloc(*len);
    if (*buf == NULL)
    {
        fclose(f);
        return -2;
    }
    /* Chunks start at multiples of CHUNK, so none straddles 64 KB. */
    while (done < *len)
    {
        n = (unsigned)((*len - done) < CHUNK ? (*len - done) : CHUNK);
        if (fread((u8 *)(*buf + done), 1, n, f) != n)
        {
            fclose(f);
            scb_hfree(*buf);
            return -1;
        }
        done += n;
    }
    fclose(f);
    return 0;
}

static int write_file(const char *path, const u8 SCB_HUGE *buf, u32 len)
{
    FILE *f = fopen(path, "wb");
    u32 done = 0;
    unsigned n;

    if (f == NULL)
        return -1;
    while (done < len)
    {
        n = (unsigned)((len - done) < CHUNK ? (len - done) : CHUNK);
        if (fwrite((u8 *)(buf + done), 1, n, f) != n)
        {
            fclose(f);
            return -1;
        }
        done += n;
    }
    return fclose(f) == 0 ? 0 : -1;
}

int main(int argc, char *argv[])
{
    int mc, mh, ret, check, enc;
    u8 SCB_HUGE *kbuf;
    u8 SCB_HUGE *in;
    u8 SCB_HUGE *out;
    u8 SCB_HUGE *dec;
    u8 key[16];
    u32 klen, len;
    scb_stats st;

    if (argc != 7)
    {
        printf("Usage: SCBCLI enc|enc+|dec max_count max_hash key_file "
               "in_file out_file\n");
        return 1;
    }
    check = strcmp(argv[1], "enc+") == 0;
    enc = check || strcmp(argv[1], "enc") == 0;
    if (!enc && strcmp(argv[1], "dec") != 0)
    {
        printf("Unknown mode \"%s\".\n", argv[1]);
        return 1;
    }
    mc = atoi(argv[2]);
    mh = atoi(argv[3]);
    if (mc < 1 || mc > 16 || mh < 1 || mh > 16)
    {
        printf("max_count and max_hash must be values between 1 and 16.\n");
        return 1;
    }
    if (mc + mh > 16)
    {
        printf("Need max_count + max_hash <= 16.\n");
        return 2;
    }

    if (read_file(argv[4], &kbuf, &klen) != 0)
    {
        printf("Cannot read key file \"%s\".\n", argv[4]);
        return 3;
    }
    if (klen < 16)
    {
        printf("File \"%s\" must contain at least 16 bytes.\n", argv[4]);
        return 4;
    }
    memcpy(key, (u8 *)kbuf, 16);
    scb_hfree(kbuf);

    ret = read_file(argv[5], &in, &len);
    if (ret != 0)
    {
        printf(ret == -2 ? "Out of memory.\n" : "Cannot read \"%s\".\n",
               argv[5]);
        return 5;
    }
    out = (u8 SCB_HUGE *)scb_halloc(len);
    if (out == NULL)
    {
        printf("Out of memory.\n");
        return 8;
    }

    if (enc)
        ret = scb_encrypt(key, in, out, len, mc, mh, &st, 0, 0);
    else
        ret = scb_decrypt(key, in, out, len, mc, mh, &st, 0, 0);
    if (ret != SCB_OK)
    {
        printf(ret == SCB_ERR_SHORT ?
               "Input file must contain at least 16 bytes.\n" :
               "SCB failed (%d).\n", ret);
        return 8;
    }

    if (check)
    {
        dec = (u8 SCB_HUGE *)scb_halloc(len);
        if (dec == NULL ||
            scb_decrypt(key, out, dec, len, mc, mh, &st, 0, 0) != SCB_OK)
        {
            printf("Out of memory.\n");
            return 8;
        }
        printf("ERRORS: %lu\n", (unsigned long)scb_block_diff(in, dec, len));
        scb_hfree(dec);
    }

    if (write_file(argv[6], out, len) != 0)
    {
        printf("Failed to write output file.\n");
        return 9;
    }
    scb_hfree(in);
    scb_hfree(out);
    return 0;
}
