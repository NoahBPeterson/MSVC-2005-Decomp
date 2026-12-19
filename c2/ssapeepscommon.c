// c2.dll ssapeepscommon.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\ssapeepscommon.obj): the SSA-based
// peephole helpers shared by the SSA peepholes: dead memory-store removal (PpSsaDeadStores), redundant load /
// store forwarding through the SSA use vectors (PpSsaIndirLoad / PpSsaIndirStore / PpSsaRegCopy /
// PpSsaRematerialize), the forward-propagation legality test (PpCanPropagateForward) and "CleanSsa", the
// register-and-memory value-equivalence sets that remove redundant loads and copies.
// First draft from Ghidra's output and the disassembly (argument orders read from the asm), then checked statement
// by statement against the disassembly: PpSsaTupRemove's source loop, PpDstUse, PpCanPropagateForward's test order
// and early exits, CleanSsaBegin's argument orders. Status and what blocks the rest: work/fleet/ssapeepscommon.md.
// Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4703 4146 4020 4028 4029 4098 4113 4054 4055 4056 4306 4996 4715 4313)

// ---- field overlays (-> il.h next to LEAFHDR / TMEM / BLOCK / SYM) ----
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define SSA_WORD(t)   ((t)->u.leaf.f0c)         // leaf +0x0c: (ordinal << 2) | tag (1 use, 2 def); instructions too
#define SSA_LVAL(t)   ((t)->u.leaf.pair)        // leaf +0x10: use -> its def leaf; def -> its instruction
#define KIND(t)     ((t)->u.h.kind)
#define KBIT(t)     (1u << KIND(t))
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)           // INSTRHDR +0x10
#define SRC(t)      ((t)->u.instr.src)          // +0x28
#define DST(t)      ((t)->u.instr.dst)          // +0x2c
#define TYPE(t)     ((t)->u.h.type)             // +0x0a
#define TSIZE(t)    (TYPE(t) & 0xfff)
#define LFLAGS(t)   ((t)->u.leaf.lflags)        // +0x14: 0x40 volatile, 0x20 address component
#define LFLAGS2(t)  ((t)->u.leaf.lflags2)       // +0x15: 0x07 segment override, 0x20 memref regs detached, 0x08 ?
#define LSYM(t)     ((t)->u.reg.sym)            // +0x18
#define LREG(t)     ((t)->u.reg.reg)            // +0x1c
#define BBOF(t)     ((BLOCK*)(t)->u.ins.x24.bb) // +0x24 owning block (instructions)
#define MBASE(t)    ((t)->u.mem.base)           // +0x2c
#define MINDEX(t)   ((t)->u.mem.index)          // +0x30
#define MDISP(t)    ((t)->u.mem.disp)           // +0x28
#define MPAS(t)     ((t)->u.mem.pas)            // +0x1c
#define GRPH_FLAG_SEEN 0x100000u                // BLOCK.n.flags bit used by PpCanPropagateForward's walk
#define TCLS(t)     ((unsigned)TYPE(t) >> 12)
#define ISFLT(c)    ((c) == 0xd || (c) == 0xe || (c) == 0xf)
#define ISREF(t)    ((KBIT(t) & 0x66) != 0)     // REG, SYM, EA, INDIR: leaves with an SSA word
// the use vector of the definition a leaf's SSA word names
#define UV(ord)     (SsaUseVector[(unsigned)(ord) >> 2])
#define UVOF_USE(l) UV(SSA_WORD(SSA_LVAL(l)))   // a use leaf's definition
#define UVOF_DEF(l) UV(SSA_WORD(l))             // a definition leaf's own uses
// the "plain load/store" opcodes: OP_MOV 1, 0x125, 0x268, 0x189, 0x269 (0x1fd is the byte-merging variant)
#define IS_MOVOP(o) ((o) == 1 || (o) == 0x125 || (o) == 0x268 || (o) == 0x189 || (o) == 0x269)
#define IS_MOVOP2(o) ((o) == 1 || (o) == 0x125 || (o) == 0x1fd || (o) == 0x189)
#define OPSIDEEFFECT_ 0x2d9

// ---- prototypes of this module (-> c2.h, ssapeepscommon section) ----

// a leaf whose address registers are all SSA-numbered (the store/load candidate test of the dead-store pass)
static int StAddrOk(TUPLE* d)
{
    TUPLE* base = MBASE(d);
    TUPLE* idx = MINDEX(d);
    TUPLE* x;

    if (base == 0)
        x = idx;
    else {
        if (!ISREF(base))
            return 0;
        x = SSA_LVAL(base);
    }
    if (x == 0)
        return 0;
    if (idx != 0 && !(ISREF(idx) && SSA_LVAL(idx) != 0))
        return 0;
    return MPAS(d) != 5;
}

// the same, plus the definition of each address register is no phi (PpSsaStKillDead's kill test)
static int StAddrOkNoPhi(TUPLE* d)
{
    TUPLE* base = MBASE(d);
    TUPLE* idx = MINDEX(d);
    TUPLE* x;

    if (!StAddrOk(d))
        return 0;
    if (base != 0) {
        x = SSA_LVAL(base);
        if (x == 0 || (SSA_WORD(x) & 3) != 2 || SSA_LVAL(x) == 0 || OPC(SSA_LVAL(x)) == 0x2a2)
            return 0;
    }
    if (idx != 0) {
        x = SSA_LVAL(idx);
        if (x == 0 || (SSA_WORD(x) & 3) != 2 || SSA_LVAL(x) == 0 || OPC(SSA_LVAL(x)) == 0x2a2)
            return 0;
    }
    return 1;
}

// remove a dead store's memory destination but keep the instruction for its register result (the second
// destination); shared by PpSsaStCollectCandidates and PpSsaStKillDead
static void StDropMemDst(TUPLE* t)
{
    TUPLE* d = DST(t);
    TUPLE* x;
    TUPLE* prev = 0;
    TUPLE* b;

    SsaRemoveAllUses(t);
    for (x = DST(t); x != 0; x = NEXT(x)) {
        if (x == d)
            break;
        prev = x;
    }
    if (prev == 0)
        DST(t) = NEXT(d);
    else
        NEXT(prev) = NEXT(d);
    if (KBIT(d) & 0x60) {
        b = MBASE(d);
        if (b != 0) {
            LFLAGS(b) &= 0xdf;
            if (!(LFLAGS2(d) & 0x20))
                TupRemoveSrc(t, b);
            else
                TupFree(b);
            MBASE(d) = 0;
        }
        b = MINDEX(d);
        if (b != 0) {
            LFLAGS(b) &= 0xdf;
            if (!(LFLAGS2(d) & 0x20))
                TupRemoveSrc(t, b);
            else
                TupFree(b);
            MINDEX(d) = 0;
        }
    }
    TupFree(d);
    SsaAddAllUses(t);
}

// 0x10ccbd30. Remove stores nothing reads before they are overwritten; repeat while something changed
void __fastcall PpSsaDeadStores(FUNC* f)
{
    STNODE* list;

    if ((unsigned)FgBlockCount < 2000) {
        PpSsaTlFree = 0;
        do {
            list = PpSsaStCollectCandidates(f);
            if (list == 0)
                return;
        } while (PpSsaStKillDead(f, list));
    }
}

