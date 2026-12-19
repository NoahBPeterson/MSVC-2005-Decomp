// symbols.obj (c1.dll 0x10a32940-0x10a363ef, 61 functions): the symbol table's declaration side.
// Declarator_t's checks and entry points (DeclareSymbol, CheckEntry, Redefined ...), segment symbols (NewSegment,
// AllocSegment ...), block scopes (InternalEnterBlock/LeaveBlock), the sclass <-> declarator flag conversions on
// Symbol_t, and a few Type_t helpers. First draft: see src/c1/symbols.md.
#include "c1.h"

#define C1_FILE "symbols.c"

/* local declarations: to merge into the shared headers */

#define E(n) ((ErrorNumber)(n))
#define W(n) ((WarningNumber)(n))
#define FATAL(n) ((FatalNumber)(n))

enum WarningNumber { };
enum MessageNumber { };
enum INIT_TYPE { };
enum OPTYPE { };
enum warn_t { };
enum sk_t { SK_REFD_FROM_FUNCTION = 7, SK_REFD_FROM_GLOBAL = 10 };
enum GlobalObjectLifetimeKind_t { GOLK_0 = 0, GOLK_1 = 1 };

bool __cdecl warning(int level, WarningNumber, ...);                                      // 0x10a50aa0
void __cdecl message_continuation(MessageNumber, ...);                                    // 0x10a50e40

class Symbol_t;
class Type_t;
class Declarator_t;
class CAttributeInfo;
class DLSymbolList_t;
struct s_tree;
struct Id_t;
struct s_flist;

// symbol kinds (Symbol_t::kind, low 5 bits of byte 0) seen in this module (names ours)
enum {
    SYMK_TAG = 4,           // tags/typedef-likes: the early out in DeclareSymbol
    SYMK_FUNC6 = 6,         // the three function kinds
    SYMK_FUNC7 = 7,
    SYMK_FUNC8 = 8,
    SYMK_PCH9 = 9,          // PchS's predefined symbols
    SYMK_OBJECT = 10,       // variables (static/extern/auto)
    SYMK_SEGMENT = 14,
    SYMK_FORMAL = 12
};
#define IS_FNKIND(k) ((k) == SYMK_FUNC6 || (k) == SYMK_FUNC7 || (k) == SYMK_FUNC8)

// sclass flags (Symbol_t::m_sclass at +0x20 == class_t::flags at +0, declarator form)
#define SC_STORAGE_MASK 7u          // bits 0-2, signed: 1 static?, 2, 3 extern?, -1 ... (see use)
#define SC_SIGNED3(f) (((int)(f) << 29) >> 29)
#define SC_THREAD       0x8000u     // __declspec(thread)
#define SC_BIT16        0x10000u
#define SC_BIT17        0x20000u
#define SC_ALLOCATE     0x400000u   // __declspec(allocate) / has segment info
#define SC_USERSEG      0x800000u   // segment assigned by the user (#pragma ...seg)

struct s_sclass { unsigned long m_flags; };

struct class_t {                    // 0x18 bytes: Declarator_t at +0x14 holds one; GetFullSclassFromNonTag fills one
    unsigned long flags;            // +0x00 sclass flags
    Symbol_t* seg;                  // +0x04 segment symbol (__declspec(allocate))
    unsigned short align;           // +0x08
    unsigned long attr;             // +0x0c Id_t* of the deprecated text (as an integer)
    unsigned char b10;              // +0x10 bit1 naked?, bit2 ...
    unsigned char b11;              // +0x11 bit0 deprecated, bit1 noalias, bit2 restrict, bit6 ...
    unsigned long flags2;           // +0x14
};
C1_SIZE(class_t, 0x18);

struct Id_t {                       // interned identifier
    int m_x0;
    char* m_name;                   // +0x04
    unsigned long m_flags;          // +0x08 bit 22: already has a segment (NewSegment's AllocSegment test)
};

struct s_flist {                    // formal parameter list of a function type
    int m_count;                    // +0x00
    int m_x4;
    Type_t const* m_formal[1];      // +0x08
};

class Type_t {                      // 0x14 bytes; hash_type interns a copy
public:
    unsigned short m_flags;         // +0x00 0x100 derived; &0x10f kind: 0x101 function, 0x102, 0x103 array, 0x105, 0x106
    unsigned short m_bits;          // +0x02 qualifiers: 0x18, 0x1f, 0x7e0, 0x8000...
    Type_t const* m_sub;            // +0x04 pointed-to / element / return type
    void* m_info;                   // +0x08 s_flist* for functions, size for arrays, tag for classes
    unsigned long m_x0c;
    unsigned long m_x10;

    Type_t const* getFirstNonArrayType() const;                                // 0x10a05e40
    bool isConst() const;                                                      // 0x10a264e0
    bool isConstExtendedIntegral() const;                                      // 0x10a30ca0
    unsigned long getSizeofAllocation() const;                                 // 0x10a31ac0
    bool isInfoEquivalent(Type_t const*) const;                                // 0x10a36130
    Type_t const* updateFormalList(s_flist*) const;                            // 0x10a362d0
    Type_t const* addBits(unsigned short) const;                               // 0x10a36390
};
C1_SIZE(Type_t, 0x14);

struct IdLink_t {                   // the +8 / +0xc pair of a symbol: id and the next link of the segment list
    Id_t* m_id;
    IdLink_t* m_next;
};

class WorkListSymbol {              // vtable 0x10a7e49c; AddToWorkList is defined elsewhere
public:
    WorkListSymbol(Symbol_t* s) : m_sym(s) {}
    virtual void AddToWorkList();
    Symbol_t* m_sym;
};
struct RefNode_t {
    WorkListSymbol* m_item;
    RefNode_t* m_next;
};

struct SymbolAllocator_t : public SAClass<SymbolAllocator_t, 1> {   // 0x0c bytes
    int m_a;
    int m_b;
    int m_c;
};

class Symbol_t {                    // sizes by kind: sizeSymAlloc[kind]
    LTCG_ROOTS;
public:
    unsigned char m_kind;           // +0x00 kind in bits 0-4; 0x20 on a worklist; 0x40 deprecated
    unsigned char m_f1;             // +0x01 bit0 defined; bit1; bit6 0x40 constant-initialised; bit7 0x80 PCH
    unsigned char m_f2;             // +0x02 bit0 error; bit1 local; bit2 has alignment
    unsigned char m_f3;             // +0x03 bits0-1 refcount; bit3; bit4 0x10; bit6 0x40 has local static alias
    unsigned char m_b4;             // +0x04
    unsigned char m_x5[3];
    Id_t* m_id;                     // +0x08
    IdLink_t* m_next;               // +0x0c (segment list link: &m_id of the next symbol)
    unsigned long m_dword10;
    unsigned long m_dword14;        // position (message_continuation 0x18a7)
    Type_t const* m_type;           // +0x18
    unsigned long m_key;            // +0x1c low 24 bits: the symbol's key
    unsigned long m_sclass;         // +0x20
    union {                         // +0x24
        unsigned short m_lexIndex;
        Id_t* m_group;              // segment symbols
        unsigned long m_dword24;
    };
    union {                         // +0x28
        unsigned char m_segClass;
        void* m_p28;                // functions: +0x10 holds the referenced-symbol list head
    };
    union {                         // +0x2c
        struct { unsigned char m_b2c, m_b2d, m_b2e, m_b2f; };   // functions: 0x2c bit1/0x40, 0x2d noalias/restrict...
        void* m_p2c;                // segments: the __seg__ variable; others: referenced-symbol list head
    };
    union {                         // +0x30
        Id_t* m_p30;
        SymbolAllocator_t* m_alloc;
    };

    void Init(Symbol_t const* src);                                            // stand-in for the inlined ctor 0x10a33790
    void Copy(Symbol_t const*, lifetime_e);                                    // 0x10a351d0
    void IncrementRefCount();                                                  // 0x10a352d0
    class_t GetFullSclassFromNonTag() const;                                   // 0x10a35500
    void AttachStorageClassToNonTag(class_t const&);                           // 0x10a35730
    unsigned char GetBlockScopeLevel() const;                                  // 0x10a35dc0
    void pushRefdSym(Symbol_t*, sk_t);                                         // 0x10a36040
    void CopyCommon(Symbol_t const*, unsigned int);                            // 0x10a360a0
    void IsNoalias(bool);                                                      // 0x10a362a0
    void IsRestrict(bool);                                                     // 0x10a362b0
    void SegmentInfo(Symbol_t*);                                               // 0x10a36370
    Symbol_t* SegmentInfo() const;                                             // 0x10a06060
    unsigned short get_align() const;                                          // 0x10a251c0
    void put_align(unsigned short);                                            // 0x10a05ec0
    void put_isDefined(bool);                                                  // 0x10a252d0
    int GetIntrinsicFlags() const;                                             // 0x10a29450
    void TextForDeprecated(Id_t*);                                             // 0x10a05ff0
    bool IsTypedef() const;                                                    // 0x10a05fc0
    bool IsProcedure() const;                                                  // 0x10a28350
    bool IsAnyFunction() const;                                                // 0x10a28370
    CAttributeInfo* GetCAttributes() const;                                    // 0x10a2aea0
private:
    template<int N> bool IsPerProcessOrAppDomain(bool) const;                  // <0>: 0x10a30d20, <1>: 0x10a35fe0
};
template<> bool Symbol_t::IsPerProcessOrAppDomain<0>(bool) const;
template<> bool Symbol_t::IsPerProcessOrAppDomain<1>(bool) const;

// ---- dictionaries (dict.obj's templates are not drafted: only what symbols.obj instantiates)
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
    B* FindBucket(K, bool);                          // elsewhere
};

template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class ExtensibleDictionaryNoMoveToFront {            // power-of-two bucket count, Grow()s after a 12-long chain
public:
    lifetime_e m_life;                               // +0x00
    unsigned int m_nBuckets;                         // +0x04
    B** m_buckets;                                   // +0x08
    B* FindBucket(K key, bool fCreate);
    void Grow();                                     // Dictionary<...>::Grow, 0x10a30ba0
};

template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
class Dictionary : public Impl {
public:
    V ValueAtKey(K key);
    bool ValueAtKey(K key, V* pv);                   // elsewhere (0x10a30b30)
};

template<class D, int N1, int N2> D* __fastcall dict_new(lifetime_e);

typedef DictionaryBucket<Symbol_t*, Symbol_t*, &BucketEq<Symbol_t*>, &GenericHash> AliasBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, Symbol_t*, AliasBucket_t, &GenericHash> LocalStaticAliasDict_t;
typedef Dictionary<Symbol_t*, Symbol_t*, AliasBucket_t, &GenericHash, LocalStaticAliasDict_t> LocalStaticAliasDictV_t;

typedef DictionaryBucket<unsigned long, Symbol_t*, &BucketEq<unsigned long>, &GenericHash> SegInfoBucket_t;
typedef ExtensibleDictionaryNoMoveToFront<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash> SegInfoImpl_t;
typedef Dictionary<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash, SegInfoImpl_t> SegInfoDict_t;

typedef DictionaryBucket<Symbol_t*, GlobalObjectLifetimeKind_t, &BucketEq<Symbol_t*>, &GenericHash> GolkBucket_t;
typedef ExtensibleDictionaryNoMoveToFront<Symbol_t*, GlobalObjectLifetimeKind_t, GolkBucket_t, &GenericHash> GolkImpl_t;
typedef Dictionary<Symbol_t*, GlobalObjectLifetimeKind_t, GolkBucket_t, &GenericHash, GolkImpl_t> GolkDict_t;

// ValueAtKey/FindBucket over the pointer-keyed buckets: the hash is key * 0x19660d + 0x3c6ef35f (a linear
// congruential step), reduced mod nBuckets (plain) or masked (extensible).
#define DICT_HASH(key) ((unsigned int)(key) * 0x19660du + 0x3c6ef35fu)

// a one-entry-per-key map of integers (the declspec text / alignment side tables), same bucket shape
struct SimpleNode_t { SimpleNode_t* m_next; void* m_key; unsigned long m_value; };
struct SimpleDict_t { lifetime_e m_life; unsigned int m_nBuckets; SimpleNode_t** m_buckets; };

