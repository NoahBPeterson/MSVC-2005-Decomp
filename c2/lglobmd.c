// c2.dll lglobmd.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\lglobmd.obj, source P2\lglobmd.c): the machine
// dependent half of the late global optimizer (lglobopt.c). LmdBegin gives the SSA passes something to chew on:
// pseudo definitions of the registers live at entry (LmdInsertEntryDefaultPseudoDefinitions), pseudo uses of the
// registers live out at every return (LmdInsertLiveOutPseudoUses) and of every referenced local; LmdEnd takes
// the pseudo instructions and the redundant register moves away again. LmdEvaluateHiZero is the transfer function
// of the "high bits of the SSE register are zero" dataflow. Functions in original address order.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"lglobmd.c"

/* ---- il.h: tuple access shorthands ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TYP(t)      ((t)->u.h.type)
#define LEAF_SYM(l) ((l)->u.reg.sym)
#define LEAF_REG(l) ((l)->u.reg.reg)
#define IS_SYMLEAF(l) (K(l) == TK_REG || K(l) == TK_SYM)    // (1 << kind) & 6

/* ---- lglobmd.obj's globals (VAs from the disassembly) ---- */
#define SYM_P40(s)  (*(u8*)((char*)(s) + 0x40)) // SYM +0x40 low byte (gate of the NoCodeGenPass tracking test)

#define REGSYM(n)   ((SYM*)0x10d09f70 + (n))    // _RegSym[]: SYM, 0x60 stride, index = register number
#define REGUSED(n)  (*(int*)(0x10d40c40 + (n) * 4))             // _RegUsed[]
#define REGATTR(n)  (*(const u8*)(0x10cec9c0 + (n) * 4))        // _RegAttrib[]: 4-byte entries
#define FLAGS_SYM() (REGSYM(FLAGS_REGNO))       // 0x10d0cb50, the condition-code pseudo register
#define RSP_SYM()   ((SYM*)0x10d0a150)          // _RegSym[5], the stack pointer
#define RGBV7       (*(SBV**)0x10d0d5ac)        // rgbvFreeList[7], the SBV header free list LmdBegin uses

#define FLAGS_REGNO 0x75                        // RegSym[0x75] = the flags pseudo register (0x10d0cb50)
#define RSP_REGNO   5                           // RegSym[5] = 0x10d0a150, the stack pointer
#define XMM0_REG    0x54                        // first of the SSE registers in RegSym[]; the HiZero sets hold
                                                // 3 bits per register (the three high-part lanes)

/* ---- c2.h: per-function register tables and state ---- */
#define FUNCF2_B4 0x10u                         // FUNC.flags2 bit 0x10: the return address may be taken

#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

/* A fresh register leaf for physical register `r` (a stand-in operand of a pseudo instruction). */
__forceinline static TUPLE* LmdRegLeaf(SYM* r)
{
    TUPLE* l = TupAlloc(TK_REG);
    OPC(l) = OPREG;
    TYP(l) = r->ty;
    l->u.reg.sym = r;
    l->u.reg.reg = r;
    return l;
}

/* A new OPSIDEEFFECT pseudo instruction of type ty (TK_EHINSTR), line = the current line offset. */
__forceinline static TUPLE* LmdNewSideEffect(TY ty)
{
    TUPLE* se = TupAlloc(TK_EHINSTR);
    se->u.h.iflags |= 1;
    OPC(se) = OPSIDEEFFECT;
    TYP(se) = ty;
    se->u.ins.line = (unsigned short)LineOffset;
    return se;
}

/* The original inlines the list splice (tuple.obj's TupInsertAfter, cf. interf.h's TupInsertAfterInl). */
__forceinline static void LmdInsertAfterInl(TUPLE* a, TUPLE* b)
{
    b->u.h.next = a->u.h.next;
    a->u.h.next = b;
    b->u.ins.prev = a;
    b->u.h.next->u.ins.prev = b;
}

