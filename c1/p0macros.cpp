// p0macros.obj: the C front end's macro processor: #define / #undef (define, undefine, InstallDefine, get_formals,
// get_definition, redefn), macro expansion (can_expand, get_actuals, push_macro, expand_definition, expand_macro,
// rescan_expansion, move_to_*, tl_getid, ...), end-of-source handling (handle_eos, HandleFileEOS, iTrigraphEOS) and a
// few helpers that ended up in this obj (WarningTable_t::PopState, Buffer / TextBuffer, FeBufferAllocator).
// c1.dll 0x10a0b180-0x10a0e7f7, 47 rows. Status: src/c1/p0macros.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
//
// c1.h's one-field TokenStreamStack, its s_expstr / Macro_expansion and its SAClass are too small for this module:
// rename them for the include, then declare the real ones below.
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#define s_expstr s_expstr_c1h
#define Macro_expansion Macro_expansion_c1h
#define SAClass SAClass_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack
#undef s_expstr
#undef Macro_expansion
#undef SAClass
#include <stdarg.h>

#define C1_FILE "p0macros.c"

/* local declarations: to merge into the shared headers */

enum e_token_t { TOK_NONE = 0, TOK_MACRO_FUNC = 0x89, TOK_MACRO_FUNCSIG = 0x8a };
enum WarningNumber { WARNING_NONE = 0 };
enum MessageNumber { MSG_NONE = 0 };
enum PchXResCode_t { PCHXRES_NONE = 0 };
enum PchXState_t { PCHXSTATE_NONE = 0 };
enum PchDirKind_t { PCHDIRKIND_NONE = 0 };

#define ERR(n, ...) error((ErrorNumber)(n), ##__VA_ARGS__)
#define WARN(l, n, ...) warning((l), (WarningNumber)(n), ##__VA_ARGS__)
#define FATAL(n) fatal((FatalNumber)(n))

class Token;
struct s_defn;

// An identifier [C 0x10a0b7e0 InstallDefine].
struct Id_t {
    unsigned long m_unk00;
    unsigned char* m_name;                           // +0x04
    unsigned long m_flags;                           // +0x08 0x80000: has had a macro; 0x8000000: deprecated
    s_defn* m_defn;                                  // +0x0c the current macro definition, or 0
};
#define ID_HAS_MACRO 0x80000u
#define ID_DEPRECATED 0x8000000u

// The definition of one macro, allocated from the lifetime-0 heap with its text appended [C 0x10a0b7e0].
// m_nFormals: 0 object-like, 1.. formals, -1 function-like with no formals, -3 and below built-ins (__LINE__ ...).
// m_text: for C compilations the formals' names (each starting with its own length byte) come first, then the
// definition (a formal reference is a 2-byte {kind, index}; the definition ends with '\0' 'D').
struct s_defn_body {
    unsigned long m_unk00;
    signed char m_nFormals;                          // +0x04
    unsigned char m_pad05[3];
    unsigned long m_pos;                             // +0x08 where it was defined (a Position)
    unsigned char m_fVariadic;                       // +0x0c
    unsigned char m_text[1];                         // +0x0d
};

// Pool-allocated 8-byte macro-table entry; SAClass<s_defn,1>::operator new(unsigned) is emitted in this obj.
template<class T, int N> class SAClass {
public:
    static void* __fastcall operator new(size_t cb);
private:
    friend class AllSAClasses;
    static VirtualHeap::SubAllocator m_allocator;
};
template<class T, int N> VirtualHeap::SubAllocator SAClass<T, N>::m_allocator;

struct s_defn : public SAClass<s_defn, 1> {          // 8 bytes
    Id_t* m_id;                                      // +0x00
    s_defn_body* m_body;                             // +0x04
};
C1_SIZE(s_defn, 8);

// One macro expansion in progress; Macro_expansion[Macro_depth] is the innermost (entry 0 is unused) [C 0x10a0d630].
struct s_expstr {                                    // 0x18 bytes
    unsigned char* m_cur;                            // +0x00 the Current_char to come back to
    unsigned char* m_actuals;                        // +0x04 Act_ptr when pushed: the actuals {int cb; text...}*
    unsigned char* m_expBase;                        // +0x08 Exp_ptr when pushed (start of this expansion's text)
    s_defn* m_defn;                                  // +0x0c
    signed char m_nActuals;                          // +0x10 how many actuals (the raw ones, then the expanded ones)
    signed char m_iFormal;                           // +0x11 next formal to deliver while it is being expanded
    unsigned char m_pad12[2];
    int m_fActive;                                   // +0x14 being expanded (blocks recursion)
};
C1_SIZE(s_expstr, 0x18);
extern s_expstr Macro_expansion[];                                                         // 0x10a9afa8

// Scanner character classes: Charmap[c] is the class the switches below dispatch on, Contmap[c] a bit set.
extern unsigned char Charmap[256];                                                         // 0x10a8be10
extern unsigned int Contmap[];                                                             // 0x10a8bf10 (256 entries)

struct PchC_s {                                      // only the bytes read here
    unsigned char m_unk0[4];
    bool m_fNoKeepFormals;                           // +0x04 nonzero: C++ comments; macro formals are not kept [C 0x10a0b3f1]
    unsigned char m_unk5[0x16];
    bool m_fBrepro;                                  // +0x1b reproducible build: __DATE__ / __TIME__ fixed [C 0x10a0c47a]
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8

// scanner / preprocessor state
extern bool Prep;                                                                          // 0x10a8bcdd
extern bool PrepPreserve;                                                                  // 0x10a8bcde
extern bool fParsingDefine;                                                                // 0x10a8bcdf
extern int nPrevLineLen;                                                                   // 0x10a8bcec
extern unsigned char* LineStart;                                                           // 0x10a8bcf0
extern unsigned char* PchUFile;                                                            // 0x10a8bcb0
extern int Fdepth;                                                                         // 0x10a8be00
extern unsigned int LexState;                                                              // 0x10a8af8c
extern unsigned int LexState2;                                                             // 0x10a8af90
extern unsigned int LexState3;                                                             // 0x10a8af94
extern PchXState_t PchXState;                                                              // 0x10ab66f0
extern char* SourceBrowserNam;                                                             // 0x10ab5eb0
extern int Nerrors;                                                                        // 0x10ab5ec0
extern Id_t* pCurId;                                                                       // 0x10ab5f44
extern Id_t* DefinedId;                                                                    // 0x10a8ae5c the identifier "defined"
extern _iobuf* I_Eoutput;                                                                  // 0x10ab5f60
extern bool ForceCanonNames;                                                               // 0x10aa54e3
extern int SBR_BufferMacro;                                                                // 0x10aa492c
struct memfile_t;
extern memfile_t* MF_inlinefunc;                                                           // 0x10aa54e4
extern unsigned int CounterValue;                                                          // 0x10a8bc94 __COUNTER__
extern bool fLineInExpansion;                                                              // 0x10a8bc89 set by __LINE__
extern char* CurrentTime;                                                                  // 0x10aa9d18
extern char* CurrentDate;                                                                  // 0x10aa9d1c
extern char CurrentTimeStamp[];                                                            // 0x10aa9d3c (0x19 bytes)
extern char const PPdefine_str[];                                                          // 0x10a7a7d0 "#define"
extern char const PPundef_str[];                                                           // 0x10a7a7d8 "#undef"
// identifiers of the pragma-like keywords tl_getid's stringizing fix-up recognizes [I]
extern Id_t* Id_pragmaA;                                                                   // 0x10a8aed4
extern Id_t* Id_pragmaB;                                                                   // 0x10a8aed0
extern Id_t* Id_pragmaC;                                                                   // 0x10a8aec8
extern Id_t* Id_pragmaD;                                                                   // 0x10a8aecc
extern Id_t* Id_pragmaL;                                                                   // 0x10a8aed8
extern Id_t* Id_pragmaN;                                                                   // 0x10a8aedc

// macro-expansion state
extern unsigned char* pMacroExpBase;                                                       // 0x10a9c7a8
extern unsigned char* pMacroActBase;                                                       // 0x10a9c7ac
extern unsigned char* pMacroDefnStart;                                                     // 0x10a9afa0
extern unsigned char* Exp_ptr;                                                             // 0x10a9af9c
extern unsigned char* Act_ptr;                                                             // 0x10a9af94
extern unsigned char* Save_Exp_ptr;                                                        // 0x10a9af90
extern unsigned char* pActuals;                                                            // 0x10a9af8c
extern int nActuals;                                                                       // 0x10a9af88
extern int nFormals;                                                                       // 0x10a9afa4
extern bool fVariadicMacro;                                                                // 0x10a9af82
extern long Macro_line;                                                                    // 0x10a9af84
extern int Tiny_lexer_nesting;                                                             // 0x10a9af98
extern unsigned char ucaVariadicFormal[12];                                                // 0x10a8bde4 name of the variadic formal
extern Token const* ExpandedMacroToken;                                                    // 0x10a8a880 hard token: "macro expanded"

// positions (only what the macro processor needs)
class Filename {
public:
    struct NameRec { unsigned long m_unk; unsigned char* m_text; };   // text at +4
    NameRec* m_name;                                 // +0x00
    unsigned char m_unk04[0x10];
    NameRec* m_canon;                                // +0x14
};
template<class T, int N> class stack_T {             // the PositionGenerator's stack of "counts lines" flags
public:
    T* m_top;                                        // +0x00 top element, or 0 when empty
};
class PositionGenerator_t {
public:
    class PositionMap_t {
    public:
        struct PositionMapItem_t {
            unsigned long m_first;                   // +0x00
            unsigned long m_second;                  // +0x04
        };
        unsigned long m_unk00;
        unsigned long m_unk04;
        unsigned long m_unk08;
        PositionMapItem_t m_cache;                   // +0x0c the item the last lookup found (0x10a8b2c4)
        PositionMapItem_t* findPosition(unsigned long key) const;       // 0x10a0e9d0 (another obj)
    };
    static stack_T<bool, 0> m_state;                                    // 0x10a9c8e0
};
extern PositionGenerator_t::PositionMap_t gPositionMap;                                    // 0x10a8b2b8
extern unsigned long DefaultPos;                                                           // 0x10a8b2b4 current line position

class TokenStreamStack {                             // replaces c1.h's one-field class
public:
    union {
        Position m_pos;                              // +0x00
        unsigned long m_raw;
    };
    void decrCurrentLineNumber();                    // 0x10a0e1c0
    void setCurrentLineNumber(long line);            // 0x10a09660 (another obj)
    Filename* getCurrentFileNameSym() const;         // 0x10a09280 (another obj)
};
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560

// the lifetime tokens are allocated in, and the scratch token value (p0gettok.obj / p0pragma.obj)
class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00
    void* m_top;                                     // +0x04
};
union s_lextype {
    Id_t* m_id;
    unsigned long dw[10];
};
class Token {
public:
    static LifetimeStack tokenLife;                  // 0x10a9c8b0
    static s_lextype tmpValueme;                     // 0x10a9c8b8
};
Token* __fastcall AllocToken(e_token_t t, lifetime_e life, s_lextype const& v);           // 0x10a05d90