// ---- scope tables and the manager
struct SymTable_t {                                  // one scope's table; vtable slots by byte offset
    struct FoundSymbol_t { Symbol_t* m_sym; };
    virtual void v0() = 0;                           // +0x00
    virtual void Add(Symbol_t*) = 0;                 // +0x04
    virtual FoundSymbol_t* Find(Id_t*) = 0;          // +0x08
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void v6() = 0;
    virtual void DumpPchInfo() = 0;                  // +0x1c
    SymTable_t* m_prev;                              // +0x04 (the vptr is at +0)
    unsigned long m_x8;
    unsigned char m_level;                           // +0x0c BlockScope this table belongs to
    unsigned char m_x0d[0x0f];
    unsigned short m_lexIndex;                       // +0x1c
};

class SymbolTableManager_t {
public:
    SymTable_t* m_global;                            // +0x00
    SymTable_t* m_current;                           // +0x04
    unsigned char m_x08[0x20c];
    IdLink_t* m_segList;                             // +0x214 segment symbols (linked through Symbol_t +8/+0xc)

    void AddLocalScope();                                                     // 0x10a56ac0
    SymTable_t::FoundSymbol_t* InSpecialScope(Declarator_t*) const;           // 0x10a56c40
    SymTable_t::FoundSymbol_t* GetSymbol(Id_t*) const;                        // 0x10a56e20
    Symbol_t* GetSegment(Id_t*) const;                                        // 0x10a56f90
    void UnlinkTable();                                                       // 0x10a570c0
    void AddTableToDeadSymTables(SymTable_t*);                                // 0x10a57110
};
typedef SymTable_t::FoundSymbol_t FoundSymbol_t;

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

class CurrentTreeWalker {
public:
    s_tree* m_tree;                                  // +0x00
    void* m_fn;                                      // +0x04
    bool m_done;                                     // +0x08
};

struct declspec_t {                                  // the parsed decl-specifiers
    unsigned long m_flags;                           // +0x00 (class_t.flags shape)
    unsigned char m_x4[0x14];
    void* m_type;                                    // +0x18
    unsigned char m_x1c[8];
    unsigned short m_align;                          // +0x24
    unsigned char m_x26[0x16];
    unsigned char m_b3c;                             // +0x3c bit 3: function
};

class Declarator_t {                                 // 0x40 bytes
    LTCG_ROOTS;
public:
    Id_t* m_id;                                      // +0x00
    Symbol_t* m_sym;                                 // +0x04
    CAttributeInfo* m_cattr;                         // +0x08
    declspec_t* m_ds;                                // +0x0c
    Type_t const* m_type;                            // +0x10
    class_t m_class;                                 // +0x14 flags, +0x18 seg, +0x1c align, +0x20 attr, +0x24 b10, +0x25 b11, +0x28 flags2
    int m_kind;                                      // +0x30 declarator kind (3 = data, 7/8 function, 0xd ...)
    unsigned long m_x34;
    unsigned char m_b38;                             // +0x38 bit2 definition; bit3 function; bit5; bit6 0x40 error
    unsigned char m_b39;                             // +0x39 bit2; bit3; bit4
    unsigned char m_x3a;
    unsigned char m_b3b;                             // +0x3b bit5
    unsigned char m_b3c;                             // +0x3c bit7: already declared

    Symbol_t* MakeErrorSymbol() const;                                         // 0x10a255f0
    Symbol_t* MakeSymbol(lifetime_e) const;                                    // 0x10a2a530
    void TypeSymbol();                                                         // 0x10a30f50
    void TransformSymbolToFunction();                                          // 0x10a27dd0
    void UpdateAlignmentOnSymbol();                                            // 0x10a261a0
    Symbol_t* DeclareSymbol(declspec_t*);                                      // 0x10a32db0
    void AttachCAttributes();                                                  // 0x10a32fe0
    Symbol_t* AttributeSymbol(declspec_t*);                                    // 0x10a33060
    Symbol_t* CheckAndEnterSymbol();                                           // 0x10a331b0
    Symbol_t* CheckEntryAgainstSymbol(Symbol_t*);                              // 0x10a335b0
    Symbol_t* CheckEntry(Symbol_t*);                                           // 0x10a339b0
    bool Redefined(Symbol_t*);                                                 // 0x10a33c30
    bool CheckStorageClass(Symbol_t*);                                         // 0x10a33f00
    ErrorNumber IsTypeRedefined(Symbol_t*);                                    // 0x10a34520
private:
    void CheckValidUseOfNakedAttribute();                                      // 0x10a32b80
    void CheckThreadData();                                                    // 0x10a32c40
    void CheckDeclSpecAllocate();                                              // 0x10a32cf0
    void CheckValidUseOfSelectAnyAttribute();                                  // 0x10a32d40
    void AllocateSymbol();                                                     // 0x10a333f0
    void SaveParameterNames(Symbol_t*) const;                                  // 0x10a2a370
};

struct SegState_t {                                  // what DAT_10a8a52c.. point at: the open segment's state
    void* m_x0;
    void* m_x4;
    Symbol_t* m_seg;                                 // +0x08 segment symbol of the current #pragma ..._seg, or 0
};

struct DiagnosticState_t {                           // message.obj's anonymous-namespace class
    void BeginDiagnostic(Position);                                            // 0x10a50fd0
    void EndDiagnostic();                                                      // 0x10a51030
};

struct WarningTable_t {
    unsigned char* m_levels;                         // +0x00 (two 4-bit levels per byte, from +8)
    void PushState();                                                          // 0x10a14b00
    void PopState();                                                           // 0x10a0e0d0
    void SetWarnLevel(WarningNumber, warn_t);                                  // 0x10a14b80
};

struct PositionMapItem_t { unsigned long m_a; unsigned long m_b; };
struct PositionMap_t {
    unsigned char m_x0[0xc];
    PositionMapItem_t m_last;                        // +0x0c the last item found (0x10a8b2c4)
    PositionMapItem_t const* findPosition(unsigned long) const;               // 0x10a0e9d0
};

class WorkList_t {
public:
    static bool __fastcall MightAddToWorkList(Symbol_t*);                      // 0x10a1c660
    static bool __fastcall MightAddToWorkList_helper(Symbol_t*);               // 0x10a575d0
    static void __fastcall AddToWorkList(Symbol_t*);                           // 0x10a1c5e0
    static bool m_createWorklistEnabled_PCH;                                   // 0x10a9c8ee
    static bool m_usingWorkList;                                               // 0x10a9c8ef
};

struct PchS_s {                                      // predefined PCH symbols (other fields unused here)
    Symbol_t* m_sym0;                                // +0x00 key 1
    Symbol_t* m_sym1;                                // +0x04 key 10
    unsigned char m_rest[0xf0];
};

// data of other modules
extern unsigned char Lex_level;                      // 0x10aa54e1
extern unsigned char BlockScope;                     // 0x10aa54e2
extern bool Out_funcdef;                             // 0x10ab1de3
extern char* SourceBrowserExt;                       // 0x10ab5eb0 neighbour: ?SourceBrowserExt@@3PADA
extern char* SourceBrowserNam;
extern int Nerrors;
extern int Dump_tables;
extern Symbol_t* Current_var_being_defined;
extern Symbol_t* Current_function;
extern Symbol_t* Base_symbol;
extern unsigned short LexicalIndex;
extern int UnEvaluatedExpressionDepth;
extern int StunDepth;
extern SBR* pSbr;
extern bool PchFileCreated;
extern bool PchMustCreate;
extern bool PchReuseCVTypes;
extern PchS_s PchS;
extern unsigned int sizeSymAlloc[];                  // 0x10a8a3f0 indexed by symbol kind
extern LocalStaticAliasDict_t* LocalStaticAliases;
extern CurrentTreeWalker currentTreeWalker;

// unnamed data (the PDB has no names for these): ours
extern SymbolTableManager_t* g_symtab;               // 0x10a8a5e0
extern SegState_t** g_segData;                       // 0x10a8a52c segments by role: key 2
extern SegState_t** g_segCode;                       // 0x10a8a530 key 5
extern SegState_t** g_segBss;                        // 0x10a8a534
extern SegState_t** g_segConst;                      // 0x10a8a538
extern unsigned long g_nextKey;                      // 0x10a8af64
extern unsigned long g_cmdFlags1;                    // 0x10a8af8c bit 0x4000: inside a function body
extern unsigned long g_cmdFlags2;                    // 0x10a8af94 bit 0x100: C extensions; 0x800
extern unsigned long g_cmdFlags3;                    // 0x10a8af90 bit 31: no deprecation reports
extern bool g_fStrictAnsi;                           // 0x10a8b2ec
extern bool g_fThreadDefault;                        // 0x10a8b320
extern bool g_fClr;                                  // 0x10a8b323
extern bool g_fClrAppDomain;                         // 0x10a8b327
extern bool g_fSegVar;                               // 0x10a8b2fc
extern bool g_fNoPchInfo;                            // 0x10a8b33b
extern bool g_fTemplateWork;                         // 0x10a8bc98
extern int g_lastDeprecatedPos;                      // 0x10a8ca38
extern PositionMap_t g_positionMap;                  // 0x10a8b2b8
extern Type_t const* g_typeSegment;                  // 0x10a8a59c
extern Type_t const* g_typePch;                      // 0x10a8a5bc
extern Type_t const* g_typeVoidFormal;               // 0x10a8a5c0
extern Type_t const* g_typeInt;                      // 0x10a8a584
extern s_flist* g_emptyFlist;                        // 0x10a8a64c
extern Symbol_t* g_symSameSeg;                       // 0x10a8a560
extern Symbol_t* g_symSpecialFn;                     // 0x10a8ad5c
extern Id_t* g_idPch1;                               // 0x10a8aebc
extern Id_t* g_idVoidFormal;                         // 0x10a8ae60
extern s_dict_t* g_localsToGlobals;                  // 0x10a8a644
extern s_dict_t* g_alignDict;                        // 0x10a8ad58
extern SimpleDict_t* g_attrDict;                     // 0x10a8ad40
extern SegInfoDict_t* g_segInfoDict;                 // 0x10a8ad3c
extern GolkDict_t* g_golkDict;                       // 0x10a8ad64
extern WarningTable_t* g_warningTable;               // 0x10a8ad48
extern unsigned short* g_cvRecord;                   // 0x10aa45f4
extern unsigned long g_cvA, g_cvB, g_cvC;            // 0x10a8af78, 0x10a8af7c, 0x10a8af74
extern unsigned char sizeof_bt[];                    // base type sizes
extern unsigned char g_kindCompat[][14];             // 0x10a77728 symbol kind x declarator kind
extern unsigned short g_kindError[];                 // 0x10a778a4 error number by symbol kind
extern DiagnosticState_t g_diag;

// other modules' functions
char* __fastcall GetDeclspecName(int key);                                              // 0x10a0af40
unsigned long __fastcall new_key();                                                     // 0x10a05f50
Id_t* __fastcall GetIdForString(char const*);                                           // 0x10a06de0
char* __fastcall CANSI_IdForLocalStaticData(Symbol_t*, unsigned short);                 // 0x10a2d850
Symbol_t* __fastcall CopyCtorSym(Symbol_t const*, lifetime_e);                          // 0x10a26510
Type_t const* __fastcall GetTypeForIntegralPromotion(Type_t const*);                    // 0x10a3eb70
void __fastcall CheckFunctionParameters(Type_t const*, DLSymbolList_t*);                // 0x10a27620
void __fastcall AddSegmentIndir(Symbol_t*, Symbol_t*);                                  // 0x10a43990
s_tree* __fastcall BuildCintNoTTZero(long);                                             // 0x10a23440
void __fastcall op_toil(OPTYPE, s_tree*);                                               // 0x10a3b090
void __cdecl WriteTypesToInil(INIT_TYPE, ...);                                          // 0x10a1bf20
void __fastcall ReportDeprecated(Symbol_t*, Position);                                  // 0x10a52c90
Type_t const* __fastcall hash_type(Type_t*);                                            // 0x10a43640
s_flist* __fastcall hash_flist(s_flist*);                                               // 0x10a43da0
bool __fastcall TypesAreEqualFullCheck(Type_t const* const, Type_t const* const);       // 0x10a44220
CAttributeInfo* __fastcall ClaimCAttributes(Id_t*, CAttributeInfo*, unsigned int, int); // 0x10a63440
bool __fastcall CheckCAttributeConsistency(Symbol_t*, CAttributeInfo*, Symbol_t*);      // 0x10a632f0
void __fastcall ApplyCAttributesToSymbol(CAttributeInfo*, Symbol_t*);                   // 0x10a633e0
SimpleDict_t* __fastcall NewAttrDict();                                                 // dict_new<DictionaryWithMoveToFront<ulong,ulong,...>>
SimpleNode_t* __fastcall FindAttrNode(SimpleDict_t*, void*);                            // its FindBucket(key, true)
// forward declarations of this file's functions
void __fastcall SetSegmentInfoForSym(Symbol_t*, Symbol_t*);
void __fastcall AssignUserDefinedSeg(Symbol_t*, Symbol_t*);
bool __fastcall ToLevel0(Symbol_t*);
bool __fastcall FSameBT(Type_t const*, Type_t const*);
Id_t* __fastcall GetIdForSegVarForSegment(Symbol_t*);
Symbol_t* __fastcall GetLocalStaticAlias(Symbol_t*);
void __fastcall dictLocalsToGlobals_add(Symbol_t*, Symbol_t*);

