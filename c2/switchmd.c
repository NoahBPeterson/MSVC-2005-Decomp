// c2.dll switchmd.obj (F:\SP\vctools\compiler\utc\src\P2\x86\switchmd.c): the x86 half of switch lowering. Size
// estimates for the linear compare chain and the jump tables (SwMdLinearSearchSize, SwMdJumpTableSize,
// SwMdTwoLevelJumpTable), the lowering of a switch into a jump table (SwMdLowerJumpTable: `jmp [table + index*4]`, the
// table emitted as OPDATA 0xbb dwords before the function's exit tuple; two-level form with a byte index table and a
// table of the distinct targets), and the lowering of a small switch into a chain of `sub; cmp 0; je` (SwMdDoCmpAsSub
// decides, SwMdLowerSubSwitch builds it). Written against the disassembly. c2 built this module after the CFA, which
// keeps esp 8-aligned, and the original functions keep a frame pointer: `push ebp; mov ebp, esp; and esp, -8` for the
// big ones, the plain `push ebp/mov ebp,esp` saving form for the flat ones, so the module is compiled with /Oy.
// Status per function in switchmd.md. Functions in original address order.
#include "c2.h"
#pragma optimize("y", on)
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4703 4146 4020 4028 4029 4098 4113 4054 4055 4056 4306 4996 4715 4313 4100)
#define ICE_FILE C2_SRCDIR L"x86\\switchmd.c"

// ---- tuple/label scratch fields (-> il.h) ----
#define LBL_MARK8(l)   (*(unsigned char*)&(l)->u.ins.seqno)       // TK_LABEL tuple +0x1c low byte scratch (marked/unmarked)
#define LBL_MARK16(l)  (*(short*)((char*)(l) + 0x1c))             // same field as a signed word (target numbering)
#define SSR_LBLFLAGS(s) (*(unsigned*)((char*)(s) + 0x43))         // SSR_LABEL +0x43: bit0 referenced from a jump table
#define SSR_FL31(s)    (*(unsigned char*)((char*)(s) + 0x31))     // SSR_LABEL +0x31
#define RAWP(p, o)     (*(void**)((char*)(p) + (o)))
#define SWF_NODEFAULT  2                // TSWITCH.f3c bit 1: every value has a case, the default label is not needed
#define SWF_DEFREFOK   1                // TSWITCH.f3c bit 0
#define OPC_DATA       0xbb             // OPDATA: emits its operand as a dword/byte of data in the stream
#define OP_DPTR        0x282            // the table/byte-table dispatch operand
#define OP_CODEADDR    0x284            // code-address leaf opcode
#define OPSUB_X86      0x32
#define OPCMP          0x2b6
#define OP_JE          0x2bf            // conditional branch (cc 1)
#define OP_JMP         0x2c0            // OPGOTO
#define TY_U4          0x1004
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define PROBE(t)    ((t)->u.ins.x20.probe)
#define LBLSSR(l)   ((SSR_LABEL*)(l)->u.ins.x24.label)

// ---- tuple.obj inlines as c2's LTCG produced them here ----

// TupAlloc 10bf0a00, open-coded: the LTCG of tuple.obj's callers inlines the free-list fast path.
__forceinline static TUPLE* TupAllocInl(unsigned char kind)
{
    unsigned size = TupKindSize[kind];
    TUPLE* t = TupSizeFreeList[size];
    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
    } else if ((t = TupSizeFreeList[size + 4]) != 0) {
        TupSizeFreeList[size + 4] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, size);
        t->u.h.kind = kind;
        return t;
    }
    memset(t, 0, size);
    t->u.h.kind = kind;
    return t;
}

// TupMakeLabel 10bf4bb0, inlined: opcode 0x2f2, back-pointer in the SSR, line 0.

// TupMakeTmpReg 10bf4db0, inlined: an OPLOCAL leaf over a temporary register symbol.
__forceinline static TUPLE* SwMakeTmpRegInl(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = 0x27a;
    t->u.h.type = ty;
    t->u.reg.sym = s;
    return t;
}

