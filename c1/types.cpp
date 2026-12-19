// types.obj: the front end's type objects. Types are hash-consed into a 4096-bucket table (hash_type), function
// parameter lists likewise (hash_flist); the Type_t methods build a new type from an old one and intern it. Also the
// "same type" comparisons (isSameTypeAs and friends), alignment checks on formals, and MimicSimpleTypedef.
// Status: src/c1/types.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

#define C1_FILE "types.c"

class Symbol_t;
class Type_t;
struct Id_t;
union u_ivalue;
class DLSymbolList_t;
struct s_flist;
class GrammarTypeBuilder;

// ---------------------------------------------------------------------------------------------------- globals
struct PchS_s {                                      // only the bytes read here
    unsigned char m_unk00[0xf0];
};
struct PchC_s {                                      // only the bytes read here
    unsigned char m_unk00[4];
    bool m_fCplusplus;                               // +0x04 DAT_10a8b2ec
    unsigned char m_unk05[3];
    bool m_f08;                                      // +0x08 DAT_10a8b2f0
    unsigned char m_unk09[0x0b];
    bool m_fZeroTypeAux;                             // +0x14 hash_type zeroes the new entry's last dword
    unsigned char m_unk15[0x25];
    bool m_f3a;
    bool m_fVoidFuncret;                             // +0x3b get_funcret: f() has kind 5 when set
};
extern PchC_s PchC;                                                                 // 0x10a8b2e8
extern Symbol_t* Current_function;                                                  // 0x10ab5f40
extern int SizeOfDefaultPtr;                                                        // 0x10ab6438
extern bool fPtr64;                                                                 // 0x10a8bc88 (name ours)
extern class TokenStreamStack tokenInputStack;                                      // 0x10abb560

enum ErrorTypes {
    ERR_MODS_REPEATED = 0x8f1, ERR_CONFLICT_CALLCONV = 0x867, ERR_SEGMENT_MISMATCH = 0x891,
    ERR_FUNCRET_QUAL = 0x9bd, ERR_DECLSPEC_ALIGN = 0xa9e, ERR_FORMAL_ALIGN = 0xa9f, ERR_VOID_PARAM = 0xb2c
};
void __cdecl error(ErrorNumber, ...);                                               // 0x10a50590
bool __cdecl warning(int level, int number, ...);                                   // 0x10a50aa0
#define ERRN(n) ((ErrorNumber)(n))

// ---- symbols and types (only the fields touched here)
struct DLLink {                                      // the list link inside a Symbol_t (+0x08)
    void* m_a;                                       // +0x00
    DLLink* m_next;                                  // +0x04 the next symbol's link
};
class Symbol_t {
public:
    unsigned char m_kind : 5;                        // +0x00 (0xb/0xc: formal parameters)
    unsigned char m_bits0 : 3;
    unsigned char m_b1;
    unsigned char m_b2;                              // +0x02 bit 0: reported; bit 2: has an alignment entry
    unsigned char m_b3;
    unsigned long m_f4;
    DLLink m_link;                                   // +0x08
    unsigned long m_f10, m_f14;
    Type_t const* m_type;                            // +0x18
    unsigned long m_key;                             // +0x1c low 24 bits: key into the alignment/segment tables
    unsigned long m_flags20;                         // +0x20 bit 22: has segment info; bit 23: segment done
    unsigned long m_size;                            // +0x24 (tags)
    unsigned short get_align() const;                // 0x10a251c0
    unsigned char m_pad28[0x28];                     // (the symbol is bigger; only these fields matter)
};
inline Symbol_t* SymOfLink(DLLink* l) { return (Symbol_t*)((char*)l - offsetof(Symbol_t, m_link)); }

class DLSymbolList_t {                               // doubly linked list of symbols
public:
    void* m_tail;                                    // +0x00
    DLLink* m_head;                                  // +0x04
};

class Type_t {                                       // 0x14 bytes, interned by hash_type (the first 0x10 bytes are the key)
public:
    unsigned short m_code;                           // +0x00 low 4 bits basic type; 0x100 derived; 0x400 tagged; 0x103 array, 0x102 pointer, 0x106 function
    unsigned short m_quals;                          // +0x02 low 3 bits calling convention; 0x5e0 qualifiers; 0x2000 / 0x4000 / 0x8000 flags
    Type_t const* m_base;                            // +0x04 pointed-to / element / return type
    union {
        Symbol_t* m_tag;                             // +0x08 tagged types
        s_flist* m_formals;                          // +0x08 functions
        unsigned long m_aux;                         // +0x08 arrays: element count, based pointers: symbol
    };
    unsigned long m_c;                               // +0x0c
    unsigned long m_d;                               // +0x10 not part of the key

