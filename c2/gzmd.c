// c2.dll gzmd.obj (F:\SP\vctools\compiler\utc\src\P2\x86\gzmd.c): the x86 half of the run-time checks (/RTC) that
// the front end asks for with IL pragmas: after each indirect call, compare esp with its value before the call and
// call __RTC_CheckEsp / __chkesp when they differ (RtcMDAddChkEsp, RtcMDAddCallEspCheck); fill stack variables with
// 0xcccccccc on entry (RtcMDInsertStackInitialization); call @_RTC_CheckStackVars@8 / @_RTC_CheckStackVars2@12
// with the frame descriptor before the epilog (RtcMDCheckStackVars). The original open-codes every TupAlloc +
// field store (the low-level leaves and constructors are LTCG-inlined there); they are written here with local
// variables and the constructors. Status per function in gzmd.md. Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4703 4146 4020 4028 4029 4098 4113 4054 4055 4056 4306 4996 4715 4313 4100)
#define ICE_FILE C2_SRCDIR L"x86\\gzmd.c"

// physical register numbers (RegSym[] index, x86)
#define R_EAX   1
#define R_ECX   2
#define R_EDX   3
#define R_ESP   5
#define R_EBP   6
#define R_EDI   8
#define R_FLAGS 117             // RegSym[117] 0x10d0cb50: the condition-code pseudo register (type 0x9000)

#define TY_INT4   0x1004
#define TY_CC     0x9000
#define TY_PTR    0x3004

// ---- the register fields the original sets with `MdRegUsed[n] = 1` (addresses unconfirmed: see gzmd.md) [I] ----
#define MDREG_EAX   (&MdRegUsed[R_EAX])
#define MDREG_ECX   (&MdRegUsed[R_ECX])
#define MDREG_EDI   (&MdRegUsed[R_EDI])

#define OPCODE(t)   ((t)->u.h.opcode)
#define KIND(t)     ((t)->u.h.kind)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define LFLAGS(t)   ((t)->u.leaf.lflags)

// The check routine's entry: __RTC_CheckEsp, or __chkesp when /RTCs is off.
static SSR* GzChkEspEntry(void)
{
    return libentry(RTC_StackVerify ? "__RTC_CheckEsp" : "__chkesp", 0, 0);
}

// Hard-coded TupAlloc free-list heads in the original's inlined allocator (relocations are masked in the probe).
extern void* GzFl20;   // 0x10d43140
extern void* GzFl24;   // 0x10d43150
extern void* GzFl40;   // 0x10d431c0
extern void __allshl(void);   // 64-bit shift helper called at 0x10c39d85
extern void __cdecl _memset(void*, int, unsigned);   // CRT memset (a C intrinsic cannot be named in inline asm)
extern SYM GzEspReg;        // 0x10d0a150 (RegSym[5])
extern void* GzInsBefore;   // 0x10bf0e20 (TupInsertBefore code address)
extern void* GzInsAfter;    // 0x10bf0e10 (TupInsertAfter code address)
extern char GzNameRtc[];    // 0x10cfeef4
extern char GzNameChk[];    // 0x10cfef04
extern char GzNameVars2[];  // 0x10cfef6c ("@_RTC_CheckStackVars2@12")
extern char GzNameVars8[];  // 0x10cfef88 ("@_RTC_CheckStackVars@8")
extern int GzMdRegEax;      // 0x10d40c44
extern int GzMdRegEcx;      // 0x10d40c48
extern int GzMdRegEdi;      // 0x10d40c60
extern int GzIceCount;      // 0x10d0d2f0
extern char GzIceFile[];    // 0x10cfef10
extern void __cdecl _fatal(int, ...);   // assembler name for c2.h's fatal()

// These force the same instruction sequence in a module .c (the constructors are unresolved in the probe).
static __forceinline TUPLE* GzPhysRegInl(int reg, TY ty)
{
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = 0x279;
    t->u.h.type = ty;
    t->u.reg.sym = &RegSym[reg];
    t->u.reg.reg = &RegSym[reg];
    return t;
}
static __forceinline TUPLE* GzIntConstInl(TY ty, int v)
{
    TUPLE* t = TupAlloc(TK_ICONST);
    t->u.h.opcode = 0x275;
    t->u.h.type = ty;
    t->u.icon.value = (__int64)v;   // cdq after TupAlloc, as the original's inlined body does
    return t;
}
static __forceinline TUPLE* GzEaInl(TY ty, int disp, TUPLE* base)
{
    TUPLE* t = TupAlloc(TK_EA);
    t->u.h.opcode = 0x27c;
    t->u.h.type = ty;
    t->u.mem.f18 = 0;
    t->u.mem.disp = disp;
    LFLAGS(base) |= 0x20;
    t->u.mem.base = base;
    return t;
}

