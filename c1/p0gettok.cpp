// p0gettok.obj: the C front end's token source: character scanner entry (GetTokenFromCurrentChar), the declaration
// specifier gatherer (LexerTypeGatherer), yylex, token streams and a few Symbol_t/Type_t accessors.
// c1.dll 0x10a01d90-0x10a06072 (+ a static initializer at 0x10a6e090), 63 rows. Status: src/c1/p0gettok.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
// c1.h's TokenStreamStack (just a Position) is too small for this module: rename it for the include, then declare the
// real class below.
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack

#define C1_FILE "p0gettok.c"

/* local declarations: to merge into the shared headers */

enum e_token_t { TOK_NONE = 0 };
enum e_bclass { BCLASS_NONE = 0 };
enum CAttributeUsage_e { CAUSAGE_NONE = 0 };
enum StringType_e { STRTYPE_NARROW = 0, STRTYPE_WIDE = 1 };
enum class_type_e { CLASSTYPE_NONE = 0 };
enum PchXResCode_t { PCHXRES_NONE = 0 };
enum PchXState_t { PCHXSTATE_NONE = 0 };
enum PushMode { PUSHMODE_NONE = 0 };
enum WarningNumber { WARNING_NONE = 0 };

#define LIFE_INHERIT ((lifetime_e)7)                 // "the stream's own lifetime" (TokenStream +0x30)

#define ERR(n, ...) error((ErrorNumber)(n), ##__VA_ARGS__)
#define WARN(l, n, ...) warning((l), (WarningNumber)(n), ##__VA_ARGS__)
#define FATAL(n) fatal((FatalNumber)(n))

class Symbol_t;
class Type_t;
class Token;
class TokenStream;
class SymbolTableManager_t;
struct Id_t;
struct s_defn;
struct FoundSymbol_t;
struct s_string;

// Storage class / declspec attributes gathered for one declaration (0x18 bytes). Bits [I].
struct class_t {
    unsigned int m_flags;                            // +0x00 low 3 bits storage class; 0x4000 .. 0x100000 attrs; 8 = error seen
    Symbol_t* m_seg;                                 // +0x04 allocate() segment (flag 0x400000)
    unsigned short m_align;                          // +0x08 align(n)
    unsigned short m_pad0a;
    Id_t* m_deprecated;                              // +0x0c deprecated("text")
    unsigned int m_flags2;                           // +0x10 bytes: bit1 .. bit5 = decl attrs, 0x100.. = +0x11 attrs
    unsigned int m_flags3;                           // +0x14 0x1000 .. 0x20000 = thread/naked-like attrs
    void SegmentInfo(Symbol_t* seg);                 // 0x10a05580 (in eax,ecx)
};
C1_SIZE(class_t, 0x18);

struct Id_t {
    unsigned int m_unk0;
    char* m_name;                                    // +0x04
    unsigned int m_flags;                            // +0x08 0x10000 hard keyword, 0x800000 declspec, 0x8000000 deprecated
    s_defn* m_defn;                                  // +0x0c macro definition
    unsigned short m_tok;                            // +0x10 token number / declspec index
};

struct s_string {                                    // string token value (token +8)
    char* m_text;                                    // +0x00
    unsigned long m_flags;                           // +0x04 0x10000 = wide
};

class Type_t {                                       // [I]
public:
    unsigned short m_flags;                          // +0x00 0x10f/0x103 array, 0x100 derived, 0x200/0x400/0x600 udt bits
    unsigned short m_quals;                          // +0x02 0x7e0 = cv/ptr qualifiers
    Type_t const* m_base;                            // +0x04
    Symbol_t* m_tag;                                 // +0x08 when m_flags & 0x400
    bool isQualified(unsigned short q) const;        // 0x10a05dd0
    unsigned short getQualifiers() const;            // 0x10a05e10
    Type_t const* getFirstNonArrayType() const;      // 0x10a05e40
    Type_t const* getMostBasicType() const;          // 0x10a05e80 (in eax)
    bool isUDT() const;                              // 0x10a05ea0 (in eax)
    Symbol_t* getCSUTag() const;                     // 0x10a05fa0 (in eax)
    Type_t const* getTypeAddQualifiers(unsigned short q) const;   // other module
};

typedef void (SymbolTableManager_t::*EnterFn)(Symbol_t*) const;

struct DepBucket {                                   // Dictionary bucket of the deprecated-text table
    DepBucket* m_next;
    Symbol_t const* m_key;
    Id_t* m_val;
};
struct DepDict {
    unsigned long m_unk0;
    unsigned long m_nBuckets;                        // +0x04
    DepBucket** m_buckets;                           // +0x08
};
struct SegDict;

class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits kind (10 = typedef/tag-ish, 4 = class); 0x40 deprecated
    unsigned char m_f1;                              // +0x01 bit 2
    unsigned char m_f2;                              // +0x02 bit 0 defined, bit 2 has an alignment
    unsigned char m_pad3;
    unsigned char m_unk04[4];
    Id_t* m_id;                                      // +0x08
    unsigned char m_unk0c[4];
    void* m_attrs;                                   // +0x10 list of {5, next, align}
    Position m_pos;                                  // +0x14 where defined
    Type_t* m_type;                                  // +0x18
    unsigned int m_key : 24;                         // +0x1c key for the side tables
    unsigned int m_keyHi : 8;
    unsigned int m_flags20;                          // +0x20 low 3 bits storage class (7 = typedef); 0x10000/0x20000
    unsigned char m_unk24[0x0a];
    unsigned short m_f2e;                            // +0x2e bit 12

    void AttachStorageClassToTag(class_t const& cls, class_t* pcls);   // 0x10a02440 (in eax,ecx)
    bool IsRCAED() const;                            // 0x10a05e60 (in eax)
    bool IsTypedef() const;                          // 0x10a05fc0 (in eax)
    void put_align(unsigned short align);            // 0x10a05ec0 (in ebx)
    void TextForDeprecated(Id_t* id);                // 0x10a05ff0
    Id_t* TextForDeprecated() const;                 // 0x10a06020 (in esi)
    Symbol_t* SegmentInfo() const;                   // 0x10a06060 (in eax)
    void IncrementRefCount();                        // other module
};

class SymbolTableManager_t {
public:
    void* m_unk0;
    void** m_pScope;                                 // +0x04 object whose vtable slot 1 enters a symbol
    unsigned char m_unk08[0x201];
    bool m_f209;                                     // +0x209
    void EnterSymbolInCurrentScope(Symbol_t* sym) const;   // 0x10a05fe0 (in ecx)
    Symbol_t* GetSegment(Id_t* id) const;            // other module
    FoundSymbol_t* GetSymbol(Id_t* id) const;        // other module
};
extern SymbolTableManager_t* CurSymTab;              // 0x10a8a5e0 PchS+0xf0

struct FoundSymbol_t {
    Symbol_t* m_sym;
};

union s_lextype {                                    // token value (token +8); Token::tmpValueme scratch copy
    unsigned long dw[10];
    TokenStream* m_stream;
    Symbol_t* m_sym;
    struct {                                         // identifier / type tokens
        class_t cls;                                 // +0x00
        Type_t const* type;                          // +0x18
        Symbol_t* sym;                               // +0x1c
        unsigned long u20;                           // +0x20
    } typeTok;
    struct {                                         // qualifier-only token (0xa6)
        unsigned short quals;                        // +0x00
        unsigned short pad;
        class_t cls;                                 // +0x04
    } qualTok;
};

class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00
    int m_unk4;
};

class Token : public SAClass<Token, 1> {
public:
    int m_kind;                                      // +0x00
    int m_unk4;
    union {                                          // +0x08 variable size (Tokstrings_size[kind] bytes)
        struct { Id_t* m_id; Position m_pos; } ident;
        struct { Symbol_t* m_sym; } sym;
        s_string str;
        struct {                                     // 0xc9 / 0x7a / 0x86 type tokens
            class_t cls;                             // +0x08
            Type_t const* type;                      // +0x20
            Symbol_t* sym;                           // +0x24
            unsigned long u28;                       // +0x28
        } typeTok;
        unsigned long dw[10];
    };
    static LifetimeStack tokenLife;                  // 0x10a9c8b0
    static s_lextype tmpValueme;                     // 0x10a9c8b8
};

// Tokens are allocated with their real size (Tokstrings_size[kind] + 8, 4-aligned), not sizeof(Token): the pool takes
// the size from its caller. 0x10a05cf0 (in eax = life, edi = cb)
template<> void* __fastcall SAClass<Token, 1>::operator new(size_t cb, lifetime_e life)
{
    if (life == LIFE_0) {
        VirtualHeap::SubAllocator& a = m_allocator;
        char* p;
        if (a.m_left < cb) {
            unsigned int pages = (cb - 1) / systemInfo.dwPageSize + 1;
            if (a.m_minPages > pages)
                pages = a.m_minPages;
            p = (char*)a.m_heap->GetAlignedPages(pages, &a.m_left);
        } else {
            p = a.m_cur;
        }
        a.m_cur = p + cb;
        a.m_left -= cb;
        return p;
    }
    return HeapManager::ActiveHeaps[life].AllocEven(cb);
}

// Token buffers: 31 tokens and a link (0x80 bytes)
class TokenBuffer {
public:
    TokenBuffer() : m_next(0) {}
    TokenBuffer* m_next;                             // +0x00
    Token const* m_tok[0x1f];                        // +0x04
    TokenBuffer* getNextBuffer(int& idx, lifetime_e life);   // 0x10a05720 (in eax,esi,edi)
    void pushToken(int& idx, Token const* t);        // 0x10a05800 (in ecx,edx)
};
C1_SIZE(TokenBuffer, 0x80);

struct TokenBufferHandle {                           // a position in a buffer chain (12 bytes)
    TokenBuffer* m_buf;                              // +0x00
    int m_idx;                                       // +0x04
    lifetime_e m_life;                               // +0x08
    Token const* peekToken();                        // 0x10a05790
};

class TokenStream {                                  // 0x40 bytes
public:
    TokenStream(lifetime_e life, bool f);            // 0x10a05660 (in eax,esi,edi)
    virtual Token const* getTokenWorker();           // slot 0, 0x10a056e0
    virtual Token const* peekToken();                // slot 1, 0x10a05780
    virtual void pushToken(Token const* t);          // slot 2, 0x10a057f0
    virtual void saveToken(Token const* t);          // slot 3, 0x10a05960
    virtual void unsaveToken();                      // slot 4
    virtual void CleanUpStream();                    // slot 5, 0x10a05990
    virtual int GetStreamKind();                     // slot 6 (2 = injected text)
    virtual void rewind();                           // slot 7, 0x10a059b0
    virtual ~TokenStream();                          // slot 8
    Position m_posA;                                 // +0x04 position given to the input stack while this is on it
    Position m_posB;                                 // +0x08
    TokenBuffer* m_head;                             // +0x0c start of the chain (rewind copies these 3 to m_read)
    int m_headIdx;                                   // +0x10
    lifetime_e m_headLife;                           // +0x14
    TokenBufferHandle m_read;                        // +0x18
    TokenBufferHandle m_write;                       // +0x24
    lifetime_e m_life;                               // +0x30
    unsigned char m_flags;                           // +0x34 bit 0 [I], bit 2 = pop on fpop
};

struct StreamNode {                                  // 0x14 bytes: one stacked stream
    TokenStream* m_stream;                           // +0x00
    StreamNode* m_next;                              // +0x04
    Position m_pos;                                  // +0x08 the stack's position to restore
    int m_flag;                                      // +0x0c
    void (__fastcall* m_cleanup)(void);              // +0x10
};

class TokenStreamStack {                             // replaces c1.h's one-field class
public:
    Position m_pos;                                  // +0x00
    StreamNode* m_top;                               // +0x04
    void newTOS(lifetime_e life, bool f);            // 0x10a05610 (in eax; this = &tokenOutputStack)
    bool IsInjectedTextStream() const;               // 0x10a05c70
    TokenStream* popStream();                        // 0x10a05c90
    Token const* getToken();                         // other module
    Token const* peekToken();                        // other module
    void pushStream(TokenStream* s, lifetime_e life, PushMode mode, void (__fastcall* cleanup)(void),
                    Position const& pos);            // other module
};
extern TokenStreamStack tokenInputStack;             // 0x10abb560
extern TokenStreamStack tokenOutputStack;            // 0x10abb558