// 0x10ccbd60. Does memory operand a (a store's destination) cover everything operand b reads? Same segment and
// scale, same symbol, address registers numbered as the same SSA definitions, b's byte range inside a's.
int __fastcall PpSsaIndir1Covers2(TUPLE* a, TUPLE* b)
{
    TUPLE* ab;
    TUPLE* ai;
    TUPLE* bb;
    TUPLE* bi;

    if ((LFLAGS2(a) ^ LFLAGS2(b)) & 7)
        return 0;
    if ((LFLAGS(a) ^ LFLAGS(b)) & 0xf)
        return 0;
    if (SymCmpSym(a->u.mem.sym, b->u.mem.sym) != 0)
        return 0;
    bb = MBASE(b);
    ab = MBASE(a);
    ai = MINDEX(a);
    if (((bb != 0) + (ab != 0)) == 1)
        return 0;
    bi = MINDEX(b);
    if (((bi != 0) + (ai != 0)) == 1)
        return 0;
    if (ab != 0) {
        if (!(KBIT(ab) & 0x66) || SSA_LVAL(ab) == 0)
            return 0;
        if (!(KBIT(bb) & 0x66) || SSA_LVAL(bb) == 0)
            return 0;
        if ((SSA_WORD(SSA_LVAL(bb)) ^ SSA_WORD(SSA_LVAL(ab))) & 0xfffffffc)
            return 0;
    }
    if (ai != 0) {
        if (!(KBIT(ai) & 0x66) || SSA_LVAL(ai) == 0)
            return 0;
        if (!(KBIT(bi) & 0x66) || SSA_LVAL(bi) == 0)
            return 0;
        if ((SSA_WORD(SSA_LVAL(bi)) ^ SSA_WORD(SSA_LVAL(ai))) & 0xfffffffc)
            return 0;
    }
    if (MDISP(a) <= MDISP(b))
        return (int)(TSIZE(a) + MDISP(a)) >= (int)(TSIZE(b) + MDISP(b));
    return 0;
}

// 0x10ccbea0. Walk each block forward collecting stores `[mem] = reg` that might be dead (candidates); a later
// instruction that reads the location drops the candidate, one that overwrites all of it kills the store.
// Returns the list of candidates that survived their block (0 = none).
STNODE* __fastcall PpSsaStCollectCandidates(FUNC* f)
{
    GRNODE* gb;
    STNODE* head = 0;
    unsigned nextPas = NextPasIndex;

    for (gb = f->fg->g.first; gb != 0; gb = gb->next) {
        BLOCK* b = (BLOCK*)gb;
        STNODE* mark = head;
        TUPLE* t;
        STNODE** pp;
        STNODE* p;

        for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
            STNODE** cur;
            TUPLE* d;

            if (!(t->u.h.iflags & 1))
                continue;
            // the candidates added earlier in this block against t
            cur = &head;
            while (*cur != mark) {
                STNODE* c = *cur;
                TUPLE* ci = c->t;
                TUPLE* cd = DST(ci);
                TUPLE* s;
                int gone = 0;

                for (s = SRC(t); s != 0; s = NEXT(s)) {
                    unsigned char k = KIND(s);
                    if (k == TK_INDIR || k == TK_SYMSET || k == TK_SYM) {
                        if (ItfPartialInterf(s, cd)) {      // t reads the stored location
                            *cur = c->next;
                            c->next = PpSsaTlFree;
                            PpSsaTlFree = c;
                            gone = 1;
                            break;
                        }
                        if (k == TK_INDIR && KIND(cd) == TK_INDIR) {
                            if (nextPas <= MPAS(s) && nextPas <= MPAS(cd) &&
                                PASMap[MPAS(s) - nextPas].valnum == PASMap[MPAS(cd) - nextPas].valnum)
                                AT8(ci, 0x1c) = 0;      // same pointer value: no longer a candidate
                        }
                    }
                }
                if (gone)
                    continue;
                if ((LFLAGS2(cd) & 7) == 0 && StAddrOk(cd)) {
                    for (d = DST(t); d != 0; d = NEXT(d)) {
                        if (KIND(d) == TK_INDIR && PpSsaIndir1Covers2(d, cd)) {
                            // t overwrites the candidate's memory: the stored value is dead
                            if (NEXT(cd) != 0 && KIND(NEXT(cd)) == TK_REG && KIND(SRC(ci)) == TK_REG)
                                StDropMemDst(ci);
                            else
                                PpSsaTupRemove(ci);
                            *cur = c->next;
                            c->next = PpSsaTlFree;
                            PpSsaTlFree = c;
                            nextPas = NextPasIndex;
                            gone = 1;
                            break;
                        }
                        nextPas = NextPasIndex;
                    }
                }
                if (gone)
                    continue;
                cur = &c->next;
            }
            // t itself as a new candidate: a plain store of a register to memory
            if (IS_MOVOP(OPC(t)) && KIND(SRC(t)) == TK_REG) {
                d = DST(t);
                if (KIND(d) == TK_INDIR && (LFLAGS2(d) & 7) == 0 && StAddrOk(d)) {
                    unsigned pas = MPAS(d);
                    char se = TupQuerySideEffectHelper(d, 1);
                    TUPLE* base = MBASE(d);
                    if (se == 0 && pas != 3 &&
                        (PpSsaPostColor != 0 || base == 0 || KIND(base) != TK_REG || LREG(base)->kind != SK_REG)) {
                        STNODE* n;
                        if (PpSsaTlFree == 0) {
                            n = (STNODE*)getmem(7, 8);
                            nextPas = NextPasIndex;
                        } else {
                            n = PpSsaTlFree;
                            PpSsaTlFree = n->next;
                        }
                        AT8(t, 0x1c) = 1;
                        n->next = head;
                        n->t = t;
                        head = n;
                    }
                }
            }
        }
        // drop the candidates of this block that were disqualified (mark cleared)
        pp = &head;
        p = head;
        while (p != mark) {
            if (AT8(p->t, 0x1c) == 0) {
                *pp = p->next;
                p->next = PpSsaTlFree;
                PpSsaTlFree = p;
            } else
                pp = &p->next;
            p = *pp;
        }
    }
    return head;
}

// 0x10ccc2c0. Backward liveness over the candidate stores: a store is live at a block end if a later read may
// see it before an overwrite. Stores dead at their own block's end are removed. Returns 1 if any was removed.
int __fastcall PpSsaStKillDead(FUNC* f, STNODE* cands)
{
    unsigned n = FgBlockCount;
    SBV** inSet;        // per block: candidates live at entry
    SBV** genSet;       // per block: candidates read before overwritten in the block
    SBV** outSet;       // per block: candidates live at exit
    SBV* s1;            // scratch set
    SBV* s2;            // the candidates that are live at the function exit
    STNODE* c;
    GRNODE* gb;
    unsigned i, k;
    int changed;
    int removed = 0;

    for (c = cands; c != 0; c = c->next)
        ;
    inSet = (SBV**)_alloca(n * 4);
    genSet = (SBV**)_alloca(n * 4);
    outSet = (SBV**)_alloca(n * 4);
    for (i = 0; i < FgBlockCount; i++) {
        inSet[i] = SbvCreateInl(7);
        genSet[i] = SbvCreateInl(7);
        outSet[i] = SbvCreateInl(7);
    }
    s1 = SbvCreateInl(7);
    s2 = SbvCreateInl(7);
    k = 0;
    for (c = cands; c != 0; c = c->next) {
        if (!ItfIsOnlyStackSymPas(MPAS(DST(c->t))))
            SbvSetBitInl(k, s2);        // a store to anything but the stack is live at the exit
        k++;
    }
    // block-local sets, walking each block backward
    for (gb = f->fg->g.last; gb != 0; gb = gb->prev) {
        BLOCK* b = (BLOCK*)gb;
        TUPLE* t;
        unsigned nextPas;

        SbvFreeListInl(s1);
        nextPas = NextPasIndex;
        for (t = PREV(b->end); t != b->first; t = PREV(t)) {
            TUPLE* d;
            TUPLE* s;
            if (!(t->u.h.iflags & 1))
                continue;
            for (d = DST(t); d != 0; d = NEXT(d)) {
                if (KIND(d) == TK_INDIR && (LFLAGS2(d) & 7) == 0 && StAddrOkNoPhi(d)) {
                    k = 0;
                    for (c = cands; c != 0; c = c->next) {
                        if (PpSsaIndir1Covers2(d, DST(c->t)))
                            SbvClrBitInl(s1, k);
                        k++;
                    }
                }
            }
            for (s = SRC(t); s != 0; s = NEXT(s)) {
                unsigned char sk = KIND(s);
                if (sk == TK_INDIR || sk == TK_SYMSET || sk == TK_SYM) {
                    k = 0;
                    for (c = cands; c != 0; c = c->next) {
                        TUPLE* cd = DST(c->t);
                        if (ItfPartialInterf(s, cd) ||
                            (KIND(s) == TK_INDIR && KIND(cd) == TK_INDIR && nextPas <= MPAS(s) && nextPas <= MPAS(cd) &&
                             PASMap[MPAS(s) - nextPas].valnum == PASMap[MPAS(cd) - nextPas].valnum))
                            SbvSetBitInl(k, s1);
                        k++;
                    }
                }
            }
        }
        SbvCopy(s1, genSet[b->number]);
    }
    // iterate to a fixed point: out = union of the successors' in; in = out | gen
    do {
        changed = 0;
        for (gb = f->fg->g.last; gb != 0; gb = gb->prev) {
            BLOCK* b = (BLOCK*)gb;
            GREDGE* e = gb->succs;
            SBVNODE* p;
            SBVNODE* q;
            int same = 1;

            if (e == 0)
                SbvCopy(s2, s1);
            else {
                int first = 1;
                for (; e != 0; e = e->next_succ) {
                    BLOCK* sb = (BLOCK*)e->dst;
                    if (first) {
                        SbvCopy(inSet[sb->number], s1);
                        first = 0;
                    } else
                        SbvOr(inSet[sb->number], s1);
                }
            }
            SbvCopy(s1, outSet[b->number]);
            SbvOr(genSet[b->number], s1);
            q = inSet[b->number]->head;
            for (p = s1->head; p != 0; p = p->next) {
                if (q == 0 || p->base != q->base || p->bits != q->bits) {
                    same = 0;
                    break;
                }
                q = q->next;
            }
            if (same && q != 0)
                same = 0;
            if (!same) {
                SbvCopy(s1, inSet[b->number]);
                changed = 1;
            }
        }
    } while (changed);
    // a candidate not live at the end of its own block is dead
    k = 0;
    for (c = cands; c != 0; ) {
        TUPLE* t = c->t;
        STNODE* nx = c->next;

        if (!SbvTestBitInl(outSet[BBOF(t)->number], k)) {
            TUPLE* d = DST(t);
            if (NEXT(d) != 0 && KIND(NEXT(d)) == TK_REG && KIND(SRC(t)) == TK_REG)
                StDropMemDst(t);
            else
                PpSsaTupRemove(t);
            removed = 1;
        }
        c->next = PpSsaTlFree;
        PpSsaTlFree = c;
        k++;
        c = nx;
    }
    for (i = n; i != 0; i--) {
        SbvFreeInl(inSet[n - i]);
        SbvFreeInl(genSet[n - i]);
        SbvFreeInl(outSet[n - i]);
    }
    SbvFreeInl(s1);
    SbvFreeInl(s2);
    return removed;
}

