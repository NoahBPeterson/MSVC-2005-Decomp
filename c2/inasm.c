// c2.dll inasm.obj (F:\SP\vctools\compiler\utc\src\P2\inasm.c): inline assembler. Expands the assembler's byte-coded
// instructions (InaExpandAsm) into x86 tuples, and computes the registers a block of inline asm kills and uses.
// Functions in original address order; status in inasm.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly. Ghidra's output of InaExpandAsm and ExpandOpndEx is
// damaged (jump tables, register arguments); both are written from the disassembly with some per-case details
// approximated (inasm.md says which).
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306 4311 4312 4018 4267 4101)
#define ICE_FILE C2_SRCDIR L"inasm.c"

// ---- other modules' functions used here (c2.h) ----

#define K(t)    ((t)->u.h.kind)
#define OPC(t)  ((t)->u.h.opcode)
#define TTY(t)  ((t)->u.h.type)
#define LFL(t)  ((t)->u.leaf.lflags)
#define LFL2(t) ((t)->u.leaf.lflags2)
#define SRC(t)  ((t)->u.instr.src)
#define DST(t)  ((t)->u.instr.dst)
#define NEXT(t) ((t)->u.h.next)
#define RAW8(t, off)  (*(u8*)((char*)(t) + (off)))
#define RAW32(t, off) (*(u32*)((char*)(t) + (off)))
#define FUNCPTR(f, off) (*(u32*)((char*)(f) + (off)))
#define REGSYM(n) (&RegSym[n])
#define SYMKIND(s) (*(u8*)((char*)(s) + 0x30))      // front-end SSR class (1 auto, 3 label, 4 function/data ...)
#define SETSEG(leaf, seg) (LFL2(leaf) = (u8)((LFL2(leaf) & ~7) | ((seg) & 7)))
#define ISVAR(s) ((s)->kind >= SK_TMP && (s)->kind <= SK_TA)   // SYM kinds 3..6

// c2's LTCG folded loads of BIT_masks[] at sites whose bit number is a constant; our link leaves BIT_masks
// undefined, so reproduce the folded form with a local const table at those sites.
#define INBIT(n) ((unsigned __int64)1 << (n))
static const unsigned __int64 inaBitMasks64[64] = {
    INBIT(0), INBIT(1), INBIT(2), INBIT(3), INBIT(4), INBIT(5), INBIT(6), INBIT(7),
    INBIT(8), INBIT(9), INBIT(10), INBIT(11), INBIT(12), INBIT(13), INBIT(14), INBIT(15),
    INBIT(16), INBIT(17), INBIT(18), INBIT(19), INBIT(20), INBIT(21), INBIT(22), INBIT(23),
    INBIT(24), INBIT(25), INBIT(26), INBIT(27), INBIT(28), INBIT(29), INBIT(30), INBIT(31),
    INBIT(32), INBIT(33), INBIT(34), INBIT(35), INBIT(36), INBIT(37), INBIT(38), INBIT(39),
    INBIT(40), INBIT(41), INBIT(42), INBIT(43), INBIT(44), INBIT(45), INBIT(46), INBIT(47),
    INBIT(48), INBIT(49), INBIT(50), INBIT(51), INBIT(52), INBIT(53), INBIT(54), INBIT(55),
    INBIT(56), INBIT(57), INBIT(58), INBIT(59), INBIT(60), INBIT(61), INBIT(62), INBIT(63)
};
__forceinline static void InaSetBitFold(unsigned n, SBV* v)
{
    SbvGetOrAddNode(v, n)->bits |= inaBitMasks64[n & 63];
}

/* ======== inasm.obj ======== */

