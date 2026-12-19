// p0scan.obj: the C front end's lexical helpers: string and character constants (str_const, char_const, escape,
// PreprocessString), numeric constants (getnum, get_real, CheckInteger and the constant-type chooser functions),
// newline and comment handling (do_newline, checknl, the comment dumpers), the string buffer guard
// (CheckStringBuffer) and a few conversions (ANSIToW, ConvertWideCharToANSI, convertPrefixedString).
// c1.dll 0x10a16f30-0x10a19c62, 32 rows. Status: src/c1/p0scan.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
//
// c1.h's Position / TokenStreamStack are too small for this module (Position needs a constructor for the static
// local in CheckStringBuffer, the stack needs its top node): rename them for the include, declare the real ones below.
#define Position Position_c1h
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef Position
#undef TokenStreamStack
#undef tokenInputStack

#define C1_FILE "p0scan.c"

/* local declarations: to merge into the shared headers */

enum e_token_t { TOK_NONE = 0 };
enum StringType_e { STRTYPE_NARROW = 0, STRTYPE_WIDE = 1 };
enum PchXState_t { PCHXSTATE_NONE = 0 };
enum PRAGMA_TYPE { PRAGMA_NONE = 0 };
enum WarningNumber { WARNING_NONE = 0 };
enum MessageNumber { MESSAGE_NONE = 0 };

#define ERR(n, ...) error((ErrorNumber)(n), ##__VA_ARGS__)
#define WARN(l, n, ...) warning((l), (WarningNumber)(n), ##__VA_ARGS__)
#define FATAL_VA(n, ...) fatal_varargs((FatalNumber)(n), ##__VA_ARGS__)

class Symbol_t;
class Type_t;
class Token;
struct Id_t;
struct s_tree;
struct s_defn;
struct rcon;

// A position in the source: a line number for the scanner (4 bytes). The constructor gives CheckStringBuffer's
// static local its guard.
class Position {
public:
    Position() : m_p(0) {}
    Position(unsigned int p) : m_p(p) {}
    bool operator!=(Position const& o) const { return m_p != o.m_p; }
    unsigned int m_p;
};

// A string token value (s_lextype +0): text, byte count (with the terminator) and a flag word (bit 0: wide).
struct s_string {
    char* m_text;                                    // +0x00
    unsigned short m_len;                            // +0x04
    unsigned short m_flags;                          // +0x06 bit 0 = wide
};
C1_SIZE(s_string, 8);

// An identifier; when it spells a string prefix (L, u8, ...) its text is held at +0x10 [C 0x10a17570]
struct Id_t {
    unsigned char m_unk00[0x10];
    s_string m_str;                                  // +0x10
};

struct s_realt {                                     // an 80-bit real in 12 bytes
    unsigned long w[3];
};
extern s_realt Realt_const0;                         // 0x10a8bd50 (zero)

class Type_t {
public:
    unsigned short m_flags;                          // +0x00 0x11 char, 0x12 short, 0x13 int, 0x14 long, 0x100 derived
    unsigned short m_quals;                          // +0x02 low 3 bits of the first byte: calling convention
    Type_t const* m_base;                            // +0x04
};
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits kind (6, 7: function-ish)
    unsigned char m_unk01[0x17];
    Type_t* m_type;                                  // +0x18
};
extern Symbol_t* Current_function;                   // 0x10ab5f40

// The value of the token being built (Token::tmpValueme, 0x28 bytes); AllocToken copies as many dwords as the kind has.
union s_lextype {
    unsigned long dw[10];
    s_string str;                                    // string tokens
    struct {                                         // integer constants
        Type_t const* type;                          // +0x00
        unsigned long w4;                            // +0x04
        unsigned long lo;                            // +0x08
        unsigned long hi;                            // +0x0c
    } num;
    struct {                                         // real constants
        Type_t const* type;                          // +0x00
        unsigned long w4;                            // +0x04
        rcon* real;                                  // +0x08
    } flt;
};
class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00
    int m_unk4;
};
class Token {
public:
    int m_kind;                                      // +0x00
    static LifetimeStack tokenLife;                  // 0x10a9c8b0
    static s_lextype tmpValueme;                     // 0x10a9c8b8
};
extern Token* HardToken[];                           // 0x10a8a668 one preallocated token per hard token number
// Hard token at a given address (HardToken[] starts at 0x10a8a668)
#define HT(va) (HardToken[((va) - 0x10a8a668) / 4])

// Heap for token data: the token lifetime, but 3 maps to 0
static __forceinline lifetime_e TokLife()
{
    lifetime_e l = Token::tokenLife.m_cur;
    return l == LIFE_3 ? LIFE_0 : l;
}

// The input stack: its top node holds the stream being read
class TokenStream {
public:
    virtual Token const* getTokenWorker() = 0;       // slot 0
    virtual Token const* peekToken() = 0;            // slot 1
    virtual void pushToken(Token const* t) = 0;      // slot 2
    virtual void saveToken(Token const* t) = 0;      // slot 3
    virtual void unsaveToken() = 0;                  // slot 4
    virtual void CleanUpStream() = 0;                // slot 5
    virtual int GetStreamKind() = 0;                 // slot 6 (2 = injected text)
};
struct StreamNode {
    TokenStream* m_stream;                           // +0x00
};
class TokenStreamStack {
public:
    Position m_pos;                                  // +0x00
    StreamNode* m_top;                               // +0x04
};
extern TokenStreamStack tokenInputStack;             // 0x10abb560
extern unsigned int CurPosition;                     // 0x10a8b2b4 the scanner's current line position

// Warning state: m_pending (+0x10) 1 = push seen, 2 = pop at the end of the next line
class WarningTable_t {
public:
    unsigned char m_unk00[0x10];
    int m_pending;                                   // +0x10
    void PopState();                                 // 0x10a0e0d0
};
extern WarningTable_t* CurWarnTable;                 // 0x10a8ad48

template<class T, int N> class stack_T {
public:
    T* m_top;                                        // +0x00
};
class PositionGenerator_t {
public:
    static stack_T<bool, 0> m_state;                 // 0x10a9c8e0
};

// Types of the machine: PchS +0x88 on (Type_t const* each)
struct PchS_s {
    unsigned char m_unk00[0x88];
    Type_t const* m_typeFloat;                       // +0x88 0x10a8a578
    Type_t const* m_typeDouble;                      // +0x8c
    Type_t const* m_typeLongDouble;                  // +0x90
    Type_t const* m_typeInt;                         // +0x94 0x10a8a584
    Type_t const* m_typeInt64;                       // +0x98
    Type_t const* m_typeUInt64;                      // +0x9c
    unsigned char m_unkA0[4];
    Type_t const* m_typeLong;                        // +0xa4
    Type_t const* m_typeULong;                       // +0xa8
    unsigned char m_unkAC[4];
    Type_t const* m_typeInt16;                       // +0xb0
    Type_t const* m_typeUInt16;                      // +0xb4 (wchar_t)
    Type_t const* m_typeInt8;                        // +0xb8
    Type_t const* m_typeUInt8;                       // +0xbc
    unsigned char m_unkC0[4];
    Type_t const* m_typeUInt;                        // +0xc4
};
extern PchS_s PchS;                                  // 0x10a8a4f0
struct PchC_s {                                      // compile-time configuration; only the bytes read here
    int m_maxIntBytes;                               // +0x00 largest integer size in bytes (4, 8, 16)
    bool m_cxxComments;                              // +0x04 0x10a8b2ec: // comments, no digraph #
    unsigned char m_pad05[2];
    bool m_f7;                                       // +0x07 0x10a8b2ef
    bool m_charUnsigned;                             // +0x08 0x10a8b2f0
    unsigned char m_pad09[0x11];
    bool m_f1a;                                      // +0x1a 0x10a8b302: no line directives
    unsigned char m_pad1b[0x20];
    bool m_f3b;                                      // +0x3b 0x10a8b323
};
extern PchC_s PchC;                                  // 0x10a8b2e8