    unsigned long getSizeofBasicType() const;                                               // 0x10a43430
    Type_t const* getTypeDecayArrayToPointer() const;                                       // 0x10a43f50
    Type_t const* SubstituteCallingConvention(unsigned short cc) const;                     // 0x10a43f90
    Type_t const* AddProperty(unsigned short) const;                                        // 0x10a43fe0
    Type_t const* getTypeAddQualifiers(unsigned short q) const;                             // 0x10a44030
    Type_t const* getTypePointerTo(unsigned short q) const;                                 // 0x10a440d0
    Type_t const* getTypeSansTopQualifiers() const;                                         // 0x10a44160
    bool sameIndirectionAs(Type_t const* other) const;                                      // 0x10a441b0
    bool isSameArrayAs(Type_t const* other, unsigned int flags) const;                      // 0x10a44320
    bool isSameFunctionAs(Type_t const* other, unsigned int flags) const;                   // 0x10a443b0
    bool isSameTypeAs(Type_t const* other, unsigned int flags) const;                       // 0x10a44400
    Type_t const* ReplaceElaborationItem(Type_t const* from, Type_t const* to) const;       // 0x10a44650
    void SetFunctionInfo(DLSymbolList_t* formals, int kind);                                // 0x10a44800
    // elsewhere
    Type_t const* getFirstNonArrayType() const;                                             // 0x10a05e40
    unsigned short getQualifiers() const;                                                   // 0x10a05e10
    Type_t const* getMostBasicType() const;                                                 // 0x10a05e80
    Symbol_t* getCSUTag() const;                                                            // 0x10a05fa0
    Symbol_t* getUDTTag() const;                                                            // 0x10a265b0
    Type_t const* addQualifiers(unsigned short q) const;                                    // 0x10a21450
    bool isInfoEquivalent(Type_t const* other) const;                                       // 0x10a36130
    bool isBased() const;                                                                   // 0x10a218b0
};

struct s_flist {                                     // a parameter-type list, interned by hash_flist
    int m_count;                                     // +0x00
    unsigned int m_f4;                               // +0x04
    Type_t const* m_types[1];                        // +0x08
};

struct s_tree;
struct TypeEntry_t : public SAClass<TypeEntry_t, 1> {  // 0x18 bytes: a bucket link and the type
    TypeEntry_t* m_next;                             // +0x00
    Type_t m_type;                                   // +0x04
};
C1_SIZE(TypeEntry_t, 0x18);

// ---- the grammar's type builder (declared in grammar.obj)
class GTBFormalList {                                // 0x0c bytes
public:
    enum FormalListKind_e { FLK_Unprototyped = 1, FLK_Ellipsis = 5, FLK_Prototype = 6 };
    int m_formals;                                   // +0x00
    FormalListKind_e m_kind;                         // +0x04
    bool m_fOpen;                                    // +0x08
};
class GrammarTypeBuilder {                           // 0x48 bytes
public:
    Type_t const* m_type;                             // +0x00 (get_funcret: the return type)
    unsigned char m_pad04[8];
    unsigned long m_mods;                            // +0x0c
    unsigned long m_f10;                             // +0x10
    unsigned char m_pad14[0x24];
    Type_t const* m_result;                          // +0x38 FinishType's result
    unsigned char m_flags3c;                         // +0x3c bit 0: error
    unsigned char m_pad3d[0x0b];
    void FinishType();                                                                      // 0x10a45220
    void AddFunctionReturning(GTBFormalList* formals);                                      // 0x10a44b90
};
C1_SIZE(GrammarTypeBuilder, 0x48);
struct class_t { unsigned int m_w[6]; };
struct declspec_t {                                  // 0x24 bytes
    class_t cls;
    Type_t const* type;
    Symbol_t* m_deferArg;
    void* m_deferFn;
};
class Declarator_t {                                 // 0x40 bytes
public:
    Id_t* m_id;                                      // +0x00
    unsigned long m_f04;
    unsigned long m_f08;                             // +0x08
    GrammarTypeBuilder* m_gtb;                       // +0x0c
    unsigned long m_f10;
    class_t m_class;                                 // +0x14
    unsigned long m_pos;                             // +0x2c
    int m_kind;                                      // +0x30
    unsigned char m_pad34[7];
    unsigned char m_flags3b;                         // +0x3b bit 5: declared inside a function
    unsigned long m_pad3c;
    Symbol_t* DeclareSymbol(declspec_t* ds);                                                // 0x10a32db0
};
C1_SIZE(Declarator_t, 0x40);
struct SymScope {
    virtual void v0();
    virtual void v1();
    virtual Symbol_t** LookupSym(Id_t* id);          // slot 2
};
class SymbolTableManager_t {
public:
    SymScope* m_scope;                               // +0x00
    SymScope* m_cur;                                 // +0x04
};
extern SymbolTableManager_t* pSymTab;                                               // 0x10a8a5e0
class spId_t { public: Id_t* m_id; };

