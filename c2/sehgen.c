// c2.dll sehgen.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\sehgen.obj, source P2\x86\sehgen.c): code generation
// for structured exception handling (the __except_handler3/4 registration record in the prologue/epilogue, the scope
// table, GetExceptionCode/AbnormalTermination/_setjmp intrinsic lowering). First draft (see sehgen.md): functions in
// original address order, each with its VA.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003 4048 4100 4127)
#define ICE_FILE C2_SRCDIR L"x86\\sehgen.c"

// raw field access (until the fields used here are named in il.h)   [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define OPC(t)      ((t)->u.h.opcode)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)

// register SYMs RegSym[n] (il.h): 1 = 0x10d09fd0, 2 = 0x10d0a030, 5 = 0x10d0a150 (esp); 0x75 = 0x10d0cb50 (eflags)   [il.h]
#define RSY(n)      (&RegSym[n])
#define EFLAGS_RS   0x75
#define FN_FLAGS2(f)        AT32(f, 0xac)       // FUNC flags (bit 5 = needs /RTC probe, 0x8000 = has SEH, ...)  [il.h FUNC]
#define MOD_FLAGS(m)        AT32(m, 0x44c)      // MODULE.flags44c; 0x20000 = managed (old handler switch)      [il.h MODULE]

/* ---- small constructors c2 inlined all over this module ----------------------------------------------------------- */
static __forceinline TUPLE* RegLeaf(int n) { return TupMakeReg(OPREG, 0x1004, RSY(n), RSY(n)); }
static __forceinline TUPLE* FlagsLeaf(void) { return TupMakeReg(OPREG, 0x9000, RSY(EFLAGS_RS), RSY(EFLAGS_RS)); }
// a fresh 32-bit temp bound to physical register n: SymAlloc(3) + OPREG leaf, inlined by c2
static __forceinline TUPLE* NewTmpReg(int n)
{
    SYM* s = SymAlloc(3);
    s->ty = 0x1004;
    AT32(s, 0x20) = 4;
    AT8(s, 4) = 3;
    s->base = s;
    {
        unsigned k = AT32(s, 0x20) - 1;
        unsigned i = 0;
        while (k >>= 1) i++;
        AT8(s, 0x2c) = (unsigned char)(i + 1);   // log2(4)+1, loop not folded by c2
    }
    return TupMakeReg(OPREG, 0x1004, s, n ? RSY(n) : s);
}
// the "fs:[0]" operand: OPSEGOFF, segment override 5
static __forceinline TUPLE* FsZero(void)
{
    TUPLE* m = TupMakeIndir(0x282, 0x1004, 0, 0, 0, 0, 1, 3);
    m->u.leaf.lflags2 = (m->u.leaf.lflags2 & 0xfd) | 5;
    return m;
}
// "new handler" test the module repeats: !UseOldHandlers && (Module ? (Module flag 0x20000 && !Wvm_flag) : !(MainMod.flags44c bit 17))
static __forceinline int UseHandler4(void)
{
    unsigned v;
    if (UseOldHandlers != 0) return 0;
    if (Module == 0) v = (~((unsigned)MainMod.flags44c >> 0x11)) & 1;
    else {
        v = Wvm_flag;
        if ((MOD_FLAGS(Module) & 0x20000) == 0) return 0;
    }
    return v == 0;
}
// an initil node from the free list (the zeroing loop c2 inlined into emit_scopetable/SehEmitCookieRecord)
static __forceinline int* AllocInit(void)
{
    int* n = InitilFree;
    if (n == 0) return (int*)getmem(4, 0x1e);
    InitilFree = (int*)n[2];
    n[0] = 0; n[1] = 0; n[2] = 0; n[3] = 0; n[4] = 0; n[5] = 0; n[6] = 0;
    AT16(n, 0x1c) = 0;
    return n;
}
// an integer-constant initil (size 4) holding the 64-bit value v; links it at *where and returns &node->next
static __forceinline int** InitConst(int** where, int* n, int v)
{
    n[0] = 1;
    *where = n;
    AT32(n, 0x1a) = 1;
    AT16(*where, 0xc) = 4;
    (*where)[2] = 1;
    AT32(*where, 0xe) = v;
    AT32(*where, 0x12) = v >> 31;
    return (int**)(*where + 1);
}
// an address initil (kind 2) referring to ssr
static __forceinline int** InitAddr(int** where, int* n, SSR* ssr)
{
    n[0] = 2;
    *where = n;
    n[3] = 0;
    AT8(*where, 0x10) = 4;
    (*where)[2] = (int)ATP(ssr, 0x28);
    return (int**)(*where + 1);
}

