// c2.dll ehgen.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\ehgen.obj, source P2\x86\ehgen.c): code generation for
// C++ EH (EH registration record in the prologue/epilogue, state updates, the funclet frame, __except_handler3 style
// SEH post-processing, EH-align code). First draft (see ehgen.md): functions in original address order, each with its VA.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003 4048 4100 4127)
#define ICE_FILE C2_SRCDIR L"x86\\ehgen.c"

// raw field access (until the SSR/SYM/FUNC fields used here are named in il.h)   [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TTY(t)      ((t)->u.h.type)

// register leaves: RegSym[n] (il.h): 1 = 0x10d09fd0, 2 = 0x10d0a030, 3 = 0x10d0a090, 4 = 0x10d0a0f0, 5 = 0x10d0a150 (the
// stack pointer), 6 = 0x10d0a1b0 (the frame register); 0x75 = 0x10d0cb50 (eflags)   [il.h/regalloc.h]
#define RSY(n)      (&RegSym[n])
#define EFLAGS_RS   0x75
// the function's frame fields   [il.h FUNC]
#define FN_LOCALSIZE(f)     AT32(f, 0x4c)       // size of the local area (bytes), 0 = none
#define FN_REGCOUNT(f)      AT32(f, 0x54)       // number of saved registers (EhgRegUsed loop counts it)
#define FN_COOKIE(f)        AT32(f, 0x5c)       // /GS cookie record
#define FN_FRAMEREG(f)      ((SYM*)ATP(f, 0x60))// = FUNC.paramFrameReg
#define FN_LOCALREG(f)      ((SYM*)ATP(f, 0x64))// = FUNC.localFrameReg
#define FN_ALIGNREG(f)      ((SYM*)ATP(f, 0x68))// register EhgAddEHAlignCodeFunclet aligns off
#define FN_PROLOGSIZE(f)    AT32(f, 0x4c)       // (gen_ehentry: Function[0x13])
#define MOD_FLAGS(m)        AT32(m, 0x44c)      // MODULE.flags44c; 0x20000 = managed/old handler switch

// EHINFO-like records are only touched through these (ehexcept.c's EHINFO): +0x10 flags, bit 8 = state is a catch funclet
#define EHI_FLAGS(e)    AT32(e, 0x10)

/* ---- small constructors c2 inlined all over this module ----------------------------------------------------------- */
static __forceinline TUPLE* RegLeaf(int n) { return TupMakeReg(OPREG, 0x1004, RSY(n), RSY(n)); }
static __forceinline TUPLE* FlagsLeaf(void) { return TupMakeReg(OPREG, 0x9000, RSY(EFLAGS_RS), RSY(EFLAGS_RS)); }
// [base + disp] with the module's usual 0x27c form
static __forceinline TUPLE* BasedMem(TUPLE* base, TY ty, int disp)
{
    return TupMakeIndir(0x27c, ty, 0, disp, base, 0, 5, 0xff);
}
// a fresh 32-bit temp: SymAlloc(3) + OPREG leaf, inlined by c2 (log2 of the size 4 gives the alignment byte)
static __forceinline TUPLE* NewTmp32(void)
{
    SYM* s = SymAlloc(3);
    s->ty = 0x1004;
    AT32(s, 0x20) = 4;
    s->base = s;
    AT8(s, 0x2c) = 3;       // inlined log2(4)+1
    return TupMakeReg(OPREG, 0x1004, s, s);
}
// the "fs:[0]" operand: OPSEGOFF, segment override 5
static __forceinline TUPLE* FsZero(void)
{
    TUPLE* m = TupMakeIndir(0x282, 0x1004, 0, 0, 0, 0, 1, 3);
    m->u.leaf.lflags2 = (m->u.leaf.lflags2 & 0xfd) | 5;
    return m;
}
// a fresh TupAlloc(TK_INSTR) made into an instruction with next/prev null (TupInsertAfter / TupInsertBefore link it)
static __forceinline TUPLE* NewInstr(unsigned char kind, unsigned opcode, TY ty)
{
    TUPLE* t = TupAlloc(kind);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    *(void**)((char*)t + 0x10) = 0;
    return t;
}
// TupMakeSym with TupAlloc left as a call and the three field stores open-coded (as c2 emitted it)
static __forceinline TUPLE* MakeSymLeaf(unsigned opcode, TY ty, SYM* loc)
{
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.sym.u.sym = loc;
    return t;
}
// the OPEXTERNAL code-address leaf libentry(...) returns, marked "may not be shared" (lflags bit 4) [il.h]
static __forceinline TUPLE* MarkNotShared(TUPLE* c)
{
    if (c->u.h.kind < 13 && (TKBIT(c) & 0x1ffe) != 0) {
        if (c->u.leaf.lflags & 0x10)
            c = TupCopy(c);
        c->u.leaf.lflags |= 0x10;
    }
    return c;
}
// PrologCall classes (the long conditions in gen_ehentry / gen_ehPrologCall / EhGenerateCookieCheck)
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth(1))
#define PC_RANGE()      ((PrologCall > 4 && PrologCall < 0xf) || PrologCall == 1)
#define PC_NOT_5_10_1() (PrologCall != 5 && PrologCall != 10 && PrologCall != 1)

/* ---- functions ---------------------------------------------------------------------------------------------------- */

// 0x10c265b0 regs: f on the stack
NOINL
void __fastcall EhgStartupEhCodegen(FUNC* f)
{
    SSR* s;
    GEH_opt = ((Function->flags >> 0x14) & 1) * 4;
    GEH_rec = MDCanonLocal(GEH_opt + 0xc, 0, "__$EHRec");
    s = (SSR*)ATP(f->entry, 0xc);
    if (AT8(s, 0x4c) == 7)
        s = (SSR*)ATP(s, 0x57);
    build_ehtext_segm((SYM*)s);
}
INL

// 0x10c26600
NOINL
void __fastcall EhgInitEHDataSegment(void)
{
    char* seg;
    int key;
    if (EHDataSeg == 0) {
        key = Key;
        if (key == 0) fatal(0x37);
        Key = key + 1;
        seg = (char*)newseg(".xdata$x", "EHDATA", key, 0x11);
        EHDataSeg = seg;
        AT32(seg, 0x43) = 1;
        AT8(seg, 0x4c) = 0;
        ATP(seg, 0xc) = NogroupRec;
        AT8(seg, 0x4b) = 0;
    }
}
INL

