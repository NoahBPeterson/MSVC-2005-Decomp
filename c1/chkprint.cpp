// chkprint.obj: printf-style format checking (/W3 "format string vs arguments" warning 0x139): CheckPrintf finds the
// format argument of a call to printf, fprintf, sprintf, _snprintf and their _s and w variants, ParsePrintf walks
// the (wide) format string with a small state machine and compares each conversion with the argument's type.
// Status: src/c1/chkprint.md.
#include "c1.h"

#define C1_FILE "chkprint.c"

/* local declarations: to merge into the shared headers */
struct Id_t { unsigned char m_x00[4]; char* m_name; };                                     // +0x04 spelling
class Type_t {
public:
    Type_t const* getMostBasicType() const;                                                // 0x10a05e80
    unsigned short m_flags;                          // +0x00 bit 4: arithmetic; bit 8: derived (pointer ...)
    unsigned short m_mods;                           // +0x02 bit 14 (0x4000): far
};
struct s_tree;
struct PNode {                                       // an expression tree node, as the argument list uses it
    unsigned short m_op;                             // +0x00
    unsigned char m_x02[0x0a];
    PNode* m_next;                                   // +0x0c next argument
    PNode* m_expr;                                   // +0x10 the argument expression (or, for a constant, its value)
    PNode* m_rhs;                                    // +0x14
    unsigned char m_x18[2];
    unsigned char m_f16;                             // (+0x16 bit 0: wide string; overlaps m_x18 in this sketch)
};
struct PchC_s {
    unsigned char m_x00[0x3b];
    bool m_clr;                                      // +0x3b [C 0x10a629f9]
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8
extern int SizeOfDefaultPtr;                                                               // 0x10ab6438
extern signed char sizeof_bt[];                                                            // 0x10a7524c
extern unsigned char PrintfTab[];                    // 0x10a75238 character classes (indexed by the char) and, from +0x20, the state table

enum WarningNumber { };
bool __cdecl warning(int level, WarningNumber, ...);                                       // 0x10a50aa0
Id_t* __fastcall GetIdForString(char const*);                                              // 0x10a06de0
unsigned short* __fastcall UTF8ToW(char const*, lifetime_e);                               // 0x10a09380

void __fastcall ParsePrintf(char*, unsigned short*, s_tree*);                              // 0x10a627e0
void __fastcall CheckPrintf(Id_t*, s_tree*);                                               // 0x10a629e0

#define WARN_FORMAT ((WarningNumber)0x139)

// args: the argument nodes that follow the format; fmt: the wide format string; where: for the message
// @ 0x10a627e0
// regs: args eax, where [esp+4], fmt [esp+8]
void __fastcall ParsePrintf(char* argsIn, unsigned short* fmt, s_tree* where)
{
    PNode* args = (PNode*)argsIn;
    int nargs = 0;
    int state = 0;
    bool shortMod = false;

    while (*fmt) {
        unsigned short c = *fmt++;
        unsigned int cls = (unsigned short)(c - 0x20) < 0x59 ? (PrintfTab[c] & 0xf) : 0;
        state = (signed char)PrintfTab[0x20 + cls * 8 + state] >> 4;
        switch (state) {
        case 1:
            shortMod = false;
            break;
        case 3:
        case 5:
            if (c == '*') {
                args = args->m_next;
                nargs++;
            }
            break;
        case 6:
            if (c == 'I') {
                if (fmt[0] == '6' && fmt[1] == '4') {
                    fmt += 2;
                } else if (fmt[0] == '3' && fmt[1] == '2') {
                    fmt += 2;
                    break;
                }
                shortMod = true;
            } else if (c == 'h') {
                shortMod = true;
            }
            break;
        case 7:
            switch (c) {
            case 'C': case 'E': case 'G': case 'S': case 'Z': case 'c': case 'e': case 'f': case 'g': case 'n': case 's':
                args = args->m_next;
                nargs++;
                break;
            case 'X': case 'd': case 'i': case 'o': case 'p': case 'u': case 'x': {
                Type_t* ty = *(Type_t**)((char*)args->m_expr + 8);
                args = args->m_next;
                nargs++;
                if (c == 'p') {
                    if (ty->m_flags & 0x10) {
                        int size;
                        if (ty->m_mods & 0x4000)
                            size = 8;
                        else
                            size = sizeof_bt[ty->getMostBasicType()->m_flags & 0xf];
                        if (SizeOfDefaultPtr != size)
                            warning(1, WARN_FORMAT, where, (unsigned int)'p', nargs, ty);
                    }
                } else if ((ty->m_flags & 0x100) && !shortMod) {
                    warning(1, WARN_FORMAT, where, (unsigned int)c, nargs, ty);
                }
                break;
            }
            }
            break;
        }
    }
}

// the format argument sits after `skip` arguments of the callee's argument list
// @ 0x10a629e0
// regs: call eax, id [esp+4]
void __fastcall CheckPrintf(Id_t* id, s_tree* callTree)
{
    PNode* call = (PNode*)callTree;
    PNode* last = call;
    while (last->m_rhs)
        last = last->m_rhs;
    PNode* args = last;
    if (PchC.m_clr) {
        PNode* t = last->m_expr;
        if (t->m_op == 0xfe) {
            PNode* u = t->m_expr;
            if (*(int*)((char*)u + 0x10) == 0x216 && *(int*)((char*)u + 0x14) == 0)
                args = last->m_next;
        }
    }
    static struct { Id_t* m_id; int m_skip; } fns[] = {
        { GetIdForString("printf"), 0 },
        { GetIdForString("printf_s"), 0 },
        { GetIdForString("wprintf"), 0 },
        { GetIdForString("wprintf_s"), 0 },
        { GetIdForString("fprintf"), 1 },
        { GetIdForString("fprintf_s"), 1 },
        { GetIdForString("fwprintf"), 1 },
        { GetIdForString("fwprintf_s"), 1 },
        { GetIdForString("sprintf"), 1 },
        { GetIdForString("sprintf_s"), 2 },
        { GetIdForString("swprintf"), 1 },
        { GetIdForString("swprintf_s"), 2 },
        { GetIdForString("_snprintf"), 2 },
        { GetIdForString("_snprintf_s"), 3 },
        { GetIdForString("_snwprintf"), 2 },
        { GetIdForString("_snwprintf_s"), 3 },
    };
    int n = sizeof fns / sizeof fns[0];
    int i;
    for (i = 0; i < n; i++)
        if (fns[i].m_id == id)
            break;
    if (i == n)
        return;
    for (int skip = fns[i].m_skip; skip > 0; skip--)
        args = args->m_next;
    PNode* fmtArg = args->m_expr;
    if (fmtArg->m_op == 0x21 || fmtArg->m_op == 0x1b)
        return;
    while (fmtArg->m_op == 0x20 || fmtArg->m_op == 0xac)
        fmtArg = fmtArg->m_expr;
    if (fmtArg->m_op == 3) {
        char* text = (char*)fmtArg->m_expr;
        bool wide = (*((unsigned char*)fmtArg + 0x16) & 1) != 0;
        s_tree* where = (s_tree*)id->m_name;
        if (wide)
            ParsePrintf((char*)args->m_next, (unsigned short*)text, where);
        else
            ParsePrintf((char*)args->m_next, UTF8ToW(text, LIFE_3), where);
    }
}