class SBR {                                          // source browser
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3();
    virtual void v4(); virtual void v5(); virtual void v6();
    virtual void NoteSymbol(Symbol_t* sym);          // slot 7
};
extern SBR* pSbr;                                    // 0x10a8bdac
struct IncrParseMgr;
extern IncrParseMgr* pIPM;                           // 0x10aa4ac4

// An elaborated type specifier / class head being parsed (a stack object of mf_LexerGetCESU; 0x34 bytes)
struct ParseCESUHead {
    Id_t* m_id;                                      // +0x00
    Symbol_t* m_sym;                                 // +0x04
    Token const* m_tok;                              // +0x08
    unsigned short m_bt;                             // +0x0c class/struct/union/enum
    unsigned short m_pad0e;
    class_t m_cls;                                   // +0x10
    class_t* m_pcls;                                 // +0x28 the gatherer's class_t
    EnterFn m_enter;                                 // +0x2c
    bool m_f30;                                      // +0x30
    bool m_f31;                                      // +0x31
    Token const* AddDeclaration(Token const* tok, bool f);        // 0x10a02570 (in edi)
    Token const* AddDefinition(Token const* tok);                 // 0x10a026c0 (in esi)
    Symbol_t* DefineEsuInTable(Id_t* id, unsigned short bt, EnterFn* pEnter, class_type_e ct);   // other module
};
C1_SIZE(ParseCESUHead, 0x34);

// The declaration-specifier gatherer: one lives on the stack of yylex / LexerGatherType (0x50 bytes, zeroed).
class LexerTypeGatherer {
    LTCG_ROOTS;
    friend Token const* __fastcall LexerGatherType(Token const* t);
    friend Token const* __fastcall yylex(void);
    int m_state;                                     // +0x00 0 = go on, 1 = done, 2 = return m_tok as it is
    Token const* m_tok;                              // +0x04 token being looked at
    Type_t const* m_resType;                         // +0x08 combined type
    int m_nTok;                                      // +0x0c tokens consumed
    Token const* m_retTok;                           // +0x10 token made by mf_MakeReturnToken
    int m_unk14;
    class_t m_cls;                                   // +0x18 storage class / attributes
    bool m_fSawStorage;                              // +0x30 a storage class or declspec was seen
    unsigned char m_pad31[3];
    Type_t const* m_type;                            // +0x34 type from a typedef name / class head
    Symbol_t* m_sym;                                 // +0x38 that name's symbol
    bool m_fFromClassHead;                           // +0x3c
    unsigned char m_pad3d[3];
    unsigned long m_u40;                             // +0x40
    unsigned short m_btype;                          // +0x44 builtin type bits gathered (char/short/int/...)
    unsigned short m_quals;                          // +0x46 const/volatile/...
    bool m_b48;                                      // +0x48
    bool m_b49;                                      // +0x49
    bool m_b4a;                                      // +0x4a
    unsigned char m_pad4b;
    int m_x4c;                                       // +0x4c

    bool GotAnyTypeSpecifier();                      // 0x10a02840 (in eax)
    void HandleClassHead();                          // 0x10a02860 (in eax)
    void HandleElabTypeSpecifier();                  // 0x10a028c0 (in eax)
    void HandleQualifier();                          // 0x10a029f0 (in esi)
    void HandleBuiltinTypeSpecifier();               // 0x10a02a40 (in eax)
    bool HandleId();                                 // 0x10a02dc0 (in esi)
    Type_t const* mf_ExpandTypeSym();                // 0x10a02e60 (in eax)
    Token const* mf_LexerGetCESU(unsigned short bt); // 0x10a02ed0
    void mf_CombineTypeParts();                      // 0x10a03030 (in eax)
    Token const* mf_MakeReturnToken(e_token_t kind); // 0x10a03160 (in eax, esi)
    Token const* mf_GatherTheType();                 // 0x10a03270 (this on the stack)
};
C1_SIZE(LexerTypeGatherer, 0x50);

struct LabelInfo {                                   // token 0x4f's value [I]
    unsigned long m_first;                           // +0x00
    unsigned char m_unk04[8];
    void* m_data;                                    // +0x0c
};

struct DeclspecEntry {                               // 16 bytes each, indexed by Id_t::m_tok [I]
    int m_kind;                                      // +0x00 storage class code handed to CheckStorageClass
    int m_unk4;
    unsigned char m_fHasArgs;                        // +0x08
    unsigned char m_pad[7];
};
extern DeclspecEntry DeclspecTable[];                // 0x10a7cc1c

struct SegHolder {                                   // reached through PchS +0x3c / +0x40
    unsigned char m_unk[8];
    Symbol_t* m_seg;                                 // +0x08
};
struct PchS_s {
    unsigned char m_unk[0x3c];
    SegHolder** m_ppDataSeg;                         // +0x3c 0x10a8a52c
    SegHolder** m_ppCodeSeg;                         // +0x40 0x10a8a530
    unsigned char m_unk44[0x50];
    Type_t const* m_typeInt;                         // +0x94 0x10a8a584
};
extern PchS_s PchS;                                  // 0x10a8a4f0
struct PchC_s {                                      // only the bytes read here
    unsigned char m_unk0[4];
    bool m_fFlag4;                                   // +0x04 0x10a8b2ec (nonzero: // comments, digraphs left alone)
    unsigned char m_unk5[0x36];
    bool m_f3b;                                      // +0x3b
    bool m_f3c;                                      // +0x3c
    unsigned char m_pad3d;
    bool m_f3e;                                      // +0x3e
    bool m_f3f;                                      // +0x3f
};
extern PchC_s PchC;                                  // 0x10a8b2e8

extern unsigned int LexState;                        // 0x10a8af8c  scanner/gatherer state bits
extern unsigned int LexState2;                       // 0x10a8af90
extern unsigned int LexState3;                       // 0x10a8af94
extern bool EofTokenSent;                            // 0x10a8c9ec
extern bool AtEndOfInput;                            // 0x10a8c9ed
extern unsigned long NextKey;                        // 0x10a8af64
extern s_dict_t* AlignDict;                          // 0x10a8ad58
extern DepDict* DeprecatedDict;                      // 0x10a8ad40
extern SegDict* SegmentDict;                         // 0x10a8ad3c
extern Position DefaultPosition;                     // 0x10a8b2b4
extern Symbol_t* DefaultDataSeg;                     // 0x10a8a65c
extern Symbol_t* DefaultCodeSeg;                     // 0x10a8a660
extern Token* HardToken[];                           // 0x10a8a668 one preallocated token per hard token number
extern unsigned char Tokstrings_isHardToken[];       // table in rdata
extern unsigned char Charmap[256];                   // 0x10a8be10 character classes
extern unsigned char RecursiveParseFlags[];          // 0x10aa52e0 indexed by ParenDepth
extern int ParenDepth;                               // 0x10aa52dc
extern int BrackDepth, CurlyStackDepth, SizeofDepth, UnEvaluatedExpressionDepth, AssumeDepth, StunDepth, Fdepth;
extern bool Prep, Cflag;
extern unsigned char BlockScope;
extern char* SourceBrowserExt;
extern char* SourceBrowserNam;
extern Id_t* pCurId;                                 // 0x10ab5f44
extern Symbol_t* Current_function;                   // 0x10ab5f40
extern _iobuf* I_Eoutput;                            // 0x10ab5f60
extern PchXState_t PchXState;                        // 0x10ab66f0
extern unsigned char* Reuse_1;                       // 0x10ab1d60 (really a small buffer: 'Reuse_1' bytes)
extern enum e_token_t const Tokstrings_token[];      // category of each token number
extern unsigned int const Tokstrings_optype[];
extern unsigned int const Tokstrings_size[];
extern char const* Tokstrings_text[];
extern Position CurlyStack[128];                     // 0x10abb308 (initialized by 0x10a6e090)
class CAttributeInfo;
extern CAttributeInfo* CAttributeForThisDepth[];     // 0x10aa4ad8
extern int zgDepth;                                  // 0x10a8a3c8

// functions of other modules
Id_t* __fastcall GetIdForString(char const* s);                                            // 0x10a06de0
void __fastcall str_concat(s_string* acc, s_string const* more);
unsigned int __fastcall check_mods(unsigned int a, unsigned int b);
char const* __fastcall ZgBTName(unsigned short bt);                                        // 0x10a45470
unsigned int __fastcall ZgStorageClass(class_t cls);
char* __fastcall RedeemZG(unsigned int h);
void __fastcall DeallocZG(unsigned int h);
void __fastcall DeallocAllZGbuffs(void);
Symbol_t* __fastcall ReferenceEsu(Id_t* id, unsigned short bt, EnterFn* pEnter, class_type_e ct);   // 0x10a24ca0
Symbol_t* __fastcall CheckEsu(Symbol_t* sym, unsigned short bt, class_type_e ct);          // 0x10a24c50
Symbol_t* __fastcall DefineTagSymbol(Symbol_t* sym, unsigned short bt, class_type_e ct);   // 0x10a24740
Token const* __fastcall MakeTypeToken(e_token_t kind, Type_t const* type, class_t* cls, Symbol_t* sym, EnterFn enter);
Type_t const* __fastcall yyCookType(unsigned short a, unsigned short b);
void __fastcall ReportDeprecated(Symbol_t* sym, Position pos);
Token const* __cdecl SkipToToken(Token const* t, ...);
Token const* __fastcall gather_l_pragma(void);
Token const* __fastcall HandleDirective(Token const* t);
CAttributeUsage_e __fastcall GetCAttributeTarget(Id_t* id);
Token const* __fastcall can_expand(s_defn* d);
Token const* __fastcall prep_pragma(bool f);
Token const* __fastcall GetTokenForDisabledKeyword(Id_t* id);
char* __fastcall GetDeclspecName(int n);
void __fastcall yyDoAtEndOfAllParsing(void);
bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
bool __fastcall IsCompleteUCN(void);
unsigned int __fastcall GetMultiByteId(void);
bool __fastcall GetId(void);
void __fastcall fe_fputc(int ch, FILE* f);
int __fastcall checknl(void);
int __fastcall io_eob(void);
int __fastcall fpop(void);
int __fastcall handle_eos(void);
int __fastcall iTrigraphEOS(void);
PchXResCode_t __fastcall PchX(void);
Token const* __fastcall CurrentPositionToken(lifetime_e life);
void __fastcall str_const(StringType_e type, char delim);
Token const* __fastcall char_const(int wide, unsigned char* buf, unsigned short cch);
void __fastcall PreprocessString(unsigned char delim, StringType_e type);
Token const* __fastcall getnum(unsigned char c, int cls);
Token const* __fastcall get_real(unsigned char* buf);
int __fastcall get_prep_num(unsigned char* buf);
void __fastcall skip_cnew(void);
Token const* __fastcall do_newline(void);
unsigned char __fastcall get_non_eof_rare(unsigned char c);
void __fastcall DumpSlashComment(void);
void __fastcall DumpStarComment(void);
void __fastcall skip_NLonly(void);
void __fastcall handle_star_comment(void);
Symbol_t* __fastcall SegDictValueAtKey(SegDict* d, unsigned long key);                     // template instance
DepDict* __fastcall NewDepDict(lifetime_e life);                                           // dict_new<...>
DepBucket* __fastcall DepDictFindBucket(DepDict* d, Symbol_t const* key, bool create);     // FindBucket

// prototypes for functions of this module used before their definitions
void __fastcall EmitDigraphWarnings(char* s);
void __fastcall LexerParseDeclspec(class_t* cls);
void __cdecl CheckStorageClass(class_t* cls, e_bclass sc, e_token_t kind, ...);
bool __fastcall HandleId(bool f, s_defn* d, Token const** out);
void __fastcall PostProcess_fpop(void);
Token const* __fastcall LexerResolveIdentifierWorker(Token const* unused1, unsigned int unused2, bool* ptok);
Token const* __fastcall LexerGatherType(Token const* t);
int __fastcall SkipComment_Cxx(void);
int __fastcall SkipComment_C(void);
int __fastcall checkop(unsigned char c);
unsigned char __fastcall get_non_eof(void);
bool __fastcall IsBeginningOfUnicodeCharacter(unsigned char c);
Token* __fastcall AllocToken(e_token_t t, Id_t* id, lifetime_e life);
Token* __fastcall AllocToken(e_token_t t, CAttributeUsage_e u, lifetime_e life);
Token* __fastcall AllocToken(e_token_t t, lifetime_e life, s_lextype const& v);
unsigned long __fastcall new_key(void);