// 10c3bac0 expand one assembler instruction (stream: tag, opcode (16 bit under WideAsmIL), size byte, operands)
// into a tuple. [approximate: the opcode-class switch follows the Ghidra C; operand/opcode remaps are as read there]
TUPLE* __fastcall InaExpandAsm(FUNC* f, unsigned char* p, SYMTAB* st)
{
    int op;                         // opcode in the stream
    int newop;                      // opcode after remapping
    int sz;                         // size byte
    int osz;                        // operand size handed to ExpandOpndEx (local_20)
    int rsz;                        // size used for the result type (uVar8)
    int nops;                       // operand count from Opcode_oprnum (local_18)
    int isize;                      // in/out size argument of ExpandOpndEx (local_14)
    TUPLE* o0 = 0;                  // local_c
    TUPLE* o1 = 0;                  // local_8
    TUPLE* o2 = 0;                  // local_4: extra source, appended as the second source of the result
    unsigned ty = 0;                // local_1c
    int flag10 = 0;                 // local_10: opcodes 0x23, 0x24, 0x5f
    TUPLE* t;
    u32 dope;
    u32 fl;

    op = p[1];
    p += 2;
    if (WideAsmIL) {
        op |= (int)*p << 8;
        p++;
    }
    if (op >= 0x1bc)
        ICE(0x259);
    sz = *p++;
    nops = Opcode_oprnum[op];
    dope = Opcode_dope[op];
    if (dope & 1)
        f->flags |= 0x20;
    if (dope & 0x2000)
        f->flags |= 0x40000000;
    if (dope & 0x10000)
        f->flags |= 0x40000000;
    if (dope & 0x4000)
        f->flags2 |= 8;
    if (dope & 0x80000)
        f->flags2 |= 8;
    if ((dope & 0x800000) && op != 0x1a5 && op != 0x1a7 && op != 0x1ab)
        f->flags2 |= 8;
    if (dope & 0x2000000)
        f->flags2 |= 8;
    newop = op;
    osz = sz;
    rsz = sz;

#define EXO(out, szv) do { isize = (szv); p = ExpandOpndEx(&(out), p, st, op, &isize); } while (0)
#define EXN(out)      do { isize = osz; p = ExpandOpndEx(&(out), p, st, op, &isize); } while (0)

    // ---- first switch: opcodes whose operands are not the plain "nops operands of size osz" ----
    if (op > 0xe6) {
        switch (op) {
        case 0xe7:  newop = (sz == 1) ? 0x1fe : 0x1ff; osz = 8; break;
        case 0xe8: case 0xf0: case 0xf1: case 0xf2: case 0x121: case 0x184:
            osz = 8; break;
        case 0xe9:
            if (sz == 0) {                          // two operands then physical registers 0x5008 / 0x9000 pairs
                newop = 0x1fb;
                EXO(o0, 8);
                o1 = TupMakePhysReg(0x5008, 0);
                o2 = TupMakePhysReg(0x9000, 0);
                nops = 3;
                rsz = 8;
                goto emit;
            }
            newop = (sz == 1) ? 0x200 : 0x201;
            osz = 8;
            break;
        case 0xea: newop = (sz == 1) ? 0x203 : 0x204; osz = 8; break;
        case 0xeb: newop = (sz == 1) ? 0x205 : 0x206; osz = 8; break;
        case 0xee: newop = (sz == 1) ? 0x21c : (sz == 2) ? 0x21d : 0x21e; osz = 8; break;
        case 0xef: newop = (sz == 1) ? 0x21f : (sz == 2) ? 0x220 : 0x221; osz = 8; break;
        case 0xf4: newop = (sz == 2) ? 0x20e : (sz == 4) ? 0x20f : 0x210; osz = 8; break;
        case 0xf5: newop = (sz == 2) ? 0x211 : 0x212; osz = 8; break;
        case 0xf6: newop = (sz == 2) ? 0x213 : (sz == 4) ? 0x214 : 0x215; osz = 8; break;
        case 0xf7:
            if (sz == 0) newop = 0x262;
            else if (sz == 1) newop = 0x207;
            else if (sz == 2) newop = 0x208;
            osz = 8;
            break;
        case 0xf8: newop = (sz == 1) ? 0x20a : 0x20b; osz = 8; break;
        case 0xf9: newop = (sz == 1) ? 0x20c : 0x20d; osz = 8; break;
        case 0xfa: newop = (sz == 1) ? 0x216 : (sz == 2) ? 0x217 : 0x218; osz = 8; break;
        case 0xfb: newop = (sz == 1) ? 0x219 : (sz == 2) ? 0x21a : 0x21b; osz = 8; break;
        case 0x104: newop = sz + 0x1e4; osz = 4; break;
        case 0x105: newop = sz + 0x1e4; osz = 2; break;
        case 0x106:
            __debugbreak();                         // Ghidra: bad instruction data (jump table); no handler
            break;
        case 0x107: case 0x108: case 0x109: case 0x10a:
            o0 = TupMakePhysReg(0x5008, 0);
            p = ExpandOpnd(&o1, p, st, op, sz);
            nops = 2;
            rsz = 8;
            goto emit;
        case 0x10c: newop = (sz == 4) + 0x222; break;
        case 0x10f: newop = sz + 0x234; osz = 0x10; break;
        case 0x110: newop = sz + 0x23c; osz = 4; break;
        case 0x118: newop = (sz == 4) + 0x224; break;
        case 0x11d: newop = (sz == 4) + 0x226; break;
        case 0x11e: newop = (sz == 4) + 0x228; break;
        case 0x120: case 0x183:
            EXO(o0, 8);
            p = ExpandOpnd(&o1, p, st, op, 8);
            rsz = 8;
            if (K(o0) == 1 && o0->u.reg.reg->key > 0x53 && o0->u.reg.reg->key < 0x74) {
                o0 = TupMakePhysReg(0xd008, 0);     // partial: the destination register is a vector register
            } else {
                o2 = TupMakePhysReg(0xd008, 0);
            }
            goto emit;
        case 0x122: case 0x185:
            EXO(o0, 4);
            p = ExpandOpndEx(&o1, p, st, op, &isize);   // second operand (Ghidra: local_1c)
            goto emit;
        case 0x127: newop = (sz == 4) + 0x22a; break;
        case 0x128:
            EXO(o0, 4);
            p = ExpandOpndEx(&o1, p, st, op, &isize);
            isize = 1;
            p = ExpandOpndEx(&o2, p, st, op, &isize);
            goto emit;
        case 0x129:
            EXO(o0, 8);
            p = ExpandOpndEx(&o1, p, st, op, &isize);
            isize = 1;
            p = ExpandOpndEx(&o2, p, st, op, &isize);
            goto emit;
        case 0x12e:
            EXO(o0, 4);
            p = ExpandOpndEx(&o1, p, st, op, &isize);
            goto emit;
        case 0x134: case 0x139: case 0x196:
            EXO(o0, sz);
            p = ExpandOpnd(&o1, p, st, op, sz);
            isize = 1;
            p = ExpandOpndEx(&o2, p, st, op, &isize);
            goto emit;
        case 0x136: newop = (sz == 4) + 0x22c; break;
        case 0x137: newop = (sz == 4) + 0x22e; break;
        case 0x13a: newop = (sz == 4) + 0x230; break;
        case 0x13c: newop = (sz == 4) + 0x232; break;
        case 0x162: newop = (sz == 8) + 0x248; break;
        case 0x166: osz = 0x10; newop = sz + 0x24a; break;
        case 0x167: osz = 4; newop = sz + 0x252; break;
        case 0x179: newop = (sz == 8) + 0x25a; break;
        case 0x17c: newop = (sz == 8) + 0x25c; break;
        case 0x17e: newop = (sz == 8) + 0x25e; break;
        case 0x18c: newop = (sz == 8) + 0x260; break;
        case 0x197: newop = (sz == 8) + 0x264; break;
        case 0x198: newop = (sz == 8) + 0x266; break;
        case 0x19d: case 0x19e: newop = 0x1fd; break;
        case 0x1a5:
            ty = sz | 0x1000;
            isize = sz;
            p = ExpandOpndEx(&o0, p, st, op, &isize);
            o0->u.h.type = (u16)ty;
            o1 = TupMakePhysReg(0x5008, 0);
            nops = 2;
            goto emit;
        }
    } else if (op == 0xe6) {
        newop = (sz != 4) + 0x1fc;
    } else if ((unsigned)(op - 4) <= 0xc7) {
        switch (op) {
        case 0x4:
            EXO(o0, 2);
            p = ExpandOpndEx(&o1, p, st, op, &isize);
            goto emit;
        case 0x8:
            EXO(o0, 4);
            goto emit;
        case 0xa:
            EXO(o1, 2);
            EXO(o0, 2);
            goto emit;
        case 0xb:
            EXO(o0, 2);
            p = ExpandOpnd(&o1, p, st, op, sz);
            goto emit;
        case 0x1e: case 0x21:
            nops = 2;
            break;
        case 0x23: case 0x24: case 0x5f:
            flag10 = 1;
            break;
        case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b: case 0xc2: case 0xc4:
            isize = sz;
            p = ExpandOpndEx(&o0, p, st, op, &isize);
            p = ExpandOpndEx(&o1, p, st, op, &isize);
            goto emit;
        case 0x56:
            o0 = TupMakePhysReg(0x5008, 0);
            p = ExpandOpnd(&o1, p, st, op, sz);
            nops = 2;
            rsz = 8;
            goto emit;
        case 0x5a: case 0x5b:
            ty = sz | 0x1000;
            isize = sz;
            p = ExpandOpndEx(&o0, p, st, op, &isize);
            o0->u.h.type = (u16)ty;
            o1 = TupMakePhysReg(0x5008, 0);
            nops = 2;
            goto emit;
        case 0x60:
            p = ExpandOpnd(&o0, p, st, op, sz);
            o1 = TupMakePhysReg(sz | 0x5000, 0);
            nops = 2;
            goto emit;
        case 0x62: case 0x63:
            isize = sz;
            p = ExpandOpndEx(&o0, p, st, op, &isize);
            o1 = TupMakePhysReg((sz > 7 ? 8 : sz) | 0x5000, 0);
            nops = 2;
            goto emit;
        case 0x6c: case 0x6e:
            isize = 2;
            EXO(o0, 2);
            goto emit;
        case 0x99:
            if (sz == 1) {
                rsz = 2;
            } else {
                newop = 0xde;
                rsz = 4;
            }
            goto emit;
        case 0x9f:
            if (sz == 2) {
                newop = 0xdf;       // [as Ghidra: falls into the 0x99 arm for 2-byte forms]
                rsz = 4;
            } else {
                rsz = 8;
                newop = 0xdf;
            }
            goto emit;
        case 0xa3:
            nops = 3;
            break;
        case 0xb4:
            newop = 0xbb;
            break;
        case 0xbd:
            osz = 1;
            newop = sz + 0x1d3;
            break;
        case 0xc3: case 0xc5:
            isize = sz;
            p = ExpandOpndEx(&o0, p, st, op, &isize);
            p = ExpandOpndEx(&o1, p, st, op, &isize);
            goto emit;
        case 0xca: case 0xcb:
            isize = sz;
            p = ExpandOpndEx(&o0, p, st, op, &isize);
            p = ExpandOpnd(&o1, p, st, op, sz);
            if (K(o1) == TK_REG) {
                o2 = TupMakePhysReg(0x2001, 0);     // the shift count lives in cl
                nops = 3;
            } else {
                o2 = TupMakeIntConst(TTY(o1), (int)RAW32(o1, 0x28));
                TupFree(o1);
                o1 = TupMakePhysReg(sz | 0x1000, 0);
                nops = 3;
            }
            goto emit;
        default:
            break;
        }
    }

    // ---- default operand parse: ops 0x19d / 0x19e are special, otherwise `nops` operands of size osz ----
    if (op == 0x19d) {
        isize = 8;
        p = ExpandOpndEx(&o0, p, st, op, &isize);
        p = ExpandOpndEx(&o1, p, st, op, &isize);
        rsz = 8;
    } else if (op == 0x19e) {
        isize = 0x10;
        p = ExpandOpndEx(&o0, p, st, op, &isize);
        p = ExpandOpndEx(&o1, p, st, op, &isize);
        if (TTY(o1) == 0xf010)
            TTY(o1) = 0xf008;
        rsz = 0x10;
    } else if (nops > 0) {
        TUPLE** slot = &o0;
        int n;
        isize = nops;
        for (n = nops; n != 0; n--) {
            int save = osz;
            isize = osz;
            p = ExpandOpndEx(slot, p, st, op, &isize);
            slot++;
        }
        isize = 0;
        rsz = osz;
    } else {
        rsz = osz;
    }

emit:
    // ---- build the tuple ----
    switch (newop) {
    case 0x8:                                       // push-like with an address operand
        if (rsz == 6)
            newop = 0x1ca;
        t = TupAlloc(TK_INSTR);
        RAW8(t, 9) |= 1;
        OPC(t) = newop;
        TTY(t) = 0x1004;
        goto attach_src;
    case 0xe:
        if (rsz == 6)
            newop = 0x1c9;
        t = TupAlloc(TK_INSTR);
        RAW8(t, 9) |= 1;
        OPC(t) = newop;
        TTY(t) = 0x1004;
        RAW8(t, 0x3e) = 0;
attach_src:
        if (o0 != 0) {
            if ((1 << K(o0)) & TK_LEAF_MASK) {
                if (LFL(o0) & 0x10)
                    o0 = TupCopy(o0);
                LFL(o0) |= 0x10;
            }
            SRC(t) = o0;
        }
        TupAppendSrcInstrMemRefRegs(t);
        t->u.ins.line = (u16)LineOffset;
        break;
    case 0xf: case 0x17: case 0x18: case 0x19:
        goto branch;
    case 0x10:
        if (rsz == 1) newop = 0x1c8;
        else if (rsz == 6) newop = 0x1c7;
        goto branch;
    case 0x16:
        if (rsz == 4)
            newop = 0x1d2;
branch:
        if (K(o0) == TK_CODEADDR && SYMKIND(o0->u.sym.u.ssr) == 3) {    // a label operand: make sure it has its TK_LABEL
            if (RAW32(o0->u.sym.u.ssr, 0x33) == 0)
                TupMakeLabel((SSR_LABEL*)o0->u.sym.u.ssr);
            TupFree(o0);
        }
        rsz &= (newop != 0xf) ? ~0 : 0;
        t = TupMakeBranch(newop, (unsigned char)rsz, o0, 0, 0, 0, 0);
        break;
    default:
        if ((u16)ty == 0) {                         // result type from the opcode's dope bits and the size
            u32 d = Opcode_dope[newop];
            if ((d & 1) && rsz >= 4)
                ty = (rsz & 0xffff) | 0x5000;
            else if ((d & 0x2000) && rsz >= 8)
                ty = ((d & 0x400000) && rsz >= 0x10) ? ((rsz & 0xffff) | 0xf000) : (((d & 0x2000000) && rsz > 0xf) ? ((rsz | 0xf000) & 0xffff) : ((rsz & 0xffff) | 0xc000));
            else if ((d & 0x4000) && rsz >= 4)
                ty = (rsz & 0xffff) | 0xd000;
            else if ((d & 0x80000) && rsz >= 4)
                ty = (rsz | 0xf000) & 0xffff;
            else if ((d & 0x800000) && rsz >= 4)
                ty = (rsz & 0xffff) | 0xf000;
            else if ((d & 0x2000000) && rsz >= 4)
                ty = (rsz & 0xffff) | 0xf000;
            else
                ty = (rsz | 0x1000) & 0xffff;
        }
        if (!(Opcode_dope[newop] & 0x800)) {
            if (newop == 0x1a7 || newop == 0x1ab) {
                TUPLE* r = TupAlloc(TK_REG);
                RAW32(r, 0x18) = (u32)&RegSym[0x75];
                RAW32(r, 0x1c) = (u32)&RegSym[0x75];
                OPC(r) = OPREG;
                TTY(r) = 0x9000;
                t = TupMakeBinary(newop, 0x8000, o0, o1, o1, 0, 0);
                if (o2 != 0)
                    TupAppendSrc(t, o2);
            } else if (nops < 2 && flag10 == 0) {
                if (o0 == 0)
                    o0 = InaDefaultReg(newop, (u16)ty);
                t = TupMakeUnary(newop, ty, InaDefaultReg(newop, (u16)ty), o0, 0, 0);
            } else {
                TUPLE* dst;
                if (newop < 0x5e && newop >= 0x5c) {
                    dst = TupMakePhysReg(0x9000, 0);
                } else if (newop == 0x3 || newop == 0x4 || newop == 0xb || newop == 0x2f || newop == 0x33
                           || (newop >= 0x107 && newop <= 0x10a) || newop == 0xcc) {
                    dst = TupMakePhysReg(0x9000, 0);
                } else if (newop == 0x52 || newop == 0x53 || (newop > 0xd0 && newop < 0xd3)) {
                    dst = TupMakePhysReg(0x9000, 0);
                } else if (newop > 0x1f3 && newop < 0x1fc) {
                    dst = TupMakePhysReg(rsz | 0x5000, 0);
                } else {
                    dst = TupCopy(o0);
                }
                if (o1 == 0)
                    t = TupMakeUnary(newop, ty, dst, o0, 0, 0);
                else
                    t = TupMakeBinary(newop, ty, dst, o0, o1, 0, 0);
                if (o2 != 0) {
                    NEXT(o2) = NEXT(SRC(t));
                    NEXT(SRC(t)) = o2;
                }
            }
        } else if (o2 == 0) {                       // "dst printed first" forms
            if (o1 == 0)
                InaDefaultReg(newop, (u16)ty);
            t = TupMakeUnary(newop, ty, o1, o0, 0, 0);
        } else {
            t = TupMakeBinary(newop, ty, o2, o0, o1, 0, 0);
        }
        if (newop == 0x9 || newop == 0xd9) {
            TUPLE* d = TupCopy(SRC(t));
            TupAppendDst(t, d);
        }
        break;
    }

    if (Opcode_dope[OPC(t)] & 1) {                  // x87 forms not supported in inline asm
        switch (OPC(t)) {
        case 0x49: case 0x4a: case 0x4f: case 0x50: case 0x54: case 0x55:
        case 0x86: case 0x87: case 0x88: case 0xd4:
            warning(4, 0x2d5);
        }
    }
    {
        TUPLE* s = DST(t);
        if (s != 0 && OPC(s) == 0x282 && (LFL2(s) & 7) == 5 && RAW32(s, 0x28) == 0 && RAW32(s, 0x24) == 0
            && RAW32(s, 0x2c) == 0 && RAW32(s, 0x30) == 0)
            warning(1, 0x2dd);                         // fs:[0] style reference
    }
    return t;
}

