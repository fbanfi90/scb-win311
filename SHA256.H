/* SHA256.H - SHA-256 of a single 16-byte block (all SCB needs). */
#ifndef SHA256_H
#define SHA256_H

#include "scbtypes.h"

/* out receives the full 32-byte digest of the 16 input bytes. */
void sha256_16(const u8 *in, u8 *out);

#endif
