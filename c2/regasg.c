// c2.dll regasg.obj (F:\SP\vctools\compiler\utc\src\P2\regasg.c): the scratch-register pass. After Color has placed
// the long-lived variables, every short-lived expression temporary (tmpreg, SYM kind SK_TMP) gets a physical
// register here, one instruction at a time (RegSimpleAssignBody), from conflict sets built beforehand
// (RegBuildConflict / RegBuildGlobalConflict). When nothing is free RegSpill stores a register to a stack temp and
// reloads it. Spec: docs/c2/regalloc.md section 6.
// First draft (see regasg.md): functions in original address order, each with its VA. Prototypes follow c2sigs; the
// register conventions c2 gave them are noted where read.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996)
#define ICE_FILE C2_SRCDIR L"regasg.c"

// ---- regalloc.h: data of regasg.obj (VAs read at the uses) ----

// il.h: SYM+0x30 / +0x38 for the register allocator (SYM.hshIndirNext / the +0x38 union)
#define SYM_PREF(s)     (*(SYM**)&(s)->hshIndirNext)        // 0x30 tmpreg: the preferred physical register (0 = none)
#define SYM_COST(s)     (*(int*)((char*)(s) + 0x38))        // 0x38 spill/load cost; 0x1000000 = never worth it
// il.h: leaf flag bytes
#define LFL(l)          ((l)->u.leaf.lflags)                // 0x20 = address component
#define LFL2(l)         ((l)->u.leaf.lflags2)               // 0x10 = last use of the register (set by the conflict builder)
#define RA_LASTUSE      0x10
// il.h: INSTRHDR.iflags bit 0 = the tuple is an instruction
#define IS_INSTR(t)     ((t)->u.h.iflags & 1)
#define SYM_BYTEREG     0x80                                // SYM.fl5: a byte-sized tmpreg (needs esi/edi/ebp excluded)

// FBV bit clear / free as c2 inlined them (bitvect.h has only the Sbv inline copies)
__forceinline static void FbvClrBitInl(FBV* v, unsigned n)
{
    v->bits[n >> 6] &= BIT_clear_masks[n & 63];
}
__forceinline static void FbvFreeInl(FBV* v)
{
    *(SBV**)v = rgbvFreeList[v->kind];
    rgbvFreeList[v->kind] = (SBV*)v;
}

// the copy opcodes the preference rule looks through (mov and its sized/sse/x87 forms)
#define IS_COPYOP(op) ((op) == 1 || (op) == 0x11f || (op) == 0x1fd || (op) == 0x17f || (op) == 0x181 || \
                       (op) == 0x125 || (op) == 0x189)

// the sub-register SYM of RegSym[r] that has `size` bytes at byte offset `off` (leaf.sym->offset: 0..3 within a
// 32-bit register, anything above 3 means 0); the chain is RegSym[r].base then equivNext (SymMakeEquiv entries)
static SYM* RegAlias(SYM* reg, TY ty, int off)
{
    SYM* s;
    int o = (off >= 4) ? 0 : off;
    for (s = reg->base; TY_SIZE(ty) * 8 != s->size || o * 8 != s->offset; s = s->equivNext)
        ;
    return s;
}

// TupAlloc(kind) as LTCG inlined it for the 32-byte leaf kinds (TK_REG/TK_SYM) in RegSpill.
__forceinline static TUPLE* TupAlloc32Inl(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[0x20];
    if (t) {
        TupSizeFreeList[0x20] = t->u.h.next;
    } else if ((t = TupSizeFreeList[0x24]) != 0) {
        TupSizeFreeList[0x24] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, 0x20);
        goto made;
    }
    memset(t, 0, 0x20);
made:
    t->u.h.kind = kind;
    return t;
}

// SbvNextEx continuation as c2 inlined it after the first out-of-line call (hash.c's copy).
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
    if (lo == 0) {
        lo = (unsigned)(it->bits >> 32);
        add = 32;
    } else {
        add = 0;
    }
    if (!_BitScanForward(&i, lo))
        return (unsigned)-1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}

// 10bda210 regs: f stack
// Gives every tmpreg of the function a register: reset the maps, build the conflict sets, then walk the tuples.
void __fastcall RegSimpleAssignBody(FUNC* f)
{
    TUPLE* t;
    unsigned i;
    int sz;

    memset(RegMap, 0, 0x170);
    sz = 8;
    for (i = 1; i < 0x5c; i++)
        BvConflicts[i] = SbvCreateInl(sz);
    if (NoColoring) {
        regAvail[1] = 1;
        regAvail[2] = 1;
        regAvail[3] = 1;
        regAvail[4] = 1;
        regAvail[6] = 1;
        regAvail[7] = 1;
        regAvail[8] = 1;
        regAvail[5] = 0;
        if (MdmWillUseEbxConservative(f))
            regAvail[4] = 0;
        if ((f->flags & FUNCF_MUSTALIGN) || !(f->flags & 0x40))
            regAvail[6] = 0;
    }
    if (regAvail[4] == 0) {
        IntPhysRegs[5] = 0;                 // ebx and ebp are cut off
        IntPhysRegs[6] = 0;
    } else {
        IntPhysRegs[5] = 4;
        IntPhysRegs[6] = 6;
        if (regAvail[6] == 0)
            IntPhysRegs[6] = 0;
    }
    if (!Globopt_flag || FWvmSafe || NoColoring)
        RegBuildConflict(f);
    else {
        RegBuildGlobalConflict(f);
        if (!(Module->flags44c & MODFLAG_MAPX87))
            FpEliminateFxch(f);
    }
    NextIntPos = IntPhysRegs;
    if (Module->flags44c & MODFLAG_MAPX87)
        NextGFXPos = GFXPhysRegs;
    NextMMXPos = MMXPhysRegs;
    NextXMMXPos = XMMXPhysRegs;
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!IS_INSTR(t)) {
            if (t->u.h.kind == TK_BLOCK) {
                if (Globopt_flag && !FWvmSafe && !NoColoring)
                    RegResetRegMap(t);
            } else if (EnC_build && t->u.h.opcode == 0x303) {
                NextIntPos = CmdGetStartPos(0x1004);
                NextMMXPos = CmdGetStartPos(0xc008);
                NextXMMXPos = CmdGetStartPos(0xd010);
            }
        } else {
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            RegAssignSrcs(t);
            RegAssignDsts(t);
        }
    }
    if (Globopt_flag && !FWvmSafe && !NoColoring)
        CmdPostspill(f);
    freememInl(8);
}

