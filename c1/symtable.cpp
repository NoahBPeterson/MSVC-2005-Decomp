// symtable.obj: the symbol table manager (a stack of block and list scopes), the work list of symbols to emit, and
// file-name symbols. Status: src/c1/symtable.md.
#include "c1.h"

#define C1_FILE "symtable.cpp"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };
class Declarator_t;
struct stack_T_fwd;
class Filename;
class CAttributeInfo;
struct s_tree;
struct s_dict_t_fwd;

struct Id_t {                                         // identifier table entry
    unsigned char m_unk00[4];
    char* m_name;                                     // +0x04 [C 0x10a56f90]
    unsigned int m_bits;                              // +0x08 low 16 bits: the scope hash [C 0x10a56130]; bit 22: reserved
};
class SLSymbolBucket_t {                              // hash-chain link embedded in Symbol_t at +8
public:
    Id_t* m_id;                                       // +0x00
    SLSymbolBucket_t* m_next;                         // +0x04
};
class DLSymbolList_t {                                // a scope's symbols in declaration order [C 0x10a57a50]
public:
    unsigned int m_flags;                             // +0x00 bit 1: block-level list
    SLSymbolBucket_t* m_head;                         // +0x04
    SLSymbolBucket_t* m_tail;                         // +0x08
};
struct stack_T_fwd;
class Symbol_t {                                      // size per kind in sizeSymAlloc; layout partly in gramut.cpp
public:
    unsigned char m_kind;                             // +0x00 low 5 bits: kind (4 tag, 5 enum constant, 6 intrinsic, 7/8 function, 10 variable); 0x20: on the work list
    unsigned char m_f1;                               // +0x01 bit 1; bit 7
    unsigned char m_f2;                               // +0x02 bit 1: declared in a block
    unsigned char m_f3;                               // +0x03 bit 3: used by the work list; 0x10; 0x40
    unsigned char m_f4;                               // +0x04
    unsigned char m_f5;                               // +0x05 bit 1, 0
    unsigned char m_unk06[2];
    SLSymbolBucket_t m_bucket;                        // +0x08
    void* m_attrs;                                    // +0x10 attribute list
    unsigned char m_unk14[4];
    class Type_t* m_type;                             // +0x18
    unsigned int m_key;                               // +0x1c
    unsigned int m_sc;                                // +0x20 low 3 bits storage class; bit 22 segment info
    Symbol_t* m_init;                                 // +0x24 [C 0x10a57320]
    void* m_x28;                                      // +0x28 (functions: the work list holder; +0x10 is its item stack)
    stack_T_fwd* m_work;                              // +0x2c variables: pending work items [C 0x10a57450]
    struct Members_t { unsigned int m_x0; SLSymbolBucket_t* m_head; }* m_members;   // +0x30 tag members [C 0x10a56230]
    void IncrementRefCount();
    void SetIntrinsicInfo(void*);
    void* GetIntrinsicInfo();
};
class Type_t {
public:
    unsigned short m_flags;                           // +0x00 bit 10: has a symbol
};
#define SYM_OF_BUCKET(b) ((Symbol_t*)((char*)(b) - 8))
class Declarator_t {
public:
    Symbol_t* MakeSymbol(lifetime_e) const;
    bool Redefined(Symbol_t*);
    Id_t* m_id;                                       // +0x00
    unsigned char m_unk04[0x10];
    unsigned int m_class0;                            // +0x14 low 3 bits: storage class
};
class Filename {                                      // file-name symbol, 0x34 bytes [C 0x10a56e50]
public:
    Filename(Id_t*);                                  // 0x10a579a0
    static Id_t* __fastcall GetPersistIdForFileName(unsigned char*);          // 0x10a59420
    static Id_t* __fastcall GetNormalizedIdForFileName(unsigned char*);       // 0x10a59240
    Id_t* m_id;                                       // +0x00
    unsigned char m_kind;                             // +0x04 0x17
    unsigned char m_unk05[7];
    unsigned int m_key;                               // +0x0c low 24 bits
    Filename* m_next;                                 // +0x10
    Id_t* m_pathId;                                   // +0x14
    Id_t* m_normId;                                   // +0x18
};

// std / stl pieces of the work-list vector (the original's STL, instantiated here)
namespace stl { template<class T, int N> class STLAlloc_t { }; }
struct MDWorkListItem {
    virtual void UpdateForPchUse();                   // vtable slot 0: what the vcall thunk 0x10a57940 calls
};
namespace std {
    template<class T, class A> class _Vector_iterator { public: T* m_p; };
    template<class R, class T> class mem_fun_t {
    public:
        mem_fun_t(R (T::*pmf)()) : m_pmf(pmf) {}
        void operator()(T* p) const { (p->*m_pmf)(); }
        R (T::*m_pmf)();
    };
    template<class T, class A> class vector {
    public:
        unsigned char m_alloc;                        // +0x00
        T* m_first;                                   // +0x04
        T* m_last;                                    // +0x08
        T* m_end;                                     // +0x0c
        void reserve(unsigned int n);
        void _Insert_n(T* where, T const* val);       // 0x10a...
    };
    template<class It, class Fn> Fn __fastcall for_each(It first, It last, Fn f);
    template<class It, class P, class A> P* __fastcall _Uninit_copy(It first, It last, P* dest);
}
typedef std::vector<MDWorkListItem*, stl::STLAlloc_t<MDWorkListItem*, 0>> MDItemVector_t;

// the dictionary of symbols that need a PCH init
template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);
template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket { DictionaryBucket* m_next; K m_key; V m_val; };   // [C 0x10a57830]
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront { public: int m_one; unsigned int m_nBuckets; B** m_buckets; };
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
class Dictionary : public Impl { public: bool ValueAtKey(K key, V* out); };
typedef DictionaryBucket<Symbol_t*, long, BucketEq<Symbol_t*>, GenericHash> LongBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, long, LongBucket_t, GenericHash> LongDict_t;
typedef Dictionary<Symbol_t*, long, LongBucket_t, GenericHash, LongDict_t> PchInitDict_t;
extern PchInitDict_t* g_a500;                         // 0x10a8a500 symbols whose init goes in the PCH

template<class T, int N> class stack_T {              // a singly linked stack of heap nodes [C 0x10a574d0]
public:
    struct node_t { T m_item; node_t* m_next; };
    node_t* m_top;
    void push(T item) {
        node_t* n = (node_t*)HeapManager::ActiveHeaps[N].AllocEven(sizeof(node_t));
        n->m_item = item;
        n->m_next = m_top;
        m_top = n;
    }
};
template<class T, int N> class List_t {               // circular list with a sentinel [C 0x10a57334]
public:
    struct node_t { T m_val; node_t* m_next; };
    node_t* m_sentinel;
};