// other modules
unsigned short __fastcall CanonModifiers(unsigned short, unsigned short);           // 0x10a2a150
void __fastcall SetSegmentInfoForSym(Symbol_t*, Symbol_t*);                         // 0x10a35110
Symbol_t* __fastcall DictSegmentSymAtKey(unsigned long key);                        // Dictionary<unsigned long, Symbol_t*>::ValueAtKey of the object at 0x10a8ad3c (0x10a35e50)
typedef unsigned int (__fastcall* PFNHASH)(void*);
static PFNHASH const HashFns[3] = { AliasHash, PtrHash, NumericKeyHash };           // 0x10a767c4
extern s_dict_t* AlignmentDict;                                                     // 0x10a8ad58
extern Type_t const* gTypeVoid;                                                     // 0x10a8a5c0
extern Symbol_t* gSymFormal0;                                                       // 0x10a8aee0..0x10a8aeec: four symbols of the 4-register aligned formals
extern Symbol_t* gSymFormal1;
extern Symbol_t* gSymFormal2;
extern Symbol_t* gSymFormal3;
extern Symbol_t* gSymEllipsisFormal;                                                // 0x10a8ae64
extern signed char sizeof_bt[16];                                                   // 0x10a7524c

Type_t const* __fastcall hash_type(Type_t*);
s_flist* __fastcall hash_flist(s_flist*);
bool __fastcall TypesAreEqualFullCheck(Type_t const* const, Type_t const* const);
void __fastcall CheckAlignmentOfFormal(Symbol_t*);
void __fastcall CheckAlignmentOfFormal(Symbol_t*, int*, int*);
s_flist* __fastcall create_flist(DLSymbolList_t*, unsigned short*, GTBFormalList::FormalListKind_e);
s_flist* __fastcall crVoidList();
// the interning tables (allocated by InitTypes)
static TypeEntry_t** TypeHashTable;                                                 // 0x10a8af58 (0x1000 buckets)
static s_flist** FlistHashTable;                                                    // 0x10a8a510 (0x400 buckets)
static void* g_pad8a518;                                                            // 0x10a8a518 (0x1000 bytes, owned elsewhere)
static s_flist* g_pVoidFlist;                                                       // 0x10a8a64c
static s_flist* g_pVoidFlistKR;                                                     // 0x10a8a650 (name ours: the 1-void variant)
static s_flist* g_pEmptyFlist;                                                      // 0x10a8a654

// the two tables behind isSameTypeAs' dispatch: rows of {code, class}
struct TypeClassRow { int m_key; unsigned char m_class; unsigned char m_pad[3]; };
extern TypeClassRow g_basicClassRows[];                                             // 0x10a8ca40
extern TypeClassRow g_derivedClassRows[];                                           // 0x10a8ca88
static unsigned char g_basicClass[256];                                             // 0x10ab62a0 (index: code >> 5 & 0xf7)
static unsigned char g_derivedClass[0x110];                                         // 0x10ab6328 (index: code & 0x10f)

static __forceinline unsigned int TypeClassOf(unsigned short code)
{
    if (code == 0x100d || code == 0x100c || code == 0x100e)
        return 0;
    if (code & 0x100)
        return g_derivedClass[code & 0x10f];
    return g_basicClass[(code >> 5) & 0xf7];
}

// ---------------------------------------------------------------------------------------------------- functions

// @ 0x10a433d0
void __fastcall InitTypes()
{
    TypeHashTable = (TypeEntry_t**)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0x4000);
    g_pad8a518 = HeapManager::ActiveHeaps[LIFE_1].AllocEven(0x1000);
    FlistHashTable = (s_flist**)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0x1000);
    SizeOfDefaultPtr = (fPtr64 ? 4 : 0) + 4;
}

// @ 0x10a43430
// regs: this edx
unsigned long Type_t::getSizeofBasicType() const
{
    unsigned int c = m_code;
    if (c & 0xa30)
        return (int)sizeof_bt[c & 0xf];
    if ((c & 0x10f) == 0x103 || (c & 0x10f) == 0x102 || (c & 0x10f) == 0x106 || ((c & 0x100) && (c & 0x10f) == 0x100))
        return (-(unsigned int)((m_quals & 0x200) != 0) & 4) + 4;
    if (!(c & 0x400))
        return 0;
    Symbol_t* tag = m_tag;
    if (tag->m_kind == 4) {
        if (tag->m_size == 0)
            return 0;
        unsigned long size = tag->m_size;
        if (tag->get_align() < size)
            return size;
        return tag->get_align();
    }
    return getCSUTag()->m_size;
}