// 0x10c398f0: after `where`: [esp += framesize;] cmp ebp, esp; call __chkesp; the call's dst gets the flags.
// Returns the last tuple made (where itself when the function has no RTC esp check).
TUPLE* __fastcall RtcMDAddChkEsp(FUNC* f, TUPLE* where, unsigned long adjust)
{
    TUPLE* cmp;
    TUPLE* call;

    if ((f->flags & 0x300) != 0 || ((f->flags & 0x800) == 0 && (f->flags & 0x10) == 0))
        return where;
    if (adjust) {
        TUPLE* c = TupMakeIntConst(TY_INT4, (__int64)(int)f->entry->frameSize);
        TUPLE* d = TupMakePhysReg(R_ESP, TY_INT4);
        TUPLE* s1 = TupMakePhysReg(R_ESP, TY_INT4);
        TUPLE* s2 = TupMakePhysReg(R_ESP, TY_INT4);
        where = TupMakeBinary(OP_ADD, TY_INT4, d, s1, c, TupInsertAfter, where);
        TupAppendDst(where, TupMakePhysReg(R_FLAGS, TY_CC));
    }
    {
        TUPLE* s2 = TupMakePhysReg(R_ESP, TY_INT4);
        TUPLE* s1 = TupMakePhysReg(R_EBP, TY_INT4);
        cmp = TupMakeTmpCompare(OPCMP, TY_INT4, s1, s2, TupInsertAfter, where);
    }
    OPCODE(cmp) = 0x2f;
    DST(cmp)->u.reg.reg = &RegSym[R_FLAGS];
    {
        TUPLE* s = TupMakePhysReg(R_ESP, TY_INT4);
        TUPLE* t = TupMakeCodeAddr(0x283, GzChkEspEntry());
        call = TupMakeCall(0xe, TY_INT4, 0, t, 4, TupInsertAfter, cmp);
        TupAppendSrc(call, DST(PREV(call)));
        TupAppendSrc(call, s);
        TupAppendDst(call, TupMakePhysReg(R_FLAGS, TY_CC));
    }
    return call;
}

// 0x10c39af0: right after `call` (a TK_CALL): continue the test except for a direct call; fill the stack variables
// with 0xcccccccc; save esp in a temporary before the call, and after the call cmp saved, esp; call __chkesp.
void __fastcall RtcMDAddCallEspCheck(TUPLE* call)
{
    TUPLE* src;
    TUPLE* q;
    TUPLE* save;
    TUPLE* chk;
    TUPLE* p;
    TUPLE* a;

    if (KIND(SRC(call)) == TK_CODEADDR)
        goto done;
    for (q = NEXT(SRC(call)); q != 0; q = NEXT(q)) {
        if (OPCODE(q->u.sym.u.sym->def) == 0x2cc)
            goto done;
    }
    // saved = esp, before the call: a temp register (a temp variable when control flow lies between)
    save = TupMakeTmpReg(TY_INT4);
    {
        TUPLE* esp1 = TupMakePhysReg(R_ESP, TY_INT4);
        TUPLE* d = TupMakeUnary(1, TY_INT4, save, esp1, TupInsertBefore, call);
        save->u.reg.sym->def = d;
        if (TupReadsVolatile(esp1))
            TupVolatilize(d, 0);
    }
    for (src = save; src != 0; src = NEXT(src))
        if (src == call || KIND(src) == TK_BRANCH || KIND(src) == TK_LABEL)
            break;
    if (src != call) {
        TY ty = DST(save)->u.h.type;
        TUPLE* home = TupMakeTmpVar(ty);
        TUPLE* r;
        TupReplaceDst(save->u.reg.sym->def, DST(save), home);
        r = TupMakeTmpReg(TY_INT4);
        save->u.reg.sym->def = TupMakeUnary(1, ty, r, home, TupInsertBefore, call);
        r->u.reg.sym->def = save->u.reg.sym->def;
        if (TupReadsVolatile(home))
            TupVolatilize(save->u.reg.sym->def, 0);
        save = r;
    }
    // after the call: cmp saved, esp; call __chkesp
    chk = LoMakeTmp(0x2f, TY_INT4, DST(save), TupMakePhysReg(R_ESP, TY_INT4), NEXT(call));
    {
        TUPLE* t = TupMakeCodeAddr(0x283, GzChkEspEntry());
        p = TupMakeCall(0xe, TY_INT4, 0, t, 4, TupInsertAfter, chk);
        p->u.ins.line = LineOffset;
        TupAppendSrc(p, DST(chk));
        TupAppendSrc(p, TupMakePhysReg(R_ESP, TY_INT4));
    }
    a = LoMakePopReg(1, p);
    a = LoMakePopReg(3, a);
    tuFDlab = 0;
    for (q = call; q != 0; q = PREV(q))
        if (KIND(q) == TK_PRAGMA && OPCODE(q) == 0x2f9)
            break;
    if (q != 0) {
        if (PREV(q))
            NEXT(PREV(q)) = NEXT(q);
        NEXT(q->u.h.next) = PREV(q);
        PREV(q) = 0;
        NEXT(q) = NEXT(a);
        NEXT(q->u.h.next) = q;
        PREV(q) = PREV(q->u.h.next);
        NEXT(PREV(q)) = q;
    }
done:
    return;
}

