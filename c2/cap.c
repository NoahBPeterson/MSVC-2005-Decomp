// c2.dll cap.obj (F:\SP\vctools\compiler\utc\src\...\cap.c): call-attributed profiling (/callcap, /fastcap) probes.
// CapInsertProbes walks the function's instruction stream and brackets each straight-line run with probe
// intrinsics: 0x6e8 (function entry/exit marker, with the function's address) at the end of a run and, for /fastcap,
// 0x6e9/0x6ea pairs around each call (opcode 0xf) that take the call target's address; CapChangeSDSUtoSDMU turns a
// single-def single-use temp into a multi-use one by routing its value through a fresh temp.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"cap.c"

#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define KIND(o) ((o)->u.h.kind)
#define IS_INT(o) ((1 << (KIND(o) & 0x1f)) & 0x6)

// 0x10d0d37c and 0x10d0d384: /callcap and /fastcap as CapInsertProbes reads them [I owner; the only two globals
// cap.obj touches that no module defines yet]. Local declarations until c2data.c defines them: c2.h's DoCapProbes /
// DoFastCapProbes. The zero in c2data.c is wrong for CapInsertProbes and must become the command line's flags.
extern int DoCapProbes;             // 0x10d0d37c
extern int DoFastCapProbes;         // 0x10d0d384

// OPINTRINSIC (0x2cc) with intrinsic number n and one operand, inserted before/after `where`: the block the
// compiler emits in CapInsertProbes (a tagged leaf is copied first, never the original).
__forceinline static TUPLE* MakeProbe(unsigned short n, TUPLE* arg, int after, TUPLE* where)
{
    TUPLE* p = TupAlloc(TK_INTRINSIC);
    p->u.h.iflags |= 1;
    p->u.h.opcode = OPINTRINSIC;
    p->u.h.type = 0x8000;
    p->u.intrin.intrin = n;
    if (arg != 0) {
        if ((1 << (KIND(arg) & 0x1f)) & TK_LEAF_MASK) {
            if (arg->u.leaf.lflags & 0x10)
                arg = TupCopy(arg);
            arg->u.leaf.lflags |= 0x10;
        }
        p->u.instr.src = arg;
    }
    TupAppendSrcInstrMemRefRegs(p);
    if (after)
        TupInsertAfter(where, p);
    else
        TupInsertBefore(where, p);
    p->u.ins.line = (u16)LineOffset;
    return p;
}

// 10cc2090: make t's single-use destination a multi-use value: copy it into a new temp (OPASSIGN inserted after t)
// and make that temp t's destination, then return t's new destination.
TUPLE* __fastcall CapChangeSDSUtoSDMU(TUPLE* t)
{
    TUPLE* old;
    TUPLE* leaf;
    SYM* tmp;
    TY ty;

    TupChangeSDSUtoSDMU(t);
    if (KIND(t) == TK_INSTR) {
        TUPLE* d = t->u.instr.dst;
        ty = d->u.h.type;
        tmp = SymMakeTmpReg(ty);
        leaf = TupAlloc(TK_REG);
        leaf->u.h.type = ty;
        leaf->u.reg.sym = tmp;
        leaf->u.reg.reg = tmp;
        leaf->u.h.opcode = OPREG;
        TupMakeUnary(OPASSIGN, ty, d, leaf, TupInsertAfter, t);
        TupReplaceDst(t, d, leaf);
        leaf->u.reg.sym->def = t;
    }
    // a stream marker carries no destination: nothing to route
    return t->u.instr.dst;
}

// 10cc2120: bracket every instruction run of f with probes. A kind in the 0x140000 mask (TK_TUPLIST 22,
// TK_ENTRY 24), a label (0x1b), an OPASM (0x16) or an intrinsic (0x19) ends a run; a call (/fastcap only) gets a
// 0x6e9 before and a 0x6ea after its target's address, and its target's defining instruction is first made
// multi-use.
void __fastcall CapInsertProbes(FUNC* f)
{
    int doCap = DoCapProbes;
    TUPLE* t;
    TUPLE* runStart;

    if (f->flags & FUNCF_NOOPT)
        return;
    runStart = 0;
    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        unsigned char k = KIND(t);
        if (((1 << (k & 0x1f)) & 0x140000) == 0 && k != 0x1b && (k != 0x16 || t->u.h.opcode != OPASM) &&
            k != 0x19) {
            if ((t->u.h.iflags & 1) == 0)
                continue;
            if (runStart == 0)
                runStart = t->u.ins.prev;
            if (DoFastCapProbes == 0 || k != TK_CALL)
                continue;
            {
                TUPLE* tgt = t->u.instr.src;
                TUPLE* def;
                if (IS_INT(tgt)) {
                    def = tgt->u.reg.sym->def;
                    if (def == 0)
                        continue;
                } else if (KIND(tgt) == TK_INDIR) {
                    TUPLE* base = tgt->u.mem.base;
                    TUPLE* index;
                    if (base == 0 || !IS_INT(base) || base->u.reg.sym->def == 0)
                        continue;
                    index = tgt->u.mem.index;
                    if (index != 0 && (!IS_INT(index) || index->u.reg.sym->def == 0))
                        continue;
                    def = base->u.reg.sym->def;
                } else {
                    continue;
                }
                CapChangeSDSUtoSDMU(def);
            }
            {
                TUPLE* a;
                TUPLE* b;
                TUPLE* d;
                TUPLE* addr;

                addr = TupMakeCodeAddr(OPEXTERNAL, f->entry);
                a = TupMakeTmpUnary(OPARG, 0x2004, TupCopy(t->u.instr.src), TupInsertBefore, t);
                b = TupMakeTmpUnary(OPARG, 0x2004, addr, TupInsertBefore, t);
                TupMakeIntrinsic(OPINTRINSIC, 0x8000, b->u.instr.dst, a->u.instr.dst, 0, 0, 0, 0x6e9, TupInsertBefore, t);
                d = TupMakeTmpUnary(OPARG, 0x2004, TupMakeCodeAddr(OPEXTERNAL, f->entry), TupInsertBefore, t);
                MakeProbe(0x6ea, d->u.instr.dst, 0, t);
            }
            continue;
        }
        if (runStart == 0)
            continue;
        if (doCap != 0) {
            TUPLE* next = runStart->u.h.next;
            TUPLE* a;
            TUPLE* addr;
            if (next->u.ins.line != 0) {
                LineOffset = next->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            addr = TupAlloc(TK_CODEADDR);
            addr->u.h.opcode = OPEXTERNAL;
            addr->u.h.type = TyPtrType;
            addr->u.sym.u.ssr = (SSR*)f->entry;
            a = TupMakeTmpUnary(OPARG, 0x2004, addr, TupInsertAfter, runStart);
            MakeProbe(0x6e8, a->u.instr.dst, 1, a);
        }
        runStart = 0;
    }
}
