// gramut.obj: grammar utilities: labels, identifier trees, declarator symbols (Declarator_t::MakeSymbol).
// Status: src/c1/gramut.md.
#include "c1.h"

#define C1_FILE "gramut.c"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };
enum e_token_t { };
enum e_bclass { };
enum NA_TYPE { };
class CAttributeInfo;
class Symbol_t;
class Type_t;
class SBR;
class DLSymbolList_t;
struct s_tree;
struct class_t;
struct ParameterNames_t;

struct Id_t {                                         // identifier table entry
    unsigned char m_unk00[4];
    char* m_name;                                     // +0x04 [C 0x10a29970]
    unsigned int m_flags;                             // +0x08 bit 22: reserved name [C 0x10a56f90]
};
class spId_t {                                        // an Id_t passed by value (on the stack even under /Gr)
public:
    Id_t* m_id;
    operator Id_t*() const { return m_id; }
};

struct class_t {                                      // storage-class / declaration-specifier bits, 0x18 bytes [C 0x10a295e0]
    unsigned int m_w[6];
};
struct declspec_t {
    class_t m_class;                                  // +0x00
    Type_t* m_type;                                   // +0x18 [C 0x10a295e0]
};

class Type_t {                                        // [C 0x10a29be0]
public:
    unsigned short m_flags;                           // +0x00 bit 8: derived (pointer, ref, array); bit 10: has symbol; bit 6: ...
    unsigned short m_unk02;
    Type_t* m_next;                                   // +0x04 (derived-from type; the symbol when bit 10 is set) [C 0x10a29be0]
    void* m_x08;                                      // +0x08
    bool isReference() const;                         // 0x10a2aec0
    unsigned short getQualifiers() const;
    unsigned long getSizeofAllocation() const;
    static Type_t const* __fastcall createType(unsigned short, unsigned short, Symbol_t*);   // 0x10a24680 (SIPBV1@GGPAVSymbol_t@@)
};

class SLSymbolBucket_t {                              // hash-chain link embedded in Symbol_t at +8
public:
    Id_t* m_id;                                       // +0x00
    SLSymbolBucket_t* m_next;                         // +0x04
};
class Symbol_t {                                      // 0x2e+ bytes, size per kind in sizeSymAlloc [C 0x10a2a530]
public:
    unsigned char m_kind;                             // +0x00 low 5 bits: kind (4 tag, 5 enum const, 0xa var, 0xb/0xc param ...); 0x20: queued
    unsigned char m_f1;                               // +0x01 bit 0: defined; bit 1; bit 6; bit 7
    unsigned char m_f2;                               // +0x02 bit 1: has a label number; bit 0
    unsigned char m_f3;                               // +0x03 bit 3 ...
    unsigned char m_f4;                               // +0x04 bit 0, 2, 3 (addressed)
    unsigned char m_f5;
    unsigned char m_unk06[2];
    SLSymbolBucket_t m_bucket;                        // +0x08 id, +0x0c next bucket in the chain (bucket = symbol + 8) [C 0x10a29b10]
    void* m_attrs;                                    // +0x10 list of {kind, next, value}
    unsigned int m_pos;                               // +0x14 position
    Type_t* m_type;                                   // +0x18
    unsigned int m_key;                               // +0x1c low 24 bits: unique key
    unsigned int m_sc;                                // +0x20 low 3 bits: storage class
    Symbol_t* m_x24;                                  // +0x24 (labels: the defining statement) [C 0x10a29970]
    unsigned char m_b28;                              // +0x28
    unsigned char m_tryDepth;                         // +0x29 (labels: try/except/finally nesting) [C 0x10a29b90]
    unsigned char m_b2a, m_b2b;
    unsigned char m_x2c;                              // +0x2c
    unsigned char m_x2d;                              // +0x2d bit 0, 2 (asm label)
    // labels: +0x29 try-nesting depth
    void isAddressed(bool);                           // 0x10a2ae10
    CAttributeInfo* GetCAttributes() const;           // 0x10a2aea0
    void AttachStorageClassToNonTag(class_t const&);  // 0x10a35730
    void put_isDefined(bool);                         // 0x10a252d0
    void SetParameterNames(ParameterNames_t*);        // 0x10a68170
    unsigned short get_align() const;
    void IncrementRefCount();
};

struct ParameterNames_t {                             // count + {id, attributes} per parameter [C 0x10a2a370]
    int m_count;
    struct { Id_t* m_id; CAttributeInfo* m_attr; } m_e[1];
};

struct s_tree {                                       // expression tree node, 0x18 bytes [C 0x10a29aa0]
    unsigned short m_op;                              // +0x00
    unsigned char m_pad02[2];
    unsigned char m_f4;                               // +0x04 bit 1
    unsigned char m_f5;
    unsigned char m_f6;                               // +0x06 low 3 bits: shape; bit 3: error tree
    unsigned char m_pad07;
    Type_t* m_type;                                   // +0x08
    unsigned char m_pad0c[4];
    s_tree* m_kid;                                    // +0x10 (also an __int64 constant value at +0x10)
    unsigned int m_val_hi;
};

class Declarator_t {                                  // 0x40 bytes [C 0x10a2ad20]
public:
    enum DeclaratorKind_t { DK_0 };
    Declarator_t(Id_t*, DeclaratorKind_t);            // 0x10a214c0
    Symbol_t* MakeSymbol(lifetime_e) const;           // 0x10a2a530
    Symbol_t* DeclareSymbol(declspec_t*);             // 0x10a32db0
    bool Redefined(Symbol_t*);
private:
    LTCG_ROOTS;
    void SaveParameterNames(Symbol_t*) const;         // 0x10a2a370
public:
    Id_t* m_id;                                       // +0x00
    unsigned char m_unk04[4];
    CAttributeInfo* m_cattr;                          // +0x08
    struct Declspec_x { unsigned char m_unk[0x18]; ParameterNames_t** m_formals; }* m_x0c;   // +0x0c [C 0x10a2a37c]
    Type_t* m_type;                                   // +0x10
    class_t m_class;                                  // +0x14 (AttachStorageClassToNonTag takes &m_class) [C 0x10a2a837]
    unsigned int m_pos;                               // +0x2c
    int m_kind;                                       // +0x30 1..13
    unsigned short m_tagKind;                         // +0x34
    unsigned char m_b36;                              // +0x36
    unsigned char m_pad37;
    unsigned char m_f38;                              // +0x38 bit 3 defined; bit 4; bit 5; bit 6 ...
    unsigned char m_f39;                              // +0x39 bit 0, 1, 2 ... bit 4
    unsigned char m_pad3a;
    unsigned char m_f3b;                              // +0x3b bit 5
    unsigned char m_pad3c[4];
};

