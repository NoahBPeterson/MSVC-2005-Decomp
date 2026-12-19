// c2.dll question.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\question.obj, source P2\question.c): lowering of
// the ?: operator (OPQUESTION: `dst = cond ? a : b`, cc in TQUESTION.cc) without jumps. Two strategies are priced
// and the cheaper wins: FindSetccPattern (setcc plus a few ALU ops: neg, add, and, lea) and FindSbbPattern
// (cmp, sbb/adc, ...). QuestionLower applies the winner; QuesNoJumpsNeeded asks whether either is cheap enough.
// First draft from the Ghidra decompile and the case-table disassembly; functions in original address order.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"question.c"

/* ---- il.h: tuple access shorthands ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TYP(t)      ((t)->u.h.type)
#define TSIZE(t)    (TYP(t) & 0xfff)
#define TCLASS(t)   (TYP(t) & 0xf000)
#define LEAF_SYM(l) ((l)->u.reg.sym)
#define IS_SYMLEAF(l) (((1u << K(l)) & 6u) != 0)             // the original tests (1 << kind) & 6
#define QCC(t)      ((t)->u.q.cc)                           // TQUESTION.cc at +0x30
#define FLAGS_SYM   (&RegSym[117])                          // 0x10d0cb50 the condition-code pseudo register
#define OP_ADD_X86  0x2d
#define OP_AND_X86  0x2e
#define OP_SUB_X86  0x32
#define OP_NEG_X86  0x1e
#define OP_LEA_X86  0x12

/* ---- tables in .rdata (question.obj's own) ---- */

/* ---- other modules' functions called here ---- */

/* ---- question.obj (c2sigs question order) ---- */

#pragma inline_depth(0)
// 10c5dc60 (151 bytes)  regs: t esi.  Is a jump-free lowering of the ?: at t cheap enough (<= the table limit,
// by /Ot or /Os)?  Both operand types must be integers of at most 4 bytes.
TUPLE* __fastcall FindSbbPattern(TUPLE* t, int doit, unsigned long* cost, int flag);
TUPLE* __fastcall FindSetccPattern(TUPLE* t, int doit, unsigned long* cost, int flag);
int __fastcall QuesNoJumpsNeeded(TUPLE* t)
{
    unsigned short ty = TYP(t);
    unsigned long costs[3];
    if (((1 << (ty >> 12)) & 0x1e) && (ty & 0xfff) <= 4) {
        ty = TYP(LEAF_SYM(SRC(t))->def);
        if (((1 << (ty >> 12)) & 0x1e) && (ty & 0xfff) <= 4) {
            FindSbbPattern(t, 0, &costs[1], 1);
            FindSetccPattern(t, 0, &costs[2], 1);
            {
                unsigned limit = ((const unsigned char*)QuesCostExtra)[0x0 + (Speed == 0)];   // 0x10cdf0a0
                if (costs[1] <= limit || costs[2] <= limit)
                    return 1;
            }
        }
    }
    return 0;
}

// @ 0x10c5dd00
TUPLE* __fastcall QuestionLower(TUPLE* t)
{
    unsigned long costs[3];
    FindSbbPattern(t, 0, &costs[1], 0);
    FindSetccPattern(t, 0, &costs[2], 0);
    if (costs[1] <= costs[2])
        return FindSbbPattern(t, 1, &costs[1], 0);
    return FindSetccPattern(t, 1, &costs[2], 0);
}

