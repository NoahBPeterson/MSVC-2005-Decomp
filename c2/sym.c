// c2.dll sym.obj (F:\SP\vctools\compiler\utc\src\P2\sym.c): the back-end symbol table. SYMs are 0x60-byte records
// in 32-slot pools (SYMPOOL) kept per function in BESYMTAB; a SYM names a user variable (SymMakeUserVar from a
// front-end SSR), a temporary (SymMakeTmpReg/HashVar) or an overlapping view of either (the "equivalence" chain
// SymMakeEquiv/SymNewEquiv/SymFindEquiv: base = chain head, equivNext sorted by offset). SymSetOffsets turns the
// frame offsets of homed temporaries and locals into final ones; SymGarbageCollection frees the unvisited temps.
// First draft (see sym.md): functions in original address order, each with its VA.
#include "c2.h"
#include <stdio.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4005 4146 4057 4100)
#define ICE_FILE C2_SRCDIR L"sym.c"

// 14.00's our_ltoa@16 takes (value, buf, size, radix) -- the reverse of c2.h's 15.00-order prototype, so it is
// declared locally under another name until c2.h is corrected (see work/fleet/sym.md).
int __fastcall our_ltoa2(long value, char* buf, int size, int radix);
__forceinline static int ours_ltoa(long v, char* b, int sz, int rad)
{
    (void)sz;
    return our_ltoa2(v, b, 0, rad);
}

// ---- c2.h: globals

// raw SSR fields: SSR is packed; these are the dwords the SSR/SSR_FUNC views do not name
#define SSR_I4(s, off)  (*(int*)((char*)(s) + (off)))
#define SSR_U1(s, off)  (*(u8*)((char*)(s) + (off)))
// the SK_GR symbol keeps the allocated register's SYM in the dword at +0x10 (overlaying ty/f12)
#define GR_REG(s)       (*(SYM**)&(s)->ty)

// first tuple of a function (first block's TK_BLOCK tuple)
#define FUNC_FIRSTTUP(f) (((BLOCK*)(f)->fg->g.first)->first)
// pogo record read through a raw dword view
#define PGO_I4(p, off)  (*(void**)((char*)(p) + (off)))

#define CLS_OF(t)        ((u16)(t) >> 12)

/* ======================================================================================================== */

// 10beef50  one 32-slot pool; keys nextKey.. are assigned to the slots; keyMap is indexed by key >> 5
SYMPOOL* __fastcall SymAllocPool(void)
{
    SYMPOOL* p = (SYMPOOL*)getmem(0, 0xc0c);
    SYM* s;

    p->next = 0;
    p->bump = p->slot;
    p->end = p->slot + 32;
    for (s = p->slot; s < p->end; s++)
        s->key = BESymTab->nextKey++;
    if (BESymTab->keyMapUsed == BESymTab->keyMapCap) {
        int n = (int)((u32)BESymTab->keyMapCap - (u32)BESymTab->keyMap) >> 2;
        SYMPOOL** nm = (SYMPOOL**)getmem(0, n * 8);
        int nc = n * 4;
        SYMPOOL** used;
        SYMPOOL** cap;

        memcpy(nm, BESymTab->keyMap, nc);
        BESymTab->keyMap = nm;
        used = nm + n;
        cap = &used[n];
        BESymTab->keyMapUsed = used;
        BESymTab->keyMapCap = cap;
    }
    if (BESymTab->poolHead != 0) {
        BESymTab->poolTail->next = p;
        BESymTab->poolTail = p;
        *BESymTab->keyMapUsed++ = p;
        return p;
    }
    BESymTab->poolHead = p;
    BESymTab->poolTail = p;
    *BESymTab->keyMapUsed++ = p;
    return p;
}

// 10bef020  new per-function symbol table
void __fastcall SymInit(void)
{
    SYMPOOL** km;

    BESymTab = (BESYMTAB*)getmem(0, 0x4c);
    km = (SYMPOOL**)getmem(0, 4000);
    BESymTab->keyMap = km;
    BESymTab->keyMapUsed = km;
    BESymTab->keyMapCap = km + 1000;
    BESymTab->nextKey = 0;
    BESymTab->poolHead = 0;
    BESymTab->poolTail = 0;
    BESymTab->curFrame = SymAllocPool();
    BESymTab->curGlobal = SymAllocPool();
    BESymTab->curTmp = SymAllocPool();
    BESymTab->curOther = SymAllocPool();
    BESymTab->curHash = 0;
    BESymTab->freeTmp = 0;
    BESymTab->freeFrame = 0;
    BESymTab->freeGlobal = 0;
    BESymTab->globalKeys = SbvCreateInl(0);
    BESymTab->modGlobalKeys = SbvCreateInl(0);
    BESymTab->frameKeys = SbvCreateInl(0);
    BESymTab->dummy = SymAlloc(4);
    BESymTab->dummy->kind = SK_FREE;
    SbvFreeList(BESymTab->frameKeys);
}

// 10bef150  forget every SSR -> SYM link (the SYMs die with the function)
void __fastcall SymTerm(void)
{
    SYMPOOL* p;
    SYM* s;

    for (p = BESymTab->poolHead; p != 0; p = p->next)
        for (s = p->slot; s < p->bump; s++)
            if (s->kind != SK_FREE && s->ssr != 0)
                s->ssr->sym = 0;
}