class GrammarTypeBuilder {
public:
    void FinishType();                                // 0x10a45220
};

struct PchC_s {                                       // compiler flags (see p0keys.cpp)
    int m_cbPtr;
    bool m_msExt;                                     // +0x04
    unsigned char m_pad05[0x25 - 5];
    bool m_f25;                                       // +0x25
    bool m_f26;                                       // +0x26
    unsigned char m_pad27[0x3b - 0x27];
    bool m_clr;                                       // +0x3b (/clr)
    bool m_mcpp;                                      // +0x3c
    unsigned char m_pad3d[2];
    bool m_f3f;                                       // +0x3f
};
extern PchC_s PchC;                                   // 0x10a8b2e8

class SymTabScope {                                   // a scope's virtual interface; slot 1 is EnterSymbol, 4 is GetSymbol
public:
    virtual bool HasSymbols() const = 0;
    virtual void EnterSymbol(Symbol_t*) = 0;
    virtual void* SearchScope(Id_t*) const = 0;
    virtual void* SearchScopeForTag(Id_t*) const = 0;
    virtual void* GetSymbol(Id_t*) const = 0;
};
struct SymTabMgr {                                    // 0x10a8a5e0 the symbol table manager (see symtable.cpp)
    SymTabScope* m_global;                            // +0x00
    SymTabScope* m_cur;                               // +0x04
    SymTabScope* m_stack[0x80];                       // +0x08
    unsigned char m_level;                            // +0x208
    unsigned char m_noLookupErrors;                   // +0x209 [C 0x10a2a9f0]
};
extern SymTabMgr* SymTab;                             // 0x10a8a5e0
struct FoundSymbol_t {
    Symbol_t* m_sym;
    void* m_scope;
};

class SBR {
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4(); virtual void v5();
    virtual void v6();
    virtual void ReferenceSymbol(Symbol_t*);          // slot 7 (+0x1c) [C 0x10a2aa60]
    virtual void DefineSymbol(Symbol_t*);             // slot 8 (+0x20) [C 0x10a2a9f0]
};

// other modules' functions used here (addresses in comments)
bool __cdecl warning(int level, WarningNumber, ...);                                       // 0x10a50aa0
void __cdecl errorVA(void*, unsigned int, unsigned int, void*);                            // varargs forwarder [C 0x10a2ac90]
unsigned int __fastcall ZgStorageClass(unsigned int, class_t);                             // 0x10a46310
char* __fastcall RedeemZG(unsigned int);                                                   // 0x10a46920
void __fastcall DeallocZG(unsigned int);                                                   // 0x10a46830
void __fastcall DeallocAllZGbuffs();
int __fastcall CmpCaseIns(char const*, char const*);
void __fastcall LabelToil(s_tree*);
void __fastcall stoil_1(Symbol_t*, Symbol_t*);
s_tree* __fastcall BuildSizetInt(unsigned __int64);
Symbol_t* __fastcall AllocSymbol(unsigned char kind, Id_t* id, lifetime_e life);           // 0x10a213e0
bool __fastcall CheckCAttributeConsistency(Symbol_t*, CAttributeInfo*, CAttributeInfo*);  // 0x10a632f0
void __fastcall ApplyCAttributesToSymbol(CAttributeInfo*, Symbol_t*);                      // 0x10a633e0
unsigned long __fastcall new_key();                                                        // 0x10a05f50
s_tree* __fastcall build_snode(Symbol_t*, bool);
s_tree* __fastcall build_extract(s_tree*);
s_tree* __fastcall NoOpTree();
Type_t* __fastcall hash_type(Type_t*);
unsigned char __fastcall ValueSize(unsigned __int64);
Symbol_t* __fastcall DefinePartialTag(Id_t*, unsigned short, void*, unsigned char);
Id_t* __fastcall GetIdForString(char*);
class DiagnosticState_t {                             // anonymous-namespace class in the original
public:
    static void BeginDiagnostic();
    void EndDiagnostic();
};
extern Id_t* g_ae58;                                  // 0x10a8ae58 the empty-statement id
extern Id_t* g_ae60;                                  // 0x10a8ae60
extern Id_t* g_ae64;                                  // 0x10a8ae64
extern Id_t* g_ae68;                                  // 0x10a8ae68 the abstract-declarator id
extern unsigned int g_af64;                           // 0x10a8af64 next unique number
extern char* g_af68;                                  // 0x10a8af68 next "$S%u" number
extern unsigned int g_af8c;                           // 0x10a8af8c compiler state flags
extern Type_t* g_intType;                                // 0x10a8a584 the int type
extern Type_t* g_labelType;                           // 0x10a8a5bc
struct ManagedState { unsigned char m_pad[8]; bool m_unmanaged; };   // +0x08 [C 0x10a2a500]
extern ManagedState** g_a528;                         // 0x10a8a528
extern bool g_b30d, g_b30e, g_b327;                   // 0x10a8b30d / 30e / 327
extern unsigned int* sizeSymAlloc;                    // 0x10a8a3f0 symbol size per kind
extern char sizeof_bt[];                              // 0x... table of basic-type sizes
extern Symbol_t* Label_ptr;                           // 0x10a8a4ec ?Label_ptr@@3PAVSymbol_t@@A
extern lifetime_e currentTreeLife;                    // 0x10a8a300
extern int zgDepth;                                   // 0x10a8a3c8
extern bool PchFileCreated;                           // 0x10a8bcbb
extern bool PchMustCreate;                            // 0x10a8bccc
extern int iTryBlockLevel, iExceptBlockLevel, iFinallyBlockLevel;   // 0x10a8bd2c / bd30 / bd34
extern int UnEvaluatedExpressionDepth;                // 0x10a8bd44
extern SBR* pSbr;                                     // 0x10a8bdac
extern unsigned char BlockScope;                      // 0x10aa54e2
extern unsigned char SymbolLevel;                     // 0x10aa9d16
extern bool Out_funcdef;                              // 0x10ab1de3
extern char* SourceBrowserExt;                        // 0x10ab5eac
extern char* SourceBrowserNam;                        // 0x10ab5eb0
extern int Nerrors;                                   // 0x10ab5ec0
extern int TagIsInCurrentBlock;                       // 0x10ab5edc
extern int FormalListDepth;                           // 0x10ab5ee0
extern unsigned int g_af90;                           // 0x10a8af90 compiler state flags 2 (bit 16 tested as a byte)
extern enum e_token_t const* const Tokstrings_token;  // 0x10a75868
extern unsigned int const* const Tokstrings_properties;   // 0x10a760f8
class SymbolTableManager_t {                          // see symtable.cpp
public:
    void EnterSymbolInCurrentScope(Symbol_t*) const;  // 0x10a05fe0
};
template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);
template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket { K m_key; DictionaryBucket* m_next; V m_val; };
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront { public: int m_one; int m_n; B** m_buckets; };
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
class Dictionary : public Impl { public: V ValueAtKey(K key); };
typedef DictionaryBucket<Symbol_t*, Symbol_t*, BucketEq<Symbol_t*>, GenericHash> AliasBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, Symbol_t*, AliasBucket_t, GenericHash> AliasDict_t;
extern AliasDict_t* LocalStaticAliases;               // 0x10a8a3ec
extern s_dict_t* g_a644;                              // 0x10a8a644 dictionary of aliases for storage class 1 symbols
extern unsigned int (__fastcall* const AliasHashFns[])(void*);   // 0x10a767c4 (AliasHash, PtrHash, NumericKeyHash)
struct AttrNode_t {                                   // a symbol's attribute list: kind 0xc CAttributeInfo, 0xe parameter names
    int m_kind;
    AttrNode_t* m_next;
    void* m_val;
};
s_tree* __fastcall BuildIdent(Symbol_t*, bool);
inline void* __cdecl operator new(size_t, void* p) { return p; }
/* end local declarations */