// 0x10c26660 regs: s esi
NOINL
SYM* __fastcall build_ehtext_segm(SYM* s)
{
    char* seg;
    int key;
    EhgInitEHDataSegment();
    if (ATP(s, 0x57) == 0) {
        ATP(s, 0x57) = getmem(4, 0xc);
    } else {
        seg = (char*)ATP(ATP(s, 0x57), 8);
        if (seg != 0)
            return (SYM*)seg;
    }
    key = Key;
    if (key == 0) fatal(0x37);
    Key = key + 1;
    seg = (char*)newseg(EhTextClass, add_sect_completer((SSR*)s, "$x"), key, 0x12);
    AT32(seg, 0x43) = 1;
    AT8(seg, 0x4c) = 0;
    ATP(seg, 0xc) = NogroupRec;
    AT8(seg, 0x4b) = 0;
    ATP(ATP(s, 0x57), 8) = seg;
    return (SYM*)seg;
}
INL

// 0x10c266e0 regs: f eax, parent edi
NOINL
void __fastcall EhgSetFuncletStackLevels(FUNC* f, FUNC* parent)
{
    TUPLE* t;
    TUPLE* o;
    if ((parent->flags2 & 0x80000) == 0 && (parent->localFrameReg == RSY(5) || AT32(parent, 0x4c) != 0)) {
        for (t = (TUPLE*)ATP(f->fg->g.first, 0x1c); t != 0; t = NEXT(t)) {
            if (t->u.h.iflags & 1) {
                o = SRC(t);
                if (o != 0) {
                    for (;;) {
                        if (OPC(o) == 0x27a || OPC(o) == 0x27e)
                            EhgSetOprStackLevels(o, parent);
                        o = NEXT(o);
                        if (o == 0) break;
                    }
                }
                o = DST(t);
                if (o != 0) {
                    for (;;) {
                        if (OPC(o) == 0x27a || OPC(o) == 0x27e)
                            EhgSetOprStackLevels(o, parent);
                        o = NEXT(o);
                        if (o == 0) break;
                    }
                }
            }
        }
    }
}
INL

// 0x10c26770 (14.00 order: the operand, then the function; c2sigs shows 15.00's FUNC*, TUPLE*).  The original
// keeps the operand in EDX and reads the FUNC* from the stack.
NOINL
void __fastcall EhgSetOprStackLevels(TUPLE* o, FUNC* volatile f)
{
    char* sym;
    int lvl;
    if (OPC(o) == 0x27a)
        sym = (char*)o->u.sym.u.sym;
    else
        sym = (char*)o->u.mem.sym;
    sym = (char*)ATP(sym, 8);
    switch (AT8(sym, 4)) {
    case 3:
        lvl = AT32(sym, 0x28);
        break;
    case 4: case 5: case 7: case 8:
        lvl = AT32(ATP(sym, 0), 0x18);
        break;
    case 6:
        lvl = AT32(sym, 0x24);
        break;
    default:
        lvl = (int)f;    // (the level only matters for the cases above)
        break;
    }
    if (f->localFrameReg == RSY(5) && 0 < lvl)
        o->u.leaf.stack_bias = 4;
}
INL

// 0x10c267e0 (all arguments on the stack): `where` = insert after it; hasEh = the function has EH; size = the frame
// size handed to the prolog helper
NOINL
TUPLE* __fastcall gen_ehentry(TUPLE* where, int hasEh, int size)
{
    TUPLE* t;
    EhPrologEmitted = 1;
    if (hasEh == 0) {
        SYM* loc;
        if ((Function->flags & 0x100000) == 0) {
            return where;
        }
        loc = SymMakeEquiv(GEH_rec, 0x1004, 0, GEH_opt - 4);
        t = TupMakeUnary(OP_MOV, 0x1004, TupMakeSym(OPLOCAL, 0x1004, loc), RegLeaf(5), TupInsertAfter, where);
        if ((Function->flags & 8) == 0)
            DST(t)->u.leaf.lflags2 |= 8;
        return t;
    }
    if (PrologCall == 1) {
        if (FN_LOCALSIZE(Function) != 0)
            where = MdmInsertStackAlloc(where, FN_LOCALSIZE(Function));
        // push -1
        t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), TupMakeIntConst(0x1004, -1), RegLeaf(5), TupInsertAfter, where);
        // push offset handler
        t = TupMakeBinary(0xd, 0x1004, RegLeaf(5),
                          TupMakeCodeAddr(OPEXTERNAL, (SSR*)get_handler_thunk_label()), RegLeaf(5), TupInsertAfter, t);
        // push dword ptr fs:[0]
        t = TupMakeUnary(1, 0x1004, RegLeaf(1), FsZero(), TupInsertAfter, t);
        t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), RegLeaf(1), RegLeaf(5), TupInsertAfter, t);
        if (!UseOldHandlers) {
            int u;
            if (Module == 0) {
                u = ~(MainMod.flags44c >> 0x11) & 1;
            } else {
                u = Wvm_flag;
                if ((MOD_FLAGS(Module) & 0x20000) == 0) goto emit_sub;
            }
            if (u == 0 && ((AT32(Function->entry, 0x20) & 0x1000) != 0 || (Function->flags & 0x140000) != 0))
                goto after_sub;
        }
emit_sub:
        t = TupMakeUnary(1, 0x1004, FsZero(), RegLeaf(5), TupInsertAfter, t);
    } else {
        if (PrologCall == 5 || PrologCall == 10)
            t = gen_ehPrologCall(where, 0, size);
        else
            t = where;
    }
after_sub:
    if (GEH_opt != 0 &&
        ((((PrologCall < 5 || PrologCall > 0xe) && PrologCall != 1) ||
          (PrologCall == 5 || PrologCall == 10 || PrologCall == 1)))) {
        // sub esp, 4 (the EH record's extra slot)
        t = TupMakeBinary(0x32, 0x1004, RegLeaf(5), RegLeaf(5), TupMakeIntConst(0x1004, 4), TupInsertAfter, t);
        TupAppendDst(t, FlagsLeaf());
    }
    return t;
}
INL