template<> Symbol_t* LocalStaticAliasDictV_t::ValueAtKey(Symbol_t* key);
template<> Symbol_t* SegInfoDict_t::ValueAtKey(unsigned long key);
template<> SegInfoImpl_t* __fastcall dict_new<SegInfoImpl_t, 127, 128>(lifetime_e life);
template<> GolkImpl_t* __fastcall dict_new<GolkImpl_t, 61, 64>(lifetime_e life);

// shared helpers (inlined all over the original)
static __forceinline void SetKey(Symbol_t* s, unsigned long key)
{
    s->m_key ^= (s->m_key ^ key) & 0xffffff;
}
static __forceinline unsigned long NewSymKey()
{
    if (g_nextKey > 0x7ffffffe)
        fatal(FATAL(0x37));
    return g_nextKey++;
}
static __forceinline void NotePchIfNeeded(Symbol_t* s)
{
    if (PchMustCreate && !PchFileCreated)
        s->m_f1 |= 0x80;
}
// declarator-form sclass flags -> symbol sclass flags
static __forceinline unsigned long SclassFromDecl(unsigned long flags, unsigned long flags2)
{
    return (((flags2 & 0x40) << 0x15 | (flags2 & 0x100)) * 4) | ((flags2 >> 4) & 0x300) | (flags & 0xdffff8ff);
}
static __forceinline unsigned long AttrDictLookup(Symbol_t const* s)
{
    SimpleDict_t* d = g_attrDict;
    if (d) {
        for (SimpleNode_t* n = d->m_buckets[DICT_HASH(s) % d->m_nBuckets]; n; n = n->m_next)
            if (n->m_key == s)
                return n->m_value;
    }
    return 0;
}

/* end of local declarations */

// @ 0x10a32940
// regs: both s_sclass on the stack
bool __fastcall SameDirectSclassSpecifiers(s_sclass a, s_sclass b)
{
    if (((a.m_flags ^ b.m_flags) & 0x8000) == 0 && ((a.m_flags ^ b.m_flags) & 0x4000) == 0)
        return ((a.m_flags >> 16) & 3) == ((b.m_flags >> 16) & 3);
    return false;
}

// @ 0x10a329a0
// regs: dst esi
bool __fastcall SpecialMergeSclassFlags(s_sclass* dst, s_sclass src)
{
    bool changed = false;
    unsigned long f = src.m_flags;
    if ((f & 0x100) && !(dst->m_flags & 0x100)) { dst->m_flags |= 0x100; changed = true; }
    if ((f & 0x40) && !(dst->m_flags & 0x40)) { dst->m_flags |= 0x40; changed = true; }
    if ((f & 0x2000) && !(dst->m_flags & 0x2000)) { dst->m_flags |= 0x2000; changed = true; }
    if ((f & 0x100000) && !(dst->m_flags & 0x100000)) { dst->m_flags |= 0x100000; changed = true; }
    if ((f & 0x400) && !(dst->m_flags & 0x400)) { dst->m_flags |= 0x400; changed = true; }
    if ((f & 0x4000) && !(dst->m_flags & 0x4000)) { dst->m_flags |= 0x4000; changed = true; }
    unsigned long d = dst->m_flags;
    if (((f >> 16) & 3) != ((d >> 16) & 3)) {
        if (f & 0x10000) {
            dst->m_flags = (d & 0xfffdffff) | 0x10000;
            return true;
        }
        if ((f & 0x20000) && !(d & 0x10000)) {
            dst->m_flags = d | 0x20000;
            return true;
        }
    }
    return changed;
}

// @ 0x10a32ac0
// regs: sym eax
void __fastcall CheckUserDefinedSegs(Symbol_t* sym)
{
    unsigned long f = sym->m_sclass;
    SegState_t** pp = g_segData;
    if (!(f & SC_THREAD)) {
        Type_t const* t = sym->m_type;
        if ((t->m_flags & 0x10f) == 0x103)
            t = t->m_sub->getFirstNonArrayType();
        pp = g_segConst;
        if (!((t->m_bits >> 5) & 1)) {
            if (!(sym->m_f3 & 8))
                AssignUserDefinedSeg(sym, (*g_segBss)->m_seg);
            else
                AssignUserDefinedSeg(sym, (*g_segData)->m_seg);
            return;
        }
    }
    Symbol_t* seg = (*pp)->m_seg;
    if (seg == 0) {
        if (f & SC_USERSEG)
            sym->m_sclass &= ~SC_ALLOCATE;
    } else if (!((f >> 22) & 1) || (f & SC_USERSEG)) {
        SetSegmentInfoForSym(sym, seg);
        sym->m_sclass |= SC_USERSEG;
    }
}

// @ 0x10a32b80
// regs: this edi
void Declarator_t::CheckValidUseOfNakedAttribute()
{
    if (!((m_class.flags >> 14) & 1)) {
        if (BlockScope == 2 && Current_function && (Current_function->m_sclass & 0x4000)
            && (SC_SIGNED3(m_class.flags) == -4 || SC_SIGNED3(m_class.flags) == -3) && (m_b38 & 4))
            error(E(0x9b9), MakeErrorSymbol());
    } else {
        if ((!(m_class.flags2 & 0x1000) || !(m_b38 & 0x40))
            && ((m_kind != 7 && m_kind != 8) || StunDepth > -1)) {
            Symbol_t* s = MakeErrorSymbol();
            if (!(s->m_f2 & 1)) {
                error(E(0x9b8), s);
                s->m_f2 |= 1;
            }
        }
        if (g_fClr)
            m_class.b10 |= 0x20;
    }
}

// @ 0x10a32c40
// regs: this esi
void Declarator_t::CheckThreadData()
{
    if (g_fThreadDefault && m_kind == 3 && SC_SIGNED3(m_class.flags) > 0 && SC_SIGNED3(m_class.flags) < 4)
        m_class.flags |= SC_THREAD;
    if ((m_class.flags >> 15) & 1) {
        if (m_kind != 3 || SC_SIGNED3(m_class.flags) < 1 || SC_SIGNED3(m_class.flags) > 3) {
            error(E(0x9b0), MakeErrorSymbol());
            m_class.flags &= 0xffff7fff;
        }
        if (((m_class.flags >> 17) & 1) || (m_class.flags & 0x10000))
            error(E(0x9bc), MakeErrorSymbol());
    }
}

// @ 0x10a32cf0
// regs: this esi
void Declarator_t::CheckDeclSpecAllocate()
{
    if (((m_class.flags >> 22) & 1)
        && (m_kind != 3 || SC_SIGNED3(m_class.flags) < 1 || SC_SIGNED3(m_class.flags) > 3)) {
        error(E(0x9af), MakeErrorSymbol());
        m_class.flags &= 0xffbfffff;
    }
}

// @ 0x10a32d40
// regs: this esi
void Declarator_t::CheckValidUseOfSelectAnyAttribute()
{
    unsigned long f = m_class.flags;
    if ((f >> 20) & 1) {
        if (m_kind == 3) {
            int sc = SC_SIGNED3(f);
            if ((sc == 1 && (unsigned char)(sc & (unsigned char)(f >> 16)) == 0) || sc == 2
                || (sc == 3 && ((f >> 5) & 1))) {
                m_class.flags |= 0x2000;
                return;
            }
        }
        error(E(0x9c0), MakeErrorSymbol());
        m_class.flags &= 0xffefffbf;
    }
}

// @ 0x10a32db0
// regs: this esi, ds edi
Symbol_t* Declarator_t::DeclareSymbol(declspec_t* ds)
{
    if (m_b3c & 0x80)
        return m_sym;
    m_sym = AttributeSymbol(ds);
    Symbol_t* s = m_sym;
    if (!s || (s->m_f2 & 1))
        return 0;
    if ((s->m_kind & 0x1f) == SYMK_TAG)
        return s;
    if (SourceBrowserNam && (BlockScope == 0 || SourceBrowserExt)) {
        if ((s->m_key & 0xffffff) == 0)
            SetKey(m_sym, new_key());
        pSbr->NoteSymbol(m_sym);
    }
    s = m_sym;
    unsigned k = s->m_kind & 0x1f;
    if (IS_FNKIND(k)) {
        if (m_b38 & 4) {
            error(E(0x818), MakeErrorSymbol());
            return 0;
        }
        if ((ds->m_flags >> 14) & 1)
            error(E(0x9b8), MakeErrorSymbol());
        return m_sym;
    }
    if (!((s->m_sclass >> 17) & 1)) {
        if (!(m_b38 & 4)) {
            if ((m_class.flags & 7) == 1) {
                if (m_class.flags2 & 0x100) goto done_define;
                if ((s->m_b4 & 4) && (s->m_b4 & 1)) goto done_define;
            }
        } else if (BlockScope != 0 && (s->m_sclass & 7) == 1) {
            s->m_f2 |= 1;
            error(E(0x89d), MakeErrorSymbol());
            goto done_define;
        }
        s->put_isDefined(true);
        m_sym->m_f1 &= 0xfd;
        if (WorkList_t::MightAddToWorkList(m_sym))
            WorkList_t::AddToWorkList(m_sym);
    }
done_define:
    s = m_sym;
    if (((s->m_sclass >> 17) & 1) && ((s->m_f1 & 1) || (m_b38 & 4))
        && (!(g_cmdFlags1 & 0x4000) || !((Current_function->m_sclass >> 17) & 1)
            || !(Current_function->m_sclass & 0x100)))
        error(E(0x9bb), MakeErrorSymbol(), 0x179);
    s = m_sym;
    int sc = SC_SIGNED3(s->m_sclass);
    if (sc != 0 && sc != -1 && (ds->m_flags & 7) != 1 && !(m_b38 & 4) && (s->m_kind & 0x1f) == SYMK_OBJECT
        && s->m_type->isConst())
        warning(4, W(0x84), MakeErrorSymbol());
    AllocateSymbol();
    Dump_tables = 1;
    return m_sym;
}

// @ 0x10a32fe0
// regs: this esi
void Declarator_t::AttachCAttributes()
{
    Id_t* id = m_id;
    if (id && m_cattr) {
        switch (m_kind) {
        case 5:
        case 6:
            m_cattr = ClaimCAttributes(id, m_cattr, 0, 0x800);
            return;
        case 7:
            m_cattr = ClaimCAttributes(id, m_cattr, 0, 0x2040);
            return;
        case 0xd:
            return;
        default:
            ClaimCAttributes(id, m_cattr, 0, 0);
            return;
        }
    }
}

