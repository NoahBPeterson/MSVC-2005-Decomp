// omp.obj: OpenMP (#pragma omp) front end: directive and clause parsing, the structured-block bookkeeping, the
// private/shared/reduction symbol stack (OmpPrivatizedSyms_t) and the __vcomp_* runtime calls the directives lower to.
// Status: src/c1/omp.md.
#define _SECURE_SCL 0
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack
#include <list>
#include <map>

#define C1_FILE "omp.c"

/* local declarations: to merge into the shared headers */

// ---------------------------------------------------------------------------------------------------- enums
enum e_token_t {
    T_IDENT = 2, T_COMMA = 0x10, T_NUMBER = 0x21, T_IF = 0x28, T_FOR = 0x2b, T_LPAREN = 0x34, T_RPAREN = 0x35,
    T_DEFAULT = 0x3c, T_STATIC = 0xaf, T_PRIVATE = 0x102, T_EOD = 0xd9,
    // the omp directive tokens (Tokstrings_text names: parallel, for, sections, section, single, master, critical, ...)
    T_OMP_PARALLEL = 0x94, T_OMP_FOR = 0x95, T_OMP_SECTIONS = 0x96, T_OMP_SECTION = 0x97, T_OMP_SINGLE = 0x98,
    T_OMP_MASTER = 0x99, T_OMP_CRITICAL = 0x9a, T_OMP_BARRIER = 0x9b, T_OMP_ATOMIC = 0x9c, T_OMP_FLUSH = 0x9d,
    T_OMP_ORDERED = 0x9e, T_OMP_THREADPRIVATE = 0x9f
};
enum e_bclass { BCLASS_MAX = 0x7fffffff };
enum OPTYPE { OPTYPE_MAX = 0x7fffffff };
enum PRAGMA_TYPE { PRAGMA_TYPE_MAX = 0x7fffffff };       // op_pragma's argument; omp passes 1, 0x2b, 0x2c, 0x2d, 0x30, 0x31
enum NA_TYPE { NA_TYPE_MAX = 0x7fffffff };
enum MessageNumber { MESSAGE_MAX = 0x7fffffff };
enum WarningNumber { WARNING_MAX = 0x7fffffff };
enum StopTokens { STOP_MAX = 0x7fffffff };
enum PushMode { PUSHMODE_MAX = 0x7fffffff };
enum DeclaratorKind_t { DECLKIND_MAX = 0x7fffffff };

#define ERR(n) ((ErrorNumber)(n))

// ---------------------------------------------------------------------------------------------------- front-end types
static __forceinline unsigned long PosBits(Position const& p) { return *(unsigned long const*)&p; }
struct Id_t {
    unsigned long m_unk0;
    char const* m_name;                              // +0x04
};
class Type_t {                                       // only the fields omp reads
public:
    unsigned short m_flags;                          // +0x00 low 4 bits class (3 = array, 1 = base), 0x10 integral,
                                                     //       0x20 volatile-ish [I], 0x100 float, 0x200/0x230 arithmetic
    unsigned char m_unk02;                           // +0x02 bit 5: const
    unsigned char m_unk03;
    Type_t const* m_elem;                            // +0x04 array element type
    struct ClassInfo* m_cls;                         // +0x08 class info when flags bit 10 (0x400) is set
    unsigned long getSizeofBasicType() const;        // 0x10a43430
    unsigned long getSizeofAllocation() const;       // 0x10a31ac0
    unsigned long getSizeof() const;                 // 0x10a319a0
    Type_t const* getFirstNonArrayType() const;      // 0x10a05e40
    bool isUnsigned() const;                         // 0x10a1d780
};
struct ClassInfo {
    unsigned char m_unk0;
    unsigned char m_fComplete;                       // +0x01 bit 0 [I]
};
struct s_tree {                                      // 0x18 bytes
    unsigned short m_op;                             // +0x00
    unsigned char m_unk02[3];
    unsigned char m_flags5;                          // +0x05 bits 1..3 ValueSize, 0x20 [I]
    unsigned char m_kind;                            // +0x06 low 3 bits: 2 node, 3 constant; 0x08, 0x80 flags
    unsigned char m_flags7;                          // +0x07 bit 0
    Type_t const* m_type;                            // +0x08
    s_tree* m_ring;                                  // +0x0c argument rings link back through here
    union {
        s_tree* m_left;                              // +0x10
        struct Symbol_t* m_sym;                      // leaf op 2
        long m_lo;                                   // constant
    };
    union {
        s_tree* m_right;                             // +0x14
        s_tree* m_next;                              // argument list
        long m_hi;
    };
};
C1_SIZE(s_tree, 0x18);
struct s_stack {                                     // break / continue label stacks
    s_stack* m_prev;                                 // +0x00
    s_tree* m_label;                                 // +0x04
};
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 10 or 11 = variable
    unsigned char m_f1;
    unsigned char m_f2;                              // bit 2: has an alias
    unsigned char m_f3;                              // +0x03 low 2 bits: storage-duration bits, 0x10 / 0x40 flags
    unsigned long m_unk04;
    Id_t* m_id;                                      // +0x08
    void* m_labLink;                                 // +0x0c (labels: points at the next label's +8)
    unsigned char m_unk10[8];
    Type_t const* m_type;                            // +0x18
    unsigned long m_key;                             // +0x1c
    unsigned long m_flags20;                         // +0x20 low 3 bits storage class, 0x8000 threadprivate
    unsigned char m_f24;                             // +0x24 bit 1: privatized
    unsigned char m_f25;
    unsigned char m_f26;                             // +0x26 bit 3: privatized (kind 10)
    unsigned char m_unk27[5];
    unsigned char m_labLevel;                        // +0x2c structured-block level of a label
    unsigned char GetBlockScopeLevel() const;        // 0x10a35dc0
};
class Token {                                        // [C 0x10a05d90]
public:
    int m_kind;                                      // +0x00
    int m_unk04;
    union {                                          // +0x08
        Id_t* m_id;
        void* m_ptr;
        int m_num;
    };
    Position m_pos;                                  // +0x0c (identifier tokens)
    int m_val10;                                     // +0x10
    int m_val14;                                     // +0x14
};
struct s_lextype { unsigned long dw[10]; };
class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00
    int m_unk4;
};
class TokenStream {                                  // 0x40 bytes
public:
    TokenStream(lifetime_e life, bool f);            // 0x10a05660
    virtual Token const* getTokenWorker();           // slot 0
    virtual Token const* peekToken();                // slot 1
    virtual void unget(Token const* t);              // slot 2 (+0x08)
    virtual void put(Token const* t);                // slot 3 (+0x0c)
    virtual void saveToken(Token const* t);
    virtual void CleanUpStream();
    virtual int GetStreamKind();
    virtual void rewind();
    virtual ~TokenStream();
    Position m_posA;                                 // +0x04
    unsigned char m_unk08[0x28];
    lifetime_e m_life;                               // +0x30
    unsigned char m_flags;                           // +0x34 bit 1: terminated (the end marker was appended)
    unsigned char m_unk35[0x0b];
    Token const* captureTokenStream(StopTokens, unsigned long);          // 0x10a0eb30
};
struct StreamNode {                                  // 0x14 bytes
    TokenStream* m_stream;                           // +0x00
    StreamNode* m_prev;                              // +0x04
    Position m_pos;                                  // +0x08
    int m_flag;                                      // +0x0c
    void (__fastcall* m_cleanup)(void);              // +0x10
};
class TokenStreamStack {
public:
    Position m_pos;                                  // +0x00
    StreamNode* m_top;                               // +0x04
    void newTOS(lifetime_e life, bool f);                                                    // 0x10a05610
    TokenStream* popStream();                                                                // 0x10a05c90
    Token const* getToken();                                                                 // 0x10a0f930
    Token const* peekToken();                                                                // 0x10a0fb30
    void pushStream(TokenStream* s, lifetime_e life, PushMode mode, void (__fastcall* cleanup)(void),
                    Position const& pos);                                                    // 0x10a0fbe0
    void unget(Token const* t) { m_top->m_stream->unget(t); }
};
extern TokenStreamStack tokenOutputStack;            // 0x10abb558
extern TokenStreamStack tokenInputStack;             // 0x10abb560
extern TokenStream* g_endToken;                      // 0x10a8a8e8 (a Token const*: the end-of-stream marker token)
extern Token* HardToken[];                           // 0x10a8a668 one preallocated token per hard token number
extern char const* Tokstrings_text[];                // 0x10a8c320
extern e_token_t const Tokstrings_token[];           // 0x10a75868 tree op -> token
extern unsigned long Tokstrings_properties[];        // [token]: 0x10 = keyword
extern unsigned long Tokstrings_size[];              // [token]: payload bytes
extern bool g_fWarnSingleUnderscore;                 // placeholder (not used)

struct declspec_t {                                  // 0x24 bytes: only the fields omp sets
    unsigned long m_flags;                           // +0x00 low 2 bits: 0, then |= 4
    unsigned long m_dw[7];                           // +0x04 .. +0x1c zero; [7] +0x18 = the variable's type
};
class GrammarTypeBuilder {                           // 0x48 bytes
public:
    Type_t const* m_type;                            // +0x00
    unsigned char m_rest[0x44];
    void FinishType();                               // 0x10a45220 (this in esi)
};
class Declarator_t {
public:
    Declarator_t(Id_t* id, DeclaratorKind_t kind);   // 0x10a214c0
    Symbol_t* DeclareSymbol(declspec_t* ds);         // 0x10a32db0 (ds in edi)
    unsigned char m_unk[0x0c];
    GrammarTypeBuilder* m_builder;                   // +0x0c
    unsigned long m_unk10;
    unsigned long m_dw14[6];                         // +0x14 .. +0x28
};
Id_t* __fastcall crUniqueId();                       // 0x10a2acd0

struct LifeNode;
class TreeFinder_t {                                 // walks a tree; CheckNode says whether a node ends the search
public:
    virtual bool CheckNode(s_tree* t) = 0;           // slot 0
    int m_unk04;
    int m_flags;                                     // +0x08 (0x10)
    bool CheckTree(s_tree* t);                       // 0x10a431e0
};

class OmpDirectiveData_t;
class OmpClauseVarList_t;
class OmpPrivatizedSyms_t;

namespace stl {
// The allocator c1's STL containers use: nodes come from the lifetime heap N and are never freed.
template<class T, int N> class STLAlloc_t {
public:
    typedef T value_type;
    typedef T* pointer;
    typedef T const* const_pointer;
    typedef T& reference;
    typedef T const& const_reference;
    typedef size_t size_type;
    typedef ptrdiff_t difference_type;
    template<class U> struct rebind { typedef STLAlloc_t<U, N> other; };
    STLAlloc_t() {}
    STLAlloc_t(STLAlloc_t const&) {}
    template<class U> STLAlloc_t(STLAlloc_t<U, N> const&) {}
    pointer address(reference r) const { return &r; }
    const_pointer address(const_reference r) const { return &r; }
    pointer allocate(size_type n, void const* = 0)
    {
        return (pointer)HeapManager::ActiveHeaps[N].AllocEven((unsigned int)(n * sizeof(T)));
    }
    void deallocate(pointer, size_type) {}
    void construct(pointer p, T const& v) { new ((void*)p) T(v); }
    void destroy(pointer) {}
    size_type max_size() const { return 0x7fffffffu / sizeof(T); }
};
template<class T, class U, int N> bool operator==(STLAlloc_t<T, N> const&, STLAlloc_t<U, N> const&) { return true; }
template<class T, class U, int N> bool operator!=(STLAlloc_t<T, N> const&, STLAlloc_t<U, N> const&) { return false; }
}

// A clause's variable list (shared(a, b) ...): the clause kind and the symbols it names [I]
class OmpClauseVarList_t {
public:
    unsigned long m_kind;                            // +0x00 1 shared, 2 private, 4 firstprivate, 8 lastprivate,
                                                     //       0x10 | op reduction, 0x20 copyin, 0x40 copyprivate
    std::list<Symbol_t*, stl::STLAlloc_t<Symbol_t*, 3> >* m_syms;     // +0x04
};
typedef std::list<OmpClauseVarList_t*, stl::STLAlloc_t<OmpClauseVarList_t*, 3> > OmpClauseVarLists_t;
// The original uses std::map<Symbol_t*, int, less, STLAlloc_t<pair<Symbol_t* const, int>, 2>> (a red-black tree: 14 of the
// 53 functions of omp.obj are its template instantiations).
typedef std::map<Symbol_t*, int, std::less<Symbol_t*>, stl::STLAlloc_t<std::pair<Symbol_t* const, int>, 2> > OmpVarMap_t;
// Stand-in glue (not original code): tools/ltcgcpp.py's forwarders for these members spell their calls as
// c2root_use((void*)result), which needs the iterator and the insert result to convert to void*. The conversions are
// added through the iterator's std::_Bidit base and a std::pair<iterator, bool> specialization; neither changes any
// mangled name or any generated code.
namespace std {
template<> struct _Bidit<pair<Symbol_t* const, int>, ptrdiff_t, pair<Symbol_t* const, int> const*, pair<Symbol_t* const, int> const&>
    : public _Iterator_base {
    typedef bidirectional_iterator_tag iterator_category;
    typedef pair<Symbol_t* const, int> value_type;
    typedef ptrdiff_t difference_type;
    typedef ptrdiff_t distance_type;
    typedef pair<Symbol_t* const, int> const* pointer;
    typedef pair<Symbol_t* const, int> const& reference;
    operator void*() const { return 0; }
};
template<> struct pair<OmpVarMap_t::iterator, bool> {
    typedef OmpVarMap_t::iterator first_type;
    typedef bool second_type;
    pair() : first(), second(false) {}
    pair(OmpVarMap_t::iterator const& a, bool const& b) : first(a), second(b) {}
    template<class U1, class U2> pair(pair<U1, U2> const& r) : first(r.first), second(r.second) {}
    operator void*() const { return 0; }
    OmpVarMap_t::iterator first;
    bool second;
};
}