// 0x10c26c10 (all arguments on the stack)
static __forceinline TUPLE* EhpCodeAddr(SSR* sym)
{
    TUPLE* c = TupAlloc(TK_CODEADDR);
    AT32(c, 4) = OPEXTERNAL;
    AT16(c, 0xa) = TyPtrType;
    ATP(c, 0x18) = sym;
    return c;
}
static __forceinline TUPLE* EhpIntConst(int v)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    __int64 w = v;
    AT32(c, 4) = OPICONST;
    AT16(c, 0xa) = 0x1004;
    AT32(c, 0x18) = (unsigned)w;
    AT32(c, 0x1c) = (unsigned)(w >> 32);
    return c;
}
TUPLE* __fastcall gen_ehPrologCall(TUPLE* where, int frame, int size)
{
    TUPLE* t;
    TUPLE* call;
    SSR* helper;
    int r;
    if (FN_LOCALSIZE(Function) == 0) {
        t = where;
    } else {
        // push ebp ; mov ebp, esp
        t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), RegLeaf(6), RegLeaf(5), TupInsertAfter, where);
        t = MdmInsertStackAlloc(t, FN_LOCALSIZE(Function) - 4);
    }
    if (((PrologCall >= 5 && PrologCall <= 0xe) || PrologCall == 1) && PC_NOT_5_10_1() &&
        (MOD_FLAGS(Module) & 0x20000) != 0 &&
        FN_COOKIE(Function) != 0 && FN_LOCALSIZE(Function) != 0 &&
        PrologCall != 4 && PrologCall != 8 && PrologCall != 9 && PrologCall != 0xd && PrologCall != 0xe)
        t = MdmEmitGSCookieInit(Function,
                                TupMakeUnary(0x12, 0x1004, TupMakePhysReg(6, 0x1004),
                                             TupMakeIndir(OPBASED, TyPtrType, 0, -4, TupMakePhysReg(5, 0x1004), 0, 5, 0xff),
                                             TupInsertAfter, t));
    if ((unsigned)(PrologCall - 10) < 5)
        t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), EhpIntConst(size), RegLeaf(5), TupInsertAfter, t);
    if (((PrologCall >= 5 && PrologCall <= 0xe) || PrologCall == 1) && PC_NOT_5_10_1())
        t = TupMakeBinary(0xd, 0x1004, TupMakePhysReg(5, 0x1004), TupMakeIntConst(0x1004, frame), TupMakePhysReg(5, 0x1004),
                          TupInsertAfter, t);
    {
        // mov eax, offset handler
        t = TupMakeUnary(1, 0x1004, RegLeaf(1), EhpCodeAddr((SSR*)get_handler_thunk_label()),
                         TupInsertAfter, t);
        // call __EH_prolog helper
        helper = MdmGetPrologHelper(Function);
        call = TupMakeCall(0xe, 0x1004, RegLeaf(1), EhpCodeAddr(helper), 4, TupInsertAfter, t);
        TupAppendSrc(call, RegLeaf(1));
        TupAppendSrc(call, RegLeaf(5));
        TupAppendDst(call, RegLeaf(5));
        TupAppendDst(call, FlagsLeaf());
        Function->flags2 |= 0x80000;
        TupPrologHelper = call;
        if (((PrologCall >= 5 && PrologCall <= 0xe) || PrologCall == 1) && PC_NOT_5_10_1()) {
            for (r = 1; r <= 8; r++) {
                if ((RegAttrib[r] & 3) == 1 && r != 6 && (r != 4 || FN_LOCALREG(Function) != RSY(4))) {
                    AT32(Function, 0x54)++;
                    RegUsed[r] = 1;
                }
            }
        }
        return call;
    }
}

// 0x10c27040 regs: where on the stack. gen_sehEpilogCall (also 0x10c27040, 202 bytes) is the same code (COMDAT-folded
// by the linker): the one body serves both names.
NOINL
TUPLE* __fastcall gen_ehEpilogCall(TUPLE* where)
{
    SSR* helper = MdmGetEpilogHelper(0);
    TUPLE* call;
    TUPLE* c;
    TUPLE* l;
    TUPLE* addr = TupAlloc(TK_CODEADDR);
    AT32(addr, 4) = OPEXTERNAL;
    AT16(addr, 0xa) = TyPtrType;
    ATP(addr, 0x18) = helper;
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x1004;
    ATP(c, 0x18) = RSY(2);
    ATP(c, 0x1c) = RSY(2);
    call = TupMakeCall(0xe, 0x1004, c, addr, 0x10, TupInsertAfter, where);
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x1004;
    ATP(c, 0x18) = RSY(5);
    ATP(c, 0x1c) = RSY(5);
    TupAppendSrc(call, c);
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x1004;
    ATP(c, 0x18) = RSY(5);
    ATP(c, 0x1c) = RSY(5);
    TupAppendDst(call, c);
    l = TupAlloc(TK_REG);
    AT32(l, 4) = OPREG;
    AT16(l, 0xa) = 0x9000;
    ATP(l, 0x18) = RSY(EFLAGS_RS);
    ATP(l, 0x1c) = RSY(EFLAGS_RS);
    TupAppendDst(call, l);
    TupEpilogHelper = call;
    return call;
}
INL

// 0x10c27110 regs: where on the stack
NOINL
// (an inline_depth(0) bracket, not noinline: LTCG still gives the callees their conventions)
TUPLE* __fastcall gen_ehexit(TUPLE* where)
{
    SYM* loc = SymMakeEquiv(GEH_rec, 0x1004, 0, GEH_opt);
    TUPLE* l = TupMakeSym(OPLOCAL, 0x1004, loc);
    TUPLE* tmp = NewTmp32();
    TUPLE* t;
    tmp->u.reg.reg = RSY(2);
    // mov tmp, [saved registration]
    t = TupMakeUnary(1, 0x1004, tmp, l, TupInsertAfter, where);
    // mov fs:[0], tmp
    t = TupMakeUnary(1, 0x1004, FsZero(), TupCopy(tmp), TupInsertAfter, t);
    return t;
}
INL

