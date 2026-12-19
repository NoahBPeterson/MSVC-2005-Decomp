// ainline.obj: the inline assembler's operand/instruction state (ClearInstruction, ResetOperand, SetOpcodes,
// AsmPTR/JmpMCode size overrides), symbol and structure-member lookups for operands (AsmSearchSymbol,
// AsmStructOffset, AsmTypeOpr/AsmLengthOpr/AsmSetSize), the __asm entry point inline_assembler and the asm
// diagnostics. c1.dll 0x10a69500-0x10a69c40, 14 rows. Status: src/c1/ainline.md.
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack

#define C1_FILE "ainline.c"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };
enum PRAGMA_TYPE { };
enum MessageNumber { };

class Symbol_t;
class Type_t {
public:
    unsigned short m_flags;                          // +0x00 0x100: derived; 0x400: has a tag symbol
    unsigned short m_quals;
    Type_t const* m_sub;                             // +0x04
    Symbol_t* m_tag;                                 // +0x08 the tag symbol (class/struct/union); array length for arrays
    unsigned long getSizeofAllocation() const;                                              // 0x10a31ac0
    Type_t const* getMostBasicType() const;
    Symbol_t* getCSUTag() const;
    bool isCLRcall() const;                          // 0x10a30ce0
};
struct SymMembers { unsigned char m_pad[0x30]; };
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 2 member, 3, 5 enumerator, 7, 8 function, 9 label
    unsigned char m_pad01[3];
    unsigned char m_f4;                              // +0x04 bit 2: array/pointer-typed variable; bit 4: has asm
    unsigned char m_pad05[0x13];
    Type_t const* m_type;                            // +0x18
    unsigned char m_pad1c[4];
    unsigned long m_flags20;                         // +0x20 low 3 bits: storage class; 0x4000: has `this`
    unsigned long m_value;                           // +0x24 offset of a member
    unsigned char m_pad28[4];
    unsigned char m_f2c;                             // +0x2c bit 5: __asm used
    unsigned char m_pad2d[3];
    void* m_members;                                 // +0x30 a struct tag's member table
};
struct Id_t;

struct s_opnd {                                      // one operand's symbolic part, 12 bytes
    Symbol_t* m_sym;                                 // +0x00
    int m_val;                                       // +0x04
    unsigned char m_b8;                              // +0x08 bit 0: has a type; bit 4: PTR given
    unsigned char m_b9;                              // +0x09 low 6 bits: relocation kind
    unsigned char m_ba, m_bb;
};
struct s_opndinfo {                                  // an operand slot, 0x10 bytes
    s_opnd* m_p;                                     // +0x00
    unsigned char m_size;                            // +0x04 size override (0xf: none)
    unsigned char m_flags;                           // +0x05 bit 0: size given
    unsigned char m_pad06[2];
    int m_c8;                                        // +0x08
    int m_cc;                                        // +0x0c
};
extern s_opndinfo Operand[];                         // 0x10abb298
extern s_opnd g_opnds[];                             // 0x10ab88fc
extern s_opndinfo* pCurrentOperand;                  // 0x10ab9b24
struct s_opcdinfo { int m_class; int m_x; };
extern s_opcdinfo const Opcd[];                      // opcode class table
extern unsigned char const AsmSizeOfPtr[];           // 0x10a71d6e JmpMCode's size per register code
struct PchS_s {
    Symbol_t* m_symLocalSize;                        // +0x00
    Symbol_t* m_symThis;                             // +0x04
    unsigned char m_pad08[0xe8];
    class SymbolTableManager_t* m_symtab;            // +0xf0
};
extern PchS_s PchS;                                  // 0x10a8a4f0
struct PchC_s {
    unsigned char m_pad[0x3b];
    bool m_f3b;                                      // +0x3b /clr
    unsigned char m_pad3c[3];
    bool m_f3f;                                      // +0x3f
};
extern PchC_s PchC;                                  // 0x10a8b2e8
extern Symbol_t* Current_function;                   // 0x10ab5f40
extern unsigned long g_codeFlags;                    // 0x10a8af8c bit 19: inside __asm
extern Id_t* g_idLocalSize;                          // 0x10a8ae90
extern Id_t* g_idThis;                               // 0x10a8aebc
extern Symbol_t* EsuSym;                             // 0x10ab89e4 the struct whose members `.name` looks up
extern bool SawPTR;                                  // 0x10ab6321
extern int AbsPTR;                                   // 0x10abb2f4
extern int NumOperands;                              // 0x10abb2e8
extern int NeedOperand;                              // 0x10abb2f0
extern int SawPeriod;                                // 0x10abb2f8
extern int InBracket;
extern int AddressSizePrefix;
extern int IgnoreNL;                                 // 0x10abb2ec
extern int iOpClass;
extern short Opcode;
extern short UserOpcode;                             // 0x10abb2d8
extern unsigned long opcode_pos;                     // 0x10abb2d4
extern unsigned char BlockScope;                     // 0x10aa54e2

