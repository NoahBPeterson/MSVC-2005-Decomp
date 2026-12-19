// p0expr.obj of c1.dll (0x10a01020 to 0x10a01d90, 3,302 bytes): the preprocessor's #if/#elif constant-expression
// evaluator. do_constexpr runs a recursive-descent parser over the token stream (nextis tests/consumes the next token,
// binary operators go orelse > andif > or > xor > and > eqset > relation > shift > plus > mult > prim > constant), and
// p0eval folds each operator over 64-bit values held in 16-byte s_tree0 nodes from heap 5. The module also holds
// VirtualHeap::AllocEven (shared by everything; defined in c1.h) and freemem. Status: src/c1/p0expr.md.
#define C1_FILE "p0expr.c"
#define TokenStreamStack c1h_TokenStreamStack          // c1.h's one-member stand-ins; a full class is below
#define tokenInputStack c1h_tokenInputStack
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack

/* local declarations: to merge into the shared headers */

enum e_token_t { };
enum WarningNumber { WARNING_MAX = 0x7fffffff };
#define WARN(n) ((WarningNumber)(n))
struct Id_t;

struct s_tree0 {                                     // a preprocessor expression value, 0x10 bytes from heap 5
    unsigned short m_type;                           // +0x00 basic type: 0x13 / 0x14 int, bit 14 unsigned
    unsigned char m_pad2[6];
    unsigned long m_lo;                              // +0x08 the 64-bit value
    unsigned long m_hi;                              // +0x0c
};
C1_SIZE(s_tree0, 0x10);

class Token {                                        // only what nextis reads
public:
    e_token_t m_kind;                                // +0x00
    int m_pad4;
    union {                                          // +0x08
        Id_t* m_id;                                  //   an identifier
        unsigned short* m_ctype;                     //   a constant: its type word
    };
    int m_pad0c;
    unsigned long m_lo;                              // +0x10 a constant's value
    unsigned long m_hi;                              // +0x14
};
class TokenStreamStack {                             // tokenInputStack
public:
    Position m_pos;                                  // +0x00
    void* m_top;                                     // +0x04
    Token const* getToken();                                                                // 0x10a0f930
};
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560

extern e_token_t const Tokstrings_token[];                                                 // 0x10a75868 token kind -> class (2 id, 0x21 constant)
extern char const PPifel_str[];                                                            // 0x10a7a7c4 "#if/#elif"
extern signed char sizeof_bt[16];                                                          // 0x10a7524c
extern Id_t* g_idDefined;                                                                  // 0x10a8ae5c
extern bool g_fCxxComments;                                                                // 0x10a8b2ec
extern bool g_fFlagB2F0;                                                                   // 0x10a8b2f0
extern e_token_t Currtok;                                                                  // 0x10a8be08
extern int Parencnt;                                                                       // 0x10a8be0c
extern int iHasValue;                                                                      // 0x10a8cf68
extern s_tree0 Currval;                                                                    // 0x10a8cf70
extern Id_t* pCurId;                                                                       // 0x10ab5f44
struct Id_t { unsigned char m_x0[4]; char* m_name; };                                      // +0x04 spelling

bool __cdecl warning(int, WarningNumber, ...);                                             // 0x10a50aa0
int __fastcall do_defined(Id_t*);                                                          // 0x10a16b10

// p0expr.obj
int __fastcall nextis(e_token_t);
s_tree0* __fastcall p0eval(e_token_t, s_tree0*, s_tree0*);
__int64 __fastcall do_constexpr();
s_tree0* __fastcall constexpr();
s_tree0* __fastcall orelse();
s_tree0* __fastcall andif();
s_tree0* __fastcall or();
s_tree0* __fastcall xor();
s_tree0* __fastcall and();
s_tree0* __fastcall eqset();
s_tree0* __fastcall relation();
s_tree0* __fastcall shift();
s_tree0* __fastcall plus();
s_tree0* __fastcall mult();
s_tree0* __fastcall prim();
s_tree0* __fastcall constant();
void __fastcall freemem(lifetime_e);

