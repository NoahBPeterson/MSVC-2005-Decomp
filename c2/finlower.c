// c2.dll finlower.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\finlower.obj): final lowering, run on the
// x86 tuples just before register allocation is finished and code is emitted. Peepholes that need the final
// register assignment: mov 0 -> xor, lea -> mov, add/sub 1 -> inc/dec, add/sub esp chains and push/pop forms
// (LoFinalStackOpt), shl -> add, sahf -> test ah, CMOV conversion of short if-blocks, FP operand canonical forms
// (through lowerflt/fppeeps), and the removal of the stream markers that have no machine form
// (LoFinishFinalLower). Source: P2\finlower.cpp (names from 15.00).
// First draft: functions are in the original's address order, each with its VA. Parameter order follows the 15.00
// C++ signatures (tools/c2sigs.py finlower); registers the original used are in `regs:` comments.
// Register numbers are RegSym[] indices: 2 ecx, 4 frame reg (ebp-like), 5 esp, 0x2f/0x30 st0/st1,
// 0x75 the flags register, 0x7d/0x7f other status registers (FP status / control word).
// [I] = inferred from the disassembly only.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4005 4142 4214 4100)

// raw field access for fields il.h does not name [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))

// FUNC +0x70: the function's current "last real instruction" slot LoFinalLower clears when it deletes that
// tuple (sub esp,4 -> push) [il.h FUNC, unnamed]
#define FUNC_F70(f)         (*(TUPLE**)((char*)(f) + 0x70))
// FUNC +0xac bit 0x10000 (byte 0xae bit 0): SdsuIsValid is set again at the end of LoFinalLower [il.h FUNCF_*]
#define FUNCF_SDSU          0x00010000u
// CGNODE.flags (+0xb3) bit 0x100000 [il.h CGNODE]
#define CGF_B3_100000       0x00100000u
// TCALL.callflags (+0x3e) is typed; TCALL.f30 is the byte count the callee pops [tuple.h/il.h TCALL]
// TBRANCH low bit of byte +0x0b: the condition is inverted [tuple.h CCBITS]
#define BR_INVERTED(t)      (AT8(t, 0x0b) & 1)

// functions of other modules [c2.h, per obj]
// ---- cgintrin.obj / except.obj / misc.obj / pogomd.obj

// tuple accessors (local shorthand)
#define T_K(t)      ((t)->u.h.kind)
#define T_OP(t)     ((t)->u.h.opcode)
#define T_TY(t)     ((t)->u.h.type)
#define T_SZ(t)     ((t)->u.h.type & 0xfff)
#define T_NX(t)     ((t)->u.h.next)
#define T_PV(t)     ((t)->u.ins.prev)
#define T_SRC(t)    ((t)->u.instr.src)
#define T_DST(t)    ((t)->u.instr.dst)
#define T_SRC2(t)   (T_NX(T_SRC(t)))            // the second source (the constant of `add r, imm`)
#define T_LO(l)     ((int)(l)->u.icon.value)
#define T_REG(l)    ((l)->u.reg.reg)            // physical register / reg symbol of a leaf (+0x1c)
#define T_SYM(l)    ((l)->u.reg.sym)            // +0x18
#define T_ISINSTR(t) ((t)->u.h.iflags & 1)
#define T_LPREV(l)  ((l)->u.leaf.pair)          // leaf operand lists keep the back link at +0x10
// leaf is the physical register RegSym[n]
#define T_ISREG(l, n)   (T_K(l) == TK_REG && T_REG(l)->kind == SK_REG && T_REG(l)->key == (n))
#define T_ISREGSYM(l, s) (T_K(l) == TK_REG && T_REG(l) == (s))
#define T_SYMLEAF(l)    (TKBIT(l) & TK_SYMREF_MASK)    // TK_REG or TK_SYM
#define T_ESP       (&RegSym[5])
#define T_FLAGS     (&RegSym[0x75])

// inlined FbvTestBit (the original LTCG-inlines it here; BIT_masks is bitvect.obj's 0x10cf65e8 table)
#define FBV_TEST(n, v)  (((v)->bits[(unsigned)(n) >> 6] & BIT_masks[(unsigned)(n) & 63]) != 0)

#define R_ST0   0x2f
#define R_ST1   0x30

// unlink and free t without the stream bookkeeping TupRemove does (inlined by the original in LoFinishFinalLower /
// LoConvertCMOVBlock)
#define T_UNLINK_FREE(t)    do { T_NX(T_PV(t)) = T_NX(t); T_PV(T_NX(t)) = T_PV(t); TupFree(t); } while (0)

