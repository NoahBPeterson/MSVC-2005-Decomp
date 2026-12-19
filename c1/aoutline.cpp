// aoutline.obj: the inline assembler's outline pass (__asm blocks). After the operands of one instruction are parsed
// (ainline.obj fills the Operand slots), this checks them against the opcode's class (iOpClass, a row of
// mpACLSACL1), picks the operand size, fixes up register fields and builds the AsmString record that op_pragma
// emits into the IL stream. Status: src/c1/aoutline.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
struct Id_t;

class Type_t {                                       // [I]
public:
    unsigned short m_code;                           // +0x00 base type bits (0x10 integer, 0x20 floating)
    unsigned short m_quals;                          // +0x02
    Type_t const* getMostBasicType() const;          // 0x10a05e80
};

class Symbol_t {                                     // [I]
public:
    unsigned char m_kind;                            // +0x00 low 5 bits kind (6, 7, 8 = data/function symbols)
    unsigned char m_f1;                              // +0x01 bit 0
    unsigned char m_pad2[0x16];
    Type_t const* m_type;                            // +0x18 [C 0x10a6b170]
};

// One parsed operand's value (aopa_s, 0xc bytes). Kept in _st0.m_rec[] by ResetOperand.
struct aopa_s {
    Symbol_t* m_sym;                                 // +0x00 symbol the operand names, or 0
    long m_val;                                      // +0x04 constant / displacement
    unsigned char m_mode;                            // +0x08 low 5 bits: addressing mode (mpAopaModeAsmMode);
                                                     //       bit 0 explicit size, 0x10, 0x20, 0x34 flags
    unsigned char m_base;                            // +0x09 low 6 bits base register; top 2 bits scale log2
    unsigned char m_idx;                             // +0x0a index register (or the register of a register operand)
    unsigned char m_x;                               // +0x0b third register field; 0x3f = none
};
C1_SIZE(aopa_s, 0xc);

// An operand slot (0x10 bytes): Operand[0..2], at 0x10abb298 + 0x10 * i
struct s_opndinfo {
    aopa_s* m_p;                                     // +0x00
    unsigned char m_size;                            // +0x04 size code (0xf = unspecified)
    unsigned char m_flags;                           // +0x05 bit 0: size given explicitly
    unsigned short m_pad6;
    unsigned long m_symA;                            // +0x08 symbol reference emitted before the operand (tag 7)
    unsigned long m_symB;                            // +0x0c symbol reference (tag 5)
};
C1_SIZE(s_opndinfo, 0x10);

struct state_s {                                     // the instruction being built (_st0, 0x10ab88e4)
    unsigned long m_unk0;                            // +0x00
    short m_opcode;                                  // +0x04 [C 0x10a6a720]
    unsigned char m_size;                            // +0x06 low nibble size code, 0x20 float [C 0x10a6a720]
    unsigned char m_pad7;
    unsigned char m_over;                            // +0x08 size override byte [C 0x10a6a720]
    unsigned char m_pad9[3];
    aopa_s* m_ops[3];                                // +0x0c operand values in emission order
    aopa_s m_rec[3];                                 // +0x18 storage ResetOperand points the slots at
};
C1_SIZE(state_s, 0x3c);

struct s_opcdinfo {                                  // Opcd[opcode], 8 bytes
    unsigned long m_class;                           // +0x00 iOpClass
    unsigned long m_unk4;
};
struct s_opsize {                                    // 4 bytes per opcode at 0x10a73c2c
    unsigned short m_unk0;
    unsigned char m_info;                            // +0x02 size code (0x30 bits: forced, low nibble: size)
    unsigned char m_unk3;
};
struct PchS_s {                                      // symbols the PCH keeps (PchS, 0x10a8a4f0)
    Symbol_t* m_sym0;                                // +0x00
    Symbol_t* m_sym1;                                // +0x04
};

extern PchS_s PchS;                                  // 0x10a8a4f0
extern char* const ModeInfo[];                       // 0x10a71ba0 operand encodings per HiCMode value
extern s_opcdinfo const Opcd[];                      // 0x10a73538
extern unsigned long const mpACLSACL1[];             // 0x10a747b8 per iOpClass: allowed operand-mode bits etc.
extern unsigned short const mpP1regP2info[];         // 0x10a749c0 per register: class bits 0x80c0
extern unsigned char const mpAsmModeP1Mode[];        // 0x10a71b38 (no PDB name)
extern unsigned char const mpAopaModeAsmMode[];      // 0x10a71b44 (no PDB name)
extern signed char const sizeof_bt[];                // 0x10a7524c
extern s_opsize const OpSizeTab[];                   // 0x10a73c2c
extern int Processor;                                // 0x10aa9d10
extern short Asm_align;                              // 0x10aa9d14
extern unsigned char AsmString[];                    // 0x10ab5df0 [0] length, [1..2] opcode, [3] size, [4..] operands
extern Id_t* pCurId;                                 // 0x10ab5f44
extern state_s _st0;                                 // 0x10ab88e4
extern s_opndinfo* pCurrentOperand;                  // 0x10ab9b24
extern s_opndinfo Operand[];                         // 0x10abb298 (3 slots)
extern s_opndinfo* pOperand[];                       // 0x10abb2c8 (3 pointers into Operand)
extern short UserOpcode;                             // 0x10abb2d8 the opcode as written
extern short Opcode;                                 // 0x10abb2dc the opcode after fixups
extern int iOpClass;                                 // 0x10abb2e4
extern int NumOperands;                              // 0x10abb2e8
extern int NeedOperand;                              // 0x10abb2f0
extern int SawPeriod;                                // 0x10abb2f8