/* ---- functions ---------------------------------------------------------------------------------------------------- */

// 0x10c60fc0 regs: f on the stack
void __fastcall EhgStartupSehCodegen(FUNC* f)
{
    int extra = 0;
    int n;
    SYM* l;
    char* name;
    size_t len;
    if (Wvm_flag != 0) return;
    n = 0;
    for (l = (SYM*)ATP(f, 0x18); l != 0; l = *(SYM**)l) n++;      // count the EH scopes (f->scopes list)
    if (UseOldHandlers == 0) {
        if (Module != 0) {
            if ((MOD_FLAGS(Module) & 0x20000) != 0) extra = 0x10;
        } else if (((~((unsigned)MainMod.flags44c >> 0x11)) & 1) == 0) {
            extra = 0x10;
        }
    }
    if (EHDataSeg == 0) {
        void* seg;
        int key;
        if (Key == 0) fatal(0x37);
        key = Key;
        Key++;
        seg = newseg(".xdata$x", "EHDATA", key, 0x11);
        EHDataSeg = seg;
        AT32(seg, 0x43) = 1;
        AT8(seg, 0x4c) = 0;
        ATP(seg, 0xc) = &NogroupRec;
        AT8(seg, 0x4b) = 0;
    }
    Scope_table = newnametab(Symtab, 6, extra + n * 0xc, 7, 0, 4, 0x80, 0);
    name = *(char**)((char*)f->entry + 4);
    if (name == 0) { Nerrors++; fatal(1, ICE_FILE, 0x4b); }
    len = strlen(name) + 0xd;
    {
        char* buf = (char*)getmem(4, len);
        sprintf_s(buf, len, "__sehtable$%s", name);
        ATP(Scope_table, 4) = buf;
    }
    SEH_rec = (SYM*)MDCanonLocal(0x18, 0, "__SEH_rec");
}

// 0x10c61110 regs: where on the stack, size in ecx
TUPLE* __fastcall gen_sehPrologCall(TUPLE* where, int size)
{
    TUPLE* t;
    TUPLE* call;
    int r;
    // push size+8
    t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), TupMakeIntConst(0x1004, size + 8), RegLeaf(5), TupInsertAfter, where);
    // push the scope table
    t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), TupMakeUserAddr(Scope_table), RegLeaf(5), TupInsertAfter, t);
    // call the prolog helper
    {
        SSR* helper = MdmGetPrologHelper(Function);
        TUPLE* target = TupAlloc(TK_CODEADDR);
        OPC(target) = 0x283;
        target->u.h.type = TyPtrType;
        AT32(target, 0x18) = (unsigned)helper;
        call = TupMakeCall(0xe, 0x1004, TupMakeReg(OPREG, 0x1004, RSY(1), RSY(1)), target, 0x10, TupInsertAfter, t);
    }
    TupAppendSrc(call, RegLeaf(5));
    TupAppendDst(call, RegLeaf(5));
    TupAppendDst(call, FlagsLeaf());
    TupPrologHelper = call;
    for (r = 1; r != 9; r++) {
        if ((RegAttrib[r] & 3) == 1 && r != 6) {
            AT32(Function, 0x54)++;
            RegUsed[r] = 1;
        }
    }
    to_be_emitted_aux(UseHandler4() ? libentry("__except_handler4", 0, 0) : libentry("__except_handler3", 0, 0), 1);
    return call;
}

