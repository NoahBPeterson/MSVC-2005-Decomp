// iccLINE.obj: the __LINE__ macro: its text as the scanner sees it (szCanExpand__LINE__) and, for Edit and Continue,
// the static variable that holds the current line (emit__LINE__Var).
// Status: src/c1/iccLINE.md.
#include "c1.h"

#define C1_FILE "iccLINE.c"

/* local declarations: to merge into the shared headers */
class Symbol_t;
class Declarator_t;
struct s_tree {
    unsigned char m_x00[6];
    unsigned char m_f6;                              // +0x06 0x80: constant zero
};
struct Id_t { unsigned char m_x00[4]; char* m_name; };                                     // +0x04 spelling

// the line-number readers of tokenInputStack / CurFuncStartPos (c1.h's classes cannot be extended)
class TokenStreamStackExt {
public:
    long getCurrentLineNumber() const;                                                     // 0x10a09340
};
class PositionExt {
public:
    long getLineNumber() const;                                                            // 0x10a09600 (this in eax)
    unsigned long m_pos;
};
class PositionGenerator_t {
public:
    struct PositionMapItem_t {
        unsigned long m_first;                       // +0x00 first position of the range
        unsigned long m_second;                      // +0x04 the line it maps to
        unsigned long m_third;
    };
    class PositionMap_t {
    public:
        PositionMapItem_t* findPosition(unsigned long pos) const;                          // 0x10a0e9d0
        unsigned long m_x00[3];
        PositionMapItem_t m_last;                    // +0x0c the last range found (0x10a8b2c4)
    };
};
extern PositionGenerator_t::PositionMap_t ThePositionMap;                                  // 0x10a8b2b8
extern PositionExt CurFuncStartPos;                                                        // 0x10abc5c0
extern bool g_fEditAndContinueNeeds__LINE__Var;                                            // 0x10a8bcd3
extern bool EncLineActive;                                                                 // 0x10a8bc89
extern unsigned char Lex_level;                                                            // 0x10aa54e1
extern unsigned char Reuse_1[];                                                            // 0x10ab1d60
extern Symbol_t* Current_var_being_defined;                                                // 0x10ab5f3c
extern Symbol_t* Current_function;                                                         // 0x10ab5f40
extern Symbol_t* Base_symbol;                                                              // 0x10ab6018
extern Symbol_t* LineVarSymbol;                                                            // 0x10a8ad38
extern Id_t* LineVarId;                                                                    // 0x10a8aec0
extern unsigned int PragmaFlags8c;                   // 0x10a8af8c bit 4, bit 13
extern unsigned int PragmaFlags90;                   // 0x10a8af90 bit 22

class Symbol_t {
public:
    unsigned char m_x00[3];
    unsigned char m_f3;                              // +0x03 bit 3, bits 0-1
    unsigned char m_x04[0x1c];
    unsigned int m_sc;                               // +0x20 low 3 bits: storage class; bit 8
};

void __fastcall Line_helper_10a62340(bool);                                                // 0x10a62340 (also iccLINE.obj)
void __fastcall Line_helper_10a62500();                                                    // 0x10a62500 (also iccLINE.obj)
Symbol_t* __fastcall setup_init(Symbol_t*);                                                // 0x10a2ee40
s_tree* __fastcall BuildCintNoTTZero(long);                                                // 0x10a23440
void __fastcall InternalSimpleInit(Symbol_t*, s_tree*, Declarator_t*, unsigned int);       // 0x10a2ef30
void __fastcall FlushStringInits();                                                        // 0x10a3d8b0

char* __fastcall szCanExpand__LINE__();                                                    // 0x10a62630
void __fastcall emit__LINE__Var();                                                         // 0x10a626f0

// @ 0x10a62630
char* __fastcall szCanExpand__LINE__()
{
    TokenStreamStackExt* tss = (TokenStreamStackExt*)&tokenInputStack;
    unsigned long pos = *(unsigned long*)&tokenInputStack;

    if (EncLineActive && Current_function && !(PragmaFlags8c & 0x10) && !(PragmaFlags8c & 0x2000)) {
        // Edit and Continue: the expansion reads the line variable: "<5>(name+delta)@line<6>"
        Line_helper_10a62500();
        long cur = tss->getCurrentLineNumber();
        long start = CurFuncStartPos.getLineNumber();
        long cur2 = tss->getCurrentLineNumber();
        format((char*)Reuse_1, "%c(%s+%d)@%d%c", 0x81, 5, LineVarId->m_name, cur2 - start, cur, 6);
        g_fEditAndContinueNeeds__LINE__Var = true;
        return (char*)Reuse_1;
    }
    PositionGenerator_t::PositionMapItem_t* item;
    if (ThePositionMap.m_last.m_first == pos)
        item = &ThePositionMap.m_last;
    else
        item = ThePositionMap.findPosition(pos);
    format((char*)Reuse_1, "%d", 0x81, (long)(item->m_second - item->m_first) + (long)pos);
    return (char*)Reuse_1;
}

// @ 0x10a626f0
void __fastcall emit__LINE__Var()
{
    unsigned int sc = Current_function->m_sc;
    bool isStatic = (((sc & 0x100) && (sc & 7) == 3) || (sc & 7) == 3);
    Line_helper_10a62340(isStatic);
    LineVarSymbol = setup_init(LineVarSymbol);

    unsigned long pos = CurFuncStartPos.m_pos;
    PositionGenerator_t::PositionMapItem_t* item;
    if (ThePositionMap.m_last.m_first == pos)
        item = &ThePositionMap.m_last;
    else
        item = ThePositionMap.findPosition(pos);
    long line = (long)(item->m_second - item->m_first) + (long)pos;
    s_tree* t = BuildCintNoTTZero(line);
    if (line == 0)
        t->m_f6 |= 0x80;
    Symbol_t* sym = LineVarSymbol;
    Current_var_being_defined = sym;
    if (sym)
        InternalSimpleInit(sym, t, 0, 0);
    Base_symbol = 0;
    if (PragmaFlags90 & 0x400000) {
        PragmaFlags90 &= ~0x400000u;
        sym->m_f3 &= 0xf7;
    }
    FlushStringInits();
    Current_var_being_defined = 0;
    if (Lex_level && sym)
        sym->m_f3 &= 0xfc;
}