extern unsigned int LexState;                        // 0x10a8af8c scanner state bits
extern unsigned int LexState3;                       // 0x10a8af94
extern unsigned char Charmap[256];                   // 0x10a8be10 character classes
extern bool Prep;                                    // 0x10a8bcdd
extern bool PrepPreserve;                            // 0x10a8bcde
extern bool fParsingDefine;                          // 0x10a8bcdf
extern unsigned char* LineStart;                     // 0x10a8bcf0
extern unsigned char* pStringBuffer;                 // 0x10a8bd1c
extern int Fdepth;                                   // 0x10a8be00
extern unsigned int Contmap[256];                    // 0x10a8bf10 character property bits
extern int Tiny_lexer_nesting;                       // 0x10a9af98
extern unsigned char* Exp_ptr;                       // 0x10a9af9c
extern int Codepage;                                 // 0x10aa4acc
extern unsigned char Reuse_1[0x81];                  // 0x10ab1d60 number scratch buffer
extern unsigned char StringBuffer[0x4000];           // 0x10ab1de8
extern int zgDepth;                                  // 0x10a8a3c8
extern _iobuf* I_Eoutput;                            // 0x10ab5f60
extern PchXState_t PchXState;                        // 0x10ab66f0
extern Id_t* FuncIdFUNCTION;                         // 0x10a8aec8 the identifier __FUNCTION__
extern Id_t* FuncIdFUNCDNAME;                        // 0x10a8aecc the identifier __FUNCDNAME__
extern s_tree* WideStringTree;                       // 0x10a8aed8

// The first byte of a UTF-8 sequence gives its length (0xff: invalid); built on first use
class UTF8BytePerCharTable_t {
public:
    UTF8BytePerCharTable_t();                        // 0x10a06890
    unsigned char m_n[256];
};
static __forceinline unsigned char UTF8Len(unsigned char c)
{
    static UTF8BytePerCharTable_t t;
    return t.m_n[c];
}

// Buffers (p0macros.obj): a growable byte buffer from an allocator, and its text flavour
class BufferAllocator {
public:
    virtual void* v0();
    virtual void* Alloc(long cb);                    // slot 1
    virtual void Free(void* p);                      // slot 2
};
class Buffer {
public:
    int Append(unsigned char* p, long cb, unsigned char** pp);       // 0x10a0e260
    unsigned char* m_base;                           // +0x00
    long m_used;                                     // +0x04
    long m_cap;                                      // +0x08
    long m_grow;                                     // +0x0c
    unsigned char m_f10, m_f11;                      // +0x10
    void (__fastcall* m_hook)(void*);                // +0x14
    void* m_hookArg;                                 // +0x18
    BufferAllocator* m_alloc;                        // +0x1c
    lifetime_e m_life;                               // +0x20
};
class TextBuffer : public Buffer {
public:
    TextBuffer(lifetime_e life, long cb);            // 0x10a0e700
    ~TextBuffer();                                   // 0x10a0e6d0
    void Append(char const* s);                      // 0x10a0e6a0
};

// error.obj
bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
void __cdecl message_continuation(MessageNumber, ...);                                     // 0x10a50e40
namespace {
class DiagnosticState_t {                            // _anon_125BD505::DiagnosticState_t
public:
    void BeginDiagnostic(Position pos);                                                     // 0x10a50fd0
    void EndDiagnostic();                                                                   // 0x10a51030
};
}

// functions of other modules
int __fastcall handle_eos(void);                                                           // 0x10a0def0
unsigned char __fastcall get_non_eof(void);                                                // 0x10a055e0
int __fastcall io_eob(void);                                                               // 0x10a08310
int __fastcall iTrigraphEOS(void);                                                         // 0x10a0dd20
int __fastcall SkipComment_Cxx(void);                                                      // 0x10a059f0
int __fastcall SkipComment_C(void);                                                        // 0x10a05af0
Token const* __fastcall preprocess(void);                                                  // 0x10a154a0
void __fastcall emit_line(void);                                                           // 0x10a081d0
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
void __fastcall EmitDigraphWarnings(char* s);                                              // 0x10a01d90
void __fastcall fe_fputc(int ch, _iobuf* f);
void __fastcall PPWriteTextMode(unsigned char* p, int cb);
bool __fastcall GetUniversalCharacterName(int cch, unsigned int* pOut);                    // 0x10a06220
Token* __fastcall AllocToken(e_token_t t, lifetime_e life, s_lextype const& v);            // 0x10a05d90
rcon* __fastcall newreal(s_realt* r, lifetime_e life);                                     // 0x10a24540
extern "C" int __cdecl _FMs_rt(char const* s, s_realt* out);                               // 0x10a62ff0 (fmath.obj)
char* __fastcall WToUTF8(unsigned short const* w, lifetime_e life);                        // 0x10a09200
char* __fastcall szCansiDname(Symbol_t* sym);                                              // 0x10a2c6e0
char* __fastcall szDname(Symbol_t* sym, Symbol_t* sym2);                                   // 0x10a2c630
char* __fastcall SymErrorName(Symbol_t* sym);
unsigned int __fastcall ZgDeclarator(Symbol_t* sym, Type_t const* t);
char* __fastcall RedeemZG(unsigned int h);
void __fastcall DeallocZG(unsigned int h);
void __fastcall DeallocAllZGbuffs(void);                                                   // 0x10a46880

// prototypes of this module used before their definitions
unsigned char* __fastcall CheckStringBuffer(unsigned char* p);
unsigned char* __fastcall appendMBcharWide(unsigned char* p, int n);
void __fastcall CopyStringTokenValue(s_string* dst, unsigned char* src, unsigned int cb, lifetime_e life);
unsigned char* __fastcall ConvertWideCharToANSI(unsigned char* p, unsigned int wch);
Token const* __fastcall get_real(unsigned char* p);
int __fastcall get_prep_num(unsigned char* p);
__int64 __fastcall CheckInteger(unsigned char* digits, int len, int radix);
Type_t const* __fastcall uc_size(__int64& v);
Type_t const* __fastcall c_size(__int64& v);
Type_t const* __fastcall l_size(__int64& v);
Type_t const* __fastcall sized_iconst(__int64& v);
Type_t const* __fastcall u_size(__int64& v);
unsigned int __fastcall escape(unsigned char c, int fWide, bool* pUCN);
int __fastcall checknl(void);
unsigned char __fastcall get_tok_char(void);
unsigned char __fastcall get_non_eof_rare(unsigned char c);
bool __fastcall IsCompleteUCN(void);
unsigned short* __fastcall ANSIToW(char const* s, lifetime_e life);

// Write one character to the preprocessor output (a two-byte buffer: the character and its terminator)
static __forceinline void PrepOut(unsigned char c)
{
    char b[2] = { (char)c, 0 };
    WriteMessageWorker(b, 2, I_Eoutput);
}

// Count a newline: the line position moves on (when a position stack is active), the input stack's position follows,
// and a pending warning push/pop takes effect.
static __forceinline void NoteNewline()
{
    if (PositionGenerator_t::m_state.m_top && *PositionGenerator_t::m_state.m_top)
        CurPosition++;
    tokenInputStack.m_pos = Position(CurPosition);
    WarningTable_t* w = CurWarnTable;
    if (w->m_pending != 0) {
        if (w->m_pending == 1) {
            w->m_pending = 2;
        } else {
            w->PopState();
            w->m_pending = 0;
        }
    }
}

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------- string buffer

// A pointer into StringBuffer that has run off its end goes back to the start (once per position: error 0x7ea)
// @ 0x10a16f30
unsigned char* __fastcall CheckStringBuffer(unsigned char* p)
{
    static Position oldPos;
    if (p >= StringBuffer + 0x4000) {
        if (oldPos != tokenInputStack.m_pos) {
            ERR(0x7ea);
            oldPos = tokenInputStack.m_pos;
        }
        p = StringBuffer;
    }
    return p;
}