#define SYM_OF_BUCKET(b) ((Symbol_t*)((char*)(b) - 8))
#define COPYBIT(dst, mask, val) ((dst) = (unsigned char)(((dst) & ~(mask)) | ((val) ? (mask) : 0)))

static __forceinline void* SymAlloc(lifetime_e life, unsigned int cb)
{
    return HeapManager::ActiveHeaps[life].AllocEven((cb + 3) & ~3u);
}
// the unique-number counter shared by every symbol
#define NEW_UNIQUE_KEY(sym) \
    do { \
        if ((sym)->m_key & 0xffffff) break; \
        if (g_af64 > 0x7ffffffe) fatal((FatalNumber)0x37); \
        (sym)->m_key ^= ((sym)->m_key ^ g_af64++) & 0xffffff; \
    } while (0)

// @ 0x10a295e0
// regs: ds ecx (the ErrorNumber argument is folded to 0x9d1)
void __fastcall ErrorGivenDeclSpec(ErrorNumber n, declspec_t const* ds)
{
    if (!(ds->m_class.m_w[0] & 0x10)) {
        error(n, 0x54, ds->m_type);
        return;
    }
    ++zgDepth;
    unsigned int r = ZgStorageClass(ds->m_class.m_w[5], ds->m_class);
    char* text = RedeemZG(r);
    DeallocZG(r);
    error(n, 0x73, text);
    DeallocAllZGbuffs();
}

// @ 0x10a29660
// regs: tree [esp+4], context ebx
s_tree* __fastcall CheckExpressionForEffect(s_tree* t, e_token_t ctx)
{
    if (!t)
        return 0;
    if (t->m_f6 & 8)
        return t;
    Type_t* ty = t->m_type;
    bool checkUse = false;                            // fall to the "value is unused" checks
    if (ty->m_flags == 0x100c) {
        if (Nerrors == 0 && ctx != (e_token_t)0xe) {
            if (ctx == (e_token_t)0x10) {
                warning(1, (WarningNumber)0x222);
                checkUse = true;
            } else {
                warning(1, (WarningNumber)0x227);
            }
        }
        if (!checkUse && ctx != (e_token_t)0xb9 && ctx != (e_token_t)0x10)
            return t;
        if (!checkUse)
            checkUse = true;
    } else {
        if (ty->m_flags != 0x4106 || ctx == (e_token_t)0xe) {
            if (ctx != (e_token_t)0xb9 && ctx != (e_token_t)0x10)
                return t;
        } else if (ctx != (e_token_t)0x10) {
            warning(1, (WarningNumber)0x226);
            if (ctx != (e_token_t)0xb9 && ctx != (e_token_t)0x10)
                return t;
        } else {
            warning(1, (WarningNumber)0x221);
        }
    }
    int op = (short)t->m_op;
    if ((Tokstrings_properties[op] & 2) && !(t->m_f4 & 2) && !((*(unsigned char*)t->m_type >> 6) & 1)) {
        switch (op) {
        case 3:
        case 0x21:
        no_effect:
            if (ctx == (e_token_t)0x10)
                warning(1, (WarningNumber)0x224);
            else
                warning(1, (WarningNumber)0x22b);
            return t;
        default:
            if (ctx != (e_token_t)0x10) {
                warning(1, (WarningNumber)0x228, op);
                return t;
            }
            warning(1, (WarningNumber)0x223, op);
            break;
        case 0xac: {
            unsigned short q = 0;
            s_tree* p = t;
            do {
                q |= p->m_type->getQualifiers() & 0x40;
                p = p->m_kid;
            } while ((short)p->m_op == 0xac);
            if ((short)p->m_op == 2 && q == 0)
                goto no_effect;
            break;
        }
        case 0xdf:
            if (ctx == (e_token_t)0x10)
                warning(1, (WarningNumber)0x225, 0xdf, 0xe);
            else
                warning(1, (WarningNumber)0x229, 0xdf, 0xe);
            return t;
        }
    }
    return t;
}