__forceinline static TUPLE* SwMakeLabelInl(SSR_LABEL* s)
{
    TUPLE* t = TupAlloc(TK_LABEL);
    t->u.ins.x24.label = s;
    t->u.h.opcode = 0x2f2;
    s->tuple = t;
    t->u.ins.line = 0;
    return t;
}

// TupAddToBranchList 10bf2c80 (label in eax, br on the stack)
__forceinline static void TupAddToBranchListInl(TUPLE* label, TUPLE* br)
{
    TUPLE* n = TupAllocInl(TK_BRLIST);
    n->u.brl.tup = br;
    if (label->u.label.refs) {
        label->u.label.refs->u.brl.tail->u.h.next = n;
    } else {
        label->u.label.refs = n;
        n->u.brl.tail = n;
    }
    label->u.label.refs->u.brl.tail = n;
    label->u.ins.x24.label->refCount++;
}

// TupRemoveFromBranchList 10bf2cd0 (br in ecx, label in esi)
__forceinline static void TupRemoveFromBranchListInl(TUPLE* br, TUPLE* label)
{
    TUPLE* n = label->u.label.refs;
    TUPLE* p;
    if (n->u.brl.tup == br) {
        label->u.label.refs = n->u.h.next;
        if (label->u.label.refs)
            label->u.label.refs->u.brl.tail = n->u.brl.tail;
    } else {
        for (p = n; p->u.h.next->u.brl.tup != br; p = p->u.h.next)
            ;
        n = p->u.h.next;
        p->u.h.next = n->u.h.next;
        if (n == label->u.label.refs->u.brl.tail)
            label->u.label.refs->u.brl.tail = p;
    }
    TupFree(n);
    label->u.ins.x24.label->refCount--;
}

// TupFreeList 10bf0dc0 (list in eax)
__forceinline static void TupFreeListInl(TUPLE* list)
{
    while (list) {
        TUPLE* t = list;
        int b = (int)TKBIT(t);
        list = t->u.h.next;
        if ((b & 0x1ffe) == 0 || (b & 0x60) == 0)
            TupFree(t);
    }
}