// 0x10c61360 regs: none (the SSR comes back in eax)
SSR* __fastcall SehMDGetEhHandler(void)
{
    // c2 calls libentry with name and type on the stack (2 pushes, ret 8), not
    // with the header's __fastcall 3-argument convention.
    typedef SSR* (__stdcall *LE)(char const*, int);
    if (UseOldHandlers != 0) return libentry("__except_handler3", 0, 0);
    if (Module != 0) {
        if ((MOD_FLAGS(Module) & 0x20000) == 0) return libentry("__except_handler3", 0, 0);
        if (Wvm_flag != 0) return libentry("__except_handler3", 0, 0);
    } else {
        if (~((unsigned)MainMod.flags44c >> 0x11) & 1) return libentry("__except_handler3", 0, 0);
    }
    return libentry("__except_handler4", 0, 0);
}

// 0x10c613c0 regs: where on the stack; first (param_4) in ecx: 0 = only reserve/track the SEH slot
TUPLE* __fastcall gen_sehentry(TUPLE* where, int first)
{
    int notPC1 = PrologCall != 1;
    TUPLE* t;
    TUPLE* fs0;
    if (first == 0) {
        TUPLE* esp;
        TUPLE* slot;
        if ((FN_FLAGS2(Function) & 0x8000) == 0) return where;
        esp = RegLeaf(5);
        slot = TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 0));
        t = TupMakeUnary(1, 0x1004, slot, esp, TupInsertAfter, where);
        AT8(t->u.instr.dst, 0x15) |= 8;
        return t;
    }
    if (AT32(Function, 0x4c) != 0) {
        int n = AT32(Function, 0x4c);
        if (notPC1) {       // push ebp
            where = TupMakeBinary(0xd, 0x1004, TupMakePhysReg(5, 0x1004), TupMakePhysReg(6, 0x1004), TupMakePhysReg(5, 0x1004),
                                  TupInsertAfter, where);
            n -= 4;
        }
        where = MdmInsertStackAlloc(where, n);
    }
    if (notPC1) return where;
    // push SehDefaultTryLevel
    t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), TupMakeIntConst(0x1004, SehDefaultTryLevel), RegLeaf(5), TupInsertAfter, where);
    // push the scope table
    t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), TupMakeUserAddr(Scope_table), RegLeaf(5), TupInsertAfter, t);
    // push the handler
    t = TupMakeBinary(0xd, 0x1004, RegLeaf(5), TupMakeUserAddr(SehMDGetEhHandler()), RegLeaf(5), TupInsertAfter, t);
    // push fs:[0]
    fs0 = FsZero();
    t = TupMakeUnary(1, 0x1004, TupMakeReg(OPREG, 0x1004, RSY(1), RSY(1)), fs0, TupInsertAfter, t);
    where = TupMakeBinary(0xd, 0x1004, RegLeaf(5), TupMakeReg(OPREG, 0x1004, RSY(1), RSY(1)), RegLeaf(5), TupInsertAfter, t);
    if (!(UseHandler4() && ((((FUNC*)Function)->entry->flags & 0x1000) != 0 || (AT32(Function, 0xac) & 0x140000) != 0))) {
        // mov fs:[0], esp
        where = TupMakeUnary(1, 0x1004, fs0, RegLeaf(5), TupInsertAfter, where);
        AT8(where->u.instr.dst, 0x15) |= 8;
    }
    // sub esp, 8
    t = TupMakeBinary(0x32, 0x1004, RegLeaf(5), RegLeaf(5), TupMakeIntConst(0x1004, 8), TupInsertAfter, where);
    TupAppendDst(t, FlagsLeaf());
    return t;
}

