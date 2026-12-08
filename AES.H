/* AES.H - byte-oriented AES-128 (FIPS-197), safe for 16-bit compilers. */
#ifndef AES_H
#define AES_H

#include "scbtypes.h"

typedef struct aes128_ctx { u8 rk[176]; } aes128_ctx;

void aes128_init(aes128_ctx *ctx, const u8 *key);
void aes128_encrypt(const aes128_ctx *ctx, const u8 *in, u8 *out);
void aes128_decrypt(const aes128_ctx *ctx, const u8 *in, u8 *out);

#endif