#pragma inline_depth()
// 10c5dd50 (1824 bytes)  Price (doit == 0, result in *cost) or emit (doit != 0) the setcc strategy for the ?: t:
// `dst = setcc(cond)` followed by neg / add / and / lea per pattern. Returns the replacement instruction.
TUPLE* __fastcall FindSetccPattern(TUPLE* t, int doit, unsigned long* cost, int flag)
{
    TUPLE* dst;
    TUPLE* cond;
    TUPLE* armA;
    TUPLE* armB;
    TUPLE* first;           // the arm the setcc result corresponds to
    TUPLE* second;
    TUPLE* zext = 0;
    TUPLE* res;
    TUPLE* setcc;
    int swap = 0;
    unsigned pat;           // pattern number (cost table index; 5..0xd emit different code)
    unsigned char cc;
    unsigned size;
    int v1, v2, diff;
    int enc;
    *cost = 500;
    dst = DST(t);
    if ((!IS_SYMLEAF(dst) || !LEAF_SYM(dst)->def) && doit) {
        unsigned short ty = TYP(dst);
        SYM* tmp = SymMakeTmpReg(ty);
        TUPLE* nl = TupAlloc(TK_REG);
        TYP(nl) = ty;
        nl->u.reg.sym = tmp;
        nl->u.reg.reg = tmp;
        OPC(nl) = OPREG;
        TupMakeUnary(OP_MOV, ty, dst, nl, TupInsertAfter, t);   // dst = tmp after the ?:
        TupReplaceDst(t, dst, nl);
        if (tmp->base->def == 0)
            tmp->def = t;
        else
            SymSetSyDef(tmp, t);
        dst = nl;
    }
    cond = SRC(t);
    armA = NEXT(cond);
    armB = NEXT(armA);
    if (!QuesSccArmsSimple(armA, armB, &swap, doit) && doit == flag)
        return 0;
    cc = QCC(t);
    if (doit && LEAF_SYM(cond)->kind == 3 && LEAF_SYM(cond)->def && (TYP(LEAF_SYM(cond)->def) & 0xf000) == 0x2000)
        cc = TupCCUnsigned[cc];
    size = TSIZE(dst);
    if (size == 2)
        size = 4;
    if (K(armA) == TK_ICONST && K(armB) == TK_ICONST) {
        v1 = (int)TupFixIval(armA->u.icon.value, 0);
        v2 = (int)TupFixIval(armB->u.icon.value, 0);
        if ((unsigned)(v1 + 1) < 4 && (unsigned)(v2 + 1) < 4) {
            const SETCCPAT* e = &SetccPatTab[v2 + v1 * 4];
            if (e->pat != 0) {
                pat = e->pat;
                swap = e->swap;
                goto have_pat;
            }
        }
        diff = v1 - v2;
        {
            unsigned ad = diff < 0 ? -diff : diff;
            if (ad == 1) {
                pat = 9;                    // arms differ by one: setcc + const
                if (!((v2 <= v1 || (v2 == 0x7fffffff && v1 == (int)0x80000000)) && !(v1 == 0x7fffffff && v2 == (int)0x80000000)))
                    swap = !swap;
                goto have_pat;
            }
            if (v1 != 0 && v2 != 0) {
                if (ad - 1 < 8 && (ad & (ad - 1)) == 0) {
                    pat = 0xd;              // lea reg,[reg*scale + base]
                    if (diff < 0)
                        cc = TupCCInverse[cc];
                } else {
                    cc = TupCCInverse[cc];
                    pat = 0xc;              // neg / and / add
                }
                goto have_pat;
            }
        }
    }
    pat = 10;                               // general: neg, and mask, add
have_pat:
    if (swap) {
        TUPLE* tmp = armA;
        cc = TupCCInverse[cc];
        armA = armB;
        armB = tmp;
    }
    first = armA;
    second = armB;
    if (K(first) == TK_ICONST)
        v1 = (int)TupFixIval(first->u.icon.value, 0);
    if (K(second) == TK_ICONST)
        v2 = (int)TupFixIval(second->u.icon.value, 0);
    *cost = QuesCostTab[pat * 2 + (Speed == 0)];
    if (size != 1)
        *cost = QuesCostExtra[2 + (Speed == 0)] + *cost;
    if (Speed == 0 && pat == 10 && TSIZE(second) != 1)
        *cost += 4;
    if (!doit)
        return 0;
    if (size != 1) {
        TUPLE* z = TupMakeIntConst(TYP(cond), 0);
        zext = TupMakeTmpUnary(OP_MOV, TYP(z), z, TupInsertBefore, t);     // zero the full register first
        DST(zext)->u.reg.reg = dst->u.reg.reg;
    }
    enc = TupCCEncode[cc];
    {
        // build `setcc r8` (byte register of the destination, or a new byte temp)
        TUPLE* r8;
        if (pat == 5) {
            r8 = 0;     // byteopr(dst, enc, 0) in the original: the byte part of the destination register
        } else {
            SYM* s = SymAlloc(3);
            s->ty = 0x1001;
            s->size = 1;
            s->kind = 3;
            s->base = s;
            *(u8*)&s->alignCode = 1;
            r8 = TupAlloc(TK_REG);
            r8->u.reg.sym = s;
            r8->u.reg.reg = s;
            OPC(r8) = OPREG;
            TYP(r8) = 0x1001;
            r8->u.reg.reg = dst->u.reg.reg;
        }
        setcc = TupMakeUnary(MdCCToSetccInstr[enc], 0x1001, r8, 0, TupInsertBefore, t);
        if (LEAF_SYM(r8)->base->def == 0)
            LEAF_SYM(r8)->def = setcc;
        else
            SymSetSyDef(LEAF_SYM(r8), setcc);
    }
    LoUseSdsuCC(SRC(setcc), setcc);
    if (zext)
        TupAppendSrc(setcc, zext);
    switch (pat) {
    case 5:
        res = setcc;
        break;
    case 7:
    case 8:
        // arms (0,1)/(1,0)...: neg / not / dec of the setcc result
        res = TupMakeUnary(QuesOpcodeTab[pat], TYP(dst), 0,
                           SzoMakeRetypeLeaf(DST(setcc), (unsigned short)size, 0), 0, 0);
        break;
    case 9:
        // arms differ by one: add the constant to the setcc result
        res = TupMakeBinary(OP_ADD_X86, TYP(dst), 0, SzoMakeRetypeLeaf(DST(setcc), (unsigned short)size, 0),
                            TupMakeIntConst(TYP(dst), v2), TupInsertAfter, t);
        break;
    case 10:
        // neg, and with the difference mask, add
        res = TupMakeTmpUnary(OP_NEG_X86, TYP(dst), SzoMakeRetypeLeaf(DST(setcc), (unsigned short)size, 0), TupInsertAfter, t);
        res = TupMakeBinary(OP_AND_X86, TYP(dst), 0, SzoMakeRetypeLeaf(DST(res), TYP(t), 0),
                            SzoMakeRetypeLeaf(armA, TYP(t), 0), 0, 0);
        if (TSIZE(t) < 4 && SzoLeafChangeable(res, 4))
            SzoResizeInstr(res, 4);
        break;
    case 0xc:
        // neg; and (a - b); add b
        res = TupMakeTmpUnary(OP_NEG_X86, TYP(dst), SzoMakeRetypeLeaf(DST(setcc), (unsigned short)size, 0), TupInsertAfter, t);
        res = TupMakeTmpBinary(OP_AND_X86, TYP(dst), DST(res), TupMakeIntConst(TYP(dst), v1 - v2), TupInsertAfter, t);
        res = TupMakeBinary(OP_ADD_X86, TYP(dst), 0, SzoMakeRetypeLeaf(DST(res), TYP(dst), 0),
                            TupMakeIntConst(TYP(dst), v2), TupInsertAfter, t);
        if (TSIZE(t) < 4 && SzoLeafChangeable(res, 4))
            SzoResizeInstr(res, 4);
        break;
    case 0xd: {
        // lea dst, [setcc*scale + base] where scale = |v1 - v2|
        unsigned ad = diff < 0 ? -diff : diff;
        TUPLE* ea;
        if (diff < 0) {
            int tv = v1; v1 = v2; v2 = tv;
            ad = v1 - v2;
        }
        ea = TupMakeEa(0x27f, 0x1004, 0, v2, SzoMakeRetypeLeaf(DST(setcc), 0x1004, 0), 0);
        ea->u.leaf.lflags = (ea->u.leaf.lflags & ~0xf) | (ad < 8 ? ad >> 1 : 3);   // scale log2
        SzoMakeRetypeLeaf(DST(setcc), 0x1004, 0);
        res = TupMakeUnary(OP_LEA_X86, 0x1004, 0, ea, TupInsertAfter, t);
        break;
    }
    default:
        res = setcc;
        break;
    }
    if (pat != 5) {
        TUPLE* d = DST(res);
        if (LEAF_SYM(d)->base->def == 0)
            LEAF_SYM(d)->def = res;
        else
            SymSetSyDef(LEAF_SYM(d), res);
    }
    // unlink the old ?: and free it
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
    return res;
}

