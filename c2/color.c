// c2.dll color.obj (F:\SP\vctools\compiler\utc\src\P2\color.c): priority-based register colouring.
// Spec: docs/c2/regalloc.md. Functions in original address order; status per function in color.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)
#define ICE_FILE C2_SRCDIR L"color.c"     // ICE(line): the original color.c's line numbers

/* ======== part A ======== */
#include <string.h>

// Copy-like opcodes: mov and its x87/MMX/SSE forms (FoldTooCheapDefs, SubsumeGlobregs)
#define IS_COPY_OP(op) ((op) == 1 || (op) == 0x11f || (op) == 0x1fd || (op) == 0x17f || (op) == 0x181 || \
                        (op) == 0x125 || (op) == 0x189)
// TK_REG leaf whose register is a globreg (kind 2) rather than a physical register (kind 1)
#define LGR(l) ((GLOBREG*)(l)->u.reg.reg)
#define IS_GR_LEAF(l) ((l)->u.h.kind == TK_REG && LGR(l)->kind == 2)
// Before sorting, GLOBREG.next holds the single foldable def (FoldTooCheapDefs)
#define GR_FOLDDEF(g) (*(TUPLE**)&(g)->next)

// SbvSetBit as inlined with SbvGetOrAddNode left out of line
__forceinline static void SbvSetBitCall(unsigned n, SBV* v)
{
    SBVNODE* p = SbvGetOrAddNode(v, n);
    p->bits |= BIT_masks[n & 63];
}

// SbvFree with SbvFreeList out of line
__forceinline static void SbvFreeCall(SBV* v)
{
    SbvFreeList(v);
    *(SBV**)v = rgbvFreeList[v->kind];
    rgbvFreeList[v->kind] = v;
}

#pragma inline_depth()
// 10b0cf40
void __fastcall Color(FUNC* farg)
{
    FUNC* f = *(FUNC* volatile*)&farg;
    int cls;
    SBV* split;         // globregs whose ranges were split (to be reprocessed)
    SBV* all;           // all globregs of the class, before colouring starts
    SBV* splitSet;      // globregs given split points so far
    GLOBREG* g;

    for (cls = 0; cls < 7; cls++)
        if (NewGlobregs[cls]->head)
            break;
    if (cls == 7) {
        freememInl(7);
        freememInl(8);
        freememInl(0xe);
        NoColoring = 1;
        if (!(Module->flags44c & MODFLAG_MAPX87)) {
            FPPeeps(f);
            return;
        }
    } else {
        NoColoring = 0;
        FreeBlockListNodes = 0;
        FreeDefListNodes = 0;
        FreeGlobListNodes = 0;
        FreeComponents = 0;
        NumBlocks = 0;
        SortedGlobregs = 0;
        UpdatePrefsBv = SbvCreateInl(8);
        SubsumeGlobregs(f, NewGlobregs);
        FoldTooCheapDefs(f, NewGlobregs[0]);
        CreateBlockBvs(f);
        if ((f->flags & 0x20) && !(Module->flags44c & MODFLAG_MAPX87)) {
            if (!NewGlobregs[1]->head && (!SingleBlockLoops || !(~(CurFunc->pragstat >> 12) & 1)))
                FPPeeps(f);
            else
                FPColor(f);
        }
        for (cls = 6; cls >= 0; cls--) {
            if (cls == 0) {
                MdmDetermineDoubleAlignAndFpo(f);
                MaxPhysRegs[0] = CmdGetNumIntRegs(f);
            }
            if (!NewGlobregs[cls]->head)
                continue;
            split = InitialSplitPoints(f, cls, NewGlobregs[cls], MaxPhysRegs[cls]);
            Spillcosts(f, cls, NewGlobregs[cls]);
            SpillObvious(f, cls, NewGlobregs[cls], split);
            if (split && !split->head) {
                SbvFreeCall(split);
                split = 0;
            }
            all = SbvCreateInl(NewGlobregs[cls]->kind);
            SbvCopy(NewGlobregs[cls], all);
            SbvFreeListInl(NewGlobregs[cls]);
            split = OrderGlobregs(f, cls, split);
            splitSet = SbvCreateInl(8);
            while (SortedGlobregs) {
                if (split) {
                    // a split round: re-cost the pieces and put them back into the priority list
                    SortedGlobregs = RemoveSplitGlobregs(0);
                    ColProcessSplitGlobregs(f, split, cls);
                    SbvOr(NewGlobregs[cls], all);
                    split = 0;
                    Spillcosts(f, cls, NewGlobregs[cls]);
                    SpillObvious(f, cls, NewGlobregs[cls], 0);
                    SortedGlobregs = InsertNewGlobregs(NewGlobregs[cls], cls);
                    SbvFreeListInl(NewGlobregs[cls]);
                    if (!SortedGlobregs)
                        break;
                    if (NeedNewLives) {
                        split = (SBV*)NeedNewLives;
                        NeedNewLives = 0;
                        continue;
                    }
                }
                g = SortedGlobregs;                     // pop the highest priority
                SortedGlobregs = g->next;
                if (SortedGlobregs)
                    SortedGlobregs->u18.prev = 0;
                if (g->benefit <= 0 && (g->benefit != 0 || g->firstBlk != g->lastBlk || g->sym->kind == 0xd ||
                                        g->nrefs <= 2 || !Speed)) {
                    split = SpillOrDefer(g, f, cls);
                } else if (!(g->fl5 & 4) && BetterToDefer(g)) {
                    if (g->avail)
                        SortedGlobregs = InsertInList(g, SortedGlobregs);
                } else if (!g->avail->head) {
                    split = HandleCurrUncolorable(cls, g);
                } else {
                    SBV* neighbors;
                    SBV* r;
                    SbvSetBitInl(g->id, splitSet);
                    neighbors = SbvCreateInl(8);
                    r = InsertSplitPoints(f, g, cls, all, neighbors, splitSet, MaxPhysRegs[cls]);
                    ChoosePhysReg(neighbors, g, cls);
                    split = UpdateAffectedGlobregs(cls, f, g, neighbors, r);
                }
            }
            if (cls == 1 && (Module->flags44c & MODFLAG_MAPX87)) {
                BLOCK* b;
                TUPLE* t;
                for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
                    for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
                        if ((t->u.h.iflags & 1) && t->u.h.opcode == 0x246)
                            LoAttemptToChangeOpcodeFromFMOVToMOV(t, 1);
            }
            SbvFreeInl(splitSet);
            SbvFreeInl(all);
        }
        RewriteAsReal(f);
        freememInl(7);
        freememInl(8);
        freememInl(0xe);
    }
}

#pragma inline_depth(0)   // no inlining into the functions below (chosen per function by ltcg.py score; see color.md)
// 10b0d690
// A web whose colouring would save nothing: pin it, defer it once, spill it, or cut it into block-sized
// pieces together with the other such webs (regalloc.md 3.6.2). Returns the set of webs to split, or 0.
SBV* __fastcall SpillOrDefer(GLOBREG* g, FUNC* f, int unused)
{
    SBV* split;
    GLOBREG* h;
    int isFloat;

    if (!(g->fl6 & 1) && RestrictToReg(g)) {
        g->next = SortedGlobregs;
        if (SortedGlobregs)
            SortedGlobregs->u18.prev = g;
        SortedGlobregs = g;
        return 0;
    }
    split = 0;
    if (!(g->fl5 & 0x40) && SortedGlobregs) {
        g->fl5 |= 0x40;
        SortedGlobregs = InsertByBenefit(0, g);
    } else if (!(g->fl6 & 1) && (g->firstBlk == g->lastBlk || g->nEnter <= 0)) {
        Spill(f, g);
        CorrectDeadBits(f, 0);
    } else {
        if (g->fl6 & 1)
            ForceNoAirlocks(g);
        else
            ForceSingleBlockLives(g);
        g->next = SortedGlobregs;
        if (SortedGlobregs)
            SortedGlobregs->u18.prev = g;
        SortedGlobregs = g;
        split = SbvCreateInl(8);
        SbvSetBitCall(g->id, split);
        g->fl5 |= 2;
        // every other deferred web of the same kind (x87 or not) is cut the same way
        isFloat = g->sym->kind == 0xd;
        for (h = g->next; h; h = h->next) {
            if (h->benefit > 0)
                continue;
            if (!(h->fl6 & 1) && (h->firstBlk == h->lastBlk || h->nEnter <= 0))
                continue;
            if (isFloat != (h->sym->kind == 0xd) || !(h->fl5 & 0x40))
                continue;
            if (h->fl6 & 1)
                ForceNoAirlocks(h);
            else
                ForceSingleBlockLives(h);
            SbvSetBitCall(h->id, split);
            h->fl5 |= 2;
        }
    }
    return split;
}

// 10b0d830
// The popped web has no register left: split it around its uses (regalloc.md 3.6.1)
SBV* __fastcall HandleCurrUncolorable(int cls, GLOBREG* g)
{
    SBV* regs = SbvCreateFrom(AvailPhysRegs[cls]);
    SBV* byteRegs = SbvCreateFrom(ByteAbleRegs);
    SBV* split;
    TUPLE* t;

    if (!regAvail[6])                       // ebp
        SbvClrBit(regs, 6);
    if (!regAvail[4]) {                     // ebx
        SbvClrBit(regs, 4);
        SbvClrBit(byteRegs, 4);
    }
    g->fl5 |= 2;
    split = SbvCreateInl(8);
    SbvSetBitCall(g->id, split);
    if (g->fl5 & 0x80) {
        if (g->sym->kind == 0xd)
            CmdSpillImmedBytes(g);
        InsertAdditionalSplitsOne(g, byteRegs);
    } else
        InsertAdditionalSplitsOne(g, regs);
    if (regs)
        SbvFreeCall(regs);
    if (byteRegs)
        SbvFreeCall(byteRegs);
    if (g->nrefs > 1) {
        t = ColCheckForOneInstrLife(g);
        if (t)
            *((u8*)&t->u.ins.seqno) &= ~2;
    }
    if (!SortedGlobregs)
        SortedGlobregs = g;
    if (!(g->fl5 & 8) && CanRecalc(g->lastDef))
        TryToRecalc(g);
    return split;
}

// 10b0d990
void __fastcall CreateBlockBvs(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        SBV* in = CB(b)->liveIn;
        SBV* v = SbvCreateInl(in->kind);
        SbvCopy(in, v);
        CB(b)->present = v;
        CB(b)->regsIn = SbvCreateInl(1);
        CB(b)->regsOut = SbvCreateInl(1);
        CB(b)->regsTaken = SbvCreateInl(8);
        NumBlocks++;
    }
}

// 10b0da80
// Mark the webs whose single def is too cheap to keep in a register (a constant or an address the use can
// fold), then fold those defs into their uses (DoFoldDef) and drop the webs.
void __fastcall FoldTooCheapDefs(FUNC* f, SBV* globs)
{
    TUPLE* t;
    TUPLE* l;
    GLOBREG* g;
    int hi;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        // a web used as an address component, or copied, can't be folded unless the use allows it
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            u8 fl;
            if (l->u.h.kind != TK_REG)
                continue;
            g = LGR(l);
            if (g->kind != 2)
                continue;
            fl = g->fl5;
            if (fl & 4)
                continue;
            if (l->u.leaf.lflags & 0x20) {
                if (g->lastDef && CmdCanFoldTooCheapDef(l, t)) {
                    GR_FOLDDEF(g) = t;
                    continue;
                }
            } else if (IS_COPY_OP(t->u.h.opcode)) {
                TUPLE* d = t->u.instr.dst;
                if (d->u.h.kind == TK_REG && !d->u.h.next && !t->u.instr.src->u.h.next && g->lastDef && Speed &&
                    RegFindInSrcList(d->u.reg.reg, g->lastDef)) {
                    GR_FOLDDEF(g) = t;
                    continue;
                }
            }
            g->fl5 = fl | 4;
        }
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            TUPLE* def;
            TUPLE* p;
            if (l->u.h.kind != TK_REG)
                continue;
            g = LGR(l);
            if (g->kind != 2)
                continue;
            def = g->lastDef;
            if (def) {
                // a second def: foldable only if it is the same instruction
                if (!(g->fl5 & 4) && (def->u.h.opcode != t->u.h.opcode || TupCmpInstrs(def, t)))
                    LGR(l)->fl5 |= 4;
                continue;
            }
            // the previous instruction in the block, if any
            for (p = t->u.ins.prev; p; p = p->u.ins.prev) {
                if (p->u.h.iflags & 1)
                    break;
                if (p->u.h.kind == TK_BLOCK) {
                    p = 0;
                    break;
                }
            }
            if (IS_COPY_OP(t->u.h.opcode) && ((1 << t->u.instr.src->u.h.kind) & 6)) {
                TUPLE* s = t->u.instr.src;
                TUPLE* sd = s->u.reg.sym->def;
                if (sd && sd == p && CmdTooCheapDef(p) && !((p->u.h.type ^ t->u.h.type) & 0xfff) &&
                    !t->u.instr.dst->u.h.next) {
                    // t copies the result of a cheap p: make p define t's destination and drop t
                    TupReplaceDstMemOpt(p, p->u.instr.dst, t->u.instr.dst);
                    t->u.ins.prev->u.h.next = t->u.h.next;
                    t->u.h.next->u.ins.prev = t->u.ins.prev;
                    TupFree(t);
                    l = p->u.instr.dst;
                    t = p;
                }
            }
            LGR(l)->lastDef = t;
            if (CmdTooCheapDef(t) == 1) {
                // nEnter holds the number of register sources of the def
                u8 n = 0;
                for (p = t->u.instr.src; p; p = p->u.h.next)
                    if (p->u.h.kind == TK_REG)
                        n++;
                LGR(l)->nEnter = n;
            } else
                LGR(l)->fl5 |= 4;
        }
    }
    for (hi = 0; hi < 0x400; hi++) {
        GLOBREG* next;
        for (g = GlobregHash[hi]; g; g = next) {
            TUPLE* src;
            TUPLE* comp;
            next = g->hashNext;
            if ((g->fl5 & 4) || !GR_FOLDDEF(g))
                continue;
            // live out of its last block: the fold must reach the block end
            if (SbvTestBitInl(CB(g->lastBlk)->liveOut, g->id))
                GR_FOLDDEF(g) = g->lastBlk->end;
            // chain the address components of the def's source through leaf+0x10
            src = g->lastDef->u.instr.src;
            if (src->u.h.opcode == OPBASED) {
                comp = src->u.mem.base;
                comp->u.leaf.stack_bias = 0;
            } else if (src->u.h.opcode == OPSCALED) {
                comp = src->u.mem.index;
                comp->u.leaf.stack_bias = 0;
            } else {
                comp = src->u.mem.base;
                comp->u.leaf.stack_bias = (int)src->u.mem.index;
            }
            if (ComponentKilled(GR_FOLDDEF(g), comp->u.reg.sym, g->lastDef, g))
                continue;
            if (comp->u.leaf.stack_bias) {
                TUPLE* c2 = (TUPLE*)comp->u.leaf.stack_bias;
                if (ComponentKilled(GR_FOLDDEF(g), c2->u.reg.sym, g->lastDef, g))
                    continue;
                if (g->nEnter == 1)
                    continue;
            }
            if (!Speed && !IsFoldWorthIt(g, g->lastDef, GR_FOLDDEF(g)))
                continue;
            DoFoldDef(comp, g->lastDef, g);
            SbvClrBitInl(globs, g->id);
            ColRemoveGlobregFromHashTable(g, 0);
        }
    }
    for (hi = 0; hi < 0x400; hi++)
        for (g = GlobregHash[hi]; g; g = g->hashNext) {
            g->fl5 &= ~4;
            GR_FOLDDEF(g) = 0;
            g->lastDef = 0;
        }
}

// 10b0ded0
// TupAlloc (tuple.obj 10bf0a00) as inlined: free list by byte size, then the list at size + 4, then getmem
__forceinline static TUPLE* TupAllocInl(int kind, int size)
{
    TUPLE* t = TupSizeFreeList[size];
    if (t)
        TupSizeFreeList[size] = t->u.h.next;
    else if (size + 4 > 0x40 || !(t = TupSizeFreeList[size + 4])) {
        t = (TUPLE*)getmem(0, size);
        t->u.h.kind = kind;
        return t;
    } else
        TupSizeFreeList[size + 4] = t->u.h.next;
    memset(t, 0, size);
    t->u.h.kind = kind;
    return t;
}

// Walk every block backwards counting register pressure of class cls at each instruction: live globregs,
// live temporaries (pseudos) and the physical registers an instruction names. Temporaries beyond maxRegs are
// spilled (SpillPseudo); an instruction at the limit becomes a split point, and the globregs live across it go
// into the returned set (0 if none). Marks last uses (leaf lflags2 0x10), byte-register needs (fl5 0x80),
// collects temp/globreg copies for SubsumePseudos, and for class 0 decides whether ebp is worth a colour.
SBV* __fastcall InitialSplitPoints(FUNC* f, int cls, SBV* globs, int maxRegs)
{
    SBV* live;          // globregs of the class live below the current instruction
    SBV* split;         // globregs live across a split point
    SBV* ebpSet = 0;    // globregs live here, for the ebp cost/benefit (class 0 with ebp available)
    SBV* temps;         // temporaries live below the current instruction
    DEFLIST* copies = 0;
    int ebpTest;
    int nEbpLive = 0;
    int alignWeight = 0, ebpBenefit = 0, nMem = 0;
    int tempLive = 0, physLive = 0;
    BLOCK* b;

    if (!regAvail[6] || (Speed && !DoubleAlignThreshold))
        ebpTest = 0;
    else
        ebpTest = 1;
    HighBytePseudos = SbvCreateInl(8);
    split = SbvCreateInl(8);
    if (ebpTest)
        ebpSet = SbvCreateInl(8);
    live = SbvCreateInl(8);
    temps = SbvCreateInl(8);
    for (b = (BLOCK*)f->fg->g.last; b; b = (BLOCK*)b->n.prev) {
        TUPLE* t;
        SbvCopy(CB(b)->liveOut, live);
        SbvAnd(globs, live);
        if (ebpTest) {
            SbvAnd(live, ebpSet);
            nEbpLive = SbvCount(ebpSet);
        }
        for (t = b->end; t != b->first; t = t->u.ins.prev) {
            TUPLE* l;
            TUPLE* next;
            int nDefs, nUses, base, pressure;
            u32 id;
            if (!(t->u.h.iflags & 1))
                continue;
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            *(u8*)&t->u.ins.seqno = 0;
            nDefs = 0;
            nUses = 0;
            if (t->u.h.kind == TK_TUPLIST && t->u.h.opcode == 0x2ce) {
                // an x87/MMX state switch inside the list kills mm0..mm7 and the stack registers
                for (l = t->u.tl.list; l; l = l->u.h.next) {
                    if (l->u.h.opcode == 0xe5) {
                        SBV* regs = SbvCreateInl(1);
                        TUPLE* rs;
                        unsigned r;
                        for (r = 0x4c; r < 0x54; r++)
                            SbvSetBitInl(r, regs);
                        SbvOr((Module->flags44c & MODFLAG_MAPX87) ? BvGF0ToGF7() : BvST0ToST7(), regs);
                        rs = TupAllocInl(TK_REGSET, 0x1c);
                        rs->u.h.opcode = OPREGSET;
                        rs->u.set.value = (u32)regs;
                        TupAppendDst(t, rs);
                        break;
                    }
                }
            }
            for (l = t->u.instr.dst; l; l = next) {
                SYM* r;
                next = l->u.h.next;
                if (l->u.h.kind != TK_REG) {
                    if (l->u.h.kind == TK_REGSET) {
                        // physical registers the instruction clobbers
                        unsigned n;
                        for (n = SbvNext((SBV*)l->u.set.value); n != -1; n = SbvNextInl(0))
                            if (SbvTestBitInl(AvailPhysRegs[cls], n))
                                nDefs++;
                        SbvOr((SBV*)l->u.set.value, CB(b)->regsTaken);
                    } else if (l->u.h.opcode == OPLOCAL || l->u.h.opcode == OPLOCALSCALED)
                        nMem++;
                    continue;
                }
                if (RegClass[TY_CLASS(l->u.h.type)] != cls)
                    continue;
                r = l->u.reg.reg;
                if (r->kind == SK_REG) {
                    TUPLE* s;
                    id = r->base->key;
                    if (!SbvTestBitInl(AvailPhysRegs[cls], id) || (t->u.h.kind == TK_CALL && r->offset))
                        continue;
                    SbvSetBitInl(id, CB(b)->regsTaken);
                    if (l->u.reg.sym->kind == SK_REG) {
                        nDefs++;
                        continue;
                    }
                    for (s = t->u.instr.src; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg == r) {
                            l->u.leaf.lflags2 &= ~0x10;
                            goto nextDst;
                        }
                    l->u.leaf.lflags2 |= 0x10;
                    nDefs++;
                    physLive--;
                } else if (r->kind == 2) {
                    GLOBREG* g = (GLOBREG*)r;
                    id = g->id;
                    if (!SbvTestBitInl(live, id)) {
                        // a dead def: keep the register busy with an OPSIDEEFFECT use after it
                        TUPLE* x = TupAllocInl(TK_EHINSTR, 0x34);
                        x->u.h.iflags |= 1;
                        x->u.ins.line = (u16)LineOffset;
                        x->u.h.opcode = OPSIDEEFFECT;
                        x->u.h.type = l->u.h.type;
                        TupAppendSrc(x, l);
                        x->u.instr.src->u.leaf.lflags &= 0xf0;
                        x->u.instr.src->u.leaf.lflags2 |= 0x10;
                        x->u.h.iflags |= 0x10;
                        x->u.h.next = t->u.h.next;
                        t->u.h.next = x;
                        x->u.ins.prev = t;
                        x->u.h.next->u.ins.prev = x;
                        l->u.leaf.stack_bias = 0;
                    }
                    if (t->u.h.opcode == 0x295 && l->u.reg.sym->kind == 0xd && SbvTestBitInl(CB(b)->liveIn, id)) {
                        // an x87 enter-load of a value already live in: drop it
                        TUPLE* nx = t->u.h.next;
                        t->u.ins.prev->u.h.next = t->u.h.next;
                        t->u.h.next->u.ins.prev = t->u.ins.prev;
                        TupFree(t);
                        t = nx;
                        goto nextInstr;
                    }
                    SbvClrBitInl(live, id);
                    if (ebpTest && SbvTestBitInl(ebpSet, id)) {
                        nEbpLive--;
                        SbvClrBitInl(ebpSet, id);
                    }
                    if (t->u.h.opcode != 0x295) {
                        TUPLE* s = t->u.instr.src;
                        l->u.leaf.lflags2 &= 0x7f;
                        nDefs++;
                        // `g = temp` where the temp is single-def: a candidate for SubsumePseudos
                        if (IS_COPY_OP(t->u.h.opcode) && s->u.h.kind == TK_REG && s->u.reg.reg->kind == SK_TMP &&
                            !(s->u.reg.sym->fl7 & 0x40) && !s->u.h.next &&
                            (((1 << TY_CLASS(t->u.h.type)) & 0x1e) ||
                             !((s->u.reg.sym->def->u.h.type ^ t->u.h.type) & 0xfff)) &&
                            !t->u.instr.dst->u.h.next && !SbvTestBit(CB(b)->liveIn, id)) {
                            DEFLIST* n = FreeDefListNodes;
                            if (n)
                                FreeDefListNodes = n->next;
                            else
                                n = (DEFLIST*)getmem(7, 8);
                            n->tup = t;
                            n->next = copies;
                            copies = n;
                        }
                    }
                    SbvSetBitInl(id, CB(b)->present);
                    if (TY_SIZE(l->u.h.type) == 1)
                        g->fl5 |= 0x80;
                } else if (r->kind == SK_TMP) {
                    TUPLE* s;
                    l->u.leaf.lflags2 &= 0x7f;
                    for (s = t->u.instr.src; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg == r) {
                            l->u.leaf.lflags2 &= ~0x10;
                            goto byteTmp;
                        }
                    SbvClrBitInl(temps, r->key);
                    tempLive--;
                    nDefs++;
                    l->u.leaf.lflags2 |= 0x10;
                byteTmp:
                    if (TY_SIZE(l->u.h.type) == 1) {
                        r->fl5 |= 0x80;
                        if (l->u.reg.sym->offset)
                            SbvSetBitInl(r->key, HighBytePseudos);
                    }
                } else
                    ICE(0x547);
            nextDst:;
            }
            base = physLive + tempLive;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                SYM* r;
                if (l->u.h.kind != TK_REG) {
                    if (l->u.h.kind == TK_SYM)
                        l->u.leaf.stack_bias = 0;
                    if (l->u.h.opcode == OPLOCAL || (l->u.h.kind != TK_SYM && l->u.h.opcode == OPLOCALSCALED))
                        nMem++;
                    continue;
                }
                l->u.leaf.lflags &= 0x7f;
                l->u.leaf.stack_bias = 0;
                if (RegClass[TY_CLASS(l->u.h.type)] != cls)
                    continue;
                r = l->u.reg.reg;
                if (r->kind == SK_REG) {
                    TUPLE* d;
                    id = r->base->key;
                    if (!SbvTestBitInl(AvailPhysRegs[cls], id))
                        continue;
                    if (l->u.reg.sym->kind == SK_REG) {
                        SbvSetBitInl(id, CB(b)->regsTaken);
                        continue;
                    }
                    for (d = t->u.instr.dst; d; d = d->u.h.next)
                        if (d->u.h.kind == TK_REG && d->u.reg.reg == r)
                            break;
                    if (d && d->u.reg.sym->kind == SK_TMP) {
                        l->u.leaf.lflags2 &= ~0x10;
                        continue;
                    }
                    physLive++;
                    nUses++;
                    l->u.leaf.lflags2 |= 0x10;
                } else if (r->kind == 2) {
                    GLOBREG* g = (GLOBREG*)r;
                    TUPLE* s;
                    TUPLE* d;
                    l->u.leaf.lflags2 &= 0x7f;
                    if (TY_SIZE(l->u.h.type) == 1)
                        g->fl5 |= 0x80;
                    for (s = l->u.h.next; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg == r) {
                            l->u.leaf.lflags2 &= ~0x10;     // a later operand is the last use
                            goto nextSrc;
                        }
                    id = g->id;
                    if (t->u.h.opcode != 0x296 && l->u.reg.sym->kind != 0xd)
                        nUses++;
                    if (ebpTest && !SbvTestBitInl(ebpSet, id)) {
                        SbvSetBitInl(id, ebpSet);
                        nEbpLive++;
                    }
                    if (SbvTestBitInl(live, id))
                        l->u.leaf.lflags2 &= ~0x10;
                    else {
                        l->u.leaf.lflags2 |= 0x10;          // last use
                        SbvSetBitInl(id, live);
                        if (l->u.leaf.lflags & 0x20)
                            CmdFoldCheapAdd(t, g);
                    }
                    // `temp = g`, g dying here: the temp may take g's register (SubsumePseudos)
                    d = t->u.instr.dst;
                    if (IS_COPY_OP(t->u.h.opcode) && l->u.reg.sym->kind != 0xd && d->u.h.kind == TK_REG &&
                        d->u.reg.reg->kind == SK_TMP && !d->u.h.next && !t->u.instr.src->u.h.next &&
                        RS(d->u.reg.reg)->tmpUse) {
                        SYM* tmp = d->u.reg.reg;
                        TUPLE* use = RS(tmp)->tmpUse;
                        u32 op;
                        if (use->u.h.opcode == OPSWITCH && SwMdTwoLevelJumpTable(use) && !Speed)
                            goto nextSrc;
                        op = use->u.h.opcode;
                        if (op && op < 0x273 && (Opcode_dope[op * 4] & 0x40) &&
                            use->u.instr.src == RS(tmp)->tmpUseLeaf && !RegFindInDstList(tmp, use))
                            goto nextSrc;
                        if (TY_SIZE(l->u.h.type) < TY_SIZE(RS(tmp)->tmpUseLeaf->u.h.type) &&
                            (l->u.reg.sym->kind < SK_TMP || l->u.reg.sym->kind > SK_TA)) {
                            u16 c = TY_CLASS(t->u.h.type);
                            if (!lowerGenIntSSE2Scalar || (c != 0xd && c != 0xe && c != 0xf))
                                goto nextSrc;
                            if (!((1 << d->u.h.kind) & 6) || !d->u.reg.sym->def || t->u.h.opcode != 0x1fc)
                                goto nextSrc;
                        }
                        if (!(RS(tmp)->tmpUseLeaf->u.leaf.lflags2 & 0x10)) {
                            if (!(l->u.leaf.lflags2 & 0x10) && !GlobregDeemedDead(t->u.instr.dst, l, copies))
                                goto nextSrc;
                            if (SbvTestBit(CB(b)->liveOut, id))
                                goto nextSrc;
                        }
                        {
                            DEFLIST* n = FreeDefListNodes;
                            if (n)
                                FreeDefListNodes = n->next;
                            else
                                n = (DEFLIST*)getmem(7, 8);
                            n->tup = t;
                            n->next = copies;
                            copies = n;
                        }
                    }
                } else if (r->kind == SK_TMP) {
                    TUPLE* s;
                    TUPLE* d;
                    l->u.leaf.lflags &= 0x7f;
                    id = r->key;
                    if (SbvTestBitInl(temps, id))
                        goto notLast;
                    for (s = l->u.h.next; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg->base == r->base && s->u.reg.sym->kind != SK_REG)
                            goto notLast;
                    SbvSetBitInl(id, temps);
                    nUses++;
                    tempLive++;
                    l->u.leaf.lflags2 |= 0x10;
                    goto tmpCopy;
                notLast:
                    l->u.leaf.lflags2 &= ~0x10;
                tmpCopy:
                    // `phys = temp`: give the temp that register if nothing conflicts
                    d = t->u.instr.dst;
                    if (IS_COPY_OP(t->u.h.opcode) && d->u.h.kind == TK_REG && d->u.reg.reg->kind == SK_REG &&
                        l == t->u.instr.src && !(l->u.reg.sym->fl7 & 0x40) &&
                        CanColorPseudoreg(t, r, d->u.reg.reg->base)) {
                        tempLive--;
                        physLive++;
                        continue;
                    }
                    if (TY_SIZE(l->u.h.type) == 1) {
                        r->fl5 |= 0x80;
                        if (l->u.reg.sym->offset)
                            SbvSetBitInl(r->key, HighBytePseudos);
                    }
                    RS(r)->tmpUse = t;
                    RS(r)->tmpUseLeaf = l;
                } else
                    ICE(0x65f);
            nextSrc:;
            }
            if (nUses < nDefs)
                nUses = nDefs;
            pressure = base + nUses;
            if (!(t->u.h.kind == TK_TUPLIST && t->u.h.opcode == 0x2ce) && pressure > maxRegs) {
                int excess = pressure - maxRegs;
                tempLive -= excess;
                pressure -= excess;
                do {
                    SYM* r = SpillPseudo(f, cls, t, temps);
                    SbvClrBitInl(temps, r->key);
                } while (--excess);
            }
            if (pressure >= maxRegs) {
                TUPLE* sp = ColMakeSplitPoint(t, live, 0, 0);
                if (sp) {
                    SbvOr(sp->u.ins.x20.split, split);
                    b->n.flags |= 0x40000;
                }
            }
            if (ebpTest && nEbpLive + pressure > 7) {
                if (DoubleAlignThreshold && nEbpLive + pressure > 6) {
                    int w = 1, d = LOOPDEPTH(b);
                    if (d < 0)
                        w = 0;
                    else
                        for (; d > 0; d--)
                            w *= 5;
                    alignWeight += w;
                }
                nMem += CmdGetEBPCostBenefit(b, ebpSet, &ebpBenefit);
                nEbpLive = 0;
                SbvFreeListInl(ebpSet);
            }
        nextInstr:;
        }
    }
    SbvFreeCall(live);
    if (ebpTest) {
        if (ebpSet)
            SbvFreeCall(ebpSet);
        if (!Speed) {
            // /O1: give up ebp as a colour when the frame-pointer references would cost more
            if (nMem > ebpBenefit + 1) {
                MaxPhysRegs[0]--;
                regAvail[6] = 0;
            }
        } else if ((!(f->flags & 0x40000) || !(f->flags2 & 0x40000)) && (~(Module->flags454 >> 1) & 1) &&
                   alignWeight * 2 <= DoubleAlignThreshold && CmdCanDoubleAlign(f))
            CmdSetDoubleAlignFlags(f);
    }
    if (copies) {
        DEFLIST* n;
        SubsumePseudos(0, copies);
        for (n = copies; n->next; n = n->next)
            ;
        n->next = FreeDefListNodes;
        FreeDefListNodes = copies;
    }
    if (HighBytePseudos)
        SbvFreeCall(HighBytePseudos);
    if (!split->head) {
        SbvFreeCall(split);
        return 0;
    }
    {
        unsigned id;
        for (id = SbvNext(split); id != -1; id = SbvNextInl(0)) {
            GLOBREG* g;
            for (g = GlobregHash[id & 0x3ff]; g; g = g->hashNext)
                if (g->id == id)
                    break;
            if (!g)
                ICE(0x1b37);
            g->fl5 |= 2;
        }
    }
    return split;
}

