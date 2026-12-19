// c2.dll fpo.obj (F:\SP\vctools\compiler\utc\src\P2\x86\fpo.c): frame pointer omission data. For each function with
// FPO the compiler emits CodeView FRAMEDATA records (one per shrink-wrapped region, one for each SEH try range)
// and a "program" string for the debugger's stack walker ("$T0 $ebp = $eip $T0 4 + ^ = ..."), interned in the
// debug string table. Functions in original address order; status in fpo.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly.
#include "c2.h"
#include <stdlib.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4306 4702 4189 4101 4018)

#define ICE_FILE C2_SRCDIR L"x86\\fpo.c"

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

IL_CHK(FRAMEDATA, sizeof(FRAMEDATA) == 0x20);

IL_CHK(SHRUNKREGSTRUCT, sizeof(SHRUNKREGSTRUCT) == 0x10);

#define MOD_FPOTABLE(m)   AT(m, 0x440, FPOKEY**)
// il.h FUNC: +0x18 list of SEHINFO (next at +0), +0x4c frame size, +0x52 bit0 uses ebp frame, +0x54 saved regs,
// +0x60 frame register sym, +0x88 the FRAMEDATA being built (FpoBeginframedata)
#define FN_SEHLIST(f)     AT(f, 0x18, void*)
#define FN_FRAMESIZE(f)   AT(f, 0x4c, int)
#define FN_FRAMEDATA(f)   AT(f, 0x88, FRAMEDATA*)
// SSR_FUNC fields used here: +0x0c module id, +0x18 start address, +0x20 flags (0x400 no locals, bit 12), +0x44
// params, +0x60 locals, +0x64 size, +0x70 prolog size
#define EF(e, off, type)  AT(e, off, type)

// the registers of a push / pop operand: the operand's SYM key
#define OPREGKEY(leaf) (((SYM*)AT(leaf, 0x1c, void*))->key)

// The function's last arguments are stack arguments that c2's callee pops itself (ret N); C cannot express that
// (see work/fleet/fpo.md), so calls that need 2+ stack arguments get a realigned (and esp,-8) frame in this
// build. Argument values are c2's; only the register/frame layout differs.

// the FRAMEDATA callback (15.00: void (*)(void* ctx, FRAMEDATA*))
#define FPO_CALL(cb, ctx, fd)  ((void (__fastcall*)(void*, FRAMEDATA*))(cb))((ctx), (fd))

// c2 has only these functions and no call site that could be inlined into its caller
#pragma inline_depth(0)

// 10c2de10
void __fastcall FpoShrinkWrapRegisterOffsetHelper(FUNC* f, TUPLE* t, int n, int* pLeft, long* pMask,
                                                  SHRUNKREGSTRUCT* arr, long off, int* sp)
{
    int left = *pLeft;
    unsigned op = t->u.h.opcode;
    TUPLE* src = t->u.instr.src;
    TUPLE* dst = t->u.instr.dst;

    // a push of a register still in the mask starts a record
    if (left != 0 && op == 0xd && src->u.h.kind == 1 && (*pMask & (1u << (OPREGKEY(src) & 0x1f))) != 0) {
        SHRUNKREGSTRUCT* r = &arr[n - left];
        unsigned reg = OPREGKEY(src);
        r->start = off;
        r->reg = reg;
        r->sp = *sp;
        *pMask &= ~(1u << (reg & 0x1f));
        *pLeft = left - 1;
    }
    // a pop of a saved register ends its record
    if (n != 0 && op == 0xc && dst->u.h.kind == 1) {
        int reg = OPREGKEY(dst);
        if ((AT(f, 0x80, unsigned) & (1u << (reg & 0x1f))) != 0 && n != *pLeft && n - *pLeft >= 0) {
            int i;
            for (i = 0; i < n - *pLeft; i++) {
                if (arr[i].reg == reg) {
                    arr[i].end = off;
                    break;
                }
            }
        }
    }
    // track the stack level
    if (*pLeft != 0) {
        switch (op) {
        case 0xc:                   // pop
        case 0xab:
            *sp -= 4;
            break;
        case 0xd:                   // push
        case 0xad:
        case 0xba:
            *sp += 4;
            break;
        case 0xe:                   // call
            MdmAdjustStackLevelAfterCall(t, sp, 1);
            break;
        case 0x2e:                  // and esp, imm
            if (dst->u.h.kind == 1 && AT(dst, 0x1c, SYM*) == RegSymEsp && src->u.h.kind == 7)
                *sp += ~AT(src, 0x18, unsigned) & *sp;
            break;
        case 0x32:                  // sub esp, imm
            if (dst->u.h.kind == 1 && AT(dst, 0x1c, SYM*) == RegSymEsp && src->u.h.kind == 7)
                *sp += AT(src, 0x18, int);
            break;
        }
    }
}

