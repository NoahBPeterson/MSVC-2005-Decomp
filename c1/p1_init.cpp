// p1_init.obj: initializer processing (static data records and auto initialisation code). Status: src/c1/p1_init.md.
//
// An initialiser is walked with a stack of `istr` records (In_stack, 32 deep): one per brace level / aggregate being
// filled. push_init descends into the next sub-object, pop_init climbs back out and advances to the next member;
// do_init consumes one expression. For statics the expressions go to data_records (the object file's data), for
// autos they become assignment trees (init_auto1, field_var_init, init_scalar). Bitfields are collected in
// Last_value and flushed by emit_end_of_bitfield. Base_offset is how many bytes of the object are initialised so far.
#include "c1.h"

#define C1_FILE "p1_init.c"

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class Declarator_t;
class ExtendedTree_t;
class SLSymbolBucket_t;
struct Id_t;
struct s_tree;
struct istr;
union u_ivalue;

enum e_token_t { };
enum OPTYPE { };
enum PRAGMA_TYPE { };
enum WarningNumber { };
enum GlobalObjectLifetimeKind_t { GOLK_0 = 0, GOLK_1 = 1 };

// messages (numbers are the original's; names ours)
#define ERR(n) ((ErrorNumber)(n))
#define WARN(n) ((WarningNumber)(n))
bool __cdecl warning(int level, WarningNumber, ...);                                      // 0x10a50aa0
void __cdecl ExtensionUse(WarningNumber, ErrorNumber, ...);                               // 0x10a2ac90

struct u_value {                                     // a constant's value (C_value: +0 low, +4 high)
    long m_lo;
    long m_hi;
};
extern u_value C_value;                                                                    // 0x10ab5ef8

// A symbol's kind is the low 5 bits of byte 0; kinds 1..14 except 5 are the data-like ones.
#define SYMKIND(s) ((s)->m_kind & 0x1f)
#define IS_DATAKIND(k) ((k) >= 1 && (k) <= 0xe && (k) != 5)
#define SK_FIELD 2                                   // a struct/union member
#define SK_FUNC7 7
#define SK_FUNC8 8
#define SK_SEGMENT 14
#define SK_OBJECT 10
// Symbol_t::m_sclass: bits 0-2 are the storage class, read signed
#define SC3(f) (((int)((f) << 29)) >> 29)

// Type_t::m_flags
#define TF_DERIVED 0x100
#define TF_KINDMASK 0x10f
#define TF_FUNCTION 0x101
#define TF_ARRAY 0x103
#define TF_AGGR_A 0x106                              // struct/union style derived kinds that take braces
#define TF_AGGR_B 0x102

class Type_t {                                       // 0x14 bytes, hash-consed
public:
    unsigned short m_flags;                          // +0x00
    unsigned short m_bits;                           // +0x02 qualifiers (low 5 bits of the low byte: call kind; 0x20 const)
    Type_t const* m_sub;                             // +0x04 element / pointed-to type
    unsigned long m_info;                            // +0x08 array length; tag symbol for classes
    unsigned long m_x0c;
    unsigned long m_x10;

    Type_t const* getFirstNonArrayType() const;                                // 0x10a05e40
    Type_t const* getMostBasicType() const;                                    // 0x10a05e80
    bool isPointer() const;                                                    // 0x10a24650
    bool isBased() const;                                                      // 0x10a218b0
    bool isSingleIndirection() const;                                          // 0x10a2dfb0
    unsigned long getSizeofBasicType() const;
    unsigned long getSizeof() const;                                           // 0x10a319a0
    unsigned long getSizeofAllocation() const;                                 // 0x10a31ac0
    bool isConstExtendedIntegral() const;                                      // 0x10a30ca0
    bool isCLRcall() const;                                                    // 0x10a30ce0
};
C1_SIZE(Type_t, 0x14);

// "Is not a plain scalar": flags 0x30, 0x200, 0x800, or a derived kind 0x106/0x102 (is_scalar's test)
#define TYPE_BRACED(f) (((f) & 0x30) || ((f) >> 9 & 1) || ((f) >> 11 & 1) || \
                        (((f) & TF_DERIVED) && (((f) & TF_KINDMASK) == TF_AGGR_A || ((f) & TF_KINDMASK) == TF_AGGR_B)))

struct s_tree {                                      // an expression node, 0x18 bytes from the lifetime heaps
    unsigned short m_op;                             // +0x00
    unsigned char m_pad2[2];
    unsigned char m_f4;                              // +0x04 bit 5 (0x20): handed to the walker
    unsigned char m_f5;                              // +0x05 bits 1..3: ValueSize
    unsigned char m_kind;                            // +0x06 low 3 bits: 2 operator, 3 constant, 5 string; 0x80 zero/flag
    unsigned char m_f7;                              // +0x07 bit 1: extended tree
    Type_t const* m_type;                            // +0x08
    s_tree* m_last;                                  // +0x0c argument lists: the last argument
    union {
        struct { s_tree* m_left; s_tree* m_right; };                // +0x10, +0x14
        struct { unsigned long m_lo; unsigned long m_hi; };         // constants
        struct { void* m_chars; unsigned short m_cb; unsigned char m_wide; unsigned char m_pad17; };   // strings
    };
};
C1_SIZE(s_tree, 0x18);
#define TK_MASK 7
#define TK_OP 2
#define TK_CONST 3
#define TK_STRING 5

// What a node of a symbolic address names (is_symbolic's out parameter)
struct s_symbolic_value {
    long m_x0;
    Symbol_t* m_sym;                                 // +0x04
};

class SLSymbolBucket_t {                             // a symbol's slot in its scope's list: points at Symbol_t +8
public:
    Id_t* m_id;                                      // +0x00 (symbol +0x08)
    SLSymbolBucket_t* m_next;                        // +0x04 (symbol +0x0c)
    unsigned long m_x08;
    Type_t const* m_type;                            // +0x10 (symbol +0x18)
    unsigned char m_x14[8];
    unsigned long m_offset;                          // +0x1c (symbol +0x24)
    Symbol_t* sym() { return (Symbol_t*)((char*)this - 8); }
    unsigned char kind() const { return ((unsigned char const*)this)[-8] & 0x1f; }
    unsigned char b4() const { return ((unsigned char const*)this)[-4]; }
};

struct InitIter {                                    // 0x0c bytes from LIFE_1: where a struct's member walk is
    int m_x0;
    SLSymbolBucket_t* m_cur;                         // +0x04
    SLSymbolBucket_t* m_first;                       // +0x08
    InitIter() : m_x0(1), m_cur(0), m_first(0) {}
};

class Symbol_t {                                     // variable size (sizeSymAlloc[kind])
    LTCG_ROOTS;
    friend int __fastcall IsStaticInit(Symbol_t*, s_tree**, bool);
public:
    unsigned char m_kind;                            // +0x00 kind in bits 0-4
    unsigned char m_f1;                              // +0x01 bit 0: defined
    unsigned char m_f2;                              // +0x02 bit 0: error symbol
    unsigned char m_f3;                              // +0x03 bits0-1 refcount; bit 3: initialising; bit 6: has local static alias
    unsigned char m_f4;                              // +0x04 bit0 size from initialiser; bit1 static-init ok; bit2 open array;
                                                     //       bit3/bit4 anonymous struct begin/end; bit5 has constant expression
    unsigned char m_x5[3];
    Id_t* m_id;                                      // +0x08
    SLSymbolBucket_t* m_next;                        // +0x0c
    unsigned long m_x10;
    unsigned long m_x14;
    Type_t const* m_type;                            // +0x18
    unsigned long m_key;                             // +0x1c
    unsigned long m_sclass;                          // +0x20 bits 0-2 storage class (signed); bit 15; bit 16; bit 17; bit 22
    unsigned long m_offset;                          // +0x24 member offset (bitfields: +0x28 position, +0x29 width in m_bf)
    s_tree* m_constExpr;                             // +0x28
    unsigned char m_x2c[4];
    InitIter* m_iter;                                // +0x30

    void Copy(Symbol_t const*, lifetime_e);                                    // 0x10a351d0
    Symbol_t* SegmentInfo() const;                                             // 0x10a06060
    bool HasAliasForLocalStaticVariable() const;                               // 0x10a30c50
    void set_ConstantExpression(s_tree*);                                      // 0x10a30c70
    unsigned char bfShift() const { return ((unsigned char const*)this)[0x28]; }
    unsigned char bfWidth() const { return ((unsigned char const*)this)[0x29]; }
private:
    template<int N> bool IsPerProcessOrAppDomain(bool) const;                  // <0>: 0x10a30d20
};
template<> bool Symbol_t::IsPerProcessOrAppDomain<0>(bool) const;

// ---- dictionaries (Symbol_t* -> GlobalObjectLifetimeKind_t, unsigned long -> Symbol_t*): ValueAtKey and Grow live here
template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);

template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket {
    DictionaryBucket* m_next;                        // +0x00
    K m_key;                                         // +0x04
    V m_value;                                       // +0x08
};

template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class ExtensibleDictionaryNoMoveToFront {            // power-of-two bucket count, Grow()s after a 12-long chain
public:
    lifetime_e m_life;                               // +0x00
    unsigned int m_nBuckets;                         // +0x04
    B** m_buckets;                                   // +0x08
};

// the hash is key * 0x19660d + 0x3c6ef35f (a linear congruential step), masked by the bucket count
#define DICT_HASH(key) ((unsigned int)(key) * 0x19660du + 0x3c6ef35fu)

template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
class Dictionary : public Impl {
public:
    bool ValueAtKey(K key, V* pv);                                             // 0x10a30b30
protected:
    void Grow();                                                               // 0x10a30ba0
};