class spId_t { public: Id_t* m_id; spId_t(Id_t* p) : m_id(p) {} };
class SymbolTableManager_t {
public:
    class FoundSymbol_t { public: Symbol_t* m_sym; void* m_scope; };
    FoundSymbol_t* GetSymbol(Id_t* id) const;                                               // 0x10a56e20
    Symbol_t* AsmFindMember(Id_t* id) const;                                                // 0x10a57030
    static Symbol_t* __fastcall AsmLookMember(Symbol_t* esu, Id_t* id);
};
// the diagnostic bracket (an anonymous-namespace class in the original)
class DiagnosticState_t {
public:
    void BeginDiagnostic(Position pos);                                                     // 0x10a50fd0
    void EndDiagnostic();                                                                   // 0x10a51030
};
class TokenStreamStack_pos { public: Position m_pos; };
extern TokenStreamStack_pos tokenInputStack;                                               // 0x10abb560

bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
void __cdecl message_continuation(MessageNumber, ...);                                     // 0x10a50e40
void __fastcall errorVA(Position pos, ErrorNumber n, char* args);                          // 0x10a50790
bool __fastcall warningVA(Position pos, int level, WarningNumber n, char* args);           // 0x10a50af0
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
int __fastcall asm_yyparse();                                                              // 0x10a685a0
Symbol_t* __fastcall get_label(Id_t*);                                                     // 0x10a29970
Symbol_t* __fastcall DefinePartialLabel(spId_t);                                           // 0x10a299c0
void __fastcall enter_label(Symbol_t*);                                                    // 0x10a29910
Symbol_t* __fastcall DefaultSymbol(spId_t id, unsigned char kind, lifetime_e life);        // 0x10a2a240
void __cdecl asm_error(ErrorNumber, ...);
bool __cdecl asm_warning(int, WarningNumber, ...);
int __fastcall AsmContext();
unsigned char __fastcall AsmSetSize(long);
long __fastcall AsmTypeOpr(Symbol_t*);

// @ 0x10a69500
void __fastcall ClearInstruction()
{
    Opcode = 0;
    UserOpcode = 0;
    NumOperands = 0;
    NeedOperand = 0;
    SawPeriod = 0;
    InBracket = 0;
    AddressSizePrefix = 0;
    EsuSym = 0;
    Operand[0].m_size = 0xf;
    Operand[0].m_flags = 0;
    Operand[0].m_p = &g_opnds[0];
    g_opnds[0].m_sym = 0;
    g_opnds[0].m_val = 0;
    g_opnds[0].m_b8 = 0;
    g_opnds[0].m_ba = 0;
    g_opnds[0].m_bb = 0;
    g_opnds[0].m_b9 = 0;
    Operand[0].m_c8 = 0;
    Operand[0].m_cc = 0;
    pCurrentOperand = &Operand[0];
    opcode_pos = 0;
}

// @ 0x10a69590
// regs: i in edx
s_opndinfo* __fastcall ResetOperand(int i)
{
    s_opndinfo* slot = &Operand[i];
    slot->m_p = &g_opnds[i];
    slot->m_size = 0xf;
    slot->m_flags = 0;
    slot->m_p->m_sym = 0;
    slot->m_p->m_val = 0;
    slot->m_p->m_b8 = 0;
    slot->m_p->m_b9 &= 0xc0;
    slot->m_p->m_ba = 0;
    slot->m_p->m_bb = 0;
    slot->m_p->m_b9 &= 0x3f;
    EsuSym = 0;
    slot->m_c8 = 0;
    slot->m_cc = 0;
    return slot;
}