// 0x10cccc90. t = `reg = reg` dummy with no uses: delete it; *pnext = the tuple to continue from
__declspec(noinline) int __fastcall PpSsaRemoveDummyAssign(TUPLE* t, TUPLE** pnext)
{
    int r = 0;

    if (NEXT(DST(t)) != 0)
        return 0;
    if (UVOF_DEF(DST(t)).count == 0) {
        if (PpSsaMdCanDelete(t) != 0) {
            *pnext = NEXT(t);
            PpSsaTupRemove(t);
            r = 1;
        }
    }
    return r;
}

// 0x10cccce0. t = `dst = src` register copy: replace each use of dst by src where legal; delete t if it
// ends up with no uses
int __fastcall PpSsaRegCopy(TUPLE* t, TUPLE** pnext)
{
    unsigned ord;
    unsigned i = 0;
    int changed = 0;
    TUPLE* d = DST(t);

    if (NEXT(d) != 0)
        return 0;
    ord = SSA_WORD(d);
    {
        while (i < (unsigned)UV(ord).count) {
            TUPLE** slot = UV(ord).uses[i].slot;
            TUPLE* use = UV(ord).uses[i].instr;
            TUPLE* ul = *slot;      // the use leaf

            if (KIND(ul) == TK_REG && LREG(ul)->kind == SK_REG && OPC(use) != 0x2d9 && OPC(use) != 0x2b7 &&
                OPC(use) != 0x2b8 && OPC(use) != 0x2a2 && OPC(use) != 0x2a3) {
                unsigned short ty = TYPE(ul);
                TUPLE* src = SRC(t);
                if (MdmCanResizeRegisterToSize(LREG(src), ty & 0xfff) && MdmCanReplaceRegWithReg(use, LREG(src)) &&
                    (ty & 0xfff) <= TSIZE(d) && !PpDstUse(use, ul) && PpSsaMdSubstWorthIt(use, ul, src) &&
                    PpCanPropagateForward(src, t, use)) {
                    PpSsaTupReplaceSrc(use, SRC(t), *slot);
                    changed = 1;
                    *pnext = BBOF(t)->end;
                }
            }
            if (UV(ord).uses[i].slot == slot)
                i++;
        }
    }
    if (UV(ord).count == 0 && PpSsaMdCanDelete(t)) {
        *pnext = NEXT(t);
        PpSsaTupRemove(t);
        changed = 1;
    }
    return changed;
}

