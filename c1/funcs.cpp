// funcs.obj of c1.dll (0x10a271f0 to 0x10a28390, 4,338 bytes): function definitions. StartFunction/InternalStartFunction
// set up the formals scope and the per-function globals, chk_func_body/InternalFunctionOpenCurly open the body (browser
// regions, the exit label, the formals' storage classes), end_function/InternalEndFunction close it; plus the K&R formal
// helpers (OldStyleFormal, dflt_formal, CheckFListType, CheckFunctionParameters, fm_check) and a few Type_t/Symbol_t
// predicates the linker placed here. Status: src/c1/funcs.md.
#define C1_FILE "funcs.c"
#define TokenStreamStack c1h_TokenStreamStack          // c1.h's one-member stand-ins; a full class is below
#define tokenInputStack c1h_tokenInputStack
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
struct Id_t;
struct declspec_t;
class Declarator_t;
class DLSymbolList_t;
class DLSymbolBucket_t;
class SBR;
enum e_token_t { };
enum OPTYPE { };
enum PRAGMA_TYPE { };
enum NA_TYPE { };
enum WarningNumber { WARNING_MAX = 0x7fffffff };
enum FPM { FPM_4 = 4 };
#define ERR(n) ((ErrorNumber)(n))
#define WARN(n) ((WarningNumber)(n))

struct Id_t {
    unsigned char m_x0[4];
    char* m_name;                                    // +0x04
    unsigned long m_flags;                           // +0x08 bit 29 (0x20000000): main/WinMain candidate
};
class spId_t {                                       // an Id_t* handed around by value
public:
    Id_t* m_id;
};
class Type_t {                                       // 0x14 bytes
public:
    unsigned short m_code;                           // +0x00 bit 6: void; 0x100 modifier; 0x103 array; 0x100d ellipsis
    unsigned short m_quals;                          // +0x02 low 5 bits: calling convention (2 = __fastcall);
                                                     //       bit 13, 14: old-style / varargs; bit 9 (0x200): far pointer
    Type_t const* m_next;                            // +0x04 return type / pointee
    int* m_params;                                   // +0x08 function: [0] = count, [2..] = parameter types
    Type_t const* getFirstNonArrayType() const;                                             // 0x10a05e40 (ecx)
    Type_t const* getMostBasicType() const;                                                 // 0x10a05e80 (eax)
    unsigned long getSizeofAllocation() const;                                              // 0x10a31ac0
    unsigned short getModifiers() const;                                                    // 0x10a28270
    bool isFastcall() const;                                                                // 0x10a282a0
    Type_t const* updateNext(Type_t const*) const;                                          // 0x10a282e0
};
class Symbol_t {                                     // variable size
public:
    unsigned char m_kind : 5;                        // +0x00 6 procedure, 7/8 function, 0xb/0xc formal, 0x14 ...
    unsigned char m_bits0 : 3;
    unsigned char m_flags1;                          // +0x01 bit 0: defined; bit 6: ...; bit 7: in a PCH
    unsigned char m_flags2;                          // +0x02 bit 0: error
    unsigned char m_pad3;
    unsigned char m_flags4;                          // +0x04 bit 0: has __try; bit 5 (0x20): K&R size known
    unsigned char m_pad5[3];
    Id_t* m_id;                                      // +0x08
    unsigned char m_pad0c[4];
    unsigned char m_pad10[8];
    Type_t const* m_type;                            // +0x18
    unsigned long m_ordinal;                         // +0x1c bits 0..23
    unsigned long m_flags20;                         // +0x20 bits 0..2 storage class (4 auto); 0x100; bit 17; bit 14
    unsigned long m_value;                           // +0x24 (a K&R function: its formals' size; bit 0 on a default formal)
    unsigned char m_pad28[4];
    unsigned char m_pad2c;                           // +0x2c bit 0 prototype-less; bit 1 noreturn
    unsigned char m_flags2d;                         // +0x2d bit 4: has a code_seg
    unsigned char m_pad2e[2];
    bool IsRealMain() const;                                                                // 0x10a28320
    bool IsProcedure() const;                                                               // 0x10a28350
    bool IsAnyFunction() const;                                                             // 0x10a28370
};
struct DLSymbolBucket {                              // the name slot embedded in a symbol at +8
    Id_t* m_id;                                      // +0x00
    DLSymbolBucket* m_next;                          // +0x04
    unsigned char m_pad8[8];
    Type_t const* m_type;                            // +0x10 (the symbol's +0x18)
    unsigned char m_pad14[4];
    unsigned long m_flags20;                         // +0x18 (the symbol's +0x20)
    unsigned char m_pad1c[4];
    unsigned char m_value;                           // +0x1c... (the symbol's +0x24)
};
#define BUCKET_SYM(b) ((Symbol_t*)((char*)(b) - 8))
class DLSymbolList_t {
public:
    int m_x0;
    DLSymbolBucket* m_head;                          // +0x04
};
template<class T> class ForwardListIterator_t;
template<> class ForwardListIterator_t<DLSymbolBucket_t> {
public:
    ForwardListIterator_t(DLSymbolList_t const* list);                                      // 0x10a28220
    bool Iterate();                                                                         // 0x10a28240
    bool m_fHas;                                     // +0x00
    DLSymbolBucket* m_cur;                           // +0x04
};
class GTBFormalList {
public:
    enum FormalListKind_e { FLK_Unprototyped = 1, FLK_Ellipsis = 5, FLK_Prototype = 6 };
};
struct TypeNode {                                    // a function node of the declarator's type chain
    DLSymbolList_t* m_formals;                       // +0x00
    GTBFormalList::FormalListKind_e m_kind;          // +0x04
};
struct GrammarTypeBuilder {                          // 0x48 bytes
    unsigned char m_x0[0x18];
    TypeNode* m_head;                                // +0x18
    unsigned char m_x1c[0x1c];
    Type_t const* m_type;                            // +0x38 the declarator's function type
};

