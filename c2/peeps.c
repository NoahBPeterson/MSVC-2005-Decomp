// c2.dll peeps.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\peeps.obj, P2\peeps.c): the x86 peephole
// optimiser that runs on the tuple stream after instruction selection: mov propagation (PpMovProp), "mov r,m /
// op / mov m,r" folds, add/sub 1 -> condition-code users (CCSetUse), cmp-with-0 + jcc folds (PpExtraCompare,
// PpTestFold), tail calls (call ; ret -> jmp: PpCallRetToJmp) and the condition-code helpers CCP*.
// First draft written from the Ghidra decompilation and the disassembly; see peeps.md.
// Built as C, /O2 /Gr, /GL + /LTCG.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4005 4142 4214 4100 4057 4127)

// ---- tuple field shorthands [il.h TUPLE accessors]
#define NX(t)      ((t)->u.h.next)                  // stream / operand-list link, +0x00
#define PV(t)      ((t)->u.ins.prev)                // stream back link, +0x10
#define OPC(t)     ((t)->u.h.opcode)                // +0x04
#define KD(t)      ((t)->u.h.kind)                  // +0x08
#define IS_INSTR(t) ((t)->u.h.iflags & 1)           // +0x09 bit 0
#define SRCS(t)    ((t)->u.instr.src)               // +0x28
#define DSTS(t)    ((t)->u.instr.dst)               // +0x2c
#define TYW(t)     (*(unsigned short*)&(t)->u.h.type)   // +0x0a type word
#define TYSZ(t)    (TYW(t) & 0xfff)                 // size in bytes
#define TYCLS(t)   (TYW(t) & 0xf000)                // type class
#define ISREGKIND(t) ((1 << KD(t)) & 6)             // TK_REG / TK_SYM: +0x18 is a SYM*
#define LSYM(l)    ((l)->u.reg.sym)                 // +0x18
#define LREG(l)    ((l)->u.reg.reg)                 // +0x1c
#define ICVAL(l)   ((l)->u.icon.value)              // +0x18 (i64)
#define ICLO(l)    (*(unsigned*)((char*)(l) + 0x18))
#define ICHI(l)    (*(unsigned*)((char*)(l) + 0x1c))
#define LFLAGS(l)  ((l)->u.leaf.lflags)             // +0x14
#define BRCC(t)    (*(unsigned char*)((char*)(t) + 0x0a) & 0xf)     // TK_BRANCH condition code
#define BRTARGET(t) (*(TUPLE**)((char*)(SRCS(t)->u.reg.sym) + 0x33))   // TK_CODEADDR: SSR_LABEL.tuple
#define LABELOF(l)  (*(TUPLE**)((char*)(LSYM(l)) + 0x33))              // SSR_LABEL.tuple [il.h SSR_LABEL]
#define TF(p, off, type) (*(type*)((char*)(p) + (off)))
// 0x1c SYM +0x14 def, +0x08 base, +0x0c equivNext, +0x20 size, +0x24 offset [il.h SYM]

// opcodes not in il.h's enum [il.h]
#define OP_BRCC     0x00f       // conditional branch (cc in the type word)
#define OP_MOVZX    0x02e       // [I]
#define OP_TEST     0x033       // [I]
#define OP_SIDEEFF  0x2d9       // OPSIDEEFFECT
#define OP_HARDINTRIN 0x298
#define OP_RET      0x1bd
#define OP_RETN     0x2c7
#define OP_PAD      0x2c6

// register-symbol indices of RegSym[] used here [il.h]
#define REG_ESP     5
#define REG_EBP     6
#define REG_FLAGS   0x75
#define REG_FPSW    0x76
#define REG_X7E     0x7e        // RegSym[0x7e] at 0x10d0ceb0, the cmp-with-0 status register

// condition code helpers [tuple.h]: TupCCEncode[cc] indexes MdCCToReg[]; MdCCToSetccInstr[] by the same index
#define CC_TO_REG(cc)       (MdCCToReg[((const int*)TupCCEncodeI)[cc]])
#define CC_TO_SETCC(cc)     (MdCCToSetccInstr[((const int*)TupCCEncodeI)[cc]])

/* ---- end of local declarations ---- */

#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// 10c5b790  regs: t esi. Marks the condition-code register as used/defined by instruction t: adds the flags
// (or, per opcode, a status register) as an extra physical dst when t is a flag-setting form.
void __fastcall CCSetUse(TUPLE* t)
{
    unsigned char cc;
    TUPLE* d;
    unsigned op;
    int regno = REG_FLAGS;

    if ((t->u.h.iflags & 1) == 0)
        return;
    cc = CCPTupCondcode(t);
    if (cc != 0) {
        TUPLE* s = TupFindSrcRegInterf(t, &RegSym[REG_FLAGS]);
        LREG(s) = &RegSym[CC_TO_REG(cc)];
        return;
    }
    d = TupFindDstRegInterf(t, &RegSym[REG_FLAGS]);
    op = OPC(t);
    if (op <= 0x1bd) {
        if (op == 0x1bd)
            goto common;
        if (op - 6 > 0xd4)
            return;
        switch (op) {
            case 6: case 8: case 0xe: case 0x1f: case 0x20: case 0x22: case 0x29: case 0x2a: case 0x2e:
            case 0x30: case 0x33: case 0x34: case 0x35: case 0x3a: case 0xa3: case 0xc1: case 200:
            case 0xc9: case 0xca: case 0xcb: case 0xcc: case 0xcd: case 0xce: case 0xcf: case 0xd9:
            case 0xda:
                break;
            case 0x1e: case 0x21:
                if (d != 0) {
                    LREG(d) = &RegSym[REG_FPSW];
                    return;
                }
                regno = REG_FPSW;
                goto make;
            case 0x25: case 0x26: case 0x27: case 0x28:
                if (d != 0)
                    return;
                regno = 0x7e;
                goto make;
            case 0x23: case 0x2b: case 0x2d: case 0x32:
                goto common;
            case 0x2c: case 0x31:
                goto sethi;
            default:
                return;
            }
    } else {
        if (op - 0x1c0 > 0xd8)
            return;
        switch (op) {
        case 0x1c9: case 0x1e3:
            break;
        case 0x1cb: case 0x1cc:
sethi:
            d = TupFindSrcRegInterf(t, &RegSym[REG_FLAGS]);
            LREG(d) = &RegSym[0x7e];
            goto make;
        case 0x1ce:
            goto common;
        case 0x298:
            if (TF(SRCS(t), 0x18, int) != 0x6e2)
                return;
            break;
        default:
            return;
        }
    }
common:
    if (d != 0)
        return;
make:
    TupAppendDst(t, TupMakePhysReg(regno, 0x9000));
}