// 10ccac90 (332 bytes)  regs: f eax.  Undo LmdBegin: drop the pseudo instructions (OPEQ/OPNE-like 0x2b7/0x2b8 and
// OPKILLREGS 0x2d8), turn `cmp reg, 0` into `test reg, reg`, and delete `mov r, r` copies of one register.
NOINL
void __fastcall LmdEnd(FUNC* f, int a)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = NEXT(b->first);
    while (t != end) {
        TUPLE* cur = t;
        unsigned op = OPC(cur);
        int movelim = 0;
        t = NEXT(cur);
        if (op < 0x182) {
            if (op == 0x181) {
                movelim = 1;
            } else if (op < 0x120) {
                if (op == 0x11f || op == 1) {
                    movelim = 1;
                } else if (op == 0x2f) {
                    TUPLE* s = SRC(cur);
                    if (K(s) == TK_REG && K(NEXT(s)) == TK_ICONST && (int)NEXT(s)->u.icon.value == 0) {
                        OPC(cur) = 0x33;
                        TupReplaceSrc(cur, NEXT(s), s);
                    }
                }
            } else if (op == 0x125 || op == 0x17f) {
                movelim = 1;
            }
        } else if (op > 0x269) {
            if (op >= 0x2b7 && (op <= 0x2b8 || op == 0x2d8)) {
                PREV(cur)->u.h.next = t;
                NEXT(cur)->u.ins.prev = PREV(cur);
                TupFree(cur);
            }
            continue;
        } else if (op >= 0x268 || op == 0x189 || op == 0x1fd) {
            movelim = 1;
        }
        if (movelim) {
            TUPLE* s = SRC(cur);
            if (K(s) == TK_REG) {
                SYM* sr = LEAF_REG(s);
                if (sr->kind == SK_REG) {
                    TUPLE* d = DST(cur);
                    if (K(d) == TK_REG) {
                        SYM* dr = LEAF_REG(d);
                        if (dr->kind == SK_REG && dr == sr) {
                            if (FWvmManagedNative && !Wvm_flag && ((LEAF_SYM(s)->fl6 ^ LEAF_SYM(d)->fl6) & 0x40))
                                continue;
                            {
                                TUPLE* x = NEXT(PREV(cur));
                                PREV(x)->u.h.next = NEXT(x);
                                NEXT(x)->u.ins.prev = PREV(x);
                                TupFree(x);
                            }
                        }
                    }
                }
            }
        }
    }
}
INL

// 10ccade0 (634 bytes)  regs: f stack.  Insert the entry/return pseudo instructions, then give every local symbol
// that the function references one OPSIDEEFFECT definition after the entry (so the SSA passes see an initial value).
NOINL
void __fastcall LmdBegin(FUNC* f, int a)
{
    SBV* seen;
    TUPLE* entry = 0;
    TUPLE* end;
    TUPLE* t;
    {
        SBV* free = RGBV7;
        if (free != 0) {
            seen = free;
            RGBV7 = *(SBV**)free;
            *(TUPLE**)free = 0;
        } else {
            seen = (SBV*)getmem(7, 8);
        }
    }
    seen->kind = 7;
    end = ((BLOCK*)f->fg->g.last)->end;
    for (t = NEXT(((BLOCK*)f->fg->g.first)->first); t != end;) {
        TUPLE* cur = t;
        TUPLE* l;
        int pass;
        t = NEXT(cur);
        if (K(cur) == TK_RETURN) {
            LmdInsertLiveOutPseudoUses(f, cur);
            continue;
        }
        if (K(cur) == TK_ENTRY) {
            LmdInsertEntryDefaultPseudoDefinitions(f, cur);
            entry = cur;
            continue;
        }
        if (K(cur) == TK_BLOCK || !(cur->u.h.iflags & 1))
            continue;
        l = SRC(cur);
        pass = 0;
        for (;;) {
            if (l == 0) {
                if (pass != 0)
                    break;
                l = DST(cur);
                pass = 1;
                if (l == 0)
                    break;
            }
            if (K(l) == TK_SYM) {
                SYM* s = LEAF_SYM(l);
                SYM* base;
                int tracked;
                TUPLE* se;
                TUPLE* d;
                s->fl6 |= 0x80;
                base = s->base;
                if (NoCodeGenPass == 0)
                    tracked = K(l) == TK_REG
                                  ? (LEAF_REG(l)->kind == SK_REG && (TYP(l) & 0xf000) == 0x5000)
                                  : (K(l) != TK_SYM || base->equivNext != 0
                                     || !(s->kind == 3 || s->kind == 4 || s->kind == 5 || s->kind == 6)
                                     || ((s->fl5 & 2) && !(s->fl6 & 0x80)));
                else
                    tracked = K(l) == TK_SYM && (SYM_P40(s) & 4) != 0;
                if (tracked && K(l) != TK_REG) {
                    unsigned key = base->key;
                    if (!SbvTestBit(seen, key)) {
                        SbvSetBitGInl(key, seen);
                        se = LmdNewSideEffect(base->ty);
                        d = TupAlloc(TK_SYM);
                        OPC(d) = SymExtractOpcode[base->kind];
                        TYP(d) = base->ty;
                        d->u.sym.u.sym = base;
                        TupAppendDst(se, d);
                        TupInsertAfter(entry, se);
                    }
                }
            }
            l = NEXT(l);
        }
    }
    SbvFreeList(seen);
    *(SBV**)seen = rgbvFreeList[seen->kind];
    rgbvFreeList[seen->kind] = seen;
}
INL