class WorkListItem {
public:
    virtual void DoTheWork() = 0;                     // slot 0
    virtual void AddToWorkList() = 0;                 // slot 1
    virtual Symbol_t* GetSymbol();                    // slot 2 (ipm.obj)
    Symbol_t* m_sym;                                  // +0x04
};
class WorkListSymbol : public WorkListItem {
public:
    virtual void DoTheWork();                         // 0x10a57450
    virtual void AddToWorkList();                     // 0x10a574d0
};
class WorkListCBString : public WorkListSymbol {
public:
    virtual void DoTheWork();                         // 0x10a57520
};
class WorkListFilename : public WorkListItem {
public:
    virtual void DoTheWork();                         // 0x10a57550
    virtual void AddToWorkList();                     // 0x10a57560
};
class MDLocalFuncDeclWorkItem : public WorkListItem {
public:
    virtual void DoTheWork();                         // 0x10a57660
};
class WorkList_t {
public:
    static bool __fastcall MightAddToWorkList_helper(Symbol_t*);        // 0x10a575d0
    static void __fastcall AddCBStringToWorkList(Symbol_t*);            // 0x10a57950
    static void __fastcall AddToWorkList(Symbol_t*);
private:
    friend class WorkListSymbol;
    friend class WorkListFilename;
    friend class WorkListCBString;
    friend class MDLocalFuncDeclWorkItem;
    friend class SymbolTableManager_t;
    friend void __fastcall addSymsToWorkList(stack_T<WorkListItem*, 0>&);
    static bool m_createWorklistEnabled_PCH;          // 0x10a9c8ee
    static bool m_usingWorkList;                      // 0x10a9c8ef
    static stack_T<WorkListItem*, 0> workListItems;   // 0x10aa4ac0
};
void __fastcall addSymsToWorkList(stack_T<WorkListItem*, 0>&);

class SymbolAllocator_t : public SAClass<SymbolAllocator_t, 1> {   // the symbol-table pool; c1.h's template ignores the size
    char m_pad[0x20];
};
// Pool allocation of `cb` bytes: the original carves cb bytes out of SAClass<SymbolAllocator_t,1>::m_allocator
// (inlined at 0x10a56990); c1.h's SAClass::operator new always takes sizeof(T).
static __forceinline void* SymPoolAlloc(unsigned int cb)
{
    return SAClass<SymbolAllocator_t, 1>::operator new(cb, LIFE_0);
}

class SymbolTableManager_t {
    LTCG_ROOTS;
public:
    class Scope_t;
    class FoundSymbol_t {
    public:
        Symbol_t* m_sym;                              // +0x00
        Scope_t* m_scope;                       // +0x04
    };
    class Scope_t {                                   // no vtable of its own in c1.dll
    public:
        virtual bool HasSymbols() const = 0;                                    // slot 0
        virtual void EnterSymbol(Symbol_t*) = 0;                                // slot 1
        virtual FoundSymbol_t* SearchScope(Id_t*) const = 0;                    // slot 2
        virtual FoundSymbol_t* SearchScopeForTag(Id_t*) const = 0;              // slot 3
        virtual FoundSymbol_t* GetSymbol(Id_t*) const = 0;                      // slot 4
        virtual void AsmFindMember(Id_t*, Symbol_t*&) const = 0;                // slot 5
        virtual SLSymbolBucket_t** FindPointerToBucket(SLSymbolBucket_t*) const = 0;   // slot 6
        virtual void DumpSymbols() const = 0;                                   // slot 7
        virtual void AddSymbol(Symbol_t*) = 0;                                  // slot 8
        Scope_t* m_up;                                // +0x04 enclosing scope
        Scope_t* m_dead;                              // +0x08 next on the dead-table list (set to the enclosing scope on creation)
        unsigned char m_level;                        // +0x0c block depth (BlockScope at creation)
        Scope_t* m_creator;                           // +0x10 enclosing scope at creation
    };
    class BlockScope_t : public Scope_t {             // 0x20 bytes: hash table of buckets [C 0x10a56ac0]
    public:
        virtual bool HasSymbols() const;                                        // 0x10a579e0
        virtual void EnterSymbol(Symbol_t*);                                    // 0x10a56310
        virtual FoundSymbol_t* SearchScope(Id_t*) const;                        // 0x10a56130
        virtual FoundSymbol_t* SearchScopeForTag(Id_t*) const;                  // 0x10a57af0
        virtual FoundSymbol_t* GetSymbol(Id_t*) const;                          // 0x10a56190
        virtual void AsmFindMember(Id_t*, Symbol_t*&) const;                    // 0x10a56230
        virtual SLSymbolBucket_t** FindPointerToBucket(SLSymbolBucket_t*) const;   // 0x10a561f0
        virtual void DumpSymbols() const;                                       // 0x10a563b0
        virtual void AddSymbol(Symbol_t*);                                      // 0x10a57b70
        SLSymbolBucket_t** m_table;                   // +0x14
        unsigned int m_mask;                          // +0x18 0x3ff global, 0xf local
        unsigned short m_lexicalIndex;                // +0x1c
        BlockScope_t(unsigned char level, unsigned int mask, unsigned short lexIndex)
        { m_up = 0; m_dead = 0; m_level = level; m_creator = 0; m_mask = mask; m_lexicalIndex = lexIndex; }
    };
    class ListScope_t : public Scope_t {              // 0x18 bytes: a formals list [C 0x10a56b50]
    public:
        virtual bool HasSymbols() const;                                        // 0x10a579e0 (same code as BlockScope_t's)
        virtual void EnterSymbol(Symbol_t*);                                    // 0x10a56770
        virtual FoundSymbol_t* SearchScope(Id_t*) const;                        // 0x10a566a0
        virtual FoundSymbol_t* SearchScopeForTag(Id_t*) const;                  // 0x10a579f0
        virtual FoundSymbol_t* GetSymbol(Id_t*) const;                          // 0x10a56700
        virtual void AsmFindMember(Id_t*, Symbol_t*&) const;                    // 0x10a568c0
        virtual SLSymbolBucket_t** FindPointerToBucket(SLSymbolBucket_t*) const;   // 0x10a56750
        virtual void DumpSymbols() const;                                       // 0x10a567e0
    private:
        virtual void AddSymbol(Symbol_t*);                                      // 0x10a57a50
    public:
        DLSymbolList_t* m_list;                       // +0x14
        ListScope_t(DLSymbolList_t* l) { m_up = 0; m_dead = 0; m_level = 1; m_creator = 0; m_list = l; }
    };