// the operators' token numbers (the scanner's; names ours)
enum {
    T_AND = 0xc, T_ANDAND = 0xd, T_COLON = 0xf, T_NOT = 0x11, T_MINUS = 0x16, T_STAR = 0x17, T_OR = 0x18,
    T_OROR = 0x19, T_PLUS = 0x1a, T_QUEST = 0x1b, T_TILDE = 0x1c, T_XOR = 0x1d, T_NUM = 0x21, T_SLASH = 0x23,
    T_PERCENT = 0x24, T_LPAREN = 0x34, T_RPAREN = 0x35, T_EQ = 0xdf, T_NE = 0xe0, T_GT = 0xe1, T_GE = 0xe2,
    T_LT = 0xe3, T_LE = 0xe4, T_SHL = 0xee, T_SHR = 0xef, T_UMINUS = 0xf5, T_UPLUS = 0x100,
    T_END = 0xd9, T_NEXT = 0x101                     // Currtok: end of input / the next token is not read yet
};

// @ 0x10a01020
int __fastcall nextis(e_token_t want)
{
    if (Currtok == T_END)
        return 0;
    if (Currtok == T_NEXT) {
        Token const* t = tokenInputStack.getToken();
        e_token_t k = t->m_kind;
        if ((int)Tokstrings_token[k] == 2) {
            // an identifier: `defined` evaluates its operand, any other name is 0
            if (memcmp(pCurId->m_name, "defined", 8) == 0) {
                int v = (t->m_id == g_idDefined) ? do_defined(t->m_id) : 0;
                Currval.m_lo = v;
                Currval.m_hi = v >> 31;
            } else {
                Currval.m_lo = 0;
                Currval.m_hi = 0;
                if (iHasValue == 0 && memcmp(pCurId->m_name, "__STDC__", 9) != 0)
                    warning(4, WARN(0x29c), pCurId, PPifel_str);
            }
            Currval.m_type = 0x13;
        } else if ((int)Tokstrings_token[k] == 0x21) {
            Currval.m_type = *t->m_ctype;
            if (!(Currval.m_type & 0x10))
                fatal_varargs((FatalNumber)0x11);
            Currval.m_lo = t->m_lo;
            Currval.m_hi = t->m_hi;
        } else {
            if (want == k)
                return 1;
            Currtok = k;
            return 0;
        }
        if (want != T_NUM) {
            Currtok = (e_token_t)T_NUM;
            return 0;
        }
    } else {
        if (want != Currtok)
            return 0;
        Currtok = (e_token_t)T_NEXT;
    }
    return 1;
}