// 10ccb060 (903 bytes)  regs: f stack, entry stack.  After the function entry: the stack/frame registers, the flags and
// the registers the function uses (8 integer, 8 SSE) are "defined" by OPSIDEEFFECT pseudo instructions.
NOINL
void __fastcall LmdInsertEntryDefaultPseudoDefinitions(FUNC* f, TUPLE* entry)
{
    TUPLE* se;
    TUPLE* l;
    SYM* r;
    int i;
    se = LmdNewSideEffect(RSP_SYM()->ty);
    TupAppendDst(se, LmdRegLeaf(RSP_SYM()));
    if (f->paramFrameReg != RSP_SYM())
        TupAppendDst(se, LmdRegLeaf(REGSYM(f->paramFrameReg->key)));
    if (f->localFrameReg != RSP_SYM() && f->localFrameReg != f->paramFrameReg)
        TupAppendDst(se, LmdRegLeaf(REGSYM(f->localFrameReg->key)));
    TupInsertAfter(entry, se);
    se = LmdNewSideEffect(FLAGS_SYM()->ty);
    TupAppendDst(se, LmdRegLeaf(FLAGS_SYM()));
    TupInsertAfter(entry, se);
    se = 0;
    for (r = REGSYM(1), i = 8; i != 0; r++, i--) {
        if (REGUSED(r->key)) {
            l = LmdRegLeaf(r);
            if (se == 0)
                se = LmdNewSideEffect(REGSYM(1)->ty);
            TupAppendDst(se, l);
        }
    }
    if (se)
        TupInsertAfter(entry, se);
    se = 0;
    for (r = REGSYM(XMM0_REG), i = 8; i != 0; r++, i--) {
        if (REGUSED(r->key)) {
            l = LmdRegLeaf(r);
            if (se == 0)
                se = LmdNewSideEffect(REGSYM(XMM0_REG)->ty);
            TupAppendDst(se, l);
        }
    }
    if (se)
        TupInsertAfter(entry, se);
}
INL

// 10ccb3f0 (246 bytes)  regs: f stack, ret stack.  After the return: an OPSIDEEFFECT that reads the stack pointer
// and the frame registers (they are live out of every return).
NOINL
void __fastcall LmdInsertLiveOutPseudoUses(FUNC* f, TUPLE* ret)
{
    TUPLE* se = LmdNewSideEffect(RSP_SYM()->ty);
    TupAppendSrc(se, LmdRegLeaf(RSP_SYM()));
    if (f->paramFrameReg != RSP_SYM())
        TupAppendSrc(se, LmdRegLeaf(REGSYM(f->paramFrameReg->key)));
    if (f->localFrameReg != RSP_SYM() && f->localFrameReg != f->paramFrameReg)
        TupAppendSrc(se, LmdRegLeaf(REGSYM(f->localFrameReg->key)));
    {
        TUPLE* nx = NEXT(ret);
        NEXT(se) = nx;
        NEXT(ret) = se;
        PREV(se) = ret;
        PREV(nx) = se;
    }
}
INL

