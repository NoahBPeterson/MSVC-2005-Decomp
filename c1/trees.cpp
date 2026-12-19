// trees.obj: expression trees (s_tree): creation, copying, integral promotions, operand type checking.
// c1.dll 0x10a3eb50-0x10a433c1, 49 functions. Status: src/c1/trees.md.
#include "c1.h"
#define C1_FILE "trees.c"

/* local declarations: to merge into the shared headers */

// Message numbers are plain ints in the original's calls; the enums are ours.
enum WarningNumber { WARNING_DUMMY = 0 };
#define ERR(n) ((ErrorNumber)(n))
#define WRN(n) ((WarningNumber)(n))
bool __cdecl warning(int level, WarningNumber, ...);                                       // 0x10a50aa0

// Tokens are 16-bit codes; Tokstrings_token[tok] maps one to its class (0x10a75868), Tokstrings_properties[tok] to
// its property bits (0x10a760f8). Numbers below are the token codes seen in the original.
enum e_token_t { TOKEN_DUMMY = 0 };
enum tokProp_e { TOKPROP_4 = 4, TOKPROP_8 = 8 };    // bits in Tokstrings_properties tested by FPossiblePrecedenceError
enum shape_e { SHAPE_DUMMY = 0 };
enum error_placement_e { PLACE_DUMMY = 0 };
extern e_token_t const Tokstrings_token[];                                                 // 0x10a75868
extern unsigned int const Tokstrings_properties[];                                         // 0x10a760f8
#define TOK(n) ((e_token_t)(n))
extern char sizeof_bt[16];                           // 0x10a7524c size in bytes of each basic type code

class Symbol_t;
class Type_t;
struct s_tree;

struct Member_t {                                    // linked list at Type_t +0x0c (UDT members/bases) [I]
    unsigned char m_unk00[8];
    void* m_key;                                     // +0x08 [C 0x10a3f500]
    unsigned char m_unk0c[0x0c];
    struct Link_t* m_link;                           // +0x18 [C 0x10a3f500]
};
struct Link_t {
    unsigned char m_unk00[0x0c];
    Member_t* m_next;                                // +0x0c [C 0x10a3f500]
};

// A type node (hash-consed by hash_type). m_kind: low nibble = basic type code (index into sizeof_bt);
// 0x10 integral, 0x20 floating, 0x40 void, 0x100 derived (pointer/array/function/reference: m_base is the target),
// 0x200 enum, 0x400 class/struct/union, 0x800 [I]. Derived codes (kind & 0x10f): 0x102 pointer, 0x103 array,
// 0x104 [I], 0x106 function. m_mods: low bits qualifiers/based attributes (0x18 based kind, 0x7e0 cv).
class Type_t {
public:
    unsigned short m_kind;                           // +0x00
    unsigned short m_mods;                           // +0x02
    Type_t const* m_base;                            // +0x04
    unsigned long m_u8;                              // +0x08 array size / param list / tag [I]
    Member_t* m_members;                             // +0x0c [C 0x10a3f500]
    unsigned long m_u10;                             // +0x10

    bool isUnsigned() const;                                                               // 0x10a1d780
    bool isSize_t() const;                                                                 // 0x10a294d0
    bool isAddress() const;                                                                // 0x10a21880
    bool isDataAddress() const;                                                            // 0x10a24600
    bool isPointer() const;                                                                // 0x10a24650
    bool isBasedPointerToData() const;                                                     // 0x10a24620
    bool isReferenceToFunction() const;                                                    // 0x10a2df30
    bool isBased() const;                                                                  // 0x10a218b0
    bool isSinglePointerToData() const;                                                    // 0x10a1c710
    bool isPTM() const;                                                                    // 0x10a2df90
    bool isConst() const;                                                                  // 0x10a264e0
    unsigned long getSizeof() const;                                                       // 0x10a319a0
    unsigned long getSizeofAllocation() const;                                             // 0x10a31ac0
    unsigned long getSizeofBasicType() const;                                              // 0x10a43430
    Type_t const* getMostBasicType() const;                                                // 0x10a05e80
    Type_t const* getFirstNonArrayType() const;                                            // 0x10a05e40
    Symbol_t* getUDTTag() const;                                                           // 0x10a265b0
    bool isInfoEquivalent(Type_t const*) const;                                            // 0x10a36130
    bool sameIndirectionAs(Type_t const*) const;                                           // 0x10a441b0
    Type_t const* getTypePointerTo(unsigned short) const;                                  // 0x10a440d0
    static Type_t const* __fastcall createType(unsigned short, unsigned short, Symbol_t*);// 0x10a24680

    bool sameBasicTypeAs(Type_t const*) const;                                             // 0x10a432c0
    Type_t const* updateModifiersAndQualifiers(unsigned short) const;                      // 0x10a43300
};

class Symbol_t {
public:
    unsigned char m_k0;                              // +0x00 low 5 bits: symbol kind (7, 8, 10, 11, 0x0e ...)
    unsigned char m_k1;                              // +0x01
    unsigned char m_k2;                              // +0x02
    unsigned char m_unk03[0x15];
    Type_t const* m_type;                            // +0x18 [C 0x10a42e40]
    unsigned long m_unk1c;
    unsigned long m_flags;                           // +0x20
    unsigned char m_f24;                             // +0x24 bit 1 [C 0x10a43020]
    unsigned char m_unk25;
    unsigned char m_f26;                             // +0x26 bit 3 [C 0x10a43020]
    unsigned char m_unk27[7];
    unsigned short m_f2e;                            // +0x2e bit 10 (UDT tag flag) [C 0x10a43020]
    unsigned char m_unk30[4];
    void IncrementRefCount();                                                              // 0x10a352d0
    void isAddressed(bool);                                                                // 0x10a2ae10
    Symbol_t* SegmentInfo() const;                                                         // 0x10a06060
};

// A tree node (0x18 bytes). m_f5: bit 0 "size_t sized", bits 1-3 value size code (EncodeValueSize);
// m_f6: bits 0-2 node kind (1 unary, 2 binary, 3 constant, 4 symbol, 5 string), bit 3 / 5 / 7 flags.
struct s_tree {
    unsigned short m_op;                             // +0x00 token (0x21: paren node, original in m_op2)
    unsigned short m_op2;                            // +0x02
    unsigned char m_f4;                              // +0x04 bit 1 (2), bit 6 (0x40), bit 7 (0x80)
    union {
        unsigned char m_f5;                          // +0x05
        struct {
            unsigned char fSzT : 1;
            unsigned char size : 3;
            unsigned char f5_4 : 1;
        };
    };
    union {
        unsigned char m_f6;                          // +0x06
        struct {
            unsigned char kind : 3;
            unsigned char b3 : 1;
            unsigned char b4 : 1;
            unsigned char b5 : 1;
            unsigned char b6 : 1;
            unsigned char b7 : 1;
        };
    };
    unsigned char m_f7;                              // +0x07 bit 0
    Type_t const* m_type;                            // +0x08
    s_tree* m_parent;                                // +0x0c
    union {
        s_tree* m_left;                              // +0x10
        unsigned long m_lo;                          // constant value (low)
        void* m_ptr;                                 // string bytes / real constant
        Symbol_t* m_sym;
    };
    union {
        s_tree* m_right;                             // +0x14
        long m_hi;                                   // constant value (high) / string length (ushort)
    };

    bool TypeIsPtr64() const;                                                              // 0x10a43340
    s_tree* AddUnaryNode(e_token_t, Type_t const*) const;                                  // 0x10a43380
    bool TypeIsPointer() const;                                                            // 0x10a245d0
    bool TypeIsAddress() const;                                                            // 0x10a21850
    bool TypeIsBased() const;                                                              // 0x10a29490
    s_tree* PruneArgumentExpressions(lifetime_e);                                          // 0x10a3ee60
};
C1_SIZE(s_tree, 0x18);

class ExtendedTree_t : public s_tree {               // 0x20 bytes: a tree plus an annotation [C 0x10a3f200]
public:
    ExtendedTree_t(ExtendedTree_t const& o) : m_extra(o.m_extra), m_fCopy(1) {}
    unsigned long m_extra;                           // +0x18
    unsigned char m_fCopy;                           // +0x1c
};

struct u_value { unsigned long m_lo; long m_hi; };   // C_value 0x10ab5ef8 (8 bytes used here)
union u_ivalue { long l; };
struct s_realt { unsigned long w[3]; };              // 12-byte real constant
struct rcon { s_realt m_val; };

struct PchS_s {                                      // 0x10a8a4f0: the predefined types, among much else [C]
    unsigned char m_unk00[0x94];
    Type_t const* tInt;                              // +0x94 [C 0x10a3ee00]
    Type_t const* tPtrdiff;                          // +0x98 [C 0x10a3f660]
    unsigned char m_unk9c[0x0c];
    Type_t const* tULong;                            // +0xa8 [C 0x10a3f250]
    unsigned char m_unkac[0x18];
    Type_t const* tUInt;                             // +0xc4 [C 0x10a3f250]
    unsigned char m_unkc8[8];
    Type_t const* tVoid;                             // +0xd0 [C 0x10a3f660]
    unsigned char m_unkd4[0x0c];
    Type_t const* tSizeU;                            // +0xe0 [C 0x10a3f660]
};
struct PchC_s {                                      // 0x10a8b2e8
    unsigned char m_unk00[4];
    bool fStrict;                                    // +0x04 [C 0x10a3f600] non-zero: stricter diagnostics
};
extern PchS_s PchS;                                                                        // 0x10a8a4f0
extern PchC_s PchC;                                                                        // 0x10a8b2e8
extern bool fWp64;                                                                         // 0x10a8bc88 [I]
extern void* pSymSimd;                                                                     // 0x10a8aec4 [I]
extern lifetime_e currentTreeLife;                                                         // 0x10a8a300
extern int Nsilent_errors;                                                                 // 0x10a8bce0
extern int UnEvaluatedExpressionDepth;                                                     // 0x10a8bd44
extern unsigned char blkDefaultNoneScope;                                                  // 0x10aa492b
extern bool Out_funcdef;                                                                   // 0x10ab1de3
extern int Nerrors;                                                                        // 0x10ab5ec0
extern u_value C_value;                                                                    // 0x10ab5ef8
extern Symbol_t* Current_function;                                                         // 0x10ab5f40
extern unsigned char const kindMaskTable[8];                                               // 0x10a81c60 TreeFinder_t masks
struct IncrParseMgr {                                // vtable slot +0x48 queried by InternalAddressOf [C 0x10a40fb0]
    virtual void v0() {}
    virtual void v1() {}
    virtual void v2() {}
    virtual void v3() {}
    virtual void v4() {}
    virtual void v5() {}
    virtual void v6() {}
    virtual void v7() {}
    virtual void v8() {}
    virtual void v9() {}
    virtual void v10() {}
    virtual void v11() {}
    virtual void v12() {}
    virtual void v13() {}
    virtual void v14() {}
    virtual void v15() {}
    virtual void v16() {}
    virtual void v17() {}
    virtual int Query() = 0;                         // +0x48
};
extern IncrParseMgr* pIPM;                                                                 // 0x10aa4ac4

class OmpPrivatizedSyms_t {
public:
    struct Value { unsigned long m_unk0; unsigned long m_flags; };                         // flags +4 bit 3 [C 0x10a43020]
    void CheckAvailable(Symbol_t*);                                                        // 0x10a61750
private:
    Value* GetValue(Symbol_t*) const;                                                      // 0x10a61620
    friend s_tree* __fastcall PrepareLvalue(s_tree*, int);
};
extern OmpPrivatizedSyms_t OmpSyms;                  // GetValue/CheckAvailable work on statics; the object is a dummy