// 10c2e060
void __fastcall FpoHandleOutOfLineCode(FUNC* f, int n, SHRUNKREGSTRUCT* arr, FRAMEDATACB cb, void* ctx)
{
    TUPLE* t;
    int done = 0;

    if (FPogoSeparatedCode != 0)
        return;
    t = ((BLOCK*)f->fg->g.last)->end;
    // walk the stream backward from the end to the last jump (opcode 7) of the out-of-line code; the marker
    // (opcode 8 / 0x1bd) that opens the out-of-line block stops the walk
    for (;;) {
    body:
        if (t == 0)
            return;
        if (t->u.h.iflags & 1) {
            unsigned op = t->u.h.opcode;
            if (op >= 0xd) {
                if (op == 0x1bd || op == 0x2f9 || op == 8)
                    return;
                goto next;
            }
            if (op == 0xc || op == 8)
                return;
            if (op != 7)
                goto next;
            if (AT(t->u.instr.src, 0x18, int) != 3 || AT(t->u.instr.src, 0x1c, int) != 0)
                return;
            for (;;) {
                if (t->u.h.iflags & 1) {
                    op = t->u.h.opcode;
                    if (op < 0x1be) {
                        if (op == 0x1bd || op == 8) {
                            done = 1;
                            break;
                        }
                    } else if (op == 0x2f9) {
                        return;
                    }
                    if (op == 0xc)
                        return;
                }
                t = t->u.ins.prev;
                if (t == 0)
                    return;
            }
            break;
        }
    next:
        t = t->u.ins.prev;
        goto body;
    }
    if (done) {
        TUPLE* lbl = t->u.h.next;
        TUPLE* u;
        int addr, best, bestIdx, i, ebp, ebx;

        if (lbl->u.h.kind != 0x1b)
            return;
        if (AT(lbl, 0x28, void*) == 0)
            return;
        u = AT(AT(lbl, 0x28, void*), 0xc, TUPLE*);
        if (u->u.h.kind == 0x1e)
            u = AT(u, 0x18, TUPLE*);
        u = u->u.ins.prev;
        if (u == 0)
            return;
        for (;;) {
            if (u->u.h.kind == 0x12)
                return;
            if (u->u.h.kind == 0x1b)
                break;
            u = u->u.ins.prev;
            if (u == 0)
                return;
        }
        addr = AT(AT(u, 0x24, void*), 0x18, int);
        bestIdx = -1;
        best = n;
        if (n < 1)
            return;
        // the innermost record that contains the label
        for (i = 0; i < n; i++) {
            if (arr[i].start <= addr && addr <= arr[i].end) {
                if (bestIdx == -1 || addr - arr[i].start < best) {
                    best = addr - arr[i].start;
                    bestIdx = i;
                }
            }
        }
        if (bestIdx == -1)
            return;
        ebx = -1;
        ebp = -1;
        for (i = 0; i < bestIdx; i++) {
            if (arr[i].reg == 4)
                ebx = arr[i].sp;
            else if (arr[i].reg == 6)
                ebp = arr[i].sp;
        }
        FpoShrunkrecord(f, AT(AT(lbl, 0x24, void*), 0x18, int),
                        EF(f->entry, 0x64, int) + EF(f->entry, 0x18, int),
                        (n - bestIdx) - 1, ebp, ebx, cb, ctx);
    }
}

// 10c2e230
// regs: (as c2: f in eax, n in edx, arr in ecx, the dead start/cb/ctx on the stack, ret 16)
// The shared prototype gives (f, n, arr, start, cb, ctx); the call values are c2's (start, cb and ctx are unused).
void __fastcall FpoGenerateFuncFPO(FUNC* f, int n, SHRUNKREGSTRUCT* arr, long start, FRAMEDATACB cb, void* ctx)
{
    int ebp = -1;
    int ebx = -1;

    if (Obj_name != 0) {
        void* s;
        FpoBeginframedata(f, n, start, cb, ctx);
        if (n > 0) {
            int i;
            for (i = 0; i < n; i++) {
                if (arr[i].reg == 6)
                    ebp = arr[i].sp;
                else if (arr[i].reg == 4)
                    ebx = arr[i].sp;
                if (arr[i].end == 0)
                    arr[i].end = EF(f->entry, 0x64, int) + EF(f->entry, 0x18, int);
                FpoShrunkrecord(f, arr[i].start, arr[i].end, n - 1 - i, ebp, ebx, cb, ctx);
            }
        }
        FpoHandleOutOfLineCode(f, n, arr, cb, ctx);
        for (s = FN_SEHLIST(f); s != 0; s = *(void**)s)
            FpoSehrecord(f, s, ebx, cb, ctx);
    }
}

