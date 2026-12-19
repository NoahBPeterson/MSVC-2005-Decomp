// c2.dll pogomd.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogomd.obj)
// PGO machine-dependent part: probe lowering (value / path / int64 compare probes and the XMM save/restore around
// them), shrink-wrapping of callee-saved register saves ("HCO Shrink Wrap": SingleDefOpt, OptTrace, OptIfThenElse,
// SbInit/SbUnInit, SeparateDeadTrace), the register-substitution helpers PogoSb uses (CanSubstitute, FoldLEA, ...),
// and a few opcode predicates.
// modules.h declares PogoMdInitSeparation as __fastcall; its real convention is __stdcall (f on the stack, ret 4).
#define PogoMdInitSeparation PogoMdInitSeparation_hdr
#define PogoMdAddStackRefReg PogoMdAddStackRefReg_hdr
#define PogoMdLowerPathProbe PogoMdLowerPathProbe_hdr
#define PogoMdSbUnInit PogoMdSbUnInit_hdr
#define PogoMdCleanCalleeSaved PogoMdCleanCalleeSaved_hdr
#define PogoMdFallThroughProbeLoc PogoMdFallThroughProbeLoc_hdr
#define PogoMdSaveXMM PogoMdSaveXMM_hdr
#define PogoMdRestoreXMM PogoMdRestoreXMM_hdr
#include "c2.h"
#undef PogoMdInitSeparation
#undef PogoMdAddStackRefReg
#undef PogoMdLowerPathProbe
#undef PogoMdSbUnInit
#undef PogoMdCleanCalleeSaved
#undef PogoMdFallThroughProbeLoc
#undef PogoMdSaveXMM
#undef PogoMdRestoreXMM
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <stdarg.h>
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146)
#define ICE_FILE C2_SRCDIR L"pogomd.c"

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))

// tuple field shorthands [il.h]
#define OPC(t)   ((t)->u.h.opcode)
#define KIND(t)  ((t)->u.h.kind)
#define SRC(t)   ((t)->u.instr.src)
#define DST(t)   ((t)->u.instr.dst)
#define PREV(t)  ((t)->u.ins.prev)
#define NEXT(t)  ((t)->u.h.next)
#define ISINS(t) (((t)->u.h.iflags & 1) != 0)
#define TBLK(t)  ((t)->u.ins.x24.bb)        // instruction: owning block [il.h INSTRHDR 0x24; SingleDefOpt stamps it]
#define LREG(l)  ((l)->u.reg.reg)           // TK_REG leaf: physical register SYM (+0x1c)
#define LBASE(l) (LREG(l)->base)            // its base register
#define LKEY(l)  (LBASE(l)->key)            // base register number
#define LFL(l)   ((l)->u.leaf.lflags)       // +0x14: 0x0f scale, 0x20 address component, 0x40 volatile
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define LASTBLK(f)  ((BLOCK*)(f)->fg->g.last)
#define BLK_COUNT(b) (*(__int64*)((char*)(b) + 0x190))    // BLOCK.count [il.h]
#define BLK_FLAGS(b) ((b)->n.flags)
#define BLK_TRACEMARK 0x20000000u           // GRNODE.flags: block is on the trace being shrink-wrapped [opt.h]
#define BLK_DONE      0x00000002u           // GRNODE.flags: block already received the moved saves [opt.h]
#define BVMASK_TEST(fbv, n) (((FBV*)(fbv))->bits[(unsigned)(n) >> 6] & BIT_masks[(unsigned)(n) & 63])

// register numbers: RegSym[5] (0x10d0a150) is the stack pointer, RegSym[6] the frame register, RegSym[3] ebx [regalloc.h]
#define RS_ESP (&RegSym[5])
// the copy-like opcodes (mov and its variants) [opt.h]
#define ISMOVOP(o) ((o) == 1 || (o) == 0x11f || (o) == 0x1fd || (o) == 0x17f || (o) == 0x181 || (o) == 0x125 || (o) == 0x189)
// a jump the encoder can emit in 5 bytes (jmp rel32) rather than 6 (jcc rel32) [opt.h]
#define IS_PLAIN_JMP(op) ((op) != 0x2c6 && ((op) < 0x316 || (op) > 0x476 || (op) == 0x381 || (op) == 0x399 || (op) == 0x408 || (op) == 0x409))
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// a leaf for physical register r with the given type word (TupAlloc kind 1, opcode OPREG 0x279) [tuple.h]
static TUPLE* PogoMdRegLeaf(SYM* r, TY ty)
{
    TUPLE* l = TupAlloc(TK_REG);
    OPC(l) = 0x279;
    l->u.h.type = ty;
    l->u.reg.sym = r;
    l->u.reg.reg = r;
    return l;
}
// a TSYM leaf (kind 2: +0x18 = symbol) with opcode `op`, type `ty` and symbol `s` [tuple.h TupMakeSym's shape]
static TUPLE* PogoMdSymLeaf(unsigned op, TY ty, SYM* s)
{
    TUPLE* l = TupAlloc(TK_SYM);
    OPC(l) = op;
    l->u.h.type = ty;
    l->u.sym.u.sym = s;
    return l;
}
// push a value on the stack: esp = esp op value (opcode 0xd), inserted by `ins` at `where` (both 0 = not inserted)
static __forceinline TUPLE* PogoMdPush(TUPLE* value, TUPINSERTFN ins, TUPLE* where)
{
    TUPLE* a = TupMakePhysReg(5, 0x1004);
    TUPLE* b = TupMakePhysReg(5, 0x1004);
    return TupMakeBinary(0xd, 0x1004, b, value, a, ins, where);
}
// unlink a tuple from its stream (what TupRemove does without freeing)
static void PogoMdUnlink(TUPLE* t)
{
    if (PREV(t))
        NEXT(PREV(t)) = NEXT(t);
    if (NEXT(t))
        PREV(NEXT(t)) = PREV(t);
}
// insert n after p (TupInsertAfter 10bf0e10's body, which c2's LTCG inlined at every caller: it also keeps the
// stream's circular TK_BLOCK link and the back link of the following tuple consistent)
static void PogoMdInsertAfter(TUPLE* p, TUPLE* n)
{
    TUPLE* q = NEXT(p);
    NEXT(n) = q;
    NEXT(p) = n;
    PREV(n) = p;
    PREV(q) = n;
}
// return a Gopt list to the shared free list
static void PogoMdFreeGoptList(GOPTLIST** headp)
{
    GOPTLIST* l = *headp;
    if (l) {
        GOPTLIST* e = l;
        while (e->next)
            e = e->next;
        e->next = GoptListNextAvail;
        GoptListNextAvail = l;
        *headp = 0;
    }
}

// 10cbe600  is this intrinsic number one that makes a call (lib helper); regs: intrin ax
int __fastcall PogoMdIntrinIsCall(unsigned short intrin)
{
    switch (intrin) {
    case 0xd7: case 0xd8: case 0xdb: case 0x12b:
    case 0x151: case 0x152:
    case 0x6d9: case 0x6eb:
        return 1;
    }
    return 0;
}

// 10cbe6a0  call ___PogoPushAllXmm@0 after `where`; the insert function argument is ignored (always TupInsertAfter); regs: where on the stack
NOINL
void __fastcall PogoMdSaveXMM(TUPLE* where)
{
    SSR* lib;
    TUPLE* target;
    TUPLE* call;
    TUPLE* leaf;

    if (FUsedXmm != 0) {
        lib = libentry("___PogoPushAllXmm@0", 0, 0);
        target = TupAlloc(TK_CODEADDR);
        OPC(target) = 0x283;
        target->u.h.type = TyPtrType;
        target->u.sym.u.ssr = lib;
        leaf = TupAlloc(TK_REG);
        OPC(leaf) = 0x279;
        leaf->u.h.type = 0x1004;
        leaf->u.reg.sym = &RegSym[5];
        leaf->u.reg.reg = &RegSym[5];
        call = TupMakeCall(0xe, 0x1004, leaf, target, 4, TupInsertAfter, where);
        call->u.call.f30 = -128;
    }
}
INL

// 10cbe720  call ___PogoPopAllXmm@0 after `where`; regs: where on the stack
NOINL
void __fastcall PogoMdRestoreXMM(TUPLE* where)
{
    SSR* lib;
    TUPLE* target;
    TUPLE* call;
    TUPLE* leaf;

    if (FUsedXmm != 0) {
        lib = libentry("___PogoPopAllXmm@0", 0, 0);
        target = TupAlloc(TK_CODEADDR);
        OPC(target) = 0x283;
        target->u.h.type = TyPtrType;
        target->u.sym.u.ssr = lib;
        leaf = TupAlloc(TK_REG);
        OPC(leaf) = 0x279;
        leaf->u.h.type = 0x1004;
        leaf->u.reg.sym = &RegSym[5];
        leaf->u.reg.reg = &RegSym[5];
        call = TupMakeCall(0xe, 0x1004, leaf, target, 4, TupInsertAfter, where);
        call->u.call.f30 = 128;
    }
}
INL

// 10cbe7a0  the push (or two pushes: high word first for a vector element of 8 bytes) of a probed value, not yet inserted;
// the first operand's register is widened (movzx/movsx 0xc2/0xc4) or its constant extended in place; returns the last
// tuple of the chain; regs: t ecx, where and vec on the stack
TUPLE* __fastcall PogoMdLowerValueProbe(TUPLE* t, TUPLE* where, enum POGO_VECTOR_ENUM vec)
{
    TUPLE* src = SRC(t);
    unsigned short ty = src->u.h.type & 0xfff;
    TUPLE* volatile hi = 0;
    TUPLE* lo;
    TUPLE* r;

    if (KIND(src) == TK_REG) {
        if (ty != 4) {
            SYM* reg = &RegSym[src->u.reg.reg->base->key];
            TUPLE* leaf = PogoMdRegLeaf(reg, 0x1004);
            TUPLE* u = TupMakeUnary(0xc2 + 2 * ((src->u.h.type & 0xf000) == 0x1000), 0x1004, leaf, src, TupInsertBefore, where);
            src = DST(u);
        }
    } else if (ty != 4) {
        if (ty < 4) {
            long v = (long)src->u.icon.value;          // sign-extend the low word in place
            src->u.icon.value = (__int64)v;
        } else
            hi = LoI64HiWord(t, src, 0, 0);
    }
    lo = PogoMdPush(src, 0, 0);
    if (vec == POGOVEC_VALUE) {
        if (hi == 0)
            hi = TupMakeIntConst(0x1004, 0);
        r = PogoMdPush(hi, 0, 0);
        PREV(lo) = r;
        NEXT(r) = lo;
        return r;
    }
    return lo;
}