// 0x10c61820 regs: where on the stack
TUPLE* __fastcall gen_sehexit(TUPLE* where)    // returns the last tuple made (MdmGenEpilog continues after it)
{
    TUPLE* l = TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 8));
    SYM* s = SymAlloc(3);
    TUPLE* tmp;
    TUPLE* t;
    TUPLE* m;
    unsigned k;
    unsigned i;
    // NewTmpReg(2), inlined the way c2 emitted it
    s->ty = 0x1004;
    AT32(s, 0x20) = 4;
    AT8(s, 4) = 3;
    s->base = s;
    k = AT32(s, 0x20) - 1;
    i = 0;
    do { i++; } while (k >>= 1);
    AT8(s, 0x2c) = (unsigned char)(i + 1);
    tmp = TupAlloc(TK_REG);
    OPC(tmp) = OPREG;
    tmp->u.h.type = 0x1004;
    AT32(tmp, 0x18) = (unsigned)s;
    AT32(tmp, 0x1c) = (unsigned)RSY(2);
    t = TupMakeUnary(1, 0x1004, tmp, l, TupInsertAfter, where);
    // FsZero(), inlined the way c2 emitted it
    m = TupAlloc(TK_INDIR);
    OPC(m) = 0x282;
    m->u.h.type = 0x1004;
    AT32(m, 0x24) = 0;
    AT32(m, 0x28) = 0;
    AT32(m, 0x1c) = 1;
    k = 3;
    i = 0;
    do { i++; } while (k >>= 1);
    AT8(m, 0x20) = (unsigned char)(i + 1);
    m->u.leaf.lflags2 = (m->u.leaf.lflags2 & 0xfd) | 5;
    return TupMakeUnary(1, 0x1004, m, t->u.instr.dst, TupInsertAfter, t);
}

