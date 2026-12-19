// c2.dll code.obj (F:\SP\vctools\compiler\utc\src\P2\x86\code.c): the x86 instruction encoder. decode turns one
// instruction tuple into machine-code bytes at Cp (prefixes, opcode byte(s), modrm/sib via ea, displacement and
// immediate via immed/immedcall/value), csize measures it, and the helpers implement the operand forms.
// Functions in original address order; status per function in code.md. First draft: written from the disassembly
// and Ghidra C, compiled, the big form switch in decode is condensed and not tuned.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"x86\\code.c"

#define OP_IS_IMM(x) ((x)->u.h.kind == 7 || (x)->u.h.kind == 8 || (x)->u.h.kind == 4 || \
                      ((x)->u.h.kind == 3 && (x)->u.h.opcode == 0x27a) || \
                      ((x)->u.h.kind == 5 && ((x)->u.h.opcode == 0x280 || (x)->u.h.opcode == 0x281)))
#define OP_IS_REG(x) ((x)->u.h.opcode == 0x279)
#define OPF(op) (Opcode_dope[op])
#define REGN(x)  (*(int*)((char*)*(void**)((char*)(x) + 0x1c) + 0x1c))      // register number of a reg operand
#define REGENC(x) (*(unsigned char*)((char*)*(void**)((char*)(x) + 0x1c) + 0x28))   // its modrm encoding bits
#define FLD8(x,o) (*(unsigned char*)((char*)(x) + (o)))
#define FLD32(x,o) (*(int*)((char*)(x) + (o)))
#define FLDP(x,o) (*(void**)((char*)(x) + (o)))

// 0x10c20fb0 regs: t eax
int __fastcall csize(TUPLE* t)
{
    unsigned char buf[68];
    if (t->u.h.opcode != 0x1e3)
        return decode(0, t, buf, 0, 0);
    return 8;
}