enum PRAGMA_TYPE { PRAGMA_ASM = 0x18 };              // value passed by every caller here
enum WarningNumber { };
void __cdecl asm_error(ErrorNumber, ...);                                                // 0x10a69bc0
bool __cdecl asm_warning(int level, WarningNumber, ...);                                 // 0x10a69c00
s_opndinfo* __fastcall ResetOperand(int idx);                                            // 0x10a69590
void __fastcall op_pragma(PRAGMA_TYPE);                                                  // 0x10a3d2a0
struct s_atree;
s_atree* __fastcall FloatReg(short, long);                                               // 0x10a6cc80
unsigned long __fastcall SymRefKey(Symbol_t*);                                           // 0x10a3c630

// aoutline.obj
void __fastcall Directive(short tok, long val);                                          // 0x10a69c40
unsigned char __fastcall MergeSizes(void);                                               // 0x10a69d10
unsigned char __fastcall CheckSize(void);                                                // 0x10a69ef0
int __fastcall AsmFloatOpcode(void);                                                     // 0x10a6a370
void __fastcall OperandWalk(void);                                                       // 0x10a6a5b0
void __fastcall MergeOperands(void);                                                     // 0x10a6a720
int __fastcall HiCMode(aopa_s*);                                                         // 0x10a6ac20
void __fastcall CreateAsmString(void);                                                   // 0x10a6acd0
int __fastcall OperandCount(void);                                                       // 0x10a6af60
int __fastcall bitsize(short bits, long val);                                            // 0x10a6b150
int __fastcall OperandType(s_opndinfo*, unsigned short);                                 // 0x10a6b170
int __fastcall OperandSizeMatch(s_opndinfo*, unsigned char);                             // 0x10a6b1c0
int __fastcall OperandCheck(void);                                                       // 0x10a6b1e0
void __fastcall Assemble(void);                                                          // 0x10a6bf20

/* end of local declarations */

#define ERR(n, ...) asm_error((ErrorNumber)(n), ##__VA_ARGS__)
#define WARN(l, n, ...) asm_warning((l), (WarningNumber)(n), ##__VA_ARGS__)

// The addressing class of an operand value (its mode through the two small tables).
#define P1MODE(v) (mpAsmModeP1Mode[mpAopaModeAsmMode[(v)->m_mode & 0x1f]])
// The register class bits of register r.
#define REGCLASS(r) (mpP1regP2info[(r)] & 0x80c0)

// Operand number shown in a diagnostic: the one being parsed, or 0x143 outside an operand
#define OPNUM(i) (NeedOperand ? (i) + 0x140 : 0x143)

// @ 0x10a69c40
// regs: tok ax, val esi
void __fastcall Directive(short tok, long val)
{
    if (tok == 0x2b1) {                              // align
        if (SawPeriod)
            WARN(3, 0x194);
        if ((unsigned long)(val - 2) <= 0xe && (val & (val - 1)) == 0) {
            Asm_align = (short)val;
            op_pragma(PRAGMA_ASM);
            SawPeriod = 0;
            return;
        }
        ERR(0x96d, pCurId);
        op_pragma(PRAGMA_ASM);
    } else if (tok == 0x2b2) {                       // even
        if (SawPeriod)
            WARN(3, 0x194);
        if (NumOperands != 0)
            WARN(1, 0x196);
        Asm_align = 2;
        op_pragma(PRAGMA_ASM);
        SawPeriod = 0;
        return;
    }
    SawPeriod = 0;
}

// @ 0x10a69d10
// The size code the instruction as a whole works in (0xf: none given).
unsigned char __fastcall MergeSizes(void)
{
    short uo = UserOpcode;
    if (Opcode != uo && (unsigned short)(uo - 0x1dd) < 0x6c && !(OpSizeTab[uo].m_info & 0x30))
        return OpSizeTab[uo].m_info & 0xf;
    if (NumOperands < 1)
        return 0xf;
    if (NumOperands == 2 && Operand[0].m_size != Operand[1].m_size && (Operand[1].m_size | Operand[0].m_size) != 0xf &&
        (iOpClass == 0xd || iOpClass == 6 || iOpClass == 4 || iOpClass == 5 || iOpClass == 0x37 || iOpClass == 0x40) &&
        Operand[1].m_p->m_sym != PchS.m_sym1)
        ERR(0x98b);
    unsigned char r = Operand[1].m_size;
    if (Opcode != 0xb && Opcode != 0x39) {
        if (Opcode == 0x35 || Opcode == 0x38) {
            if (Operand[0].m_size != 0xf)
                return Operand[0].m_size;
        } else {
            switch (Opcode) {
            case 0x112: case 0x115: case 0x122: case 0x128: case 0x12e:
                break;
            case 0x113: case 0x114: case 0x116: case 0x117:
                return Operand[0].m_size;
            default:
                switch (Opcode) {
                case 0x16c: case 0x171: case 0x176: case 0x178: case 0x180:
                    return Operand[0].m_size;
                default:
                    if (NumOperands == 1)
                        return Operand[0].m_size;
                    if (P1MODE(Operand[0].m_p) == 1)
                        return Operand[0].m_size;
                    if (P1MODE(Operand[1].m_p) == 2)
                        return Operand[0].m_size;
                    if (iOpClass == 8)
                        return Operand[0].m_size;
                    if (Opcode == 0x36)
                        return Operand[0].m_size;
                    break;
                case 0x16e: case 0x173: case 0x185: case 0x18a:
                    break;
                }
            }
        }
    }
    return r;
}

