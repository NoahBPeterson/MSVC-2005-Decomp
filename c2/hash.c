// c2.dll hash.obj (F:\SP\vctools\compiler\utc\src\P2\hash.c): value numbering hash table (Hsh*) and the kill vectors
// the global optimizer uses (what a write to a variable kills). Functions in original address order; status per
// function in hash.md. First draft: written from the disassembly and Ghidra C, compiled, not tuned.
#include "c2.h"
#include <stdarg.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)
#define ICE_FILE C2_SRCDIR L"hash.c"     // ICE(line): the original hash.c's line numbers

// NOINL/INL bracket functions in which c2 called every callee out of line (our probe's LTCG inlines them).
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// il.h SSR: the PAS index of a data symbol the kill vectors are indexed by (SSR + 0x5f, inside SSR.rest)
#define SSR_PASINDEX(ssr) (*(unsigned*)((char*)(ssr) + 0x5f))

// ITFBVPAIR heap argument of ItfAddBvToPasBvPairs/ItfFreePasBvPairs that hash.obj passes (interf_stubs.c shows 7)
#define HSH_PASBV_HEAP 7

/* ---- data hash.obj owns ---- */
HSH* HshTable[101];                         // 0x10d11fc0
int HshTableSize;                           // 0x10d0d874
SBV* HshTmps;                               // 0x10d11f98
SBV* HshAssigns;                            // 0x10d11fa0
SBV* HshRhsTmpAssigns;                      // 0x10d11f9c
SBV** HshAliasIndirKillVector;              // 0x10d11fac
SBV** HshAliasSymKillVector;                // 0x10d11fb0
TUPLE* HshSrcArray[0x200 + 1];              // 0x10d11798 source leaves of the expression being looked up (0-terminated)
SYM* HshIndirList;                          // 0x10d11fb4
int HshIndirListCnt;                        // 0x10d11fb8
int HshPtrAliasKillVectorsAltered;          // 0x10d0d87c
int HshFPAliasKillVectorsAltered;           // 0x10d0d880
int HshInMassiveKillComputation;            // 0x10d0d878
int HshKillCleanupCount;                    // 0x10d0d2c0
SBV** HshAliasSymLiveGenVector;             // 0x10d11fa8
SBV** HshAliasSymDeadKillVector;            // 0x10d11fa4

/* ---- assertion opcode tables (.rdata 0x10cf6498..0x10cf6520): 0-terminated lists of the assertions implied by an
 * assertion, indexed by opcode - OPEQ ---- */
static const u32 HshTrueEQ[]  = { OPEQ, 0 };                 // 0x10cf6498
static const u32 HshTrueNE[]  = { OPNE, OPGT, OPLT, 0 };     // 0x10cf64a0
static const u32 HshTrueLE[]  = { OPLE, OPLT, OPEQ, 0 };     // 0x10cf64b0
static const u32 HshTrueGE[]  = { OPGE, OPGT, OPEQ, 0 };     // 0x10cf64c0
static const u32 HshTrueLT[]  = { OPLT, 0 };                 // 0x10cf64d0
static const u32 HshTrueGT[]  = { OPGT, 0 };                 // 0x10cf64d8
static const u32 HshFalseEQ[] = { OPNE, OPGT, OPLT, 0 };     // 0x10cf64e0
static const u32 HshFalseNE[] = { OPEQ, 0 };                 // 0x10cf64f0
static const u32 HshFalseLE[] = { OPGT, 0 };                 // 0x10cf64f8
static const u32 HshFalseGE[] = { OPLT, 0 };                 // 0x10cf6500
static const u32 HshFalseLT[] = { OPGE, OPGT, OPEQ, 0 };     // 0x10cf6508
static const u32 HshFalseGT[] = { OPLE, OPLT, OPEQ, 0 };     // 0x10cf6518

/* ---- small helpers LTCG inlined ---- */

// TupAlloc(TK_ICONST) (tuple.obj 0x10bf0a00) as inlined, its size folded
__forceinline static TUPLE* HshAllocIntConst(void)
{
    TUPLE* t = TupSizeFreeList[sizeof(TICONST)];
    if (t)
        TupSizeFreeList[sizeof(TICONST)] = t->u.h.next;
    else if ((t = TupSizeFreeList[sizeof(TICONST) + 4]) != 0)
        TupSizeFreeList[sizeof(TICONST) + 4] = t->u.h.next;
    else {
        t = (TUPLE*)getmem(0, sizeof(TICONST));
        t->u.h.kind = TK_ICONST;
        return t;
    }
    memset(t, 0, sizeof(TICONST));
    t->u.h.kind = TK_ICONST;
    return t;
}

// SymKeyToSym (sym.obj 0x10bef650) as inlined: keyMap[key >> 5]->slot[key & 31]
__forceinline static SYM* SymKeyToSymInl(unsigned key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}

// the continuation of an SbvNextEx walk (the first element comes from the real SbvNextEx call)
__forceinline static unsigned SbvNextExInl(SBVITER* it)
{
    unsigned lo, add;
    unsigned long i;
    unsigned r;
    if (it->bits == 0) {
        if (!it->node || !(it->node = it->node->next))
            return (unsigned)-1;
        it->bits = it->node->bits;
    }
    lo = (unsigned)it->bits;
    add = 0;
    if (lo == 0) {
        add = 32;
        lo = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, lo))
        return (unsigned)-1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}

// the PAS index a value-numbered index stands for
__forceinline static unsigned PasReal(unsigned pas)
{
    if (pas >= NextPasIndex)
        pas = PASMap[pas - NextPasIndex].pas;
    return pas;
}

// the SYM a leaf of kind 1/2 (reg/sym) or 5/6 (memref: its hash var) names, else 0
__forceinline static SYM* HshLeafSym(TUPLE* l)
{
    unsigned m = 1u << (l->u.h.kind & 31);
    if (m & TK_SYMREF_MASK)
        return l->u.sym.u.sym;
    if (m & TK_MEMREF_MASK)
        return l->u.mem.hshVar;
    return 0;
}