// 10bda4a0 regs: t eax
// Replaces the tmpreg source operands of one instruction by the register RegMap shows for them; at a last use
// (the flag the conflict builder set) the register is freed, so the instruction's own destination may reuse it.
void __fastcall RegAssignSrcs(TUPLE* t)
{
    TUPLE* l;

    for (l = t->u.instr.src; l; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG) {
            SYM* reg = l->u.reg.reg;
            if (reg->kind == SK_REG) {
                // already a physical register (a variable Color placed): free it at its last use
                if (l->u.reg.sym->kind != SK_REG) {
                    unsigned key = reg->base->key;
                    if (key < 0x5c &&
                        ((Module->flags44c & MODFLAG_MAPX87) || TY_CLASS(l->u.h.type) != 5) && (LFL2(l) & RA_LASTUSE))
                        RegMap[key] = 0;
                }
            } else {
                // a tmpreg: find the register RegMap gives it
                unsigned long* p = CmdGetStartPos(reg->ty);
                unsigned r = *p;
                SYM* rs;
                while (r != 0) {
                    p++;
                    if (RegMap[r] == reg)
                        goto foundr;
                    r = *p;
                }
                rs = &RegSym[0];
                goto aliasr;
foundr:
                rs = &RegSym[r];
aliasr:
                l->u.reg.reg = RegAlias(rs, l->u.h.type, l->u.reg.sym->offset);
                if (LFL2(l) & RA_LASTUSE)
                    RegMap[rs->key] = 0;
            }
        }
    }
}

// 10bda5c0 regs: t stack
// Destination operands of one instruction: a variable's register becomes busy (a tmpreg sitting there is moved by
// RegFixConflict), a tmpreg not yet in RegMap gets one pick (RegAssign), a kill set (kind 0xb, a call's clobbered
// registers) moves every tmpreg that sits in one of them.
void __fastcall RegAssignDsts(TUPLE* t)
{
    TUPLE* l;

    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG) {
            SYM* reg = l->u.reg.reg;
            if (reg->kind == SK_REG) {
                SYM* base = reg->base;
                unsigned key = base->key;
                if (key < 0x5c && ((Module->flags44c & MODFLAG_MAPX87) || TY_CLASS(l->u.h.type) != 5)) {
                    if (RegMap[key] != 0 && RegMap[key]->kind == SK_TMP)
                        RegFixConflict(t, key);
                    if (l->u.reg.sym->kind != SK_REG)
                        RegMap[key] = base;
                }
            } else {
                unsigned long* p = CmdGetStartPos(reg->ty);
                unsigned r = *p;
                SYM* rs;
                while (r != 0) {
                    p++;
                    if (RegMap[r] == reg)
                        break;
                    r = *p;
                }
                rs = &RegSym[r];
                if (rs == &RegSym[0])
                    rs = RegAssign(l, t);
                l->u.reg.reg = RegAlias(rs, l->u.h.type, l->u.reg.sym->offset);
            }
        } else if (l->u.h.kind == TK_REGSET) {
            SBVITER it;
            unsigned r;
            for (r = SbvNextEx((SBV*)l->u.set.value, &it); r != (unsigned)-1; r = SbvNextExInl(&it)) {
                SYM* held;
                if (r < 0x5c && (held = RegMap[r]) != 0 && held->kind != SK_REG)
                    RegFixConflict(t, r);
            }
        }
    }
}