// 10bef190  re-establish the SSR -> SYM links
void __fastcall SymReset(void)
{
    BESYMTAB* t;
    SYMPOOL* p;
    SYM* s;

    t = BESymTab;
    for (p = t->poolHead; p != 0; p = p->next)
        for (s = p->slot; s < p->bump; s++) {
            if (s->kind == SK_FREE)
                continue;
            if (s->ssr != 0) {
                SSR* q = s->ssr;
                q->sym = s->base;
            }
        }
}

// recycle a freed slot: zero it, keep its key
__forceinline static SYM* SymRecycle(SYM* s)
{
    u32 key = s->key;
    memset(s, 0, 0x60);
    s->key = key;
    return s;
}

// next never-used slot of a pool (a fresh pool when the current one is used up)
__forceinline static SYM* SymTakeSlot(SYMPOOL** pp)
{
    SYM* s;
    if (*pp == 0 || (*pp)->bump >= (*pp)->end)
        *pp = SymAllocPool();
    s = (*pp)->bump;
    (*pp)->bump = s + 1;
    return s;
}

// TY_SIZE (misc.obj) inlined: the byte size a type's code spells out (0 for aggregates)
#define TY_SIZE_INL(t)  (((t) >> 12) == 6 ? ((t) & 0xfff) : ((t) & 0x1f))

// log2 (misc.obj) inlined
__forceinline static int log2Inl(unsigned n)
{
    int r = 0;
    while (n >>= 1)
        r++;
    return r;
}

// 10bef1d0  allocate a SYM of the given kind (free list first, else the next slot of the kind's current pool);
// frame and global kinds also enter their key in BESYMTAB.frameKeys / globalKeys
SYM* __fastcall SymAlloc(u8 kind)
{
    BESYMTAB* t = BESymTab;
    SYM* s;

    switch (kind) {
    case SK_TMP: case SK_ILLEGAL: case SK_REG: case SK_TA: {
        SYM* f = t->freeTmp;
        if (f == 0)
            return SymTakeSlot(&t->curTmp);
        t->freeTmp = f->u28.freeNext;
        return SymRecycle(f);
    }
    case SK_AUTO: case SK_PARAM: case SK_COMPLEX: {
        SYM* f = t->freeFrame;
        if (f == 0) {
            s = SymTakeSlot(&t->curFrame);
            t = BESymTab;
        } else {
            t->freeFrame = f->u28.freeNext;
            s = SymRecycle(f);
        }
        SbvSetBitGInl(s->key, t->frameKeys);
        return s;
    }
    case SK_GLOBAL: case SK_GLOBAL8: {
        SYM* f = t->freeGlobal;
        if (f == 0) {
            s = SymTakeSlot(&t->curGlobal);
            t = BESymTab;
        } else {
            t->freeGlobal = f->u28.freeNext;
            s = SymRecycle(f);
        }
        SbvSetBitGInl(s->key, t->globalKeys);
        return s;
    }
    case SK_SC: case SK_FUNC: case SK_LABEL: {
        SYM* f = t->freeOther;
        if (f == 0)
            return SymTakeSlot(&t->curOther);
        t->freeOther = f->u28.freeNext;
        return SymRecycle(f);
    }
    case SK_HASHVAR: {
        SYMPOOL* f = t->curHash;
        if (f == 0 || f->bump >= f->end) {
            f = SymAllocPool();
            t->curHash = f;
        }
        s = f->bump;
        f->bump = s + 1;
        return s;
    }
    default:
        __assume(0);
    }
}

// 10bef3b0  free a SYM and the rest of its equivalence chain onto the free lists of the first one's kind
__pragma(inline_depth(0))
void __fastcall SymFree(SYM* s)
{
    BESYMTAB* t;
    u8 kind = s->kind;
    SYM* next;
    u32 key;

    if (s->ssr != 0)
        s->ssr->sym = 0;
    t = BESymTab;
    do {
        next = s->equivNext;
        key = s->key;
        s->kind = SK_FREE;
        switch (kind) {
        case SK_TMP:
            s->u28.freeNext = t->freeTmp;
            t->freeTmp = s;
            break;
        case SK_AUTO: case SK_PARAM:
            SbvClrBit(t->frameKeys, key);
            s->u28.freeNext = t->freeFrame;
            t->freeFrame = s;
            break;
        case SK_GLOBAL: case SK_GLOBAL8:
            SbvClrBit(t->globalKeys, key);
            SbvClrBit(t->modGlobalKeys, key);
            s->u28.freeNext = t->freeGlobal;
            t->freeGlobal = s;
            break;
        case SK_SC: case SK_FUNC: case SK_LABEL:
            s->u28.freeNext = t->freeOther;
            t->freeOther = s;
            break;
        default:
            __assume(0);
        }
        s = next;
    } while (s != 0);
}
__pragma(inline_depth())

