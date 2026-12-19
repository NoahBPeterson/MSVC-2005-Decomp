// c2.dll memallo.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\memallo.obj): the pool allocator behind
// getmem(kind, size) and the malloc wrappers. First draft: see memallo.md.
//
// A pool (POOL, c2.h) is a list of 4 KB chunks {next, size, data...}: chunks of up to 0xff8 data bytes are carved
// by bump allocation; larger requests are malloc'ed as chunks of their own. Allocations are zeroed.
#include "c2.h"
#include <stdlib.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

#define NPOOLS 28                                           // Pools[] spans 0x10d0ecb8..0x10d0eee8

NOINL
// 10b03b60
void* __fastcall getmem(int kind, unsigned size)
{
    POOL* p = &Pools[kind];
    POOLCHUNK* c;
    char* mem;
    void* raw;

    size = (size + 3) & ~3u;
    if (size <= (unsigned)p->f10) {                 // room left in the previous chunk
        mem = (char*)p->f0c;
        p->f0c = mem + size;
        p->f10 = (void*)((unsigned)p->f10 - size);
        return mem;
    }
    if (size <= (unsigned)p->f08) {                 // room left in the current chunk
        mem = (char*)p->f04;
        p->f04 = mem + size;
        p->f08 = (void*)((unsigned)p->f08 - size);
        return mem;
    }
    if (size <= 0xff8) {                            // start a new 4 KB chunk
        c = FreeChunks;
        if (c != 0) {
            FreeChunks = c->next;
        } else {
            c = (POOLCHUNK*)p2malloc(0x1000);
            c->size = 0xff8;
        }
        mem = (char*)c + 8;
        if (0xff8 - size >= (unsigned)p->f08) {     // the new chunk becomes current
            c->next = (POOLCHUNK*)p->head;
            p->head = c;
            p->f10 = p->f08;
            p->f0c = p->f04;
            p->f04 = mem;
            p->f08 = (void*)(c->size - size);
            memset(mem, 0, c->size & ~3u);
            p->f04 = (char*)p->f04 + size;
            return mem;
        }
        // the current chunk has more room left: keep it current, hang the new one behind the head
        c->next = ((POOLCHUNK*)p->head)->next;
        ((POOLCHUNK*)p->head)->next = c;
        p->f10 = (void*)(c->size - size);
        memset(mem, 0, c->size & ~3u);
        p->f0c = mem + size;
        return mem;
    }
    // big request: a chunk of its own
    raw = malloc(size + 8);
    if (raw == 0)
        fatal(2);
    c = (POOLCHUNK*)raw;
    if (p->head == 0) {
        p->head = c;
        c->next = 0;
        p->f08 = 0;
    } else {
        c->next = ((POOLCHUNK*)p->head)->next;
        ((POOLCHUNK*)p->head)->next = c;
        p->f10 = 0;
    }
    c->size = size;
    mem = (char*)c + 8;
    memset(mem, 0, size & ~3u);
    return mem;
}

// 10b03cc0
__declspec(noinline) void* __fastcall p2malloc(unsigned size)
{
    void* p = malloc(size);
    if (p == 0)
        fatal(2);
    return p;
}
INL

NOINL
// 10b03ce0
// regs: s ebx
unsigned short* __fastcall p2wcsdup(unsigned short* s)
{
    unsigned n;
    unsigned short* d;

    n = wcslen(s);
    d = (unsigned short*)p2malloc((n + 1) * 2);
    memcpy(d, s, (n + 1) * 2);
    return d;
}
INL


NOINL
// 10b03d20 freelst: free the oversized chunks of a pool and put the 4 KB chunks on the free list
void __fastcall freelst(POOL* p)
{
    POOLCHUNK* head = (POOLCHUNK*)p->head;
    POOLCHUNK* prev = 0;
    POOLCHUNK* c = (POOLCHUNK*)p->head;
    POOLCHUNK* next;

    while (c != 0) {
        next = c->next;
        if (c->size > 0xff8) {
            if (prev != 0)
                prev->next = next;
            else
                head = next;
            free(c);
        } else {
            prev = c;
        }
        c = next;
    }
    if (prev != 0) {
        prev->next = FreeChunks;
        FreeChunks = head;
    }
}

// 10b03d80
__declspec(noinline) void __fastcall freemem(int kind)
{
    freememInl(kind);
}

// 10b03dc0 realfreeallpools: give every chunk of every pool, and the free chunk list, back to the CRT
void __fastcall realfreeallpools(void)
{
    int k;
    POOLCHUNK* c;
    POOLCHUNK* next;

    for (k = 0; k < NPOOLS; k++) {
        POOL* p = &Pools[k];
        for (c = (POOLCHUNK*)p->head; c != 0; c = next) {
            next = c->next;
            free(c);
        }
        p->head = 0;
        p->f08 = 0;
        p->f04 = 0;
        p->f10 = 0;
        p->f0c = 0;
        rgsbvFreeList[k] = 0;
        rgsbvFreeLast[k] = 0;
        rgbvFreeList[k] = 0;
    }
    for (c = FreeChunks; c != 0; c = next) {
        next = c->next;
        free(c);
    }
    FreeChunks = 0;
}

// 10b03e40 (s in ebx, heap on the stack)
char* __fastcall pstrdup(char* s, int heap)
{
    unsigned n;
    char* d;

    n = strlen(s) + 1;
    d = (char*)getmem(heap, n);
    memcpy(d, s, n);
    return d;
}

// 10b03e80 pstrconcatdup (c2 passes heap 4 to getmem: every caller does)
char* __fastcall pstrconcatdup(char* a, char* b, int heap)
{
    char c;
    char* base = a + 1;
    char* e = a;
    unsigned la, lb;
    char* d;
    while ((c = *e++) != 0)
        ;
    la = (unsigned)(e - base);
    e = b;
    base = e + 1;
    while ((c = *e++) != 0)
        ;
    lb = (unsigned)(e - base);
    d = (char*)getmem(4, la + lb + 1);
    memcpy(d, a, la);
    memcpy(d + la, b, lb + 1);
    return d;
}