// 10bda7c0 regs: leaf stack, t stack
// One pick: register for the tmpreg destination `leaf` of instruction t. Preferred register first, then (at /O2)
// the rotation from the cursor, then first fit, then first fit without the conflict sets, then a spill.
SYM* __fastcall RegAssign(TUPLE* leaf, TUPLE* t)
{
    SYM* tmp = leaf->u.reg.reg;
    TY ty = leaf->u.h.type;
    unsigned id = tmp->key;
    unsigned r;
    unsigned long* p;
    unsigned long* start;
    TUPLE* use = 0;   // homed in the frame in the original (initialized at entry)

    if (SYM_PREF(tmp) == 0) {
        // derive the preference from the defining instruction (its sources are already registers)
        if (IS_COPYOP(t->u.h.opcode) && t->u.instr.src->u.h.kind == TK_REG) {
            TUPLE* s0 = t->u.instr.src;
            SYM* b = s0->u.reg.reg->base;
            if ((RegAttrib[b->base->key] & 2) == 0 && TyCompatible(t->u.instr.dst->u.h.type, s0->u.h.type))
                SYM_PREF(tmp) = b;
        }
        if (SYM_PREF(tmp) == 0 && t->u.h.opcode == OP_LEA && t->u.instr.src->u.h.kind == TK_EA) {
            TMEM* m = &t->u.instr.src->u.mem;
            if (m->base != 0 && m->sym == 0 && (m->index == 0 || ((m->l.lflags & 0xf) == 0 && m->disp == 0)))
                SYM_PREF(tmp) = m->base->u.reg.reg;
        }
    }
    if (SYM_PREF(tmp) != 0) {
        r = SYM_PREF(tmp)->key;
        if (RegMap[r] == 0 && (!(tmp->fl5 & SYM_BYTEREG) || r < 6) && regAvail[r] != 0 &&
            !SbvTestBit(BvConflicts[r], id))
            return RegAssigned(r, tmp);
    }
    if (Speed) {
        // the rotation: scan from the cursor (at most one lap), take the first free register not in conflict
        start = CmdGetNextPos(ty);
        p = start;
        do {
            if ((*p == 0 || *p >= 4) && (p = CmdGetStartPos(ty)) == start)
                break;
            r = *p++;
            if (r >= 0x5c)
                ICE(0x21d);
            if (RegMap[r] == 0 && (!(tmp->fl5 & SYM_BYTEREG) || r < 6)) {
                if (!SbvTestBitCInl(BvConflicts[r], id)) {
                    unsigned long* nextp = p;
                    if (*nextp == 0 || *nextp >= 4)
                        nextp = CmdGetStartPos(ty);
                    CmdSetNextPos(ty, nextp);
                    return RegAssigned(r, tmp);
                }
            }
        } while (p != start);
    }
    if (!(Module->flags44c & MODFLAG_MAPX87) || TY_CLASS(leaf->u.h.type) != 5 || t->u.h.opcode != 0xe) {
        // first fit
        p = CmdGetStartPos(ty);
        for (r = *p; r != 0; r = *p) {
            p++;
            if (RegMap[r] == 0 && (!(tmp->fl5 & SYM_BYTEREG) || r < 6)) {
                if (!SbvTestBitCInl(BvConflicts[r], id))
                    return RegAssigned(r, tmp);
            }
        }
    } else {
        // an x87 load: the first free stack register; the conflict set is cleared for it, and so is the kill set of
        // the instruction's REGSET destination
        TUPLE* ks;
        p = CmdGetStartPos(ty);
        for (r = *p; r != 0; r = *p) {
            p++;
            if (RegMap[r] == 0 && (!(tmp->fl5 & SYM_BYTEREG) || r < 6)) {
                for (ks = leaf->u.h.next; ks != 0; ks = ks->u.h.next)
                    if (ks->u.h.kind == TK_REGSET)
                        break;
                SbvClrBit(BvConflicts[r], id);
                if (ks != 0 && ks->u.set.value != 0)
                    SbvClrBit((SBV*)ks->u.set.value, r);
                return RegAssigned(r, tmp);
            }
        }
    }
    // first fit ignoring the conflict sets but requiring no register interference in the instruction
    p = CmdGetStartPos(ty);
    for (r = *p; r != 0; r = *p) {
        p++;
        if (RegMap[r] == 0 && (!(tmp->fl5 & SYM_BYTEREG) || r < 6) && TupFindDstRegInterf(t, &RegSym[r]) == 0)
            return RegAssigned(r, tmp);
    }
    // nothing free: spill the register whose next use is farthest
    {
        int best = 0;
        unsigned bestReg = 0;
        TUPLE* found;
        p = CmdGetStartPos(ty);
        for (r = *p; r != 0; r = *p) {
            int d;
            p++;
            if ((!(tmp->fl5 & SYM_BYTEREG) || r < 6) && TupFindDstRegInterf(t, &RegSym[r]) == 0) {
                d = RegFindPhysRegUse(t, r, &found);
                if (best < d) {
                    best = d;
                    bestReg = r;
                    use = found;
                    if (found->u.h.kind == TK_BLOCK)
                        break;
                }
            }
        }
        RegSpill(bestReg, t, use);
        return RegAssigned(bestReg, tmp);
    }
}

// 10bdac90 regs: r eax, tmp ecx
// Records that tmpreg `tmp` now holds register r and returns the register's SYM (cost 0x1000000: never spill it).
SYM* __fastcall RegAssigned(unsigned long r, SYM* tmp)
{
    RegMap[r] = tmp;
    RegUsed[r] = 1;
    SYM_COST(&RegSym[r]) = 0x1000000;
    return &RegSym[r];
}

// 10bdacc0 regs: r eax, t ecx, out stack
// Distance (in instructions, counting from the one after t) to the next instruction in the block that reads the
// value RegMap[r] holds; *out = that instruction (or the block marker that ended the search).
int __fastcall RegFindPhysRegUse(TUPLE* t, unsigned long r, TUPLE** out)
{
    SYM* held = RegMap[r];
    TUPLE* p = t->u.h.next;
    volatile int n = 0;

    if (p->u.h.kind == TK_BLOCK) {
        *out = p;
        return 1;
    }
    do {
        TUPLE* l;
        n++;
        if (IS_INSTR(p)) {
            for (l = p->u.instr.src; l; l = l->u.h.next) {
                SYM* s;
                if (l->u.h.kind == TK_REG && (s = l->u.reg.reg)->base == held->base &&
                    (held == s || (held->offset < s->offset + s->size && s->offset < held->size + held->offset)))
                    goto founduse;
            }
        }
        p = p->u.h.next;
    } while (p->u.h.kind != TK_BLOCK);
    n++;
founduse:
    *out = p;
    return n;
}

