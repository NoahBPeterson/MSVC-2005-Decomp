// c2.dll mdmisc.obj (x86\mdmisc.c): the x86 machine-dependent odds and ends: frame layout and the prolog/epilog
// generators, call-parameter alignment, stack-level tracking, callee-save code, flex (register) parameters,
// register-for-register/immediate replacement tests, and the hot-patch/EH-helper selection.
// First draft (see mdmisc.md): functions are in the original's address order; each carries its VA.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"mdmisc.c"

/* ---- il.h: register numbers (index into RegSym[]), opcodes, FUNC / SSR overlays ---- */
#define R_EAX 1
#define R_ECX 2
#define R_EDX 3
#define R_EBX 4
#define R_ESP 5
#define R_EBP 6
#define R_ESI 7
#define R_EDI 8
#define R_FLAGS 117                                  // RegSym[117] = 0x10d0cb50, type 0x9000
#define OP_AND 0x02e
#define OP_XOR 0x034
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define NEXTBLK(b) ((BLOCK*)(b)->n.next)
// FUNC fields not yet in il.h (0x48..0x7c)
#define FUNC_STKALIGN(f)   SSR_FIELD(f, 0x48, int)       // stack alignment in bytes
#define FUNC_EBPADJ(f)     SSR_FIELD(f, 0x4c, int)       // ebp adjustment
#define FUNC_FRAMEFL(f)    SSR_FIELD(f, 0x52, u8)        // bit 0: dynamic stack alignment (ebx frame)
#define FUNC_COUNTER54(f)  SSR_FIELD(f, 0x54, int)       // pushes counted for the prolog helper
#define FUNC_ARRAYPAD(f)   SSR_FIELD(f, 0x5c, SSR*)      // array-pad (GS buffer) symbol
#define FUNC_PARAMREG2(f)  SSR_FIELD(f, 0x68, SYM*)      // copy of paramFrameReg
#define FUNC_LOCALREG2(f)  SSR_FIELD(f, 0x6c, SYM*)      // copy of localFrameReg
#define FUNC_CHKSTK(f)     SSR_FIELD(f, 0x70, TUPLE*)    // the check-stack call
#define FUNC_FRAMEEXTRA(f) SSR_FIELD(f, 0x74, u32)
#define FUNC_LEATUPLE(f)   SSR_FIELD(f, 0x78, TUPLE*)    // lea of the frame
#define FUNC_LEAFRAME(f)   SSR_FIELD(f, 0x7c, int)
// SSR_FUNC overlays (managed-code size accumulators in the record at SSR+0x4c; label stack level)
#define SSR_COUNT15(e)     SSR_FIELD(SSR_FIELD(e, 0x4c, char*), 0x15, int)
#define SSR_COUNT19(e)     SSR_FIELD(SSR_FIELD(e, 0x4c, char*), 0x19, int)
#define SSR_LEVEL(s)       SSR_FIELD(s, 0x37, int)
/* ---- c2.h: globals (VA in the comment) ---- */

#define CalleeUsedEbp CalleeUsedEbp

 

#define CalleeUsedEbx EbxModified

/* ---- external functions this module calls (to merge into the header of the owning module) ---- */

#define SYM_KNOWN(s) SSR_FIELD(s, 0x38, TUPLE*)                       // chain of known-constant leaves (via LEAFHDR.pair)

// Whether the /GS-style EH cookie is in use: the test is repeated inline all over mdmisc.obj
static int EhCookieEnabled(void)
{
    if (UseOldHandlers != 0)
        return 0;
    if (Module == 0)
        return ((MainMod.flags44c >> 17) & 1) != 0;
    return (Module->flags44c & 0x20000) != 0 && Wvm_flag == 0;
}

