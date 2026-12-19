// c2.dll interf.obj (F:\SP\vctools\compiler\utc\src\P2\interf.c): interference and aliasing. Points-at sets
// (PAS), address-taken and reaching-definition analysis, setjmp/asm/EH aliasing, call side effects (Itf*), and the
// alias queries the optimizer and register allocator ask (ItfPartialInterf, ItfUseOrDefInRange, ...).
// Functions are in the original's address order; each has its VA. Status per function: interf.md.
#include "c2.h"
#include "interf.h"
#define ICE_FILE C2_SRCDIR L"interf.c"
// Bracket a function whose callees the original kept out of line (docs/c2/decomp.md "Levers")
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

/* ---- module data (.data 0x10d0d884.., .bss 0x10d115fc..) ---- */

int InterfIsBuilt;                    // 0x10d0d884
SYM* GlobMemSym;                     // 0x10d0d8b8
unsigned LastConservativeScopeIndex; // 0x10d11674
unsigned NextPasIndex;               // 0x10d11678
unsigned GlobMemSymIndex;            // 0x10d11680
SBV* PasReferencedByIndirOrSymset;   // 0x10d0d8a4
PASMAPENT* PASMap;                   // 0x10d11694
PASNODE** PointsAtSets;              // 0x10d116b0
unsigned MaxPASIndex;                // 0x10d0d888
PASNODE** PASLists;                  // 0x10d0d88c
int FItfCalledSummarize;             // 0x10d0d890
int PostStackPack;                   // 0x10d0d894
int WorstPASIndexUsed;               // 0x10d0d898
SBV* PasReferenced;                  // 0x10d0d89c
SBV* PasReferencedBySym;             // 0x10d0d8a0
SBV* PasAliasedSyms;                 // 0x10d0d8a8
void* ConstDerefMap;                 // 0x10d0d8ac [I type]
SYM* UnknownGlobMemSym;              // 0x10d0d8b0
SYM* KnownGlobMemSym;                // 0x10d0d8b4
void** ArrayIndexValues;             // 0x10d0d8bc getmem(7, FirstValueNumber * 4) [I type]
GOPTLIST* ArtificialDefs;            // 0x10d0d8c0
SBV* BvUnknownAliasPas;              // 0x10d0d8c4
SBV* BvReturnDefs;                   // 0x10d0d8c8
SBV* BvPtrDefs;                      // 0x10d0d8cc
SBV* BvDstDeref;                     // 0x10d0d8d0
SBV* BvSrcDeref;                     // 0x10d0d8d4
unsigned MaxGlobalValueNum;          // 0x10d0d8d8
SBV* BvExceptDst;                    // 0x10d0d8dc
void* ItfInitValTable[256];          // 0x10d0d8e0 by SSR byte [I type]
unsigned* ItfSymNumMap;              // 0x10d115fc [I type]
void* ItfTlClosedBlocks;             // 0x10d11600 [I type]
int maxAggregatePasPerFunc;          // 0x10d11604
int ItfCanMergeCallPasIndices;       // 0x10d11608
SBV* BvAggregatePasIndices;          // 0x10d1160c
void* AggregatePasIndices;           // 0x10d11610 [I type]
int ItfParamPasTableSz;              // 0x10d11614
void** ItfParamPasTable;             // 0x10d11618 [I type]
unsigned peqIndirNumber;             // 0x10d1161c
void** peqIndirTable;                // 0x10d11620 getmem(7, 0x1000) [I type]
unsigned valueCounter;               // 0x10d11624
void* symValuedFreedList;            // 0x10d11628 [I type]
void* symValuedLast;                 // 0x10d1162c [I type]
void* symValued;                     // 0x10d11630 [I type]
void* valueTable;                    // 0x10d11634 getmem(7, 0x1000), 16-byte entries [I type]
unsigned CurTmpvarSymNum;            // 0x10d11638
unsigned CurTmpvarPasIndex;          // 0x10d1163c
unsigned FirstTmpvarSymNum;          // 0x10d11640
unsigned FirstTmpvarPasIndex;        // 0x10d11644
int WhichSide;                       // 0x10d11648
int ItfHasGlobalBarrier;             // 0x10d1164c
int FuncTooBigForReachingDefs;       // 0x10d11650
unsigned ConstDerefIndex;            // 0x10d11654
unsigned FirstArrayPasIndex;         // 0x10d11658
unsigned NumDefs;                    // 0x10d1165c
unsigned NumDummyIndices;            // 0x10d11660
SYM* GenericTmpSym;                  // 0x10d11664
SYM* TempSymsList;                   // 0x10d11668 linked through SYM.hshIndirNext (+0x30)
SYM* FirstDerefSym;                  // 0x10d1166c
unsigned NextSymNum;                 // 0x10d11670
SYM* SetSymList;                     // 0x10d1167c getmem(0, 0x60), kind SK_12
unsigned KnownGlobMemSymIndex;       // 0x10d11684
unsigned FirstValueNumber;           // 0x10d11688
DEFINFO* DefInfo;                    // 0x10d1168c
unsigned NumPASMapElems;             // 0x10d11690
SBV* BvCantPackInScope;              // 0x10d11698
u8* PasPtrIndirTable;                // 0x10d1169c getmem(0, NextPasIndex), 1 = pointer
u8* PasFPIndirTable;                 // 0x10d116a0
SBV* PasPtrIndirs;                   // 0x10d116a4
SBV* PasFPIndirs;                    // 0x10d116a8
FBV** PointsAtSetBvs;                // 0x10d116ac by PAS index
void* ManagedFieldOffsets;           // 0x10d116b4 [I type]
void* RestrictUserVars;              // 0x10d116b8 [I type]
void* UsedUnaliasedGlobals;          // 0x10d116bc [I type]
unsigned NumPASListsElems;           // 0x10d116c0
SSR* DummySafeGlobal;                // 0x10d116c4 newnametab(&Symtab0, ...)
SSR* DummyGlobal;                    // 0x10d116c8

/* ======== part a: 0x10b71c90 .. 0x10b73c20 (ItfGetRealIndex .. ItfBuildInterference) ======== */

// The kinds of SYM a stack slot can be shared by (temporaries with a frame home, locals, parameters, "ta")
#define ITF_STACK_KIND(k) ((k) == SK_TMP || (k) == SK_AUTO || (k) == SK_PARAM || (k) == SK_TA)

// 10b71c90 regs: pas eax
__declspec(noinline) unsigned __fastcall ItfGetRealIndex(unsigned pas)
{
    if (pas >= NextPasIndex)
        pas = PASMap[pas - NextPasIndex].pas;
    return pas;
}

// 10b71cb0 regs: t esi. Replaces the value-numbered PAS indexes of t's memory operands by their real index.
void __fastcall ItfChangeToRealIndex(TUPLE* t)
{
    TUPLE* l;

    if (t->u.h.iflags & 1) {
        for (l = t->u.instr.src; l; l = l->u.h.next)
            if (l->u.h.kind == TK_INDIR)
                l->u.mem.pas = ItfGetRealIndexInl(l->u.mem.pas);
        for (l = t->u.instr.dst; l; l = l->u.h.next)
            if (l->u.h.kind == TK_INDIR)
                l->u.mem.pas = ItfGetRealIndexInl(l->u.mem.pas);
    }
}

// 10b71d20 regs: pas eax. Gives a value-numbered PAS index a fresh value number (a copy with the same base,
// size and offset).
unsigned __fastcall ItfNewValuePas(unsigned pas)
{
    PASMAPENT* e;

    if (pas >= NextPasIndex) {
        unsigned idx = pas - NextPasIndex;
        return ItfNewPASAux(++MaxGlobalValueNum, PASMap[idx].offset, PASMap[idx].size, PASMap[idx].pas, pas,
                            PASMap[idx].valnum);
    }
    return pas;     // [I] the original returns eax unchanged
}

// 10b71d60 regs: pas eax, t esi. t's PAS becomes a copy of pas at t's offset relative to it.
void __fastcall ItfUpdatePasIndex(TUPLE* t, unsigned pas)
{
    NOINL
    if (pas >= NextPasIndex)
        t->u.mem.pas = ItfNewPAS(pas, PASMap[t->u.mem.pas - NextPasIndex].offset - PASMap[pas - NextPasIndex].offset,
                                 t->u.h.type & 0xfff);
    INL
}

// 10b71da0 regs: pas eax, sym stack. Removes sym from the points-at set pas (and its bit vector).
void __fastcall ItfRemoveSymFromPasIndex(unsigned pas, SYM* sym)
{
    PASNODE *p, *prev;
    FBV* bv;
    ITFSYMNUM* n;
    unsigned num;
    unsigned np;

    prev = 0;
    np = NextPasIndex;
    if (pas >= np)
        pas = PASMap[pas - np].pas;
    if (BvAggregatePasIndices && SbvTestBit(BvAggregatePasIndices, pas))
        return;
    bv = PointsAtSetBvs[pas];
    if (!bv)
        return;
    for (p = PointsAtSets[pas]; p; p = p->next) {
        if (p->sym == sym) {
            for (n = ItfSymNums; n; n = n->next)
                if (n->sym == sym)
                    break;
            num = n ? n->num : 0;
            bv->bits[num >> 6] &= BIT_clear_masks[num & 63];
            if (!prev)
                PointsAtSets[pas] = p->next;
            else
                prev->next = p->next;
            return;
        }
        prev = p;
    }
}

// 10b71e70 regs: pas eax. The single SYM a points-at set holds, or 0.
SYM* __fastcall ItfSimplePasIndex(unsigned pas)
{
    PASNODE* p;
    SYM* s;
    PASMAPENT* e;

    if (pas >= NextPasIndex) {
        e = &PASMap[pas - NextPasIndex];
        pas = e->pas;
    }
    if (BvAggregatePasIndices && SbvTestBit(BvAggregatePasIndices, pas))
        return 0;
    if (!PointsAtSetBvs[pas])
        return 0;
    p = PointsAtSets[pas];
    if (!p || p->next)
        return 0;
    s = p->sym;
    if (s->kind == SK_12)
        return 0;
    return FbvCount(PointsAtSetBvs[pas]) == 1 ? s : 0;
}

// 10b71ee0 regs: sym ecx, leaf eax. Can leaf touch any byte of sym?
int __fastcall ItfPartialInterfSymLeaf(SYM* sym, TUPLE* leaf)
{
    switch (leaf->u.h.kind) {
    case TK_REG:
        if (leaf->u.reg.reg->kind != SK_GR)
            break;
        // a globreg: its pseudo-register symbol
    case TK_SYM:
        return ItfSymsPartialInterf(sym, leaf->u.reg.sym) & 1;
    case TK_INDIR:
        if (!PostStackPack)
            return ItfIsMemberOfPas(sym, leaf->u.mem.pas);
        return ItfStackLocIsMemberOfPas(sym, leaf->u.mem.pas);
    case TK_SYMSET:
        if (!PostStackPack)
            return ItfIsMemberOfPas(sym, leaf->u.set.value);
        return ItfStackLocIsMemberOfPas(sym, leaf->u.set.value);
    }
    return 0;
}

// 10b71f80. Can the two operands overlap (touch a common byte)?
int __fastcall ItfPartialInterf(TUPLE* a, TUPLE* b)
{
    SYM *ra, *rb;

    if (a != b) {
        switch (a->u.h.kind) {
        case TK_REG:
            ra = a->u.reg.reg;
            if (ra->kind != SK_GR) {
                if (b->u.h.kind == TK_REG) {
                    rb = b->u.reg.reg;
                    if (ra->base == rb->base) {
                        if (ra != rb) {
                            if (ra->offset >= rb->offset + rb->size)
                                return 0;
                            if (ra->offset + ra->size <= rb->offset)
                                return 0;
                        }
                        return 1;
                    }
                } else if (b->u.h.kind == TK_REGSET && ra->kind == SK_REG)
                    return SbvTestBit((SBV*)b->u.set.value, ra->base->key);
                break;
            }
        case TK_SYM:
            return ItfPartialInterfSymLeaf(a->u.reg.sym, b);
        case TK_INDIR:
            switch (b->u.h.kind) {
            case TK_REG:
                if (b->u.reg.reg->kind != SK_GR)
                    break;
            case TK_SYM:
                if (!PostStackPack)
                    return ItfIsMemberOfPas(b->u.reg.sym, a->u.mem.pas);
                return ItfStackLocIsMemberOfPas(b->u.reg.sym, a->u.mem.pas);
            case TK_INDIR:
                return ItfPasInterf(a->u.mem.pas, b->u.mem.pas);
            case TK_SYMSET:
                return ItfPasInterf(a->u.mem.pas, b->u.set.value);
            }
            break;
        case TK_REGSET:
            if (b->u.h.kind == TK_REG && b->u.reg.reg->kind == SK_REG)
                return SbvTestBit((SBV*)a->u.set.value, b->u.reg.reg->base->key);
            if (b->u.h.kind == TK_REGSET)
                return (unsigned char)SbvAnyCommon((SBV*)a->u.set.value, (SBV*)b->u.set.value);
            break;
        case TK_SYMSET:
            switch (b->u.h.kind) {
            case TK_REG:
                if (b->u.reg.reg->kind != SK_GR)
                    break;
            case TK_SYM:
                if (!PostStackPack)
                    return ItfIsMemberOfPas(b->u.reg.sym, a->u.set.value);
                return ItfStackLocIsMemberOfPas(b->u.reg.sym, a->u.set.value);
            case TK_INDIR:
                return ItfPasInterf(a->u.set.value, b->u.mem.pas);
            case TK_SYMSET:
                return ItfPasInterf(a->u.set.value, b->u.set.value);
            }
            break;
        }
        return 0;
    }
    return 1;
}

// 10b721a0. Does a cover every byte of b?
int __fastcall ItfTotalInterf(TUPLE* a, TUPLE* b)
{
    SYM *ra, *rb;

    if (a == b)
        return 1;
    switch (a->u.h.kind) {
    case TK_REG:
        ra = a->u.reg.reg;
        if (ra->kind != SK_GR) {
            if (b->u.h.kind != TK_REG)
                goto fail;
            rb = b->u.reg.reg;
            if (ra->base != rb->base)
                goto fail;
            if (ra->offset > rb->offset ||
                ra->offset + ra->size < rb->offset + rb->size)
                goto fail;
            return 1;
        }
        // a globreg: its pseudo-register symbol
    case TK_SYM:
        if (b->u.h.kind != TK_SYM && (b->u.h.kind != TK_REG || b->u.reg.reg->kind != SK_GR))
            goto fail;
        return ItfSymsTotalInterf(a->u.reg.sym, b->u.reg.sym);
    case TK_INDIR:
        if (b->u.h.kind != TK_INDIR)
            goto fail;
        if (a->u.mem.pas != b->u.mem.pas)
            goto fail;
        if (a->u.mem.pas < FirstValueNumber)
            goto fail;
        return IndirCompleteOverlap(a, b);
    }
fail:
    return 0;
}

// 10b72240 regs: from eax, to edx, x stack. Is x (a leaf; or the sources of an instruction, by default from)
// possibly written by an instruction in [from, to]?
int __fastcall ItfKilledInRange(TUPLE* from, TUPLE* to, TUPLE* x)
{
    TUPLE *t, *d, *s, *end;

    if (!x)
        x = from;
    end = to->u.h.next;
    if (!((1 << x->u.h.kind) & TK_LEAF_MASK)) {
        for (t = from; t != end; t = t->u.h.next)
            if (t->u.h.iflags & 1)
                for (d = t->u.instr.dst; d; d = d->u.h.next)
                    for (s = x->u.instr.src; s; s = s->u.h.next)
                        if (ItfPartialInterf(d, s))
                            return 1;
    } else {
        for (t = from; t != end; t = t->u.h.next)
            if (t->u.h.iflags & 1)
                for (d = t->u.instr.dst; d; d = d->u.h.next)
                    if (ItfPartialInterf(d, x))
                        return 1;
    }
    return 0;
}

// 10b72320 regs: from eax, to ecx, t stack. Can instruction t move across [from, to]: no instruction there
// reads what t writes or writes what t reads or writes?
int __fastcall ItfMovableInRange(TUPLE* from, TUPLE* to, TUPLE* t)
{
    TUPLE *i, *d, *l, *end, *tsrc, *tdst;

    end = to->u.h.next;
    for (i = from; i != end; i = i->u.h.next) {
        if (i->u.h.iflags & 1) {
            tsrc = t->u.instr.src;
            for (d = i->u.instr.dst; d; d = d->u.h.next) {
                for (l = tsrc; l; l = l->u.h.next)
                    if (ItfPartialInterf(d, l))
                        return 0;
                for (l = t->u.instr.dst; l; l = l->u.h.next)
                    if (ItfPartialInterf(d, l))
                        return 0;
            }
            if (i->u.instr.src) {
                tdst = t->u.instr.dst;
                for (l = i->u.instr.src; l; l = l->u.h.next)
                    for (d = tdst; d; d = d->u.h.next)
                        if (ItfPartialInterf(l, d))
                            return 0;
            }
        }
    }
    return 1;
}

// 10b723f0 regs: from ecx, to eax, leaf stack. First instruction in [from, to] that reads or writes leaf.
TUPLE* __fastcall ItfUseOrDefInRange(TUPLE* from, TUPLE* to, TUPLE* leaf)
{
    TUPLE *t, *l, *end;

    end = to->u.h.next;
    for (t = from; t != end; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            for (l = t->u.instr.src; l; l = l->u.h.next)
                if (ItfPartialInterf(l, leaf))
                    return t;
            for (l = t->u.instr.dst; l; l = l->u.h.next)
                if (ItfPartialInterf(l, leaf))
                    return t;
        }
    }
    return 0;
}

// 10b72460 regs: from ecx, to eax, leaf ebx. First instruction in [from, to] that reads leaf.
TUPLE* __fastcall ItfUseInRange(TUPLE* from, TUPLE* to, TUPLE* leaf)
{
    TUPLE *t, *l, *end = to->u.h.next;

    for (t = from; t != end; t = t->u.h.next)
        if (t->u.h.iflags & 1)
            for (l = t->u.instr.src; l; l = l->u.h.next)
                if (ItfPartialInterf(l, leaf))
                    return t;
    return 0;
}

// 10b724b0 regs: from ecx, to eax, leaf ebx. First instruction in [from, to] that writes leaf.
TUPLE* __fastcall ItfDefInRange(TUPLE* from, TUPLE* to, TUPLE* leaf)
{
    TUPLE *t, *l;

    to = to->u.h.next;
    for (t = from; t != to; t = t->u.h.next)
        if (t->u.h.iflags & 1)
            for (l = t->u.instr.dst; l; l = l->u.h.next)
                if (ItfPartialInterf(l, leaf))
                    return t;
    return 0;
}

// Frame offset of a stack symbol within its base's storage after stack packing (ItfSyms*Interf)
#define ITF_STACK_OFFSET(s, base) \
    (((base)->kind == SK_TMP ? (base)->u28.frameOff : (base)->ssr->offset) + (s)->offset - (base)->offset)

// 10b72500 regs: a esi, b edi. Can two symbols overlap: the same storage with overlapping ranges, or, after
// stack packing, stack slots whose frame ranges overlap?
int __fastcall ItfSymsPartialInterf(SYM* a, SYM* b)
{
    SYM* ba = a->base;
    SYM* bb = b->base;
    int oa, ob;

    if (ba == bb) {
        if (a == b || (b->offset < a->offset + a->size && a->offset < b->offset + b->size))
            goto yes;
        return 0;
    }
    if (PostStackPack && ITF_STACK_KIND(b->kind) && ITF_STACK_KIND(a->kind)) {
        oa = ITF_STACK_OFFSET(a, ba);
        ob = ITF_STACK_OFFSET(b, bb);
        if (oa < ob + b->size && ob < oa + a->size)
            goto yes;
    }
    return 0;
yes:
    return 1;
}

// 10b725b0 regs: a esi, b edi. Does a cover every byte of b?
int __fastcall ItfSymsTotalInterf(SYM* a, SYM* b)
{
    SYM* ba = a->base;
    SYM* bb = b->base;
    int oa, ob;

    if (ba == bb) {
        if (a->offset <= b->offset && a->offset + a->size >= b->offset + b->size)
            return 1;
        return 0;
    }
    if (PostStackPack && ITF_STACK_KIND(a->kind) && ITF_STACK_KIND(b->kind)) {
        oa = ITF_STACK_OFFSET(a, ba);
        ob = ITF_STACK_OFFSET(b, bb);
        if (oa <= ob && ob + b->size <= oa + a->size)
            return 1;
    }
    return 0;
}

// 10b72660 regs: s ecx, pas eax. Is (the storage base of) s in points-at set pas? Index 1 is "everything".
int __fastcall ItfIsMemberOfPas(SYM* s, unsigned pas)
{
    SYM *base, *m;
    PASNODE *p, *q;

    if (pas == 1)
        return 1;
    base = s->base;
    pas = ItfGetRealIndexInl(pas);
    switch (base->kind) {
    case SK_AUTO:
    case SK_PARAM:
        if (!(base->fl5 & 2))
            break;
        if (base->fl5 & 4) {
            for (p = PointsAtSets[pas]; p; p = p->next) {
                m = p->sym;
                if (m->kind == SK_12) {
                    for (q = m->pasList; q; q = q->next)
                        if (q->sym == base)
                            return 1;
                } else if (m == base)
                    return 1;
            }
        } else if (pas >= NumDummyIndices) {
            for (p = PointsAtSets[pas]; p; p = p->next)
                if (p->sym == base)
                    return 1;
        }
        break;
    case SK_GLOBAL:
    case SK_GLOBAL8:
        if ((base->fl5 & 4) && !(base->fl5 & 2))
            break;
        if (!base->ssr || (base->ssr->flags & 0x2000)) {
            for (p = PointsAtSets[pas]; p; p = p->next)
                if (p->sym == base || p->sym == UnknownGlobMemSym)
                    return 1;
        } else {
            for (p = PointsAtSets[pas]; p; p = p->next)
                if (p->sym == base || p->sym == KnownGlobMemSym)
                    return 1;
        }
        break;
    }
    return 0;
}

// 10b72790 regs: pas eax. Does pas hold only locals and parameters?
int __fastcall ItfIsOnlyStackSymPas(unsigned pas)
{
    PASNODE* p;
    SYM* s;

    if (!Globopt_flag || FWvmSafe || !InterfIsBuilt || pas == 1)
        return 0;
    pas = ItfGetRealIndexInl(pas);
    p = PointsAtSets[pas];
    if (!p)
        return 0;
    for (; p; p = p->next) {
        s = p->sym;
        if (s->kind == SK_12) {
            if (s == UnknownGlobMemSym || s == KnownGlobMemSym)
                return 0;
        } else if (s->kind != SK_AUTO && s->kind != SK_PARAM)
            return 0;
    }
    return 1;
}

// 10b72820 regs: newBase eax, old edx. SymMakeEquiv made old a member of newBase's class: rename it in every
// points-at set.
void __fastcall ItfChangePasSymEquivBase(SYM* newBase, SYM* old)
{
    unsigned i;
    PASNODE* p;
    SYM* s;

    if (!InterfIsBuilt)
        return;
    for (i = 1; i < NextPasIndex; i++)
        for (p = PointsAtSets[i]; p; p = p->next)
            if (p->sym == old)
                p->sym = newBase;
    for (p = UnknownGlobMemSym->pasList; p; p = p->next)
        if (p->sym == old)
            p->sym = newBase;
    for (p = KnownGlobMemSym->pasList; p; p = p->next)
        if (p->sym == old)
            p->sym = newBase;
    for (s = SetSymList; s; s = s->hshIndirNext)
        for (p = s->pasList; p; p = p->next)
            if (p->sym == old)
                p->sym = newBase;
    if (SbvTestAndClrBit(old->key, PasAliasedSyms))
        SbvSetBitInl(newBase->key, PasAliasedSyms);
}

// 10b72930 regs: s eax, pas edi. ItfIsMemberOfPas after stack packing: also true when a slot sharing s's frame
// storage is in the set.
int __fastcall ItfStackLocIsMemberOfPas(SYM* s, unsigned pas)
{
    SYMLIST* o;

    if (ItfIsMemberOfPas(s, pas))
        return 1;
    if (ITF_STACK_KIND(s->kind))
        for (o = StkGetOverlayedSyms(s); o; o = o->next)
            if ((o->sym->fl5 & 2) && ItfIsMemberOfPas(o->sym, pas))
                return 1;
    return 0;
}

// 10b72990 regs: a ecx, b eax. Can two points-at sets overlap? 1 = everything, 2 = nothing.
int __fastcall ItfPasInterf(unsigned a, unsigned b)
{
    PASMAPENT *ea, *eb;
    PASNODE *p, *outer;
    SYM* s;
    SYMLIST* o;

    if (a == 2 || b == 2)
        return 0;
    if (a == b || a == 1 || b == 1)
        return 1;
    if (a >= NextPasIndex) {
        ea = &PASMap[a - NextPasIndex];
        if (b >= NextPasIndex && PtrValueSensitivity) {
            eb = &PASMap[b - NextPasIndex];
            if (ea->valnum == eb->valnum) {
                // the same pointer value: compare the byte ranges
                if ((long)(ea->size + ea->offset) <= (long)eb->offset ||
                    (long)(eb->size + eb->offset) <= (long)ea->offset)
                    return 0;
                return 1;
            }
        }
        a = ea->pas;
    }
    b = ItfGetRealIndexInl(b);
    if (FbvAnyCommon(PointsAtSetBvs[a], PointsAtSetBvs[b])) {
        // a float and a pointer can't be the same object
        if (ItfIndirPasIsFP(a) && ItfIndirPasIsPtr(b))
            return 0;
        if (ItfIndirPasIsFP(b) && ItfIndirPasIsPtr(a))
            return 0;
        return 1;
    }
    if (!PostStackPack)
        return 0;
    // after stack packing a slot of a may share storage with a member of b
    outer = 0;
    for (p = PointsAtSets[a]; p; ) {
        s = p->sym;
        if (s->kind == SK_12 && s != UnknownGlobMemSym && s != KnownGlobMemSym) {
            outer = p;
            p = s->pasList;
            if (!p) {
                p = outer->next;
                continue;
            }
            s = p->sym;
        }
        if (ITF_STACK_KIND(s->kind))
            for (o = StkGetOverlayedSyms(s); o; o = o->next)
                if ((o->sym->fl5 & 2) && ItfIsMemberOfPas(o->sym, b))
                    return 1;
        p = p->next;
        if (!p && outer) {
            p = outer->next;
            outer = 0;
        }
    }
    return 0;
}

// 10b72b40 regs: a ebx, b edi, off eax. Like ItfPartialInterf, but for two disjoint references through the same
// pointer value returns 2 and the distance in *off.
int __fastcall ItfInterferenceOffset(TUPLE* a, TUPLE* b, long* off)
{
    *off = 0;
    if (ItfPartialInterf(a, b))
        return 1;
    if (a->u.h.kind == TK_INDIR && b->u.h.kind == TK_INDIR)
        return ItfPasInterferenceOffset(a->u.mem.pas, b->u.mem.pas, a->u.h.type & 0xfff, b->u.h.type & 0xfff, off);
    return 0;
}

// 10b72b90 regs: pa eax, pb ecx, sizes stack, off esi
int __fastcall ItfPasInterferenceOffset(unsigned pa, unsigned pb, int sizeA, int sizeB, long* off)
{
    unsigned ia, ib;

    if (pa >= NextPasIndex && pb >= NextPasIndex) {
        ia = pa - NextPasIndex;
        ib = pb - NextPasIndex;
        if (PASMap[ia].valnum == PASMap[ib].valnum) {
            if (PASMap[ia].offset < PASMap[ib].offset)
                *off = PASMap[ib].offset - PASMap[ia].offset - sizeA + 1;
            else
                *off = PASMap[ib].offset - PASMap[ia].offset + sizeB - 1;
            return 2;
        }
    }
    return 0;
}

// 10b72bf0 regs: pas eax, off ecx, size stack. A value-numbered PAS index for the bytes [off, off + size) from
// the pointer of pas.
unsigned __fastcall ItfNewPAS(unsigned pas, long off, unsigned size)
{
    PASMAPENT* e;

    if (Globopt_flag && !FWvmSafe && InterfIsBuilt && pas >= NextPasIndex) {
        unsigned idx = pas - NextPasIndex;
        return ItfNewPASAux(PASMap[idx].valnum, off + PASMap[idx].offset, size, PASMap[idx].pas, pas, 0);
    }
    return pas;     // [I] the original returns eax unchanged
}

// 10b72c50 regs: size eax, rest stack. Finds or makes the PASMap entry (real index realPas, value number valnum,
// size, offset) and links it with every PAS index it may interfere with (PASLists). oldValnum != 0: a renamed
// value (ItfNewValuePas): the new index interferes with everything the old value number did.
unsigned __fastcall ItfNewPASAux(unsigned valnum, long off, unsigned size, unsigned realPas, unsigned pas,
                                 unsigned oldValnum)
{
    int i, n;
    unsigned idx, k;
    PASMAPENT *e, *m;
    PASNODE *p, *q;
    SBV* bv;
    SBVITER32 it;

    if (!oldValnum) {
        for (i = MaxPASIndex - NextPasIndex; i >= 0; i--) {
            e = &PASMap[i];
            if (e->valnum == valnum && e->offset == off && e->size == size)
                return i + NextPasIndex;
        }
    }
    if (MaxPASIndex - NextPasIndex + 1 == NumPASMapElems) {
        n = (NumPASMapElems >> 2) + 1;
        m = (PASMAPENT*)getmem(0, (NumPASMapElems + n) * sizeof(PASMAPENT));
        memcpy(m, PASMap, NumPASMapElems * sizeof(PASMAPENT));
        NumPASMapElems += n;
        PASMap = m;
    }
    idx = ++MaxPASIndex;
    e = &PASMap[idx - NextPasIndex];
    e->pas = realPas;
    e->valnum = valnum;
    e->offset = off;
    e->size = size;
    if (idx == NumPASListsElems) {
        n = (NumPASListsElems >> 2) + 1;
        q = (PASNODE*)getmem(0, (NumPASListsElems + n) * sizeof(PASNODE*));
        memcpy(q, PASLists, NumPASListsElems * sizeof(PASNODE*));
        NumPASListsElems += n;
        PASLists = (PASNODE**)q;
    }
    bv = SbvCreateInl(8);
    if (!oldValnum) {
        // the other copies of this value that overlap, and every real index pas may touch
        for (i = MaxPASIndex - NextPasIndex; i >= 0; i--) {
            if (PASMap[i].valnum == valnum) {
                k = i + NextPasIndex;
                if (ItfPasInterf(idx, k))
                    SbvSetBitGInl(k, bv);
            }
        }
        for (p = PASLists[pas]; p; p = p->next) {
            k = (unsigned)p->sym;
            if (k < NextPasIndex || PASMap[k - NextPasIndex].valnum != valnum)
                SbvSetBitGInl(k, bv);
        }
    } else {
        for (i = MaxPASIndex - NextPasIndex; i >= 0; i--)
            if (PASMap[i].valnum == oldValnum)
                SbvSetBitGInl(i + NextPasIndex, bv);
        for (p = PASLists[pas]; p; p = p->next)
            SbvSetBitGInl((unsigned)p->sym, bv);
        SbvSetBitGInl(pas, bv);
    }
    if (bv->head) {
        for (k = SbvNextEx(bv, (SBVITER*)&it); k != (unsigned)-1; k = SbvNextExInl(&it)) {
            q = (PASNODE*)getmem(0, sizeof(PASNODE));
            q->sym = (SYM*)idx;
            q->next = PASLists[k];
            PASLists[k] = q;
            q = (PASNODE*)getmem(0, sizeof(PASNODE));
            q->sym = (SYM*)k;
            q->next = PASLists[idx];
            PASLists[idx] = q;
        }
        SbvFreeListInl(bv);
    }
    *(SBV**)bv = rgbvFreeList[bv->kind];
    rgbvFreeList[bv->kind] = bv;
    SbvSetBitInl(idx, PasReferenced);
    if (SbvTestBitInl(PasReferencedBySym, pas))
        SbvSetBitInl(idx, PasReferencedBySym);
    if (SbvTestBitInl(PasReferencedByIndirOrSymset, pas))
        SbvSetBitInl(idx, PasReferencedByIndirOrSymset);
    return idx;
}

// Does [oa, oa + sa) contain [ob, ob + sb)?
__forceinline static int ItfRangeCoversInl(long oa, int sa, long ob, int sb)
{
    if (oa <= ob && oa + sa >= ob + sb)
        return 1;
    return 0;
}

// 10b73200 regs: stack, stack. Do two TK_INDIRs with the same PAS through a local array (SYM fl5 & 8) at constant
// offsets cover the same bytes: a's range contains b's? The base register may be defined by base +/- constants.
int __fastcall IndirCompleteOverlap(TUPLE* a, TUPLE* b)
{
    TUPLE *ba, *bb, *def, *l;
    SYM *sa, *sb;
    long da, db;
    u32 op;

    if (a->u.mem.index || b->u.mem.index)
        return 0;
    ba = a->u.mem.base;
    da = a->u.mem.disp;
    bb = b->u.mem.base;
    db = b->u.mem.disp;
    if (((1 << ba->u.h.kind) & 6) && (def = ba->u.reg.sym->def) != 0
        && !(ba->u.h.kind == TK_REG && ba->u.reg.reg->kind == SK_REG)) {
        op = def->u.h.opcode;
        sa = 0;
        if (op != OPADD && op != OPSUB)
            return 0;
        for (l = def->u.instr.src; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_SYM || l->u.h.kind == TK_REG) {
                if (sa)
                    return 0;
                sa = l->u.reg.sym;
            } else if (l->u.h.kind == TK_ICONST) {
                if (op == OPADD)
                    da += (long)l->u.icon.value;
                else {
                    if (l == def->u.instr.src)
                        return 0;
                    da -= (long)l->u.icon.value;
                }
            } else
                return 0;
        }
    } else
        sa = ba->u.reg.sym;
    if (!(sa->fl5 & 8))
        return 0;
    if (((1 << bb->u.h.kind) & 6) && (def = bb->u.reg.sym->def) != 0) {
        op = def->u.h.opcode;
        sb = 0;
        if (op != OPADD && op != OPSUB)
            return 0;
        for (l = def->u.instr.src; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_SYM || l->u.h.kind == TK_REG) {
                if (sb)
                    return 0;
                sb = l->u.reg.sym;
            } else if (l->u.h.kind == TK_ICONST) {
                if (op == OPADD)
                    db += (long)l->u.icon.value;
                else {
                    if (l == def->u.instr.src)
                        return 0;
                    db -= (long)l->u.icon.value;
                }
            } else
                return 0;
        }
    } else
        sb = bb->u.reg.sym;
    if (!(sb->fl5 & 8))
        return 0;
    return ItfRangeCoversInl(da, a->u.h.type & 0xfff, db, b->u.h.type & 0xfff);
}

// 10b733b0. Whole-program analysis: every memory reference in the stream gets PAS 1 ("may touch anything");
// nested tuple lists are walked, EH state lists handed to WpaBUEnterTupList.
void __fastcall ItfWPASetPasIndexTupList(TUPLE* t)
{
    TUPLE* l;
    int i;

    for (; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        switch (t->u.h.opcode) {
        case 0x2ce:     // a nested tuple list
            ItfWPASetPasIndexTupList(t->u.tl.list);
            break;
        case OPPUSHSTATE:
            // [I] the state's handler tuple list: aux->f4->(SYM+0x34)->f8->[0]->f1c
            WpaBUEnterTupList(*(TUPLE**)(**(char***)(*(char**)(*(char**)((char*)t->u.eh.aux + 4) + 0x34) + 8)
                                         + 0x1c));
            break;
        default:
            for (i = 0, l = t->u.instr.dst; ; l = l->u.h.next) {
                if (!l) {
                    if (i++)
                        break;
                    l = t->u.instr.src;
                    if (!l)
                        break;
                }
                if (l->u.h.kind == TK_INDIR)
                    l->u.mem.pas = 1;
            }
            break;
        }
    }
}