// The n bytes at p are one multibyte character: replace them by its 16-bit wide form (little endian); returns the end
// regs: eax = p, ebx = n
// @ 0x10a16f80
unsigned char* __fastcall appendMBcharWide(unsigned char* p, int n)
{
    unsigned char* w = CheckStringBuffer((unsigned char*)(((unsigned int)(p + n + 4)) & ~3u));
    UTF8ToUnicodeCch(p, n, (wchar_t*)w, 1);
    p[0] = w[0];
    p[1] = w[1];
    return p + 2;
}

// Copy n bytes of token text into the token heap
// regs: eax = life, ebx = dst, esi = n
// @ 0x10a17000
void __fastcall CopyStringTokenValue(s_string* dst, unsigned char* src, unsigned int cb, lifetime_e life)
{
    void* p = ::operator new(cb, life);
    memcpy(p, src, cb);
    dst->m_text = (char*)p;
    dst->m_len = (unsigned short)cb;
}

// The rest of a string or character literal while preprocessing: copied to the output as it is read.
// regs: eax = type; the delimiter is on the stack
// @ 0x10a17040
void __fastcall PreprocessString(unsigned char delim, StringType_e type)
{
    int nQuestion = 0;
    if (type != STRTYPE_NARROW)
        PrepOut(type == STRTYPE_WIDE ? 'L' : 'A');
    PrepOut(delim);
    for (;;) {
        unsigned char c = *Current_char;
        Current_char++;
        switch (Charmap[c]) {
        case 0:
            if (c == '?') {
                nQuestion++;
                PrepOut(c);
            } else {
                nQuestion = 0;
                if (c == '\\') {
                    PrepOut('\\');
                    if (checknl() == 0) {
                        c = get_non_eof();
                        if ((signed char)c >= 0) {
                            fe_fputc(c, I_Eoutput);
                            break;
                        }
                        goto utf8;
                    }
                } else {
                    unsigned int r = handle_eos();
                    if (r & 2)
                        return;
                }
            }
            break;
        case 1:
            if (c == '\r')
                break;
            // fall into the default
        default:
            PrepOut(c);
            if (c == delim && (nQuestion < 2 || delim != '\''))
                return;
            nQuestion = 0;
            break;
        case 5:
            return;
        case 0x21:
        utf8:
            {
                unsigned char buf[4];
                int n = UTF8Len(c);
                if (n == 0xff) {
                    if (!Prep)
                        ERR(0x7e2, (unsigned int)c);
                    n = 1;
                }
                buf[0] = c;
                for (int i = 1; i < n; i++) {
                    unsigned char b = *Current_char;
                    Current_char++;
                    if (Charmap[b] == 0)
                        b = get_non_eof_rare(b);
                    buf[i] = b;
                }
                WriteMessageWorker((char*)buf, n, I_Eoutput);
            }
        }
    }
}

// A character constant from cch bytes at buf (the bytes make the value, most significant first)
// regs: eax = buf; stack: wide, cch
// @ 0x10a17280
Token const* __fastcall char_const(int fWide, unsigned char* buf, unsigned short cch)
{
    unsigned __int64 v;
    if (fWide != 0) {
        v = *(unsigned short*)buf;
        if (cch > 4)
            WARN(3, 0x42);
        Token::tmpValueme.num.type = PchS.m_typeUInt16;
    } else {
        v = 0;
        if (cch == 0) {
            ERR(0x859);
        } else if (cch > 4) {
            ERR(0x7df);
        } else {
            for (unsigned int i = cch; i != 0; i--)
                v = (v << 8) | *buf++;
            if (!PchC.m_charUnsigned && cch == 1)
                v = (__int64)(signed char)v;
        }
        Token::tmpValueme.num.type = PchS.m_typeInt;
    }
    Token::tmpValueme.num.lo = (unsigned long)v;
    Token::tmpValueme.num.hi = (unsigned long)(v >> 32);
    return AllocToken((e_token_t)0x21, Token::tokenLife.m_cur, Token::tmpValueme);
}

// __FUNCDNAME__: the decorated name of the current function, with the leading _ or @ of its calling convention
// @ 0x10a17390
char* __fastcall get_FUNCDNAME(void)
{
    zgDepth++;
    Symbol_t* f = Current_function;
    char* name;
    if (PchC.m_f3b && ((f->m_kind & 0x1f) == 7 || (f->m_kind & 0x1f) == 6))
        name = szDname(f, f);
    else
        name = szCansiDname(f);
    TextBuffer tb(LIFE_3, 0x1000);
    unsigned char prefix;
    switch (Current_function->m_type->m_quals & 7) {
    case 1:
    case 3:
        prefix = '_';
        if (!tb.Buffer::Append(&prefix, 1, 0))
            fatal(FATAL_NOMEM);
        break;
    case 2:
        prefix = '@';
        if (!tb.Buffer::Append(&prefix, 1, 0))
            fatal(FATAL_NOMEM);
        break;
    default:
        break;
    }
    tb.Append(name);
    DeallocAllZGbuffs();
    return (char*)tb.m_base;
}

// __FUNCTION__, __FUNCDNAME__ or __FUNCSIG__ as a string token value (the id says which)
// regs: eax = id
// @ 0x10a17490
s_string* __fastcall get_FUNCSTRING(Id_t* id)
{
    char* s = "";
    if (Current_function == 0) {
        ERR(0x999);
    } else if (id == FuncIdFUNCTION) {
        s = SymErrorName(Current_function);
    } else if (id == FuncIdFUNCDNAME) {
        s = get_FUNCDNAME();
    } else {
        zgDepth++;
        unsigned int h = ZgDeclarator(Current_function, 0);
        s = RedeemZG(h);
        DeallocZG(h);
        DeallocAllZGbuffs();
    }
    Token::tmpValueme.str.m_flags &= 0xfffe;
    unsigned int cb = (unsigned int)strlen(s) + 1;
    void* p = ::operator new(cb, TokLife());
    memcpy(p, s, cb);
    Token::tmpValueme.str.m_text = (char*)p;
    Token::tmpValueme.str.m_len = (unsigned short)cb;
    return &Token::tmpValueme.str;
}