// 10b0f550
// Merge a temporary into the globreg it is copied from or to (`g = t` / `t = g`), when the copy is the
// temporary's only link and the globreg's register is free over the temporary's life (regalloc.md; c2force.md
// "SubsumePseudos"): the temporary's operands are rewritten to the globreg and the copy is deleted.
void __fastcall SubsumePseudos(int unused, DEFLIST* copies)
{
    for (; copies; copies = copies->next) {
        TUPLE* c = copies->tup;
        TUPLE* gleaf;       // the globreg operand of the copy
        TUPLE* use;
        TUPLE* q;
        TUPLE* x;
        SYM* tmp;
        SYM* gsym;
        SYM* greg;
        int backward;       // the temp is the copy's source: walk back to its def
        int first, sawDef;

        if (!c)
            continue;
        tmp = c->u.instr.dst->u.reg.reg;
        if (tmp->kind == SK_TMP) {
            backward = 0;
            gleaf = c->u.instr.src;
        } else {
            tmp = c->u.instr.src->u.reg.reg;
            if (tmp->kind != SK_TMP) {
                copies->tup = 0;
                continue;
            }
            backward = 1;
            gleaf = c->u.instr.dst;
        }
        gsym = gleaf->u.reg.sym;
        greg = gleaf->u.reg.reg;
        if (tmp->fl7 & 0x40)
            continue;
        if ((tmp->fl5 & 0x80) && !(greg->fl5 & 0x80))
            continue;
        if (TY_SIZE(c->u.h.type) == 1) {
            // byte copies: the temp's byte must be the low byte of the globreg's register
            int off = backward ? c->u.instr.src->u.reg.sym->offset : c->u.instr.dst->u.reg.sym->offset;
            if (RS(gsym)->canon && gsym->offset != RS(gsym)->canon->offset)
                continue;
            if (off < 4 && off != 0)
                continue;
            if (SbvTestBit(HighBytePseudos, tmp->key))
                continue;
        } else if (SbvTestBit(HighBytePseudos, tmp->key))
            continue;
        use = backward ? c : TupFindUseSym(c, c->u.instr.dst->u.reg.sym, 0);
        if (use->u.h.opcode == 0x298)
            continue;
        // the temp's def, walking back from its use; nothing between may interfere with the globreg
        x = 0;
        for (q = use->u.ins.prev; q; q = q->u.ins.prev) {
            if (!(q->u.h.iflags & 1))
                continue;
            for (x = q->u.instr.dst; x; x = x->u.h.next) {
                if (x->u.h.kind == TK_REG && x->u.reg.reg == tmp)
                    goto foundDef;
                if (ItfPartialInterf(x, gleaf))
                    goto next;
            }
            if (backward)
                for (x = q->u.instr.src; x; x = x->u.h.next)
                    if (ItfPartialInterf(x, gleaf))
                        goto next;
        }
        continue;
    foundDef:
        if (q->u.h.opcode >= 0x1ce && q->u.h.opcode <= 0x1d1)
            continue;
        if ((c->u.h.opcode == 0x125 || c->u.h.opcode == 0x189 || c->u.h.opcode == 0x1fd) &&
            tmp->size > TY_SIZE(gleaf->u.h.type))
            continue;
        // the temp no longer has a single def
        if (!tmp->base->equivNext)
            tmp->def = 0;
        else {
            SYM* e;
            for (e = tmp->base; e; e = e->equivNext)
                if (e == tmp || (e->offset < tmp->size + tmp->offset && tmp->offset < e->size + e->offset))
                    e->def = 0;
        }
        RS(tmp)->tmpUse = 0;
        RS(tmp)->tmpUseLeaf = 0;
        first = 0;
        sawDef = 0;
        q = c;
        for (;;) {
            u8 pos;
            do
                q = backward ? q->u.ins.prev : q->u.h.next;
            while (!(q->u.h.iflags & 1));
            for (x = q->u.instr.src; x; x = x->u.h.next) {
                if (x->u.h.kind != TK_REG || x->u.reg.reg != tmp)
                    continue;
                x->u.leaf.lflags &= 0xf0;
                x->u.reg.reg = greg;
                if (first || backward)
                    x->u.reg.sym = tmp;
                else {
                    first = 1;
                    x->u.reg.sym = gsym;
                }
                if (lowerGenIntSSE2Scalar) {
                    u16 cl = TY_CLASS(x->u.h.type);
                    if ((cl == 0xd || cl == 0xe || cl == 0xf) && (gsym->kind < SK_TMP || gsym->kind > SK_TA) &&
                        gsym->size < (int)TY_SIZE(x->u.h.type))
                        x->u.h.type = gsym->ty;
                }
                if (!backward && (x->u.leaf.lflags2 & 0x10)) {
                    // the temp's last use: the globreg's last use moves here unless it already died later
                    TUPLE* p;
                    TUPLE* last = 0;
                    if (gleaf->u.leaf.lflags2 & 0x10)
                        goto fixPair;
                    x->u.leaf.lflags2 &= ~0x10;
                    for (p = q->u.ins.prev; p != copies->tup; p = p->u.ins.prev) {
                        TUPLE* y;
                        if (!(p->u.h.iflags & 1))
                            continue;
                        last = 0;
                        for (y = p->u.instr.src; y; y = y->u.h.next)
                            if (y->u.h.kind == TK_REG && y->u.reg.reg == greg)
                                last = y;
                        if (last) {
                            if (last->u.leaf.lflags2 & 0x10) {
                                DEFLIST* n;
                                for (n = copies->next; n; n = n->next) {
                                    TUPLE* d;
                                    if (n->tup == p && ((1 << (d = p->u.instr.dst)->u.h.kind) & 6) &&
                                        d->u.reg.sym->def) {
                                        if (!(RS(d->u.reg.reg)->tmpUseLeaf->u.leaf.lflags2 & 0x10))
                                            n->tup = 0;
                                        break;
                                    }
                                }
                                last->u.leaf.lflags2 &= ~0x10;
                                x->u.leaf.lflags2 |= 0x10;
                            }
                            break;
                        }
                    }
                fixPair: {
                        // of two operands naming the globreg, only the later keeps the last-use mark
                        TUPLE* prev = 0;
                        for (x = q->u.instr.src; x; x = x->u.h.next) {
                            if (x->u.h.kind == TK_REG && x->u.reg.reg == greg) {
                                if (prev && (prev->u.leaf.lflags2 & 0x10)) {
                                    prev->u.leaf.lflags2 &= ~0x10;
                                    x->u.leaf.lflags2 |= 0x10;
                                }
                                prev = x;
                            }
                        }
                    }
                    goto done;
                }
                x->u.leaf.lflags2 |= 0x10;
            }
            if (!q->u.instr.dst)
                continue;
            pos = 1;
            for (x = q->u.instr.dst; x; pos++) {
                TUPLE* nx = x->u.h.next;
                if (x->u.h.kind == TK_REG && x->u.reg.reg == tmp) {
                    TUPLE* d0 = q->u.instr.dst;
                    x->u.leaf.lflags &= 0xf0;
                    if (x == d0 || ((q->u.h.opcode == 0xd9 || q->u.h.opcode == 9) && x == d0->u.h.next) ||
                        q->u.h.opcode == 0x298) {
                        TUPLE* y;
                        u8 k = 0;
                        x->u.reg.reg = greg;
                        sawDef = 1;
                        if (first || !backward) {
                            x->u.reg.sym = tmp;
                            x->u.leaf.stack_bias = 1;
                            if (backward && (x->u.leaf.lflags2 & 0x10))
                                goto done;
                        } else {
                            TUPLE* sv;
                            x->u.reg.sym = gsym;
                            first = 1;
                            x->u.leaf.stack_bias = copies->tup->u.instr.dst->u.leaf.stack_bias;
                            if (!x->u.leaf.stack_bias) {
                                // keep the exit-save that followed the copy right after the new def
                                sv = copies->tup->u.h.next;
                                if (sv->u.h.opcode == 0x296 && q->u.h.next != copies->tup) {
                                    if (sv->u.ins.prev)
                                        sv->u.ins.prev->u.h.next = sv->u.h.next;
                                    if (sv->u.h.next)
                                        sv->u.h.next->u.ins.prev = sv->u.ins.prev;
                                    sv->u.h.next = 0;
                                    sv->u.ins.prev = 0;
                                    sv->u.h.next = q->u.h.next;
                                    q->u.h.next = sv;
                                    sv->u.ins.prev = q;
                                    sv->u.h.next->u.ins.prev = sv;
                                }
                            }
                            if (x->u.leaf.lflags2 & 0x10)
                                goto done;
                        }
                        // a two-address def: tie it to the source operand naming the globreg
                        for (y = q->u.instr.src; y; y = y->u.h.next, k++)
                            if (y->u.h.kind == TK_REG && y->u.reg.reg == greg) {
                                x->u.leaf.lflags = (x->u.leaf.lflags & 0xf0) | ((k + 1) & 0xf);
                                y->u.leaf.lflags = (y->u.leaf.lflags & 0xf0) | (pos & 0xf);
                                break;
                            }
                    } else {
                        // a second def of the temp: remove that operand
                        TUPLE* p;
                        TUPLE* pp = 0;
                        TUPLE* y;
                        for (p = d0; p && p != x; p = p->u.h.next)
                            pp = p;
                        if (pp)
                            pp->u.h.next = nx;
                        else
                            q->u.instr.dst = nx;
                        if ((1 << x->u.h.kind) & TK_MEMREF_MASK)
                            TupRemoveMemRefRegs(q, x);
                        TupFree(x);
                        if (!backward && !sawDef)
                            first = 0;
                        for (y = q->u.instr.src; y; y = y->u.h.next)
                            if (y->u.h.kind == TK_REG && y->u.reg.reg == greg) {
                                y->u.leaf.lflags2 &= ~0x10;
                                break;
                            }
                    }
                }
                x = nx;
            }
        }
    done:
        c = copies->tup;
        c->u.ins.prev->u.h.next = c->u.h.next;
        c->u.h.next->u.ins.prev = c->u.ins.prev;
        TupFree(c);
    next:;
    }
}

// 10b0fc40
// Is the globreg of regLeaf dead after leaf's def, so that a copy can reuse it? Looks for a copy in the list
// that reads the same register and whose result is the same use, with no def or use of the register between.
int __fastcall GlobregDeemedDead(TUPLE* leaf, TUPLE* regLeaf, DEFLIST* copies)
{
    TUPLE* def;
    TUPLE* use;
    TUPLE* d;
    SYM* r;
    int pos;

    if (!((1 << leaf->u.h.kind) & 6) || !(def = leaf->u.reg.sym->def))
        return 0;
    r = regLeaf->u.reg.reg;
    use = TupFindUseSym(def, def->u.instr.dst->u.reg.sym, &pos);
    if (TupFindSrcSym(use, leaf->u.reg.sym)->u.leaf.lflags & 0x20)
        return 0;
    d = use->u.instr.dst;
    if (!d || !((1 << d->u.h.kind) & 6) || !d->u.reg.sym->def || d->u.reg.sym != d->u.reg.reg)
        return 0;
    if (leaf->u.reg.sym != leaf->u.reg.reg && leaf->u.reg.reg != d->u.reg.reg)
        return 0;
    for (; copies; copies = copies->next) {
        TUPLE* c = copies->tup;
        TUPLE* cd = c->u.instr.dst;
        TUPLE* cs = c->u.instr.src;
        if (cd && ((1 << cd->u.h.kind) & 6) && cd->u.reg.sym->def && cs->u.h.kind == TK_REG &&
            LGR(cs)->kind == 2 && cs->u.reg.reg == r && (cs->u.leaf.lflags2 & 0x10) &&
            TupFindUseSym(c, cd->u.reg.sym, &pos) == use) {
            TUPLE* p = def->u.h.next;
            TUPLE* end;
            if (p == c)
                return 1;
            end = c->u.ins.prev->u.h.next;
            for (; p != end; p = p->u.h.next) {
                if (p->u.h.iflags & 1) {
                    if (RegFindInDstList(r, p))
                        return 0;
                    if (RegFindInSrcList(r, p))
                        return 0;
                }
            }
            return 1;
        }
    }
    return 0;
}

// 10b0fdb0
// Coalesce copies between globregs: `d = s` where d has one def (d becomes s) or s's only def is the
// instruction just before (s becomes d), when s is not killed over the range. Also counts defs in nrefs.
void __fastcall SubsumeGlobregs(FUNC* f, SBV** newGlobregs)
{
    TUPLE* t;
    TUPLE* l;
    DEFLIST* copies = 0;
    DEFLIST* n;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            TUPLE* s;
            if (l->u.h.kind != TK_REG || LGR(l)->kind != 2)
                continue;
            LGR(l)->nrefs++;
            if (IS_COPY_OP(t->u.h.opcode) && l->u.leaf.stack_bias) {
                s = t->u.instr.src;
                if (s->u.h.kind == TK_REG && LGR(s)->kind == 2 && s->u.reg.sym->kind != 0xd && !s->u.h.next &&
                    !t->u.instr.dst->u.h.next) {
                    n = ColGetNewDefList();
                    n->tup = t;
                    n->next = copies;
                    copies = n;
                }
            }
        }
    }
    for (n = copies; n; n = n->next) {
        TUPLE* c = n->tup;
        GLOBREG* gone;          // the web that disappears
        GLOBREG* keep;          // the web that takes over its references
        TUPLE* keepLeaf;
        SYM* goneSym;
        SYM* keepSym;
        TUPLE* last;
        TUPLE* p;
        BLOCK* b;
        GLOBREG* dg = LGR(c->u.instr.dst);

        if (dg->nrefs == 1) {
            keepLeaf = c->u.instr.src;
            keep = LGR(keepLeaf);
            goneSym = c->u.instr.dst->u.reg.sym;
            gone = dg;
        } else {
            gone = LGR(c->u.instr.src);
            if (gone->nrefs != 1)
                continue;
            for (p = c->u.ins.prev; p; p = p->u.ins.prev) {
                if (p->u.h.iflags & 1)
                    break;
                if (p->u.h.kind == TK_LABEL)
                    break;
            }
            if (!p || !(p->u.h.iflags & 1) || p->u.h.opcode == 0x295 || !p->u.instr.dst ||
                p->u.instr.dst->u.h.kind != TK_REG || LGR(p->u.instr.dst) != gone ||
                ((c->u.h.type ^ p->u.instr.dst->u.h.type) & 0xfff))
                continue;
            keepLeaf = c->u.instr.dst;
            goneSym = c->u.instr.src->u.reg.sym;
            keep = dg;
        }
        keepSym = keepLeaf->u.reg.sym;
        // the last use of gone: its last block's end if live out, else the last instruction reading it
        last = gone->lastBlk->end;
        if (!SbvTestBitInl(CB(gone->lastBlk)->liveOut, gone->id)) {
            if (last->u.h.kind == TK_BLOCK)
                last = last->u.ins.prev;
            for (;; last = last->u.ins.prev) {
                if (!(last->u.h.iflags & 1))
                    continue;
                for (l = last->u.instr.src; l; l = l->u.h.next)
                    if (l->u.h.kind == TK_REG && LGR(l) == gone)
                        goto found;
            }
        }
    found:
        if (ComponentKilled(last, keepSym, c, gone))
            continue;
        if (TY_SIZE(goneSym->ty) > TY_SIZE(keepSym->ty))
            continue;
        if (last->u.h.iflags & 1)
            last = last->u.h.next;
        if (RS(goneSym)->canon)
            goneSym = RS(goneSym)->canon;
        keepSym->fl7 &= ~0x40;
        for (p = c->u.h.next; p != last; p = p->u.h.next) {
            if (!(p->u.h.iflags & 1))
                continue;
            for (l = p->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind != TK_REG || LGR(l) != gone)
                    continue;
                l->u.reg.reg = (SYM*)keep;
                if (l->u.reg.sym == goneSym)
                    l->u.reg.sym = keepSym;
                else {
                    SYM* e = SymMakeEquiv(keepSym, l->u.h.type, TY_SIZE(l->u.h.type),
                                          l->u.reg.sym->offset - goneSym->offset);
                    l->u.reg.sym = e;
                    RS(e)->canon = RS(keepSym)->canon ? RS(keepSym)->canon : keepSym;
                }
            }
        }
        // move gone's liveness to keep in every block from c's block to gone's last block
        for (p = c; p->u.h.kind != TK_BLOCK || !p->u.ins.x20.bb; p = p->u.ins.prev)
            ;
        for (b = p->u.ins.x20.bb;; b = (BLOCK*)b->n.next) {
            if (SbvTestBitInl(CB(b)->liveIn, gone->id)) {
                SbvClrBitInl(CB(b)->liveIn, gone->id);
                SbvSetBitInl(keep->id, CB(b)->liveIn);
            }
            if (SbvTestBitInl(CB(b)->liveOut, gone->id)) {
                SbvClrBitInl(CB(b)->liveOut, gone->id);
                SbvSetBitInl(keep->id, CB(b)->liveOut);
            }
            if (b == gone->lastBlk)
                break;
        }
        {
            BLOCK* x;
            for (x = keep->lastBlk; x; x = (BLOCK*)x->n.next)
                if (x == b) {
                    keep->lastBlk = b;
                    break;
                }
        }
        SbvClrBitInl(newGlobregs[RegClass[TY_CLASS(gone->sym->ty)]], gone->id);
        if (gone->fl6 & 4)
            keep->fl6 |= 4;
        ColRemoveGlobregFromHashTable(gone, 0);
        if (keep == LGR(c->u.instr.dst)) {
            // s's def (the instruction before c) now defines d directly
            for (p = c->u.ins.prev; p; p = p->u.ins.prev)
                if ((p->u.h.iflags & 1) || p->u.h.kind == TK_LABEL)
                    break;
            p->u.instr.dst->u.reg.sym = keepSym;
            p->u.instr.dst->u.reg.reg = (SYM*)keep;
        }
        c->u.ins.prev->u.h.next = c->u.h.next;
        c->u.h.next->u.ins.prev = c->u.ins.prev;
        TupFree(c);
    }
    {
        int i;
        GLOBREG* g;
        for (i = 0; i < 0x400; i++)
            for (g = GlobregHash[i]; g; g = g->hashNext)
                g->nrefs = 0;
    }
    if (copies) {
        for (n = copies; n->next; n = n->next)
            ;
        n->next = FreeDefListNodes;
        FreeDefListNodes = copies;
    }
}

/* ======== part B ======== */
// color.obj part B: Spillcosts .. InsertNewGlobregs (10b10420..10b1345b)

// SbvFree with its null check; SbvFreeList stays a call (OrderGlobregs, SpillObvious)
__forceinline static void SbvFreeB(SBV* v)
{
    if (v) {
        SbvFreeList(v);
        *(SBV**)v = rgbvFreeList[v->kind];
        rgbvFreeList[v->kind] = v;
    }
}

// SbvFree with SbvFreeList inlined too (ColProcessSplitGlobregs)
__forceinline static void SbvFreeAllInl(SBV* v)
{
    if (v) {
        SbvFreeListInl(v);
        *(SBV**)v = rgbvFreeList[v->kind];
        rgbvFreeList[v->kind] = v;
    }
}

// SbvNext exactly as bitvect.c writes it (BitScan64 returning bit+32*hi, then base + bit); the original inlines
// the continuation call SbvNext(0) and keeps the first SbvNext(v) out of line
__forceinline static int BitScan64B(unsigned __int64 w)
{
    unsigned lo = (unsigned)w, hi = (unsigned)(w >> 32);
    int add = 0;
    unsigned long i;
    if (lo == 0) {
        add = 32;
        lo = hi;
    }
    if (_BitScanForward(&i, lo))
        return i + add;
    return -1;
}

__forceinline static unsigned SbvNextB(SBV* v)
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
    bit = BitScan64B(SbvNext_bitsLast);
    if (bit == -1)
        return -1;
    r = SbvNext_sbvLast->base + bit;
    SbvNext_bitsLast &= BIT_clear_masks[r & 63];
    return r;
}

// copy-preference count of g for physical register reg (regalloc.md 4.1); inline in the original
__forceinline static void AddPref(GLOBREG* g, SYM* reg)
{
    PREF* p;
    for (p = g->prefs; p; p = p->next) {
        if (p->reg == reg) {
            p->count++;
            return;
        }
    }
    p = (PREF*)getmem(7, sizeof(PREF));
    p->reg = reg;
    p->count = 1;
    p->next = g->prefs;
    g->prefs = p;
}

// register-to-register move opcodes that carry a copy preference
#define IS_MOVE(op) ((op) == 1 || (op) == 0x11f || (op) == 0x1fd || (op) == 0x17f || (op) == 0x181 \
                     || (op) == 0x125 || (op) == 0x189)

// 10b10420
// SbvNext as inlined in SpillObvious 10b11560: bsf on the low or high word, base + (bit + 32 * high)
__forceinline static unsigned SbvNextO(SBV* v)
{
    unsigned w;
    int add;
    unsigned long i;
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
    add = 0;
    w = (unsigned)SbvNext_bitsLast;
    if (w == 0) {
        w = (unsigned)(SbvNext_bitsLast >> 32);
        add = 32;
    }
    if (!_BitScanForward(&i, w))
        return -1;
    r = SbvNext_sbvLast->base + (i + add);
    SbvNext_bitsLast &= BIT_clear_masks[r & 63];
    return r;
}