typedef DictionaryBucket<Symbol_t*, GlobalObjectLifetimeKind_t, &BucketEq<Symbol_t*>, &GenericHash> GolkBucket_t;
typedef ExtensibleDictionaryNoMoveToFront<Symbol_t*, GlobalObjectLifetimeKind_t, GolkBucket_t, &GenericHash> GolkImpl_t;
typedef Dictionary<Symbol_t*, GlobalObjectLifetimeKind_t, GolkBucket_t, &GenericHash, GolkImpl_t> GolkDict_t;

typedef DictionaryBucket<unsigned long, Symbol_t*, &BucketEq<unsigned long>, &GenericHash> SegInfoBucket_t;
typedef ExtensibleDictionaryNoMoveToFront<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash> SegInfoImpl_t;
typedef Dictionary<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash, SegInfoImpl_t> SegInfoDict_t;

// Symbol -> size of a flexible array member's initialiser (PchS's dictionary at 0x10a8a504): another module's template
struct SymSizeBucket { SymSizeBucket* m_next; Symbol_t* m_key; unsigned long m_value; };
struct SymSizeDict;
SymSizeBucket* __fastcall SymSizeFindBucket(SymSizeDict*, Symbol_t*, bool);               // DictionaryNoMoveToFront<..>::FindBucket
unsigned long __fastcall SymSizeValueAtKey(SymSizeDict*, Symbol_t*);                      // Dictionary<Symbol_t*,unsigned long,..>::ValueAtKey

class SBR {                                          // source browser: slots by byte offset
public:
    virtual void v0() = 0;
    virtual void v1() = 0;
    virtual void LeaveBlock() = 0;                   // +0x08
    virtual void EnterBlock() = 0;                   // +0x0c
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void v6() = 0;
    virtual void v7() = 0;
    virtual void NoteSymbol(Symbol_t*) = 0;          // +0x20
};
extern SBR* pSbr;                                                                          // 0x10a8bdac
extern char* SourceBrowserNam;                                                             // 0x10ab5eb0

class CurrentTreeWalker {                            // 0x10abc5e0
public:
    s_tree* m_tree;                                  // +0x00
    void* m_fn;                                      // +0x04
    bool m_done;                                     // +0x08
};
extern CurrentTreeWalker currentTreeWalker;

// One level of the initialiser walk
struct istr {                                        // 0x14 bytes; In_stack[In_index]
    Symbol_t* m_sym;                                 // +0x00 a copy of the symbol for this level (its type = what is being filled)
    unsigned long m_x04;
    Type_t const* m_type;                            // +0x08 the type this level started with
    unsigned long m_count;                           // +0x0c elements filled so far
    unsigned short m_x10;
    unsigned char m_f12;                             // +0x12 see IF_*
    unsigned char m_f13;                             // +0x13 bit 0: array already counted
};
C1_SIZE(istr, 0x14);
#define IF_OPEN 0x01        // a '{' was seen at this level
#define IF_DONE 0x02        // all elements supplied
#define IF_SCALAR 0x04
#define IF_CLOSED 0x08
#define IF_SKIP 0x20        // errors: swallow the rest
#define IF_STRUCT 0x80      // first member entered