// 0x10ccce90. t = `reg = [mem]`: through the uses of mem's address register find another instruction that
// loads or stores the same location and forward its register instead of loading again
int __fastcall PpSsaIndirLoad(TUPLE* t, TUPLE** pnext)
{
    TUPLE* mem = SRC(t);
    TUPLE* base;
    TUPLE* idx;
    TUPLE* a;
    unsigned ord;
    unsigned i;
    unsigned tsize;

    if (LFLAGS(mem) & 0x40)
        return 0;
    base = MBASE(mem);
    idx = MINDEX(mem);
    a = 0;
    if (base != 0 && ISREF(base) && SSA_LVAL(base) != 0)
        a = base;
    if (idx != 0 && ISREF(idx) && SSA_LVAL(idx) != 0 &&
        (a == 0 || UV(SSA_WORD(a)).count > UV(SSA_WORD(idx)).count))
        a = idx;
    if (a == 0)
        return 0;
    ord = SSA_WORD(SSA_LVAL(a));
    if ((unsigned)UV(ord).count > 0x100 || (unsigned)UV(ord).count > 0x40)
        return 0;
    tsize = TSIZE(t);
    if (UV(ord).count == 0)
        return 0;
    for (i = 0; i < (unsigned)UV(ord).count; i++) {
        TUPLE** slot = UV(ord).uses[i].slot;
        TUPLE* u = UV(ord).uses[i].instr;
        unsigned op = OPC(u);
        TUPLE* p;

        // (A) u = `reg2 = [mem2]` loads the same location: t becomes a copy of reg2
        if ((op == 1 || op == 0x125 || op == 0x1fd || op == 0x189) && KIND(DST(u)) == TK_REG &&
            (KIND(SRC(u)) == TK_SYM || KIND(SRC(u)) == TK_INDIR) && KIND(SRC(u)) == TK_INDIR &&
            PpSsaIndir1Covers2(SRC(u), mem) && MDISP(SRC(u)) == MDISP(mem) && !(LFLAGS(SRC(u)) & 0x40) &&
            TSIZE(u) <= tsize && u != t) {
            unsigned ucls = TCLS(u);
            unsigned tcls = TCLS(t);
            if (MdmCanReplaceMemWithReg(t, SRC(t), 0) && ISFLT(ucls) == ISFLT(tcls) && OPC(t) != 0x1fc &&
                OPC(t) != 0x1fd && (ucls == 5) == (tcls == 5) && LREG(DST(u))->offset == 0 &&
                PpSsaTupDominatesIndir(u, t, 0, mem) && !PpDstUse(t, SRC(t)) &&
                PpCanPropagateForward(DST(u), u, t) && PpCanPropagateForward(SRC(u), u, t) &&
                !PpSsaDefInSdsuChain(SRC(u)) && !(t->u.h.iflags & 4) && !(u->u.h.iflags & 4)) {
                if (UVOF_DEF(DST(u)).count != 0) {
                    TUPLE** s0 = UVOF_DEF(DST(u)).uses[0].slot;
                    TUPLE* leaf = *s0;
                    if (MdmCanResizeRegisterToSize(LREG(leaf), TSIZE(DST(t)))) {
                        TUPLE* cp = TupCopy(leaf);
                        PpSsaTupReplaceSrc(t, cp, SRC(t));
                        *pnext = t;
                        return 1;
                    }
                }
                goto next;
            }
        }
        // (B) u = `[mem2] = reg2` stores the same location: t becomes a copy of reg2
        if (IS_MOVOP(OPC(u)) && KIND(SRC(u)) == TK_REG && (KIND(DST(u)) == TK_SYM || KIND(DST(u)) == TK_INDIR) &&
            KIND(DST(u)) == TK_INDIR && TSIZE(u) <= tsize && slot != &SRC(u) &&
            MdmCanResizeRegisterToSize(LREG(SRC(u)), TSIZE(SRC(t))) && MDISP(DST(u)) == MDISP(mem) &&
            ((TYPE(DST(u)) & 0xf000) == 0x5000) == ((TYPE(mem) & 0xf000) == 0x5000) && !(LFLAGS(SRC(u)) & 0x40) &&
            ISFLT(TCLS(u)) == ISFLT(TCLS(t)) && LREG(SRC(u))->offset == 0 &&
            MdmCanReplaceMemWithReg(u, SRC(u), 0) && OPC(t) != 0x1fc && OPC(t) != 0x1fd &&
            PpSsaIndir1Covers2(DST(u), SRC(t)) && PpSsaTupDominatesIndir(u, t, 0, mem) && !PpDstUse(t, SRC(t)) &&
            PpCanPropagateForward(SRC(u), u, t) && PpCanPropagateForward(DST(u), u, t) &&
            !PpSsaDefInSdsuChain(SRC(u)) && !(t->u.h.iflags & 4) && !(u->u.h.iflags & 4)) {
            if (((TYPE(u) & 0xf000) == 0x5000) == ((TYPE(t) & 0xf000) == 0x5000)) {
                TUPLE* cp = TupCopy(SRC(u));
                PpSsaTupReplaceSrc(t, cp, SRC(t));
                *pnext = t;
                return 1;
            }
            goto next;
        }
        // (C) u reads the loaded location in another memory operand: u uses t's register instead
        if (u != t) {
            for (p = SRC(u); p != 0; p = NEXT(p)) {
                if (KIND(p) == TK_INDIR && !(LFLAGS(p) & 0x40) && KIND(u) == TK_INSTR && TSIZE(u) <= tsize &&
                    MdmCanResizeRegisterToSize(LREG(DST(t)), TSIZE(p)) && KIND(DST(t)) == TK_REG &&
                    (TCLS(u) == 5) == (TCLS(t) == 5) && MdmCanReplaceMemWithReg(u, p, 0) && OPC(u) != 0x1fc &&
                    OPC(u) != 0x1fd && MDISP(p) == MDISP(mem) && ISFLT(TCLS(u)) == ISFLT(TCLS(t)) &&
                    PpSsaIndir1Covers2(SRC(t), p) && !PpDstUse(t, SRC(t)) && PpSsaTupDominatesIndir(t, u, 0, mem) &&
                    PpCanPropagateForward(SRC(t), t, u) && PpCanPropagateForward(DST(t), t, u) &&
                    !PpSsaDefInSdsuChain(SRC(u)) && !(t->u.h.iflags & 4) && !(u->u.h.iflags & 4)) {
                    TUPLE* cp = TupCopy(DST(t));
                    SSA_WORD(cp) = 0;
                    SSA_LVAL(cp) = DST(t);
                    PpSsaTupReplaceSrc(u, cp, p);
                    *pnext = t;
                    return 1;
                }
            }
        }
    next:;
    }
    return 0;
}

// 0x10ccd5e0. t = `[mem] = reg`: other instructions that read the stored location through mem's address
// register use reg instead of loading it back
int __fastcall PpSsaIndirStore(TUPLE* t, TUPLE** pnext)
{
    TUPLE* mem;
    TUPLE* base;
    TUPLE* idx;
    TUPLE* a;
    unsigned ord;
    unsigned i;
    TUPLE* dst = DST(t);

    if (!(KIND(SRC(t)) == TK_REG && SSA_LVAL(SRC(t)) != 0))
        return 0;
    mem = dst;
    if ((LFLAGS(mem) & 0x40) || (LFLAGS2(mem) & 8))
        return 0;
    base = MBASE(mem);
    idx = MINDEX(mem);
    a = 0;
    if (base != 0 && ISREF(base) && SSA_LVAL(base) != 0)
        a = base;
    if (idx != 0 && ISREF(idx) && SSA_LVAL(idx) != 0 &&
        (a == 0 || UV(SSA_WORD(a)).count > UV(SSA_WORD(idx)).count))
        a = idx;
    if (a == 0)
        return 0;
    ord = SSA_WORD(SSA_LVAL(a));
    {
    unsigned tsize = TSIZE(t);
    if ((unsigned)UV(ord).count > 0x100 || UV(ord).count == 0)
        return 0;
    i = 0;
    while (i < (unsigned)UV(ord).count) {
        TUPLE* u = UV(ord).uses[i].instr;
        TUPLE* p;
        i++;

        if (u == t)
            continue;
        for (p = SRC(u); p != 0; p = NEXT(p)) {
            if (KIND(p) == TK_INDIR && !(LFLAGS(p) & 0x40) && KIND(u) == TK_INSTR && TSIZE(u) <= tsize) {
                unsigned ucls = TCLS(u);
                unsigned tcls = TCLS(t);
                if ((ucls == 5) == (tcls == 5) && ISFLT(ucls) == ISFLT(tcls) && PpSsaIndir1Covers2(mem, p) &&
                    MDISP(p) == MDISP(mem) && ((TYPE(p) & 0xf000) == 0x5000) == ((TYPE(mem) & 0xf000) == 0x5000) &&
                    MdmCanReplaceMemWithReg(u, p, 0) && OPC(u) != 0x1fc && OPC(u) != 0x1fd &&
                    MdmCanResizeRegisterToSize(LREG(SRC(t)), TSIZE(p)) && PpSsaTupDominatesIndir(t, u, 0, mem) &&
                    PpCanPropagateForward(dst, t, u) && PpCanPropagateForward(SRC(t), t, u) &&
                    !PpSsaDefInSdsuChain(SRC(t)) && !(t->u.h.iflags & 4) && !(u->u.h.iflags & 4)) {
                    TUPLE* cp = TupCopy(SRC(t));
                    PpSsaTupReplaceSrc(u, cp, p);
                    *pnext = t;
                    return 1;
                }
            }
        }
    }
    return 0;
    }
}

// 0x10ccd8b0. Keep leaf's definition alive past the removal of instr's use of it: insert an OPSIDEEFFECT
// tuple after instr that uses it (only for SDSU-tracked symbols and volatile registers)
void __fastcall PpSsaCreateSideEffect(TUPLE* leaf, TUPLE* instr)
{
    if ((SdsuIsValid != 0 && (KBIT(leaf) & 6) && LSYM(leaf)->def != 0) ||
        (KIND(leaf) == TK_REG && (LSYM(leaf)->fl7 & 0x40))) {
        unsigned short line = (unsigned short)LineOffset;
        TUPLE* n = TupAlloc(TK_EHINSTR);

        n->u.h.iflags |= 1;
        TYPE(n) = TYPE(leaf);
        OPC(n) = OPSIDEEFFECT_;
        n->u.ins.line = line;
        TupAppendSrc(n, leaf);
        SSA_WORD(SRC(n)) &= 0xfffffffcu;
        SSA_WORD(SRC(n)) &= 3u;
        SSA_LVAL(SRC(n)) = leaf;
        NEXT(n) = NEXT(instr);
        NEXT(instr) = n;
        PREV(n) = instr;
        PREV(NEXT(n)) = n;
        SsaAddAllUses(n);
        n->u.ins.x24.bb = instr->u.ins.x24.bb;
    }
}