// Priorities, benefits and preferences of the globregs of class cls in `set` (regalloc.md 3.2, 4.1). Each block
// is walked forwards with `list` = the globregs live at that point and `died` = those whose range ended in the
// block; at the block's end every globreg referenced there gets its block cost times P*w, where P is the number of
// globregs referenced in the block, and live-through ones lose P*w. Registers clobbered by physical-register
// defs/uses are removed from the avail sets of the globregs live across them.
void __fastcall Spillcosts(FUNC* f, int cls, SBV* set)
{
    SBV* liveSet = SbvCreateInl(8);
    SBV* physLive = SbvCreateInl(8);
    BLOCK* prevB = 0;
    BLOCK* b;
    GREDGE* e;
    GLOBREG* list = 0;
    GLOBREG* died;
    GLOBREG* g;
    GLOBREG* h;
    GLOBREG* p;
    SBV* defs;
    SBVNODE* nd;
    TUPLE* t;
    TUPLE* l;
    TUPLE* x;
    SYM* r;
    u32 id;
    int w, c, cnt, P;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        if (!SbvAnyCommon(CB(b)->present, set))
            continue;
        // the live list carries over from the previous block when it falls into this one with the same set
        if (prevB) {
            for (e = b->n.preds; e; e = e->next_pred)
                if (e->src == &prevB->n)
                    break;
            if (e && SbvCmp(CB(prevB)->liveOut, CB(b)->liveIn))
                goto have_list;
        }
        list = 0;
        SbvCopy(CB(b)->liveIn, liveSet);
        SbvAnd(set, liveSet);
        for (id = SbvNext(liveSet); id != -1; id = SbvNextO(0)) {
            g = ColGetGlobregInl(id);
            g->next = list;
            list = g;
        }
    have_list:
        prevB = b;
        SbvCopy(CB(b)->regsIn, physLive);
        for (g = list; g; g = g->next) {
            if (!g->firstBlk)
                g->firstBlk = b;
            g->lastBlk = b;
        }
        died = 0;
        defs = SbvCreateInl(8);
        if (!Speed)
            w = 1;
        else if (PogoFlag == 2) {
            if (PogoMaxCount == 0)
                w = 1;
            else if (b->count <= 0)
                w = 1;
            else
                w = (int)(b->count * 10000 / PogoMaxCount) + 1;
        } else
            w = 1 << LOOPDEPTH(b);

        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;

            // ---- sources ----
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind != TK_REG || RegClass[TY_CLASS(l->u.h.type)] != cls)
                    continue;
                r = l->u.reg.reg->base;
                if (r->kind != 2) {
                    if (r->kind == 1 && SbvTestBitInl(AvailPhysRegs[cls], r->key)) {
                        if (l->u.reg.sym->kind != SK_TMP) {
                            for (h = list; h; h = h->next)
                                SbvClrBitInl(h->avail, r->key);
                        } else if ((l->u.leaf.lflags2 & 0x10) && !(l->u.leaf.lflags & 0x80))
                            SbvClrBitInl(physLive, r->key);
                        x = t->u.instr.dst;
                        if (IS_MOVE(t->u.h.opcode) && x->u.h.kind == TK_REG
                            && ((GLOBREG*)x->u.reg.reg)->kind == 2 && !((GLOBREG*)x->u.reg.reg)->color)
                            AddPref((GLOBREG*)x->u.reg.reg, r);
                    }
                    continue;
                }
                g = (GLOBREG*)r;
                if (g->color) {
                    // already coloured: its register is busy here
                    if (!(g->fl6 & 8)) {
                        g->fl6 |= 8;
                        g->next = died;
                        died = g;
                    }
                    if ((l->u.leaf.lflags2 & 0x10) && !(l->u.leaf.lflags & 0x80))
                        SbvClrBitInl(physLive, g->color->key);
                    x = t->u.instr.dst;
                    if (IS_MOVE(t->u.h.opcode) && x->u.h.kind == TK_REG
                        && ((GLOBREG*)x->u.reg.reg)->kind == 2 && !((GLOBREG*)x->u.reg.reg)->color)
                        AddPref((GLOBREG*)x->u.reg.reg, g->color);
                    if (t->u.h.opcode == OP_LEA && x->u.h.kind == TK_REG
                        && ((GLOBREG*)x->u.reg.reg)->kind == 2 && !((GLOBREG*)x->u.reg.reg)->color)
                        AddPref((GLOBREG*)x->u.reg.reg, g->color);
                    continue;
                }
                if (!(g->fl5 & 1)) {
                    SbvSetBitInl(g->id, defs);
                    continue;
                }
                if (t->u.h.opcode == 0x296) {
                    // exit save: costs a load where the variable is live out of its loop
                    if (!Speed || !b->loop || !RS(l->u.reg.sym)->vinfo
                        || SbvTestBit(LOOP_SBV38(b->loop), *RS(l->u.reg.sym)->vinfo)) {
                        if (Speed)
                            c = 2;
                        else {
                            u8 k = l->u.reg.sym->kind;
                            c = (k == 3 || k == 4 || k == 5 || k == 6) ? regAvail[6] + 3 : 6;
                        }
                        g->benefit -= c * w;
                        g->nEnter++;
                        g->fl5 |= 4;
                    } else
                        g->nEnter++;
                } else {
                    if (CmdCanDirectSubstitute(t, l))
                        c = CmdSubCost(t, l->u.reg.sym);
                    else {
                        c = CmdLoadCost(l->u.reg.sym);
                        if (l->u.leaf.lflags & 0x20) {
                            for (x = l->u.h.next; x; x = x->u.h.next) {
                                if (x->u.h.kind == TK_REG && x->u.reg.reg == l->u.reg.reg) {
                                    g->nEnter++;
                                    break;
                                }
                            }
                        }
                    }
                    g->u18.blkcost += c;
                    g->nrefs++;
                    g->benefit += c * w;
                    if (!(l->u.leaf.lflags & 0x20))
                        g->fl5 |= 4;
                }
                g->fl6 |= 0x10;
                if ((l->u.leaf.lflags2 & 0x10) && !(l->u.leaf.lflags & 0xf)) {
                    // last use: g moves from the live list to the died list, unless redefined in place
                    for (x = t->u.instr.dst; x; x = x->u.h.next) {
                        if (x->u.h.kind == TK_REG && x->u.reg.reg == (SYM*)g) {
                            if (x->u.leaf.lflags & 0xf)
                                goto next_src;
                            break;
                        }
                    }
                    if (list == g)
                        list = list->next;
                    else {
                        for (p = list; p->next != g; p = p->next)
                            ;
                        p->next = g->next;
                    }
                    g->fl6 |= 8;
                    g->next = died;
                    died = g;
                }
            next_src:;
            }

            // calls and other clobbers mark everything live across them
            if ((u8)t->u.ins.seqno & 2)
                for (g = list; g; g = g->next)
                    g->fl6 |= 2;

            // ---- destinations ----
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind != TK_REG) {
                    if (l->u.h.kind == TK_REGSET)
                        for (h = list; h; h = h->next)
                            SbvMinus((SBV*)l->u.set.value, h->avail);
                    continue;
                }
                if (RegClass[TY_CLASS(l->u.h.type)] != cls)
                    continue;
                r = l->u.reg.reg->base;
                if (r->kind == 2) {
                    g = (GLOBREG*)r;
                    if (g->color) {
                        u32 n;
                        if (!(g->fl6 & 8)) {
                            g->fl6 |= 8;
                            g->next = died;
                            died = g;
                        }
                        n = g->color->key;
                        SbvSetBitInl(n, physLive);
                        x = t->u.instr.src;
                        if (t->u.h.opcode == OP_LEA && x->u.h.kind == TK_EA && x->u.mem.base
                            && ((GLOBREG*)x->u.mem.base->u.reg.reg)->kind == 2
                            && !((GLOBREG*)x->u.mem.base->u.reg.reg)->color)
                            AddPref((GLOBREG*)x->u.mem.base->u.reg.reg, g->color);
                        if (IS_MOVE(t->u.h.opcode) && x->u.h.kind == TK_REG
                            && (h = (GLOBREG*)x->u.reg.reg)->kind == 2 && (h->fl5 & 1)
                            && ((t->u.h.type & 0xfff) != 1
                                || (!(x->u.reg.sym->offset & 1) && !(l->u.reg.sym->offset & 1)))) {
                            p = h;
                            if (!p->color)
                                AddPref(p, g->color);
                            for (h = list; h; h = h->next)
                                if (h != p)
                                    SbvClrBitInl(h->avail, n);
                        } else {
                            for (h = list; h; h = h->next)
                                SbvClrBitInl(h->avail, n);
                        }
                        continue;
                    }
                    if (!(g->fl5 & 1)) {
                        SbvSetBitInl(g->id, defs);
                        continue;
                    }
                    if (t->u.h.opcode == 0x295) {
                        // enterload: its load is saved if g gets a register
                        g->benefit -= CmdLoadCost(l->u.reg.sym) * w;
                        g->fl5 |= 4;
                        if (l->u.leaf.lflags2 & 0x80)
                            g->fl6 |= 1;
                    } else {
                        if (!CmdCanDirectSubstitute(t, l)) {
                            if (Speed)
                                c = 2;
                            else {
                                u8 k = l->u.reg.sym->kind;
                                c = (k == 3 || k == 4 || k == 5 || k == 6) ? regAvail[6] + 3 : 6;
                            }
                        } else if (!(l->u.leaf.lflags & 0xf))
                            c = CmdSubCost(t, l->u.reg.sym);
                        else
                            c = 0;
                        g->u18.blkcost += c;
                        g->nrefs++;
                        g->benefit += c * w;
                        if (!g->lastDef) {
                            if (!CmdCanFoldDef(t))
                                g->fl5 |= 4;
                        } else if (!(g->fl5 & 4)
                                   && (g->lastDef->u.h.opcode != t->u.h.opcode || TupCmpInstrs(g->lastDef, t)))
                            g->fl5 |= 4;
                    }
                    if (!(g->fl5 & 8)) {
                        if (!LEAF_GLOBID(l) || UsesNonGlobregRegs(t))
                            g->fl5 |= 8;
                        else if (g->lastDef
                                 && (g->lastDef->u.h.opcode != t->u.h.opcode || TupCmpInstrs(g->lastDef, t)
                                     || (u8)t->u.ins.seqno != (u8)g->lastDef->u.ins.seqno))
                            g->fl5 |= 8;
                    }
                    g->lastDef = t;
                    SbvMinus(physLive, g->avail);
                    if (!g->firstBlk)
                        g->firstBlk = b;
                    g->fl6 |= 0x10;
                    g->lastBlk = b;
                    if (!(l->u.leaf.lflags & 0xf)) {
                        // a def starts the range: back from the died list to the live list
                        if (g->fl6 & 8) {
                            g->fl6 &= ~8;
                            if (died == g) {
                                died = died->next;
                                g->next = list;
                                list = g;
                                continue;
                            }
                            for (p = died; p->next != g; p = p->next)
                                ;
                            p->next = g->next;
                        }
                        g->next = list;
                        list = g;
                    }
                } else if (r->kind == 1 && SbvTestBitInl(AvailPhysRegs[cls], r->key)) {
                    x = t->u.instr.src;
                    if (IS_MOVE(t->u.h.opcode) && x->u.h.kind == TK_REG
                        && (p = (GLOBREG*)x->u.reg.reg)->kind == 2 && (p->fl5 & 1)
                        && ((x->u.leaf.lflags2 & 0x10) || x->u.reg.sym->base == x->u.reg.sym
                            || NoOverlappingEnregisterableSyms(t))) {
                        if (!p->color)
                            AddPref(p, r);
                        for (h = list; h; h = h->next)
                            if (h != p)
                                SbvClrBitInl(h->avail, r->key);
                    } else {
                        for (h = list; h; h = h->next)
                            SbvClrBitInl(h->avail, r->key);
                    }
                    if (l->u.reg.sym->kind == SK_TMP && (l->u.leaf.lflags2 & 0x10))
                        SbvSetBitInl(r->key, physLive);
                }
            }
        }

        // P = globregs referenced in the block (regalloc.md 3.2)
        cnt = 0;
        for (nd = defs->head; nd; nd = nd->next)
            cnt += BvBitCount(nd->bits);
        SbvFreeListInl(defs);
        *(SBV**)defs = rgbvFreeList[defs->kind];
        rgbvFreeList[defs->kind] = defs;
        for (g = died; g; g = g->next)
            cnt++;
        for (g = list; g; g = g->next)
            if (g->fl6 & 0x10)
                cnt++;
        P = cnt * w;
        for (; died; died = died->next) {
            if (!died->color) {
                died->prio += died->u18.blkcost * P;
                died->fl6 &= ~0x10;
                died->u18.blkcost = 0;
            }
            died->fl6 &= ~8;
        }
        for (g = list; g; g = g->next) {
            if (!(g->fl6 & 0x10)) {
                if (PogoFlag == 2)
                    g->prio -= w;
                else
                    g->prio -= P;
            } else {
                g->fl6 &= ~0x10;
                g->prio += g->u18.blkcost * P;
                g->u18.blkcost = 0;
            }
        }
    }
    SbvFreeList(liveSet);
    *(SBV**)liveSet = rgbvFreeList[liveSet->kind];
    rgbvFreeList[liveSet->kind] = liveSet;
    SbvFreeList(physLive);
    *(SBV**)physLive = rgbvFreeList[physLive->kind];
    rgbvFreeList[physLive->kind] = physLive;
}

// 10b11560
// Globregs with fewer than two references are spilled at once unless they are an enterload's only value
// (regalloc.md 3.6.7); those with exactly two may have their def substituted (CmdSubstDef).
void __fastcall SpillObvious(FUNC* f, int cls, SBV* set, SBV* splits)
{
    unsigned id;
    GLOBREG* g;
    SBV* spilled = 0;

    for (id = SbvNext(set); id != -1; id = SbvNextO(0)) {
        g = ColGetGlobregInl(id);
        if (g->nrefs < 2) {
            if (g->benefit <= 0 || (g->lastDef && g->lastDef->u.h.opcode != 0x295)) {
                Spill(f, g);
                if (!spilled)
                    spilled = SbvCreateInl(8);
                SbvSetBitCall(id, spilled);
            }
        } else if (g->nrefs == 2)
            spilled = CmdSubstDef(g, id, spilled);
    }
    if (spilled) {
        SbvMinus(spilled, set);
        if (splits)
            SbvMinus(spilled, splits);
        else if (NeedNewLives) {
            SBV* nl = (SBV*)NeedNewLives;
            SbvMinus(spilled, nl);
            if (nl->head == 0) {
                SbvFreeList(nl);
                *(SBV**)nl = rgbvFreeList[nl->kind];
                rgbvFreeList[nl->kind] = nl;
                NeedNewLives = 0;
            }
        }
        SbvFreeList(spilled);
        *(SBV**)spilled = rgbvFreeList[spilled->kind];
        rgbvFreeList[spilled->kind] = spilled;
        CorrectDeadBits(f, 0);
    }
}

// 10b11770
// Builds SortedGlobregs for one register class. A globreg with no register left gets split (InsertAdditionalSplitsOne)
// and is recorded in the split set, which is created on demand and returned.
SBV* __fastcall OrderGlobregs(FUNC* f, int cls, SBV* splits)
{
    GLOBREG* list = 0;
    int i;
    GLOBREG* g;
    SBV* regs = SbvCreateFrom(AvailPhysRegs[cls]);
    SBV* byteRegs = SbvCreateFrom((SBV*)ByteAbleRegs);

    if (!regAvail[6])                   // ebp
        SbvClrBit(regs, 6);
    if (!regAvail[4]) {                 // ebx
        SbvClrBit(regs, 4);
        SbvClrBit(byteRegs, 4);
    }
    for (i = 0; i < 0x400; i++) {
        for (g = GlobregHash[i]; g; g = g->hashNext) {
            if (RegClass[TY_CLASS(g->sym->ty)] != cls)
                continue;
            CmdSetConstraints(g);
            if (g->avail->head == 0 && !(g->fl5 & 2)) {
                g->fl5 |= 2;
                if (!splits)
                    splits = SbvCreateInl(8);
                SbvSetBitInl(g->id, splits);
                InsertAdditionalSplitsOne(g, (g->fl5 & 0x80) ? byteRegs : regs);
            }
            list = InsertInList(g, list);
        }
    }
    SbvFreeB(regs);
    SbvFreeB(byteRegs);
    SortedGlobregs = list;
    return splits;
}

// 10b11970
// Sorted insert: priority descending, then def ordinal descending (regalloc.md 3.4). Returns the new head.
GLOBREG* __fastcall InsertInList(GLOBREG* g, GLOBREG* list)
{
    GLOBREG* p;
    g->fl5 &= ~1;
    g->next = 0;
    if (!list)
        return g;
    if (g->prio > list->prio || (g->prio == list->prio && g->defOrd >= list->defOrd)) {
        g->next = list;
        list->u18.prev = g;
        return g;
    }
    p = list;
    while ((g->prio < p->prio || (g->prio == p->prio && g->defOrd < p->defOrd)) && p->next)
        p = p->next;
    if (p->prio > g->prio || (p->prio == g->prio && p->defOrd > g->defOrd)) {
        p->next = g;
        g->u18.prev = p;
        return list;
    }
    g->next = p;
    g->u18.prev = p->u18.prev;
    p->u18.prev->next = g;
    p->u18.prev = g;
    return list;
}

// 10b119f0
// Re-queues a deferred globreg among the deferred ones (fl5 & 0x40) by benefit; it takes its neighbour's priority.
GLOBREG* __fastcall InsertByBenefit(int unused, GLOBREG* g)
{
    GLOBREG* list = SortedGlobregs;
    GLOBREG* p = list;
    GLOBREG* nx;

    g->next = 0;
    g->u18.prev = 0;
    if (g->sym->kind == SK_COMPLEX) {
        for (nx = p->next; nx; nx = p->next)
            p = nx;
    } else {
        while (!(p->fl5 & 0x40) && (nx = p->next) != 0)
            p = nx;
        if (p->fl5 & 0x40) {
            if ((g->benefit <= p->benefit || p->sym->kind == SK_COMPLEX) && p == list) {
                g->next = list;
                list->u18.prev = g;
                g->prio = list->prio;
                return g;
            }
            while (g->benefit > p->benefit) {
                if (p->sym->kind == SK_COMPLEX || !p->next)
                    break;
                p = p->next;
            }
            if (p->benefit < g->benefit && p->sym->kind != SK_COMPLEX) {
                p->next = g;
                g->u18.prev = p;
                g->prio = p->prio;
                return list;
            }
            g->next = p;
            g->u18.prev = p->u18.prev;
            p->u18.prev->next = g;
            p->u18.prev = g;
            g->prio = p->prio;
            return list;
        }
    }
    p->next = g;
    g->u18.prev = p;
    g->prio = p->prio;
    return list;
}

// 10b11ad0
// Unlinks the globregs being split (fl5 & 2) from SortedGlobregs; returns the new head.
GLOBREG* __fastcall RemoveSplitGlobregs(int unused)
{
    GLOBREG* list = SortedGlobregs;
    GLOBREG* g;
    GLOBREG* nx;
    for (g = list; g; g = nx) {
        nx = g->next;
        if (g->fl5 & 2) {
            if (list == g) {
                list = nx;
                if (nx)
                    nx->u18.prev = 0;
            } else {
                g->u18.prev->next = nx;
                if (nx)
                    nx->u18.prev = g->u18.prev;
            }
        }
    }
    return list;
}

#pragma inline_depth()
// 10b11b20
// Recomputes the live ranges of the globregs in `splits` after split points were inserted: the blocks that
// reference them are collected, liveness is redone in batches of 32 globregs (one bit each, kept in .color),
// then the split pieces are rewritten as new globregs.
void __fastcall ColProcessSplitGlobregs(FUNC* f, SBV* splits, int cls)
{
    GLOBREG* first;
    GLOBREG* last;
    GLOBREG* g;
    GLOBREG* batch;
    GLOBREG* rest;
    BLKLIST* head;
    BLKLIST* tail;
    BLKLIST* n;
    BLOCK* b;
    unsigned id;
    u32 mask;
    u32 gk;

    id = SbvNext(splits);
    g = ColGetGlobregInl(id);
    g->fl5 &= ~2;
    first = g;
    g->color = 0;
    g->next = 0;
    last = g;
    while ((id = SbvNextB(0)) != -1) {
        g = ColGetGlobregInl(id);
        g->fl5 &= ~2;
        g->color = 0;
        g->next = 0;
        last->next = g;
        last = g;
    }

    head = tail = 0;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        if (SbvAnyCommon(CB(b)->present, splits)) {
            n = (BLKLIST*)FreeBlockListNodes;
            if (n)
                FreeBlockListNodes = n->next;
            else
                n = (BLKLIST*)getmem(7, sizeof(BLKLIST));
            n->block = b;
            n->next = 0;
            n->prev = tail;
            tail = n;
            if (!n->prev)
                head = n;
            else
                n->prev->next = n;
            b->n.flags &= ~0x40000;
            SbvMinus(splits, CB(b)->liveIn);
            SbvMinus(splits, CB(b)->liveOut);
            n->regsIn = CB(b)->regsIn;
            n->regsOut = CB(b)->regsOut;
            b->n.flags |= 1;
        } else {
            b->n.flags &= ~1;
            if (b->n.flags & 0x40000) {
                TUPLE* t = b->first;
                TUPLE* nx;
                b->n.flags &= ~0x40000;
                if (t != b->end) {
                    do {
                        nx = t->u.h.next;
                        if (t->u.h.kind == TK_SPLITPOINT) {
                            SbvFreeAllInl(t->u.split.i.x20.split);
                            t->u.split.i.x20.split = 0;
                            t->u.ins.prev->u.h.next = t->u.h.next;
                            t->u.h.next->u.ins.prev = t->u.ins.prev;
                            TupFree(t);
                        }
                        t = nx;
                    } while (nx != b->end);
                }
            }
        }
    }

    batch = first;
    for (;;) {
        mask = 1;
        rest = 0;
        for (g = batch; g; g = g->next) {
            g->fl5 |= 2;
            g->color = (SYM*)mask;
            mask += mask;
            if (mask == 0) {
                rest = g->next;
                break;
            }
        }
        gk = CreateGenAndKill(head, splits);
        ComputeNewLiveness(head, tail, gk);
        NewLiveRanges(batch);
        FlagSplitAppears(f, head);
        if (!rest)
            break;
        for (g = batch; g != rest; g = g->next) {
            g->fl5 &= ~2;
            g->color = 0;
        }
        batch = rest;
    }

    for (n = head; n; n = n->next) {
        b = n->block;
        CB(b)->regsIn = n->regsIn;
        CB(b)->regsOut = n->regsOut;
        SbvMinus(splits, CB(b)->present);
        b->n.flags &= ~1;
    }
    SbvFreeAllInl(splits);
    for (g = first; g; g = g->next)
        g->fl5 |= 2;
    RewriteSplitGlobregs(f, head, NewGlobregs[cls]);
    g = first;
    do {
        GLOBREG* nx = g->next;
        ColRemoveGlobregFromHashTable(g, 0);
        g = nx;
    } while (g);
}

#pragma inline_depth(0)   // no inlining into the functions below (chosen per function by ltcg.py score; see color.md)
// 10b11f30
// Per block of the list, walking its tuples backwards: the batch bits defined, used, and needed in a register.
// Split points are first narrowed to the globregs being split; an empty one is deleted, the others get their set
// turned into a GLOBLIST. Returns the OR of the leaf+0x10 words of the batch's defs (nonzero: some def has one).
u32 __fastcall CreateGenAndKill(BLKLIST* head, SBV* splits)
{
    u32 any = 0;
    BLOCK* b;
    TUPLE* t;
    TUPLE* l;
    GLOBREG* g;
    GLOBLIST* list;
    GLOBLIST* n;
    SBV* s;
    unsigned id;
    u32 gen, use, def, use2, def2, m;

    if (!head)
        return 0;
    do {
        b = head->block;
        t = b->end;
        head = head->next;
        use2 = 0;
        def2 = 0;
        gen = 0;
        use = 0;
        def = 0;
        for (; t != b->first; t = t->u.ins.prev) {
            if (t->u.h.iflags & 1) {
                for (l = t->u.instr.dst; l; l = l->u.h.next) {
                    if (l->u.h.kind == TK_REG) {
                        g = (GLOBREG*)l->u.reg.reg;
                        if (g->kind == 2 && (g->fl5 & 2)) {
                            m = (u32)g->color;
                            if (!(def & m) && !(l->u.leaf.lflags & 0xf)) {
                                gen |= m;
                                def |= m;
                            }
                            def2 |= m;
                            use &= ~m;
                            use2 &= ~m;
                            any |= LEAF_GLOBID(l);
                        }
                    }
                }
                for (l = t->u.instr.src; l; l = l->u.h.next) {
                    if (l->u.h.kind == TK_REG) {
                        g = (GLOBREG*)l->u.reg.reg;
                        if (g->kind == 2 && (g->fl5 & 2)) {
                            m = (u32)g->color;
                            if (!(def & m))
                                gen |= m;
                            use |= m;
                            if (l->u.leaf.lflags2 & 0x10) {
                                def2 |= m;
                                use2 &= ~m;
                            }
                        }
                    } else if (l->u.h.kind == TK_SYM && LEAF_GLOBID(l)) {
                        use2 |= (u32)ColGetGlobregInl(LEAF_GLOBID(l))->color;
                    }
                }
            } else if (t->u.h.kind == TK_SPLITPOINT) {
                if (!SPLIT_DONE(t)) {
                    s = t->u.split.i.x20.split;
                    SbvAnd(splits, s);
                    SbvAnd(CB(b)->present, s);
                    if (!s->head) {
                        TUPLE* nx = t->u.h.next;
                        t->u.split.i.x20.split = 0;
                        t->u.ins.prev->u.h.next = t->u.h.next;
                        t->u.h.next->u.ins.prev = t->u.ins.prev;
                        TupFree(t);
                        SbvFreeList(s);
                        *(SBV**)s = rgbvFreeList[s->kind];
                        rgbvFreeList[s->kind] = s;
                        t = nx;
                        continue;
                    }
                    list = 0;
                    SPLIT_DONE(t) = 1;
                    for (id = SbvNext(s); id != -1; id = SbvNextB(0)) {
                        n = (GLOBLIST*)FreeGlobListNodes;
                        if (n)
                            FreeGlobListNodes = n->next;
                        else
                            n = (GLOBLIST*)getmem(7, sizeof(GLOBLIST));
                        n->g = ColGetGlobregInl(id);
                        n->next = list;
                        list = n;
                    }
                    SPLIT_GLOBS(t) = list;
                    t->u.split.i.x20.split = 0;
                    SbvFreeList(s);
                    *(SBV**)s = rgbvFreeList[s->kind];
                    rgbvFreeList[s->kind] = s;
                }
                m = 0;
                for (n = SPLIT_GLOBS(t); n; n = n->next)
                    m |= (u32)n->g->color;
                def |= m;
                use &= ~m;
                use2 |= m;
                SPLIT_MASK(t) = m;
            }
        }
        CB(b)->spGen = gen;
        CB(b)->spDef = def;
        CB(b)->spUse = use;
        CB(b)->spUse2 = use2;
        CB(b)->spDef2 = def2;
        CB(b)->spX = use;
    } while (head);
    return any;
}