// 10c5e470 (1848 bytes)  Same for the cmp/sbb strategy: the ?: condition is a single-def temp defined by a
// cmp/test; encode the arms with sbb/adc/neg/and/add depending on the constants, cc 1..6 (or 7..0xf for the
// special forms), arms swapped as needed. Returns the replacement instruction.
TUPLE* __fastcall FindSbbPattern(TUPLE* t, int doit, unsigned long* cost, int flag)
{
    TUPLE* dst;
    TUPLE* cond;
    TUPLE* cmp;
    TUPLE* armA;
    TUPLE* armB;
    TUPLE* a1;
    TUPLE* a2;
    TUPLE* result = 0;
    TUPLE* sub = 0;
    unsigned char cc;
    unsigned short ty;
    unsigned size;
    int swap = 0;
    int needSrc1 = 0, needSrc2 = 0;
    int kind;
    int v1, v2;
    unsigned op = 0x274;
    *cost = 500;
    dst = DST(t);
    if ((!IS_SYMLEAF(dst) || !LEAF_SYM(dst)->def) && doit) {
        unsigned short dty = TYP(dst);
        SYM* tmp = SymMakeTmpReg(dty);
        TUPLE* nl = TupAlloc(TK_REG);
        TYP(nl) = dty;
        nl->u.reg.sym = tmp;
        nl->u.reg.reg = tmp;
        OPC(nl) = OPREG;
        TupMakeUnary(OP_MOV, dty, dst, nl, TupInsertAfter, t);
        TupReplaceDst(t, dst, nl);
        if (tmp->base->def == 0)
            tmp->def = t;
        else
            SymSetSyDef(tmp, t);
        dst = nl;
    }
    cond = SRC(t);
    cc = QCC(t);
    armA = NEXT(cond);
    armB = NEXT(armA);
    if (!QuesSbbArmsSimple(armB, armA, &cc, &swap, doit) && !doit)
        return 0;
    ty = TYP(dst);
    size = ty & 0xfff;
    if (size == 2)
        ty = 0x1004;
    cmp = LEAF_SYM(cond)->def;
    if (OPC(cmp) != 0x2f && OPC(cmp) != 0x2b6)
        return 0;
    if (doit) {
        DST(cmp)->u.reg.reg = FLAGS_SYM;
        cond->u.reg.reg = FLAGS_SYM;
    }
    a1 = armA;
    a2 = armB;
    if (cc == CC_EQ || cc == CC_NE) {
        if (cc == CC_EQ)
            swap = 1;
        goto cmp_operands;
    }
    if ((TYP(cmp) & 0xf000) != 0x2000)
        return 0;
    switch (cc) {
    case CC_LT:
        goto no_swap;
    case CC_GT:
        break;                      // swap the compare operands
    case CC_LE:
        swap = 1;
        break;                      // swap operands and arms
    case CC_GE:
        goto swap_arms;
    case CC_ULT:
        goto finish;                // arms already in place
    }
    // swap the two compare operands (cmp b,a)
    if (doit) {
        TUPLE* s0 = SRC(cmp);
        TUPLE* s1 = NEXT(s0);
        SRC(cmp) = s1;
        NEXT(s1) = s0;
        NEXT(s0) = 0;
    }
    if (K(SRC(cmp)) == TK_ICONST) {
        if (doit) {
            TUPLE* r = LoLdsrcTmpreg(1, cmp, SRC(cmp), &RegSym[0]);
            TupReplaceSrc(cmp, SRC(cmp), r);
        }
        needSrc1 = 1;
    }
    goto after_cmp;
cmp_operands:
    {
        TUPLE* s0 = SRC(cmp);
        needSrc2 = 1;
        if (!IS_SYMLEAF(s0) || !LEAF_SYM(s0)->def) {
            if (doit) {
                TUPLE* r = LoLdsrcTmpreg(1, cmp, s0, &RegSym[0]);
                TupReplaceSrc(cmp, SRC(cmp), r);
            }
            needSrc1 = 1;
        }
        if (K(NEXT(SRC(cmp))) == TK_ICONST && NEXT(SRC(cmp))->u.icon.value == 0) {
            if (doit) {
                TUPLE* c = TupCopy(cmp);
                TupRemove(cmp);
                (void)c;
            }
            needSrc2 = 0;
        }
        if (!doit) {
            TUPLE* s1 = SRC(cmp);
            if ((K(s1) == TK_ICONST && s1->u.icon.value == 1)
                || (K(NEXT(s1)) == TK_ICONST && NEXT(s1)->u.icon.value == 1))
                needSrc2 = 0;
        } else {
            if (needSrc2) {
                TUPLE* tmp;
                OPC(cmp) = OP_SUB_X86;
                tmp = TupMakeTmpReg(TYP(DST(cmp)));
                TupReplaceDst(cmp, DST(cmp), tmp);
                LEAF_SYM(tmp)->def = cmp;
            }
            sub = TupMakeTmpUnary(0x23, TYP(dst), 0, TupInsertBefore, t);
            TupAppendDst(sub, DST(cmp));
            LEAF_SYM(cond)->def = sub;
        }
    }
    goto after_cmp;
no_swap:
swap_arms:
    if (swap) {
        TUPLE* tmp = a1; a1 = a2; a2 = tmp;
    }
after_cmp:
finish:
    // classify the arms into a pattern kind 0xf..0x17 (cost table index)
    if (K(a1) == TK_ICONST) {
        if (K(a2) == TK_ICONST) {
            v1 = (int)TupFixIval(a1->u.icon.value, 0);
            v2 = (int)TupFixIval(a2->u.icon.value, 0);
            if (v1 == -1 && v2 == 0)
                kind = 0xf;
            else if (v1 == 1 && v2 == 0)
                kind = 0x11;
            else if (v1 == 0 && v2 == -1) {
                kind = 0x12;
                op = 0x23;
            }
            else if (v1 == 0 && v2 == 1)
                kind = 0x10;
            else if (v1 == v2 - 1)
                kind = 0x13;
            else if (v1 == v2 + 1) {
                kind = 0x15;
                op = 0x23;
            }
            else if (v2 == 0)
                kind = 0x14;
            else
                kind = 0x17;
        } else
            kind = 0x16;
    } else
        kind = 0x14;
    *cost = QuesCostExtra[0 + (Speed == 0)] * needSrc1 + QuesCostExtra[8 + (Speed == 0)] * needSrc2
            + QuesCostTab[kind * 2 + (Speed == 0)];
    if (!doit)
        return 0;
    if (kind == 0xf) {
        TUPLE* u = TupMakeUnary(OP_MOV, ty, 0, SzoMakeRetypeLeaf(dst, ty, 0), 0, 0);
        LEAF_SYM(dst)->def = u;
        result = u;
    } else {
        result = TupMakeTmpUnary(0x1cc, ty, DST(sub ? sub : cmp), TupInsertBefore, t);
    }
    if (sub) {
        TupAppendSrc(result, sub);
        LEAF_SYM(DST(result))->def = result;
    }
    LoUseSdsuCC(SRC(result), result);
    // per-kind tail (jump table 0x10c5eb84): emit the neg/and/add/lea fix-up for the arms
    switch (kind) {
    case 0x10: case 0x11:
        result = TupMakeUnary(QuesOpcodeTab[kind], ty, DST(t), SzoMakeRetypeLeaf(DST(result), ty, 0), TupInsertBefore, t);
        break;
    case 0x12: case 0x14: case 0x16:
        result = TupMakeTmpUnary(op, ty, DST(t), TupInsertBefore, t);
        result = TupMakeBinary(OP_ADD_X86, ty, 0, DST(result), SzoMakeRetypeLeaf(a2, ty, 0), TupInsertBefore, t);
        break;
    case 0x13: case 0x15:
        result = TupMakeBinary(QuesOpcodeTab[kind], TYP(DST(result)), DST(t),
                               SzoMakeRetypeLeaf(DST(result), TYP(DST(result)), 0),
                               SzoMakeRetypeLeaf(a1, TYP(DST(result)), 0), TupInsertBefore, t);
        if (TSIZE(DST(result)) < 4 && SzoLeafChangeable(result, 4))
            SzoResizeInstr(result, 4);
        break;
    case 0x17:
        result = TupMakeTmpUnary(OP_NEG_X86, ty, DST(t), TupInsertBefore, t);
        result = TupMakeTmpBinary(OP_AND_X86, ty, DST(result), TupMakeIntConst(ty, v1 - v2), TupInsertBefore, t);
        result = TupMakeBinary(OP_ADD_X86, ty, 0, SzoMakeRetypeLeaf(DST(result), ty, 0),
                               TupMakeIntConst(ty, v2), TupInsertBefore, t);
        break;
    // 0xf: the result was built above
    }
    {
        TUPLE* d = DST(result);
        if (LEAF_SYM(d)->base->def == 0)
            LEAF_SYM(d)->def = result;
        else
            SymSetSyDef(LEAF_SYM(d), result);
    }
    LoLinkTmpregs(result, 0);
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
    if (swap)
        LoLegalizeTuple(result);
    return result;
}