// 10c5ba80  the peephole driver: walks the function's tuples once.
NOINL
void __fastcall Peeps(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = NX(((BLOCK*)f->fg->g.first)->first);
    TUPLE* next;
    SYM* pend;

    for (;;) {
        if (t == end)
            return;
        next = NX(t);
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (IS_INSTR(t)) {
            PpMovProp(t);
            switch (OPC(t)) {
            case 0x2f:
                next = PpExtraCompare(t, &pend);
                break;
            case OP_MOV: {
                TUPLE* dst = DSTS(t);
                TUPLE* n2 = NX(next);
                TUPLE* ndst;
                unsigned nop;
                TUPLE* tsrc;
                unsigned char tk;
                TUPLE* nsrc;
                if (Speed == 0 && ISREGKIND(dst) && LSYM(dst)->def != 0
                    && IS_INSTR(next) && IS_INSTR(n2)
                    && (ndst = DSTS(next)) != 0
                    && DSTS(n2) != 0 && ISREGKIND(ndst) && LSYM(ndst)->def != 0
                    && OPC(n2) == OP_MOV && (nop = OPC(next)) != 0 && nop < 0x273) {
                    tsrc = SRCS(t);
                    tk = KD(tsrc);
                    if (!(((tk != 6 && (((1 << (tk & 31)) & 0x7e) == 0 || (tsrc->u.leaf.lflags & 0x40) == 0))
                           || (nop != 6 && nop != 0xc1 && nop != 0x20))
                          && (Opcode_dope[nop] & 0x40) != 0))
                        break;
                    if (Opcode_oprnum[nop] > 1 && tk != 1) {
                        nsrc = *(TUPLE**)SRCS(next);
                        if (KD(nsrc) != 1 && KD(nsrc) != 7 && KD(nsrc) != 8 && KD(nsrc) != 4
                            && (KD(nsrc) != 3 || OPC(nsrc) == 0x27a)
                            && (KD(nsrc) != 5 || (OPC(nsrc) != 0x280 && OPC(nsrc) != 0x281)))
                            break;
                    }
                    if ((nop != 0xd8 || tk == 1)
                        && TupCmpLeafs(DSTS(t), SRCS(next)) == 0
                        && TupCmpLeafs(DSTS(next), SRCS(n2)) == 0
                        && TupCmpLeafs(DSTS(n2), tsrc) == 0) {
                        TupReplaceDstMemOpt(next, DSTS(next), DSTS(n2));
                        TupReplaceSrcMemOpt(next, SRCS(next), tsrc);
                        TupRemove(t);
                        TupRemove(n2);
                        next = NX(next);
                    }
                }
                break;
            }
            case 0x2d:
            case 0x32: {
                TUPLE* s = SRCS(t);
                if (KD(NX(s)) == 7) {
                    TUPLE* d = TupFindDstRegInterf(t, 0);
                    unsigned bit = 1u << (KD(d) & 31);
                    int newop;
                    if ((((bit & 6) == 0) || LSYM(d)->def == 0) && Speed == 0) {
                        if (ICLO(NX(s)) == 1) {
                            newop = ((-(unsigned)(OPC(t) != 0x2d)) & 0xfffffffd) + 0x21;
                        } else {
                            if (TupCmpIval(d, -1) != 0)
                                break;
                            newop = ((-(unsigned)(OPC(t) != 0x2d)) & 3) + 0x1e;
                        }
                        OPC(t) = newop;
                        TupRemoveSrc(t, NX(s));
                        CCSetUse(t);
                    }
                }
                break;
            }
            case OP_MOVZX: {
                TUPLE* s;
                TUPLE* d;
                TUPLE* sdef;
                TUPLE* sleaf;
                unsigned newsz;
                int newop;
                unsigned short newty;
                if ((TYW(t) & 0xf000) == 0x2000 && TYSZ(t) == 4
                    && (s = SRCS(t), ISREGKIND(s)) && LSYM(s)->def != 0
                    && (d = DSTS(t), ISREGKIND(d)) && LSYM(d)->def != 0) {
                    TUPLE* def = LSYM(s)->def;
                    TUPLE* mask = NX(s);       // *s: the second source (the mask immediate)
                    mask = *(TUPLE**)s;
                    sleaf = s;
                    if (OPC(def) == 1)
                        sleaf = SRCS(def);
                    if (KD(mask) == 7 && (TYW(mask) & 0xf000) == 0x2000
                        && ((ISREGKIND(sleaf) && LSYM(sleaf)->def == 0) || KD(sleaf) == 6)) {
                        if (ICLO(mask) == 0xff && ICHI(mask) == 0) {
                            newsz = 1;
                            newop = 0xc2;
                        } else {
                            if (ICLO(mask) != 0xffff || ICHI(mask) != 0)
                                break;
                            newsz = 2;
                            newop = 0xc3;
                        }
                        if (OPC(def) != 1 || newsz <= TYSZ(def)) {
                            newty = (TYW(sleaf) & 0xf000) | newsz;
                            TupReplaceDst(def, DSTS(def), d);
                            {
                                SYM* ds = LSYM(DSTS(def));
                                if (ds->base->equivNext == 0)
                                    ds->def = def;
                                else
                                    SymSetSyDef(ds, def);
                            }
                            OPC(def) = newop;
                            TYW(def) = (TYW(sleaf) & 0xf004) | 4;
                            if (KD(sleaf) == 6)
                                sleaf->u.mem.pas = ItfNewPAS(sleaf->u.mem.pas, 0, newsz);
                            else
                                LSYM(sleaf) = SymMakeEquiv(LSYM(sleaf), newty, newsz, 0);
                            TYW(sleaf) = newty;
                            TupRemove(t);
                        }
                    }
                }
                break;
            }
            }
        }
        t = next;
    }
}
INL

// 10c5bf80  regs: t eax. Propagates the source of a preceding single-use mov into t's first two sources.
void __fastcall PpMovProp(TUPLE* t)
{
    TUPLE* src = SRCS(t);
    TUPLE* def;
    TUPLE* s2;

    if (src == 0)
        return;
    if (PpSafeSrc(t, src)
        && (def = LSYM(src)->def, OPC(def) == OP_MOV)
        && NX(DSTS(def)) == 0
        && (s2 = SRCS(def), NX(s2) == 0 || (NX(s2)->u.leaf.lflags & 0x20) != 0)
        && ItfKilledInRange(def, t, 0) == 0
        && LoSrcSubsIsLegal(s2, 1, t)
        && SzoReplace(t, src, SRCS(def), TupReplaceSrc))
        TupRemove(def);
    if (NX(SRCS(t)) != 0) {
        TUPLE* l = NX(SRCS(t));
        if (PpSafeSrc(t, l)) {
            def = LSYM(l)->def;
            NOINL
            if (PpSafeMove(def)
                && ItfKilledInRange(def, t, 0) == 0
                && LoSrcSubsIsLegal(SRCS(def), 2, t)
                && SzoReplace(t, l, SRCS(def), TupReplaceSrc))
                TupRemove(def);
        }
    }
}