// 10cbe940  push the probe's function pointer and index before `t`; regs: f, t on the stack
void __fastcall PogoMdLowerPathProbe(FUNC* f, TUPLE* t)
{
    char* probe = (char*)ATP(t, 0x20);
    TUPLE* v;

    if (AT32(probe, 0x1c) != 0) {
        v = TupAlloc(TK_ICONST);
        v->u.h.opcode = OPICONST;
        v->u.h.type = 0x1004;
        v->u.icon.value = (int)AT32(probe, 0x24);
    } else {
        SYM* reg = &RegSym[f->paramFrameReg->key];
        TUPLE* base = TupAlloc(TK_REG);
        base->u.reg.sym = reg;
        base->u.reg.reg = reg;
        base->u.h.opcode = OPREG;
        base->u.h.type = 0x1004;
        v = TupMakeIndir(0x27c, 0x3004, 0, 0xc, base, 0, 5, 0xff);
    }
    PogoMdPush(v, TupInsertBefore, t);
    v = TupAlloc(TK_ICONST);
    v->u.h.opcode = OPICONST;
    v->u.h.type = 0x1004;
    v->u.icon.value = (int)AT32((char*)ATP(probe, 0x20), 0x20);
    PogoMdPush(v, TupInsertBefore, t);
}

// 10cbeab0  lower a value probe: call __PogoRuntimeVector with the value (an integer constant, or the template's data
// symbol when `tmpl` is given) pushed after `t`, then splice the already-lowered operand pushes `list` after t; the XMM
// registers are saved around it; regs: tmpl eax, t, list and vec on the stack
NOINL
void __fastcall PogoMdLowerProbe(TUPLE* t, TUPLE* list, struct tagPOGOVALUETEMPLATE* tmpl, enum POGO_VECTOR_ENUM vec)
{
    TUPLE* leaf = (TUPLE*)ATP(t, 0x20);
    TUPLE* val;
    TUPLE* e;
    TUPLE* call;
    TUPLE* p;
    SYM* sym;
    int n;
    int cnt;

    if (OPC(leaf) == 0xd || OPC(leaf) == 0xe)
        val = (TUPLE*)AT32(leaf, 0x18);
    else {
        int sz = AT32(leaf, 0x10);
        if (vec != POGOVEC_INT)
            sz *= 8;
        if (tmpl == 0)
            val = TupMakeIntConst(0x1004, (__int64)sz);
        else {
            tmpl->size = sz;
            sym = SymMakeUserVar(PogoEmitTemplateData(tmpl));
            val = TupAlloc(TK_DATAADDR);
            OPC(val) = 0x27b;
            val->u.h.type = TyPtrType;
            val->u.sym.u.sym = sym;
        }
    }
    PogoMdRestoreXMM(t);
    n = (TyPtrType & 0xfff) * vec;
    sym = SymMakeEquiv(SymMakeUserVar(libentry("__PogoRuntimeVector", 0, 0)), 0x1004, 0, n);
    e = PogoMdSymLeaf(0x27b, 0x1004, sym);
    call = TupMakeCall(0xe, 0x1004, TupMakePhysReg(0x75, 0x9000), e, 0, TupInsertAfter, t);
    TupAppendSrc(call, TupMakePhysReg(5, 0x1004));
    cnt = 4;
    for (p = list; p; p = NEXT(p))
        cnt += 4;
    call->u.call.f30 = cnt;
    PogoMdPush(val, TupInsertAfter, t);
    if (list) {
        TUPLE* after = NEXT(t);
        TUPLE* last;
        NEXT(t) = list;
        PREV(list) = t;
        if (after) {
            last = list;
            while (NEXT(last))
                last = NEXT(last);
            NEXT(last) = after;
            PREV(after) = last;
        }
    }
    PogoMdSaveXMM(t);
}
INL

// 10cbed00  turn the probe record of an int64 comparison branch into the pair it was counted with; regs: a eax, b on the stack
void __fastcall PogoMdProbeInt64Compare(TUPLE* a, TUPLE* b)
{
    char* rec = (char*)ATP(b, 0x20);       // b's probe record
    char* pi;
    int type = AT32(rec, 0x10);

    if (type == 0) {
        pi = (char*)PogoSetBranchInfo(a, 3, AT32(rec, 8));
        type = 3;
    } else {
        pi = (char*)getmem(0, 0x50);
        AT32(pi, 4) = 0x13;
        AT32(pi, 0) = (unsigned)PogoCurCallSite;
        ATP(a, 0x20) = pi;
        AT32(pi, 0x10) = 4;
        AT8(pi, 0x15) = AT8(a, 0xa) & 0xf;
        AT16(pi, 0x16) |= 3;
        type = 4;
    }
    if (PogoFlag == 2) {
        AT32(pi, 0x20) = 0;
        AT32(pi, 0x24) = 0;
        *(unsigned __int64*)(pi + 0x28) = *(unsigned __int64*)(rec + 0x28) + *(unsigned __int64*)(rec + 0x20);
        AT16(pi, 0x16) |= 0x10;
    }
    if (type != 4) {
        unsigned char c1 = AT8(rec, 0x15);
        unsigned char c2 = AT8(b, 0xa) & 0xf;
        unsigned char cc;
        if (TupCCUnsigned[c1] != 0)
            c1 = TupCCUnsigned[c1];
        if (TupCCUnsigned[c2] != 0)
            c2 = TupCCUnsigned[c2];
        if (c1 != c2) {
            cc = TupCCInverse[AT8(pi, 0x15)];
            AT8(pi, 0x15) = cc;
        }
        cc = AT8(rec, 0x14) + 0x2d;
        cc = cc + cc;
        AT8(pi, 0x14) = cc;
        if (AT32(ATP(SRC(a), 0x18), 0x33) != AT32(ATP(SRC(b), 0x18), 0x33))
            cc++;
        AT8(pi, 0x14) = cc;
        AT16(pi, 0x16) |= 0x20;
        AT16(rec, 0x16) |= 0x20;
        PogoSetBranchStatus(pi, 0);
    }
}

// 10cbee20  under -LTCG:PGI (PogoFlag 1) put an OPPROBE (0x2f1) tuple after t carrying t's probe record; regs: t esi
void __fastcall PogoMdProbeTryEnd(TUPLE* t)
{
    void* probe = ATP(t, 0x20);
    TUPLE* p;
    unsigned one;

    if (PogoFlag == 1) {
        p = TupAlloc(TK_EHINSTR);
        p->u.ins.line = (u16)LineOffset;
        OPC(p) = 0x2f1;
        one = 1;
        p->u.h.iflags |= one;
        p->u.h.type = 0x1004;
        ATP(p, 0x20) = probe;
        NEXT(p) = NEXT(t);
        NEXT(t) = p;
        PREV(p) = t;
        PREV(NEXT(p)) = p;
        AT32(probe, 0x18) |= one;
    }
}

// 10cbee70  an OPPROBE (0x2f1) tuple after t carrying t's probe record; regs: t esi
void __fastcall PogoMdProbeCatch(TUPLE* t)
{
    void* probe;
    TUPLE* p;

    probe = ATP(t, 0x20);
    p = TupAlloc(TK_EHINSTR);

    p->u.ins.line = (u16)LineOffset;
    ATP(p, 0x20) = probe;
    p->u.h.iflags |= 1;
    OPC(p) = 0x2f1;
    p->u.h.type = 0x1004;
    {
        TUPLE* q = NEXT(t);
        NEXT(p) = q;
        NEXT(t) = p;
        q = NEXT(p);
        PREV(p) = t;
        PREV(q) = p;
    }
    AT32(probe, 0x18) |= 1;
}

// 10cbeec0  the registers a function returns its value in, as a register set; regs: sym ebx
SBV* __fastcall PogoMdGetReturnRegs(SYM* sym)
{
    SBV* v = SbvCreateInl(7);
    unsigned kind = AT32(sym, 0x37) & 0x1f;
    int size = (int)AT32(sym, 0x3c);

    switch (kind) {
    case 5:
    case 10:
        if ((AT8(sym, 0x8e) & 0x10) != 0) {
            SBVNODE* node = SbvGetOrAddNode(v, 0x54);
            node->bits |= 0x100000;
        }
        break;
    case 7:
        break;
    case 0xd:
        if (size == 8)
            SbvSetBit(0x4c, v);
        else
            SbvSetBit(0x54, v);
        break;
    case 0x11:
    case 0x12: {
        SBVNODE* node = SbvGetOrAddNode(v, 0x54);
        node->bits |= 0x100000;
        break;
    }
    default: {
        SBVNODE* node = SbvGetOrAddNode(v, 1);
        node->bits |= 2;
        if (size == 8) {
            node = SbvGetOrAddNode(v, 3);
            node->bits |= (unsigned __int64)size;
        }
        break;
    }
    }
    return v;
}

// 10cbefe0  at a function exit: for a function with a frame and no EH, emit the epilogue's "mov r2,[esp]; mov [esp+8],r2;
// add esp,8" shuffle before t; returns t; regs: f eax, t esi
TUPLE* __fastcall PogoMdGenExit(FUNC* f, TUPLE* t)
{
    SSR_FUNC* ent = f->entry;
    TUPLE* x;

    if ((AT8(ent, 0xb0) & 0x10) == 0 || (AT8(ent, 0x20) & 0x1c) != 0 || (AT32(ent, 0xb0) & 0x500) != 0
        || AT16(ATP(ent, 0x88), 0xa6) == 0)
        return t;
    TupMakeUnary(1, 0x1004, TupMakePhysReg(2, 0x1004),
                 TupMakeIndir(0x27c, 0x3004, 0, 0, TupMakePhysReg(5, 0x1004), 0, 5, 0xff),
                 TupInsertBefore, t);
    TupMakeUnary(1, 0x1004, TupMakeIndir(0x27c, 0x3004, 0, 8, TupMakePhysReg(5, 0x1004), 0, 5, 0xff),
                 TupMakePhysReg(2, 0x1004), TupInsertBefore, t);
    x = TupMakeBinary(0x2d, 0x1004, TupMakePhysReg(5, 0x1004), TupMakePhysReg(5, 0x1004),
                      TupMakeIntConst(0x1004, 8), TupInsertBefore, t);
    TupAppendDst(x, TupMakePhysReg(0x75, 0x9000));
    return t;
}