// 0x10c21010 stack: unused, emit (edx), t, buf, off, seg
int __fastcall decode(int emit, TUPLE* t, unsigned char* buf, unsigned off, SSR* seg)
{
    TUPLE* s1;                  // edi: first operand (destination / modrm side)
    TUPLE* s2;                  // esi: second operand
    TUPLE* sv2;                 // [esp+0x14]: the second operand as first loaded
    unsigned char* p;           // ebp: points at the opcode byte
    unsigned char* q;           // ebx: running cursor
    const unsigned char* enc;   // [esp+0x18] Opc_enc entry
    const unsigned char* frm;   // [esp+0x20] Opc_modrm entry
    int size;                   // [esp+0x38] operand size
    int nops;                   // [esp+0x28]
    unsigned flags;
    unsigned op = t->u.h.opcode;
    if (op == 0 || op >= 0x273)
        return 0;
    Fixups = emit;
    Pc = off;
    Ihead = buf;
    Cp = buf;
    q = buf;
    size = 1;
    switch (t->u.h.kind - 0xd) {      // operand size by tuple kind (jump table 0x10c2237c)
    case 0: size = *(unsigned short*)((char*)t + 0xa) & 0xfff; break;
    case 1: size = 0; break;
    case 2: size = (op != 0xe) ? 6 : 4; if (size == 6) size = 4; break;
    case 3:
        if (op > 0x1c6) { size = (op == 0x1c7) ? 6 : 1; }
        else if (op > 0x10) {
            if (op == 0x16) { *q++ = 0x67; size = 1; }
            else size = 1;
        }
        else size = 4;
        break;
    }
    nops = Opc_nops[op];
    flags = OPF(op);
    s2 = 0;
    if (flags & 0x800) {
        s1 = (TUPLE*)FLDP(t, 0x2c);
        s2 = (TUPLE*)FLDP(t, 0x28);
    }
    else {
        s1 = (TUPLE*)FLDP(t, 0x28);
        if (s1 != 0)
            s2 = *(TUPLE**)s1;
    }
    sv2 = s2;
    if (flags & 0x200)
        *q++ = 0x9b;                                // fwait prefix
    if (size == 2 && (OPF(t->u.h.opcode) & 0x21) == 0)
        *q++ = 0x66;                                // operand-size prefix
    // segment override from the memory operand
    {
        int seg1 = 0;
        if (nops > 0 && (seg1 = FLD8(s1, 0x15) & 7) != 0) {}
        else if (nops > 1 && (seg1 = FLD8(s2, 0x15) & 7) != 0) {}
        if (seg1 != 0) {
            int k = seg1 + 0x18;
            if (k < 0x1d)
                *q++ = (unsigned char)(((*(unsigned char*)((char*)&RegSym[0] + k * 0x60) & 3) << 3) | 0x26);
            else
                *q++ = (unsigned char)(0x64 + (k != 0x1d));
        }
    }
    enc = (const unsigned char*)Opc_enc[op];
    frm = (const unsigned char*)Opc_modrm[op];
    // lock / 0x66 prefix for 16-bit-register forms on 64-bit-ish builds
    if (flags & 0x400000) {
        int hit = 0;
        if (s1->u.h.kind == 1 && (unsigned)REGN(s1) >= 0x54 && (unsigned)REGN(s1) <= 0x73) hit = 1;
        else if (s2->u.h.kind == 1 && (unsigned)REGN(s2) >= 0x54 && (unsigned)REGN(s2) <= 0x73) hit = 1;
        if (hit)
            *q++ = (*(unsigned*)((char*)Module + 0x454) & 1) ? 0xf0 : 0x66;
    }
    // mandatory prefixes by opcode flags
    if (flags & 0x10) {
        if (op == 0xd0 && (REGN(s1) == 0x3b || REGN(s2) == 0x3b))
            *q++ = 0xf0;
        else if (op == 0xd0) {}
        else goto prefixdone;
    }
    else if (flags & 0x8000)
        *q++ = 0xf3;
    else if (flags & 0x20000) {
        *q++ = 0x0f;
        *q++ = 0x0f;
    }
    else if (flags & 0x100000) {
        *q++ = 0x66;
    }
    else if (flags & 0x2000000) {
        *q++ = 0x66;
    }
    else if (flags & 0x200000) {
        if (op != 0x16b || !(*(unsigned*)((char*)Module + 0x454) & 1))
            *q++ = 0xf2;
        *q++ = 0x0f;
    }
prefixdone:
    if (flags & 0x1000000) {
        *q++ = 0x0f;
        *q++ = 0x01;
    }
    if (flags & 0x2000000)
        *q++ = (unsigned char)(0x38 + (op == 0x1b8) * 2);
    p = q;
    *q = enc[0];
    Cp = q + 1;
    // operand forms (jump table 0x10c22488, 31 entries, selected by the low 5 bits of frm[0] minus one)
    switch ((frm[0] & 0x1f) - 1) {
    case 0:                                         // 0x138f: r/m, imm
        if (OP_IS_IMM(s2)) {
            ea(s1, Opc_byte[op] >> 3);
            *p |= (unsigned char)immed(s2, size, (frm[0] & 0x20), 0);
            goto finish;
        }
        goto bad;
    case 1:                                         // 0x14e2: reg/mem, reg or mem, reg
        if (OP_IS_REG(s1) && REGN(s1) != 0x15 && OP_IS_IMM(s2)) {
            immed(s2, 4, 0, 0);
            goto finish;
        }
        goto bad;
    case 2:                                         // 0x1494: immediate in first operand
        if (OP_IS_IMM(s1)) {
            *p |= (unsigned char)immed(s1, size, 1, 0);
            goto finish;
        }
        goto bad;
    case 3:                                         // 0x1598
        goto bad;
    case 4:                                         // 0x1572: reg encoded into the opcode byte
        if (!OP_IS_REG(s1) || size == 1)
            goto bad;
        *p |= REGENC(s1);
        goto finish;
    case 5:                                         // 0x1608: modrm from a register pair
        if (OP_IS_REG(s1)) {
            int r = REGN(s1);
            if (r >= 0x19 && r <= 0x1e) {
                ea(s1, REGENC(s1) & 7);
                *p |= 2;
                goto finish;
            }
        }
        if (OP_IS_REG(s2) && REGN(s2) >= 0x19 && REGN(s2) <= 0x1e) {
            ea(s2, REGENC(s2) & 7);
            goto finish;
        }
        goto bad;
    case 6:                                         // 0x1996: single trailing byte
        if (Opc_byte[op] != 0) {
            *Cp++ = (unsigned char)Opc_byte[op];
        }
        goto finish;
    case 7:                                         // 0x16b7: 8-bit relative / displacement of size 1
        if (size != 1) goto bad;
        immed(s1, 1, -1, 0);
        goto finish;
    case 8:                                         // 0x1702
        if (size > 4) goto bad;
        immed(s1, 4, 0, 0);
        goto finish;
    case 9:                                         // 0x174d
        if (size != 6) goto bad;
        immed(s1, 6, 0, 0);
        goto finish;
    case 10:                                        // 0x1659
        if (OP_IS_REG(s1)) {
            int r = REGN(s1);
            if (r >= 0x19 && r <= 0x1e) {
                *p = enc[0];
                Cp = p + 1;
                if (r <= 0x1c)
                    *p |= (unsigned char)((REGENC(s1) & 3) << 3);
                else {
                    *p = 0x0f;
                    *Cp++ = (unsigned char)(0x80 + (op != 0xd) + ((REGENC(s1) & 7) << 3));
                }
                goto finish;
            }
        }
        goto bad;
    case 11:                                        // 0x1790: shifts and the like
        if (OP_IS_REG(s1) || OP_IS_REG(s2)) {
            ea(OP_IS_REG(s1) ? s1 : s2, REGENC(OP_IS_REG(s1) ? s1 : s2) & 7);
            goto finish;
        }
        goto bad;
    case 12:                                        // 0x20c1
        if (nops == 1)
            ea(s1, Opc_byte[op] >> 3);
        else {
            if (!OP_IS_REG(s2) && (size == ((frm[0] & 0x40) ? 2 : 8)))
                *p |= 4;
            ea(s1, Opc_byte[op] >> 3);
        }
        goto finish;
    case 13:                                        // 0x2191
        if (!OP_IS_REG(s1) || (s2 != 0 && OP_IS_REG(s2) && REGN(s2) == 0x2f))
            *p |= 4;
        ea(s1, Opc_byte[op] >> 3);
        goto finish;
    case 14:                                        // 0x20c8
        ea(s1, Opc_byte[op] >> 3);
        goto finish;
    case 15:                                        // 0x21d3: plain opcode byte
        *Cp++ = (unsigned char)Opc_byte[op];
        p++;
        goto finish;
    case 16:                                        // 0x207e
        ea(s1, Opc_byte[op] >> 3);
        if (OP_IS_REG(s2))
            *p |= enc[1];
        else if (s2->u.h.kind == 7 && FLD32(s2, 0x18) == 1)
            *p |= 0x10;
        goto finish;
    case 17:                                        // 0x222c
        if (nops == 1) {
            int r = Opc_byte[op] >> 3;
            if (size == 6 && (op == 0x1c7 || op == 0x1c9))
                r |= 1;
            ea(s1, r);
        }
        else if (OP_IS_REG(s1)) {
            ea(s1, REGENC(s1));
            if (flags & 0x40)
                *p |= 2;
        }
        else
            ea(s2, REGENC(s2));
        goto finish;
    case 18:                                        // 0x13fc: reg operand into the opcode, immediate after
        if (OP_IS_REG(s1) && REGN(s1) != 0x15) {
            *p |= (unsigned char)immed(s2, size, 0, 0);
            ea(s1, Opc_byte[op] >> 3);
            goto finish;
        }
        goto bad;
    case 19:                                        // 0x212d: x87 register operand forms
        if (REGN(s1) == 0x2f && !(OP_IS_REG(s2) && REGN(s2) == 0x2f))
            *p |= 4;
        ea(s1, (signed char)enc[1]);
        goto finish;
    case 20:                                        // 0x21f3
        if (s2->u.h.kind == 7) {
            ea(s1, Opc_byte[op] >> 3);
            Cp[0] = 0;
            value(FLD32(s2, 0x18), 1);
            goto finish;
        }
        *p = enc[1];
        goto finish;
    case 21:                                        // 0x2290
        ea(s2, REGENC(s1) & 7);
        *Cp++ = (unsigned char)Opc_byte[op];
        goto finish;
    case 22:                                        // 0x1ac0: far pointer
        *(short*)Cp = (short)FLD32(s1, 0x18);
        Cp += 2;
        *Cp++ = (unsigned char)FLD32(s2, 0x18);
        goto finish;
    case 23:                                        // 0x1adc
        if (FLD32(s1, 0x18) != 3) {
            *p |= 1;
            *Cp++ = (unsigned char)FLD32(s1, 0x18);
        }
        goto finish;
    case 24:                                        // 0x1e2b
        *p |= (unsigned char)(t->u.h.opcode + 0x2d);
        goto finish;
    case 25:                                        // 0x1893
        if (size != 1) {
            if (OP_IS_REG(s1) && (FLD32(s1, 0x1c) != 0)) {}
            *p |= REGENC(s2);
            goto finish;
        }
        goto bad;
    case 26:                                        // 0x1af9
        if (s2->u.h.opcode == 0x275) {
            *p = enc[1];
            *Cp++ = (unsigned char)FLD32(s2, 0x18);
        }
        if (!(flags & 1) && size != 1)
            *p |= 1;
        goto finish;
    case 27:                                        // 0x1b43
        if (s1->u.h.opcode == 0x275) {
            *p = enc[1];
            *Cp++ = (unsigned char)FLD32(s1, 0x18);
        }
        if (!(flags & 1) && size != 1)
            *p |= 1;
        goto finish;
    case 28:                                        // 0x1bb1: setcc / cmovcc style two-byte opcode
        *p = 0x0f;
        *Cp++ = (unsigned char)((FLD8(t, 0xa) & 0xf) | enc[1]);
        if (s1->u.h.kind == 4)
            immedcall(s1, size);
        else
            immed(s1, size, 0, 0);
        goto finish;
    case 29:                                        // 0x184b
        *p |= (unsigned char)(FLD8(t, 0xa) & 0xf);
        goto finish;
    default:
        goto finish;
    }
bad:
    // operand combination not encodable by this form: skip to the next template (Ghidra: advance enc/frm by 1)
    enc++;
    frm++;
finish:
    if (!(flags & 1) && (frm[0] & 0x80) && size != 1)
        *p |= 1;
    if ((*(unsigned*)((char*)Module + 0x454) & 1) && op - 0x168u < 0x32) {
        switch (op - 0x168) {
        case 0: *p = 0x3f; break;
        case 1: *p = 0x3e; break;
        default: break;
        }
    }
    if (flags & 0x20000)
        *Cp++ = enc[0];
    if (t->u.h.opcode == 0x1b8)
        *Cp++ = (unsigned char)FLD32(*(TUPLE**)sv2, 0x18);
    return (int)(Cp - buf);
}