// @ 0x10a29910
// regs: sym eax
void __fastcall enter_label(Symbol_t* sym)
{
    sym->m_f2 |= 2;
    NEW_UNIQUE_KEY(sym);
    if (!Label_ptr)
        sym->m_bucket.m_next = 0;
    else
        sym->m_bucket.m_next = &Label_ptr->m_bucket;
    Label_ptr = sym;
}

// @ 0x10a29970
// regs: id edi
Symbol_t* __fastcall get_label(Id_t* id)
{
    Symbol_t* s = Label_ptr;
    while (s && s->m_bucket.m_id != id
           && (s->m_x24 != 0 || !(s->m_x2d & 4) || CmpCaseIns(id->m_name, s->m_bucket.m_id->m_name) != 0)) {
        if (!s->m_bucket.m_next)
            return 0;
        s = SYM_OF_BUCKET(s->m_bucket.m_next);
    }
    return s;
}

// @ 0x10a299c0
Symbol_t* __fastcall DefinePartialLabel(spId_t id)
{
    Symbol_t* s = (Symbol_t*)SymAlloc(LIFE_2, sizeSymAlloc[9]);
    if (s) {
        s->m_kind = (s->m_kind & 0xe9) | 9;
        s->m_bucket.m_id = id.m_id;
        s->m_bucket.m_next = 0;
    }
    s->m_x24 = 0;
    s->m_type = g_labelType;
    return s;
}

// A statement node for a label, from the current tree heap
static __forceinline s_tree* LabelNode(Symbol_t* sym)
{
    s_tree* n = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
    n->m_f6 = 4;
    n->m_op = 2;
    n->m_kid = (s_tree*)sym;
    n->m_type = 0;
    return n;
}

// @ 0x10a29a20
void __fastcall DefineUserLabel(spId_t id)
{
    Symbol_t* s = get_label(id.m_id);
    if (!s) {
        s = DefinePartialLabel(id);
        enter_label(s);
    } else if (s->m_f1 & 1) {
        error((ErrorNumber)0x7fd, id.m_id);
    }
    s->m_pos = *(unsigned int*)&tokenInputStack.m_pos;
    LabelToil(LabelNode(s));
}

// @ 0x10a29aa0
s_tree* __fastcall MakeMyLabel(NA_TYPE x)
{
    Symbol_t* s = (Symbol_t*)SymAlloc(LIFE_2, sizeSymAlloc[9]);
    if (s) {
        s->m_kind = (s->m_kind & 0xe9) | 9;
        s->m_bucket.m_id = 0;
        s->m_bucket.m_next = 0;
    }
    s->m_x24 = (Symbol_t*)x;
    s->m_type = g_intType;
    enter_label(s);
    s_tree* n = (s_tree*)HeapManager::ActiveHeaps[LIFE_2].AllocEven(0x18);
    n->m_kid = (s_tree*)s;
    n->m_f6 = 4;
    n->m_op = 2;
    n->m_type = s->m_type;
    return n;
}

// @ 0x10a29b10
void __fastcall dump_labels()
{
    Symbol_t* s = Label_ptr;
    if (Nerrors == 0) {
        for (; s; s = SYM_OF_BUCKET(s->m_bucket.m_next)) {
            if (!(s->m_f1 & 1) && s->m_x24 == 0) {
                error((ErrorNumber)0x82e, s);
            } else {
                if (!(s->m_f3 & 3) && s->m_bucket.m_id) {
                    DiagnosticState_t ds;
                    DiagnosticState_t::BeginDiagnostic();
                    warning(3, (WarningNumber)0x66, s);
                    ds.EndDiagnostic();
                }
                if (s->m_f1 & 1)
                    stoil_1(s, 0);
            }
            if (!s->m_bucket.m_next) {
                Label_ptr = 0;
                return;
            }
        }
    }
    Label_ptr = 0;
}

// @ 0x10a29b90
void __fastcall EHMarkLabels()
{
    if (Label_ptr) {
        int depth = iTryBlockLevel + iFinallyBlockLevel + iExceptBlockLevel;
        Symbol_t* s = Label_ptr;
        do {
            if (depth <= (int)s->m_tryDepth) {
                if (!(s->m_f1 & 1))
                    --s->m_tryDepth;
                else
                    s->m_x2d |= 1;
            }
        } while (s->m_bucket.m_next && (s = SYM_OF_BUCKET(s->m_bucket.m_next)) != 0);
    }
}

// @ 0x10a29be0
int __fastcall void_ptr(Type_t const* t)
{
    unsigned short fl = t->m_flags;
    if (fl & 0x100) {
        for (;;) {
            t = t->m_next;
            if ((fl & 0x103) != 0x101 || (t->m_flags & 0x100)) {
                fl = t->m_flags;
                if (!(fl & 0x100))
                    return (fl >> 6) & 1;
            } else {
                break;
            }
        }
    }
    return 0;
}

// @ 0x10a29cb0
// regs: ty eax
s_tree* __fastcall size_const(Type_t const* ty);