// 10cbf120  number the function's branches and labels with their byte offset (seqno) under a first-pass size estimate;
// returns the offset where the last block ended; regs: f on the stack
#undef IS_PLAIN_JMP
#define IS_PLAIN_JMP(op) ((op) != 0x2c6 && ((op) <= 0x315 || (op) >= 0x477 || (op) == 0x381 || (op) == 0x399 || (op) == 0x408 || (op) == 0x409))
unsigned __fastcall PogoMdInitSeparation(FUNC* f)
{
    TUPLE* t;
    BLOCK* b;
    unsigned off = 1;

    for (t = FIRSTBLK(f)->first; t; t = NEXT(t)) {
        unsigned char k = KIND(t);
        if (k == TK_LABEL || k == TK_BRANCH || k == TK_SWITCH)
            t->u.ins.seqno = (u16)off;
        if (ISINS(t)) {
            int sz;
            if (k == TK_BRANCH) {
                sz = (t->u.br.ccsetters == 0 && IS_PLAIN_JMP(OPC(t))) ? 5 : 6;
            } else if (k == TK_SWITCH) {
                if ((AT8(t, 0x3c) & 1) != 0) {
                    TUPLE* c;
                    for (c = t->u.sw.cases; c; c = NEXT(c))
                        off += 8;
                } else
                    off += 10;
                continue;
            } else
                sz = csize(t);
            off += sz;
        }
    }
    for (b = (BLOCK*)LASTBLK(f); b; b = (BLOCK*)b->n.prev) {
        TUPLE* first;
        TUPLE* last;
        if (NEXT(b->first) == b->end)
            continue;
        if (BLK_COUNT(b) != 0)
            return off;
        first = NEXT(b->first);
        if (KIND(first) == TK_LABEL) {
            off = first->u.ins.seqno;
            first->u.ins.seqno = 0;
        }
        last = PREV(b->end);
        if (last) {
            while (!ISINS(last)) {
                if (KIND(last) == TK_BLOCK || (last = PREV(last)) == 0)
                    goto nextblk;
            }
            if (KIND(last) == TK_BRANCH || KIND(last) == TK_SWITCH)
                last->u.ins.seqno = 0;
            if (KIND(last) == TK_BRANCH && last->u.br.ccsetters == 0 && IS_PLAIN_JMP(OPC(last)) && KIND(PREV(last)) == TK_BRANCH)
                PREV(last)->u.ins.seqno = 0;
        }
    nextblk:;
    }
    return off;
}
// 10cbf2c0  estimate how many bytes a dead trace saves once its blocks are separated from the hot path: short-jump
// shrinkage of branches into it (-3 jmp, -4 jcc, -4 switch/case) and the code of jumps into a block that ends in a
// return (duplicated); returns the byte total [I]; regs: tr, a on the stack
int __fastcall PogoMdSeparateDeadTrace(TRACE* tr, unsigned a)
{
    TRACEBLOCK* node;
    int total = 0;
    char buf[76];

    for (node = tr->first; node; node = node->next) {
        BLOCK* blk = node->blk;
        BLOCK* nextblk = node->next ? node->next->blk : 0;
        TUPLE* t;

        for (t = NEXT(blk->first); t != blk->end; t = NEXT(t)) {
            unsigned char k = KIND(t);
            if (k == TK_LABEL) {
                TUPLE* ref;
                for (ref = t->u.label.refs; ref; ref = NEXT(ref)) {
                    TUPLE* br = ref->u.brl.tup;
                    if (KIND(br) == TK_BRANCH) {
                        if (br->u.ins.seqno != 0) {
                            int d = (int)a - (int)br->u.ins.seqno;
                            if (d < 0)
                                d = -d;
                            if (d < 0x80) {
                                if (br->u.br.ccsetters != 0 || !IS_PLAIN_JMP(OPC(br)))
                                    total -= 4;
                                else
                                    total -= 3;
                            }
                        }
                    } else if (KIND(br) == TK_CASE) {
                        TUPLE* sw = br->u.cs.sw;
                        if (sw->u.ins.seqno != 0 && (AT8(sw, 0x3c) & 1) != 0)
                            total -= 4;
                    }
                }
            } else if (ISINS(t)) {
                if (k == TK_SWITCH)
                    return 1;
                if (k == TK_BRANCH && (t->u.h.iflags & 8) == 0 && KIND(SRC(t)) == TK_CODEADDR
                    && AT8(SRC(t)->u.sym.u.ssr, 0x30) == 3 && ATP(SRC(t)->u.sym.u.ssr, 0x33) != 0) {
                    TUPLE* target = (TUPLE*)ATP(SRC(t)->u.sym.u.ssr, 0x33);
                    int sz;
                    if (target->u.ins.seqno == 0) {
                        if (nextblk == 0 || target != NEXT(nextblk->first)) {
                            sz = (t->u.br.ccsetters == 0 && IS_PLAIN_JMP(OPC(t))) ? 5 : 6;
                            total += sz;
                        }
                    } else {
                        int d = (int)a - (int)target->u.ins.seqno;
                        if (d < 0)
                            d = -d;
                        if (d < 0x80)
                            sz = 2;
                        else if (t->u.br.ccsetters == 0 && IS_PLAIN_JMP(OPC(t)))
                            sz = 5;
                        else
                            sz = 6;
                        if (t->u.br.ccsetters == 0 && IS_PLAIN_JMP(OPC(t))) {
                            // a plain jump to a run of code that ends in a return is replaced by a copy of it
                            TUPLE* p = NEXT(target);
                            int run = 0;
                            if (KIND(p) != TK_BLOCK) {
                                do {
                                    if (KIND(p) != TK_PRAGMA) {
                                        if (!ISINS(p))
                                            break;
                                        run += csize(p);
                                        if (KIND(p) == TK_RETURN)
                                            goto copied;
                                    }
                                    p = NEXT(p);
                                } while (KIND(p) != TK_BLOCK);
                            }
                            if (KIND(p) == TK_RETURN) {
                            copied:
                                sz = run;
                            }
                        }
                        total += sz;
                    }
                } else {
                    int sz;
                    if (OPC(t) == 0x1e3)
                        sz = 8;
                    else
                        sz = decode(0, t, buf, 0, 0);
                    total += sz;
                }
            }
        }
    }
    {
        BLOCK* first = tr->first->blk;
        BLOCK* prev = (BLOCK*)first->n.prev;
        if (BLK_COUNT(prev) != 0) {
            TUPLE* t = PREV(first->first);
            while (t && !ISINS(t))
                t = PREV(t);
            if (t == 0 || TupHasFallThrough(t))
                total -= 5;
        }
    }
    return total > 0;
}

// 10cbf620  add the frame register of sym (parameter frame register for a parameter, local frame register otherwise) and
// its sub-registers to bv, and esp's too unless the frame register is esp; regs: bv ecx, sym on the stack
void __fastcall PogoMdAddStackRefReg(SBV* bv, SYM* sym)
{
    SYM* reg = (sym->kind == SK_PARAM) ? Function->paramFrameReg : Function->localFrameReg;
    SYM* s = reg;

    do {
        SbvSetBitInl(s->key, bv);
    } while ((s = s->equivNext) != 0);
    if (reg->key != 5) {
        s = RS_ESP;
        do {
            SbvSetBitInl(s->key, bv);
        } while ((s = s->equivNext) != 0);
    }
}

// 10cbf730  if a trace uses callee-saved registers that a riscified save/restore pair hides, undo the riscification in
// each block of it; regs: f eax, tr ebx, changed on the stack
void __fastcall PogoMdSbUndoRiscify(FUNC* f, TRACE* tr, int* changed)
{
    unsigned saved = 0, used = 0, other = 0;
    int special;

    if (tr != 0) {
        TRACEBLOCK* node;
        for (node = tr->first; node; node = node->next)
            PogoMdSbBlockLive(f, node->blk, &used, &saved, &other, &special);
        if ((used & Callees) != (other & Callees)) {
            long mask = (long)(used & Callees & ~(other & Callees));
            *changed = 1;
            for (node = tr->first; node; node = node->next)
                PogoMdSbUndoRiscifyBlock(node->blk, mask);
        }
    }
}

// 10cbf7c0  the shrink-wrap driver: single-def pass, then (when optimizing for speed) the SESE trace and if-then-else
// pass; logs "HCO Shrink Wrap"; regs: f esi
void __fastcall PogoMdOptSuperBlock(FUNC* f)
{
    TRACE* res;
    POGOSESEREGION tr;
    __int64 after;

    if ((f->flags & 0x10) == 0) {
        PogoSbPrepFG(f, 0);
        PogoFgDynInstrDelta_dynBefore = PogoFgDynamicInstrCount(f);
        PogoMdSingleDefOpt(f);
        if (Speed != 0) {
            tr.next = 0;
            tr.entry = (BLOCK*)FIRSTBLK(f)->n.next;           // [I] the range after the entry block ..
            tr.exit = (BLOCK*)LASTBLK(f)->n.prev;             //     .. up to the one before the exit block
            tr.nblocks = 0;
            tr.flags = 2;
            res = PogoOptSESETrace(f, &tr);
            if ((tr.flags & 0x10) != 0) {
                FgFreeDomInfoGraph(f->fg);
                FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
                FgFindDominatorsGraph(f->fg);
            }
            if (res != 0 && (tr.flags & 0xc) == 0) {
                BLOCK* lastBlk = res->last->blk;
                GREDGE* pred = lastBlk->n.preds;
                if (pred == 0 || pred->next_pred != 0) {
                    BLOCK* firstBlk = res->first->blk;
                    TUPLE* p = NEXT(firstBlk->first);
                    while (OPC(p) != 0x2f7) {
                        if (ISINS(p))
                            goto call;
                        p = NEXT(p);
                    }
                    if (ISINS(p)) {
                    call:
                        PogoMdOptTrace(f, res, 1, 1);
                    }
                }
            }
            PogoMdOptIfThenElse(f);
        }
        FgFreeDomInfoGraph(f->fg);
        after = PogoFgDynamicInstrCount(f);
        PogoWriteLog("OPT:\t%s  Before: %I64d  After: %I64d\n", "HCO Shrink Wrap", PogoFgDynInstrDelta_dynBefore, after);
    }
}