// 10bef470  copy a chain of SYMs into another function's symbol table (tab == 0: a fresh one) and enter the
// copies' keys in that table's key sets; returns the head of the copy
SYM* __fastcall SymCopyToSymtab(SYM* list, BESYMTAB* tab)
{
    BESYMTAB* saved = BESymTab;
    SYM* head;
    SYM* prev;
    SYM* s;
    u32 key;

    if (tab == 0) {
        SymInit();
        tab = BESymTab;
    } else
        BESymTab = tab;
    head = list;
    prev = 0;
    for (;;) {
        s = SymAlloc(list->kind);
        key = s->key;
        memcpy(s, list, 0x60);
        s->key = key;
        if (prev == 0)
            head = s;
        else
            prev->equivNext = s;
        s->base = head;
        prev = s;
        if (SbvTestBitInl(saved->frameKeys, list->key)) {
            SbvSetBitInl(s->key, BESymTab->frameKeys);
        } else if (SbvTestBitInl(saved->globalKeys, list->key)) {
            SbvSetBitGInl(s->key, BESymTab->globalKeys);
            if (SbvTestBit(saved->modGlobalKeys, list->key))
                SbvSetBitGInl(s->key, BESymTab->modGlobalKeys);
        }
        list = list->equivNext;
        if (list == 0)
            break;
    }
    BESymTab = saved;
    return head;
}

// 10bef650  SYM of a key
SYM* __fastcall SymKeyToSym(unsigned long key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}

// 10bef670  set the alignment code (log2(alignment) + 1) of a view and the rest of its chain from the base
// alignment and each view's offset
void __fastcall SymChangeAlignment(SYM* s, u8 align)
{
    u32 mask;
    u32 v;
    int code;

    mask = (u32)(1ull << --align);
    do {
        v = (s->offset - s->base->offset) | mask;
        v &= ~(v - 1);
        code = 0;
        v >>= 1;
        while (v != 0) {
            code++;
            v >>= 1;
        }
        s->alignCode = code + 1;
        s = s->equivNext;
    } while (s != 0);
}

// log2(v + 1) for a temporary's size: log2(2*size - 1) or log2(4) for size 0
__forceinline static int SymTmpAlignN(u32 size)
{
    u32 v;
    int n = 0;

    if (size != 0) {
        v = size * 2 - 1;
        while ((v >>= 1) != 0)
            n++;
    } else {
        v = 4;
        do {
            n++;
            v >>= 1;
        } while (v != 0);
    }
    return n;
}

// 10bef6c0  a new temporary of a type (identical code to SymMakeTmpVar)
SYM* __fastcall SymMakeTmpReg(TY ty)
{
    SYM* s = SymAlloc(SK_TMP);
    u32 size = ty & 0xfff;
    u32 v;
    int k = 0;

    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    if (size != 0) {
        v = size * 2 - 1;
        while ((v >>= 1) != 0)
            k++;
    } else {
        v = 4;
        do {
            k++;
            v >>= 1;
        } while (v != 0);
    }
    s->alignCode = MscRestrictAlign(ty, k + 1);
    return s;
}

// 10bef6c0  same code as SymMakeTmpReg (folded by the linker)
SYM* __fastcall SymMakeTmpVar(TY ty)
{
    SYM* s = SymAlloc(SK_TMP);
    int k = 0;
    u32 v;
    u32 size = ty & 0xfff;

    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    if ((ty & 0xfff) != 0) {
        v = size * 2 - 1;
        while ((v >>= 1) != 0)
            k++;
    } else {
        v = 4;
        do {
            k++;
            v >>= 1;
        } while (v != 0);
    }
    s->alignCode = MscRestrictAlign(ty, k + 1);
    return s;
}

// 10bef720  a hash variable of a type (value numbering; stored as an SK_TMP from the hash pool)
SYM* __fastcall SymMakeHashVar(TY ty)
{
    SYM* s = SymAlloc(SK_HASHVAR);
    int k = 0;
    u32 v;
    u32 size = ty & 0xfff;

    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    if ((ty & 0xfff) != 0) {
        v = size * 2 - 1;
        while ((v >>= 1) != 0)
            k++;
    } else {
        v = 4;
        do {
            k++;
            v >>= 1;
        } while (v != 0);
    }
    s->alignCode = MscRestrictAlign(ty, k + 1);
    return s;
}

// 10bef780  the symbol lives in a read-only segment (segment class 0, 4, 0x1b, 0x1f or 0x20)
unsigned char __fastcall FeSymIsReadOnly(SSR* s)
{
    SSR* seg;
    u8 c;

    long esg;

    seg = s->seg;
    if (seg == 0)
        return 0;
    esg = SSR_I4(seg, 0x53);
    if (esg == 0 || (esg & 0x80000000L) == 0) {
        c = SSR_U1(seg, 0x4d);
        if (c == 0 || c == 0x1b || c == 0x20 || c == 0x1f || c == 4)
            return 1;
    }
    return 0;
}