// @ 0x10a33060
// regs: this eax
Symbol_t* Declarator_t::AttributeSymbol(declspec_t* ds)
{
    if (!m_id || !ds->m_type)
        return 0;
    if ((m_class.flags & 7) == 1)
        m_class.flags2 |= 0x100;
    if (m_ds->m_b3c & 8)
        TransformSymbolToFunction();
    int kind = m_kind;
    bool fTagLike = (kind == 1 || kind == 2);
    if (kind == 0)
        m_kind = 3;
    TypeSymbol();
    AttachCAttributes();
    if ((m_class.flags >> 4) & 1)
        warning(4, W(0x1af));
    CheckValidUseOfNakedAttribute();
    CheckThreadData();
    CheckDeclSpecAllocate();
    if (m_class.align < m_ds->m_align)
        m_class.align = m_ds->m_align;
    CheckValidUseOfSelectAnyAttribute();
    if ((m_class.flags & 7) == 7) {
        m_b39 |= 4;
        if (m_id)
            m_id->m_flags |= 0x20000;
        if (!Out_funcdef) {
            unsigned short tf = m_type->m_flags;
            if ((tf & 0x400) || (tf & 0x200)) {
                Id_t** pTag = (Id_t**)((char*)m_type->m_info + 8);
                if ((*pTag)->m_flags & 0x400000)
                    *pTag = m_id;
            }
        }
    }
    if (fTagLike) {
        if (BlockScope != 0 && !(g_cmdFlags1 & 0x4000))
            return MakeSymbol(LIFE_0);
        return MakeSymbol(LIFE_0);
    }
    return CheckAndEnterSymbol();
}

// @ 0x10a331b0
Symbol_t* Declarator_t::CheckAndEnterSymbol()
{
    Id_t* id = m_id;
    FoundSymbol_t* f = g_symtab->m_current->Find(id);
    Symbol_t* found = 0;
    if (f) {
        found = CheckEntryAgainstSymbol(f->m_sym);
        if (found) {
            RefNode_t* tmp = (RefNode_t*)::operator new(8, LIFE_3);      // a FoundSymbol_t that is not used
            tmp->m_item = (WorkListSymbol*)found;
            tmp->m_next = 0;
        }
    }
    if (!found) {
        if (BlockScope < 2) {
            if (!g_fStrictAnsi && g_symtab->m_current->m_level == 1) {
                FoundSymbol_t* gs = g_symtab->GetSymbol(id);
                Symbol_t* old = gs ? gs->m_sym : 0;
                if (old && (old->m_f1 & 4))
                    warning(1, W(0xe0), MakeErrorSymbol());
            }
        } else {
            FoundSymbol_t* sp = g_symtab->InSpecialScope(this);
            found = sp ? sp->m_sym : 0;
        }
    }
    if (found) {
        if (m_b39 & 8) {
            Type_t const* a = m_type;
            Type_t const* b = found->m_type;
            if (((a->m_bits >> 15) & 1) && ((b->m_bits >> 13) & 1))
                m_type->addBits(0x8000);
        }
        if (!(m_b38 & 0x20) && (m_kind == 7 || m_kind == 8)) {
            if (found->GetCAttributes()) {
                CheckCAttributeConsistency(found, found->GetCAttributes(), found);
                SaveParameterNames(found);
                return found;
            }
            ApplyCAttributesToSymbol(m_cattr, found);
            SaveParameterNames(found);
        }
        return found;
    }
    Symbol_t* s = MakeSymbol(LIFE_0);
    m_sym = s;
    if ((s->m_key & 0xffffff) == 0)
        SetKey(s, NewSymKey());
    bool fEnter = true;
    if (BlockScope > 1)
        fEnter = ToLevel0(s);
    if (m_kind == 3) {
        unsigned short lex = LexicalIndex;
        if ((g_cmdFlags2 & 0x800) || (g_cmdFlags1 & 0x10) || (m_class.flags & 7) == 1)
            lex = 0;
        m_sym->m_lexIndex = lex;
    }
    if (fEnter)
        g_symtab->m_global->Add(m_sym);
    return m_sym;
}

// @ 0x10a333f0
void Declarator_t::AllocateSymbol()
{
    Symbol_t* s = m_sym;
    int sc = SC_SIGNED3(s->m_sclass);
    switch (sc + 4) {
    case 3:
        return;
    case 0:
    case 1:
        if ((s->m_sclass >> 22) & 1)
            error(E(0x889), MakeErrorSymbol());
        break;
    case 5:
        if (!(m_b38 & 4))
            return;
        // fall through
    case 6:
    case 7:
        CheckUserDefinedSegs(s);
        break;
    }
    if (!(m_b38 & 4)) {
        Type_t const* t = m_sym->m_type;
        UpdateAlignmentOnSymbol();
        unsigned long cb = t->getSizeofAllocation();
        if (cb == 0 && sc != 1) {
            unsigned short tf = t->m_flags;
            if (!((tf >> 10) & 1)) {
                if ((tf & 0x10f) == 0x103 && tf == 0x103 && t->m_info) {
                    error(E(0x864), 0x7fffffff, 0);
                    return;
                }
            } else {
                Symbol_t* tag = (Symbol_t*)t->m_info;
                if ((tag->m_kind & 0x1f) != SYMK_TAG)
                    tag = (Symbol_t*)((Type_t const*)tag->m_type)->m_info;
                if (!(tag->m_f1 & 1)) {
                    error(E(0x81f), MakeErrorSymbol(), tag->m_type, tag);
                    m_sym->m_f2 |= 1;
                    return;
                }
            }
            error(E(0x855), MakeErrorSymbol());
        }
    }
}

// @ 0x10a33550
// regs: flist eax
unsigned long __fastcall cbFormals(s_flist* fl)
{
    unsigned long total = 0;
    int n = fl->m_count;
    Type_t const** p = fl->m_formal;
    while (n != 0) {
        Type_t const* t = *p;
        --n;
        unsigned long cb;
        if ((t->m_flags & 0x100) && (t->m_flags & 0x10f) == 0x103)
            cb = ((t->m_bits & 0x200) ? 4 : 0) + 4;            // arrays decay to pointers
        else
            cb = t->getSizeofAllocation();
        total += (cb + 3) & 0xfffffffc;
        ++p;
    }
    return total;
}

// @ 0x10a335b0
// regs: this eax
Symbol_t* Declarator_t::CheckEntryAgainstSymbol(Symbol_t* s)
{
    if (!s)
        return 0;
    unsigned k = s->m_kind & 0x1f;
    if (g_kindCompat[k][m_kind] != 0) {
        if (g_fStrictAnsi && (s->m_sclass & 7) == 7 && (m_class.flags & 7) == 7) {
            if (s->m_type == m_type)
                return s;
            if (TypesAreEqualFullCheck(s->m_type, m_type))
                return s;
        }
        if ((s->m_kind & 0x1f) == 0x19)
            return MakeSymbol(LIFE_0);
        if (BlockScope == 0) {
            if (!Redefined(s)) {
                CheckEntry(s);
                return s;
            }
        } else {
            if ((s->m_sclass & 7) != 1 || (m_class.flags & 7) != 1) {
                if (!Redefined(s)) {
                    if ((s->m_f1 & 0x40) && (s->m_sclass & 7) == 2 && s->m_type->isConstExtendedIntegral())
                        return s;
                    if ((g_cmdFlags2 & 0x100) && ((s->m_kind & 0x1f) == SYMK_TAG || (s->m_sclass & 7) == 7)
                        && m_kind == 0xd)
                        return MakeSymbol(LIFE_0);
                    error(E(0x826), s);
                    MakeErrorSymbol();
                }
                m_b38 |= 0x40;
                return MakeSymbol(LIFE_0);
            }
            if (!Redefined(s))
                return s;
        }
        m_b38 |= 0x40;
        return MakeSymbol(LIFE_0);
    }
    unsigned short e = g_kindError[k];
    if (e == 0x182 && (s->m_sclass & 7) == 7)
        e = 0x16f;
    if (!(s->m_f2 & 1)) {
        if (e == 0) {
            error(E(0x826), s);
            return MakeErrorSymbol();
        }
    } else {
        Type_t const* t = s->m_type;
        while (t->m_flags & 0x100)
            t = t->m_sub;
        if ((t->m_flags & 0x100f) != 0x100f) {
            if (e == 0) {
                error(E(0x826), s);
                return MakeErrorSymbol();
            }
        } else {
            e = 0x170;
        }
    }
    error(E(0x93d), s, (unsigned int)e);
    return MakeErrorSymbol();
}

// @ 0x10a33790
// regs: sym eax
bool __fastcall ToLevel0(Symbol_t* s)
{
    if (g_fStrictAnsi && ((s->m_kind & 0x1f) == 7 || (s->m_kind & 0x1f) == 8)) {
        warning(4, W(0xd2));
        Symbol_t* n = (Symbol_t*)::operator new(sizeSymAlloc[s->m_kind & 0x1f], LIFE_0);
        n->Init(s);
        g_symtab->m_global->Add(n);
        return false;
    }
    if ((s->m_kind & 0x1f) == SYMK_OBJECT && (s->m_sclass & 7) == 3) {
        Symbol_t* a = CopyCtorSym(s, LIFE_0);
        s->m_lexIndex = LexicalIndex;
        a->m_lexIndex = LexicalIndex;
        a->m_id = GetIdForString(CANSI_IdForLocalStaticData(s, LexicalIndex));
        SetKey(a, NewSymKey());
        a->put_align(s->get_align());
        if ((s->m_sclass >> 22) & 1)
            SetSegmentInfoForSym(a, s->SegmentInfo());
        a->m_f1 |= 1;
        NotePchIfNeeded(a);
        s->m_f3 |= 0x40;
        if (!LocalStaticAliases)
            LocalStaticAliases = dict_new<LocalStaticAliasDict_t, 31, 32>(LIFE_0);
        LocalStaticAliases->FindBucket(s, true)->m_value = a;
        g_symtab->m_global->Add(a);
        Symbol_t* cf = Current_function;
        if (cf && (cf->m_sclass & 0x100)) {
            unsigned long u = cf->m_sclass;
            if (((u >> 17) & 1) || (u & 0x10000)) {
                a->m_sclass ^= ((((u >> 16) & 1) << 16) ^ a->m_sclass) & 0x10000;
                a->m_sclass ^= ((((cf->m_sclass >> 17) & 1) << 17) ^ a->m_sclass) & 0x20000;
                s->m_sclass ^= ((((a->m_sclass >> 16) & 1) << 16) ^ s->m_sclass) & 0x10000;
                s->m_sclass ^= ((((a->m_sclass >> 17) & 1) << 17) ^ s->m_sclass) & 0x20000;
            }
            if ((cf->m_sclass & 7) != 3) {
                a->m_sclass = (a->m_sclass & 0xfffffffa) | 2;
                a->m_sclass |= 0x40;
            }
        }
    }
    return true;
}

// @ 0x10a339b0
// regs: this edi, sym ebx
Symbol_t* Declarator_t::CheckEntry(Symbol_t* s)
{
    unsigned hasSeg = (m_class.flags >> 22) & 1;
    if (!((s->m_sclass >> 22) & 1)) {
        if (hasSeg) {
            if (!m_class.seg)
                s->m_sclass &= 0xffbfffff;
            else
                SetSegmentInfoForSym(s, m_class.seg);
        }
    } else if (hasSeg) {
        Symbol_t* cur = s->SegmentInfo();
        if (cur != m_class.seg) {
            if (m_class.seg)
                SetSegmentInfoForSym(s, m_class.seg);
            else
                s->m_sclass &= 0xffbfffff;
        }
    }
    Type_t const* t = m_type;
    if (t->m_flags & 0x100) {
        unsigned short k = t->m_flags & 0x10f;
        if (k == 0x101 || k == 0x105) {
            if (m_b38 & 8) {
                if (!(s->m_f1 & 1))
                    s->put_isDefined(true);
                else if (!(s->m_f2 & 1)) {
                    error(E(0x824));
                    s->m_f2 |= 1;
                }
            }
        } else if (k == 0x103) {
            if (t->m_info != 0 && ((Type_t const*)s->m_type)->m_info == 0) {
                s->m_b4 &= 0xfe;
                s->m_type = t;
            }
        }
    }
    unsigned long sf = s->m_sclass;
    bool fWarn = false;
    if (!((sf >> 16) & 1) || !((m_class.flags >> 17) & 1)) {
        if (((sf >> 17) & 1)
            && !(((m_class.flags >> 17) & 1) || (m_class.flags & 7) == 3 || (m_class.flags2 & 0x1000)
                 || (m_b38 & 0x40) || (s->m_f2 & 1)))
            fWarn = true;
    } else {
        fWarn = true;
    }
    if (fWarn) {
        g_diag.BeginDiagnostic(tokenInputStack.m_pos);
        warning(1, W(0x111));
        message_continuation((MessageNumber)0x18a7, s->m_dword14, s->m_id);
        g_diag.EndDiagnostic();
        s->m_sclass = (s->m_sclass & 0xfffffff9) | 1;
        s->m_sclass &= 0xfffdffff;
        s->m_sclass |= 0x10000;
    }
    if ((s->m_sclass & 7) == 1 && (m_class.flags & 7) != 1) {
        if (s->m_sclass & 0x400)
            m_class.flags2 |= 0x100;
        if (s->m_sclass & 0x2000)
            m_class.flags |= 0x2000;
        m_class.flags ^= ((((s->m_sclass >> 16) & 1) << 16) ^ m_class.flags) & 0x10000;
        m_class.flags ^= ((((s->m_sclass >> 17) & 1) << 17) ^ m_class.flags) & 0x20000;
        s->m_sclass = SclassFromDecl(m_class.flags, m_class.flags2);
    }
    if (m_b38 & 8) {
        s->m_f1 |= 1;
        NotePchIfNeeded(s);
    }
    if (m_b38 & 4)
        s->m_f3 |= 8;
    s_sclass src;
    src.m_flags = SclassFromDecl(m_class.flags, m_class.flags2);
    if (SpecialMergeSclassFlags((s_sclass*)&s->m_sclass, src))
        s->m_f1 &= 0xfd;
    return s;
}