// A prefixed string (L"..", u8"..") is converted to wide with the code page, copied to the token heap
// regs: edx = tree, esi = id
// @ 0x10a17570
void __fastcall convertPrefixedString(Id_t* id, s_tree* tree)
{
    unsigned short* buf = (unsigned short*)pStringBuffer;
    if (!(id->m_str.m_flags & 1)) {
        id->m_str.m_flags = (unsigned short)((tree == WideStringTree) | (id->m_str.m_flags & 0xfffe));
        int cap = 0x2001;
        if (id->m_str.m_len > 0x2000) {
            cap = id->m_str.m_len * 2 + 2;
            buf = (unsigned short*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((cap + 3) & ~3u);
        }
        int w = MultiByteToWideChar(Codepage, 8, id->m_str.m_text, id->m_str.m_len, (LPWSTR)buf, cap);
        id->m_str.m_len = (unsigned short)(w * 2);
        id->m_str.m_text = (char*)buf;
        unsigned int cb = (unsigned short)(w * 2);
        void* p = ::operator new(cb, TokLife());
        memcpy(p, buf, cb);
        id->m_str.m_text = (char*)p;
        id->m_str.m_len = (unsigned short)cb;
    }
}

// A wide character that the code page cannot show: a warning, else its bytes in the code page; returns the new end
// regs: ecx = p; stack: wch
// @ 0x10a17640
unsigned char* __fastcall ConvertWideCharToANSI(unsigned char* p, unsigned int wch)
{
    char mb[4];
    BOOL usedDefault;
    char text[16];
    int cchW = (wch & 0xffff0000) ? 2 : 1;
    int n = WideCharToMultiByte(0, 0x400, (LPCWSTR)&wch, cchW, mb, 2, 0, &usedDefault);
    if (usedDefault != 0) {
        char const* fmt = (wch & 0xffff0000) ? "\\U%08X" : "\\u%04X";
        _snprintf_s(text, 0x10, 0xf, fmt, wch);
        WARN(1, 0x236, text, GetACP());
    }
    p = CheckStringBuffer(p);
    if (n > 0) {
        memcpy(p, mb, n);
        p += n;
    }
    return p;
}

// The body of a string or character literal (the opening quote is read): characters, escapes and multibyte
// sequences go into StringBuffer, then the text is copied into a token value (tmpValueme).
// stack: type, delimiter
// @ 0x10a17750
void __fastcall str_const(StringType_e type, char delim)
{
    bool fWide = (type == STRTYPE_WIDE);
    int nEsc = 0;                                    // escapes seen in a character constant
    Token::tmpValueme.str.m_flags = (unsigned short)(fWide | (Token::tmpValueme.str.m_flags & 0xfffe));
    Token::tmpValueme.str.m_text = (char*)pStringBuffer;
    unsigned char* p = pStringBuffer;
    if (Prep)
        fWide = false;
    for (;;) {
        unsigned char* start = p;
        unsigned int c = *Current_char;
        int cls = Charmap[c];
        Current_char++;
        if (cls <= 0x21) {
            switch (cls) {
            case 0:
                {
                    unsigned int r = handle_eos();
                    if (r & 0xffffffaf)
                        continue;
                    if (!(r & 0x10))
                        goto store;
                    if (LexState & 0x800) {
                        *p++ = (unsigned char)c;
                        continue;
                    }
                    if (Prep)
                        goto store;
                    bool fUCN;
                    c = get_non_eof();
                    c = escape((unsigned char)c, fWide, &fUCN);
                    if (fWide) {
                        if (c & 0xffff0000) {
                            p = CheckStringBuffer(p);
                            *p++ = (unsigned char)(c >> 16);
                            *p++ = (unsigned char)(c >> 24);
                        }
                        p = CheckStringBuffer(p);
                        *p++ = (unsigned char)c;
                        *p++ = (unsigned char)(c >> 8);
                        continue;
                    }
                    if (fUCN) {
                        if (LexState & 0x2000) {
                            unsigned short w[3];
                            w[0] = (unsigned short)c;
                            w[1] = (unsigned short)(c >> 16);
                            w[2] = 0;
                            char* s = WToUTF8(w, LIFE_3);
                            while (*s != 0)
                                *p++ = (unsigned char)*s++;
                        } else {
                            p = ConvertWideCharToANSI(p, c);
                        }
                        continue;
                    }
                    if (delim == '\'')
                        nEsc++;
                    goto store;
                }
            case 5:
                Current_char--;
                if (!Prep)
                    ERR(0x7d1);
                if (p[-1] == '\r')
                    p--;
                c = (unsigned int)(int)delim;
                // fall into the closing delimiter
            case 0x15:
            case 0x16:
                if (c == (unsigned int)(int)delim) {
                    unsigned char* q = p;
                    p = CheckStringBuffer(p);
                    if (q != p)
                        start = p;
                    *p = 0;
                    unsigned int n = (unsigned int)(p - start) + 1;
                    unsigned char* end;
                    if (fWide)
                        end = appendMBcharWide(start, (int)n);
                    else
                        end = p + 1;
                    unsigned char* text = (unsigned char*)Token::tmpValueme.str.m_text;
                    unsigned short len = (unsigned short)(end - text);
                    Token::tmpValueme.str.m_len = len;
                    void* q2 = ::operator new(len, TokLife());
                    memcpy(q2, text, len);
                    Token::tmpValueme.str.m_text = (char*)q2;
                    Token::tmpValueme.str.m_len = len;
                    pStringBuffer = StringBuffer;
                    return;
                }
                goto store;
            case 0x21:
                {
                    if ((LexState & 0x2000) || (LexState3 & 0x400))
                        goto store;
                    Current_char--;
                    int n = UTF8Len((unsigned char)c);
                    if (n == 0xff)
                        n = 1;
                    for (int i = 0; i < n; i++) {
                        unsigned char b = *Current_char;
                        Current_char++;
                        if (Charmap[b] == 0) {
                            if (io_eob() != 0)
                                FATAL_VA(4);
                            Current_char++;
                        }
                    }
                    unsigned int wc = c;
                    UTF8ToUnicodeCch(Current_char - n, n, (wchar_t*)&wc, 2);
                    if (!fWide) {
                        p = ConvertWideCharToANSI(p, wc);
                        continue;
                    }
                    if (Codepage != 0) {
                        char mb[2] = { 0, 0 };
                        BOOL usedDefault;
                        int cbMb = WideCharToMultiByte(0, 0x400, (LPCWSTR)&wc, 1, mb, 2, 0, &usedDefault);
                        if (usedDefault == 0)
                            MultiByteToWideChar(Codepage, 0, mb, cbMb, (LPWSTR)&wc, 1);
                    }
                    *p++ = (unsigned char)wc;
                    *p++ = (unsigned char)(wc >> 8);
                    if (wc & 0xffff0000) {
                        p = CheckStringBuffer(p);
                        *p++ = (unsigned char)(wc >> 16);
                        *p++ = (unsigned char)(wc >> 24);
                    }
                    continue;
                }
            default:
                break;
            }
        }
    store:
        {
            unsigned char* q = p;
            p = CheckStringBuffer(p);
            if (q != p)
                start = p;
            if (nEsc == 0) {
                *p++ = (unsigned char)c;
                *p = 0;
                int n = (int)(p - start);
                if (fWide)
                    p = appendMBcharWide(start, n);
            } else if (nEsc < 2) {
                *p++ = (unsigned char)c;
            } else {
                memmove(pStringBuffer + 1, pStringBuffer, p - pStringBuffer);
                *pStringBuffer = (unsigned char)c;
                p++;
            }
        }
    }
}

// Join a string token value with the next one of the same width; mixing widths is an error
// regs: eax = acc; stack: more
// @ 0x10a17cf0
void __fastcall str_concat(s_string* acc, s_string const* more)
{
    int accLen = acc->m_len - ((acc->m_flags & 1) + 1);        // without the terminator
    unsigned short moreLen = more->m_len;
    unsigned int total = moreLen + accLen;
    if ((more->m_flags ^ acc->m_flags) & 1) {
        DiagnosticState_t diag;
        diag.BeginDiagnostic(tokenInputStack.m_pos);
        ERR(0x904);
        if (!(acc->m_flags & 1)) {
            unsigned short* w = ANSIToW(acc->m_text, (lifetime_e)6);
            char* sAcc = WToUTF8(w, (lifetime_e)6);
            char* sMore = WToUTF8((unsigned short*)more->m_text, (lifetime_e)6);
            message_continuation((MessageNumber)0x19e8, (MessageNumber)0x288, sAcc, (MessageNumber)0x287, sMore);
        } else {
            unsigned short* w = ANSIToW(more->m_text, (lifetime_e)6);
            char* sMore = WToUTF8(w, (lifetime_e)6);
            char* sAcc = WToUTF8((unsigned short*)acc->m_text, (lifetime_e)6);
            message_continuation((MessageNumber)0x19e8, (MessageNumber)0x287, sAcc, (MessageNumber)0x288, sMore);
        }
        diag.EndDiagnostic();
        return;
    }
    acc->m_len = (unsigned short)total;
    if ((total & 0xffff) != total)
        FATAL_VA(0x5b, 0xffff);
    char* p = (char*)::operator new(total & 0xffff, TokLife());
    memcpy(p, acc->m_text, accLen);
    acc->m_text = p;
    memcpy(p + accLen, more->m_text, moreLen);
}

// A newline token boundary: count it, handle the white space, comments and # directives that follow, and return a
// token for end of file or a directive's token, else 0
// @ 0x10a17e40
Token const* __fastcall do_newline(void)
{
    if (Prep) {
        PrepOut('\n');
        if (LexState & 0x100000) {
            LexState &= ~0x100000u;
            if (!PchC.m_f1a) {
                emit_line();
                PrepOut('\n');
            }
        }
    }
    NoteNewline();
    for (;;) {
        unsigned char c = *Current_char;
        int cls = Charmap[c];
        Current_char++;
        if (cls > 0xc)
            break;
        switch (cls) {
        case 0:
            c = Current_char[-1];
            if (c != 0 && c != 0x1a) {
                unsigned int r;
                if (c == '?') {
                    r = iTrigraphEOS() & 0xffffffbf;
                } else {
                    r = checknl();
                }
                if (r == 0)
                    goto out;
                continue;
            }
            if (Macro_depth == 0) {
                if (tokenInputStack.m_top->m_stream->GetStreamKind() == 2)
                    return HT(0x10a8aa54);
                if (io_eob() != 0)
                    goto eofToken;
            } else {
                handle_eos();
            }
            continue;
        case 1:
            if (!Prep) {
                unsigned char* q = Current_char;
                while (Charmap[*q] == 1)
                    q++;
                Current_char = q;
            } else if (Current_char[-1] != '\r') {
                PrepOut(Current_char[-1]);
            }
            continue;
        case 3:
            {
                int r = PchC.m_cxxComments ? SkipComment_Cxx() : SkipComment_C();
                if (r == 0)
                    goto out;
                continue;
            }
        case 5:
            if (Prep) {
                if (LexState & 0x100000) {
                    LexState &= ~0x100000u;
                    if (!PchC.m_f1a)
                        emit_line();
                }
                PrepOut('\n');
            }
            NoteNewline();
            continue;
        case 0xc:
            if (Charmap[*Current_char] != 0x1a)
                goto out;
            EmitDigraphWarnings("#");
            if (PchC.m_cxxComments)
                goto out;
            Current_char++;
            // fall into #
        case 0xb:
            {
                LexState |= 0x2000;
                Token const* t = preprocess();
                LexState &= ~0x2000u;
                if (((Token*)t)->m_kind != 0x86)
                    return t;
                continue;
            }
        default:
            goto out;
        }
    }
out:
    Current_char--;
    if (Fdepth == 0 && PchXState != 0)
        return HT(0x10a8a894);
    if (!(LexState & 0x80000)) {
        if ((LexState & 0x4000) && !(LexState & 0x10))
            op_pragma((PRAGMA_TYPE)1);
        return 0;
    }
eofToken:
    Token::tmpValueme.dw[0] = CurPosition;
    return AllocToken((e_token_t)0x1ab, Token::tokenLife.m_cur, Token::tmpValueme);
}

// The characters of a preprocessing number (digits, letters, . and signs after e) from the input into p; returns the
// number of bytes written with the terminator
// regs: eax = p
// @ 0x10a181d0
int __fastcall get_prep_num(unsigned char* p)
{
    unsigned char* q = p;
    for (;;) {
        for (;;) {
            unsigned char c = *Current_char;
            Current_char++;
            if (Charmap[c] == 0)
                c = get_non_eof_rare(c);
            if ((Contmap[c] & 4) == 0) {
                if ((c != '+' && c != '-') || (q[-1] & 0xdf) != 'E') {
                    Current_char--;
                    *q = 0;
                    return (int)(q - p) + 1;
                }
                *q++ = c;
                break;
            }
            *q++ = c;
        }
    }
}

// An integer constant that starts with digit c (and a radix prefix 0 / 0x): digits are gathered into Reuse_1, then a
// suffix (U, L, LL, I8..I64) picks the type; a real hands over to get_real
// regs: ecx = c, esi = (unused); stack: fSuffixRadix
// @ 0x10a18250
Token const* __fastcall getnum(unsigned char c, int fSuffixRadix)
{
    Type_t const* tInt = PchS.m_typeInt;
    bool fPrep = (Prep || (LexState & 0x200000)) && !(LexState & 0x1000);
    unsigned char* p = Reuse_1;
    int radix;
    if (fPrep) {
        Reuse_1[0] = c;
        int n = get_prep_num(Reuse_1 + 1);
        unsigned int len = n + 1;
        if (len >= 0x81)
            FATAL_VA(0x40);
        void* q = ::operator new(n + 1, TokLife());
        memcpy(q, Reuse_1, len);
        Token::tmpValueme.str.m_len = (unsigned short)len;
        Token::tmpValueme.str.m_text = (char*)q;
        return AllocToken((e_token_t)3, Token::tokenLife.m_cur, Token::tmpValueme);
    }
    unsigned char ch = get_tok_char();
    if (c == '0') {
        if ((ch & 0xdf) != 'X') {
            radix = 8;
            Reuse_1[0] = '0';
            goto digits;
        }
        radix = 16;
        ch = get_tok_char();
        if (!(Contmap[ch] & 2)) {
            ERR(0x869);
        } else {
            p = Reuse_1;
            do {
                *p++ = ch;
                ch = get_tok_char();
            } while (Contmap[ch] & 2);
            if (p == Reuse_1)
                ERR(0x869);
        }
    } else {
        radix = 10;
        Reuse_1[0] = c;
    digits:
        p = Reuse_1 + 1;
        if (fSuffixRadix == 0) {
            while (Charmap[ch] == 0x1d) {
                *p++ = ch;
                ch = get_tok_char();
                if (p > Reuse_1 + 0x81)
                    FATAL_VA(0x40);
            }
            if (ch == '.' || (ch & 0xdf) == 'E') {
                Current_char--;
                return get_real(p);
            }
        } else {
            while (Contmap[ch] & 2) {
                *p++ = ch;
                ch = get_tok_char();
                if (p > Reuse_1 + 0x81)
                    FATAL_VA(0x40);
            }
            unsigned int t = p[-1];
            if (!(Contmap[t] & 0x10) || (ch & 0xdf) == 'H') {
                t = ch;
                if (!(Contmap[t] & 0x10))
                    goto suffix;
                ch = get_tok_char();
            } else {
                p--;
            }
            if ((Contmap[t] & 0x10) && ((t &= 0xdf) - 0x42) < 0x10) {
                switch (t) {
                case 'B': radix = 2; break;
                case 'D': radix = 10; break;
                case 'H': radix = 16; break;
                case 'O':
                case 'Q': radix = 8; break;
                }
            }
        }
    }
suffix:
    Type_t const* type;
    bool f32 = false;
    switch (ch) {
    case 'I':
    case 'i':
        {
            unsigned char c2 = get_tok_char();
            switch (c2) {
            case '1':
                if (get_tok_char() != '6') {
                    Current_char -= 3;
                    type = tInt;
                } else {
                    type = PchS.m_typeInt16;
                }
                break;
            case '3':
                if (get_tok_char() != '2') {
                    Current_char -= 3;
                    type = tInt;
                } else {
                    f32 = true;
                    type = tInt;
                }
                break;
            case '6':
                if (get_tok_char() != '4') {
                    Current_char -= 3;
                    type = tInt;
                } else {
                    type = PchS.m_typeInt64;
                }
                break;
            case '8':
                type = PchS.m_typeInt8;
                break;
            default:
                Current_char -= 2;
                type = tInt;
                break;
            }
        }
        break;
    case 'L':
    case 'l':
        {
            unsigned char c2 = get_tok_char();
            if (c2 == 'L' || c2 == 'l') {
                type = PchS.m_typeInt64;
            } else if (c2 == 'U' || c2 == 'u') {
                type = PchS.m_typeULong;
            } else {
                Current_char--;
                type = PchS.m_typeLong;
            }
        }
        break;
    case 'U':
    case 'u':
        {
            unsigned char c2 = get_tok_char();
            Type_t const* tUInt = PchS.m_typeUInt;
            if (c2 == 'I' || c2 == 'i') {
                unsigned char c3 = get_tok_char();
                switch (c3) {
                case '1':
                    if (get_tok_char() != '6') {
                        Current_char -= 3;
                        type = tUInt;
                    } else {
                        type = PchS.m_typeUInt16;
                    }
                    break;
                case '3':
                    if (get_tok_char() != '2') {
                        Current_char -= 3;
                        type = tUInt;
                    } else {
                        f32 = true;
                        type = tUInt;
                    }
                    break;
                case '6':
                    type = PchS.m_typeUInt64;
                    if (get_tok_char() != '4') {
                        Current_char -= 3;
                        type = tUInt;
                    }
                    break;
                case '8':
                    type = PchS.m_typeUInt8;
                    break;
                default:
                    Current_char -= 2;
                    type = tUInt;
                    break;
                }
            } else if (c2 == 'L' || c2 == 'l') {
                unsigned char c3 = get_tok_char();
                type = PchS.m_typeUInt64;
                if ((c3 & 0xdf) != 'L') {
                    Current_char--;
                    type = PchS.m_typeULong;
                }
            } else {
                Current_char--;
                type = tUInt;
            }
        }
        break;
    default:
        Current_char--;
        type = tInt;
        break;
    }
    if (Contmap[*Current_char] & 1)
        ERR(0x80b, 0x4d, 0x132);
    *p = 0;
    __int64 v;
    if ((int)(p - Reuse_1) < 1)
        v = 0;
    else
        v = CheckInteger(Reuse_1, (int)(p - Reuse_1), radix);
    unsigned long lo = (unsigned long)v;
    unsigned long hi = (unsigned long)((unsigned __int64)v >> 32);
    Type_t const* base = type;
    while (base->m_flags & 0x100)
        base = base->m_base;
    unsigned short bf = base->m_flags;
    if (bf < 0x1a) {
        if (bf != 0x19) {
            switch (bf) {
            case 0x11:
                v = (__int64)(signed char)v;
                break;
            case 0x12:
                v = (__int64)(short)v;
                break;
            case 0x13:
                if (f32)
                    v = (__int64)(int)lo;
                else if (radix == 10)
                    type = c_size(v);
                else
                    type = uc_size(v);
                break;
            case 0x14:
                type = l_size(v);
                break;
            }
        }
        lo = (unsigned long)v;
        hi = (unsigned long)((unsigned __int64)v >> 32);
    } else {
        switch (bf) {
        case 0x4011:
            lo &= 0xff;
            hi = 0;
            break;
        case 0x4012:
            lo &= 0xffff;
            hi = 0;
            break;
        case 0x4013:
            if (!f32) {
                type = u_size(v);
            } else {
                hi = 0;
            }
            break;
        case 0x4014:
            if (hi == 0 || PchC.m_maxIntBytes < 5)
                type = PchS.m_typeULong;
            else
                type = PchS.m_typeUInt64;
            break;
        }
    }
    Token::tmpValueme.num.lo = lo;
    Token::tmpValueme.num.type = type;
    Token::tmpValueme.num.hi = hi;
    return AllocToken((e_token_t)0x21, Token::tokenLife.m_cur, Token::tmpValueme);
}

// A real constant: the digits so far are at Reuse_1 up to p; read the fraction, exponent and F/L suffix, then convert
// @ 0x10a189a0
Token const* __fastcall get_real(unsigned char* p)
{
    unsigned char c = get_tok_char();
    if (Charmap[c] == 0x1d || (Reuse_1[0] != '.' && c == '.')) {
        do {
            if (p > Reuse_1 + 0x80)
                FATAL_VA(0x40);
            *p++ = c;
            c = get_tok_char();
        } while (Charmap[c] == 0x1d);
    }
    if ((c & 0xdf) == 'E') {
        if (p > Reuse_1 + 0x80)
            FATAL_VA(0x40);
        *p++ = c;
        c = get_tok_char();
        if (c == '+' || c == '-') {
            if (p > Reuse_1 + 0x80)
                FATAL_VA(0x40);
            *p++ = c;
            c = get_tok_char();
        }
        if (Charmap[c] == 0x1d) {
            do {
                if (p > Reuse_1 + 0x80)
                    FATAL_VA(0x40);
                *p++ = c;
                c = get_tok_char();
            } while (Charmap[c] == 0x1d);
        } else {
            if (Tiny_lexer_nesting == 0)
                ERR(0x7e5, (unsigned int)c);
            if (p > Reuse_1 + 0x80)
                FATAL_VA(0x40);
            *p++ = '0';
        }
    }
    if (p > Reuse_1 + 0x80)
        FATAL_VA(0x40);
    Type_t const* type;
    if ((c & 0xdf) == 'F') {
        type = PchS.m_typeFloat;
        *p++ = c;
    } else if ((c & 0xdf) == 'L') {
        type = PchS.m_typeLongDouble;
        *p++ = c;
    } else {
        Current_char--;
        type = PchS.m_typeDouble;
    }
    if (Contmap[*Current_char] & 1)
        ERR(0x80b, 0x4d, 0x132);
    if (p >= Reuse_1 + 0x81)
        FATAL_VA(0x40);
    *p++ = 0;
    e_token_t kind;
    if (Tiny_lexer_nesting > 0) {
        Exp_ptr = p;
        kind = (e_token_t)0x101;
    } else {
        unsigned int len = (unsigned int)(p - Reuse_1);
        C1_ASSERT(len <= 0x81, 0xa99);
        if ((Prep || (LexState & 0x200000)) && !(LexState & 0x1000)) {
            CopyStringTokenValue(&Token::tmpValueme.str, Reuse_1, len, TokLife());
            kind = (e_token_t)3;
        } else {
            s_realt r;
            if (_FMs_rt((char const*)Reuse_1, &r) != 0) {
                ERR(0x881);
                r = Realt_const0;
            }
            Token::tmpValueme.flt.type = type;
            Token::tmpValueme.flt.real = newreal(&r, LIFE_0);
            kind = (e_token_t)0x21;
        }
    }
    return AllocToken(kind, Token::tokenLife.m_cur, Token::tmpValueme);
}

// digits (len of them, no sign) at digits, in radix 8, 10 or 16: the value, with an error 0x881 when it does not fit
// the largest integer and 0x7f9 for a digit outside the radix
// @ 0x10a18c80
__int64 __fastcall CheckInteger(unsigned char* digits, int len, int radix)
{
    int bits = PchC.m_maxIntBytes * 8;
    int maxHex = (bits + ((bits >> 31) & 3)) >> 2;       // hex digits that always fit
    if (len > maxHex) {
        while (*digits == '0') {
            digits++;
            len--;
        }
        if (len != 0) {
            if (len <= maxHex)
                goto convert;
            if (radix == 8) {
                int nOct = bits / 3 + 1;
                if (len < nOct || (len == nOct && *digits <= (unsigned char)((bits % 3 == 2) * 2 + '1')))
                    goto convert;
            } else if (radix == 10) {
                int nDec = (PchC.m_maxIntBytes == 8) ? 20 : ((PchC.m_maxIntBytes == 0x10) ? 39 : 10);
                if (len < nDec)
                    goto convert;
                if (len == nDec) {
                    char const* limit = (PchC.m_maxIntBytes == 8) ? "18446744073709551615"
                                        : (PchC.m_maxIntBytes == 0x10) ? "340282366920938463463374607431768211455"
                                                                       : "4294967295";
                    if (strcmp((char const*)digits, limit) <= 0)
                        goto convert;
                }
            } else if (radix != 0x10) {
                goto convert;
            }
            ERR(0x881);
        }
        return 0;
    }
convert:
    __int64 v = 0;
    for (;;) {
        unsigned int ch = *digits;
        int d;
        if (Charmap[ch] == 0x1d)
            d = ch - '0';
        else
            d = (ch & 0xdf) - 0x37;
        if (radix <= d)
            ERR(0x7f9, ch, radix);
        v += d;
        digits++;
        if (*digits == 0)
            break;
        v *= radix;
    }
    return v;
}

// The type of an unsuffixed decimal constant that does not fit int, and the helpers that choose among int widths.
// All read the constant's two halves through the reference.
// regs: edx = v
// @ 0x10a18e40
Type_t const* __fastcall uc_size(__int64& v)
{
    unsigned int lo = ((unsigned int*)&v)[0];
    unsigned int hi = ((unsigned int*)&v)[1];
    if (!(lo & 0x80000000) && hi == 0)
        return PchS.m_typeInt;
    if (hi == 0)
        return PchS.m_typeUInt;
    Type_t const* t = PchS.m_typeULong;
    if (PchC.m_f7 || PchC.m_maxIntBytes > 4) {
        t = PchS.m_typeUInt64;
        if (!(hi & 0x80000000))
            return PchS.m_typeInt64;
    }
    return t;
}

// regs: eax = v
// @ 0x10a18ea0
Type_t const* __fastcall c_size(__int64& v)
{
    unsigned int lo = ((unsigned int*)&v)[0];
    unsigned int hi = ((unsigned int*)&v)[1];
    if ((lo & 0x80000000 | hi) == 0)
        return PchS.m_typeInt;
    if (PchC.m_f7)
        return sized_iconst(v);
    if (hi != 0 && PchC.m_maxIntBytes > 4)
        return sized_iconst(v);
    return PchS.m_typeULong;
}

// regs: eax = v
// @ 0x10a18ef0
Type_t const* __fastcall l_size(__int64& v)
{
    unsigned int lo = ((unsigned int*)&v)[0];
    unsigned int hi = ((unsigned int*)&v)[1];
    if ((lo & 0x80000000 | hi) == 0)
        return PchS.m_typeLong;
    if (PchC.m_f7)
        return sized_iconst(v);
    if (hi != 0 && PchC.m_maxIntBytes > 4)
        return sized_iconst(v);
    return PchS.m_typeULong;
}

// regs: eax = v
// @ 0x10a18f40
Type_t const* __fastcall sized_iconst(__int64& v)
{
    unsigned int lo = ((unsigned int*)&v)[0];
    unsigned int hi = ((unsigned int*)&v)[1];
    Type_t const* t = PchS.m_typeInt64;
    if (hi == 0) {
        if (!(lo & 0x80000000))
            return PchS.m_typeInt;
        if (PchC.m_maxIntBytes < 5)
            t = PchS.m_typeUInt;
    } else if ((hi & 0x80000000) && PchC.m_maxIntBytes < 9) {
        return PchS.m_typeUInt64;
    }
    return t;
}

// regs: eax = v
// @ 0x10a18f90
Type_t const* __fastcall u_size(__int64& v)
{
    unsigned int hi = ((unsigned int*)&v)[1];
    if (hi != 0) {
        Type_t const* t = PchS.m_typeUInt64;
        if (!PchC.m_f7 && PchC.m_maxIntBytes < 5)
            t = PchS.m_typeULong;
        return t;
    }
    return PchS.m_typeUInt;
}

// The character after a backslash (c): its value; *pUCN says it was a universal character name. fWide limits \x and
// octal escapes to 16 bits instead of 8.
// regs: eax = pUCN, ecx = fWide; stack: c
// @ 0x10a18fc0
unsigned int __fastcall escape(unsigned char c, int fWide, bool* pUCN)
{
    unsigned int v = c;
    *pUCN = false;
    while (!(Contmap[v & 0xff] & 8)) {
        switch (v) {
        case '"':
        case '\'':
            return v;
        default:
            WARN(1, 0x81, (int)(signed char)c);
            if ((signed char)c < 0) {
                unsigned char buf[4];
                unsigned char mb[4];
                int n = UTF8Len(c);
                if (n == 0xff)
                    n = 1;
                int i = 1;
                buf[0] = c;
                for (; i < n; i++) {
                    unsigned char b = *Current_char;
                    Current_char++;
                    if (Charmap[b] == 0)
                        b = get_non_eof_rare(b);
                    buf[i] = b;
                }
                unsigned int wc;
                UTF8ToUnicodeCch(buf, n, (wchar_t*)&wc, 1);
                WideCharToMultiByte(0, 0, (LPCWSTR)&wc, 1, (LPSTR)mb, 2, 0, 0);
                return mb[0];
            }
            return v;
        case '?':
            if ((iTrigraphEOS() & 0xffffffbf) == 0)
                return v;
            break;
        case 'U':
        case 'u':
            {
                Current_char--;
                bool ok = IsCompleteUCN();
                Current_char++;
                if (!ok)
                    return v;
                unsigned int ucn;
                GetUniversalCharacterName((c != 'u') * 4 + 4, &ucn);
                *pUCN = true;
                return ucn;
            }
        case '\\':
            if (checknl() == 0)
                return '\\';
            break;
        case 'a':
            return 7;
        case 'b':
            return 8;
        case 'f':
            return 0xc;
        case 'n':
            return 10;
        case 'r':
            return 0xd;
        case 't':
            return 9;
        case 'v':
            return 0xb;
        case 'x':
            {
                v = 0;
                unsigned char b = get_non_eof();
                if (!(Contmap[b] & 2)) {
                    ERR(0x869);
                } else {
                    do {
                        int d = (Charmap[b] == 0x1d) ? (int)b - '0' : (int)(b & 0xdf) - 0x37;
                        v = v * 16 + d;
                        b = *Current_char;
                        Current_char++;
                        if (Charmap[b] == 0)
                            b = get_non_eof_rare(b);
                    } while (Contmap[b] & 2);
                }
                if (fWide == 0 && v != (v & 0xff))
                    ERR(0x7e6, v);
                else if (v != (v & 0xffff))
                    ERR(0x88c, v);
                goto done;
            }
        }
        // a line splice or trigraph: the escape character comes after it
        {
            unsigned char b = *Current_char;
            Current_char++;
            if (Charmap[b] == 0)
                b = get_non_eof_rare(b);
            v = b;
            c = b;
        }
    }
    // octal: up to three digits
    {
        int n = 1;
        if (Charmap[v] == 0x1d)
            v = v - '0';
        else
            v = (v & 0xdf) - 0x37;
        unsigned char b = get_non_eof();
        do {
            if (!(Contmap[b] & 8))
                break;
            int d = (Charmap[b] == 0x1d) ? (int)b - '0' : (int)(b & 0xdf) - 0x37;
            v = v * 8 + d;
            b = *Current_char;
            Current_char++;
            n++;
            if (Charmap[b] == 0)
                b = get_non_eof_rare(b);
        } while (n < 3);
        if (Prep)
            goto done;
        if (fWide == 0 && v != (v & 0xff))
            ERR(0x7e6, v);
        else if (v != (v & 0xffff))
            ERR(0x88c, v);
        if (Charmap[b] == 0x1d)
            WARN(4, 0x7d);
    }
done:
    Current_char--;
    if (fWide != 0)
        return v & 0xffff;
    return (int)(signed char)v;
}

// Copy a // comment to the preprocessor output
// @ 0x10a19400
void __fastcall DumpSlashComment(void)
{
    fwrite("//", 2, 1, I_Eoutput);
    for (;;) {
        unsigned char c = *Current_char;
        unsigned char cls = Charmap[c];
        if (cls == 0) {
            if (c == '?') {
                Current_char++;
                if ((iTrigraphEOS() & 0x40) == 0)
                    continue;
            } else if (c == '\\') {
                Current_char++;
                (putchar)('\\');
                checknl();
                continue;
            } else {
                Current_char++;
                handle_eos();
                continue;
            }
        } else if (cls == 1) {
            Current_char++;
            if (c == '\r')
                continue;
        } else if (cls == 5) {
            return;
        } else {
            Current_char++;
        }
        fputc(c, I_Eoutput);
    }
}

// Copy a /* comment to the preprocessor output
// @ 0x10a194a0
void __fastcall DumpStarComment(void)
{
    fwrite("/*", 2, 1, I_Eoutput);
    for (;;) {
        unsigned char c = *Current_char;
        Current_char++;
        switch (Charmap[c]) {
        case 0:
            if (c == '?') {
                if ((iTrigraphEOS() & 0x40) != 0)
                    break;
            } else if (c == '\\') {
                (putchar)('\\');
                checknl();
            } else {
                handle_eos();
            }
            continue;
        case 1:
            if (c == '\r')
                continue;
            break;
        case 5:
            NoteNewline();
            break;
        case 8:
            {
                unsigned char d = *Current_char;
                Current_char++;
                if (Charmap[d] == 0)
                    d = get_non_eof_rare(d);
                if (d == '/') {
                    fwrite("*/", 2, 1, I_Eoutput);
                    return;
                }
                Current_char--;
            }
            break;
        }
        fputc(c, I_Eoutput);
    }
}

// Skip the rest of a /* comment (the opener is read), counting its lines
// @ 0x10a19600
void __fastcall handle_star_comment(void)
{
    unsigned char* p = Current_char;
    for (;;) {
        unsigned int c;
        for (;;) {
            for (;;) {
                do {
                    c = *p++;
                } while (Contmap[c] & 0x40);
                Current_char = p;
                if (c != 0)
                    break;
                handle_eos();
                p = Current_char;
            }
            if (c != '\n')
                break;
            NoteNewline();
            if (Prep)
                PrepOut('\n');
            p = Current_char;
        }
        if (c != '*')
            continue;
        unsigned char w;
        do {
            for (;;) {
                do {
                    p = Current_char;
                    w = *p;
                    Current_char = p + 1;
                } while (w == '*');
                if (w == '/')
                    return;
                if (w != 0)
                    break;
                handle_eos();
            }
        } while (w == '\\' && ((handle_eos() & 0x10) == 0));
        p = Current_char;
    }
}

// Past white space and comments to the next real character: c is the character just read
// regs: eax = c
// @ 0x10a19720
unsigned char __fastcall skip_cwhite_special(unsigned char c)
{
    do {
        if (c == '/') {
            int r = PchC.m_cxxComments ? SkipComment_Cxx() : SkipComment_C();
            if (r == 0)
                return '/';
        } else if (c == '\\') {
            if (checknl() == 0)
                return '\\';
        } else {
            if (c != 0 && c != 0x1a)
                return c;
            handle_eos();
        }
        do {
            c = *Current_char;
            Current_char++;
        } while (Charmap[c] == 1);
    } while (!(Contmap[c] & 0x20));
    return c;
}

// After a backslash: 1 if a line splice (newline, perhaps after \r) follows and is consumed, else 0
// @ 0x10a197a0
int __fastcall checknl(void)
{
    unsigned char c = *Current_char;
    unsigned char* p = Current_char;
    for (;;) {
        p++;
        if (c >= 0xe)
            break;
        Current_char = p;
        if (c == 0) {
            handle_eos();
            Current_char[-1] = '\\';
            p = Current_char;
        } else {
            if (c == '\n') {
                NoteNewline();
                if (Prep) {
                    if (PrepPreserve && fParsingDefine) {
                        if (LineStart < Current_char)
                            PPWriteTextMode(LineStart, (int)(Current_char - LineStart));
                        LineStart = Current_char;
                    }
                    PrepOut('\n');
                }
                return 1;
            }
            if (c != '\r')
                break;
        }
        c = *p;
    }
    Current_char = p - 1;
    return 0;
}

// Does the line after a backslash-newline start with an identifier character (or a UCN)? The splice is undone
// (the text is rearranged so the scanner sees backslash, newline, then that character) and *pUCN says the character
// began a universal character name.
// stack: pUCN
// @ 0x10a198b0
bool __fastcall isLineContinuation(bool* pUCN)
{
    bool found = false;
    unsigned char cr = 0;
    for (;;) {
        unsigned char c;
        for (; (c = *Current_char) != 0; Current_char++) {
            if (c == '\n') {
                unsigned char nx = Current_char[1];
                Current_char += 2;
                for (;;) {
                    unsigned int f = Contmap[nx];
                    if ((f & 3) != 0 || (signed char)nx < 0) {
                        *pUCN = true;
                        break;
                    }
                    if (nx != '\\') {
                        if (nx != 0)
                            break;
                        io_eob();
                        nx = *Current_char;
                        Current_char++;
                        continue;
                    }
                    if (IsCompleteUCN())
                        *pUCN = true;
                    break;
                }
                Current_char[-1] = nx;
                found = true;
                Current_char -= 2;
                *Current_char = '\n';
                goto fix;
            }
            if (c != '\r')
                goto fix;
            cr = '\r';
        }
        if (io_eob() != 0 || *Current_char == 0)
            break;
    }
fix:
    if (cr != 0) {
        Current_char--;
        *Current_char = cr;
    }
    Current_char[-1] = '\\';
    return found;
}

// The next character, with line splices and trigraphs resolved; end of buffer reads as 0
// @ 0x10a19990
unsigned char __fastcall get_tok_char(void)
{
    unsigned char* p = Current_char + 1;
    if (*Current_char != 0) {
        unsigned char c = *Current_char;
        Current_char = p;
        if (Charmap[c] == 0)
            c = get_non_eof_rare(c);
        return c;
    }
    Current_char = p;
    if (handle_eos() == 0x20) {
        Current_char++;
        return 0;
    }
    unsigned char c = *Current_char;
    Current_char++;
    return c;
}

// The slow path of get_non_eof: c is a special character (end of buffer, ?, \) already read
// regs: eax = c
// @ 0x10a199f0
unsigned char __fastcall get_non_eof_rare(unsigned char c)
{
    if (Charmap[c] != 0x1a) {
        for (;;) {
            while (c == 0 && Tiny_lexer_nesting < 1) {
                handle_eos();
                c = *Current_char;
                Current_char++;
            }
            if (Charmap[c] != 0)
                break;
            unsigned int r;
            if (c == '?') {
                r = iTrigraphEOS() & 0xffffffbf;
            } else {
                if (c != '\\')
                    return c;
                r = checknl();
            }
            if (r == 0)
                return c;
            c = *Current_char;
            Current_char++;
        }
    }
    return c;
}

// At \u or \U (Current_char is on the u): are the hex digits that follow all there? Warns 0x1ac (complete) or 0x1ad
// (some missing); a buffer end inside the digits is stepped over by moving the text.
// @ 0x10a19a70
bool __fastcall IsCompleteUCN(void)
{
    unsigned char buf[12];
    unsigned char* start = Current_char;
    if (*start == 0) {
        if (Macro_depth != 0 || io_eob() != 0)
            return false;
        start = Current_char;
        Current_char[-1] = '\\';
    }
    unsigned char u = *start;
    if (u != 'u' && u != 'U')
        return false;
    bool refill = false;
    Current_char = start + 1;
    int n = 0;
    int nonHex = 0;
    memset(buf, 0, 10);
    int want = (u != 'u') * 4 + 4;
    unsigned char* resume = start;
    if (want != 0) {
        do {
            unsigned char b = *Current_char;
            if ((_pctype[b] & 7) == 0 || (signed char)b < 0) {
                if (b != 0 || Macro_depth != 0 || io_eob() != 0)
                    break;
                refill = true;
            } else {
                buf[n] = b;
                Current_char++;
                n++;
                if ((Contmap[b] & 2) == 0)
                    nonHex++;
            }
        } while (n < want);
        resume = start;
        if (refill) {
            for (int i = n; i > 0; i--) {
                Current_char--;
                *Current_char = buf[i - 1];
            }
            Current_char--;
            *Current_char = u;
            Current_char[-1] = '\\';
            resume = Current_char;
        }
    }
    Current_char = resume;
    bool ok = (n - nonHex) >= want;
    if (ok) {
        WARN(4, 0x1ac);
    } else if (((want >> 2) - nonHex) + n >= want) {
        WARN(4, 0x1ad);
    }
    return ok;
}

// A narrow string converted to wide in the ANSI code page, on the heap of the given lifetime
// regs: eax = life, ebx = s
// @ 0x10a19bf0
unsigned short* __fastcall ANSIToW(char const* s, lifetime_e life)
{
    static unsigned int _acp = GetACP();
    int n = (int)strlen(s) + 1;
    unsigned short* w = (unsigned short*)::operator new(n * 2, life);
    *w = 0;
    MultiByteToWideChar(_acp, 0, s, -1, (LPWSTR)w, n);
    return w;
}