// TupRemove 10bf1050 (t in ecx)
__forceinline static void TupRemoveInl(TUPLE* t)
{
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// TupAppendMemRefReg 10bf26f0 + TupAppendSrcInstrMemRefRegs as LTCG inlined them into TupMakeIndir: `r` becomes an
// address component if it is a leaf, and is made the instruction's first source operand
__forceinline static void TupAppendMemRefRegInl(TUPLE* instr, TUPLE* r)
{
    TUPLE* l = r;
    if (TKBIT(l) & 0x1ffe) {
        if (l->u.leaf.lflags & 0x10)
            l = TupCopy(l);
        l->u.leaf.lflags |= 0x10;
    }
    SRC(instr) = l;
    TupAppendSrcInstrMemRefRegs(instr);
}

// TupMakeUnaryNoDst 10bf3630 (src in eax, the rest on the stack)
static TUPLE* SwMakeData(unsigned opcode, TY ty, TUPLE* src, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.instr.i.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.instr.dst = 0;
    SRC(t) = src;
    src->u.leaf.lflags |= 0x10;             // (the original tests TKBIT first: the kinds here are all leaves)
    t->u.leaf.lflags |= 0x20;
    TupAppendSrcInstrMemRefRegs(t);
    TupInsertBefore(where, t);
    t->u.instr.i.line = (u16)LineOffset;
    return t;
}

// TupMakeIntConst 10bf1d00 (ty in edi, value on the stack)
static TUPLE* SwMakeConst(TY ty, __int64 value)
{
    TUPLE* t = TupAllocInl(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    t->u.icon.value = TupFixIval(value, ty);
    return t;
}

// TupMakeCodeAddr 10bf1e40 (opcode and ssr on the stack) + TupMakeUnaryNoDst: a `dd offset label` entry of the table
static void SwEmitLabelEntry(TUPLE* label, TUPLE* where)
{
    TUPLE* ca = TupAlloc(TK_CODEADDR);
    ca->u.h.opcode = OP_CODEADDR;
    ca->u.sym.u.ssr = label->u.ins.x24.label;
    SwMakeData(OPC_DATA, TY_U4, ca, where);
}

// TupMakeIntConst 0x1001 + TupMakeUnaryNoDst: a byte entry of the index table
static void SwEmitByteEntry(TUPLE* where, TY ty, __int64 value)
{
    SwMakeData(OPC_DATA, 0x1001, SwMakeConst(ty, (signed char)value), where);
}

// TupMakeIndir 10bf1f70 (base in eax, the rest on the stack)
static TUPLE* SwMakeIndir(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index, unsigned pas,
                          unsigned char align)
{
    TUPLE* t = TupAlloc(TK_INDIR);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.mem.sym = sym;
    t->u.mem.disp = disp;
    t->u.mem.pas = pas;
    if (base)
        TupAppendMemRefRegInl(t, base);
    return t;
}

// 0x10c63bc0: size in bytes of the compare chain for the first n nodes: each end point is `cmp reg, imm8/imm32` (3+3 or 3+6
// bytes); a range case has two end points.
unsigned long __fastcall SwMdLinearSearchSize(struct casenode_st* c, int n)
{
    unsigned long size = 0;
    while (n != 0) {
        n--;
        size += 3 + (((__int64)(signed char)c->lo == c->lo) ? 3 : 6);
        if (c->lo != c->hi)
            size += 3 + (((__int64)(signed char)c->hi == c->hi) ? 3 : 6);
        c = c->next;
    }
    return size;
}

// 0x10c63c30: bytes of the jump table form: the direct table (range dwords), or the byte index table plus one dword per
// distinct target (only below 256 targets); the smaller one, plus the fixed 11 bytes of the dispatch.
unsigned long __fastcall SwMdJumpTableSize(unsigned long range, unsigned long unused, unsigned int n)
{
    unsigned long direct = range * 4;
    unsigned long best;
    if (n < 0x100)
        best = (Speed ? 8 : 7) + range + 4 + n * 4;
    else
        best = direct;
    if (range > 0x1fffffff)
        return 0x1fffffff;
    return (direct < best ? direct : best) + 11;
}

// 0x10c63c70: is the two-level jump table (byte index table + table of the distinct targets) smaller than the direct
// one for this switch? The original takes sw on the stack and pops 4 (entry regs empty, ret 4), i.e. __stdcall
// machine convention despite the @4 __fastcall decoration; a local __stdcall name bound by marker reproduces it.
// @ 0x10c63c70
int __fastcall SwMdTwoLevelJumpTable(TUPLE* sw)
{
    TUPLE* c;
    int hi = 0;
    int nUnique = 0;
    int range;
    for (c = sw->u.sw.cases; c; c = NEXT(c))
        LBL_MARK8(c->u.cs.label) = 0;
    for (c = sw->u.sw.cases; c; c = NEXT(c)) {
        hi = c->u.cs.v10;
        if (LBL_MARK8(c->u.cs.label) == 0) {
            nUnique++;
            LBL_MARK8(c->u.cs.label) = 1;
        }
    }
    range = sw->u.sw.cases->u.cs.v0c;
    range = hi + 1 - range;
    if (nUnique >= 0x100 || range * 4 <= (Speed != 0) + 7 + range + (nUnique * 4 + 4))
        return 0;
    return 1;
}

// 0x10c63cf0: replace the switch by `jmp [table + index*4]` and emit the table(s) before `exit` (where, or the function's
// exit tuple). Direct form (sw->f38 == 0): one dword per value, gaps pointing at the default. Two-level form (sw->f38 is
// the label of the byte index table the caller already built the lookup for): a dword table of the distinct targets and a
// byte table of indices, the default having the index after the last target.
// regs: where in eax, sw and f on the stack (ret 8)
void __fastcall SwMdLowerJumpTable(TUPLE* where, TUPLE* sw, FUNC* f)
{
    TUPLE* exit;
    TUPLE* cases;
    TUPLE* c;
    TUPLE* br;
    TUPLE* tbl;
    TUPLE* deflt;
    TUPLE* lab;
    TUPLE* n;
    TUPLE* idx;
    int v;
    int anyGap = 0;
    short num;
    int contig;

    deflt = sw->u.sw.deflt;
    for (cases = sw->u.sw.cases; cases; cases = NEXT(cases))
        SSR_LBLFLAGS(LBLSSR(cases->u.cs.label)) |= 1;
    exit = where;
    if (!exit) {
        exit = ((BLOCK*)f->fg->g.last)->end;
        while (K(exit) != TK_EXIT)
            exit = PREV(exit);
    }

    tbl = SwMakeLabelInl(newlabel());
    SSR_FL31(LBLSSR(tbl)) = 2;
    lab = SwMakeIndir(OP_DPTR, TY_U4, SymMakeUserVar((SSR*)LBLSSR(tbl)), 0, 0, SRC(sw), 5, 6);
    br = TupMakeBranch(0x10, 0, lab, 0, 0, TupInsertBefore, sw);
    SRC(br)->u.leaf.lflags = (SRC(br)->u.leaf.lflags & ~0xf) | 2;   // index scale 4
    TupInsertBefore(exit, tbl);         // after exit
    TupAddToBranchListInl(tbl, br);
    if (!(sw->u.sw.f3c & SWF_NODEFAULT)) {
        TupAddToBranchListInl(deflt, br);
    }
    if (exit->u.ins.line != 0) {
        LineOffset = exit->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }

    if (sw->u.sw.f38) {
        // two-level: number the distinct targets (negative while unnumbered), emit them, then the byte table
        if (exit->u.ins.line != 0) {
            LineOffset = exit->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        num = 0;
        for (c = cases; c; c = NEXT(c))
            LBL_MARK16(c->u.cs.label) = 0;
        for (c = cases; c; c = NEXT(c))
            if (LBL_MARK16(c->u.cs.label) == 0) {
                num++;
                LBL_MARK16(c->u.cs.label) = -num;
            }
        contig = 1;
        for (c = cases; c; c = NEXT(c)) {
            lab = c->u.cs.label;
            if (LBL_MARK16(lab) < 0) {
                LBL_MARK16(lab) = -1 - LBL_MARK16(lab);
                SwEmitLabelEntry(lab, exit);
            }
            if (contig && NEXT(c)) {
                int nx = NEXT(c)->u.cs.v0c - 1;
                if (c->u.cs.v10 != nx)
                    contig = 0;
            }
        }
        if (contig) {
            if (!(sw->u.sw.f3c & SWF_NODEFAULT)) {
                TupRemoveFromBranchListInl(br, deflt);
                sw->u.sw.f3c |= SWF_NODEFAULT;
            }
        } else if (!(sw->u.sw.f3c & SWF_NODEFAULT)) {
            TupAddToBranchListInl(deflt, br);
            SwEmitLabelEntry(deflt, exit);
        } else {
            SwMakeData(OPC_DATA, TY_U4, SwMakeConst(TY_U4, 0), exit);
        }
        idx = (TUPLE*)sw->u.sw.f38;
        TupInsertBefore(exit, idx);     // after tbl
        TupAddToBranchListInl(idx, br);
        v = 0;
        for (c = cases; c; c = NEXT(c)) {
            for (; v < c->u.cs.v0c; v++)
                SwEmitByteEntry(exit, TY_U4, num);
            for (; v <= c->u.cs.v10; v++)
                SwEmitByteEntry(exit, TY_U4, LBL_MARK16(c->u.cs.label));
        }
    } else {
        // direct table: one entry per value from 0, the gaps point at the default
        v = 0;
        for (c = cases; c; c = NEXT(c)) {
            for (; v < c->u.cs.v0c; v++) {
                v++;
                if (!(sw->u.sw.f3c & SWF_NODEFAULT)) {
                    for (n = deflt->u.label.refs; n; n = NEXT(n))
                        if (n->u.brl.tup == br)
                            break;
                    if (!n)
                        TupAddToBranchListInl(deflt, br);
                    SwEmitLabelEntry(deflt, exit);
                    anyGap = 1;
                } else {
                    SwMakeData(OPC_DATA, TY_U4, SwMakeConst(TY_U4, 0), exit);
                }
            }
            for (; v <= c->u.cs.v10; v++)
                SwEmitLabelEntry(c->u.cs.label, exit);
        }
        if (!anyGap)
            sw->u.sw.f3c |= SWF_NODEFAULT;
    }

    // the default is not needed any more: drop the switch's reference to it
    if (sw->u.sw.f3c & SWF_NODEFAULT) {
        if (deflt) {
            TupRemoveFromBranchListInl(sw, deflt);
            (*(int*)((char*)deflt->u.ins.x24.label + 0x3b))--;
            FgRemoveUnusedCodeBlock(f, deflt);
            sw->u.sw.deflt = 0;
        }
    }

    if (PogoFlag == 2 && (Module->flags44c & 0x20)) {
        // keep the switch (detached) for the profile: the new jump takes over its probe record
        void* probe = PROBE(sw);
        PROBE(br) = probe;
        RAWP(probe, 0x28) = sw;
        if (PREV(sw))
            NEXT(PREV(sw)) = NEXT(sw);
        if (NEXT(sw))
            PREV(NEXT(sw)) = PREV(sw);
        PREV(sw) = 0;
        NEXT(sw) = 0;
        for (c = sw->u.sw.cases; c; c = NEXT(c))
            TupRemoveFromBranchListInl(c, c->u.cs.label);
        if (!(sw->u.sw.f3c & SWF_NODEFAULT))
            TupRemoveFromBranchListInl(sw, sw->u.sw.deflt);
    } else {
        TupFreeList(sw->u.sw.cases);
        sw->u.sw.cases = 0;
        TupRemoveInl(sw);
    }
}

// 0x10c64a30: is the subtract-and-test chain worthwhile? Only without the global optimizer's memory model complications,
// for types up to 4 bytes, for single-value ascending cases where at least one step is a delta of 1 or 2 (a plain
// `dec`) or a byte-sized delta applied to a value that needs more than a byte.
// regs: ty in eax, c and n on the stack
int __fastcall SwMdDoCmpAsSub(struct casenode_st* c, int n, unsigned short ty)
{
    struct casenode_st* cn = c;
    int prev = 0;
    int gain = 0;
    if (Globopt_flag == 0 || FWvmSafe != 0 || (ty & 0xfff) > 4)
        return 0;
    while (n != 0) {
        int v;
        __int64 lo;
        int d;
        n--;
        if (cn->lo != cn->hi)
            return 0;
        if (cn->hi != cn->lo)
            return 0;
        lo = cn->lo;
        v = (int)lo;
        if (lo != v)
            return 0;
        if (v < prev)
            return 0;
        d = v - prev;
        if (d == 1 || d == 2)
            gain++;
        if ((__int64)(signed char)v != cn->lo && (signed char)d == d)
            gain++;
        cn = cn->next;
        prev = v;
    }
    return gain > 0;
}

// 0x10c64ae0: switch -> `t = sel; for each case: t -= (v - prevv); cmp t, 0; je label`, then jmp to the default (or to the
// last case when the default is not needed). Returns the tuple after the switch. Profile counts are carried onto the
// new branches.
TUPLE* __fastcall SwMdLowerSubSwitch(TUPLE* sw)
{
    TY ty = sw->u.h.type;
    int prev = 0;
    unsigned __int64 sum = 0;
    unsigned __int64 total = 0;
    TUPLE* tmp;
    TUPLE* tmpl;
    TUPLE* last;
    TUPLE* c;
    TUPLE* next;
    TUPLE* target;
    int bits;

    sum = 0;
    if (PogoFlag == 2)
        total = **(unsigned __int64**)((char*)PROBE(sw) + 0x1c);
    tmp = SwMakeTmpRegInl(ty);
    tmpl = (TUPLE*)tmp->u.reg.sym;
    last = TupMakeUnary(1, ty, tmp, SRC(sw), TupInsertAfter, sw);          // t = selector
    bits = 8 - (ty & 0xfff);
    if (sw->u.sw.cases) {
        c = sw->u.sw.cases;
        do {
            TUPLE* k;
            TUPLE* z;
            TUPLE* sub;
            TUPLE* cmp;
            __int64 delta;
            if (NEXT(c) == 0 && (sw->u.sw.f3c & SWF_NODEFAULT))
                break;                                                      // the last case becomes the fallthrough jmp
            delta = (__int64)c->u.cs.v0c - prev;
            if ((ty & 0xf000) == 0x2000)
                delta &= ((unsigned __int64)-1 >> (bits * 8));              // unsigned type: mask to the width
            else
                delta = (delta << (bits * 8)) >> (bits * 8);                // signed: sign-extend from the width
            k = TupMakeIntConst(ty, delta);
            sub = TupMakeBinary(OPSUB_X86, ty, tmpl, tmpl, k, TupInsertAfter, last);
            z = TupMakeIntConst(ty, 0);
            cmp = TupMakeTmpCompare(OPCMP, ty, tmpl, z, TupInsertAfter, sub);
            last = TupMakeBranch(OP_JE, 1, c->u.cs.label, DST(cmp), cmp, TupInsertAfter, cmp);
            prev = c->u.cs.v0c;
            if (PogoFlag != 0) {
                if (PogoFlag == 1) {
                    // value-profile record for the branch: {callsite, kind 0x13, 4, cc}
                    char* rec = (char*)getmem(0, 0x50);
                    *(unsigned*)(rec + 4) = 0x13;
                    *(unsigned*)(rec + 0) = (unsigned)PogoCurCallSite;
                    PROBE(last) = rec;
                    *(unsigned*)(rec + 0x10) = 4;
                    *(unsigned short*)(rec + 0x16) |= 3;
                    rec[0x15] = ((unsigned char*)last)[0xa] & 0xf;
                } else {
                    unsigned __int64 cnt = *(unsigned __int64*)((char*)c + 0x1c);
                    sum += cnt;
                    PogoAnnotateValueBranch(last, cnt, total - sum);
                }
            }
            c = NEXT(c);
        } while (c);
    }
    // the unconditional jump: the default, or the last case when the default is not needed
    if (sw->u.sw.f3c & SWF_NODEFAULT) {
        target = NEXT(c) ? NEXT(c)->u.cs.label : c->u.cs.label;
    } else {
        target = sw->u.sw.deflt;
    }
    {
        TUPLE* l = target;
        TUPLE* j = TupAllocInl(TK_BRANCH);
        j->u.instr.i.h.iflags |= 1;
        j->u.h.type = 0;
        j->u.h.opcode = OP_JMP;
        if (l->u.h.kind == TK_LABEL) {
            TUPLE* p = TupAllocInl(TK_CODEADDR);
            TupAddToBranchListInl(l, j);
            p->u.h.opcode = OP_CODEADDR;
            p->u.sym.u.ssr = l->u.ins.x24.label;
            l = p;
        }
        TupAppendMemRefRegInl(j, l);
        TupAppendSrcInstrMemRefRegs(j);
        j->u.h.next = last->u.h.next;
        last->u.h.next = j;
        j->u.ins.prev = last;
        j->u.h.next->u.ins.prev = j;
        j->u.instr.i.line = (u16)LineOffset;
    }
    next = NEXT(sw);
    TupFreeList(sw->u.sw.cases);
    sw->u.sw.cases = 0;
    TupRemove(sw);
    return next;
}