// Globals touched (PchS / PchC are big structs; only the fields used here)
struct PchS_s {
    unsigned char m_x00[0x14];
    SymSizeDict* m_sizeDict;                         // +0x14 0x10a8a504
    unsigned char m_x18[0x7c];
    Type_t const* m_intType;                         // +0x94 0x10a8a584 type of the constants built here
    unsigned char m_x98[0x0c];
    Type_t const* m_bitTempType;                     // +0xa4 0x10a8a594
    unsigned char m_xa8[0x10];
    Type_t const* m_padType;                         // +0xb8 0x10a8a5b8 [C 0x10a2e766]
    Type_t const* m_argType;                         // +0xbc 0x10a8a5bc type of an argument-list node
    unsigned char m_xc0[0x0c];
    Type_t const* m_intrType;                        // +0xcc 0x10a8a5cc [C 0x10a2e7f6]
};
extern PchS_s PchS;                                                                        // 0x10a8a4f0
struct PchC_s {
    unsigned char m_x00[4];
    bool m_b04;                                      // +0x04 0x10a8b2ec extensions are warnings
    unsigned char m_x05[0x36];
    bool m_b3b;                                      // +0x3b 0x10a8b323 /clr: per-process / appdomain data
    unsigned char m_x3c[3];
    bool m_b3f;                                      // +0x3f 0x10a8b327
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8

extern lifetime_e currentTreeLife;                                                         // 0x10a8a300
extern bool BaseInitializerIsBad;                                                          // 0x10a8a3ba
extern unsigned int sizeSymAlloc[];                                                        // 0x10a8a3f0
extern int In_index;                                                                       // 0x10a8a45c
extern unsigned long UninitializedElementOffset;                                           // 0x10a8a4cc
extern unsigned long NumberOfUninitializedElements;                                        // 0x10a8a4d0
extern Symbol_t* Hold_I_DATA;                                                              // 0x10a8bd4c
extern unsigned char Lex_level;                                                            // 0x10aa54e1
extern unsigned char BlockScope;                                                           // 0x10aa54e2
extern bool Out_funcdef;                                                                   // 0x10ab1de3
extern int Nerrors;                                                                        // 0x10ab5ec0
extern Symbol_t* pSymBitTemp;                                                              // 0x10ab5f04
extern Symbol_t* Current_var_being_defined;                                                // 0x10ab5f3c
extern bool Last_was_skipped;                                                              // 0x10ab5f89
extern int iEarlyDynamicInit;                                                              // 0x10ab5fe4
extern int iAppDomainInit;                                                                 // 0x10ab5fe8
extern int iStaticDynInit;                                                                 // 0x10ab5fec
extern Type_t const* pTypeZeroArrayEle;                                                    // 0x10ab5ff0
extern s_tree* pSkipCodeBasedData;                                                         // 0x10ab5ff4
extern int Zero_BitTemp;                                                                   // 0x10ab5ff8
extern unsigned long Base_offset;                                                          // 0x10ab5ffc
extern unsigned long Last_offset;                                                          // 0x10ab6000
extern Type_t const* Last_was_field;                                                       // 0x10ab6004
extern __int64 Last_value;                                                                 // 0x10ab6008
extern int Too_many;                                                                       // 0x10ab6010
extern istr* P_init_stk;                                                                   // 0x10ab6014
extern Symbol_t* Base_symbol;                                                              // 0x10ab6018
extern istr In_stack[32];                                                                  // 0x10ab6020
extern GolkDict_t* g_golkDict;                                                             // 0x10a8ad64
extern Id_t* g_idAbstract;                                                                 // 0x10a8ae80 the nameless id
extern unsigned int g_State1;                                                              // 0x10a8af8c
extern unsigned int g_State2;                                                              // 0x10a8af90
extern unsigned int g_State3;                                                              // 0x10a8af94
extern signed char const sizeof_bt[];                                                      // 0x10a7524c size of each basic type
extern e_token_t const Tokstrings_token[];                                                 // 0x10a75868 op -> token
// g_State1 bits
#define ST1_AUTO 0x40000             // initialising an automatic (code, not data records)
#define ST1_EARLY 0x8000
#define ST1_NOPAD 0x20000
#define ST1_SKIPPING 0x20000
// g_State2 / g_State3 bits
#define ST2_INITING 0x400000
#define ST2_BROWSER 0x4000
#define ST3_C_EXT 0x800

// tree building and the back end (other modules; fastcall unless variadic)
s_tree* __fastcall BuildCintNoTTZero(long);                                                // 0x10a23440
s_tree* __fastcall BuildCint(long);                                                        // 0x10a234a0
s_tree* __fastcall build_snode(Symbol_t*, bool);                                           // 0x10a42e40
s_tree* __fastcall build_const(Type_t const*, u_value const&, lifetime_e);                 // 0x10a23230
s_tree* __fastcall build_extract(s_tree*);                                                 // 0x10a3f430
s_tree* __fastcall InternalBinaryTree(e_token_t, s_tree*, s_tree*);                        // 0x10a3f660
void __fastcall ttoil(s_tree*);
void __fastcall ttoil_1(s_tree*);                                                          // 0x10a3a570
void __fastcall op_toil(OPTYPE, s_tree*);                                                  // 0x10a3b090
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
unsigned char __fastcall ValueSize(__int64);                                               // 0x10a230e0
void __fastcall data_records(Symbol_t*, s_tree*, bool);                                    // 0x10a3dcc0
bool __fastcall tytr_type(e_token_t, Type_t const*, s_tree*, bool*);                       // 0x10a41d10
Type_t const* __fastcall pTypeArrayToPointer(s_tree*);                                     // 0x10a40590
s_tree* __fastcall ExplicitTypeConversion(e_token_t, Type_t const*, s_tree*);             // 0x10a5a050
void __fastcall init_1(Symbol_t*, s_tree*);                                                // 0x10a3d9d0
void __fastcall FlushStringInits();                                                        // 0x10a3d8b0
void __fastcall end_data();
void __fastcall LabelToil(s_tree*);
Type_t const* __fastcall fix_indir(Type_t const*, unsigned short, unsigned short, u_ivalue const*);   // 0x10a438b0
Symbol_t* __fastcall GetLocalStaticAlias(Symbol_t*);                                       // 0x10a350f0
bool __fastcall TypesAreEqualFullCheck(Type_t const* const, Type_t const* const);          // 0x10a44220
bool __fastcall is_symbolic(s_tree*, s_symbolic_value*);                                   // 0x10a3e2d0
class spId_t { public: Id_t* m_id; };
Id_t* __fastcall crUniqueId();
Symbol_t* __fastcall DefaultSymbol(spId_t, unsigned char, lifetime_e);
s_tree* __fastcall copy_tree_with_life(s_tree*, lifetime_e);
ExtendedTree_t* __fastcall copy_extended_tree_with_life(ExtendedTree_t*, lifetime_e);

Type_t const* __fastcall hash_type(Type_t*);                                               // 0x10a43640

// this module
int __fastcall IsStaticInit(Symbol_t*, s_tree**, bool);
void __fastcall CheckValidSymbolicInit(Symbol_t*, s_tree*);
void __fastcall CheckValidStaticInit(Symbol_t*, s_tree*);
s_tree* __fastcall build_struct(Type_t const*);
void __fastcall auto_pad();
void __fastcall create_intrinsic(int, s_tree*);
void __fastcall carray_size(Symbol_t*, s_tree*&);
void __fastcall init_auto1(Symbol_t*, s_tree*);
void __fastcall field_var_init(s_tree*);
bool __fastcall init_scalar(s_tree*, s_tree*);
Symbol_t* __fastcall InternalSetupInit(Symbol_t*);
Symbol_t* __fastcall setup_init(Symbol_t*);
void __fastcall simple_init(Symbol_t*, s_tree*, Declarator_t*, unsigned int);
void __fastcall InternalSimpleInit(Symbol_t*, s_tree*, Declarator_t*, unsigned int);
void __fastcall complex_init(Symbol_t*, s_tree*);
void __fastcall do_init(s_tree*);
int __fastcall go_scalar_or_aggregate(s_tree*, bool);
int __fastcall push_init(s_tree*);
SLSymbolBucket_t* __fastcall FindNextInitMember(Symbol_t*, SLSymbolBucket_t*);
int __fastcall pop_init();
bool __fastcall is_carray(Symbol_t*, s_tree*);
int __fastcall is_scalar(Symbol_t*);
void __fastcall new_itos(Symbol_t*, Type_t const*, bool, s_tree*);
void __fastcall push_curly();
void __fastcall pop_curly();
unsigned long __fastcall skip_lcurly();
unsigned long __fastcall GetSizeofSkippedMember();
unsigned long __fastcall get_sub();
void __fastcall FinishUserInit(Symbol_t*);
void __fastcall finish_init(Symbol_t*);
void __fastcall InternalFinishInit(Symbol_t*);
unsigned long __fastcall carray_init(Symbol_t*, s_tree*);
s_tree* __fastcall skip_cast(s_tree*);
s_tree* __fastcall skip_ptr_sized_casts(s_tree*);
void __fastcall emit_end_of_bitfield(Symbol_t*);
void __fastcall emit_datarec(Symbol_t*);

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------- helpers

// A fresh tree node from the current tree lifetime's heap.
static __forceinline s_tree* AllocTree()
{
    return (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
}

// A constant node (op 0x21) of the int type holding v.
static __forceinline s_tree* MakeIntConst(__int64 v, bool viaMask)
{
    s_tree* n = AllocTree();
    n->m_kind = TK_CONST;
    n->m_op = 0x21;
    n->m_type = PchS.m_intType;
    n->m_lo = (unsigned long)v;
    n->m_hi = (unsigned long)(v >> 32);
    unsigned char sz = ValueSize(v);
    n->m_f5 ^= (sz * 2 ^ n->m_f5) & 0xe;
    if (viaMask)
        n->m_kind = 0x83;
    return n;
}

// An argument-list node (op 0xf9) holding val, in front of head (a list whose m_last is its tail).
static __forceinline s_tree* NewArg(s_tree* val, s_tree* head)
{
    s_tree* n = AllocTree();
    n->m_kind = TK_OP;
    n->m_op = 0xf9;
    n->m_left = val;
    n->m_type = PchS.m_argType;
    n->m_right = head;
    if (!head) {
        n->m_last = n;
    } else {
        n->m_last = head->m_last;
        head->m_last = n;
    }
    return n;
}

// Hand a finished statement tree to the back end (the pragma/walker dance every emitter here repeats).
static __forceinline void ToilTree(s_tree* n)
{
    s_tree* savedTree = currentTreeWalker.m_tree;
    bool savedDone = currentTreeWalker.m_done;
    currentTreeWalker.m_done = false;
    currentTreeWalker.m_tree = n;
    if (Nerrors == 0) {
        op_pragma((PRAGMA_TYPE)1);
        n->m_f4 |= 0x20;
        ttoil_1(n);
        op_toil((OPTYPE)0x4b, 0);
        currentTreeWalker.m_tree = savedTree;
        currentTreeWalker.m_done = savedDone;
    }
}

static __forceinline s_tree* SymTree(Symbol_t* s)
{
    return s ? build_snode(s, false) : 0;
}

// The second call of the pair bumps the member offset past a bitfield storage unit
static __forceinline Type_t const* BaseTypeOf(Type_t const* t)
{
    while (t->m_flags & TF_DERIVED)
        t = t->m_sub;
    return t;
}

// ---------------------------------------------------------------------------------------------------- code

NOINL
// @ 0x10a2e210
// regs: sym ebx; (ppTree, flag) on the stack. Can the initialiser *ppTree be evaluated at load time for sym?
int __fastcall IsStaticInit(Symbol_t* sym, s_tree** ppTree, bool fAuto)
{
    s_symbolic_value sv = { 0, 0 };

    if (sym->m_f4 & 2)
        return 1;
    if (!fAuto &&
        (sym->IsPerProcessOrAppDomain<0>(PchC.m_b3f) ||
         (In_index > 1 && Base_symbol && Base_symbol->IsPerProcessOrAppDomain<0>(PchC.m_b3f)) ||
         (PchC.m_b3f && !(sym->m_type->m_flags & 0x230) && ((*ppTree)->m_kind & TK_MASK) != TK_CONST))) {
        if (Base_symbol)
            Base_symbol->m_f3 |= 8;
        iAppDomainInit = 1;
        return 0;
    }
    s_tree* t = *ppTree;
    if (!t)
        return 0;

    Type_t const* tt = t->m_type;
    Type_t const* st = sym->m_type;
    if (tt != st && !TypesAreEqualFullCheck(tt, st) &&
        (st->m_flags & TF_DERIVED) && st->isPointer() && st->isBased() &&
        (st->m_sub->m_flags & TF_DERIVED)) {
        t = *ppTree;
        if (!(t->m_kind & 0x80)) {
            if ((t->m_kind & TK_MASK) != TK_CONST)
                return 0;
            if ((t->m_type->getMostBasicType()->m_flags & 0x1fff) != 0x13)
                return 0;
        }
    }

    unsigned char kind = (*ppTree)->m_kind & TK_MASK;
    if (kind == TK_STRING || kind == TK_CONST)
        return 1;
    if (!is_symbolic(*ppTree, &sv))
        return 0;
    Symbol_t* target = sv.m_sym;
    if (!target)
        return 1;

    Type_t const* ty = (*ppTree)->m_type;
    if (ty->m_flags != 0x100c && (ty->m_flags & TF_KINDMASK) != TF_ARRAY && ty->getSizeofAllocation() < 4)
        return 0;

    unsigned char tk = SYMKIND(target);
    if (tk == 0 || tk > 0xe || tk == 5)
        return 1;
    if (tk == SK_SEGMENT && (target->m_key & 0xffffff) == 6)
        return 0;
    if ((target->m_sclass >> 22 & 1) && SYMKIND(target->SegmentInfo()) != SK_SEGMENT)
        return 0;
    unsigned long sc = target->m_sclass;
    if ((sc & 7) == 4 && SYMKIND(sym) != 3 && SYMKIND(sym) != 2 && (sym->m_sclass & 7) != 3)
        return 0;
    if ((sc & 0x8000) && tk != SK_FUNC7 && tk != SK_FUNC8)
        return 0;
    if ((sc >> 17 & 1) && tk != SK_FUNC7 && tk != SK_FUNC8)
        return 0;
    if (fAuto)
        return 1;
    Type_t const* tgt = target->m_type;
    if (((tgt->m_flags & 0x103) == 0x101 && (tgt->m_bits & 7) == 5) || sym->m_type->isCLRcall())
        return 0;
    return 1;
}

// @ 0x10a2e490
// regs: sym esi, tree on the stack
void __fastcall CheckValidSymbolicInit(Symbol_t* sym, s_tree* tree)
{
    s_symbolic_value sv = { 0, 0 };
    if (is_symbolic(tree, &sv) && sv.m_sym && (sv.m_sym->m_sclass & 7) == 4) {
        if (PchC.m_b04)
            warning(4, WARN(0xdd), sym, sv.m_sym);
        else
            error(ERR(0x82d), sym, sv.m_sym);
    }
}

// @ 0x10a2e500
// regs: tree eax, sym esi
void __fastcall CheckValidStaticInit(Symbol_t* sym, s_tree* tree)
{
    unsigned char k = tree->m_kind & TK_MASK;
    if (k != TK_STRING && k != TK_CONST) {
        s_symbolic_value sv = { 0, 0 };
        if (is_symbolic(tree, &sv) && sv.m_sym) {
            unsigned char tk = SYMKIND(sv.m_sym);
            if ((tk == SK_FUNC7 || tk == SK_FUNC8) && (sv.m_sym->m_sclass >> 17 & 1)) {
                if (PchC.m_b04)
                    warning(4, WARN(0xe8), sym, sv.m_sym);
                else
                    error(ERR(0x912), sym, sv.m_sym);
            }
        }
    }
}

// @ 0x10a2e580
// The zero-filled "struct" node (op 0xf1: snode + cint) covering the rest of Base_symbol, or just its symbol node
s_tree* __fastcall build_struct(Type_t const* type)
{
    unsigned short f = Base_symbol->m_type->m_flags;
    if (TYPE_BRACED(f))
        return build_snode(Base_symbol, false);

    unsigned long off = Base_offset;
    s_tree* cint = BuildCintNoTTZero((long)off);
    if (off == 0)
        cint->m_kind |= 0x80;
    s_tree* sn = SymTree(Base_symbol);
    s_tree* n = AllocTree();
    n->m_right = cint;
    n->m_left = sn;
    n->m_kind = TK_OP;
    n->m_op = 0xf1;
    n->m_type = type;
    return n;
}

// @ 0x10a2e630
// Pad the automatic being initialised with zeroes up to the next initialised byte (C_value.lo bytes): the call
// intrinsic 0xad (memset-like) on (&Base_symbol[Base_offset], 0, size)
void __fastcall auto_pad()
{
    unsigned long off = Base_offset;
    s_tree* cint = BuildCintNoTTZero((long)off);
    if (off == 0)
        cint->m_kind |= 0x80;
    s_tree* sn = SymTree(Base_symbol);
    Type_t const* ity = PchS.m_intType;

    s_tree* addr = AllocTree();
    addr->m_right = cint;
    addr->m_kind = TK_OP;
    addr->m_op = 0xf1;
    addr->m_left = sn;
    addr->m_type = ity;

    s_tree* zero = MakeIntConst(0, true);

    s_tree* args = NewArg(addr, 0);
    args = NewArg(zero, args);
    s_tree* size = build_const(PchS.m_padType, C_value, currentTreeLife);
    if (size)
        args = NewArg(size, args);
    create_intrinsic(0xad, args);
    Base_offset += C_value.m_lo;
}

// @ 0x10a2e7e0
// regs: id eax, args on the stack. Emit a call to intrinsic `id` with the argument list
void __fastcall create_intrinsic(int id, s_tree* args)
{
    s_tree* idnode = BuildCintNoTTZero(id);
    if (id == 0)
        idnode->m_kind |= 0x80;
    Type_t const* ty = PchS.m_intrType;
    idnode->m_type = ty;
    s_tree* call = AllocTree();
    call->m_kind = TK_OP;
    call->m_op = 0xfe;
    call->m_left = idnode;
    call->m_right = args;
    call->m_type = ty;
    ToilTree(call);
}

// @ 0x10a2e890
// regs: tree& eax, sym edi. A string literal initialising a char array: never longer than the array
void __fastcall carray_size(Symbol_t* sym, s_tree*& tree)
{
    s_tree* t = tree;
    Type_t const* ty = sym->m_type;
    unsigned long n = ((ty->m_flags & TF_DERIVED) ? ty : (Type_t const*)0)->m_info * ((t->m_wide & 1) + 1);
    if (n != 0 && n < t->m_cb) {
        unsigned long m = t->m_cb - 1;
        bool exact = (n == m);
        if (n < m || exact) {
            t->m_cb = (unsigned short)n;
            if (exact)
                warning(4, WARN(0x127));
            else
                warning(1, WARN(0x2d));
        }
    }
}

// @ 0x10a2e900
// regs: sym eax, tree on the stack. Initialise an automatic: the string-literal-into-char-array case becomes a
// block copy intrinsic (0xac), everything else an assignment of the converted value
void __fastcall init_auto1(Symbol_t* sym, s_tree* tree)
{
    if (!IsStaticInit(sym, &tree, false))
        ExtensionUse(WARN(0xcc), ERR(0x831));
    s_tree* dst = build_struct(sym->m_type);
    if (tree && (tree->m_kind & TK_MASK) == TK_STRING && (sym->m_f4 & 4) &&
        (sym->m_type->m_flags & TF_DERIVED) && !(sym->m_type->m_sub->m_flags & TF_DERIVED) &&
        (dst->m_type->getMostBasicType()->m_flags & 0x1fff) == (((tree->m_wide & 1) != 0) + 0x11)) {
        carray_size(sym, tree);
        unsigned short cb = tree->m_cb;
        s_tree* cint = BuildCintNoTTZero(cb);
        if (cb == 0)
            cint->m_kind |= 0x80;
        s_tree* args = dst ? NewArg(dst, 0) : 0;
        args = NewArg(tree, args);
        if (cint)
            args = NewArg(cint, args);
        create_intrinsic(0xac, args);
        Base_offset += tree->m_cb;
        return;
    }
    Type_t const* ty = sym->m_type;
    dst->m_type = ty;
    unsigned long cb = ty->getSizeofAllocation();
    init_scalar(tree, dst);
    Base_offset += cb;
}

// @ 0x10a2eae0
// regs: value on the stack. A bitfield member of an automatic: tmp = (tmp & ~mask) | ((value & ((1<<w)-1)) << pos)
void __fastcall field_var_init(s_tree* value)
{
    if (!pSymBitTemp) {
        spId_t id = { crUniqueId() };
        pSymBitTemp = DefaultSymbol(id, 0, currentTreeLife);
        pSymBitTemp->m_type = PchS.m_bitTempType;
        pSymBitTemp->m_sclass = (pSymBitTemp->m_sclass & ~3u) | 4;
        Zero_BitTemp = 1;
        goto zeroTemp;
    }
    if (Zero_BitTemp) {
zeroTemp:
        s_tree* z = MakeIntConst(0, true);
        s_tree* ref = build_extract(SymTree(pSymBitTemp));
        s_tree* asg = InternalBinaryTree((e_token_t)0x2e, ref, z);
        ttoil(asg);
        Zero_BitTemp = 0;
    }

    unsigned char width = P_init_stk->m_sym->bfWidth();
    unsigned char shift = P_init_stk->m_sym->bfShift();
    s_tree* one = BuildCintNoTTZero(width);
    if (width == 0)
        one->m_kind |= 0x80;
    s_tree* c1 = MakeIntConst(1, false);
    s_tree* sh = InternalBinaryTree((e_token_t)0xee, c1, one);          // 1 << width
    s_tree* c2 = MakeIntConst(1, false);
    s_tree* mask = InternalBinaryTree((e_token_t)0x16, sh, c2);          // - 1
    s_tree* masked = InternalBinaryTree((e_token_t)0xc, value, mask);    // value & mask
    s_tree* pos = BuildCintNoTTZero(shift);
    if (shift == 0)
        pos->m_kind |= 0x80;
    s_tree* shifted = InternalBinaryTree((e_token_t)0xee, masked, pos);  // << shift
    s_tree* tmp = build_extract(SymTree(pSymBitTemp));
    s_tree* orr = InternalBinaryTree((e_token_t)0xea, tmp, shifted);     // tmp |= shifted
    ToilTree(orr);
}

// @ 0x10a2ed60
// regs: value eax, target ecx. target = value
bool __fastcall init_scalar(s_tree* value, s_tree* target)
{
    s_tree* assign = InternalBinaryTree((e_token_t)0x2e, build_extract(target), value);
    ToilTree(assign);
    return true;
}

// @ 0x10a2edd0
// regs: sym eax. Remember the object being initialised and whether it is an automatic
Symbol_t* __fastcall InternalSetupInit(Symbol_t* sym)
{
    unsigned int st = g_State2;
    g_State1 &= ~0x8000u;
    iStaticDynInit = 0;
    iAppDomainInit = 0;
    iEarlyDynamicInit = 0;
    if (BlockScope != 0 && (SC3(sym->m_sclass) == -4 || SC3(sym->m_sclass) == -3)) {
        g_State1 |= ST1_AUTO;
    } else {
        g_State1 &= ~ST1_AUTO;
    }
    (void)st;
    Base_symbol = sym;
    Base_offset = 0;
    BaseInitializerIsBad = false;
    UninitializedElementOffset = 0;
    NumberOfUninitializedElements = 0;
    return sym;
}

// @ 0x10a2ee40
// regs: sym esi. Begin an initialiser for sym (0 when it cannot be initialised)
Symbol_t* __fastcall setup_init(Symbol_t* sym)
{
    if (Out_funcdef)
        return sym;
    if (sym) {
        if (sym->m_f2 & 1)
            return sym;
        int sc = SC3(sym->m_sclass);
        if (sc != -1) {
            if (sc == 1) {
                if (BlockScope != 0)
                    error(ERR(0x89d));
                sym->m_sclass = (sym->m_sclass & ~5u) | 2;
            }
            if (sym->m_sclass >> 17 & 1)
                g_State2 |= ST2_INITING;
            return InternalSetupInit(sym);
        }
        error(ERR(0x9d1), 0x54, sym->m_type);
    }
    return 0;
}

// @ 0x10a2eed0
// regs: sym esi, init eax (the declarator and flags are dead). An `= expr` initialiser of a scalar or string
void __fastcall simple_init(Symbol_t* sym, s_tree* init, Declarator_t* decl, unsigned int flags)
{
    Current_var_being_defined = sym;
    if (sym)
        InternalSimpleInit(sym, init, decl, flags);
    Base_symbol = 0;
    if (g_State2 & ST2_INITING) {
        g_State2 &= ~ST2_INITING;
        sym->m_f3 &= ~8;
    }
    FlushStringInits();
    Current_var_being_defined = 0;
    if (Lex_level != 0 && sym)
        sym->m_f3 &= ~3;
}

// @ 0x10a2ef30
// regs: sym eax, init on the stack
void __fastcall InternalSimpleInit(Symbol_t* sym, s_tree* init, Declarator_t*, unsigned int)
{
    if ((sym->m_f2 & 1) || !init)
        return;
    Type_t const* ty = sym->m_type;
    if (ty->m_flags == 0x10 && (!(g_State1 & ST1_AUTO) || !is_scalar(sym)) &&
        init->m_op == 2 && (init->m_type->m_flags & TF_DERIVED))
        init = ExplicitTypeConversion((e_token_t)0, ty, init);

    bool carray = is_carray(sym, init);
    if (carray)
        carray_size(sym, init);

    if (!(g_State1 & ST1_AUTO)) {
        if (!IsStaticInit(sym, &init, false)) {
            error(ERR(0x833));
            return;
        }
        CheckValidStaticInit(sym, init);
    } else if (iEarlyDynamicInit != 0) {
        if (PchC.m_b3b) {
            int ok = IsStaticInit(sym, &init, true);
            iEarlyDynamicInit = 1;
            if (ok)
                goto afterEarly;
        }
        iEarlyDynamicInit = 0;
    }
afterEarly:
    bool isAuto = (g_State1 >> 18 & 1) != 0;
    if (isAuto && is_scalar(sym)) {
scalarAuto:
        init_scalar(init, SymTree(sym));
        FinishUserInit(sym);
        return;
    }
    {
        unsigned short f = sym->m_type->m_flags;
        if (!(f & TF_DERIVED)) {
            if (f >> 10 & 1) {
                if (!isAuto) {
                    error(ERR(0x81a), sym, sym->m_type);
                    return;
                }
                sym->m_f3 &= ~8;
                goto scalarAuto;
            }
        } else {
            if ((sym->m_type->m_flags & TF_KINDMASK) == TF_ARRAY && !carray) {
                if (init->m_op == 3 && sym->m_type->isSingleIndirection()) {
                    Type_t const* mb = sym->m_type->getMostBasicType();
                    bool wideOk = (init->m_wide & 1) ? ((mb->m_flags & 0x1fff) == 0x11) : (mb->m_flags == 0x4012);
                    if (wideOk) {
                        error(ERR(0x805), sym);
                        return;
                    }
                }
                error(ERR(0x81b), sym);
                return;
            }
        }
    }

    s_tree* t = skip_cast(init);
    if (!isAuto) {
        init_1(sym, t);
        Type_t const* st = sym->m_type;
        if (st->isConstExtendedIntegral() && (sym->m_f4 & 0x20) && sym->m_constExpr != t && t->m_op == 0x21) {
            Type_t const* ct = sym->m_constExpr->m_type;
            if ((st != ct && !TypesAreEqualFullCheck(st, ct)) ||
                sym->m_constExpr->m_lo != t->m_lo || sym->m_constExpr->m_hi != t->m_hi)
                sym->set_ConstantExpression(t);
        }
    } else {
        init_auto1(sym, init);
    }

    if (carray) {
        unsigned long pad = carray_init(sym, t);
        C_value.m_lo = pad;
        C_value.m_hi = 0;
        if ((long)pad > 0) {
            if (!(g_State1 & ST1_AUTO)) {
                data_records(0, build_const(PchS.m_intType, C_value, currentTreeLife), false);
                Base_offset += C_value.m_lo;
            } else {
                auto_pad();
            }
        }
    } else {
        if ((init->m_type->m_flags & TF_KINDMASK) == TF_ARRAY)
            init->m_type = pTypeArrayToPointer(init);
        tytr_type((e_token_t)0x2e, sym->m_type, init, 0);
    }
    FinishUserInit(sym);
}

// @ 0x10a2f270
// regs: sym eax. Start a braced initialiser
void __fastcall complex_init(Symbol_t* sym, s_tree* tree)
{
    if (!Base_symbol)
        return;
    Current_var_being_defined = sym;
    if (sym) {
        Too_many = 0;
        In_index = -1;
        pTypeZeroArrayEle = 0;
        bool openArray = (sym->m_f4 & 1) && (sym->m_f4 & 4);
        Base_offset = 0;
        new_itos(sym, sym->m_type, false, 0);
        istr* top = P_init_stk;
        top->m_f12 = IF_OPEN;
        if (is_scalar(top->m_sym) || openArray)
            top->m_f12 |= IF_SCALAR;
        if (!(BlockScope != 0 && (SC3(P_init_stk->m_sym->m_sclass) == -4 || SC3(P_init_stk->m_sym->m_sclass) == -3))) {
            Hold_I_DATA = sym;
            if (SourceBrowserNam) {
                pSbr->EnterBlock();
                pSbr->NoteSymbol(Hold_I_DATA);
                g_State2 |= ST2_BROWSER;
            }
        }
        Current_var_being_defined = 0;
    }
    g_State1 &= ~0x8000u;
}

// @ 0x10a2f360
// regs: init on the stack. One expression of a braced initialiser
void __fastcall do_init(s_tree* init)
{
    if (!Base_symbol || !init)
        return;
    if (P_init_stk->m_f12 & IF_SKIP)
        return;

    s_tree* t = skip_cast(init);
    s_tree* t2 = t;
    if (Tokstrings_token[(short)t->m_op] == (e_token_t)0x39 && t->m_left &&
        (t->m_left->m_kind & TK_MASK) == TK_CONST)
        t = BuildCint((long)(t->m_left->m_lo + t->m_right->m_lo));

    if (!go_scalar_or_aggregate(t, false)) {
        if (Too_many == 0) {
            Too_many = 1;
            error(ERR(0x81e));
        }
        return;
    }

    if (g_State1 & ST1_AUTO) {
        bool early = iEarlyDynamicInit != 0;
        CheckValidSymbolicInit(P_init_stk->m_sym, t);
        if (early) {
            if (PchC.m_b3b) {
                int ok = IsStaticInit(P_init_stk->m_sym, &t, true);
                iEarlyDynamicInit = 1;
                if (ok)
                    goto cont;
            }
            iEarlyDynamicInit = 0;
        }
    } else {
        if (IsStaticInit(P_init_stk->m_sym, &t, false)) {
            CheckValidStaticInit(P_init_stk->m_sym, t);
        } else if (!(g_State3 & ST3_C_EXT)) {
            error(ERR(0x833));
            return;
        }
    }
cont:
    istr* stk = P_init_stk;
    Symbol_t* sym = stk->m_sym;
    bool carr = is_carray(sym, t2);
    if (SYMKIND(sym) == SK_FIELD) {
        if (!Last_was_field) {
            Last_was_field = stk->m_type;
            Last_value = 0;
            Last_was_skipped = false;
            Last_offset = sym->m_offset;
        }
        if (!(t->m_type->m_flags & 0x230)) {
            error(ERR(0x81d), sym);
            pop_init();
            return;
        }
        if ((t->m_kind & TK_MASK) == TK_CONST) {
            if (t->m_type->m_flags >> 5 & 1) {
                // a floating constant: convert to its integer value
                __int64 v = (__int64)*(double*)(size_t)t->m_lo;
                t->m_lo = (unsigned long)v;
                t->m_hi = (unsigned long)(v >> 32);
            }
            Symbol_t* s = P_init_stk->m_sym;
            __int64 mask = ((__int64)1 << s->bfWidth()) - 1;
            __int64 v = ((__int64)t->m_hi << 32 | t->m_lo) & mask;
            Last_value |= v << s->bfShift();
            pop_init();
            return;
        }
        if ((g_State1 & ST1_AUTO) && (iStaticDynInit != 0 || PchC.m_b04)) {
            field_var_init(init);
            pop_init();
            return;
        }
        pop_init();
        return;
    }

    if (carr)
        carray_size(sym, t2);
    if (g_State1 & ST1_AUTO) {
        init_auto1(P_init_stk->m_sym, init);
    } else {
        data_records(P_init_stk->m_sym, t2, false);
    }
    unsigned long cb;
    if (carr) {
        istr* s2 = P_init_stk;
        if (s2->m_count != 0) {
            if (!(s2->m_f13 & 1) && PchC.m_b04) {
                warning(4, WARN(0xcf));
            } else if (Too_many == 0) {
                Too_many = 1;
                error(ERR(0x81e));
            }
            s2 = P_init_stk;
        }
        unsigned short len = t2->m_cb;
        s2->m_f13 |= 1;
        s2->m_count += len / ((t2->m_wide & 1) + 1);
        Type_t const* at = s2->m_sym->m_type;
        unsigned long n = ((at->m_flags & TF_DERIVED) ? at : (Type_t const*)0)->m_info;
        if (n != 0) {
            if (s2->m_count < n) {
                C_value.m_lo = (n - s2->m_count) * ((t2->m_wide & 1) + 1);
                C_value.m_hi = (long)C_value.m_lo >> 31;
                if (!(g_State1 & ST1_AUTO)) {
                    data_records(0, build_const(PchS.m_intType, C_value, currentTreeLife), false);
                    Base_offset += C_value.m_lo;
                } else {
                    auto_pad();
                }
                P_init_stk->m_count = n;
            } else {
                s2->m_f12 |= IF_DONE;
                if (n < s2->m_count && Too_many == 0) {
                    Too_many = 1;
                    error(ERR(0x81e));
                }
            }
        }
        if (g_State1 & ST1_AUTO)
            goto done;
        cb = t2->m_cb;
    } else {
        if (g_State1 & ST1_AUTO)
            goto done;
        Symbol_t* ds = P_init_stk->m_sym;
        if ((init->m_type->m_flags & TF_KINDMASK) == TF_ARRAY)
            init->m_type = pTypeArrayToPointer(init);
        tytr_type((e_token_t)0x2e, ds->m_type, init, 0);
        cb = ds->m_type->getSizeofAllocation();
    }
    Base_offset += cb;
done:
    pop_init();
}

// @ 0x10a2f7e0
// regs: tree esi. Descend until a level that takes the expression directly (scalar, or a char array and a string)
int __fastcall go_scalar_or_aggregate(s_tree* t, bool)
{
    int ok = push_init(t);
    while (ok) {
        Symbol_t* sym = P_init_stk->m_sym;
        unsigned short f = sym->m_type->m_flags;
        if (TYPE_BRACED(f))
            return 1;
        if (t && (t->m_kind & TK_MASK) == TK_STRING && (sym->m_f4 & 4) && (sym->m_type->m_flags & TF_DERIVED)) {
            Type_t const* el = sym->m_type->m_sub;
            if (!(el->m_flags & TF_DERIVED) && (el->m_flags & 0x1fff) == (((t->m_wide & 1) != 0) + 0x11))
                return 1;
        }
        ok = push_init(t);
    }
    return 0;
}

// @ 0x10a2f8d0
// Step into the next sub-object (element or member); 0 when there is none / on error
int __fastcall push_init(s_tree* t)
{
    if (In_index < 0)
        return 0;
    istr* stk = P_init_stk;
    unsigned char f = stk->m_f12;
    if (f & IF_SKIP)
        return 0;
    Symbol_t* sym = stk->m_sym;
    if (is_scalar(sym))
        return ~(f >> 3) & 1;
    if (is_carray(sym, t))
        return 1;
    if (stk->m_f12 & IF_DONE)
        return 0;

    Type_t const* ty = sym->m_type;
    if ((ty->m_flags & TF_KINDMASK) == TF_ARRAY) {
        bool zeroLen = (sym->m_f4 & 1) && (stk->m_type->m_flags & TF_KINDMASK) == TF_ARRAY && stk->m_type->m_info == 0;
        new_itos(sym, ty->m_sub, false, 0);
        if (zeroLen)
            pTypeZeroArrayEle = P_init_stk->m_sym->m_type;
        else
            pTypeZeroArrayEle = 0;
        if ((P_init_stk->m_sym->m_type->m_flags & TF_KINDMASK) != TF_ARRAY) {
            P_init_stk->m_sym->m_f4 &= ~4;
            return 1;
        }
        P_init_stk->m_sym->m_f4 |= 4;
        return 1;
    }

    if (!(ty->m_flags >> 10 & 1)) {
        stk->m_f12 |= IF_SKIP;
        return 0;
    }

    Symbol_t* from = sym;
    if (!(f & IF_STRUCT)) {
        Symbol_t* tag = (Symbol_t*)ty->m_info;
        if (!(tag->m_f1 & 1)) {
            In_index--;
            P_init_stk = &In_stack[In_index];
            if (In_index >= 0)
                error(ERR(0x81f), P_init_stk->m_sym, ty, sym);
            In_index = -1;
            return 0;
        }
        new_itos(tag, tag->m_type, false, 0);
        P_init_stk->m_f12 |= IF_STRUCT;
        unsigned char k = SYMKIND(sym);
        if (!(IS_DATAKIND(k) && sym->m_id == g_idAbstract && (sym->m_f4 & 8)))
            from = P_init_stk->m_sym;
        else
            from = sym;
    }
    // first candidate member
    SLSymbolBucket_t* start;
    {
        unsigned char k = SYMKIND(from);
        if (IS_DATAKIND(k) && from->m_id == g_idAbstract && (from->m_f4 & 8))
            start = from->m_next;
        else
            start = from->m_iter->m_cur;
    }
    SLSymbolBucket_t* b = FindNextInitMember(0, start);
    if (!b || !b->sym())
        return 0;
    if (P_init_stk->m_sym->m_iter == 0)
        P_init_stk->m_sym->m_iter = new (LIFE_1) InitIter;
    P_init_stk->m_sym->m_iter->m_first = b;
    P_init_stk->m_sym->m_iter->m_cur = b;
    Symbol_t* mem = b->sym();
    new_itos(mem, mem->m_type, false, 0);
    Symbol_t* cur = P_init_stk->m_sym;
    if (is_carray(cur, t) && (cur->m_f4 & 1))
        pTypeZeroArrayEle = cur->m_type->m_sub;
    return 1;
}

// @ 0x10a2fb40
// Skip anonymous-struct markers and flush padding: the next real member from bucket b (0 at the end of the list)
SLSymbolBucket_t* __fastcall FindNextInitMember(Symbol_t* sym, SLSymbolBucket_t* b)
{
    while (b) {
        unsigned char k = b->kind();
        if (!(IS_DATAKIND(k) && b->m_id == g_idAbstract && !(b->b4() & 0x18)))
            break;
        // an unnamed member (padding): skip it, emitting zero fill unless it is a bitfield unit
        if ((P_init_stk->m_sym->m_type->m_flags & 0x40f) != 0x403) {
            if (Last_was_field) {
                C_value.m_lo = (long)Last_value;
                C_value.m_hi = (long)(Last_value >> 32);
                if (!Last_was_skipped) {
                    emit_datarec(sym);
                    if (!(g_State1 & ST1_AUTO))
                        Base_offset += sizeof_bt[BaseTypeOf(sym->m_type)->m_flags & 0xf];
                }
                Last_was_field = 0;
            }
            C_value.m_lo = (long)b->m_offset;
            C_value.m_hi = (long)b->m_offset >> 31;
            if (!(g_State1 & ST1_AUTO)) {
                data_records(0, build_const(PchS.m_intType, C_value, currentTreeLife), false);
                Base_offset += C_value.m_lo;
            } else {
                Base_offset += b->m_offset;
            }
        }
        b = b->m_next;
    }
    if (!b)
        return 0;
    unsigned char k = b->kind();
    if (!IS_DATAKIND(k) || b->m_id != g_idAbstract || !(b->b4() & 0x10))
        return b;
    return 0;
}

// @ 0x10a2fca0
// Leave the current sub-object and move to the next member / element, popping finished levels. Returns 1 when
// positioned on something to fill, 0 when the walk is over
int __fastcall pop_init()
{
    int idx = In_index;
    istr* stk = P_init_stk;
    for (;;) {
        if (idx < 0)
            return 0;
        if (stk->m_f12 & IF_SKIP) {
            if (idx >= 0) {
                In_index = idx - 1;
                P_init_stk = &In_stack[In_index];
            }
            return 1;
        }
        if (stk->m_f12 & IF_OPEN) {
            stk->m_f12 |= IF_CLOSED;
            return 0;
        }
        if (idx < 0)
            return 0;
        idx--;
        stk = &In_stack[idx];
        In_index = idx;
        P_init_stk = stk;
        if (idx < 0)
            return 0;

        Symbol_t* sym = stk->m_sym;
        if (sym->m_f4 & 4) {
            // an array level: one more element
            if ((stk->m_f13 & 1) && Too_many == 0) {
                Too_many = 1;
                error(ERR(0x81e));
                idx = In_index;
                stk = P_init_stk;
            }
            stk->m_count++;
            Type_t const* at = stk->m_sym->m_type;
            unsigned long n = ((at->m_flags & TF_DERIVED) ? at : (Type_t const*)0)->m_info;
            if (stk->m_count == n)
                stk->m_f12 |= IF_DONE;
            if (stk->m_count != n || (stk->m_f12 & IF_OPEN)) {
                if (!pTypeZeroArrayEle && (stk->m_sym->m_f4 & 1) &&
                    (stk->m_type->m_flags & TF_KINDMASK) == TF_ARRAY && stk->m_type->m_info == 0)
                    pTypeZeroArrayEle = stk->m_sym->m_type->m_sub;
                return 1;
            }
            continue;
        }

        unsigned int bt = sym->m_type->getMostBasicType()->m_flags & 0x1fff;
        if (bt < 0x401)
            return 1;
        if (bt <= 0x402) {
            // struct
            if (stk->m_f12 & IF_STRUCT) {
                SLSymbolBucket_t* b = stk->m_sym->m_iter->m_cur;
                Symbol_t* ms = b->sym();
                unsigned char k = SYMKIND(ms);
                if (IS_DATAKIND(k) && (ms->m_f4 & 8)) {
                    // skip a nested anonymous struct to its end marker
                    int depth = 1;
                    do {
                        b = b->m_next;
                        ms = b->sym();
                        k = SYMKIND(ms);
                        if (IS_DATAKIND(k) && b->m_id == g_idAbstract) {
                            if (ms->m_f4 & 8)
                                depth++;
                            else if (ms->m_f4 & 0x10)
                                depth--;
                        }
                    } while (depth != 0);
                }
                SLSymbolBucket_t* nx = FindNextInitMember(ms, b->m_next);
                if (nx && nx->sym()) {
                    if (Last_was_field && Last_offset != nx->m_offset) {
                        C_value.m_lo = (long)Last_value;
                        C_value.m_hi = (long)(Last_value >> 32);
                        emit_end_of_bitfield(ms);
                        Last_was_field = 0;
                    }
                    if (P_init_stk->m_sym->m_iter == 0)
                        P_init_stk->m_sym->m_iter = new (LIFE_1) InitIter;
                    P_init_stk->m_sym->m_iter->m_first = nx;
                    P_init_stk->m_sym->m_iter->m_cur = nx;
                    return 1;
                }
                if (Last_was_field) {
                    C_value.m_lo = (long)Last_value;
                    C_value.m_hi = (long)(Last_value >> 32);
                    emit_end_of_bitfield(ms);
                    Last_was_field = 0;
                }
                idx = In_index;
                stk = P_init_stk;
                continue;
            }
            if (stk->m_f12 & IF_OPEN) {
                stk->m_f12 |= IF_DONE;
                return 1;
            }
            continue;
        }
        if (bt != 0x403)
            return 1;
        // union
        if (stk->m_f12 & IF_STRUCT) {
            if (Last_was_field) {
                C_value.m_lo = (long)Last_value;
                C_value.m_hi = (long)(Last_value >> 32);
                emit_end_of_bitfield(stk->m_sym->m_iter->m_cur->sym());
                Last_was_field = 0;
                stk = P_init_stk;
            }
            Symbol_t* tag = (Symbol_t*)stk->m_sym->m_type->m_info;
            SLSymbolBucket_t* first = tag->m_iter->m_cur;
            SLSymbolBucket_t* nx = FindNextInitMember(first->sym(), first);
            unsigned long all = stk->m_sym->m_type->getSizeofAllocation();
            unsigned long mine = nx->m_type->getSizeofAllocation();
            if (g_State1 & ST1_AUTO) {
                unsigned long pad = all - mine;
                if (pad != 0) {
                    if (!(g_State1 & ST1_NOPAD)) {
                        C_value.m_lo = pad;
                        C_value.m_hi = 0;
                        auto_pad();
                    } else {
                        Base_offset += pad;
                    }
                }
            } else {
                unsigned long pad = all - mine;
                C_value.m_lo = pad;
                C_value.m_hi = 0;
                if (pad != 0) {
                    data_records(0, build_const(PchS.m_intType, C_value, currentTreeLife), false);
                    Base_offset += C_value.m_lo;
                }
            }
            if (In_index >= 0) {
                In_index--;
                P_init_stk = &In_stack[In_index];
            }
            idx = In_index;
            stk = P_init_stk;
        }
        if (stk->m_f12 & IF_OPEN) {
            stk->m_f12 |= IF_DONE;
            return 1;
        }
        // continue popping
    }
}

// @ 0x10a300a0
// regs: sym eax, tree esi. A char (or wchar_t) array initialised by a string literal
bool __fastcall is_carray(Symbol_t* sym, s_tree* t)
{
    if (t && (t->m_kind & TK_MASK) == TK_STRING && (sym->m_f4 & 4) &&
        (sym->m_type->m_flags & TF_DERIVED) && !(sym->m_type->m_sub->m_flags & TF_DERIVED))
        return (sym->m_type->getMostBasicType()->m_flags & 0x1fff) == (((t->m_wide & 1) != 0) + 0x11);
    return false;
}

// @ 0x10a30100
// regs: sym eax. 1 when the symbol's type takes a braced list (an aggregate)
int __fastcall is_scalar(Symbol_t* sym)
{
    unsigned short f = sym->m_type->m_flags;
    if (TYPE_BRACED(f))
        return 1;
    return 0;
}

// @ 0x10a30140
// regs: type esi. Push a level of the initialiser stack: a fresh symbol copied from `sym`, typed `type`
void __fastcall new_itos(Symbol_t* sym, Type_t const* type, bool, s_tree*)
{
    In_index++;
    istr* stk = &In_stack[In_index];
    P_init_stk = stk;
    if (In_index >= 0x20)
        fatal(FatalNumber(0x36));
    if (!stk->m_sym || (g_State3 & 0x2000)) {
        Symbol_t* ns = (Symbol_t*)HeapManager::ActiveHeaps[LIFE_1].AllocEven((sizeSymAlloc[1] + 3) & ~3u);
        if (ns) {
            ns->m_kind = (ns->m_kind & 0xe1) | 1;
            ns->m_id = 0;
            ns->m_next = 0;
        }
        P_init_stk->m_sym = ns;
    }
    P_init_stk->m_sym->Copy(sym, LIFE_1);
    istr* top = P_init_stk;
    top->m_type = type;
    top->m_sym->m_type = type;
    top->m_f13 &= 0xf8;
    top->m_count = 0;
    top->m_x10 = 0;
    top->m_f12 = 0;
}

// @ 0x10a301f0
// A '{' of the initialiser
void __fastcall push_curly()
{
    if (In_index < 0)
        return;
    unsigned short f = P_init_stk->m_sym->m_type->m_flags;
    if (!TYPE_BRACED(f) && push_init(0)) {
        istr* top = P_init_stk;
        top->m_f12 = IF_OPEN;
        if (is_scalar(top->m_sym))
            top->m_f12 |= IF_SCALAR;
        return;
    }
    if (Too_many == 0) {
        Too_many = 1;
        error(ERR(0x81e));
    }
}

// @ 0x10a30290
// A '}': skip whatever is left to fill (zero fill) and pop the level
void __fastcall pop_curly()
{
    if (In_index < 0)
        return;
    if (P_init_stk->m_f12 & IF_SKIP) {
        int i = In_index - 1;
        In_index = i;
        In_stack[i].m_count++;
        P_init_stk = &In_stack[i];
        return;
    }
    g_State1 |= ST1_SKIPPING;
    unsigned long skipped = skip_lcurly();
    if ((P_init_stk->m_f12 & (IF_DONE | IF_SCALAR)) == 0)
        skipped += GetSizeofSkippedMember();
    g_State1 &= ~ST1_SKIPPING;
    P_init_stk->m_f12 = 0;
    unsigned long before = Base_offset;
    g_State1 |= ST1_SKIPPING;
    Base_offset += skipped;
    pop_init();
    unsigned int isAuto = g_State1 >> 18 & 1;
    g_State1 &= ~ST1_SKIPPING;
    if (isAuto == 0) {
        Base_offset -= skipped;
    } else {
        skipped = Base_offset - before;
        Base_offset = before;
    }
    if (skipped != 0) {
        C_value.m_hi = 0;
        C_value.m_lo = skipped;
        if (isAuto == 0) {
            data_records(0, build_const(PchS.m_intType, C_value, currentTreeLife), false);
            Base_offset += C_value.m_lo;
        } else {
            auto_pad();
        }
    }
}

// @ 0x10a303a0
// Size of everything skipped by the closing brace, popping levels
unsigned long __fastcall skip_lcurly()
{
    unsigned long total = 0;
    if (In_index < 0)
        return 0;
    while (!(P_init_stk->m_f12 & IF_OPEN)) {
        total += GetSizeofSkippedMember();
        unsigned long before = Base_offset;
        Base_offset += total;
        pop_init();
        if (!(g_State1 & ST1_AUTO)) {
            Base_offset -= total;
        } else {
            total = Base_offset - before;
            Base_offset = before;
        }
    }
    return total;
}

// @ 0x10a30410
// Bytes left unfilled in the current element/struct, flushing a pending bitfield
unsigned long __fastcall GetSizeofSkippedMember()
{
    istr* stk = P_init_stk;
    Symbol_t* sym = stk->m_sym;
    if (In_index < 0)
        return 0;
    Type_t const* ty = sym->m_type;
    if ((ty->m_flags & TF_KINDMASK) == TF_ARRAY) {
        unsigned long n = ty->m_info;
        if (n == 0)
            return 0;
        return ty->getSizeof() * (n - P_init_stk->m_count);
    }
    if (!(ty->m_flags >> 10 & 1)) {
        if (SYMKIND(sym) == SK_FIELD && !Last_was_field) {
            Last_was_field = stk->m_type;
            Last_offset = sym->m_offset;
            Last_value = 0;
            Last_was_skipped = true;
        }
        return ty->getSizeofAllocation();
    }
    // a struct/union: add up the members not yet reached
    if (Last_was_field) {
        C_value.m_lo = (long)Last_value;
        C_value.m_hi = (long)(Last_value >> 32);
        emit_end_of_bitfield(sym->m_iter->m_cur->sym());
    }
    unsigned long total = 0;
    int depth = 0;
    SLSymbolBucket_t* b = sym->m_iter ? sym->m_iter->m_cur : 0;
    while (b) {
        unsigned char k = b->kind();
        if (k >= 1 && IS_DATAKIND(k) && b->m_id == g_idAbstract && (b->b4() & 8)) {
            depth++;
            if (depth < 2)
                total += b->m_type->getSizeofAllocation();
        } else if (IS_DATAKIND(k) && (b->b4() & 0x10)) {
            depth--;
            if (depth < 0)
                break;
        } else if (depth <= 0) {
            unsigned long add;
            if (k == SK_FIELD) {
                while ((b->m_next && b->m_next->m_id != g_idAbstract && b->m_offset == b->m_next->m_offset)) {
                    b = b->m_next;
                    if (b)
                        b = b->m_next;
                }
                if (Last_was_field) {
                    Last_was_field = 0;
                    add = 0;
                } else {
                    add = sizeof_bt[b->m_type->getMostBasicType()->m_flags & 0xf];
                }
            } else if (b->m_id == g_idAbstract) {
                add = b->m_offset;
            } else {
                add = b->m_type->getSizeofAllocation();
            }
            total += add;
        }
        if (!b)
            break;
        b = b->m_next;
    }
    sym->m_iter = 0;
    Last_was_field = 0;
    return total;
}

// @ 0x10a30610
// The element count of the first stack level that has one
unsigned long __fastcall get_sub()
{
    int i = 0;
    while (In_stack[i].m_count == 0)
        i++;
    return In_stack[i].m_count;
}

// @ 0x10a30640
// regs: sym (dead). Close up after an initialiser
void __fastcall FinishUserInit(Symbol_t* sym)
{
    if (pSkipCodeBasedData) {
        LabelToil(pSkipCodeBasedData);
        pSkipCodeBasedData = 0;
    }
    Hold_I_DATA = 0;
    if (g_State2 & ST2_BROWSER) {
        pSbr->LeaveBlock();
        g_State2 &= ~ST2_BROWSER;
    }
    if (!(g_State1 & ST1_AUTO) || (g_State1 & ST1_EARLY))
        end_data();
}

// @ 0x10a306b0
// regs: sym eax
void __fastcall finish_init(Symbol_t* sym)
{
    if (In_index < 0)
        return;
    InternalFinishInit(sym);
    if ((g_State2 & ST2_INITING) && !(g_State3 & ST3_C_EXT)) {
        g_State2 &= ~ST2_INITING;
        sym->m_f3 &= ~8;
    }
    FlushStringInits();
}

// @ 0x10a306f0
// regs: sym edi. The closing brace of the whole initialiser: fix up an incomplete array's type
void __fastcall InternalFinishInit(Symbol_t* sym)
{
    if (Out_funcdef) {
        Base_symbol = 0;
        return;
    }
    if (!sym) {
        Base_symbol = 0;
        return;
    }
    if (In_index == -1)
        return;
    if (P_init_stk->m_f12 & IF_SKIP) {
        if (In_index >= 0) {
            In_index--;
            P_init_stk = &In_stack[In_index];
        }
        return;
    }
    pop_curly();
    bool openArray = (sym->m_f4 & 4) && (sym->m_f4 & 1);
    Type_t const* ty = sym->m_type;
    bool hasTagDef = false;
    if (ty->m_flags >> 10 & 1) {
        Symbol_t* tag = (ty->m_flags >> 10 & 1) ? (Symbol_t*)ty->m_info : 0;
        if (tag->m_f4 & 1)
            hasTagDef = true;
    }
    if (openArray) {
        sym->m_f4 &= ~1;
        unsigned long cnt = get_sub();
        Type_t const* base = (ty->m_flags & TF_DERIVED) ? ty : 0;
        sym->m_type = fix_indir(ty, base->m_bits, base->m_flags, (u_ivalue const*)&cnt);
        if ((sym->m_f3 & 0x40) && SYMKIND(sym) == SK_OBJECT) {
            Symbol_t* alias = GetLocalStaticAlias(sym);
            alias->m_f4 &= ~1;
            alias->m_type = sym->m_type;
        }
    } else if (hasTagDef) {
        if (pTypeZeroArrayEle) {
            unsigned long esz = pTypeZeroArrayEle->getSizeofAllocation();
            unsigned long n = get_sub();
            SymSizeFindBucket(PchS.m_sizeDict, sym, true)->m_value = esz * n;
        }
        if (sym->HasAliasForLocalStaticVariable()) {
            Symbol_t* alias = GetLocalStaticAlias(sym);
            unsigned long v = SymSizeValueAtKey(PchS.m_sizeDict, sym);
            SymSizeFindBucket(PchS.m_sizeDict, alias, true)->m_value = v;
        }
        pTypeZeroArrayEle = 0;
    }
    FinishUserInit(sym);
    if (Lex_level != 0)
        sym->m_f3 &= ~3;
    Base_symbol = 0;
}

// @ 0x10a30880
// regs: tree edx, sym on the stack. How many bytes a string literal is short of its array (or 0, fixing an open
// array's length to the string's)
unsigned long __fastcall carray_init(Symbol_t* sym, s_tree* tree)
{
    if (In_index >= 0)
        return 0;
    Type_t const* ty = sym->m_type;
    Type_t const* d = (ty->m_flags & TF_DERIVED) ? ty : 0;
    if (d->m_info != 0)
        return d->m_info * ((tree->m_wide & 1) + 1) - tree->m_cb;
    Type_t nt;
    nt.m_flags = d->m_flags;
    nt.m_bits = d->m_bits;
    nt.m_sub = ty->m_sub;
    nt.m_info = tree->m_cb / ((tree->m_wide & 1) + 1);
    nt.m_x0c = 0;
    nt.m_x10 = 0;
    sym->m_type = hash_type(&nt);
    return 0;
}

// @ 0x10a30940
// regs: tree eax. Strip casts that do not change the value's class (and comma operators' left sides)
s_tree* __fastcall skip_cast(s_tree* t)
{
    for (;;) {
        while (t->m_op == 0x20)
            t = t->m_left;
        if (t->m_op != 0xf7)
            return t;
        s_tree* arg = t->m_right;
        if (!arg) {
            t = t->m_left;
            continue;
        }
        Type_t const* ty = t->m_left->m_type;
        Type_t const* b = (ty->m_flags & TF_DERIVED) ? ty : 0;
        if ((((unsigned char const*)b)[2] & 0x18) != 0x18)
            return t;
        Symbol_t* s;
        if ((int)Tokstrings_token[arg->m_op] == 0xac)
            s = (Symbol_t*)arg->m_left->m_left;
        else
            s = (Symbol_t*)arg->m_left;
        if (s->m_type->m_flags & TF_DERIVED)
            return t;
        t = t->m_left;
    }
}

// @ 0x10a309b0
// regs: tree eax. Strip casts to pointer-sized (or wider) integers
s_tree* __fastcall skip_ptr_sized_casts(s_tree* t)
{
    while (t->m_op == 0x20) {
        unsigned short f = t->m_type->m_flags;
        if ((f & TF_KINDMASK) != 0x102 && !(f >> 4 & 1))
            break;
        if (t->m_type->getSizeofBasicType() < 4)
            return t;
        t = t->m_left;
    }
    return t;
}

// @ 0x10a30a00
// regs: sym esi. Write the pending bitfield unit and advance past it
void __fastcall emit_end_of_bitfield(Symbol_t* sym)
{
    if (!Last_was_skipped) {
        emit_datarec(sym);
        if (!(g_State1 & ST1_AUTO))
            Base_offset += sizeof_bt[BaseTypeOf(sym->m_type)->m_flags & 0xf];
    }
}

// @ 0x10a30a50
// Output the integer in C_value (a bitfield unit, or `sym` == 0: padding) as a data record, or for an automatic
// the assignment into the bitfield temporary
void __fastcall emit_datarec(Symbol_t* sym)
{
    if (!(g_State1 & ST1_AUTO)) {
        data_records(sym, build_const(PchS.m_intType, C_value, currentTreeLife), false);
        if (!sym)
            Base_offset += C_value.m_lo;
        return;
    }
    if (!sym) {
        auto_pad();
        return;
    }
    if (pSymBitTemp) {
        s_tree* tmp = SymTree(pSymBitTemp);
        s_tree* cst = build_const(PchS.m_intType, C_value, currentTreeLife);
        s_tree* ext = build_extract(tmp);
        s_tree* v = InternalBinaryTree((e_token_t)0x18, ext, cst);
        v = ExplicitTypeConversion((e_token_t)0, Last_was_field, v);
        init_auto1(sym, v);
        Zero_BitTemp = 1;
        return;
    }
    init_auto1(sym, build_const(PchS.m_intType, C_value, currentTreeLife));
}

// @ 0x10a30b30
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
bool Dictionary<K, V, B, H, Impl>::ValueAtKey(K key, V* pv)
{
    B* b = this->m_buckets[DICT_HASH(key) & (this->m_nBuckets - 1)];
    unsigned int n = 0;
    if (b) {
        do {
            n++;
            if (b->m_key == key) {
                *pv = b->m_value;
                return true;
            }
            b = b->m_next;
        } while (b);
        if (n > 11) {
            Grow();
            return false;
        }
    }
    return false;
}
template bool GolkDict_t::ValueAtKey(Symbol_t*, GlobalObjectLifetimeKind_t*);

// @ 0x10a30ba0
// Double the bucket array, splitting each chain by the new hash bit
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
void Dictionary<K, V, B, H, Impl>::Grow()
{
    unsigned int old = this->m_nBuckets;
    B** nb = new (this->m_life) B*[old * 2];
    for (unsigned int i = 0; i < this->m_nBuckets; i++) {
        B** hi = &nb[this->m_nBuckets + i];
        B** lo = &nb[i];
        for (B* b = this->m_buckets[i]; b; b = b->m_next) {
            if ((this->m_nBuckets & DICT_HASH(b->m_key)) == 0) {
                *lo = b;
                lo = (B**)b;
            } else {
                *hi = b;
                hi = (B**)b;
            }
        }
        *hi = 0;
        *lo = 0;
    }
    this->m_nBuckets = old * 2;
    this->m_buckets = nb;
}
// @ 0x10a30ba0
template void SegInfoDict_t::Grow();
template void GolkDict_t::Grow();

// @ 0x10a30c50
bool Symbol_t::HasAliasForLocalStaticVariable() const
{
    return (m_f3 & 0x40) && SYMKIND(this) == SK_OBJECT;
}

// @ 0x10a30c70
// regs: tree ecx, sym esi
void Symbol_t::set_ConstantExpression(s_tree* t)
{
    if (!(t->m_f7 & 2)) {
        t = copy_tree_with_life(t, LIFE_0);
    } else if (((unsigned char*)t)[0x1c] == 0) {
        ExtendedTree_t* e = copy_extended_tree_with_life((ExtendedTree_t*)t, LIFE_0);
        m_f4 |= 0x20;
        m_constExpr = (s_tree*)e;
        return;
    }
    m_f4 |= 0x20;
    m_constExpr = t;
}

// @ 0x10a30ca0
bool Type_t::isConstExtendedIntegral() const
{
    Type_t const* t = this;
    if ((m_flags & TF_KINDMASK) == TF_ARRAY)
        t = m_sub->getFirstNonArrayType();
    return (((unsigned char const*)t)[2] >> 5 & 1) && (m_flags & 0x210);
}

// @ 0x10a30ce0
bool Type_t::isCLRcall() const
{
    Type_t const* t = this;
    if ((m_flags & TF_KINDMASK) == TF_ARRAY)
        t = m_sub->getFirstNonArrayType();
    return (((unsigned char const*)t)[2] & 0x1f) == 5;
}

// @ 0x10a30d20
// Is the global sym per-process / per-appdomain data under /clr (its lifetime kind is recorded in a table)
template<> bool Symbol_t::IsPerProcessOrAppDomain<0>(bool dflt) const
{
    if (PchC.m_b3b && (SYMKIND(this) == SK_OBJECT || SYMKIND(this) == 3) &&
        (SC3(m_sclass) == 2 || SC3(m_sclass) == 3 || SC3(m_sclass) == 1)) {
        if (g_golkDict) {
            GlobalObjectLifetimeKind_t kind;
            if (g_golkDict->ValueAtKey(const_cast<Symbol_t*>(this), &kind))
                return kind == GOLK_0;
        }
        return dflt;
    }
    return false;
}
INL