// 0x10c61920 regs: t on the stack. Lowers the SEH intrinsics and the __try/__finally pseudo-instructions
TUPLE* __fastcall gen_seh(TUPLE* t)
{
    TUPLE* ret;
    TUPLE* u;
    TUPLE* n;
    unsigned sub;
    switch (t->u.h.kind) {
    case TK_BRANCH: {
        if (OPC(t) == 0x2c2) {
            TUPLE* fn = *(TUPLE**)(((char*)SRC(t)) + 0x18);
            TUPLE* b;
            TUPLE* call;
            for (b = *(TUPLE**)((char*)(*(void**)((char*)fn + 0x33)) + 0x10); b != 0; b = *(TUPLE**)((char*)b + 0x10)) {
                if (OPC(b) == 0x2d1) {
                    if ((AT8(*(void**)((char*)b + 0x30), 0x48) & 8) != 0) {
                        TupMakeUnary(1, 0x1004, TupMakeUserVar(*(SSR**)((char*)*(void**)((char*)b + 0x30) + 0x44)),
                                     TupMakeIntConst(0x1004, 0), TupInsertBefore, b);
                    }
                    break;
                }
            }
            call = TupMakeCodeAddr(OPEXTERNAL, *(SSR**)((char*)SRC(t) + 0x18));
            AT32(AT32(call, 0x18), 0x43) |= 1;
            call = TupMakeCall(0xe, 0x1004, TupMakePhysReg(0x75, 0x9000), call, 4, TupInsertBefore, t);
            LoAddCallSrcDst(call);
            n = *(TUPLE**)((char*)SRC(call));
            SbvSetAll((SBV*)AT32(*(void**)((char*)n + 0x18), 0), 9);
            SbvClrBit((SBV*)AT32(*(void**)((char*)n + 0x18), 0), 0);
            TupReplaceSrc(call, *(TUPLE**)SRC(call), n);
            if (PogoFlag != 0) {
                AT32(call, 0x20) = AT32(t, 0x20);
                AT32(t, 0x20) = 0;
            }
        } else {
            ret = TupMakeReturn(8, 0x1004, 0, TupMakeIntConst(0x1004, 0), TupInsertAfter, t);
            TupAppendSrc(ret, TupMakePhysReg(5, 0x1004));
            AT8(ret, 0x30) |= 1;
            if (PogoFlag != 0 && PogoFlag != 1) {
                AT32(ret, 0x20) = AT32(t, 0x20);
                AT32(t, 0x20) = 0;
            }
        }
        return t;
    }
    case TK_INTRINSIC:
        break;
    default: {
        switch (OPC(t)) {
        case 0x2cf:
            if (FWvmManagedNative == 0 || FWvmSafe != 0) {
                if (FN_FLAGS2(Function) & 0x20) TupMakeInstr(0x8e, 0x5004, TupInsertBefore, t);
                u = TupMakeUnary(1, 0x1004, TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 0x14)),
                                 TupMakeIntConst(0x1004, (int)AT32(t, 0x30)), TupInsertBefore, t);
                AT8(u, 0x15) |= 8;
                if (AT32(AT32(t, 0x30), 0x48) & 8) {
                    u = TupMakeUnary(1, 0x2004, TupMakeUserVar(*(SSR**)((char*)AT32(t, 0x30) + 0x44)),
                                     TupMakeIntConst(0x2004, 1), TupInsertBefore, t);
                    AT8(DST(u), 0x15) |= 8;
                    AT8(DST(u), 0x14) |= 0x40;
                }
            }
            return t;
        case 0x2d1:
        case 0x2d0:
        case 0x2d2:
            return t;
        case 0x2d3:
            if (FWvmManagedNative == 0 || FWvmSafe != 0) {
                u = TupMakeUnary(1, 0x1004, TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 0x14)),
                                 TupMakeIntConst(0x1004, (int)AT32(AT32(t, 0x30), 0x14)), TupInsertAfter, t);
                AT8(DST(u), 0x15) |= 8;
                if (PogoFlag != 0) PogoMdProbeTryEnd(t);
            }
            OPC(t) = 0x274;
            return t;
        case 0x2d4:
            if (FWvmManagedNative == 0 || FWvmSafe != 0) {
                SYM* sy = SymMakeEquiv(SEH_rec, 0x1004, 0, 0x14);
                u = TupMakeUnary(1, 0x1004, TupMakeSym(OPLOCAL, 0x1004, sy),
                                 TupMakeIntConst(0x1004, (int)AT32(AT32(t, 0x30), 0x14)), TupInsertAfter, t);
                AT8(DST(u), 0x15) |= 8;
            }
            return t;
        case 0x2d5: {
            TUPLE* dst = (TUPLE*)DST(t);
            if ((AT32(AT32(t, 0x30), 0x40) & 1) == 0) return t;
            if (dst != 0 && (((1 << dst->u.h.kind) & 0x1e) != 0) && *(int*)(AT32(dst, 0x18)) == AT32(AT32(t, 0x30), 0x44)) {
                TUPLE* tmp;
                TUPLE* m1;
                TUPLE* m2;
                TupUnlinkDst(t, dst);
                tmp = TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 4));
                AT8(tmp, 0x15) |= 8;
                tmp = TupMakeTmpUnary(0x27c, TyPtrType, tmp, TupInsertAfter, t);
                m1 = TupMakeIndir(0x27c, TyPtrType, 0, 0, (TUPLE*)DST(tmp), 0, 5, 0xff);
                u = TupMakeTmpUnary(1, TyPtrType, m1, TupInsertAfter, tmp);
                m2 = TupMakeIndir(0x27c, TyPtrType, 0, 0, (TUPLE*)DST(u), 0, 5, 0xff);
                TupMakeUnary(1, TyPtrType, dst, m2, TupInsertAfter, u);
                return t;
            }
            Nerrors++;
            fatal(1, ICE_FILE, 0x17f);
        }
        case 0x2d6: {
            TUPLE* d = (TUPLE*)SRC(t);
            TupUnlinkSrc(t, d);
            TupMakeUnary(1, t->u.h.type, TupMakePhysReg(1, t->u.h.type), d, TupInsertAfter, t);
            OPC(t) = 0x274;
            return t;
        }
        default:
            return t;
        }
    }
    }
    sub = AT16(t, 0x30);
    if (sub < 0x6da) {
        if (sub == 0x6d9) {
            if (FN_FLAGS2(Function) & 0x20) TupMakeInstr(0x8e, 0x5004, TupInsertBefore, t);
            u = TupMakeTmpUnary(0x28a, 0x1004,
                                TupMakeDataAddr(OPLOCAL, SymMakeEquiv(SEH_rec, 0x1004, 0, 8)), TupInsertBefore, t);
            TupAppendSrc(t, (TUPLE*)DST(u));
            LoLowerTuple(u);
            if (UseOldHandlers == 0 && UseHandler4()) {
                u = TupMakeTmpUnary(0x28a, 0x1004, TupMakeUserAddr(MdmGetGlobalSecurityCookie()), TupInsertBefore, t);
                TupAppendSrc(t, (TUPLE*)DST(u));
                LoLowerTuple(u);
            }
            {
                SSR* h;
                if (UseHandler4()) h = libentry("__local_unwind4", 0, 0);
                else h = libentry("__local_unwind2", 0, 0);
                TupChangeToCall(t, 0xe, TupMakeCodeAddr(OPEXTERNAL, h), 0);
            }
            return t;
        }
        if (sub == 0xd7) {
            TUPLE* fin;
            SYM* sy;
            if (SRC(t) == 0) { OPC(t) = 0x274; return t; }
            fin = seh_FindContainingFinally(t);
            sy = SymMakeUserVar(*(SSR**)((char*)AT32(fin, 0x30) + 0x44));
            u = TupMakeUnary(1, ((TUPLE*)SRC(t))->u.h.type,
                             TupMakeSym(OPLOCAL, SymMakeEquiv(sy, ((TUPLE*)SRC(t))->u.h.type, ((TUPLE*)SRC(t))->u.h.type & 0xfff, 0)->ty,
                                        SymMakeEquiv(sy, ((TUPLE*)SRC(t))->u.h.type, ((TUPLE*)SRC(t))->u.h.type & 0xfff, 0)),
                             (TUPLE*)SRC(t), TupInsertBefore, t);
            if (((1 << ((TUPLE*)SRC(u))->u.h.kind) & 6) != 0 && AT32(AT32(SRC(u), 0x18), 0x14) != 0)
                AT32(AT32(SRC(u), 0x18), 0x14) = (unsigned)u;
            TupRemove(t);
            return u;
        }
        // GetExceptionInformation and friends
        {
            TUPLE* slot = TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 4));
            if (SRC(t) == 0) {
                TupFree(slot);
                OPC(t) = 0x274;
                return t;
            }
            u = TupMakeUnary(0x28d, 0x1004, slot, (TUPLE*)SRC(t), TupInsertAfter, t);
            if (((1 << ((TUPLE*)SRC(t))->u.h.kind) & 6) != 0 && AT32(AT32(SRC(t), 0x18), 0x14) != 0) {
                SYM* sy = (SYM*)AT32(SRC(u), 0x18);
                if (*(int*)((char*)sy->base + 0xc) != 0) {
                    SymSetSyDef(sy, u);
                    OPC(t) = 0x274;
                    return t;
                }
                AT32(sy, 0x14) = (unsigned)u;
            }
            OPC(t) = 0x274;
            return t;
        }
    }
    if (sub == 0x6da) {
        TUPLE* callee = (TUPLE*)AT32(AT32(AT32(AT32(SRC(t), 0x18), 0x14), 0x28), 0);
        void* ctx = (void*)AT32(AT32(AT32(SRC(t), 0x18), 0x14), 0x28);
        if (AT32(ctx, 0x18) == 0) {
            TUPLE* slot = TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 0));
            AT8(slot, 0x14) |= 0x40;
            u = TupMakeUnary(1, 0x1004, TupMakePhysReg(5, 0x1004), slot, TupInsertBefore, t);
            TupVolatilize(u, 1);
            MscUnlinkAndFreeArgs(t);
            OPC(t) = 0x274;
            return t;
        } else {
            TUPLE* slot = TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 0));
            TUPLE* a;
            TUPLE* b;
            AT8(slot, 0x15) |= 8;
            a = TupMakeTmpUnary(1, 0x1004, slot, TupInsertBefore, t);
            b = TupMakeTmpBinary(0x32, 0x1004, (TUPLE*)DST(a), (TUPLE*)DST(a), TupInsertBefore, t);
            CgiColorTmpregs((TUPLE*)DST(a), (TUPLE*)DST(b));
            TupMakeUnary(1, 0x1004, TupMakePhysReg(5, 0x1004), (TUPLE*)DST(b), TupInsertBefore, t);
        }
    } else {
        TUPLE* slot;
        if (FN_FLAGS2(Function) & 0x20) TupMakeInstr(0x8e, 0x5004, TupInsertBefore, t);
        slot = TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(SEH_rec, 0x1004, 0, 0x14));
        AT8(slot, 0x15) |= 8;
        TupMakeUnary(1, 0x1004, slot, slot, TupInsertBefore, t);
    }
    MscUnlinkAndFreeArgs(t);
    OPC(t) = 0x274;
    return t;
}

