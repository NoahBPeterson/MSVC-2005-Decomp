// c2.dll colormd.obj (F:\SP\vctools\compiler\utc\src\P2\colormd.c): the x86 half of the register allocator
// (Cmd*: register sets, immediate candidates, fold/substitute decisions, cost tables, post-spill clean-up).
// Spec: docs/c2/regalloc.md, regalloc_cost.md, immcand.md. Functions in original address order; status in colormd.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly; every function is here, none is tuned for bytes.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306)
#define ICE_FILE C2_SRCDIR L"colormd.c"

// ---- local macros: operand access (il.h overlays) ----
#define K(l)      ((l)->u.h.kind)
#define OP(l)     ((l)->u.h.opcode)
#define NX(l)     ((l)->u.h.next)
#define TYP(l)    ((l)->u.h.type)
#define TYSZ(l)   ((l)->u.h.type & 0xfff)
#define SRC(t)    ((t)->u.instr.src)
#define DST(t)    ((t)->u.instr.dst)
#define PREV(t)   ((t)->u.ins.prev)
#define SEQLO(t)  (*(u8*)&(t)->u.ins.seqno)         // INSTRHDR.seqno low byte: register allocator flag bits
#define LFL(l)    ((l)->u.leaf.lflags)
#define LFL2(l)   ((l)->u.leaf.lflags2)
#define LSYM(l)   ((l)->u.reg.sym)
#define LGR(l)    ((GLOBREG*)(l)->u.reg.reg)        // TK_REG leaf whose register is a GLOBREG (kind 2) after RewriteAsGlobregs
#define MEMK(k)   (((1 << (k)) & 0x60) != 0)        // leaf kinds 5, 6: address expression / memory reference
#define VARK(k)   ((k) >= SK_TMP && (k) <= SK_TA)   // SYM kinds 3..6
#define VARK4(k)  ((k) == 3 || (k) == 4 || (k) == 5 || (k) == 6)  // codegen 10: explicit || chain keeps 4 compares
#define ICV(l)    ((int)(l)->u.icon.value)          // low dword of an integer constant leaf
#define SYMPART(s) (*(u32*)&(s)->killedBy)          // SYM+0x3c: set to 1 by CmdIdentifyImmedCandidates (a smaller-than-full-width reference)
#define TKIND_CALL TK_CALL
#define FUNCFIRST(f) ((BLOCK*)(f)->fg->g.first)             // first BLOCK of the function

// ---- bit-vector helpers written with the shared out-of-line functions ----
static unsigned char SbvHas(SBV* v, unsigned n) { return v ? SbvTestBit(v, n) : 0; }

/* ======== colormd.obj ======== */

// 10c22eb0 build the register sets: AvailPhysRegs[], FPRegOrder, ByteAbleRegs, UnByteAbleRegs
// constant-bit-set inline: base 0, literal mask folds to an immediate (the original's byte pattern)
static __forceinline void CmdInitSetMask(SBV* v, unsigned mask)
{
    SBVNODE* p = v->head;
    while (p && p->base != 0)
        p = p->next;
    if (!p) {
        p = SbvAlloc(v);
        p->base = 0;
        p->next = v->head;
        v->head = p;
    }
    p->bits |= mask;
}

void __fastcall CmdInit(void)
{
    SBV* v;
    unsigned n;

    v = SbvCreateInl(4);                                // AvailPhysRegs[0]: the integer registers 1..8 but esp (5)
    for (n = 1; n <= 8; n++)
        if (n != 5)
            SbvSetBitInl(n, v);
    AvailPhysRegs[0] = v;

    v = SbvCreateInl(4);                                // AvailPhysRegs[1]: the x87 registers
    if (Module->flags44c & MODFLAG_MAPX87) {
        FPRegOrder[0] = 0x1f; FPRegOrder[1] = 0x20; FPRegOrder[2] = 0x21; FPRegOrder[3] = 0x22;
        FPRegOrder[4] = 0x23; FPRegOrder[5] = 0x24; FPRegOrder[6] = 0x25; FPRegOrder[7] = 0x26;
        FPRegOrder[8] = 0;
        for (n = 0x1f; n <= 0x26; n++)
            SbvSetBitInl(n, v);
    } else {
        FPRegOrder[0] = 0x2f; FPRegOrder[1] = 0x30; FPRegOrder[2] = 0x31;
        FPRegOrder[3] = 0x32; FPRegOrder[4] = 0x33; FPRegOrder[5] = 0x34;
        FPRegOrder[6] = 0;
    }
    AvailPhysRegs[1] = v;

    v = SbvCreateInl(4);                                // registers with a low byte: eax ecx edx ebx
    CmdInitSetMask(v, 2ULL); CmdInitSetMask(v, 4ULL); CmdInitSetMask(v, 8ULL); CmdInitSetMask(v, 0x10ULL);
    ByteAbleRegs = v;

    v = SbvCreateInl(4);                                // ebp esi edi
    CmdInitSetMask(v, 0x40ULL); CmdInitSetMask(v, 0x80ULL); CmdInitSetMask(v, 0x100ULL);
    UnByteAbleRegs = v;

    v = SbvCreateInl(4);                                // MMX registers
    for (n = 0x4c; n <= 0x53; n++)
        SbvSetBitInl(n, v);
    AvailPhysRegs[5] = v;

    v = SbvCreateInl(4);                                // XMM registers
    for (n = 0x54; n <= 0x5b; n++)
        SbvSetBitInl(n, v);
    AvailPhysRegs[6] = v;
}

// 10c23320 regAvail[]: which integer registers this function may allocate
void __fastcall CmdAdjustIntRegAvail(FUNC* f)
{
    regAvail[1] = 1;
    regAvail[2] = 1;
    regAvail[3] = 1;
    regAvail[4] = 1;
    regAvail[6] = 1;
    regAvail[7] = 1;
    regAvail[8] = 1;
    regAvail[5] = 0;
    if (MdmWillUseEbxConservative(f))
        regAvail[4] = 0;                                // ebx
    if ((f->flags & FUNCF_MUSTALIGN) || !(f->flags & 0x40))
        regAvail[6] = 0;                                // ebp (flags bit 6 = frame pointer omission allowed)
}

// 10c23380 number of allocatable integer registers
int __fastcall CmdGetNumIntRegs(FUNC* f)
{
    int n;

    CmdAdjustIntRegAvail(f);
    n = 0;
    if (regAvail[1])
        n = 1;
    if (regAvail[2] != 0) n++;
    if (regAvail[3] != 0) n++;
    if (regAvail[4] != 0) n++;
    if (regAvail[5] != 0) n++;
    if (regAvail[6] != 0) n++;
    if (regAvail[7] != 0) n++;
    if (regAvail[8] != 0) n++;
    if (MdmWillUseEbxConservative(f) != 0) {
        SBV* v = AvailPhysRegs[0];
        SBVNODE* p = v->head;
        if (p != 0 && p->base == 0) {
            p->bits &= 0xffffffffffffffefULL;
            if (p->bits == 0)
                SbvFreeNode(p, v);
        }
    } else {
        SBV* v = AvailPhysRegs[0];
        SBVNODE* p = v->head;
        if (p == 0 || p->base != 0) {
            p = SbvAlloc(v);
            p->base = 0;
            p->next = v->head;
            v->head = p;
        }
        p->bits |= 0x10ULL;
    }
    return n;
}

// 10c23460 start of the register order for a type's class (type word in ax: class = ty >> 12)
unsigned long* __fastcall CmdGetStartPos(unsigned short ty)
{
    switch (ty >> 12) {
    case 1: case 2: case 6:
        return (unsigned long*)IntPhysRegs;
    case 5:
        return (unsigned long*)GFXPhysRegs;
    case 0xc:
        return (unsigned long*)MMXPhysRegs;
    case 0xd: case 0xe: case 0xf:
        return (unsigned long*)XMMXPhysRegs;
    default:
        __assume(0);
    }
}

// 10c234c0 round-robin cursor of the type's class
unsigned long* __fastcall CmdGetNextPos(unsigned short ty)
{
    switch (ty >> 12) {
    case 1: case 2: case 6:
        return NextIntPos;
    case 5:
        return NextGFXPos;
    case 0xc:
        return NextMMXPos;
    case 0xd: case 0xe: case 0xf:
        return NextXMMXPos;
    default:
        __assume(0);
    }
}

// 10c23520
void __fastcall CmdSetNextPos(unsigned short ty, unsigned long* pos)
{
    switch (ty >> 12) {
    case 1: case 2: case 6:
        NextIntPos = pos;
        break;
    case 5:
        NextGFXPos = pos;
        /* fall through: the original also sets NextMMXPos */
    case 0xc:
        NextMMXPos = pos;
        break;
    case 0xd: case 0xe: case 0xf:
        NextXMMXPos = pos;
        break;
    default:
        __assume(0);
    }
}