// 10bef7b0  the SYM of a front-end symbol, made on first use: kind from the SSR class and storage class
SYM* __fastcall SymMakeUserVar(SSR* ssr)
{
    SYM* s;
    u8 kind;
    int size;
    TY ty;
    int fe12 = 0;
    u32 attr;

    if (ssr->sym != 0)
        return ssr->sym;
    switch (ssr->cls) {
    case 1:
        attr = ssr->attr;
        switch ((attr >> 14) & 7) {
        case 0: case 2: case 6: case 7:   // static
            kind = ((attr & 0x1e0) == 0x80) + SK_GLOBAL;
            break;
        case 1:
            kind = SK_AUTO;
            break;
        case 3:
            kind = SK_PARAM;
            break;
        case 4: {
            u32 sc = (attr >> 5) & 0xf;
            if (sc == 4)
                kind = SK_GLOBAL8;
            else if (sc == 0)
                kind = SK_SC;
            else if (sc <= 2)
                kind = SK_GLOBAL;
            else
                kind = SK_SC;
            break;
        }
        case 5:
            kind = SK_PARAM | ((ssr->flags >> 4) & 2);
            break;
        default:
            __assume(0);
        }
        break;
    case 2:
        kind = SK_AUTO;
        break;
    case 3:
        kind = SK_LABEL;
        break;
    case 4:
        kind = SK_FUNC;
        break;
    case 0:
        kind = 0;
        break;
    default:
        __assume(0);
    }
    s = SymAlloc(kind);
    ssr->sym = s;
    s->ssr = ssr;
    if (ssr->cls == 3) {
        fe12 = 0;
        ty = 0x1004;
        size = 4;
    } else {
        u8 ac;
        if (ssr->cls == 4) {
            int n = 0;
            u32 v = 2;
            do {
                n++;
                v >>= 1;
            } while (v != 0);
            ac = n;
        } else if (ssr->cls == 1 || ssr->cls == 2 || ssr->cls == 8)
            ac = (ssr->attr >> 25) & 0xf;
        else
            ac = 0;
        s->alignCode = ac + 1;
        if (ssr->cls == 4)
            size = SSR_I4(ssr, 0x3c);
        else
            size = ssr->size;
        ty = p2type(ssr->attr & 0x1f, size);
        fe12 = (ssr->attr & 0x1f) == 0xc;
    }
    s->ty = ty;
    s->size = size;
    s->kind = kind;
    s->base = s;
    if (ssr->cls == 1)
        s->fl7 ^= ((ssr->attr2 >> 4 << 4) ^ s->fl7) & 0x10;
    else
        s->fl7 &= ~0x10;
    if (ssr->flags & 0x20000000)
        FWvmAppDomainVarUsed = 1;
    if (fe12 != 0) {
        s->fl6 |= 0x40;
        FWvmMgdTypesUsed = 1;
    }
    if (kind == SK_GLOBAL8 || kind == SK_GLOBAL) {
#pragma inline_depth(0)
        if (!FeSymIsReadOnly(ssr) && !WpaSymbolIsGlobConst(ssr))
#pragma inline_depth()
            SbvSetBit(s->key, BESymTab->modGlobalKeys);
        else
            s->fl7 |= 0x80;
    }
    if (ssr->cls == 1) {
        u32 bt = ssr->attr & 0x1f;
        if (bt == 3 || bt == 4 || bt == 0xc) {
            s->fl6 |= 8;
            s->fl7 |= 0x20;
        }
    }
    return s;
}

// 10bef9b0  can a view at (s->offset + off) still lie inside its base (refuses FE basetype 0xc variables)
unsigned char __fastcall SymCheckEquiv(SYM* s, long off)
{
    if (s->fl6 & 0x40)
        return 0;
    return s->offset + off >= s->base->offset;
}

// 10bef9d0  newBase becomes the base of the chain: it takes the place of oldBase (after prev) and every member is
// re-pointed at it
void __fastcall SymNewBaseEquiv(SYM* oldBase, SYM* newBase, SYM* prev)
{
    SYM* p;

    if (prev == oldBase)
        newBase->equivNext = oldBase;
    else {
        prev->equivNext = oldBase;
        newBase->equivNext = oldBase->equivNext;
        oldBase->equivNext = 0;
    }
    newBase->base = newBase;
    p = newBase;
    do {
        p->base = newBase;
        p = p->equivNext;
    } while (p != 0);
}