// 0x10c27210 regs: t on the stack
static __forceinline TUPLE* MakeRegLeaf5(void)
{
    TUPLE* t = TupAlloc(TK_REG);
    OPC(t) = 0x279;
    TTY(t) = 0x1004;
    AT32(t, 0x18) = (unsigned)RSY(5);
    AT32(t, 0x1c) = (unsigned)RSY(5);
    return t;
}
NOINL
TUPLE* __fastcall gen_ehtrycatch(TUPLE* t)
{
    if (OPC(t) != 0x2e0) {
        Nerrors++;
        fatal(1, ICE_FILE, 0x1de);
    }
    if (AT32(*(void**)t->u.eh.aux, 8) != 0) {
        TUPLE* r = MakeRegLeaf5();
        SYM* loc = SymMakeEquiv(GEH_rec, 0x1004, 0, GEH_opt - 4);
        TupMakeUnary(1, 0x1004, MakeSymLeaf(OPLOCAL, 0x1004, loc), r, TupInsertAfter, t);
    }
    return t;
}
INL

// 0x10c272c0 regs: f eax, where/mode on the stack (mode 0 = the main cookie, 1 = the funclet's)
TUPLE* __fastcall EhGenerateCookieCheck(FUNC* f, TUPLE* where, int mode)
{
    int localOff, localDisp;
    int frameFlag;
    TUPLE* t;
    TUPLE* c;
    TUPLE* cc;
    TUPLE* m;
    SSR* chk;
    TUPLE* call;
    if (mode != 0) {
        localOff = AT32(ATP(f, 0x5c), 0x18);
        localDisp = -(AT32(f->entry, 0x60) + localOff);
    } else {
        localDisp = 4;
        localOff = (AT32(f, 0x54) * -4 - AT32(f->entry, 0x60)) + EbpAdj;
    }
    frameFlag = ((AT32(ATP(f, 0x64), 0x1c) == 5 &&
                 (((PrologCall < 5 || PrologCall > 0xe) && PrologCall != 1) ||
                  (PrologCall == 5 || PrologCall == 10 || PrologCall == 1)))) ? 1 : 0;
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x1004;
    ATP(c, 0x18) = RSY(5);
    ATP(c, 0x1c) = RSY(5);
    m = TupMakeIndir(0x27c, TyPtrType, 0, 8, c, 0, 5, 0xff);      // the [esp+8] EH registration
    t = where;
    if (mode == 0) {
        TUPLE* l;
        c = TupAlloc(TK_REG);
        AT32(c, 4) = OPREG;
        AT16(c, 0xa) = 0x1004;
        ATP(c, 0x18) = RSY(3);
        ATP(c, 0x1c) = RSY(3);
        t = TupMakeUnary(1, 0x1004, c, m, TupInsertAfter, where);
        if (frameFlag) {
            localDisp += 0xc;
            localOff = localDisp;
        }
        c = TupAlloc(TK_REG);
        AT32(c, 4) = OPREG;
        AT16(c, 0xa) = 0x1004;
        ATP(c, 0x18) = RSY(3);
        ATP(c, 0x1c) = RSY(3);
        l = TupMakeIndir(0x27c, TyPtrType, 0, frameFlag ? localDisp + localOff : 0xc, c, 0, 5, 0xff);
        c = TupAlloc(TK_REG);
        AT32(c, 4) = OPREG;
        AT16(c, 0xa) = 0x1004;
        ATP(c, 0x18) = RSY(1);
        ATP(c, 0x1c) = RSY(1);
        t = TupMakeUnary(0x12, 0x1004, c, l, TupInsertAfter, t);
    } else if (frameFlag) {
        int off = AT32(f, 0x54) * 4 - 4;
        c = TupAlloc(TK_ICONST);
        AT32(c, 0x18) = (unsigned)off;
        AT32(c, 4) = OPICONST;
        AT16(c, 0xa) = 0x1004;
        AT32(c, 0x1c) = (unsigned)(off < 0 ? -1 : 0);
        m = TupAlloc(TK_REG);
        AT32(m, 4) = OPREG;
        AT16(m, 0xa) = 0x1004;
        ATP(m, 0x18) = RSY(1);
        ATP(m, 0x1c) = RSY(1);
        cc = TupAlloc(TK_REG);
        AT32(cc, 4) = OPREG;
        AT16(cc, 0xa) = 0x1004;
        ATP(cc, 0x18) = RSY(1);
        ATP(cc, 0x1c) = RSY(1);
        t = TupMakeBinary(0x2d, 0x1004, cc, m, c, TupInsertAfter, where);
    }
    // mov ecx, [reg3 + localOff + 0xc]  (volatile)
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x1004;
    ATP(c, 0x18) = RSY(3);
    ATP(c, 0x1c) = RSY(3);
    m = TupMakeIndir(0x27c, TyPtrType, 0, localOff + 0xc, c, 0, 5, 0xff);
    cc = TupAlloc(TK_REG);
    AT32(cc, 4) = OPREG;
    AT16(cc, 0xa) = 0x1004;
    ATP(cc, 0x18) = RSY(2);
    ATP(cc, 0x1c) = RSY(2);
    t = TupMakeUnary(1, 0x1004, cc, m, TupInsertAfter, t);
    SRC(t)->u.leaf.lflags |= 0x40;
    TupVolatilize(t, 1);
    // xor ecx, eax
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x1004;
    ATP(c, 0x18) = RSY(1);
    ATP(c, 0x1c) = RSY(1);
    cc = TupAlloc(TK_REG);
    AT32(cc, 4) = OPREG;
    AT16(cc, 0xa) = 0x1004;
    ATP(cc, 0x18) = RSY(2);
    ATP(cc, 0x1c) = RSY(2);
    m = TupAlloc(TK_REG);
    AT32(m, 4) = OPREG;
    AT16(m, 0xa) = 0x1004;
    ATP(m, 0x18) = RSY(2);
    ATP(m, 0x1c) = RSY(2);
    t = TupMakeBinary(0x34, 0x1004, c, cc, m, TupInsertAfter, t);
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x9000;
    ATP(c, 0x18) = RSY(EFLAGS_RS);
    ATP(c, 0x1c) = RSY(EFLAGS_RS);
    TupAppendDst(t, c);
    // call __security_check_cookie
    chk = libentry(EhCookieCheckName, 0, 0);
    call = TupAlloc(TK_CALL);
    call->u.h.iflags |= 1;
    call->u.h.opcode = 0xe;
    call->u.h.type = 0x8000;
    call->u.call.callflags = 4;
    c = TupAlloc(TK_CODEADDR);
    AT32(c, 4) = OPEXTERNAL;
    AT16(c, 0xa) = TyPtrType;
    ATP(c, 0x18) = chk;
    c = MarkNotShared(c);
    SRC(call) = c;
    TupAppendSrcInstrMemRefRegs(call);
    TupInsertAfter(t, call);
    call->u.ins.line = (u16)LineOffset;
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x9000;
    ATP(c, 0x18) = RSY(EFLAGS_RS);
    ATP(c, 0x1c) = RSY(EFLAGS_RS);
    TupAppendDst(call, c);
    c = TupAlloc(TK_REG);
    AT32(c, 4) = OPREG;
    AT16(c, 0xa) = 0x1004;
    ATP(c, 0x18) = RSY(2);
    ATP(c, 0x1c) = RSY(2);
    TupAppendSrc(call, c);
    return call;
}

