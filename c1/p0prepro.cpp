// p0prepro.obj: the C front end's preprocessor directives: preprocess (the #-line dispatcher: #if / #ifdef / #ifndef /
// #elif / #else / #endif, #define, #undef, #include, #pragma, #line, #error, #using), the #if stack (incr_ifstack),
// #include file lookup (GetIncludeName, SystemInclude, OpenIncludeFile, in_standard, CheckFileAtPath, SearchAlongEnvVar,
// GetEnvVarPath, MakeP0IncludeDirective), #line (doPoundLineBody), and a few scanner helpers (skipto, next_control,
// do_defined, skip_cnew, skip_NLonly, chk_newline, TrimSpaces ...).
// c1.dll 0x10a14ca0-0x10a16f2a, 26 rows. Status: src/c1/p0prepro.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
//
// c1.h's one-field TokenStreamStack is too small for this module: rename it for the include, then declare the
// real one below.
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack
#include <stdarg.h>
#include <wctype.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>

#define C1_FILE "p0prepro.c"

/* local declarations: to merge into the shared headers */

// The directive keyword numbers is_pkeyword returns; the values are the ones preprocess switches on (names ours).
enum e_token_t {
    PK_IF = 0, PK_ELIF = 1, PK_ELSE = 2, PK_ENDIF = 3, PK_IFDEF = 4, PK_IFNDEF = 5, PK_DEFINE = 6, PK_INCLUDE = 7,
    PK_PRAGMA = 8, PK_UNDEF = 9, PK_LINE = 10, PK_BAD = 0xb, PK_ERROR = 0xc, PK_USING = 0xd, PK_UNSUPP1 = 0xe,
    PK_UNSUPP2 = 0x10
};
// Token kinds this module builds
enum {
    TOK_STRING = 3, TOK_INTEGER = 0x21, TOK_EOD = 0xd9, TOK_SYSINCLUDE = 0xe3, TOK_P15A = 0x15a, TOK_P177 = 0x177,
    TOK_P178 = 0x178, TOK_BLANK = 0x1ab, TOK_STREAM = 0x1ad
};
enum IncludeContext_t { INCCTX_INCLUDE = 0, INCCTX_IMPORT = 1, INCCTX_USING = 2, INCCTX_PRAGMA = 3 };
enum WarningNumber { WARNING_NONE = 0 };
enum MessageNumber { MSG_NONE = 0 };
enum PchXResCode_t { PCHX_NONE = 0, PCHX_1 = 1, PCHX_OK = 2, PCHX_RESTART = 3, PCHX_CREATED = 4 };
enum PchXState_t { PCHXSTATE_NONE = 0, PCHXSTATE_CREATE = 1, PCHXSTATE_USE = 2 };
enum PchDirKind_t { PCHDIR_FILESTAMP = 8 };

#define ERR(n, ...) error((ErrorNumber)(n), ##__VA_ARGS__)
#define WARN(l, n, ...) warning((l), (WarningNumber)(n), ##__VA_ARGS__)
#define FATAL_VA(n, ...) fatal_varargs((FatalNumber)(n), ##__VA_ARGS__)
// the internal-error check of this file: fatal 0x49 with the original line number
#define ICE49(line) fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, line)

struct Id_t;
struct s_defn;

// An identifier [C 0x10a15566: m_name at +4, m_defn at +0xc].
struct Id_t {
    unsigned long m_unk00;
    unsigned char* m_name;                           // +0x04
    unsigned long m_flags;                           // +0x08
    s_defn* m_defn;                                  // +0x0c the current macro definition, or 0
};

// Scanner character classes: Charmap[c] is the class the switches dispatch on, Contmap[c] a bit set
// (bit 0: identifier start, 0x20: not skipped by skip_cwhite_special, 0x40: not a newline, 0x80: interesting).
extern unsigned char Charmap[256];                                                         // 0x10a8be10
extern unsigned int Contmap[];                                                             // 0x10a8bf10 (256 entries)

struct s_string {                                    // a string token's value
    unsigned char* m_text;                           // +0x00
    unsigned short m_len;                            // +0x04
    unsigned short m_flags;                          // +0x06 bit 0 = wide
};
class Type_t {
public:
    unsigned short m_flags;                          // +0x00 0x10 integer, 0x100 derived
    unsigned short m_quals;                          // +0x02
    Type_t const* m_base;                            // +0x04
};
// The value of the token being built (Token::tmpValueme, 0x28 bytes)
union s_lextype {
    unsigned long dw[10];
    s_string str;                                    // TOK_STRING
    struct {                                         // TOK_INTEGER
        Type_t const* type;                          // +0x00
        unsigned long w4;                            // +0x04
        unsigned long lo;                            // +0x08
        unsigned long hi;                            // +0x0c
    } num;
};
class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00
    void* m_top;                                     // +0x04
};
class Token {
public:
    int m_kind;                                      // +0x00
    unsigned long m_pos;                             // +0x04
    s_lextype m_val;                                 // +0x08
    static LifetimeStack tokenLife;                  // 0x10a9c8b0
    static s_lextype tmpValueme;                     // 0x10a9c8b8
};
Token* __fastcall AllocToken(e_token_t t, lifetime_e life, s_lextype const& v);           // 0x10a05d90
extern Token const* HardToken[];                     // 0x10a8a668 one preallocated token per hard token number
// hard tokens this module hands back: the "nothing to emit" token and the #line placeholder, and the end of directive
#define HT_NONE (HardToken[(0x10a8a880 - 0x10a8a668) / 4])
#define HT_LINE (HardToken[(0x10a8a89c - 0x10a8a668) / 4])
#define HT_EOD (HardToken[TOK_EOD])
extern lifetime_e currentTreeLife;                                                         // 0x10a8a300

// The streams of tokens: the input stack and the output stack (the tokens a directive builds go to the output stack)
class __declspec(novtable) TokenStream {
public:
    virtual Token const* getTokenWorker() = 0;       // slot 0
    virtual Token const* peekToken() = 0;            // slot 1
    virtual void pushToken(Token const* t) = 0;      // slot 2
    virtual void saveToken(Token const* t) = 0;      // slot 3
    unsigned long m_posA;                            // +0x04 the position given to the input stack while this is on it
};
struct StreamNode {                                  // 0x14 bytes
    TokenStream* m_stream;                           // +0x00
    StreamNode* m_next;                              // +0x04
    unsigned long m_pos;                             // +0x08
    int m_flag;                                      // +0x0c
    void (__fastcall* m_cleanup)(void);              // +0x10
};
class Filename {
public:
    struct NameRec { unsigned long m_unk; unsigned char* m_text; };
    NameRec* m_name;                                 // +0x00
    unsigned char m_unk04[0xb];
    bool m_fOnce;                                    // +0x0f #pragma once seen
    unsigned char m_unk10[4];
    Id_t* m_canon;                                   // +0x14
    static Id_t* __fastcall GetNormalizedIdForFileName(unsigned char*);                    // 0x10a59240
};
class TokenStreamStack {                             // replaces c1.h's one-field class
public:
    union {
        Position m_pos;                              // +0x00
        unsigned long m_raw;
    };
    StreamNode* m_top;                               // +0x04
    void newTOS(lifetime_e life, bool f);            // 0x10a05610 (in eax; this = &tokenOutputStack)
    TokenStream* popStream();                        // 0x10a05c90
    Token const* getToken();                         // 0x10a0f930
    Filename* getCurrentFileNameSym() const;         // 0x10a09280
};
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560
extern TokenStreamStack tokenOutputStack;                                                  // 0x10abb558