// Hard token number of the preallocated token at a given address (HardToken[] starts at 0x10a8a668)
#define HT(va) (HardToken[((va) - 0x10a8a668) / 4])

// Calls through a stream's vtable on top of an input/output stack (Ghidra: (**(code**)(*DAT_10abb564 + 8))(tok))
static __forceinline void UngetToken(Token const* t) { tokenInputStack.m_top->m_stream->pushToken(t); }
static __forceinline void SaveOutputToken(Token const* t) { tokenOutputStack.m_top->m_stream->saveToken(t); }
static __forceinline void IPMNoteStorageClass()      // IncrParseMgr vtable slot 40
{
    void** vt = *(void***)pIPM;
    ((void (__thiscall*)(IncrParseMgr*))vt[0xa0 / 4])(pIPM);
}

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------- scanner helper
// Next character class after an operator's first character, riding over end-of-buffer markers. Returns -1 when the
// input really ended (Current_char is then one past the character that ended it, as the caller's unget expects).
static int ReadOpClass()
{
    for (;;) {
        unsigned char c = *Current_char++;
        int k = Charmap[c];
        if (k != 0)
            return k;
        if (tokenInputStack.IsInjectedTextStream() && *Current_char == 'I')
            return -1;
        int r = handle_eos();
        if ((r & 0xffffff8f) == 0) {
            if (r & 0x20)
                Current_char++;
            return -1;
        }
    }
}

// @ 0x10a01d90
void __fastcall EmitDigraphWarnings(char* s)
{
    char const* digraph;
    switch (*s) {
    case '#': digraph = "%:"; break;
    case '[': digraph = "<:"; break;
    case ']': digraph = ":>"; break;
    case '{': digraph = "<%"; break;
    case '}': digraph = "%>"; break;
    default:
        return;
    }
    if (PchC.m_fFlag4) {
        WARN(1, 0x274, digraph, s);
        return;
    }
    WARN(4, 0x275, digraph, s);
}

// @ 0x10a01e70
void __fastcall InitHardTokens(void)
{
    for (int i = 1; i < 0x1b2; i++) {
        if (Tokstrings_isHardToken[i] == 0) {
            HardToken[i] = 0;
        } else {
            unsigned int cb = (Tokstrings_size[i] + 0xb) & ~3u;
            Token* t = (Token*)SAClass<Token, 1>::operator new(cb, LIFE_0);
            if (t) {
                t->m_kind = i;
                t->dw[0] = i;
            }
            HardToken[i] = t;
        }
    }
}

// @ 0x10a01f10
// regs: cls on the stack; ecx = 0 for CheckStorageClass's storage class
void __fastcall LexerParseDeclspec(class_t* cls)
{
    Token const* t = tokenInputStack.getToken();
    if (t->m_kind != 0x34) {                         // '('
        ERR(0x806, 0x4c, t->m_kind);
        UngetToken(t);
        cls->m_flags |= 8;
        return;
    }
    t = tokenInputStack.getToken();
    if (t->m_kind == 0x35)                           // ')'
        return;
    do {
        if (t->m_kind != 0x10) {                     // ','
            Id_t* id;
            if (t->m_kind == 2) {
                id = t->ident.m_id;
            } else {
                id = GetIdForString(Tokstrings_text[t->m_kind]);
                if ((id->m_flags & 0x10000) == 0) {
                    // not a declspec word: skip to the matching ')'
                    ERR(0x80b, 0x4c, t->m_kind);
                    cls->m_flags |= 8;
                    int depth = 1;
                    for (;;) {
                        switch (t->m_kind) {
                        case 0x34:
                            depth++;
                            t = tokenInputStack.getToken();
                            break;
                        case 0x35:
                            depth--;
                            if (depth == 0)
                                return;
                            // fall through
                        default:
                            t = tokenInputStack.getToken();
                            break;
                        case 0x36:
                        case 0xfb:
                            UngetToken(t);
                            return;
                        }
                    }
                }
            }
            if ((id->m_flags & 0x800000) == 0) {
                ERR(0x9b5, id);
            } else {
                unsigned int idx = id->m_tok;
                if ((id->m_flags & 0x10000) != 0) {
                    CheckStorageClass(cls, BCLASS_NONE, (e_token_t)idx);
                } else if (DeclspecTable[idx].m_kind == 2) {
                    CheckStorageClass(cls, BCLASS_NONE, (e_token_t)0x86);
                } else if (DeclspecTable[idx].m_kind == 0x17) {            // deprecated("text")
                    t = tokenInputStack.peekToken();
                    if (t->m_kind == 0x34) {
                        tokenInputStack.getToken();
                        t = tokenInputStack.getToken();
                        if (t->m_kind != 3) {
                            ERR(0x80b, 0x4c, t->m_kind);
                            goto bad_declspec;
                        }
                        s_string* acc = (s_string*)&t->str;
                        unsigned long wide = acc->m_flags;
                        t = tokenInputStack.getToken();
                        while (t->m_kind == 3) {
                            str_concat(acc, &t->str);
                            t = tokenInputStack.getToken();
                        }
                        Id_t* text = 0;
                        if ((wide & 0x10000) == 0)
                            text = GetIdForString(acc->m_text);
                        if (cls->m_deprecated == 0)
                            cls->m_deprecated = text;
                        CheckStorageClass(cls, BCLASS_NONE, (e_token_t)0x17);
                        if (t->m_kind != 0x35) {
                            ERR(0x80b, 0x73, Tokstrings_text[t->m_kind]);
                            cls->m_flags |= 8;
                        }
                    } else {
                        CheckStorageClass(cls, BCLASS_NONE, (e_token_t)0x17);
                    }
                } else if (DeclspecTable[idx].m_fHasArgs == 0) {
                    CheckStorageClass(cls, BCLASS_NONE, (e_token_t)DeclspecTable[idx].m_kind);
                } else if (DeclspecTable[idx].m_kind == 8) {               // allocate("segment")
                    t = tokenInputStack.getToken();
                    if (t->m_kind != 0x34) {
                        ERR(0x80b, 0x73, Tokstrings_text[t->m_kind]);
                        goto bad_declspec;
                    }
                    t = tokenInputStack.getToken();
                    if (t->m_kind != 3) {
                        ERR(0x80b, 0x4c, t->m_kind);
                        goto bad_declspec;
                    }
                    char const* name = t->str.m_text;
                    Symbol_t* seg;
                    if (strcmp(name, "_DATA") == 0) {
                        seg = (*PchS.m_ppDataSeg)->m_seg;
                        if (seg == 0)
                            seg = DefaultDataSeg;
                    } else if (strcmp(name, "_CODE") == 0) {
                        if (Current_function == 0 || (Current_function->m_flags20 & 0x400000) == 0) {
                            seg = (*PchS.m_ppCodeSeg)->m_seg;
                            if (seg == 0)
                                seg = DefaultCodeSeg;
                        } else {
                            seg = Current_function->SegmentInfo();
                        }
                    } else {
                        Id_t* sid = GetIdForString(name);
                        seg = CurSymTab->GetSegment(sid);
                        if (seg == 0) {
                            ERR(0x925, name);
                            cls->m_flags |= 8;
                        }
                    }
                    CheckStorageClass(cls, BCLASS_NONE, (e_token_t)8, seg);
                    t = tokenInputStack.getToken();
                    if (t->m_kind != 0x35) {
                        ERR(0x80b, 0x73, Tokstrings_text[t->m_kind]);
                        cls->m_flags |= 8;
                    }
                } else {                                                   // align(n)
                    t = tokenInputStack.getToken();
                    if (t->m_kind == 0x34) {
                        t = tokenInputStack.getToken();
                        if (t->m_kind != 0x21) {
                            ERR(0x80b, 0x4c, t->m_kind);
                            goto bad_declspec;
                        }
                        if ((*(unsigned short*)t->dw[0] & 0x10) != 0) {    // an integer constant
                            unsigned short n = *(unsigned short*)((char*)t + 0x10);
                            if ((n & (n - 1)) != 0)
                                ERR(0x928, n);
                            if (n == 0 || n > 0x2000)
                                ERR(0x929, n);
                            CheckStorageClass(cls, BCLASS_NONE, (e_token_t)0x12, (Symbol_t*)(unsigned int)n);
                            t = tokenInputStack.getToken();
                            if (t->m_kind != 0x35) {
                                ERR(0x80b, 0x73, Tokstrings_text[t->m_kind]);
                                cls->m_flags |= 8;
                            }
                            goto next_item;
                        }
                        ERR(0x80a);
                    } else {
                        ERR(0x80b, 0x73, Tokstrings_text[t->m_kind]);
                    }
                bad_declspec:
                    cls->m_flags |= 8;
                    SkipToToken(t, 0x35, 0x86);
                }
            }
        }
    next_item:
        t = tokenInputStack.getToken();
    } while (t->m_kind != 0x35);
}

// @ 0x10a02440
// regs: cls eax, this ecx, pcls on the stack
void Symbol_t::AttachStorageClassToTag(class_t const& cls, class_t* pcls)
{
    if ((cls.m_flags & 0x30000) != 0) {
        m_flags20 = m_flags20 ^ (((cls.m_flags >> 16 & 1) << 16 ^ m_flags20) & 0x10000);
        m_flags20 = m_flags20 ^ (((cls.m_flags >> 17 & 1) << 17 ^ m_flags20) & 0x20000);
    }
    if ((cls.m_flags2 & 0x100) != 0) {
        m_kind |= 0x40;
        Id_t* text = TextForDeprecated();
        if (text != cls.m_deprecated && text == 0)
            TextForDeprecated(cls.m_deprecated);
    }
    if ((cls.m_flags3 & 0x1000) != 0 || (cls.m_flags & 0x8000) != 0 || (cls.m_flags & 0x4000) != 0 ||
        (cls.m_flags & 0x400000) != 0 || (cls.m_flags & 0x100000) != 0) {
        zgDepth++;
        unsigned int h = ZgStorageClass(cls);
        char* text = RedeemZG(h);
        DeallocZG(h);
        WARN(1, 0x26, text);
        DeallocAllZGbuffs();
    }
    if (pcls != 0 && pcls->m_align != 0 && (m_type->m_flags & 0x200) != 0) {
        WARN(1, 0x149, 0xc6);
        pcls->m_align = 0;
    }
}

// @ 0x10a02570
// regs: this edi, tok on the stack
Token const* ParseCESUHead::AddDeclaration(Token const* tok, bool f)
{
    Symbol_t* old = m_sym;
    Symbol_t* sym;
    if (old == 0) {
        if (m_id == 0) {
            ERR(0x91c, ZgBTName(m_bt));
            m_id = *(Id_t**)0x10a8ae84;              // the "<anonymous>" id (DAT_10a8ae84)
        }
        m_enter = &SymbolTableManager_t::EnterSymbolInCurrentScope;
        if (StunDepth < 0 || tok->m_kind != 0x36)
            m_sym = ReferenceEsu(m_id, m_bt, &m_enter, CLASSTYPE_NONE);
        else
            m_sym = ReferenceEsu(m_id, m_bt, &m_enter, CLASSTYPE_NONE);
    } else {
        sym = CheckEsu(old, m_bt, CLASSTYPE_NONE);
        if (sym != 0 && SourceBrowserNam != 0 && (BlockScope == 0 || SourceBrowserExt != 0))
            pSbr->NoteSymbol(sym);
        m_sym = sym;
    }
    sym = m_sym;
    if (sym != 0 && (sym->m_kind & 0x1f) == 10 && (sym->m_flags20 & 7) == 7) {     // a typedef: use its tag
        Type_t* ty = sym->m_type;
        m_sym = (ty->m_flags & 0x400) ? ty->m_tag : 0;
    }
    if (m_sym == 0) {
        char const* name;
        if (old == 0)
            name = "<Unknown>";
        else
            name = old->m_id->m_name;
        ERR(0xa59, name, ZgBTName(m_bt));
        return HT(0x10a8a880);
    }
    m_sym->AttachStorageClassToTag(m_cls, m_pcls);
    return MakeTypeToken((e_token_t)6, 0, (class_t*)m_sym->m_type, m_sym, m_enter);
}

