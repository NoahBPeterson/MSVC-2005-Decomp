// atrees.obj of c1.dll (0x10a6c0f0 to 0x10a6cd8a, 3,142 bytes): the inline assembler's operand trees. The asm parser
// (ainline.obj's grammar actions) calls these to fold constants (AsmConstOp, AsmConstUnOp), to fold + and - of
// symbol offsets (AsmOp), to take scale factors ([eax*4]) and to build the register and symbol operand nodes.
// Status: src/c1/atrees.md.
#define C1_FILE "atrees.c"
#include "c1.h"

/* local declarations: to merge into the shared headers */

enum ErrorNumber_asm { };
enum WarningNumber { WARNING_MAX = 0x7fffffff };
#define ASM_ERR(n) ((ErrorNumber)(n))

struct Id_t;
class Symbol_t {                                     // only the fields atrees.obj reads
public:
    unsigned char m_kind;                            // +0x00 bits 0..4: symbol kind (3 = enumerator constant, 7..11 = data/function)
    unsigned char m_x1[0x17];
    unsigned short* m_flags;                         // +0x18 [C 0x10a6c75b] first word: bit 5 = (volatile/far)
    unsigned long m_bits20;                          // +0x20 [C 0x10a6c801] bits 0..2 signed: storage class (-4, -3 = register)
    long m_value;                                    // +0x24 [C 0x10a6c738] enumerator value
    void isAddressed(bool);                                                                 // 0x10a2ae10 (gramut.obj)
    void IncrementRefCount();                                                               // 0x10a352d0 (symbols.obj)
};
struct s_atree {                                     // 0xc bytes, from the LIFE_3 heap (0x10ab8974)
    short m_kind;                                    // +0x00 0 constant, 1 index register, 2 address, 3 register
    unsigned char m_x2[2];
    long m_val;                                      // +0x04 constant value / offset
    long m_reg;                                      // +0x08 register number (kind 3)
};
struct s_opnd {                                      // what s_opndinfo points to: the operand being built
    Symbol_t* m_sym;                                 // +0x00
    unsigned char m_x4[4];
    unsigned char m_flags;                           // +0x08 bit 0 symbol, bits 1..3 mode, bit 4 memory, bit 5 ...
    unsigned char m_seg;                             // +0x09 bits 0..5 segment register, bits 6..7 log2(scale)
    unsigned char m_reg1;                            // +0x0a base register
    unsigned char m_reg2;                            // +0x0b index register
};
struct s_opndinfo {
    s_opnd* m_op;                                    // +0x00
    unsigned char m_size;                            // +0x04 operand size
    unsigned char m_f5;                              // +0x05 bit 0: has an explicit type (PTR)
    unsigned char m_x6[6];
    Symbol_t* m_sym;                                 // +0x0c
};
struct PchS_s {                                      // 0x10a8a4f0: two well-known symbols
    Symbol_t* m_0;
    Symbol_t* m_4;
};
struct PchC_s {                                      // 0x10a8b2e8
    unsigned char m_x0[0x2c];
    int m_2c;                                        // +0x2c (an operand size of the current instruction)
};

extern char const *const MLTable[];                                                        // 0x10a746f0
extern unsigned long const mpACLSACL1[];                                                   // 0x10a747b8
extern unsigned short const mpP1regP2info[];                                               // 0x10a749c0
extern PchS_s PchS;                                                                        // 0x10a8a4f0
extern PchC_s PchC;                                                                        // 0x10a8b2e8
extern Id_t* pCurId;                                                                       // 0x10ab5f44
extern s_opndinfo* pCurrentOperand;                                                        // 0x10ab9b24
extern short Opcode;                                                                       // 0x10abb2dc
extern int iOpClass;                                                                       // 0x10abb2e4
extern int NumOperands;                                                                    // 0x10abb2e8
extern int NeedOperand;                                                                    // 0x10abb2f0
extern int AbsPTR;                                                                         // 0x10abb2f4
extern int InBracket;                                                                      // 0x10abb2fc