// 10bdad70 regs: r stack, cur stack, use stack
// Register r holds a value that `cur` must not disturb and `use` will read: store r to a new stack temp before
// cur, reload it before use (as the tmpreg or as the register the use was given).
void __fastcall RegSpill(unsigned long r, TUPLE* cur, TUPLE* use)
{
    SYM* regsym = &RegSym[r];
    TUPLE* def = 0;         // the nearest earlier instruction that defines r
    TUPLE* p;
    TUPLE* slot;            // OPLOCAL leaf of the new stack temp
    TUPLE* rl;              // the register leaf of the reload (the use's source, or a fresh one)
    TUPLE* model;           // the leaf whose value is stored
    TUPLE* st;
    TY ty;
    SYM* tmps;

    for (p = cur->u.ins.prev; p && p->u.h.kind != TK_BLOCK; p = p->u.ins.prev) {
        if (IS_INSTR(p) && (def = TupFindDstRegInterf(p, regsym)) != 0)
            break;
    }
    if (RegMap[r]->kind == SK_TMP || (def != 0 && def->u.reg.sym->kind == SK_TMP && def->u.reg.sym->def != 0)) {
        // the register holds a single-def tmpreg: spill that value
        if (use->u.h.kind == TK_BLOCK || (rl = TupFindSrcSym(use, def->u.reg.sym)) == 0) {
            def = 0;
            goto freshleaf;
        }
        ty = rl->u.h.type;
        model = rl;
        if (TY_SIZE(def->u.h.type) > TY_SIZE(rl->u.h.type)) {
            ty = def->u.h.type;
            model = def;
        }
        tmps = SymMakeTmpReg(ty);
        slot = TupAlloc32Inl(TK_SYM);
        slot->u.h.opcode = OPLOCAL;
        slot->u.sym.u.sym = tmps;
    } else {
freshleaf:
        ty = regsym->ty;
        tmps = SymMakeTmpReg(ty);
        slot = TupAlloc32Inl(TK_SYM);
        slot->u.h.opcode = OPLOCAL;
        slot->u.h.type = ty;
        slot->u.sym.u.sym = tmps;
        rl = TupAlloc32Inl(TK_REG);
        rl->u.h.opcode = OPREG;
        rl->u.reg.sym = def ? def->u.reg.sym : tmps;
        rl->u.reg.reg = regsym;
        model = rl;
    }
    st = TupMakeUnary(LoMoveOpcode(ty), ty, slot, model, TupInsertBefore, cur);
    if (rl->u.reg.reg->kind != SK_REG) {
        // the store's source register: the alias of RegSym[r] that is as wide as the value
        SYM* a = regsym->base;
        TUPLE* sl = st->u.instr.src;
        while (TY_SIZE(sl->u.h.type) * 8 != a->size || a->offset != 0)
            a = a->equivNext;
        sl->u.reg.reg = a;
    }
    if (rl->u.reg.sym->kind == SK_TMP && rl->u.reg.sym->def != 0) {
        // reload into a new tmpreg that takes over the value; the use's operand is repointed at it
        int mv = LoMoveOpcode(ty);
        SYM* nt = SymMakeTmpReg(ty);
        TUPLE* nl = TupAlloc32Inl(TK_REG);
        TUPLE* ld;
        nl->u.h.opcode = OPREG;
        nl->u.h.type = ty;
        nl->u.reg.sym = nt;
        nl->u.reg.reg = nt;
        ld = TupMakeUnary(mv, ty, nl, slot, TupInsertBefore, use);
        nl->u.reg.sym->def = ld;
        ld->u.instr.dst->u.reg.reg = RegMap[r];
        if (rl->u.reg.sym == model->u.reg.sym) {
            rl->u.reg.sym = ld->u.instr.dst->u.reg.sym;
            ld->u.ins.line = use->u.ins.line;
            return;
        }
        rl->u.reg.sym = SymMakeEquiv(ld->u.instr.dst->u.reg.sym, rl->u.h.type, TY_SIZE(rl->u.h.type),
                                     rl->u.reg.sym->offset - model->u.reg.sym->offset);
        ld->u.ins.line = use->u.ins.line;
        return;
    }
    // reload into the register right before the use (skipping back over a branch or switch at a block end)
    if (use->u.h.kind == TK_BLOCK) {
        while (!IS_INSTR(use) || ((1 << use->u.h.kind) & 0x140000) != 0)
            use = use->u.ins.prev;
    } else
        use = use->u.ins.prev;
    {
        TUPLE* ld = TupMakeUnary(LoMoveOpcode(ty), ty, rl, slot, TupInsertAfter, use);
        if (rl->u.reg.sym->fl7 & 0x40)
            RegRewriteBLTAppears(rl->u.reg.sym, ld);
        ld->u.ins.line = use->u.ins.line;
    }
}

// 10bdb180 regs: s eax, from stack
// Gives tmpreg `s` a fresh "tb" tmp (fl7 bit 6) and repoints the references to s from `from` on: every register
// operand whose base is s, up to the last use.
void __fastcall RegRewriteBLTAppears(SYM* s, TUPLE* from)
{
    SYM* base = s->base;
    SYM* nt;
    _ReadWriteBarrier();
    nt = SymMakeTmpReg(base->ty);

    nt->fl7 |= 0x40;
    for (;; from = from->u.h.next) {
        if (IS_INSTR(from)) {
            int pass = 0;
            do {
                TUPLE* l = (pass == 0) ? from->u.instr.dst : from->u.instr.src;
                for (; l; l = l->u.h.next) {
                    if (l->u.h.kind == TK_REG && l->u.reg.sym->base == base) {
                        SYM* o = l->u.reg.sym;
                        if (o == base)
                            l->u.reg.sym = nt;
                        else
                            l->u.reg.sym = SymMakeEquiv(nt, o->ty, 0, o->offset);
                        if (pass == 1 && (LFL2(l) & RA_LASTUSE))
                            return;
                    }
                }
                pass++;
            } while (pass < 2);
        }
    }
}