class SBR {
public:
    virtual void v0(); virtual void v1(); virtual void v2();
    virtual void BeginSymbols();                     // slot 3 (+0x0c)
    virtual void v4(); virtual void v5(); virtual void v6(); virtual void v7();
    virtual void DefineSymbol(Symbol_t*);            // slot 8 (+0x20)
    virtual void v9(); virtual void v10(); virtual void v11();
    virtual void FunctionStart(Symbol_t*);           // slot 12 (+0x30)
    void StartRgn(bool);                                                                    // 0x10a22960
};
struct IncrParseMgr {                                // vtable: slots 5 and 6 are the function-region callbacks
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4();
    virtual int FunctionStart(int, unsigned long pos, int macroDepth, FPM* pfpm);           // slot 5 (+0x14)
    virtual int FunctionEnd(int, unsigned long pos, int macroDepth, FPM* pfpm, bool* pf);   // slot 6 (+0x18)
};
struct PositionMapItem_t {
    unsigned long m_first;
    unsigned long m_second;
    unsigned long m_third;
};
class PositionMap_t {
public:
    PositionMapItem_t* findPosition(unsigned long key) const;                               // 0x10a0e9d0 (eax)
};
struct TokenStreamTop { unsigned char m_x[0x34]; unsigned char m_f34; };  // the front stream: bit 0 of +0x34 = incremental parse
class TokenStreamStack {                             // tokenInputStack
public:
    Position m_pos;                                  // +0x00
    TokenStreamTop** m_top;                          // +0x04
};
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560
extern PositionMap_t gPositionMap;                                                         // 0x10a8b2b8
extern PositionMapItem_t gPositionCache;                                                   // 0x10a8b2c4 last hit

struct OmpPrivatizedSyms_t { void* m_first; };

class SymScope {                                     // a scope (virtual)
public:
    virtual void v0();
    virtual void Declare(Symbol_t* sym);             // slot 1 (+4)
    virtual void v2(); virtual void v3();
    virtual DLSymbolBucket* Lookup(Id_t* id);        // slot 4 (+0x10)
};
class SymbolTableManager_t {
public:
    void AddFormalsScope(DLSymbolList_t* list);                                             // 0x10a56b50
    void DumpDeadTables() const;                                                            // 0x10a57170
    void EnterSymbolInGlobalScope(Symbol_t* sym) const;                                     // 0x10a28260
    SymScope* m_global;                              // +0x00
    SymScope* m_cur;                                 // +0x04
    SymScope* m_scopes[0x80];                        // +0x08
    unsigned char m_pad208[0x08];
    int m_f210;                                      // +0x210
};
// the first scope's index byte is at +0x208 (m_scopes[0x80] ends there)
#define SCOPE_INDEX(m) (*(unsigned char*)((char*)(m) + 0x208))
extern SymbolTableManager_t* SymTabMgr;                                                    // 0x10a8a5e0

class Declarator_t {                                 // 0x40 bytes, from LIFE_3
public:
    enum DeclaratorKind_t { DK_Normal = 0, DK_OldStyleFormal = 5 };
    void StartFunction(declspec_t* ds);                                                     // 0x10a272b0
    void TransformSymbolToFunction();                                                       // 0x10a27dd0
    Symbol_t* OldStyleFormal(declspec_t* ds);                                               // 0x10a28030
    Symbol_t* AttributeSymbol(declspec_t* ds);                                              // 0x10a33060
    Symbol_t* MakeSymbol(lifetime_e life) const;                                            // 0x10a2a530
    void TypeSymbol();                                                                      // 0x10a30f50
    Id_t* m_id;                                      // +0x00
    Symbol_t* m_sym;                                 // +0x04
    unsigned char m_pad8[4];
    GrammarTypeBuilder* m_gtb;                       // +0x0c
    Type_t const* m_type;                            // +0x10
    unsigned char m_pad14[0x1c];
    int m_kind;                                      // +0x30
    unsigned char m_pad34[4];
    unsigned char m_flags38;                         // +0x38 bit 3: a function declarator
    unsigned char m_flags39;                         // +0x39 bit 3: has a formal list; bit 4: K&R-style
    unsigned char m_pad3a[6];
};