// @ 0x10a69ef0
// Checks the chosen size against the class's allowed sizes (warning 0x199/0x19a), and returns the size to use.
unsigned char __fastcall CheckSize(void)
{
    unsigned char bVar2 = MergeSizes();
    int cls = iOpClass;
    short uo;
    bool warn;
    if ((unsigned int)(cls - 7) > 0x6a)
        goto after_switch;
    switch (cls) {
    case 7:
        if (Opcode != 0x12) {
            unsigned char want;
            if (bVar2 == 1)
                want = 2;
            else
                want = (Opcode != 3) * 2 + 3;
            warn = OperandSizeMatch(&Operand[1], want) == 0;
            goto maybe_warn;
        }
        break;
    case 0xf:
        if (P1MODE(Operand[0].m_p) != 0)
            break;
        if (bVar2 == 0 || bVar2 == 0xf) {
            bVar2 = 1;
            goto do_warn;
        }
        goto check_allowed;
    case 0x15:
        if (Opcode == 0x3e || (bVar2 = 5, Opcode == 0x41))
            bVar2 = 1;
        warn = (Operand[0].m_flags & 1) && bVar2 != Operand[0].m_size;
        goto maybe_warn;
    case 0x17:
        if (!(Operand[1].m_flags & 1))
            warn = false;
        else
            warn = bVar2 != Operand[1].m_size;
    maybe_warn:
        if (warn) {
        do_warn:
            WARN(1, 0x19a);
            cls = iOpClass;
        }
        break;
    case 0x1b:
        if (Opcode == 0x16)
            bVar2 = (UserOpcode != 0x16) + 1;
        else
            bVar2 = 0;
        goto check_allowed;
    case 0x29:
        if (Opcode == 0x62 && P1MODE(Operand[0].m_p) == 0 && (bVar2 = Operand[0].m_size) == 4) {
            bVar2 = 3;
            goto do_warn;
        }
        break;
    case 0x2b: {
        if (mpAsmModeP1Mode[mpAopaModeAsmMode[Operand[0].m_p->m_mode & 0x1f]] == 0) {
            bVar2 = Operand[0].m_size;
            if (bVar2 == 0xf)
                bVar2 = 2;
            if (OperandType(&Operand[0], 0x20) == 0 || (bVar2 != 2 && bVar2 != 3 && bVar2 != 4))
                goto do_warn;
        }
        break;
    }
    case 0x70:
    case 0x71:
        bVar2 = Operand[0].m_size;
        if (bVar2 == 0xf)
            bVar2 = 1;
        {
            Symbol_t* sym = Operand[0].m_p->m_sym;
            bool wide = false;
            if (sym) {
                unsigned char tc = (unsigned char)sym->m_type->m_code >> 4;
                if ((tc & 1) && sizeof_bt[sym->m_type->getMostBasicType()->m_code & 0xf] > 1)
                    wide = true;
            }
            if ((Operand[0].m_flags & 1) || !sym || wide) {
                if (bVar2 == 1 || bVar2 == 2)
                    break;
                if (bVar2 == 3 && cls == 0x71)
                    goto check_allowed;
            }
        }
        goto do_warn;
    }
after_switch:
    if (bVar2 != 0xf) {
    check_allowed:
        if (mpACLSACL1[cls] & (1u << ((bVar2 + 10) & 0x1f))) {
            uo = UserOpcode;
            if (Opcode != uo && (unsigned short)(uo - 0x1dd) < 0x6c && (OpSizeTab[uo].m_info & 0x30))
                bVar2 = OpSizeTab[uo].m_info & 0xf;
            return bVar2;
        }
        if (Opcode == 0x104 && bVar2 == 1) {
            Opcode = 0x105;
            return 1;
        }
        WARN(1, 0x199);
        cls = iOpClass;
    }
    // no usable size: take the class's first allowed one
    {
        unsigned long m = mpACLSACL1[cls] & 0x400;
        bVar2 = 0;
        while (m == 0) {
            m = (1u << ((bVar2 + 0xb) & 0x1f)) & mpACLSACL1[cls] & 0x1fc00;
            bVar2++;
        }
    }
    uo = UserOpcode;
    if (Opcode != uo && (unsigned short)(uo - 0x1dd) < 0x6c && (OpSizeTab[uo].m_info & 0x30))
        bVar2 = OpSizeTab[uo].m_info & 0xf;
    switch (cls) {
    case 0:
        if (uo > 0x1f2) {
            if (uo != 499)
                return bVar2;
            return 1;
        }
        if (uo != 0x1f2) {
            if (uo == 0x99)
                return 0;
            if (uo == 0x9f)
                return 1;
            return bVar2;
        }
        // fall through
    case 0xb:
        bVar2 = 2;
        break;
    case 1:
        if (uo == 0xa5 || (int)uo - 0xaa < 4)
            return 1;
        break;
    case 0x26:
    case 0x27:
        return 4;
    }
    return bVar2;
}

// @ 0x10a6a370
// x87 forms: adds the implicit st / st(i) operands. Returns 1 when the operands were swapped (reversed forms).
int __fastcall AsmFloatOpcode(void)
{
    short mapped = Opcode;
    switch (Opcode) {
    case 0x45: mapped = 0x4b; break;
    case 0x46: mapped = 0x4c; break;
    case 0x47: mapped = 0x4d; break;
    case 0x48: mapped = 0x4e; break;
    case 0x49: mapped = 0x4f; break;
    case 0x4a: mapped = 0x50; break;
    }
    switch (iOpClass) {
    case 0x28:
        if (Opcode == 0x61)
            return 0;
        if (NumOperands == 0) {
            NumOperands = 1;
            pCurrentOperand = ResetOperand(0);
            FloatReg(0x1f, 1);
            return 0;
        }
        // fall through
    case 0x2b:
        if (NumOperands == 0) {
            NumOperands = 1;
            pCurrentOperand = ResetOperand(0);
            FloatReg(0x1f, 1);
            int n = NumOperands;
            NumOperands = n + 1;
            pCurrentOperand = ResetOperand(n);
            FloatReg(0x1f, 0);
            if (iOpClass == 0x2b)
                Opcode = mapped;
            if (Opcode == 0x5c || Opcode == 0x5d || Opcode == 0xd1 || Opcode == 0xd2)
                return 1;
        } else if (NumOperands == 1 && iOpClass != 0x28) {
            NumOperands = 2;
            pCurrentOperand = ResetOperand(1);
            FloatReg(0x1f, 0);
            return 1;
        }
        break;
    case 0x41: {
        unsigned char reg = Operand[1].m_p->m_idx;
        NumOperands = 1;
        ResetOperand(1);
        pCurrentOperand = ResetOperand(0);
        FloatReg(0x1f, reg);
        break;
    }
    case 0x70:
        NumOperands = 2;
        pCurrentOperand = ResetOperand(1);
        FloatReg(0x1f, 0);
        return 1;
    }
    return 0;
}