// 10cbf8f0  shrink-wrap one trace: when the trace's first block dominates its last, find which callee-saved registers
// the trace needs saved (BlockLive over the trace), remove the saves (and stack adjusts) of registers it never uses from
// the first block, copy them into every off-trace successor of the trace's blocks, remove the matching restores from the
// last block and, if that block has several predecessors, split it so the restores sit on a block only the trace
// reaches; regs: a eax, f, tr, b on the stack
void __fastcall PogoMdOptTrace(FUNC* f, TRACE* tr, int a, int b)
{
    TRACEBLOCK* node = tr->first;
    BLOCK* firstBlk = node->blk;
    BLOCK* lastBlk = tr->last->blk;
    unsigned used = 0, saved = 0, other = 0;
    unsigned mask;
    int bflag;                      // "needs the callee-saved saves": starts as b==0, set when a used callee-saved reg is found
    int merge;
    unsigned removedRegs = 0;       // regs whose save was moved
    int adjusted = 0;               // an `sub esp` (op 0x32) was moved
    TUPLE* moved = 0;
    TUPLE* t;
    TUPLE* nxt;

    if (!BVMASK_TEST(lastBlk->dom, firstBlk->number))
        return;
    bflag = (b == 0);
    merge = (a == 0);
    for (; node; node = node->next) {
        PogoMdSbBlockLive(f, node->blk, &used, &saved, &other, &bflag);
        if (merge) {
            used |= saved;
            other |= saved;
        }
    }
    mask = other & Callees;
    if ((used & Callees) != mask)
        PogoMdSbUndoRiscify(f, tr, &bflag);
    if (bflag == 0) {
        unsigned r;
        for (r = 1; r < 9; r++)
            if ((RegAttrib[r] & 3) == 1 && (Callees & (1u << r)) != 0 && (mask & (1u << r)) != 0) {
                bflag = 1;
                break;
            }
    }
    node = tr->first;
    t = NEXT(node->blk->first);
    if (KIND(t) != TK_BLOCK) {
        do {
            nxt = NEXT(t);
            if (ISINS(t)) {
                unsigned op = OPC(t);
                int take = 0;
                if ((op == 0xba || (op == 0x244 && KIND(SRC(t)) == TK_REG)) && KIND(SRC(t)) == TK_REG
                    && (RegAttrib[SRC(t)->u.reg.reg->base->key] & 1) != 0
                    && (mask & (1u << SRC(t)->u.reg.reg->key)) == 0) {
                    removedRegs |= 1u << SRC(t)->u.reg.reg->key;
                    take = 1;
                } else if (bflag == 0 && op == 0x32 && KIND(SRC(t)) == TK_REG && SRC(t)->u.reg.reg->key == 5) {
                    adjusted = 1;
                    take = 1;
                }
                if (take) {
                    PogoMdUnlink(t);
                    NEXT(t) = moved;
                    PREV(t) = 0;
                    t->u.ins.line = 0;
                    moved = t;
                }
            }
            t = nxt;
        } while (KIND(nxt) != TK_BLOCK);
        if (moved != 0) {
            BLOCK* bb;
            TUPLE* m;
            TUPLE* last;
            BLOCK* lb;
            TUPLE* moved2 = 0;
            TUPLE* firstPop = 0;
            int sawMarker = 0;

            for (bb = FIRSTBLK(f); bb; bb = (BLOCK*)bb->n.next)
                BLK_FLAGS(bb) &= ~BLK_DONE;
            // copy the moved saves to every off-trace successor of every trace block but the last
            for (node = tr->first; node->next != 0; node = node->next) {
                GREDGE* e = node->blk->n.succs;
                while (e) {
                    BLOCK* dst = (BLOCK*)e->dst;
                    GREDGE* enext = e->next_succ;
                    if ((BLK_FLAGS(dst) & BLK_DONE) == 0 && (BLK_FLAGS(dst) & BLK_TRACEMARK) == 0) {
                        TUPLE* anchor;
                        TUPLE* p;
                        if (dst->n.preds == 0 || dst->n.preds->next_pred != 0)
                            dst = FgInsertSafeAirlockBlock2(f, (ARC*)e, node->blk, dst, 0);
                        BLK_FLAGS(dst) |= BLK_DONE;
                        p = NEXT(dst->first);
                        anchor = dst->first;
                        if (KIND(p) == TK_LABEL)
                            anchor = p;
                        for (m = moved; m; m = NEXT(m)) {
                            TUPLE* c;
                            if (OPC(m) == 0x32) {
                                TUPLE* mk = TupAlloc(TK_PRAGMA);
                                OPC(mk) = 0x2f7;
                                mk->u.ins.line = 0;
                                PogoMdInsertAfter(anchor, mk);
                            }
                            c = TupCopy(m);
                            PogoMdInsertAfter(anchor, c);
                        }
                    }
                    e = enext;
                }
            }
            m = moved;
            do {
                TUPLE* n2 = NEXT(m);
                TupFree(m);
                m = n2;
            } while (m);
            // remove the matching restores from the last block
            lb = tr->last->blk;
            for (t = NEXT(lb->first); KIND(t) != TK_BLOCK; t = nxt) {
                nxt = NEXT(t);
                if (!ISINS(t)) {
                    if (OPC(t) == 0x2f9)
                        sawMarker = 1;
                } else {
                    unsigned op = OPC(t);
                    int take = 0;
                    if (op == 0xb9 || (op == 0x244 && KIND(DST(t)) == TK_REG)) {
                        if ((removedRegs & (1u << DST(t)->u.reg.reg->key)) == 0) {
                            if (firstPop == 0)
                                firstPop = t;
                        } else
                            take = 1;
                    } else if (op == 0x1bd) {
                        if (firstPop == 0)
                            firstPop = t;
                    } else if (op == 0x2d && sawMarker && KIND(SRC(t)) == TK_REG && SRC(t)->u.reg.reg->key == 5 && adjusted)
                        take = 1;
                    if (take) {
                        PogoMdUnlink(t);
                        NEXT(t) = moved2;
                        PREV(t) = 0;
                        t->u.ins.line = 0;
                        moved2 = t;
                    }
                }
            }
            if (lb->n.preds == 0 || lb->n.preds->next_pred != 0) {
                // several predecessors: split the last block so the restores go on a block only the trace reaches
                BLOCK* nb;
                TUPLE* pos = NEXT(lb->first);
                SSR_LABEL* lab;
                TUPLE* lt;
                GREDGE* e;
                unsigned __int64 cnt = 0;
                ARC* ne;

                nb = FgSplitBlock(f, lb, NEXT(pos));
                lab = newlabel();
                lt = TupAlloc(TK_LABEL);
                lt->u.ins.x24.label = lab;
                OPC(lt) = 0x2f2;
                lab->tuple = lt;
                lt->u.ins.line = 0;
                PogoMdInsertAfter(nb->first, lt);
                lt->u.ins.x20.bb = nb;
                lt->u.ins.line = nb->first->u.ins.line;
                m = moved2;
                do {
                    TUPLE* n2 = NEXT(m);
                    NEXT(m) = 0;
                    PogoMdInsertAfter(pos, m);
                    if (OPC(m) == 0x2d) {
                        TUPLE* mk = TupAlloc(TK_PRAGMA);
                        OPC(mk) = 0x2f9;
                        mk->u.ins.line = 0;
                        PogoMdInsertAfter(pos, mk);
                    }
                    m = n2;
                } while (m);
                // edges into lb from trace blocks now enter the new block
                e = lb->n.preds;
                for (;;) {
                    GREDGE* en;
                    while (e) {
                        if ((BLK_FLAGS((BLOCK*)e->src) & BLK_TRACEMARK) != 0)
                            break;
                        e = e->next_pred;
                    }
                    if (e == 0)
                        break;
                    en = e->next_pred;
                    cnt += *(unsigned __int64*)((char*)e + 0x18);
                    {
                        TUPLE* lastT = PREV(((BLOCK*)e->src)->end);
                        unsigned bit = 1u << KIND(lastT);
                        int retarget = 0;
                        if ((bit & 0x140000) != 0) {
                            TUPLE* r = FgIsTransferTarget(lastT, lb);
                            if (r != 0) {
                                TupReplaceBranchTarget(r, lt, 1);
                                retarget = 1;
                            }
                        }
                        if (!retarget)
                            TupMakeBranch((Wvm_flag != 0 ? 0x2b0 : 0) + 0x10, 0, lt, 0, 0, TupInsertBefore, NEXT(lastT));
                    }
                    FgChangeSink((ARC*)e, nb, f);
                    e = en;
                }
                // all successors of lb move to nb and lb falls into nb
                for (e = lb->n.succs; e;) {
                    GREDGE* en = e->next_succ;
                    FgChangeSource((ARC*)e, nb, f);
                    e = en;
                }
                ne = FgAddArc(f, lb, nb);
                BLK_COUNT(nb) = (__int64)cnt;
                BLK_COUNT(lb) -= (__int64)cnt;
                FgFreeDomInfoGraph(f->fg);
                {
                    BLOCK* bb;
                    int n = 0;
                    for (bb = FIRSTBLK(f); bb; bb = (BLOCK*)bb->n.next)
                        bb->number = n++;
                    if (n > 0x7ffffffe) {
                        MultiByteToWideChar(65001, 0, (const char*)f->entry->name, -1, Tmp_wbufname, 0x1020);
                        fatal(0x35, Tmp_wbufname);
                    }
                    FgBlockCount = n;
                }
                FgFindDominatorsGraph(f->fg);
                return;
            }
            m = moved2;
            if (m) {
                do {
                    TUPLE* n2 = NEXT(m);
                    TupFree(m);
                    m = n2;
                } while (m);
            }
        }
    }
}