class TreeFinder_t {
public:
    virtual bool IsMatch(s_tree*) = 0;               // slot 0 [C 0x10a431e0]
    bool CheckTree(s_tree*);                                                               // 0x10a431e0
    bool m_fLeft;                                    // +0x04
    bool m_fRight;                                   // +0x05
    unsigned char m_pad06[2];
    unsigned char m_mask;                            // +0x08 kind bits to test [C 0x10a431e0]
};

// functions of other modules
s_tree* __fastcall Convert(e_token_t, Type_t const*, s_tree*, int);                        // 0x10a5b400 cast.obj
s_tree* __fastcall ConvertConstantTree(e_token_t, Type_t const*, s_tree*);                 // 0x10a5abc0 cast.obj
void __fastcall CheckLossOfData(e_token_t, s_tree*, Type_t const*);                        // 0x10a5a5f0 cast.obj
s_tree* __fastcall ConvertToBased(Type_t const*, s_tree*);                                 // 0x10a21640 based.obj
s_tree* __fastcall DeBase(s_tree*);                                                        // 0x10a21750 based.obj
unsigned char __fastcall ValueSize(__int64);                                               // 0x10a230e0 const.obj
s_tree* __fastcall build_const(Type_t const*, u_value const&, lifetime_e);                 // 0x10a23230 const.obj
s_tree* __fastcall BuildCint(long);                                                        // 0x10a234a0 const.obj
s_tree* __fastcall crush_bcons(s_tree*, s_tree*, s_tree*);                                 // 0x10a23540 const.obj
rcon* __fastcall newreal(s_realt*, lifetime_e);                                            // 0x10a24540 const.obj
rcon* __fastcall copy_real_with_life(s_realt, lifetime_e);                                 // 0x10a24580 const.obj
int __fastcall FMneg(unsigned char);                                                       // 0x10a62d70 (__FMneg)
unsigned long __fastcall NonZeroSizeOfType(Type_t const*);                                 // 0x10a31980 sizes.obj
s_tree* __fastcall BuildIdent(Symbol_t*, bool);                                            // 0x10a2abb0 gramut.obj
Type_t const* __fastcall hash_type(Type_t*);                                               // 0x10a43640 types.obj
Type_t const* __fastcall fix_indir(Type_t const*, unsigned short, unsigned short, u_ivalue const*); // 0x10a438b0
Type_t const* __fastcall ChangeFabPFunc(Type_t const*, int);                               // 0x10a438f0
bool __fastcall TypesAreEqualFullCheck(Type_t const*, Type_t const*);                      // 0x10a44220