// @ 0x10a026c0
// regs: this esi, tok on the stack
Token const* ParseCESUHead::AddDefinition(Token const* tok)
{
    char const* name = 0;
    Symbol_t* old;
    Symbol_t* sym;
    UngetToken(tok);
    old = m_sym;
    if (old == 0) {
        if (m_id != 0)
            name = m_id->m_name;
        m_enter = &SymbolTableManager_t::EnterSymbolInCurrentScope;
        sym = DefineEsuInTable(m_id, m_bt, &m_enter, CLASSTYPE_NONE);
    } else {
        sym = DefineTagSymbol(old, m_bt, CLASSTYPE_NONE);
    }
    m_sym = sym;
    if (sym == 0) {
        if (name == 0)
            name = old != 0 ? old->m_id->m_name : "<Unknown>";
        ERR(0xa59, name, ZgBTName(m_bt));
        return HT(0x10a8a880);
    }
    if ((sym->m_f2 & 1) != 0)
        return HT(0x10a8a880);
    sym->m_pos = tokenInputStack.m_pos;
    e_token_t kind;
    if ((m_bt & 0x200) == 0) {
        m_sym->AttachStorageClassToTag(m_cls, m_pcls);
        m_sym->m_f2e = (unsigned short)((m_cls.m_flags2 >> 3 & 1) << 12) | (m_sym->m_f2e & 0xefff);
        unsigned short align = m_cls.m_align;
        if (align != 0) {
            struct AlignAttr { int m_kind; AlignAttr* m_next; unsigned short m_align; };
            AlignAttr* a = (AlignAttr*)HeapManager::ActiveHeaps[0].AllocEven(0xc);
            if (a) {
                a->m_kind = 5;
                a->m_next = 0;
                a->m_align = m_cls.m_align;
            }
            a->m_next = (AlignAttr*)m_sym->m_attrs;
            m_sym->m_attrs = a;
            align = m_cls.m_align;
        } else {
            align = m_pcls->m_align;
            if (align == 0) {
                kind = (e_token_t)4;
                goto make;
            }
        }
        m_sym->put_align(align);
        kind = (e_token_t)4;
    } else {
        LexState |= 1;
        if (m_cls.m_align != 0) {
            WARN(1, 0x149, 0xc6);
            m_cls.m_align = 0;
        }
        kind = (e_token_t)5;
    }
make:
    return MakeTypeToken(kind, m_sym->m_type, (class_t*)m_sym->m_type, m_sym, m_enter);
}

// @ 0x10a02840
// regs: this eax
bool LexerTypeGatherer::GotAnyTypeSpecifier()
{
    if (m_type == 0 && m_btype == 0)
        return false;
    return true;
}

// @ 0x10a02860
// regs: this eax
void LexerTypeGatherer::HandleClassHead()
{
    if (m_nTok != 0) {
        m_state = 1;
        return;
    }
    Token const* t = m_tok;
    m_fFromClassHead = true;
    m_type = t->typeTok.type;
    m_sym = t->typeTok.sym;
    m_u40 = 0;
    m_quals = m_type->m_quals;
    m_cls.m_flags = t->typeTok.cls.m_flags;
    m_cls.m_seg = t->typeTok.cls.m_seg;
    *(unsigned long*)&m_cls.m_align = *(unsigned long*)&t->typeTok.cls.m_align;
    m_cls.m_deprecated = t->typeTok.cls.m_deprecated;
    m_cls.m_flags2 = t->typeTok.cls.m_flags2;
    m_cls.m_flags3 = t->typeTok.cls.m_flags3;
}

// @ 0x10a028c0
// regs: this eax
void LexerTypeGatherer::HandleElabTypeSpecifier()
{
    LexState3 |= 0x10000;
    unsigned int bt = (unsigned short)Tokstrings_optype[m_tok->m_kind];
    if ((bt & 0x1fff) == 0x1002 && !m_b4a)
        bt = 0x401;
    Token const* t = mf_LexerGetCESU((unsigned short)bt);
    LexState3 &= 0xfffeffff;
    if (t == 0)
        return;
    if (m_type != 0 || m_btype != 0) {
        unsigned long what = t->m_kind == 0x7a ? t->dw[0] : t->typeTok.sym ? (unsigned long)t->typeTok.sym : 0;
        what = t->m_kind == 0x7a ? t->dw[0] : *(unsigned long*)((char*)t + 0x24);
        ERR(0x8bc, 0x4c, Tokstrings_text[m_tok->m_kind], what);
        m_btype = 0;
    }
    if (t->m_kind == 0x7a) {
        m_tok = t;
        m_state = 2;
        return;
    }
    if (t->m_kind == 0x86) {
        m_tok = tokenInputStack.getToken();
        m_tok = SkipToToken(m_tok, 0x36, 0x86);
        m_state = 2;
        return;
    }
    Symbol_t* sym = t->typeTok.sym;
    m_sym = sym;
    m_u40 = t->typeTok.u28;
    if ((sym->m_kind & 0x1f) == 10 && (sym->m_flags20 & 7) == 7)
        m_sym = *(Symbol_t**)((char*)sym->m_type + 8);
    m_type = mf_ExpandTypeSym();
    if (t->m_kind != 4) {
        if (t->m_kind != 5)
            return;
        LexState |= 1;
    }
    mf_CombineTypeParts();
    m_tok = mf_MakeReturnToken((e_token_t)6);
    m_state = 2;
}

// @ 0x10a029f0
// regs: this esi
void LexerTypeGatherer::HandleQualifier()
{
    if ((LexState2 & 1) == 0 &&
        ((RecursiveParseFlags[ParenDepth] & 2) != 0 || (LexState & 4) != 0) && m_nTok == 0) {
        m_state = 2;
        return;
    }
    m_quals = (unsigned short)check_mods((unsigned short)Tokstrings_optype[m_tok->m_kind], m_quals);
}

// @ 0x10a02a40
// regs: this eax
void LexerTypeGatherer::HandleBuiltinTypeSpecifier()
{
    if (m_type != 0) {
        if ((LexState3 & 0x200) != 0) {
            m_state = 1;
            return;
        }
        Symbol_t* sym = m_sym;
        char const* nm = sym->m_id->m_name;
        // "$S..." names are compiler generated
        bool generated = nm[0] == '$' && nm[1] == 'S';
        if (!generated) {
            ERR(0xa44, 0x53, sym, Tokstrings_text[m_tok->m_kind]);
            return;
        }
        ERR(0xa44, 0x42, sym->m_type, Tokstrings_text[m_tok->m_kind]);
        m_sym->m_type = (Type_t*)PchS.m_typeInt;
        return;
    }
    unsigned short have = m_btype;
    unsigned short add = (unsigned short)Tokstrings_optype[m_tok->m_kind];
    unsigned int haveWide = have;
    unsigned int addWide = add;
    if (have == 0) {
        m_btype = add;
        return;
    }
    unsigned short haveSign = (unsigned short)(haveWide & 0x6000);
    unsigned short addSign = (unsigned short)(addWide & 0x6000);
    if (haveSign != 0 && addSign != 0) {
        if ((addSign & haveSign) == 0) {
            ERR(0x7fa);
            return;
        }
        WARN(1, 0x72);
        return;
    }
    if (haveSign == have) {
        if (((add & 0x10) == 0 || (add & 0x1f) == 0x15 || (addWide & 0x1fff) == 0x10) && (add & 0x800) == 0) {
            WARN(1, 0x4c, (haveWide & 0xffff) >> 0xe | 0xba, ZgBTName(haveSign));
            return;
        }
    } else {
        if (addSign == 0) {
            unsigned int a = addWide & 0x1fff;
            short as = (short)a;
            switch (haveWide & 0x1fff) {
            case 0x11:
            case 0x1a:
            case 0x28:
                break;
            case 0x12:
                m_btype = haveSign | 0x12;
                {
                    bool prev = m_b48;
                    m_b48 = true;
                    if (as == 0x13 && !prev)
                        return;
                }
                break;
            case 0x13:
                if (a == 0x12) {
                    m_btype = haveSign | 0x12;
                    m_b48 = true;
                    return;
                }
                if (a == 0x14) {
                    m_btype = haveSign | 0x14;
                    m_b48 = true;
                    return;
                }
                break;
            case 0x14:
                switch (a) {
                case 0x13:
                    m_btype = haveSign | 0x14;
                    m_b48 = true;
                    return;
                case 0x14:
                    m_btype = haveSign | 0x19;
                    m_b49 = true;
                    return;
                case 0x26:
                    WARN(1, 0xd7);
                    m_btype = 0x27;
                    return;
                case 0x27:
                    m_btype = 0x28;
                    return;
                }
                break;
            default:
                if ((have & 0x600) == 0) {
                    if ((have & 0x40) == 0)
                        return;
                    ERR(0x848);
                    return;
                }
                break;
            case 0x19:
                if (m_b49 && !m_b48 && as == 0x13) {
                    m_b48 = true;
                    return;
                }
                break;
            case 0x26:
                if (as == 0x14) {
                    WARN(1, 0xd8);
                    m_btype = 0x27;
                    return;
                }
                break;
            case 0x27:
                if (as == 0x14) {
                    m_btype = 0x28;
                    return;
                }
            }
            ERR(0xa48, ZgBTName(add), ZgBTName(haveSign));
            return;
        }
        unsigned short shown = haveSign;
        if (((have & 0x10) == 0 || (shown = (unsigned short)((haveWide & 0x6000) >> 8 | (unsigned char)have & 0x1f),
              (unsigned char)shown == 0x15) ||
             (shown = (unsigned short)(haveWide & 0x1fff), (haveWide & 0x1fff) == 0x10)) &&
            (have & 0x800) == 0) {
            WARN(1, 0x4c, (addWide & 0x6000) >> 0xe | 0xba, ZgBTName(shown));
            return;
        }
    }
    m_btype = have | add;
}

// @ 0x10a02dc0
// regs: this esi
bool LexerTypeGatherer::HandleId()
{
    if (m_type == 0 && m_btype == 0) {
        LexState |= 0x100;
        Token const* t = LexerResolveIdentifierWorker(0, 0, (bool*)m_tok);
        LexState &= 0xfffffeff;
        if (t->m_kind == 2 || t->m_kind == 0x79)
            LexState2 &= 0xffdfffff;
        m_tok = t;
        if (t->m_kind == 0xc9) {
            m_sym = t->sym.m_sym;
            if ((m_sym->m_kind & 0x40) != 0)
                ReportDeprecated(m_sym, tokenInputStack.m_pos);
            m_type = mf_ExpandTypeSym();
            return true;
        }
        if (m_nTok == 0) {
            m_state = 2;
            return true;
        }
    } else if ((LexState3 & 0x200) == 0) {
        LexState |= 1;
    }
    m_state = 1;
    return true;
}

// @ 0x10a02e60
// regs: this eax
Type_t const* LexerTypeGatherer::mf_ExpandTypeSym()
{
    Symbol_t* sym = m_sym;
    unsigned char kind = sym->m_kind & 0x1f;
    Type_t const* ty;
    if (kind == 4) {
        ty = sym->m_type;
        Type_t const* base = ty;
        while ((base->m_flags & 0x100) != 0)
            base = base->m_base;
        if ((base->m_flags & 0x200) != 0 && !PchC.m_fFlag4)
            return PchS.m_typeInt;
    } else {
        if (kind != 0 && kind < 0xf && kind != 5 && (kind != 10 || (sym->m_flags20 & 7) != 7))
            sym->IncrementRefCount();
        ty = sym->m_type;
    }
    return ty;
}

// @ 0x10a02ed0
Token const* LexerTypeGatherer::mf_LexerGetCESU(unsigned short bt)
{
    ParseCESUHead h;
    h.m_id = 0;
    h.m_sym = 0;
    h.m_tok = 0;
    h.m_bt = bt;
    h.m_pad0e = 0;
    h.m_cls.m_flags = 0;
    h.m_cls.m_seg = 0;
    h.m_cls.m_align = 0;
    h.m_cls.m_pad0a = 0;
    h.m_cls.m_deprecated = 0;
    h.m_cls.m_flags2 = 0;
    h.m_cls.m_flags3 = 0;
    h.m_pcls = &m_cls;
    h.m_enter = 0;
    h.m_f30 = true;
    h.m_f31 = false;
    for (;;) {
        Token const* t = tokenInputStack.getToken();
        int cat = Tokstrings_token[t->m_kind];
        if (cat <= 0x15) {
            if (cat == 0x15)
                return h.AddDefinition(t);
            if (cat == 0)
                FATAL(4);
            if (cat == 2 && h.m_id == 0 && h.m_sym == 0) {
                h.m_id = t->ident.m_id;
                h.m_tok = t;
                continue;
            }
        } else if (cat == 0x36) {
            UngetToken(t);
            m_x4c = 2;
            return h.AddDeclaration(t, false);
        } else if (cat == 0x114 && h.m_id == 0 && h.m_sym == 0) {
            LexerParseDeclspec(&h.m_cls);
            continue;
        }
        UngetToken(t);
        return h.AddDeclaration(t, false);
    }
}