// @ 0x10a33c30
// regs: this esi, sym eax (edi)
bool Declarator_t::Redefined(Symbol_t* s)
{
    if (m_b38 & 0x40) {
        s->m_f2 |= 1;
        return true;
    }
    if ((m_class.b11 & 1) && !(s->m_kind & 0x40)) {
        s->m_kind |= 0x40;
        s->TextForDeprecated((Id_t*)m_class.attr);
    }
    ErrorNumber e;
    if ((s->m_kind & 0x1f) == 6 && (m_type->m_flags & 0x103) == 0x101) {
        Type_t const* old = s->m_type->m_sub;
        if (old->m_flags != m_type->m_sub->m_flags)
            warning(1, W(0x187), MakeErrorSymbol(), old);
        Type_t const* nt = m_type;
        if (!((nt->m_bits >> 13) & 1)) {
            unsigned long fl = s->GetIntrinsicFlags() & 0x1f;
            unsigned long want = ((nt->m_bits >> 14) & 1) ? 0 : *(unsigned long*)nt->m_info;
            if (fl != want && !((short)nt->m_bits < 0))
                warning(1, W(0x188), MakeErrorSymbol(), fl);
        }
        s->m_type = m_type;
        return false;
    }
    e = IsTypeRedefined(s);
    if (e != 0) {
        if (e == E(0x7f8)) {
            m_b38 |= 0x40;
            s->m_f2 |= 1;
            error(E(0x7f8), 0x53);
            return true;
        }
        goto fail;
    }
    if ((m_b38 & 8) && !(s->m_f1 & 1) && ((s->m_kind & 0x1f) == 7 || (s->m_kind & 0x1f) == 8)
        && !(m_b39 & 0x10)) {
        CheckFunctionParameters(m_type, 0);
        s->m_type = m_type;
    }
    if (CheckStorageClass(s)) {
        if ((s->m_f3 & 8) && (m_b38 & 4)) {
            e = E(0x946);
            goto fail;
        }
        if ((m_class.flags >> 22) & 1) {
            if (!((s->m_sclass >> 22) & 1))
                s->SegmentInfo(m_class.seg);
            else if (s->SegmentInfo() != m_class.seg) {
                e = E(0x940);
                goto fail;
            }
        }
        if (!((m_class.flags >> 15) & 1) || (s->m_sclass & 0x8000)) {
            if (!(m_class.b10 & 2) || (s->m_b2c & 2)) {
                if (m_class.flags2 & 0x2000)
                    s->m_sclass |= 0x200;
                if (m_class.b10 & 4)
                    s->m_b2c |= 0x40;
                if ((s->m_sclass & 7) == 1 && m_class.align != 0)
                    s->put_align(m_class.align);
                return false;
            }
            e = E(0x94d);
            goto fail;
        }
    } else if ((s->m_kind & 0x1f) == 7 || (s->m_kind & 0x1f) == 8) {
        e = E(0x947);
        goto fail;
    }
    e = E(0x942);
fail:
    m_b38 |= 0x40;
    s->m_f2 |= 1;
    error(e);
    return true;
}

// @ 0x10a33e70
// regs: a esi, b edi
int __fastcall same_btype(unsigned short a, unsigned short b)
{
    if (a != b) {
        if (sizeof_bt[a & 0xf] != sizeof_bt[b & 0xf]
            || ((((b ^ a) & 0xfffff81f) == 0)
                && ((((a & 0x4000) != 0) && ((b & 0x4000) == 0)) || (((b & 0x4000) != 0) && ((a & 0x4000) == 0)))))
            return 0;
        if ((!(a & 0x200) || !(b & 0x210)) && (!(a & 0x210) || !(b & 0x200)))
            warning(1, W(0x8e));
    }
    return 1;
}

// @ 0x10a33f00
// regs: this edi?
bool Declarator_t::CheckStorageClass(Symbol_t* s)
{
    unsigned long sf = s->m_sclass;
    unsigned long df = m_class.flags;
    unsigned long dconv = SclassFromDecl(df, m_class.flags2);
    if (IS_FNKIND(s->m_kind & 0x1f) || !(s->m_f3 & 8)) {
        int dsc = SC_SIGNED3(df);
        int ssc = SC_SIGNED3(sf);
        s_sclass sa, sb;
        sa.m_flags = sf;
        sb.m_flags = dconv;
        if ((ssc == dsc || (ssc == 1 && dsc == 2)) && SameDirectSclassSpecifiers(sa, sb))
            return true;
    }
    int dsc = SC_SIGNED3(df);
    if (dsc == 3) {
        if (g_fStrictAnsi && (sf & 7) == 1 && !(s->m_f1 & 1)) {
            warning(4, W(0xd3));
            return true;
        }
        return false;
    }
    int ssc = SC_SIGNED3(sf);
    if ((ssc == -1 || dsc == -1) && BlockScope == 0) {
        if (!(g_cmdFlags2 & 0x100))
            return false;
        if (ssc != -1)
            return false;
        if (m_kind != 0xd)
            return false;
    } else {
        unsigned long h = sf >> 17;
        if (((sf & 0x10000) || (h & 1)) && (m_b3b & 0x20))
            m_class.flags ^= ((((unsigned long)(unsigned char)h & 1) << 17) ^ m_class.flags) & 0x20000;
        if (!(sf & 0x10000) && !(h & 1)) {
            if (((dconv >> 17) & 1) || (dconv & 0x10000)) {
                if ((s->m_kind & 0x1f) != 6)
                    return false;
                s->m_sclass ^= ((((dconv >> 16) & 1) << 16) ^ s->m_sclass) & 0x10000;
                s->m_sclass ^= ((((dconv >> 17) & 1) << 17) ^ s->m_sclass) & 0x20000;
            }
        }
    }
    return true;
}

// @ 0x10a34070
Type_t const* __fastcall f_declaration(Type_t const* oldT, Type_t const* newT, bool fFull, bool fRecurse, bool fKR)
{
    s_flist* newList;
    s_flist* oldList;
    s_flist* copy = 0;
    Type_t const* newFn = 0;
    if (fFull) {
        Type_t const* o = oldT;
        while ((o->m_flags & 0x103) != 0x101)
            o = o->m_sub;
        newFn = newT;
        while ((newFn->m_flags & 0x103) != 0x101)
            newFn = newFn->m_sub;
        newList = (s_flist*)newFn->m_info;
        oldList = (s_flist*)o->m_info;
    } else {
        newList = (s_flist*)newT->m_sub->m_info;
        oldList = (s_flist*)oldT->m_sub->m_info;
        if (!FSameBT(oldT, newT))
            return 0;
    }
    int nNew = newList->m_count;
    int nOld = oldList->m_count;
    if (nNew == 1 && newList == g_emptyFlist)
        nNew = 0;
    if (nOld == 1 && oldList == g_emptyFlist)
        nOld = 0;
    Type_t const* result = oldT;
    if (nOld == 0) {
        result = newT;
        if (nNew == 0)
            return newT;
        goto unprototyped;
    }
    if (nNew == 0)
        goto unprototyped;
    if (!fFull) {
        if (nOld != nNew)
            return 0;
    } else if (nNew < nOld) {
        nOld = nNew;
        if (g_fStrictAnsi)
            warning(1, W(0x1e));
        else
            error(E(0x88e));
    } else if (nNew > nOld) {
        if (g_fStrictAnsi)
            warning(1, W(0x1f));
        else
            error(E(0x88f));
    }
    {
        if (nOld < 1)
            return newT;
        for (int i = 1; i <= nOld; ++i) {
            Type_t const* oldF = oldList->m_formal[i - 1];
            Type_t const* newF = newList->m_formal[i - 1];
            if (oldF != newF && !TypesAreEqualFullCheck(oldF, newF)) {
                Type_t const* r;
                if (fRecurse && oldF->m_flags != 0x100d && (oldF->m_flags & 0x10f) == 0x106
                    && newF->m_flags != 0x100d && (newF->m_flags & 0x10f) == 0x106
                    && (r = f_declaration(oldF, newF, false, true, fKR)) != 0) {
                    if (r != newF && !TypesAreEqualFullCheck(r, newF)) {
                        if (!copy) {
                            copy = (s_flist*)::operator new(nNew * 4 + 8, LIFE_3);
                            memcpy(copy, newList, nNew * 4 + 8);
                        }
                        copy->m_formal[i - 1] = r;
                    }
                } else {
                    if (!fFull)
                        return 0;
                    if (!g_fStrictAnsi || g_fClr)
                        error(E(0x890), i);
                    else
                        warning(1, W(0x1c), i);
                }
            }
        }
        if (copy) {
            if (fFull)
                return newFn->updateFormalList(copy);
            Type_t t = *newT;
            t.m_sub = newT->m_sub->updateFormalList(copy);
            return hash_type(&t);
        }
        return newT;
    }
unprototyped:
    if (fFull) {
        s_flist* l = (nOld == 0) ? newList : oldList;
        Type_t const** p = l->m_formal;
        for (int i = 1; i <= nOld + nNew; ++i, ++p) {
            Type_t const* t = *p;
            if (t->m_flags == 0x100d)
                return result;
            unsigned short f = t->m_flags;
            bool fCheckPromo = false;
            Type_t const* promo = 0;
            if (!((f >> 4) & 1)) {
                if ((f >> 9) & 1) {
                    promo = GetTypeForIntegralPromotion(g_typeInt);
                    if (!promo)
                        promo = g_typeInt;
                    fCheckPromo = true;
                }
            } else {
                promo = g_typeInt;
                if (sizeof_bt[f & 0xf] <= 3)
                    fCheckPromo = true;
            }
            bool fBad = false;
            if (fCheckPromo && promo && promo != t && !TypesAreEqualFullCheck(promo, t))
                fBad = true;
            if (!fBad && !((*p)->m_flags & 0x100) && (*p)->m_flags == 0x26)
                fBad = true;
            if (fBad) {
                if (!g_fStrictAnsi)
                    error(E(0x94b), i);
                else
                    warning(4, W(0x20));
            }
        }
    }
    return result;
}

// @ 0x10a34480
// regs: fOld eax, key edx, fNew esi; fn/self on the stack
void __fastcall NoteDeclspecRedefinition(bool fOld, Symbol_t* key, bool fNew, void (__thiscall Symbol_t::*fn)(bool), int self)
{
    if (fOld != fNew) {
        if (fOld) {
            warning(4, W(0x22f), GetDeclspecName((int)key));
            (((Symbol_t*)self)->*fn)(true);
            return;
        }
        warning(4, W(0x235), GetDeclspecName((int)key));
    }
}