// positions
class SymbolTableManager_t {
public:
    Filename* GetFileNameSymbol(unsigned char* name);                                      // 0x10a56f00
    Filename* GetFileNameSymbolByNormalizedId(Id_t* id);                                   // 0x10a56ee0
    Filename* PutNewFileNameSymbolWithNormalizedId(unsigned char* name, Id_t* id);         // 0x10a56e50
};
struct PositionMapItem_t {
    unsigned long m_first;                           // +0x00 first key of the range
    unsigned long m_second;                          // +0x04 line the range starts at
    Filename* m_file;                                // +0x08
};
template<class T, int N> class stack_T {
public:
    T* m_top;
};
class PositionGenerator_t {
public:
    class PositionMap_t {
    public:
        PositionMapItem_t* AllocItem();              // 0x10a0e960
    };
    static stack_T<bool, 0> m_state;                 // 0x10a9c8e0
};
extern PositionGenerator_t::PositionMap_t gPositionMap;                                    // 0x10a8b2b8
extern unsigned long CurPosition;                                                          // 0x10a8b2b4

// the #include substitution table (/FI, #pragma include_alias)
struct s_StringSubstitution_t {
    unsigned char* GetString(unsigned char* name, bool& fSys);                              // 0x10a138e0
};
struct PchS_s {                                      // only the fields read here
    unsigned char m_unk00[0x5c];
    s_StringSubstitution_t* m_subst;                 // +0x5c
    unsigned char m_unk60[0x90];
    SymbolTableManager_t* m_symtab;                  // +0xf0
};
extern PchS_s PchS;                                                                        // 0x10a8a4f0
struct PchC_s {                                      // only the bytes read here
    unsigned char m_unk0[4];
    bool m_fCxx;                                     // +0x04 0x10a8b2ec: C++ comments (and no digraph #)
    unsigned char m_unk5[0x15];
    bool m_fNoLine;                                  // +0x1a 0x10a8b302: no #line output
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8

// scanner / preprocessor state
extern bool Prep;                                                                          // 0x10a8bcdd
extern bool PrepPreserve;                                                                  // 0x10a8bcde
extern bool fPrependDefine;                                                                // 0x10a8bce4
extern unsigned char* LineStart;                                                           // 0x10a8bcf0
extern int Prep_ifstack;                                                                   // 0x10a8bcf4
extern unsigned int ifstack_sizeof;                                                        // 0x10a8bdd8
extern int* ifstack;                                                                       // 0x10a9c8e8
extern char* Path_chars;                                                                   // 0x10a8bd20
extern unsigned char* PchCFile;                                                            // 0x10a8bcb4
extern bool PchCreateFlag;                                                                 // 0x10a8bcba
extern PchXState_t PchXState;                                                              // 0x10ab66f0
extern int Fdepth;                                                                         // 0x10a8be00
extern unsigned int LexState;                                                              // 0x10a8af8c scanner state bits
extern int Tiny_lexer_nesting;                                                             // 0x10a9af98
extern Id_t* pCurId;                                                                       // 0x10ab5f44
extern unsigned char StringBuffer[0x4000];                                                 // 0x10ab1de8
extern bool ShowIncludes;                                                                  // 0x10ab1de2
extern bool fGenPersistPch;                                                                // 0x10ab5f6d
extern _iobuf* I_Eoutput;                                                                  // 0x10ab5f60
extern char const* Tokstrings_text[];                                                      // 0x10a8c320
struct s_list_void {                                 // s_list<void*>
    unsigned short m_count;                          // +0x00
    unsigned short m_unk02[3];
    void** m_items;                                  // +0x08
};
extern s_list_void* listAssemblyIncludes;                                                  // 0x10ab5f0c
extern s_list_void* listIncludes;                                                          // 0x10ab5f18
// "#else", "#endif", ... the directive names (arrays in .rdata)
extern char const PPelse_str[];                                                            // 0x10a7a7b4
extern char const PPendif_str[];                                                           // 0x10a7a7bc
extern char const PPifel_str[];                                                            // 0x10a7a7c4
extern char const PPundef_str[];                                                           // 0x10a7a7d8
extern char const PPinclude_str[];                                                         // 0x10a7a7e0
extern char const PPifdef_str[];                                                           // 0x10a7a7ec
extern char const PPifndef_str[];                                                          // 0x10a7a7f4
extern char const PPline_str[];                                                            // 0x10a7a7fc
extern bool fMessagesLoaded;                                                               // 0x10a89843

struct memfile_t {                                   // the in-memory file of the #if text a PCH replays
    long m_len;                                      // +0x00
    unsigned char* m_unk04;                          // +0x04
    unsigned char* m_cur;                            // +0x08
    unsigned char* m_base;                           // +0x0c
};
extern memfile_t* PchValMfile;                                                             // 0x10a8a380

// 0x10a0e800: the page-reserving scratch buffer #error's text is gathered in
class CScratchBuffer {
public:
    unsigned long m_unk00;                           // +0x00
    unsigned char* m_base;                           // +0x04
    unsigned char m_fLive;                           // +0x08
    void Create(unsigned long cbReserve, unsigned long cbCommit);                           // 0x10a0e800
};

// the incremental parse manager: the slots used here
struct IncrParseMgr {
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4();
    virtual void v5(); virtual void v6(); virtual void v7(); virtual void v8(); virtual void v9();
    virtual bool noteStartCondCompTrue();            // slot 10 (+0x28)
    virtual bool noteEndCondCompTrue();              // slot 11 (+0x2c)
};
extern IncrParseMgr* pIPM;                                                                 // 0x10aa4ac4

// the warning state table: only the pending-push/pop flag
class WarningTable_t {
public:
    unsigned char m_unk00[0x10];
    int m_mode;                                      // +0x10 0 idle, 1: a push seen, 2: pop at the end of the next line
    void PopState();                                 // 0x10a0e0d0
};
extern WarningTable_t* WarnTable;                                                          // 0x10a8ad48

// error.obj / messages
bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
void __cdecl message_continuation(MessageNumber n, ...);                                   // 0x10a50e40
namespace {
class DiagnosticState_t {                            // anonymous in the original (?A0x125bd505)
public:
    void BeginDiagnostic(Position pos);                                                     // 0x10a50fd0
    void EndDiagnostic();                                                                   // 0x10a51030
};
}

// scanner / io helpers of other objs
unsigned char __fastcall skip_cwhite(void);                                                // 0x10a0e1f0
unsigned char __fastcall skip_cwhite_special(unsigned char c);                             // 0x10a19720
unsigned char __fastcall get_non_eof(void);                                                // 0x10a055e0
unsigned char __fastcall get_non_eof_rare(unsigned char c);                                // 0x10a199f0
int __fastcall handle_eos(void);                                                           // 0x10a0def0
int __fastcall SkipComment_Cxx(void);                                                      // 0x10a059f0
int __fastcall SkipComment_C(void);                                                        // 0x10a05af0
bool __fastcall IsCompleteUCN(void);                                                       // 0x10a19a70
bool __fastcall IsBeginningOfUnicodeCharacter(unsigned char c);                            // 0x10a059d0
unsigned int __fastcall GetMultiByteString(unsigned char* dst);                            // 0x10a06550
unsigned int __fastcall GetMultiByteId(void);                                              // 0x10a063a0
bool __fastcall GetId(void);                                                               // 0x10a069e0
int __fastcall GetBytesPerCharacter(unsigned char c, bool f);                              // 0x10a06940
void __fastcall EmitDigraphWarnings(char* s);                                              // 0x10a01d90
e_token_t __fastcall is_pkeyword(char* name);                                              // 0x10a0ad90
__int64 __fastcall do_constexpr(void);                                                     // 0x10a01740
bool __fastcall can_get_non_white(int* pflags);                                            // 0x10a0db20
bool __fastcall tl_getid(unsigned char c);                                                 // 0x10a0d760
void __fastcall define(bool fFromPCH);                                                     // 0x10a0b330
void __fastcall undefine(void);                                                            // 0x10a0b210
void __fastcall emit_line(void);                                                           // 0x10a081d0
int __fastcall NestedInclude(unsigned char* name, bool fSys, unsigned char* dir, unsigned int cb, bool fOnce);   // 0x10a08130
void __fastcall PushNewOpenFile(Filename* file, int mode, int fd, bool fBrowser, bool fX);  // 0x10a07940
int __fastcall OpenFileName(unsigned char* name);                                          // 0x10a4a370
Id_t* __fastcall GetIdForString(char const* s);                                            // 0x10a06de0
char* __fastcall WToUTF8(unsigned short const*, lifetime_e);                               // 0x10a09200
unsigned short* __fastcall UTF8ToW(char const*, lifetime_e);                               // 0x10a09380
int __fastcall mfputc(int c, memfile_t* mf);                                               // 0x10a26ad0
PchXResCode_t __fastcall PchDirLex();                                                      // 0x10a4b520
PchXResCode_t __fastcall PchDirInclude(unsigned char* name);                               // 0x10a4b700
void __fastcall PchDirPath(unsigned char* name, int fd);                                   // 0x10a4b7e0
long __fastcall PchDirifeval(long val);                                                    // 0x10a4b3d0
void __fastcall PchWriteDirString(PchDirKind_t kind, long val, unsigned char* str);        // 0x10a4b000
Token const* __fastcall prep_pragma(bool f);                                               // 0x10a13a20
Token const* __fastcall gather_pragma();                                                   // 0x10a13ec0

// prototypes for functions of this module used before their definitions
int __fastcall incr_ifstack(void);
unsigned char* __fastcall SystemInclude(bool fReport);
void __fastcall PchLexScan(void);
unsigned char* __fastcall GetIncludeName(IncludeContext_t ctx, bool* pfSys);
void __fastcall printHeaderName(int name, unsigned char* unused);
int __fastcall OpenIncludeFile(unsigned char* name, bool fSys, unsigned char* unused1, unsigned int unused2);
Token const* __fastcall MakeP0IncludeDirective(void);
Token const* __fastcall doPoundLineBody(void);
Token const* __fastcall doPoundInclude(unsigned char* name, bool fSys);
int __fastcall skipto(int ctx);
int __fastcall CheckFileAtPath(unsigned char* name, unsigned char* dir, bool fDirOfFile, bool fOpen, unsigned char* buf,
                               unsigned int cbBuf, bool fSys);
int __fastcall in_standard(unsigned char* buf, bool fOpen, unsigned char* name, unsigned int cbBuf, bool fAsm, bool fSys);
bool __fastcall SearchAlongEnvVar(char const* file, char const* envVar, char* out, unsigned int cbOut);
char* __fastcall GetEnvVarPath(char const* path, char* out, unsigned int cb);
void __fastcall chk_newline(char const* directive);
void __fastcall skip_quoted(unsigned char quote);
e_token_t __fastcall next_control(void);
int __fastcall do_defined(Id_t* id);
void __fastcall skip_cnew(void);
void __fastcall handle_backslash_newline_in_slash_comment(void);
void __fastcall skip_NLonly(void);
unsigned char* __fastcall TrimSpaces(unsigned char* start, unsigned char* end);
bool __fastcall fStrCleanCmp(unsigned char* a, unsigned char* b);
template<size_t N> int __cdecl sprintf(char (&buf)[N], char const* fmt, ...);
bool __fastcall isAbsolutePath(unsigned char* path);

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------- the #if stack

// @ 0x10a14ca0
// Push a level on the #if stack (ifstack, grown 0x20 entries at a time); the new index is returned.
int __fastcall incr_ifstack(void)
{
    int i = ++Prep_ifstack;
    int* p = ifstack;
    if (ifstack_sizeof <= (unsigned int)i) {
        if (ifstack_sizeof == 0) {
            ifstack_sizeof = 0x20;
            p = (int*)malloc(0x80);
        } else {
            size_t cb = ifstack_sizeof * 8;
            ifstack_sizeof = ifstack_sizeof * 2;
            p = (int*)realloc(ifstack, cb);
        }
        if (p == 0)
            fatal(FATAL_NOMEM);
    }
    ifstack = p;
    return i;
}

// ---------------------------------------------------------------------------------------------------- #include

// @ 0x10a14d10
// The <name> of a system #include, read raw into StringBuffer. 0 when the line ends first (and fReport is off).
unsigned char* __fastcall SystemInclude(bool fReport)
{
    unsigned char* p = StringBuffer;
    unsigned char c = skip_cwhite();
    if (c == '\n') {
        Current_char--;
        if (!fReport)
            return 0;
        ERR(0x7dc);
    }
    unsigned int saved = (LexState >> 11) & 1;
    LexState |= 0x800;
    for (;;) {
        if (c == '>')
            break;
        if (c == '\n') {
            Current_char--;
            if (!fReport) {
                LexState ^= (saved << 11 ^ LexState) & 0x800;
                return 0;
            }
            ERR(0x7dd);
            break;
        }
        *p++ = c;
        c = *Current_char++;
        if (Charmap[c] == 0)
            c = get_non_eof_rare(c);
    }
    if (p != StringBuffer)
        p = TrimSpaces(StringBuffer, p);
    *p = 0;
    LexState ^= (saved << 11 ^ LexState) & 0x800;
    return StringBuffer;
}

// @ 0x10a14e10
// Copy the rest of a #if line into PchValMfile (whitespace and comments squeezed to one space outside quotes).
void __fastcall PchLexScan(void)
{
    unsigned char c = skip_cwhite();
    memfile_t* mf = PchValMfile;
    mf->m_cur = mf->m_base;
    mf->m_len = 0;
    mf->m_unk04 = mf->m_base;
    int quote = 0;                                   // 0: outside, 2: in a "string", 1: in a 'char'
    for (;;) {
        switch (Charmap[c]) {
        case 0:                                      // a backslash: keep it and the character after it
            mfputc((signed char)c, mf);
            c = *Current_char++;
            break;
        case 1:                                      // white space
        squeeze:
            if (quote == 0) {
                c = skip_cwhite();
                if (c != '\n')
                    mfputc(' ', mf);
                continue;
            }
            break;
        case 3:                                      // a comment
            if ((PchC.m_fCxx ? SkipComment_Cxx() : SkipComment_C()) != 0)
                goto squeeze;
            break;
        case 5:                                      // end of the line
            mfputc((signed char)c, mf);
            Current_char--;
            return;
        case 0x15:
            quote = (quote != 2) ? 2 : 0;
            break;
        case 0x16:
            quote = (quote != 1) ? 1 : 0;
            break;
        }
        mfputc((signed char)c, mf);
        c = *Current_char++;
    }
}

// @ 0x10a14f30
// regs: ctx edi
// The file name of an #include / #import / #using (or #pragma include_alias when ctx is 3): "name" or <name>.
unsigned char* __fastcall GetIncludeName(IncludeContext_t ctx, bool* pfSys)
{
    bool fPrep = Prep;
    LexState |= 0x800;
    Prep = false;
    Token const* t = tokenInputStack.getToken();
    LexState &= ~0x800u;
    Prep = fPrep;
    unsigned char* name;
    if (t->m_kind == TOK_STRING) {
        if ((t->m_val.str.m_flags & 1) && ctx != INCCTX_PRAGMA)
            ERR(0x7d2);
        name = t->m_val.str.m_text;
        if (pfSys)
            *pfSys = false;
    } else if (t->m_kind == TOK_SYSINCLUDE) {
        name = SystemInclude(ctx != INCCTX_PRAGMA);
        if (name == 0) {
            skip_cnew();
            return 0;
        }
        if (pfSys) {
            *pfSys = true;
            return name;
        }
    } else {
        skip_cnew();
        if (ctx == INCCTX_PRAGMA)
            return 0;
        static char const names[3][9] = { "#include", "#import\0", "#using\0\0" };
        ERR(0x7d6, names[ctx], Tokstrings_text[t->m_kind]);
        name = (unsigned char*)"";
        if (ctx == INCCTX_INCLUDE)
            currentTreeLife = LIFE_3;
    }
    return name;
}

// @ 0x10a15020
// /showIncludes: "Note: including file: <indent>name" to stderr, indented by the include depth.
void __fastcall printHeaderName(int name, unsigned char* unused)
{
    char indent[1025];
    char msg[0x760];
    sprintf(indent, "%*c", Fdepth > 0x400 ? 0x400 : Fdepth, 0x20);
    if (!fMessagesLoaded) {
        preloadMessages();
        fMessagesLoaded = true;
    }
    _message* m = __MSGTAB;
    while (m->number != 0 && m->number != 0x198)
        m++;
    format(msg, m->text, 0x76e, indent, name);
    WriteMessageWorker(msg, (unsigned int)strlen(msg) + 1, (FILE*)((char*)__iob_func() + 0x40));
}

// @ 0x10a15100
// regs: name eax
// Find and open the file of an #include. Returns its handle; -1 when it is not found (fatal unless shutting down),
// -3 when it has had #pragma once, -4 when the PCH replay consumed the #include.
int __fastcall OpenIncludeFile(unsigned char* name, bool fSys, unsigned char* unused1, unsigned int unused2)
{
    if (Fdepth == 0) {
        if (PchCFile != 0 && fStrCleanCmp(PchCFile, name))
            PchCreateFlag = true;
        if (PchXState != PCHXSTATE_NONE) {
            PchXResCode_t rc = PchDirInclude(name);
            if (rc == PCHX_1)
                return -4;
            if (rc == PCHX_OK && PchXState != PCHXSTATE_CREATE) {
                chk_newline(PPinclude_str);
                return -4;
            }
        }
    }
    chk_newline(PPinclude_str);
    unsigned char* subst = PchS.m_subst->GetString(name, fSys);
    if (subst != 0)
        name = subst;
    if (strchr(Path_chars, *name) == 0 && (strchr(Path_chars, ':') == 0 || name[1] != ':')) {
        // relative: the including file's directory first (for "name"), then the include path
        int r;
        if (fSys || (r = NestedInclude(name, true, 0, 0, false)) == -1)
            r = in_standard(0, true, name, 0, false, fSys);
        return r;
    }
    // absolute
    if (_waccess_s((wchar_t const*)UTF8ToW((char*)name, LIFE_3), 0) == 0) {
        Id_t* nid = Filename::GetNormalizedIdForFileName(name);
        Filename* fn = PchS.m_symtab->GetFileNameSymbolByNormalizedId(nid);
        if (fn != 0 && fn->m_fOnce)
            return -3;
        int fd = OpenFileName(name);
        if (fd != -1) {
            if (fn == 0)
                fn = PchS.m_symtab->PutNewFileNameSymbolWithNormalizedId(name, nid);
            else
                fn->m_canon = GetIdForString((char*)name);
            PushNewOpenFile(fn, 0, fd, true, false);
            if (ShowIncludes)
                printHeaderName((int)name, 0);
            if (PchXState == PCHXSTATE_CREATE || fGenPersistPch) {
                struct _stat64i32 st;
                _fstat64i32(fd, &st);
                PchWriteDirString(PCHDIR_FILESTAMP, (long)st.st_mtime, name);
            }
            return fd;
        }
    }
    fatal_io_CRT(FATAL_OPEN, 0x157, name);
    return -1;
}

// @ 0x10a15330
// The tokens that stand for an #include in the token stream: a stream holding {blank, P178, EOD}.
Token const* __fastcall MakeP0IncludeDirective(void)
{
    lifetime_e life = Token::tokenLife.m_cur;
    tokenOutputStack.newTOS(life, false);
    Token::tmpValueme.dw[0] = tokenOutputStack.m_top->m_stream->m_posA;
    tokenOutputStack.m_top->m_stream->saveToken(AllocToken((e_token_t)TOK_BLANK, Token::tokenLife.m_cur, Token::tmpValueme));
    tokenOutputStack.m_top->m_stream->saveToken(AllocToken((e_token_t)TOK_P178, Token::tokenLife.m_cur, Token::tmpValueme));
    tokenOutputStack.m_top->m_stream->saveToken(HT_EOD);
    Token::tmpValueme.dw[0] = (unsigned long)tokenOutputStack.popStream();
    return AllocToken((e_token_t)TOK_STREAM, Token::tokenLife.m_cur, Token::tmpValueme);
}

// ---------------------------------------------------------------------------------------------------- preprocess

// @ 0x10a154a0
// The scanner has seen a # at the start of a line: read the directive and carry it out. Returns the token to hand to
// the parser (HT_NONE: nothing to emit).
Token const* __fastcall preprocess(void)
{
    unsigned char c;
    char* name;
    e_token_t kw;
    int r;
    for (;;) {
        c = *Current_char++;
        if (Contmap[c] & 1) {
            GetId();
            break;
        }
        switch (Charmap[c]) {
        case 0:
            if ((handle_eos() & 0xffffffaf) != 0)
                continue;
            if (c != '\\' || !IsCompleteUCN())
                goto bad;
            GetMultiByteId();
            goto have;
        case 1:
            continue;
        case 3:
            if ((PchC.m_fCxx ? SkipComment_Cxx() : SkipComment_C()) == 0)
                goto bad;
            continue;
        case 5:
            return HT_NONE;
        case 0x21:
        case 0x22:
            if ((signed char)c >= 0)
                goto bad;
            GetMultiByteId();
            goto have;
        default:
            goto bad;
        }
    }
have:
    name = (char*)pCurId->m_name;
    currentTreeLife = LIFE_3;
    for (;;) {
        kw = is_pkeyword(name);
        bool fPrep = Prep;
        switch (kw) {
        case PK_IF: {
            long cond;
            if (Fdepth == 0 && PchXState != PCHXSTATE_NONE) {
                PchLexScan();
                if (PchDirLex() == PCHX_1) {
                    currentTreeLife = LIFE_3;
                    return HT_NONE;
                }
                if (PchXState == PCHXSTATE_USE) {
                    cond = PchDirifeval(0);
                } else {
                    LexState |= 0x1000;
                    Prep = false;
                    long v = (long)do_constexpr();
                    LexState &= ~0x1000u;
                    Prep = fPrep;
                    chk_newline(PPifel_str);
                    cond = PchDirifeval(v);
                }
            } else {
                LexState |= 0x1000;
                Prep = false;
                cond = (long)do_constexpr();
                LexState &= ~0x1000u;
                Prep = fPrep;
                chk_newline(PPifel_str);
            }
            if (cond != 0 || (r = skipto(5)) == 3) {
                if (!pIPM->noteStartCondCompTrue())
                    ICE49(0x3c2);
                ifstack[incr_ifstack()] = (cond == 0) * 2 + 1;
                if (!PchC.m_fNoLine && cond == 0)
                    emit_line();
                currentTreeLife = LIFE_3;
                return HT_NONE;
            }
            if (!PchC.m_fNoLine)
                emit_line();
            break;
        }
        case PK_ELIF: {
            if (Prep_ifstack < 0)
                FATAL_VA(0x12);
            int top = ifstack[Prep_ifstack--];
            if (top == 3)
                FATAL_VA(0x12);
            if (!pIPM->noteEndCondCompTrue())
                ICE49(0x401);
            do {
                r = skipto(5);
            } while (r != 4);
            if (!PchC.m_fNoLine)
                emit_line();
            currentTreeLife = LIFE_3;
            return HT_NONE;
        }
        case PK_ELSE: {
            if (Prep_ifstack < 0 || ifstack[Prep_ifstack--] != 1)
                FATAL_VA(0x13);
            if (!pIPM->noteEndCondCompTrue())
                ICE49(0x431);
            chk_newline(PPelse_str);
            skipto(6);
            if (!PchC.m_fNoLine)
                emit_line();
            currentTreeLife = LIFE_3;
            return HT_NONE;
        }
        case PK_ENDIF:
            if (!pIPM->noteEndCondCompTrue())
                ICE49(0x44a);
            if (Prep_ifstack < 0) {
                Prep_ifstack--;
                FATAL_VA(0x14);
            }
            Prep_ifstack--;
            if (!PchC.m_fNoLine)
                emit_line();
            if (PchC.m_fCxx)
                skip_cnew();
            else
                chk_newline(PPendif_str);
            currentTreeLife = LIFE_3;
            return HT_NONE;
        case PK_IFDEF:
        case PK_IFNDEF: {
            long v;
            if (Fdepth == 0 && PchXState != PCHXSTATE_NONE) {
                PchLexScan();
                if (PchDirLex() == PCHX_1) {
                    currentTreeLife = LIFE_3;
                    return HT_NONE;
                }
                long arg = 0;
                if (PchXState != PCHXSTATE_USE) {
                    c = skip_cwhite();
                    if (Contmap[c] & 1) {
                        GetId();
                    } else {
                        if ((signed char)c >= 0 && (c != '\\' || !IsCompleteUCN()))
                            FATAL_VA(0x10);
                        GetMultiByteId();
                    }
                    int def = pCurId->m_defn != 0;
                    chk_newline(kw == PK_IFDEF ? PPifdef_str : PPifndef_str);
                    arg = (kw == PK_IFNDEF) ? !def : def;
                }
                v = PchDirifeval(arg);
            } else {
                c = skip_cwhite();
                if (Contmap[c] & 1) {
                    GetId();
                } else {
                    if ((signed char)c >= 0 && (c != '\\' || !IsCompleteUCN()))
                        FATAL_VA(0x10);
                    GetMultiByteId();
                }
                int def = pCurId->m_defn != 0;
                chk_newline(kw == PK_IFDEF ? PPifdef_str : PPifndef_str);
                v = (kw == PK_IFNDEF) ? !def : def;
            }
            if (v != 0 || (r = skipto(5)) == 3) {
                if (!pIPM->noteStartCondCompTrue())
                    ICE49(0x351);
                ifstack[incr_ifstack()] = (v == 0) * 2 + 1;
                currentTreeLife = LIFE_3;
                return HT_NONE;
            }
            break;
        }
        case PK_DEFINE:
            if (Prep && PrepPreserve) {
                LineStart = Current_char;
                fPrependDefine = true;
            }
            define(false);
            currentTreeLife = LIFE_3;
            return HT_NONE;
        case PK_INCLUDE: {
            bool fSys;
            unsigned char* file = GetIncludeName(INCCTX_INCLUDE, &fSys);
            if (file == 0) {
                currentTreeLife = LIFE_3;
                return HT_NONE;
            }
            return doPoundInclude(file, fSys);
        }
        case PK_PRAGMA:
            if (Fdepth == 0 && PchXState != PCHXSTATE_NONE) {
                PchLexScan();
                if (PchDirLex() == PCHX_1) {
                    currentTreeLife = LIFE_3;
                    return HT_NONE;
                }
            }
            if (Prep)
                return prep_pragma(true);
            return gather_pragma();
        case PK_UNDEF:
            if (Prep && PrepPreserve)
                LineStart = Current_char;
            c = skip_cwhite();
            if (Contmap[c] & 1) {
                GetId();
            } else if (IsBeginningOfUnicodeCharacter(c)) {
                GetMultiByteId();
            } else {
                WARN(1, 6);
                chk_newline(PPundef_str);
                currentTreeLife = LIFE_3;
                return HT_NONE;
            }
            undefine();
            chk_newline(PPundef_str);
            currentTreeLife = LIFE_3;
            return HT_NONE;
        case PK_LINE:
            if (Fdepth == 0 && PchXState != PCHXSTATE_NONE)
                return HT_LINE;
            return doPoundLineBody();
        case PK_BAD:
            FATAL_VA(0x15, name);
        case PK_ERROR: {
            // #error: gather the text of the line, then stop the compile with it
            CScratchBuffer sb;
            sb.Create(0x4000, 0x400);
            unsigned char* base = sb.m_base;
            unsigned char* p = base;
            for (;;) {
                unsigned char ch = *Current_char;
                unsigned char cls = Charmap[ch];
                Current_char++;
                if (cls != 0) {
                    if (cls == 5) {
                        Current_char--;
                        *p = 0;
                        FATAL_VA(0xbd, base);
                    }
                    if (cls == '!') {
                        int n = GetBytesPerCharacter(ch, false);
                        *p++ = ch;
                        for (int i = 1; i < n; i++)
                            *p++ = get_non_eof();
                        continue;
                    }
                    *p++ = ch;
                    continue;
                }
                if (ch == '\\' && IsCompleteUCN()) {
                    p += GetMultiByteString(p);
                    continue;
                }
                if ((handle_eos() & 0xffffffaf) == 0)
                    *p++ = ch;
            }
        }
        case PK_USING: {
            Prep = false;
            tokenOutputStack.newTOS(Token::tokenLife.m_cur, false);
            tokenOutputStack.m_top->m_stream->saveToken(AllocToken((e_token_t)TOK_P15A, Token::tokenLife.m_cur, Token::tmpValueme));
            Token const* t;
            do {
                t = tokenInputStack.getToken();
                tokenOutputStack.m_top->m_stream->saveToken(t);
            } while (t->m_kind != TOK_EOD);
            Token::tmpValueme.dw[0] = (unsigned long)tokenOutputStack.popStream();
            currentTreeLife = LIFE_3;
            Prep = fPrep;
            if (fPrep)
                return HT_NONE;
            return AllocToken((e_token_t)TOK_STREAM, Token::tokenLife.m_cur, Token::tmpValueme);
        }
        case PK_UNSUPP1:
        case PK_UNSUPP2:
            ERR(0xad5);
            skip_cnew();
            currentTreeLife = LIFE_3;
            return HT_NONE;
        default:
            currentTreeLife = LIFE_3;
            return HT_NONE;
        }
        // a skipped group ended: 2 = at an #elif (evaluate it as an #if), anything else = done
        if (r != 2) {
            currentTreeLife = LIFE_3;
            return HT_NONE;
        }
        name = (char*)"if";
    }
bad:
    ERR(0x7e3, (unsigned int)c);
    skip_cnew();
    return HT_NONE;
}

// @ 0x10a15e00
// #line number ["file"]: set the line number and file name of the following lines.
Token const* __fastcall doPoundLineBody(void)
{
    bool fPrep = Prep;
    Prep = false;
    Token const* t = tokenInputStack.getToken();
    if (t->m_kind != TOK_INTEGER) {
    badnum:
        ERR(0x7d5, Tokstrings_text[t->m_kind]);
        skip_cnew();
        Prep = fPrep;
        currentTreeLife = LIFE_3;
        return HT_NONE;
    }
    Type_t const* ty = t->m_val.num.type;
    while (ty->m_flags & 0x100)
        ty = ty->m_base;
    if (!(ty->m_flags & 0x10))
        goto badnum;
    __int64 v = ((__int64)t->m_val.num.hi << 32) | t->m_val.num.lo;
    if (v < 1 || v > 0xffffff) {
        DiagnosticState_t ds;
        ds.BeginDiagnostic(tokenInputStack.m_pos);
        WARN(PchC.m_fCxx ? 4 : 1, 0x70, 0xffffff);
        message_continuation((MessageNumber)0x17b6, 0xffffff);
        ds.EndDiagnostic();
    }
    long line = (long)t->m_val.num.lo - 1;
    t = tokenInputStack.getToken();
    Prep = fPrep;
    Filename* file;
    if (t->m_kind == TOK_STRING) {
        if (t->m_val.str.m_flags & 1) {
            ERR(0x7d2);
            t = 0;
            file = tokenInputStack.getCurrentFileNameSym();
        } else if (strcmp((char*)t->m_val.str.m_text, (char*)tokenInputStack.m_pos.getFileName()) == 0) {
            t = 0;
            file = tokenInputStack.getCurrentFileNameSym();
        } else {
            file = PchS.m_symtab->GetFileNameSymbol(t->m_val.str.m_text);
            if (file == 0)
                file = tokenInputStack.getCurrentFileNameSym();
        }
    } else if (t->m_kind == TOK_EOD) {
        t = 0;
        file = tokenInputStack.getCurrentFileNameSym();
    } else {
        ERR(0x852, t->m_kind);
        skip_cnew();
        currentTreeLife = LIFE_3;
        return HT_NONE;
    }
    if (PositionGenerator_t::m_state.m_top != 0 && *PositionGenerator_t::m_state.m_top) {
        unsigned long key = ++CurPosition;
        PositionMapItem_t* it = gPositionMap.AllocItem();
        it->m_first = key;
        it->m_second = line;
        it->m_file = file;
    }
    tokenInputStack.m_raw = CurPosition;
    if (Prep) {
        emit_line();
        Token const* r = HT_NONE;
        chk_newline(PPline_str);
        currentTreeLife = LIFE_3;
        return r;
    }
    tokenOutputStack.newTOS(LIFE_0, false);
    tokenOutputStack.m_top->m_stream->saveToken(AllocToken((e_token_t)TOK_P177, Token::tokenLife.m_cur, Token::tmpValueme));
    if (t != 0)
        tokenOutputStack.m_top->m_stream->saveToken(t);
    tokenOutputStack.m_top->m_stream->saveToken(HT_EOD);
    Token::tmpValueme.dw[0] = (unsigned long)tokenOutputStack.popStream();
    Token const* r = AllocToken((e_token_t)TOK_STREAM, Token::tokenLife.m_cur, Token::tmpValueme);
    chk_newline(PPline_str);
    currentTreeLife = LIFE_3;
    return r;
}

// @ 0x10a160b0
// regs: fSys eax
Token const* __fastcall doPoundInclude(unsigned char* name, bool fSys)
{
    int fd = OpenIncludeFile(name, fSys, 0, 0);
    if (fd > -1)
        return MakeP0IncludeDirective();
    return HT_NONE;
}

// @ 0x10a160d0
// Skip a group that is not compiled, to its #elif (2), #else (3) or #endif (4). ctx 5: any; 6: after an #else, so
// another #else or #elif is an error.
int __fastcall skipto(int ctx)
{
    int depth = 0;
    for (;;) {
        int found = 0xb;
        for (;;) {
            e_token_t kw = next_control();
            if (kw == PK_IF || kw == PK_IFDEF || kw == PK_IFNDEF) {
                depth++;
                continue;
            }
            if (kw == PK_ELIF) {
                break;
            }
            if (kw == PK_ELSE) {
                found = 2;
                break;
            }
            if (kw == PK_ENDIF) {
                if (depth == 0) {
                    unsigned char c = skip_cwhite();
                    if (c == '\n') {
                        Current_char--;
                        return 4;
                    }
                    if (!PchC.m_fCxx)
                        WARN(1, 0x43, PPendif_str);
                    skip_cnew();
                    return 4;
                }
                depth--;
            }
        }
        if (depth == 0) {
            if (ctx == 6)
                FATAL_VA(0x16);
            if (found != 2)
                return 2;
            if (!PchC.m_fCxx) {
                chk_newline(PPelse_str);
                return 3;
            }
            skip_cnew();
            return 3;
        }
    }
}

// ---------------------------------------------------------------------------------------------------- file lookup

// @ 0x10a161c0
// regs: buf ecx
// Build dir + name in buf (a local buffer when buf is 0; dir is a directory, or with fDirOfFile the name of a file whose
// directory is meant) and see whether it exists; with fOpen open it and push it as the current source. Returns the
// handle (fOpen), 0 (found), -1 (not found), -3 (#pragma once file). buf is emptied unless found.
int __fastcall CheckFileAtPath(unsigned char* name, unsigned char* dir, bool fDirOfFile, bool fOpen, unsigned char* buf,
                               unsigned int cbBuf, bool fSys)
{
    unsigned char local[0x30a];
    int result = -1;
    unsigned char* limit;
    if (buf == 0) {
        buf = local;
        limit = local + 0x309;
    } else {
        limit = buf + cbBuf - 1;
    }
    unsigned char* start = buf;
    unsigned char* p = buf;
    if (!fDirOfFile) {
        if (dir != 0 && memcmp(dir, "./", 3) != 0) {
            unsigned char* q = dir;
            if (*q == '"') {
                q++;
                while (*q != 0 && p < limit && *q != '"') {
                    *p++ = *q++;
                    if (limit <= p) {
                        *limit = 0;
                        FATAL_VA(0x51, start);
                    }
                }
            } else {
                while (*q != 0 && p < limit) {
                    *p = *q++;
                    if (limit <= p + 1) {
                        *limit = 0;
                        FATAL_VA(0x51, start);
                    }
                    p++;
                }
            }
            unsigned char last = (p > start) ? p[-1] : 0;
            if (strchr(Path_chars, last) == 0) {
                if (limit <= p)
                    FATAL_VA(0x51, start);
                *p++ = '\\';
                if (limit <= p) {
                    *limit = 0;
                    FATAL_VA(0x51, start);
                }
            }
        }
    } else {
        unsigned char* lastSep = 0;
        if (*dir != 0) {
            for (unsigned char* q = dir; *q != 0; q++)
                if (strchr(Path_chars, *q) != 0)
                    lastSep = q;
            if (lastSep != 0 && dir <= lastSep) {
                unsigned char* q = dir;
                do {
                    *p++ = *q++;
                    if (limit <= p) {
                        *limit = 0;
                        FATAL_VA(0x51, start);
                    }
                } while (q <= lastSep);
            }
        }
    }
    unsigned int cbName = (unsigned int)strlen((char*)name) + 1;
    if ((unsigned int)(p - start) + cbName > 0x30a) {
        *p = 0;
        FATAL_VA(0x51, start);
    }
    for (;;) {
        if (limit <= p) {
            *limit = 0;
            FATAL_VA(0x51, start);
        }
        *p = *name;
        if (*name == 0)
            break;
        p++;
        name++;
    }
    int rc = _waccess_s((wchar_t const*)UTF8ToW((char*)start, LIFE_3), 0);
    if (!fOpen) {
        if (rc == 0)
            return 0;
        *start = 0;
        return -1;
    }
    if (rc == 0) {
        Id_t* nid = Filename::GetNormalizedIdForFileName(start);
        Filename* fn = PchS.m_symtab->GetFileNameSymbolByNormalizedId(nid);
        if (fn != 0 && fn->m_fOnce)
            return -3;
        int fd = OpenFileName(start);
        if (fd != -1) {
            if (fn == 0)
                fn = PchS.m_symtab->PutNewFileNameSymbolWithNormalizedId(start, nid);
            else
                fn->m_canon = GetIdForString((char*)start);
            PushNewOpenFile(fn, 0, fd, true, fSys);
            if (start != 0 && ShowIncludes)
                printHeaderName((int)start, 0);
            result = fd;
            if (PchXState == PCHXSTATE_CREATE || fGenPersistPch)
                PchDirPath(start, fd);
            return result;
        }
    }
    *start = 0;
    return -1;
}

// @ 0x10a164f0
// regs: buf edi, cbBuf ebx
// Look the file up along the include path (/I, INCLUDE; the /AI list when fAsm) and open it.
int __fastcall in_standard(unsigned char* buf, bool fOpen, unsigned char* name, unsigned int cbBuf, bool fAsm, bool fSys)
{
    unsigned short i = 0;
    bool any = false;
    if (fAsm) {
        s_list_void* l = listAssemblyIncludes;
        while (l != 0 && i < l->m_count) {
            int r = CheckFileAtPath(name, (unsigned char*)l->m_items[i++], false, fOpen, buf, cbBuf, fSys);
            if (r != -1)
                return r;
        }
        return -1;
    }
    s_list_void* l = listIncludes;
    while (l != 0 && i < l->m_count) {
        any = true;
        int r = CheckFileAtPath(name, (unsigned char*)l->m_items[i++], false, fOpen, buf, cbBuf, fSys);
        if (r != -1)
            return r;
    }
    if (buf != 0)
        *buf = 0;
    if (!any)
        FATAL_VA(0x22, name);
    if (fOpen)
        fatal_io_CRT(FATAL_OPEN, 0x157, name);
    return -1;
}

// @ 0x10a165f0
// regs: out ecx
// Search the directories of the LIBPATH environment variable for file; out gets the full path (empty: not found).
bool __fastcall SearchAlongEnvVar(char const* file, char const* envVar, char* out, unsigned int cbOut)
{
    wchar_t* wname = (wchar_t*)UTF8ToW(envVar, LIFE_3);
    DWORD n = GetEnvironmentVariableW(wname, 0, 0);
    if (n != 0) {
        wchar_t* wbuf = (wchar_t*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((n * 2 + 3) & ~3u);
        GetEnvironmentVariableW(wname, wbuf, n);
        char* path = WToUTF8((unsigned short*)wbuf, LIFE_3);
        char dir[0x30e];
        path = GetEnvVarPath(path, dir, 0x30a);
        while (path != 0 && dir[0] != 0) {
            size_t len = strlen(dir);
            if (strchr(Path_chars, dir[len - 1]) == 0)
                dir[len++] = '\\';
            if (len + strlen(file) < 0x30b) {
                strcpy_s(dir + len, sizeof(dir) - len, file);
                if (_waccess_s((wchar_t const*)UTF8ToW(dir, LIFE_3), 0) == 0) {
                    strcpy_s(out, cbOut, dir);
                    return true;
                }
            }
            path = GetEnvVarPath(path, dir, 0x30a);
        }
        *out = 0;
    }
    return false;
}

// @ 0x10a167b0
// regs: out eax, path ecx
// Take the next directory out of a ;-separated path list (quotes dropped); returns the rest of the list, 0 at its end
// (or when the directory does not fit).
char* __fastcall GetEnvVarPath(char const* path, char* out, unsigned int cb)
{
    char c = *path;
    while (c == ';')
        c = *++path;
    int room = cb - 1;
    char const* p = path;
    while ((c = *p) != 0) {
        if (c == ';')
            goto skip;
        p++;
        if (c == '"') {
            c = *p;
            for (;;) {
                if (c == 0)
                    goto done;
                if (c == '"')
                    break;
                *out++ = c;
                p++;
                if (--room == 0)
                    goto full;
                c = *p;
            }
            if (*p == 0)
                break;
            p++;
        } else {
            *out++ = c;
            if (--room == 0) {
            full:
                *out = 0;
                return 0;
            }
        }
    }
done:
    c = *p;
    while (c == ';') {
    skip:
        p++;
        c = *p;
    }
    *out = 0;
    return (path != p) ? (char*)p : 0;
}

// ---------------------------------------------------------------------------------------------------- scanner helpers

// @ 0x10a16850
// regs: directive esi
// The rest of the directive's line must be empty (comments aside): warn about extra tokens, skip to the newline.
void __fastcall chk_newline(char const* directive)
{
    unsigned char c = skip_cwhite();
    if (c != '\n') {
        if (!PchC.m_fCxx || (directive != PPelse_str && directive != PPendif_str))
            WARN(1, 0x43, directive);
        skip_cnew();
        return;
    }
    Current_char--;
}

// @ 0x10a16890
// regs: quote ebx
// Skip to the closing quote of a string or character constant (or the end of the line).
void __fastcall skip_quoted(unsigned char quote)
{
    for (;;) {
        unsigned char* at = Current_char;
        unsigned char c = *Current_char++;
        switch (Charmap[c]) {
        case 0:
            if (handle_eos() & 0x10)
                Current_char++;
            break;
        case 5:
            Current_char = at;
            return;
        case 0x15:
        case 0x16:
            if (c == quote)
                return;
            break;
        }
    }
}

// @ 0x10a16910
// Skip lines until one starts with # (or %:) and a directive name; returns the directive's number.
e_token_t __fastcall next_control(void)
{
    currentTreeLife = LIFE_3;
    for (;;) {
        for (;;) {
            unsigned char b = (unsigned char)Contmap[*Current_char];
            while ((b & 0x80) == 0) {
                Current_char++;
                b = (unsigned char)Contmap[*Current_char];
            }
            unsigned char c;
            do {
                c = *Current_char++;
            } while (Charmap[c] == 1);
            if ((Contmap[c] & 0x20) == 0)
                c = skip_cwhite_special(c);
            if (Charmap[c] == 5)
                break;
            if ((unsigned char)(Charmap[c] - 0x15) < 2)
                skip_quoted(c);
        }
        if (PositionGenerator_t::m_state.m_top != 0 && *PositionGenerator_t::m_state.m_top)
            CurPosition++;
        tokenInputStack.m_raw = CurPosition;
        int* pend = &WarnTable->m_mode;
        if (*pend != 0) {
            if (*pend == 1) {
                *pend = 2;
            } else {
                WarnTable->PopState();
                *pend = 0;
            }
        }
        if (Prep) {
            char nl[2] = { '\n', 0 };
            WriteMessageWorker(nl, 2, I_Eoutput);
        }
        unsigned char c;
        do {
            c = *Current_char++;
        } while (Charmap[c] == 1);
        if ((Contmap[c] & 0x20) == 0)
            c = skip_cwhite_special(c);
        bool hash = false;
        if (c == '%') {
            if (*Current_char == ':') {
                EmitDigraphWarnings("#");
                if (!PchC.m_fCxx) {
                    Current_char++;
                    hash = true;
                }
            }
        } else if (c == '#') {
            hash = true;
        }
        if (hash) {
            do {
                c = *Current_char++;
            } while (Charmap[c] == 1);
            if ((Contmap[c] & 0x20) == 0)
                c = skip_cwhite_special(c);
            if (Contmap[c] & 1) {
                GetId();
                currentTreeLife = LIFE_3;
                return is_pkeyword((char*)pCurId->m_name);
            }
            if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN())) {
                GetMultiByteId();
                currentTreeLife = LIFE_3;
                return is_pkeyword((char*)pCurId->m_name);
            }
        }
        Current_char--;
    }
}

