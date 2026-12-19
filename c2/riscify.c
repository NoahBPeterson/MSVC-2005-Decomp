// c2.dll riscify.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\riscify.obj): undoes the "RISC-ification"
// of two-address instructions: a "mov r,a; op r,b; mov c,r" triple whose registers coincide is folded back into
// "op c,a,b" form (the op's source and destination operands are rewritten and the movs removed).
// Status and body notes: riscify.md, work/fleet/riscify.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

#define OP_MOV 1                    // opcode 1: mov
#define OP_IMUL3 0x33               // opcode 0x33 -> 0x2f (the form with a constant source) [I names]
#define OP_IMULK 0x2f
#define IFL_RISC 4                  // INSTRHDR.iflags bit 2: made by RISC-ification (undone here) [I]
#define IS_REGLEAF(l) ((l)->u.h.kind == 1)  // TUPLE.kind TK_REG (offset 8)

// 10c5ecd0 RegnumFindInLeafList: the first TK_REG leaf of the list whose register has this number. (Its 14.00
// entry takes regnum in eax, see work/fleet/riscify.md for the argument-order note.)
TUPLE* __fastcall RegnumFindInLeafList(unsigned long regnum, TUPLE* list)
{
    while (list != 0 && !(IS_REGLEAF(list) && list->u.reg.reg->base->key == regnum))
        list = list->u.h.next;
    return list;
}

// 10c5ecf0 RiscUndoOne: t = the instruction, p = the one before it, pp = the one before that. Returns the tuple to
// continue from; *changed is set when a register above 3 (not one of eax..ebx) was involved.
TUPLE* __fastcall RiscUndoOne(TUPLE* t, int* changed, int unused)
{
    TUPLE* p = t->u.ins.prev;
    TUPLE* pp = p->u.ins.prev;
    SYM* a = 0;

    if (t->u.h.opcode == OP_MOV && pp->u.h.opcode == OP_MOV
        && (p->u.h.iflags & IFL_RISC) && (pp->u.h.iflags & IFL_RISC)
        && IS_REGLEAF(pp->u.instr.dst) && IS_REGLEAF(t->u.instr.src)
        && IS_REGLEAF(p->u.instr.dst) && IS_REGLEAF(p->u.instr.src)) {
        unsigned key;
        a = t->u.instr.src->u.reg.reg;
        key = a->key;
        if (pp->u.instr.dst->u.reg.reg->key == key) {
            unsigned key2 = p->u.instr.dst->u.reg.reg->key;
            if (key == key2 && p->u.instr.src->u.reg.reg->key == key2) {
                if (a->base->key > 3)
                    *changed = 1;
                TupReplaceSrc(p, p->u.instr.src, t->u.instr.dst);
                TupReplaceDst(p, p->u.instr.dst, t->u.instr.dst);
                p->u.h.iflags &= ~IFL_RISC;
                TupRemove(t);
                TupRemove(pp);
                return p->u.ins.prev;
            }
        }
    }
    if ((p->u.h.iflags & IFL_RISC) && p->u.h.opcode == OP_MOV && IS_REGLEAF(p->u.instr.dst)) {
        SYM* d = p->u.instr.dst->u.reg.reg;
        unsigned regnum = d->base->key;
        TUPLE* leaf;
        unsigned op;

        if (RegnumFindInLeafList(regnum, t->u.instr.dst) != 0)
            return p;
        leaf = RegnumFindInLeafList(regnum, t->u.instr.src);
        if (leaf == 0)
            return p;
        if (leaf->u.reg.reg->key != d->key)
            return p;
        op = t->u.h.opcode;
        if (op == OP_MOV && t->u.instr.dst->u.h.kind != 1)
            return p;
        if (leaf->u.h.next != 0 && RegnumFindInLeafList(regnum, leaf->u.h.next) != 0) {
            // the register is a source twice: "imul r,r" becomes the constant form, nothing else is undone
            if (op != OP_IMUL3)
                return p;
            if (t->u.instr.src->u.reg.reg->key != t->u.instr.src->u.h.next->u.reg.reg->key)
                return p;
            if (regnum > 3)
                *changed = 1;
            TupReplaceSrc(t, t->u.instr.src, p->u.instr.src);
            {
                TY ty = t->u.h.type;
                TUPLE* c = TupMakeIntConst(ty, 0);
                TupReplaceSrc(t, t->u.instr.src->u.h.next, c);
            }
            t->u.h.iflags &= ~IFL_RISC;
            t->u.h.opcode = OP_IMULK;
            TupRemove(p);
            return t->u.ins.prev;
        }
        if (regnum > 3)
            *changed = 1;
        TupReplaceSrc(t, leaf, p->u.instr.src);
        t->u.h.iflags &= ~IFL_RISC;
        TupRemove(p);
        return t->u.ins.prev;
    }
    return p;
}