// 0x10c22780 regs: regfield eax, t edi (custom: edi carries the operand)
void __fastcall ea(TUPLE* t, int regfield)
{
    int reg = (regfield & 7) << 3;
    int ims[2];
    int immsize;
    unsigned char mod;
    int opcode = t->u.h.opcode - 0x279;
    switch (opcode) {
    case 0:                                     // register: mod 11
        *Cp++ = (unsigned char)(REGENC(t) | reg | 0xc0);
        return;
    case 1: {                                   // sib with index: mod 00, rm 100
        unsigned char* d = Cp;
        *d = reg | 4;
        *++d = (unsigned char)((((REGENC(*(TUPLE**)((char*)t + 0x30)) & 7) | (FLD8(t, 0x14) << 3)) << 3) | 5);
        Cp = d + 1;
        immsize = 4;
        break;
    }
    case 2: {                                   // base+disp
        void* base = (FLD8(*(TUPLE**)((char*)t + 0x24), 4) == 5 ? FLDP(Function_regs, 0x60) : FLDP(Function_regs, 0x64));
        mod = (unsigned char)get_mod(t, 0, &immsize);
        *Cp++ = mod | reg | 4;
        *Cp++ = (unsigned char)((((REGENC(*(TUPLE**)((char*)t + 0x30)) & 7) | (FLD8(t, 0x14) << 3)) << 3) | (*(unsigned char*)((char*)base + 0x28) & 7));
        break;
    }
    case 3:                                     // base+index (swap so the non-sp one is the index)
        {
            TUPLE* b = *(TUPLE**)((char*)t + 0x30);
            if (*(int*)((char*)*(void**)((char*)b + 0x1c) + 0x1c) == 5) {
                void* tmp = FLDP(t, 0x2c);
                FLDP(t, 0x2c) = b;
                FLDP(t, 0x30) = tmp;
            }
        }
        mod = (unsigned char)get_mod(t, 0, &immsize);
        *Cp++ = mod | reg | 4;
        *Cp++ = (unsigned char)((((REGENC(*(TUPLE**)((char*)t + 0x30)) & 7) | (FLD8(t, 0x14) << 3)) << 3) |
                (REGENC(*(TUPLE**)((char*)t + 0x2c)) & 7));
        break;
    case 4:
        *Cp++ = reg | 5;
        immsize = 4;
        break;
    case 5:
        *Cp++ = (unsigned char)(reg | 5);
        immsize = 4;
        break;
    case 6: {
        void* b = FLDP(t, 0x18);
        void* bp = (FLD8(b, 4) == 5 ? FLDP(Function_regs, 0x60) : FLDP(Function_regs, 0x64));
        int m = get_mod(t, 0, &immsize);
        if (bp == (void*)&RegSym[5]) {
            unsigned char sib = *(unsigned char*)((char*)bp + 0x28) & 7;
            *Cp++ = (unsigned char)(m | reg | 4);
            *Cp++ = (unsigned char)((sib << 3) | sib);
        } else {
            *Cp = (unsigned char)(m | reg | (*(unsigned char*)((char*)bp + 0x28)));
        }
        break;
    }
    default:
        __assume(0);
    }
    immed(t, immsize, 0, 0);
}