// 10befa00  the view of s's variable with type ty, size and offset (relative to s); finds or creates it and fixes
// the base's extent
SYM* __fastcall SymMakeEquiv(SYM* sym, TY ty, unsigned long size, long offset)
{
    volatile double aligner = (double)(u32)sym;
    SYM* base = sym->base;
    SYM* prev;
    SYM* n;
    u32 newSize;
    long boff, noff;
    long abs = sym->offset + offset;

    if ((ty & 0xfff) != 0)
        size = ty & 0xfff;
    n = SymFindEquiv(sym, ty, size, abs, &prev);
    if (n == 0) {
        n = SymNewEquiv(sym, ty, size, abs);
        boff = base->offset;
        noff = n->offset;
        if (((u32)boff > (u32)noff || base->size + boff < n->size + noff) && base->base->ssr != 0) {
            u8 nk = n->kind;
            u32 cls;
            newSize = (n->size - boff) + noff;
            cls = CLS_OF(ty);
            if (((nk != SK_TMP && nk != SK_AUTO && nk != SK_PARAM && nk != SK_TA) ||
                 ((cls == 0xd || cls == 0xe || cls == 0xf) &&
                  ((newSize - 1 <= 0xf && (int)newSize > 0) && (newSize & (newSize - 1)) == 0))) ||
                (int)(newSize - base->ssr->size) <= 4) {
                if ((base->ty & 0xfff) != 0) {
                    if (noff == 0) {
                        SYM* orig = n;
                        u32 bc = CLS_OF(base->ty);
                        if ((bc == 6 || bc == 7) && cls != 6 && cls != 7) {
                            SYM* t2;
                            n->base = base;
                            n->equivNext = prev->equivNext;
                            prev->equivNext = n;
                            t2 = SymNewEquiv(base, (TY)(newSize | 0x6000), newSize, noff);
                            prev = n;
                            n = t2;
                        }
                        ItfChangePasSymEquivBase(base, n);
                        n->ssr = base->ssr;
                        n->ssr->sym = n;
                        base->ssr = 0;
                        SymNewBaseEquiv(base, n, prev);
                        return orig;
                    }
                    {
                        TY t3;
                        SYM* r;
                        if ((cls == 0xd || cls == 0xe || cls == 0xf) &&
                            ((newSize - 1 <= 0xf && (int)newSize > 0) && (newSize & (newSize - 1)) == 0))
                            t3 = (TY)((ty & 0xf000) | (newSize & 0xffff));
                        else if (newSize < 0x1000)
                            t3 = (TY)((newSize & 0xffff) | 0x6000);
                        else
                            t3 = 0x6000;
                        if (prev == base && noff >= 0) {
                            r = SymMakeEquiv(base, t3, newSize, 0);
                            n->base = r;
                            n->equivNext = r->equivNext;
                            r->equivNext = n;
                            return n;
                        }
                        r = SymMakeEquiv(base, t3, newSize, 0);
                        n->base = r;
                        n->equivNext = prev->equivNext;
                        prev->equivNext = n;
                        return n;
                    }
                }
                base->size = newSize;
            }
        }
        if (n->kind == SK_TMP && n->size > base->size && n->offset == 0) {
            u32 sz = n->ty & 0xfff;
            u32 v;
            int k = 0;
            SymNewBaseEquiv(base, n, prev);
            if (sz != 0) {
                v = sz * 2 - 1;
                while ((v >>= 1) != 0)
                    k++;
                SymChangeAlignment(n, MscRestrictAlign(n->ty, k + 1));
                return n;
            }
            v = 4;
            do {
                k++;
                v >>= 1;
            } while (v != 0);
            SymChangeAlignment(n, MscRestrictAlign(n->ty, k + 1));
            return n;
        }
        n->base = base;
        n->equivNext = prev->equivNext;
        prev->equivNext = n;
    }
    return n;
}

// 10befce0  a new view record: a copy of the base's first 0x30 bytes with its own type, size and offset
SYM* __fastcall SymNewEquiv(SYM* sym, TY ty, unsigned long size, long offset)
{
    SYM* b = sym->base;
    u8 kind = b->kind;
    SYM* n = SymAlloc(kind);
    TUPLE* def = sym->def;
    u32 key = n->key;
    u16 tyw = (u16)ty;
    u32 a;
    u32 code = 0;

    memcpy(n, b, 0x30);
    n->fl7 &= ~0x20;
    n->fl6 &= ~8;
    n->key = key;
    n->def = def;
    n->ty = tyw;
    n->size = size;
    n->offset = offset;
    n->ssr = 0;
    a = (1ull << (n->alignCode - 1)) | (offset - n->base->offset);
    a &= ~(a - 1);
    a >>= 1;
    while (a != 0) {
        code++;
        a >>= 1;
    }
    n->alignCode = code + 1;
    if ((kind == SK_GLOBAL8 || kind == SK_GLOBAL) && !(n->fl7 & 0x80))
        SbvSetBitGInl(key, BESymTab->modGlobalKeys);
    return n;
}

// 10befdd0  find the view of s's variable with this offset and size/type; if none, *pprev = the chain member
// after which a new one belongs
SYM* __fastcall SymFindEquiv(SYM* s, TY ty, unsigned long size, long offset, SYM** pprev)
{
    SYM* base = s->base;
    SYM* p;
    SYM* prev;
    SYM* next;

    if (base->kind == SK_REG) {
        for (p = base->base; size * 8 - p->size != 0 || offset * 8 != p->offset; p = p->equivNext)
            ;
        return p;
    }
    if (size == 0) {
        u32 best = 0;
        SYM* hit = 0;

        for (p = base, prev = base; p != 0; p = next) {
            u32 pc;
            if (p->offset == offset && best <= (u32)p->size &&
                ((pc = CLS_OF(p->ty)) == 6 || pc == 7)) {
                hit = p;
                best = p->size;
            }
            next = p->equivNext;
            if (next == 0 || next->offset < offset) {
                if (hit == 0)
                    break;
                return hit;
            }
        }
        if (pprev != 0)
            *pprev = p;
        return 0;
    }
    for (p = base, prev = base; p != 0; p = next) {
        if (p->offset == offset && p->size == (int)size) {
            if (TyCompatible(p->ty, ty)) {
                if (Wvm_flag == 0)
                    return p;
                if ((CLS_OF(ty) == 6 || CLS_OF(ty) == 7) == (CLS_OF(p->ty) == 6 || CLS_OF(p->ty) == 7))
                    return p;
            }
        }
        next = p->equivNext;
        if (next == 0 || next->offset < offset)
            break;
    }
    {
        SSR* ssr = base->base->ssr;
        if (ssr != 0 && ssr->cls == 1 && (ssr->attr & 0x1c000) == 0x4000 && ssr->name == 0 &&
            (ssr->attr & 0x200000) != 0 && base->offset == offset && (CLS_OF(ty) == 3 || CLS_OF(ty) == 4))
            return base;
    }
    if (pprev != 0)
        *pprev = p;
    return 0;
}
// 10beff60  add the function's frame biases and the SSR offsets to every chain member: homed temps, locals,
// parameters, globals
void __fastcall SymSetOffsets(FUNC* f)
{
    int paramBias = (s8)f->paramBias;
    int localBias = (s8)f->localBias;
    SYMPOOL* pool;
    SYM* s;
    SYM* p;
    int off;

    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind == SK_FREE)
                continue;
            switch (s->kind) {
            case SK_TMP:
                if (s->base == s && (s->fl5 & 0x20)) {
                    off = s->u28.frameOff + localBias;
                    for (p = s; p != 0; p = p->equivNext)
                        p->offset += off;
                }
                break;
            case SK_AUTO:
                if (s->base == s) {
                    off = s->ssr->offset + localBias;
                    s->ssr->offset = off;
                    for (p = s; p != 0; p = p->equivNext)
                        p->offset += off;
                }
                break;
            case SK_PARAM:
                if (s->base == s) {
                    off = s->ssr->offset + paramBias;
                    s->ssr->offset = off;
                    for (p = s; p != 0; p = p->equivNext)
                        p->offset += off;
                }
                break;
            case SK_GLOBAL:
            case SK_GLOBAL8:
                if (s->base == s) {
                    off = s->ssr->offset;
                    for (p = s; p != 0; p = p->equivNext)
                        p->offset += off;
                }
                break;
            }
        }
    }
}