// ainline.obj
void __cdecl asm_error(ErrorNumber, ...);                                                  // 0x10a69bc0
bool __cdecl asm_warning(int, WarningNumber, ...);                                         // 0x10a69c00
int __fastcall AsmContext();                                                               // 0x10a69ae0
Symbol_t* __fastcall AsmSearchSymbol(Id_t*, int);                                          // 0x10a69a00
long __fastcall AsmTypeOpr(Symbol_t*);                                                     // 0x10a696f0
unsigned char __fastcall AsmSetSize(long);                                                 // 0x10a69760
void __fastcall VerifyJump(Symbol_t*);                                                     // 0x10a3ba30 (toil.obj)
Id_t* __fastcall GetIdForString(char const*);                                              // 0x10a06de0 (p0id.obj)

// atrees.obj
s_atree* __fastcall AsmConstOp(short, s_atree*, s_atree*);
unsigned int __fastcall AsmScaleLog2(unsigned long);
s_atree* __fastcall AsmScaleOp(short, s_atree*, s_atree*);
s_atree* __fastcall AsmOp(short, s_atree*, s_atree*);
s_atree* __fastcall AsmConstUnOp(short, s_atree*);
s_atree* __fastcall AsmConstVal(long);
s_atree* __fastcall AsmSymbol(Id_t*);
s_atree* __fastcall AsmColonOpr(short, s_atree*);
s_atree* __fastcall AsmSegOpr(s_atree*);
s_atree* __fastcall AsmOffsetOpr(s_atree*);
s_atree* __fastcall AsmRegBase(short);
s_atree* __fastcall Register(short);
s_atree* __fastcall FloatReg(short, long);

// the operand number of the current instruction for diagnostics (AsmContext's body, inlined)
#define OPNUM() (NeedOperand ? NumOperands + 0x140 : 0x143)

static __forceinline s_atree* NewAtree()
{
    return (s_atree*)new (LIFE_3) char[sizeof(s_atree)];
}

// the operator kind of each AsmConstOp operator (the original's jump-table index, ops 1..25)
static const unsigned char kConstKind[26] = {
    0, 0, 1, 2, 3, 4, 5, 6, 7, 14, 8, 9, 10, 11, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 12, 13 };

// @ 0x10a6c0f0
// regs: op [esp+4], a ebx, b eax
s_atree* __fastcall AsmConstOp(short op, s_atree* a, s_atree* b)
{
    if (a->m_kind != 0) {
        asm_error(ASM_ERR(0x979), MLTable[op], OPNUM());
        return b;
    }
    if (b->m_kind != 0) {
        asm_error(ASM_ERR(0x979), MLTable[op], OPNUM());
        return a;
    }
    s_atree* r = NewAtree();
    long x = a->m_val;
    long y = b->m_val;
    r->m_kind = 0;
    switch (kConstKind[op]) {
    case 0:  r->m_val = (x == y) ? 0xffff : 0; break;
    case 1:  r->m_val = (x >= y) ? 0xffff : 0; break;
    case 2:  r->m_val = (x > y) ? 0xffff : 0; break;
    case 3:  r->m_val = (y >= x) ? 0xffff : 0; break;
    case 4:  r->m_val = (y > x) ? 0xffff : 0; break;
    case 5:  r->m_val = (x != y) ? 0xffff : 0; break;
    case 6:  r->m_val = x & y; break;
    case 8:  r->m_val = x | y; break;
    case 9:  r->m_val = x << (y & 0x1f); break;
    case 10: r->m_val = x >> (y & 0x1f); break;
    case 11: r->m_val = x ^ y; break;
    case 12: r->m_val = x * y; break;
    case 13:
        if (y == 0) {
            asm_error(ASM_ERR(0x971), AsmContext());
            return r;
        }
        r->m_val = x / y;
        break;
    default:
        if (y == 0) {
            asm_error(ASM_ERR(0x973), AsmContext());
            return r;
        }
        r->m_val = x % y;
        break;
    }
    return r;
}