// 0x10c229d0 regs: a ecx, size esi (out)
int __fastcall get_mod(TUPLE* a, TUPLE* unused, int* sizeout)
{
    int disp;
    int op = a->u.h.opcode;
    void* base = (op == 0x27a) ? FLDP(a, 0x18) : FLDP(a, 0x24);
    int len;
    if (base == 0) {
        disp = FLD32(a, 0x28);
        if (disp == 0 && REGN(FLDP(a, 0x2c)) != 6) {
            *sizeout = 0;
            return Mod_table[*sizeout];
        }
        goto have;
    }
    switch (op) {
    case 0x27e:
        disp = (FLD32(base, 0x24) - FLD32(a, 0x10)) + FLD32(a, 0x28);
        break;
    case 0x27a:
        disp = FLD32(base, 0x24) - FLD32(a, 0x10);
        break;
    default: {
        SSR* s = *(SSR**)FLDP(base, 8);
        if (s != 0 && (*(unsigned*)((char*)s + 0x20) & 0x1000) && *(int*)((char*)s + 0xc) == STls) {
            *sizeout = 1;
            return Mod_table[*sizeout];
        }
        *sizeout = 4;
        return Mod_table[*sizeout];
    }
    }
    {
        void* r = (FLD8(base, 4) == 5) ? FLDP(Function_regs, 0x60) : FLDP(Function_regs, 0x64);
        if (disp == 0 && r != (void*)&RegSym[6]) {
            *sizeout = 0;
            return Mod_table[*sizeout];
        }
    }
have:
    len = ((char)disp != disp) ? 4 : 1;
    *sizeout = len;
    return Mod_table[len];
}