// HshInsertEntry's bit set, inlined as the two 32-bit ORs at [node+4]/[node+8] (no pointer adjustment)
__forceinline static void HshSetTmpsBitInl(unsigned key)
{
    SBVNODE* p = SbvGetOrAddNode(HshTmps, key);
    unsigned char idx = key & 63;
    unsigned __int64 mask = BIT_masks[idx];
    *(unsigned*)((char*)p + 4) |= (unsigned)mask;
    *(unsigned*)((char*)p + 8) |= (unsigned)(mask >> 32);
}

// HshInsertKill's bit sets, inlined as two 32-bit ORs at [node+4]/[node+8] (no pointer adjustment)
__forceinline static void HshSetKillBitInl(unsigned key, SBV* v)
{
    SBVNODE* p = SbvGetOrAddNode(v, key);
    unsigned i = (key & 63) * 2;
    unsigned* m = (unsigned*)BIT_masks;
    *(unsigned*)((char*)p + 4) |= m[i];
    *(unsigned*)((char*)p + 8) |= m[i + 1];
}

// a hash var's TK_SYM leaf (TupMakeHshSym without the HshEnter call)
__forceinline static TUPLE* HshMakeSymLeaf(SYM* var, TY ty)
{
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = OPLOCAL;
    t->u.h.type = ty;
    t->u.sym.u.sym = var;
    return t;
}

// walk a points-at set PAS, nested SK_12 members included, running BODY with `sym` set to each member (the same
// walk as HshInit and HshUpdateKillLists inline)
#define PAS_WALK(pas, sym, BODY)                                                                              \
    do {                                                                                                      \
        PASNODE* outer_ = 0;                                                                                  \
        PASNODE* p_ = PointsAtSets[PasReal(pas)];                                                             \
        for (;;) {                                                                                            \
            while (p_) {                                                                                      \
                PASNODE* n_ = p_;                                                                             \
                SYM* sym = p_->sym;                                                                           \
                if (sym->kind == SK_12) {                                                                     \
                    n_ = sym->pasList;                                                                        \
                    outer_ = p_;                                                                              \
                    if (!n_) {                                                                                \
                        p_ = p_->next;                                                                        \
                        continue;                                                                             \
                    }                                                                                         \
                    sym = n_->sym;                                                                            \
                }                                                                                             \
                BODY                                                                                          \
                p_ = n_->next;                                                                                \
            }                                                                                                 \
            if (!outer_)                                                                                      \
                break;                                                                                        \
            p_ = outer_->next;                                                                                \
            outer_ = 0;                                                                                       \
        }                                                                                                     \
    } while (0)

// 10b5e580
void __fastcall HshInit(void)
{
    unsigned idx;
    unsigned pasBytes;
    SBVITER it;

    HshKillCleanupCount = 0;
    freememInl(0xc);
    memset(HshTable, 0, sizeof(HshTable));
    pasBytes = MaxPASIndex * 4 + 4;
    HshTableSize = 0;
    HshIndirListCnt = 0;
    HshIndirList = (SYM*)-1;
    HshAliasIndirKillVector = (SBV**)getmem(0xc, pasBytes);
    HshPtrAliasKillVectorsAltered = 1;
    HshFPAliasKillVectorsAltered = 1;
    HshAliasSymKillVector = (SBV**)getmem(0xc, pasBytes);
    HshAliasSymLiveGenVector = (SBV**)getmem(0xc, pasBytes);
    HshAliasSymDeadKillVector = (SBV**)getmem(0xc, pasBytes);

    for (idx = SbvNextEx(PasReferencedBySym, &it); idx != (unsigned)-1; idx = SbvNextExInl(&it)) {
        HshAliasSymKillVector[idx] = SbvCreateInl(0xc);
        HshAliasIndirKillVector[idx] = SbvCreateInl(0xc);
    }
    for (idx = SbvNextEx(PasReferencedByIndirOrSymset, &it); idx != (unsigned)-1; idx = SbvNextExInl(&it)) {
        HshAliasIndirKillVector[idx] = SbvCreateInl(0xc);
        HshAliasSymLiveGenVector[idx] = SbvCreateInl(0xc);
        HshAliasSymDeadKillVector[idx] = SbvCreateInl(0xc);
        PAS_WALK(idx, sym, {
            // members that are not function-local symbols: live-gen gets the first, dead-kill its whole
            // equivalence chain
            SYM* b = sym->base;
            if (!b->ssr || !b->base->ssr || !(b->ssr->flags & 0x400)) {
                SYM* e;
                SbvSetBitInl(sym->key, HshAliasSymLiveGenVector[idx]);
                e = sym;
                do {
                    SbvSetBitInl(e->key, HshAliasSymDeadKillVector[idx]);
                    e = e->equivNext;
                } while (e);
            }
        });
    }
    HshAssigns = SbvCreateInl(0xc);
    HshRhsTmpAssigns = SbvCreateInl(0xc);
    HshTmps = SbvCreateInl(0xc);
}

// 10b5ea60 clear the hash vars' back links and free the leaf tuples of their source lists
void __fastcall HshFreeSymsAndLeafTuples(void)
{
    unsigned i;
    HSH* h;
    for (i = 0; i < 101; i++) {
        for (h = HshTable[i]; h; h = h->next) {
            TUPLE* s;
            h->var->hsh = 0;
            s = h->srcs;
            while (s) {
                TUPLE* n = s->u.h.next;
                TupFree(s);
                s = n;
            }
        }
    }
}

// 10b5eac0 regs: f on the stack. Clear the hash vars the memory references and instructions of f carry
void __fastcall HshMarkFreeSyms(FUNC* f)
{
    TUPLE* t;
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            TUPLE* l;
            for (l = t->u.instr.src; l; l = l->u.h.next)
                if ((1 << l->u.h.kind) & TK_MEMREF_MASK)
                    l->u.mem.hshVar = 0;
            for (l = t->u.instr.dst; l; l = l->u.h.next)
                if ((1 << l->u.h.kind) & TK_MEMREF_MASK)
                    l->u.mem.hshVar = 0;
            t->u.ins.x24.hashVar = 0;
        }
    }
}

