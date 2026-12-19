// c2.dll bitvect.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\bitvect.obj)
#include "bitvect.h"
#include <intrin.h>

#pragma intrinsic(_BitScanForward)

SBV* rgbvFreeList[NKIND];
SBVNODE* rgsbvFreeList[NKIND];
SBVNODE* rgsbvFreeLast[NKIND];

// lowest set bit of a 64-bit word, or -1
__forceinline static int BitScan64(unsigned __int64 w)
{
    unsigned lo = (unsigned)w, hi = (unsigned)(w >> 32);
    int add;
    unsigned long i;
    if (lo == 0) {
        add = 32;
        lo = hi;
    } else
        add = 0;
    if (_BitScanForward(&i, lo))
        return i + add;
    return -1;
}

int __fastcall BvBitCount(unsigned __int64 x)
{
    unsigned lo = (unsigned)x, hi = (unsigned)(x >> 32);
    lo = (lo & 0x55555555) + ((lo >> 1) & 0x55555555);
    lo = (lo & 0x33333333) + ((lo >> 2) & 0x33333333);
    lo = (lo & 0x0f0f0f0f) + ((lo >> 4) & 0x0f0f0f0f);
    lo = (lo & 0x00ff00ff) + ((lo >> 8) & 0x00ff00ff);
    hi = (hi & 0x55555555) + ((hi >> 1) & 0x55555555);
    hi = (hi & 0x33333333) + ((hi >> 2) & 0x33333333);
    hi = (hi & 0x0f0f0f0f) + ((hi >> 4) & 0x0f0f0f0f);
    hi = (hi & 0x00ff00ff) + ((hi >> 8) & 0x00ff00ff);
    return (lo & 0xffff) + (lo >> 16) + (hi & 0xffff) + (hi >> 16);
}

void __fastcall FbvSetBit(unsigned n, FBV* v)
{
    v->bits[n >> 6] |= BIT_masks[n & 63];
}

unsigned char __fastcall FbvTestBit(unsigned n, FBV* v)
{
    if (v->bits[n >> 6] & BIT_masks[n & 63])
        return 1;
    return 0;
}

__declspec(noinline) char __fastcall FbvIsEmpty(FBV* v)
{
    unsigned __int64* p = v->bits;
    unsigned n = (v->nbits + 63) >> 6;
    while (n) {
        if (*p)
            return 0;
        n--;
        p++;
    }
    return 1;
}

__declspec(noinline) int __fastcall FbvCount(FBV* v)
{
    int c = 0;
    unsigned __int64* p = v->bits;
    unsigned n;
    for (n = (v->nbits + 63) >> 6; n; n--, p++)
        c += BvBitCount(*p);
    return c;
}

int __fastcall SbvCount(SBV* v)
{
    int c = 0;
    SBVNODE* n;
    for (n = v->head; n; n = n->next)
        c += BvBitCount(n->bits);
    return c;
}

__declspec(noinline) char __fastcall SbvCmp(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* y = b->head;
    while (y) {
        if (!x || y->base != x->base || y->bits != x->bits)
            return 0;
        y = y->next;
        x = x->next;
    }
    if (x == 0)
        return 1;
    return 0;
}

__declspec(noinline) FBV* __fastcall FbvCreate(int kind, unsigned nbits)
{
    FBV* v = (FBV*)rgbvFreeList[kind];
    if (v) {
        rgbvFreeList[kind] = (SBV*)v->bits;
        v->bits = 0;
    } else
        v = (FBV*)getmem(kind, 8);
    v->nbits = nbits;
    v->bits = (unsigned __int64*)getmem(kind, ((nbits + 63) >> 6) * 8);
    v->kind = kind;
    return v;
}

__declspec(noinline) FBV* __fastcall FbvCreateFrom(FBV* src)
{
    FBV* v = FbvCreate(src->kind, src->nbits);
    unsigned __int64* d = v->bits;
    unsigned __int64* s = src->bits;
    unsigned n = (src->nbits + 63) >> 6;
    do {
        *d |= *s;
        n--;
        d++;
        s++;
    } while (n);
    return v;
}

void __fastcall FbvAnd3(FBV* a, FBV* dst, FBV* b)
{
    unsigned __int64* d = dst->bits;
    unsigned __int64* s = a->bits;
    unsigned n = (a->nbits + 63) >> 6;
    do {
        *d = *s;
        n--;
        d++;
        s++;
    } while (n);
    d = dst->bits;
    s = b->bits;
    n = (b->nbits + 63) >> 6;
    do {
        *d &= *s;
        n--;
        d++;
        s++;
    } while (n);
}