    SymbolTableManager_t();                                                     // 0x10a56970
    void AddLocalScope();                                                       // 0x10a56ac0
    void AddFormalsScope(DLSymbolList_t*);                                      // 0x10a56b50
    DLSymbolList_t* RemoveFormalsScope();                                       // 0x10a56be0
    FoundSymbol_t* InSpecialScope(Declarator_t*) const;                         // 0x10a56c40
    FoundSymbol_t* GetSymbol(Id_t*) const;                                      // 0x10a56e20
    Filename* PutNewFileNameSymbolWithNormalizedId(unsigned char*, Id_t*);      // 0x10a56e50
    Filename* GetFileNameSymbolByNormalizedId(Id_t*);                           // 0x10a56ee0
    Filename* GetFileNameSymbol(unsigned char*);                                // 0x10a56f00
    Symbol_t* GetSegment(Id_t*) const;                                          // 0x10a56f90
    static Symbol_t* __fastcall AsmLookMember(Symbol_t*, Id_t*);                // 0x10a57000
    Symbol_t* AsmFindMember(Id_t*) const;                                       // 0x10a57030
    FoundSymbol_t* GetTag(Id_t*);                                               // 0x10a57070
    void UnlinkTable();                                                         // 0x10a570c0
    void AddTableToDeadSymTables(Scope_t*);                                     // 0x10a57110
    void DumpDeadTables() const;                                                // 0x10a57170
    void DumpGlobalSymbols() const;                                             // 0x10a571e0
    void EnterSymbolInCurrentScope(Symbol_t*) const;                            // 0x10a05fe0
private:
    void GetCRC32ForCurrentFileWorker();                                        // 0x10a576a0
public:
    Scope_t* m_global;                                // +0x000
    Scope_t* m_cur;                                   // +0x004
    Scope_t* m_stack[0x80];                           // +0x008 scopes that have symbols, innermost at m_level
    unsigned char m_level;                            // +0x208
    unsigned char m_noLookupErrors;                   // +0x209
    unsigned char m_pad20a[2];
    unsigned int m_crc;                               // +0x20c
    Scope_t* m_dead;                                  // +0x210 dead tables, ordered by level
    SLSymbolBucket_t* m_syms;                         // +0x214 global symbol chain [C 0x10a56f90]
    MDItemVector_t* m_mdItems;                        // +0x218
    Filename* m_files;                                // +0x21c
};
typedef SymbolTableManager_t::FoundSymbol_t FoundSymbol_t;
typedef SymbolTableManager_t::Scope_t Scope_t;
typedef SymbolTableManager_t::BlockScope_t BlockScope_t;
typedef SymbolTableManager_t::ListScope_t ListScope_t;
extern SymbolTableManager_t* TheSymbolTable;          // 0x10a8a5e0 (the `this` of every manager function is folded to it)

struct PchC_s {                                       // compiler flags (see p0keys.cpp)
    int m_cbPtr;
    unsigned char m_pad04[0x3b - 4];
    bool m_clr;                                       // +0x3b
};
extern PchC_s PchC;                                   // 0x10a8b2e8
struct PchS_s { unsigned char m_pad[0xf4]; };
extern PchS_s PchS;                                   // 0x10a8a4f0
extern bool PchUFlag;                                 // 0x10a8a4e2
extern bool PchReuseCVTypes;                          // 0x10a8bccf
extern bool fEmitCallTrees;                           // 0x10a8bce5
extern unsigned short LexicalIndex;                   // 0x10a8bd18
extern List_t<Symbol_t*, 1>* pLateBreakingGlobalSymbols;   // 0x10a8bd6c
extern unsigned char Lex_level;                       // 0x10aa54e1
extern unsigned char BlockScope;                      // 0x10aa54e2
extern unsigned char SymbolLevel;                     // 0x10aa9d16
extern bool Cmd_noWorkList;                           // 0x10ab1de1
extern bool Out_funcdef;                              // 0x10ab1de3
extern int Nerrors;                                   // 0x10ab5ec0
extern int TagIsInCurrentBlock;                       // 0x10ab5edc
extern char* Input_file;                              // 0x10ab5ef0
extern DLSymbolList_t* CurrFormalList;                // 0x10ab5f20
extern Symbol_t* Current_var_being_defined;           // 0x10ab5f3c
extern Symbol_t* Current_function;                    // 0x10ab5f40
extern Symbol_t* Base_symbol;                         // 0x10ab6018
extern Id_t* g_ae80;                                  // 0x10a8ae80 the "no name" id (anonymous members are skipped)
extern unsigned int g_af64;                           // 0x10a8af64 next unique number
extern unsigned int g_af90;                           // 0x10a8af90 compiler state flags (bit 31: dumping globals; bit 9)
extern Symbol_t* g_ad54;                              // 0x10a8ad54 the void-formal symbol
extern unsigned char** g_ad48;                        // 0x10a8ad48 command-line options (+0x104, +0x109 hold warning levels)
extern bool g_b311;                                   // 0x10a8b311
extern s_dict_t* g_a644;                              // 0x10a8a644 symbols already on the work list [C 0x10a57629]

// other modules (addresses where known)
void __fastcall stoil(Symbol_t*);                                                          // 0x10a37e50
void __fastcall stoil_1(Symbol_t*, Symbol_t*);
void __fastcall StoilDefdFuncs();
void __fastcall StoilDefdFunc(Symbol_t*);
void __fastcall flush_init_1_pch_items();                                                  // 0x10a3dbc0
void __fastcall WarnUnreferencedLocalOrInlineFuncs();                                      // 0x10a3d190
void __fastcall FlushStringInits();
void __fastcall StoilSSR_REFTI();
void __fastcall OutputNV();
void __fastcall stoil_SSR_FILENAME(Filename*);
void __fastcall init_1_pch(long);
void __fastcall dump_labels();
Symbol_t* __fastcall CreateGlobalVoidFormalSymbol();
Symbol_t* __fastcall InternalSetupInit(Symbol_t*);
void __fastcall InternalSimpleInit(Symbol_t*, s_tree*, Declarator_t*, unsigned int);
s_tree* __fastcall build_snode(Symbol_t*, bool);
void __fastcall SetSegmentInfoForSym(Symbol_t*, Symbol_t*);
void __fastcall dictLocalsToGlobals_add(Symbol_t*, Symbol_t*);
char const* AsmContext();
bool __cdecl warning(int level, WarningNumber, ...);
Id_t* __fastcall GetIdForString(char const*);                                              // 0x10a06de0
Id_t* __fastcall GetIdForString(char const*, unsigned int, bool*);                         // 0x10a06d60
char* __fastcall WToUTF8(unsigned short const*, lifetime_e);                               // 0x10a09200
void __fastcall HeapIntegrityReset();                                                      // the nheapall.c checks inlined at 0x10a565aa
bool __fastcall UnreferencedFuncWarningsOn();                                              // the warning-level test inlined at 0x10a572a5
inline void* __cdecl operator new(size_t, void* p) { return p; }
/* end local declarations */

#define NEW_FILE_KEY(f) \
    do { \
        if (g_af64 > 0x7ffffffe) fatal((FatalNumber)0x37); \
        (f)->m_key ^= ((f)->m_key ^ g_af64++) & 0xffffff; \
    } while (0)