// 10c23580 (also LoFixIndirections: the linker folded the two identical bodies)
void __fastcall CmdSpillPtrUse(TUPLE* t)
{
    if (OP(t) != OPILLEGAL) {
        LoFixIndir(t, DST(t), TupReplaceDst);
        LoFixIndir(t, SRC(t), TupReplaceSrc);
        if (SRC(t))
            LoFixIndir(t, NX(SRC(t)), TupReplaceSrc);
    }
}

// 10c23580 (identical to CmdSpillPtrUse)
void __fastcall LoFixIndirections(TUPLE* t)
{
    if (OP(t) != OPILLEGAL) {
        LoFixIndir(t, DST(t), TupReplaceDst);
        LoFixIndir(t, SRC(t), TupReplaceSrc);
        if (SRC(t))
            LoFixIndir(t, NX(SRC(t)), TupReplaceSrc);
    }
}

// 10c235c0 insert `reg = OPENTERLOAD sym` before t (sym: a variable, or a constant sym of kind SK_COMPLEX)
TUPLE* __fastcall CmdInsertEnter(SYM* sym, GLOBREG* g, TUPLE* t)
{
    TUPLE *src, *reg;
    TY ty;
    unsigned op;

    if (sym->kind == SK_COMPLEX) {
        TUPLE* c = sym->u28.leaf;
        ty = 0x1004;
        if (K(c) == TK_ICONST) {
            src = TupAlloc(TK_ICONST);
            OP(src) = OPICONST;
            TYP(src) = ty;
            src->u.icon.value = (i64)ICV(c);
        } else
            src = TupCopy(c);
    } else {
        if (RA_CANON(sym))
            sym = RA_CANON(sym);
        ty = 0x1004;
        if (sym->ty != 0x3004)
            ty = sym->ty;
        op = VARK4(sym->kind) ? OPLOCAL : OPGLOBAL;
        src = TupAlloc(TK_SYM);
        OP(src) = op;
        TYP(src) = ty;
        src->u.sym.u.sym = sym;
    }
    reg = TupAlloc(TK_REG);
    OP(reg) = OPREG;
    TYP(reg) = ty;
    reg->u.reg.sym = sym;
    reg->u.reg.reg = (SYM*)g;
    return TupMakeUnary(OPENTERLOAD, ty, reg, src, TupInsertBefore, t);
}

// 10c236b0 insert `sym = OPEXITSAVE reg` after t
TUPLE* __fastcall CmdInsertExit(SYM* sym, GLOBREG* g, TUPLE* t)
{
    TUPLE *mem, *reg;
    TY ty;
    unsigned op;

    ty = sym->ty;
    if (ty == 0x3004)
        ty = 0x1004;
    op = VARK(sym->kind) ? OPLOCAL : OPGLOBAL;
    reg = TupMakeReg(OPREG, ty, sym, (SYM*)g);
    mem = TupMakeSym(op, ty, sym);
    return TupMakeUnary(OPEXITSAVE, ty, mem, reg, TupInsertAfter, t);
}

// 10c23740 cost of loading sym into a register (size-ish units; SK_COMPLEX = a constant)
int __fastcall CmdLoadCost(SYM* sym)
{
    TUPLE* c;
    int v;

    if (Speed != 0)
        return (sym->kind != SK_COMPLEX) + 1;
    if (sym->kind == SK_COMPLEX) {
        c = sym->u28.leaf;
        if (K(c) == TK_ICONST) {
            v = ICV(c);
            if (v == 0)
                return 2;
            if (v == -1)
                return 3;
            return ((char)v != v) ? 5 : 3;
        }
        return 5;
    }
    if (!VARK4(sym->kind))
        return 6;
    return regAvail[6] + 3;
}

// 10c237c0 cost of using sym directly in instruction t instead of through a register
int __fastcall CmdSubCost(TUPLE* t, SYM* sym)
{
    TUPLE *leaf, *m;
    int v;
    unsigned op;

    if (K(t) == TK_EHINSTR && OP(t) == OPPROBE)
        return 0;
    if (Speed == 0) {
        if (sym->kind != SK_COMPLEX) {
            if (VARK4(sym->kind))
                return regAvail[6] + 1;
            return 4;
        }
        {
            leaf = sym->u28.leaf;
            if (K(leaf) == TK_ICONST) {
                v = ICV(leaf);
                if (v != 0) {
                    if (TupCmpIval(leaf, -1) == 0)
                        return 1;
                    if (OP(t) == OP_MOV) {
                        if (TYSZ(t) != 4 || (char)v != v)
                            return TYSZ(t) - 1;
                        if (K(DST(t)) != TK_REG)
                            return 3;
                        if (LGR(DST(t))->kind == SK_GR)
                            LFL2(DST(t)) |= 0x80;
                    } else if ((int)(char)v != v) {
                        return TYSZ(t);
                    }
                    return 1;
                }
                if (OP(t) == OP_MOV) {
                    m = DST(t);
                    if (K(m) != TK_REG)
                        return 1;
                    if (LGR(m)->kind == SK_GR)
                        LFL2(m) |= 0x80;
                } else {
                    if (OP(t) != 0x2f)
                        return 1;
                    m = SRC(t);
                    if (K(m) != TK_REG)
                        return 1;
                    if (LGR(m)->kind == SK_GR) {
                        LFL2(m) |= 0x80;
                        return 0;
                    }
                }
                return 0;
            }
        }
    }
    if (sym->kind != SK_COMPLEX)
        return 2;
    op = OP(t);
    if (op == 0 || op > 0x272 || (Opcode_dope[op] & 0x800))
        m = DST(t);
    else
        m = SRC(t);
    if (op != 0x2f || K(sym->u28.leaf) != TK_ICONST || ICV(sym->u28.leaf) != 0) {
        if (K(m) == TK_SYM || (K(m) == TK_INDIR && (m->u.mem.sym != 0 || m->u.mem.disp != 0)))
            return 1;
        if (K(m) == TK_REG && LGR(m)->kind == SK_GR && LSYM(m) != sym)
            LFL2(m) |= 0x80;
    }
    return 0;
}