// @ 0x10a6a5b0
// Per operand: diagnose bad forms, then translate the register fields through mpP1regP2info.
void __fastcall OperandWalk(void)
{
    int n = NumOperands;
    for (int i = 0; i < n; i++) {
        s_opndinfo* s = &Operand[i];
        if ((s->m_flags & 1) && P1MODE(s->m_p) == 1) {
            NumOperands = i;
            ERR(0x975, OPNUM(i));
            NumOperands = n;
        }
        aopa_s* v = s->m_p;
        if (v->m_x == 5) {
            if ((v->m_base & 0xc0) == 0 && v->m_idx != 5) {
                v->m_x = v->m_idx;
                v->m_idx = 5;
            } else {
                NumOperands = i;
                ERR(0x97f, OPNUM(i));
                NumOperands = n;
            }
        }
        unsigned char b = v->m_base;
        v->m_base = (((unsigned char)mpP1regP2info[b & 0x3f] ^ b) & 0x3f) ^ b;
        v->m_x = (unsigned char)mpP1regP2info[v->m_x];
        v = s->m_p;
        if (!(v->m_mode & 0x20)) {
            if (v->m_idx == 0) {
                if ((v->m_base & 0xc0) == 0) {
                    v->m_idx = v->m_x;
                    v->m_x = 0x3f;
                } else {
                    v->m_idx = (unsigned char)mpP1regP2info[v->m_idx];
                }
            } else {
                unsigned short cls = mpP1regP2info[v->m_idx] & 0x80c0;
                if (cls == 0x8080) {
                    v->m_idx = (unsigned char)mpP1regP2info[v->m_idx] + 0x28;
                } else {
                    unsigned char lo = (unsigned char)mpP1regP2info[v->m_idx];
                    if (cls != 0x8040)
                        v->m_idx = lo;
                    else
                        v->m_idx = lo + 0x30;
                }
            }
        } else {
            v->m_idx += 0x28;
        }
    }
}

// @ 0x10a6a720
// Final per-class fixups of the operand list, then publish the operands through _st0 and pOperand.
void __fastcall MergeOperands(void)
{
    unsigned int swap = 0;
    _st0.m_size = CheckSize();
    short op = Opcode;
    unsigned char sz = _st0.m_size;
    if ((unsigned int)iOpClass > 0x72)
        goto publish;
    switch (iOpClass) {
    case 0:
        if (Opcode == 0xb8) {
            Opcode = 0xb5;
            op = Opcode;
        }
        break;
    case 2:
        if ((Operand[0].m_p->m_base & 0x3f) == 0x1c)
            Operand[0].m_p->m_base &= 0xc0;
        // fall through
    case 10:
        op = Opcode;
        if (NumOperands < 1)
            break;
        switch (Opcode) {
        case 0x35: op = 0xe0; break;
        case 0x37: op = 0xe1; break;
        case 0x38: op = 0xe2; break;
        case 0x39: op = 0xe3; break;
        case 0x3c: op = 0xe4; break;
        }
        sz = Operand[0].m_p->m_base & 0x3f;
        if (NumOperands < 2) {
            if (sz != 0 && Opcode != op)
                break;
        } else {
            if (sz == 0) {
                sz = Operand[1].m_p->m_base & 0x3f;
                if (sz != 0 && Opcode != op)
                    break;
            } else if (Opcode != op) {
                break;
            }
        }
        NumOperands = 0;
        op = Opcode;
        break;
    case 0xe:
    case 0xf:
        goto operand_checks;
    case 0x10:
        _st0.m_over = OpSizeTab[UserOpcode].m_info;
        // fall through
    case 0x1b:
        sz = 0;
        goto operand_checks;
    case 0x11:
        if (NumOperands == 0) {
            Operand[0].m_p->m_mode = 2;
            NumOperands = 1;
            Operand[0].m_p->m_val = 0;
            op = Opcode;
        }
        break;
    case 0x12:
        NumOperands = 2;
        pCurrentOperand = ResetOperand(1);
        Operand[1].m_p->m_mode = 2;
        Operand[1].m_p->m_val = 1;
        op = Opcode;
        break;
    case 0x14:
        if (NumOperands == 2) {
            // three operands: the third becomes the second, the second a copy of the first
            Operand[2].m_size = Operand[1].m_size;
            Operand[2].m_flags = Operand[1].m_flags;
            Operand[2].m_symB = Operand[1].m_symB;
            Operand[2].m_symA = Operand[1].m_symA;
            Operand[2].m_p = &_st0.m_rec[2];
            _st0.m_rec[2] = *Operand[1].m_p;
            Operand[1].m_size = Operand[0].m_size;
            Operand[1].m_flags = Operand[0].m_flags;
            Operand[1].m_symA = Operand[0].m_symA;
            Operand[1].m_symB = Operand[0].m_symB;
            Operand[1].m_p = &_st0.m_rec[1];
            _st0.m_rec[1] = *Operand[0].m_p;
            NumOperands = 3;
        }
        break;
    case 0x1c:
        swap = (Opcode == 10);
        break;
    case 0x1e:
        goto size_from_table;
    case 0x1f: case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25:
    case 0x28: case 0x29: case 0x2b: case 0x2c:
        goto float_class;
    case 0x26: case 0x27: case 0x70: case 0x71: case 0x72:
        goto float_opcode;
    case 0x32:
        NumOperands = 2;
        if (P1MODE(Operand[2].m_p) == 2) {
            Operand[1].m_p->m_val = Operand[2].m_p->m_val;
            Operand[1].m_p->m_mode |= 2;
            op = Opcode;
        }
        break;
    case 0x33:
        if (Operand[1].m_size == 1)
            op = (Opcode == 0xc4) * 2 + 0xc3;
        break;
    case 0x40:
        _st0.m_over = OpSizeTab[UserOpcode].m_info;
        break;
    case 0x41:
        if (Opcode == 0x106)
            _st0.m_over = OpSizeTab[UserOpcode].m_info;
        goto float_class;
    case 0x45:
    case 0x58:
        if (NumOperands != 2) {
            NumOperands = 2;
            _st0.m_over = (unsigned char)_st0.m_rec[2].m_val;
            break;
        }
        goto size_from_table;
    }
publish:
    Opcode = op;
    OperandWalk();
    {
        aopa_s* first = Operand[0].m_p;
        _st0.m_ops[0] = &_st0.m_rec[0];
        _st0.m_ops[1] = &_st0.m_rec[1];
        pOperand[0] = &Operand[0];
        pOperand[1] = &Operand[1];
        pOperand[2] = &Operand[2];
        _st0.m_ops[2] = &_st0.m_rec[2];
        if (swap) {
            _st0.m_ops[1] = &_st0.m_rec[0];
            _st0.m_ops[0] = &_st0.m_rec[1];
            pOperand[0] = &Operand[1];
            Operand[0].m_p = Operand[1].m_p;
            Operand[1].m_p = first;
            pOperand[1] = &Operand[0];
        }
    }
    _st0.m_opcode = Opcode;
    return;
float_class:
    _st0.m_size |= 0x20;
float_opcode:
    swap = AsmFloatOpcode();
    op = Opcode;
    goto publish;
size_from_table:
    _st0.m_over = OpSizeTab[UserOpcode].m_info;
    goto publish;
operand_checks:
    {
        aopa_s* v = Operand[0].m_p;
        Symbol_t* sym = v->m_sym;
        if (sym && !(v->m_mode & 0x10) && sz == 0) {
            if (v->m_val == 0 || (sym->m_f1 & 1)) {
                unsigned char k = sym->m_kind & 0x1f;
                if (k == 7 || k == 8 || k == 6) {
                    WARN(3, 0x19e, sym);
                    _st0.m_size = 2;
                    op = Opcode;
                }
            } else {
                ERR(0x965);
                op = Opcode;
            }
        }
    }
    goto publish;
}