// @ 0x10a29c20
// regs: t eax
s_tree* __fastcall size_term(s_tree* t)
{
    if ((t->m_f6 & 7) == 4) {
        Symbol_t* sym = (Symbol_t*)t->m_kid;
        unsigned int k = sym->m_kind & 0x1f;
        if (k >= 1 && k <= 0x12 && (sym->m_type->m_flags & 0x103) == 0x101 && t->m_type->m_flags == 0x4106) {
            error((ErrorNumber)0x816, t->m_type);
            return 0;
        }
    } else if ((int)Tokstrings_token[(short)t->m_op] == 0xac && t->m_kid->m_op == 0xdb) {
        error((ErrorNumber)0x816, t->m_type);
        return 0;
    }
    return size_const(t->m_type);
}

// @ 0x10a29cb0
// regs: ty eax
s_tree* __fastcall size_const(Type_t const* ty)
{
    unsigned long cb = ty->getSizeofAllocation();
    if (cb == 0) {
        if (Out_funcdef)
            return 0;
        if (!((ty->m_flags >> 10) & 1))
            warning(1, (WarningNumber)0x22);
        else
            error((ErrorNumber)0x7eb, ty->m_next);
    }
    s_tree* r = BuildSizetInt(cb);
    r->m_f5 = r->m_f5;
    return r;
}

// @ 0x10a29d30
// regs: sym ebx, ty esi
s_tree* __fastcall align_const(Type_t const* ty, Symbol_t* sym)
{
    unsigned int align;
    for (;;) {
        if (sym && (sym->m_kind & 0x1f) == 0xd && sym->m_type && sym->m_type->m_x08)
            sym = (Symbol_t*)sym->m_type->m_x08;
        unsigned short fl = ty->m_flags;
        if (!(fl & 0x100))
            break;
        if ((fl & 0x10f) == 0x103 || (fl & 0x10f) == 0x100) {
            ty = ty->m_next;
            continue;
        }
        align = (ty->getQualifiers() & 0x200) ? 8 : 4;
        goto finish;
    }
    if (ty->m_flags & 0x400) {
        Symbol_t* tag = (ty->m_flags & 0x400) ? (Symbol_t*)ty->m_x08 : 0;
        align = *(unsigned short*)((char*)tag + 0x2c);
        if (tag->get_align() && tag->get_align() > align)
            align = tag->get_align();
    } else if ((ty->m_flags >> 6) & 1) {
        error((ErrorNumber)0xa9a);
        align = 0;
    } else {
        align = sizeof_bt[ty->m_flags & 0xf];
    }
finish:
    if (sym && sym->get_align() && sym->get_align() > align)
        align = sym->get_align();
    s_tree* r = BuildSizetInt(align);
    r->m_f5 = r->m_f5;
    return r;
}

// @ 0x10a29e50
__int64 __fastcall con_e(s_tree* t)
{
    if (!t) {
        error((ErrorNumber)0x808, 0);
        return 0;
    }
    if (!(t->m_f6 & 8)) {
        if ((t->m_f6 & 7) != 3) {
            error((ErrorNumber)0x809, t);
            return 0;
        }
        if (t->m_type->m_flags & 0x210)
            return *(__int64*)&t->m_kid;
        error((ErrorNumber)0x80a, t);
    }
    return 0;
}

// @ 0x10a29eb0
void __fastcall check_empty_decl(declspec_t* ds)
{
    Type_t* ty = ds->m_type;
    if ((ty->m_flags & 0x9f0) == 0) {
        if (ty->m_flags & 0x400) {
            Symbol_t* tag = (Symbol_t*)ty->m_x08;
            if (tag->m_bucket.m_id->m_flags & 0x400000) {
                if (PchC.m_msExt) {
                    warning(2, (WarningNumber)0x5e, ty);
                    return;
                }
                error((ErrorNumber)0x80b, 0x4d, 0x177);
                return;
            }
            if (TagIsInCurrentBlock == 0) {
                g_af8c |= 0x10000;
                void (SymbolTableManager_t::*fp)(Symbol_t*) const = &SymbolTableManager_t::EnterSymbolInCurrentScope;
                Symbol_t* sym = DefinePartialTag(tag->m_bucket.m_id, ty->m_flags, &fp, (unsigned char)ty->m_flags);
                g_af8c &= ~0x10000u;
                if (fp)
                    (((SymbolTableManager_t*)SymTab)->*fp)(sym);
            }
        }
    } else if (!(g_af90 & 0x10000)) {
        if (PchC.m_msExt) {
            ++zgDepth;
            unsigned int r = ZgStorageClass(ds->m_class.m_w[5], ds->m_class);
            char* text = RedeemZG(r);
            DeallocZG(r);
            warning(2, (WarningNumber)0x5b, text, ty);
            DeallocAllZGbuffs();
            return;
        }
        error((ErrorNumber)0x80b, 0x4d, 0x177);
    }
}

// @ 0x10a29fe0
void __fastcall AsmDefineLabel(spId_t id)
{
    bool found = false;
    Symbol_t* s = Label_ptr;
    if (s) {
        do {
            if (s->m_x24 == 0 && CmpCaseIns(id.m_id->m_name, s->m_bucket.m_id->m_name) == 0) {
                s->m_x2d |= 4;
                found = true;
                if (!(s->m_f1 & 1))
                    LabelToil(LabelNode(s));
                else
                    error((ErrorNumber)0x96c, s);
            }
        } while (s->m_bucket.m_next && (s = SYM_OF_BUCKET(s->m_bucket.m_next)) != 0);
        if (found)
            return;
    }
    s = (Symbol_t*)SymAlloc(LIFE_2, sizeSymAlloc[9]);
    if (s) {
        s->m_kind = (s->m_kind & 0xe9) | 9;
        s->m_bucket.m_id = id.m_id;
        s->m_bucket.m_next = 0;
    }
    s->m_x24 = 0;
    s->m_type = g_labelType;
    s->m_x2d |= 4;
    s->m_f2 |= 2;
    NEW_UNIQUE_KEY(s);
    if (!Label_ptr)
        s->m_bucket.m_next = 0;
    else
        s->m_bucket.m_next = &Label_ptr->m_bucket;
    Label_ptr = s;
    LabelToil(LabelNode(s));
}