// The function's call-graph node when it is this function's own (or, under PGO, the clone's original): the
// CGNODE record whole-program analysis reads
__forceinline static CGNODE* ItfOwnCgNodeInl(SSR_FUNC* e, int pogoMaster)
{
    CGNODE* cg = e->cg;
    if (cg && (e == cg->entry || (pogoMaster == 1 && SSRF_ORIGENTRY(e) == cg->entry)))
        return cg;
    return 0;
}

// 10b73430 regs: f ebx. Builds the function's alias information: address-taken symbols, reaching definitions,
// points-at sets (PAS) and their interference lists, setjmp and call side effects. Sets InterfIsBuilt.
// Keep the restrict-entry-def inserter out of line (the original calls it; inlining adds a CreateRestrictUserVarDef call).
__declspec(noinline) void __fastcall InsertRestrictUserVarEntryDefs(FUNC* f);
void __fastcall ItfBuildInterference(FUNC* f)
{
    unsigned nAddrTaken, nLocals, nAliased, nDefs, nDummy;
    SBV *locals, *other, *diff;
    SYM** syms;
    BLOCKLIST* bl;
    SETJMPLIST* sjl;
    FUNCINTERF* fi;
    SBV* bv;
    GOPTLIST* a;
    CGNODE* cg;
    int pogoMaster;

    WpaBottomUpLocalProcessFunc(f);
    ItfRepairScopes(f);
    FItfCalledSummarize = 0;
    ItfInlineAssumptions(f);
    freememInl(7);
    freememInl(8);
    ItfCanMergeCallPasIndices = !(f->flags & 0x100);
    FuncTooBigForReachingDefs = 0;
    WorstPASIndexUsed = 0;
    ItfHasGlobalBarrier = 0;
    ItfSymNumMap = 0;
    nAddrTaken = ComputeAddressTaken(f, ((BLOCK*)f->fg->g.first)->first);
    NextPasIndex = nAddrTaken * 3 + 6;
    LastConservativeScopeIndex = NextPasIndex - 1;
    PasFPIndirs = SbvCreateInl(8);
    PasPtrIndirs = SbvCreateInl(8);
    BvPtrDefs = SbvCreateInl(8);
    BvExceptDst = SbvCreateInl(0);
    if (f->flags & 0x100) {
        // setjmp: locals live across a setjmp interfere with everything the longjmp may reach
        locals = SbvCreateInl(8);
        other = SbvCreateInl(8);
        nLocals = EnumerateLocalSyms(locals, other);
        diff = SbvCreateFrom(other);
        SbvMinus(locals, diff);
        syms = (SYM**)getmem(7, nLocals * sizeof(SYM*));
        bl = SetjmpGenAndKill((BLOCK*)f->fg->g.first, nLocals, locals, syms, diff);
        GrgPropagateSetsForwards(f, 0);
        GrgPropagateSetsBackwards(f);
        sjl = GetSetjmpLiveness(bl, locals, nLocals, syms);
        fi = GetFuncSetjmpInterf((BLOCK*)f->fg->g.first, sjl, nLocals, locals, other, syms, diff);
        SbvFreeHInl(locals);
        SbvFreeHInl(other);
        if (diff)
            SbvFreeHInl(diff);
    }
    KnownGlobMemSymIndex = NextPasIndex;
    GlobMemSymIndex = NextPasIndex + 1;
    NextPasIndex += 2;
    FirstArrayPasIndex = NextPasIndex;
    InsertGlobalDummyDefs(f);
    nAliased = AllocateSymAliasInfoStructs(FuncTooBigForReachingDefs);
    InsertRestrictUserVarEntryDefs(f);
    if (FuncTooBigForReachingDefs)
        MergeAliasedSyms(f);
    FirstValueNumber = NextPasIndex;
    nDefs = EnumerateDefinitions(((BLOCK*)f->fg->g.first)->first, nAliased);
    DefInfo = ComputeReachingDefs(f, nDefs, nAliased);
    ArrayIndexValues = (void**)getmem(7, FirstValueNumber * sizeof(void*));
    TempSymsList = 0;
    GenericTmpSym = 0;
    NumDefs = nDefs;
    ConstDerefIndex = 0;
    if (BottomOpt) {
        BvReturnDefs = SbvCreateInl(8);
        WhichSide = 3;
        BvDstDeref = SbvCreateInl(8);
        BvSrcDeref = SbvCreateInl(8);
    }
    PasReferenced = SbvCreateInl(0);
    PasReferencedBySym = SbvCreateInl(0);
    PasReferencedByIndirOrSymset = SbvCreateInl(0);
    nDummy = ComputeReachesAndAliases(f, (BLOCK*)f->fg->g.first, nAddrTaken);
    NumDummyIndices = nDummy;
    ComputeDefAliasesClosure(nAliased, nDefs);
    RemoveAddressTrackableLocals();
    FirstTmpvarPasIndex = CurTmpvarPasIndex = NextPasIndex;
    NextPasIndex += 16;
    FirstTmpvarSymNum = CurTmpvarSymNum = NextSymNum;
    NextSymNum += 16;
    BvUnknownAliasPas = SbvCreateInl(0);
    ComputePointsAtSets(0, 0, nDummy, nAliased);                  // the first two are unused
    if (f->flags & 0x100)
        AddSetjmpPointsAtSets(sjl, fi, NextSymNum);
    ItfParamPasTableSz = 0;
    if (BottomOpt) {
        if (!FuncTooBigForReachingDefs) {
            ItfFlagParamsGoingGlobal(f, nAliased, nDefs);
            ItfSummarizeFuncInterf(f, nAliased, nDefs);
            FItfCalledSummarize = 1;
        } else {
            // no summary: the whole-program information about this function is unknown
            pogoMaster = PogoMasterFlag;
            if ((cg = ItfOwnCgNodeInl(f->entry, pogoMaster)) != 0)
                cg->wpa70 &= ~4;
            if ((cg = ItfOwnCgNodeInl(f->entry, pogoMaster)) != 0)
                cg->wpa70 &= ~8;
            if ((cg = ItfOwnCgNodeInl(f->entry, pogoMaster)) != 0)
                cg->wpa70 &= ~1;
            if ((cg = ItfOwnCgNodeInl(f->entry, pogoMaster)) != 0)
                cg->wpa70 &= ~2;
            if ((cg = ItfOwnCgNodeInl(f->entry, pogoMaster)) != 0)
                cg->flags &= ~1;
            if ((cg = ItfOwnCgNodeInl(f->entry, pogoMaster)) != 0)
                cg->flags &= ~2;
        }
        if (BvReturnDefs)
            SbvFreeHInl(BvReturnDefs);
        BvReturnDefs = 0;
        if (BvDstDeref)
            SbvFreeHInl(BvDstDeref);
        BvDstDeref = 0;
        if (BvSrcDeref)
            SbvFreeHInl(BvSrcDeref);
        BvSrcDeref = 0;
    }
    bv = MapPointsAtSets(((BLOCK*)f->fg->g.first)->first, 0, 0);            // the last two are unused
    BuildPasTypeTables();
    BuildPASLists(bv, NextPasIndex, MaxPASIndex);
    // unlink and free the dummy definitions InsertGlobalDummyDefs / InsertRestrictUserVarEntryDefs added
    for (; ArtificialDefs; ArtificialDefs = ArtificialDefs->next) {
        TUPLE* t = (TUPLE*)ArtificialDefs->data;
        t->u.ins.prev->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
    }
    freememInl(7);
    freememInl(8);
    ItfOutlineAssumptions(f);
    ItfRemoveScopes(f);
    InterfIsBuilt = 1;
    ItfCSERefineInfo(f);
}

// Raw EH-info fields ComputeAddressTaken reads (EH_INFO / try records are not laid out yet).
// ProcessEhAliasing(start, endLabel, unused, ...): its third parameter is dropped by LTCG (opt.h).
#define EHF(p, off, T) (*(T*)((char*)(p) + (off)))

// The restrict test of ComputeAddressTaken's two operand loops is ItfIsRestrictInl (types.h, part d).
// Pushes s on RestrictUserVars unless a SYM of the same SSR is already there.
__forceinline static void ItfAddRestrictUserVar(SYM* s)
{
    PASNODE* p;
    if (s->ssr)
        for (p = RestrictUserVarList; p; p = p->next)
            if (s->ssr == p->sym->ssr)
                return;
    p = (PASNODE*)getmem(7, 8);
    p->next = RestrictUserVarList;
    p->sym = s;
    RestrictUserVarList = p;
}

// Tracking n unaliased globals across c calls costs about 2nc
__forceinline static int ItfTooManyUnaliasedGlobals(int n, int c)
{
    return n * c * 2 > 100000;
}

NOINL
// 10b73c20 regs: stack (f, t)
// Walks the function's tuples once before the interference is built: marks address-taken symbols, folds
// `t = &x + c; ... [t]` into a direct reference to an equivalence of x, collects restrict pointers and the globals
// that can be tracked unaliased, and hands asm/EH tuples to their aliasing helpers. Returns the number of user
// scopes + 1 (or 1 when the function is too big for reaching defs).
unsigned __fastcall ComputeAddressTaken(FUNC* f, TUPLE* t)
{
    unsigned scopes = 1;
    int nInstrs = 0;
    int nCalls = 0;
    int nUnaliased = 0;
    int callsSafe = 1;
    TUPLE* e;
    TUPLE* next;
    TUPLE* p;
    TUPLE* l;
    SYM* s;

    UsedUnaliasedGlobals = 0;
    RestrictUserVars = 0;
    ManagedFieldOffsets = 0;
    if (NewSyms) {
        for (e = ((BLOCK*)f->fg->g.first)->first->u.h.next; e; e = e->u.h.next)
            if (e->u.h.kind == TK_ENTRY)
                break;
        p = TupAlloc(TK_PRAGMA);
        p->u.h.opcode = OPBLKSTART;
        p->u.ins.line = 0;
        TupInsertAfterInl(e, p);
        TUP_SCOPELIST(p) = NewSyms;
        for (e = ((BLOCK*)f->fg->g.last)->end->u.ins.prev; e; e = e->u.ins.prev)
            if (e->u.h.kind == TK_EXIT)
                break;
        p = TupAlloc(TK_PRAGMA);
        p->u.h.opcode = OPBLKEND;
        p->u.ins.line = 0;
        TupInsertBeforeInl(e, p);
        TUP_SCOPELIST(p) = NewSyms;
        NewSyms = 0;
    }
    if (!(f->flags & FUNCF_EHS))
        BvCantPackInScope = SbvCreateInl(4);

    for (; t; t = next) {
        next = t->u.h.next;
        if (TUP_IS_INSTR(t)) {
            nInstrs++;
            ((u8*)&t->u.ins.seqno)[0] = 0;
            ((u8*)&t->u.ins.seqno)[1] = 0;
            switch (t->u.h.opcode) {
            case OPCMP:
                continue;
            case OPASM:
                ProcessAsmAliasing((TUPLE*)t->u.eh.aux);
                continue;
            case OPPUSHSTATE: {
                void* r = EHF(EHF(t->u.eh.aux, 4, void*), 0x34, void*);
                ProcessEhAliasing(((BLOCK*)*EHF(r, 8, void**))->first, 0, 0, 1, (f->flags >> 3) & 1, 0);
                continue;
            }
            case OPEHTRY:
                if (!(f->flags & FUNCF_EHS)) {
                    void* x = EHF(EHF(t->u.eh.aux, 0xc, void*), 0x20, void*);
                    if (x)
                        ProcessEhAliasing(t, EHF(x, 0x10, SSR_LABEL*)->tuple, 0, 0, 0, 0);
                }
                continue;
            case OPTRY: {
                void* aux = t->u.eh.aux;
                TUPLE* lab;
                if (EHF(aux, 4, int) == 2)
                    lab = EHF(aux, 0x30, SSR_LABEL*)->tuple;
                else
                    lab = EHF(aux, 0x1c, SSR_LABEL*)->tuple;
                ProcessEhAliasing(t, lab, 0, 0, (f->flags >> 3) & 1, 1);
                continue;
            }
            case OPCALL: {
                SSR* fe;
                nCalls++;
                fe = (SSR*)TupGetCallFeSym(t);
                if (!fe || !(fe->flags & 0x800))
                    callsSafe = 0;
                break;
            }
            case OPINTRINSIC:
                if (t->u.intrin.intrin == 0xde && (l = t->u.instr.dst) != 0 && l->u.h.kind == TK_SYM
                    && l->u.sym.u.sym->kind != SK_TMP) {
                    TUPLE* a;
                    TUPLE* d;
                    ITFTUPNODE* n;
                    TUPLE* def = t->u.instr.src->u.h.next->u.reg.sym->def;
                    s = l->u.sym.u.sym;
                    if (s->base->equivNext == 0)
                        s->fl5 |= 2;
                    else
                        SymSetAddrTaken(s);
                    a = TupMakeDataAddr(OPLOCAL, s);
                    d = TupMakeUnary(OPASSIGN, a->u.h.type, def->u.instr.src, a, TupInsertAfter, t);
                    n = (ITFTUPNODE*)getmem(7, 8);
                    n->next = ArtificialDefList;
                    n->tup = d;
                    ArtificialDefList = n;
                    TupAppendDst(t, d->u.instr.dst);
                }
                if ((unsigned)(t->u.intrin.intrin - 0x6ec) <= 1)
                    ItfManagedStoreObjectFieldOffset(t);
                break;
            }

            for (l = t->u.instr.dst; l; l = l->u.h.next)
                if (l->u.h.kind == TK_SYM) {
                    s = l->u.sym.u.sym;
                    if (ItfIsRestrictInl(s))
                        ItfAddRestrictUserVar(s);
                }

            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_DATAADDR) {
                    s = l->u.sym.u.sym;
                    if (t->u.h.opcode == OPADD && l == t->u.instr.src && l->u.h.next->u.h.kind == TK_ICONST
                        && ((1 << t->u.instr.dst->u.h.kind) & 6) && t->u.instr.dst->u.reg.sym->def
                        && (int)l->u.h.next->u.icon.value >= 0 && !(s->fl6 & 0x40)) {
                        TUPLE* use;
                        TUPLE* list;
                        TUPLE* ui = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &use);
                        if (use->u.leaf.lflags & 0x20) {
                            TUPLE* m = TupFindMemRef(ui, use, &list);
                            if (m->u.h.kind == TK_INDIR) {
                                SYM* q = SymMakeEquiv(s, m->u.h.type, TY_SIZE(m->u.h.type), (int)l->u.h.next->u.icon.value);
                                TUPLE* n = TupMakeSym(SymExtractOpcode[s->kind], m->u.h.type, q);
                                n->u.leaf.lflags ^= (m->u.leaf.lflags ^ n->u.leaf.lflags) & 0x40;
                                if (list == ui->u.instr.src)
                                    TupReplaceSrc(ui, m, n);
                                else
                                    TupReplaceDst(ui, m, n);
                                TupRemove(t);
                                break;
                            }
                        }
                    }
                    if (s->base->equivNext == 0)
                        s->fl5 |= 2;
                    else {
                        SYM* b;
                        for (b = s->base; b; b = b->equivNext)
                            b->fl5 |= 2;
                    }
                } else if (l->u.h.kind == TK_SYM && ItfIsRestrictInl(l->u.sym.u.sym)) {
                    ItfAddRestrictUserVar(l->u.sym.u.sym);
                } else if (l->u.h.kind == TK_SYM) {
                    SSR* ssr;
                    SYM* b;
                    s = l->u.sym.u.sym;
                    if (s->kind != SK_GLOBAL8 && s->kind != SK_GLOBAL)
                        continue;
                    b = s->base;
                    if (TY_CLASS(b->ty) == TYC_BLOCK || TY_CLASS(b->ty) == TYC_BLOCK7)
                        continue;
                    ssr = s->ssr;
                    if (!ssr)
                        continue;
                    if ((ssr->attr & 0x1f) != 3 && (ssr->attr & 0x1f) != 4 && (ssr->attr & 0x1f) != 0xc)
                        continue;
                    if (b->equivNext == 0 && !(s->fl5 & 6) && !(ssr->flags & 0x2000) && !IsUsedUnaliasedGlobal(ssr)) {
                        PASNODE* n = (PASNODE*)getmem(7, 8);
                        nUnaliased++;
                        n->sym = s;
                        n->next = UsedUnaliasedGlobalList;
                        UsedUnaliasedGlobalList = n;
                    }
                }
            }
        } else if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == OPBLKSTART && TUP_SCOPELIST(t))
            scopes++;
    }

    if (!NoCodeGenPass && ItfTooManyUnaliasedGlobals(nUnaliased, nCalls))
        UsedUnaliasedGlobals = 0;
    if ((f->entry->flags & 0x400) && (f->flags & FUNCF_ASM)
        && ((f->entry->flags & 0x1c) == 4 || (f->entry->flags & 0x1c) == 0x14))
        FlagNakedAsmParams(f);
    if (callsSafe)
        Entry->flags |= 0x800;
    if (nInstrs > 10000) {
        FuncTooBigForReachingDefs = 1;
        return 1;
    }
    return scopes;
}
INL

// 10b74320 regs: stack (f)
// Gives every local the innermost user scope that references it: wraps the function in one outer scope, walks
// the scopes (ItfRepairOneScope), and removes the outer scope again when no symbol ended up in it.
void __fastcall ItfRepairScopes(FUNC* f)
{
    SYMPOOL* pool;
    SYM* s;
    TUPLE* t;
    TUPLE* open;
    TUPLE* close;

    for (pool = BESymTab->poolHead; pool; pool = pool->next)
        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE)
                SYM_ITFSCOPE(s) = 0;
    ItfTlClosedBlocks = 0;
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t; t = t->u.h.next)
        if (t->u.h.kind == TK_ENTRY)
            break;
    open = TupSizeFreeList[0x28];
    if (open) {
        TupSizeFreeList[0x28] = open->u.h.next;
    } else if ((open = TupSizeFreeList[0x2c]) != 0) {
        TupSizeFreeList[0x2c] = open->u.h.next;
    } else {
        open = (TUPLE*)getmem(0, 0x28);
        goto open_made;
    }
    memset(open, 0, 0x28);
open_made:
    open->u.h.opcode = OPBLKSTART;
    open->u.ins.line = 0;
    open->u.h.kind = TK_PRAGMA;
    TupInsertAfterInl(t, open);
    close = TupSizeFreeList[0x28];
    if (close) {
        TupSizeFreeList[0x28] = close->u.h.next;
    } else if ((close = TupSizeFreeList[0x2c]) != 0) {
        TupSizeFreeList[0x2c] = close->u.h.next;
    } else {
        close = (TUPLE*)getmem(0, 0x28);
        goto close_made;
    }
    memset(close, 0, 0x28);
close_made:
    close->u.h.opcode = OPBLKEND;
    close->u.ins.line = 0;
    close->u.h.kind = TK_PRAGMA;
    TupInsertBeforeInl(((BLOCK*)f->fg->g.last)->end, close);
    ItfRepairOneScope(open, open);
    if (!TUP_SCOPELIST(open)) {
        open->u.ins.prev->u.h.next = open->u.h.next;
        open->u.h.next->u.ins.prev = open->u.ins.prev;
        TupFree(open);
        close->u.ins.prev->u.h.next = close->u.h.next;
        close->u.h.next->u.ins.prev = close->u.ins.prev;
        TupFree(close);
    }
}

// 10b744e0
// scope is an OPBLKSTART pragma, outer the function's outermost one. A symbol of scope's list that already
// belongs to another scope moves to that scope's list (or to outer's when that scope is closed); then the
// scope's tuples claim the locals they reference, nested scopes recursively. Returns the tuple after the
// matching OPBLKEND.
TUPLE* __fastcall ItfRepairOneScope(TUPLE* scope, TUPLE* outer)
{
    USERSCOPELIST** pp = &TUP_SCOPELIST(scope);
    TUPLE* t;
    TUPLE* l;

    while (*pp) {
        SSR* ssr = (*pp)->ssr;
        if (ssr->sym) {
            SYM* b = ssr->sym->base;
            TUPLE* sc = SYM_ITFSCOPE(b);
            if (!sc) {
                SYM_ITFSCOPE(b) = scope;
                pp = &(*pp)->next;
            } else {
                ITFTUPNODE* c;
                USERSCOPELIST* n;
                for (c = ItfClosedBlocks; c; c = c->next)
                    if (c->tup == sc) {
                        SYM_ITFSCOPE(b) = outer;
                        sc = outer;
                        break;
                    }
                n = (USERSCOPELIST*)getmem(0, 8);
                n->ssr = ssr;
                n->next = TUP_SCOPELIST(sc);
                TUP_SCOPELIST(sc) = n;
                *pp = (*pp)->next;
            }
        } else
            pp = &(*pp)->next;
    }

    t = scope->u.h.next;
    while (t) {
        if (t->u.h.opcode == OPBLKSTART)
            t = ItfRepairOneScope(t, outer);
        else if (t->u.h.opcode == OPBLKEND) {
            ITFTUPNODE* n;
            TUP_SCOPELIST(t) = TUP_SCOPELIST(scope);
            t = t->u.h.next;
            n = (ITFTUPNODE*)getmem(7, 8);
            n->next = ItfClosedBlocks;
            n->tup = scope;
            ItfClosedBlocks = n;
            break;
        } else {
            if (TUP_IS_INSTR(t)) {
                for (l = t->u.instr.dst; l; l = l->u.h.next)
                    if (l->u.h.kind == TK_SYM) {
                        SYM* s = l->u.sym.u.sym;
                        SYM* b = s->base;
                        if (b->ssr && s->kind == SK_AUTO && !SYM_ITFSCOPE(b))
                            SYM_ITFSCOPE(b) = scope;
                    }
                for (l = t->u.instr.src; l; l = l->u.h.next)
                    if (l->u.h.kind == TK_SYM || l->u.h.kind == TK_DATAADDR) {
                        SYM* s = l->u.sym.u.sym;
                        SYM* b = s->base;
                        if (b->ssr && s->kind == SK_AUTO && !SYM_ITFSCOPE(b))
                            SYM_ITFSCOPE(b) = scope;
                    }
            }
            t = t->u.h.next;
        }
    }
    return t;
}

// 10b74640 (the parameter is unused)
// Keep both restrict-list scans out of line, as the original does (a same-TU callee would otherwise inline).
__declspec(noinline) int __fastcall IsUsedUnaliasedGlobal(SSR* s);
__declspec(noinline) int __fastcall IsKnownRestrictUserVar(SSR* s);
// Before the points-at sets are built: makes the pseudo-symbols for global memory (UnknownGlobMemSym,
// KnownGlobMemSym, GlobMemSym, SetSymList), gives each base SYM its PAS index and symbol number, puts
// address-taken and global symbols into the global-memory sets, and gives each trackable user variable its
// definition set with a dummy definition. Returns the next free definition number.
unsigned __fastcall AllocateSymAliasInfoStructs(int unused)
{
    int tooBig = FuncTooBigForReachingDefs;
    unsigned sharedPas = 0;
    unsigned sharedNum = 0;
    unsigned defNo = 1;
    SYMPOOL* pool;
    SYM* s;

    UnknownGlobMemSym = (SYM*)getmem(0, 0x60);
    UnknownGlobMemSym->kind = SK_12;
    KnownGlobMemSym = (SYM*)getmem(0, 0x60);
    KnownGlobMemSym->kind = SK_12;
    GlobMemSym = (SYM*)getmem(0, 0x60);
    GlobMemSym->kind = SK_12;
    SetSymList = (SYM*)getmem(0, 0x60);
    SetSymList->kind = SK_12;
    PasAliasedSyms = SbvCreateInl(0);
    if (!DummyGlobal) {
        DummyGlobal = newnametab(Symtab0, 2, 4, 2, 4, 2, 0, 0);
        DummyGlobal->flags |= 0x2000;
        DummyGlobal->name = "DummyGlobal";
    }
    if (!DummySafeGlobal) {
        DummySafeGlobal = newnametab(Symtab0, 2, 4, 2, 4, 2, 0, 0);
        DummySafeGlobal->name = "DummySafeGlobal";
    }
    SymMakeUserVar(DummyGlobal);
    SymMakeUserVar(DummySafeGlobal);
    NextSymNum = 1;
    ItfSymNumMap = 0;
    AggregatePasIndices = 0;
    BvAggregatePasIndices = SbvCreateInl(0);
    maxAggregatePasPerFunc = 0;

    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            u8 kind = s->kind;
            if (kind == SK_FREE)
                continue;
            SYM_ITFNUM(s) = 0;
            if (!(s->fl5 & 2)) {
                if (kind != SK_AUTO && kind != SK_PARAM && (kind != SK_TMP || s->def)) {
                    // a global: member of the known or unknown global memory
                    SSR* ssr;
                    SYM_ITF(s) = 0;
                    if (s->base == s && (kind == SK_GLOBAL || kind == SK_GLOBAL8)) {
                        ssr = s->ssr;
                        if (!(s->fl5 & 4)) {
                            if (ssr && !(ssr->flags & 0x2000))
                                KnownGlobMemSym->pasList = AddToPas(KnownGlobMemSym->pasList, s, 0);
                            else {
                                UnknownGlobMemSym->pasList = AddToPas(UnknownGlobMemSym->pasList, s, 0);
                                SbvSetBitGInl(s->key, PasAliasedSyms);
                            }
                            GlobMemSym->pasList = AddToPas(GlobMemSym->pasList, s, 0);
                        }
                        if (s->ssr->name) {
                            SSR_PASINDEX(s->ssr) = NextPasIndex++;
                            ItfSetSymNum(s, NextSymNum++);
                            if (s->fl7 & 0x20)
                                SbvSetBit(SSR_PASINDEX(s->ssr), PasPtrIndirs);
                            else if ((s->ty & 0xf000) == 0x5000)
                                SbvSetBit(SSR_PASINDEX(s->ssr), PasFPIndirs);
                        } else {
                            if (!sharedPas) {
                                sharedPas = NextPasIndex++;
                                sharedNum = NextSymNum++;
                            }
                            SSR_PASINDEX(s->ssr) = sharedPas;
                            ItfSetSymNum(s, sharedNum);
                        }
                        if (!tooBig && (IsUsedUnaliasedGlobal(ssr) || IsKnownRestrictUserVar(ssr))) {
                            s->fl5 |= 8;
                            SYM_ITF(s) = (ITFSYM*)getmem(7, 0x14);
                            SYM_ITF(s)->defs = SbvCreate(8);
                            SbvSetBitGInl(defNo, SYM_ITF(s)->defs);
                            SYM_ITF(s)->dummyDef = defNo;
                            if (s->fl7 & 0x20)
                                SbvSetBit(defNo, BvPtrDefs);
                            defNo++;
                        }
                    }
                } else {
                    // a local: own PAS, and its definitions are tracked
                    if ((kind != SK_TMP || s->def) && s->base == s) {
                        unsigned num;
                        SSR_PASINDEX(s->ssr) = NextPasIndex++;
                        num = NextSymNum++;
                        ItfSetSymNumInl(s, num);
                        if (s->fl7 & 0x20)
                            SbvSetBitGInl(SSR_PASINDEX(s->ssr), PasPtrIndirs);
                        else if ((s->ty & 0xf000) == 0x5000)
                            SbvSetBitGInl(SSR_PASINDEX(s->ssr), PasFPIndirs);
                    }
                    if (tooBig)
                        SYM_ITF(s) = 0;
                    else {
                        s->fl5 |= 8;
                        SYM_ITF(s) = (ITFSYM*)getmem(7, 0x14);
                        SYM_ITF(s)->defs = SbvCreateInl(8);
                        SbvSetBitInl(defNo, SYM_ITF(s)->defs);
                        SYM_ITF(s)->dummyDef = defNo;
                        if (s->fl7 & 0x20)
                            SbvSetBitGInl(defNo, BvPtrDefs);
                        defNo++;
                    }
                }
            } else {
                // address taken: one PAS of its own (unnamed temporaries share one), member of global memory
                SYM_ITF(s) = 0;
                if (s->base == s && kind != SK_FUNC && kind != SK_LABEL) {
                    unsigned num;
                    SbvSetBitGInl(s->key, PasAliasedSyms);
                    if (s->ssr->name == 0 && s->kind != SK_AUTO && s->kind != SK_PARAM) {
                        if (!sharedPas) {
                            sharedPas = NextPasIndex++;
                            sharedNum = NextSymNum++;
                        }
                        SSR_PASINDEX(s->ssr) = sharedPas;
                        num = sharedNum;
                    } else {
                        SSR_PASINDEX(s->ssr) = NextPasIndex++;
                        num = NextSymNum++;
                    }
                    ItfSetSymNum(s, num);
                    GlobMemSym->pasList = AddToPasInl(GlobMemSym->pasList, s, 0);
                    if (s->kind == SK_PARAM)
                        SetSymList->pasList = AddToPasInl(SetSymList->pasList, s, 0);
                    else if (s->kind == SK_GLOBAL || s->kind == SK_GLOBAL8) {
                        if (s->ssr && !(s->ssr->flags & 0x2000))
                            KnownGlobMemSym->pasList = AddToPas(KnownGlobMemSym->pasList, s, 0);
                        else
                            UnknownGlobMemSym->pasList = AddToPas(UnknownGlobMemSym->pasList, s, 0);
                    }
                }
            }
        }
    }
    FirstDerefSymNum = NextSymNum;
    return defNo;
}

// 10b74d50 regs: t stack, n eax
// Numbers the definitions of tracked symbols in the list starting at t from n on: each such dst operand gets
// its number in the leaf (LEAF_DEFNO) and in its symbol's definition set. Returns the next number.
unsigned __fastcall EnumerateDefinitions(TUPLE* t, unsigned n)
{
    TUPLE* l;

    for (; t; t = t->u.h.next) {
        if (!TUP_IS_INSTR(t))
            continue;
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_SYM && (l->u.sym.u.sym->fl5 & 8)) {
                SBV* defs = SYM_ITF(l->u.sym.u.sym)->defs;
                LEAF_DEFNO(l) = n;
                SbvSetBitInl(n, defs);
                if (l->u.sym.u.sym->fl7 & 0x20)
                    SbvSetBitGInl(n, BvPtrDefs);
                n++;
            } else
                LEAF_DEFNO(l) = 0;
        }
    }
    return n;
}

// 10b74e40 regs: f stack, nDefs eax, nDummy stack
// Reaching definitions over the flow graph: gen/kill per block (a definition kills every definition of the
// symbols it covers; the dummy definitions 1 .. nDummy-1 are generated in the first block), then the in/out
// sets iterated in DFO order to a fixed point, keeping a copy of the first pass's sets. Returns the DefInfo
// table: per definition its symbol and instruction, and for the dummy definitions their symbol.
DEFINFO* __fastcall ComputeReachingDefs(FUNC* f, unsigned nDefs, unsigned nDummy)
{
    BLOCK* first = (BLOCK*)f->fg->g.first;
    DEFINFO* di = (DEFINFO*)getmem(7, nDefs * sizeof(DEFINFO));
    BLOCK* b;
    TUPLE* t;
    TUPLE* l;
    GREDGE* e;
    SBV* tmp;
    int changed;
    int i;
    SYMPOOL* pool;
    SYM* s;

    for (b = first; b; b = (BLOCK*)b->n.next) {
        BLK_RDGEN(b) = SbvCreateInl(8);
        BLK_RDKILL(b) = SbvCreateInl(8);
        if (b == first) {
            unsigned d;
            for (d = 1; d < nDummy; d++)
                SbvSetBitInl(d, BLK_RDGEN(b));
        }
        for (t = b->first;; t = t->u.h.next) {
            if (TUP_IS_INSTR(t))
                for (l = t->u.instr.dst; l; l = l->u.h.next) {
                    SYM* a;
                    if (!LEAF_DEFNO(l))
                        continue;
                    s = l->u.sym.u.sym;
                    for (a = s->base; a; a = a->equivNext)
                        if (s->offset <= a->offset && s->size + s->offset >= a->size + a->offset) {
                            SBV* d = SYM_ITF(a)->defs;
                            SbvMinus(d, BLK_RDGEN(b));
                            SbvOr(d, BLK_RDKILL(b));
                        }
                    SbvSetBitInl(LEAF_DEFNO(l), BLK_RDGEN(b));
                    di[LEAF_DEFNO(l)].def = t;
                    di[LEAF_DEFNO(l)].sym = s;
                }
            if (t == b->end)
                break;
        }
    }

    GrInitDFOWalk(&f->fg->g);
    i = 0;
    for (b = (BLOCK*)f->fg->g.dfo_first; b; b = (BLOCK*)b->n.u14.dfo_next)
        b->number = i++;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        BLK_RDIN(b) = SbvCreateInl(8);
        BLK_RDOUT(b) = SbvCreateFromInl(BLK_RDGEN(b));
    }
    tmp = SbvCreateInl(8);

    // first pass: only the forward edges
    for (b = (BLOCK*)f->fg->g.dfo_first; b; b = (BLOCK*)b->n.u14.dfo_next) {
        int num = b->number;
        SbvFreeListInl(tmp);
        for (e = b->n.preds; e; e = e->next_pred)
            if (((BLOCK*)e->src)->number < num)
                SbvOr(BLK_RDOUT((BLOCK*)e->src), tmp);
        if (!SbvCmpInl(BLK_RDIN(b), tmp)) {
            SBV* out;
            SBV* gen;
            SBV* kill;
            SbvCopy(tmp, BLK_RDIN(b));
            out = BLK_RDOUT(b);
            gen = BLK_RDGEN(b);
            kill = BLK_RDKILL(b);
            SbvCopy(tmp, out);
            SbvMinus(kill, out);
            SbvOr(gen, out);
        }
    }
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        BLK_RDIN0(b) = SbvCreateFromInl(BLK_RDIN(b));
        BLK_RDOUT0(b) = SbvCreateFromInl(BLK_RDOUT(b));
    }

    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.dfo_first; b; b = (BLOCK*)b->n.u14.dfo_next) {
            SbvFreeListInl(tmp);
            for (e = b->n.preds; e; e = e->next_pred)
                SbvOr(BLK_RDOUT((BLOCK*)e->src), tmp);
            if (!SbvCmpInl(BLK_RDIN(b), tmp)) {
                SBV* out;
                SBV* gen;
                SBV* kill;
                SbvCopy(tmp, BLK_RDIN(b));
                out = BLK_RDOUT(b);
                gen = BLK_RDGEN(b);
                kill = BLK_RDKILL(b);
                SbvCopy(tmp, out);
                SbvMinus(kill, out);
                SbvOr(gen, out);
                changed = 1;
            }
        }
    } while (changed == 1);
    SbvFreeInl(tmp);

    // the dummy definitions: one per tracked symbol, in pool order
    i = 1;
    for (pool = BESymTab->poolHead; pool; pool = pool->next)
        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE && (s->fl5 & 8))
                di[i++].sym = s;
    return di;
}

/* interf.obj part c: 0x10b754a0 .. 0x10b77c10 (one function). */