// 0x10c62230 regs: t in eax. Finds the try-end/finally marker (0x2d1) that closes the 0x2c3 level t is in
TUPLE* __fastcall seh_FindContainingFinally(TUPLE* t)
{
    TUPLE* p = (TUPLE*)t->u.ins.prev;     // next-in-stream at +0x10
    int depth = 0;
    p = *(TUPLE**)((char*)t + 0x10);
    for (;;) {
        if (p == 0) return 0;
        if (OPC(p) == 0x2d1) {
            if (depth == 0) return p;
            depth--;
        } else if (OPC(p) == 0x2c3) {
            depth++;
        }
        p = *(TUPLE**)((char*)p + 0x10);
    }
}

// 0x10c62270 regs: t on the stack, out pointers in edx/ecx and on the stack
TUPLE* __fastcall seh_setjmp(TUPLE* t, TUPLE** a, TUPLE** b, TUPLE** c)
{
    TUPLE* u;
    TUPLE* r;
    TUPLE* dst;
    if (UseHandler4()) {
        TUPLE* addr;
        if (MdmGenProlog_SecurityCookie == 0) {
            MdmGenProlog_SecurityCookie = newnametab(&Symtab0, 2, 4, 2, 4, 2, 0, 0);
            ATP(MdmGenProlog_SecurityCookie, 4) = "___security_cookie";
        }
        addr = TupMakeUserAddr(MdmGenProlog_SecurityCookie);
        u = TupMakeTmpUnary(0x28a, 0x1004, addr, TupInsertAfter, t);
        *c = TupCopy((TUPLE*)DST(u));
        LoLowerTuple(u);
    }
    {
        SYM* sy = SymMakeEquiv(SEH_rec, 0x1004, 0, 0x14);
        TUPLE* l = TupAlloc(TK_SYM);
        OPC(l) = 0x27a;
        l->u.h.type = 0x1004;
        AT32(l, 0x18) = (unsigned)sy;
        dst = NewTmpReg(0);
        u = TupMakeUnary(1, 0x1004, dst, l, TupInsertAfter, t);
        AT32(AT32(dst, 0x18), 0x14) = (unsigned)u;
        *b = TupCopy((TUPLE*)SRC(u));
        LoLowerTuple(u);
    }
    if (UseHandler4()) {
        TUPLE* addr = TupMakeUserAddr(libentry("__except_handler4", 0, 0));
        r = TupMakeTmpUnary(0x28a, 0x1004, addr, TupInsertAfter, u);
    } else {
        TUPLE* addr = TupMakeUserAddr(libentry("__except_handler3", 0, 0));
        TUPLE* tmp = NewTmpReg(0);
        r = TupMakeUnary(0x28a, 0x1004, addr, tmp, TupInsertAfter, u);
        AT32(AT32(tmp, 0x18), 0x14) = (unsigned)r;
    }
    *a = TupCopy((TUPLE*)DST(r));
    LoLowerTuple(r);
    return r;
}

