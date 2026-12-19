// grammar.obj: the C front end's yacc parser (PrimaryParser::Parse, the reduction actions) and its helpers.
// c1.dll 0x10a1da10-0x10a2155b, 22 functions (+ 2 unnamed statics, the syntax-error reporters). First draft:
// every function written; the yacc tables (yyact, yypact, ... in .rdata) are data and are not part of the source.
// Status: src/c1/grammar.md.
//
// Reading Parse: it is the byte-oriented yacc skeleton (yyexca/yypact/yyact/yychk/yydef/yyr1/yyr2/yypgo/yyrecover)
// of a grammar with 0x14b rules; the stacks live in the PrimaryParser object (CurrentPrimaryParser; `this` is
// never read). A rule's right-hand side is yypvt[-(n-1)]..yypvt[0] ($1..$n), `yyval` is $$ (a 0x28-byte
// s_lextype copied from $1 before the action). The action `switch` is on the rule number.
#define TokenStreamStack c1h_TokenStreamStack          // c1.h's one-member stand-ins; a full class is below
#define tokenInputStack c1h_tokenInputStack
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack
#include <stdarg.h>
#include <stdexcept>

/* local declarations: to merge into the shared headers */

// ---------------------------------------------------------------------------------------------------- types
class Token;
class Symbol_t;
class Type_t;
struct Id_t;
struct s_tree;
struct s_string;
class Declarator_t;
class GrammarTypeBuilder;
class GTBFormalList;
class DLSymbolList_t;
class CAttributeInfo;
class OmpDirectiveData_t;
class OmpClauseVarList_t;
class OmpPrivatizedSyms_t;
class CVTypeBuffer_t;
class LifetimeStack;

enum e_token_t { };
enum OPTYPE { };
enum PRAGMA_TYPE { };
enum NA_TYPE { };
enum WarningNumber { };
enum MessageNumber { };
enum PchXResCode_t { };
enum PchXState_t { };
enum CAttributeUsage_e { };
#define ERR(n) ((ErrorNumber)(n))
#define WARN(n) ((WarningNumber)(n))
#define TOKEN(n) ((e_token_t)(n))
#define PRAGMA(n) ((PRAGMA_TYPE)(n))

// Token kinds this module tests (the numbers are the scanner's; names ours).
enum {
    TOK_EOF = 0, TOK_ID = 2, TOK_STRING = 3, TOK_RCURLY = 0x14, TOK_LCURLY = 0x15, TOK_LPAREN = 0x34,
    TOK_RPAREN = 0x35, TOK_SEMI = 0x36, TOK_NONE = 0x86, TOK_BAD = 0xfb
};

class spId_t {                                       // an Id_t* handed around by value
public:
    Id_t* m_id;
};

struct u_value {                                     // a constant's value (C_value: +0 low, +4 high)
    unsigned int m_lo;
    unsigned int m_hi;
};

struct s_string {                                    // a string constant's characters
    unsigned char* m_chars;                          // +0x00
    unsigned int m_cb;                               // +0x04
};

struct s_tree {                                      // an expression node, 0x18 bytes from the lifetime heaps
    unsigned short m_op;                             // +0x00
    unsigned char m_pad2[2];
    unsigned char m_flags4;                          // +0x04 bit 7: set on completed calls
    unsigned char m_sizeBits;                        // +0x05 bits 1..3: ValueSize
    unsigned char m_flags;                           // +0x06 (low 3 bits: node kind; 0x83 constant)
    unsigned char m_pad7;
    Type_t const* m_type;                            // +0x08
    s_tree* m_last;                                  // +0x0c argument lists: the last argument
    union {
        struct { unsigned int m_lo; unsigned int m_hi; } m_val;    // +0x10 a constant
        s_string m_str;                              // +0x10 a string literal
        void* m_ref;                                 // +0x10 a symbol
    };
};
C1_SIZE(s_tree, 0x18);

struct s_stack {                                     // loop/switch label stacks (Start, Break, Continue, Case, Default)
    s_stack* m_prev;                                 // +0x00
    s_tree* m_label;                                 // +0x04
};

class Type_t {                                       // 0x14 bytes, hash-consed by hash_type
public:
    unsigned short m_code;                           // +0x00
    unsigned short m_quals;                          // +0x02 const/volatile/... bits
    unsigned int m_a;                                // +0x04
    unsigned int m_b;                                // +0x08
    unsigned int m_c;                                // +0x0c
    unsigned int m_d;                                // +0x10
    Type_t const* addQualifiers(unsigned short q) const;   // 0x10a21450
};
Type_t const* __fastcall hash_type(Type_t*);                                               // 0x10a43640

class Symbol_t {                                     // variable size (sizeSymAlloc[kind])
public:
    unsigned char m_kind : 5;                        // +0x00
    unsigned char m_bits0 : 3;
    unsigned char m_flags1;                          // +0x01 bit 1: set on error symbols
    unsigned char m_pad2[6];
    Id_t* m_id;                                      // +0x08
    void* m_next;                                    // +0x0c
    unsigned char m_pad10[8];
    Type_t const* m_type;                            // +0x18
    unsigned char m_pad1c[0x14];
    int m_x30;                                       // +0x30 function symbols (kind 4)
};

// ---- the symbol table manager and its scopes
class SymScope {                                     // current scope (virtual: slot 1 declares a symbol)
public:
    virtual void v0();
    virtual void Declare(Symbol_t* sym);             // slot 1
    unsigned char m_pad[0x0c];
    void* m_formals;                                 // +0x14
};

class SymbolTableManager_t {
public:
    void AddFormalsScope(DLSymbolList_t* list);                                             // 0x10a56b50
    SymScope* m_global;                              // +0x00
    SymScope* m_cur;                                 // +0x04
    unsigned char m_pad8[0x200];
    unsigned char m_f208;                            // +0x208 cleared when errors reset the table
    unsigned char m_f209;                            // +0x209 set while parsing an operator expression
};
extern SymbolTableManager_t* SymTabMgr;                                                    // 0x10a8a5e0

// ---- declaration specifiers and declarators
struct class_t {                                     // storage class / qualifier words, 0x18 bytes
    unsigned int m_w[6];
};

struct declspec_t {                                  // 0x24 bytes (a stack value of the grammar, also by value)
    class_t cls;                                     // +0x00
    Type_t const* type;                              // +0x18
    Symbol_t* m_deferArg;                            // +0x1c action to run once the specifier is complete:
    void (SymbolTableManager_t::*m_deferFn)(Symbol_t*);   // +0x20 (SymTabMgr->*m_deferFn)(m_deferArg)
};
C1_SIZE(declspec_t, 0x24);

class GTBModifiers {                                 // pointer/based modifiers: 2 dwords
public:
    unsigned int m_flags;                            // +0x00 (const/volatile/far/based bits)
    Symbol_t* m_based;                               // +0x04 __based symbol
};

class GTBFormalList {                                // 0x0c bytes
public:
    enum FormalListKind_e { FLK_Unprototyped = 1, FLK_Ellipsis = 5, FLK_Prototype = 6 };
    GTBFormalList(FormalListKind_e kind)
    {
        m_formals = SymTabMgr->m_cur->m_formals;
        m_kind = kind;
        m_fOpen = true;
    }
    void AddFormal(Symbol_t* sym);                                                          // 0x10a44870
    void* m_formals;                                 // +0x00 the scope's formal list
    FormalListKind_e m_kind;                         // +0x04
    bool m_fOpen;                                    // +0x08
};

struct TypeNode {
    int m_x0;
    int m_kind;                                      // +0x04 (2: function)
};

class GrammarTypeBuilder {                           // 0x48 bytes, from LIFE_3
public:
    GrammarTypeBuilder(Id_t* id) { memset(this, 0, sizeof(*this)); m_id = id; }
    void SetDeclSpecifiers(declspec_t const& ds);                                           // 0x10a44c70
    void FinishType();                                                                      // 0x10a45220
    void AddDeclaratorModifiers(GTBModifiers const& m);                                     // 0x10a44c40
    void AddPointerTo(GTBModifiers const& a, GTBModifiers const& b);                        // 0x10a44900
    void AddArrayOf(__int64 n);                                                             // 0x10a44a20
    void AddFunctionReturning(GTBFormalList* formals);                                      // 0x10a44b90
    unsigned char m_pad0[0x18];
    TypeNode* m_head;                                // +0x18 type chain
    unsigned char m_pad1c[0x24];
    Id_t* m_id;                                      // +0x40
    unsigned int m_pad44;
};
C1_SIZE(GrammarTypeBuilder, 0x48);

class TokenStreamStack;
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560

class Declarator_t {                                 // 0x40 bytes, from LIFE_3
public:
    enum DeclaratorKind_t { DK_Normal = 0, DK_Bitfield = 1, DK_Field = 2, DK_Function = 4, DK_Pascal = 5, DK_Type = 6 };
    Declarator_t(Id_t* id, DeclaratorKind_t kind);                                          // 0x10a214c0
    void SetStorageClass(class_t const& c);                                                 // 0x10a21530
    void StartFunction(declspec_t* ds);                                                     // 0x10a272b0
    bool DefineMember(declspec_t* ds);                                                      // 0x10a26280
    Symbol_t* DeclareSymbol(declspec_t* ds);                                                // 0x10a32db0
    Symbol_t* OldStyleFormal(declspec_t* ds);                                               // 0x10a28030
    Symbol_t* AttributeSymbol(declspec_t* ds);                                              // 0x10a33060
    Symbol_t* MakeSymbol(lifetime_e life) const;                                            // 0x10a2a530
    void TypeSymbol();                                                                      // 0x10a30f50
    void AttachCAttributes();                                                               // 0x10a32fe0
    Id_t* m_id;                                      // +0x00
    Symbol_t* m_sym;                                 // +0x04
    CAttributeInfo* m_cattrs;                        // +0x08
    GrammarTypeBuilder* m_gtb;                       // +0x0c
    int m_pad10;
    class_t m_class;                                 // +0x14 (SetStorageClass; the last word is OR-ed)
    Position m_pos;                                  // +0x2c
    DeclaratorKind_t m_kind;                         // +0x30
    unsigned char m_pad34[2];
    unsigned char m_bitSize;                         // +0x36 CheckSizeofBitfield's result
    unsigned char m_pad37;
    unsigned char m_flags38;                         // +0x38 bit 2: initialised
    unsigned char m_pad39[2];
    unsigned char m_flags3b;                         // +0x3b bit 5: declared inside a function
    int m_pad3c;
};
C1_SIZE(Declarator_t, 0x40);

// ---- c-attributes, OpenMP
class CAttributeInfo {
public:
    virtual void v0();
    virtual void v1();
    virtual void AddArg(unsigned int const& name, unsigned int value);   // slot 2 (named arguments)
    unsigned char m_pad4[0x0c];
    CAttributeInfo* m_prev;                          // +0x10
};

class OmpScope {                                     // dir->m_scope: a data-sharing scope
public:
    virtual void v0();
    virtual void v1();
    virtual void v2();
    virtual void Exit(unsigned int arg);             // slot 3
};
class OmpDirectiveData_t {
public:
    int m_kind;                                      // +0x00
    int m_arg;                                       // +0x04
    Position m_pos;                                  // +0x08
    unsigned char m_pad0c[0x10];
    void* m_clauses;                                 // +0x1c
    s_tree* m_numThreads;                            // +0x20 the num_threads/schedule expression
    unsigned char m_pad24[0x14];
    OmpScope* m_scope;                               // +0x38
};
class OmpClauseVarList_t {                           // 8 bytes, LIFE_3
public:
    unsigned int m_kind;                             // +0x00 clause kind
    void* m_syms;                                    // +0x04 the symbol list
};
class OmpPrivatizedSyms_t {
public:
    void Pop();                                                                             // 0x10a61290
};
extern OmpPrivatizedSyms_t OmpPrivatizedSyms;
extern unsigned int OmpScopeArg;                                                           // 0x10a8a8e8

// The structured-block stack of OpenMP: one 0x10-byte entry per level (kind 0x94 parallel, 0x95 for, 0x96/0x98
// sections/single..., 0x99 single, 0x9e critical).
struct OmpBlock {
    int m_kind;                                      // +0x00
    int m_arg;                                       // +0x04
    unsigned int m_flags;                            // +0x08
    int m_pad;
};
extern OmpBlock OmpBlockStack[];                                                           // 0x10ab89e8
extern int iStructuredBlockLevel;                                                          // 0x10a8bd38
extern int iParallelRegionLevel;                                                           // 0x10a8bd3c