static TUPLE* FirstTup(FUNC* f)  { return T_NX(((BLOCK*)f->fg->g.first)->first); }
static TUPLE* EndTup(FUNC* f)    { return ((BLOCK*)f->fg->g.last)->end; }
static void SetLine(FUNC* f, TUPLE* t)
{
    if (t->u.ins.line != 0) {
        LineOffset = t->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
}

// 10c286c0 regs: n eax? (the shift count); true when a shift by n should be turned into n adds
int __fastcall LoFinalLeftShiftToAdd(int n)
{
    if (Globopt_flag != 0 && FWvmSafe == 0 && Speed != 0)
        return n <= 3;
    return 0;
}

// 10c286f0 removes the stream markers that have no machine form, and (under /Og) turns a jump to the epilogue
// into one to a shared exit label put before the OPEXIT
void __fastcall LoFinishFinalLower(FUNC* f)
{
    TUPLE* label = 0;
    TUPLE *t, *next, *end, *x;
    unsigned op;

    end = EndTup(f);
    t = FirstTup(f);
    while (t != end) {
        next = T_NX(t);
        if (!T_ISINSTR(t))
            goto cont;
        SetLine(f, t);
        op = T_OP(t);
        if (op <= 0x2d2) {
            if (op != 0x2d2) {
                if (op <= 0x2c7) {
                    if (op != 0x2c7) {
                        if (op == 0x10) {
                            if (Globopt_flag != 0 && FWvmSafe == 0 && TupHasBranchLabel(t) == 0
                                && T_K(T_SRC(t)) == TK_CODEADDR) {
                                if (label == 0)
                                    label = TupMakeLabel(newlabel());
                                TupMakeBranch(0x2c7, 0, label, 0, 0, TupInsertAfter, t);
                            }
                            goto cont;
                        }
                        if (op == 0x2c6)
                            goto unlinkMarker;
                        goto cont;
                    }
                    if (Globopt_flag == 0 || FWvmSafe != 0) {
                        T_UNLINK_FREE(t);
                    } else {
                        if (label == 0)
                            label = TupMakeLabel(newlabel());
                        TupReplaceBranchTarget(t, label, 0);
                    }
                    goto cont;
                }
                if (op != 0x2cf)
                    goto cont;
                goto unlinkMarker;
            }
            goto unlinkMarker;
        }
        op -= 0x2d4;
        if (op > 0xc)
            goto cont;
        switch (op) {
        case 0x2d9 - 0x2d4:                          // OPSIDEEFFECT
            if (T_OP(next) != 0x2c1)
                TupRemove(t);
            goto cont;
        case 0x2df - 0x2d4:                          // OPEHTRY
            T_OP(t) = 0x274;
            T_UNLINK_FREE(t);
            goto cont;
        case 0x2e0 - 0x2d4:                          // OPCATCH
            if (PogoFlag != 0)
                PogoMdProbeCatch(t);
            goto unlinkMarker;
        case 0x2d4 - 0x2d4:
        case 0x2d7 - 0x2d4:
            break;
        default:
            goto cont;
        }
    unlinkMarker:
        if (!FWvmManagedNative || Wvm_flag)
            T_UNLINK_FREE(t);
    cont:
        t = next;
    }
    if (label != 0) {
        for (x = T_PV(EndTup(f)); x != 0 && T_K(x) != TK_EXIT; x = T_PV(x))
            ;
        T_LPREV(label) = 0;
        label->u.ins.prev = T_PV(x);
        T_PV(x) = label;
        T_NX(label) = x;
        T_NX(label->u.ins.prev) = label;
    }
}

// 10c28970 the final lowering pass over every instruction of the function
void __fastcall LoFinalLower(FUNC* f)
{
    SYM* pend = 0;                   // the SYM of the last flags temp defined by an instruction not yet used [I]
    TUPLE* movSrc = 0;               // source / destination of the last `mov reg, x` seen with no pending flags
    TUPLE* movDst = 0;
    TUPLE* flagLeaf = 0;
    TUPLE *t, *next, *end, *p, *q, *l;
    TUPLE* nxt;                      // where the next iteration continues (the original's local_1c)
    TUPLE* tmpuse;
    unsigned op;

    LoFinalStackOpt(f);
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        LoShortenLogicalInstrSize(f);
        SmdFixPartialStalls(f);
    }
    end = EndTup(f);
    t = FirstTup(f);
    SdsuIsValid = 0;
    goto test;

ascan:
    nxt = T_NX(t);
    if (!T_ISINSTR(t))
        goto next_tuple;
    loFixImplicitFCW(t);
    SetLine(f, t);
    // a use of the flags temp ends the pending state; a def of it starts one
    l = TupFindSrcRegInterf(t, T_FLAGS);
    if (l != 0 && (TKBIT(l) & 6) != 0 && T_SYM(l)->def != 0)
        pend = 0;
    l = TupFindDstRegInterf(t, T_FLAGS);
    if (l != 0 && (TKBIT(l) & 6) != 0 && T_SYM(l)->def != 0)
        pend = T_SYM(l);
    if (T_SRC(t) != 0) {
        LoRewriteOpscale(t, T_SRC(t));
        LoRewriteEBPOpindexed(t, T_SRC(t), 1);
        if (T_SRC2(t) != 0)
            LoRewriteEBPOpindexed(t, T_SRC2(t), 1);
    }
    if (T_DST(t) != 0)
        LoRewriteEBPOpindexed(t, T_DST(t), 0);

    op = T_OP(t);
    if (op > 0x108) {
        if (op > 0x269) {
            if (op - 0x294 < 0x46) {
                switch (op) {
                case 0x294:
                    goto next_tuple;
                case 0x298:                          // OPHARDINTRIN
                    if (CgiFinalLowerHardIntrin(t) != 0)
                        goto remove_t;
                    break;
                case 0x2d2:
                case 0x2d7:
                    if (op == 0x2d7)
                        AT32(t->u.eh.aux, 0x2c) = (unsigned)SehAddNBRefLabel(t);
                    else
                        AT32(t->u.eh.aux, 0x20) = (unsigned)SehAddNBRefLabel(t);
                    break;
                case 0x2d9:                              // OPSIDEEFFECT: pass its destination register on to the user
                    l = T_DST(t);
                    if (l != 0 && T_SYMLEAF(l) && T_SYM(l)->def != 0) {
                        tmpuse = TupFindUseSym(t, T_SYM(l), &q);
                        if (T_K(tmpuse) == TK_SWITCH || T_K(tmpuse) == TK_INTRINSIC || T_OP(tmpuse) == 0x298)
                            TupAppendDst(tmpuse, TupMakePhysReg(T_REG(T_DST(t))->key, T_TY(T_DST(t))));
                    }
                    break;
                }
            }
            goto do_noop;
        }
        if (op > 0x267)
            goto same_reg_mov;
        switch (op) {
        case 0x11f: case 0x125: case 0x17f: case 0x181: case 0x189: case 0x1fd:
        same_reg_mov:
            // a mov of a register onto itself
            if (T_K(T_DST(t)) == TK_REG && T_K(T_SRC(t)) == TK_REG && T_REG(T_DST(t)) == T_REG(T_SRC(t))) {
                t = T_PV(t);
                TupRemove(T_NX(t));
            }
            goto sse_check;
        case 0x1cb:
            p = T_SRC2(t);
            T_OP(t) = 0x2c;
            goto copy3;
        case 0x1cc:
            p = T_SRC(t);
            T_OP(t) = 0x31;
        copy3:
            T_SRC(t) = TupCopy(T_DST(t));
            T_NX(T_SRC(t)) = TupCopy(T_DST(t));
            T_NX(T_NX(T_SRC(t))) = p;
            goto do_noop;
        case 0x1cd:
        remove_t:
            TupRemove(t);
            goto next_tuple;
        case 0x1ce: case 0x1cf: case 0x1d0: case 0x1d1:
            if (op == 0x1d0) {
                T_OP(t) = 0x140;
                goto chk_use;
            } else if (op == 0x1cf) {
                T_OP(t) = 0xfc;
            } else {
                if (op == 0x1d1) {
                    T_OP(t) = 0x19c;
                chk_use:
                    l = T_DST(t);
                    if (T_SYMLEAF(l) && T_SYM(l)->def != 0) {
                        tmpuse = TupFindUseSym(t, T_SYM(l), &q);
                        p = TupFindSrcSym(tmpuse, T_SYM(l));
                        if ((T_OP(tmpuse) == 0x125 || T_OP(tmpuse) == 0x189) && T_K(T_SRC(tmpuse)) != TK_REG
                            && T_SRC2(tmpuse) == p && T_REG(T_DST(tmpuse)) == T_REG(l)) {
                            TupRemoveSrc(tmpuse, T_SRC2(tmpuse));
                            TupRemove(t);
                            goto next_tuple;
                        }
                    }
                    goto copy2;
                }
                T_OP(t) = 0x34;
            }
        copy2:
            T_SRC(t) = TupCopy(T_DST(t));
            T_NX(T_SRC(t)) = TupCopy(T_DST(t));
            goto do_noop;
        case 0x1fc:
        sse_check:
            if (lowerGenIntSSE2Scalar != 0 && T_OP(t) == 0x1fc) {
                unsigned cd = T_TY(T_DST(t)) >> 12;
                if (cd == 0xd || cd == 0xe || cd == 0xf) {
                    unsigned cs;
                    l = T_SRC(t);
                    cs = T_TY(l) >> 12;
                    if ((cs == 0xd || cs == 0xe || cs == 0xf) && T_K(T_DST(t)) == TK_REG && T_K(l) == TK_REG
                        && T_SYM(l)->base->ssr != 0)
                        T_OP(t) = 0x1fd;
                }
            }
            goto do_noop;
        }
        goto do_noop;
    }
    if (op == 0x108)
        goto case_5d;
    if (op - 1 > 0xfd)
        goto do_noop;

    switch (op) {
    case 1: {                                        // mov
        TUPLE* dst = T_DST(t);
        TUPLE* src;
        if (T_K(dst) == TK_REG) {
            if (pend == 0) {
                movSrc = T_SRC(t);
                movDst = dst;
                src = T_SRC(t);
                if (TKBIT(src) & 0x380) {            // constant source
                    int c = T_LO(src);
                    if (c == 0) {                    // mov r,0 -> xor r,r
                        T_OP(t) = 0x34;
                        TupFree(src);
                        T_SRC(t) = TupUseLeaf(dst);
                        T_NX(T_SRC(t)) = TupUseLeaf(dst);
                        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                        break;
                    }
                    if (c == (int)TupFixIval(-1, T_TY(src))) {
                        // mov r,-1 -> or r,-1
                        T_OP(t) = 0x30;
                        T_SRC(t) = TupUseLeaf(dst);
                        T_NX(T_SRC(t)) = src;
                        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                        break;
                    }
                    if (Speed == 0 && T_SZ(t) == 4 && c == (int)TupFixIval(1, T_TY(src))) {
                        // mov r,1 -> xor r,r ; inc r
                        T_OP(t) = 0x34;
                        TupFree(src);
                        T_SRC(t) = TupUseLeaf(dst);
                        T_NX(T_SRC(t)) = TupUseLeaf(dst);
                        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                        t = TupMakeUnary(0x21, T_TY(t), T_DST(t), T_SRC(t), TupInsertAfter, t);
                        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                        break;
                    }
                    goto mov_tail;
                }
                // `op d, a, b ; mov dst, d` with dst == b and op commutative: swap the sources so the op
                // writes dst directly and the mov becomes `mov dst,dst`
                p = T_PV(t);
                if (LoFinalTupIsCommutative(p) != 0 && T_NX(src) == 0 && T_K(src) == TK_REG
                    && T_REG(src)->kind == SK_TMP && T_SYM(src)->def != 0 && T_K(T_DST(p)) == TK_REG
                    && T_K(T_SRC2(p)) == TK_REG && T_REG(dst) != T_REG(src)
                    && T_REG(T_DST(p)) == T_REG(src) && T_REG(dst) == T_REG(T_SRC2(p))
                    && T_NX(dst) == 0) {
                    TUPLE* a = T_SRC(p);
                    TUPLE* b = T_NX(a);
                    T_SRC(p) = b;
                    T_NX(b) = a;
                    T_NX(a) = 0;
                    TupReplaceDst(p, T_DST(p), TupMakePhysReg(T_REG(T_SRC(p))->key, T_TY(T_DST(p))));
                    TupReplaceSrc(t, T_SRC(t), TupMakePhysReg(T_REG(T_DST(p))->key, T_TY(T_SRC(t))));
                    goto mov_tail;
                }
                // mov r, <complex symbol holding 0> -> xor r,r
                if (T_K(movDst) == TK_REG && T_K(movSrc) == TK_REG && T_SYM(movSrc)->kind == SK_COMPLEX
                    && T_K(T_SYM(movSrc)->u28.leaf) == TK_ICONST && T_SYM(movSrc)->u28.leaf->u.icon.value == 0
                    && T_REG(movDst) != T_REG(movSrc)) {
                    T_OP(t) = 0x34;
                    TupReplaceSrc(t, movSrc, dst);
                    TupAppendSrc(t, T_DST(t));
                    CCSetUse(t);
                    break;
                }
            }
        mov_tail:
            src = T_SRC(t);
            if (T_K(src) == TK_REG && T_REG(T_DST(t)) == T_REG(src)
                && (FWvmManagedNative == 0 || Wvm_flag != 0
                    || ((T_SYM(src)->fl6 ^ T_SYM(T_DST(t))->fl6) & 0x40) == 0)) {
                TupRemove(T_NX(T_PV(t)));             // mov r,r
            } else if (Speed == 0 && T_K(src) == TK_ICONST && T_SZ(t) == 4
                       && (int)(signed char)T_LO(src) == T_LO(src)) {
                // mov r, imm8 -> push imm8 ; pop r
                TUPLE* push = TupMakeBinary(0xd, 0x1004, TupMakePhysReg(5, 0x1004),
                                            TupMakeIntConst(0x1004, (__int64)T_LO(src)),
                                            TupMakePhysReg(5, 0x1004), TupInsertAfter, t);
                p = LoMakePopReg(T_REG(T_DST(t))->key, push);
                TupRemove(t);
                t = p;
            }
        } else if (Speed == 0 && pend == 0 && (TKBIT(T_SRC(t)) & 0x380) && (dst->u.leaf.lflags & 0x40) == 0) {
            // mov [mem], 0 / -1 of 2..4 bytes -> and [mem],0 / or [mem],-1 (imm8 form is shorter)
            src = T_SRC(t);
            if (T_SZ(t) > 1) {
                if (T_LO(src) == 0) {
                    p = TupMakeBinary(0x2e, T_TY(t), dst, src, 0, 0, 0);
                    TupReplace(t, p);
                    TupAppendDst(p, TupMakePhysReg(0x75, 0x9000));
                } else if (T_LO(src) == (int)TupFixIval(-1, T_TY(t))) {
                    p = TupMakeBinary(0x30, T_TY(t), dst, src, 0, 0, 0);
                    TupReplace(t, p);
                    TupAppendDst(p, TupMakePhysReg(0x75, 0x9000));
                }
            }
        }
        break;
    }
    case 0xe:                                        // load of ecx that a following `add esp,n` can absorb
        if (Speed == 0 && T_OP(nxt) == 0x2d && T_K(T_DST(nxt)) == TK_REG && T_REG(T_DST(nxt)) == T_ESP
            && T_K(T_SRC2(nxt)) == TK_ICONST && TupFindDstRegInterf(t, &RegSym[2]) != 0) {
            int n = T_LO(T_SRC2(nxt));
            if (n == 4) {
                TupRemove(nxt);
                nxt = LoMakePopReg(2, t);
            } else if (n == 8) {
                TupRemove(nxt);
                LoMakePopReg(2, t);
                nxt = LoMakePopReg(2, t);
            }
        }
        break;
    case 0xf:                                        // cmp/branch: try to turn the following block into CMOVs
        if (Module->arch > 1)
            nxt = LoTryCMOVBlock(t);
        break;
    case 0x12:                                       // lea
        if (T_K(T_SRC(t)) == TK_EA && T_SRC(t)->u.mem.sym == 0) {
            if (LoFinalLEAtoMOV(t) != 0)
                goto next_tuple;
            if (pend == 0) {
                TUPLE* ea = T_SRC(t);
                unsigned eop = T_OP(ea);
                if (eop == OPBASED && T_REG(ea->u.mem.base) == T_REG(T_DST(t))) {
                    // lea r,[r+disp] -> add r,disp
                    int disp = ea->u.mem.disp;
                    TupReplaceSrc(t, ea, T_DST(t));
                    if (Speed == 0) {
                        if (disp != -1) {
                            if (disp == 1) {
                                T_OP(t) = 0x21;
                                if (LoFinalIncDecOpt(t, &nxt) == 0) {
                                    CCSetUse(t);
                                    break;
                                }
                            } else {
                                T_OP(t) = 0x2d;
                                TupAppendSrc(t, TupMakeIntConst(T_TY(t), (__int64)disp));
                                if (LoFinalIncDecOpt(t, &nxt) == 0) {
                                    CCSetUse(t);
                                    break;
                                }
                            }
                            goto next_tuple;
                        }
                        T_OP(t) = 0x1e;
                    } else {
                        T_OP(t) = 0x2d;
                        TupAppendSrc(t, TupMakeIntConst(T_TY(t), (__int64)disp));
                    }
                    if (LoFinalIncDecOpt(t, &nxt) != 0)
                        goto next_tuple;
                    CCSetUse(t);
                } else if (eop == OPINDEXED && ea->u.mem.disp == 0 && (ea->u.leaf.lflags & 0xf) == 0) {
                    // lea r,[a+b] with r == a or b -> add r, other; or lea r,[a+b] after sub: mov
                    TUPLE* dst = T_DST(t);
                    if (T_REG(ea->u.mem.base) == T_REG(dst) || T_REG(ea->u.mem.index) == T_REG(dst)) {
                        TupReplaceSrc(t, ea, dst);
                        T_OP(t) = 0x2d;
                        TupAppendSrc(t, TupMakePhysReg(T_REG(ea->u.mem.base) == T_REG(dst)
                                                       ? T_REG(ea->u.mem.index)->key : T_REG(ea->u.mem.base)->key,
                                                       T_TY(t)));
                        nxt = t;
                        CCSetUse(t);
                    } else if (nxt != 0 && T_OP(nxt) == 0x32 && T_K(T_SRC2(nxt)) == TK_REG
                               && TupAreSameFinalLeaf(dst, T_DST(nxt)) != 0
                               && ((l = TupFindDstRegInterf(t, T_FLAGS)) == 0 || !T_SYMLEAF(l)
                                   || T_SYM(l)->def == 0)) {
                        TUPLE* a = ea->u.mem.base;
                        TUPLE* b = ea->u.mem.index;
                        int rb = T_REG(b)->key, ra = T_REG(a)->key, rs = T_REG(T_SRC2(nxt))->key;
                        if (T_REG(a) == T_REG(T_SRC2(nxt)))
                            rb = T_REG(b)->key;
                        else if (T_REG(b) == T_REG(T_SRC2(nxt)))
                            rb = T_REG(a)->key;
                        else
                            break;
                        T_OP(t) = 1;
                        TupReplaceSrc(t, ea, TupMakePhysReg(rb, 0x1004));
                        TupRemove(nxt);
                        nxt = t;
                    }
                } else if (eop == OPSCALED && (ea->u.leaf.lflags & 0xf) > 1 && ea->u.mem.disp == 0) {
                    // lea r,[idx*scale] -> mov r,idx ; shl r,n
                    TUPLE* idx = ea->u.mem.index;
                    if (T_REG(idx) != T_REG(T_DST(t))) {
                        if (Speed != 0)
                            break;
                        TupMakeUnary(1, T_TY(t), T_DST(t), idx, TupInsertBefore, t);   // [I]
                    }
                    TupReplaceSrc(t, T_SRC(t), T_DST(t));
                    T_OP(t) = 0x2a;
                    TupAppendSrc(t, TupMakeIntConst(T_TY(t), (__int64)(ea->u.leaf.lflags & 0xf)));   // [I]
                    CCSetUse(t);
                    if (LoFinalLeftShiftToAdd(ea->u.leaf.lflags & 0xf) != 0)
                        LoFinalSHLtoADD(t);
                }
            }
        }
        break;
    case 0x1e:
    case 0x21:                                       // dec / inc
        if (pend != 0 || LoFinalIncDecOpt(t, &nxt) == 0)
            break;
        goto next_tuple;
    case 0x2a:                                       // shl
        if (Globopt_flag != 0 && FWvmSafe == 0 && T_K(T_SRC2(t)) == TK_REG + 0 /* placeholder */) {
        }
        if (Globopt_flag != 0 && FWvmSafe == 0 && T_K(T_SRC(t)) == TK_REG) {
            l = T_SRC2(t);
            if (TKBIT(l) & 0x380) {
                unsigned lo = (unsigned)l->u.icon.value;
                int hi = (int)(l->u.icon.value >> 32);
                if ((lo == 1 && hi == 0)
                    || (hi >= 0 && (hi > 0 || lo > 1) && LoFinalLeftShiftToAdd(lo) != 0))
                    LoFinalSHLtoADD(t);
            }
        }
        break;
    case 0x2d:
    case 0x32:                                       // add / sub
        if (pend == 0) {
            if (nxt != 0 && T_OP(nxt) == (op != 0x2d ? 0x2d : 0x32)
                && TupAreSameFinalLeaf(T_DST(t), T_DST(nxt)) != 0
                && ((TKBIT(T_DST(t)) & 0x7e) == 0 || (T_DST(t)->u.leaf.lflags & 0x40) == 0)
                && ((TKBIT(T_DST(nxt)) & 0x7e) == 0 || (T_DST(nxt)->u.leaf.lflags & 0x40) == 0)
                && TupAreSameFinalLeaf(T_SRC2(t), T_SRC2(nxt)) != 0
                && ((TKBIT(T_SRC2(t)) & 0x7e) == 0 || (T_SRC2(t)->u.leaf.lflags & 0x40) == 0)
                && ((TKBIT(T_SRC2(nxt)) & 0x7e) == 0 || (T_SRC2(nxt)->u.leaf.lflags & 0x40) == 0)
                && ((l = TupFindDstRegInterf(t, T_FLAGS)) == 0 || !T_SYMLEAF(l) || T_SYM(l)->def == 0)) {
                // add r,x ; sub r,x: both go
                p = T_PV(t);
                TupRemove(t);
                TupRemove(nxt);
                nxt = T_NX(p);
                goto next_tuple;
            }
            if (T_K(T_SRC(t)) == TK_REG && T_K(T_SRC2(t)) == TK_ICONST) {
                if (LoFinalIncDecOpt(t, &nxt) != 0)
                    goto next_tuple;
                if (T_OP(t) != 0x2d && T_OP(t) != 0x32)
                    break;
            }
        }
        if (Speed == 0 && T_K(T_SRC(t)) == TK_REG && T_K(T_SRC2(t)) == TK_ICONST && T_SZ(t) == 4) {
            if (pend != 0) {
                q = T_NX(t);
                l = flagLeaf;
                while (q != 0 && (!T_ISINSTR(q) || (l = TupFindSrcSym(q, pend)) == 0))
                    q = T_NX(q);
                flagLeaf = l;
                if (flagLeaf == 0 || T_REG(flagLeaf) != &RegSym[0x7d])
                    break;
            }
            LoFinalAddToIncOpt(t);
        }
        if (FWvmManagedNative == 0 || Wvm_flag != 0) {
            if (T_OP(t) == 0x32 && T_K(T_DST(t)) == TK_REG && T_REG(T_DST(t)) == T_ESP
                && T_K(T_SRC2(t)) == TK_ICONST && PogoFlag != 1 && pend == 0) {
                // sub esp,4 -> push ecx ; sub esp,8 -> push ecx ; push ecx
                int n = T_LO(T_SRC2(t));
                if (n == 4) {
                    p = LoMakePushReg(2, t);
                    if (t == FUNC_F70(f))
                        FUNC_F70(f) = 0;
                    TupRemove(t);
                    t = p;
                    break;
                }
                if (Speed == 0 && n == 8) {
                    p = LoMakePushReg(2, t);
                    nxt = LoMakePushReg(2, p);
                    if (t == FUNC_F70(f))
                        FUNC_F70(f) = 0;
                    TupRemove(t);
                    t = p;
                    break;
                }
            }
            if (T_OP(t) == 0x2d && T_K(T_DST(t)) == TK_REG && T_REG(T_DST(t)) == T_ESP
                && T_K(T_SRC2(t)) == TK_ICONST) {
                // add esp,n before a return -> pop ecx [;pop ecx]
                TUPLE* r = TupFindNextInstr(t);
                if (r != 0 && T_K(r) == TK_RETURN) {
                    int n = T_LO(T_SRC2(t));
                    if (n == 4) {
                        p = LoMakePopReg(2, t);
                        TupRemove(t);
                        t = p;
                    } else if (Speed == 0 && n == 8) {
                        p = LoMakePopReg(2, t);
                        nxt = LoMakePopReg(2, p);
                        TupRemove(t);
                        t = p;
                    }
                }
            }
        }
        break;
    case 0x2e:
    case 0x30:                                       // and / or
        if (Globopt_flag == 0 || FWvmSafe != 0)
            goto op_33;
        if (T_OP(nxt) == op && T_K(T_SRC2(t)) == TK_ICONST && T_K(T_SRC2(nxt)) == TK_ICONST
            && TupAreSameFinalLeaf(T_DST(t), T_DST(nxt)) != 0) {
            // merge `and r,a ; and r,b` into one constant
            TUPLE* c = T_SRC2(nxt);
            unsigned val = (unsigned)c->u.icon.value;
            if (T_OP(t) == 0x30)
                val |= (unsigned)T_SRC2(t)->u.icon.value;
            else
                val &= (unsigned)T_SRC2(t)->u.icon.value;
            c->u.icon.value = TupFixIval((__int64)val, T_TY(T_SRC2(t)));
            TupRemove(t);
        } else if (T_OP(t) != 0x2e || LfTryAnd0ToXorPeep(t) == 0) {
            goto op_33;
        }
        goto next_tuple;
    case 0x2f:                                       // cmp
        nxt = PpExtraCompare(t, &pend);
        if (T_OP(T_PV(nxt)) == 0x2f) {
            if (T_OP(t) == 0x2f) {
                movDst = T_SRC(t);
                if (T_K(movDst) == TK_REG && T_SYM(movDst)->kind == SK_COMPLEX
                    && T_K(T_SYM(movDst)->u28.leaf) == TK_ICONST && T_SYM(movDst)->u28.leaf->u.icon.value == 0) {
                    movSrc = movDst;
                    movDst = T_NX(movDst);
                } else {
                    movSrc = T_NX(movDst);
                }
            }
            l = T_SRC(t);
            if (T_K(l) == TK_REG && T_K(T_NX(l)) == TK_ICONST && T_LO(T_NX(l)) == 0) {
                T_OP(t) = 0x33;                      // cmp r,0 -> test r,r
                TupReplaceSrc(t, T_NX(l), l);
            }
            break;
        }
        goto next_tuple;
    case 0x33:
    op_33:
        if (T_OP(t) == 0x33)
            TrySignBitTestPeep(t);
        break;
    case 0x45: case 0x47: case 0x48: case 0x49: case 0x4a:
        goto case_45;
    case 0x46:                                       // fmul: x*2.0 -> x+x
        l = T_SRC(t);
        p = T_NX(l);
        if (T_K(p) == TK_SYM && T_OP(p) == OPGLOBAL) {
            void* fv = MscFindFloatValue((SSR*)T_SYM(p)->ssr, T_SYM(p)->size, T_SYM(p)->offset);
            if (fv != 0 && _FMcompare(fv, 1, &Fltwo) != 0) {
                T_OP(t) = 0x45;
                TupReplaceSrc(t, T_SRC2(t), T_SRC(t));
            }
        } else if (T_K(T_DST(t)) == TK_REG && T_REG(T_DST(t)) == &RegSym[R_ST0] && T_K(l) == TK_REG
                   && T_REG(l) == &RegSym[R_ST0] && T_K(p) == TK_REG && T_REG(p) == &RegSym[R_ST1]
                   && (q = LfFindPrevFPOpInBlock(t)) != 0 && T_OP(q) == 0x60 && T_K(T_SRC(q)) == TK_SYM
                   && T_OP(T_SRC(q)) == OPGLOBAL) {
            SYM* gs = T_SYM(T_SRC(q));
            void* fv = MscFindFloatValue((SSR*)gs->ssr, gs->size, gs->offset);
            if (fv != 0 && _FMcompare(fv, 1, &Fltwo) != 0) {
                TUPLE* n = TupUseLeaf(l);
                T_REG(n) = &RegSym[R_ST0];
                TupReplaceSrc(q, T_SRC(q), n);
                T_OP(t) = 0x45;
            }
        }
        goto case_45;
    case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f: case 0x50:
        goto case_4b;
    case 0x5d:
        goto case_5d;
    case 0x5e:                                       // fxxx st0,st(i) ; fnstsw ; sahf forms
        p = T_PV(t);
        if (T_OP(p) != 0x60 || (T_TY(t) != T_TY(p) && T_K(T_SRC(p)) != TK_REG)
            || (T_K(T_SRC(p)) == TK_REG && T_REG(T_SRC(p))->key != R_ST0) || T_OP(nxt) != 0x6e)
            goto fp_canon;
        q = T_NX(nxt);
        while (T_OP(q) == 0xb9)
            q = T_NX(q);
        if (T_OP(q) != 0xae)
            break;
        l = T_SRC(p);
        if (T_K(l) == TK_REG && T_REG(l)->kind == SK_REG)
            l = TupMakePhysReg(T_REG(l)->key - 1, T_TY(t));
        T_OP(t) = 0x5d;
        TupReplaceSrc(t, T_SRC2(t), l);
        LfFPCanonicalFormSrc(t);
        LfFPCanonicalFormDst(t);
        tmpuse = TupFindUseSym(q, T_SYM(T_DST(q)), &l);
        CCPChangeCC(tmpuse, TupCCReverse[CCPTupCondcode(tmpuse)]);
        TupRemove(p);
        goto next_tuple;
    case 0x5f:
        nxt = try_fxch_peep(t);
        goto next_tuple;
    case 0x60:                                       // fld
        if (((CurFunc->pragstat >> 12) & 1) == 0 && T_OP(T_PV(t)) == 99) {
            TUPLE* ps = T_DST(T_PV(t));              // the previous fst's destination
            l = T_SRC(t);
            if (T_TY(l) == T_TY(ps) && T_K(l) == TK_SYM && (l->u.leaf.lflags & 0x40) == 0 && T_K(ps) == TK_SYM
                && TupCmpLeafs(l, ps) == 0 && T_SZ(T_SRC(t)) != 10) {
                if (T_TY(T_PV(t)) != 0x5004) {
                    T_OP(T_PV(t)) = 0x62;
                    LfFPCanonicalFormDst(T_PV(t));
                    TupRemove(t);
                }
                goto next_tuple;
            }
        }
        if (T_K(T_SRC(t)) != TK_REG || T_REG(T_SRC(t))->kind != SK_REG)
            break;
        nxt = try_fld_fstp_peep(t);
        goto next_tuple;
    case 99:                                         // fst
        p = T_PV(t);
        for (q = p;; q = T_PV(q)) {
            if (T_OP(q) == 0x32 && T_K(T_SRC(q)) == TK_REG && T_REG(T_SRC(q)) == T_ESP)
                continue;
            if (T_OP(q) == 0xd)
                continue;
            break;
        }
        if (T_OP(q) != 0x60 || T_K(T_SRC(q)) != TK_REG || T_REG(T_SRC(q))->kind != SK_REG
            || T_REG(T_SRC(q))->key != R_ST0) {
            if (T_K(T_DST(t)) == TK_REG && T_REG(T_DST(t))->kind == SK_REG && T_REG(T_DST(t))->key == R_ST0) {
                if (T_OP(p) == 0x6e)
                    p = T_PV(p);
                if (T_OP(p) == 0x5c && (TKBIT(T_SRC2(p)) & 0x60) != 0) {
                    T_OP(p) = 0x5d;
                    TupAppendDst(p, TupMakeReg(OPREG, 0x5008, &RegSym[R_ST0], &RegSym[R_ST0]));
                    TupRemove(t);
                    goto next_tuple;
                }
                if (T_OP(p) == 0x62 && (TKBIT(T_DST(p)) & 0x60) != 0) {
                    T_OP(p) = 99;
                    TupAppendDst(p, TupMakeReg(OPREG, 0x5008, &RegSym[R_ST0], &RegSym[R_ST0]));
                    TupRemove(t);
                    goto next_tuple;
                }
            }
            goto fp_canon;
        }
        // fld st0 ; fst x: the pair becomes one popping store
        l = T_DST(t);
        T_OP(t) = 0x62;
        if (T_K(l) == TK_REG)
            T_REG(l) = &RegSym[T_REG(l)->key];
        LfFPCanonicalFormDst(t);
        TupRemove(q);
        goto next_tuple;
    case 0xae:                                       // sahf
        if (Speed != 0 || (Module->flags454 & 0x10) != 0)
            LoFinalSahfOpt(t);
        break;
    case 0xd2:
    case 0xd3:
    fp_canon:
        LfFPCanonicalFormSrc(t);
        LfFPCanonicalFormDst(t);
        break;
    case 0xfe:                                       // leave-like: with no frame pointer push/pop the frame reg
        if ((Globopt_flag == 0 || FWvmSafe != 0) && f->paramFrameReg->key == 4) {
            l = TupFindDstRegInterf(t, &RegSym[4]);
            p = T_NX(t);
            while (p != 0 && T_ISINSTR(p)
                   && (T_SRC(p) == 0 || T_K(T_SRC(p)) != TK_REG || (void*)T_SYM(T_SRC(p)) != (void*)T_SYM(l)))
                p = T_NX(p);
            LoMakePushReg(4, T_PV(t));
            LoMakePopReg(4, p);
            nxt = p;
        }
        break;
    default:
        break;
    }
do_noop:
    LoFinalNoopInst(t, pend);
next_tuple:
    t = nxt;
test:
    if (t != end)
        goto ascan;
    if (f->flags & FUNCF_SDSU)
        SdsuIsValid = 1;
    if (GlobMemSym != 0)
        MscVolatileCleanup(f);
    return;

case_45:
    nxt = try_rev_op_peep(t);
    if (nxt != T_NX(t))
        goto next_tuple;
case_4b:
    nxt = try_op_pop_peep(t);
    goto next_tuple;

case_5d:
    // fcomp-style compare of st0 with a loaded operand: fold the fld into the compare
    p = T_PV(t);
    if (T_OP(p) == 0x60 && T_ISREG(T_SRC(p), R_ST0)) {
        l = T_SRC2(t);
        if (T_K(l) == TK_REG && T_REG(l)->kind == SK_REG && T_REG(l)->key != R_ST0)
            TupReplaceSrc(t, T_SRC2(t), TupMakePhysReg(T_REG(l)->key, T_TY(l)));
        TupReplaceSrc(t, T_SRC(t), T_SRC(T_PV(t)));
        T_OP(t) = (T_OP(t) != 0x5d ? 0xab : 0) + 0x5c;
        LfFPCanonicalFormDst(t);
        TupRemove(T_PV(t));
        goto next_tuple;
    }
    if (op == 0x108) {
        for (q = p; q != 0; q = T_PV(q)) {
            if (T_OP(q) != 0xb9) {
                if (nxt != 0) {
                    TUPLE* q2 = T_PV(q);
                    TUPLE* q3 = q2 ? T_PV(q2) : 0;
                    l = T_SRC2(t);
                    if (T_K(T_SRC2(t)) == TK_REG && T_REG(T_SRC2(t))->kind == SK_REG && T_REG(T_SRC2(t))->key == R_ST1
                        && T_OP(nxt) == 0x63 && T_ISREG(T_SRC(nxt), R_ST0)) {
                        unsigned qop = T_OP(q);
                        if (qop == 0x60 && ((T_K(T_SRC(q)) == TK_REG && T_REG(T_SRC(q))->kind == SK_REG)
                                            || T_TY(t) == T_TY(q))
                            && q2 != 0 && T_OP(q2) == 0x60 && T_ISREG(T_SRC(q2), R_ST0)) {
                            // fld a ; fld b ; fcompp-style -> single compare
                            TupRemove(q2);
                            p = T_NX(nxt);
                            TupRemove(nxt);
                            nxt = p;
                            l = T_SRC(q);
                            if (T_K(l) == TK_REG && T_REG(l)->kind == SK_REG && T_REG(l)->key != R_ST0)
                                TupReplaceSrc(q, T_SRC(q), TupMakePhysReg(T_REG(l)->key, T_TY(l)));
                            goto next_tuple;
                        }
                        if (qop == 0x5f && T_K(T_SRC(q)) == TK_REG && T_REG(T_SRC(q))->kind == SK_REG
                            && T_REG(T_SRC(q))->key == R_ST1 && q2 != 0 && T_OP(q2) == 0x60
                            && ((T_K(T_SRC(q2)) == TK_REG && T_REG(T_SRC(q2))->kind == SK_REG)
                                || T_TY(t) == T_TY(q2))
                            && q3 != 0 && T_OP(q3) == 0x60 && T_ISREG(T_SRC(q3), R_ST0)) {
                            TupRemove(q3);
                            l = T_SRC(q2);
                            if (T_K(l) == TK_REG && T_REG(l)->kind == SK_REG && T_REG(l)->key != R_ST0)
                                TupReplaceSrc(q2, T_SRC(q2), TupMakePhysReg(T_REG(l)->key, T_TY(l)));
                            T_OP(t) = 0x107;
                            LfFPCanonicalFormDst(t);
                            p = nxt;
                            TupPrependDst(p, TupMakePhysReg(R_ST1, T_TY(T_SRC(p))));
                            goto next_tuple;
                        }
                        if (qop == 0x60 && T_K(T_SRC(q)) == TK_REG && T_REG(T_SRC(q))->kind == SK_REG
                            && T_REG(T_SRC(q))->key == R_ST1) {
                            l = T_SRC(t);
                            if (T_SYMLEAF(T_DST(t)) && T_SYM(T_DST(t))->def != 0) {
                                TUPLE* u1 = TupFindUseSym(t, T_SYM(T_DST(t)), 0);
                                if (T_OP(u1) == 0xa6) {
                                    TUPLE* u2 = TupFindUseSym(u1, T_SYM(T_DST(u1)), 0);
                                    TUPLE* c = T_SRC(u2);
                                    if (T_K(T_NX(c)) == TK_ICONST && T_LO(T_NX(c)) == 0x44) {
                                        TUPLE* u3 = TupFindUseSym(u2, T_SYM(T_DST(u2)), 0);
                                        unsigned char cc = CCPTupCondcode(u3);
                                        if (cc == 0xd || cc == 0xe) {
                                            TupRemove(q);
                                            p = T_NX(nxt);
                                            TupRemove(nxt);
                                            nxt = p;
                                            goto next_tuple;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                break;
            }
        }
        goto do_noop;
    }
    // 0x5d: not the foldable form
    if (T_OP(p) != 0x60 || T_TY(t) != T_TY(p) || (TKBIT(T_SRC(p)) & 0x60) == 0
        || T_K(T_SRC(t)) != TK_REG || T_REG(T_SRC(t))->kind != SK_REG || T_REG(T_SRC(t))->key != R_ST0
        || T_K(T_SRC2(t)) != TK_REG || T_REG(T_SRC2(t))->kind != SK_REG || T_REG(T_SRC2(t))->key != R_ST1) {
        if (T_OP(nxt) == 99 && Globopt_flag != 0 && FWvmSafe == 0
            && T_K(T_SRC(t)) == TK_REG && T_K(T_SRC2(t)) == TK_REG
            && T_REG(T_SRC(t))->key == R_ST0 && T_REG(T_SRC2(t))->key == R_ST1
            && T_REG(T_SRC(nxt))->key == R_ST0) {
            T_OP(t) = 0x5e;
            p = T_NX(nxt);
            TupRemove(nxt);
            nxt = p;
        }
        goto fp_canon_tail;
    }
    T_OP(t) = 0x5c;
    LfFPCanonicalFormDst(t);
    TupReplaceSrc(t, T_SRC2(t), T_SRC(T_PV(t)));
    TupRemove(T_PV(t));
    if (!T_SYMLEAF(T_DST(t)) || T_SYM(T_DST(t))->def == 0)
        goto remove_t;
    l = T_DST(t);
    q = TupFindUseSym(t, T_SYM(l), &l);
    q = TupFindUseSym(q, T_SYM(T_DST(q)), &l);
    q = TupFindUseSym(q, T_SYM(T_DST(q)), &l);
    CCPChangeCC(q, TupCCReverse[CCPTupCondcode(q)]);
    goto next_tuple;
fp_canon_tail:
    LfFPCanonicalFormSrc(t);
    LfFPCanonicalFormDst(t);
    goto do_noop;
}

// 10c2a6e0 regs: t edi. `lea r,[x]` with a single register and no displacement or scale becomes `mov r,x`
int __fastcall LoFinalLEAtoMOV(TUPLE* t)
{
    TUPLE* ea = T_SRC(t);
    TUPLE* r;

    if (ea->u.mem.disp == 0 && (ea->u.leaf.lflags & 0xf) == 0
        && (ea->u.mem.base == 0 || ea->u.mem.index == 0)) {
        r = ea->u.mem.index;
        if (r == 0)
            r = ea->u.mem.base;
        if (T_K(r) == TK_REG) {
            if (T_REG(r) == T_REG(T_DST(t))) {
                TupRemove(T_NX(T_PV(t)));                // lea r,[r]: nothing to do
                return 1;
            }
            T_OP(t) = 1;
            TupAppendSrc(t, r);
            TupRemoveSrc(t, ea);
            return 1;
        }
    }
    return 0;
}

// 10c2a750 `test r, signbit` followed by jz/jnz becomes `test r,r` with js/jns
void __fastcall TrySignBitTestPeep(TUPLE* t)
{
    TUPLE* src = T_SRC(t);
    TUPLE* c;
    unsigned ty;
    TUPLE* s;
    unsigned char cc;

    if (T_K(src) == TK_REG && T_K(T_NX(src)) == TK_ICONST) {
        ty = (T_TY(src) & 0xfff) | 0x2000;
        c = T_NX(src);
        if (TupFixIval((__int64)0x80 << ((T_SZ(src) * 8) - 8), ty) == TupFixIval((__int64)(int)c->u.icon.value, ty)
            && (s = T_NX(t)) != 0) {
            while (s != 0) {
                if (T_K(s) == TK_LABEL || T_K(s) == TK_BRANCH)
                    break;
                if (T_ISINSTR(s)) {
                    if (TupFindDstRegInterf(s, T_FLAGS) != 0)
                        return;
                    if (TupFindSrcRegInterf(s, T_FLAGS) != 0)
                        return;
                }
                s = T_NX(s);
            }
            if (s != 0 && T_K(s) == TK_BRANCH && T_OP(s) == 0xf) {
                cc = T_TY(s) & 0xf;
                if (cc == CC_EQ || cc == CC_NE) {
                    TupReplaceSrc(t, T_SRC2(t), T_SRC(t));
                    CCPChangeCC(s, (unsigned char)(((cc - 1) != 0 ? -1 : 0) + 0xc));   // EQ -> NS (0xc), NE -> S (0xb)
                }
            }
        }
    }
}

// 10c2a850 sahf after an FP compare: `sahf ; jcc` becomes `test ah,imm ; jcc'` [I: mask table from the jump tables]
void __fastcall LoFinalSahfOpt(TUPLE* t)
{
    TUPLE* u;
    TUPLE* x;
    int mask;
    unsigned char ncc;
    unsigned cc;
    int cf;

    u = TupFindUseSym(t, T_SYM(T_DST(t)), &x);
    if (T_K(u) != TK_BRANCH || T_OP(u) != 0xf)
        return;
    cc = T_TY(u) & 0xf;
    if (Module->flags454 & 0x10) {
        cf = BR_INVERTED(u);
        switch (cc) {
        case CC_EQ:  mask = 0x44; ncc = cf ? 0xd : 0xe; break;
        case CC_NE:  mask = 0x44; ncc = cf ? 0xe : 0xd; break;
        case CC_ULT: if (cf) { mask = 5; ncc = 0xe; } else { mask = 1; ncc = 2; } break;
        case CC_UGT: mask = 0x41; ncc = cf ? 0xe : 2; break;
        case CC_ULE: mask = 0x41; ncc = cf ? 1 : 0xd; break;
        case CC_UGE: if (cf) { mask = 1; ncc = 0xe; } else { mask = 5; ncc = 0xd; } break;
        default:     __assume(0);
        }
    } else {
        switch (cc) {
        case CC_EQ:  mask = 0x40; ncc = 2; break;
        case CC_NE:  mask = 0x40; ncc = 1; break;
        case CC_ULT: mask = 1; ncc = 2; break;
        case CC_UGT: mask = 0x41; ncc = 2; break;
        case CC_ULE: mask = 0x41; ncc = 1; break;
        case CC_UGE: mask = 1; ncc = 1; break;
        default:     return;
        }
    }
    TupAppendSrc(t, TupMakeIntConst(T_TY(t), (__int64)mask));
    TupChangeLeafType(T_SRC(t), T_TY(t));
    T_REG(T_SRC(t)) = &RegSym[21];                   // ah
    T_OP(t) = 0x33;                                  // test
    CCPChangeCC(u, ncc);
}

// 10c2a9d0 regs: t ebx. add/sub of +-1 or +-2 under /Os becomes inc/dec (twice for 2)
void __fastcall LoFinalAddToIncOpt(TUPLE* t)
{
    int n, opc;

    if (Speed == 0) {
        n = T_LO(T_SRC2(t));
        if (n == 2 || n == 1) {
            opc = (T_OP(t) != 0x2d ? -3 : 0) + 0x21;     // add 1 -> inc, sub 1 -> dec
        } else {
            if (n != -2 && n != -1)
                return;
            opc = (T_OP(t) != 0x2d ? 3 : 0) + 0x1e;
        }
        TupRemoveSrc(t, T_SRC2(t));
        T_OP(t) = opc;
        if (n < 0)
            n = -n;
        if (n == 2) {
            TUPLE* u = TupMakeUnary(opc, T_TY(t), T_SRC(t), T_DST(t), TupInsertBefore, t);
            CCSetUse(u);
        }
    }
}

// 10c2aa60 folds an inc/dec/add/sub of a constant into the previous one on the same register, or rewrites it for
// size; *next is where the caller continues when the instruction was deleted
int __fastcall LoFinalIncDecOpt(TUPLE* t, TUPLE** next)
{
    TUPLE* prev = T_PV(t);
    TUPLE *s1, *s2, *c;
    unsigned pop;
    unsigned lo;
    int hi;
    unsigned uor;
    __int64 val;

    if (T_SZ(t) == 4) {
        pop = T_OP(prev);
        if ((pop != 0x2d && pop != 0x32) && (pop != 0x1e && pop != 0x21))
            goto speed_path;
        if ((pop == 0x2d || pop == 0x32) && T_K(T_NX(T_SRC(prev))) != TK_ICONST)
            goto speed_path;
        s1 = T_SRC(t);
        s2 = T_SRC(prev);
        if (T_K(s1) == TK_REG && T_K(s2) == TK_REG && T_REG(s1) == T_REG(s2)) {
            if (FWvmManagedNative != 0 && Wvm_flag == 0 && T_REG(s1)->key == 5)
                return 0;
            switch (T_OP(t)) {                           // t's own delta
            case 0x1e: val = -1; break;
            case 0x21: val = 1; break;
            case 0x2d: val = T_SRC2(t)->u.icon.value; break;
            case 0x32: val = -T_SRC2(t)->u.icon.value; break;
            default: val = 0; break;
            }
            switch (pop) {                               // add the previous instruction's delta
            case 0x1e: val -= 1; break;
            case 0x21: val += 1; break;
            case 0x2d: val += T_SRC2(prev)->u.icon.value; break;
            case 0x32: val -= T_SRC2(prev)->u.icon.value; break;
            }
            TupRemove(prev);
            lo = (unsigned)val;
            hi = (int)(val >> 32);
            uor = lo | hi;
            if (uor == 0) {
                *next = T_NX(t);
                TupRemove(t);
                return 1;
            }
            if (((lo == 1 && hi == 0) || (lo & hi) == 0xffffffffu) && Speed == 0) {
                if (T_SRC2(t) != 0)
                    TupRemoveSrc(t, T_SRC2(t));
                T_OP(t) = (lo == 1 && hi == 0) ? 0x21 : 0x1e;
                return 0;
            }
            c = T_SRC2(t);
            if (c != 0) {
                TUPLE* n = TupMakeIntConst(T_TY(t), 0);
                n->u.icon.value = val;
                TupReplaceSrc(t, T_SRC2(t), n);
            } else {
                TUPLE* n = TupMakeIntConst(T_TY(t), 0);
                n->u.icon.value = val;
                TupAppendSrc(t, n);
            }
            T_OP(t) = 0x2d;
            LoFinalAddToIncOpt(t);
            return 0;
        }
    }
speed_path:
    if (Speed != 0) {
        TUPLE* n;
        if (T_OP(t) == 0x1e) {                           // dec -> sub 1
            n = TupMakeIntConst(T_TY(t), 1);
            s1 = T_SRC(t);
            if (T_NX(s1) != 0) {
                T_NX(n) = T_NX(s1);
                T_NX(s1) = n;
                T_LPREV(n) = s1;
                T_LPREV(T_NX(n)) = n;
                T_OP(t) = 0x32;
                return 0;
            }
            TupAppendSrc(t, n);
            T_OP(t) = 0x32;
        } else if (T_OP(t) == 0x21) {                    // inc -> add 1
            s1 = T_SRC(t);
            n = TupMakeIntConst(T_TY(t), 1);
            if (T_NX(s1) != 0) {
                T_NX(n) = T_NX(s1);
                T_NX(s1) = n;
                T_LPREV(n) = s1;
                T_LPREV(T_NX(n)) = n;
                T_OP(t) = 0x2d;
                return 0;
            }
            TupAppendSrc(t, n);
            T_OP(t) = 0x2d;
        }
    }
    return 0;
}

// 10c2ad80 shortens `and/or/test r, imm32` on a 4-byte register to the byte or word form when the value allows
void __fastcall LoShortenLogicalInstrSize(FUNC* f)
{
    TUPLE *t, *prev, *use, *d;
    int size = 0, newSize = 0;
    TUPLE* leaf;
    unsigned op;
    TUPLE* s1;
    int c;

    for (t = T_PV(EndTup(f)); t != ((BLOCK*)f->fg->g.first)->first; t = prev) {
        prev = T_PV(t);
        if (!T_ISINSTR(t))
            continue;
        SetLine(f, t);
        op = T_OP(t) - 0x2e;
        if ((op == 0 || (op -= 2) == 0 || (op -= 3) == 0) && T_K(T_SRC2(t)) == TK_ICONST) {
            leaf = 0;
            if (T_K(T_DST(t)) == TK_REG) {
                SYM* s = T_SYM(T_DST(t));
                if (s->kind == SK_TMP) {
                    if (s->def == 0) {
                        TupFindUseSym(t, s, &leaf);
                        if (leaf == 0)
                            goto unknown;
                        size = T_SZ(leaf);
                    } else {
                        TupFindUseSym(t, s, &leaf);
                        size = T_SZ(leaf);
                    }
                } else {
            unknown:
                    size = -1;
                }
            } else {
                size = 0;
            }
            s1 = T_SRC(t);
            if (size == 2) {
                c = (int)(signed char)T_SRC2(t)->u.icon.value;
                if (T_SRC2(t)->u.icon.value != c
                    || ((T_K(s1) == TK_REG && (d = T_SYM(s1)->def) != 0
                         || (s1 != 0 && (TKBIT(s1) & 6) && T_SYM(s1)->kind == SK_TMP && T_SYM(s1)->def == 0
                             && (d = TupFindDefSym(t, T_SYM(s1), &leaf)) != 0))
                        && T_SZ(d) == 2)) {
                    if (SmdShortenLogicalCandidate(t, &size, &newSize) != 0)
                        SmdDoShortenLogical(t, size, newSize);
                }
            } else if (size >= 0) {
                if (SmdShortenLogicalCandidate(t, &size, &newSize) != 0)
                    SmdDoShortenLogical(t, size, newSize);
            }
        }
    }
}

// 10c2af30 regs: leaf esi (15.00: TUPLE*, TUPLE*). `[idx*1]` index-only form (OPSCALED, scale 1, no base) becomes
// OPINDEXED/an EA on the index register (no base register)
void __fastcall LoRewriteOpscale(TUPLE* instr, TUPLE* leaf)
{
    TUPLE* n;
    TUPLE* idx;

    if (T_OP(leaf) == OPSCALED && (leaf->u.leaf.lflags & 0xf) == 1 && leaf->u.mem.sym == 0) {
        idx = leaf->u.mem.index;
        if (T_K(leaf) == TK_EA)
            n = TupMakeEa(OPINDEXED, T_TY(leaf), 0, leaf->u.mem.disp, 0, idx);
        else
            n = TupMakeIndir(OPINDEXED, T_TY(leaf), 0, leaf->u.mem.disp, 0, idx,
                             leaf->u.mem.pas, 0xff);
        n->u.leaf.lflags ^= (leaf->u.leaf.lflags ^ n->u.leaf.lflags) & 0x40;     // keep the volatile bit
        TupReplaceSrc(instr, leaf, n);
    }
}

// 10c2afb0 regs: leaf esi. [ebp+idx] (OPINDEXED with the frame reg as index... [I]) is rewritten as OPINDEXED with
// the frame register as base: the EBP-relative form encodes shorter
void __fastcall LoRewriteEBPOpindexed(TUPLE* instr, TUPLE* leaf, int isSrc)
{
    TUPLE* n;
    int src = isSrc;

    volatile unsigned op = T_OP(leaf);
    if (op != OPINDEXED || T_REG(leaf->u.mem.base) != &RegSym[6] || (leaf->u.leaf.lflags & 0xf) != 0)
        return;
    if (T_K(leaf) == TK_EA)
        n = TupMakeEa(OPINDEXED, T_TY(leaf), leaf->u.mem.sym, leaf->u.mem.disp, leaf->u.mem.index, leaf->u.mem.base);
    else
        n = TupMakeIndir(OPINDEXED, T_TY(leaf), leaf->u.mem.sym, leaf->u.mem.disp, leaf->u.mem.index,
                         leaf->u.mem.base, leaf->u.mem.pas, 0xff);
    {
        unsigned char delta = n->u.leaf.lflags ^ leaf->u.leaf.lflags;
        _ReadWriteBarrier();
        n->u.leaf.lflags ^= delta & 0x40;
    }
    if (src != 0)
        TupReplaceSrc(instr, leaf, n);
    else
        TupReplaceDst(instr, leaf, n);
}

// 10c2b040 regs: t eax. add, and, or, xor and (0xc1) are commutative
int __fastcall LoFinalTupIsCommutative(TUPLE* t)
{
    switch (T_OP(t)) {
    case 0x2d: case 0x2e: case 0x30: case 0x34: case 0xc1:
        return 1;
    default:
        return 0;
    }
}

// 10c2b110 regs: t esi. `add/or/xor/sub r,0` and `and r,-1` do nothing (unless the flags are wanted)
void __fastcall LoFinalNoopInst(TUPLE* t, SYM* pend)
{
    unsigned op = T_OP(t);
    TUPLE* c;
    int v;

    if (op != 0 && op < 0x273 && Opcode_oprnum[op] == 2 && (Opcode_dope[op] & 0x40) != 0
        && T_SRC(t) != 0 && T_SRC2(t) != 0 && T_K(T_SRC2(t)) == TK_ICONST) {
        c = T_SRC2(t);
        switch (op) {
        case 0x2d: case 0x30: case 0x32:
            v = 0;
            break;
        case 0x2e:
            v = -1;
            break;
        default:
            return;
        }
        if (TupCmpIval(c, (__int64)v) == 0 && pend == 0)
            TupRemove(t);
    }
}

// 10c2b190 regs: t esi. `and r,0` -> `xor r,r`
int __fastcall LfTryAnd0ToXorPeep(TUPLE* t)
{
    TUPLE* c;

    if (T_K(T_SRC(t)) == TK_REG && (c = T_SRC2(t), T_K(c) == TK_ICONST) && T_LO(c) == 0) {
        T_OP(t) = 0x34;
        TupReplaceSrc(t, T_SRC2(t), T_SRC(t));
        t->u.h.iflags &= 0xfb;
        return 1;
    }
    return 0;
}

// 10c2b1d0 merges adjacent `add/sub esp,n` (and push) sequences, and turns `add esp,4 ; push x` into a store
void __fastcall LoFinalStackOpt(FUNC* f)
{
    TUPLE *end, *cur, *t, *last = 0, *last2 = 0, *l, *src, *c;
    int amt = 0;                    // accumulated esp adjustment (local_20)
    volatile int pushed = 0;        // bytes pushed since `last` (local_1c)
    volatile int flag18 = 0;        // a memref through esp was seen in between (local_18)
    volatile int flag14 = 0;
    volatile int is4 = 0;           // the first adjustment was exactly 4
    volatile int flagc = 0;
    int n, op;
    unsigned k;
    unsigned char cf;
    int inDst;

    if (Globopt_flag == 0 || FWvmSafe != 0
        || (FWvmManagedNative != 0 && Wvm_flag == 0))
        return;
    end = EndTup(f);
    cur = FirstTup(f);
    for (;;) {
        t = cur;
        if (t == end)
            return;
        cur = T_NX(t);
        k = T_K(t);
        op = T_OP(t);
        if (k == TK_LABEL || (TKBIT(t) & 0x140000) != 0 || op == 0x2f7)
            goto reset;
        if ((op == 0x2d || op == 0x32) && T_K(T_SRC(t)) == TK_REG && T_REG(T_SRC(t)) == T_ESP
            && (c = T_SRC2(t), T_K(c) == TK_ICONST)) {
            if (last == 0 || pushed != 0) {
            restart:
                amt = T_LO(c);
                pushed = 0;
                flag18 = 0;
                if (op == 0x32)
                    amt = -amt;
            } else {
                int d = T_LO(c);
                if (op == 0x32)
                    d = -d;
                amt += d;
                if (flag18 == 0) {
                    if (flag14 != 0 && amt < 0)
                        goto restart;
                } else {
                    if (op != 0x32 || flagc != 0)
                        goto restart;
                    LoFixStackIndir(t, last);
                    src = T_DST(t);
                    if (T_SYMLEAF(src) && T_SYM(src)->def != 0) {
                        TupUnlinkDst(t, src);
                        TupAppendDst(last, src);
                        T_SYM(src)->def = last;
                    }
                    TupRemove(t);
                    t = last;
                    goto keep;
                }
            }
            is4 = (amt == 4);
            flagc = 0;
            flag14 = 0;
            last = t;
            last2 = t;
            continue;
        keep:
                if (amt < 1) {
                    if (amt >= 0) {                      // net zero: drop it
                        for (l = T_DST(t); l != 0; l = T_NX(l)) {
                            if (T_SYMLEAF(l) && T_SYM(l)->def != 0) {
                                if (T_SYM(l)->base->equivNext == 0)
                                    T_SYM(l)->def = 0;
                                else
                                    SymSetSyDef(T_SYM(l), 0);
                            }
                        }
                        TupRemove(t);
                        goto reset;
                    }
                    T_OP(t) = 0x32;
                    n = -amt;
                } else {
                    T_OP(t) = 0x2d;
                    n = amt;
                }
                c = T_SRC2(t);
                c->u.icon.value = (__int64)n;
                if (amt > 0x3f)
                    goto reset;
            }
            is4 = (amt == 4);
            flagc = 0;
            flag14 = 0;
            last = t;
            last2 = t;
            continue;
        // not an esp adjustment
        if (last == 0 || !T_ISINSTR(t))
            continue;
        if (k == TK_TUPLIST && op == 0x2ce)
            goto reset;
        if (TupFindDstRegInterf(t, T_ESP) != 0) {
            if (op != 0xd) {
                last = 0;
                last2 = 0;
                goto check_local;
            }
            if (is4 != 0 && Speed == 0) {
                src = T_SRC(t);
                k = T_K(src);
                if ((((1 << k) & 0x18) != 0 || ((1 << k) & 0x7e) == 0) && (k != TK_ICONST || (int)src->u.icon.value > 0xff)) {
                    TUPLE* esp;
                    TUPLE* ind;
                    if (flag18 != 0)
                        LoFixStackIndir(t, last);
                    SetLine(f, t);
                    src = T_SRC(t);
                    esp = TupMakePhysReg(5, 0x1004);
                    ind = TupMakeIndir(OPBASED, T_TY(src), 0, 0, esp, 0, 5, 0xff);
                    TupMakeUnary(1, T_TY(t), ind, src, TupInsertBefore, t);
                    TupRemoveSrc(t, T_SRC(t));
                    TupRemove(t);
                    for (l = T_DST(last2); l != 0; l = T_NX(l)) {
                        if (T_SYMLEAF(l) && T_SYM(l)->def != 0) {
                            if (T_SYM(l)->base->equivNext == 0)
                                T_SYM(l)->def = 0;
                            else
                                SymSetSyDef(T_SYM(l), 0);
                        }
                    }
                    TupRemove(last2);
                    last2 = 0;
                    last = 0;
                    goto check_local;
                }
            }
            pushed += T_SZ(t);
            is4 = 0;
        }
        l = TupFindSrcRegInterf(t, T_ESP);
        if (l == 0) {
        check_local:
            if (flag14 == 0 && amt < 0) {
                inDst = 0;
                l = T_SRC(t);
                for (;;) {
                    if (l == 0) {
                        if (inDst)
                            goto cont;
                        l = T_DST(t);
                        inDst = 1;
                        if (l == 0)
                            goto cont;
                    }
                    if (T_OP(l) == 0x27a || T_OP(l) == 0x27e)
                        break;
                    l = T_NX(l);
                }
                flag14 = 1;
            }
        cont:
            continue;
        }
        if (k == TK_CALL) {
            flagc = 1;
            if (f->entry->cg == 0 || (AT32(f->entry->cg, 0xb3) & CGF_B3_100000) == 0
                || (T_LO(T_SRC2(last)) & 7) == 0) {
                cf = t->u.call.callflags;
                if (cf == 0 || cf == 0x1c || cf == 0x40) {
                    TUPLE* nx = cur;
                    TUPLE* fl;
                    unsigned ty = T_TY(nx);
                    while ((ty & 0xf000) == 0x5000) {
                        nx = T_NX(nx);
                        ty = T_TY(nx);
                    }
                    if (T_OP(nx) == 0x2d && (fl = T_SRC(nx), T_K(fl) == TK_REG) && T_REG(fl) == T_ESP
                        && T_K(T_SRC2(nx)) == TK_ICONST) {
                        if (T_LO(T_SRC2(nx)) == pushed) {
                            pushed = 0;
                            continue;
                        }
                    } else if (pushed == 0) {
                        continue;
                    }
                } else if (pushed == t->u.call.f30) {
                    pushed = 0;
                    continue;
                }
            }
        } else if (op == 0xd) {
            if (T_K(T_SRC(t)) != TK_REG || T_REG(T_SRC(t)) != T_ESP)
                continue;
        } else if (l->u.leaf.lflags & 0x20) {
            flag18 = 1;
            continue;
        }
    reset:
        last = 0;
        last2 = 0;
    }
}

// 10c2b720 regs: t ebx. Adjusts the esp-relative memrefs of the instructions between `last` and t by the size
// that the removed adjustment covered
void __fastcall LoFixStackIndir(TUPLE* t, TUPLE* last)
{
    int n;
    TUPLE *x, *l;

    if (T_OP(t) == 0xd)
        n = 4;
    else
        n = T_LO(T_SRC2(t));
    for (x = T_NX(last); x != t; x = T_NX(x)) {
        l = TupFindSrcRegInterf(x, T_ESP);
        if (l != 0 && (l->u.leaf.lflags & 0x20) != 0) {
            TUPLE** pl = &x;
            l = TupFindMemRef(x, l, pl);
            l->u.mem.disp += n;
        }
    }
}

// 10c2b770 a mov that a CMOV can express: a register destination, not a byte, from a register or symbol
int __fastcall LoLegalCMOV(TUPLE* t)
{
    unsigned char k;

    if (T_SZ(t) == 1)
        return 0;
    if (T_OP(t) != 1)
        return 0;
    if (T_K(T_DST(t)) != TK_REG)
        return 0;
    k = T_K(T_SRC(t));
    if (k != TK_SYM && k != TK_REG)
        return 0;
    return TupQuerySideEffectHelper(t, 1) == 0;
}

// 10c2b7b0 regs: t eax. Does the else-part starting at t define (or use) the register `leaf`'s register, so that
// the then-part's CMOV into it would clobber it?
int __fastcall LoTupElseDefs(TUPLE* t, TUPLE* leaf)
{
    TUPLE *l;
    SYM *a, *b;

    for (;;) {
        if (T_OP(t) != 1)
            return 0;
        for (l = T_SRC(t); l != 0; l = T_NX(l)) {
            if (T_K(l) == TK_REG) {
                a = T_REG(l);
                b = T_REG(leaf);
                if (a->base == b->base) {
                    if (a == b)
                        return 0;
                    if (a->offset < b->offset + b->size && b->offset < a->offset + a->size)
                        return 0;
                }
            }
        }
        a = T_REG(T_DST(t));
        b = T_REG(leaf);
        if (a->base == b->base && a->offset <= b->offset
            && a->offset + a->size >= b->offset + b->size)
            return 1;
        for (t = T_NX(t); t != 0; t = T_NX(t)) {
            if (T_ISINSTR(t) || T_K(t) == TK_LABEL)
                goto found;
            if (T_K(t) == TK_BLOCK)
                break;
        }
        t = 0;
    found:
        ;
    }
}

// 10c2b870 regs: first eax, the rest on the stack. Turns the movs of [first ...) into conditional moves: each
// `mov r,x` gets the condition operand `cond` and its destination as extra sources and opcode `cmov`
TUPLE* __fastcall LoConvertCMOVBlock(TUPLE* first, TUPLE* cond, unsigned long cmov, FBV* bv, TUPLE* elseStart)
{
    unsigned __int64 bits;
    TUPLE *t, *next, *next2;

    t = first;
    while (t != 0) {
        next = T_NX(t);
        if (T_K(t) != TK_PRAGMA) {
            if (T_OP(t) != 1)
                break;
            next2 = next;
            if (T_OP(next) == 0x2d9 && T_K(T_SRC(next)) == TK_REG && T_REG(T_DST(t)) == T_REG(T_SRC(next)))
                next2 = T_NX(next);
            if (T_K(T_DST(t)) == TK_REG && T_K(T_SRC(t)) == TK_REG && T_REG(T_DST(t)) == T_REG(T_SRC(t))) {
                T_UNLINK_FREE(t);
                t = next2;
                first = t;
                continue;
            }
            if (bv != 0) {
                bits = bv->bits[T_REG(T_DST(t))->base->key >> 6] & BIT_masks[T_REG(T_DST(t))->base->key & 63];
                if (bits != 0 && LoTupElseDefs(elseStart, T_DST(t)) != 0) {
                    t = next2;
                    first = t;
                    continue;
                }
            }
            T_OP(t) = cmov;
            TupAppendSrc(t, cond);
            TupAppendSrc(t, TupCopy(T_DST(t)));
            t = next2;
            first = t;
        } else {
            t = next;
            first = t;
        }
    }
    return T_PV(first);
}

// 10c2b980 `jcc L ; mov... ; L:` (and the if/else form with a `jmp`) becomes CMOVs when the blocks are tiny movs
#define CMOV_JMP(x) (T_K(x) == TK_BRANCH && x->u.br.ccsetters == 0 && T_OP(x) != 0x2c6 \
                     && (T_OP(x) <= 0x315 || T_OP(x) >= 0x477 || T_OP(x) == 0x381 || T_OP(x) == 0x399 \
                         || T_OP(x) == 0x408 || T_OP(x) == 0x409))

__declspec(noinline) int __fastcall LoLegalCMOV(TUPLE* t);

TUPLE* __fastcall LoTryCMOVBlock(TUPLE* br)
{
    TUPLE* next = T_NX(br);
    TUPLE *s, *label2 = 0, *u, *ret;
    int count = 0;
    FBV* bv = 0;
    unsigned char cc;

    if (PogoFlag != 0)
        return next;
    for (s = next; s != 0; s = T_NX(s))
        if (T_ISINSTR(s) || T_K(s) == TK_LABEL)
            goto found;
    s = 0;
found:
    while (T_OP(s) == 1) {
        unsigned char sk;
        if (T_SZ(s) == 1)
            return next;
        if (T_K(T_DST(s)) != TK_REG)
            return next;
        sk = T_K(T_SRC(s));
        if (sk != TK_SYM && sk != TK_REG)
            return next;
        if (TupQuerySideEffectHelper(s, 1) != 0)
            goto ret_next;
        count++;
        for (s = T_NX(s); s != 0; s = T_NX(s))
            if (T_ISINSTR(s) || T_K(s) == TK_LABEL)
                goto found2;
        s = 0;
    found2:
        ;
    }
    if (T_OP(s) == 0x2d9 && T_DST(s) == 0)
        s = TupFindNextLabelOrInstr(s);
    if (CMOV_JMP(s)) {
        SSR_LABEL* lab;
        if ((count > 1 || T_K(s) != TK_LABEL) && Speed != 0)
            goto ret_next;
        label2 = TupFindNextLabelOrInstr(s);
        if (label2 == 0 || T_K(label2) != TK_LABEL)
            goto ret_next;
        lab = (SSR_LABEL*)T_SRC(br)->u.sym.u.ssr;
        if (lab->tuple != label2 || (int)lab->refCount > 1)
            goto ret_next;
        bv = FbvCreate(7, 9);
        u = label2;
        for (;;) {
            u = TupFindNextLabelOrInstr(u);
            if (T_OP(u) != 1)
                break;
            if (LoLegalCMOV(u) == 0)
                goto drop_bv;
            count++;
            FbvSetBit(T_REG(T_DST(u))->base->key, bv);
        }
        if (T_OP(u) == 0x2d9 && T_DST(u) == 0)
            u = TupFindNextLabelOrInstr(u);
        lab = (SSR_LABEL*)T_SRC(s)->u.sym.u.ssr;
        if (T_K(u) != TK_LABEL || lab->tuple != u || (int)lab->refCount > 1) {
        drop_bv:
            *(SBV**)bv = rgbvFreeList[bv->kind];
            rgbvFreeList[bv->kind] = (SBV*)bv;
            goto ret_next;
        }
    } else {
        SSR_LABEL* lab;
        if ((count > 1 || T_K(s) != TK_LABEL) && Speed != 0)
            goto ret_next;
        if (T_K(s) != TK_LABEL)
            goto ret_next;
        lab = (SSR_LABEL*)T_SRC(br)->u.sym.u.ssr;
        if (lab->tuple != s || (int)lab->refCount > 1)
            goto ret_next;
        s = 0;
    }
    if (count > 2)
        goto free_bv;
    cc = T_TY(br) & 0xf;
    ret = LoConvertCMOVBlock(T_NX(br), T_SRC2(br), TupCCEncode[TupCCInverse[cc]] + 0x1e4, bv,
                             bv ? label2 : 0);
    if (s != 0) {
        ret = LoConvertCMOVBlock(T_NX(label2), T_SRC2(br), TupCCEncode[cc] + 0x1e4, 0, 0);
        TupRemoveBranch(s);
    }
    ret = T_NX(ret);
    TupRemoveBranch(br);
free_bv:
    if (bv != 0) {
        *(SBV**)bv = rgbvFreeList[bv->kind];
        rgbvFreeList[bv->kind] = (SBV*)bv;
    }
    return ret;
ret_next:
    return next;
}

// 10c2bcc0 regs: t esi. shl r,n -> n times add r,r
void __fastcall LoFinalSHLtoADD(TUPLE* t)
{
    __int64 n = T_SRC2(t)->u.icon.value;
    volatile int i;
    TUPLE *cur, *cp;

    T_OP(t) = 0x2d;
    TupReplaceSrc(t, T_SRC2(t), T_SRC(t));
    t->u.h.iflags &= 0xfb;
    n--;
    cur = t;
    for (i = 0; i < n; i++) {
        cp = TupCopy(t);
        T_PV(cp) = T_PV(cur);
        T_PV(cur) = cp;
        T_NX(cp) = cur;
        T_NX(T_PV(cp)) = cp;
        cur = cp;
    }
}

// 10c2bd40 regs: t edi. FP instructions read the control word (0x7f), fldcw-like opcode 0x65 writes it
void __fastcall loFixImplicitFCW(TUPLE* t)
{
    if ((T_TY(t) & 0xf000) != 0x5000 && T_OP(t) != 0x5b && T_OP(t) != 0x5a && T_OP(t) != 0x6d)
        goto dst;
    if (TupFindSrcSym(t, &RegSym[0x7f]) == 0) {
        TUPLE* r = TupAlloc(TK_REG);
        r->u.h.opcode = OPREG;
        r->u.h.type = 0xa002;
        r->u.reg.sym = &RegSym[0x7f];
        r->u.reg.reg = &RegSym[0x7f];
        TupAppendSrc(t, r);
    }
dst:
    if (T_OP(t) == 0x65 && TupFindDstSym(t, &RegSym[0x7f]) == 0)
        TupAppendDst(t, TupMakePhysReg(0x7f, 0xa002));
}