// other modules
extern Symbol_t* Current_function;                                                         // 0x10ab5f40
extern Symbol_t* ParentEsu;                                                                // 0x10a8bcd8
extern Type_t const* g_pReturnType;                                                        // 0x10a8a55c current function's return type
extern Type_t const* DefaultIntType;                                                       // 0x10a8a584
extern Type_t const* g_pFormalTypeAbs;                                                     // 0x10a8a57c the type given to an `int`-defaulted formal
extern Type_t const* ZeroOperandType;                                                      // 0x10a8a5c0
extern Id_t* g_idMain;                                                                     // 0x10a8ae6c
extern Id_t* g_idWMain;                                                                    // 0x10a8ae78
extern Id_t* g_idDummySym;                                                                 // 0x10a8ae64
extern unsigned int LexState;                                                              // 0x10a8af8c
extern unsigned int LexState2;                                                             // 0x10a8af90
extern unsigned long NextKey;                                                              // 0x10a8af64
extern bool g_fCxxComments;                                                                // 0x10a8b2ec
extern unsigned char g_fOpt323;                                                            // 0x10a8b323
extern unsigned char g_fOpt32e;                                                            // 0x10a8b32e
extern unsigned char g_fPragma2fc;                                                         // 0x10a8b2fc
extern unsigned char g_fFastcallWarned;                                                    // 0x10a8ca24
extern int g_curSomething;                                                                 // 0x10a8a3cc (set to -1)
extern int** g_pCodeSegStack;                                                              // 0x10a8a530
extern int** g_pCodeSegStack2;                                                             // 0x10a8a540
extern lifetime_e currentTreeLife;                                                         // 0x10a8a300
extern int zgDepth;                                                                        // 0x10a8a3c8
extern void* LocalStaticAliases;                                                           // 0x10a8a3ec
extern unsigned int sizeSymAlloc[];                                                        // 0x10a8a3f0
extern bool PchFileCreated;                                                                // 0x10a8bcbb
extern bool PchMustCreate;                                                                 // 0x10a8bccc
extern bool fVoidMainChanged;                                                              // 0x10a8bcd1
extern bool g_fEditAndContinueNeeds__LINE__Var;                                            // 0x10a8bcd3
extern bool PragmaAutoInline;                                                              // 0x10a8bcf9
extern bool AutoInline;                                                                    // 0x10a8bcfa
extern bool ExplicitComdat;                                                                // 0x10a8bcfb
extern bool NoExpansion;                                                                   // 0x10a8bd0a
extern unsigned short LexicalIndex;                                                        // 0x10a8bd18
extern unsigned char* pStringBuffer;                                                       // 0x10a8bd1c
extern int iStructuredBlockLevel;                                                          // 0x10a8bd38
extern int iParallelRegionLevel;                                                           // 0x10a8bd3c
extern FPM fpm;                                                                            // 0x10a8bd94
extern SBR* pSbr;                                                                          // 0x10a8bdac
extern int Fdepth;                                                                         // 0x10a8be00
extern unsigned char blkDefaultNoneScope;                                                  // 0x10aa492b
extern int SBR_BufferMacro;                                                                // 0x10aa492c
extern IncrParseMgr* pIPM;                                                                 // 0x10aa4ac4
extern unsigned char Lex_level;                                                            // 0x10aa54e1
extern unsigned char BlockScope;                                                           // 0x10aa54e2
extern OmpPrivatizedSyms_t privateSyms;                                                    // 0x10aa9d0c
extern unsigned char SymbolLevel;                                                          // 0x10aa9d16
extern bool Out_funcdef;                                                                   // 0x10ab1de3
extern unsigned char StringBuffer[];                                                       // 0x10ab1de8
extern char* SourceBrowserNam;                                                             // 0x10ab5eb0
extern int Macro_depth;                                                                    // 0x10ab5ec4
extern GTBFormalList::FormalListKind_e CurrFormalListType;                                 // 0x10ab5ec8
extern GTBFormalList::FormalListKind_e XformedFormalListType;                              // 0x10ab5ecc
extern int Dump_tables;                                                                    // 0x10ab5ee4
extern struct s_tree* Exit_label;                                                          // 0x10ab5ef4
extern Symbol_t* pSymBitTemp;                                                              // 0x10ab5f04
extern DLSymbolList_t* CurrFormalList;                                                     // 0x10ab5f20
extern DLSymbolList_t* XformedFormalList;                                                  // 0x10ab5f24
extern unsigned int CurFuncNumFormals;                                                     // 0x10ab5f28
extern unsigned int StrNoInCurFunc;                                                        // 0x10ab5f38
extern Position CurFuncStartPos;                                                           // 0x10abc5c0
struct s_tree {                                      // an expression node, 0x18 bytes
    unsigned short m_op;                             // +0x00
    unsigned char m_pad2[2];
    unsigned char m_flags4;                          // +0x04
    unsigned char m_flags5;                          // +0x05 bits 2..3: ValueSize
    unsigned char m_flags6;                          // +0x06 low 3 bits: node kind; 0x83 constant
    unsigned char m_pad7;
    Type_t const* m_type;                            // +0x08
    unsigned long m_x0c;                             // +0x0c
    struct { unsigned long m_lo; unsigned long m_hi; } m_val;   // +0x10
};
class CurrentTreeWalker {                            // 0x10abc5e0
public:
    s_tree* m_tree;
    int m_x4;
    unsigned char m_f8;
};
extern CurrentTreeWalker currentTreeWalker;                                                // 0x10abc5e0
#define POSKEY(p) (*(unsigned long const*)&(p))      // Position is one pointer-sized word