// 10c23980 can `leaf` of instruction t be replaced by a memory operand (the register web spilled)? The big opcode switch
// follows the original's case groups: L_a3 (not the destination), L_e8 (also refuses small vector types), L_12 (never),
// L_111 (not the first source), L_7 (the general rule from Opcode_dope).
int __fastcall CmdCanDirectSubstitute(TUPLE* t, TUPLE* leaf)
{
    unsigned op;
    TUPLE *s0, *n;
    u8 k;

    if (LSYM(leaf)->kind == SK_COMPLEX)
        return 1;
    if (LFL(leaf) & 0x20)
        return 0;
    op = OP(t);
    if (op < 0x10f) {
        if (op == 0x10e)
            goto L_135;
        switch (op) {
        case 6:
            return 1;
        default:
            goto L_7;
        case 0xe:
            return leaf == SRC(t);
        case 0x12: case 0xd0: case 0xfe: case 0xff: case 0x100: case 0x101: case 0x102:
            return 0;
        case 0x33: case 0xca: case 0xcb: case 0xcc: case 0xcd: case 0xce: case 0xcf:
            s0 = SRC(t);
            if (leaf == NX(s0))
                return 0;
            if (K(NX(s0)) == TK_SYM || MEMK(K(NX(s0))))
                return 0;
            return 1;
        case 0xa3: case 0xc2: case 0xc3: case 0xc4: case 0xc5:
            goto L_a3;
        case 0xc1:
            if (leaf == DST(t))
                return 0;
            if (leaf == SRC(t))
                return 0;
            return 1;
        case 0xe8: case 0xec: case 0xed: case 0xf0: case 0xf1: case 0xf2: case 0xf3: case 0xfc:
            goto L_e8;
        }
    }
    if (op > 0x231) {
        switch (op) {
        case 0x262: case 0x263:
            goto L_e8;
        case 0x264: case 0x265:
            goto L_a3;
        case 0x268: case 0x269: case 0x298: case 0x2c9: case 0x2d9: case 0x2f1:
            return 0;
        case 0x294:
            if ((Module->flags44c & MODFLAG_MAPX87) && (TYP(DST(t)) & 0xf000) == 0x5000)
                return 0;
        }
        goto L_7;
    }
    if (op > 0x22b)
        goto L_a3;
    if (op > 0x164) {
        switch (op) {
        case 0x168: case 0x199:
            goto L_111;
        case 0x169: case 0x16a: case 0x16b: case 0x16c: case 0x16d: case 0x16e: case 0x16f: case 0x170:
        case 0x171: case 0x172: case 0x173: case 0x174: case 0x175: case 0x176: case 0x177: case 0x178:
        case 0x18f: case 0x190: case 0x191: case 0x1a6: case 0x1a8: case 0x1a9: case 0x1aa:
        case 0x1cf: case 0x1d0: case 0x1d1:
            goto L_a3;
        default:
            goto L_7;
        case 0x17b: case 0x180: case 0x185: case 0x186: case 0x187: case 0x188: case 0x18a:
        case 0x1cb: case 0x1cc: case 0x1cd: case 0x1ce: case 0x1e3:
            return 0;
        case 0x1fc: case 0x1fd:
            if ((TYP(leaf) & 0xf000) == 0xf000)
                return 0;
        case 0x18d:
            goto L_135;
        case 0x18e: case 0x194: case 0x195:
        case 0x1fe: case 0x1ff: case 0x200: case 0x201: case 0x202: case 0x203: case 0x204: case 0x205:
        case 0x206: case 0x207: case 0x208: case 0x209: case 0x20a: case 0x20b: case 0x20c: case 0x20d:
        case 0x20e: case 0x20f: case 0x210: case 0x211: case 0x212: case 0x213: case 0x214: case 0x215:
        case 0x216: case 0x217: case 0x218: case 0x219: case 0x21a: case 0x21b: case 0x21c: case 0x21d:
        case 0x21e: case 0x21f: case 0x220: case 0x221:
            goto L_e8;
        }
    }
    if (op != 0x164) {
        switch (op) {
        case 0x111: case 0x13d:
            goto L_111;
        case 0x112: case 0x113: case 0x114: case 0x115: case 0x116: case 0x117: case 0x134: case 0x14a:
        case 0x153: case 0x157: case 0x15a: case 0x15c: case 0x15d: case 0x15e:
            goto L_a3;
        default:
            goto L_7;
        case 0x11c: case 0x122: case 0x123: case 0x124: case 0x128: case 0x12e: case 0x144: case 0x145:
            return 0;
        case 0x12a: case 0x12b: case 0x12c: case 0x12d: case 0x12f: case 0x141: case 0x142: case 0x143:
        case 0x149:
            goto L_e8;
        case 0x135:
            break;
        }
    }
L_135:
    if ((TYP(t) & 0xf000) == 0xe000 && TYSZ(t) < 0x10)
        return 0;
L_e8:
    if ((TYP(t) & 0xf000) == 0xf000 && TYSZ(t) < 0x10)
        return 0;
    goto L_7;
L_111:
    if (leaf == SRC(t))
        return 0;
    goto L_7;
L_a3:
    return leaf != DST(t);
L_7:
    if (!(Opcode_dope[op] & 0x800)) {
        s0 = SRC(t);
        n = NX(s0);
        if (leaf == n) {
            k = K(s0);
            if (k != TK_SYM && !MEMK(k)) {
                if (LFL(n) & 0xf) {
                    TUPLE* oe = GrgGetOpeqDst(t, 0);
                    if (LSYM(oe) != LSYM(n))
                        return 0;
                }
                if (k != TK_REG)
                    return 1;
                if (LGR(s0)->kind != SK_GR)
                    return 1;
                if (LSYM(s0)->kind == SK_COMPLEX)
                    return 1;
                LFL2(s0) |= 0x80;
                return 1;
            }
        } else {
            if (n == 0) {
                if (K(s0) != TK_REG)
                    return 1;
            } else {
                if (K(n) == TK_SYM)
                    return 0;
                if (MEMK(K(n)))
                    return 0;
            }
            if ((LFL(s0) & 0xf) == 0 || LSYM(GrgGetOpeqDst(t, 0)) == LSYM(s0)) {
                if (n == 0)
                    return 1;
                if (K(n) != TK_REG)
                    return 1;
                if (LGR(n)->kind != SK_GR)
                    return 1;
                if (LSYM(n)->kind == SK_COMPLEX)
                    return 1;
                LFL2(n) |= 0x80;
                return 1;
            }
        }
    } else {
        n = DST(t);
        if (leaf == n) {
            s0 = SRC(t);
            k = K(s0);
            if (k != TK_SYM && !MEMK(k)) {
                if (k == TK_REG && LGR(s0)->kind == SK_GR && LSYM(s0)->kind != SK_COMPLEX) {
                    LFL2(s0) |= 0x80;
                    return 1;
                }
                return 1;
            }
        } else {
            k = K(n);
            if (k != TK_SYM && !MEMK(k) && leaf != NX(SRC(t))) {
                if (k != TK_REG)
                    return 1;
                if (LGR(n)->kind != SK_GR)
                    return 1;
                LFL2(n) |= 0x80;
                return 1;
            }
        }
    }
    return 0;
}

// 10c23fb0 may instruction t use an immediate operand as a register candidate? (0 for shifts, imul, enter, ...)
int __fastcall CmdCanEnregImmed(int other, TUPLE* t)
{
    unsigned op;
    TUPLE *p, *q;

    if (Wvm_flag != 0)
        return 0;
    op = OP(t);
    if (op > 0x129) {
        if (op <= 0x196) {
            if (op == 0x196)
                return 0;
            switch (op) {
            case 0x134: case 0x139: case 0x18f: case 0x190: case 0x191: case 0x192: case 0x193:
                break;
            default:
                return 1;
            }
            return 0;
        }
        switch (op) {
        case 0x1bd: case 0x20e: case 0x20f: case 0x210: case 0x211: case 0x212: case 0x213: case 0x214:
        case 0x215: case 0x298:
            return 0;
        default:
            return 1;
        }
    }
    if (op >= 0x128)
        return 0;
    switch (op) {
    case 1:                                             // mov R, 0 with R not a register candidate
        if (other != 0)
            return 1;
        p = SRC(t);
        if (K(p) != TK_ICONST)
            return 1;
        if ((int)ICV(p) != 0)
            return 1;
        q = DST(t);
        if (K(q) != TK_REG)
            return 1;
        if (LGR(q)->kind == SK_GR)
            return 1;
        break;
    default:
        return 1;
    case 4: case 6: case 7: case 8: case 10: case 0xb: case 0x25: case 0x26: case 0x27: case 0x28: case 0x29:
    case 0x2a: case 0x2b: case 0xa3: case 0xc1: case 0xca: case 0xcb: case 0xcc: case 0xcd: case 0xce: case 0xcf:
        break;
    case 0x2d: case 0x32:                               // add / sub on esp or ebp
        if (other != 0)
            return 1;
        q = DST(t);
        if (K(q) != TK_REG)
            return 1;
        if (q->u.reg.reg != &RegSym[6]) {
            if (q->u.reg.reg != &RegSym[5])
                return 1;
            return 0;
        }
        break;
    case 0x2f:                                          // cmp R, 0 with R not a register candidate
        if (other != 0)
            return 1;
        p = SRC(t);
        q = NX(p);
        if (K(q) == TK_ICONST && (int)ICV(q) == 0 && K(p) == TK_REG && LGR(p)->kind != SK_GR)
            return 0;
        return 1;
    }
    return 0;
}

// 10c242d0 a spilled web g no longer pays for the load: credit the other register candidate of instruction t
void __fastcall CmdUpdateCost(GLOBREG* g, TUPLE* t, BLOCK* b)
{
    TUPLE *l, *c;
    SYM* s;
    int cost;

    l = DST(t);
    if (!(K(l) == TK_REG && LGR(l)->kind == SK_GR && (GLOBREG*)l->u.reg.reg != g)) {
        l = SRC(t);
        if (!(K(l) == TK_REG && LGR(l)->kind == SK_GR && (GLOBREG*)l->u.reg.reg != g)) {
            if (!(NX(l) != 0 && (l = NX(l), K(l) == TK_REG && LGR(l)->kind == SK_GR && (GLOBREG*)l->u.reg.reg != g)))
                return;
        }
    }
    s = LSYM(l);
    if (s->kind == SK_COMPLEX) {
        if (Speed != 0) {
            LGR(l)->benefit += 1 << (b->f17e & 31);
            return;
        }
        c = s->u28.leaf;
        if (K(c) == TK_ICONST) {
            if (ICV(c) == 0) {
                if (OP(t) == OP_MOV || OP(t) == 0x2f) {
                    LGR(l)->benefit += 1;
                    return;
                }
            } else if (TupCmpIval(c, -1) != 0 && OP(t) == OP_MOV && TYSZ(t) == 4 && (char)ICV(c) == ICV(c)) {
                LGR(l)->benefit += 2;
                return;
            }
        }
    } else {
        cost = CmdLoadCost(s) - CmdSubCost(t, s);
        if (Speed != 0)
            cost = cost * (1 << (b->f17e & 31));
        LGR(l)->benefit += cost;
    }
}