// 10c2e300
void __fastcall FpoShrunkrecord(FUNC* f, unsigned long start, unsigned long end, int nregs, int ebpOff, int ebxOff,
                                FRAMEDATACB cb, void* ctx)
{
    FRAMEDATA rec;
    FRAMEDATA* fd;

    if (start != 0 && end != 0) {
        unsigned prolog;
        rec.cbBlock = end - start;
        rec.program = 0;
        rec.start = start - EF(f->entry, 0x18, int);
        fd = FN_FRAMEDATA(f);
        rec.cbLocals = fd->cbLocals;
        rec.cbParams = fd->cbParams;
        rec.cbStkMax = fd->cbStkMax;
        prolog = EF(f->entry, 0x70, unsigned);
        rec.cbProlog = (rec.start < prolog) ? (unsigned short)(prolog - rec.start) : 0;
        rec.cbSavedRegs = (unsigned short)((AT(f, 0x54, short) - nregs) * 4);
        rec.flags = fd->flags;
        rec.program = FpoAddFunc(f, ebpOff, ebxOff, 0);
        FPO_CALL(cb, ctx, &rec);
    }
}

// 10c2e3f0
void __fastcall FpoSehrecord(FUNC* f, void* seh, int ebxOff, FRAMEDATACB cb, void* ctx)
{
    void* begin;
    void* end;
    FRAMEDATA rec;
    FRAMEDATA* fd;
    int len;
    TUPLE* p;
    SSR_FUNC* e;

    begin = AT(seh, 0x1c, void*);
    end = AT(seh, 0x20, void*);
    if (begin == 0 || end == 0) {
        begin = AT(seh, 0x28, void*);
        if (begin == 0)
            return;
        end = AT(seh, 0x2c, void*);
        if (end == 0)
            return;
    }
    e = f->entry;
    if (EF(e, 0xc, int) != AT(begin, 0xc, int))
        return;
    if (EF(e, 0xc, int) != AT(end, 0xc, int))
        return;
    rec.start = AT(begin, 0x18, int);
    len = AT(end, 0x18, int) - rec.start;
    // the range includes the first instruction after the end label
    for (p = (*(TUPLE**)((char*)end + 0x33))->u.h.next; p != 0; p = p->u.h.next) {
        if (p->u.h.kind != 0x1b) {
            len += AT(p, 0x1c, unsigned char);
            break;
        }
    }
    rec.cbBlock = len;
    rec.program = 0;
    rec.start -= EF(e, 0x18, int);
    fd = FN_FRAMEDATA(f);
    rec.cbLocals = fd->cbLocals;
    rec.cbParams = fd->cbParams;
    rec.cbStkMax = fd->cbStkMax;
    rec.cbProlog = 0;
    rec.cbSavedRegs = fd->cbSavedRegs;
    rec.flags = (fd->flags & 2) | 1;
    rec.program = FpoAddFunc(f, -1, -1, 1);
    FPO_CALL(cb, ctx, &rec);
}

// 10c2e540
// regs: f eax, cb ecx, n/start/ctx on the stack (ret 12: callee pops n, start, ctx)
void __fastcall FpoBeginframedata(FUNC* f, int n, long start, FRAMEDATACB cb, void* ctx)
{
    FRAMEDATA* fd;
    SSR_FUNC* e;

    fd = (FRAMEDATA*)getmem(0, 0x20);
    e = f->entry;
    FN_FRAMEDATA(f) = fd;
    fd->start = start - EF(e, 0x18, int);
    fd->cbBlock = EF(e, 0x64, unsigned);
    if ((EF(e, 0x20, unsigned) & 0x400) == 0)
        fd->cbLocals = EF(e, 0x60, unsigned);
    fd->cbParams = EF(e, 0x44, unsigned);
    fd->cbProlog = EF(e, 0x70, unsigned short);
    fd->cbSavedRegs = (unsigned short)((AT(f, 0x54, short) - n) * 4);
    fd->flags ^= ((EF(e, 0x20, unsigned) >> 12) ^ fd->flags) & 1;
    if ((f->flags & 0x140000) != 0)
        fd->flags = ((fd->flags & 1) | 2) * 2 | 1;
    else
        fd->flags = ((fd->flags & 1) | 2) * 2;
    fd->program = FpoAddFunc(f, -1, -1, 0);
    FPO_CALL(cb, ctx, fd);
}