__declspec(noinline) void __fastcall FbvSetAll(FBV* v, int unused)
{
    unsigned __int64* p = v->bits;
    int nw = (((unsigned)FgBlockCount + 63) >> 6) - 1;
    int i = 0;
    unsigned base, rem, j;
    if (nw) {
        for (i = 0; i < nw; i++)
            p[i] = ~0ULL;
        p += nw;
        i = nw;
    }
    base = i << 6;
    rem = FgBlockCount - base;
    if (rem == 64) {
        *p = ~0ULL;
    } else if (rem) {
        for (j = 0; j < rem; j++)
            *p |= BIT_masks[(base + j) & 63];
    }
}

__declspec(noinline) char __fastcall FbvAnyCommon(FBV* a, FBV* b)
{
    unsigned __int64* pb = b->bits;
    unsigned __int64* pa = a->bits;
    unsigned n = (a->nbits + 63) >> 6;
    while (n) {
        unsigned __int64 x = *pa, y = *pb;
        if (x & y)
            return 1;
        pa++;
        pb++;
        n--;
    }
    return 0;
}

__declspec(noinline) unsigned __fastcall FbvNextEx(FBV* v, FBVITER* it)
{
    int bit;
    if (v) {
        it->bv = v;
        it->p = v->bits;
        it->bits = *it->p;
        it->chunk = 0;
    }
    if (it->bits == 0) {
        do {
            it->chunk++;
            if ((unsigned)(it->chunk << 6) >= it->bv->nbits)
                return -1;
            it->p++;
            it->bits = *it->p;
        } while (it->bits == 0);
    }
    bit = BitScan64(it->bits);
    if (bit != -1) {
        bit += it->chunk << 6;
        if ((unsigned)bit < it->bv->nbits) {
            it->bits &= BIT_clear_masks[bit & 63];
            return bit;
        }
    }
    return -1;
}

int FbvNext_bitNum;
unsigned __int64* FbvNext_fbvLast;
unsigned __int64 FbvNext_bitsLast;
FBV* FbvNext_bvLast;
int FbvNext_chunk;

__declspec(noinline) unsigned __fastcall FbvNext(FBV* v)
{
    if (v) {
        FbvNext_bvLast = v;
        FbvNext_fbvLast = v->bits;
        FbvNext_bitsLast = *FbvNext_fbvLast;
        FbvNext_chunk = 0;
    }
    if (FbvNext_bitsLast == 0) {
        do {
            FbvNext_chunk++;
            if ((unsigned)(FbvNext_chunk << 6) >= FbvNext_bvLast->nbits)
                return -1;
            FbvNext_fbvLast++;
            FbvNext_bitsLast = *FbvNext_fbvLast;
        } while (FbvNext_bitsLast == 0);
    }
    FbvNext_bitNum = BitScan64(FbvNext_bitsLast);
    if (FbvNext_bitNum != -1) {
        FbvNext_bitNum += FbvNext_chunk << 6;
        if ((unsigned)FbvNext_bitNum < FbvNext_bvLast->nbits) {
            FbvNext_bitsLast &= BIT_clear_masks[FbvNext_bitNum & 63];
            return FbvNext_bitNum;
        }
    }
    return -1;
}

// ---- sparse bit vectors ----

__declspec(noinline) SBVNODE* __fastcall SbvAlloc(SBV* v)
{
    int k = v->kind;
    SBVNODE* n = rgsbvFreeList[k];
    SBVNODE** fl = &rgsbvFreeList[k];
    SBVNODE* p;
    if (n) {
        *fl = n->next;
        *(volatile unsigned*)&n->base = 0;
        *(volatile SBVNODE**)&n->next = 0;
        *(volatile unsigned __int64*)&n->bits = 0;
        return n;
    }
    n = (SBVNODE*)getmem(k, 10 * sizeof(SBVNODE));
    *fl = p = n + 1;
    while (p < n + 9) {
        p->next = p + 1;
        p++;
    }
    {
        SBVNODE* last = n + 9;
        rgsbvFreeLast[k] = last;
        last->next = 0;
    }
    n->base = 0;
    n->next = 0;
    n->bits = 0;
    return n;
}