NOINL
// 10b754a0 regs: first in eax, nScopes in edx, f on the stack (ret 4)
//
// The per-tuple pass of ItfBuildInterference: walks every block from `first` with the reaching definitions at
// its entry (BLK_RDIN, from ComputeReachingDefs) and, tuple by tuple,
//   - keeps a stack of user scopes (OPBLKSTART/OPBLKEND pragmas): each scope with address-taken locals gets a
//     SK_12 "set" SYM listing them plus everything of the enclosing scope, and three PAS indexes (the scope's
//     own, +1 marked a pointer deref, +2 a function-pointer deref);
//   - gives every memory operand (TK_EA/TK_INDIR) its PAS index (IndirPas on its base register);
//   - adds SYMSET operands for what calls, intrinsics, __asm blocks and EH constructs may touch, and records
//     __asm/EH summaries (ASMINFO) on ItfAsmInfoList;
//   - records, per tracked definition, what it may point at (DefInfo[].list04) and updates the reaching set.
// Frees the blocks' reaching-def sets. Returns the next unused scope PAS index (NumDummyIndices).
unsigned ComputeReachesAndAliases(FUNC* f, BLOCK* first, unsigned nScopes)
{
    int depth;              // [esp+0x10] innermost open scope
    SCOPESTACK* stk;        // [esp+0x14]
    SBV* reach;             // [esp+0x18] defs reaching the current tuple
    BLOCK* b;               // [esp+0x1c]
    unsigned nextScopePas;  // [esp+0x28]
    TUPLE* t;               // [esp+0x0c]
    TUPLE* next;            // [esp+0x38]
    TUPLE* lastPushState;   // [esp+0x48] last asynchronous OPPUSHSTATE (not initialised in the original)
    TUPLE* leaf;
    TUPLE* src;
    ASMINFO* ai;
    DEFINFO* di;
    INTRINATTR* attr;
    unsigned intrin;
    unsigned side;
    unsigned pas;
    unsigned srcBarrier, dstBarrier;
    int unknown;
    int tracked;
    int r;
    SYM* userVars[2];

    depth = 0;
    stk = (SCOPESTACK*)getmem(7, nScopes * 8);
    stk[0].f4 = SetSymList;
    stk[0].pas = 6;
    SbvSetBitGInl(7, PasPtrIndirs);
    SbvSetBitGInl(8, PasFPIndirs);
    nextScopePas = 9;

    for (b = first; b; b = (BLOCK*)b->n.next) {
        reach = BLK_RDIN(b);
        t = b->first;
        for (;;) {
            next = t->u.h.next;
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = Function->baseLine + LineOffset;
            }

            if (t->u.h.iflags & 1) {
                /* ---- __asm block: every def may point anywhere; one ASMINFO for the block ------------------------ */
                if (t->u.h.opcode == OPASM) {
                    ItfHasGlobalBarrier = 1;
                    for (leaf = t->u.instr.dst; leaf; leaf = leaf->u.h.next) {
                        if (LEAF_DEFNO(leaf)) {
                            di = &DefInfo[LEAF_DEFNO(leaf)];
                            DI_PAS(di) = AddToPasInl(DI_PAS(di), UnknownGlobMemSym, 7);
                            DI_PAS(di) = AddToPasInl(DI_PAS(di), stk[depth].f4, 7);
                            ItfKillAndGenInl(leaf, reach);
                        }
                    }
                    ai = (ASMINFO*)getmem(7, 0x1c);
                    BuildTupleListPointsAtSets(t->u.tl.list, 0, 0, 1, 1, ai);
                    TupAppendDstSymSet(t, NextPasIndex);
                    ai->f0c = NextPasIndex++;
                    TupAppendSrcSymSet(t, NextPasIndex);
                    ai->pasIndex = NextPasIndex++;
                    ai->next = ItfAsmInfoList;
                    ai->scopeSym = stk[depth].f4;
                    ItfAsmInfoList = ai;
                    t = next;
                    continue;
                }

                /* ---- return under whole-program optimisation: collect the defs that may be returned ------------- */
                if (t->u.h.opcode == OPRET && BottomOpt) {
                    TUPLE* rv = t->u.instr.src;
                    if (rv->u.h.kind == TK_SYM) {
                        if (rv->u.sym.u.sym->fl5 & 8) {
                            SBV* d = SymReachingDefs(rv->u.sym.u.sym, reach);
                            SbvOr(d, BvReturnDefs);
                            if (d)
                                SbvFreeHInl(d);
                        }
                    } else if (((1 << rv->u.h.kind) & TK_SYMREF_MASK) && rv->u.sym.u.sym->def) {
                        int n = 0;
                        GetUserVarsAux(rv->u.sym.u.sym, reach, userVars, &BvReturnDefs, &n);
                    }
                }

                /* ---- memory operands: PAS index of each EA/INDIR; volatile ones touch GlobMemSym --------------- */
                for (side = 0; side < 2; ) {
                    if (side == 0)
                        leaf = t->u.instr.dst;
                    else
                        leaf = t->u.instr.src;
                    side++;
                    WhichSide = side;
                    for (; leaf; leaf = leaf->u.h.next) {
                        if ((1 << leaf->u.h.kind) & TK_MEMREF_MASK) {
                            if (!leaf->u.mem.base) {
                                leaf->u.mem.pas = stk[depth].pas;
                            } else {
                                if (leaf->u.mem.pas == 1)
                                    pas = stk[depth].pas + 1;
                                else {
                                    pas = stk[depth].pas;
                                    if (leaf->u.mem.pas == 2)
                                        pas += 2;
                                }
                                leaf->u.mem.pas = IndirPas(leaf, reach, pas, b);
                            }
                            // dereference of a constant address
                            if ((leaf->u.leaf.lflags & 0x80) && !FuncTooBigForReachingDefs) {
                                pas = leaf->u.mem.pas;
                                if (pas < FirstArrayPasIndex) {
                                    if (!ConstDerefIndex)
                                        ConstDerefIndex = NextPasIndex++;
                                    leaf->u.mem.pas = ConstDerefIndex;
                                } else if (pas >= FirstValueNumber) {
                                    ITFCONSTDEREF* m;
                                    for (m = ConstDerefList; m; m = m->next) {
                                        if (m->pas == pas) {
                                            leaf->u.mem.pas = m->newPas;
                                            goto memDone;
                                        }
                                    }
                                    m = (ITFCONSTDEREF*)getmem(7, 0xc);
                                    m->pas = leaf->u.mem.pas;
                                    m->newPas = NextPasIndex;
                                    m->next = ConstDerefList;
                                    leaf->u.mem.pas = NextPasIndex++;
                                    ConstDerefList = m;
                                }
                            }
                        }
                    memDone:
                        if ((((1 << leaf->u.h.kind) & TK_MEMREF_MASK) || leaf->u.h.kind == TK_SYM)
                            && (leaf->u.leaf.lflags & 0x40)) {
                            if (side == 1)
                                TupAppendSrcSymSet(t, GlobMemSymIndex)->u.leaf.lflags |= 0x40;
                            TupAppendDstSymSet(t, GlobMemSymIndex)->u.leaf.lflags |= 0x40;
                        }
                    }
                }
                WhichSide = 3;

                /* ---- calls --------------------------------------------------------------------------------------- */
                if (t->u.h.kind == TK_CALL) {
                    ItfBuildCallInterf(t, reach, stk[depth].pas, stk[depth].f4, b);
                    if (!WpaTupIsRestrictCall(t))
                        SetWorstPasForTrackingDef(t, stk[depth].f4);
                    goto defsReach;
                }

                /* ---- intrinsics: memory operands and side effects by Intrin_attrs flags ----------------------- */
                if (t->u.h.kind == TK_INTRINSIC) {
                    intrin = t->u.intrin.intrin;
                    SetWorstPasForTrackingDef(t, stk[depth].f4);
                    attr = &Intrin_attrs[intrin];
                    if (attr->flags & 0x10000)      // dsts get the value of src 0
                        for (leaf = t->u.instr.dst; leaf; leaf = leaf->u.h.next)
                            ItfSimulateAssignEffect(leaf, t->u.instr.src, stk, depth, reach);
                    if (attr->flags & 0x20000)      // ... of src 1
                        for (leaf = t->u.instr.dst; leaf; leaf = leaf->u.h.next)
                            ItfSimulateAssignEffect(leaf, t->u.instr.src->u.h.next, stk, depth, reach);
                    // 0x100/0x200/0x400: src 0/1/2 is an address read through; 0x800/0x4000/0x8000: ... written through.
                    // With 0x1000 (reads) / 0x2000 (writes) the address escapes instead and the scope's PAS is used.
                    srcBarrier = attr->flags & 0x1000;
                    if (attr->flags & 0x100) {
                        if (!srcBarrier)
                            TupAppendSrc(t, TupMakeSymSetInl(ItfDefPasInl(t->u.instr.src, stk[depth].pas, reach, b)));
                        else
                            ProcessOprGoingGlobal(t->u.instr.src, reach);
                    }
                    if (attr->flags & 0x200) {
                        if (!srcBarrier)
                            TupAppendSrc(t, TupMakeSymSetInl(ItfDefPasInl(t->u.instr.src->u.h.next, stk[depth].pas,
                                                                       reach, b)));
                        else
                            ProcessOprGoingGlobal(t->u.instr.src->u.h.next, reach);
                    }
                    if (attr->flags & 0x400) {
                        if (!srcBarrier)
                            TupAppendSrc(t, TupMakeSymSetInl(ItfDefPasInl(t->u.instr.src->u.h.next->u.h.next,
                                                                       stk[depth].pas, reach, b)));
                        else
                            ProcessOprGoingGlobal(t->u.instr.src->u.h.next->u.h.next, reach);
                    }
                    dstBarrier = attr->flags & 0x2000;
                    if (attr->flags & 0x800) {
                        if (!dstBarrier)
                            TupAppendDst(t, TupMakeSymSetInl(ItfDefPasInl(t->u.instr.src, stk[depth].pas, reach, b)));
                        else
                            ProcessOprGoingGlobal(t->u.instr.src, reach);
                    }
                    if (attr->flags & 0x4000) {
                        if (!dstBarrier)
                            TupAppendDst(t, TupMakeSymSetInl(ItfDefPasInl(t->u.instr.src->u.h.next, stk[depth].pas,
                                                                       reach, b)));
                        else
                            ProcessOprGoingGlobal(t->u.instr.src->u.h.next, reach);
                    }
                    if (attr->flags & 0x8000) {
                        if (!dstBarrier)
                            TupAppendDst(t, TupMakeSymSetInl(ItfDefPasInl(t->u.instr.src->u.h.next->u.h.next,
                                                                       stk[depth].pas, reach, b)));
                        else
                            ProcessOprGoingGlobal(t->u.instr.src->u.h.next->u.h.next, reach);
                    }
                    if (srcBarrier)
                        TupAppendSrc(t, TupMakeSymSetInl(stk[depth].pas));
                    if (dstBarrier)
                        TupAppendDst(t, TupMakeSymSetInl(stk[depth].pas));
                    if (attr->flags & 0x200000) {
                        ItfHasGlobalBarrier = 1;
                        ItfAddRestrictUserVarDerefSideEffectBarrier(t, reach, stk[depth].pas, b);
                    }

                    // intrinsics that touch known global memory, or need EH / call handling
                    switch (intrin) {
                    case 0xdb:          // setjmp: writes known globals
                        if (KnownGlobMemSym->pasList)
                            TupAppendDst(t, TupMakeSymSetInl(KnownGlobMemSymIndex));
                        break;
                    case 0x17f:
                        TupPrependDst(t, TupMakeSymSet(1));
                        TupPrependSrc(t, TupMakeSymSet(1));
                        break;
                    case 0x324:
                        if (KnownGlobMemSym->pasList)
                            TupAppendDst(t, TupMakeSymSetInl(KnownGlobMemSymIndex));
                        break;
                    case 0x15f: case 0x162: case 0x20e: case 0x218: case 0x5d0:   // read known globals
                        if (KnownGlobMemSym->pasList)
                            TupAppendSrc(t, TupMakeSymSetCInl(KnownGlobMemSymIndex));
                        break;
                    case 0x5f9:
                        if (KnownGlobMemSym->pasList)
                            TupAppendDst(t, TupMakeSymSet(KnownGlobMemSymIndex));
                        break;
                    case 0x5fd:         // behaves as a call
                        ItfBuildCallInterf(t, reach, stk[depth].pas, stk[depth].f4, b);
                        break;
                    case 0x15e: case 0x164: case 0x165: case 0x16a: case 0x16b: case 0x16c: case 0x16d: case 0x16e:
                    case 0x16f: case 0x170: case 0x172: case 0x173: case 0x219: case 0x325: case 0x688:
                        if (KnownGlobMemSym->pasList) {     // read and write known globals
                            TUPLE* s = TupMakeSymSetInl(KnownGlobMemSymIndex);
                            TupAppendDst(t, s);
                            TupAppendSrc(t, s);
                        }
                        break;
                    case 0x6d9: {       // leaves the try levels above the new state: summarise their __finally bodies
                        TUPLE* p;
                        ITFTRYREC* rec;
                        int state;
                        for (p = t->u.ins.prev; p && p->u.h.opcode != OPTRY; p = p->u.ins.prev)
                            ;
                        rec = (ITFTRYREC*)p->u.eh.aux;
                        state = (int)t->u.instr.src->u.sym.u.sym->def->u.instr.src->u.icon.value;
                        if (rec) {
                            while (state < rec->state) {
                                if (rec->kind == 2) {
                                    ai = (ASMINFO*)getmem(7, 0x1c);
                                    BuildTupleListPointsAtSets(rec->begin->tuple, rec->end->tuple, 0, 1, 1, ai);
                                    TupAppendSrcSymSet(t, NextPasIndex);
                                    ai->pasIndex = NextPasIndex++;
                                    TupAppendDst(t, TupMakeSymSetInl(NextPasIndex));
                                    ai->f0c = NextPasIndex++;
                                    ai->scopeSym = stk[depth].f4;
                                    ai->next = ItfAsmInfoList;
                                    ItfAsmInfoList = ai;
                                    TupAppendDstSymSet(t, stk[depth].pas);
                                    TupAppendSrcSymSet(t, stk[depth].pas);
                                }
                                if (rec->parentState == SehDefaultTryLevel)
                                    break;
                                rec = ItfFindTryRecInl(rec->parentState);
                            }
                        }
                        break;
                    }
                    case 0x6fa: case 0x6fb:
                        TupAppendSrc(t, TupMakeSymSetCInl(GlobMemSymIndex));
                        TupAppendDst(t, TupMakeSymSetCInl(GlobMemSymIndex));
                        break;
                    case 0x6f9:         // pointer operands: what they point at is read and written
                        for (leaf = t->u.instr.src; leaf; leaf = leaf->u.h.next) {
                            if (((1 << leaf->u.h.kind) & TK_SYMREF_MASK) && leaf->u.sym.u.sym->def
                                && (leaf->u.sym.u.sym->fl7 & 0x20)) {
                                pas = ItfDefPasInl(leaf, stk[depth].pas, reach, b);
                                TupAppendDstSymSet(t, pas);
                                TupAppendSrcSymSet(t, pas);
                            }
                        }
                        break;
                    }
                    goto defsReach;
                }

                /* ---- EH instructions ----------------------------------------------------------------------------- */
                if (t->u.h.kind == TK_EHINSTR) {
                    ai = 0;
                    switch (t->u.h.opcode) {
                    case OPPOPSTATE: {
                        // replace the run of OPPOPSTATEs by one OPSIDEEFFECT before them that carries their EH PAS
                        TUPLE* se = TupAlloc(TK_EHINSTR);
                        TUPLE* cur;
                        se->u.h.iflags |= 1;
                        se->u.h.opcode = OPSIDEEFFECT;
                        se->u.h.type = 0x1004;
                        se->u.ins.line = (u16)LineOffset;
                        se->u.ins.prev = t->u.ins.prev;
                        t->u.ins.prev = se;
                        se->u.h.next = t;
                        se->u.ins.prev->u.h.next = se;
                        cur = t;
                        t = se;
                        while (cur->u.h.opcode == OPPOPSTATE) {
                            if (cur->u.instr.dst)
                                goto popWithDst;
                            next = cur->u.h.next;
                            SetAsynchronousEhPas(se, reach, EH_AUX(cur)->eh, stk[depth]);
                            cur->u.ins.prev->u.h.next = cur->u.h.next;
                            cur->u.h.next->u.ins.prev = cur->u.ins.prev;
                            TupFree(cur);
                            cur = next;
                        }
                        if (!cur->u.instr.dst)
                            goto defsReach;
                    popWithDst:
                        if (GEH_rec)    // GEH_rec is passed as a SYM (its +8 is the base)
                            TupAppendDst(cur, TupMakeSymSet(IndirPasAux((SYM*)GEH_rec, reach, stk[depth].pas, b, 0)));
                        t = cur;
                    }
                        /* fall through */
                    case OPNEWSTATE:
                        if (f->flags & FUNCF_EHS)
                            goto trackDefs;
                        SetAsynchronousEhPas(t, reach, EH_AUX(t)->eh, stk[depth]);
                        goto defsReach;
                    case OPPUSHSTATE: {
                        EH_INFO* eh = EH_AUX(t)->eh;
                        if (eh->func && ((f->flags & FUNCF_EHS) || (EHI_FLAGS10(eh) & 0x1000)))
                            ItfProcessFunclet(t, reach, stk, depth);
                        if (!(f->flags & FUNCF_EHS) && (EH_AUX(t)->state08 & 7) == 4) {
                            SetAsynchronousEhPas(t, reach, EH_AUX(t)->eh, stk[depth]);
                            lastPushState = t;
                        }
                        goto defsReach;
                    }
                    case OPCATCH: {
                        SSR* cv = EH_AUX(t)->catchInfo->var;
                        if (f->flags & FUNCF_EHS) {
                            if (cv)
                                TupAppendDst(t, TupMakeSymSet(SSR_PASINDEX(cv)));
                        } else {
                            TUPLE* tryTup;
                            ai = (ASMINFO*)getmem(7, 0x1c);
                            tryTup = EH_AUX(t)->tryRec->tryTup;
                            BuildTupleListPointsAtSets(tryTup, EH_AUX(tryTup)->tryRec->handlers->label->tuple, 0, 1, 0,
                                                       ai);
                            if (cv)
                                ai->defs = AddToPas(ai->defs, cv->sym->base, 0);
                            TupAppendDst(t, TupMakeSymSet(NextPasIndex));
                            ai->f0c = NextPasIndex++;
                            ai->scopeSym = stk[depth].f4;
                            ai->next = ItfAsmInfoList;
                            ItfAsmInfoList = ai;
                        }
                        if ((Wvm_flag || FWvmManagedNative) && !EH_AUX(t)->catchInfo->f0c) {
                            int slot = EH_AUX(t)->wvmSlot;
                            if (slot > 0)
                                TupAppendDst(t, TupMakeSymSet(SSR_PASINDEX(SymExCode[slot - 1]->ssr)));
                            else if (slot < 0)
                                TupAppendDst(t, TupMakeSymSet(SSR_PASINDEX(SymRethrow[-slot - 1]->ssr)));
                        }
                        break;
                    }
                    case OPFINALLY: case OPEXCEPT: case OPFILTERSTART: case OPEHFINALLY: {
                        TUPLE* body;
                        if (t->u.h.opcode == OPFINALLY && EH_AUX(t)->var44) {
                            SYM* s = SymMakeUserVar(EH_AUX(t)->var44);
                            ai = (ASMINFO*)getmem(7, 0x1c);
                            ai->defs = AddToPas(ai->defs, s, 0);
                            TupAppendDst(t, TupMakeSymSet(NextPasIndex));
                            ai->f0c = NextPasIndex++;
                            ai->scopeSym = stk[depth].f4;
                            ai->next = ItfAsmInfoList;
                            ItfAsmInfoList = ai;
                        }
                        ai = (ASMINFO*)getmem(7, 0x1c);
                        if ((f->flags & FUNCF_B27) || ((f->flags & FUNCF_EH20) && Wvm_flag))
                            body = EH_AUX(t)->tryRec->tryTup;
                        else
                            body = EH_AUX(t)->body;
                        BuildTupleListPointsAtSets(body, t, 0, 1, 0, ai);
                        TupAppendDst(t, TupMakeSymSetCInl(NextPasIndex));
                        ai->f0c = NextPasIndex++;
                        ai->scopeSym = stk[depth].f4;
                        ai->next = ItfAsmInfoList;
                        ItfAsmInfoList = ai;
                        break;
                    }
                    case OPFINALLYEND: case OPEHFINALLYEND: {
                        TUPLE* h;
                        ai = (ASMINFO*)getmem(7, 0x1c);
                        if (!(f->flags & FUNCF_B27) && (!(f->flags & FUNCF_EH20) || !Wvm_flag)) {
                            for (h = EH_AUX(t)->endLabel->tuple->u.h.next; h; h = h->u.h.next)
                                if (h->u.h.iflags & 1)
                                    break;
                        } else
                            h = EH_AUX(t)->tryRec->x40->label->tuple->u.h.next;
                        BuildTupleListPointsAtSets(h, t, 0, 1, 1, ai);
                        TupAppendDst(h, TupMakeSymSet(NextPasIndex));
                        SbvSetBitGInl(NextPasIndex, BvExceptDst);
                        ai->pasIndex = NextPasIndex;
                        ai->scopeSym = stk[depth].f4;
                        NextPasIndex++;
                        ai->next = ItfAsmInfoList;
                        if (t->u.h.opcode == OPFINALLYEND && (EH_AUX(t)->flags40 & 2)) {
                            TupAppendSrc(t, TupMakeSymSet(NextPasIndex));
                            ai->f0c = NextPasIndex++;
                            ai->scopeSym = stk[depth].f4;
                            ai->next = ItfAsmInfoList;
                        }
                        ItfAsmInfoList = ai;
                        TupAppendSrcSymSet(t, stk[depth].pas);
                        break;
                    }
                    case OPEHTRY: {
                        ITFEHHANDLER* h;
                        ai = (ASMINFO*)getmem(7, 0x1c);
                        for (h = EH_AUX(t)->tryRec->handlers; h; h = h->next)
                            if (h->var)
                                ai->defs = AddToPasInl(ai->defs, h->var->sym->base, 0);
                        if (ai->defs) {
                            TupAppendDst(t, TupMakeSymSet(NextPasIndex));
                            ai->f0c = NextPasIndex++;
                            ai->scopeSym = stk[depth].f4;
                            ai->next = ItfAsmInfoList;
                            ItfAsmInfoList = ai;
                        }
                        break;
                    }
                    default:
                        goto trackDefs;
                    }
                    if (ai && ai->f0c)
                        SbvSetBitGInl(ai->f0c, BvExceptDst);
                    goto defsReach;
                }

                if (t->u.h.opcode == OPRET && !(f->flags & FUNCF_EHS) && EH_ReturnUDT) {
                    SetAsynchronousEhPas(t, reach, EH_AUX(lastPushState)->eh, stk[depth]);
                    goto defsReach;
                }

                /* ---- other instructions: what each tracked definition may point at --------------------------- */
            trackDefs:
                for (leaf = t->u.instr.dst; leaf; leaf = leaf->u.h.next) {
                    if (!((1 << leaf->u.h.kind) & TK_SYMREF_MASK) || !leaf->u.sym.u.sym->def) {
                        // an untracked def, or a def of a global some function uses unaliased: the sources escape
                        if (!LEAF_DEFNO(leaf))
                            goto srcsGoGlobal;
                        if (leaf->u.h.kind == TK_SYM && leaf->u.sym.u.sym->ssr) {
                            PASNODE* g;
                            for (g = UsedUnaliasedGlobalList; g; g = g->next)
                                if (leaf->u.sym.u.sym->ssr == g->sym->ssr)
                                    goto srcsGoGlobal;
                        }
                        goto srcsDone;
                    srcsGoGlobal:
                        for (src = t->u.instr.src; src; src = src->u.h.next)
                            ProcessOprGoingGlobal(src, reach);
                    }
                srcsDone:
                    if (!LEAF_DEFNO(leaf))
                        continue;
                    di = &DefInfo[LEAF_DEFNO(leaf)];
                    unknown = 0;
                    if (t->u.h.opcode == OPASSIGN && leaf->u.h.kind == TK_SYM && ItfIsRestrictInl(leaf->u.sym.u.sym)) {
                        // a restrict pointer points at its own deref SYM
                        DI_PAS(di) = AddToPasInl(DI_PAS(di), SYM_ITF(leaf->u.sym.u.sym)->derefs->base, 7);
                    } else if (t->u.h.opcode == OPASSIGN && t->u.instr.src->u.h.kind == TK_ICONST
                               && t->u.instr.src->u.icon.value) {
                        unknown = 1;    // a non-null constant address
                    } else {
                        for (src = t->u.instr.src; src; src = src->u.h.next) {
                            tracked = 1;
                            r = ProcessOprBeingTrackedAux(src, reach, di, 1, &tracked);
                            if (tracked && DI_PAS(di) && DI_PAS(di)->sym->kind != SK_12) {
                                if (di->srcDefs)
                                    SbvFreeListInl(di->srcDefs);
                            } else if (r)
                                unknown = 1;
                        }
                    }
                    if (leaf->u.sym.u.sym->fl6 & 0x10)
                        for (src = t->u.instr.src; src; src = src->u.h.next)
                            ProcessOprGoingGlobal(src, reach);
                    if (unknown) {
                        DI_PAS(di) = AddToPasInl(DI_PAS(di), UnknownGlobMemSym, 7);
                        DI_PAS(di) = AddToPasInl(DI_PAS(di), stk[depth].f4, 7);
                    }
                }

                /* ---- the tuple's definitions now reach ------------------------------------------------------- */
            defsReach:
                for (leaf = t->u.instr.dst; leaf; leaf = leaf->u.h.next)
                    if (LEAF_DEFNO(leaf))
                        ItfKillAndGenInl(leaf, reach);
                if ((t->u.h.kind == TK_CALL && ItfCanMergeCallPasIndices)
                    || (t->u.h.kind == TK_INTRINSIC && (Intrin_attrs[t->u.intrin.intrin].flags & 0x200000)))
                    ItfMergeLeafPasIndices(t);
            } else {
                /* ---- not an instruction: user scope pragmas ---------------------------------------------------- */
                if (t->u.h.kind == TK_PRAGMA) {
                    USERSCOPELIST* v;
                    PASNODE* vars;
                    PASNODE* p;
                    PASNODE* n;
                    SYM* set;
                    if (t->u.h.opcode == OPBLKSTART) {
                        // the scope's address-taken locals
                        vars = 0;
                        for (v = TUP_SCOPELIST(t); v; v = v->next) {
                            if (v->ssr->sym && (v->ssr->sym->fl5 & 2)) {
                                n = (PASNODE*)getmem(0, 8);
                                n->next = vars;
                                n->sym = v->ssr->sym;
                                vars = n;
                            }
                        }
                        if (vars) {
                            set = (SYM*)getmem(0, 0x60);
                            set->kind = SK_12;
                            set->pasList = vars;
                            set->hshIndirNext = SetSymList;
                            SetSymList = set;
                            for (p = stk[depth].f4->pasList; p; p = p->next) {
                                n = (PASNODE*)getmem(0, 8);
                                n->sym = p->sym;
                                n->next = set->pasList;
                                set->pasList = n;
                            }
                            depth++;
                            stk[depth].f4 = set;
                            stk[depth].pas = nextScopePas;
                            SbvSetBitInl(nextScopePas + 1, PasPtrIndirs);
                            SbvSetBitInl(nextScopePas + 2, PasFPIndirs);
                            nextScopePas += 3;
                        }
                    } else if (t->u.h.opcode == OPBLKEND) {
                        for (v = TUP_SCOPELIST(t); v; v = v->next) {
                            if (v->ssr->sym && (v->ssr->sym->fl5 & 2)) {
                                depth--;
                                break;
                            }
                        }
                    }
                }
            }
            if (t == b->end)
                break;
            t = next;
        }

        /* ---- the block's reaching-def sets are no longer needed ------------------------------------------- */
        if (reach)
            SbvFreeInl(reach);
        BLK_RDIN(b) = 0;
        if (BLK_RDGEN(b))
            SbvFreeInl(BLK_RDGEN(b));
        BLK_RDGEN(b) = 0;
        if (BLK_RDKILL(b))
            SbvFreeInl(BLK_RDKILL(b));
        BLK_RDKILL(b) = 0;
        if (BLK_RDOUT(b))
            SbvFreeInl(BLK_RDOUT(b));
        BLK_RDOUT(b) = 0;
    }

    /* ---- calls that may unwind out of scope read the EH state ------------------------------------------- */
    if ((Function->flags & (FUNCF_CXXEH | FUNCF_EH20)) && EhOutOfScopeCalls && GEH_rec) {
        ai = (ASMINFO*)getmem(7, 0x1c);
        ai->pas = AddToPasInl(ai->pas, ((SYM*)GEH_rec)->base, 0);
        ai->pasIndex = NextPasIndex;
        ai->scopeSym = SetSymList;
        ai->next = ItfAsmInfoList;
        ItfAsmInfoList = ai;
        do {
            TupAppendSrcSymSet(EhOutOfScopeCalls->call, NextPasIndex);
            EhOutOfScopeCalls = EhOutOfScopeCalls->next;
        } while (EhOutOfScopeCalls);
        NextPasIndex++;
    }
    if (f->flags2 & FUNCF2_CTOR)
        ItfProcessInitializerList();
    return nextScopePas;
}
INL

/* interf.obj part d: 0x10b77c10 .. 0x10b7b220 (ItfRemoveScopes .. ComputeAliasedSymPointsAtSets) */

NOINL
// 10b77c10 regs: f on the stack (8-byte-aligned frame)
// Removes the OPBLKSTART/OPBLKEND scope pragmas. At a block start, each address-taken local of more than 16
// bytes whose PAS is referenced gets an OPSIDEEFFECT that defines it, so its old value dies with the scope.
void __fastcall ItfRemoveScopes(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    TUPLE* next;

    for (; t != end; t = next) {
        next = t->u.h.next;
        if (t->u.h.kind != TK_PRAGMA)
            continue;
        if (t->u.ins.line) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (t->u.h.opcode == OPBLKSTART) {
            if (t->u.ins.prev->u.h.opcode != OPENTRY && !Wvm_flag) {
                GOPTLIST* l;
                for (l = (GOPTLIST*)t->u.ins.x20.operand; l; l = l->next) {
                    SSR* ssr = (SSR*)l->data;
                    SYM* s = ssr->sym;
                    SYM* b;
                    if (s && (b = s->base, b->base->ssr) && b->kind == SK_AUTO && (b->fl5 & 2) && b->size > 16
                        && SbvTestBit(PasReferencedBySym, SSR_PASINDEX(ssr))) {
                        TY ty = s->ty;
                        TUPLE* se = TupAlloc(TK_EHINSTR);
                        TUPLE* prev;
                        TUPLE* nx;
                        TUPLE* leaf;
                        unsigned op;
                        se->u.h.iflags |= 1;
                        *(u8*)&se->u.eh.aux |= 1;
                        se->u.ins.line = (u16)LineOffset;
                        se->u.h.opcode = OPSIDEEFFECT;
                        se->u.h.type = ty;
                        prev = TupFindPrevInstr(t);
                        nx = TupFindNextInstr(t);
                        if (nx && nx->u.h.kind == TK_BRANCH && prev && prev->u.h.opcode == OPCMP) {
                            // keep the compare next to its branch: insert before the first instruction after it
                            for (nx = nx->u.h.next; nx; nx = nx->u.h.next)
                                if (nx->u.h.iflags & 1) {
                                    se->u.ins.prev = nx->u.ins.prev;
                                    nx->u.ins.prev = se;
                                    se->u.h.next = nx;
                                    se->u.ins.prev->u.h.next = se;
                                    break;
                                }
                        } else {
                            se->u.h.next = t->u.h.next;
                            t->u.h.next = se;
                            se->u.ins.prev = t;
                            se->u.h.next->u.ins.prev = se;
                        }
                        ty = s->ty;
                        op = SymExtractOpcode[s->kind];
                        leaf = TupAlloc(TK_SYM);
                        leaf->u.h.type = ty;
                        leaf->u.h.opcode = op;
                        leaf->u.sym.u.sym = s;
                        TupAppendDst(se, leaf);
                        f->flags |= 0x4000000;
                    }
                }
            }
            t->u.ins.prev->u.h.next = t->u.h.next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        } else if (t->u.h.opcode == OPBLKEND) {
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
    }
    LineOffset = 0;
}
INL

NOINL
// 10b77e60 regs: all on the stack
// The points-at summary of the funclet an EH instruction calls (and of its nested funclets), made once; the
// instructions recorded with the funclet get its PAS index as a SYMSET source.
void __fastcall ItfProcessFunclet(TUPLE* t, SBV* bv, SCOPESTACK* ss, unsigned i)
{
    ITFFUNCLET* f;
    ITFFUNCLET* c;
    ASMINFO* a;
    GOPTLIST* l;
    unsigned pas;

    if (!EH_FUNCLET(t)->pas) {
        a = (ASMINFO*)getmem(7, 0x1c);
        BuildTupleListPointsAtSets(((BLOCK*)EH_FUNCLET(t)->func->fg->g.first)->first, 0, bv, 0, 1, a);
        for (c = EH_FUNCLET(t)->next; c; c = c->next) {
            if (!c->pas && c->kind == 4) {
                ASMINFO* b = (ASMINFO*)getmem(7, 0x1c);
                BuildTupleListPointsAtSets(((BLOCK*)c->func->fg->g.first)->first, 0, bv, 0, 1, b);
                if (GEH_rec)
                    b->pas = AddToPas(b->pas, GEH_rec->stateSym, 0);
                c->pas = b->pas;
                c->pasIndex = NextPasIndex;
                b->pasIndex = NextPasIndex++;
                b->scopeSym = (SYM*)ss[i].f4;
                b->next = ItfAsmInfoList;
                ItfAsmInfoList = b;
            }
            if (c->pas) {
                a->pas = AddPasToPas(a->pas, c->pas, 0);
                break;
            }
        }
        if (GEH_rec)
            a->pas = AddToPasInl(a->pas, GEH_rec->stateSym, 0);
        EH_FUNCLET(t)->pas = a->pas;
        EH_FUNCLET(t)->pasIndex = NextPasIndex;
        a->pasIndex = NextPasIndex++;
        a->scopeSym = (SYM*)ss[i].f4;
        a->next = ItfAsmInfoList;
        ItfAsmInfoList = a;
    }
    f = EH_FUNCLET(t);
    pas = f->pasIndex;
    for (l = f->calls; l; l = l->next)
        TupAppendSrcSymSet((TUPLE*)l->data, pas);
}
INL

NOINL
// 10b78030
// Call interference for misc.obj's list of initializer instructions.
void __fastcall ItfProcessInitializerList(void)
{
    SBV* bv = SbvCreateInl(7);
    TUPLE* t;
    for (t = MscInitializerList; t; t = t->u.h.next)
        ItfBuildCallInterf(t, bv, 6, 0, 0);
}
INL

// 10b78090
// The def number to use for a pointer's dereferences: its second reaching def when it is a restrict pointer
// with two or more, else its dummy def.
unsigned __fastcall ItfGetDummyDefNo(SYM* s)
{
    ITFSYM* x = SYM_ITF(s);
    unsigned dummy = x->dummyDef;
    if (ItfIsRestrictInl(s)) {
        unsigned n;
        SbvNext(x->defs);
        n = SbvNext(0);
        if (n != -1)
            return n;
    }
    return dummy;
}

NOINL
// 10b780f0 regs: t eax, s on the stack
// Every tracked def among t's destinations may point at unknown global memory and at s.
void __fastcall SetWorstPasForTrackingDef(TUPLE* t, SYM* s)
{
    TUPLE* l;
    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        if (LEAF_DEFNO(l)) {
            DEFINFO* d = &DefInfo[LEAF_DEFNO(l)];
            DI_PAS(d) = AddToPasInl(DI_PAS(d), UnknownGlobMemSym, 7);
            DI_PAS(d) = AddToPasInl(DI_PAS(d), s, 7);
        }
    }
}
INL

NOINL
// 10b781d0 regs: dst eax, the rest on the stack
// The aliasing effect of dst = src: a tracked def collects what src points at; an untracked one lets src's
// pointers go global.
void __fastcall ItfSimulateAssignEffect(TUPLE* dst, TUPLE* src, SCOPESTACK* ss, unsigned i, SBV* bv)
{
    if (LEAF_DEFNO(dst)) {
        DEFINFO* d = &DefInfo[LEAF_DEFNO(dst)];
        int worst = ProcessOprBeingTracked(src, bv, d) != 0;
        if (dst->u.reg.sym->fl6 & 0x10)
            ProcessOprGoingGlobal(src, bv);
        if (worst) {
            DI_PAS(d) = AddToPas(DI_PAS(d), UnknownGlobMemSym, 7);
            DI_PAS(d) = AddToPas(DI_PAS(d), (SYM*)ss[i].f4, 7);
        }
    } else if (!((1 << dst->u.h.kind) & TK_SYMREF_MASK) || !dst->u.reg.sym->def)
        ProcessOprGoingGlobal(src, bv);
}
INL