// 10b5eb30 regs: f on the stack. Enter every instruction's expression in the hash table: give memory references
// their hash var, rewrite compares/ops/calls to assignments of hash vars (HshFixDst), enter the assignments.
void __fastcall HshBuildTable(FUNC* f)
{
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (t->u.ins.line) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (t->u.h.iflags & 1) {
            // memory references name a hash var of OPBASED(base, pas)
            TUPLE* l = t->u.instr.src;
            int pass = 0;
            for (;;) {
                if (!l) {
                    if (pass)
                        break;
                    pass = 1;
                    l = t->u.instr.dst;
                    if (!l)
                        break;
                }
                if ((1u << l->u.h.kind) & TK_MEMREF_MASK) {
                    TY ty = l->u.h.type;
                    int pas = (int)l->u.mem.pas;
                    TUPLE* c = HshAllocIntConst();
                    HSH* e;
                    unsigned key;
                    c->u.h.opcode = OPICONST;
                    c->u.h.type = 0x1004;
                    c->u.icon.value = pas;
                    HshMakeSrcList(2, l->u.mem.base, c);
                    key = HshGetKey(OPBASED, ty);
                    e = HshFindEntry(key, OPBASED, ty);
                    if (!e)
                        e = HshInsertEntry(key, OPBASED, ty);
                    if (!(c->u.leaf.lflags & 0x10))
                        TupFree(c);
                    l->u.mem.hshVar = e->var;
                }
                l = l->u.h.next;
            }
        }
        switch (t->u.h.kind) {
        case TK_INSTR: {
            unsigned op = t->u.h.opcode;
            if (op == OPARG)
                break;
            if (op == OPASSIGN) {
                TUPLE* dst = t->u.instr.dst;
                if (((1u << dst->u.h.kind) & TK_SYMREF_MASK) && dst->u.sym.u.sym->def) {
                    SYM* s = dst->u.sym.u.sym;
                    TUPLE* ul;
                    TUPLE* use = TupFindUseSym(t, s, &ul);
                    TUPLE* h = TupMakeHshSym(OPHASH, t->u.h.type, HshOperand(t->u.instr.src), 0);
                    TY uty;
                    TUPLE* nl;
                    TupReplaceDst(t, dst, h);
                    uty = ul->u.h.type;
                    nl = TupReplaceSrc(use, ul, h);
                    TupChangeLeafType(nl, uty);
                    SymFree(s->base);
                }
            } else if (op == OPCMP) {
                HshCompareAssertion(t);
            } else {
                if (op == OPSUB && (t->u.h.type & 0xf000) == 0x1000 && t->u.instr.src->u.h.next->u.h.kind == TK_ICONST) {
                    TUPLE* c = t->u.instr.src->u.h.next;
                    c->u.icon.value = -c->u.icon.value;
                    op = OPADD;
                    t->u.h.opcode = OPADD;
                }
                if (!TupQuerySideEffectHelper(t, 1)) {
                    TUPLE* s1 = t->u.instr.src;
                    TY ty = t->u.h.type;
                    TUPLE* a = HshOperand(s1);
                    TUPLE* b = a ? HshOperand(s1->u.h.next) : 0;
                    HshFixDst(f, t, TupMakeHshSym(op, ty, a, b));
                }
            }
            break;
        }
        case TK_QUESTION: {
            // dst = (cmp ? ...) : enter OPQUESTION(cmp operands, the question's operands, cc, cmp type)
            TUPLE* s0 = t->u.instr.src;
            TUPLE* def = s0->u.sym.u.sym->def;
            TUPLE* a1 = HshOperand(def->u.instr.src);
            TUPLE* a2 = HshOperand(def->u.instr.src->u.h.next);
            TUPLE* b1 = HshOperand(s0->u.h.next);
            TUPLE* b2 = HshOperand(b1->u.h.next);
            TUPLE* cty = TupMakeIntConst(0x1004, def->u.h.type);
            TUPLE* ccc = TupMakeIntConst(0x1004, t->u.q.cc);
            SYM* var = HshEnterSrcList(OPQUESTION, t->u.h.type, 6, a1, a2, b1, b2, ccc, cty);
            HshFixDst(f, t, HshMakeSymLeaf(var, t->u.h.type));
            break;
        }
        case TK_INTRINSIC: {
            unsigned intrin = t->u.intrin.intrin;
            if ((Intrin_attrs[intrin].flags & 0x20) || (intrin == 0x140 && GenFiber == 0)) {
                TUPLE* d;
                if (intrin != 0x6eb && (Intrin_attrs[intrin].flags & 0x1000000) && TupCallReferenceTooBigPasIndex(t))
                    goto defcase;
                d = t->u.instr.dst;
                if (d && !TupQuerySideEffectHelper(d, 0) && (d->u.h.kind != TK_SYM || !(d->u.sym.u.sym->fl6 & 1))) {
                    SYM* var = HshEnterArgList(t);
                    HshFixDst(f, t, HshMakeSymLeaf(var, t->u.h.type));
                    break;
                }
            }
            goto defcase;
        }
        case TK_MBINSTR:
        case TK_CALL:
        case TK_TUPLIST:
        defcase: {
            TUPLE* d = t->u.instr.dst;
            if (d && ((1u << d->u.h.kind) & TK_SYMREF_MASK) && d->u.sym.u.sym->def) {
                TUPLE* ul;
                TupFindUseSym(t, d->u.sym.u.sym, &ul);
                if (ul->u.leaf.lflags & 0x20) {
                    TupChangeSDSUtoSDMU(t);
                    if (t->u.h.kind == TK_CALL)
                        t->u.instr.dst->u.sym.u.sym->fl7 |= 4;
                }
            }
            break;
        }
        }
    }
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next)
        if (t->u.h.opcode == OPASSIGN)
            HshEnterAssign(t, 1);
    HshBuildKillLists();
    LineOffset = 0;
}

// 10b5f0a0 regs: t in ebx. An OPCMP whose result feeds a branch: name it by its assertion
NOINL
void __fastcall HshCompareAssertion(TUPLE* t)
{
    TUPLE* ul;
    SYM* sym = t->u.instr.dst->u.sym.u.sym;
    TUPLE* use = TupFindUseSym(t, sym, &ul);
    if (use && use->u.h.kind == TK_BRANCH) {
        TY ty = t->u.h.type;
        TUPLE* a = t->u.instr.src;
        TUPLE* b = a->u.h.next;
        u32 opcode = HshGetAssertionOpcode(use->u.h.type & 0xf);
        t->u.ins.x24.hashVar = HshEnter(opcode, ty, a, b);
    }
}
INL