__declspec(noinline) SBVNODE* __fastcall SbvGetOrAddNode(SBV* v, unsigned n)
{
    unsigned base = n & ~63u;
    SBVNODE** pp = &v->head;
    SBVNODE* p = *pp;
    SBVNODE* q;
    while (p) {
        if (p->base >= base) {
            if (p->base == base)
                return p;
            break;
        }
        pp = &p->next;
        p = *pp;
    }
    q = SbvAlloc(v);
    q->base = base;
    q->next = *pp;
    *pp = q;
    return q;
}

__declspec(noinline) void __fastcall SbvFreeNode(SBVNODE* n, SBV* v)
{
    int k = v->kind;
    SBVNODE* p;
    for (p = v->head; p; p = p->next) {
        if (p->next == n) {
            p->next = n->next;
            goto unlinked;
        }
    }
    v->head = n->next;
unlinked:
    n->next = 0;
    if (rgsbvFreeList[k] == 0) {
        rgsbvFreeList[k] = n;
        rgsbvFreeLast[k] = n;
    } else {
        rgsbvFreeLast[k]->next = n;
        rgsbvFreeLast[k] = n;
    }
}

__declspec(noinline) void __fastcall SbvFreeRemaining(SBV* v, SBVNODE* n)
{
    int k = v->kind;
    SBVNODE* p;
    SBVNODE* last;
    for (p = v->head; p; p = p->next) {
        if (p->next == n) {
            p->next = 0;
            goto cut;
        }
    }
    v->head = 0;
cut:
    last = n;
    while (last->next)
        last = last->next;
    if (rgsbvFreeList[k] == 0) {
        rgsbvFreeList[k] = n;
        rgsbvFreeLast[k] = last;
    } else {
        rgsbvFreeLast[k]->next = n;
        rgsbvFreeLast[k] = last;
    }
}

__declspec(noinline) void __fastcall SbvFreeList(SBV* v)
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

void __fastcall SbvFree(SBV* v)
{
    if (v) {
        SbvFreeList(v);
        *(SBV**)v = rgbvFreeList[v->kind];
        rgbvFreeList[v->kind] = v;
    }
}

SBV* __fastcall SbvCreate(int kind)
{
    SBV* v = rgbvFreeList[kind];
    if (v) {
        rgbvFreeList[kind] = *(SBV**)v;
        *(SBV**)v = 0;
        v->kind = kind;
        return v;
    }
    v = (SBV*)getmem(kind, 8);
    v->kind = kind;
    return v;
}

void __fastcall SbvSetBit(unsigned n, SBV* v)
{
    SBVNODE* p = SbvGetOrAddNode(v, n);
    p->bits |= BIT_masks[n & 63];
}

void __fastcall SbvClrBit(SBV* v, unsigned n)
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

unsigned char __fastcall SbvTestBit(SBV* v, unsigned n)
{
    SBVNODE* p = v->head;
    unsigned base = n & ~63u;
    for (;;) {
        if (!p)
            return 0;
        if (base <= p->base) {
            if (p->base == base)
                return (p->bits & BIT_masks[n & 63]) != 0;
            return 0;
        }
        p = p->next;
    }
}

unsigned char __fastcall SbvTestAndSetBit(unsigned n, SBV* v)
{
    SBVNODE* p = SbvGetOrAddNode(v, n);
    unsigned __int64 old = p->bits;
    unsigned __int64 m = BIT_masks[n & 63];
    p->bits |= m;
    return (old & m) != 0;
}

__declspec(noinline) unsigned char __fastcall SbvTestAndClrBit(unsigned n, SBV* v)
{
    SBVNODE* p = v->head;
    while (p) {
        if (p->base >= (n & ~63u)) {
            if (p->base == (n & ~63u)) {
                unsigned __int64 old = p->bits;
                unsigned __int64 m = BIT_masks[n & 63];
                p->bits = old & ~m;
                if (p->bits == 0)
                    SbvFreeNode(p, v);
                if (old & m)
                    return 1;
                return 0;
            }
            return 0;
        }
        p = p->next;
    }
    return 0;
}

__declspec(noinline) void __fastcall SbvSetAll(SBV* v, unsigned n)
{
    SBVNODE* cur = v->head;
    SBVNODE* t = 0;
    SBVNODE* prev = 0;
    unsigned base = 0;
    unsigned nodes = (n + 63) >> 6;
    if (nodes > 1) {
        int cnt = nodes - 1;
        do {
            t = cur;
            if (!t) {
                t = SbvAlloc(v);
                if (prev) {
                    t->next = prev->next;
                    prev->next = t;
                } else {
                    t->next = v->head;
                    v->head = t;
                }
            }
            t->base = base;
            base += 64;
            cnt--;
            t->bits = ~0ULL;
            cur = t->next;
            prev = t;
        } while (cnt);
    }
    if (base < n) {
        if (!cur) {
            cur = SbvAlloc(v);
            if (t) {
                cur->next = t->next;
                t->next = cur;
            } else {
                cur->next = v->head;
                v->head = cur;
            }
        }
        cur->base = base;
        do {
            cur->bits |= BIT_masks[base & 63];
            base++;
        } while (base < n);
    }
}