// @ 0x10a695e0
// regs: op in ax
void __fastcall SetOpcodes(short op)
{
    Opcode = op;
    iOpClass = Opcd[op].m_class;
    pCurrentOperand = &Operand[0];
    Operand[0].m_p = &g_opnds[0];
}

// @ 0x10a69610
// regs: size in ecx. `<size> PTR` before an operand
void __fastcall AsmPTR(unsigned char size)
{
    s_opndinfo* cur = pCurrentOperand;
    if ((cur->m_flags & 1) || (cur->m_size = size, size == 0xf)) {
        asm_error((ErrorNumber)0x968, AsmContext());
        cur = pCurrentOperand;
    }
    if (AbsPTR == 0) {
        s_opnd* o = cur->m_p;
        if (o->m_sym != 0) {
            if (o->m_sym == PchS.m_symLocalSize && (o->m_b9 & 0x3f) == 0)
                o->m_b9 = (o->m_b9 & 0xda) | 0x1a;
            cur->m_p->m_b8 &= 0xef;
            cur->m_p->m_b8 |= 0x10;
        }
    }
    cur->m_flags |= 1;
}

// @ 0x10a69690
// regs: code in cx. A far/near jump size override (JMP FAR PTR ...)
void __fastcall JmpMCode(short code)
{
    unsigned char size = AsmSizeOfPtr[code];
    pCurrentOperand->m_flags |= 1;
    pCurrentOperand->m_size = size;
    if (SawPTR == (code == 0x47)) {
        if (SawPTR)
            asm_warning(1, (WarningNumber)0x192);
        else
            asm_warning(1, (WarningNumber)0x193);
    }
}

// @ 0x10a696f0
// regs: sym in ecx. TYPE operator
long __fastcall AsmTypeOpr(Symbol_t* sym)
{
    unsigned char k = sym->m_kind & 0x1f;
    if (k == 7 || k == 8) {
        sym->m_type->getSizeofAllocation();          // (for its diagnostics)
    } else if (k != 9) {
        if (sym->m_f4 & 4)
            return sym->m_type->m_sub->getSizeofAllocation();
        return sym->m_type->getSizeofAllocation();
    }
    return 0xffff;
}

// @ 0x10a69730
// regs: sym in eax. LENGTH operator
long __fastcall AsmLengthOpr(Symbol_t* sym)
{
    int n;
    if ((sym->m_kind & 0x1f) == 9 || (sym->m_f4 & 4) == 0)
        return 1;
    Type_t const* t = sym->m_type;
    Type_t const* a = (t->m_flags & 0x100) ? t : 0;
    n = (int)a->m_tag;
    if (n == 0)
        n = 1;
    return n;
}

// @ 0x10a69760
// regs: n in eax. The size code of a byte count
unsigned char __fastcall AsmSetSize(long n)
{
    if (n <= 10) {
        switch (n) {
        case 1: return 0;
        case 2: return 1;
        case 4: return 2;
        case 6: return 5;
        case 8: return 3;
        case 10: return 4;
        }
    } else {
        if (n == 0xffff)
            return 2;
        if (n == 0xfffe)
            return 5;
    }
    return 0xf;
}