// @ 0x10a43520
// regs: a in eax, b on the stack (ret 4)
unsigned int __fastcall check_mods(unsigned int a, unsigned int b)
{
    if (b & a & 0x7e0) {
        if (PchC.m_fCplusplus)
            warning(1, 0x72);
        else
            error(ERRN(ERR_MODS_REPEATED));
    }
    if (((b ^ a) & 0x18) && (a & 8) && (b & 8))
        error(ERRN(ERR_MODS_REPEATED));
    if (((unsigned short)a & 7) != ((unsigned short)b & 7) && (a & 7) && (b & 7)) {
        error(ERRN(ERR_CONFLICT_CALLCONV));
        a &= ~7u;
    }
    return a | b;
}

// @ 0x10a435b0
Type_t const* __fastcall yyCookType(unsigned short bt, unsigned short mods)
{
    unsigned int t = bt;
    if ((bt & 0x1fff) == 0x11) {
        if (PchC.m_fCplusplus && PchC.m_f08 && !(bt & 0x2000))
            t |= 0x4000;
    } else if ((bt & 0x1fff) == 0) {
        t |= 0x13;
    }
    if ((t & 0x6000) && (PchC.m_fCplusplus || (t & 0x1fff) != 0x11))
        t = 0;
    Type_t key;
    key.m_code = (unsigned short)t;
    key.m_quals = mods;
    key.m_base = 0;
    key.m_aux = 0;
    key.m_c = 0;
    key.m_d = 0;
    return hash_type(&key);
}

// @ 0x10a43640
// regs: the key on the stack (ret 4)
Type_t const* __fastcall hash_type(Type_t* key)
{
    unsigned int h = 0xb170a1bf;
    unsigned int const* w = (unsigned int const*)key;
    for (int i = 0; i < 4; i++) {
        h = (w[i] + h) * 0x401;
        h ^= h >> 6;
    }
    h = (h * 0x19660d + 0x3c6ef35f) & 0xfff;
    TypeEntry_t** bucket = &TypeHashTable[h];
    TypeEntry_t** prev = bucket;
    for (TypeEntry_t* e = *bucket; e; prev = &e->m_next, e = e->m_next) {
        if (memcmp(&e->m_type, key, 0x10) == 0) {
            *prev = e->m_next;
            e->m_next = *bucket;
            *bucket = e;
            return &e->m_type;
        }
    }
    TypeEntry_t* e = new (LIFE_0) TypeEntry_t;
    if (e) {
        e->m_next = *bucket;
        e->m_type = *key;
    }
    *bucket = e;
    if (PchC.m_fZeroTypeAux)
        e->m_type.m_d = 0;
    return &e->m_type;
}

// @ 0x10a43810
// regs: mods ebx; (ret type, fRestrict) on the stack (ret 8)
Type_t const* __fastcall get_funcret(unsigned short mods, Type_t const* ret, bool fNoVoid)
{
    GTBFormalList::FormalListKind_e kind = GTBFormalList::FLK_Unprototyped;
    if (PchC.m_fVoidFuncret && !fNoVoid)
        kind = GTBFormalList::FLK_Ellipsis;
    GrammarTypeBuilder gtb;
    memset(&gtb, 0, sizeof(gtb));
    gtb.m_type = ret;
    GTBFormalList* fl = (GTBFormalList*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0xc);
    if (fl) {
        fl->m_kind = kind;
        fl->m_fOpen = false;
        fl->m_formals = 0;
    }
    gtb.AddFunctionReturning(fl);
    gtb.m_mods = mods;
    if (mods & 8) {
        error(ERRN(ERR_FUNCRET_QUAL));
        gtb.m_flags3c |= 1;
    }
    gtb.m_f10 = 0;
    gtb.FinishType();
    return gtb.m_result;
}

// @ 0x10a438b0
// regs: eax, edx; the key is the fourth argument (ret 8): every caller's other arguments are dead here
Type_t const* __fastcall fix_indir(Type_t const* t, unsigned short a, unsigned short b, u_ivalue const* key)
{
    return hash_type((Type_t*)key);
}

// @ 0x10a438f0
Type_t const* __fastcall ChangeFabPFunc(Type_t const* t, int fab)
{
    return hash_type((Type_t*)t->m_base);
}

// @ 0x10a43940
Type_t const* __fastcall pTypeAddPFunc(Type_t const* t)
{
    CanonModifiers(0x4106, 0);
    return hash_type(0);
}