// @ 0x10a16b10
// The operand of `defined` in an #if: NAME or (NAME); 1 when it is a macro.
int __fastcall do_defined(Id_t* id)
{
    int dummy;
    int result = 0;
    bool fParen = false;
    bool fErr = false;
    if (!can_get_non_white(&dummy) && Tiny_lexer_nesting == 0)
        return 0;
    if (*Current_char == '(') {
        fParen = true;
        Current_char++;
        if (!can_get_non_white(&dummy) && Tiny_lexer_nesting == 0)
            return 0;
    }
    unsigned char c = *Current_char;
    if (Tiny_lexer_nesting < 1) {
        if (Contmap[c] & 1) {
            Current_char++;
            GetId();
            result = pCurId->m_defn != 0;
        } else if ((signed char)c < 0 || c == '\\') {
            Current_char++;
            if ((signed char)c >= 0 && (c != '\\' || !IsCompleteUCN())) {
                ERR(0x7d3);
                fErr = true;
            } else {
                GetMultiByteId();
                result = pCurId->m_defn != 0;
            }
        } else {
            ERR(fParen ? 0x7d4 : 0x7d3);
            fErr = true;
        }
    } else if (Charmap[c] == '&' || Charmap[c] == ',' || (Contmap[c] & 1)) {
        Current_char++;
        tl_getid(c);
        result = pCurId->m_defn != 0;
    }
    if ((Charmap[*Current_char] == 1 || Charmap[*Current_char] == 0) && !can_get_non_white(&dummy)) {
        if (!fParen)
            return result;
        goto paren;
    }
    if (fParen) {
        if (*Current_char != ')') {
        paren:
            if (!fErr)
                ERR(0x7d4);
            FATAL_VA(0xc, 0x29);
        }
        Current_char++;
    }
    return result;
}