// 10cc0050  scan a block: which registers it uses (used), saves (saved, by 0xba pushes) and reads/writes in a way a
// shrink-wrapped save can't cover (usedOther); *special set by anything that touches the stack pointer or memory in a
// way that pins the saves in place; regs: f, b, and four pointers on the stack
void __fastcall PogoMdSbBlockLive(FUNC* f, BLOCK* b, unsigned* used, unsigned* saved, unsigned* usedOther, int* special)
{
    TUPLE* t;
    int prevDst = 0;

    for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
        unsigned op;
        TUPLE* s;
        TUPLE* d;
        int prev2;
        if (!ISINS(t))
            continue;
        op = OPC(t);
        if (op == 0xba || (op == 0x244 && KIND(SRC(t)) == TK_REG)) {
            *saved |= 1u << LKEY(SRC(t));
            continue;
        }
        if (op == 0xb9 || op == 0x244 || op == 0x294)
            continue;
        if ((t->u.h.iflags & 4) == 0)
            prevDst = 0;
        for (s = SRC(t); s; s = NEXT(s)) {
            unsigned char k = KIND(s);
            if (k == TK_REG) {
                int r = LKEY(s);
                if (r == 5) {
                    if (ISMOVOP(OPC(t)) && (KIND(DST(t)) != TK_REG || LBASE(DST(t)) != f->paramFrameReg))
                        *special = 1;
                } else if ((RegAttrib[r] & 2) == 0) {
                    unsigned m = 1u << r;
                    *used |= m;
                    if (r != prevDst || (t->u.h.iflags & 4) == 0)
                        *usedOther |= m;
                }
            } else if (k == TK_REGSET) {
                SBVITER it;
                unsigned n;
                for (n = SbvNextEx((SBV*)s->u.set.value, &it); n != (unsigned)-1; n = SbvNextEx(0, &it)) {
                    unsigned m = 1u << (n & 31);
                    *used |= m;
                    *usedOther |= m;
                }
            } else if ((k == TK_DATAADDR && OPC(s) == 0x27a) || OPC(s) == 0x27e)
                *special = 1;
        }
        prev2 = prevDst;
        for (d = DST(t); d; d = NEXT(d)) {
            unsigned char k = KIND(d);
            if (k == TK_REG) {
                int r = LKEY(d);
                if ((RegAttrib[r] & 2) == 0) {
                    unsigned m = 1u << r;
                    *used |= m;
                    if ((t->u.h.iflags & 4) == 0)
                        *usedOther |= m;
                    else {
                        prevDst = r;
                        if (op != 1) {
                            prevDst = prev2;
                            if (r != prev2)
                                *usedOther |= m;
                        }
                    }
                }
            } else if (k == TK_REGSET) {
                SBVITER it;
                unsigned n;
                for (n = SbvNextEx((SBV*)d->u.set.value, &it); n != (unsigned)-1; n = SbvNextEx(0, &it)) {
                    unsigned m = 1u << (n & 31);
                    *used |= m;
                    *usedOther |= m;
                }
            } else if (k == TK_SYM && (d->u.sym.u.sym->kind == SK_TMP || d->u.sym.u.sym->kind == SK_AUTO))
                *special = 1;
            prev2 = prevDst;
        }
        if (KIND(t) == TK_TUPLIST && op == 0x2ce && (AT8(t, 0x34) & 1) != 0)
            *special = 1;
    }
}

// 10cc0450  undo the riscification of every instruction in the block that reads a register in mask; regs: b eax, mask edi
void __fastcall PogoMdSbUndoRiscifyBlock(BLOCK* b, long mask)
{
    TUPLE* stop = PREV(b->first);
    TUPLE* t = b->end;

    if (t == stop)
        return;
    do {
        TUPLE* s;
        unsigned char flags = t->u.h.iflags;
        TUPLE* prev = PREV(t);
        if ((flags & 1) != 0 && (flags & 4) != 0)
            for (s = SRC(t); s; s = NEXT(s))
                if (KIND(s) == TK_REG && ((unsigned)mask & (1u << LKEY(s))) != 0) {
                    int dummy;
                    prev = RiscUndoOne(t, &dummy, 0);
                    break;
                }
        t = prev;
    } while (t != stop);
}

// 10cc04c0  callee-saved registers saved once (one 0xba push) and defined by exactly one copy: let the copy's source
// register be the one saved instead; regs: f on the stack
void __fastcall PogoMdSingleDefOpt(FUNC* f)
{
    GOPTLIST* regs = 0;
    BLOCK* b;
    TUPLE* pushTup[9];
    TUPLE* popTup[9];
    char* mem;
    char* e;
    GOPTLIST* node;
    TUPLE* t;

    freelst(&Pools[5]);
    Pools[5].head = 0;
    Pools[5].f04 = 0;
    Pools[5].f08 = 0;
    Pools[5].f0c = 0;
    Pools[5].f10 = 0;
    rgsbvFreeList[5] = 0;
    rgsbvFreeLast[5] = 0;
    rgbvFreeList[5] = 0;
    RegSym[4].uses = 0; RegSym[4].defs = 0;
    RegSym[6].uses = 0; RegSym[6].defs = 0;
    RegSym[7].uses = 0; RegSym[7].defs = 0;
    RegSym[8].uses = 0; RegSym[8].defs = 0;
    GoptListNextAvail = 0;
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next) {
        for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
            unsigned op;
            if (!ISINS(t))
                continue;
            TBLK(t) = b;
            op = OPC(t);
            if (op == 0xba || (op == 0x244 && KIND(SRC(t)) == TK_REG)) {
                int r = SRC(t)->u.reg.reg->key;
                if (!GoptListNextAvail) {
                    mem = (char*)getmem(5, 0xff8);
                    {
                        unsigned i;
                        for (i = 0; i < 0xfe0; i += 0x10)
                            *(char**)(mem + i) = mem + i + 0x10;
                    }
                    *(char**)(mem + 0xfe0) = 0;
                }
                node = GoptListNextAvail;
                GoptListNextAvail = node->next;
                node->next = regs;
                node->data = (void*)r;
                regs = node;
                pushTup[r] = t;
            } else if (op == 0xb9 || (op == 0x244 && KIND(DST(t)) == TK_REG)) {
                popTup[DST(t)->u.reg.reg->key] = t;
            } else {
                TUPLE* l;
                for (l = DST(t); l; l = NEXT(l)) {
                    SYM* s;
                    if (KIND(l) != TK_REG)
                        continue;
                    s = l->u.reg.reg->base;
                    if ((RegAttrib[s->base->key] & 1) == 0)
                        continue;
                    if (!GoptListNextAvail) {
                        mem = (char*)getmem(5, 0xff8);
                        {
                            unsigned i;
                            for (i = 0; i < 0xfe0; i += 0x10)
                                *(char**)(mem + i) = mem + i + 0x10;
                        }
                        *(char**)(mem + 0xfe0) = 0;
                    }
                    node = GoptListNextAvail;
                    GoptListNextAvail = node->next;
                    node->next = s->defs;
                    node->data = t;
                    s->defs = node;
                }
                for (l = SRC(t); l; l = NEXT(l)) {
                    SYM* s;
                    if (KIND(l) != TK_REG)
                        continue;
                    s = l->u.reg.reg->base;
                    if ((RegAttrib[s->base->key] & 1) == 0)
                        continue;
                    if (!GoptListNextAvail) {
                        mem = (char*)getmem(5, 0xff8);
                        {
                            unsigned i;
                            for (i = 0; i < 0xfe0; i += 0x10)
                                *(char**)(mem + i) = mem + i + 0x10;
                        }
                        *(char**)(mem + 0xfe0) = 0;
                    }
                    node = GoptListNextAvail;
                    GoptListNextAvail = node->next;
                    node->next = s->uses;
                    node->data = t;
                    s->uses = node;
                }
            }
        }
    }
    while (regs) {
        int r;
        SYM* sym;
        int skip = 0;
        node = regs;
        regs = node->next;
        r = (int)node->data;
        node->next = GoptListNextAvail;
        GoptListNextAvail = node;
        if ((RegAttrib[r] & 1) == 0)
            skip = 1;
        else if (r == 6 && (f->flags & 0x40) == 0)
            skip = 1;
        sym = &RegSym[r];
        if (!skip) {
            if (pushTup[r] != 0 && popTup[r] != 0 && sym->uses != 0)
                PogoMdSingleDefRewrite(r, pushTup[r], popTup[r]);
        }
        if (sym->defs) {
            e = (char*)sym->defs;
            while (*(char**)e)
                e = *(char**)e;
            *(void**)e = GoptListNextAvail;
            GoptListNextAvail = sym->defs;
            sym->defs = 0;
        }
        if (sym->uses) {
            e = (char*)sym->uses;
            while (*(char**)e)
                e = *(char**)e;
            *(void**)e = GoptListNextAvail;
            GoptListNextAvail = sym->uses;
            sym->uses = 0;
        }
    }
    freelst(&Pools[5]);
    Pools[5].head = 0;
    Pools[5].f04 = 0;
    Pools[5].f08 = 0;
    Pools[5].f0c = 0;
    Pools[5].f10 = 0;
    rgsbvFreeList[5] = 0;
    rgsbvFreeLast[5] = 0;
    rgbvFreeList[5] = 0;
    GoptListNextAvail = (GOPTLIST*)-1;
}