// 10b5f0f0 regs: leaf eax, t ebx, f on the stack. Make t assign the hash leaf: when t's destination is a
// single-def temp, give its single use the hash leaf instead; otherwise append `dst = leaf`.
void __fastcall HshFixDst(FUNC* f, TUPLE* t, TUPLE* leaf)
{
    TUPLE* dst = t->u.instr.dst;
    if (((1 << dst->u.h.kind) & TK_SYMREF_MASK) && dst->u.sym.u.sym->def) {
        SYM* base = dst->u.sym.u.sym->base;
        TUPLE* ul;
        TUPLE* use = TupFindUseSym(t, dst->u.sym.u.sym, &ul);
        TY uty;
        TUPLE* nl;
        TupReplaceDst(t, dst, leaf);
        uty = ul->u.h.type;
        nl = TupReplaceSrc(use, ul, leaf);
        if (uty != 0x9000)
            TupChangeLeafType(nl, uty);
        SymFree(base);
        leaf = nl;
    } else {
        if (t->u.ins.line) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        TupMakeUnary(OPASSIGN, t->u.h.type, dst, leaf, TupInsertAfter, t);
        TupReplaceDst(t, dst, leaf);
    }
    if (t->u.h.iflags & 0x80)
        leaf->u.sym.u.sym->fl6 |= 0x40;
}

// 10b5f1b0 regs: l eax. The leaf if it can be part of a hash expression: a register/sym leaf not marked 0x20, or a
// leaf of kind 3..9; else 0
TUPLE* __fastcall HshOperand(TUPLE* l)
{
    if (!l)
        goto zero;
    if (l->u.h.kind > TK_SYM) {
        if (l->u.h.kind > TK_FCONST)
            goto zero;
        return l;
    }
    if (l->u.leaf.lflags & 0x20)
        goto zero;
    return l;
zero:
    return 0;
}

// 10b5f1d0 HshSrcArray = the n leaves (stopping at a null one), 0-terminated
void __cdecl HshMakeSrcList(unsigned n, ...)
{
    va_list ap;
    unsigned i;
    if (n < 0x200) {
        va_start(ap, n);
        for (i = 0; i < n; i++) {
            TUPLE* l = va_arg(ap, TUPLE*);
            if (!l)
                break;
            HshSrcArray[i] = l;
        }
        va_end(ap);
    } else {
        ICE(703);
        i = 0;
    }
    HshSrcArray[i] = 0;
}

// 10b5f230 regs: t on the stack. The hash var of a call/intrinsic: its source list is the callee (call) or the
// intrinsic number (and the pointer operand of intrinsic 0x6eb) followed by the arguments' values
SYM* __fastcall HshEnterArgList(TUPLE* t)
{
    TUPLE* a = t->u.instr.src;
    unsigned i;
    TY ty;
    unsigned opcode;
    unsigned key;
    HSH* e;

    if (t->u.h.kind == TK_CALL) {
        HshSrcArray[0] = a;
        i = 1;
        a = a->u.h.next;
    } else {
        unsigned intrin = t->u.intrin.intrin;
        TUPLE* c = TupAlloc(TK_ICONST);
        c->u.icon.value = intrin;
        c->u.h.opcode = OPICONST;
        c->u.h.type = 0x1004;
        HshSrcArray[0] = c;
        i = 1;
        if (t->u.intrin.intrin == 0x6eb) {
            HshSrcArray[1] = a;
            i = 2;
            a = a->u.h.next;
        }
    }
    while (a) {
        if (!(a->u.leaf.lflags & 0x20)) {
            if (a->u.h.kind == TK_SYMSET) {
                HshSrcArray[i] = a;
            } else {
                TUPLE* def = a->u.sym.u.sym->def;
                if (def->u.h.opcode == OPARG || def->u.h.opcode == OPMBARG)
                    HshSrcArray[i] = def->u.instr.src;
                else if (def->u.h.opcode == OPPOPSTATE)
                    HshSrcArray[i] = a;
                else
                    HshSrcArray[i] = def->u.instr.src->u.sym.u.sym->def->u.instr.src;
            }
            a = a->u.h.next;
            i++;
        }
    }
    if (i >= 0x200)
        ICE(825);
    HshSrcArray[i] = 0;
    ty = t->u.h.type;
    opcode = t->u.h.opcode;
    key = HshGetKey(opcode, ty);
    e = HshFindEntry(key, opcode, ty);
    if (!e)
        e = HshInsertEntry(key, opcode, ty);
    return e->var;
}

// 10b5f370 opcode in ebx, ty in edi. The hash var of opcode over the n leaves that follow
NOINL
SYM* __cdecl HshEnterSrcList(u32 opcode, TY ty, unsigned n, ...)
{
    va_list ap;
    unsigned i;
    unsigned key;
    HSH* e;
    if (n < 0x200) {
        va_start(ap, n);
        for (i = 0; i < n; i++) {
            TUPLE* l = va_arg(ap, TUPLE*);
            if (!l)
                break;
            HshSrcArray[i] = l;
        }
        va_end(ap);
    } else {
        ICE(849);
        i = 0;
    }
    HshSrcArray[i] = 0;
    key = HshGetKey(opcode, ty);
    e = HshFindEntry(key, opcode, ty);
    if (!e)
        e = HshInsertEntry(key, opcode, ty);
    return e->var;
}
INL

// 10b5f3f0 The stored copy of HshSrcArray: each leaf attached (copied when it already is), linked through next
TUPLE* __fastcall HshUseSrcList(void)
{
    TUPLE* first = HshSrcArray[0];
    TUPLE* prev;
    unsigned i;
    if ((1u << first->u.h.kind) & TK_LEAF_MASK) {
        if (first->u.leaf.lflags & 0x10)
            first = TupCopy(first);
        first->u.leaf.lflags |= 0x10;
    }
    prev = first;
    i = 1;
    for (; HshSrcArray[i]; i++) {
        TUPLE* l = HshSrcArray[i];
        if ((1u << l->u.h.kind) & TK_LEAF_MASK) {
            if (l->u.leaf.lflags & 0x10)
                l = TupCopy(l);
            l->u.leaf.lflags |= 0x10;
        }
        prev->u.h.next = l;
        prev = l;
    }
    return first;
}