// the source browser, the incremental parse manager: only the virtual slots used here
class SBR {
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4();
    virtual void v5(); virtual void v6(); virtual void v7(); virtual void v8();
    virtual void NoteMacroUndef(s_defn* d);          // slot 9 (+0x24)
    virtual void NoteMacroDefine(s_defn* d);         // slot 10 (+0x28)
    virtual void NoteMacroEnd();                     // slot 11 (+0x2c)
};
extern SBR* pSbr;                                                                          // 0x10a8bdac
struct IncrParseMgr {
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4();
    virtual void v5(); virtual void v6();
    virtual void NoteDirective();                    // slot 7 (+0x1c): called when a #define / #undef starts
    virtual void v8(); virtual void v9(); virtual void v10(); virtual void v11(); virtual void v12();
    virtual void v13(); virtual void v14(); virtual void v15(); virtual void v16(); virtual void v17();
    virtual bool CanUseTimeMacros();                 // slot 18 (+0x48)
};
extern IncrParseMgr* pIPM;                                                                 // 0x10aa4ac4

// the warning state table: copy-on-write blocks of 4-bit levels and an undo log
struct WarnState {                                   // 0x1fc bytes
    unsigned long m_first;                           // +0x00
    unsigned long m_shared;                          // +0x04 nonzero: another stack entry still uses this block
    unsigned char m_levels[0x1f4];                   // +0x08 two 4-bit warning levels per byte
};
struct WarnNode {                                    // 8 bytes; links are 4-aligned, bit 0 of m_link: more entries follow
    unsigned long m_link;
    unsigned long m_val;
};
class WarningTable_t {
public:
    WarnState* m_cur;                                // +0x00
    WarnNode* m_log;                                 // +0x04 undo log, newest first
    unsigned long m_unk08;
    unsigned long m_unk0c;
    int m_mode;                                      // +0x10 0 idle, 1 / 2: a pending push / pop around the line [I]
    void PopState();                                 // 0x10a0e0d0
};
extern WarningTable_t* WarnTable;                                                          // 0x10a8ad48
extern WarnNode* WarnFreeNodes;                                                            // 0x10a8ad4c

// buffers (p0macros.obj emits the scalar ones; the rest of the family is in other objs)
class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;                                              // slot 0
    virtual unsigned char* AllocZeroed(long cb) = 0;                                        // slot 1
    virtual void DeAlloc(unsigned char* p) = 0;                                             // slot 2
};
class FeBufferAllocator : public BufferAllocator {   // vtable 0x10a7df7c
public:
    virtual unsigned char* Alloc(long cb);                                                  // 0x10a0e7d0
    virtual unsigned char* AllocZeroed(long cb);                                            // 0x10a0e7d0 (ICF)
    virtual void DeAlloc(unsigned char* p);                                                 // 0x10a223a0 (another obj)
    static FeBufferAllocator* __fastcall GetAllocator(lifetime_e life);                    // another obj
    lifetime_e m_life;                               // +0x04
};
class Buffer {                                       // 0x20 bytes
    LTCG_ROOTS;
public:
    Buffer(void (__fastcall* onMove)(void*, void*, void*), void* ctx, BufferAllocator* alloc);   // 0x10a0e7a0
    ~Buffer();                                                                              // 0x10a0e6d0
    int Append(unsigned char* pb, long cb, unsigned char** ppb);                            // 0x10a0e260
    int Reserve(long cb, unsigned char** ppb);                                              // 0x10a0e2d0
    unsigned char* m_base;                           // +0x00
    unsigned char* m_cur;                            // +0x04 next free byte
    long m_cap;                                      // +0x08 bytes allocated
    long m_align;                                    // +0x0c growth rounding (0x1000)
    char m_mode;                                     // +0x10
    char m_fGrown;                                   // +0x11
    void (__fastcall* m_onMove)(void*, void*, void*);   // +0x14 called when the buffer moved
    void* m_ctx;                                     // +0x18
    BufferAllocator* m_alloc;                        // +0x1c
protected:
    int grow(long cb);                                                                      // 0x10a0e300
};
C1_SIZE(Buffer, 0x20);
class TextBuffer : public Buffer {                   // 0x24 bytes
public:
    using Buffer::Append;
    TextBuffer(lifetime_e life, long cb);                                                   // 0x10a0e700
    ~TextBuffer();                                                                          // 0x10a0e6d0 (ICF with ~Buffer)
    void Terminate();                                                                       // 0x10a0e230
    void Format(char const* fmt, ...);                                                      // 0x10a0e3e0
    void vFormat(char const* fmt, char* args);                                              // 0x10a0e3f0
    void Append(char const* sz);                                                            // 0x10a0e6a0
    lifetime_e m_life;                               // +0x20
};
C1_SIZE(TextBuffer, 0x24);

// 0x10a0e800: the page-reserving scratch buffer the expansion and actuals text lives in (CScratchBuffer::Create etc. are
// in another obj)
class CScratchBuffer {
public:
    unsigned long m_cbReserve;                       // +0x00
    unsigned long m_cbCommit;                        // +0x04
    unsigned char* m_base;                           // +0x08
    unsigned char m_unk0c;                           // +0x0c
    unsigned char m_fLive;                           // +0x0d
    void Release()                                   // inlined twice by ReleaseMacroBuffers
    {
        m_fLive = false;
        int i = 0;
        while (m_buffers[i] != this)
            i++;
        m_buffers[i] = 0;
        VirtualFree(m_base, 0, MEM_RELEASE);
    }
private:
    static CScratchBuffer* m_buffers[];                                                     // 0x10a9c7b0
};
extern CScratchBuffer MacroActuals;                                                        // 0x10abb538
extern CScratchBuffer MacroExpansion;                                                      // 0x10abb548

// error.obj / messages
bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
void __cdecl message_continuation(MessageNumber n, ...);                                   // 0x10a50e40
namespace {
class DiagnosticState_t {                            // anonymous in the original (?A0x125bd505)
public:
    static void BeginDiagnostic(Position pos);                                              // 0x10a50fd0
    static void EndDiagnostic();                                                            // 0x10a51030
};
}

// scanner / io helpers of other objs
void __fastcall PPWriteTextMode(unsigned char* p, int cb);                                 // 0x10a07400
PchXResCode_t __fastcall PchDirDefine(unsigned char* name, unsigned char* text, unsigned short nFormals);   // 0x10a4b1b0
PchXResCode_t __fastcall PchDirx(PchDirKind_t kind, long n, unsigned char* p);             // 0x10a4b080
unsigned int __fastcall GetMultiByteString(unsigned char* dst);                            // 0x10a06550
unsigned int __fastcall GetMultiByteId(void);                                              // 0x10a063a0
bool __fastcall GetId(void);                                                               // 0x10a069e0
bool __fastcall IsCompleteUCN(void);                                                       // 0x10a19a70
bool __fastcall IsBeginningOfUnicodeCharacter(unsigned char c);                            // 0x10a059d0
void __fastcall EmitDigraphWarnings(char* s);                                              // 0x10a01d90
void __fastcall skip_cnew(void);                                                           // 0x10a16c90
int __fastcall SkipComment_Cxx(void);                                                      // 0x10a059f0
int __fastcall SkipComment_C(void);                                                        // 0x10a05af0
int __fastcall io_eob(void);                                                               // 0x10a08310
int __fastcall checknl(void);                                                              // 0x10a197a0
unsigned char __fastcall get_non_eof_rare(unsigned char c);                                // 0x10a199f0
unsigned char __fastcall skip_cwhite_special(unsigned char c);                             // 0x10a19720
long __fastcall cbRemainingInBuffer(void);                                                 // 0x10a086c0
void __fastcall mfcreate(memfile_t** pp);                                                  // 0x10a269f0
void __cdecl mFwriteFormat(memfile_t* mf, char const* fmt, ...);                           // 0x10a26e90
void __fastcall UseInlineFile(bool f);                                                     // 0x10a07df0
Id_t* __fastcall GetIdForString(char const* s, unsigned int cch, bool* pf);                // 0x10a06d60
int __fastcall do_defined(Id_t* id);                                                       // 0x10a16b10
unsigned char* __fastcall esc_sequence(unsigned char* src, unsigned char* dst);            // 0x10a08170
char* __fastcall szCanExpand__LINE__(void);                                                // 0x10a62630
__int64 __fastcall GetTimeStamp(void);                                                     // 0x10a072a0
extern "C" char* __fastcall AscFtime(__int64 t);                                           // @AscFtime@8

// prototypes for functions of this module used before their definitions
int __fastcall get_definition(void);
void __fastcall get_formals(void);
bool __fastcall redefn(unsigned char* a, unsigned char* b, int n);
void __fastcall InstallDefine(unsigned char* pbBody, int cb, int nFormalsDef, bool fVariadic);
int __fastcall is_macro_arg(unsigned char* name);
unsigned char* __fastcall gather_chars(unsigned char* dst, unsigned char quote);
void __fastcall get_actuals(s_defn* d, int nFormalsMacro);
bool __fastcall rescan_expansion(void);
void __fastcall move_to_actual(unsigned char* start, unsigned char* unused);
void __fastcall move_to_exp_esc(unsigned char quote, unsigned char* text);
void __fastcall move_to_exp(unsigned char* text);
void __fastcall move_to_exp_paste(unsigned char* text);
void __fastcall move_LINE_to_exp(unsigned char*& p, bool f);
void __fastcall fixup_line_expansion(void);
void __fastcall push_macro(s_defn* d);
void __fastcall expand_definition(void);
void __fastcall expand_macro(void);
bool __fastcall tl_getid(unsigned char c);
unsigned char* __fastcall do_strformal(void);
bool __fastcall can_get_non_white(int* pflags);
__declspec(noreturn) void __fastcall fatal_in_macro(FatalNumber n);
int __fastcall HandleFileEOS(void);
int __fastcall iTrigraphEOS(void);
int __fastcall handle_eos(void);
unsigned char __fastcall skip_cwhite(void);
template<size_t N> int __cdecl sprintf(char (&buf)[N], char const* fmt, ...);