// @ 0x10a01170
// regs: b ecx (null for unary operators), a esi (the result), op [esp+4]
s_tree0* __fastcall p0eval(e_token_t op, s_tree0* a, s_tree0* b)
{
    unsigned short ta = a->m_type;
    bool uns = (ta & 0x4000) || (b && (b->m_type & 0x4000));
    signed char size = sizeof_bt[ta & 0xf];
    if (b && sizeof_bt[b->m_type & 0xf] > size)
        size = sizeof_bt[b->m_type & 0xf];
    if (size == 1)
        uns = false;
    switch ((int)op) {
    case T_AND:
        a->m_lo &= b->m_lo;
        a->m_hi &= b->m_hi;
        break;
    case T_ANDAND:
        a->m_lo = ((a->m_lo | a->m_hi) != 0 && (b->m_lo | b->m_hi) != 0) ? 1 : 0;
        a->m_hi = 0;
        uns = false;
        break;
    case T_NOT:
        a->m_lo = ((a->m_lo | a->m_hi) == 0) ? 1 : 0;
        a->m_hi = 0;
        uns = false;
        break;
    case T_MINUS: {
        __int64 v = (__int64)(((unsigned __int64)a->m_hi << 32) | a->m_lo) -
                    (__int64)(((unsigned __int64)b->m_hi << 32) | b->m_lo);
        a->m_lo = (unsigned long)v;
        a->m_hi = (unsigned long)(v >> 32);
        break;
    }
    case T_STAR: {
        __int64 v = (__int64)(((unsigned __int64)a->m_hi << 32) | a->m_lo) *
                    (__int64)(((unsigned __int64)b->m_hi << 32) | b->m_lo);
        a->m_lo = (unsigned long)v;
        a->m_hi = (unsigned long)(v >> 32);
        break;
    }
    case T_OR:
        a->m_lo |= b->m_lo;
        a->m_hi |= b->m_hi;
        break;
    case T_OROR:
        a->m_lo = ((a->m_lo | a->m_hi) == 0 && (b->m_lo | b->m_hi) == 0) ? 0 : 1;
        a->m_hi = 0;
        uns = false;
        break;
    case T_PLUS: {
        unsigned __int64 v = (((unsigned __int64)a->m_hi << 32) | a->m_lo) +
                             (((unsigned __int64)b->m_hi << 32) | b->m_lo);
        a->m_lo = (unsigned long)v;
        a->m_hi = (unsigned long)(v >> 32);
        break;
    }
    case T_TILDE:
        a->m_lo = ~a->m_lo;
        a->m_hi = ~a->m_hi;
        break;
    case T_XOR:
        a->m_lo ^= b->m_lo;
        a->m_hi ^= b->m_hi;
        break;
    case T_SLASH:
    case T_PERCENT: {
        unsigned __int64 y = ((unsigned __int64)b->m_hi << 32) | b->m_lo;
        if (y == 0) {
            if (iHasValue == 0)
                error((ErrorNumber)0x84c);
            break;
        }
        unsigned __int64 x = ((unsigned __int64)a->m_hi << 32) | a->m_lo;
        unsigned __int64 r;
        if (op == T_SLASH)
            r = uns ? x / y : (unsigned __int64)((__int64)x / (__int64)y);
        else
            r = uns ? x % y : (unsigned __int64)((__int64)x % (__int64)y);
        a->m_lo = (unsigned long)r;
        a->m_hi = (unsigned long)(r >> 32);
        break;
    }
    case T_EQ:
        a->m_lo = (a->m_lo == b->m_lo && a->m_hi == b->m_hi) ? 1 : 0;
        a->m_hi = 0;
        uns = false;
        break;
    case T_NE:
        a->m_lo = (a->m_lo != b->m_lo || a->m_hi != b->m_hi) ? 1 : 0;
        a->m_hi = 0;
        uns = false;
        break;
    case T_GT: {
        bool r = uns ? (((unsigned __int64)a->m_hi << 32 | a->m_lo) > ((unsigned __int64)b->m_hi << 32 | b->m_lo))
                     : (((__int64)a->m_hi << 32 | a->m_lo) > ((__int64)b->m_hi << 32 | b->m_lo));
        a->m_lo = r;
        a->m_hi = 0;
        uns = false;
        break;
    }
    case T_GE: {
        bool r = uns ? (((unsigned __int64)a->m_hi << 32 | a->m_lo) >= ((unsigned __int64)b->m_hi << 32 | b->m_lo))
                     : (((__int64)a->m_hi << 32 | a->m_lo) >= ((__int64)b->m_hi << 32 | b->m_lo));
        a->m_lo = r;
        a->m_hi = 0;
        uns = false;
        break;
    }
    case T_LT: {
        bool r = uns ? (((unsigned __int64)a->m_hi << 32 | a->m_lo) < ((unsigned __int64)b->m_hi << 32 | b->m_lo))
                     : (((__int64)a->m_hi << 32 | a->m_lo) < ((__int64)b->m_hi << 32 | b->m_lo));
        a->m_lo = r;
        a->m_hi = 0;
        uns = false;
        break;
    }
    case T_LE: {
        bool r = uns ? (((unsigned __int64)a->m_hi << 32 | a->m_lo) <= ((unsigned __int64)b->m_hi << 32 | b->m_lo))
                     : (((__int64)a->m_hi << 32 | a->m_lo) <= ((__int64)b->m_hi << 32 | b->m_lo));
        a->m_lo = r;
        a->m_hi = 0;
        uns = false;
        break;
    }
    case T_SHL: {
        // the result keeps the left operand's signedness (plain char/unsigned semantics when the switches ask for it)
        uns = ((ta & 0x4000) || (!g_fCxxComments && g_fFlagB2F0 && (ta & 0x1fff) == 0x11 && !(ta & 0x2000)));
        unsigned __int64 v = (((unsigned __int64)a->m_hi << 32) | a->m_lo) << (unsigned char)b->m_lo;
        a->m_lo = (unsigned long)v;
        a->m_hi = (unsigned long)(v >> 32);
        break;
    }
    case T_SHR:
        if ((ta & 0x4000) ||
            (!g_fCxxComments && g_fFlagB2F0 && (ta & 0x1fff) == 0x11 && !(ta & 0x2000))) {
            uns = true;
            unsigned __int64 v = (((unsigned __int64)a->m_hi << 32) | a->m_lo) >> (unsigned char)b->m_lo;
            a->m_lo = (unsigned long)v;
            a->m_hi = (unsigned long)(v >> 32);
        } else {
            uns = false;
            __int64 v = (__int64)(((unsigned __int64)a->m_hi << 32) | a->m_lo) >> (unsigned char)b->m_lo;
            a->m_lo = (unsigned long)v;
            a->m_hi = (unsigned long)(v >> 32);
        }
        break;
    case T_UMINUS: {
        long hi = -(long)(a->m_hi + (a->m_lo != 0));
        a->m_lo = -(long)a->m_lo;
        a->m_hi = hi;
        break;
    }
    case T_UPLUS:
        break;
    }
    a->m_type = 0x14;
    if (uns)
        a->m_type = 0x4014;
    return a;
}