NOINL
// 10b78280 regs: t eax, blk edx, bv and pas on the stack
// The PAS index of memory reference t (based on a register); t->pas held 1 (pointer) or 2 (FP) on entry, kept
// in PasPtrIndirs / PasFPIndirs for a new index.
unsigned __fastcall IndirPas(TUPLE* t, SBV* bv, unsigned pas, BLOCK* blk)
{
    unsigned kind = t->u.mem.pas;
    int isNew;
    unsigned r;
    t->u.mem.pas = 0;
    isNew = 0;
    r = IndirPasAux(t->u.mem.base->u.reg.sym, bv, pas, blk, &isNew);
    if (isNew) {
        if (kind == 1) {
            SBVNODE* n = SbvGetOrAddNode(PasPtrIndirs, r);
            n->bits |= BIT_masks[r & 63];
        } else if (kind == 2) {
            SBVNODE* n = SbvGetOrAddNode(PasFPIndirs, r);
            n->bits |= BIT_masks[r & 63];
        }
    } else {
        if (SbvTestBit(PasPtrIndirs, r) && kind != 1)
            SbvClrBit(PasPtrIndirs, r);
        if (SbvTestBit(PasFPIndirs, r) && kind != 2)
            SbvClrBit(PasFPIndirs, r);
    }
    return r;
}
INL

// 10b78370 regs: s esi
// Under whole-program optimisation, a dereferenced pointer parameter (basetype 3, 4 or 0xc, alone in its class)
// is noted in BvDstDeref / BvSrcDeref by its dummy def.
void __fastcall ItfMarkParamDeref(SYM* s)
{
    u32 bt;
    if (!BottomOpt || s->kind != SK_PARAM || !(s->fl5 & 8) || s->base->equivNext)
        return;
    bt = s->ssr->attr & 0x1f;
    if (bt != 3 && bt != 4 && bt != 0xc)
        return;
    if (WhichSide & 1)
        SbvSetBit(ItfGetDummyDefNo(s), BvDstDeref);
    if (WhichSide & 2)
        SbvSetBit(ItfGetDummyDefNo(s), BvSrcDeref);
}

NOINL
// 10b783e0 regs: s ecx, bv eax, the rest on the stack
// The PAS index of a dereference of s: by the user variables s is computed from, or a temp's own index.
unsigned __fastcall IndirPasAux(SYM* s, SBV* bv, unsigned pas, BLOCK* blk, int* isNew)
{
    int restrictCopy;
    SBV* rd = 0;
    SYM* var;
    int n;

    if (isNew)
        *isNew = 0;
    if (!s->def) {
        ItfMarkParamDeref(s);
    } else {
        n = GetSymsAliased(s, &var, 1);
        if (n == 0) {
            int nptr = 0;
            n = GetUserVarsAux(s, bv, &var, &rd, &nptr);
            restrictCopy = 0;
            if (n != -1 && nptr == 1)
                restrictCopy = 1;
            if (n == 0)
                return pas;
            if (n == -1) {
                SYM* tmp;
                PASRDLIST* p;
                if (!rd)
                    return pas;
                tmp = (SYM*)getmem(7, 0x60);
                tmp->hshIndirNext = TempSymsList;
                TempSymsList = tmp;
                tmp->pasList = (PASNODE*)getmem(7, 0x14);
                p = (PASRDLIST*)getmem(7, 0x18);
                p->pas = NextPasIndex;
                p->next = 0;
                p->defs = rd;
                p->blk = blk;
                SYM_ITF(tmp)->rdList = p;
                ItfSetSymNum(tmp, pas);
                if (isNew)
                    *isNew = 1;
                return NextPasIndex++;
            }
            if (n != 1) {
                if (!GenericTmpSym) {
                    GenericTmpSym = (SYM*)getmem(7, 0x60);
                    GenericTmpSym->hshIndirNext = TempSymsList;
                    TempSymsList = GenericTmpSym;
                    GenericTmpSym->pasList = (PASNODE*)getmem(7, 0x14);
                }
                return GetDerefIndex(GenericTmpSym, rd, bv, blk, restrictCopy, isNew);
            }
            ItfMarkParamDeref(var);
            s = var;
        } else if (n == 1) {
            ComputeArrayIndexValue(s, SSR_PASINDEX(var->ssr), bv, blk);
            return SSR_PASINDEX(var->ssr);
        } else {
            TUPLE* l;
            for (l = s->def->u.instr.src; l; l = l->u.h.next)
                ProcessOprGoingGlobal(l, bv);
            return pas;
        }
    }
    if (!(s->fl5 & 8))
        return pas;
    return GetDerefIndex(s, rd, bv, blk, 0, isNew);
}
INL

NOINL
// 10b785e0 regs: all on the stack
// The PAS index for dereferencing s, keyed by its reaching defs rd (made if 0): one already made for the same
// defs, or a new one (for a copy of a pointer, the index of the pointer it copies).
unsigned __fastcall GetDerefIndex(SYM* s, SBV* rd, SBV* bv, BLOCK* blk, int flag, int* isNew)
{
    unsigned def = -1;
    int multi;
    SBVITER32 it;
    unsigned n;
    PASRDLIST* p;
    unsigned pas;
    SBV* copy;

    if (isNew)
        *isNew = 0;
    if (!rd)
        rd = SymReachingDefs(s, bv);
    multi = 0;
    for (n = SbvNextEx(rd, (SBVITER*)&it); n != -1; n = SbvNextExInl(&it)) {
        if (def != -1) {
            multi = 1;
            break;
        }
        def = n;
    }
    if (def == -1)
        return 5;
    for (p = SYM_ITF(s)->rdList; p; p = p->next)
        if (ItfSameValue(p, blk, rd, multi))
            break;
    if (p) {
        if (rd)
            SbvFreeHInl(rd);
        return p->pas;
    }
    if (multi || s == GenericTmpSym || ItfIsRestrictInl(s) || (copy = GetCopy((SYM**)&def, def)) == 0) {
        if (NextPasIndex < 0x17b8) {
            if (isNew)
                *isNew = 1;
            pas = NextPasIndex++;
        } else {
            pas = 1;
            WorstPASIndexUsed = 1;
        }
    } else {
        // a copy of another pointer: share its index for the same defs
        SYM* from;
        unsigned last = -1;
        int multi2 = 0;
        for (n = SbvNextEx(copy, (SBVITER*)&it); n != -1; n = SbvNextEx(0, (SBVITER*)&it)) {
            if (last != -1) {
                multi2 = 1;
                break;
            }
            last = n;
        }
        if (last == -1)
            return 5;
        from = (SYM*)def;
        for (p = SYM_ITF(from)->rdList; p; p = p->next)
            if (ItfSameValue(p, blk, copy, multi2))
                break;
        if (p)
            pas = p->pas;
        else {
            PASRDLIST* q;
            PASRDLIST* head;
            if (isNew)
                *isNew = 1;
            pas = NextPasIndex++;
            head = SYM_ITF(from)->rdList;
            copy = SbvCreateFrom(copy);
            q = (PASRDLIST*)getmem(7, 0x18);
            q->next = head;
            q->pas = pas;
            q->defs = copy;
            q->blk = blk;
            if (flag)
                q->flags |= 1;
            SYM_ITF(from)->rdList = q;
        }
    }
    {
        PASRDLIST* head = SYM_ITF(s)->rdList;
        p = (PASRDLIST*)getmem(7, 0x18);
        p->next = head;
        p->pas = pas;
        p->defs = rd;
        p->blk = blk;
        if (flag)
            p->flags |= 1;
        SYM_ITF(s)->rdList = p;
    }
    return pas;
}
INL

NOINL
// 10b788e0 regs: all on the stack
// Numbers the value of array index s (an index into data symbol idx's PAS) in its defining instruction's +0x1c
// byte: the same number for the same reaching defs, 0 when unknown or after 254 values.
void __fastcall ComputeArrayIndexValue(SYM* s, unsigned idx, SBV* bv, BLOCK* blk)
{
    SBV* rd = 0;
    SYM* var;
    int nptr = 0;
    u8 n;
    int multi;
    PASRDLIST* p;

    if (GetUserVarsAux(s, bv, &var, &rd, &nptr) > 0) {
        n = 1;
        multi = SbvCount(rd) > 1u;
        for (p = ((PASRDLIST**)ArrayIndexValues)[idx]; p; p = p->next, n++)
            if (ItfSameValue(p, blk, rd, multi))
                break;
        if (!p) {
            if (n < 0xff) {
                PASRDLIST* head = ((PASRDLIST**)ArrayIndexValues)[idx];
                p = (PASRDLIST*)getmem(7, 0x18);
                p->pas = n;
                p->next = head;
                p->defs = rd;
                p->blk = blk;
                ((PASRDLIST**)ArrayIndexValues)[idx] = p;
                INSTR_AIV(s->def) = n;
                return;
            }
            INSTR_AIV(s->def) = 0;
            return;
        }
        n = (u8)p->pas;
        if (rd)
            SbvFreeHInl(rd);
        INSTR_AIV(s->def) = n;
        return;
    }
    INSTR_AIV(s->def) = 0;
    if (rd)
        SbvFreeHInl(rd);
}
INL

NOINL
// 10b78a30 regs: s ebx (off = -1 folded: every caller passes -1)
// The deref SYM of s at offset off, made on first use (the chain starts with a whole-object deref and its
// first member).
SYM* __fastcall GetDerefSym(SYM* s, long off)
{
    ITFSYM* x = SYM_ITF(s);
    SYM* d;
    SYM* last;

    off = -1;
    if (!x->derefs) {
        d = NewDerefSym();
        d->base = d;
        d->offset = off;
        d->u28.leaf = (TUPLE*)s;
        x->derefs = d;
        d = NewDerefSym();
        d->base = x->derefs;
        d->u28.leaf = (TUPLE*)s;
        x->derefs->equivNext = d;
    }
    last = 0;
    for (d = x->derefs; d; d = d->equivNext) {
        if (d->offset == off)
            return d;
        last = d;
    }
    d = NewDerefSym();
    d->base = x->derefs;
    d->offset = off;
    d->u28.leaf = (TUPLE*)s;
    last->equivNext = d;
    return d;
}
INL

NOINL
// 10b78aa0
// A new deref SYM (kind SK_COMPLEX2) with the next local-sym number and its interf record.
SYM* __fastcall NewDerefSym(void)
{
    SYM* s = (SYM*)getmem(7, 0x60);
    unsigned num = NextSymNum++;
    ITFSYMNUM* p = ItfSymNums;

    s->kind = SK_COMPLEX2;
    SYM_ITFNUM(s) = num;
    for (; p; p = p->next)
        if (p->sym == s)
            break;
    if (!p) {
        p = (ITFSYMNUM*)getmem(0, 0xc);
        p->sym = s;
        p->next = ItfSymNums;
        ItfSymNums = p;
    }
    p->num = num;
    s->pasList = (PASNODE*)getmem(7, 0x14);
    SYM_ITF(s)->x10 = getmem(7, 0x18);
    return s;
}
INL

NOINL
// 10b78b30 regs: s ecx, out edx, flag on the stack
// Counts the data symbols whose address flows into s (through its defining adds/converts/args); *out gets the
// last one when flag. 0 for a call result or compare; 1 with *out for an MB argument.
int __fastcall GetSymsAliased(SYM* s, SYM** out, int flag)
{
    TUPLE* d = s->def;
    TUPLE* l;
    int n;
    u32 a;
    SYM* x;

    for (;;) {
        n = 0;
        if (d->u.h.kind == TK_CALL || d->u.h.opcode == OPCMP)
            return 0;
        if (d->u.h.kind != TK_INTRINSIC)
            break;
        if (Wvm_flag && MscCorManagedMemAccessIntrin(d->u.intrin.intrin)) {
            d = d->u.instr.src->u.reg.sym->def;
            break;
        }
        a = Intrin_attrs[d->u.intrin.intrin].flags;
        if (a & 0x10000)
            x = d->u.instr.src->u.reg.sym;
        else if (a & 0x20000)
            x = d->u.instr.src->u.h.next->u.reg.sym;
        else {
            if (d->u.intrin.intrin == 0xdf && (x = ItfCheckForMBarg(d)) != 0) {
                *out = x;
                return 1;
            }
            return 0;
        }
        d = x->def;
    }
    if (d->u.h.opcode != OPARG && d->u.h.opcode != OPCONVERT && d->u.h.opcode != OPADD)
        flag = 0;
    for (l = d->u.instr.src; l; l = l->u.h.next) {
        if (l->u.leaf.lflags & 0x20)
            continue;
        if (l->u.h.kind == TK_DATAADDR) {
            if (flag) {
                *out = l->u.sym.u.sym->base;
                n += 1;
            } else
                n += 2;
        } else if (l->u.h.kind == TK_EA) {
            TUPLE* b = l->u.mem.base;
            if (((1 << b->u.h.kind) & TK_SYMREF_MASK) && b->u.reg.sym->def)
                n += GetSymsAliased(b->u.reg.sym, out, flag);
        } else if (((1 << l->u.h.kind) & TK_SYMREF_MASK) && l->u.reg.sym->def)
            n += GetSymsAliased(l->u.reg.sym, out, flag);
        else if (l->u.h.kind == TK_SYM)
            ItfMarkParamDeref(l->u.sym.u.sym);
    }
    return n;
}
INL

NOINL
// 10b78ca0 regs: s ecx, bv edx, the rest on the stack
// Counts the user variables s is computed from, OR-ing their reaching defs into *rd; -1 when s comes from a
// call, intrinsic or memory or from a variable that is not tracked. *var gets the last variable, *nptr counts
// the pointer-typed ones.
int __fastcall GetUserVarsAux(SYM* s, SBV* bv, SYM** var, SBV** rd, int* nptr)
{
    TUPLE* d = s->def;
    TUPLE* l = d->u.instr.src;
    int n = 0;

    if (d->u.h.opcode == OPCMP)
        return 0;
    if (d->u.h.kind == TK_CALL)
        return -1;
    if (d->u.h.kind == TK_INTRINSIC && !(Wvm_flag && MscCorManagedMemAccessIntrin(d->u.intrin.intrin)))
        return -1;
    for (; l; l = l->u.h.next) {
        switch (l->u.h.kind) {
        case TK_REG:
        case TK_SYM:
            if (l->u.leaf.lflags & 0x20)
                break;
            if (((1 << l->u.h.kind) & TK_SYMREF_MASK) && l->u.reg.sym->def) {
                int r = GetUserVarsAux(l->u.reg.sym, bv, var, rd, nptr);
                if (r == -1)
                    n = -1;
                else if (n != -1)
                    n += r;
            } else if (!(l->u.reg.sym->fl5 & 8))
                n = -1;
            else {
                SBV* x = SymReachingDefs(l->u.reg.sym, bv);
                if (!*rd)
                    *rd = x;
                else {
                    SbvOr(x, *rd);
                    SbvFree(x);
                }
                if (n != -1)
                    n++;
                *var = l->u.reg.sym;
                if (l->u.reg.sym->fl7 & 0x20)
                    (*nptr)++;
            }
            break;
        case TK_INDIR:
            n = -1;
            break;
        }
    }
    return n;
}
INL

// 10b78dc0 regs: def eax, out edx
// The reaching defs of the pointer that DefInfo[def] copies (def is `x = p` for a tracked p); *out = p.
SBV* __fastcall GetCopy(SYM** out, int def)
{
    DEFINFO* d = &DefInfo[def];
    SBV* r = d->srcDefs;
    TUPLE* t;
    if (r && (t = d->def) != 0 && t->u.h.opcode == OPASSIGN && t->u.instr.src->u.h.kind == TK_SYM
        && (t->u.instr.src->u.sym.u.sym->fl5 & 8)) {
        *out = t->u.instr.src->u.sym.u.sym;
        return r;
    }
    return 0;
}

NOINL
// 10b78e00
// Operand l's pointer value escapes: the defs reaching a tracked variable go global (restrict pointers also
// count as dereferenced params); a local whose address is taken is marked.
void __fastcall ProcessOprGoingGlobal(TUPLE* l, SBV* bv)
{
    TUPLE* d;
    SYM* s;

    if (l->u.leaf.lflags & 0x20)
        return;
    switch (l->u.h.kind) {
    case TK_EA:
        l = l->u.mem.base;
        // fall through
    case TK_REG:
    case TK_SYM:
        if (((1 << l->u.h.kind) & TK_SYMREF_MASK) && (d = l->u.reg.sym->def) != 0) {
            if (d->u.h.kind == TK_CALL || d->u.h.opcode == OPCMP)
                return;
            if (d->u.h.kind == TK_INTRINSIC) {
                INTRINATTR* a = &Intrin_attrs[d->u.intrin.intrin];
                if (a->flags & 0x10000)
                    ProcessOprGoingGlobal(d->u.instr.src, bv);
                if (a->flags & 0x20000)
                    ProcessOprGoingGlobal(d->u.instr.src->u.h.next, bv);
                return;
            }
            for (l = d->u.instr.src; l; l = l->u.h.next)
                ProcessOprGoingGlobal(l, bv);
        } else {
            SBV* rd;
            SBVITER32 it;
            unsigned n;
            s = l->u.reg.sym;
            if (!(s->fl5 & 8))
                return;
            rd = SymReachingDefs(s, bv);
            for (n = SbvNextEx(rd, (SBVITER*)&it); n != -1; n = SbvNextEx(0, (SBVITER*)&it))
                DefInfo[n].goesGlobal = 1;
            if (ItfIsRestrictInl(s))
                ItfMarkParamDeref(s);
            if (rd)
                SbvFreeHInl(rd);
        }
        break;
    case TK_DATAADDR:
        if (l->u.h.opcode == OPLOCAL)
            l->u.sym.u.sym->base->fl5 |= 4;
        break;
    }
}
INL

NOINL
// 10b78fc0 regs: l ecx, bv edx, d eax
// Collects what operand l may point at into the tracked def d; nonzero when that is unknown. A def that ends up
// pointing only at concrete symbols drops its source defs.
int __fastcall ProcessOprBeingTracked(TUPLE* l, SBV* bv, DEFINFO* d)
{
    int onlySyms[2];
    int r;
    onlySyms[1] = 1;
    r = ProcessOprBeingTrackedAux(l, bv, d, 1, &onlySyms[1]);
    if (onlySyms[1] && DI_PAS(d) && DI_PAS(d)->sym->kind != SK_12) {
        if (d->srcDefs)
            SbvFreeList(d->srcDefs);
        return 0;
    }
    return r;
}
INL

NOINL
// 10b79010 regs: l ecx, bv edx, the rest on the stack
// ProcessOprBeingTracked's walk over l's defining expression: data addresses are added to d's points-at set,
// tracked variables' reaching defs to d->srcDefs; 1 for an unknown source (call, memory, untracked variable).
int __fastcall ProcessOprBeingTrackedAux(TUPLE* l, SBV* bv, DEFINFO* d, int flag, int* onlySyms)
{
    TUPLE* t;
    int r;

    if (l->u.leaf.lflags & 0x20)
        return 0;
    if (l->u.h.kind == TK_EA)
        l = l->u.mem.base;
    switch (l->u.h.kind) {
    case TK_REG:
    case TK_SYM:
        if (((1 << l->u.h.kind) & TK_SYMREF_MASK) && (t = l->u.reg.sym->def) != 0) {
            r = 0;
            if (t->u.h.opcode == OPCMP)
                return 0;
            if (t->u.h.kind == TK_CALL)
                return 1;
            if (t->u.h.kind == TK_INTRINSIC) {
                u32 a = Intrin_attrs[t->u.intrin.intrin].flags;
                SYM* x;
                if (a & 0x10000)
                    l = t->u.instr.src;
                else if (a & 0x20000)
                    l = t->u.instr.src->u.h.next;
                else {
                    if (t->u.intrin.intrin == 0xdf && (x = ItfCheckForMBarg(t)) != 0) {
                        DI_PAS(d) = AddToPas(DI_PAS(d), x, 7);
                        return 0;
                    }
                    return 1;
                }
                return ProcessOprBeingTrackedAux(l, bv, d, 0, onlySyms);
            }
            if (t->u.h.opcode != OPADD && t->u.h.opcode != OPCONVERT)
                flag = 0;
            for (l = t->u.instr.src; l; l = l->u.h.next)
                if (ProcessOprBeingTrackedAux(l, bv, d, flag, onlySyms))
                    r = 1;
            return r;
        } else {
            SBV* rd;
            if (!(l->u.reg.sym->fl5 & 8))
                return 1;
            rd = SymReachingDefs(l->u.reg.sym, bv);
            if (!d->srcDefs)
                d->srcDefs = SbvCreate(8);
            SbvOr(rd, d->srcDefs);
            SbvFree(rd);
            return 0;
        }
    case TK_DATAADDR:
        DI_PAS(d) = AddToPas(DI_PAS(d), l->u.sym.u.sym->base, 7);
        if (!flag)
            *onlySyms = 0;
        return 0;
    case TK_INDIR:
        return 1;
    }
    return 0;
}
INL

NOINL
// 10b791f0 regs: all on the stack
// The defs of s and of every member of its class that overlaps it, among bv.
SBV* __fastcall SymReachingDefs(SYM* s, SBV* bv)
{
    SBV* r = SbvCreateInl(8);
    SYM* x;
    for (x = s->base; x; x = x->equivNext) {
        if (s == x || (s->offset < x->offset + x->size && x->offset < s->offset + s->size)) {
            SBV* t = SbvCreateFromInl(SYM_ITF(x)->defs);
            SbvAnd(bv, t);
            SbvOr(t, r);
            SbvFreeHInl(t);
        }
    }
    return r;
}
INL

NOINL
// 10b792e0 regs: p eax, rd ecx, blk and multi on the stack
// Whether rd at blk gives the same value as p: the same defs, and (for several defs in different blocks) the
// same defs live between the two blocks.
int __fastcall ItfSameValue(PASRDLIST* p, BLOCK* blk, SBV* rd, int multi)
{
    BLOCK* b = p->blk;
    SBV* x;
    SBV* y;
    int r;
    if (!b || !SbvCmp(p->defs, rd))
        return 0;
    if (b == blk || !multi)
        return 1;
    x = SbvCreateFrom(rd);
    y = SbvCreateFrom(rd);
    if (b->number < blk->number) {
        SbvAnd(b->liveOut, x);
        SbvAnd(blk->liveIn, y);
    } else {
        SbvAnd(b->liveIn, x);
        SbvAnd(blk->liveOut, y);
    }
    r = (unsigned char)SbvCmp(y, x);
    SbvFree(x);
    SbvFree(y);
    return r;
}
INL

// 10b79390 regs: list edi, s esi, heap on the stack
// list with s added (functions and labels are never pointed at).
PASNODE* __fastcall AddToPas(PASNODE* list, SYM* s, int heap)
{
    PASNODE* p;
    if (s->kind == SK_FUNC || s->kind == SK_LABEL)
        return list;
    for (p = list; p; p = p->next)
        if (p->sym == s)
            return list;
    p = (PASNODE*)getmem(heap, 8);
    p->sym = s;
    p->next = list;
    return p;
}

NOINL
// 10b793d0 regs: to ecx, from eax (heap = 0 folded)
// to with every SYM of from added.
PASNODE* __fastcall AddPasToPas(PASNODE* to, PASNODE* from, int heap)
{
    PASNODE* p;
    for (p = from; p; p = p->next)
        to = AddToPasInl(to, p->sym, heap);
    return to;
}
INL

NOINL
// 10b79420 regs: all on the stack
// Closes the points-at sets of defs [first, last) over their source defs until nothing changes: a source def
// before first (not tracked) adds UnknownGlobMemSym once; a tracked one adds its own set. A deref SYM reached
// through such a def records the def's deref SYM as an alias. Finally the address-taken SYMs a def that goes
// global points at are marked as escaping (fl5 bit 2).
void __fastcall ComputeDefAliasesClosure(unsigned first, unsigned last)
{
    int pass = 0;
    int changed;
    unsigned i;
    DEFINFO* d;
    PASNODE* p;

    do {
        changed = 0;
        for (i = first; i < last; i++) {
            SYM* deref;
            SBVITER32 it;
            unsigned n;
            d = &DefInfo[i];
            if (!d->srcDefs)
                continue;
            deref = SYM_ITF(d->sym)->derefs;
            for (n = SbvNextEx(d->srcDefs, (SBVITER*)&it); n != -1; n = SbvNextExInl(&it)) {
                PASNODE* old;
                if ((int)n < (int)first) {
                    if (pass == 0) {
                        old = DI_PAS(d);
                        DI_PAS(d) = AddToPasInl(old, UnknownGlobMemSym, 7);
                        if (DI_PAS(d) != old)
                            changed = 1;
                    }
                } else {
                    for (p = DI_PAS(&DefInfo[n]); p; p = p->next) {
                        old = DI_PAS(d);
                        DI_PAS(d) = AddToPasInl(old, p->sym, 7);
                        if (DI_PAS(d) != old) {
                            changed = 1;
                            if (p->sym->kind == SK_COMPLEX2 && deref && deref != p->sym->base)
                                SYM_DEREFALIASES(p->sym->base) =
                                    AddToPasInl(SYM_DEREFALIASES(p->sym->base), deref, 7);
                        }
                    }
                }
            }
        }
        pass++;
    } while (changed);
    for (i = first; i < last; i++) {
        d = &DefInfo[i];
        if (d->goesGlobal)
            for (p = DI_PAS(d); p; p = p->next)
                if (p->sym->fl5 & 2)
                    p->sym->fl5 |= 4;
    }
}
INL

// 10b796f0
// Drops from every set SYM's list the SYMs whose address never escapes (fl5 bit 2 clear).
void __fastcall RemoveAddressTrackableLocals(void)
{
    SYM* s;
    for (s = SetSymList; s; s = s->hshIndirNext) {
        PASNODE** pp;
        for (pp = &s->pasList; *pp; ) {
            if (!((*pp)->sym->fl5 & 4))
                *pp = (*pp)->next;
            else
                pp = &(*pp)->next;
        }
    }
}

// The SYMs of list as an FBV of SYM numbers (set SYMs' own FBVs)
__forceinline static void PasSetSymBitsInl(PASNODE* list, FBV* bv)
{
    for (; list; list = list->next)
        FbvSetBitInl(SYM_ITFNUM(list->sym), bv);
}

// The points-at set of an __asm block / funclet side (defs or pas) at index idx (ComputePointsAtSets)
__forceinline static PASNODE* AsmInfoPasInl(PASNODE* list, unsigned idx, SYM* scope, unsigned nsyms, int markAddr)
{
    FBV* bv;
    PASNODE* p;
    SYM* m;
    SbvSetBitInl(idx, BvUnknownAliasPas);
    bv = FbvCreateInl(1, nsyms);
    PointsAtSetBvs[idx] = bv;
    for (p = list; p; p = p->next) {
        if (markAddr && !(p->sym->fl5 & 2)) {
            ItfSetAddrTakenInl(p->sym);
            SbvSetBitInl(p->sym->base->key, PasAliasedSyms);
        }
        FbvSetBitInl(SYM_ITFNUM(p->sym), bv);
        if (p->sym->pasList)
            for (m = SYM_ITF(p->sym)->derefs; m; m = m->equivNext)
                FbvSetBitInl(SYM_ITFNUM(m), bv);
    }
    if (scope->pasList) {
        list = AddToPasInl(list, scope, 0);
        if (SYM_PASBV(scope))
            FbvOrInl(SYM_PASBV(scope), bv);
    }
    list = AddToPasInl(list, UnknownGlobMemSym, 0);
    list = AddToPasInl(list, KnownGlobMemSym, 0);
    if (SYM_PASBV(KnownGlobMemSym))
        FbvOrInl(SYM_PASBV(KnownGlobMemSym), bv);
    if (SYM_PASBV(UnknownGlobMemSym))
        FbvOrInl(SYM_PASBV(UnknownGlobMemSym), bv);
    else
        FbvOrInl(PointsAtSetBvs[6], bv);
    PointsAtSets[idx] = list;
    return list;
}

NOINL
// 10b79740 regs: dummyBase and firstDef on the stack (unused1/unused2 dropped)
// Builds PointsAtSets[] (SYM lists) and PointsAtSetBvs[] (FBVs of SYM numbers) for every PAS index: the global
// memory SYMs, the three indexes of each set SYM (counting down from dummyBase), every user variable's own
// index, the reaching-def indexes of pointers and temps, __asm blocks / funclets and constant derefs.
void __fastcall ComputePointsAtSets(unsigned unused1, unsigned unused2, unsigned dummyBase, unsigned firstDef)
{
    unsigned nsyms = NextSymNum;
    FBV* bv;
    FBV* ubv = 0;
    PASNODE* p;
    SYM* s;
    unsigned pas;
    int setNum;
    SYMPOOL* pool;
    ASMINFO* a;

    PointsAtSets = (PASNODE**)getmem(0, NextPasIndex * 4);
    PointsAtSetBvs = (FBV**)getmem(0, NextPasIndex * 4);
    PointsAtSetBvs[5] = FbvCreate(1, nsyms);
    PointsAtSetBvs[1] = FbvCreate(1, nsyms);
    PointsAtSets[4] = 0;
    PointsAtSetBvs[4] = FbvCreate(1, nsyms);
    if (ConstDerefIndex)
        PointsAtSetBvs[ConstDerefIndex] = FbvCreate(1, nsyms);
    bv = FbvCreate(1, nsyms);
    PasSetSymBitsInl(UnknownGlobMemSym->pasList, bv);
    bv->bits[0] |= 1;
    SYM_PASBV(UnknownGlobMemSym) = bv;
    if (KnownGlobMemSym->pasList) {
        bv = FbvCreateInl(1, nsyms);
        PasSetSymBitsInl(KnownGlobMemSym->pasList, bv);
        PointsAtSetBvs[KnownGlobMemSymIndex] = bv;
        PointsAtSets[KnownGlobMemSymIndex] = KnownGlobMemSym->pasList;
        SYM_PASBV(KnownGlobMemSym) = bv;
    }
    if (UnknownGlobMemSym->pasList) {
        ubv = FbvCreateInl(1, nsyms);
        PasSetSymBitsInl(UnknownGlobMemSym->pasList, ubv);
        SYM_PASBV(UnknownGlobMemSym) = ubv;
    }
    if (GlobMemSym->pasList) {
        FBV* g = FbvCreateInl(bv->kind, bv->nbits);
        FbvOrInl(bv, g);
        if (ubv)
            FbvOrInl(ubv, g);
        PointsAtSetBvs[GlobMemSymIndex] = g;
        PointsAtSets[GlobMemSymIndex] = GlobMemSym->pasList;
        SYM_PASBV(GlobMemSym) = g;
        bv = g;
    }

    // each set SYM: its own number and three PAS indexes counting down from dummyBase - 1
    dummyBase--;
    setNum = 1;
    for (s = SetSymList; s; s = s->hshIndirNext) {
        if (s->pasList) {
            bv = FbvCreateInl(1, nsyms);
            PasSetSymBitsInl(s->pasList, bv);
            s->offset = setNum++;
            SYM_PASBV(s) = bv;
        }
        pas = dummyBase;
        do {
            SbvSetBitInl(pas, BvUnknownAliasPas);
            PointsAtSetBvs[pas] = FbvCreateInl(1, nsyms);
            if (s->pasList) {
                PointsAtSets[pas] = AddToPasInl(0, s, 0);
                FbvOrInl(bv, PointsAtSetBvs[pas]);
            }
            PointsAtSets[pas] = AddToPasInl(PointsAtSets[pas], UnknownGlobMemSym, 0);
            FbvOrInl(SYM_PASBV(UnknownGlobMemSym), PointsAtSetBvs[pas]);
            if (KnownGlobMemSym->pasList && ItfHasGlobalBarrier) {
                PointsAtSets[pas] = AddToPasInl(PointsAtSets[pas], KnownGlobMemSym, 0);
                FbvOrInl(SYM_PASBV(KnownGlobMemSym), PointsAtSetBvs[pas]);
            }
            pas--;
        } while (dummyBase - pas < 3);
        dummyBase -= 3;
    }
    SbvSetBitInl(5, BvUnknownAliasPas);
    SbvSetBitInl(1, BvUnknownAliasPas);

    // user variables: their own index; tracked pointers: their deref indexes
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind == SK_FREE)
                continue;
            if (s->base == s && (s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_GLOBAL
                                 || s->kind == SK_GLOBAL8)) {
                unsigned idx = SSR_PASINDEX(s->ssr);
                PointsAtSets[idx] = AddToPasInl(0, s, 0);
                if (!PointsAtSetBvs[idx])
                    PointsAtSetBvs[idx] = FbvCreateInl(1, nsyms);
                FbvSetBitInl(SYM_ITFNUM(s), PointsAtSetBvs[idx]);
            }
            if (!(s->fl5 & 8)) {
                if (s->base == s && WorstPASIndexUsed && SYM_ITFNUM(s))
                    PointsAtSets[1] = AddToPasInl(PointsAtSets[1], s, 0);
            } else {
                SYM* m;
                ComputeSymPointsAtSets(s, firstDef, nsyms, 0);
                for (m = SYM_ITF(s)->derefs; m; m = m->equivNext)
                    if (m->pasList)
                        ComputeAliasedSymPointsAtSets(m, nsyms, s);
            }
        }
    }
    for (s = TempSymsList; s; s = s->hshIndirNext) {
        ComputeSymPointsAtSets(s, firstDef, nsyms, 1);
        if (SYM_ITFNUM(s)) {
            unsigned to = SYM_ITF(s)->rdList->pas;
            for (p = PointsAtSets[SYM_ITFNUM(s)]; p; p = p->next)
                PointsAtSets[to] = AddToPasInl(PointsAtSets[to], p->sym, 0);
            FbvOrInl(PointsAtSetBvs[SYM_ITFNUM(s)], PointsAtSetBvs[to]);
        }
    }

    // __asm blocks and funclets: what they write (defs) and what they touch (pas)
    for (a = ItfAsmInfoList; a; a = a->next) {
        if (a->f0c) {
            if (a->flags & 1)
                a->defs = AddPasToPas(a->defs, PointsAtSets[KnownGlobMemSymIndex], 0);
            a->defs = AsmInfoPasInl(a->defs, a->f0c, a->scopeSym, nsyms, 0);
        }
        if (a->pasIndex)
            a->pas = AsmInfoPasInl(a->pas, a->pasIndex, a->scopeSym, nsyms, 1);
    }
    ItfAsmInfoList = 0;

    // constant-address derefs: the concrete SYMs of the value-numbered index
    for (; ConstDerefList; ConstDerefList = ConstDerefList->next) {
        unsigned np = ConstDerefList->newPas;
        PointsAtSetBvs[np] = FbvCreateInl(1, nsyms);
        for (p = PointsAtSets[ConstDerefList->pas]; p; p = p->next) {
            s = p->sym;
            if (s->kind != SK_COMPLEX2 && s->kind != SK_12) {
                PointsAtSets[np] = AddToPasInl(PointsAtSets[np], s, 0);
                FbvSetBitInl(SYM_ITFNUM(p->sym), PointsAtSetBvs[np]);
            }
        }
    }
    ItfConstructAggregatePasSets(nsyms);
}
INL

