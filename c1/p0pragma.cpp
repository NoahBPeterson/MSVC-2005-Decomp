// p0pragma.obj: #pragma / __pragma parsing (pack, warning, section, optimize, component, ...), the pragma value stacks
// (pack, conform, data_seg, ..., strict_gs_check), the warning-state table (push/pop/set level), the PCH-name helpers
// (hdrstop, /Yu skipping) and a few string helpers. Status: src/c1/p0pragma.md.
#include "c1.h"
#include <locale.h>
#include <mbctype.h>
#include <new>
#include <wchar.h>

#define C1_FILE "p0pragma.c"

/* local declarations: to merge into the shared headers */

// ---------------------------------------------------------------------------------------------------- enums
enum e_token_t {
    T_NONE = 0, T_IDENT = 2, T_STRING = 3, T_COMMA = 0x10, T_PLUS = 0x16, T_MINUS = 0x1a, T_NUMBER = 0x21,
    T_LPAREN = 0x34, T_RPAREN = 0x35, T_DEFAULT = 0x3c, T_FUNCSTRING = 0x89, T_KW_B7 = 0xb7, T_KW_B8 = 0xb8,
    T_EOD = 0xd9, T_SYSINCLUDE = 0xe3, T_ONOFF = 0x127, T_BLANK = 0x1ab
};
enum WarningNumber { WARNING_MAX = 0x7fffffff };           // warning(level, number, ...): the numbers are ints here
enum warn_t { WARN_LEVEL_MAX = 0x7fffffff };               // 0..4 level, 5 once, 13 disable, 14 error [C 0x10a12a5e]
enum PRAGMA_TYPE { PRAGMA_MAX = 0x7fffffff };              // op_pragma's argument: 1, 2, 0xb, 0x20 seen here
enum tagFPMFlag { FPM_MAX = 0x7fffffff };
enum IncludeContext_t { INCCTX_3 = 3 };                    // GetIncludeName's first argument here

// pragma ids (is_pragma's result; the names are the pragma keywords, see p0keys.obj)
enum {
    PRAGMA_check_stack = 0x13d, PRAGMA_pack = 0x13e, PRAGMA_intrinsic = 0x13f, PRAGMA_function = 0x140,
    PRAGMA_alloc_text = 0x141, PRAGMA_same_seg = 0x142, PRAGMA_message = 0x144, PRAGMA_comment = 0x145,
    PRAGMA_segment = 0x146, PRAGMA_optimize = 0x147, PRAGMA_data_seg = 0x148, PRAGMA_code_seg = 0x149,
    PRAGMA_inline_depth = 0x14a, PRAGMA_inline_recursion = 0x14b, PRAGMA_auto_inline = 0x14c,
    PRAGMA_warning = 0x14d, PRAGMA_hdrstop = 0x14e, PRAGMA_init_seg = 0x14f, PRAGMA_vtordisp = 0x150,
    PRAGMA_setlocale = 0x151, PRAGMA_pointers_to_members = 0x152, PRAGMA_include_alias = 0x154,
    PRAGMA_once = 0x155, PRAGMA_component = 0x159, PRAGMA_ident = 0x15a, PRAGMA_bss_seg = 0x15b,
    PRAGMA_const_seg = 0x15c, PRAGMA_section = 0x165, PRAGMA_push_macro = 0x166, PRAGMA_pop_macro = 0x167,
    PRAGMA_runtime_checks = 0x168, PRAGMA_conform = 0x169, PRAGMA_deprecated = 0x16a, PRAGMA_managed = 0x16b,
    PRAGMA_unmanaged = 0x16c, PRAGMA_omp = 0x16d, PRAGMA_fenv_access = 0x16e, PRAGMA_fp_contract = 0x16f,
    PRAGMA_float_control = 0x170, PRAGMA_strict_gs_check = 0x173, PRAGMA_region = 0x174, PRAGMA_endregion = 0x175,
    PRAGMA_P177 = 0x177, PRAGMA_P178 = 0x178, PRAGMA_P179 = 0x179, PRAGMA_P17A = 0x17a, PRAGMA_P17B = 0x17b
};

// ---------------------------------------------------------------------------------------------------- strings, tokens
struct s_string {                                    // a string literal's value [C 0x10a0ff70]
    char const* m_sz;                                // +0x00
    unsigned short m_cb;                             // +0x04 length including the NUL
    unsigned short m_flags;                          // +0x06 bit 0: wide (L"...") [C 0x10a0ff70]
};
union s_lextype {                                    // token values (Token::tmpValueme, 8 bytes)
    int m_int;
    s_string m_str;
};

struct Id_t {                                        // an identifier [C 0x10a10e40]
    int m_unk00;
    char const* m_name;                              // +0x04
    unsigned int m_flags;                            // +0x08 bit 0x200000: browser reference; 0x8000000: deprecated
    void* m_def;                                     // +0x0c macro definition [C 0x10a110a0]
    static void __fastcall markDeprecated(Id_t*);    // 0x10a14a30
};
#define ID_BROWSER_REF 0x200000u
#define ID_DEPRECATED 0x8000000u

class LifetimeStack {                                // Token::tokenLife: the lifetime tokens are allocated in
public:
    struct Node {                                    // 8 bytes
        lifetime_e m_saved;                          // +0x00
        Node* m_next;                                // +0x04
    };
    void Push(lifetime_e life);                      // 0x10a14920
    // the inlined pop (gather_pragma)
    __forceinline void Pop()
    {
        Node* n = m_top;
        m_cur = n->m_saved;
        m_top = n->m_next;
        n->m_next = s_free;
        s_free = n;
    }
    lifetime_e m_cur;                                // +0x00 (10a9c8b0)
    Node* m_top;                                     // +0x04 (10a9c8b4)
    static Node* s_free;                             // 0x10a8a548 free list of nodes
};

class Token : public SAClass<Token, 1> {             // [C 0x10a0ff70]
public:
    int m_type;                                      // +0x00 e_token_t
    int m_unk04;
    union {                                          // +0x08
        Id_t* m_id;                                  // identifier
        int m_num;                                   // number / on-off
        void* m_stream;                              // directive token (HandleDirective)
        s_string m_str;                              // string: +8 sz, +0xc cb/flags
    };
    int m_val10;                                     // +0x10 number token: value; warning token: warning number
    int m_val14;                                     // +0x14 warning token: level
    static LifetimeStack tokenLife;                  // 0x10a9c8b0
    static s_lextype tmpValueme;                     // 0x10a9c8b8
};

Token const* __fastcall AllocToken(e_token_t, lifetime_e, s_lextype const&);              // 0x10a05d90

class TokenStream;
struct StreamNode {                                  // TokenStreamStack's top-of-stack record, 0x14 bytes [C 0x10a101e0]
    TokenStream* m_stream;                           // +0x00
    StreamNode* m_prev;                              // +0x04
    unsigned long m_savedPos;                        // +0x08 the stack's Position before this stream was pushed
    void* m_unk0c;                                   // +0x0c
    void (__fastcall* m_onPop)();                    // +0x10
};
class TokenStream {                                  // 0x40 bytes [C 0x10a13d80]; vtable slots by use
public:
    TokenStream(lifetime_e life, bool f);                                                  // 0x10a05660
    virtual void v0();
    virtual void v1();
    virtual void unget(Token const*);                // +0x08 push a token back
    virtual void put(Token const*);                  // +0x0c append a token
    virtual void v4();
    virtual void v5();
    virtual void v6();
    virtual void rewind();                           // +0x1c
    Token const* captureTokenStream(int stopTokens, unsigned long);                         // 0x10a0eb30
    unsigned long m_pos;                             // +0x04
    int m_pad[10];
    lifetime_e m_life;                               // +0x30
    int m_pad2[3];
};

// TokenStreamStack members live in tokstrm.obj; c1.h's TokenStreamStack only has the Position. These stand-ins are
// the same functions (this in ecx).
Token const* __fastcall TSS_getToken(TokenStreamStack*);                                  // ?getToken@TokenStreamStack 0x10a0f930
void __fastcall TSS_newTOS(TokenStreamStack*, lifetime_e, bool);                          // ?newTOS@TokenStreamStack 0x10a05610
extern TokenStreamStack tokenOutputStack;                                                  // 0x10abb558
#define STK_POS(s) (*(unsigned long*)&(s))                                                 // the Position (+0)
#define STK_TOP(s) (*(StreamNode**)((char*)&(s) + 4))                                      // the stream record (+4)
#define NEXT_TOKEN() TSS_getToken(&tokenInputStack)
#define UNGET(t) STK_TOP(tokenInputStack)->m_stream->unget(t)

// ---------------------------------------------------------------------------------------------------- messages
bool __cdecl warning(int level, WarningNumber, ...);                                      // 0x10a50aa0
#define WARN(level, n, ...) warning(level, (WarningNumber)(n), ##__VA_ARGS__)
#define ERR(n, ...) error((ErrorNumber)(n), ##__VA_ARGS__)
// every fatal_varargs(0x49, "p0pragma.c", line) here is an internal-error assert (0x49, not c1.h's FATAL_ICE)
#define P0_ICE(line) fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, line)
void __fastcall WriteMessage(char const*, FILE*);                                          // 0x10a08bd0
unsigned short const* __fastcall get_message(unsigned int);                                // 0x10a52d30
void __fastcall stoil_SSR_WARNING(unsigned int, warn_t);                                   // 0x10a38690

// ---------------------------------------------------------------------------------------------------- IPM, SBR
struct IncrParseMgr {};                                                                    // opaque; pIPM (0x10aa4ac4)
extern IncrParseMgr* pIPM;
typedef int(__thiscall* IPMQuery)(IncrParseMgr*, int);
#define IPM_SLOT(i) ((IPMQuery)(*(void***)pIPM)[i])
#define IPM_CHECK20(id) IPM_SLOT(8)(pIPM, (id))            // vtable +0x20: "may this pragma be skipped?" asserts
#define IPM_CHECK24(id) IPM_SLOT(9)(pIPM, (id))            // vtable +0x24
#define IPM_CHECK90() ((int(__thiscall*)(IncrParseMgr*))(*(void***)pIPM)[36])(pIPM)   // vtable +0x90

class SBR {                                          // the source browser (pSbr, 0x10a8bdac); slots by use
public:
    virtual void v0();
    virtual void v1();                               // +0x04 around PchUse
    virtual void v2();
    virtual void v3();
    virtual void v4();                               // +0x10
    virtual void v5(int line);                       // +0x14
    virtual void v6();                               // +0x18
};
extern SBR* pSbr;

class BrowserStatus {                                // pTheBrowserStatus (0x10a8c9e4) [C 0x10a14a80]
public:
    void SetOverallStatus(bool on);                  // 0x10a14a80
    void CompilerEnable();                           // 0x10a09320
    void CompilerDisable();                          // 0x10a095b0
    bool m_overall;                                  // +0x00
    bool m_references;                               // +0x01
};

// ---------------------------------------------------------------------------------------------------- pragma stacks
struct PragmaItem {                                  // 12 bytes [C 0x10a13410]
    PragmaItem* m_next;                              // +0x00
    Id_t* m_id;                                      // +0x04 the push identifier
    int m_value;                                     // +0x08
};
struct s_StackOfPragmaItem_t {                       // 4 bytes: the head
    PragmaItem* m_head;
    void PragmaPush(Id_t* id);                       // 0x10a13410
    void PragmaPop(Id_t* id, char const* name);      // 0x10a105e0
};
class Symbol_t;
extern PragmaItem* s_freeItems;                      // 0x10a8a544 free list
extern s_StackOfPragmaItem_t* g_PackStack;           // 0x10a8a51c  pack
extern s_StackOfPragmaItem_t* g_ConformStack;        // 0x10a8a520  conform(forScope)
extern s_StackOfPragmaItem_t* g_CLRKeywordStack;     // 0x10a8a524
extern s_StackOfPragmaItem_t* g_ManagedStack;        // 0x10a8a528
extern s_StackOfPragmaItem_t* g_DataSegStack;        // 0x10a8a52c
extern s_StackOfPragmaItem_t* g_CodeSegStack;        // 0x10a8a530
extern s_StackOfPragmaItem_t* g_BssSegStack;         // 0x10a8a534
extern s_StackOfPragmaItem_t* g_ConstSegStack;       // 0x10a8a538
extern s_StackOfPragmaItem_t* g_FPMControlStack;     // 0x10a8a53c
extern s_StackOfPragmaItem_t* g_StrictGSCheckStack;  // 0x10a8a540
extern Symbol_t* g_AllocTextSegment;                 // 0x10a8a560 (alloc_text's current segment)

// ---------------------------------------------------------------------------------------------------- warnings
struct WarnBlock {                                   // 0x1fc bytes: one nibble per warning number [C 0x10a14b00]
    int m_level;                                     // +0x00 current /W level
    int m_shared;                                    // +0x04 nonzero: copy before writing
    unsigned char m_nibbles[0x1f4];                  // +0x08 warning n at [n >> 1], low nibble when n is even
};
struct WarnUndo {                                    // 8 bytes
    unsigned int m_next;                             // +0x00 next | 1 for a level change record
    unsigned int m_data;                             // +0x04 (old level << 28) | warning number, or the saved /W level
};
class WarningTable_t {                               // pWarningTable (0x10a8ad48) [C 0x10a14b80]
public:
    void PushState();                                // 0x10a14b00
    void PopState();                                 // 0x10a0e0d0
    void SetWarnLevel(WarningNumber n, warn_t level);   // 0x10a14b80
    WarnBlock* m_cur;                                // +0x00
    WarnUndo* m_undo;                                // +0x04
    int m_unk08, m_unk0c;
    int m_suppress;                                  // +0x10 0, 1 (suppress seen), 2
};
extern WarningTable_t* pWarningTable;                // 0x10a8ad48
extern WarnUndo* g_freeUndo;                         // 0x10a8ad4c
extern unsigned int g_minWarn;                       // 0x10a8af84
extern unsigned int g_maxWarn;                       // 0x10a8af88