// 10c5c070  regs: t esi, leaf edx. Is the register leaf safe to substitute in t?
int __fastcall PpSafeSrc(TUPLE* t, TUPLE* leaf)
{
    unsigned opc = OPC(t);
    unsigned char kd = KD(t);
    if (kd != 0x14 && kd != 0x15 && opc != OP_HARDINTRIN && opc != 0x1e3
        && (leaf->u.leaf.lflags & 0x20) == 0
        && ISREGKIND(leaf) && LSYM(leaf)->def != 0
        && ((Module->flags44c & 0x8000000) == 0 || KD(leaf) == 1)
        && TupFindDstRegInterf(t, LREG(leaf)) == 0)
        return 1;
    return 0;
}

// 10c5c0e0  regs: t eax. t is a plain reg/imm mov whose one source is not an address component.
int __fastcall PpSafeMove(TUPLE* t)
{
    if (OPC(t) == OP_MOV && NX(DSTS(t)) == 0
        && (NX(SRCS(t)) == 0 || (NX(SRCS(t))->u.leaf.lflags & 0x20) != 0))
        return 1;
    return 0;
}

// 10c5c110  compare-with-0/1 + jcc folding: when t (a cmp/test of a register with a power-of-two or 0 immediate)
// is followed (in the same block) by the instruction that defined the register, the condition code of that
// instruction is used directly and the compare is deleted. *pend receives the flags SYM still pending.
// [I] the tail (cmp-with-0 + unsigned condition: jump always/never) comes from the jump table at 0x10c5c968.
TUPLE* __fastcall PpExtraCompare(TUPLE* t, SYM** pend)
{
    TUPLE* next = NX(t);
    TUPLE* tsrc;                    // piVar7
    TUPLE* def;                     // piVar11: the flag-setting instruction found by walking backwards
    TUPLE* defdst = 0;              // local_14
    TUPLE* sdst = 0;                // local_8
    TUPLE* cmpval = 0;              // local_c
    TUPLE* dead = 0;                // local_4
    TUPLE* defsrc0;
    TUPLE* br;                      // piVar7 (second use): the branch that consumes the flags
    TUPLE* flagsrc;                 // iVar5
    TUPLE* keep;                    // piVar12
    unsigned char haveTemp = 0;     // bVar2
    unsigned char isPow2 = 0;       // bVar14
    unsigned char cc, ncc, brcc;
    unsigned op;
    long long iv;

    if (KD(DSTS(t)) != 1)
        return next;
    if (LSYM(DSTS(t))->kind != SK_TMP)
        return next;
    if (LSYM(DSTS(t))->def == 0)
        return next;
    tsrc = SRCS(t);
    if (!ISREGKIND(tsrc))
        return next;
    if (KD(*(TUPLE**)tsrc) != 7)
        return next;
    {
        unsigned v = ICLO(*(TUPLE**)tsrc);
        int iv0 = (int)v;
        if (iv0 < 1 || (v & (v - 1)) != 0) {
            if (iv0 != 0)
                return next;
        } else
            isPow2 = 1;
    }

    // walk backwards to the instruction that sets the flags / defines the register
    def = PV(t);
    if (KD(def) != 0x1b) {
        while (KD(def) != 0x1a) {
            if (KD(def) == 0x15) {
                if (OPC(def) == 0x2f1)
                    break;
            } else if (KD(def) == 0x16) {
                if (OPC(def) == 0x2ce)
                    break;
            }
            if (IS_INSTR(def)) {
                defdst = TupFindDstRegInterf(def, &RegSym[REG_FLAGS]);
                if (defdst != 0)
                    goto found;
                sdst = TupFindDstSym(def, LSYM(tsrc));
                if (sdst != 0) {
                    if (haveTemp || OPC(def) != OP_MOV
                        || ((TYW(sdst) ^ TYW(tsrc)) & 0xfff) != 0)
                        break;
                    cmpval = SRCS(def);
                    haveTemp = 1;
                }
                if (TupFindSrcRegInterf(def, &RegSym[REG_FLAGS]) != 0)
                    break;
            }
            def = PV(def);
            if (KD(def) == 0x1b)
                break;
        }
    }
    if (OPC(def) < 0x1d3 || OPC(def) > 0x1e2 || isPow2)
        return next;
found:
    if (KD(def) == 0xf)
        return next;
    if (KD(def) > 0x19 && KD(def) < 0x1c)
        return next;
    if (isPow2) {
        if (OPC(def) != OP_MOVZX)
            return next;
        if (TupCmpLeafs(*(TUPLE**)tsrc /*piVar7 element*/, *(TUPLE**)SRCS(def)) != 0)
            return next;
    }
    if (OPC(def) == OP_HARDINTRIN) {
        int id = TF(SRCS(def), 0x18, int);
        if (id < 0x346) {
            if (id == 0x345 || id > 0x14b)
                return next;
            if (id != 0x14b && id > 0x11c)
                return next;
        } else {
            if (id < 0x6bf) {
                if ((unsigned)(id - 0x5e8) > 0xd0 || id > 0x5fb)
                    return next;
            } else if (id == 0x6e1 || id != 0x6e2)
                return next;
        }
    }
    if (haveTemp) {
        if (TupCmpLeafs(cmpval, DSTS(def)) != 0)
            return next;
    } else {
        sdst = TupFindDstSym(def, LSYM(tsrc));
        if (sdst == 0)
            return next;
        if (TupCmpLeafs(sdst, tsrc) != 0) {
            SYM* a;
            SYM* b;
            TUPLE* imm;
            if (OPC(def) != OP_MOVZX)
                return next;
            a = LSYM(tsrc);
            b = LSYM(sdst);
            if (a->base != b->base)
                return next;
            if (a->offset < b->offset)
                return next;
            if (b->offset + b->size < a->offset + a->size)
                return next;
            imm = *(TUPLE**)SRCS(def);
            if (KD(imm) != 7)
                return next;
            iv = TupFixIval(ICVAL(imm), 0);
            if (iv != ICVAL(imm))
                return next;
        }
    }

    // the branch that uses the flags
    br = NX(t);
    if (KD(t) == 0x1b)
        return next;
    for (;;) {
        if (IS_INSTR(br) && (flagsrc = TupFindSrcSym(br, 0)) != 0)
            break;
        br = NX(br);
    }
    if (KD(t) == 0x1b)
        return next;
    op = OPC(br);
    if (op == 0x1cc || op == 0x1cb)
        return next;
    if (isPow2) {
        if (op != OP_BRCC)
            return next;
        if (BRCC(br) != 1 && BRCC(br) != 2)
            return next;
        TupInvertCBranchCondCode(br);
        if (PogoFlag != 0)
            PogoFixCBranch(br, TupCCInverse[BRCC(br)]);
    }
    flagsrc = TupFindSrcRegInterf(br, &RegSym[REG_FLAGS]);
    cc = CCPTupCondcode(br);
    brcc = cc;
    op = OPC(def);
    keep = def;
    if (op < 0x1cd) {
        if (op > 0x1ca)
            return next;
        switch (op) {
        case 6: case 0xe: case 0x1f: case 0x20: case 0x22: case 0x25: case 0x26: case 0x27: case 0x28:
        case 0xa3: case 0xc1: case 200: case 0xc9:
            return next;
        case 0x29: case 0x2a: case 0x2b:
            if (KD(*(TUPLE**)SRCS(def)) != 7)
                return next;
            if (ICLO(*(TUPLE**)SRCS(def)) < 1 || (int)ICLO(*(TUPLE**)SRCS(def)) > 0x1f)
                return next;
            // fall through
        default: {
            SYM* fr = LREG(flagsrc);
            if (fr->key > 0x75) {
                if (fr->key < 0x78)
                    return next;
                if (fr->key == 0x78) {
                    cc = (cc != 3) + 0xb;
                    break;
                }
            }
            if (fr == &RegSym[REG_X7E]
                || (fr->offset < RegSym[REG_X7E].offset + RegSym[REG_X7E].size
                    && RegSym[REG_X7E].offset < LREG(flagsrc)->offset + LREG(flagsrc)->size)) {
                if (OPC(*(TUPLE**)br) == 0x1cd)
                    return next;
                if (KD(br) != 0x12)
                    return next;
                // [I] cmp with 0 and an unsigned condition: the branch is decided (jump table 0x10c5c968)
                switch (cc) {
                case CC_ULT:                // never taken: delete the branch
                    if (PogoFlag != 0)
                        PogoTupCondToUncondBranch(br, 0);
                    FgRemoveBranch(br);
                    return next;
                case CC_UGT:
                    cc = CC_NE;
                    break;
                case CC_ULE:
                    cc = CC_EQ;
                    break;
                case CC_UGE: {              // always taken: replace by a jmp
                    TUPLE* target = LABELOF(SRCS(br));
                    if (PogoFlag != 0)
                        PogoTupCondToUncondBranch(br, 1);
                    FgRemoveBranch(br);
                    TupMakeBranch(0x10, 0, target, 0, 0, TupInsertBefore, NX(br));
                    *pend = 0;
                    return NX(br);
                }
                }
                break;
            }
            if (fr->offset < LREG(defdst)->offset)
                return next;
            if (LREG(defdst)->offset + LREG(defdst)->size < LREG(flagsrc)->offset + LREG(flagsrc)->size)
                return next;
            break;
        }
        case 0x2e: case 0x30: case 0x33: case 0x34:
            break;
        }
    } else {
        if (op - 0x1d3 > 0xf) {
            // not reached: handled by the default arm above
        }
        if (SdsuIsValid == 0)
            return next;
        if (cc != 1 && cc != 2)
            return next;
        if (!ISREGKIND(SRCS(def)))
            return next;
        if (LSYM(SRCS(def))->def == 0)
            return next;
        if (haveTemp)
            return next;
        cc = CCPTupCondcode(def);
        if (brcc == CC_EQ)
            cc = TupCCInverse[cc];
        keep = LSYM(SRCS(def))->def;
        if (*(TUPLE**)SRCS(def) != 0)
            SduRemoveNoEffect(LSYM(*(TUPLE**)SRCS(def))->def, 1);
        TupRemove(def);
        defdst = TupFindDstRegInterf(keep, 0);
        sdst = 0;
        dead = def;
    }
    if (cc != 0) {
        int regno = CC_TO_REG(cc);
        if (LREG(defdst)->offset <= RegSym[regno].size
            && RegSym[regno].offset + RegSym[regno].size <= LREG(defdst)->offset + LREG(defdst)->size) {
            if (SdsuIsValid != 0 && ISREGKIND(SRCS(t))
                && LSYM(SRCS(t))->def != 0 && LSYM(SRCS(t))->def != keep && LSYM(SRCS(t))->def != dead)
                SduRemoveNoEffectDef(SRCS(t));
            TupRemove(t);
            LSYM(defdst) = (SYM*)LSYM(flagsrc);
            ((SYM*)LSYM(flagsrc))->def = keep;
            *pend = LSYM(flagsrc);
            CCPChangeCC(br, cc);
            if (!haveTemp && sdst != 0 && ISREGKIND(sdst) && LSYM(sdst)->def != 0) {
                if (KD(sdst) == 1 && KD((TUPLE*)LREG(sdst)) == 1)   // [I]
                    LSYM(sdst) = LREG(sdst);
                else if (OPC(keep) == OP_MOVZX && DSTS(keep) == defdst && NX(defdst) == 0)
                    TupRemoveDst(keep, sdst);
                else {
                    TUPLE* e = TupMakeExcept(OP_SIDEEFF, TYW(sdst));
                    TupAppendSrc(e, sdst);
                    NX(e) = NX(keep);
                    NX(keep) = e;
                    PV(e) = keep;
                    PV(NX(e)) = e;
                    e->u.h.iflags |= 0x10;
                }
            }
            if (OPC(keep) == OP_MOVZX && DSTS(keep) == defdst && NX(defdst) == 0) {
                OPC(keep) = OP_TEST;
                if (SdsuIsValid)
                    PpMovProp(keep);
                if (PogoFlag != 1)
                    return PpTestFold(keep, next, pend);
            }
        }
    }
    return next;
}

