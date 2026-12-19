// alexer.obj: the inline assembler's lexer (__asm blocks): asm_yylex turns the C token stream into asm tokens
// (opcodes, registers, operators), AsmIdentifier classifies an identifier by the opcode and register tables,
// AsmRSearch / AsmOSearch search those tables, AsmDumpComment copies a comment to the /C output, AsmExitEol
// decides whether an end of line ends the __asm. c1.dll 0x10a68fa0-0x10a69500, 6 rows. Status: src/c1/alexer.md.
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack

#define C1_FILE "alexer.c"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };
enum e_token_t { };
class Symbol_t;

struct Id_t {
    Id_t* m_next;                                    // +0x00
    char* m_name;                                    // +0x04
};
union s_lextype {                                    // 0x28 bytes: a token's value
    unsigned int u[10];
    unsigned short us[20];
    __int64 q;
    Id_t* id;
};
C1_SIZE(s_lextype, 0x28);

class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00 the current token lifetime
    int m_pad;
};
class Token : public SAClass<Token, 1> {             // 0x30 bytes
public:
    int m_kind;                                      // +0x00
    int m_pad4;
    s_lextype m_value;                               // +0x08 (Tokstrings_size[kind] bytes are copied out)
    static LifetimeStack tokenLife;                                                         // 0x10a9c8b0
    static s_lextype tmpValueme;                                                            // 0x10a9c8b8
};
class TokenStream {
public:
    virtual Token const* getTokenWorker();           // 0
    virtual Token const* peekToken();                // 1
    virtual void pushToken(Token const* t);          // 2
};
class TokenStreamStack {
public:
    Position m_pos;                                  // +0x00
    TokenStream** m_top;                             // +0x04
    Token const* getToken();                                                                // 0x10a0f930
};
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560

struct s_asminfo {                                   // one row of the opcode / register tables
    unsigned short m_code;
    unsigned short m_x;
};
struct s_asmmap {
    unsigned short m_tok;                            // the token an extended opcode maps to
    unsigned short m_x;
};
extern unsigned char Tokstrings_mvalue[];            // 0x10a76ea0 per-token class (low 6 bits)
extern unsigned int const* Tokstrings_size;          // 0x10a77058 bytes of value each token carries
extern char const** Tokstrings_text;                 // 0x10a8c320
extern short const AsmRIdx[];                        // 0x10a71aa6 first table row for each first letter (+1 at the end)
extern short const AsmOIdx[];                        // 0x10a71b36 same for opcodes
extern char const* const AsmRSearch_Table[];         // 0x10a71c30 register names without their first letter
extern s_asminfo const AsmRSearch_Info[];            // 0x10a71db8
extern char const* const AsmOSearch_Table[];         // opcode names without their first letter
extern s_asminfo const AsmOSearch_Info[];
extern s_asmmap const AsmOpMap[];                    // 0x10a73c2c

extern bool Cflag;                                   // 0x10a8?  /C: keep comments in the asm listing
extern FILE* I_Eoutput;                              // the /E output
extern unsigned long opcode_pos;                     // 0x10abb2d4 position of the current opcode
extern short UserOpcode;                             // 0x10abb2d8
extern int IgnoreNL;                                 // 0x10abb2ec
extern int NeedOperand;                              // 0x10abb2f0
extern int SawPeriod;                                // 0x10abb2f8
extern int CurlyCount;                               // brace depth inside __asm { }
extern Token const* g_pCloseBraceToken;              // 0x10a8a6b8
extern unsigned char Charmap[256];                   // per-character scanner class
extern unsigned char* Current_char;
class SymbolTableManager_t {
public:
    class FoundSymbol_t { public: Symbol_t* m_sym; void* m_scope; };
    FoundSymbol_t* GetSymbol(Id_t* id) const;                                               // 0x10a56e20
};
struct PchS_s { unsigned char m_unk[0xf0]; SymbolTableManager_t* m_symtab; };
extern PchS_s PchS;