// @ 0x10a43990
// regs: sym eax, seg edi
void __fastcall AddSegmentIndir(Symbol_t* sym, Symbol_t* seg)
{
    if ((sym->m_flags20 >> 22) & 1) {
        if (seg != DictSegmentSymAtKey(sym->m_key & 0xffffff))
            error(ERRN(ERR_SEGMENT_MISMATCH), sym);
        return;
    }
    if (seg == 0) {
        sym->m_flags20 &= 0xffbfffff;
        sym->m_flags20 |= 0x800000;
        return;
    }
    SetSegmentInfoForSym(sym, seg);
    sym->m_flags20 |= 0x800000;
}

// An alignment attribute recorded for a symbol (looked up by its key in the alignment dictionary).
static unsigned short __forceinline AlignOfKey(unsigned long key, bool* pFound)
{
    s_dict_t* d = AlignmentDict;
    unsigned int h = HashFns[d->hash]((void*)key);
    Assoc_t* a = DictFindAssoc(d, (void*)key, h % d->nBuckets);
    *pFound = a != 0;
    return a ? (unsigned short)(unsigned long)a->value : 0;
}

// @ 0x10a439f0
// regs: sym edi
void __fastcall CheckAlignmentOfFormal(Symbol_t* sym)
{
    if (sym->m_b2 & 4) {
        bool found;
        unsigned short align = AlignOfKey(sym->m_key & 0xffffff, &found);
        if (found && align > 4 && sym->m_type->m_code != 0x8102)
            error(ERRN(ERR_FORMAL_ALIGN), sym, (int)align);
    }
}

// @ 0x10a43a60
// regs: sym eax; the two counters on the stack (ret 8)
void __fastcall CheckAlignmentOfFormal(Symbol_t* sym, int* pCount0, int* pCount1)
{
    int c0 = pCount0 ? *pCount0 : 0;
    int c1 = pCount1 ? *pCount1 : 0;
    Type_t const* t = sym->m_type;
    if (t->m_code & 0x400) {
        Symbol_t* tag = t->m_tag;
        if ((*(unsigned short*)((char*)tag + 0x2e) >> 12) & 1) {
            Symbol_t* s = (Symbol_t*)tag->m_link.m_a;
            if (s == gSymFormal0 || s == gSymFormal1 || s == gSymFormal2 || s == gSymFormal3) {
                if (tag->m_link.m_a == gSymFormal0) {
                    if (++c0 >= 4)
                        error(ERRN(ERR_FORMAL_ALIGN), sym, (int)s->get_align());
                } else {
                    if (++c1 >= 4)
                        error(ERRN(ERR_FORMAL_ALIGN), sym, (int)s->get_align());
                }
                goto done;
            }
        }
    }
    CheckAlignmentOfFormal(sym);
done:
    if (pCount0)
        *pCount0 = c0;
    if (pCount1)
        *pCount1 = c1;
}

// @ 0x10a43b30
// regs: t edi
void __fastcall CheckForDeclspecAligned(Type_t const* t)
{
    unsigned short align;
    if (t->m_code & 0x400) {
        if (!(t->m_tag->m_b2 & 4))
            return;
        bool found;
        align = AlignOfKey(t->m_tag->m_key & 0xffffff, &found);
    } else {
        if (t->m_c == 0)
            return;
        align = ((Symbol_t*)t)->get_align();
    }
    if (align > 4)
        error(ERRN(ERR_DECLSPEC_ALIGN), t, (int)align);
}

// @ 0x10a43bb0
s_flist* __fastcall crVoidList()
{
    if (!g_pVoidFlist) {
        g_pVoidFlist = (s_flist*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0xc);
        g_pVoidFlist->m_count = 1;
        g_pVoidFlist->m_types[0] = gTypeVoid;
    }
    return g_pVoidFlist;
}