// OmpDirectiveData_t: one parsed directive (0x40 bytes, from the token's value)
class OmpDirectiveData_t {
public:
    unsigned long m_flags;                           // +0x00 low nibble: schedule kind (1 static, 2 dynamic, 3 guided,
                                                     //       4 runtime); 0x400 reduction, 0x800 lastprivate, 0x100
                                                     //       copyin, 0x200 firstprivate, 0x1000 nowait, 0x2000 ordered,
                                                     //       0x20000000 default seen, 0x40000000 copyprivate,
                                                     //       0x80000000 for loop started
    char const* m_name;                              // +0x04 directive text
    Position m_pos;                                  // +0x08 where it started
    Token const* m_parallelTok;                      // +0x0c the "parallel" half of a combined directive
    TokenStream* m_if;                               // +0x10 if( ) tokens
    TokenStream* m_numThreads;                       // +0x14 num_threads( ) tokens
    bool m_defaultNone;                              // +0x18 default(none) (else shared)
    unsigned char m_pad19[3];
    TokenStream* m_chunk;                            // +0x1c schedule chunk tokens
    s_tree* m_chunkTree;                             // +0x20 [I]
    Symbol_t* m_loopVar;                             // +0x24 the for loop's variable
    Symbol_t* m_privVar;                             // +0x28 its private copy
    Symbol_t* m_aux;                                 // +0x2c
    Token const* m_critName;                         // +0x30 critical's (name)
    Symbol_t* m_critSym;                             // +0x34 its lock variable
    TokenStream* m_varStream;                        // +0x38 captured variable-list tokens
    OmpVarMap_t* m_vars;                             // +0x3c variable -> clause bits
};
C1_SIZE(OmpDirectiveData_t, 0x40);

// the stack of enclosing omp scopes
struct OmpScope {
    OmpScope* m_next;                                // +0x00
    int m_kind;                                      // +0x04 e_token_t of the directive (0x94 parallel ...)
    unsigned char m_blockScope;                      // +0x08 BlockScope when pushed
    unsigned char m_defaultNoneScope;                // +0x09 blkDefaultNoneScope when pushed
    unsigned short m_pad0a;
    struct OmpDict* m_dict;                          // +0x0c symbol -> OmpPrivatizedSyms_t::Value, once used
    int m_sectionState;                              // +0x10 sections: -1 none yet, 0 in a section, n sections seen
};
C1_SIZE(OmpScope, 0x14);

static void FirstprivateOne(Symbol_t* sym);
class OmpPrivatizedSyms_t {                          // the one global of this type: privateSyms
public:
    struct Value {
        Symbol_t* m_sym;                             // +0x00 the private copy
        unsigned long m_flags;                       // +0x04 bit 0 was privatized already, 1 reduction, 2 keep the
                                                     //       name, 3 lastprivate-ish
    };
    void Push(e_token_t kind);                                                  // 0x10a61250
    void Pop();                                                                 // 0x10a61290
    Symbol_t* Privatize(Symbol_t* sym, int flags);                              // 0x10a61360
    bool IsPrivate(Symbol_t* sym) const;                                        // 0x10a615a0
    void ReplacementPair(Symbol_t* sym, Symbol_t** pCopy, Symbol_t** pOrig) const;   // 0x10a61670
    bool IsParallelReduction(Symbol_t* sym) const;                              // 0x10a61720
    void CheckAvailable(Symbol_t* sym);                                         // 0x10a61750
private:
    LTCG_ROOTS;
    Value* GetValue(Symbol_t* sym) const;                                       // 0x10a61620
    friend void FirstprivateOne(Symbol_t* sym);
public:
    OmpScope* m_top;
};
extern OmpPrivatizedSyms_t privateSyms;              // 0x10aa9d0c

// error contexts: "while privatizing x for private" lines the compiler adds under a message
class ErrorContext {
public:
    virtual void Apply() = 0;
};
class OmpPrivateContext {
public:
    class LocalContext : public ErrorContext {
    public:
        virtual void Apply();                                                   // 0x10a60110
        char const* m_clause;                        // +0x04
        Symbol_t* m_sym;                             // +0x08
        Position m_savedPos;                         // +0x0c position to restore on exit
    };
};
struct ErrContextNode {
    ErrorContext* m_ctx;
    ErrContextNode* m_next;
};
extern ErrContextNode* g_errContexts;                // 0x10abc630
// RAII for the inlined constructor/destructor pair: push on the context stack (unless shutting down), restore the
// token position on the way out
struct ScopedLocalContext : OmpPrivateContext::LocalContext {
    ScopedLocalContext(char const* clause, Symbol_t* sym, Position pos)
    {
        m_clause = clause;
        m_sym = sym;
        m_savedPos = pos;
        if ((int)ExecutionState < 4) {
            ErrContextNode* n = (ErrContextNode*)HeapManager::ActiveHeaps[1].AllocEven(8);
            n->m_ctx = this;
            n->m_next = g_errContexts;
            g_errContexts = n;
        }
    }
    ~ScopedLocalContext()
    {
        if (g_errContexts)
            g_errContexts = g_errContexts->m_next;
        if (PosBits(m_savedPos))
            tokenInputStack.m_pos = m_savedPos;
    }
};

// the structured-block stack (iStructuredBlockLevel entries, 0x10 bytes)
struct OmpBlock {
    int m_kind;                                      // e_token_t
    char const* m_name;
    unsigned long m_flags;
    Symbol_t* m_sym;                                 // critical's lock variable
};
extern OmpBlock OmpBlockStack[];                     // 0x10ab89e8

// ---- globals (addresses from ltcgcpp globals / the disassembly)
extern int iStructuredBlockLevel;                    // 0x10a8bd38
extern int iParallelRegionLevel;                     // 0x10a8bd3c
extern unsigned char blkDefaultNoneScope;            // 0x10aa492b
extern unsigned char BlockScope;                     // 0x10aa54e2
extern Symbol_t* Label_ptr;                          // 0x10a8a4ec
extern int Stack_depth;                              // 0x10ab5e74
extern int Nerrors;                                  // 0x10ab5ec0
extern s_stack* Continue;                            // 0x10ab5f54
extern s_stack* Break;                               // 0x10ab5f5c
extern lifetime_e currentTreeLife;                   // 0x10a8a300
extern Type_t const* g_typeInt;                      // 0x10a8a584
extern Type_t const* gTypeVarargFn;                  // 0x10a8a5bc
extern Type_t const* gTypeVoid;                      // 0x10a8a5c0
extern Type_t const* gTypeVoidPtr;                   // 0x10a8a5cc
struct SymTable_t {                                  // one scope's table
    virtual void v0();
    virtual Symbol_t** Add(Symbol_t* sym);           // +0x04
    virtual Symbol_t** Find(Id_t* id);               // +0x08 -> &entry
};
struct SymbolTableManager_t {
    void* m_unk0;
    SymTable_t* m_scope[1];                          // +0x04.. one table per block level
    unsigned char m_unk[0x1fc];
    unsigned char m_level;                           // +0x208 innermost level
};
extern SymbolTableManager_t* CurSymTab;              // 0x10a8a5e0
extern unsigned long g_nextKey;                      // 0x10a8af64
extern unsigned long g_sizeSymAlloc[];               // 0x10a8a3f0 (sizeSymAlloc)
extern unsigned long g_cmdFlags3;                    // 0x10a8af90 bit 22 (0x400000): initializer in progress
extern unsigned long g_cmdFlags2;                    // 0x10a8af94 bit 4: no checking
extern bool g_StrictAnsi;                            // 0x10a8b2ec
extern bool g_flag10a8b2f0;                          // 0x10a8b2f0
extern bool g_FenvAccess;                            // 0x10a8b333
extern unsigned char g_walkerFlag;                   // 0x10abc5e8 (currentTreeWalker +8)
extern char const* g_str10a8c580;                    // 0x10a8c580
extern char const* g_str10a8c684;                    // 0x10a8c684
extern unsigned char Lex_level;                      // 0x10a8b?? (unnamed)
extern Symbol_t* Current_var_being_defined;
extern Symbol_t* Base_symbol;

struct CurrentTreeWalker {
    s_tree* m_tree;
    unsigned long m_pad;
    unsigned char m_f8;                              // +0x08
};
extern CurrentTreeWalker currentTreeWalker;          // 0x10abc5e0
extern bool PchFileCreated;                          // 0x10a8bcbb
extern bool PchMustCreate;                           // 0x10a8bccc