static __forceinline FoundSymbol_t* NewFound(Symbol_t* sym, Scope_t* scope)
{
    FoundSymbol_t* f = new (LIFE_3) FoundSymbol_t;
    if (!f)
        return 0;
    f->m_sym = sym;
    f->m_scope = scope;
    return f;
}

// Make `this` the innermost scope that has symbols (shared by EnterSymbol and the scope-creating functions)
static __forceinline void PushScopeIfNeeded(SymbolTableManager_t* m, Scope_t* s)
{
    if (m->m_stack[m->m_level] != s && s->HasSymbols()) {
        if (++m->m_level > 0x7f)
            fatal((FatalNumber)0x3d);
        m->m_stack[m->m_level] = s;
    }
}

// @ 0x10a56130
FoundSymbol_t* BlockScope_t::SearchScope(Id_t* id) const
{
    if (m_table) {
        for (SLSymbolBucket_t* b = m_table[id->m_bits & m_mask & 0xffff]; b; b = b->m_next) {
            if (b->m_id == id && (SYM_OF_BUCKET(b)->m_kind & 0x1f) != 4) {
                return NewFound(SYM_OF_BUCKET(b), (Scope_t*)this);
            }
        }
    }
    return 0;
}

// @ 0x10a56190
FoundSymbol_t* BlockScope_t::GetSymbol(Id_t* id) const
{
    SLSymbolBucket_t* b = m_table[id->m_bits & m_mask & 0xffff];
    for (;; b = b->m_next) {
        if (!b)
            return 0;
        if (id == b->m_id && (SYM_OF_BUCKET(b)->m_kind & 0x1f) != 4)
            break;
    }
    return NewFound(SYM_OF_BUCKET(b), (Scope_t*)this);
}

// @ 0x10a561f0
SLSymbolBucket_t** BlockScope_t::FindPointerToBucket(SLSymbolBucket_t* target) const
{
    SLSymbolBucket_t** link = &m_table[target->m_id->m_bits & m_mask & 0xffff];
    SLSymbolBucket_t* b = *link;
    do {
        if (b == target)
            return link;
        link = &b->m_next;
        b = *link;
    } while (b);
    return 0;
}

// Finds the member of a tag symbol (a struct/union with members) named id; the inline assembler's `.member`
static Symbol_t* FindAsmMember(Symbol_t* tag, Id_t* id)
{
    Symbol_t* m = SYM_OF_BUCKET(tag->m_members->m_head);
    for (;;) {
        if (m->m_bucket.m_id != g_ae80 && id == m->m_bucket.m_id)
            return m;
        if (!m->m_bucket.m_next)
            return 0;
        m = SYM_OF_BUCKET(m->m_bucket.m_next);
    }
}

// @ 0x10a56230
void BlockScope_t::AsmFindMember(Id_t* id, Symbol_t*& result) const
{
    if (!m_table || m_mask == (unsigned int)-1)
        return;
    unsigned int i = 0;
    do {
        for (SLSymbolBucket_t* b = m_table[i]; b; b = b->m_next) {
            Symbol_t* s = SYM_OF_BUCKET(b);
            if ((s->m_kind & 0x1f) == 4 && (s->m_type->m_flags & 0x400) && s->m_members) {
                Symbol_t* found = FindAsmMember(s, id);
                if (found) {
                    if (found != result && result != 0)
                        error((ErrorNumber)0x96a, id, AsmContext());
                    SymbolLevel = m_level;
                    result = found;
                }
            }
        }
        ++i;
    } while (i < m_mask + 1);
}

// @ 0x10a56310
void BlockScope_t::EnterSymbol(Symbol_t* sym)
{
    bool inner = m_level != 0 && m_level <= 0xf7;
    sym->m_f2 = (sym->m_f2 & ~2) | (inner ? 2 : 0);
    if (!m_table) {
        m_table = (SLSymbolBucket_t**)SymPoolAlloc((m_mask + 1) * 4);
        PushScopeIfNeeded(TheSymbolTable, this);
    }
    AddSymbol(sym);
}

// A deferred symbol while dumping a block scope: types and tags go out after the symbols that use them
struct Deferred_t {
    SLSymbolBucket_t* m_bucket;
    Deferred_t* m_next;
    Deferred_t* m_prev;
};
static __forceinline bool Deferrable(Symbol_t* s)
{
    unsigned int k = s->m_kind & 0x1f;
    return (k == 4 || k == 5 || (k == 10 && (s->m_sc & 7) == 7)) && !(s->m_f1 & 0x80) && !(s->m_f3 & 3);
}