// 0x10ccd960. Delete instruction t and fix up the SSA use vectors; sources whose definitions become unused are
// deleted in turn (or kept alive by a side-effect tuple)
void __fastcall PpSsaTupRemove(TUPLE* t)
{
    TUPLE* d;
    TUPLE* l;
    TUPLE** slot;

    d = DST(t);
    if (PpSsaPostColor == 0 && d != 0 && KIND(d) == TK_REG && LREG(d)->kind == SK_REG) {
        // before register allocation a write to a physical register stays visible: keep its definitions
        do {
            if (((SdsuIsValid != 0 && (KBIT(d) & 6) && LSYM(d)->def != 0) ||
                 (KIND(d) == TK_REG && (LSYM(d)->fl7 & 0x40))) &&
                UVOF_DEF(d).count == 0)
                PpSsaCreateSideEffect(d, t);
            d = NEXT(d);
        } while (d != 0);
        return;
    }
    slot = &SRC(t);
    l = SRC(t);
    for (;;) {
        TUPLE* def;
        TUPLE* instr;
        TUPLE* x;
        SSAUSEVEC* v;
        int n, i;
        SSAUSE* p;

        if (l == 0) {
            TupRemove(t);
            return;
        }
        def = SSA_LVAL(l);
        if (def == 0 || (SSA_WORD(def) & 3) != 2 || (instr = SSA_LVAL(def)) == 0) {
            slot = (TUPLE**)l;
            l = NEXT(l);
            continue;
        }
        v = &UV(SSA_WORD(def));
        n = v->count;
        i = 0;
        for (p = v->uses; p->slot != slot; p++) {
            i++;
        }
        memmove(p, p + 1, (n - i) * 8 - 8);
        v->count = n - 1;
        if (v->count == 0) {
            if (TupQuerySideEffectHelper(instr, 1) == 0 && PpSsaMdCanDelete(instr)) {
                for (x = DST(instr); x != 0; x = NEXT(x)) {
                    if (!ISREF(x) || SSA_LVAL(x) == 0)
                        break;
                    if (UVOF_DEF(x).count != 0 && (UVOF_DEF(x).count > 1 || OPC(UVOF_DEF(x).uses[0].instr) != 0x2d9))
                        break;
                }
                if (x != 0) {
                    PpSsaCreateSideEffect(def, instr);
                } else {
                    for (x = DST(instr); x != 0; x = NEXT(x)) {
                        if (UVOF_DEF(x).count != 0) {
                            TUPLE* se = UVOF_DEF(x).uses[0].instr;

                            SsaRemoveAllUses(se);
                            TupRemove(se);
                        }
                    }
                    PpSsaTupRemove(instr);
                }
            } else
                PpSsaCreateSideEffect(def, instr);
        }
        slot = (TUPLE**)l;
        l = NEXT(l);
    }
}

// 0x10ccdb70. First tuple in [from, to] that redefines or clobbers leaf (killer instructions, destinations that
// interfere with it or with its address registers), or 0
TUPLE* __fastcall PpSsaDefInRange(TUPLE* from, TUPLE* to, TUPLE* leaf)
{
    TUPLE* limit = NEXT(to);
    int isIndir = (KIND(leaf) == TK_INDIR);
    TUPLE* p = from;

    if (p == limit)
        return 0;
    do {
        int skip = 0;

        if (KIND(leaf) == TK_REG && LREG(leaf)->kind == SK_REG) {
            if (GrgKillerTuple(p))
                return p;
            if (KIND(p) == TK_EHINSTR && OPC(p) != OPSIDEEFFECT_)
                skip = 1;
        }
        if (!skip && ((p->u.h.iflags & 1) || OPC(p) == OPSIDEEFFECT_)) {
            TUPLE* d;
            for (d = DST(p); d != 0; d = NEXT(d)) {
                if (ItfPartialInterf(d, leaf))
                    return p;
                if (isIndir) {
                    if (MBASE(leaf) != 0 && ItfPartialInterf(d, MBASE(leaf)))
                        return p;
                    if (MINDEX(leaf) != 0 && ItfPartialInterf(d, MINDEX(leaf)))
                        return p;
                }
            }
        }
        p = NEXT(p);
    } while (p != limit);
    return 0;
}

// 0x10ccdc40. Walk back through b's predecessors: 1 if no block on the way defines leaf
int __fastcall PpCanPropagateForwardStep(TUPLE* leaf, BLOCK* b)
{
    GREDGE* e;
    BLOCK* pb;

    if (PpSsaDefInRange(b->first, b->end, leaf) != 0)
        return 0;
    b->n.flags |= GRPH_FLAG_SEEN;
    for (e = b->n.preds; e != 0; e = e->next_pred) {
        pb = (BLOCK*)e->src;
        if (!(pb->n.flags & GRPH_FLAG_SEEN) && !PpCanPropagateForwardStep(leaf, pb))
            return 0;
    }
    return 1;
}

// 0x10ccdca0. May leaf (defined by def) be used at instruction use instead of at def: nothing between
// redefines it (on every path, blocks walked backward from use's block to def's)
int __fastcall PpCanPropagateForward(TUPLE* leaf, TUPLE* def, TUPLE* use)
{
    unsigned kb = KBIT(leaf);
    BLOCK* bd = BBOF(def);
    BLOCK* bu = BBOF(use);
    TUPLE* from;
    TUPLE* to;
    GRNODE* g;
    GREDGE* e;

    if (kb & 0x380)             // constants may always move
        return 1;
    if (OPC(use) == 0x2a2 || OPC(use) == 0x2a3)
        return 0;
    if (PpSsaPostColor == 0 && KIND(leaf) == TK_REG && LREG(leaf)->kind == SK_REG) {
        unsigned short cls = TYPE(leaf) >> 12;
        TUPLE* lv;
        TUPLE* lvDef;
        if (cls != 6 && cls != 7 && LSYM(leaf)->base->equivNext == 0 && LSYM(leaf)->kind != SK_REG &&
            (lv = SSA_LVAL(leaf)) != 0 && (SSA_WORD(lv) & 3) == 2 && (lvDef = SSA_LVAL(lv)) != 0 &&
            LSYM(lvDef)->kind != SK_REG && BBOF(def) == BBOF(use))
            return ItfDefInRange(def, use->u.ins.prev, leaf) == 0;
        return 0;
    }
    if (((SdsuIsValid != 0 && (kb & 6) && LSYM(leaf)->def != 0) ||
         (KIND(leaf) == TK_REG && (LSYM(leaf)->fl7 & 0x40))) &&
        LREG(leaf)->base == LSYM(leaf)->base)
        return 1;
    // not a simple load/store def: its destinations must not overwrite its own sources
    if (IS_MOVOP(OPC(def)) && KIND(SRC(def)) == TK_REG && (KIND(DST(def)) == TK_SYM || KIND(DST(def)) == TK_INDIR)) {
        ;
    } else if (SSA_LVAL(leaf) != 0 && def == SSA_LVAL(leaf) && DST(def) != 0) {
        TUPLE* dd;
        for (dd = DST(def); dd != 0; dd = NEXT(dd)) {
            TUPLE* ss;
            for (ss = SRC(def); ss != 0; ss = NEXT(ss))
                if (ItfPartialInterf(dd, ss))
                    return 0;
        }
    }
    from = NEXT(def);
    if (bd == bu) {
        to = use;
        if (from != use && OPC(use) != 0x298)
            to = PREV(use);
        return PpSsaDefInRange(from, to, leaf) == 0;
    }
    if (PpSsaDefInRange(from, bd->end, leaf) != 0)
        return 0;
    to = use;
    if (OPC(use) != 0x298) {
        int atUse = 0;
        if (PpSsaPostColor == 0) {
            if (KIND(leaf) == TK_REG && LREG(leaf)->kind == SK_REG)
                atUse = 1;
            else if (KIND(leaf) == TK_INDIR) {
                TUPLE* mb = MBASE(leaf);
                TUPLE* mi = MINDEX(leaf);
                if (mb != 0 && KIND(mb) == TK_REG && LREG(mb)->kind == SK_REG)
                    atUse = 1;
                else if (mi != 0 && KIND(mi) == TK_REG && LREG(mi)->kind == SK_REG)
                    atUse = 1;
            }
        }
        if (!atUse)
            to = PREV(use);
    }
    if (PpSsaDefInRange(bu->first, to, leaf) != 0)
        return 0;
    // clear the "seen" mark on the blocks that follow def's block (and, after allocation, those it dominates)
    for (g = bd->n.next; g != 0; g = g->next)
        g->flags &= ~GRPH_FLAG_SEEN;
    if (PpSsaPostColor != 0) {
        for (g = ((BLOCK*)BBOF(def))->n.prev; g != 0; g = g->prev) {
            BLOCK* gbk = (BLOCK*)g;
            if (gbk->dom->bits[(unsigned)bd->number >> 6] & BIT_masks[bd->number & 63])
                g->flags &= ~GRPH_FLAG_SEEN;
        }
    }
    bd->n.flags |= GRPH_FLAG_SEEN;
    for (e = bu->n.preds; e != 0; e = e->next_pred) {
        BLOCK* pb = (BLOCK*)e->src;
        if (!(pb->n.flags & GRPH_FLAG_SEEN) && !PpCanPropagateForwardStep(leaf, pb))
            return 0;
    }
    return 1;
}