// @ 0x10a6ac20
// regs: p eax
// The mode letter-set (index into ModeInfo) an operand encodes with.
int __fastcall HiCMode(aopa_s* p)
{
    unsigned char m = mpAopaModeAsmMode[p->m_mode & 0x1f];
    switch (m) {
    case 1:
        if ((p->m_idx & 0xc0) == 0xc0)
            return 0x14;
        break;
    case 3:
        if (p->m_sym == 0)
            m = 0x10;
        break;
    case 4:
        if (p->m_x != 0x3f)
            return 6;
        break;
    case 5:
        if (p->m_x != 0x3f)
            return 7;
        break;
    case 8:
        if (p->m_sym == PchS.m_sym0 && (iOpClass == 0x10 || iOpClass == 0xf || iOpClass == 0x1b || iOpClass == 0xe))
            m = 0xc;
        if (p->m_sym == PchS.m_sym1 && (iOpClass == 6 || iOpClass == 0xd))
            return 0xb;
        break;
    }
    return m;
}

// Writes a symbol key: two bytes, or four when the key needs more than 15 bits.
static __forceinline unsigned char* PutKey(unsigned char* p, unsigned long key)
{
    if (key < 0x8000) {
        *(unsigned short*)p = (unsigned short)key;
        return p + 2;
    }
    *(unsigned short*)p = (unsigned short)(key | 0x8000);
    *(unsigned short*)(p + 2) = (unsigned short)(key >> 15);
    return p + 4;
}

// @ 0x10a6acd0
// Encodes the instruction into AsmString: [0] length, [1..2] opcode, [3] size, then each operand's bytes as the
// ModeInfo letters describe (r/b register, d/o/v value, g, i, m mode, s symbol key, x scale).
void __fastcall CreateAsmString(void)
{
    *(short*)&AsmString[1] = _st0.m_opcode;
    if (Opcode == 0xf || Opcode == 0xbd || Opcode == 0x104 || Opcode == 0x105 || Opcode == 0x106 ||
        Opcode == 0x10f || Opcode == 0x110 || Opcode == 0x166 || Opcode == 0x167) {
        AsmString[3] = _st0.m_over;
    } else {
        switch (_st0.m_size & 0xf) {
        case 0: AsmString[3] = 1; break;
        case 1: AsmString[3] = 2; break;
        case 2: AsmString[3] = 4; break;
        case 3: AsmString[3] = 8; break;
        case 4: AsmString[3] = 10; break;
        case 5: AsmString[3] = 6; break;
        case 6: AsmString[3] = 0x10; break;
        default: AsmString[3] = 0; break;
        }
    }
    unsigned char* p = &AsmString[4];
    for (int i = 0; i < NumOperands; i++) {
        aopa_s* v = _st0.m_ops[i];
        s_opndinfo* s = pOperand[i];
        if (s->m_symA) {
            *p = 0x12;
            p = PutKey(p + 1, SymRefKey((Symbol_t*)s->m_symA));
            *p++ = 7;
        }
        if (s->m_symB) {
            *p = 0x12;
            p = PutKey(p + 1, SymRefKey((Symbol_t*)s->m_symB));
            *p++ = 5;
        }
        unsigned int mode = HiCMode(v);
        char const* f = ModeInfo[mode & 0xff];
        for (char c = *f++; c != '\0'; c = *f++) {
            switch (c) {
            case 'b':
            case 'r': {
                unsigned char r = v->m_idx;
                *p++ = (r == 0x3f) ? 0xff : (r & 0x3f);
                break;
            }
            case 'd':
            case 'o':
            case 'v':
                *(long*)p = v->m_val;
                p += 4;
                break;
            case 'g': {
                unsigned char r = v->m_base & 0x3f;
                *p++ = (r != 0x3f) ? r : 0;
                break;
            }
            case 'i': {
                unsigned char r = v->m_x;
                *p++ = (r != 0x3f) ? (r & 0x3f) : 0xff;
                break;
            }
            case 'm':
                *p++ = (unsigned char)mode;
                break;
            case 's':
                if (v->m_sym == 0) {
                    p[0] = 0;
                    p[1] = 0;
                    p += 2;
                } else {
                    p = PutKey(p, SymRefKey(v->m_sym));
                }
                break;
            case 'x':
                *p++ = 1 << (v->m_base >> 6);
                break;
            }
        }
    }
    AsmString[0] = (unsigned char)(p - AsmString);
}