// 10b122d0
// Bit-vector dataflow over the block list for the batch: backward liveness (spUse/spDef), then forward
// reachability of defs within it (spGen/spDef), then, when some def has a leaf word, backward liveness of the
// register need (spUse2/spDef2). Results: spIn/spOut, and spUse2 = register-need live-out.
void __fastcall ComputeNewLiveness(BLKLIST* head, BLKLIST* tail, u32 any)
{
    BLKLIST* n;
    BLOCK* b;
    GREDGE* e;
    u32 changed, x, old;

    do {
        changed = 0;
        for (n = tail; n; n = n->prev) {
            b = CB(n->block);
            x = 0;
            for (e = b->n.succs; e; e = e->next_succ)
                x |= CB(e->dst)->spX;
            if (x != b->spY) {
                old = b->spX;
                b->spY = x;
                b->spX = (~b->spDef & x) | b->spUse;
                changed |= b->spX ^ old;
            }
        }
    } while (changed);
    for (n = head; n; n = n->next) {
        b = CB(n->block);
        b->spIn = b->spX;
        b->spX = 0;
        b->spOut = b->spY;
        b->spY = b->spGen & b->spY;
    }
    do {
        changed = 0;
        for (n = head; n; n = n->next) {
            b = CB(n->block);
            x = 0;
            for (e = b->n.preds; e; e = e->next_pred)
                x |= CB(e->src)->spY;
            x &= b->spIn;
            if (x != b->spX) {
                old = b->spY;
                b->spX = x;
                b->spY = ((~b->spDef & x) | b->spGen) & b->spOut;
                changed |= b->spY ^ old;
            }
        }
    } while (changed);
    if (any) {
        for (n = head; n; n = n->next) {
            b = CB(n->block);
            b->spIn = b->spX;
            b->spX = b->spUse2;
            b->spOut = b->spY;
            b->spY = 0;
        }
        do {
            changed = 0;
            for (n = tail; n; n = n->prev) {
                b = CB(n->block);
                x = 0;
                for (e = b->n.succs; e; e = e->next_succ)
                    x |= CB(e->dst)->spX;
                if (x != b->spY) {
                    old = b->spX;
                    b->spY = x;
                    b->spX = (~b->spDef2 & x) | b->spUse2;
                    changed |= b->spX ^ old;
                }
            }
        } while (changed);
        for (n = head; n; n = n->next) {
            b = CB(n->block);
            b->spUse2 = b->spY;
            b->spX = 0;
            b->spY = 0;
        }
    } else {
        for (n = head; n; n = n->next) {
            b = CB(n->block);
            b->spIn = b->spX;
            b->spX = 0;
            b->spOut = b->spY;
            b->spY = 0;
            b->spUse2 = 0;
        }
    }
}

// union-find helpers of NewLiveRanges (inline in the original)
__forceinline static void CompUnion(COMPONENT* keep, COMPONENT* c)
{
    COMPONENT* r = keep;
    while (r->parent)
        r = r->parent;
    while (c->parent)
        c = c->parent;
    if (c != r)
        c->parent = r;
}

__forceinline static COMPONENT* CompNew(COMPONENT** list)
{
    COMPONENT* c = (COMPONENT*)FreeComponents;
    if (!c)
        c = (COMPONENT*)getmem(7, sizeof(COMPONENT));
    else
        FreeComponents = c->next;
    c->parent = 0;
    c->next = *list;
    *list = c;
    return c;
}

// 10b12480
// Splits each globreg of the batch into its connected pieces: blocks where it is live are joined across arcs
// (union-find over COMPONENTs at block entry/exit), each root becomes a new globreg (GrgNewGlobreg; .next points
// back at the old one), and the pieces' ids are put into the blocks' liveIn/liveOut/present sets. The old
// globreg's avail set is reused to hold the new ids.
void __fastcall NewLiveRanges(GLOBREG* g)
{
    COMPONENT* comps;
    COMPONENT* cin;
    COMPONENT* cout;
    COMPONENT* c;
    BLOCK* b;
    GREDGE* e;
    GLOBREG* ng;
    u32 m, in, out;

    for (; g && (m = (u32)g->color) != 0; g = g->next) {
        comps = 0;
        for (b = CB(g->firstBlk);; b = CB(b->n.next)) {
            if (!(b->n.flags & 1))
                continue;
            in = b->spIn & m;
            out = b->spOut & m;
            cin = 0;
            cout = 0;
            if (in) {
                for (e = b->n.preds; e; e = e->next_pred) {
                    c = CB(e->src)->compOut;
                    if (c) {
                        if (cin) {
                            if (cin != c)
                                CompUnion(cin, c);
                        } else {
                            cin = c;
                            b->compIn = c;
                        }
                    }
                }
                if (out && !(b->spDef & m)) {
                    cout = cin;
                    for (e = b->n.succs; e; e = e->next_succ) {
                        c = CB(e->dst)->compIn;
                        if (c) {
                            if (cout) {
                                if (cout != c)
                                    CompUnion(cout, c);
                            } else
                                cout = c;
                        }
                    }
                    if (cout)
                        b->compIn = cout;
                    else
                        b->compIn = cout = CompNew(&comps);
                    goto done;
                }
                if (!cin)
                    b->compIn = CompNew(&comps);
            }
            if (out && (!in || (b->spDef & m))) {
                for (e = b->n.succs; e; e = e->next_succ) {
                    c = CB(e->dst)->compIn;
                    if (c) {
                        if (cout) {
                            if (cout != c)
                                CompUnion(cout, c);
                        } else
                            cout = c;
                    }
                }
                if (!cout)
                    cout = CompNew(&comps);
            }
        done:
            b->compOut = cout;
            if ((BLOCK*)b == g->lastBlk)
                break;
        }

        SbvFreeListInl(g->avail);
        for (c = comps; c; c = c->next) {
            if (!c->parent) {
                ng = GrgNewGlobreg(g->sym);
                ng->defOrd = g->defOrd;
                c->id = ng->id;
                ng->next = g;
                SbvSetBitInl(ng->id, g->avail);
            }
        }
        for (c = comps;; c = c->next) {
            if (c->parent) {
                COMPONENT* r = c->parent;
                while (r->parent)
                    r = r->parent;
                c->id = r->id;
            }
            if (!c->next)
                break;
        }
        c->next = (COMPONENT*)FreeComponents;
        FreeComponents = comps;

        for (b = CB(g->firstBlk);; b = CB(b->n.next)) {
            if (b->compIn) {
                SbvSetBitInl(b->compIn->id, b->liveIn);
                SbvSetBitInl(b->compIn->id, b->present);
                b->compIn = 0;
            }
            if (b->compOut) {
                SbvSetBitInl(b->compOut->id, b->liveOut);
                SbvSetBitInl(b->compOut->id, b->present);
                b->compOut = 0;
            }
            if ((BLOCK*)b == g->lastBlk)
                break;
        }
    }
}

// 10b129a0
// Walks each block of the list backwards with three batch masks: need (register need live, from spUse2), live
// (value live) and dead (not live). Marks leaves as last use (lflags2 0x10) and register-dead (0x40), inserts
// exit stores where a piece leaves a register (CmdInsertExit), spills single defs nobody needs in a register
// (CmdSpillSingleDef) and deletes enterloads of dead pieces.
void __fastcall FlagSplitAppears(FUNC* f, BLKLIST* n)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* prev;
    TUPLE* d;
    TUPLE* s;
    TUPLE* x;
    GLOBREG* g;
    LOOP* l;
    LOOPEXIT* ex;
    u32 need, live, dead, m;

    for (; n; n = n->next) {
        b = CB(n->block);
        need = b->spUse2;
        live = b->spOut;
        dead = ~live;
        for (t = b->end; t != b->first; t = prev) {
            prev = t->u.ins.prev;
            if (!(t->u.h.iflags & 1)) {
                if (t->u.h.kind == TK_SPLITPOINT) {
                    m = SPLIT_MASK(t);
                    dead |= m;
                    live &= ~m;
                    need |= m;
                }
                continue;
            }
            for (d = t->u.instr.dst; d; d = d->u.h.next) {
                if (d->u.h.kind != TK_REG)
                    continue;
                g = (GLOBREG*)d->u.reg.reg;
                if (g->kind != 2 || !(g->fl5 & 2))
                    continue;
                m = (u32)g->color;
                if (LEAF_GLOBID(d) && !(g->fl5 & 0x10) && (need & m)) {
                    d->u.leaf.stack_bias = 0;
                    if (t->u.ins.line) {
                        LineOffset = t->u.ins.line;
                        LineNumber = f->baseLine + t->u.ins.line;
                    }
                    x = CmdInsertExit(d->u.reg.sym, g, t);
                    if (dead & m)
                        x->u.instr.src->u.leaf.lflags2 &= ~0x40;
                    else
                        x->u.instr.src->u.leaf.lflags2 |= 0x40;
                    if (live & m)
                        x->u.instr.src->u.leaf.lflags2 &= ~0x10;
                    else
                        x->u.instr.src->u.leaf.lflags2 |= 0x10;
                }
                need &= ~m;
                l = n->block->loop;
                if (l) {
                    if (!(CB(l->head)->spIn & m))
                        GrgUpdateLoopRefs(l, d->u.reg.sym);
                    else {
                        for (ex = LOOP_EXITS(l); ex; ex = ex->next) {
                            if (!(CB(ex->block)->spOut & m)) {
                                GrgUpdateLoopRefs(l, d->u.reg.sym);
                                break;
                            }
                        }
                    }
                }
                if (d->u.leaf.lflags & 0xf) {
                    if (dead & m)
                        d->u.leaf.lflags2 &= ~0x40;
                    else
                        d->u.leaf.lflags2 |= 0x40;
                    live &= ~m;
                    continue;
                }
                if (live & m)
                    live &= ~m;
                else if (t->u.h.opcode == 0x295) {
                    // enterload of a piece that is dead here: delete it
                    dead |= m;
                    t->u.ins.prev->u.h.next = t->u.h.next;
                    t->u.h.next->u.ins.prev = t->u.ins.prev;
                    TupFree(t);
                    goto next;
                } else if (!LEAF_GLOBID(d) && (d->u.h.type & 0xf000) != 0x5000
                           && !((d->u.reg.sym->ty ^ d->u.h.type) & 0xfff)) {
                    dead |= m;
                    if (d->u.leaf.lflags2 & 0x80)
                        CmdUpdateCost(g, t, (BLOCK*)b);
                    if (t->u.ins.line) {
                        LineOffset = t->u.ins.line;
                        LineNumber = f->baseLine + t->u.ins.line;
                    }
                    d = CmdSpillSingleDef(t, d);
                    continue;
                }
                if (dead & m)
                    d->u.leaf.lflags2 &= ~0x40;
                else {
                    dead |= m;
                    d->u.leaf.lflags2 |= 0x40;
                }
            }
            for (s = t->u.instr.src; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG) {
                    g = (GLOBREG*)s->u.reg.reg;
                    if (g->kind != 2 || !(g->fl5 & 2))
                        continue;
                    m = (u32)g->color;
                    if (dead & m)
                        s->u.leaf.lflags2 &= ~0x40;
                    else
                        s->u.leaf.lflags2 |= 0x40;
                    if (s->u.leaf.lflags2 & 0x10)
                        need &= ~m;
                    if (!(live & m)) {
                        for (x = s->u.h.next; x; x = x->u.h.next)
                            if (x->u.h.kind == TK_REG && x->u.reg.reg == (SYM*)g)
                                break;
                        if (!x) {
                            s->u.leaf.lflags2 |= 0x10;
                            live |= m;
                            continue;
                        }
                    }
                    s->u.leaf.lflags2 &= ~0x10;
                } else if (s->u.h.kind == TK_SYM && LEAF_GLOBID(s)) {
                    m = (u32)ColGetGlobregInl(LEAF_GLOBID(s))->color;
                    if (m) {
                        need |= m;
                        s->u.leaf.stack_bias = 0;
                    }
                }
            }
        next:;
        }
    }
}

#pragma inline_depth()
// 10b12d20
// Rewrites every reference of the split globregs in the listed blocks to the piece live there. `cur` holds the
// pieces live at the current point (starting from the block's liveIn); a use of no live piece reloads a new one
// (CmdInsertEnter) or is spilled; each def starts a piece. Split points are deleted. Frees the block list.
void __fastcall RewriteSplitGlobregs(FUNC* f, BLKLIST* head, SBV* newset)
{
    int hasByte = 0;
    SBV* cur = SbvCreateInl(8);
    SBV* unused = SbvCreateInl(8);
    BLKLIST* n;
    BLKLIST* nx;
    BLOCK* b;
    TUPLE* t;
    TUPLE* l;
    TUPLE* x;
    GLOBLIST* gl;
    GLOBREG* g;
    GLOBREG* ng;
    unsigned id;
    int i;

    for (n = head; n; n = nx) {
        b = n->block;
        nx = n->next;
        GrgAirlockEnterloads(f, b, 1);
        SbvCopy(newset, cur);
        SbvAnd(CB(b)->liveIn, cur);
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1)) {
                if (t->u.h.kind == TK_SPLITPOINT) {
                    for (gl = SPLIT_GLOBS(t); gl; gl = gl->next) {
                        SbvMinus(gl->g->avail, cur);
                        if (b->loop)
                            GrgUpdateLoopRefs(b->loop, gl->g->sym);
                    }
                    gl = SPLIT_GLOBS(t);
                    while (gl->next)
                        gl = gl->next;
                    gl->next = (GLOBLIST*)FreeGlobListNodes;
                    FreeGlobListNodes = SPLIT_GLOBS(t);
                    t = t->u.ins.prev;
                    x = t->u.h.next;
                    x->u.ins.prev->u.h.next = x->u.h.next;
                    x->u.h.next->u.ins.prev = x->u.ins.prev;
                    TupFree(x);
                }
                continue;
            }
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + t->u.ins.line;
            }
            if (hasByte != 1)
                hasByte = (u8)t->u.ins.seqno & 2;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (l->u.h.kind != TK_REG)
                    continue;
                g = (GLOBREG*)l->u.reg.reg;
                if (g->kind != 2 || !(g->fl5 & 2))
                    continue;
                id = SbvFirstBitCommon(cur, g->avail);
                if (id == -1) {
                    if (l->u.leaf.lflags2 & 0x40) {
                        ng = ColGetGlobregInl(SbvFirstBitCommon(CB(b)->liveOut, g->avail));
                        SbvSetBitGInl(ng->id, cur);
                    } else if ((l->u.leaf.lflags2 & 0x10) && (l->u.h.type & 0xf000) != 0x5000
                               && !(l->u.leaf.lflags & 0xf)) {
                        if (l->u.reg.sym->kind == SK_COMPLEX) {
                            l = GrgChangeRegToImmed(t, l, 0);
                            continue;
                        }
                        if (l->u.leaf.lflags2 & 0x80)
                            CmdUpdateCost(g, t, b);
                        l = CmdSpillSingleUse(l, t);
                        continue;
                    } else {
                        ng = GrgNewGlobreg(l->u.reg.sym);
                        ng->defOrd = g->defOrd;
                        ng->next = g;
                        SbvSetBitGInl(ng->id, g->avail);
                        SbvSetBitGInl(ng->id, CB(b)->present);
                        if (!(l->u.leaf.lflags2 & 0x10))
                            SbvSetBitGInl(ng->id, cur);
                    }
                    l->u.reg.reg = (SYM*)ng;
                    x = CmdInsertEnter(l->u.reg.sym, ng, t);
                    if ((x->u.h.type & 0xfff) == 1)
                        ng->fl5 |= 0x80;
                } else {
                    // a piece is live here: use it
                    l->u.reg.reg = (SYM*)ColGetGlobregInl(id);
                    if (l->u.leaf.lflags2 & 0x10)
                        SbvClrBitInl(cur, id);
                }
                if ((l->u.h.type & 0xfff) == 1)
                    ((GLOBREG*)l->u.reg.reg)->fl5 |= 0x80;
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind != TK_REG)
                    continue;
                g = (GLOBREG*)l->u.reg.reg;
                if (g->kind != 2 || !(g->fl5 & 2))
                    continue;
                SbvMinus(g->avail, cur);
                i = l->u.leaf.lflags & 0xf;
                if (i) {
                    // tied to source operand i: take that source's piece
                    x = t->u.instr.src;
                    while (--i)
                        x = x->u.h.next;
                    ng = (GLOBREG*)x->u.reg.reg;
                } else if (l->u.leaf.lflags2 & 0x40) {
                    ng = ColGetGlobregInl(SbvFirstBitCommon(CB(b)->liveOut, g->avail));
                } else {
                    ng = GrgNewGlobreg(l->u.reg.sym);
                    ng->next = g;
                    ng->defOrd = g->defOrd;
                    SbvSetBitInl(ng->id, g->avail);
                    SbvSetBitInl(ng->id, CB(b)->present);
                }
                l->u.reg.reg = (SYM*)ng;
                SbvSetBitInl(ng->id, cur);
                if ((l->u.h.type & 0xfff) == 1)
                    ((GLOBREG*)l->u.reg.reg)->fl5 |= 0x80;
            }
        }
    }
    SbvFreeList(unused);
    *(SBV**)unused = rgbvFreeList[unused->kind];
    rgbvFreeList[unused->kind] = unused;
    SbvFreeList(cur);
    *(SBV**)cur = rgbvFreeList[cur->kind];
    rgbvFreeList[cur->kind] = cur;
    if (hasByte && !(Module->flags44c & MODFLAG_MAPX87) && !InFpColor)
        CmdClearByteConstraints(head);
    for (n = head; n; n = nx) {
        nx = n->next;
        n->next = (BLKLIST*)FreeBlockListNodes;
        FreeBlockListNodes = n;
    }
}

#pragma inline_depth(0)   // no inlining into the functions below (chosen per function by ltcg.py score; see color.md)
// 10b133e0
// Queues the globregs created by a split round (marked new, 0x20) into SortedGlobregs; returns the new head.
GLOBREG* __fastcall InsertNewGlobregs(SBV* set, int cls)
{
    GLOBREG* list = SortedGlobregs;
    GLOBREG* g;
    unsigned id;
    if (set->head) {
        for (id = SbvNext(set); id != -1; id = SbvNext(0)) {
            g = ColGetGlobregInl(id);
            g->fl5 |= 0x20;
            CmdSetConstraints(g);
            list = InsertInList(g, list);
        }
    }
    return list;
}

/* ======== part C ======== */
// c2.dll color.obj, part C: InsertSplitPoints .. BlockSplitsOne (10b13460..10b17220)

// BLOCK +0x38/+0x3c (spX/spY, part B's dataflow scratch) are reused by InsertAdditionalSplits as the block's
// region number and the link of its list of blocks touched.
#define REGION(b) (*(int*)&CB(b)->spX)
#define LINK(b)   (*(BLOCK**)&CB(b)->spY)
#define SEEN(b)   (*(int*)&CB(b)->spY)      // InsertAdditionalSplitsOne / BlockSplitsOne: visited (-1) or seed region

// x86 register-to-register moves (mov and its sized / extending forms) that can be coalesced
#define IS_MOVE(op) ((op) == 1 || (op) == 0x11f || (op) == 0x1fd || (op) == 0x17f || (op) == 0x181 || \
                     (op) == 0x125 || (op) == 0x189)
#define SBVINIT(v) ((v) = SbvCreateInl(8))