// `op esp, imm` (flags result) after `where`: the stack-pointer adjustments of the frame code
static TUPLE* MkEspBinary(unsigned op, int imm, TUPLE* where)
{
    TUPLE* t = TupMakeBinary(op, 0x1004, TupMakePhysReg(R_ESP, 0x1004), TupMakePhysReg(R_ESP, 0x1004),
                             TupMakeIntConst(0x1004, imm), TupInsertAfter, where);

    TupAppendDst(t, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
    return t;
}

// the profiling hook calls (_penter/_pexit/_CAP_*) clobber the flags
static void ProfCallRegs(TUPLE* call)
{
    TupAppendDst(call, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
}

/* ---- prototypes of this module's functions ---- */

// 0x10c51040 resetMD
__declspec(noinline) void __fastcall resetMD(void)
{
    Alloc_local = 0;
    Alloc_params = 8;
    CanonLocal = 0;
    EH_CondVar = 0;
    CanonLocalManual = 0;
    MDCanonLocalPad = 0;
    NeedAFrame = 0;
    MdmState884 = 0;
    MdmState888 = 0;
    MdmState88c = 0;
    MdmState890 = 0;
    MdmState894 = 0;
    MdmState898 = 0;
    MdmState89c = 0;
    MdmState8a0 = 0;
    FASMHasFlow = 0;
    FASMEBXMod = 0;
    FASMEBPMod = 0;
}

// 0x10c510b0 MDCanonLocal (name/size/alignment arguments: eax = size, edi = manual symbol; 15.00 order guessed)
SYM* __fastcall MDCanonLocal(unsigned int size, int unused, char* name)
{
    SSR* ssr;
    int log;
    unsigned a;
    SYM* sym;

    ssr = (SSR*)newnametab(Symtab, 6, size, 1, 0, 4, 0, 0);
    CanonLocal = ssr;
    log = 0;
    a = 2;
    for (a = 2; a != 0; a >>= 1)                    // log2(2) + 1
        log++;
    ssr->attr ^= (((unsigned char)log << 25) ^ ssr->attr) & 0x1e000000;    // alignment field (bits 25..28)
    sym = ssr->sym;
    if (sym != 0)
        SymChangeAlignment(sym->base, (u8)(((ssr->attr >> 25) & 0xf) + 1));
    if (name != 0)
        ssr->name = name;
    CanonLocalManual = 1;
    if (Globopt_flag == 0 || FWvmSafe != 0 || (Function->entry->flags & 0x1000) != 0
        || ((Function->flags & 0x100000) != 0 && (Function->flags & 8) == 0))
        walk_syms_with_context(WALK_EACH, 1, adjust_locals_for_canon);
    sym = SymMakeUserVar((SSR*)CanonLocal);
    sym->fl5 = sym->fl5 ^ (((char)CanonLocalManual << 5) ^ sym->fl5) & 0x20;
    return sym;
}

// 0x10c51190 adjust_locals_for_canon (callback of walk_syms_with_context)
void __fastcall adjust_locals_for_canon(SSR* s)
{
    if (s->cls == 1 && (s->attr & 0x1c000) == 0x4000) {
        if (s == CanonLocal)
            s->offset = -s->size;
        else
            s->offset -= CanonLocal->size;
    }
}

// 0x10c511c0 adjust_params_for_eflags_push (callback of walk_syms_with_context)
void __fastcall adjust_params_for_eflags_push(SSR* s)
{
    if (s->cls == 1 && (s->attr & 0x1c000) == 0xc000 && s != EflagsParamSsr)
        s->offset += 4;
}

// 0x10c511f0 MdmGSBufferCandidate: can `sym` hold a buffer that /GS must protect?
int __fastcall MdmGSBufferCandidate(FUNC* f, SSR* sym)
{
    if ((f->entry->flags50 & 0x200000) != 0) {
        if ((sym->flags & 0x2100) != 0x2100)
            goto fail;
        goto success;
    }
    if (((sym->attr & 0x40000) == 0 || SSR_FIELD(sym, 99, int) > 2) && (sym->flags & 0x4000000) == 0)
        goto fail;
    if (sym->size <= 4)
        goto fail;
success:
    return 1;
fail:
    return 0;
}

// 0x10c51240 datalloc: give a data symbol its home (frame, parameter area or segment); returns its size
long __fastcall datalloc(SSR* sym)
{
    int size, pad, r;
    u32 attr;

    if (sym->cls != 1 || (sym->flags & 0x800) != 0)
        return 0;
    attr = sym->attr;
    size = sym->size;
    switch ((attr >> 14) & 7) {                     // storage class
    case 1:                                         // auto
        MscGSMakeArrayPadIfNeeded(CurFunc, sym);
        sym->offset = allotemp(size, 1 << ((attr >> 25) & 0xf));
        sym->flags |= 0x800;
        return size;
    case 2:
    case 4:
        switch ((attr >> 5) & 0xf) {                // segment class
        case 1: case 4:
            break;
        case 2:
            sym->flags |= 0x800;
            return size;
        case 3:
            if ((sym->flags & 0x200) == 0) {
                sym->flags |= 0x800;
                sym->attr = attr & 0xfffebfff | 0x8000;
                return size;
            }
            sym->attr = attr & 0xfffffe3f | 0x20;
            break;
        default:
            ICE(0x14e);
        }
        break;
    case 3:                                         // parameter
        if (Alloc_params == 8 && (Entry->flags & 2) != 0)
            Alloc_params = 0xc;
        r = size % Intsize;
        sym->offset = Alloc_params;
        pad = (r == 0) ? 0 : Intsize - r;
        size += pad;
        Alloc_params += size;
        sym->flags |= 0x800;
        return size;
    case 5:
        if ((sym->flags & 0x20) == 0) {
            sym->flags |= 0x800;
            return size;
        }
        break;
    case 6: {
        unsigned seg = ((attr >> 5) & 0xf) - 1;
        if (seg != 0 && seg != 3)
            ICE(299);
        break;
    }
    case 7:
        break;
    default:
        ICE(0x173);
    }
    MscAddToSegment(sym);
    sym->flags |= 0x800;
    return size;
}

// 0x10c513f0 alloalign: allocation alignment of a size class
long __fastcall alloalign(long n)
{
    switch (n) {
    case 0: case 1: return 1;
    case 2: return 2;
    case 3: case 4: return 4;
    default: return 8;
    }
}

// 0x10c51430 MdmSizeBasedAlignment
int __fastcall MdmSizeBasedAlignment(int align, int size)
{
    if (size >= 0x40) {
        if (align < 8)
            return 8;
    }
    else if (size >= 2 && align < 4)
        return 4;
    return align;
}

// 0x10c51450 MdmDataAlignment: alignment of a data symbol (Ghidra returns the pair edx:eax; both halves equal)
int __fastcall MdmDataAlignment(SSR* sym)
{
    u32 attr = sym->attr;
    unsigned segcls = (attr >> 5) & 0xf;
    int size, a, align;
    SSR* seg;

    if (segcls == 2)
        return 1 << ((attr >> 25) & 0xf);
    seg = sym->seg;
    size = sym->size;
    if ((sym->attr2 & 0x10) != 0)
        return 1 << ((attr >> 25) & 0xf);
    if (AlignmentInfo != 0) {
        if (segcls == 3)
            return align = alloalign(size);
        a = 1 << ((attr >> 25) & 0xf);
        switch (SSR_FIELD(seg, 0x4d, s8)) {         // segment kind
        case 9: case 10: case 0x11: case 0x12: case 0x13: case 0x14:
            break;
        default:
            a = MdmSizeBasedAlignment(a, size);
        }
        align = a;
        if ((SSR_FIELD(seg, 0x53, u32) & 0xf00000) != 0) {
            long long r = align_from_coff_scn_align(SSR_FIELD(seg, 0x53, unsigned));
            int segAlign = (int)r, other = (int)(r >> 32);
            if (segAlign <= other)
                return segAlign;
            align = other;
        }
        return align;
    }
    if ((attr & 0x40000) == 0) {
        if (size < 8) goto lowSize; else goto highSize;
    }
    size = SSR_FIELD(sym, 99, int);
    if (size < 4) { size = 4; goto lowSize; }
    if (size >= 8) { size = 8; goto highSize; }
    goto lowSize;
highSize:
    if (SSR_FIELD(seg, 0x43, int) == 4 && (a = 8, (sym->flags & 0x400) == 0))
        goto have_a;
lowSize:
    a = SSR_FIELD(seg, 0x43, int);
have_a:
    if (size < 8 || (sym->flags & 0x400) != 0) {
        int lo = size < 2 ? 1 : size;
        int hi = a < 5 ? a : 4;
        if (lo < hi) {
            if (size < 2)
                return 1;
            goto check3;
        }
        size = a;
        if (a < 5)
            goto check3;
    }
    else {
        size = a;
        if (a > 8)
            return 8;
check3:
        if (size != 3)
            return size;
    }
    return 4;
}

// 0x10c515c0 allotemp: carve `size` bytes (aligned to `align`) out of the local frame; returns the frame offset
long __fastcall allotemp(long size, long align)
{
    int stk, a;
    long t;

    if (align != 0) {
        if (Function != 0) {
            stk = FUNC_STKALIGN(Function);
            a = (stk != 0) ? stk : 4;
            if (align >= a)
                align = (stk != 0) ? stk : 4;
        }
        size = (size - 1 + align) & ~(align - 1);
    }
    a = 4;
    if (align != 0)
        a = align;
    t = Alloc_local - size;
    Alloc_local = -((a - t) - 1 & ~(a - 1));
    if (Alloc_local > 0)
        fatal(0x7e, L"2G");
    return Alloc_local;
}

// 0x10c51640 MdmInsertProfileCode: -Gh/-GH/-callcap hooks: call _penter at entry, _pexit before each return
// (the MODFLAG_PROBES / 0x100000 / 0x200000 bits are -Gh, -GH, -callcap)
__forceinline TUPLE* ProfPhysReg(int reg, TY ty)
{
    TUPLE* r = &RegSym[reg];
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = ty;
    t->u.reg.sym = r;
    t->u.reg.reg = r;
    return t;
}
__forceinline TUPLE* ProfFlagsReg(void)
{
    TUPLE* r = &RegSym[R_FLAGS];
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = 0x9000;
    t->u.reg.sym = r;
    t->u.reg.reg = r;
    return t;
}
#define TupMakePhysReg ProfPhysReg
#define TupMakeReg(o, ty, s, r) ProfFlagsReg()
void __fastcall MdmInsertProfileCode(FUNC* f)
{
    TUPLE* t;
    TUPLE* call;
    TUPLE* where;
    TUPLE* push;
    SSR* lib;
    int sawRet;

    if ((Entry->flags & 0x400) != 0)
        return;
    if ((Module->flags44c & 0x80000) != 0) {                 // -Gh: _penter after the TK_ENTRY
        where = FIRSTBLK(f)->first->u.h.next;
        while (where != 0 && where->u.h.kind != TK_ENTRY)
            where = where->u.h.next;
        if (where->u.ins.line != 0) {
            LineOffset = where->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        lib = libentry("__penter", 0, 0);
        call = TupMakeCall(0xe, 0x1004, TupMakePhysReg(R_EAX, 0x1004), TupMakeCodeAddr(OPEXTERNAL, lib), 4,
                           TupInsertAfter, where);
        TupAppendSrc(call, TupMakePhysReg(R_EAX, 0x1004));
        TupAppendDst(call, TupMakePhysReg(R_EAX, 0x1004));
        TupAppendDst(call, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(f->entry) += csize(call);
    }
    if ((Module->flags44c & 0x100000) != 0) {                // -GH: _pexit before each return
        t = 0;
        for (where = FIRSTBLK(f)->first; where != 0; where = where->u.h.next) {
            if (where->u.h.kind == TK_RETURN && (where->u.ret.f30 & 1) == 0) {
                if (where->u.ins.line != 0) {
                    LineOffset = where->u.ins.line;
                    LineNumber = f->baseLine + LineOffset;
                }
                lib = libentry("__pexit", 0, 0);
                t = TupMakeCall(0xe, 0x1004, TupMakePhysReg(R_EAX, 0x1004), TupMakeCodeAddr(OPEXTERNAL, lib), 4,
                                TupInsertBefore, where);
                TupAppendSrc(t, TupMakePhysReg(R_EAX, 0x1004));
                TupAppendDst(t, TupMakePhysReg(R_EAX, 0x1004));
                TupAppendDst(t, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
            }
        }
        if (FWvmManagedNative != 0 && Wvm_flag == 0 && t != 0)
            SSR_COUNT19(f->entry) += csize(t);
    }
    if ((Module->flags44c & 0x200000) != 0) {                // -callcap: _CAP_Start_Profiling / _CAP_End_Profiling
        int n;
        if ((Module->flags44c & 0x180000) != 0)
            ICE(0x2db);
        where = FIRSTBLK(f)->first->u.h.next;
        while (where != 0 && where->u.h.kind != TK_ENTRY)
            where = where->u.h.next;
        if (where->u.ins.line != 0) {
            LineOffset = where->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        // push <this function>; call _CAP_Start_Profiling; (16 bytes of arguments)
        push = TupMakeBinary(OP_PUSH, 0x1004, TupMakePhysReg(R_ESP, 0x1004),
                             TupMakeCodeAddr(OPEXTERNAL, (SSR*)f->entry), TupMakePhysReg(R_ESP, 0x1004),
                             TupInsertAfter, where);
        lib = libentry("__CAP_Start_Profiling", 0, 0);
        call = TupMakeCall(0xe, 0x1004, TupMakePhysReg(R_EAX, 0x1004), TupMakeCodeAddr(OPEXTERNAL, lib), 0x10,
                           TupInsertAfter, push);
        TupAppendSrc(call, TupMakePhysReg(R_EAX, 0x1004));
        TupAppendDst(call, TupMakePhysReg(R_EAX, 0x1004));
        TupAppendDst(call, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(f->entry) += csize(push) + csize(call);
        t = 0;
        for (where = FIRSTBLK(f)->first; where != 0; where = where->u.h.next) {
            if (where->u.h.kind == TK_RETURN) {
                if (where->u.ins.line != 0) {
                    LineOffset = where->u.ins.line;
                    LineNumber = f->baseLine + LineOffset;
                }
                push = TupMakeBinary(OP_PUSH, 0x1004, TupMakePhysReg(R_ESP, 0x1004),
                                     TupMakeCodeAddr(OPEXTERNAL, (SSR*)f->entry), TupMakePhysReg(R_ESP, 0x1004),
                                     TupInsertBefore, where);
                lib = libentry("__CAP_End_Profiling", 0, 0);
                t = TupMakeCall(0xe, 0x1004, TupMakePhysReg(R_EAX, 0x1004), TupMakeCodeAddr(OPEXTERNAL, lib),
                                0x10, TupInsertBefore, where);
                TupAppendSrc(t, TupMakePhysReg(R_EAX, 0x1004));
                TupAppendDst(t, TupMakePhysReg(R_EAX, 0x1004));
                TupAppendDst(t, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
            }
        }
        if (FWvmManagedNative != 0 && Wvm_flag == 0 && t != 0)
            SSR_COUNT19(f->entry) += csize(push) + csize(t);
    }
}
#undef TupMakeReg
#undef TupMakePhysReg

// 0x10c51c90 MdmNeedChkstk: does a frame of `size` bytes need a stack probe?
__declspec(noinline) int __fastcall MdmNeedChkstk(unsigned long size)
{
    if (StackCheck == 0 && size < StackThreshold)
        return 0;
    return 1;
}

// 0x10c51cb0 MdmInsertStackAlloc: allocate `size` bytes of frame after `where` (sub esp / _chkstk call)
TUPLE* __fastcall MdmInsertStackAlloc(TUPLE* where, unsigned long size)
{
    SSR_FUNC* ent = Function->entry;
    TUPLE* result;
    TUPLE* last;
    SSR* lib;

    if (StackCheck == 0 && size < StackThreshold) {
        result = TupMakeBinary(OP_SUB, 0x1004, TupMakePhysReg(R_ESP, 0x1004), TupMakePhysReg(R_ESP, 0x1004),
                               TupMakeIntConst(0x1004, (int)size), TupInsertAfter, where);
        TupAppendDst(result, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
        FUNC_CHKSTK(Function) = result;                      // FUNC+0x70
        last = TupCheckStack2;
    }
    else {
        TUPLE* mov = TupMakeUnary(OP_MOV, 0x1004, TupMakePhysReg(R_EAX, 0x1004),
                                  TupMakeIntConst(0x1004, (int)size), TupInsertAfter, where);
        FUNC_CHKSTK(Function) = mov;
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(ent) += csize(mov);
        lib = libentry("__chkstk", 0, 0);
        result = TupMakeCall(0xe, 0x1004, TupMakePhysReg(R_EAX, 0x1004), TupMakeCodeAddr(OPEXTERNAL, lib), 4,
                             TupInsertAfter, mov);
        TupAppendSrc(result, TupMakePhysReg(R_EAX, 0x1004));
        TupAppendSrc(result, TupMakePhysReg(R_ESP, 0x1004));
        TupAppendDst(result, TupMakePhysReg(R_ESP, 0x1004));
        TupAppendDst(result, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
        last = result;
        if (TupCheckStack == 0) {
            TupCheckStack = result;
            last = TupCheckStack2;
        }
    }
    TupCheckStack2 = last;
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT15(ent) += csize(result);
    return result;
}

// 0x10c51f30 MdmSetFramePointerRegs: choose the registers addressing parameters and locals (esp or ebp)
void __fastcall MdmSetFramePointerRegs(FUNC* f)
{
    if ((f->entry->flags & 0x400) == 0) {
        if ((FUNC_FRAMEFL(f) & 1) != 0) {                    // dynamic alignment
            CGNODE* cg;
            if (!((Fpo_flag != 0 || ((cg = f->entry->cg) != 0 && (cg->flags & 0x80000) != 0))
                  && MdmIsFPOLegal(f) != 0)) {
                f->paramFrameReg = &RegSym[R_EBX];
                f->localFrameReg = &RegSym[R_EBP];
                goto done;
            }
            f->paramFrameReg = &RegSym[R_EBP];               // dynamic alignment: params via ebp, locals via esp
            f->localFrameReg = &RegSym[R_ESP];
            goto done;
        }
        else {                                              // no dynamic alignment
            if ((f->flags & 0x40) != 0) {                    // FPO
                f->localFrameReg = &RegSym[R_ESP];
                f->paramFrameReg = &RegSym[R_ESP];
                goto done;
            }
            f->paramFrameReg = &RegSym[R_EBP];
            f->localFrameReg = &RegSym[R_EBP];
            goto done;
        }
    }
    f->paramFrameReg = &RegSym[R_EBP];
    f->localFrameReg = &RegSym[R_EBP];
done:
    FUNC_PARAMREG2(f) = f->paramFrameReg;                    // copies at +0x68 / +0x6c
    FUNC_LOCALREG2(f) = f->localFrameReg;
    if (f->localFrameReg == &RegSym[R_ESP]) {
        FUNC_LOCALREG2(f) = &RegSym[R_EBP];
        if (f->paramFrameReg == &RegSym[R_ESP])
            FUNC_PARAMREG2(f) = &RegSym[R_EBP];
    }
    if (FASMEBXMod != 0)
        EbxModified = 1;
}

// 0x10c51fe0 MdmMustUseEbpForLocalReg
int __fastcall MdmMustUseEbpForLocalReg(FUNC* f)
{
    CGNODE* cg;

    if ((f->entry->flags & 0x400) != 0)
        return 1;
    if ((FUNC_FRAMEFL(f) & 1) != 0) {
        if (Fpo_flag != 0 || ((cg = f->entry->cg) != 0 && (cg->flags & 0x80000) != 0)) {
            if (MdmIsFPOLegal(f) != 0)
                return 0;
        }
        return 1;
    }
    return ((u8)~(u8)f->flags >> 6) & 1;                  // !FPO
}

// 0x10c52040 MdmFixEbxIntrinsics: with ebx used as the frame register, an instruction that defines a virtual
// register assigned to ebx gets a push/pop of ebx around it (via a temp)  [first draft: shape follows Ghidra]
void __fastcall MdmFixEbxIntrinsics(FUNC* f)
{
    TUPLE* t;
    TUPLE* next;
    TUPLE* stop;
    TUPLE* d;

    if (MdmWillUseEbxConservative(f) == 0 || (f->flags2 & 4) == 0)
        return;
    stop = ((BLOCK*)f->fg->g.last)->end;
    t = FIRSTBLK(f)->first->u.h.next;
    while (t != stop) {
        next = t->u.h.next;
        if ((t->u.h.iflags & 1) != 0) {
            for (d = t->u.instr.dst; d != 0; d = d->u.h.next) {
                TUPLE* def = 0;
                TUPLE* use;
                TUPLE* ins;
                int ok;

                if (d->u.h.kind != TK_REG || d->u.reg.reg != &RegSym[R_EBX] || d->u.reg.sym == &RegSym[R_EBX])
                    continue;
                if (t->u.h.kind == TK_CALL) {
                    int i;
                    TUPLE* tmpd = 0;

                    def = t;
                    for (i = 4; i != 0; i--)
                        def = TupFindRegDefBB(def, &RegSym[R_ESP], &tmpd);   // back over the four pushed arguments
                }
                else {
                    if (t->u.h.opcode != 0xfe)
                        continue;
                    def = t;
                }
                if (def == 0)
                    continue;
                {
                    int canMove = 1;
                    TUPLE* un = 0;
                    TUPLE* push = LoMakePushReg(R_EBX, def->u.ins.prev);       // push ebx (opcode 0xba)
                    push->u.h.opcode = 0xba;
                    if (FWvmManagedNative != 0 && Wvm_flag == 0)
                        SSR_COUNT15(Entry) += csize(push);
                    use = TupFindUseSym(t, d->u.reg.sym, &un);
                    if (use->u.instr.dst->u.h.kind == TK_SYM) {
                        SSR* s = *(SSR**)use->u.instr.dst->u.sym.u.sym->base;

                        // sic: with a null s the second half reads address 0x30
                        if (s != 0 || (*((u8*)s + 0x30) == 1 && (*(unsigned*)((char*)s + 0x37) & 0x1c000) == 0xc000))
                            canMove = 0;
                    }
                    if (canMove & ItfMovableInRange(t->u.h.next, use->u.ins.prev, use)) {
                        // move the use directly in front of t
                        TUPLE* p = use->u.ins.prev;
                        if (p != 0)
                            p->u.h.next = use->u.h.next;
                        if (use->u.h.next != 0)
                            use->u.h.next->u.ins.prev = use->u.ins.prev;
                        use->u.h.next = 0;
                        use->u.ins.prev = 0;
                        use->u.h.next = t->u.h.next;
                        t->u.h.next = use;
                        use->u.ins.prev = t;
                        use->u.h.next->u.ins.prev = use;
                        ins = use;
                    }
                    else {
                        SYM* tmp = SymAlloc(3);
                        TUPLE* leaf;
                        unsigned a = 3, lg = 0;
                        tmp->ty = 0x1004;
                        tmp->size = 4;
                        tmp->kind = SK_TMP;
                        tmp->base = tmp;
                        do { lg++; a >>= 1; } while (a != 0);
                        tmp->alignCode = (u8)(lg + 1);
                        leaf = TupAlloc(TK_REG);
                        leaf->u.h.opcode = OPREG;
                        leaf->u.h.type = 0x1004;
                        leaf->u.reg.sym = tmp;
                        if (Globopt_flag != 0 && FWvmSafe == 0) {
                            GrgMarkDummyGlobreg(leaf);
                            leaf->u.reg.reg = (SYM*)GrgNewGlobreg(tmp);
                            leaf->u.leaf.globId = 1;
                        }
                        ins = TupMakeUnary(OP_MOV, 0x1004, leaf, use->u.instr.src, TupInsertAfter, t);
                        TupReplaceSrc(use, use->u.instr.src, leaf);
                    }
                    if ((1 << ins->u.instr.dst->u.h.kind) & TK_SYMREF_MASK)
                        ins->u.instr.dst->u.sym.u.sym->fl6 |= 4;
                    ins = LoMakePopReg(R_EBX, ins);              // pop ebx (opcode 0xb9)
                    ins->u.h.opcode = 0xb9;
                    if (FWvmManagedNative != 0 && Wvm_flag == 0)
                        SSR_COUNT19(Entry) += csize(ins);
                    f->flags |= 0x10000000;
                    TupMakeUnaryNoDst(0x298, 0x1008, TupMakeIntConst(0x1004, 0x219), TupInsertAfter, ins);
                }
            }
        }
        t = next;
    }
}

// 0x10c52360 MdmInitFrameInfo: stack alignment and frame registers
void __fastcall MdmInitFrameInfo(FUNC* f)
{
    int align = FUNC_STKALIGN(f);
    u32 fl2;

    FUNC_EBPADJ(f) = 0;
    if (align <= 4)
        align = 0;
    fl2 = f->flags2;
    if ((fl2 & 0x100) != 0 || (fl2 & 0x80) != 0) {
        if (align <= 8)
            align = 8;
        if ((fl2 & 0x200) != 0 && align <= 0x40)
            align = 0x40;
        FUNC_FRAMEFL(f) |= 1;
    }
    FUNC_STKALIGN(f) = align;
    MdmSetFramePointerRegs(f);
}

// 0x10c523b0 MdmGenFrameInit: ebx / ebp setup for aligned frames; returns the last tuple emitted
__forceinline static TUPLE* MdmPhysRegGFI(int reg, TY ty)
{
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = ty;
    t->u.reg.sym = &RegSym[reg];
    t->u.reg.reg = &RegSym[reg];
    return t;
}
__forceinline static TUPLE* MdmIntConstGFI(TY ty, __int64 value)
{
    TUPLE* t = TupAlloc(TK_ICONST);
    *(unsigned*)&t->u.icon.value = (unsigned)value;
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    *(int*)((char*)&t->u.icon.value + 4) = (int)(value >> 32);
    return t;
}
__forceinline static TUPLE* MdmRegGFI(unsigned opcode, TY ty, SYM* sym, SYM* reg)
{
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.reg.sym = sym;
    t->u.reg.reg = reg;
    return t;
}
__forceinline static TUPLE* MdmEaGFI(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index)
{
    TUPLE* t = TupAlloc(TK_EA);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.mem.sym = sym;
    t->u.mem.disp = disp;
    t->u.mem.base = base;
    t->u.mem.index = index;
    if (((1 << base->u.h.kind) & 0x1ffe) != 0) {
        if ((base->u.leaf.lflags & 0x10) != 0)
            TupCopy(base);
        base->u.leaf.lflags |= 0x10;
    }
    base->u.leaf.lflags |= 0x20;
    return t;
}
__forceinline static TUPLE* MdmEspBinaryGFI(unsigned op, int imm, TUPLE* where)
{
    TUPLE* t = TupMakeBinary(op, 0x1004, MdmPhysRegGFI(R_ESP, 0x1004), MdmPhysRegGFI(R_ESP, 0x1004),
                             MdmIntConstGFI(0x1004, imm), TupInsertAfter, where);
    TupAppendDst(t, MdmRegGFI(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
    return t;
}
TUPLE* __fastcall MdmGenFrameInit(FUNC* f, TUPLE* where)
{
    SSR_FUNC* ent = f->entry;
    int ebpAdj = FUNC_EBPADJ(f);
    int align = ((FUNC_FRAMEFL(f) & 1) == 0) ? 0 : FUNC_STKALIGN(f);
    int pfr = f->paramFrameReg->key;                         // register number of the parameter frame register
    TUPLE* t;

    if ((f->flags2 & 0x20) != 0) {                           // pushfd-style save of the flags
        t = TupMakeUnary(0xad, 0x2004, MdmPhysRegGFI(R_ESP, 0x1004), MdmPhysRegGFI(R_ESP, 0x1004),
                         TupInsertAfter, where);
        TupAppendSrc(t, MdmRegGFI(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
        where = t;
        walk_syms_with_context(WALK_EACH, 1, adjust_params_for_eflags_push);
    }
    if (pfr == R_EBX && (PrologCall < 10 || PrologCall > 0xe)) {      // ebx addresses the parameters (dynamic alignment)
        int bigEh = (f->flags & 0x540000) != 0;
        unsigned secure = ((Module->flags44c >> 1 | f->entry->flags) >> 0xb | Module->flags454) >> 1 & 1;
        int extra = (secure != 0 || bigEh);                  // one more slot for the saved ebp copy

        // push ebx; mov ebx, esp
        if (FWvmManagedNative == 0 || Wvm_flag != 0)
            where = LoMakePushReg(R_EBX, where);
        else
            where = MdmMakePushReg(0, R_EBX, where);
        t = TupMakeUnary(OP_MOV, 0x1004, MdmPhysRegGFI(R_EBX, 0x1004), MdmPhysRegGFI(R_ESP, 0x1004),
                         TupInsertAfter, where);
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(ent) += csize(t);
        // sub esp, 4 (or 8); and esp, -align; add esp, 4
        t = MdmEspBinaryGFI(OP_SUB, extra * 4 + 4, t);
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(ent) += csize(t);
        t = MdmEspBinaryGFI(OP_AND, -align, t);
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(ent) += csize(t);
        t = MdmEspBinaryGFI(OP_ADD, 4, t);
        // push ebp
        if (FWvmManagedNative == 0 || Wvm_flag != 0)
            where = LoMakePushReg(R_EBP, t);
        else
            where = MdmMakePushReg(0, R_EBP, t);
        if (extra) {
            TUPLE* src = TupMakeIndir(OPBASED, 0x1004, 0, 4, MdmPhysRegGFI(R_EBX, 0x1004), 0, 5, 0xff);
            TUPLE* mv = TupMakeUnary(OP_MOV, 0x1004, MdmPhysRegGFI(R_EBP, 0x1004), src, TupInsertAfter, where);
            if (FWvmManagedNative != 0 && Wvm_flag == 0)
                SSR_COUNT15(ent) += csize(mv);
            {
                TUPLE* dst = TupMakeIndir(OPBASED, 0x1004, 0, 4, MdmPhysRegGFI(R_ESP, 0x1004), 0, 5, 0xff);
                where = TupMakeUnary(OP_MOV, 0x1004, dst, MdmPhysRegGFI(R_EBP, 0x1004), TupInsertAfter, mv);
            }
            if (FWvmManagedNative != 0 && Wvm_flag == 0)
                SSR_COUNT15(ent) += csize(where);
        }
    }
    if (PrologCall == 1) {
        TUPLE* esp;
        if (pfr != R_EBX) {                                  // push ebp
            if (FWvmManagedNative == 0 || Wvm_flag != 0)
                where = LoMakePushReg(R_EBP, where);
            else
                where = MdmMakePushReg(0, R_EBP, where);
        }
        esp = MdmPhysRegGFI(R_ESP, 0x1004);
        if (ebpAdj < 1) {                                    // mov ebp, esp
            where = TupMakeUnary(OP_MOV, 0x1004, MdmPhysRegGFI(R_EBP, 0x1004), esp, TupInsertAfter, where);
        }
        else {                                               // lea ebp, [esp - ebpAdj]
            TUPLE* ea = TupMakeEa(OPBASED, 0x1004, 0, -ebpAdj, esp, 0);
            where = TupMakeUnary(OP_LEA, 0x1004, TupMakePhysReg(R_EBP, 0x1004), ea, TupInsertAfter, where);
            f->flags |= 0x80;
        }
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(ent) += csize(where);
    }
    if (align != 0 && pfr == R_EBP) {                        // and esp, -align
        t = MdmEspBinaryGFI(OP_AND, -align, where);
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(ent) += csize(t);
        return t;
    }
    return where;
}

// 0x10c52b50 MdmCanUseNewEhPrologCall
int __fastcall MdmCanUseNewEhPrologCall(FUNC* f)
{
    if (Globopt_flag != 0 && FWvmSafe == 0 && (f->flags & 0x140000) != 0 && Speed == 0 && StackCheck == 0
        && f->entry->frameSize < StackThreshold && ((f->flags & 0x40) == 0 || EbxModified == 0))
        return 1;
    return 0;
}

// 0x10c52bb0 MdmGenProlog: emit the prologue after TK_ENTRY; returns the bytes of frame allocated
unsigned long __fastcall MdmGenProlog(FUNC* f)
{
    SSR_FUNC* ent = f->entry;
    TUPLE* where;
    int viaHelper, helper10to14, notCall1;
    int align, frame, rtcInit, shrink, i, cnt;
    TUPLE* firstSave = 0;           // local_10: the tuple after the GS cookie init (its prev)
    u32 m;

    TupCheckStack = 0;
    TupCheckStack2 = 0;
    TupPrologHelper = 0;
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT15(ent) = 0;
    align = ((FUNC_FRAMEFL(f) & 1) == 0) ? 0 : FUNC_STKALIGN(f);
    notCall1 = (PrologCall != 1);
    if (notCall1 && PrologCall != 5 && PrologCall != 10) {
        viaHelper = 1;
        helper10to14 = (PrologCall - 10U) <= 4;
    }
    else {
        viaHelper = 0;
        helper10to14 = 0;
    }
    for (where = FIRSTBLK(f)->first->u.h.next; where != 0 && where->u.h.kind != TK_ENTRY; where = where->u.h.next)
        ;
    if (where->u.ins.line != 0) {
        LineOffset = where->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    if ((f->flags & 0x400) == 0 && !viaHelper)
        where = MdmGenFrameInit(f, where);
    f->flags ^= ((CalleeUsedEbp << 7) ^ f->flags) & 0x80;
    if ((ent->flags & 0x1000) != 0)
        where = gen_sehentry(where, 1);
    if ((f->flags & 0x540000) != 0)
        where = gen_ehentry(where, 1, align);
    if ((FUNC_FRAMEFL(f) & 1) != 0 && f->paramFrameReg != &RegSym[R_EBP]
        && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0) && !helper10to14) {
        if (FWvmManagedNative == 0 || Wvm_flag != 0)
            where = LoMakePushReg(f->paramFrameReg->key, where);
        else
            where = MdmMakePushReg(0, f->paramFrameReg->key, where);
    }
    if (MDCanonLocalPad != 0 && !viaHelper) {
        where = MkEspBinary(OP_SUB, MDCanonLocalPad, where);
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT15(ent) += csize(where);
    }
    frame = ent->frameSize;
    if (CanonLocalManual != 0) {
        frame -= CanonLocal->size + MDCanonLocalPad;
        if ((FUNC_FRAMEFL(f) & 1) != 0 && f->paramFrameReg != &RegSym[R_EBP]
            && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0))
            frame -= 4;
    }
    if (FUNC_EBPADJ(f) != 0 && ((f->flags & 0x140000) != 0 || (ent->flags & 0x1000) != 0))
        frame -= FUNC_EBPADJ(f);
    if ((f->flags & 0x400) == 0 && align != 0) {
        cnt = 0;
        for (i = 1; i < 9; i++)
            if ((RegAttrib[i] & 3) == 1 && (Callees & (1 << i)) != 0 && RegUsed[i] != 0)
                cnt += 4;
        m = (cnt + frame) & (align - 1);
        if (m != 0) {
            int pad = align - m;
            frame += pad;
            f->frameExtra = pad;
        }
    }
    if (frame != 0 && !viaHelper)
        where = MdmInsertStackAlloc(where, frame);
    rtcInit = (int)where;
    if ((Runtime_checks != 0 || RTC_GZFlag != 0) && Globopt_flag != 0 && FWvmSafe == 0)
        ICE(0x66b);
    if ((RTC_StackVerify == 0 && RTC_GZFlag == 0) || frame == 0)
        rtcInit = 0;
    else
    {
        int top = 0;
        if (CanonLocalManual != 0) {
            top = CanonLocal->size + MDCanonLocalPad;
            if ((FUNC_FRAMEFL(f) & 1) != 0 && f->paramFrameReg != &RegSym[R_EBP]
                && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0))
                top += 4;
        }
        where = RtcMDInsertStackInitialization(f, where, frame, -(top + frame));
    }
    if (notCall1 && (f->entry->flags & 0x1000) != 0)
        where = gen_sehPrologCall(where, frame);
    if (viaHelper && (f->flags & 0x140000) != 0)
        where = gen_ehPrologCall(where, frame + MDCanonLocalPad + (helper10to14 ? 0 : GEH_opt), align);
    else if ((Module->flags44c & 0x20000) != 0 && FUNC_ARRAYPAD(f) != 0) {          // /GS cookie
        if (PrologCall == 4 || PrologCall == 8 || PrologCall == 9 || PrologCall == 0xd || PrologCall == 0xe)
            FUNC_ARRAYPAD(f)->fl32 |= 4;
        else {
            where = MdmEmitGSCookieInit(f, where);
            firstSave = where->u.ins.prev;
        }
    }
    if (fRiscCallees == 0 && !viaHelper) {
        shrink = MdmCanShrinkWrap(f);
        if (rtcInit == 0) {
            if (shrink != 0)
                MscShrinkWrap(f, where);
            where = SaveCallees(f, where, frame);
        }
        else {
            if (shrink != 0)
                MscShrinkWrap(f, where);
            SaveCallees(f, where, frame);
        }
    }
    if (UseOldHandlers == 0) {
        int wvm;
        if (Module == 0)
            wvm = ~(MainMod.flags44c >> 0x11) & 1;
        else {
            wvm = Wvm_flag;
            if ((Module->flags44c & 0x20000) == 0)
                goto tail;
        }
        if (wvm == 0 && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0)) {
            if (!notCall1) {
                TUPLE* found = 0;
                if (f->localFrameReg->key == 5 || firstSave == 0 ||
                    TupFindRegDefBB(where, &RegSym[R_EAX], &found) != firstSave) {
                    // mov eax, [__security_cookie]; (xor with the scope table); xor eax, <frame reg>; push eax
                    TUPLE* mv = TupMakeUnary(OP_MOV, 0x1004, TupMakePhysReg(R_EAX, 0x1004),
                                             TupMakeUserVar(MdmGetGlobalSecurityCookie()), TupInsertAfter, where);
                    TUPLE* x;
                    if ((f->entry->flags & 0x1000) != 0 && firstSave == 0)
                        mv = MdmXorScopeTable(f, mv);
                    x = TupMakeBinary(0x34, 0x1004, TupMakePhysReg(R_EAX, 0x1004), TupMakePhysReg(R_EAX, 0x1004),
                                      TupMakePhysReg(f->localFrameReg->key, 0x1004), TupInsertAfter, mv);
                    TupAppendDst(x, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
                    EHCookieDoubleAlignInsertPushTuple = x;
                    where = LoMakePushReg(R_EAX, x);
                }
                else
                    EHCookieDoubleAlignInsertPushTuple = LoMakePushReg(R_EAX, where);
                where = MdmRegisterEHRecordLate(f, where);
            }
            FUNC_COUNTER54(f)++;
        }
    }
tail:
    if ((f->entry->flags & 0x1000) != 0 && !notCall1)
        gen_sehentry(where, 0);
    if ((f->flags & 0x140000) != 0 && !viaHelper)
        gen_ehentry(where, 0, align);
    return frame;
}

// 0x10c53270 MdmGenEpilog: emit the epilogue before TK_EXIT; `frame` = bytes MdmGenProlog allocated
// [first draft: operands of a few register-only tuples were lost in the decompile; marked "uncertain"]
void __fastcall MdmGenEpilog(FUNC* f, unsigned long frame)
{
    SSR_FUNC* ent = f->entry;
    TUPLE* exit;
    TUPLE* where;
    int viaHelper, ebpAdj, align, pfr, lfr;
    unsigned retBytes;

    DAT_10d07cf4 = 0;
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT19(ent) = 0;
    TupEpilogHelper = 0;
    ebpAdj = FUNC_EBPADJ(f);
    viaHelper = !(PrologCall == 1 || PrologCall == 5 || PrologCall == 10 || ebpAdj != 0);
    align = ((FUNC_FRAMEFL(f) & 1) == 0) ? 0 : FUNC_STKALIGN(f);
    pfr = f->paramFrameReg->key;
    lfr = f->localFrameReg->key;
    if (CanonLocalManual != 0) {
        frame += CanonLocal->size + MDCanonLocalPad;
        if ((FUNC_FRAMEFL(f) & 1) != 0 && f->paramFrameReg != &RegSym[R_EBP]
            && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0))
            frame += 4;
    }
    // the TK_EXIT tuple: walk back from the end of the last block
    exit = ((BLOCK*)f->fg->g.last)->end->u.ins.prev;
    if (exit != 0)
        while (exit->u.h.kind != TK_EXIT && (exit = exit->u.ins.prev) != 0)
            ;
    if (exit->u.ins.line != 0) {
        LineOffset = exit->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    where = exit->u.ins.prev;
    if (RTC_StackVerify != 0 || RTC_Uninit != 0)
        where = RtcEmitFrameDescriptor(f, where);
    if ((f->flags & 0x200) != 0) {                            // forced cookie / alloca: lea esp, [lfr - slot*4 - frame]
        int adj = frame;
        TUPLE* base;
        TUPLE* ea;
        if ((f->flags & 0x140000) == 0 && (f->entry->flags & 0x1000) == 0)
            adj = frame - ebpAdj;
        base = TupMakePhysReg(lfr, 0x1004);
        ea = TupMakeEa(OPBASED, 0x1004, 0, FUNC_COUNTER54(f) * -4 - adj, base, 0);
        where = TupMakeUnary(OP_LEA, 0x1004, TupMakePhysReg(R_ESP, 0x1004), ea, TupInsertAfter, where);
        FUNC_LEAFRAME(f) = frame;                             // FUNC+0x7c
        FUNC_LEATUPLE(f) = where;                             // FUNC+0x78
        if (FWvmManagedNative != 0 && Wvm_flag == 0)
            SSR_COUNT19(ent) += csize(where);
    }
    if ((f->entry->flags & 0x1000) != 0 && !viaHelper)
        where = gen_sehexit(where);
    if ((f->flags & 0x540000) != 0 && !viaHelper)
        where = gen_ehexit(where);
    if (UseOldHandlers == 0) {
        int wvm;
        if (Module == 0)
            wvm = ~(MainMod.flags44c >> 0x11) & 1;
        else {
            wvm = Wvm_flag;
            if ((Module->flags44c & 0x20000) == 0)
                goto afterCookie;
        }
        if (wvm == 0 && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0) && !viaHelper) {
            where = LoMakePopReg(R_ECX, where);               // [uncertain: register] pop the saved cookie
            EHCookieDoubleAlignInsertPopTuple = where;
        }
    }
afterCookie:
    if (fRiscCallees == 0 && !viaHelper)
        where = RestoreCallees(f, where, frame);
    if ((Module->flags44c & 0x20000) != 0 && FUNC_ARRAYPAD(f) != 0) {
        if (PrologCall == 4 || PrologCall == 8 || PrologCall == 9 || PrologCall == 0xd || PrologCall == 0xe) {
            if ((PrologCall - 10U) < 5) {
                TUPLE* mv = TupMakeUnary(OP_MOV, 0x1004, TupMakePhysReg(R_ECX, 0x1004),
                                         TupMakeUserVar((SSR*)FUNC_ARRAYPAD(f)), TupInsertAfter, where);
                mv->u.instr.dst->u.leaf.lflags |= 0x40;
                TupVolatilize(mv, 1);
                where = mv;
            }
        }
        else
            where = MdmGenerateGSCookieCheck(f, where);
    }
    if ((RTC_StackVerify != 0 || RTC_GZFlag != 0) && (FUNC_FRAMEFL(f) & 1) == 0)
        where = RtcMDAddChkEsp(f, where, frame);
    if (viaHelper)
        where = gen_ehEpilogCall(where);
    if ((f->flags & 0x400) == 0) {
        if (viaHelper)
            goto popPath;
        if (ebpAdj > 0)
            where = MkEspBinary(OP_ADD, ebpAdj, where);
        if (frame != 0 || align != 0) {
            if (Speed == 0 && align == 0) {
                where = MkEspBinary(OP_ADD, frame, where);                       // [uncertain: /Os add esp, frame]
                goto retPath;
            }
            if (pfr == R_EBX) {                                                  // restore ebx-addressed frame
                where = TupMakeUnary(OP_MOV, 0x1004, TupMakePhysReg(R_ESP, 0x1004), TupMakePhysReg(R_EBP, 0x1004),
                                     TupInsertAfter, where);                     // [uncertain]
                where = LoMakePopReg(R_EBP, where);
            }
            where = TupMakeUnary(OP_MOV, 0x1004, TupMakePhysReg(R_ESP, 0x1004), TupMakePhysReg(R_EBP, 0x1004),
                                 TupInsertAfter, where);                         // mov esp, ebp
        }
        else
            goto retPath;
    }
    else {
        if (!viaHelper) {
            if (PrologCall == 5 || PrologCall == 10) {
                // lea/op 0xa7: esp = ebp + ... (the leave-like form used by the helper prologs)
                TupAppendDst(where = TupMakeBinary(0xa7, 0x1004, TupMakePhysReg(R_ESP, 0x1004),
                                                   TupMakePhysReg(R_EBP, 0x1004), TupMakeIntConst(0x1004, 0),
                                                   TupInsertAfter, where),
                             TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
            }
            else if (frame != 0)
                where = MkEspBinary(OP_ADD, frame, where);
            goto retPath;
        }
popPath:
        if (ebpAdj < 1)
            goto retPath;
        where = MkEspBinary(OP_ADD, ebpAdj - 4, where);
    }
    where = LoMakePopReg(R_EBP, where);                                         // pop ebp
retPath:
    retBytes = ((ent->flags & 0x1c) == 0) ? 0 : SSR_FIELD(ent, 0x44, u32);                   // callee-popped bytes (SSR+0x44)
    if ((retBytes & 0xffff) != retBytes) {                                       // ret n > 64K: pop the return address,
        LoMakePopReg(R_ECX, where);                                              // adjust esp and push it back
        {
            TUPLE* t = TupMakeBinary(OP_ADD, 0x1004, TupMakePhysReg(R_ESP, 0x1004), TupMakePhysReg(R_ESP, 0x1004),
                                     TupMakeIntConst(0x1004, (int)retBytes), TupInsertAfter, where);
            TupAppendDst(t, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
            DAT_10d07cf4 = t;
            where = LoMakePushReg(R_ECX, t);
        }
        retBytes = 0;
    }
    if ((f->flags2 & 0x20) != 0) {                                               // popfd
        where = TupMakeUnary(OP_POP, 0x2004, TupMakePhysReg(R_ESP + 0x0, 0x1004) /* [uncertain: popf dst] */,
                             TupMakePhysReg(R_ESP, 0x1004), TupInsertAfter, where);
        TupAppendDst(where, TupMakePhysReg(R_ESP, 0x1004));
    }
    where = TupMakeReturn(0x1bd, 0x1004, TupMakeIntConst(0x1004, retBytes), TupMakeIntConst(0x1004, retBytes),
                          TupInsertAfter, where);                                // [uncertain: dst/src of ret]
    TupAppendDst(where, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT19(ent) += csize(where);
    if (PogoMasterFlag == 1)
        PogoMdGenExit(f, where);
}

// 0x10c53b80 MdmInstrFaultsIfNot16ByteAligned: does this instruction fault on an unaligned 16-byte operand?
int __fastcall MdmInstrFaultsIfNot16ByteAligned(TUPLE* t)
{
    unsigned op = t->u.h.opcode;

    if (op == OPASM) {                                       // 0x2ce: any member faults
        TUPLE* m;
        for (m = t->u.tl.list; m != 0; m = m->u.h.next)
            if (MdmInstrFaultsIfNot16ByteAligned(m) != 0)
                return 1;
        return 0;
    }
    if (op == OPINTRINSIC) {                                 // 0x2cc
        unsigned intrin = t->u.intrin.intrin;
        int m64 = TY_CLASS(t->u.h.type) == TYC_M64;
        u32 attr;
        if (MdmOpcodeFaultsIfNot16ByteAligned(IntrinOpcodeTab[intrin].opcode, m64) != 0)
            return 1;
        attr = Intrin_attrs[intrin].flags;
        if ((attr & 0xb) != 0 || (attr & 0x1100000) != 0)
            return 1;
        return 0;
    }
    return MdmOpcodeFaultsIfNot16ByteAligned(op, TY_CLASS(t->u.h.type) == TYC_M64);
}

// 0x10c53c20 MdmOpcodeFaultsIfNot16ByteAligned: x86 opcode numbers (c2's own table) of the aligned SSE forms;
// `m64` = the operand is 64-bit (MMX), for which the "movq-like" opcodes do not need alignment
int __fastcall MdmOpcodeFaultsIfNot16ByteAligned(unsigned long opcode, int m64)
{
    if (opcode <= 0x210) {
        if (opcode >= 0x1fe) {
            if (m64 == 0)
                return 1;
            goto done;
        }
        switch (opcode) {
        case 0xe8: case 0xec: case 0xed: case 0xf0: case 0xf1: case 0xf2: case 0x128: case 0x129: case 0x12a:
        case 0x12b: case 0x12c: case 0x12d: case 0x12f: case 0x134: case 0x141: case 0x142: case 0x143:
        case 0x18e: case 0x18f: case 0x190: case 0x191: case 0x194: case 0x195:
            if (m64 == 0)
                return 1;
            break;
        case 0x10d: case 0x10e: case 0x11f: case 0x135: case 0x13e: case 0x13f: case 0x140: case 0x163:
        case 0x164: case 0x17f: case 0x186: case 0x18d: case 0x19a: case 0x19b: case 0x19c:
            return 1;
        default:
            break;
        }
    }
    else {
        switch (opcode) {
        case 0x213: case 0x214: case 0x215: case 0x216: case 0x217: case 0x218: case 0x219: case 0x21a:
        case 0x21b: case 0x21c: case 0x21d: case 0x21e: case 0x21f: case 0x220: case 0x221: case 0x262:
        case 0x263:
            if (m64 == 0)
                return 1;
            break;
        case 0x222: case 0x224: case 0x226: case 0x228: case 0x22a: case 0x22c: case 0x22d: case 0x22e:
        case 0x230: case 0x232: case 0x234: case 0x235: case 0x236: case 0x248: case 0x24a: case 0x24b:
        case 0x24c: case 0x25a: case 0x25c: case 0x25e: case 0x260: case 0x264: case 0x266:
            return 1;
        default:
            break;
        }
    }
done:
    return 0;
}

// 0x10c53da0 MdmFixupXMMAlignment: raise the alignment of stack temporaries used by 16-byte aligned SSE ops
void __fastcall MdmFixupXMMAlignment(FUNC* f)
{
    TUPLE* t;
    char onDst;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        TUPLE* l;

        if (MdmInstrFaultsIfNot16ByteAligned(t) == 0)
            continue;
        onDst = 0;
        l = t->u.instr.src;
        for (;;) {
            if (l == 0) {
                if (onDst++)
                    break;
                l = t->u.instr.dst;
                if (l == 0)
                    break;
            }
            if (((1 << l->u.h.kind) & TK_SYMREF_MASK) != 0 && l->u.sym.u.sym->base->ssr == 0
                && (l->u.sym.u.sym->fl7 & 0x10) == 0) {
                SYM* s;
                l->u.sym.u.sym->base->alignCode = (u8)(log2(0x10) + 1);
                for (s = l->u.sym.u.sym->base; s != 0; s = s->equivNext) {
                    unsigned off;
                    int lg = 0;
                    s->fl7 |= 0x10;
                    off = (unsigned)(s->offset - s->base->offset) | 0x10;
                    off = ~(off - 1) & off;                      // lowest set bit
                    while ((off >>= 1) != 0)
                        lg++;
                    s->alignCode = (u8)(lg + 1);
                }
                f->flags |= 0x20000000;
            }
            l = l->u.h.next;
        }
    }
}

// 0x10c53e80 MdmInsertEntryExit: decide frame style, then emit prolog and epilog
void __fastcall MdmInsertEntryExit(FUNC* f)
{
    SSR_FUNC* ent = f->entry;
    int needFrame = 0;
    unsigned fl2;
    int frame;

    if ((ent->flags & 0x400) != 0)
        return;
    fl2 = f->flags2;
    if (((fl2 & 0x100) != 0 || (fl2 & 0x80) != 0) && ent->frameSize == 0
        && (ent->cg == 0 || (ent->cg->flags & 0x80000) == 0)) {
        FUNC_FRAMEFL(f) &= 0xfe;
        f->flags2 = fl2 & 0xfffffe7f;
        f->flags |= 0x40;
        FUNC_STKALIGN(f) = 0;
    }
    if ((FUNC_FRAMEFL(f) & 1) != 0 && FUNC_STKALIGN(f) <= 4 && ent->frameSize != 0)
        ICE(0x938);
    MdmSetFramePointerRegs(f);
    if (Globopt_flag == 0 || FWvmSafe != 0
        || ((((f->flags & 0x40) == 0 || (FUNC_FRAMEFL(f) & 1) != 0)
             && ((ent->frameSize != 0 || (f->flags & 0x200) != 0 || (f->flags2 & 0x30) != 0
                  || (*(volatile u32*)&f->flags & 0x100) != 0 || (f->entry->cg != 0 && (f->entry->cg->flags & 0x80000) != 0))
                 || (SSR_FIELD(ent, 0x44, int) != 0 && MdmTrackEBP(FIRSTBLK(f)->first) != 0)))
            || (PogoFlag == 1 && PogoNeedPathProfile(f) != 0)))
        needFrame = 1;
    f->flags ^= (((unsigned)!needFrame << 10) ^ f->flags) & 0x400;
    PrologCall = MdmDeterminePrologCall(f);
    EHCookieDoubleAlignInsertPushTuple = 0;
    EHCookieDoubleAlignInsertPopTuple = 0;
    frame = MdmGenProlog(f);
    MdmGenEpilog(f, frame);
    if ((FUNC_FRAMEFL(f) & 1) != 0
        && ((f->flags & 0x100000) != 0 || ((f->entry->flags & 0x1000) != 0 && f->paramFrameReg != &RegSym[R_EBP])))
        EhgAddEHAlignCode(f);
    if (PogoFlag == 2 && MdmCanShrinkWrap(f) != 0)
        PogoMdOptSuperBlock(f);
    if ((f->flags & 0x10) != 0)
        MdmWrnAssembly(f);
    if ((FUNC_FRAMEFL(f) & 1) == 0 && f->entry->cg != 0 && (f->entry->cg->flags & 0x200000) != 0)
        MdmFixFrameAlignment(f);
    f->entry->frameSize = ((3U - Alloc_local) & 0xfffffffc) + f->frameExtra;
}

// Helper of MdmFixFrameAlignment (the original had it inline, twice): widen the frame allocation by `rem` bytes,
// in the prolog (the sub-esp immediate, or a new `push ecx`) and in the epilog (the add-esp immediate, or `pop ecx`)
static void FrameAlignPad(unsigned rem, TUPLE* allocImm, TUPLE* pushPt, TUPLE* addImm, int leaveForm, TUPLE* leaTup,
                          int pops, TUPLE* popPt)
{
    TUPLE* t;

    if (allocImm == 0) {                                     // no sub esp: insert push ecx
        t = TupMakeUnary(OP_PUSH, 0x1004, TupMakePhysReg(R_ESP, 0x1004), TupMakePhysReg(R_ECX, 0x1004),
                         TupInsertBefore, pushPt);
        TupAppendSrc(t, TupMakePhysReg(R_ESP, 0x1004));
    }
    else
        allocImm->u.icon.value += (int)rem;
    if (addImm == 0) {
        if (!leaveForm && (leaTup == 0 || pops != 0)) {      // no add esp: pop ecx
            t = TupMakeUnary(OP_POP, 0x1004, TupMakePhysReg(R_ECX, 0x1004), TupMakePhysReg(R_ESP, 0x1004),
                             TupInsertAfter, popPt);
            TupAppendDst(t, TupMakePhysReg(R_ESP, 0x1004));
        }
    }
    else
        addImm->u.icon.value += (int)rem;
    if (leaTup != 0 && (pops != 0 || leaveForm))
        leaTup->u.mem.disp -= (int)rem;                      // lea esp, [ebp - N]
}

// 0x10c54070 MdmFixFrameAlignment: re-pad the frame so that esp is aligned at calls (double-aligned frames)
void __fastcall MdmFixFrameAlignment(FUNC* f)
{
    unsigned align = FUNC_STKALIGN(f);
    unsigned cur;                         // esp offset (local_10)
    unsigned lvl0 = 0xffffffff;           // esp offset right after the frame allocation
    unsigned padApplied = 0;              // local_8
    unsigned nPushes = 0;                 // local_c
    short pops = 0;                       // sVar13
    TUPLE* allocImm = 0;                  // local_24: immediate of the sub esp / mov eax,size
    TUPLE* pushPt = 0;                    // local_1c: where an extra push goes
    TUPLE* popPt = 0;                     // local_2c: where an extra pop goes
    TUPLE* addImm = 0;                    // local_18: immediate of the epilog add esp
    TUPLE* leaTup = 0;                    // local_14: epilog lea esp, [ebp-N]
    int leaveForm = 0;                    // bVar4
    TUPLE* t;
    unsigned rem;

    if (FuHasDoubles == 0) {
        if ((f->flags & 0x800) == 0 || f->entry->cg == 0 || (f->entry->cg->flags & 0x100000) == 0)
            return;
    }
    if (UseOldHandlers == 0) {
        int wvm;
        if (Module == 0)
            wvm = ~(MainMod.flags44c >> 0x11) & 1;
        else {
            wvm = Wvm_flag;
            if ((Module->flags44c & 0x20000) == 0)
                goto scan;
        }
        if (wvm == 0 && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0)) {
            pops = 1;
            nPushes = 1;
        }
    }
scan:
    cur = SSR_FIELD(f->entry, 0x44, int) + 4;
    LineOffset = 0;
    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        unsigned next = cur;

        if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == OPPROLOGEND) {
            if (lvl0 == 0xffffffff)
                lvl0 = cur;
            if (pushPt != 0)
                break;
            if (UseOldHandlers == 0) {
                int wvm;
                if (Module == 0)
                    wvm = ~(MainMod.flags44c >> 0x11) & 1;
                else {
                    wvm = Wvm_flag;
                    if ((Module->flags44c & 0x20000) == 0)
                        goto setPush;
                }
                if (wvm == 0 && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0)
                    && (pushPt = EHCookieDoubleAlignInsertPushTuple) != 0)
                    break;
            }
setPush:
            pushPt = t;
            break;
        }
        if ((t->u.h.iflags & 1) != 0) {
            switch (t->u.h.opcode) {
            case OP_MOV: {
                TUPLE* src = t->u.instr.src;
                TUPLE* dst = t->u.instr.dst;
                allocImm = src;
                if (src->u.h.kind == TK_ICONST && dst->u.h.kind == TK_REG && dst->u.reg.reg == &RegSym[R_EAX]) {
                    TUPLE* use = 0;
                    use = TupFindRegUseBB(t, &RegSym[R_EAX], &use);
                    if (use == TupCheckStack || use == TupCheckStack2) {
                        int imm = (int)src->u.icon.value;
                        if (lvl0 == 0xffffffff) {
                            next = cur + imm;
                            lvl0 = cur;
                        }
                        else
                            next = cur + imm;
                    }
                }
                else if (src->u.h.kind == TK_REG && src->u.reg.reg == &RegSym[R_ESP]
                         && dst->u.h.kind == TK_REG && dst->u.reg.reg == &RegSym[R_EBP])
                    lvl0 = cur;
                break;
            }
            case OP_POP: case 0xab:
                next = cur - 4;
                break;
            case 0xe:                                        // call
                if (t == TupPrologHelper) {
                    next = cur + MdmGetHelperStackLevelAdjustment(t);
                    if (PrologCall != 5 && PrologCall != 10) {
                        nPushes = FUNC_COUNTER54(f) & 0xffff;
                        allocImm = t->u.ins.prev->u.ins.prev->u.instr.src;
                    }
                }
                break;
            case OP_LEA:
                if (TupFindReg(t->u.instr.dst, &RegSym[R_EBP]) != 0)
                    lvl0 = cur;
                break;
            case 0x2e:                                       // and esp, -align
                if (t->u.instr.dst->u.h.kind == TK_REG && t->u.instr.dst->u.reg.reg == &RegSym[R_ESP]) {
                    next = cur & (unsigned)t->u.instr.src->u.icon.value;
                    lvl0 = next;
                }
                break;
            case OP_SUB:
                if (t->u.instr.dst->u.h.kind == TK_REG && t->u.instr.dst->u.reg.reg == &RegSym[R_ESP]) {
                    allocImm = t->u.instr.src->u.h.next;
                    if (lvl0 == 0xffffffff)
                        lvl0 = cur;
                    next = cur + (int)allocImm->u.icon.value;
                }
                break;
            case 0xba:                                       // push of a callee register
                if (pushPt == 0)
                    pushPt = t;
                nPushes++;
                /* fall through */
            case OP_PUSH: case 0xad:
                next = cur + 4;
                break;
            }
        }
        cur = next;
    }
    // the epilog, backwards from the end of the last block
    for (t = ((BLOCK*)f->fg->g.last)->end; t != 0; t = t->u.ins.prev) {
        int op;

        if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == OPEPILOGSTART) {
            if (popPt != 0)
                break;
            if (UseOldHandlers == 0) {
                int wvm;
                if (Module == 0)
                    wvm = ~(MainMod.flags44c >> 0x11) & 1;
                else {
                    wvm = Wvm_flag;
                    if ((Module->flags44c & 0x20000) == 0)
                        goto setPop;
                }
                if (wvm == 0 && ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0)
                    && (popPt = EHCookieDoubleAlignInsertPopTuple) != 0)
                    break;
            }
setPop:
            popPt = t;
            break;
        }
        if ((t->u.h.iflags & 1) == 0 || t->u.h.opcode == 0xbb)
            continue;
        if (t->u.h.kind == TK_BRANCH) {
            if (popPt == 0)
                popPt = t;
            break;
        }
        op = (int)t->u.h.opcode;
        if (op - 1U >= 0xb9)
            continue;
        switch (op) {
        case OP_MOV:                                         // mov esp, <param frame reg>
            if (t->u.instr.dst->u.h.kind == TK_REG && t->u.instr.dst->u.reg.reg == &RegSym[R_ESP]
                && t->u.instr.src->u.h.kind == TK_REG && t->u.instr.src->u.reg.reg == f->paramFrameReg)
                leaveForm = 1;
            break;
        case 0xe:
            if (t == TupEpilogHelper) {
                pops = (short)FUNC_COUNTER54(f);
                leaveForm = 1;
            }
            break;
        case OP_LEA:
            if (t->u.instr.dst->u.h.kind == TK_REG && t->u.instr.dst->u.reg.reg == &RegSym[R_ESP])
                leaTup = t->u.instr.src;
            break;
        case OP_ADD:
            if (t->u.instr.dst->u.h.kind == TK_REG && t->u.instr.dst->u.reg.reg == &RegSym[R_ESP]
                && t != (TUPLE*)DAT_10d07cf4)
                addImm = t->u.instr.src->u.h.next;
            break;
        case 0xa7:
            leaveForm = 1;
            break;
        case 0xb9:                                           // pop of a callee register
            if (popPt == 0)
                popPt = t;
            pops++;
            break;
        }
    }
    if (FuHasDoubles != 0 && (rem = (align - 1) & lvl0) != 0) {
        f->frameExtra += rem;
        FrameAlignPad(rem, allocImm, pushPt, addImm, leaveForm, leaTup, pops, popPt);
        cur += rem;
        padApplied = rem;
    }
    rem = (align - 1) & cur;
    if (rem != 0) {
        f->frameExtra += rem;
        FrameAlignPad(rem, allocImm, pushPt, addImm, leaveForm, leaTup, pops, popPt);
    }
    if (padApplied != 0) {                                   // slide negative frame offsets down by the pad
        SYMPOOL* pool;
        for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
            SYM* s;
            for (s = pool->slot; s < pool->bump; s++) {
                if (s->kind == SK_FREE || s->base != s || s->kind == SK_PARAM)
                    continue;
                if (s->kind == SK_AUTO) {
                    SSR* ssr = s->ssr;
                    int off = ssr->offset;
                    if (ssr != CanonLocal
                        && ((PrologCall != 4 && PrologCall != 8 && PrologCall != 9 && PrologCall != 0xd
                             && PrologCall != 0xe) || ssr != (SSR*)FUNC_ARRAYPAD(f))) {
                        if (off < 0)
                            off -= padApplied;
                        ssr->offset = off;
                    }
                }
                else if (s->kind == SK_TMP) {
                    int off = s->u28.frameOff;
                    if (off < 0)
                        off -= padApplied;
                    s->u28.frameOff = off;
                }
            }
        }
        StkUpdateOverlayOffsets((int)f, padApplied);
    }
}

// 0x10c54d10 MdmAlignCallParams: find the outermost call that consumes this call's result, then align its tree
void __fastcall MdmAlignCallParams(TUPLE* call)
{
    TUPLE* l = call->u.instr.dst;
    TUPLE* use;

    while (l != 0 && ((1 << l->u.h.kind) & TK_SYMREF_MASK) != 0 && l->u.sym.u.sym->def != 0) {
        SYM* sym = call->u.instr.dst->u.sym.u.sym;
        call = TupFindUseSym(call, sym, &use);
        if (call->u.h.kind == TK_CALL)
            return;
        l = call->u.instr.dst;
    }
    MdmAlignCallTree(call, 0);
}

// 0x10c54d70 MdmAlignCallTree: pad esp before a call (and its argument subtree) to a function that needs 16-byte alignment
void __fastcall MdmAlignCallTree(TUPLE* call, int level)
{
    SSR_FUNC* fe = (SSR_FUNC*)TupGetFeSym(call->u.instr.src);
    unsigned rem;

    if (fe != 0 && fe->cls == 4 && (fe->attr & 0x4000) != 0 && fe->cg != 0 && (fe->cg->flags & 0x200000) != 0
        && (rem = (FUNC_STKALIGN(Function) - 1U) & level) != 0) {
        MdmAlignCall(call, rem);
        level += rem;
    }
    MdmAlignWalkParams(call->u.instr.src->u.h.next, call, level);
}

// 0x10c54de0 MdmAlignWalkParams: walk the argument list right to left, accumulating the stack bytes pushed
int __fastcall MdmAlignWalkParams(TUPLE* p, TUPLE* call, int level)
{
    TUPLE* def;

    if (p == 0)
        return level;
    level = MdmAlignWalkParams(p->u.h.next, call, level);
    if (((1 << p->u.h.kind) & TK_SYMREF_MASK) != 0 && (def = p->u.sym.u.sym->def) != 0
        && (def->u.h.opcode == OPARG || def->u.h.opcode == OPMBARG)) {
        TUPLE* q;
        int regPassed = 0;
        long long regs;
        ((long*)&regs)[1] = 0;

        MdmAlignNestedCall(def, level);
        q = call->u.instr.src->u.h.next;
        if (q == 0)
            return level;
        while (q != 0) {
            regPassed = MdmAlloRegParams(0, ((long*)&regs) + 1, q, call, (int)call->u.call.callflags, 0);
            if (q == p)
                break;
            q = q->u.h.next;
            if (q == 0)
                return level;
        }
        if (regPassed == 0)
            level += (TY_SIZE(def->u.h.type) + 3) & ~3;
    }
    return level;
}

// 0x10c54ea0 MdmAlignCall: pad `pad` bytes of stack around `call` (sub esp before, add esp after); a fresh temp ties them
void __fastcall MdmAlignCall(TUPLE* call, int pad)
{
    TUPLE* esp = TupMakePhysReg(R_ESP, 0x1004);
    TUPLE* imm = TupMakeIntConst(0x1004, pad);
    TUPLE* sub;
    SYM* tmp;
    TUPLE* leaf;
    unsigned a = 3;
    int lg = 0;

    sub = TupMakeBinary(OP_SUB, 0x1004, esp, esp, imm, TupInsertBefore, SduTreeTop(call)->u.h.next);
    TupMakeBinary(OP_ADD, 0x1004, esp, esp, imm, TupInsertAfter, call);      // the same leaves are used twice
    tmp = SymAlloc(SK_TMP);
    tmp->ty = 0x1004;
    tmp->size = 4;
    tmp->kind = SK_TMP;
    tmp->base = tmp;
    do { lg++; a >>= 1; } while (a != 0);
    tmp->alignCode = (u8)(lg + 1);
    leaf = TupMakeReg(OPREG, 0x1004, tmp, tmp);
    TupAppendDst(sub, leaf);
    leaf->u.reg.sym->def = sub;
    TupAppendSrc(call, leaf);
}

// 0x10c54fa0 MdmAlignNestedCall: find the calls nested in an argument's definition
void __fastcall MdmAlignNestedCall(TUPLE* t, int level)
{
    TUPLE* l;

    if (t->u.h.kind != TK_CALL) {
        for (l = t->u.instr.src; l != 0; l = l->u.h.next)
            if (((1 << l->u.h.kind) & TK_SYMREF_MASK) != 0 && l->u.sym.u.sym->def != 0)
                MdmAlignNestedCall(l->u.sym.u.sym->def, level);
        return;
    }
    MdmAlignCallTree(t, level);
}

// 0x10c54fe0 MdmCanShrinkWrap
int __fastcall MdmCanShrinkWrap(FUNC* f)
{
    if ((FWvmManagedNative != 0 && Wvm_flag == 0) || Globopt_flag == 0 || FWvmSafe != 0 || FUNC_STKALIGN(f) > 0
        || (f->entry->flags & 0x1000) != 0 || (f->flags2 & 0x30000) != 0 || (f->flags & 0x100300) != 0
        || (f->entry->flags & 0x400) != 0 || (f->flags2 & 0x1000000) != 0)
        return 0;
    if (UseOldHandlers == 0) {
        if (Module != 0) {
            if ((Module->flags44c & 0x20000) == 0)
                return 1;
            if (Wvm_flag != 0)
                return 1;
        }
        else {
            if ((~((unsigned)MainMod.flags44c >> 0x11) & 1) != 0)
                return 1;
        }
        if ((f->flags & 0x40000) != 0)
            return 0;
    }
    return 1;
}

// 0x10c550b0 MdmGenerateGSCookieCheck: ecx = [pad] ^ frame reg; call __security_check_cookie
TUPLE* __fastcall MdmGenerateGSCookieCheck(FUNC* f, TUPLE* where)
{
    SYM* pad = SymMakeUserVar((SSR*)FUNC_ARRAYPAD(f));
    TUPLE* mov;
    TUPLE* x;
    TUPLE* call;
    TUPLE* target;
    SSR* lib;

    mov = TupMakeUnary(OP_MOV, 0x1004, TupMakePhysReg(R_ECX, 0x1004),
                       TupMakeSym(SymExtractOpcode[pad->kind], pad->ty, pad), TupInsertAfter, where);
    mov->u.instr.src->u.leaf.lflags |= 0x40;
    TupVolatilize(mov, 1);
    x = TupMakeBinary(0x34, 0x1004, TupMakePhysReg(R_ECX, 0x1004), TupMakePhysReg(R_ECX, 0x1004),
                      TupMakePhysReg(f->localFrameReg->key, 0x1004), TupInsertAfter, mov);
    TupAppendDst(x, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
    lib = libentry("@__security_check_cookie@4", 0, 0);
    target = TupMakeCodeAddr(OPEXTERNAL, lib);
    call = TupAlloc(TK_CALL);                                // built by hand (not TupMakeCall): the call has no dst
    call->u.h.iflags |= 1;
    call->u.h.opcode = 0xe;
    call->u.h.type = 0x8000;
    call->u.call.callflags = 4;
    if (((1 << target->u.h.kind) & TK_LEAF_MASK) != 0) {
        if ((target->u.leaf.lflags & 0x10) != 0)
            target = TupCopy(target);
        target->u.leaf.lflags |= 0x10;
    }
    call->u.instr.src = target;
    TupAppendSrcInstrMemRefRegs(call);
    call->u.h.next = x->u.h.next;
    x->u.h.next = call;
    call->u.ins.prev = x;
    call->u.h.next->u.ins.prev = call;
    call->u.ins.line = (u16)LineOffset;
    TupAppendDst(call, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
    TupAppendSrc(call, TupMakePhysReg(R_ECX, 0x1004));
    return call;
}

// 0x10c552d0 MdmEmitGSCookieInit: eax = __security_cookie ^ frame reg; [pad] = eax
TUPLE* __fastcall MdmEmitGSCookieInit(FUNC* f, TUPLE* where)
{
    SYM* cookie;
    SYM* pad;
    TUPLE* mov;
    TUPLE* x;

    if (MdmGenProlog_SecurityCookie == 0) {
        MdmGenProlog_SecurityCookie = newnametab(Symtab0, 2, 4, 2, 4, 2, 0, 0);
        MdmGenProlog_SecurityCookie->name = "___security_cookie";
    }
    cookie = SymMakeUserVar(MdmGenProlog_SecurityCookie);
    mov = TupMakeUnary(OP_MOV, 0x1004, TupMakePhysReg(R_EAX, 0x1004),
                       TupMakeSym(SymExtractOpcode[cookie->kind], cookie->ty, cookie), TupInsertAfter, where);
    if (EhCookieEnabled() && (f->entry->flags & 0x1000) != 0)
        MdmXorScopeTable(f, mov);
    x = TupMakeBinary(0x34, 0x1004, TupMakePhysReg(R_EAX, 0x1004), TupMakePhysReg(R_EAX, 0x1004),
                      TupMakePhysReg(f->localFrameReg->key, 0x1004), TupInsertAfter, mov);
    TupAppendDst(x, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
    pad = SymMakeUserVar((SSR*)FUNC_ARRAYPAD(f));
    mov = TupMakeUnary(OP_MOV, 0x1004, TupMakeSym(SymExtractOpcode[pad->kind], pad->ty, pad),
                       TupMakePhysReg(R_EAX, 0x1004), TupInsertAfter, x);
    mov->u.instr.dst->u.leaf.lflags |= 0x40;
    TupVolatilize(mov, 1);
    return mov;
}

// 0x10c554f0 MdmMakePushReg: push <reg>, tagged as a callee save (opcode 0xba) and counted for the managed code size
TUPLE* __fastcall MdmMakePushReg(FUNC* f, int reg, TUPLE* where)
{
    TUPLE* t = LoMakePushReg(reg, where);

    t->u.h.opcode = 0xba;
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT15(Entry) += csize(t);
    return t;
}

// 0x10c55530 MdmMakePopReg: pop <reg> (opcode 0xb9)
__declspec(noinline) TUPLE* __fastcall MdmMakePopReg(FUNC* f, int reg, TUPLE* where)
{
    TUPLE* t = LoMakePopReg(reg, where);

    t->u.h.opcode = 0xb9;
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT19(Entry) += csize(t);
    return t;
}

// 0x10c55570 SaveCalleesManaged: managed code saves edi, esi, ebx, ebp in that order
TUPLE* __fastcall SaveCalleesManaged(FUNC* f, TUPLE* where, unsigned int skip)
{
    if (CalleeUsedEdi != 0 && (skip & 0x100) == 0) {
        where = MdmMakePushReg(0, R_EDI, where);
        FUNC_COUNTER54(Function)++;
    }
    if (CalleeUsedEsi != 0 && (skip & 0x80) == 0) {
        where = MdmMakePushReg(0, R_ESI, where);
        FUNC_COUNTER54(Function)++;
    }
    if (CalleeUsedEbx != 0 && (skip & 0x10) == 0) {
        where = MdmMakePushReg(0, R_EBX, where);
        FUNC_COUNTER54(Function)++;
    }
    if (CalleeUsedEbp != 0 && (skip & 0x40) == 0) {
        where = MdmMakePushReg(0, R_EBP, where);
        FUNC_COUNTER54(Function)++;
    }
    return where;
}

// 0x10c55600 RestoreCalleesManaged: the reverse order
TUPLE* __fastcall RestoreCalleesManaged(FUNC* f, TUPLE* where, unsigned long skip)
{
    if (CalleeUsedEbp != 0 && (skip & 0x40) == 0)
        where = MdmMakePopReg(0, R_EBP, where);
    if (CalleeUsedEbx != 0 && (skip & 0x10) == 0)
        where = MdmMakePopReg(0, R_EBX, where);
    if (CalleeUsedEsi != 0 && (skip & 0x80) == 0)
        where = MdmMakePopReg(0, R_ESI, where);
    if (CalleeUsedEdi != 0 && (skip & 0x100) == 0)
        where = MdmMakePopReg(0, R_EDI, where);
    return where;
}

// 0x10c55660 SaveCallees: save the used callee-saved registers (those not in `skip`)
TUPLE* __fastcall SaveCallees(FUNC* f, TUPLE* where, unsigned int skip)
{
    int r, ehc;

    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        return SaveCalleesManaged(f, where, skip);
    for (r = 1; r <= 8; r++) {
        if ((RegAttrib[r] & 3) == 1 && RegUsed[r] != 0 && (skip & (1 << r)) == 0) {
            if (r == 4 && f->paramFrameReg == &RegSym[R_EBX]) {
                if (UseOldHandlers != 0)
                    ehc = 0;
                else
                    ehc = Module != 0 ? (Module->flags44c & 0x20000) != 0 && Wvm_flag == 0
                                      : (((unsigned)MainMod.flags44c >> 17) & 1) != 0;
            }
            else {
                ehc = 0;
            }
            if (ehc)
                continue;                                    // ebx is already pushed as the frame register
            where = MdmGenRegSave(f, r, where);
        }
    }
    return where;
}

// 0x10c55720 RestoreCallees
TUPLE* __fastcall RestoreCallees(FUNC* f, TUPLE* where, unsigned long skip)
{
    int r, ehc;

    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        return RestoreCalleesManaged(f, where, skip);
    for (r = 8; r >= 1; r--) {
        if ((RegAttrib[r] & 3) == 1 && RegUsed[r] != 0 && (skip & (1 << r)) == 0) {
            if (r == 4 && f->paramFrameReg == &RegSym[R_EBX]) {
                if (UseOldHandlers != 0)
                    ehc = 0;
                else
                    ehc = Module != 0 ? (Module->flags44c & 0x20000) != 0 && Wvm_flag == 0
                                      : (((unsigned)MainMod.flags44c >> 17) & 1) != 0;
            } else {
                ehc = 0;
            }
            if (ehc)
                continue;
            where = MdmGenRegRestore(0, r, where);
        }
    }
    return where;
}

// 0x10c557e0 MdmGenRegSave: push <reg>, or (RISC-style callee saves) copy it to a fresh temp
TUPLE* __fastcall MdmGenRegSave(FUNC* f, int reg, TUPLE* where)
{
    TUPLE* t;

    if (fRiscCallees != 0) {
        SYM* tmp = SymAlloc(SK_TMP);
        TUPLE* leaf;
        unsigned a = 3, lg = 0;

        tmp->ty = 0x1004;
        tmp->size = 4;
        tmp->kind = SK_TMP;
        tmp->base = tmp;
        do { lg++; a >>= 1; } while (a != 0);
        tmp->alignCode = (u8)(lg + 1);
        leaf = TupAlloc(TK_SYM);
        leaf->u.h.opcode = OPLOCAL;
        leaf->u.h.type = 0x1004;
        leaf->u.reg.sym = tmp;
        tupRegTmpVar[reg] = leaf;
        t = TupMakeUnary(0x244, 0x1004, leaf, TupMakePhysReg(reg, 0x1004), TupInsertAfter, where);
        FUNC_COUNTER54(f)++;
        return t;
    }
    t = LoMakePushReg(reg, where);
    t->u.h.opcode = 0xba;
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT15(Entry) += csize(t);
    FUNC_COUNTER54(f)++;
    return t;
}

// 0x10c558e0 MdmGenRegRestore
TUPLE* __fastcall MdmGenRegRestore(FUNC* f, int reg, TUPLE* where)
{
    TUPLE* t;
    TUPLE* pr;

    if (fRiscCallees != 0) {
        SYM* rs = &RegSym[reg];
        pr = TupAlloc(TK_REG);
        pr->u.h.opcode = OPREG;
        pr->u.h.type = 0x1004;
        pr->u.reg.sym = rs;
        pr->u.reg.reg = rs;
        return TupMakeUnary(0x244, 0x1004, pr, tupRegTmpVar[reg], TupInsertAfter, where);
    }
    t = LoMakePopReg(reg, where);
    t->u.h.opcode = 0xb9;
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        SSR_COUNT19(Entry) += csize(t);
    return t;
}

// 0x10c55980 MdmPutShorteningConverts
__declspec(noinline) int __fastcall MdmPutShorteningConverts(void)
{
    int r = 1;

    if (Wvm_flag == 0)
        r = RTC_ShorteningConvert;
    return r;
}

// 0x10c559a0 MdmClearStackLevels
void __fastcall MdmClearStackLevels(FUNC* f)
{
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) != 0) {
            TUPLE* m;
            MdmClearStackLevel(t);
            if (t->u.h.kind == TK_TUPLIST)
                for (m = t->u.tl.list; m != 0; m = m->u.h.next)
                    if ((m->u.h.iflags & 1) != 0)
                        MdmClearStackLevel(m);
        }
    }
}

// 0x10c559f0 MdmClearStackLevel: clear the ESP bias of every frame operand of an instruction
void __fastcall MdmClearStackLevel(TUPLE* t)
{
    TUPLE* l = t->u.instr.src;
    int onDst = 0;

    for (;;) {
        if (l == 0) {
            if (onDst++ != 0)
                break;
            l = t->u.instr.dst;
            if (l == 0)
                break;
        }
        {
            unsigned op = l->u.h.opcode;
            if (op == OPLOCAL || op == OPLOCALSCALED || op == OPINDEXED || op == OPBASED)
                l->u.leaf.stack_bias = 0;
        }
        l = l->u.h.next;
    }
}

// 0x10c55a40 MdmTrackEBP: does anything in this tuple chain need ebp (a frame operand, ebp itself, or an ebp regset)?
// Also clears the global EbpUsed (CalleeUsedEbp)
int __fastcall MdmTrackEBP(TUPLE* t)
{
    CalleeUsedEbp = 0;
    for (; t != 0; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) != 0) {
            TUPLE* l = t->u.instr.src;
            int onDst = 0;
            for (;;) {
                if (l == 0) {
                    if (onDst++)
                        break;
                    l = t->u.instr.dst;
                    if (l == 0)
                        break;
                }
                if (l->u.h.opcode == OPLOCAL || l->u.h.opcode == OPLOCALSCALED)
                    return 1;
                if (l->u.h.kind == TK_REG && l->u.reg.reg->base->key == 6)
                    return 1;
                if (l->u.h.kind == TK_REGSET) {
                    u32* set = (u32*)l->u.set.value;
                    if (set != 0 && set[0] == 0 && (set[1] & 0x40) != 0)
                        return 1;
                }
                l = l->u.h.next;
            }
            if ((t->u.h.kind == TK_TUPLIST && MdmTrackEBP(t->u.tl.list) != 0)
                || (t->u.h.opcode == OPPUSHSTATE
                    && SSR_FIELD(((EHSTATE*)t->u.eh.aux)->ehinfo, 0x34, FUNC*) != 0
                    && MdmTrackEBP(FIRSTBLK(SSR_FIELD(((EHSTATE*)t->u.eh.aux)->ehinfo, 0x34, FUNC*))->first) != 0))
                return 1;
        }
    }
    return 0;
}

// 0x10c55b20 MdmSetStackLevels: compute the esp level at every label (SSR+0x37) and the per-operand biases
__declspec(noinline) void __fastcall MdmSetStackLevels(FUNC* f)
{
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next)
        *(u8*)&t->u.ins.seqno = 0;                           // "visited" mark in the low byte of +0x1c
    MdmSetStackLevel(FIRSTBLK(f)->first, 0);
}

// 0x10c55b50 MdmSetStackLevel: follow the stream from `t` with the current esp level; labels record the level
int __fastcall MdmSetStackLevel(TUPLE* t, int level)
{
    int sawInstr = 0;

    for (;;) {
        TUPLE* cur;
        TUPLE* prev;

        for (;;) {
            cur = t;
            if (cur == 0)
                return level;
            t = cur->u.h.next;
            if (cur->u.h.kind == TK_RETURN)
                return 0;
            if (cur->u.h.kind == TK_TUPLIST && (Function->localFrameReg == &RegSym[R_ESP] || FASMEBPMod == 0))
                MdmSetStackLevel(cur->u.tl.list, level);
            if (cur->u.h.kind == TK_LABEL)
                break;
            if (cur->u.h.kind == TK_PRAGMA) {
                if (cur->u.h.opcode == OPUSERLABEL && *(u8*)&cur->u.ins.seqno == 0) {
                    SSR_LEVEL((SSR*)cur->u.ins.x20.operand) = level;
                    *(u8*)&cur->u.ins.seqno = 1;
                }
            }
            else {
                if ((cur->u.h.iflags & 1) != 0) {
                    level = MdmSetTupleStackLevel(cur, level);
                    if (cur->u.h.opcode == OPSPADJUST) {     // a pure marker: drop it
                        cur->u.ins.prev->u.h.next = cur->u.h.next;
                        cur->u.h.next->u.ins.prev = cur->u.ins.prev;
                        TupFree(cur);
                    }
                    else
                        *(u8*)&cur->u.ins.seqno = 1;
                }
                sawInstr = 1;
            }
        }
        for (prev = cur->u.ins.prev; prev != 0; prev = prev->u.ins.prev)
            if ((prev->u.h.iflags & 1) != 0)
                break;
        if (*(u8*)&cur->u.ins.seqno != 0)
            return level;
        if (prev != 0 && sawInstr) {
            unsigned op = prev->u.h.opcode;
            if (prev->u.h.kind == TK_BRANCH && prev->u.br.ccsetters == 0 && op != 0x2c6) {
                if (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409)
                    return level;
            }
            if (prev->u.h.kind == TK_RETURN || prev->u.h.kind == TK_SWITCH)
                return level;
        }
        SSR_LEVEL((SSR*)cur->u.ins.x24.label) = level;
        *(u8*)&cur->u.ins.seqno = 1;
    }
}

// 0x10c55cf0 MdmSetTupleStackLevel: the esp level after one instruction (push/pop/call/sub esp ...), propagating
// the level into the labels it branches to
int MdmSetTupleStackLevel(TUPLE* t, int level)
{
    unsigned op;
    TUPLE* src;

    MdmSetOperandStackLevels(t->u.instr.dst, level);
    MdmSetOperandStackLevels(t->u.instr.src, level);
    op = t->u.h.opcode;
    if (op <= 0x1c6) {
        if (op != 0x1c6) {
            switch (op) {
            case OP_MOV:                                     // mov esp, <param frame reg>
                if (t->u.instr.dst->u.h.kind != TK_REG || t->u.instr.dst->u.reg.reg->key != 5)
                    return level;
                if (t->u.instr.src->u.h.kind != TK_REG)
                    return level;
                if ((SYM*)t->u.instr.src->u.reg.reg != Function->paramFrameReg)
                    return level;
                return -4;
            default:
                return level;
            case OP_POP: case 0xb9:
                level += 4;
                MdmSetOperandStackLevels(t->u.instr.dst, level);
                return level;
            case 0xe:                                        // call
                MdmAdjustStackLevelAfterCall(t, &level, 0);
                return level;
            case 0xf: case 0x10: case 0x16:
                break;
            case OP_LEA:
                if ((Function->flags & 0x200) == 0)
                    return level;
                if (t->u.instr.dst->u.h.kind != TK_REG || t->u.instr.dst->u.reg.reg->key != 5)
                    return level;
                {
                    TUPLE* ea = t->u.instr.src;
                    TUPLE* base = ea->u.mem.base;
                    if (base->u.h.kind != TK_REG || (SYM*)base->u.reg.reg != Function->paramFrameReg)
                        return level;
                    level = ea->u.mem.disp - FUNC_EBPADJ(Function);
                }
                return level - 4;
            case OP_PUSH: case 0xba:
                return level - 4;
            case OP_ADD:
                goto addPath;
            case 0x2e:                                       // and esp, -align
                if (t->u.instr.dst->u.h.kind != TK_REG || t->u.instr.dst->u.reg.reg->key != 5)
                    return level;
                {
                    TUPLE* s = t->u.instr.src->u.h.next;
                    if (s->u.h.kind != TK_ICONST)
                        return level;
                    {
                        unsigned v = (unsigned)s->u.icon.value;
                        if ((int)v >= 0)
                            return level;
                        if (Function->localFrameReg == &RegSym[R_ESP])
                            return 0;
                        return level - (~v & level);
                    }
                }
            case OP_SUB:
                if (t->u.instr.dst->u.h.kind != TK_REG || t->u.instr.dst->u.reg.reg->key != 5)
                    return level;
                return level - (int)t->u.instr.src->u.h.next->u.icon.value;
            case 0xa7:
                return 0;
            case 0xaa:
                return level + TY_SIZE(t->u.h.type) * 8;
            case 0xab:
                return level + TY_SIZE(t->u.h.type);
            case 0xac:
                return level + TY_SIZE(t->u.h.type) * -8;
            case 0xad:
                return level - TY_SIZE(t->u.h.type);
            }
        }
    }
    else if (op != 0x1d2) {
        if (op != OPSPADJUST) {
            if (op != OPSWITCH)
                return level;
            {
                TUPLE* c;
                TUPLE* lbl;
                for (c = t->u.sw.cases; c != 0; c = c->u.h.next) {
                    lbl = c->u.cs.label;
                    if (*(u8*)&lbl->u.ins.seqno == 0) {
                        SSR_LEVEL((SSR*)lbl->u.ins.x24.label) = level;
                        MdmSetStackLevel(lbl, level);
                    }
                }
                if ((SSR_FIELD(t, 0x3c, u8) & 2) != 0)
                    return level;
                lbl = t->u.sw.deflt;
                if (*(u8*)&lbl->u.ins.seqno != 0)
                    return level;
                SSR_LEVEL((SSR*)lbl->u.ins.x24.label) = level;
                MdmSetStackLevel(lbl, level);
                return level;
            }
        }
addPath:                                                     // add esp, imm  /  OPSPADJUST
        if (t->u.instr.dst->u.h.kind != TK_REG || t->u.instr.dst->u.reg.reg->key != 5)
            return level;
        return level + (int)t->u.instr.src->u.h.next->u.icon.value;
    }
    // branches: record the level at the target label
    src = t->u.instr.src;
    if (src->u.h.kind == TK_CODEADDR && src->u.sym.u.ssr->cls == 3 && SSR_FIELD(src->u.sym.u.ssr, 0x33, TUPLE*) != 0) {
        TUPLE* lbl = SSR_FIELD(src->u.sym.u.ssr, 0x33, TUPLE*);
        if (*(u8*)&lbl->u.ins.seqno == 0) {
            SSR_LEVEL((SSR*)lbl->u.ins.x24.label) = level;
            MdmSetStackLevel(lbl, level);
            return level;
        }
    }
    else if (t->u.h.kind == TK_BRANCH && t->u.br.ccsetters == 0 && op != 0x2c6
             && (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409)
             && src->u.h.kind == TK_INDIR && src->u.mem.sym != 0 && src->u.mem.sym->kind == SK_LABEL) {
        // jump through a table: every entry of the table is a successor
        TUPLE* tbl = SSR_FIELD(src->u.mem.sym->ssr, 0x33, TUPLE*);
        TUPLE* e;
        SSR_LEVEL((SSR*)tbl->u.ins.x24.label) = level;
        *(u8*)&tbl->u.ins.seqno = 1;
        for (e = tbl->u.h.next; e->u.h.opcode == 0xbb; e = e->u.h.next) {
            if (e->u.instr.src->u.h.kind != TK_ICONST) {
                TUPLE* lbl = SSR_FIELD(e->u.instr.src->u.sym.u.ssr, 0x33, TUPLE*);
                if (*(u8*)&lbl->u.ins.seqno == 0) {
                    SSR_LEVEL((SSR*)lbl->u.ins.x24.label) = level;
                    MdmSetStackLevel(lbl, level);
                }
            }
        }
    }
    return level;
}

// 0x10c56170 MdmSetOperandStackLevels: ESP-relative frame operands remember the level (LEAFHDR.stack_bias)
void __fastcall MdmSetOperandStackLevels(TUPLE* l, int level)
{
    for (; l != 0; l = l->u.h.next) {
        SYM* sym = 0;
        unsigned op = l->u.h.opcode;

        if (op == OPLOCAL)
            sym = l->u.sym.u.sym;
        else if (op == OPLOCALSCALED)
            sym = l->u.mem.sym;
        else if ((op == OPINDEXED || op == OPBASED) && l->u.mem.sym != 0
                 && (l->u.mem.sym->kind == SK_TMP || l->u.mem.sym->kind == SK_AUTO
                     || l->u.mem.sym->kind == SK_PARAM || l->u.mem.sym->kind == SK_TA))
            sym = l->u.mem.sym;
        if (sym != 0) {
            SYM* reg = (sym->kind == SK_PARAM) ? Function->paramFrameReg : Function->localFrameReg;
            if (reg == &RegSym[R_ESP])
                l->u.leaf.stack_bias = MdmAdjustOffs(sym) + level;
            else
                l->u.leaf.stack_bias = 0;
        }
    }
}

// 0x10c56200 MdmAdjustOffs (14.00 only): extra bytes between the frame base and a frame symbol (saved ebp / return address)
int __fastcall MdmAdjustOffs(SYM* s)
{
    if (s->kind == SK_PARAM) {
        if ((s->base->ssr->attr & 0x1c000) == 0xc000)
            return 4;
        goto ret0;
    }
    else if (s->kind == SK_TMP) {
        if (s->base->u28.frameOff > 0)
            return 4;
        return (PrologCall != 1) ? 4 : 0;
    }
    else if (s->kind == SK_AUTO) {
        if (s->base->ssr->offset > 0)
            return 4;
        return (PrologCall != 1) ? 4 : 0;
    }
    else {
        goto ret0;
    }
ret0:
    return 0;
}

// 0x10c56260 WorthitFPO: count frame-operand references; false once they exceed 4 (1 when there are locals)
int __fastcall WorthitFPO(FUNC* f, int nLocals)
{
    TUPLE* t;
    int cnt = 0;
    int limit = (nLocals != 0) ? 1 : 4;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        unsigned op = t->u.h.opcode;

        if ((t->u.h.iflags & 1) == 0 || t->u.h.kind == TK_SWITCH || op == OPPUSHSTATE
            || (t->u.h.kind == TK_EHINSTR && op == OPPROBE) || op == OPSIDEEFFECT || op == OPEHTRY)
            continue;
        if (op == 0 || op >= 0x273 || (Opcode_dope[op] & 0x800) != 0) {
            TUPLE* d = t->u.instr.dst;
            TUPLE* s0 = t->u.instr.src;
            if (d != 0 && (d->u.h.opcode == OPLOCAL || d->u.h.opcode == OPLOCALSCALED))
                cnt++;
            if (s0->u.h.opcode == OPLOCAL || s0->u.h.opcode == OPLOCALSCALED)
                cnt++;
        }
        else {
            TUPLE* s0 = t->u.instr.src;
            if (s0 != 0) {
                if (s0->u.h.opcode == OPLOCAL || s0->u.h.opcode == OPLOCALSCALED)
                    cnt++;
                if (s0->u.h.next != 0 && (s0->u.h.next->u.h.opcode == OPLOCAL
                                         || s0->u.h.next->u.h.opcode == OPLOCALSCALED))
                    cnt++;
            }
        }
        if (cnt > limit)
            return 0;
    }
    return 1;
}

// 0x10c56370 MdmCanAlloRegType: types that may be passed in registers
int __fastcall MdmCanAlloRegType(unsigned short ty)
{
    switch (TyGetIndex(ty)) {
    case 1: case 2: case 4: case 7: case 8: case 10:
        return 1;
    default:
        return 0;
    }
}

// The sub-register of RegSym[r] that is `ty` wide (RegSym[r].base's equivalence chain: eax, ax, al, ah ...)
static SYM* RegAlias(int r, TY ty)
{
    SYM* s = RegSym[r].base;

    while (s->size != TY_SIZE(ty) * 8 || s->offset != 0)
        s = s->equivNext;
    return s;
}

// 0x10c563b0 MdmAlloRegParams: decide whether argument `arg` of `call` goes in a register, and if `commit`, turn it
// into that register (and move its definition next to the call). callee == 0 for an indirect/external callee.
// Returns 1 when the argument is register-passed.  [first draft: Ghidra's argument order for the 14.00 stack args]
int __fastcall MdmAlloRegParams(FUNC* callee, long* state, TUPLE* arg, TUPLE* call, int conv, int commit)
{
    SSR_FUNC* fe;
    u32 flags = 0;
    int reg = 0;
    TY ty;
    TUPLE* d;

    if (callee == 0) {
        if (call->u.instr.src->u.h.kind == TK_CODEADDR)
            fe = (SSR_FUNC*)call->u.instr.src->u.sym.u.ssr;
        else
            goto notFast;
    }
    else
        fe = callee->entry;
    if (fe == 0 || (fe->attr & 0x4000) == 0)
        goto notFast;
    flags = SSR_FIELD(fe, 0xb4, u32);
    if ((flags & 1) == 0) {
notFast:
        if (conv != 4 && conv != 0x14)
            return 0;
    }
    else {
        unsigned n;
        if (arg->u.h.kind == TK_REG && arg->u.reg.sym->kind == SK_TMP && (d = arg->u.reg.sym->def) != 0
            && d->u.h.opcode == OPPOPSTATE)
            return 0;
        n = MdmParamNum(call, arg, 0);
        if (n >= 10)
            return 0;
        if (TY_CLASS(arg->u.h.type) != TYC_FLOAT)
            reg = MdmFlexParamMap[(flags >> (n * 3 + 1)) & 7];
        else {
            unsigned r;
            if (n >= 8)
                return 0;
            r = SSR_FIELD(fe, 0xb8, u32) >> (n * 4) & 0xf;
            if (r == 0)
                return 0;
            reg = (int)r;
            reg += 0x53;
        }
        if (reg == 0)
            return 0;
    }
    if (callee == 0) {
        SSR* base;
        if (arg->u.h.kind != TK_REG || arg->u.reg.sym->kind != SK_TMP)
            return 0;
        d = arg->u.reg.sym->def;
        if (d == 0 || (d->u.h.opcode != OPARG && d->u.h.opcode != OPMBARG))
            return 0;
        if ((flags & 1) == 0 && ((1 << d->u.instr.src->u.h.kind) & 0xe) != 0
            && (base = d->u.instr.src->u.sym.u.sym->base->ssr) != 0 && base->cls == 1 && (base->attr & 0x100000) != 0)
            return 0;
    }
    else if ((flags & 1) == 0 && arg->u.reg.sym->base->ssr == (SSR*)callee->retSym)
        return 0;
    ty = arg->u.h.type;
    if (reg == 0) {
        const int* tab;
        int n, i;
        if (MdmCanAlloRegType(ty) == 0)
            return 0;
        if (conv == 4) { tab = MdmFastcallRegs; n = 2; }     // ecx, edx
        else           { tab = MdmThiscallRegs; n = 1; }     // ecx
        for (i = 0; i < n; i++) {
            reg = tab[i];
            if ((*state & (1 << reg)) == 0)
                break;
        }
        if (i >= n)
            return 0;
        *state |= 1 << reg;
    }
    if (commit) {
        if (reg == 6)
            fEBPisParam = 1;
        if (callee == 0)
            SSR_FIELD(call, 0x3f, u8) |= 0x20;
        else {
            SYM* b = arg->u.reg.sym->base;
            if (b != arg->u.reg.sym && ((1 << TY_CLASS(b->ty)) & 0x1e) != 0)
                ty = b->ty;
        }
        if (arg->u.h.kind == TK_REG && arg->u.reg.sym->kind == SK_TMP && arg->u.reg.sym->def != 0) {
            TUPLE* p = call->u.ins.prev;
            SYM* s;
            while (p->u.h.opcode == OPARG && p->u.instr.dst->u.h.kind == TK_REG
                   && p->u.instr.dst->u.reg.reg->kind == SK_REG)
                p = p->u.ins.prev;
            TupMoveBefore(p, p->u.h.next);
            for (s = RegSym[reg].base; s != 0; s = s->equivNext)
                if (s->size == TY_SIZE(ty) * 8 && s->offset == 0)
                    break;
            if (s == 0) {                                    // no register of that width: widen through a temp
                TUPLE* dd = arg->u.reg.sym->def;
                TY wide = (arg->u.h.type & 0xf004) | 4;
                TUPLE* mv = TupMakeTmpUnary(OP_MOV, wide, dd->u.instr.src, TupInsertBefore, dd);
                TUPLE* cv = TupMakeTmpUnary(0xc2, mv->u.instr.dst->u.h.type, mv->u.instr.dst, TupInsertAfter, mv);
                TupReplaceDst(cv, cv->u.instr.dst, arg);
                TupRemove(dd);
                if (arg->u.reg.sym->base->equivNext == 0)
                    arg->u.reg.sym->def = cv;
                else
                    SymSetSyDef(arg->u.reg.sym, cv);
                TupChangeLeafType(arg, wide);
                TupChangeLeafType(mv->u.instr.dst, wide);
            }
            arg->u.reg.sym->def->u.instr.dst->u.reg.reg = RegAlias(reg, ty);
        }
        arg->u.h.kind = TK_REG;
        arg->u.h.opcode = OPREG;
        arg->u.reg.reg = RegAlias(reg, ty);
    }
    return 1;
}

// 0x10c567a0 MdmAlloXMMXRegParams: pass an MMX (class 0xc) or XMM argument in mm0..mm2 / xmm0..xmm2
static __forceinline SYM* MdmAlloXR_Alias(int r, TY ty)
{
    SYM* s = RegSym[r].base;
    while (s->size != TY_SIZE(ty) * 8 || s->offset != 0)
        s = s->equivNext;
    return s;
}
int __fastcall MdmAlloXMMXRegParams(FUNC* callee, long* state, TUPLE* call, TUPLE* arg, int unused)
{
    unsigned cls = TY_CLASS(arg->u.h.type);
    int st;
    int reg;
    TY ty = arg->u.h.type;

    if (cls == 0xc) {
        st = *state;
        if ((st & 0xf) == 3)
            return 0;
    }
    else {
        if (cls != 0xd && cls != 0xe && cls != 0xf)
            return 0;
        st = *state;
        if ((st & 0xf0) == 0x30)
            return 0;
    }
    if (callee == 0) {
        if (SSR_FIELD(call, 0x3e, u8) == '@')
            return 0;
        SSR_FIELD(call, 0x3f, u8) |= 0x20;
    }
    else if ((callee->entry->flags & 0x40) != 0)
        return 0;
    if (cls == 0xc) {
        reg = (st & 0xf) + 0x4c;
        st += 1;
    }
    else {
        reg = (st >> 4) + 0x54;
        st += 0x10;
    }
    *state = st;
    if (arg->u.h.kind == TK_REG && arg->u.reg.sym->kind == SK_TMP && arg->u.reg.sym->def != 0)
        arg->u.reg.sym->def->u.instr.dst->u.reg.reg = MdmAlloXR_Alias(reg, ty);
    arg->u.h.kind = TK_REG;
    arg->u.h.opcode = OPREG;
    arg->u.reg.reg = MdmAlloXR_Alias(reg, ty);
    return 1;
}

// 0x10c568d0 MdmParamNum: position of `arg` in the call's argument list (the first n entries are not pop-state markers);
// with reg != 0 the matching leaf is made that physical register
unsigned int __fastcall MdmParamNum(TUPLE* call, TUPLE* arg, unsigned long reg)
{
    int n = 0;
    TUPLE* p;

    if (call->u.h.kind == TK_ENTRY)
        p = (TUPLE*)call->u.ins.x24.formals;
    else
        p = call->u.instr.src->u.h.next;
    for (; p != 0; p = p->u.h.next) {
        unsigned symref = (1 << p->u.h.kind) & TK_SYMREF_MASK;

        if (symref == 0 || p->u.sym.u.sym->def == 0 || p->u.sym.u.sym->def->u.h.opcode != OPPOPSTATE) {
            if (p->u.h.kind != TK_SYMSET && p->u.h.kind != TK_REGSET && (p->u.leaf.lflags & 0x20) == 0
                && (p->u.h.kind != TK_REG || p->u.reg.sym->kind != SK_REG) && symref != 0
                && ((arg->u.h.kind == TK_REG && p->u.h.kind == TK_REG && p->u.reg.reg->kind == SK_REG
                     && arg->u.reg.reg->base == p->u.reg.reg->base)
                    || arg->u.reg.sym->base == p->u.reg.sym->base))
                break;
            n++;
        }
    }
    if (reg != 0) {
        p->u.h.kind = TK_REG;
        p->u.h.opcode = OPREG;
        p->u.reg.reg = &RegSym[reg];
    }
    return n;
}

// 0x10c56990 MdmGetParam: the leaf of the call's (or entry's) argument list that stands for `arg`
TUPLE* __fastcall MdmGetParam(TUPLE* call, TUPLE* arg)
{
    TUPLE* p;

    if (call->u.h.kind == TK_ENTRY)
        p = (TUPLE*)call->u.ins.x24.formals;
    else
        p = call->u.instr.src->u.h.next;
    while (p != 0
           && (p->u.h.kind == TK_SYMSET || p->u.h.kind == TK_REGSET || (p->u.leaf.lflags & 0x20) != 0
               || (p->u.h.kind == TK_REG && p->u.reg.sym->kind == SK_REG)
               || ((1 << p->u.h.kind) & TK_SYMREF_MASK) == 0
               || (!(arg->u.h.kind == TK_REG && p->u.h.kind == TK_REG && p->u.reg.reg->kind == SK_REG
                     && arg->u.reg.reg->base == p->u.reg.reg->base)
                   && arg->u.reg.sym->base != p->u.reg.sym->base)))
        p = p->u.h.next;
    return p;
}

// 0x10c56a10 MdmDebugReg: CodeView register number of the register a variable lives in (SSR+0x5a -> RegSym entry)
unsigned short __fastcall MdmDebugReg(SSR* s)
{
    SYM* r = SSR_FIELD(s, 0x5a, SYM*);
    int key = r->key;
    int ret;

    if ((unsigned)(key - 0x4c) <= 7) {                        // MMX
        if (r->size == 0x40)
            return (unsigned short)(key + 0x46);
        return (unsigned short)(((r->offset + ((r->offset >> 31) & 0x1f)) >> 5) + 0x54 + key * 2);
    }
    if ((unsigned)(key - 0x54) <= 0x1f) {                     // XMM
        if (r->size == 0x80)
            return (unsigned short)(key + 0x46);
        if (r->size == 0x40) {
            ret = key + 0x6e;
            if (r->offset == 0)
                return (unsigned short)(key + 0x5e);
        }
        else
            return (unsigned short)(key * 4 - 0x10e);
    }
    else
        ret = key + (s->size >> 1) * 8;
    return (unsigned short)ret;
}

// 0x10c56a80 MdTmpregIsColored: the allocator gave the temp a different register than its own symbol
__declspec(noinline) int __fastcall MdTmpregIsColored(TUPLE* t)
{
    if (t->u.reg.reg->base == t->u.reg.sym->base && t->u.reg.reg->offset == t->u.reg.sym->offset)
        return 0;
    return 1;
}

// 0x10c56aa0 MdAdjustFrame: after a call, esp changes by `popped` bytes of arguments the callee removed; record the
// level (CALL.f30) or add an `add esp, n` for the caller-cleaned part
__forceinline static TUPLE* MdmMakePhysRegAdjF(int reg, TY ty)
{
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = ty;
    t->u.reg.sym = &RegSym[reg];
    t->u.reg.reg = &RegSym[reg];
    return t;
}
__forceinline static TUPLE* MdmMakeIntConstAdjF(TY ty, __int64 value)
{
    TUPLE* t = TupAlloc(TK_ICONST);
    *(unsigned*)&t->u.icon.value = (unsigned)value;
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    *(int*)((char*)&t->u.icon.value + 4) = (int)(value >> 32);
    return t;
}
void __fastcall MdAdjustFrame(TUPLE* call, unsigned char conv, int popped, int extra)
{
    TUPLE* tgt = call->u.instr.src;
    SSR* fe;

    if (tgt->u.h.kind == TK_CODEADDR)
        fe = tgt->u.sym.u.ssr;
    else if (((1 << tgt->u.h.kind) & 0x1e) == 0) {
        fe = 0;
    }
    else {
        SSR* f = tgt->u.sym.u.sym->base->ssr;
        if (f == 0 || (f->attr & 0x400) == 0)
            fe = 0;
        else
            fe = f;
    }
    if ((conv == 0 || (conv & 0x40) != 0 || conv == 0x1c) && (fe == 0 || (fe->flags & 0x80) == 0)) {
        extra = popped + extra;
        if (FWvmManagedNative == 0 || Wvm_flag != 0)
            call->u.call.f30 = 0;
        else
            call->u.call.f30 = extra;
    }
    else {
        call->u.call.f30 = popped;
        TupAppendDst(call, MdmMakePhysRegAdjF(R_ESP, 0x1004));
        if (extra == 0)
            return;
        if (fe != 0 && (fe->flags & 0x80) != 0)
            return;
    }
    if (extra != 0) {
        TUPLE* esp = MdmMakePhysRegAdjF(R_ESP, 0x1004);
        TupMakeBinary(OP_ADD, 0x1004, esp, esp, MdmMakeIntConstAdjF(0x1004, extra), TupInsertAfter, call);
    }
}

// 0x10c56bd0 MdmGetTlsArrayBase: the leaf holding the TLS array base (an intrinsic with fibers, else __tls_array)
TUPLE* __fastcall MdmGetTlsArrayBase(TUPLE** where)
{
    SYM* sym;
    TUPLE* leaf;
    SSR* ssr;

    if (GenFiber != 0) {
        TUPLE* t = TupMakeTmpIntrinsic(OPINTRINSIC, TyPtrType, 0, 0, 0, 0, 0x6e4, TupInsertListAfter, *where);
        *where = t;
        return t->u.instr.dst;
    }
    ssr = libname("__tls_array", 3, TyPtrType & 0xfff);
    sym = SymMakeUserVar(ssr);
    leaf = TupMakeSym(SymExtractOpcode[sym->kind], sym->ty, sym);
    leaf->u.leaf.lflags |= 0x80;
    leaf->u.leaf.lflags2 = (leaf->u.leaf.lflags2 & 0xfd) | 5;
    leaf->u.sym.u.sym->fl5 |= 4;
    return leaf;
}

// 0x10c56c70 MdmAdjustTlsArrayBaseSafety: replace the use of the TLS-array load `t` by a direct __tls_array operand
void __fastcall MdmAdjustTlsArrayBaseSafety(TUPLE* t, int safe)
{
    SSR* ssr = libname("__tls_array", 3, TyPtrType & 0xfff);
    SYM* sym = SymMakeUserVar(ssr);
    TUPLE* leaf = TupMakeSym(SymExtractOpcode[sym->kind], sym->ty, sym);
    TUPLE* use;

    leaf->u.leaf.lflags2 = (leaf->u.leaf.lflags2 & 0xfd) | 5;
    if (safe != 0) {
        leaf->u.leaf.lflags |= 0x80;
        leaf->u.sym.u.sym->fl5 |= 4;
    }
    use = t->u.h.next;
    TupReplaceSrc(use, TupFindSrcSym(use, t->u.instr.dst->u.reg.sym), leaf);
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// 0x10c56d20 md_create_this: the `this` pointer operand: [esp+4], or ecx for thiscall/fastcall entries
TUPLE* __fastcall md_create_this(unsigned char unused)
{
    unsigned conv = Entry->flags & 0x1c;
    TUPLE* t;

    if (conv != 4 && conv != 0x14) {
        t = TupAlloc(TK_REG);
        t->u.h.opcode = OPREG;
        t->u.h.type = 0x1004;
        t->u.reg.sym = &RegSym[R_ESP];
        t->u.reg.reg = &RegSym[R_ESP];
        return TupMakeIndir(OPBASED, 0x1004, 0, 4, t, 0, 0, 0xff);
    }
    t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = 0x1004;
    t->u.reg.sym = &RegSym[R_ECX];
    t->u.reg.reg = &RegSym[R_ECX];
    return t;
}

// 0x10c56da0 md_create_scratch_thunk_reg: eax
__declspec(noinline) TUPLE* __fastcall md_create_scratch_thunk_reg(void)
{
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = 0x1004;
    t->u.reg.sym = &RegSym[R_EAX];
    t->u.reg.reg = &RegSym[R_EAX];
    return t;
}

// 0x10c56dd0 MdPrepAdjustBranchLength: convert machine opcodes to their encodable forms and record each
// instruction's encoded length (low byte of +0x1c) before the branch-shortening pass
void __fastcall MdPrepAdjustBranchLength(FUNC* f)
{
    SYM* savedParam = f->paramFrameReg;
    SYM* savedLocal = f->localFrameReg;
    TUPLE* t;
    unsigned char buf[0x48];

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) == 0) {
            if (t->u.h.kind == TK_LABEL) {
                *(u8*)&t->u.ins.seqno = 0;
                if (t->u.ins.x24.label->subcls == 'T' || t->u.ins.x24.label->subcls == 'U') {
                    f->paramFrameReg = &RegSym[R_EBP];
                    f->localFrameReg = &RegSym[R_EBP];
                }
            }
        }
        else {
            unsigned op;
            if (t->u.h.kind == TK_BRANCH && t->u.instr.src->u.h.kind == TK_CODEADDR
                && t->u.instr.src->u.sym.u.ssr->cls == 3) {
                if (t->u.h.opcode == 0xf)
                    t->u.h.opcode = 0x1c6;
                else if (t->u.h.opcode == 0x10)
                    t->u.h.opcode = 0x1c8;
            }
            op = t->u.h.opcode;
            if (op < 0x1be) {
                if (op == 0x1bd) {
                    if (FWvmManagedNative == 0 || Wvm_flag != 0)
                        t->u.h.opcode = 8;
                }
                else if (op == 0xb9) {
                    if (FWvmManagedNative == 0 || Wvm_flag != 0)
                        t->u.h.opcode = 0xc;
                }
                else if (op == 0xba && (FWvmManagedNative == 0 || Wvm_flag != 0))
                    t->u.h.opcode = 0xd;
            }
            else if (op == 0x244)
                t->u.h.opcode = 1;
            if (t->u.h.opcode == 0x1e3)
                *(u8*)&t->u.ins.seqno = 8;
            else
                *(u8*)&t->u.ins.seqno = decode(0, t, buf, 0, 0);
        }
    }
    f->localFrameReg = savedLocal;
    f->paramFrameReg = savedParam;
}