// 0x10c3a330: initialise the `size` bytes of stack variables at ebp+offset with 0xcccccccc, after `where`.
// Returns the last tuple.
TUPLE* __fastcall RtcMDInsertStackInitialization(FUNC* f, TUPLE* where, int size, int offset)
{
    int off;
    int fixed;

    if (size <= 0)
        ICE(0xba);
    if (size % 4 != 0)
        ICE(0xbb);
    fixed = size;
    if (size < 0x10) {
        // mov dword ptr [ebp+off], 0xcccccccc, unrolled
        for (off = 0; off < fixed; off += 4) {
            TUPLE* c = TupMakeIntConst(TY_INT4, 0xcccccccc);
            TUPLE* d = TupMakeEa(OPBASED, TY_INT4, 0, off + offset, TupMakePhysReg(R_EBP, TY_INT4), 0);
            where = TupMakeUnary(OP_MOV, TY_INT4, d, c, TupInsertAfter, where);
        }
    } else if (size < 0x28) {
        // mov eax, 0xcccccccc; mov dword ptr [ebp+off], eax ...
        *MDREG_EAX = 1;
        {
            TUPLE* c = TupMakeIntConst(TY_INT4, 0xcccccccc);
            TUPLE* d = TupMakePhysReg(R_EAX, TY_INT4);
            where = TupMakeUnary(OP_MOV, TY_INT4, d, c, TupInsertAfter, where);
        }
        for (off = 0; off < fixed; off += 4) {
            TUPLE* c = TupMakePhysReg(R_EAX, TY_INT4);
            TUPLE* d = TupMakeEa(OPBASED, TY_INT4, 0, off + offset, TupMakePhysReg(R_EBP, TY_INT4), 0);
            where = TupMakeUnary(OP_MOV, TY_INT4, d, c, TupInsertAfter, where);
        }
    } else {
        // lea edi,[ebp+offset]; mov ecx, size/4; mov eax, 0xcccccccc; rep stosd   (ecx is saved around it in a
        // function whose SSR flags & 0x1c is 4 or 0x14)
        int saveEcx;
        *MDREG_EAX = 1;
        *MDREG_ECX = 1;
        *MDREG_EDI = 1;
        saveEcx = (f->entry->flags & 0x1c) == 4 || (f->entry->flags & 0x1c) == 0x14;
        if (saveEcx)
            where = LoMakePushReg(R_ECX, where);
        {
            TUPLE* c = TupMakeEa(OPBASED, TY_INT4, 0, offset, TupMakePhysReg(R_EBP, TY_INT4), 0);
            TUPLE* d = TupMakePhysReg(R_EDI, TY_INT4);
            where = TupMakeUnary(OP_LEA, TY_INT4, d, c, TupInsertAfter, where);
        }
        {
            TUPLE* c = TupMakeIntConst(TY_INT4, size / 4);
            TUPLE* d = TupMakePhysReg(R_ECX, TY_INT4);
            where = TupMakeUnary(OP_MOV, TY_INT4, d, c, TupInsertAfter, where);
        }
        {
            TUPLE* c = TupMakeIntConst(TY_INT4, 0xcccccccc);
            TUPLE* d = TupMakePhysReg(R_EAX, TY_INT4);
            where = TupMakeUnary(OP_MOV, TY_INT4, d, c, TupInsertAfter, where);
        }
        {
            TUPLE* d = TupMakePhysReg(R_EDI, TY_INT4);
            TUPLE* s1 = TupMakePhysReg(R_EAX, TY_INT4);
            TUPLE* s2 = TupMakePhysReg(R_EDI, TY_INT4);
            where = TupMakeBinary(0x1c2, TY_INT4, d, s1, s2, TupInsertAfter, where);
        }
        TupAppendSrc(where, TupMakePhysReg(R_ECX, TY_INT4));
        TupAppendDst(where, TupMakePhysReg(R_ECX, TY_INT4));
        if ((f->entry->flags & 0x1c) == 4 || (f->entry->flags & 0x1c) == 0x14)
            where = LoMakePopReg(R_ECX, where);
    }
    return where;
}