#pragma inline_depth()
// 10b13460  Before g is coloured: walk each block of g's range bottom-up keeping the live globregs (live) and
// physical registers (phys) of class cls, count the register pressure at each instruction, spill pseudos where
// it exceeds maxRegs, and where it reaches maxRegs put a split point for the live globregs not used there.
// Collects g's coalescable copies (neighbors gets g's interferences) and returns the set of globregs split.
SBV* __fastcall InsertSplitPoints(FUNC* f, GLOBREG* g, int cls, SBV* all, SBV* neighbors, SBV* split, int maxRegs)
{
    u32 id = g->id;
    SBV* result;
    SBV* live;                  // globregs live below the current instruction
    SBV* phys;                  // physical registers live below it
    SBV* sp;
    DEFLIST* foldable = 0;      // copies from g that may fold into their use (ProcessFoldableDefs)
    DEFLIST* splits = 0;        // instructions that got a split point
    DEFLIST* dl;
    u8 segs = 0;
    int tmpBytes = 0, tmps = 0, enterSize = 0, maxSize = 0;
    int nByteRegs;
    int press, bytePress, gLive;
    int nDefs, nUses, byteDefs, byteUses, liveBytes, notLast, pressure, bytePressure;
    BLOCK* b;
    TUPLE* t;
    TUPLE* prev;
    TUPLE* d;
    TUPLE* s;
    SYM* r;
    GLOBREG* gg;
    unsigned n;

    SBVINIT(result);
    SBVINIT(live);
    SBVINIT(phys);
    nByteRegs = regAvail[2] + regAvail[3] + regAvail[4] + regAvail[1];
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        if (!SbvTestBitInl(CB(b)->present, id))
            goto next_block;
        SbvCopy(CB(b)->liveOut, live);
        SbvCopy(CB(b)->regsOut, phys);
        SbvAnd(all, live);
        SbvAnd(AvailPhysRegs[cls], phys);
        press = SbvCount(phys);
        bytePress = press;
        if (SbvTestBit(phys, 7))            // esi, edi, ebp have no byte form
            bytePress = press - 1;
        if (SbvTestBit(phys, 8))
            bytePress--;
        if (SbvTestBit(phys, 6))
            bytePress--;
        if (SbvTestBit(live, id)) {
            press++;
            gLive = 1;
        } else
            gLive = 0;
        t = b->end;
        if (t == b->first)
            goto block_done;
        do {
            prev = t->u.ins.prev;
            if (!(t->u.h.iflags & 1))
                goto next_instr;
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            nDefs = 0;
            nUses = 0;
            byteDefs = 0;
            byteUses = 0;
            liveBytes = tmpBytes;
            // defs end live ranges (walking up)
            for (d = t->u.instr.dst; d; d = d->u.h.next) {
                if (d->u.h.kind == TK_REG) {
                    TY ty = d->u.h.type;
                    if (RegClass[TY_CLASS(ty)] != cls)
                        continue;
                    r = d->u.reg.reg;
                    switch (r->kind) {
                    case SK_REG: {
                        n = r->base->key;
                        if (SbvTestBitInl(AvailPhysRegs[cls], n) && (t->u.h.kind != TK_CALL || r->offset == 0)) {
                            if (d->u.reg.sym->kind == SK_REG) {
                                nDefs++;
                                if (SbvTestBit((SBV*)ByteAbleRegs, n))
                                    byteDefs++;
                            } else if ((d->u.leaf.lflags2 & 0x10) &&
                                       !(IS_MOVE(t->u.h.opcode) && (s = t->u.instr.src)->u.h.kind == TK_REG &&
                                         s->u.reg.reg->kind == SK_GR && ((GLOBREG*)s->u.reg.reg)->color == r->base)) {
                                press--;
                                nDefs++;
                                SbvClrBit(phys, n);
                                if (SbvTestBit((SBV*)ByteAbleRegs, d->u.reg.reg->base->key)) {
                                    bytePress--;
                                    byteDefs++;
                                }
                            }
                        }
                        break;
                    }
                    case SK_GR: {
                        gg = (GLOBREG*)r;
                        if (gg->color) {
                            // coloured globreg: its register is live above here
                            for (s = t->u.instr.src; s; s = s->u.h.next)
                                if (s->u.h.kind == TK_REG && s->u.reg.reg == (SYM*)gg)
                                    goto next_dst;
                            SbvClrBit(live, gg->id);
                            if (!IS_MOVE(t->u.h.opcode) || (s = t->u.instr.src)->u.h.kind != TK_REG ||
                                s->u.reg.reg->kind != SK_GR || ((GLOBREG*)s->u.reg.reg)->color != gg->color) {
                                n = gg->color->key;
                                if (SbvTestBit((SBV*)ByteAbleRegs, n)) {
                                    if (SbvTestBit(phys, n))
                                        bytePress--;
                                    byteDefs++;
                                }
                                if (SbvTestBit(phys, n)) {
                                    press--;
                                    SbvClrBit(phys, n);
                                }
                                nDefs++;
                            }
                        } else {
                            if (gg == g) {
                                for (s = t->u.instr.src; s; s = s->u.h.next)
                                    if (s->u.h.kind == TK_REG && s->u.reg.reg == (SYM*)gg) {
                                        SbvOr(live, neighbors);
                                        goto next_dst;
                                    }
                                if (!SbvTestBit(live, gg->id)) {
                                    // a dead def of g: keep it alive to the next instruction with a side-effect use
                                    TUPLE* u = TupAlloc(TK_EHINSTR);
                                    u->u.h.iflags |= 1;
                                    u->u.h.type = ty;
                                    u->u.ins.line = (u16)LineOffset;
                                    u->u.h.opcode = OPSIDEEFFECT;
                                    TupAppendSrc(u, d);
                                    u->u.instr.src->u.leaf.lflags &= 0xf0;
                                    u->u.instr.src->u.leaf.lflags2 |= 0x10;
                                    u->u.h.iflags |= 0x10;
                                    u->u.h.next = t->u.h.next;
                                    t->u.h.next = u;
                                    u->u.ins.prev = t;
                                    u->u.h.next->u.ins.prev = u;
                                    d->u.leaf.stack_bias = 0;
                                    SbvOr(live, neighbors);
                                } else {
                                    int other = 0;
                                    int op = t->u.h.opcode;
                                    SbvClrBit(live, gg->id);
                                    press--;
                                    nDefs++;
                                    gLive = 0;
                                    if (op == 0x295)                // OPENTERLOAD
                                        enterSize = t->u.h.type & 0xfff;
                                    if (IS_MOVE(op) && (s = t->u.instr.src)->u.h.kind == TK_REG &&
                                        s->u.reg.reg->kind == SK_GR &&
                                        ((t->u.h.type & 0xfff) != 1 ||
                                         (!(s->u.reg.sym->offset & 1) && !(d->u.reg.sym->offset & 1)))) {
                                        GLOBREG* src = (GLOBREG*)s->u.reg.reg;
                                        if (src->color == 0) {
                                            // copy between two globregs: a preference partner
                                            other = src->id;
                                            if (SbvTestBit(neighbors, other))
                                                other = 0;
                                            if ((s->u.leaf.lflags2 & 0x10) || other)
                                                SbvSetBit(src->id, UpdatePrefsBv);
                                        } else {
                                            dl = ColGetNewDefList();
                                            dl->next = PhysSumbDefs;
                                            dl->tup = t;
                                            PhysSumbDefs = dl;
                                        }
                                    }
                                    SbvOr(live, neighbors);
                                    if (other)
                                        SbvClrBit(neighbors, other);
                                }
                            } else {
                                n = gg->id;
                                SbvClrBit(live, n);
                                if (t->u.h.opcode != 0x295) {
                                    nDefs++;
                                    if (gg->fl5 & 0x80) {
                                        byteDefs++;
                                        liveBytes = 1;
                                    }
                                }
                                if (gLive &&
                                    (!IS_MOVE(t->u.h.opcode) || (s = t->u.instr.src)->u.h.kind != TK_REG ||
                                     s->u.reg.reg != (SYM*)g || RegFindInDstList((SYM*)g, t) ||
                                     ((t->u.h.type & 0xfff) == 1 &&
                                      ((s->u.reg.sym->offset & 1) || (d->u.reg.sym->offset & 1)))))
                                    SbvSetBitGInl(n, neighbors);
                            }
                        }
                        break;
                    }
                    case SK_TMP:
                        if (d->u.leaf.lflags2 & 0x10) {
                            tmps--;
                            nDefs++;
                            if (gg = (GLOBREG*)r, ((SYM*)gg)->fl5 & 0x80) {
                                tmpBytes--;
                                byteDefs++;
                            }
                        }
                        break;
                    default:
                        ICE(0x12a7);
                    }
                } else if (d->u.h.kind == TK_REGSET) {
                    for (n = SbvNext((SBV*)d->u.set.value); n != -1; n = SbvNextInl(0)) {
                        if (SbvTestBitInl(AvailPhysRegs[cls], n)) {
                            nDefs++;
                            if (SbvTestBitInl((SBV*)ByteAbleRegs, n))
                                byteDefs++;
                        }
                    }
                }
            next_dst:;
            }
            pressure = press + tmps;
            bytePressure = bytePress + tmpBytes;
            notLast = 0;
            nUses = 0;
            byteUses = 0;
            // uses start live ranges
            for (s = t->u.instr.src; s; s = s->u.h.next) {
                if (s->u.h.kind != TK_REG || RegClass[TY_CLASS(s->u.h.type)] != cls)
                    continue;
                r = s->u.reg.reg;
                switch (r->kind) {
                case SK_REG: {
                    n = r->base->key;
                    if (SbvTestBitInl(AvailPhysRegs[cls], n) && s->u.reg.sym->kind != SK_REG &&
                        (s->u.leaf.lflags2 & 0x10) && !SbvTestBitInl(phys, n)) {
                        press++;
                        SbvSetBitGInl(n, phys);
                        if (SbvTestBit((SBV*)ByteAbleRegs, s->u.reg.reg->base->key)) {
                            bytePress++;
                            nUses++;
                            byteUses++;
                        } else
                            nUses++;
                    }
                    break;
                }
                case SK_GR: {
                    gg = (GLOBREG*)r;
                    if (gg->color) {
                        n = gg->id;
                        if (SbvTestBitInl(live, n))
                            goto next_src;
                        SbvSetBitInl(n, live);
                        n = gg->color->key;
                        if (SbvTestBitInl(phys, n))
                            goto next_src;
                        press++;
                        nUses++;
                        SbvSetBitGInl(n, phys);
                        if (SbvTestBitInl((SBV*)ByteAbleRegs, gg->color->key)) {
                            bytePress++;
                            byteUses++;
                        }
                    } else {
                        if (gg == g) {
                            n = gg->id;
                            if (!SbvTestBitInl(live, n)) {
                                SbvSetBitGInl(n, live);
                                press++;
                                nUses++;
                                gLive = 1;
                                if (IS_MOVE(t->u.h.opcode) && t->u.instr.dst->u.h.kind == TK_REG &&
                                    t->u.instr.dst->u.reg.reg->kind == SK_GR)
                                    SbvSetBitGInl(t->u.instr.dst->u.reg.reg->key, UpdatePrefsBv);
                            }
                            segs = s->u.leaf.lflags2 & 7;
                            d = t->u.instr.dst;
                            if (d && d->u.h.kind == TK_REG && (gg = (GLOBREG*)d->u.reg.reg)->kind == SK_GR &&
                                !(gg->fl5 & 4) && gg->color == 0 && gg->lastDef == t && !UsedAgain(t)) {
                                dl = ColGetNewDefList();
                                dl->next = foldable;
                                dl->tup = t;
                                foldable = dl;
                            }
                            if (IS_MOVE(t->u.h.opcode) && !(s->u.leaf.lflags2 & 0x10) && s == t->u.instr.src &&
                                (d = t->u.instr.dst)->u.h.kind == TK_REG &&
                                ((d->u.reg.reg->kind == SK_REG && d->u.reg.sym->kind == SK_TMP) ||
                                 (d->u.reg.reg->kind == SK_GR && ((GLOBREG*)d->u.reg.reg)->color))) {
                                dl = (DEFLIST*)FreeDefListNodes;
                                if (dl)
                                    FreeDefListNodes = dl->next;
                                else
                                    dl = (DEFLIST*)getmem(7, 8);
                                dl->next = PhysSumbDefs;
                                dl->tup = t;
                                PhysSumbDefs = dl;
                            }
                            if (maxSize < (int)(s->u.h.type & 0xfff))
                                maxSize = s->u.h.type & 0xfff;
                            r = s->u.reg.sym;
                            if (RS(r)->canon && RS(r)->canon->offset < r->offset && maxSize == 1)
                                maxSize = 2;
                        } else {
                            TUPLE* o;
                            for (o = s->u.h.next; o; o = o->u.h.next)
                                if (o->u.h.kind == TK_REG && o->u.reg.reg == (SYM*)gg)
                                    goto next_src;
                            n = gg->id;
                            if (t->u.h.opcode != 0x296 && s->u.reg.sym->kind != SK_COMPLEX) {
                                nUses++;
                                if (gg->fl5 & 0x80) {
                                    byteUses++;
                                    liveBytes = 1;
                                }
                            }
                            if (!(s->u.leaf.lflags2 & 0x10))
                                notLast++;
                            else
                                SbvSetBitGInl(n, live);
                        }
                    }
                    break;
                }
                case SK_TMP:
                    if (!(s->u.leaf.lflags2 & 0x10))
                        goto next_src;
                    tmps++;
                    nUses++;
                    if (r->fl5 & 0x80) {
                        tmpBytes++;
                        byteUses++;
                    }
                    break;
                default:
                    ICE(0x139a);
                }
            next_src:;
            }
            pressure += nUses < nDefs ? nDefs : nUses;
            if (byteUses < byteDefs)
                byteUses = byteDefs;
            bytePressure += byteUses;
            if (pressure > maxRegs) {
                // too many: spill pseudos until it fits
                int k = pressure - maxRegs;
                tmps -= k;
                pressure -= k;
                do {
                    SYM* sp2 = SpillPseudo(f, cls, t, 0);
                    prev = t->u.ins.prev;
                    if (sp2->fl5 & 0x80) {
                        tmpBytes--;
                        bytePressure--;
                    }
                } while (--k);
            }
            if (pressure >= maxRegs && !(t->u.ins.seqno & 1)) {
                // full: split the live globregs this instruction does not use
                SBVINIT(sp);
                for (s = t->u.instr.src; s; s = s->u.h.next) {
                    if (s->u.h.kind == TK_REG && s->u.reg.sym->kind == SK_COMPLEX &&
                        RegClass[TY_CLASS(s->u.h.type)] == cls &&
                        (gg = (GLOBREG*)s->u.reg.reg) != g && gg->color == 0) {
                        TUPLE* c;
                        if (!(s->u.leaf.lflags2 & 0x10))
                            notLast--;
                        SbvSetBitInl(gg->id, sp);
                        c = s->u.reg.sym->u28.leaf;
                        if (c->u.h.kind == TK_ICONST) {
                            // a constant pseudo: use the constant itself, truncated to the operand size
                            TY ty = s->u.h.type;
                            int sh = (8 - (ty & 0xfff)) * 8;
                            TUPLE* k = TupAlloc(TK_ICONST);
                            k->u.h.type = ty;
                            k->u.h.kind = TK_ICONST;
                            k->u.h.opcode = OPICONST;
                            if ((ty & 0xf000) == 0x2000)
                                k->u.icon.value = ((unsigned __int64)-1 >> sh) & c->u.icon.value;
                            else
                                k->u.icon.value = (c->u.icon.value << sh) >> sh;
                            c = k;
                        } else
                            c = TupCopy(c);
                        s = TupReplaceSrc(t, s, c);
                    }
                }
                if (notLast > 0 && notLast > nUses - nDefs) {
                    int k = notLast - (nUses - nDefs);
                    do {
                        GLOBREG* best = 0;
                        for (s = t->u.instr.src; s; s = s->u.h.next)
                            if (s->u.h.kind == TK_REG && (gg = (GLOBREG*)s->u.reg.reg)->kind == SK_GR && gg != g &&
                                RegClass[TY_CLASS(s->u.h.type)] == cls && gg->color == 0 &&
                                !(s->u.leaf.lflags2 & 0x10) && (!best || gg->prio < best->prio))
                                best = gg;
                        SbvSetBitInl(best->id, sp);
                    } while (--k);
                }
                gg = (GLOBREG*)ColMakeSplitPoint(t, (int)live, (int)split, sp);
                SbvFreeInl(sp);
                if (gg) {
                    SbvOr(((TUPLE*)gg)->u.ins.x20.split, result);
                    b->n.flags |= 0x40000;
                    dl = (DEFLIST*)FreeDefListNodes;
                    if (dl)
                        FreeDefListNodes = dl->next;
                    else
                        dl = (DEFLIST*)getmem(7, 8);
                    dl->tup = t;
                    dl->next = splits;
                    splits = dl;
                }
                t->u.ins.seqno |= 1;
            }
            liveBytes += tmpBytes;
            if (gLive && liveBytes) {
                if (!(t->u.ins.seqno & 2)) {
                    if (bytePressure == nByteRegs - 1) {
                        if (SbvAnyCommon(g->avail, (SBV*)UnByteAbleRegs))
                            goto restrict;
                        if ((sp = CmdProcessBytePressure(t, live, g))) {
                            SbvOr(sp->head ? sp : sp, result);
                            b->n.flags |= 0x40000;
                            dl = (DEFLIST*)FreeDefListNodes;
                            if (dl)
                                FreeDefListNodes = dl->next;
                            else
                                dl = (DEFLIST*)getmem(7, 8);
                            dl->tup = t;
                            dl->next = splits;
                            splits = dl;
                        }
                        t->u.ins.seqno |= 2;
                        SbvOr((SBV*)ByteAbleRegs, CB(b)->regsTaken);
                    } else if (bytePressure > nByteRegs - 1) {
                        if ((sp = CmdProcessBytePressure(t, live, g))) {
                            SbvOr(sp, result);
                            b->n.flags |= 0x40000;
                            dl = (DEFLIST*)FreeDefListNodes;
                            if (dl)
                                FreeDefListNodes = dl->next;
                            else
                                dl = (DEFLIST*)getmem(7, 8);
                            dl->tup = t;
                            dl->next = splits;
                            splits = dl;
                        }
                        t->u.ins.seqno |= 2;
                        SbvOr((SBV*)ByteAbleRegs, CB(b)->regsTaken);
                    }
                } else if (SbvAnyCommon(g->avail, (SBV*)UnByteAbleRegs)) {
                restrict:
                    SbvAnd((SBV*)UnByteAbleRegs, g->avail);
                }
            }
        next_instr:
            t = prev;
        } while (t != b->first);
    block_done:
        if (b == g->lastBlk)
            break;
    next_block:;
    }
    SbvFreeInl(live);
    SbvFreeInl(phys);
    if (foldable) {
        SplitList = splits;
        sp = ProcessFoldableDefs(foldable, g);
        if (sp) {
            SbvMinus(sp, neighbors);
            SbvMinus(sp, result);
            SbvFreeHInl(sp);
        }
        for (dl = foldable; dl->next; dl = dl->next)
            ;
        dl->next = FreeDefListNodes;
        FreeDefListNodes = foldable;
        SplitList = 0;
    }
    SbvMinus(split, neighbors);
    if (enterSize > maxSize && maxSize != 2)
        CmdShrinkEnterloads(g, maxSize);
    if (segs)
        CmdFixSegRefs(g, segs);
    if (result->head == 0) {
        SbvFreeHInl(result);
        return 0;
    }
    if (splits && cls == 0) {
        CmdReduceSplits(splits, result, g);
        for (dl = splits; dl->next; dl = dl->next)
            ;
        dl->next = FreeDefListNodes;
        FreeDefListNodes = splits;
    }
    return result;
}

#pragma inline_depth(0)   // no inlining into the functions below (chosen per function by ltcg.py score; see color.md)
// 10b14b70  Give g the cheapest still-available register of class cls (regalloc.md 4), then record it in the
// blocks of g's range, flag last uses that are not, and credit g's register to its uncoloured copy partners.
// neighbors: the uncoloured globregs interfering with g (eax in the original).
__forceinline static unsigned SbvNextP(SBV* v)
{
    unsigned w, add;
    unsigned long i;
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
    if ((unsigned)SbvNext_bitsLast != 0) {
        w = (unsigned)SbvNext_bitsLast;
        add = 0;
    } else {
        w = (unsigned)(SbvNext_bitsLast >> 32);
        add = 32;
    }
    if (!_BitScanForward(&i, w))
        return -1;
    r = SbvNext_sbvLast->base + (i + add);
    SbvNext_bitsLast &= BIT_clear_masks[r & 63];
    return r;
}

void __fastcall ChoosePhysReg(SBV* neighbors, GLOBREG* g, int cls)
{
    unsigned id, r, i, best;
    int bestw;
    int w;
    GLOBREG* n;
    PREF* p;
    BLOCK* b;
    DEFLIST* d;
    const int* order;

    memset(ChoosePhysReg_weights, 0, sizeof ChoosePhysReg_weights);
    // a neighbour's preferred registers and, when it has one register left, that register cost more
    if (neighbors->head) {
        for (id = SbvNext(neighbors); id != -1; id = SbvNextP(0)) {
            n = ColGetGlobregInl(id);
            if (n->benefit > 0) {
                int cnt;
                SBVNODE* node;
                for (p = n->prefs; p; p = p->next)
                    if (SbvTestBitInl(n->avail, p->reg->key))
                        ChoosePhysReg_weights[p->reg->key] += p->count;
                cnt = 0;
                for (node = n->avail->head; node; node = node->next)
                    cnt += BvBitCount(*(unsigned __int64*)&node->bits);
                if (cnt == 1) {
                    for (r = 0; !SbvTestBitInl(n->avail, r); r++)
                        ;
                    ChoosePhysReg_weights[r] += n->benefit * 100;
                }
            }
        }
    }
    // g's own copy preferences make a register cheaper
    for (p = g->prefs; p; p = p->next)
        ChoosePhysReg_weights[p->reg->key] -= p->count;
    // lowest weight in the class order; ties keep the earlier register
    order = RegOrders[cls];
    best = 0;
    for (i = 0; (r = order[i]) != 0; i++) {
        if (SbvTestBitInl(g->avail, r)) {
            if (best == 0 || ChoosePhysReg_weights[r] < bestw) {
                best = r;
                bestw = ChoosePhysReg_weights[best];
            }
        }
    }
    g->color = &RegSym[best];
    if (g->avail)
        SbvFreeInl(g->avail);
    id = g->id;
    g->avail = 0;
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        if (SbvTestBitInl(CB(b)->present, id)) {
            SbvSetBitInl(best, CB(b)->regsTaken);
            if (SbvTestBitInl(CB(b)->liveIn, id))
                SbvSetBitInl(best, CB(b)->regsIn);
            if (SbvTestBitInl(CB(b)->liveOut, id))
                SbvSetBitInl(best, CB(b)->regsOut);
            if (b == g->lastBlk)
                break;
        }
    }
    // copies subsumed into a physical register: their last-use flags may be wrong now
    if (PhysSumbDefs) {
        DEFLIST* last;
        for (d = PhysSumbDefs; d; d = d->next) {
            TUPLE* t = d->tup;
            GLOBREG* dreg = (GLOBREG*)t->u.instr.dst->u.reg.reg;
            if (dreg->kind == SK_REG) {
                if (((SYM*)dreg)->base->key == best)
                    FlagAsNotReallyLastUseEasy(t, g);
            } else {
                GLOBREG* sreg = (GLOBREG*)t->u.instr.src->u.reg.reg;
                if (sreg == g) {
                    if (dreg->color->key == best)
                        FlagAsNotReallyLastUseHard(t, g);
                } else if (sreg->color->key == best)
                    FlagAsNotReallyLastUseHard(t, sreg);
            }
        }
        for (last = PhysSumbDefs; last->next; last = last->next)
            ;
        last->next = FreeDefListNodes;
        FreeDefListNodes = PhysSumbDefs;
        PhysSumbDefs = 0;
    }
    // uncoloured copy partners now prefer g's register
    for (id = SbvNext(UpdatePrefsBv); id != -1; id = SbvNextP(0)) {
        n = ColGetGlobregInl(id);
        if (n->color == 0) {
            SYM* reg = g->color;
            for (p = n->prefs; p; p = p->next)
                if (p->reg == reg) {
                    p->count++;
                    goto next;
                }
            p = (PREF*)getmem(7, sizeof(PREF));
            p->reg = reg;
            p->count = 1;
            p->next = n->prefs;
            n->prefs = p;
        }
    next:;
    }
    SbvFreeListInl(UpdatePrefsBv);
}

// 10b15280  A use of g's register after the copy t (into a physical register) is not a last use: flag the
// first last-use of that register (or of g) in t's block. t in eax, g in edi.
void __fastcall FlagAsNotReallyLastUseEasy(TUPLE* t, GLOBREG* g)
{
    SYM* reg = t->u.instr.dst->u.reg.reg->base;
    TUPLE* p;
    TUPLE* s;
    for (p = t->u.h.next; p->u.h.kind != TK_BLOCK; p = p->u.h.next) {
        if (p->u.h.iflags & 1) {
            for (s = p->u.instr.src; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG && (s->u.leaf.lflags2 & 0x10)) {
                    SYM* r = s->u.reg.reg;
                    if (r->base == reg || r == (SYM*)g) {
                        s->u.leaf.lflags |= 0x80;
                        return;
                    }
                }
            }
        }
    }
}

// 10b152d0  Same for the copy t between g and another globreg: walking each block of g's range backwards,
// a last use of either one while the other is still live is flagged. t in eax, g on the stack.
void __fastcall FlagAsNotReallyLastUseHard(TUPLE* t, GLOBREG* g)
{
    GLOBREG* other = (GLOBREG*)t->u.instr.dst->u.reg.reg;
    BLOCK* b;
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        if (SbvTestBitInl(CB(b)->present, g->id)) {
            int liveG = SbvTestBitCInl(CB(b)->liveOut, g->id);
            int liveO = SbvTestBitCInl(CB(b)->liveOut, other->id);
            TUPLE* p;
            for (p = b->end; p != b->first; p = p->u.ins.prev) {
                TUPLE* s;
                if (!(p->u.h.iflags & 1))
                    continue;
                for (s = p->u.instr.dst; s; s = s->u.h.next) {
                    if (s->u.h.kind == TK_REG) {
                        if (s->u.reg.reg == (SYM*)g)
                            liveG = 0;
                        else if (s->u.reg.reg == (SYM*)other)
                            liveO = 0;
                    }
                }
                for (s = p->u.instr.src; s; s = s->u.h.next) {
                    if (s->u.h.kind == TK_REG && (s->u.leaf.lflags2 & 0x10)) {
                        if (s->u.reg.reg == (SYM*)g) {
                            liveG = 1;
                            if (liveO)
                                s->u.leaf.lflags |= 0x80;
                        } else if (s->u.reg.reg == (SYM*)other) {
                            liveO = 1;
                            if (liveG)
                                s->u.leaf.lflags |= 0x80;
                        }
                    }
                }
            }
            if (b == g->lastBlk)
                return;
        }
    }
}

// 10b15470  After g took a register: drop it from every uncoloured neighbour's available set. A neighbour left
// with no register is folded away if it can be, else split further (InsertAdditionalSplits), with the byte-
// register ones split against the byte registers first. Returns the (possibly new or freed) set of split pieces.
// cls in eax; f, g, neighbors, splits on the stack.
SBV* __fastcall UpdateAffectedGlobregs(int cls, FUNC* f, GLOBREG* g, SBV* neighbors, SBV* splits)
{
    SBV* uncol = 0;         // neighbours left without a register
    SBV* bytes = 0;         // ... of them, those that need a byte register
    SBV* folded;
    SBV* avail = SbvCreateFrom(AvailPhysRegs[cls]);
    SBV* byteable = SbvCreateFrom((SBV*)ByteAbleRegs);
    unsigned id, r;
    GLOBREG* n;

    if (!regAvail[6])                       // ebp
        SbvClrBit(avail, 6);
    if (!regAvail[4]) {                     // ebx
        SbvClrBit(avail, 4);
        SbvClrBit(byteable, 4);
    }
    if (neighbors->head) {
        r = g->color->key;
        for (id = SbvNext(neighbors); id != -1; id = SbvNext(0)) {
            n = ColGetGlobregInl(id);
            SbvClrBitInl(n->avail, r);
            if (n->avail->head == 0) {
                if (!(n->fl5 & 4) && FoldAwaySplitGlobreg(n)) {
                    if (splits)
                        SbvClrBit(splits, id);
                } else {
                    if (!uncol)
                        uncol = SbvCreateInl(8);
                    SbvSetBitInl(id, uncol);
                    if (n->fl5 & 0x80) {
                        if (n->sym->kind == SK_COMPLEX)
                            CmdSpillImmedBytes(n);
                        else {
                            if (!bytes)
                                bytes = SbvCreate(8);
                            SbvSetBit(id, bytes);
                        }
                    }
                }
            }
        }
    }
    SbvFree(neighbors);
    // split pieces that can now be folded away are dropped; the rest are recalculated where possible
    if (splits) {
        folded = 0;
        for (id = SbvNext(splits); id != -1; id = SbvNext(0)) {
            n = ColGetGlobregInl(id);
            n->fl5 |= 2;
            if (!(n->fl5 & 4) && FoldAwaySplitGlobreg(n)) {
                if (!folded)
                    folded = SbvCreateInl(8);
                SbvSetBit(id, folded);
            } else if (!(n->fl5 & 8) && CanRecalc(n->lastDef) && n->avail->head)
                TryToRecalc(n);
        }
        if (folded) {
            SbvMinus(folded, splits);
            if (uncol)
                SbvMinus(folded, uncol);
            if (bytes)
                SbvMinus(folded, bytes);
            SbvFree(folded);
        }
    }
    if (uncol) {
        if (bytes) {
            InsertAdditionalSplits(f, bytes, byteable);
            for (id = SbvNext(bytes); id != -1; id = SbvNext(0)) {
                n = ColGetGlobregInl(id);
                n->fl5 |= 2;
                if (!(n->fl5 & 8) && CanRecalc(n->lastDef))
                    TryToRecalc(n);
                if (!splits)
                    splits = SbvCreateInl(8);
                SbvSetBitInl(id, splits);
            }
            SbvMinus(bytes, uncol);
            SbvFreeInl(bytes);
            if (uncol->head == 0) {
                SbvFree(uncol);
                goto done;
            }
        }
        InsertAdditionalSplits(f, uncol, avail);
        for (id = SbvNext(uncol); id != -1; id = SbvNext(0)) {
            n = ColGetGlobregInl(id);
            n->fl5 |= 2;
            if (!(n->fl5 & 8) && CanRecalc(n->lastDef))
                TryToRecalc(n);
            if (!splits)
                splits = SbvCreateInl(8);
            SbvSetBitInl(id, splits);
        }
        SbvFreeInl(uncol);
    }
done:
    if (avail)
        SbvFreeInl(avail);
    if (byteable)
        SbvFreeInl(byteable);
    if (splits && splits->head == 0) {
        *(SBV**)splits = rgbvFreeList[splits->kind];
        rgbvFreeList[splits->kind] = splits;
        splits = 0;
    }
    return splits;
}

// 10b15d50  Split each globreg of set (all left without a register) where the registers regs run out. With
// three or more of them in a function of 100+ blocks, blocks are grouped into regions that can share a free
// register and split points go only on region boundaries; otherwise each globreg is split on its own.
void __fastcall InsertAdditionalSplits(FUNC* f, SBV* set, SBV* regs)
{
    SBVNODE* node;
    unsigned cnt = 0;
    unsigned id;

    for (node = set->head; node; node = node->next)
        cnt += BvBitCount(node->bits);
    if (cnt >= 3 && NumBlocks >= 100) {
        SBV* free1 = SbvCreateInl(8);       // regs not taken in the block
        SBV* free2 = SbvCreateInl(8);       // ... nor in a neighbouring region
        BLOCK* list = 0;
        BLOCK* last = 0;
        SBVLIST* regions = 0;               // newest first; region k is nregions - k + 1 deep
        int nregions = 0;
        BLOCK* b;
        GREDGE* e;
        TUPLE* t;

        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            if (!SbvAnyCommon(CB(b)->present, set))
                continue;
            LINK(b) = list;
            list = b;
            last = b;
            SbvCopy(regs, free1);
            SbvMinus(CB(b)->regsTaken, free1);
            if (free1->head == 0) {
                // no register free anywhere in the block: split each globreg around it
                for (id = SbvNext(set); id != -1; id = SbvNext(0))
                    BlockSplits(b, ColGetGlobregInl(id), regs);
                continue;
            }
            // join the region of a predecessor or successor that leaves a register free
            for (e = b->n.preds; e; e = e->next_pred) {
                int r = REGION(e->src);
                if (r) {
                    SBVLIST* rn = regions;
                    int i;
                    for (i = nregions; i != r; i--)
                        rn = rn->next;
                    SbvCopy(free1, free2);
                    SbvMinus(rn->set, free2);
                    if (free2->head) {
                        REGION(b) = r;
                        SbvOr(CB(b)->regsTaken, rn->set);
                        goto next;
                    }
                }
            }
            for (e = b->n.succs; e; e = e->next_succ) {
                int r = REGION(e->dst);
                if (r) {
                    SBVLIST* rn = regions;
                    int i;
                    for (i = nregions; i != r; i--)
                        rn = rn->next;
                    SbvCopy(free1, free2);
                    SbvMinus(rn->set, free2);
                    if (free2->head) {
                        REGION(b) = r;
                        SbvOr(CB(b)->regsTaken, rn->set);
                        goto next;
                    }
                }
            }
            // a new region
            {
                SBVLIST* rn = (SBVLIST*)FreeDefListNodes;
                SBV* s;
                if (rn)
                    FreeDefListNodes = rn->next;
                else
                    rn = (SBVLIST*)getmem(7, 8);
                s = SbvCreateInl(CB(b)->regsTaken->kind);
                SbvCopy(CB(b)->regsTaken, s);
                rn->next = regions;
                rn->set = s;
                regions = rn;
                REGION(b) = ++nregions;
            }
        next:;
        }
        // split points where a region ends
        for (b = list; b; b = LINK(b)) {
            int r = REGION(b);
            if (r == 0) {
                t = b->first->u.h.next;
                if (t->u.h.kind == TK_SPLITPOINT)
                    SbvOr(set, t->u.ins.x20.split);
                else
                    ColMakeSplitPoint(b->first, 0, 0, set);
                t = b->end->u.ins.prev;
                if (t->u.h.kind == TK_SPLITPOINT)
                    SbvOr(set, t->u.ins.x20.split);
                else
                    ColMakeSplitPoint(t, 0, 0, set);
                b->n.flags |= 0x40000;
            } else {
                int n = 0, same = 0;
                for (e = b->n.preds; e; e = e->next_pred) {
                    n++;
                    if (REGION(e->src) == r)
                        same++;
                }
                if (same < n) {
                    if (same == 0) {
                        t = b->first->u.h.next;
                        if (t->u.h.kind == TK_SPLITPOINT)
                            SbvOr(set, t->u.ins.x20.split);
                        else
                            ColMakeSplitPoint(b->first, 0, 0, set);
                        b->n.flags |= 0x40000;
                    } else {
                        for (e = b->n.preds; e; e = e->next_pred) {
                            BLOCK* p = (BLOCK*)e->src;
                            if (REGION(p) != r) {
                                t = p->end->u.ins.prev;
                                if (t->u.h.kind == TK_SPLITPOINT)
                                    SbvOr(set, t->u.ins.x20.split);
                                else
                                    ColMakeSplitPoint(t, 0, 0, set);
                                p->n.flags |= 0x40000;
                            }
                        }
                    }
                }
                n = 0;
                same = 0;
                for (e = b->n.succs; e; e = e->next_succ) {
                    n++;
                    if (REGION(e->dst) == r)
                        same++;
                }
                if (same < n) {
                    if (same == 0) {
                        t = b->end->u.ins.prev;
                        if (t->u.h.kind == TK_SPLITPOINT)
                            SbvOr(set, t->u.ins.x20.split);
                        else
                            ColMakeSplitPoint(t, 0, 0, set);
                        b->n.flags |= 0x40000;
                    } else {
                        for (e = b->n.succs; e; e = e->next_succ) {
                            BLOCK* s = (BLOCK*)e->dst;
                            if (REGION(s) != r) {
                                t = s->first->u.h.next;
                                if (t->u.h.kind == TK_SPLITPOINT)
                                    SbvOr(set, t->u.ins.x20.split);
                                else
                                    ColMakeSplitPoint(s->first, 0, 0, set);
                                s->n.flags |= 0x40000;
                            }
                        }
                    }
                }
            }
        }
        while (last) {
            b = LINK(last);
            REGION(last) = 0;
            LINK(last) = 0;
            last = b;
        }
        SbvFreeInl(free1);
        SbvFreeInl(free2);
        if (regions) {
            SBVLIST* rn;
            for (rn = regions; rn->next; rn = rn->next)
                ;
            rn->next = FreeDefListNodes;
            FreeDefListNodes = regions;
        }
        return;
    }
    for (id = SbvNext(set); id != -1; id = SbvNext(0))
        InsertAdditionalSplitsOne(ColGetGlobregInl(id), regs);
}

