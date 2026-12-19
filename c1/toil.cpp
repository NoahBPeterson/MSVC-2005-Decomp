// toil.obj: the tree-to-IL writer (trees and symbols to the IL files the back end reads). c1.dll 0x10a36420-0x10a3cb90,
// 76 functions: CurrentTreeWalker, alignment helpers, ToilPrimType, intrinsics, stoil/stoil_1 (symbol records),
// ttoil/ttoil_1/op_toil (expression records), labels, plus the templates (std::vector, FastMap, Dictionary) this
// obj instantiated and a few Type_t/Symbol_t/ILSink methods emitted here.
#include "c1.h"
#include <stdexcept>

#define C1_FILE "toil.c"

/* local declarations: to merge into the shared headers */

// ---------------------------------------------------------------------------------------------------- enums
enum e_token_t { TOK_NONE = 0 };                      // token numbers (values used here are inline constants)
enum OPTYPE { OP_SYMREF = 0x26, OP_MANAGED_SYMREF = 0xba, OP_BAD = 0xbe };   // [C 0x10a3b090] (IL op numbers)
enum INTRIN { INTRIN_NONE = 0 };                       // intrinsic function numbers
enum SSR_TYPE { SSR_FILENAME_ = 0 };                   // symbol-record kinds (index into symdope); 9 = segment, 0xb = default
enum warn_t { WARN_NONE = 0 };
enum HFA_t { HFA_NONE = 0, HFA_1 = 1, HFA_2 = 2, HFA_3 = 3 };   // homogeneous float aggregate class (2 bits at tag+0x2e >> 14)
enum PRAGMA_TYPE { PRAGMA_NONE = 0 };

struct Id_t;
class Symbol_t;
class Type_t;
struct s_tree;
class ILSink;
class Filename;
class DLSymbolList_t;
struct MDWorkListItem;
struct MDWorkVector;
struct CVNode { Type_t* type; CVNode* next; };
void __fastcall ttoil_1(s_tree*);
void __fastcall op_toil(OPTYPE, s_tree*);
void __fastcall stoil_1(SSR_TYPE, Symbol_t*);
void __fastcall CVAssignType(Type_t const*);
void __fastcall CVAssignTypeForSym(Symbol_t*);
void __fastcall VerifyJump(Symbol_t*);
void __fastcall LabelToil(s_tree*);
unsigned long __fastcall SymRefKey(Symbol_t*);
unsigned long __fastcall GetComPlusMetaDataForTag(Symbol_t*);
extern void* g_p8ae94;                               // 0x10a8ae94
extern int** g_p8a528;                               // 0x10a8a528 (target description; byte at +8 is the native flag)
extern Type_t* g_type_a5c0;                          // 0x10a8a5c0
extern CVNode** g_cvList;                            // 0x10a8bdd0

void __cdecl warning(int level, int number, ...);     // 0x10a50xxx (error.obj)

// ---------------------------------------------------------------------------------------------------- Type_t
// A type: bit0-3 of m_f = basic type, 0x100 = derived (m_base = what it derives from), 0x400 = struct/class/union
// (m_tag), 0x200 = enum (m_tag). 0x10f: 0x102 pointer, 0x103 array, 0x106 reference [I]. m_f2: 0x200 = 64-bit pointer.
class Type_t {
public:
    unsigned short m_f;                              // +0x00 [C 0x10a36500]
    unsigned short m_f2;                             // +0x02 [C 0x10a36500]
    Type_t* m_base;                                  // +0x04 [C 0x10a36740]
    Symbol_t* m_tag;                                 // +0x08 [C 0x10a36740]
    unsigned long m_u0c;                             // +0x0c
    unsigned long m_ti;                              // +0x10 CodeView type index
    // defined in toil.obj
    bool isP2MultiByteMinusArray() const;            // 0x10a3c6b0
    bool isPack() const;                             // 0x10a3cb30
    bool isPtr64() const;                            // 0x10a3cb60
    // elsewhere
    bool isPointer() const;
    bool isUDT() const;
    bool isUnsigned() const;
    bool isConst() const;
    bool isWchar_t() const;
    bool isSameTypeAs(Type_t const*, int) const;
    unsigned long getSizeofAllocation() const;
    Type_t const* getFirstNonArrayType() const;
    Type_t const* getMostBasicType() const;
    Symbol_t* getCSUTag() const;
    Symbol_t* getUDTTag() const;
    Type_t const* getTypeDecayArrayToPointer() const;
    static unsigned long getSizeofBasicType(unsigned bt);
};

// ---------------------------------------------------------------------------------------------------- Symbol_t
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 4 tag, 5 enumerator, 6/7/8 function, 0xa, 0xb var, 0xe segment
    unsigned char m_f1;                              // +0x01 bit0 defined, bit1 written to the IL, bit6, bit7
    unsigned char m_f2;                              // +0x02
    unsigned char m_f3;                              // +0x03
    unsigned char m_f4;                              // +0x04
    unsigned char m_pad5[3];
    Symbol_t* m_p8;                                  // +0x08
    unsigned long m_pc;                              // +0x0c
    void* m_p10;                                     // +0x10
    void* m_p14;                                     // +0x14
    Type_t* m_type;                                  // +0x18
    unsigned long m_key;                             // +0x1c (24 bits: the IL symbol key)
    unsigned long m_flags;                           // +0x20 low 3 bits: linkage (signed), bit6, bit8, bit9, bit 0x10/0x11, bit 0x16 (has segment)
    union { int m_i24; struct { unsigned char m_b24, m_b25, m_b26, m_b27; }; };    // +0x24 (labels: kind)
    union { int m_i28; void* m_p28; struct { unsigned char m_b28, m_b29, m_b2a, m_b2b; }; };    // +0x28 (labels: BlockScope, levels)
    union {                                          // +0x2c
        void* m_p2c;
        struct { unsigned short m_s2c; unsigned short m_s2e; };    // tag: alignment; flags (bit12 pack, bits 14-15 HFA)
        struct { unsigned char m_b2c, m_b2d, m_b2e, m_b2f; };      // labels: levels; function flags (0x20 managed, 0x80)
    };
    unsigned long m_u30;                             // +0x30

    // defined in toil.obj
    unsigned short GetVisibilityClass(SSR_TYPE);     // 0x10a3c7c0
    unsigned short GetBaseType();                    // 0x10a3c870
    bool IsTypeTokSymbol() const;                    // 0x10a3c980
    bool IsSigTokSymbol() const;                     // 0x10a3c9a0
    // elsewhere
    unsigned short get_align();
    Symbol_t* SegmentInfo();
    void IncrementRefCount();
    bool IsProcedure();
    bool IsTypedef();
    bool IsRCAED();
    bool HasAliasForLocalStaticVariable();
    void isAddressed(bool);
};

// An expression tree node. m_op indexes Tokstrings_*; m_flags6 & 7 = number of operands.
struct s_tree {
    unsigned short m_op;                             // +0x00
    unsigned short m_u2;                             // +0x02
    unsigned char m_b4;                              // +0x04
    unsigned char m_flags5;                          // +0x05 bit 5 (0x20): already emitted
    unsigned char m_flags6;                          // +0x06 low 3: operand count; 0x40, 0x80
    unsigned char m_flags7;                          // +0x07
    Type_t* m_type;                                  // +0x08
    unsigned long m_u0c;                             // +0x0c
    union { s_tree* m_left; Symbol_t* m_sym; unsigned long m_lo; };     // +0x10
    union { s_tree* m_right; unsigned long m_hi; };                     // +0x14
};

struct IL_INFO {                                     // symdope entries (8 bytes)
    char const* m_ops;                               // +0x00 opcode string for one record kind
    unsigned long m_u4;
};
extern IL_INFO const symdope[];                      // 0x10a75700
extern e_token_t const Tokstrings_token[];           // 0x10a75868
extern unsigned int const Tokstrings_optype[];       // 0x10a767d0
extern unsigned char const Tokstrings_mvalue[];      // [I] flag 0x80: unary wrapper to skip
extern char const* expdope[];                        // 0x10a898d0 per-op operand strings of op_toil
extern signed char const sizeof_bt[];                // size of each basic type [C 0x10a36740]

// ---------------------------------------------------------------------------------------------------- ILSink
// A byte buffer with variable-length number encodings; the IL files (symbols, expressions) are ILSinks.
struct Buffer {
    long m_slack;                                    // +0x00 added to (m_end - m_cur) when checking for room
    unsigned char* m_cur;                            // +0x04
    unsigned char* m_end;                            // +0x08
    unsigned char m_pad0c[0x14];
    FILE* m_file;                                    // +0x20
    bool m_ok;                                       // +0x24 cleared when a grow fails
    int grow(long n);                                // 0x10a0e300
};
class ILSink : public Buffer {
public:
    void fwrite(unsigned char*, long);               // 0x10a3c770
    void shwrite(short);                             // 0x10a3c9c0
    void szwrite(char const*);                       // 0x10a3ca20
    void chwrite(unsigned char);                     // 0x10a1c4b0
    void lowrite(long);                              // 0x10a1c570
    void loshwrite(long);                            // 0x10a1c440
    void flushFile();
    bool room(long n)                                // the inlined "enough room, else grow" test
    {
        bool r = true;
        if ((m_end - m_cur) + m_slack < n)
            r = grow(n) != 0;
        m_ok = m_ok & r;
        return m_ok;
    }
};
extern ILSink ilsLSym;                               // 0x10abb8d0
extern ILSink ilsGSym;                               // 0x10abbc00
extern ILSink ilsExp;                                // 0x10abbf30

// ---------------------------------------------------------------------------------------------------- CurrentTreeWalker
class CurrentTreeWalker {
    LTCG_ROOTS;
public:
    enum Status { Continue = 0, Found = 1, SkipChild = 2, SkipLeft = 3, SkipRight = 4, Abort = 5 };
    typedef Status (__fastcall* Visitor)(s_tree*);
    void WalkTree(Visitor fn);                       // 0x10a36420 (fn is always CheckForPointerExtension)
private:
    bool DoTheWalk(s_tree* t, bool skipVisit) const; // 0x10a36450
public:
    s_tree* m_tree;                                  // +0x00 the tree ttoil is writing
    Visitor m_fn;                                    // +0x04
    bool m_walked;                                   // +0x08
};
extern CurrentTreeWalker currentTreeWalker;          // 0x10abc5e0

// ---------------------------------------------------------------------------------------------------- misc classes
class CorSigEncode {
public:
    enum Kind_t { Kind0 = 0, Kind1 = 1 };
    CorSigEncode(Kind_t);                            // 0x10a3c700
    void CheckEncodeArrayDim(Type_t const*);
    void EncodeType(Type_t const*);
    unsigned char* m_base;                           // +0x00
    unsigned char* m_cur;                            // +0x04
    int m_u08;
    unsigned long m_cap;                             // +0x0c
    int m_u10;
    Kind_t m_kind;                                   // +0x14
    int m_u18, m_u1c;
    bool m_f20, m_f21, m_f22;
    unsigned char m_rest[0x300];
};

struct Id_t;
struct IdTable {                                     // dictionary object with a virtual find (slot 2)
    virtual void v0();
    virtual void v1();
    virtual unsigned long** find(Id_t*);
};
class SymbolTableManager_t {
public:
    IdTable* m_ids;                                  // +0x000
    unsigned char m_pad[0x214];
    struct MDWorkVector* m_workList;                 // +0x218
    Filename* m_files;                               // +0x21c
    static Filename* PutNewFileNameSymbolWithNormalizedId(unsigned char*, Id_t*);
};
extern SymbolTableManager_t** ppSymTab;              // 0x10a8a5e0
class Filename {
public:
    Id_t** m_name;                                   // +0x00 (name record; +4 = the string)
    unsigned char m_pad04;
    unsigned char m_flags5;                          // +0x05 bit0 emitted, bit4 has signature
    unsigned char m_pad06[0x0a];
    Filename* m_next;                                // +0x10
    Id_t* m_canon;                                   // +0x14 [I]
    Id_t* m_normId;                                  // +0x18
    unsigned char m_hash16[0x10];                    // +0x1c
    unsigned char* m_sig;                            // +0x2c
    unsigned char m_sigLen;                          // +0x30
    unsigned char m_sigKind;                         // +0x31
    static unsigned char* GetPersistIdForFileName(unsigned char*);
    static Id_t* GetNormalizedIdForFileName(unsigned char*);
};
struct DiagnosticState_t {                           // _anon_125BD505::DiagnosticState_t
    void BeginDiagnostic();
    void EndDiagnostic();
};
extern DiagnosticState_t g_diag;
class MetaDataEmitter {
public:
    static Symbol_t* GetTokenSymFor_va_arg(Type_t const*);
    static Symbol_t* GetArgIteratorTokenSym(INTRIN);
    static unsigned long GetEmitTokenForMember(Symbol_t*);
    static unsigned long GetEmitTokenForTokenSym(Symbol_t*);
    static void DefineCompilerCustomMetaData(unsigned long, unsigned);
};
struct MDLocalFuncDeclWorkItem;
struct OmpValue;

// ---------------------------------------------------------------------------------------------------- templates
namespace stl {
    template<class T, int LIFE> class STLAlloc_t {
    public:
        T* allocate(size_t n) { return (T*)HeapManager::ActiveHeaps[LIFE].AllocEven((unsigned)(n * sizeof(T))); }
    };
}
namespace std {
    template<class T, class A> class _Vector_iterator { public: T* _Ptr; };
    template<class T, class A> class vector {
    public:
        void push_back(T const& v);                  // 0x10a3bc50 / 0x10a3bd50
        void reserve(unsigned int n);                // 0x10a3bc90 (Symbol_t* only)
    protected:
        T* _Ufill(T* p, unsigned int n, T const& v);                       // 0x10a3bd90
        static void __fastcall _Xlen();                                    // 0x10a3bdc0
        void _Insert_n(_Vector_iterator<T, A> where, unsigned int n, T const& v);   // 0x10a3be10 / 0x10a3c050
        template<class It> T* _Umove(It a, It b, T* dest);                 // 0x10a3c3f0
    public:
        int _Proxy;                                  // +0x00
        T* _Myfirst;                                 // +0x04
        T* _Mylast;                                  // +0x08
        T* _Myend;                                   // +0x0c
        unsigned int size() const { return _Myfirst == 0 ? 0 : (unsigned)(_Mylast - _Myfirst); }
        unsigned int capacity() const { return _Myfirst == 0 ? 0 : (unsigned)(_Myend - _Myfirst); }
        A _Alval;
    };
    template<class It, class T, class A>
    T* __fastcall _Uninit_copy(It first, It last, T* dest, A& al, _Nonscalar_ptr_iterator_tag, _Range_checked_iterator_tag);
}