void __cdecl error(ErrorNumber, ...);
bool __cdecl warning(int, WarningNumber, ...);                                             // 0x10a50aa0
Symbol_t* __fastcall AllocSymbol(unsigned char kind, Id_t* id, lifetime_e life);           // 0x10a213e0
void __fastcall AddSegmentIndir(Symbol_t*, Symbol_t*);                                     // 0x10a43990
Type_t const* __fastcall hash_type(Type_t*);                                               // 0x10a43640
bool __fastcall TypesAreEqualFullCheck(Type_t const* const, Type_t const* const);          // 0x10a44220
int __fastcall void_ptr(Type_t const*);                                                    // 0x10a29be0
int __fastcall SameAttributes(unsigned short, unsigned short);                             // 0x10a42d40
s_tree* __fastcall MakeMyLabel(NA_TYPE);                                                   // 0x10a29aa0
s_tree* __fastcall build_snode(Symbol_t*, bool);                                           // 0x10a42e40
void __fastcall ToilStartFunc(int);                                                        // 0x10a3bb70
void __fastcall ttoil_1(s_tree*);                                                          // 0x10a3a570
void __fastcall op_toil(OPTYPE, s_tree*);                                                  // 0x10a3b090
void __fastcall LabelToil(s_tree*);                                                        // 0x10a3b8b0
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
void __fastcall InternalLeaveBlock();                                                      // 0x10a34f50
void __fastcall CollectDefdFuncs_setup(Symbol_t*);                                         // 0x10a3cb90
void __fastcall CollectDefdFuncs(Symbol_t*);                                               // 0x10a3cc60
void __fastcall ZgSymbol(Symbol_t*, _iobuf*);                                              // 0x10a455c0
void __fastcall DeallocAllZGbuffs();                                                       // 0x10a46880
void __fastcall emit__LINE__Var();                                                         // 0x10a626f0

// funcs.obj
void __fastcall EmitFunctionStartBrowserInfo();
Symbol_t* __fastcall InternalStartFunction(Symbol_t*);
unsigned long __fastcall cbFormalsOldStyle(DLSymbolList_t*);
void __fastcall CheckFunctionParameters(Type_t const*, DLSymbolList_t*);
void __fastcall chk_func_body();
void __fastcall InternalFunctionOpenCurly();
void __fastcall InternalEndFunction(int);
void __fastcall end_function();
GTBFormalList::FormalListKind_e __fastcall CheckFListType(DLSymbolList_t*);
int __fastcall fm_check(Type_t const*, Type_t const*);
Symbol_t* __fastcall DefaultFunction(spId_t, unsigned char, unsigned char, Type_t const*);
Symbol_t* __fastcall dflt_formal(spId_t);

// save the tree walker's tree and flag, point it at `walker`, restore on scope exit
struct WalkerScope {
    s_tree* m_saved;
    unsigned char m_savedFlag;
    WalkerScope(s_tree* walker)
    {
        m_saved = currentTreeWalker.m_tree;
        m_savedFlag = currentTreeWalker.m_f8;
        currentTreeWalker.m_f8 = 0;
        currentTreeWalker.m_tree = walker;
    }
    ~WalkerScope()
    {
        currentTreeWalker.m_tree = m_saved;
        currentTreeWalker.m_f8 = m_savedFlag;
    }
};

#define CUR_FILE_FATAL(line) fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, line)

// the number a symbol gets the first time it is needed (Symbol_t +0x1c bits 0..23)
static __forceinline void AssignOrdinal(Symbol_t* s)
{
    if (NextKey > 0x7ffffffe)
        fatal((FatalNumber)0x37);
    unsigned long x = s->m_ordinal ^ NextKey;
    NextKey++;
    s->m_ordinal ^= x & 0xffffff;
}

// the position of the current token translated through the position map (the original's inline lookup)
static __forceinline unsigned long TranslatedPos()
{
    unsigned long key = POSKEY(tokenInputStack.m_pos);
    PositionMapItem_t* it = (gPositionCache.m_first == key) ? &gPositionCache : gPositionMap.findPosition(key);
    return (it->m_second - it->m_first) + key;
}

// @ 0x10a271f0
void __fastcall EmitFunctionStartBrowserInfo()
{
    int saved = SBR_BufferMacro;
    SBR_BufferMacro = 0;
    pSbr->BeginSymbols();
    Symbol_t* f = Current_function;
    if ((f->m_ordinal & 0xffffff) == 0)
        AssignOrdinal(f);
    pSbr->DefineSymbol(f);
    pSbr->FunctionStart(Current_function);
    SBR_BufferMacro = saved;
    for (DLSymbolBucket* b = CurrFormalList ? CurrFormalList->m_head : 0; b; b = b->m_next) {
        if (b->m_type != 0)
            pSbr->DefineSymbol(BUCKET_SYM(b));
    }
}