// the text of actual `idx` (1-based) of the innermost expansion: the raw one, or the pre-expanded one that follows
// the raw ones; 0 when the macro has fewer actuals [C 0x10a0cc57]
static __forceinline unsigned char* ActualText(int idx, bool fExpanded)
{
    s_expstr& e = Macro_expansion[Macro_depth];
    if ((signed char)idx > e.m_nActuals)
        return 0;
    int hops = fExpanded ? idx + e.m_nActuals - 1 : idx - 1;
    unsigned char* a = e.m_actuals;
    while (hops-- > 0)
        a += *(int*)a;
    return a + 4;
}

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------- #define / #undef

// @ 0x10a0e040 (defined here, ahead of its first use in InstallDefine)
// regs: size in ecx dropped by LTCG
template<> void* __fastcall SAClass<s_defn, 1>::operator new(size_t cb)
{
    VirtualHeap::SubAllocator& a = m_allocator;
    char* p;
    if (a.m_left < sizeof(s_defn)) {
        unsigned int pages = (sizeof(s_defn) - 1) / systemInfo.dwPageSize + 1;
        if (a.m_minPages > pages)
            pages = a.m_minPages;
        p = (char*)a.m_heap->GetAlignedPages(pages, &a.m_left);
    } else {
        p = a.m_cur;
    }
    a.m_cur = p + sizeof(s_defn);
    a.m_left -= sizeof(s_defn);
    return p;
}

// @ 0x10a0b180
void __fastcall ReleaseMacroBuffers(void)
{
    static bool fAlreadyDone;                        // 0x10a8c9f0
    if (!fAlreadyDone) {
        fAlreadyDone = true;
        MacroActuals.Release();
        MacroExpansion.Release();
    }
}

// @ 0x10a0b210
void __fastcall undefine(void)
{
    pIPM->NoteDirective();
    if (Fdepth == 0 && PchXState != 0) {
        PchXResCode_t r = PchDirx((PchDirKind_t)(size_t)pCurId->m_name, 10, 0);
        bool fSkip = (r == 2) ? (PchXState == 2) : (r == 1);
        if (fSkip)
            return;
    }
    if (pCurId == DefinedId) {
        WARN(1, 0x75, pCurId, PPundef_str);
        return;
    }
    s_defn* d = pCurId->m_defn;
    if (d == 0)
        return;
    if (d->m_body->m_nFormals < -3) {                // a built-in: not undefinable
        WARN(1, 0x75, pCurId, PPundef_str);
        return;
    }
    bool fBrowser = SourceBrowserNam != 0;
    pCurId->m_defn = 0;
    if (fBrowser)
        pSbr->NoteMacroUndef(d);
    if (Prep && PrepPreserve) {
        TextBuffer tb(LIFE_3, 0x40);
        tb.Format("#undef %s\n", pCurId->m_name);
        tb.Terminate();
        char* s = (char*)tb.m_base;
        WriteMessageWorker(s, strlen(s), I_Eoutput);
    }
}

// @ 0x10a0b330
// regs: fFromPCH on the stack
void __fastcall define(bool fFromPCH)
{
    unsigned char c;
    unsigned int r;
    int cb;
    unsigned char* pbBody;

    fParsingDefine = true;
    if (fFromPCH)
        pIPM->NoteDirective();
    c = skip_cwhite();
    if (Contmap[c] & 1) {
        GetId();
    } else if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN())) {
        GetMultiByteId();
    } else {
        ERR(0x7d7);
        skip_cnew();
        fParsingDefine = false;
        nPrevLineLen = 0;
        return;
    }
    nFormals = 0;
    fVariadicMacro = false;
    pMacroDefnStart = pMacroExpBase;
    for (;;) {
        c = *Current_char++;
        switch (Charmap[c]) {
        case 0:
            r = handle_eos();
            if ((r & ~0x50u) != 0)
                continue;
            break;
        case 1:
            if (c == '\r')
                continue;
            goto definition;
        case 3:
            if (PchC.m_fNoKeepFormals ? SkipComment_Cxx() : SkipComment_C())
                goto definition;
            c = '/';
            break;
        case 4:
            get_formals();
            if (nFormals == 0)
                nFormals = -1;
            goto definition;
        case 5:
            Current_char--;
            InstallDefine(0, 0, 0, false);           // an empty definition
            fParsingDefine = false;
            nPrevLineLen = 0;
            return;
        default:
            break;
        }
        ERR(0x7d8, c);
        goto definition;
    }
definition:
    cb = get_definition();
    fParsingDefine = false;
    pbBody = pMacroDefnStart;
    if (!PchC.m_fNoKeepFormals) {
        cb += (int)(pMacroDefnStart - pMacroExpBase);
        pbBody = pMacroExpBase;
    }
    InstallDefine(pbBody, cb, nFormals, fVariadicMacro);
    fParsingDefine = false;
    nPrevLineLen = 0;
}

// @ 0x10a0b4d0
// Reads the formal parameter names after '(': each name is stored NUL-terminated after a length byte at
// pMacroDefnStart; "..." is the variadic formal (ucaVariadicFormal).
void __fastcall get_formals(void)
{
    unsigned char* pName = pMacroDefnStart + 1;      // start of the name being gathered
    unsigned char* pOut = pName;
    unsigned char c, c2;
    int idx;
    ErrorNumber en;

    for (;;) {
        do {
            c = *Current_char++;
        } while (Charmap[c] == 1);
        if (!(Contmap[c] & 0x20))
            c = skip_cwhite_special(c);
        switch (Charmap[c]) {
        case 0:
        case 0x21:
            if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN())) {
                unsigned int n = GetMultiByteString(pOut);
                pOut[n] = 0;
                pOut += n + 1;
                break;
            }
            // fall through
        default:
            ERR(0x7da, c);
            break;
        case 6:
        case 7:
            if (pName != pOut)
                ERR(0x7da, c);
            *pOut++ = c;
            for (;;) {
                c2 = *Current_char;
                while (Contmap[c2] & 3) {
                    *pOut++ = c2;
                    c2 = *++Current_char;
                }
                Current_char++;
                if (IsBeginningOfUnicodeCharacter(c2)) {
                    pOut += GetMultiByteString(pOut);
                    c2 = *Current_char++;
                }
                if (c2 == 0) {
                    if (io_eob() == 0)
                        continue;
                    fatal_in_macro((FatalNumber)4);
                }
                if (c2 == '\\' && checknl())
                    continue;
                break;
            }
            Current_char--;
            *pOut++ = 0;
            break;
        case 9:                                      // "..." : the variadic formal
            if (pName != pOut)
                ERR(0x7da, c);
            c = *Current_char++;
            if (Charmap[c] == 0) {
                handle_eos();
                c = *Current_char++;
            }
            if (Charmap[c] != 9)
                ERR(0x7da, c);
            c = *Current_char++;
            if (Charmap[c] == 0) {
                handle_eos();
                c = *Current_char++;
            }
            if (Charmap[c] != 9)
                ERR(0x7da, c);
            memcpy(pOut, ucaVariadicFormal, 12);
            pOut += 12;
            fVariadicMacro = true;
            break;
        case 0x1b:                                   // ','
            if (fVariadicMacro)
                ERR(0x7da, c);
            // fall through
        case 0x1c:                                   // ')'
            if (pName < pOut) {
                idx = is_macro_arg(pName);
                if (idx < 1) {
                    nFormals++;
                    *pMacroDefnStart = (unsigned char)(pOut - pMacroDefnStart);
                    pMacroDefnStart = pOut;
                } else {
                    en = (ErrorNumber)0x7d9;
                    ERR(en, pName);
                }
            } else if (c == ',' || nFormals > 0) {
                ERR(0x7da, c);
            }
            if (c == ')')
                return;
            pName = pMacroDefnStart + 1;
            pOut = pName;
            break;
        }
    }
}

// @ 0x10a0b7e0
// regs: pbBody, cb, fVariadic on the stack, nFormalsDef in ebx
void __fastcall InstallDefine(unsigned char* pbBody, int cb, int nFormalsDef, bool fVariadic)
{
    if (cb == 0)
        pbBody = 0;
    if (Prep && PrepPreserve && fParsingDefine) {
        TextBuffer tb(LIFE_3, 0x40);
        tb.Format("#define %s\n", pCurId->m_name);
        tb.Terminate();
        char* s = (char*)tb.m_base;
        WriteMessageWorker(s, strlen(s), I_Eoutput);
    }
    if (pCurId == DefinedId) {
        WARN(1, 0x75, pCurId, PPdefine_str);
        return;
    }
    s_defn* old = pCurId->m_defn;
    if (Fdepth == 0 && PchXState != 0)
        PchDirDefine(pCurId->m_name, cb ? pMacroDefnStart : (unsigned char*)"", (unsigned short)nFormalsDef);
    if (old != 0) {
        if (old->m_body->m_nFormals < -3) {          // redefining a built-in
            WARN(1, 0x75, pCurId, PPdefine_str);
            return;
        }
        if (nFormalsDef == -3 || nFormalsDef == old->m_body->m_nFormals) {
            bool fDiffers;
            if (cb == 0)
                fDiffers = old->m_body->m_text[0] != 0;
            else
                fDiffers = redefn(old->m_body->m_text, pbBody, cb - 1);
            if (!fDiffers)
                return;
        }
        DiagnosticState_t::BeginDiagnostic(tokenInputStack.m_pos);
        WARN(1, 5, pCurId);
        if (old->m_body->m_pos != 0)
            message_continuation((MessageNumber)0x18a7, old->m_body->m_pos, pCurId);
        else
            message_continuation((MessageNumber)0x18a8, pCurId);
        DiagnosticState_t::EndDiagnostic();
    }
    s_defn* d = new s_defn;
    d->m_id = pCurId;
    d->m_body = (s_defn_body*)HeapManager::ActiveHeaps[LIFE_0].AllocEven((cb + 0x13) & ~3);
    d->m_body->m_fVariadic = fVariadic;
    if (cb != 0)
        memcpy(d->m_body->m_text, pbBody, cb);
    pCurId->m_flags |= ID_HAS_MACRO;
    pCurId->m_defn = d;
    if (nFormalsDef > 0x7f && ExecutionState == 3)
        fatal_varargs((FatalNumber)0x70, nFormalsDef, 0x7f);
    d->m_body->m_nFormals = (signed char)nFormalsDef;
    d->m_body->m_pos = tokenInputStack.m_raw;
    pSbr->NoteMacroDefine(d);
}

// @ 0x10a0ba20
// regs: a ecx, b edx, n eax. true when the two definitions differ
bool __fastcall redefn(unsigned char* a, unsigned char* b, int n)
{
    if (a == 0)
        return b != 0;
    if (b == 0)
        return true;
    return memcmp(a, b, n) != 0;
}