// 10bf0060  record def as the single definition of s and of every overlapping view in its chain
void __fastcall SymSetSyDef(SYM* s, TUPLE* def)
{
    SYM* p = s->base;

    while (p != 0) {
        if (p == s ||
            (p->offset < s->size + s->offset && s->offset < p->size + p->offset))
            p->def = def;
        p = p->equivNext;
    }
}

// 10bf0090  mark every view of the variable address-taken
void __fastcall SymSetAddrTaken(SYM* s)
{
    SYM* p;

    for (p = s->base; p != 0; p = p->equivNext)
        p->fl5 |= 2;
}

// 10bf00b0  total order on SYMs: complex first by their leaves, registers/temps by key, then by size, type and
// final frame offset (or offset and SSR key)
int __fastcall SymCmpSym(SYM* a, SYM* b)
{
    u8 ka, kb;

    if (a == b)
        return 0;
    if (a == 0)
        return -1;
    if (b == 0)
        return 1;
    ka = a->kind;
    if (ka == SK_COMPLEX) {
        if (b->kind == SK_COMPLEX)
            return TupCmpLeafs(a->u28.leaf, b->u28.leaf);
        return -1;
    }
    kb = b->kind;
    if (kb == SK_COMPLEX)
        return 1;
    if (ka == SK_ILLEGAL || ka == SK_REG) {
        if (kb != SK_ILLEGAL && kb != SK_REG)
            return -1;
        return a->key < b->key ? -1 : 1;
    }
    if (kb == SK_ILLEGAL || kb == SK_REG)
        return 1;
    if (ka == SK_TA || kb == SK_TA)
        return -1;
    if (a->size != b->size)
        return a->size >= b->size ? 1 : -1;
    if (!TyCompatible(a->ty, b->ty))
        return a->ty < b->ty ? -1 : 1;
    if ((ka == SK_AUTO || ka == SK_PARAM) && (a->base->fl5 & 0x20) &&
        (kb == SK_AUTO || kb == SK_PARAM) && (b->base->fl5 & 0x20)) {
        SYM* ba = a->base;
        SYM* bb = b->base;
        int oa, ob;
        u64 ua, ub;

        oa = (ka == SK_AUTO || ka == SK_PARAM) ? ba->ssr->offset : ba->u28.frameOff;
        oa += a->offset;
        ob = (kb == SK_AUTO || kb == SK_PARAM) ? bb->ssr->offset : bb->u28.frameOff;
        ob += b->offset;
        ua = (u32)(oa + (ka == SK_PARAM ? (s8)Function->paramBias : (s8)Function->localBias));
        ub = (u32)(ob + (kb == SK_PARAM ? (s8)Function->paramBias : (s8)Function->localBias));
        if (ua == ub)
            return 0;
        return ua < ub ? -1 : 1;
    }
    if (a->offset != b->offset)
        return a->offset >= b->offset ? 1 : -1;
    {
        u32 xa = a->base->ssr->key;
        u32 xb = b->base->ssr->key;
        if (xa == xb)
            return 0;
        return xa < xb ? -1 : 1;
    }
}

// 10bf0260  turn a temporary (and its views) into a user-variable-like local: a new front-end SSR in the current
// function's symbol table, every chain member becomes SK_AUTO; flag: give the SSR its points-at set
void __fastcall SymPromoteTmpvar(SYM* s, int flag)
{
    SYM* base = s->base;
    SYM* p;
    SSR* ssr;
    u32 ac;

    ssr = newnametab(Symtab, iltype(base->ty), base->size, 1, 0, 4, 0, 0);
    ssr->sym = base;
    ac = (u32)(u8)(base->alignCode - 1) << 25;
    ssr->attr ^= (ac ^ ssr->attr) & 0x1e000000;
    ssr->attr2 ^= (base->fl7 ^ ssr->attr2) & 0x10;
    SymChangeAlignment(base, (u8)(ssr->attr + 1));
    for (p = base; p != 0; p = p->equivNext) {
        p->kind = SK_AUTO;
        p->ssr = ssr;
        SbvSetBitInl(p->key, BESymTab->frameKeys);
    }
    if (flag != 0) {
        if (Globopt_flag != 0 && FWvmSafe == 0)
            SSR_I4(ssr, 0x5f) = ItfAddPasForTmpVar(base);
        else
            SSR_I4(ssr, 0x5f) = 1;
    }
}