NOINL
// 10b7a8e0 regs: all on the stack
// The points-at set of each deref index made for pointer s: the union of what its reaching defs point at (only
// the pointer defs for an index made for a copy); unknown sources make it alias global memory. A temp whose
// indexes are all restrict ones loses its own index (SYM+0x38).
void __fastcall ComputeSymPointsAtSets(SYM* s, unsigned firstDef, unsigned nsyms, int isTemp)
{
    PASRDLIST* r;
    int allRestrict = 1;

    for (r = SYM_ITF(s)->rdList; r; r = r->next) {
        unsigned pas = r->pas;
        int restr;
        int unknown, worst;
        PASNODE* list;
        PASNODE* q;
        SBVITER32 it;
        unsigned n;

        if (PointsAtSets[pas])
            continue;
        if ((s->fl5 & 8) && s->kind != SK_12 && WpaSymIsRestrict(s, 1))
            restr = 1;
        else
            restr = 0;
        unknown = 0;
        worst = 0;
        PointsAtSetBvs[pas] = FbvCreateInl(1, nsyms);
        list = 0;
        for (n = SbvNextEx(r->defs, (SBVITER*)&it); n != -1; n = SbvNextExInl(&it)) {
            if ((r->flags & 1) && !SbvTestBitInl(BvPtrDefs, n))
                continue;
            if ((int)n < (int)firstDef) {
                unknown = 1;
                worst = 1;
                continue;
            }
            for (q = DI_PAS(&DefInfo[n]); q; q = q->next) {
                SYM* x = q->sym;
                if (x->kind == SK_12) {
                    worst = 1;
                    if (x != UnknownGlobMemSym && !x->pasList)
                        continue;
                }
                if (x->kind == SK_COMPLEX2) {
                    FBV* bv = PointsAtSetBvs[pas];
                    restr = 1;
                    for (; x; x = x->equivNext)
                        FbvSetBitInl(SYM_ITFNUM(x), bv);
                } else if (x == UnknownGlobMemSym)
                    unknown = 1;
                else
                    list = AddToPasInl(list, x, 0);
            }
        }
        if (!restr) {
            allRestrict = 0;
            if (worst)
                SbvSetBitInl(pas, BvUnknownAliasPas);
            if (unknown)
                list = AddToPasInl(list, UnknownGlobMemSym, 0);
        }
        if (!list && !restr) {
            list = AddToPasInl(0, UnknownGlobMemSym, 0);
            SbvSetBitInl(pas, BvUnknownAliasPas);
        }
        PointsAtSets[pas] = list;
        for (q = list; q; q = q->next) {
            if (q->sym->kind == SK_12)
                FbvOrInl(SYM_PASBV(q->sym), PointsAtSetBvs[pas]);
            else
                FbvSetBitInl(SYM_ITFNUM(q->sym), PointsAtSetBvs[pas]);
        }
    }
    if (isTemp && allRestrict)
        SYM_ITFNUM(s) = 0;
}
INL

NOINL
// 10b7ad90 regs: s ecx, nsyms edx, owner on the stack
// The points-at sets of deref SYM s's indexes (and, recursively, of its members' derefs): the globals its dummy
// def points at plus the first SYM of the pointer's own set, and the deref SYM bits for the bytes accessed.
void __fastcall ComputeAliasedSymPointsAtSets(SYM* s, unsigned nsyms, SYM* owner)
{
    DEREFPAS* r = (DEREFPAS*)SYM_ITF(s)->rdList;
    SYM* m;

    if (r) {
        FBV* bv = FbvCreate(1, nsyms);
        PASNODE* q;
        PASNODE* next;
        PASNODE* globals = 0;
        int used = 0;
        for (q = DI_PAS(&DefInfo[SYM_ITFNUM(s) + NumDefs]); q; q = next) {
            next = q->next;
            if (q->sym->kind != SK_12 && q->sym->kind != SK_COMPLEX2) {
                FbvSetBitInl(SYM_ITFNUM(q->sym), bv);
                if (q->sym->kind == SK_GLOBAL || q->sym->kind == SK_GLOBAL8) {
                    q->next = globals;
                    globals = q;
                }
            }
        }
        do {
            FBV* b;
            int off;
            SbvSetBitInl(r->pas, BvUnknownAliasPas);
            if (!globals)
                PointsAtSets[r->pas] = PointsAtSets[r->basePas];
            else {
                for (q = globals; q; q = q->next)
                    PointsAtSets[r->pas] = AddToPasInl(PointsAtSets[r->pas], q->sym, 0);
                if (PointsAtSets[r->basePas])
                    PointsAtSets[r->pas] = AddToPasInl(PointsAtSets[r->pas], PointsAtSets[r->basePas]->sym, 0);
            }
            if (used) {
                b = FbvCreateInl(bv->kind, bv->nbits);
                FbvOrInl(bv, b);
            } else {
                used = 1;
                b = bv;
            }
            PointsAtSetBvs[r->pas] = b;
            off = r->sym->offset;
            q = DI_PAS(&DefInfo[SYM_ITFNUM(s) + NumDefs]);
            if (off <= 0) {
                for (; q; q = q->next)
                    if (q->sym->kind == SK_COMPLEX2)
                        SetDerefSymBits(q->sym, b, r->size, off);
            } else {
                for (; q; q = q->next) {
                    if (q->sym->kind == SK_COMPLEX2) {
                        SYM* x = q->sym;
                        SYM* y;
                        for (y = x->base; y; y = y->equivNext)
                            if (y->offset == x->offset + off)
                                break;
                        SetDerefSymBits(y ? y : x, b, r->size, off);
                    }
                }
            }
            for (q = PointsAtSets[r->pas]; q; q = q->next) {
                if (q->sym->kind == SK_12) {
                    PASNODE* g;
                    for (g = q->sym->pasList; g; g = g->next) {
                        unsigned idx = SSR_PASINDEX(g->sym->ssr);
                        if (!PointsAtSetBvs[idx])
                            PointsAtSetBvs[idx] = FbvCreateInl(1, nsyms);
                        for (m = SYM_ITF(s)->derefs; m; m = m->equivNext)
                            FbvSetBitInl(SYM_ITFNUM(m), PointsAtSetBvs[idx]);
                    }
                }
            }
            r = r->next;
        } while (r);
    }
    for (m = SYM_ITF(s)->derefs; m; m = m->equivNext)
        if (m->pasList)
            ComputeAliasedSymPointsAtSets(m, nsyms, owner);
}
INL

/* interf.obj part e: 0x10b7b220 .. 0x10b7d080 (MapPointsAtSets .. EnumerateLocalSyms) */

#include <ctype.h>

// A user variable whose address escapes (MapPointsAtSets, twice; ItfSetAddrTakenInl is part f's)
#define MPAS_SETADDRTAKEN(s)                                                                                  \
    do {                                                                                                     \
        if ((s)->base->ssr)                                                                                  \
            ItfSetAddrTakenInl(s);                                                                           \
    } while (0)

// 10b7b220 regs: list ecx (the two other parameters are unused; LTCG dropped them)
// Splits each PAS of the INDIRs in list by the shape of their address (GetShapeAndOffset): references with the
// same shape, offset and size share a new value-numbered PAS index (PASMap maps it back to the real one). Then
// merges PAS indexes with equal points-at sets, renumbers every INDIR and SYMSET, and fills the PasReferenced*
// sets. Returns the set of PAS indexes the list references.
SBV* __fastcall MapPointsAtSets(TUPLE* list, unsigned unused1, unsigned unused2)
{
    unsigned firstVal = FirstValueNumber;
    unsigned nPas = NextPasIndex;
    unsigned nNew = 0;
    PASVALUE** vals;
    SBV* used;
    int tooMany;
    TUPLE* t;
    TUPLE* o;
    unsigned side;
    unsigned pas;
    unsigned* remap;
    PASBVPAIR* pairs;
    SBV* refd;
    SBV* seen;
    SBV* initNew;
    SBV* initDone;
    PASVALUE* e;
    char shape[0x200];

    vals = (PASVALUE**)getmem(7, nPas * 4);
    used = SbvCreateInl(8);
    tooMany = 0;
    for (t = list; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        switch (t->u.h.opcode) {
        case OPMBASSIGN:
            for (o = t->u.instr.dst; o; o = o->u.h.next) {
                if (o->u.h.kind == TK_SYM && !o->u.sym.u.sym->def)
                    MPAS_SETADDRTAKEN(o->u.sym.u.sym);
            }
            /* fall through */
        case OPARGPLACE:
            if (TY_CLASS(t->u.instr.src->u.h.type) != TYC_BLOCK
                && TY_CLASS(t->u.instr.src->u.h.type) != TYC_BLOCK7)
                break;
            /* fall through */
        case OPMBARG: {
            TUPLE* src = t->u.instr.src;
            SYM* s;
            if (src->u.h.kind == TK_SYM) {
                s = src->u.sym.u.sym;
                if (!s->def && !(s->kind == SK_TMP && !s->def && (s->fl7 & 8)) && !Wvm_flag)
                    MPAS_SETADDRTAKEN(s);
            }
            break;
        }
        }
        if (!tooMany && nNew >= 0x17b8 - NextPasIndex)
            tooMany = 1;
        for (side = 0; side < 2; side++) {
            for (o = side == 0 ? t->u.instr.dst : t->u.instr.src; o; o = o->u.h.next) {
                unsigned len, num, count;
                long off;
                int nsyms, single;
                u32 size;
                char* shp;
                TUPLE* def;
                if (o->u.h.kind != TK_INDIR)
                    continue;
                o->u.mem.hshVar = 0;
                LEAF_PASVALUE(o) = 0;
                if (tooMany)
                    continue;
                pas = o->u.mem.pas;
                if (pas < firstVal) {
                    // an array PAS: only when the base register has an array-index value number
                    if (pas < FirstArrayPasIndex)
                        continue;
                    if (!((1 << o->u.mem.base->u.h.kind) & TK_SYMREF_MASK))
                        continue;
                    def = o->u.mem.base->u.reg.sym->def;
                    if (!def || !INSTR_AIV(def))
                        continue;
                } else if (o->u.leaf.lflags & 0x80)
                    continue;
                len = 0;
                off = 0;
                nsyms = 0;
                if (!GetShapeAndOffset(o->u.mem.base, shape, &len, &off, &nsyms))
                    continue;
                if (pas < firstVal) {
                    if (len + 2 >= 0x1ff)
                        continue;
                    shape[len++] = 'V';
                    shape[len++] = INSTR_AIV(o->u.mem.base->u.reg.sym->def);
                    nsyms++;
                }
                single = 0;
                shape[len] = 0;
                if (nsyms == 1 && shape[0] == 'S') {
                    char* p;
                    for (p = shape + 1; (isdigit)((u8)*p); p++)
                        ;
                    if (*p == 0)
                        single = 1;
                }
                off += o->u.mem.disp;
                size = TY_SIZE(o->u.h.type);
                shp = 0;
                if (single)
                    num = 0;
                else {
                    // the shape's value number in this PAS, or a new one past the largest
                    if (!vals[pas])
                        num = -1;
                    else {
                        num = 0;
                        for (e = vals[pas]; e; e = e->next) {
                            if (e->shape && !strcmp(e->shape, shape)) {
                                shp = e->shape;
                                num = e->num;
                                break;
                            }
                            if (e->num > num)
                                num = e->num;
                        }
                    }
                    if (!shp) {
                        unsigned n = strlen(shape) + 1;
                        shp = (char*)getmem(7, n);
                        memcpy(shp, shape, n);
                        num++;
                        goto add;
                    }
                }
                count = 0;
                for (e = vals[pas]; e; e = e->next, count++) {
                    if (e->shape == shp && e->off == off && e->size == size) {
                        LEAF_PASVALUE(o) = e;
                        break;
                    }
                }
                if ((int)count >= 0x60)
                    continue;
                if (!e) {
                add:
                    e = (PASVALUE*)getmem(7, sizeof(PASVALUE));
                    nNew++;
                    e->shape = shp;
                    e->num = num;
                    e->size = size;
                    e->off = off;
                    e->next = vals[pas];
                    vals[pas] = e;
                    LEAF_PASVALUE(o) = e;
                }
                if (side == 0)
                    SbvSetBitInl(pas, used);
            }
        }
    }

    // number the values of the PAS indexes some def uses; merge the other PAS indexes with equal points-at sets
    nNew = 0;
    pairs = 0;
    remap = (unsigned*)getmem(7, nPas * 4);
    for (pas = 6; pas < nPas; pas++) {
        FBV* bv;
        PASBVPAIR* m;
        int isPtr, isFP;
        if (!PointsAtSetBvs[pas] || pas == GlobMemSymIndex)
            continue;
        if ((e = vals[pas]) != 0) {
            if (SbvTestBitCInl(used, pas)) {
                for (; e; e = e->next)
                    e->pas = nPas + nNew++;
            } else
                vals[pas] = 0;
        }
        if (pas >= FirstArrayPasIndex && pas < firstVal)
            continue;
        bv = PointsAtSetBvs[pas];
        isPtr = SbvTestBitCInl(PasPtrIndirs, pas) != 0;
        isFP = SbvTestBitCInl(PasFPIndirs, pas) != 0;
        for (m = pairs; m; m = m->next) {
            if (isPtr == (SbvTestBitCInl(PasPtrIndirs, m->pas) != 0)
                && isFP == (SbvTestBitCInl(PasFPIndirs, m->pas) != 0)
                && !SbvTestBitCInl(BvExceptDst, m->pas) && FbvEqualInl(bv, m->bv) && m->fc == 0) {
                if (SbvTestBitCInl(BvExceptDst, pas))
                    break;
                if (m->pas != GlobMemSymIndex) {
                    remap[pas] = m->pas;
                    ItfRenameInParamPasTable(pas, m->pas);
                    PointsAtSets[pas] = 0;
                    PointsAtSetBvs[pas] = 0;
                }
                goto next;
            }
        }
        m = (PASBVPAIR*)getmem(7, sizeof(PASBVPAIR));
        m->bv = bv;
        m->pas = pas;
        m->fc = 0;
        m->next = pairs;
        pairs = m;
    next:;
    }
    SbvFreeInl(used);

    MaxPASIndex = NextPasIndex + nNew - 1;
    if (nNew == 0) {
        NumPASMapElems = 10;
        PASMap = (PASMAPENT*)getmem(0, 10 * sizeof(PASMAPENT));
        MaxGlobalValueNum = FirstValueNumber;
    } else {
        unsigned i = 0;
        NumPASMapElems = nNew + (nNew >> 2);
        PASMap = (PASMAPENT*)getmem(0, NumPASMapElems * sizeof(PASMAPENT));
        MaxGlobalValueNum = FirstValueNumber;
        for (pas = FirstArrayPasIndex; pas < nPas; pas++) {
            if ((e = vals[pas]) != 0) {
                unsigned max = 0;
                for (; e; e = e->next) {
                    PASMAPENT* m = &PASMap[i++];
                    m->pas = remap[pas] ? remap[pas] : pas;
                    m->valnum = MaxGlobalValueNum + e->num + 1;
                    m->offset = e->off;
                    m->size = e->size;
                    if (e->num > max)
                        max = e->num;
                }
                MaxGlobalValueNum += max + 1;
            }
        }
    }

    // second pass: rewrite the PAS indexes and collect the referenced ones
    refd = SbvCreateInl(8);
    seen = SbvCreateInl(7);
    SbvSetBitInl(SSR_PASINDEX(DummyGlobal), refd);
    SbvSetBitInl(SSR_PASINDEX(DummySafeGlobal), refd);
    SbvSetBitInl(SSR_PASINDEX(DummyGlobal), PasReferencedByIndirOrSymset);
    SbvSetBitInl(SSR_PASINDEX(DummySafeGlobal), PasReferencedByIndirOrSymset);
    SbvSetBitInl(SSR_PASINDEX(DummyGlobal), PasReferencedBySym);
    SbvSetBitInl(SSR_PASINDEX(DummySafeGlobal), PasReferencedBySym);
    SbvSetBitInl(SSR_PASINDEX(DummyGlobal), seen);
    SbvSetBitInl(SSR_PASINDEX(DummySafeGlobal), seen);
    initNew = SbvCreateInl(8);
    initDone = SbvCreateInl(8);
    for (t = list; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        INSTR_AIV(t) = 0;
        if (t->u.h.opcode == OPASM)
            ProcessAsmReferencedBySym((TUPLE*)t->u.eh.aux, refd);
        for (side = 0; side < 2; side++) {
            TUPLE* next;
            o = side == 0 ? t->u.instr.dst : t->u.instr.src;
            SbvFreeListInl(seen);
            for (; o; o = next) {
                next = o->u.h.next;
                if ((1 << o->u.h.kind) & 0xe) {
                    SYM* s = o->u.sym.u.sym->base;
                    if (s->kind == SK_GLOBAL || s->kind == SK_GLOBAL8 || (s->fl5 & 2)) {
                        SbvSetBitInl(SSR_PASINDEX(s->ssr), refd);
                        SbvSetBitInl(SSR_PASINDEX(s->ssr), PasReferencedBySym);
                    }
                    if (s->ssr && (s->ssr->flags & 0x80) && (s->fl7 & 0x80)) {
                        // a read-only initialised global: the globals its initializer points at
                        SBVITER32 it;
                        unsigned key;
                        SbvCopy(ItfGetInitValues(s->ssr), initNew);
                        SbvMinus(initDone, initNew);
                        SbvOr(initNew, initDone);
                        for (key = SbvNextEx(initNew, (SBVITER*)&it); key != -1; key = SbvNextExInl(&it)) {
                            SSR* r;
                            FUNC* f = Function;
                            if (Module == s->ssr->module)
                                r = symtablook(f->symtab, key);
                            else {
                                Module = s->ssr->module;
                                r = symtablook(Symtab0, key);
                                Module = f->entry->module;
                            }
                            if (r->sym && SSR_PASINDEX(r)) {
                                SbvSetBitInl(SSR_PASINDEX(r), refd);
                                SbvSetBitInl(SSR_PASINDEX(r), PasReferencedBySym);
                            }
                        }
                    }
                } else if (o->u.h.kind == TK_INDIR) {
                    if (vals[o->u.mem.pas] && LEAF_PASVALUE(o))
                        o->u.mem.pas = LEAF_PASVALUE(o)->pas;
                    else if (remap[o->u.mem.pas])
                        o->u.mem.pas = remap[o->u.mem.pas];
                    pas = o->u.mem.pas;
                    LEAF_PASVALUE(o) = 0;
                    if (pas >= NextPasIndex) {
                        SbvSetBitInl(PASMap[pas - NextPasIndex].pas, refd);
                        SbvSetBitInl(PASMap[pas - NextPasIndex].pas, PasReferencedByIndirOrSymset);
                    }
                    SbvSetBitInl(pas, refd);
                    SbvSetBitInl(pas, PasReferencedByIndirOrSymset);
                } else if (o->u.h.kind == TK_SYMSET) {
                    pas = o->u.set.value;
                    if (remap[pas])
                        o->u.set.value = pas = remap[pas];
                    if (t->u.h.kind != TK_INTRINSIC && SbvTestBitCInl(seen, pas)) {
                        // a second SYMSET of the same PAS on this side
                        (side ? TupRemoveSrc : TupRemoveDst)(t, o);
                        continue;
                    }
                    SbvSetBitInl(pas, seen);
                    SbvSetBitInl(pas, refd);
                    SbvSetBitInl(pas, PasReferencedByIndirOrSymset);
                }
            }
        }
    }
    SbvOr(PasReferencedBySym, PasReferenced);
    SbvOr(PasReferencedByIndirOrSymset, PasReferenced);
    SbvFreeInl(initNew);
    SbvFreeInl(initDone);
    return refd;
}

NOINL
// 10b7c700
// The init values of data symbol ssr: the keys of the data symbols its initializer takes the address of,
// closed over read-only initialised symbols; cached in ItfInitValTable.
SBV* __fastcall ItfGetInitValues(SSR* ssr)
{
    ITFINITVAL* p;
    SBV* vals;
    SSRINIT* n;

    for (p = ItfInitVals[ssr->key & 0xff]; p; p = p->next)
        if (p->ssr == ssr)
            break;
    if (p && p->vals)
        return p->vals;
    vals = ItfInsertInitValueRec(ssr);
    n = SSR_INITLIST(ssr);
    if (n && n->kind == 0 && (n = n->next) != 0) {
        do {
            if (n->kind == 2) {
                SSR* s;
                FUNC* f = Function;
                if (Module == ssr->module)
                    s = symtablook(f->symtab, n->key);
                else {
                    Module = ssr->module;
                    s = symtablook(Symtab0, n->key);
                    Module = f->entry->module;
                }
                if (s->cls == 1 && !SbvTestAndSetBit(s->key, vals) && (s->flags & 0x80) && s->sym
                    && (s->sym->fl7 & 0x80))
                    SbvOr(ItfGetInitValues(s), vals);
            }
        } while ((n = n->next) != 0);
        return vals;
    }
    return vals;
}
INL

// 10b7c800 regs: ssr ebx
SBV* __fastcall ItfInsertInitValueRec(SSR* ssr)
{
    int h = ssr->key & 0xff;
    ITFINITVAL* p = (ITFINITVAL*)getmem(4, sizeof(ITFINITVAL));
    p->ssr = ssr;
    p->vals = SbvCreateInl(4);
    p->next = ItfInitVals[h];
    ItfInitVals[h] = p;
    return p->vals;
}

// 10b7c870 regs: stack (from, to)
// Every parameter PAS set that holds `from` also gets `to`.
void __fastcall ItfRenameInParamPasTable(unsigned from, unsigned to)
{
    int i;
    for (i = 0; i < ItfParamPasTableSz; i++) {
        if (SbvTestBitCInl(ItfParamPasSets[i], from))
            SbvSetBitInl(to, ItfParamPasSets[i]);
    }
}

// 10b7c940 regs: pas eax
u8 __fastcall ItfIndirPasIsPtr(unsigned pas)
{
    return PasPtrIndirTable[ItfGetRealIndexInl(pas)] == 1;
}

// 10b7c970 regs: pas eax
u8 __fastcall ItfIndirPasIsFP(unsigned pas)
{
    return PasFPIndirTable[ItfGetRealIndexInl(pas)] == 1;
}

// 10b7c9a0
// Turns the PasFPIndirs / PasPtrIndirs sets into byte tables by PAS index (FP wins) and frees the sets.
void __fastcall BuildPasTypeTables(void)
{
    SBV* fp;
    u8* ft;
    u8* pt;
    unsigned i;
    ft = (u8*)getmem(0, NextPasIndex);
    PasFPIndirTable = ft;
    pt = (u8*)getmem(0, NextPasIndex);
    PasPtrIndirTable = pt;
    fp = PasFPIndirs;
    for (i = 0; i < NextPasIndex; i++) {
        if (SbvTestBitCInl(fp, i))
            ft[i] = 1;
        else if (SbvTestBitCInl(PasPtrIndirs, i))
            pt[i] = 1;
    }
    if (fp)
        SbvFreeHInl(fp);
    if (PasPtrIndirs)
        SbvFreeHInl(PasPtrIndirs);
}

// 10b7cad0
// Describes the address expression t as a shape string ('S'<def> symbol by its DefInfo index, 'A'<pas> data address, 'C'<n> constant
// factor, then '+', '-', '*' in postfix) appended to shape[*len], and its constant offset in *off.
// Returns 0 when t has no such shape or the string would pass 0x1ff bytes.
int __fastcall GetShapeAndOffset(TUPLE* t, char* shape, unsigned* len, long* off, int* nsyms)
{
    TUPLE* def;
    TUPLE* s1;
    long o1, o2;
    int c1, c2;
    unsigned n;
    char op;
    char buf[50];

    if ((1 << t->u.h.kind) & TK_SYMREF_MASK) {
    def = t->u.reg.sym->def;
    if (!def) {
        SYM* s = t->u.reg.sym;
        if (!(s->fl5 & 8))
            return 0;
        ++*nsyms;
        our_ltoa(buf, 0, SYM_ITFDEFNUM(s), sizeof buf);
        n = strlen(buf);
        if (*len + n + 1 >= 0x1ff)
            return 0;
        shape[*len] = 'S';
        goto append;
    }
    switch (def->u.h.opcode) {
    case OPSUB:
        if (def->u.instr.src->u.h.kind == TK_ICONST)
            return 0;
        break;
    default:
        return 0;
    case OPCONVERT: {
        TY dt = def->u.instr.dst->u.h.type;
        TUPLE* src = def->u.instr.src;
        if ((1 << TY_CLASS(dt)) & 0x1e && (1 << TY_CLASS(src->u.h.type)) & 0x1e
            && TY_SIZE(dt) >= TY_SIZE(src->u.h.type))
            return GetShapeAndOffset(src, shape, len, off, nsyms);
        return 0;
    }
    case OPINTRINSIC:
        if ((unsigned)(def->u.intrin.intrin - 0x6ec) > 1)
            return 0;
        break;
    case OPADD:
    case OPMUL:
        break;
    }
    if (def->u.h.kind == TK_INTRINSIC) {
        o2 = ItfManagedGetObjectFieldOffset(def);
        if (o2 == -1)
            return 0;
        o1 = 0;
        if (!GetShapeAndOffset(def->u.instr.src->u.reg.sym->def->u.instr.src, shape, len, &o1, nsyms))
            return 0;
        c1 = 0;
        c2 = 1;
    } else {
        s1 = def->u.instr.src;
        o1 = 0;
        c1 = s1->u.h.kind == TK_ICONST;
        if (!GetShapeAndOffset(s1, shape, len, &o1, nsyms))
            return 0;
        o2 = 0;
        c2 = s1->u.h.next->u.h.kind == TK_ICONST;
        if (!GetShapeAndOffset(s1->u.h.next, shape, len, &o2, nsyms))
            return 0;
    }
    if (def->u.h.kind == TK_INTRINSIC || def->u.h.opcode == OPADD) {
        *off = o1 + o2;
        if (c1 || c2)
            return 1;
        op = '+';
    } else if (def->u.h.opcode == OPSUB) {
        *off = o1 - o2;
        if (c1 || c2)
            return 1;
        op = '-';
    } else {
        if (c1 || c2) {
            *off = o1 * o2;
            if (!(c1 && c2)) {
                our_ltoa(buf, 0, c1 ? o1 : o2, sizeof buf);
                n = strlen(buf);
                if (*len + n + 1 >= 0x1ff)
                    return 0;
                shape[*len] = 'C';
                ++*len;
                memcpy(shape + *len, buf, n);
                *len += n;
            }
        } else if (o1 || o2)
            return 0;
        op = '*';
    }
    if (*len == 0x1ff)
        return 0;
    shape[(*len)++] = op;
    return 1;
    }
    if (t->u.h.kind == TK_ICONST) {
        *off = (long)t->u.icon.value;
        return 1;
    }
    if (t->u.h.kind != TK_DATAADDR)
        return 0;
    our_ltoa(buf, 0, SSR_PASINDEX(t->u.sym.u.sym->base->ssr), sizeof buf);
    n = strlen(buf);
    if (*len + n + 1 >= 0x1ff)
        return 0;
    shape[*len] = 'A';
append:
    ++*len;
    memcpy(shape + *len, buf, n);
    *len += n;
    return 1;
}

// 10b7ced0 regs: stack (addrTaken, params)
// Numbers the function's locals and parameters from 1 (SYM+0x38, ItfSymNumMap); address-taken ones go into
// addrTaken, parameters into params. Returns the next number.
unsigned __fastcall EnumerateLocalSyms(SBV* addrTaken, SBV* params)
{
    SYMPOOL* pool;
    SYM* s;
    unsigned num = 1;

    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind == SK_FREE)
                continue;
            if (s->kind == SK_AUTO) {
                if (s->fl5 & 2)
                    SbvSetBitInl(num, addrTaken);
            } else if (s->kind == SK_PARAM) {
                if (s->fl5 & 2)
                    SbvSetBitGInl(num, addrTaken);
                else
                    s->fl6 |= 4;
                SbvSetBitInl(num, params);
            } else {
                SYM_ITFNUM(s) = 0;
                continue;
            }
            ItfSetSymNumInl(s, num);
            num++;
        }
    }
    return num;
}

/* interf.obj part f, 0x10b7d080..0x10b7f5d0: setjmp interference (which syms are live across a setjmp and so
 * must be treated as touched by every call that may longjmp back), __asm and EH aliasing, the per-scope __asm
 * points-at sets and the PAS interference lists. */

/* The setjmp passes give every call a number above the syms' itfNums; a reference through memory (TK_INDIR), a
 * call and a setjmp all count as a use of every address-taken sym not yet defined in the block. */
__forceinline static void SjUseAddrTakenInl(SBV* addrTaken, SBV* ref, SBV* use, SBV* def, SBV* tmp)
{
    SbvOr(addrTaken, ref);
    SbvCopy(addrTaken, tmp);
    SbvMinus(def, tmp);
    SbvOr(tmp, use);
}

// 10b7d080 regs: map eax, rest on the stack
// Fills map[itfNum] = SYM and each block's sjRef / sjUse / sjDef sets; returns the blocks that call setjmp
// (innermost list first), each with the call number reached at its end. notLive loses every sym a block defines.
BLOCKLIST* SetjmpGenAndKill(BLOCK* b, unsigned callNum, SBV* addrTaken, SYM** map, SBV* notLive)
{
    SYMPOOL* pool;
    SYM* s;
    SYM* m;
    SBV* tmp;
    BLOCKLIST* list;
    BLOCKLIST* bl;
    SBV* ref;
    SBV* use;
    SBV* def;
    TUPLE* t;
    TUPLE* l;
    unsigned n;
    u16 in;

    for (pool = BESymTab->poolHead; pool; pool = pool->next)
        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE && s->itfNum)
                map[s->itfNum] = s;
    tmp = SbvCreateInl(8);
    list = 0;
    for (; b; b = (BLOCK*)b->n.next) {
        b->sjRef = ref = SbvCreateInl(8);
        b->sjUse = use = SbvCreateInl(8);
        b->sjDef = def = SbvCreateInl(8);
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM) {
                    n = l->u.sym.u.sym->itfNum;
                    if (n) {
                        SbvSetBitInl(n, ref);
                        if (!SbvTestBitCInl(def, n))
                            SbvSetBitInl(n, use);
                    }
                } else if (l->u.h.kind == TK_INDIR)
                    SjUseAddrTakenInl(addrTaken, ref, use, def, tmp);
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM && (s = l->u.sym.u.sym)->itfNum) {
                    for (m = s->base; m; m = m->equivNext) {
                        if (s->offset <= m->offset && s->size + s->offset >= m->size + m->offset) {
                            SbvSetBitInl(m->itfNum, def);
                            SbvClrBitInl(ref, m->itfNum);
                        }
                        SbvClrBitInl(notLive, m->itfNum);
                    }
                    SbvSetBitInl(s->itfNum, ref);
                }
            }
            if (t->u.h.kind == TK_CALL) {
                SbvSetBitInl(callNum, use);
                callNum++;
                SjUseAddrTakenInl(addrTaken, ref, use, def, tmp);
            } else if (t->u.h.kind == TK_INTRINSIC) {
                in = t->u.intrin.intrin;
                if (IS_SETJMP_INTRIN(in) && (!list || list->block != b)) {
                    bl = (BLOCKLIST*)getmem(7, sizeof(BLOCKLIST));
                    bl->block = b;
                    bl->next = list;
                    list = bl;
                }
                SjUseAddrTakenInl(addrTaken, ref, use, def, tmp);
            }
        }
        if (list && list->block == b)
            list->callNum = callNum;
    }
    SbvFreeInl(tmp);
    return list;
}

// 10b7d670 regs: all on the stack
// Walks each setjmp block backwards from its live-out set and records, per setjmp, the syms (and the overlapping
// members of their equivalence classes) live across it.
SETJMPLIST* GetSetjmpLiveness(BLOCKLIST* bl, SBV* addrTaken, unsigned nsyms, SYM** map)
{
    SETJMPLIST* res;
    SETJMPLIST* sj;
    BLOCK* b;
    unsigned callNum;
    SBV* live;
    TUPLE* t;
    TUPLE* l;
    SYM* s;
    SYM* m;
    unsigned n;
    u16 in;

    res = 0;
    for (; bl; bl = bl->next) {
        b = bl->block;
        callNum = bl->callNum;
        live = b->liveOut;
        for (t = b->end; t != b->first; t = t->u.ins.prev) {
            if (!(t->u.h.iflags & 1))
                continue;
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM && (s = l->u.sym.u.sym)->itfNum) {
                    for (m = s->base; m; m = m->equivNext)
                        if (s->offset <= m->offset && s->size + s->offset >= m->size + m->offset)
                            SbvClrBitInl(live, m->itfNum);
                }
            }
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM) {
                    n = l->u.sym.u.sym->itfNum;
                    if (n)
                        SbvSetBitInl(n, live);
                } else if (l->u.h.kind == TK_INDIR)
                    SbvOr(addrTaken, live);
            }
            if (t->u.h.kind == TK_CALL) {
                callNum--;
                SbvSetBitInl(callNum, live);
            } else if (t->u.h.kind == TK_INTRINSIC) {
                in = t->u.intrin.intrin;
                if (IS_SETJMP_INTRIN(in)) {
                    sj = (SETJMPLIST*)getmem(7, sizeof(SETJMPLIST));
                    sj->tup = t;
                    sj->live = SbvCreateFromInl(live);
                    for (n = SbvNext(live); n != (unsigned)-1; n = SbvNextInl(0)) {
                        if (n >= nsyms)
                            break;
                        s = map[n];
                        for (m = s->base; m; m = m->equivNext)
                            if (s == m || (s->offset < m->size + m->offset && m->offset < s->size + s->offset))
                                SbvSetBitInl(m->itfNum, sj->live);
                    }
                    sj->next = res;
                    res = sj;
                }
            } else
                continue;
            SbvOr(addrTaken, live);
        }
    }
    return res;
}

// 10b7da80 regs: all on the stack; unused5 is not passed (LTCG dropped it)
// Walks the blocks forwards: each call that may return to a setjmp (its call number is live there) gets a src
// SYMSET of the syms set so far that are live across such a setjmp; each setjmp gets a dst SYMSET of what is live
// across it. Those syms become address-taken unless notTaken has them. Frees the setjmp pass's block sets.
FUNCINTERF* GetFuncSetjmpInterf(BLOCK* b, SETJMPLIST* sjList, unsigned callNum, SBV* addrTaken, SBV* unused5,
    SYM** map, SBV* notLive)
{
    FUNCINTERF* res;
    FUNCINTERF* fi;
    SETJMPLIST* sj;
    unsigned nsyms;
    SBV* avail;
    SBV* tmp;
    TUPLE* t;
    TUPLE* l;
    SYM* s;
    SYM* m;
    PASNODE* p;
    PASNODE* list;
    unsigned n;
    u16 in;

    res = 0;
    nsyms = callNum;
    for (; b; b = (BLOCK*)b->n.next) {
        avail = b->sjAvail;
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM) {
                    n = l->u.sym.u.sym->itfNum;
                    if (n)
                        SbvSetBitInl(n, avail);
                } else if (l->u.h.kind == TK_INDIR)
                    SbvOr(addrTaken, avail);
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM && (s = l->u.sym.u.sym)->itfNum) {
                    for (m = s->base; m; m = m->equivNext)
                        if (s->offset <= m->offset && s->size + s->offset >= m->size + m->offset)
                            SbvClrBitInl(avail, m->itfNum);
                    SbvSetBitInl(s->itfNum, avail);
                }
            }
            if (t->u.h.kind == TK_CALL) {
                SbvOr(addrTaken, avail);
                tmp = SbvCreateInl(8);
                for (sj = sjList; sj; sj = sj->next)
                    if (SbvTestBitCInl(sj->live, callNum))
                        SbvOr(sj->live, tmp);
                SbvAnd(avail, tmp);
                SbvMinus(notLive, tmp);
                if (tmp->head) {
                    fi = (FUNCINTERF*)getmem(7, sizeof(FUNCINTERF));
                    TupAppendSrcSymSet(t, NextPasIndex);
                    fi->pasIndex = NextPasIndex++;
                    for (n = SbvNext(tmp); n != (unsigned)-1; n = SbvNextInl(0)) {
                        s = map[n]->base;
                        ItfSetAddrTakenInl(s);
                        list = fi->pas;
                        if (s->kind != SK_FUNC && s->kind != SK_LABEL) {
                            for (p = list; p; p = p->next)
                                if (p->sym == s)
                                    break;
                            if (!p) {
                                p = (PASNODE*)getmem(0, sizeof(PASNODE));
                                p->sym = s;
                                p->next = list;
                                list = p;
                            }
                        }
                        fi->pas = list;
                    }
                    fi->next = res;
                    res = fi;
                }
                callNum++;
                SbvFreeInl(tmp);
            } else if (t->u.h.kind == TK_INTRINSIC) {
                SbvOr(addrTaken, avail);
                in = t->u.intrin.intrin;
                if (IS_SETJMP_INTRIN(in)) {
                    for (sj = sjList; sj; sj = sj->next)
                        if (sj->tup == t)
                            break;
                    tmp = SbvCreateInl(sj->live->kind);
                    SbvCopy(sj->live, tmp);
                    SbvOr(avail, tmp);
                    if (tmp->head) {
                        TupAppendDstSymSet(t, NextPasIndex);
                        sj->pasIndex = NextPasIndex++;
                        for (n = SbvNext(tmp); n != (unsigned)-1; n = SbvNextInl(0)) {
                            if (n >= nsyms)
                                break;
                            s = map[n]->base;
                            sj->pas = AddToPasInl(sj->pas, s, 0);
                            if (!SbvTestBitCInl(notLive, s->itfNum))
                                ItfSetAddrTakenInl(s);
                        }
                        SbvFreeListInl(tmp);
                    }
                    *(SBV**)tmp = rgbvFreeList[tmp->kind];
                    rgbvFreeList[tmp->kind] = tmp;
                }
            }
        }
        if (b->sjRef)
            SbvFreeInl(b->sjRef);
        b->sjRef = 0;
        if (b->sjUse)
            SbvFreeInl(b->sjUse);
        b->sjUse = 0;
        if (b->sjDef)
            SbvFreeInl(b->sjDef);
        b->sjDef = 0;
        if (b->sjAvail)
            SbvFreeInl(b->sjAvail);
        b->sjAvail = 0;
        if (b->sj3c)
            SbvFreeInl(b->sj3c);
        b->sj3c = 0;
        if (b->liveIn)
            SbvFreeInl(b->liveIn);
        b->liveIn = 0;
        if (b->liveOut)
            SbvFreeInl(b->liveOut);
        b->liveOut = 0;
    }
    return res;
}