// 10c5ebb0 (147 bytes)  regs: armA eax, armB esi, doit edi.  Are the arms simple enough for setcc (constants 0/1 or
// a value that needs no register)?  *swap = 1 when the arms must be exchanged.
int __fastcall QuesSccArmsSimple(TUPLE* armB, TUPLE* armA, int* swap, int doit)
{
    if (K(armB) != TK_ICONST) {
        if (Speed != 0 && IS_SYMLEAF(armB) && LEAF_SYM(armB)->def && doit)
            return 0;
        if (K(armA) == TK_ICONST && (int)armA->u.icon.value == 0) {
            *swap = 1;
            return 1;
        }
        return 0;
    }
    if (K(armA) != TK_ICONST) {
        if (Speed != 0 && IS_SYMLEAF(armA) && LEAF_SYM(armA)->def && doit)
            return 0;
        return (int)armB->u.icon.value == 0;
    }
    if ((int)armA->u.icon.value != 0)
        return 1;
    if ((int)armB->u.icon.value == 1)
        return 1;
    *swap = 1;
    return 1;
}

// 10c5ec50 (114 bytes)  regs: armA eax, armB esi, doit edi.  Same question for the sbb strategy.
int __fastcall QuesSbbArmsSimple(TUPLE* armA, TUPLE* armB, unsigned char* cc, int* swap, int doit)
{
    if (K(armB) != TK_ICONST) {
        if ((Speed == 0 || !IS_SYMLEAF(armB) || !LEAF_SYM(armB)->def || !doit)
            && K(armA) == TK_ICONST && (int)armA->u.icon.value == 0)
            goto ret1;
        return 0;
    }
    if (K(armA) != TK_ICONST) {
        if (Speed == 0 || !IS_SYMLEAF(armA) || !LEAF_SYM(armA)->def || !doit)
            return (int)armB->u.icon.value == 0;
        return 0;
    }
ret1:
    return 1;
}