// 10c2e610
// regs: f eax, variant ecx, out on the stack (ret 8: callee pops out)
unsigned long __fastcall FpoCalcEbpProg(FUNC* f, int variant, char** out)
{
    int value = AT(f, 0x4c, int);
    size_t size;
    char* dst;
    char* s;
    int digits = 0;

    do {
        digits++;
    } while ((value /= 10) != 0);
    value = AT(f, 0x4c, int);
    digits = digits - 1;
    size = digits + (variant != 0 ? 0x1a : 0) + 0x6e;
    dst = (char*)getmem(5, size);
    strcpy_s(dst, size, "$T0 $ebp ");
    _itoa_s(value, dst + 9, size - 9, 10);
    strcat_s(dst, size, " + = ");
    if (variant == 0)
        strcat_s(dst, size, "$eip $T0 4 + ^ = $ebp $T0 ^ = $esp $T0 8 + = $L $T0 .cbSavedRegs - = $P $T0 8 + .cbParams + =");
    else
        strcat_s(dst, size, "$T2 $esp = $T1 .raSearchStart = $eip $T1 ^ = $ebp $T0 = $esp $T1 4 + = $L $T0 .cbSavedRegs - = $P $T1 4 + .cbParams + =");
    *out = dst;
    return (unsigned long)strlen(dst) + 1;
}

// 10c2e6d0
// regs: f edx, ebpOff ecx, ebxOff eax, isSeh on the stack (ret 4: callee pops isSeh)
unsigned long __fastcall FpoAddFunc(FUNC* f, int ebpOff, int ebxOff, int isSeh)
{
    unsigned flags = 0;
    unsigned x;
    int key;
    FPOKEY** slot;
    FPOKEY* head;
    FPOKEY* n;
    char* prog;
    unsigned long len;
    unsigned long str;

    if ((f->flags & 0x400) != 0 || (EF(f->entry, 0x20, unsigned) & 0x400) != 0)
        flags = 4;
    if (isSeh != 0)
        flags += 1;
    x = (f->flags >> 6) & 1;
    if (x != 0)
        flags += 2;
    if (FN_FRAMESIZE(f) != 0)
        flags += 0x10;
    if ((AT(f, 0x52, unsigned char) & 1) != 0) {
        flags += 8;
        if (AT(f, 0x60, SYM*) != RegSymFrame && x == 0)
            flags += 2;
    }
    if (ebpOff != -1) {
        ebpOff += 4;
        flags += 0x20;
    }
    if (ebxOff != -1) {
        if ((flags & 6) != 0)
            ebxOff += 4;
        flags += 0x40;
    }
    key = FpoGenKeySpec(FN_FRAMESIZE(f), ebpOff, ebxOff);
    slot = &MOD_FPOTABLE(Module)[flags];
    head = *slot;
    if (key != -1) {
        for (n = head; n != 0; n = n->next) {
            if (n->key == key) {
                if (n->strOff != -1)
                    return FpoGetStringOffsetFromKey(key, flags);
                break;
            }
        }
    }
    if ((flags & 4) != 0) {
        len = FpoAppendOffsets("$T2 $esp .cbLocals + .cbSavedRegs + = $T0 .raSearchStart = $eip $T0 ^ = $esp $T0 4 + =", &prog, 0x57, ebpOff, ebxOff);
    } else if ((flags & 1) != 0 && (flags & 0x18) == 0) {
        len = FpoAppendOffsets("$T0 $ebp = $T2 $esp = $T1 .raSearchStart = $eip $T1 ^ = $ebp $T0 = $esp $T1 4 + = $L $T0 .cbSavedRegs - = $P $T1 4 + .cbParams + =", &prog, 0x83, -1, ebxOff);
    } else if ((flags & 2) != 0) {
        if ((flags & 8) != 0)
            len = FpoAppendOffsets("$T2 $esp = $T0 .raSearchStart = $eip $T0 ^ = $ebp $T0 4 - ^ = $L $T2 = $P $T0 4 + .cbParams + = $esp $T0 4 + =", &prog, 0x6f, -1, ebxOff);
        else
            len = FpoAppendOffsets("$T0 .raSearch = $eip $T0 ^ = $esp $T0 4 + = $L $T0 .cbSavedRegs - = $P $T0 4 + .cbParams + =", &prog, 0x5d, ebpOff, ebxOff);
    } else if ((flags & 8) != 0) {
        prog = (char*)getmem(4, 0x69);
        strcpy_s(prog, 0x69, "$T0 $ebx = $eip $T0 4 + ^ = $ebx $T0 ^ = $esp $T0 8 + = $ebp $ebp ^ = $L $ebp = $P $T0 8 + .cbParams + =");
        len = 0x69;
    } else if (flags != 0 && (flags & 0xffffff9f) != 0) {
        len = FpoCalcEbpProg(f, isSeh, &prog);
    } else {
        len = FpoAppendOffsets("$T0 $ebp = $eip $T0 4 + ^ = $ebp $T0 ^ = $esp $T0 8 + = $L $T0 .cbSavedRegs - = $P $T0 8 + .cbParams + =", &prog, 0x69, -1, ebxOff);
    }
    str = FpoAddFuncToTable(prog, len);
    slot = &MOD_FPOTABLE(Module)[flags];
    head = *slot;
    if (key != -1) {
        FPOKEY* nn = (FPOKEY*)getmem(4, 0xc);
        *slot = nn;
        nn->key = key;
        nn->strOff = str;
        nn->next = head;
    }
    return str;
}