// @ 0x10a272b0
// regs: ds eax, this ecx
void Declarator_t::StartFunction(declspec_t* ds)
{
    m_flags38 |= 8;
    m_sym = AttributeSymbol(ds);
    unsigned char k = m_sym->m_kind;
    if (k != 7 && k != 8) {
        Symbol_t* s = m_sym;
        if (k == 6) {
            if (s == 0)
                s = MakeSymbol((lifetime_e)(int)this);
            error(ERR(0x879), s);
        } else {
            if (s == 0)
                s = MakeSymbol((lifetime_e)(int)this);
            error(ERR(0x806), 0x53, s);
        }
        m_sym->m_flags2 |= 1;
        XformedFormalList = 0;
        CurrFormalList = 0;
        XformedFormalListType = (GTBFormalList::FormalListKind_e)0;
        CurrFormalListType = (GTBFormalList::FormalListKind_e)0;
        Current_function = 0;
        ParentEsu = 0;
        LexState = (LexState & 0xffffbfbf) | 0x200000;
        return;
    }
    if (!(m_flags39 & 8)) {
        Symbol_t* s = m_sym;
        if (s == 0)
            s = MakeSymbol((lifetime_e)(int)this);
        error(ERR(0x89e), s);
        XformedFormalList = 0;
    } else if (XformedFormalListType == 4) {
        error(ERR(0x807));
    } else if (g_fOpt323 && XformedFormalListType == 2 && (m_sym->m_pad2c & 1)) {
        error(ERR(0xa84), m_sym->m_id->m_name);
    }
    Symbol_t* s = m_sym;
    if (((s->m_flags20 >> 0x11) & 1) && !(s->m_flags20 & 0x100) && !(LexState & 0x80)) {
        if (s == 0)
            s = MakeSymbol((lifetime_e)(int)this);
        error(ERR(0x9bb), s, 0x176);
    }
    if (*(int*)(**g_pCodeSegStack + 8) != 0)
        AddSegmentIndir(m_sym, (Symbol_t*)g_pCodeSegStack);
    Current_function = InternalStartFunction(m_sym);
    CurrFormalList = XformedFormalList;
    CurrFormalListType = XformedFormalListType;
    if ((m_sym->m_pad2c & 2) && !((m_sym->m_type->m_next->m_code >> 6) & 1))
        warning(3, WARN(0x286));
    if (!((g_pReturnType->m_code >> 6) & 1) && g_pReturnType->getSizeofAllocation() == 0)
        error(ERR(0x81f), Current_function, g_pReturnType, g_pReturnType->m_params);
    Id_t* id = Current_function->m_id;
    if ((((id->m_flags & 0x20000000) && id == g_idMain) || id == g_idWMain) && ((g_pReturnType->m_code >> 6) & 1)) {
        // main() declared void: make it return int
        Current_function->m_type = Current_function->m_type->updateNext(DefaultIntType);
        g_pReturnType = DefaultIntType;
        fVoidMainChanged = true;
    }
}

// @ 0x10a27510
// regs: sym eax
Symbol_t* __fastcall InternalStartFunction(Symbol_t* sym)
{
    AutoInline = PragmaAutoInline;
    g_pReturnType = sym->m_type->m_next;
    LexState2 &= 0xffffff7f;
    ExplicitComdat = false;
    NoExpansion = false;
    SymTabMgr->AddFormalsScope(XformedFormalList);
    Lex_level = 1;
    BlockScope = 1;
    LexicalIndex = 1;
    StrNoInCurFunc = 0;
    CurFuncStartPos = tokenInputStack.m_pos;
    g_curSomething = -1;
    iStructuredBlockLevel = 0;
    iParallelRegionLevel = 0;
    blkDefaultNoneScope = 0;
    privateSyms.m_first = 0;
    CollectDefdFuncs_setup(sym);
    g_fEditAndContinueNeeds__LINE__Var = false;
    return sym;
}

// @ 0x10a275b0
unsigned long __fastcall cbFormalsOldStyle(DLSymbolList_t*)
{
    unsigned long cb = 0;
    for (DLSymbolBucket* b = CurrFormalList ? CurrFormalList->m_head : 0; b; b = b->m_next) {
        Type_t const* t = b->m_type;
        unsigned long n;
        if (!(t->m_code & 0x100) || (t->m_code & 0x10f) != 0x103)
            n = t->getSizeofAllocation();
        else
            n = (t->m_next->m_quals & 0x200) ? 8 : 4;         // an array parameter passes as a (far) pointer
        cb += (n + 3) & ~3u;
    }
    return cb;
}

// @ 0x10a27620
// regs: fnType [esp+4]
void __fastcall CheckFunctionParameters(Type_t const* fnType, DLSymbolList_t*)
{
    DLSymbolBucket* b = XformedFormalList ? XformedFormalList->m_head : 0;
    int nParams = fnType->m_params[0];
    if (b == 0) {
        if ((fnType->m_quals >> 0xe) & 1)
            return;
        if (nParams == 0)
            return;
        if (XformedFormalListType != 1)
            return;
        warning(1, WARN(0x1a));
        return;
    }
    Symbol_t* s = BUCKET_SYM(b);
    if (nParams < 1) {
        if (XformedFormalListType == 2)
            return;
        if (((fnType->m_quals >> 0xe) & 1) == 0) {
            if (((fnType->m_quals >> 0xd) & 1) == 0)
                return;
            if (b->m_type->m_code != 0x100d)
                return;
            if (g_fCxxComments) {
                warning(1, WARN(0x34));
                return;
            }
            error(ERR(0x85e));
            return;
        }
        warning(1, WARN(0x1b));
        return;
    }
    int* pt = fnType->m_params + 2;
    int i = 1;
    while (s->m_kind != 0xb && s->m_kind != 0xc) {
        if (b)
            b = b->m_next;
        s = BUCKET_SYM(b);
    }
    Type_t const* first = s->m_type;
    if (((fnType->m_quals >> 0xe) & 1) == 0) {
        if (first == ZeroOperandType || TypesAreEqualFullCheck(first, ZeroOperandType)) {
            warning(1, WARN(0x1a));
            return;
        }
    } else if (first != ZeroOperandType && !TypesAreEqualFullCheck(first, ZeroOperandType)) {
        warning(1, WARN(0x1b));
        return;
    }
    while (i <= nParams) {
        Type_t const* want = (Type_t const*)*pt;
        if (want != s->m_type && !TypesAreEqualFullCheck(want, s->m_type) && fm_check(s->m_type, want) == 0)
            warning(1, WARN(0x1c), i);
        pt++;
        i++;
        if (b == 0) {
            s = 0;
            break;
        }
        b = b->m_next;
        for (;;) {
            if (b == 0) {
                s = 0;
                goto done;
            }
            s = BUCKET_SYM(b);
            if (s->m_kind == 0xb || s->m_kind == 0xc)
                break;
            b = b->m_next;
        }
    }
done:
    if (i != nParams + 1 || (s != 0 && !((short)fnType->m_quals < 0))) {
        warning(1, WARN(0x1d));
        return;
    }
}