Id_t* __fastcall GetIdForString(char const* s);                                            // 0x10a06de0
int __fastcall CmpCaseIns(char const* a, char const* b);                                   // 0x10a34870
void __fastcall skip_NLonly();                                                             // 0x10a?
int __fastcall handle_eos();                                                               // 0x10a0def0
bool __cdecl asm_warning(int level, WarningNumber n, ...);                                 // 0x10a69c00 (ainline.obj)
short __fastcall AsmRSearch(Id_t* id);
short __fastcall AsmOSearch(Id_t* id);
void __fastcall AsmDumpComment();
Token* __fastcall AsmIdentifier(Token* t);

// @ 0x10a68fa0
Token const* __fastcall asm_yylex()
{
    Token const* t;
    for (;;) {
        t = tokenInputStack.getToken();
        if (t == 0)
            fatal((FatalNumber)4);
        if (t->m_kind == 0x36) {                     // a comment
            AsmDumpComment();
            continue;
        }
        if (IgnoreNL != 0) {
            if (t->m_kind == 0x1ab)
                continue;
            IgnoreNL = 0;
        }
        break;
    }
    Token* n = new (Token::tokenLife.m_cur) Token;
    if (n != 0) {
        n->m_kind = t->m_kind;
        memcpy(&n->m_value, &t->m_value, Tokstrings_size[n->m_kind]);
    }
    int k = n->m_kind;
    if ((Tokstrings_mvalue[k] & 0x3f) == 0x2c) {     // an identifier or a keyword spelled as one
        if (k != 2)
            n->m_value.id = GetIdForString(Tokstrings_text[k]);
        n->m_kind = 0x2c;
        return AsmIdentifier(n);
    }
    if (k == 0xb4 && NeedOperand == 0) {
        n->m_kind = 0x30;
        n->m_value.us[0] = 7;
        return n;
    }
    if ((Tokstrings_mvalue[k] & 0x3f) == 0x22) {
        n->m_value.u[0] = k;
        n->m_kind = 0x22;
        return n;
    }
    if ((Tokstrings_mvalue[k] & 0x3f) != 0x21) {
        unsigned char cls = Tokstrings_mvalue[k] & 0x3f;
        n->m_kind = cls;
        if (cls < 0x26)
            n->m_value.us[0] = cls;
        return n;
    }
    // class 0x21: swallow the rest of the line
    for (;;) {
        Token const* x = tokenInputStack.getToken();
        if (x->m_kind == 0x36) {
            AsmDumpComment();
            continue;
        }
        if (x->m_kind == 0x1ab)
            break;
    }
    n->m_value.us[0] = 0x1ab;
    n->m_kind = Tokstrings_mvalue[0x1ab] & 0x3f;
    return n;
}

// @ 0x10a69100
// regs: t in ebx
Token* __fastcall AsmIdentifier(Token* t)
{
    if (NeedOperand == 0) {
        unsigned short op = AsmOSearch(t->m_value.id);
        if (op != 0xffff) {
            opcode_pos = t->m_value.u[1];
            unsigned short v;
            bool fPrefix;
            if (op <= 0x1bc) {
                v = op;
                fPrefix = (unsigned short)(op - 0xb5) <= 3;
            } else if ((unsigned short)(op - 0x1bd) <= 0xf3) {
                v = AsmOpMap[(short)op].m_tok;
                fPrefix = (unsigned short)(op - 0x1bd) <= 1;
            } else {
                t->m_value.us[0] = op;
                t->m_kind = 0x31;
                return t;
            }
            UserOpcode = op;
            t->m_value.us[0] = v;
            t->m_kind = fPrefix ? 0x2f : 0x30;
            return t;
        }
        if (AsmRSearch(t->m_value.id) != -1)
            asm_warning(1, (WarningNumber)0x195, t->m_value.id);
    } else if (SawPeriod == 0) {
        unsigned short r = AsmRSearch(t->m_value.id);
        if (r != 0xffff) {
            if (r <= 0x3d) {
                t->m_value.us[0] = r;
                t->m_kind = 0x27;
                return t;
            }
            if ((unsigned short)(r - 0x3e) <= 8) {
                t->m_value.us[0] = r;
                t->m_kind = 0x28;
                return t;
            }
            if ((unsigned short)(r - 0x47) <= 2) {
                t->m_value.us[0] = r;
                t->m_kind = 0x29;
                return t;
            }
            t->m_kind = (unsigned char)(r - 0x49);
            t->m_value.us[0] = (unsigned char)(r - 0x49);
            return t;
        }
        if (AsmOSearch(t->m_value.id) != -1)
            asm_warning(1, (WarningNumber)0x195, t->m_value.id);
        SymbolTableManager_t::FoundSymbol_t* f = PchS.m_symtab->GetSymbol(t->m_value.id);
        unsigned char* sym = f ? (unsigned char*)f->m_sym : 0;
        if (sym != 0 && (sym[0] & 0x1f) == 5) {      // an enumerator: its value is a constant operand
            Token::tmpValueme.q = *(int*)(sym + 0x24);
            t->m_kind = 0x2e;
            t->m_value = Token::tmpValueme;
            return t;
        }
    }
    return t;
}