// 10c3cfa0 ExpandOpndEx with the size passed by value
__declspec(noinline) unsigned char* __fastcall ExpandOpnd(TUPLE** out, unsigned char* p, SYMTAB* st, int op, int size)
{
    return ExpandOpndEx(out, p, st, op, &size);
}

// 10c3cfc0 decode one operand: [0x12 sym-prefix] kind byte, then the letters of the kind's descriptor consume
// operand bytes (r register, v/d/o dword, s symbol, b base reg, i index reg, g segment/flags, x scale); finally build
// the operand leaf for the kind. Returns the pointer past the operand. [approximate in the per-kind leaf builders]
unsigned char* __fastcall ExpandOpndEx(TUPLE** out, unsigned char* p, SYMTAB* st, int op, int* sizep)
{
    int kind;                       // [0x20]
    int hasPrefix = 0;              // [0x34]
    SSR* psym = 0;                  // [0x38] symbol from the 0x12 prefix
    int pseg = 0;                   // [0x2c] segment+1 from the prefix
    int disp = 0;                   // [0x10]
    SSR* ssym = 0;                  // [0x14] symbol of an 's' letter
    int base = 0;                   // [0x18] base register + 1
    int index = 0;                  // [0x1c] index register + 1
    int seg = 0;                    // [0x28]
    int imm = 0;                    // [0x24]
    int scale = 1;                  // [0x3c]
    int reg = 0;                    // ebx: register number from the 'r' letter
    SYM* usym = 0;                  // ebp: back-end SYM of the symbol
    SSR* fsym;
    unsigned ty;
    u32 dope;
    const unsigned char* d;
    TUPLE* l;

    kind = *p++;
    if (kind == 0x12) {
        unsigned w = *(u16*)p;
        p += 2;
        hasPrefix = 1;
        if (w & 0x8000)
            w = (w & 0x7fff) | ((unsigned)*(u16*)p << 15), p += 2;
        psym = symtablook((SSR**)st, w);
        pseg = (signed char)*p++ + 1;
        kind = *p++;
    }
    d = (const unsigned char*)ExpandOpndKind[kind][0];
    for (d++; *d != 0; d++) {
        switch (*d) {
        case 'r': {                                 // register number -> physical register
            int c = (signed char)*p++;
            if (kind == 1) {
                dope = Opcode_dope[op];
                if (dope & 1) {
                    reg = c + 7;
                } else if (!(dope & 0x2000) && !(dope & 0x2884000)) {
                    if (c >= 8)
                        reg = c + 0x11;
                    else if (*sizep == 1)
                        reg = c + 0x11;
                    else if (*sizep == 2)
                        reg = c + 9;
                    else
                        reg = c + 1;
                } else if ((unsigned)(c - 0x28) <= 7) {
                    reg = c + 0x24;
                } else if ((unsigned)(c - 0x30) > 7) {
                    reg = c + 1;
                } else if ((dope & 0x2000) && (dope & 0x400000) && *sizep == 8) {
                    *sizep = 0x10;
                    reg = c + 0x24;
                } else if (*sizep == 0x10) {
                    reg = c + 0x24;
                } else if (*sizep == 8) {
                    reg = c + 0x34;
                } else {
                    reg = c + 0x3c;
                }
            } else if (c >= 8) {
                reg = c + 0x34;
            } else {
                reg = (c == 0) ? 0x37 : (c == 2) ? 0x38 : 0x39;
            }
            break;
        }
        case 'b': { int c = (signed char)*p++; if (c != -1) base = c + 1; break; }
        case 'i': { int c = (signed char)*p++; index = c + 1; break; }
        case 'g': { int c = (signed char)*p++; if (c != 0) seg = c - 7; break; }
        case 'x': {                                 // scale 1/2/4/8 -> log2
            unsigned c = (unsigned)(signed char)*p++;
            int n = 0;
            while ((c >>= 1) != 0)
                n++;
            scale = n;
            break;
        }
        case 'd': case 'o':
            disp = *(int*)p;
            p += 4;
            break;
        case 'v':
            imm = *(int*)p;
            p += 4;
            break;
        case 's': {
            unsigned w = *(u16*)p;
            p += 2;
            if (w & 0x8000)
                w = (w & 0x7fff) | ((unsigned)*(u16*)p << 15), p += 2;
            ssym = symtablook((SSR**)st, w);
            if (FWvmMapSsrEntrys != 0 && ssym != 0 && SYMKIND(ssym) == 4)
                ssym = WvmMdMapSsrEntry(ssym, CurFunc);
            if (ssym != 0 && SYMKIND(ssym) == 3) {
                switch (op) {                       // label operand of a branch: mark its reference
                case 0xe: case 0xf: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14:
                case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
                    break;
                default:
                    RAW32(ssym, 0x43) |= 1;
                }
            }
            break;
        }
        default: __assume(0);
        }
    }
    if (hasPrefix) {
        if (kind > 5 && index == pseg)
            index = 6;
        if (base == pseg)
            base = 6;
        ssym = psym;
    }
    fsym = ssym;
    if (fsym != 0) {
        int sk = SYMKIND(fsym);
        if (sk == 1 || sk == 4 || (sk == 3 && kind != 10)) {
            usym = SymMakeUserVar(fsym);
            if ((usym->fl7 & 0x10) && ISVAR(usym)) {
                int a = 1 << (usym->alignCode - 1);
                if (MaxMustAlignSize <= a)
                    MaxMustAlignSize = a;
            }
        }
    }

    // ---- operand type ----
    dope = Opcode_dope[op];
    if ((dope & 1) && *sizep >= 4) {
        ty = (u16)*sizep | 0x5000;
    } else if (dope & 0x2000) {
        ty = (*sizep == 0x10) ? 0xf010 : (*sizep == 4 ? 0xf004 : 0xc008);
    } else if (dope & 0x4000) {
        ty = (*sizep == 1) ? 0x1001 : ((u16)*sizep | 0xd000);
    } else if (dope & 0x80000) {
        ty = (*sizep == 1) ? 0x1001 : ((u16)*sizep | 0xf000);
    } else if ((dope & 0x800000) && op != 0x1a5) {
        if (*sizep == 1)
            ty = 0x1001;
        else if (op == 0x1a8 && kind != 1)
            ty = 0x5008;
        else
            ty = (u16)*sizep | 0xf000;
    } else if (dope & 0x2000000) {
        ty = (*sizep == 1) ? 0x1001 : ((u16)*sizep | 0xf000);
    } else if (op != 0xf) {
        ty = (u16)*sizep | 0x1000;
    } else {
        ty = 0;
    }

    // ---- build the leaf for the operand kind ----
    switch (kind) {
    case 1:                                         // register
    case 20:                                        // register without size (rep prefix count registers)
        if (kind == 20) {
            l = TupAlloc(TK_REG);
            TTY(l) = 0x1004;
            l->u.reg.sym = &RegSym[(u16)reg];
            l->u.reg.reg = &RegSym[(u16)reg];
            OPC(l) = OPREG;
            *out = l;
            return p;
        }
        if (ty == 0xc008 && (reg < 0x4c || reg > 0x53)) {
            ty = 0x1004;
        } else {
            if (dope & 0x4000)
                ty = (u16)*sizep | 0xd000;
            else if (dope & 0x80000)
                ty = (u16)*sizep | 0xf000;
            else if ((dope & 0x800000) && op != 0x1a5)
                ty = (u16)*sizep | 0xf000;
            else if (dope & 0x2000000)
                ty = (u16)*sizep | 0xf000;
            else
                ty = (u16)ty;
        }
        l = TupAlloc(TK_REG);
        TTY(l) = (u16)ty;
        l->u.reg.sym = &RegSym[(u16)reg];
        l->u.reg.reg = &RegSym[(u16)reg];
        OPC(l) = OPREG;
        *out = l;
        return p;

    case 2:                                         // immediate
        if (usym == 0) {
            TUPLE* c;
            ty = (ty & 0xfff) > 4 ? 0x1001 : (u16)ty;
            c = TupAlloc(TK_ICONST);
            OPC(c) = OPICONST;
            TTY(c) = (u16)ty;
            c->u.icon.value = TupFixIval(imm, (TY)ty);
            *out = c;
            return p;
        }
        l = TupAlloc(TK_EA);
        OPC(l) = 0x281;                             // OPSEGOFF
        TTY(l) = (u16)ty;
        RAW32(l, 0x24) = (u32)usym;
        RAW32(l, 0x28) = (u32)imm;
        *out = l;
        return p;

    case 3:                                         // symbol + offset (+ segment)
        if (usym == 0)
            goto frame_size_const;
        if ((SYMKIND(ssym) == 4 && (RAW32(ssym, 0x37) & 0x400)) || SYMKIND(ssym) == 3) {
            l = TupAlloc(TK_EA);
            RAW32(l, 0x28) = (u32)disp;
            OPC(l) = 0x280;                         // OPSYMOFF
            TTY(l) = (u16)ty;
            RAW32(l, 0x24) = (u32)usym;
            SETSEG(l, seg);
            *out = l;
            return p;
        }
        if (op == 0x12) {
            if (disp >= 0)
                l = TupMakeDataAddr(0x27b, SymMakeEquiv(usym, (TY)ty, 0, disp));
            else {
                l = TupMakeDataAddr(0x27b, SymMakeEquiv(usym, (TY)ty, 0, 0));
                RAW32(l->u.sym.u.sym, 0x24) += disp;
            }
        } else {
            if (disp >= 0)
                l = TupMakeSym(0x27b, (TY)ty, SymMakeEquiv(usym, (TY)ty, 0, disp));
            else {
                l = TupMakeSym(0x27b, (TY)ty, SymMakeEquiv(usym, (TY)ty, 0, 0));
                RAW32(l->u.sym.u.sym, 0x24) += disp;
            }
        }
        SETSEG(l, seg);
        *out = l;
        return p;

    case 4:                                         // [disp + base]
    case 5:                                         // [sym + disp + base]
        if (op == 0x12) {                           // lea: an address
            if (usym != 0 && ISVAR(usym)) {
                l = TupMakeDataAddr(0x27a, SymMakeEquiv(usym, (TY)ty, 0, disp));
            } else {
                l = TupMakeEa(0x27c, (TY)ty, usym, disp, TupMakePhysReg(0x1004, base), 0);
            }
            SETSEG(l, seg);
            *out = l;
            return p;
        }
        if (usym != 0 && ISVAR(usym)) {
            l = TupMakeSym(0x27a, (TY)ty, SymMakeEquiv(usym, (TY)(ty & 0xfff), 0, disp));
            *out = l;
            return p;
        }
        l = TupMakeIndir(0x27c, (TY)ty, usym, disp, TupMakePhysReg(0x1004, base), 0, 0xff, 0);
        SETSEG(l, seg);
        *out = l;
        return p;

    case 6:                                         // [disp + base + index*scale]
    case 7:                                         // [sym + disp + base + index*scale]
        if (usym != 0 && ISVAR(usym) && base != 6) {
            index = base;
            base = 6;
        }
        if (op == 0x12) {
            if (usym != 0 && ISVAR(usym)) {
                TUPLE* z = TupAlloc(TK_REG);
                OPC(z) = OPREG;
                TTY(z) = 0x1004;
                z->u.reg.sym = &RegSym[(u16)index];
                z->u.reg.reg = &RegSym[(u16)index];
                l = TupMakeEa(0x27d, 0, usym, disp, z, 0);          // [approximate argument order]
            } else if (base != 0) {
                l = TupMakeEa(0x27d, (TY)ty, usym, disp, TupMakePhysReg(0x1004, index), TupMakePhysReg(0x1004, base));
            } else {
                l = TupMakeEa(0x27f, 0, usym, disp, TupMakePhysReg(0x1004, index), 0);
            }
        } else {
            if (usym != 0 && ISVAR(usym)) {
                TUPLE* z = TupAlloc(TK_REG);
                OPC(z) = OPREG;
                TTY(z) = 0x1004;
                z->u.reg.sym = &RegSym[(u16)index];
                z->u.reg.reg = &RegSym[(u16)index];
                l = TupMakeIndir(0x27d, (TY)ty, usym, disp, z, 0, 0xff, 0);
            } else if (base != 0) {
                l = TupMakeIndir(0x27d, (TY)ty, usym, disp, TupMakePhysReg(0x1004, index), TupMakePhysReg(0x1004, base), 0xff, 0);
            } else {
                l = TupMakeIndir(0x27f, (TY)ty, usym, disp, TupMakePhysReg(0x1004, index), 0, 0xff, 0);
            }
        }
        LFL2(l) = (u8)((LFL2(l) & ~7) | (seg & 7));
        LFL(l) = (u8)((LFL(l) & ~0xf) | (scale & 0xf));
        *out = l;
        return p;

    case 8:                                         // code label / function: branch target
        if (op == 0x1c8 || op == 0x1d2) {
            if (ssym == 0) {
                l = TupAlloc(TK_EA);
                OPC(l) = 0x286;                     // OPPCREL
                TTY(l) = 0x1004;
                RAW32(l, 0x24) = 0;
                RAW32(l, 0x28) = (u32)disp;
                *out = l;
                return p;
            }
            if (disp == 0)
                goto code_addr;
        }
        goto const_or_ea;

    case 9:
        goto const_or_ea;

    case 10:                                        // code address of a label/function
    code_addr:
        l = TupAlloc(TK_CODEADDR);
        OPC(l) = (SYMKIND(ssym) == 4) ? 0x283 : 0x284;
        l->u.sym.u.ssr = ssym;
        TTY(l) = TyPtrType;
        *out = l;
        return p;

    case 11:                                        // frame size placeholder
    frame_size_const:
        l = TupAlloc(TK_ICONST);
        TTY(l) = 0x1004;
        RAW32(l, 0x18) = 0;
        RAW32(l, 0x1c) = 0;
        OPC(l) = 0x287;                             // OPFRAMESIZE
        *out = l;
        return p;

    case 12:
        if (ssym == 0)
            goto const_or_ea;
        goto code_addr;

    case 16:                                        // [seg:disp] with no symbol
        l = TupAlloc(TK_INDIR);                     // memory reference
        OPC(l) = 0x282;                             // OPSEGOFF
        TTY(l) = (u16)ty;
        RAW32(l, 0x24) = 0;
        RAW32(l, 0x28) = (u32)disp;
        RAW32(l, 0x1c) = 0;
        {
            int al = (ty & 0xfff) ? (int)((ty & 0xfff) * 2 - 1) : 4;
            int n = 0;
            if (ty & 0xfff) {
                while ((al >>= 1) != 0)
                    n++;
                n++;
            } else {
                int k = 4;
                n = 0;
                do { n++; } while ((k >>= 1) != 0);
            }
            l->u.mem.align = MscRestrictAlign((TY)ty, n);
        }
        SETSEG(l, seg);
        *out = l;
        return p;

    case 21: case 22:
    default:
    const_or_ea:
        if (ssym == 0) {
            int v = disp;
            TUPLE* c;
            if ((ty & 0xfff) > 4)
                ty = 0x1001;
            c = TupAlloc(TK_ICONST);
            OPC(c) = OPICONST;
            TTY(c) = (u16)ty;
            c->u.icon.value = TupFixIval(v, (TY)ty);
            *out = c;
            return p;
        }
        l = TupAlloc(TK_EA);
        OPC(l) = 0x281;
        TTY(l) = (u16)ty;
        RAW32(l, 0x24) = (u32)usym;
        RAW32(l, 0x28) = (u32)disp;
        *out = l;
        return p;
    }
}