// 10cc08b0  register reg is saved by `push` and restored by `pop` and has exactly one def `d` (a copy `reg = x` in the
// push's block): save x instead of reg, retarget the uses of reg to x, and (unless riscified callees) drop the copy
// that restores it; the argument uses are only partly recovered; regs: reg eax, push, pop on the stack [I]
void __fastcall PogoMdSingleDefRewrite(unsigned reg, TUPLE* push, TUPLE* pop)
{
    SYM* sym = &RegSym[reg];
    GOPTLIST* defs = sym->defs;
    TUPLE* d;
    TUPLE* popUse = 0;              // the use in the pop's block that restores into the register
    GOPTLIST* u;
    unsigned __int64 ppCount;
    unsigned __int64 useSum = 0;
    GOPTLIST* pends = 0;
    TUPLE* l;
    TUPLE* t;

    if (defs == 0 || defs->next != 0)
        return;
    d = (TUPLE*)defs->data;
    if (!ISMOVOP(OPC(d)) || KIND(DST(d)) != TK_REG || KIND(SRC(d)) != TK_REG || TBLK(d) != TBLK(push))
        return;
    ppCount = (unsigned __int64)(BLK_COUNT(TBLK(pop)) + BLK_COUNT(TBLK(push)));
    for (u = sym->uses; u; u = u->next) {
        TUPLE* use = (TUPLE*)u->data;
        BLOCK* ub = TBLK(use);
        unsigned op = OPC(use);
        useSum += (unsigned __int64)BLK_COUNT(ub);
        if (PogoMdCantSubstituteOpcode(op))
            return;
        if (ub == TBLK(pop)) {
            if (!ISMOVOP(op) || KIND(DST(use)) != TK_REG || KIND(SRC(use)) != TK_REG || popUse != 0)
                return;
            if (!TupAreSameFinalLeaf(SRC(push), SRC(use)))
                return;
            popUse = use;
        } else if (ub == TBLK(push)) {
            if (NEXT(d) != use) {
                TUPLE* prev = PREV(use);
                TUPLE* r = ItfDefInRange(NEXT(d), prev, SRC(d));
                if (r != 0) {
                    if (!ItfMovableInRange(r, prev, use))
                        return;
                    TupMoveBefore(use, r);
                }
            }
        } else {
            if (fRiscCallees == 0)
                return;
            if (!ISMOVOP(op) || KIND(DST(use)) != TK_REG || KIND(SRC(use)) != TK_REG || popUse != 0)
                return;
            if (TupCmpLeafs(SRC(push), SRC(use)) != 0)
                return;
            popUse = use;
        }
    }
    if (fRiscCallees != 0) {
        if ((__int64)ppCount < (__int64)useSum)
            return;
    } else {
        GOPTLIST* list = 0;
        void* x;
        TUPLE* p;
        if (popUse == 0)
            return;
        for (p = NEXT(push); p != d; p = NEXT(p)) {
            if (OPC(p) == 0xba)
                list = GoptListPush(list, p);
            else if (!ItfMovableInRange(p, p, push)) {
                if (KIND(p) != TK_CALL || p->u.call.f30 != 0)
                    break;
            }
        }
        for (p = NEXT(popUse); p != pop; p = NEXT(p)) {
            if (OPC(p) == 0xb9) {
                if (list == 0)
                    break;
                list = GoptListPop(list, &x);
                if (((TUPLE*)x)->u.instr.src->u.reg.reg->key != DST(p)->u.reg.reg->key)
                    break;
            } else if (!ItfMovableInRange(p, p, pop)) {
                if (KIND(p) != TK_CALL || p->u.call.f30 != 0)
                    break;
            }
        }
        if (p != pop || list != 0) {
            GoptListFree(&list);
            return;
        }
    }
    // rewrite: the push now saves d's source; push takes over d's other destinations
    {
        SYM* nreg = SRC(d)->u.reg.reg;
        TUPLE* lastDst;
        TUPLE* leaf;

        TupReplaceSrc(push, SRC(push), SRC(d));
        lastDst = DST(push);
        while (NEXT(lastDst))
            lastDst = NEXT(lastDst);
        NEXT(lastDst) = NEXT(DST(d));
        NEXT(DST(d)) = 0;
        for (leaf = NEXT(lastDst); leaf; leaf = NEXT(leaf))
            if (((1u << KIND(leaf)) & 6) != 0 && leaf->u.sym.u.sym->def != 0) {
                SYM* s = leaf->u.sym.u.sym;
                if (s->base->equivNext == 0)
                    s->def = push;
                else
                    SymSetSyDef(s, push);
            }
        if (fRiscCallees == 0) {
            TUPLE* nd = DST(popUse);
            SYM* s;
            TupReplaceDst(pop, DST(pop), nd);
            if (((1u << KIND(nd)) & 6) != 0 && nd->u.sym.u.sym->def != 0) {
                s = nd->u.sym.u.sym;
                if (s->base->equivNext == 0)
                    s->def = pop;
                else
                    SymSetSyDef(s, pop);
            }
        }
        TupMoveBefore(push, d);
        if (fRiscCallees == 0)
            TupMoveBefore(pop, popUse);
        TupRemove(d);
        for (t = GoptGetUse(sym); t; t = GoptGetUse(sym)) {
            if (t == popUse) {
                if (fRiscCallees == 0)
                    TupRemove(t);
                else
                    TupReplaceSrcMemOpt(t, SRC(t), SRC(pop));
            } else {
                for (l = SRC(t); l; l = NEXT(l)) {
                    if (KIND(l) == TK_REG && LBASE(l) == sym) {
                        // find the sub-register of the new register with the same size and byte offset
                        unsigned off = l->u.reg.sym->offset;
                        SYM* m;
                        off = ((off > 3) - 1) & off;
                        for (m = nreg->base; m; m = m->equivNext)
                            if ((int)((l->u.h.type & 0xfff) * 8) == m->size && (int)(off * 8) == m->offset)
                                break;
                        l->u.reg.reg = m;
                    }
                }
            }
        }
        if (fRiscCallees != 0)
            TupRemove(pop);
    }
}

// 10cc0e10  opcodes the shrink-wrap pass must not move across (stack/flow effects), else the dope table's bit 0
// regs: opc eax
int __fastcall PogoMdSbDontMoveOpcode(unsigned long opc)
{
    if (opc <= 0x1bd) {
        if (opc == 0x1bd)
            return 1;
        switch (opc) {
        case 0x2f: case 0x33: case 0x35: case 0x37: case 0x38: case 0x3a: case 0x3b:
        case 0xb5: case 0xb7: case 0xb8: case 0xb9: case 0xba:
            return 1;
        default:
            return Opcode_dope[opc] & 1;
        }
    }
    if (opc <= 0x2bd) {
        if (opc == 0x2bd)
            return 1;
        switch (opc) {
        case 0x1bf: case 0x1c0: case 0x1c1: case 0x1c2: case 0x1c3: case 0x244: case 0x294: case 0x298:
            return 1;
        default:
            return Opcode_dope[opc] & 1;
        }
    }
    switch (opc) {
    case 0x2c9: case 0x2ce: case 0x2d9:
        return 1;
    case 0x2cd:
        return 0;
    default:
        return Opcode_dope[opc] & 1;
    }
}

// 10cc1020  opcodes a register can't be substituted into, else the dope table's bit 0; regs: opc eax
int __fastcall PogoMdCantSubstituteOpcode(unsigned long opc)
{
    if (opc <= 0x1c3) {
        if (opc >= 0x1bf)
            return 1;
        switch (opc) {
        case 9: case 0xe: case 0x1f: case 0x22: case 0x35: case 0x37: case 0x38: case 0x3a: case 0x3b: case 0x9f:
        case 0xb5: case 0xb7: case 0xb8: case 0xcc: case 0xcd: case 0xce: case 0xcf: case 0xd9: case 0xda: case 0xdf:
            return 1;
        default:
            return Opcode_dope[opc] & 1;
        }
    } else {
        switch (opc) {
        case 0x294: case 0x298: case 0x2bd: case 0x2c9: case 0x2cd: case 0x2ce: case 0x2d9:
            return 1;
        default:
            return Opcode_dope[opc] & 1;
        }
    }
}

// 10cc11b0  can operand `rep` replace `leaf` in instr; regs: instr eax, rep ebx, leaf on the stack
int __fastcall PogoMdCanSubstitute(TUPLE* instr, TUPLE* rep, TUPLE* leaf)
{
    unsigned op = OPC(instr);
    int loc;

    if (PogoMdCantSubstituteOpcode(op))
        return 0;
    loc = TupQueryLeafLocation(instr, leaf);
    if (op < 0xca) {
        switch (op) {
        case 6:
        case 0x20:
            if (loc < 0)
                return 0;
            break;
        case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b:
            if (loc == 2)
                return 0;
            break;
        }
    } else if (op <= 0xcb) {
        if (loc == 2)
            return 0;
    } else {
        switch (op) {
        case 0x10e:
        case 0x164:
            if ((instr->u.h.type & 0xf000) == 0xe000 && (instr->u.h.type & 0xfff) < 0x10 && KIND(rep) != TK_REG)
                return 0;
            break;
        case 0x272:
            if (loc == 1 && ((1u << KIND(rep)) & 0x60) == 0 && KIND(rep) != TK_SYM)
                return 0;
            break;
        }
    }
    if (((instr->u.h.type & 0xf000) != 0xf000 || (instr->u.h.type & 0xfff) >= 0x10 || KIND(rep) == TK_REG)
        && (Opcode_oprnum[op] != 2 || (Opcode_dope[op] & 0x800) != 0 || KIND(rep) != TK_DATAADDR || KIND(leaf) == TK_INDIR)) {
        if (loc == 2) {
            if (KIND(rep) == TK_SYM && KIND(SRC(instr)) != TK_REG)
                return 0;
        } else if (loc == 1 && NEXT(SRC(instr)) != 0 && KIND(NEXT(SRC(instr))) == TK_SYM)
            return 0;
        return 1;
    }
    return 0;
}

// 10cc1330  after leaf was substituted into instr (esi) by rep (edi): clear the instruction-fold flag of a two-operand
// form that no longer holds, and turn a mov into an lea when the replacement is an address; regs: instr esi, rep edi
void __fastcall PogoMdSubstituting(int isLea, TUPLE* leaf, TUPLE* instr, TUPLE* rep)
{
    int pos = 0;
    TUPLE* p;

    for (p = DST(instr); p; p = NEXT(p)) {
        pos--;
        if (p == leaf)
            goto found;
    }
    pos = 0;
    for (p = SRC(instr); p; p = NEXT(p)) {
        pos++;
        if (p == leaf)
            goto found;
    }
    goto tail;
found:
    if (pos == 2 && (instr->u.h.iflags & 4) != 0 && (KIND(rep) == TK_SYM || (KIND(rep) == TK_DATAADDR && OPC(rep) == 0x27a))) {
        TUPLE* def = SRC(instr)->u.reg.sym->def;
        def->u.h.iflags &= ~4;
        instr->u.h.iflags &= ~4;
    }
tail:
    if (isLea != 0 && OPC(rep) == 0x27a && OPC(instr) == 1)
        OPC(instr) = 0x12;
}