// ---------------------------------------------------------------------------------------------------- symbols, segments
class Symbol_t {                                     // a segment symbol: the fields p0pragma touches
public:
    unsigned char m_unk00[0x14];
    unsigned long m_pos;                             // +0x14 Position of the #pragma that created it [C 0x10a126ba]
    unsigned char m_unk18[0x10];
    unsigned char m_kind;                            // +0x28 [C 0x10a12696]
    unsigned char m_unk29[7];
    unsigned long m_attrs;                           // +0x30 section attributes [C 0x10a12693]
};
class SymbolTableManager_t {
public:
    Symbol_t* GetSegment(Id_t*) const;               // 0x10a56f90
    e_token_t m_lang0;                               // +0x00
    e_token_t m_lang1;                               // +0x04 [C 0x10a12d..: unmanaged/managed pragmas compare them]
};
extern SymbolTableManager_t* g_SymTab;               // 0x10a8a5e0
Symbol_t* __fastcall NewSegment(Id_t* name, Id_t* cls, unsigned char kind, unsigned long attrs);   // 0x10a34c50
Symbol_t* __fastcall CheckNewSegmentAgainstExistingSegment(Id_t* cls, unsigned char kind, Symbol_t* seg,
                                                           unsigned long attrs);                    // 0x10a34b00
void __fastcall same_segment(Id_t*);                                                       // 0x10a34e20
void __fastcall intrinsic(Id_t*);                                                          // 0x10a2c0f0
void __fastcall function(Id_t*);                                                           // 0x10a2c1a0
extern Id_t* g_DefaultSegClass;                      // 0x10a8ae88
extern Id_t* g_BadSegName;                           // 0x10a8ae94 (the name that gets "section/segment name reserved" warnings)

Id_t* __fastcall GetIdForString(char const*);                                              // 0x10a06de0
s_string* __fastcall get_FUNCSTRING(Id_t*);                                                // 0x10a17490
void __fastcall str_concat(s_string*, s_string const*);                                    // 0x10a17cf0
void __fastcall op_pragma(int);                                                            // 0x10a3d2a0
int __fastcall is_pragma(char*);                                                           // 0x10a0ae30
Token const* __fastcall ParsePragmaOmp();                                                  // 0x10a5c9f0
unsigned long __fastcall PstatGetStatus();                                                 // 0x10a53600
void __fastcall PstatSetFlags(unsigned long);                                              // 0x10a536b0
void __fastcall PchUse();                                                                  // 0x10a4d690
bool __fastcall fStrCleanCmp(unsigned char*, unsigned char*);                              // 0x10a16e60
e_token_t __fastcall next_control();                                                       // 0x10a16910
void __fastcall skip_cnew();                                                               // 0x10a16c90
void __fastcall define(bool);                                                              // 0x10a0b330
unsigned char* __fastcall SystemInclude(bool);                                             // 0x10a14d10
unsigned char* __fastcall GetIncludeName(IncludeContext_t, bool*);                         // 0x10a14f30
unsigned char* __fastcall TrimSpaces(unsigned char*, unsigned char*);                      // 0x10a16e10
char* __fastcall pstrdup(char*, lifetime_e);                                               // 0x10a50320
// the optimize / runtime_checks letter tables (0x10a7cbd0, 0x10a7cbf8): {key, value, flag}
struct PragmaFlagEntry {
    char m_key;                                      // 0 ends the table
    char m_val;
    bool* m_flag;                                    // +0x04
};
extern PragmaFlagEntry g_OptimizeFlags[];            // 0x10a7cbd0 g s t y
extern PragmaFlagEntry g_RuntimeCheckFlags[];        // 0x10a7cbf8 c s u

class PositionGenerator_t {
public:
    class PositionMap_t {
    public:
        struct PositionMapItem_t {
            unsigned long m_pos;                     // +0x00
            unsigned long m_unk04;
            unsigned char* m_file;                   // +0x08 the file record: byte +0xf is "#pragma once seen"
        };
        PositionMapItem_t* findPosition(unsigned long) const;                              // 0x10a0e9d0
        unsigned char m_unk00[0xc];
        PositionMapItem_t m_last;                    // +0x0c the last lookup (0x10a8b2c4)
    };
};
extern PositionGenerator_t::PositionMap_t g_PositionMap;   // 0x10a8b2b8

// lists (forced includes / assemblies)
template<class T> struct s_list {
    unsigned short m_count;                          // +0x00
    unsigned short m_unk02[3];
    T* m_items;                                      // +0x08
};
template<class T> struct s_listIter {
    s_list<T>* m_list;                               // +0x00
    unsigned short m_idx;                            // +0x04 one past the current item
};
template<class T> void __fastcall ListRemoveItem(s_list<T>*, s_listIter<T>*);              // 0x10a148b0
extern s_list<void*>* listForcedAssemblies;          // 0x10ab5f08
extern s_list<void*>* listForcedIncludes;            // 0x10ab5f10

// include aliases
struct IncludeAlias_t {                              // 0x10 bytes [C 0x10a13930]
    IncludeAlias_t* m_next;                          // +0x00
    unsigned char* m_from;                           // +0x04
    unsigned char* m_to;                             // +0x08
    bool m_fromSys;                                  // +0x0c <...> form
    bool m_toSys;                                    // +0x0d
};
struct s_StringSubstitution_t {
    IncludeAlias_t* m_head;
    unsigned char* GetString(unsigned char* name, bool& fSys);                              // 0x10a138e0
};
extern IncludeAlias_t** g_IncludeAliases;            // 0x10a8a54c (&head)

// saved macros (push_macro / pop_macro)
class SavedMacro_t {                                 // 0x14 bytes [C 0x10a110a0]
public:
    Id_t* m_id;                                      // +0x00
    void* m_def;                                     // +0x04 the macro's definition when pushed
    SavedMacro_t* m_next;                            // +0x08
    SavedMacro_t* m_prev;                            // +0x0c
    bool m_live;                                     // +0x10
};
class SavedMacroList_t {
public:
    void Remove(SavedMacro_t*);                      // 0x10a14a40
    SavedMacro_t* m_head;
};
extern SavedMacroList_t* g_SavedMacros;              // 0x10a8ad50

class SaveAndRestoreMultibyteCodePage_t {
public:
    SaveAndRestoreMultibyteCodePage_t(int);          // 0x10a14900
    int m_cp;
};

// the ParsePragma helper class (private statics; friends are the pragma handlers)
class ParsePragma {
    LTCG_ROOTS;
    friend void __fastcall ParsePragmaPushPop(int);
    friend void __fastcall ParseComponentBrowser();
    friend void __fastcall ParseComponentMinimalRebuild();
    friend void __fastcall ParseComponentMinimalTypeInfo();
    friend void __fastcall HandlePragmaFloatControl();
    friend void __fastcall HandlePragmaManaged();
    friend bool __fastcall HandlePragmaStrictGSCheck();
    friend Token const* __fastcall ParsePragmaDirective();
    friend Token const* __fastcall HandleDirective(Token const*);
    friend bool __fastcall DoPushPopMacro(int);
    friend void __fastcall DoIncludeAlias();
    friend Token const* __fastcall gather_pragma();
    friend void __fastcall PchScanFname(unsigned char**);
    friend void __fastcall p0name_list(void (__fastcall*)(Id_t*));
    friend void __fastcall SkipToPchUse(unsigned char*, bool);
private:
    static Token const* __fastcall checkAnyToken(e_token_t);                               // 0x10a0fe20
    static Token const* __fastcall checkOnOffToken();                                      // 0x10a0fe90
    static Token const* __fastcall checkStringToken();                                     // 0x10a0ff70
public:
    static Token const* __fastcall CheckParenedToken(e_token_t);                           // 0x10a100f0
    static Token const* __fastcall CheckParenedOptionalToken(e_token_t);                   // 0x10a10130
    static bool __fastcall CheckEndOfPragma();                                             // 0x10a101b0
};

// functions of this module that others call
Token const* __fastcall HandleDirective(Token const*);
void __fastcall p0name_list(void (__fastcall*)(Id_t*));
void __fastcall setUserWarningLevel(WarningNumber, warn_t);
void __fastcall PopWarningState();
int __fastcall CheckValidPackSize(int);
unsigned char __fastcall CheckStandardSections(unsigned char*);
void __fastcall ParsePragmaPushPop(int);
void __fastcall SetBrowserReference(Id_t*);
void __fastcall ParseComponentBrowser();
void __fastcall ParseComponentMinimalRebuild();
void __fastcall ParseComponentMinimalTypeInfo();
void __fastcall FlushToEndOfDirectiveToken(Token const*);
void __fastcall DoPragmaOnce();
bool __fastcall DoPushPopMacro(int);
int __fastcall GetCurrentFPM();
bool __fastcall IsFPMValid(tagFPMFlag);
void __fastcall HandlePragmaFloatControl();
void __fastcall HandlePragmaManaged();
bool __fastcall HandlePragmaStrictGSCheck();
Token const* __fastcall ParsePragmaDirective();
void __fastcall InitPackSize();
void __fastcall InitConformStack();
void __fastcall InitCLRKeywordStack();
void __fastcall InitManagedStack();
void __fastcall InitFPMControlStack();
void __fastcall InitStrictGSCheckStack();
void __fastcall DoIncludeAlias();
Token const* __fastcall prep_pragma(bool);
Token const* __fastcall gather_l_pragma();
Token const* __fastcall gather_pragma();
void __fastcall SkipToPchUse(unsigned char*, bool);
char* __fastcall szDerivePchName(unsigned char*);
void __fastcall PchCreateFname(unsigned char*);
void __fastcall PchScanFname(unsigned char**);
char* __fastcall UTF8ToANSI(char const*, lifetime_e);
char* __fastcall WToANSI(unsigned short const*, lifetime_e);

// ---------------------------------------------------------------------------------------------------- data (0x10a8...)
extern bool g_CheckStack;                            // 0x10a8b32e  /Ge / check_stack state
extern bool g_CheckStackDefault;                     // 0x10a8b306
extern bool g_FpStrict;                              // 0x10a8af9c  float_control(except) / fenv state
extern bool g_FpPrecise;                             // 0x10a8af9d  float_control(precise)
extern bool g_FenvAccess;                            // 0x10a8b333
extern bool g_FpContract;                            // 0x10a8b334
extern bool g_Clr;                                   // 0x10a8b323  /clr
extern bool g_Omp;                                   // 0x10a8b321
extern unsigned char g_ForScope;                     // 0x10a8b2ed  /Zc:forScope
extern unsigned char g_ClrKeywords;                  // 0x10a8b325
extern int g_PackDefault;                            // 0x10a8bca4  /Zp (-1: 8)
extern unsigned char g_InFunctionScopeWarn;          // 0x10a8bc84
extern unsigned int g_ScanFlags;                     // 0x10a8af8c
extern unsigned int g_ScanFlags2;                    // 0x10a8af90
extern unsigned int g_ScanFlags3;                    // 0x10a8af94
extern Token const* g_NullToken;                     // 0x10a8a880
extern Token const* g_PchToken;                      // 0x10a8a894
extern Token const* g_Token8A0;                      // 0x10a8a8a0
extern Token const* g_EndToken;                      // 0x10a8a9cc (the token gather_l_pragma terminates a capture with)
extern unsigned long g_Pos10a8b2b4;                  // 0x10a8b2b4
extern unsigned long g_PosCache;                     // 0x10a8b2c4 (== g_PositionMap.m_last.m_pos)

// data of other modules this one touches (VA, mangled name in comments; c1.h already has PchPFile, Ftop, Current_char)
enum PchXState_t { PCHX_STATE_1 = 1 };
extern int Comment_type;                             // 0x10a8bddc
extern unsigned char* Comment_string;                // 0x10a8bde0
extern unsigned char* Optimize_string;               // 0x10aa9d5c
extern int Optimize_state;                           // 0x10ab5ebc
extern unsigned char BlockScope;                     // 0x10aa54e2
extern short InlineDepth;                            // 0x10a8bd08
extern short InlineRecursion;                        // 0x10a8bd0c
extern bool PragmaAutoInline;                        // 0x10a8bcf9
extern bool AutoInline;                              // 0x10a8bcfa
extern int Fdepth;                                   // 0x10a8be00
extern bool Prep;                                    // 0x10a8bcdd
extern bool PchCreateFlag;                           // 0x10a8bcba
extern bool PchFileCreated;                          // 0x10a8bcbb
extern unsigned char* PchCFile;                      // 0x10a8bcb4
extern unsigned char* PchFinalFileName;              // 0x10a8bcc8
extern PchXState_t PchXState;                        // 0x10ab66f0
extern short PchHdrCount;                            // 0x10a8a384
extern unsigned long PstatInitState;                 // 0x10ab78d4
extern char* SourceBrowserNam;                       // 0x10ab5eb0
extern Symbol_t* Current_function;                   // 0x10ab5f40
extern bool Out_funcdef;                             // 0x10ab1de3
extern char* Input_file;                             // 0x10ab5ef0
extern bool Cmd_enable_pound_ident;                  // 0x10aa9d17
extern bool Cmd_ignorePragmaWarningError;            // 0x10ab5f6f
extern bool fReusePersistPch;                        // 0x10ab5f6c
extern int Codepage;                                 // 0x10aa4acc
extern int StunDepth;                                // 0x10a8bd98
extern BrowserStatus* pTheBrowserStatus;             // 0x10a8c9e4
extern FILE* I_Eoutput;                              // 0x10ab5f60
extern lifetime_e currentTreeLife;                   // 0x10a8a300
extern char const** Tokstrings_text;                 // 0x10a8c320
extern unsigned int const* const Tokstrings_size;    // 0x10a77058
extern Token const* __fastcall TSS_peekToken(TokenStreamStack*);                           // ?peekToken@TokenStreamStack 0x10a0fb30