// ---- tokens and the scanner
union s_lextype {                                    // 0x28 bytes: a token's value / a yacc stack entry
    unsigned int u[10];
    int i[10];
    void* p[10];
    __int64 q;
    declspec_t ds;                                   // a declaration-specifier value (9 dwords)
    Declarator_t* decl;
    Symbol_t* sym;
    s_tree* tree;
    Id_t* id;
    GTBFormalList* formals;
    OmpDirectiveData_t* omp;
    void* list;
    Type_t const* type;
};
C1_SIZE(s_lextype, 0x28);

class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00 the current token lifetime
    int m_pad;
};

class Token {
public:
    e_token_t m_kind;                                // +0x00
    int m_pad4;
    s_lextype m_value;                               // +0x08 (Tokstrings_size[kind] bytes are copied out)
    static LifetimeStack tokenLife;                                                         // 0x10a9c8b0
    static s_lextype tmpValueme;                                                            // 0x10a9c8b8
};

class TokenStream {                                  // vtable 0x10a71460 [C]
public:
    virtual Token const* getTokenWorker();           // 0
    virtual Token const* peekToken();                // 1
    virtual void pushToken(Token const* t);          // 2
    virtual void saveToken(Token const* t);          // 3
    virtual void unsaveToken();                      // 4
    virtual void CleanUpStream();                    // 5
    virtual int Kind() const;                        // 6 (1: a file's stream)
    virtual void rewind();                           // 7
};

class TokenStreamStack {                             // tokenInputStack
public:
    Position m_pos;                                  // +0x00
    TokenStream** m_top;                             // +0x04 (stack top; [0x10abb564])
    Token const* getToken();                                                                // 0x10a0f930
    Token const* peekToken();                                                               // 0x10a0fb30
};

Token const* __fastcall yylex();                                                           // 0x10a03800
Token const* __fastcall LexerGatherType(Token const*);                                     // 0x10a03640
Token* __fastcall AllocToken(e_token_t, lifetime_e, s_lextype const&);                     // 0x10a05d90
extern Token const* EmptyToken;                                                            // 0x10a8a740
extern Token const* EofToken;                                                              // 0x10a8a880

// ---- the parser object
extern int Nerrors, ParenDepth, SizeofDepth, UnEvaluatedExpressionDepth, AssumeDepth, StunDepth;
extern int FormalListDepth, Stack_depth;
extern int FormalScopeDepth;                                                               // 0x10aa45fc
extern unsigned char Lex_level, BlockScope;
extern unsigned short LexicalIndex;
extern unsigned char* pStringBuffer;
extern unsigned char StringBuffer[];                                                       // 0x10ab1de8
extern bool Out_funcdef;
extern int CurlyStackDepth;                                                                // 0x10a8cf6c
extern unsigned int CurlyStackLine[];                                                      // 0x10abb304
extern unsigned char RecursiveParseFlags[];                                                // 0x10aa52e0, one per ParenDepth
extern declspec_t TypesForThisDepth[];
extern CAttributeInfo* CAttributeForThisDepth[];
extern Symbol_t* Current_function;
extern Id_t* pCurId;
extern DLSymbolList_t* CurrFormalList;
extern DLSymbolList_t* XformedFormalList;
extern s_tree* Cons_case;
extern s_stack *Start, *Default, *Continue, *Case, *Break;
extern u_value C_value;
extern __int64 Enum_val;                                                                   // 0x10a8bd10
extern lifetime_e currentTreeLife;
extern unsigned int sizeSymAlloc[];
extern e_token_t const Tokstrings_token[];
extern unsigned int const Tokstrings_optype[];
extern unsigned int const Tokstrings_size[];
extern PchXState_t PchXState;
extern Symbol_t* EsuSym;
// compiler state words (0x10a8af8c / 0x10a8af90 / 0x10a8af94; bit names ours)
extern unsigned int ParseFlagsA;
extern unsigned int ParseFlagsB;
extern unsigned int ParseFlagsC;
#define PFA_CATTR_ARGS 0x1                           // reading a c-attribute's arguments
#define PFA_FORMAL_NAMES 0x80
#define PFA_KR_DECLS 0x400000                        // between a K&R function head and its body
#define PFA_SKIP_BLOCK 0x200000                      // skipping a block (declaration in a skipped function)
#define PFA_IN_EXCEPT 0x800000                       // inside an __except filter
#define PFA_GATHERING 0x10000000                     // re-reading a gathered type
#define PFB_ERROR_SEEN 0x40
#define PFB_FUNC_PENDING 0x8
#define PFB_TU_HAS_DECL 0x40000
#define PFB_TU_HAD_DECL 0x20000
#define PFC_OMP_FOR_INIT 0x10
struct PchC_s {                                      // compiler options (only the bytes used here)
    unsigned char m_pad0[4];
    unsigned char m_fExtensions;                     // +0x04 language extensions (/Ze)
    unsigned char m_pad5[0x36];
    unsigned char m_fOption3b;                       // +0x3b
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8

// other globals the actions read (unnamed in the PDB; names ours)
extern Type_t const* DefaultIntType;                                                       // 0x10a8a584
extern Type_t const* CurEnumType;                                                          // 0x10a8a50c
extern Type_t const* ZeroOperandType;                                                      // 0x10a8a5c0
extern Type_t const* ErrorType;                                                            // 0x10a8a5d8
extern unsigned int ErrorTokenValue;                                                       // 0x10a8a5bc
extern Id_t* g_idTypeFormal;                                                               // 0x10a8ae60
extern Id_t* g_idDummySym;                                                                 // 0x10a8ae64
extern Id_t* g_idAbstractFn;                                                               // 0x10a8ae68
extern Id_t* g_idAbstract;                                                                 // 0x10a8ae80
extern CAttributeInfo* CurCAttributes;                                                     // 0x10a89820
extern unsigned int CAttrArgLimit;                                                         // 0x10a89824
extern int CAttrArgCount;                                                                  // 0x10a89828
extern unsigned char fCAttrPending;                                                        // 0x10a89817

class PrimaryParser {
    LTCG_ROOTS;
public:
    int Parse();                                                                            // 0x10a1da10