// 10bf0380  as SymPromoteTmpvar, into a given symbol table and without the points-at set
void __fastcall SymPromoteTmpvarInSymtab(SYM* s, SSR** tab)
{
    SYM* base = s->base;
    SYM* p;
    SSR* ssr;
    u32 ac;

    ssr = newnametabwithname(0, tab, iltype(base->ty), base->size, 1, 0, 4, 0, 0);
    ssr->sym = base;
    ssr->attr2 ^= (base->fl7 ^ ssr->attr2) & 0x10;
    ac = (u32)(u8)(base->alignCode - 1) << 25;
    ssr->attr ^= (ac ^ ssr->attr) & 0x1e000000;
    SymChangeAlignment(base, (u8)(ssr->attr + 1));
    for (p = base; p != 0; p = p->equivNext) {
        p->kind = SK_AUTO;
        p->ssr = ssr;
        SbvSetBitInl(p->key, BESymTab->frameKeys);
    }
}

// 10bf0470  free the temporaries no tuple refers to: walk the function marking visited syms, then free every
// unmarked chain of SK_TMP; returns how many chains were freed
int __fastcall SymGarbageCollection(FUNC* f)
{
    SYMPOOL* pool;
    SYM* s;
    SYM* p;
    int any;
    int freed = 0;

    SymWalkFunction(f, SymMarkVisited);
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind == SK_FREE)
                continue;
            if (s->kind == SK_TMP && s->base == s) {
                any = 0;
                p = s;
                do {
                    if (p->fl6 & 2) {
                        p->fl6 &= ~2;
                        any = 1;
                    }
                    p = p->equivNext;
                } while (p != 0);
                if (any == 0) {
                    freed++;
                    SymFree(s);
                }
            }
        }
    }
    return freed;
}

// 10bf04f0  SymWalkTuples callback: mark the leaf's SYM visited
__declspec(noinline) void __fastcall SymMarkVisited(SYMWALKDATA* d)
{
    (*d->sym)->fl6 |= 2;
}

// 10bf0500  walk every tuple of the function (and the PGO local storage temp) with a callback
__declspec(noinline) void __fastcall SymWalkFunction(FUNC* f, SYMWALKFN cb)
{
    struct { SYMWALKDATA d; u32 pad; } w;

    memset(&w.d, 0, sizeof w.d);
    SymWalkTuples(FUNC_FIRSTTUP(f), cb, &w.d);
    if (PogoFlag != 0 && PogoLocalStorage != 0) {
        memset(&w.d, 0, sizeof w.d);
        w.d.sym = &PogoLocalStorage;
        cb(&w.d);
    }
}
// 10bf0560  visit every symbol slot of a tuple list: register leaves (sym and, unless it is an SK_GR, reg), sym
// leaves, the operand lists of instructions, the sub-streams of EH/inline tuples and (under PGO) the counter
// record lists of calls and branches
void __fastcall SymWalkTuples(TUPLE* t, SYMWALKFN cb, SYMWALKDATA* d)
{
    TUPLE* next;
    int saved;
    void* pg;

    for (; t != 0; t = next) {
        next = t->u.h.next;
        switch (t->u.h.kind) {
        case TK_0: case TK_REG:
            d->leaf = t;
            d->sym = &t->u.reg.sym;
            cb(d);
            if (t->u.reg.reg->kind != SK_GR) {
                d->sym = &t->u.reg.reg;
                cb(d);
            }
            continue;
        case TK_SYM: case TK_DATAADDR:
            d->leaf = t;
            d->sym = &t->u.sym.u.sym;
            cb(d);
            continue;
        case TK_INSTR: case TK_MBINSTR: case TK_RETURN: case TK_QUESTION: case TK_SWITCH:
            goto operands;
        case TK_CALL: case TK_BRANCH: case TK_INTRINSIC:
            goto pogo;
        case TK_EHINSTR:
            if (t->u.h.opcode == OPPUSHSTATE) {
                void** aux = (void**)t->u.eh.aux;
                if (aux[0] != 0)
                    SymWalkTuples((TUPLE*)aux[0], cb, d);
                if (aux[1] != 0 && ((FUNC**)aux[1])[0x34 / 4] != 0)
                    SymWalkTuples(FUNC_FIRSTTUP(((FUNC**)aux[1])[0x34 / 4]), cb, d);
            } else if (t->u.h.opcode == OPASSUME) {
                SymWalkTuples((TUPLE*)t->u.eh.aux, cb, d);
            }
            goto pogo;
        case TK_TUPLIST:
            SymWalkTuples(t->u.tl.list, cb, d);
            goto operands;
        default:
            __assume(0);
        }
    pogo:
        if (PogoFlag == 1) {
            u8 k = t->u.h.kind;
            u32 opc = t->u.h.opcode;
            if (k == TK_BRANCH &&
                (t->u.br.ccsetters != 0 || opc == 0x2c6 ||
                 (opc > 0x315 && opc < 0x477 && opc != 0x381 && opc != 0x399 && opc != 0x408 && opc != 0x409))) {
                pg = t->u.ins.x20.pogo;
                if (pg != 0 && PGO_I4(pg, 0x28) != 0) {
                    void* a = PGO_I4(pg, 0x20);
                    void* b = PGO_I4(pg, 0x24);
                    if (a != 0) {
                        SymWalkTuples((TUPLE*)a, cb, d);
                        SymWalkTuples((TUPLE*)b, cb, d);
                    }
                }
            } else if (k == TK_CALL || k == TK_INTRINSIC) {
                pg = t->u.ins.x20.pogo;
                if (pg != 0 && PGO_I4(pg, 0x20) != 0) {
                    void* a = PGO_I4(pg, 0x28);
                    void* b = PGO_I4(pg, 0x2c);
                    if (a != 0) {
                        SymWalkTuples((TUPLE*)a, cb, d);
                        SymWalkTuples((TUPLE*)b, cb, d);
                    }
                }
            }
        }
    operands:
        saved = d->isDst;
        d->instr = t;
        if (t->u.instr.src != 0) {
            d->isDst = 0;
            SymWalkTuples(t->u.instr.src, cb, d);
        }
        if (t->u.instr.dst != 0) {
            d->isDst = 1;
            SymWalkTuples(t->u.instr.dst, cb, d);
        }
        d->isDst = saved;
    }
}