// 10b16360  No register is free anywhere in b for g: walk b tracking the registers in use (live) and free
// (free), and put a split point for g before a use of g wherever free has run out since the last one.
void __fastcall BlockSplits(BLOCK* b, GLOBREG* g, SBV* regs)
{
    SBV* live = SbvCreateFrom(CB(b)->regsIn);
    SBV* free = SbvCreateFrom(regs);
    TUPLE* t;
    TUPLE* s;

    SbvMinus(live, free);
    for (t = b->first; t != b->end; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.h.opcode != 0x296) {          // OPEXITSAVE
            for (s = t->u.instr.src; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG && s->u.reg.reg == (SYM*)g) {
                    if (free->head == 0) {
                        SbvCopy(regs, free);
                        SbvMinus(live, free);
                        ColMakeSplitPointOne(g->id, t->u.ins.prev);
                        b->n.flags |= 0x40000;
                    }
                    break;
                }
            }
        }
        // last uses release their registers
        for (s = t->u.instr.src; s; s = s->u.h.next) {
            if (s->u.h.kind != TK_REG)
                continue;
            if (s->u.reg.reg->kind == SK_GR) {
                if (((GLOBREG*)s->u.reg.reg)->color && (s->u.leaf.lflags2 & 0x10) && !(s->u.leaf.lflags & 0x80))
                    SbvClrBit(live, ((GLOBREG*)s->u.reg.reg)->color->key);
            } else if (s->u.reg.reg->kind == SK_REG) {
                if (s->u.reg.sym->kind == SK_TMP) {
                    if ((s->u.leaf.lflags2 & 0x10) && !(s->u.leaf.lflags & 0x80))
                        SbvClrBit(live, s->u.reg.reg->base->key);
                } else
                    SbvClrBitInl(free, s->u.reg.reg->base->key);
            }
        }
        if ((t->u.ins.seqno & 2) && !(g->fl6 & 2))
            SbvAnd((SBV*)UnByteAbleRegs, free);
        // defs take registers
        for (s = t->u.instr.dst; s; s = s->u.h.next) {
            if (s->u.h.kind == TK_REG) {
                if (s->u.reg.reg->kind == SK_GR) {
                    if (((GLOBREG*)s->u.reg.reg)->color) {
                        SbvClrBitInl(free, ((GLOBREG*)s->u.reg.reg)->color->key);
                        SbvSetBitInl(((GLOBREG*)s->u.reg.reg)->color->key, live);
                    }
                } else if (s->u.reg.reg->kind == SK_REG) {
                    SbvClrBitInl(free, s->u.reg.reg->base->key);
                    if (s->u.reg.sym->kind == SK_TMP)
                        SbvSetBitInl(s->u.reg.reg->base->key, live);
                }
            } else if (s->u.h.kind == TK_REGSET)
                SbvMinus((SBV*)s->u.set.value, free);
        }
        // a def of g starts a fresh register
        if (t->u.h.opcode != 0x295) {          // OPENTERLOAD
            for (s = t->u.instr.dst; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG && s->u.reg.reg == (SYM*)g) {
                    if (!(s->u.leaf.lflags & 0xf)) {
                        SbvCopy(regs, free);
                        SbvMinus(live, free);
                    }
                    break;
                }
            }
        }
    }
    if (live)
        SbvFreeHInl(live);
    if (free)
        SbvFreeHInl(free);
}

// 10b16720  Split g where regs run out, growing regions of g's blocks from each unvisited block through
// successors that g is live into; a region ends with a split point.
void __fastcall InsertAdditionalSplitsOne(GLOBREG* g, SBV* regs)
{
    int nreg = 0;
    SBV* free = SbvCreateInl(8);
    BLOCK* b;
    BLOCK* s;
    GREDGE* e;
    TUPLE* t;
    BLKLIST* list;
    BLKLIST* pending;
    BLKLIST* n;
    BLKLIST* next;

    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        if (!SbvTestBitInl(CB(b)->present, g->id))
            continue;
        if (SEEN(b) == 0) {
            nreg++;
            SEEN(b) = -1;
            if (REGION(b) == 0) {
                REGION(b) = nreg;
                SbvFreeList(free);
            } else
                SbvCopy(regs, free);
            list = 0;
            if (BlockSplitsOne(g, b, free, 1, regs) && SbvTestBit(CB(b)->liveOut, g->id)) {
                for (e = b->n.succs; e; e = e->next_succ)
                    if (REGION(e->dst)) {
                        // a successor already has a region: end this one at the bottom of b
                        t = b->end->u.ins.prev;
                        if (t->u.h.kind == TK_SPLITPOINT)
                            SbvSetBitGInl(g->id, t->u.ins.x20.split);
                        else
                            ColMakeSplitPointOne(g->id, t);
                        b->n.flags |= 0x40000;
                        goto next_block;
                    }
                for (e = b->n.succs; e; e = e->next_succ) {
                    s = (BLOCK*)e->dst;
                    if (SbvTestBitInl(CB(s)->liveIn, g->id)) {
                        n = (BLKLIST*)FreeBlockListNodes;
                        if (n)
                            FreeBlockListNodes = n->next;
                        else
                            n = (BLKLIST*)getmem(7, sizeof(BLKLIST));
                        n->next = list;
                        n->block = s;
                        list = n;
                        REGION(s) = nreg;
                    }
                }
                // grow the region breadth first
                while (list) {
                    pending = 0;
                    for (n = list; n; n = next) {
                        s = n->block;
                        next = n->next;
                        n->next = (BLKLIST*)FreeBlockListNodes;
                        FreeBlockListNodes = n;
                        if (BlockSplitsOne(g, s, free, 0, regs) && SbvTestBitInl(CB(s)->liveOut, g->id)) {
                            for (e = s->n.succs; e; e = e->next_succ) {
                                int r = REGION(e->dst);
                                if (r && r != nreg) {
                                    t = s->end->u.ins.prev;
                                    if (t->u.h.kind == TK_SPLITPOINT)
                                        SbvSetBitInl(g->id, t->u.ins.x20.split);
                                    else
                                        ColMakeSplitPointOne(g->id, t);
                                    s->n.flags |= 0x40000;
                                    goto next_node;
                                }
                            }
                            for (e = s->n.succs; e; e = e->next_succ) {
                                BLOCK* d = (BLOCK*)e->dst;
                                if (REGION(d) == 0 && SbvTestBitInl(CB(d)->liveIn, g->id)) {
                                    BLKLIST* m = (BLKLIST*)FreeBlockListNodes;
                                    if (m)
                                        FreeBlockListNodes = m->next;
                                    else
                                        m = (BLKLIST*)getmem(7, sizeof(BLKLIST));
                                    m->block = d;
                                    m->next = pending;
                                    pending = m;
                                    REGION(d) = nreg;
                                }
                            }
                        }
                    next_node:;
                    }
                    list = pending;
                }
            }
        }
    next_block:
        if (b == g->lastBlk)
            break;
    }
    SbvFreeInl(free);
    b = g->firstBlk;
    REGION(b) = 0;
    SEEN(b) = 0;
    while (b != g->lastBlk) {
        b = (BLOCK*)b->n.next;
        REGION(b) = 0;
        SEEN(b) = 0;
    }
}

// 10b16bd0  Walk b for g with the free registers set (mode 1: b starts a region; mode 0: b continues one).
// Returns 1 with set = the registers still free at the end of b, or 0 when g had to be split in b.
int __fastcall BlockSplitsOne(GLOBREG* g, BLOCK* b, SBV* set, int mode, SBV* regs)
{
    SBV* live = SbvCreateFrom(CB(b)->regsIn);
    SBV* free = SbvCreateFrom(set);
    TUPLE* t;
    TUPLE* s;
    SYM* r;
    GLOBREG* gg;
    int ret;
    TUPLE* end = b->end;

    for (t = b->first; t != end; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1)) {
            if (t->u.h.kind == TK_SPLITPOINT && SbvTestBit(t->u.ins.x20.split, g->id)) {
                if (mode == 0)
                    goto fail;
                SbvFreeList(free);
            }
            continue;
        }
        if (t->u.h.opcode != 0x296) {          // OPEXITSAVE
            for (s = t->u.instr.src; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG && s->u.reg.reg == (SYM*)g) {
                    if (free->head == 0) {
                        SbvCopy(regs, free);
                        SbvMinus(live, free);
                        ColMakeSplitPointOne(g->id, t->u.ins.prev);
                        b->n.flags |= 0x40000;
                        if (mode == 0)
                            goto fail;
                    } else
                        SbvCopy(free, set);
                }
            }
        }
        if ((t->u.ins.seqno & 2) && !(g->fl6 & 2)) {
            SbvAnd((SBV*)UnByteAbleRegs, free);
            if (free->head == 0) {
                SbvCopy(regs, free);
                SbvMinus(live, free);
                SbvAnd((SBV*)UnByteAbleRegs, free);
                ColMakeSplitPointOne(g->id, t->u.ins.prev);
                if (mode == 0)
                    goto fail;
            }
        }
        for (s = t->u.instr.src; s; s = s->u.h.next) {
            if (s->u.h.kind != TK_REG)
                continue;
            r = s->u.reg.reg;
            if (r->kind == SK_GR) {
                gg = (GLOBREG*)r;
                if (gg->color && (s->u.leaf.lflags2 & 0x10) && !(s->u.leaf.lflags & 0x80))
                    SbvClrBit(live, gg->color->key);
            } else if (r->kind == SK_REG) {
                if (s->u.reg.sym->kind == SK_TMP) {
                    if ((s->u.leaf.lflags2 & 0x10) && !(s->u.leaf.lflags & 0x80))
                        SbvClrBit(live, r->base->key);
                } else
                    SbvClrBitInl(free, r->base->key);
            }
        }
        for (s = t->u.instr.dst; s; s = s->u.h.next) {
            if (s->u.h.kind == TK_REG) {
                r = s->u.reg.reg;
                if (r->kind == SK_GR) {
                    gg = (GLOBREG*)r;
                    if (gg->color) {
                        SbvClrBitInl(free, gg->color->key);
                        SbvSetBitInl(gg->color->key, live);
                    }
                } else if (r->kind == SK_REG) {
                    SbvClrBitInl(free, r->base->key);
                    if (s->u.reg.sym->kind == SK_TMP)
                        SbvSetBitInl(r->base->key, live);
                }
            } else if (s->u.h.kind == TK_REGSET)
                SbvMinus((SBV*)s->u.set.value, free);
        }
        if (t->u.h.opcode != 0x295) {          // OPENTERLOAD
            for (s = t->u.instr.dst; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG && s->u.reg.reg == (SYM*)g) {
                    if (s->u.leaf.lflags & 0xf)
                        break;
                    SbvCopy(regs, free);
                    SbvMinus(live, free);
                    if (mode == 0) {
                        SbvFreeInl(live);
                        SbvFreeInl(free);
                        return 0;
                    }
                }
            }
        }
    }
    if (free->head != 0) {
        SbvCopy(free, set);
        ret = 1;
    } else {
        t = b->end->u.ins.prev;
        if (t->u.h.kind == TK_SPLITPOINT)
            SbvSetBitGInl(g->id, t->u.ins.x20.split);
        else
            ColMakeSplitPointOne(g->id, t);
        b->n.flags |= 0x40000;
        ret = 0;
    }
    if (mode == 0)
        SEEN(b) = REGION(b);
    goto done2;
fail:
    ret = 0;
done2:
    if (live)
        SbvFreeHInl(live);
    SbvFreeHInl(free);
    return ret;
}

/* ======== part D ======== */
// c2.dll color.obj, part D: Spill .. DoFoldDef (10b17220 .. 10b19dd2)

/* ---- helpers inlined into this part by the original's LTCG link ---- */

// TupAlloc 10bf0a00 for a constant-size kind (the original folds TupKindSize[kind])
__forceinline static TUPLE* TupAllocInlD(u8 kind, int size)
{
    TUPLE* t = TupSizeFreeList[size];
    if (t)
        TupSizeFreeList[size] = t->u.h.next;
    else if ((unsigned)(size + 4) > 0x40 || (t = TupSizeFreeList[size + 4]) == 0) {
        t = (TUPLE*)getmem(0, size);
        return t;
    } else
        TupSizeFreeList[size + 4] = t->u.h.next;
    memset(t, 0, size);
    return t;
}

// misc.obj log2
__forceinline static int log2Inl(unsigned n)
{
    int r = 0;
    while (n >>= 1)
        r++;
    return r;
}

// SymMakeTmpReg 10bef6c0 with MscRestrictAlign inlined
__forceinline static SYM* SymMakeTmpRegInl(TY ty)
{
    SYM* s = SymAlloc(SK_TMP);
    int size = TY_SIZE(ty);
    u8 a;
    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    a = (u8)(log2Inl(size ? size * 2 - 1 : 8) + 1);
    if ((TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) && ((i64)1 << (a - 1)) > 8)
        a = (u8)(log2Inl(8) + 1);
    s->alignCode = a;
    return s;
}

// SymSetSyDef 10bf0060: the def of s and of every overlapping member of its equivalence class
__forceinline static void SymSetSyDefInl(SYM* s, TUPLE* def)
{
    SYM* m = s->base;
    if (m->equivNext == 0) {
        s->def = def;
        return;
    }
    for (; m; m = m->equivNext)
        if (m == s || (m->offset < s->size + s->offset && s->offset < m->size + m->offset))
            m->def = def;
}

// SbvFree with SbvFreeList left out of line
__forceinline static void SbvFreeHdr(SBV* v)
{
    SbvFreeList(v);
    *(SBV**)v = rgbvFreeList[v->kind];
    rgbvFreeList[v->kind] = v;
}

__forceinline static void TupUnlinkInl(TUPLE* t)
{
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
}

// tuple.obj TupInsertAfter 10bf0e10, inlined
__forceinline static void TupInsertAfterInl(TUPLE* a, TUPLE* b)
{
    b->u.h.next = a->u.h.next;
    a->u.h.next = b;
    b->u.ins.prev = a;
    b->u.h.next->u.ins.prev = b;
}

__forceinline static void SetLine(FUNC* f, TUPLE* t)
{
    if (t->u.ins.line) {
        LineOffset = t->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
}

// 10b17220: put globreg g in memory: every operand that names it becomes its variable
void __fastcall Spill(FUNC* f, GLOBREG* g)
{
    int fixIndir = 0, legalize = 0;
    u32 id = g->id;
    BLOCK* b = g->firstBlk;
    TUPLE* t;
    TUPLE* next;

    for (;; b = (BLOCK*)b->n.next) {
        if (!SbvTestBitInl(CB(b)->present, id))
            continue;
        SbvClrBitInl(CB(b)->liveIn, id);
        SbvClrBitInl(CB(b)->liveOut, id);
        SbvClrBitInl(CB(b)->present, id);
        for (t = b->first; t != b->end; t = next) {
            if (!(t->u.h.iflags & 1)) {
                next = t->u.h.next;
                continue;
            }
            if (t->u.h.opcode == 0x295) {           // OPENTERLOAD of g: not needed any more
                next = t->u.h.next;
                if (t->u.instr.dst->u.reg.reg == (SYM*)g) {
                    TupUnlinkInl(t);
                    TupFree(t);
                }
            } else if (t->u.h.opcode == 0x296) {    // OPEXITSAVE of g
                next = t->u.h.next;
                if (t->u.instr.src->u.reg.reg == (SYM*)g) {
                    TupUnlinkInl(t);
                    TupFree(t);
                }
            } else {
                int pass;
                for (pass = 0; pass < 2; pass++) {
                    TUPLE* l = pass == 0 ? t->u.instr.dst : t->u.instr.src;
                    for (; l; l = l->u.h.next) {
                        SYM* s;
                        if (l->u.h.kind != TK_REG || l->u.reg.reg != (SYM*)g)
                            continue;
                        s = l->u.reg.sym;
                        if (s->kind == SK_COMPLEX) {
                            // a rematerialisable value: substitute its leaf
                            TUPLE* v = s->u28.leaf;
                            if (v->u.h.kind == TK_ICONST) {
                                i64 val = v->u.icon.value;
                                TY ty = l->u.h.type;
                                TUPLE* c = TupAllocInlD(TK_ICONST, sizeof(TICONST));
                                int sh = (8 - TY_SIZE(ty)) * 8;
                                c->u.h.type = ty;
                                c->u.h.kind = TK_ICONST;
                                c->u.h.opcode = OPICONST;
                                if ((ty & 0xf000) == 0x2000) {
                                    c->u.icon.value = (i64)((unsigned __int64)-1 >> sh) & val;
                                    l = TupReplaceSrc(t, l, c);
                                } else {
                                    c->u.icon.value = (val << sh) >> sh;
                                    l = TupReplaceSrc(t, l, c);
                                }
                            } else
                                l = TupReplaceSrc(t, l, TupCopy(v));
                            continue;
                        }
                        if (pass == 0 && LEAF_F10(l) && g->nrefs == 1) {
                            // a dead def of a single-reference web: delete the instruction
                            TUPLE* u;
                            for (u = t->u.instr.src; u; u = u->u.h.next) {
                                SYM* r;
                                if (u->u.h.kind != TK_REG)
                                    continue;
                                r = u->u.reg.reg;
                                if (r->kind == SK_TMP && r->def)
                                    SduRemoveNoEffect(r->def, 0);
                                else if (r->kind == 2 && ((GLOBREG*)r)->color == 0
                                         && RegClass[l->u.h.type >> 12] == RegClass[u->u.h.type >> 12]) {
                                    if (!NeedNewLives)
                                        NeedNewLives = (int)SbvCreate(8);
                                    SbvGetOrAddNode((SBV*)NeedNewLives, ((GLOBREG*)r)->id)->bits |= BIT_masks[((GLOBREG*)r)->id & 63];
                                    ((GLOBREG*)u->u.reg.reg)->fl5 |= 2;
                                    b->n.flags |= 0x40000;
                                }
                            }
                            TupUnlinkInl(t);
                            TupFree(t);
                            b->n.flags |= 0x80000;
                            goto done;
                        }
                        if (l->u.leaf.lflags & 0x20)
                            fixIndir = 1;
                        else {
                            if (l->u.leaf.lflags2 & 0x80)
                                CmdUpdateCost(g, t, b);
                            legalize = 1;
                        }
                        // the register operand becomes the variable in memory
                        l->u.reg.reg = 0;
                        l->u.h.kind = TK_SYM;
                        l->u.h.opcode = SymExtractOpcode[s->kind];
                        if ((u16)(s->ty & 0xfff) < (u16)(l->u.h.type & 0xfff) && pass == 0) {
                            // the def is wider than the variable: def a temp, then store it
                            TY ty = l->u.h.type;
                            SYM* tmp;
                            TUPLE* r;
                            TUPLE* mv;
                            SetLine(f, t);
                            tmp = SymMakeTmpReg(ty);
                            r = TupAlloc(TK_REG);
                            r->u.reg.sym = tmp;
                            r->u.reg.reg = tmp;
                            r->u.h.opcode = OPREG;
                            r->u.h.type = ty;
                            tmp->def = t;
                            mv = TupMakeUnary(LoMoveOpcode(l->u.h.type), l->u.reg.sym->ty, l, r,
                                              TupInsertAfter, t);
                            if (l->u.leaf.lflags & 0x40) {
                                TupVolatilize(mv, 0);
                                l = TupReplaceDstVolatile(t, l, r, 0, 0);
                            } else
                                l = TupReplaceDst(t, l, r);
                            mv->u.instr.dst->u.h.type = mv->u.h.type;
                            mv->u.instr.src->u.h.type = mv->u.h.type;
                            mv->u.instr.src->u.reg.sym = SymMakeEquiv(mv->u.instr.src->u.reg.sym, mv->u.h.type,
                                                                      mv->u.h.type & 0xfff, 0);
                            if (TY_SIZE(r->u.h.type) == 1)
                                ((GLOBREG*)r->u.reg.reg)->fl5 |= 0x80;
                        }
                    }
                }
                if (fixIndir) {
                    fixIndir = 0;
                    SetLine(f, t);
                    if (t->u.h.opcode != OPILLEGAL) {
                        LoFixIndir(t, t->u.instr.dst, TupReplaceDst);
                        LoFixIndir(t, t->u.instr.src, TupReplaceSrc);
                        if (t->u.instr.src)
                            LoFixIndir(t, t->u.instr.src->u.h.next, TupReplaceSrc);
                    }
                    b->n.flags |= 0x80000;
                }
                if (legalize) {
                    legalize = 0;
                    SetLine(f, t);
                    t = LoLegalizeTuple(t);
                    b->n.flags |= 0x80000;
                }
                next = t->u.h.next;
            }
        }
        if (b == g->lastBlk)
            break;
    }
done:
    ColRemoveGlobregFromHashTable(g, 1);
}

// The opcode of an enterload/exitsave made real (in the original this test reads the instruction's own kind)
__forceinline static void SetMoveOpcode(TUPLE* t)
{
    unsigned size;
    u8 k = t->u.h.kind;
    if ((k == TK_DATAADDR && (t->u.sym.u.sym->kind == SK_TMP || t->u.sym.u.sym->kind == SK_AUTO
                              || t->u.sym.u.sym->kind == SK_PARAM || t->u.sym.u.sym->kind == SK_TA))
        || k == TK_EA) {
        t->u.h.opcode = OP_LEA;
        LoLegalizeTuple(t);
        return;
    }
    size = (unsigned)(k == TK_INDIR ? (i64)1 << (u8)(t->u.mem.align - 1) : TY_SIZE(t->u.h.type));
    if (size < TY_SIZE(t->u.h.type))
        t->u.h.opcode = LoUnalignedMoveOpcode(t->u.h.type);
    else
        t->u.h.opcode = LoMoveOpcode(t->u.h.type);
    LoLegalizeTuple(t);
}

// 10b178e0: after colouring, point every globreg operand at its physical register and lower the
// enterloads/exitsaves to moves; split points are deleted
void __fastcall RewriteAsReal(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        TUPLE* next;
        for (t = b->first; t != b->end; t = next) {
            int pass;
            next = t->u.h.next;
            if (!(t->u.h.iflags & 1)) {
                if (t->u.h.kind == TK_SPLITPOINT) {
                    TupUnlinkInl(t);
                    TupFree(t);
                }
                continue;
            }
            if (t->u.h.opcode == 0x296) {
                // an exit save of a loop-invariant variable may be hoisted out of the loop
                LOOP* lp = b->loop;
                TUPLE* d = t->u.instr.dst;
                SYM* s = d->u.reg.sym;
                if (lp && RA_HOMEIDX(s)) {
                    if (SbvTestBitInl(LOOP_SBV38(lp), *RA_HOMEIDX(s)))
                        goto rewrite;
                    if ((Speed || (LOOP_F24(lp) && ((int*)LOOP_F24(lp))[1] == 0)) && !(d->u.leaf.lflags2 & 8)
                        && HoistOutOfLoop(lp, t, s, f)) {
                        TupUnlinkInl(t);
                        TupFree(t);
                        continue;
                    }
                }
            }
        rewrite:
            for (pass = 0; pass < 2; pass++) {
                TUPLE* l = pass == 0 ? t->u.instr.dst : t->u.instr.src;
                for (; l; l = l->u.h.next) {
                    GLOBREG* g;
                    SYM* r;
                    int off;
                    if (l->u.h.kind != TK_REG || (g = (GLOBREG*)l->u.reg.reg)->kind != 2)
                        continue;
                    off = RA_CANON(l->u.reg.sym) ? l->u.reg.sym->offset - RA_CANON(l->u.reg.sym)->offset : 0;
                    // the sub-register of the colour with the operand's size and offset
                    for (r = g->color->base; TY_SIZE(l->u.h.type) * 8 != r->size || off * 8 != r->offset;
                         r = r->equivNext)
                        ;
                    l->u.reg.reg = r;
                }
            }
            if (t->u.h.opcode == 0x295) {
                SetLine(f, t);
                SetMoveOpcode(t);
            } else if (t->u.h.opcode == 0x296) {
                SetLine(f, t);
                SetMoveOpcode(t);
            }
        }
    }
}

// 10b17bc0: free a register of class cls at t by spilling a pseudo (temp) live across t: store it after
// its def, reload it before its next use. Returns the spilled temp.
SYM* __fastcall SpillPseudo(FUNC* f, int cls, TUPLE* t, SBV* pinned)
{
    SBV* live = SbvCreateInl(8);
    TUPLE* defInstr = 0;
    TUPLE* victim = 0;      // the temp's leaf at its def
    TUPLE* l;
    TUPLE* u;
    TUPLE* x;
    TUPLE* st;
    TUPLE* mem;
    TUPLE* r;
    TUPLE* load;
    SYM* sym;
    SYM* home;
    SYM* tmp;
    TY ty;
    unsigned size;

    for (l = t->u.instr.src; l; l = l->u.h.next)
        if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_TMP)
            SbvSetBitGInl(l->u.reg.reg->key, live);
    // walk back through the block: the earliest temp not live at t
    for (u = t->u.ins.prev; u->u.h.kind != TK_BLOCK; u = u->u.ins.prev) {
        if (!(u->u.h.iflags & 1))
            continue;
        for (l = u->u.instr.dst; l; l = l->u.h.next)
            if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_TMP && RegClass[l->u.h.type >> 12] == cls
                && !SbvTestBitInl(live, l->u.reg.reg->key)) {
                victim = l;
                defInstr = u;
            }
        for (l = u->u.instr.src; l; l = l->u.h.next) {
            SYM* s;
            if (l->u.h.kind != TK_REG || (s = l->u.reg.reg)->kind != SK_TMP)
                continue;
            if (s->fl7 & 0x40) {
                int ok = pinned ? SbvTestBitInl(pinned, s->key) : !(l->u.leaf.lflags2 & 0x10);
                if (ok && RegClass[l->u.h.type >> 12] == cls && !SbvTestBitInl(live, s->key)) {
                    victim = l;
                    defInstr = u;
                }
            }
            SbvSetBitInl(s->key, live);
        }
    }
    SbvFreeInl(live);

    // its next use after t
    sym = victim->u.reg.reg;
    for (u = t->u.h.next; u; u = u->u.h.next) {
        if (!(u->u.h.iflags & 1))
            continue;
        for (l = u->u.instr.src; l; l = l->u.h.next)
            if (l->u.h.kind == TK_REG && l->u.reg.reg == sym)
                goto found;
    }