// 10c24410 average load cost of the live webs and how many of them are variables; adds the average to *benefit
__declspec(noinline) int __fastcall CmdLoadCost(SYM* sym);
int __fastcall CmdGetEBPCostBenefit(BLOCK* b, SBV* live, int* benefit)
{
    int total = 0, nvars = 0, n = 0;
    unsigned id;
    GLOBREG* g;

    for (id = SbvNext(live); id != 0xffffffff; id = SbvNextInl(0)) {
        g = ColGetGlobregInl(id);
        total += CmdLoadCost(g->sym);
        if (VARK4(g->sym->kind))
            nvars++;
        n++;
    }
    if (n != 0)
        *benefit += total / n;
    return nvars;
}

// 10c24550 a `lea r, [base + index + disp]` whose registers are all webs can be folded into its uses
int __fastcall CmdCanFoldDef(TUPLE* t)
{
    TUPLE* m;

    if (NX(DST(t)) != 0)
        return 0;
    if (OP(t) != OP_LEA)
        return 0;
    m = SRC(t);
    if (K(m) != TK_EA)
        return 1;
    if (m->u.mem.base != 0 && LGR(m->u.mem.base)->kind != SK_GR)
        return 0;
    if (m->u.mem.index != 0 && LGR(m->u.mem.index)->kind != SK_GR)
        return 0;
    return 1;
}

// 10c24590 set of the globregs that are address components of def's source; *count = 1 unless one of them is uncoloured
SBV* __fastcall CmdGetComponents(TUPLE* def, int* count, int x)
{
    TUPLE* l;
    SBV* bv = 0;
    GLOBREG* g;

    *count = 1;
    for (l = SRC(def); l != 0; l = NX(l)) {
        if (!(LFL(l) & 0x20))
            continue;
        g = LGR(l);
        if (g->kind != SK_GR)
            goto fail;
        if (g != (GLOBREG*)x && g->color == 0)
            *count = 0;
        if (LFL2(l) & 0x10)
            goto fail;
        if (bv == 0)
            bv = SbvCreateInl(8);
        {
            unsigned id = ((GLOBREG*)(l->u.reg.reg))->id;
            unsigned* p = (unsigned*)SbvGetOrAddNode(bv, id);
            unsigned k = id & 63;
            p[1] |= ((unsigned*)&BIT_masks[k])[0];
            p[2] |= ((unsigned*)&BIT_masks[k])[1];
        }
    }
    return bv;
fail:
    if (bv)
        SbvFreeHInl(bv);
    return 0;
}

// 10c24660 may the lea behind leaf be folded into memref (nsrc = number of uses)?
int __fastcall CmdIsLegalFold(TUPLE* memref, TUPLE* leaf, int nsrc)
{
    TUPLE *dm, *idx;

    if (memref->u.mem.sym == 0 || SRC(LGR(leaf)->lastDef)->u.mem.sym == 0) {
        dm = SRC(LGR(leaf)->lastDef);
        if (memref->u.mem.base == leaf) {
            if ((LFL(memref) & 0xf) == 0) {
                idx = memref->u.mem.index;
                if (idx == 0 ||
                    (nsrc < 2 &&
                     (idx == 0 || idx->u.reg.reg != leaf->u.reg.reg ||
                      ((LFL(dm) & 0xf) == 0 && dm->u.mem.sym == 0))))
                    return 1;
            }
        } else if ((LFL(memref) & 0xf) == 0) {
            if (nsrc < 2)
                return 1;
            if (memref->u.mem.base == 0 && OP(memref) != OPLOCALSCALED)   // 0x27e
                return 1;
        }
    }
    return 0;
}

// 10c246d0 fold the lea `def` (the definition of leaf) into the memory operand of t that uses leaf
void __fastcall CmdDoFoldDef(TUPLE* t, TUPLE* def, TUPLE* leaf)
{
    TUPLE *mem, *dm, *nl, *ix, *list;
    int dup = 0;
    unsigned oldop;
    u8 fl;

    list = t;
    mem = TupFindMemRef(t, leaf, &list);
    LFL(leaf) &= ~0x20;
    TupRemoveSrc(t, leaf);
    dm = SRC(def);
    if (dm->u.mem.base == 0) {
        if (mem->u.mem.base == leaf)
            mem->u.mem.base = 0;
    } else if (mem->u.mem.base == leaf) {
        nl = TupCopy(dm->u.mem.base);
        mem->u.mem.base = nl;
        LFL(nl) |= 0x20;
        LFL(nl) &= ~0x10;
        TupAppendSrc(t, nl);
    } else {
        if (LFL(mem) & 0xf)
            mem->u.mem.disp += ((1 << (LFL(mem) & 0xf)) - 1) * dm->u.mem.disp;
        nl = TupCopy(dm->u.mem.base);
        mem->u.mem.index = nl;
        LFL(nl) |= 0x20;
        LFL(nl) &= ~0x10;
        TupAppendSrc(t, nl);
    }
    if (dm->u.mem.index != 0) {
        ix = mem->u.mem.index;
        if (ix != 0 && ix != leaf) {
            if (ix->u.reg.reg == DST(def)->u.reg.reg) {
                LFL(ix) &= ~0x20;
                dup = 1;
                TupRemoveSrc(t, mem->u.mem.index);
            } else {
                mem->u.mem.base = ix;
            }
        }
        nl = TupCopy(dm->u.mem.index);
        mem->u.mem.index = nl;
        LFL(nl) |= 0x20;
        LFL(nl) &= ~0x10;
        TupAppendSrc(t, nl);
        LFL(mem) = (LFL(mem) & ~0xf) | (LFL(dm) & 0xf);
        fl = LFL(mem);
        if (dup)
            LFL(mem) = (((fl + 1) ^ fl) & 0xf) ^ fl;    // scale log2 + 1: the two index registers were the same
    }
    mem->u.mem.disp += dm->u.mem.disp;
    if (dm->u.mem.sym != 0)
        mem->u.mem.sym = dm->u.mem.sym;
    ix = mem->u.mem.base;
    oldop = OP(mem);
    if (ix != 0) {
        if (mem->u.mem.index == 0) {
            OP(mem) = OPBASED;                              // 0x27c
        } else {
            OP(mem) = OPINDEXED;                          // 0x27d
            {
                GLOBREG* bg = LGR(mem->u.mem.base);
                TUPLE* bdef = bg->lastDef;
                if (bdef != 0 && OP(bdef) == OP_LEA && OP(SRC(bdef)) != OPBASED)
                    bg->fl5 |= 4;
            }
            {
                GLOBREG* ig = LGR(mem->u.mem.index);
                TUPLE* idef = ig->lastDef;
                if (idef != 0 && OP(idef) == OP_LEA && OP(SRC(idef)) != OPBASED)
                    ig->fl5 |= 4;
            }
        }
    } else {
        if (mem->u.mem.sym == 0 ||
            !((mem->u.mem.sym->kind) == 3 || (mem->u.mem.sym->kind) == 4 ||
              (mem->u.mem.sym->kind) == 5 || (mem->u.mem.sym->kind) == 6))
            OP(mem) = OPSCALED;                      // 0x27f OPINDEXED-less form: index only, no symbol
        else
            OP(mem) = OPLOCALSCALED;                      // 0x27e
        {
            GLOBREG* ig = LGR(mem->u.mem.index);
            TUPLE* idef = ig->lastDef;
            if (idef != 0 && OP(idef) == OP_LEA && OP(SRC(idef)) != OPBASED)
                ig->fl5 |= 4;
        }
    }
    if (OP(t) == OP_LEA && K(DST(t)) == TK_REG && LGR(DST(t))->kind == SK_GR && OP(mem) != oldop)
        LGR(DST(t))->fl5 |= 4;
}

// 10c24900 code-size benefit of not folding def (a lea) into memref: displacement size classes
int __fastcall CmdNoFoldBenefit(TUPLE* def, TUPLE* memref)
{
    TUPLE* dm;
    int r, d, m;

    if (Speed != 0)
        return 0;
    dm = SRC(def);
    if (OP(dm) == OPLOCALSCALED) {                        // 0x27e
        r = memref->u.mem.disp == 0;
    } else {
        d = dm->u.mem.disp;
        if (dm->u.mem.sym == 0 && d > -0x81 && d < 0x80) {
            r = 0;
            if (d != 0) {
                m = memref->u.mem.disp;
                if (m == 0) {
                    r = 1;
                } else if (m > -0x81 && m < 0x80 && (m + d < -0x80 || m + d > 0x7f)) {
                    r = 3;
                }
            }
        } else {
            m = memref->u.mem.disp;
            if (m == 0)
                r = 4;
            else if (m > -0x81 && m < 0x80)
                r = 3;
            else
                r = 0;
        }
    }
    if (dm->u.mem.index != 0)
        r++;
    return r;
}