// @ 0x10a27820
void __fastcall chk_func_body()
{
    if (Current_function == 0)
        return;
    Type_t const* ft = Current_function->m_type;
    bool fWasIncremental = ((**tokenInputStack.m_top).m_f34 & 1) != 0;
    if (fWasIncremental) {
        unsigned long pos = TranslatedPos();
        if (pIPM->FunctionStart(0, pos, Macro_depth, &fpm) == 0)
            CUR_FILE_FATAL(0x960);
        if (Fdepth == 0)
            pSbr->StartRgn(true);
        if (SourceBrowserNam)
            EmitFunctionStartBrowserInfo();
    }
    InternalFunctionOpenCurly();
    if (!g_fFastcallWarned && ft->isFastcall() && g_fOpt32e) {
        warning(1, WARN(0x7c), 1);
        g_fFastcallWarned = 1;
    }
    if (!Out_funcdef) {
        Type_t const* t = ft;
        if ((ft->m_code & 0x10f) == 0x103)
            t = ft->m_next->getFirstNonArrayType();
        if ((t->m_quals & 0x1f) == 3 || ft->isFastcall()) {
            unsigned long cb = cbFormalsOldStyle(0);
            if (!(Current_function->m_flags4 & 0x20)) {
                if (cb > 0xffff)
                    fatal_varargs((FatalNumber)0x1fc, Current_function);
                Current_function->m_flags4 |= 0x20;
                Current_function->m_value = cb & 0xffff;
            } else if (cb != Current_function->m_value) {
                error(ERR(0xa95), Current_function);
            }
        }
    }
    if (CurrFormalListType == 1)
        CurrFormalListType = (GTBFormalList::FormalListKind_e)5;
    if (Out_funcdef) {
        zgDepth++;
        ZgSymbol(Current_function, 0);
        DeallocAllZGbuffs();
    }
    if (g_fPragma2fc && !Out_funcdef)
        op_pragma((PRAGMA_TYPE)0x11);
    LexState |= 0x4000;
}

// @ 0x10a279c0
void __fastcall InternalFunctionOpenCurly()
{
    Symbol_t* f = Current_function;
    f->m_flags1 |= 1;
    if (PchMustCreate && !PchFileCreated)
        f->m_flags1 |= 0x80;
    int* seg = *g_pCodeSegStack2;
    CurFuncNumFormals = 0;
    if (seg[2] != 0)
        f->m_flags2d |= 0x10;
    if (!Out_funcdef) {
        ToilStartFunc((int)seg);
        Exit_label = MakeMyLabel((NA_TYPE)0x1f);
        {
            WalkerScope w(0);
            op_toil((OPTYPE)0x53, 0);
        }
        {
            WalkerScope w(0);
            op_toil((OPTYPE)0x53, 0);
        }
        s_tree* sn = Current_function ? build_snode(Current_function, false) : 0;
        Type_t const* st = sn->m_type;
        s_tree* t = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
        t->m_flags6 = 2;
        t->m_op = 0xfa;
        *(s_tree**)&t->m_val = sn;
        t->m_val.m_hi = 0;
        t->m_type = st;
        {
            WalkerScope w(t);
            ttoil_1(t);
        }
        for (DLSymbolBucket* b = CurrFormalList ? CurrFormalList->m_head : 0; b; b = b->m_next) {
            Symbol_t* s = BUCKET_SYM(b);
            unsigned char k = s->m_kind;
            if (k == 0xb || k == 0xc) {
                if ((s->m_flags20 & 7) == 0)
                    s->m_flags20 = (s->m_flags20 & ~3u) | 4;
                Type_t const* ty = s->m_type;
                if (ty != 0 && ty != ZeroOperandType && !TypesAreEqualFullCheck(ty, ZeroOperandType))
                    CurFuncNumFormals++;
            }
        }
    }
}