// 0x10c276f0 regs: where eax(?), out[0..2] on the stack: the three setjmp helper-argument leaves
static __forceinline void CxVolatilize(TUPLE* t)
{
    AT8(ATP(t, 0x28), 0x14) |= 0x40;
}
static __forceinline TUPLE* CxNewTmp32(void)
{
    SYM* s = SymAlloc(3);
    int n;
    unsigned char al = 0;
    s->ty = 0x1004;
    AT32(s, 0x20) = 4;
    s->base = s;
    for (n = 3; n != 0; n >>= 1)
        al++;
    AT8(s, 0x2c) = al + 1;
    return TupMakeReg(OPREG, 0x1004, s, s);
}
TUPLE* __fastcall cxxeh_setjmp(TUPLE* where, TUPLE** a, TUPLE** b, TUPLE** c)
{
    TUPLE* t;
    TUPLE* tmp;
    TUPLE* l;
    SYM* loc;
    // 1) lea tmp, <user addr of the jmp_buf argument> (inserted after `where`)
    l = TupMakeUserAddr((SSR*)GEH_funcinfo);
    tmp = CxNewTmp32();
    t = TupMakeUnary(0x28a, 0x1004, tmp, l, TupInsertAfter, where);
    tmp->u.reg.sym->def = t;
    *c = TupCopy(DST(t));
    LoLowerTuple(t);
    // 2) mov tmp2, <EH registration local at GEH_opt + 8> (inserted after 1)
    loc = SymMakeEquiv(GEH_rec, 0x1004, 0, GEH_opt + 8);
    {
        TUPLE* l2 = MakeSymLeaf(OPLOCAL, 0x1004, loc);
        tmp = CxNewTmp32();
        t = TupMakeUnary(0x28a, 0x1004, tmp, l2, TupInsertAfter, t);
        tmp->u.reg.sym->def = t;
        SRC(t)->u.leaf.lflags |= 0x40;
        CxVolatilize(t);
        *b = TupCopy(DST(t));
        LoLowerTuple(t);
    }
    // 3) libentry("...") and a third address leaf
    libentry("___CxxLongjmpUnwind@4", 0, 0);
    l = TupMakeUserAddr((SSR*)GEH_funcinfo);
    tmp = CxNewTmp32();
    t = TupMakeUnary(0x28a, 0x1004, tmp, l, TupInsertAfter, t);
    tmp->u.reg.sym->def = t;
    *a = TupCopy(DST(t));
    LoLowerTuple(t);
    return t;
}