// 10b7e440 regs: fi eax, sj on the stack; nsyms is not passed (LTCG dropped it; the code reads NextSymNum)
// Makes the PointsAtSets / PointsAtSetBvs entries of the setjmp SYMSETs. A call that may longjmp also touches
// whatever unknown (and known) global memory may.
void AddSetjmpPointsAtSets(SETJMPLIST* sj, FUNCINTERF* fi, unsigned nsyms)
{
    unsigned nbits = NextSymNum;
    FBV* bv;
    PASNODE* p;

    for (; fi; fi = fi->next) {
        bv = FbvCreateInl(1, nbits);
        PointsAtSetBvs[fi->pasIndex] = bv;
        for (p = fi->pas; p; p = p->next) {
            FbvSetBitInl(p->sym->itfNum, bv);
            if (!(p->sym->fl5 & 2))
                ItfSetAddrTakenInl(p->sym);
        }
        if (UnknownGlobMemSym->pasBv)
            FbvOrInl(UnknownGlobMemSym->pasBv, bv);
        else
            bv->bits[0] |= 1;
        if (KnownGlobMemSym->pasBv)
            FbvOrInl(KnownGlobMemSym->pasBv, bv);
        fi->pas = AddToPasInl(fi->pas, UnknownGlobMemSym, 0);
        if (KnownGlobMemSym->pasList)
            fi->pas = AddToPasInl(fi->pas, KnownGlobMemSym, 0);
        PointsAtSets[fi->pasIndex] = fi->pas;
    }
    for (; sj; sj = sj->next) {
        PointsAtSets[sj->pasIndex] = sj->pas;
        bv = FbvCreateInl(1, nbits);
        PointsAtSetBvs[sj->pasIndex] = bv;
        for (p = sj->pas; p; p = p->next)
            FbvSetBitInl(p->sym->itfNum, bv);
    }
}

// 10b7e710 regs: all on the stack
// __asm: every global or address-taken sym an __asm block names is referenced by its own PAS index.
void ProcessAsmReferencedBySym(TUPLE* t, SBV* bv)
{
    TUPLE* l;
    SYM* s;
    unsigned n;

    for (; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            if ((1 << l->u.h.kind) & 0xe) {
                s = l->u.sym.u.sym->base;
                if (s->kind == SK_GLOBAL || s->kind == SK_GLOBAL8 || (s->fl5 & 2)) {
                    n = SSR_PASINDEX(s->ssr);
                    SbvSetBitInl(n, bv);
                    SbvSetBitInl(n, PasReferencedBySym);
                }
            }
        }
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            if ((1 << l->u.h.kind) & 0xe) {
                s = l->u.sym.u.sym->base;
                if (s->kind == SK_GLOBAL || s->kind == SK_GLOBAL8 || (s->fl5 & 2)) {
                    n = SSR_PASINDEX(s->ssr);
                    SbvSetBitInl(n, bv);
                    SbvSetBitInl(n, PasReferencedBySym);
                }
            }
        }
    }
}

// 10b7e910 regs: t eax
// __asm: syms read directly get fl6 0x10; syms whose address an __asm block takes, or that it writes, become
// address-taken (taken ones also get fl5 0x04).
void ProcessAsmAliasing(TUPLE* t)
{
    TUPLE* l;
    SYM* s;
    SYM* m;

    for (; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            switch (l->u.h.kind) {
            case TK_SYM:
                for (m = l->u.sym.u.sym->base; m; m = m->equivNext)
                    m->fl6 |= 0x10;
                continue;
            case TK_DATAADDR:
                s = l->u.sym.u.sym;
                break;
            case TK_EA:
                s = l->u.mem.sym;
                break;
            default:
                continue;
            }
            if (s) {
                ItfSetAddrTakenInl(s);
                for (m = s->base; m; m = m->equivNext)
                    m->fl5 |= 4;
            }
        }
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            switch (l->u.h.kind) {
            case TK_SYM:
                s = l->u.sym.u.sym;
                break;
            case TK_INDIR:
                s = l->u.mem.sym;
                break;
            default:
                continue;
            }
            if (s)
                ItfSetAddrTakenInl(s);
        }
    }
}

// ItfSymIsInScopes as LTCG inlined it into ProcessEhAliasing's dst loop
__forceinline static int ItfSymIsInScopesInl(USERSCOPESTACK* sc, SYM* s)
{
    USERSCOPELIST* p;
    if (s->base->ssr)
        for (; sc; sc = sc->next)
            for (p = sc->syms; p; p = p->next)
                if (p->ssr == s->base->ssr)
                    return 1;
    return 0;
}

// The tuples first .. last (exclusive): a TK_LABEL that last was merged into also ends the range
#define RANGE_ENDS_AT_LABEL(t, last, p)                                                                       \
    {                                                                                                         \
        for (p = (t)->u.label.aliases; p; p = p->u.h.next)                                                    \
            if (p == (last))                                                                                  \
                break;                                                                                        \
        if (p == (last))                                                                                      \
            return;                                                                                           \
    }

// 10b7e9f0 regs: first eax, rest on the stack; unused3 is not passed (LTCG dropped it; which int it was is a guess)
// EH: a user variable whose address a try body takes, or that it writes, is address-taken (outside the user
// scopes still open when useScopes); with !noPack its frame slot may not be shared with other scopes.
NOINL
void ProcessEhAliasing(TUPLE* t, TUPLE* last, int unused3, int doSrcs, int noPack, int useScopes)
{
    int toLabel;
    int depth;
    USERSCOPESTACK* scopes;
    USERSCOPESTACK* sc;
    TUPLE* p;
    TUPLE* l;
    SYM* s;
    SYM* m;

    scopes = 0;
    toLabel = last && last->u.h.kind == TK_LABEL ? 1 : 0;
    depth = 0;
    for (; t != last; t = t->u.h.next) {
        if (toLabel && t->u.h.kind == TK_LABEL)
            RANGE_ENDS_AT_LABEL(t, last, p);
        if (useScopes) {
            if (t->u.h.opcode == OPBLKSTART && t->u.ins.x20.operand) {
                depth++;
                sc = (USERSCOPESTACK*)getmem(7, sizeof(USERSCOPESTACK));
                sc->next = scopes;
                sc->syms = (USERSCOPELIST*)t->u.ins.x20.operand;
                scopes = sc;
            } else if (t->u.h.opcode == OPBLKEND && t->u.ins.x20.operand && depth > 0) {
                scopes = scopes->next;
                depth--;
            }
        }
        if (!(t->u.h.iflags & 1))
            continue;
        if (doSrcs) {
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_DATAADDR)
                    s = l->u.sym.u.sym;
                else if (l->u.h.kind == TK_EA)
                    s = l->u.mem.sym;
                else
                    continue;
                if (s && s->kind != SK_TMP && (!useScopes || !ItfSymIsInScopes(scopes, s))) {
                    m = s->base;
                    if (m->ssr && m->ssr->cls != 4) {
                        if (!m->equivNext)
                            s->fl5 |= 2;
                        else
                            for (; m; m = m->equivNext)
                                m->fl5 |= 2;
                    }
                    if (!noPack)
                        SbvSetBitGInl(s->base->key, BvCantPackInScope);
                    for (m = s->base; m; m = m->equivNext)
                        if (!noPack)
                            m->fl6 |= 1;
                }
            }
        }
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_SYM)
                s = l->u.sym.u.sym;
            else if (l->u.h.kind == TK_INDIR)
                s = l->u.mem.sym;
            else
                continue;
            if (s && s->kind != SK_TMP && (!useScopes || !ItfSymIsInScopesInl(scopes, s))) {
                m = s->base;
                if (m->ssr && m->ssr->cls != 4) {
                    if (!m->equivNext)
                        s->fl5 |= 2;
                    else
                        for (; m; m = m->equivNext)
                            m->fl5 |= 2;
                }
            }
        }
    }
}
INL

// 10b7ec50 regs: scopes ecx, s eax
int ItfSymIsInScopes(USERSCOPESTACK* sc, SYM* s)
{
    USERSCOPELIST* p;
    if (s->base->ssr)
        for (; sc; sc = sc->next)
            for (p = sc->syms; p; p = p->next)
                if (p->ssr == s->base->ssr)
                    return 1;
    return 0;
}

// 10b7ec90 regs: f eax
// A naked function's __asm reads its parameters from the frame: they are address-taken and fl6 0x10 / fl5 0x04.
void FlagNakedAsmParams(FUNC* f)
{
    TUPLE* t;
    TUPLE* l;
    SYM* s;
    SYM* m;

    for (t = ((BLOCK*)f->fg->g.first)->first; t->u.h.kind != TK_ENTRY; t = t->u.h.next)
        ;
    for (l = (TUPLE*)t->u.ins.x24.formals; l; l = l->u.h.next) {
        s = l->u.sym.u.sym;
        if (s) {
            ItfSetAddrTakenInl(s);
            for (m = s->base; m; m = m->equivNext) {
                m->fl6 |= 0x10;
                m->fl5 |= 4;
            }
        }
    }
}

// 10b7ed00 regs: all on the stack
// Collects what the tuples first .. last (exclusive) read (ai->pas) and write (ai->defs); with goingGlobal, every
// sym read is passed to ProcessOprGoingGlobal as a fresh leaf.
void BuildTupleListPointsAtSets(TUPLE* t, TUPLE* last, SBV* goingGlobal, int doDsts, int doSrcs, ASMINFO* ai)
{
    int toLabel;
    TUPLE* p;
    TUPLE* l;
    SYM* s;

    toLabel = last && last->u.h.kind == TK_LABEL ? 1 : 0;
    for (; t != last; t = t->u.h.next) {
        if (toLabel && t->u.h.kind == TK_LABEL)
            RANGE_ENDS_AT_LABEL(t, last, p);
        if (!(t->u.h.iflags & 1))
            continue;
        if (doSrcs) {
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                switch (l->u.h.kind) {
                case TK_SYM:
                case TK_DATAADDR:
                    s = l->u.sym.u.sym;
                    break;
                case TK_EA:
                case TK_INDIR:
                    s = l->u.mem.sym;
                    break;
                default:
                    continue;
                }
                if (s && s->kind != SK_TMP) {
                    ai->pas = AddToPasInl(ai->pas, s->base, 0);
                    if (goingGlobal)
                        ProcessOprGoingGlobal(TupMakeSymInl(SymExtractOpcode[s->kind], l->u.h.type, s), goingGlobal);
                }
            }
        }
        if (doDsts) {
            if (t->u.h.kind == TK_CALL)
                AdjustAsmInfoForCall(t, ai);
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                switch (l->u.h.kind) {
                case TK_SYM:
                    s = l->u.sym.u.sym;
                    break;
                case TK_INDIR:
                    s = l->u.mem.sym;
                    break;
                default:
                    continue;
                }
                if (s && s->kind != SK_TMP)
                    ai->defs = AddToPasInl(ai->defs, s->base, 0);
            }
        }
    }
}

// 10b7ef20 regs: all on the stack
// A call inside an __asm / EH range: with whole-program information for a defined callee, the known globals it
// writes join ai->defs; otherwise the range calls something unknown (flags bit 0).
void AdjustAsmInfoForCall(TUPLE* call, ASMINFO* ai)
{
    TUPLE* target;
    SSR_FUNC* f;
    CGNODE* cg;
    SBV* bv;
    PASNODE* p;

    if (!BottomOpt) {
        ai->flags |= 1;
        return;
    }
    target = call->u.instr.src;
    if (target->u.h.kind == TK_CODEADDR)
        f = (SSR_FUNC*)target->u.sym.u.ssr;
    else if (!((1 << target->u.h.kind) & 0x1e) || !(f = (SSR_FUNC*)target->u.sym.u.sym->base->ssr)
             || !(f->attr & 0x400))
        goto unknown;
    if (f && f->cls == 4 && (f->attr & 0x4000) && (f->flags50 & SSRF_TAKEN) && (cg = ItfGetCgNodeInl(f)) != 0
        && (cg->wpa70 >> 2 & 1)) {
        cg = ItfGetCgNodeInl(f);
        if (!CG_MODTREE(cg))
            return;
        bv = SbvCreate(7);
        cg = ItfGetCgNodeInl(f);
        SsrTreePopulateBvSyms(cg ? CG_MODTREE(cg) : 0, bv);
        for (p = KnownGlobMemSym->pasList; p; p = p->next)
            if (SbvTestBit(bv, p->sym->ssr->key))
                ai->defs = AddToPas(ai->defs, p->sym, 0);
        SbvFree(bv);
        return;
    }
unknown:
    ai->flags |= 1;
}

// 10b7f0b0 regs: eh eax, rest on the stack
// An EH instruction that runs a funclet asynchronously: it reads and writes the scope's PAS, and the funclet body
// gets an ASMINFO summary (pushed on ItfAsmInfoList) whose PAS it reads.
void SetAsynchronousEhPas(TUPLE* t, SBV* goingGlobal, EH_INFO* eh, SCOPESTACK ss)
{
    ASMINFO* ai;
    FUNC* f;

    TupAppendSrcSymSet(t, ss.pas);
    TupAppendDstSymSet(t, ss.pas);
    if (eh && eh->func) {
        ai = (ASMINFO*)getmem(7, sizeof(ASMINFO));
        f = eh->func;
        BuildTupleListPointsAtSets(((BLOCK*)f->fg->g.first)->first, 0, goingGlobal, 0, 1, ai);
        if (GEH_rec)
            ai->pas = AddToPas(ai->pas, GEH_rec->stateSym, 0);
        TupAppendSrcSymSet(t, NextPasIndex);
        ai->pasIndex = NextPasIndex++;
        ai->scopeSym = ss.f4;
        ai->next = ItfAsmInfoList;
        ItfAsmInfoList = ai;
    }
}

// 10b7f160 regs: bv on the stack; nextPas / maxPas are not passed (LTCG dropped them; the code reads the globals)
// PASLists[i]: every referenced PAS index i may interfere with (i itself first), for i in 1 .. MaxPASIndex.
// Indexes below NextPasIndex count only when they have a points-at set; two array-element indexes
// [FirstArrayPasIndex, FirstValueNumber) are never paired.
void BuildPASLists(SBV* bv, unsigned nextPas, unsigned maxPas)
{
    unsigned next = NextPasIndex;
    unsigned max = MaxPASIndex;
    unsigned i;
    unsigned j;
    PASNODE* p;

    NumPASListsElems = (max >> 2) + 1 + max;
    PASLists = (PASNODE**)getmem(0, NumPASListsElems * 4);
    for (i = 1; i <= max; i++) {
        if (!SbvTestBitCInl(bv, i) || (i < next && !PointsAtSetBvs[i]))
            continue;
        p = (PASNODE*)getmem(0, sizeof(PASNODE));
        p->sym = (SYM*)i;
        p->next = PASLists[i];
        PASLists[i] = p;
        for (j = i + 1; j <= max; j++) {
            if ((j >= next || PointsAtSetBvs[j])
                && (i >= FirstValueNumber || i < FirstArrayPasIndex || j >= FirstValueNumber || j < FirstArrayPasIndex)
                && SbvTestBitCInl(bv, j) && ItfPasInterf(i, j)) {
                p = (PASNODE*)getmem(0, sizeof(PASNODE));
                p->sym = (SYM*)j;
                p->next = PASLists[i];
                PASLists[i] = p;
                p = (PASNODE*)getmem(0, sizeof(PASNODE));
                p->sym = (SYM*)i;
                p->next = PASLists[j];
                PASLists[j] = p;
            }
        }
    }
}

// 10b7f320 regs: s edx, bv esi, size eax, off on the stack
// A dereference of size bytes at s: sets the itfNums of the members of s's class it may touch (all of them from
// s on when the offset is unknown).
void SetDerefSymBits(SYM* s, FBV* bv, int size, int off)
{
    int o;
    int end;
    SYM* m;

    if (off < 0 || s->offset < 0) {
        for (; s; s = s->equivNext)
            FbvSetBitInl(s->itfNum, bv);
    } else if (!size) {
        FbvSetBitInl(s->itfNum, bv);
    } else {
        o = s->offset;
        end = o + size;
        for (m = s->base->equivNext; m; m = m->equivNext)
            if (m->offset >= o && m->offset < end)
                FbvSetBitInl(m->itfNum, bv);
    }
}

// 10b7f3e0 regs: f eax
// Removes the user-scope pragmas; the address-taken syms a scope declares join SetSymList's points-at list.
void MergeAliasedSyms(FUNC* f)
{
    TUPLE* t;
    TUPLE* next;
    USERSCOPELIST* p;
    PASNODE* n;
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = next) {
        next = t->u.h.next;
        if (t->u.h.kind != TK_PRAGMA)
            continue;
        if (t->u.h.opcode == OPBLKSTART) {
            for (p = (USERSCOPELIST*)t->u.ins.x20.operand; p; p = p->next) {
                if (p->ssr->sym && (p->ssr->sym->fl5 & 2)) {
                    n = (PASNODE*)getmem(0, sizeof(PASNODE));
                    n->sym = p->ssr->sym;
                    n->next = SetSymList->pasList;
                    SetSymList->pasList = n;
                }
            }
            t->u.ins.prev->u.h.next = t->u.h.next;
        } else if (t->u.h.opcode == OPBLKEND)
            t->u.ins.prev->u.h.next = next;
        else
            continue;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
    }
}

// 10b7f480 regs: s eax
// The PAS index of a compiler temporary's class: an existing temp PAS that holds it, else the next temp PAS in
// round-robin order, which gets it added.
unsigned ItfAddPasForTmpVar(SYM* s)
{
    SYM* b = s->base;
    unsigned i;
    unsigned pas;
    unsigned num;
    unsigned first = FirstTmpvarPasIndex;
    unsigned next = NextPasIndex;

    for (i = first; i < next; i++)
        if (ItfIsMemberOfPas(b, i))
            return i;
    pas = CurTmpvarPasIndex;
    if (pas >= next) {
        pas = first;
        num = FirstTmpvarSymNum;
    } else
        num = CurTmpvarSymNum;
    CurTmpvarPasIndex = pas + 1;
    CurTmpvarSymNum = num + 1;
    PointsAtSets[pas] = AddToPasInl(PointsAtSets[pas], b, 0);
    if (!PointsAtSetBvs[pas])
        PointsAtSetBvs[pas] = FbvCreateInl(1, NextSymNum);
    FbvSetBitInl(num, PointsAtSetBvs[pas]);
    return pas;
}

// interf.obj part g: 0x10b7f5d0 .. 0x10b83030 (ItfSummarizeFuncInterf .. ItfBuildNoAliasCallInterf)

// 10b7f5d0 regs: all stack
// Summarizes the function's memory behaviour for its callers (whole-program optimization, kept in its call-graph
// node; ItfBuildCallInterf reads it back):
//   - per pointer parameter (bit 0 = the struct-return pointer when there is one): may it be written through
//     (CG_PARAMDEREFDST), read through (CG_PARAMDEREFSRC), returned (CG_PARAMRETURNED); ItfParamPasTable[bit]
//     gets the PAS indexes the parameter may point at;
//   - whether any instruction writes or reads memory outside the parameters' PAS sets (CGNODE.flags, wpa70).
// [defLo, defHi) is the DefInfo range of the function's definitions (ComputeReachingDefs).
void __fastcall ItfSummarizeFuncInterf(FUNC* f, unsigned defLo, unsigned defHi)
{
    TUPLE* entryTup;            // [esp+0x2c]
    TUPLE* p;                   // [esp+0x34] formal parameter leaf
    TUPLE* t;
    TUPLE* l;
    SSR_FUNC* entry;            // [esp+0x14]
    SYM* b;                     // [esp+0x30] the parameter's base SYM
    ITFSYM* info;
    SBV* defs;                  // [esp+0x24] the parameter's definitions
    SBV* bvParamPas;            // [esp+0x1c] PAS indexes reachable from the parameters
    SBV* bvThisPas;             // [esp+0x20] WVM: PAS indexes reachable from the this pointer
    PASRDLIST* rd;
    SBVITER32 it;               // [esp+0x44]
    unsigned hasRet;            // [esp+0x28] FUNC_RETVAR exists (takes bit 0)
    unsigned nParams, nPtrParams;
    unsigned bit;               // [esp+0x18]
    unsigned def, d, i, pas;
    int isWvmMethod;            // [esp+0x38]
    int isThis;                 // [esp+0x28] the parameter is the WVM this pointer
    int derefDst;               // [esp+0x3c]
    int derefSrc;
    int writesUnknown, writesUnknownAlias, readsUnknown, readsUnknownAlias;
    u32 classTok;               // [esp+0x40]
    u32 memberAttr;             // [esp+0x3c]
    CGNODE* cg;
    u32 bt;

    for (entryTup = ((BLOCK*)f->fg->g.first)->first; entryTup->u.h.kind != TK_ENTRY; entryTup = entryTup->u.h.next)
        ;
    if (f->retSym && FUNC_RETVAR(f))
        hasRet = 1;
    else
        hasRet = 0;

    // count the parameters and the pointer parameters among them
    nParams = hasRet;
    nPtrParams = hasRet;
    for (p = (TUPLE*)entryTup->u.ins.x24.formals; p; p = p->u.h.next) {
        bt = p->u.sym.u.sym->base->ssr->attr & 0x1f;
        if (bt == 3 || bt == 4 || bt == 0xc)
            nPtrParams++;
        nParams++;
    }

    // the call-graph node's parameter sets
    entry = f->entry;
    cg = ItfWpaNode(entry);
    if (cg)
        CG_PARAMDEREFDST(cg) = SbvCreateInl(4);
    if (cg)
        CG_PARAMDEREFSRC(cg) = SbvCreateInl(4);
    if (cg)
        CG_PARAMRETURNED(cg) = SbvCreateInl(4);
    bvParamPas = SbvCreateInl(8);
    if (Wvm_flag) {
        if (entry && entry->cls == 4 && (entry->attr2 & 1))
            isWvmMethod = 1;
        else
            isWvmMethod = 0;
        bvThisPas = SbvCreateInl(8);
    }
    ItfParamPasTableSz = nParams;
    ItfParamPasTable = (void**)getmem(0, nParams * 4);
    for (i = 0; (int)i < ItfParamPasTableSz; i++)
        ItfParamPasSets[i] = SbvCreateInl(0);

    if (nPtrParams) {
        // the struct-return pointer: points only at what the caller passed, written, read and returned
        if (hasRet) {
            for (rd = SYM_ITF(FUNC_RETVAR(f))->rdList; rd; rd = rd->next) {
                SbvSetBitInl(rd->pas, bvParamPas);
                pas = ItfGetRealIndexInl(rd->pas);
                SbvSetBitInl(pas, ItfParamPasSets[0]);
            }
            SbvSetBit0Inl(CG_PARAMDEREFDST(cg));
            SbvSetBit0Inl(CG_PARAMRETURNED(cg));
            SbvSetBit0Inl(CG_PARAMDEREFSRC(cg));
        }

        bit = hasRet;
        for (p = (TUPLE*)entryTup->u.ins.x24.formals; p; p = p->u.h.next, bit++) {
            b = p->u.sym.u.sym->base;
            bt = b->ssr->attr & 0x1f;
            if (bt != 3 && bt != 4 && bt != 0xc)
                continue;
            // WVM: is this the method's this pointer (the first formal)?
            if (Wvm_flag && isWvmMethod && f->entry && f->entry->cls == 4 && (f->entry->attr2 & 1))
                isThis = ((TUPLE*)entryTup->u.ins.x24.formals)->u.sym.u.sym->base == b->base;
            else
                isThis = 0;

            if ((f->entry->flags & 0x400) || (b->fl5 & 2) || b->base->equivNext) {
                // address taken or aliased by equivalence: assume the worst
                SbvSetBitInl(bit, CG_PARAMDEREFDST(cg));
                SbvSetBitInl(bit, CG_PARAMDEREFSRC(cg));
                continue;
            }

            // the definition that holds the incoming value: the dummy entry def, or for a restrict pointer its
            // second def
            info = SYM_ITF(b);
            def = info->dummyDef;
            if (ItfIsRestrictInl(b)) {
                SbvNext(info->defs);
                d = SbvNextInl(0);
                if (d != (unsigned)-1)
                    def = d;
            }
            if (SbvTestBitCInl(BvReturnDefs, def))
                SbvSetBitInl(bit, CG_PARAMRETURNED(cg));
            derefDst = 0;
            if (SbvTestBitCInl(BvDstDeref, def)) {
                SbvSetBitInl(bit, CG_PARAMDEREFDST(cg));
                derefDst = 1;
            }
            derefSrc = 0;
            if (SbvTestBitCInl(BvSrcDeref, def)) {
                SbvSetBitInl(bit, CG_PARAMDEREFSRC(cg));
                derefSrc = 1;
            }

            // a parameter going global (ItfFlagParamsGoingGlobal) may be written and read through by anyone;
            // so may one whose value flows into another definition of the function
            defs = info->defs;
            cg = ItfWpaNode(entry);
            if (cg && CG_PARAMSNOTGLOBAL(cg) && SbvTestBitCInl(CG_PARAMSNOTGLOBAL(cg), bit)) {
                if (!(derefDst && derefSrc)) {
                    for (i = defLo; i < defHi; i++) {
                        if (DefInfo[i].srcDefs && SbvAnyCommon(DefInfo[i].srcDefs, defs)
                            && !SbvTestBitCInl(defs, i)) {
                            SbvSetBitInl(bit, CG_PARAMDEREFDST(cg));
                            SbvSetBitInl(bit, CG_PARAMDEREFSRC(cg));
                            break;
                        }
                    }
                }
            } else {
                SbvSetBitInl(bit, CG_PARAMDEREFDST(cg));
                SbvSetBitInl(bit, CG_PARAMDEREFSRC(cg));
            }

            // the parameter's PAS sets count as the caller's only when every redefinition is p = p + x
            for (d = SbvNextEx(defs, (SBVITER*)&it); d != (unsigned)-1; d = SbvNextExInl(&it)) {
                TUPLE* dt = DefInfo[d].def;
                TUPLE* src;
                TUPLE* add;
                if (!dt || INSTR_B1D(dt))
                    continue;
                if (dt->u.h.opcode != OPASSIGN)
                    goto nextParam;
                src = dt->u.instr.src;
                if (!((1 << src->u.h.kind) & TK_SYMREF_MASK))
                    goto nextParam;
                add = src->u.sym.u.sym->def;
                if (!add || add->u.h.opcode != OPADD)
                    goto nextParam;
                src = add->u.instr.src;
                if (src->u.h.kind != TK_SYM || src->u.sym.u.sym != b)
                    goto nextParam;
            }
            if (defs) {
                for (rd = info->rdList; rd; rd = rd->next) {
                    SbvSetBitInl(rd->pas, bvParamPas);
                    if (Wvm_flag && isThis)
                        SbvSetBitInl(rd->pas, bvThisPas);
                    pas = ItfGetRealIndexInl(rd->pas);
                    SbvSetBitInl(pas, ItfParamPasSets[bit]);
                }
                // the generic temporary stands for derefs whose reaching defs include the parameter's
                if (GenericTmpSym) {
                    for (rd = SYM_ITF(GenericTmpSym)->rdList; rd; rd = rd->next) {
                        if (SbvAnyCommon(defs, rd->defs))
                            SbvSetBitInl(rd->pas, bvParamPas);
                        if (Wvm_flag && isThis)
                            SbvSetBitInl(rd->pas, bvThisPas);
                        pas = ItfGetRealIndexInl(rd->pas);
                        SbvSetBitInl(pas, ItfParamPasSets[bit]);
                    }
                }
            }
        nextParam:;
        }
    }
    ItfComputeConservativeAggregatePasIndices(bvParamPas);

    // WVM: a method's writes through this; static methods write unknown memory
    writesUnknown = 0;
    readsUnknown = 0;
    writesUnknownAlias = 0;
    readsUnknownAlias = 0;
    if (Wvm_flag) {
        u32 tok = f->entry->fa0;
        void** mdi;
        if ((tok & 0xff000000) == 0x04000000 || (tok & 0xff000000) == 0x06000000) {
            mdi = MODULE_MDIMPORT(Module);
            MD_GETMEMBERPROPS(mdi)(mdi, tok, &classTok, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        } else {
            mdi = MODULE_MDIMPORT(Module);
            MD_GETMEMBERREFPROPS(mdi)(mdi, tok, &classTok, 0, 0, 0, 0, 0);
        }
        if (isWvmMethod) {
            MDTYPEENT* te;
            for (te = MODULE_MDTYPES(Module)[classTok % 1000]; te && te->token != classTok; te = te->next)
                ;
            if (te->flags & 1)
                writesUnknown = 1;
            else
                ItfCheckForDeadStorable(f, bvThisPas);
        }
        memberAttr = 0;
        mdi = MODULE_MDIMPORT(Module);
        MD_GETMEMBERPROPS(mdi)(mdi, tok, 0, 0, 0, 0, &memberAttr, 0, 0, 0, 0, 0, 0, 0);
        if ((memberAttr & 0x10) && (classTok & 0xffffff))
            writesUnknown = 1;
    }

    // scan every instruction's memory operands
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.ins.line)
            LineNumber = t->u.ins.line + f->baseLine;
        if (t->u.h.opcode == OPASSUME) {
            do
                t = t->u.h.next;
            while (t->u.h.opcode != OPASSUME);
            continue;
        }
        if (t->u.h.kind == TK_CALL) {
            // a recursive call adds nothing
            SSR* callee;
            l = t->u.instr.src;
            if (l->u.h.kind == TK_CODEADDR)
                callee = l->u.sym.u.ssr;
            else if (((1 << l->u.h.kind) & 0x1e) && (callee = l->u.sym.u.sym->base->ssr) != 0
                     && (callee->attr & 0x400))
                ;
            else
                callee = 0;
            if (callee == (SSR*)entry || (PogoFlag == 1 && callee && callee == (SSR*)SSRF_ORIGENTRY(entry)))
                continue;
        }
        if (!INSTR_B1C(t) && !(writesUnknownAlias && writesUnknown)) {
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_INDIR) {
                    if (l->u.leaf.lflags & 0x40)
                        writesUnknown = 1;
                    ItfSummarizePasRef(l->u.mem.pas, bvParamPas, &writesUnknown, &writesUnknownAlias);
                } else if (l->u.h.kind == TK_SYMSET)
                    ItfSummarizePasRef(l->u.set.value, bvParamPas, &writesUnknown, &writesUnknownAlias);
                else if (l->u.h.kind == TK_SYM && (l->u.leaf.lflags & 0x40))
                    writesUnknown = 1;
            }
        }
        if (!INSTR_B1D(t) && !(readsUnknownAlias && readsUnknown)) {
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_INDIR) {
                    if (l->u.leaf.lflags & 0x40)
                        writesUnknownAlias = 1;     // sic: a volatile read counts as an unknown-alias write
                    ItfSummarizePasRef(l->u.mem.pas, bvParamPas, &readsUnknown, &readsUnknownAlias);
                } else if (l->u.h.kind == TK_SYMSET)
                    ItfSummarizePasRef(l->u.set.value, bvParamPas, &readsUnknown, &readsUnknownAlias);
                else if (l->u.h.kind == TK_SYM && (l->u.leaf.lflags & 0x40))
                    writesUnknownAlias = 1;
            }
        }
    }
    SbvFreeInl(bvParamPas);
    if (Wvm_flag && bvThisPas)
        SbvFreeInl(bvThisPas);

    // record the summary
    cg = ItfWpaNode(entry);
    if (cg)
        cg->wpa[0] = 0;
    if (cg)
        cg->wpa[1] = 0;
    if (writesUnknown || writesUnknownAlias) {
        if (cg)
            cg->flags &= ~CGF_NOUNKNOWNWRITES;
    } else if (cg)
        cg->flags |= CGF_NOUNKNOWNWRITES;
    if (!readsUnknown && !readsUnknownAlias) {
        if (cg)
            cg->flags |= CGF_NOUNKNOWNREADS;
    } else if (cg)
        cg->flags &= ~CGF_NOUNKNOWNREADS;
    if (writesUnknown) {
        if (cg)
            CG_WPA70_BYTE(cg) &= ~1;
    } else if (cg)
        CG_WPA70_BYTE(cg) |= 1;
    if (!readsUnknown) {
        if (cg)
            CG_WPA70_BYTE(cg) |= 2;
    } else if (cg)
        CG_WPA70_BYTE(cg) &= ~2;
    LineOffset = 0;
}

// 10b80e20 regs: f eax, bvLive stack
// Sets the function SSR's "no dead-storable side effects" bit (attr2 bit 2) when no instruction of the function
// stores where a caller could see it: calls only to itself or to callees with no dead-store side effects, and
// stores only to tracked PAS indexes that are in bvLive and not unknown-aliased, never to globals or volatiles.
void __fastcall ItfCheckForDeadStorable(FUNC* f, SBV* bvLive)
{
    int conserv2, conserv1;     // ItfCheckConservAggregatePasIndex results ([esp+0x14], [esp+0x10])
    SSR_FUNC* entry = f->entry;
    TUPLE* t;
    TUPLE* l;
    unsigned pas;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.h.opcode == OPASSUME) {
            // skip the assumption bracket up to its closing OPASSUME
            do
                t = t->u.h.next;
            while (t->u.h.opcode != OPASSUME);
            continue;
        }
        if (t->u.h.kind == TK_CALL) {
            SSR* callee;
            l = t->u.instr.src;
            if (l->u.h.kind == TK_CODEADDR)
                callee = l->u.sym.u.ssr;
            else {
                if (!((1 << l->u.h.kind) & 0x1e))
                    return;
                callee = l->u.sym.u.sym->base->ssr;
                if (!callee || !(callee->attr & 0x400))
                    return;
            }
            if (!callee)
                return;
            if (callee != (SSR*)entry && TupQuerySideEffectForDeadStore(t))
                return;
            continue;
        }
        if ((u8)t->u.ins.seqno)
            continue;
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_INDIR) {
                if (l->u.leaf.lflags & 0x40)
                    return;
                pas = l->u.mem.pas;
                goto checkPas;
            } else if (l->u.h.kind == TK_SYMSET) {
                pas = l->u.set.value;
            checkPas:
                // a store through a PAS index: only tracked, live, known-alias indexes are harmless
                if (pas < FirstArrayPasIndex)
                    return;
                if (pas >= FirstValueNumber) {
                    if (BvAggregatePasIndices && SbvTestBit(BvAggregatePasIndices, pas)) {
                        ItfCheckConservAggregatePasIndex(pas, &conserv1, &conserv2);
                        if (conserv1 || conserv2)
                            return;
                    } else if (!SbvTestBit(bvLive, pas) || SbvTestBit(BvUnknownAliasPas, pas))
                        return;
                }
            } else if (l->u.h.kind == TK_SYM) {
                SYM* sym;
                if (l->u.leaf.lflags & 0x40)
                    return;
                sym = l->u.sym.u.sym;
                if (sym->kind == SK_GLOBAL || sym->kind == SK_GLOBAL8)
                    return;
            }
        }
    }
    SSRF_ATTR2_BYTE(entry) |= 4;
}