// ----------------------------------------------------------------------------------------------------------------
// end of local declarations
// ----------------------------------------------------------------------------------------------------------------

// data defined here (bss, 0x10a8a51c..0x10a8a560; names ours)
s_StackOfPragmaItem_t* g_PackStack;
s_StackOfPragmaItem_t* g_ConformStack;
s_StackOfPragmaItem_t* g_CLRKeywordStack;
s_StackOfPragmaItem_t* g_ManagedStack;
s_StackOfPragmaItem_t* g_DataSegStack;
s_StackOfPragmaItem_t* g_CodeSegStack;
s_StackOfPragmaItem_t* g_BssSegStack;
s_StackOfPragmaItem_t* g_ConstSegStack;
s_StackOfPragmaItem_t* g_FPMControlStack;
s_StackOfPragmaItem_t* g_StrictGSCheckStack;
PragmaItem* s_freeItems;
LifetimeStack::Node* LifetimeStack::s_free;
Symbol_t* g_AllocTextSegment;

#define STREQ(a, b) (strcmp((a), (b)) == 0)
#define IDENT_NAME(t) ((t)->m_id->m_name)

// @ 0x10a0fe20
// regs: expected token in edi
Token const* __fastcall ParsePragma::checkAnyToken(e_token_t expected)
{
    Token const* t = NEXT_TOKEN();
    while (t->m_type == T_BLANK)
        t = NEXT_TOKEN();
    if (t->m_type == expected)
        return t;
    int n;
    if (t->m_type == T_FUNCSTRING) {
        if (expected == T_STRING)
            return t;
        n = 0x51;
    } else if (t->m_type == T_IDENT) {
        n = 0x53;
    } else {
        n = 0x51;
    }
    WARN(1, n);
    FlushToEndOfDirectiveToken(t);
    return 0;
}

// @ 0x10a0fe90
Token const* __fastcall ParsePragma::checkOnOffToken()
{
    Token const* t = NEXT_TOKEN();
    while (t->m_type == T_BLANK)
        t = NEXT_TOKEN();
    if (t->m_type != T_IDENT) {
        WARN(1, 0x51, T_IDENT, t->m_type);
        FlushToEndOfDirectiveToken(t);
        return 0;
    }
    if (STREQ(IDENT_NAME(t), "on")) {
        Token::tmpValueme.m_int = 1;
        Token* r = new (Token::tokenLife.m_cur) Token;
        r->m_type = T_ONOFF;
        r->m_num = Token::tmpValueme.m_int;
        return r;
    }
    if (STREQ(IDENT_NAME(t), "off")) {
        Token::tmpValueme.m_int = 0;
        return AllocToken(T_ONOFF, Token::tokenLife.m_cur, Token::tmpValueme);
    }
    WARN(1, 0x55);
    return 0;
}

// @ 0x10a0ff70
// regs: none
Token const* __fastcall ParsePragma::checkStringToken()
{
    s_string acc = { "", 1 };                       // adjacent literals are concatenated
    Token const* t = NEXT_TOKEN();
    while (t->m_type == T_BLANK)
        t = NEXT_TOKEN();
    if (t->m_type != T_STRING && t->m_type != T_FUNCSTRING) {
        int n = 0x51;
        int v = t->m_type;
        if (t->m_type == T_IDENT) {
            v = (int)t->m_id;
            n = 0x53;
        }
        WARN(1, n, T_STRING, v);
        FlushToEndOfDirectiveToken(t);
        return 0;
    }
    while (t->m_type == T_STRING || t->m_type == T_FUNCSTRING) {
        s_string piece;
        if (t->m_type == T_FUNCSTRING) {
            if (Current_function) {
                s_string* fs = get_FUNCSTRING(t->m_id);
                piece = *fs;
            } else {
                piece.m_sz = "";
                piece.m_cb = 1;
                piece.m_flags = 0;
            }
        } else {
            piece = t->m_str;
        }
        if (piece.m_flags & 1) {
            ERR(0x7d2);
            piece.m_flags &= ~1;
        }
        str_concat(&acc, &piece);
        t = NEXT_TOKEN();
    }
    UNGET(t);
    Token::tmpValueme.m_str = acc;
    Token* r = new (Token::tokenLife.m_cur) Token;
    r->m_type = T_STRING;
    r->m_str = Token::tmpValueme.m_str;
    return r;
}

// @ 0x10a100f0
Token const* __fastcall ParsePragma::CheckParenedToken(e_token_t)
{
    if (checkAnyToken(T_LPAREN)) {
        Token const* t = checkStringToken();
        if (t) {
            Token const* c = checkAnyToken(T_RPAREN);
            return c ? t : 0;
        }
    }
    return 0;
}

// @ 0x10a10130
// regs: the pragma id (to pick the value kind) in eax
Token const* __fastcall ParsePragma::CheckParenedOptionalToken(e_token_t kind)
{
    if (checkAnyToken(T_LPAREN)) {
        Token const* t = NEXT_TOKEN();
        if (t->m_type != T_RPAREN) {
            UNGET(t);
            Token const* v;
            if (kind == T_ONOFF)
                v = checkOnOffToken();
            else if (kind == T_STRING)
                v = checkStringToken();
            else
                v = checkAnyToken(T_NUMBER);
            if (v) {
                Token const* c = checkAnyToken(T_RPAREN);
                return c ? v : 0;
            }
        }
    }
    return 0;
}

// @ 0x10a101b0
bool __fastcall ParsePragma::CheckEndOfPragma()
{
    Token const* t = checkAnyToken(T_EOD);
    if (!t) {
        NEXT_TOKEN();
        return false;
    }
    return true;
}

// @ 0x10a101e0
// regs: tok in eax
Token const* __fastcall HandleDirective(Token const* tok)
{
    TokenStream* stream = (TokenStream*)tok->m_stream;
    stream->rewind();
    StreamNode* n = new (stream->m_life) StreamNode;
    if (n) {
        n->m_stream = stream;
        n->m_prev = STK_TOP(tokenInputStack);
        n->m_savedPos = STK_POS(tokenInputStack);
        n->m_unk0c = 0;
        n->m_onPop = 0;
    }
    STK_TOP(tokenInputStack) = n;
    STK_POS(tokenInputStack) = stream->m_pos;
    Token const* r = ParsePragmaDirective();
    if (!ParsePragma::checkAnyToken(T_EOD))
        NEXT_TOKEN();
    StreamNode* top = STK_TOP(tokenInputStack);
    if (top) {
        STK_POS(tokenInputStack) = top->m_savedPos;
        STK_TOP(tokenInputStack) = top->m_prev;
        if (top->m_onPop)
            top->m_onPop();
    }
    return r;
}

// @ 0x10a102a0
// regs: f in esi
void __fastcall p0name_list(void (__fastcall* f)(Id_t*))
{
    Token const* t;
    do {
        t = NEXT_TOKEN();
        Id_t* id;
        if (t->m_type == T_IDENT) {
            id = t->m_id;
        } else if (t->m_type == T_STRING) {
            UNGET(t);
            Token const* st = ParsePragma::checkStringToken();
            id = GetIdForString(st->m_str.m_sz);
        } else {
            UNGET(t);
            return;
        }
        if (f)
            f(id);
        t = NEXT_TOKEN();
    } while (t->m_type == T_COMMA);
    UNGET(t);
}

// @ 0x10a10310
// regs: n in eax, level on the stack
void __fastcall setUserWarningLevel(WarningNumber num, warn_t level)
{
    unsigned int n = (unsigned int)num;
    unsigned int w = n;
    if (n > 4000)
        w = n - 4000;
    if (w - 1 > 998) {
        if ((n < 6001 || n > 7999) && (n < 20001 || n > 39999)) {
            WARN(1, 0x268);
            return;
        }
        if ((int)level < 1)
            return;
        if ((int)level > 4)
            return;
        WARN(1, 0x25e);
        return;
    }
    unsigned int cls = pWarningTable->m_cur->m_nibbles[0x135] >> 4;          // warning 0x26b's state
    bool check = false;
    unsigned int thr = 3;
    switch (cls) {
    case 0:
    case 5:
        break;
    case 1: case 2: case 3: case 4:
        thr = cls;
        break;
    case 13:
        goto set;
    case 14:
        check = true;
        break;
    }
    if (check || (thr != 0 && !((unsigned int)pWarningTable->m_cur->m_level < thr))) {
        unsigned short const* msg = get_message(w + 4000);
        if (wcscmp((wchar_t const*)msg, L"") == 0)
            WARN(3, 0x26b, w + 4000);
    }
set:
    pWarningTable->SetWarnLevel((WarningNumber)w, level);
    if (w == 0x312 || w == 0x2e6 || w == 0x2e7 || w == 0x2e8 || w == 0x3c1)
        stoil_SSR_WARNING(w, level);
}

#define NIB_LO(blk, off) ((blk)->m_nibbles[(off) - 8] & 0xf)
#define NIB_HI(blk, off) ((blk)->m_nibbles[(off) - 8] >> 4)

// @ 0x10a10480
void __fastcall PopWarningState()
{
    WarnBlock* b = pWarningTable->m_cur;
    unsigned int a0 = NIB_LO(b, 0x191), a1 = NIB_HI(b, 0x1e8), a2 = NIB_LO(b, 0x17b), a3 = NIB_HI(b, 0x17b),
                 a4 = NIB_LO(b, 0x17c);
    pWarningTable->PopState();
    b = pWarningTable->m_cur;
    unsigned int b0 = NIB_LO(b, 0x191), b1 = NIB_HI(b, 0x1e8), b2 = NIB_LO(b, 0x17b), b3 = NIB_HI(b, 0x17b),
                 b4 = NIB_LO(b, 0x17c);
    if (a0 != b0)
        stoil_SSR_WARNING(0x312, (warn_t)b0);
    if (a1 != b1)
        stoil_SSR_WARNING(0x3c1, (warn_t)b1);
    if (a2 != b2)
        stoil_SSR_WARNING(0x2e6, (warn_t)b2);
    if (a3 != b3)
        stoil_SSR_WARNING(0x2e7, (warn_t)b3);
    if (a4 != b4)
        stoil_SSR_WARNING(0x2e7, (warn_t)b4);          // the original passes 0x2e7 here too
}

// @ 0x10a10590
// regs: n in eax
int __fastcall CheckValidPackSize(int n)
{
    switch (n) {
    case 1: case 2: case 4: case 8: case 16:
        break;
    default:
        WARN(1, 0x56);
        n = g_PackStack->m_head->m_value;
    }
    return n;
}

// @ 0x10a105e0
// regs: this edi, id eax, name ecx
void s_StackOfPragmaItem_t::PragmaPop(Id_t* id, char const* name)
{
    PragmaItem* it = m_head;
    if (it->m_next->m_next == 0) {
        WARN(3, 0xa1, name);
        return;
    }
    Id_t* top = it->m_id;
    for (;;) {
        if (top == id) {
            m_head = it->m_next;
            it->m_next = s_freeItems;
            s_freeItems = it;
            return;
        }
        if (id == 0)
            break;
        it = it->m_next;
        if (it->m_next == 0) {
            WARN(1, 0xa0, name);
            return;
        }
        top = it->m_id;
    }
    WARN(3, 0x9f, name, it->m_id);
    m_head = it->m_next;
    it->m_next = s_freeItems;
    s_freeItems = it;
}

// @ 0x10a10660
// regs: name in edx
unsigned char __fastcall CheckStandardSections(unsigned char* name)
{
    if (STREQ((char*)name, ".data"))
        return 1;
    if (STREQ((char*)name, ".bss"))
        return 3;
    if (STREQ((char*)name, ".text"))
        return 0;
    if (STREQ((char*)name, ".const") || STREQ((char*)name, ".rdata"))
        return 4;
    return 8;
}