// 10c3dcf0 default register operand for an opcode that names none: the flags register (or ST0 for an x87 opcode)
TUPLE* __fastcall InaDefaultReg(int op, unsigned short ty)
{
    TUPLE* r;
    if ((Opcode_dope[op] & 1) && (ty & 0xfff) >= 4) {
        r = TupAlloc(TK_REG);
        TTY(r) = ty;
        OPC(r) = OPREG;
        r->u.reg.sym = &RegSym[0x2f];               // 0x10d0b110: ST0
        r->u.reg.reg = &RegSym[0x2f];
        return r;
    }
    r = TupAlloc(TK_REG);
    TTY(r) = 0x9000;
    OPC(r) = OPREG;
    r->u.reg.sym = &RegSym[0x75];                   // 0x10d0cb50: the flags register
    r->u.reg.reg = &RegSym[0x75];
    return r;
}

// 10c3dd50 mark in `kills` the registers an inline-asm instruction modifies; nonzero if it modifies esp/ebp
int __fastcall InaAsmPhysregInstrKills(TUPLE* t, SBV* kills)
{
    int espWritten = 0;
    int op = OPC(t);
    TUPLE* l;

    if (Opcode_dope[op] & 2)
        InaSetBitFold(0x75, kills);                 // writes the flags
    if (op > 0x1c8) {
        if (op == 0x1c9)
            goto call_kills;
    } else if (op >= 0x1c7) {
        goto jcc_like;
    } else {
        switch (op) {
        case 6: case 0x1f: case 0x20: case 0x22: case 0xfd: case 0xff: case 0x101: case 0x102:
            SbvSetBit(1, kills); SbvSetBit(3, kills);
            break;
        case 0xa: case 0x95: case 0x96: case 0x97: case 0x98: case 0x99: case 0xa0: case 0xa1: case 0xa6: case 0xda: case 0xde:
            SbvSetBit(1, kills);
            break;
        case 0xc: case 0xd: case 0xab: case 0xac: case 0xad:
            SbvSetBit(5, kills);
            break;
        case 0xe:
        call_kills:
            InaSetBitFold(1, kills); InaSetBitFold(3, kills); InaSetBitFold(2, kills); InaSetBitFold(5, kills);
            InaSetBitFold(0x75, kills);
            break;
        case 0x10: case 0xc6: case 0xc7:
        jcc_like:
            if (K(SRC(t)) == TK_CODEADDR && SYMKIND(SRC(t)->u.sym.u.ssr) == 4) {
                SbvSetBit(1, kills); SbvSetBit(3, kills); SbvSetBit(2, kills);
            }
            break;
        case 0x17: case 0x18: case 0x19: case 0xb5: case 0xb7: case 0xb8:
            SbvSetBit(2, kills);
            break;
        case 0x35: case 0x38:
            SbvSetBit(7, kills); SbvSetBit(8, kills);
            break;
        case 0x36: case 0x3a: case 0x3b:
            SbvSetBit(8, kills);
            break;
        case 0x37:
            SbvSetBit(1, kills); SbvSetBit(7, kills);
            break;
        case 0x39:
            SbvSetBit(7, kills);
            break;
        case 0x6c: case 0x6e:
            SbvSetBit(1, kills); SbvSetBit(0x80, kills);
            break;
        case 0x9f: case 0xdf:
            SbvSetBit(3, kills);
            break;
        case 0xaa:
            SbvSetBit(1, kills); SbvSetBit(3, kills); SbvSetBit(2, kills); SbvSetBit(7, kills);
            SbvSetBit(8, kills); SbvSetBit(4, kills); SbvSetBit(5, kills);
            break;
        case 0xfe:
            SbvSetBit(1, kills); SbvSetBit(4, kills); SbvSetBit(2, kills); SbvSetBit(2, kills);
            SbvSetBit(3, kills);
            break;
        }
    }
    if ((Opcode_dope[OPC(t)] & 1) || K(t) == TK_CALL) {     // x87 and calls: ST0..ST7
        InaSetBitFold(0x2f, kills);
        InaSetBitFold(0x30, kills);
        InaSetBitFold(0x31, kills);
        InaSetBitFold(0x32, kills);
        InaSetBitFold(0x33, kills);
        InaSetBitFold(0x34, kills);
        InaSetBitFold(0x35, kills);
        InaSetBitFold(0x36, kills);
    }
    for (l = DST(t); l != 0; l = NEXT(l)) {
        if (K(l) == TK_REG) {
            SYM* reg = l->u.reg.reg;
            if (reg == &RegSym[5]) {                // esp (0x10d0a150)
                espWritten = 1;
            } else if ((RegAttrib[reg->base->key] & 2) == 0) {
                SbvSetBitGInl(reg->key, kills);
            }
        }
    }
    return K(t) == TK_CALL ? 1 : espWritten;
}