// 10cc13c0  create the 0 and -1 constants and fold stack-adjusting `add esp,n` / pushes next to calls into the call:
// for every call without side effect scan the pushes before it (moving the ones that may move) and wrap the run in a
// tuple list (0x2cd); regs: f on the stack
void __fastcall PogoMdSbInit(FUNC* f)
{
    TUPLE* end;
    TUPLE* cur;

    {
        TUPLE* z = TupAlloc(TK_ICONST);
        OPC(z) = 0x275;
        z->u.h.type = 0x1004;
        z->u.icon.value = 0;
        TupZero = z;
    }
    {
        TUPLE* m = TupAlloc(TK_ICONST);
        OPC(m) = 0x275;
        m->u.h.type = 0x1004;
        m->u.icon.value = -1;
        TupMinusOne = m;
    }
    end = LASTBLK(f)->end;
    cur = NEXT(FIRSTBLK(f)->first);
    while (cur != end) {
        TUPLE* call = cur;
        TUPLE* nxt = NEXT(call);
        TUPLE* start;
        int adj;
        int count;
        TUPLE* l;

        cur = nxt;
        if (OPC(call) != 0xe || TupQueryCallSideEffect(call) != 0)
            continue;
        if (call->u.call.callflags != 0 && call->u.call.callflags != 0x1c && call->u.call.callflags != 0x40) {
            adj = call->u.call.f30;
            start = call;
        } else {
            TUPLE* s0;
            if (call->u.call.f30 != 0 || OPC(nxt) != 0x2d || KIND(s0 = SRC(nxt)) != TK_REG || s0->u.reg.reg->key != 5
                || KIND(NEXT(s0)) != TK_ICONST)
                continue;
            adj = (int)NEXT(s0)->u.icon.value;
            start = nxt;
        }
        count = 0;
        for (l = SRC(call); l; l = NEXT(l))
            if (KIND(l) == TK_REG && l->u.reg.reg->kind == SK_REG && l->u.reg.reg != l->u.reg.sym)
                count++;
        if (adj == 0 && count == 0)
            continue;
        {
            TUPLE* p = PREV(call);
            TUPLE* first = call;
            for (;;) {
                if (adj == 0 && count == 0)
                    break;
                if (!ISINS(p))
                    goto skip;
                {
                    TUPLE* q = p;
                    unsigned op = OPC(q);
                    p = PREV(q);
                    switch (op) {
                    case 0xd:
                        if (NEXT(q) != first) {
                            if (!ItfMovableInRange(NEXT(q), PREV(first), q))
                                continue;
                            TupMoveBefore(q, first);
                        }
                        adj -= 4;
                        first = q;
                        break;
                    case 1: case 0x11f: case 0x12: case 0x126: case 0x1fd: {
                        TUPLE* dl = DST(q);
                        if (((1u << KIND(dl)) & 6) != 0 && dl->u.sym.u.sym->def != 0) {
                            if (TupFindSrcSym(call, dl->u.sym.u.sym) != 0) {
                                if (NEXT(q) != first) {
                                    if (!ItfMovableInRange(NEXT(q), PREV(first), q))
                                        continue;
                                    TupMoveBefore(q, first);
                                }
                                count--;
                                first = q;
                            }
                        }
                        break;
                    }
                    default:
                        continue;
                    }
                }
            }
            {
                TUPLE* tl = TupMakeTupListFromStream(0x2cd, 0x8000, start, first);
                TupCanonicalizeTupList(tl);
                cur = NEXT(tl);
            }
        skip:;
        }
    }
}

// 10cc1610  free the constants again and expand the tuple lists PogoMdSbInit made; regs: f on the stack
void __fastcall PogoMdSbUnInit(FUNC* f)
{
    TUPLE* end;
    TUPLE* cur;
    TUPLE* t;

    TupFree(TupZero);
    TupFree(TupMinusOne);
    end = LASTBLK(f)->end;
    for (cur = NEXT(FIRSTBLK(f)->first); cur != end; cur = t) {
        t = NEXT(cur);
        if (OPC(cur) == 0x2cd) {
            TupUncanonicalizeTupList(cur);
            TupInlineTupList(cur);
        }
    }
}
// 10cc1670  the constant leaf (0, -1, immediate/symbol address) an instruction always produces, or 0; regs: t eax
TUPLE* __fastcall PogoMdGetConstantSource(TUPLE* t)
{
    unsigned op = OPC(t);

    if (op - 1 <= 0x33) {
        switch (op) {
        case 1: {
            TUPLE* s = SRC(t);
            unsigned char k = KIND(s);
            if (k == TK_ICONST || k == TK_8 || ((1u << k) & 0x18) != 0)
                return s;
            break;
        }
        case 0x34:
            if (KIND(SRC(t)) == TK_REG && KIND(NEXT(SRC(t))) == TK_REG && SRC(t)->u.reg.reg == NEXT(SRC(t))->u.reg.reg)
                return TupZero;
            break;
        case 0x2e:
            if (KIND(NEXT(SRC(t))) == TK_ICONST && TupCmpIval(NEXT(SRC(t)), 0) == 0)
                return TupZero;
            break;
        case 0x30:
            if (KIND(NEXT(SRC(t))) == TK_ICONST && TupCmpIval(NEXT(SRC(t)), -1) == 0)
                return TupMinusOne;
            break;
        }
    }
    return 0;
}

// 10cc1760  a (register-clearing) idiom or the inline asm's register effects: for an OPASM-like tuplist (0x2ce) every
// register inline asm may modify joins both sets; for `x = x ^ x`, `x - x`, `x | -1` the register's old value is not
// used (a is emptied); returns 0 when the tuple has no effect on the sets; regs: t ecx, a eax, b on the stack [I]
unsigned char __fastcall PogoMdInstrIdiom(TUPLE* t, SBV* a, SBV* b, SBV* unused)
{
    if (KIND(t) == TK_TUPLIST && OPC(t) == 0x2ce) {
        if (FASMEBPMod != 0) {
            PogoSbSetAllCompleteOverlap(b, &RegSym[6]);
            PogoSbSetAllCompleteOverlap(a, &RegSym[6]);
        }
        if (FASMEBXMod != 0) {
            PogoSbSetAllCompleteOverlap(b, &RegSym[4]);
            PogoSbSetAllCompleteOverlap(a, &RegSym[4]);
        }
        if ((AT8(t, 0x34) & 2) != 0)
            PogoSbSetAllCompleteOverlap(a, Function->paramFrameReg);
        if ((AT8(t, 0x34) & 1) != 0) {
            PogoSbSetAllCompleteOverlap(a, Function->localFrameReg);
            PogoSbSetAllCompleteOverlap(a, RS_ESP);
        }
        return 0;
    }
    if ((t->u.h.type & 0xf000) == 0x5000)
        return 0;
    {
        TUPLE* dst = DST(t);
        TUPLE* src = SRC(t);
        if (dst != 0 && src != 0 && KIND(dst) == TK_REG && KIND(src) == TK_REG && dst->u.reg.reg == src->u.reg.reg) {
            int idiom = 0;
            TUPLE* s2;
            switch (OPC(t)) {
            case 0x2e:                                  // x - x style with a 0 operand
                s2 = NEXT(src);
                if (KIND(s2) != TK_ICONST)
                    return 1;
                idiom = (unsigned)s2->u.icon.value == 0;
                break;
            case 0x30:                                  // with an all-ones operand
                s2 = NEXT(src);
                if (KIND(s2) != TK_ICONST)
                    return 1;
                idiom = TupCmpIval(s2, -1) == 0;
                break;
            case 0x34:                                  // x ^ x
                s2 = NEXT(src);
                if (KIND(s2) != TK_REG)
                    return 1;
                idiom = src->u.reg.reg == s2->u.reg.reg;
                break;
            default:
                return 1;
            }
            if (idiom)
                SbvFreeList(a);
        }
    }
    return 1;
}

// 10cc1880  the registers a block saves (0xba pushes), as a mask; regs: b on the stack
long __fastcall PogoMdGetRegSaveSet(BLOCK* b)
{
    unsigned m = 0;
    TUPLE* t;

    for (t = NEXT(b->first); t != b->end; t = NEXT(t))
        if (ISINS(t) && (OPC(t) == 0xba || (OPC(t) == 0x244 && KIND(SRC(t)) == TK_REG)))
            m |= 1u << LKEY(SRC(t));
    return (long)m;
}

// 10cc18e0  the registers a block restores (0xb9 pops), as a mask; regs: b on the stack
int __fastcall PogoMdGetRegRestoreSet(BLOCK* b)
{
    unsigned m = 0;
    TUPLE* t;

    for (t = NEXT(b->first); t != b->end; t = NEXT(t))
        if (ISINS(t) && (OPC(t) == 0xb9 || (OPC(t) == 0x244 && KIND(DST(t)) == TK_REG)))
            m |= 1u << LKEY(DST(t));
    return (int)m;
}