// 10c24990 is t a lea of a form that is cheaper folded into its uses (base/index only)?
int __fastcall CmdTooCheapDef(TUPLE* t)
{
    TUPLE *m;
    int op;

    if (NX(DST(t)) != 0) {
        if (K(NX(DST(t))) != TK_SYMSET)               // original checks kind 0xc here
            return 0;
        if (!(LFL(NX(DST(t))) & 0x40))
            return 0;
    }
    if (OP(t) != OP_LEA)
        return 0;
    m = SRC(t);
    if (K(m) != TK_EA)
        return 0;
    op = OP(m);
    if (op == OPBASED) {
        if (LGR(m->u.mem.base)->kind == SK_GR)
            goto good;
        return 0;
    }
    if (op == OPSCALED) {                             // 0x27f
        if (Speed == 0)
            return 0;
        if (LGR(m->u.mem.index)->kind == SK_GR)
            goto good;
        return 0;
    }
    if (op != OPINDEXED)                              // 0x27d
        return 0;
    if (Speed == 0)
        return 0;
    if (LGR(m->u.mem.base)->kind != SK_GR)
        return 0;
    if (LGR(m->u.mem.index)->kind == SK_GR)
        goto good;
    return 0;
good:
    return 1;
}

// 10c24a20 can the too-cheap lea behind leaf be folded into t's memory operand?
int __fastcall CmdCanFoldTooCheapDef(TUPLE* leaf, TUPLE* t)
{
    TUPLE *def, *dm, *mem, *list;
    int dop;

    def = LGR(leaf)->lastDef;
    dm = SRC(def);
    dop = OP(dm);
    if (dop != OPBASED) {
        list = t;
        mem = TupFindMemRef(t, leaf, &list);
        if ((OP(mem) != OPBASED &&
             ((dop != OPSCALED || (LFL(mem) & 0xf) != 0) ||
              (mem->u.mem.base != 0 &&
               (mem->u.mem.index != 0 && mem->u.mem.base->u.reg.reg == mem->u.mem.index->u.reg.reg &&
                (LFL(dm) & 0xf) == 3)))) ||
            (dm->u.mem.sym != 0 && mem->u.mem.sym != 0))
            return 0;
    }
    return 1;
}

// 10c24aa0 after the spills of one split batch (class 0): a use that can read memory directly gives up its register
// web when no other split point needs it. splits = DEFLIST of def tuples; regs = the batch's globreg set
void __fastcall CmdReduceSplits(DEFLIST* splits, SBV* regs, SYM* g)
{
    SBV *hot, *cand, *other, *sset, *s2;
    DEFLIST *dl, *d2;
    TUPLE *leaf, *t, *at;
    GLOBREG *gr, *rg;
    BLOCK* blk;
    unsigned id;

    hot = SbvCreateInl(8);                                 // webs with a positive benefit that are not constants
    for (id = SbvNext(regs); id != 0xffffffff; id = SbvNextInl(0)) {
        rg = ColGetGlobregInl(id);
        if (rg->sym->kind != SK_COMPLEX && rg->benefit > 0)
            SbvSetBitGInl(id, hot);
    }
    for (dl = splits; dl != 0; dl = dl->next) {
        t = dl->tup;
        if (t == 0)
            continue;
        sset = NX(t)->u.ins.x20.split;                  // the split point after the def
        if (!SbvAnyCommon(sset, hot) || SEQLO(t) != 1)
            continue;
        leaf = TryToDirectSubstitute(t, g);
        if (leaf == 0)
            continue;
        cand = SbvCreateFrom(sset);
        SbvAnd(hot, cand);
        other = SbvCreateInl(8);
        for (d2 = splits; d2 != 0; d2 = d2->next) {
            if (d2->tup != 0 && d2 != dl) {
                s2 = NX(d2->tup)->u.ins.x20.split;
                if (SbvAnyCommon(s2, cand))
                    SbvOr(s2, other);
            }
        }
        SbvAnd(cand, other);
        gr = LGR(leaf);
        if (other->head == 0 || gr->benefit < 1) {
            SbvMinus(cand, sset);
            SbvMinus(other, cand);
            SbvMinus(cand, regs);
            SEQLO(dl->tup) = 0;
            SbvSetBitInl(gr->id, sset);
            SbvSetBitInl(gr->id, regs);
            for (at = dl->tup; !(K(at) == TK_BLOCK && at->u.ins.x20.bb != 0); at = PREV(at))
                ;
            blk = at->u.ins.x20.bb;
            if (blk->loop != 0)
                GrgUpdateLoopRefs(blk->loop, LSYM(leaf));
            if (LFL2(leaf) & 0x80)
                CmdUpdateCost(gr, dl->tup, blk);
            leaf->u.reg.reg = 0;
            K(leaf) = TK_SYM;
            OP(leaf) = SymExtractOpcode[LSYM(leaf)->kind];
            LEAF_GLOBID(leaf) = gr->id;
            gr->fl5 |= 8;
        }
        SbvFree(cand);
        SbvFree(other);
    }
    SbvFree(hot);
}

// 10c24f00 the register leaf of t (an instruction that could read memory) that a spill of its web could turn into memory
static TUPLE* __fastcall TryToDirectSubstitute(TUPLE* t, SYM* g)
{
    unsigned op = OP(t);
    TUPLE *d, *s0, *l;
    GLOBREG* gr;

    if (op <= 0)
        return 0;
    if (op >= 0x273)
        return 0;
    if (K(t) == TK_CALL)
        return 0;
    d = DST(t);
    if (d != 0 && (K(d) != TK_REG || SRC(t) == 0 || NX(SRC(t)) == 0))
        return 0;
    s0 = SRC(t);
    for (l = s0; l != 0; l = NX(l)) {
        if (K(l) == TK_SYM)
            return 0;
        if (MEMK(K(l)))
            return 0;
    }
    for (l = s0; l != 0; l = NX(l)) {
        if (K(l) == TK_REG && (gr = LGR(l))->kind == SK_GR && (SYM*)gr != g &&
            gr->color == 0 && LSYM(l)->kind != SK_COMPLEX && LSYM(l)->kind != SK_TMP &&
            (d == 0 || (GLOBREG*)d->u.reg.reg != gr) && op != 0xca && op != 0xcb) {
            if (op != 0x33)
                return l;
            if (l == s0)
                return l;
        }
    }
    return 0;
}

// 10c24fe0 an instruction t that needs byte-addressable registers for several webs: constants become immediates, the
// other webs are restricted or split. Returns the split point made (or reused), else 0
TUPLE* __fastcall CmdProcessBytePressure(TUPLE* t, SBV* live, SYM* g)
{
    SBV* imm = 0;
    TUPLE *l, *d, *ret;
    GLOBREG* gr;
    int nuses = 0;
    unsigned id;

    for (l = SRC(t); l != 0; l = NX(l)) {
        if (K(l) == TK_REG && (gr = LGR(l))->kind == SK_GR && (SYM*)gr != g && gr->color == 0) {
            if (LSYM(l)->kind == SK_COMPLEX) {
                if (imm == 0)
                    imm = SbvCreate(8);
                SbvSetBitGInl(gr->id, imm);
                l = GrgChangeRegToImmed(t, l, 0);
            } else {
                nuses++;
            }
        }
    }
    for (id = SbvNext(live); id != 0xffffffff; id = SbvNext(0)) {
        gr = ColGetGlobregInl(id);
        if ((SYM*)gr == g || gr->color != 0)
            continue;
        if (SbvTestBitInl(imm, id))
            continue;
        if (SbvAnyCommon(gr->avail, UnByteAbleRegs)) {
            if (nuses > 1) {
                for (l = SRC(t); l != 0; l = NX(l)) {
                    if (K(l) == TK_REG && LGR(l) == gr) {
                        for (d = DST(t); d != 0; d = NX(d))
                            if (K(d) == TK_REG && LGR(d) == gr)
                                goto restrict;
                        goto make_imm;
                    }
                }
            }
        restrict:
            SbvAnd(UnByteAbleRegs, gr->avail);
            goto next;
        }
    make_imm:
        // the web may get registers without a low byte: keep it, but make it a candidate for a split here
        gr->fl6 |= 2;
        for (l = DST(t); l != 0; l = NX(l))
            if (K(l) == TK_REG && LGR(l) == gr)
                goto next;
        if (gr->fl5 & 0x80) {
            for (l = SRC(t); l != 0; l = NX(l)) {
                if (K(l) == TK_REG && LGR(l) == gr) {
                    d = DST(t);
                    if (TYSZ(SRC(t)) == 1 &&
                        (d == 0 || K(d) != TK_REG || TYSZ(d) != 1 || LGR(d)->kind != SK_GR ||
                         LGR(d) == gr || LGR(d)->color != 0))
                        goto next;
                    break;
                }
            }
        }
        if (imm == 0)
            imm = SbvCreate(8);
        SbvSetBitGInl(id, imm);
        if (nuses > 1) {
            for (l = SRC(t); l != 0; l = NX(l)) {
                if (K(l) == TK_REG && LGR(l) == gr) {
                    ColMakeSplitPointOne(id, PREV(t));
                    break;
                }
            }
        }
    next:;
    }
    if (imm == 0)
        return 0;
    if (SEQLO(t) == 0 || K(NX(t)) != TK_SPLITPOINT) {
        ret = ColMakeSplitPoint(t, 0, 0, imm);
    } else {
        ret = NX(t);
        SbvOr(imm, ret->u.ins.x20.split);
    }
    SbvFree(imm);
    return ret;
}