// @ 0x10a0bad0
// Reads the rest of the line as the macro's replacement text into the expansion buffer: strips comments, collapses
// white space to one blank and rewrites formal parameters into {kind, index} pairs (1 plain, 2 stringized (#x),
// 3 charized (#@x), 7 operand of ##, 8 the variadic formal). Returns the length including the trailing '\0' 'D'.
int __fastcall get_definition(void)
{
    unsigned char* pLastRef = 0;                     // the last formal reference written
    bool fStringize = false;                         // a '#' before a formal was seen
    bool fCharize = false;                           // a '#@' before a formal was seen
    unsigned char* p = pMacroDefnStart;              // write pointer
    unsigned char* pOut;                             // where the current token starts
    unsigned char* pId = 0;                          // start of the identifier being gathered
    unsigned char* pTail;
    unsigned char c, next;
    unsigned int r;
    int cls, ncls, idx;
    bool fPaste, fFlushed, fVa;
    unsigned char kind;

restart:
    c = skip_cwhite();
dispatch:
    cls = Charmap[c];
    fPaste = false;
    pOut = p;
    if (cls > 0x21)
        goto store;
    switch (cls) {
    case 0:
        if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN()))
            goto multibyte;
        fFlushed = false;
        if (Prep && PrepPreserve && fParsingDefine) {
            fFlushed = LineStart < Current_char;
            if (fFlushed)
                PPWriteTextMode(LineStart, (int)(Current_char - LineStart));
            LineStart = Current_char;
        }
        r = handle_eos();
        if (fFlushed && r != 1 && r != 0x40) {
            int n = 0;
            unsigned char* end;
            unsigned char ch = *LineStart;
            for (;;) {
                if (ch == '\n') {
                    end = LineStart + n + 1;
                    break;
                }
                if (ch == 0) {
                    end = LineStart + n - 1;
                    break;
                }
                ch = LineStart[++n];
            }
            PPWriteTextMode(LineStart, (int)(end - LineStart));
        }
        if ((r & 0x50) == 0)
            goto next_char;
        if ((r & 0x10) == 0)
            goto store;
        *p = c;                                      // the backslash
        pOut = p + 1;
        c = *Current_char++;
        if (Charmap[c] == 0)
            c = get_non_eof_rare(c);
        if ((unsigned char)(Charmap[c] - 0x15) < 2) {
            ERR(0x8f7, c);
            goto restart;
        }
        goto store;
    case 1:
    whitespace:
        c = skip_cwhite();
        if (c != '\n')
            *p++ = ' ';
        goto dispatch;
    case 3:
        if (PchC.m_fNoKeepFormals ? SkipComment_Cxx() : SkipComment_C())
            goto whitespace;
        goto store;
    case 5:
        Current_char--;
        if (Prep && PrepPreserve && fParsingDefine) {
            PPWriteTextMode(LineStart, (int)(Current_char - LineStart));
            LineStart = Current_char;
        }
        {
            unsigned char* pDefn = pMacroDefnStart;
            unsigned char* pStart = PchC.m_fNoKeepFormals ? pMacroDefnStart : pMacroExpBase;
            if (p != pStart) {
                *p = 0;
                p[1] = 'D';
                return (int)(p + 2 - pDefn);
            }
            return 0;
        }
    case 6:
    case 7:
        goto ident_start;
    case 0xb:
    hash:
        next = *Current_char;
        ncls = Charmap[next];
        Current_char++;
        if (ncls < 0x23) {
            switch (ncls) {
            case 0:
                r = handle_eos();
                if ((r & ~0x50u) == 0)
                    break;
                goto hash;
            case 0xb:
                goto paste;
            case 0xc:
                if (Charmap[*Current_char] == 0x1a) {
                    EmitDigraphWarnings("#");
                    if (!PchC.m_fNoKeepFormals) {
                        Current_char++;
                        goto paste;
                    }
                }
                break;
            case 0x22:
                if (nFormals < 1 || !PchC.m_fNoKeepFormals) {
                    *p++ = '#';
                    c = next;
                    goto dispatch;
                }
                fCharize = true;
                goto formal_arg;
            default:
                break;
            }
        }
        // '#' not followed by '#' / '@': stringize when in a function-like macro
        if (nFormals < 1) {
            *p++ = '#';
            c = next;
            goto dispatch;
        }
        Current_char--;
        fStringize = true;
        goto formal_arg;
    case 0xc:                                        // '%' : maybe the digraph %:
        if (Charmap[*Current_char] == 0x1a) {
            EmitDigraphWarnings("#");
            if (!PchC.m_fNoKeepFormals) {
                Current_char++;
                goto hash;
            }
        }
        goto store;
    case 0x15:
    case 0x16:
        p = gather_chars(p, c);
        goto next_char;
    case 0x21:
        pId = p;
        if ((signed char)c < 0) {
            unsigned int n = GetMultiByteString(pId);
            pId[n] = 0;
            pTail = pId + n;
        } else {
            ERR(0x7e2, c);
            pTail = pId;
        }
        goto ident_loop;
    default:
        goto store;
    }
    goto store;

store:
    *pOut = c;
    p = pOut + 1;
next_char:
    c = *Current_char++;
    goto dispatch;

paste:                                               // "##" (or "%:%:")
    if (p == pMacroDefnStart) {
        ERR(0x870);
        goto dispatch;
    }
    if (p[-1] == ' ')
        p--;
    c = skip_cwhite();
    if (c == '\n') {
        Current_char--;
        ERR(0x871);
        goto dispatch;
    }
    if (pLastRef == p - 2 && *pLastRef == 1)
        *pLastRef = 7;
    if (Contmap[c] & 1) {
        fPaste = true;
        goto ident_start;
    }
    if (!IsBeginningOfUnicodeCharacter(c))
        goto dispatch;
    fPaste = true;
    pOut = p;
    goto multibyte;

formal_arg:                                          // after '#' / '#@': the next token must be a formal
    c = skip_cwhite();
    pOut = p;
    if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN()))
        goto multibyte;
    if (!(Contmap[c] & 1)) {
        fStringize = false;
        fCharize = false;
        ERR(0x872);
        goto dispatch;
    }
    // fall into ident_start
ident_start:
    pId = p;
    *p = c;
    pTail = p + 1;
ident_loop:
    do {
        for (;;) {
            c = *Current_char++;
            if ((Contmap[c] & 3) == 0)
                break;
            *pTail++ = c;
        }
        if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN())) {
            unsigned int n = GetMultiByteString(pTail);
            c = *Current_char++;
            pTail += n;
        }
    } while (Charmap[c] == 0 && (handle_eos() & ~0x50u) != 0);
    p = pTail;
    *p = 0;
    if (nFormals < 1)
        goto dispatch;
    idx = is_macro_arg(pId);
    if (idx < 1) {
        if (fCharize || fStringize)
            ERR(0x872);
        fStringize = false;
        fCharize = false;
        goto dispatch;
    }
    fVa = false;
    if (fVariadicMacro && memcmp(pId, ucaVariadicFormal, 12) == 0) {
        fVa = true;
        fPaste = false;
    }
    if (fStringize)
        kind = 2;
    else if (fCharize)
        kind = 3;
    else if (fPaste)
        kind = 7;
    else
        kind = fVa ? 8 : 1;
    pId[0] = kind;
    pId[1] = (unsigned char)idx;
    p = pId + 2;
    fStringize = false;
    fCharize = false;
    pLastRef = pId;
    goto dispatch;

multibyte:                                           // a multi-byte character where an identifier may start
    {
        unsigned int n = GetMultiByteString(pOut);
        c = *Current_char++;
        p = pOut + n;
        *p = 0;
        if (nFormals > 0 && (idx = is_macro_arg(pOut)) > 0) {
            if (fStringize)
                kind = 2;
            else if (fCharize)
                kind = 3;
            else
                kind = (unsigned char)((fPaste ? 6 : 0) + 1);
            pOut[0] = kind;
            pOut[1] = (unsigned char)idx;
            p = pOut + 2;
            fStringize = false;
            fCharize = false;
            pLastRef = pOut;
        }
        goto dispatch;
    }
}

// @ 0x10a0c220
// regs: name on the stack. The 1-based index of the formal `name`, or -1
int __fastcall is_macro_arg(unsigned char* name)
{
    int idx = 1;
    unsigned char* pf = pMacroExpBase;
    if (nFormals > 0) {
        do {
            if (strcmp((char*)name, (char*)(pf + 1)) == 0)
                return idx;
            idx++;
            pf += *pf;
        } while (idx <= nFormals);
    }
    return -1;
}

// @ 0x10a0c290
// Copies a string / character literal (quote `quote` already read, dst points at where it goes) up to and including
// the closing quote; returns the new write pointer. regs: dst eax, quote on the stack
unsigned char* __fastcall gather_chars(unsigned char* dst, unsigned char quote)
{
    unsigned char c;
    unsigned int r;
    unsigned char* p = dst;

    *p++ = quote;
    for (;;) {
        c = *Current_char++;
        switch (Charmap[c]) {
        case 0:
            r = handle_eos();
            if ((r & 0x50) == 0)
                continue;
            if (r & 0x10) {
                *p++ = Current_char[-1];
                c = *Current_char++;
                if (Charmap[c] == 0)
                    c = get_non_eof_rare(c);
            }
            break;
        case 5:
            ERR(0x7d1);
            Current_char--;
            *p++ = quote;
            return p;
        case 0x15:
        case 0x16:
            if (c == quote) {
                *p++ = c;
                return p;
            }
            break;
        default:
            break;
        }
        *p++ = c;
    }
}

// ---------------------------------------------------------------------------------------------------- expansion