// @ 0x10a03030
// regs: this eax
void LexerTypeGatherer::mf_CombineTypeParts()
{
    Type_t const* ty = m_type;
    if (ty == 0) {
        if (m_btype != 0) {
            m_cls.m_flags2 |= 1;
            m_resType = yyCookType(m_btype, 0);
            goto checks;
        }
        if (m_quals != 0)
            goto set;
        m_cls.m_flags |= 0x10;
        ty = PchS.m_typeInt;
        if (m_quals != 0)
            goto checks;
    } else if (m_quals != 0) {
        if (!m_fFromClassHead && ty->isQualified(m_quals)) {
            if (!PchC.m_fFlag4)
                ERR(0x8f1);
            else
                WARN(1, 0x72);
        }
        if ((m_type->m_flags & 0x103) != 0x101) {
            m_resType = ty->getTypeAddQualifiers(m_quals);
            goto checks;
        }
        WARN(1, 0xb4);
        m_quals = 0;
        ty = m_type;
    }
set:
    m_resType = ty;
checks:
    if ((m_quals & 0x700) != 0)
        ERR(0x8ab);
    if ((m_quals & 0x4000) != 0) {
        Type_t const* r = m_resType;
        if (r == 0) {
            ERR(0x93f);
        } else {
            unsigned short f = r->m_flags;
            if ((f & 0x1f) != 0x13 && (f & 0x1f) != 0x14 && f != 0x4000 && f != 0x2000)
                ERR(0x92b, r);
        }
    }
}

// @ 0x10a03160
// regs: kind eax, this esi
Token const* LexerTypeGatherer::mf_MakeReturnToken(e_token_t kind)
{
    if (m_retTok == 0) {
        if (m_resType == 0) {
            if (m_type == 0) {
                // only qualifiers: a 0xa6 token
                Token::tmpValueme.qualTok.cls = m_cls;
                Token::tmpValueme.qualTok.quals = m_quals;
                return AllocToken((e_token_t)0xa6, Token::tokenLife.m_cur, Token::tmpValueme);
            }
            m_resType = m_type;
        }
        if ((m_cls.m_flags & 7) == 0)
            m_cls.m_flags |= 0x20;
        Token::tmpValueme.typeTok.cls = m_cls;
        Token::tmpValueme.typeTok.type = m_resType;
        Token::tmpValueme.typeTok.sym = m_sym;
        Token::tmpValueme.typeTok.u20 = m_u40;
        m_retTok = AllocToken(kind, Token::tokenLife.m_cur, Token::tmpValueme);
    }
    return m_retTok;
}

// @ 0x10a03270
// regs: this on the stack
Token const* LexerTypeGatherer::mf_GatherTheType()
{
    m_state = 0;
    for (;;) {
        int cat = Tokstrings_token[m_tok->m_kind];
    dispatch:
        if (cat <= 0x114) {
            if (cat == 0x114) {                      // __declspec
                LexerParseDeclspec(&m_cls);
                m_fSawStorage = true;
            } else {
                switch (cat) {
                case 2:
                    if (!HandleId())
                        continue;
                    break;
                default:
                    m_state = 1;
                    break;
                case 4:
                    HandleClassHead();
                    break;
                case 8:
                    HandleQualifier();
                    break;
                case 0x7e:
                    if ((LexState2 & 1) != 0) {
                        ERR(0xaa1, m_tok->m_kind);
                        m_cls.m_flags |= 8;
                    } else {
                        CheckStorageClass(&m_cls, BCLASS_NONE, (e_token_t)0x86);
                        m_fSawStorage = true;
                    }
                    break;
                case 0x81:
                    if (m_nTok != 0)
                        ERR(0xee4);
                    m_cls.m_flags2 |= 0x80;
                    m_state = 0;
                    break;
                case 0x82:
                    m_cls.m_flags2 |= 0x40;
                    break;
                case 0x90:
                    if (GotAnyTypeSpecifier()) {
                        int next = tokenInputStack.peekToken()->m_kind;
                        if (next == 0xc || next == 0x12 || next == 0x17)
                            m_tok = HT(0x10a8a8a4);
                        else
                            m_tok = HT(0x10a8a8b0);
                    } else {
                        m_tok = HT(0x10a8a8b0);
                    }
                    cat = Tokstrings_token[m_tok->m_kind];
                    goto dispatch;
                case 0x91:
                    if (GotAnyTypeSpecifier()) {
                        ERR(0x80b, 0x4c, 0x91);
                        m_tok = tokenInputStack.getToken();
                    } else {
                        m_tok = HT(0x10a8a8b4);
                    }
                    continue;
                case 0xc6:
                case 0xc7:
                case 0xc8:
                    if ((RecursiveParseFlags[ParenDepth] & 0x10) != 0 && tokenInputStack.peekToken()->m_kind == 0xf) {
                        unsigned int usage;
                        if (Tokstrings_token[m_tok->m_kind] == 0xc6) {
                            usage = 0x10;
                        } else if (Tokstrings_token[m_tok->m_kind] == 0xc7) {
                            usage = 8;
                        } else {
                            HandleElabTypeSpecifier();
                            break;
                        }
                        m_tok = AllocToken((e_token_t)0xa2, (CAttributeUsage_e)usage, Token::tokenLife.m_cur);
                        RecursiveParseFlags[ParenDepth] &= 0xef;
                        return m_tok;
                    }
                    HandleElabTypeSpecifier();
                    break;
                case 0xc9:
                    m_sym = m_tok->sym.m_sym;
                    if ((m_sym->m_kind & 0x40) != 0)
                        ReportDeprecated(m_sym, tokenInputStack.m_pos);
                    m_type = mf_ExpandTypeSym();
                    break;
                case 0xca:
                    HandleBuiltinTypeSpecifier();
                    break;
                }
            }
        } else if (cat == 0x120) {
            if ((LexState2 & 1) != 0) {
                ERR(0xaa1, m_tok->m_kind);
                m_cls.m_flags |= 8;
            } else {
                CheckStorageClass(&m_cls, BCLASS_NONE, (e_token_t)m_tok->m_kind);
                m_fSawStorage = true;
            }
        } else {
            m_state = 1;
        }
        m_nTok++;
        if (m_state != 0)
            break;
        m_tok = tokenInputStack.getToken();
    }
    Token const* t = m_tok;
    if (m_state != 2) {
        UngetToken(t);
        if (m_quals != 0 || m_type == 0)
            mf_CombineTypeParts();
        t = mf_MakeReturnToken(m_tok->m_kind == 0x31 ? (e_token_t)0x6c : (e_token_t)6);
    }
    return t;
}

// @ 0x10a03640
// regs: t on the stack
Token const* __fastcall LexerGatherType(Token const* t)
{
    LexState2 &= 0xffdfffff;
    LexerTypeGatherer g;
    memset(&g, 0, 0x50);
    g.m_tok = t;
    Token const* r = g.mf_GatherTheType();
    if (r->m_kind == 6 || r->m_kind == 0xa6 || r->m_kind == 0x7a)
        RecursiveParseFlags[ParenDepth] |= 2;
    return r;
}

// @ 0x10a036a0
// The PDB says (Token const*, unsigned int, bool*); the third argument (on the stack) is the token to resolve and the
// first two are dead. [I]
Token const* __fastcall LexerResolveIdentifierWorker(Token const* unused1, unsigned int unused2, bool* ptok)
{
    Token const* tok = (Token const*)ptok;
    Symbol_t* sym = 0;
    if (tok->m_kind == 2 && (RecursiveParseFlags[ParenDepth] & 0x10) != 0 &&
        tokenInputStack.peekToken()->m_kind == 0xf) {
        CAttributeUsage_e usage = GetCAttributeTarget(tok->ident.m_id);
        if (usage != 0) {
            RecursiveParseFlags[ParenDepth] &= 0xef;
            return AllocToken((e_token_t)0xa2, usage, Token::tokenLife.m_cur);
        }
    }
    if ((LexState & 0x10000000) == 0) {
        if ((LexState & 1) != 0) {
            LexState &= 0xfffffffe;
            return tok;
        }
        if ((LexState2 & 0x200000) != 0) {
            LexState2 &= 0xffdfffff;
            return tok;
        }
        if ((RecursiveParseFlags[ParenDepth] & 2) != 0)
            return tok;
        if (CurSymTab->m_f209)
            return tok;
        FoundSymbol_t* found = CurSymTab->GetSymbol(tok->ident.m_id);
        sym = found ? found->m_sym : 0;
        if (sym == 0)
            return tok;
    } else {
        LexState &= 0xefffffff;
    }
    if ((sym->m_f1 & 4) != 0 &&
        ((sym->m_kind & 0x1f) != 4 || (RecursiveParseFlags[ParenDepth] & 1) == 0 || (LexState2 & 1) != 0)) {
        if (SourceBrowserNam != 0 && (BlockScope == 0 || SourceBrowserExt != 0))
            pSbr->NoteSymbol(sym);
        Token::tmpValueme.m_sym = sym;
        Token* r = (Token*)SAClass<Token, 1>::operator new(0xc, Token::tokenLife.m_cur);
        r->m_kind = 0xc9;
        r->sym.m_sym = Token::tmpValueme.m_sym;
        return r;
    }
    return tok;
}

// @ 0x10a03800
Token const* __fastcall yylex(void)
{
    Token const* t;
    for (;;) {
        t = tokenInputStack.getToken();
    again:
        int cat = Tokstrings_token[t->m_kind];
        if (cat > 0x114) {
            if (cat == 0x120)
                goto gather;
            if (cat != 0x13a) {
                if (cat != 0x1af)
                    return t;
                UngetToken(HT(0x10a8a66c));
                return HT(0x10a8a66c);
            }
            Token const* p = gather_l_pragma();
            if (p == 0 || p->m_kind != 0x1ad)
                continue;
            t = HandleDirective(p);
            if (t == 0)
                continue;
            goto again;
        }
        if (cat == 0x114) {
        gather:
            LexState2 &= 0xffdfffff;
            LexerTypeGatherer g;
            memset(&g, 0, 0x50);
            g.m_tok = t;
            Token const* r = g.mf_GatherTheType();
            if (r->m_kind == 6 || r->m_kind == 0xa6 || r->m_kind == 0x7a)
                RecursiveParseFlags[ParenDepth] |= 2;
            if (r->m_kind != 0x1a7)
                return r;
            continue;
        }
        switch (cat) {
        case 0:
        case 0xfb:
            if (!EofTokenSent) {
                EofTokenSent = true;
                return HT(0x10a8a66c);
            }
            yyDoAtEndOfAllParsing();
            return HT(0x10a8aa54);
        default:
            return t;
        case 6:
            LexState |= 1;
            goto mark;
        case 7:
            if (!CurSymTab->m_f209)
                return t;
            {
                Token const* nx = tokenInputStack.getToken();
                Id_t* id = nx->typeTok.sym->m_id;
                t = AllocToken((e_token_t)2, id, Token::tokenLife.m_cur);
            }
            // fall through
        case 2:
            LexState |= 0x100;
            t = LexerResolveIdentifierWorker(0, 0, (bool*)t);
            LexState &= 0xfffffeff;
            if (t->m_kind == 2 || t->m_kind == 0x79)
                LexState2 &= 0xffdfffff;
            if (t->m_kind == 0xc9)
                return LexerGatherType(t);
            goto mark;
        case 8:
            return LexerGatherType(t);
        case 0xb:
        case 0xc:
        case 0x11:
        case 0x16:
        case 0x17:
        case 0x1a:
        case 0x1c:
        case 0x21:
        case 0x2d:
        case 0x2f:
            goto mark;
        case 0x12:
            BrackDepth++;
            return t;
        case 0x13:
            BrackDepth--;
            return t;
        case 0x33:
            RecursiveParseFlags[ParenDepth] |= 3;
            return t;
        case 0x34:
            if (ParenDepth + 1 < 0x201) {
                LexState &= 0xfffffffe;
                ParenDepth++;
                RecursiveParseFlags[ParenDepth] = 0;
                CAttributeForThisDepth[ParenDepth] = 0;
                return t;
            }
            ParenDepth++;
            FATAL(0xd);
        case 0x35:
            LexState &= 0xfffffffe;
            LexState2 &= 0xffdfffff;
            if (ParenDepth != 0)
                return t;
            ERR(0x80b, 0x4c, t->m_kind);
            return yylex();
        case 0x38:
            UnEvaluatedExpressionDepth++;
            SizeofDepth++;
            RecursiveParseFlags[ParenDepth] |= 2;
            return t;
        case 0x4f: {
            LabelInfo* li = *(LabelInfo**)&t->dw[0];
            unsigned long first = li->m_first;
            void* p = HeapManager::ActiveHeaps[3].AllocEven(0x48);
            if (p == 0) {
                li->m_data = 0;
                return t;
            }
            memset(p, 0, 0x48);
            *(unsigned long*)((char*)p + 0x40) = first;
            li->m_data = p;
            return t;
        }
        case 0x59:
            UnEvaluatedExpressionDepth++;
            RecursiveParseFlags[ParenDepth] |= 2;
            return t;
        case 0x7e:
        case 0xc6:
        case 0xc7:
        case 0xc8:
        case 0xca:
            goto gather;
        case 0x80:
            AssumeDepth++;
            return t;
        case 0x90: {
            int k = tokenInputStack.peekToken()->m_kind;
            if (k == 0xc5 || k == 199 || k == 0x102 || k == 0x104 || k == 299 || k == 0x183 || k == 0x184)
                t = HT(0x10a8a8b0);
            else
                t = HT(0x10a8a8a4);
            goto again;
        }
        case 0x91:
            t = HT(0x10a8a8b4);
            goto again;
        }
    mark:
        RecursiveParseFlags[ParenDepth] |= 2;
        return t;
    }
}