// 10ccb4f0 (687 bytes)  regs: t edi.  Instructions the late optimizer must not delete or move: a fixed list of
// machine opcodes (string ops, in/out, push/pop of flags, cpuid...), or anything touching a special register
// (RegAttrib bit 1), a volatile operand, or the return-address slot of a function that takes it.
NOINL
int __fastcall LmdIsSpecialInstr(TUPLE* t)
{
    unsigned op = OPC(t);
    TUPLE* l;
    int pass;
    if (op <= 0x10b) {
        if (op != 0x10b) {
            switch (op) {
            case 7: case 8: case 10: case 0xb: case 0xe: case 0x10: case 0x1b: case 0x1d: case 0x36: case 0x39:
            case 0x9c: case 0xa2: case 0xa9: case 0xb2: case 0xb3: case 0xdb: case 0xdc: case 0xdd: case 0xe5:
            case 0xfe: case 0xff: case 0x100: case 0x101: case 0x102: case 0x103:
                return 1;
            default:
                goto check_operands;
            }
        }
        return 1;
    } else if (op <= 0x272) {
        if (op < 0x26a) {
            switch (op) {
            case 0x11b: case 0x130: case 0x131: case 0x132: case 0x133: case 0x138: case 0x13b: case 0x146:
            case 0x147: case 0x148: case 0x17a: case 0x17d: case 0x1a7: case 0x1ab: case 0x1bd: case 0x1c4:
            case 0x1c5:
                return 1;
            default:
                goto check_operands;
            }
        }
        return 1;
    } else if (op != 0x298) {
check_operands:
        l = SRC(t);
        pass = 0;
        for (;;) {
            unsigned char k;
            if (l == 0) {
                if (pass++)
                    return 0;
                l = DST(t);
                if (l == 0)
                    return 0;
            }
            k = K(l);
            if (k == TK_REG) {
                int key = LEAF_REG(l)->base->key;
                if (key != FLAGS_REGNO && (REGATTR(key) & 2))
                    return 1;
            } else if ((((1u << k) & 6) || k == TK_INDIR) && (l->u.leaf.lflags & 0x40)) {
                return 1;
            } else if ((Function->flags2 & FUNCF2_B4) && k == TK_SYM
                       && LEAF_SYM(l)->base == ReturnAddr->sym) {
                return 1;
            }
            l = NEXT(l);
        }
    }
    return 1;
}
INL