// 10b5f480 regs: opcode esi, ty edi, a ecx, b eax. The hash var of opcode(a, b), made if new
__declspec(noinline) SYM* __fastcall HshEnter(u32 opcode, TY ty, TUPLE* a, TUPLE* b)
{
    unsigned key;
    HSH* e;
    if (opcode < OPEQ)
        goto generic;
    if (opcode > OPGE)
        goto generic;
    goto assertion;
assertion:
    return HshEnterAssertion(opcode, ty, a, b);
generic:
    HshMakeSrcList(2, a, b);
    key = HshGetKey(opcode, ty);
    e = HshFindEntry(key, opcode, ty);
    if (!e)
        e = HshInsertEntry(key, opcode, ty);
    return e->var;
}

// 10b5f4d0 Enter the assignment t (dst = src): hash var of OPASSIGN(dst, src), with the kill bookkeeping for the
// assigned and the source variable. x: also record it on the destination's list of assignments (assignVars).
SYM* __fastcall HshEnterAssign(TUPLE* t, u8 x)
{
    TUPLE* src = t->u.instr.src;
    TUPLE* dst = t->u.instr.dst;
    TY ty = t->u.h.type;
    unsigned key;
    HSH* e;
    SYM* var;

    HshMakeSrcList(2, dst, src);
    key = HshGetKey(OPASSIGN, ty);
    e = HshFindEntry(key, OPASSIGN, ty);
    if (!e) {
        SYM* ssym;
        SYM* dsym;
        HSHKILL* k;
        e = HshInsertEntry(key, OPASSIGN, ty);
        e->srcs->u.leaf.lflags2 &= ~8;
        e->srcs->u.leaf.lflags &= ~0x40;
        var = e->var;
        {
            unsigned m = 1u << src->u.h.kind;
            if (m & TK_SYMREF_MASK)
                ssym = src->u.sym.u.sym;
            else if (m & TK_MEMREF_MASK)
                ssym = src->u.mem.hshVar;
            else
                ssym = 0;
        }
        dsym = dst->u.sym.u.sym;
        if (ssym) {
            for (k = ssym->kills; k; k = k->next)
                if (k->killed == var)
                    break;
            if (!k)
                HshInsertKill(var, ssym);
            if (!ssym->killAssigns)
                ssym->killAssigns = SbvCreate(0xb);
            HshSetKillBitInl(var->key, ssym->killAssigns);
            if (ssym->kind == SK_TMP)
                HshSetKillBitInl(var->key, HshRhsTmpAssigns);
        }
        HshSetKillBitInl(var->key, HshAssigns);
        for (k = dsym->kills; k; k = k->next)
            if (k->killed == var)
                break;
        if (!k)
            HshInsertKill(var, dsym);
        if (!dsym->killAssigns)
            dsym->killAssigns = SbvCreateInl(0xb);
        HshSetKillBitInl(var->key, dsym->killAssigns);
        if (x && ssym != dsym) {
            GOPTLIST* n = (GOPTLIST*)getmem(0xb, 8);
            n->data = var;
            n->next = dsym->assignVars;
            dsym->assignVars = n;
        }
    } else
        var = e->var;
    t->u.ins.x24.hashVar = var;
    if (t->u.h.iflags & 0x20)
        var->gflags |= 0x100;
    return var;
}

// 10b5f6e0 regs: opcode ecx, ty eax, a and b on the stack. Enter an assertion (OPEQ..OPGE of a, b)
SYM* __fastcall HshEnterAssertion(u32 opcode, TY ty, TUPLE* a, TUPLE* b)
{
    unsigned key;
    HSH* e;
    SYM* var;
    SYM* sa;
    SYM* sb;
    HSHKILL* k;

    HshMakeSrcList(2, a, b);
    key = HshGetKey(opcode, ty);
    e = HshFindEntry(key, opcode, ty);
    if (e)
        return e->var;
    e = HshInsertEntry(key, opcode, ty);
    var = e->var;
    sa = HshLeafSym(a);
    sb = HshLeafSym(b);
    if (sa) {
        for (k = sa->kills; k; k = k->next)
            if (k->killed == var)
                break;
        if (!k)
            HshInsertKill(var, sa);
        if (!sa->killAssigns)
            sa->killAssigns = SbvCreate(0xb);
        SbvSetBitGInl(var->key, sa->killAssigns);
    }
    if (sb) {
        for (k = sb->kills; k; k = k->next)
            if (k->killed == var)
                break;
        if (!k)
            HshInsertKill(var, sb);
        if (!sb->killAssigns)
            sb->killAssigns = SbvCreate(0xb);
        SbvSetBitGInl(var->key, sb->killAssigns);
    }
    return var;
}

// 10b5f850 regs: opcode edi, ty si, a ecx, b eax. The hash var of opcode(a, b) if it exists, else 0
__declspec(noinline) SYM* __fastcall HshLookUp(u32 opcode, TY ty, TUPLE* a, TUPLE* b)
{
    HSH* e;
    HshMakeSrcList(2, a, b);
    e = HshFindEntry(HshGetKey(opcode, ty), opcode, ty);
    if (e)
        return e->var;
    return 0;
}

// 10b5f880 Insert a new entry for HshSrcArray into bucket `key`, with a new hash var
__declspec(noinline) HSH* __fastcall HshInsertEntry(unsigned key, u32 opcode, TY ty)
{
    HSH* e = (HSH*)getmem(0xc, 0x14);
    SYM* var = SymMakeHashVar(opcode == OPCMP ? 0x9000 : ty);
    HshSetTmpsBitInl(var->key);
    e->var = var;
    var->hsh = e;
    e->opcode = opcode;
    e->ty = ty;
    e->srcs = HshUseSrcList();
    e->next = HshTable[key];
    HshTable[key] = e;
    HshTableSize++;
    if (opcode == OPBASED) {
        HshIndirListCnt++;
        var->hshIndirNext = HshIndirList;
        HshIndirList = var;
    }
    return e;
}