// @ 0x10a0c360
// Expands macro `d` whose name was just read. Returns 0 when it must not be expanded (already being expanded),
// ExpandedMacroToken once the expansion text has been pushed as the new input, or a token for the keyword-like
// built-ins (__FUNCTION__ ...).
Token const* __fastcall can_expand(s_defn* d)
{
    Token const* result = 0;
    bool fLine = false;
    int flags;
    int nArgs;
    unsigned char c, c2;
    unsigned char* p;
    int cls;
    bool ok;
    Id_t* id;

    for (int i = Macro_depth; i >= 0; i--)
        if (Macro_expansion[i].m_defn == d && Macro_expansion[i].m_fActive)
            return 0;
    if (LexState3 & 0x4000)
        return 0;
    Tiny_lexer_nesting = 0;
    Save_Exp_ptr = Exp_ptr;
    {
        unsigned long pos = tokenInputStack.m_raw;
        PositionGenerator_t::PositionMap_t::PositionMapItem_t* it =
            (gPositionMap.m_cache.m_first == pos) ? &gPositionMap.m_cache : gPositionMap.findPosition(pos);
        Macro_line = (long)(it->m_second - it->m_first + pos);
    }

again:
    signed char nf = d->m_body->m_nFormals;
    pActuals = Act_ptr;
    nActuals = 0;
    if (nf < -3) {
        // a built-in macro
        if (SourceBrowserNam)
            pSbr->NoteMacroUndef(d);
        push_macro(d);
        Macro_expansion[Macro_depth].m_fActive = 1;
        switch (nf) {
        case -4:                                     // __LINE__
            move_to_exp((unsigned char*)szCanExpand__LINE__());
            fLine = fLineInExpansion;
            break;
        case -5:                                     // __FILE__
            if (!PchC.m_fBrepro) {
                Filename* f = tokenInputStack.getCurrentFileNameSym();
                if (f->m_canon != 0 && !ForceCanonNames)
                    Exp_ptr = esc_sequence(f->m_canon->m_text, Exp_ptr);
                else
                    Exp_ptr = esc_sequence(f->m_name->m_text, Exp_ptr);
            } else {
                Exp_ptr = esc_sequence((unsigned char*)"Brepro.c", Exp_ptr);
            }
            break;
        case -6:                                     // __DATE__
            if (!pIPM->CanUseTimeMacros())
                fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, 0x6d7);
            move_to_exp_esc('"', (unsigned char*)CurrentDate);
            break;
        case -7:                                     // __TIME__
            if (!pIPM->CanUseTimeMacros())
                fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, 0x6dc);
            move_to_exp_esc('"', (unsigned char*)CurrentTime);
            break;
        case -8:                                     // __STDC__ and friends: "1"
            move_to_exp((unsigned char*)"1");
            break;
        case -9:                                     // __TIMESTAMP__
            if (!pIPM->CanUseTimeMacros())
                fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, 0x6ff);
            if (!PchC.m_fBrepro) {
                char* t = AscFtime(GetTimeStamp());
                memcpy(CurrentTimeStamp, t, 0x1a);
                *(unsigned long*)(CurrentTimeStamp + 0xb) = *(unsigned long*)(t + 0x10);
                *(unsigned long*)(CurrentTimeStamp + 0xf) = *(unsigned long*)(t + 0x14);
                *(unsigned long*)(CurrentTimeStamp + 0x13) = *(unsigned long*)(t + 0x0a);
                CurrentTimeStamp[0x17] = t[0x0e];
                CurrentTimeStamp[0x18] = 0;
                move_to_exp_esc('"', (unsigned char*)CurrentTimeStamp);
            } else {
                CurrentTimeStamp[0] = '1';
                CurrentTimeStamp[1] = 0;
                move_to_exp_esc('"', (unsigned char*)CurrentTimeStamp);
            }
            break;
        case -14:                                    // three names joined: __FUNCTION__-like keyword
        case -15:
        case -16:
            if (Tiny_lexer_nesting > 1) {
                move_to_exp(Id_pragmaA->m_name);
                move_to_exp((unsigned char*)" ");
                move_to_exp(pCurId->m_name);
                move_to_exp((unsigned char*)"  ");
            } else if (Prep) {
                move_to_exp(pCurId->m_name);
            } else {
                Token::tmpValueme.m_id = pCurId;
                result = AllocToken(TOK_MACRO_FUNC, Token::tokenLife.m_cur, Token::tmpValueme);
            }
            break;
        case -18:                                    // __FUNCSIG__-like keyword
        case -19:
            if (Prep || Tiny_lexer_nesting > 1) {
                move_to_exp(pCurId->m_name);
            } else {
                Token::tmpValueme.m_id = pCurId;
                result = AllocToken(TOK_MACRO_FUNCSIG, Token::tokenLife.m_cur, Token::tmpValueme);
            }
            break;
        case -21: {                                  // __COUNTER__
            char buf[64];
            unsigned int n = CounterValue++;
            sprintf(buf, "%u", n);
            move_to_exp((unsigned char*)buf);
            break;
        }
        default:
            break;
        }
        if (rescan_expansion()) {
            if (result != 0)
                return result;
            if (fLine)
                fixup_line_expansion();
            return ExpandedMacroToken;
        }
    } else if (nf == 0) {
        // an object-like macro
        result = ExpandedMacroToken;
        if (SourceBrowserNam)
            pSbr->NoteMacroUndef(d);
        if (d->m_body->m_text[0] == 0) {
            Exp_ptr = Save_Exp_ptr;
        } else {
            push_macro(d);
            expand_definition();
        }
    } else {
        // a function-like macro: needs '(' next
        nArgs = (nf == -1) ? 0 : nf;
        for (;;) {
            if (!can_get_non_white(&flags))
                goto scan_expansion;
            if (*Current_char != '/')
                break;
            Current_char++;
            if (PchC.m_fNoKeepFormals ? SkipComment_Cxx() : SkipComment_C())
                continue;
            Current_char--;
            break;
        }
        if (*Current_char == '(') {
            Current_char++;
            if (result == 0)
                result = ExpandedMacroToken;
            LexState |= 0x400;
            get_actuals(d, nArgs);
            LexState &= ~0x400u;
            if (SourceBrowserNam)
                pSbr->NoteMacroUndef(d);
        } else {
            // not a call: the macro's name stands for itself
            push_macro(d);
            expand_definition();
            p = Exp_ptr;
            Save_Exp_ptr = Exp_ptr;
            move_to_exp(d->m_id->m_name);
            if (flags & 4) {
                move_to_exp((unsigned char*)"\n");
                tokenInputStack.decrCurrentLineNumber();
            } else if (flags & 1) {
                move_to_exp((unsigned char*)" ");
            }
            Current_char = p;
            if (rescan_expansion())
                return result ? result : ExpandedMacroToken;
        }
    }

scan_expansion:
    // scan the expansion text for further macro names while it is being rescanned
    for (;;) {
        if (Tiny_lexer_nesting == 0) {
            if (fLine)
                fixup_line_expansion();
            return result;
        }
        c = *Current_char++;
        cls = Charmap[c];
        if (cls > 0x2d)
            goto put;
        switch (cls) {
        case 0:
            if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN())) {
                Exp_ptr += GetMultiByteString(Exp_ptr);
                c = ' ';
                goto put;
            } else {
                unsigned int r = handle_eos();
                if ((r & 0x50) == 0)
                    continue;
            }
            goto put;
        default:
            goto put;
        case 1:
            while (Charmap[*Current_char] == 1)
                Current_char++;
            *Exp_ptr++ = ' ';
            continue;
        case 6:
        case 7:
        case 0x21:
        case 0x26:
        case 0x2c:
        case 0x2d:
            Save_Exp_ptr = Exp_ptr;
            ok = tl_getid(c);
            id = pCurId;
            if (ok && (d = id->m_defn) != 0) {
                bool fActive = false;
                for (int i = Macro_depth; i >= 0; i--)
                    if (Macro_expansion[i].m_defn == d && Macro_expansion[i].m_fActive) {
                        fActive = true;
                        break;
                    }
                if (!fActive) {
                    if (id->m_flags & ID_DEPRECATED)
                        WARN(3, 0x3e3);
                    goto again;
                }
                // already being expanded: mark the name as not expandable ({4, length})
                *Exp_ptr = 4;
                Exp_ptr[1] = (unsigned char)strlen((char*)id->m_name);
                Exp_ptr += 2;
            }
            if ((LexState & 0x1000) && id == DefinedId)
                do_defined((Id_t*)Exp_ptr);
            continue;
        case 9:
            if (Charmap[*Current_char] == 0x1d) {
                c = '.';
                goto number;
            }
            *Exp_ptr++ = '.';
            continue;
        case 0x15:
        case 0x16:
            Exp_ptr = gather_chars(Exp_ptr, c);
            continue;
        case 0x1d:
        number:
            for (;;) {
                do {
                    *Exp_ptr++ = c;
                    c = *Current_char++;
                } while (Contmap[c] & 4);
                for (;;) {
                    if ((c != '+' && c != '-') || (*Exp_ptr != 'e' && *Exp_ptr != 'E')) {    // [sic] *Exp_ptr
                        Current_char--;
                        goto number_done;
                    }
                    *Exp_ptr++ = c;
                    c = *Current_char++;
                    if (Contmap[c] & 4)
                        break;
                }
            }
        number_done:
            continue;
        case 0x27:
            move_to_exp_esc('\'', do_strformal());
            continue;
        case 0x28:
            move_to_exp_esc('"', do_strformal());
            continue;
        }
    put:
        *Exp_ptr++ = c;
    }
}