// 0x10c56f50 MdAdjustBranchLength: if the (short) branch to its label no longer reaches, switch it to the near form;
// returns the growth in bytes
long __fastcall MdAdjustBranchLength(TUPLE* br, long pos, unsigned char flag, long adj, SYM* s)
{
    SSR_LABEL* lab;
    int dest;
    unsigned char lblmark;
    unsigned newop;
    unsigned char old, len;

    if (br->u.instr.src->u.h.kind != TK_CODEADDR)
        return 0;
    lab = (SSR_LABEL*)br->u.instr.src->u.sym.u.ssr;
    if (lab->cls == 3) {
        dest = lab->offset;
        lblmark = *(u8*)&lab->tuple->u.ins.seqno;
        if (lblmark != flag)
            dest += adj;
        if (s == 0 || lab->seg == (SSR*)s) {
            if (dest - pos < 0x80 && -0x81 < dest - pos)
                return 0;
        }
        else
            to_be_emitted_aux((SSR*)lab->tuple->u.ins.x24.label, 1);
        switch (br->u.h.opcode) {
        case 0x1c6: newop = 0xf; break;
        case 0x1c8: newop = 0x10; break;
        case 0xf: case 0x10: case 0x1c7: return 0;
        default: return 0;
        }
        old = *(u8*)&br->u.ins.seqno;
        br->u.h.opcode = newop;
        len = (unsigned char)csize(br);
        *(u8*)&br->u.ins.seqno = len;
        return len - old;
    }
    return 0;
}