// 0x10c27900 regs: f eax
static __forceinline TUPLE* EfrMakeLabel(SSR_LABEL* s)
{
    TUPLE* t = TupSizeFreeList[0x38];
    if (t) {
        TupSizeFreeList[0x38] = NEXT(t);
    } else if ((t = TupSizeFreeList[0x3c]) != 0) {
        TupSizeFreeList[0x3c] = NEXT(t);
    } else {
        t = (TUPLE*)getmem(0, 0x38);
        goto made;
    }
    memset(t, 0, 0x38);
made:
    ATP(t, 0x24) = s;
    AT8(t, 8) = TK_LABEL;
    AT32(t, 4) = 0x2f2;
    ATP(s, 0x33) = t;
    AT16(t, 0x14) = 0;
    return t;
}
static __forceinline void EfrInsertBefore(TUPLE* a, TUPLE* b)
{
    TUPLE* p = (TUPLE*)ATP(a, 0x10);
    ATP(b, 0x10) = p;
    ATP(a, 0x10) = b;
    NEXT(b) = a;
    ATP(p, 0) = b;
}
static __forceinline TUPLE* EfrMakeReg(SYM* s)
{
    TUPLE* t = TupSizeFreeList[0x20];
    if (t) {
        TupSizeFreeList[0x20] = NEXT(t);
    } else if ((t = TupSizeFreeList[0x24]) != 0) {
        TupSizeFreeList[0x24] = NEXT(t);
    } else {
        t = (TUPLE*)getmem(0, 0x20);
        goto made;
    }
    memset(t, 0, 0x20);
made:
    AT8(t, 8) = TK_REG;
    AT32(t, 4) = OPREG;
    AT16(t, 0xa) = 0x1004;
    ATP(t, 0x18) = s;
    ATP(t, 0x1c) = s;
    return t;
}
static __forceinline TUPLE* EfrMarkNotShared(TUPLE* c)
{
    if ((TKBIT(c) & 0x1ffe) != 0) {
        if (c->u.leaf.lflags & 0x10)
            c = TupCopy(c);
        c->u.leaf.lflags |= 0x10;
    }
    return c;
}
static __forceinline TUPLE* EfrAlloc(int i1, int i2, int sz)
{
    TUPLE* t = TupSizeFreeList[i1];
    if (t) {
        TupSizeFreeList[i1] = NEXT(t);
    } else if ((t = TupSizeFreeList[i2]) != 0) {
        TupSizeFreeList[i2] = NEXT(t);
    } else {
        return (TUPLE*)getmem(0, sz);
    }
    memset(t, 0, sz);
    return t;
}
void __fastcall EhgRegisterFuncinfo(FUNC* f)
{
    TUPLE* exit;
    TUPLE* lab;
    TUPLE* a;
    TUPLE* ins;
    TUPLE* lea;
    TUPLE* jmp;
    TUPLE* addr;
    // find the TK_EXIT tuple of the function's stream
    for (exit = (TUPLE*)AT32(ATP(f->fg->g.first, 4), 0x20); exit && exit->u.h.kind != TK_EXIT; exit = exit->u.exit.prev)
        ;
    // the handler thunk label goes in front of the exit
    lab = EfrMakeLabel((SSR_LABEL*)get_handler_thunk_label());
    EfrInsertBefore(exit, lab);
    LineNumber = 0;
    LineOffset = 0;
    if (!UseOldHandlers) {
        int u;
        if (Module == 0) {
            u = ~(MainMod.flags44c >> 0x11) & 1;
        } else {
            u = Wvm_flag;
            if ((MOD_FLAGS(Module) & 0x20000) == 0) goto no_cookie;
        }
        if (u == 0 && ((AT32(f->entry, 0x20) & 0x1000) != 0 || (f->flags & 0x140000) != 0)) {
            EhGenerateCookieCheck(f, lab, 0);
            if (FN_LOCALREG(f) != 0)
                EhGenerateCookieCheck(f, lab, 1);
        }
    }
no_cookie:
    // the funclet-info atom (module static 0x10cfedc4) and the jmp_buf SSR static (0x10d14de4) cannot be
    // declared with their original names here; use their literal addresses to reproduce the leaf construction
    {
        volatile TUPLE* reg = EfrMakeReg(RSY(1));
        volatile TUPLE* u1 = TupMakeUserAddr((SSR*)GEH_funcinfo);
        volatile TUPLE* un = TupMakeUnary(1, 0x1004, (TUPLE*)reg, (TUPLE*)u1, TupInsertBefore, lab);
        volatile SSR* atom = libentry("___CxxFrameHandler3", 0, 0);
        volatile TUPLE* u2 = TupMakeUserAddr(atom);
        volatile TUPLE* br = EfrAlloc(0x3c, 0x40, 0x3c);
        TUPLE* fin;
        AT8((TUPLE*)br, 9) |= 1;
        AT8((TUPLE*)br, 0xa) &= 0xf0;
        AT8((TUPLE*)br, 8) = 0x12;
        AT32((TUPLE*)br, 4) = 0x10;
        fin = (TUPLE*)br;
        if (AT8((TUPLE*)u2, 8) == TK_LABEL) {
            volatile TUPLE* nt = EfrAlloc(0x18, 0x1c, 0x18);
            TUPLE* p;
            AT8((TUPLE*)nt, 8) = 0x1d;
            ATP((TUPLE*)nt, 0xc) = (TUPLE*)br;
            p = ATP((TUPLE*)u2, 0x28);
            if (p == 0)
                ATP((TUPLE*)u2, 0x28) = (TUPLE*)nt;
            else
                ATP(ATP(p, 0x14), 0) = (TUPLE*)nt;
            ATP((TUPLE*)nt, 0x14) = p;
            ATP(p, 0x14) = (TUPLE*)nt;
            AT32(ATP(ATP((TUPLE*)u2, 0x24), 0), 0x3b) += 1;
            fin = EfrAlloc(0x20, 0x24, 0x20);
            AT8(fin, 8) = 4;
            AT32(fin, 4) = 0x284;
            ATP(fin, 0x18) = ATP((TUPLE*)u2, 0x24);
        }
        fin = EfrMarkNotShared(fin);
        ATP((TUPLE*)br, 0x28) = fin;
        TupAppendSrcInstrMemRefRegs((TUPLE*)br);
        EfrInsertBefore(exit, (TUPLE*)br);
        AT16((TUPLE*)br, 0x14) = (unsigned short)LineOffset;
        (void)un;
    }
    GEH_rec = 0;
    GEH_funcinfo = 0;
    EhPrologEmitted = 0;
}

// 0x10c27c70 regs: f on the stack, pp in esi
void __fastcall EhgIpToStateMap(FUNC* f, initil*** pp)
{
    int** cur = (int**)*pp;
    int* node;
    if (InitFreeList != 0) {
        node = (int*)InitFreeList;
        InitFreeList = InitFreeList->next;
        memset(node, 0, 0x1e);
    } else {
        node = (int*)getmem(4, 0x1e);
    }
    node[0] = 1;
    *cur = node;
    *(unsigned*)((char*)node + 0x1a) = 2;
    *(unsigned short*)((char*)*cur + 0xc) = 4;
    *(unsigned*)((char*)*cur + 8) = 2;
    *(unsigned*)((char*)*cur + 0xe) = 0;
    *(unsigned*)((char*)*cur + 0x12) = 0;
    *pp = (initil**)(cur + 1);
}

// 0x10c27cf0 regs: ty in si
NOINL
TUPLE* __fastcall EhgStateUpdateDst(unsigned short ty)
{
    SYM* loc = SymMakeEquiv(GEH_rec, ty, 0, GEH_opt + 8);
    return MakeSymLeaf(OPLOCAL, ty, loc);
}
INL

// 0x10c27d30 regs: state ecx, a2/info/where on the stack
TUPLE* __fastcall EhgUpdateEhState(int state, int a2, void* ehinfo, TUPLE* where)
{
    TUPLE* t;
    TUPLE* leaf;
    void* rec;
    int ty = 0x1004;
    if (state != -2 && (state != 0 || EH_ReturnUDT_ == 0)) {
        if ((a2 | 0xff) == (state | 0xff)) {
            if (get_ehinfo(state) != 0) {
                if ((EHI_FLAGS(get_ehinfo(state)) & 0x100) == 0) {
                    ty = 0x2001;
                    leaf = TupMakeSym(OPLOCAL, ty, SymMakeEquiv(GEH_rec, ty, 0, GEH_opt + 8));
                    if (Synchronous_EH == 0)
                        leaf->u.leaf.lflags2 |= 8;
                    t = TupMakeExcept(0x2e3, ty);
                    if (Wvm_flag == 0)
                        TupAppendDst(t, leaf);
                    TupAppendSrc(t, TupMakeIntConst(ty, (unsigned char)a2));
                    goto link;
                }
            }
        }
    }
    leaf = MakeSymLeaf(OPLOCAL, ty, SymMakeEquiv(GEH_rec, ty, 0, GEH_opt + 8));
    if (Synchronous_EH == 0)
        leaf->u.leaf.lflags2 |= 8;
    t = TupAlloc(TK_EHINSTR);
    t->u.h.iflags |= 1;
    OPC(t) = 0x2e3;
    TTY(t) = ty;
    t->u.ins.line = (u16)LineOffset;
    if (Wvm_flag == 0)
        TupAppendDst(t, leaf);
    {
        TUPLE* ic = TupAlloc(TK_ICONST);
        __int64 v = a2;
        AT32(ic, 0x18) = (unsigned)v;
        AT32(ic, 4) = OPICONST;
        AT16(ic, 0xa) = ty;
        AT32(ic, 0x1c) = (unsigned)(v >> 32);
        TupAppendSrc(t, ic);
    }
link:
    {
        TUPLE* nx = NEXT(where);
        NEXT(t) = nx;
        NEXT(where) = t;
        t->u.ins.prev = where;
        NEXT(t)->u.ins.prev = t;
    }
    rec = getmem(0, 0x18);
    t->u.eh.aux = rec;
    AT32(rec, 4) = (unsigned)ehinfo;
    if (Wvm_flag != 0)
        AT32(t->u.eh.aux, 8) = a2;
    return t;
}