// @ 0x10a27b40
// regs: fLeaveOpen [esp+4]
void __fastcall InternalEndFunction(int fNoReturnValue)
{
    if (Current_function != 0) {
        if (!Out_funcdef) {
            if (fNoReturnValue == 0)
                op_pragma((PRAGMA_TYPE)1);
            LabelToil(Exit_label);
            if (g_fPragma2fc)
                op_pragma((PRAGMA_TYPE)0x12);
            WalkerScope w(0);
            op_toil((OPTYPE)0x47, 0);
        }
        InternalLeaveBlock();
        SymTabMgr->DumpDeadTables();
        if (!Out_funcdef) {
            s_tree* t = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
            t->m_flags6 = 3;
            t->m_op = 0x21;
            t->m_type = DefaultIntType;
            t->m_val.m_lo = 0;
            t->m_val.m_hi = 0;
            t->m_flags6 = 0x83;
            t->m_flags5 = (t->m_flags5 & 0xf3) | 2;
            WalkerScope w(t);
            op_toil((OPTYPE)0x54, t);
        }
    }
    SymTabMgr->m_f210 = 0;
    CollectDefdFuncs(Current_function);
    g_pReturnType = 0;
    pSymBitTemp = 0;
    Dump_tables = 0;
    Lex_level = 0;
    BlockScope = 0;
    ParentEsu = 0;
    LexicalIndex = 0;
    pStringBuffer = StringBuffer;
}

// @ 0x10a27ca0
void __fastcall end_function()
{
    bool fEnc = g_fEditAndContinueNeeds__LINE__Var;
    FPM local = fpm;
    bool fIncremental = ((**tokenInputStack.m_top).m_f34 & 1) != 0;
    if (Current_function != 0) {
        bool fEmitLine = false;
        bool fRgn;
        if (fIncremental) {
            unsigned long pos = TranslatedPos();
            fEmitLine = fEnc;
            if (pIPM->FunctionEnd(0, pos, Macro_depth, &local, &fRgn) == 0)
                CUR_FILE_FATAL(0xd12);
        }
        InternalEndFunction((Current_function->m_flags1 >> 6) & 1);
        if (fIncremental) {
            fRgn = local == FPM_4;
            if (Fdepth == 0)
                pSbr->StartRgn(local == FPM_4);
            if (fEmitLine)
                emit__LINE__Var();
        }
    }
    g_curSomething = 0;                               // 0x10a8ad38
    if (Current_function != 0) {
        LexState &= 0xffffbfff;
        XformedFormalList = 0;
        CurrFormalList = 0;
        XformedFormalListType = (GTBFormalList::FormalListKind_e)0;
        CurrFormalListType = (GTBFormalList::FormalListKind_e)0;
        Current_function = 0;
        LocalStaticAliases = 0;
        fpm = local;
    }
}

// @ 0x10a27dd0
// regs: this esi
void Declarator_t::TransformSymbolToFunction()
{
    TypeNode* node = m_gtb->m_head;
    Type_t const* ft = m_gtb->m_type;
    m_flags39 |= 8;
    XformedFormalList = node->m_formals;
    XformedFormalListType = node->m_kind;
    if (((ft->m_quals >> 0xe) & 1) == 0) {
        if (XformedFormalListType == 2) {
            Symbol_t* s = m_sym;
            if (s == 0)
                s = MakeSymbol((lifetime_e)2);
            warning(4, WARN(0x83), s);
            m_flags39 |= 0x10;
            return;
        }
    } else {
        XformedFormalListType = (GTBFormalList::FormalListKind_e)5;
    }
    m_flags39 &= ~0x10;
}

// @ 0x10a27e40
// regs: list eax
GTBFormalList::FormalListKind_e __fastcall CheckFListType(DLSymbolList_t* list)
{
    int state = 1;
    for (DLSymbolBucket* b = list ? list->m_head : 0; b; b = b->m_next) {
        Symbol_t* s = BUCKET_SYM(b);
        bool dflt = (((unsigned char*)s)[0x24] & 1) != 0;       // an undeclared K&R formal (dflt_formal)
        switch (state) {
        case 1:
            if (s->m_kind == 0xc)
                state = 4;
            else if (s->m_kind == 0xb)
                state = (dflt ? 0 : 1) | 2;
            break;
        case 2:
            if (s->m_kind == 0xc) {
                error(ERR(0x84a), 0x54, b->m_type);
            } else if (s->m_kind == 0xb && !dflt) {
                if (b->m_id == g_idDummySym && g_fCxxComments)
                    warning(4, WARN(0xca));
                else
                    error(ERR(0x84a), 0x53, s);
            }
            break;
        case 3:
        case 4:
            if (s->m_kind == 0xc)
                state = 4;
            else if (s->m_kind == 0xb && dflt)
                error(ERR(0x821), s);
            break;
        }
    }
    return (GTBFormalList::FormalListKind_e)state;
}

// @ 0x10a27f50
// regs: a esi, b edx
int __fastcall fm_check(Type_t const* a, Type_t const* b)
{
    unsigned short cb = b->m_code;
    if (cb == 0x100d) {
        if (a->m_code == 0x100d)
            return 1;
        if (g_fCxxComments) {
            warning(4, WARN(0xd4));
            return 1;
        }
        return 0;
    }
    unsigned short ca = a->m_code;
    if (ca == 0x100d)
        return 0;
    if ((cb & 0x100) && void_ptr(b)) {
        Type_t const* pb = b;
        bool structural = false;
        do {
            if (!(a->m_code & 0x100)) {
                structural = true;
                break;
            }
            pb = pb->m_next;
            a = a->m_next;
        } while (pb->m_code & 0x100);
        if (!structural) {
            Type_t const* ma = a->getMostBasicType();
            unsigned short qa = ma->m_quals;
            Type_t const* mb = b->getMostBasicType();
            if ((qa & 0x1f) != 0 || (mb->m_quals & 0x1f) != 0)
                return SameAttributes(qa, mb->m_quals);
            return 1;
        }
    }
    if (!(cb & 0x200) || !(ca & 0x210)) {
        if (!(cb & 0x210))
            return 0;
        if (!(ca & 0x200))
            return 0;
    }
    return 1;
}