// dictionaries (only what build_snode instantiates; the real templates belong to dict.obj / symbols.obj)
template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);
template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket {
    DictionaryBucket* m_next;
    K m_key;
    V m_value;
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class ExtensibleDictionaryNoMoveToFront {
public:
    lifetime_e m_life;
    unsigned int m_nBuckets;
    B** m_buckets;
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
class Dictionary : public Impl {
public:
    V ValueAtKey(K key);
};
typedef DictionaryBucket<unsigned long, Symbol_t*, &BucketEq<unsigned long>, &GenericHash> SegInfoBucket_t;
typedef ExtensibleDictionaryNoMoveToFront<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash> SegInfoImpl_t;
typedef Dictionary<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash, SegInfoImpl_t> SegInfoDict_t;
extern SegInfoDict_t* pSegInfoDict;                                                        // 0x10a8ad3c

// Allocate a tree node from the current tree lifetime heap (VirtualHeap::AllocEven, 0x18 bytes).
static __forceinline s_tree* NewTree()
{
    return (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(sizeof(s_tree));
}

// forward declarations of this module (mangled names must match the PDB's)
unsigned char __fastcall EncodeValueSize(unsigned long);
Type_t const* __fastcall GetTypeForIntegralPromotion(Type_t const*);
s_tree* __fastcall PerformIntegralPromotion(s_tree*);
s_tree* __fastcall PerformIntegralPromotionForEnumInSwitch(s_tree*);
Type_t const* __fastcall GetTypeForBigIntegralPromotion(Type_t const*, s_tree**);
void __fastcall PerformBinaryIntegralPromotion(s_tree**, s_tree**);
s_tree* __fastcall PerformUnaryIntegralPromotion(Type_t const*, s_tree*);
s_tree* __fastcall NoOpTree();
s_tree* __fastcall build_arg_node(s_tree*, s_tree*, Type_t const*);
s_tree* __fastcall copy_arg_tree_with_life(s_tree*, lifetime_e);
s_tree* __fastcall copy_tree_with_life(s_tree*, lifetime_e);
ExtendedTree_t* __fastcall copy_extended_tree_with_life(ExtendedTree_t*, lifetime_e);
Type_t const* __fastcall result_type(Type_t const*, Type_t const*, bool);
s_tree* __fastcall build_extract(s_tree*);
s_tree* __fastcall AddUnaryNode(e_token_t, Type_t const*, s_tree*);
void __fastcall SetValueSizeFromType(s_tree*, Type_t const*);
s_tree* __fastcall ArrayToPointerStandardConversion(s_tree*);
bool __fastcall FPossiblePrecedenceError(s_tree*, s_tree*, tokProp_e);
s_tree* __fastcall InternalBinaryTree(e_token_t, s_tree*, s_tree*);
Type_t const* __fastcall pTypeArrayToPointer(s_tree*);
s_tree* __fastcall FindSUPointer(s_tree*);
s_tree* __fastcall InternalUnaryTree(e_token_t, s_tree*);
s_tree* __fastcall InternalAddressOf(s_tree*, int);
bool __fastcall FSignedUnsignedMismatch(e_token_t, s_tree*, s_tree*);
bool __fastcall IllegalPointerArithmetic(Type_t const*, e_token_t, error_placement_e);
e_token_t __fastcall CheckAssumeArgumentHelper(s_tree*);
bool __fastcall type_check(s_tree*);
bool __fastcall trtr_type(e_token_t, s_tree*, s_tree*, bool*);
bool __fastcall tytr_type(e_token_t, Type_t const*, s_tree*, bool*);
void __fastcall WarnFuncDataPtr();
bool __fastcall tyty_type(e_token_t, Type_t const*, Type_t const*, bool*);
int __fastcall FuncArgCheck(Type_t const*, Type_t const*);
int __fastcall CheckQualifier(e_token_t, unsigned short, unsigned short, int, int);
void __fastcall CheckBasedAttributes(Type_t const*, Type_t const*);
int __fastcall SameAttributes(unsigned short, unsigned short);
s_tree* __fastcall BinaryTreeLeft(e_token_t, s_tree*, s_tree*);
s_tree* __fastcall MakeComma(s_tree*, s_tree*);
s_tree* __fastcall BinaryTree(e_token_t, s_tree*, s_tree*, Type_t const*);
s_tree* __fastcall build_snode(Symbol_t*, bool);
bool __fastcall IsLegalOperatorForUDT(e_token_t, shape_e, bool, bool);
bool __fastcall not_stun(e_token_t, shape_e, Type_t const*, Type_t const*);
s_tree* __fastcall PrepareLvalue(s_tree*, int);
int __fastcall CountRightNodes(s_tree*);

// @ 0x10a3eb50
// number of significant bits of a size, i.e. log2 + 1 (the 3-bit value-size code)
unsigned char __fastcall EncodeValueSize(unsigned long v)
{
    unsigned char n = 0;
    while ((v >>= 1) != 0)
        n++;
    return n + 1;
}

// @ 0x10a3eb70
// integral promotion target of a type: int for integral types of size < 4 (and for enums), else none
Type_t const* __fastcall GetTypeForIntegralPromotion(Type_t const* t)
{
    unsigned short k = t->m_kind;
    if (k & 0x10) {
        if (sizeof_bt[k & 0xf] > 3)
            return 0;
        return PchS.tInt;
    }
    if (k & 0x200) {
        Type_t const* r = GetTypeForIntegralPromotion(PchS.tInt);
        if (r == 0)
            r = PchS.tInt;
        return r;
    }
    return 0;
}

// @ 0x10a3ebc0
// regs: t eax
s_tree* __fastcall PerformIntegralPromotion(s_tree* t)
{
    if (t == 0)
        return 0;
    Type_t const* to = GetTypeForIntegralPromotion(t->m_type);
    if (to == 0)
        return t;
    return Convert(TOK(0x20), to, t, 0);
}

// @ 0x10a3ebf0
// regs: t eax
s_tree* __fastcall PerformIntegralPromotionForEnumInSwitch(s_tree* t)
{
    if (t == 0)
        return 0;
    Type_t const* to = GetTypeForIntegralPromotion(t->m_type);
    if (to == 0)
        return t;
    return Convert(TOK(0x20), to, t, 1);
}

// @ 0x10a3ec20
// regs: pp edi (the tree to convert), tp on the stack (the other operand's type)
// The type *pp should be converted to so it matches tp (usual arithmetic conversions); may convert *pp itself.
Type_t const* __fastcall GetTypeForBigIntegralPromotion(Type_t const* tp, s_tree** pp)
{
    unsigned short k = (*pp)->m_type->m_kind;
    if ((k & 0x210) == 0) {
        if ((k & 0x20) == 0 || (tp->m_kind & 0x20) == 0 ||
            sizeof_bt[tp->m_kind & 0xf] <= sizeof_bt[k & 0xf])
            return 0;
    } else {
        unsigned short k2 = tp->m_kind;
        if ((k2 & 0x310) == 0) {
            int e = k & 0xf;
            if ((k2 & 0x20) == 0) {
                if (sizeof_bt[e] > 3)
                    return 0;
                return PchS.tInt;
            }
            if (sizeof_bt[e] < 4)
                *pp = Convert(TOK(0x20), PchS.tInt, *pp, 0);
        } else {
            char s2 = (k2 & 0x100) ? 4 : sizeof_bt[k2 & 0xf];
            char s1 = sizeof_bt[k & 0xf];
            if (s2 < 5 && s1 < 4)
                return PchS.tInt;
            if (s2 <= s1)
                return (k & 0x200) ? PchS.tInt : 0;
        }
    }
    return tp;
}

// @ 0x10a3ed30
// regs: pa eax, pb on the stack
void __fastcall PerformBinaryIntegralPromotion(s_tree** pa, s_tree** pb)
{
    if (*pa != 0 && ((*pa)->m_type->m_kind & 0x100) == 0) {
        Type_t const* t = GetTypeForBigIntegralPromotion((*pb)->m_type, pa);
        if (t != 0)
            *pa = Convert(TOK(0x20), t, *pa, 0);
    }
    if (*pb != 0 && ((*pb)->m_type->m_kind & 0x100) == 0) {
        Type_t const* t = GetTypeForBigIntegralPromotion((*pa)->m_type, pb);
        if (t != 0)
            *pb = Convert(TOK(0x20), t, *pb, 0);
    }
}

// @ 0x10a3edb0
// regs: other edx, t on the stack
s_tree* __fastcall PerformUnaryIntegralPromotion(Type_t const* other, s_tree* t)
{
    if (t == 0)
        return 0;
    if ((t->m_type->m_kind & 0x100) == 0) {
        Type_t const* to = GetTypeForBigIntegralPromotion(other, &t);
        if (to != 0)
            return Convert(TOK(0x20), to, t, 0);
    }
    return t;
}

// @ 0x10a3ee00
// a constant 0 of type int that stands for "no operation"
s_tree* __fastcall NoOpTree()
{
    s_tree* n = NewTree();
    n->m_f6 = 3;
    n->m_op = 0x21;
    n->m_type = PchS.tInt;
    n->m_lo = 0;
    n->m_hi = 0;
    unsigned char sz = ValueSize(0);
    n->m_f4 |= 0x82;
    n->m_f6 = 0x83;
    n->size = sz;
    return n;
}

// @ 0x10a3ee60
// regs: this eax. A copy of an argument list (all arguments rebuilt as (cast <type of the argument>) placeholders).
// The lifetime is 0 at every call (folded).
s_tree* s_tree::PruneArgumentExpressions(lifetime_e life)
{
    lifetime_e saved = currentTreeLife;
    currentTreeLife = life;
    s_tree* head = NewTree();
    *head = *this;
    Type_t const* ty = this->m_left->m_type;
    s_tree* c = NewTree();
    c->m_f6 = 1;
    c->m_op = 0x20;
    c->m_left = 0;
    c->m_type = ty;
    SetValueSizeFromType(c, ty);
    head->m_left = c;
    c->m_parent = head;
    s_tree* prev = head;
    s_tree* src = this->m_right;
    while (src != 0) {
        s_tree* n = NewTree();
        prev->m_right = n;
        *n = *src;
        n->m_parent = prev;
        ty = src->m_left->m_type;
        c = NewTree();
        c->m_f6 = 1;
        c->m_op = 0x20;
        c->m_left = 0;
        c->m_type = ty;
        SetValueSizeFromType(c, ty);
        n->m_left = c;
        c->m_parent = n;
        prev = n;
        src = src->m_right;
    }
    prev->m_right = 0;
    head->m_parent = prev;
    currentTreeLife = saved;
    return head;
}

// @ 0x10a3efc0
// regs: left esi, right edi
s_tree* __fastcall build_arg_node(s_tree* left, s_tree* right, Type_t const* type)
{
    s_tree* n = NewTree();
    n->m_f6 = 2;
    n->m_op = 0xf9;
    n->m_left = left;
    n->m_right = right;
    n->m_type = type;
    if (left != 0 && left->b3)
        n->m_f6 = 0xa;
    if (right == 0) {
        n->m_parent = n;
    } else {
        n->m_parent = right->m_parent;
        right->m_parent = n;
    }
    if (left != 0)
        left->m_parent = n;
    return n;
}

// @ 0x10a3f020
s_tree* __fastcall copy_arg_tree_with_life(s_tree* t, lifetime_e life)
{
    s_tree* l = copy_tree_with_life(t->m_left, life);
    s_tree* r = t->m_right ? copy_arg_tree_with_life(t->m_right, life) : 0;
    lifetime_e saved = currentTreeLife;
    currentTreeLife = life;
    s_tree* n = build_arg_node(l, r, t->m_type);
    currentTreeLife = saved;
    return n;
}

// @ 0x10a3f070
// life 7 means the current tree lifetime
s_tree* __fastcall copy_tree_with_life(s_tree* t, lifetime_e life)
{
    if (t->m_op == 0xf9)
        return copy_arg_tree_with_life(t, life);
    lifetime_e l = life;
    if (l == 7)
        l = currentTreeLife;
    s_tree* n = (s_tree*)HeapManager::ActiveHeaps[l].AllocEvenInl(sizeof(s_tree));
    *n = *t;
    switch (t->kind) {
    case 1:
        n->m_left = copy_tree_with_life(t->m_left, life);
        n->m_left->m_parent = n;
        return n;
    case 2:
        if (t->m_left != 0) {
            n->m_left = copy_tree_with_life(t->m_left, life);
            if (n->m_left->m_op != 0xf9)
                n->m_left->m_parent = n;
        }
        if (t->m_right != 0) {
            n->m_right = copy_tree_with_life(t->m_right, life);
            if (n->m_right->m_op != 0xf9) {
                n->m_right->m_parent = n;
                return n;
            }
        }
        break;
    case 3:
        if (n->m_type->m_kind & 0x20)
            n->m_ptr = copy_real_with_life(*(s_realt*)t->m_ptr, life);
        break;
    case 5: {
        unsigned short cb = *(unsigned short*)&t->m_right;
        void* p = HeapManager::ActiveHeaps[life].AllocEven((cb + 3) & ~3);
        n->m_ptr = p;
        memcpy(p, t->m_ptr, cb);
    }
    }
    return n;
}

// @ 0x10a3f200
// regs: t edi (the life is always 0)
ExtendedTree_t* __fastcall copy_extended_tree_with_life(ExtendedTree_t* t, lifetime_e life)
{
    ExtendedTree_t* e = new (life) ExtendedTree_t(*t);
    *(s_tree*)e = *copy_tree_with_life(t, life);
    return e;
}

// @ 0x10a3f250
// the common type of two operands (usual arithmetic conversions); fKeepEnum false turns an enum into int/unsigned
Type_t const* __fastcall result_type(Type_t const* a, Type_t const* b, bool fKeepEnum)
{
    if (a == 0)
        return b;
    if (b == 0)
        return a;
    unsigned short ka = a->m_kind;
    if (ka & 0x100) {
        if ((b->m_kind & 0x10f) != 0x102)
            return a;
        if ((b->m_base->m_kind & 0x40) == 0)
            return a;
        return b;
    }
    unsigned short kb = b->m_kind;
    if (kb & 0x100)
        return b;
    Type_t const* r;
    if (ka & 0x20) {
        if ((kb & 0x20) == 0)
            return a;
        if ((kb & 0x28) != 0x28) {
            if (sizeof_bt[ka & 0xf] >= sizeof_bt[kb & 0xf])
                return a;
        }
        return b;
    }
    if (kb & 0x20)
        return b;
    if ((ka & 0x210) == 0)
        return a;
    if ((kb & 0x210) == 0)
        return a;
    if (sizeof_bt[ka & 0xf] > sizeof_bt[kb & 0xf]) {
        r = a;
    } else if (sizeof_bt[ka & 0xf] < sizeof_bt[kb & 0xf]) {
        r = b;
    } else if (a->isUnsigned()) {
        if ((kb & 0x1f) != 0x14) {
            r = a;
        } else if (fWp64 && ((a->m_mods & 0x4000) || (b->m_mods & 0x4000))) {
            r = Type_t::createType(0x4000, 0, (Symbol_t*)0x4014);
        } else {
            r = PchS.tULong;
        }
    } else if ((ka & 0x1f) != 0x14) {
        if (fWp64 && (a->m_mods & 0x4000))
            r = Type_t::createType(b->m_mods | 0x4000, 0, (Symbol_t*)(unsigned long)kb);
        else
            r = b;
    } else if (!b->isUnsigned()) {
        r = a;
    } else if (fWp64 && ((a->m_mods & 0x4000) || (b->m_mods & 0x4000))) {
        r = Type_t::createType(0x4000, 0, (Symbol_t*)0x4014);
    } else {
        r = PchS.tULong;
    }
    if (!fKeepEnum && (r->m_kind & 0x200)) {
        if (r->isUnsigned())
            return PchS.tUInt;
        return PchS.tInt;
    }
    return r;
}

// @ 0x10a3f430
// regs: opd ebx. Dereference node (op 0xac) with the type of its operand.
s_tree* __fastcall build_extract(s_tree* opd)
{
    if (opd == 0)
        return 0;
    Type_t const* t = opd->m_type;
    s_tree* n = NewTree();
    n->m_f6 = 1;
    n->m_op = 0xac;
    n->m_left = opd;
    n->m_type = t;
    SetValueSizeFromType(n, t);
    n->m_f5 |= 0x10;
    if ((n->m_type->m_kind & 0x10f) == 0x102) {
        unsigned short b = n->m_type->m_mods & 0x18;
        if (b == 0x18 || b == 8)
            return DeBase(n);
    }
    return n;
}

// @ 0x10a3f4b0
// regs: type eax, tok and opd on the stack
s_tree* __fastcall AddUnaryNode(e_token_t tok, Type_t const* type, s_tree* opd)
{
    s_tree* n = NewTree();
    n->m_f6 = 1;
    n->m_op = tok;
    n->m_left = opd;
    n->m_type = type;
    SetValueSizeFromType(n, type);
    return n;
}

// @ 0x10a3f500
// regs: type esi, t edi. Sets the node's value-size code from the type (and the "size_t sized" bit for the SIMD tag).
void __fastcall SetValueSizeFromType(s_tree* t, Type_t const* ty)
{
    unsigned short k = ty->m_kind;
    unsigned short b = k & 0x10f;
    if (b == 0x103 || b == 0x102 || b == 0x106 || b == 0x100 || b == 0x104 || (k & 0xa30)) {
        unsigned long sz;
        if (fWp64 && (ty->m_mods & 0x4000))
            sz = 8;
        else
            sz = ty->getSizeofBasicType();
        unsigned char code = EncodeValueSize(sz);
        t->size = code;
        bool f = false;
        if (ty->m_kind == 0x4013) {
            for (Member_t* m = ty->m_members; m != 0; m = m->m_link->m_next) {
                if (m->m_key == pSymSimd) {
                    f = true;
                    break;
                }
            }
        }
        t->fSzT = f;
    }
}

// @ 0x10a3f5e0
// regs: t esi
s_tree* __fastcall ArrayToPointerStandardConversion(s_tree* t)
{
    if ((t->m_type->m_kind & 0x10f) == 0x103)
        t->m_type = pTypeArrayToPointer(t);
    return t;
}

// @ 0x10a3f610
// regs: a esi, b edx, prop edi. "a op b op2" mixes where precedence is easy to get wrong (C4554 style).
bool __fastcall FPossiblePrecedenceError(s_tree* a, s_tree* b, tokProp_e prop)
{
    int tb = (b->m_op == 0x21 && b->m_op2 != 0) ? (int)(short)b->m_op2 : (int)(short)b->m_op;
    if ((Tokstrings_properties[tb] & prop) == 0 || (b->m_f4 & 2) != 0) {
        int ta = (a->m_op == 0x21 && a->m_op2 != 0) ? (int)(short)a->m_op2 : (int)(short)a->m_op;
        if ((Tokstrings_properties[ta] & prop) == 0 || (a->m_f4 & 2) != 0)
            return false;
    }
    return true;
}

// A constant node for a size/count: C_value = v (type int, or the unsigned size type when it does not fit an int).
// (inlined into InternalBinaryTree and InternalUnaryTree at every use; build_const's lifetime is folded)
static __forceinline s_tree* BuildSizeConst(unsigned long v, long hi)
{
    C_value.m_lo = v;
    C_value.m_hi = hi;
    Type_t const* t = ((((long long)C_value.m_hi << 32) | C_value.m_lo) > 0x7fffffffLL) ? PchS.tSizeU : PchS.tInt;
    return build_const(t, C_value, currentTreeLife);
}

// @ 0x10a3f660
// regs: tok ecx, l edx, r on the stack
// Builds the binary node for `l tok r`: promotions, result type, type check, folding of constants (crush_bcons).
// Pointer +/- integer scale the integer by sizeof(*p); pointer - pointer divides by it.
s_tree* __fastcall InternalBinaryTree(e_token_t tok, s_tree* l, s_tree* r)
{
    if (l == 0 || r == 0)
        return 0;
    unsigned char sl = l->size;
    unsigned char sr = r->size;
    unsigned char smin = (sl <= sr) ? sl : sr;
    unsigned char sout = (smin == 0) ? 0 : ((sr > sl) ? sr : sl);
    bool fSzT = (l->fSzT && r->fSzT) ||
                ((l->m_type->isSize_t() || l->fSzT) && sr <= sl) ||
                ((r->m_type->isSize_t() || r->fSzT) && sl <= sr);

    s_tree* L = l;                                   // the left operand after conversions
    int cls = (int)Tokstrings_token[tok];
    if ((unsigned)(cls - 0xd) < 0xe8) {
        switch (cls) {
        case 0xd: case 0xe: case 0x10: case 0x19: case 0x2d: case 0x2e: case 0x39: case 0xf3: case 0xf4:
            goto after_promote;
        default:
            goto not_class;
        case 0x12:
            goto promote_both;
        case 0x1e: {
            Type_t const* lt;
            switch ((int)tok) {
            case 0xe5: case 0xe6: case 0xe8: case 0xea: case 0xec: case 0xed:
                lt = l->m_type;
                if (lt->m_kind & 0x20) {
                    r = PerformIntegralPromotion(r);
                    goto after_promote;
                }
                break;
            default:
                lt = l->m_type;
            }
            r = PerformUnaryIntegralPromotion(lt, r);
            goto after_promote;
        }
        }
    }
not_class:
    if ((unsigned)((int)tok - 0xc) < 0xe4) {
        switch ((int)tok) {
        case 0xc: case 0x18: case 0x1d: case 0x24:
            if ((l->m_type->m_kind & 0x20) == 0) {
                if ((r->m_type->m_kind & 0x20) == 0)
                    goto binary_promote;
                L = PerformIntegralPromotion(L);
            } else {
                r = PerformIntegralPromotion(r);
            }
            break;
        default:
            goto binary_promote;
        case 0x1b:
            goto promote_both;
        case 0xee: case 0xef:
            if (r->kind == 3 && (r->m_type->m_kind & 0x210) != 0) {
                unsigned long sz = l->m_type->getSizeof();
                if (sz != 0) {
                    if (sz < 4)
                        sz = 4;
                    long long v = ((long long)r->m_hi << 32) | r->m_lo;
                    if (r->m_hi < 0 || (long long)((unsigned long long)sz * 8) <= v) {
                        warning(1, WRN(0x125), tok);
                    } else if (tok == TOK(0xef)) {
                        Type_t const* lt = l->m_type;
                        if (lt->isUnsigned()) {
                            unsigned long sz2 = lt->getSizeof();
                            if (sz2 < 4 && (long long)((unsigned long long)sz2 * 8) <= v)
                                warning(1, WRN(0x14d), tok);
                        }
                    }
                }
            }
            L = PerformIntegralPromotion(L);
            r = PerformIntegralPromotion(r);
        }
        goto after_promote;
    }
binary_promote:
    PerformBinaryIntegralPromotion(&L, &r);
    goto after_promote;
promote_both:
    L = PerformIntegralPromotion(L);
    r = PerformIntegralPromotion(r);

after_promote:
    if ((unsigned)((int)tok - 0xe) < 0x21) {
        switch ((int)tok) {
        case 0xf: case 0x12: case 0x16: case 0x1a:
            L = ArrayToPointerStandardConversion(L);
            // fall through
        case 0xe: case 0x2e:
            r = ArrayToPointerStandardConversion(r);
        }
    }

    s_tree* n = NewTree();
    n->m_op = tok;
    n->m_f6 = 2;
    n->m_left = L;
    n->m_right = r;
    n->m_type = 0;
    n->m_f5 = (sout << 1) | (n->m_f5 & 0xf0) | fSzT;

    switch ((int)tok) {
    case 8: case 9: case 0xa: case 0xb: case 0xc: case 0x18: case 0x1d:          // case 0 (falls into 7)
        if (FPossiblePrecedenceError(l, r, TOKPROP_8))
            warning(3, WRN(0x22a), tok);
        // fall through
    case 0x17: case 0x23: case 0x24:                                            // case 7
        n->m_type = result_type(L->m_type, r->m_type, false);
        if (type_check(n))
            return crush_bcons(L, r, n);
        break;

    case 0xd: case 0x19:                                                        // case 1: relational/logical
    case_1:
        n->m_f5 &= 0xfe;
        n->m_type = PchS.tInt;
        if (!type_check(n))
            return n;
        return crush_bcons(L, r, n);

    case 0xdf: case 0xe0: case 0xe1: case 0xe2: case 0xe3: case 0xe4:          // case 11: comparisons
        if (L->kind == 5 || r->kind == 5)
            warning(4, WRN(0x82), tok);
        FSignedUnsignedMismatch(tok, L, r);
        goto case_1;

    case 0xe: case 0x2e: case 0xde: case 0xe5: case 0xe6: case 0xe7: case 0xe8: case 0xe9:
    case 0xea: case 0xeb: case 0xec: case 0xed:                                 // case 2: assignment
        n->m_type = L->m_type;
        if (type_check(n)) {
            if ((tok == TOK(0xeb) || tok == TOK(0xe7)) && L->TypeIsPointer() && (r->m_type->m_kind & 0x210)) {
                n->m_right = InternalBinaryTree(TOK(0x17), r, BuildSizeConst(NonZeroSizeOfType(L->m_type), 0));
            }
            s_tree* lv = PrepareLvalue(L, tok != TOK(0x2e));
            n->m_left = lv;
            if (lv == 0) {
                error(ERR(0x83a), tok);
                return n;
            }
            if (n->TypeIsBased()) {
                if (tok == TOK(0x2e) || tok == TOK(0xe))
                    n->m_right = ConvertToBased(n->m_type, n->m_right);
                return DeBase(n);
            }
            return n;
        }
        break;

    case 0xf: {                                                                 // case 3: colon
        Type_t const* lt = L->m_type;
        Type_t const* rt = r->m_type;
        if (lt == PchS.tVoid || TypesAreEqualFullCheck(lt, PchS.tVoid) ||
            rt == PchS.tVoid || TypesAreEqualFullCheck(rt, PchS.tVoid))
            n->m_type = PchS.tVoid;
        else
            n->m_type = result_type(lt, rt, true);
        n->m_type = n->m_type->updateModifiersAndQualifiers(rt->m_mods | lt->m_mods);
        trtr_type(tok, r, L, 0);
        if (n->TypeIsPointer()) {
            if (L->b7 && r->b7) {
                n->m_f6 |= 0x80;
                return n;
            }
            if (L->b7) {
                n->m_type = r->m_type;
                return n;
            }
            if (r->b7)
                n->m_type = L->m_type;
        }
        return n;
    }

    case 0x10:                                                                  // case 4: comma
        goto comma;

    case 0x12: {                                                                // case 5: pointer + integer
        Type_t const* t = L->m_type;
        if (!t->isDataAddress() && r->m_type->isDataAddress()) {
            n->m_left = r;
            n->m_right = L;
            t = r->m_type;
            s_tree* tmp = L;
            L = r;
            r = tmp;
        }
        n->m_type = t;
        if (type_check(n)) {
            s_tree* scaled = InternalBinaryTree(TOK(0x17), r, BuildSizeConst(NonZeroSizeOfType(t), 0));
            n->m_right = scaled;
            if (scaled->kind == 3 && L->m_op == 0x12 && L->m_right->kind == 3) {
                n->m_left = L->m_left;
                s_tree* c = L->m_right;
                unsigned long lo = scaled->m_lo;
                scaled->m_lo += c->m_lo;
                scaled->m_hi += c->m_hi + (scaled->m_lo < lo);
            }
            n->m_type = t->m_base;
            if ((n->m_type->m_kind & 0x10f) == 0x103)
                return n;
            return build_extract(n);
        }
        break;
    }

    case 0x16: {                                                                // case 6: subtraction
        n->m_type = result_type(L->m_type, r->m_type, false);
        Type_t const* lt = L->m_type;
        Type_t const* rt = r->m_type;
        if (!type_check(n))
            break;
        if (!lt->isDataAddress())
            return crush_bcons(L, r, n);
        if (!rt->isDataAddress()) {
            if ((rt->m_kind & 0x210) == 0)
                C1_ICE(0x13bf);
            n->m_right = InternalBinaryTree(TOK(0x17), r, BuildSizeConst(NonZeroSizeOfType(lt), (long)NonZeroSizeOfType(lt) >> 31));
            return n;
        }
        // pointer - pointer: the difference in bytes divided by the element size
        s_tree* a = L;
        while (a->m_op == 0x12)
            a = a->m_left;
        s_tree* b = r;
        while (b->m_op == 0x12)
            b = b->m_left;
        Type_t const* dt;
        if (a->TypeIsPtr64() || b->TypeIsPtr64()) {
            dt = PchS.tPtrdiff;
        } else {
            dt = PchS.tInt;
            if (fWp64) {
                Type_t tmp = *PchS.tInt;
                tmp.m_mods |= 0x4000;
                dt = hash_type(&tmp);
                n->size = EncodeValueSize(4);
            }
        }
        n->m_type = dt;
        s_tree* diff = crush_bcons(L, r, n);
        unsigned long sz = NonZeroSizeOfType(lt);
        if (sz == 1)
            return diff;
        if ((sz & (sz - 1)) == 0) {
            long sh = 1;
            for (unsigned long v = sz >> 2; v != 0; v >>= 1)
                sh++;
            diff->m_f4 |= 2;
            return InternalBinaryTree(TOK(0xef), diff, BuildCint(sh));
        }
        return InternalBinaryTree(TOK(0x23), diff, BuildCint((long)sz));
    }

    case 0x1a: {                                                                // case 8
        Type_t const* lt = L->m_type;
        Type_t const* rt = r->m_type;
        n->m_type = result_type(lt, rt, false);
        if (type_check(n)) {
            if (!lt->isAddress()) {
                if (!rt->isAddress())
                    return crush_bcons(L, r, n);
                n->m_left = r;
                n->m_right = L;
                n->m_type = r->m_type;
                lt = r->m_type;
                rt = L->m_type;
                r = L;
            }
            if ((rt->m_kind & 0x210) == 0)
                C1_ICE(0x133c);
            n->m_right = InternalBinaryTree(TOK(0x17), r, BuildSizeConst(NonZeroSizeOfType(lt), 0));
            return n;
        }
        break;
    }

    case 0x1b:                                                                  // case 9: ?:
        if (!L->TypeIsAddress() && (L->m_type->m_kind & 0x230) == 0) {
            error(ERR(0x86b));
            return 0;
        }
        if (L->kind == 3) {
            s_tree* pick = (L->m_lo == 0 && L->m_hi == 0) ? r->m_right : r->m_left;
            if (pick->m_type == PchS.tVoid || TypesAreEqualFullCheck(pick->m_type, PchS.tVoid)) {
                n = pick;
                r = pick;
            } else {
                n = Convert(TOK(0x86), r->m_type, pick, 0);
            }
        }
    comma:
        n->m_f6 |= 0x20;
        n->size = r->size;
        n->fSzT = r->fSzT;
        n->m_type = r->m_type;
        if (r->b7) {
            n->m_f6 |= 0x80;
            if (r->m_f4 & 0x80)
                n->m_f4 |= 0x80;
        }
        if ((n->m_type->m_kind & 0x10f) == 0x103)
            n->m_type = pTypeArrayToPointer(n);
        return n;

    case 0xdc: case 0xdd: case 0xf3: case 0xf4: {                               // case 10: ++ --
        n->m_type = L->m_type;
        bool ok = type_check(n);
        s_tree* lv = PrepareLvalue(L, 1);
        if (lv == 0) {
            error(ERR(0x839), tok);
            return n;
        }
        if (!ok)
            break;
        n->m_left = lv;
        Type_t const* t = n->m_type;
        if ((t->m_kind & 0x100) == 0) {
            n->m_right = ConvertConstantTree(tok, t, n->m_right);
            return n;
        }
        if ((t->m_kind & 0x10f) == 0x102)
            n->m_right = BuildSizeConst(NonZeroSizeOfType(t), 0);
        if (n->m_type->m_mods & 8)
            return DeBase(n);
        return n;
    }

    case 0xee: case 0xef:                                                       // case 12: shifts
        if (FPossiblePrecedenceError(l, r, TOKPROP_4))
            warning(3, WRN(0x22a), tok);
        n->m_left = L;
        n->m_type = L->m_type;
        if (type_check(n))
            return crush_bcons(L, r, n);
        return (n->m_type->m_kind & 0x210) ? n : 0;
    }
    return 0;
}

// @ 0x10a40590
// regs: t eax. The pointer type an array decays to.
Type_t const* __fastcall pTypeArrayToPointer(s_tree* t)
{
    if (t->m_op == 0xf1 && t->m_left->m_op == 0xfc && (t->m_left->m_type->m_kind & 0x100) == 0)
        warning(PchC.fStrict ? 4 : 1, WRN(0xdf));
    if (t->kind == 5)
        return t->m_type;
    Type_t tmp;
    tmp.m_kind = 0x102;
    tmp.m_mods = 0;
    tmp.m_base = t->m_type->m_base;
    tmp.m_u8 = 0;
    tmp.m_members = 0;
    tmp.m_u10 = 0;
    return hash_type(&tmp);
}

// @ 0x10a40620
// regs: t eax. The sub-expression that holds the struct/union pointer a member access goes through.
s_tree* __fastcall FindSUPointer(s_tree* t)
{
    for (;;) {
        switch ((short)t->m_op) {
        case 2:
        case 0x20:
            return t;
        default:
            return 0;
        case 0xf:
            if (t->m_type != t->m_right->m_type && !TypesAreEqualFullCheck(t->m_type, t->m_right->m_type)) {
                t = t->m_left;
                break;
            }
            t = t->m_right;
            continue;
        case 0xf1:
            return t->m_left;
        case 0xf7:
            t = t->m_left;
            if (t->m_op != 0xac)
                continue;
            // fall through
        case 0x12:
        case 0x34:
        case 0xf0:
            t = t->m_left;
            break;
        }
    }
}

// the integer constant 0 of type int (a "no-op" operand for the comparison/addition of a bare array or float)
static __forceinline s_tree* ZeroConst()
{
    s_tree* z = NewTree();
    z->m_f6 = 3;
    z->m_op = 0x21;
    z->m_type = PchS.tInt;
    z->m_lo = 0;
    z->m_hi = 0;
    unsigned char sz = ValueSize(0);
    z->m_f5 ^= ((sz * 2) ^ z->m_f5) & 0xe;
    z->m_f6 = 0x83;
    return z;
}

// The tail shared by the constant-folding unary operators: truncate the 64-bit value to the width of the type,
// store it in the operand node and give it the result node's type.
static __forceinline s_tree* FoldUnary(s_tree* opd, s_tree* n, unsigned __int64 v)
{
    Type_t const* ty = opd->m_type;
    if ((ty->m_kind & 0x100) == 0 && (ty->isUnsigned() || (__int64)v > 0)) {
        int sh = (8 - sizeof_bt[ty->m_kind & 0xf]) * 8;
        v = (v << sh) >> sh;
    }
    opd->m_type = n->m_type;
    opd->m_lo = (unsigned long)v;
    opd->m_hi = (long)(v >> 32);
    return opd;
}

// @ 0x10a40790
// regs: opd ecx, tok on the stack
s_tree* __fastcall InternalUnaryTree(e_token_t tok, s_tree* opd)
{
    if (opd == 0)
        return 0;
    Type_t const* t = opd->m_type;
    if (t->m_kind == 0x100f && (Nerrors != 0 || Nsilent_errors != 0))
        return opd;
    s_tree* n = AddUnaryNode(tok, t, opd);
    if ((t->m_kind & 0x400) && tok != TOK(0xc) && tok != TOK(0x24) && tok != TOK(0x34) &&
        Tokstrings_token[tok] != TOK(0xac)) {
        error(ERR(0x828), tok, t);
        return 0;
    }
    switch ((int)tok) {
    case 8: case 9: case 0xa: case 0xb: case 0xc:                               // &
        return InternalAddressOf(opd, 0xc);

    case 0x11: {                                                                // !
        unsigned short k = t->m_kind;
        if ((k & 0x103) == 0x101) {
            warning(1, WRN(0x227));
        } else if (k == 0x4106) {
            warning(1, WRN(0x226));
        } else if (!t->isAddress() && (k & 0x230) == 0) {
            error(ERR(0x87b));
            break;
        }
        n->m_type = PchS.tInt;
        if (opd->kind == 3) {
            if (n->m_left->b7)
                opd->m_f6 = 3;
            if ((k & 0x210) == 0 && !opd->m_type->isPointer()) {
                // a floating constant: compare it with zero
                return InternalBinaryTree(TOK(0xdf), opd, ZeroConst());
            }
            return FoldUnary(opd, n, (opd->m_lo == 0 && opd->m_hi == 0) ? 1 : 0);
        }
        break;
    }

    case 0x1c:                                                                  // ~
        if ((t->m_kind & 0x210) == 0) {
            error(ERR(0x87b));
            break;
        }
        opd = PerformIntegralPromotion(opd);
        n->m_type = opd->m_type;
        if (opd->kind == 3) {
            if (n->m_left->b7)
                opd->m_f6 = 3;
            return FoldUnary(opd, n, ~(((unsigned __int64)(unsigned long)opd->m_hi << 32) | opd->m_lo));
        }
        break;

    case 0x34:                                                                  // grouping parentheses
        opd->m_f4 |= 2;
        if ((n->m_type->m_kind & 0x20) == 0 || opd->kind == 3)
            return n;
        if (opd->m_f4 & 0x40)
            n->m_f4 |= 0x40;
        break;

    case 0x80: {                                                                // __assume
        e_token_t bad = CheckAssumeArgumentHelper(opd);
        if (bad != TOK(0x86))
            warning(3, WRN(0x22d), bad);
        n->m_type = PchS.tVoid;
        break;
    }

    case 0xac: {                                                                // *
        unsigned short k = t->m_kind;
        if ((k & 0x10f) == 0x106 || t->isReferenceToFunction()) {
            if (k != 0x4106)
                opd->m_type = ChangeFabPFunc(t, 0);
            return n;
        }
        s_tree* r = n;
        if (t->isPointer()) {
            if ((t->m_mods & 0x18) == 8)
                error(ERR(0x8a6), tok);
            Type_t const* base = t->m_base;
            n->m_type = base;
            if (base->m_kind & 0xa30) {
                unsigned long sz = (fWp64 && (base->m_mods & 0x4000)) ? 8 : base->getSizeofBasicType();
                n->size = EncodeValueSize(sz);
                n->fSzT = base->isSize_t();
            }
            Type_t const* nt = n->m_type;
            if (nt->m_kind & 0x100) {
                unsigned short u = nt->m_kind & 0x10f;
                if (u == 0x103) {
                    opd->m_f6 |= 0x20;
                    unsigned short m = opd->m_type->m_mods & 0x1f;
                    opd->m_type = fix_indir(opd->m_type, (nt->m_mods & 0x7e0) | m, 0x103, (u_ivalue const*)&nt->m_u8);
                    return n;
                }
                if (nt->isBasedPointerToData())
                    return DeBase(n);
                break;
            }
            if (nt->m_kind & 0x40) {
                error(ERR(0x834), tok);
                r = n->m_left;
            }
        } else {
            if ((k & 0x10f) == 0x103)
                return InternalBinaryTree(TOK(0x12), opd, ZeroConst());
            if ((k & 0x103) == 0x101)
                return n;
            error(ERR(0x834), tok);
            r = n->m_left;
        }
        if (opd->kind == 4 && opd->m_op == 2 && r->kind == 1 && r->m_op == 0xac) {
            s_tree* in = r->m_left;
            if (in->kind == 4 && in->m_op == 2)
                in->m_f6 &= 0xdf;
        }
        break;
    }

    case 0xf5:                                                                  // unary minus
        if ((opd->m_type->m_kind & 0x230) == 0) {
            error(ERR(0x87b));
            break;
        }
        opd = PerformIntegralPromotion(opd);
        n->m_type = opd->m_type;
        if (n->m_type->isUnsigned())
            warning(2, WRN(0x92));
        if (opd->kind == 3) {
            if (opd->m_type->m_kind & 0x20) {
                s_realt r = *(s_realt*)opd->m_ptr;
                extern unsigned char bFMneg;                                       // 0x10a8af9d
                if (FMneg(bFMneg))
                    warning(2, WRN(0x38));
                opd->m_ptr = newreal(&r, currentTreeLife);
                return n;
            }
            unsigned __int64 v = -(__int64)(((unsigned __int64)(unsigned long)opd->m_hi << 32) | opd->m_lo);
            if (!opd->m_type->isUnsigned()) {
                int sh = (8 - sizeof_bt[opd->m_type->m_kind & 0xf]) * 8;
                v = (unsigned __int64)(((__int64)(v << sh)) >> sh);
            }
            return FoldUnary(opd, n, v);
        }
        break;

    default:                                                                    // unary plus
        if ((t->m_kind & 0x230) == 0)
            error(ERR(0x87b));
        opd = PerformIntegralPromotion(opd);
        n->m_type = opd->m_type;
        if (opd->kind == 3) {
            if (opd->m_type->m_kind & 0x20)
                return n;
            return FoldUnary(opd, n, ((unsigned __int64)(unsigned long)opd->m_hi << 32) | opd->m_lo);
        }
        break;
    }
    return n;
}

// @ 0x10a40fb0
// regs: opd on the stack, flags on the stack. flags: bit 1 allow non-lvalue function, bit 2 reject register/bitfield.
s_tree* __fastcall InternalAddressOf(s_tree* opd, int flags)
{
    if (opd->kind == 3) {
        error(ERR(0x835), TOK(0xc));
        return opd;
    }
    Type_t const* t = opd->m_type;
    if ((t->m_kind & 0x103) == 0x101) {
        Type_t tmp;
        tmp.m_kind = 0x4106;
        tmp.m_mods = t->m_mods & 0x1f;
        tmp.m_base = t;
        tmp.m_u8 = 0;
        tmp.m_members = 0;
        tmp.m_u10 = 0;
        t = hash_type(&tmp);
    }
    unsigned short k = t->m_kind;
    if ((k & 0x10f) == 0x106 && k == 0x4106) {
        Type_t tmp;
        tmp.m_kind = 0x8106;
        tmp.m_mods = t->m_mods;
        tmp.m_base = t->m_base;
        tmp.m_u8 = 0;
        tmp.m_members = 0;
        tmp.m_u10 = 0;
        Type_t const* nt = hash_type(&tmp);
        opd->m_type = nt;
        if ((nt->m_kind & 0x100) && nt->m_base != 0) {
            Type_t const* mb = nt->getMostBasicType();
            bool chk = true;
            if ((mb->m_mods & 7) != 3) {
                Type_t const* mb2 = nt->getMostBasicType();
                chk = (mb2->m_mods & 7) == 2;
            }
            if (chk && (nt->m_base->m_mods & 0x2000) && pIPM->Query() == 0)
                fatal_varargs(FatalNumber(0x49), C1_SRCDIR C1_FILE, 0x1d7a);
        }
        if (opd->m_op == 2)
            ((Symbol_t*)opd->m_sym)->isAddressed(true);
        return opd;
    }

    s_tree* lv = PrepareLvalue(opd, flags);
    if (lv == 0) {
        unsigned short ok = opd->m_type->m_kind;
        if ((ok & 0x10f) != 0x103) {
            if ((ok & 0x10f) != 0x106 && !opd->m_type->isReferenceToFunction()) {
                if (flags & 2)
                    return opd;
                error(ERR(0x836), TOK(0xc));
                return 0;
            }
            if (ok != 0x8106)
                return opd;
            error(ERR(0x836), TOK(0xc));
            return opd;
        }
        lv = opd;
    }
    if (lv->kind == 4) {
        if ((flags & 4) && (lv->m_sym->m_flags & 7) == 5) {
            error(ERR(0x837), TOK(0xc));
            return lv;
        }
    } else {
        if (lv->m_op == 0xdb && (flags & 4))
            error(ERR(0x838), TOK(0xc));
        if (lv->m_op == 0xf1 && lv->m_left->kind == 3) {
            s_tree* c = lv->m_left;
            s_tree* r = lv->m_right;
            unsigned long old = r->m_lo;
            r->m_lo += c->m_lo;
            r->m_hi += c->m_hi + (r->m_lo < old);
        } else {
            FindSUPointer(lv);
        }
    }
    Type_t const* pt = t->getTypePointerTo((lv->m_type->m_kind & 0x100) ? (lv->m_type->m_mods & 0x600) : 0);
    if (lv->m_op != 0x109) {
        lv->m_type = pt;
        return lv;
    }
    return lv->AddUnaryNode(TOK(0x20), pt);
}

// @ 0x10a41270
// regs: tok ecx, l ebx, r on the stack. Warns when a comparison mixes signed and unsigned operands.
bool __fastcall FSignedUnsignedMismatch(e_token_t tok, s_tree* l, s_tree* r)
{
    Type_t const* rt = r->m_type;
    Type_t const* lt = l->m_type;
    if ((rt->m_kind & 0x10) == 0 || (lt->m_kind & 0x10) == 0)
        return false;
    if (!(rt->m_kind & 0x4000) && !(lt->m_kind & 0x4000))
        return false;
    // an int that was widened from an unsigned value does not count
    if (r->m_op == 0x20 && (rt == PchS.tInt || TypesAreEqualFullCheck(rt, PchS.tInt)) &&
        (r->m_left->m_type->getMostBasicType()->m_kind & 0x4000))
        return false;
    if (l->m_op == 0x20 && (lt == PchS.tInt || TypesAreEqualFullCheck(lt, PchS.tInt)) &&
        (l->m_left->m_type->getMostBasicType()->m_kind & 0x4000))
        return false;
    bool fSigned = false;
    if (r->kind == 3) {
        if (!(rt->m_kind & 0x4000) && r->m_hi < 0 && tok != TOK(0xdf) && tok != TOK(0xe0)) {
            warning(3, WRN(0x11f), tok);
            fSigned = true;
            goto leftSide;
        }
        if (r->m_lo == 0 && r->m_hi == 0 && (lt->m_kind & 0x4000)) {
            int u;
            if (tok == TOK(0xe4))
                u = 0x1f8;
            else if (tok == TOK(0xe1))
                u = 0x1f9;
            else
                goto done;
            warning(4, WRN(0x128), tok, u);
        }
    done:
        fSigned = true;
    }
leftSide:
    if (l->kind == 3) {
        if (!(lt->m_kind & 0x4000) && l->m_hi < 0 && tok != TOK(0xdf) && tok != TOK(0xe0)) {
            warning(3, WRN(0x11f), tok);
            return false;
        }
        if (l->m_lo == 0 && l->m_hi == 0 && (rt->m_kind & 0x4000)) {
            int u;
            if (tok == TOK(0xe2))
                u = 0x1f8;
            else if (tok == TOK(0xe3))
                u = 0x1f9;
            else
                return false;
            warning(4, WRN(0x128), tok, u);
        }
    } else if (!fSigned && (!(rt->m_kind & 0x4000) || !(lt->m_kind & 0x4000))) {
        if (tok != TOK(0xdf) && tok != TOK(0xe0)) {
            warning(3, WRN(0x12), tok);
            return true;
        }
        warning(4, WRN(0x185), tok);
        return true;
    }
    return false;
}

// @ 0x10a414e0
// regs: t ecx... place edi. Pointers to functions cannot take part in arithmetic.
bool __fastcall IllegalPointerArithmetic(Type_t const* t, e_token_t tok, error_placement_e place)
{
    unsigned short k = t->m_kind & 0x10f;
    if (k != 0x106 && ((t->m_kind & 0x100) == 0 || k != 0x104))
        return false;
    if (place == 2)
        error(ERR(0x87b), tok, t);
    else
        error(ERR((place != 0) + 0x8f8), tok, t);
    return true;
}

// @ 0x10a41540
// regs: t eax. The first operator in an __assume argument that is not allowed (0x86 when all are fine).
e_token_t __fastcall CheckAssumeArgumentHelper(s_tree* t)
{
    for (;;) {
        if (t == 0)
            return TOK(0x86);
        for (;;) {
            e_token_t op = (e_token_t)(short)t->m_op;
            if (Tokstrings_token[op] == TOK(0x1e) || Tokstrings_token[op] == TOK(0x2d))
                return op;
            if (op == TOK(0xe))
                return TOK(0xe);
            if (t->kind != 1)
                break;
            t = t->m_left;
            if (t == 0)
                return TOK(0x86);
        }
        if (t->kind != 2)
            return TOK(0x86);
        e_token_t r = CheckAssumeArgumentHelper(t->m_left);
        if (r != TOK(0x86))
            return r;
        t = t->m_right;
    }
}

// @ 0x10a415b0
// regs: n eax. Checks that the operand types of node n (n->op, n->left, n->right) are legal for the operator.
bool __fastcall type_check(s_tree* n)
{
    s_tree* lt_ = n->m_left;
    s_tree* rt_ = n->m_right;
    int op = (short)n->m_op;
    Type_t const* rt = rt_->m_type;
    Type_t const* lt = lt_->m_type;
    bool bad = false;
    if (lt->m_kind == 0x100f)
        return false;
    if (rt != 0 && rt->m_kind == 0x100f)
        return false;
    if (!not_stun(TOK(op), (shape_e)2, lt, rt))
        return false;
    bool badR;
    switch (op) {
    case 8: case 9: case 0xa: case 0xb: case 0xc: case 0x18: case 0x1d: case 0x24:
    case 0xe5: case 0xe6: case 0xe8: case 0xea: case 0xec: case 0xed: case 0xee: case 0xef:
        if ((lt->m_kind & 0x210) == 0) {
            error(ERR(0x8f8), TOK(op), lt);
            bad = true;
        }
        badR = (rt->m_kind & 0x210) == 0;
        break;

    case 0xd: case 0x19:
        if ((lt->m_kind & 0x230) == 0 && !lt->isAddress()) {
            error(ERR(0x8f8), TOK(op), lt);
            bad = true;
        }
        if ((rt->m_kind & 0x230) != 0 || rt->isAddress())
            return !bad;
        goto errRight;

    case 0xe: case 0x2e:
        return trtr_type(TOK(op), rt_, lt_, 0);

    case 0x12: {
        Type_t const* pt;
        Type_t const* it;
        if (lt->isDataAddress()) {
            pt = lt;
            it = rt;
        } else if (rt->isDataAddress()) {
            pt = rt;
            it = lt;
        } else {
            error(ERR(0x83d), TOK(op));
            return false;
        }
        if ((pt->m_mods & 0x18) == 8) {
            error(ERR(0x8a6), TOK(op));
            return false;
        }
        if (it->m_kind & 0x100) {
            error(ERR(0x83b), TOK(op));
            return false;
        }
        if ((it->m_kind & 0x210) == 0) {
            error(ERR(0x83c), TOK(op));
            return false;
        }
        return !IllegalPointerArithmetic(pt, TOK(op), (error_placement_e)0);
    }

    case 0x16:
        if (lt->isDataAddress()) {
            unsigned short k = lt->m_kind;
            if ((k & 0x10f) != 0x106 && ((k & 0x100) == 0 || (k & 0x10f) != 0x104)) {
                if (rt->isDataAddress())
                    return trtr_type(TOK(op), rt_, lt_, 0);
                if (rt->m_kind & 0x210)
                    return true;
                if ((rt->m_kind & 0x10f) != 0x106 && !rt->isReferenceToFunction()) {
                    error(ERR(0x840), TOK(op));
                    return false;
                }
                goto errRight;
            }
        } else {
            unsigned short k = lt->m_kind;
            if ((k & 0x10f) != 0x106 && !lt->isReferenceToFunction()) {
                if (rt->m_kind & 0x100) {
                    error(ERR(0x841), TOK(op));
                    return false;
                }
                if ((lt->m_kind & 0x40) == 0 && (rt->m_kind & 0x40) == 0) {
                    if ((lt->m_kind & 0x80) == 0 && (rt->m_kind & 0x80) == 0)
                        return true;
                    error(ERR(0x955), TOK(op));
                    return false;
                }
                error(ERR(0x88a), TOK(op));
                return false;
            }
        }
        goto errLeft;

    case 0x17: case 0x23:
        bad = (lt->m_kind & 0x230) == 0;
        if (bad)
            error(ERR(0x8f8), TOK(op), lt);
        badR = (rt->m_kind & 0x230) == 0;
        break;

    case 0x1a: {
        Type_t const* pt;
        Type_t const* it;
        int swapped;
        if (lt->isAddress()) {
            pt = lt;
            it = rt;
            swapped = 0;
        } else if (rt->isAddress()) {
            pt = rt;
            it = lt;
            swapped = 1;
        } else {
            if ((lt->m_kind & 0x40) == 0 && (rt->m_kind & 0x40) == 0) {
                if ((lt->m_kind & 0x80) == 0 && (rt->m_kind & 0x80) == 0)
                    return true;
                error(ERR(0x955), TOK(op));
                return false;
            }
            error(ERR(0x88a), TOK(op));
            return false;
        }
        if (IllegalPointerArithmetic(pt, TOK(op), (error_placement_e)swapped))
            return false;
        if (it->m_kind & 0x210)
            return true;
        if (it->m_kind & 0x100) {
            error(ERR(0x83e), TOK(op));
            return false;
        }
        error(ERR(0x83f), TOK(op));
        return false;
    }

    case 0xdc: case 0xdd: case 0xf3: case 0xf4:
        if (lt->m_kind & 0x230)
            return true;
        if ((lt->m_kind & 0x100) == 0)
            return false;
        return !IllegalPointerArithmetic(lt, TOK(op), (error_placement_e)2);

    case 0xde: case 0xe9:
        bad = (lt->m_kind & 0x230) == 0;
        if (bad)
            error(ERR(0x8f8), TOK(op), lt);
        if ((rt->m_kind & 0x230) != 0) {
            if (bad)
                return false;
            if (trtr_type(TOK(op), rt_, lt_, 0))
                return true;
            C1_ICE(0x21c7);
        }
        goto errRight;

    case 0xdf: case 0xe0: case 0xe1: case 0xe2: case 0xe3: case 0xe4:
        return trtr_type(TOK(op), rt_, lt_, 0);

    case 0xe7: case 0xeb: {
        bool badr = (rt->m_kind & 0x230) == 0;
        if (badr)
            error(ERR(0x8f9), TOK(op), rt);
        unsigned short k = lt->m_kind;
        if (k & 0x30) {
            trtr_type(TOK(op), rt_, lt_, 0);
            return true;
        }
        if ((k & 0x10f) != 0x106 && ((k & 0x100) == 0 || (k & 0x10f) != 0x104)) {
            if (lt->isPointer() && (rt->m_kind & 0x210) == 0) {
                error(ERR(0x842), TOK(op));
                return false;
            }
            return !badr;
        }
        goto errLeft;
    }

    case 0x105: case 0x106: {
        Type_t const* mb = lt->getMostBasicType();
        bool ok = false;
        if (mb->m_kind & 0x400) {
            if (op == 0x105)
                ok = (lt->m_kind & 0x100) == 0;
            else
                ok = op != 0x106 || lt->isSinglePointerToData();
        }
        if (!ok) {
            error(ERR(0x8f8), TOK(op), lt);
            bad = true;
        }
        if (!rt->isPTM()) {
            error(ERR(0x8f9), TOK(op), rt);
            return false;
        }
        return !bad;
    }

    default:
        C1_ICE(0x13bf);
    }
    if (!badR)
        return !bad;
errRight:
    error(ERR(0x8f9), TOK(op), rt);
    return false;
errLeft:
    error(ERR(0x8f8), TOK(op), lt);
    return false;
}

// @ 0x10a41cd0
// regs: a ecx?, b edx?. Checks the type of tree a against the tree b (pointer flags short-cut it).
bool __fastcall trtr_type(e_token_t tok, s_tree* a, s_tree* b, bool* pf)
{
    if (b == 0 || a == 0)
        return false;
    if (b->b7) {
        unsigned short k = a->m_type->m_kind & 0x10f;
        if (k == 0x103 || k == 0x102 || k == 0x106)
            return true;
    }
    return tytr_type(tok, b->m_type, a, 0);
}

// @ 0x10a41d10
// regs: tok ebx, t edi, tree on the stack. Type t against the type of a tree; also warns about void/non-void mixing.
bool __fastcall tytr_type(e_token_t tok, Type_t const* t, s_tree* tree, bool* pf)
{
    if (tree->b7) {
        unsigned short k = t->m_kind & 0x10f;
        if (k == 0x103 || k == 0x102 || k == 0x106)
            return true;
    }
    Type_t const* other = tree->m_type;
    bool ok = tyty_type(tok, t, other, pf);
    if ((t->m_kind & 0x100) || (other->m_kind & 0x100))
        return ok;
    int nvoid = ((other->m_kind >> 6) & 1) + ((t->m_kind >> 6) & 1);
    if (tok == TOK(0xf)) {
        if (nvoid == 1) {
            warning(4, WRN(0x35));
            if (pf != 0) {
                *pf = true;
                CheckLossOfData(tok, tree, t);
                return ok;
            }
        }
    } else {
        if (nvoid == 1) {
            if (tok == TOK(0x33)) {
                Type_t const* mb = t->getMostBasicType();
                if ((mb->m_kind & 0x40) == 0) {
                    if ((Current_function->m_flags & 0x4000) == 0) {
                        error(ERR(0xa01), Current_function);
                        CheckLossOfData(tok, tree, t);
                        return ok;
                    }
                } else {
                    if (!PchC.fStrict) {
                        error(ERR(0xa02), Current_function);
                        CheckLossOfData(tok, tree, t);
                        return ok;
                    }
                    warning(1, WRN(0x62), Current_function);
                    if (pf != 0) {
                        *pf = true;
                        CheckLossOfData(tok, tree, t);
                        return ok;
                    }
                }
                goto done;
            }
        } else if (nvoid != 2) {
            goto done;
        }
        error(ERR(0x848));
    }
done:
    CheckLossOfData(tok, tree, t);
    return ok;
}

// @ 0x10a41eb0
void __fastcall WarnFuncDataPtr()
{
    if (PchC.fStrict) {
        warning(4, WRN(0x98));
        return;
    }
    warning(1, WRN(0x99));
}

// the pointee (or element) type with all pointer/array levels removed
static __forceinline Type_t const* Strip(Type_t const* t)
{
    while (t->m_kind & 0x100)
        t = t->m_base;
    return t;
}

// @ 0x10a41ee0
// regs: tok esi?, a, b. Are the types compatible for the operator? Warns/errors for qualifier, pointer and
// parameter-list mismatches. pf (when set) receives true if a warning-level conversion was needed.
bool __fastcall tyty_type(e_token_t tok, Type_t const* a, Type_t const* b, bool* pf)
{
    if (a == b || TypesAreEqualFullCheck(a, b))
        return true;
    unsigned short ka = a->m_kind;
    if ((ka & 0x230) && (b->m_kind & 0x230))
        return true;
    bool bad = false;
    int first = 1;
    Type_t const* ba = Strip(a);
    Type_t const* bb = Strip(b);
    unsigned short kb = b->m_kind;
    bool voidA = (ka & 0x10f) == 0x102 && (a->m_base->m_kind & 0x40);
    bool voidB = (kb & 0x10f) == 0x102 && (b->m_base->m_kind & 0x40);
    if (voidA != voidB) {
        Type_t const* p = voidA ? b : a;                      // the one that is not a pointer to void
        unsigned short kp = p->m_kind & 0x10f;
        if (kp == 0x103 || kp == 0x102 || kp == 0x106) {
            if ((unsigned)((int)tok - 0xe) > 0xee)
                return true;
            switch ((int)tok) {
            case 0xe: case 0x2e: case 0x33: case 0xfc:
                if (kp == 0x106)
                    WarnFuncDataPtr();
                if (CheckQualifier(tok, bb->m_mods, ba->m_mods, 1, 0) == 0)
                    return true;
                // fall through
            case 0xdf: case 0xe0:
                if (!ba->isBased() && !bb->isBased())
                    return true;
                CheckBasedAttributes(ba, bb);
                return true;
            default:
                return true;
            case 0x16: case 0xe1: case 0xe2: case 0xe3: case 0xe4:
                warning(3, WRN(0x85), tok, b, a);
                return true;
            }
        }
    }

    if (a->sameIndirectionAs(b)) {
        if ((ka & 0x100) == 0) {
            unsigned long sa = (ka & 0x600) ? a->m_u8 : 0;
            unsigned long sb = (kb & 0x600) ? b->m_u8 : 0;
            if (sa == sb)
                return true;
            if (tok == TOK(0xf) && (ka & 0x200) && (kb & 0x200))
                return true;
            error(ERR(0x988), tok, b, a);
            return false;
        }
        if (CheckQualifier(tok, bb->m_mods, ba->m_mods, 1, 0) == 0)
            return true;
    } else {
        Type_t const* pa = (a->m_kind & 0x100) ? a : 0;
        Type_t const* pb = (b->m_kind & 0x100) ? b : 0;
        do {
            if (pa == 0 || pb == 0)
                goto tail;
            unsigned short ma = pa->m_mods;
            unsigned short ka2 = pa->m_kind;
            unsigned short kb2 = pb->m_kind;
            unsigned short mb2 = pb->m_mods;
            Type_t const* ea = pa->m_base;
            Type_t const* eb = pb->m_base;
            unsigned short qa = (ea->m_kind & 0x100) ? ea->m_mods : ea->getMostBasicType()->m_mods;
            unsigned short qb = (eb->m_kind & 0x100) ? eb->m_mods : eb->getMostBasicType()->m_mods;
            if ((ka2 & 0x10f) == 0x103 && first)
                ka2 = 0x102;
            if ((kb2 & 0x10f) == 0x103) {
                qb |= mb2 & 0x5e0;
                if (first)
                    kb2 = 0x102;
            }
            unsigned short ua = ka2 & 0x10f;
            if (ua != (kb2 & 0x10f))
                goto mismatch;
            unsigned char xm = (unsigned char)mb2 ^ (unsigned char)ma;
            if (ua == 0x106 && !Out_funcdef && ((xm & 0x18) != 0 || (xm & 7) != 0)) {
                error(ERR(0x988), tok, b, a);
                return false;
            }
            if ((pa->m_mods & 8) || (pb->m_mods & 8))
                CheckBasedAttributes(pa, pb);
            int r = CheckQualifier(tok, qa, qb, first, 0);
            if (r == 0)
                return true;
            if (r == 2 && ua != 0x106 && (ua != 0x103 || (kb2 & 0x10f) != 0x103) && !Out_funcdef &&
                ((xm & 0x18) != 0 || (xm & 7) != 0)) {
                warning(1, WRN(0x2f), tok, a, b);
                return !bad;
            }
            if (ua == 0x103) {
                if (pa->m_u8 != pb->m_u8) {
                    warning(1, WRN(0x30), a, b);
                    return !bad;
                }
            } else if ((pa->m_kind & 0x103) == 0x101 || (pb->m_kind & 0x103) == 0x101) {
                if ((pa->m_kind & 0x10f) == 0x106 && pa->m_kind == 0x4106)
                    pa = (pa->m_base->m_kind & 0x100) ? pa->m_base : 0;
                if ((pb->m_kind & 0x10f) == 0x106 && pb->m_kind == 0x4106)
                    pb = (pb->m_base->m_kind & 0x100) ? pb->m_base : 0;
                long* p1 = (long*)pa->m_u8;
                long* p2 = (long*)pb->m_u8;
                if (p1 == 0 || p2 == 0) {
                    if ((pa->m_mods & 0x4000) != 0 || (pb->m_mods & 0x4000) != 0)
                        goto cmpDone;
                } else {
                    long n1 = *p1;
                    long n2 = *p2;
                    if (n1 != n2) {
                        if ((short)pb->m_mods >= 0 && (short)pa->m_mods >= 0) {
                            if (n1 != 0 || !PchC.fStrict)
                                warning(1, WRN(0x71), b, a);
                            goto next;
                        }
                        if (n2 < n1)
                            n1 = n2;
                    }
                    p1 += 2;
                    p2 += 2;
                    for (long i = 1; i <= n1; i++, p1++, p2++) {
                        Type_t const* q1 = (Type_t const*)*p1;
                        Type_t const* q2 = (Type_t const*)*p2;
                        if (q1 != q2 && !TypesAreEqualFullCheck(q1, q2)) {
                            if (q1->m_kind == 0x100d || q2->m_kind == 0x100d)
                                break;
                            if (first == 0) {
                                int fr = FuncArgCheck(q1, q2);
                                if (fr == 1 || (fr == 2 && !PchC.fStrict))
                                    warning(1, WRN(0x1c), (int)i);
                            } else if (!tyty_type(TOK(0xfc), q1, q2, pf)) {
                                bad = true;
                            }
                        }
                    }
                }
            cmpDone:
                if (!bad && PchC.fStrict && (((pb->m_mods >> 8) ^ (pa->m_mods >> 8)) & 0x80))
                    warning(4, WRN(0xdc));
            }
        next:
            first = 0;
            pa = (pa->m_base->m_kind & 0x100) ? pa->m_base : 0;
            pb = (pb->m_base->m_kind & 0x100) ? pb->m_base : 0;
        } while (pa != pb && !TypesAreEqualFullCheck(pa, pb));
        pa = 0;
        pb = 0;
    tail:
        if (pa != pb && !TypesAreEqualFullCheck(pa, pb)) {
            unsigned short kbb = bb->m_kind;
            unsigned short kba = ba->m_kind;
            if (first != 0 && (((kbb & 0x40) && pb == 0) || ((kba & 0x40) && pa == 0))) {
                error(ERR(0x988), tok, b, a);
                return false;
            }
            if (((a->m_kind & 0x100) == 0 && (kba & 0x10) == 0) || ((b->m_kind & 0x100) == 0 && (kbb & 0x10) == 0)) {
                error(ERR(0x988), tok, b, a);
                return false;
            }
        mismatch:
            warning(1, WRN(0x2f), tok, a, b);
            if (pf != 0)
                *pf = true;
            return true;
        }
    }
    unsigned short k1 = ba->m_kind;
    unsigned short k2 = bb->m_kind;
    if (k1 == k2) {
        if (ba->getMostBasicType()->getUDTTag() == bb->getMostBasicType()->getUDTTag() &&
            (!fWp64 || ((bb->m_mods ^ ba->m_mods) & 0x4000) == 0))
            return !bad;
    }
    if (PchC.fStrict && sizeof_bt[k1 & 0xf] == sizeof_bt[k2 & 0xf] && ((k1 ^ k2) & 0x1ff0) == 0) {
        if (ba->getMostBasicType()->getUDTTag() == bb->getMostBasicType()->getUDTTag() &&
            (!fWp64 || ((bb->m_mods ^ ba->m_mods) & 0x4000) == 0)) {
            warning(4, WRN(0x39), tok, a, b);
            return !bad;
        }
    }
    if ((k1 & 0x1fff) == 0x40)
        return true;
    warning(1, WRN(0x85), tok, b, a);
    return !bad;
}

// @ 0x10a42940
// regs: a eax, b ebx. 0: same, 1: incompatible, 2: compatible with a qualifier/pointer mismatch.
int __fastcall FuncArgCheck(Type_t const* a, Type_t const* b)
{
    Type_t const* da = (a->m_kind & 0x100) ? a : 0;
    Type_t const* db = (b->m_kind & 0x100) ? b : 0;
    if (a == b || TypesAreEqualFullCheck(a, b))
        return 0;
    int r;
    if (a->sameIndirectionAs(b) && b->sameBasicTypeAs(a)) {
        r = 0;
    } else {
        bool voidA = (a->m_kind & 0x10f) == 0x102 && (a->m_base->m_kind & 0x40);
        bool voidB = (b->m_kind & 0x10f) == 0x102 && (b->m_base->m_kind & 0x40);
        Type_t const* p;
        if (voidA) {
            p = b;
            if (!voidB)
                goto check;
            r = 0;
        } else {
            p = a;
            if (!voidB)
                return 1;
        check:
            if ((p->m_kind & 0x100) == 0)
                return 1;
            unsigned short u = p->m_kind & 0x10f;
            r = 2;
            if (u != 0x102 && u != 0x103) {
                if (u != 0x106)
                    return 1;
                WarnFuncDataPtr();
            }
        }
        if (((db->m_mods ^ da->m_mods) & 0x18) != 0)
            return 1;
    }
    Type_t const* sa = Strip(a);
    Type_t const* sb = Strip(b);
    if (CheckQualifier(TOK(0xfc), sb->m_mods, sa->m_mods, 1, 0) == 0)
        return 1;
    if (da != 0 && db != 0)
        CheckBasedAttributes(da, db);
    return r;
}

// @ 0x10a42ad0
// regs: tok esi, maskA ax. 0: fatal qualifier loss, 1: ok, 2: ok but a warning-worthy mismatch.
int __fastcall CheckQualifier(e_token_t tok, unsigned short maskA, unsigned short maskB, int fFirst, int unused)
{
    switch ((int)Tokstrings_token[tok]) {
    case 0xe: case 0x2e: case 0x33: case 0xfc:
        break;
    case 0xf: case 0x2a: case 0x32:
        return 1;
    default:
        return 2;
    }
    if ((maskA & 0x7e0) != (maskB & 0x7e0)) {
        bool lost = false;
        if ((maskB & 0x7e0) != 0) {
            if ((maskA & 0x40) == 0 && (maskB & 0x40) != 0) {
                warning(1, WRN(0x5a));
                lost = true;
            }
            if ((maskA & 0x20) == 0 && (maskB & 0x20) != 0) {
                warning(1, WRN(0x5a));
                lost = true;
            }
        }
        if (fWp64 && ((maskA ^ maskB) & 0x200)) {
            warning(1, WRN(0x5a));
            return 0;
        }
        if (lost)
            return 0;
    }
    return 2 - (fFirst != 0);
}

// @ 0x10a42cb0
// regs: a esi, b edi. Warn when two based pointer types have different bases.
void __fastcall CheckBasedAttributes(Type_t const* a, Type_t const* b)
{
    if ((a->m_kind & 0x10f) == 0x103 && (a->m_mods & 8) != 0)
        return;
    unsigned char mb = (unsigned char)b->m_mods;
    unsigned char ma = (unsigned char)a->m_mods;
    unsigned char kb = mb & 0x18;
    unsigned char ka = ma & 0x18;
    if (((mb & 8) || (ma & 8)) && (mb & 8) && (ma & 8) && ka != 8 && kb != 8) {
        if (ka != kb) {
            warning(1, WRN(0x7b));
            return;
        }
        unsigned long vb = (kb == 0x18) ? b->m_u8 : 0;
        unsigned long va = (ka == 0x18) ? a->m_u8 : 0;
        if (vb != va)
            warning(1, WRN(0x77), vb, va);
    }
}

// @ 0x10a42d40
int __fastcall SameAttributes(unsigned short a, unsigned short b)
{
    if (Out_funcdef)
        return 1;
    unsigned char x = (unsigned char)a ^ (unsigned char)b;
    if (x & 0x18)
        return 0;
    return (x & 7) == 0;
}

// @ 0x10a42d80
// regs: l esi, r on the stack. The node takes the type of its left operand.
s_tree* __fastcall BinaryTreeLeft(e_token_t tok, s_tree* l, s_tree* r)
{
    Type_t const* t = l->m_type;
    s_tree* n = NewTree();
    n->m_type = t;
    n->m_f6 = 2;
    n->m_op = tok;
    n->m_left = l;
    n->m_right = r;
    return n;
}

// @ 0x10a42dc0
// regs: r esi, l on the stack. A comma node; the type is that of the right operand.
s_tree* __fastcall MakeComma(s_tree* l, s_tree* r)
{
    Type_t const* t = r->m_type;
    s_tree* n = NewTree();
    n->m_type = t;
    n->m_f6 = 2;
    n->m_op = 0x10;
    n->m_left = l;
    n->m_right = r;
    return n;
}

// @ 0x10a42e00
s_tree* __fastcall BinaryTree(e_token_t tok, s_tree* l, s_tree* r, Type_t const* type)
{
    s_tree* n = NewTree();
    n->m_op = tok;
    n->m_left = l;
    n->m_f6 = 2;
    n->m_right = r;
    n->m_type = type;
    return n;
}

// @ 0x10a42e40
// regs: sym esi. A leaf node for a symbol (wrapped in a segment-base add for __based symbols).
s_tree* __fastcall build_snode(Symbol_t* sym, bool)
{
    s_tree* n = NewTree();
    n->m_f6 = 4;
    n->m_op = 2;
    n->m_sym = sym;
    if (UnEvaluatedExpressionDepth > 0 && (sym->m_k2 & 2))
        sym->IncrementRefCount();
    if (blkDefaultNoneScope != 0 && ((sym->m_k0 & 0x1f) == 10 || (sym->m_k0 & 0x1f) == 0xb))
        OmpSyms.CheckAvailable(sym);
    if (sym->m_k1 & 4) {
        error(ERR(0x8e3), sym);
        return 0;
    }
    n->m_type = sym->m_type;
    if (((sym->m_flags >> 22) & 1) && (sym->m_k0 & 0x1f) != 7 && (sym->m_k0 & 0x1f) != 8) {
        Symbol_t* seg = pSegInfoDict->ValueAtKey((unsigned long)sym);
        if ((seg->m_k0 & 0x1f) != 0xe) {
            Symbol_t* si = seg->SegmentInfo();
            s_tree* id = BuildIdent(si, false);
            return BinaryTree(TOK(0xf7), id, n, n->m_type);
        }
    }
    return n;
}

// @ 0x10a42f20
// regs: tok eax. Which operators are legal on a class operand (shape 1: unary, otherwise binary).
bool __fastcall IsLegalOperatorForUDT(e_token_t tok, shape_e shape, bool fA, bool fB)
{
    if ((int)shape != 1) {
        switch ((int)tok) {
        case 0xe: case 0xf: case 0x10: case 0x2e:
            return true;
        default:
            return false;
        case 0x1b:
            return !fB;
        }
    }
    if (tok == TOK(0xc) || tok == TOK(0x24) || tok == TOK(0x34))
        return true;
    return Tokstrings_token[tok] == TOK(0xac);
}

// @ 0x10a42fb0
// regs: tok eax, lt esi. Reports an operator applied to a class operand it does not allow.
bool __fastcall not_stun(e_token_t tok, shape_e shape, Type_t const* lt, Type_t const* rt)
{
    bool fLeft;
    if (lt != 0 && (lt->m_kind & 0x400)) {
        fLeft = true;
    } else {
        fLeft = false;
        if ((rt->m_kind & 0x400) == 0)
            return true;
    }
    if (IsLegalOperatorForUDT(tok, (shape_e)(fLeft ? 1 : 0), fLeft, fLeft))
        return true;
    error(ERR(0x828), tok, fLeft ? lt : rt);
    return false;
}

// @ 0x10a43020
// regs: t eax, flags ebx (bit 0: modifying, bit 1: allow register, bit 3). Returns the lvalue tree (or 0).
s_tree* __fastcall PrepareLvalue(s_tree* t, int flags)
{
    if (t == 0)
        return 0;
    if (t->b5) {
        unsigned m = flags & 10;
        if (m == 0)
            return 0;
        if (m != 2) {
            if (m == 8)
                return 0;
            C1_ICE(0x28c7);
        }
    }
    do {
        if (t->m_op != 0x34)
            break;
        t = t->m_left;
    } while (t != 0);
    if (t->m_op == 0x20) {
        if (!PchC.fStrict)
            return 0;
        do {
            Type_t const* ty = t->m_type;
            if (ty->getSizeofAllocation() < t->m_left->m_type->getSizeofAllocation())
                return 0;
            if (ty->m_kind & 0x40)
                return 0;
            t = t->m_left;
        } while (t->m_op == 0x20);
        if (flags & 1)
            warning(4, WRN(0xd5));
    }
    if (t->m_op == 0xf7)
        t = t->m_left;
    if (Tokstrings_token[t->m_op] == TOK(0xac)) {
        Type_t const* ty = t->m_type;
        int e = 0;
        if (ty->isConst())
            e = 0x876;
        if (ty->m_kind & 0x400) {
            Symbol_t* tag = (Symbol_t*)ty->m_u8;
            if (tag->m_f2e & 0x400)
                e = 0x876;
        }
        s_tree* l = t->m_left;
        if (l->m_op != 0xf1 || l->m_left->m_op != 0xfc || (l->m_left->m_type->m_kind & 0x100) != 0) {
            if ((flags & 1) && e)
                error(ERR(0x876), ty);
            if ((flags & 1) && l->m_op == 2 && (l->m_f7 & 1) == 0) {
                Symbol_t* s = l->m_sym;
                if ((((s->m_k0 & 0x1f) == 10 && (s->m_f26 & 8)) || ((s->m_k0 & 0x1f) == 0xb && (s->m_f24 & 2))) &&
                    (OmpSyms.GetValue(s)->m_flags >> 3 & 1))
                    error(ERR(0xbcc), s);
            }
            return l;
        }
    }
    return 0;
}

// @ 0x10a431b0
// regs: t edx. The number of nodes down the right spine (-1 when a node is flagged 8).
int __fastcall CountRightNodes(s_tree* t)
{
    int n = 0;
    if (t != 0) {
        for (;;) {
            n++;
            if (t->b3)
                return -1;
            if (t->kind != 2)
                return n;
            t = t->m_right;
            if (t == 0)
                return n;
        }
    }
    return n;
}

// @ 0x10a431e0
bool TreeFinder_t::CheckTree(s_tree* t)
{
    if (t == 0)
        return false;
    m_fLeft = true;
    m_fRight = true;
    if ((m_mask & kindMaskTable[t->kind]) != 0 && IsMatch(t))
        return true;
    bool fRight = m_fRight;
    switch (t->kind) {
    default:
        return false;
    case 1:
        if (m_fLeft && CheckTree(t->m_left))
            return true;
        break;
    case 2:
        if (m_fLeft && CheckTree(t->m_left))
            return true;
        if (fRight && CheckTree(t->m_right))
            return true;
    }
    return false;
}

// @ 0x10a432c0
bool Type_t::sameBasicTypeAs(Type_t const* other) const
{
    Type_t const* a = this;
    while (a->m_kind & 0x100)
        a = a->m_base;
    Type_t const* b = other;
    while (b->m_kind & 0x100)
        b = b->m_base;
    if (a->m_kind == b->m_kind)
        return a->isInfoEquivalent(b);
    return false;
}

// @ 0x10a43300
Type_t const* Type_t::updateModifiersAndQualifiers(unsigned short mods) const
{
    if (m_mods == mods)
        return this;
    Type_t tmp = *this;
    tmp.m_mods = mods;
    return hash_type(&tmp);
}

// @ 0x10a43340
bool s_tree::TypeIsPtr64() const
{
    Type_t const* t = m_type;
    if ((t->m_kind & 0x10f) == 0x103)
        return (t->m_base->getFirstNonArrayType()->m_mods >> 9) & 1;
    return (t->m_mods >> 9) & 1;
}

// @ 0x10a43380
s_tree* s_tree::AddUnaryNode(e_token_t tok, Type_t const* type) const
{
    s_tree* n = NewTree();
    n->m_f6 = 1;
    n->m_op = 0x20;
    n->m_left = (s_tree*)this;
    n->m_type = type;
    SetValueSizeFromType(n, type);
    return n;
}