found:
    // the widest type along the chain of two-address defs
    ty = victim->u.h.type;
    size = TY_SIZE(ty);
    for (x = defInstr->u.instr.src; x; x = x->u.h.next)
        if (x->u.h.kind == TK_REG && x->u.reg.reg == sym)
            break;
    if (x && x->u.reg.sym->def) {
        TUPLE* d = x->u.reg.sym->def;
        for (;;) {
            if (x && TY_SIZE(x->u.h.type) > size) {
                size = TY_SIZE(x->u.h.type);
                ty = x->u.h.type;
            }
            for (x = d->u.instr.src; x; x = x->u.h.next)
                if (x->u.h.kind == TK_REG && x->u.reg.reg == sym)
                    break;
            if (!x || (d = x->u.reg.sym->def) == 0)
                break;
        }
    }
    victim->u.reg.sym = SymMakeEquiv(victim->u.reg.sym, ty, size, 0);

    // the home and the store after the def
    home = SymMakeTmpRegInl(ty);
    mem = TupAllocInlD(TK_SYM, sizeof(TSYM));
    mem->u.h.kind = TK_SYM;
    mem->u.h.opcode = OPLOCAL;
    mem->u.h.type = ty;
    mem->u.sym.u.sym = home;
    SetLine(f, defInstr);
    st = TupMakeUnary(LoMoveOpcode(ty), ty, mem, victim, TupInsertAfter, defInstr);
    if (victim->u.leaf.lflags & 0x40)
        TupVolatilize(st, 0);
    st->u.instr.src->u.leaf.lflags2 |= 0x10;

    // a new temp loaded before the use
    SetLine(f, u);
    {
        int op = LoMoveOpcode(ty);
        tmp = SymMakeTmpRegInl(ty);
        r = TupAllocInlD(TK_REG, sizeof(TREG));
        r->u.h.kind = TK_REG;
        r->u.h.opcode = OPREG;
        r->u.h.type = ty;
        r->u.reg.sym = tmp;
        r->u.reg.reg = tmp;
        load = TupMakeUnary(op, ty, r, mem, TupInsertBefore, u);
    }
    r->u.reg.sym->def = load;
    load->u.instr.dst->u.leaf.lflags2 |= 0x10;
    l->u.reg.sym = SymMakeEquiv(load->u.instr.dst->u.reg.sym, ty, size, 0);
    tmp = load->u.instr.dst->u.reg.sym;
    if (sym->fl7 & 0x40) {
        SymSetSyDefInl(tmp, 0);
        tmp->fl7 |= 0x40;
    }
    tmp->fl5 = (tmp->fl5 & 0x7f) | (sym->fl5 & 0x80);

    // rename the uses from the load on
    for (u = load->u.h.next; u; u = u->u.h.next) {
        if (!(u->u.h.iflags & 1))
            continue;
        for (l = u->u.instr.src; l; l = l->u.h.next) {
            if (l->u.h.kind != TK_REG || l->u.reg.reg != sym)
                continue;
            if (tmp->fl7 & 0x40)
                l->u.reg.sym = tmp;
            else {
                SYM* ls = l->u.reg.sym;
                if (ls->base == sym->base
                    && (ls == sym || (ls->offset < sym->size + sym->offset && sym->offset < ls->size + ls->offset))) {
                    TUPLE* d = TupFindDstSym(sym->def, sym);
                    SYM* n;
                    if (TY_SIZE(d->u.h.type) > TY_SIZE(l->u.h.type))
                        n = SymMakeTmpRegInl(d->u.h.type);
                    else
                        n = SymMakeTmpRegInl(l->u.h.type);
                    l->u.reg.sym = SymMakeEquiv(n, l->u.h.type, l->u.h.type & 0xfff, 0);
                    d->u.reg.sym = SymMakeEquiv(n, d->u.h.type, d->u.h.type & 0xfff, 0);
                    SymSetSyDefInl(n, sym->def);
                }
            }
            l->u.reg.reg = tmp;
            if (l->u.leaf.lflags2 & 0x10)
                return sym;
        }
        if (!(sym->fl7 & 0x40))
            for (l = u->u.instr.dst; l; l = l->u.h.next)
                if (l->u.h.kind == TK_REG && l->u.reg.reg == sym)
                    l->u.reg.reg = tmp;
    }
    return sym;
}

// 10b185d0: a split point after `at` holding live (minus the registers `at` names), less minus, plus plus
TUPLE* __fastcall ColMakeSplitPoint(TUPLE* at, SBV* live, SBV* minus, SBV* plus)
{
    SBV* v;
    TUPLE* t;
    TUPLE* l;
    int pass;
    if (live) {
        v = SbvCreateFrom(live);
        for (pass = 0; pass < 2; pass++) {
            l = pass == 0 ? at->u.instr.dst : at->u.instr.src;
            for (; l; l = l->u.h.next)
                if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == 2)
                    SbvClrBitInl(v, ((GLOBREG*)l->u.reg.reg)->id);
        }
    } else
        v = SbvCreateInl(8);
    if (minus)
        SbvMinus(minus, v);
    if (plus)
        SbvOr(plus, v);
    if (!v->head) {
        SbvFreeHdr(v);
        return 0;
    }
    t = TupAlloc(TK_SPLITPOINT);
    t->u.ins.line = (u16)LineOffset;
    t->u.ins.x20.split = v;
    t->u.h.opcode = OPSPLITPOINT;
    TupInsertAfterInl(at, t);
    return t;
}

// 10b18700: a split point after `at` holding the one globreg id
void __fastcall ColMakeSplitPointOne(u32 id, TUPLE* at)
{
    SBV* v = SbvCreateInl(8);
    TUPLE* t;
    SbvGetOrAddNode(v, id)->bits |= BIT_masks[id & 63];
    t = TupAlloc(TK_SPLITPOINT);
    t->u.ins.line = (u16)LineOffset;
    t->u.ins.x20.split = v;
    t->u.h.opcode = OPSPLITPOINT;
    TupInsertAfterInl(at, t);
}

#pragma function(memset)

// 10b18790: free g (optionally unlinking it from SortedGlobregs) and recycle it on FreeGlobs
void __fastcall ColRemoveGlobregFromHashTable(GLOBREG* g, int unsort)
{
    u32 id = g->id;
    GLOBREG** pp;
    if (g->avail)
        SbvFreeHdr(g->avail);
    if (unsort && SortedGlobregs) {
        GLOBREG* head = SortedGlobregs;
        if (g->u18.prev == 0) {
            if (head == g) {
                head = g->next;
                if (head)
                    head->u18.prev = 0;
            }
        } else {
            g->u18.prev->next = g->next;
            if (g->next)
                g->next->u18.prev = g->u18.prev;
        }
        SortedGlobregs = head;
    }
    for (pp = &GlobregHash[id & 0x3ff]; *pp; pp = &(*pp)->hashNext)
        if (*pp == g)
            goto found;
    ICE(0x1b28);
found:
    *pp = g->hashNext;
    id = g->id;
    memset(g, 0, sizeof(GLOBREG));
    g->id = id;
    g->hashNext = FreeGlobs;
    FreeGlobs = g;
}

// 10b18870
GLOBREG* __fastcall ColGetGlobreg(u32 id)
{
    GLOBREG* g;
    for (g = GlobregHash[id & 0x3ff]; g; g = g->hashNext)
        if (g->id == id)
            return g;
    ICE(0x1b37);
}

// t copies a register onto itself (r, or a globreg coloured r)
__forceinline static int IsRegCopyOf(TUPLE* t, SYM* r)
{
    u32 op = t->u.h.opcode;
    if ((op == 1 || op == 0x11f || op == 0x1fd || op == 0x17f || op == 0x181 || op == 0x125 || op == 0x189)
        && t->u.instr.src->u.h.kind == TK_REG) {
        SYM* q = t->u.instr.src->u.reg.reg;
        int same;
        if (q->kind == 2)
            same = ((GLOBREG*)q)->color == r;
        else if (q->kind == SK_REG)
            same = q == r;
        else
            return 0;
        if (same)
            return 1;
    }
    return 0;
}

#pragma inline_depth()
// 10b188b0: recompute the last-use (lflags2 0x10) and dead bits of every block changed by spilling
void __fastcall CorrectDeadBits(FUNC* f, int unused)
{
    SBV* globs = SbvCreateInl(8);
    SBV* phys = SbvCreateInl(8);
    SBV* tmps = SbvCreateInl(8);
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        if (!(b->n.flags & 0x80000))
            continue;
        b->n.flags &= ~0x80000;
        SbvCopy(CB(b)->liveOut, globs);
        SbvCopy((SBV*)CB(b)->regsOut, phys);
        for (t = b->end; t != b->first; t = t->u.ins.prev) {
            TUPLE* l;
            if (!(t->u.h.iflags & 1))
                continue;
            // defs end the live ranges walked backwards
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                SYM* r;
                TUPLE* s;
                if (l->u.h.kind != TK_REG)
                    continue;
                r = l->u.reg.reg;
                switch (r->kind) {
                case SK_REG:
                    if (l->u.reg.sym->kind == SK_REG)
                        break;
                    for (s = t->u.instr.src; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg == r)
                            break;
                    if (!s)
                        l->u.leaf.lflags2 |= 0x10;
                    else
                        l->u.leaf.lflags2 &= ~0x10;
                    if (!(IsRegCopyOf(t, r) && l == t->u.instr.dst))
                        SbvClrBit(phys, r->base->key);
                    break;
                case 2:
                    SbvClrBitInl(globs, ((GLOBREG*)r)->id);
                    r = ((GLOBREG*)r)->color;
                    if (r && !(IsRegCopyOf(t, r) && l == t->u.instr.dst))
                        SbvClrBit(phys, r->key);
                    break;
                case SK_TMP:
                    for (s = t->u.instr.src; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg == r)
                            break;
                    if (!s) {
                        SbvClrBitInl(tmps, r->key);
                        l->u.leaf.lflags2 |= 0x10;
                    } else
                        l->u.leaf.lflags2 &= ~0x10;
                    if (TY_SIZE(l->u.h.type) == 1)
                        l->u.reg.reg->fl5 |= 0x80;
                    break;
                }
            }
            // uses start them
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                SYM* r;
                TUPLE* d;
                u32 n;
                if (l->u.h.kind == TK_REG) {
                    r = l->u.reg.reg;
                    LEAF_F10(l) = 0;
                    switch (r->kind) {
                    case SK_REG:
                        if (l->u.reg.sym->kind == SK_REG)
                            break;
                        for (d = t->u.instr.dst; d; d = d->u.h.next)
                            if (d->u.h.kind == TK_REG && d->u.reg.reg == r)
                                break;
                        if (d && d->u.reg.sym->kind == SK_TMP) {
                            l->u.leaf.lflags2 &= ~0x10;
                            break;
                        }
                        n = r->base->key;
                        if (SbvTestBitInl(phys, n) || UsedAgainPhysreg(l)) {
                            l->u.leaf.lflags |= 0x80;
                            l->u.leaf.lflags2 |= 0x10;
                        } else {
                            SbvSetBitGInl(n, phys);
                            l->u.leaf.lflags &= 0x7f;
                            l->u.leaf.lflags2 |= 0x10;
                        }
                        break;
                    case 2:
                        if (SbvTestBitInl(globs, ((GLOBREG*)r)->id))
                            goto notlast;
                        for (d = l->u.h.next; d; d = d->u.h.next)
                            if (d->u.h.kind == TK_REG && d->u.reg.reg == r)
                                goto notlast;
                        l->u.leaf.lflags2 |= 0x10;
                        SbvSetBitInl(((GLOBREG*)r)->id, globs);
                        if (((GLOBREG*)r)->color) {
                            n = ((GLOBREG*)r)->color->key;
                            if (SbvTestBitInl(phys, n) || UsedAgainPhysreg(l))
                                l->u.leaf.lflags |= 0x80;
                            else {
                                SbvSetBitGInl(n, phys);
                                l->u.leaf.lflags &= 0x7f;
                            }
                        }
                        break;
                    notlast:
                        l->u.leaf.lflags2 &= ~0x10;
                        break;
                    case SK_TMP:
                        n = r->key;
                        if (!SbvTestBitInl(tmps, n)) {
                            for (d = l->u.h.next; d; d = d->u.h.next)
                                if (d->u.h.kind == TK_REG && d->u.reg.reg->base == r->base
                                    && d->u.reg.sym->kind != SK_REG)
                                    break;
                            if (!d) {
                                SbvSetBitInl(n, tmps);
                                l->u.leaf.lflags2 |= 0x10;
                                goto tmpsize;
                            }
                        }
                        l->u.leaf.lflags2 &= ~0x10;
                    tmpsize:
                        if (TY_SIZE(l->u.h.type) == 1)
                            r->fl5 |= 0x80;
                        break;
                    }
                } else if (l->u.h.kind == TK_SYM)
                    LEAF_F10(l) = 0;
            }
        }
    }
    SbvFreeHdr(globs);
    SbvFreeHdr(phys);
}

#pragma inline_depth(0)   // no inlining into the functions below (chosen per function by ltcg.py score; see color.md)
// 10b18fb0: another operand after leaf names the same register
int __fastcall UsedAgain(TUPLE* leaf)
{
    TUPLE* l;
    SYM* r = leaf->u.reg.reg;
    for (l = leaf->u.h.next; l; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG && l->u.reg.reg == r)
            return 1;
    }
    return 0;
}

// 10b18fe0: another operand after leaf uses the same physical register (globregs by their colour)
int __fastcall UsedAgainPhysreg(TUPLE* leaf)
{
    TUPLE* l;
    SYM* q;
    SYM* base;
    SYM* r = leaf->u.reg.reg;
    if (r->kind == 2)
        r = ((GLOBREG*)r)->color;
    base = r->base;
    for (l = leaf->u.h.next; l; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG) {
            q = l->u.reg.reg;
            if (q->kind == 2 && ((GLOBREG*)q)->color) {
                if (base == ((GLOBREG*)q)->color->base)
                    return 1;
            } else if (base == q->base)
                return 1;
        }
    }
    return 0;
}

// 10b19030: fold each listed def whose components allow it into its uses; returns the folded globregs
SBV* __fastcall ProcessFoldableDefs(DEFLIST* defs, int x)
{
    SBV* folded = 0;
    while (defs) {
        int n;
        TUPLE* def = defs->tup;
        SBV* comps = CmdGetComponents(def, &n, x);
        GLOBREG* g;
        if (!comps) {
            defs = defs->next;
            continue;
        }
        if (!n) {
            SbvFreeHdr(comps);
            defs = defs->next;
            continue;
        }
        g = (GLOBREG*)def->u.instr.dst->u.reg.reg;
        if (ComputeFoldLegalityAndWorth(def, g, comps, 0)) {
            SPLITNODE* s;
            if (!folded)
                folded = SbvCreateInl(8);
            {
                u32 id = g->id;
                SBVNODE* nd = SbvGetOrAddNode(folded, id);
                unsigned __int64 m = BIT_masks[id & 63];
                nd->bits |= m;
            }
            if (*(u8*)&def->u.ins.seqno && def->u.h.next->u.h.kind == TK_SPLITPOINT) {
                if (def->u.h.next->u.ins.x20.split)
                    SbvFreeHdr(def->u.h.next->u.ins.x20.split);
                def->u.h.next->u.ins.x20.split = 0;
                {
                    TUPLE* sp = def->u.h.next;
                    TupUnlinkInl(sp);
                    TupFree(sp);
                }
            }
            for (s = (SPLITNODE*)SplitList; s; s = s->next)
                if (s->tup == def)
                    s->tup = 0;
            DoFoldDef(def, 0, g);
            ColRemoveGlobregFromHashTable(g, 1);
        }
        SbvFreeHdr(comps);
        defs = defs->next;
    }
    return folded;
}

// 10b191e0: may def (of g) be folded into every use, and does it pay?
int __fastcall ComputeFoldLegalityAndWorth(TUPLE* def, GLOBREG* g, SBV* comps, int extra)
{
    TUPLE* l;
    int cost = 0, uses = 0, nsrc = 0;
    BLOCK* b;
    int live;
    for (l = def->u.instr.src; l; l = l->u.h.next)
        if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == 2) {
            if (((GLOBREG*)l->u.reg.reg)->fl5 & 0x10)
                return 0;
            nsrc++;
        }
    if (def->u.instr.src->u.h.opcode == OPLOCALSCALED)
        nsrc++;
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        if (!SbvTestBitInl(CB(b)->present, g->id))
            continue;
        live = 0;
        if (SbvTestBitInl(CB(b)->liveIn, g->id)) {
            // live in: a component killed on the way in makes the fold illegal
            SBV* v = SbvCreateInl(comps->kind);
            live = 1;
            SbvCopy(comps, v);
            SbvMinus(CB(b)->liveIn, v);
            if (v->head) {
                SbvFreeHdr(v);
                goto illegal;
            }
            SbvFreeHdr(v);
        }
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                GLOBREG* r;
                if (l->u.h.kind != TK_REG || (r = (GLOBREG*)l->u.reg.reg)->kind != 2)
                    continue;
                if (r == g) {
                    TUPLE* m;
                    TUPLE* u;
                    if (l->u.leaf.lflags2 & 0x10)
                        live = 0;
                    m = TupFindMemRef(t, l, &u);
                    if (!CmdIsLegalFold(m, l, nsrc))
                        goto illegal;
                    for (u = l->u.h.next; u; u = u->u.h.next)
                        if (u->u.h.kind == TK_REG && u->u.reg.reg == (SYM*)r)
                            goto nextsrc;
                    cost += CmdNoFoldBenefit(def, m);
                } else if (SbvTestBitInl(comps, r->id) && live && (l->u.leaf.lflags2 & 0x10))
                    goto illegal;
            nextsrc:;
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                GLOBREG* r;
                if (l->u.h.kind != TK_REG || (r = (GLOBREG*)l->u.reg.reg)->kind != 2)
                    continue;
                if (r == g) {
                    uses++;
                    live = 1;
                } else if (SbvTestBitInl(comps, r->id) && live)
                    goto illegal;
            }
        }
        if (b == g->lastBlk)
            break;
    }
    {
        int w;
        if (Speed)
            w = 1;
        else {
            TUPLE* s = def->u.instr.src;
            w = 2;
            if (s->u.h.opcode == OPLOCALSCALED)
                w = 3;
            else {
                if (s->u.mem.sym == 0 && s->u.mem.disp >= -0x80 && s->u.mem.disp <= 0x7f) {
                    if (s->u.mem.disp != 0)
                        w = 3;
                } else
                    w = 6;
                if (s->u.mem.index)
                    w++;
            }
        }
        return cost <= w * uses + extra;
    }
illegal:
    g->fl5 |= 4;
    return 0;
}

// an operand is volatile (TupHasVolatile inlined), or its memory reference's base is
__forceinline static int OpndVolatile1(TUPLE* x)
{
    TUPLE* l;
    if ((1 << x->u.h.kind) & TK_VOLMASK) {
        if (x->u.leaf.lflags & 0x40)
            return 1;
    } else if (x->u.h.iflags & 1) {
        for (l = x->u.instr.src; l; l = l->u.h.next)
            if (TupHasVolatile(l))
                return 1;
        for (l = x->u.instr.dst; l; l = l->u.h.next)
            if (TupHasVolatile(l))
                return 1;
    }
    return 0;
}

__forceinline static int OpndVolatile(TUPLE* x)
{
    TUPLE* b;
    if (OpndVolatile1(x))
        return 1;
    if (((1 << x->u.h.kind) & TK_MEMREF_MASK) && (b = x->u.mem.base) != 0 && OpndVolatile1(b))
        return 1;
    return 0;
}

// 10b195e0: fold def (of g) into its uses: copies of def replace register moves, CmdDoFoldDef folds the rest;
// leaf (the def's source register, if any) inherits g's liveness
void __fastcall DoFoldDef(TUPLE* def, TUPLE* leaf, GLOBREG* g)
{
    GLOBREG* g1 = 0;
    GLOBREG* g2 = 0;
    BLOCK* b;
    TUPLE* t14;
    if (leaf) {
        BLOCK* x;
        g1 = (GLOBREG*)leaf->u.reg.reg;
        for (x = g1->lastBlk; x; x = (BLOCK*)x->n.next)
            if (x == g->lastBlk) {
                g1->lastBlk = g->lastBlk;
                break;
            }
        if (LEAF_PAIR(leaf)) {
            g2 = (GLOBREG*)LEAF_PAIR(leaf)->u.reg.reg;
            for (x = g2->lastBlk; x; x = (BLOCK*)x->n.next)
                if (x == g->lastBlk) {
                    g2->lastBlk = g->lastBlk;
                    break;
                }
        }
    }
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        TUPLE* next;
        if (g1) {
            if (SbvTestBitInl(CB(b)->liveIn, g->id)) {
                SbvSetBitInl(g1->id, CB(b)->liveIn);
                if (g2)
                    SbvSetBitInl(g2->id, CB(b)->liveIn);
            }
            if (SbvTestBitInl(CB(b)->liveOut, g->id)) {
                SbvSetBitInl(g1->id, CB(b)->liveOut);
                if (g2)
                    SbvSetBitInl(g2->id, CB(b)->liveOut);
            }
        } else
            SbvClrBitInl(CB(b)->present, g->id);
        SbvClrBitInl(CB(b)->liveIn, g->id);
        SbvClrBitInl(CB(b)->liveOut, g->id);
        for (t = b->first; t != b->end; t = next) {
            TUPLE* l;
            TUPLE* lnext;
            next = t->u.h.next;
            if (!(t->u.h.iflags & 1)) {
                if (t->u.h.kind == TK_SPLITPOINT)
                    SbvClrBitInl(t->u.ins.x20.split, g->id);
                continue;
            }
            if (t != def) {
                for (l = t->u.instr.dst; l; l = l->u.h.next)
                    if (l->u.h.kind == TK_REG && l->u.reg.reg == (SYM*)g) {
                        // another def of g (a move into it): delete it
                        SPLITNODE* s;
                        for (s = (SPLITNODE*)SplitList; s; s = s->next)
                            if (s->tup == t)
                                s->tup = 0;
                        if (g1 && !(g1->fl5 & 4) && GR_TUP14(g1) == t)
                            GR_TUP14(g1) = next;
                        if (g2 && !(g2->fl5 & 4) && GR_TUP14(g2) == t)
                            GR_TUP14(g2) = next;
                        TupUnlinkInl(t);
                        TupFree(t);
                        goto nextt;
                    }
            }
            for (l = t->u.instr.src; l; l = lnext) {
                lnext = l->u.h.next;
                if (l->u.h.kind != TK_REG || l->u.reg.reg != (SYM*)g)
                    continue;
                if (!(l->u.leaf.lflags & 0x20)) {
                    // a whole-register use: t becomes a copy of def with t's destination
                    TUPLE* c = TupCopy(def);
                    TUPLE* cd = c->u.instr.dst;
                    TUPLE* td = t->u.instr.dst;
                    if (GlobMemSym) {
                        int v1 = OpndVolatile(cd);
                        int v2 = OpndVolatile(td);
                        if (v1 || v2)
                            TupReplaceDstVolatile(c, cd, td, 0, 0);
                        else
                            TupReplaceDst(c, cd, td);
                    } else
                        TupReplaceDst(c, cd, td);
                    if (((1 << c->u.instr.dst->u.h.kind) & TK_SYMREF_MASK) && c->u.instr.dst->u.reg.sym->def)
                        SymSetSyDefInl(c->u.instr.dst->u.reg.sym, c);
                    c->u.ins.prev = t->u.ins.prev;
                    t->u.ins.prev = c;
                    c->u.h.next = t;
                    c->u.ins.prev->u.h.next = c;
                    TupUnlinkInl(t);
                    TupFree(t);
                    break;
                }
                CmdDoFoldDef(t, def, l);
            }
        nextt:;
        }
        if (b == g->lastBlk)
            break;
    }
    t14 = GR_TUP14(g1);
    if (g1 && !(g1->fl5 & 4) && t14) {
        TUPLE* t;
        for (t = t14; t; t = t->u.h.next)
            if (t == GR_TUP14(g)) {
                GR_TUP14(g1) = t;
                break;
            }
    }
    if (g2 && !(g2->fl5 & 4) && GR_TUP14(g2)) {
        TUPLE* t;
        for (t = GR_TUP14(g2); t; t = t->u.h.next)
            if (t == GR_TUP14(g)) {
                GR_TUP14(g2) = t;
                break;
            }
    }
    TupUnlinkInl(def);
    TupFree(def);
}

/* ======== part E ======== */
// c2.dll color.obj, part E: 10b19de0 BetterToDefer .. 10b1bbe0 ColCheckForOneInstrLife

#pragma intrinsic(memset)

// SbvFree with SbvFreeList left out of line (as every caller in this part has it)
__forceinline static void SbvFreeE(SBV* v)
{
    SbvFreeList(v);
    *(SBV**)v = rgbvFreeList[v->kind];
    rgbvFreeList[v->kind] = v;
}

// ColGetNewDefList 10b1b260 as inlined into TryToRecalc
__forceinline static DEFLIST* ColGetNewDefListInl(void)
{
    DEFLIST* n = FreeDefListNodes;
    if (n == 0)
        return getmem(7, 8);
    FreeDefListNodes = n->next;
    return n;
}

// SbvSetBit with SbvGetOrAddNode out of line
__forceinline static void SbvSetBitE(unsigned n, SBV* v)
{
    SBVNODE* p = SbvGetOrAddNode(v, n);
    p->bits |= BIT_masks[n & 63];
}

#define REGOF(leaf) ((GLOBREG*)(leaf)->u.reg.reg)   // a TK_REG leaf's register: a GLOBREG or &RegSym[n]
#define LIVEIN_REGS(b) (*(SBV**)&CB(b)->regsIn)     // BLOCK+0x40 is an SBV* of physregs here (see report)

// 10b19de0  Should g's queued def be folded (or g deferred) rather than g coloured now?  g in eax.
int __fastcall BetterToDefer(GLOBREG* g)
{
    TUPLE* def = g->lastDef;
    int single;
    int result;
    SBV* comps = CmdGetComponents(def, &single, 0);
    if (!comps)
        return 0;
    if (single == 1 && !(g->fl5 & 0x20)) {
        SbvFreeE(comps);
        return 0;
    }
    result = ComputeFoldLegalityAndWorth(def, g, comps, 0);
    if (result) {
        if (single) {
            DoFoldDef(0, def, g);
            ColRemoveGlobregFromHashTable(g, 1);
        } else {
            // defer g just below the lowest-priority component; give up if a component is not worth a register
            int prio = ColGetGlobreg(SbvNext(comps))->prio;
            unsigned id;
            while ((id = SbvNext(0)) != -1) {
                GLOBREG* c = ColGetGlobreg(id);
                if (c->benefit <= 0) {
                    result = 0;
                    goto done;
                }
                if (c->prio < prio)
                    prio = c->prio;
            }
            g->prio = prio - 1;
            g->next = 0;
            g->u18.prev = 0;
        }
    }
done:
    SbvFreeE(comps);
    return result;
}

// 10b19ed0  Fold a split globreg's def into its uses when that is worth more than a reload.  g on the stack.
int __fastcall FoldAwaySplitGlobreg(GLOBREG* g)
{
    TUPLE* def = g->lastDef;
    int single;
    int cost;
    int r;
    SBV* comps = CmdGetComponents(def, &single, 0);
    if (!comps)
        return 0;
    if (!single) {
        int n = 0;
        TUPLE* s;
        for (s = def->u.instr.src; s; s = s->u.h.next) {
            if (s->u.h.kind == TK_REG && REGOF(s)->color == 0) {
                if (REGOF(s)->fl5 & 0x80)
                    return 0;
                n++;
            }
        }
        if (n > 1) {
            SbvFreeE(comps);
            return 0;
        }
    }
    if (Speed)
        cost = 2;
    else {
        u8 k = g->sym->kind;
        if (k == SK_TMP || k == SK_AUTO || k == SK_PARAM || k == SK_TA)
            cost = regAvail[6] + 3;     // frame access: [ebp+d8] when ebp is free
        else
            cost = 6;
    }
    cost += CmdLoadCost(g->sym);
    if (ComputeFoldLegalityAndWorth(def, g, comps, cost)) {
        DoFoldDef(0, def, g);
        ColRemoveGlobregFromHashTable(g, 1);
        r = 1;
    } else
        r = 0;
    SbvFreeE(comps);
    return r;
}