// @ 0x10a563b0
void BlockScope_t::DumpSymbols() const
{
    if (Nerrors != 0)
        return;
    Lex_level = m_level;
    if (Lex_level != 0)
        stoil_1(0, 0);
    if (!m_table)
        return;
    Deferred_t sentinel;
    sentinel.m_bucket = 0;
    Deferred_t* head = &sentinel;                    // first deferred symbol, or the sentinel when none
    Deferred_t* tail = &sentinel;
    int count = 0;
    if (m_mask != (unsigned int)-1) {
        unsigned int i = 0;
        do {
            for (SLSymbolBucket_t* b = m_table[i]; b; b = b->m_next) {
                Symbol_t* s = SYM_OF_BUCKET(b);
                if (!PchReuseCVTypes && Deferrable(s)) {
                    Deferred_t* d = (Deferred_t*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(sizeof(Deferred_t));
                    d->m_next = &sentinel;
                    if (tail == &sentinel)
                        tail = d;
                    d->m_prev = tail;
                    d->m_prev->m_next = d;
                    d->m_bucket = b;
                    if (head == &sentinel)
                        head = d;
                    tail = d;
                    ++count;
                } else {
                    stoil(s);
                    if (g_af90 & 0x80000000)
                        HeapIntegrityReset();
                }
            }
            ++i;
        } while (i < m_mask + 1);
    }
    bool done = false;
    while (count != 0 && !done) {
        done = true;
        Deferred_t* d = head;
        while (d != &sentinel) {
            Symbol_t* s = SYM_OF_BUCKET(d->m_bucket);
            if (Deferrable(s)) {
                d = d->m_next;
            } else {
                done = false;
                stoil(s);
                Deferred_t* next = d->m_next;
                d->m_prev->m_next = next;
                d->m_next->m_prev = d->m_prev;
                if (d == head)
                    head = next;
                --count;
                d = next;
                if (g_af90 & 0x80000000)
                    HeapIntegrityReset();
            }
        }
    }
}

// @ 0x10a566a0
FoundSymbol_t* ListScope_t::SearchScope(Id_t* id) const
{
    if (m_list) {
        for (SLSymbolBucket_t* b = m_list->m_head; b; b = b->m_next) {
            if (b->m_id == id && (SYM_OF_BUCKET(b)->m_kind & 0x1f) != 4)
                return NewFound(SYM_OF_BUCKET(b), (Scope_t*)this);
        }
    }
    return 0;
}

// @ 0x10a56700
FoundSymbol_t* ListScope_t::GetSymbol(Id_t* id) const
{
    SLSymbolBucket_t* b = m_list->m_head;
    for (;; b = b->m_next) {
        if (!b)
            return 0;
        if (b->m_id == id && (SYM_OF_BUCKET(b)->m_kind & 0x1f) != 4)
            break;
    }
    return NewFound(SYM_OF_BUCKET(b), (Scope_t*)this);
}

// @ 0x10a56750
SLSymbolBucket_t** ListScope_t::FindPointerToBucket(SLSymbolBucket_t*) const
{
    C1_ASSERT(0, 0x667);
    return 0;
}

// @ 0x10a56770
void ListScope_t::EnterSymbol(Symbol_t* sym)
{
    sym->m_f2 |= 2;
    DLSymbolList_t* old = m_list;
    AddSymbol(sym);
    if (!old)
        PushScopeIfNeeded(TheSymbolTable, this);
}

// @ 0x10a567e0
void ListScope_t::DumpSymbols() const
{
    if (Nerrors != 0)
        return;
    Lex_level = m_level;
    stoil_1(0, 0);
    SLSymbolBucket_t* b = m_list ? m_list->m_head : 0;
    std::vector<Symbol_t*, stl::STLAlloc_t<Symbol_t*, 3>> v;
    v.m_first = 0;
    v.m_last = 0;
    v.m_end = 0;
    v.reserve(0);                                     // [I] the original's count is in a register we cannot see
    for (; b; b = b->m_next) {
        Symbol_t* s = SYM_OF_BUCKET(b);
        if (!v.m_first || (unsigned int)(v.m_end - v.m_first) <= (unsigned int)(v.m_last - v.m_first))
            v._Insert_n(v.m_last, &s);
        else
            *v.m_last++ = s;
    }
    for (Symbol_t** p = v.m_last; p != v.m_first; --p)
        stoil(p[-1]);
}

// @ 0x10a568c0
void ListScope_t::AsmFindMember(Id_t* id, Symbol_t*& result) const
{
    for (SLSymbolBucket_t* b = m_list->m_head; b; b = b->m_next) {
        Symbol_t* s = SYM_OF_BUCKET(b);
        if ((s->m_kind & 0x1f) == 4 && (s->m_type->m_flags & 0x400) && s->m_members) {
            Symbol_t* found = FindAsmMember(s, id);
            if (found) {
                if (result)
                    error((ErrorNumber)0x96a, id, AsmContext());
                SymbolLevel = m_level;
                result = found;
            }
        }
    }
}

// @ 0x10a56970
// regs: this edi
SymbolTableManager_t::SymbolTableManager_t()
{
    m_level = 0;
    m_noLookupErrors = 0;
    m_dead = 0;
    m_syms = 0;
    m_files = 0;
    void* mem = SymPoolAlloc(sizeof(BlockScope_t));
    BlockScope_t* g = mem ? new (mem) BlockScope_t(0, 0x3ff, 0) : 0;
    m_global = g;
    g->m_table = (SLSymbolBucket_t**)SymPoolAlloc((g->m_mask + 1) * 4);
    m_cur = m_global;
    m_stack[0] = m_global;
    m_crc = 0;
    if (PchC.m_clr) {
        MDItemVector_t* v = (MDItemVector_t*)HeapManager::ActiveHeaps[LIFE_0].AllocEven(0x10);
        if (v) {
            v->m_first = 0;
            v->m_last = 0;
            v->m_end = 0;
        }
        m_mdItems = v;
        v->reserve(0x80);
    }
}

// @ 0x10a56ac0
// regs: this esi
void SymbolTableManager_t::AddLocalScope()
{
    void* mem = HeapManager::ActiveHeaps[LIFE_2].AllocEven(0x20);
    BlockScope_t* s = 0;
    if (mem) {
        s = new (mem) BlockScope_t(BlockScope, 0xf, LexicalIndex);
        s->m_creator = m_cur;
        s->m_table = 0;
    }
    s->m_up = m_cur;
    s->m_dead = m_cur;
    m_cur = s;
    PushScopeIfNeeded(this, s);
}

// @ 0x10a56b50
// regs: this edi
void SymbolTableManager_t::AddFormalsScope(DLSymbolList_t* list)
{
    void* mem = HeapManager::ActiveHeaps[LIFE_2].AllocEven(0x18);
    ListScope_t* s = mem ? new (mem) ListScope_t(list) : 0;
    if (list)
        CurrFormalList = list;
    s->m_up = m_cur;
    s->m_dead = m_cur;
    m_cur = s;
    PushScopeIfNeeded(this, s);
}

// @ 0x10a56be0
// regs: this esi
DLSymbolList_t* SymbolTableManager_t::RemoveFormalsScope()
{
    Scope_t* s = m_cur;
    if (s->m_level != 1)
        return 0;
    DLSymbolList_t* list = ((ListScope_t*)s)->m_list;
    if (s->HasSymbols()) {
        if (m_cur != m_stack[m_level])
            fatal((FatalNumber)0x1fa);
        m_stack[m_level] = 0;
        --m_level;
    }
    m_cur = m_cur->m_up;
    return list;
}

// @ 0x10a56c40
// regs: this ebx, d eax
FoundSymbol_t* SymbolTableManager_t::InSpecialScope(Declarator_t* d) const
{
    Id_t* id = d->m_id;
    if (BlockScope == 2 && m_cur->m_level != 1) {
        SLSymbolBucket_t* b = CurrFormalList ? CurrFormalList->m_head : 0;
        for (; b; b = b->m_next) {
            if (b->m_id == id) {
                error((ErrorNumber)0x822, id);
                FoundSymbol_t* f = new (LIFE_3) FoundSymbol_t;
                if (!f)
                    return 0;
                f->m_sym = d->MakeSymbol(LIFE_0);
                f->m_scope = 0;
                return f;
            }
        }
    }
    if ((d->m_class0 & 7) == 1) {
        FoundSymbol_t* g = m_global->SearchScope(id);
        Symbol_t* old = g ? g->m_sym : 0;
        unsigned int k = old ? (old->m_kind & 0x1f) : 4;
        if (old && k != 4 && (k == 0 || k > 0xe || k == 5 || (old->m_sc & 7) != 7)) {
            unsigned int saved = (g_af90 >> 9) & 1;
            g_af90 |= 0x200;
            if (d->Redefined((Symbol_t*)id)) {
                g_af90 = g_af90 ^ ((saved << 9) ^ g_af90) & 0x200;
            } else {
                Symbol_t* s = d->MakeSymbol(LIFE_0);
                g_af90 = g_af90 ^ ((saved << 9) ^ g_af90) & 0x200;
                s->m_key = s->m_key ^ (old->m_key ^ s->m_key) & 0xffffff;
                s->m_type = old->m_type;
                s->m_f4 = s->m_f4 ^ (s->m_f4 ^ old->m_f4) & 4;
                if ((old->m_sc >> 0x16) & 1)
                    SetSegmentInfoForSym(s, old);     // the original first looks the segment up in a dictionary
                s->m_f4 = s->m_f4 ^ (s->m_f4 ^ old->m_f4) & 1;
                m_cur->EnterSymbol(s);
                if ((old->m_kind & 0x1f) == 6) {
                    s->m_sc = (s->m_sc & 0xfffffff9) | 1;
                    s->m_kind = (s->m_kind & 0xe6) | 6;
                    s->SetIntrinsicInfo(old->GetIntrinsicInfo());
                }
                if (!fEmitCallTrees)
                    s->IncrementRefCount();
                s->m_f1 |= 2;
                old->m_f1 &= 0xfd;
                dictLocalsToGlobals_add(s, old);
                return NewFound(s, 0);
            }
        }
    }
    return 0;
}

// @ 0x10a56e20
// regs: this esi
FoundSymbol_t* SymbolTableManager_t::GetSymbol(Id_t* id) const
{
    unsigned char lvl = m_level;
    for (;;) {
        FoundSymbol_t* f = m_stack[lvl]->GetSymbol(id);
        if (f)
            return f;
        if (lvl == 0)
            return 0;
        --lvl;
    }
}

// @ 0x10a56e50
// regs: path eax
Filename* SymbolTableManager_t::PutNewFileNameSymbolWithNormalizedId(unsigned char* path, Id_t* normId)
{
    Id_t* persist = Filename::GetPersistIdForFileName(path);
    Filename* f = (Filename*)HeapManager::ActiveHeaps[LIFE_0].AllocEven(0x34);
    if (f) {
        f->m_id = persist;
        f->m_kind = 0x17;
        NEW_FILE_KEY(f);
    }
    f->m_normId = normId;
    f->m_pathId = GetIdForString((char const*)path);
    if (TheSymbolTable->m_files)
        f->m_next = TheSymbolTable->m_files;
    TheSymbolTable->m_files = f;
    return f;
}

// @ 0x10a56ee0
// regs: this eax, id ecx
Filename* SymbolTableManager_t::GetFileNameSymbolByNormalizedId(Id_t* normId)
{
    for (Filename* f = TheSymbolTable->m_files; f; f = f->m_next)
        if (f->m_normId == normId)
            return f;
    return 0;
}

// @ 0x10a56f00
// regs: path eax, this ebp
Filename* SymbolTableManager_t::GetFileNameSymbol(unsigned char* path)
{
    unsigned int len = (unsigned int)strlen((char const*)path);
    if (len > 0x30a)
        fatal_varargs(FATAL_OPEN, path);
    bool isNew;
    Id_t* id = GetIdForString((char const*)path, len, &isNew);
    if (!isNew) {
        for (Filename* f = m_files; f; f = f->m_next)
            if (f->m_id == id)
                return f;
    }
    Filename* f = (Filename*)HeapManager::ActiveHeaps[LIFE_0].AllocEven(0x34);
    if (f)
        new (f) Filename(id);
    if (m_files)
        f->m_next = m_files;
    m_files = f;
    return f;
}

// @ 0x10a56f90
// regs: id edi, this [esp+4]
Symbol_t* SymbolTableManager_t::GetSegment(Id_t* id) const
{
    if (strlen(id->m_name) > 0x7f)
        id->m_name[0x7f] = '\0';
    SLSymbolBucket_t* b = m_syms;
    if (b && !((id->m_bits >> 0x16) & 1)) {
        do {
            if (b->m_id == id && (SYM_OF_BUCKET(b)->m_kind & 0x1f) != 4)
                return SYM_OF_BUCKET(b);
            b = b->m_next;
        } while (b);
    }
    return 0;
}

// @ 0x10a57000
// regs: sym eax, id esi
Symbol_t* __fastcall SymbolTableManager_t::AsmLookMember(Symbol_t* sym, Id_t* id)
{
    if (sym) {
        for (;;) {
            if (sym->m_bucket.m_id != g_ae80 && id == sym->m_bucket.m_id)
                return sym;
            if (!sym->m_bucket.m_next)
                break;
            sym = SYM_OF_BUCKET(sym->m_bucket.m_next);
            if (!sym)
                return 0;
        }
    }
    return 0;
}

// @ 0x10a57030
// regs: this esi
Symbol_t* SymbolTableManager_t::AsmFindMember(Id_t* id) const
{
    Symbol_t* result = 0;
    unsigned char lvl = m_level;
    for (;;) {
        m_stack[lvl]->AsmFindMember(id, result);
        if (lvl == 0)
            break;
        --lvl;
    }
    return result;
}

// @ 0x10a57070
// regs: this esi, id edi
FoundSymbol_t* SymbolTableManager_t::GetTag(Id_t* id)
{
    if (id && !((id->m_bits >> 0x16) & 1)) {
        unsigned char lvl = m_level;
        for (;;) {
            FoundSymbol_t* f = m_stack[lvl]->SearchScopeForTag(id);
            if (f) {
                TagIsInCurrentBlock = (lvl == m_level);
                return f;
            }
            if (lvl == 0)
                break;
            --lvl;
        }
        TagIsInCurrentBlock = 0;
    }
    return 0;
}

// @ 0x10a570c0
// regs: this esi
void SymbolTableManager_t::UnlinkTable()
{
    if (m_cur->HasSymbols()) {
        if (m_cur != m_stack[m_level])
            fatal((FatalNumber)0x1fa);
        m_stack[m_level] = 0;
        --m_level;
    }
    m_cur = m_cur->m_up;
}

// @ 0x10a57110
// regs: this ebx, s esi
void SymbolTableManager_t::AddTableToDeadSymTables(Scope_t* s)
{
    if (!s)
        return;
    Scope_t* p = m_dead;
    Scope_t* prev = 0;
    if (p) {
        // first node deeper than s, then on to the first one created inside s (or the end)
        while (s->m_level >= p->m_level) {
            prev = p;
            p = p->m_dead;
            if (!p)
                goto insert;
        }
        for (;;) {
            if (p->m_creator == s)
                break;
            prev = p;
            p = p->m_dead;
            if (!p)
                break;
        }
insert:
        if (prev) {
            prev->m_dead = s;
            *(Scope_t**)&prev->m_up = 0;
            s->m_dead = p;
            s->m_up = 0;
            return;
        }
    }
    m_dead = s;
    s->m_dead = p;
    s->m_up = 0;
}

// @ 0x10a57170
// regs: this edi
void SymbolTableManager_t::DumpDeadTables() const
{
    if (Out_funcdef)
        return;
    Lex_level = 1;
    dump_labels();
    Scope_t* s = m_dead;
    if (!s) {
        Lex_level = 1;
        stoil_1(0, 0);
        Lex_level = 2;
        stoil_1(0, 0);
    } else {
        do {
            s->DumpSymbols();
            s = s->m_dead;
        } while (s);
    }
    if (m_global)
        stoil_1(0, 0);
}

// stoil_1(0, ...) with the Lex_level set flushes the pending output of that level
// @ 0x10a571e0
// regs: this eax
void SymbolTableManager_t::DumpGlobalSymbols() const
{
    Lex_level = 0;
    if (Nerrors != 0) {
        Lex_level = 0;
        return;
    }
    if (m_mdItems) {
#ifndef C1_SKIP_LONG_NAMES
        std::for_each(std::_Vector_iterator<MDWorkListItem*, stl::STLAlloc_t<MDWorkListItem*, 0>>(m_mdItems->m_first),
                      std::_Vector_iterator<MDWorkListItem*, stl::STLAlloc_t<MDWorkListItem*, 0>>(m_mdItems->m_last),
                      std::mem_fun_t<void, MDWorkListItem>(&MDWorkListItem::UpdateForPchUse));
#else
        for (MDWorkListItem** p = m_mdItems->m_first; p != m_mdItems->m_last; ++p)
            (*p)->UpdateForPchUse();
#endif
        if (Nerrors != 0)
            return;
    }
    for (SLSymbolBucket_t* b = m_syms; b; b = b->m_next)
        stoil(SYM_OF_BUCKET(b));
    g_af90 |= 0x80000000;
    StoilDefdFuncs();
    if (!WorkList_t::m_usingWorkList || Cmd_noWorkList) {
        m_global->DumpSymbols();
    } else {
        while (WorkList_t::workListItems.m_top) {
            stack_T<WorkListItem*, 0>::node_t* n = WorkList_t::workListItems.m_top;
            WorkListItem* item = n->m_item;
            WorkList_t::workListItems.m_top = n->m_next;
            if (!item)
                break;
            item->DoTheWork();
        }
        flush_init_1_pch_items();
        if (UnreferencedFuncWarningsOn())
            WarnUnreferencedLocalOrInlineFuncs();
    }
    g_af90 &= 0x7fffffff;
    if (pLateBreakingGlobalSymbols) {
        List_t<Symbol_t*, 1>::node_t* sentinel = pLateBreakingGlobalSymbols->m_sentinel;
        for (List_t<Symbol_t*, 1>::node_t* n = sentinel->m_next; n != pLateBreakingGlobalSymbols->m_sentinel; n = n->m_next)
            stoil(n->m_val);
        pLateBreakingGlobalSymbols = 0;
    }
    for (SLSymbolBucket_t* b = m_syms; b; b = b->m_next) {
        Symbol_t* s = SYM_OF_BUCKET(b);
        if (s->m_init) {
            stoil(s->m_init);
            s_tree* t = build_snode(s, false);
            Symbol_t* var = InternalSetupInit(s);
            Current_var_being_defined = var;
            if (var)
                InternalSimpleInit(var, 0, (Declarator_t*)t, 0);
            Base_symbol = 0;
            if (g_af90 & 0x400000) {
                g_af90 &= ~0x400000u;
                var->m_f3 &= 0xf7;
            }
            FlushStringInits();
            if (Lex_level != 0 && var)
                var->m_f3 &= 0xfc;
            Current_var_being_defined = 0;
        }
    }
    StoilSSR_REFTI();
    OutputNV();
    stoil_1(0, 0);
}

// @ 0x10a57450
void WorkListSymbol::DoTheWork()
{
    Symbol_t* sym = m_sym;
    unsigned int k = sym->m_kind & 0x1f;
    if ((k == 7 || k == 8) && sym->m_x28) {
        StoilDefdFunc(sym);
        return;
    }
    stoil(sym);
    if ((m_sym->m_kind & 0x1f) == 10 && m_sym->m_work)
        addSymsToWorkList(*(stack_T<WorkListItem*, 0>*)m_sym->m_work);
    if ((m_sym->m_f3 & 8) && g_a500) {
        long v;
        if (g_a500->ValueAtKey(m_sym, &v))
            init_1_pch(v);
    }
}

// @ 0x10a574d0
void WorkListSymbol::AddToWorkList()
{
    if (WorkList_t::m_usingWorkList && !(m_sym->m_kind & 0x20)) {
        if (WorkList_t::MightAddToWorkList_helper(m_sym)) {
            m_sym->m_kind |= 0x20;
            m_sym->m_f1 &= 0xfd;
            WorkList_t::workListItems.push(this);
        }
    }
}

// @ 0x10a57520
void WorkListCBString::DoTheWork()
{
    if (g_a500) {
        long v;
        if (g_a500->ValueAtKey(m_sym, &v))
            init_1_pch(v);
    }
}

// @ 0x10a57550
void WorkListFilename::DoTheWork()
{
    stoil_SSR_FILENAME((Filename*)m_sym);
}

// @ 0x10a57560
void WorkListFilename::AddToWorkList()
{
    if (WorkList_t::m_createWorklistEnabled_PCH) {
        stack_T<WorkListItem*, 0>* fnItems = (stack_T<WorkListItem*, 0>*)((char*)Current_function->m_x28 + 0x10);
        fnItems->push(this);
    }
    Filename* f = (Filename*)m_sym;
    if (!(f->m_unk05[0] & 2)) {
        f->m_unk05[0] |= 2;
        f->m_unk05[0] &= 0xfe;
        WorkList_t::workListItems.push(this);
    }
}

// @ 0x10a575d0
// regs: sym eax
bool __fastcall WorkList_t::MightAddToWorkList_helper(Symbol_t* s)
{
    unsigned int k = s->m_kind & 0x1f;
    if (k != 0xb && (k == 0 || k > 3)) {
        if (!(s->m_f2 & 2))
            return true;
        int sc = ((int)s->m_sc << 29) >> 29;
        if (sc > 0 && sc < 4) {
            unsigned char f3 = s->m_f3;
            if (!(f3 & 0x40)) {
                if (!g_b311 || !(f3 & 0x10))
                    return DictValueAtKey(g_a644, s) == 0;
                if (!(s->m_kind & 0x20))
                    AddCBStringToWorkList(s);
            }
        }
    }
    return false;
}

// @ 0x10a57640
// regs: stack esi
void __fastcall addSymsToWorkList(stack_T<WorkListItem*, 0>& stack)
{
    for (;;) {
        stack_T<WorkListItem*, 0>::node_t* n = stack.m_top;
        if (!n)
            return;
        stack.m_top = n->m_next;
        if (!n->m_item)
            break;
        n->m_item->AddToWorkList();
    }
}

// @ 0x10a57660
void MDLocalFuncDeclWorkItem::DoTheWork()
{
    if (WorkList_t::m_usingWorkList && !(m_sym->m_kind & 0x20)) {
        if (WorkList_t::MightAddToWorkList_helper(m_sym)) {
            WorkList_t::AddToWorkList(m_sym);
            return;
        }
    }
    stoil(m_sym);
}

// @ 0x10a576a0
void SymbolTableManager_t::GetCRC32ForCurrentFileWorker()
{
    unsigned long sig = 0xffffffff;
    DWORD n = 0;
    GetComputerNameW(0, &n);
    DWORD cb = (n + 4 + (n + 1)) & ~3u;
    n = n + 1;
    LPWSTR name = (LPWSTR)HeapManager::ActiveHeaps[LIFE_3].AllocEven(cb);
    if (GetComputerNameW(name, &n)) {
        char* s = WToUTF8((unsigned short const*)name, LIFE_3);
        sig = SigForPbCb((unsigned char const*)s, (unsigned long)strlen(s), sig);
    }
    Id_t* file = Filename::GetNormalizedIdForFileName((unsigned char*)Input_file);
    sig = SigForPbCb((unsigned char const*)file->m_name, (unsigned long)strlen(file->m_name), sig);
    sig = SigForPbCb((unsigned char const*)&PchUFlag, 1, sig);
    m_crc = sig;
}

#ifndef C1_SKIP_LONG_NAMES
// The std::vector of MDWorkListItem* and its helpers are instantiated here (their mangled names exceed what
// tools/msvc.py can pass to the linker: build with /DC1_SKIP_LONG_NAMES to leave these out).

// @ 0x10a57770
// regs: this ecx; the count is folded to 0x80
template<class T, class A> void std::vector<T, A>::reserve(unsigned int n)
{
    if (!m_first || (unsigned int)(m_end - m_first) < n) {
        T* p = (T*)HeapManager::ActiveHeaps[LIFE_0].AllocEven(n * sizeof(T));
        // the original wraps the copy in try/catch(...) { throw; } (Catch@10a57823); c1 is built without /EH
        _Uninit_copy(std::_Vector_iterator<T, A>(m_first), std::_Vector_iterator<T, A>(m_last), p);
        unsigned int size = m_first ? (unsigned int)(m_last - m_first) : 0;
        m_end = p + n;
        m_last = p + size;
        m_first = p;
    }
}
template void std::vector<MDWorkListItem*, stl::STLAlloc_t<MDWorkListItem*, 0>>::reserve(unsigned int);

// @ 0x10a57830
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
bool Dictionary<K, V, B, H, Impl>::ValueAtKey(K key, V* out)
{
    B* b = this->m_buckets[((unsigned int)key * 0x19660d + 0x3c6ef35f) % this->m_nBuckets];
    if (!b)
        return false;
    while (key != b->m_key) {
        b = b->m_next;
        if (!b)
            return false;
    }
    *out = b->m_val;
    return true;
}
template bool PchInitDict_t::ValueAtKey(Symbol_t*, long*);

// @ 0x10a57880
template<class It, class Fn> Fn __fastcall std::for_each(It first, It last, Fn f)
{
    for (; first.m_p != last.m_p; ++first.m_p)
        f(*first.m_p);
    return f;
}
template std::mem_fun_t<void, MDWorkListItem> __fastcall std::for_each(
    std::_Vector_iterator<MDWorkListItem*, stl::STLAlloc_t<MDWorkListItem*, 0>>,
    std::_Vector_iterator<MDWorkListItem*, stl::STLAlloc_t<MDWorkListItem*, 0>>,
    std::mem_fun_t<void, MDWorkListItem>);

// @ 0x10a578c0
template<class It, class P, class A> P* __fastcall std::_Uninit_copy(It first, It last, P* dest)
{
    for (; first.m_p != last.m_p; ++first.m_p) {
        if (dest)
            *dest = *first.m_p;
        ++dest;
    }
    return dest;
}
// the vcall thunk ??_9MDWorkListItem@@$BA@AE (0x10a57940, `jmp [eax]`) is generated for &MDWorkListItem::UpdateForPchUse
#endif

// @ 0x10a57950
// regs: sym eax
void __fastcall WorkList_t::AddCBStringToWorkList(Symbol_t* s)
{
    s->m_kind |= 0x20;
    WorkListCBString* w = new (LIFE_1) WorkListCBString;
    if (w)
        w->m_sym = s;
    workListItems.push(w);
}

// @ 0x10a579a0
// regs: this eax
Filename::Filename(Id_t* id)
{
    m_id = id;
    m_kind = 0x17;
    NEW_FILE_KEY(this);
}

// @ 0x10a579e0
bool BlockScope_t::HasSymbols() const
{
    return m_table != 0;
}

// @ 0x10a579e0
bool ListScope_t::HasSymbols() const
{
    return m_list != 0;
}

// @ 0x10a579f0
FoundSymbol_t* ListScope_t::SearchScopeForTag(Id_t* id) const
{
    if (m_list) {
        for (SLSymbolBucket_t* b = m_list->m_head; b; b = b->m_next) {
            if (b->m_id == id && (SYM_OF_BUCKET(b)->m_kind & 0x1f) == 4)
                return NewFound(SYM_OF_BUCKET(b), (Scope_t*)this);
        }
    }
    return 0;
}

// @ 0x10a57a50
void ListScope_t::AddSymbol(Symbol_t* sym)
{
    if (!m_list) {
        bool inBlock = BlockScope != 0;
        DLSymbolList_t* l = (DLSymbolList_t*)SymPoolAlloc(sizeof(DLSymbolList_t));
        if (l) {
            l->m_flags = -(unsigned int)inBlock & 2;
            l->m_head = 0;
            l->m_tail = 0;
        }
        m_list = l;
    }
    SLSymbolBucket_t* b = &sym->m_bucket;
    DLSymbolList_t* l = m_list;
    b->m_next = 0;
    if (l->m_tail) {
        if (!g_ad54)
            g_ad54 = CreateGlobalVoidFormalSymbol();
        if (SYM_OF_BUCKET(l->m_tail) != g_ad54) {
            l->m_tail->m_next = b;
            l->m_tail = b;
            return;
        }
    }
    l->m_head = b;
    l->m_tail = b;
}

// @ 0x10a57af0
FoundSymbol_t* BlockScope_t::SearchScopeForTag(Id_t* id) const
{
    if (m_table) {
        for (SLSymbolBucket_t* b = m_table[id->m_bits & m_mask & 0xffff]; b; b = b->m_next) {
            if (b->m_id == id && (SYM_OF_BUCKET(b)->m_kind & 0x1f) == 4) {
                FoundSymbol_t* f = NewFound(SYM_OF_BUCKET(b), (Scope_t*)this);
                return f;
            }
        }
    }
    if (m_level != 2)
        return 0;
    return m_up->SearchScopeForTag(id);               // a function's outermost block also sees the formals' tags
}

// @ 0x10a57b70
void BlockScope_t::AddSymbol(Symbol_t* sym)
{
    unsigned int i = sym->m_bucket.m_id->m_bits & m_mask & 0xffff;
    sym->m_bucket.m_next = m_table[i];
    m_table[i] = &sym->m_bucket;
}