// 0x10ccdfb0. Does one of instr's destinations partially overlap leaf (or, for a memory leaf, one of its
// address registers)?
int __fastcall PpDstUse(TUPLE* instr, TUPLE* leaf)
{
    TUPLE* d;
    int isIndir = (KIND(leaf) == TK_INDIR);

    for (d = DST(instr); d != 0; d = NEXT(d)) {
        if (isIndir) {
            if ((MBASE(leaf) != 0 && ItfPartialInterf(MBASE(leaf), d)) ||
                (MINDEX(leaf) != 0 && ItfPartialInterf(MINDEX(leaf), d)))
                return 1;
        } else if (ItfPartialInterf(d, leaf) != 0) {
            return 1;
        }
    }
    return 0;
}

// 0x10cce010. The use leaf's SDSU symbol now spans more than its single definition: forget the single def of
// every overlapping member of its equivalence class
void __declspec(noinline) __fastcall PpSsaTupExtendSrc(TUPLE* leaf, TUPLE* unused)
{
    if (SdsuIsValid != 0 && (KBIT(leaf) & 6) && LSYM(leaf)->def != 0) {
        SYM* s = LSYM(SSA_LVAL(leaf));
        SYM* m = s->base;

        if (m->equivNext == 0) {
            s->def = 0;
            return;
        }
        for (; m != 0; m = m->equivNext) {
            if (m == s)
                m->def = 0;
            else if (m->offset < s->size + s->offset && s->offset < m->size + m->offset)
                m->def = 0;
        }
    }
}

// 0x10cce080. Replace use leaf old in instr by newLeaf (retyped to old's type when the sizes differ), keeping
// the SSA use vectors current
void __fastcall PpSsaTupReplaceSrc(TUPLE* instr, TUPLE* newLeaf, TUPLE* oldLeaf)
{
    int off = 0;
    SsaRemoveAllUses(instr);
    PpSsaTupExtendSrc(newLeaf, oldLeaf);
    if (((TYPE(newLeaf) ^ TYPE(oldLeaf)) & 0xfff) != 0 && KIND(newLeaf) != TK_ICONST) {
        newLeaf = TupCopy(newLeaf);
        if (KIND(oldLeaf) == TK_REG && LREG(oldLeaf)->kind == SK_REG) {
            off = LREG(oldLeaf)->offset;
            off = (off + ((off >> 31) & 7)) >> 3;
        }
        SzoRetypeLeaf(newLeaf, TYPE(oldLeaf), off);
    }
    TupReplaceSrcMemOpt(instr, oldLeaf, newLeaf);
    SsaAddAllUses(instr);
}

// 0x10cce100. Does a execute before b (a dominates b) with nothing between that writes mem? Different blocks:
// a's block dominates b's. Same block: scan forward at most 100 tuples.
int __fastcall PpSsaTupDominatesIndir(TUPLE* a, TUPLE* b, unsigned long unused, TUPLE* mem)
{
    BLOCK* ba = BBOF(a);
    BLOCK* bb = BBOF(b);
    TUPLE* end;
    unsigned n;

    if (ba != bb) {
        unsigned long long* bits = bb->dom->bits;
        unsigned char r = (bits[(unsigned)ba->number >> 6] & BIT_masks[ba->number & 63]) != 0;
        return r;
    }
    end = ba->end;
    for (n = 0; n < 100; n++) {
        if (a == b)
            return 1;
        if (a == end)
            return 0;
        if (n > 0) {
            unsigned op = OPC(a);
            if ((IS_MOVOP(op) && KIND(SRC(a)) == TK_REG && (KIND(DST(a)) == TK_SYM || KIND(DST(a)) == TK_INDIR) &&
                 KIND(DST(a)) == TK_INDIR) ||
                KIND(a) == TK_CALL) {
                TUPLE* d;
                for (d = DST(a); d != 0; d = NEXT(d))
                    if (ItfPartialInterf(d, mem))
                        return 0;
            }
        }
        a = NEXT(a);
    }
    return 0;
}

// 0x10cce210. Is the SDSU single definition of leaf's symbol an instruction that also reads leaf's register?
int __fastcall PpSsaDefInSdsuChain(TUPLE* leaf)
{
    TUPLE* def;

    if (SdsuIsValid != 0 && (KBIT(leaf) & 6) && (def = LSYM(leaf)->def) != 0 && DST(def) != 0) {
        TUPLE* p;
        for (p = SRC(def); p != 0 && !(KIND(p) == TK_REG && LREG(p) == LREG(leaf)); p = NEXT(p))
            ;
        return p != 0;
    }
    return 0;
}

// 0x10cce260. Allocate the CleanSsa tables (one value slot per definition ordinal; per tracked register and block
// the Gen / In / Out arrays)
void __fastcall CleanSsaBegin(FUNC* f)
{
    int i;

    CleanSsaNumSets = 1;
    CleanSsaSetData = (TUPLE**)getmem(7, ssaDefOrdinal * 4 + 4);
    CleanSsaDefTable = (TUPLE**)getmem(7, (ssaDefOrdinal + 1) * 4);
    CleanSsaDefToSet = (unsigned*)getmem(7, (ssaDefOrdinal + 1) * 4);
    CleanSsaParentSet = (unsigned*)getmem(7, (ssaDefOrdinal + 1) * 4);
    CleanSsaTrackedRegsBv = FbvCreate(7, 0x5c);
    CleanSsaDefDependsOnRiscifiedLoadBv = SbvCreateInl(7);
    {
    unsigned nb4 = FgBlockCount * 4;
    for (i = 0; i < 16; i++) {
        unsigned rn = CleanSsaMdTrackedRegs[i];
        CleanSsaGen[i] = (unsigned*)getmem(7, nb4);
        CleanSsaIn[i] = (unsigned*)getmem(7, nb4);
        CleanSsaOut[i] = (unsigned*)getmem(7, nb4);
        CleanSsaTrackedRegsBv->bits[rn >> 6] |= BIT_masks[rn & 63];
        RegnumToCleanSsaIndex[rn] = i;
    }
    }
}

// 0x10cce3b0. Free what CleanSsaBegin / the passes made
void __fastcall CleanSsaEnd(FUNC* f)
{
    unsigned i;
    FBV* bv;

    for (i = 0; i < CleanSsaNumSets; i++)
        if (CleanSsaSetData[i] != 0)
            TupFreeList(CleanSsaSetData[i]);
    bv = CleanSsaTrackedRegsBv;
    *(SBV**)bv = rgbvFreeList[bv->kind];
    rgbvFreeList[bv->kind] = (SBV*)bv;
    CleanSsaTrackedRegsBv = 0;
    if (CleanSsaDefDependsOnRiscifiedLoadBv != 0)
        SbvFreeHInl(CleanSsaDefDependsOnRiscifiedLoadBv);
    CleanSsaDefDependsOnRiscifiedLoadBv = 0;
    CleanSsaNumSets = 0;
    CleanSsaSetData = 0;
    CleanSsaDefTable = 0;
    CleanSsaDefToSet = 0;
}