template<class K> bool __fastcall BucketEq(K a, K b);
unsigned int __fastcall GenericHash(char const* s, unsigned int n);
template<class K, class V, bool (__fastcall* EQ)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket {
    DictionaryBucket* next;                          // +0x00
    K key;                                           // +0x04
    V value;                                         // +0x08
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class D>
class Dictionary {
public:
    typedef B Bucket;
    bool ValueAtKey(K key, V* out);                  // 0x10a3bbe0
    lifetime_e m_life;                               // +0x00
    unsigned int m_nBuckets;                         // +0x04
    B** m_buckets;                                   // +0x08
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryWithMoveToFront : public Dictionary<K, V, B, H, DictionaryWithMoveToFront<K, V, B, H> > {
public:
    B* FindBucket(K key, bool create);               // 0x10a3c2e0
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront : public Dictionary<K, V, B, H, DictionaryNoMoveToFront<K, V, B, H> > {};

typedef DictionaryBucket<unsigned long, unsigned long, BucketEq<unsigned long>, GenericHash> ULBucket;
typedef DictionaryWithMoveToFront<unsigned long, unsigned long, ULBucket, GenericHash> RefTIDict;
typedef Dictionary<unsigned long, unsigned long, ULBucket, GenericHash, RefTIDict> RefTIBase;
typedef DictionaryBucket<Symbol_t const*, Id_t*, BucketEq<Symbol_t const*>, GenericHash> SymIdBucket;
typedef DictionaryNoMoveToFront<Symbol_t const*, Id_t*, SymIdBucket, GenericHash> SymIdDict;

template<class D, int N, int G> D* __fastcall dict_new(lifetime_e life);       // 0x10a3c290

template<class K, class V> class FastMap {
public:
    struct Tree {
        Tree* left;                                  // +0x00
        Tree* right;                                 // +0x04
        K key;                                       // +0x08
        V value;                                     // +0x0c
    };
    Tree* first() const;                             // 0x10a3c390
    bool insert(K const& k, V const& v);             // 0x10a3c420
protected:
    bool splay(K const& k) const;                    // 0x10a3c490
    bool insert(Tree* t);                            // 0x10a3c550
    friend void __fastcall stoil_calltree(ILSink*, Symbol_t*);
public:
    mutable Tree* m_root;                            // +0x00
    lifetime_e m_life;                               // +0x04
};

// ---------------------------------------------------------------------------------------------------- globals
extern bool g_managed;                               // 0x10a8b323 compiling for the managed back end (/clr)
extern bool g_cv;                                    // 0x10a8b2fc debug info (CodeView types) wanted
extern bool g_cv2ec;                                 // 0x10a8b2ec [I]
extern bool g_cv2f0;                                 // 0x10a8b2f0 [I]
extern bool g_b311, g_b30f, g_b321, g_b327, g_bc88, g_bc98;
extern char** ppOptions;                             // 0x10a8ad48 (the pointed-to block has a byte at +0x1a5)
extern Type_t* g_type_a588;                          // 0x10a8a588
extern Type_t* g_type_a58c;                          // 0x10a8a58c
extern Type_t* g_type_a584;                          // 0x10a8a584
extern Type_t* g_type_a5b4;                          // 0x10a8a5b4
extern Type_t* g_type_a5bc;                          // 0x10a8a5bc
extern Type_t* g_pack_ee0;                           // 0x10a8aee0 the four pack tag symbols' types
extern Type_t* g_pack_ee4;
extern Type_t* g_pack_ee8;
extern Type_t* g_pack_eec;
static inline bool isPackTag(void* t)
{
    return t == (void*)g_pack_ee0 || t == (void*)g_pack_ee4 || t == (void*)g_pack_ee8 || t == (void*)g_pack_eec;
}
extern s_dict_t* g_dictPack;                         // 0x10a8ad58 [I]
extern RefTIDict* g_refTIDict;                       // 0x10a8ad68
extern Symbol_t* g_symVaArgTok;                      // 0x10a8ad70 [I]
extern Symbol_t* g_cbSym1;                           // 0x10a8cb6c
extern Symbol_t* g_cbSym2;                           // 0x10a8cb70
extern Symbol_t* g_cbSym3;                           // 0x10a8cb74
extern unsigned long g_u8af70, g_u8af90;
extern unsigned long g_u8af64;                       // 0x10a8af64
extern unsigned long g_u8a370, g_u8a374;
extern int** g_pp8bdd0;                              // 0x10a8bdd0
extern Symbol_t* g_sym8ad5c;                         // 0x10a8ad5c [I] call-tree scratch symbol
extern Symbol_t* SwitchLabel;                        // 0x10ab5f1c
extern long OffsetOfSsrTrailerInSymIl;
extern Symbol_t* Current_function;
extern struct Id_t* pCurId;
extern bool PchMustCreate, PchFileCreated, PchReuseCVTypes, fPersistentPch, PchUFlag, PchCFlag;
extern bool ForceCanonNames, ExplicitComdat, AutoInline, NoExpansion, fEmitCallTrees, CurFuncInPch, Out_funcdef;
extern unsigned char Lex_level, BlockScope;
extern int Nerrors, iTryBlockLevel, iExceptBlockLevel, iFinallyBlockLevel, iStructuredBlockLevel;
extern unsigned int CurFuncNumFormals;
extern unsigned long CurFuncNumExNodes;
extern long CurFuncSyOff, CurFuncExOff;
extern unsigned int* HFA_size_map;                   // 0x10a8c310
extern DLSymbolList_t* CurrFormalList;
extern lifetime_e currentTreeLife;
extern ILSink* g_pilsFuncs;                          // 0x10a8a370's pair: two longs written raw after the trailer
extern unsigned char* PchFinalFileName;
extern FILE* g_fExp;                                 // 0x10abbf50 the files behind ilsExp / ilsLSym
extern FILE* g_fSym;                                 // 0x10abb8f0
extern void* g_pfnTable;
extern void* g_plist8a638;                           // 0x10a8a638 pending list head
extern void* g_plist8b2d4;                           // 0x10a8b2d4

// functions elsewhere in c1.dll
void __fastcall OKToHandleCtrlC();
bool __fastcall TypesAreEqualFullCheck(Type_t const*, Type_t const*);
unsigned long __fastcall NonZeroSizeOfType(Type_t const*);
void __fastcall GiveSizeIsZeroError(Type_t const*);
Symbol_t* __fastcall GetLocalStaticAlias(Symbol_t*);
Symbol_t* __fastcall DefaultSymbol();
Id_t* __fastcall GetIdForTypeDname(Type_t const*, char*, bool);
unsigned long __fastcall CVAssignTagTi(Symbol_t*);
void __fastcall TiForType(Type_t const*);
Type_t* __fastcall hash_type(Type_t const*);
void __fastcall op_pragma(PRAGMA_TYPE);
s_tree* __fastcall BuildCint(long);
s_tree* __fastcall build_arg(s_tree*, s_tree*, int);
s_tree* __fastcall BuildIdent(Symbol_t*, bool);
s_tree* __fastcall BuildBigInt(__int64, unsigned long);
s_tree* __fastcall BinaryTree(e_token_t, s_tree*, s_tree*, Type_t*);
s_tree* __fastcall AddUnaryNode(e_token_t, Type_t*, s_tree*);
s_tree* __fastcall BuildCorLDObj(s_tree*);
s_tree* __fastcall build_snode(Symbol_t*, bool);
s_tree* __fastcall InitString(s_tree*, bool);
s_tree* __fastcall MakeMyLabel(unsigned long);
void __fastcall CheckPrintf(Id_t*, Symbol_t*);
unsigned char __fastcall ValueSize(unsigned long);
unsigned long __fastcall UTF8LengthOfUnicodeCch(unsigned int);
void __fastcall UnicodeToUTF8Cch(unsigned int, unsigned short*, unsigned int, unsigned short*, unsigned int);
char* __fastcall szDname(Symbol_t*, char*);
char* __fastcall szCansiDname(Symbol_t*);
char* __fastcall SzCanonFullPath(char*, char*, unsigned int);
Symbol_t* __fastcall OmpPrivValue(Symbol_t*);        // Dictionary<Symbol_t*,Value*,...>::ValueAtKey(pOmpSyms, key)
Symbol_t* __fastcall SymAliasValue(Symbol_t*);       // Dictionary<Symbol_t*,Symbol_t*,...>::ValueAtKey
Symbol_t* __fastcall ExtDictValueAtKey(unsigned long);   // Dictionary<unsigned long,Symbol_t*,...Extensible...>::ValueAtKey
OmpValue* __fastcall OmpGetValue(Symbol_t*);         // OmpPrivatizedSyms_t::GetValue
void __fastcall stoil_calltree(ILSink*, Symbol_t*);

// ---------------------------------------------------------------------------------------------------- helpers
static inline Symbol_t* tagOf(Type_t const* t)       // the struct/enum's symbol (0 for other types)
{
    return (t->m_f & 0x600) ? t->m_tag : 0;
}
static inline Type_t const* skipDerived(Type_t const* t)
{
    while (t->m_f & 0x100)
        t = t->m_base;
    return t;
}
static inline bool IsFuncSym(Symbol_t const* s)
{
    unsigned k = s->m_kind & 0x1f;
    return k == 7 || k == 8 || k == 6;
}
static inline int Log2Plus1(unsigned v)               // number of shifts to bring v>>1 to 0, plus 1
{
    int n = 0;
    for (unsigned x = v >> 1; x != 0; x >>= 1)
        n++;
    return n + 1;
}
static inline int sdigits(Symbol_t const* s)          // signed linkage field (low 3 bits of m_flags)
{
    return ((int)(s->m_flags << 29)) >> 29;
}

// @ 0x10a36420
void CurrentTreeWalker::WalkTree(Visitor fn)
{
    if (!m_walked) {
        m_fn = fn;
        DoTheWalk(m_tree, false);
        m_walked = true;
    }
}

// @ 0x10a36450
bool CurrentTreeWalker::DoTheWalk(s_tree* t, bool skipVisit) const
{
    for (;;) {
        bool a = false, b = false, c = false;
        if (!skipVisit) {
            switch (m_fn(t)) {
            case Continue:  break;
            case Found:     return true;
            case SkipChild: a = true; break;
            case SkipLeft:  b = true; break;
            case SkipRight: c = true; break;
            default:        return false;
            }
        }
        switch (t->m_flags6 & 7) {
        case 1:
            t = t->m_left;
            skipVisit = a;
            break;
        case 2:
            if (DoTheWalk(t->m_left, b))
                return true;
            t = t->m_right;
            if (t == 0)
                return false;
            skipVisit = c;
            break;
        default:
            return false;
        }
    }
}

// @ 0x10a36500
// regs: type ecx, tree eax
bool __fastcall CheckForPointerExtensionOnAssignmentOrCast(Type_t const* to, s_tree* t)
{
    if (!(t->m_flags6 & 0x80)) {
        Type_t const* from = t->m_type;
        unsigned short f = from->m_f;
        if ((f & 0x100) && ((f & 0x10f) == 0x106 || (f & 0x10f) == 0x102) && !(f & 0x4000) && !(f & 0x2000)) {
            if (to->isPointer() || (to->m_f & 0x10)) {
                if (!from->isPtr64()) {
                    bool wide;
                    if (to->isPointer())
                        wide = to->isPtr64();
                    else
                        wide = to->getSizeofAllocation() > 4;
                    if (wide) {
                        warning(2, 0x33a, from, to);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

// @ 0x10a365c0
CurrentTreeWalker::Status __fastcall CheckForPointerExtension(s_tree* t)
{
    switch (t->m_op) {
    case 0xe:
    case 0x2e:
        if (!CheckForPointerExtensionOnAssignmentOrCast(t->m_type, t))
            return t->m_right->m_op != 0xac ? CurrentTreeWalker::Continue : CurrentTreeWalker::SkipRight;
        return CurrentTreeWalker::Found;
    case 0x20:
        if (!CheckForPointerExtensionOnAssignmentOrCast(t->m_type, t))
            return t->m_left->m_op != 0xac ? CurrentTreeWalker::Continue : CurrentTreeWalker::SkipChild;
        return CurrentTreeWalker::Found;
    case 0xf9:
        return CheckForPointerExtensionOnAssignmentOrCast(t->m_type, t) ? CurrentTreeWalker::Found
                                                                        : CurrentTreeWalker::Continue;
    default:
        return CurrentTreeWalker::Continue;
    }
}

// @ 0x10a36740
unsigned short __fastcall getAlignmentForType(Type_t const* t)
{
    unsigned short f = t->m_f;
    unsigned short ptrAlign = (t->m_f2 & 0x200) ? 8 : 4;
    if ((f & 0x100) && (f & 0x10f) != 0x103)
        return ptrAlign;
    Type_t const* p = t;
    if ((f & 0x10f) == 0x103) {
        // an array: its element type's alignment, but at most that of the pointer
        p = skipDerived(t);
        if (!(p->m_f & 0x400)) {
            Type_t const* e = t;
            do e = e->m_base; while ((e->m_f & 0x10f) == 0x103);
            unsigned short ea = getAlignmentForType(e);
            if (ptrAlign < ea)
                return ptrAlign;
            e = t;
            do e = e->m_base; while ((e->m_f & 0x10f) == 0x103);
            return getAlignmentForType(e);
        }
        Symbol_t* tag = tagOf(p);
        if (ptrAlign < tag->m_s2c)
            return ptrAlign;
    } else {
        if (!(p->m_f & 0x400)) {
            if (!(f & 0x40))
                return (short)sizeof_bt[p->getMostBasicType()->m_f & 0xf];
            return 1;
        }
        unsigned short a = p->m_tag->get_align();
        if (tagOf(skipDerived(t))->m_s2c < a)
            return a;
    }
    return tagOf(p->getMostBasicType())->m_s2c;
}

// @ 0x10a36970
unsigned short __fastcall getAllocationAlignmentForType(Type_t const* t, unsigned short minAlign)
{
    unsigned short f = t->m_f;
    unsigned short a;
    if (!(f & 0x100) || (f & 0x10f) == 0x103) {
        if ((f & 0x10f) == 0x103) {
            Type_t const* e = t;
            do e = e->m_base; while ((e->m_f & 0x10f) == 0x103);
            a = getAllocationAlignmentForType(e, 0);
        } else if (!(t->m_f & 0x400)) {
            a = (short)sizeof_bt[t->m_f & 0xf];
        } else {
            a = t->m_tag->get_align();
            if (a <= tagOf(skipDerived(t))->m_s2c)
                a = tagOf(t->getMostBasicType())->m_s2c;
        }
    } else {
        a = (t->m_f2 & 0x200) ? 8 : 4;
    }
    return a < minAlign ? minAlign : a;
}

// @ 0x10a36af0
// regs: tree eax
unsigned short __fastcall getAlignmentForTree(s_tree* t)
{
    s_tree* n = t;
    switch (Tokstrings_token[t->m_op]) {
    case 0xf9:
        if (t->m_type != g_type_a5bc && !TypesAreEqualFullCheck(t->m_type, g_type_a5bc))
            break;
        // fall through
    case 0xe:
    case 0x1e:
    case 0x2d:
    case 0x2e:
    case 0xac:
        n = t->m_left;
        break;
    default:
        break;
    }
    e_token_t tok = Tokstrings_token[n->m_op];
    if (tok == 0xdb) {
        n = n->m_left;
    } else {
        while (tok == 0x12) {
            n = n->m_left;
            tok = Tokstrings_token[n->m_op];
        }
    }
    if (Tokstrings_token[n->m_op] != 0x39) {
        if (Tokstrings_token[t->m_op] == 0xf9 &&
            (t->m_type == g_type_a5bc || TypesAreEqualFullCheck(t->m_type, g_type_a5bc)))
            return getAllocationAlignmentForType(n->m_type, 0);
        return getAlignmentForType(t->m_type);
    }
    unsigned short a;
    if (n->m_right->m_op == 0x115) {
        a = getAlignmentForType(n->m_type);
        unsigned short b = *(unsigned short*)((char*)n->m_right->m_left + 0x10);
        if (b < a)
            return b;
    } else {
        Type_t* other = n->m_left->m_type;
        a = getAlignmentForType(n->m_type);
        unsigned short b = getAlignmentForType(other);
        if (b < a)
            return getAlignmentForType(n->m_left->m_type);
    }
    return a;
}

// @ 0x10a36d10
// The IL type class (low 3 bits: 1 int, 2 float/pointer-sized, 3 pointer, 5 ..., 6 struct, 7) of a C type
unsigned char __fastcall cP1toP2type(Type_t const* t)
{
    unsigned short f = t->m_f;
    Type_t const* d = t;
    unsigned short bf = f;
    while (bf & 0x100) {
        d = d->m_base;
        bf = d->m_f;
    }
    unsigned short inner = d->m_f;
    unsigned short df = f;
    Type_t const* dt = t;
    if (!(f & 0x100)) {
        df = 0;
        dt = 0;
    }
    unsigned char hi = (unsigned char)(((inner != 0x403) - 1U) & 0x10);
    getAlignmentForType(t);                           // result unused (its log was computed and dropped)
    if ((df & 0x10f) == 0x103)
        return hi | 6;
    if (dt != 0)
        return hi | 3;
    if (inner & 0x4000)
        return hi | 2;
    if (inner < 0x41) {
        if (inner == 0x40)
            return 7;
        if (0x14 < inner && 0x1a < inner)
            return hi | 5;
    } else if (inner != 0x203) {
        if (inner < 0x404)
            return hi | 6;
        return hi | 2;
    }
    return hi | 1;
}

// @ 0x10a36de0
HFA_t __fastcall GetSymHFA(Symbol_t* s)
{
    Type_t const* t = s->m_type;
    if (t->m_f & 0x100) {
        if (!(s->m_f1 & 0x20))
            return HFA_NONE;
        t = skipDerived(t);
    }
    if ((t->m_f & 0x400) && t->m_tag != 0)
        return (HFA_t)(t->m_tag->m_s2e >> 14);
    return HFA_NONE;
}

// @ 0x10a36e30
// The type word of an expression record: size class (bits 4+), IL type class (bits 0-3), log2 alignment (bits 9-11),
// flags above; written as 1-3 bytes. Called with mode 1 or 2 from op_toil.
void __fastcall ToilPrimType(OPTYPE op, s_tree* tree, int mode)
{
    s_tree* t = tree;
    if (op == 0x27)
        t = t->m_left;
    Type_t* ty = t->m_type;
    unsigned short f = ty->m_f;
    Type_t const* inner = ty;
    if ((f & 0x10f) == 0x103)
        inner = ty->m_base->getFirstNonArrayType();
    unsigned short f2 = inner->m_f2;
    unsigned long size = 2;
    unsigned long cbReal = 0;
    unsigned kind;
    if (!(f & 0x100)) {
        if ((((unsigned char)(*ppOptions)[0x1a5]) & 0xf) != 0xd && op == 0x2c &&
            (ty->isSameTypeAs(g_type_a588, 0x10) || ty->isSameTypeAs(g_type_a58c, 0x10)))
            currentTreeWalker.WalkTree(CheckForPointerExtension);
        f = ty->m_f;
        if (!(f & 0x210)) {
            if (!(f & 0x20)) {
                if (!(f & 0x400)) {
                    if (!(f & 0x40)) {
                        kind = size;
                        if (!(f & 0x800)) {
                            size = 0;
                            kind = 0;
                        }
                    } else {
                        kind = 7;
                        size = 0;
                    }
                } else {
                    kind = 6;
                    if (((ty->m_tag->m_s2e >> 12) & 1) && ty->isPack())
                        kind = 0xd;
                    if (op == 0x27) {
                        size = 0;
                    } else {
                        size = cbReal = NonZeroSizeOfType(ty);
                        bool clamp = true;
                        if (ty->isUDT()) {
                            Type_t* tagType = (Type_t*)ty->m_tag->m_p8;
                            clamp = false;
                            if (tagType == g_pack_ee0) size = 8;
                            else if (tagType == g_pack_ee4) size = 0x10;
                            else if (tagType == g_pack_ee8) size = 0x11;
                            else if (tagType == g_pack_eec) size = 0x12;
                            else clamp = true;
                        }
                        if (clamp)
                            size = (size < 0x20) ? size : 0;
                    }
                }
            } else if (mode == 1) {
                kind = 10;
                size = 8;
            } else {
                kind = 5;
                size = Type_t::getSizeofBasicType(f & 0x1fff);
            }
        } else if (!(f & 0x4000) && (g_cv2ec || (f & 0x1fff) != 0x11 || (f & 0x2000) || !g_cv2f0)) {
            kind = 1;
            size = Type_t::getSizeofBasicType(f & 0x1fff);
        } else {
            kind = 2;
            size = Type_t::getSizeofBasicType(0x11);
        }
    } else {
        size = (f2 & 0x200) ? 8 : 4;
        bool ref = (f & 0x10f) == 0x106;
        if (((ref || (f & 0x10f) == 0x102) && (f & 0x4000)) || ref)
            kind = 4;
        else
            kind = 3;
        if ((((unsigned char)(*ppOptions)[0x1a5]) & 0xf) != 0xd && (ref || (f & 0x10f) == 0x102) && (f2 & 0x200))
            currentTreeWalker.WalkTree(CheckForPointerExtension);
    }

    // log2 alignment
    int lg;
    bool packed = (ty->m_f & 0x400) && ty->m_tag && ((ty->m_tag->m_s2e >> 12) & 1) &&
                  (ty->m_tag->m_p8 == (Symbol_t*)g_pack_ee0 || ty->m_tag->m_p8 == (Symbol_t*)g_pack_ee4 ||
                   ty->m_tag->m_p8 == (Symbol_t*)g_pack_ee8 || ty->m_tag->m_p8 == (Symbol_t*)g_pack_eec);
    if (packed) {
        Type_t const* b = skipDerived(t->m_type);
        if (!(b->m_f & 0x600) || b->m_tag == 0)
            packed = false;
        else {
            Type_t const* mb = b->getMostBasicType();
            unsigned short a = getAllocationAlignmentForType(ty, tagOf(mb)->get_align());
            lg = Log2Plus1(a) - 1;
        }
    }
    if (!packed)
        lg = Log2Plus1(getAlignmentForTree(t)) - 1;
    unsigned n = lg + 1;
    if (n > 7)
        n = 7;
    unsigned word = size << 4 | kind | (n & 7) << 9;

    if (ty->m_f & 0x400) {
        Type_t const* b = skipDerived(ty);
        Symbol_t* tag = tagOf(b);
        if (tag->m_f2 & 4) {
            unsigned h = ((unsigned (__fastcall*)(void*))0)(0) ? 0 : 0;
            (void)h;
            unsigned bucket = 0;
            Assoc_t* a = DictFindAssoc(g_dictPack, tag, bucket);
            if (a != 0 && (short)(long)a->value != 0) {
                word |= 0x10000;
                if (Current_function != 0 && (t->m_op == 0x109 || t->m_op == 0xfc || t->m_op == 0xfd))
                    Current_function->m_b2c |= 0x80;
            }
        }
    }
    if (f2 & 0x40)
        word |= 0x1000;
    if (f2 & 0x20)
        word |= 0x2000;
    if ((ty->m_f & 0x100) && (ty->m_f2 & 0x100))
        word |= 0x40000;

    // homogeneous float aggregates
    if (!(ty->m_f & 0x400)) {
        if (op == 0x55 && (ty == g_type_a5bc || TypesAreEqualFullCheck(ty, g_type_a5bc))) {
            Type_t const* b = skipDerived(t->m_left->m_type);
            if (b->m_f & 0x400) {
                Type_t const* mb = b->getMostBasicType();
                unsigned hfa = tagOf(mb)->m_s2e >> 14;
                if (hfa != 0) {
                    unsigned m = Log2Plus1(HFA_size_map[hfa]);
                    if (m > 7)
                        m = 7;
                    word ^= (m << 9 ^ word) & 0xe00;
                    word |= (-(int)(hfa != 1) & 0x100000) + 0x80000;
                }
            }
        }
    } else {
        Type_t const* b = skipDerived(ty);
        unsigned hfa = tagOf(b)->m_s2e >> 14;
        if (hfa != 0) {
            if (op == 0x55 || op == 0x41) {
                unsigned m = Log2Plus1(HFA_size_map[hfa]);
                if (m > 7)
                    m = 7;
                word ^= (m << 9 ^ word) & 0xe00;
            }
            word |= (-(int)(hfa != 1) & 0x100000) + 0x80000;
        }
    }
    if (word & 0xd0000)
        word |= 0x4000;
    if (word > 0x7f)
        ilsExp.chwrite((unsigned char)(word >> 8 | 0x80));
    if (word & 0xd0000)
        ilsExp.chwrite((unsigned char)(word >> 16 | 0x80));
    ilsExp.chwrite((unsigned char)word);
    if (kind == 6 && size == 0)
        ilsExp.lowrite((long)cbReal);
}

// Limits for the immediate argument of an intrinsic: out of range gets warning 0x22c and (when the argument is
// writable, flag 0x10 of its type) is masked.
static bool CheckIntrinsicImmediate(s_tree* call, unsigned long maxval, bool errorIfNotConst)
{
    s_tree* arg = call->m_right->m_left;
    if ((arg->m_flags6 & 7) == 3) {
        if (arg->m_hi == 0 && arg->m_lo <= maxval)
            return true;
        warning(1, 0x22c, arg->m_lo, arg->m_hi, 0, maxval);
        if (arg->m_type->m_f & 0x10) {
            arg->m_lo &= maxval;
            arg->m_hi = 0;
        }
        return true;
    }
    if (errorIfNotConst)
        error((ErrorNumber)0x809);
    return false;
}

// @ 0x10a37550
// regs: intrinsic ecx, call eax
void __fastcall check_intrinsic_param(INTRIN id, s_tree* call)
{
    switch ((int)id) {
    case 0x1f2: case 0x1f3: case 0x20b:
        CheckIntrinsicImmediate(call, 3, true);
        break;
    case 0x1ea: case 0x1fa: case 0x2a3: case 0x2fe: case 0x2ff: case 0x300:
        CheckIntrinsicImmediate(call, 0xff, true);
        break;
    case 0x2db: case 0x2e6:
        CheckIntrinsicImmediate(call, 0x7f, true);
        break;
    case 0x19d: case 0x1a3: case 0x1a7: case 0x2dc: case 0x2e2: case 0x2e7:
        CheckIntrinsicImmediate(call, 0xf, false);
        break;
    case 0x19f: case 0x1a5: case 0x1a9: case 0x2de: case 0x2e4: case 0x2e9:
        CheckIntrinsicImmediate(call, 0x1f, false);
        break;
    case 0x1a1: case 0x1ab: case 0x2e0: case 0x2eb:
        CheckIntrinsicImmediate(call, 0x3f, false);
        break;
    case 0x2fb: case 0x2fc:
        CheckIntrinsicImmediate(call, 7, true);
        break;
    default:
        break;
    }
}

extern char const* g_strA8ae54;                      // 0x10a8ae54 (message argument of error 0x9ba)

// @ 0x10a378f0
// regs: call ebx. Returns 1 when the intrinsic call has been written completely here.
int __fastcall pre_toil_intrinsic(s_tree* call)
{
    INTRIN id = (INTRIN)call->m_left->m_lo;
    Symbol_t* tok;
    if ((int)id < 0xd9) {
        if (id == 0xd8) {
            if (Current_function->m_flags & 0x4000)
                error((ErrorNumber)0x9ba, 0x49, g_strA8ae54);
            return 0;
        }
        if (id == 0xa4 || id == 0xa7) {
            if (call->m_right == 0)
                return 0;
            s_tree* a = call->m_right->m_left;
            if (a == 0)
                return 0;
            while (a->m_op == 0x20) {
                a = a->m_left;
                if (a == 0)
                    return 0;
            }
            if (a->m_op != 3)
                return 0;
            if (a->m_flags7 & 0 || (*((unsigned char*)a + 0x16) & 1))
                return 0;                            // a wide string
            long cb = (long)strlen((char*)a->m_left) + 1;
            if (id != 0xa7) {
                call->m_right = build_arg(BuildCint(cb), call->m_right, 2);
                call->m_left->m_lo = 0xac;
                call->m_left->m_hi = 0;
                return 0;
            }
            ttoil_1(BuildCint(cb));
            return 1;
        }
        if (id == 0xad) {
            s_tree* a = call->m_right->m_left;
            if (!g_bc88)
                return 0;
            if (a->m_op != 0x21)
                return 0;
            if (a->m_lo != 0 || a->m_hi != 0)
                return 0;
            warning(1, 0x13e);
            return 0;
        }
        check_intrinsic_param(id, call);
        return 0;
    }
    if (id != 0xdc) {
        if (id != 0xdd) {
            if (id != 0x221) {
                check_intrinsic_param(id, call);
                return 0;
            }
            if (!g_managed)
                return 0;
            if (Current_function->m_b2c & 0x20)
                return 0;
            tok = g_cbSym3;
            if (tok == 0)
                g_cbSym3 = tok = MetaDataEmitter::GetArgIteratorTokenSym(id);
            call->m_right = build_arg(BuildIdent(tok, false), call->m_right, 2);
            return 0;
        }
        if ((short)Current_function->m_type->m_f2 >= 0)
            error((ErrorNumber)0xa90, Current_function);
    }
    if (call->m_right == 0)
        return 0;
    s_tree* a = call->m_right->m_left;
    if (a == 0)
        return 0;
    Type_t* ty = a->m_type;
    if (ty->m_f & 0x100)
        ty = ty->m_base;
    a->m_lo = cP1toP2type(ty);
    a->m_hi = 0;
    a->m_op = 0x21;
    a->m_flags6 = 3;
    a->m_type = g_type_a5b4;
    if (!g_managed)
        return 0;
    if (Current_function->m_b2c & 0x20)
        return 0;
    if (id == 0xdc) {
        build_arg(BuildIdent(MetaDataEmitter::GetTokenSymFor_va_arg(ty), false), call->m_right, 2);
        tok = g_cbSym2;
        if (tok == 0)
            g_cbSym2 = tok = MetaDataEmitter::GetArgIteratorTokenSym(id);
    } else {
        tok = g_cbSym1;
        if (tok == 0)
            g_cbSym1 = tok = MetaDataEmitter::GetArgIteratorTokenSym(id);
    }
    call->m_right = build_arg(BuildIdent(tok, false), call->m_right, 2);
    return 0;
}

// @ 0x10a37ba0
// regs: symbol eax
void __fastcall RestrictCVType(Symbol_t* s)
{
    unsigned k = s->m_kind & 0x1f;
    if ((((k != 7 && k != 8 && k != 6)) || ((s->m_f1 & 1) && k != 0x15 && k != 8)) &&
        s->m_p8 != 0 && !((((unsigned long*)s->m_p8)[2] >> 22) & 1) && !(s->m_f3 & 0x10) && !(s->m_f1 & 0x40))
        CVAssignTypeForSym(s);
}

// @ 0x10a37bf0
// regs: key ebx
void __fastcall RecordRefTI(unsigned long key, Type_t const* ty)
{
    if (g_refTIDict == 0)
        g_refTIDict = dict_new<RefTIDict, 127, 128>(LIFE_0);
    unsigned long ti;
    if (!g_refTIDict->ValueAtKey(key, &ti)) {
        Type_t* canon = hash_type(ty);
        CVAssignType(canon);
        g_refTIDict->FindBucket(key, true)->value = canon->m_ti;
    }
}

// @ 0x10a37c70
// regs: dictionary ecx. The (type, TI) pairs recorded by RecordRefTI, as SSR 0x1b records
void __fastcall StoilSSR_REFTI()
{
    RefTIDict* d = g_refTIDict;
    if (!g_cv || d == 0)
        return;
    for (unsigned i = 0; i < d->m_nBuckets; i++) {
        for (ULBucket* b = d->m_buckets[i]; b != 0; b = b->next) {
            ilsGSym.chwrite(0x1b);
            ilsGSym.lowrite((long)b->key);
            ilsGSym.lowrite((long)b->value);
        }
    }
}

// @ 0x10a37e10
bool __fastcall fMustInstantiateSym(Symbol_t* s)
{
    int linkage = sdigits(s);
    unsigned k = s->m_kind & 0x1f;
    return linkage != 1 && k != 7 && k != 8 && k != 6 && (k != 10 || linkage != -1);
}

extern void* __fastcall OmpDictValueAtKey(Symbol_t* key);                 // Dictionary<Symbol_t*,Value*,..>::ValueAtKey(0x10a8a504, key)
extern void __fastcall OmpDictPut(Symbol_t* alias, void* value);          // DictionaryNoMoveToFront<..>::FindBucket(alias, true)->value = v
struct MDWorkVector : std::vector<MDWorkListItem*, stl::STLAlloc_t<MDWorkListItem*, 0> > {};
struct MDLocalFuncDeclWorkItem {                     // vtable 0x10a80ff0
    virtual void v0();
    Symbol_t* m_sym;
    MDLocalFuncDeclWorkItem(Symbol_t* s) : m_sym(s) {}
    void* operator new(size_t n, lifetime_e life) { return HeapManager::ActiveHeaps[life].AllocEven((unsigned)n); }
};
extern unsigned long* FirstFormalBucket(DLSymbolList_t*);

// @ 0x10a37e50
void __fastcall stoil(Symbol_t* sym)
{
    if (Nerrors > 0)
        return;
    unsigned char f1 = sym->m_f1;
    if (f1 & 2)
        return;
    unsigned k = sym->m_kind & 0x1f;
    if (k == 0xe) {
        stoil_1((SSR_TYPE)9, sym);
        sym->m_f1 |= 2;
        return;
    }
    bool reuse;
    if (!PchReuseCVTypes || Lex_level != 0 || (sym->IsRCAED() && (sym->m_f3 & 0x10)))
        reuse = false;
    else
        reuse = true;
    bool persistent = (f1 & 0x80) != 0;
    bool pchUsed = true;
    if (!persistent || fPersistentPch || !PchUFlag || PchCFlag)
        pchUsed = false;
    if (k == 4) {
        if (g_cv && !(f1 & 0x40)) {
            unsigned long ti;
            int* p = (int*)sym->m_p10;
            for (; p != 0; p = (int*)p[1]) {
                if (*p == 4) {
                    Type_t* pt = (Type_t*)p[2];
                    CVAssignType(pt);
                    sym->m_i28 = (int)pt->m_ti;
                    ti = pt->m_ti;
                    goto haveTI;
                }
            }
            ti = CVAssignTagTi(sym);
        haveTI:
            sym->m_type->m_ti = ti;
        }
        if (reuse && (sym->m_f1 & 1))
            return;
        if ((((unsigned long*)sym->m_p8)[2] >> 22) & 1)
            return;
        if (g_cv && (sym->m_f1 & 1) && !(sym->m_f1 & 0x40) && !pchUsed) {
            RestrictCVType(sym);
            stoil_1((SSR_TYPE)0xb, sym);
        }
        sym->m_f1 |= 2;
        return;
    }
    if (k == 5) {
        if (!g_cv) {
            sym->m_f1 |= 2;
            return;
        }
        CVAssignTypeForSym(sym);
        if (!pchUsed)
            stoil_1((SSR_TYPE)0xb, sym);
        sym->m_f1 |= 2;
        return;
    }
    if (reuse) {
        RestrictCVType(sym);
        return;
    }
    if (sym->IsTypedef() && persistent) {
        if (!pchUsed && g_cv) {
            RestrictCVType(sym);
            stoil_1((SSR_TYPE)0xb, sym);
        }
        sym->m_f1 |= 2;
        return;
    }
    if (sym->HasAliasForLocalStaticVariable()) {
        Symbol_t* alias = GetLocalStaticAlias(sym);
        alias->m_f3 ^= (sym->m_f3 ^ alias->m_f3) & 8;
        alias->m_f4 ^= (sym->m_f4 ^ alias->m_f4) & 0x40;
        OmpDictPut(alias, OmpDictValueAtKey(sym));
        if ((sym->m_flags >> 22) & 1) {
            sym->SegmentInfo();
            alias->SegmentInfo();
        }
        alias->m_type = sym->m_type;
        if (!g_cv)
            return;
        alias->IncrementRefCount();
        CVAssignTypeForSym(sym);
        if (sym->m_f1 & 0x40)
            return;
        stoil_1((SSR_TYPE)0xb, sym);
        sym->m_f1 |= 2;
        return;
    }
    bool must = fMustInstantiateSym(sym);
    if ((sym->m_f3 & 3) == 0) {
        if (!must)
            return;
        g_diag.BeginDiagnostic();
        if ((sym->m_kind & 0x1f) != 0xc) {
            if ((sym->m_kind & 0x1f) == 0xb) {
                if (sym->m_p8 != g_symVaArgTok)
                    warning(4, 100, sym);
            } else if (Lex_level != 0) {
                if (!(sym->m_f3 & 8))
                    warning(3, 0x65, sym);
                else
                    warning(4, 0xbd, sym);
            }
        }
        g_diag.EndDiagnostic();
    }
    if (sym->IsProcedure()) {
        if (Current_function != 0 && g_managed) {
            MDWorkListItem* item = (MDWorkListItem*)new (LIFE_0) MDLocalFuncDeclWorkItem(sym);
            (*ppSymTab)->m_workList->push_back(item);
            return;
        }
    } else if (g_managed && Current_function != 0 && sdigits(sym) > 0 && sdigits(sym) < 4) {
        MDWorkListItem* item = (MDWorkListItem*)new (LIFE_0) MDLocalFuncDeclWorkItem(sym);
        (*ppSymTab)->m_workList->push_back(item);
        return;
    }
    if (g_cv)
        RestrictCVType(sym);
    stoil_1((SSR_TYPE)0xb, sym);
    sym->m_f1 |= 2;
}

// @ 0x10a382c0
// regs: sink esi, symbol eax
void __fastcall writeAttr2(ILSink* sink, Symbol_t* sym, unsigned long attr)
{
    if ((sym->m_flags >> 22) & 1) {
        Symbol_t* seg = ExtDictValueAtKey(sym->m_key & 0xffffff);
        sink->loshwrite((long)seg);
        sink->loshwrite((long)attr);
        return;
    }
    sink->loshwrite((long)attr);
}

// @ 0x10a38390
// regs: type edi
Symbol_t* __fastcall CreateSymbolForComPlusSignature(Type_t const* t)
{
    Id_t* id = GetIdForTypeDname(t, "", false);
    unsigned long** e = (*ppSymTab)->m_ids->find(id);
    if (e != 0) {
        Symbol_t* s = (Symbol_t*)*e;
        s->IncrementRefCount();
        return s;
    }
    Symbol_t* s = DefaultSymbol();
    s->m_flags = (s->m_flags & 0xfffffffb) | 3;
    s->m_f1 |= 0x41;
    if (PchMustCreate && !PchFileCreated)
        s->m_f1 |= 0x80;
    s->m_b26 |= 2;
    s->m_type = (Type_t*)t;
    s->IncrementRefCount();
    return s;
}

// @ 0x10a38410
void __fastcall stoil_SSR_FILENAME(Filename* fn)
{
    Id_t* savedId = pCurId;
    if (fn->m_flags5 & 1)
        return;
    ilsGSym.chwrite(0x12);
    ilsGSym.loshwrite(0);
    Id_t** nm = fn->m_canon == 0 || ForceCanonNames ? fn->m_name : (Id_t**)fn->m_canon;
    ilsGSym.szwrite((char const*)Filename::GetPersistIdForFileName(*(unsigned char**)((char*)nm + 4)));
    pCurId = savedId;
    if (g_cv && (fn->m_flags5 & 0x10)) {
        unsigned char* sig;
        unsigned char len, kind;
        if (fn->m_sig == 0) {
            len = 0x10;
            kind = 1;
            sig = fn->m_hash16;
        } else {
            sig = fn->m_sig;
            len = fn->m_sigLen;
            kind = fn->m_sigKind;
        }
        ilsGSym.chwrite(len);
        ilsGSym.chwrite(kind);
        for (int i = 0; i < (char)len; i++)
            ilsGSym.chwrite(sig[i]);
    } else {
        ilsGSym.chwrite(0);
        ilsGSym.chwrite(0);
    }
    fn->m_flags5 |= 1;
}

// @ 0x10a38640
// regs: name esi
void __fastcall EnsureFilenameIsEmitted(unsigned char* name)
{
    Id_t* id = Filename::GetNormalizedIdForFileName(name);
    for (Filename* f = (*ppSymTab)->m_files; f != 0; f = f->m_next) {
        if (f->m_normId == id) {
            f->m_flags5 &= 0xfe;
            stoil_SSR_FILENAME(f);
            return;
        }
    }
    stoil_SSR_FILENAME(SymbolTableManager_t::PutNewFileNameSymbolWithNormalizedId((unsigned char*)id, (Id_t*)name));
}

// @ 0x10a38690
// A warning-state record: SSR 0x18, the warning number (relative to 700), its level, and a terminator
void __fastcall stoil_SSR_WARNING(unsigned int number, warn_t level)
{
    ilsGSym.chwrite(0x18);
    ilsGSym.shwrite((short)(number - 700));
    ilsGSym.chwrite((unsigned char)level);
    ilsGSym.shwrite(-1);
}

// @ 0x10a38810
// regs: symbol ecx. A function's callees (call-tree info for the profiler) with their call counts.
void __fastcall stoil_calltree(ILSink* sink, Symbol_t* sym)
{
    void** list;
    if ((sym->m_kind & 0x1f) == 7 || (sym->m_kind & 0x1f) == 8)
        list = *(void***)((char*)sym->m_p28 + 0x10);
    else
        list = *(void***)((char*)sym + 0x2c);
    if (list == 0) {
        sink->shwrite(0);
        return;
    }
    g_sym8ad5c->m_key &= 0xff000000;
    FastMap<Symbol_t*, unsigned int> callees;
    callees.m_root = 0;
    callees.m_life = (lifetime_e)3;
    unsigned int nDistinct = 0;
    for (void** node = list; node != 0; node = (void**)node[1]) {
        Symbol_t* callee = ((Symbol_t* (__fastcall*)(void*))(*(void***)node[0])[2])(node[0]);
        if (callee != 0) {
            if (callees.splay(callee)) {
                callees.m_root->value++;
            } else {
                unsigned int one = 1;
                callees.insert(callee, one);
                callees.m_root->value = 1;
                nDistinct++;
            }
        }
    }
    sink->lowrite((long)nDistinct);
    FastMap<Symbol_t*, unsigned int>::Tree* t = callees.first();
    while (t != 0) {
        unsigned long key = t->key->m_key;
        if (sink->room(5)) {
            if ((key & 0xffffff) < 0x8000) {
                *(unsigned short*)sink->m_cur = (unsigned short)(key & 0xffffff);
                sink->m_cur += 2;
            } else {
                *(unsigned long*)sink->m_cur = (key & 0xffc000 | 0x4000) * 2 | key & 0x7fff;
                sink->m_cur += 4;
            }
        }
        short n = (short)t->value;
        if ((int)n != (int)t->value)
            n = (short)0xffff;
        if (sink->room(4)) {
            if (((unsigned short)n & 0xff80) == 0) {
                *sink->m_cur++ = (unsigned char)n;
            } else {
                *sink->m_cur++ = 0x80;
                *(unsigned short*)sink->m_cur = (unsigned short)n;
                sink->m_cur += 2;
            }
        }
        if (t->right == 0)
            return;
        FastMap<Symbol_t*, unsigned int>::Tree* next = t->right;
        while (next->left != 0)
            next = next->left;
        callees.splay(next->key);
        t = callees.m_root;
    }
}

// @ 0x10a38a50
// regs: symbol eax
bool __fastcall needsRefToken(Symbol_t* s, Symbol_t* other)
{
    unsigned k = s->m_kind & 0x1f;
    if (k != 7 && k != 8 && k != 6) {
        if (k != 10)
            return false;
        if (!(s->m_f3 & 0x80)) {
            int linkage = sdigits(s);
            if (linkage > 0 && linkage < 4 && !s->IsSigTokSymbol())
                return true;
            return false;
        }
    }
    return true;
}

// The IL file a symbol record goes to: the local one inside a function body (for most record kinds), else the global.
static ILSink* PickSink(SSR_TYPE ssr, Symbol_t* s)
{
    if (Lex_level != 0) {
        switch ((int)ssr) {
        case 1:
        case 2: {
            int d = sdigits(s);
            if (d < 1 || d > 3 || (g_b311 && (s->m_f3 & 0x10)))
                return &ilsLSym;
            break;
        }
        default:
            return &ilsLSym;
        case 4:
        case 9:
            break;
        case 0xb:
            if (!g_managed || (s->m_kind & 0x1f) != 4)
                return &ilsLSym;
            break;
        }
    }
    return &ilsGSym;
}

// The name written for a symbol reference: the managed dotted name when /clr and a function, else the ANSI name.
static void WriteSymName(ILSink* ils, Symbol_t* s)
{
    if (g_managed) {
        unsigned k = s->m_kind & 0x1f;
        if (k == 7 || k == 6) {
            ils->szwrite(szDname(s, 0));
            return;
        }
    }
    ils->szwrite(szCansiDname(s));
}

struct PendingItem {                                 // lists the trailer record (SSR 0x21) is built from
    PendingItem* next;                               // +0x00
    int kind;                                        // +0x04 (7: counted string)
    unsigned char* data;                             // +0x08
};
struct PendingName {
    PendingName* inner;                              // +0x00 (the name record: [0]+4 is the string)
    unsigned char m_pad[0x18];
    PendingName* next;                               // +0x1c
};
extern PendingItem* g_pendA;                         // 0x10a8a638
extern PendingName* g_pendB;                         // 0x10a8b2d4
extern unsigned long g_pchPair[2];                   // 0x10a8a370

// @ 0x10a38aa0
// Writes one symbol record of kind `ssr` for `sym` to its IL file: symdope[ssr] is a string of field codes, each
// of which writes one field of the symbol (type word, name, linkage, ...). Field 0x11 etc. below.
// regs: symbol ecx; ssr on the stack. Frame has a security cookie.
void __fastcall stoil_1(SSR_TYPE ssr, Symbol_t* sym)
{
    Type_t* mgdBase = 0;                             // local_378: the type a cv-wrapped type wraps
    bool isArray = false;                            // local_35c
    bool needSig = false;                            // local_38a: a COM+ signature is due (field 0x33)
    bool isFunc = false;                             // local_38b
    bool needsRef = false;                           // local_389
    Type_t* type = 0;                                // local_380
    unsigned innerF = 0;                             // local_370: flags of the innermost non-derived type
    unsigned btk = 0;                                // local_360
    Type_t* derived = 0;                             // local_368: the type when it is derived
    if (sym != 0 && g_managed) {
        if (IsFuncSym(sym))
            isFunc = true;
        needsRef = needsRefToken(sym, 0);
    }
    if (HandlingControlC != 0)
        OKToHandleCtrlC();

    unsigned k = sym ? (sym->m_kind & 0x1f) : 0;
    if (sym == 0 || k == 0 || k > 0xe) {
        // no symbol: only the global record kinds
        if (ssr == (SSR_TYPE)0xb && !g_cv)
            return;
    } else {
        if (k != 5 && (sym->m_f2 & 1))
            return;
        type = sym->m_type;
        Type_t const* d = skipDerived(type);
        innerF = d->m_f;
        Type_t const* nonArr = type;
        if ((type->m_f & 0x10f) == 0x103)
            nonArr = type->m_base->getFirstNonArrayType();
        btk = (unsigned char)nonArr->m_f2 & 0x1f;
        derived = (type->m_f & 0x100) ? type : 0;
        if (k != 5) {
            if ((sym->m_flags & 7) != 7) {
                isArray = (type->m_f & 0x10f) == 0x103;
                if (isArray && ssr == (SSR_TYPE)1)
                    ssr = (SSR_TYPE)2;
                if ((type->m_f & 0x103) == 0x101)
                    mgdBase = type->m_base;
                if ((sym->m_flags >> 22) & 1) {
                    Symbol_t* seg = sym->SegmentInfo();
                    if ((seg->m_kind & 0x1f) == 0xe && !(sym->SegmentInfo()->m_f1 & 2))
                        stoil(sym->SegmentInfo());
                }
            } else {
                ssr = (SSR_TYPE)0xb;
            }
            if (ssr == (SSR_TYPE)0xb && !g_cv)
                return;
        }
    }

    unsigned char const* ops = (unsigned char const*)symdope[(int)ssr].m_ops;
    ILSink* ils = PickSink(ssr, sym);
    for (;;) {
        unsigned c = *ops++;
        if (c == 0)
            break;
        switch (c) {
        case 0x1: {                                  // size of the object
            Type_t* t = IsFuncSym(sym) ? mgdBase : type;
            unsigned long cb = 0;
            bool pack = (t->m_f & 0x600) && t->m_tag != 0 &&
                        ((void*)t->m_tag->m_p8 == (void*)g_pack_ee0 || (void*)t->m_tag->m_p8 == (void*)g_pack_ee4 ||
                         (void*)t->m_tag->m_p8 == (void*)g_pack_ee8 || (void*)t->m_tag->m_p8 == (void*)g_pack_eec);
            if (!pack) {
                cb = t->getSizeofAllocation();
                if (cb == 0 && ((sym->m_kind & 0x1f) == 0xb || (sym->m_kind & 0x1f) == 0xc))
                    GiveSizeIsZeroError(sym->m_type);
            }
            if ((sym->m_f3 & 8) && (type->m_f & 0x400) && (type->getCSUTag()->m_f4 & 1))
                OmpDictValueAtKey(sym);
            ils->lowrite((long)cb);
            break;
        }
        case 0x2: {                                  // attributes (visibility, thread-local, ...) [approximate]
            unsigned long attr = 0;
            if (IsFuncSym(sym)) {
                switch (btk & 7) {
                case 0:
                    ils->fwrite((unsigned char*)&OffsetOfSsrTrailerInSymIl, 4);
                    continue;
                case 5:
                    if (g_managed)
                        isFunc = true;
                    break;
                case 6:
                    attr |= 1;
                    break;
                case 7:
                    attr |= 5;
                    break;
                default:
                    break;
                }
            }
            if (g_managed && ssr != (SSR_TYPE)0xe) {
                Type_t* t = mgdBase ? mgdBase : type;
                if (!((Current_function != 0 && (Current_function->m_b2c & 0x20)) || sym->IsTypeTokSymbol() ||
                      ((t->m_f & 0x230) != 0 && (t->m_f & 0x1fff) != 0x10 && !t->isWchar_t() && !(t->m_f & 0x200) &&
                       !sym->IsSigTokSymbol() && ssr != (SSR_TYPE)0x1a)))
                    needSig = true;
            } else if (g_managed) {
                needSig = true;
            }
            writeAttr2(ils, sym, attr);
            break;
        }
        case 0x3:
            ils->chwrite((unsigned char)ssr);
            break;
        case 0x4:                                    // element size of an array
            if (isArray) {
                Type_t const* e = sym->m_type->getFirstNonArrayType();
                ils->lowrite((long)e->getSizeofAllocation());
            } else {
                ils->lowrite(0);
            }
            break;
        case 0x5:
            ils->loshwrite((long)(sym->m_key & 0xffffff));
            break;
        case 0x6: {                                  // CodeView type index
            unsigned long ti = 0;
            if (g_cv) {
                Symbol_t* src = sym;
                bool skip = false;
                unsigned kk = sym->m_kind & 0x1f;
                if (kk != 0 && kk < 0xf && kk != 5 && ((sym->m_flags >> 22) & 1) &&
                    (void*)sym->SegmentInfo()->m_p8 == g_p8ae94)
                    skip = true;
                if (skip) {
                    ils->lowrite(0);
                    break;
                }
                bool have = false;
                if (kk == 4) {
                    have = true;
                } else if (sym->m_type->isUDT()) {
                    src = sym->m_type->m_tag;
                    have = true;
                }
                if (have && src->m_i28 != 0)
                    ti = (unsigned long)src->m_i28;
                else
                    ti = type->m_ti;
            }
            ils->lowrite((long)ti);
            if (g_cv && g_b321 && ils == &ilsLSym && ti != 0 && type != 0) {
                unsigned kk = sym->m_kind & 0x1f;
                if ((kk == 10 || kk == 11) && !sym->IsTypedef())
                    RecordRefTI(ti, type);
            }
            break;
        }
        case 0x7:
            if (ssr == (SSR_TYPE)3)
                ils->chwrite(sym->m_b28);
            else
                ils->chwrite((unsigned char)(((ils == &ilsGSym) - 1U) & Lex_level));
            break;
        case 0x8:
            if ((sym->m_kind & 0x1f) == 9) {
                ils->chwrite(sym->m_b24);
            } else if (!(sym->m_f3 & 0x10)) {
                if ((sym->m_kind & 0x1f) == 10 && (sym->m_flags & 7) == 3)
                    ils->chwrite('$');
                else
                    ils->chwrite((unsigned char)(-((sym->m_f1 & 0x40) != 0) & 0x26));
            } else {
                ils->chwrite('%');
            }
            break;
        case 0x9:
            if (sym->m_p8 == 0 || ((((unsigned long*)sym->m_p8)[2] & 0x400000) != 0))
                ils->chwrite(0);
            else
                WriteSymName(ils, (Symbol_t*)sym->m_p8);
            break;
        case 0xa:
            ils->chwrite((unsigned char)(((sym->m_b2d & 2) != 0) + 1));
            break;
        case 0xb:
        case 0x20:
            ils->chwrite(0);
            break;
        case 0xc:
            ils->chwrite((unsigned char)sym->GetBaseType());
            break;
        case 0xd: {                                  // the type word (as ToilPrimType's, for a symbol)
            unsigned long a = 0;
            unsigned tf, tf2;                        // local_388, local_374
            Type_t* wt;                              // local_390
            if (ssr == (SSR_TYPE)4 || ssr == (SSR_TYPE)0x10 || ssr == (SSR_TYPE)0xe) {
                tf = mgdBase->m_f;
                if (tf & 0x100) tf2 = mgdBase->m_f2; else { tf = 0; tf2 = 0; }
                wt = mgdBase;
                innerF = mgdBase->getMostBasicType()->m_f;
            } else {
                if (derived != 0) { tf = derived->m_f; tf2 = derived->m_f2; } else { tf = 0; tf2 = 0; }
                wt = type;
                if ((innerF & 0x400) && derived == 0) {
                    bool agg = true;
                    if ((unsigned short)innerF != 0x403) {
                        type->getMostBasicType();
                        if (!(type->getUDTTag()->m_b2f & 1))
                            agg = false;
                    }
                    if (agg && (!((type->m_f & 0x400) && type->m_tag != 0 && ((type->m_tag->m_s2e >> 12) & 1)) || !type->isPack()))
                        a = 0x10;
                }
            }
            unsigned short ga;
            if (!(wt->m_f & 0x100) || (wt->m_f & 0x10f) == 0x103 || sym->GetBaseType() != 3)
                ga = sym->get_align();
            else
                ga = 0;
            unsigned short al = getAllocationAlignmentForType(wt, ga);
            unsigned long alignWord = (unsigned long)(Log2Plus1(al) & 0xf) << 9;
            if (ga != 0) {
                if (alignWord <= (unsigned long)(Log2Plus1(ga) & 0xf) << 9) {
                    a |= 0x10000;
                    unsigned kk = sym->m_kind & 0x1f;
                    if (Current_function != 0 && (kk == 10 || kk == 11 || kk == 12))
                        Current_function->m_b2c |= 0x80;
                }
            }
            if (tf2 & 0x100)
                a |= 0x40000;
            unsigned cls = tf & 0x10f;
            if (cls == 0x103) {
                a |= 6;
            } else if (cls == 0x102 || cls == 0x106 || cls == 0x100 || cls == 0x104) {
                if ((wt->isPointer() && (wt->m_f & 0x4000)) || (wt->m_f & 0x10f) == 0x106)
                    a |= 4;
                else
                    a |= 3;
            } else if (wt->isUnsigned()) {
                a |= 2;
            } else {
                switch (innerF & 0xffff) {
                case 0x11: case 0x12: case 0x13: case 0x14: case 0x19: case 0x1a: case 0x203: case 0x2011:
                    a |= 1;
                    break;
                case 0x26: case 0x27: case 0x28:
                    a |= 5;
                    break;
                case 0x40:
                    a |= 7;
                    break;
                case 0x1001:
                    a |= 0xe;
                    break;
                case 0x401: case 0x402: case 0x403:
                    a |= (((wt->m_tag->m_s2e >> 12) & 1) && wt->isPack()) ? 0xd : 6;
                    break;
                case 0x802:
                    a |= 2;
                    break;
                default:
                    break;
                }
            }
            if (ssr == (SSR_TYPE)1) {
                if ((a & 6) == 6) {
                    HFA_t hfa = GetSymHFA(sym);
                    if (hfa != HFA_NONE) {
                        unsigned kk = sym->m_kind & 0x1f;
                        if (kk == 0xb || kk == 0xc)
                            alignWord = (unsigned long)(Log2Plus1(HFA_size_map[hfa]) & 0xf) << 9;
                        a |= (-(int)(hfa != HFA_1) & 0x100000) + 0x80000;
                    }
                }
            } else if (ssr == (SSR_TYPE)0xe && (a & 6) == 6 && (mgdBase->m_f & 0x400)) {
                mgdBase->getMostBasicType();
                HFA_t hfa = (HFA_t)(mgdBase->getUDTTag()->m_s2e >> 14);
                if (hfa != HFA_NONE)
                    a |= (-(int)(hfa != HFA_1) & 0x100000) + 0x80000;
            }
            unsigned long word = alignWord | a;
            if (word & 0xd0000)
                word |= 0x4000;
            if (word > 0x7f)
                ils->chwrite((unsigned char)(word >> 8 | 0x80));
            if (word & 0xd0000)
                ils->chwrite((unsigned char)(word >> 16 | 0x80));
            ils->chwrite((unsigned char)word);
            break;
        }
        case 0xe:
            ils->shwrite((short)(sym->m_f3 & 3));
            break;
        case 0xf:
            if (((((unsigned long*)(long)sym->m_i24)[2] >> 22) & 1) != 0)
                ils->chwrite(0);
            else
                ils->szwrite(szCansiDname((Symbol_t*)(long)sym->m_i24));
            break;
        case 0x10:
            ils->chwrite((unsigned char)sym->GetVisibilityClass(ssr));
            break;
        case 0x11: {                                 // linkage class
            if (IsFuncSym(sym) && (sym->m_f1 & 1)) {
                unsigned long fl = sym->m_flags;
                if ((fl >> 16) & 1)
                    ils->chwrite(9);
                else if ((fl >> 17) & 1)
                    ils->chwrite(10);
                else if (fl & 0x40)
                    ils->chwrite(5);
                else if ((fl & 7) == 3)
                    ils->chwrite((unsigned char)(g_managed * 2 + 3));
                else
                    ils->chwrite(5);
            } else {
                int d = sdigits(sym);
                if (d == 3) {
                    error((ErrorNumber)0x851, sym);
                    ils->chwrite(2);
                } else {
                    if ((sym->m_flags & 0x100) && d != 1)
                        warning(1, 0x1fa, sym);
                    ils->chwrite((unsigned char)((-(int)((sym->m_flags >> 17) & 1) & 6) + 4));
                }
            }
            break;
        }
        case 0x13:
            ils->lowrite(0);
            break;
        case 0x14: {                                 // a constant: 2, 4 or 8 bytes of value
            unsigned long lo, hi;
            if ((sym->m_kind & 0x1f) == 5) {
                lo = (unsigned long)sym->m_i24;
                hi = (unsigned long)sym->m_i28;
            } else {
                lo = ((unsigned long*)sym->m_p28)[4];
                hi = ((unsigned long*)sym->m_p28)[5];
            }
            int size;
            if (((lo & 0xffff8000) == 0 && hi == 0) || ((lo & 0xffff8000) == 0xffff8000 && hi == 0xffffffff))
                size = 2;
            else if (((lo & 0x80000000) == 0 && hi == 0) || ((lo & 0x80000000) == 0x80000000 && hi == 0xffffffff))
                size = 4;
            else
                size = 8;
            ils->shwrite((short)size);
            long w = (long)lo;
            for (;;) {
                for (int i = 0; i < 2; i++) {
                    if (size == 0)
                        goto done14;
                    ils->chwrite((unsigned char)w);
                    ils->chwrite((unsigned char)(w >> 8));
                    size -= 2;
                    w >>= 16;
                }
                if (size == 0)
                    break;
                w = (long)hi;
            }
        done14:
            break;
        }
        case 0x15:
            ils->loshwrite((long)(GetLocalStaticAlias(sym)->m_key & 0xffffff));
            break;
        case 0x16: {
            Symbol_t* s2 = ExtDictValueAtKey(sym->m_key & 0xffffff);
            ils->loshwrite(s2 ? (long)(s2->m_key & 0xffffff) : 0);
            break;
        }
        case 0x17: {
            unsigned char v = sym->m_b28;
            if (v == 0 || v == 2 || v == 1 || v == 3 || v == 7 || v == 6 || v == 4 || v == 5 || v == 0x1d)
                ils->chwrite(v);
            else
                ils->chwrite(1);
            break;
        }
        case 0x18:
            ils->lowrite((long)((CurFuncInPch ? g_u8af70 : 0) + CurFuncSyOff));
            break;
        case 0x19:
            ils->shwrite(0);
            break;
        case 0x1a:
            if ((NoExpansion || (short)type->m_f2 < 0) && ((sym->m_flags >> 8) & 1))
                warning(4, ((sym->m_flags >> 9) & 1) * 4 + 0x2c6, sym);
            ils->loshwrite(0);
            break;
        case 0x1d: {
            unsigned long v = 0x386;
            ils->fwrite((unsigned char*)&v, 4);
            break;
        }
        case 0x1e: {
            unsigned long v = 0x1321829;
            ils->fwrite((unsigned char*)&v, 4);
            break;
        }
        case 0x21: {                                 // the trailer: file name list, pending records, ...
            long nItems = 0;
            ils->flushFile();
            OffsetOfSsrTrailerInSymIl = ftell(ils->m_file) - 1;
            ils->lowrite(0);
            if (PchFinalFileName == 0) {
                ils->chwrite(0);
            } else {
                ils->szwrite(SzCanonFullPath(0, 0, 0));
                ils->lowrite(0);
                ils->fwrite((unsigned char*)g_pchPair, 8);
            }
            PendingItem* p = g_pendA;
            g_pendA = 0;
            while (p != 0) {                         // reverse the list, counting
                PendingItem* nx = p->next;
                p->next = g_pendA;
                g_pendA = p;
                nItems++;
                p = nx;
            }
            for (PendingName* n = g_pendB; n != 0; n = n->next)
                nItems++;
            ils->lowrite(nItems);
            if (nItems != 0) {
                for (PendingItem* q = g_pendA; q != 0; q = q->next) {
                    ils->chwrite((unsigned char)q->kind);
                    if (q->kind == 7) {
                        unsigned char* s = q->data;
                        for (int n = (char)*s + 1; n != 0; n--)
                            ils->chwrite(*s++);
                    } else {
                        ils->szwrite((char const*)q->data);
                    }
                }
                for (PendingName* n = g_pendB; n != 0; n = n->next) {
                    ils->chwrite(0xd);
                    char const* nm = *(char const**)((char*)n->inner + 4);
                    size_t len = strlen(nm) + 1;
                    if (ils->room((long)len + 1)) {
                        memcpy(ils->m_cur, nm, len);
                        ils->m_cur += len;
                    }
                }
            }
            break;
        }
        case 0x22:
        case 0x26:
        case 0x28:
        case 0x29:
            C1_ICE(0x1755);
            break;
        case 0x23:
            ils->shwrite(0);
            break;
        case 0x25: {
            unsigned long v = g_u8af64;
            ils->fwrite((unsigned char*)&v, 4);
            break;
        }
        case 0x2a: {                                 // header flags
            unsigned long fl = 2;
            if (g_managed)
                fl = 6;
            unsigned long w = fl | 0x10;
            if (fEmitCallTrees)
                w = fl | 0x110;
            if (g_bc98)
                w |= 0x20;
            ils->fwrite((unsigned char*)&w, 4);
            ils->shwrite(0);
            ils->shwrite(0);
            ils->shwrite(0);
            break;
        }
        case 0x2c:
            if (isFunc) {
                ils->chwrite(6);
                unsigned long tok = MetaDataEmitter::GetEmitTokenForMember(sym);
                ils->lowrite((long)tok);
                unsigned long md = GetComPlusMetaDataForTag(sym);
                if (md != 0xa000000)
                    MetaDataEmitter::DefineCompilerCustomMetaData(md, 0);
                if (ssr == (SSR_TYPE)0xe)
                    ils->lowrite(0);
            }
            break;
        case 0x2e:
            if (fEmitCallTrees &&
                ((sym->m_kind & 0x1f) == 7 || (sym->m_kind & 0x1f) == 8 || (g_bc98 && (sym->m_f4 & 0x40))))
                stoil_calltree(ils, sym);
            break;
        case 0x2f:
            if (sym->m_u30 != 0 && (sym->m_u30 & 0xc0) == 0)
                sym->m_u30 |= 0x80;
            ils->fwrite((unsigned char*)&sym->m_u30, 4);
            break;
        case 0x31:
            if (!(sym->m_f3 & 0x80)) {
                if (!needsRef)
                    break;
                ils->lowrite((long)MetaDataEmitter::GetEmitTokenForMember(sym));
            } else {
                ils->lowrite((long)MetaDataEmitter::GetEmitTokenForTokenSym(sym));
            }
            break;
        case 0x32:
            break;
        case 0x33:
            if (needSig) {
                Type_t* st = type;
                if (ssr == (SSR_TYPE)4 || ssr == (SSR_TYPE)0x10 || ssr == (SSR_TYPE)0xe)
                    st = mgdBase;
                if (ils == &ilsLSym) {
                    ilsLSym.loshwrite((long)CreateSymbolForComPlusSignature(st)->m_key);
                } else {
                    CorSigEncode enc(CorSigEncode::Kind0);
                    enc.CheckEncodeArrayDim(st);
                    enc.EncodeType(st);
                    ils->lowrite((long)(enc.m_cur - enc.m_base));
                    ils->fwrite(enc.m_base, (long)(enc.m_cur - enc.m_base));
                }
                if (ssr == (SSR_TYPE)2) {
                    Type_t const* elem = type->getFirstNonArrayType();
                    if (ils == &ilsLSym) {
                        Symbol_t* cs = CreateSymbolForComPlusSignature(elem);
                        cs->IncrementRefCount();
                        ilsLSym.loshwrite((long)cs->m_key);
                        needSig = false;
                        break;
                    }
                    CorSigEncode enc2(CorSigEncode::Kind1);
                    enc2.EncodeType(elem);
                    ils->lowrite((long)(enc2.m_cur - enc2.m_base));
                    ils->fwrite(enc2.m_base, (long)(enc2.m_cur - enc2.m_base));
                }
                needSig = false;
            }
            break;
        case 0x35:
            ils->fwrite((unsigned char*)&OffsetOfSsrTrailerInSymIl, 4);
            break;
        default:
            C1_ICE(0x18cd);
        }
    }
}

// @ 0x10a3a250
// regs: tree esi. Writes one statement tree (the walker state is restored only when there were no errors).
void __fastcall ttoil(s_tree* t)
{
    bool savedWalked = currentTreeWalker.m_walked;
    s_tree* savedTree = currentTreeWalker.m_tree;
    currentTreeWalker.m_tree = t;
    currentTreeWalker.m_walked = false;
    if (Nerrors == 0) {
        op_pragma((PRAGMA_TYPE)1);
        t->m_flags5 |= 0x20;
        ttoil_1(t);
        op_toil((OPTYPE)0x4b, 0);
        currentTreeWalker.m_tree = savedTree;
        currentTreeWalker.m_walked = savedWalked;
    }
}

// @ 0x10a3a2a0
void __fastcall ttoil_direct(s_tree* t)
{
    bool savedWalked = currentTreeWalker.m_walked;
    s_tree* savedTree = currentTreeWalker.m_tree;
    currentTreeWalker.m_walked = false;
    currentTreeWalker.m_tree = t;
    ttoil_1(t);
    currentTreeWalker.m_tree = savedTree;
    currentTreeWalker.m_walked = savedWalked;
}

// @ 0x10a3a2d0
// regs: tree eax
void __fastcall ttoil_specific(OPTYPE op, s_tree* t)
{
    bool savedWalked = currentTreeWalker.m_walked;
    s_tree* savedTree = currentTreeWalker.m_tree;
    currentTreeWalker.m_tree = t;
    currentTreeWalker.m_walked = false;
    op_toil(op, t);
    currentTreeWalker.m_tree = savedTree;
    currentTreeWalker.m_walked = savedWalked;
}

// @ 0x10a3a310
// regs: tree eax. Does the identifier `t` get the managed entry-point op (ldftn-style) rather than the native one?
bool __fastcall use_managed_entry(s_tree* t)
{
    if (!g_managed)
        return false;
    if ((t->m_type->m_f2 & 7) != 5) {
        bool native;
        if (Current_function == 0)
            native = *(char*)(*g_p8a528 + 8) == 0;
        else
            native = !((Current_function->m_b2c >> 5) & 1);
        if (!native)
            return false;
        short f = (short)t->m_type->m_f;
        if (f == 0x4106 || f == (short)-0x7efa)
            return false;
    }
    return true;
}

// @ 0x10a3a370
void __fastcall ttoil_L_LBRACK_helper(s_tree* t)
{
    s_tree* cur = t;
    if (t->m_op == 0x12) {
        ttoil_L_LBRACK_helper(t->m_left);
    } else {
        if (t->m_op != 0xf1)
            goto tail;
        s_tree* l = t->m_left;
        if (l->m_op == 2) {
            if (use_managed_entry(l))
                op_toil(OP_MANAGED_SYMREF, l);
            else
                op_toil((OPTYPE)Tokstrings_optype[l->m_op], l);
        } else {
            ttoil_1(l);
        }
    }
    ttoil_1(t->m_right);
tail:
    if (t->m_op == 2 && use_managed_entry(cur)) {
        op_toil(OP_MANAGED_SYMREF, cur);
        return;
    }
    op_toil((OPTYPE)Tokstrings_optype[t->m_op], cur);
}

// @ 0x10a3a410
// regs: tree edi. Operand of an indexing/member op: a chain of [] on one array is written in one go.
void __fastcall ttoil_helper(s_tree* t)
{
    unsigned short op = t->m_op;
    if (op == 2) {
        if (use_managed_entry(t))
            op_toil(OP_MANAGED_SYMREF, t);
        else
            op_toil((OPTYPE)0x26, t);
        return;
    }
    if (op != 0x12) {
        if (op != 0xf1) {
            ttoil_1(t);
            return;
        }
        s_tree* l = t->m_left;
        if (l->m_op == 2) {
            if (use_managed_entry(l))
                op_toil(OP_MANAGED_SYMREF, l);
            else
                op_toil((OPTYPE)Tokstrings_optype[l->m_op], l);
        } else {
            ttoil_1(l);
        }
        ttoil_1(t->m_right);
        op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
        return;
    }
    s_tree* p = t->m_left;
    int depth = 1;
    while (p->m_op == 0x12) {
        p = p->m_left;
        depth++;
    }
    s_tree* sym = 0;
    if (p->m_op == 2) {
        sym = p->m_left;
    } else if (p->m_op == 0xf1 && p->m_left->m_op == 2) {
        sym = p->m_left->m_left;
    }
    if (sym != 0) {
        Type_t* at = p->m_type->m_base;              // the declared array type
        int dims = 1;
        while ((at->m_f & 0x10f) == 0x103) {
            at = at->m_base;
            dims++;
        }
        if (depth == dims) {
            ttoil_L_LBRACK_helper(t);
            return;
        }
        ((Symbol_t*)at)->isAddressed(false);
    }
    ttoil_1(t->m_left);
    ttoil_1(t->m_right);
    op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
}


// @ 0x10a3a570
// Writes an expression tree: operands first (post-order), then the node's op via op_toil.
void __fastcall ttoil_1(s_tree* t)
{
    if (Nerrors != 0)
        return;
    while (t != 0) {
        if (t->m_op == 0xfe && t->m_left->m_lo == 0x222) {
            // intrinsic 0x222: every argument must be a string literal; wide ones are converted to UTF-8
            s_tree* arg = t->m_right;
            if (arg == 0) {
                error((ErrorNumber)0x80b, 0x73, " ");
            } else {
                do {
                    s_tree* a = arg->m_left;
                    if (a->m_op == 3 && ((*((unsigned char*)a + 0x16)) & 1)) {
                        unsigned short* w = (unsigned short*)a->m_left;
                        unsigned int nch = (unsigned short)((unsigned long)a->m_right) >> 1;
                        unsigned long cb = UTF8LengthOfUnicodeCch(nch);
                        unsigned short* buf =
                            (unsigned short*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((unsigned)((cb + 3) & ~3u));
                        UnicodeToUTF8Cch(0, w, nch, buf, (unsigned)cb);
                        a->m_left = (s_tree*)buf;
                        *(unsigned short*)&a->m_right = (unsigned short)cb;
                        if (strlen((char*)buf) + 1 != cb)
                            warning(1, 0x1ba);
                        a->m_op = 0xd8;
                    } else if (!g_managed || a->m_op != 0xfe) {
                        error((ErrorNumber)0x80b, 0x4c, (int)(short)a->m_op);
                    }
                    arg = arg->m_right;
                } while (arg != 0);
            }
        }
        if (Tokstrings_mvalue[t->m_op] & 0x80) {
            for (;;) {
                int op = (short)t->m_op;
                if (op > 0x115)
                    break;
                if (op == 0x115) {
                    t = t->m_right;
                    if (!(Tokstrings_mvalue[t->m_op] & 0x80))
                        break;
                    continue;
                }
                if ((unsigned)(op - 3) >= 0xfe)
                    break;
                switch (op) {
                case 3: {
                    s_tree* n = InitString(t, false);
                    if (n == 0)
                        return;
                    op_toil((OPTYPE)Tokstrings_optype[n->m_op], n);
                    return;
                }
                case 0x10: {
                    t->m_left->m_flags5 |= 0x20;
                    s_tree* r = t->m_right;
                    r->m_flags5 = (unsigned char)(r->m_flags5 ^ (((t->m_flags5 | r->m_flags5) ^ r->m_flags5) & 0x20));
                    break;
                }
                case 0x20:
                    if (t->m_left->m_type->m_f & 0x40) {
                        s_tree* n = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
                        n->m_flags6 = 3;
                        n->m_op = 0x21;
                        n->m_type = g_type_a584;
                        n->m_lo = 0;
                        n->m_hi = 0;
                        unsigned char vs = ValueSize(0);
                        n->m_flags6 = 0x83;
                        n->m_flags5 = (unsigned char)(n->m_flags5 ^ ((vs * 2 ^ n->m_flags5) & 0xe));
                        n->m_type = g_type_a5c0;
                        t = BinaryTree((e_token_t)0x10, n, n, g_type_a5c0);
                        if (Nerrors != 0)
                            return;
                        goto next;
                    }
                    break;
                case 0x3a: {                         // switch: the case values with their targets
                    ttoil_1(t->m_left);
                    op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
                    for (unsigned long* c = (unsigned long*)t->m_right; c != 0; c = (unsigned long*)*c) {
                        VerifyJump((Symbol_t*)c[4]);
                        ((Type_t*)0)->m_f;           // (two getMostBasicType calls whose results are unused)
                        s_tree* v1 = BuildBigInt(*(__int64*)(c + 2), (int)c[3]);
                        s_tree* v2 = BuildBigInt(*(__int64*)(c + 2), (int)c[3]);
                        op_toil((OPTYPE)Tokstrings_optype[v1->m_op], v1);
                        op_toil((OPTYPE)0x3d, v2);
                    }
                    op_toil((OPTYPE)0x4c, 0);
                    return;
                }
                case 0xac:
                    if (t->m_op == 0xac && !(t->m_flags5 & 0x20) && t->m_left->m_op == 2) {
                        op_toil((OPTYPE)0xb9, t);
                        return;
                    }
                    break;
                case 0xf7:
                    if (t->m_right == 0)
                        t->m_right = AddUnaryNode((e_token_t)0xc4, 0, 0);
                    break;
                case 0xfa: {                         // function entry: formals that need a record get one
                    Symbol_t* fn = t->m_left->m_sym;
                    unsigned char saved = fn->m_f3;
                    ttoil_1(t->m_left);
                    fn->m_f3 = (unsigned char)(fn->m_f3 ^ (((fn->m_f3 ^ saved) & 3)));
                    op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
                    void** head = ((void***)fn->m_p28)[4];
                    if (head != 0)
                        ((void***)fn->m_p28)[4] = (void**)head[1];
                    std::vector<Symbol_t*, stl::STLAlloc_t<Symbol_t*, 3> > formals;
                    formals._Proxy = 0;
                    formals._Myfirst = formals._Mylast = formals._Myend = 0;
                    formals.reserve(CurFuncNumFormals);
                    for (void** it = (void**)FirstFormalBucket(CurrFormalList); it != 0; it = (void**)it[0]) {
                        Symbol_t* f = (Symbol_t*)((char*)it - 8);
                        formals.push_back(f);
                    }
                    for (Symbol_t** p = formals._Mylast; p != formals._Myfirst; --p) {
                        Symbol_t* f = p[-1];
                        unsigned kk = f->m_kind & 0x1f;
                        if (!(f->m_f1 & 2) && (kk == 0xb || kk == 0xc))
                            op_toil((OPTYPE)0x2d, build_snode(f, false));
                    }
                    op_toil((OPTYPE)0x4c, 0);
                    return;
                }
                case 0xfe:
                    if (pre_toil_intrinsic(t))
                        return;
                    // fall through
                case 0xfc: {                         // a call
                    if (g_bc88 && t->m_op == 0xfc && t->m_left->m_op == 2) {
                        Symbol_t* f = t->m_left->m_sym;
                        if ((f->m_kind & 0x1f) == 7 && t->m_right != 0)
                            CheckPrintf((Id_t*)f->m_p8, f);
                    }
                    ttoil_1(t->m_left);
                    if (t->m_op == 0xfc && g_cv)
                        t->m_op = 0xfd;
                    op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
                    for (s_tree* arg = t->m_right; arg != 0; arg = arg->m_right) {
                        s_tree* a = arg->m_left;
                        if (a->m_type->isP2MultiByteMinusArray() && g_managed && Current_function != 0 &&
                            !(Current_function->m_b2c & 0x20) && !(a->m_flags5 & 0x20))
                            a = BuildCorLDObj(a);
                        ttoil_1(a);
                        op_toil((OPTYPE)0x55, t);
                    }
                    op_toil((OPTYPE)0x4c, 0);
                    return;
                }
                case 0x100:
                    t = t->m_left;
                    if (Nerrors != 0)
                        return;
                    goto next;
                default:
                    break;
                }
                break;
            }
        }
        // dispatch on the op of what is left
        {
            int op = (short)t->m_op;
            bool helper = false;
            if (op < 0xdf) {
                if (op > 0xdb) {
                    helper = true;
                } else if (op == 2) {
                    Symbol_t* s = t->m_sym;
                    if (!s->IsProcedure() && (s->m_kind & 0x1f) != 9)
                        s->isAddressed(false);
                    unsigned char c = t->m_flags6;
                    if ((c & 7) != 0) {
                        s_tree* arg;
                        if ((c & 7) == 1) {
                            arg = t->m_left;
                            ttoil_1(arg);
                        } else if ((c & 7) == 2) {
                            ttoil_1(t->m_left);
                            arg = t->m_right;
                            ttoil_1(arg);
                        }
                    } else if (c & 0x40) {
                        error((ErrorNumber)0x84c);
                        return;
                    }
                    if (use_managed_entry(t))
                        op_toil(OP_MANAGED_SYMREF, t);
                    else
                        op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
                    return;
                } else if (op == 0xe || op == 0x2e) {
                    helper = true;
                } else if (op == 0xac) {
                    goto case10c;
                }
            } else if (op - 0xe5U <= 0x9a) {
                if ((op >= 0xe5 && op <= 0xed) || op == 0xf3 || op == 0xf4) {
                    helper = true;
                } else if (op == 0x10c) {
                case10c:
                    if (t->m_left->m_op == 2) {
                        op_toil((OPTYPE)0xb9, t);
                        return;
                    }
                    ttoil_helper(t->m_left);
                    op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
                    return;
                } else if (op == 0x17e || op == 0x17f) {
                    t = t->m_left;
                    if (Nerrors != 0)
                        return;
                    continue;
                }
            }
            if (helper) {
                ttoil_helper(t->m_left);
                ttoil_1(t->m_right);
                op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
                return;
            }
            // generic: operands by count, then the op
            unsigned char c = t->m_flags6;
            if ((c & 7) == 0) {
                if (c & 0x40) {
                    error((ErrorNumber)0x84c);
                    return;
                }
            } else if ((c & 7) == 1) {
                ttoil_1(t->m_left);
                if (t->m_op == 0x24)
                    return;
            } else if ((c & 7) == 2) {
                ttoil_1(t->m_left);
                ttoil_1(t->m_right);
            }
            op_toil((OPTYPE)Tokstrings_optype[t->m_op], t);
            return;
        }
    next:;
    }
}

// @ 0x10a3aec0
// A constant of cb bytes: -127..127 as one byte, else 0x80 and the value as 32-bit words
void __fastcall expil_SizedConst(__int64 v, unsigned long cb)
{
    if ((unsigned __int64)(v + 0x7f) < 0xff) {
        if (ilsExp.room(2))
            *ilsExp.m_cur++ = (unsigned char)v;
        return;
    }
    if (ilsExp.room(2))
        *ilsExp.m_cur++ = 0x80;
    unsigned long* words = (unsigned long*)&v;
    if (ilsExp.room(5)) {
        *(unsigned long*)ilsExp.m_cur = words[0];
        ilsExp.m_cur += 4;
    }
    for (int i = 1; i < (int)(cb / 4); i++) {
        if (ilsExp.room(5)) {
            *(unsigned long*)ilsExp.m_cur = words[i];
            ilsExp.m_cur += 4;
        }
    }
}

// @ 0x10a3b040
void __fastcall OutputExpOp(OPTYPE op)
{
    if (ilsExp.room(2))
        *ilsExp.m_cur++ = (unsigned char)op;
}

// @ 0x10a3b090
// Writes the record of one expression node: the op byte, then one field per code in expdope[op]:
// 1 kind flag of the symbol, 2 the symbol/number operand, 3 operand class of a derived type, 6/11 the type word
// (11 also the constant's value), 7/13/14 a zero, 8 a symbol reference, 17 the right operand as a number, 25 a string,
// 27 the type's CodeView index. regs: op ebx
void __fastcall op_toil(OPTYPE op, s_tree* t)
{
    if (Nerrors != 0)
        return;
    if (op == OP_BAD)
        C1_ICE(0x1f12);
    OutputExpOp(op);
    unsigned char const* codes = (unsigned char const*)expdope[(int)op];
    CurFuncNumExNodes++;
    if (codes == 0)
        return;
    while (*codes != 0) {
        unsigned code = *codes++;
        switch (code) {
        case 1:
            ilsExp.chwrite((t->m_sym->m_kind & 0x1f) == 0xb);
            break;
        case 2:
            ilsExp.lowrite((long)t->m_lo);
            break;
        case 3: {
            Type_t const* p = t->m_left->m_type;     // a derived type
            unsigned cls;
            ExplicitComdat = true;
            switch (p->m_f2 & 7) {
            case 1:
                cls = 0;
                break;
            case 2:
                cls = 4;
                break;
            case 3:
                if ((p->m_f & 0x103) != 0x101) {
                    p = p->m_base;
                    p = (p->m_f & 0x100) ? p : 0;
                }
                cls = 0x10;
                break;
            case 4:
                cls = 0x14;
                break;
            case 5:
                cls = (t->m_left->m_flags7 & 0x10) ? 0xf : 0xc;
                break;
            case 6:
                goto symref;
            case 7:
                ilsExp.loshwrite(0);
                continue;
            default:
                C1_ICE(0);                           // (halt_baddata)
                continue;
            }
            if ((short)p->m_f2 < 0)
                cls |= 0x40;
            ilsExp.chwrite((unsigned char)cls);
            break;
        }
        case 7:
        case 13:
        case 14:
            ilsExp.chwrite(0);
            break;
        case 8:
        symref: {                                    // a symbol reference
            unsigned long key = 0;
            Symbol_t* s;
            bool noOmp = false;
            if (op == 0x27 || op == 0x28) {
                ilsExp.loshwrite(0);
                break;
            } else if (op == 0x29 || op == 0x2d) {
                ilsExp.loshwrite((long)(t->m_sym->m_key & 0xffffff));
                break;
            } else if (op >= 0x38 && op <= 0x3a) {
                s = t->m_sym;
                VerifyJump(s);
            } else if (op == 0x3b || op == 0x3c) {
                s = SwitchLabel;
                s->IncrementRefCount();
                VerifyJump(s);
            } else if (op == 0x3d) {
                ilsExp.loshwrite(*(long*)((char*)t + 4));
                break;
            } else if (op == 0x42) {
                s = 0;
                if (g_managed && *(char*)(*g_p8a528 + 8) == 0) {
                    Type_t* vt = t->m_right->m_type;
                    if (vt->m_f & 0x200) {
                        s = MetaDataEmitter::GetTokenSymFor_va_arg(g_type_a584);
                    } else {
                        if ((vt->m_f & 0x10f) == 0x103)
                            vt = (Type_t*)vt->getTypeDecayArrayToPointer();
                        s = MetaDataEmitter::GetTokenSymFor_va_arg(vt);
                    }
                }
            } else if (op == 0xb9) {
                s = t->m_left->m_sym;
                noOmp = (t->m_left->m_flags7 & 1) != 0;
            } else {
                noOmp = (t->m_flags7 & 1) != 0;
                s = t->m_sym;
            }
            if (s != 0) {
                if (!noOmp) {
                    unsigned sk = s->m_kind & 0x1f;
                    if ((sk == 10 && (s->m_b26 & 8)) || (sk == 0xb && (s->m_b24 & 2)))
                        s = *(Symbol_t**)OmpGetValue(s);
                }
                key = SymRefKey(s);
            }
            ilsExp.loshwrite((long)key);
            break;
        }
        case 6:
            ToilPrimType(op, t, 2);
            break;
        case 11: {                                   // the type word, then the constant's value
            ToilPrimType(op, t, 1);
            Type_t const* ty = t->m_type;
            if (ty->m_f & 0x100) {
                if (ty->m_f2 & 0x200)
                    expil_SizedConst(*(__int64*)&t->m_lo, 8);
                else
                    ilsExp.lowrite((long)t->m_lo);
                break;
            }
            unsigned short mf = ty->getMostBasicType()->m_f;
            if ((mf & 0x90) || (mf & 0x200)) {
                expil_SizedConst(*(__int64*)&t->m_lo, (unsigned long)(long)sizeof_bt[mf & 0xf]);
            } else if (mf & 0x20) {
                ilsExp.fwrite((unsigned char*)t->m_lo, 8);
                ilsExp.fwrite((unsigned char*)t->m_lo + 10, 2);
            } else if (mf & 0x40) {
                ilsExp.lowrite((long)t->m_lo);
            }
            break;
        }
        case 17:
            ilsExp.loshwrite((long)t->m_hi);
            break;
        case 25: {                                   // a string constant: length and bytes
            char const* str = (char const*)t->m_lo;
            long len = (long)strlen(str);
            ilsExp.lowrite(len + 1);
            ilsExp.fwrite((unsigned char*)str, len);
            ilsExp.chwrite(0);
            break;
        }
        case 27: {
            Type_t* ty = t->m_type;
            CVAssignType(ty);
            ilsExp.lowrite((long)ty->m_ti);
            break;
        }
        default:
            break;
        }
    }
}

// @ 0x10a3b5c0
// Conditional branch on `cond` to `label`: && and || become label sequences; `sense` is the sense of the jump
void __fastcall cbranch(s_tree* cond, s_tree* label, int sense)
{
    unsigned optype;
    for (;;) {
        Type_t* ty = cond->m_type;
        if ((ty->m_f & 0x40) || (char)ty->m_f < 0)
            error((ErrorNumber)0x884, ty);
        if ((cond->m_flags6 & 7) == 3 || (cond->m_flags6 & 7) == 5)
            warning(4, 0x7f);
        optype = Tokstrings_optype[cond->m_op];
        if (optype != 0x1a)
            break;
        cond = cond->m_left;
        sense = (sense == 0);
    }
    if (optype == 0x1b) {
        s_tree* s = label;
        if (sense == 0)
            s = MakeMyLabel(label->m_left->m_sym->m_i24);
        cbranch(cond->m_left, s, 1);
        cbranch(cond->m_right, label, sense);
        if (sense == 0)
            LabelToil(s);
    } else if (optype == 0x1c) {
        s_tree* s = label;
        if (sense != 0)
            s = MakeMyLabel(label->m_left->m_sym->m_i24);
        cbranch(cond->m_left, s, 0);
        cbranch(cond->m_right, label, sense);
        if (sense != 0)
            LabelToil(s);
    } else if (!(cond->m_type->m_f & 0x400)) {
        op_pragma((PRAGMA_TYPE)1);
        ttoil_direct(cond);
        ttoil_specific((OPTYPE)(0x38 + (sense != 0)), label);
    } else {
        error((ErrorNumber)0x823, cond->m_type);
    }
}

// @ 0x10a3b700
// regs: symbol eax. The letter used in messages for a label's kind, and the token it stands for.
char __fastcall GetLabelFormatSpecifier(Symbol_t* label, e_token_t& tok)
{
    switch (label->m_i24) {
    case 0:
        tok = (e_token_t)2;
        return 'S';
    default:
        tok = (e_token_t)2;
        return 'L';
    case 0xb: case 0x12: case 0x1a:
        tok = (e_token_t)0x1f;
        return 'L';
    case 0xc: case 0x1b:
        tok = (e_token_t)0x22;
        return 'L';
    case 0x13:
        tok = (e_token_t)0x3b;
        return 'L';
    case 0x14:
        tok = (e_token_t)0x3c;
        return 'L';
    case 0x1f:
        tok = (e_token_t)0x33;
        return 'L';
    }
}

// @ 0x10a3b7a0
// regs: ecx, edx
void __fastcall EmitWarning4532OrError3276(char spec, Symbol_t* label, e_token_t tok)
{
    bool managed = g_managed && *(char*)(*g_p8a528 + 8) == 0;
    int arg;
    if (spec == 'S') {
        if (label->m_p8 == 0)
            return;
        arg = 0x53;
        if (managed) {
            error((ErrorNumber)0xccc, 0x53, label, spec);
            return;
        }
    } else {
        if (managed) {
            error((ErrorNumber)0xccc, (int)spec);
            return;
        }
        arg = (int)spec;
    }
    warning(1, 0x214, arg);
}

// @ 0x10a3b810
// regs: label esi
void __fastcall EmitError3009Or3010(Symbol_t* label, bool entering)
{
    e_token_t tok;
    char spec = GetLabelFormatSpecifier(label, tok);
    if (label->m_i24 != 0x47) {
        ErrorNumber n;
        if ((unsigned)label->m_b2c != (unsigned)iStructuredBlockLevel)
            n = (ErrorNumber)(0xbc2 - (entering != 0));
        else
            n = (ErrorNumber)((entering != 0) + 0xbc1);
        if (spec == 'S')
            error(n, 0x53);
        else
            error(n, (int)spec, (int)tok);
    }
}

// @ 0x10a3b8b0
void __fastcall LabelToil(s_tree* t)
{
    Symbol_t* label = t->m_sym;
    label->m_f1 |= 1;
    if (PchMustCreate && !PchFileCreated)
        label->m_f1 |= 0x80;
    label->m_b28 = BlockScope;
    e_token_t tok;
    if (label->m_f3 & 3) {
        if ((int)label->m_b29 < iFinallyBlockLevel + iExceptBlockLevel + iTryBlockLevel && label->m_p8 != 0)
            error((ErrorNumber)0xa91, 0x53, label, (-(int)((Current_function->m_f4 & 1) != 0) & 0xfffffff3) + 0x58);
        if (iFinallyBlockLevel < (int)label->m_b2a && label->m_i24 != 0x47) {
            char spec = GetLabelFormatSpecifier(label, tok);
            EmitWarning4532OrError3276(spec, label, tok);
        }
    }
    label->m_b29 = (unsigned char)(iTryBlockLevel + iExceptBlockLevel + iFinallyBlockLevel);
    label->m_b2a = (unsigned char)iFinallyBlockLevel;
    if ((label->m_f3 & 3) && (label->m_b2c != label->m_b2b || (unsigned)label->m_b2c != (unsigned)iStructuredBlockLevel)) {
        char spec = GetLabelFormatSpecifier(label, tok);
        if (label->m_i24 != 0x47) {
            ErrorNumber n = (unsigned)label->m_b2c == (unsigned)iStructuredBlockLevel ? (ErrorNumber)0xbc2 : (ErrorNumber)0xbc1;
            if (spec == 'S')
                error(n, 0x53, label);
            else
                error(n, (int)spec, label);
        }
    }
    label->m_b2b = (unsigned char)iStructuredBlockLevel;
    label->m_b2c = (unsigned char)iStructuredBlockLevel;
    bool savedWalked = currentTreeWalker.m_walked;
    s_tree* savedTree = currentTreeWalker.m_tree;
    currentTreeWalker.m_tree = t;
    currentTreeWalker.m_walked = false;
    op_toil((OPTYPE)0x29, t);
    currentTreeWalker.m_tree = savedTree;
    currentTreeWalker.m_walked = savedWalked;
}

extern unsigned long g_u8af90v;                      // 0x10a8af90 (bit 0x400: skip label checks)

// @ 0x10a3ba30
// regs: label edi. A goto/branch to `label`: first reference records the block levels, a later one checks them.
void __fastcall VerifyJump(Symbol_t* label)
{
    if (!(label->m_f1 & 1)) {
        unsigned levels = iTryBlockLevel + iExceptBlockLevel + iFinallyBlockLevel;
        if (!(label->m_f3 & 3)) {
            label->m_b29 = (unsigned char)levels;
            label->m_b2a = (unsigned char)iFinallyBlockLevel;
        } else if ((int)levels < (int)label->m_b29) {
            label->m_b29 = (unsigned char)levels;
        } else if ((int)label->m_b2a < iFinallyBlockLevel) {
            label->m_b2a = (unsigned char)iFinallyBlockLevel;
        }
        if (!(label->m_f3 & 3)) {
            label->m_b2c = (unsigned char)iStructuredBlockLevel;
            label->m_b2b = (unsigned char)iStructuredBlockLevel;
        } else if (iStructuredBlockLevel > (int)label->m_b2b) {
            label->m_b2b = (unsigned char)iStructuredBlockLevel;
        }
    } else if (!(g_u8af90v & 0x400)) {
        e_token_t tok;
        char spec = GetLabelFormatSpecifier(label, tok);
        if (label->m_b2d & 1) {
            if (spec != 'S' || label->m_p8 != 0)
                error((ErrorNumber)0xa91, spec == 'S' ? 0x53 : (int)spec);
        }
        if ((unsigned)label->m_b2a != (unsigned)iFinallyBlockLevel)
            EmitWarning4532OrError3276(spec, label, tok);
        if (label->m_b2c != label->m_b2b || (unsigned)label->m_b2c != (unsigned)iStructuredBlockLevel)
            EmitError3009Or3010(label, false);
    }
    if (label->m_f1 & 1)
        label->m_b2d |= 2;
}

// @ 0x10a3bb70
void __fastcall ToilStartFunc(int unused)
{
    ilsExp.flushFile();
    CurFuncExOff = ftell(g_fExp);
    ilsLSym.flushFile();
    CurFuncSyOff = ftell(g_fSym);
    CurFuncNumExNodes = 0;
    op_pragma((PRAGMA_TYPE)0x1f);
    op_pragma((PRAGMA_TYPE)0x20);
    op_pragma((PRAGMA_TYPE)2);
    op_pragma((PRAGMA_TYPE)1);
    op_pragma((PRAGMA_TYPE)0x23);
}

// ---------------------------------------------------------------------------------------------------- templates
typedef stl::STLAlloc_t<MDWorkListItem*, 0> MDAlloc;
typedef stl::STLAlloc_t<Symbol_t*, 3> SymAlloc;
typedef std::vector<MDWorkListItem*, MDAlloc> MDVec;
typedef std::vector<Symbol_t*, SymAlloc> SymVec;
typedef FastMap<Symbol_t*, unsigned int> CallMap;

// Dictionary<unsigned long, unsigned long, ..., DictionaryWithMoveToFront>::ValueAtKey: the key is hashed with
// the numeric (linear congruential) hash; a hit is moved to the front of its bucket.
// @ 0x10a3bbe0
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class D>
bool Dictionary<K, V, B, H, D>::ValueAtKey(K key, V* out)
{
    unsigned int idx = (key * 0x19660d + 0x3c6ef35f) % m_nBuckets;
    B** link = &m_buckets[idx];
    B* b = *link;
    for (;;) {
        if (b == 0)
            return false;
        if (key == b->key)
            break;
        link = &b->next;
        b = b->next;
    }
    *link = b->next;
    b->next = m_buckets[idx];
    m_buckets[idx] = b;
    *out = b->value;
    return b != 0;
}
template bool Dictionary<unsigned long, unsigned long, ULBucket, GenericHash, RefTIDict>::ValueAtKey(unsigned long, unsigned long*);

// @ 0x10a3bc50
// @ 0x10a3bd50
template<class T, class A>
void std::vector<T, A>::push_back(T const& v)
{
    if (_Myfirst != 0 && (unsigned)(_Mylast - _Myfirst) < (unsigned)(_Myend - _Myfirst)) {
        *_Mylast = v;
        _Mylast++;
    } else {
        _Vector_iterator<T, A> where;
        where._Ptr = _Mylast;
        _Insert_n(where, 1, v);
    }
}
template void MDVec::push_back(MDWorkListItem* const&);                // 0x10a3bc50
template void SymVec::push_back(Symbol_t* const&);                     // 0x10a3bd50

// @ 0x10a3bc90
// Starts the vector with room for 16 entries (the formals of a function; they come from lifetime 3)
template<class T, class A>
void std::vector<T, A>::reserve(unsigned int n)
{
    if (_Myfirst == 0 || (unsigned)(_Myend - _Myfirst) < 0x10) {
        T* mem = _Alval.allocate(0x10);
        _Vector_iterator<T, A> b, e;
        b._Ptr = _Myfirst;
        e._Ptr = _Mylast;
        try {
            std::_Uninit_copy(b, e, mem, _Alval, std::_Nonscalar_ptr_iterator_tag(), std::_Range_checked_iterator_tag());
        } catch (...) {
            throw;
        }
        unsigned int count = _Myfirst == 0 ? 0 : (unsigned)(_Mylast - _Myfirst);
        _Myend = mem + 0x10;
        _Mylast = mem + count;
        _Myfirst = mem;
    }
}
template void SymVec::reserve(unsigned int);

// @ 0x10a3bd90
template<class T, class A>
T* std::vector<T, A>::_Ufill(T* p, unsigned int n, T const& v)
{
    for (unsigned int i = n; i != 0; i--)
        *p++ = v;
    return p;
}
template MDWorkListItem** MDVec::_Ufill(MDWorkListItem**, unsigned int, MDWorkListItem* const&);   // 0x10a3bd90
template Symbol_t** SymVec::_Ufill(Symbol_t**, unsigned int, Symbol_t* const&);                     // 0x10a3bd90 (ICF)

// @ 0x10a3bdc0
template<class T, class A>
void __fastcall std::vector<T, A>::_Xlen()
{
    throw std::length_error("vector<T> too long");
}
template void __fastcall MDVec::_Xlen();                             // 0x10a3bdc0
template void __fastcall SymVec::_Xlen();                            // 0x10a3bdc0 (ICF)

// @ 0x10a3be10
// @ 0x10a3c050
template<class T, class A>
void std::vector<T, A>::_Insert_n(_Vector_iterator<T, A> where, unsigned int count, T const& val)
{
    T tmp = val;
    unsigned int cap = capacity();
    if (0x3fffffff - size() < count) {
        _Xlen();
    } else if (cap < size() + count) {
        cap = (0x3fffffff - cap / 2 < cap) ? 0 : cap + cap / 2;
        if (cap < size() + count)
            cap = size() + count;
        T* newvec = _Alval.allocate(cap);
        T* p;
        try {
            p = _Umove(_Myfirst, where._Ptr, newvec);
            p = _Ufill(p, count, tmp);
            _Umove(where._Ptr, _Mylast, p);
        } catch (...) {
            throw;
        }
        unsigned int sz = size();
        _Myend = newvec + cap;
        _Mylast = newvec + sz + count;
        _Myfirst = newvec;
    } else if ((unsigned)(_Mylast - where._Ptr) < count) {
        _Umove(where._Ptr, _Mylast, where._Ptr + count);
        _Ufill(_Mylast, count - (unsigned)(_Mylast - where._Ptr), tmp);
        _Mylast += count;
        for (T* q = where._Ptr; q != _Mylast - count; q++)
            *q = tmp;
    } else {
        T* oldend = _Mylast;
        _Mylast = _Umove(oldend - count, oldend, _Mylast);
        int n = (int)(oldend - count - where._Ptr);
        if (n > 0)
            memmove_s(oldend - n, n * sizeof(T), where._Ptr, n * sizeof(T));
        for (T* q = where._Ptr; q != where._Ptr + count; q++)
            *q = tmp;
    }
}
template void MDVec::_Insert_n(std::_Vector_iterator<MDWorkListItem*, MDAlloc>, unsigned int, MDWorkListItem* const&);   // 0x10a3be10
template void SymVec::_Insert_n(std::_Vector_iterator<Symbol_t*, SymAlloc>, unsigned int, Symbol_t* const&);            // 0x10a3c050

// @ 0x10a3c290
// @ 0x10a3c290 (ICF alias: the other dictionary type)
// A table of 127 buckets from heap `life` (every caller passes life 0). The bucket array is left unzeroed.
template<class D, int N, int G>
D* __fastcall dict_new(lifetime_e life)
{
    D* d = (D*)HeapManager::ActiveHeaps[life].AllocEven(0xc);
    if (d != 0) {
        d->m_life = life;
        d->m_nBuckets = N;
        d->m_buckets = (typename D::Bucket**)HeapManager::ActiveHeaps[life].AllocEven(N * 4 + 4);
    }
    return d;
}
template SymIdDict* __fastcall dict_new<SymIdDict, 127, 128>(lifetime_e);
template RefTIDict* __fastcall dict_new<RefTIDict, 127, 128>(lifetime_e);

// @ 0x10a3c2e0
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
B* DictionaryWithMoveToFront<K, V, B, H>::FindBucket(K key, bool create)
{
    unsigned int idx = (key * 0x19660d + 0x3c6ef35f) % this->m_nBuckets;
    B** head = &this->m_buckets[idx];
    B* prev = (B*)head;
    B* b = *head;
    while (b != 0) {
        if (key == b->key) {
            prev->next = b->next;
            b->next = this->m_buckets[idx];
            this->m_buckets[idx] = b;
            return b;
        }
        prev = b;
        b = b->next;
    }
    if (create) {
        b = (B*)HeapManager::ActiveHeaps[this->m_life].AllocEven(0xc);
        if (b != 0) {
            b->key = key;
            b->next = this->m_buckets[idx];
            this->m_buckets[idx] = b;
            return b;
        }
    }
    return 0;
}
template ULBucket* RefTIDict::FindBucket(unsigned long, bool);

// @ 0x10a3c390
// Splays the leftmost node to the root and returns it.
template<class K, class V>
typename FastMap<K, V>::Tree* FastMap<K, V>::first() const
{
    Tree* t = m_root;
    Tree* link[2] = { 0, 0 };                        // header: [0] collects the right side, [1] the left
    if (t == 0)
        return 0;
    Tree** r = (Tree**)link;
    Tree* cur = t;
    while (cur->left != 0) {
        Tree* l = cur->left;                         // rotate right
        cur->left = l->right;
        l->right = cur;
        cur = l;
        if (cur->left == 0)
            break;
        *r = cur;                                    // link right
        r = &cur->left;
        cur = cur->left;
    }
    Tree* leftTree = cur->left;
    *r = cur->right;
    cur->left = leftTree;
    cur->right = link[1];
    m_root = cur;
    return cur;
}
template FastMap<Symbol_t*, unsigned int>::Tree* FastMap<Symbol_t*, unsigned int>::first() const;

// @ 0x10a3c3f0
template<class T, class A>
template<class It>
T* std::vector<T, A>::_Umove(It a, It b, T* dest)
{
    int n = (int)(b - a);
    if (n != 0)
        memmove_s(dest, n * sizeof(T), a, n * sizeof(T));
    return dest + n;
}
template MDWorkListItem** MDVec::_Umove<MDWorkListItem**>(MDWorkListItem**, MDWorkListItem**, MDWorkListItem**);
template Symbol_t** SymVec::_Umove<Symbol_t**>(Symbol_t**, Symbol_t**, Symbol_t**);

// @ 0x10a3c420
template<class K, class V>
bool FastMap<K, V>::insert(K const& k, V const& v)
{
    Tree* t = (Tree*)HeapManager::ActiveHeaps[m_life].AllocEven(0x10);
    if (t != 0) {
        t->left = 0;
        t->right = 0;
        t->key = k;
        t->value = v;
    }
    if (insert(t))
        return true;
    m_root->value = v;                               // key already present: overwrite its value
    return false;
}
template bool FastMap<Symbol_t*, unsigned int>::insert(Symbol_t* const&, unsigned int const&);

// @ 0x10a3c490
// Top-down splay of `k` to the root; true when found.
template<class K, class V>
bool FastMap<K, V>::splay(K const& k) const
{
    Tree* t = m_root;
    Tree hdr;
    hdr.left = hdr.right = 0;
    Tree* l = &hdr;
    Tree* r = &hdr;
    if (t == 0)
        return false;
    bool found = false;
    for (;;) {
        if ((unsigned)k < (unsigned)t->key) {
            Tree* c = t->left;
            if (c == 0)
                break;
            if ((unsigned)k < (unsigned)c->key) {
                t->left = c->right;
                c->right = t;
                t = c;
                if (t->left == 0)
                    break;
            }
            r->left = t;
            r = t;
            t = t->left;
        } else if ((unsigned)k > (unsigned)t->key) {
            Tree* c = t->right;
            if (c == 0)
                break;
            if ((unsigned)c->key < (unsigned)k) {
                t->right = c->left;
                c->left = t;
                t = c;
                if (t->right == 0)
                    break;
            }
            l->right = t;
            l = t;
            t = t->right;
        } else {
            found = true;
            break;
        }
    }
    l->right = t->left;
    r->left = t->right;
    t->left = hdr.right;
    t->right = hdr.left;
    m_root = t;
    return found;
}
template bool FastMap<Symbol_t*, unsigned int>::splay(Symbol_t* const&) const;

// @ 0x10a3c550
template<class K, class V>
bool FastMap<K, V>::insert(Tree* t)
{
    if (m_root != 0) {
        if (splay(t->key))
            return false;
        Tree* root = m_root;
        if ((unsigned)t->key < (unsigned)root->key) {
            t->left = root->left;
            t->right = m_root;
            m_root->left = 0;
            m_root = t;
            return true;
        }
        if ((unsigned)root->key < (unsigned)t->key) {
            t->right = root->right;
            t->left = m_root;
            m_root->right = 0;
        }
    }
    m_root = t;
    return true;
}
template bool FastMap<Symbol_t*, unsigned int>::insert(FastMap<Symbol_t*, unsigned int>::Tree*);

// @ 0x10a3c5b0
template<class It, class T, class A>
T* __fastcall std::_Uninit_copy(It first, It last, T* dest, A& al, _Nonscalar_ptr_iterator_tag, _Range_checked_iterator_tag)
{
    for (T* p = first._Ptr; p != last._Ptr; p++) {
        if (dest != 0)
            *dest = *p;
        dest++;
    }
    return dest;
}
template Symbol_t** __fastcall std::_Uninit_copy<std::_Vector_iterator<Symbol_t*, SymAlloc>, Symbol_t*, SymAlloc>(
    std::_Vector_iterator<Symbol_t*, SymAlloc>, std::_Vector_iterator<Symbol_t*, SymAlloc>, Symbol_t**, SymAlloc&,
    std::_Nonscalar_ptr_iterator_tag, std::_Range_checked_iterator_tag);

// @ 0x10a3c630
// The key a symbol is known by in the IL files. Referencing a symbol counts a use of it; a reference to a
// non-inline function from a comdat context turns off auto-inlining.
// regs: symbol eax
unsigned long __fastcall SymRefKey(Symbol_t* sym)
{
    sym->IncrementRefCount();
    Symbol_t* base = sym;
    if (sym->m_f3 & 0x40) {
        if ((sym->m_kind & 0x1f) == 10 && !(sym->m_f3 & 0x10)) {
            base = SymAliasValue(sym);
        } else {
            base = 0;
        }
    }
    Symbol_t* ext;
    if (((base->m_flags >> 0x16) & 1) && (ext = ExtDictValueAtKey((unsigned long)sym), (ext->m_key & 0xffffff) == 5) &&
        Current_function != 0 && !(Current_function->m_flags & 0x100)) {
        ExplicitComdat = true;
        AutoInline = false;
    }
    return base->m_key & 0xffffff;
}

// @ 0x10a3c6b0
bool Type_t::isP2MultiByteMinusArray() const
{
    return (m_f & 0x400) && (!(((Symbol_t*)m_base)->m_s2e & 0x1000) || !isPackTag(((Symbol_t*)m_base)->m_p8));
}

// @ 0x10a3c700
CorSigEncode::CorSigEncode(Kind_t kind)
{
    m_base = m_cur = (unsigned char*)HeapManager::ActiveHeaps[3].AllocEven(0x80);
    m_u08 = 0;
    m_cap = 0x80;
    m_u10 = 0;
    m_kind = kind;
    m_u18 = 0;
    m_u1c = 0;
    m_f20 = true;
    m_f21 = false;
    m_f22 = true;
}

// @ 0x10a3c770
void ILSink::fwrite(unsigned char* p, long n)
{
    if (room(n + 1))
        ;
    if (m_ok) {
        memcpy(m_cur, p, n);
        m_cur += n;
    }
}

// @ 0x10a3c7c0
unsigned short Symbol_t::GetVisibilityClass(SSR_TYPE ssr)
{
    unsigned long f = m_flags;
    if (!((f >> 16) & 1) || ssr == 7) {
        if (((f >> 17) & 1) && ssr != 7)
            return 8;
        if (f & 0x40)
            return (unsigned char)((~m_f4 & 8 | 4) >> 2);
        int link = (int)(f << 29) >> 29;
        if (link == -4 || link == -3 || link == 3)
            return 4;
        if (m_f4 & 8)
            return 1;
        if (link != 1) {
            Type_t const* t = m_type;
            if (ssr == 2) {
                t = (t->m_f & 0x100) ? t : 0;
                if (t->m_u0c == 0)
                    return 2;
            }
            return m_type->m_tag->get_align() != 0 ? 1 : 3;
        }
    } else if (m_f1 & 1) {
        return (m_f4 & 8) ? 7 : 9;
    }
    return 2;
}

// @ 0x10a3c870
// The kind of base the symbol has: 1 plain, 2 pointer-like, 3 label or function, 4 constant data
unsigned short Symbol_t::GetBaseType()
{
    if ((m_kind & 0x1f) == 0xb || (m_kind & 0x1f) == 0xc)
        return 3;
    unsigned long f = m_flags;
    int link = (int)(f << 29) >> 29;
    if (link < 1 || link > 3)
        return 1;
    Type_t const* t = m_type;
    if (t->isConst()) {
        if (((f >> 22) & 1) && (this->SegmentInfo()->m_kind & 0x1f) == 0xe && (this->SegmentInfo()->m_key & 0xffffff) == 3)
            goto after;
        if (!g_managed)
            return 4;
        if ((t->m_f & 0x10f) != 0x106) {
            if ((t->m_f & 0x10f) != 0x103)
                return 4;
            t = t->getFirstNonArrayType();
            if ((t->m_f & 0x10f) != 0x106)
                return 4;
        }
    }
after:
    if (!(m_f4 & 0x10) || !(m_flags & 0x40) || !g_b30f)
        return 2;
    if (((m_flags >> 22) & 1) && (this->SegmentInfo()->m_kind & 0x1f) == 0xe && (this->SegmentInfo()->m_key & 0xffffff) != 3)
        return 2;
    return 4;
}

// @ 0x10a3c980
bool Symbol_t::IsTypeTokSymbol() const
{
    return (m_kind & 0x1f) == 10 && (m_b26 & 4);
}

// @ 0x10a3c9a0
bool Symbol_t::IsSigTokSymbol() const
{
    return (m_kind & 0x1f) == 10 && (m_b26 & 2);
}

// @ 0x10a3c9c0
void ILSink::shwrite(short v)
{
    if (room(4)) {
        if (((unsigned short)v & 0xff80) == 0) {
            *m_cur++ = (unsigned char)v;
        } else {
            *m_cur++ = 0x80;
            *(unsigned short*)m_cur = (unsigned short)v;
            m_cur += 2;
        }
    }
}

// @ 0x10a3ca20
void ILSink::szwrite(char const* s)
{
    long n = (long)strlen(s) + 1;
    if (room(n + 1))
        ;
    if (m_ok) {
        memcpy(m_cur, s, n);
        m_cur += n;
    }
}

// @ 0x10a3ca80
void __fastcall CVAssignType(Type_t const* t)
{
    if (Out_funcdef)
        return;
    TiForType(t);
    while (t->m_f & 0x100)
        t = t->m_base;
    if (((t->m_f & 0x400) || (t->m_f & 0x200)) && t->m_tag != 0) {
        Symbol_t* tag = t->m_tag;
        if ((tag->m_kind & 0x1f) == 4 && tag->m_p28 == 0)
            CVAssignTagTi(tag);
    }
}

// @ 0x10a3cae0
// regs: type edi. Pushes the type on a list while it is being assigned.
void __fastcall CVAssignTypeForSym(Symbol_t* sym)
{
    if (g_cvList == 0)
        g_cvList = (CVNode**)HeapManager::ActiveHeaps[2].AllocEven(4);
    CVNode** head = g_cvList;
    CVNode* n = (CVNode*)HeapManager::ActiveHeaps[3].AllocEven(8);
    n->type = sym->m_type;
    n->next = *head;
    *head = n;
    CVAssignType(n->next ? (Type_t const*)n->next : 0);
    if (*g_cvList != 0)
        *g_cvList = (*g_cvList)->next;
}

// @ 0x10a3cb30
bool Type_t::isPack() const
{
    return isPackTag(m_tag->m_p8);
}

// @ 0x10a3cb60
bool Type_t::isPtr64() const
{
    if ((m_f & 0x10f) == 0x103)
        return (m_base->getFirstNonArrayType()->m_f2 >> 9) & 1;
    return (m_f2 >> 9) & 1;
}