// 10c5c980  regs: br esi, cc al. Changes the condition code a flag user tests (branch, setcc, cmov question).
void __fastcall CCPChangeCC(TUPLE* br, unsigned char cc)
{
    if (cc == CCPTupCondcode(br))
        return;
    if (OPC(br) <= 0)
        goto skip;
    if (OPC(br) >= 0x273)
        goto skip;
    LoCorrectCBranch(br, cc);
skip:
    switch (KD(br)) {
    case 0x11:
        br->u.q.cc = cc;
        return;
    case 0x12:
        break;
    default:
        OPC(br) = CC_TO_SETCC(cc);
        return;
    }
    if (PogoFlag != 0)
        PogoFixCBranch(br, cc);
    *(unsigned char*)((char*)br + 0x0a) ^= (*(unsigned char*)((char*)br + 0x0a) ^ cc) & 0xf;
}

// 10c5c9f0  regs: br ecx. The IL condition code a flag user tests (0 = none).
unsigned char __fastcall CCPTupCondcode(TUPLE* br)
{
    unsigned op = OPC(br);

    struct CC4 { unsigned char cc : 4; };
    if (op <= 0x1c6) {
        if (op == 0x1c6 || op == 0xf)
            goto getcc;
        return 0;
    }
    op -= 0x1d3;
    if (op > 0xf8)
        return 0;
    // case bodies are in source order in the original (jump table at 0x10c5ca58)
    switch (op) {
    case 0x2cb - 0x1d3: return br->u.q.cc;
    case 0x2bf - 0x1d3:
    getcc:
        return ((struct CC4*)((char*)br + 0xa))->cc;
    case 0x1d7 - 0x1d3: return 1;
    case 0x1d8 - 0x1d3: return 2;
    case 0x1e1 - 0x1d3: return 5;
    case 0x1e0 - 0x1d3: return 6;
    case 0x1e2 - 0x1d3: return 4;
    case 0x1df - 0x1d3: return 3;
    case 0x1da - 0x1d3: return 8;
    case 0x1d5 - 0x1d3: return 7;
    case 0x1d9 - 0x1d3: return 9;
    case 0x1d6 - 0x1d3: return 0xa;
    case 0x1db - 0x1d3: return 0xb;
    case 0x1dc - 0x1d3: return 0xc;
    case 0x1dd - 0x1d3: return 0xd;
    case 0x1de - 0x1d3: return 0xe;
    case 0x1d3 - 0x1d3: return 0xf;
    case 0x1d4 - 0x1d3: return 0x10;
    }
    return 0;
}