// 0x10cce440. Forward dataflow over the flow graph: Out starts as Gen; In = the value all predecessors agree on
// (0 none, -1 conflict); a block that generates nothing passes In through
void __fastcall CleanSsaComputeGlobalInfo(FUNC* f)
{
    unsigned nb = FgBlockCount;
    int i;
    unsigned j;
    int changed;
    GRNODE* g;

    for (i = 0; i < 16; i++)
        for (j = 0; j < nb; j++)
            CleanSsaOut[i][j] = CleanSsaGen[i][j];
    do {
        changed = 0;
        g = f->fg->g.first;
        if (g == 0)
            return;
        for (; g != 0; g = g->next) {
            BLOCK* b = (BLOCK*)g;
            int num = b->number;
            for (i = 0; i < 16; i++) {
                int* inSlot = &CleanSsaIn[i][num];
                int v = 0;
                GREDGE* e;
                for (e = g->preds; e != 0; e = e->next_pred) {
                    int o = CleanSsaOut[i][((BLOCK*)e->src)->number];
                    if (v != o) {
                        if (v == 0)
                            v = o;
                        else if (o != 0)
                            v = -1;
                    }
                }
                if (*inSlot != (unsigned)v) {
                    *inSlot = v;
                    changed = 1;
                    if (CleanSsaGen[i][num] == 0)
                        CleanSsaOut[i][num] = v;
                }
            }
        }
    } while (changed);
}

// is the (full) register number rn one CleanSsa tracks?
static int CsTracked(unsigned rn)
{
    return rn < 0x5c && (CleanSsaTrackedRegsBv->bits[rn >> 6] & BIT_masks[rn & 63]) != 0;
}

// 0x10cce550. Per block record each definition leaf (CleanSsaDefTable) and which definition each tracked
// register ends the block with (Gen)
void __fastcall CleanSsaCollectLocalInfo(FUNC* f)
{
    TUPLE* t;
    GRNODE* g;

    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = NEXT(t))
        AT8(t, 0x1c) = 0;
    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* b = (BLOCK*)g;
        int num = b->number;

        for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
            TUPLE* p;
            if (!(t->u.h.iflags & 1))
                continue;
            CleanSsaMdUpdateSets(t);
            if ((KIND(t) == TK_EHINSTR && OPC(t) != 0x2d9) || OPC(t) == 0x2c1) {
                int i;
                for (i = 0; i < 16; i++)
                    CleanSsaGen[i][num] = 0xffffffff;
            } else {
                for (p = DST(t); p != 0; p = NEXT(p)) {
                    unsigned rn;
                    if (ISREF(p) && SSA_LVAL(p) != 0)
                        CleanSsaDefTable[SSA_WORD(p) >> 2] = p;
                    if (KIND(p) == TK_REG && LREG(p)->kind == SK_REG && (rn = LREG(p)->base->key, CsTracked(rn))) {
                        if (SSA_LVAL(p) == 0)
                            CleanSsaGen[RegnumToCleanSsaIndex[rn]][num] = 0xffffffff;
                        else
                            CleanSsaGen[RegnumToCleanSsaIndex[rn]][num] = SSA_WORD(p) >> 2;
                    } else if (KIND(p) == TK_REGSET) {
                        SBV* rs = (SBV*)p->u.set.value;
                        SBVITER it;
                        unsigned r;
                        for (r = SbvNextEx(rs, &it); r != 0xffffffff; r = SbvNextEx(rs, &it)) {
                            unsigned rb = RegSym[r].base->key;
                            if (CsTracked(rb))
                                CleanSsaGen[RegnumToCleanSsaIndex[rb]][num] = 0xffffffff;
                        }
                    }
                }
            }
        }
    }
}

// 0x10cce810. Walk each block with the incoming per-register definitions: rewrite redundant loads / copies /
// constants (CleanSsaMd*), then update the definitions the instruction changes
void __fastcall CleanSsaOpt(FUNC* f)
{
    GRNODE* g;

    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* b = (BLOCK*)g;
        unsigned in[16];
        TUPLE* t;
        int i;

        for (i = 0; i < 16; i++)
            in[i] = CleanSsaIn[i][b->number];
        for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
            TUPLE* p;
            if (!(t->u.h.iflags & 1))
                continue;
            switch (OPC(t)) {
            case 0x2a2: case 0x2a3: case 0x2b7: case 0x2b8:
                break;
            default:
                if (!CleanSsaMdIsRedundantLoad(t, b, in)) {
                    for (p = SRC(t); p != 0; p = NEXT(p)) {
                        int r;
                        if (KIND(p) == TK_ICONST)
                            r = CleanSsaMdSubstConst(t, b, p, in);
                        else if (KIND(p) == TK_SYM && !(LFLAGS(p) & 0x40))
                            r = CleanSsaMdSubstMem(t, b, p, in);
                        else
                            continue;
                        if (r)
                            break;
                    }
                }
            }
            if ((KIND(t) == TK_EHINSTR && OPC(t) != 0x2d9) || OPC(t) == 0x2c1) {
                for (i = 0; i < 16; i++)
                    in[i] = 0xffffffff;
            } else {
                for (p = DST(t); p != 0; p = NEXT(p)) {
                    unsigned rn;
                    if (KIND(p) == TK_REG && LREG(p)->kind == SK_REG && (rn = LREG(p)->base->key, CsTracked(rn))) {
                        if (SSA_LVAL(p) == 0)
                            in[RegnumToCleanSsaIndex[rn]] = 0xffffffff;
                        else
                            in[RegnumToCleanSsaIndex[rn]] = SSA_WORD(p) >> 2;
                    } else if (KIND(p) == TK_REGSET) {
                        SBV* rs = (SBV*)p->u.set.value;
                        SBVITER it;
                        unsigned r;
                        for (r = SbvNextEx(rs, &it); r != 0xffffffff; r = SbvNextEx(rs, &it)) {
                            unsigned rb = RegSym[r].base->key;
                            if (CsTracked(rb))
                                in[RegnumToCleanSsaIndex[rb]] = 0xffffffff;
                        }
                    }
                }
            }
        }
    }
}

// 0x10cceb60. New set for definition def; with a leaf, the set's first member is a copy of it
unsigned int __fastcall CleanSsaMakeSet(TUPLE* leaf, unsigned int def)
{
    unsigned n = CleanSsaNumSets++;

    CleanSsaDefToSet[def] = n;
    if (leaf != 0) {
        TUPLE* c = TupCopy(leaf);
        NEXT(c) = 0;
        CleanSsaSetData[n] = c;
    }
    return n;
}

// 0x10cceba0. Put definition b in a's set (making a's set first when it has none)
void __fastcall CleanSsaAddToSet(unsigned int a, unsigned int b, TUPLE* unused)
{
    unsigned s = CleanSsaDefToSet[a];

    if (s == 0) {
        s = CleanSsaNumSets;
        CleanSsaNumSets++;
        CleanSsaDefToSet[a] = s;
    }
    CleanSsaDefToSet[b] = s;
}

// 0x10ccebd0. New set for definition sub that is a subset of parent's set (made first if parent has none);
// leaf (a copy of it) becomes the subset's member
void __fastcall CleanSsaMakeSubset(unsigned int parent, unsigned int sub, TUPLE* leaf)
{
    unsigned ps = CleanSsaDefToSet[parent];
    unsigned n = CleanSsaNumSets;

    if (ps == 0) {
        CleanSsaDefToSet[parent] = CleanSsaNumSets;
        n = CleanSsaNumSets + 1;
        ps = CleanSsaNumSets;
    }
    CleanSsaNumSets = n + 1;
    CleanSsaDefToSet[sub] = n;
    CleanSsaParentSet[n] = ps;
    if (leaf != 0) {
        TUPLE* c = TupCopy(leaf);
        NEXT(c) = CleanSsaSetData[n];
        CleanSsaSetData[n] = c;
    }
}