// dictionaries (dict.obj's templates) keyed by token or symbol
template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);
template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket {
    DictionaryBucket* m_next;                        // +0x00
    K m_key;                                         // +0x04
    V m_value;                                       // +0x08
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront {
public:
    lifetime_e m_life;                               // +0x00
    unsigned int m_nBuckets;                         // +0x04
    B** m_buckets;                                   // +0x08
    B* FindBucket(K key, bool fCreate);              // elsewhere
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
class Dictionary : public Impl {
public:
    V ValueAtKey(K key);
};
template<class D, int N1, int N2> D* __fastcall dict_new(lifetime_e);
#define DICT_HASH(key) ((unsigned int)(key) * 0x19660du + 0x3c6ef35fu)

typedef DictionaryBucket<e_token_t, bool, &BucketEq<e_token_t>, &GenericHash> TokenBoolBucket_t;
typedef DictionaryNoMoveToFront<e_token_t, bool, TokenBoolBucket_t, &GenericHash> TokenBoolImpl_t;
typedef Dictionary<e_token_t, bool, TokenBoolBucket_t, &GenericHash, TokenBoolImpl_t> TokenBoolDict_t;
extern TokenBoolImpl_t* DictionaryOfSingleUnderscoreTokens;     // 0x10a8bdf0

typedef DictionaryBucket<Symbol_t*, OmpPrivatizedSyms_t::Value*, &BucketEq<Symbol_t*>, &GenericHash> OmpValueBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, OmpPrivatizedSyms_t::Value*, OmpValueBucket_t, &GenericHash> OmpDict_t;
typedef Dictionary<Symbol_t*, OmpPrivatizedSyms_t::Value*, OmpValueBucket_t, &GenericHash, OmpDict_t> OmpDictV_t;
typedef DictionaryBucket<Symbol_t*, unsigned long, &BucketEq<Symbol_t*>, &GenericHash> SymULBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, unsigned long, SymULBucket_t, &GenericHash> SymULImpl_t;
typedef Dictionary<Symbol_t*, unsigned long, SymULBucket_t, &GenericHash, SymULImpl_t> SymULDict_t;
typedef DictionaryBucket<Symbol_t*, Symbol_t*, &BucketEq<Symbol_t*>, &GenericHash> SymSymBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, Symbol_t*, SymSymBucket_t, &GenericHash> SymSymImpl_t;

struct OmpDict : OmpDict_t {};

// ---- functions of other modules
void __cdecl error(ErrorNumber, ...);                                                       // 0x10a50590
bool __cdecl warning(int, WarningNumber, ...);                                              // 0x10a50aa0
void __cdecl message_continuation(MessageNumber, ...);                                      // 0x10a50e40
void __cdecl error_with_forced_pos(Position, ErrorNumber, ...);                             // 0x10a505c0
void __fastcall op_pragma(PRAGMA_TYPE);                                                     // 0x10a3d2a0
void __fastcall op_toil(OPTYPE, s_tree*);                                                   // 0x10a3b090
void __fastcall InternalEnterBlock();                                                       // 0x10a34ed0
void __fastcall InternalLeaveBlock();                                                       // 0x10a34f50
s_tree* __fastcall BuildIdent(Symbol_t*, bool);                                             // 0x10a2abb0
s_tree* __fastcall InternalAddressOf(s_tree*, int);                                         // 0x10a40fb0
void __fastcall ttoil(s_tree*);                                                             // 0x10a3a250
void __fastcall ttoil_1(s_tree*);                                                           // 0x10a3a570
s_tree* __fastcall InternalUnaryTree(e_token_t, s_tree*);                                   // 0x10a40790
s_tree* __fastcall InternalBinaryTree(e_token_t, s_tree*, s_tree*);                         // 0x10a3f660
s_tree* __fastcall BinaryTreeLeft(e_token_t, s_tree*, s_tree*);                             // 0x10a42d80
s_tree* __fastcall BinaryTree(e_token_t, s_tree*, s_tree*, Type_t const*);                  // 0x10a42e00
s_tree* __fastcall Convert(e_token_t, Type_t const*, s_tree*, int);                         // 0x10a5b400
Type_t const* __fastcall GetTypeForIntegralPromotion(Type_t const*);                        // 0x10a3eb70
s_tree* __fastcall PerformIntegralPromotion(s_tree*);                                       // 0x10a3ebc0
Symbol_t* __fastcall CreateInternalVariable(e_bclass, Type_t const*, bool);                 // 0x10a2ad20
bool __fastcall TypesAreEqualFullCheck(Type_t const* const, Type_t const* const);           // 0x10a44220
unsigned char __fastcall ValueSize(__int64);                                                // 0x10a230e0
s_tree* __fastcall build_arg(s_tree*, s_tree*, int);                                        // 0x10a28b90
void __fastcall create_intrinsic(int, s_tree*);                                             // 0x10a2e7e0
void __fastcall push_labs(s_stack**, NA_TYPE);                                              // 0x10a31dc0
void __fastcall LabelToil(s_tree*);                                                         // 0x10a3b8b0
s_tree* __fastcall build_snode(Symbol_t*, bool);                                            // 0x10a42e40
s_tree* __fastcall BuildCint(long);                                                         // 0x10a234a0
s_tree* __fastcall BuildCintNoTTZero(long);                                                 // 0x10a23440
s_tree* __fastcall BuildBigIntNoTTZero(__int64, int);                                       // 0x10a23300
s_tree* __fastcall BuildSizetInt(__int64);                                                  // 0x10a233d0
s_tree* __fastcall copy_tree_with_life(s_tree*, lifetime_e);                                // 0x10a3f070
Symbol_t* __fastcall setup_init(Symbol_t*);                                                 // 0x10a2ee40
void __fastcall simple_init(Symbol_t*, s_tree*, Declarator_t*, unsigned int);               // 0x10a2eed0
void __fastcall InternalSimpleInit(Symbol_t*, s_tree*, Declarator_t*, unsigned int);        // 0x10a2ef30
void __fastcall FlushStringInits();                                                         // 0x10a3d8b0
Id_t* __fastcall GetIdForString(char const*);                                               // 0x10a06de0
void __fastcall FlushToEndOfDirectiveToken(Token const*);                                   // 0x10a11010
Token const* __fastcall AllocToken(e_token_t, lifetime_e, s_lextype const&);                // 0x10a05d90

// Token::tmpValueme (0x10a9c8b8) and the token life stack
extern s_lextype tmpValueme;                         // 0x10a9c8b8
extern LifetimeStack tokenLife;                      // 0x10a9c8b0

// Symbol/Id factories the critical-section symbol needs (inlined from symbols.obj)
extern unsigned int sizeOfSymbol;                    // 0x10a8a418

// ---------------------------------------------------------------------------------------------------- helpers
// The omp lowering builds trees by hand all over: allocate a node on the current tree heap, fill in a constant, chain
// call arguments (a ring through +0xc), and emit a __vcomp_* call.
static __forceinline s_tree* AllocTree()
{
    return (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
}

// an int-typed constant node (what BuildCint makes, inlined)
static __forceinline s_tree* MakeIntConst(long v)
{
    s_tree* t = AllocTree();
    t->m_kind = 3;
    t->m_op = 0x21;
    t->m_type = g_typeInt;
    t->m_lo = v;
    t->m_hi = 0;
    t->m_flags5 ^= (ValueSize(v) * 2 ^ t->m_flags5) & 0xe;
    return t;
}

// op 0xf9 argument node linked in front of `next`
static s_tree* MakeArg(s_tree* expr, Type_t const* type, s_tree* next)
{
    s_tree* a = AllocTree();
    a->m_kind = 2;
    a->m_op = 0xf9;
    a->m_left = expr;
    a->m_type = type;
    a->m_next = next;
    if (!next) {
        a->m_ring = a;
    } else {
        a->m_ring = next->m_ring;
        next->m_ring = a;
    }
    return a;
}

// the same, but nothing is made for a null expression
static s_tree* MakeArgIf(s_tree* expr, Type_t const* type, s_tree* next)
{
    if (!expr)
        return next;
    return MakeArg(expr, type, next);
}

// op 0xfe call of runtime function `id` (as an int constant) with an argument list
static s_tree* MakeCall(int id, Type_t const* resultType, s_tree* args)
{
    s_tree* fn = MakeIntConst(id);
    s_tree* call = AllocTree();
    call->m_kind = 2;
    call->m_op = 0xfe;
    call->m_left = fn;
    call->m_right = args;
    call->m_type = resultType;
    return call;
}

// the call as a statement, from the parser: walks it through the tree lowering unless errors were seen
static void EmitCallStmt(s_tree* call)
{
    bool noErrors = Nerrors == 0;
    unsigned char savedFlag = currentTreeWalker.m_f8;
    s_tree* savedTree = currentTreeWalker.m_tree;
    currentTreeWalker.m_f8 = 0;
    currentTreeWalker.m_tree = call;
    if (noErrors) {
        op_pragma((PRAGMA_TYPE)1);
        call->m_flags5 |= 0x20;
        ttoil_1(call);
        op_toil((OPTYPE)0x4b, 0);
        currentTreeWalker.m_tree = savedTree;
        currentTreeWalker.m_f8 = savedFlag;
    }
}

// dictionary helpers (the specializations' bodies)
static __forceinline bool SingleUnderscoreToken(e_token_t key)
{
    TokenBoolImpl_t* d = DictionaryOfSingleUnderscoreTokens;
    for (TokenBoolBucket_t* b = d->m_buckets[DICT_HASH(key) % d->m_nBuckets]; b; b = b->m_next)
        if (b->m_key == key)
            return b->m_value;
    return false;
}
static __forceinline OmpPrivatizedSyms_t::Value* OmpDictFind(OmpDict* dict, Symbol_t* key)
{
    for (OmpValueBucket_t* b = dict->m_buckets[DICT_HASH(key) % dict->m_nBuckets]; b; b = b->m_next)
        if (b->m_key == key)
            return b->m_value;
    return 0;
}
static __forceinline OmpDict* NewOmpDict()
{
    OmpDict* d = (OmpDict*)::operator new(sizeof(OmpDict_t), LIFE_2);
    if (d) {
        d->m_nBuckets = 31;
        d->m_life = LIFE_2;
        d->m_buckets = (OmpValueBucket_t**)::operator new(32 * sizeof(void*), LIFE_2);
    }
    return d;
}

// a map in-order step (the inlined iterator ++)
typedef OmpVarMap_t::const_iterator OmpVarIter_t;

// the label-level fixup the Leave functions inline: every label declared inside the block leaves one level
static void LeaveLabelLevels()
{
    for (Symbol_t* s = Label_ptr; s; s = (Symbol_t*)((char*)s->m_labLink - 8)) {
        if (iStructuredBlockLevel <= s->m_labLevel)
            s->m_labLevel--;
        if (!s->m_labLink)
            break;
    }
}

// a block pushed on the structured-block stack (the checks that a nested directive is legal are in the callers)
static __forceinline void EnterOmpBlock(int kind, char const* name, unsigned long flags)
{
    OmpBlock& b = OmpBlockStack[iStructuredBlockLevel];
    b.m_kind = kind;
    b.m_name = name;
    b.m_flags = flags;
}

// nesting rule: a work-sharing directive directly inside another is an error unless the parent is a parallel region
static __forceinline void CheckNestedOmp(OmpDirectiveData_t* d)
{
    int lvl = iStructuredBlockLevel;
    if (lvl > 0 && OmpBlockStack[lvl - 1].m_kind != T_OMP_PARALLEL)
        error_with_forced_pos(d->m_pos, ERR(0xbda), d->m_name, OmpBlockStack[lvl - 1].m_name);
}

static __forceinline char const* TokenText(Token const* t);
static void SkipToCloseParen();
static void ParseVarList(OmpDirectiveData_t* d, int kind);
static void InjectStream(TokenStream* s);
static bool CheckLoopInvariant(s_tree* t, Symbol_t* sym);
static void CheckDefaultNoneTreeWalk(s_tree* t);
static bool CheckVarForClause(Symbol_t* sym, unsigned long kind, bool fLoopVar);
static s_tree* FindLoopStep(s_tree* node, Symbol_t* var);
static void EmitFirstprivate(OmpDirectiveData_t* d);
static void EmitReductions(OmpDirectiveData_t* d);
static void EmitLastprivate(OmpDirectiveData_t* d, bool fBlock);
static void EmitCopyin(OmpDirectiveData_t* d);
static void EmitCopyprivate(OmpDirectiveData_t* d);
static void CopyprivateOne(Symbol_t* sym);
static void LastprivateOne(Symbol_t* sym);
static void CopyinOne(Symbol_t* sym);
static void ReductionPair(Symbol_t* sym, unsigned long clause);
static void FirstprivateOne(Symbol_t* sym);
static void CheckThreadprivateSym(Symbol_t* sym);
static void ApplyPrivates(OmpDirectiveData_t* d);
static Token const* ParseCriticalDirective(OmpDirectiveData_t* d, char const* dirName);
static Token const* ParseVarListDirective(char const* dirName, OmpDirectiveData_t* d, int dirToken);
static int ClassifyOmpToken(Token const* tok, bool wantClause, unsigned long* pBits, unsigned long* pClause,
                            int* pDirToken);
static void ParseDefaultClause(OmpDirectiveData_t* d, char const* dirName, char const* clauseName);
static void ParseScheduleClause(OmpDirectiveData_t* d, char const* dirName, char const* clauseName);
static TokenStream* ParseParenExpr();
static void ParseReductionClause(OmpDirectiveData_t* d, char const* dirName);
static Symbol_t* MakePrivateCopy(Symbol_t* sym);

// the directive table (10a752b8, 12 bytes each) and clause table (10a75348, 16 bytes each)
struct OmpDirectiveInfo {
    char const* m_name;
    unsigned long m_bits;                            // id bits: 1 parallel, 2 for, 4 parallel for, 8 sections, 0x10 parallel
                                                     // sections, 0x20 single, 0x40 critical, 0x80 flush, 0x100
                                                     // threadprivate, 0x200 barrier, 0x400 master, 0x800 ordered,
                                                     // 0x1000 atomic, 0x2000 section
    int m_token;                                     // hard token for the directive
};
struct OmpClauseInfo {
    char const* m_name;
    unsigned long m_index;
    bool m_hasArgs;                                  // +0x08 takes ( ... )
    unsigned char m_pad9[3];
    unsigned long m_allowedOn;                       // +0x0c directive bits that accept the clause
};
static OmpDirectiveInfo OmpDirectives[12] = {        // 0x10a752b8
    { "atomic", 0x1000, T_OMP_ATOMIC }, { "barrier", 0x200, T_OMP_BARRIER }, { "critical", 0x40, T_OMP_CRITICAL },
    { "flush", 0x80, T_OMP_FLUSH }, { "for", 0x2, T_OMP_FOR }, { "master", 0x400, T_OMP_MASTER },
    { "ordered", 0x800, T_OMP_ORDERED }, { "parallel", 0x1, T_OMP_PARALLEL }, { "section", 0x2000, T_OMP_SECTION },
    { "sections", 0x8, T_OMP_SECTIONS }, { "single", 0x20, T_OMP_SINGLE },
    { "threadprivate", 0x100, T_OMP_THREADPRIVATE }
};
static OmpClauseInfo OmpClauses[13] = {              // 0x10a75348
    { "copyin", 0, true, {0}, 0x15 }, { "copyprivate", 1, true, {0}, 0x20 }, { "default", 2, true, {0}, 0x15 },
    { "firstprivate", 3, true, {0}, 0x3f }, { "if", 4, true, {0}, 0x15 }, { "lastprivate", 5, true, {0}, 0x1e },
    { "nowait", 6, false, {0}, 0x2a }, { "num_threads", 7, true, {0}, 0x15 }, { "ordered", 8, false, {0}, 6 },
    { "private", 9, true, {0}, 0x3f }, { "reduction", 10, true, {0}, 0x1f }, { "schedule", 11, true, {0}, 6 },
    { "shared", 12, true, {0}, 0x15 }
};

// ---------------------------------------------------------------------------------------------------- the functions
// @ 0x10a5c860
// Look the token up as an omp directive name, then as a clause name (the order depends on wantClause: after the
// directive's own name only clauses are expected). Returns 0: directive (bits and hard token filled in), 1: clause
// (index filled in), 2: neither.
static int ClassifyOmpToken(Token const* tok, bool wantClause, unsigned long* pBits, unsigned long* pClause,
                            int* pDirToken)
{
    switch (tok->m_kind) {
    case T_FOR:
        *pDirToken = T_OMP_FOR;
        *pBits = 2;
        return 0;
    case T_IDENT: {
        char const* text = tok->m_id->m_name;
        for (int pass = 0; pass < 2; pass++) {
            if (!wantClause) {
                for (unsigned i = 0; i < 12; i++) {
                    if (strcmp(text, OmpDirectives[i].m_name) == 0) {
                        *pBits = OmpDirectives[i].m_bits;
                        *pDirToken = OmpDirectives[i].m_token;
                        return 0;
                    }
                }
            } else {
                for (unsigned i = 0; i < 13; i++) {
                    if (strcmp(text, OmpClauses[i].m_name) == 0) {
                        *pClause = i;
                        return 1;
                    }
                }
            }
            wantClause = !wantClause;
        }
        return 2;
    }
    case T_IF:
        *pClause = 4;
        return 1;
    case T_DEFAULT:
        *pClause = 2;
        return 1;
    case T_PRIVATE:
        *pClause = 9;
        return 1;
    }
    return 2;
}

// @ 0x10a5c9f0
Token const* __fastcall ParsePragmaOmp()
{
    OmpDirectiveData_t* d = 0;
    Token const* tok = tokenInputStack.getToken();
    char const* dirName = tok->m_kind == T_IDENT ? tok->m_id->m_name : Tokstrings_text[tok->m_kind];
    unsigned long bits;
    unsigned long clause;
    int dirToken;
    if (ClassifyOmpToken(tok, false, &bits, &clause, &dirToken) != 0) {
        error(ERR(0xbb9), dirName);
        while (tok->m_kind != T_EOD)
            tok = tokenInputStack.getToken();
        tokenInputStack.unget(tok);
        return 0;
    }
    if (bits & 0xfff) {
        d = (OmpDirectiveData_t*)HeapManager::ActiveHeaps[tokenLife.m_cur].AllocEven(0x40);
        if (d)
            memset(d, 0, 0x40);
    }
    if (bits == 1) {
        // "parallel": a following for or sections makes it a combined directive
        tok = tokenInputStack.getToken();
        unsigned long nbits;
        unsigned long nclause;
        int ntoken;
        if (ClassifyOmpToken(tok, true, &nbits, &nclause, &ntoken) == 0) {
            if (nbits == 2) {
                d->m_flags |= 0x1000;
                dirName = "parallel for";
                bits = 4;
                goto combined;
            }
            if (nbits == 8) {
                d->m_flags |= 0x1000;
                dirName = "parallel sections";
                bits = 0x10;
                goto combined;
            }
        }
        tokenInputStack.unget(tok);
    }
combined:
    if (d) {
        d->m_name = dirName;
        d->m_pos = tokenInputStack.m_pos;
    }
    if (bits == 0x40)
        return ParseCriticalDirective(d, dirName);
    if (bits == 0x80 || bits == 0x100)
        return ParseVarListDirective(dirName, d, dirToken);

    bool first = true;
    Token const* cur;
    for (;;) {
        Token const* t = tokenInputStack.getToken();
        cur = t;
        if (!first && t->m_kind == T_COMMA) {
            cur = tokenInputStack.getToken();
            if (cur->m_kind == T_EOD) {
                tokenInputStack.unget(cur);
                cur = t;
            }
        }
        int kind = cur->m_kind;
        if (kind == T_EOD)
            break;
        int cls = ClassifyOmpToken(cur, true, &bits, &clause, &dirToken);
        if (cls == 0) {                                // a directive name where a clause belongs
            char const* text = TokenText(cur);
            if (first) {
                error(ERR(0xbba), dirName);
                FlushToEndOfDirectiveToken(cur);
                return 0;
            }
            error(ERR(0xbbb), text);
            FlushToEndOfDirectiveToken(cur);
            return 0;
        }
        if (cls == 1) {
            char const* text = kind == T_IDENT ? cur->m_id->m_name : Tokstrings_text[kind];
            OmpClauseInfo& ci = OmpClauses[clause];
            if (!(ci.m_allowedOn & bits)) {
                error(ERR(0xbbc), text, dirName);
                FlushToEndOfDirectiveToken(cur);
                first = false;
            } else {
                Token const* n = tokenInputStack.getToken();
                if (n->m_kind == T_LPAREN) {
                    if (!ci.m_hasArgs) {
                        error(ERR(0xbbf), text, dirName);
                        FlushToEndOfDirectiveToken(n);
                        first = false;
                    } else {
                        Token const* p = tokenInputStack.peekToken();
                        if (p->m_kind == T_RPAREN) {
                            tokenInputStack.getToken();
                            error(ERR(0xbcd), text, dirName);
                            first = false;
                        } else if (p->m_kind == T_EOD) {
                            error(ERR(0xbc0), text, dirName);
                            return 0;
                        } else {
                            switch (clause) {          // the clause parsers (a jump table in the original)
                            case 4:                                                // if
                                if (d->m_if) {
                                    error(ERR(0xbc5), text, dirName);
                                    SkipToCloseParen();
                                } else {
                                    d->m_if = ParseParenExpr();
                                }
                                break;
                            case 7:                                                // num_threads
                                if (d->m_numThreads) {
                                    error(ERR(0xbc5), text, dirName);
                                    SkipToCloseParen();
                                } else {
                                    d->m_numThreads = ParseParenExpr();
                                }
                                break;
                            case 2:  ParseDefaultClause(d, dirName, text); break;
                            case 11: ParseScheduleClause(d, dirName, text); break;
                            case 12: ParseVarList(d, 1); break;                    // shared
                            case 9:  ParseVarList(d, 2); break;                    // private
                            case 3:  ParseVarList(d, 4); break;                    // firstprivate
                            case 5:  ParseVarList(d, 8); break;                    // lastprivate
                            case 1:  ParseVarList(d, 0x40); break;                 // copyprivate
                            case 0:  ParseVarList(d, 0x20); break;                 // copyin
                            case 10: ParseReductionClause(d, dirName); break;      // reduction
                            }
                            cur = tokenInputStack.getToken();                       // the closing ')'
                            if (cur->m_kind == T_EOD) {
                                error(ERR(0xbc0), text, dirName);
                                tokenInputStack.unget(cur);
                                return 0;
                            }
                            first = false;
                        }
                    }
                } else if (ci.m_hasArgs) {
                    error(ERR(0xbbe), text, dirName);
                    FlushToEndOfDirectiveToken(n);
                    first = false;
                } else {
                    tokenInputStack.unget(n);
                    unsigned long bit = clause == 6 ? 0x1000 : 0x2000;      // nowait / ordered
                    if (d->m_flags & bit)
                        error(ERR(0xbc5), text, dirName);
                    d->m_flags |= bit;
                    first = false;
                }
            }
        } else if (cls == 2) {
            char const* text = kind == T_IDENT ? cur->m_id->m_name : Tokstrings_text[kind];
            error(ERR(0xbbd), text, dirName);
            FlushToEndOfDirectiveToken(cur);
            first = false;
        } else {
            first = false;
        }
    }
    tokenInputStack.unget(cur);
    // a combined directive splits into the parallel half (in the new data) and the work-sharing half
    if (bits & 0x14) {
        OmpDirectiveData_t* par = (OmpDirectiveData_t*)::operator new(0x40, tokenLife.m_cur);
        if (par)
            memset(par, 0, 0x40);
        par->m_flags |= d->m_flags & 0xdffff83f;
        d->m_flags &= 0x200007c0;
        par->m_name = d->m_name;
        par->m_pos = d->m_pos;
        par->m_varStream = d->m_varStream;
        d->m_varStream = 0;
        tmpValueme.dw[0] = (unsigned long)par;
        d->m_parallelTok = AllocToken((e_token_t)((bits != 4) + 0x95), tokenLife.m_cur, tmpValueme);
    }
    if (bits & 0xfff) {
        tmpValueme.dw[0] = (unsigned long)d;
        return AllocToken((e_token_t)dirToken, tokenLife.m_cur, tmpValueme);
    }
    return HardToken[dirToken];
}

// @ 0x10a5d000
static __forceinline char const* TokenText(Token const* t)
{
    return t->m_kind == T_IDENT ? t->m_id->m_name : Tokstrings_text[t->m_kind];
}

// @ 0x10a5d020
// default(shared | none)
static void ParseDefaultClause(OmpDirectiveData_t* d, char const* dirName, char const* clauseName)
{
    if (d->m_flags & 0x20000000) {
        error(ERR(0xbc5), clauseName, dirName);
        SkipToCloseParen();
        return;
    }
    Token const* tok = tokenInputStack.getToken();
    bool none = false;
    if (tok->m_kind == T_IDENT) {
        char const* text = tok->m_id->m_name;
        if (strcmp(text, "shared") != 0) {
            if (strcmp(text, "none") != 0)
                goto bad;
            none = true;
        }
        Token const* p = tokenInputStack.peekToken();
        if (p->m_kind != T_RPAREN && p->m_kind != T_EOD) {
            error(ERR(0xbcf), TokenText(p), clauseName);
            SkipToCloseParen();
            return;
        }
        d->m_flags |= 0x20000000;
        d->m_defaultNone = none;
        return;
    }
bad:
    error(ERR(0xbe9), tok->m_kind == T_IDENT ? tok->m_id->m_name : Tokstrings_text[tok->m_kind]);
    SkipToCloseParen();
}

// @ 0x10a5d120
// schedule(kind[, chunk])
static void ParseScheduleClause(OmpDirectiveData_t* d, char const* dirName, char const* clauseName)
{
    if (d->m_flags & 0xf) {
        error(ERR(0xbc5), clauseName, dirName);
        SkipToCloseParen();
        return;
    }
    Token const* tok = tokenInputStack.getToken();
    unsigned long kind;
    if (tok->m_kind == T_STATIC) {
        kind = 1;
    } else {
        if (tok->m_kind != T_IDENT) {
            error(ERR(0xbce), clauseName, Tokstrings_text[tok->m_kind], dirName);
            SkipToCloseParen();
            return;
        }
        char const* text = tok->m_id->m_name;
        if (strcmp(text, "dynamic") == 0) {
            kind = 2;
        } else if (strcmp(text, "guided") == 0) {
            kind = 3;
        } else if (strcmp(text, "runtime") == 0) {
            kind = 4;
        } else {
            error(ERR(0xbce), clauseName, text, dirName);
            SkipToCloseParen();
            return;
        }
    }
    d->m_flags |= kind;
    Token const* p = tokenInputStack.peekToken();
    if (p->m_kind != T_RPAREN && p->m_kind != T_EOD) {
        if (p->m_kind != T_COMMA) {
            error(ERR(0xbcf), TokenText(p), clauseName);
            SkipToCloseParen();
            return;
        }
        if (kind == 4) {                               // runtime takes no chunk size
            error(ERR(0xbd0));
            SkipToCloseParen();
            return;
        }
        tokenInputStack.getToken();
        p = tokenInputStack.peekToken();
        if (p->m_kind == T_RPAREN) {
            error(ERR(0xbcd), clauseName, dirName);
            return;
        }
        d->m_chunk = ParseParenExpr();
    }
}

// @ 0x10a5d290
// Capture the tokens up to the closing ')' into a stream of their own: returns it, or 0 when the clause did not end
// in ')'.
static TokenStream* ParseParenExpr()
{
    tokenOutputStack.newTOS(tokenLife.m_cur, true);
    StreamNode* node = tokenOutputStack.m_top;
    TokenStream* s = node->m_stream;
    Token const* end = s->captureTokenStream((StopTokens)0, 8);
    s->put((Token const*)g_endToken);
    TokenStream* result = 0;
    StreamNode* top = tokenOutputStack.m_top;
    if (top) {
        result = tokenOutputStack.popStream();
    }
    return end->m_kind == T_RPAREN ? result : 0;
}

// @ 0x10a5d390
// reduction(op : list)
static void ParseReductionClause(OmpDirectiveData_t* d, char const* dirName)
{
    Token const* tok = tokenInputStack.getToken();
    int op;
    switch (tok->m_kind) {
    case 0xc:  op = 0x8010; break;                     // &
    case 0xd:  op = 0x40010; break;                    // &&
    case 0x16: op = 0x2010; break;                     // +
    case 0x17: op = 0x4010; break;                     // *
    case 0x18: op = 0x10010; break;                    // |
    case 0x19: op = 0x80010; break;                    // ||
    case 0x1a: op = 0x1010; break;                     // -
    case 0x1d: op = 0x20010; break;                    // ^
    default:
        error(ERR(0xbdc), TokenText(tok));
        SkipToCloseParen();
        return;
    }
    tok = tokenInputStack.getToken();
    if (tok->m_kind == 0xf) {                          // ':'
        Token const* p = tokenInputStack.peekToken();
        if (p->m_kind == T_RPAREN) {
            error(ERR(0xbcd), "reduction", dirName);
            return;
        }
        ParseVarList(d, op);
        return;
    }
    error(ERR(0xbcf), TokenText(tok), "reduction");
    tokenInputStack.unget(tok);
    SkipToCloseParen();
}

// @ 0x10a5d4e0
// Capture a variable list into the directive's stream, headed by a constant token that says which clause it is.
static void ParseVarList(OmpDirectiveData_t* d, int kind)
{
    TokenStream* s = d->m_varStream;
    if (!s) {
        tokenOutputStack.newTOS(tokenLife.m_cur, true);
        s = tokenOutputStack.popStream();
        d->m_varStream = s;
    }
    tmpValueme.dw[0] = (unsigned long)g_typeInt;
    tmpValueme.dw[2] = kind;
    tmpValueme.dw[3] = kind >> 31;
    Token* t = (Token*)::operator new(sizeof(Token), tokenLife.m_cur);
    t->m_kind = T_NUMBER;
    t->m_ptr = (void*)tmpValueme.dw[0];
    *(unsigned long*)&t->m_pos = tmpValueme.dw[1];
    t->m_val10 = tmpValueme.dw[2];
    t->m_val14 = tmpValueme.dw[3];
    s->put(t);
    s->captureTokenStream((StopTokens)0, 8);
    s->put((Token const*)g_endToken);
}

// @ 0x10a5d620
// Skip to the matching ')' of a clause that failed to parse.
static void SkipToCloseParen()
{
    int depth = 1;
    Token const* t;
    do {
        t = tokenInputStack.getToken();
        if (t->m_kind == T_LPAREN)
            depth++;
        else if (t->m_kind == T_RPAREN)
            depth--;
        else if (t->m_kind == T_EOD)
            break;
    } while (depth != 0);
    tokenInputStack.unget(t);
}

// @ 0x10a5d670
// Make a stream the input: terminate it once, then stack it.
static void InjectStream(TokenStream* s)
{
    if (!s) {
        tokenOutputStack.newTOS(tokenLife.m_cur, true);
        s = tokenOutputStack.popStream();
    }
    if (!(s->m_flags & 2)) {
        s->m_flags |= 2;
        s->put((Token const*)g_endToken);
    }
    tokenInputStack.pushStream(s, LIFE_2, (PushMode)1, 0, s->m_posA);
}

// @ 0x10a5d7b0
void __fastcall OmpLeaveStructuredBlock(e_token_t kind)
{
    LeaveLabelLevels();
    iStructuredBlockLevel--;
    if (kind == T_OMP_PARALLEL)
        iParallelRegionLevel--;
    InternalLeaveBlock();
}

// @ 0x10a5d800
s_tree* __fastcall OmpBoolArgExpr(s_tree* expr, char const* clause)
{
    if (!expr || (expr->m_kind & 8))
        return 0;
    if (GetTypeForIntegralPromotion(expr->m_type))
        expr = Convert((e_token_t)0, 0, (s_tree*)0x20, 0);      // promote
    unsigned short f = expr->m_type->m_flags;
    unsigned short c = f & 0x10f;
    if (c != 0x103 && c != 0x102 && c != 0x106 && !(f & 0x230)) {
        error(ERR(0xbd3), "if");
        return 0;
    }
    if ((f & 0x10) && expr->m_type->getSizeofBasicType() < 5)
        return expr;
    // compare with zero
    s_tree* zero = AllocTree();
    zero->m_kind = 3;
    zero->m_op = 0x21;
    zero->m_type = g_typeInt;
    zero->m_lo = 0;
    zero->m_hi = 0;
    unsigned char sz = ValueSize(0);
    zero->m_flags5 ^= (sz * 2 ^ zero->m_flags5) & 0xe;
    zero->m_kind = 0x83;
    return InternalBinaryTree((e_token_t)0xe0, expr, zero);
}

// @ 0x10a5d8e0
s_tree* __fastcall OmpIntArgExpr(s_tree* expr, char const* clause)
{
    if (expr && !(expr->m_kind & 8)) {
        bool isSchedule = strcmp(clause, "schedule") == 0;
        Type_t const* t = expr->m_type;
        if (t->m_flags & 0x210) {
            if (!isSchedule && t != g_typeInt && !TypesAreEqualFullCheck(t, g_typeInt))
                expr = Convert((e_token_t)0, 0, (s_tree*)0xf9, 0);
            if ((expr->m_kind & 7) == 3 && expr->m_hi < 1 && (expr->m_hi < 0 || expr->m_lo == 0)) {
                error(ERR(0xbd2));
                return 0;
            }
            return expr;
        }
        error(ERR(0xbd1));
    }
    return 0;
}

// @ 0x10a5d990
Symbol_t* __fastcall OmpCheckIdent(Id_t* id)
{
    SymbolTableManager_t* tab = CurSymTab;
    unsigned char level = tab->m_level;
    Symbol_t* sym;
    for (;;) {
        Symbol_t** found = tab->m_scope[level]->Find(id);
        if (found) {
            sym = *found;
            break;
        }
        bool more = level != 0;
        sym = 0;
        level--;
        if (!more)
            break;
    }
    if (!sym) {
        error(ERR(0x811));
        return 0;
    }
    if ((sym->m_kind & 0x1f) != 10 && (sym->m_kind & 0x1f) != 0xb) {
        error(ERR(0xbd4), sym);
        sym = 0;
    }
    return sym;
}

// @ 0x10a5da00
// Merge the clause variable lists into one map symbol -> clause bits (diagnosing a variable named in clauses that
// may not be combined), then split off the lastprivate/firstprivate part that belongs to the "parallel" half of a
// combined directive.
void __fastcall OmpCheckDataSharingArgLists(OmpDirectiveData_t* d, OmpClauseVarLists_t* lists, bool fIsLoop)
{
    if (!lists)
        return;
    OmpVarMap_t* vars = new (LIFE_2) OmpVarMap_t;
    for (OmpClauseVarLists_t::iterator li = lists->begin(); li != lists->end(); ++li) {
        unsigned long kind = (*li)->m_kind;
        for (std::list<Symbol_t*, stl::STLAlloc_t<Symbol_t*, 3> >::iterator si = (*li)->m_syms->begin();
             si != (*li)->m_syms->end(); ++si) {
            Symbol_t* sym = *si;
            OmpVarMap_t::iterator it = vars->lower_bound(sym);
            if (it == vars->end() || sym < it->first) {
                (*vars)[sym] = (int)kind;
            } else {
                int old = it->second;
                if (kind == 4) {
                    if (old == 8) {
                        it->second |= kind;
                        continue;
                    }
                } else if (kind == 8) {
                    if (old == 4) {
                        it->second |= kind;
                        continue;
                    }
                } else if (kind == 0x80) {
                    continue;
                }
                if (old >= 0) {
                    error(ERR(0xbd5), sym);
                    it->second |= 0x80000000;
                }
            }
        }
    }
    OmpVarMap_t* parVars = 0;
    bool splitParallel = d->m_parallelTok != 0;
    unsigned long forBits = 0;
    unsigned long parBits = 0;
    for (OmpVarMap_t::iterator it = vars->begin(); it != vars->end();) {
        unsigned long kind = (unsigned long)it->second;
        if ((long)kind < 0) {
            it = vars->erase(it);
        } else if (!CheckVarForClause(it->first, kind, fIsLoop)) {
            it = vars->erase(it);
        } else if (splitParallel && (kind & 8)) {
            if (!parVars)
                parVars = new (LIFE_2) OmpVarMap_t;
            (*parVars)[it->first] = it->second;
            it = vars->erase(it);
            parBits |= kind;
        } else {
            ++it;
            forBits |= kind;
        }
    }
    unsigned long add = 0;
    unsigned long addPar = 0;
    if (forBits & 4)
        add = 0x200;
    if (forBits & 8)
        add |= 0x800;
    if (forBits & 0x40) {
        add |= 0x40000000;
        if (d->m_flags & 0x1000)
            error(ERR(0xbe2), g_str10a8c580);
    }
    if (forBits & 0x20)
        add |= 0x100;
    if (forBits & 0x10)
        add |= 0x400;
    if (parVars) {
        if (parBits & 4)
            addPar = 0x200;
        if (parBits & 8)
            addPar |= 0x800;
        if (parBits & 0x10)
            addPar |= 0x400;
    }
    d->m_flags |= add;
    d->m_vars = vars;
    if (parVars) {
        OmpDirectiveData_t* par = (OmpDirectiveData_t*)d->m_parallelTok->m_ptr;
        par->m_flags |= addPar;
        par->m_vars = parVars;
    }
}

// @ 0x10a5dd30
// May this variable appear in clause `kind`? (the diagnostics 0xbd6-0xbf3)
static bool CheckVarForClause(Symbol_t* sym, unsigned long kind, bool fLoopVar)
{
    Type_t const* type = sym->m_type;
    Type_t const* base = type;
    unsigned long k = kind & 0xfff;
    if ((type->m_flags & 0x10f) == 0x103)
        base = type->m_elem->getFirstNonArrayType();
    unsigned short bf = base->m_flags;
    ClassInfo* cls = (bf & 0x400) ? base->m_cls : 0;
    // class types must have the member functions the clause needs (a jump table on the clause in the original)
    if ((bf & 0x100) && (bf & 0x10f) == 0x100 && !(kind & 1)) {
        error(ERR(0xbd6));
        return false;
    }
    if (k == 0x10) {
        if (!(type->m_flags & 0x230)) {
            error(ERR(0xbd7));
            return false;
        }
        if (!(type->m_flags & 0x210) && (kind & 0x38000))
            error(ERR(0xbe0));
        if ((type->m_flags & 0x20) && g_FenvAccess)
            warning(4, (WarningNumber)0x3aa);
    }
    if (cls && !(cls->m_fComplete & 1)) {
        error(ERR(0xbd8));
        return false;
    }
    if (kind & 0x1a) {
        Type_t const* t = type;
        if ((t->m_flags & 0x10f) == 0x103)
            t = t->m_elem->getFirstNonArrayType();
        if (t->m_unk02 & 0x20) {
            error(ERR(0xbd9));
            return false;
        }
    }
    if (!fLoopVar) {
        if ((kind & 0x1c) && privateSyms.IsPrivate(sym)) {
            error(ERR(0xbdd));
            return false;
        }
        if (k == 2 && privateSyms.IsParallelReduction(sym)) {
            error(ERR(0xbde));
            return false;
        }
    }
    if (!fLoopVar && k != 2 && k != 0x40 && k != 0x20) {
        // fall to the threadprivate test below
    }
    if (k == 0x40 && !fLoopVar ? true : false) {
        if (!privateSyms.IsPrivate(sym) && !(sym->m_flags20 & 0x8000)) {
            error(ERR(0xbe1));
            return false;
        }
    } else if (k == 0x20 && !fLoopVar) {
        if (!(sym->m_flags20 & 0x8000)) {
            error(ERR(0xbf2));
            return false;
        }
    } else if (!(sym->m_flags20 & 0x8000) == false && k != 0x40 && k != 0x20) {
        error(ERR(0xbf3));
        return false;
    }
    if (blkDefaultNoneScope && (kind & 0x1c))
        privateSyms.CheckAvailable(sym);
    bool priv = (sym->m_kind & 0x1f) == 10 ? ((sym->m_f26 >> 3) & 1) : ((sym->m_f24 >> 1) & 1);
    if (priv) {
        OmpPrivatizedSyms_t::Value* v = 0;
        (void)v;
    }
    return true;
}

// @ 0x10a5e1c0
void __fastcall OmpParallelInjectStreams(OmpDirectiveData_t* d)
{
    TokenStream* vs = d->m_varStream;
    if (vs)
        vs->put((Token const*)g_endToken);
    InjectStream(vs);
    InjectStream(d->m_numThreads);
    InjectStream(d->m_if);
}

// @ 0x10a5e1f0
void __fastcall OmpEmitParallel(OmpDirectiveData_t* d, s_tree* ifExpr, s_tree* numThreads)
{
    unsigned long flags = d->m_flags;
    if (d->m_parallelTok)
        tokenInputStack.unget(d->m_parallelTok);
    if (!ifExpr)
        ifExpr = MakeIntConst(1);
    else
        flags |= 0x80;
    if (!numThreads) {
        numThreads = AllocTree();
        numThreads->m_kind = 3;
        numThreads->m_op = 0x21;
        numThreads->m_type = g_typeInt;
        numThreads->m_lo = 0;
        numThreads->m_hi = 0;
        numThreads->m_flags5 ^= (ValueSize(0) * 2 ^ numThreads->m_flags5) & 0xe;
        numThreads->m_kind = 0x83;
    } else {
        flags |= 0x40;
    }
    op_pragma((PRAGMA_TYPE)1);
    s_tree* args = MakeArgIf(ifExpr, ifExpr ? ifExpr->m_type : 0, 0);
    args = MakeArg(numThreads, numThreads->m_type, args);
    s_tree* fl = BuildCintNoTTZero((long)flags);
    if (flags == 0)
        fl->m_kind |= 0x80;
    args = MakeArgIf(fl, fl ? fl->m_type : 0, args);
    s_tree* call = MakeCall(0x5fd, gTypeVoid, args);
    EmitCallStmt(call);
    InternalEnterBlock();
    EmitCopyin(d);
    privateSyms.Push(T_OMP_PARALLEL);
    if (d->m_defaultNone)
        blkDefaultNoneScope = BlockScope;
    ApplyPrivates(d);
    iParallelRegionLevel++;
    EnterOmpBlock(T_OMP_PARALLEL, d->m_name, d->m_flags);
    iStructuredBlockLevel++;
    InternalEnterBlock();
}

// @ 0x10a5e530
s_tree* __fastcall OmpForCheckInit(OmpDirectiveData_t* d, s_tree* init)
{
    d->m_loopVar = 0;
    d->m_privVar = 0;
    d->m_aux = 0;
    s_tree* t = init;
    for (;;) {
        if (!t) {
            error(ERR(0xbc7));
            return 0;
        }
        if (t->m_op != 0x10 || t->m_right->m_op != 0x118)         // a comma expression: look at its left part
            break;
        t = t->m_left;
    }
    if (t->m_op == 0xe && t->m_left->m_op == 2) {                  // var = expr
        Symbol_t* var = t->m_left->m_sym;
        Type_t const* vt = var->m_type;
        if (!(vt->m_flags & 0x10) || (~(vt->m_flags >> 14) & 1) == 0) {
            error(ERR(0xbc8), var);
            return 0;
        }
        if (privateSyms.IsParallelReduction(var)) {
            error(ERR(0xbdf), var);
            return 0;
        }
        Type_t const* promoted = GetTypeForIntegralPromotion(var->m_type);
        Symbol_t* copy = CreateInternalVariable((e_bclass)0, promoted ? promoted : 0, false);
        if (promoted) {
            t->m_type = promoted;
            t->m_right = PerformIntegralPromotion(t->m_right);
        }
        t->m_left->m_sym = copy;
        if (CheckLoopInvariant(init, var)) {
            bool none = blkDefaultNoneScope != 0;
            d->m_loopVar = var;
            d->m_privVar = copy;
            if (none) {
                privateSyms.Privatize(var, 0x14);
                CheckDefaultNoneTreeWalk(t->m_right);
            }
            return init;
        }
    }
    error(ERR(0xbc7));
    return 0;
}

// @ 0x10a5e6a0
s_tree* __fastcall OmpForCheckCondition(OmpDirectiveData_t* d, s_tree* cond)
{
    if (cond && Tokstrings_token[cond->m_op] == (e_token_t)0x32) {  // a relational operator
        s_tree* l = cond->m_left;
        if (l->m_op == 0x20) {
            while (l->m_type->m_flags & 0x10) {
                unsigned long a = l->m_left->m_type->getSizeofBasicType();
                unsigned long b = l->m_type->getSizeofBasicType();
                if (b < a)
                    break;
                l = l->m_left;
                if (l->m_op != 0x20)
                    break;
            }
        }
        if (l->m_op == 0xac && l->m_left->m_op == 2) {
            Symbol_t* var = d->m_loopVar;
            if (!var)
                return 0;
            Symbol_t* condVar = l->m_left->m_sym;
            s_tree* bound = cond->m_next;
            if (condVar == var) {
                if (CheckLoopInvariant(bound, var)) {
                    // the relational operators share the tail of the original (a jump table on the operator)
                    return cond;
                }
            } else {
                s_tree* b = bound;
                while (b->m_op == 0x20)
                    b = b->m_left;
                if (b->m_op != 0xac || b->m_left->m_op != 2 || b->m_left->m_sym != var) {
                    error(ERR(0xbca), condVar, var);
                    return 0;
                }
            }
        }
    }
    error(ERR(0xbc9));
    return 0;
}

// @ 0x10a5e820
// The for statement's three parts have been parsed: check the increment expression and build the hidden loop
// (__vcomp_for_static_init and friends with the bounds in internal variables).
void __fastcall OmpForLoopStart(OmpDirectiveData_t* d, s_tree* init, s_tree* cond, s_tree* incr)
{
    if (incr) {
        Symbol_t* loopVar = d->m_loopVar;
        s_tree* step = 0;
        bool negate = false;
        switch (incr->m_op) {
        case 0xe: case 0xdc: case 0xdd: case 0xe7: case 0xeb: case 0xf3: case 0xf4:
            if (incr->m_left->m_op == 2) {
                if (!loopVar)
                    return;
                Symbol_t* v = incr->m_left->m_sym;
                if (v != loopVar) {
                    error(ERR(0xbca), v, loopVar);
                    return;
                }
                bool descending = (d->m_flags & 0x30) == 0x20 || (d->m_flags & 0x30) == 0x30;
                switch (incr->m_op) {                  // a jump table in the original: how the step is found
                case 0xe:
                    step = FindLoopStep(incr, loopVar);
                    if (!step)
                        goto bad;
                    break;
                case 0xdd: case 0xe7: case 0xf3:
                    descending = !descending;
                    // fall through
                default:
                    step = incr->m_next;
                }
                if (CheckLoopInvariant(step, loopVar)) {
                    if (descending) {
                        if (step->m_op == 0xf5)
                            step = step->m_left;
                        else
                            step = InternalUnaryTree((e_token_t)0xf5, step);
                    }
                    Symbol_t* stepVar = CreateInternalVariable((e_bclass)0, d->m_privVar->m_type, false);
                    Type_t const* st = step->m_type;
                    if (st != stepVar->m_type && !TypesAreEqualFullCheck(st, stepVar->m_type))
                        Convert((e_token_t)0, 0, (s_tree*)0x20, 0);
                    build_snode(stepVar, false);
                    BinaryTreeLeft((e_token_t)0xe, 0, 0);
                    s_tree* chunk = d->m_chunkTree;
                    s_tree* chunkAssign = 0;
                    if (!chunk) {
                        chunk = MakeIntConst(1);
                        chunk->m_type = stepVar->m_type;
                    } else {
                        Type_t const* ct = stepVar->m_type;
                        if (chunk->m_type != ct && !TypesAreEqualFullCheck(chunk->m_type, ct))
                            chunk = Convert((e_token_t)0, 0, (s_tree*)0x20, 0);
                        if ((chunk->m_kind & 7) != 3 &&
                            (chunk->m_op != 0xac || chunk->m_left->m_op != 2 || !(chunk->m_left->m_sym->m_f1 & 0x40))) {
                            Symbol_t* tmp = CreateInternalVariable((e_bclass)0, chunk->m_type, false);
                            if (tmp)
                                build_snode(tmp, false);
                            chunkAssign = BinaryTreeLeft((e_token_t)0xe, 0, 0);
                            chunk = BuildIdent(tmp, false);
                        }
                    }
                    if (!d->m_aux)
                        return;
                    op_pragma((PRAGMA_TYPE)1);
                    ttoil(init);
                    ttoil(cond);
                    InternalEnterBlock();
                    ttoil(incr);
                    if (chunkAssign)
                        ttoil(chunkAssign);
                    privateSyms.Push(T_OMP_FOR);
                    ApplyPrivates(d);
                    Symbol_t* priv = privateSyms.Privatize(loopVar, privateSyms.IsPrivate(loopVar) ? 0xc : 8);
                    s_tree* args = 0;
                    s_tree* c = BuildCint(0);
                    if (c)
                        args = MakeArg(c, c->m_type, 0);
                    args = build_arg(chunk, args, 2);
                    args = build_arg(BuildIdent(priv, false), args, 2);
                    args = build_arg(BuildIdent(stepVar, false), args, 2);
                    args = build_arg(BuildIdent(d->m_aux, false), args, 2);
                    args = build_arg(BuildIdent(d->m_privVar, false), args, 2);
                    s_tree* fn = MakeIntConst(0x5fe);
                    s_tree* call = BinaryTree((e_token_t)0xfe, args, 0, fn->m_type);
                    ttoil(call);
                    push_labs(&Break, (NA_TYPE)0xb);
                    push_labs(&Continue, (NA_TYPE)0xc);
                    LabelToil(Break->m_label);
                    EnterOmpBlock(T_OMP_FOR, d->m_name, d->m_flags);
                    CheckNestedOmp(d);
                    iStructuredBlockLevel++;
                    InternalEnterBlock();
                    LabelToil(Continue->m_label);
                    d->m_flags |= 0x80000000;
                    return;
                }
            }
        }
    }
bad:
    error(ERR(0xbcb));
}

// @ 0x10a5ee80
// Find a loop step `var = var + step` / `var = step + var` / `var = var - step` in the right side of an assignment:
// returns the step expression (the assignment tree is edited so it no longer holds it), or 0.
static s_tree* FindLoopStep(s_tree* node, Symbol_t* var)
{
    s_tree* rhs = node->m_next;
    unsigned long size = var->m_type->getSizeofBasicType();
    s_tree* prev = 0;
    s_tree* cur = rhs;
    while (cur->m_op == 0x20) {                        // conversions
        if (!(cur->m_left->m_type->m_flags & 0x10))
            return 0;
        if (cur->m_type->getSizeofAllocation() < size)
            return 0;
        prev = cur;
        cur = cur->m_left;
    }
    s_tree* top = cur;
    if (cur->m_op == 0x1a) {                           // a - b
        s_tree* b = cur->m_next;
        bool bad = false;
        while (b->m_op == 0x20) {
            if (!(b->m_left->m_type->m_flags & 0x10) || b->m_type->getSizeofBasicType() < size)
                bad = true;
            b = b->m_left;
        }
        if (b->m_op == 0xac && b->m_left->m_op == 2 && b->m_left->m_sym == var) {
            if (bad)
                return 0;
            if (prev) {
                prev->m_left = cur->m_left;
                return node->m_next;
            }
            return cur->m_left;
        }
    } else if (cur->m_op != 0x16) {                    // not a + b either
        return 0;
    }
    s_tree* inner = cur->m_left;
    s_tree* prev2 = cur;
    while (inner->m_op != 0xac) {
        if (inner->m_op != 0x16 && inner->m_op != 0x1a) {
            if (inner->m_op != 0x20 || !(inner->m_left->m_type->m_flags & 0x10))
                return 0;
            if (inner->m_type->getSizeofBasicType() < size)
                return 0;
        }
        inner = inner->m_left;
    }
    if (inner->m_left->m_op != 2 || inner->m_left->m_sym != var)
        return 0;
    s_tree* step = top->m_op == 0x1a ? top->m_next : InternalUnaryTree((e_token_t)top->m_next->m_op, top->m_next);
    if (prev) {
        prev->m_left = step;
        return node->m_next;
    }
    (void)prev2;
    return step;
}

// @ 0x10a5eff0
// Is the tree free of references to sym (a loop-invariant bound)?
static bool CheckLoopInvariant(s_tree* t, Symbol_t* sym)
{
    class SymSearchTreeChecker : public TreeFinder_t {
    public:
        Symbol_t* m_sym;
    private:
        virtual bool CheckNode(s_tree* n) { return n->m_sym == m_sym; }
    } checker;
    checker.m_flags = 0x10;
    checker.m_sym = sym;
    return !checker.CheckTree(t);
}

// @ 0x10a5f020
// (SymSearchTreeChecker::CheckNode is defined inside CheckLoopInvariant above)

// @ 0x10a5f040
// A tree walked with the default(none) rule: every variable referenced must be available in the region.
static void CheckDefaultNoneTreeWalk(s_tree* t)
{
    class DefaultNoneTreeChecker : public TreeFinder_t {
    private:
        virtual bool CheckNode(s_tree* n)
        {
            Symbol_t* sym = n->m_sym;
            if ((sym->m_kind & 0x1f) == 10 || (sym->m_kind & 0x1f) == 0xb)
                privateSyms.CheckAvailable(sym);
            return false;
        }
    } checker;
    checker.m_flags = 0x10;
    checker.CheckTree(t);
}

// @ 0x10a5f060
void __fastcall OmpForLoopEnd(OmpDirectiveData_t* d)
{
    if (d->m_flags & 0x80000000) {
        OmpLeaveStructuredBlock(T_OMP_FOR);
        Stack_depth -= 2;
        s_stack* next = Continue->m_prev;
        Break = Break->m_prev;
        Continue = next;
        if (Stack_depth == 0)
            HeapManager::ActiveHeaps[currentTreeLife].Reset();
        EmitLastprivate(d, true);
        EmitReductions(d);
        if (!(d->m_flags & 0x1000))
            op_pragma((PRAGMA_TYPE)0x2d);
        privateSyms.Pop();
        InternalLeaveBlock();
    }
}

// @ 0x10a5f0d0
void __fastcall OmpEmitSections(OmpDirectiveData_t* d)
{
    op_pragma((PRAGMA_TYPE)1);
    InternalEnterBlock();
    privateSyms.Push(T_OMP_SECTIONS);
    privateSyms.m_top->m_sectionState = -1;
    ApplyPrivates(d);
    s_tree* nowait = BuildCintNoTTZero(d->m_flags & 0x1000);
    if (d->m_flags == 0)
        nowait->m_kind |= 0x80;
    s_tree* args = MakeArgIf(nowait, nowait ? nowait->m_type : 0, 0);
    s_tree* call = MakeCall(0x5ff, gTypeVoid, args);
    EmitCallStmt(call);
    EnterOmpBlock(T_OMP_SECTIONS, d->m_name, d->m_flags);
    CheckNestedOmp(d);
    iStructuredBlockLevel++;
    InternalEnterBlock();
    op_pragma((PRAGMA_TYPE)0x2b);
    OmpBlock& b = OmpBlockStack[iStructuredBlockLevel++];
    b.m_kind = T_OMP_SECTION;
    b.m_name = "section";
    InternalEnterBlock();
}

// @ 0x10a5f2f0
void __fastcall OmpEmitSection()
{
    if (privateSyms.m_top->m_sectionState != -1) {
        if (privateSyms.m_top->m_sectionState == 0) {
            error(ERR(0xbe6));
            privateSyms.m_top->m_sectionState = 0;
            return;
        }
        op_pragma((PRAGMA_TYPE)1);
        OmpLeaveStructuredBlock(T_OMP_SECTION);
        op_pragma((PRAGMA_TYPE)0x2b);
        OmpBlock& b = OmpBlockStack[iStructuredBlockLevel++];
        b.m_kind = T_OMP_SECTION;
        b.m_name = "section";
        InternalEnterBlock();
    }
    privateSyms.m_top->m_sectionState = 0;
}

// @ 0x10a5f380
void __fastcall OmpEmitSectionStructuredBlock()
{
    int st = privateSyms.m_top->m_sectionState;
    if (st == -1) {
        privateSyms.m_top->m_sectionState = 1;
        return;
    }
    if (st != 0)
        error(ERR(0xbe7));
    privateSyms.m_top->m_sectionState = st + 1;
}

// @ 0x10a5f3c0
void __fastcall OmpEmitSectionsEnd(OmpDirectiveData_t* d)
{
    op_pragma((PRAGMA_TYPE)1);
    if (privateSyms.m_top->m_sectionState < 1)
        error(ERR(0xbe6));
    LeaveLabelLevels();
    iStructuredBlockLevel--;
    InternalLeaveBlock();
    EmitLastprivate(d, false);
    LeaveLabelLevels();
    iStructuredBlockLevel--;
    InternalLeaveBlock();
    EmitReductions(d);
    if (!(d->m_flags & 0x1000))
        op_pragma((PRAGMA_TYPE)0x2d);
    privateSyms.Pop();
    InternalLeaveBlock();
}

// @ 0x10a5f480
void __fastcall OmpEmitSingle(OmpDirectiveData_t* d)
{
    op_pragma((PRAGMA_TYPE)1);
    InternalEnterBlock();
    privateSyms.Push(T_OMP_SINGLE);
    ApplyPrivates(d);
    op_pragma((PRAGMA_TYPE)0x2c);
    EnterOmpBlock(T_OMP_SINGLE, d->m_name, d->m_flags);
    CheckNestedOmp(d);
    iStructuredBlockLevel++;
    InternalEnterBlock();
}

// @ 0x10a5f540
void __fastcall OmpEmitSingleEnd(OmpDirectiveData_t* d)
{
    LeaveLabelLevels();
    iStructuredBlockLevel--;
    InternalLeaveBlock();
    privateSyms.Pop();
    EmitCopyprivate(d);
    if (!(d->m_flags & 0x1000))
        op_pragma((PRAGMA_TYPE)0x2d);
    InternalLeaveBlock();
}

// @ 0x10a5f5a0
// critical [(name)]
static Token const* ParseCriticalDirective(OmpDirectiveData_t* d, char const* dirName)
{
    Token const* tok = tokenInputStack.getToken();
    int kind = tok->m_kind;
    if (kind == T_LPAREN) {
        tok = tokenInputStack.getToken();
        kind = tok->m_kind;
        if (kind == T_IDENT) {
            d->m_critName = tok;
        } else {
            if (!(Tokstrings_properties[kind] & 0x10))     // not a keyword either
                goto bad;
            if (DictionaryOfSingleUnderscoreTokens && SingleUnderscoreToken((e_token_t)kind))
                warning(4, (WarningNumber)0x3a9, Tokstrings_text[kind], Tokstrings_text[kind] + 1, dirName);
            Id_t* id = GetIdForString(Tokstrings_text[kind]);
            Token* nt = (Token*)SAClass<Token, 1>::operator new(0x10, tokenLife.m_cur);
            if (nt) {
                nt->m_kind = T_IDENT;
                nt->m_id = id;
                nt->m_pos = tokenInputStack.m_pos;
            }
            d->m_critName = nt;
        }
        tok = tokenInputStack.getToken();
        kind = tok->m_kind;
        if (kind != T_RPAREN) {
bad:
            error(ERR(0xbbd), TokenText(tok), dirName);
            if (tok->m_kind == T_EOD) {
                tokenInputStack.unget(tok);
                return 0;
            }
            FlushToEndOfDirectiveToken(tok);
            return 0;
        }
    } else {
        if (kind != T_EOD) {
            error(ERR(0xbbd), TokenText(tok), dirName);
            FlushToEndOfDirectiveToken(tok);
            return 0;
        }
        tokenInputStack.unget(tok);
    }
    tmpValueme.dw[0] = (unsigned long)d;
    Token* t = (Token*)SAClass<Token, 1>::operator new(0x10, tokenLife.m_cur);
    t->m_kind = T_OMP_CRITICAL;
    t->m_ptr = (void*)tmpValueme.dw[0];
    return t;
}

// @ 0x10a5f740
void __fastcall OmpEmitCritical(OmpDirectiveData_t* d)
{
    // the lock variable is named $vcomp$critsect$<name> (or $vcomp$critsect$ for an unnamed critical)
    char const* name = "";
    if (d->m_critName) {
        Token const* nt = d->m_critName;
        name = nt->m_kind == T_IDENT ? nt->m_id->m_name : Tokstrings_text[nt->m_kind];
    }
    size_t cb = strlen(name) + 1;
    char* lockName = (char*)HeapManager::ActiveHeaps[3].AllocEven((unsigned int)(cb + 0x10 + 3) & ~3u);
    memcpy(lockName, "$vcomp$critsect$", 0x10);
    strcpy_s(lockName + 0x10, cb, name);
    Id_t* id = GetIdForString(lockName);
    Symbol_t** found = CurSymTab->m_scope[0]->Find(id);
    Symbol_t* lock;
    if (!found) {
        lock = (Symbol_t*)HeapManager::ActiveHeaps[0].AllocEven(sizeOfSymbol + 3U & 0xfffffffc);
        if (lock) {
            lock->m_kind = (lock->m_kind & 0xea) | 10;
            lock->m_id = id;
            lock->m_labLink = 0;
        }
        if (g_nextKey > 0x7ffffffe)
            fatal(FATAL_ICE);
        lock->m_key ^= (lock->m_key ^ g_nextKey) & 0xffffff;
        g_nextKey++;
        lock->m_type = gTypeVoidPtr;
        lock->m_flags20 = (lock->m_flags20 & 0xfffffffa) | 2;
        lock->m_flags20 |= 0x102040;
        lock->m_f1 |= 0x41;
        if (PchMustCreate && !PchFileCreated)
            lock->m_f1 |= 0x80;
        CurSymTab->m_scope[0]->Add(lock);
    } else {
        lock = *found;
    }
    d->m_critSym = lock;
    s_tree* addr = InternalAddressOf(BuildIdent(lock, false), 0);
    s_tree* args = MakeArgIf(addr, addr ? addr->m_type : 0, 0);
    s_tree* call = MakeCall(0x600, gTypeVoid, args);
    EmitCallStmt(call);
    int lvl = iStructuredBlockLevel;
    OmpBlock& b = OmpBlockStack[lvl];
    b.m_kind = T_OMP_CRITICAL;
    b.m_name = d->m_name;
    b.m_flags = d->m_flags;
    b.m_sym = d->m_critSym;
    if (lvl > 0) {
        // a critical inside a critical of the same name deadlocks
        for (OmpBlock* p = &OmpBlockStack[lvl - 1]; p >= &OmpBlockStack[0]; p--) {
            if (p->m_kind == T_OMP_CRITICAL && p->m_sym == d->m_critSym) {
                error_with_forced_pos(d->m_pos, ERR(0xbe3));
                break;
            }
        }
    }
    iStructuredBlockLevel++;
    InternalEnterBlock();
}

// @ 0x10a5fa60
void __fastcall OmpEmitCriticalEnd()
{
    LeaveLabelLevels();
    iStructuredBlockLevel--;
    InternalLeaveBlock();
}

// @ 0x10a5faa0
// atomic: x binop= expr, x++, ... lowered to __vcomp_atomic_*(flags, &x, value)
void __fastcall OmpEmitAtomic(s_tree* stmt)
{
    unsigned long op;
    switch (stmt->m_op) {
    case 0xdc: case 0xeb: case 0xf4: op = 0; break;
    case 0xdd: case 0xe7: case 0xf3: op = 0x100; break;
    case 0xde: op = 0x300; break;
    case 0xe5: op = 0x700; break;
    case 0xe6: op = 0x800; break;
    case 0xe9: op = 0x200; break;
    case 0xea: op = 0x600; break;
    case 0xec: op = 0x400; break;
    case 0xed: op = 0x500; break;
    default:
        error(ERR(0xbe8));
        return;
    }
    Type_t const* type = stmt->m_type;
    unsigned long bits = op | type->getSizeofAllocation();
    unsigned short f = type->m_flags;
    if (!(f & 0x100) || ((f & 0x10f) != 0x106 && (f & 0x10f) != 0x102)) {
        if (!(f & 0x20)) {
            if (type->isUnsigned())
                bits |= 0x20;
            else if (!(f & 0x210))
                error(ERR(0xbe8));
        } else {
            bits |= 0x40;
        }
    } else {
        bits |= 0x20;
    }
    s_tree* target = stmt->m_left;
    s_tree* value = stmt->m_right;
    if (target && value) {
        s_tree* fl = BuildCintNoTTZero((long)bits);
        if (bits == 0)
            fl->m_kind |= 0x80;
        s_tree* args = MakeArgIf(fl, fl ? fl->m_type : 0, 0);
        build_arg(target, args, 1);
        build_arg(value, 0, 2);
        s_tree* fn = MakeIntConst(0x601);
        s_tree* call = BinaryTree((e_token_t)0xfe, 0, 0, fn->m_type);
        ttoil(call);
    }
}

// @ 0x10a5fcc0
// flush / threadprivate: optional ( variable-list )
static Token const* ParseVarListDirective(char const* dirName, OmpDirectiveData_t* d, int dirToken)
{
    Token const* tok = tokenInputStack.getToken();
    if (tok->m_kind == T_LPAREN) {
        Token const* p = tokenInputStack.peekToken();
        if (p->m_kind == T_RPAREN) {
            error(ERR(0xbcd), dirName, dirName);
            FlushToEndOfDirectiveToken(tok);
            return 0;
        }
        if (p->m_kind == T_EOD) {
            error(ERR(0xbc0), dirName, dirName);
            return 0;
        }
        ParseVarList(d, dirToken != T_OMP_FLUSH ? 0x100 : 0x80);
        tok = tokenInputStack.getToken();
        if (tok->m_kind == T_EOD) {
            error(ERR(0xbc0), dirName, dirName);
            tokenInputStack.unget(tok);
            return 0;
        }
        tok = tokenInputStack.getToken();
    } else if (dirToken == T_OMP_THREADPRIVATE && tok->m_kind == T_EOD) {
        tokenInputStack.unget(tok);
        error(ERR(0xbbd), g_str10a8c684, dirName);
        return 0;
    }
    if (tok->m_kind == T_EOD) {
        tokenInputStack.unget(tok);
        tmpValueme.dw[0] = (unsigned long)d;
        Token* t = (Token*)SAClass<Token, 1>::operator new(0x10, tokenLife.m_cur);
        t->m_kind = dirToken;
        memcpy(&t->m_ptr, &tmpValueme, Tokstrings_size[dirToken]);
        return t;
    }
    error(ERR(0xbbd), TokenText(tok), dirName);
    FlushToEndOfDirectiveToken(tok);
    return 0;
}

// @ 0x10a5fe60
void __fastcall OmpEmitFlush(OmpDirectiveData_t* d)
{
    s_tree* args = 0;
    if (d->m_vars) {
        for (OmpVarIter_t it = d->m_vars->begin(); it != d->m_vars->end(); ++it) {
            s_tree* addr = InternalAddressOf(BuildIdent(it->first, false), 0);
            args = MakeArg(addr, addr->m_type, args);
        }
    }
    s_tree* call = MakeCall(0x602, gTypeVoid, args);
    EmitCallStmt(call);
}

// @ 0x10a60000
// threadprivate x: x must be a file-scope or static variable that is not yet used in an unlisted way
static void CheckThreadprivateSym(Symbol_t* sym)
{
    int sc = ((int)sym->m_flags20 << 0x1d) >> 0x1d;
    if (sc != 2 && sc != 3) {
        error(ERR(0xbed));
        return;
    }
    Symbol_t* other;
    bool hasAlias;
    if ((sym->m_f3 & 0x40) && (sym->m_kind & 0x1f) == 10) {
        hasAlias = true;
        if (!(sym->m_f3 & 0x10))
            other = (Symbol_t*)((SymSymImpl_t*)g_nextKey == 0 ? 0 : 0);   // the local-static alias table lookup
        else
            other = 0;
        other = other ? other : sym;
    } else {
        hasAlias = false;
        other = sym;
    }
    if (other->m_f3 & 3) {
        error(ERR(0xbef));
        return;
    }
    if (sym->GetBlockScopeLevel() != BlockScope) {
        error(ERR(0xbf0));
        return;
    }
    sym->m_flags20 |= 0x8000;
    if (hasAlias)
        other->m_flags20 |= 0x8000;
}

// @ 0x10a600a0
void __fastcall OmpHandleThreadPrivate(OmpDirectiveData_t* d)
{
    OmpVarMap_t* vars = d->m_vars;
    if (vars) {
        for (OmpVarIter_t it = vars->begin(); it != vars->end(); ++it)
            CheckThreadprivateSym(it->first);
    }
}

// @ 0x10a60110
void OmpPrivateContext::LocalContext::Apply()
{
    message_continuation((MessageNumber)0x17f7, m_clause, m_sym);
}

// @ 0x10a60130
// Privatize everything the directive's clauses name: firstprivate copies, private/lastprivate fresh variables,
// reductions.
static void ApplyPrivates(OmpDirectiveData_t* d)
{
    OmpVarMap_t* vars = d->m_vars;
    if (!vars)
        return;
    for (OmpVarIter_t it = vars->begin(); it != vars->end(); ++it) {
        unsigned long kind = (unsigned long)it->second;
        Symbol_t* sym = it->first;
        if (kind & 4) {
            FirstprivateOne(sym);
        } else if (kind & 0x10) {
            ReductionPair(sym, kind & 0xff000);
        } else if (kind & 10) {
            ScopedLocalContext ctx((kind & 2) ? "private" : "lastprivate", sym, Position());
            privateSyms.Privatize(sym, 0);
            setup_init(sym);
            simple_init(sym, 0, 0, 0);
        } else if ((kind & 1) && blkDefaultNoneScope) {
            privateSyms.Privatize(sym, 4);
        }
    }
}

// @ 0x10a60280
// firstprivate: the private copy is initialized from the original (memcpy for arrays)
static void FirstprivateOne(Symbol_t* sym)
{
    ScopedLocalContext ctx("firstprivate", sym, Position());
    Symbol_t* orig = sym;
    if (((sym->m_kind & 0x1f) == 10) ? ((sym->m_f26 >> 3) & 1) : ((sym->m_f24 >> 1) & 1))
        orig = privateSyms.GetValue(sym)->m_sym;
    Symbol_t* copy = privateSyms.Privatize(sym, 0);
    if ((sym->m_type->m_flags & 0x10f) == 0x103) {
        s_tree* dst = InternalAddressOf(BuildIdent(copy, false), 4);
        s_tree* src = InternalAddressOf(BuildIdent(orig, false), 4);
        src->m_flags7 |= 1;
        s_tree* a = MakeArgIf(dst, gTypeVarargFn, 0);
        s_tree* b = MakeArg(src, gTypeVarargFn, a);
        s_tree* sz = BuildSizetInt((__int64)sym->m_type->getSizeofAllocation());
        s_tree* args = b;
        if (sz)
            args = MakeArg(sz, gTypeVarargFn, b);
        s_tree* fn = MakeIntConst(0xac);
        s_tree* call = AllocTree();
        call->m_type = gTypeVoidPtr;
        call->m_kind = 2;
        call->m_op = 0xfe;
        call->m_left = fn;
        call->m_right = args;
        ttoil(call);
    } else {
        s_tree* v = BuildIdent(orig, false);
        v->m_left->m_flags7 |= 1;
        setup_init(sym);
        simple_init(sym, 0, 0, 0);
    }
}

// @ 0x10a60500
// reduction: the private copy starts at the operator's identity element
static void __fastcall ReductionIdentity(Symbol_t* sym, unsigned long clause)
{
    Type_t const* type = sym->m_type;
    Symbol_t* copy = privateSyms.Privatize(sym, 2);
    __int64 id;
    if ((long)clause < 0x10001) {
        if (clause != 0x10000 && (long)clause > 0x4000) {
            id = -1;
        } else if (clause == 0x4000) {
            id = 1;
        } else {
            id = 0;
        }
    } else {
        if (clause == 0x20000 || clause != 0x40000)
            id = 0;
        else
            id = 1;
    }
    type->getSizeof();
    s_tree* c = BuildBigIntNoTTZero(id, 0);
    if (id == 0)
        c->m_kind |= 0x80;
    c = Convert((e_token_t)0, 0, (s_tree*)0x20, 0);
    setup_init(copy);
    Current_var_being_defined = copy;
    if (copy)
        InternalSimpleInit(copy, c, 0, 0);
    Base_symbol = 0;
    if (g_cmdFlags3 & 0x400000) {
        g_cmdFlags3 &= 0xffbfffff;
        copy->m_f3 &= 0xf7;
    }
    FlushStringInits();
    Current_var_being_defined = 0;
    if (Lex_level && copy)
        copy->m_f3 &= 0xfc;
}
static void ReductionPair(Symbol_t* sym, unsigned long clause)
{
    ReductionIdentity(sym, clause);
}

// @ 0x10a605f0
// After a worksharing construct: combine each reduction variable into the original under the runtime's lock
// (__vcomp_reduction_*(op | type bits, &orig, &private)).
static void EmitReductions(OmpDirectiveData_t* d)
{
    if (!(d->m_flags & 0x400))
        return;
    OmpVarMap_t* vars = d->m_vars;
    for (OmpVarIter_t it = vars->begin(); it != vars->end(); ++it) {
        unsigned long kind = (unsigned long)it->second;
        if (!(kind & 0x10))
            continue;
        Symbol_t* copy;
        Symbol_t* orig;
        privateSyms.ReplacementPair(it->first, &orig, &copy);
        unsigned long op = kind & 0xff000;
        unsigned long code;
        if (op == 0x10000)
            code = 0x400;
        else if (op == 0x4000)
            code = 0x200;
        else if (op > 0x4000 && op < 0x10001)
            code = 0x300;
        else if (op == 0x1000)
            code = 0x100;
        else if (op == 0x20000)
            code = 0x500;
        else if (op == 0x40000)
            code = 0x600;
        else
            code = 0x600 + ((op != 0x40000) ? 0x100 : 0);
        unsigned short tf = copy->m_type->m_flags;
        if (tf & 0x20) {
            code |= 0x40;
        } else if ((tf & 0x4000) || (!g_StrictAnsi && (tf & 0x1fff) == 0x11 && !(tf & 0x2000) && g_flag10a8b2f0)) {
            code |= 0x20;
        }
        unsigned long size = copy->m_type->getSizeof();
        s_tree* srcAddr = InternalAddressOf(BuildIdent(copy, false), 0);
        srcAddr->m_flags7 |= 1;
        s_tree* fl = BuildCintNoTTZero((long)(code | size));
        if ((code | size) == 0)
            fl->m_kind |= 0x80;
        s_tree* args = MakeArgIf(fl, fl ? fl->m_type : 0, 0);
        s_tree* a1 = MakeArg(srcAddr, srcAddr->m_type, args);
        s_tree* dst = BuildIdent(orig, false);
        s_tree* a2 = MakeArgIf(dst, dst ? dst->m_type : 0, a1);
        s_tree* call = MakeCall(0x604, gTypeVoidPtr, a2);
        ttoil(call);
    }
}

// @ 0x10a608a0
// lastprivate: after the last iteration/section, copy the private value back (guarded by the runtime's "was last")
static void EmitLastprivate(OmpDirectiveData_t* d, bool fBlock)
{
    if (!(d->m_flags & 0x800))
        return;
    OmpVarMap_t* vars = d->m_vars;
    if (fBlock) {
        op_pragma((PRAGMA_TYPE)0x30);
        InternalEnterBlock();
    }
    for (OmpVarIter_t it = vars->begin(); it != vars->end(); ++it) {
        if (!((unsigned long)it->second & 8))
            continue;
        ScopedLocalContext ctx("lastprivate", it->first, d->m_pos);
        LastprivateOne(it->first);
    }
    if (fBlock)
        InternalLeaveBlock();
}

// @ 0x10a609b0
static void LastprivateOne(Symbol_t* sym)
{
    Symbol_t* copy;
    Symbol_t* orig;
    privateSyms.ReplacementPair(sym, &orig, &copy);
    Type_t const* type = sym->m_type;
    if ((type->m_flags & 0x10f) != 0x103) {
        s_tree* l = BuildIdent(copy, false);
        l->m_left->m_flags7 |= 1;
        s_tree* r = BuildIdent(orig, false);
        InternalBinaryTree((e_token_t)0xe, l, r);
        ttoil(0);
        return;
    }
    s_tree* src = InternalAddressOf(BuildIdent(orig, false), 4);
    s_tree* dst = InternalAddressOf(BuildIdent(copy, false), 0);
    dst->m_flags7 |= 1;
    s_tree* a1 = MakeArg(dst, gTypeVarargFn, 0);
    s_tree* a2 = a1;
    if (src)
        a2 = MakeArg(src, gTypeVarargFn, a1);
    s_tree* sz = BuildSizetInt((__int64)type->getSizeofAllocation());
    if (sz)
        a2 = MakeArg(sz, gTypeVarargFn, a2);
    create_intrinsic(0xac, a2);
}

// @ 0x10a60b50
// copyin: at the start of a parallel region each thread copies the master's threadprivate value
static void EmitCopyin(OmpDirectiveData_t* d)
{
    if (!(d->m_flags & 0x100))
        return;
    OmpVarMap_t* vars = d->m_vars;
    op_pragma((PRAGMA_TYPE)0x31);
    InternalEnterBlock();
    for (OmpVarIter_t it = vars->begin(); it != vars->end(); ++it) {
        if (!((unsigned long)it->second & 0x20))
            continue;
        ScopedLocalContext ctx("copyin", it->first, d->m_pos);
        CopyinOne(it->first);
    }
    InternalLeaveBlock();
}

// @ 0x10a60c50
static void CopyinOne(Symbol_t* sym)
{
    s_tree* addr = InternalAddressOf(BuildIdent(sym, false), 4);
    s_tree* a1 = MakeArg(addr, addr->m_type, 0);
    s_tree* fn = MakeIntConst(0x605);
    s_tree* call = AllocTree();
    call->m_type = addr->m_type;
    call->m_kind = 2;
    call->m_op = 0xfe;
    call->m_left = fn;
    call->m_right = a1;
    if ((sym->m_type->m_flags & 0x10f) == 0x103) {
        s_tree* src = InternalAddressOf(BuildIdent(sym, false), 0);
        s_tree* b1 = MakeArg(src, gTypeVarargFn, 0);
        s_tree* b2 = MakeArg(call, gTypeVarargFn, b1);
        s_tree* sz = BuildSizetInt((__int64)sym->m_type->getSizeofAllocation());
        s_tree* args = b2;
        if (sz)
            args = MakeArg(sz, gTypeVarargFn, b2);
        create_intrinsic(0xac, args);
        return;
    }
    s_tree* rhs = InternalUnaryTree((e_token_t)0xac, call);
    s_tree* lhs = BuildIdent(sym, false);
    InternalBinaryTree((e_token_t)0xe, lhs, rhs);
    ttoil(0);
}

// @ 0x10a60e70
// copyprivate: broadcast the single thread's values
static void EmitCopyprivate(OmpDirectiveData_t* d)
{
    if (!(d->m_flags & 0x40000000))
        return;
    OmpVarMap_t* vars = d->m_vars;
    for (OmpVarIter_t it = vars->begin(); it != vars->end(); ++it) {
        if (!((unsigned long)it->second & 0x40))
            continue;
        ScopedLocalContext ctx("copyprivate", it->first, d->m_pos);
        CopyprivateOne(it->first);
    }
}

// @ 0x10a60f50
static void CopyprivateOne(Symbol_t* sym)
{
    s_tree* addr = InternalAddressOf(BuildIdent(sym, false), 4);
    Type_t const* at = addr->m_type;
    s_tree* get = AllocTree();
    get->m_kind = 3;
    s_tree* getCall = MakeCall(0x607, at, 0);
    (void)get;
    if ((sym->m_type->m_flags & 0x10f) == 0x103) {
        s_tree* copy = copy_tree_with_life(addr, currentTreeLife);
        s_tree* a1 = copy ? MakeArg(copy, gTypeVarargFn, 0) : 0;
        s_tree* a2 = MakeArg(getCall, gTypeVarargFn, a1);
        s_tree* sz = BuildSizetInt((__int64)sym->m_type->getSizeofAllocation());
        s_tree* args = a2;
        if (sz)
            args = MakeArg(sz, gTypeVarargFn, a2);
        create_intrinsic(0xac, args);
    } else {
        s_tree* rhs = InternalUnaryTree((e_token_t)0xac, getCall);
        s_tree* lhs = BuildIdent(sym, false);
        InternalBinaryTree((e_token_t)0xe, lhs, rhs);
        ttoil(0);
    }
    s_tree* arg = MakeArg(addr, addr->m_type, 0);
    s_tree* call = MakeCall(0x606, gTypeVoid, arg);
    EmitCallStmt(call);
}

// A fresh variable with the same type (and alignment) as sym, named by a unique id (the inlined declaration code of
// Privatize: Declarator_t + GrammarTypeBuilder). First draft: the alignment lookup in g_alignDict is not modelled.
static Symbol_t* MakePrivateCopy(Symbol_t* sym)
{
    Declarator_t* decl = (Declarator_t*)HeapManager::ActiveHeaps[3].AllocEven(0x40);
    if (decl)
        decl = new (decl) Declarator_t(crUniqueId(), (DeclaratorKind_t)0);
    declspec_t ds;
    memset(&ds, 0, sizeof(ds));
    ds.m_flags = (ds.m_flags & ~3u) | 4;
    GrammarTypeBuilder tb;
    memset(&tb, 0, sizeof(tb));
    tb.m_type = sym->m_type;
    tb.FinishType();
    decl->m_builder = &tb;
    return decl->DeclareSymbol(&ds);
}

// @ 0x10a61250
void OmpPrivatizedSyms_t::Push(e_token_t kind)
{
    OmpScope* s = (OmpScope*)HeapManager::ActiveHeaps[2].AllocEven(0x14);
    s->m_next = m_top;
    s->m_kind = kind;
    s->m_blockScope = BlockScope;
    s->m_defaultNoneScope = blkDefaultNoneScope;
    s->m_dict = 0;
    m_top = s;
}

// @ 0x10a61290
// Leave the scope: every variable privatized in it gets its flags and name back.
void OmpPrivatizedSyms_t::Pop()
{
    OmpScope* s = m_top;
    OmpDict_t* dict = (OmpDict_t*)s->m_dict;
    if (dict) {
        unsigned int idx = (unsigned int)-1;
        OmpValueBucket_t* b = 0;
        for (;;) {
            if (!b || !(b = b->m_next)) {
                do {
                    idx++;
                    if (idx >= dict->m_nBuckets) {
                        blkDefaultNoneScope = m_top->m_defaultNoneScope;
                        m_top = m_top->m_next;
                        return;
                    }
                    b = dict->m_buckets[idx];
                } while (!b);
            }
            Symbol_t* sym = b->m_key;
            Value* v = b->m_value;
            Symbol_t* copy = v->m_sym;
            if ((sym->m_kind & 0x1f) == 10)
                sym->m_f26 ^= ((unsigned char)v->m_flags * 8 ^ sym->m_f26) & 8;
            else
                sym->m_f24 ^= ((unsigned char)v->m_flags * 2 ^ sym->m_f24) & 2;
            unsigned char cf3 = copy->m_f3;
            if (cf3 & 3)
                sym->m_f3 ^= (sym->m_f3 ^ (cf3 & 3)) & 3;
            if (!((v->m_flags >> 2) & 1))
                copy->m_id = sym->m_id;
        }
    }
    blkDefaultNoneScope = m_top->m_defaultNoneScope;
    m_top = m_top->m_next;
}

// @ 0x10a61360
// Make a private copy of sym for this scope (or return the one already made) and remember how to undo it.
Symbol_t* OmpPrivatizedSyms_t::Privatize(Symbol_t* sym, int flags)
{
    bool already = (sym->m_kind & 0x1f) == 10 ? ((sym->m_f26 >> 3) & 1) : ((sym->m_f24 >> 1) & 1);
    if (!m_top->m_dict)
        m_top->m_dict = NewOmpDict();
    Symbol_t* copy;
    if (!(flags & 4)) {
        copy = MakePrivateCopy(sym);
    } else {
        copy = sym;
        if (!already)
            goto record;
        Value* v = OmpDictFind(m_top->m_dict, sym);
        if (v) {
            if (!(flags & 0x10))
                v->m_flags |= flags & 8;
            return v->m_sym;
        }
        copy = GetValue(sym)->m_sym;
    }
    if (already)
        flags |= 1;
record:
    if (m_top->m_kind != T_OMP_PARALLEL)
        flags &= ~2;
    Value* nv = (Value*)HeapManager::ActiveHeaps[2].AllocEven(8);
    if (nv) {
        nv->m_sym = copy;
        nv->m_flags = flags;
    }
    m_top->m_dict->FindBucket(sym, true)->m_value = nv;
    if ((sym->m_kind & 0x1f) != 10) {
        sym->m_f24 |= 2;
        return copy;
    }
    sym->m_f26 |= 8;
    return copy;
}

// @ 0x10a615a0
bool OmpPrivatizedSyms_t::IsPrivate(Symbol_t* sym) const
{
    bool priv = (sym->m_kind & 0x1f) == 10 ? ((sym->m_f26 >> 3) & 1) : ((sym->m_f24 >> 1) & 1);
    if (priv)
        sym = GetValue(sym)->m_sym;
    int sc = ((int)sym->m_flags20 << 0x1d) >> 0x1d;
    if (sc > 0 && sc < 4)
        return false;
    for (OmpScope* s = m_top; s; s = s->m_next) {
        if (s->m_kind == T_OMP_PARALLEL)
            return s->m_blockScope <= sym->GetBlockScopeLevel();
    }
    return true;
}

// @ 0x10a61620
OmpPrivatizedSyms_t::Value* OmpPrivatizedSyms_t::GetValue(Symbol_t* sym) const
{
    for (OmpScope* s = m_top;; s = s->m_next) {
        OmpDict_t* dict = (OmpDict_t*)s->m_dict;
        if (!dict)
            continue;
        for (OmpValueBucket_t* b = dict->m_buckets[DICT_HASH(sym) % dict->m_nBuckets]; b; b = b->m_next) {
            if (b->m_key == sym) {
                if (b->m_value)
                    return b->m_value;
                break;
            }
        }
    }
}

// @ 0x10a61670
void OmpPrivatizedSyms_t::ReplacementPair(Symbol_t* sym, Symbol_t** pCopy, Symbol_t** pOrig) const
{
    Value* v = 0;
    OmpScope* s;
    for (s = m_top; s; s = s->m_next) {
        OmpDict_t* dict = (OmpDict_t*)s->m_dict;
        if (!dict)
            continue;
        v = 0;
        for (OmpValueBucket_t* b = dict->m_buckets[DICT_HASH(sym) % dict->m_nBuckets]; b; b = b->m_next) {
            if (b->m_key == sym) {
                v = b->m_value;
                break;
            }
        }
        if (v)
            break;
    }
    *pCopy = v->m_sym;
    if (!(v->m_flags & 1)) {
        *pOrig = sym;
        return;
    }
    for (;;) {                                         // already privatized outside: the original is further out
        do {
            s = s->m_next;
        } while (!s->m_dict);
        OmpDict_t* dict = (OmpDict_t*)s->m_dict;
        for (OmpValueBucket_t* b = dict->m_buckets[DICT_HASH(sym) % dict->m_nBuckets]; b; b = b->m_next) {
            if (b->m_key == sym) {
                if (b->m_value) {
                    *pOrig = b->m_value->m_sym;
                    return;
                }
                break;
            }
        }
    }
}

// @ 0x10a61720
bool OmpPrivatizedSyms_t::IsParallelReduction(Symbol_t* sym) const
{
    bool priv = (sym->m_kind & 0x1f) == 10 ? ((sym->m_f26 >> 3) & 1) : ((sym->m_f24 >> 1) & 1);
    if (!priv)
        return false;
    return (GetValue(sym)->m_flags >> 1) & 1;
}

// @ 0x10a61750
// default(none): a variable used in the region that is neither private nor listed is an error; it is then made
// shared so that it is diagnosed once.
void OmpPrivatizedSyms_t::CheckAvailable(Symbol_t* sym)
{
    if ((g_cmdFlags2 & 0x10) || (sym->m_flags20 & 0x8000))
        return;
    Type_t const* type = sym->m_type;
    if ((type->m_flags & 0x10f) == 0x103)
        type = type->m_elem->getFirstNonArrayType();
    if (type->m_unk02 & 0x20)
        return;
    bool priv = (sym->m_kind & 0x1f) == 10 ? ((sym->m_f26 >> 3) & 1) : ((sym->m_f24 >> 1) & 1);
    unsigned char level;
    if (!priv) {
        level = sym->GetBlockScopeLevel();
    } else {
        OmpScope* s = m_top;
        while (s && (!s->m_dict || !OmpDictFind(s->m_dict, sym)))
            s = s->m_next;
        level = s->m_blockScope;
    }
    if (level < blkDefaultNoneScope) {
        error(ERR(0xbec));
        Privatize(sym, 4);
        bool p2 = (sym->m_kind & 0x1f) == 10 ? ((sym->m_f26 >> 3) & 1) : ((sym->m_f24 >> 1) & 1);
        if (p2) {
            Value* v = GetValue(sym);
            if (v->m_sym != sym)
                Privatize(v->m_sym, 4);
        }
    }
}

// ---- STL and dictionary instantiations (from the headers / dict.obj)
// @ 0x10a61840 std::map<Symbol_t*, int, ...>::operator[]
// @ 0x10a618b0 _Tree::insert(const value_type&)
// @ 0x10a61970 _Tree::erase(iterator)
// @ 0x10a61ca0 _Tree::insert(iterator, const value_type&)
// @ 0x10a61dc0 _Tree::_Insert
// @ 0x10a61fd0 _Tree::_Lrotate
// @ 0x10a62020 _Tree::_Max
// @ 0x10a62040 _Tree::_Rrotate
// @ 0x10a62090 _Tree::_Buynode(left, parent, right, value, color)
// @ 0x10a62120 const_iterator::_Inc
// @ 0x10a62170 _Tree::_Buynode()
// @ 0x10a62210 const_iterator::_Dec
// (all instantiated by OmpVarMap_t's uses above: operator[], lower_bound, erase, begin/end, ++. In this build the
// compiler inlines them, so they show as `absent` rather than as separate functions.)

// @ 0x10a61c20 Dictionary<e_token_t, bool>::ValueAtKey (on DictionaryOfSingleUnderscoreTokens)
// @ 0x10a61c60 Dictionary<Symbol_t*, OmpPrivatizedSyms_t::Value*>::ValueAtKey, ICF'd with the <Symbol_t*, unsigned long> one
// @ 0x10a62270 dict_new<DictionaryNoMoveToFront<Symbol_t*, Value*, ...>, 31, 32>, ICF'd with the <Symbol_t*, Symbol_t*> one
// These four are explicit specializations of dict.obj's templates. tools/ltcgcpp.py cannot print the function-pointer
// template arguments in their forwarders, so this draft writes their bodies as the inline helpers SingleUnderscoreToken,
// OmpDictFind and NewOmpDict (see above); the uses are in the functions that call them.

// @ 0x10a622c0 std::out_of_range::_Doraise, @ 0x10a62310 std::out_of_range::out_of_range(const out_of_range&):
// the STL's own (from <stdexcept>), emitted because the tree code can throw it.
// @ 0x10a6df10, 0x10a6df30: compiler-generated EH handlers (___CxxFrameHandler3 thunks) of the two functions above.