// 10c253e0 shrink the OPENTERLOADs of g to `size` bytes
void __fastcall CmdShrinkEnterloads(GLOBREG* g, int size)
{
    BLOCK* b;
    TUPLE* t;
    TY ty;
    SYM* eq;

    b = g->firstBlk;
    for (;;) {
        for (t = b->first; t != b->end; t = NX(t)) {
            if (OP(t) == OPENTERLOAD && DST(t)->u.reg.reg == (SYM*)g) {
                ty = (TYP(t) & 0xf000) | size;
                if (K(SRC(t)) == TK_SYM) {
                    eq = SymMakeEquiv(LSYM(SRC(t)), ty, size, 0);
                    LSYM(DST(t)) = eq;
                    LSYM(SRC(t)) = eq;
                }
                TYP(DST(t)) = ty;
                TYP(SRC(t)) = ty;
                TYP(t) = ty;
            }
        }
        if (b == g->lastBlk)
            break;
        b = (BLOCK*)b->n.next;
    }
}

// 10c25470 g's byte uses become immediates (the web is spilled but it is a constant)
void __fastcall CmdSpillImmedBytes(GLOBREG* g)
{
    BLOCK* b;
    TUPLE *t, *l;

    g->fl5 &= 0x7f;
    b = g->firstBlk;
    for (;;) {
        if (SbvTestBitInl(b->present, g->id)) {
            for (t = b->first; t != b->end; t = NX(t)) {
                if (t->u.h.iflags & 1) {
                    for (l = SRC(t); l != 0; l = NX(l)) {
                        if (K(l) == TK_REG && LGR(l) == g && TYSZ(l) == 1) {
                            l = GrgChangeRegToImmed(t, l, 0);
                            g->nrefs--;
                            b->n.flags |= 0x40000;
                        }
                    }
                }
            }
            if (b == g->lastBlk)
                return;
        }
        b = (BLOCK*)b->n.next;
    }
}

// 10c25530 set the segment override of g's loads and stores to seg (clear it on other uses)
void __fastcall CmdFixSegRefs(GLOBREG* g, unsigned char seg)
{
    BLOCK* b;
    TUPLE *t, *l;
    int pass;

    b = g->firstBlk;
    for (;;) {
        if (SbvTestBitInl(b->present, g->id)) {
            for (t = b->first; t != b->end; t = NX(t)) {
                if (t->u.h.iflags & 1) {
                    if (OP(t) == OPENTERLOAD) {
                        if (LGR(DST(t)) == g)
                            LFL2(SRC(t)) ^= (LFL2(SRC(t)) ^ seg) & 7;
                    } else if (OP(t) == OPEXITSAVE) {
                        if (LGR(SRC(t)) == g)
                            LFL2(DST(t)) ^= (LFL2(DST(t)) ^ seg) & 7;
                    } else {
                        for (pass = 0; pass < 2; pass++) {
                            l = pass == 0 ? DST(t) : SRC(t);
                            for (; l != 0; l = NX(l))
                                if (K(l) == TK_REG && LGR(l) == g)
                                    LFL2(l) &= 0xf8;
                        }
                    }
                }
            }
            if (b == g->lastBlk)
                return;
        }
        b = (BLOCK*)b->n.next;
    }
}

// 10c25630 `g = g + K` just before t: fold the constant into t's address operands and delete the add
void __fastcall CmdFoldCheapAdd(TUPLE* t, GLOBREG* g)
{
    TUPLE *p, *d, *l, *m, *fl, *list;
    int amt;

    p = PREV(t);
    if ((p->u.h.iflags & 1) && (d = DST(p)) != 0 && K(d) == TK_REG && LGR(d) == g) {
        if (OP(p) == 0x1e) {                            // dec
            amt = -1;
        } else if (OP(p) == 0x21) {                     // inc
            amt = 1;
        } else {
            if (OP(p) != OP_ADD)
                return;
            if (K(NX(SRC(p))) != TK_ICONST)
                return;
            amt = ICV(NX(SRC(p)));
        }
        fl = TupFindDstRegInterf(p, &RegSym[117]);      // flags register still needed?
        if (fl != 0 && (K(fl) == TK_REG || K(fl) == TK_SYM) && LSYM(fl)->kind == SK_TMP)
            return;
        for (l = SRC(t); l != 0; l = NX(l))
            if (K(l) == TK_REG && LGR(l) == g && !(LFL(l) & 0x20))
                return;
        for (l = SRC(t); l != 0; l = NX(l)) {
            if (K(l) == TK_REG && LGR(l) == g) {
                list = t;
                m = TupFindMemRef(t, l, &list);
                if (m->u.mem.index == l && (LFL(m) & 0xf) != 0)
                    m->u.mem.disp += ((1 << (LFL(m) & 0xf)) - 1) * amt;
                m->u.mem.disp += amt;
            }
        }
        NX(PREV(p)) = NX(p);
        PREV(NX(p)) = PREV(p);
        TupFree(p);
    }
}

// 10c25770 mark operands of read-modify-write instructions (op= forms) so the web keeps the same register
void __fastcall CmdFlagOpeq(TUPLE* t)
{
    unsigned op;
    TUPLE* m;

    if (Wvm_flag != 0)
        return;
    op = OP(t);
    if (op == OPHARDINTRIN && (int)SRC(t)->u.icon.value == 0x6e2) {     // 0x298
        m = DST(t);
    } else {
        if (op <= 0 || op >= 0x273)
            return;
        if (!(Opcode_dope[op] & 0x40))
            return;
        if (K(SRC(t)) == TK_REG && LGR(SRC(t))->kind == SK_GR) {
            LFL(DST(t)) = (LFL(DST(t)) & 0xf1) | 1;
            LFL(SRC(t)) = (LFL(SRC(t)) & 0xf1) | 1;
        }
        if (OP(t) != 9 && OP(t) != 0xd9)
            return;
        if (LGR(NX(SRC(t)))->kind != SK_GR)
            return;
        m = NX(DST(t));
    }
    LFL(m) = (LFL(m) & 0xf2) | 2;
    LFL(NX(SRC(t))) = (LFL(NX(SRC(t))) & 0xf2) | 2;
}

// 10c25830 spill the single use `leaf` of g in t: read memory directly if t can, else load a temporary before t
TUPLE* __fastcall CmdSpillSingleUse(TUPLE* leaf, TUPLE* t)
{
    TUPLE *tmp, *r;

    LEAF_GLOBID(leaf) = 0;
    if (CmdCanDirectSubstitute(t, leaf) && (OP(t) != OP_PUSH || Speed == 0)) {
        leaf->u.reg.reg = 0;
        K(leaf) = TK_SYM;
        OP(leaf) = SymExtractOpcode[LSYM(leaf)->kind];
        return leaf;
    }
    leaf->u.reg.reg = 0;
    K(leaf) = TK_SYM;
    OP(leaf) = SymExtractOpcode[LSYM(leaf)->kind];
    tmp = TupMakeTmpUnary(LoMoveOpcode(TYP(leaf)), TYP(leaf), leaf, TupInsertBefore, t);
    if ((TYP(tmp) & 0xf000) == 0xc000)
        LoAddMMXSideEffects(tmp);
    LFL2(DST(tmp)) |= 0x10;
    if (TYSZ(leaf) == 1)
        LGR(DST(tmp))->fl5 |= 0x80;
    r = TupReplaceSrc(t, leaf, DST(tmp));
    LFL2(r) |= 0x10;
    return r;
}