// @ 0x10a6af60
// Is the number of operands right for the class?
int __fastcall OperandCount(void)
{
    if (NumOperands == ((mpACLSACL1[iOpClass] >> 0x11) & 3))
        return 1;
    switch (iOpClass) {
    case 2:
        if (Opcode != 0x3c)
            return 0;
        // fall through
    case 0x11:
        return NumOperands == 1;
    case 9:
        if (Opcode == 6 && NumOperands != 0) {
            if (NumOperands == 2)
                Opcode = (P1MODE(Operand[1].m_p) != 2 ? 0x1e : 0) + 0xa3;
            else if (NumOperands == 3)
                Opcode = 0xa3;
            iOpClass = (int)Opcd[Opcode].m_class;
            return 1;
        }
        break;
    case 10:
        if (UserOpcode == Opcode) {
            if (Opcode == 0x39 || Opcode == 0x35)
                return NumOperands == 2;
            goto class_2b;
        }
        break;
    case 0x28:
        if (NumOperands == 0 && Opcode == 0x5f)
            return 1;
        break;
    case 0x2b:
    class_2b:
        if (Opcode != 0x37 && Opcode != 0x3a && Opcode != 0x3b && Opcode != 0x5c && Opcode != 0xd1 &&
            Opcode != 0x52 && Opcode != 0x5d && Opcode != 0xd2)
            return NumOperands < 3;
        return NumOperands == 1;
    case 0x45:
        return NumOperands == 3;
    case 0x58:
        return NumOperands == 3;
    }
    return 0;
}

// @ 0x10a6b150
// Does val fit in a signed field of `bits` bits (|val| < 1 << bits)?
// regs: val eax
int __fastcall bitsize(short bits, long val)
{
    if (val < 0)
        val = -val;
    return val < (1 << (bits & 0x1f));
}

// @ 0x10a6b170
// regs: s eax
// Is the operand an integral/floating value of more than one byte? (kind: 0x20 float, else integer)
int __fastcall OperandType(s_opndinfo* s, unsigned short kind)
{
    if ((s->m_flags & 1) || s->m_p->m_sym == 0)
        return 1;
    unsigned char code = (unsigned char)s->m_p->m_sym->m_type->m_code;
    unsigned char bit = (kind == 0x20) ? (code >> 5) : (code >> 4);
    if (bit & 1) {
        if (sizeof_bt[s->m_p->m_sym->m_type->getMostBasicType()->m_code & 0xf] > 1)
            return 1;
    }
    return 0;
}

// @ 0x10a6b1c0
// regs: s eax, size edx
int __fastcall OperandSizeMatch(s_opndinfo* s, unsigned char size)
{
    if (s->m_flags & 1)
        return size == s->m_size;
    return 1;
}