// 10c5cba0  regs: t esi, size ecx. Can the test t be done at the narrower operand size `size`?
int __fastcall PpCanShortenTest(TUPLE* t, unsigned size)
{
    unsigned cur = TYSZ(t);
    int zeros, diff;
    TUPLE* use;

    if (cur == size)
        return 1;
    if (KD(*(TUPLE**)SRCS(t)) != 7)
        return 0;
    zeros = SzoHiZeros(*(TUPLE**)SRCS(t));
    diff = (cur - size) * 8;
    if (zeros >= diff) {
        unsigned char cc = CCPTupCondcode(TupFindUseSym(t, (SYM*)TF(DSTS(t), 0x18, SYM*), &use));
        if (cc == 1 || cc == 2 || zeros >= diff + 1)
            return 1;
    }
    return 0;
}

// 10c5cc20  merges "test x,c1 ; jne L ; test x,c2 ; jne L" chains into one test with the or'ed mask.
TUPLE* __fastcall PpTestFold(TUPLE* t, TUPLE* next, SYM** pend)
{
    TUPLE* br = NX(t);                  // piVar14
    TUPLE* br2;
    TUPLE* t2;
    TUPLE* mask;
    TUPLE* firstTarget;
    int inverted = 0;

    if (OPC(br) == OP_BRCC && (BRCC(br) == 2 || BRCC(br) == 1) && KD(*(TUPLE**)SRCS(t)) == 7) {
        TUPLE* scan = PV(t);
        mask = *(TUPLE**)SRCS(t);
        for (;;) {
            for (br2 = scan; br2 != 0 && !IS_INSTR(br2); ) {
                if (KD(br2) != 0x1a)
                    return next;
                scan = PV(br2);
                br2 = scan;
                break;
            }
            // find the preceding "jcc" and the "test" before it
            if (OPC(br2) != OP_BRCC || (t2 = PV(br2), !IS_INSTR(t2)) || OPC(t2) != OP_TEST)
                break;
            scan = PV(t2);
            if (BRCC(br2) != 2)
                break;
            // first target label of the branch chain
            firstTarget = NX(br);
            if (firstTarget != 0) {
                while (!IS_INSTR(firstTarget)) {
                    if (KD(firstTarget) == 0x1b) {
                        if (!IS_INSTR(firstTarget) && KD(firstTarget) == 0x1b)
                            goto have_label;
                        break;
                    }
                    firstTarget = NX(firstTarget);
                    if (firstTarget == 0)
                        break;
                }
            }
            firstTarget = 0;
have_label:
            if (BRCC(br) == 2) {
                if (LABELOF(NX(br2)) != 0 && TF(SRCS(br2), 0, int) == 0 && 0)
                    ;
                if (*(TUPLE**)(TF(SRCS(br2), 0x18, char*) + 0x33) != *(TUPLE**)(TF(SRCS(br), 0x18, char*) + 0x33))
                    return next;
            } else {
                if (TupCCInverse[BRCC(br)] != 2)
                    return next;
                if (firstTarget == 0)
                    return next;
                if (*(TUPLE**)(TF(SRCS(br2), 0x18, char*) + 0x33) != firstTarget)
                    return next;
            }
            {
                TUPLE* m2 = *(TUPLE**)SRCS(t2);
                if (TupCmpLeafs(SRCS(t2), SRCS(t)) == 0 && KD(m2) == 7) {
                    unsigned long long v;
                    TUPLE* cur;
                    unsigned char ccA, ccB;
                    ICLO(m2) |= ICLO(mask);
                    ICHI(m2) |= ICHI(mask);
                    ICVAL(m2) = TupFixIval(ICVAL(m2), TYW(t2));
                    for (cur = PV(t); cur != 0 && !IS_INSTR(cur); cur = PV(cur))
                        ;
                    ccA = BRCC(br);
                    ccB = *(unsigned char*)((char*)cur + 0x0a) & 0xf;
                    if (ccB != ccA && ccB != TupCCInverse[ccA])
                        return next;
                    {
                        TUPLE* tgt = *(TUPLE**)(TF(SRCS(cur), 0x18, char*) + 0x33);
                        if (tgt == *(TUPLE**)(TF(SRCS(br), 0x18, char*) + 0x33))
                            *(unsigned char*)((char*)cur + 0x0a) = (*(unsigned char*)((char*)cur + 0x0a) & 0xf0) | ccA;
                        else {
                            if (tgt != firstTarget)
                                return next;
                            if (PogoFlag != 0)
                                PogoTupInvertCBranch(br);
                            TupInvertCBranchCondCode(br);
                            TupReplaceBranchTarget(br, *(TUPLE**)(TF(SRCS(br), 0x18, char*) + 0x33), 0);
                            inverted = 1;
                        }
                    }
                    if (PogoFlag == 2) {
                        long long* dc = *(long long**)((char*)cur + 0x20);
                        long long* sc = *(long long**)((char*)br + 0x20);
                        if (inverted) {
                            dc[4] = sc[4];
                            dc[5] += sc[5];
                        } else {
                            dc[4] += sc[4];
                            dc[5] = sc[5];
                        }
                    }
                    if (next == br)
                        next = NX(br);
                    NX(PV(t)) = NX(t);
                    PV(NX(t)) = PV(t);
                    TupFree(t);
                    TupFreeList(br);
                    TF(br, 0x30, int) = 0;
                    TupRemove(br);
                    *pend = LSYM(DSTS(t2));
                    mask = m2;
                    t = t2;
                    br = br2;
                }
            }
        }
    }
    return next;
}