// @ 0x10a16c90
// Skip the rest of the line (comments included).
void __fastcall skip_cnew(void)
{
    unsigned char* p = Current_char;
    for (;;) {
        for (;;) {
            Current_char = p;
            unsigned char cls = Charmap[*Current_char];
            p = Current_char + 1;
            if (cls == 0)
                break;
            if (cls == 3) {
                Current_char = p;
                if (PchC.m_fCxx == 0)
                    SkipComment_C();
                else
                    SkipComment_Cxx();
                p = Current_char;
            } else if (cls == 5) {
                return;
            }
        }
        Current_char = p;
        int r = handle_eos();
        p = Current_char;
        if (r == 1 && *Current_char == 0)
            return;
    }
}

// @ 0x10a16cf0
// A backslash-newline inside a // comment: the next line goes on in the comment unless it starts a new comment.
void __fastcall handle_backslash_newline_in_slash_comment(void)
{
    unsigned char c;
    do {
        c = *Current_char++;
        if (Charmap[c] == 0)
            c = get_non_eof_rare(c);
    } while (Charmap[c] == 1);
    if (c == '/') {
        c = *Current_char++;
        if (Charmap[c] == 0)
            c = get_non_eof_rare(c);
        if (c != '/') {
            Current_char--;
            WARN(1, 10);
            Current_char--;
            return;
        }
    } else {
        if (c != '\n')
            WARN(1, 10);
        Current_char--;
    }
}