// 0x10c56ff0 MdmCCUsed: the instruction (within a few jumps) that reads the condition codes, or 0 if they are overwritten
TUPLE* __fastcall MdmCCUsed(TUPLE* t)
{
    int hops = 0;

    if (t->u.h.opcode != 0x10)
        t = t->u.h.next;
    while (t != 0) {
        unsigned op;
        if ((t->u.h.iflags & 1) == 0) {
            t = t->u.h.next;
            continue;
        }
        op = t->u.h.opcode;
        if (op <= 0) {
            t = t->u.h.next;
            continue;
        }
        if (op >= 0x273) {
            t = t->u.h.next;
            continue;
        }
        if ((Opcode_dope[op] & 4) != 0)
            return t;
        if ((Opcode_dope[op] & 2) != 0)
            return 0;
        if (op == 0x10) {                                    // jmp: follow it
            TUPLE* tg = t->u.instr.src;
            if (tg->u.h.kind != TK_CODEADDR || tg->u.h.opcode != OPINTERNAL)
                return 0;
            t = SSR_FIELD(tg->u.sym.u.ssr, 0x33, TUPLE*);
            if (++hops > 3)
                return t;
        }
        t = t->u.h.next;
    }
    return 0;
}

// 0x10c57060 MdmInitClean: the shared constant operands 0 and 1
void __fastcall MdmInitClean(void)
{
    unsigned char kind = TK_ICONST;
    TUPLE* z = TupAlloc(kind);
    z->u.h.opcode = OPICONST;
    z->u.h.type = 0x1004;
    z->u.icon.value = 0;
    ZeroOpnd = z;
    z = TupAlloc(kind);
    z->u.h.opcode = OPICONST;
    z->u.h.type = 0x1004;
    z->u.icon.value = 1;
    OneOpnd = z;
}