// 10c5cef0  call ; ret  ->  jmp (tail call). Returns the new branch or 0.
// [I] reconstructed from the Ghidra output; the stack-argument shuffling (the copy of the callee's arguments into
// the caller's incoming-argument area) is the long middle section.
TUPLE* __fastcall PpCallRetToJmp(TUPLE* call, FUNC* f)
{
    TUPLE* side = 0;                // local_20: OPSIDEEFFECT collecting the live argument leaves
    TUPLE* exc = 0;                 // local_2c: placeholder holding the copied tail
    int needTail = 0;               // local_1c
    int needExtra = 0;              // local_14
    int isPush = 0;                 // local_10: callee address is "add esp, imm" (popped-args form)
    int nbytes, nbytes0;            // iVar8, local_28
    int sawExit = 0;
    unsigned modflags;
    TUPLE* ret;                     // local_18
    TUPLE* entry;                   // local_24
    TUPLE* nx;
    TUPLE* br;
    SSR* fe;

    if (!(((Globopt_flag != 0 && FWvmSafe == 0) || (TF(f, 0xae, unsigned char) & 1) != 0)
          && ((modflags = Module->flags44c) & 0x100000) == 0 && PogoFlag != 1 && Wvm_flag == 0 && SdsuIsValid != 0))
        return 0;
    {
        char cf = call->u.call.callflags;
        nx = NX(call);
        if ((cf == 0 || cf == 0x40 || cf == 0x1c) && OPC(nx) == 0x2d && KD(DSTS(nx)) == 1
            && LREG(DSTS(nx))->kind == 1 && LREG(DSTS(nx)) == &RegSym[REG_ESP]
            && KD(*(TUPLE**)SRCS(nx)) == 7) {
            nbytes = TF(*(TUPLE**)SRCS(nx), 0x18, int);
            isPush = 1;
        } else
            nbytes = call->u.call.f30;
    }
    if ((Entry->flags & 0x1c) == 0) {
        if (nbytes != TF(Entry, 0x44, int) && nbytes != 0)
            return 0;
    } else if (nbytes != TF(Entry, 0x44, int))
        return 0;
    if (call == TupEpilogHelper)
        return 0;
    nbytes0 = nbytes;
    fe = TupGetCallFeSym(call);
    if (fe == 0 || (fe->flags & 0x80) == 0) {
        if ((modflags & 0x20000) != 0 && TF(f, 0x5c, int) != 0)
            return 0;
        exc = TupMakeExcept(OP_SIDEEFF, 0x1004);
        sawExit = 0;
        ret = PpCallRetToJmpHelper(call, 0, call, 0, &exc, &sawExit, &needTail, &needExtra);
        if (ret == 0)
            return 0;
        for (;;) {
            if (KD(ret) == 0x1b)
                sawExit = 1;
            else if (IS_INSTR(ret)) {
                unsigned op = OPC(ret);
                TUPLE* s0;
                if (((op != 8 && op != OP_RET) || (s0 = SRCS(ret)) == 0 || KD(s0) != 7
                     || TF(s0, 0x18, int) != call->u.call.f30)
                    && op != OP_RETN)
                    return 0;
                if (PpCallTupleReferencesStack(call, nbytes) != 0)
                    return 0;
                for (entry = NX(*(TUPLE**)((BLOCK*)((FGRAPH*)f->fg)->g.first)->first); entry != 0 && KD(entry) != 0x18; entry = NX(entry))
                    ;
                if (nbytes != 0) {
                    TUPLE* a = 0;
                    unsigned fflags = Function->flags;
                    int left = nbytes;
                    if (op != OP_RET)
                        return 0;
                    if (fflags & 0x100)
                        return 0;
                    do {
                        TUPLE* p;
                        TUPLE* pv;
                        TUPLE* srcl;
                        SYM* sym;
                        int off;
                        if (a == 0)
                            a = TF(entry, 0x24, TUPLE*);
                        else
                            a = NX(a);
                        while (KD(a) == 1 && LSYM(a)->kind == 1)
                            a = NX(a);
                        if (TYSZ(a) > 4)
                            return 0;
                        for (;;) {
                            pv = TupFindPrevLabelOrInstrBB(ret);
                            if (pv == 0 || !IS_INSTR(pv))
                                return 0;
                            if (OPC(pv) == OP_PUSH)
                                break;
                            if (KD(pv) == 0xf || KD(pv) == 0x13)
                                return 0;
                            if (TupFindDstRegInterf(pv, 0) != 0)
                                return 0;
                            if (TupFindSrcRegInterf(pv, 0) != 0)
                                return 0;
                            ret = pv;
                        }
                        ret = pv;
                        srcl = SRCS(pv);
                        if (KD(srcl) == 1 && LSYM(srcl)->kind == 3 && LSYM(srcl)->def != 0
                            && OPC(LSYM(srcl)->def) == 1)
                            srcl = SRCS(LSYM(srcl)->def);
                        sym = (srcl != 0 && KD(srcl) == 2) ? LSYM(srcl) : 0;
                        for (p = DSTS(call); p != 0; p = NX(p))
                            if (ItfPartialInterf(p, a) != 0)
                                return 0;
                        if (sym != 0 && sym->base == LSYM(a)->base
                            && LSYM(a)->offset >= LSYM(srcl)->offset
                            && LSYM(srcl)->offset + LSYM(srcl)->size >= LSYM(a)->offset + LSYM(a)->size) {
                            /* the argument is already in place */
                        } else {
                            if (Speed == 0)
                                return 0;
                            if ((fflags & 0x400) != 0 && ((fflags >> 6) & 1) == 0)
                                return 0;
                            if (KD(SRCS(pv)) == 2 || KD(SRCS(pv)) == 6)
                                return 0;
                            if (ItfUseOrDefInRange(pv, call, a) != 0)
                                return 0;
                            if (needExtra != 0 && ((fflags >> 6) & 1) == 0)
                                return 0;
                        }
                        left -= 4;
                    } while (left != 0);
                }
                if (NX(exc) != 0 /* 0x2c */ ) {
                    if (DSTS(exc) != 0 && ItfMovableInRange(ret, call, exc) == 0)
                        goto fail;
                }
                if (TF(Entry, 0x60, int) != 0 && PpLookForLocalRefs(call, 0, 0) != 0) {
fail:
                    TupFree(exc);
                    return 0;
                }
                PV(exc) = PV(ret);
                PV(ret) = exc;
                NX(exc) = ret;
                NX(PV(exc)) = exc;
                if (nbytes0 != 0) {
                    TUPLE* a = 0;
                    int left = nbytes0;
                    do {
                        TUPLE* pv;
                        TUPLE* l;
                        TUPLE* sl;
                        SYM* sym;
                        if (a == 0)
                            a = TF(entry, 0x24, TUPLE*);
                        else
                            a = NX(a);
                        while (KD(a) == 1 && LSYM(a)->kind == 1)
                            a = NX(a);
                        do {
                            pv = TupFindPrevLabelOrInstrBB(ret);
                        } while (OPC(pv) != OP_PUSH);
                        sl = SRCS(pv);
                        l = sl;
                        if (KD(sl) == 1 && LSYM(sl)->kind == 3 && LSYM(sl)->def != 0
                            && OPC(LSYM(sl)->def) == 1)
                            l = SRCS(LSYM(sl)->def);
                        sym = (l != 0 && KD(l) == 2) ? LSYM(l) : 0;
                        if (sym == 0 || sym->base != LSYM(a)->base
                            || LSYM(a)->offset < LSYM(l)->offset
                            || LSYM(l)->offset + LSYM(l)->size < LSYM(a)->offset + LSYM(a)->size) {
                            TUPLE* mv = TupMakeUnary(OP_MOV, TYW(pv), a, sl, TupInsertBefore, pv);
                            if (((TYW(a) ^ TYW(mv)) & 0xfff) != 0) {
                                SYM* as = LSYM(a);
                                unsigned char sv = as->fl5;
                                as->fl5 &= 0xdf;
                                SzoRetypeLeaf(DSTS(mv), TYW(mv), 0);
                                as->fl5 = (as->fl5 & 0xdf) | (sv & 0x20);
                            }
                            if (TupReadsVolatile(a) != 0 || TupReadsVolatile(SRCS(mv)) != 0)
                                TupVolatilize(mv, 0);
                            TupRemove(pv);
                        } else
                            SduRemoveNoEffect(pv, 1);
                        if (KD(a) == 2) {
                            if (side == 0)
                                side = TupMakeExcept(OP_SIDEEFF, 0x1004);
                            TupAppendSrc(side, a);
                        }
                        left -= 4;
                    } while (left != 0);
                    if (TF(Entry, 0x60, int) != 0)
                        PpLookForLocalRefs(exc, call, 1);
                }
                if (needTail != 0)
                    PpCallRetToJmpHelper(call, 0, call, 1, &exc, &sawExit, &needTail, &needExtra);
                goto build;
            }
            ret = NX(ret);
            if (ret == 0)
                return 0;
        }
    } else if (nbytes == 0 && (nx = TupFindNextBB(call, 0x12)) != 0) {
        // the callee never returns (noreturn): only padding / one ret follows
        while (OPC(nx) == OP_PAD) {
            nx = TupFindNextBB(call, 0x12);
            if (nx == 0)
                return 0;
        }
        if (OPC(nx) == OP_RETN) {
            for (nx = TupFindNextBB(call, 0x12); nx != 0 && OPC(nx) == OP_PAD; nx = TupFindNextBB(nx, 0x12)) {
                TUPLE* u;
                TupUnlink(nx);
                u = nx;
                PV(u) = PV(call);
                PV(call) = u;
                NX(u) = call;
                NX(PV(u)) = u;
            }
            sawExit = 1;
            ret = call;
build:
            if (isPush)
                TupRemove(NX(call));
            br = TupMakeBranch(0x10, 0, SRCS(call), 0, 0, TupInsertBefore, call);
            if (DebugCallSiteInfo != 0 && Wvm_flag == 0 && (Module->flags44c & 0x2000) != 0)
                TF(br, 0x34, int) = TF(call, 0x38, int);
            TupRemoveSrc(call, SRCS(call));
            {
                TUPLE* l = SRCS(br);
                TUPLE* last = 0;
                while (l != 0) {
                    last = l;
                    l = NX(l);
                }
                NX(last) = SRCS(call);
                SRCS(call) = 0;
            }
            if (side != 0) {
                TUPLE* l = SRCS(side);
                while (l != 0) {
                    TUPLE* n2 = NX(l);
                    l->u.leaf.lflags |= 0x40;
                    TupAppendSrc(br, l);
                    l = n2;
                }
                TupFree(side);
            }
            DSTS(br) = DSTS(call);
            if (TupHasVolatile(br))
                TupVolatilize(br, 0);
            {
                TUPLE* l;
                for (l = DSTS(br); l != 0; l = NX(l)) {
                    if (ISREGKIND(l) && LSYM(l)->def != 0) {
                        SYM* s = LSYM(l);
                        if (s->base->equivNext == 0)
                            s->def = 0;
                        else
                            SymSetSyDef(s, 0);
                    }
                }
            }
            DSTS(call) = 0;
            if (needTail != 0) {
                TUPLE* lab = TupFindPrevLabelOrInstr(ret);
                FgMakeGoto(TupFindOrMakeAnAdjacentLabel(lab), lab);
            }
            if (exc != 0)
                TupRemove(exc);
            if (sawExit == 0)
                TupRemove(ret);
            TupRemove(call);
            return br;
        }
    }
    return 0;
}