// 10bdb210 regs: reg ecx, t eax
// The destination leaf of t whose register is `reg` (0 if none). c2sigs types it TUPLE*; regalloc.h declares int.
int __fastcall RegFindInDstList(SYM* reg, TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.dst; l != 0 && (l->u.h.kind != TK_REG || l->u.reg.reg != reg); l = l->u.h.next)
        ;
    return (int)l;
}

// 10bdb240 regs: reg ecx, t eax
// The source leaf of t whose register is `reg` (0 if none).
int __fastcall RegFindInSrcList(SYM* reg, TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.src; l != 0 && (l->u.h.kind != TK_REG || l->u.reg.reg != reg); l = l->u.h.next)
        ;
    return (int)l;
}

// ---- conflict-set builders: shared tmpreg-use idioms --------------------------------------------------------
// A byte-sized tmpreg (type size 1) may not be esi, edi or ebp: it joins their conflict sets and is flagged.
#define BYTE_TMP_CONFLICT(tmp)                                                                                  \
    do {                                                                                                        \
        SbvSetBitInl((tmp)->key, BvConflicts[7]);                                                               \
        SbvSetBitInl((tmp)->key, BvConflicts[8]);                                                               \
        SbvSetBitInl((tmp)->key, BvConflicts[6]);                                                               \
        (tmp)->fl5 |= SYM_BYTEREG;                                                                              \
    } while (0)

// 10bdb270 regs: f stack
// The conflict sets of a function Color did not allocate globally (-Od, EH funclets): one backward walk over the
// whole function. P = physical registers live (FBV), T = tmpregs live (SBV). Spec 6.2.
void __fastcall RegBuildConflict(FUNC* f)
{
    // Orig uses the SbvSetBitGInl shape here (SbvGetOrAddNode out of line), not SbvSetBitInl.
#define BYTE_TMP_CONFLICT_G(tmp)                                                                                   \
    do {                                                                                                           \
        SbvSetBitGInl((tmp)->key, BvConflicts[7]);                                                                 \
        SbvSetBitGInl((tmp)->key, BvConflicts[8]);                                                                 \
        SbvSetBitGInl((tmp)->key, BvConflicts[6]);                                                                 \
        (tmp)->fl5 |= SYM_BYTEREG;                                                                                 \
    } while (0)
    FBV* P = FbvCreate(8, 0x5c);
    SBV* T = SbvCreateInl(8);
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.last)->end; t; t = t->u.ins.prev) {
        TUPLE* l;
        if (!IS_INSTR(t))
            continue;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        // destinations: a def ends a tmpreg's life, a def of a physical register adds conflicts
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_REG) {
                SYM* reg = l->u.reg.reg;
                if (reg->kind == SK_TMP) {
                    TUPLE* s;
                    if (TY_SIZE(l->u.h.type) == 1)
                        BYTE_TMP_CONFLICT_G(reg);
                    for (s = t->u.instr.src; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg == reg)
                            goto nextdst;
                    SbvClrBitInl(T, reg->key);
                    // preference: a copy from a physical register
                    if (IS_COPYOP(t->u.h.opcode) && t->u.instr.src->u.h.kind == TK_REG &&
                        t->u.instr.src->u.reg.reg->kind == SK_REG &&
                        TyCompatible(l->u.h.type, t->u.instr.src->u.h.type)) {
                        SYM* b = t->u.instr.src->u.reg.reg->base;
                        if ((RegAttrib[b->base->key] & 2) == 0)
                            SYM_PREF(reg) = b;
                    }
                } else if (l->u.reg.sym->kind == SK_REG) {
                    // def of a bare physical register: the live tmpregs may not live in it
                    unsigned key = reg->base->key;
                    if ((RegAttrib[key] & 2) == 0) {
                        SbvOr(T, BvConflicts[key]);
                        RegUsed[key] = 1;
                    }
                } else {
                    // def of a variable Color placed in a register: the register is no longer live above here
                    TUPLE* s;
                    unsigned key;
                    for (s = t->u.instr.src; s; s = s->u.h.next)
                        if (s->u.h.kind == TK_REG && s->u.reg.reg == reg)
                            goto nextdst;
                    key = reg->base->key;
                    if ((RegAttrib[key] & 2) == 0) {
                        FbvClrBitInl(P, key);
                        RegUsed[key] = 1;
                    }
                }
            } else if (l->u.h.kind == TK_REGSET) {
                SBVITER it;
                unsigned r;
                for (r = SbvNextEx((SBV*)l->u.set.value, &it); r != (unsigned)-1; r = SbvNextEx(0, &it)) {
                    if ((RegAttrib[r] & 2) == 0) {
                        SbvOr(T, BvConflicts[r]);
                        RegUsed[r] = 1;
                    }
                }
            }