// 10b19fe0  Walking back from `from` to `to`, is part of sym (or memory aliasing it) written while g still holds
// the value?  from in eax, sym in ebx, to and g on the stack.
int __fastcall ComponentKilled(TUPLE* from, SYM* sym, TUPLE* to, GLOBREG* g)
{
    int live = 1;
    SYM* base;
    TUPLE* t;
    TUPLE* d;
    if (to == from)
        return 0;
    base = sym->base;
    for (t = from->u.ins.prev; t != to; t = t->u.ins.prev) {
        if (t->u.h.iflags & 1) {
            if (live) {
                for (d = t->u.instr.dst; d; d = d->u.h.next) {
                    switch (d->u.h.kind) {
                    case TK_REG:
                        if (REGOF(d) == g) {
                            live = 0;
                            break;
                        }
                        // fall through: the pseudo's own symbol
                    case TK_SYM: {
                        SYM* s = d->u.sym.u.sym;
                        if (base == s->base
                            && (sym == s
                                || (sym->offset < s->offset + s->size && s->offset < sym->offset + sym->size)))
                            return 1;
                        break;
                    }
                    case TK_INDIR:
                        if (ItfIsMemberOfPas(base, d->u.mem.pas))
                            return 1;
                        break;
                    case TK_SYMSET:
                        if (d->u.h.kind == TK_SYMSET && (d->u.leaf.lflags & 0x40)
                            && TupHasVolatileSrc(t) - TupHasVolatileDst(t) == -1)
                            break;
                        if (ItfIsMemberOfPas(base, d->u.set.value))
                            return 1;
                        break;
                    }
                }
            } else {
                for (d = t->u.instr.src; d; d = d->u.h.next)
                    if (d->u.h.kind == TK_REG && REGOF(d) == g)
                        live = 1;
            }
        } else if (t->u.h.kind == TK_BLOCK && t->u.ins.x20.bb)
            live = (u8)SbvTestBit(CB(t->u.ins.x20.bb->n.prev)->liveOut, g->id);
    }
    return 0;
}

// Free a whole DEFLIST onto FreeDefListNodes
__forceinline static void FreeDefListE(DEFLIST* l)
{
    DEFLIST* p = l;
    while (p->next)
        p = p->next;
    p->next = FreeDefListNodes;
    FreeDefListNodes = l;
}

// TupAlloc(TK_ICONST) as LTCG inlined it: 32-byte free list, then the 36-byte one, then getmem (zeroed)
__forceinline static TUPLE* TupAllocIconstE(void)
{
    TUPLE* p = TupSizeFreeList[32];
    if (p)
        TupSizeFreeList[32] = p->u.h.next;
    else {
        p = TupSizeFreeList[36];
        if (!p)
            return (TUPLE*)getmem(0, 32);
        TupSizeFreeList[36] = p->u.h.next;
    }
    memset(p, 0, 32);
    return p;
}

#define BF_SPLIT_NOT_AVAIL 0x00100000   // BLOCK.n.flags, TryToRecalc scratch: g's value reaches the block top
#define BF_OUT             0x00200000   //   g's value is available at the block's end
#define BF_REF             0x00400000   //   the block references g
#define BF_SPLIT           0x00800000   //   the block has a split point for g

// 10b1a180  Replace the reloads of a cheap single def by recomputations at each use that the def no longer
// reaches (rematerialisation).  g on the stack.
// Give up: release the source set and the collected uses (repeated inline at every exit, as in the original)
#define GIVE_UP                         \
    if (srcRegs)                        \
        SbvFreeInl(srcRegs);            \
    if (uses)                           \
        FreeDefListE(uses);             \
    return

void __fastcall TryToRecalc(GLOBREG* g)
{
    TUPLE* def = g->lastDef;
    TUPLE* t;
    TUPLE* s;
    int defDepth;
    SBV* srcRegs = 0;           // globregs the def reads
    int nUncoloured = 0;
    TUPLE* memSrc = 0;          // the def's memory operand
    int addrUncoloured = 0;     // the memory operand's address uses an uncoloured globreg
    DEFLIST* uses;              // uses to recompute before
    BLOCK* extendBlk;           // block whose live-in set must take the def's source globreg
    BLOCK* b;
    int changed;

    for (t = def; t->u.h.kind != TK_BLOCK || !t->u.ins.x20.bb; t = t->u.ins.prev)
        ;
    defDepth = t->u.ins.x20.bb->f17e;
    for (s = def->u.instr.src; s; s = s->u.h.next) {
        if (s->u.h.kind == TK_REG) {
            if (s->u.reg.sym->kind != SK_COMPLEX) {
                if (!srcRegs)
                    srcRegs = SbvCreateInl(8);
                SbvSetBitE(REGOF(s)->id, srcRegs);
                if (REGOF(s)->color == 0) {
                    if (REGOF(s)->fl5 & 0x80) {
                        if (srcRegs)
                            SbvFreeE(srcRegs);
                        return;
                    }
                    nUncoloured++;
                }
            }
        } else if (s->u.h.kind == TK_SYM || s->u.h.kind == TK_INDIR) {
            if (s->u.h.kind == TK_INDIR) {
                if (s->u.mem.base && REGOF(s->u.mem.base)->kind == SK_GR && REGOF(s->u.mem.base)->color == 0)
                    addrUncoloured = 1;
                if (s->u.mem.index && REGOF(s->u.mem.index)->kind == SK_GR && REGOF(s->u.mem.index)->color == 0)
                    addrUncoloured = 1;
            }
            memSrc = s;
        }
    }
    if (nUncoloured > 1) {
        if (srcRegs)
            SbvFreeE(srcRegs);
        return;
    }

    // Mark the blocks where g's value is still available at the end (BF_OUT) and propagate forward.
    b = g->firstBlk;
    if (b != g->lastBlk) {
        for (;;) {
            b->n.flags &= ~(BF_SPLIT | BF_REF | BF_SPLIT_NOT_AVAIL);
            for (t = b->first; t != b->end; t = t->u.h.next) {
                if (!(t->u.h.iflags & 1)) {
                    if (t->u.h.kind == TK_SPLITPOINT && SbvTestBitInl(t->u.ins.x20.split, g->id))
                        b->n.flags = (b->n.flags & ~BF_REF) | BF_SPLIT;
                } else {
                    u32 ref = b->n.flags & BF_REF;
                    if (!ref)
                        for (s = t->u.instr.dst; s; s = s->u.h.next)
                            if (s->u.h.kind == TK_REG && REGOF(s) == g)
                                goto refd;
                    if (!ref)
                        for (s = t->u.instr.src; s; s = s->u.h.next)
                            if (s->u.h.kind == TK_REG && REGOF(s) == g)
                                goto refd;
                    continue;
                refd:
                    b->n.flags |= BF_REF;
                }
            }
            if (b->n.flags & BF_REF)
                b->n.flags |= BF_OUT;
            else
                b->n.flags &= ~BF_OUT;
            if (b == g->lastBlk)
                break;
            b = (BLOCK*)b->n.next;
        }
        do {
            changed = 0;
            for (b = (BLOCK*)g->firstBlk->n.next; ; b = (BLOCK*)b->n.next) {
                u32 f = b->n.flags;
                if (!(f & BF_SPLIT_NOT_AVAIL)) {
                    GREDGE* e;
                    for (e = b->n.preds; e; e = e->next_pred)
                        if (!(e->src->flags & BF_OUT))
                            goto next;
                    b->n.flags = f | BF_SPLIT_NOT_AVAIL;
                    if (!(f & BF_SPLIT)) {
                        b->n.flags = f | BF_SPLIT_NOT_AVAIL | BF_OUT;
                        changed = 1;
                    }
                }
            next:
                if (b == g->lastBlk)
                    break;
            }
        } while (changed);
    } else
        b->n.flags &= ~BF_SPLIT_NOT_AVAIL;

    // Walk the range: collect the uses not reached by g's value; give up when recomputing would be wrong.
    b = g->firstBlk;
    uses = 0;
    extendBlk = 0;
    for (;;) {
        int avail = b->n.flags & BF_SPLIT_NOT_AVAIL;
        int live = SbvTestBitCInl(CB(b)->liveIn, g->id);
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1)) {
                if (t->u.h.kind == TK_SPLITPOINT && SbvTestBitInl(t->u.ins.x20.split, g->id))
                    avail = 0;
                continue;
            }
            if (!avail) {
                for (s = t->u.instr.dst; s; s = s->u.h.next)
                    if (s->u.h.kind == TK_REG && REGOF(s) == g) {
                        avail = 1;
                        live = 1;
                        goto nextt;
                    }
                for (s = t->u.instr.src; s; s = s->u.h.next) {
                    DEFLIST* u;
                    if (s->u.h.kind != TK_REG || REGOF(s) != g)
                        continue;
                    if (addrUncoloured && Speed && b->f17e > defDepth)
                        { GIVE_UP; }
                    if (srcRegs && SbvTestBitInl(CB(b)->liveIn, g->id)) {
                        // the def's sources must still be live here, or be the one value t itself copies
                        SBV* dead = SbvCreateInl(srcRegs->kind);
                        SbvCopy(srcRegs, dead);
                        SbvMinus(CB(b)->liveIn, dead);
                        if (dead->head) {
                            TUPLE* d;
                            if (extendBlk || t != b->first->u.h.next || b->n.preds->next_pred
                                || !SbvAnyCommon(CB(b->n.preds->src)->liveOut, srcRegs) || SbvCount(srcRegs) != 1
                                || !(d = t->u.instr.dst) || d->u.h.kind != TK_REG || REGOF(d)->kind != SK_GR
                                || !SbvTestBitInl(srcRegs, REGOF(d)->id)) {
                                SbvFreeInl(dead);
                                { GIVE_UP; }
                            }
                            extendBlk = b;
                            SbvFreeListInl(dead);
                        }
                        *(SBV**)dead = rgbvFreeList[dead->kind];
                        rgbvFreeList[dead->kind] = dead;
                    }
                    u = ColGetNewDefListInl();
                    u->tup = t;
                    u->next = uses;
                    uses = u;
                    if (!(s->u.leaf.lflags2 & 0x10))
                        avail = 1;
                    else
                        live = 0;
                }
            }
            if (live) {
                TUPLE* d;
                if (srcRegs)
                    for (d = t->u.instr.dst; d; d = d->u.h.next)
                        if (d->u.h.kind == TK_REG && REGOF(d)->kind == SK_GR && SbvTestBitInl(srcRegs, REGOF(d)->id))
                            { GIVE_UP; }
                if (memSrc)
                    for (d = t->u.instr.dst; d; d = d->u.h.next)
                        if (ItfPartialInterf(d, memSrc))
                            { GIVE_UP; }
                for (s = t->u.instr.src; s; s = s->u.h.next)
                    if (s->u.h.kind == TK_REG && REGOF(s) == g && (s->u.leaf.lflags2 & 0x10)) {
                        avail = 0;
                        live = 0;
                    }
            }
        nextt:;
        }
        if (b == g->lastBlk)
            break;
        b = (BLOCK*)b->n.next;
    }

    if (!uses) {
        if (srcRegs)
            SbvFreeInl(srcRegs);
        return;
    }
    if (srcRegs) {
        // no source of the def may be redefined between a use's block top and the use
        DEFLIST* u;
        for (u = uses; u; u = u->next) {
            for (t = u->tup->u.ins.prev; t->u.h.kind != TK_BLOCK; t = t->u.ins.prev) {
                TUPLE* d;
                if (!(t->u.h.iflags & 1))
                    continue;
                for (d = t->u.instr.dst; d; d = d->u.h.next) {
                    if (d->u.h.kind == TK_REG) {
                        if (REGOF(d)->kind == SK_GR && (d->u.leaf.lflags2 & 0x10) && SbvTestBitInl(srcRegs, REGOF(d)->id))
                            { GIVE_UP; }
                    } else if (d->u.h.kind == TK_SYM && d->u.leaf.stack_bias
                               && SbvTestBitInl(srcRegs, d->u.leaf.stack_bias))   // +0x10: the value's globreg id [I]
                        { GIVE_UP; }
                }
            }
        }
        SbvFreeInl(srcRegs);
    }
    {
        DEFLIST* u;
        for (u = uses; u; u = u->next) {
            TUPLE* c = TupCopy(def);
            TUPLE* at;
            *(u8*)&c->u.ins.seqno = 0;
            c->u.ins.line = u->tup->u.ins.line;
            for (s = c->u.instr.src; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG && s->u.reg.sym->kind == SK_COMPLEX) {
                    // a constant pseudo: substitute its value
                    TUPLE* leaf = s->u.reg.sym->u28.leaf;
                    TUPLE* n;
                    if (leaf->u.h.kind == TK_ICONST) {
                        TY ty = s->u.h.type;
                        int shift = (8 - (ty & 0xfff)) * 8;
                        n = TupAllocIconstE();
                        n->u.h.type = ty;
                        n->u.h.kind = TK_ICONST;
                        n->u.h.opcode = OPICONST;
                        if ((ty & 0xf000) == 0x2000)
                            n->u.icon.value = (i64)(~(unsigned __int64)0 >> shift) & leaf->u.icon.value;
                        else
                            n->u.icon.value = (leaf->u.icon.value << shift) >> shift;
                    } else
                        n = TupCopy(leaf);
                    s = TupReplaceSrc(c, s, n);
                }
            }
            at = u->tup;
            c->u.ins.prev = at->u.ins.prev;
            at->u.ins.prev = c;
            c->u.h.next = at;
            c->u.ins.prev->u.h.next = c;
            for (t = u->tup; t->u.h.kind != TK_BLOCK || !t->u.ins.x20.bb; t = t->u.ins.prev)
                ;
            t->u.ins.x20.bb->n.flags |= 0x40000;
        }
    }
    FreeDefListE(uses);
    g->fl5 |= 0x10;
    if (extendBlk) {
        GLOBREG* r;
        for (s = def->u.instr.src; s; s = s->u.h.next)
            if (s->u.h.kind == TK_REG && REGOF(s)->kind == SK_GR && s->u.reg.sym->kind != SK_COMPLEX)
                break;
        r = REGOF(s);
        SbvSetBitInl(r->id, CB(extendBlk)->liveIn);
        if (r->color)
            SbvSetBitInl(r->color->key, LIVEIN_REGS(extendBlk));
        for (s = extendBlk->first->u.h.next->u.instr.src; s; s = s->u.h.next)
            if (s->u.h.kind == TK_REG && REGOF(s) == r) {
                s->u.leaf.lflags2 |= 0x10;
                return;
            }
    }
    return;
}
#undef GIVE_UP

// 10b1b1b0  Can def be recomputed at its uses instead of kept in a register?  def in edi.
int __fastcall CanRecalc(TUPLE* def)
{
    TUPLE* d;
    TUPLE* s;
    if (def->u.h.opcode == 0x295)       // OPENTERLOAD
        return 0;
    if (!(def->u.ins.seqno & 2)) {
        d = def->u.instr.dst;
        if (d->u.h.next)
            return 0;
        if (TupQuerySideEffectHelper(d, 0))
            return 0;
        if (d->u.h.kind == TK_SYM && (d->u.sym.u.sym->fl6 & 1))
            return 0;
        for (s = def->u.instr.src; s; s = s->u.h.next) {
            if (TupQuerySideEffectHelper(s, 1))
                return 0;
            if (s->u.h.kind == TK_REG
                && (REGOF(s)->kind != SK_GR || (s->u.leaf.lflags2 & 0x10) || (REGOF(s)->fl5 & 0x10)))
                return 0;
        }
        return 1;
    }
    return 0;
}

// 10b1b230  Does t read a physical register (not a globreg)?  t in eax.
int __fastcall UsesNonGlobregRegs(TUPLE* t)
{
    TUPLE* s;
    for (s = t->u.instr.src; s; s = s->u.h.next)
        if (s->u.h.kind == TK_REG && REGOF(s)->kind != SK_GR)
            return 1;
    return 0;
}

// 10b1b260
DEFLIST* __fastcall ColGetNewDefList(void)
{
    DEFLIST* n = FreeDefListNodes;
    if (n == 0)
        return getmem(7, 8);
    FreeDefListNodes = n->next;
    return n;
}

// 10b1b280  Replace g's marked enter-loads by split points at the tops of the successors it is live into.
void __fastcall ForceNoAirlocks(GLOBREG* g)
{
    BLOCK* b;
    for (b = g->firstBlk; ; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        TUPLE* next;
        for (t = b->first; t != b->end; t = next) {
            next = t->u.h.next;
            if (t->u.h.opcode == 0x295 && REGOF(t->u.instr.dst) == g && (t->u.instr.dst->u.leaf.lflags2 & 0x80)) {
                GREDGE* e;
                for (e = b->n.succs; e; e = e->next_succ) {
                    BLOCK* s = (BLOCK*)e->dst;
                    if (SbvTestBitInl(CB(s)->liveIn, g->id)) {
                        TUPLE* at = s->first;
                        if (at->u.h.next->u.h.kind == TK_LABEL)
                            at = at->u.h.next;
                        ColMakeSplitPointOne(g->id, at);
                        e->dst->flags |= 0x40000;
                        t->u.ins.prev->u.h.next = t->u.h.next;
                        t->u.h.next->u.ins.prev = t->u.ins.prev;
                        TupFree(t);
                    }
                }
            }
        }
        if (b == g->lastBlk)
            break;
    }
}

// 10b1b3b0  Put a split point at the top of every block of g's range that g is live into.
void __fastcall ForceSingleBlockLives(GLOBREG* g)
{
    BLOCK* b;
    for (b = g->firstBlk; ; b = (BLOCK*)b->n.next) {
        if (SbvTestBitInl(CB(b)->liveIn, g->id)) {
            TUPLE* at = b->first;
            TUPLE* nx = at->u.h.next;
            if (nx->u.h.kind == TK_LABEL)
                at = nx;
            ColMakeSplitPointOne(g->id, at);
            b->n.flags |= 0x40000;
        }
        if (b == g->lastBlk)
            break;
    }
}

// 10b1b430  Pin a deferred globreg to its most-preferred available register (regalloc.md 4.4).
int __fastcall RestrictToReg(GLOBREG* g)
{
    if (CmdLoadCost(g->sym) + g->benefit > 0) {
        PREF* p = g->prefs;
        SYM* best = 0;
        int bestCount = 0;
        if (p) {
            do {
                SYM* r = p->reg;
                if (SbvTestBitInl(g->avail, r->key) && (!best || p->count > bestCount)) {
                    best = r;
                    bestCount = p->count;
                }
                p = p->next;
            } while (p);
            if (best) {
                TUPLE* d;
                // a 3-reference web whose def is a machine instruction with dope 0x40 and a plain dst stays
                if (g->nrefs == 3 && (d = g->lastDef) != 0 && d->u.h.opcode > 0 && d->u.h.opcode < OP_MACH_LAST
                    && (Opcode_dope[d->u.h.opcode] & 0x40) && d->u.instr.dst->u.leaf.stack_bias == 0)
                    return 0;
                SbvFreeList(g->avail);
                SbvSetBitE(best->key, g->avail);
                g->benefit = 1;
                return 1;
            }
        }
    }
    return 0;
}

// 10b1b550  Is folding def into the uses up to `end` worth more than the reload it saves?
int __fastcall IsFoldWorthIt(GLOBREG* g, TUPLE* def, TUPLE* end)
{
    int cost;
    TUPLE* mem;
    int n = 0;
    int benefit = 0;
    TUPLE* t = def;
    do {
        t = t->u.h.next;
        if (t->u.h.iflags & 1) {
            TUPLE* s;
            if (++n > 10)
                return 1;
            for (s = t->u.instr.src; s; s = s->u.h.next) {
                if (s->u.h.kind == TK_REG && REGOF(s) == g) {
                    TUPLE* r;
                    for (r = s->u.h.next; r; r = r->u.h.next)
                        if (r->u.h.kind == TK_REG && REGOF(r) == g)
                            goto next;
                    benefit += CmdNoFoldBenefit(def, TupFindMemRef(t, s, &mem));
                }
            next:;
            }
        }
    } while (t != end);
    if (Speed)
        return 1 >= benefit;
    {
        TUPLE* src = def->u.instr.src;
        if (src->u.h.opcode == OPLOCALSCALED)
            cost = 3;
        else {
            if (src->u.mem.sym == 0 && src->u.mem.disp >= -128 && src->u.mem.disp <= 127)
                cost = src->u.mem.disp ? 3 : 2;
            else
                cost = 6;
            if (src->u.mem.index)
                cost++;
        }
    }
    return cost >= benefit;
}

#define LOOP_VARS(l)  (*(SBV**)((char*)(l) + 0x38))      // variables referenced in the loop, by index
#define SYM_VARIDX(s) (**(u32**)((char*)(s) + 0x34))     // the variable's index (SYM+0x34 -> index)

// 10b1b660  Move the exit save `save` of g (variable sym) out of `loop` to the loop's exits, adding airlock
// blocks where an exit edge enters a join.  All arguments on the stack.
int __fastcall HoistOutOfLoop(LOOP* loop, TUPLE* save, SYM* sym, FUNC* f)
{
    GLOBREG* g = REGOF(save->u.instr.src);
    LOOP* l;
    LOOPEXIT* x;
    for (l = loop->parent; l; l = l->parent) {
        if (SbvTestBitInl(LOOP_VARS(l), SYM_VARIDX(sym)))
            break;
        loop = l;
    }
    for (x = LOOP_EXITS(loop); x; x = x->next)
        if (!SbvTestBitInl(CB(x->block)->liveOut, g->id))
            return 0;
    for (x = LOOP_EXITS(loop); x; x = x->next) {
        BLOCK* b = x->block;
        ARC* a;
        ARC* next;
        for (a = (ARC*)b->n.succs; a; a = next) {
            BLOCK* d = (BLOCK*)a->e.dst;
            TUPLE* t;
            TUPLE* c;
            next = (ARC*)a->e.next_succ;
            if (d->loop == loop)
                continue;
            if (d->n.preds->next_pred) {
                BLOCK* nb = FgInsertAirlockBlock(a, f, b, d);
                SBV* v = SbvCreateInl(LIVEIN_REGS(d)->kind);
                SbvCopy(LIVEIN_REGS(d), v);
                LIVEIN_REGS(nb) = v;
                v = SbvCreateInl(LIVEIN_REGS(d)->kind);
                SbvCopy(LIVEIN_REGS(d), v);
                *(SBV**)&CB(nb)->regsOut = v;
                nb->f17e = d->f17e;
                nb->loop = d->loop;
                d = nb;
            }
            for (t = d->first; t != d->end; t = t->u.h.next)
                if (t->u.h.opcode == 0x296 && t->u.instr.dst->u.sym.u.sym == sym && REGOF(t->u.instr.src) == g)
                    goto nextarc;
            t = d->first;
            while (!(t->u.h.iflags & 1) && t->u.h.kind != TK_EXIT && t != d->end)
                t = t->u.h.next;
            c = TupCopy(save);
            c->u.ins.prev = t->u.ins.prev;
            t->u.ins.prev = c;
            c->u.h.next = t;
            c->u.ins.prev->u.h.next = c;
            SbvSetBitInl(g->color->key, LIVEIN_REGS(d));
        nextarc:;
        }
    }
    return 1;
}

// 10b1b920  Can `pseudo`, the copy source of t, take physical register reg along its whole chain of copies?
int __fastcall CanColorPseudoreg(TUPLE* t, GLOBREG* pseudo, SYM* reg)
{
    TUPLE* l;
    TUPLE* src;
    TUPLE* def;
    TUPLE* i;
    unsigned sz;
    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if (l->u.h.kind == TK_REG && REGOF(l) == pseudo)
            return 0;
    src = t->u.instr.src;
    def = src->u.reg.sym->def;
    sz = def->u.h.type & 0xfff;
    if (sz == 1 && reg->key > 4)        // a byte value needs al..bl
        return 0;
    for (l = def->u.instr.src; l && !(l->u.h.kind == TK_REG && REGOF(l) == pseudo); l = l->u.h.next)
        ;
    while (l) {
        unsigned lsz = l->u.h.type & 0xfff;
        if (lsz == 1 && reg->key > 4)
            return 0;
        if (sz != lsz)
            return 0;
        def = l->u.reg.sym->def;
        sz = def->u.h.type & 0xfff;
        if (sz == 1 && reg->key > 4)
            return 0;
        for (l = def->u.instr.src; l && !(l->u.h.kind == TK_REG && REGOF(l) == pseudo); l = l->u.h.next)
            ;
    }
    // reg must not be touched between the first def of the chain and t
    for (i = def->u.h.next; i != t; i = i->u.h.next) {
        if (!(i->u.h.iflags & 1))
            continue;
        for (l = i->u.instr.src; l; l = l->u.h.next)
            if (l->u.h.kind == TK_REG && l->u.reg.reg->base == reg)
                return 0;
        for (l = i->u.instr.dst; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_REG) {
                if (l->u.reg.reg->base == reg)
                    return 0;
            } else if (l->u.h.kind == TK_REGSET && SbvTestBitInl((SBV*)l->u.set.value, reg->key))
                return 0;
        }
    }
    // rewrite every copy of the chain to the sub-register of reg of the right size and offset
    for (l = src; l; ) {
        SYM* s = l->u.reg.sym;
        SYM* r;
        int off = s->offset < 4 ? s->offset : 0;
        for (r = reg->base; (l->u.h.type & 0xfff) * 8 != r->size || off * 8 != r->offset; r = r->equivNext)
            ;
        l->u.reg.reg = r;
        def = s->def;
        for (l = def->u.instr.dst; l && !(l->u.h.kind == TK_REG && REGOF(l) == pseudo); l = l->u.h.next)
            ;
        s = l->u.reg.sym;
        off = s->offset < 4 ? s->offset : 0;
        for (r = reg->base; (l->u.h.type & 0xfff) * 8 != r->size || off * 8 != r->offset; r = r->equivNext)
            ;
        l->u.reg.reg = r;
        for (l = def->u.instr.src; l && !(l->u.h.kind == TK_REG && REGOF(l) == pseudo); l = l->u.h.next)
            ;
    }
    return 1;
}

// 10b1bb90  Is no other enregisterable symbol overlapping s in its equivalence class?  s in edi.
int __fastcall NoOverlappingEnregisterableSyms(SYM* s)
{
    SYM* o;
    for (o = s->base; o; o = o->equivNext) {
        if (o != s && o->offset < s->offset + s->size && s->offset < o->offset + o->size
            && TyAttrTab[TyGetIndex(o->ty)][0])
            return 0;
    }
    return 1;
}

// 10b1bbe0  If all of g's references are in one instruction (enter-loads and exit-saves aside), return it.
TUPLE* __fastcall ColCheckForOneInstrLife(GLOBREG* g)
{
    TUPLE* found = 0;
    int n = g->nrefs;
    TUPLE* t = g->firstBlk->first;
    while (n > 0) {
        if (t->u.h.iflags & 1) {
            int pass;
            for (pass = 0; pass < 2; pass++) {
                TUPLE* l;
                for (l = pass == 0 ? t->u.instr.dst : t->u.instr.src; l; l = l->u.h.next) {
                    if (l->u.h.kind == TK_REG && REGOF(l) == g && t->u.h.opcode != 0x295 && t->u.h.opcode != 0x296) {
                        n--;
                        if (found != t) {
                            if (found)
                                return 0;
                            found = t;
                        }
                    }
                }
            }
        }
        t = t->u.h.next;
    }
    return found;
}
