/* SCBMEM.C - huge memory allocation for each platform. */
#include "scbtypes.h"

#if defined(SCB_WIN16)

#include <windows.h>

void SCB_HUGE *scb_halloc(u32 size)
{
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, size ? size : 1);
    if (h == NULL)
        return NULL;
    return (void SCB_HUGE *)GlobalLock(h);
}

void scb_hfree(void SCB_HUGE *p)
{
    HGLOBAL h;
    if (p == NULL)
        return;
    h = (HGLOBAL)LOWORD(GlobalHandle(SELECTOROF((DWORD)p)));
    GlobalUnlock(h);
    GlobalFree(h);
}

#elif defined(_M_I86)

#include <stddef.h>
#include <malloc.h>

void SCB_HUGE *scb_halloc(u32 size)
{
    return halloc((long)(size ? size : 1), 1);
}

void scb_hfree(void SCB_HUGE *p)
{
    if (p != NULL)
        hfree(p);
}

#else

#include <stdlib.h>

void *scb_halloc(u32 size)
{
    return malloc(size ? size : 1);
}

void scb_hfree(void *p)
{
    free(p);
}

#endif