// 10b80fb0 regs: all stack
// Second, bottom-up interference pass (after ItfSummarizeFuncInterf ran for every function): folds in what the
// callees (already compiled, so summarized) write and read, collects the global SSRs the function writes and
// reads into the call-graph node's trees, narrows the parameter deref sets to parameters whose PAS sets are
// really touched, and drops the symbol-set operands of recursive calls when the function has no memory effect
// beyond its parameters.
void __fastcall ItfFuncInterf2(FUNC* f)
{
    SSR_FUNC* entry;            // [esp+0x24]
    SSR_FUNC* callee;           // [esp+0x5c]
    CGNODE* cg;
    TUPLE* t;                   // [esp+0x34]
    TUPLE* l;
    TUPLE* next;
    PASNODE* n;
    AGGRPAS* a;
    ITFCALLLIST* recCalls;      // [esp+0x68] the function's recursive calls
    ITFCALLLIST* rc;
    SBV* dstPas;                // [esp+0x48] PAS indexes written
    SBV* srcPas;                // [esp+0x4c] PAS indexes read
    SBV* dstSyms;               // [esp+0x38] keys of dstTree
    SBV* srcSyms;               // [esp+0x3c] keys of srcTree
    SBV* userDstSyms;           // [esp+0x40]
    SBV* userSrcSyms;           // [esp+0x44]
    SBV* derefs;                // [esp+0x34]
    void* dstTree;              // [esp+0x20] c2-created globals written (CG_DSTTREE)
    void* srcTree;              // [esp+0x10] ... read (CG_SRCTREE)
    void* userDstTree;          // [esp+0x1c] user globals written (CG_USERDSTTREE)
    void* userSrcTree;          // [esp+0x30] ... read (CG_USERSRCTREE)
    SBVITER32 it;               // [esp+0x6c]
    unsigned pas, real, i;
    int pogoSafe;               // [esp+0x50] PGO: every callee is known and itself pogo-safe
    int writesUnknown;          // [esp+0x14] ~wpa70 bit 0
    int readsUnknown;           // [esp+0x18] ~wpa70 bit 1
    int writesAny;              // [esp+0x54] ~CGF_NOUNKNOWNWRITES
    int readsAny;               // [esp+0x58] ~CGF_NOUNKNOWNREADS
    int userDstExact;           // [esp+0x28] wpa70 bit 2
    int userSrcExact;           // [esp+0x2c] wpa70 bit 3
    u8 k;

    if (!FItfCalledSummarize)
        return;
    entry = f->entry;
    if ((entry->flags & 0x1000) || (f->flags & 0x140000))
        pogoSafe = 0;
    else
        pogoSafe = 1;

    // start from the function's own summary
    writesUnknown = (ItfWpaNode(entry) ? CG_WPA70_BYTE(ItfWpaNode(entry)) & 1 : 0) == 0;
    readsUnknown = (ItfWpaNode(entry) ? (CG_WPA70_BYTE(ItfWpaNode(entry)) >> 1) & 1 : 0) == 0;
    writesAny = (ItfWpaNode(entry) ? ItfWpaNode(entry)->flags & CGF_NOUNKNOWNWRITES : 0) == 0;
    readsAny = (ItfWpaNode(entry) ? (ItfWpaNode(entry)->flags >> 1) & 1 : 0) == 0;
    dstTree = ItfWpaNode(entry) ? CG_DSTTREE(ItfWpaNode(entry)) : 0;
    srcTree = ItfWpaNode(entry) ? CG_SRCTREE(ItfWpaNode(entry)) : 0;
    userDstExact = 1;
    userSrcExact = 1;
    userDstTree = 0;
    userSrcTree = 0;
    dstPas = SbvCreateInl(7);
    srcPas = SbvCreateInl(7);
    dstSyms = SbvCreateInl(7);
    srcSyms = SbvCreateInl(7);
    SsrTreePopulateBvSyms(dstTree, dstSyms);
    SsrTreePopulateBvSyms(srcTree, srcSyms);
    userDstSyms = SbvCreateInl(7);
    userSrcSyms = SbvCreateInl(7);

    recCalls = 0;
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.ins.line) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (t->u.h.opcode == OPASSUME) {
            do
                t = t->u.h.next;
            while (t->u.h.opcode != OPASSUME);
            continue;
        }

        // inline asm, a throw, or an intrinsic with side effects: unknown memory effects
        if (t->u.h.opcode == OPASM || t->u.h.opcode == OPCORTHROW
            || (t->u.h.kind == TK_INTRINSIC && t->u.intrin.intrin != 0x97 && t->u.intrin.intrin != 0xad
                && t->u.intrin.intrin != 0xac && t->u.intrin.intrin != 0x96
                && TupQuerySideEffectHelper(t, 1))) {
            writesUnknown = 1;
            readsUnknown = 1;
        }

        // calls: fold in the callee's summary
        if (t->u.h.kind == TK_CALL) {
            l = t->u.instr.src;
            if (l->u.h.kind == TK_CODEADDR)
                callee = (SSR_FUNC*)l->u.sym.u.ssr;
            else if (((1 << l->u.h.kind) & 0x1e) && (callee = (SSR_FUNC*)l->u.sym.u.sym->base->ssr) != 0
                     && (callee->attr & 0x400))
                ;
            else
                callee = 0;
            if (callee == entry)
                goto recursive;
            if (PogoFlag == 1) {
                if (!callee)
                    goto unknownCallee;
                if (callee == SSRF_ORIGENTRY(entry))
                    goto recursive;
            }
            if (callee && (callee->attr & 0x4000) && (callee->flags50 & SSRF_TAKEN)) {
                // a compiled callee: its summary is final
                cg = ItfWpaNode(callee);
                if (!(cg && (CG_WPA70_BYTE(cg) & 4)))
                    userDstExact = 0;
                if (!(cg && (CG_WPA70_BYTE(cg) & 8)))
                    userSrcExact = 0;
                if (!(cg && (cg->flags & CGF_NOUNKNOWNWRITES)))
                    writesAny = 1;
                if (!(cg && (cg->flags & CGF_NOUNKNOWNREADS)))
                    readsAny = 1;
                if (!writesUnknown && cg && CG_DSTTREE(cg))
                    dstTree = SsrTreeAddTreeToTree(dstTree, dstSyms, CG_DSTTREE(cg), 4);
                if (!readsUnknown && cg && CG_SRCTREE(cg))
                    srcTree = SsrTreeAddTreeToTree(srcTree, srcSyms, CG_SRCTREE(cg), 4);
                if (userDstExact && cg && CG_USERDSTTREE(cg))
                    userDstTree = SsrTreeAddTreeToTree(userDstTree, userDstSyms, CG_USERDSTTREE(cg), 4);
                if (userSrcExact && cg && CG_USERSRCTREE(cg))
                    userSrcTree = SsrTreeAddTreeToTree(userSrcTree, userSrcSyms, CG_USERSRCTREE(cg), 4);
                if (callee->flags50 & 0x20000) {
                    writesUnknown = 1;
                    readsUnknown = 1;
                }
            } else {
            unknownCallee:
                readsUnknown = 1;
                writesUnknown = 1;
                userDstExact = 0;
                userSrcExact = 0;
            }
        } else if (t->u.h.opcode == OPASM
                   || (t->u.h.kind == TK_INTRINSIC && (IntrinDesc[t->u.intrin.intrin][0] & 0x200000))) {
            userDstExact = 0;
            userSrcExact = 0;
            userDstTree = 0;
            userSrcTree = 0;
        }

        // PGO: the function stays pogo-safe while every call goes to a pogo-safe function with a body
        if (PogoFlag == 1 && pogoSafe) {
            if (t->u.h.kind == TK_CALL) {
                if (!callee || !(callee->attr & 0x4000) || !(SSRF_FLAGSB0(callee) & 0x200))
                    pogoSafe = 0;
            } else if (t->u.h.kind == TK_INTRINSIC && t->u.intrin.intrin == 0xdb)
                pogoSafe = 0;
        }

        // memory written: PAS indexes, and the globals in their points-at sets
        if (!writesAny || !writesUnknown || userDstExact) {
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                k = l->u.h.kind;
                if (k == TK_INDIR || k == TK_SYMSET) {
                    pas = k == TK_INDIR ? l->u.mem.pas : l->u.set.value;
                    real = ItfGetRealIndexInl(pas);
                    SbvSetBitGInl(real, dstPas);
                    if (BvAggregatePasIndices && SbvTestBit(BvAggregatePasIndices, real)) {
                        for (a = (AGGRPAS*)AggregatePasIndices; a; a = a->next) {
                            if (a->pas == real) {
                                if (a->members)
                                    SbvOr(a->members, dstPas);
                                break;
                            }
                        }
                    }
                    if (userDstExact || !writesUnknown) {
                        for (n = PointsAtSets[ItfGetRealIndexInl(pas)]; n; n = n->next) {
                            if (n->sym->kind == SK_GLOBAL || n->sym->kind == SK_GLOBAL8) {
                                SSR* g = n->sym->ssr;
                                if (!(g->flags & 0x2000) && KnownGlobMemSym->pasList) {
                                    if (userDstExact)
                                        userDstTree = SsrTreeAddSymToTree(userDstTree, userDstSyms, g, 4);
                                } else if (!writesUnknown)
                                    dstTree = SsrTreeAddSymToTree(dstTree, dstSyms, g, 4);
                            }
                        }
                    }
                } else if (k == TK_SYM) {
                    SYM* s = l->u.sym.u.sym;
                    if ((s->kind == SK_GLOBAL || s->kind == SK_GLOBAL8) && s->base->ssr) {
                        SSR* g = s->base->ssr;
                        if (!(g->flags & 0x2000) && KnownGlobMemSym->pasList) {
                            if (userDstExact)
                                userDstTree = SsrTreeAddSymToTree(userDstTree, userDstSyms, g, 4);
                        } else if (!writesUnknown)
                            dstTree = SsrTreeAddSymToTree(dstTree, dstSyms, g, 4);
                    }
                }
            }
        }

        // memory read: the same for the sources
        if (!readsAny || !readsUnknown || userSrcExact) {
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                k = l->u.h.kind;
                if (k == TK_INDIR || k == TK_SYMSET) {
                    pas = k == TK_INDIR ? l->u.mem.pas : l->u.set.value;
                    real = ItfGetRealIndexInl(pas);
                    SbvSetBitInl(real, srcPas);
                    if (BvAggregatePasIndices && SbvTestBitCInl(BvAggregatePasIndices, real)) {
                        for (a = (AGGRPAS*)AggregatePasIndices; a; a = a->next) {
                            if (a->pas == real) {
                                if (a->members)
                                    SbvOr(a->members, srcPas);
                                break;
                            }
                        }
                    }
                    if (userSrcExact || !readsUnknown) {
                        for (n = PointsAtSets[ItfGetRealIndexInl(pas)]; n; n = n->next) {
                            if (n->sym->kind == SK_GLOBAL || n->sym->kind == SK_GLOBAL8) {
                                SSR* g = n->sym->ssr;
                                if (!(g->flags & 0x2000) && KnownGlobMemSym->pasList) {
                                    if (userSrcExact)
                                        userSrcTree = SsrTreeAddSymToTree(userSrcTree, userSrcSyms, g, 4);
                                } else if (!readsUnknown)
                                    srcTree = SsrTreeAddSymToTree(srcTree, srcSyms, g, 4);
                            }
                        }
                    }
                } else if (k == TK_SYM) {
                    SYM* s = l->u.sym.u.sym;
                    if (s->kind == SK_GLOBAL || (s->kind == SK_GLOBAL8 && s->base->ssr)) {
                        SSR* g = s->base->ssr;
                        if (!(g->flags & 0x2000) && KnownGlobMemSym->pasList) {
                            if (userSrcExact)
                                userSrcTree = SsrTreeAddSymToTree(userSrcTree, userSrcSyms, g, 4);
                        } else if (!readsUnknown)
                            srcTree = SsrTreeAddSymToTree(srcTree, srcSyms, g, 4);
                    }
                }
            }
        }
        continue;

    recursive:
        // a recursive call: its symbol-set operands may go away below
        rc = (ITFCALLLIST*)getmem(7, 8);
        rc->call = t;
        rc->next = recCalls;
        recCalls = rc;
    }
    if (PogoFlag == 1 && pogoSafe)
        SSRF_FLAGSB0(entry) |= 0x200;

    // store the summary
    dstTree = SsrTreeCompressTree(dstTree, dstSyms, 4);
    srcTree = SsrTreeCompressTree(srcTree, srcSyms, 4);
    userDstTree = SsrTreeCompressTree(userDstTree, userDstSyms, 4);
    userSrcTree = SsrTreeCompressTree(userSrcTree, userSrcSyms, 4);
    if (BottomOpt) {
        if (ItfWpaNode(entry))
            CG_DSTTREE(ItfWpaNode(entry)) = writesUnknown ? 0 : dstTree;
        if (ItfWpaNode(entry))
            CG_SRCTREE(ItfWpaNode(entry)) = readsUnknown ? 0 : srcTree;
        if (ItfWpaNode(entry))
            CG_USERDSTTREE(ItfWpaNode(entry)) = userDstExact ? userDstTree : 0;
        if (ItfWpaNode(entry))
            CG_USERSRCTREE(ItfWpaNode(entry)) = userSrcExact ? userSrcTree : 0;
    }
    if (writesUnknown || dstTree || writesAny || userDstTree) {
        if (ItfWpaNode(entry))
            ItfWpaNode(entry)->flags &= ~CGF_NOUNKNOWNWRITES;
    } else if (ItfWpaNode(entry))
        ItfWpaNode(entry)->flags |= CGF_NOUNKNOWNWRITES;
    if (readsUnknown || srcTree || readsAny || userSrcTree) {
        if (ItfWpaNode(entry))
            ItfWpaNode(entry)->flags &= ~CGF_NOUNKNOWNREADS;
    } else if (ItfWpaNode(entry))
        ItfWpaNode(entry)->flags |= CGF_NOUNKNOWNREADS;
    if (writesUnknown) {
        if (ItfWpaNode(entry))
            CG_WPA70_BYTE(ItfWpaNode(entry)) &= ~1;
    } else if (ItfWpaNode(entry))
        CG_WPA70_BYTE(ItfWpaNode(entry)) |= 1;
    if (readsUnknown) {
        if (ItfWpaNode(entry))
            CG_WPA70_BYTE(ItfWpaNode(entry)) &= ~2;
    } else if (ItfWpaNode(entry))
        CG_WPA70_BYTE(ItfWpaNode(entry)) |= 2;
    if (userDstExact) {
        if (ItfWpaNode(entry))
            CG_WPA70_BYTE(ItfWpaNode(entry)) |= 4;
    } else if (ItfWpaNode(entry))
        CG_WPA70_BYTE(ItfWpaNode(entry)) &= ~4;
    if (userSrcExact) {
        if (ItfWpaNode(entry))
            CG_WPA70_BYTE(ItfWpaNode(entry)) |= 8;
    } else if (ItfWpaNode(entry))
        CG_WPA70_BYTE(ItfWpaNode(entry)) &= ~8;

    // a parameter is written / read through only if its PAS set meets the memory written / read
    if (!writesUnknown && !writesAny) {
        derefs = ItfWpaNode(entry) ? CG_PARAMDEREFDST(ItfWpaNode(entry)) : 0;
        for (i = SbvNextEx(derefs, (SBVITER*)&it); i != (unsigned)-1; i = SbvNextExInl(&it))
            if (!SbvAnyCommon(ItfParamPasSets[i], dstPas))
                SbvClrBit(derefs, i);
    }
    if (!readsUnknown && !readsAny) {
        derefs = ItfWpaNode(entry) ? CG_PARAMDEREFSRC(ItfWpaNode(entry)) : 0;
        for (i = SbvNextEx(derefs, (SBVITER*)&it); i != (unsigned)-1; i = SbvNextExInl(&it))
            if (!SbvAnyCommon(ItfParamPasSets[i], srcPas))
                SbvClrBitInl(derefs, i);
    }
    SbvFreeInl(dstPas);
    SbvFreeInl(srcPas);
    for (i = 0; (int)i < ItfParamPasTableSz; i++)
        if (ItfParamPasSets[i])
            SbvFreeInl(ItfParamPasSets[i]);

    // no memory written (read) at all: recursive calls need no destination (source) symbol sets
    if (!writesUnknown && !writesAny && !dstTree && !CG_PARAMDEREFDST(ItfWpaNode(entry))->head && !userDstTree) {
        for (rc = recCalls; rc; rc = rc->next) {
            for (l = rc->call->u.instr.dst; l; l = next) {
                next = l->u.h.next;
                if (l->u.h.kind == TK_SYMSET)
                    TupRemoveDst(rc->call, l);
            }
        }
    }
    if (!readsUnknown && !readsAny && !srcTree && !CG_PARAMDEREFSRC(ItfWpaNode(entry))->head && !userSrcTree) {
        for (; recCalls; recCalls = recCalls->next) {
            for (l = recCalls->call->u.instr.src; l; l = next) {
                next = l->u.h.next;
                if (l->u.h.kind == TK_SYMSET)
                    TupRemoveSrc(recCalls->call, l);
            }
        }
    }
    SbvFreeInl(dstSyms);
    SbvFreeInl(srcSyms);
    SbvFreeInl(userDstSyms);
    SbvFreeInl(userSrcSyms);
    LineOffset = 0;
}

// 10b82720
void __fastcall ItfFinalCleanup(void)
{
    if (PasReferenced)
        SbvFreeHInl(PasReferenced);
    PasReferenced = 0;
    if (PasReferencedBySym)
        SbvFreeHInl(PasReferencedBySym);
    PasReferencedBySym = 0;
    if (PasReferencedByIndirOrSymset)
        SbvFreeHInl(PasReferencedByIndirOrSymset);
    PasReferencedByIndirOrSymset = 0;
}

// 10b827b0 regs: all stack
// Records in the call-graph node which parameters (bit 0: the hidden struct-return parameter, then one bit per
// formal) do not escape: a pointer parameter is "going global" when one of its reaching definitions in
// [defLo, defHi) flows somewhere global (DEFINFO.goesGlobal). goesGlobal is first propagated backwards along
// srcDefs from the defs feeding the return value (BvReturnDefs) and from every def already going global.
void __fastcall ItfFlagParamsGoingGlobal(FUNC* f, unsigned defLo, unsigned defHi)
{
    TUPLE* entryTup;
    TUPLE* p;
    SBV* work;
    SBV* next;
    SBV* result;
    SBVITER32 it;   // inner walk over DefInfo[i].srcDefs ([esp+0x18])
    SBVITER32 itw;  // outer walk over work ([esp+0x24])
    unsigned i, j, bit;
    int changed;

    for (entryTup = ((BLOCK*)f->fg->g.first)->first; entryTup->u.h.kind != TK_ENTRY; entryTup = entryTup->u.h.next)
        ;
    for (p = (TUPLE*)entryTup->u.ins.x24.formals; p; p = p->u.h.next)
        if (ItfParamIsTracked(p->u.sym.u.sym))
            break;
    if (!p) {
        // no tracked pointer parameter: only the struct-return bit can be recorded
        if (!f->retSym)
            return;
        result = SbvCreateInl(4);
        SbvSetBit0Inl(result);
        ItfRecordParamsGoingGlobal(f, result);
        return;
    }

    // defs feeding the return value reach the caller
    do {
        changed = 0;
        for (i = defLo; i < defHi; i++)
            if (SbvTestBitCInl(BvReturnDefs, i) && DefInfo[i].srcDefs)
                changed |= (unsigned char)SbvOrWithChange(DefInfo[i].srcDefs, BvReturnDefs);
    } while (changed);

    // everything feeding a def that goes global goes global too
    work = SbvCreateInl(8);
    for (i = defLo; i < defHi; i++) {
        if (DefInfo[i].goesGlobal && DefInfo[i].srcDefs) {
            for (j = SbvNextEx(DefInfo[i].srcDefs, (SBVITER*)&it); j != (unsigned)-1; j = SbvNextExInl(&it)) {
                if (!DefInfo[j].goesGlobal) {
                    SbvSetBitInl(j, work);
                    DefInfo[j].goesGlobal = 1;
                }
            }
        }
    }
    next = SbvCreateInl(8);
    while (work->head) {
        SbvFreeListInl(next);
        for (i = SbvNextEx(work, (SBVITER*)&itw); i != (unsigned)-1; i = SbvNextExInl(&itw)) {
            if (DefInfo[i].srcDefs) {
                for (j = SbvNextEx(DefInfo[i].srcDefs, (SBVITER*)&it); j != (unsigned)-1; j = SbvNextExInl(&it)) {
                    if (!DefInfo[j].goesGlobal) {
                        SbvSetBitInl(j, next);
                        DefInfo[j].goesGlobal = 1;
                    }
                }
            }
        }
        SbvCopy(next, work);
    }
    SbvFreeInl(work);
    SbvFreeInl(next);

    result = SbvCreateInl(4);
    if (!f->retSym)
        bit = 0;
    else {
        bit = 1;
        SbvSetBit0Inl(result);
    }
    for (p = (TUPLE*)entryTup->u.ins.x24.formals; p; p = p->u.h.next, bit++)
        if (ItfParamIsTracked(p->u.sym.u.sym))
            SbvSetBitInl(bit, result);
    ItfRecordParamsGoingGlobal(f, result);
}

// 10b82f90 regs: call ebx, rest stack
// Interference of a call to a function known not to alias its pointer arguments: each pointer-typed argument
// symbol whose single def loads an address contributes that address's PAS (a global's own index, or the
// points-at set of a pointer) as both a destination and a source symbol set; then the call's own PAS.
void __fastcall ItfBuildNoAliasCallInterf(TUPLE* call, SBV* bv, unsigned pas, BLOCK* blk)
{
    TUPLE* l;
    for (l = call->u.instr.src; l; l = l->u.h.next) {
        if ((1 << l->u.h.kind) & TK_SYMREF_MASK) {
            SYM* s = l->u.sym.u.sym;
            TUPLE* def = s->def;
            if (def && (s->fl7 & 0x20)) {
                TUPLE* src = def->u.instr.src;
                unsigned argPas;
                if (src->u.h.kind == TK_DATAADDR)
                    argPas = SSR_PASINDEX(src->u.sym.u.sym->base->ssr);
                else if (src->u.h.kind == TK_SYM || src->u.h.kind == TK_REG)
                    argPas = IndirPasAux(src->u.sym.u.sym, bv, pas, blk, 0);
                else
                    argPas = pas;
                TupAppendDstSymSet(call, argPas);
                TupAppendSrcSymSet(call, argPas);
            }
        }
    }
    TupAppendDstSymSet(call, pas);
    TupAppendSrcSymSet(call, pas);
}

// interf.obj part h: 0x10b83030 .. 0x10b85e10 (call interference, inline assumptions, managed field offsets,
// dummy global defs, restrict user vars, the CSE value table, aggregate PAS indices). Status: ph.md.

// PAS of a call target / argument source leaf: the SSR's own index for a data address, IndirPasAux for a
// register or symbol, else worst
__forceinline static unsigned ItfLeafPasInl(TUPLE* l, SBV* bv, unsigned worst, BLOCK* blk)
{
    if (l->u.h.kind == TK_DATAADDR)
        return SSR_PASINDEX(l->u.sym.u.sym->base->ssr);
    if (l->u.h.kind == TK_SYM || l->u.h.kind == TK_REG)
        return IndirPasAux(l->u.sym.u.sym, bv, worst, blk, 0);
    return worst;
}

// whole-program fields of a callee's call-graph node, 0 when there is none (tested at every use, as c2 does)
#define ITF_CG(s)           (((SSR_FUNC*)(s))->cg)
#define ITF_CGIS(s)         ((SSR_FUNC*)(s) == ITF_CG(s)->entry \
                             || (PogoMasterFlag == 1 && SSRF_ORIGENTRY((SSR_FUNC*)(s)) == ITF_CG(s)->entry))
#define ITF_CGGET(s, f)     (BottomOpt && ITF_CG(s) && ITF_CGIS(s) ? (f) : 0)
#define ITF_CGBIT(s, n)     (BottomOpt && ITF_CG(s) && ITF_CGIS(s) && (CG_WPA70_BYTE(ITF_CG(s)) >> (n) & 1))

// 10b83030 (the SYM* parameter is unused: LTCG dropped it, ret 0x10)
void ItfBuildCallInterf(TUPLE* t, SBV* bv, unsigned n, SYM* unused, BLOCK* blk)
{
    TUPLE* args;
    SSR* callee;
    TUPLE* a;
    TUPLE* d;
    int haveSummary;
    int varargs = 0;
    int nfixed = 0;
    int pos;
    int srcAll, dstAll;
    SBV* srcBv;
    SBV* dstBv;
    SSRTREE* srcTree;
    SSRTREE* dstTree;
    SSRTREE* srcTree2;
    SSRTREE* dstTree2;
    int srcPart, dstPart;
    unsigned char apos;

    args = t->u.instr.src;
    if (t->u.h.kind == TK_INTRINSIC) {
        a = args->u.h.next->u.h.next;
        callee = a->u.reg.sym->def->u.instr.src->u.sym.u.ssr;
        args = a->u.h.next;
    } else
        callee = ItfCallTargetSsrInl(t);
    if (ItfIsSummarizedCalleeInl(callee) && ITF_CG(callee) && ITF_CGIS(callee)
        && CG_PARAMDEREFSRC(ITF_CG(callee))) {
        haveSummary = 1;
        varargs = callee->flags >> 6 & 1;
        if (varargs)
            nfixed = MscNumFormalParameters(callee) - 1;
    } else
        haveSummary = 0;

    if ((!callee && t->u.instr.src->u.h.kind == TK_SYM && (t->u.instr.src->u.sym.u.sym->fl7 & 0x20))
        || t->u.instr.src->u.h.opcode == OPLOCAL || t->u.instr.src->u.h.opcode == OPLOCALSCALED)
        TupAppendSrcSymSet(t, ItfLeafPasInl(t->u.instr.src, bv, n, blk));

    if (!haveSummary) {
        if (WpaTupIsNoAliasCall(t)) {
            ItfBuildNoAliasCallInterf(t, bv, n, blk);
            return;
        }
        goto allArgs;
    }
    if (!ITF_CGGET(callee, CG_PARAMSNOTGLOBAL(ITF_CG(callee))))
        goto allArgs;
    pos = 0;
    for (a = args; a; a = a->u.h.next)
        if (ItfArgDefInl(a)) {
            pos = MscGetFirstFormalParameterPos(callee);
            break;
        }
    if (t->u.h.kind == TK_INTRINSIC) {
        ProcessOprGoingGlobal(t->u.instr.src->u.reg.sym->def->u.instr.src, bv);
        ProcessOprGoingGlobal(t->u.instr.src->u.h.next->u.reg.sym->def->u.instr.src, bv);
    }
    for (a = args; a; a = a->u.h.next) {
        if (!(d = ItfArgDefInl(a)))
            continue;
        if ((varargs && pos >= nfixed)
            || !SbvTestBit(ITF_CGGET(callee, CG_PARAMSNOTGLOBAL(ITF_CG(callee))), pos)
            || (t->u.instr.dst && SbvTestBit(ITF_CGGET(callee, CG_PARAMRETURNED(ITF_CG(callee))), pos)))
            ProcessOprGoingGlobal(d->u.instr.src, bv);
        pos++;
    }
    goto summary;
allArgs:
    for (a = t->u.instr.src; a; a = a->u.h.next)
        if ((d = ItfArgDefInl(a)) != 0)
            ProcessOprGoingGlobal(d->u.instr.src, bv);
summary:
    if (haveSummary) {
        dstAll = ITF_CGBIT(callee, 0);
        srcAll = ITF_CGBIT(callee, 1);
        if (BottomOpt) {
            srcBv = ITF_CG(callee) && ITF_CGIS(callee) ? CG_PARAMDEREFSRC(ITF_CG(callee)) : 0;
            dstBv = ITF_CG(callee) && ITF_CGIS(callee) ? CG_PARAMDEREFDST(ITF_CG(callee)) : 0;
            srcTree = ITF_CG(callee) && ITF_CGIS(callee) ? CG_SRCTREE(ITF_CG(callee)) : 0;
            dstTree = ITF_CG(callee) && ITF_CGIS(callee) ? CG_DSTTREE(ITF_CG(callee)) : 0;
            dstPart = ITF_CG(callee) && ITF_CGIS(callee) ? CG_WPA70_BYTE(ITF_CG(callee)) >> 2 & 1 : 0;
        } else {
            srcBv = 0;
            dstBv = 0;
            srcTree = 0;
            dstTree = 0;
            dstPart = 0;
        }
        if (Function->flags & 0x100) {
            srcPart = 0;
            srcTree2 = 0;
        } else {
            srcPart = ITF_CGBIT(callee, 3);
            srcTree2 = ITF_CGGET(callee, CG_USERSRCTREE(ITF_CG(callee)));
        }
        dstTree2 = ITF_CGGET(callee, CG_USERDSTTREE(ITF_CG(callee)));
        if (varargs) {
            pos = 0;
            for (a = args; a; a = a->u.h.next) {
                if (!ItfArgDefInl(a))
                    continue;
                if (pos >= nfixed && (a->u.reg.sym->fl7 & 0x20)) {
                    if (srcBv)
                        SbvSetBitGInl(pos, srcBv);
                    if (dstBv)
                        SbvSetBitGInl(pos, dstBv);
                }
                pos++;
            }
        }
    } else {
        dstAll = 0;
        srcAll = 0;
        srcBv = SbvCreateInl(8);
        apos = 0;
        for (a = t->u.instr.src->u.h.next; a; a = a->u.h.next) {
            if (!ItfArgDefInl(a))
                continue;
            if (a->u.reg.sym->fl7 & 0x20)
                SbvSetBitGInl(apos, srcBv);
            apos++;
        }
        dstBv = srcBv;
        srcTree = 0;
        dstTree = 0;
        dstPart = 0;
        srcPart = 0;
        srcTree2 = 0;
        dstTree2 = 0;
    }
    WhichSide = 2;
    ItfBuildOneSideCallInterf(srcAll, TupAppendSrcSymSet, t, callee, args, n, srcBv, bv, n, blk, srcTree,
                              srcPart == 0, srcTree2);
    WhichSide = 1;
    ItfBuildOneSideCallInterf(dstAll, TupAppendDstSymSet, t, callee, args, n, dstBv, bv, n, blk, dstTree,
                              dstPart == 0, dstTree2);
    WhichSide = 3;
    ItfAddRestrictUserVarDerefSideEffect(t, bv, n, blk);
    if (!haveSummary && srcBv)
        SbvFreeInl(srcBv);
}

// 10b838e0 regs: args eax, callee ecx, the rest on the stack
void ItfBuildOneSideCallInterf(int all, TUPLE* (__fastcall* append)(TUPLE*, unsigned), TUPLE* t, SSR* callee,
                               TUPLE* args, unsigned pas, SBV* argBv, SBV* bv, unsigned n, BLOCK* blk,
                               SSRTREE* tree, int noSafe, SSRTREE* safeTree)
{
    TUPLE* a;
    TUPLE* d;
    unsigned pos = 0;
    PASNODE* p;

    for (a = args; a; a = a->u.h.next)
        if (ItfArgDefInl(a)) {
            pos = Wvm_flag && callee && IMetaIsConstructor((char*)*(unsigned*)((char*)callee + 8) + 0x2dc,
                                                            *(void**)((char*)*(unsigned*)((char*)callee + 0x4c) + 0x10)) != 0
                ? 1 : 0;
            break;
        }
    if (!all) {
        append(t, pas);
        for (a = args; a; a = a->u.h.next) {
            if (!(d = ItfArgDefInl(a)))
                continue;
            if (argBv && SbvTestBit(argBv, pos))
                append(t, ItfLeafPasInl(d->u.instr.src, bv, n, blk));
            pos++;
        }
    } else {
        if (tree && !ItfAppendPasFromSsrTree(tree, UnknownGlobMemSym, t, append))
            append(t, SSR_PASINDEX(DummyGlobal));
        for (a = args; a; a = a->u.h.next) {
            if (!(d = ItfArgDefInl(a)))
                continue;
            if (SbvTestBitInl(argBv, pos))
                append(t, ItfLeafPasInl(d->u.instr.src, bv, n, blk));
            pos++;
        }
    }
    if (noSafe) {
        if (KnownGlobMemSym->pasList)
            append(t, KnownGlobMemSymIndex);
        return;
    }
    if (!safeTree)
        return;
    for (p = KnownGlobMemSym->pasList; p; p = p->next)
        if (!SsrTreeFindSymInTreeInl(safeTree, p->sym->ssr))
            break;
    if (!p && KnownGlobMemSym->pasList)
        append(t, KnownGlobMemSymIndex);
    else if (!ItfAppendPasFromSsrTree(safeTree, KnownGlobMemSym, t, append))
        append(t, SSR_PASINDEX(DummySafeGlobal));
}

// 10b83c30 regs: tree eax, the rest on the stack. Appends the PAS of every member of sym's points-at list whose
// SSR is in the tree; 1 if any was.
int ItfAppendPasFromSsrTree(SSRTREE* tree, SYM* sym, TUPLE* t, TUPLE* (__fastcall* append)(TUPLE*, unsigned))
{
    int found = 0;
    SBV* keys = SbvCreateInl(7);
    SSRTREELIST* l;
    PASNODE* p;
    SSR* s;

    if (tree) {
        if (tree->syms)
            SbvOr(tree->syms, keys);
        for (l = tree->kids; l; l = l->next)
            SsrTreePopulateBvSyms(l->tree, keys);
    }
    for (p = sym->pasList; p; p = p->next) {
        s = p->sym->ssr;
        if (SbvTestBitInl(keys, s->key)) {
            found = 1;
            append(t, SSR_PASINDEX(s));
        }
    }
    SbvFreeHInl(keys);
    return found;
}

// 10b83d20 regs: t eax. The user variable an OPMBARG's third operand copies, else 0.
SYM* ItfCheckForMBarg(TUPLE* t)
{
    TUPLE* l = t->u.instr.src;
    TUPLE* d;
    SYM* s;

    if (!l || !l->u.h.next)
        return 0;
    _ReadWriteBarrier();
    l = l->u.h.next->u.h.next;
    if (!l)
        return 0;
    if (!((1 << l->u.h.kind) & 6) || !(d = l->u.reg.sym->def) || d->u.h.opcode != OPMBARG)
        return 0;
    if (d->u.instr.src->u.h.kind != TK_SYM)
        return 0;
    s = d->u.instr.src->u.sym.u.sym;
    if (s->kind == SK_TMP)
        return 0;
    return s->base;
}

// TupMakeExcept (tuple.obj 10bf4b10) inlined, with TupAlloc fully inlined as in the original's 0x10b83d70
__forceinline static TUPLE* TupMakeExceptInl(unsigned opcode, TY ty)
{
    TUPLE* t = TupSizeFreeList[0x34];
    if (t) {
        TupSizeFreeList[0x34] = t->u.h.next;
    } else if ((t = TupSizeFreeList[0x38]) != 0) {
        TupSizeFreeList[0x38] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, 0x34);
        goto made;
    }
    memset(t, 0, 0x34);
made:
    t->u.h.kind = TK_EHINSTR;
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.ins.line = (u16)LineOffset;
    return t;
}

// 10b83d70 regs: f eax. Moves each OPASSUME's expression tree in front of it, behind a new OPASSUME marker.
void ItfInlineAssumptions(FUNC* f)
{
    TUPLE* t;
    TUPLE* e;
    TUPLE* p;
    TUPLE* n;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (t->u.h.opcode != OPASSUME)
            continue;
        e = 0;
        for (p = t->u.eh.aux; p; p = p->u.h.next)
            e = p;
        for (; e; e = e->u.ins.prev)
            if (e->u.h.opcode == OPASSUMEEXPR)
                break;
        n = TupMakeExceptInl(OPASSUME, 0x1004);
        TupInsertBeforeInl(t, n);
        SduMoveTreeBefore(t, e);
    }
}