    Token const* yychar;                             // +0x00 lookahead (0: none read)
    int yynerrs;                                     // +0x04
    int yyerrflag;                                   // +0x08
    short yystate;                                   // +0x0c
    short* yyps;                                     // +0x10 state stack top
    s_lextype* yypv;                                 // +0x14 value stack top
    s_lextype yyv[0x400];                            // +0x18
    short yys[0x400];                                // +0xa018
private:
    static short const yyexca[];                     // 0x10a7a888
    static short const yyact[];                      // 0x10a7aa00
    static short const yypact[];                     // 0x10a7b6f0
    static short const yypgo[];                      // 0x10a7bb28
    static short const yychk[];                      // 0x10a7c180
    static short const yydef[];                      // 0x10a7c5b8
    static short const yyrecover[];                  // 0x10a7c9f0 (state, token, new state) triples ending in -1000
};
C1_SIZE(PrimaryParser, 0xa818);
extern PrimaryParser* CurrentPrimaryParser;                                                // 0x10a8bdbc
extern s_lextype yyval;                                                                    // 0x10aa4900
extern unsigned char const yyexcaind[];                                                    // 0x10a7a8c0
extern unsigned short const yyr2[];                                                        // 0x10a7bc50 rule lengths
extern unsigned short const yyr1[];                                                        // 0x10a7bee8 rule left-hand sides
#define YYMAXDEPTH 0x400
#define YYERRCODE 0x100
#define YYLAST 0x678
#define YYFLAG (-1000)

// ---- anonymous-namespace diagnostic state of error.obj
namespace {
class DiagnosticState_t {
public:
    void BeginDiagnostic(Position pos);                                                     // 0x10a50fd0
    void EndDiagnostic();                                                                   // 0x10a51030
};
}
void __cdecl message_continuation(MessageNumber, ...);                                     // 0x10a50e40
bool __cdecl warning(int level, WarningNumber, ...);                                       // 0x10a50aa0
void __cdecl error_with_forced_pos(Position, ErrorNumber, ...);                            // 0x10a505c0
char* __fastcall __NMSG_TEXT(unsigned int);                                                // 0x10a50550

// ---- the std::list instantiations of this obj (hand-written: the original is VS2005's <list> with the pool
// allocator stl::STLAlloc_t<T, lifetime>; its nodes come from ActiveHeaps[lifetime]). Compiled without EH here.
namespace stl {
template<class T, int LIFE> class STLAlloc_t { public: enum { life = LIFE }; };
}
namespace std {
template<class T, class A> struct _List_nod {
    struct _Node {
        _Node* _Next;                                // +0x00
        _Node* _Prev;                                // +0x04
        T _Myval;                                    // +0x08
    };
};
template<class T, class A> class list {
public:
    list() { _Myhead = _Buynode(); _Mysize = 0; }
    void push_back(T const& _Val)
    {
        typename _List_nod<T, A>::_Node* _Where = _Myhead;
        typename _List_nod<T, A>::_Node* _Pnode = _Buynode(_Where, _Where->_Prev, _Val);
        _Incsize(1);
        _Where->_Prev = _Pnode;
        _Pnode->_Prev->_Next = _Pnode;
    }
    A _Alval;                                        // +0x00 (empty)
    typename _List_nod<T, A>::_Node* _Myhead;        // +0x04
    unsigned int _Mysize;                            // +0x08
protected:
    LTCG_ROOTS;
    typename _List_nod<T, A>::_Node* _Buynode();
    typename _List_nod<T, A>::_Node* _Buynode(typename _List_nod<T, A>::_Node* _Next,
                                              typename _List_nod<T, A>::_Node* _Prev, T const& _Val);
    void _Incsize(unsigned int _Count);
};
}

// ---------------------------------------------------------------------------------------------------- helpers
#define C1_FILE "grammar.c"


unsigned char __fastcall ValueSize(__int64);                                               // 0x10a230e0
extern int XformedFormalListType, CurrFormalListType;
// Functions of this obj used before their definitions.
void __fastcall SkipToRcurly();                                                            // 0x10a20930
Token const* __cdecl SkipToToken(Token const*, ...);                                       // 0x10a20ac0
void __fastcall ClearExternalDefn(int);                                                    // 0x10a20ca0
Symbol_t* __fastcall ReduceFunctionHead(declspec_t, Declarator_t*, Token const*&);         // 0x10a20e50
Symbol_t* __fastcall ReducePascalFormal(declspec_t, Declarator_t*);                        // 0x10a20fb0
Symbol_t* __fastcall ReduceTypeFormal(declspec_t, Declarator_t*);                          // 0x10a21040
Symbol_t* __fastcall AllocSymbol(unsigned char, Id_t*, lifetime_e);                        // 0x10a213e0
void __fastcall DecrementParenDepth();                                                     // 0x10a214a0
static __forceinline spId_t SP(Id_t* id) { spId_t s; s.m_id = id; return s; }

// The two syntax-error reporters (unnamed statics in grammar.obj).
static void yyerror_unexpected(int expected, Token const* tok);                            // 0x10a204c0
static void yyerror_syntax(char const* msg);                                               // 0x10a206f0

// An s_tree zero constant of the size type, as `x, 0` pads a comma operand (rule 0x108).
static __forceinline s_tree* NewZeroOperand()
{
    s_tree* n = (s_tree*)operator new(sizeof(s_tree), currentTreeLife);
    n->m_flags = 3;
    n->m_op = 0x21;
    n->m_type = DefaultIntType;
    n->m_val.m_lo = 0;
    n->m_val.m_hi = 0;
    unsigned char size = ValueSize(0);
    n->m_flags = 0x83;
    n->m_sizeBits ^= (size * 2 ^ n->m_sizeBits) & 0xe;
    n->m_type = ZeroOperandType;
    return n;
}

// ---------------------------------------------------------------------------------------------------- prototypes
// Callees in other modules (names from the PDB; none of them is drafted yet).
void __fastcall PchCreate();                                                               // 0x10a4e410
PchXResCode_t __fastcall PchX();                                                           // 0x10a4bc50
void __fastcall yyDoPchXLine();                                                            // 0x10a218d0
void __fastcall yyDoHdrstop();                                                             // 0x10a219e0
void __fastcall chk_func_body();                                                           // 0x10a27820
void __fastcall end_function();                                                            // 0x10a27ca0
void __fastcall check_empty_decl(declspec_t*);                                             // 0x10a29eb0
void __fastcall InternalLeaveBlock();                                                      // 0x10a34f50
void __fastcall InternalEnterBlock();                                                      // 0x10a34ed0
Type_t const* __fastcall EndCSUDefinition();                                               // 0x10a24db0
Type_t const* __fastcall LeaveEnum();                                                      // 0x10a24d20
Symbol_t* __fastcall StartCSUDefinition(Symbol_t*, Type_t const*);                         // 0x10a24800
CAttributeInfo* __fastcall ClaimCAttributes(Id_t*, CAttributeInfo*, unsigned int, CAttributeUsage_e);   // 0x10a63440
void __fastcall ApplyCAttributesToSymbol(CAttributeInfo*, Symbol_t*);                      // 0x10a633e0
__int64 __fastcall IncrementEnum_val(__int64, Id_t*, Type_t const*);                       // 0x10a25a60
Symbol_t* __fastcall def_moe(spId_t, Type_t const*, __int64);                              // 0x10a25c00
void __fastcall freemem(lifetime_e);                                                       // 0x10a01d70
unsigned char __fastcall CheckSizeofBitfield(Declarator_t*, __int64);                      // 0x10a25300
void __fastcall simple_init(Symbol_t*, s_tree*, Declarator_t*, unsigned int);              // 0x10a2eed0
void __fastcall complex_init(Symbol_t*, s_tree*);                                          // 0x10a2f270
void __fastcall finish_init(Symbol_t*);                                                    // 0x10a306b0
Symbol_t* __fastcall setup_init(Symbol_t*);                                                // 0x10a2ee40
void __fastcall do_init(s_tree*);                                                          // 0x10a2f360
void __fastcall ErrorGivenDeclSpec(ErrorNumber, declspec_t const*);                        // 0x10a295e0
void __fastcall push_curly();                                                              // 0x10a301f0
void __fastcall pop_curly();                                                               // 0x10a30290
Symbol_t* __fastcall dflt_formal(spId_t);                                                  // 0x10a28190
unsigned int __fastcall check_mods(unsigned int, unsigned int);                            // 0x10a43520
Symbol_t* __fastcall GetBasedSymbol(Id_t*);                                                // 0x10a21560 (this obj, not drafted here)
void __fastcall EHleave_stmt();                                                            // 0x10a32690
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
void __fastcall ttoil_specific(OPTYPE, s_tree*);                                           // 0x10a3a2d0
void __fastcall ReturnStmt(s_tree*, int);                                                  // 0x10a31be0
Symbol_t* __fastcall get_label(Id_t*);                                                     // 0x10a29970
Symbol_t* __fastcall DefinePartialLabel(spId_t);                                           // 0x10a299c0
void __fastcall enter_label(Symbol_t*);                                                    // 0x10a29910
s_tree* __fastcall build_snode(Symbol_t*, bool);                                           // 0x10a42e40
void __fastcall inline_assembler();                                                        // 0x10a69b00
s_tree* __fastcall CheckExpressionForEffect(s_tree*, e_token_t);                           // 0x10a29660
void __fastcall ttoil(s_tree*);                                                            // 0x10a3a250
void __fastcall LabelToil(s_tree*);                                                        // 0x10a3b8b0
void __fastcall loop_start(s_tree*, s_tree*, s_tree*, bool);                               // 0x10a2e030
void __fastcall loop_end();                                                                // 0x10a2e180
void __fastcall do_stmt();                                                                 // 0x10a31df0
void __fastcall cbranch(s_tree*, s_tree*, int);                                            // 0x10a3b5c0
void __fastcall switch_stmt(s_tree*);                                                      // 0x10a31e90
void __fastcall end_switch();                                                              // 0x10a321a0
void __fastcall EHLeaveExceptBlock();                                                      // 0x10a328a0
void __fastcall EHfinally();                                                               // 0x10a32780
void __fastcall EHLeaveFinallyBlock();                                                     // 0x10a328f0
void __fastcall SEHEnterTryBlock();                                                        // 0x10a327c0
void __fastcall SEHLeaveTryBlock();                                                        // 0x10a32860
void __fastcall EHexcept(s_tree*);                                                         // 0x10a326e0
void __fastcall DefineUserLabel(spId_t);                                                   // 0x10a29a20
void __fastcall case_statement(s_tree*);                                                   // 0x10a32430
s_tree* __fastcall MakeMyLabel(NA_TYPE);                                                   // 0x10a29aa0
__int64 __fastcall con_e(s_tree*);                                                         // 0x10a29e50
s_tree* __fastcall InternalBinaryTree(e_token_t, s_tree*, s_tree*);                        // 0x10a3f660
s_tree* __fastcall InternalUnaryTree(e_token_t, s_tree*);                                  // 0x10a40790
unsigned char __fastcall ValueSize(__int64);                                               // 0x10a230e0
s_tree* __fastcall MakeComma(s_tree*, s_tree*);                                            // 0x10a42dc0
s_tree* __fastcall ExplicitConversion(e_token_t, Symbol_t*, s_tree*);                      // 0x10a5a020
s_tree* __fastcall build_const(Type_t const*, u_value const&, lifetime_e);                 // 0x10a23230
s_tree* __fastcall size_term(s_tree*);                                                     // 0x10a29c20
s_tree* __fastcall size_const(Type_t const*);                                              // 0x10a29cb0
s_tree* __fastcall align_const(Type_t const*, Symbol_t*);                                  // 0x10a29d30
s_tree* __fastcall ident(spId_t);                                                          // 0x10a2aa60
s_tree* __fastcall call_check(s_tree*);                                                    // 0x10a29020
s_tree* __fastcall strop(e_token_t, s_tree*, spId_t);                                      // 0x10a26620
Type_t const* __fastcall create_type_for_string_constant(s_string*);                       // 0x10a23190
void __fastcall str_concat(s_string*, s_string const*);                                    // 0x10a17cf0
s_string* __fastcall get_FUNCSTRING(Id_t*);                                                // 0x10a17490
void __fastcall convertPrefixedString(Id_t*, s_tree*);                                     // 0x10a17570
s_tree* __fastcall funct(spId_t);                                                          // 0x10a28390
s_tree* __fastcall term_funct(s_tree*);                                                    // 0x10a28730
s_tree* __fastcall check_actual(s_tree*, int);                                             // 0x10a28bd0
s_tree* __fastcall build_arg(s_tree*, s_tree*, int);                                       // 0x10a28b90
void __fastcall BeginCAttributeWithTag(Symbol_t*, lifetime_e);                             // 0x10a63530
void __fastcall BeginCAttributeWithIdent(spId_t const&, lifetime_e);                       // 0x10a63600
void __fastcall ProcessCAttributeDefaultArg(s_tree*);                                      // 0x10a63740
void __fastcall ProcessCAttributeUnnamedArg(__int64);                                      // 0x10a636f0
// OpenMP (omp.obj)
void __fastcall OmpParallelInjectStreams(OmpDirectiveData_t*);                             // 0x10a5e1c0
s_tree* __fastcall OmpBoolArgExpr(s_tree*, char const*);                                   // 0x10a5d800
s_tree* __fastcall OmpIntArgExpr(s_tree*, char const*);                                    // 0x10a5d8e0
void __fastcall OmpCheckDataSharingArgLists(OmpDirectiveData_t*,
                                            std::list<OmpClauseVarList_t*, stl::STLAlloc_t<OmpClauseVarList_t*, 3> >*,
                                            bool);                                         // 0x10a5da00
void __fastcall OmpEmitParallel(OmpDirectiveData_t*, s_tree*, s_tree*);                    // 0x10a5e1f0
void __fastcall OmpLeaveStructuredBlock(e_token_t);                                        // 0x10a5d7b0
void __fastcall OmpPopDirective(OmpDirectiveData_t*);                                      // 0x10a605f0 (unnamed)
void __fastcall OmpRelease(void*);                                                         // 0x10a5d670 (unnamed)
void __fastcall OmpEmitSingle(OmpDirectiveData_t*);                                        // 0x10a5f480
void __fastcall OmpEmitSingleEnd(OmpDirectiveData_t*);                                     // 0x10a5f540
void __fastcall OmpEmitCritical(OmpDirectiveData_t*);                                      // 0x10a5f740
void __fastcall OmpEmitCriticalEnd();                                                      // 0x10a5fa60
void __fastcall OmpEmitAtomic(s_tree*);                                                    // 0x10a5faa0
void __fastcall OmpEmitFlush(OmpDirectiveData_t*);                                         // 0x10a5fe60
void __fastcall OmpHandleThreadPrivate(OmpDirectiveData_t*);                               // 0x10a600a0
s_tree* __fastcall OmpForCheckInit(OmpDirectiveData_t*, s_tree*);                          // 0x10a5e530
s_tree* __fastcall OmpForCheckCondition(OmpDirectiveData_t*, s_tree*);                     // 0x10a5e6a0
void __fastcall OmpForLoopStart(OmpDirectiveData_t*, s_tree*, s_tree*, s_tree*);           // 0x10a5e820
void __fastcall OmpForLoopEnd(OmpDirectiveData_t*);                                        // 0x10a5f060
void __fastcall OmpEmitSections(OmpDirectiveData_t*);                                      // 0x10a5f0d0
void __fastcall OmpEmitSectionsEnd(OmpDirectiveData_t*);                                   // 0x10a5f3c0
void __fastcall OmpEmitSection();                                                          // 0x10a5f2f0
void __fastcall OmpEmitSectionStructuredBlock();                                           // 0x10a5f380
Symbol_t* __fastcall OmpCheckIdent(Id_t*);                                                 // 0x10a5d990
void __fastcall OKToHandleCtrlC_();                                                        // (c1.h has OKToHandleCtrlC)

// Declaration-time lists the OpenMP/declaration rules build (LIFE_3).
typedef std::list<OmpClauseVarList_t*, stl::STLAlloc_t<OmpClauseVarList_t*, 3> > OmpVarListList;
typedef std::list<Symbol_t*, stl::STLAlloc_t<Symbol_t*, 3> > SymbolList;

// ---------------------------------------------------------------------------------------------------- Parse
// @ 0x10a1da10
// regs: none (the stacks are CurrentPrimaryParser's; `this` is never read). Frame 0x74 bytes: the 0x28-byte
// scratch s_lextype (error recovery, rule 0x85) lives in it.
int PrimaryParser::Parse()
{
    PrimaryParser* const pp = CurrentPrimaryParser;
    s_lextype* yypvt;                                // $n of the rule being reduced
    int n;
    int tok;
    int idx;
    int nt;
    short s;
    int p;

    pp->yyps += 1;
    if (pp->yyps >= &pp->yys[YYMAXDEPTH])
        goto stack_overflow;

    for (;;) {
        // yystack: push the state and the value
        *pp->yyps = pp->yystate;
        pp->yypv += 1;
        *pp->yypv = yyval;

yynewstate:
        // yybackup: shift when the lookahead has an action
        idx = pp->yystate;
        s = yypact[idx];
        if (s > YYFLAG) {
            if (pp->yychar == 0) {
                pp->yychar = yylex();
                if (pp->yychar == 0)
                    tok = -1;
                else
                    tok = Tokstrings_token[pp->yychar->m_kind];
            } else {
                tok = Tokstrings_token[pp->yychar->m_kind];
            }
            unsigned short j = (unsigned short)(s + tok);
            if (j < YYLAST) {
                tok = pp->yychar ? Tokstrings_token[pp->yychar->m_kind] : -1;
                short next = yyact[(short)j];
                if (yychk[next] == tok) {
                    memcpy(&yyval, &pp->yychar->m_value, Tokstrings_size[pp->yychar->m_kind]);
                    pp->yystate = next;
                    pp->yychar = 0;
                    if (pp->yyerrflag > 0)
                        pp->yyerrflag--;
                    goto next;
                }
            }
        }

        // yydefault
        {
            unsigned short d = (unsigned short)yydef[pp->yystate];
            if (d == 0xfffe) {
                // the exceptions table: (token, action) pairs, a negative token ends it
                if (pp->yychar == 0)
                    pp->yychar = yylex();
                short const* x = &yyexca[yyexcaind[pp->yystate] * 2];
                for (;;) {
                    tok = pp->yychar ? Tokstrings_token[pp->yychar->m_kind] : -1;
                    if (*x == tok || *x < 0)
                        break;
                    x += 2;
                }
                d = (unsigned short)x[1];
                if ((short)d < 0)
                    return 0;                        // accept
            }
            n = (short)d;
            if (n == 0) {
                // error
                switch (pp->yyerrflag) {
                case 0: {
                    int i = 0;
                    short r = 0;
                    do {
                        if (pp->yystate <= r)
                            break;
                        r = yyrecover[i + 3];
                        i += 3;
                    } while (r != YYFLAG);
                    if (pp->yystate == yyrecover[i]) {
                        int t = yyrecover[i + 1];
                        if (t < 0) {
                            pp->yyerrflag++;
                            t = -t;
                        }
                        if (pp->yyerrflag < 2)
                            yyerror_unexpected(t, pp->yychar);
                        s_lextype tmp;
                        if (t != 0xca)
                            tmp.i[0] = t;
                        else
                            tmp.u[6] = ErrorTokenValue;
                        yyval = tmp;
                        pp->yystate = yyrecover[i + 2];
                        goto next;
                    }
                    yyerror_syntax("syntax error");
                    pp->yynerrs++;
                    // fall through
                }
                case 1:
                case 2:
                    pp->yyerrflag = 3;
                    // pop states until one shifts the error token
                    for (;;) {
                        if (pp->yyps < &pp->yys[0])
                            return 1;
                        unsigned short j = (unsigned short)(yypact[*pp->yyps] + YYERRCODE);
                        if (j < YYLAST && yychk[yyact[(short)j]] == YYERRCODE) {
                            pp->yystate = yyact[(short)j];
                            goto next;
                        }
                        pp->yypv -= 1;
                        pp->yyps -= 1;
                    }
                case 3:
                    if (pp->yychar == 0 || Tokstrings_token[pp->yychar->m_kind] != 0) {
                        pp->yychar = 0;              // discard the token and try again
                        goto yynewstate;
                    }
                    return 1;                        // EOF while recovering: abort
                }
            }
        }

        // yyreduce by rule n
        yypvt = pp->yypv;
        pp->yyps -= yyr2[n];
        pp->yypv -= yyr2[n];
        yyval = pp->yypv[1];
        nt = (short)yyr1[n];
        s = *pp->yyps + yypgo[nt] + 1;
        if (s < YYLAST) {
            pp->yystate = yyact[s];
            if (yychk[pp->yystate] != -nt)
                pp->yystate = yyact[yypgo[nt]];
        } else {
            pp->yystate = yyact[yypgo[nt]];
        }
        p = ParenDepth;

        switch (n) {
        case 1:
            if (ParseFlagsB & PFB_TU_HAS_DECL)
                goto rule1_done;
            // fall through
        case 2:
            if (PchC.m_fExtensions == 0)
                error(ERR(0x887));                   // empty translation unit
            else
                warning(4, WARN(0xce));
        rule1_done:
            if (Nerrors != 0)
                return Nerrors;
            break;
        case 5:
            ClearExternalDefn(0);
            break;
        case 6:
            if (PchXState == 0)
                PchCreate();
            else
                PchX();
            break;
        case 7:
            yyDoPchXLine();
            break;
        case 8:
            yyDoHdrstop();
            break;
        case 9:
            return pp->yynerrs;
        case 10:
            ParseFlagsB &= ~PFB_FUNC_PENDING;
            if (yypvt[-1].u[0] != 0)
                chk_func_body();
            break;
        case 0xb:
            if (yypvt[-3].u[0] != 0)
                end_function();
            ParseFlagsB &= ~PFB_ERROR_SEEN;
            break;
        case 0xc:
            if (ParseFlagsA & PFA_KR_DECLS)
                warning(4, WARN(0xda));
            break;
        case 0xd:
            if (ParseFlagsA & PFA_KR_DECLS)
                warning(4, WARN(0xda));
            CAttributeForThisDepth[ParenDepth] = 0;
            break;
        case 0xe:
            if (PchC.m_fExtensions == 0)
                warning(4, WARN(0x13));
            break;
        case 0xf:
            if (!(ParseFlagsA & PFA_KR_DECLS))
                check_empty_decl(&yypvt[-1].ds);
            break;
        case 0x10:
            if (!(ParseFlagsA & PFA_KR_DECLS))
                check_empty_decl(&yypvt[-1].ds);
            CAttributeForThisDepth[ParenDepth] = 0;
            break;
        case 0x12:
            goto rule12;
        case 0x13:
            SkipToRcurly();
            InternalLeaveBlock();
            end_function();
            pp->yychar = 0;
        rule12:
            pp->yyerrflag = 0;
            ParseFlagsA &= ~PFA_SKIP_BLOCK;
            ParenDepth = 0;
            break;
        case 0x15:
            error(ERR(0x991));
            SkipToRcurly();
            if (Current_char != 0)
                Current_char++;
            pp->yyerrflag = 0;
            pp->yychar = 0;
            break;
        case 0x16:
            yyval.sym = ReduceFunctionHead(yypvt[-1].ds, yypvt[0].decl, pp->yychar);
            break;
        case 0x17:
            yyval.sym = ReduceFunctionHead(yypvt[-1].ds, yypvt[0].decl, pp->yychar);
            CAttributeForThisDepth[ParenDepth] = 0;
            break;
        case 0x18:
            ParseFlagsB |= PFB_FUNC_PENDING;
            break;
        case 0x19:
        case 0x8d:
            goto clear_parse_flags;
        case 0x1f:
            error(ERR(0x862), 0x10, yypvt[0].q);
            pp->yyerrflag = 0;
            pp->yychar = 0;
            break;
        case 0x20: {
            // K&R formal declaration
            Declarator_t* d = yypvt[0].decl;
            d->SetStorageClass(TypesForThisDepth[ParenDepth].cls);
            d->m_gtb->SetDeclSpecifiers(TypesForThisDepth[ParenDepth]);
            d->m_gtb->FinishType();
            d->OldStyleFormal(&TypesForThisDepth[ParenDepth]);
            break;
        }
        case 0x21: {
            // an implicit-int declaration: a declspec of `int` with nothing in it
            ParseFlagsA |= PFA_KR_DECLS;
            yyval.ds.cls.m_w[0] = 0x12;
            yyval.ds.cls.m_w[1] = 0;
            yyval.ds.cls.m_w[2] = 0;
            yyval.ds.cls.m_w[3] = 0;
            yyval.ds.cls.m_w[4] = 0;
            yyval.ds.cls.m_w[5] = 0;
            yyval.ds.m_deferArg = 0;
            yyval.ds.m_deferFn = 0;
            RecursiveParseFlags[ParenDepth] &= 0xfc;
            yyval.ds.type = DefaultIntType;
            TypesForThisDepth[p] = yyval.ds;
            break;
        }
        case 0x23:
            if (pp->yychar != 0 && pp->yychar->m_kind == TOK_LPAREN) {
                memcpy(&TypesForThisDepth[ParenDepth - 1], &yypvt[0], sizeof(declspec_t));
                RecursiveParseFlags[p] |= 1;
            } else {
                memcpy(&TypesForThisDepth[ParenDepth], &yypvt[0], sizeof(declspec_t));
                RecursiveParseFlags[ParenDepth] |= 1;
            }
            break;
        case 0x24:
            if (yypvt[0].ds.m_deferFn != 0 && yypvt[0].ds.m_deferArg != 0)
                (SymTabMgr->*yypvt[0].ds.m_deferFn)(yypvt[0].ds.m_deferArg);
            break;
        case 0x25:
            ParseFlagsA |= PFA_GATHERING;
            memcpy(&Token::tmpValueme, &yyval, 9 * sizeof(unsigned int));
            {
                Token const* t = LexerGatherType(AllocToken(TOKEN(4), Token::tokenLife.m_cur, Token::tmpValueme));
                ParseFlagsA &= ~PFA_GATHERING;
                memcpy(&yyval, &t->m_value, 9 * sizeof(unsigned int));
            }
            break;
        case 0x26:
            yyval.ds.type = EndCSUDefinition();
            break;
        case 0x27:
            yyval.ds.type = LeaveEnum();
            break;
        case 0x28:
            if (yypvt[0].ds.m_deferFn != 0)
                (SymTabMgr->*yypvt[0].ds.m_deferFn)(yypvt[0].ds.m_deferArg);
            StartCSUDefinition(yypvt[0].ds.m_deferArg, yypvt[0].ds.type);
            break;
        case 0x2c: {
            Symbol_t* sym = (Symbol_t*)yypvt[-1].ds.m_deferArg;
            ApplyCAttributesToSymbol(
                ClaimCAttributes(sym->m_id, CAttributeForThisDepth[ParenDepth], 0x10, (CAttributeUsage_e)0x10), sym);
            if (yypvt[-1].ds.m_deferFn != 0)
                (SymTabMgr->*yypvt[-1].ds.m_deferFn)(sym);
            break;
        }
        case 0x2f:
            Enum_val = IncrementEnum_val(Enum_val, yypvt[0].id, CurEnumType);
            def_moe(SP(yypvt[0].id), CurEnumType, Enum_val);
            break;
        case 0x30: {
            spId_t id = { yypvt[-2].id };
            def_moe(id, CurEnumType, yypvt[0].q);
            if (FormalScopeDepth == 0)
                freemem(LIFE_3);
            break;
        }
        case 0x31:
            error(ERR(0x7e0));
            break;
        case 0x35:
            if (FormalScopeDepth == 0)
                freemem(LIFE_3);
        clear_parse_flags:
            RecursiveParseFlags[ParenDepth] &= 0xfc;
            break;
        case 0x36: {
            Declarator_t* d = new (LIFE_3) Declarator_t(0, Declarator_t::DK_Normal);
            d->SetStorageClass(TypesForThisDepth[ParenDepth].cls);
            d->DefineMember(&TypesForThisDepth[ParenDepth]);
            break;
        }
        case 0x3a:
            warning(1, WARN(0xe4));
            // fall through
        case 0x38:
        case 0x39: {
            Declarator_t* d = yypvt[0].decl;
            d->SetStorageClass(TypesForThisDepth[ParenDepth].cls);
            d->m_gtb->SetDeclSpecifiers(TypesForThisDepth[ParenDepth]);
            d->m_gtb->FinishType();
            d->DefineMember(&TypesForThisDepth[ParenDepth]);
            break;
        }
        case 0x3b:
        case 0x3c:
            pp->yychar = SkipToToken(pp->yychar, TOK_SEMI, TOK_RCURLY, TOK_NONE);
            if (pp->yychar->m_kind != TOK_SEMI) {
                (*tokenInputStack.m_top)->pushToken(pp->yychar);
                pp->yychar = EmptyToken;
            }
            goto clear_errflag;
        case 0x3d:
            yyval.decl->m_kind = Declarator_t::DK_Field;
            break;
        case 0x3e:
            yyval.decl->m_kind = Declarator_t::DK_Bitfield;
            yyval.decl->m_bitSize = CheckSizeofBitfield(yyval.decl, yypvt[0].q);
            break;
        case 0x3f:
            yyval.decl = new (LIFE_3) Declarator_t(g_idAbstract, Declarator_t::DK_Normal);
            break;
        case 0x43:
            warning(1, WARN(0xe4));
            break;
        case 0x44: {
            Declarator_t* d = yypvt[0].decl;
            d->SetStorageClass(TypesForThisDepth[ParenDepth].cls);
            d->m_gtb->SetDeclSpecifiers(TypesForThisDepth[ParenDepth]);
            d->m_gtb->FinishType();
            d->m_cattrs = CAttributeForThisDepth[ParenDepth];
            d->DeclareSymbol(&TypesForThisDepth[ParenDepth]);
            break;
        }
        case 0x45:
            if (!Out_funcdef)
                simple_init(yypvt[0].sym, yypvt[-1].tree, 0, 0);
            goto free_formal_scope;
        case 0x46:
            if (!Out_funcdef)
                complex_init(yypvt[0].sym, 0);
            break;
        case 0x47:
            finish_init(yypvt[-5].sym);
            break;
        case 0x48: {
            Declarator_t* d = yypvt[-1].decl;
            d->SetStorageClass(TypesForThisDepth[ParenDepth].cls);
            d->m_gtb->SetDeclSpecifiers(TypesForThisDepth[ParenDepth]);
            d->m_gtb->FinishType();
            d->m_flags38 |= 4;
            yyval.sym = setup_init(d->DeclareSymbol(&TypesForThisDepth[ParenDepth]));
            break;
        }
        case 0x49:
            yyval.u[0] = 0;
            ErrorGivenDeclSpec(ERR(0), &TypesForThisDepth[ParenDepth]);
            break;
        case 0x4c:
            if (!Out_funcdef)
                do_init(yypvt[0].tree);
        free_formal_scope:
            if (FormalScopeDepth == 0)
                freemem(LIFE_3);
            pStringBuffer = StringBuffer;
            break;
        case 0x4d:
            if (!Out_funcdef)
                push_curly();
            break;
        case 0x4e:
            if (!Out_funcdef)
                pop_curly();
            break;
        case 0x4f:
            yyval.decl = new (LIFE_3) Declarator_t(yypvt[0].id, Declarator_t::DK_Normal);
            break;
        case 0x50: {
            Declarator_t* d = new (LIFE_3) Declarator_t(yypvt[0].id, Declarator_t::DK_Normal);
            d->m_gtb->AddDeclaratorModifiers(*(GTBModifiers*)&yypvt[-1]);
            yyval.decl = d;
            break;
        }
        case 0x51:
        case 0x7e: {
            Declarator_t* d = yypvt[0].decl;
            yyval.decl = d;
            GTBModifiers none = { 0, 0 };
            d->m_gtb->AddPointerTo(*(GTBModifiers*)&yypvt[-1], none);
            break;
        }
        case 0x52:
        case 0x7f: {
            Declarator_t* d = yypvt[0].decl;
            yyval.decl = d;
            d->m_gtb->AddPointerTo(*(GTBModifiers*)&yypvt[-1], *(GTBModifiers*)&yypvt[-3]);
            break;
        }
        case 0x53:
        case 0x80:
            yyval.decl->m_gtb->AddArrayOf(yypvt[-1].q);
            break;
        case 0x54:
        case 0x81:
            yyval.decl->m_gtb->AddFunctionReturning(yypvt[0].formals);
            break;
        case 0x56:
        case 0x83:
        case 0x12b:
            yyval.u[0] = yypvt[-1].u[0];
            // fall through
        case 0x145:
            DecrementParenDepth();
            break;
        case 0x57:
        case 0x60:
            BlockScope++;
            FormalListDepth++;
            FormalScopeDepth++;
            SymTabMgr->AddFormalsScope(0);
            break;
        case 0x58:
            yyval.p[0] = yypvt[-2].p[0];
            if (yypvt[-1].sym != 0)
                yypvt[-2].formals->AddFormal(yypvt[-1].sym);
            BlockScope--;
            FormalListDepth--;
            FormalScopeDepth--;
            goto close_formals;
        case 0x59: {
            GTBFormalList::FormalListKind_e k;
            if (PchC.m_fOption3b == 0) {
                warning(4, WARN(0xff), pCurId);
                k = GTBFormalList::FLK_Unprototyped;
            } else {
                warning(4, WARN(0x232));
                k = GTBFormalList::FLK_Ellipsis;
            }
            yyval.formals = new (LIFE_3) GTBFormalList(k);
            break;
        }
        case 0x5a:
        case 0x63:
            yyval.formals = new (LIFE_3) GTBFormalList(GTBFormalList::FLK_Prototype);
            break;
        case 0x5c:
            yyval.sym = dflt_formal(SP(yypvt[0].id));
            break;
        case 0x5e:
        case 0x66:
            SymTabMgr->m_cur->Declare(yyval.sym);
            break;
        case 0x5f:
        case 0x67:
            yyval.u[0] = 0;
            pp->yyerrflag = 0;
            pp->yychar = 0;
            break;
        case 0x61:
            yyval.p[0] = yypvt[-2].p[0];
            if (yypvt[-1].sym != 0)
                yypvt[-2].formals->AddFormal(yypvt[-1].sym);
            BlockScope--;
            FormalListDepth--;
            FormalScopeDepth--;
            DecrementParenDepth();
            break;
        case 0x62:
            yyval.formals = new (LIFE_3) GTBFormalList(GTBFormalList::FLK_Unprototyped);
            break;
        case 0x68:
            yyval.sym = ReducePascalFormal(yypvt[-1].ds, yypvt[0].decl);
            CAttributeForThisDepth[ParenDepth] = 0;
            break;
        case 0x69:
            yyval.sym = ReducePascalFormal(yypvt[-1].ds, yypvt[0].decl);
            break;
        case 0x6a:
            yyval.sym = ReduceTypeFormal(yypvt[-1].ds, yypvt[0].decl);
            break;
        case 0x6b:
            yyval.sym = ReduceTypeFormal(yypvt[-1].ds, yypvt[0].decl);
            CAttributeForThisDepth[ParenDepth] = 0;
            break;
        case 0x6d:
            yyval.u[0] = check_mods(yyval.u[0], yypvt[0].u[0]);
            if (yyval.u[1] == 0)
                yyval.u[1] = yypvt[0].u[1];
            break;
        case 0x6e:
            warning(1, WARN(0xe6));
            break;
        case 0x6f:
        case 0x73:
            yyval.u[1] = 0;
            yyval.u[0] = Tokstrings_optype[yypvt[0].u[0]];
            if (yyval.u[0] == 0x18)
                yyval.u[0] = 0;
            break;
        case 0x70:
            yyval.q = yypvt[-1].q;
            DecrementParenDepth();
            break;
        case 0x71:
            yyval.q = 0;
            break;
        case 0x74: {
            unsigned int m = Tokstrings_optype[yypvt[0].u[0]];
            if (m == 0x18)
                m = 0;
            yyval.u[0] |= m;
            break;
        }
        case 0x75: {
            Symbol_t* based = GetBasedSymbol(yypvt[0].id);
            yyval.u[1] = (unsigned int)based;
            yyval.u[0] = based ? 0x18 : 0;
            break;
        }
        case 0x76:
            yyval.u[1] = 0;
            yyval.u[0] = 8;
            break;
        case 0x77:
            yyval.q = 0;
            pp->yyerrflag = 0;
            pp->yychar = 0;
            break;
        case 0x7a:
            yyval.decl = new (LIFE_3) Declarator_t(g_idAbstractFn, Declarator_t::DK_Function);
            break;
        case 0x7b: {
            Declarator_t* d = new (LIFE_3) Declarator_t(g_idAbstractFn, Declarator_t::DK_Function);
            d->m_gtb->AddDeclaratorModifiers(*(GTBModifiers*)&yypvt[0]);
            yyval.decl = d;
            break;
        }
        case 0x7c: {
            Declarator_t* d = new (LIFE_3) Declarator_t(g_idAbstractFn, Declarator_t::DK_Function);
            d->m_gtb->AddFunctionReturning(yypvt[0].formals);
            yyval.decl = d;
            break;
        }
        case 0x7d: {
            Declarator_t* d = new (LIFE_3) Declarator_t(g_idAbstractFn, Declarator_t::DK_Function);
            d->m_gtb->AddDeclaratorModifiers(*(GTBModifiers*)&yypvt[-1]);
            d->m_gtb->AddFunctionReturning(yypvt[0].formals);
            yyval.decl = d;
            break;
        }
        case 0x85: {
            // a type with qualifiers: the declspec of $n shifted down one word, type = int + the qualifiers
            warning(4, WARN(0x1af));
            Type_t const* qt = DefaultIntType->addQualifiers((unsigned short)yypvt[0].u[0]);
            s_lextype v;
            memset(&v, 0, sizeof(v));
            v.u[0] = yypvt[0].u[1];
            v.u[1] = yypvt[0].u[2];
            v.u[2] = yypvt[0].u[3];
            v.u[3] = yypvt[0].u[4];
            v.u[4] = yypvt[0].u[5];
            v.u[5] = yypvt[0].u[6];
            v.ds.type = qt;
            memcpy(&yyval, &v, 9 * sizeof(unsigned int));
            break;
        }
        case 0x86:
        case 0xd4:
        case 0xd7:
        case 0xdc:
        case 0xdd:
        case 0xe5:
        case 0xf6:
        empty_value:
            yyval.u[0] = 0;
            break;
        case 0x87:
            error(ERR(0x80b), 0x4c, 0x10);
            // fall through
        case 0x88:
            yyval.sym = AllocSymbol(0xb, g_idDummySym, BlockScope ? LIFE_2 : LIFE_0);
            yyval.sym->m_type = ErrorType;
            yyval.sym->m_flags1 |= 2;
            break;
        case 0x89:
            if (!Out_funcdef && !(ParseFlagsA & PFA_SKIP_BLOCK)) {
                InternalEnterBlock();
                RecursiveParseFlags[ParenDepth] &= 0xfc;
            } else {
                ParseFlagsA |= PFA_SKIP_BLOCK;
                SkipToRcurly();
            }
            break;
        case 0x8a:
            if (!Out_funcdef && !(ParseFlagsA & PFA_SKIP_BLOCK))
                InternalLeaveBlock();
            else
                ParseFlagsA &= ~PFA_SKIP_BLOCK;
            break;
        case 0x8f:
            check_empty_decl(&yypvt[-1].ds);
            break;
        case 0x91:
        case 0xb3:
        clear_errflag:
            pp->yyerrflag = 0;
            break;
        case 0x97:
            EHleave_stmt();
            break;
        case 0x98:                                   // break;
            if (Break != 0) {
                op_pragma(PRAGMA(1));
                ttoil_specific((OPTYPE)0x3a, Break->m_label);
            } else {
                error(ERR(0x7fb));
            }
            break;
        case 0x99:                                   // continue;
            if (Continue != 0) {
                op_pragma(PRAGMA(1));
                ttoil_specific((OPTYPE)0x3a, Continue->m_label);
            } else {
                error(ERR(0x7fc));
            }
            break;
        case 0x9a:
            ReturnStmt(0, 0);
            break;
        case 0x9b:
            ReturnStmt(yypvt[-1].tree, 0);
            goto free_stmt_heap;
        case 0x9c: {                                 // label:
            Symbol_t* lab = get_label(yypvt[-1].id);
            if (lab == 0) {
                lab = DefinePartialLabel(SP(yypvt[-1].id));
                enter_label(lab);
            }
            op_pragma(PRAGMA(1));
            ttoil_specific((OPTYPE)0x3a, lab ? build_snode(lab, false) : 0);
            goto free_stmt_heap;
        }
        case 0x9d:
            inline_assembler();
            if (iParallelRegionLevel != 0)
                error(ERR(0xbc3));
            break;
        case 0x9e:                                   // expression statement
            yypvt[-1].tree = CheckExpressionForEffect(yypvt[-1].tree, TOKEN(0xb9));
            ttoil(yypvt[-1].tree);
        free_stmt_heap:
            if (pp->yyerrflag == 0)
                freemem(LIFE_3);
            pStringBuffer = StringBuffer;
            break;
        case 0xa0:
        case 0xa1:
            LabelToil(yypvt[-1].tree);
            break;
        case 0xa2:                                   // while (cond)
            yypvt[-1].tree = CheckExpressionForEffect(yypvt[-1].tree, TOKEN(0x28));
            loop_start(0, yypvt[-1].tree, 0, false);
            DecrementParenDepth();
            break;
        case 0xa3:
        case 0xa6:
            loop_end();
            break;
        case 0xa4:                                   // for (init; cond; incr)
            yypvt[-4].tree = CheckExpressionForEffect(yypvt[-4].tree, TOKEN(0xb9));
            yypvt[-2].tree = CheckExpressionForEffect(yypvt[-2].tree, TOKEN(0x28));
            yypvt[0].tree = CheckExpressionForEffect(yypvt[0].tree, TOKEN(0xb9));
            loop_start(yypvt[-4].tree, yypvt[-2].tree, yypvt[0].tree, false);
            break;
        case 0xa5:
        case 0xd2:
            goto close_formals;
        case 0xa7:
            do_stmt();
            break;
        case 0xa8:                                   // do stmt while (cond);
            yypvt[-1].tree = CheckExpressionForEffect(yypvt[-1].tree, TOKEN(0x28));
            LabelToil(Continue->m_label);
            if (yypvt[-1].tree != 0)
                cbranch(yypvt[-1].tree, Start->m_label, 1);
            op_pragma(PRAGMA(1));
            LabelToil(Break->m_label);
            Stack_depth -= 3;
            Start = Start->m_prev;
            Continue = Continue->m_prev;
            Break = Break->m_prev;
            if (Stack_depth == 0)
                freemem(LIFE_4);
            if (pp->yyerrflag == 0)
                freemem(LIFE_3);
            pStringBuffer = StringBuffer;
            goto close_formals;
        case 0xaa:                                   // switch (expr)
            yypvt[-1].tree = CheckExpressionForEffect(yypvt[-1].tree, TOKEN(0x28));
            DecrementParenDepth();
            switch_stmt(yypvt[-1].tree);
            RecursiveParseFlags[ParenDepth] &= 0xfc;
            break;
        case 0xab:
            op_pragma(PRAGMA(1));
            ttoil_specific((OPTYPE)0x3a, Break->m_label);
            end_switch();
            Stack_depth -= 4;
            Start = Start->m_prev;
            Break = Break->m_prev;
            Case = Case->m_prev;
            Default = Default->m_prev;
            if (Stack_depth == 0)
                freemem(LIFE_4);
            break;
        case 0xac:
            EHLeaveExceptBlock();
            break;
        case 0xad:
            EHfinally();
            break;
        case 0xae:
            EHLeaveFinallyBlock();
            break;
        case 0xb1:
            error(ERR(0x885));
            break;
        case 0xb2:
            error(ERR(0xa92));
            SkipToRcurly();
            break;
        case 0xb4:
            OmpParallelInjectStreams(yypvt[0].omp);
            break;
        case 0xb5:
            yypvt[0].tree = OmpBoolArgExpr(yypvt[0].tree, "if");
            break;
        case 0xb6:
            yypvt[0].tree = OmpIntArgExpr(yypvt[0].tree, "num_threads");
            break;
        case 0xb7:
            OmpCheckDataSharingArgLists(yypvt[-6].omp, (OmpVarListList*)yypvt[0].list, true);
            OmpEmitParallel(yypvt[-6].omp, yypvt[-4].tree, yypvt[-2].tree);
            break;
        case 0xb8:
            OmpLeaveStructuredBlock(TOKEN(0x94));
            OmpPopDirective(yypvt[-8].omp);
            OmpPrivatizedSyms.Pop();
            InternalLeaveBlock();
            yyval.p[0] = yypvt[0].p[0];
            break;
        case 0xb9: {
            OmpDirectiveData_t* dir = yypvt[0].omp;
            if (dir->m_scope != 0)
                dir->m_scope->Exit(OmpScopeArg);
            OmpRelease(dir->m_scope);
            OmpRelease(dir->m_clauses);
            break;
        }
        case 0xba:
            yypvt[-2].omp->m_numThreads = OmpIntArgExpr(yypvt[0].tree, "schedule");
            break;
        case 0xbb:
            OmpCheckDataSharingArgLists(yypvt[-4].omp, (OmpVarListList*)yypvt[0].list, false);
            if (tokenInputStack.peekToken()->m_kind != 0x2b) {
                error(ERR(0xbc6), yypvt[-4].omp->m_arg);
                (*tokenInputStack.m_top)->pushToken(EmptyToken);
            }
            yyval.omp = yypvt[-4].omp;
            break;
        case 0xbc:
        case 0xbf:
            yyval.p[0] = yypvt[0].p[0];
            break;
        case 0xbd:
        case 0xc0:
        case 0xcb:
        case 0xcd: {
            OmpDirectiveData_t* dir = yypvt[0].omp;
            if (dir->m_scope != 0)
                dir->m_scope->Exit(OmpScopeArg);
            OmpRelease(dir->m_scope);
            break;
        }
        case 0xbe:
            OmpCheckDataSharingArgLists(yypvt[-2].omp, (OmpVarListList*)yypvt[0].list, false);
            if (tokenInputStack.peekToken()->m_kind != TOK_LCURLY) {
                error(ERR(0xbe5));
                (*tokenInputStack.m_top)->pushToken(EmptyToken);
            }
            yyval.omp = yypvt[-2].omp;
            break;
        case 0xc1:
            OmpCheckDataSharingArgLists(yypvt[-2].omp, (OmpVarListList*)yypvt[0].list, false);
            OmpEmitSingle(yypvt[-2].omp);
            break;
        case 0xc2:
            OmpEmitSingleEnd(yypvt[-4].omp);
            break;
        case 0xc3: {                                 // #pragma omp single: enter a structured block (kind 0x99)
            op_pragma(PRAGMA(0x2e));
            int lvl = iStructuredBlockLevel;
            OmpDirectiveData_t* dir = yypvt[0].omp;
            OmpBlockStack[lvl].m_kind = 0x99;
            OmpBlockStack[lvl].m_arg = dir->m_arg;
            OmpBlockStack[lvl].m_flags = dir->m_kind;
            if (lvl > 0 && OmpBlockStack[lvl - 1].m_kind != 0x94) {
                for (OmpBlock* e = &OmpBlockStack[lvl - 1]; e >= &OmpBlockStack[0]; e--) {
                    if (e->m_kind == 0x94)
                        break;
                    if (e->m_kind == 0x95 || e->m_kind == 0x96 || e->m_kind == 0x98) {
                        error_with_forced_pos(dir->m_pos, ERR(0xbda), dir->m_arg, e->m_arg);
                        break;
                    }
                }
            }
            iStructuredBlockLevel++;
            InternalEnterBlock();
            break;
        }
        case 0xc4:
            OmpLeaveStructuredBlock(TOKEN(0x99));
            break;
        case 0xc5:
            OmpEmitCritical(yypvt[0].omp);
            break;
        case 0xc6:
            OmpEmitCriticalEnd();
            break;
        case 0xc7: {                                 // #pragma omp critical (kind 0x9e)
            op_pragma(PRAGMA(0x2f));
            int lvl = iStructuredBlockLevel;
            OmpDirectiveData_t* dir = yypvt[0].omp;
            OmpBlockStack[lvl].m_kind = 0x9e;
            OmpBlockStack[lvl].m_arg = dir->m_arg;
            OmpBlockStack[lvl].m_flags = dir->m_kind;
            if (lvl > 0 && (OmpBlockStack[lvl - 1].m_kind != 0x95 || !(OmpBlockStack[lvl - 1].m_flags & 0x2000)))
                error_with_forced_pos(dir->m_pos, ERR(0xbdb));
            iStructuredBlockLevel++;
            InternalEnterBlock();
            break;
        }
        case 0xc8:
            OmpLeaveStructuredBlock(TOKEN(0x9e));
            break;
        case 0xc9:
            yypvt[-1].tree = CheckExpressionForEffect(yypvt[-1].tree, TOKEN(0xb9));
            OmpEmitAtomic(yypvt[-1].tree);
            break;
        case 0xca: {
            OmpDirectiveData_t* dir = yypvt[0].omp;
            if (iStructuredBlockLevel > 0 && OmpBlockStack[iStructuredBlockLevel - 1].m_kind != 0x94)
                error_with_forced_pos(dir->m_pos, ERR(0xbda), dir->m_arg,
                                      OmpBlockStack[iStructuredBlockLevel - 1].m_arg);
            op_pragma(PRAGMA(0x2d));
            break;
        }
        case 0xcc:
            OmpCheckDataSharingArgLists(yypvt[-2].omp, (OmpVarListList*)yypvt[0].list, false);
            OmpEmitFlush(yypvt[-2].omp);
            break;
        case 0xce:
            OmpCheckDataSharingArgLists(yypvt[-2].omp, (OmpVarListList*)yypvt[0].list, false);
            OmpHandleThreadPrivate(yypvt[-2].omp);
            break;
        case 0xcf:
            ParseFlagsC |= PFC_OMP_FOR_INIT;
            break;
        case 0xd0:
            ParseFlagsC &= ~PFC_OMP_FOR_INIT;
            yypvt[-1].tree = OmpForCheckInit(yypvt[-5].omp, yypvt[-1].tree);
            break;
        case 0xd1:
            yypvt[-2].tree = OmpForCheckCondition(yypvt[-9].omp, yypvt[-2].tree);
            OmpForLoopStart(yypvt[-9].omp, yypvt[-5].tree, yypvt[-2].tree, yypvt[0].tree);
            break;
        case 0xd3:
            OmpForLoopEnd(yypvt[-13].omp);
            break;
        case 0xd5:
            OmpEmitSections(yypvt[-1].omp);
            break;
        case 0xd6:
            OmpEmitSectionsEnd(yypvt[-4].omp);
            break;
        case 0xd9:
            OmpEmitSection();
            break;
        case 0xda:
            OmpEmitSectionStructuredBlock();
            break;
        case 0xdb:
            yyval.p[0] = yypvt[-1].p[0];
            if (yypvt[-1].tree != 0 && (yypvt[-1].tree->m_flags & 8))
                yyval.p[0] = 0;
            break;
        case 0xde:
        case 0xe6:
            yyval.p[0] = yypvt[-1].p[0];
            break;
        case 0xdf:
            if (yypvt[0].p[0] == 0)
                goto empty_value;
            yyval.list = new (LIFE_3) OmpVarListList;
            ((OmpVarListList*)yyval.list)->push_back((OmpClauseVarList_t*)yypvt[0].p[0]);
            break;
        case 0xe0:
            if (yypvt[0].p[0] != 0) {
                if (yypvt[-1].p[0] == 0)
                    yypvt[-1].list = new (LIFE_3) OmpVarListList;
                ((OmpVarListList*)yypvt[-1].list)->push_back((OmpClauseVarList_t*)yypvt[0].p[0]);
            }
            yyval.p[0] = yypvt[-1].p[0];
            break;
        case 0xe1:
            RecursiveParseFlags[ParenDepth] &= 0xfd;
            break;
        case 0xe2:
            if (yypvt[-1].p[0] == 0)
                goto empty_value;
            {
                OmpClauseVarList_t* c = new (LIFE_3) OmpClauseVarList_t;
                c->m_kind = yypvt[-3].u[2];
                c->m_syms = yypvt[-1].p[0];
                yyval.p[0] = c;
            }
            break;
        case 0xe3:
            if (yypvt[0].p[0] == 0)
                goto empty_value;
            yyval.list = new (LIFE_3) SymbolList;
            ((SymbolList*)yyval.list)->push_back((Symbol_t*)yypvt[0].p[0]);
            break;
        case 0xe4:
            if (yypvt[0].p[0] != 0) {
                if (yypvt[-2].p[0] == 0)
                    yypvt[-2].list = new (LIFE_3) SymbolList;
                ((SymbolList*)yypvt[-2].list)->push_back((Symbol_t*)yypvt[0].p[0]);
            }
            yyval.p[0] = yypvt[-2].p[0];
            break;
        case 0xe7:
            yyval.sym = OmpCheckIdent(yypvt[0].id);
            break;
        case 0xe8:
            SEHEnterTryBlock();
            break;
        case 0xe9:
            SEHLeaveTryBlock();
            break;
        case 0xea:
            ParseFlagsA |= PFA_IN_EXCEPT;
            break;
        case 0xeb:
            EHexcept(yypvt[-1].tree);
            ParseFlagsA &= ~PFA_IN_EXCEPT;
            goto close_formals;
        case 0xec:
            Cons_case = 0;
            break;
        case 0xee:
            DefineUserLabel(SP(yypvt[-1].id));
            break;
        case 0xef:                                   // case expr:
            if (yypvt[-1].tree != 0 && Case != 0) {
                op_pragma(PRAGMA(1));
                case_statement(yypvt[-1].tree);
            } else {
                error(ERR(0x7fe));
            }
            break;
        case 0xf0:                                   // default:
            if (Default == 0) {
                error(ERR(0x7ff));
            } else if (Default->m_label != 0) {
                error(ERR(0x800));
            } else {
                op_pragma(PRAGMA(1));
                if (Cons_case != 0) {
                    Default->m_label = Cons_case;
                } else {
                    Default->m_label = MakeMyLabel((NA_TYPE)0x14);
                    Cons_case = Default->m_label;
                    LabelToil(Cons_case);
                }
            }
            break;
        case 0xf1:                                   // if (cond)
            yyval.tree = MakeMyLabel((NA_TYPE)0x1e);
            yypvt[-1].tree = CheckExpressionForEffect(yypvt[-1].tree, TOKEN(0x28));
            if (yypvt[-1].tree != 0)
                cbranch(yypvt[-1].tree, yyval.tree, 0);
        close_formals:
            DecrementParenDepth();
            RecursiveParseFlags[ParenDepth] &= 0xfc;
            break;
        case 0xf2:                                   // else
            yyval.tree = MakeMyLabel((NA_TYPE)0x1e);
            ttoil_specific((OPTYPE)0x3a, yyval.tree);
            LabelToil(yypvt[-2].tree);
            op_pragma(PRAGMA(1));
            RecursiveParseFlags[ParenDepth] &= 0xfc;
            break;
        case 0xf3:
            yyval.q = 0;
            break;
        case 0xf4:
            if ((StunDepth < 0 || PchC.m_fExtensions == 0) && yypvt[0].q == 0)
                error(ERR(0x9a2));
            break;
        case 0xf5:
            yyval.q = con_e(yypvt[0].tree);
            break;
        case 0xf9:
            CheckExpressionForEffect(yypvt[-2].tree, TOKEN(0x10));
            // fall through
        case 0xf8:
        case 0xfa: case 0xfb: case 0xfc: case 0xfd: case 0xfe: case 0xff:
        case 0x100: case 0x101: case 0x102: case 0x103: case 0x104: case 0x105: case 0x106: case 0x107:
            // binary operator: $1 op $3
            yyval.tree = InternalBinaryTree(TOKEN(yypvt[-1].u[0]), yypvt[-2].tree, yypvt[0].tree);
            break;
        case 0x108:                                  // a ? b : c, with `x, 0` pads for comma operands
            if (yypvt[-2].tree->m_op == 0x80)
                yypvt[-2].tree = MakeComma(NewZeroOperand(), yypvt[-2].tree);
            if (yypvt[0].tree->m_op == 0x80)
                yypvt[0].tree = MakeComma(NewZeroOperand(), yypvt[0].tree);
            yyval.tree = InternalBinaryTree(TOKEN(yypvt[-3].u[0]), yypvt[-4].tree,
                                            InternalBinaryTree(TOKEN(yypvt[-1].u[0]), yypvt[-2].tree, yypvt[0].tree));
            break;
        case 0x10b:
            yyval.tree = ExplicitConversion(TOKEN(0), yypvt[-1].sym, yypvt[0].tree);
            break;
        case 0x10d:
            yyval.tree = InternalUnaryTree(TOKEN(0x100), yypvt[0].tree);
            break;
        case 0x10e:
            yyval.tree = InternalUnaryTree(TOKEN(0xf5), yypvt[0].tree);
            break;
        case 0x10f:
            yyval.tree = InternalUnaryTree(TOKEN(0x1c), yypvt[0].tree);
            break;
        case 0x110:
            yyval.tree = InternalUnaryTree(TOKEN(0x11), yypvt[0].tree);
            break;
        case 0x111:                                  // postfix ++ / --: x op 1
            C_value.m_hi = 0;
            C_value.m_lo = 1;
            yypvt[-1].u[0] = (yypvt[-1].u[0] == 0xdc) + 0xf3;
            yyval.tree = InternalBinaryTree(TOKEN(yypvt[-1].u[0]), yypvt[0].tree,
                                            build_const(DefaultIntType, C_value, currentTreeLife));
            break;
        case 0x112:
            yyval.tree = InternalUnaryTree(TOKEN(0xac), yypvt[0].tree);
            break;
        case 0x113:
            yyval.tree = InternalUnaryTree(TOKEN(0x0c), yypvt[0].tree);
            break;
        case 0x114:                                  // sizeof expr
            yyval.tree = yypvt[0].tree ? size_term(yypvt[0].tree) : 0;
            goto sizeof_done;
        case 0x115:                                  // sizeof (type)
            yyval.tree = size_const(yypvt[0].sym->m_type);
        sizeof_done:
            SizeofDepth--;
            UnEvaluatedExpressionDepth--;
            break;
        case 0x116: {                                // __alignof (expr)
            s_tree* t = ident(SP(yypvt[-1].id));
            if ((t->m_flags & 7) != 4)
                t = (s_tree*)t->m_ref;
            Symbol_t* sym = (Symbol_t*)t->m_ref;
            yyval.tree = align_const(sym->m_type, sym);
            DecrementParenDepth();
            UnEvaluatedExpressionDepth--;
            break;
        }
        case 0x117:                                  // __alignof (type)
            yyval.tree = align_const(yypvt[0].sym->m_type, yypvt[0].sym);
            UnEvaluatedExpressionDepth--;
            break;
        case 0x118:                                  // __assume (expr)
            yyval.tree = InternalUnaryTree(TOKEN(0x80), yypvt[-1].tree);
            DecrementParenDepth();
            AssumeDepth--;
            break;
        case 0x11a:                                  // x op 1
            C_value.m_hi = 0;
            C_value.m_lo = 1;
            yyval.tree = InternalBinaryTree(TOKEN(yypvt[-2].u[0]), yypvt[0].tree,
                                            build_const(DefaultIntType, C_value, currentTreeLife));
            break;
        case 0x11b:
            if (yypvt[-1].tree != 0 && yypvt[-1].tree->m_op == 0x10)
                warning(4, WARN(0x2c5));
            yyval.tree = InternalBinaryTree(TOKEN(yypvt[-2].u[0]), yypvt[-3].tree, yypvt[-1].tree);
            break;
        case 0x11c:
            yyval.tree = call_check(yyval.tree);
            DecrementParenDepth();
            break;
        case 0x11d:
            if (yyval.tree != 0 && !(yyval.tree->m_flags4 & 0x80))
                yyval.tree->m_last = yypvt[-1].tree;
            yyval.tree = call_check(yyval.tree);
            DecrementParenDepth();
            break;
        case 0x11e:
            SymTabMgr->m_f209 = 1;
            break;
        case 0x11f:
            yyval.tree = strop(TOKEN(yypvt[-3].u[0]), yypvt[-2].tree, SP(yypvt[0].id));
            SymTabMgr->m_f209 = 0;
            break;
        case 0x120:
            yyval.tree = ident(SP(yypvt[0].id));
            break;
        case 0x121:
            yyval.tree = build_const(yypvt[0].type, *(u_value*)&yypvt[0].u[2], currentTreeLife);
            break;
        case 0x122:
            yypvt[0].tree->m_type = create_type_for_string_constant(&yypvt[0].tree->m_str);
            break;
        case 0x123:
            yyval.tree = InternalUnaryTree(TOKEN(0x34), yypvt[-1].tree);
            DecrementParenDepth();
            break;
        case 0x124: {                                // string literal
            s_tree* t = (s_tree*)operator new(sizeof(s_tree), currentTreeLife);
            yyval.tree = t;
            t->m_flags = 5;
            t->m_op = 3;
            t->m_str.m_chars = (unsigned char*)yypvt[0].u[0];
            t->m_str.m_cb = yypvt[0].u[1];
            break;
        }
        case 0x125:                                  // adjacent string literals
            str_concat(&yypvt[-1].tree->m_str, (s_string*)&yypvt[0]);
            break;
        case 0x126: {                                // __FUNCTION__ and friends
            s_tree* t = (s_tree*)operator new(sizeof(s_tree), currentTreeLife);
            yyval.tree = t;
            t->m_flags = 5;
            t->m_op = 3;
            s_string* fs = get_FUNCSTRING(yypvt[0].id);
            t->m_str = *fs;
            break;
        }
        case 0x127:
            str_concat(&yypvt[-1].tree->m_str, get_FUNCSTRING(yypvt[0].id));
            break;
        case 0x128:
            DecrementParenDepth();
            convertPrefixedString(yypvt[-3].id, yypvt[-1].tree);
            yyval.tree = yypvt[-1].tree;
            break;
        case 0x129:
            DecrementParenDepth();
            convertPrefixedString(yypvt[-3].id, yypvt[-1].tree);
            str_concat(&yypvt[-4].tree->m_str, &yypvt[-1].tree->m_str);
            break;
        case 0x12a:
            FormalScopeDepth++;
            break;
        case 300: {
            Declarator_t* d = yypvt[0].decl;
            d->m_gtb->SetDeclSpecifiers(yypvt[-1].ds);
            d->m_gtb->FinishType();
            d->SetStorageClass(yypvt[-1].ds.cls);
            d->TypeSymbol();
            RecursiveParseFlags[ParenDepth] &= 0xfc;
            FormalScopeDepth--;
            yyval.sym = d->MakeSymbol((lifetime_e)-1);
            break;
        }
        case 0x12d:
            yyval.tree = funct(SP(yypvt[-1].id));
            break;
        case 0x12e:
            yyval.tree = term_funct(yypvt[-1].tree);
            break;
        case 0x12f:
            if (yypvt[0].tree == 0) {
                yyval.tree = 0;
            } else {
                s_tree* t = check_actual(yypvt[0].tree, 0);
                if (t == 0) {
                    yyval.tree = 0;
                } else {
                    t->m_val.m_hi = 0;
                    t->m_last = t;
                    yyval.tree = t;
                }
            }
            break;
        case 0x130:
            yyval.tree = build_arg(yypvt[0].tree, yypvt[-2].tree, 0);
            break;
        case 0x133:
            CAttrArgLimit = yypvt[-1].u[0];
            RecursiveParseFlags[ParenDepth] &= 0xfd;
            ParseFlagsA &= ~PFA_CATTR_ARGS;
            break;
        case 0x138:
            ParseFlagsA &= ~PFA_CATTR_ARGS;
            RecursiveParseFlags[ParenDepth] = (RecursiveParseFlags[ParenDepth] & 0xfd) | 0x10;
            CAttrArgLimit = 0x3fff;
            break;
        case 0x139:
            ParseFlagsA &= ~PFA_CATTR_ARGS;
            RecursiveParseFlags[ParenDepth] &= 0xed;
            break;
        case 0x13c:
            error(ERR(0xd51));
            break;
        case 0x13f:
            RecursiveParseFlags[ParenDepth] &= 0xef;
            if (yypvt[0].p[7] != 0) {
                BeginCAttributeWithTag((Symbol_t*)yypvt[0].p[7], LIFE_0);
            } else if (yypvt[0].p[6] != 0) {
                error(ERR(0x80e), yypvt[0].p[6]);
            }
            break;
        case 0x140:
        case 0x142: {
            CAttributeInfo* ca = CurCAttributes;
            CurCAttributes = 0;
            if (ca != 0) {
                ca->m_prev = CAttributeForThisDepth[ParenDepth];
                CAttributeForThisDepth[p] = ca;
            }
            ParseFlagsA &= ~PFA_CATTR_ARGS;
            RecursiveParseFlags[p] = (RecursiveParseFlags[p] & 0xfd) | 0x10;
            break;
        }
        case 0x141: {
            RecursiveParseFlags[ParenDepth] &= 0xef;
            spId_t id = { yypvt[0].id };
            BeginCAttributeWithIdent(id, LIFE_0);
            break;
        }
        case 0x144:
            RecursiveParseFlags[ParenDepth] |= 2;
            ParseFlagsA |= PFA_CATTR_ARGS;
            fCAttrPending = 1;
            break;
        case 0x146:
            RecursiveParseFlags[ParenDepth] |= 2;
            fCAttrPending = 1;
            break;
        case 0x147:
            ProcessCAttributeDefaultArg(yypvt[0].tree);
            break;
        case 0x14a:
            if (CurCAttributes != 0) {
                unsigned int name = yypvt[-2].u[0];
                CurCAttributes->AddArg(name, yypvt[0].u[0]);
                CAttrArgCount++;
            }
            break;
        case 0x14b:
            ProcessCAttributeUnnamedArg(yypvt[0].q);
            break;
        }

next:
        pp->yyps += 1;
        if (pp->yyps >= &pp->yys[YYMAXDEPTH])
            break;
    }

stack_overflow:
    yyerror_syntax("yacc stack overflow");
    return 1;
}

// @ 0x10a204c0
// regs: expected token eax (only compared with ')'), offending token ecx
static void yyerror_unexpected(int expected, Token const* tok)
{
    if (ParseFlagsB & PFB_ERROR_SEEN)
        return;
    if (tok == 0)
        fatal((FatalNumber)4);
    switch (tok->m_kind) {
    case 1:
        if ((unsigned int)(CurlyStackDepth - 1) < 0x7f)
            fatal_varargs((FatalNumber)0x4b, __NMSG_TEXT(CurlyStackDepth - 1), CurlyStackLine[CurlyStackDepth]);
        fatal((FatalNumber)4);
    case 2:
        if (tok->m_value.u[0] == 0)
            error(ERR(0x861));
        else
            error(ERR(0x862));
        break;
    case 0x8b:
    case 0x8e: {
        DiagnosticState_t* ds = 0;
        ds->BeginDiagnostic(tokenInputStack.m_pos);
        error(ERR(0xb22), *(int*)CurrentPrimaryParser->yychar);
        if ((unsigned int)(CurlyStackDepth - 1) < 0x7f)
            message_continuation((MessageNumber)0x1883, CurlyStackLine[CurlyStackDepth]);
        ds->EndDiagnostic();
        break;
    }
    case 0x97:
        error(ERR(0xbe4));
        CurrentPrimaryParser->yychar = 0;
        break;
    case 0xc9:
    case 0xca:
        error(ERR(0x860));
        break;
    default:
        error(ERR(0x85f));
        break;
    }
    if (expected == TOK_RPAREN) {
        if (ParenDepth == 0)
            ParenDepth = 1;
    } else {
        ParenDepth = 0;
    }
}

// @ 0x10a206f0
// regs: message eax. A message starting with 'y' ("yacc stack overflow") is fatal.
static void yyerror_syntax(char const* msg)
{
    if (ParseFlagsB & PFB_ERROR_SEEN)
        return;
    if (*msg == 'y')
        fatal((FatalNumber)0x1a);
    Token const* tok = CurrentPrimaryParser->yychar;
    switch (Tokstrings_token[tok->m_kind]) {
    case 0:
    case 1:
        if ((unsigned int)(CurlyStackDepth - 1) < 0x7f)
            fatal_varargs((FatalNumber)0x4b, __NMSG_TEXT(0), CurlyStackLine[CurlyStackDepth]);
        fatal((FatalNumber)4);
    case 2:
        if (tok->m_value.u[0] != 0)
            error(ERR(0x80d), tok->m_value.u[0]);
        else
            error(ERR(0x854));
        return;
    case 0x89:
        if (Current_function == 0)
            error(ERR(0x999), tok->m_value.u[0]);
        error(ERR(0x80b), 0x4c, 3);
        return;
    case 0x8b:
    case 0x8e: {
        DiagnosticState_t* ds = 0;
        ds->BeginDiagnostic(tokenInputStack.m_pos);
        error(ERR(0xb22), *(int*)CurrentPrimaryParser->yychar);
        if ((unsigned int)(CurlyStackDepth - 1) < 0x7f)
            message_continuation((MessageNumber)0x1883, CurlyStackLine[CurlyStackDepth]);
        ds->EndDiagnostic();
        return;
    }
    case 0xca:
        if (tok->m_value.u[6] != 0)
            error(ERR(0x8b2), tok->m_value.u[6]);
        else
            error(ERR(0x80e), tok->m_value.u[5]);
        return;
    }
    error(ERR(0x80b), 0x4c, tok->m_kind);
}

// @ 0x10a20930
// regs: esi (heap reset); skips to the matching '}' (pushed back) or EOF
void __fastcall SkipToRcurly()
{
    int depth = 0;
    for (;;) {
        Token const* t;
        do {
            t = tokenInputStack.getToken();
        } while ((unsigned int)t->m_kind > 0xfb);
        switch (t->m_kind) {
        case TOK_EOF:
            return;
        case TOK_RCURLY:
            if (depth == 0) {
                (*tokenInputStack.m_top)->pushToken(t);
                return;
            }
            depth--;
            break;
        case TOK_LCURLY:
            depth++;
            break;
        case TOK_SEMI:
            HeapManager::ActiveHeaps[3].Reset();
            // fall through
        case TOK_STRING:
            pStringBuffer = StringBuffer;
            break;
        case TOK_BAD:
            fatal((FatalNumber)4);
        }
    }
}

// @ 0x10a20ac0
// Skips tokens until one of the listed kinds (terminated by TOK_NONE) is seen outside nested braces/parens.
Token const* __cdecl SkipToToken(Token const* t, ...)
{
    int braces = 0;
    int parens = 0;
    for (;;) {
        if (braces == 0 && parens == 0) {
            va_list ap;
            va_start(ap, t);
            for (;;) {
                int k = va_arg(ap, int);
                if (k == (int)t->m_kind)
                    return t;
                if (k == TOK_NONE)
                    break;
            }
            va_end(ap);
        }
        switch (t->m_kind) {
        case TOK_EOF:
            return EofToken;
        case TOK_RCURLY:
            braces--;
            break;
        case TOK_LCURLY:
            braces++;
            break;
        case TOK_LPAREN:
            parens++;
            break;
        case TOK_RPAREN:
            parens--;
            break;
        case TOK_SEMI:
            HeapManager::ActiveHeaps[3].Reset();
            // fall through
        case TOK_STRING:
            pStringBuffer = StringBuffer;
            break;
        case TOK_BAD:
            fatal((FatalNumber)4);
        }
        t = tokenInputStack.getToken();
    }
}

// @ 0x10a20ca0
// Resets the per-declaration state after an external definition (or an error in one).
void __fastcall ClearExternalDefn(int)
{
    if (HandlingControlC != 0)
        OKToHandleCtrlC();
    if ((*tokenInputStack.m_top)->Kind() == 1 && CurrentPrimaryParser->yyerrflag == 0)
        HeapManager::ActiveHeaps[2].Reset();
    if (CurrentPrimaryParser->yyerrflag == 0)
        HeapManager::ActiveHeaps[3].Reset();
    int depth = ParenDepth;
    ParseFlagsA &= ~(PFA_KR_DECLS | PFA_FORMAL_NAMES);
    RecursiveParseFlags[depth] &= 0xfc;
    unsigned int b = ParseFlagsB & ~(PFB_ERROR_SEEN | 0x10000);
    unsigned int had = ParseFlagsB & PFB_TU_HAD_DECL;
    pStringBuffer = StringBuffer;
    Current_function = 0;
    XformedFormalList = 0;
    CurrFormalList = 0;
    XformedFormalListType = 0;
    CurrFormalListType = 0;
    ParseFlagsB = b;
    if (had != 0)
        ParseFlagsB = b | PFB_TU_HAS_DECL;
    if (Nerrors != 0) {
        SymTabMgr->m_cur = SymTabMgr->m_global;
        SymTabMgr->m_f208 = 0;
        ParenDepth = 0;
        Lex_level = 0;
        LexicalIndex = 0;
        CAttributeForThisDepth[0] = 0;
        return;
    }
    CAttributeForThisDepth[depth] = 0;
}

// @ 0x10a20db0
// Runs the parser on a private heap-allocated stack (the grammar re-enters itself for nested parses), keeping the
// caller's yyval.
int __fastcall CallPrimaryParser()
{
    PrimaryParser* saved = CurrentPrimaryParser;
    s_lextype savedVal = yyval;
    PrimaryParser* pp = (PrimaryParser*)malloc(sizeof(PrimaryParser));
    if (pp == 0)
        fatal((FatalNumber)0x3c);
    pp->yychar = 0;
    pp->yystate = 0;
    pp->yyerrflag = 0;
    pp->yynerrs = 0;
    pp->yyps = &pp->yys[-1];
    pp->yypv = &pp->yyv[-1];
    CurrentPrimaryParser = pp;
    int r = pp->Parse();
    if (CurrentPrimaryParser != 0)
        free(CurrentPrimaryParser);
    yyval = savedVal;
    CurrentPrimaryParser = saved;
    return r;
}

// @ 0x10a20e50
// regs: Token const*& ebx, Declarator_t* edi, declspec_t on the stack (ret 36). Called when a declarator is
// followed by what should be a function body.
Symbol_t* __fastcall ReduceFunctionHead(declspec_t ds, Declarator_t* d, Token const*& tok)
{
    ParseFlagsA &= ~PFA_KR_DECLS;
    RecursiveParseFlags[ParenDepth] &= 0xfc;
    d->SetStorageClass(ds.cls);
    d->m_gtb->SetDeclSpecifiers(ds);
    d->m_gtb->FinishType();
    d->m_cattrs = CAttributeForThisDepth[ParenDepth];
    if (tok == 0)
        tok = yylex();
    else if (tok->m_kind == TOK_ID)
        tok = LexerGatherType(tok);
    switch (tok->m_kind) {
    case 2:
        error(ERR(0x80d), tok->m_value.u[0]);
        tok = EmptyToken;
        return 0;
    default:
        yyerror_unexpected(TOK_LCURLY, tok);
        break;
    case 4:
    case 6:
        if (d->m_sym == 0 || d->m_gtb->m_head == 0 || d->m_gtb->m_head->m_kind == 2)
            goto start_function;
        error(ERR(0x98c), d->m_sym);
        break;
    case TOK_LCURLY:
    start_function:
        d->StartFunction(&ds);
        return d->m_sym;
    }
    (*tokenInputStack.m_top)->pushToken(tok);
    tok = EmptyToken;
    ParseFlagsB |= PFB_ERROR_SEEN;
    return 0;
}

// @ 0x10a20fb0
// regs: declarator edi, declspec on the stack (ret 36)
Symbol_t* __fastcall ReducePascalFormal(declspec_t ds, Declarator_t* d)
{
    d->SetStorageClass(ds.cls);
    d->m_kind = Declarator_t::DK_Pascal;
    d->m_gtb->SetDeclSpecifiers(ds);
    d->m_gtb->FinishType();
    d->m_cattrs = CAttributeForThisDepth[ParenDepth];
    d->AttributeSymbol(&ds);
    RecursiveParseFlags[ParenDepth] &= 0xfc;
    return d->MakeSymbol((lifetime_e)-1);
}

// @ 0x10a21040
// regs: declarator eax, declspec on the stack (ret 36)
Symbol_t* __fastcall ReduceTypeFormal(declspec_t ds, Declarator_t* d)
{
    d->SetStorageClass(ds.cls);
    d->m_kind = Declarator_t::DK_Type;
    d->m_id = g_idTypeFormal;
    d->m_gtb->SetDeclSpecifiers(ds);
    d->m_gtb->FinishType();
    d->m_cattrs = CAttributeForThisDepth[ParenDepth];
    d->TypeSymbol();
    d->AttachCAttributes();
    RecursiveParseFlags[ParenDepth] &= 0xfc;
    return d->MakeSymbol((lifetime_e)-1);
}

NOINL
// ---- std::list members (hand-written <list>; each node 12 bytes from the LIFE_3/LIFE_1 heap)
namespace std {
template<class T, class A>
typename _List_nod<T, A>::_Node* list<T, A>::_Buynode()
{
    typename _List_nod<T, A>::_Node* n =
        (typename _List_nod<T, A>::_Node*)HeapManager::ActiveHeaps[A::life].AllocEven(sizeof(*n));
    if (n != 0) {
        n->_Next = n;
        n->_Prev = n;
    }
    return n;
}

template<class T, class A>
typename _List_nod<T, A>::_Node* list<T, A>::_Buynode(typename _List_nod<T, A>::_Node* _Next,
                                                      typename _List_nod<T, A>::_Node* _Prev, T const& _Val)
{
    typename _List_nod<T, A>::_Node* n =
        (typename _List_nod<T, A>::_Node*)HeapManager::ActiveHeaps[A::life].AllocEven(sizeof(*n));
    if (n != 0) {
        n->_Next = _Next;
        n->_Prev = _Prev;
        n->_Myval = _Val;
    }
    return n;
}

template<class T, class A>
void list<T, A>::_Incsize(unsigned int _Count)
{
    if (0x3fffffff - _Mysize < _Count)
        throw length_error("list<T> too long");
    _Mysize += _Count;
}
}

typedef stl::STLAlloc_t<Symbol_t*, 3> SymA;
typedef stl::STLAlloc_t<OmpClauseVarList_t*, 3> OmpA;
typedef stl::STLAlloc_t<CVTypeBuffer_t*, 1> CVA;

// @ 0x10a210d0
template void std::list<Symbol_t*, SymA>::push_back(Symbol_t* const&);
// @ 0x10a21100
template void std::list<OmpClauseVarList_t*, OmpA>::push_back(OmpClauseVarList_t* const&);
// @ 0x10a21130
template std::_List_nod<Symbol_t*, SymA>::_Node* std::list<Symbol_t*, SymA>::_Buynode();
// @ 0x10a211b0
template std::_List_nod<OmpClauseVarList_t*, OmpA>::_Node* std::list<OmpClauseVarList_t*, OmpA>::_Buynode();
// @ 0x10a21230
template std::_List_nod<Symbol_t*, SymA>::_Node* std::list<Symbol_t*, SymA>::_Buynode(
    std::_List_nod<Symbol_t*, SymA>::_Node*, std::_List_nod<Symbol_t*, SymA>::_Node*, Symbol_t* const&);
// @ 0x10a212d0 (ICF: list<CVTypeBuffer_t*,..1>, list<OmpClauseVarList_t*,..3> and list<Symbol_t*,..3> _Incsize)
template void std::list<CVTypeBuffer_t*, CVA>::_Incsize(unsigned int);
// @ 0x10a212d0
template void std::list<OmpClauseVarList_t*, OmpA>::_Incsize(unsigned int);
// @ 0x10a212d0
template void std::list<Symbol_t*, SymA>::_Incsize(unsigned int);
// @ 0x10a21340
template std::_List_nod<OmpClauseVarList_t*, OmpA>::_Node* std::list<OmpClauseVarList_t*, OmpA>::_Buynode(
    std::_List_nod<OmpClauseVarList_t*, OmpA>::_Node*, std::_List_nod<OmpClauseVarList_t*, OmpA>::_Node*,
    OmpClauseVarList_t* const&);

INL

// @ 0x10a213e0
// regs: life eax, kind bl, id edi
Symbol_t* __fastcall AllocSymbol(unsigned char kind, Id_t* id, lifetime_e life)
{
    Symbol_t* s = (Symbol_t*)HeapManager::ActiveHeaps[life].AllocEven((sizeSymAlloc[kind] + 3) & ~3u);
    if (s != 0) {
        s->m_kind = kind;
        s->m_id = id;
        s->m_next = 0;
        if (kind == 4)
            s->m_x30 = 0;
    }
    return s;
}

// @ 0x10a21450
// regs: this eax, qualifier dx
Type_t const* Type_t::addQualifiers(unsigned short q) const
{
    if ((m_quals & q) != q) {
        Type_t t = *this;
        t.m_quals |= q;
        return hash_type(&t);
    }
    return this;
}

// @ 0x10a214a0
void __fastcall DecrementParenDepth()
{
    if (ParenDepth > 0)
        ParenDepth--;
}

// @ 0x10a214c0
// regs: id eax, kind ecx, this esi
Declarator_t::Declarator_t(Id_t* id, DeclaratorKind_t kind)
{
    m_id = id;
    m_kind = kind;
    m_flags3b = (m_flags3b & ~0x20) | ((Current_function != 0) << 5);
    m_pos = tokenInputStack.m_pos;
    m_cattrs = 0;
    m_gtb = new (LIFE_3) GrammarTypeBuilder(m_id);
}

// @ 0x10a21530
// regs: this eax, class ecx
void Declarator_t::SetStorageClass(class_t const& c)
{
    unsigned int old = m_class.m_w[5];
    m_class = c;
    m_class.m_w[5] |= old;
}