// @ 0x10a28030
// regs: this eax
Symbol_t* Declarator_t::OldStyleFormal(declspec_t*)
{
    Id_t* id = m_id;
    unsigned char idx = SCOPE_INDEX(SymTabMgr);
    DLSymbolBucket* found;
    for (;;) {
        found = SymTabMgr->m_scopes[idx]->Lookup(id);
        if (found != 0)
            break;
        if (idx-- == 0) {
            found = 0;
            break;
        }
    }
    Symbol_t* s = found ? *(Symbol_t**)found : 0;
    if (s == 0) {
        error(ERR(0x825), m_id);
        return 0;
    }
    if (s->m_flags20 & 7) {
        error(ERR(0x822), m_id);
        return 0;
    }
    m_kind = DK_OldStyleFormal;
    TypeSymbol();
    if ((m_type->m_code & 0x1fff) == 0x26)
        s->m_type = g_pFormalTypeAbs;
    else
        s->m_type = m_type;
    return s;
}

// @ 0x10a280e0
// regs: the Id_t* and the type are stack arguments
Symbol_t* __fastcall DefaultFunction(spId_t id, unsigned char kind, unsigned char level, Type_t const* type)
{
    Symbol_t* s = AllocSymbol(kind, id.m_id, (lifetime_e)0);
    unsigned long f = (s->m_flags20 & 0xfffffff9) | 1;
    s->m_flags20 = f;
    s->m_flags20 = 0;
    s->m_flags20 ^= (s->m_flags20 ^ (unsigned long)((int)(f << 0x1d) >> 0x1d)) & 7;     // storage class: extern
    AssignOrdinal(s);
    ((unsigned char*)s)[3] &= 0xfc;
    s->m_type = type;
    SymbolLevel = level;
    if (level == 0) {
        SymTabMgr->m_global->Declare(s);
        return s;
    }
    SymTabMgr->m_cur->Declare(s);
    return s;
}

// @ 0x10a28190
// regs: id [esp+4]
Symbol_t* __fastcall dflt_formal(spId_t id)
{
    Symbol_t* s = (Symbol_t*)HeapManager::ActiveHeaps[2].AllocEven((sizeSymAlloc[0xb] + 3) & ~3);
    if (s) {
        *(unsigned char*)s = (*(unsigned char*)s & 0xeb) | 0xb;
        ((DLSymbolBucket*)((char*)s + 8))->m_id = id.m_id;
        ((DLSymbolBucket*)((char*)s + 8))->m_next = 0;
    }
    s->m_type = DefaultIntType;
    if (NextKey >= 0x7fffffff)
        fatal((FatalNumber)0x37);
    unsigned long x = s->m_ordinal ^ NextKey;
    NextKey++;
    s->m_ordinal ^= x & 0xffffff;
    ((unsigned char*)s)[0x24] |= 1;
    SymTabMgr->m_cur->Declare(s);
    return s;
}

// @ 0x10a28220
// regs: this eax, list ecx
ForwardListIterator_t<DLSymbolBucket_t>::ForwardListIterator_t(DLSymbolList_t const* list)
{
    if (list) {
        m_cur = list->m_head;
        m_fHas = m_cur != 0;
        return;
    }
    m_cur = 0;
    m_fHas = false;
}

// @ 0x10a28240
bool ForwardListIterator_t<DLSymbolBucket_t>::Iterate()
{
    if (m_cur == 0)
        return false;
    m_cur = m_cur->m_next;
    return m_cur != 0;
}

// @ 0x10a28260
void SymbolTableManager_t::EnterSymbolInGlobalScope(Symbol_t* sym) const
{
    m_global->Declare(sym);
}

// @ 0x10a28270
unsigned short Type_t::getModifiers() const
{
    if ((m_code & 0x10f) == 0x103)
        return m_next->getFirstNonArrayType()->m_quals & 0x1f;
    return m_quals & 0x1f;
}

// @ 0x10a282a0
bool Type_t::isFastcall() const
{
    if ((m_code & 0x10f) == 0x103)
        return (m_next->getFirstNonArrayType()->m_quals & 0x1f) == 2;
    return (m_quals & 0x1f) == 2;
}

// @ 0x10a282e0
// regs: this eax, next ecx
Type_t const* Type_t::updateNext(Type_t const* next) const
{
    if (m_next != next) {
        unsigned char copy[0x14];
        memcpy(copy, this, 0x14);
        ((Type_t*)copy)->m_next = next;
        return hash_type((Type_t*)copy);
    }
    return this;
}

// @ 0x10a28320
// regs: this eax
bool Symbol_t::IsRealMain() const
{
    Id_t* id = m_id;
    if (((id->m_flags & 0x20000000) && id == g_idMain) || id == g_idWMain)
        return true;
    return false;
}

// @ 0x10a28350
bool Symbol_t::IsProcedure() const
{
    unsigned char k = m_kind;
    return k == 7 || k == 8 || k == 6;
}

// @ 0x10a28370
bool Symbol_t::IsAnyFunction() const
{
    unsigned char k = m_kind;
    return k == 0x14 || k == 7 || k == 6;
}