// 10c25900 spill the single def `leaf` of t: the following OPEXITSAVE becomes the store, or a temporary is stored
TUPLE* __fastcall CmdSpillSingleDef(TUPLE* t, TUPLE* leaf)
{
    TUPLE *n, *nl, *r, *s;
    SYM* tmp;
    TY ty;

    for (n = NX(t);; n = NX(n)) {
        if (OP(n) == OPEXITSAVE && SRC(n)->u.reg.reg == leaf->u.reg.reg) {
            if (CmdCanDirectSubstitute(n, leaf)) {
                NX(PREV(n)) = NX(n);
                PREV(NX(n)) = PREV(n);
                TupFree(n);
                leaf->u.reg.reg = 0;
                K(leaf) = TK_SYM;
                OP(leaf) = SymExtractOpcode[LSYM(leaf)->kind];
                return leaf;
            }
            ty = TYP(leaf);
            tmp = SymMakeTmpReg(ty);
            nl = TupMakeReg(OPREG, ty, tmp, tmp);
            r = TupReplaceDst(t, leaf, nl);
            LFL2(r) |= 0x10;
            nl->u.reg.reg->def = t;
            if (TYSZ(r) == 1)
                LGR(nl)->fl5 |= 0x80;
            s = TupReplaceSrc(n, SRC(n), nl);
            LFL2(s) |= 0x10;
            OP(n) = LoMoveOpcode(ty);
            return r;
        }
    }
}

// 10c25a00 per-register use counts for CmdPostspill: callee-saved registers start high, the rest and the x87 registers at 0
void __fastcall CmdInitPhysregsForPostspill(void)
{
    int i = 0, r = 1, nx;

    do {
        i++;
        *(u32*)&RegSym[r].canon = 0x1000000;
        r = IntRegOrder[i];
    } while (r != 7);
    r = 7;
    do {
        i++;
        nx = IntRegOrder[i];
        *(u32*)&RegSym[r].canon = 0;
        r = nx;
    } while (nx != 0);
    if (Module->flags44c & MODFLAG_MAPX87) {
        int j = 0;
        r = FPRegOrder[0];
        while (r != 0) {
            j++;
            nx = FPRegOrder[j];
            *(u32*)&RegSym[r].canon = 0;
            r = nx;
        }
    }
}

// 10c25a90 give back callee-saved registers that ended up used little, then maybe remap ebp to a callee-saved register
void __fastcall CmdPostspill(FUNC* f)
{
    int i;
    SYM* r;

    if (!(f->entry->flags & 0x1000) && !(f->flags & FUNCF_EH20)) {
        i = 0;
        do {
            r = &RegSym[IntRegOrder[i]];
            if (*(int*)&r->canon <= 2) {
                SpillReg(f, r);
                RegUsed[r->key] = 0;
            }
            i++;
        } while (IntRegOrder[i] != 0);
    }
    if (regAvail[6] != 0 && CalleeUsedEbp != 0 && Speed == 0 && fEBPisParam == 0) {
        if (EbxModified == 0) {
            RemapEBP(f, &RegSym[4]);
            EbxModified = 1;
        } else if (CalleeUsedEsi == 0) {
            RemapEBP(f, &RegSym[7]);
            CalleeUsedEsi = 1;
        } else if (CalleeUsedEdi == 0) {
            RemapEBP(f, &RegSym[8]);
            CalleeUsedEdi = 1;
        } else {
            return;
        }
        CalleeUsedEbp = 0;
    }
}

// 10c25bb0 remove every use of register reg: delete instructions that define it, replace its sources by the constant
void __fastcall SpillReg(FUNC* f, SYM* reg)
{
    TUPLE *t, *next, *l, *c, *nw;
    i64 v;
    int shift;
    TY ty;

    t = FUNCFIRST(f)->first;
    while (t != 0) {
        next = NX(t);
        if (!(t->u.h.iflags & 1)) {
            t = next;
            continue;
        }
        for (l = DST(t); l != 0; l = NX(l)) {
            if (K(l) == TK_REG && l->u.reg.reg->base == reg) {
                NX(PREV(t)) = next;
                PREV(next) = PREV(t);
                TupFree(t);
                goto next_tuple;
            }
        }
        for (l = SRC(t); l != 0; l = NX(l)) {
            if (K(l) == TK_REG && l->u.reg.reg->base == reg) {
                c = LSYM(l)->u28.leaf;
                if (K(c) == TK_ICONST) {
                    // inlined TupMakeIntConst: TupAlloc(7) + TupFixIval
                    v = c->u.icon.value;
                    ty = TYP(l);
                    nw = TupSizeFreeList[32];
                    if (nw != 0) {
                        TupSizeFreeList[32] = nw->u.h.next;
                    } else {
                        nw = TupSizeFreeList[36];
                        if (nw != 0) {
                            TupSizeFreeList[36] = nw->u.h.next;
                            memset(nw, 0, 32);
                        } else {
                            nw = (TUPLE*)getmem(0, 32);
                        }
                    }
                    nw->u.h.type = ty;
                    nw->u.h.kind = TK_ICONST;
                    nw->u.h.opcode = OPICONST;
                    shift = (8 - (ty & 0xfff)) * 8;
                    if ((ty & 0xf000) == 0x2000)
                        v = v & ((unsigned __int64)-1 >> shift);
                    else
                        v = (v << shift) >> shift;
                    nw->u.icon.value = v;
                } else {
                    nw = TupCopy(c);
                }
                l = TupReplaceSrc(t, l, nw);
            }
        }
        t = next;
    next_tuple:
        t = next;
    }
}

// 10c25d70 ebp operands become the sub-register of reg (ebx/esi/edi) of the same size
void __fastcall RemapEBP(FUNC* f, SYM* reg)
{
    TUPLE *t, *l;
    SYM* s;
    int pass;

    for (t = FUNCFIRST(f)->first; t != 0; t = NX(t)) {
        if (!(t->u.h.iflags & 1))
            continue;
        for (pass = 0; pass < 2; pass++) {
            l = pass == 0 ? DST(t) : SRC(t);
            for (; l != 0; l = NX(l)) {
                if (K(l) == TK_REG && l->u.reg.reg->base->key == 6) {
                    for (s = reg->base; (unsigned)(TYSZ(l) * 8) != (unsigned)s->size || s->offset != 0; s = s->equivNext)
                        ;
                    l->u.reg.reg = s;
                }
            }
        }
    }
}

// 10c25df0 substitute the single def of g into its use when the next instruction can read memory (the def is a load)
SBV* __fastcall CmdSubstDef(GLOBREG* g, u32 id, SBV* spilled)
{
    TUPLE *d, *nx, *m, *src;
    unsigned short us, ds;
    SYM* eq;
    u8 fl;

    d = g->lastDef;
    if (OP(d) == OP_MOV && LEAF_GLOBID(DST(d)) != 0 &&
        (nx = NX(d), (nx->u.h.iflags & 1) != 0) &&
        (K(SRC(d)) == TK_SYM || K(SRC(d)) == TK_INDIR) &&
        (src = (TUPLE*)RegFindInSrcList((SYM*)g, nx)) != 0 &&
        CmdCanDirectSubstitute(nx, src) &&
        (src != SRC(nx) || !(Opcode_dope[OP(nx)] & 0x40)) &&
        (Speed == 0 || OP(nx) != OP_PUSH)) {
        m = SRC(d);
        us = TYSZ(m);
        ds = TYSZ(src);
        if (us != ds) {
            if (us < ds) {
                if (K(m) == TK_INDIR)
                    return spilled;
                if (K(m) == TK_SYM && (LSYM(m)->kind == SK_GLOBAL || LSYM(m)->kind == SK_GLOBAL8))
                    return spilled;
            }
            if (K(m) == TK_SYM) {
                eq = SymMakeEquiv(LSYM(m), TYP(src), ds, LSYM(src)->offset - LSYM(DST(d))->offset);
                m = TupMakeSym(OP(m), TYP(src), eq);
            } else {
                fl = LFL(m);
                m = TupMakeIndir(OP(m), TYP(src), m->u.mem.sym,
                                 (LSYM(src)->offset - LSYM(DST(d))->offset) + m->u.mem.disp,
                                 m->u.mem.base, m->u.mem.index, m->u.mem.pas, 0xff);
                LFL(m) ^= (LFL(m) ^ (fl & 0xf)) & 0xf;
            }
        }
        TupReplaceSrcMemOpt(nx, src, m);
        TupRemove(d);
        if (spilled == 0)
            spilled = SbvCreate(8);
        SbvSetBit(id, spilled);
        SbvClrBit(g->firstBlk->present, id);
        g->firstBlk->n.flags |= 0x80000;
        ColRemoveGlobregFromHashTable(g, 1);
    }
    return spilled;
}

// 10c25fb0 narrow g's allowed registers to what its uses need (byte registers, no ebx/ebp when unavailable)
void __fastcall CmdSetConstraints(GLOBREG* g)
{
    if (g->fl5 & 0x80) {
        if (regAvail[4] == 0)
            SbvClrBit(g->avail, 4);
        SbvAnd(ByteAbleRegs, g->avail);
        g->fl6 |= 2;
        return;
    }
    if (regAvail[6] == 0)
        SbvClrBit(g->avail, 6);
    if (regAvail[4] == 0)
        SbvClrBit(g->avail, 4);
    if (g->fl6 & 2) {
        SbvAnd(UnByteAbleRegs, g->avail);
        g->fl6 &= ~2;
    }
}