// 10bf0750  the symbol's name for listings and dumps: register names, "gr<key>[:reg]", "t<key>", "tv<key>",
// "ta<key>", "tb<key>", "sc<offset>", the front-end name, or "name+off:n" for a view of a variable
char* __fastcall SymName(SYM* s)
{
    SYM* base;
    SYM* p;
    long diff;
    int idx;
    char* name;
    SSR* ssr;
    TUPLE* leaf;


    for (;;) {
        if (s->kind == SK_REG)
            return RegName[s->key];
        if (s->kind == SK_GR) {
            SymNameBuf[0] = 'g';
            SymNameBuf[1] = 'r';
            our_ltoa(SymNameBuf + 2, 0, s->key, 0x1035);
            if (s->key != 0 && GR_REG(s) != 0 && !(s->fl5 & 2)) {
                strcat_s(SymNameBuf + 2, 0x1035, ":");
                strcat_s(SymNameBuf + 2, 0x1035, RegName[GR_REG(s)->key]);
            }
            return SymNameBuf;
        }
        if (s->kind != SK_COMPLEX2)
            break;
        if (s->canon == 0)      // +0x38
            return "ComplexSym";
        do {
            s = (SYM*)s->u28.leaf;
        } while (s->kind == SK_COMPLEX2);
    }
    base = s->base;
    diff = s->offset - base->offset;
    idx = 0;
    for (p = base; p != s; p = p->equivNext)
        idx++;
    if (SymNameFlag == 0)
        s = base;
    ssr = base->ssr;
    if (ssr == 0) {
        name = 0;
        if (s->kind == SK_TMP && s->def != 0) {
            SymNameBuf[0] = 't';
            our_ltoa(SymNameBuf + 1, 0, base->key, 0x1036);
            name = SymNameBuf;
        } else if (s->fl7 & 0x40) {
            SymNameBuf[0] = 't';
            SymNameBuf[1] = 'b';
            our_ltoa(SymNameBuf + 2, 0, base->key, 0x1035);
            name = SymNameBuf;
        } else if (s->kind == SK_TMP && s->def == 0) {
            SymNameBuf[0] = 't';
            SymNameBuf[1] = 'v';
            our_ltoa(SymNameBuf + 2, 0, base->key, 0x1035);
            name = SymNameBuf;
        } else if (s->kind == SK_TA) {
            SymNameBuf[0] = 't';
            SymNameBuf[1] = 'a';
            our_ltoa(SymNameBuf + 2, 0, base->key, 0x1035);
            name = SymNameBuf;
        } else if (s->kind == SK_SC) {   // kind 9
            SymNameBuf[0] = 's';
            SymNameBuf[1] = 'c';
            our_ltoa(SymNameBuf + 2, 0, base->offset, 0x1035);
            name = SymNameBuf;
        } else {
            leaf = base->u28.leaf;
            if (leaf == 0)
                name = "<immed>";
            else if (leaf->u.h.kind == TK_ICONST) {
                our_lltoa(leaf->u.icon.value, SymNameBuf, 0, 0x1035);
                name = SymNameBuf;
            } else {
                SSR* x;
                if (leaf->u.h.kind == TK_DATAADDR)
                    x = leaf->u.sym.u.sym->base->ssr;
                else
                    x = leaf->u.sym.u.ssr;
                name = namestring2(x, 0);
            }
        }
    } else
        name = namestring2(ssr, 0);
    if (diff != 0) {
        if (_snprintf_s(SymNameBuf2, 0x1037, -1, "%s+%d:%d", name, diff, idx) < 0)
            ICE(0x996);
    } else {
        if (s->equivNext == 0)
            return name;
        if (_snprintf_s(SymNameBuf2, 0x1037, -1, "%s:%d", name, idx) < 0)
            ICE(0x99e);
    }
    return SymNameBuf2;
}