// 10b5f940 regs: l eax. The number a leaf contributes to the hash key
unsigned __fastcall HshGetLeafVal(TUPLE* l)
{
    if (!l)
        return 0;
    switch (l->u.h.kind) {
    case TK_REG:
    case TK_SYM:
    case TK_DATAADDR:
        return l->u.sym.u.sym->key;
    case TK_CODEADDR:
        return l->u.sym.u.ssr->key;
    case TK_EA:
    case TK_INDIR:
        return l->u.mem.hshVar->key;
    case TK_ICONST:
        return (u8)l->u.icon.value;
    case TK_FCONST:
    case TK_SYMSET:
        return 0;
    default: __assume(0);
    }
}

// 10b5f9b0 ty in eax, opcode on the stack (as LTCG passed them). Bucket of opcode(HshSrcArray...)
NOINL
__declspec(noinline) unsigned __fastcall HshGetKey(u32 opcode, TY ty)
{
    unsigned h = (ty & 0xfff) + opcode;
    unsigned i = 0;
    while (HshSrcArray[i]) {
        h += HshGetLeafVal(HshSrcArray[i]);
        i++;
    }
    return h % 101;
}
INL

// 10b5fa00 The entry of bucket `key` with this opcode, a compatible type and these sources, or 0. Commutative
// opcodes also match with the first two sources swapped.
// HshCmpLeafs as the sign-insensitive loop of HshFindEntry inlines it (its other callers call it)
static __forceinline unsigned char HshCmpLeafsInl(TUPLE* a, TUPLE* b)
{
    if (a->u.h.kind == TK_FCONST && b->u.h.kind == TK_FCONST && ((u8)~(CurFunc->pragstat >> 12) & 1) == 0) {
        if (TupCmpLeafs(a, b) == 0 && _FMexact_match(&b->u.fcon.value, &a->u.fcon.value))
            return 0;
        return 1;
    }
    return (unsigned char)TupCmpLeafs(a, b);
}

HSH* __fastcall HshFindEntry(unsigned key, u32 opcode, TY ty)
{
    HSH* p = HshTable[key];
    TUPLE* s;
    unsigned i;

    if (TupIsOpcodeSignSensitive(opcode)) {
        if (opcode != OPCONVERT) {
            for (; p; p = p->next) {
                if (p->opcode == opcode && p->ty == ty) {
                    i = 0;
                    for (s = p->srcs; s; s = s->u.h.next) {
                        if (!HshSrcArray[i] || HshCmpLeafs(s, HshSrcArray[i]))
                            break;
                        i++;
                    }
                    if (!s && !HshSrcArray[i])
                        break;
                    if (TupIsOpcodeCommutative(opcode) && !HshCmpLeafs(p->srcs, HshSrcArray[1]) &&
                        !HshCmpLeafs(p->srcs->u.h.next, HshSrcArray[0]))
                        break;
                }
            }
        } else if (Module->flags44c & MODFLAG_QIFIST) {
            for (; p; p = p->next) {
                if (p->opcode == OPCONVERT && p->ty == ty) {
                    i = 0;
                    for (s = p->srcs; s; s = s->u.h.next) {
                        if (!HshSrcArray[i] || HshCmpLeafs(s, HshSrcArray[i]))
                            break;
                        i++;
                    }
                    if (!s && !HshSrcArray[i])
                        break;
                }
            }
        } else {
            for (; p; p = p->next) {
                if (p->opcode == OPCONVERT && TyCompatible(p->ty, ty) && !HshCmpLeafs(p->srcs, HshSrcArray[0]) &&
                    p->srcs->u.h.type == HshSrcArray[0]->u.h.type) {
                    u8 fromFloat = 0;
                    if (TY_CLASS(HshSrcArray[0]->u.h.type) == TYC_FLOAT && ((1u << TY_CLASS(ty)) & 0x1e) &&
                        TY_SIZE(ty) == 4)
                        fromFloat = 1;
                    if (Wvm_flag == 0 && !fromFloat)
                        break;
                    if ((TY_CLASS(p->ty) == TYC_INT) == (TY_CLASS(ty) == TYC_INT))
                        break;
                }
            }
        }
    } else {
        for (; p; p = p->next) {
            if (p->opcode == opcode && TyCompatible(p->ty, ty)) {
                i = 0;
                for (s = p->srcs; s; s = s->u.h.next) {
                    if (!HshSrcArray[i] || HshCmpLeafsInl(s, HshSrcArray[i]))
                        break;
                    i++;
                }
                if (!s && !HshSrcArray[i])
                    break;
                if (TupIsOpcodeCommutative(opcode) && !HshCmpLeafsInl(p->srcs, HshSrcArray[1]) &&
                    !HshCmpLeafs(p->srcs->u.h.next, HshSrcArray[0]))
                    break;
            }
        }
    }
    return p;
}

// 10b5fd60 regs: cc al. The assertion opcode of a branch condition code
u32 __fastcall HshGetAssertionOpcode(u8 cc)
{
    switch (cc) {
    case CC_EQ: return OPEQ;
    case CC_NE: return OPNE;
    case CC_LE: return OPLE;
    case CC_GE: return OPGE;
    case CC_LT: return OPLT;
    case CC_GT: return OPGT;
    default: __assume(0);
    }
}

// 10b5fdb0 regs: opcode eax. The assertions an opcode-true assertion implies (0-terminated)
const u32* __fastcall HshGetTrueAssertionOpcodeTable(u32 opcode)
{
    switch (opcode) {
    case OPEQ: return HshTrueEQ;
    case OPNE: return HshTrueNE;
    case OPLT: return HshTrueLT;
    case OPGT: return HshTrueGT;
    case OPLE: return HshTrueLE;
    case OPGE: return HshTrueGE;
    default: __assume(0);
    }
}

// 10b5fe00 regs: opcode eax. The assertions an opcode-false assertion implies (0-terminated)
__declspec(noinline) const u32* __fastcall HshGetFalseAssertionOpcodeTable(u32 opcode)
{
    switch (opcode) {
    case OPEQ: return HshFalseEQ;
    case OPNE: return HshFalseNE;
    case OPLT: return HshFalseLT;
    case OPGT: return HshFalseGT;
    case OPLE: return HshFalseLE;
    case OPGE: return HshFalseGE;
    default: __assume(0);
    }
}