// 0x10c570b0 MdmFixOpcodeForMemToReg: after a memory operand became a register: cmp x,0 -> test x,x; drop a mov r,r
void __fastcall MdmFixOpcodeForMemToReg(TUPLE* t, TUPLE* ref)
{
    TUPLE* p;
    unsigned* popc = &t->u.h.opcode;

    if (t->u.h.opcode == 0x2f && t->u.instr.src->u.h.kind == TK_REG) {
        TUPLE* k = t->u.instr.src->u.h.next;
        if (k->u.h.kind == TK_ICONST && (int)k->u.icon.value == 0) {
            *popc = 0x33;
            TupReplaceSrc(t, k, TupCopy(t->u.instr.src));
        }
    }
    t->u.h.iflags &= ~4;
    p = t;
    do {
        do
            p = p->u.ins.prev;
        while ((p->u.h.iflags & 1) == 0);
    } while (ref != p->u.instr.dst && ref != p->u.instr.src);
    p->u.h.iflags &= ~4;
    if (t->u.h.opcode == OP_MOV && t->u.instr.src->u.h.kind == TK_REG && t->u.instr.dst->u.h.kind == TK_REG
        && t->u.instr.dst->u.reg.reg == t->u.instr.src->u.reg.reg
        && ((FWvmManagedNative == 0 || Wvm_flag != 0)
            || ((t->u.instr.dst->u.reg.sym->fl6 ^ t->u.instr.src->u.reg.sym->fl6) & 0x40) == 0))
        TupRemove(t);
}

// 0x10c57160 MdmCanResizeRegisterToSize: can the register be used at `size` bytes (al..bh, ax.., not MMX/XMM)?
int __fastcall MdmCanResizeRegisterToSize(SYM* reg, unsigned int size)
{
    unsigned key = reg->base->key;

    if ((unsigned)reg->size == size)
        return 1;
    if ((key < 0x4c || key > 0x53) && (key - 0x54) > 0x1f) {
        switch (size) {
        case 1:
            if ((key < 1 || key > 4) && (key - 9) > 3)
                return 0;
            return 1;
        case 2:
        case 4:
            return 1;
        default:
            return 0;
        }
    }
    return 0;
}

// 0x10c571b0 MdmCanReplaceMemWithReg
__declspec(noinline) int __fastcall MdmCanReplaceMemWithReg(TUPLE* t, TUPLE* mem, SYM* reg)
{
    u16 ty = t->u.h.type;

    if ((ty & 0xf000) == 0x5000)
        return 0;
    if (t->u.h.opcode > 0 && t->u.h.opcode < 0x273 && (Opcode_dope[t->u.h.opcode] & 1) != 0)
        return 0;
    if (t->u.h.opcode > 0 && t->u.h.opcode < 0x273 && (Opcode_dope[t->u.h.opcode] & 0x40) != 0)
        return mem != t->u.instr.src;
    return 1;
}

// 0x10c57200 MdmCanReplaceRegWithReg: may this instruction's register operand be replaced by another register?
// (no for the opcodes with fixed register operands: string ops, shifts by cl, mul/div, x87 ...)
int __fastcall MdmCanReplaceRegWithReg(TUPLE* t, SYM* reg)
{
    unsigned op = t->u.h.opcode;

    if (op <= 0x10b) {
        if (op != 0x10b) {
            switch (op) {
            case 7: case 8: case 9: case 10: case 0xb: case 0xe: case 0x10: case 0x25: case 0x26: case 0x27:
            case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x35: case 0x36: case 0x37: case 0x38: case 0x39:
            case 0x3b: case 0x9c: case 0xa9: case 0xb2: case 0xb3: case 0xd0: case 0xda: case 0xdb: case 0xdc:
            case 0xdd: case 0xfd: case 0xfe: case 0xff: case 0x100: case 0x101: case 0x102:
                break;
            default:
                return 1;
            }
        }
    }
    else if (op <= 0x26c) {
        if (op < 0x26b) {
            switch (op) {
            case 0x112: case 0x113: case 0x114: case 0x115: case 0x116: case 0x117: case 0x11b: case 0x138:
            case 0x13b: case 0x169: case 0x16a: case 0x16b: case 0x16c: case 0x16d: case 0x16e: case 0x16f:
            case 0x170: case 0x171: case 0x172: case 0x173: case 0x174: case 0x175: case 0x176: case 0x177:
            case 0x178: case 0x17a: case 0x17d: case 0x180: case 0x18a: case 0x1a7: case 0x1a8: case 0x1ab:
            case 0x1bd: case 0x1bf: case 0x1c0: case 0x1c2: case 0x1c3: case 0x1c4: case 0x1c5: case 0x1e3:
            case 0x1e6: case 0x1e7: case 0x1e8: case 0x1e9: case 0x1ea: case 0x1eb: case 0x1fc: case 0x1fd:
                break;
            default:
                return 1;
            }
        }
    }
    else if (op < 0x26e)
        return 1;
    else if (op > 0x270 && op != 0x298)
        return 1;
    return 0;
}

// 0x10c57470 MdmCanReplaceImmedWithReg: may the immediate operand `imm` of t become register `reg`?
// (14.00 argument order: t, reg, imm)
int __fastcall MdmCanReplaceImmedWithReg(TUPLE* t, SYM* reg, TUPLE* imm)
{
    unsigned op = t->u.h.opcode;

    if (op <= 0)
        return 0;
    if (op >= 0x273)
        return 0;
    if (op <= 0xcf) {
        if (op >= 0xca)
            return 0;
        switch (op) {
        case 4: case 6: case 7: case 8: case 10: case 0xb: case 0x25: case 0x26: case 0x27: case 0x28:
        case 0x29: case 0x2a: case 0x2b: case 0xa3: case 0xc1:
            return 0;
        case OP_ADD: case OP_SUB:
            if (t->u.instr.dst->u.h.kind == TK_REG) {
                SYM* r = t->u.instr.dst->u.reg.reg;
                if (r == &RegSym[R_EBP] || r == &RegSym[R_ESP])
                    return 0;
            }
        }
    }
    else {
        switch (op) {
        case 0x128: case 0x129: case 0x134: case 0x139: case 0x18f: case 0x190: case 0x191: case 0x192:
        case 0x193: case 0x196: case 0x1bd: case 0x20e: case 0x20f: case 0x210: case 0x211: case 0x212:
        case 0x213: case 0x214: case 0x215:
            return 0;
        }
    }
    if ((int)TY_SIZE(imm->u.h.type) <= reg->size >> 3 && (TY_SIZE(imm->u.h.type) != 1 || reg->base->key <= 4))
        return 1;
    return 0;
}

// 0x10c576e0 MdmReplaceImmedWithReg: use `reg` (narrowed to the immediate's width) instead of the immediate
int __fastcall MdmReplaceImmedWithReg(TUPLE* t, SYM* reg, TUPLE* imm)
{
    TY ty;
    unsigned sz;

    if (MdmCanReplaceImmedWithReg(t, reg, imm) == 0)
        return 0;
    ty = imm->u.h.type;
    sz = TY_SIZE(ty);
    if (sz != (unsigned)(reg->size >> 3)) {
        for (reg = reg->base; sz * 8 != (unsigned)reg->size || reg->offset != 0; reg = reg->equivNext)
            ;
    }
    {
        TUPLE* r = TupAlloc(TK_REG);
        r->u.h.opcode = OPREG;
        r->u.h.type = ty;
        r->u.reg.sym = reg;
        r->u.reg.reg = reg;
        TupReplaceSrc(t, imm, r);
    }
    return 1;
}

// 0x10c57770 MdmIsLongLoadImmed: `mov reg32, imm` that nothing in the next few instructions reads (so it can be
// replaced by a shorter form); returns the immediate and the register
int __fastcall MdmIsLongLoadImmed(TUPLE* t, TUPLE** imm, SYM** reg)
{
    TUPLE* src;
    SYM* r;

    if (t->u.h.opcode != OP_MOV || (src = t->u.instr.src)->u.h.kind != TK_ICONST
        || t->u.instr.dst->u.h.kind != TK_REG || (r = t->u.instr.dst->u.reg.reg)->kind != SK_REG
        || TY_SIZE(t->u.h.type) != 4)
        return 0;
    if (Speed != 0) {
        TUPLE* n = t;
        int i;
        for (i = 0; i < 4; i++) {
            n = TupFindNextInstr(n);
            if (n == 0 || n->u.h.kind == TK_CALL || n->u.h.kind == TK_BRANCH)
                break;
            if (TupFindSrcRegInterf(n, r) != 0)
                return 0;
        }
    }
    *reg = r;
    *imm = src;
    return 1;
}

// 0x10c57820 MdmShortenLoadImmedWithReg: `mov r, imm` where r already holds a value within 8 bits of imm becomes
// `mov r, r` or `lea r, [r+d]`
int __fastcall MdmShortenLoadImmedWithReg(TUPLE* t, TUPLE* known, SYM* reg)
{
    unsigned long long cur = (unsigned long long)t->u.instr.src->u.icon.value;
    unsigned long long old = (unsigned long long)known->u.icon.value;
    long long diff = (long long)(cur - old);

    if (diff > 0x7f || diff < -0x80)
        return 0;
    if (reg->size != 0x20) {
        for (reg = reg->base; reg->size != 0x40 || reg->offset != 0; reg = reg->equivNext)
            ;
    }
    TupUnlinkSrc(t, t->u.instr.src);
    if (diff == 0) {
        TY ty = t->u.h.type;
        t->u.h.opcode = OP_MOV;
        TupPrependSrc(t, TupMakeReg(OPREG, ty, reg, reg));
        return 1;
    }
    t->u.h.opcode = OP_LEA;
    {
        TUPLE* leaf = TupMakeReg(OPREG, 0x1004, reg, reg);
        TupPrependSrc(t, TupMakeEa(OPBASED, 0x1004, 0, (int)diff, leaf, 0));
    }
    return 1;
}