// @ 0x10a34520
// regs: this eax, sym ecx
ErrorNumber Declarator_t::IsTypeRedefined(Symbol_t* s)
{
    Type_t const* nt = m_type;
    Type_t const* ot = s->m_type;
    if (!nt) {
        if (m_kind == 0xd && (s->m_kind & 0x1f) != SYMK_TAG && !(g_cmdFlags2 & 0x100))
            return E(0x943);
        return E(0);
    }
    if (!((m_class.flags >> 22) & 1)) {
        if ((s->m_sclass >> 22) & 1) {
            Symbol_t* cur = s->SegmentInfo();
            m_class.flags |= SC_ALLOCATE;
            m_class.seg = cur;
        }
    } else if (!((s->m_sclass >> 22) & 1)) {
        if (!m_class.seg)
            s->m_sclass &= 0xffbfffff;
        else
            SetSegmentInfoForSym(s, m_class.seg);
    } else {
        Symbol_t* cur = s->SegmentInfo();
        if (cur != m_class.seg && (s->SegmentInfo()->m_key & 0xffffff) != 5 && (m_class.seg->m_key & 0xffffff) != 2)
            return E(0x948);
    }
    unsigned k = s->m_kind & 0x1f;
    if (k == 0x14 || k == 7 || k == 6) {
        NoteDeclspecRedefinition((m_class.b11 >> 2) & 1, (Symbol_t*)0x19, (s->m_b2d >> 1) & 1,
                                 &Symbol_t::IsRestrict, 0);
        NoteDeclspecRedefinition((m_class.b11 >> 1) & 1, (Symbol_t*)0x18, s->m_b2d & 1, &Symbol_t::IsNoalias, 0);
    }
    int depth = 0;
    for (; ot != nt; nt = nt->m_sub) {
        if (TypesAreEqualFullCheck(ot, nt))
            return E(0);
        unsigned short a = ot->m_bits;
        unsigned short b = nt->m_bits;
        if (a != b && ((((b ^ a) & 0x1f) != 0 || ((b ^ a) & 0x7e0) != 0) || ((a & 0x18) && (b & 0x18))))
            return E(0x945);
        unsigned short of = ot->m_flags;
        if (!(of & 0x100)) {
            if (nt->m_flags & 0x100)
                return E(0x7f8);
            if (same_btype(of, nt->m_flags) == 0)
                return E(0x943);
            bool eq = nt->isInfoEquivalent(ot);
            return (ErrorNumber)((eq ? 0xfffff6bdu : 0u) + 0x943u);
        }
        if (!(nt->m_flags & 0x100))
            return E(0x7f8);
        ++depth;
        if (((nt->m_flags ^ of) & 0x10f) != 0)
            return E(0x944);
        if ((of & 0x10f) == 0x103) {
            if (ot->m_info != nt->m_info && (depth != 1 || (ot->m_info != 0 && nt->m_info != 0)))
                return E(0x941);
        } else if ((of & 0x103) == 0x101 && !(m_b38 & 8)) {
            if ((s->m_kind & 0x1f) != 6 && (char)((unsigned char)(b >> 8) ^ (unsigned char)(a >> 8)) < 0) {
                if (!g_fStrictAnsi)
                    error(E(0x85e));
                else
                    warning(4, W(0x34));
            }
            if (ot->m_info != nt->m_info) {
                Type_t const* r = f_declaration(s->m_type, m_type, true, depth == 1, (s->m_kind & 0x1f) == 6);
                if (depth == 1)
                    s->m_type = r;
            }
        }
    }
    return E(0);
}

// @ 0x10a34870
// regs: a eax? b ecx
int __fastcall CmpCaseIns(char const* a, char const* b)
{
    if (a == b)
        return 0;
    if (a && b) {
        for (;;) {
            unsigned char ca = (unsigned char)*a++;
            unsigned char cb = (unsigned char)*b++;
            if (ca != cb && toupper(cb) != toupper(ca))
                return (int)ca - (int)cb;
            if (ca == 0)
                return 0;
        }
    }
    return -1;
}

// @ 0x10a348f0
// regs: name edi; b, c, class, key on the stack
Symbol_t* __fastcall AllocSegment(Id_t* name, Id_t* b, unsigned long c, unsigned char segClass, unsigned long key)
{
    Symbol_t* s = (Symbol_t*)::operator new(sizeSymAlloc[SYMK_SEGMENT], LIFE_0);
    s->m_kind = (s->m_kind & 0xe0) | SYMK_SEGMENT;
    s->m_id = name;
    s->m_next = 0;
    SetKey(s, key);
    s->m_segClass = segClass;
    s->m_type = g_typeSegment;
    s->m_group = (Id_t*)c;
    s->m_p30 = b;
    if (!((name->m_flags >> 22) & 1)) {
        IdLink_t* head = g_symtab->m_segList;
        IdLink_t* link = (IdLink_t*)&s->m_id;
        if (head)
            s->m_next = head;
        g_symtab->m_segList = link;
    }
    return s;
}

// @ 0x10a34990
void __fastcall InitDefaultSymbols()
{
    Symbol_t* s = (Symbol_t*)::operator new(sizeSymAlloc[SYMK_PCH9], LIFE_0);
    PchS.m_sym0 = s;
    s->m_kind = (s->m_kind & 0xe0) | SYMK_PCH9;
    s->m_id = 0;
    s->m_next = 0;
    PchS.m_sym0->m_kind |= 0x20;
    s = PchS.m_sym0;
    s->m_dword24 = 0;
    s->m_type = g_typePch;
    s->m_f1 |= 1;
    NotePchIfNeeded(s);
    s->m_key = (s->m_key & 0xff000001) | 1;

    Id_t* id = g_idPch1;
    s = (Symbol_t*)::operator new(sizeSymAlloc[SYMK_PCH9], LIFE_0);
    PchS.m_sym1 = s;
    s->m_kind = (s->m_kind & 0xe0) | SYMK_PCH9;
    s->m_id = id;
    s->m_next = 0;
    s->m_type = g_typePch;
    s->m_key = (s->m_key & 0xff00000a) | 10;
    s->m_f1 |= 1;
    NotePchIfNeeded(s);
    s->m_kind |= 0x20;
}

// @ 0x10a34ab0
// regs: s ebx (suffix folded to "_TEXT")
int __fastcall strendswith(char* s, char* suffix)
{
    size_t ls = strlen(s);
    size_t lx = strlen(suffix);
    if ((int)ls <= (int)lx)
        return 0;
    return strcmp(s + (ls - lx), suffix) == 0;
}

// @ 0x10a34b00
// regs: seg eax, class ebx, b edi; c on the stack
Symbol_t* __fastcall CheckNewSegmentAgainstExistingSegment(Id_t* b, unsigned char segClass, Symbol_t* seg, unsigned long c)
{
    if (segClass != 8 && segClass != seg->m_segClass) {
        int a = (segClass == 0 || segClass == 2);
        int o = (seg->m_segClass == 0 || seg->m_segClass == 2);
        if (a != o) {
            ErrorNumber e;
            if (o && (seg->m_key & 0xffffff) != 5) {
                e = E(0x892);
            } else {
                if (segClass == 1)
                    goto after;
                e = E(0x893);
            }
            error(e);
        }
    }
after:
    if (b && seg->m_p30 && seg->m_p30 != b)
        error(E(0xd57));
    Id_t* grp = (Id_t*)c;
    if (!((grp->m_flags >> 22) & 1)) {
        if ((seg->m_group->m_flags >> 22) & 1)
            seg->m_group = grp;
        if (grp != seg->m_group)
            warning(1, W(0x265));
    }
    if ((seg->m_key & 0xffffff) == 5 && (g_cmdFlags1 & 0x4000) && ((Current_function->m_sclass >> 22) & 1))
        seg = Current_function->SegmentInfo();
    if ((*g_segCode)->m_seg != 0 && (seg->m_key & 0xffffff) == 5)
        seg = (*g_segCode)->m_seg;
    if ((*g_segData)->m_seg != 0 && (seg->m_key & 0xffffff) == 2)
        seg = (*g_segData)->m_seg;
    if (seg->m_segClass == 2 && segClass == 0)
        seg->m_segClass = 0;
    return seg;
}

// @ 0x10a34c50
// regs: name eax, b esi; class, c on the stack
Symbol_t* __fastcall NewSegment(Id_t* name, Id_t* b, unsigned char segClass, unsigned long c)
{
    Symbol_t* seg = g_symtab->GetSegment(name);
    if (seg)
        return CheckNewSegmentAgainstExistingSegment(b, segClass, seg, c);
    if (segClass == 8 && strendswith(name->m_name, "_TEXT"))
        segClass = 2;
    unsigned long key = NewSymKey();
    return AllocSegment(name, b, c, segClass, key);
}

// @ 0x10a34cc0
// regs: seg eax
void __fastcall EnsureSegVarForSegment(Symbol_t* seg)
{
    if (g_fSegVar && seg->m_p2c == 0) {
        Id_t* id = GetIdForSegVarForSegment(seg);
        Symbol_t* v = (Symbol_t*)::operator new(sizeSymAlloc[SYMK_OBJECT], LIFE_0);
        v->m_kind = (v->m_kind & 0xe0) | SYMK_OBJECT;
        v->m_id = id;
        v->m_next = 0;
        seg->m_p2c = v;
        SetKey(v, NewSymKey());
        v->m_type = seg->m_type;
        v->m_sclass = (v->m_sclass & 0xfffffffa) | 2;
        v->m_sclass |= 0x2000;
        v->m_sclass |= 0x40;
        v->m_f1 |= 0x41;
        NotePchIfNeeded(v);
        v->m_f3 |= 8;
        v->m_b4 |= 0x40;
        v->IncrementRefCount();
        g_symtab->m_global->Add(v);
    }
}

// @ 0x10a34db0
// regs: seg esi
Id_t* __fastcall GetIdForSegVarForSegment(Symbol_t* seg)
{
    char buf[0x2000];
    strcpy_s(buf, 0x2000, "__seg__");
    strcat_s(buf, 0x2000, seg->m_id->m_name);
    return GetIdForString(buf);
}

// @ 0x10a34e20
void __fastcall same_segment(Id_t* id)
{
    FoundSymbol_t* f = g_symtab->m_global->Find(id);
    Symbol_t* s = f ? f->m_sym : 0;
    if (!s) {
        error(E(0x86d), id);
        return;
    }
    if ((s->m_sclass >> 22) & 1) {
        if (s->SegmentInfo() == g_symSameSeg)
            return;
        error(E(0x891), s);
        return;
    }
    ErrorNumber e;
    if ((s->m_kind & 0x1f) == 7 || (s->m_kind & 0x1f) == 8) {
        if (!(s->m_f1 & 1))
            goto add;
        e = E(0x898);
    } else {
        e = E(0x80f);
    }
    error(e, s);
add:
    AddSegmentIndir(s, g_symSameSeg);
}

// @ 0x10a34ed0
void __fastcall InternalEnterBlock()
{
    pSbr->EnterBlock();
    if (BlockScope > 0xf7)
        fatal(FATAL(0x3d));
    ++LexicalIndex;
    Lex_level = BlockScope + 1;
    BlockScope = Lex_level;
    g_symtab->AddLocalScope();
    if (!Out_funcdef) {
        s_tree* savedTree = currentTreeWalker.m_tree;
        bool savedDone = currentTreeWalker.m_done;
        currentTreeWalker.m_tree = 0;
        currentTreeWalker.m_done = false;
        op_toil((OPTYPE)0x53, 0);
        currentTreeWalker.m_tree = savedTree;
        currentTreeWalker.m_done = savedDone;
    }
}