// @ 0x10a0cb90
// Gathers the actual arguments of a call (the '(' was just read) into the expansion buffer, then each actual into the
// actuals buffer as {int cb; text; '\0' 'A'}. regs: d, nMacroFormals on the stack
void __fastcall get_actuals(s_defn* d, int nMacroFormals)
{
    int flags;
    unsigned char* pStart = 0;                       // start of the current actual in the expansion buffer
    unsigned char* pPrevStart;
    int nCommas = 0;
    int nParens = 0;
    bool fClosed = false;                            // the closing ')' was seen
    bool fAnyText = false;
    unsigned char* pSavedAct = Act_ptr;
    unsigned char c, c2;
    unsigned int r;
    unsigned char* pBase;
    unsigned char* text;
    int idx;

    *Exp_ptr++ = Current_char[-1];

next_actual:
    pPrevStart = pStart;
    if (!can_get_non_white(&flags)) {
        if (flags & 2)
            fatal_in_macro((FatalNumber)0x39);
        goto finish;
    }
    if (*Current_char == '/') {
        Current_char++;
        if (PchC.m_fNoKeepFormals ? SkipComment_Cxx() : SkipComment_C())
            goto next_actual;
        pStart = Exp_ptr;
        *Exp_ptr++ = '/';
    } else {
        pStart = Exp_ptr;
    }

scan:
    c = *Current_char++;
    switch (Charmap[c]) {
    case 0:
    case 0x21:
        if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN())) {
            Exp_ptr += GetMultiByteString(Exp_ptr);
            c = *Current_char++;
            if (Charmap[c] != 0x26) {
                if (c != 4) {
                    Current_char--;
                    goto scan;
                }
                *Exp_ptr++ = 4;
                *Exp_ptr++ = *Current_char++;
                goto scan;
            }
        }
        {
            unsigned char* pSaved = Act_ptr;
            r = handle_eos();
            if (r & 0xa)
                return;
            Act_ptr = pSaved;
            if ((r & 0x50) == 0)
                goto scan;
        }
        goto put;
    case 1:
    case 5:
        Current_char--;
        if (!can_get_non_white(&flags)) {
            if (flags & 2)
                fatal_in_macro((FatalNumber)0x39);
            goto store_actual;
        }
        goto scan;
    case 3:
        if (PchC.m_fNoKeepFormals ? SkipComment_Cxx() : SkipComment_C()) {
            if (Exp_ptr > pMacroExpBase && Exp_ptr[-1] == ' ')
                goto scan;
            c = ' ';
        } else {
            c = '/';
        }
        goto put;
    case 4:                                          // '('
        nParens++;
        goto put;
    case 6:
    case 7:
        *Exp_ptr++ = c;
        c2 = *Current_char;
        while (Contmap[c2] & 3) {
            *Exp_ptr++ = c2;
            c2 = *++Current_char;
        }
        Current_char++;
        if ((signed char)c2 < 0 || (c2 == '\\' && IsCompleteUCN())) {
            Exp_ptr += GetMultiByteString(Exp_ptr);
            c2 = *Current_char++;
        }
        if (Charmap[c2] == 0x26)
            goto actual_2d;
        if (c2 == 4) {
            *Exp_ptr++ = 4;
            *Exp_ptr++ = *Current_char++;
        } else {
            Current_char--;
        }
        goto scan;
    case 0x15:
    case 0x16:
        Exp_ptr = gather_chars(Exp_ptr, c);
        goto scan;
    case 0x1b:                                       // ','
        if ((d->m_body->m_fVariadic == 0 || nCommas != nMacroFormals - 1) && nParens == 0) {
            nCommas++;
            goto store_actual;
        }
        goto put;
    case 0x1c:                                       // ')'
        nParens--;
        if (nParens < 0) {
            fClosed = true;
            goto store_actual;
        }
        goto put;
    case 0x26:
    actual_expanded:
        idx = *Current_char++;
        text = ActualText(idx, true);
        if (text != 0)
            while (*text)
                *Exp_ptr++ = *text++;
        goto scan;
    case 0x27:                                       // #x
        idx = *Current_char++;
        move_to_exp_esc('"', ActualText(idx, false));
        goto scan;
    case 0x28:                                       // #@x
        idx = *Current_char++;
        move_to_exp_esc('\'', ActualText(idx, false));
        goto scan;
    case 0x2c:                                       // a##b operand
        idx = *Current_char++;
        move_to_exp_paste(ActualText(idx, false));
        goto scan;
    case 0x2d:                                       // ,##__VA_ARGS__: drop the comma when the variadic is empty
    actual_2d:
        text = ActualText(*Current_char, true);
        if (pPrevStart != 0 && (text == 0 || *text == 0)) {
            unsigned char* q = Exp_ptr;
            do {
                q--;
                if (q < pPrevStart)
                    goto actual_expanded;
            } while (*q != ',');
            *q = ' ';
        }
        goto actual_expanded;
    default:
        break;
    }
put:
    *Exp_ptr++ = c;
    goto scan;

store_actual:                                        // c is the ',' or ')' that ends the actual
    pBase = Act_ptr;
    if (Exp_ptr - 2 >= pMacroExpBase && Charmap[Exp_ptr[-1]] == 1 && Charmap[Exp_ptr[-2]] != 0x29)
        Exp_ptr--;
    if (pStart < Exp_ptr) {
        int n = (int)(Exp_ptr - pStart);
        fAnyText = true;
        memcpy(pBase + 4, pStart, n);
        unsigned char* q = pBase + 4 + n;
        *q++ = 0;
        *q++ = 'A';
        *(int*)pBase = (int)(q - pBase);
        Act_ptr = q;
    } else if (nCommas != 0 || !fClosed) {
        pBase[4] = 0;
        pBase[5] = 'A';
        *(int*)pBase = 6;
        Act_ptr = pBase + 6;
    }
    *Exp_ptr++ = c;
    if (nParens >= 0)
        goto next_actual;

finish:
    if (nCommas == 0)
        nActuals = fAnyText ? 1 : 0;
    else
        nActuals = nCommas + 1;
    pActuals = pSavedAct;
    if (nMacroFormals < nActuals) {
        if (!d->m_body->m_fVariadic)
            WARN(1, 2, pCurId);
    } else if (nMacroFormals > nActuals) {
        if (!(d->m_body->m_fVariadic && nMacroFormals == nActuals + 1))
            WARN(1, 3, pCurId);
    }
    if (d->m_body->m_text[0] == 0) {
        Exp_ptr = Save_Exp_ptr;
        Act_ptr = pActuals;
        return;
    }
    push_macro(d);
    {
        s_expstr& e = Macro_expansion[Macro_depth];
        if (e.m_nActuals <= e.m_iFormal) {
            expand_definition();
            return;
        }
        // (expand_macro inlined) deliver the next formal's text
        signed char i = e.m_iFormal++;
        unsigned char* a = e.m_actuals;
        for (; i != 0; i--)
            a += *(int*)a;
        Current_char = a + 4;
    }
}

// @ 0x10a0d290
// The expansion at the innermost level has been written: rescan it. True when this was the outermost expansion
// (the text is complete and Current_char now reads it).
bool __fastcall rescan_expansion(void)
{
    Tiny_lexer_nesting--;
    if (Tiny_lexer_nesting == 0) {
        *Exp_ptr = 0;
        Exp_ptr[1] = 'R';
        Exp_ptr += 2;
        Current_char = Macro_expansion[Macro_depth].m_expBase;
        SBR_BufferMacro = 1;
        return true;
    }
    Current_char = Macro_expansion[Macro_depth].m_cur;
    Act_ptr = Macro_expansion[Macro_depth].m_actuals;
    Macro_expansion[Macro_depth].m_fActive = 0;
    Macro_depth--;
    return false;
}

// @ 0x10a0d310
// regs: start eax. Appends the expansion text since `start` to the actuals as one {cb; text; '\0' 'A'} item
void __fastcall move_to_actual(unsigned char* start, unsigned char* unused)
{
    unsigned char* pBase = Act_ptr;
    size_t n = Exp_ptr - start;
    memcpy(pBase + 4, start, n);
    unsigned char* q = pBase + 4 + n;
    *q++ = 0;
    *q++ = 'A';
    *(int*)pBase = (int)(q - pBase);
    Act_ptr = q;
}

// @ 0x10a0d350
// Writes `text` into the expansion buffer between `quote`s for #x / #@x, escaping '"' and '\\' inside string and
// character literals (regs: text eax, quote on the stack)
void __fastcall move_to_exp_esc(unsigned char quote, unsigned char* text)
{
    if (text == 0)
        return;
    bool fInLit = false;
    char litCls = 0;
    *Exp_ptr++ = quote;
    for (;;) {
        unsigned char c = *text;
        char cls = Charmap[c];
        switch (cls) {
        case 0:
            if (c == 0) {
                *Exp_ptr++ = quote;
                return;
            }
            if (c == '\\' && fInLit) {
                *Exp_ptr++ = '\\';
                if (text[1] == '"') {
                    *Exp_ptr++ = '\\';
                    *Exp_ptr++ = '\\';
                    text++;
                }
            }
            break;
        case 0x15:                                   // '\''
        case 0x16:                                   // '"'
            if (cls == 0x16 && quote == '"')
                *Exp_ptr++ = '\\';
            else if (quote == '\'')
                break;
            if (!fInLit) {
                *Exp_ptr++ = *text++;
                fInLit = true;
                litCls = cls;
                continue;
            }
            if (cls == litCls) {
                *Exp_ptr++ = *text++;
                fInLit = false;
                continue;
            }
            break;
        case 0x29:                                   // {4, n}: a "not expandable" mark: skip it
            text += 2;
            continue;
        case 0x2a:                                   // {5 ... '@' text 6}: a __LINE__ placeholder: keep the text
            do {
                c = *text++;
            } while (c != '@');
            c = *text;
            while (c != 6) {
                text++;
                *Exp_ptr++ = c;
                c = *text;
            }
            text++;
            continue;
        default:
            break;
        }
        *Exp_ptr++ = *text++;
    }
}

// @ 0x10a0d4a0
void __fastcall move_to_exp(unsigned char* text)
{
    if (text != 0) {
        unsigned char c = *text;
        while (c != 0) {
            text++;
            *Exp_ptr++ = c;
            c = *text;
        }
    }
}

// @ 0x10a0d4d0
// regs: text eax. Like move_to_exp but keeps {4, n} marks and unwraps __LINE__ placeholders ({5 ... '@' text 6})
void __fastcall move_to_exp_paste(unsigned char* text)
{
    if (text == 0)
        return;
    unsigned char c = *text;
    while (c != 0) {
        if (c == 4) {
            *Exp_ptr++ = 4;
            c = *++text;
            *Exp_ptr++ = c;
        } else if (c == 5) {
            text++;
            do {
                c = *text++;
            } while (c != '@');
            c = *text;
            while (c != 6) {
                text++;
                *Exp_ptr++ = c;
                c = *text;
            }
        } else {
            *Exp_ptr++ = c;
        }
        c = *++text;
    }
}

// @ 0x10a0d540
// regs: p eax. `p` points at a {5 ... '@' text 6} __LINE__ placeholder: copies one of its two texts to the
// expansion and steps over the placeholder
void __fastcall move_LINE_to_exp(unsigned char*& p, bool fSecond)
{
    p++;
    if (!fSecond) {
        while (*p != '@') {
            *Exp_ptr++ = *p;
            p++;
        }
        unsigned char c;
        do {
            c = *p++;
        } while (c != 6);
        return;
    }
    unsigned char c;
    do {
        c = *p++;
    } while (c != '@');
    while (*p != 6) {
        *Exp_ptr++ = *p;
        p++;
    }
    p++;
}

// @ 0x10a0d5c0
// Rewrites the expansion at Current_char in place, keeping only the first text of each __LINE__ placeholder
void __fastcall fixup_line_expansion(void)
{
    unsigned char* pr = Current_char;
    unsigned char* pw = Current_char;
    unsigned char c = *pr;
    for (;;) {
        if (c == 0) {
            *pw = 0;
            pw[1] = 'R';
            return;
        }
        if (c == 4) {
            *pw++ = 4;
            pr++;
            c = *pr;
            *pw++ = c;
            pr++;
        } else if (c == 5) {
            c = *++pr;
            while (c != '@') {
                pr++;
                *pw++ = c;
                c = *pr;
            }
            do {
                c = *pr++;
            } while (c != 6);
        } else {
            *pw++ = c;
            pr++;
        }
        c = *pr;
    }
}

// @ 0x10a0d630
// Opens a new expansion level for macro `d`. regs: d on the stack
void __fastcall push_macro(s_defn* d)
{
    unsigned char* pAct = pActuals;
    int depth = Macro_depth + 1;
    Macro_depth = depth;
    if (depth > 0xff)
        fatal_varargs((FatalNumber)9);
    Tiny_lexer_nesting++;
    s_expstr& e = Macro_expansion[depth];
    e.m_defn = d;
    e.m_actuals = pAct;
    e.m_nActuals = (signed char)nActuals;
    Exp_ptr = Save_Exp_ptr;
    e.m_iFormal = 0;
    e.m_cur = Current_char;
    e.m_expBase = Exp_ptr;
}