// 10c3e210 over the instructions of an inline-asm tuple: registers killed -> `kills`, registers read -> `uses`;
// sets FASMHasFlow / FASMEBPMod / FASMEBXMod and clears Fpo_flag when ebp is read [approximate: stack-depth cases]
void __fastcall InaAsmPhysregKills(TUPLE* t, SBV* kills, SBV* uses)
{
    TUPLE* i;
    int espDelta = 0;               // local_c
    int fpDepth = 0;                // local_8: x87 stack depth change
    unsigned n;

    for (i = (TUPLE*)RAW32(t, 0x30); i != 0; i = NEXT(i)) {
        TUPLE* l;
        int pass;
        if (!(RAW8(i, 9) & 1))
            continue;
        if ((1 << (K(i) & 31)) & 0x140000)
            FASMHasFlow = 1;
        if (InaAsmPhysregInstrKills(i, kills))
            FASMEBPMod = 1;
        for (l = SRC(i); l != 0; l = NEXT(l)) {     // registers read
            if (K(l) == TK_REG && (RegAttrib[l->u.reg.reg->base->base->key] & 2) == 0)
                SbvSetBitInl(l->u.reg.reg->base->key, uses);
        }
        l = SRC(i);
        pass = 0;
        for (;;) {                                  // memory operands: which kinds of symbols does the asm touch
            if (l == 0) {
                if (pass != 0)
                    break;
                pass = 1;
                l = DST(i);
                if (l == 0)
                    break;
            }
            if (OPC(l) == 0x27a || OPC(l) == 0x27e) {
                SYM* s = (OPC(l) == 0x27a) ? l->u.sym.u.sym : (SYM*)RAW32(l, 0x24);
                if (s->kind == 5) {
                    RAW8(t, 0x34) |= 2;
                    l = NEXT(l);
                    continue;
                }
                if (s->kind == 3 || s->kind == 4 || s->kind == 6)
                    RAW8(t, 0x34) |= 1;
            }
            l = NEXT(l);
        }
        switch (OPC(i)) {
        case 0xc: case 0xb9:
            espDelta += 4;
            break;
        case 0xd: case 0xba:
            espDelta -= 4;
            break;
        case 0xaa:
            espDelta += (TTY(i) & 0xfff) * 8;
            break;
        case 0xab:
            espDelta += (TTY(i) & 0xfff);
            break;
        case 0xac:
            espDelta += -(int)(TTY(i) & 0xfff) * 8;
            break;
        case 0xad:
            espDelta -= (TTY(i) & 0xfff);
            break;
        default:
            if (Opcode_dope[OPC(i)] & 1) {
                fpDepth -= DopeRegDelta[OPC(i)];
            }
            break;
        }
    }
    if (espDelta != 0)
        FASMEBPMod = 1;
    n = 0x1f;                                       // x87 registers pushed by the asm
    if (fpDepth > 0) {
        do {
            --fpDepth;
            SbvSetBitInl(n, kills);
            n++;
        } while (fpDepth != 0);
    }
    if (SbvTestAndClrBit(6, kills))
        FASMEBPMod = 1;
    {
        struct { u32 base, lo, hi; }* node = *(void**)uses;
        if (node != 0 && node->base == 0 && (node->lo & 0x40))
            Fpo_flag = 0;
    }
    if ((Function->flags & 0x20000000)
        && ((Fpo_flag == 0 && (RAW32(FUNCPTR(Function->entry, 0x88), 0xb3) & 0x80000) == 0)
            || MdmIsFPOLegal(Function) == 0)
        && SbvTestAndClrBit(4, kills))
        FASMEBXMod = 1;
}