// @ 0x10a106e0
// pragma pack / conform / data_seg / code_seg / bss_seg / const_seg with push, pop, show forms
void __fastcall ParsePragmaPushPop(int id)
{
    int op = 0;                                      // 1 push, 2 pop, 3 show
    Token const* val = 0;                            // the value token
    Token const* ident = 0;                          // the push/pop identifier token
    Id_t* idPush = 0;
    s_StackOfPragmaItem_t* stk;
    int kind;                                        // 0 number, 1 on/off, 2 string
    char const* name;
    bool canShow = false;
    bool empty = false;
    unsigned char segKind = 8;
    switch (id) {
    case PRAGMA_pack:
        stk = g_PackStack; kind = 0; canShow = true; name = "pack";
        break;
    case PRAGMA_data_seg:
        stk = g_DataSegStack; kind = 2; segKind = 1; name = "data_seg";
        break;
    case PRAGMA_code_seg:
        stk = g_CodeSegStack; kind = 2; segKind = 0; name = "code_seg";
        break;
    case PRAGMA_bss_seg:
        stk = g_BssSegStack; kind = 2; segKind = 3; name = "bss_seg";
        break;
    case PRAGMA_const_seg:
        stk = g_ConstSegStack; kind = 2; segKind = 4; name = "const_seg";
        break;
    case PRAGMA_conform:
        stk = g_ConformStack; kind = 1; canShow = true; name = "conform";
        break;
    default:                                         // 0x170 in the original's table
        stk = g_FPMControlStack; kind = 0; canShow = true; name = "float_control";
        break;
    }
    if (!ParsePragma::checkAnyToken(T_LPAREN))
        return;
    Token const* t;
    if (id == PRAGMA_conform) {
        t = ParsePragma::checkAnyToken(T_IDENT);
        if (!t)
            return;
        if (!STREQ(IDENT_NAME(t), "forScope")) {
            UNGET(t);
            ParsePragma::checkAnyToken(T_IDENT);
            return;
        }
        t = NEXT_TOKEN();
        if (t->m_type != T_COMMA) {
            if (t->m_type == T_RPAREN) {
                g_ConformStack->m_head->m_value = g_ForScope;
                return;
            }
            UNGET(t);
            ParsePragma::checkAnyToken(T_IDENT);
            return;
        }
    }
    t = NEXT_TOKEN();
    switch (t->m_type) {
    case T_RPAREN:
        empty = true;
        goto finish;
    case T_IDENT: {
        char const* s = IDENT_NAME(t);
        if (STREQ(s, "push")) {
            op = 1;
        } else if (STREQ(s, "pop")) {
            op = 2;
        } else {
            if (canShow && STREQ(s, "show")) {
                op = 3;
                goto after_op;
            }
            if (kind != 1) {
                WARN(1, 0x4f, t->m_type);
                return;
            }
            UNGET(t);
            val = ParsePragma::checkOnOffToken();
            if (!val) {
                WARN(1, 0x4f, t->m_type);
                return;
            }
        }
    after_op:
        t = NEXT_TOKEN();
        if (t->m_type != T_RPAREN) {
            UNGET(t);
            if (!ParsePragma::checkAnyToken(T_COMMA))
                return;
            t = NEXT_TOKEN();
            if (t->m_type == T_IDENT) {
                ident = t;
                t = NEXT_TOKEN();
                if (t->m_type != T_RPAREN) {
                    UNGET(t);
                    if (!ParsePragma::checkAnyToken(T_COMMA))
                        return;
                    t = NEXT_TOKEN();
                    if (t->m_type != T_IDENT)
                        goto bad_token_after;
                    if (kind != 1)
                        goto bad_token;
                    UNGET(t);
                    val = ParsePragma::checkOnOffToken();
                    ParsePragma::checkAnyToken(T_RPAREN);
                }
                goto do_op;
            }
            if (t->m_type == T_STRING)
                goto string_value;
            if (t->m_type == T_NUMBER)
                goto number_value;
            goto bad_token;
        }
        goto do_op;
    }
    case T_STRING:
    string_value:
        if (kind != 2) {
            WARN(1, 0x4f, t->m_type);
            return;
        }
        UNGET(t);
        val = ParsePragma::checkStringToken();
        if (*val->m_str.m_sz == '\0') {
            WARN(1, 0x26a);
            FlushToEndOfDirectiveToken(val);
            return;
        }
        t = NEXT_TOKEN();
        if (t->m_type != T_RPAREN) {
            UNGET(t);
            if (!ParsePragma::checkAnyToken(T_COMMA))
                return;
            Token const* s2 = ParsePragma::checkStringToken();
            if (!s2)
                return;
            ident = s2;
            if (*s2->m_str.m_sz == '\0') {
                WARN(1, 0x26a);
                FlushToEndOfDirectiveToken(s2);
                return;
            }
            break;
        }
        goto do_op;
    case T_NUMBER:
    number_value:
        val = t;
        if (kind != 0) {
            WARN(1, 0x4f, t->m_type);
            return;
        }
        break;
    default:
    bad_token:
        UNGET(t);
        ParsePragma::checkAnyToken(T_IDENT);
        return;
    bad_token_after:
        UNGET(t);
        ParsePragma::checkAnyToken(T_IDENT);
        return;
    }
    if (!ParsePragma::checkAnyToken(T_RPAREN))
        return;
do_op:
    if (op == 1)
        stk->PragmaPush(idPush);
    else if (op == 2)
        stk->PragmaPop(idPush, name);
finish:
    switch (id) {
    case PRAGMA_pack:
    case PRAGMA_conform: {
        if (op == 3) {
            if (id != PRAGMA_pack) {
                WARN(1, 0x32b, g_ConformStack->m_head->m_value ? "true" : "false");
                return;
            }
            WARN(1, 0x32a, g_PackStack->m_head->m_value);
            return;
        }
        unsigned int v;
        if (val) {
            v = (kind == 1) ? val->m_num : (unsigned int)val->m_val10;
        } else if (op == 1) {
            v = stk->m_head->m_next->m_value;
        } else if (op == 2) {
            v = stk->m_head->m_value;
        } else if (id == PRAGMA_pack) {
            if (empty) {
                v = g_PackDefault;
                if (g_PackDefault == -1)
                    v = 8;
            } else {
                v = 0;
            }
        } else {
            v = g_ForScope;
        }
        if (id == PRAGMA_pack) {
            PragmaItem* it = g_PackStack->m_head;
            it->m_value = CheckValidPackSize(v);
            return;
        }
        if (id == PRAGMA_conform) {
            g_ConformStack->m_head->m_value = v;
            return;
        }
        break;
    }
    case PRAGMA_data_seg:
    case PRAGMA_bss_seg:
    case PRAGMA_const_seg:
        if (BlockScope) {
            if (g_InFunctionScopeWarn)
                ERR(0x903, name);
            else
                WARN(1, 0xb1, name);
        }
        // fall through
    case PRAGMA_code_seg: {
        IPM_CHECK20(id);
        if (val) {
            Id_t* seg = GetIdForString(val->m_str.m_sz);
            Id_t* cls = g_DefaultSegClass;
            if (ident)
                cls = GetIdForString(ident->m_str.m_sz);
            if (g_BadSegName == seg)
                WARN(1, 0x293, name, g_BadSegName);
            Symbol_t* sym = NewSegment(seg, cls, segKind, 0);
            stk->m_head->m_value = (int)sym;
            return;
        }
        if (op == 1) {
            stk->m_head->m_value = stk->m_head->m_next->m_value;
            return;
        }
        if (op != 2)
            stk->m_head->m_value = 0;
        break;
    }
    }
}

// @ 0x10a10e40
void __fastcall SetBrowserReference(Id_t* id)
{
    if (pTheBrowserStatus->m_references)
        id->m_flags &= ~ID_BROWSER_REF;
    else
        id->m_flags |= ID_BROWSER_REF;
}

// @ 0x10a10e60
// component(browser, on|off [, references [, name, ...]])
void __fastcall ParseComponentBrowser()
{
    Token const* t = NEXT_TOKEN();
    if (t->m_type == T_COMMA) {
        Token const* v = ParsePragma::checkOnOffToken();
        if (!v)
            return;
        bool on = v->m_num & 1;
        t = NEXT_TOKEN();
        if (t->m_type == T_COMMA) {
            Token const* r = ParsePragma::checkAnyToken(T_IDENT);
            if (!r)
                return;
            char const* s = IDENT_NAME(r);
            if (!STREQ(s, "references")) {
                UNGET(r);
                ParsePragma::checkAnyToken(T_IDENT);
                WARN(1, 0xb0, s);
                FlushToEndOfDirectiveToken(r);
                return;
            }
            t = NEXT_TOKEN();
            if (t->m_type == T_COMMA) {
                pTheBrowserStatus->m_references = on;
                p0name_list(SetBrowserReference);
                ParsePragma::checkAnyToken(T_RPAREN);
                return;
            }
            if (t->m_type == T_RPAREN) {
                if (on)
                    g_ScanFlags2 &= ~0x8000u;
                else
                    g_ScanFlags2 |= 0x8000u;
                return;
            }
        } else if (t->m_type == T_RPAREN) {
            pTheBrowserStatus->SetOverallStatus(on);
            return;
        }
        UNGET(t);
        ParsePragma::checkAnyToken(T_RPAREN);
    } else if (t->m_type != T_RPAREN) {
        UNGET(t);
        ParsePragma::checkAnyToken(T_COMMA);
    }
}

// @ 0x10a10fc0
void __fastcall ParseComponentMinimalRebuild()
{
    Token const* t = NEXT_TOKEN();
    if (t->m_type == T_COMMA) {
        if (ParsePragma::checkOnOffToken())
            ParsePragma::checkAnyToken(T_RPAREN);
    } else if (t->m_type != T_RPAREN) {
        UNGET(t);
        ParsePragma::checkAnyToken(T_COMMA);
    }
}

// @ 0x10a10fc0 (ICF alias of ParseComponentMinimalRebuild)
void __fastcall ParseComponentMinimalTypeInfo()
{
    Token const* t = NEXT_TOKEN();
    if (t->m_type == T_COMMA) {
        if (ParsePragma::checkOnOffToken())
            ParsePragma::checkAnyToken(T_RPAREN);
    } else if (t->m_type != T_RPAREN) {
        UNGET(t);
        ParsePragma::checkAnyToken(T_COMMA);
    }
}

// @ 0x10a11010
// regs: t in eax
void __fastcall FlushToEndOfDirectiveToken(Token const* t)
{
    while (t->m_type != T_EOD)
        t = NEXT_TOKEN();
    UNGET(t);
}

// @ 0x10a11050
void __fastcall DoPragmaOnce()
{
    if (Fdepth != 0 && *(int*)Ftop != -2) {
        unsigned long pos = STK_POS(tokenInputStack);
        PositionGenerator_t::PositionMap_t::PositionMapItem_t* item;
        if (g_PositionMap.m_last.m_pos == pos)
            item = &g_PositionMap.m_last;
        else
            item = g_PositionMap.findPosition(pos);
        item->m_file[0xf] = 1;
    }
}

// @ 0x10a110a0
bool __fastcall DoPushPopMacro(int id)
{
    if (!IPM_CHECK20(id))
        P0_ICE(0x5fa);
    Token const* t = ParsePragma::checkAnyToken(T_LPAREN);
    if (t && (t = ParsePragma::checkStringToken()) != 0) {
        char const* s = t->m_str.m_sz;
        if (ParsePragma::checkAnyToken(T_RPAREN)) {
            Id_t* mid;
            if (s && *s && (mid = GetIdForString(s)) != 0) {
                if (id == PRAGMA_push_macro) {
                    SavedMacro_t* m = new (LIFE_0) SavedMacro_t;
                    if (m) {
                        m->m_id = mid;
                        m->m_def = mid->m_def;
                        m->m_next = 0;
                        m->m_prev = 0;
                        m->m_live = true;
                    }
                    if (!g_SavedMacros) {
                        g_SavedMacros = new (LIFE_0) SavedMacroList_t;
                        if (g_SavedMacros)
                            g_SavedMacros->m_head = 0;
                    }
                    SavedMacroList_t* list = g_SavedMacros;
                    if (list->m_head) {
                        m->m_next = list->m_head;
                        list->m_head->m_prev = m;
                    }
                    list->m_head = m;
                    return true;
                }
                if (g_SavedMacros) {
                    for (SavedMacro_t* m = g_SavedMacros->m_head; m; m = m->m_next) {
                        if (m->m_id == mid && m->m_live) {
                            mid->m_def = m->m_def;
                            g_SavedMacros->Remove(m);
                            return true;
                        }
                    }
                }
                WARN(1, 0x25a, mid);
                return false;
            }
            WARN(1, 0x258, id == PRAGMA_push_macro ? "push_macro" : "pop_macro");
        }
    }
    return false;
}

// @ 0x10a11210
int __fastcall GetCurrentFPM()
{
    if (!g_FpPrecise) {
        if (!g_FpStrict)
            return 0;
    } else if (!g_FpStrict) {
        return 1;
    }
    return 2;
}

// @ 0x10a11240
// regs: flag on the stack
bool __fastcall IsFPMValid(tagFPMFlag flag)
{
    if (flag != 0 && g_Clr) {
        WARN(1, 0x1d6);
        return false;
    }
    if (!g_FpPrecise) {
        if (g_FpStrict) {
            ERR(0xc7f);
            return false;
        }
        if (g_FenvAccess) {
            ERR(0xc7e);
            return false;
        }
    }
    return true;
}

// @ 0x10a112b0
// float_control(precise|except, on|off [, push]) / float_control(push|pop)
void __fastcall HandlePragmaFloatControl()
{
    Token const* t = NEXT_TOKEN();
    if (t->m_type == T_LPAREN) {
        t = ParsePragma::checkAnyToken(T_IDENT);
        if (!t)
            return;
        char const* s = IDENT_NAME(t);
        if (STREQ(s, "push")) {
            int cur = GetCurrentFPM();
            g_FPMControlStack->PragmaPush(0);
            g_FPMControlStack->m_head->m_value = cur;
            ParsePragma::checkAnyToken(T_RPAREN);
            return;
        }
        if (STREQ(s, "pop")) {
            int v = g_FPMControlStack->m_head->m_value;
            if (v == 0) {
                g_FpPrecise = false;
                g_FpStrict = false;
            } else if (v == 1) {
                g_FpPrecise = true;
                g_FpStrict = false;
            } else {
                g_FpPrecise = true;
                g_FpStrict = true;
            }
            g_FPMControlStack->PragmaPop(0, "float_control");
            ParsePragma::checkAnyToken(T_RPAREN);
            return;
        }
        if (STREQ(s, "precise")) {
            t = NEXT_TOKEN();
            if (t->m_type != T_COMMA)
                goto bad;
            t = ParsePragma::checkOnOffToken();
            if (!t)
                return;
            int on = t->m_num;
            t = NEXT_TOKEN();
            if (t->m_type == T_COMMA) {
                t = ParsePragma::checkAnyToken(T_IDENT);
                if (!t)
                    return;
                if (!STREQ(IDENT_NAME(t), "push")) {
                bad_arg:
                    WARN(1, 0x4f, t->m_type);
                    FlushToEndOfDirectiveToken(t);
                    return;
                }
                int cur = GetCurrentFPM();
                g_FPMControlStack->PragmaPush(0);
                g_FPMControlStack->m_head->m_value = cur;
            } else {
                UNGET(t);
            }
            bool old = g_FpPrecise;
            g_FpPrecise = on != 0;
            if (!IsFPMValid((tagFPMFlag)old)) {
                g_FpPrecise = old;
                ParsePragma::checkAnyToken(T_RPAREN);
                return;
            }
        } else if (STREQ(s, "except")) {
            t = NEXT_TOKEN();
            if (t->m_type != T_COMMA)
                goto bad;
            t = ParsePragma::checkOnOffToken();
            if (!t)
                return;
            bool on = t->m_num != 0;
            t = NEXT_TOKEN();
            if (t->m_type == T_COMMA) {
                t = ParsePragma::checkAnyToken(T_IDENT);
                if (!t)
                    return;
                if (!STREQ(IDENT_NAME(t), "push"))
                    goto bad_arg;
                int cur = GetCurrentFPM();
                g_FPMControlStack->PragmaPush(0);
                g_FPMControlStack->m_head->m_value = cur;
            } else {
                UNGET(t);
            }
            bool old = g_FpStrict;
            g_FpStrict = on;
            if (g_Clr) {
                WARN(1, 0x1d6);
                g_FpStrict = old;
            } else if (!g_FpPrecise) {
                int e;
                if (on) {
                    e = 0xc7f;
                } else if (g_FenvAccess) {
                    e = 0xc7e;
                } else {
                    goto done_except;
                }
                ERR(e);
                g_FpStrict = old;
            }
        done_except:;
        }
        ParsePragma::checkAnyToken(T_RPAREN);
        return;
    }
    if (t->m_type == T_EOD) {
        UNGET(t);
        return;
    }
bad:
    WARN(1, 0x4f, t->m_type);
    FlushToEndOfDirectiveToken(t);
}