__declspec(noinline) void __fastcall SbvAnd(SBV* src, SBV* dst)
{
    SBVNODE* s = src->head;
    SBVNODE* d = dst->head;
    if (!s) {
        SbvFreeList(dst);
        return;
    }
    while (d) {
        if (!s) {
            SbvFreeRemaining(dst, d);
            return;
        }
        if (d->base == s->base) {
            SBVNODE* t = d;
            d->bits &= s->bits;
            d = d->next;
            if (t->bits == 0)
                SbvFreeNode(t, dst);
            s = s->next;
        } else if (s->base <= d->base) {
            s = s->next;
        } else {
            SBVNODE* t = d;
            d = d->next;
            SbvFreeNode(t, dst);
        }
    }
}

__declspec(noinline) void __fastcall SbvOr(SBV* src, SBV* dst)
{
    SBVNODE* s;
    SBVNODE* d = dst->head;
    SBVNODE** pp;
    if (!d) {
        SbvCopy(src, dst);
        return;
    }
    s = src->head;
    pp = &dst->head;
    do {
        SBVNODE* t;
        if (!s)
            return;
        t = d;
        if (s->base <= d->base) {
            if (s->base < d->base) {
                t = SbvAlloc(dst);
                t->next = d;
                t->base = s->base;
                *pp = t;
            }
            t->bits |= s->bits;
            s = s->next;
        }
        pp = &t->next;
        d = *pp;
    } while (d);
    for (; s; s = s->next) {
        SBVNODE* n = SbvAlloc(dst);
        n->base = s->base;
        n->bits = s->bits;
        *pp = n;
        pp = &n->next;
    }
}

__declspec(noinline) char __fastcall SbvOrWithChange(SBV* src, SBV* dst)
{
    SBVNODE* s;
    SBVNODE* d = dst->head;
    SBVNODE** pp;
    int changed;
    if (!d) {
        SbvCopy(src, dst);
        return dst->head != 0;
    }
    s = src->head;
    pp = &dst->head;
    changed = 0;
    do {
        SBVNODE* t;
        if (!s)
            return changed;
        t = d;
        if (s->base <= d->base) {
            if (s->base < d->base) {
                t = SbvAlloc(dst);
                t->next = d;
                t->base = s->base;
                *pp = t;
            }
            {
                unsigned __int64 old = t->bits;
                t->bits = s->bits | old;
                changed |= (t->bits != old);
            }
            s = s->next;
        }
        pp = &t->next;
        d = *pp;
    } while (d);
    if (s) {
        changed = 1;
        do {
            SBVNODE* n = SbvAlloc(dst);
            n->base = s->base;
            n->bits = s->bits;
            *pp = n;
            s = s->next;
            pp = &n->next;
        } while (s);
    }
    return changed != 0;
}

__declspec(noinline) void __fastcall SbvCopy(SBV* src, SBV* dst)
{
    SBVNODE* cur = dst->head;
    SBVNODE* prev = dst->head;
    SBVNODE* s = src->head;
    SBVNODE* t;
    for (;;) {
        t = cur;
        if (!s)
            break;
        if (!t) {
            t = SbvAlloc(dst);
            cur = 0;
            if (!prev) {
                t->next = dst->head;
                dst->head = t;
            } else {
                t->next = prev->next;
                prev->next = t;
            }
        } else
            cur = t->next;
        t->base = s->base;
        t->bits = s->bits;
        prev = t;
        s = s->next;
    }
    while (t) {
        SBVNODE* nx = t->next;
        SbvFreeNode(t, dst);
        t = nx;
    }
}

SBV* __fastcall SbvCreateFrom(SBV* src)
{
    int k = src->kind;
    SBV* v = rgbvFreeList[k];
    if (v) {
        rgbvFreeList[k] = *(SBV**)v;
        *(SBV**)v = 0;
    } else
        v = (SBV*)getmem(k, 8);
    v->kind = k;
    SbvCopy(src, v);
    return v;
}