// @ 0x10a6c3a0
// regs: v eax
unsigned int __fastcall AsmScaleLog2(unsigned long v)
{
    unsigned int n = 0;
    if (v > 8 || (v & (v - 1)) != 0)
        asm_error(ASM_ERR(0x977));
    while ((v >>= 1) != 0)
        n++;
    return n;
}

// @ 0x10a6c3e0
// regs: op [esp+4], a edi, b eax
s_atree* __fastcall AsmScaleOp(short op, s_atree* a, s_atree* b)
{
    if (InBracket && a->m_kind == 1 && b->m_kind == 0) {
        s_opnd* o = pCurrentOperand->m_op;
        if (o->m_seg & 0xc0)
            asm_error(ASM_ERR(0x97e), OPNUM());
        unsigned int log2 = AsmScaleLog2(b->m_val);
        o = pCurrentOperand->m_op;
        o->m_seg = (o->m_seg & 0x3f) | (unsigned char)(log2 << 6);
        o = pCurrentOperand->m_op;
        if (o->m_seg & 0xc0) {
            if (o->m_reg1 == 0) {
                asm_error(ASM_ERR(0x97f), AsmContext());
            } else if (o->m_reg2 == 0) {
                // a scaled register becomes the index
                o->m_reg2 = o->m_reg1;
                pCurrentOperand->m_op->m_reg1 = 0;
            }
        }
        return a;
    }
    return AsmConstOp(op, a, b);
}

// @ 0x10a6c4b0
// regs: op edx, a esi, b edi
// The original switches on the operator (a byte table over ops 18..35: 0 for the plus operators, 1 for minus 23).
s_atree* __fastcall AsmOp(short op, s_atree* a, s_atree* b)
{
    s_atree* r;
    if (op != 23) {
        if (a->m_kind == 3 || b->m_kind == 3) {
            asm_error(ASM_ERR(0x978), MLTable[op], OPNUM());
            return a;
        }
        if (a->m_kind == 2 && b->m_kind == 2) {
            asm_error(ASM_ERR(0x978), MLTable[op], AsmContext());
            return a;
        }
        r = NewAtree();
        r->m_val = a->m_val + b->m_val;
        r->m_kind = (a->m_kind > b->m_kind) ? a->m_kind : b->m_kind;
        return r;
    }
    if (b->m_kind != 0) {
        asm_error(ASM_ERR(0x979), MLTable[op], OPNUM());
        return a;
    }
    r = NewAtree();
    r->m_val = a->m_val - b->m_val;
    r->m_kind = a->m_kind;
    return r;
}

// @ 0x10a6c5e0
// regs: op edi, a esi
s_atree* __fastcall AsmConstUnOp(short op, s_atree* a)
{
    if (a->m_kind != 0)
        asm_error(ASM_ERR(0x979), MLTable[op], OPNUM());
    s_atree* r = NewAtree();
    r->m_kind = 0;
    switch (op) {
    case 9:    r->m_val = ~a->m_val; break;
    case 0xe:  r->m_val = ((unsigned char*)a)[5]; break;       // the second byte of the value
    case 0x10: r->m_val = a->m_val & 0xff; break;
    case 0x16: r->m_val = a->m_val; break;
    case 0x17: r->m_val = -a->m_val; break;
    }
    return r;
}

// @ 0x10a6c6a0
s_atree* __fastcall AsmConstVal(long v)
{
    s_atree* r = NewAtree();
    r->m_val = v;
    r->m_kind = 0;
    return r;
}