// 0x10c624f0 regs: none. Builds the scope-table initializer list (one 3-word entry per scope) and emits it
void __fastcall emit_scopetable(void)
{
    int* head = AllocInit();
    int** tail;
    SYM* sc;
    head[0] = 0;
    head[4] = (int)AT32(Scope_table, 0x28);
    tail = (int**)(head + 1);
    if (UseHandler4()) SehEmitCookieRecord(Function, &tail);
    for (sc = (SYM*)ATP(Function, 0x18); sc != 0; sc = *(SYM**)sc) {
        int* n = AllocInit();
        tail = InitConst(tail, n, ((int*)sc)[5]);                 // enclosing level
        n = AllocInit();
        if (((int*)sc)[10] == 0) tail = InitConst(tail, n, 0);    // filter (none)
        else tail = InitAddr(tail, n, (SSR*)((int*)sc)[10]);
        n = AllocInit();
        if (((int*)sc)[7] == 0) tail = InitConst(tail, n, 0);     // handler (none)
        else tail = InitAddr(tail, n, (SSR*)((int*)sc)[7]);
    }
    put_init(head);
}

// 0x10c627b0 regs: f in ecx, pp in the stack (**pp: where the next initil node goes)
void __fastcall SehEmitCookieRecord(FUNC* f, int*** pp)
{
    int** w = (int**)*pp;
    // GS cookie offset (or -2 when the function has none)
    if (AT32(Function, 0x5c) == 0) w = InitConst(w, AllocInit(), -2);
    else {
        int** x = w;
        int* n = AllocInit();
        n[0] = 1; *x = n;
        AT32(n, 0x1a) = 1; AT16(*x, 0xc) = 4; (*x)[2] = 1;
        AT32(*x, 0xe) = AT32(ATP(Function, 0x5c), 0x18);
        AT32(*x, 0x12) = 0;
        w = (int**)(*x + 1);
    }
    // cookie xor-offset
    if (*(int*)((char*)ATP(Function, 0x64) + 0x1c) == 5 && AT32(Function, 0x5c) != 0) {
        int* n = (int*)new_init((enum INIT_TYPE)1);
        *w = n;
        AT32(n, 0x1a) = 1; AT16(*w, 0xc) = 4; (*w)[2] = 1;
        *(__int64*)((char*)(*w) + 0xe) = (__int64)(-(int)AT32(*(void**)Function, 0x60));
        w = (int**)(*w + 1);
    } else {
        w = InitConst(w, AllocInit(), 0);
    }
    {
        int* n = (int*)new_init((enum INIT_TYPE)1);
        int v = AT32(Function, 0x54) * -4 - (int)AT32(*(void**)Function, 0x60) + EbpAdj;
        *w = n;
        AT32(n, 0x1a) = 1; AT16(*w, 0xc) = 4; (*w)[2] = 1;
        *(__int64*)((char*)(*w) + 0xe) = (__int64)v;
        w = (int**)(*w + 1);
    }
    if (*(int*)((char*)ATP(Function, 0x64) + 0x1c) == 5 && UseHandler4() &&
        ((AT32(*(void**)Function, 0x20) & 0x1000) != 0 || (AT32(Function, 0xac) & 0x140000) != 0)) {
        int* n = (int*)new_init((enum INIT_TYPE)1);
        int v = AT32(Function, 0x54) * -4 - (int)AT32(*(void**)Function, 0x60) + 4 + EbpAdj;
        *w = n;
        AT32(n, 0x1a) = 1; AT16(*w, 0xc) = 4; (*w)[2] = 1;
        *(__int64*)((char*)(*w) + 0xe) = (__int64)v;
        *(int***)pp = (int**)(*w + 1);
        return;
    }
    {
        int* n = (int*)new_init((enum INIT_TYPE)1);
        *w = n;
        AT32(n, 0x1a) = 1; AT16(*w, 0xc) = 4; (*w)[2] = 1;
        AT32(*w, 0xe) = 0;
        AT32(*w, 0x12) = 0;
        *(int***)pp = (int**)(*w + 1);
    }
}

// 0x10c62a40 regs: where in ecx
void __fastcall ExceptUpdateEsp(TUPLE* where)
{
    TUPLE* l;
    if ((AT32(Function, 0xac) & 0x8000) != 0) {
        if ((AT32(*(void**)Function, 0x20) & 0x1000) != 0) {
            SYM* sy = SymMakeEquiv(SEH_rec, 0x1004, 0, 0);
            l = TupAlloc(TK_SYM);
            OPC(l) = 0x27a;
            l->u.h.type = 0x1004;
            AT32(l, 0x18) = (unsigned)sy;
        } else {
            l = EhGetSehField();
        }
        AT8(l, 0x15) |= 8;
        {
            TUPLE* leaf = TupAlloc(TK_REG);
            OPC(leaf) = OPREG;
            leaf->u.h.type = 0x1004;
            AT32(leaf, 0x18) = (unsigned)RSY(5);
            AT32(leaf, 0x1c) = (unsigned)RSY(5);
            TupMakeUnary(0x28d, 0x1004, l, leaf, TupInsertAfter, where);
        }
    }
}