// `vector constructor iterator' (0x10a03d90, ??_H@YGXPAXIHP6EPAX0@Z@Z): compiler-generated, loops the constructor
// over an array of objects. Cannot be spelled in source; stand-in with the same shape.
static void __stdcall VectorConstructorIterator(void* p, unsigned int size, int count, void* (__thiscall* ctor)(void*))
{
    while (--count >= 0) {
        ctor(p);
        p = (char*)p + size;
    }
}

// @ 0x10a03dc0
// regs: defn eax, f and out on the stack
bool __fastcall HandleId(bool fNoExpand, s_defn* defn, Token const** out)
{
    bool isKeyword = (RecursiveParseFlags[ParenDepth] & 0x10) == 0 && (pCurId->m_flags & 0x10000) != 0;
    if ((pCurId->m_flags & 0x8000000) != 0)
        WARN(3, 0x3e3, pCurId);
    if (!fNoExpand) {
        if (defn == 0)
            defn = pCurId->m_defn;
        if (defn != 0) {
            Token const* t = can_expand(defn);
            *out = t;
            if (t != 0)
                return t->m_kind != 0x86;
        }
    }
    if (Prep) {
        char* name = pCurId->m_name;
        if ((pCurId->m_flags & 0x10000) != 0 && pCurId->m_tok == 0x13a) {
            prep_pragma(false);
            *out = HT(0x10a8aa6c);
            return true;
        }
        WriteMessageWorker(name, (unsigned int)strlen(name), I_Eoutput);
        *out = HT(0x10a8aa6c);
        return true;
    }
    Token const* t;
    if (isKeyword) {
        if (pCurId->m_tok != 0x1ae) {
            *out = HardToken[pCurId->m_tok];
            return true;
        }
        t = GetTokenForDisabledKeyword(pCurId);
        if (t == 0)
            return false;
    } else {
        t = AllocToken((e_token_t)2, pCurId, Token::tokenLife.m_cur);
    }
    *out = t;
    return true;
}

// @ 0x10a03f10
void __fastcall PostProcess_fpop(void)
{
    if (Fdepth == 0 && (tokenInputStack.m_top->m_stream->m_flags & 4) != 0) {
        StreamNode* n = tokenInputStack.m_top;
        tokenInputStack.m_pos = n->m_pos;
        tokenInputStack.m_top = n->m_next;
        if (n->m_cleanup != 0)
            n->m_cleanup();
        tokenInputStack.m_pos = DefaultPosition;
    }
}

// @ 0x10a03f50
// The character scanner: one token starting at Current_char. Charmap[] classifies the first character (the 0x29
// cases of the original's jump table at 0x10a04f38); the operator cases look at the next character's class, riding
// over end-of-buffer markers (class 0) with handle_eos. HT(va) are the preallocated tokens of HardToken[].
Token const* __fastcall GetTokenFromCurrentChar(void)
{
    unsigned char c = *Current_char++;
    int k;
    Token const* t;
    for (;;) {
        int cls = Charmap[c];
        switch (cls) {
        case 0:
            if (c == '\\') {
                if (IsCompleteUCN()) {
                    GetMultiByteId();
                    if (pCurId->m_defn == 0)
                        return AllocToken((e_token_t)2, pCurId, Token::tokenLife.m_cur);
                    if (HandleId(false, 0, &t))
                        return t;
                } else {
                    if (Prep) {
                        fe_fputc('\\', I_Eoutput);
                        c = *Current_char++;
                        continue;
                    }
                    if (checknl() == 0) {
                        ERR(0x7e1);
                        c = *Current_char++;
                        continue;
                    }
                }
            } else if (c == '?') {
                if ((iTrigraphEOS() & 0x40) != 0)
                    return HT(0x10a8a6d4);
            } else if (!AtEndOfInput) {
                if (tokenInputStack.IsInjectedTextStream() && *Current_char == 'I')
                    return HT(0x10a8aa54);
                if (Macro_depth != 0) {
                    handle_eos();
                    c = *Current_char++;
                    continue;
                }
                if (tokenInputStack.IsInjectedTextStream())
                    return HT(0x10a8aa54);
                if (io_eob() != 0) {
                    if (Prep) {
                        if (fpop() != 0) {
                            PostProcess_fpop();
                            return HT(0x10a8ad04);
                        }
                        return HT(0x10a8aa54);
                    }
                    if (Fdepth != 0 || PchXState != 2 || PchX() != 1) {
                        int popped = fpop();
                        if (popped == 0) {
                            if ((LexState & 0x2000) != 0)
                                return HT(0x10a8a9cc);
                            AtEndOfInput = true;
                            Current_char = (unsigned char*)"";
                            pSigMgr->freshBuf();
                        }
                        PostProcess_fpop();
                        if (popped == 1000)
                            return HT(0x10a8ad04);
                        tokenOutputStack.newTOS(Token::tokenLife.m_cur, false);
                        Token::tmpValueme.m_stream = (TokenStream*)popped;
                        Token const* a = AllocToken((e_token_t)0x179, Token::tokenLife.m_cur, Token::tmpValueme);
                        SaveOutputToken(a);
                        SaveOutputToken(CurrentPositionToken(Token::tokenLife.m_cur));
                        SaveOutputToken(HT(0x10a8a9cc));
                        SaveOutputToken(HT(0x10a8ad24));
                        Token::tmpValueme.m_stream = tokenOutputStack.popStream();
                        return AllocToken((e_token_t)0x1ad, Token::tokenLife.m_cur, Token::tmpValueme);
                    }
                }
            } else {
                if (Macro_depth == 0) {
                    Current_char--;
                    return HT(0x10a8aa54);
                }
                handle_eos();
                c = *Current_char++;
                continue;
            }
            break;
        case 1:                                      // blanks
            if (!Prep) {
                do {
                    c = *Current_char++;
                } while (Charmap[c] == 1);
            } else {
                do {
                    if (c != '\r') {
                        char buf[2] = { (char)c, 0 };
                        WriteMessageWorker(buf, 2, I_Eoutput);
                    }
                    c = *Current_char++;
                } while (Charmap[c] == 1);
            }
            continue;
        default:
        bad_char:
            if (Prep) {
                char buf[2] = { (char)c, 0 };
                WriteMessageWorker(buf, 2, I_Eoutput);
            } else {
                ERR(0x7e2, (unsigned int)c);
                c = *Current_char++;
                continue;
            }
            break;
        case 3:                                      // '/'
            if (!PchC.m_fFlag4)
                k = SkipComment_C();
            else
                k = SkipComment_Cxx();
            if (k != 0)
                break;
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8a9e0);               // /=
            Current_char--;
            return HT(0x10a8a6f4);                   // /
        case 4:
            return HT(0x10a8a738);
        case 5:                                      // newline
            if ((LexState & 0x2000) != 0) {
                Current_char--;
                return HT(0x10a8a9cc);
            }
            t = do_newline();
            if (t != 0)
                return t;
            c = *Current_char++;
            continue;
        case 7: {                                    // 'L': wide string/char prefix, else an identifier
            for (;;) {
                k = Charmap[*Current_char];
                unsigned char* p = Current_char + 1;
                if (k != 0) {
                    if (k == 0x15) {
                        Current_char = p;
                        if (Prep) {
                            PreprocessString('\'', STRTYPE_WIDE);
                            c = *Current_char++;
                            goto next;
                        }
                        str_const(STRTYPE_WIDE, '\'');
                        return char_const(1, (unsigned char*)Token::tmpValueme.dw[0],
                                          (unsigned short)(Token::tmpValueme.dw[1] - 1));
                    }
                    if (k == 0x16) {
                        Current_char = p;
                        if (Prep) {
                            PreprocessString('"', STRTYPE_WIDE);
                            c = *Current_char++;
                            goto next;
                        }
                        str_const(STRTYPE_WIDE, '"');
                        return AllocToken((e_token_t)3, Token::tokenLife.m_cur, Token::tmpValueme);
                    }
                    break;
                }
                if (Macro_depth != 0 || *Current_char != 0)
                    break;
                Current_char = p;
                handle_eos();
            }
        }
            // fall through: an identifier
        case 6:
            Current_char--;
            if (HandleId(GetId(), 0, &t))
                return t;
            break;
        case 8:                                      // '*'
            k = ReadOpClass();
            if (k == 3) {
                if (!Prep)
                    WARN(1, 0x8a);
                Current_char--;
                return HT(0x10a8a6c4);
            }
            if (k == 0xd)
                return HT(0x10a8aa0c);               // *=
            Current_char--;
            return HT(0x10a8a6c4);                   // *
        case 9:                                      // '.'
            k = ReadOpClass();
            if (k == 9) {
                if (checkop('.'))
                    return HT(0x10a8a704);           // ...
                Current_char--;
                Current_char[-1] = '.';
                return HT(0x10a8aa28);
            }
            if (k == 0x1d) {                         // .5
                ((unsigned char*)&Reuse_1)[0] = '.';
                ((unsigned char*)&Reuse_1)[1] = Current_char[-1];
                if ((LexState & 0x1000) == 0 && (Prep || (LexState & 0x200000) != 0)) {
                    int n = get_prep_num((unsigned char*)&Reuse_1 + 2);
                    if (Prep)
                        WriteMessageWorker((char*)&Reuse_1, (unsigned int)(n + 1), I_Eoutput);
                    return HT(0x10a8aa6c);
                }
                return get_real((unsigned char*)&Reuse_1 + 2);
            }
            Current_char--;
            return HT(0x10a8aa28);
        case 0xa:
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8a9e8);
            Current_char--;
            return HT(0x10a8a6ac);
        case 0xb:
        case_hash:                                   // '#'
            if (!Prep) {
                if (Macro_depth == 0) {
                    ERR(0x7de);
                    skip_cnew();
                } else {
                    ERR(0x849);
                }
                c = *Current_char++;
                continue;
            }
            WriteMessageWorker("#", 1, I_Eoutput);
            break;
        case 0xc:                                    // '%'
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8aa08);               // %=
            if (k == 0x14) {                         // %>
                EmitDigraphWarnings("}");
                if (!PchC.m_fFlag4)
                    goto case_rbrace;
            } else if (k == 0x1a) {                  // %:
                EmitDigraphWarnings("#");
                if (!PchC.m_fFlag4)
                    goto case_hash;
            }
            Current_char--;
            return HT(0x10a8a6f8);
        case 0xd:                                    // '='
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8a9e4);               // ==
            Current_char--;
            return HT(0x10a8a6a0);
        case 0xe:                                    // '!'
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8aa1c);               // !=
            Current_char--;
            return HT(0x10a8a6dc);
        case 0xf:                                    // '+'
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8aa10);               // +=
            if (k == 0xf)
                return HT(0x10a8a6cc);               // ++
            Current_char--;
            return HT(0x10a8a6c8);
        case 0x10:                                   // '&'
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8aa18);               // &=
            if (k == 0x10)
                return HT(0x10a8a69c);               // &&
            Current_char--;
            return HT(0x10a8a698);
        case 0x11:                                   // '|'
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8aa14);               // |=
            if (k == 0x11)
                return HT(0x10a8a9d8);               // ||
            Current_char--;
            return HT(0x10a8a6d0);
        case 0x12:                                   // '-'
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8aa04);               // -=
            if (k == 0x12)
                return HT(0x10a8a9dc);               // --
            if (k == 0x14)
                return HT(0x10a8aa2c);               // ->
            Current_char--;
            return HT(0x10a8a6c0);
        case 0x13:                                   // '<'
            k = ReadOpClass();
            if (k == 0xc) {                          // <%
                EmitDigraphWarnings("{");
                if (!PchC.m_fFlag4)
                    goto case_lbrace;
            } else if (k == 0xd) {
                return HT(0x10a8a9f8);               // <=
            } else if (k == 0x13) {                  // <<
                k = ReadOpClass();
                if (k == 0xd)
                    return HT(0x10a8a9fc);           // <<=
                Current_char--;
                return HT(0x10a8aa20);
            } else if (k == 0x1a) {                  // <:
                EmitDigraphWarnings("[");
                if (!PchC.m_fFlag4)
                    return HT(0x10a8a6b0);
            }
            Current_char--;
            return HT(0x10a8a9f4);
        case 0x14:                                   // '>'
            k = ReadOpClass();
            if (k == 0xd)
                return HT(0x10a8a9f0);               // >=
            if (k == 0x14) {                         // >>
                k = ReadOpClass();
                if (k == 0xd)
                    return HT(0x10a8aa00);           // >>=
                Current_char--;
                return HT(0x10a8aa24);
            }
            Current_char--;
            return HT(0x10a8a9ec);
        case 0x15:                                   // '\''
            if (Prep) {
                PreprocessString('\'', STRTYPE_NARROW);
                c = *Current_char++;
                continue;
            }
            str_const(STRTYPE_NARROW, '\'');
            return char_const(0, (unsigned char*)Token::tmpValueme.dw[0],
                              (unsigned short)(Token::tmpValueme.dw[1] - 1));
        case 0x16:                                   // '"'
            if (Prep) {
                PreprocessString('"', STRTYPE_NARROW);
                c = *Current_char++;
                continue;
            }
            str_const(STRTYPE_NARROW, '"');
            return AllocToken((e_token_t)3, Token::tokenLife.m_cur, Token::tmpValueme);
        case 0x17:
            return HT(0x10a8a6d8);
        case 0x18:
        case_rbrace:                                 // '}'
            CurlyStackDepth--;
            return HT(0x10a8a6b8);
        case 0x19:
            return HT(0x10a8a6b4);                   // ]
        case 0x1a:                                   // ':'
            k = ReadOpClass();
            if (k == 0x14) {                         // :>
                EmitDigraphWarnings("]");
                if (!PchC.m_fFlag4)
                    return HT(0x10a8a6b4);
            }
            Current_char--;
            return HT(0x10a8a6a4);
        case 0x1b:
            return HT(0x10a8a6a8);
        case 0x1c:
            return HT(0x10a8a73c);
        case 0x1d:                                   // digit
            return getnum(c, cls);
        case 0x1e:                                   // '{'
        case_lbrace:
            if ((unsigned int)CurlyStackDepth < 0x80)
                CurlyStack[CurlyStackDepth] = DefaultPosition;
            CurlyStackDepth++;
            return HT(0x10a8a6bc);
        case 0x1f:                                   // '['
            return HT(0x10a8a6b0);
        case 0x20:
            return HT(0x10a8a740);
        case 0x21:
        case 0x22:                                   // identifier or UCN start with the high bit set
            if ((signed char)c >= 0)
                goto bad_char;
            GetMultiByteId();
            if (!Prep) {
                if (pCurId->m_defn == 0)
                    return AllocToken((e_token_t)2, pCurId, Token::tokenLife.m_cur);
                if (HandleId(false, 0, &t))
                    return t;
            } else {
                char* name = pCurId->m_name;
                WriteMessageWorker(name, (unsigned int)strlen(name), I_Eoutput);
            }
            break;
        case 0x29:
            if (Macro_depth == 0)
                goto bad_char;
            c = Current_char[1];
            Current_char += 2;
            continue;
        }
        // LAB_10a04571: the next character
        c = *Current_char++;
    next:;
    }
}