// @ 0x10a34f50
void __fastcall InternalLeaveBlock()
{
    if (BlockScope != 0) {
        pSbr->LeaveBlock();
        if (BlockScope == 2)
            LexicalIndex = 0;
        SymTable_t* cur = g_symtab->m_current;
        if (BlockScope != cur->m_level)
            fatal(FATAL(0x1fa));
        g_symtab->UnlinkTable();
        if (!Out_funcdef) {
            g_symtab->AddTableToDeadSymTables(cur);
            unsigned char lvl = BlockScope;
            s_tree* t = BuildCintNoTTZero(lvl);
            if (lvl == 0)
                ((unsigned char*)t)[6] |= 0x80;
            s_tree* savedTree = currentTreeWalker.m_tree;
            bool savedDone = currentTreeWalker.m_done;
            currentTreeWalker.m_done = false;
            currentTreeWalker.m_tree = t;
            op_toil((OPTYPE)0x54, t);
            currentTreeWalker.m_tree = savedTree;
            currentTreeWalker.m_done = savedDone;
        }
        Lex_level = BlockScope - 1;
        BlockScope = Lex_level;
    }
}

// @ 0x10a35010
void __fastcall DumpPchCVInfo()
{
    if (Nerrors == 0) {
        g_symtab->m_global->DumpPchInfo();
        PchReuseCVTypes = false;
        if (!g_fNoPchInfo) {
            unsigned short* r = g_cvRecord;
            r[1] = 0x14;
            *(unsigned long*)(r + 2) = g_cvA;
            r[0] = 6;
            WriteTypesToInil((INIT_TYPE)0xb, r);
            g_cvB += 8;
            g_cvC += 1;
        }
    }
}

// @ 0x10a35070
// regs: local eax; global on the stack
void __fastcall dictLocalsToGlobals_add(Symbol_t* local, Symbol_t* global)
{
    if (!g_localsToGlobals)
        g_localsToGlobals = DictNew(4, LIFE_0, fnAliasHash, fnAliasEq, true, true);
    DictAtKeyPutValue(g_localsToGlobals, local, global);
}

// @ 0x10a350f0
// regs: sym eax
Symbol_t* __fastcall GetLocalStaticAlias(Symbol_t* s)
{
    if ((s->m_kind & 0x1f) == SYMK_OBJECT && !(s->m_f3 & 0x10))
        return ((LocalStaticAliasDictV_t*)LocalStaticAliases)->ValueAtKey(s);
    return 0;
}

// @ 0x10a35110
// regs: sym esi; seg on the stack
void __fastcall SetSegmentInfoForSym(Symbol_t* sym, Symbol_t* seg)
{
    if ((sym->m_key & 0xffffff) == 0)
        SetKey(sym, NewSymKey());
    if (!g_segInfoDict)
        g_segInfoDict = (SegInfoDict_t*)dict_new<SegInfoImpl_t, 127, 128>(LIFE_0);
    g_segInfoDict->FindBucket(sym->m_key & 0xffffff, true)->m_value = seg;
    sym->m_sclass |= SC_ALLOCATE;
}

// @ 0x10a35180
// regs: none
char* __fastcall SymErrorName(Symbol_t* s)
{
    char const* name = Current_function->m_id->m_name;
    size_t cb = strlen(name) + 1;
    char* p = (char*)::operator new(cb, LIFE_0);
    memcpy(p, name, cb);
    return p;
}

// @ 0x10a351d0
// regs: this eax, src ebx
void Symbol_t::Copy(Symbol_t const* src, lifetime_e life)
{
    CopyCommon(src, sizeSymAlloc[src->m_kind & 0x1f]);
    if ((src->m_kind & 0x1f) == SYMK_TAG) {
        SymbolAllocator_t* a = new (life) SymbolAllocator_t;
        a->m_a = 1;
        a->m_b = 0;
        a->m_c = 0;
        m_alloc = a;
        a->m_c = src->m_alloc->m_b;
        a->m_b = src->m_alloc->m_b;
    }
}

// @ 0x10a35230
Symbol_t* __fastcall CreateGlobalVoidFormalSymbol()
{
    Id_t* id = g_idVoidFormal;
    Symbol_t* s = (Symbol_t*)::operator new(sizeSymAlloc[SYMK_FORMAL], LIFE_0);
    s->m_kind = (s->m_kind & 0xe0) | SYMK_FORMAL;
    s->m_id = id;
    s->m_next = 0;
    s->m_sclass = (s->m_sclass & 0xfffffffc) | 4;
    unsigned long u = s->m_sclass;
    s->m_sclass = 0;
    s->m_sclass ^= (unsigned long)(SC_SIGNED3(u)) & 7;
    SetKey(s, NewSymKey());
    s->m_f2 |= 2;
    s->m_type = g_typeVoidFormal;
    return s;
}

// @ 0x10a352d0
// regs: this eax
void Symbol_t::IncrementRefCount()
{
    Symbol_t* s = this;
    for (;;) {
        for (;;) {
            unsigned char f3 = s->m_f3;
            if ((f3 & 3) < 3)
                s->m_f3 = (((f3 + 1) ^ f3) & 3) ^ f3;
            if (!(s->m_f3 & 0x40))
                break;
            if ((s->m_kind & 0x1f) == SYMK_OBJECT && !(s->m_f3 & 0x10))
                s = ((LocalStaticAliasDictV_t*)LocalStaticAliases)->ValueAtKey(s);
            else
                s = 0;
        }
        if (!(s->m_f2 & 2))
            break;
        int sc = SC_SIGNED3(s->m_sclass);
        if (sc < 1 || sc > 3)
            return;
        Symbol_t* g = (Symbol_t*)DictValueAtKey(g_localsToGlobals, s);
        if (g) {
            s = g;
            continue;
        }
        dictLocalsToGlobals_add(s, 0);
        break;
    }
    if (!(g_cmdFlags3 & 0x80000000)) {
        int pos = reinterpret_cast<int&>(tokenInputStack.m_pos);
        PositionMapItem_t const* it;
        if (g_positionMap.m_last.m_a == (unsigned long)pos)
            it = &g_positionMap.m_last;
        else
            it = g_positionMap.findPosition(pos);
        int rel = (int)(it->m_b - it->m_a) + pos;
        if ((s->m_kind & 0x40) && (s->m_kind & 0x1f) != SYMK_TAG && ((s->m_f3 & 3) == 1 || rel != g_lastDeprecatedPos)
            && (!s->IsAnyFunction() || Current_function != s) && s != Current_var_being_defined) {
            ReportDeprecated(s, tokenInputStack.m_pos);
            g_lastDeprecatedPos = rel;
        }
    }
    if (WorkList_t::m_usingWorkList && !(s->m_kind & 0x20) && WorkList_t::MightAddToWorkList_helper(s))
        WorkList_t::AddToWorkList(s);
    if (WorkList_t::m_createWorklistEnabled_PCH || g_fTemplateWork) {
        if (!Current_function || g_fTemplateWork) {
            if (Base_symbol && !(s->m_f2 & 2)) {
                Symbol_t* base = Base_symbol;
                if ((base->m_f2 & 2) && SC_SIGNED3(base->m_sclass) > 0 && SC_SIGNED3(base->m_sclass) < 4) {
                    Symbol_t* alias = GetLocalStaticAlias(base);
                    if (alias)
                        base = alias;
                }
                base->pushRefdSym(s, (sk_t)SK_REFD_FROM_GLOBAL);
            }
        } else if (Current_function != s) {
            Current_function->pushRefdSym(s, (sk_t)SK_REFD_FROM_FUNCTION);
            return;
        }
    }
    if (Current_function && Current_function != g_symSpecialFn && (s->m_id != 0 || (s->m_f3 & 0x10))
        && ((s->m_kind & 0x1f) == SYMK_OBJECT || s->IsProcedure())) {
        unsigned bLocal = (s->m_f2 >> 1) & 1;
        if ((bLocal == 0 || (SC_SIGNED3(s->m_sclass) > 0 && SC_SIGNED3(s->m_sclass) < 4)) && !s->IsTypedef()
            && UnEvaluatedExpressionDepth < 1) {
            Symbol_t* t = s;
            if (bLocal != 0 && (s->m_sclass & 7) == 1 && g_localsToGlobals) {
                Symbol_t* g = (Symbol_t*)DictValueAtKey(g_localsToGlobals, s);
                if (g)
                    t = g;
            }
            Current_function->pushRefdSym(t, (sk_t)SK_REFD_FROM_FUNCTION);
        }
    }
}

// @ 0x10a35500
// regs: this edi, result esi
class_t Symbol_t::GetFullSclassFromNonTag() const
{
    class_t c;
    c.flags = m_sclass;
    if (!((m_sclass >> 22) & 1)) {
        c.flags &= 0xffbfffff;
        c.seg = 0;
    } else {
        c.flags |= 0x400000;
        c.seg = SegmentInfo();
    }
    c.b11 = (c.b11 & 0xfe) | ((m_kind >> 6) & 1);
    c.attr = AttrDictLookup(this);
    unsigned k = m_kind & 0x1f;
    bool isFn = IS_FNKIND(k);
    c.b10 = (c.b10 & 0xfd) | (((isFn && (m_b2c & 2)) ? 1 : 0) << 1);
    unsigned short align = 0;
    if (m_f2 & 4)
        align = (unsigned short)(unsigned long)DictValueAtKey(g_alignDict, (void*)this);
    c.align = align;
    c.b11 = (c.b11 & 0xfd) | (((isFn && (m_b2d & 1)) ? 1 : 0) << 1);
    c.b11 = (c.b11 & 0xfb) | (((isFn && (m_b2d & 2)) ? 1 : 0) << 2);
    c.b11 = (c.b11 & 0xbf) | (((isFn && (m_b2d & 0x10)) ? 1 : 0) << 6);
    c.b10 = (((isFn && (m_b2c & 0x40)) ? 1 : 0) << 2) | (c.b10 & 0xfa);
    if (IsPerProcessOrAppDomain<1>(!g_fClrAppDomain))
        c.flags2 |= 0x10000;
    else
        c.flags2 &= 0xfffeffff;
    if (IsPerProcessOrAppDomain<0>(g_fClrAppDomain))
        c.flags2 |= 0x8000;
    else
        c.flags2 &= 0xffff7fff;
    c.flags2 |= ((c.flags >> 10) & 1) << 8;
    c.flags2 |= ((c.flags >> 8) & 1) << 12;
    c.flags2 |= ((c.flags >> 9) & 1) << 13;
    c.flags &= 0xfffff8ff;
    return c;
}