// 10b83e60 regs: stack. Moves the expression trees back into the OPASSUME aux lists; drops empty OPASSUMEs.
// Try: build the mark with TupAlloc(TK_EHINSTR) directly (no TupSizeFreeList/memset path).
void ItfOutlineAssumptions(FUNC* f)
{
    TUPLE* mark;
    TUPLE* end;
    TUPLE* t;
    TUPLE* nx;
    TUPLE* prev;
    TUPLE* last;

    mark = TupAlloc(TK_EHINSTR);
    mark->u.h.iflags |= 1;
    mark->u.h.opcode = OPILLEGAL;
    mark->u.h.type = 0x1004;
    mark->u.ins.line = (u16)LineOffset;
    end = ((BLOCK*)f->fg->g.last)->end;
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = nx) {
        nx = t->u.h.next;
        if (t->u.h.opcode != OPASSUME)
            continue;
        if (!t->u.eh.aux) {
            t->u.ins.prev->u.h.next = nx;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
            continue;
        }
        prev = t->u.ins.prev;
        for (last = t->u.eh.aux; last->u.h.next; last = last->u.h.next)
            ;
        last->u.h.next = mark;
        mark->u.ins.prev = last;
        SduMoveTreeBefore(mark, prev);
        if (mark->u.ins.prev)
            mark->u.ins.prev->u.h.next = mark->u.h.next;
        if (mark->u.h.next)
            mark->u.h.next->u.ins.prev = mark->u.ins.prev;
        mark->u.ins.prev = 0;
        mark->u.h.next = 0;
    }
    TupFree(mark);
}

// 10b83f60 regs: stack
void ItfManagedStoreObjectFieldOffset(TUPLE* t)
{
    int cls, token;
    MODULE* m;

    if (ItfManagedParseObjectField(t, &cls, &token, &m) && IMetaIsSafeLayout(&m->metaView, cls))
        ItfManagedAddObjectFieldOffset(cls, token);
}

// 10b83fb0 regs: t ecx, the rest on the stack. Intrinsics 0x6ec/0x6ed whose third operand is the address of a
// managed field: its class, token and module.
int ItfManagedParseObjectField(TUPLE* t, int* cls, int* token, MODULE** mod)
{
    TUPLE* a;
    SSR* s;

    if ((unsigned)(t->u.intrin.intrin - 0x6ec) > 1)
        return 0;
    a = t->u.instr.src->u.h.next->u.reg.sym->def->u.instr.src;
    if (a->u.h.kind != TK_DATAADDR && a->u.h.kind != TK_SYM)
        return 0;
    if (!a->u.sym.u.sym->base->ssr)
        return 0;
    s = a->u.sym.u.sym->ssr;
    if (s->cls != 1 || !(s->flags & 0x200000))
        return 0;
    {
        int tok;
        MODULE* md;
        tok = *(int*)((char*)s + 0x47);
        *token = tok;
        md = s->module;
        *mod = md;
        *cls = IMetaGetClassFromMember(tok, &md->metaView);
    }
    return 1;
}

// 10b84030 regs: cls ebx, token edi. Gives a field the next offset of its class (8 apart), once.
void ItfManagedAddObjectFieldOffset(int cls, int token)
{
    long off = -1;
    MGDFIELD* p;

    for (p = MgdFieldList; p; p = p->next)
        if (p->cls == cls) {
            if (off == -1)
                off = p->offset;
            if (p->token == token)
                return;
        }
    off = off == -1 ? 0 : off + 8;
    p = (MGDFIELD*)getmem(7, 0x10);
    p->next = MgdFieldList;
    p->token = token;
    p->cls = cls;
    p->offset = off;
    MgdFieldList = p;
}

// 10b84090 regs: stack
long ItfManagedGetObjectFieldOffset(TUPLE* t)
{
    MODULE* m;
    int cls, token;
    MGDFIELD* p;

    if (ItfManagedParseObjectField(t, &cls, &token, &m))
        for (p = MgdFieldList; p; p = p->next)
            if (p->cls == cls && p->token == token)
                return p->offset;
    return -1;
}

// 10b840f0
int IsUsedUnaliasedGlobal(SSR* s)
{
    PASNODE* p;

    if (s)
        for (p = UsedUnaliasedGlobalList; p; p = p->next)
            if (s == p->sym->ssr)
                return 1;
    return 0;
}

// TupMakeIndir (tuple.obj 10bf1f70) inlined (TupAlloc and MscRestrictAlign stay calls)
__forceinline static TUPLE* TupMakeIndirInl(unsigned opcode, TY ty, SYM* sym, int disp, unsigned pas,
                                            unsigned char align)
{
    TUPLE* t = TupAlloc(TK_INDIR);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.mem.sym = sym;
    t->u.mem.disp = disp;
    t->u.mem.pas = pas;
    if (align == 0xff || (TY_SIZE(ty) && ((__int64)1 << (align - 1)) > TY_SIZE(ty)))
        t->u.mem.align = MscRestrictAlign(ty, log2(TY_SIZE(ty) ? 2 * TY_SIZE(ty) - 1 : 8) + 1);
    else
        t->u.mem.align = align;
    return t;
}

// 10b84120 regs: stack. A dummy read of global s before the call: [segoff 0] = s.
// Try: local forceinline log2, expand TupMakeIndirInl so the shift loop stays in line.
__forceinline static int DummyRefLog2(unsigned n)
{
    int r = 0;
    while (n >>= 1)
        r++;
    return r;
}
void CreateDummyGlobalRef(SYM* s, TUPLE* where)
{
    TY ty = s->ty;
    unsigned sz = (unsigned)(ty & 0xfff);
    unsigned v;
    int lg;
    TUPLE* m = TupAlloc(TK_INDIR);
    TUPLE* t;
    ITFTUPNODE* n;

    m->u.h.opcode = OPSEGOFF;
    m->u.h.type = ty;
    m->u.mem.sym = 0;
    m->u.mem.disp = 0;
    m->u.mem.pas = 0;
    v = sz ? 2 * sz - 1 : 8;
    lg = DummyRefLog2(v) + 1;
    m->u.mem.align = MscRestrictAlign(ty, lg);
    t = TupMakeUnary(OPASSIGN, ty, m, TupMakeSymInl(OPGLOBAL, ty, s), TupInsertBefore, where);
    INSTR_B1C(t) = 1;
    n = (ITFTUPNODE*)getmem(7, 8);
    n->tup = t;
    n->next = ArtificialDefList;
    ArtificialDefList = n;
}

// 10b841f0 regs: stack. A dummy write of global s after the call: s = [segoff 0].
// Try: local forceinline log2, expand TupMakeIndirInl so the shift loop stays in line.
__forceinline static int DummyDummyLog2(unsigned n)
{
    int r = 0;
    while (n >>= 1)
        r++;
    return r;
}
void CreateDummyGlobalDef(SYM* s, TUPLE* where)
{
    TY ty = s->ty;
    unsigned sz = (unsigned)(ty & 0xfff);
    unsigned v;
    int lg;
    TUPLE* m = TupAlloc(TK_INDIR);
    TUPLE* t;
    ITFTUPNODE* n;

    m->u.h.opcode = OPSEGOFF;
    m->u.h.type = ty;
    m->u.mem.sym = 0;
    m->u.mem.disp = 0;
    m->u.mem.pas = 0;
    v = sz ? 2 * sz - 1 : 8;
    lg = DummyDummyLog2(v) + 1;
    m->u.mem.align = MscRestrictAlign(ty, lg);
    t = TupMakeUnary(OPASSIGN, ty, TupMakeSymInl(OPGLOBAL, ty, s), m, TupInsertAfter, where);
    INSTR_B1D(t) = 1;
    n = (ITFTUPNODE*)getmem(7, 8);
    n->tup = t;
    n->next = ArtificialDefList;
    ArtificialDefList = n;
}

// 10b842c0 regs: f eax. Around each call that may touch them, dummy refs/defs of the used unaliased globals.
void InsertGlobalDummyDefs(FUNC* f)
{
    TUPLE* t;
    TUPLE* nx;
    TUPLE* end;
    SSR* s;
    int known;
    SSRTREE* reads;
    SSRTREE* writes;
    PASNODE* p;
    SYM* g;

    if (!UsedUnaliasedGlobalList)
        return;
    end = ((BLOCK*)f->fg->g.last)->end;
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = nx) {
        nx = t->u.h.next;
        if (!(t->u.h.iflags & 1) || t->u.h.kind != TK_CALL)
            continue;
        s = ItfCallTargetSsrInl(t);
        if (ItfIsSummarizedCalleeInl(s))
            known = 1;
        else {
            known = 0;
            if (WpaTupIsNoAliasCall(t))
                continue;
        }
        reads = 0;
        if (known && !ITF_CGBIT(s, 1))
            reads = ITF_CGGET(s, CG_SRCTREE(ITF_CG(s)));
        writes = 0;
        if (known && !ITF_CGBIT(s, 0))
            writes = ITF_CGGET(s, CG_DSTTREE(ITF_CG(s)));
        for (p = UsedUnaliasedGlobalList; p; p = p->next) {
            g = p->sym;
            if (!writes || SsrTreeFindSymInTree(writes, g->ssr)) {
                CreateDummyGlobalRef(g, t);
                CreateDummyGlobalDef(p->sym, t);
            } else if (!reads || SsrTreeFindSymInTree(reads, g->ssr))
                CreateDummyGlobalRef(g, t);
        }
    }
}

// 10b844d0
int IsKnownRestrictUserVar(SSR* s)
{
    PASNODE* p;

    if (s)
        for (p = RestrictUserVarList; p; p = p->next)
            if (s == p->sym->ssr)
                return 1;
    return 0;
}

// 10b84500 regs: s edi, where on the stack. At entry: s = &deref(s).
__declspec(noinline) void CreateRestrictUserVarDef(SYM* s, TUPLE* where)
{
    TY ty;
    SYM* d;
    TUPLE* a;
    TUPLE* t;
    ITFTUPNODE* n;

    if (!s->vinfo)
        return;
    ty = s->ty;
    d = GetDerefSym(s, 0);
    a = TupAlloc(TK_DATAADDR);
    a->u.h.opcode = OPGLOBAL;
    a->u.h.type = TyPtrType;
    a->u.sym.u.sym = d;
    t = TupMakeUnary(OPASSIGN, ty, TupMakeSymInl(OPGLOBAL, ty, s), a, TupInsertAfter, where);
    INSTR_B1D(t) = 1;
    n = (ITFTUPNODE*)getmem(7, 8);
    n->tup = t;
    n->next = ArtificialDefList;
    ArtificialDefList = n;
}

// 10b84590 regs: f eax
static void InsertRestrictUserVarEntryDefs(FUNC* f)
{
    TUPLE* t;
    TUPLE* where;
    PASNODE* p;

    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t; t = t->u.h.next)
        if (t->u.h.kind == TK_ENTRY)
            break;
    where = t->u.h.next;
    for (p = RestrictUserVarList; p; p = p->next)
        CreateRestrictUserVarDef(p->sym, where);
}

// 10b845e0 regs: stack
void ItfAddRestrictUserVarDerefSideEffect(TUPLE* t, SBV* bv, unsigned n, BLOCK* blk)
{
    PASNODE* p;
    SSR* s;
    SSRTREE* tree = 0;
    int dst = 1;
    int src = 1;
    int dummy;
    unsigned pas;
    CGNODE* cg;

    if (!RestrictUserVarList)
        return;
    if (t->u.h.kind == TK_INTRINSIC)
        s = t->u.instr.src->u.h.next->u.h.next->u.reg.sym->def->u.instr.src->u.sym.u.ssr;
    else
        s = ItfCallTargetSsrInl(t);
    if (ItfIsSummarizedCalleeInl(s)) {
        if (ITF_CG(s) && ITF_CGIS(s) && (CG_WPA70_BYTE(ITF_CG(s)) >> 1 & 1))
            tree = ITF_CGIS(s) ? CG_SRCTREE(ITF_CG(s)) : 0;
        if (ITF_CG(s) && ITF_CGIS(s) && (ITF_CG(s)->flags & CGF_NOUNKNOWNWRITES))
            dst = 0;
        if (ITF_CG(s) && ITF_CGIS(s) && (ITF_CG(s)->flags >> 1 & 1))
            src = 0;
    } else if (WpaTupIsNoAliasCall(t))
        return;
    for (p = RestrictUserVarList; p; p = p->next) {
        if (p->sym->kind == SK_AUTO)
            continue;
        if (!dst && !src)
            continue;
        if (PogoMasterFlag != 1 && p->sym->kind != SK_PARAM && p->sym->kind != SK_TA && tree
            && !SsrTreeFindSymInTree(tree, p->sym->ssr))
            continue;
        pas = IndirPasAux(p->sym, bv, n, blk, &dummy);
        if (src)
            TupAppendSrcSymSet(t, pas);
        if (dst)
            TupAppendDstSymSet(t, pas);
    }
}

// 10b847e0 regs: blk ebx, the rest on the stack
void ItfAddRestrictUserVarDerefSideEffectBarrier(TUPLE* t, SBV* bv, unsigned n, BLOCK* blk)
{
    PASNODE* p;
    unsigned pas;
    int dummy;

    for (p = RestrictUserVarList; p; p = p->next) {
        if (p->sym->kind == SK_AUTO)
            continue;
        pas = IndirPasAux(p->sym, bv, n, blk, &dummy);
        TupAppendDstSymSet(t, pas);
        TupAppendSrcSymSet(t, pas);
    }
}

// 10b84830 regs: stack. Value-numbers the address registers of each straight-line stretch and gives memory
// references at equal (or constant-offset) addresses a shared PAS.
void ItfCSERefineInfo(FUNC* f)
{
    SYMPOOL* pool;
    SYM* s;
    TUPLE* t;
    TUPLE* first;
    TUPLE* d;
    unsigned v;
    int flush;
    int kind;
    TUPLE* m;
    unsigned real;
    PASNODE* p;

    if (FuncTooBigForReachingDefs)
        return;
    valueTable = getmem(7, 0x1000);
    peqIndirTable = getmem(7, 0x1000);
    peqIndirNumber = 0;
    symValued = 0;
    symValuedLast = 0;
    symValuedFreedList = 0;
    valueCounter = 1;
    first = 0;
    for (pool = BESymTab->poolHead; pool; pool = pool->next)
        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE)
                SYM_CSEVAL(s) = 0;
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        flush = 1;
        if (!first)
            first = t;
        if (!(t->u.h.iflags & 1))
            goto doFlush;
        d = t->u.instr.dst;
        if (d && (!d->u.h.next || d->u.h.next->u.h.kind == TK_SYMSET) && (v = ItfCSEGetInstrVal(t)) != 0) {
            flush = 0;
            if (((1 << d->u.h.kind) & 6) && (s = d->u.reg.sym)->kind == SK_TMP) {
                if (!SYM_CSEVAL(s))
                    ItfCSEAddSymValued(s);
                SYM_CSEVAL(s) = v;
            } else {
                s = 0;
                m = 0;
                kind = 0;
                if ((1 << d->u.h.kind) & 6) {
                    s = d->u.reg.sym;
                    if (s->fl7 & 0x20)
                        kind = 1;
                    else if (TY_CLASS(s->ty) == TYC_FLOAT)
                        kind = 2;
                } else if (d->u.h.kind == TK_INDIR) {
                    real = ItfGetRealIndexInl(d->u.mem.pas);
                    if (PasPtrIndirTable[real] == 1)
                        kind = 1;
                    else if (PasFPIndirTable[ItfGetRealIndexInl(d->u.mem.pas)] == 1)
                        kind = 2;
                    m = d;
                }
                ItfCSEClearInfo(s, m, kind);
            }
        }
        if ((t->u.h.next && t->u.h.next->u.h.kind == TK_CALL) || flush) {
doFlush:
            ItfCSERememberEqIndir(first, t);
            for (p = SymValuedList; p; p = p->next)
                SYM_CSEVAL(p->sym) = 0;
            if (SymValuedList) {
                SymValuedLast->next = SymValuedFree;
                SymValuedFree = SymValuedList;
                SymValuedList = 0;
                SymValuedLast = 0;
            }
            valueCounter = 1;
            first = 0;
        }
    }
    ItfCSERewriteInterf();
}

// a new value-table entry: its index, 0 when the table is full
__forceinline static unsigned ItfCSENewValueInl(void)
{
    if (valueCounter < 0xff)
        return valueCounter++;
    return 0;
}

// 10b84a70 regs: t eax
unsigned ItfCSEGetInstrVal(TUPLE* t)
{
    unsigned a, b;

    switch (t->u.h.opcode) {
    case OPASSIGN:
        return ItfCSEGetLeafVal(t->u.instr.src);
    case OPARG: case OPLOAD: case OPSTORE: case OPCONVERT: case OPNOT: case OPNEG: case OPPAREN:
        if (!(a = ItfCSEGetLeafVal(t->u.instr.src)))
            return 0;
        return ItfCSEGetOpCodeArg1Val(t->u.h.opcode, a);
    case OPADD: case OPSUB: case OPMUL: case OPMULHI: case OPSHL: case OPAND: case OPOR: case OPXOR: case OPDIV:
    case OPREM: case OPDIVREM: case OPSHR: case OPCMP:
        if (!(a = ItfCSEGetLeafVal(t->u.instr.src)))
            return 0;
        b = ItfCSEGetLeafVal(t->u.instr.src->u.h.next);
        if (b)
            return ItfCSEGetOpCodeArg2Val(t->u.h.opcode, a, b);
        return a;
    }
    return 0;
}

// 10b84b30 regs: l ecx
unsigned ItfCSEGetLeafVal(TUPLE* l)
{
    unsigned v;

    switch (l->u.h.kind) {
    case TK_REG: case TK_SYM:
        return ItfCSEGetSymVal(l->u.reg.sym);
    case TK_DATAADDR:
        return ItfCSEGetDataAddrVal(l->u.sym.u.sym);
    case TK_CODEADDR:
        return ItfCSEGetCodeAddrVal(l->u.sym.u.ssr);
    case TK_ICONST: case TK_FCONST:
        return ItfCSEGetConstVal(l);
    case TK_EA: case TK_INDIR:
        if (l->u.mem.base) {
            if ((v = ItfCSEGetLeafVal(l->u.mem.base)) != 0)
                v = ItfCSEGetIndirVal(v, l);
            return v;
        }
        break;
    }
    return 0;
}

// 10b84bc0 regs: opcode edi, a esi
unsigned ItfCSEGetOpCodeArg1Val(unsigned long opcode, unsigned a)
{
    unsigned i;
    CSEVALUE* e;

    for (i = 1; i < valueCounter; i++) {
        e = &CseValues[i];
        if (e->kind == CSEV_OP && opcode == e->a && a == e->b && e->c == 0)
            return i;
    }
    if ((i = ItfCSENewValueInl()) != 0) {
        e = &CseValues[i];
        e->kind = CSEV_OP;
        e->a = opcode;
        e->b = a;
        e->c = 0;
    }
    return i;
}

// 10b84c40 regs: b ebx, opcode and a on the stack
unsigned ItfCSEGetOpCodeArg2Val(unsigned long opcode, unsigned a, unsigned b)
{
    unsigned i;
    CSEVALUE* e;

    for (i = 1; i < valueCounter; i++) {
        e = &CseValues[i];
        if (e->kind == CSEV_OP && e->a == opcode
            && ((e->b == a && e->c == b) || (TupIsOpcodeCommutative(opcode) && e->c == a && e->b == b)))
            return i;
    }
    if ((i = ItfCSENewValueInl()) != 0) {
        e = &CseValues[i];
        e->kind = CSEV_OP;
        e->a = opcode;
        e->b = a;
        e->c = b;
    }
    return i;
}

// 10b84ce0 regs: c ebx
unsigned ItfCSEGetConstVal(TUPLE* c)
{
    unsigned i;

    for (i = 1; i < valueCounter; i++)
        if (CseValues[i].kind == CSEV_CONST && !TupCmpLeafs(c, (TUPLE*)CseValues[i].a))
            return i;
    if ((i = ItfCSENewValueInl()) != 0) {
        CseValues[i].kind = CSEV_CONST;
        CseValues[i].a = (u32)c;
    }
    return i;
}

// 10b84d60 regs: s ebx
unsigned ItfCSEGetDataAddrVal(SYM* s)
{
    unsigned i;

    for (i = 1; i < valueCounter; i++)
        if (CseValues[i].kind == CSEV_DATAADDR && !SymCmpSym(s, (SYM*)CseValues[i].a))
            return i;
    if ((i = ItfCSENewValueInl()) != 0) {
        CseValues[i].kind = CSEV_DATAADDR;
        CseValues[i].a = (u32)s;
    }
    return i;
}

// 10b84de0 regs: s esi
unsigned ItfCSEGetCodeAddrVal(SSR* s)
{
    unsigned i;

    for (i = 1; i < valueCounter; i++)
        if (CseValues[i].kind == CSEV_CODEADDR && s == (SSR*)CseValues[i].a)
            return i;
    if ((i = ItfCSENewValueInl()) != 0) {
        CseValues[i].kind = CSEV_CODEADDR;
        CseValues[i].a = (u32)s;
    }
    return i;
}

// 10b84e40 regs: base edi, m esi
unsigned ItfCSEGetIndirVal(unsigned base, TUPLE* m)
{
    unsigned i;

    for (i = 1; i < valueCounter; i++)
        if (CseValues[i].kind == CSEV_INDIR && base == CseValues[i].a
            && m->u.h.type == ((TUPLE*)CseValues[i].b)->u.h.type)
            return i;
    if ((i = ItfCSENewValueInl()) != 0) {
        CseValues[i].kind = CSEV_INDIR;
        CseValues[i].a = base;
        CseValues[i].b = (u32)m;
    }
    return i;
}

// 10b84ec0 regs: s edi
unsigned ItfCSEGetSymVal(SYM* s)
{
    unsigned i;

    i = SYM_CSEVAL(s);
    if (!i) {
        if (valueCounter < 0xff) {
            i = valueCounter++;
            if (i) {
                SYM_CSEVAL(s) = i;
                ItfCSEAddSymValued(s);
                CseValues[i].kind = CSEV_SYM;
                CseValues[i].a = (u32)s;
            }
            return i;
        }
        return 0;
    }
    return i;
}

// 10b84f10 regs: stack. A store to s / memory reference m kills the values that may live there (kind 1: the
// store is pointer-typed, 2: floating point; those keep values of the other type).
void ItfCSEClearInfo(SYM* s, TUPLE* m, unsigned kind)
{
    unsigned i;
    CSEVALUE* e;
    TUPLE* r;
    unsigned pas;

    ItfCSEClearSymValueInfo(s, m, kind);
    if (valueCounter > 1) {
        e = &CseValues[1];
        i = valueCounter - 1;
        do {
            if (e->kind != CSEV_INDIR)
                continue;
            r = (TUPLE*)e->b;
            pas = r->u.mem.pas;
            if (s && !ItfIsMemberOfPas(s, pas))
                continue;
            if (m && !ItfPartialInterf(m, r))
                continue;
            if (PasPtrIndirTable[ItfGetRealIndexInl(pas)] == 1 && kind == 2)
                continue;
            if (PasFPIndirTable[ItfGetRealIndexInl(pas)] == 1 && kind == 1)
                continue;
            e->kind = CSEV_FREE;
            e++;
        } while (--i);
    }
}

// 10b84ff0 regs: s eax, kind ebx, m on the stack
void ItfCSEClearSymValueInfo(SYM* s, TUPLE* m, unsigned kind)
{
    PASNODE* p;
    SYM* v;

    for (p = SymValuedList; p; p = p->next) {
        v = p->sym;
        if (v->kind == SK_TMP || !SYM_CSEVAL(v))
            continue;
        if (s && !ItfSymsPartialInterf(s, v))
            continue;
        if (m && !ItfIsMemberOfPas(v, m->u.mem.pas))
            continue;
        if (kind) {
            if ((v->fl7 & 0x20) && kind == 2)
                continue;
            if (TY_CLASS(v->ty) == TYC_FLOAT && kind == 1)
                continue;
        }
        SYM_CSEVAL(v) = 0;
    }
}

// 10b85070 regs: a ebx, b edx, diff on the stack. 1 when value a = value b + *diff.
int ItfCSEConstDiff(unsigned a, unsigned b, long* diff)
{
    unsigned other;
    int sub;
    i64 d;

    if (a == b) {
        *diff = 0;
        return 1;
    }
    if (CseValues[a].kind == CSEV_OP) {
        sub = 0;
        if (CseValues[a].a == OPADD || (sub = 1, CseValues[a].a == OPSUB)) {
            if (b == CseValues[a].b)
                other = CseValues[a].c;
            else if (!sub && b == CseValues[a].c)
                other = CseValues[a].b;
            else
                return 0;
            if (CseValues[other].kind != CSEV_CONST)
                return 0;
            d = ((TUPLE*)CseValues[other].a)->u.icon.value;
            if (sub)
                d = -d;
            *diff = (long)d;
            return 1;
        }
    }
    if (CseValues[b].kind != CSEV_OP)
        return 0;
    sub = 0;
    if (CseValues[b].a != OPADD && (sub = 1, CseValues[b].a != OPSUB))
        return 0;
    if (a == CseValues[b].b)
        other = CseValues[b].c;
    else if (!sub && a == CseValues[b].c)
        other = CseValues[b].b;
    else
        return 0;
    if (CseValues[other].kind != CSEV_CONST)
        return 0;
    d = ((TUPLE*)CseValues[other].a)->u.icon.value;
    if (!sub)
        d = -d;
    *diff = (long)d;
    return 1;
}

// 10b851e0 regs: first eax, last on the stack. Files the memory references of first..last whose base register has
// a value number into the peqIndirTable classes.
void ItfCSERememberEqIndir(TUPLE* first, TUPLE* last)
{
    TUPLE* t;
    TUPLE* l;
    TUPLE* b;
    int pass;
    unsigned v;
    unsigned pas;
    unsigned i;
    union { long d; __int64 a; } diff;
    PEQINDIR* n;
    PEQINDIR* e;

    for (t = first;; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            pass = 0;
            for (l = t->u.instr.dst;; l = l->u.h.next) {
                if (!l) {
                    if (pass++)
                        break;
                    if (!(l = t->u.instr.src))
                        break;
                }
                if (l->u.h.kind != TK_INDIR || !(b = l->u.mem.base) || !((1 << b->u.h.kind) & 6)
                    || b->u.reg.sym->kind != SK_TMP)
                    continue;
                v = SYM_CSEVAL(b->u.reg.sym);
                pas = l->u.mem.pas;
                if (pas == 1 || pas >= NumDummyIndices || !v)
                    continue;
                n = (PEQINDIR*)getmem(7, 0x14);
                n->instr = t;
                n->indir = l;
                n->diff = 0;
                for (i = 0; i < peqIndirNumber; i++) {
                    e = PeqIndirs[i];
                    if (ItfCSEConstDiff(v, SYM_CSEVAL(e->indir->u.mem.base->u.reg.sym), &diff.d)
                        && l->u.h.type == e->indir->u.h.type && pas == e->indir->u.mem.pas)
                        break;
                }
                if (i != peqIndirNumber) {
                    if (diff.d == 0) {
                        n->next = PeqIndirs[i];
                        PeqIndirs[i] = n;
                    } else {
                        n->diff = diff.d;
                        n->next = PeqIndirs[i]->sub;
                        PeqIndirs[i]->sub = n;
                    }
                } else {
                    if (peqIndirNumber == 0x400)
                        return;
                    PeqIndirs[peqIndirNumber++] = n;
                }
            }
        }
        if (t == last)
            break;
    }
}

// 10b853b0. Gives each class of equal-address references one new PAS, and its constant-offset members their own.
void ItfCSERewriteInterf(void)
{
    unsigned i;
    PEQINDIR* e;
    PEQINDIR* q;
    TUPLE* m;
    unsigned pas;

    for (i = 0; i < peqIndirNumber; i++) {
        if (!PeqIndirs[i]->next && !PeqIndirs[i]->sub)
            continue;
        m = PeqIndirs[i]->indir;
        MaxGlobalValueNum++;
        pas = ItfNewPASAux(MaxGlobalValueNum, 0, TY_SIZE(m->u.h.type), m->u.mem.pas, m->u.mem.pas, MaxGlobalValueNum);
        for (e = PeqIndirs[i]; e; e = e->next) {
            e->indir->u.mem.pas = pas;
            for (q = e->sub; q; q = q->next)
                q->indir->u.mem.pas = ItfNewPASInl(pas, q->diff, TY_SIZE(m->u.h.type));
        }
    }
}

// 10b854e0 regs: stack
void ItfCSEAddSymValued(SYM* s)
{
    PASNODE* p;
    PASNODE* h;

    if ((p = SymValuedFree) != 0)
        SymValuedFree = p->next;
    else
        p = (PASNODE*)getmem(7, 8);
    if (!SymValuedLast)
        SymValuedLast = p;
    h = SymValuedList;
    p->sym = s;
    p->next = h;
    SymValuedList = p;
}

// 10b85530 regs: pas ebx, bv on the stack; list is always HshBigPasKillVectorSummary and heap 7 (LTCG folded both)
ITFBVPAIR* ItfAddBvToPasBvPairs(ITFBVPAIR* head, unsigned pas, SBV* bv, int heap)
{
    ITFBVPAIR* p;

    head = HshBigPasKillVectorSummary;           // LTCG folded the caller's head into the global
    heap = 7;                       // LTCG folded the caller's heap argument
    for (p = head; p; p = p->next)
        if (p->pas == pas)
            break;
    if (!p) {
        p = (ITFBVPAIR*)getmem(heap, 0xc);
        p->pas = pas;
        p->next = head;
        p->bv = SbvCreateInl(heap);
        SbvCopy(bv, p->bv);
        return p;
    }
    SbvOr(bv, p->bv);
    return head;
}

// 10b855c0; pp is always &HshBigPasKillVectorSummary (LTCG folded it)
void ItfFreePasBvPairs(ITFBVPAIR** pp)
{
    ITFBVPAIR* p;

    pp = &HshBigPasKillVectorSummary;            // LTCG folded the caller's pp into the global
    for (p = *pp; p; p = p->next)
        if (p->bv)
            SbvFreeHInl(p->bv);
    *pp = 0;
}

// 10b85610 regs: count ecx, bv edx, isNew eax. The aggregate PAS index of the set bv (new when none matches).
unsigned ItfGenAggregatePasIndex(SBV* bv, int count, int* isNew)
{
    AGGRPAS* a;

    for (a = AggrPasList; a; a = a->next)
        if (count == AGGR_SUM(a) && SbvCmpInl(bv, AGGR_BV(a))) {
            *isNew = 0;
            return a->pas;
        }
    if (++maxAggregatePasPerFunc == 0x100)
        ItfCanMergeCallPasIndices = 0;
    *isNew = 1;
    {
        SBV* agg;
        a = (AGGRPAS*)getmem(0, 0x14);
        agg = BvAggregatePasIndices;
        a->pas = NextPasIndex++;
        a->next = AggrPasList;
        AggrPasList = a;
        AGGR_BV(a) = bv;
        AGGR_SUM(a) = count;
        SbvSetBitInl(a->pas, agg);
    }
    return a->pas;
}

// 10b85730 regs: stack. Replaces several SYMSET operands on one side of t by one aggregate PAS index.
void ItfMergeLeafPasIndices(TUPLE* t)
{
    SBV* bvs[2];
    int multi[2];
    unsigned last[2];
    int sum[2];
    int vol[2];
    int j;
    SBV* bv;
    int i;
    TUPLE* l;
    TUPLE* nx;
    unsigned pas;

    vol[0] = 0;
    vol[1] = 0;
    for (j = 0; j < 2; j++) {
        bv = SbvCreateInl(0);
        bvs[j] = bv;
        multi[j] = 0;
        last[j] = 0;
        sum[j] = 0;
        for (l = j == 0 ? t->u.instr.dst : t->u.instr.src; l; l = l->u.h.next) {
            if (l->u.h.kind != TK_SYMSET)
                continue;
            SbvSetBitInl(l->u.set.value, bv);
            sum[j] += l->u.set.value;
            if (last[j])
                multi[j] = 1;
            last[j] = l->u.set.value;
        }
    }
    if (multi[0])
        for (l = t->u.instr.dst; l; l = l->u.h.next)
            if (l->u.h.kind == TK_SYMSET && (l->u.leaf.lflags & 0x40))
                vol[0] = 1;
    if (multi[1])
        for (l = t->u.instr.src; l; l = l->u.h.next)
            if (l->u.h.kind == TK_SYMSET && (l->u.leaf.lflags & 0x40))
                vol[1] = 1;
    for (i = 0; i < 2; i++) {
        if (!multi[i] || vol[i])
            continue;
        for (l = i == 0 ? t->u.instr.dst : t->u.instr.src; l; l = nx) {
            nx = l->u.h.next;
            if (l->u.h.kind == TK_SYMSET) {
                (i == 0 ? TupUnlinkDst : TupUnlinkSrc)(t, l);
                TupFree(l);
            }
        }
        bv = bvs[i];
        {
            unsigned aj;
            pas = ItfGenAggregatePasIndex(bv, sum[i], &aj);
            if (!aj && bv)
                SbvFreeInl(bv);
        }
        (i == 0 ? TupAppendDstSymSet : TupAppendSrcSymSet)(t, pas);
    }
}

// 10b859b0 regs: stack. PointsAtSets / PointsAtSetBvs of each aggregate index = the union of its members'.
void ItfConstructAggregatePasSets(unsigned nbits)
{
    AGGRPAS* a;
    unsigned pas;
    unsigned i;

    for (a = AggrPasList; a; a = a->next) {
        pas = a->pas;
        if (!PointsAtSetBvs[pas])
            PointsAtSetBvs[pas] = FbvCreateInl(1, nbits);
        for (i = SbvNext(AGGR_BV(a)); i != -1; i = SbvNextInl(0)) {
            PointsAtSets[pas] = AddPasToPas(PointsAtSets[pas], PointsAtSets[i], 0);
            if (PointsAtSetBvs[i])
                FbvOrInl(PointsAtSetBvs[i], PointsAtSetBvs[pas]);
        }
    }
}

// 10b85b40 regs: stack. Flags of each aggregate index: bit 0 a member is not a known array / conservative
// value index, bit 1 a member may alias anything (then so may the aggregate).
void ItfComputeConservativeAggregatePasIndices(SBV* conserv)
{
    AGGRPAS* a;
    int unknown;
    int notAll;
    unsigned i;

    for (a = AggrPasList; a; a = a->next) {
        notAll = 0;
        unknown = SbvTestBitInl(BvUnknownAliasPas, a->pas);
        for (i = SbvNext(AGGR_BV(a)); i != -1; i = SbvNextInl(0)) {
            if (i < FirstArrayPasIndex || (i >= FirstValueNumber && !SbvTestBitInl(conserv, i)))
                notAll = 1;
            if (SbvTestBitInl(BvUnknownAliasPas, i)) {
                unknown = 1;
                SbvSetBitInl(a->pas, BvUnknownAliasPas);
            }
            if (notAll && unknown)
                break;
        }
        a->flags = (a->flags & ~3) | (unknown & 1) << 1 | (notAll & 1);
    }
}

// 10b85d90 regs: pas eax, notAll edx, unknown ecx
void ItfCheckConservAggregatePasIndex(unsigned pas, int* notAll, int* unknown)
{
    AGGRPAS* a;
    unsigned f, n;

    for (a = AggrPasList; a; a = a->next)
        if (a->pas == pas)
            break;
    if (!a) {
        *notAll = 1;
        *unknown = 1;
        return;
    }
    f = a->flags;
    n = f & 1;
    f = f >> 1 & 1;
    *notAll = n;
    *unknown = f;
}

// 10b85dd0 regs: s esi, num edi
void ItfSetSymNum(SYM* s, unsigned num)
{
    ITFSYMNUM* p;
    ITFSYMNUM* q;

    p = ItfSymNums;
    SYM_ITFNUM(s) = num;
    for (; p; p = p->next)
        if (p->sym == s)
            break;
    if (!p) {
        p = (ITFSYMNUM*)getmem(0, 0xc);
        q = ItfSymNums;
        p->sym = s;
        p->next = q;
        ItfSymNums = p;
    }
    p->num = num;
}