// @ 0x10a01740
__int64 __fastcall do_constexpr()
{
    Parencnt = 0;
    Currtok = (e_token_t)T_NEXT;
    s_tree0* v = constexpr();
    if (Currtok == T_RPAREN) {
        if (Parencnt-- == 0)
            fatal_varargs((FatalNumber)0xc, 0x28);
    } else if (Currtok != T_END) {
        warning(1, WARN(0x43), PPifel_str);
    }
    if (Parencnt > 0)
        fatal_varargs((FatalNumber)0xc, 0x29);
    __int64 r = *(__int64*)&v->m_lo;
    HeapManager::ActiveHeaps[5].Reset();
    return r;
}

// @ 0x10a017d0
s_tree0* __fastcall constexpr()
{
    s_tree0* cond = orelse();
    if (nextis((e_token_t)T_QUEST)) {
        s_tree0* t = orelse();
        if (!nextis((e_token_t)T_COLON))
            fatal_varargs((FatalNumber)0x11);
        s_tree0* f = orelse();
        return (cond->m_lo != 0 || cond->m_hi != 0) ? t : f;
    }
    return cond;
}

// @ 0x10a01820
s_tree0* __fastcall orelse()
{
    int saved = iHasValue;
    s_tree0* e = andif();
    while (nextis((e_token_t)T_OROR)) {
        if (e->m_lo != 0 || e->m_hi != 0)
            iHasValue++;
        s_tree0* r = andif();
        e = p0eval((e_token_t)T_OROR, e, r);
    }
    iHasValue = saved;
    return e;
}

// @ 0x10a01880
s_tree0* __fastcall andif()
{
    int saved = iHasValue;
    s_tree0* e = or();
    while (nextis((e_token_t)T_ANDAND)) {
        if (e->m_lo == 0 && e->m_hi == 0)
            iHasValue++;
        s_tree0* r = or();
        e = p0eval((e_token_t)T_ANDAND, e, r);
    }
    iHasValue = saved;
    return e;
}

// @ 0x10a018e0
s_tree0* __fastcall or()
{
    s_tree0* e = xor();
    while (nextis((e_token_t)T_OR)) {
        s_tree0* r = and();
        while (nextis((e_token_t)T_XOR)) {
            s_tree0* r2 = and();
            r = p0eval((e_token_t)T_XOR, r, r2);
        }
        e = p0eval((e_token_t)T_OR, e, r);
    }
    return e;
}

// @ 0x10a01940
s_tree0* __fastcall xor()
{
    s_tree0* e = and();
    while (nextis((e_token_t)T_XOR)) {
        s_tree0* r = and();
        e = p0eval((e_token_t)T_XOR, e, r);
    }
    return e;
}

// @ 0x10a01980
s_tree0* __fastcall and()
{
    s_tree0* e = eqset();
    while (nextis((e_token_t)T_AND)) {
        s_tree0* r = relation();
        if (nextis((e_token_t)T_EQ)) {
            s_tree0* r2 = relation();
            p0eval((e_token_t)T_EQ, r, r2);
        } else if (nextis((e_token_t)T_NE)) {
            s_tree0* r2 = relation();
            p0eval((e_token_t)T_NE, r, r2);
        }
        e = p0eval((e_token_t)T_AND, e, r);
    }
    return e;
}