// 0x10c3a710: before the epilog: push edx, push eax, mov ecx,ebp; lea edx,[frame descriptor] (or xor edx,edx);
// [push list head;] call @_RTC_CheckStackVars@8 / 2@12; pop eax; pop edx. The OPEPILOGSTART pragma that
// precedes `where` is moved after the sequence. flag: the function has a frame descriptor.
TUPLE* __fastcall RtcMDCheckStackVars(TUPLE* where, int flag)
{
    const char* name = RtcAllocaListHead ? "@_RTC_CheckStackVars2@12" : "@_RTC_CheckStackVars@8";
    TUPLE* desc = 0;
    TUPLE* w;
    TUPLE* call;
    TUPLE* p;

    if (flag) {
        SYM* s = SymMakeUserVar((SSR*)tuFDlab->u.label.i.x24.label);
        desc = TupMakeDataAddr(0x27b, s);
        desc->u.h.type = TY_PTR;
    }
    w = LoMakePushReg(R_EDX, where);
    w = TupMakeUnary(1, TY_INT4, TupMakePhysReg(R_ECX, TY_INT4), TupMakePhysReg(R_EBP, TY_INT4),
                     TupInsertAfter, w);                                     // ecx = ebp
    w = LoMakePushReg(R_EAX, w);
    if (flag) {
        w = TupMakeUnary(0x12, TY_INT4, TupMakePhysReg(R_EDX, TY_INT4), desc, TupInsertAfter, w);  // edx = &descriptor
    } else {
        TUPLE* d = TupMakePhysReg(R_EDX, TY_INT4);
        TUPLE* s1 = TupMakePhysReg(R_EDX, TY_INT4);
        TUPLE* s2 = TupMakePhysReg(R_EDX, TY_INT4);
        w = TupMakeBinary(0x34, TY_INT4, d, s1, s2, TupInsertAfter, w);      // xor edx, edx
        TupAppendDst(w, TupMakePhysReg(R_FLAGS, TY_CC));
    }
    if (RtcAllocaListHead) {
        SYM* lv = SymMakeUserVar(RtcAllocaListHead);
        TUPLE* l = TupMakeSym(SymExtractOpcode[lv->kind], lv->ty, lv);
        TUPLE* d = TupMakePhysReg(R_ESP, TY_INT4);
        TUPLE* s2 = TupMakePhysReg(R_ESP, TY_INT4);
        w = TupMakeBinary(0xd, TY_INT4, d, l, s2, TupInsertAfter, w);        // push [list head]
    }
    call = TupMakeCall(0xe, 0x8000, 0, TupMakeCodeAddr(0x283, libentry((char*)name, 0, 0)), 4, TupInsertAfter, w);
    TupAppendDst(call, TupMakePhysReg(R_FLAGS, TY_CC));
    w = LoMakePopReg(R_EAX, call);
    w = LoMakePopReg(R_EDX, w);
    tuFDlab = 0;
    // move the epilog-start pragma (the nearest one at or before `where`) behind the check
    for (p = where; p != 0; p = PREV(p)) {
        if (KIND(p) == TK_PRAGMA && OPCODE(p) == 0x2f9) {
            if (PREV(p))
                NEXT(PREV(p)) = NEXT(p);
            if (NEXT(p))
                PREV(NEXT(p)) = PREV(p);
            NEXT(p) = 0;
            PREV(p) = 0;
            NEXT(p) = NEXT(w);
            NEXT(w) = p;
            PREV(p) = w;
            if (NEXT(p))
                PREV(NEXT(p)) = p;
            return p;
        }
    }
    return 0;
}