nextdst:;
        }
        // sources: the first time a register or tmpreg is met going backwards is its last use
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_REG) {
                SYM* reg = l->u.reg.reg;
                if (reg->kind == SK_TMP) {
                    unsigned id = reg->key;
                    TUPLE* s;
                    if (TY_SIZE(l->u.h.type) == 1)
                        BYTE_TMP_CONFLICT_G(reg);
                    if (SbvTestBitCInl(T, id)) {
                        LFL2(l) &= ~RA_LASTUSE;
                        continue;
                    }
                    if (reg->def == 0) {
                        for (s = l->u.h.next; s; s = s->u.h.next)
                            if (s->u.h.kind == TK_REG && s->u.reg.reg->base == l->u.reg.reg->base &&
                                s->u.reg.sym->kind != SK_REG) {
                                LFL2(l) &= ~RA_LASTUSE;
                                goto nextsrc;
                            }
                    }
                    SbvSetBitInl(id, T);
                    LFL2(l) |= RA_LASTUSE;
                    if (P->bits != 0) {
                        FBVITER pit;
                        unsigned r;
                        for (r = FbvNextEx(P, &pit); r != (unsigned)-1; r = FbvNextEx(0, &pit))
                            SbvSetBitInl(id, BvConflicts[r]);
                    }
                    // preference: a copy of the tmpreg into a physical register
                    {
                        TUPLE* d0 = t->u.instr.dst;
                        if (IS_COPYOP(t->u.h.opcode) && d0->u.h.kind == TK_REG && d0->u.reg.reg->kind == SK_REG &&
                            !(LFL(l) & 0x20) && TyCompatible(l->u.h.type, d0->u.h.type) &&
                            (RegAttrib[d0->u.reg.reg->base->base->key] & 2) == 0)
                            SYM_PREF(reg) = d0->u.reg.reg->base;
                        else
                            SYM_PREF(reg) = 0;
                    }
                } else if (l->u.reg.sym->kind != SK_REG) {
                    // a variable Color placed in register r: r is live from here up
                    unsigned key = reg->base->key;
                    if ((RegAttrib[key] & 2) == 0) {
                        TUPLE* s;
                        if (!FbvTestBit(key, P)) {
                            for (s = l->u.h.next; s; s = s->u.h.next)
                                if (s->u.h.kind == TK_REG && s->u.reg.reg->base == reg->base &&
                                    s->u.reg.sym->kind != SK_REG) {
                                    LFL2(l) &= ~RA_LASTUSE;
                                    goto nextsrc;
                                }
                            SbvOr(T, BvConflicts[key]);
                            FbvSetBit(key, P);
                            LFL2(l) |= RA_LASTUSE;
                        } else
                            LFL2(l) &= ~RA_LASTUSE;
                    }
                }
            }
nextsrc:;
        }
    }
    SbvFreeListInl(T);
    SbvFreeInl(T);
    FbvFreeInl(P);
#undef BYTE_TMP_CONFLICT_G
}