// @ 0x10a0d6b0
// Starts reading the definition's text (past the formals' names in a C compile)
void __fastcall expand_definition(void)
{
    s_expstr& e = Macro_expansion[Macro_depth];
    Current_char = e.m_defn->m_body->m_text;
    if (!PchC.m_fNoKeepFormals) {
        for (int n = e.m_defn->m_body->m_nFormals; n > 0; n--)
            Current_char += *Current_char;
    }
    e.m_fActive = 1;
}

// @ 0x10a0d710
// Delivers the next formal's name text, or (all done) the definition
void __fastcall expand_macro(void)
{
    s_expstr& e = Macro_expansion[Macro_depth];
    signed char i = e.m_iFormal;
    if (e.m_nActuals <= i) {
        expand_definition();
        return;
    }
    e.m_iFormal = i + 1;
    unsigned char* a = e.m_actuals;
    for (; i != 0; i--)
        a += *(int*)a;
    Current_char = a + 4;
}

// @ 0x10a0d760
// Reads the identifier starting with `c` out of the text being rescanned into the expansion buffer, pasting in the
// text of formal references, and looks it up. True when it is an identifier that has to be tried as a macro (the id
// is in pCurId). regs: c eax
bool __fastcall tl_getid(unsigned char c)
{
    unsigned char* pStart = Exp_ptr;
    bool fAllIdent = true;
    unsigned int nSkip = (unsigned int)-1;           // the {4, n} mark's length
    int nIdChars = 0;
    unsigned char* pCur = Current_char;
    unsigned char* pOut;
    unsigned char* text;
    unsigned char* pEnd;
    int cls;

    for (;;) {
        pOut = Exp_ptr;
        cls = Charmap[c];
        if (cls == 0x26 || cls == 0x2c || cls == 0x2d) {
            unsigned char idx = *pCur++;
            s_expstr& e = Macro_expansion[Macro_depth];
            if ((signed char)idx > e.m_nActuals) {
                text = 0;
            } else {
                if (cls != 0x2c)
                    idx += e.m_nActuals;
                text = e.m_actuals;
                for (unsigned char n = idx - 1; n != 0; n--)
                    text += *(int*)text;
                text += 4;
            }
            if (cls == 0x2d && (text == 0 || *text == 0)) {
                unsigned char* q = pStart;
                do {
                    q--;
                    pStart = pOut;
                    if (q < pMacroExpBase)
                        goto no_comma;
                } while (*q != ',');
                *q = ' ';
            }
        no_comma:
            if (text != 0) {
                unsigned char t = *text;
                while (t != 0) {
                    if ((Contmap[t] & 3) == 0 && (signed char)t >= 0) {
                        fAllIdent = false;
                        if (t == 4) {
                            *pOut = 4;
                            pOut[1] = text[1];
                            Exp_ptr = pOut + 2;
                            text += 2;
                        } else if (t == 5) {
                            move_LINE_to_exp(text, cls == 0x2c);
                        } else {
                            goto store_char;
                        }
                    } else {
                    store_char:
                        *pOut = t;
                        Exp_ptr = pOut + 1;
                        text++;
                        nIdChars++;
                    }
                    pOut = Exp_ptr;
                    t = *text;
                }
            }
        } else {
            *Exp_ptr++ = c;
            nIdChars++;
        }
        // the rest of the identifier from the text being rescanned
        for (;;) {
            c = *pCur++;
            if ((Contmap[c] & 3) || (signed char)c < 0) {
                *Exp_ptr++ = c;
                nIdChars++;
                continue;
            }
            if (Charmap[c] == 0x29) {
                nSkip = *pCur++;
                continue;
            }
            break;
        }
        cls = Charmap[c];
        if (cls != 0x26 && cls != 0x2c)
            break;
    }
    pCur--;
    Current_char = pCur;
    // L / A prefixed string-ish keyword calls spelled as three names: fold them back into one [I]
    if (Macro_depth > 1 && (*pStart == 'L' || *pStart == 'A') && Exp_ptr - pStart >= 0x16 &&
        strncmp((char*)pStart + 1, (char*)Id_pragmaA->m_name, 9) == 0) {
        pEnd = pStart + 0xb;
        if (strncmp((char*)pEnd, (char*)Id_pragmaB->m_name, 0xb) == 0) {
            pEnd += 0xb;
        } else if (Exp_ptr - pStart >= 0x17 && strncmp((char*)pEnd, (char*)Id_pragmaC->m_name, 0xc) == 0) {
            pEnd += 0xc;
        } else if (Exp_ptr - pStart >= 0x18 && strncmp((char*)pEnd, (char*)Id_pragmaD->m_name, 0xd) == 0) {
            pEnd += 0xd;
        } else {
            pEnd = 0;
        }
        if (pEnd != 0) {
            _snprintf((char*)pStart, 9, "%s", *pStart == 'L' ? Id_pragmaL->m_name : Id_pragmaN->m_name);
            pStart[9] = '(';
            if (pEnd < Exp_ptr) {
                *pEnd = ')';
                return false;
            }
            *Exp_ptr++ = ')';
            return false;
        }
    }
    if (!fAllIdent)
        return false;
    if (nSkip == (unsigned int)(Exp_ptr - pStart) && nSkip != (unsigned int)-1) {
        *Exp_ptr++ = 4;
        *Exp_ptr++ = (unsigned char)nSkip;
        return false;
    }
    *Exp_ptr = 0;
    pCurId = GetIdForString((char*)pStart, nIdChars, &fAllIdent);
    return !fAllIdent;
}

// @ 0x10a0dad0
// The text of the formal named by the {index} byte at Current_char (for #x / #@x in a rescanned expansion)
unsigned char* __fastcall do_strformal(void)
{
    unsigned char idx = *Current_char++;
    s_expstr& e = Macro_expansion[Macro_depth];
    unsigned char* a = e.m_actuals;
    if ((signed char)idx > e.m_nActuals)
        return 0;
    while (--idx != 0)
        a += *(int*)a;
    return a + 4;
}

// @ 0x10a0db20
// Skips white space, newlines and (when allowed) end-of-buffer markers. True when a token character is next (it is left
// unread); *pflags: 1 white space seen, 2 end of input, 4 a newline was passed. regs: pflags edi
bool __fastcall can_get_non_white(int* pflags)
{
    bool fFound = false;
    unsigned char* p;
    unsigned int r;

    *pflags = 0;
    for (;;) {
        for (;;) {
            char cls = Charmap[*Current_char];
            p = Current_char + 1;
            if (cls == 0)
                break;
            if (cls != 1) {
                if (cls != 5)
                    goto found;
                if (LexState & 0x2000)
                    goto done;
                if (PositionGenerator_t::m_state.m_top != 0 && *PositionGenerator_t::m_state.m_top)
                    DefaultPos++;
                tokenInputStack.m_raw = DefaultPos;
                Current_char = p;
                if (WarnTable->m_mode != 0) {
                    if (WarnTable->m_mode == 1) {
                        WarnTable->m_mode = 2;
                    } else {
                        WarnTable->PopState();
                        WarnTable->m_mode = 0;
                    }
                }
                LexState |= 0x100000;
                *pflags |= 4;
                p = Current_char;
            }
            Current_char = p;
            *pflags |= 1;
        }
        if (Macro_depth == 0 && (*Current_char == 0 || *Current_char == 0x1a)) {
            Current_char = p;
            if (io_eob() != 0) {
                *pflags |= 2;
                goto unread;
            }
            continue;
        }
        Current_char = p;
        r = handle_eos();
        if (r & 10)
            goto done;
        p = Current_char;
        if ((r & ~0x50u) == 0)
            goto found;
    }
found:
    Current_char = p;
    fFound = true;
unread:
    Current_char--;
done:
    if ((*pflags & 1) && pMacroExpBase < Exp_ptr && Exp_ptr[-1] != ' ')
        *Exp_ptr++ = ' ';
    return fFound;
}

// @ 0x10a0dc50
// regs: n on the stack
__declspec(noreturn) void __fastcall fatal_in_macro(FatalNumber n)
{
    tokenInputStack.setCurrentLineNumber(Macro_line);
    fatal(n);
}

// ---------------------------------------------------------------------------------------------------- end of source

// @ 0x10a0dc70
// The current file is out of input. 1: more input now; 3: the file ended without a newline (preprocess-only)
int __fastcall HandleFileEOS(void)
{
    if (io_eob()) {
        if (LexState & 0x200)
            FATAL(0x47);
        if (LexState & 0x400)
            fatal_in_macro((FatalNumber)0x39);
        if (!(LexState2 & 0x1000)) {
            if (Prep && !Ftop->m_fEofNewline && cbRemainingInBuffer() == 0)
                return 3;
            FATAL(4);
        }
        if (!(LexState2 & 0x800000))
            fatal_varargs((FatalNumber)10, '"', PchUFile, '"');
        mfcreate(&MF_inlinefunc);
        mFwriteFormat(MF_inlinefunc, "#pragma hdrstop\n");
        UseInlineFile(false);
    }
    return 1;
}

// @ 0x10a0dd20
// A '?' ended the buffer's text: finish reading a trigraph across the end of the buffer. Returns 1 when a trigraph was
// replaced at Current_char, 0x40 when it was not one
int __fastcall iTrigraphEOS(void)
{
    unsigned char* p = Current_char;
    unsigned char c;

    while (*p != '?') {
        Current_char = p + 1;
        if (*p != 0 || Macro_depth != 0) {
            Current_char = p;
            return 0x40;
        }
        HandleFileEOS();
        Current_char[-1] = '?';
        p = Current_char;
    }
    c = p[1];
    Current_char = p + 2;
    while (c < 0x3f) {
        switch (c) {
        case 0:
            if (Macro_depth != 0)
                goto not_trigraph;
            HandleFileEOS();
            c = *Current_char++;
            continue;
        default:
            goto not_trigraph;
        case '!': Current_char[-1] = '|'; break;
        case '\'': Current_char[-1] = '^'; break;
        case '(': Current_char[-1] = '['; break;
        case ')': Current_char[-1] = ']'; break;
        case '-': Current_char[-1] = '~'; break;
        case '/': Current_char[-1] = '\\'; break;
        case '<': Current_char[-1] = '{'; break;
        case '=': Current_char[-1] = '#'; break;
        case '>': Current_char[-1] = '}'; break;
        }
        Current_char--;
        return 1;
    }
not_trigraph:
    Current_char[-2] = '?';
    Current_char[-3] = '?';
    Current_char -= 2;
    return 0x40;
}