// 0x10c57910 MdmGetLoadedImmed: if `t` leaves a known constant in a register, return the constant leaf (and the
// register in *reg)
TUPLE* __fastcall MdmGetLoadedImmed(TUPLE* t, SYM** reg)
{
    switch (t->u.h.opcode) {
    case OP_MOV: case OP_LEA:
        if (t->u.instr.dst->u.h.kind == TK_REG
            && (t->u.instr.src->u.h.kind == TK_ICONST || t->u.instr.src->u.h.kind == TK_DATAADDR)) {
            *reg = t->u.instr.dst->u.reg.reg;
            return t->u.instr.src;
        }
        break;
    case OP_POP:
        if (t->u.instr.dst->u.h.kind == TK_REG && t->u.ins.prev->u.h.opcode == OP_PUSH
            && t->u.ins.prev->u.instr.src->u.h.kind == TK_ICONST) {
            *reg = t->u.instr.dst->u.reg.reg;
            return t->u.ins.prev->u.instr.src;
        }
        break;
    case 0x30:                                               // and r, -1  /  and r16, 0xffff
        if (t->u.instr.dst->u.h.kind == TK_REG) {
            TUPLE* k = t->u.instr.src->u.h.next;
            if (k->u.h.kind == TK_ICONST
                && ((k->u.icon.value == -1LL)
                    || (TY_SIZE(t->u.h.type) == 2 && k->u.icon.value == 0xffff))) {
                *reg = t->u.instr.dst->u.reg.reg;
                return k;
            }
        }
        goto common;
    case 0x34:                                               // xor r, r
        if (t->u.instr.src->u.h.kind == TK_REG && t->u.instr.src->u.h.next->u.h.kind == TK_REG
            && t->u.instr.src->u.reg.reg == t->u.instr.src->u.h.next->u.reg.reg) {
            *reg = t->u.instr.dst->u.reg.reg;
            return ZeroOpnd;
        }
        goto common;
    case 0x21:                                               // inc after xor r,r  ->  1
        if (t->u.instr.dst->u.h.kind == TK_REG && t->u.ins.prev->u.h.opcode == 0x34) {
            TUPLE* x = t->u.ins.prev->u.instr.src;
            if (x->u.h.kind == TK_REG && x->u.h.next->u.h.kind == TK_REG && x->u.reg.reg == x->u.h.next->u.reg.reg
                && x->u.reg.reg == t->u.instr.dst->u.reg.reg)
                return OneOpnd;
        }
        goto common;
    case 0x1e: case OP_ADD: case 0x2e: case OP_SUB:
        goto common;
    common:
        if (t->u.instr.src->u.h.kind == TK_REG && t->u.h.next->u.h.opcode == 0xf
            && (t->u.h.next->u.h.type & 0xf) == 2) {
            *reg = t->u.instr.src->u.reg.reg;
            return ZeroOpnd;
        }
        break;
    case 0x33:                                               // test r, r; jcc
        if (t->u.instr.src->u.h.kind == TK_REG && t->u.instr.src->u.h.next->u.h.kind == TK_REG
            && (t->u.instr.src->u.reg.reg == t->u.instr.src->u.h.next->u.reg.reg
                || (t->u.instr.src->u.h.next->u.reg.sym->kind == SK_COMPLEX
                    && t->u.instr.src->u.h.next->u.reg.sym->u28.leaf->u.h.kind == TK_ICONST
                    && (unsigned)t->u.instr.src->u.h.next->u.reg.sym->u28.leaf->u.icon.value == 0))
            && t->u.h.next->u.h.opcode == 0xf && (t->u.h.next->u.h.type & 0xf) == 2 && (t->u.h.iflags & 4) == 0) {
            *reg = t->u.instr.src->u.reg.reg;
            return ZeroOpnd;
        }
        break;
    case 0x2f:                                               // cmp r, imm; jcc  (the value is known on the jump)
        if (t->u.instr.src->u.h.kind == TK_REG && t->u.instr.src->u.h.next->u.h.kind == TK_ICONST
            && t->u.h.next->u.h.opcode == 0xf && (t->u.h.next->u.h.type & 0xf) == 2 && (t->u.h.iflags & 4) == 0) {
            *reg = t->u.instr.src->u.reg.reg;
            return t->u.instr.src->u.h.next;
        }
        break;
    }
    return 0;
}

// 0x10c57ba0 MdmRemoveOrModifyDef: `t` redefines register `reg` whose current constant is known; remove it or turn
// it into a cheaper instruction (mov r,K -> inc/dec/add; push/pop pair; xor r,r ...). Returns the tuple to resume at.
TUPLE* __fastcall MdmRemoveOrModifyDef(TUPLE* t, SYM* reg)
{
    TUPLE* kv;
    TUPLE* dst;
    TUPLE* dreg;
    int c;
    TUPLE* prev;

    for (kv = SYM_KNOWN(reg); kv != 0 && kv->u.h.kind != TK_ICONST; kv = kv->u.leaf.pair)
        ;
    if (kv == 0)
        return 0;
    dst = t->u.instr.dst;
    if (dst->u.h.kind != TK_REG)
        return 0;
    dreg = dst->u.reg.reg;
    if (dreg != reg)
        return 0;
    c = (int)kv->u.icon.value;
    prev = t->u.ins.prev;
    switch (t->u.h.opcode) {
    case OP_MOV: {
        TUPLE* k = t->u.instr.src;
        TUPLE* copy;
        int d;
        if (k->u.h.kind != TK_ICONST || Speed != 0 || MdmCCUsed(t) != 0)
            return 0;
        d = (int)k->u.icon.value - c;
        if (d > 0x7f)
            return 0;
        if (d < -0x80)
            return 0;
        TupRemoveSrc(t, k);
        copy = TupCopy(t->u.instr.dst);
        copy->u.h.next = t->u.instr.src;
        t->u.instr.src = copy;
        if (d == -1)
            t->u.h.opcode = 0x1e;                            // dec
        else if (d == 1)
            t->u.h.opcode = 0x21;                            // inc
        else {
            TUPLE* imm;
            t->u.h.opcode = OP_ADD;
            TupAppendDst(t, TupMakePhysReg(R_FLAGS, 0x9000));
            imm = TupMakeIntConst(0x1004, d);
            imm->u.h.next = t->u.instr.src->u.h.next;
            t->u.instr.src->u.h.next = imm;
            return 0;
        }
        TupAppendDst(t, TupMakePhysReg(R_FLAGS, 0x9000));
        return 0;
    }
    case OP_POP: {
        TUPLE* v;
        if (prev->u.h.opcode != OP_PUSH)
            return 0;
        v = prev->u.instr.src;
        if (!(v->u.h.kind == TK_ICONST && (int)v->u.icon.value == c)) {
            if (v->u.h.kind != TK_REG || v->u.reg.reg != reg)
                return 0;
        }
        TupRemove(prev);
        {
            TUPLE* n = t->u.h.next;
            TupRemove(t);
            return n;
        }
    }
    case OP_ADD:                                             // add r, imm with r == 0: becomes mov r, imm
        if (c != 0 || MdmCCUsed(t) != 0)
            return 0;
        t->u.h.opcode = OP_MOV;
        TupRemoveSrc(t, t->u.instr.src);
        return 0;
    case 0x34:                                               // xor r, r  (r already 0 / 1)
        if (c == 0) {
            if (t->u.instr.src->u.h.kind != TK_REG || t->u.instr.src->u.reg.reg != reg)
                return 0;
            if (FWvmManagedNative != 0 && Wvm_flag == 0 && (dst->u.reg.sym->fl6 & 0x40) != 0)
                return 0;
            if (Speed != 0) {
                TUPLE* use = 0;
                TUPLE* def;
                TUPLE* other = 0;
                use = TupFindRegUseBB(t, reg, &use);
                if (use != 0) {
                    if (use->u.h.opcode == OP_MOV && use->u.instr.src == (TUPLE*)reg && (dst->u.leaf.lflags & 0x20) == 0)
                        use = TupFindRegUseBB(use, reg, &use);
                    def = TupFindRegDefExtendedBB(t, reg, &other);
                    if (def != 0 && def != t && other != 0 && other->u.h.kind == TK_REG) {
                        SYM* o = other->u.reg.reg;
                        SYM* r = dreg;
                        SYM* u = use->u.reg.reg;
                        if (!(o->offset <= r->offset && o->offset + o->size >= r->offset + r->size)) {
                            if (o->offset > u->offset || o->offset + o->size < u->offset + u->size)
                                return 0;
                        }
                    }
                }
            }
        remove_def:
            {
                TUPLE* n = t->u.h.next;
                TupRemove(t);
                return n;
            }
        }
        if (c != 1 || t->u.instr.src->u.h.kind != TK_REG || t->u.instr.src->u.reg.reg != reg)
            return 0;
        if (prev->u.h.opcode != 0x21 || prev->u.instr.dst->u.h.kind != TK_REG || prev->u.instr.dst->u.reg.reg != reg)
            return 0;
        /* fall out: both instructions are removed */
        TupRemove(prev);
        {
            TUPLE* n = t->u.h.next;
            TupRemove(t);
            return n;
        }
    default:
        return 0;
    }
}

// 0x10c57f10 MdmCheckTupleForParamRef: does the instruction touch a parameter?
int __fastcall MdmCheckTupleForParamRef(TUPLE* t)
{
    TUPLE* l = t->u.instr.src;
    int onDst = 0;

    for (;;) {
        SYM* s = 0;
        if (l == 0) {
            if (onDst++)
                return 0;
            l = t->u.instr.dst;
            if (l == 0)
                return 0;
        }
        switch (l->u.h.kind) {
        case TK_SYM: case TK_DATAADDR:
            s = l->u.sym.u.sym;
            if (s->base->kind == SK_PARAM)
                return 1;
            break;
        case TK_EA: case TK_INDIR:
            s = l->u.mem.sym;
            if (s != 0 && s->base->kind == SK_PARAM)
                return 1;
            break;
        }
        l = l->u.h.next;
    }
}

// The operand tuples (src chain after dst chain, as the scans in MdmDetermineDoubleAlignAndFpo walk them)
static TUPLE* EhPushStateStream(TUPLE* t)
{
    char* x = SSR_FIELD(t->u.eh.aux, 4, char*);
    char* y = SSR_FIELD(x, 0x34, char*);
    BLOCK** z = SSR_FIELD(y, 8, BLOCK**);
    return (*z)->first;
}

// 0x10c57f80 MdmDetermineDoubleAlignAndFpo: scan the function's instructions, weighted by block frequency, to
// decide whether it uses doubles (-> 8-byte stack alignment) and whether FPO is allowed
void __fastcall MdmDetermineDoubleAlignAndFpo(FUNC* f)
{
    SSR_FUNC* ent = f->entry;
    int dbl2int = DoubleToIntCount;
    int dblArgs = 0;                     // weighted count of 8-byte (non-double) accesses and big block moves
    int dblLocals = 0;                   // weighted count of double accesses
    int sawBlockMove = 0;
    int hasAddrTakenDouble = 0;
    SYMPOOL* pool;
    SYM* sy;
    BLOCK* b;

    f->flags &= ~0x40;
    f->flags2 &= 0xfffbfc7f;
    DoubleAlignThreshold = 0;
    FMdmFormalsUsed = 0;
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next)
        for (sy = pool->slot; sy < pool->bump; sy++)
            if (sy->kind != SK_FREE && sy->kind == SK_AUTO && (sy->fl5 & 2) != 0) {
                hasAddrTakenDouble = 1;
                break;
            }

    b = FIRSTBLK(f);
    if (b != 0) {
        for (; b != 0; b = NEXTBLK(b)) {
            int w;
            TUPLE* t;

            // block weight: 10^freq (PGO count bucket when instrumented, else the static estimate)
            if (PogoFlag == 2) {
                if (b->count == 0)
                    w = 0;
                else {
                    int i;
                    for (i = 0; PogoCountSegment[i] < b->count; i++)
                        ;
                    w = 1;
                    for (; i > 0; i--)
                        w *= 10;
                }
            }
            else {
                int e = b->f17e;
                w = 1;
                if (e < 0)
                    w = 0;
                else
                    for (; e > 0; e--)
                        w *= 10;
            }
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                TUPLE* l;
                int onSrc = 0;

                if ((t->u.h.iflags & 1) == 0)
                    continue;
                for (l = t->u.instr.dst; ; l = l->u.h.next) {
                    unsigned lk;
                    SYM* s;
                    SYM* base;
                    unsigned ty;
                    if (l == 0) {
                        if (onSrc)
                            break;
                        l = t->u.instr.src;
                        onSrc = 1;
                        if (l == 0)
                            break;
                    }
                    lk = l->u.h.kind;
                    switch (lk) {
                    case TK_REG: case TK_SYM: case TK_DATAADDR:
                        s = l->u.sym.u.sym;
                        break;
                    case TK_EA: case TK_INDIR:
                        s = l->u.mem.sym;
                        break;
                    default:
                        goto dflt;
                    }
                    if (s == 0)
                        goto dflt;
                    base = s->base;
                    if (base->kind == SK_PARAM) {
                        if (!(((f->flags2 & 0x10) != 0 && base->ssr != 0 && (SYM*)base->ssr == (SYM*)ReturnAddr)
                              || ((f->flags2 & 0x20) != 0 && base->ssr != 0 && (SYM*)base->ssr == (SYM*)Eflags))) {
                            TUPLE* fm;
                            for (fm = FIRSTBLK(f)->first; fm != 0 && fm->u.h.kind != TK_ENTRY; fm = fm->u.h.next)
                                ;
                            fm = (TUPLE*)fm->u.ins.x24.formals;
                            while (fm->u.reg.sym->base != base)
                                fm = fm->u.h.next;
                            if (fm->u.h.kind == TK_REG)
                                goto dflt;
                        }
                        FMdmFormalsUsed = 1;
                        goto dflt;
                    }
                    if (lk == TK_REG)
                        goto dflt;
                    if (base->kind == SK_GLOBAL || base->kind == SK_GLOBAL8)
                        goto next;
                    if (base->kind != SK_AUTO && base->kind != SK_TMP)
                        goto dflt;
                    if (lk == TK_DATAADDR) {
                        unsigned cls = (u16)base->ty >> 12;
                        if (cls == 5 || cls == 0xe)
                            ty = base->ty;
                        else {
                            SSR* sr = base->ssr;
                            if (sr != 0 && sr->cls == 1 && (sr->attr & 0x40000) != 0 && SSR_FIELD(sr, 99, int) == 8)
                                ty = 0x5008;
                            else if (cls != 6 && cls != 7)
                                goto next;
                            else
                                ty = base->ty;
                        }
                    }
                    else
                        ty = l->u.h.type;
                    if (TY_SIZE(ty) == 8) {
                        if ((ty & 0xf000) != 0xe000)
                            goto count_local;
                        dblArgs += w;                         // (an 8-byte SSE2 double)
                        goto next;
                    }
                    if ((TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) && base->size > 7) {
                        if ((base->size & 0x80000007) != 0)
                            goto dflt;
                        sawBlockMove = 1;                    // an 8-multiple block: aligned copies help
                        goto next;
                    }
                dflt:
                    if ((l->u.h.type == 0x5008 || l->u.h.type == (TY)0xe008) && lk == TK_INDIR) {
                        if (l->u.h.opcode == OPBASED && l->u.mem.base->u.h.kind == TK_REG
                            && (SYM*)l->u.mem.base->u.reg.reg == &RegSym[R_ESP]) {
                            dbl2int += w;
                            goto next;
                        }
                        if (hasAddrTakenDouble)
                            goto count_local;
                    }
                    goto next;
                count_local:
                    dblLocals += w;
                next:
                    ;
                }
                {
                    unsigned op = t->u.h.opcode;
                    if ((op == 0x1c2 || op == 0x1bf) && TY_SIZE(t->u.h.type) == 4
                        && ((1 << (t->u.instr.src->u.h.next->u.h.kind & 0x1f)) & 6) != 0
                        && t->u.instr.src->u.h.next->u.sym.u.sym->def != 0) {
                        TUPLE* d;
                        for (d = t->u.ins.prev; d != 0; d = d->u.ins.prev)
                            if ((d->u.h.iflags & 1) != 0 && TupFindDstSym(d, 0) != 0)
                                break;
                        if (d != 0 && d->u.h.opcode == OP_LEA && d->u.instr.src->u.h.kind == TK_DATAADDR
                            && d->u.instr.src->u.sym.u.sym->kind == SK_AUTO && d->u.instr.src->u.sym.u.sym->size > 0x40)
                            dblArgs += (d->u.instr.src->u.sym.u.sym->size / 8) * w;
                    }
                    if (op == 0x2db && (f->flags2 & 0x40000) == 0) {
                        TUPLE* c;
                        int found = 0;
                        for (c = EhPushStateStream(t); c != 0; c = c->u.h.next)
                            if ((c->u.h.iflags & 1) != 0 && MdmCheckTupleForParamRef(c) != 0) {
                                found = 1;
                                break;
                            }
                        f->flags2 = (f->flags2 & ~0x40000) | (found << 18);
                    }
                    if (t->u.h.kind == TK_TUPLIST && op == OPTUPLIST) {
                        TUPLE* c;
                        unsigned found = 0;
                        for (c = t->u.tl.list; c != 0; c = c->u.h.next)
                            if ((c->u.h.iflags & 1) != 0 && MdmCheckTupleForParamRef(c) != 0) {
                                found = 1;
                                break;
                            }
                        FMdmFormalsUsed |= found;
                    }
                }
            }
        }
        if (sawBlockMove || dblLocals != 0 || dblArgs != 0)
            FuHasDoubles = 1;
        else
            FuHasDoubles = 0;
    }
    else
        FuHasDoubles = 0;

    if (Globopt_flag != 0 && FWvmSafe == 0 && Speed != 0 && dbl2int != 0)
        f->flags2 |= 0x200;

    /* decide FPO / double alignment */
    if (Fpo_flag == 0 && (ent->cg == 0 || (ent->cg->flags & 0x80000) == 0))
        return;
    if ((f->flags & 0x300) != 0 || (f->flags2 & 0x20) != 0 || (ent->flags & 0x1000) != 0 || (f->flags & 0x100000) != 0)
        return;
    if ((f->flags & 0x40000) != 0 && (f->flags2 & 0x40000) != 0 && (FUNC_FRAMEFL(f) & 1) != 0)
        return;
    if (FASMEBPMod != 0 || FASMHasFlow != 0)
        return;
    f->flags = (f->flags & ~0x40) | ((Fpo_flag << 6) & 0x40);
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        return;
    {
        unsigned score = dblLocals + dblArgs + dbl2int * 3;
        CGNODE* hint = ent->cg;
        if ((f->flags & 0x20000000) == 0) {
            if (!(Globopt_flag != 0 && FWvmSafe == 0 && Speed != 0)
                && (hint == 0 || (hint->flags & 0x80000) == 0))
                return;
            if (hint != 0 && (hint->flags & 0x200000) != 0 && (hint->flags & 0x80000) == 0)
                return;
            if ((f->flags & 0x40000) != 0 && (f->flags2 & 0x40000) != 0)
                return;
            if (((Module->flags454 >> 1) & 1) == 0)
                return;
            if ((hint == 0 || (hint->flags & 0x80000) == 0) && score < 0xfa
                && (FMdmFormalsUsed != 0 || score < 0x10)) {
                if (score > 0xe)
                    DoubleAlignThreshold = score;
                return;
            }
            f->flags2 |= 0x180;
        }
        if (SSR_FIELD(ent, 0x44, u32) == 0 || FMdmFormalsUsed == 0) {          // (SSR+0x44: callee-pop size)
            if ((Module->flags44c & 0x20000) == 0 || SSR_FIELD(f, 0x5c, int) == 0)
                return;
        }
        f->flags &= ~0x40;
    }
}

// 0x10c58700 MdmChangeTupSymAlign: force 8-byte alignment on the symbol behind `leaf` and mark the function
void __fastcall MdmChangeTupSymAlign(TUPLE* leaf, int unused)
{
    SSR* ssr;
    SYM* sy;
    int log;
    unsigned a;

    sy = leaf->u.sym.u.sym;
    ssr = sy->ssr;
    if (ssr != 0) {
        SYM* eq;
        log = 0;
        for (a = 8; a != 0; a >>= 1)                    // log2(8) + 1
            log++;
        ssr->attr ^= (((unsigned char)log << 25) ^ ssr->attr) & 0x1e000000;
        eq = ssr->sym;
        if (eq != 0)
            SymChangeAlignment(eq->base, (u8)(((ssr->attr >> 25) & 0xf) + 1));
        ssr->attr2 |= 0x10;
    }
    Function->flags |= 0x20000000;
    do {
        sy->fl7 |= 0x10;
        sy = sy->equivNext;
    } while (sy != 0);
}

// 0x10c58770 MdmCanPromoteTupSym: can the symbol used by this leaf be 8-aligned (a plain local or param of its own)?
int __fastcall MdmCanPromoteTupSym(FUNC* f, TUPLE* leaf)
{
    SYM* sy;
    SSR* ssr;

    if (((1 << leaf->u.h.kind) & 0xe) == 0)
        return 0;
    sy = leaf->u.sym.u.sym;
    if (PromoteAlignChecked != 0 && CanPromoteAlign == 0)
        return 0;
    if (sy->base->ssr == 0 || sy->base != sy || sy->offset != 0)
        return 0;
    ssr = sy->ssr;
    if (ssr == 0 || sy->kind != SK_AUTO)
        return 0;
    if ((ssr->cls != 1 || (ssr->attr & 0x40000) == 0) && TY_CLASS(sy->ty) != 6 && TY_CLASS(sy->ty) != 7)
        return 0;
    if ((ssr->attr2 & 0x10) != 0 && (1ULL << ((ssr->attr >> 25) & 0xf)) != 0x10)
        return 0;
    return 1;
}

// 0x10c58810 MdmDeterminePromoteAlign: decide whether enough block moves will use XMM to justify promoting locals to 16-byte alignment
__declspec(noinline) int __fastcall MdmIsFPOLegal(FUNC* f);
void __fastcall MdmDeterminePromoteAlign(FUNC* f)
{
    unsigned total = 0;
    int hasParams;
    BLOCK* b;
    TUPLE* pe;
    CGNODE* hint;

    CanPromoteAlign = 0;
    if (!MdmIsFPOLegal(f))
        return;
    if ((f->flags & 0x40000) != 0 && (f->flags2 & 0x40000) != 0)
        return;
    if ((~(Module->flags454 >> 1) & 1) == 0)
        return;
    hint = f->entry->cg;
    if ((f->flags & 0x20000000) != 0 || (hint != 0 && (hint->flags & 0x80000) != 0)) {
        CanPromoteAlign = 1;
        return;
    }
    b = FIRSTBLK(f);
    for (pe = b->first->u.h.next; pe != 0 && pe->u.h.kind != TK_ENTRY; pe = pe->u.h.next)
        ;
    hasParams = (pe != 0 && pe->u.ins.x24.formals != 0);
    for (; b != 0; b = NEXTBLK(b)) {
        int w = 1, e = b->f17e;
        TUPLE* t;
        if (e < 0)
            w = 0;
        else
            for (; e > 0; e--)
                w *= 10;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) != 0) {
                int n = 0, sz = 0;
                CgiBlkMovUseXmm(t, 0, 0, 0, 0, &sz, &n, 1);
                if (n > 0 && sz > 4) {
                    if (hasParams)
                        return;
                    total += n * w;
                    if (total >= 2) {
                        CanPromoteAlign = 1;
                        return;
                    }
                }
            }
        }
    }
}

// 0x10c58980 MdmWillUseEbxConservative: will the function need an EBX frame base (dynamic alignment)?
int __fastcall MdmWillUseEbxConservative(FUNC* f)
{
    u8 old = FUNC_FRAMEFL(f) & 1;
    u8 cur;
    int result = 0;

    if ((f->flags & 0x20000000) != 0 || (f->flags2 & 0x100) != 0 || (f->flags2 & 0x80) != 0)
        FUNC_FRAMEFL(f) |= 1;
    cur = FUNC_FRAMEFL(f);
    if ((cur & 1) != 0) {
        CGNODE* hint = f->entry->cg;
        if (Fpo_flag != 0 || (hint != 0 && (hint->flags & 0x80000) != 0)) {
            if (MdmIsFPOLegal(f))
                goto done;
        }
        result = 1;
    }
done:
    FUNC_FRAMEFL(f) = ((cur ^ old) & 1) ^ cur;               // restore the caller's bit 0
    return result;
}

// 0x10c58a20 MdmIsFPOLegal
int __fastcall MdmIsFPOLegal(FUNC* f)
{
    if ((f->flags & 0x300) == 0 && (f->flags2 & 0x20) == 0 && (f->entry->flags & 0x1000) == 0
        && (f->flags & 0x100000) == 0
        && ((f->flags & 0x40000) == 0 || (f->flags2 & 0x40000) == 0 || (FUNC_FRAMEFL(f) & 1) == 0))
        return FASMEBPMod == 0 ? FASMHasFlow == 0 : 0;
    return 0;
}

// 0x10c58a80 MdmCanDoubleAlign
unsigned __fastcall MdmCanDoubleAlign(FUNC* f)
{
    if ((f->flags & 0x40000) != 0 && (f->flags2 & 0x40000) != 0)
        return 0;
    return ~(Module->flags454 >> 1) & 1;
}

// 0x10c58ab0 data_cache_opt: round up the size of large data objects to a multiple of the cache line (32)
void __fastcall data_cache_opt(DATALIST* p)
{
    for (; p != 0; p = p->next) {
        if (p->ssr != 0 && p->seg->size >= 0x1000) {
            SSR* sg = p->ssr->seg;
            unsigned size = SSR_FIELD(sg, 0x1c, unsigned);
            int rem = (int)(size & 0x80001fff);
            if (rem < 0)
                rem = (int)((rem - 1) | 0xffffe000) + 1;
            rem /= 2;
            if ((rem + ((rem >> 31) & 0x1f)) >> 5 == 0 && (int)size >= 0x1000)
                SSR_FIELD(sg, 0x1c, unsigned) = (size - rem) + 0x20;
        }
    }
}

// 0x10c58b20 MdmQuerySideEffect: does this instruction have an effect other than its dst register?
int __fastcall MdmQuerySideEffect(TUPLE* t)
{
    if ((Opcode_dope[t->u.h.opcode] & 0xc0000000) != 0)
        return 1;
    switch (t->u.h.opcode) {
    default:
        return 0;
    case 7: case 10: case 0xb: case 0x36: case 0x39: case 0x65: case 0x66: case 0x67: case 0x72:
    case 0x78: case 0x8e: case 0x9c: case 0xab: case 0xb2: case 0xb3: case 0xdb: case 0xdc: case 0xdd:
        return 1;
    }
}

// Leaf is a temp SYM that has no single def ("tv"): the kind of register/symbol leaf the copy pass tracks.
static SYM* ShTemp(TUPLE* l)
{
    SYM* s;

    if (l == 0 || ((1u << l->u.h.kind) & 6) == 0)
        return 0;
    s = l->u.sym.u.sym;
    return (s->kind == SK_TMP && s->def == 0) ? s : 0;
}