// @ 0x10a2a150
// regs: mods eax, ty ecx
unsigned short __fastcall CanonModifiers(unsigned short mods, unsigned short ty)
{
    if (Out_funcdef)
        return mods;
    bool isRef = false;
    switch (ty & 0x10f) {
    case 0x101:
    case 0x105:
        isRef = true;
        break;
    case 0x106:
        break;
    default:
        return mods;
    }
    unsigned int m = mods;
    if ((m & 7) == 0) {
        bool toTwo = g_b30e && (!(m & 0x8000) || (ty & 0x10f) == 0x105);
        if (toTwo)
            m |= 2;
        else if (g_b30e && (m & 0x8000))
            m |= 1;
        else if (!g_b30d)
            m |= 1;
        else
            m |= (~(m >> 14) & 2) | 1;
    } else {
        short low = (short)(m & 7);
        if ((low == 3 || low == 2) && (m & 0x8000)) {
            m &= 0xfff9;
            m |= 1;
        }
    }
    if (isRef && (m & 0x8000) && !g_b327 && (m & 7) != 3 && (m & 7) != 1)
        error((ErrorNumber)0x8a9, 0x27, 0xcb);
    return (unsigned short)m;
}

// @ 0x10a2a240
// regs: level ebx
Symbol_t* __fastcall DefaultSymbol(spId_t id, unsigned char level, lifetime_e life)
{
    Symbol_t* s;
    if (level == 0) {
        s = (Symbol_t*)SymAlloc(LIFE_0, sizeSymAlloc[10]);
        if (s) {
            s->m_kind = (s->m_kind & 0xea) | 10;
            s->m_bucket.m_id = id.m_id;
            s->m_bucket.m_next = 0;
        }
        s->m_sc = 1;
    } else {
        s = (Symbol_t*)SymAlloc(LIFE_2, sizeSymAlloc[10]);
        if (s) {
            s->m_kind = (s->m_kind & 0xea) | 10;
            s->m_bucket.m_id = id.m_id;
            s->m_bucket.m_next = 0;
        }
        s->m_sc = 4;
    }
    if (g_af64 > 0x7ffffffe)
        fatal((FatalNumber)0x37);
    s->m_key ^= (s->m_key ^ g_af64++) & 0xffffff;
    s->m_f3 &= 0xfc;
    s->m_type = g_intType;
    SymbolLevel = level;
    if (level == 0)
        SymTab->m_global->EnterSymbol(s);
    else
        SymTab->m_cur->EnterSymbol(s);
    return s;
}