// @ 0x10a43bf0
// regs: list ebx, kind eax; pFlags on the stack (ret 4)
s_flist* __fastcall create_flist(DLSymbolList_t* list, unsigned short* pFlags, GTBFormalList::FormalListKind_e kind)
{
    int nFormals = 0;
    int c0 = 0, c1 = 0;
    if (list == 0) {
        if (kind == GTBFormalList::FLK_Ellipsis) {
            *pFlags |= 0x4000;
            return crVoidList();
        }
        *pFlags |= 0x2000;
        if (!g_pEmptyFlist) {
            g_pEmptyFlist = (s_flist*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0xc);
            g_pEmptyFlist->m_count = 0;
            g_pEmptyFlist->m_f4 = 0;
        }
        return g_pEmptyFlist;
    }
    bool fVoid = false;
    if (kind != GTBFormalList::FLK_Ellipsis) {
        for (DLLink* l = list->m_head; l; l = l->m_next) {
            Symbol_t* s = SymOfLink(l);
            if (s->m_kind == 0xb || s->m_kind == 0xc) {
                if (s->m_type == gTypeVoid || TypesAreEqualFullCheck(s->m_type, gTypeVoid))
                    fVoid = true;
                nFormals++;
                if (s->m_type->m_code == 0x100d) {
                    *pFlags |= 0x8000;
                    break;
                }
                CheckAlignmentOfFormal(s, &c0, &c1);
            }
        }
        if (list->m_head == 0)
            fVoid = false;
    }
    if (kind == GTBFormalList::FLK_Ellipsis || fVoid) {
        if (kind != GTBFormalList::FLK_Ellipsis && nFormals != 1 && !(SymOfLink(list->m_head)->m_b2 & 1)) {
            error(ERRN(ERR_VOID_PARAM));
            SymOfLink(list->m_head)->m_b2 |= 1;
        }
        *pFlags |= 0x4000;
        SymOfLink(list->m_head)->m_b1 |= 2;
        if (!g_pVoidFlistKR) {
            g_pVoidFlistKR = (s_flist*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0xc);
            g_pVoidFlistKR->m_count = 1;
            g_pVoidFlistKR->m_types[0] = gTypeVoid;
        }
        return g_pVoidFlistKR;
    }
    s_flist* fl = (s_flist*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(nFormals * 4 + 8);
    fl->m_count = nFormals;
    Type_t const** out = fl->m_types;
    for (DLLink* l = list->m_head; l; l = l->m_next) {
        Symbol_t* s = SymOfLink(l);
        if (s->m_kind == 0xb || s->m_kind == 0xc)
            *out++ = s->m_type;
    }
    return hash_flist(fl);
}

// @ 0x10a43da0
// regs: the list on the stack (ret 4)
s_flist* __fastcall hash_flist(s_flist* key)
{
    int n = key->m_count;
    unsigned int h = n;
    for (int i = 0; i < n; i++)
        h += ((unsigned short)(unsigned long)key->m_types[i] >> 2) & 0xfff;
    s_flist** bucket = &FlistHashTable[h & 0x3ff];
    // a chain ordered by parameter count
    struct Node { Node* m_next; s_flist m_fl; };
    Node* prev = 0;
    Node* e = (Node*)*bucket;
    for (; e; prev = e, e = e->m_next) {
        if (n > e->m_fl.m_count)
            continue;
        if (n < e->m_fl.m_count)
            break;
        if (memcmp(e->m_fl.m_types, key->m_types, n * 4) == 0)
            return &e->m_fl;
    }
    Node* nn = (Node*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(n * 4 + 0xc);
    nn->m_next = e;
    if (prev)
        prev->m_next = nn;
    else
        *bucket = (s_flist*)nn;
    memcpy(&nn->m_fl, key, n * 4 + 8);
    return &nn->m_fl;
}

// @ 0x10a43ee0
// regs: bt (folded to 0x40: every caller passes the same constant)
Type_t const* __fastcall PTypeForBT(unsigned short bt)
{
    Type_t t;
    t.m_code = bt;
    t.m_quals = 0;
    t.m_base = 0;
    t.m_aux = 0;
    t.m_c = 0;
    t.m_d = 0;
    Type_t const* base = hash_type(&t);
    unsigned short q = CanonModifiers(0x102, 0);
    t.m_code = 0x102;
    t.m_quals = q;
    t.m_base = base;
    t.m_aux = 0;
    t.m_c = 0;
    return hash_type(&t);
}

// @ 0x10a43f50
// regs: this eax
Type_t const* Type_t::getTypeDecayArrayToPointer() const
{
    Type_t t;
    t.m_code = 0x102;
    t.m_quals = 0;
    t.m_base = m_base;
    t.m_aux = 0;
    t.m_c = 0;
    return hash_type(&t);
}

// @ 0x10a43f90
// regs: this eax, cc edx
Type_t const* Type_t::SubstituteCallingConvention(unsigned short cc) const
{
    if ((m_quals & 7) != cc) {
        Type_t t = *this;
        t.m_quals = (t.m_quals & 0xfff8) | cc;
        return hash_type(&t);
    }
    return this;
}

// @ 0x10a43fe0
// regs: this eax
Type_t const* Type_t::AddProperty(unsigned short) const
{
    if (!(m_quals & 0x4000)) {
        Type_t t = *this;
        t.m_quals |= 0x4000;
        return hash_type(&t);
    }
    return this;
}

// @ 0x10a44030
// regs: this ebx, q edi
Type_t const* Type_t::getTypeAddQualifiers(unsigned short q) const
{
    Type_t const* t = this;
    if ((m_code & 0x10f) == 0x103)
        t = m_base->getFirstNonArrayType();
    unsigned short c = t->m_code;
    if ((!(c & 0x100) || (c & 0x10f) != 0x100) && (c & 0x103) != 0x101) {
        Type_t const* nt = t->addQualifiers(q);
        if (nt != t && !TypesAreEqualFullCheck(nt, t))
            return ReplaceElaborationItem(t, nt);
        if (q & 0x4000)
            return addQualifiers(q);
    }
    return this;
}

// @ 0x10a440d0
// regs: this ecx, q edx
Type_t const* Type_t::getTypePointerTo(unsigned short q) const
{
    Type_t t;
    if ((m_code & 0x103) == 0x101) {
        t.m_code = 0x106;
        t.m_quals = q | (m_quals & 7);
        t.m_base = this;
        t.m_aux = 0;
        t.m_c = 0;
        return hash_type(&t);
    }
    if (fPtr64 && SizeOfDefaultPtr == 8)
        q |= 0x4000;
    t.m_code = 0x102;
    t.m_quals = q;
    t.m_base = this;
    t.m_aux = 0;
    t.m_c = 0;
    return hash_type(&t);
}

// @ 0x10a44160
// regs: this eax
Type_t const* Type_t::getTypeSansTopQualifiers() const
{
    if (m_quals & 0x5e0) {
        Type_t t = *this;
        t.m_quals &= 0xfa1f;
        return hash_type(&t);
    }
    return this;
}

// @ 0x10a441b0
// regs: this ecx, other eax
bool Type_t::sameIndirectionAs(Type_t const* other) const
{
    Type_t const* a = this;
    Type_t const* b = other;
    for (;;) {
        if (a == b || TypesAreEqualFullCheck(a, b))
            return true;
        if (!(a->m_code & 0x100))
            return !(b->m_code & 0x100);
        if (!(b->m_code & 0x100) || a->m_code != b->m_code || a->m_quals != b->m_quals)
            return false;
        if (!b->isInfoEquivalent(a))
            return false;
        b = b->m_base;
        a = a->m_base;
    }
}

// @ 0x10a44220
bool __fastcall TypesAreEqualFullCheck(Type_t const* const a, Type_t const* const b)
{
    if (((unsigned long)a & (unsigned long)b) != 0 || (a != 0 && b != 0)) {
        unsigned short ca = a->m_code, cb = b->m_code;
        if ((ca == cb || ((ca & 0x10f) == 0x102 && (cb & 0x10f) == 0x102 && ((ca ^ cb) & 0x7fff) == 0))
            && ((a->m_quals ^ b->m_quals) & 0x7ff) == 0) {
            if (a->m_base != b->m_base && !TypesAreEqualFullCheck(a->m_base, b->m_base))
                return false;
            return b->isInfoEquivalent(a);
        }
    }
    return false;
}

// @ 0x10a442b0
// (no symbol: static initialiser of the two class tables used by isSameTypeAs)
static bool InitTypeClassTables()
{
    for (TypeClassRow* r = g_basicClassRows; r->m_key != 0; r++)
        g_basicClass[r->m_key >> 5] = r->m_class;
    for (TypeClassRow* r = g_derivedClassRows; r->m_key != 0; r++)
        g_derivedClass[r->m_key] = r->m_class;
    return true;
}

// @ 0x10a44320
// regs: flags eax, this ecx, other edx (a is the other type)
bool Type_t::isSameArrayAs(Type_t const* other, unsigned int flags) const
{
    Type_t const* a = other;
    if (a != this && !TypesAreEqualFullCheck(a, this)) {
        if (a->m_code == 0x4103) {
            if (m_code != 0x4103)
                return false;
        } else {
            if (m_code == 0x4103)
                return false;
            if (a->m_aux != m_aux)
                return false;
        }
        Type_t const* ea = a->m_base;
        Type_t const* eb = m_base;
        if (flags & 2) {
            ea = ea->getTypeSansTopQualifiers();
            eb = eb->getTypeSansTopQualifiers();
            if ((ea->m_code & 0x10f) != 0x103)
                flags &= ~2u;
        }
        return ea->isSameTypeAs(eb, flags);
    }
    return true;
}

// @ 0x10a443b0
// regs: flags eax, this ecx, other edi
bool Type_t::isSameFunctionAs(Type_t const* other, unsigned int flags) const
{
    if (other != this && !TypesAreEqualFullCheck(other, this)) {
        if (!(flags & 0x40) && ((m_quals ^ other->m_quals) & 7))
            return false;
        if (other->m_aux != m_aux && !((signed char)flags < 0))
            return other->m_base->isSameTypeAs(m_base, flags & ~0xau);
    }
    return true;
}

// @ 0x10a44400
// The loop follows matching indirections (pointers); the rest dispatch on the class of the two types.
bool Type_t::isSameTypeAs(Type_t const* other, unsigned int flags) const
{
    Type_t const* a = this;
    Type_t const* b = other;
    for (;;) {
        if (a == b || TypesAreEqualFullCheck(a, b))
            return true;
        unsigned int cls = TypeClassOf(a->m_code);
        if (cls != TypeClassOf(b->m_code))
            return false;
        bool fIgnoreQuals = false;
        if (flags & 2) {
            fIgnoreQuals = true;
        } else if (flags & 0x10) {
            flags &= ~0x10u;
            fIgnoreQuals = true;
        }
        switch (cls) {
        case 0:
            return true;
        case 9:   // pointers: keep walking
            if ((a->m_quals ^ b->m_quals) & 0x18)
                return false;
            if (a->isBased() && a->m_aux != b->m_aux)
                return false;
            if (!fIgnoreQuals && b->getQualifiers() != a->getQualifiers())
                return false;
            b = b->m_base;
            a = a->m_base;
            continue;
        case 6:
        case 7:
            if (a->getMostBasicType()->getUDTTag() != b->getMostBasicType()->getUDTTag() && cls == 7)
                return false;
            // fall through
        case 1:
        case 2:
        case 5:
            if (!TypesAreEqualFullCheck(a, b) && a->m_code != b->m_code) {
                if (!(flags & 0x20))
                    return false;
                if (!((a->m_code == 0x2011 && b->m_code == 0x11) || (a->m_code == 0x11 && b->m_code == 0x2011)))
                    return false;
            }
            // fall through
        case 3:
            if (!fIgnoreQuals && ((b->m_quals ^ a->m_quals) & 0x7e0))
                return false;
            return true;
        case 10:
            return b->isSameArrayAs(a, flags);
        case 11:
            if (!fIgnoreQuals && b->getQualifiers() != a->getQualifiers())
                return false;
            return b->m_base->isSameFunctionAs(a->m_base, flags & ~2u);
        case 12:
            return b->isSameFunctionAs(a, flags & ~2u);
        }
        return false;
    }
}

// @ 0x10a44650
Type_t const* Type_t::ReplaceElaborationItem(Type_t const* from, Type_t const* to) const
{
    if (this == from || TypesAreEqualFullCheck(this, from))
        return to;
    Type_t const* nb = m_base->ReplaceElaborationItem(from, to);
    if (m_base == nb)
        return this;
    Type_t t = *this;
    t.m_base = nb;
    return hash_type(&t);
}

// @ 0x10a446d0
// regs: all three arguments on the stack in the original (ret 8; the flag is dead)
Symbol_t* __fastcall MimicSimpleTypedef(Type_t const* type, Id_t* id, bool)
{
    Symbol_t** found = pSymTab->m_cur->LookupSym(id);
    if (found)
        return *found;
    GrammarTypeBuilder gtb;
    memset(&gtb, 0, sizeof(gtb));
    gtb.m_type = type;
    declspec_t ds;
    memset(&ds, 0, sizeof(ds));
    ds.cls.m_w[0] = 7;
    gtb.FinishType();
    Declarator_t* d = (Declarator_t*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0x40);
    if (d) {
        d->m_gtb = &gtb;
        d->m_kind = 0;
        d->m_id = id;
        d->m_f08 = 0;
        d->m_pos = *(unsigned long*)&tokenInputStack;
        d->m_flags3b = (d->m_flags3b & ~0x20) | ((Current_function != 0) << 5);
    }
    d->m_class = ds.cls;
    Symbol_t* sym = d->DeclareSymbol(&ds);
    sym->m_b1 |= 2;
    return sym;
}

// @ 0x10a44800
// regs: this esi, list ecx, kind eax
void Type_t::SetFunctionInfo(DLSymbolList_t* list, int kind)
{
    if (kind == 2) {
        if (PchC.m_fCplusplus) {
            DLLink* l = list ? list->m_head : 0;
            if (l) {
                Symbol_t* last;
                do {
                    last = SymOfLink(l);
                    l = l->m_next;
                } while (l);
                if (last && last->m_link.m_a == gSymEllipsisFormal)
                    m_quals |= 0x8000;
            }
        }
        list = 0;
    }
    unsigned short flags = m_quals;
    m_formals = create_flist(list, &flags, (GTBFormalList::FormalListKind_e)kind);
    m_quals = flags;
}