// @ 0x10a35730
// regs: this stack?
void Symbol_t::AttachStorageClassToNonTag(class_t const& c)
{
    m_sclass = SclassFromDecl(c.flags, c.flags2);
    m_kind = (m_kind & 0xbf) | ((c.b11 << 6) & 0x40);
    unsigned long old = AttrDictLookup(this);
    unsigned long nw = c.attr;
    if (old != nw && nw != 0) {
        if (!g_attrDict)
            g_attrDict = (SimpleDict_t*)NewAttrDict();
        FindAttrNode(g_attrDict, this)->m_value = nw;
    }
    unsigned k = m_kind & 0x1f;
    bool isFn = IS_FNKIND(k);
    if (isFn)
        m_b2c = (m_b2c & 0xfd) | (((c.b10 >> 1) & 1) << 1);
    if (c.align != 0)
        put_align(c.align);
    if (c.b10 & 4) {
        if (isFn)
            m_b2c |= 0x40;
        else
            error(E(0x9bf), this, GetDeclspecName(0x13));
    }
    if (c.b11 & 2) {
        if (isFn)
            m_b2d |= 1;
        else
            error(E(0x9bf), this, GetDeclspecName(0x18));
    }
    if (c.b11 & 0x40) {
        if (isFn)
            m_b2d |= 0x10;
        else
            error(E(0x9bf), this, GetDeclspecName(0x1d));
    }
    if ((c.b10 & 2) && !isFn)
        error(E(0x9bf), this, GetDeclspecName(0x11));
    if (c.b11 & 4) {
        if (isFn) {
            unsigned short tf = m_type->m_sub->m_flags;
            if (!(tf & 0x100) || ((tf & 0x10f) != 0x106 && (tf & 0x10f) != 0x102))
                error(E(0xa96), this, GetDeclspecName(tf & 0x10f));
            m_b2d |= 2;
        } else {
            error(E(0x9bf), this, GetDeclspecName(0x19));
        }
    }
    unsigned long f2 = c.flags2;
    if (((f2 >> 16) & 1) || ((f2 >> 15) & 1)) {
        int sc = SC_SIGNED3(c.flags);
        k = m_kind & 0x1f;
        if (k == 7 || k == 8 || k == 6 || sc < 1 || sc > 3)
            error(E(0x9c9), this, GetDeclspecName(((f2 >> 16) & 1) | 0x1a));
        if (!((f2 >> 16) & 1)) {
            if (g_fClr) {
                if (!g_golkDict)
                    g_golkDict = (GolkDict_t*)dict_new<GolkImpl_t, 61, 64>(LIFE_0);
                g_golkDict->FindBucket(this, true)->m_value = GOLK_0;
            }
        } else {
            if ((f2 >> 15) & 1)
                error(E(0x954), this);
            if (g_fClr) {
                if (!g_golkDict)
                    g_golkDict = (GolkDict_t*)dict_new<GolkImpl_t, 61, 64>(LIFE_0);
                g_golkDict->FindBucket(this, true)->m_value = GOLK_1;
            }
        }
    }
    if (IsPerProcessOrAppDomain<0>(g_fClrAppDomain) || IsPerProcessOrAppDomain<1>(!g_fClrAppDomain)) {
        int what = 0;
        int wlevel = 0xe;
        int wn;
        if (IsPerProcessOrAppDomain<0>(g_fClrAppDomain)) {
            wn = 0x18a;
            if (c.align != 0)
                what = 0x12;
            if ((c.flags >> 16) & 1)
                what = 7;
            if ((c.flags >> 22) & 1)
                what = 8;
            if ((c.flags >> 17) & 1) {
                what = 6;
                wlevel = 1;
            }
            if ((c.flags >> 15) & 1) {
                what = 5;
                wlevel = 1;
            }
        } else {
            wn = 0x18f;
            if (!g_fClrAppDomain)
                goto skipWarn;
            if (c.align != 0)
                what = 0x12;
            if ((c.flags >> 16) & 1)
                what = 7;
            if ((c.flags >> 17) & 1) {
                what = 6;
                wlevel = 1;
            }
            Type_t const* t = m_type;
            if ((t->m_flags & 0x10f) == 0x103)
                t = t->m_sub->getFirstNonArrayType();
            if (!((t->m_bits >> 5) & 1))
                error(E(0x989), this);
        }
        if (what != 0) {
            g_warningTable->PushState();
            unsigned char lv = g_warningTable->m_levels[(wn >> 1) + 8];
            if ((wn & 1) == 0)
                lv &= 0xf;
            else
                lv >>= 4;
            if (lv == 0)
                g_warningTable->SetWarnLevel(W(wn), (warn_t)wlevel);
            warning(1, W(wn), this, GetDeclspecName(what));
            g_warningTable->PopState();
        }
    }
skipWarn:
    k = m_kind & 0x1f;
    if (IS_FNKIND(k) && (m_type->m_bits & 7) == 5) {
        if (!((c.flags >> 16) & 1)) {
            if ((c.flags >> 17) & 1)
                warning(1, W(0x110), this);
        } else {
            error(E(0xd43), this);
        }
    }
    if (!((c.flags >> 22) & 1) || c.seg == 0)
        m_sclass &= 0xffbfffff;
    else
        SetSegmentInfoForSym(this, c.seg);
    if ((c.flags2 >> 17) & 1) {
        k = m_kind & 0x1f;
        if (!IS_FNKIND(k)) {
            error(E(0x9bf), this, GetDeclspecName(0x1c));
            return;
        }
        m_b2d |= 8;
    }
}

// @ 0x10a35dc0
// regs: this edx
unsigned char Symbol_t::GetBlockScopeLevel() const
{
    if (m_f2 & 2) {
        if ((m_kind & 0x1f) == 0xb)
            return 1;
        for (SymTable_t* t = g_symtab->m_current; t; t = t->m_prev) {
            unsigned char lv = t->m_level;
            if (!(lv == 0 || (lv > 1 && lv < 0xf8)))
                break;
            if (t->m_lexIndex <= m_lexIndex)
                return lv;
        }
    }
    return 0;
}

// @ 0x10a35e10
// (this folded to the LocalStaticAliases global)
template<> Symbol_t* LocalStaticAliasDictV_t::ValueAtKey(Symbol_t* key)
{
    for (AliasBucket_t* b = m_buckets[DICT_HASH(key) % m_nBuckets]; b; b = b->m_next)
        if (b->m_key == key)
            return b->m_value;
    return 0;
}

// @ 0x10a35e50
// regs: this eax, key edx
template<> Symbol_t* SegInfoDict_t::ValueAtKey(unsigned long key)
{
    SegInfoBucket_t* b = FindBucket(key, false);
    return b ? b->m_value : 0;
}

// @ 0x10a35ea0
template<> SegInfoImpl_t* __fastcall dict_new<SegInfoImpl_t, 127, 128>(lifetime_e life)
{
    SegInfoImpl_t* d = (SegInfoImpl_t*)::operator new(sizeof(SegInfoImpl_t), LIFE_0);
    if (d) {
        d->m_nBuckets = 128;
        d->m_life = LIFE_0;
        d->m_buckets = (SegInfoBucket_t**)::operator new(128 * sizeof(void*), LIFE_0);
    }
    return d;
}

// @ 0x10a35ef0
// regs: this eax; key, fCreate on the stack
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
B* ExtensibleDictionaryNoMoveToFront<K, V, B, H>::FindBucket(K key, bool fCreate)
{
    unsigned int h = DICT_HASH(key) & (m_nBuckets - 1);
    B* b = m_buckets[h];
    unsigned int n = 0;
    for (; b; b = b->m_next) {
        ++n;
        if (b->m_key == key)
            break;
    }
    if (!b && fCreate) {
        b = (B*)::operator new(sizeof(B), m_life);
        b->m_key = key;
        b->m_next = m_buckets[h];
        m_buckets[h] = b;
    }
    if (n > 11)
        Grow();
    return b;
}
// @ 0x10a35ef0 (ICF alias: the <Symbol_t*, GlobalObjectLifetimeKind_t> instance)
template SegInfoBucket_t* SegInfoImpl_t::FindBucket(unsigned long, bool);
template GolkBucket_t* GolkImpl_t::FindBucket(Symbol_t*, bool);

// @ 0x10a35f90
template<> GolkImpl_t* __fastcall dict_new<GolkImpl_t, 61, 64>(lifetime_e life)
{
    GolkImpl_t* d = (GolkImpl_t*)::operator new(sizeof(GolkImpl_t), LIFE_0);
    if (d) {
        d->m_nBuckets = 64;
        d->m_life = LIFE_0;
        d->m_buckets = (GolkBucket_t**)::operator new(64 * sizeof(void*), LIFE_0);
    }
    return d;
}

// @ 0x10a35fe0
// regs: this ecx; fDefault on the stack
template<> bool Symbol_t::IsPerProcessOrAppDomain<1>(bool fDefault) const
{
    if (g_fClr && ((m_kind & 0x1f) == SYMK_OBJECT || (m_kind & 0x1f) == 3)
        && (SC_SIGNED3(m_sclass) == 2 || SC_SIGNED3(m_sclass) == 3 || SC_SIGNED3(m_sclass) == 1)) {
        if (g_golkDict) {
            GlobalObjectLifetimeKind_t v;
            if (g_golkDict->ValueAtKey(const_cast<Symbol_t*>(this), &v))
                return v == GOLK_1;
        }
        return fDefault;
    }
    return false;
}

// @ 0x10a36040
// regs: this eax
void Symbol_t::pushRefdSym(Symbol_t* s, sk_t how)
{
    WorkListSymbol* w = new (LIFE_0) WorkListSymbol(s);
    RefNode_t** head;
    if (how == SK_REFD_FROM_FUNCTION)
        head = (RefNode_t**)((char*)m_p28 + 0x10);
    else
        head = (RefNode_t**)&m_p2c;
    RefNode_t* n = (RefNode_t*)::operator new(8, LIFE_0);
    n->m_item = w;
    n->m_next = *head;
    *head = n;
}

// @ 0x10a360a0
// regs: this esi, src edi, cb eax
void Symbol_t::CopyCommon(Symbol_t const* src, unsigned int cb)
{
    memcpy(this, src, cb);
    m_kind &= 0xdf;
    if (src->IsPerProcessOrAppDomain<0>(g_fClrAppDomain)) {
        if (g_fClr) {
            if (!g_golkDict)
                g_golkDict = (GolkDict_t*)dict_new<GolkImpl_t, 61, 64>(LIFE_0);
            g_golkDict->FindBucket(this, true)->m_value = GOLK_0;
        }
    } else if (src->IsPerProcessOrAppDomain<1>(!g_fClrAppDomain) && g_fClr) {
        if (!g_golkDict)
            g_golkDict = (GolkDict_t*)dict_new<GolkImpl_t, 61, 64>(LIFE_0);
        g_golkDict->FindBucket(this, true)->m_value = GOLK_1;
    }
}

// @ 0x10a36130
// regs: this ecx, other eax
bool Type_t::isInfoEquivalent(Type_t const* other) const
{
    s_flist* fa = (s_flist*)other->m_info;
    s_flist* fb = (s_flist*)m_info;
    if (fa == fb)
        return true;
    unsigned short of = other->m_flags;
    if (((of & 0x200) && (m_flags & 0x210)) || ((of & 0x210) && (m_flags & 0x200)))
        return true;
    unsigned short k = of & 0x10f;
    if (k != 0x101 && k != 0x105)
        return false;
    int n = fa->m_count;
    if (n != fb->m_count)
        return false;
    for (int i = 0; i < n; ++i) {
        Type_t const* x = fa->m_formal[i];
        if (x->m_bits & 0x60) {
            Type_t t = *x;
            t.m_bits &= 0xff9f;
            x = hash_type(&t);
        }
        Type_t const* y = fb->m_formal[i];
        if (y->m_bits & 0x60) {
            Type_t t = *y;
            t.m_bits &= 0xff9f;
            y = hash_type(&t);
        }
        if (x != y && !TypesAreEqualFullCheck(x, y))
            return false;
    }
    return true;
}

// @ 0x10a362a0
void Symbol_t::IsNoalias(bool f)
{
    m_b2d ^= (m_b2d ^ (unsigned char)f) & 1;
}

// @ 0x10a362b0
void Symbol_t::IsRestrict(bool f)
{
    m_b2d ^= ((unsigned char)f * 2 ^ m_b2d) & 2;
}

// @ 0x10a362d0
// regs: this esi, list eax
Type_t const* Type_t::updateFormalList(s_flist* fl) const
{
    if (m_info != (void*)fl) {
        s_flist* h = hash_flist(fl);
        if (m_info != (void*)h) {
            Type_t t = *this;
            t.m_info = h;
            return hash_type(&t);
        }
    }
    return this;
}

// @ 0x10a36320
bool __fastcall FSameBT(Type_t const* a, Type_t const* b)
{
    Type_t const* pa = a;
    while (pa->m_flags & 0x100)
        pa = pa->m_sub;
    Type_t const* pb = b;
    while (pb->m_flags & 0x100)
        pb = pb->m_sub;
    if (pa->m_flags == pb->m_flags && pb->isInfoEquivalent(pa))
        return true;
    return false;
}

// @ 0x10a36370
// regs: this ecx, seg eax
void Symbol_t::SegmentInfo(Symbol_t* seg)
{
    if (seg == 0)
        m_sclass &= 0xffbfffff;
    else
        SetSegmentInfoForSym(this, seg);
}

// @ 0x10a36390
Type_t const* Type_t::addBits(unsigned short) const
{
    Type_t const* t = this;
    if (!(m_bits & 0x8000)) {
        Type_t copy = *this;
        copy.m_bits |= 0x8000;
        t = hash_type(&copy);
    }
    return t;
}

// @ 0x10a363e0
// regs: sym eax, seg ecx
void __fastcall AssignUserDefinedSeg(Symbol_t* sym, Symbol_t* seg)
{
    if (seg == 0) {
        if (sym->m_sclass & SC_USERSEG)
            sym->m_sclass &= 0xffbfffff;
    } else if (!((sym->m_sclass >> 22) & 1) || (sym->m_sclass & SC_USERSEG)) {
        SetSegmentInfoForSym(sym, seg);
        sym->m_sclass |= SC_USERSEG;
    }
}