// 10bdba20 regs: f stack
// The conflict sets of a function Color allocated globally (/O2): the same backward walk, block by block, with the
// block's live-out registers as P, plus the use/def costs of the variables in registers (SYM+0x38) weighted by loop
// depth or PGO block count. Spec 6.2.
void __fastcall RegBuildGlobalConflict(FUNC* f)
{
    SBV* P;     // physical registers live at this point
    SBV* T;     // tmpregs live at this point
    BLOCK* blk;

    CmdInitPhysregsForPostspill();
    P = SbvCreateInl(8);
    T = SbvCreateInl(8);
    for (blk = (BLOCK*)f->fg->g.first; blk; blk = (BLOCK*)blk->n.next) {
        TUPLE* t;
        int shift;
        if (Speed == 0)
            shift = 0;
        else if (PogoFlag == 2) {
            int i = 0;
            while (PogoCountSegment[i] < blk->count)
                i++;
            shift = (unsigned char)i;
        } else
            shift = (unsigned char)blk->f17e;
        SbvCopy(blk->regsOut, P);
        for (t = blk->end; t != blk->first; t = t->u.ins.prev) {
            TUPLE* l;
            if (!IS_INSTR(t))
                continue;
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            // ---- destinations ----
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_REG) {
                    SYM* sym = l->u.reg.sym;
                    if ((sym->kind == SK_TMP && sym->def != 0) || (sym->fl7 & 0x40)) {
                        SYM* reg = l->u.reg.reg;
                        TUPLE* s;
                        if (reg->kind == SK_REG) {
                            // a tmpreg Color placed in a physical register
                            unsigned key;
                            SYM_COST(reg->base) = 0x1000000;
                            for (s = t->u.instr.src; s; s = s->u.h.next)
                                if (s->u.h.kind == TK_REG && s->u.reg.reg == reg)
                                    goto nextdst;
                            key = reg->base->key;
                            if ((RegAttrib[key] & 2) == 0) {
                                SbvClrBitInl(P, key);
                                RegUsed[key] = 1;
                            }
                        } else {
                            // def of a tmpreg: it is not live above here
                            if (TY_SIZE(l->u.h.type) == 1)
                                BYTE_TMP_CONFLICT(reg);
                            for (s = t->u.instr.src; s; s = s->u.h.next)
                                if (s->u.h.kind == TK_REG && s->u.reg.reg == reg)
                                    goto nextdst;
                            SbvClrBitInl(T, reg->key);
                            if (IS_COPYOP(t->u.h.opcode) && t->u.instr.src->u.h.kind == TK_REG &&
                                t->u.instr.src->u.reg.reg->kind == SK_REG &&
                                TyCompatible(l->u.h.type, t->u.instr.src->u.h.type)) {
                                SYM* b = t->u.instr.src->u.reg.reg->base;
                                if ((RegAttrib[b->base->key] & 2) == 0)
                                    SYM_PREF(reg) = b;
                            }
                        }
                    } else if (sym->kind == SK_REG) {
                        // def of a bare physical register: live tmpregs conflict with it; sub-registers die
                        SYM* base = l->u.reg.reg->base;
                        unsigned key = base->key;
                        if ((RegAttrib[key] & 2) == 0) {
                            SbvOr(T, BvConflicts[key]);
                            RegUsed[key] = 1;
                            base = l->u.reg.reg->base;
                            SYM_COST(base) = 0x1000000;
                        }
                        if (TupFindSrcRegInterf(t, &RegSym[key]) == 0) {
                            SYM* o = l->u.reg.reg;
                            SYM* c;
                            for (c = o->base; c != 0; c = c->equivNext) {
                                if (o->offset <= c->offset && c->size + c->offset <= o->size + o->offset)
                                    SbvClrBitInl(P, c->key);
                            }
                        }
                    } else if ((Module->flags44c & MODFLAG_MAPX87) || TY_CLASS(l->u.h.type) != 5) {
                        // def of a variable Color placed in a register: the register is dead above here
                        unsigned key = l->u.reg.reg->base->key;
                        SbvClrBitInl(P, key);
                        RegUsed[key] = 1;
                        if (sym->kind == SK_COMPLEX) {
                            SYM* base = l->u.reg.reg->base;
                            if (SYM_COST(base) < 0x1000000)
                                SYM_COST(base) -= CmdLoadCost(sym) << (shift & 0x1f);
                        } else
                            SYM_COST(l->u.reg.reg->base) = 0x1000000;
                    }
                } else if (l->u.h.kind == TK_REGSET) {
                    // a kill set (a call): live tmpregs conflict with every register in it
                    SBVITER it;
                    unsigned r;
                    for (r = SbvNextEx((SBV*)l->u.set.value, &it); r != (unsigned)-1; r = SbvNextEx(0, &it)) {
                        if ((RegAttrib[r] & 2) == 0) {
                            SbvOr(T, BvConflicts[r]);
                            RegUsed[r] = 1;
                            SYM_COST(&RegSym[r]) = 0x1000000;
                            SbvClrBitInl(P, r);
                        }
                    }
                }
nextdst:;
            }
            // ---- sources ----
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                SYM* sym;
                if (l->u.h.kind != TK_REG)
                    continue;
                sym = l->u.reg.sym;
                if ((sym->kind == SK_TMP && sym->def != 0) || (sym->fl7 & 0x40)) {
                    SYM* reg = l->u.reg.reg;
                    TUPLE* s;
                    if (reg->kind == SK_REG) {
                        // a tmpreg Color placed in a physical register: that register is live from here up
                        unsigned key = reg->base->key;
                        if ((RegAttrib[key] & 2) == 0) {
                            if (SbvTestBitCInl(P, key)) {
                                LFL2(l) &= ~RA_LASTUSE;
                                continue;
                            }
                            for (s = l->u.h.next; s; s = s->u.h.next)
                                if (s->u.h.kind == TK_REG && s->u.reg.reg->base == reg->base &&
                                    s->u.reg.sym->kind != SK_REG) {
                                    LFL2(l) &= ~RA_LASTUSE;
                                    goto nextsrc;
                                }
                            SbvOr(T, BvConflicts[key]);
                            SbvSetBitInl(key, P);
                            LFL2(l) |= RA_LASTUSE;
                        }
                    } else {
                        // a tmpreg: first time met going backwards = its last use
                        unsigned id;
                        if (TY_SIZE(l->u.h.type) == 1)
                            BYTE_TMP_CONFLICT(reg);
                        id = reg->key;
                        if (SbvTestBitCInl(T, id)) {
                            LFL2(l) &= ~RA_LASTUSE;
                            continue;
                        }
                        for (s = l->u.h.next; s; s = s->u.h.next)
                            if (s->u.h.kind == TK_REG && s->u.reg.reg->base == l->u.reg.reg->base &&
                                s->u.reg.sym->kind != SK_REG) {
                                LFL2(l) &= ~RA_LASTUSE;
                                goto nextsrc;
                            }
                        LFL2(l) |= RA_LASTUSE;
                        SbvSetBitInl(id, T);
                        if (P->head != 0) {
                            SBVITER it;
                            unsigned r;
                            for (r = SbvNextEx(P, &it); r != (unsigned)-1; r = SbvNextEx(0, &it))
                                SbvSetBitInl(id, BvConflicts[r]);
                        }
                        // preference: a copy of the tmpreg into a physical register, or a lea base
                        {
                            TUPLE* d0 = t->u.instr.dst;
                            if (IS_COPYOP(t->u.h.opcode) && d0->u.h.kind == TK_REG && d0->u.reg.reg->kind == SK_REG &&
                                !(LFL(l) & 0x20) && TyCompatible(l->u.h.type, d0->u.h.type) &&
                                (RegAttrib[d0->u.reg.reg->base->base->key] & 2) == 0)
                                SYM_PREF(reg) = d0->u.reg.reg->base;
                            else if (t->u.h.opcode == OP_LEA && d0->u.h.kind == TK_REG &&
                                     d0->u.reg.reg->kind == SK_REG && (LFL(l) & 0x20) &&
                                     (t->u.instr.src->u.h.opcode == OPBASED || t->u.instr.src->u.h.opcode == 0x27f ||
                                      t->u.instr.src->u.h.opcode == 0x27e) &&
                                     (RegAttrib[d0->u.reg.reg->base->base->key] & 2) == 0)
                                SYM_PREF(reg) = d0->u.reg.reg->base;
                            else
                                SYM_PREF(reg) = 0;
                        }
                    }
                } else if (sym->kind == SK_REG) {
                    // a use of a bare physical register: it is live from here up
                    unsigned key = l->u.reg.reg->key;
                    if ((RegAttrib[key] & 2) == 0)
                        SbvSetBitInl(key, P);
                } else {
                    // a use of a variable Color placed in register r
                    SYM* reg;
                    unsigned key;
                    TUPLE* s;
                    if (!(Module->flags44c & MODFLAG_MAPX87) && TY_CLASS(l->u.h.type) == 5)
                        continue;
                    reg = l->u.reg.reg;
                    key = reg->base->key;
                    if (SbvTestBitCInl(P, key))
                        LFL2(l) &= ~RA_LASTUSE;
                    else {
                        for (s = l->u.h.next; s; s = s->u.h.next)
                            if (s->u.h.kind == TK_REG && s->u.reg.reg->base == reg->base &&
                                s->u.reg.sym->kind != SK_REG) {
                                LFL2(l) &= ~RA_LASTUSE;
                                goto cost;
                            }
                        SbvOr(T, BvConflicts[key]);
                        SbvSetBitInl(key, P);
                        LFL2(l) |= RA_LASTUSE;
                    }
cost:
                    if (sym->kind == SK_COMPLEX) {
                        SYM* base = l->u.reg.reg->base;
                        if (SYM_COST(base) < 0x1000000)
                            SYM_COST(base) += CmdSubCost(t, sym) << (shift & 0x1f);
                    } else
                        SYM_COST(l->u.reg.reg->base) = 0x1000000;
                }
nextsrc:;
            }
        }
    }
    SbvFreeListInl(T);
    SbvFreeInl(T);
    SbvFreeListInl(P);
    SbvFreeInl(P);
}