// 10cc1940  shrink-wrap pass over if-then-else shapes: a block with exactly two forward successors that saves registers
// and a path of single-predecessor blocks that restores them is a trace for PogoMdOptTrace; regs: f on the stack
void __fastcall PogoMdOptIfThenElse(FUNC* f)
{
    BLOCK* b;
    SYMPOOL* pool;
    int noAddrTaken = 1;
    TRACE* tr;

    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
        BLK_FLAGS(b) &= ~BLK_TRACEMARK;
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        SYM* s;
        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE && s->kind == SK_AUTO && (s->fl5 & 2) != 0) {
                noAddrTaken = 0;
                break;
            }
    }
    tr = (TRACE*)getmem(7, 0x20);
    tr->first = (TRACEBLOCK*)getmem(7, 8);
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next) {
        GREDGE* e = b->n.succs;
        GREDGE* e2;
        long saveSet;

        if (e == 0 || e->next_succ == 0 || e->next_succ->next_succ != 0)
            continue;
        for (e2 = e; e2; e2 = e2->next_succ)
            if (((BLOCK*)e2->dst)->number <= b->number)
                goto nextb;
        saveSet = PogoMdGetRegSaveSet(b);
        if (saveSet != 0)
            for (; e; e = e->next_succ) {
                BLOCK* succ = (BLOCK*)e->dst;
                BLOCK* join = succ;
                int ok = 0;

                if (PogoMdGetRegRestoreSet(succ) == saveSet)
                    ok = 1;
                else if (succ->n.preds != 0 && succ->n.preds->next_pred == 0 && PogoMdGetRegSaveSet(succ) == 0
                         && succ->n.succs != 0 && succ->n.succs->next_succ == 0) {
                    join = (BLOCK*)succ->n.succs->dst;
                    if (PogoMdGetRegRestoreSet(join) == saveSet)
                        ok = 1;
                }
                if (ok && join != 0) {
                    TRACEBLOCK* n1 = tr->first;
                    TRACEBLOCK* n2;
                    TRACEBLOCK* nd;

                    n1->blk = b;
                    BLK_FLAGS(b) |= BLK_TRACEMARK;
                    n2 = (TRACEBLOCK*)getmem(7, 8);
                    n1->next = n2;
                    n2->blk = succ;
                    BLK_FLAGS(succ) |= BLK_TRACEMARK;
                    nd = n2;
                    while (succ != join) {
                        TRACEBLOCK* n3;
                        succ = (BLOCK*)succ->n.succs->dst;
                        n3 = (TRACEBLOCK*)getmem(7, 8);
                        nd->next = n3;
                        n3->blk = succ;
                        BLK_FLAGS(succ) |= BLK_TRACEMARK;
                        nd = n3;
                    }
                    tr->last = nd;
                    PogoMdOptTrace(f, tr, 0, noAddrTaken);
                    for (n1 = tr->first; n1; n1 = n1->next)
                        BLK_FLAGS(n1->blk) &= ~BLK_TRACEMARK;
                }
            }
    nextb:;
    }
}

// 10cc1b70  if the block saves registers it never uses, and doesn't touch the stack otherwise, delete those saves and
// their matching restores; regs: f, b on the stack
void __fastcall PogoMdCleanCalleeSaved(FUNC* f, BLOCK* b)
{
    unsigned used = 0;
    unsigned saved = 0;
    unsigned other = 0;
    __int64 special = 0;
    int r;
    TUPLE* t;

    PogoMdSbBlockLive(f, b, &used, &saved, &other, (int*)&special);
    if (saved == 0) {
        for (r = 1; r <= 8; r++) {
            RegSym[r].uses = 0;
            RegSym[r].defs = 0;
        }
        for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
            if (!ISINS(t))
                continue;
            if (OPC(t) == 0xba || (OPC(t) == 0x244 && KIND(SRC(t)) == TK_REG)) {
                if ((used & (1u << SRC(t)->u.reg.reg->key)) == 0)
                    SRC(t)->u.reg.reg->defs = (GOPTLIST*)t;
            } else if ((OPC(t) == 0xb9 || (OPC(t) == 0x244 && KIND(DST(t)) == TK_REG))
                       && (used & (1u << DST(t)->u.reg.reg->key)) == 0)
                DST(t)->u.reg.reg->uses = (GOPTLIST*)t;
        }
        for (r = 1; r <= 8; r++) {
            if (RegSym[r].defs != 0 && RegSym[r].uses != 0) {
                TUPLE* p = (TUPLE*)RegSym[r].uses;
                NEXT(PREV(p)) = NEXT(p);
                PREV(NEXT(p)) = PREV(p);
                TupFree(p);
                p = (TUPLE*)RegSym[r].defs;
                NEXT(PREV(p)) = NEXT(p);
                PREV(NEXT(p)) = PREV(p);
                TupFree(p);
            }
        }
    }
}

// 10cc1cf0  tie every probe (0x2f1) in the function to the flags register: it is both read and written; regs: f eax
void __fastcall PogoMdAddProbeInterf(FUNC* f)
{
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t; t = NEXT(t))
        if (KIND(t) == TK_EHINSTR && OPC(t) == 0x2f1) {
            TupAppendDst(t, PogoMdRegLeaf(&RegSym[0x75], 0x9000));
            TupAppendSrc(t, PogoMdRegLeaf(&RegSym[0x75], 0x9000));
        }
}

// 10cc1d70  undo riscification in [start, end): for each such instruction that reads leaf's register; returns the tuple
// after the range; regs: start eax, end and leaf on the stack
TUPLE* __fastcall PogoMdSbUndoRiscifyRange(TUPLE* start, TUPLE* end, TUPLE* leaf)
{
    TUPLE* stop = PREV(end);
    TUPLE* t = start;
    TUPLE* cur;
    TUPLE* s;

    if (t != stop) {
        do {
            unsigned char flags;
            cur = t;
            flags = cur->u.h.iflags;
            t = PREV(cur);
            if ((flags & 1) != 0 && (flags & 4) != 0)
                for (s = SRC(cur); s; s = NEXT(s))
                    if (KIND(s) == TK_REG && (LFL(s) & 0x20) == 0 && LBASE(s) == LBASE(leaf)) {
                        int dummy;
                        t = RiscUndoOne(cur, &dummy, 0);
                        break;
                    }
        } while (t != stop);
    }
    if (NEXT(stop) == end)
        return end;
    return NEXT(stop);
}


// 10cc1df0  fold the lea `lea` (instr's address register is `reg`) into the memory operand of `instr`: build the combined
// address (scale, displacement, base, index) and replace the operand, unless `flag` (test only); returns whether it can
// be folded; regs: reg ecx, instr, other, lea and flag on the stack
int __fastcall PogoMdFoldLEA(TUPLE* reg, TUPLE* instr, TUPLE* other, TUPLE* lea, int flag)
{
    TUPLE* list;
    TUPLE* m = TupFindMemRef(instr, reg, &list);
    TUPLE* x;
    TUPLE* base;
    TUPLE* index;
    int same;
    int scale;
    int sc2;
    int disp;
    int opc2;
    TUPLE* nl;
    SYM* sym;

    if (m->u.mem.sym != 0)
        goto fail;
    if (lea->u.mem.sym != 0 && !(OPC(m) == 0x27c && m->u.mem.disp == 0))
        goto fail;
    if (OPC(lea) == 0x27f || OPC(lea) == 0x27e)
        x = lea->u.mem.index;
    else
        x = lea->u.mem.base;
    index = m->u.mem.index;
    base = m->u.mem.base;
    same = TupAreSameFinalLeaf(index, other);
    sym = lea->u.mem.sym;
    if (sym == 0 && (LFL(lea) & 0xf) != 0 && lea->u.mem.index != (TUPLE*)sym && !same) {
        TUPLE* tmp;
        if ((LFL(m) & 0xf) != 0)
            goto fail;
        tmp = base;
        base = index;
        index = tmp;
        same = 1;
    }
    scale = LFL(lea) & 0xf;
    sc2 = scale;
    if ((LFL(m) & 0xf) != 0) {
        if (scale != 0) {
            sc2 = scale + (LFL(m) & 0xf);
            if (sc2 > 3)
                goto fail;
        } else
            sc2 = LFL(m) & 0xf;
    }
    if (flag != 0)
        return 1;
    disp = lea->u.mem.disp;
    if (same)
        disp *= 1 << (LFL(m) & 0xf);
    disp += m->u.mem.disp;
    if (sym != 0) {
        base = 0;
        index = x;
    } else if (same != 0)
        index = x;
    else
        base = x;
    if (KIND(x) == TK_DATAADDR)
        opc2 = 0x27e;
    else if (index == 0)
        opc2 = 0x27c;
    else if (base != 0)
        opc2 = 0x27d;
    else if (sym == 0)
        opc2 = 0x27f;
    else if (sym->kind == SK_TMP || sym->kind == SK_AUTO || sym->kind == SK_PARAM || sym->kind == SK_TA)
        opc2 = 0x27e;
    else
        opc2 = 0x27f;
    if (OPC(instr) == 0x12)
        nl = TupMakeEa(opc2, m->u.h.type, sym, disp, base, index);
    else {
        nl = TupMakeIndir(opc2, m->u.h.type, sym, disp, base, index, m->u.mem.pas, 0xff);
        {
            unsigned char lf = LFL(nl);
            LFL(nl) = lf ^ ((lf ^ LFL(m)) & 0x40);
        }
    }
    {
        unsigned char lf = LFL(nl);
        LFL(nl) = lf ^ ((lf ^ (unsigned char)sc2) & 0xf);
    }
    {
        TUPLE* (__fastcall *repl)(TUPLE*, TUPLE*, TUPLE*) =
            list == SRC(instr) ? TupReplaceSrcMemOpt : TupReplaceDstMemOpt;
        repl(instr, m, nl);
    }
    return 1;
fail:
    return 0;
}

// 10cc1fe0  where to insert a probe after a branch's flags are consumed: skip the following flag-reading instructions
// (and through empty blocks) up to the next probe; returns the tuple to insert after; regs: t on the stack
TUPLE* __fastcall PogoMdFallThroughProbeLoc(TUPLE* t)
{
    TUPLE* s = NEXT(t);

    if (KIND(s) != TK_BLOCK)
        return t;
    do {
        s = NEXT(s->u.blk.i.x20.bb->first);
    } while (KIND(s) == TK_BLOCK);
    if (KIND(s) != TK_LABEL) {
        if (!ISINS(s)) {
            s = NEXT(s);
            if (s == 0)
                return t;
            while (s != 0 && !ISINS(s))
                s = NEXT(s);
        }
        while (s != 0) {
            if (KIND(s) == TK_EHINSTR && OPC(s) == 0x2f1)
                break;
            if (TupFindSrcRegInterf(s, &FlagsSym) == 0)
                break;
            t = s;
            s = NEXT(s);
            while (s != 0 && !ISINS(s))
                s = NEXT(s);
        }
    }
    return t;
}

// 10cc2070  value-profile opcodes (0x2ad..0x2af); regs: opc eax
__declspec(noinline) int __fastcall PogoMdValueProfileOpcode(unsigned long opc)
{
    switch (opc) {
    case 0x2ad: case 0x2ae: case 0x2af:
        return 1;
    default:
        return 0;
    }
}