// @ 0x10a115f0
// managed(push [, on|off]) / managed(pop) / managed(on|off) / (nothing)
void __fastcall HandlePragmaManaged()
{
    Token const* t = NEXT_TOKEN();
    if (t->m_type != T_LPAREN) {
        if (t->m_type != T_EOD) {
            WARN(1, 0x4f, t->m_type);
            FlushToEndOfDirectiveToken(t);
            return;
        }
        UNGET(t);
        if (g_Clr)
            g_ManagedStack->m_head->m_value = 0;
        else
            WARN(1, 0x3b5);
        return;
    }
    t = ParsePragma::checkAnyToken(T_IDENT);
    if (!t)
        return;
    char const* s = IDENT_NAME(t);
    if (STREQ(s, "push")) {
        unsigned char cur = (unsigned char)g_ManagedStack->m_head->m_value;
        g_ManagedStack->PragmaPush(0);
        t = NEXT_TOKEN();
        if (t->m_type == T_COMMA) {
            t = ParsePragma::checkOnOffToken();
            if (!t)
                return;
            *(bool*)&g_ManagedStack->m_head->m_value = t->m_num == 0;
        } else {
            UNGET(t);
            *(unsigned char*)&g_ManagedStack->m_head->m_value = cur;
        }
    } else if (STREQ(s, "pop")) {
        g_ManagedStack->PragmaPop(0, "managed");
    } else if (STREQ(s, "off")) {
        *(unsigned char*)&g_ManagedStack->m_head->m_value = 1;
    } else if (STREQ(s, "on")) {
        *(unsigned char*)&g_ManagedStack->m_head->m_value = 0;
    } else {
        WARN(1, 0x6d, t->m_id);
        FlushToEndOfDirectiveToken(t);
        return;
    }
    if (!g_Clr && (unsigned char)g_ManagedStack->m_head->m_value == 0)
        WARN(1, 0x3b5);
    ParsePragma::checkAnyToken(T_RPAREN);
}

// @ 0x10a117b0
// strict_gs_check(push, on|off) / (pop) / (on) / (off)
bool __fastcall HandlePragmaStrictGSCheck()
{
    if (!ParsePragma::checkAnyToken(T_LPAREN))
        return false;
    Token const* t = ParsePragma::checkAnyToken(T_IDENT);
    if (!t)
        return false;
    char const* s = IDENT_NAME(t);
    if (STREQ(s, "push")) {
        if (!ParsePragma::checkAnyToken(T_COMMA))
            return false;
        Token const* v = ParsePragma::checkOnOffToken();
        if (!v)
            return false;
        g_StrictGSCheckStack->PragmaPush(0);
        g_StrictGSCheckStack->m_head->m_value = v->m_num != 0;
    } else if (STREQ(s, "pop")) {
        g_StrictGSCheckStack->PragmaPop(0, "strict_gs_check");
    } else if (STREQ(s, "off")) {
        g_StrictGSCheckStack->m_head->m_value = 0;
    } else if (STREQ(s, "on")) {
        g_StrictGSCheckStack->m_head->m_value = 1;
    } else {
        WARN(1, 0x6d, t->m_id);
        FlushToEndOfDirectiveToken(t);
        return false;
    }
    return ParsePragma::checkAnyToken(T_RPAREN) != 0;
}

// the optimize / runtime_checks letter loops
static void ApplyOptimizeLetters(unsigned char* s, bool on)
{
    do {
        bool found = false;
        for (int i = 0; g_OptimizeFlags[i].m_key; i++) {
            if (*s == g_OptimizeFlags[i].m_key) {
                found = true;
                *g_OptimizeFlags[i].m_flag = on ? g_OptimizeFlags[i].m_val : (g_OptimizeFlags[i].m_val == 0);
            }
        }
        if (!found)
            WARN(4, 0x396, (unsigned int)*s);
        Optimize_string = ++s;
    } while (*s);
}