// 0x10c27f00 regs: reg eax, where on the stack
static __forceinline TUPLE* EiaPragma(void)
{
    TUPLE* p = TupAlloc(TK_PRAGMA);
    OPC(p) = OPPROLOGEND;
    return p;
}
static __forceinline void EiaInsertAfter(TUPLE* a, TUPLE* b)
{
    TUPLE* nx = NEXT(a);
    NEXT(b) = nx;
    NEXT(a) = b;
    b->u.ins.prev = a;
    NEXT(b)->u.ins.prev = b;
}
TUPLE* __fastcall EhgInsertEHAlignInstr(unsigned long reg, TUPLE* where)
{
    int off;
    TUPLE* m;
    TUPLE* t;
    TUPLE* p;
    if (AT32(Function->entry, 0x20) & 0x1000)
        off = 0x18;
    else
        off = GEH_opt + 0xc;
    off += 4;
    LineOffset = 0;
    // mov reg, [frame - off]
    {
        TUPLE* r = TupMakeReg(OPREG, 0x1004, RSY(reg), RSY(reg));
        m = TupMakeIndir(0x27c, 0x1004, 0, -off, RegLeaf(6), 0, 5, 0xff);
        t = TupMakeUnary(1, 0x1004, r, m, TupInsertAfter, where);
    }
    p = EiaPragma();
    p->u.ins.line = 0;
    EiaInsertAfter(t, p);
    return t;
}

// 0x10c27fe0 regs: f eax
int __fastcall EhgCheckFuncletForParamRef(FUNC* f)
{
    TUPLE* t;
    for (t = (TUPLE*)ATP(f->fg->g.first, 0x1c); t; t = NEXT(t)) {
        if ((t->u.h.iflags & 1) && MdmCheckTupleForParamRef(t))
            return 1;
    }
    return 0;
}

// 0x10c28010 regs: f eax
NOINL
void __fastcall EhgAddEHAlignCodeFunclet(FUNC* f)
{
    TUPLE* t;
    TUPLE* o;
    TUPLE* l;
    int found = 0;
    int phase;
    for (t = (TUPLE*)ATP(f->fg->g.first, 0x1c); t; t = NEXT(t)) {
        if ((t->u.h.iflags & 1) == 0)
            continue;
        o = SRC(t);
        phase = 0;
        for (;; o = NEXT(o)) {
            SYM* s;
            if (o == 0) {
                if (phase++) break;
                o = DST(t);
                if (o == 0) break;
            }
            switch (o->u.h.kind) {
            case 2: case 3:
                s = o->u.sym.u.sym;
                break;
            case 4:
            default:
                continue;
            case 5: case 6:
                s = o->u.mem.sym;
                if (s == 0) continue;
                break;
            }
            if (AT8(ATP(s, 8), 4) == 5)
                found = 1;
        }
        if (found != 0)
            break;
    }
    if (found == 0)
        return;
    // insert the align instruction in front of the first label of the funclet
    for (l = NEXT((TUPLE*)ATP(f->fg->g.first, 0x1c)); l != 0; l = NEXT(l)) {
        if (l->u.h.kind == TK_LABEL)
            break;
    }
    EhgInsertEHAlignInstr(AT32(FN_ALIGNREG(Function), 0x1c), l);
}
INL

// 0x10c280e0 regs: f eax
NOINL
void __fastcall EhgAddEHAlignCode(FUNC* f)
{
    TUPLE* t;
    TUPLE* where;
    TUPLE* n = 0;
    for (t = (TUPLE*)ATP(f->fg->g.first, 0x1c); t; t = NEXT(t)) {
        switch (OPC(t)) {
        case 0x2d1: case 0x2d3: case 0x2d5: case 0x2e0: {
            for (n = NEXT(t); n != 0; n = NEXT(n)) {
                if (n->u.h.iflags & 1) break;
                if (n->u.h.kind == TK_LABEL) break;
            }
            where = t;
            if (n != 0 && n->u.h.kind == TK_LABEL)
                where = n->u.ins.prev;
            break;
        }
        case 0x2c1: {       // OPCATCHRET: the label it returns to needs a fall-through label in front
            TUPLE* src = SRC(t);
            TUPLE* lbl = (TUPLE*)ATP(ATP(src, 0x18), 0x33);     // [I] label tuple of the return target
            TUPLE* nt = lbl;
            if (FgLabelHasFallThrough(lbl)) {
                where = lbl;
                break;
            }
            {
                SSR_LABEL* nl = newlabel();
                TUPLE* prev;
                nt = TupAlloc(TK_LABEL);
                AT32(nt, 4) = 0x2f2;
                ATP(nt, 0x24) = nl;
                ATP(nl, 0x33) = nt;
                AT16(nt, 0x14) = 0;
                ATP(nt, 0x10) = ATP(lbl, 0x10);
                ATP(lbl, 0x10) = nt;
                prev = ATP(nt, 0x10);
                ATP(nt, 0) = lbl;
                ATP(prev, 0) = nt;
                nt = ATP(lbl, 0x10);
                TupReplaceBranchTarget(t, nt, 0);
            }
            where = nt;
            break;
        }
        default:
            continue;
        }
        EhgInsertEHAlignInstr(AT32(FN_FRAMEREG(Function), 0x1c), where);
    }
}
INL

// 0x10c281e0
NOINL
TUPLE* __fastcall EhGetSehField(void)
{
    SYM* loc = SymMakeEquiv(GEH_rec, 0x1004, 0, GEH_opt - 4);
    return MakeSymLeaf(OPLOCAL, 0x1004, loc);
}
INL