// 0x10c58c40 MdmSuperHack: copy propagation of single-use temps through `mov tmp, x` (and the matching
// cmp/sub rewrites) over the whole function, tracked with three sparse bit vectors keyed by SYM.key.
// [first draft: bit-vector set algebra of the first pass is approximated; the replacement passes follow the binary]
void __fastcall MdmSuperHack(FUNC* f)
{
    SBV* defd = SbvCreate(7);               // temps defined so far
    SBV* used = SbvCreate(7);               // temps read before redefinition
    SBV* cand = SbvCreate(7);               // temps that are candidates for replacement
    struct SHCAND { unsigned key; TUPLE* src; TUPLE* def; struct SHCAND* next; } *cl = 0;
    TUPLE* t;
    TUPLE* end = f->fg->g.last ? ((BLOCK*)f->fg->g.last)->end : 0;
    TUPLE* nx;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        unsigned k = t->u.h.kind;
        TUPLE* l;
        if (k == TK_LABEL || (((1u << k) & 0x140000) != 0)) {   // label / branch / switch: block boundary
            SbvOr(used, defd);
            SbvOr(cand, used);
        }
        else if ((t->u.h.iflags & 1) != 0) {
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                SYM* s = ShTemp(l);
                if (s == 0) {
                    if (l->u.h.kind == TK_INDIR) {          // address registers of a memory operand are plain uses
                        TUPLE* a = l->u.mem.base;
                        TUPLE* x = l->u.mem.index;
                        SYM* sa = ShTemp(a);
                        SYM* sx = ShTemp(x);
                        if (sa != 0) { SbvClrBit(cand, sa->key); SbvSetBit(sa->key, used); }
                        if (sx != 0) { SbvClrBit(cand, sx->key); SbvSetBit(sx->key, used); }
                    }
                    continue;
                }
                if (!SbvTestBit(defd, s->key)) {
                    TUPLE* d = t->u.instr.dst;
                    if ((l->u.leaf.lflags & 0x40) == 0 && (l->u.leaf.lflags2 & 8) == 0 && (l->u.h.type & 0xf000) != 0x5000
                        && s->base->equivNext == 0 && l->u.h.kind != TK_REG && !SbvTestBit(used, s->key)
                        && d != 0 && d->u.h.kind == TK_REG) {
                        struct SHCAND* c = (struct SHCAND*)getmem(7, sizeof(*c));
                        SbvSetBit(s->key, cand);
                        c->key = s->key; c->src = d; c->def = t; c->next = cl;
                        cl = c;
                    }
                }
                else
                    SbvClrBit(cand, s->key);
                SbvSetBit(s->key, used);
            }
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                SYM* s = ShTemp(l);
                if (s != 0) {
                    SBVNODE* n;
                    for (n = cand->head; n != 0; n = n->next)
                        if ((s->key & ~63u) <= n->base) {
                            if (n->base == (s->key & ~63u) && (BIT_masks[s->key & 63] & n->bits) != 0)
                                SbvClrBit(cand, s->key);
                            break;
                        }
                    SbvSetBit(s->key, defd);
                }
            }
        }
    }
    if (cand->head != 0) {
        for (t = FIRSTBLK(f)->first; t != end; t = nx) {
            TUPLE* l;
            nx = t->u.h.next;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                SYM* s = ShTemp(l);
                SBVNODE* n;
                struct SHCAND* c;
                TUPLE* m;
                if (s == 0)
                    continue;
                for (n = cand->head; n != 0 && n->base < (s->key & ~63u); n = n->next)
                    ;
                if (n == 0 || n->base != (s->key & ~63u) || (BIT_masks[s->key & 63] & n->bits) == 0)
                    continue;
                if (l->u.h.kind == TK_REG)
                    continue;
                for (c = cl; c->key != s->key; c = c->next)
                    ;
                m = c->def;
                if (m->u.h.opcode == OP_MOV) {
                    if (ItfUseOrDefInRange(nx, m->u.ins.prev, c->src) == 0 && ItfKilledInRange(nx, m->u.ins.prev, l) == 0) {
                        TupReplaceDst(t, l, c->src);
                        if (nx == m)
                            nx = nx->u.h.next;
                        m->u.ins.prev->u.h.next = m->u.h.next;
                        m->u.h.next->u.ins.prev = m->u.ins.prev;
                        TupFree(m);
                        SbvClrBit(cand, s->key);
                        continue;
                    }
                }
                {
                    TUPLE* s0 = t->u.instr.src;
                    if (s0->u.h.next == 0 && s0->u.h.kind == TK_REG && t->u.h.opcode == OP_MOV
                        && ItfUseOrDefInRange(nx, m->u.ins.prev, s0) == 0 && ItfKilledInRange(nx, m->u.ins.prev, l) == 0) {
                        TupReplaceSrc(m, TupFindSrcSym(m, 0), s0);
                        TupRemove(t);
                    }
                }
            }
        }
    }
    /* final pass: `mov a, imm` right after `mov b, imm2` with equal immediates reuses the earlier register */
    {
        TUPLE* cur;
        nx = FIRSTBLK(f)->first;
        while (nx != end) {
            TUPLE* pv;
            cur = nx;
            nx = cur->u.h.next;
            pv = cur->u.instr.dst ? cur->u.ins.prev : 0;
            if (cur->u.h.opcode == OP_MOV && pv != 0 && (pv->u.h.iflags & 1) != 0 && pv->u.h.opcode == OP_MOV
                && cur->u.instr.src->u.h.kind == TK_ICONST && pv->u.instr.src->u.h.kind == TK_ICONST
                && TupCmpLeafs(cur->u.instr.dst, pv->u.instr.dst) == 0 && !TupQuerySideEffectDst(cur)) {
                if (pv->u.instr.src->u.icon.value == cur->u.instr.src->u.icon.value) {
                    nx = cur->u.h.next;
                    TupRemove(cur);
                }
                else
                    TupReplaceSrc(cur, cur->u.instr.src, TupCopy(pv->u.instr.dst));
            }
        }
    }
}

// 0x10c592a0 MdmAddToGenSet: add the allocatable registers used by `t` to the GEN set at gen->regs
void __fastcall MdmAddToGenSet(TUPLE* t, GENSET* gen)
{
    TUPLE* l = t->u.instr.src;
    int onDst = 0;

    for (;;) {
        if (l == 0) {
            if (onDst++)
                return;
            l = t->u.instr.dst;
            if (l == 0)
                return;
        }
        if (l->u.h.kind == TK_REG) {
            unsigned r = l->u.reg.sym->base->key;
            if ((RegAttrib[r] & 1) != 0)
                gen->regmask |= 1u << (r & 31);
        }
        else if (l->u.h.kind == TK_REGSET) {
            SBVITER it;
            unsigned r = SbvNextEx((SBV*)l->u.set.value, &it);
            while (r != 0xffffffff) {
                if ((RegAttrib[r] & 1) != 0)
                    gen->regmask |= 1u << (r & 31);
                r = SbvNextEx(0, &it);
            }
        }
        l = l->u.h.next;
    }
}

// 0x10c593d0 MdmSaveAndRestoreCallees: force callee-saved registers to be saved/restored when the frame needs it
void __fastcall MdmSaveAndRestoreCallees(FUNC* f)
{
    if ((f->entry->flags & 0x400) == 0) {
        if ((f->entry->flags & 0x1000) != 0 || (f->flags & 0x100000) != 0 || EnC_build != 0) {
            if (f->paramFrameReg != &RegSym[R_EBP])           // &DAT_10d0a0f0
                CalleeUsedEbx = 1;
            CalleeUsedEsi = 1;
            CalleeUsedEdi = 1;
        }
        fRiscCallees = 0;
    }
}

// 0x10c59420 MdmAllowFlexParams: may parameters be passed in registers (/Gr-style flex params)?
__declspec(noinline) int __fastcall MdmAllowFlexParams(FUNC* f)
{
    SSR_FUNC* ent = f->entry;

    if (Globopt_flag == 0 || FWvmSafe != 0 || (ent->flags & 0x2400) != 0 || (SSR_FIELD(ent, 0x50, u8) & 4) != 0)
        return 0;
    if (MscInlineAsmAssumesCallingConvention(f, ent) != 0)
        return 0;
    SSR_FIELD(ent, 0xb4, u32) = 1;
    return 1;
}

// 0x10c59460 MdmFlexParams: assign parameters to registers (flex params): mark the symbols that must stay on the
// stack, then walk the entry block's moves from the incoming parameter list and give each candidate a register.
// [first draft: faithful skeleton; the allocation loop's bit-vector bookkeeping is condensed]
void __fastcall MdmFlexParams(FUNC* f)
{
    SSR_FUNC* ent = f->entry;
    TUPLE* pe;
    SBV* excluded;          // registers that cannot hold a parameter
    SBV* taken;             // registers handed out so far
    SBV* mustStack;
    unsigned n;
    int regsLeft;           // byte-addressable registers still free (eax/ecx/edx/ebx)
    FLEXCAND* head = 0;
    FLEXCAND* tail = 0;
    unsigned nAlloc = 0;
    TUPLE* t;
    SYMPOOL* pool;
    SYM* s;
    TUPLE* l;

    if (SSR_FIELD(ent, 0xb4, u32) == 0 || (PogoFlag == 2 && PogoLinkOrderIndex == 0))
        return;
    for (pe = FIRSTBLK(f)->first; pe != 0 && pe->u.h.kind != TK_ENTRY; pe = pe->u.h.next)
        ;
    if (pe->u.ins.x24.formals == 0)
        return;

    /* clear the "seen once"/"multi use" marks on every symbol and the stack-passing registers */
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next)
        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE) {
                s->fl6 &= 0xfd;
                SSR_FIELD(s, 0x35, u8) = 0;
            }
    RegSym[R_EBX].fl6 &= 0xfd;                               // DAT_10d0a0f6 / 1b6 / 216 / 276
    RegSym[R_EBP].fl6 &= 0xfd;
    RegSym[R_ESI].fl6 &= 0xfd;
    RegSym[R_EDI].fl6 &= 0xfd;
    excluded = SbvCreate(5);

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        if (t->u.h.kind == TK_LABEL)
            *(u8*)&t->u.ins.f1e = SSR_FIELD(t->u.ins.x24.label->tuple, 0x3b, u8);   // [uncertain operand]
        if ((t->u.h.iflags & 1) == 0)
            continue;
        for (l = t->u.instr.src; l != 0; l = l->u.h.next) {      // symbol operands: mark once, then "used twice"
            if (l->u.h.kind == TK_SYM) {
                SYM* sy = l->u.sym.u.sym->base;
                if ((sy->fl6 & 2) == 0)
                    sy->fl6 |= 2;
                else
                    SSR_FIELD(sy, 0x35, u8) = 1;
            }
            else if (l->u.h.kind == TK_DATAADDR)
                SSR_FIELD(l->u.sym.u.sym->base, 0x35, u8) = 1;
        }
        for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
            if (l->u.h.kind == TK_REG) {
                SYM* rb = l->u.reg.reg->base;
                if ((RegAttrib[rb->key] & 1) != 0) {
                    if ((rb->fl6 & 2) == 0)
                        rb->fl6 |= 2;
                    else
                        SbvSetBit(rb->key, excluded);
                }
            }
            else if (l->u.h.kind == TK_REGSET)
                SbvOr((SBV*)l->u.set.value, excluded);
        }
    }
    if (ReturnAddr != 0)
        SSR_FIELD(ReturnAddr->sym, 0x35, u8) = 1;
    if (Eflags != 0)
        SSR_FIELD(Eflags->sym, 0x35, u8) = 1;
    {
        int sse = (SSR_FIELD(Module, 0x450, int) == 3 || SSR_FIELD(Module, 0x450, int) == 2);
        n = 0;
        for (l = pe->u.ins.x24.formals; l != 0; l = l->u.h.next, n++) {
            unsigned ty;
            SYM* base;
            if (l->u.h.kind == TK_SYMSET || l->u.h.kind == TK_REGSET || (l->u.leaf.lflags & 0x20) != 0
                || (l->u.h.kind == TK_REG && l->u.reg.sym->kind == SK_REG) || (ty = TY_CLASS(l->u.h.type)) == 0xc
                || ty == 0xd || ty == 0xe || ty == 0xf)
                continue;
            base = l->u.reg.sym->base;
            if ((base->fl5 & 2) != 0 || n > 9 || (MdmCanAlloRegType(l->u.h.type) == 0 && (ty != 5 || !sse || n > 7)))
                SSR_FIELD(base, 0x35, u8) = 1;
        }
    }
    taken = SbvCreate(5);
    mustStack = SbvCreate(5);
    SbvSetBit(6, taken);                                         // ebp is never available (bit 0x40 = reg 6)
    regsLeft = 3;
    if (MdmWillUseEbxConservative(f) != 0 || FHasMustAlign != 0) {
        regsLeft = 2;
        SbvSetBit(4, taken);                                     // ebx
    }
    if (PogoFlag == 1 && (SSR_FIELD(ent, 0xb0, u8) & 0x10) != 0)
        SbvSetBit(1, taken);
    ent->frameSize = FUNC_FRAMEEXTRA(f) + ((3 - Alloc_local) & ~3);
    if (StackCheck != 0 || StackThreshold <= ent->frameSize || (f->flags & 0x140000) != 0
        || (ent->flags & 0x1000) != 0 || ((Module->flags44c & 0x20000) != 0 && FUNC_COUNTER54(f) != 0))
        SbvSetBit(1, taken);                                     // eax is the chkstk register

    /* walk the leading moves of the entry block that read incoming parameters */
    {
        TUPLE* cur = pe->u.h.next;                               // first instruction after TK_ENTRY
        TUPLE* nxt;
        unsigned kind = cur->u.h.kind;
        if (kind != 0x10) {
            do {
                if (kind == 0x19 || nAlloc > 3)
                    break;
                nxt = cur->u.h.next;
                if (cur->u.h.kind == TK_LABEL && cur->u.sym.u.ssr->subcls != 0)
                    break;
                if ((cur->u.h.iflags & 1) != 0) {
                    unsigned op = cur->u.h.opcode;
                    if (op == OP_MOV || op == 0x38 || (op >= 0xc2 && op <= 0xc5) || op == 0xd0) {
                        TUPLE* d = cur->u.instr.src;
                        if (d->u.h.kind == TK_SYM && d->u.sym.u.sym->base->kind == SK_PARAM
                            && SSR_FIELD(d->u.sym.u.sym->base, 0x35, u8) == 0
                            && cur->u.instr.dst->u.h.kind == TK_REG && d->u.sym.u.sym->base == d->u.sym.u.sym) {
                            unsigned r = cur->u.instr.dst->u.reg.reg->base->key;
                            TUPLE* prm = MdmGetParam(pe, cur->u.instr.src);
                            SYM* rs = RegSym[r].base;
                            while (!(((prm->u.h.type & 0xfff) * 8 == rs->size) && rs->offset == 0))
                                rs = rs->equivNext;
                            if (!SbvTestBit(taken, r)
                                && ((RegAttrib[r] & 1) == 0 || !SbvTestBit(excluded, r))
                                && ((r != 0 && r < 5) == 0 && (r - 9) > 3 || regsLeft != 0)) {
                                MdmAllocateFlexParam(f, pe, cur, r, rs, 0);
                                SbvSetBit(r, mustStack);
                                SbvSetBit(r, taken);
                                if ((r != 0 && r < 5) || (r - 9) < 4)
                                    regsLeft--;
                                nAlloc++;
                                goto next;
                            }
                            /* otherwise remember it as a candidate for a later pass */
                            {
                                FLEXCAND* c = (FLEXCAND*)getmem(5, 0);
                                if (tail != 0)
                                    tail->next = c;
                                else
                                    head = c;
                                tail = c;
                                c->tuple = cur;
                                c->regs = SbvCreateFrom(taken);
                            }
                        }
                    }
                    else if (op == 0x125 || op == 0x268 || op == 0x189 || op == 0x269) {
                        TUPLE* d = cur->u.instr.src;
                        if (d->u.h.kind == TK_SYM && d->u.sym.u.sym->base->kind == SK_PARAM
                            && SSR_FIELD(d->u.sym.u.sym->base, 0x35, u8) == 0
                            && cur->u.instr.dst->u.h.kind == TK_REG && (cur->u.h.type & 0xf000) == 0xe000
                            && (cur->u.h.type & 0xfff) < 9
                            && !SbvTestBit(taken, cur->u.instr.dst->u.reg.reg->base->key))
                            MdmAllocateXmmFlexParam(cur, f, pe, cur->u.instr.dst->u.reg.reg->base->key);
                    }
                    else if (cur->u.h.kind == TK_BRANCH && TupHasBranchLabel(cur))
                        SSR_FIELD(cur->u.instr.src->u.sym.u.ssr, 0x33, TUPLE*)->u.h.type--;
                    for (l = cur->u.instr.src; l != 0; l = l->u.h.next)
                        if (l->u.h.kind == TK_SYM)
                            SSR_FIELD(l->u.sym.u.sym->base, 0x35, u8) = 1;
                    for (l = cur->u.instr.dst; l != 0; l = l->u.h.next) {
                        if (l->u.h.kind == TK_REG) {
                            unsigned r = l->u.reg.sym->base->key;
                            if ((RegAttrib[r] & 2) == 0)
                                SbvSetBit(r, taken);
                        }
                        else if (l->u.h.kind == TK_REGSET) {
                            SBVITER it;
                            unsigned r = SbvNextEx((SBV*)l->u.set.value, &it);
                            while (r != 0xffffffff) {
                                if ((RegAttrib[r] & 2) == 0)
                                    SbvSetBit(r, taken);
                                r = SbvNextEx(0, &it);
                            }
                        }
                        else if (l->u.h.kind == TK_SYM)
                            SSR_FIELD(l->u.sym.u.sym->base, 0x35, u8) = 1;
                    }
                }
            next:
                kind = nxt->u.h.kind;
                cur = nxt;
            } while (kind != 0x10);
            /* second chance for the deferred candidates */
            for (; head != 0 && nAlloc < 4; head = head->next) {
                unsigned r;
                SbvOr(head->regs, taken);
                for (r = 1; r < 9; r++) {
                    if ((RegAttrib[r] & 0xb) == 0 && !SbvTestBit(head->regs, r)
                        && ((r != 0 && r < 5) == 0 && (r - 9) > 3 || regsLeft != 0)) {
                        TUPLE* prm = MdmGetParam(pe, cur->u.instr.src);
                        SYM* rs = RegSym[r].base;
                        while (((prm->u.h.type & 0xfff) * 8 != rs->size) || rs->offset != 0)
                            rs = rs->equivNext;
                        MdmAllocateFlexParam(f, pe, head->tuple, r, rs, 1);
                        SbvSetBit(r, mustStack);
                        nAlloc++;
                        if ((r != 0 && r < 5) || (r - 9) < 4)
                            regsLeft--;
                        break;
                    }
                }
            }
        }
    }
    if ((SSR_FIELD(ent, 0xb4, u32) & ~1u) != 0 || SSR_FIELD(ent, 0xb8, u32) != 0) {
        for (l = pe->u.ins.x24.formals; l != 0; l = l->u.h.next) {
            if (l->u.h.kind != TK_SYMSET && l->u.h.kind != TK_REGSET && (l->u.leaf.lflags & 0x20) == 0
                && (l->u.h.kind != TK_REG || l->u.reg.sym->kind != SK_REG))
                l->u.reg.sym->base->ssr->flags &= ~0x800;
        }
        MscProcessParams(f, 0);
    }
    freememInl(5);
}

// 0x10c5a010 MdmAllocateFlexParam: pass parameter `mv`'s value in register `reg` (a pair `reg` / `regsym`)
void __fastcall MdmAllocateFlexParam(FUNC* f, TUPLE* pe, TUPLE* mv, int reg, SYM* regsym, int keepMove)
{
    int idx = 0;
    TUPLE* nm;
    TUPLE* use;
    int k;

    while (MdmFlexParamMap[idx] != reg)
        idx++;
    k = MdmParamNum(pe, mv->u.instr.src, reg);
    SSR_FIELD(f->entry, 0xb4, u32) |= idx << (k * 3 + 1);
    if (keepMove != 0 || mv->u.h.opcode != OP_MOV) {
        TY ty = mv->u.instr.src->u.h.type;
        TupReplaceSrc(mv, mv->u.instr.src, TupMakeReg(OPREG, ty, &RegSym[(int)regsym->key], &RegSym[(int)regsym->key]));
        keepMove = 1;
    }
    if (mv->u.ins.line != 0) {
        LineOffset = mv->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    nm = TupAlloc(TK_EHINSTR);
    nm->u.h.iflags |= 1;
    nm->u.h.opcode = 0x2d9;                                  // parameter-in-register marker
    nm->u.h.type = mv->u.h.type;
    nm->u.ins.line = LineOffset;
    use = keepMove ? mv->u.instr.src : mv->u.instr.dst;
    if ((1 << (use->u.h.kind & 0x1f) & 0x1ffe) != 0) {
        if ((use->u.leaf.lflags & 0x10) != 0)
            use = TupCopy(use);
        use->u.leaf.lflags |= 0x10;
    }
    nm->u.instr.dst = use;
    nm->u.ins.prev = mv->u.ins.prev;
    mv->u.ins.prev = nm;
    nm->u.h.next = mv;
    nm->u.ins.prev->u.h.next = nm;
    {
        TUPLE* l;
        for (l = nm->u.instr.dst; l != 0; l = l->u.h.next) {
            SYM* sy;
            if (((1 << (l->u.h.kind & 0x1f)) & 6) == 0 || (sy = l->u.sym.u.sym)->def == 0)
                continue;
            if (sy->base->equivNext == 0)
                sy->def = nm;
            else {
                SYM* e;
                for (e = sy->base; e != 0; e = e->equivNext)
                    if (e == sy || (e->offset < sy->size + sy->offset && sy->offset < e->size + e->offset))
                        e->def = nm;
            }
        }
    }
    if (keepMove == 0 && mv->u.h.opcode == OP_MOV) {
        mv->u.ins.prev->u.h.next = mv->u.h.next;
        mv->u.h.next->u.ins.prev = mv->u.ins.prev;
        TupFree(mv);
    }
    if ((RegAttrib[reg] & 1) != 0)
        RegUsed[reg] = 0;
    if (reg == 6)
        fEBPisParam = 1;
}

// 0x10c5a210 MdmAllocateXmmFlexParam: same for an XMM parameter (the register number arrives in eax)
void __fastcall MdmAllocateXmmFlexParam(TUPLE* mv, FUNC* f, TUPLE* pe, int xreg)
{
    TY ty = mv->u.h.type;
    SYM* rs = RegSym[xreg].base;
    int xoff = xreg - 0x53;
    int k;
    TUPLE* nm;
    TUPLE* src;
    TUPLE* l;

    while (((ty & 0xfff) * 8 != rs->size) || rs->offset != 0)
        rs = rs->equivNext;
    k = MdmParamNum(pe, mv->u.instr.src, rs->key);
    SSR_FIELD(f->entry, 0xb8, u32) |= xoff << ((k * 4) & 31);
    TupReplaceSrc(mv, mv->u.instr.src, TupMakeReg(OPREG, ty, &RegSym[(int)rs->key], &RegSym[(int)rs->key]));
    if (mv->u.ins.line != 0) {
        LineOffset = mv->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    nm = TupAlloc(TK_EHINSTR);
    nm->u.h.iflags |= 1;
    nm->u.h.opcode = 0x2d9;
    nm->u.h.type = ty;
    nm->u.ins.line = LineOffset;
    src = mv->u.instr.src;
    if ((1 << (src->u.h.kind & 0x1f) & 0x1ffe) != 0) {
        if ((src->u.leaf.lflags & 0x10) != 0)
            src = TupCopy(src);
        src->u.leaf.lflags |= 0x10;
    }
    nm->u.instr.dst = src;
    nm->u.ins.prev = mv->u.ins.prev;
    mv->u.ins.prev = nm;
    nm->u.h.next = mv;
    nm->u.ins.prev->u.h.next = nm;
    for (l = nm->u.instr.dst; l != 0; l = l->u.h.next) {
        SYM* sy;
        if (((1 << (l->u.h.kind & 0x1f)) & 6) == 0 || (sy = l->u.sym.u.sym)->def == 0)
            continue;
        if (sy->base->equivNext == 0)
            sy->def = nm;
        else {
            SYM* e;
            for (e = sy->base; e != 0; e = e->equivNext)
                if (e == sy || (e->offset < sy->size + sy->offset && sy->offset < e->size + e->offset))
                    e->def = nm;
        }
    }
}

// Insert an `emms` (opcode 0xe5) before/after `where` and legalize it (MdmWrnMMXFloatMixing)
static TUPLE* WrnMakeEmms(TUPLE* where, int after)
{
    TUPLE* e = TupAlloc(TK_INSTR);

    e->u.h.iflags |= 1;
    e->u.h.kind = TK_INSTR;
    e->u.h.opcode = 0xe5;
    e->u.h.type = 0x8000;
    e->u.instr.dst = 0;
    e->u.instr.src = 0;
    TupAppendSrcInstrMemRefRegs(e);
    if (after) {
        e->u.h.next = where->u.h.next;
        where->u.h.next = e;
        e->u.ins.prev = where;
        e->u.h.next->u.ins.prev = e;
    }
    else {
        e->u.ins.prev = where->u.ins.prev;
        where->u.ins.prev = e;
        e->u.h.next = where;
        e->u.ins.prev->u.h.next = e;
    }
    e->u.ins.line = (u16)LineOffset;
    LoLegalizeTuple(e);
    return e;
}

// 0x10c5a390 MdmWrnMMXFloatMixing: warn where MMX state is live across x87 use without an emms, and insert the emms
// where it is legal to
void __fastcall MdmWrnMMXFloatMixing(FUNC* f)
{
    BLOCK* b;
    BLOCK* first;
    TUPLE* t;
    int changed;
    int seen = 0;
    struct WRNEXIT { struct WRNEXIT* next; TUPLE* t; } *exits = 0, *w;

    FgBuildFlowGraph(f);
    first = FIRSTBLK(f);
    // split the entry block after OPPROLOGEND so the marker ends the first block
    for (t = first->first->u.h.next; t != 0 && t->u.h.kind != TK_BLOCK; t = t->u.h.next)
        if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == OPPROLOGEND)
            break;
    if (t != 0 && t->u.h.kind != TK_BLOCK) {
        BLOCK* nb = FgSplitBlock(f, first, t);
        GREDGE* e;
        GREDGE* nx;
        for (e = first->n.succs; e != 0; e = nx) {
            nx = e->next_succ;
            FgChangeSource(e, nb, f);
        }
        FgAddArc(f, first, nb);
    }
    for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b))
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) == 0)
                continue;
            if (t->u.h.kind == TK_TUPLIST) {
                TUPLE* c;
                for (c = t->u.tl.list; c != 0; c = c->u.h.next)
                    if ((c->u.h.iflags & 1) != 0)
                        seen = MdmWrnProcessTuple(c, b, f, seen);
            }
            else if (t->u.h.opcode != 0 && t->u.h.opcode < 0x273)
                seen = MdmWrnProcessTuple(t, b, f, seen);
        }
    // propagate the MMX/x87 state bits (0x38000) forward until stable
    do {
        changed = 0;
        for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b)) {
            unsigned in = 0;
            GREDGE* e;
            for (e = b->n.preds; e != 0; e = e->next_pred)
                in |= ((BLOCK*)e->src)->n.flags;
            if ((in & 0x38000) != 0 && (b->n.flags & 0x38000) == 0) {
                b->n.flags |= in & 0x38000;
                changed = 1;
            }
        }
    } while (changed);

    for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b)) {
        unsigned in = 0;
        GREDGE* e;
        for (e = b->n.preds; e != 0; e = e->next_pred)
            in |= ((BLOCK*)e->src)->n.flags;
        if ((in & 0x10000) != 0 && (b->n.flags & 0x100000) != 0) {      // MMX live in, x87 first used here
            TUPLE* p = b->first->u.h.next;
            if (p->u.h.opcode == OPPROLOGEND)
                WrnMakeEmms(p, 1);
            else {
                while ((p->u.h.iflags & 1) == 0) {
                    if (p->u.h.kind == TK_BLOCK || (p = p->u.h.next) == 0)
                        break;
                }
                MdmEmitWarning(f, p, 0x2da);
            }
        }
        if (b->n.succs == 0 && (b->n.flags & 0x10000) != 0) {              // exit block with MMX state live
            TUPLE* x = ((BLOCK*)b)->end->u.ins.prev;
            while (((1u << x->u.h.kind) & 0x5fffe000) == 0)
                x = x->u.ins.prev;
            w = (struct WRNEXIT*)getmem(7, sizeof(*w));
            w->next = exits;
            w->t = x;
            exits = w;
        }
    }
    if (exits != 0) {
        SSR_FUNC* ent = f->entry;
        if ((ent->attr & 0x1f) != 0xd || SSR_FIELD(ent, 0x3c, int) != 8) {
            for (w = exits; w != 0; w = w->next) {
                if ((f->flags2 & 0x8000) == 0 && (ent->attr2 & 1) == 0)
                    MdmEmitWarning(f, w->t, 0x31f);                         // C4799: no emms at the end
                else
                    WrnMakeEmms(w->t, 0);
            }
        }
    }
    FgFreeExistingGraph(f);
}

