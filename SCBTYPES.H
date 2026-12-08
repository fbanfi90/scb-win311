/* SCBTYPES.H - portable integer types and pointer qualifiers.
 *
 * The SCB core is written in C89 so that it compiles unchanged with
 * Microsoft C/C++ for 16-bit Windows/DOS (int = 16 bits, no 64-bit type)
 * and with any modern compiler (used to test it against the reference CLI).
 */
#ifndef SCBTYPES_H
#define SCBTYPES_H

#ifdef _M_I86                       /* 16-bit Microsoft C */
typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned long  u32;
#define SCB_HUGE _huge              /* buffers may exceed 64 KB */
#else
#include <stdint.h>
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
#define SCB_HUGE
#endif

typedef u8 SCB_HUGE *hbytes;

/* Huge (> 64 KB) memory blocks: GlobalAlloc on Win16, halloc on DOS,
 * malloc elsewhere.  See SCBMEM.C. */
void SCB_HUGE *scb_halloc(u32 size);
void scb_hfree(void SCB_HUGE *p);

#endif