// 10b5fe50 regs: v edi. Remove from v the variables of pointer type (class 3/4) or marked 0x40
void __fastcall HshCleanupFPKillVectors(unsigned pas, SBV* v)
{
    SBV* tmp = SbvCreateInl(7);
    if (v) {
        SBVITER it;
        unsigned k;
        for (k = SbvNextEx(v, &it); k != (unsigned)-1; k = SbvNextExInl(&it)) {
            SYM* s = SymKeyToSymInl(k);
            if (TY_CLASS(s->ty) == TYC_PTR || TY_CLASS(s->ty) == TYC_UPTR || (s->fl6 & 0x40)) {
                SBVNODE* p = SbvGetOrAddNode(tmp, k);
                unsigned __int64 mask = BIT_masks[k & 63];
                *(unsigned*)((char*)p + 4) |= (unsigned)mask;
                *(unsigned*)((char*)p + 8) |= (unsigned)(mask >> 32);
            }
        }
        SbvMinus(tmp, v);
    }
    HshFPAliasKillVectorsAltered = 0;
    SbvFreeHInl(tmp);
}

// 10b5ffc0 regs: v edi. Remove from v the variables of floating-point type (class 5)
void __fastcall HshCleanupPtrKillVectors(unsigned pas, SBV* v)
{
    SBV* tmp = SbvCreateInl(7);
    if (v) {
        union { SBVITER it; unsigned __int64 align8; } u;
        unsigned k;
        for (k = SbvNextEx(v, &u.it); k != (unsigned)-1; k = SbvNextExInl(&u.it)) {
            if (TY_CLASS(SymKeyToSymInl(k)->ty) == TYC_FLOAT)
                SbvSetBitGInl(k, tmp);
        }
        SbvMinus(tmp, v);
    }
    HshPtrAliasKillVectorsAltered = 0;
    SbvFreeHInl(tmp);
}

// 10b60120 regs: pas eax, v edi. Drop the pointer / float variables from a kill vector once the alias sets of
// that kind were updated (at most 0x32 times per function)
void __fastcall HshCleanupTypedKillVectors(unsigned pas, SBV* v)
{
    if (HshKillCleanupCount < 0x32) {
        HshKillCleanupCount++;
        if (HshPtrAliasKillVectorsAltered && PasPtrIndirTable[PasReal(pas)] == 1) {
            HshCleanupPtrKillVectors(pas, v);
            return;
        }
        if (HshFPAliasKillVectorsAltered && PasFPIndirTable[PasReal(pas)] == 1)
            HshCleanupFPKillVectors(pas, v);
    }
}

// 10b601a0 regs: pas eax. A kill vector of this PAS kind changed: it needs cleaning up again
void __declspec(noinline) __fastcall HshMarkKillVectorsUpdated(unsigned pas)
{
    if (HshPtrAliasKillVectorsAltered == 0 && PasPtrIndirTable[PasReal(pas)] == 1) {
        HshPtrAliasKillVectorsAltered = 1;
        return;
    }
    if (HshFPAliasKillVectorsAltered == 0 && PasFPIndirTable[PasReal(pas)] == 1)
        HshFPAliasKillVectorsAltered = 1;
}

// 10b60210 regs: s ecx. Propagate s's kill vector: to the variables whose value depends on s (the killers it is
// killed by), to the overlapping members of its equivalence class, and to the alias sets it points into
void __fastcall HshUpdateKillVectors(SYM* s)
{
    HSHKILL* k;
    SYM* b;

    for (k = s->killedBy; k; k = k->nextKilled) {
        SYM* killer = k->killer;
        if (SbvOrWithChange(s->killVector, killer->killVector))
            HshUpdateKillVectors(killer);
    }
    b = s->base;
    if (b->hsh && b->base->equivNext) {
        SYM* e;
        for (e = b; e; e = e->equivNext) {
            if (e != s && e->offset < s->offset + s->size && s->offset < e->offset + e->size) {
                if (!e->killVector) {
                    e->killVector = SbvCreateInl(0xb);
                    SbvSetBitGInl(e->key, e->killVector);
                }
                if (SbvOrWithChange(s->killVector, e->killVector))
                    HshUpdateKillVectors(e);
                if (SbvOrWithChange(e->killVector, s->killVector))
                    HshUpdateKillVectors(s);
            }
        }
    }
    if (b->ssr) {
        if (b->kind == SK_GLOBAL || b->kind == SK_GLOBAL8 || (b->fl5 & 2)) {
            PASIDXNODE* n;
            for (n = ((PASIDXNODE**)PASLists)[SSR_PASINDEX(b->ssr)]; n; n = n->next)
                SbvOr(s->killVector, HshAliasIndirKillVector[n->pas]);
        }
    } else {
        HSH* h = b->hsh;
        if (h) {
            if (h->opcode == OPBASED) {
                unsigned pas = h->srcs->u.h.next->u.set.value;      // the OPBASED hash's constant: the PAS index
                PASIDXNODE* n;
                if (HshInMassiveKillComputation && pas <= LastConservativeScopeIndex) {
                    HshBigPasKillVectorSummary = ItfAddBvToPasBvPairs(HshBigPasKillVectorSummary, pas, s->killVector, HSH_PASBV_HEAP);
                    return;
                }
                for (n = ((PASIDXNODE**)PASLists)[pas]; n; n = n->next) {
                    unsigned npas = n->pas;
                    SBV* askv = HshAliasSymKillVector[npas];
                    if (askv)
                        SbvOr(s->killVector, askv);
                    SbvOr(s->killVector, HshAliasIndirKillVector[npas]);
                    HshMarkKillVectorsUpdated(npas);
                }
            } else if (h->opcode == OPCALL ||
                       (h->opcode == OPINTRINSIC && (Intrin_attrs[h->srcs->u.icon.value].flags & 0x1000000))) {
                TUPLE* l;
                for (l = h->srcs; l; l = l->u.h.next) {
                    if (l->u.h.kind == TK_SYMSET) {
                        unsigned pas = l->u.set.value;
                        if (!HshInMassiveKillComputation || pas > LastConservativeScopeIndex) {
                            PASIDXNODE* n;
                            for (n = ((PASIDXNODE**)PASLists)[pas]; n; n = n->next) {
                                unsigned npas = n->pas;
                                SBV* askv = HshAliasSymKillVector[npas];
                                if (askv)
                                    SbvOr(s->killVector, askv);
                                SbvOr(s->killVector, HshAliasIndirKillVector[npas]);
                                HshMarkKillVectorsUpdated(npas);
                            }
                        } else
                            HshBigPasKillVectorSummary = ItfAddBvToPasBvPairs(HshBigPasKillVectorSummary, pas, s->killVector, HSH_PASBV_HEAP);
                    }
                }
            }
        }
    }
}