// @ 0x10a118d0
// the #pragma dispatcher: the first token is the pragma id (p0keys' is_pragma)
Token const* __fastcall ParsePragmaDirective()
{
    if (!IPM_CHECK90())
        P0_ICE(0x85c);
    Token const* t = NEXT_TOKEN();
    while (t->m_type == T_BLANK)
        t = NEXT_TOKEN();
    int id = t->m_type;
    int wn;
    Token const* v;
    switch (id) {
    case PRAGMA_check_stack:
        if (!IPM_CHECK20(id))
            P0_ICE(0xa53);
        t = NEXT_TOKEN();
        switch (t->m_type) {
        case T_PLUS:
            g_CheckStack = false;
            return 0;
        case T_MINUS:
            g_CheckStack = true;
            return 0;
        case T_LPAREN:
            UNGET(t);
            v = ParsePragma::CheckParenedOptionalToken(T_ONOFF);
            if (v) {
                g_CheckStack = v->m_num & 1;
                return 0;
            }
            g_CheckStack = g_CheckStackDefault;
            return 0;
        case T_EOD:
            UNGET(t);
            g_CheckStack = g_CheckStackDefault;
            return 0;
        default:
            wn = 0x4d;
            goto warn_flush;
        }
    case PRAGMA_pack:
        if (!IPM_CHECK20(id))
            P0_ICE(0x9e7);
        ParsePragmaPushPop(id);
        return 0;
    case PRAGMA_intrinsic:
        if (BlockScope)
            ERR(0x86c);
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            return 0;
        p0name_list(intrinsic);
        ParsePragma::checkAnyToken(T_RPAREN);
        return 0;
    case PRAGMA_function:
        if (BlockScope)
            ERR(0x86c);
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            return 0;
        p0name_list(function);
        ParsePragma::checkAnyToken(T_RPAREN);
        return 0;
    case PRAGMA_alloc_text: {
        if (BlockScope)
            ERR(0x86c);
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            return 0;
        t = NEXT_TOKEN();
        Id_t* seg;
        if (t->m_type == T_STRING) {
            UNGET(t);
            t = ParsePragma::checkStringToken();
            if (*t->m_str.m_sz == '\0') {
                wn = 0x26a;
                goto warn_flush;
            }
            seg = GetIdForString(t->m_str.m_sz);
        } else if (t->m_type == T_IDENT) {
            seg = t->m_id;
        } else {
            WARN(1, 0x50, t->m_type);
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        if (g_BadSegName == seg)
            WARN(1, 0x293, "alloc_text", g_BadSegName);
        g_AllocTextSegment = NewSegment(seg, g_DefaultSegClass, 0, 0);
        if (!ParsePragma::checkAnyToken(T_COMMA))
            return 0;
        p0name_list(same_segment);
        ParsePragma::checkAnyToken(T_RPAREN);
        return 0;
    }
    case PRAGMA_same_seg:
        WARN(1, 0x8f);
        NEXT_TOKEN();
        FlushToEndOfDirectiveToken(t);
        return 0;
    default:
        wn = 0x44;
        goto warn_flush;
    case PRAGMA_message:
        if (!IPM_CHECK24(id))
            P0_ICE(0xaa4);
        t = ParsePragma::checkAnyToken(T_LPAREN);
        if (t && (t = ParsePragma::checkStringToken()) != 0 && ParsePragma::checkAnyToken(T_RPAREN)) {
            WriteMessage(t->m_str.m_sz, stderr);
            WriteMessage("\n", stderr);
            return 0;
        }
        break;
    case PRAGMA_comment: {
        if (!IPM_CHECK24(id))
            P0_ICE(0xad1);
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            break;
        t = ParsePragma::checkAnyToken(T_IDENT);
        if (!t)
            break;
        char const* s = IDENT_NAME(t);
        Comment_string = 0;
        if (STREQ(s, "compiler")) {
            Comment_type = 1;
            Comment_string = (unsigned char*)"";
        } else if (STREQ(s, "lib")) {
            Comment_type = 4;
        } else if (STREQ(s, "exestr")) {
            Comment_type = 3;
        } else if (STREQ(s, "user")) {
            Comment_type = 6;
        } else if (STREQ(s, "nolib")) {
            Comment_type = 9;
        } else if (STREQ(s, "linker")) {
            Comment_type = 10;
        } else {
            WARN(1, 0x6d, t->m_id);
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        t = NEXT_TOKEN();
        if (!Comment_string && t->m_type == T_COMMA) {
            v = ParsePragma::checkStringToken();
            if (!v)
                return 0;
            Comment_string = (unsigned char*)v->m_str.m_sz;
            t = NEXT_TOKEN();
        }
        UNGET(t);
        if (ParsePragma::checkAnyToken(T_RPAREN) && Comment_string) {
            op_pragma(0xb);
            return 0;
        }
        break;
    }
    case PRAGMA_segment: {
        IPM_CHECK20(id);
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            return 0;
        t = ParsePragma::checkAnyToken(T_IDENT);
        if (!t)
            return 0;
        char const* s = IDENT_NAME(t);
        s_StackOfPragmaItem_t* stk;
        unsigned char segKind;
        if (STREQ(s, "_TEXT")) {
            stk = g_CodeSegStack; segKind = 0;
        } else if (STREQ(s, "_DATA")) {
            stk = g_DataSegStack; segKind = 1;
        } else if (STREQ(s, "_BSS")) {
            stk = g_BssSegStack; segKind = 3;
        } else if (STREQ(s, "CONST")) {
            stk = g_ConstSegStack; segKind = 4;
        } else {
            WARN(1, 0x6d, t->m_id);
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        PragmaItem* it = stk->m_head;
        t = NEXT_TOKEN();
        if (t->m_type != T_COMMA) {
            if (t->m_type != T_RPAREN) {
                UNGET(t);
                ParsePragma::checkAnyToken(T_COMMA);
                return 0;
            }
            it->m_value = 0;
            return 0;
        }
        t = ParsePragma::checkAnyToken(T_IDENT);
        if (!t)
            break;
        it->m_value = (int)NewSegment(t->m_id, g_DefaultSegClass, segKind, 0);
        ParsePragma::checkAnyToken(T_RPAREN);
        return 0;
    }
    case PRAGMA_optimize: {
        if (BlockScope) {
        scope_err:
            ERR(0x86c);
            return 0;
        }
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            break;
        t = ParsePragma::checkStringToken();
        if (!t)
            break;
        Optimize_string = (unsigned char*)t->m_str.m_sz;
        if (!ParsePragma::checkAnyToken(T_COMMA))
            break;
        t = ParsePragma::checkOnOffToken();
        if (!t)
            break;
        Optimize_state = t->m_num;
        if (!ParsePragma::checkAnyToken(T_RPAREN))
            break;
        if (Optimize_state) {
            if (*Optimize_string) {
                ApplyOptimizeLetters(Optimize_string, true);
                return 0;
            }
            PstatSetFlags((PstatGetStatus() & 0xfc0117ff) | (PstatInitState & 0x3fee800));
            return 0;
        }
        if (*Optimize_string) {
            ApplyOptimizeLetters(Optimize_string, false);
            return 0;
        }
        PstatSetFlags(PstatGetStatus() & 0xfc8157ff);
        return 0;
    }
    case PRAGMA_data_seg:
    case PRAGMA_code_seg:
    case PRAGMA_bss_seg:
    case PRAGMA_const_seg:
        ParsePragmaPushPop(id);
        return 0;
    case PRAGMA_inline_depth:
        if (!IPM_CHECK20(id))
            P0_ICE(0xe15);
        v = ParsePragma::CheckParenedOptionalToken(T_NUMBER);
        if (v) {
            InlineDepth = (short)v->m_val10;
            op_pragma(0x20);
            return 0;
        }
        InlineDepth = 0xfe;
        op_pragma(0x20);
        return 0;
    case PRAGMA_inline_recursion:
        if (!IPM_CHECK20(id))
            P0_ICE(0xe0a);
        v = ParsePragma::CheckParenedOptionalToken(T_ONOFF);
        if (v) {
            InlineRecursion = (short)v->m_num;
            op_pragma(0x20);
            return 0;
        }
        InlineRecursion = 0;
        op_pragma(0x20);
        return 0;
    case PRAGMA_auto_inline:
        if (BlockScope == 0) {
            v = ParsePragma::CheckParenedOptionalToken(T_ONOFF);
            if (v) {
                PragmaAutoInline = v->m_num & 1;
                AutoInline = PragmaAutoInline;
                return 0;
            }
            PragmaAutoInline = true;
            AutoInline = true;
            return 0;
        }
        ERR(0x86c);
        return 0;
    case PRAGMA_warning: {
        if (!IPM_CHECK20(id))
            P0_ICE(0xd55);
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            break;
        for (;;) {
            warn_t level;
            t = NEXT_TOKEN();
            if (t->m_type == T_IDENT) {
                char const* s = IDENT_NAME(t);
                if (STREQ(s, "disable")) {
                    level = (warn_t)13;
                } else if (STREQ(s, "error")) {
                    level = (warn_t)(Cmd_ignorePragmaWarningError ? 1 : 14);
                } else if (STREQ(s, "once")) {
                    level = (warn_t)5;
                } else if (STREQ(s, "push")) {
                    pWarningTable->PushState();
                    t = NEXT_TOKEN();
                    if (t->m_type != T_COMMA) {
                        if (t->m_type == T_RPAREN)
                            return 0;
                        WARN(1, 0xc4, T_COMMA, T_RPAREN, t->m_type);
                        FlushToEndOfDirectiveToken(t);
                        return 0;
                    }
                    t = ParsePragma::checkAnyToken(T_NUMBER);
                    if (!t)
                        return 0;
                    int lv = t->m_val10;
                    if (lv >= 0 && lv < 5) {
                        pWarningTable->m_cur->m_level = lv;
                        ParsePragma::checkAnyToken(T_RPAREN);
                        return 0;
                    }
                    WARN(1, 0x268, lv);
                    FlushToEndOfDirectiveToken(t);
                    return 0;
                } else if (STREQ(s, "pop")) {
                    PopWarningState();
                    ParsePragma::checkAnyToken(T_RPAREN);
                    return 0;
                } else if (STREQ(s, "suppress")) {
                    int* p = &pWarningTable->m_suppress;
                    if (*p == 0) {
                        pWarningTable->PushState();
                        *p = 1;
                    } else if (*p == 2) {
                        *p = 1;
                    }
                    level = (warn_t)13;
                } else {
                    goto bad_warning;
                }
            } else if (t->m_type == T_NUMBER) {
                switch (t->m_val10) {
                case 1: level = (warn_t)1; break;
                case 2: level = (warn_t)2; break;
                case 3: level = (warn_t)3; break;
                case 4: level = (warn_t)4; break;
                default:
                    WARN(1, 0x268, t->m_val10);
                    FlushToEndOfDirectiveToken(t);
                    return 0;
                }
            } else if (t->m_type == T_DEFAULT) {
                level = (warn_t)0;
            } else {
            bad_warning:
                WARN(1, 0x267);
                FlushToEndOfDirectiveToken(t);
                return 0;
            }
            if (!ParsePragma::checkAnyToken(T_NUMBER == 0 ? T_NONE : (e_token_t)0xf))
                return 0;
            t = NEXT_TOKEN();
            while (t->m_type == T_NUMBER) {
                setUserWarningLevel((WarningNumber)t->m_val10, (warn_t)(int)level);
                t = NEXT_TOKEN();
            }
            if (t->m_type == T_RPAREN)
                return 0;
            if (t->m_type != 0x36) {
                UNGET(t);
                ParsePragma::checkAnyToken(T_RPAREN);
                return 0;
            }
        }
    }
    case PRAGMA_hdrstop:
        g_ScanFlags |= 0x2000;
        PchScanFname(&PchPFile);
        g_ScanFlags &= ~0x2000u;
        return g_Token8A0;
    case PRAGMA_init_seg:
    case PRAGMA_pointers_to_members:
        wn = 0x9d;
        goto warn_flush;
    case PRAGMA_vtordisp:
        WARN(1, 0x3ab);
        wn = 0x9d;
        goto warn_flush;
    case PRAGMA_setlocale: {
        if (!IPM_CHECK20(id))
            P0_ICE(0xb8d);
        v = ParsePragma::CheckParenedToken(T_LPAREN);
        if (v) {
            char* loc = UTF8ToANSI(v->m_str.m_sz, LIFE_0);
            char* r = setlocale(LC_ALL, loc);
            if (!r) {
                ERR(0x87f, loc);
                return 0;
            }
            char* dot = strchr(r, '.');
            if (dot && dot[1]) {
                Codepage = atoi(dot + 1);
                return 0;
            }
        }
        break;
    }
    case PRAGMA_component: {
        t = NEXT_TOKEN();
        if (t->m_type != T_LPAREN) {
            if (t->m_type != T_EOD) {
                UNGET(t);
                ParsePragma::checkAnyToken(T_LPAREN);
                return 0;
            }
            UNGET(t);
            return 0;
        }
        t = NEXT_TOKEN();
        if (t->m_type == T_IDENT) {
            char const* s = IDENT_NAME(t);
            if (STREQ(s, "browser")) {
                ParseComponentBrowser();
                return 0;
            }
            if (STREQ(s, "minrebuild")) {
                ParseComponentMinimalRebuild();
                return 0;
            }
            if (STREQ(s, "mintypeinfo")) {
                ParseComponentMinimalTypeInfo();
                return 0;
            }
            WARN(1, 0xae, s);
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        if (t->m_type != T_RPAREN) {
            UNGET(t);
            ParsePragma::checkAnyToken(T_IDENT);
            return 0;
        }
        break;
    }
    case PRAGMA_ident:
        Comment_type = 3;
        v = ParsePragma::checkStringToken();
        if (v) {
            Comment_string = (unsigned char*)v->m_str.m_sz;
            if (Comment_string) {
                if (!Cmd_enable_pound_ident) {
                    WARN(1, 0x112);
                    return 0;
                }
                op_pragma(0xb);
                return 0;
            }
        }
        break;
    case PRAGMA_section: {
        unsigned long attrs = 0;
        bool std = false;
        unsigned char kind;
        if (!IPM_CHECK20(id))
            P0_ICE(0xbc8);
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            return 0;
        t = ParsePragma::checkStringToken();
        if (!t)
            return 0;
        char const* name = t->m_str.m_sz;
        if (*name == '\0') {
            wn = 0x26a;
            goto warn_flush;
        }
        kind = CheckStandardSections((unsigned char*)name);
        if (kind != 8)
            std = true;
        t = NEXT_TOKEN();
        if (t->m_type == T_RPAREN) {
            // fall to the attribute computation below
        } else {
            for (;;) {
                if (std) {
                    WARN(1, 0x145, name);
                    FlushToEndOfDirectiveToken(t);
                    break;
                }
                if (t->m_type != T_COMMA) {
                    UNGET(t);
                    ParsePragma::checkAnyToken(T_COMMA);
                    return 0;
                }
                t = NEXT_TOKEN();
                if (t->m_type == T_KW_B7) {
                    if (attrs & 0x8100)
                        ERR(0x927, name);
                } else if (t->m_type == T_KW_B8) {
                    if (attrs & 0x8100)
                        ERR(0x927, name);
                    attrs |= 0x100;
                } else if (t->m_type == T_IDENT) {
                    char const* a = IDENT_NAME(t);
                    if (STREQ(a, "read"))
                        attrs |= 0x40000000;
                    else if (STREQ(a, "write"))
                        attrs |= 0x80000000;
                    else if (STREQ(a, "execute"))
                        attrs |= 0x20000000;
                    else if (STREQ(a, "shared"))
                        attrs |= 0x10000000;
                    else if (STREQ(a, "nopage"))
                        attrs |= 0x8000000;
                    else if (STREQ(a, "nocache"))
                        attrs |= 0x4000000;
                    else if (STREQ(a, "discard"))
                        attrs |= 0x2000000;
                    else {
                        WARN(1, 0x6d, t->m_id);
                        FlushToEndOfDirectiveToken(t);
                        return 0;
                    }
                } else if (t->m_type == T_RPAREN) {
                    UNGET(t);
                } else {
                    UNGET(t);
                    ParsePragma::checkAnyToken(T_IDENT);
                    return 0;
                }
                t = NEXT_TOKEN();
                if (t->m_type == T_RPAREN)
                    break;
            }
        }
        if (std) {
            attrs = 0;
        } else {
            attrs &= ~0x100u;
            if (!(attrs & 0xc0))
                attrs |= 0x40;
            if (!(attrs & 0xc0000000)) {
                attrs |= 0xc0000000;
            } else if ((int)attrs < 0) {
                attrs |= 0x40000000;
            }
            if (attrs & 0x20000000) {
                attrs &= 0x7fffffff;
                kind = 0;
            } else if ((int)attrs < 0) {
                if (attrs & 0x40)
                    kind = (attrs & 0x8000) ? 7 : 1;
                else
                    kind = (attrs & 0x8000) ? 6 : 3;
            } else {
                kind = ((attrs >> 15) & 1) | 4;
            }
        }
        Id_t* sid = GetIdForString(name);
        if (g_BadSegName == sid)
            WARN(1, 0x293, "section", g_BadSegName);
        Symbol_t* seg = g_SymTab->GetSegment(sid);
        if (seg) {
            CheckNewSegmentAgainstExistingSegment(g_DefaultSegClass, kind, seg, attrs);
            seg->m_attrs = attrs;
            seg->m_kind = kind;
            return 0;
        }
        seg = NewSegment(sid, g_DefaultSegClass, kind, attrs);
        seg->m_pos = STK_POS(tokenInputStack);
        return 0;
    }
    case PRAGMA_push_macro:
    case PRAGMA_pop_macro:
        DoPushPopMacro(id);
        return 0;
    case PRAGMA_runtime_checks: {
        if (BlockScope)
            goto scope_err2;
        if (!ParsePragma::checkAnyToken(T_LPAREN))
            break;
        t = ParsePragma::checkStringToken();
        if (!t)
            break;
        char const* str = t->m_str.m_sz;
        if (!ParsePragma::checkAnyToken(T_COMMA))
            break;
        bool off = true;
        t = ParsePragma::checkAnyToken(T_IDENT);
        if (!t)
            break;
        if (!STREQ(IDENT_NAME(t), "off")) {
            if (STREQ(IDENT_NAME(t), "restore"))
                off = false;
            else
                WARN(1, 0x61);
        }
        if (!ParsePragma::checkAnyToken(T_RPAREN))
            break;
        if (*str == '\0') {
            unsigned long st = PstatGetStatus() & 0xffffff97;
            if (!off)
                st |= PstatInitState & 0x68;
            PstatSetFlags(st);
            return 0;
        }
        do {
            for (int i = 0; g_RuntimeCheckFlags[i].m_key; i++) {
                if (*str == g_RuntimeCheckFlags[i].m_key) {
                    if (off) {
                        *g_RuntimeCheckFlags[i].m_flag = g_RuntimeCheckFlags[i].m_val == 0;
                    } else {
                        unsigned long st = PstatGetStatus();
                        unsigned long bit = (*str == 'c') ? 0x40 : (*str == 's') ? 8 : 0x20;
                        PstatSetFlags(((st ^ PstatInitState) & bit) ^ st);
                    }
                }
            }
        } while (*++str);
        return 0;
    scope_err2:
        ERR(0x86c);
        return 0;
    }
    case PRAGMA_conform:
        if (!IPM_CHECK20(id))
            P0_ICE(0xb8d);
        ParsePragmaPushPop(id);
        return 0;
    case PRAGMA_deprecated:
        t = ParsePragma::checkAnyToken(T_LPAREN);
        if (t) {
            p0name_list(Id_t::markDeprecated);
            ParsePragma::checkAnyToken(T_RPAREN);
            return 0;
        }
        break;
    case PRAGMA_managed:
        if (g_SymTab->m_lang1 != g_SymTab->m_lang0) {
            ERR(0xcdf, "managed");
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        HandlePragmaManaged();
        return 0;
    case PRAGMA_unmanaged:
        if (g_SymTab->m_lang1 != g_SymTab->m_lang0) {
            ERR(0xcdf, "unmanaged");
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        if (!g_Clr) {
            WARN(4, 0x3b5);
            return 0;
        }
        g_ManagedStack->m_head->m_value = (g_ManagedStack->m_head->m_value & ~0xff) | 1;
        return 0;
    case PRAGMA_omp:
        if (g_Omp)
            return ParsePragmaOmp();
        goto flush_only;
    case PRAGMA_fenv_access: {
        if (g_SymTab->m_lang1 != g_SymTab->m_lang0) {
            WARN(1, 0xb1, "fenv_access");
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        v = ParsePragma::CheckParenedOptionalToken(T_ONOFF);
        bool old = g_FenvAccess;
        if (v)
            g_FenvAccess = v->m_num & 1;
        if (g_Clr) {
            WARN(1, 0x1d6);
            g_FenvAccess = old;
            return 0;
        }
        if (!g_FpPrecise) {
            if (g_FpStrict) {
                ERR(0xc7f);
                g_FenvAccess = old;
                return 0;
            }
            if (g_FenvAccess) {
                ERR(0xc7e);
                g_FenvAccess = old;
                return 0;
            }
        }
        break;
    }
    case PRAGMA_fp_contract: {
        if (g_SymTab->m_lang1 != g_SymTab->m_lang0) {
            WARN(1, 0xb1, "fp_contract");
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        v = ParsePragma::CheckParenedOptionalToken(T_ONOFF);
        bool old = g_FpContract;
        if (v)
            g_FpContract = v->m_num & 1;
        if (g_Clr) {
            WARN(1, 0x1d6);
            g_FpContract = old;
            return 0;
        }
        if (!g_FpPrecise) {
            if (g_FpStrict) {
                ERR(0xc7f);
                g_FpContract = old;
                return 0;
            }
            if (g_FenvAccess) {
                ERR(0xc7e);
                g_FpContract = old;
                return 0;
            }
        }
        break;
    }
    case PRAGMA_float_control:
        if (g_SymTab->m_lang1 != g_SymTab->m_lang0) {
            WARN(1, 0xb1, "float_control");
            FlushToEndOfDirectiveToken(t);
            return 0;
        }
        HandlePragmaFloatControl();
        return 0;
    case PRAGMA_strict_gs_check:
        if (!IPM_CHECK20(id))
            P0_ICE(0xc2c);
        HandlePragmaStrictGSCheck();
        return 0;
    case PRAGMA_region:
    case PRAGMA_endregion:
    flush_only:
        FlushToEndOfDirectiveToken(t);
        break;
    case PRAGMA_P177:
        if (!IPM_CHECK24(id))
            P0_ICE(0x885);
        t = NEXT_TOKEN();
        if (t->m_type != T_STRING) {
            UNGET(t);
            return 0;
        }
        if (!IPM_CHECK20(id))
            P0_ICE(0x89a);
        if (BlockScope)
            op_pragma(2);
        if (SourceBrowserNam) {
            pSbr->v4();
            pSbr->v6();
            return 0;
        }
        break;
    case PRAGMA_P178:
        STK_POS(tokenInputStack) = g_Pos10a8b2b4;
        if (!Prep) {
            op_pragma(2);
            op_pragma(1);
        }
        if (SourceBrowserNam) {
            pSbr->v6();
            return 0;
        }
        break;
    case PRAGMA_P179: {
        int line = t->m_num;
        int absLine = line;
        if (line < 0) {
            absLine = -line;
            WARN(1, 0x67, tokenInputStack.m_pos.getFileName());
        }
        t = NEXT_TOKEN();
        if (t->m_type == T_BLANK) {
            STK_POS(tokenInputStack) = (unsigned long)t->m_num;
            if ((g_ScanFlags & 0x4000) && !(g_ScanFlags & 0x10))
                op_pragma(1);
            t = NEXT_TOKEN();
        }
        UNGET(t);
        op_pragma(2);
        op_pragma(1);
        if (absLine > 0 && SourceBrowserNam)
            pSbr->v5(absLine);
        if (absLine == 1 && PchCreateFlag && !PchFileCreated) {
            PchCreateFlag = false;
            PchCreateFname(PchCFile);
            return g_PchToken;
        }
        if (Fdepth == 0 && PchXState == 1 && PchHdrCount == 0)
            return g_PchToken;
        break;
    }
    case PRAGMA_P17A:
    case PRAGMA_P17B:
        break;
    }
    return 0;
warn_flush:
    WARN(1, wn);
    FlushToEndOfDirectiveToken(t);
    return 0;
}

// @ 0x10a13410
// regs: this esi, id on the stack
void s_StackOfPragmaItem_t::PragmaPush(Id_t* id)
{
    PragmaItem* it = s_freeItems;
    if (!it) {
        it = (PragmaItem*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(PragmaItem));
    } else {
        s_freeItems = it->m_next;
        it->m_next = 0;
        it->m_id = 0;
        it->m_value = 0;
    }
    it->m_next = m_head;
    it->m_id = id;
    m_head = it;
}

// @ 0x10a13460
void __fastcall InitPackSize()
{
    g_PackStack = (s_StackOfPragmaItem_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(s_StackOfPragmaItem_t));
    g_PackStack->PragmaPush(0);
    g_PackStack->m_head->m_value = g_PackDefault == -1 ? 8 : g_PackDefault;
    g_PackStack->PragmaPush(0);
    g_PackStack->m_head->m_value = g_PackDefault == -1 ? 8 : g_PackDefault;
}

// @ 0x10a13520
void __fastcall InitConformStack()
{
    g_ConformStack = (s_StackOfPragmaItem_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(s_StackOfPragmaItem_t));
    g_ConformStack->PragmaPush(0);
    g_ConformStack->m_head->m_value = g_ForScope;
    g_ConformStack->PragmaPush(0);
    g_ConformStack->m_head->m_value = g_ForScope;
}

// @ 0x10a135d0
void __fastcall InitCLRKeywordStack()
{
    g_CLRKeywordStack = (s_StackOfPragmaItem_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(s_StackOfPragmaItem_t));
    g_CLRKeywordStack->PragmaPush(0);
    g_CLRKeywordStack->m_head->m_value = g_ClrKeywords;
    g_CLRKeywordStack->PragmaPush(0);
    g_CLRKeywordStack->m_head->m_value = g_ClrKeywords;
}

// @ 0x10a13680
void __fastcall InitManagedStack()
{
    g_ManagedStack = (s_StackOfPragmaItem_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(s_StackOfPragmaItem_t));
    g_ManagedStack->PragmaPush(0);
    *(bool*)&g_ManagedStack->m_head->m_value = !g_Clr;
    g_ManagedStack->PragmaPush(0);
    *(bool*)&g_ManagedStack->m_head->m_value = !g_Clr;
}

// @ 0x10a13740
void __fastcall InitFPMControlStack()
{
    g_FPMControlStack = (s_StackOfPragmaItem_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(s_StackOfPragmaItem_t));
    g_FPMControlStack->PragmaPush(0);
    g_FPMControlStack->m_head->m_value = GetCurrentFPM();
    g_FPMControlStack->PragmaPush(0);
    g_FPMControlStack->m_head->m_value = GetCurrentFPM();
}

// @ 0x10a13840
void __fastcall InitStrictGSCheckStack()
{
    g_StrictGSCheckStack =
        (s_StackOfPragmaItem_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(s_StackOfPragmaItem_t));
    g_StrictGSCheckStack->PragmaPush(0);
    g_StrictGSCheckStack->m_head->m_value = 0;
    g_StrictGSCheckStack->PragmaPush(0);
    g_StrictGSCheckStack->m_head->m_value = 0;
}

// @ 0x10a138e0
// regs: this eax, name ebx
unsigned char* s_StringSubstitution_t::GetString(unsigned char* name, bool& fSys)
{
    for (IncludeAlias_t* a = m_head; a; a = a->m_next) {
        if (_stricmp((char*)a->m_from, (char*)name) == 0 && a->m_fromSys == fSys) {
            fSys = a->m_toSys;
            return a->m_to;
        }
    }
    return 0;
}

// @ 0x10a13930
// include_alias("from", "to") / include_alias(<from>, <to>)
void __fastcall DoIncludeAlias()
{
    if (!IPM_CHECK24(PRAGMA_include_alias))
        P0_ICE(0x118e);
    if (!ParsePragma::checkAnyToken(T_LPAREN))
        return;
    IncludeAlias_t* a = (IncludeAlias_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(IncludeAlias_t));
    a->m_from = GetIncludeName(INCCTX_3, &a->m_fromSys);
    if (a->m_from) {
        if (!ParsePragma::checkAnyToken(T_COMMA))
            return;
        a->m_from = (unsigned char*)pstrdup((char*)a->m_from, LIFE_0);
        a->m_to = GetIncludeName(INCCTX_3, &a->m_toSys);
        if (a->m_to) {
            if (!ParsePragma::checkAnyToken(T_RPAREN))
                return;
            if (a->m_fromSys == a->m_toSys) {
                a->m_to = (unsigned char*)pstrdup((char*)a->m_to, LIFE_0);
                a->m_next = *g_IncludeAliases;
                *g_IncludeAliases = a;
                return;
            }
        }
    }
    WARN(1, 0x264);
    NEXT_TOKEN();
    FlushToEndOfDirectiveToken(0);
}

// @ 0x10a13a20
// regs: fHash in ebx (#pragma form; false: __pragma( ... ))
Token const* __fastcall prep_pragma(bool fHash)
{
    currentTreeLife = LIFE_3;
    Prep = false;
    Token const* t = NEXT_TOKEN();
    int depth = 0;
    if (!fHash) {
        if (t->m_type != T_LPAREN) {
            Prep = true;
            WriteMessageWorker("__pragma ", 9, I_Eoutput);
            UNGET(t);
            return g_NullToken;
        }
        t = NEXT_TOKEN();
        depth = 1;
    }
    if (t->m_type == T_IDENT) {
        int id = is_pragma((char*)t->m_id->m_name);
        switch (id) {
        case PRAGMA_include_alias:
            DoIncludeAlias();
            goto written;
        case PRAGMA_once:
            DoPragmaOnce();
            // fall through
        default:
            fwrite(fHash ? "#pragma " : "__pragma(", fHash ? 8 : 9, 1, I_Eoutput);
            fwrite(t->m_id->m_name, strlen(t->m_id->m_name), 1, I_Eoutput);
            break;
        case PRAGMA_push_macro:
        case PRAGMA_pop_macro:
            DoPushPopMacro(id);
            goto written;
        }
    } else {
        UNGET(t);
        fwrite(fHash ? "#pragma " : "__pragma(", fHash ? 8 : 9, 1, I_Eoutput);
    }
written:
    Prep = true;
    for (;;) {
        t = NEXT_TOKEN();
        switch (t->m_type) {
        case T_STRING:
            fwrite(t->m_str.m_sz, t->m_str.m_cb - 1, 1, I_Eoutput);
            break;
        default:
            fwrite(Tokstrings_text[t->m_type], strlen(Tokstrings_text[t->m_type]), 1, I_Eoutput);
            break;
        case T_LPAREN:
            depth++;
            fwrite("(", 1, 1, I_Eoutput);
            break;
        case T_RPAREN:
            depth--;
            fwrite(")", 1, 1, I_Eoutput);
            if (!fHash && depth == 0)
                return g_NullToken;
            break;
        case T_EOD:
            currentTreeLife = LIFE_3;
            return g_NullToken;
        case 0x101:
            break;
        }
    }
}

// @ 0x10a13d80
Token const* __fastcall gather_l_pragma()
{
    Token const* t = NEXT_TOKEN();
    if (t->m_type != T_LPAREN) {
        ERR(0xac8, T_LPAREN, t->m_type);
        return 0;
    }
    TokenStream* s = (TokenStream*)HeapManager::ActiveHeaps[1].AllocEven(sizeof(TokenStream));
    if (s)
        s = new (s) TokenStream(LIFE_1, true);
    g_ScanFlags3 |= 0x400;
    t = s->captureTokenStream(8, 0);
    g_ScanFlags3 &= ~0x400u;
    if (t->m_type != T_RPAREN) {
        ERR(0xac8, T_RPAREN, t->m_type);
        UNGET(t);
        return 0;
    }
    s->put(g_EndToken);
    s->rewind();
    StreamNode* n = new (s->m_life) StreamNode;
    if (n) {
        n->m_stream = s;
        n->m_prev = STK_TOP(tokenInputStack);
        n->m_savedPos = STK_POS(tokenInputStack);
        n->m_unk0c = 0;
        n->m_onPop = 0;
    }
    STK_TOP(tokenInputStack) = n;
    STK_POS(tokenInputStack) = s->m_pos;
    Token const* r = gather_pragma();
    StreamNode* top = STK_TOP(tokenInputStack);
    if (top) {
        STK_POS(tokenInputStack) = top->m_savedPos;
        STK_TOP(tokenInputStack) = top->m_prev;
        if (top->m_onPop)
            top->m_onPop();
    }
    NEXT_TOKEN();
    return r;
}

// @ 0x10a13ec0
// collects the rest of the directive into a token stream on the output stack (for later replay) and wraps it in a token
Token const* __fastcall gather_pragma()
{
    if (Out_funcdef) {
        skip_cnew();
        return g_NullToken;
    }
    Token const* t = NEXT_TOKEN();
    if (t->m_type == T_EOD)
        return g_NullToken;
    UNGET(t);
    Token const* name = ParsePragma::checkAnyToken(T_IDENT);
    if (!name) {
        if (!ParsePragma::checkAnyToken(T_IDENT))
            NEXT_TOKEN();
        return g_NullToken;
    }
    int id = is_pragma((char*)name->m_id->m_name);
    unsigned int saved = 13;
    if (id < 0x156) {
        if (id == PRAGMA_once) {
            DoPragmaOnce();
            return g_NullToken;
        }
        if (id == -1) {
            WARN(1, 0x44);
            do {
                t = NEXT_TOKEN();
            } while (t->m_type != T_EOD);
            return g_NullToken;
        }
        if (id == PRAGMA_include_alias) {
            DoIncludeAlias();
            ParsePragma::CheckEndOfPragma();
            return g_NullToken;
        }
    } else if (id == PRAGMA_deprecated) {
        saved = pWarningTable->m_cur->m_nibbles[0x1f1 - 8] >> 4;
        if (saved != 13)
            pWarningTable->SetWarnLevel((WarningNumber)0x3e3, (warn_t)13);
    }
    Token::tokenLife.Push(LIFE_1);
    TSS_newTOS(&tokenOutputStack, LIFE_1, false);
    Token* nt = (Token*)::operator new((Tokstrings_size[id] + 0xb) & ~3u, LIFE_1);
    if (nt) {
        nt->m_type = id;
        nt->m_num = id;
    }
    StreamNode* out = *(StreamNode**)((char*)&tokenOutputStack + 4);
    out->m_stream->put(nt);
    g_ScanFlags ^= ((id == PRAGMA_hdrstop) << 11 ^ g_ScanFlags) & 0x800;
    do {
        t = NEXT_TOKEN();
        (*(StreamNode**)((char*)&tokenOutputStack + 4))->m_stream->put(t);
    } while (t->m_type != T_EOD);
    if (saved != 13)
        pWarningTable->SetWarnLevel((WarningNumber)0x3e3, (warn_t)saved);
    g_ScanFlags &= ~0x800u;
    Token::tokenLife.Pop();
    unsigned long result;
    StreamNode* top = *(StreamNode**)((char*)&tokenOutputStack + 4);
    if (!top) {
        result = 0;
    } else {
        result = (unsigned long)top->m_stream;
        STK_POS(tokenOutputStack) = top->m_savedPos;
        *(StreamNode**)((char*)&tokenOutputStack + 4) = top->m_prev;
        if (top->m_onPop)
            top->m_onPop();
    }
    Token::tmpValueme.m_int = (int)result;
    return AllocToken((e_token_t)top->m_savedPos, Token::tokenLife.m_cur, Token::tmpValueme);
}

// the inlined s_listIter::next: step past the current item
static __forceinline void IterNext(s_listIter<void*>& it)
{
    if (it.m_list && it.m_idx < it.m_list->m_count)
        it.m_idx++;
}

// remove everything the iterator walks past until `match(item)` (the /Yu header); a null name removes it all
static void DropForcedList(s_list<void*>*& list, unsigned char* name, bool fCreate, unsigned int clearMask)
{
    s_list<void*>* l0 = list;
    s_listIter<void*> it;
    it.m_list = l0;
    it.m_idx = 0;
    if (!name) {
        while (list && list->m_count) {
            IterNext(it);
            ListRemoveItem<void*>(list, &it);
        }
        return;
    }
    for (;;) {
        if (!list || !list->m_count)
            return;
        IterNext(it);
        if (fStrCleanCmp(name, (unsigned char*)list->m_items[it.m_idx - 1]))
            break;
        ListRemoveItem<void*>(list, &it);
    }
    ListRemoveItem<void*>(list, &it);
    unsigned char* fin = PchFinalFileName;
    if (fCreate) {
        fin = PchPFile;
        if (!PchPFile) {
            PchPFile = (unsigned char*)szDerivePchName(name);
            fin = PchPFile;
        }
    }
    PchFinalFileName = fin;
    g_ScanFlags2 &= ~0x1000u;
}

// @ 0x10a14100
// skips to the #include / #pragma hdrstop that names the precompiled header (/Yu name, /Yc name)
void __fastcall SkipToPchUse(unsigned char* name, bool fCreate)
{
    unsigned int saved = g_ScanFlags2;
    g_ScanFlags |= 0x2000;
    g_ScanFlags2 |= 0x1000;
    currentTreeLife = LIFE_3;
    if (fReusePersistPch && fCreate && !name)
        g_ScanFlags2 = saved | 0x801000;
    if (listForcedIncludes && listForcedIncludes->m_count)
        DropForcedList(listForcedIncludes, name, fCreate, 0x1000);
    if (g_Clr)
        DropForcedList(listForcedAssemblies, name, fCreate, 0x1000);
    for (;;) {
        if (!(g_ScanFlags2 & 0x1000)) {
            if (!fCreate) {
                PchPFile = 0;
            } else {
                pSbr->v1();
                PchUse();
                pSbr->v1();
            }
            g_ScanFlags &= ~0x2000u;
            currentTreeLife = LIFE_3;
            return;
        }
        if (name)
            break;
        e_token_t c;
        do {
            c = next_control();
        } while (c != 8);
        Token const* t = NEXT_TOKEN();
        if (t->m_type == T_IDENT && is_pragma((char*)t->m_id->m_name) == PRAGMA_hdrstop) {
            g_ScanFlags |= 0x2000;
            PchScanFname(fCreate ? &PchPFile : 0);
            if (!ParsePragma::checkAnyToken(T_EOD))
                NEXT_TOKEN();
            g_ScanFlags &= ~0x2000u;
            unsigned char* fin = PchFinalFileName;
            if (fCreate) {
                fin = PchPFile;
                if (!PchPFile) {
                    PchPFile = (unsigned char*)szDerivePchName((unsigned char*)Input_file);
                    fin = PchPFile;
                }
            }
            PchFinalFileName = fin;
            g_ScanFlags2 &= 0xff7fefff;
            continue;
        }
        skip_cnew();
    }
    // a name was given: scan the source for the matching #include
    for (;;) {
        e_token_t c = next_control();
        bool p = Prep;
        while (Prep = p, c != 7) {
            if (c == 6)
                define(false);
            c = next_control();
            p = Prep;
        }
        g_ScanFlags |= 0x800;
        Prep = false;
        Token const* t = NEXT_TOKEN();
        g_ScanFlags &= ~0x800u;
        Prep = p;
        unsigned char* inc;
        if (t->m_type == T_STRING) {
            if (t->m_str.m_flags & 1)
                ERR(0x7d2);
            inc = (unsigned char*)t->m_str.m_sz;
        } else if (t->m_type == T_SYSINCLUDE) {
            inc = SystemInclude(true);
            if (!inc)
                skip_cnew();
        } else {
            skip_cnew();
            ERR(0x7d6, "#include", Tokstrings_text[t->m_type]);
            currentTreeLife = LIFE_3;
            inc = (unsigned char*)"";
        }
        if (fStrCleanCmp(name, inc)) {
            unsigned char* fin = PchFinalFileName;
            if (fCreate) {
                fin = PchPFile;
                if (!PchPFile) {
                    PchPFile = (unsigned char*)szDerivePchName(name);
                    fin = PchPFile;
                }
            }
            PchFinalFileName = fin;
            g_ScanFlags2 &= 0xff7fefff;
        }
        if (!(g_ScanFlags2 & 0x1000)) {
            if (!fCreate) {
                PchPFile = 0;
            } else {
                pSbr->v1();
                PchUse();
                pSbr->v1();
            }
            g_ScanFlags &= ~0x2000u;
            currentTreeLife = LIFE_3;
            return;
        }
    }
}

// @ 0x10a14650
char* __fastcall szDerivePchName(unsigned char* path)
{
    static char* sz;
    char ext[8];
    char drive[8];
    char dir[0x300];
    char fname[0x300];
    strcpy(ext, ".pch");
    int cp = _getmbcp();
    _setmbcp(0);
    _splitpath_s((char const*)path, drive, 7, dir, 0x2fe, fname, 0x2fe, 0, 0);
    size_t cb = strlen(drive) + strlen(dir) + strlen(fname) + 6;
    if (sz)
        free(sz);
    char* p = (char*)malloc(cb);
    if (!p)
        fatal(FATAL_NOMEM);
    sz = p;
    _makepath_s(p, cb, drive, dir, fname, ext);
    _setmbcp(cp);
    return p;
}

// @ 0x10a14780
void __fastcall PchCreateFname(unsigned char* path)
{
    if (!PchPFile)
        PchPFile = (unsigned char*)szDerivePchName(path);
    PchFinalFileName = PchPFile;
}

// @ 0x10a147a0
// hdrstop["(" "name" ")"]: records the name in *pOut when it is still empty
// regs: pOut in ebx
void __fastcall PchScanFname(unsigned char** pOut)
{
    Token const* t = NEXT_TOKEN();
    if (t->m_type == T_EOD) {
        UNGET(t);
        return;
    }
    if (t->m_type == T_LPAREN) {
        g_ScanFlags |= 0x800;
        t = NEXT_TOKEN();
        g_ScanFlags &= ~0x800u;
        if (t->m_type == T_STRING) {
            Token const* p = TSS_peekToken(&tokenInputStack);
            while (p->m_type == T_STRING) {
                NEXT_TOKEN();
                str_concat((s_string*)&t->m_str, &p->m_str);
                p = TSS_peekToken(&tokenInputStack);
            }
            if (pOut && *pOut == 0) {
                unsigned char* s = (unsigned char*)_strdup(t->m_str.m_sz);
                while (isspace(*s) && (signed char)*s >= 0)
                    s++;
                unsigned char* e = TrimSpaces(s, 0);
                *e = '\0';
                *pOut = s;
            }
            t = NEXT_TOKEN();
            if (t->m_type == T_RPAREN)
                return;
        } else if (t->m_type == T_RPAREN) {
            return;
        }
    }
    ERR(0xb26);
    FlushToEndOfDirectiveToken(t);
}

// @ 0x10a148b0
// regs: list esi, iter edi
template<class T>
void __fastcall ListRemoveItem(s_list<T>* list, s_listIter<T>* it)
{
    unsigned short idx = it->m_idx;
    if (idx < list->m_count) {
        T* cur = list->m_items + idx;
        memmove(cur - 1, cur, (list->m_count - idx) * sizeof(T));
        it->m_idx--;
    }
    list->m_count--;
    list->m_items[list->m_count] = 0;
}
template void __fastcall ListRemoveItem<void*>(s_list<void*>*, s_listIter<void*>*);

// @ 0x10a14900
// regs: this esi
SaveAndRestoreMultibyteCodePage_t::SaveAndRestoreMultibyteCodePage_t(int)
{
    m_cp = _getmbcp();
    _setmbcp(0);
}

// @ 0x10a14920
void LifetimeStack::Push(lifetime_e life)
{
    Node* n = s_free;
    if (!n) {
        n = new (LIFE_0) Node;
        if (!n) {
            m_cur = LIFE_1;
            m_top = n;
            return;
        }
    } else {
        s_free = n->m_next;
    }
    n->m_saved = m_cur;
    n->m_next = m_top;
    m_cur = life;
    m_top = n;
}

// @ 0x10a14980
// regs: s in eax
char* __fastcall UTF8ToANSI(char const* s, lifetime_e life)
{
    int cb = (int)strlen(s) + 1;
    wchar_t* w = (wchar_t*)HeapManager::ActiveHeaps[2].AllocEven((cb * 2 + 3) & ~3u);
    UTF8ToUnicodeCch((unsigned char const*)s, -1, w, cb);
    return WToANSI((unsigned short const*)w, life);
}

// @ 0x10a149c0
// regs: w in ebx
char* __fastcall WToANSI(unsigned short const* w, lifetime_e life)
{
    static unsigned int acp = GetACP();
    int cb = (int)wcslen((wchar_t const*)w) * 2;
    char* out = (char*)HeapManager::ActiveHeaps[2].AllocEven((cb + 5) & ~3u);
    *out = '\0';
    WideCharToMultiByte(acp, 0, (LPCWSTR)w, -1, out, cb + 2, 0, 0);
    return out;
}

// @ 0x10a14a30
void __fastcall Id_t::markDeprecated(Id_t* id)
{
    id->m_flags |= ID_DEPRECATED;
}

// @ 0x10a14a40
// regs: this edx (the list), item ecx
void SavedMacroList_t::Remove(SavedMacro_t* item)
{
    SavedMacro_t* m = m_head;
    while (m && m != item)
        m = m->m_next;
    if (m->m_prev == 0)
        m_head = m->m_next;
    else
        m->m_prev->m_next = m->m_next;
    if (m->m_next)
        m->m_next->m_prev = m->m_prev;
}

// @ 0x10a14a80
// regs: on in eax
void BrowserStatus::SetOverallStatus(bool on)
{
    if (StunDepth == -1 && Current_function == 0) {
        if (pTheBrowserStatus->m_overall != on) {
            if (!on) {
                if (SourceBrowserNam)
                    pSbr->v4();
                pTheBrowserStatus->CompilerDisable();
                return;
            }
            if (!SourceBrowserNam) {
                WARN(1, 0xaf);
                return;
            }
            pTheBrowserStatus->CompilerEnable();
            pSbr->v6();
        }
    } else {
        WARN(1, 0xb1);
    }
}

// @ 0x10a14b00
// regs: this ebx
void WarningTable_t::PushState()
{
    if (m_cur->m_shared != 0) {
        WarnBlock* nb = (WarnBlock*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(WarnBlock));
        if (nb) {
            memcpy(nb->m_nibbles, m_cur->m_nibbles, sizeof(nb->m_nibbles));
            nb->m_level = m_cur->m_level;
            nb->m_shared = 0;
        }
        m_cur = nb;
    }
    WarnUndo* u;
    if (!g_freeUndo) {
        u = (WarnUndo*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(WarnUndo));
    } else {
        u = g_freeUndo;
        g_freeUndo = (WarnUndo*)(u->m_next & ~1u);
    }
    if (u) {
        u->m_next = (unsigned int)m_undo;
        u->m_data = m_cur->m_level;
        m_undo = u;
        return;
    }
    m_undo = 0;
}

// @ 0x10a14b80
// regs: this on the stack (first arg), n in ebx
void WarningTable_t::SetWarnLevel(WarningNumber num, warn_t level)
{
    unsigned int n = (unsigned int)num;
    if (m_undo) {
        unsigned int nib;
        unsigned char b = m_cur->m_nibbles[n >> 1];
        if ((n & 1) == 0)
            nib = b & 0xf;
        else
            nib = b >> 4;
        if (nib != (unsigned int)level) {
            WarnUndo* u;
            if (!g_freeUndo) {
                u = (WarnUndo*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(WarnUndo));
            } else {
                u = g_freeUndo;
                g_freeUndo = (WarnUndo*)(u->m_next & ~1u);
            }
            if (!u) {
                m_undo = 0;
            } else {
                u->m_next = (unsigned int)m_undo | 1;
                u->m_data = (nib << 28) | n;
                m_undo = u;
            }
        }
    }
    if (m_cur->m_shared != 0) {
        WarnBlock* nb = (WarnBlock*)HeapManager::ActiveHeaps[0].AllocEven(sizeof(WarnBlock));
        if (nb) {
            memcpy(nb->m_nibbles, m_cur->m_nibbles, sizeof(nb->m_nibbles));
            nb->m_level = m_cur->m_level;
            nb->m_shared = 0;
        }
        m_cur = nb;
    }
    unsigned char* p = &m_cur->m_nibbles[n >> 1];
    if ((n & 1) == 0)
        *p = *p ^ ((*p ^ (unsigned char)level) & 0xf);
    else
        *p = (unsigned char)((unsigned char)level << 4 | (*p & 0xf));
    if (n > 699 && n < 1000) {
        if (n <= g_minWarn)
            g_minWarn = n;
        if (g_maxWarn <= n)
            g_maxWarn = n;
    }
}