// 0x10c5a8d0 MdmWrnProcessTuple: classify `t` as MMX / x87 / EMMS and record transitions in the block's flags
int __fastcall MdmWrnProcessTuple(TUPLE* t, BLOCK* b, FUNC* f, int seen)
{
    unsigned op = t->u.h.opcode;

    if (op == 0xe5 || op == 0x146) {                                // emms / femms
        if (seen == 0) {
            b->n.flags |= 0x400000;
            seen = 1;
        }
        b->n.flags = (b->n.flags & 0xfffe7fff) | 0x20000;
    }
    else if (op != 0x68 && op != 0x6f && op != 0x11a && op != 0x67 && op != 0x119) {
        unsigned dope = Opcode_dope[op];
        if ((dope & 1) != 0) {                                      // x87 instruction
            if (seen == 0) {
                b->n.flags |= 0x100000;
                seen = 1;
            }
            else if ((b->n.flags & 0x10000) != 0)
                MdmEmitWarning(f, t, 0x2da);
            b->n.flags = (b->n.flags & 0xfffcffff) | 0x8000;
            return seen;
        }
        if (((dope & 0x2000) != 0 || ((dope & 0x10000) != 0 && op != 0x147 && op != 0x148))
            && (t->u.h.type & 0xf000) == 0xc000) {                  // an MMX-typed operation
            TUPLE* l = t->u.instr.src;
            int onDst = 0;
            while (l != 0 || (!onDst++ && (l = t->u.instr.dst) != 0)) {
                if (l->u.h.kind == TK_REG && l->u.reg.reg->key >= 0x4c && l->u.reg.reg->key <= 0x53) {
                    if (seen == 0) {
                        b->n.flags |= 0x200000;
                        seen = 1;
                    }
                    b->n.flags = (b->n.flags & 0xfffd7fff) | 0x10000;
                    return seen;
                }
                l = l->u.h.next;
            }
        }
    }
    return seen;
}

// Warning number `num` naming the current function (the name is converted to the wide scratch buffer)
static void WarnFuncName(FUNC* f, int num, const unsigned short* extra)
{
    SSR* s = (SSR*)f->entry;

    if ((f->entry->attr & 0x400) != 0)
        s = get_nonimport(s);
    MultiByteToWideChar(0xfde9, 0, und_name_aux(s, 0, 1), -1, Tmp_wbufname, 0x1020);
    if (extra != 0)
        warning(1, num, Tmp_wbufname, extra);
    else
        warning(1, num, Tmp_wbufname);
}

// 0x10c5aa40 MdmEmitWarning: report warning `num` at tuple `t`'s line, naming the current function
void __fastcall MdmEmitWarning(FUNC* f, TUPLE* t, int num)
{
    if (t != 0 && t->u.ins.line != 0) {
        LineOffset = t->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    WarnFuncName(f, num, 0);
}

// 0x10c5aab0 MdmWrnAssembly: __asm blocks that modify ebp/ebx in a function not prepared for it (C4731)
void __fastcall MdmWrnAssembly(FUNC* f)
{
    TUPLE* t;
    int paramReg;
    int localReg;
    __asm { mov ebx, f }
    paramReg = f->localFrameReg->key;                    // +0x64
    localReg = f->paramFrameReg->key;                    // +0x60

    if ((f->flags & 0x400) != 0)
        return;
    if ((paramReg == localReg && paramReg == 5) || (FASMEBPMod == 0 && FASMEBXMod == 0))
        return;
    {
        SBV* mod = SbvCreateInl(7);
        for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
            TUPLE* l;
            if (t->u.h.kind != TK_TUPLIST || t->u.h.opcode != OPASM)
                continue;
            for (l = t->u.tl.list; l != 0; l = l->u.h.next) {
                if ((l->u.h.iflags & 1) == 0)
                    continue;
                InaAsmPhysregInstrKills(l, mod);
                SbvFreeList(mod);
                if ((paramReg == 6 || localReg == 6) && SbvTestBit(mod, 6)) {
                    if (l->u.ins.line != 0) {
                        LineOffset = l->u.ins.line;
                        LineNumber = f->baseLine + LineOffset;
                    }
                    if ((f->entry->attr & 0x400) != 0)
                        get_nonimport((SSR*)f->entry);
                    MultiByteToWideChar(0xfde9, 0, und_name_aux((SSR*)f->entry, 0, 1), -1, Tmp_wbufname, 0x1020);
                    warning(1, 0x2db, Tmp_wbufname, L"ebp");
                }
                if (localReg == 4 && SbvTestBit(mod, 4)) {
                    if (l->u.ins.line != 0) {
                        LineOffset = l->u.ins.line;
                        LineNumber = f->baseLine + LineOffset;
                    }
                    if ((f->entry->attr & 0x400) != 0)
                        get_nonimport((SSR*)f->entry);
                    MultiByteToWideChar(0xfde9, 0, und_name_aux((SSR*)f->entry, 0, 1), -1, Tmp_wbufname, 0x1020);
                    warning(1, 0x2db, Tmp_wbufname, L"ebx");
                }
            }
        }
    }
}

// 0x10c5acb0 MdmGetShortSegment: the small-data segment, if this object fits in it under LTCG
SSR* __fastcall MdmGetShortSegment(SSR* sym, SSR* size)
{
    if (Ltcg != 0 && Fcvtcil == 0 && SSR_FIELD(sym, 0x4d, char) == 0xb) {
        int al = MdmDataAlignment(sym);
        int al2 = al;
        if (al <= SSR_FIELD(STls, 0x43, int))
            al2 = SSR_FIELD(STls, 0x43, int);
        if ((int)((unsigned short)((SSR_FIELD(STls, 0x18, short) + (short)al) - 1 & ~((short)al - 1)) + SSR_FIELD(size, 0x1c, int))
            <= (int)(0x80 - (~(al2 - 1) & 0xffff & (al2 + 3) & 0xffff)))
            return STls;
    }
    return 0;
}

// 0x10c5ad30 MdmFlagUnsafeForStackPackParams: parameters whose address is used in a block that always executes are
// not eligible for stack packing; the survivors get SYM flag +6 bit 4
void __fastcall MdmFlagUnsafeForStackPackParams(FUNC* f)
{
    TUPLE* pe;
    SYM* head;
    SYM* prev;
    TUPLE* l;
    BLOCK* b;
    BLOCK* exitb;
    FBV* dom;

    if ((f->entry->flags & 0x1c) != 0)
        return;
    for (pe = FIRSTBLK(f)->first; pe->u.h.kind != TK_ENTRY; pe = pe->u.h.next)
        ;
    if (pe->u.ins.x24.formals == 0)
        return;
    /* chain the parameters through SYM+0x30 (hshIndirNext) */
    prev = 0;
    for (l = (TUPLE*)pe->u.ins.x24.formals; l != 0; l = l->u.h.next) {
        SYM* s = l->u.reg.sym->base;
        s->hshIndirNext = prev;
        prev = s;
    }
    head = prev;
    exitb = (BLOCK*)f->fg->g.last;
    dom = exitb->dom;
    for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b)) {
        TUPLE* t;
        if ((dom->bits[(unsigned)b->number >> 6] & BIT_masks[b->number & 63]) == 0)  // only blocks that dominate the exit
            continue;
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) == 0 || t->u.h.opcode == 0x28a || t->u.h.opcode == 0x29d)
                continue;
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                SYM* s;
                SYM* p;
                SYM* pp;
                if (l->u.h.kind != TK_SYM || (s = l->u.sym.u.sym->base)->kind != SK_PARAM)
                    continue;
                for (pp = 0, p = head; p != 0; pp = p, p = p->hshIndirNext) {
                    if (p == s) {
                        if (pp == 0) {
                            head = head->hshIndirNext;
                            if (head == 0)
                                return;
                        }
                        else
                            pp->hshIndirNext = s->hshIndirNext;
                        break;
                    }
                }
            }
        }
    }
    {
        SYM* p;
        for (p = head; p != 0; p = p->hshIndirNext)
            p->fl6 |= 4;
    }
}

// 0x10c5ae70 MdmEnsureNotEndInCall: if the function's last real instruction is a call, append `int 3`-like filler
// (opcode 7 with constant 3) so the return address of the call stays inside the function
void __fastcall MdmEnsureNotEndInCall(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;           // the final TK_BLOCK/exit tuple
    TUPLE* where = end;
    TUPLE* firstLabel = 0;
    TUPLE* p;
    TUPLE* c;

    for (p = end; p != 0; p = p->u.ins.prev) {
        if ((p->u.h.iflags & 1) != 0 && p->u.h.opcode != 0x2c7 && p->u.h.opcode != 0x2bd) {
            if (p->u.h.kind != TK_CALL)
                return;
            where = firstLabel ? firstLabel : p;
            goto insert;
        }
        if (p->u.h.kind == TK_LABEL && firstLabel == 0)
            firstLabel = p;
    }
    where = firstLabel ? firstLabel : end->u.ins.prev->u.ins.prev;
insert:
    if (TupSizeFreeList[0x20]) {
        c = TupSizeFreeList[0x20];
        TupSizeFreeList[0x20] = c->u.h.next;
    }
    else if (TupSizeFreeList[0x24]) {
        c = TupSizeFreeList[0x24];
        TupSizeFreeList[0x24] = c->u.h.next;
    }
    else {
        c = (TUPLE*)getmem(0, 0x20);
        goto got;
    }
    { int z = 0;
      ((int*)c)[0] = z; ((int*)c)[1] = z; ((int*)c)[2] = z; ((int*)c)[3] = z;
      ((int*)c)[4] = z; ((int*)c)[5] = z; ((int*)c)[6] = z; ((int*)c)[7] = z; }
got:
    c->u.h.kind = TK_ICONST;
    c->u.h.opcode = OPICONST;
    c->u.h.type = 0x1004;
    c->u.icon.value = 3;
    TupMakeUnaryNoDst(7, 0x8000, c, TupInsertAfter, where);
}

// 0x10c5af50 coff_fixoffset: record a fixup of the right kind against `sym` (dllimport TLS slot vs plain)
void __fastcall coff_fixoffset(int off, SSR* sym)
{
    int kind = 6;

    if (SSR_FIELD(sym, 0x30, char) == 1 && (SSR_FIELD(sym, 0x20, u32) & 0x1000) != 0)
        kind = (SSR_FIELD(sym, 0xc, SSR*) == STls) * 2 + 0xb;
    coff_fixup(off, sym, kind);
}

// 0x10c5af80 MdmAdjustStackLevelAfterCall: *level is the stack depth after `call`; undo the callee's own stack
// effect (helpers: chkstk, prolog/epilog helpers; else the callee-popped bytes)
void __fastcall MdmAdjustStackLevelAfterCall(TUPLE* call, int* level, int neg)
{
    TUPLE* from = call;
    int lv = *level;
    TUPLE* tmp;

    if (neg != 0)
        lv = -lv;
    if (call == TupCheckStack || call == TupCheckStack2) {
        TUPLE* d = TupFindRegDefBB(from, &RegSym[R_EAX], &tmp);
        if (d->u.h.opcode != OP_MOV)
            d = TupFindRegDefBB(from, &RegSym[R_ESP], &tmp);
        lv -= (int)d->u.instr.src->u.icon.value;                // the size passed in eax
    }
    else if (call == TupPrologHelper) {
        lv -= MdmGetHelperStackLevelAdjustment(call);
        if (PrologCall != 5 && PrologCall != 10)
            lv += FUNC_COUNTER54(Function) * -4;
    }
    else if (call == TupEpilogHelper) {
        if (FUNC_EBPADJ(Function) != 0)
            lv = -FUNC_EBPADJ(Function);
        else
            lv = 0;
    }
    else if (FWvmManagedNative == 0 || Wvm_flag != 0 || (call->u.call.callflags != 0 && call->u.call.callflags != 0x1c))
        lv += call->u.call.f30;                                 // callee-popped bytes
    if (PogoFlag == 1 && call->u.ins.x20.pogo != 0 && (SSR_FIELD(call->u.ins.x20.pogo, 0x49, u8) & 8) != 0)
        lv += 8;
    if (neg != 0)
        lv = -lv;
    *level = lv;
}

// 0x10c5b070 MdmGetGlobalSecurityCookie: create the ___security_cookie symbol on first use
__declspec(noinline) SSR* __fastcall MdmGetGlobalSecurityCookie(void)
{
    SSR* cookie = MdmGenProlog_SecurityCookie;
    if (cookie == 0) {
        cookie = newnametab(Symtab0, 2, 4, 2, 4, 2, 0, 0);
        MdmGenProlog_SecurityCookie = cookie;
        SSR_FIELD(cookie, 4, const char*) = "___security_cookie";
    }
    return cookie;
}

// 0x10c5b0a0 MdmDeterminePrologCall: which EH/SEH prolog helper (PrologCall 1..14) the function should use; 1 = none
char __fastcall MdmDeterminePrologCall(FUNC* f)
{
    unsigned fl = f->flags;
    int gs;

    if (Globopt_flag == 0 || FWvmSafe != 0)
        return 1;
    if (Speed != 0 || (fl & 0x140000) == 0) {
        if ((f->entry->flags & 0x1000) == 0 || Speed != 0 || (FUNC_FRAMEFL(f) & 1) != 0 || MdmNeedChkstk(f->entry->frameSize) != 0
            || SSR_FIELD(f, 0x4c, int) != 0)
            return 1;
        if (!UseOldHandlers) {
            if (Module == 0) {
                if (((MainMod.flags44c >> 17) & 1) == 0)
                    return (SSR_FIELD(f, 0x5c, int) != 0) + 3;
            }
            else if ((Module->flags44c & 0x20000) != 0 && Wvm_flag == 0)
                return (SSR_FIELD(f, 0x5c, int) != 0) + 3;
        }
        return 2;
    }
    /* C++ EH (fl & 0x40000) or SEH (fl & 0x100000) function */
    if (UseOldHandlers != 0)
        goto old;
    if (Module == 0)
        gs = (~(MainMod.flags44c >> 17)) & 1;
    else {
        gs = Wvm_flag;
        if ((Module->flags44c & 0x20000) == 0)
            goto old;
    }
    if (gs != 0)
        goto old;
    if (MdmCanUseNewEhPrologCall(f) == 0)
        return 1;
    if (f->paramFrameReg == &RegSym[R_EBX]) {
        if (SSR_FIELD(f, 0x5c, int) == 0) {
            if ((fl & 0x100000) != 0)
                return 0xc;
        }
        else if ((fl & 0x100000) != 0)
            return 0xe;
        return (SSR_FIELD(f, 0x5c, int) != 0) * 2 + 0xb;
    }
    if ((FUNC_FRAMEFL(f) & 1) != 0)
        return 1;
    if (SSR_FIELD(f, 0x5c, int) != 0) {
        if ((fl & 0x100000) == 0)
            goto nofilter;
        if (SSR_FIELD(f, 0x4c, int) == 0)
            return 9;
    }
    if ((fl & 0x100000) != 0)
        return 7;
nofilter:
    if (SSR_FIELD(f, 0x5c, int) != 0 && SSR_FIELD(f, 0x4c, int) == 0)
        return 8;
    return 6;
old:
    if (f->paramFrameReg == &RegSym[R_EBX])
        return 10;
    if ((FUNC_FRAMEFL(f) & 1) != 0)
        return 1;
    return 5;
}

// 0x10c5b280 MdmGetPrologHelper: the prolog helper routine's name, by PrologCall
SSR* __fastcall MdmGetPrologHelper(FUNC* f)
{
    switch (PrologCall) {
    case 2:  return libentry("__SEH_prolog", 0, 0);
    case 3:  return libentry("__SEH_prolog4", 0, 0);
    case 4:  return libentry("__SEH_prolog4_GS", 0, 0);
    case 5:  return libentry("__EH_prolog", 0, 0);
    case 6:  return libentry("__EH_prolog3", 0, 0);
    case 7:  return libentry("__EH_prolog3_catch", 0, 0);
    case 8:  return libentry("__EH_prolog3_GS", 0, 0);
    case 9:  return libentry("__EH_prolog3_catch_GS", 0, 0);
    case 10: return libentry("__EH_prolog2", 0, 0);
    case 11: return libentry("__EH_prolog3_align", 0, 0);
    case 12: return libentry("__EH_prolog3_catch_align", 0, 0);
    case 13: return libentry("__EH_prolog3_GS_align", 0, 0);
    case 14: return libentry("__EH_prolog3_catch_GS_align", 0, 0);
    default: __assume(0);                    // no range check, holes DD 0 (codegen 10 / isel.md `NoDefault`)
    }
}

// 0x10c5b380 MdmGetEpilogHelper: the epilog helper routine's name, by PrologCall (5 and 10 have none)
SSR* __fastcall MdmGetEpilogHelper(FUNC* f)
{
    switch (PrologCall) {
    case 2:  return libentry("__SEH_epilog", 0, 0);
    case 3:  return libentry("__SEH_epilog4", 0, 0);
    case 4:  return libentry("__SEH_epilog4_GS", 0, 0);
    case 6:                                             /* 5 has no epilog helper */
    case 7:  return libentry("__EH_epilog3", 0, 0);
    case 8:  return libentry("__EH_epilog3_GS", 0, 0);
    case 9:  return libentry("__EH_epilog3_catch_GS", 0, 0);
    case 11:                                            /* 10 has no epilog helper */
    case 12: return libentry("__EH_epilog3_align", 0, 0);
    case 13:                                            /* the GS align twin */
    case 14: return libentry("__EH_epilog3_GS_align", 0, 0);
    default: __assume(0);                    // no range check, holes DD 0
    }
}

// 0x10c5b440 MdmRegisterEHRecordLate: lea eax, <EH record>; mov fs:[0], eax  (inserted after `where`)
TUPLE* __fastcall MdmRegisterEHRecordLate(FUNC* f, TUPLE* where)
{
    TUPLE* fs0 = TupAlloc(TK_INDIR);
    TUPLE* sym;
    TUPLE* t;
    SYM* rec;
    int opt;
    unsigned v;
    int sh = 0;

    fs0->u.h.opcode = OPSEGOFF;                                  // 0x282: the fs: segment leaf (fs:[0])
    fs0->u.h.type = 0x1004;
    fs0->u.mem.sym = 0;
    fs0->u.mem.disp = 0;
    fs0->u.icon.value = 1;
    for (v = 3; v != 0; v >>= 1)
        sh++;
    fs0->u.mem.align = sh + 1;
    fs0->u.leaf.lflags2 = (fs0->u.leaf.lflags2 & 0xfd) | 5;
    rec = GEH_rec;
    opt = GEH_opt;
    if ((f->flags & 0x140000) == 0) {
        rec = SEH_rec;
        opt = 8;
    }
    rec = SymMakeEquiv(rec, 0x1004, 0, opt);
    sym = TupAlloc(TK_DATAADDR);
    sym->u.h.opcode = 0x27a;
    sym->u.h.type = TyPtrType;
    sym->u.sym.u.sym = rec;
    {
        TUPLE* r = TupAlloc(TK_REG);
        r->u.h.opcode = OPREG;
        r->u.h.type = 0x1004;
        r->u.reg.sym = &RegSym[R_EAX];
        r->u.reg.reg = &RegSym[R_EAX];
        t = TupMakeUnary(OP_LEA, 0x1004, r, sym, TupInsertAfter, where);
    }
    {
        TUPLE* r = TupAlloc(TK_REG);
        r->u.h.opcode = OPREG;
        r->u.h.type = 0x1004;
        r->u.reg.sym = &RegSym[R_EAX];
        r->u.reg.reg = &RegSym[R_EAX];
        return TupMakeUnary(OP_MOV, 0x1004, fs0, r, TupInsertAfter, t);
    }
}

// 0x10c5b550 MdmXorScopeTable: emit `xor <reg>, offset __SEH_rec+0x10` (scope-table cookie) before `where`
TUPLE* __fastcall MdmXorScopeTable(FUNC* f, TUPLE* where)
{
    SYM* rec = SymMakeEquiv(SEH_rec, 0x1004, 0, 0x10);
    TUPLE* tab = TupAlloc(TK_DATAADDR);
    TUPLE* eax = TupAlloc(TK_REG);
    TUPLE* x;

    tab->u.h.opcode = 0x27a;
    tab->u.h.type = TyPtrType;
    tab->u.sym.u.sym = rec;
    eax->u.h.opcode = OPREG;
    eax->u.h.type = 0x1004;
    eax->u.reg.sym = &RegSym[R_EAX];
    eax->u.reg.reg = &RegSym[R_EAX];
    x = TupMakeBinary(OP_XOR, 0x1004, eax, tab, eax, TupInsertAfter, where);
    TupAppendDst(x, TupMakeReg(OPREG, 0x9000, &RegSym[R_FLAGS], &RegSym[R_FLAGS]));
    return x;
}

// 0x10c5b5f0 MdmGetHelperStackLevelAdjustment: stack bytes the prolog helper call leaves, by PrologCall
int __fastcall MdmGetHelperStackLevelAdjustment(TUPLE* call)
{
    if (call == (TUPLE*)TupPrologHelper) {
        TUPLE* a = call->u.ins.prev->u.ins.prev;
        /* original lowers this as a two-level byte-index table over PrologCall */
        switch (PrologCall) {
        case 2: case 3: case 4:
            return (int)a->u.instr.src->u.icon.value + 0xc;
        case 6: case 7: case 8: case 9:
            return (int)a->u.instr.src->u.icon.value + 0xc;
        case 11: case 12: case 13: case 14: {
            int v = (int)a->u.instr.src->u.icon.value - (-((int)a->u.ins.prev->u.instr.src->u.icon.value) & 0xfffffff4);
            v += 0xc;
            if (PrologCall == 0xc || PrologCall == 0xe)
                v += 4;
            v -= 4;
            return v;
        }
        case 5: case 10:
            return 0x10;
        default: __assume(0);
        }
    }
    return 0;
}

// 0x10c5b690 MdmAlignFuncStartForHotPatch: round `pos` up to the function alignment; keep 5 bytes (2 for hot-patch
// functions already carrying a pad) between the previous end and the start when /hotpatch is on
__forceinline unsigned __fastcall MdmAlignFuncStartForHotPatch(SSR_FUNC* ent, SSR* seg, int pos)
{
    int al = SSR_FIELD(seg, 0x43, int);
    unsigned mask = al - 1;
    int remain = (al - pos) & mask;
    int pad;

    if (Wvm_flag != 0 || (Module->flags454 & 4) == 0)
        return (al - 1 + pos) & ~mask;
    if (pos == 0)
        return 0;
    pad = (ent == 0 || (SSR_FIELD(ent, 0xae, u8) & 1) == 0) ? 5 : 0;
    if (remain < pad)
        return (pad + al - 1 + pos) & ~mask;
    return (al - 1 + pos) & ~mask;
}

// 0x10c5b700 MdmEnsureFuncHotPatchable: make sure the first instruction is at least 2 bytes (insert a 2-byte nop)
void __fastcall MdmEnsureFuncHotPatchable(FUNC* f)
{
    SSR_FUNC* ent;
    TUPLE* t;

    if (Wvm_flag != 0 || (Module->flags454 & 4) == 0)
        return;
    ent = f->entry;
    if ((ent->flags & 0x400) != 0)
        return;
    t = ((BLOCK*)f->fg->g.first)->first;
    if (t == 0)
        return;
    while (t != 0 && (t->u.h.iflags & 1) == 0 && t->u.h.kind != TK_LABEL)
        t = t->u.h.next;
    if (t == 0)
        return;
    LineOffset = 0;
    if (t->u.h.kind != TK_LABEL) {
        if (csize(t) != 1)
            return;
        if (t->u.h.opcode == 8 || t->u.h.opcode == 0x1bd)
            return;
    }
    TupMakeInstr(0xa9, 0x1002, TupInsertBefore, t);                          // 2-byte nop (mov edi,edi)
}