// 10b604d0 killed edi, killer on the stack. Record that a write to killer kills the hash var killed
void __fastcall HshInsertKill(SYM* killed, SYM* killer)
{
    HSHKILL* k = (HSHKILL*)getmem(0xb, 0x10);
    k->killed = killed;
    k->next = killer->kills;
    killer->kills = k;
    k->killer = killer;
    k->nextKilled = killed->killedBy;
    killed->killedBy = k;
    if (!killed->killVector) {
        killed->killVector = SbvCreateInl(0xb);
        HshSetKillBitInl(killed->key, killed->killVector);
    }
    if (!killer->killVector) {
        killer->killVector = SbvCreateInl(0xb);
        HshSetKillBitInl(killer->key, killer->killVector);
    }
    HshUpdateKillVectors(killed);
}

// 10b605c0 Does the value of leaf a depend on leaf b (a is b, or a hash var whose sources do)?
NOINL
unsigned char __fastcall HshDependsOn(TUPLE* a, TUPLE* b)
{
    if (!HshCmpLeafs(a, b))
        return 1;
    if ((1u << (a->u.h.kind & 31)) & (TK_SYMREF_MASK | TK_MEMREF_MASK)) {
        HSH* h = a->u.sym.u.sym->hsh;
        if (h) {
            TUPLE* s;
            for (s = h->srcs; s; s = s->u.h.next)
                if (HshDependsOn(s, b))
                    return 1;
        }
    }
    return 0;
}
INL

// 10b60620 regs: killed eax, killer ecx. HshInsertKill unless the pair is already recorded
void __fastcall HshAddToKillList(SYM* killer, SYM* killed)
{
    HSHKILL* k;
    for (k = killer->kills; k; k = k->next)
        if (k->killed == killed)
            return;
    HshInsertKill(killed, killer);
}

// 10b60650 regs: s eax. Make the hash var s killable by each variable and alias set its sources read
void __fastcall HshUpdateKillLists(SYM* s)
{
    TUPLE* l;
    for (l = s->hsh->srcs; l; l = l->u.h.next) {
        unsigned m = 1u << l->u.h.kind;
        if (m & TK_SYMREF_MASK) {
            HshAddToKillList(l->u.sym.u.sym, s);
        } else if (m & TK_MEMREF_MASK) {
            HshAddToKillList(l->u.mem.hshVar, s);
        } else if (l->u.h.kind == TK_SYMSET) {
            PAS_WALK(l->u.set.value, sym, {
                SYM* e = sym;
                do {
                    HshAddToKillList(e, s);
                    e = e->equivNext;
                } while (e);
            });
        }
    }
}

// 10b60780 Apply the PAS kill vectors HshUpdateKillVectors queued while HshInMassiveKillComputation was set
void __fastcall HshInjectMassiveData(void)
{
    ITFBVPAIR* p;
    for (p = HshBigPasKillVectorSummary; p; p = p->next) {
        PASIDXNODE* n;
        SBV* bv = p->bv;
        for (n = ((PASIDXNODE**)PASLists)[p->pas]; n; n = n->next) {
            unsigned pas = n->pas;
            SBV* symkv = HshAliasSymKillVector[pas];
            if (symkv)
                SbvOr(bv, symkv);
            SbvOr(bv, HshAliasIndirKillVector[pas]);
            HshMarkKillVectorsUpdated(pas);
        }
    }
}

// 10b607f0 Build the kill lists of every hash var, then apply the queued PAS kill vectors
void __fastcall HshBuildKillLists(void)
{
    unsigned i;
    HSH* h;
    HshInMassiveKillComputation = 1;
    HshBigPasKillVectorSummary = 0;
    for (i = 0; i < 101; i++)
        for (h = HshTable[i]; h; h = h->next)
            HshUpdateKillLists(h->var);
    HshInMassiveKillComputation = 0;
    HshInjectMassiveData();
    // c2's LTCG folded the ignored argument into the callee's global read: no ECX setup at the call site.
    ItfFreePasBvPairs(&HshBigPasKillVectorSummary);
}

// 10b60860 Drop the entries of induction-variable opcodes (OPIVADD..OPIVCONVERT) and their kill links
void __fastcall HshRemoveInductionVariables(void)
{
    unsigned i;
    for (i = 0; i < 101; i++) {
        HSH** prev = &HshTable[i];
        HSH* h;
        for (h = *prev; h; h = h->next) {
            if ((unsigned)(h->opcode - OPIVADD) <= 3) {
                SYM* var;
                HSHKILL* k;
                *prev = h->next;
                var = h->var;
                var->hsh = 0;
                while ((k = var->killedBy) != 0) {
                    HSHKILL** pp;
                    var->killedBy = k->nextKilled;
                    for (pp = &k->killer->kills; *pp != k; pp = &(*pp)->next)
                        ;
                    *pp = k->next;
                }
            } else
                prev = &h->next;
        }
    }
}

// 10b60900 regs: a edi, b esi. 0 when the leaves are equal; float constants must also match exactly under /fp:strict
__declspec(noinline) unsigned char __fastcall HshCmpLeafs(TUPLE* a, TUPLE* b)
{
    if (a->u.h.kind == TK_FCONST && b->u.h.kind == TK_FCONST && ((u8)~(CurFunc->pragstat >> 12) & 1) == 0) {
        if (TupCmpLeafs(a, b) == 0 && _FMexact_match(&b->u.fcon.value, &a->u.fcon.value))
            return 0;
        return 1;
    }
    return (unsigned char)TupCmpLeafs(a, b);
}