// 10c5d6f0  does the call (its src/dst leaves) refer to an address-taken stack slot (a param/local)?
int __fastcall PpCallTupleReferencesStack(TUPLE* call, int nbytes)
{
    TUPLE* l;
    int inDst;

    if (FHasAddressTakenLocals == 0)
        return 0;
    l = SRCS(call);
    inDst = 0;
    for (;;) {
        if (l == 0) {
            if (inDst)
                return 0;
            l = DSTS(call);
            inDst = 1;
            if (l == 0)
                return 0;
        }
        if (KD(l) == 0xc) {
            unsigned pas = TF(l, 0x18, unsigned);
            struct PASNODE* n;
            struct PASNODE* resume;
            if (pas >= NextPasIndex)
                pas = PASMap[pas - NextPasIndex].pas;
            n = (struct PASNODE*)PointsAtSets[pas];
            resume = 0;
            while (n != 0) {
                for (;;) {
                    struct PASNODE* cur = n;
                    SYM* s = *(SYM**)((char*)cur + 4);
                    if (s->kind == 0xc) {
                        resume = cur;
                        cur = (struct PASNODE*)TF(s, 0x34, void*);
                        if (cur == 0) {
                            n = *(struct PASNODE**)resume;
                            goto outer;
                        }
                        s = *(SYM**)((char*)cur + 4);
                    }
                    if ((s->kind == 4 || s->kind == 5)
                        && ((nbytes != 0 || s->ssr == 0 || s->ssr->offset < 0)
                            || (Entry->flags & 0x1c) != 0))
                        return 1;
                    n = *(struct PASNODE**)cur;
                    if (n == 0)
                        break;
                }
                if (resume == 0)
                    break;
                n = *(struct PASNODE**)resume;
                resume = 0;
outer:          ;
            }
        }
        l = NX(l);
    }
}