// @ 0x10a6c6c0
// regs: id esi
s_atree* __fastcall AsmSymbol(Id_t* id)
{
    Symbol_t* sym = AsmSearchSymbol(id, 1);
    unsigned char k = sym->m_kind & 0x1f;
    if (k < 7 || k > 11) {
        if (k != 3) {
            asm_error(ASM_ERR(0x974), id, OPNUM());
            s_atree* r = NewAtree();
            r->m_kind = 0;
            r->m_val = 0;
            return r;
        }
    } else if (k != 3) {
        sym->isAddressed(true);
        s_opnd* o = pCurrentOperand->m_op;
        o->m_flags &= 0xec;
        pCurrentOperand->m_op->m_flags |= 3;
        if ((*sym->m_flags >> 5) & 1)
            pCurrentOperand->m_op->m_flags |= 0x20;
        if ((sym->m_kind & 0x1f) == 9)
            VerifyJump(sym);
        sym->IncrementRefCount();
        if ((pCurrentOperand->m_f5 & 1) == 0) {
            k = sym->m_kind & 0x1f;
            if (((k != 9 && k != 7 && k != 8)) ||
                (iOpClass != 0x10 && iOpClass != 0xf && iOpClass != 0x1b && iOpClass != 0xe &&
                 sym != PchS.m_0 && sym != PchS.m_4)) {
                pCurrentOperand->m_op->m_flags &= 0xef;
                pCurrentOperand->m_op->m_flags |= 0x10;
            }
            pCurrentOperand->m_size = AsmSetSize(AsmTypeOpr(sym));
        } else if (AbsPTR == 0) {
            pCurrentOperand->m_op->m_flags &= 0xef;
            pCurrentOperand->m_op->m_flags |= 0x10;
        }
        int sc = ((int)sym->m_bits20 << 0x1d) >> 0x1d;
        if (sc != -4 && sc != -3) {
            if (pCurrentOperand->m_op->m_sym == 0)
                pCurrentOperand->m_op->m_sym = sym;
            s_atree* r = NewAtree();
            r->m_kind = 2;
            r->m_val = 0;
            return r;
        }
        // a register variable
        if (pCurrentOperand->m_op->m_sym != 0)
            asm_warning(1, (WarningNumber)0x19b, pCurId);
        pCurrentOperand->m_op->m_flags &= 0xde;
        s_atree* r = AsmRegBase(6);
        r->m_val = 0;
        pCurrentOperand->m_sym = sym;
        return r;
    }
    s_atree* r = NewAtree();
    r->m_kind = 0;
    r->m_val = sym->m_value;
    return r;
}

// @ 0x10a6c880
// regs: reg ecx, a edi
s_atree* __fastcall AsmColonOpr(short reg, s_atree* a)
{
    s_opnd* o = pCurrentOperand->m_op;
    if ((mpP1regP2info[reg] & 0x80c0) == 0x40) {
        if ((o->m_seg & 0x3f) == 0 && !InBracket && a->m_kind != 3) {
            o->m_seg ^= (o->m_seg ^ (unsigned char)reg) & 0x3f;       // the segment override
            pCurrentOperand->m_op->m_flags &= 0xef;
            pCurrentOperand->m_op->m_flags |= 0x10;
            return a;
        }
    }
    asm_error(ASM_ERR(0x976), NeedOperand ? NumOperands + 0x140 : 0x143);
    return a;
}

// @ 0x10a6c910
s_atree* __fastcall AsmSegOpr(s_atree* a)
{
    s_opnd* o = pCurrentOperand->m_op;
    if ((o->m_flags & 1) == 0 || o->m_sym == 0 ||
        (((int)o->m_sym->m_bits20 << 0x1d) >> 0x1d) == -4 ||
        (((int)o->m_sym->m_bits20 << 0x1d) >> 0x1d) == -3) {
        asm_error(ASM_ERR(0x96f));
        pCurrentOperand->m_op->m_sym = PchS.m_0;
    }
    pCurrentOperand->m_op->m_flags &= 0xe0;
    pCurrentOperand->m_op->m_flags |= 0xb;
    pCurrentOperand->m_size = 1;
    return a;
}