// @ 0x10a01a10
s_tree0* __fastcall eqset()
{
    s_tree0* e = relation();
    if (nextis((e_token_t)T_EQ)) {
        s_tree0* r = relation();
        return p0eval((e_token_t)T_EQ, e, r);
    }
    if (nextis((e_token_t)T_NE)) {
        s_tree0* r = relation();
        return p0eval((e_token_t)T_NE, e, r);
    }
    return e;
}

// @ 0x10a01a70
s_tree0* __fastcall relation()
{
    s_tree0* e = shift();
    if (nextis((e_token_t)T_LT)) {
        s_tree0* r = shift();
        return p0eval((e_token_t)T_LT, e, r);
    }
    if (nextis((e_token_t)T_GT)) {
        s_tree0* r = shift();
        return p0eval((e_token_t)T_GT, e, r);
    }
    if (nextis((e_token_t)T_LE)) {
        s_tree0* r = shift();
        return p0eval((e_token_t)T_LE, e, r);
    }
    if (nextis((e_token_t)T_GE)) {
        s_tree0* r = shift();
        return p0eval((e_token_t)T_GE, e, r);
    }
    return e;
}

// @ 0x10a01b00
s_tree0* __fastcall shift()
{
    s_tree0* e = plus();
    for (;;) {
        if (nextis((e_token_t)T_SHR)) {
            s_tree0* r = plus();
            e = p0eval((e_token_t)T_SHR, e, r);
        } else if (nextis((e_token_t)T_SHL)) {
            s_tree0* r = plus();
            e = p0eval((e_token_t)T_SHL, e, r);
        } else {
            break;
        }
    }
    return e;
}

// @ 0x10a01b50
s_tree0* __fastcall plus()
{
    s_tree0* e = mult();
    for (;;) {
        if (nextis((e_token_t)T_PLUS)) {
            s_tree0* r = mult();
            e = p0eval((e_token_t)T_PLUS, e, r);
        } else if (nextis((e_token_t)T_MINUS)) {
            s_tree0* r = mult();
            e = p0eval((e_token_t)T_MINUS, e, r);
        } else {
            break;
        }
    }
    return e;
}

// @ 0x10a01ba0
s_tree0* __fastcall mult()
{
    s_tree0* e = prim();
    for (;;) {
        if (nextis((e_token_t)T_STAR)) {
            s_tree0* r = prim();
            e = p0eval((e_token_t)T_STAR, e, r);
        } else if (nextis((e_token_t)T_SLASH)) {
            s_tree0* r = prim();
            e = p0eval((e_token_t)T_SLASH, e, r);
        } else if (nextis((e_token_t)T_PERCENT)) {
            s_tree0* r = prim();
            e = p0eval((e_token_t)T_PERCENT, e, r);
        } else {
            break;
        }
    }
    return e;
}

// @ 0x10a01c00
s_tree0* __fastcall prim()
{
    if (nextis((e_token_t)T_NOT))
        return p0eval((e_token_t)T_NOT, prim(), 0);
    if (nextis((e_token_t)T_TILDE))
        return p0eval((e_token_t)T_TILDE, prim(), 0);
    if (nextis((e_token_t)T_PLUS))
        return p0eval((e_token_t)T_UPLUS, prim(), 0);
    if (nextis((e_token_t)T_MINUS))
        return p0eval((e_token_t)T_UMINUS, prim(), 0);
    return constant();
}

// @ 0x10a01c90
// regs: ecx
s_tree0* __fastcall constant()
{
    if (nextis((e_token_t)T_LPAREN)) {
        Parencnt++;
        s_tree0* e = constexpr();
        if (!nextis((e_token_t)T_RPAREN))
            fatal_varargs((FatalNumber)0xc, 0x29);
        Parencnt--;
        return e;
    }
    if (!nextis((e_token_t)T_NUM))
        fatal_varargs((FatalNumber)0x11);
    s_tree0* n = (s_tree0*)HeapManager::ActiveHeaps[5].AllocEvenInl(sizeof(s_tree0));
    *n = Currval;
    return n;
}

// @ 0x10a01d40
// VirtualHeap::AllocEven is defined in c1.h (inline in the class); the linker placed its out-of-line copy here.

// @ 0x10a01d70
// regs: life eax
void __fastcall freemem(lifetime_e life)
{
    HeapManager::ActiveHeaps[life].Reset();
}