// 10c5d7f0  regs: start eax. Walks the tuples after the call up to the ret/block end, classifying them (copies
// the ones that must be kept into *anchor when copy != 0).
TUPLE* __fastcall PpCallRetToJmpHelper(TUPLE* start, TUPLE* unused, TUPLE* call, int copy, TUPLE** anchor,
                                       int* sawExit, int* needTail, int* needExtra)
{
    TUPLE* t = NX(start);
    unsigned depth = 0;

    for (;; t = NX(t)) {
        unsigned op;
        if (KD(t) == 0x1a)
            return t;
        if (KD(t) == 0x1b) {
            *sawExit = 1;
            continue;
        }
        op = OPC(t);
        if (op == 0x2f9) {
            if (copy != 0) {
                TUPLE* c = TupCopy(t);
                TUPLE* a = *anchor;
                PV(c) = PV(a);
                PV(a) = c;
                NX(c) = a;
                NX(PV(c)) = c;
            }
            continue;
        }
        if (!IS_INSTR(t))
            continue;
        if (((op == 1 || op == 0x11f || op == 0x1fd || op == 0x17f || op == 0x181 || op == 0x125 || op == 0x189)
             && KD(DSTS(t)) == 1 && KD(SRCS(t)) == 1 && LREG(DSTS(t)) == LREG(SRCS(t)))
            || op == OP_SIDEEFF) {
            TUPLE* l;
            for (l = SRCS(t); l != 0; l = NX(l)) {
                if (ISREGKIND(l) && LSYM(l)->def != 0) {
                    SYM* s = LSYM(l);
                    if (copy == 0)
                        *needTail = 1;
                    else if (s->base->equivNext == 0)
                        s->def = 0;
                    else
                        SymSetSyDef(s, 0);
                }
            }
            if (op == OP_SIDEEFF && copy != 0) {
                TUPLE* c = TupCopy(t);
                TUPLE* a = *anchor;
                PV(c) = PV(a);
                PV(a) = c;
                NX(c) = a;
                NX(PV(c)) = c;
            }
        } else if (KD(t) == 0x12 && TF(t, 0x30, int) == 0 && op != OP_PAD
                   && (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409)
                   && TupHasBranchLabel(t) != 0 && op != OP_RETN && op != 0x2c5) {
            if (depth++ >= 5)
                return 0;
            t = *(TUPLE**)((char*)LSYM(SRCS(t)) + 0x33);
            *needExtra = 1;
        } else if (op == 0xb9) {
            if (copy == 0) {
                TupAppendDst(*anchor, 0);
                *needTail = 1;
            } else {
                TUPLE* c = TupCopy(t);
                TUPLE* a = *anchor;
                PV(c) = PV(a);
                PV(a) = c;
                NX(c) = a;
                NX(PV(c)) = c;
            }
        } else if ((Function->flags & 0x100) == 0 && op == 0x2d && KD(DSTS(t)) == 1
                   && LREG(DSTS(t)) == &RegSym[REG_ESP]) {
            if (copy != 0) {
                TUPLE* c = TupCopy(t);
                PV(c) = PV(*anchor);
                PV(*anchor) = c;
                NX(c) = *anchor;
                NX(PV(c)) = c;
            } else
                *needTail = 1;
        } else {
            SYM* r;
            if (op != 0xc)
                return t;
            if (KD(DSTS(t)) != 1)
                return t;
            r = LREG(DSTS(t));
            if (r->kind != 1 || r != &RegSym[REG_EBP])
                return t;
            if ((Function->flags & 0x40) != 0)
                return t;
            if (KD(SRCS(call)) == 2) {
                int o = SRCS(call)->u.reg.l.h.opcode;
                if (o == 0x27a || o == 0x27e)
                    return t;
            }
            if (copy == 0) {
                *needTail = 1;
                *needExtra = 1;
                continue;
            } else {
                TUPLE* c = TupCopy(t);
                PV(c) = PV(call);
                PV(call) = c;
                NX(c) = call;
                NX(PV(c)) = c;
            }
        }
    }
}

// 10c5db10  regs: from ebx. Looks through [from, to] for frame-local references the tail call would invalidate;
// with move != 0 hoists the movable "mov local, x" copies to `from`.
int __fastcall PpLookForLocalRefs(TUPLE* from, TUPLE* to, int move)
{
    TUPLE* t = from;
    TUPLE* nx;
    TUPLE* l;
    int inDst;

    for (;;) {
        unsigned op;
        if (t == 0)
            return 0;
        nx = NX(t);
        op = OPC(t);
        if (op != 1 && op != 0x11f && op != 0x1fd && op != 0x17f && op != 0x181 && op != 0x125 && op != 0x189) {
            l = SRCS(t);
            inDst = 0;
            for (;;) {
                if (l == 0) {
                    if (inDst++)
                        break;
                    l = DSTS(t);
                    if (l == 0)
                        break;
                }
                if (KD(l) == 2) {
                    SYM* s = LSYM(l);
                    unsigned char k = s->kind;
                    if (k == 3 || k == 4 || k == 6) {
                        int off;
                        if (k == 3)
                            off = s->base->u28.frameOff;
                        else if (k == 4)
                            off = s->base->ssr->offset;
                        else
                            return 1;
                        if (off < 1)
                            return 1;
                    }
                }
                l = NX(l);
            }
        } else if (KD(SRCS(t)) == 2) {
            SYM* s = LSYM(SRCS(t));
            if (s->kind == 4 || s->kind == 3) {
                if (move == 0) {
                    if (ItfMovableInRange(from, PV(t), t) == 0)
                        return 1;
                } else {
                    // unlink t and reinsert it before `from`
                    if (PV(t) != 0)
                        NX(PV(t)) = nx;
                    if (NX(t) != 0)
                        PV(NX(t)) = PV(t);
                    PV(t) = 0;
                    NX(t) = 0;
                    PV(t) = PV(from);
                    PV(from) = t;
                    NX(t) = from;
                    NX(PV(t)) = t;
                }
            }
        }
        if (t == to)
            return 0;
        t = nx;
    }
}