// @ 0x10a05070
// regs: cls esi, storage class bits ecx (0 at every caller we found), kind and the optional value on the stack
void __cdecl CheckStorageClass(class_t* cls, e_bclass sc, e_token_t kind, ...)
{
    unsigned int flags = cls->m_flags;
    int dup = 0;
    if ((flags & 7) == 0) {
        cls->m_flags = ((flags ^ (unsigned int)sc) & 7) ^ flags;
    } else if (sc != 0) {
        ERR(0x86f);
    }
    if ((int)kind < 0x122) {
        if (kind == 0x121) {
            goto thread_like;
        }
        switch (kind) {
        case 3:
        thread_like:
            if ((cls->m_flags3 & 0x1000) != 0)
                dup = 0x121;
            cls->m_flags3 |= 0x1000;
            cls->m_flags3 |= 0x1000;
            break;
        case 4:
            IPMNoteStorageClass();
            if ((cls->m_flags & 0x4000) != 0)
                dup = 2;
            cls->m_flags |= 0x4000;
            break;
        case 5:
            if (PchC.m_f3f) {
                char* nm = GetDeclspecName(5);
                ERR(0xd3d, nm);
            }
            IPMNoteStorageClass();
            if ((cls->m_flags & 0x8000) != 0)
                dup = 2;
            cls->m_flags |= 0x8000;
            break;
        case 6:
            IPMNoteStorageClass();
            if ((cls->m_flags & 0x30000) != 0)
                dup = 2;
            cls->m_flags |= 0x20000;
            break;
        case 7:
            if (PchC.m_f3f) {
                char* nm = GetDeclspecName(7);
                ERR(0xd3d, nm);
            }
            IPMNoteStorageClass();
            if ((cls->m_flags & 0x30000) != 0)
                dup = 2;
            cls->m_flags |= 0x10000;
            break;
        case 8: {                                    // allocate(seg): the segment is the first variadic
            if ((cls->m_flags & 0x400000) != 0)
                dup = 2;
            Symbol_t* seg = *(Symbol_t**)((char*)&kind + sizeof(kind));
            cls->SegmentInfo(seg);
            break;
        }
        default:
            return;
        case 0xa:
            IPMNoteStorageClass();
            if ((cls->m_flags & 0x100000) != 0)
                dup = 2;
            cls->m_flags |= 0x100040;
            break;
        case 0x11:
            if ((cls->m_flags2 & 2) != 0)
                dup = 2;
            cls->m_flags2 |= 2;
            break;
        case 0x12:
            if (cls->m_align != 0)
                dup = 2;
            cls->m_align = (unsigned short)(unsigned int)*(Symbol_t**)((char*)&kind + sizeof(kind));
            break;
        case 0x13:
            if ((cls->m_flags2 & 4) != 0)
                dup = 2;
            cls->m_flags2 |= 4;
            break;
        case 0x14:
            if ((cls->m_flags2 & 8) != 0)
                dup = 2;
            cls->m_flags2 |= 8;
            break;
        case 0x17:
            if ((cls->m_flags2 & 0x100) != 0)
                dup = 2;
            cls->m_flags2 |= 0x100;
            break;
        case 0x18:
            if ((cls->m_flags2 & 0x200) != 0)
                dup = 2;
            cls->m_flags2 |= 0x200;
            break;
        case 0x19:
            if ((cls->m_flags2 & 0x400) != 0)
                dup = 2;
            cls->m_flags2 |= 0x400;
            break;
        case 0x1a:
            if (!PchC.m_f3b || PchC.m_f3c || PchC.m_f3e)
                WARN(1, 0x3a8);
            if ((cls->m_flags3 & 0x8000) != 0)
                dup = 2;
            cls->m_flags3 |= 0x8000;
            break;
        case 0x1b:
            if (!PchC.m_f3b || PchC.m_f3c || PchC.m_f3e)
                WARN(1, 0x3a8);
            if ((cls->m_flags3 & 0x10000) != 0)
                dup = 2;
            cls->m_flags3 |= 0x10000;
            break;
        case 0x1c:
            if (!PchC.m_f3b || PchC.m_f3e)
                WARN(1, 0x3a8);
            if ((cls->m_flags3 & 0x20000) != 0)
                dup = 2;
            cls->m_flags3 |= 0x20000;
            break;
        case 0x1d:
            if ((cls->m_flags2 & 0x4000) != 0)
                dup = 2;
            cls->m_flags2 |= 0x4000;
            break;
        case 0x8f:
        case 0x92:
            IPMNoteStorageClass();
            cls->m_flags2 |= 0x10;
            return;
        }
    } else {
        if (kind != 0x128) {
            if (kind != 0x132)
                return;
            IPMNoteStorageClass();
            cls->m_flags2 |= 0x20;
            return;
        }
        if ((cls->m_flags3 & 0x2000) != 0)
            dup = 0x128;
        cls->m_flags3 |= 0x1000;
        cls->m_flags3 |= 0x2000;
    }
    if (dup != 0) {
        if (kind == 0x12) {
            WARN(1, 0x8d, "align");
            return;
        }
        if (kind == 8) {
            WARN(1, 0x8d, "allocate");
            return;
        }
        if (dup == 2) {
            WARN(1, 0x8d, pCurId->m_name);
            return;
        }
        if (kind == 0x14) {
            WARN(1, 0x8d, "intrin_type");
            return;
        }
        WARN(1, 0x8d, Tokstrings_text[dup]);
    }
}

// @ 0x10a05580
// regs: this eax, seg ecx
void class_t::SegmentInfo(Symbol_t* seg)
{
    if (seg == 0) {
        m_flags &= 0xffbfffff;
        m_seg = 0;
        return;
    }
    m_flags |= 0x400000;
    m_seg = seg;
}

// @ 0x10a055a0
// regs: c on the stack
int __fastcall checkop(unsigned char c)
{
    unsigned char b = *Current_char++;
    if (Charmap[b] == 0)
        b = get_non_eof_rare(b);
    if (c == b)
        return 1;
    Current_char--;
    return 0;
}

// @ 0x10a055e0
unsigned char __fastcall get_non_eof(void)
{
    unsigned char b = *Current_char++;
    if (Charmap[b] == 0)
        b = get_non_eof_rare(b);
    return b;
}

// @ 0x10a05610
// regs: life eax, f on the stack; this is always &tokenOutputStack
void TokenStreamStack::newTOS(lifetime_e life, bool f)
{
    TokenStream* s = new (life) TokenStream(life, f);
    tokenOutputStack.pushStream(s, life, PUSHMODE_NONE, 0, tokenInputStack.m_pos);
}

// @ 0x10a05660
// regs: f al, life edi, this esi
TokenStream::TokenStream(lifetime_e life, bool f)
{
    m_posA = tokenInputStack.m_pos;
    m_posB = m_posA;
    m_headIdx = 0;
    TokenBuffer* b = new (life) TokenBuffer;
    m_head = b;
    m_headLife = life;
    m_read.m_buf = b;
    m_write.m_buf = b;
    m_read.m_idx = m_headIdx;
    m_write.m_idx = m_headIdx;
    m_flags = (m_flags & 0xfa) | (f & 1);
    m_read.m_life = m_headLife;
    m_write.m_life = m_headLife;
    m_life = life;
}

// @ 0x10a056e0
Token const* TokenStream::getTokenWorker()
{
    TokenBuffer* b = m_read.m_buf;
    if (m_read.m_idx == 0x1f) {
        if (b->m_next == 0) {
            m_read.m_idx = 0x1f;
            return 0;
        }
        m_read.m_idx = 0;
        b = b->m_next;
    }
    if (b == 0)
        return 0;
    m_read.m_buf = b;
    Token const* t = b->m_tok[m_read.m_idx];
    m_read.m_idx++;
    return t;
}

// @ 0x10a05720
// regs: life eax, this esi, idx edi
TokenBuffer* TokenBuffer::getNextBuffer(int& idx, lifetime_e life)
{
    if (idx != 0x1f)
        return this;
    if (m_next == 0) {
        if (life == LIFE_INHERIT) {
            idx = 0x1f;
            return 0;
        }
        m_next = new (life) TokenBuffer;
    }
    idx = 0;
    return m_next;
}