__declspec(noinline) void __fastcall SbvMinus(SBV* sub, SBV* dst)
{
    SBVNODE* s = sub->head;
    SBVNODE* d = dst->head;
    while (s && d) {
        if (s->base <= d->base) {
            if (s->base < d->base) {
                s = s->next;
                continue;
            }
            {
                unsigned __int64 mask = ~s->bits;
                d->bits &= mask;
            }
            s = s->next;
            if (d->bits == 0) {
                SBVNODE* nx = d->next;
                SbvFreeNode(d, dst);
                d = nx;
                continue;
            }
        }
        d = d->next;
    }
}

// out = gen | (in - kill); *changed = (out changed) unless it was already set
__declspec(noinline) void __fastcall SbvCalcDataFlow(SBV* out, SBV* gen, SBV* in, SBV* kill, char* changed)
{
    if (*changed == 0) {
        SBV* old = SbvCreateFrom(out);
        SbvCopy(in, out);
        SbvMinus(kill, out);
        SbvOr(gen, out);
        *changed = !SbvCmp(old, out);
        SbvFree(old);
    } else {
        SbvCopy(in, out);
        SbvMinus(kill, out);
        SbvOr(gen, out);
    }
}

__declspec(noinline) unsigned __fastcall SbvNextEx(SBV* v, SBVITER* it)
{
    int bit;
    unsigned r;
    SBVNODE* n;
    if (v) {
        n = v->head;
        it->node = n;
        if (n)
            it->bits = n->bits;
        else
            it->bits = 0;
    } else if (it->bits == 0) {
        if (!it->node)
            return -1;
        n = it->node->next;
        it->node = n;
        if (!n)
            return -1;
        it->bits = n->bits;
    }
    bit = BitScan64(it->bits);
    if (bit == -1)
        return -1;
    r = it->node->base + bit;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}

SBVNODE* SbvNext_sbvLast;
unsigned __int64 SbvNext_bitsLast;

__declspec(noinline) unsigned __fastcall SbvNext(SBV* v)
{
    int bit;
    unsigned r;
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
    bit = BitScan64(SbvNext_bitsLast);
    if (bit == -1)
        return -1;
    r = SbvNext_sbvLast->base + bit;
    SbvNext_bitsLast &= BIT_clear_masks[r & 63];
    return r;
}

__declspec(noinline) char __fastcall SbvAnyCommon(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* cursor;
    unsigned __int64 common;
    if (x) {
        SBVNODE* y = b->head;
        if (y) {
            cursor = 0;
            do {
                if (x->base < y->base) {
                    cursor = 0;
                } else {
                    if (!cursor)
                        cursor = y;
                    do {
                        if (cursor->base == x->base) {
                            common = cursor->bits & x->bits;
                            if (common)
                                return 1;
                            goto next;
                        }
                        cursor = cursor->next;
                    } while (cursor);
                    cursor = 0;
                }
            next:
                x = x->next;
            } while (x);
        }
    }
    return 0;
}

__declspec(noinline) char __fastcall SbvIsSubset(SBV* a, SBV* b)
{
    SBVNODE* y = b->head;
    SBVNODE* x;
    if (!y) {
        if (a->head == 0)
            return 1;
        return 0;
    }
    for (x = a->head; x; x = x->next) {
        if (y->base < x->base)
            return 0;
        if (y->base == x->base) {
            if ((x->bits & y->bits) != y->bits)
                return 0;
            y = y->next;
            if (!y)
                break;
        }
    }
    if (y == 0)
        return 1;
    return 0;
}

__declspec(noinline) unsigned __fastcall SbvFirstBitCommon(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* cursor = 0;
    if (x) {
        SBVNODE* y = b->head;
        for (; y; y = y->next) {
            unsigned base = y->base;
            unsigned __int64 bits = y->bits;
            if (base < x->base) {
                cursor = 0;
                continue;
            }
            if (!cursor)
                cursor = x;
            do {
                if (cursor->base == base) {
                    if ((cursor->bits & bits) && bits) {
                        do {
                            unsigned r = BitScan64(bits);
                            SBVNODE* p;
                            if (r != -1) {
                                r += base;
                                bits &= BIT_clear_masks[r & 63];
                            }
                            for (p = x; p; p = p->next) {
                                if (p->base >= (r & ~63u)) {
                                    if (p->base == (r & ~63u) && (p->bits & BIT_masks[r & 63]))
                                        return r;
                                    break;
                                }
                            }
                        } while (bits);
                    }
                    break;
                }
                cursor = cursor->next;
            } while (cursor);
        }
    }
    return -1;
}