// 10c26030 find the constants and addresses used often enough to be register candidates. Returns 1 unless the
// rewriter reports otherwise (its count argument)
unsigned long __fastcall CmdIdentifyImmedCandidates(FUNC* f)
{
    SYMPOOL* p;
    SYM* s;
    TUPLE *t, *l, *m, *b, *bdef, *x, *y;
    SYM* bs;
    GLOBREG* bg;
    unsigned long count = 1;
    unsigned short cls;
    int k;

    for (p = BESymTab->poolHead; p != 0; p = p->next)
        for (s = p->slot; s < p->bump; s++)
            if (s->kind != SK_FREE)
                SYMPART(s) = 0;
    for (t = FUNCFIRST(f)->first; t != 0; t = NX(t)) {
        if (!(t->u.h.iflags & 1))
            continue;
        for (l = DST(t); l != 0; l = NX(l)) {
            cls = TYP(l) >> 12;
            if (cls != 5) {
                if (cls == 0xd || cls == 0xe || cls == 0xf) {
                    if (TYSZ(l) == 0x10)
                        continue;
                } else if (TYSZ(l) == 4)
                    continue;
            }
            k = K(l);
            if (k == TK_REG)
                k = l->u.reg.reg->kind;
            if (k == SK_TMP + 0 - 1) {                  // 2: the register is a globreg
                SYM* base = LSYM(l)->base;
                if ((int)TYSZ(l) < base->size && LSYM(l)->kind != SK_TMP)
                    SYMPART(base) = 1;
            }
        }
        if (OP(t) == OP_LEA) {
            if (LGR(DST(t))->kind == SK_GR) {
                m = SRC(t);
                if (OP(m) == OPBASED) {
                    b = m->u.mem.base;
                    if ((K(b) == TK_REG || K(b) == TK_SYM) && LSYM(b)->def != 0) {
                        bs = LSYM(b);
                        bg = LGR(b);
                        if (bg->kind == SK_TMP) {
                            for (x = DST(t); x != 0; x = NX(x))
                                if (K(x) == TK_REG && LGR(x) == bg)
                                    goto next_tuple;
                            for (x = SRC(bs->def); x != 0; x = NX(x))
                                if (K(x) == TK_REG && LGR(x) == bg)
                                    goto next_tuple;
                            if (bs->base->equivNext == 0) {
                                x = RegFindInDstList(bs, bs->def);
                                x->u.reg.reg = 0;
                                K(x) = TK_SYM;
                                OP(x) = SymExtractOpcode[LSYM(x)->kind];
                                if (Globopt_flag != 0 && FWvmSafe == 0) {
                                    K(x) = TK_REG;
                                    OP(x) = OPREG;
                                    x->u.reg.reg = (SYM*)&DummyGlobreg;
                                }
                                y = m->u.mem.base;
                                y->u.reg.reg = 0;
                                K(y) = TK_SYM;
                                OP(y) = SymExtractOpcode[LSYM(y)->kind];
                                if (Globopt_flag != 0 && FWvmSafe == 0) {
                                    K(y) = TK_REG;
                                    OP(y) = OPREG;
                                    y->u.reg.reg = (SYM*)&DummyGlobreg;
                                }
                                bs->def = 0;
                            }
                        }
                    }
                } else if (Speed != 0 && OP(m) == OPSCALED &&
                           (K(m->u.mem.index) == TK_REG || K(m->u.mem.index) == TK_SYM) &&
                           LSYM(m->u.mem.index)->def != 0) {
                    bs = LSYM(m->u.mem.index);
                    if (LGR(m->u.mem.index)->kind == SK_TMP && RegFindInDstList(bs, t) == 0 &&
                        RegFindInSrcList(bs, bs->def) == 0 && bs->base->equivNext == 0) {
                        x = RegFindInDstList(bs, bs->def);
                        TupChangeToSym(x);
                        GrgMarkDummyGlobreg(x);
                        TupChangeToSym(m->u.mem.index);
                        GrgMarkDummyGlobreg(m->u.mem.index);
                        bs->def = 0;
                    }
                }
            }
        } else {
            for (l = SRC(t); l != 0; l = NX(l)) {
                k = K(l);
                if (k == TK_ICONST) {
                    if (CmdCanEnregImmed(0, t))
                        l = GrgRewriteImmedAsReg(t, l, &count);
                } else if (((1 << k) & 0x18) != 0) {        // TK_DATAADDR, TK_CODEADDR
                    if (CmdCanEnregImmed(0, t) && K(t) != TK_CALL && K(t) != TK_BRANCH)
                        l = GrgRewriteImmedAsReg(t, l, &count);
                }
            }
        }
    next_tuple:;
    }
    return count;
}

// 10c26340 an instruction flagged "needs a byte register" (seqno bit 1) loses the flag when none of its operands does
void __fastcall CmdClearByteConstraints(BLKLIST* head)
{
    BLKLIST* n;
    BLOCK* b;
    TUPLE *t, *l;
    int pass, all;

    for (n = head; n != 0; n = n->next) {
        b = n->block;
        for (t = NX(b->first); t != b->end; t = NX(t)) {
            if (SEQLO(t) & 2) {
                all = 1;
                pass = 0;
                l = SRC(t);
                for (;;) {
                    if (l == 0) {
                        if (pass++)
                            break;
                        l = DST(t);
                        if (l == 0)
                            break;
                    }
                    if (K(l) == TK_REG &&
                        (TYSZ(l) == 1 || (LGR(l)->kind == SK_GR && (LGR(l)->fl5 & 0x80))))
                        all = 0;
                    l = NX(l);
                }
                if (all)
                    SEQLO(t) &= ~2;
            }
        }
    }
}

// 10c263e0 can this function keep a double-aligned frame (needs ebx/ebp when it uses them)?
int __fastcall CmdCanDoubleAlign(FUNC* f)
{
    if ((((u8*)f)[0x52] & 1) == 0 && !(f->flags & FUNCF_MUSTALIGN) && (f->flags2 & 0x40000) != 0 &&
        ((regAvail[6] == 0 || CalleeUsedEbp != 0) || (regAvail[4] == 0 || EbxModified != 0)))
        return 0;
    return 1;
}

// 10c26430 set the flags for a double-aligned frame: one register fewer (ebp), two with the EH-state register (ebx)
void __fastcall CmdSetDoubleAlignFlags(FUNC* f)
{
    MaxPhysRegs[0]--;
    regAvail[6] = 0;
    if (f->flags2 & 0x40000) {
        MaxPhysRegs[0]--;
        regAvail[4] = 0;
    }
    f->flags2 |= 0x180;
    if ((*(int*)((char*)f->entry + 0x44) != 0 && FMdmFormalsUsed != 0) ||
        ((Module->flags44c & MODFLAG_GS) && ((int*)f)[0x17] != 0))
        f->flags &= ~0x40;
}

// 10c264a0 may leaf (a use of sym in t) be changed from the variable to a register?
int __fastcall CmdCanChangeSymToReg(TUPLE* t, TUPLE* leaf, SYM* sym)
{
    unsigned op;
    TUPLE* d;

    if (Wvm_flag == 0 &&
        ((TYP(t) & 0xf000) == 0x5000 || ((op = OP(t)) <= 0 ? 0 : (op < 0x273 && (Opcode_dope[op] & 1)))) &&
        (LFL(leaf) & 0x20) == 0 && (sym->ty & 0xf000) != 0x5000) {
        if (sym->kind == SK_TMP)
            sym->fl6 |= 2;
        return 0;
    }
    if ((sym->ty & 0xf000) == 0x5000 && DST(t) != 0 &&
        ((TYP(DST(t)) >> 12) == 0xc || (TYP(DST(t)) >> 12) == 0xd || (TYP(DST(t)) >> 12) == 0xe ||
         (TYP(DST(t)) >> 12) == 0xf)) {
        if (sym->kind == SK_TMP)
            sym->fl6 |= 2;
        return 0;
    }
    d = DST(t);
    if (d != 0 && K(d) == TK_SYM && (LFL(d) & 0x40) && d->u.sym.u.sym == sym)
        return 0;
    if ((LFL(leaf) & 0x20) == 0) {
        op = OP(t);
        switch (op) {
        case 0x1b: case 0x1d: case 0x120: case 0x121: case 0x130: case 0x131: case 0x132: case 0x133:
        case 0x147: case 0x148: case 0x165: case 0x183: case 0x184: case 0x1a6: case 0x272:
            return 0;
        }
    }
    return 1;
}