// @ 0x10a6b1e0
// Does the operand combination fit the instruction class? 1 when yes.
int __fastcall OperandCheck(void)
{
    short op = Opcode;
    aopa_s* o0 = Operand[0].m_p;
    aopa_s* o1 = Operand[1].m_p;
    aopa_s* o2 = Operand[2].m_p;
    unsigned char mode0 = o0->m_mode;
    unsigned char p0 = P1MODE(o0);
    unsigned int combo = p0;
    if (NumOperands > 1)
        combo = P1MODE(o1) + combo * 3;
    unsigned int bit = 1u << (combo & 0x1f);
    if (combo < 6) {
        if (!(mpACLSACL1[iOpClass] & bit))
            return 0;
    } else if (Opcode != 0xb && Opcode != 5 && Opcode != 4) {
        return 0;
    }
    unsigned int regsel = bit & 0x3a;
    if (regsel) {
        int n1 = (NumOperands >= 2 && REGCLASS(o1->m_idx) == 0x40) ? 1 : 0;
        int cnt = (REGCLASS(o0->m_idx) == 0x40) + n1;
        if (cnt != 0) {
            if (cnt > 1)
                return 0;
            if (!(mpACLSACL1[iOpClass] & 0x40))
                return 0;
        }
    }
    unsigned long acl = mpACLSACL1[iOpClass];
    if (!(acl & 0x100)) {
        if (regsel && REGCLASS(o0->m_idx) == 0x8080)
            return 0;
        if ((bit & 0x10) && REGCLASS(o1->m_idx) == 0x8080)
            return 0;
    }
    if ((char)acl < 0) {
        if (regsel && !(mode0 & 0x34))
            return 0;
        if ((bit & 0x10) && !(o1->m_mode & 0x34))
            return 0;
    }
    if (!(acl & 0x200)) {
        if (regsel && REGCLASS(o0->m_idx) == 0x8040)
            return 0;
        if ((bit & 0x10) && REGCLASS(o1->m_idx) == 0x8040)
            return 0;
    }
    if ((unsigned int)(iOpClass - 8) > 0x75)
        return 1;
    {
        aopa_s* a;
        aopa_s* b;
        unsigned short r0, cls;
        unsigned int m, mi;
        unsigned char cv;
        switch (iOpClass) {
        case 8:
            if ((bit & 0x24) == 0)
                return o1->m_idx == 0x12;
            if (Processor == 1 && o1->m_val != 1)
                return 0;
            if (!(o1->m_mode & 1))
                return bitsize(8, o1->m_val) != 0;
            return 0;
        case 10:
            if (Opcode == 0x39 || Opcode == 0x35) {
                a = o1;
                b = o0;
            } else {
                a = o0;
                b = o1;
            }
            if (Opcode != 0x39 && Opcode != 0x37) {
                unsigned char r = a->m_base & 0x3f;
                if (r != 0) {
                    if (r != 0x19)
                        return 0;
                    a->m_base &= 0xc0;
                }
            }
            if ((a->m_base & 0x3f) == 0x1c)
                a->m_base &= 0xc0;
            if (NumOperands == 2) {
                if ((b->m_base & 0x3f) == 0x1c)
                    b->m_base &= 0xc0;
                if ((op == 0x39 || op == 0x36) && b->m_idx != 0xb)
                    return 0;
            }
            break;
        case 0xb:
            if (Processor == 1 && combo == 2)
                return 0;
            break;
        case 0xc:
            goto case_c;
        case 0xd:
            r0 = mpP1regP2info[o0->m_idx];
            cls = r0 & 0xc0;
            if (cls == 0xc0 || (mpP1regP2info[o1->m_idx] & 0xc0) == 0xc0) {
                if (combo != 4)
                    return 0;
                if (cls == 0xc0 && (mpP1regP2info[o1->m_idx] & 0xc0) == 0xc0)
                    return 0;
                Opcode = 0xd0;
                iOpClass = 0x35;
                return 1;
            }
            if (combo == 5 && (r0 & 0x80c0) == 0x40)
                return 0;
            goto case_c;
        case 0xe:
        case 0xf:
            if (combo == 2 && !(mode0 & 1))
                return 0;
            break;
        case 0x13:
            if (combo != 8)
                return 0;
            return bitsize(8, o1->m_val);
        case 0x14:
            if (Processor == 1)
                return 0;
            if (regsel == 0)
                return 0;
            if (Processor != 8 && ((NumOperands == 2) != (combo == 5)))
                return 0;
            break;
        case 0x19:
            if (p0 != 2)
                return 0;
            if (bitsize(6, o0->m_val) == 0)
                return 0;
            if (combo == 8 || (combo == 7 && REGCLASS(o1->m_idx) == 0x40))
                return 0;
            break;
        case 0x1a:
            return bitsize(8, o0->m_val);
        case 0x1b:
            if (o0->m_val != 0)
                return 0;
            return mode0 & 1;
        case 0x1c:
            if (Opcode == 0xb) {
                a = o1;
                b = o0;
            } else {
                a = o0;
                b = o1;
            }
            if (P1MODE(a) != 1)
                return 0;
            if (!(mpP1regP2info[a->m_idx] & 0x1000))
                return 0;
            m = b->m_mode & 0x1f;
            mi = mpAopaModeAsmMode[m];
            cv = mpAsmModeP1Mode[mi];
            if (cv == 2 && bitsize(8, b->m_val) != 0)
                return 1;
            if (cv != 1)
                return 0;
            return b->m_idx == 0xb;
        case 0x26:
        case 0x27:
            if ((Opcode != 0x6e && Opcode != 0x6c) || o0->m_idx != 9)
                return combo == 0;
            break;
        case 0x28:
            return (mode0 & 0x20) != 0;
        case 0x29:
        case_29:
            if (mode0 & 0x20)
                return 1;
            return p0 == 0;
        case 0x2b:
        case 0x2c:
            if (Opcode == 0x5c || Opcode == 0x5d || Opcode == 0xd1 || Opcode == 0xd2) {
                if (combo == 4)
                    return 0;
                goto case_29;
            }
            if (NumOperands != 2)
                return combo == 0;
            if (combo != 4)
                return 0;
            if (o1->m_idx == 0)
                return 1;
            if (iOpClass == 0x2c)
                return 0;
            goto op0_idx_zero;
        case 0x32:
            m = o2->m_mode & 0x1f;
            mi = mpAopaModeAsmMode[m];
            cv = mpAsmModeP1Mode[mi];
            if ((cv != 2 || bitsize(8, o2->m_val) == 0) && (cv != 1 || o2->m_idx != 0x12))
                return 0;
            break;
        case 0x34:
            if (mpAsmModeP1Mode[mpAopaModeAsmMode[o1->m_mode & 0x1f]] != 2)
                return 1;
            if (!(o1->m_mode & 1))
                return bitsize(8, o1->m_val) != 0;
            return 0;
        case 0x39:
            if (UserOpcode == 0x1fd) {
                r0 = mpP1regP2info[o0->m_idx];
                cls = r0 & 0x80c0;
                if ((cls == 0x8080 || cls == 0x8040) && (mpP1regP2info[o1->m_idx] & 0xc0) != 0 && P1MODE(o1) != 0)
                    return 0;
                cls = REGCLASS(o1->m_idx);
                if ((cls == 0x8080 || cls == 0x8040) && (r0 & 0xc0) != 0 && p0 != 0)
                    return 0;
            } else if (UserOpcode == 0x1fe) {
                if (REGCLASS(o0->m_idx) == 0x8080) {
                    if (REGCLASS(o1->m_idx) == 0x8080)
                        return 1;
                    if (P1MODE(o1) == 0)
                        return 1;
                } else if (p0 != 0) {
                    return 0;
                }
                if (REGCLASS(o1->m_idx) != 0x8080)
                    return 0;
            }
            break;
        case 0x3c:
            cls = REGCLASS(o1->m_idx);
            if (cls != 0x8080 && cls != 0x8040 && P1MODE(o1) != 0)
                return 0;
            break;
        case 0x41:
            if (combo != 4)
                return 0;
        op0_idx_zero:
            if (o0->m_idx != 0)
                return 0;
            break;
        case 0x45:
            if (Opcode != UserOpcode)
                return 1;
            if (NumOperands != 3)
                return 0;
            if (P1MODE(o2) != 2)
                return 0;
            goto small_imm;
        case 0x47:
            if (REGCLASS(o0->m_idx) != 0x8040 && REGCLASS(o1->m_idx) != 0x8040)
                return 0;
            break;
        case 0x4b:
        case 0x4c:
            if (mpP1regP2info[o0->m_idx] & 0xc0)
                return 0;
            cls = mpP1regP2info[o1->m_idx];
            goto reg_class_ok;
        case 0x4e:
            if (P1MODE(o2) != 2)
                return 0;
            goto imm_is_byte;
        case 0x4f:
            if (REGCLASS(o0->m_idx) != 0x8080)
                return 0;
            if (REGCLASS(o1->m_idx) != 0x8080 && P1MODE(o1) != 0)
                return 0;
            if (P1MODE(o2) != 2)
                return 0;
            if ((_st0.m_rec[2].m_val & 0xff) != _st0.m_rec[2].m_val)
                return 0;
            break;
        case 0x50:
            r0 = mpP1regP2info[o0->m_idx];
            if (r0 & 0xc0)
                return 0;
            cls = REGCLASS(o1->m_idx);
            if (cls != 0x8080 && cls != 0x8040)
                return 0;
            if (P1MODE(o2) != 2)
                return 0;
            cls = r0 & 0x80c0;
            goto imm_mask;
        case 0x51:
            cls = REGCLASS(o0->m_idx);
            if (cls != 0x8080 && cls != 0x8040)
                return 0;
            if ((mpP1regP2info[o1->m_idx] & 0xc0) != 0 && P1MODE(o1) != 0)
                return 0;
            if (P1MODE(o2) != 2)
                return 0;
        imm_mask: {
                unsigned int allowed = (cls != 0x8080) * 4 + 3;
                if ((allowed & _st0.m_rec[2].m_val) != _st0.m_rec[2].m_val) {
                    WARN(1, 0x22e, _st0.m_rec[2].m_val, 0, allowed);
                    return 1;
                }
            }
            break;
        case 0x58:
            if (Opcode != UserOpcode)
                return 1;
            if (NumOperands != 3)
                return 0;
            if (P1MODE(o2) != 2)
                return 0;
        small_imm:
            if (_st0.m_rec[2].m_val < 0)
                return 0;
            return _st0.m_rec[2].m_val < 8;
        case 0x5a:
            if (REGCLASS(o0->m_idx) == 0x8040)
                return 1;
            cls = REGCLASS(o1->m_idx);
            goto reg_class_40;
        case 0x5e:
            if (mpP1regP2info[o0->m_idx] & 0xc0)
                return 0;
            cls = mpP1regP2info[o1->m_idx];
        reg_class_ok:
            cls &= 0x80c0;
            if (cls != 0x8080) {
            reg_class_40:
                if (cls != 0x8040)
                    return 0;
            }
            break;
        case 0x62:
            if (P1MODE(o2) != 2)
                return 0;
        imm_is_byte:
            if ((_st0.m_rec[2].m_val & 0xff) != _st0.m_rec[2].m_val)
                return 0;
            break;
        case 0x7c:
            if (p0 != 1)
                return 0;
            if (o0->m_idx != 1)
                return 0;
            if (P1MODE(o1) != 1)
                return 0;
            if (o1->m_idx != 2)
                return 0;
            if (P1MODE(o2) != 1)
                return 0;
            if (o2->m_idx != 3)
                return 0;
            break;
        case 0x7d:
            if (p0 != 1)
                return 0;
            if (o0->m_idx != 1)
                return 0;
            if (P1MODE(o1) != 1)
                return 0;
            return o1->m_idx == 2;
        }
        return 1;
    }
case_c:
    if (regsel == 0)
        return 1;
    return o0->m_idx != 0x1a;
}