// 0x10c28220 regs: f on the stack
NOINL
void __fastcall EhgMdPostProcessSEH(FUNC* f)
{
    void* volatile cur = 0;
    TUPLE* t;
    TUPLE* next;
    TUPLE* start;
    TUPLE* end;
    if (Wvm_flag != 0 || FWvmManagedNative != 0)
        return;
    start = (TUPLE*)ATP(f->fg->g.first, 0x1c);
    end = (TUPLE*)ATP(ATP(f->fg->g.first, 4), 0x20);
    next = start;
    for (;;) {
        TUPLE* nt;
        t = next;
        if (t == end) break;
        next = NEXT(t);
        if (t->u.h.iflags & 1) {
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        nt = t;
        cur = 0;
        switch (OPC(t)) {
        case 0x2cf: {                                   // try body start
            void* ti = t->u.eh.aux;
            except_push(ti);
            cur = ti;
            if (AT32(ti, 0x40) & 1) {
                SSR* ssr = newnametab(Symtab, 3, 4, 1, 0, 4, 0, 0);
                SYM* v;
                AT32(ti, 0x44) = (unsigned)ssr;
                v = SymMakeUserVar(ssr);
                if (v->base->equivNext == 0)
                    v->fl5 |= 2;
                else
                    SymSetAddrTaken(v);
            }
            break;
        }
        case 0x2d5: {
            void* ti = t->u.eh.aux;
            AT32(ti, 0x40) |= 4;
            cur = ti;
            if ((AT8(ti, 0x48) & 3) != 0) {
                TUPLE* v = TupMakeUserVar((SSR*)ATP(ti, 0x44));
                TupChangeLeafType(v, TTY(t));
                nt = TupMakeUnary(0x28d, TTY(t), v, DST(t), TupInsertBefore, t);
            }
            break;
        }
        case 0x2d7:
            cur = current_try();
            AT32(cur, 0x40) &= 0xfffffffb;
            break;
        case 0x2d1: case 0x2d3: {
            void* ti = t->u.eh.aux;
            AT32(ti, 0x40) |= 8;
            cur = ti;
            break;
        }
        case 0x2d2: case 0x2d4: {
            void* ti = current_try();
            void* nx;
            AT32(ti, 0x40) &= 0xfffffff7;
            cur = ti;
            nx = ATP(Exception_Stack, 4);
            ATP(Exception_Stack, 4) = Exception_free;
            Exception_free = Exception_Stack;
            Exception_Stack = nx;
            break;
        }
        case 0x2cc:                                     // OPINTRINSIC: GetExceptionCode / GetExceptionInformation
            cur = current_try();
            if (t->u.intrin.intrin == 0xd9 && (AT32(cur, 0x40) & 0xc) == 0) {
                SEHINFO* ti = current_try();
                TUPLE* var;
                TUPLE* mv;
                cur = ti;
                while (ti != 0 && (AT32(ti, 0x40) & 0xc) == 0) {
                    int lv = AT32(ti, 0x14);
                    if (AT32(ti, 0x14) <= AT32(ti, 0x18))
                        lv = AT32(ti, 0x18);
                    ti = find_ti(ti, lv);
                }
                var = TupMakeUserVar((SSR*)ti);
                if (TTY(var) != TTY(t))
                    TupChangeLeafType(var, TTY(t));
                mv = TupMakeUnary(0x28d, TTY(t), var, DST(t), TupInsertBefore, t);
                nt = mv;
                if (((1 << (DST(mv)->u.h.kind & 0x1f)) & 6) != 0) {
                    SYM* s = DST(mv)->u.sym.u.sym;
                    if (s->def != 0) {
                        if (s->base->equivNext == 0)     // [I] SYM+8 -> +0xc multi-def test
                            s->def = mv;
                        else
                            SymSetSyDef(s, mv);
                    }
                }
                TupUnlink(t);
                TupFree(t);
            }
            break;
        }
        if (cur != 0 && (AT32(cur, 0x40) & 4) != 0) {
            TUPLE* o;
            for (o = DST(nt); o != 0; o = NEXT(o)) {
                if (o->u.h.kind == 2)
                    o->u.sym.u.sym->fl6 |= 4;
            }
        }
        }
    }
}
INL

// 0x10c284c0 regs: f on the stack
// c2 inlined TupUnlink at both removal sites: prev->next = next; next->prev = prev.
static __forceinline void EheUnlink(TUPLE* t)
{
    TUPLE* p = (TUPLE*)ATP(t, 0x10);
    p->u.h.next = NEXT(t);
    ATP(NEXT(t), 0x10) = p;
}
void __fastcall EhRemoveExceptNodes(FUNC* f)
{
    TUPLE* next = (TUPLE*)ATP(f->fg->g.first, 0x1c);
    TUPLE* end = (TUPLE*)ATP(f->fg->g.last, 0x20);
    TUPLE* t;
    while ((t = next) != end) {
        next = NEXT(t);
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        switch (OPC(t)) {
        case 0x2c1:                                     // OPCATCHRET -> mov reg1, 0 ; jmp to the return label
            {
            TUPLE* c = TupMakeIntConst(0x1004, 0);
            TUPLE* j;
            SSR* lbl;
            j = TupAlloc(TK_RETURN);                    // opcode 8 (ret form)
            j->u.h.iflags |= 1;
            OPC(j) = 8;
            TTY(j) = 0x1004;
            if ((TKBIT(c) & 0x1ffe) != 0) {
                if (c->u.leaf.lflags & 0x10) c = TupCopy(c);
                c->u.leaf.lflags |= 0x10;
            }
            SRC(j) = c;
            TupAppendSrcInstrMemRefRegs(j);
            TupInsertAfter(t, j);
            j->u.ins.line = (u16)LineOffset;
            TupAppendSrc(j, RegLeaf(1));
            TupAppendDst(j, FlagsLeaf());
            AT32(ATP(SRC(t), 0x18), 0x43) |= 1;
            lbl = (SSR*)ATP(SRC(t), 0x18);
            TupMakeUnary(1, 0x1004, RegLeaf(1), TupMakeCodeAddr(OPEXTERNAL, lbl), TupInsertAfter, t);
            EheUnlink(t);
            TupFree(t);
            j->u.ret.f30 |= 1;
            }
            break;
        case 0x2d9:                                     // OPSIDEEFFECT marker
            EheUnlink(t);
            TupFree(t);
            break;
        }
    }
}