// @ 0x10a16d90
// Skip to the next newline, not looking at anything else.
void __fastcall skip_NLonly(void)
{
    unsigned char* p;
    for (;;) {
        p = Current_char;
        while (Contmap[*p] & 0x40)
            p++;
        unsigned char c = *p;
        Current_char = p + 1;
        if (c == '\n')
            break;
        if (Charmap[c] == 0 && handle_eos() == 1) {
            if (*Current_char == 0)
                return;
            if (c == '\\')
                handle_backslash_newline_in_slash_comment();
        }
    }
    Current_char = p;
}

// ---------------------------------------------------------------------------------------------------- helpers

// @ 0x10a16e10
// regs: end eax
// The end of the text in [start, end) without trailing white space (end 0: the text is a C string).
unsigned char* __fastcall TrimSpaces(unsigned char* start, unsigned char* end)
{
    if (end == 0)
        end = (unsigned char*)strchr((char*)start, 0);
    unsigned char* trail = 0;
    if (start < end) {
        do {
            if (isspace(*start) && (signed char)*start >= 0) {
                if (trail == 0)
                    trail = start;
            } else {
                trail = 0;
            }
            start++;
        } while (start < end);
        if (trail != 0)
            end = trail;
    }
    return end;
}

// @ 0x10a16e60
// regs: b eax
// File names equal, ignoring case and the kind of slash.
bool __fastcall fStrCleanCmp(unsigned char* a, unsigned char* b)
{
    unsigned char c = *a;
    for (;;) {
        if (c == 0 || *b == 0)
            return *a == *b;
        if (towupper(c) != towupper(*b) && !((*a == '/' || *a == '\\') && (*b == '/' || *b == '\\')))
            return false;
        c = *++a;
        b++;
    }
}

// @ 0x10a16ed0
// regs: buf edx
template<size_t N> int __cdecl sprintf(char (&buf)[N], char const* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsprintf_s(buf, N, fmt, ap);
    va_end(ap);
    return r;
}

// @ 0x10a16ef0
// regs: path edi
bool __fastcall isAbsolutePath(unsigned char* path)
{
    if (strchr(Path_chars, *path) == 0) {
        if (strchr(Path_chars, ':') == 0 || path[1] != ':')
            return false;
    }
    return true;
}
