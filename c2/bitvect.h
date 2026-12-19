// c2.dll bit vectors (bitvect.obj, src/c2/bitvect.c). Layout from the decompiled code.
// Included by il.h (and so by c2.h); bitvect.c includes it alone.
//
// Argument order: the two-set operations take (source, destination): SbvCopy(src, dst) copies src into dst,
// SbvOr(src, dst) is dst |= src, SbvAnd(src, dst) is dst &= src, SbvMinus(sub, dst) is dst &= ~sub. Bit
// operations take the bit first where the original does: SbvSetBit(n, v), SbvTestBit(v, n) (15.00 names agree).
//
// `regs:` comments give the register convention LTCG gave the function in c2.dll (read at its entry; "stack" =
// on the stack). Our builds reproduce them only when bitvect.c is in the same /LTCG link and the function is
// internal (tools/ltcg.py --all-internal, tools/c2score.py).
#ifndef BITVECT_H
#define BITVECT_H

// static in a per-module /LTCG probe (the function gets its custom convention there), nothing in the whole-c2 link
// (tools/c2score.py passes /DC2_WHOLE), where other files call it
#ifdef C2_WHOLE
#define PROBE_STATIC
#else
#define PROBE_STATIC static
#endif
#ifdef __cplusplus
extern "C" {
#endif

// Fixed bit vector: a getmem'd array of 64-bit words, nbits bits.
typedef struct FBV {
    unsigned __int64* bits;     // 0x00
    int kind : 8;               // 0x04  allocator class (index into rgbvFreeList)
    unsigned nbits : 24;        // 0x04>>8
} FBV;

// Sparse bit vector: sorted singly linked list of 64-bit chunks.
#pragma pack(push, 4)
typedef struct SBVNODE {
    unsigned base;              // 0x00  first bit number of the chunk (multiple of 64)
    unsigned __int64 bits;      // 0x04
    struct SBVNODE* next;       // 0x0c
} SBVNODE;
#pragma pack(pop)

typedef struct SBV {
    SBVNODE* head;              // 0x00  (the free list links through this field)
    char kind;                  // 0x04
} SBV;

extern const unsigned __int64 BIT_masks[64];          // 0x10cf65e8
extern const unsigned __int64 BIT_clear_masks[64];
extern int FgBlockCount;

// Iterator state for FbvNextEx / SbvNextEx (the "Ex" variants keep it in the caller; FbvNext/SbvNext keep it in
// bitvect.obj statics, below).
#pragma pack(push, 4)
typedef struct FBVITER {
    unsigned __int64* p;        // 0x00  current word
    unsigned __int64 bits;      // 0x04  bits of the current word not yet returned
    int chunk;                  // 0x0c  current word index
    FBV* bv;                    // 0x10
} FBVITER;

typedef struct SBVITER {
    SBVNODE* node;              // 0x00
    unsigned __int64 bits;      // 0x04
} SBVITER;
#pragma pack(pop)

#define NKIND 28
extern SBV* rgbvFreeList[NKIND];            // 0x10d0d590 free FBV/SBV headers per kind (linked through the first field)
extern SBVNODE* rgsbvFreeList[NKIND];       // 0x10d0d4b0
extern SBVNODE* rgsbvFreeLast[NKIND];       // 0x10d0d520
extern SBVNODE* SbvNext_sbvLast;            // SbvNext's iterator statics (read by inlined copies of SbvNext)
extern unsigned __int64 SbvNext_bitsLast;

void* __fastcall getmem(int kind, unsigned size);   // memallo.obj 10b03b60 (8-byte-aligned frame)

int __fastcall BvBitCount(unsigned __int64 x);                  // 10b04060
unsigned char __fastcall FbvTestBit(unsigned n, FBV* v);        // 10b041b0
FBV* __fastcall FbvCreate(int kind, unsigned nbits);            // 10b04120
FBV* __fastcall FbvCreateFrom(FBV* src);                        // 10b041e0
void __fastcall FbvSetBit(unsigned n, FBV* v);                  // 10b04180
int __fastcall FbvCount(FBV* v);                                // 10b04360
char __fastcall FbvIsEmpty(FBV* v);                             // 10b04330
void __fastcall FbvSetAll(FBV* v, int unused);                  // 10b04290
void __fastcall FbvAnd3(FBV* a, FBV* dst, FBV* b);              // 10b04230
char __fastcall FbvAnyCommon(FBV* a, FBV* b);                   // 10b04570
unsigned __fastcall FbvNext(FBV* v);                            // 10b04460
unsigned __fastcall FbvNextEx(FBV* v, FBVITER* it);             // 10b043a0
int __fastcall SbvCount(SBV* v);                                // 10b045c0 regs: v eax
SBV* __fastcall SbvCreate(int kind);                            // 10b04820 regs: kind ebx
SBV* __fastcall SbvCreateFrom(SBV* src);                        // 10b04d80 regs: src edi
void __fastcall SbvFree(SBV* v);                                // 10b047f0 regs: v eax (null allowed)
void __fastcall SbvSetBit(unsigned n, SBV* v);                  // 10b04860 regs: n eax
void __fastcall SbvClrBit(SBV* v, unsigned n);                  // 10b04890 regs: v eax, n edx
unsigned char __fastcall SbvTestBit(SBV* v, unsigned n);        // 10b048e0 regs: v eax, n edx; callers test al
unsigned char __fastcall SbvTestAndSetBit(unsigned n, SBV* v);  // 10b04930 callers test al
unsigned char __fastcall SbvTestAndClrBit(unsigned n, SBV* v);  // 10b04980 one argument on the stack; callers test al
SBVNODE* __fastcall SbvAlloc(SBV* v);                           // 10b045f0 regs: v eax
SBVNODE* __fastcall SbvGetOrAddNode(SBV* v, unsigned n);        // 10b04670 regs: n eax
void __fastcall SbvFreeNode(SBVNODE* n, SBV* v);                // 10b046c0
void __fastcall SbvFreeRemaining(SBV* v, SBVNODE* n);           // 10b04720
void __fastcall SbvFreeList(SBV* v);                            // 10b047a0 regs: v esi
void __fastcall SbvCalcDataFlow(SBV* out, SBV* gen, SBV* in, SBV* kill, char* changed);   // 10b04e40
void __fastcall SbvSetAll(SBV* v, unsigned n);                  // 10b04a20
void __fastcall SbvAnd(SBV* src, SBV* dst);                     // 10b04ad0 regs: src eax, dst ecx
void __fastcall SbvOr(SBV* src, SBV* dst);                      // 10b04b50 one argument on the stack
char __fastcall SbvOrWithChange(SBV* src, SBV* dst);            // 10b04be0
char __fastcall SbvCmp(SBV* a, SBV* b);                         // 10b04cc0
void __fastcall SbvCopy(SBV* src, SBV* dst);                    // 10b04d00 regs: src eax, dst ecx
void __fastcall SbvMinus(SBV* sub, SBV* dst);                   // 10b04de0 regs: sub eax, dst ecx
unsigned __fastcall SbvNext(SBV* v);                            // 10b04fa0 regs: v eax; SbvNext(0) continues
unsigned __fastcall SbvNextEx(SBV* v, SBVITER* it);             // 10b04f10
char __fastcall SbvAnyCommon(SBV* a, SBV* b);                   // 10b05050
char __fastcall SbvIsSubset(SBV* a, SBV* b);                    // 10b050c0
unsigned __fastcall SbvFirstBitCommon(SBV* a, SBV* b);          // 10b05120

/* ============================================================================================================
 * Inline copies. c2's LTCG link inlined these bitvect.obj functions into many callers, sometimes with a callee
 * inlined and sometimes not, so the shapes differ per call site. Each copy names the shape it reproduces; pick the
 * one whose disassembly matches the call site. bitvect.c's own definitions stay out of line. (From color.c.)
 * ========================================================================================================== */
#ifndef BITVECT_NO_INLINES
#include <intrin.h>
#pragma intrinsic(_BitScanForward)

__forceinline static SBV* SbvCreateInl(int kind)
{
    SBV* v = rgbvFreeList[kind];
    if (v) {
        rgbvFreeList[kind] = *(SBV**)v;
        *(SBV**)v = 0;
    } else
        v = (SBV*)getmem(kind, 8);
    v->kind = kind;
    return v;
}

// SbvSetBit with SbvGetOrAddNode inlined (SbvAlloc stays a call), as at Color 10b0d3d6..10b0d41a
__forceinline static void SbvSetBitInl(unsigned n, SBV* v)
{
    unsigned base = n & ~63u;
    SBVNODE** pp = &v->head;
    SBVNODE* p = *pp;
    while (p) {
        if (p->base >= base) {
            if (p->base == base)
                goto found;
            break;
        }
        pp = &p->next;
        p = *pp;
    }
    p = SbvAlloc(v);
    p->base = base;
    p->next = *pp;
    *pp = p;
found:
    p->bits |= BIT_masks[n & 63];
}

// SbvSetBit with SbvGetOrAddNode left out of line
__forceinline static void SbvSetBitGInl(unsigned n, SBV* v)
{
    SbvGetOrAddNode(v, n)->bits |= BIT_masks[n & 63];
}

// SbvTestBit inlined with an int result
__forceinline static int SbvTestBitInl(SBV* v, unsigned n)
{
    SBVNODE* p = v->head;
    unsigned base = n & ~63u;
    for (;;) {
        if (!p)
            return 0;
        if (base <= p->base) {
            if (p->base == base && (p->bits & BIT_masks[n & 63]))
                return 1;
            return 0;
        }
        p = p->next;
    }
}

// SbvTestBit as the original usually inlines it: a char result (xor al,al / mov al,1 then movzx at the use)
__forceinline static unsigned char SbvTestBitCInl(SBV* v, unsigned n)
{
    SBVNODE* p;
    unsigned base = n & ~63u;
    for (p = v->head; p; p = p->next) {
        if (p->base >= base) {
            if (p->base == base && (p->bits & BIT_masks[n & 63]))
                return 1;
            break;
        }
    }
    return 0;
}

// SbvClrBit inlined (SbvFreeNode stays a call)
__forceinline static void SbvClrBitInl(SBV* v, unsigned n)
{
    SBVNODE* p;
    unsigned base = n & ~63u;
    for (p = v->head; p; p = p->next) {
        if (p->base >= base) {
            if (p->base == base) {
                p->bits &= BIT_clear_masks[n & 63];
                if (p->bits == 0)
                    SbvFreeNode(p, v);
            }
            break;
        }
    }
}

// SbvNext with its iterator state in bitvect.obj's statics: SbvNextInl(v) starts, SbvNextInl(0) continues; -1 at end
__forceinline static unsigned SbvNextInl(SBV* v)
{
    unsigned lo, hi, r;
    int add;
    unsigned long i;
    if (v) {
        SbvNext_sbvLast = v->head;
        if (SbvNext_sbvLast)
            SbvNext_bitsLast = SbvNext_sbvLast->bits;
        else
            SbvNext_bitsLast = 0;
    } else if (SbvNext_bitsLast == 0) {
        if (!SbvNext_sbvLast)
            return -1;
        SbvNext_sbvLast = SbvNext_sbvLast->next;
        if (!SbvNext_sbvLast)
            return -1;
        SbvNext_bitsLast = SbvNext_sbvLast->bits;
    }
    lo = (unsigned)SbvNext_bitsLast; hi = (unsigned)(SbvNext_bitsLast >> 32); add = 0;
    if (lo == 0) {
        add = 32;
        lo = hi;
    }
    if (!_BitScanForward(&i, lo))
        return -1;
    r = SbvNext_sbvLast->base + i + add;
    SbvNext_bitsLast &= BIT_clear_masks[r & 63];
    return r;
}

// SbvFreeList inlined
__forceinline static void SbvFreeListInl(SBV* v)
{
    SBVNODE* n = v->head;
    if (n) {
        int k = v->kind;
        if (rgsbvFreeList[k])
            rgsbvFreeLast[k]->next = n;
        else
            rgsbvFreeList[k] = n;
        for (n = v->head; n; n = n->next) {
            if (n->next == 0) {
                rgsbvFreeLast[k] = n;
                break;
            }
        }
        v->head = 0;
    }
}

// SbvFree with SbvFreeList inlined, no null check
__forceinline static void SbvFreeInl(SBV* v)
{
    SbvFreeListInl(v);
    *(SBV**)v = rgbvFreeList[v->kind];
    rgbvFreeList[v->kind] = v;
}

// SbvFree with SbvFreeList left out of line (header pushed inline), no null check: BlockSplits, BlockSplitsOne
__forceinline static void SbvFreeHInl(SBV* v)
{
    SbvFreeList(v);
    *(SBV**)v = rgbvFreeList[v->kind];
    rgbvFreeList[v->kind] = v;
}
#endif /* BITVECT_NO_INLINES */
#ifdef __cplusplus
}
#endif
#endif