// 0x10c22ac0 stack: op, size, sext (+ one unused slot)
int __fastcall immed(TUPLE* op, int size, int sext, int unused)
{
    int code = op->u.h.opcode;
    int delta = (int)(Cp - Ihead);
    int rv = 0;
    int val = 0;
    SSR* sym = 0;
    switch (code) {
    case 0x286:
        sym = 0;
        val = (FLD32(op, 0x28) - delta) - size;
        break;
    case 0x275:
        val = FLD32(op, 0x18);
        break;
    case 0x283:
    case 0x284:
        sym = (SSR*)FLDP(op, 0x18);
        if (code == 0x283 || FLD8(sym, 0x30) == 4) {
            val = 0;
            break;
        }
        val = ((FLD32(sym, 0x18) - Pc) - delta) - size;
        sym = 0;
        break;
    case 0x285:
        sym = **(SSR***)((char*)op + 0x24);
        if (FLD8(sym, 0x30) == 4)
            val = FLD32(op, 0x28);
        else {
            val = (((FLD32(sym, 0x18) + FLD32(op, 0x28)) - Pc) - delta) - size;
            sym = 0;
        }
        break;
    case 0x27e:
        value(FLD32(FLDP(op, 0x24), 0x24) - FLD32(op, 0x10) + FLD32(op, 0x28), size);
        return 0;
    case 0x27a:
        value(FLD32(FLDP(op, 0x18), 0x24) - FLD32(op, 0x10), size);
        return 0;
    case 0x27b: {
        int* ent = *(int**)((char*)FLDP(op, 0x18) + 8);
        val = FLD32(FLDP(op, 0x18), 0x24) - ent[9];
        sym = (SSR*)*ent;
        break;
    }
    case 0x280:
        if (size != 4) {
            Nerrors++;
            fatal(1, ICE_FILE, 0x721);
        }
        if (FLD32(op, 0x24) == 0)
            val = Pc - FLD32(Entry, 0x18);
        else
            size = 4;
        /* fallthrough */
    default:
        val += FLD32(op, 0x28);
        if (FLD32(op, 0x24) == 0)
            sym = 0;
        else {
            int* ent = *(int**)((char*)FLDP(op, 0x24) + 8);
            sym = (SSR*)*ent;
            val += FLD32(FLDP(op, 0x24), 0x24) - ent[9];
            if (sym != 0 && FLD8(sym, 0x30) == 1 && (((*(unsigned*)((char*)sym + 0x37)) >> 14) & 7) != 0 &&
                ((((*(unsigned*)((char*)sym + 0x37)) >> 14) & 7) == 1 || (((*(unsigned*)((char*)sym + 0x37)) >> 14) & 7) == 3))
                val += FLD32(sym, 0x18);
        }
        break;
    }
    if (Fixups != 0) {
        unsigned kind3 = sym ? (((*(unsigned*)((char*)sym + 0x37)) >> 14) & 7) : 0;
        if (sym == 0 || (FLD8(sym, 0x30) == 1 && (kind3 == 1 || kind3 == 3)) || size < 2) {
            if (code == 0x280 && FLD32(op, 0x24) == 0)
                obj_fixoffset(0, 0);
            else if (sym != 0 && (*(unsigned*)((char*)sym + 0x20) & 0x1000) && size == 1)
                obj_fixoffset(0, 0);
        }
        else if (size == 6) {
            obj_fixbase(0, 0);
            obj_fixoffset(0, 0);
        }
        else if (code == 0x281)
            obj_fixbase(0, 0);
        else if (code == 0x284 || code == 0x285)
            obj_fixrelative(0, 0);
        else
            obj_fixoffset(0, 0);
    }
    if (sext != 0 && size > 1 && code == 0x275 && (char)val == val) {
        size = 1;
        rv = 2;
    }
    if (Fixups == 0 || sext != -1 || size != 1) {
        if (size == 6) {
            *Cp = 0;
            *(int*)(Cp + 1) = val;
            Cp += 3;
            return rv;
        }
        value(val, size);
        return rv;
    }
    if (val < -0x80) {
        if (val >= 0x80) {}
        else
            fatal(0x25b, -0x80 - val);
    }
    else if (val < 0x80) {
        value(val, size);
        return rv;
    }
    fatal(0x25b, val - 0x7f);
    return rv;
}

// 0x10c22df0 regs: op eax, size ebx
#pragma inline_depth(0)
void __fastcall immedcall(TUPLE* op, int size)
{
    SSR* s = (SSR*)FLDP(op, 0x18);
    int off = (int)(Cp - Ihead);
    if (Fixups != 0) {
        if (size == 6) {
            obj_fixbase(off, s);
            obj_fixoffset(off + 2, s);
            goto store6;
        }
        obj_fixrelative(off, s);
    }
    else if (size == 6) {
        goto store6;
    }
    value(0, size);
    return;
store6:
    {
        unsigned char* p = Cp;
        *(short*)p = 0;
        p += 2;
        *(int*)p = 0;
        p += 4;
        Cp = p;
    }
}
#pragma inline_depth()

// 0x10c22e60 regs: v eax, size ecx
__declspec(noinline) void __fastcall value(long v, int size)
{
    unsigned char* d = Cp;
    switch (size) {
    case 0:
        return;
    case 1:
        *d = (unsigned char)v;
        break;
    case 2:
        *(short*)d = (short)v;
        break;
    case 4:
        *(long*)d = v;
        break;
    default: __assume(0);
    }
    Cp += size;
}