// 10ccb7a0 (1419 bytes)  regs: b stack, bi, bits.  Transfer function of block b for the SSE-register "high part is
// zero" dataflow: *bits holds 3 bits per SSE register (RegSym[0x54 + n]); each instruction clears the bits of the
// registers it overwrites with unknown high parts and sets the bits of the lanes it provably zeroes.
NOINL
void __fastcall LmdEvaluateHiZero(BLOCK* b, BLKINFO* bi, unsigned* bits)
{
    TUPLE* t;
    TUPLE* end = b->end;
    if (bi->cvts) {
        LGOLIST* n = bi->cvts;
        while (n->next)
            n = n->next;
        n->next = LgoCvtRecycleList;
        LgoCvtRecycleList = bi->cvts;
        bi->cvts = 0;
    }
    for (t = NEXT(b->first); t != end; t = NEXT(t)) {
        TUPLE* d;
        if (!(t->u.h.iflags & 1))
            continue;
        for (d = DST(t); d; d = NEXT(d)) {
            unsigned cls = TYP(d) >> 12;
            if ((cls == 0xd || cls == 0xe || cls == 0xf) && K(d) == TK_REG && LEAF_REG(d)->kind == SK_REG) {
                SYM* r = LEAF_REG(d);
                TUPLE* a = SRC(t);
                unsigned sh = (r->base->key - XMM0_REG) * 3;
                unsigned b2 = 1u << (sh + 2);
                unsigned b1 = 1u << (sh + 1);
                unsigned b0 = 1u << sh;
                unsigned hi = b1 + b2, all = b0 + hi;
                unsigned char sameReg = 0;
                unsigned clear = 0, set = 0;
                int srcIdx = -1;
                if (a && K(a) == TK_REG) {
                    unsigned ac = TYP(a) >> 12;
                    sameReg = r == LEAF_REG(a);
                    if (ac == 0xd || ac == 0xe || ac == 0xf)
                        srcIdx = LEAF_REG(a)->base->key - XMM0_REG;
                }
                bi->f10 = 1;
                {
                    unsigned op = OPC(t);
                    if (op < 0x1fd) {
                        switch (op) {
                        case 0x1fc:
                            set = all;
                            break;
                        case 0xfc: case 0x140: case 0x19c:
                            clear = all;
                            if (sameReg)
                                set = all;
                            break;
                        case 0x115:
                            break;
                        case 0x11f: case 0x126: case 0x17f: case 0x181: case 0x182: case 0x18b:
                            clear = all;
                            if (srcIdx != -1) {
                                unsigned in = *bits;
                                unsigned s3 = srcIdx * 3;
                                if (in & (1u << s3)) set = b0;
                                if (in & (1u << (s3 + 1))) set |= b1;
                                if (in & (1u << (s3 + 2))) set |= b2;
                            }
                            break;
                        case 0x120: case 0x144: case 0x183:
                            clear = hi;
                            break;
                        case 0x125:
                            if (K(a) != TK_REG)
                                set = all;
                            break;
                        case 0x172:
                            bi->f0c = 1;
                            if (srcIdx != -1 && (*bits & (1u << (srcIdx * 3 + 1)))) {
                                unsigned m = 1u << (srcIdx * 3 + 2);
                                if (*bits & m)
                                    LgoAddCvts(bi, t);
                            }
                            break;
                        case 0x173:
                            clear = b0;
                            break;
                        case 0x174:
                            bi->f0c = 1;
                            if (srcIdx != -1) {
                                unsigned in = *bits;
                                unsigned s3 = srcIdx * 3;
                                if ((in & (1u << s3)) && (in & (1u << (s3 + 1)))) {
                                    unsigned m = 1u << (s3 + 2);
                                    if (in & m)
                                        LgoAddCvts(bi, t);
                                }
                            }
                            clear = b0;
                            break;
                        case 0x189:
                            if (K(a) != TK_REG)
                                set = hi;
                            break;
                        case 0x18a:
                            set = hi;
                            break;
                        default:
                            clear = all;
                            break;
                        }
                    } else {
                        switch (op) {
                        case 0x1fd:
                            if (K(a) != TK_REG)
                                set = hi;
                            break;
                        case 0x223: case 0x225: case 0x227: case 0x229: case 0x22b: case 0x231: case 0x233:
                        case 0x23c: case 0x23d: case 0x23e: case 0x23f: case 0x240: case 0x241: case 0x242:
                        case 0x243:
                            break;
                        case 0x249: case 0x252: case 0x253: case 0x254: case 0x255: case 0x256: case 0x257:
                        case 0x258: case 0x259: case 0x25b: case 0x25d: case 0x25f: case 0x261: case 0x265:
                        case 0x267:
                            clear = b0;
                            break;
                        default:
                            clear = all;
                            break;
                        }
                    }
                }
                if ((b0 & clear) && (b0 & *bits)) *bits -= b0;
                if ((b1 & clear) && (b1 & *bits)) *bits -= b1;
                if ((b2 & clear) && (b2 & *bits)) *bits -= b2;
                *bits |= set;
            } else if (K(d) == TK_REGSET) {
                /* c2 keeps this 12-byte iterator unaligned; SBVITER's __int64 would force an 8-byte frame. */
                unsigned char it[12];
                unsigned r = SbvNextEx((SBV*)(size_t)d->u.set.value, (SBVITER*)it);
                while (r != 0xffffffff) {
                    if (r - XMM0_REG <= 0x1f) {
                        unsigned sh = (REGSYM(r)->base->key - XMM0_REG) * 3;
                        unsigned c0 = 1u << sh, c1 = 1u << (sh + 1), c2 = 1u << (sh + 2);
                        if (c0 & *bits) *bits -= c0;
                        if (c1 & *bits) *bits -= c1;
                        if (c2 & *bits) *bits -= c2;
                    }
                    r = SbvNextEx(0, (SBVITER*)it);
                }
            }
        }
    }
}
INL