// @ 0x10a05780
Token const* TokenStream::peekToken()
{
    return m_read.peekToken();
}

// @ 0x10a05790
Token const* TokenBufferHandle::peekToken()
{
    TokenBuffer* savedBuf = m_buf;
    int savedIdx = m_idx;
    for (;;) {
        TokenBuffer* b = m_buf;
        if (m_idx == 0x1f) {
            if (b->m_next == 0) {
                m_idx = 0x1f;
                break;
            }
            m_idx = 0;
            b = b->m_next;
        }
        if (b == 0)
            break;
        m_buf = b;
        Token const* t = b->m_tok[m_idx];
        m_idx++;
        if (t == 0)
            break;
        if (t->m_kind != 0x1ab) {                    // skip position-only tokens
            m_buf = savedBuf;
            m_idx = savedIdx;
            return t;
        }
    }
    m_buf = savedBuf;
    m_idx = savedIdx;
    return 0;
}

// @ 0x10a057f0
void TokenStream::pushToken(Token const* t)
{
    m_read.m_buf->pushToken(m_read.m_idx, t);
}

// @ 0x10a05800
// regs: this edx, idx ecx, t on the stack
void TokenBuffer::pushToken(int& idx, Token const* t)
{
    if (t == ((Token const**)this)[idx]) {           // the token just read: step back
        idx--;
        return;
    }
    // Otherwise a one-token stream carrying t is pushed in front of the input.
    lifetime_e life = Token::tokenLife.m_cur;
    TokenStream* s = new (life) TokenStream(life, true);
    if (life == LIFE_INHERIT)
        life = s->m_life;
    StreamNode* n = new (life) StreamNode;
    if (n) {
        n->m_stream = s;
        n->m_next = tokenOutputStack.m_top;
        n->m_pos = tokenInputStack.m_pos;
        n->m_flag = 0;
        n->m_cleanup = 0;
    }
    tokenOutputStack.m_top = n;
    tokenInputStack.m_pos = s->m_posA;
    SaveOutputToken(t);
    SaveOutputToken(HT(0x10a8ad24));
    TokenStream* out = tokenOutputStack.popStream();
    StreamNode* in = new (out->m_life) StreamNode;
    if (in == 0) {
        tokenInputStack.m_top = 0;
        tokenInputStack.m_pos = out->m_posA;
        return;
    }
    in->m_stream = out;
    in->m_next = tokenInputStack.m_top;
    in->m_cleanup = 0;
    in->m_pos = tokenInputStack.m_pos;
    in->m_flag = 1;
    tokenInputStack.m_top = in;
    tokenInputStack.m_pos = out->m_posA;
}

// @ 0x10a05960
void TokenStream::saveToken(Token const* t)
{
    TokenBuffer* b = m_write.m_buf->getNextBuffer(m_write.m_idx, m_write.m_life);
    m_write.m_buf = b;
    b->m_tok[m_write.m_idx] = t;
    m_write.m_idx++;
}

// @ 0x10a05990
void TokenStream::CleanUpStream()
{
    for (TokenBuffer* b = m_head; b != 0; b = b->m_next) {
        // the ICF'd body zeroes the four words after the link
        ((unsigned long*)b)[1] = 0;
        ((unsigned long*)b)[2] = 0;
        ((unsigned long*)b)[3] = 0;
        ((unsigned long*)b)[4] = 0;
    }
}

// @ 0x10a059b0
void TokenStream::rewind()
{
    m_read.m_buf = m_head;
    m_read.m_idx = m_headIdx;
    m_read.m_life = m_headLife;
}

// @ 0x10a059d0
// regs: c eax
bool __fastcall IsBeginningOfUnicodeCharacter(unsigned char c)
{
    if ((signed char)c < 0)
        return true;
    if (c == '\\' && IsCompleteUCN())
        return true;
    return false;
}

// @ 0x10a059f0
int __fastcall SkipComment_Cxx(void)
{
    unsigned char b = *Current_char++;
    if (Charmap[b] == 0)
        b = get_non_eof_rare(b);
    unsigned int old = LexState;
    if (b == '/') {                                  // a // comment
        LexState |= 0x200;
        if (Cflag && (old & 0x2000) == 0) {
            DumpSlashComment();
            LexState &= 0xfffffdff;
            return 1;
        }
        skip_NLonly();
        LexState &= 0xfffffdff;
        return 1;
    }
    b = Current_char[-1];
    if (Charmap[b] == 0)
        b = get_non_eof_rare(b);
    old = LexState;
    if (b != '*') {
        Current_char--;
        return 0;
    }
    LexState |= 0x200;
    if (Cflag && (old & 0x2000) == 0) {
        DumpStarComment();
        LexState &= 0xfffffdff;
        return 1;
    }
    handle_star_comment();
    LexState &= 0xfffffdff;
    return 1;
}

// @ 0x10a05af0
int __fastcall SkipComment_C(void)
{
    unsigned char b = *Current_char++;
    if (Charmap[b] == 0)
        b = get_non_eof_rare(b);
    unsigned int old;
    if (b == '/') {                                  // "//": warn, then the comment is still skipped
        b = *Current_char++;
        if (Charmap[b] == 0)
            b = get_non_eof_rare(b);
        if (b != '*') {
            Current_char--;
            WARN(4, 1);
            old = LexState;
            LexState |= 0x200;
            if (Cflag && (old & 0x2000) == 0) {
                DumpSlashComment();
                LexState &= 0xfffffdff;
                return 1;
            }
            skip_NLonly();
            LexState &= 0xfffffdff;
            return 1;
        }
        WARN(4, 0xb3);
        old = LexState;
        LexState |= 0x200;
        if (Cflag && (old & 0x2000) == 0) {
            DumpStarComment();
            LexState &= 0xfffffdff;
            return 0;
        }
        handle_star_comment();
        LexState &= 0xfffffdff;
        return 0;
    }
    b = Current_char[-1];
    if (Charmap[b] == 0)
        b = get_non_eof_rare(b);
    old = LexState;
    if (b != '*') {
        Current_char--;
        return 0;
    }
    LexState |= 0x200;
    if (Cflag && (old & 0x2000) == 0) {
        DumpStarComment();
        LexState &= 0xfffffdff;
        return 1;
    }
    handle_star_comment();
    LexState &= 0xfffffdff;
    return 1;
}

// @ 0x10a05c70
bool TokenStreamStack::IsInjectedTextStream() const
{
    return m_top->m_stream->GetStreamKind() == 2;
}

// @ 0x10a05c90
TokenStream* TokenStreamStack::popStream()
{
    StreamNode* n = m_top;
    if (n == 0)
        return 0;
    TokenStream* s = n->m_stream;
    m_top = n->m_next;
    m_pos = n->m_pos;
    if (n->m_cleanup != 0)
        n->m_cleanup();
    return s;
}

// @ 0x10a05cc0
// regs: life eax, id on the stack (e_token_t unused: the token is always an identifier, kind 2)
Token* __fastcall AllocToken(e_token_t t, Id_t* id, lifetime_e life)
{
    Token* r = (Token*)SAClass<Token, 1>::operator new(0x10, life);
    if (r) {
        r->m_kind = 2;
        r->ident.m_id = id;
        r->ident.m_pos = tokenInputStack.m_pos;
    }
    return r;
}

// @ 0x10a05cf0: SAClass<Token,1>::operator new, specialized above

// @ 0x10a05d60
Token* __fastcall AllocToken(e_token_t t, CAttributeUsage_e usage, lifetime_e life)
{
    Token* r = (Token*)SAClass<Token, 1>::operator new(0xc, life);
    if (r) {
        r->m_kind = 0xa2;
        r->dw[0] = (unsigned long)usage;
    }
    return r;
}

// @ 0x10a05d90
// regs: kind ebx, life eax, v on the stack
Token* __fastcall AllocToken(e_token_t kind, lifetime_e life, s_lextype const& v)
{
    unsigned int cb = Tokstrings_size[kind];
    Token* r = (Token*)SAClass<Token, 1>::operator new((cb + 0xb) & ~3u, life);
    r->m_kind = kind;
    memcpy(&r->dw[0], &v, cb);
    return r;
}

// @ 0x10a05dd0
bool Type_t::isQualified(unsigned short q) const
{
    Type_t const* t = this;
    if ((m_flags & 0x10f) == 0x103)
        t = m_base->getFirstNonArrayType();
    return (t->m_quals & q & 0x7e0) != 0;
}

// @ 0x10a05e10
unsigned short Type_t::getQualifiers() const
{
    if ((m_flags & 0x10f) == 0x103)
        return m_base->getFirstNonArrayType()->m_quals & 0x7e0;
    return m_quals & 0x7e0;
}

// @ 0x10a05e40
Type_t const* Type_t::getFirstNonArrayType() const
{
    Type_t const* t = this;
    for (; (t->m_flags & 0x10f) == 0x103; t = t->m_base) {
    }
    return t;
}

// @ 0x10a05e60
bool Symbol_t::IsRCAED() const
{
    unsigned char k = m_kind & 0x1f;
    if (k != 0 && k < 0xf && k != 5)
        return true;
    return false;
}

// @ 0x10a05e80
Type_t const* Type_t::getMostBasicType() const
{
    Type_t const* t = this;
    while ((t->m_flags & 0x100) != 0)
        t = t->m_base;
    return t;
}

// @ 0x10a05ea0
bool Type_t::isUDT() const
{
    if ((m_flags & 0x600) == 0)
        return false;
    return true;
}

// @ 0x10a05ec0
// regs: this ebx, align on the stack
void Symbol_t::put_align(unsigned short align)
{
    if (align == 0) {
        m_f2 &= 0xfb;
        return;
    }
    m_f2 |= 4;
    if (m_key == 0)
        m_key = new_key();
    if (AlignDict == 0)
        AlignDict = DictNew(0x1f, LIFE_0, fnNumericKeyHash, fnNumericKeyEq, false, false);
    DictAtKeyPutValue(AlignDict, (void*)m_key, (void*)(unsigned int)align);
}

// @ 0x10a05f50
unsigned long __fastcall new_key(void)
{
    if (NextKey >= 0x7fffffff)
        FATAL(0x37);
    return NextKey++;
}

// @ 0x10a05f80: operator new(unsigned int, lifetime_e) is the inline one in c1.h

// @ 0x10a05fa0
// regs: this eax
Symbol_t* Type_t::getCSUTag() const
{
    if ((m_flags & 0x400) != 0)
        return m_tag;
    return 0;
}

// @ 0x10a05fc0
// regs: this eax
bool Symbol_t::IsTypedef() const
{
    if ((m_kind & 0x1f) == 10 && (m_flags20 & 7) == 7)
        return true;
    return false;
}

// @ 0x10a05fe0
// regs: this ecx (jumps through the scope's vtable slot 1)
void SymbolTableManager_t::EnterSymbolInCurrentScope(Symbol_t* sym) const
{
    typedef void (__thiscall* EnterVirt)(void*, Symbol_t*);
    void* scope = *m_pScope;
    ((EnterVirt*)*(void***)scope)[1](scope, sym);
}

// @ 0x10a05ff0
void Symbol_t::TextForDeprecated(Id_t* id)
{
    if (DeprecatedDict == 0)
        DeprecatedDict = NewDepDict(LIFE_0);
    DepBucket* b = DepDictFindBucket(DeprecatedDict, this, true);
    b->m_val = id;
}

// @ 0x10a06020
// regs: this esi
Id_t* Symbol_t::TextForDeprecated() const
{
    if (DeprecatedDict != 0) {
        for (DepBucket* b = DeprecatedDict->m_buckets[((unsigned long)this * 0x19660d + 0x3c6ef35f) %
                                                       DeprecatedDict->m_nBuckets];
             b != 0; b = b->m_next) {
            if (b->m_key == this) {
                if (b == 0)
                    return 0;
                return b->m_val;
            }
        }
    }
    return 0;
}

// @ 0x10a06060
// regs: this eax
Symbol_t* Symbol_t::SegmentInfo() const
{
    return SegDictValueAtKey(SegmentDict, m_key);
}

// @ 0x10a6e090 (static initializer): CurlyStack[] starts out as 128 copies of the default position
Position CurlyStack[128];
static struct CurlyStackInit {
    CurlyStackInit()
    {
        for (int i = 0; i < 128; i++)
            CurlyStack[i] = DefaultPosition;
    }
} s_curlyStackInit;