// 0x10ccec30. The integer constant among the members of set or of its parents (0 = none)
TUPLE* __fastcall CleanSsaSearchSetForIntConst(unsigned int set)
{
    while (set != 0) {
        TUPLE* m;
        for (m = CleanSsaSetData[set]; m != 0; m = NEXT(m))
            if (KIND(m) == TK_ICONST)
                return m;
        set = CleanSsaParentSet[set];
    }
    return 0;
}

// 0x10ccec70. Are definitions def1 and def2 provably equal at size bytes: in one set family, or both known to
// be the same integer constant?
#pragma inline_depth(0)
int __fastcall CleanSsaProveDef1Eq2(unsigned int size, unsigned int def1, unsigned int def2, unsigned int unused)
{
    TUPLE** table = CleanSsaDefTable;
    unsigned s1 = CleanSsaDefToSet[def1];
    unsigned s2 = CleanSsaDefToSet[def2];
    unsigned r1, r2, x;

    if (s1 == 0 || s2 == 0)
        return 0;
    r1 = s1;
    for (x = CleanSsaParentSet[s1]; x != 0; x = CleanSsaParentSet[x])
        r1 = x;
    r2 = s2;
    for (x = CleanSsaParentSet[s2]; x != 0; x = CleanSsaParentSet[x])
        r2 = x;
    if (r1 != r2 || TSIZE(CleanSsaDefTable[def1]) < size || TSIZE(CleanSsaDefTable[def2]) < size) {
        TUPLE* c1 = CleanSsaSearchSetForIntConst(s1);
        TUPLE* c2 = CleanSsaSearchSetForIntConst(s2);
        if (c1 == 0 || c2 == 0 || c1->u.icon.value != c2->u.icon.value || TSIZE(c1) < size || TSIZE(c2) < size ||
            TSIZE(table[def1]) < size || TSIZE(table[def2]) < size)
            return 0;
    }
    return 1;
}
#pragma inline_depth()

// 0x10cced90. Is the value of definition def provably the leaf (an integer constant, or a symbol the family
// of set holds)?
int __fastcall CleanSsaProveDef1EqLeaf(unsigned int set, unsigned int def, unsigned int size, TUPLE* leaf)
{
    unsigned r1 = set;
    unsigned x;
    unsigned s2;
    unsigned s;
    TUPLE* dl;

    for (x = CleanSsaParentSet[set]; x != 0; x = CleanSsaParentSet[x])
        r1 = x;
    s2 = CleanSsaDefToSet[def];
    if (r1 != 0 && s2 != 0) {
        unsigned r2 = s2;
        for (x = CleanSsaParentSet[s2]; x != 0; x = CleanSsaParentSet[x])
            r2 = x;
        if (r1 == r2) {
            dl = CleanSsaDefTable[def];
            if ((TYPE(dl) & 0xf000) == 0x5000) {
                if ((TYPE(leaf) & 0xf000) != (TYPE(dl) & 0xf000))
                    return 0;
            } else if ((TYPE(leaf) & 0xf000) == 0x5000)
                return 0;
            {
                if (KIND(leaf) == TK_ICONST) {
                    for (s = set; s != 0; s = CleanSsaParentSet[s]) {
                        TUPLE* m;
                        for (m = CleanSsaSetData[s]; m != 0; m = NEXT(m)) {
                            if (KIND(m) == TK_ICONST) {
                                if (m->u.icon.value == leaf->u.icon.value && size <= TSIZE(dl) && size <= TSIZE(m))
                                    return 1;
                                break;
                            }
                        }
                    }
                } else if (set != 0) {
                    s = set;
                    do {
                        TUPLE* m;
                        for (m = CleanSsaSetData[s]; m != 0; m = NEXT(m)) {
                            if (KIND(m) == TK_SYM) {
                                SYM* ms = m->u.sym.u.sym;
                                SYM* ls = leaf->u.sym.u.sym;
                                if (ms->base == ls->base && ms->offset <= ls->offset &&
                                    ls->size + ls->offset <= ms->size + ms->offset && ms->offset == ls->offset)
                                    return 1;
                            }
                        }
                        s = CleanSsaParentSet[s];
                    } while (s != 0);
                }
            }
        }
    }
    return 0;
}

// 0x10ccef20. t is a redundant load of a value definition def holds: turn it into a compare-less copy by
// prepending that definition's leaf to t's sources (opcode 0x2b7) unless that would stall a partial register
int __fastcall CleanSsaHandleRedundantLoad(TUPLE* t, unsigned int def)
{
    TUPLE* dst = DST(t);
    TUPLE* cp;

    if (KIND(dst) == TK_REG && InstrFixesPartialStall(t, LREG(dst)))
        return 0;
    if (!CleanSsaOtherDstsHaveNoSsaUses(t, dst))
        return 0;
    OPC(t) = 0x2b7;
    cp = TupCopy(CleanSsaDefTable[def]);
    SSA_WORD(cp) = 0;
    SSA_LVAL(cp) = CleanSsaDefTable[def];
    SsaRemoveAllUses(t);
    TupPrependSrc(t, cp);
    SsaAddAllUses(t);
    return 1;
}

// 0x10ccef90. No destination of t other than skip has SSA uses
int __fastcall CleanSsaOtherDstsHaveNoSsaUses(TUPLE* t, TUPLE* skip)
{
    TUPLE* d;

    for (d = DST(t); d != 0; d = NEXT(d))
        if (d != skip && ISREF(d) && SSA_LVAL(d) != 0 && UVOF_DEF(d).count != 0)
            return 0;
    return 1;
}

// 0x10ccefe0. t = `tmp = [mem2]`-fed copy where tmp's only source is another load `r = [mem]`: put the load's
// memory operand straight into each user of tmp when forwarding is legal, then delete t
int __fastcall PpSsaRematerialize(TUPLE* t, TUPLE** pnext)
{
    TUPLE* dst = DST(t);
    TUPLE* src = SRC(t);
    TUPLE* lv;
    TUPLE* d;
    unsigned ord;
    unsigned i;

    if (NEXT(dst) == 0 && NEXT(src) == 0 && (KBIT(dst) & 6) && LSYM(dst)->kind == SK_TMP && LSYM(dst)->def == 0 &&
        !(LFLAGS(dst) & 0x40) && TYPE(dst) == TYPE(src) && SSA_LVAL(dst) != 0 && (lv = SSA_LVAL(src)) != 0 &&
        ((TYPE(lv) ^ TYPE(src)) & 0xfff) == 0 && (d = SSA_LVAL(lv)) != 0 && IS_MOVOP2(OPC(d)) &&
        KIND(DST(d)) == TK_REG) {
        TUPLE* m = SRC(d);
        if ((KIND(m) == TK_SYM || KIND(m) == TK_INDIR) && TYPE(DST(d)) == TYPE(m) && !(LFLAGS(m) & 0x40)) {
            ord = SSA_WORD(dst);
            i = 0;
            while (i < (unsigned)UV(ord).count) {
                TUPLE** slot = UV(ord).uses[i].slot;
                TUPLE* u = UV(ord).uses[i].instr;
                unsigned op = OPC(u);
                unsigned short sv;

                if (!IS_MOVOP2(op))
                    return 0;
                if (KIND(DST(u)) != TK_REG)
                    return 0;
                if (KIND(SRC(u)) != TK_SYM && KIND(SRC(u)) != TK_INDIR)
                    return 0;
                sv = TYPE(*slot);
                if (sv != TYPE(DST(u)))
                    return 0;
                if (sv != TYPE(dst))
                    return 0;
                if (!PpCanPropagateForward(m, d, u))
                    return 0;
                if (UV(ord).uses[i].slot == slot)
                    i++;
            }
            i = 0;
            while (i < (unsigned)UV(ord).count) {
                TUPLE** slot = UV(ord).uses[i].slot;
                PpSsaTupReplaceSrc(UV(ord).uses[i].instr, m, *slot);
                if (UV(ord).uses[i].slot == slot)
                    i++;
            }
            *pnext = NEXT(t);
            PpSsaTupRemove(t);
            return 1;
        }
    }
    return 0;
}