// 10bdc830 regs: t eax
// At a block marker: RegMap = the registers of the block's live-in variables, each held by itself.
void __fastcall RegResetRegMap(TUPLE* t)
{
    BLOCK* bb = t->u.ins.x20.bb;
    if (bb != 0) {
        SBVITER it;
        unsigned r;
        memset(RegMap, 0, 0x170);
        for (r = SbvNextEx(bb->regsIn, &it); r != (unsigned)-1; r = SbvNextExInl(&it))
            RegMap[r] = &RegSym[r];
    }
}

// 10bdc8e0 regs: t stack, r stack
// TupAlloc(TK_REGSET) as LTCG inlined it here: 0x1c-byte tuples come off TupSizeFreeList[0x1c]/[0x20].
__forceinline static TUPLE* TupAllocRegSetInl(void)
{
    TUPLE* t = TupSizeFreeList[0x1c];
    if (t) {
        TupSizeFreeList[0x1c] = t->u.h.next;
    } else if ((t = TupSizeFreeList[0x20]) != 0) {
        TupSizeFreeList[0x20] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, 0x1c);
        goto made;
    }
    memset(t, 0, 0x1c);
made:
    t->u.h.kind = TK_REGSET;
    return t;
}
// Instruction t defines register r while a tmpreg still holds it. If t itself defines that tmpreg (it reads r as a
// source and writes r) the tmpreg is given a different register (a RegAssign among the registers t does not use);
// otherwise the value is spilled around t (RegSpill) and RegMap[r] is freed.
void __fastcall RegFixConflict(TUPLE* t, unsigned long r)
{
    TUPLE* l;
    TUPLE* srcl;
    SYM* held;
    SBV* used;
    TUPLE* ks;
    TUPLE* prev;
    TUPLE* nl;
    SYM* rs;

    // does t define the tmpreg that holds r?
    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if (l->u.h.kind == TK_REG && l->u.reg.reg == RegMap[r])
            break;
    if (l == 0) {
        // no: it is live across t; find its next reader and spill around t
        TUPLE* p = t->u.h.next;
        for (;; p = p->u.h.next) {
            if (IS_INSTR(p)) {
                for (l = p->u.instr.src; l; l = l->u.h.next) {
                    if (l->u.h.kind == TK_REG && l->u.reg.reg == RegMap[r]) {
                        RegSpill(r, t, p);
                        RegMap[r] = 0;
                        return;
                    }
                }
            }
        }
    }
    // t reads r (a source operand with that register) and defines the tmpreg: undo the source's register
    for (srcl = t->u.instr.src; srcl && !(srcl->u.h.kind == TK_REG && srcl->u.reg.reg->base->key == r);
         srcl = srcl->u.h.next)
        ;
    held = RegMap[r];
    srcl->u.reg.reg = held;
    if (srcl->u.reg.sym->def == 0) {
        for (l = srcl->u.h.next; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_REG && l->u.reg.reg->base->key == r)
                l->u.reg.reg = RegMap[r];
        }
    }
    RegSpill(r, t, t);
    // the registers t's own operands use are off limits for the new pick
    used = SbvCreateInl(8);
    for (l = t->u.instr.src; l; l = l->u.h.next)
        if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG)
            SbvSetBitInl(l->u.reg.reg->base->key, used);
    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG) {
            if (l->u.reg.reg->kind == SK_REG)
                SbvSetBitInl(l->u.reg.reg->base->key, used);
        } else if (l->u.h.kind == TK_REGSET)
            SbvOr((SBV*)l->u.set.value, used);
    }
    // RegSpill put a reload before t: give its destination a register from outside `used`, via a temporary REGSET
    // kill operand that RegAssign's checks see
    prev = t->u.ins.prev;
    ks = TupAllocRegSetInl();
    ks->u.h.opcode = OPREGSET;
    ks->u.set.value = (u32)used;
    TupAppendDst(prev, ks);
    nl = prev->u.instr.dst;
    rs = RegAssign(nl, prev);
    SbvFreeListInl(used);
    SbvFreeInl(used);
    TupRemoveDst(prev, ks);
    // point the reload's destination and t's source at the new register
    nl->u.reg.reg = RegAlias(rs, nl->u.h.type, nl->u.reg.sym->offset);
    srcl->u.reg.reg = RegAlias(rs, srcl->u.h.type, srcl->u.reg.sym->offset);
    if (srcl->u.reg.sym->def == 0) {
        for (l = srcl->u.h.next; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_REG && l->u.reg.reg->base->key == r)
                l->u.reg.reg = RegAlias(rs, l->u.h.type, l->u.reg.sym->offset);
        }
    }
    RegMap[r] = 0;
}