// @ 0x10a697d0
// regs: id in edi (and on the stack). The offset of member `id` of the structure the operand names
long __fastcall AsmStructOffset(Id_t* id)
{
    Symbol_t* sym;
    bool fLook = false;
    if (EsuSym != 0 && EsuSym->m_members != 0) {
        fLook = true;
    } else {
        s_opnd* o = pCurrentOperand->m_p;
        if (o->m_sym != 0 && (o->m_b8 & 1)) {
            Type_t const* t = o->m_sym->m_type;
            while (t->m_flags & 0x100)
                t = t->m_sub;
            if (t->m_flags & 0x400) {
                EsuSym = t->m_tag;
                fLook = true;
            } else {
                EsuSym = 0;
            }
        } else {
            Symbol_t* s = (Symbol_t*)(long)pCurrentOperand->m_cc;
            if (s == 0)
                s = (Symbol_t*)(long)pCurrentOperand->m_c8;
            if (s == 0) {
                EsuSym = 0;
            } else {
                Type_t const* t = s->m_type;
                while (t->m_flags & 0x100)
                    t = t->m_sub;
                EsuSym = (t->m_flags & 0x400) ? t->m_tag : 0;
                if (!(t->m_flags & 0x400))
                    asm_warning(1, (WarningNumber)0x219, s);
                fLook = true;
            }
        }
    }
    if (fLook && EsuSym != 0 && EsuSym->m_members != 0)
        sym = SymbolTableManager_t::AsmLookMember(EsuSym, id);
    else
        sym = PchS.m_symtab->AsmFindMember(id);
    unsigned char k = sym ? (sym->m_kind & 0x1f) : 0;
    if (sym != 0 && k != 0 && k < 0xf && k != 5 && (k == 2 || k == 3) && (sym->m_flags20 & 7) != 3) {
        Type_t const* t = sym->m_type->getMostBasicType();
        if (t->m_flags & 0x400) {
            EsuSym = sym->m_type->getMostBasicType()->getCSUTag();
            return sym->m_value;
        }
        if (k == 2)
            asm_warning(1, (WarningNumber)0x191, sym);
        if ((pCurrentOperand->m_flags & 1) == 0)
            pCurrentOperand->m_size = AsmSetSize(AsmTypeOpr(sym));
        EsuSym = 0;
        return sym->m_value;
    }
    asm_error((ErrorNumber)0x96b);
    return 0;
}

// @ 0x10a69a00
// regs: id in eax, fLabel on the stack
Symbol_t* __fastcall AsmSearchSymbol(Id_t* id, int fLabel)
{
    if (id == g_idLocalSize)
        return PchS.m_symLocalSize;
    if (id == g_idThis) {
        if ((Current_function->m_flags20 & 0x4000) == 0)
            asm_error((ErrorNumber)0x9b6);
        return PchS.m_symThis;
    }
    SymbolTableManager_t::FoundSymbol_t* f = PchS.m_symtab->GetSymbol(id);
    Symbol_t* sym = f ? f->m_sym : 0;
    if (sym == 0) {
        if (fLabel == 0) {
            asm_error((ErrorNumber)0x966, id, AsmContext());
            return DefaultSymbol(spId_t(id), BlockScope, LIFE_0);
        }
        sym = get_label(id);
        if (sym == 0) {
            sym = DefinePartialLabel(spId_t(id));
            enter_label(sym);
            return sym;
        }
    }
    return sym;
}

// @ 0x10a69ae0
int __fastcall AsmContext()
{
    if (NeedOperand != 0)
        return NumOperands + 0x140;
    return 0x143;
}

// @ 0x10a69b00
void __fastcall inline_assembler()
{
    g_codeFlags |= 0x80000;
    Current_function->m_f4 |= 0x10;
    if (PchC.m_f3b && (Current_function->m_f2c & 0x20) == 0) {
        warning(3, (WarningNumber)0x319, "__asm", Current_function);
        if (!PchC.m_f3f && Current_function->m_type->isCLRcall()) {
            DiagnosticState_t d;
            d.BeginDiagnostic(tokenInputStack.m_pos);
            error((ErrorNumber)0xe3c, Current_function);
            message_continuation((MessageNumber)0x19ce);
            d.EndDiagnostic();
        }
        Current_function->m_f2c |= 0x20;
    }
    op_pragma((PRAGMA_TYPE)0x19);
    ClearInstruction();
    IgnoreNL = 1;
    asm_yyparse();
    g_codeFlags &= 0xfff7ffff;
    op_pragma((PRAGMA_TYPE)0x1a);
}

// @ 0x10a69bc0
// regs: n in esi. An error at the opcode's position (or the current one)
void __cdecl asm_error(ErrorNumber n, ...)
{
    char* args = (char*)(&n + 1);
    if (opcode_pos != 0)
        errorVA(*(Position*)&opcode_pos, n, args);
    else
        errorVA(tokenInputStack.m_pos, n, args);
}

// @ 0x10a69c00
// regs: n in ebx, level in eax
bool __cdecl asm_warning(int level, WarningNumber n, ...)
{
    char* args = (char*)(&n + 1);
    if (opcode_pos != 0)
        return warningVA(*(Position*)&opcode_pos, level, n, args);
    return warningVA(tokenInputStack.m_pos, level, n, args);
}