// 10c2e8c0
// regs: ebxOff edi, a eax, b ecx
unsigned long __fastcall FpoGenKeySpec(int a, int b, int c)
{
    int k = a / 4;

    if (k > 0xff)
        return (unsigned long)-1;
    if (b != -1) {
        int j = b / 4;
        if (j > 0xfff)
            return (unsigned long)-1;
        k += j * 0x100;
    }
    if (c != -1) {
        int j = c / 4;
        if (j > 0xfff)
            return (unsigned long)-1;
        k += j * 0x100000;
    }
    return k;
}

// 10c2e920
int __fastcall FpoGetStringOffsetFromKey(unsigned long key, unsigned long flags)
{
    FPOKEY* n = MOD_FPOTABLE(Module)[flags];

    if (key != (unsigned long)-1) {
        for (; n != 0; n = n->next)
            if (key == (unsigned long)n->key)
                return n->strOff;
    }
    return -1;
}

// 10c2e960
// regs: s eax, len on the stack (ret 4: callee pops len)
unsigned long __fastcall FpoAddFuncToTable(const char* s, int len)
{
    if ((int)strlen(s) + 1 > len)
        ICE(0x330);
    return DbgAddStringToStringTable(s);
}

// 10c2e9a0
unsigned long __fastcall FpoAppendOffsets(const char* prog, char** out, unsigned long baseLen, int ebpOff, int ebxOff)
{
    int extra = 0;
    size_t size;
    char* dst;
    char** out2;
    unsigned long used = baseLen;

    out2 = out;
    if (ebpOff != -1)
        extra = (ebpOff == 0) ? 0xd : FpoLengthOfInt(ebpOff) + 0x10;
    if (ebxOff != -1)
        extra += (ebxOff == 0) ? 0xd : FpoLengthOfInt(ebxOff) + 0x10;
    size = extra + baseLen;
    dst = (char*)getmem(4, size);
    *out2 = dst;
    strcpy_s(dst, size, prog);
    if (ebpOff != -1) {
        if (ebpOff == 0) {
            strcat_s(*out2, size, " $ebp $T0 ^ =");
            used += 0xd;
        } else {
            strcat_s(*out2, size, " $ebp $T0 ");
            _itoa_s(ebpOff, *out2 + used + 9, size - (used + 10) + 1, 10);
            strcat_s(*out2, size, " - ^ =");
            used += 0x10 + FpoLengthOfInt(ebpOff);
        }
    }
    if (ebxOff != -1) {
        if (ebxOff == 0) {
            strcat_s(*out2, size, " $ebx $T0 ^ =");
            used += 0xd;
        } else {
            strcat_s(*out2, size, " $ebx $T0 ");
            _itoa_s(ebxOff, *out2 + used + 9, size - (used + 10) + 1, 10);
            strcat_s(*out2, size, " - ^ =");
            used += 0x10 + FpoLengthOfInt(ebxOff);
        }
    }
    return used;
}

// 10c2eae0
unsigned long __fastcall FpoLengthOfInt(int v)
{
    int n = 0;

    do {
        n++;
    } while ((v /= 10) != 0);
    return n;
}