// @ 0x10a6bf20
// Entry point: rewrites a few ambiguous opcodes, checks count and operands, then emits the instruction.
void __fastcall Assemble(void)
{
    int n = NumOperands;
    if (UserOpcode == 0x1e8) {
        if (NumOperands == 2 &&
            (REGCLASS(Operand[0].m_p->m_idx) == 0x8040 || REGCLASS(Operand[1].m_p->m_idx) == 0x8040)) {
            UserOpcode = 0x189;
            iOpClass = 0x5a;
            Opcode = UserOpcode;
        }
    } else if (UserOpcode == 0x1df) {
        if (NumOperands == 3 && REGCLASS(Operand[0].m_p->m_idx) == 0x8040) {
            UserOpcode = 0x167;
            iOpClass = 0x58;
            Opcode = UserOpcode;
        }
    } else if (UserOpcode == 0x1fe && NumOperands == 2) {
        if (REGCLASS(Operand[0].m_p->m_idx) == 0x8040) {
            if (REGCLASS(Operand[1].m_p->m_idx) != 0x8040 &&
                (P1MODE(Operand[1].m_p) != 0 || Operand[1].m_size != 3))
                goto second;
            UserOpcode = 0x19e;
        } else {
            if (P1MODE(Operand[0].m_p) != 0 || Operand[0].m_size != 3)
                goto check;
        second:
            if (REGCLASS(Operand[1].m_p->m_idx) != 0x8040)
                goto check;
            UserOpcode = 0x19d;
        }
        iOpClass = 0x39;
        Opcode = UserOpcode;
    }
check:
    if (OperandCount() == 0) {
        ERR(0x96e);
        return;
    }
    if (n > 0 && OperandCheck() == 0) {
        ERR(0x96f);
        return;
    }
    MergeOperands();
    CreateAsmString();
    op_pragma(PRAGMA_ASM);
}