// @ 0x10a0def0
// Current_char[-1] is a character the scanner could not classify as ordinary text (class 0): a trigraph start, a
// backslash-newline, the end of the file's buffer, or one of the markers that end a macro expansion level. Returns a bit
// set: 1 trigraph replaced / new line, 2 an actual was gathered, 4 / 8 expansion ended, 0x10 backslash, 0x20 end of
// macro, 0x40 plain character.
int __fastcall handle_eos(void)
{
    int depth = Macro_depth;
    if (Current_char[-1] == '?')
        return iTrigraphEOS();
    if (Current_char[-1] == '\\') {
        if (Macro_depth == 0 && checknl() != 0)
            return 1;
        return 0x10;
    }
    if (Macro_depth == 0)
        return HandleFileEOS();
    unsigned char c = *Current_char++;
    if (c != 'A') {
        if (c == 'D') {
            bool f = rescan_expansion();
            return (f ? 4 : 0) + 4;
        }
        if (c != 'R') {
            if (Nerrors > 0)
                fatal_in_macro((FatalNumber)4);
            return 0;
        }
        Current_char = Macro_expansion[Macro_depth].m_cur;
        Macro_expansion[Macro_depth].m_fActive = 0;
        if (Macro_depth == 1) {
            Act_ptr = pMacroActBase;
            Exp_ptr = pMacroExpBase;
        }
        if (SBR_BufferMacro == 0 && SourceBrowserNam != 0) {
            pSbr->NoteMacroEnd();
            depth = Macro_depth;
        }
        SBR_BufferMacro = 0;
        Macro_depth = depth - 1;
        return 0x20;
    }
    move_to_actual(Macro_expansion[depth].m_expBase, Current_char);
    Exp_ptr = Macro_expansion[depth].m_expBase;
    Current_char = Exp_ptr;
    expand_macro();
    return 2;
}

// ---------------------------------------------------------------------------------------------------- helpers in this obj

// @ 0x10a0e0b0
template<size_t N> int __cdecl sprintf(char (&buf)[N], char const* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsprintf_s(buf, N, fmt, ap);
    va_end(ap);
    return r;
}

// @ 0x10a0e0d0
// #pragma warning(pop): restore the warning levels recorded by the matching push
void WarningTable_t::PopState()
{
    if (m_log == 0) {
        WARN(3, 0xc1);
        return;
    }
    if (m_cur->m_shared != 0) {                      // copy on write
        WarnState* n = new (LIFE_0) WarnState;
        if (n != 0) {
            memcpy(n->m_levels, m_cur->m_levels, sizeof(n->m_levels));
            n->m_first = m_cur->m_first;
            n->m_shared = 0;
        }
        m_cur = n;
    }
    WarnNode* node = m_log;
    m_log = (WarnNode*)(node->m_link & ~1u);
    unsigned long link = node->m_link;
    while (link & 1) {
        unsigned long v = node->m_val;
        unsigned char nib = (unsigned char)(v >> 28);
        unsigned char* b = m_cur->m_levels + ((v & 0xfffffff) >> 1);
        if ((v & 1) == 0)
            *b = *b ^ ((*b ^ nib) & 0xf);
        else
            *b = (unsigned char)(nib << 4 | (*b & 0xf));
        node->m_link = (unsigned long)WarnFreeNodes;
        WarnNode* next = m_log;
        WarnFreeNodes = node;
        m_log = (WarnNode*)(next->m_link & ~1u);
        node = next;
        link = node->m_link;
    }
    m_cur->m_first = node->m_val;
    node->m_link = (unsigned long)WarnFreeNodes;
    WarnFreeNodes = node;
}

// @ 0x10a0e1c0
void TokenStreamStack::decrCurrentLineNumber()
{
    if (PositionGenerator_t::m_state.m_top != 0 && *PositionGenerator_t::m_state.m_top)
        DefaultPos--;
    m_raw = DefaultPos;
}

// @ 0x10a0e1f0
// The next non-blank character (blanks are class 1)
unsigned char __fastcall skip_cwhite(void)
{
    unsigned char c;
    do {
        c = *Current_char++;
    } while (Charmap[c] == 1);
    if (!(Contmap[c] & 0x20))
        return skip_cwhite_special(c);
    return c;
}

// @ 0x10a0e230
void TextBuffer::Terminate()
{
    unsigned char zero = 0;
    if (!Append(&zero, 1, 0))
        FATAL(0x3c);
}

// @ 0x10a0e260
// regs: this eax, cb edi, pb on the stack
int Buffer::Append(unsigned char* pb, long cb, unsigned char** ppb)
{
    if (pb == 0 || cb < 0)
        return 0;
    if (cb > m_cap - (m_cur - m_base) && !grow(cb))
        return 0;
    unsigned char* dst = m_cur;
    unsigned char* oldBase = m_base;
    m_cur += cb;
    if (oldBase != 0 && oldBase != m_base && m_onMove != 0)
        m_onMove(m_ctx, oldBase, oldBase);
    memcpy(dst, pb, cb);
    return 1;
}

// @ 0x10a0e2d0
// regs: this eax, cb ecx
int Buffer::Reserve(long cb, unsigned char** ppb)
{
    unsigned char* oldBase = m_base;
    m_cur += cb;
    if (oldBase != 0 && oldBase != m_base && m_onMove != 0)
        m_onMove(m_ctx, oldBase, oldBase);
    return 1;
}

// @ 0x10a0e300
// Makes room for `cb` more bytes; the new size grows geometrically unless the mode says otherwise. regs: cb eax, this esi
int Buffer::grow(long cb)
{
    long cap = m_cap;
    long n;
    if (0x7fffffff - cap < cb)
        return 0;
    if (m_mode == 0 || (m_mode == 2 && m_fGrown) || (m_mode == 1 && !m_fGrown)) {
        long extra = cap / 2;
        if (cb > extra)
            extra = cb;
        n = (extra + cap + m_align - 1) & ~(m_align - 1);
        if (n < cap + cb)
            n = cap + cb;
    } else {
        n = cap + cb;
    }
    unsigned char* p = m_alloc->Alloc(n);
    if (p == 0)
        return 0;
    m_cap = n;
    size_t used = m_cur - m_base;
    memcpy(p, m_base, used);
    memset(p + used, 0, m_cap - used);
    m_alloc->DeAlloc(m_base);
    unsigned char* oldBase = m_base;
    m_cur = p + used;
    m_base = p;
    if (oldBase != p && m_onMove != 0)
        m_onMove(m_ctx, p, p);
    m_fGrown = 1;
    m_align = 0x1000;
    return 1;
}

// @ 0x10a0e3e0
// regs: this eax
void TextBuffer::Format(char const* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vFormat(fmt, ap);
    va_end(ap);
}

// @ 0x10a0e3f0
// Appends fmt to the buffer expanding %% %c %d %lld %s %u; running out of memory is fatal. regs: this ecx, fmt edx
void TextBuffer::vFormat(char const* fmt, char* args)
{
    char tmp[32];
    unsigned char ch;
    unsigned char* src;
    long cb;

    for (; (ch = *fmt) != 0; fmt++) {
        if (ch != '%') {
            if (!Append(&ch, 1, 0))
                FATAL(0x3c);
            continue;
        }
        fmt++;
        switch (*fmt) {
        case '%':
            ch = '%';
            src = &ch;
            cb = 1;
            break;
        case 'c':
            ch = (unsigned char)*(int*)args;
            args += 4;
            src = &ch;
            cb = 1;
            break;
        case 'd':
            sprintf(tmp, "%d", *(int*)args);
            args += 4;
            src = (unsigned char*)tmp;
            cb = (long)strlen(tmp);
            break;
        case 'l':
            if (strncmp(fmt, "lld", 3) != 0)
                continue;
            sprintf(tmp, "%lld", *(__int64*)args);
            args += 8;
            cb = (long)strlen(tmp);
            if (!Append((unsigned char*)tmp, cb, 0))
                FATAL(0x3c);
            fmt += 2;
            continue;
        case 's':
            src = *(unsigned char**)args;
            args += 4;
            cb = (long)strlen((char*)src);
            break;
        case 'u':
            sprintf(tmp, "%u", *(unsigned int*)args);
            args += 4;
            src = (unsigned char*)tmp;
            cb = (long)strlen(tmp);
            break;
        default:
            continue;
        }
        if (!Append(src, cb, 0))
            FATAL(0x3c);
    }
}

// @ 0x10a0e680
template<size_t N> int __cdecl sprintf(char (&buf)[N], char const* fmt, ...);   // the <32> instance (same template)

// @ 0x10a0e6a0
void TextBuffer::Append(char const* sz)
{
    if (!Buffer::Append((unsigned char*)sz, (long)strlen(sz), 0))
        FATAL(0x3c);
}

// @ 0x10a0e6d0
Buffer::~Buffer()
{
    if (m_base != 0) {
        m_alloc->DeAlloc(m_base);
        m_base = 0;
        m_cur = 0;
        m_cap = 0;
    }
}

// @ 0x10a0e6d0 (ICF with ~Buffer)
TextBuffer::~TextBuffer()
{
    if (m_base != 0) {
        m_alloc->DeAlloc(m_base);
        m_base = 0;
        m_cur = 0;
        m_cap = 0;
    }
}

// @ 0x10a0e700
// regs: life eax, this esi, cb on the stack
TextBuffer::TextBuffer(lifetime_e life, long cb)
    : Buffer(0, 0, FeBufferAllocator::GetAllocator(life))
{
    m_life = life;
    unsigned char* p = m_alloc->AllocZeroed(cb);
    unsigned char* oldBase = m_base;
    m_base = p;
    m_cur = p;
    if (p != 0) {
        if (oldBase != p && m_onMove != 0)
            m_onMove(m_ctx, p, p);
        m_cap = cb;
    }
    *m_base = 0;
}

// @ 0x10a0e7a0
// regs: this eax; onMove and ctx are dropped by LTCG (always 0)
Buffer::Buffer(void (__fastcall* onMove)(void*, void*, void*), void* ctx, BufferAllocator* alloc)
{
    m_base = 0;
    m_cur = 0;
    m_cap = 0;
    m_mode = 0;
    m_fGrown = 0;
    m_onMove = 0;
    m_ctx = 0;
    m_alloc = alloc;
    m_align = 0x1000;
}

// @ 0x10a0e7d0
unsigned char* FeBufferAllocator::Alloc(long cb)
{
    return (unsigned char*)HeapManager::ActiveHeaps[m_life].AllocEven((cb + 3) & ~3);
}

// @ 0x10a0e7d0 (ICF with Alloc)
unsigned char* FeBufferAllocator::AllocZeroed(long cb)
{
    return (unsigned char*)HeapManager::ActiveHeaps[m_life].AllocEven((cb + 3) & ~3);
}