// @ 0x10a2a370
// regs: this eax
void Declarator_t::SaveParameterNames(Symbol_t* sym) const
{
    if (!m_x0c->m_formals)
        return;
    unsigned short fl = *(unsigned short*)((char*)sym->m_type + 2);
    int n = **(int**)((char*)sym->m_type + 8);        // parameter count
    if ((fl >> 14) & 1 || (fl >> 13) & 1 || n == 0)
        return;
    ParameterNames_t* old = 0;
    if (m_kind == 7) {
        for (AttrNode_t* a = (AttrNode_t*)sym->m_attrs; a; a = a->m_next)
            if (a->m_kind == 0xe) {
                old = (ParameterNames_t*)a->m_val;
                break;
            }
    }
    struct Bucket_t { Symbol_t* m_sym; Bucket_t* m_next; void* m_attrs; };
    struct List_t { int m_flags; Bucket_t* m_head; };
    List_t* list = (List_t*)*m_x0c->m_formals;
    unsigned int cb = n * 8 + 4;
    bool any = false;
    ParameterNames_t* pn = old;
    if (!pn)
        pn = (ParameterNames_t*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((cb + 3) & ~3u);
    pn->m_count = n;
    Bucket_t* b = list ? list->m_head : 0;
    int i = 0;
    for (; b; b = b->m_next) {
        Symbol_t* p = SYM_OF_BUCKET((SLSymbolBucket_t*)b);
        if ((p->m_kind & 0x1f) == 0xb || (p->m_kind & 0x1f) == 0xc) {
            Id_t* id = (Id_t*)b->m_sym;
            if (id == g_ae60 || id == g_ae64)
                id = 0;
            else if (id && PchC.m_clr)
                any = true;
            pn->m_e[i].m_id = id;
            for (AttrNode_t* a = (AttrNode_t*)b->m_attrs; a; a = a->m_next) {
                if (a->m_kind == 0xc) {
                    if (a->m_val) {
                        any = true;
                        if (old)
                            CheckCAttributeConsistency((Symbol_t*)pn->m_e[i].m_attr, (CAttributeInfo*)sym, (CAttributeInfo*)sym);
                        pn->m_e[i].m_attr = (CAttributeInfo*)a->m_val;
                    }
                    break;
                }
            }
            ++i;
        }
    }
    if (!old && any) {
        void* copy = HeapManager::ActiveHeaps[LIFE_0].AllocEven(cb);
        memcpy(copy, pn, cb);
        sym->SetParameterNames((ParameterNames_t*)copy);
    }
}

// @ 0x10a2a500
void __fastcall MakeFunctionUnmanagedIfNeeded(Symbol_t* sym)
{
    if (PchC.m_clr && ((*g_a528)->m_unmanaged || *(short*)((char*)sym->m_type + 2) < 0))
        sym->m_x2c |= 0x20;
}

// @ 0x10a2a530
// regs: this ebp
Symbol_t* Declarator_t::MakeSymbol(lifetime_e life) const
{
    if ((unsigned int)life == 0xffffffff)
        life = BlockScope ? LIFE_2 : LIFE_0;
    Symbol_t* s;
    switch (m_kind) {
    case 1:
    case 2: {
        unsigned char kind = 2;
        if (m_kind == 2)
            kind = ((m_class.m_w[0] & 7) == 7) ? 0xa : 3;
        s = AllocSymbol(kind, m_id, life);
        if (m_kind == 2) {
            COPYBIT(s->m_f4, 4, m_f38 & 0x20);
            COPYBIT(s->m_f1, 0x20, m_f39 & 2);
            COPYBIT(s->m_f4, 1, m_f39 & 1);
            s->m_type = m_type;
        } else {
            s->m_tryDepth = m_b36;
            s->m_type = m_type;
        }
        break;
    }
    case 3: {
        int sc = ((int)m_class.m_w[0] << 29) >> 29;
        if ((sc > 0 && sc < 4) || sc == -1)
            life = LIFE_0;
        s = AllocSymbol(10, m_id, life);
        s->m_type = m_type;
        COPYBIT(s->m_f4, 4, m_f38 & 0x20);
        COPYBIT(s->m_f1, 0x20, m_f39 & 2);
        COPYBIT(s->m_f4, 1, m_f39 & 1);
        break;
    }
    case 4:
        life = (lifetime_e)((FormalListDepth < 1) + 2);
        s = AllocSymbol(0xd, m_id, life);
        s->m_type = m_type;
        COPYBIT(s->m_f4, 4, m_f38 & 0x20);
        COPYBIT(s->m_f1, 0x20, m_f39 & 2);
        COPYBIT(s->m_f4, 1, m_f39 & 1);
        break;
    case 5:
        s = AllocSymbol(0xb, m_id, life);
        s->m_type = m_type;
        ApplyCAttributesToSymbol(m_cattr, s);
        break;
    case 6:
        s = AllocSymbol(0xc, m_id, life);
        s->m_type = m_type;
        ApplyCAttributesToSymbol(m_cattr, s);
        break;
    case 7:
        s = AllocSymbol(7, m_id, LIFE_0);
        s->m_type = m_type;
        COPYBIT(s->m_x2c, 1, (m_f39 >> 4) & 1);
        ApplyCAttributesToSymbol(m_cattr, s);
        MakeFunctionUnmanagedIfNeeded(s);
        break;
    case 9:
        s = AllocSymbol(5, m_id, LIFE_0);
        s->m_type = m_type;
        break;
    case 13: {
        s = AllocSymbol(4, m_id, LIFE_0);
        s->m_pos = m_pos;
        unsigned short tk = m_tagKind;
        if (tk == 0x405 || tk == 0x203 || (tk >= 0x401 && tk <= 0x403) || tk == 0x1002)
            s->m_type = (Type_t*)Type_t::createType(0, tk, s);
        if (m_tagKind & 0x200)
            *(s_dict_t**)((char*)s + 0x30) = DictNew(4, LIFE_0, fnAliasHash, fnAliasEq, true, true);
        COPYBIT(s->m_f1, 4, m_f39 & 4);
        s->put_isDefined((m_f38 >> 3) & 1);
        COPYBIT(s->m_f1, 2, (m_f38 >> 4) & 1);
        COPYBIT(s->m_f1, 0x40, (m_f38 >> 5) & 1);
        s->m_key ^= (s->m_key ^ new_key()) & 0xffffff;
        return s;
    }
    default: {                                        // kinds 8, 10, 11, 12: a bare symbol of kind 1
        s = (Symbol_t*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((sizeSymAlloc[1] + 3) & ~3u);
        if (s) {
            s->m_kind = (s->m_kind & 0xe1) | 1;
            s->m_bucket.m_id = m_id;
            s->m_bucket.m_next = 0;
        }
        s->m_type = m_type;
        break;
    }
    }
    s->AttachStorageClassToNonTag(m_class);
    COPYBIT(s->m_f1, 4, m_f39 & 4);
    unsigned char defd = (m_f38 >> 3) & 1;
    COPYBIT(s->m_f1, 1, defd);
    if (PchMustCreate && !PchFileCreated)
        s->m_f1 = (s->m_f1 & 0x7f) | (defd << 7);
    COPYBIT(s->m_f3, 8, m_f38 & 4);
    COPYBIT(s->m_f2, 2, (m_f3b >> 5) & 1);
    COPYBIT(s->m_f1, 2, (m_f38 >> 4) & 1);
    COPYBIT(s->m_f1, 0x40, (m_f38 >> 5) & 1);
    NEW_UNIQUE_KEY(s);
    s->m_pos = m_pos;
    if (life == LIFE_0 && !(m_f38 & 0x20) && (m_kind == 7 || m_kind == 8))
        SaveParameterNames(s);
    return s;
}

// @ 0x10a2a970
Symbol_t* __fastcall MakeAbstractSymbol()
{
    Id_t* id = g_ae68;
    lifetime_e life = (lifetime_e)((FormalListDepth < 1) + 2);
    Symbol_t* s = (Symbol_t*)SymAlloc(life, sizeSymAlloc[13]);
    if (s) {
        s->m_kind = (s->m_kind & 0xed) | 0xd;
        s->m_bucket.m_id = id;
        s->m_bucket.m_next = 0;
        s->m_type = (Type_t*)HeapManager::ActiveHeaps[life].AllocEven(0x14);
        return s;
    }
    s->m_type = (Type_t*)HeapManager::ActiveHeaps[life].AllocEven(0x14);
    return 0;
}

// @ 0x10a2a9f0
Symbol_t* __fastcall IdentifierNotFound(spId_t id)
{
    if (SymTab->m_noLookupErrors)
        return 0;
    error((ErrorNumber)0x811, id.m_id);
    spId_t again = id;
    Symbol_t* s = DefaultSymbol(again, BlockScope, LIFE_0);
    if (SourceBrowserNam && (SymbolLevel == 0 || SourceBrowserExt))
        pSbr->DefineSymbol(s);
    s->m_f2 |= 1;
    return s;
}

// @ 0x10a2aa60
s_tree* __fastcall ident(spId_t id)
{
    SymTabMgr* tab = SymTab;
    unsigned char lvl = tab->m_level;
    Symbol_t* sym = 0;
    for (;;) {
        FoundSymbol_t* f = (FoundSymbol_t*)tab->m_stack[lvl]->GetSymbol(id.m_id);
        if (f) {
            sym = f->m_sym;
            break;
        }
        if (lvl == 0)
            break;
        --lvl;
    }
    if (!sym) {
        if (id.m_id == g_ae58)
            return NoOpTree();
        sym = IdentifierNotFound(id);
        if (!sym) {
            sym = DefaultSymbol(id, BlockScope, LIFE_0);
            sym->m_f2 |= 1;
        }
    }
    if (SourceBrowserNam && (SymbolLevel == 0 || SourceBrowserExt))
        pSbr->ReferenceSymbol(sym);
    return BuildIdent(sym, false);
}

// @ 0x10a2ab10
// regs: sym ebx
s_tree* __fastcall TreeAMoe(Symbol_t* sym)
{
    s_tree* n = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
    n->m_f6 = 3;
    n->m_op = 0x21;
    *(unsigned __int64*)&n->m_kid = *(unsigned __int64*)&sym->m_x24;   // the enumerator's value
    n->m_type = g_intType;
    unsigned char sz = ValueSize(*(unsigned __int64*)&n->m_kid);
    n->m_f5 = (n->m_f5 ^ ((sz << 1) ^ n->m_f5) & 0xe);
    sym->IncrementRefCount();
    sym->IncrementRefCount();
    return n;
}

// @ 0x10a2abb0
s_tree* __fastcall BuildIdent(Symbol_t* sym, bool b)
{
    if ((sym->m_kind & 0x1f) == 5)
        return TreeAMoe(sym);
    if ((sym->m_sc & 7) == 5 && (sym->m_f4 & 4) && UnEvaluatedExpressionDepth < 1)
        error((ErrorNumber)0x837, 0xc);
    s_tree* t = build_snode(sym, b);
    if (!t)
        return 0;
    unsigned int k = sym->m_kind & 0x1f;
    if (k == 7 || k == 8 || k == 6) {
        t->m_type = hash_type((Type_t*)(*(unsigned char*)((char*)sym->m_type + 2) & 0x1f));
        sym->isAddressed(b);
    } else if (!(sym->m_f4 & 4)) {
        return build_extract(t);
    }
    return t;
}

// @ 0x10a2ac90
// regs: w eax
void __cdecl ExtensionUse(WarningNumber w, ErrorNumber e, ...)
{
    if (PchC.m_msExt) {
        warning(4, w);
        return;
    }
    errorVA(&e, *(unsigned int*)&tokenInputStack.m_pos, *(unsigned int*)&tokenInputStack.m_pos, &e);
}

// @ 0x10a2acd0
Id_t* __fastcall crUniqueId()
{
    char name[32];
    sprintf_s(name, sizeof name, "$S%u", (unsigned int)(size_t)g_af68++);
    return GetIdForString(name);
}

// @ 0x10a2ad20
Symbol_t* __fastcall CreateInternalVariable(e_bclass bclass, Type_t const* ty, bool flag)
{
    unsigned int sc = 0xfffffffc;
    Declarator_t* d = (Declarator_t*)HeapManager::ActiveHeaps[LIFE_3].AllocEven(0x40);
    if (d)
        new (d) Declarator_t(crUniqueId(), (Declarator_t::DeclaratorKind_t)10);   // kind passed in esi [I]
    if ((g_af8c & 0x10) || BlockScope == 0)
        sc = 3;
    d->m_f38 |= 0x20;
    unsigned int spec[0x12];                          // a declspec_t built on the stack, 0x48 bytes
    memset(spec, 0, sizeof spec);
    spec[0] = (unsigned int)ty;
    ((GrammarTypeBuilder*)spec)->FinishType();
    unsigned int keep = d->m_class.m_w[5];
    d->m_class.m_w[0] = sc & 7;
    d->m_class.m_w[1] = 0;
    *(void**)&d->m_x0c = spec;
    d->m_class.m_w[2] = 0;
    d->m_class.m_w[3] = 0;
    d->m_class.m_w[4] = 0;
    d->m_class.m_w[5] = 0;
    d->m_class.m_w[5] |= keep;
    return d->DeclareSymbol((declspec_t*)spec);
}

// @ 0x10a2ae10
// regs: this eax
void Symbol_t::isAddressed(bool b)
{
    m_f4 |= 8;
    if (m_f2 & 2) {
        if (!LocalStaticAliases || (m_sc & 7) != 3) {
            if ((m_sc & 7) == 1 && g_a644) {
                unsigned int h = AliasHashFns[g_a644->hash](this) % g_a644->nBuckets;
                Assoc_t* a = DictFindAssoc(g_a644, this, h);
                if (a && a->value)
                    ((Symbol_t*)a->value)->m_f4 |= 8;
            }
        } else if ((m_kind & 0x1f) == 0xa && !(m_f3 & 0x10)) {
            Symbol_t* alias = ((Dictionary<Symbol_t*, Symbol_t*, AliasBucket_t, GenericHash, AliasDict_t>*)LocalStaticAliases)->ValueAtKey(this);
            if (alias)
                alias->m_f4 |= 8;
        }
    }
}

// @ 0x10a2aea0
// regs: this eax
CAttributeInfo* Symbol_t::GetCAttributes() const
{
    AttrNode_t* a = (AttrNode_t*)m_attrs;
    for (; a; a = a->m_next)
        if (a->m_kind == 0xc)
            return (CAttributeInfo*)a->m_val;
    return 0;
}

// @ 0x10a2aec0
// regs: this eax
bool Type_t::isReference() const
{
    return (m_flags & 0x100) && (m_flags & 0x10f) == 0x100;
}