// @ 0x10a6c970
// regs: a esi
s_atree* __fastcall AsmOffsetOpr(s_atree* a)
{
    if ((pCurrentOperand->m_op->m_flags & 1) == 0) {
        if (a->m_kind == 3)
            asm_error(ASM_ERR(0x964), pCurId, OPNUM());
        else
            asm_error(ASM_ERR(0x96f), a);
        pCurrentOperand->m_op->m_sym = PchS.m_0;
        a->m_kind = 2;
    }
    pCurrentOperand->m_op->m_flags &= 0xe8;
    pCurrentOperand->m_op->m_flags |= 3;
    pCurrentOperand->m_size = 2;
    return a;
}

// @ 0x10a6c9f0
// regs: reg ebx
s_atree* __fastcall AsmRegBase(short reg)
{
    s_atree* r = NewAtree();
    r->m_kind = 0;
    r->m_val = 0;
    s_opnd* o = pCurrentOperand->m_op;
    unsigned char r1 = o->m_reg1;
    if (r1 != 0 && o->m_reg2 != 0) {
        asm_error(ASM_ERR(0x964), pCurId, OPNUM());
        return r;
    }
    unsigned short info = mpP1regP2info[reg];
    if ((info & 0xc0) == 0 && (info & 0xe00) == 0x400) {
        if (r1 == 0)
            o->m_reg1 = (unsigned char)reg;
        else
            o->m_reg2 = (unsigned char)reg;
        pCurrentOperand->m_op->m_flags &= 0xef;
        pCurrentOperand->m_op->m_flags |= 0x16;
        r->m_kind = 1;
        return r;
    }
    unsigned int wide = info & 0x2000;
    if (wide == 0 && (info & 0x4000) == 0) {
        asm_error(ASM_ERR(0x963), pCurId, NeedOperand == (int)wide ? 0x143 : NumOperands + 0x140);
        return r;
    }
    if ((short)wide != 0 && r1 != 0) {
        asm_error(ASM_ERR(0x962), pCurId, OPNUM());
        return r;
    }
    if ((info & 0x4000) != 0 && o->m_reg2 != 0) {
        asm_error(ASM_ERR(0x961), pCurId, OPNUM());
        return r;
    }
    asm_error(ASM_ERR(0x980), NeedOperand ? NumOperands + 0x140 : 0x143);
    return r;
}

// @ 0x10a6cba0
// regs: reg eax
s_atree* __fastcall Register(short reg)
{
    if (InBracket)
        return AsmRegBase(reg);
    unsigned short info = mpP1regP2info[reg];
    if ((info & 0x80c0) == 0x80)
        return FloatReg(reg, 0);
    if ((info & 0xc0) == 0xc0 &&
        (Opcode != 1 || (PchC.m_2c != 4 && (reg == 0x31 || reg == 0x32 || reg == 0x33))))
        asm_error(ASM_ERR(0x964), pCurId, OPNUM());
    pCurrentOperand->m_op->m_flags = 4;
    pCurrentOperand->m_op->m_reg1 = (unsigned char)reg;
    pCurrentOperand->m_size = (unsigned char)((mpP1regP2info[reg] >> 9) & 7);
    s_atree* r = NewAtree();
    r->m_reg = reg;
    r->m_kind = 3;
    return r;
}

// @ 0x10a6cc80
s_atree* __fastcall FloatReg(short reg, long n)
{
    if ((mpACLSACL1[iOpClass] & 0x80) == 0 || reg != 0x1f) {
        if (reg != 0x1f) {
            asm_error(ASM_ERR(0x967), OPNUM());
            return Register(reg);
        }
    }
    if ((mpACLSACL1[iOpClass] & 0x80) == 0 || !(n < 8 && n > -1)) {
        asm_error(ASM_ERR(0x964), GetIdForString((char const*)(int)reg), OPNUM());
        reg = 0;
    }
    pCurrentOperand->m_op->m_flags = 0x34;
    pCurrentOperand->m_op->m_reg1 = (unsigned char)n;
    pCurrentOperand->m_size = (unsigned char)((mpP1regP2info[reg] >> 9) & 7);
    s_atree* r = NewAtree();
    r->m_kind = 3;
    r->m_reg = reg;
    return r;
}