// @ 0x10a692c0
// regs: id in eax. The register's code, or -1
short __fastcall AsmRSearch(Id_t* id)
{
    char c = id->m_name[0];
    if (c == '$' || c < 0)
        return -1;
    int lc = tolower(c);
    char const* const* p = AsmRSearch_Table + AsmRIdx[lc];
    char const* const* end = AsmRSearch_Table + AsmRIdx[lc + 1];
    for (; p != end; p++) {
        if (CmpCaseIns(id->m_name + 1, *p) == 0)
            return AsmRSearch_Info[p - AsmRSearch_Table].m_code;
    }
    return -1;
}

// @ 0x10a69350
// regs: id in eax. The opcode's code, or -1
short __fastcall AsmOSearch(Id_t* id)
{
    char c = id->m_name[0];
    if (c == '$' || c < 0)
        return -1;
    int lc = tolower(c);
    char const* const* p = AsmOSearch_Table + AsmOIdx[lc];
    char const* const* end = AsmOSearch_Table + AsmOIdx[lc + 1];
    for (; p != end; p++) {
        if (CmpCaseIns(id->m_name + 1, *p) == 0)
            return AsmOSearch_Info[p - AsmOSearch_Table].m_code;
    }
    return -1;
}

// @ 0x10a693e0
// A comment inside __asm: with /C copy it to the listing, else skip it
void __fastcall AsmDumpComment()
{
    if (!Cflag) {
        skip_NLonly();
        return;
    }
    fwrite(";", 2, 1, I_Eoutput);
    for (;;) {
        unsigned char c = *Current_char;
        unsigned char cls = Charmap[c];
        unsigned char* next = Current_char + 1;
        if (cls == 0) {
            Current_char = next;
            handle_eos();
            continue;
        }
        if (cls == 1) {
            Current_char = next;
            if (c == 0xd)
                continue;
        } else if (cls == 5) {
            return;
        }
        Current_char = next;
        putc(c, I_Eoutput);
    }
}

// @ 0x10a69480
// regs: tok in eax. Does this token end the __asm? (an end of line, or the closing brace)
int __fastcall AsmExitEol(e_token_t tok)
{
    for (;;) {
        if ((int)tok < 0x15) {
            if ((int)tok == 0x14) {                  // '}'
                CurlyCount--;
                if (CurlyCount != 0) {
                    if (CurlyCount >= 0)
                        return 0;
                    (*tokenInputStack.m_top)->pushToken(g_pCloseBraceToken);
                    CurlyCount = 0;
                }
                return 1;
            }
            if ((int)tok == 0)
                fatal((FatalNumber)4);
            if ((int)tok == 10)
                return 0;
        } else if ((int)tok == 0x1ab) {              // end of line
            return CurlyCount == 0;
        }
        tok = (e_token_t)tokenInputStack.getToken()->m_kind;
    }
}
