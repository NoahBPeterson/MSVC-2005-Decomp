// esu.obj: enum/struct/union tags: defining and referencing them, the nested definition stack (Stun_array) with the
// layout state of the class being defined, HFA (homogeneous float aggregate) detection, and small symbol helpers.
// Status: src/c1/esu.md.
#define C1_FILE "esu.c"
#include "c1.h"
#include <stdarg.h>

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class Declarator_t;
class CAttributeInfo;
struct Id_t;
enum WarningNumber { };
enum ErrorNumber2 { };
enum CAttributeUsage_e { };
enum HFA_t { HFA_NONE = 0, HFA_FLOAT = 1, HFA_DOUBLE = 2 };
enum class_type_e { CLASSTYPE_NONE = 0 };            // the values are Type_t codes: 0x401 struct, 0x402 union,
                                                     // 0x404 class, bit 0x200 an enum
class SymbolTableManager_t;
typedef void (SymbolTableManager_t::*EnterFn)(Symbol_t*) const;

#define POSKEY(p) (*(unsigned long const*)&(p))      // Position is one pointer-sized word

struct Id_t {
    unsigned int m_unk0;
    char* m_name;                                    // +0x04
    unsigned int m_flags;                            // +0x08 bit 22 (0x400000): compiler-generated name
};

struct SymAttr {                                     // a symbol's attribute list node, 0xc bytes
    int m_kind;                                      // +0x00 3: defined inside a function; 5: alignment
    SymAttr* m_next;                                 // +0x04
    union { unsigned short m_align; Symbol_t* m_func; };   // +0x08
};

class SymbolAllocator_t : public SAClass<SymbolAllocator_t, 1> {   // a class symbol's member list head, 0xc bytes
public:
    SymbolAllocator_t() : m_a(0), m_first(0), m_c(0) {}
    void* m_a;                                       // +0x00
    void* m_first;                                   // +0x04 first member (a pointer to the member symbol's +8)
    void* m_c;                                       // +0x08
};
C1_SIZE(SymbolAllocator_t, 0xc);

struct EnumInfo { unsigned char m_x[0x14]; int m_count; };   // an enum symbol's +0x30 target; the member count at +0x14

class Symbol_t {
public:
    unsigned char m_kind : 5;                        // +0x00 4: tag; 0x16: ?; 3: field; 2: enumerator
    unsigned char m_bits0 : 3;
    unsigned char m_b1;                              // +0x01 bit 0: defined; bit 6 (0x40); bit 7: defined while creating a PCH
    unsigned char m_b2;                              // +0x02 bit 0: error; bit 2: has an entry in AlignDict
    unsigned char m_pad3[5];
    Id_t* m_id;                                      // +0x08
    Symbol_t* m_next;                                // +0x0c (members are linked through here)
    SymAttr* m_attrs;                                // +0x10
    unsigned long m_pos;                             // +0x14 Position
    Type_t const* m_type;                            // +0x18
    unsigned long m_ord;                             // +0x1c low 24 bits: ordinal (key in AlignDict)
    unsigned char m_pad20[4];
    unsigned long m_size;                            // +0x24
    unsigned char m_pad28[4];
    unsigned short m_align;                          // +0x2c
    unsigned short m_lexIndex : 8;                   // +0x2e
    unsigned short m_pad2e : 6;
    unsigned short m_hfa : 2;                        // +0x2e bits 14-15: HFA_t
    union {
        SymbolAllocator_t* m_members;                // +0x30 (classes)
        EnumInfo* m_enumInfo;                        // +0x30 (enums)
    };
    unsigned short get_align() const;                                                       // 0x10a251c0 (this eax)
    void put_isDefined(bool f);                                                             // 0x10a252d0 (this eax)
};

class Type_t {
public:
    unsigned short m_code;                           // +0x00 0x100: derived; 0x400: class/struct/union; 0x20: float
    unsigned short m_quals;                          // +0x02
    Type_t const* m_base;                            // +0x04
    union { Symbol_t* m_sym; long m_val; };          // +0x08
    Type_t const* getFirstNonArrayType() const;                                             // 0x10a05e40
};

struct FoundSymbol_t0 { Symbol_t* m_sym; };

class SymScope {                                     // a scope (virtual)
public:
    virtual void v0();                               // +0x00
    virtual void Declare(Symbol_t* sym);             // +0x04
    virtual void v2();                               // +0x08
    virtual FoundSymbol_t0* Lookup(Id_t* id);        // +0x0c
    SymScope* m_parent;                              // +0x04 (data of the object, not the vtable)
};
struct ScopeData {                                   // the fields the helpers read
    void* m_vtbl;
    ScopeData* m_up;                                 // +0x04
    unsigned char m_pad8[4];
    unsigned char m_kind;                            // +0x0c 1: a block scope
};

class SymbolTableManager_t {
public:
    class FoundSymbol_t { public: Symbol_t* m_sym; };
    FoundSymbol_t* GetTag(Id_t* id);                                                        // 0x10a57070
    void EnterSymbolInEnclosingScope(Symbol_t* sym) const;                                  // 0x10a25210
    void EnterSymbolInCurrentScope(Symbol_t* sym) const;
    SymScope* m_global;                              // +0x00
    ScopeData* m_cur;                                // +0x04 the current scope
    ScopeData* m_scopes[0x7e];                       // +0x08 by nesting index
    unsigned char m_idx;                             // +0x208 index of the outermost non-block scope
    unsigned char m_pad209[3];
    unsigned long m_crc32File;                       // +0x20c
    void GetCRC32ForCurrentFileWorker();                                                    // 0x10a576a0 (private)
};
extern SymbolTableManager_t* SymTabMgr;                                                    // 0x10a8a5e0

class Declarator_t {                                 // 0x40 bytes, from LIFE_3
public:
    enum DeclaratorKind_t { DK_Normal = 0, DK_Tag = 0xd };
    Declarator_t(Id_t* id, DeclaratorKind_t kind);                                          // 0x10a214c0
    Symbol_t* MakeSymbol(lifetime_e life) const;                                            // 0x10a2a530
    Id_t* m_id;                                      // +0x00
    unsigned char m_pad4[0x30];
    unsigned short m_ct;                             // +0x34 the class_type code of a tag
    unsigned char m_pad36[3];
    unsigned char m_flags39;                         // +0x39 bit 2: a tag declarator
    unsigned char m_pad3a;
    unsigned char m_flags3b;                         // +0x3b bit 5: declared inside a block
    unsigned char m_pad3c[4];
};
C1_SIZE(Declarator_t, 0x40);

// the source browser: methods by vtable slot
class SBR {
public:
    virtual void s0(); virtual void s1();
    virtual void s2();                               // +0x08 end of a definition
    virtual void s3();                               // +0x0c
    virtual void s4(); virtual void s5(); virtual void s6();
    virtual void NoteRef(Symbol_t* sym);             // +0x1c a reference to a tag
    virtual void NoteSymbol(Symbol_t* sym);          // +0x20
    virtual void s9(); virtual void s10(); virtual void s11();
    virtual void NoteDef(Symbol_t* sym);             // +0x30
};
extern SBR* pSbr;                                                                          // 0x10a8bdac

struct __declspec(novtable) IncrParseMgr {           // the entries esu uses (vtable +0x38, +0x3c)
    virtual int v00() = 0; virtual int v01() = 0; virtual int v02() = 0; virtual int v03() = 0;
    virtual int v04() = 0; virtual int v05() = 0; virtual int v06() = 0; virtual int v07() = 0;
    virtual int v08() = 0; virtual int v09() = 0; virtual int v10() = 0; virtual int v11() = 0;
    virtual int v12() = 0; virtual int v13() = 0;
    virtual int noteStartClassDefn(unsigned short, unsigned long) = 0;                      // 0x38
    virtual int noteEndClassDefn(unsigned short, unsigned long, int* pf) = 0;               // 0x3c
};
extern IncrParseMgr* pIPM;                                                                 // 0x10aa4ac4

// tokenInputStack's top stream: flag bit 0 at +0x34 means the incremental parse manager wants class boundaries
struct TokenStreamHdr { unsigned char m_pad[0x34]; unsigned char m_flags; };
struct StreamNodeHdr { TokenStreamHdr* m_stream; };
struct TokenStreamStackEsu { unsigned long m_pos; StreamNodeHdr* m_top; };
#define TIS ((TokenStreamStackEsu*)&tokenInputStack)

struct PositionMapItem_t { unsigned long m_first, m_second, m_third; };
class PositionMap_t {
public:
    PositionMapItem_t* findPosition(unsigned long key) const;                               // 0x10a0e9d0 (eax)
};
extern PositionMap_t gPositionMap;                                                         // 0x10a8b2b8
extern PositionMapItem_t gPositionCache;                                                   // 0x10a8b2c4

// One level of the nested class/enum definition stack: Stun_array[StunDepth] (0x18 bytes each, 15 levels)
struct s_StunArray {
    Symbol_t* m_sym;                                 // +0x00 the tag being defined
    unsigned long m_x4;                              // +0x04
    Type_t const* m_type;                            // +0x08
    unsigned long m_cb;                              // +0x0c size so far
    unsigned short m_bt;                             // +0x10 base type of the open bitfield container
    unsigned short m_align;                          // +0x12 [I] largest member alignment
    unsigned char m_fx;                              // +0x14
    unsigned char m_flags;                           // +0x15 bit 0: struct or union; bit 2
    unsigned char m_pad16[2];
};
C1_SIZE(s_StunArray, 0x18);
extern s_StunArray Stun_array[];                                                           // 0x10aa4938
extern int StunDepth;                                                                      // 0x10a8bd98

// member iteration (a vector of the tag's members by the +0xc links)
class MemberIterator_t {
public:
    virtual bool IsMemberRequiredKind() const = 0;                                          // 0x10a49610 (pure)
    bool Iterate();                                                                         // 0x10a25140 (this esi)
    bool m_fHas;                                     // +0x04
    void** m_walk;                                   // +0x08 the link being walked
    void** m_cur;                                    // +0x0c the member found (a pointer to its +8)
    void** m_next;                                   // +0x10
    unsigned char* m_owner;                          // +0x14 the tag's +8
    void* m_fn;                                      // +0x18
};
class InstanceDataMemberIterator_t : public MemberIterator_t {
public:
    virtual bool IsMemberRequiredKind() const;                                              // 0x10a25190
};

class ParseCESUHead {                                // 0x34 bytes (p0gettok.cpp); only this method is here
public:
    Symbol_t* DefineEsuInTable(Id_t* id, unsigned short bt, EnterFn* pEnter, class_type_e ct);
};

// functions of other modules
bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
bool __cdecl warning_with_forced_pos(unsigned long pos, int level, WarningNumber n, ...);  // 0x10a50ad0
void __cdecl error(ErrorNumber2 n, ...);                                                   // 0x10a50590
Id_t* __fastcall GetIdForString(char const* s);                                            // 0x10a06de0
bool __fastcall salign(unsigned short align, unsigned long a);                             // 0x10a27150
CAttributeInfo* __fastcall ClaimCAttributes(Id_t* id, CAttributeInfo* attrs, unsigned int n, CAttributeUsage_e use);   // 0x10a63440
void __fastcall ApplyCAttributesToSymbol(CAttributeInfo* attrs, Symbol_t* sym);            // 0x10a633e0
Symbol_t* __fastcall DefinePartialTag(Id_t* id, unsigned short ct, EnterFn* pEnter, unsigned char fNew);   // 0x10a24b10
Symbol_t* __fastcall DefineTagSymbol(Symbol_t* sym, unsigned short bt, class_type_e ct);   // 0x10a24740
Symbol_t* __fastcall CheckEsu(Symbol_t* sym, unsigned short bt, class_type_e ct);          // 0x10a24c50
void __fastcall FigureHFAType(Symbol_t* sym);                                              // 0x10a25050
template<int N> int __cdecl sprintf(char (&buf)[N], char const* fmt, ...);                 // 0x10a25120

// globals
extern s_dict_t* AlignDict;                                                                // 0x10a8ad58 symbol ordinal -> alignment
extern Id_t* g_idAbstract;                                                                 // 0x10a8ae80 the nameless id
extern Id_t* g_idUnnamed;                                                                  // 0x10a8ae84 name used for unnamed tags
extern Type_t const* g_CurEnumType;                                                        // 0x10a8a50c the enum being defined
extern Type_t const* DefaultIntType;                                                       // 0x10a8a584
extern int g_unnamedCount;                                                                 // 0x10a8ca20
extern unsigned int LexState;                                                              // 0x10a8af8c 0x2000000: in a parenthesised sizeof
extern unsigned int LexState2;                                                             // 0x10a8af90 0x10000: an enum was left
extern unsigned short LexicalIndex;                                                        // 0x10a8bd18
extern int ParenDepth;                                                                     // 0x10aa52dc
extern unsigned char BlockScope;                                                           // 0x10aa54e2
extern char* SourceBrowserExt;                                                             // 0x10ab5eac
extern char* SourceBrowserNam;                                                             // 0x10ab5eb0
extern int TagIsInCurrentBlock;                                                            // 0x10ab5edc
extern Symbol_t* Current_function;                                                         // 0x10ab5f40
extern CAttributeInfo** CAttributeForThisDepth;                                            // 0x10aa4ad8 by ParenDepth
extern __int64 Enum_val;                                                                   // 0x10a8bd10
extern bool PchMustCreate, PchFileCreated;                                                 // 0x10a8bccc, 0x10a8bcbb
extern signed char sizeof_bt[16];                                                          // 0x10a7524c
extern char const szUnnamedClassPrefix[];                                                  // 0x10a7a840 "$UnnamedClass$"
struct PchC_s { unsigned char m_raw[0x9c8]; };
extern PchC_s PchC;                                                                        // 0x10a8b2e8
#define PC_cxx    (((unsigned char*)&PchC)[4])                                             // 0x10a8b2ec (C++ rules; clear for C)
#define PC_fClr   (((unsigned char*)&PchC)[0x3b])                                          // 0x10a8b323 /clr

// ---------------------------------------------------------------------------------------------------- code

// @ 0x10a246c0
// regs: id ecx, bt edx, pEnter eax, ct [esp+4] (this is dead and dropped)
Symbol_t* ParseCESUHead::DefineEsuInTable(Id_t* id, unsigned short bt, EnterFn* pEnter, class_type_e ct)
{
    Symbol_t* sym;
    if (id) {
        SymScope* scope = (SymScope*)SymTabMgr->m_cur;
        FoundSymbol_t0* found = scope->Lookup(id);
        if (found) {
            sym = found->m_sym;
            *pEnter = 0;
            if (sym->m_b1 & 1) {
                error((ErrorNumber2)0x7db, sym, sym->m_type);
                sym->m_b2 |= 1;
                return sym;
            }
            return DefineTagSymbol(sym, bt, ct);
        }
    }
    sym = DefinePartialTag(id, (unsigned short)ct, pEnter, 1);
    if (!sym)
        return 0;
    return DefineTagSymbol(sym, bt, ct);
}

// @ 0x10a24740
// regs: sym eax, ct edi
Symbol_t* __fastcall DefineTagSymbol(Symbol_t* sym, unsigned short bt, class_type_e ct)
{
    sym = CheckEsu(sym, bt, ct);
    if (!sym)
        return 0;
    if (!(sym->m_b2 & 1) && (ct & 0x200)) {          // an enum starts here
        sym->m_b1 |= 1;
        Enum_val = -1;
        sym->m_size = 4;
        if (PchMustCreate && !PchFileCreated)
            sym->m_b1 |= 0x80;
        g_CurEnumType = sym->m_type;
        if (SourceBrowserNam && (!BlockScope || SourceBrowserExt) && !((sym->m_id->m_flags >> 22) & 1)) {
            pSbr->s3();
            pSbr->NoteSymbol(sym);
            pSbr->NoteDef(sym);
        }
    }
    return sym;
}

// @ 0x10a24800
// regs: sym edi, type [esp+4]
Symbol_t* __fastcall StartCSUDefinition(Symbol_t* sym, Type_t const* type)
{
    sym->m_b1 &= 0xfd;
    if (TIS->m_top->m_stream->m_flags & 1) {
        unsigned long key = TIS->m_pos;
        PositionMapItem_t* item = (gPositionCache.m_first == key) ? &gPositionCache : gPositionMap.findPosition(key);
        if (!pIPM->noteStartClassDefn((unsigned short)(item->m_second - item->m_first + key), 0))
            C1_ICE(0x27f);
    }
    if (SourceBrowserNam && (!BlockScope || SourceBrowserExt) && !((sym->m_id->m_flags >> 22) & 1)) {
        pSbr->s3();
        pSbr->NoteSymbol(sym);
        pSbr->NoteDef(sym);
    }
    int depth = ++StunDepth;
    if (depth == 0x10)
        fatal_varargs((FatalNumber)0x2e, sym->m_type);   // classes nested too deep
    if (LexicalIndex > 0xfe)
        LexicalIndex = 0xff;
    sym->m_lexIndex = (unsigned char)LexicalIndex;
    if (LexicalIndex >= 2 && PC_fClr) {
        SymAttr* a = new (LIFE_0) SymAttr;
        a->m_kind = 3;
        a->m_func = Current_function;
        a->m_next = sym->m_attrs;
        sym->m_attrs = a;
    }
    s_StunArray* e = &Stun_array[depth];
    unsigned short code = type->m_code & 0x40f;
    if (code == 0x401 || code == 0x402)
        e->m_flags |= 1;
    else
        e->m_flags &= 0xfe;
    e->m_sym = sym;
    e->m_x4 = 0;
    e->m_cb = 0;
    e->m_fx = 0;
    e->m_flags &= 0xfb;
    e->m_bt = 0;
    e->m_type = type;
    e->m_align = 1;
    Stun_array[StunDepth].m_sym->m_members = new (LIFE_0) SymbolAllocator_t;
    unsigned int use;
    code = type->m_code & 0x40f;
    if (code == 0x401)
        use = 4;
    else if (code == 0x402)
        use = 8;
    else if (type->m_code & 0x200)
        use = 0x10;
    else if (code == 0x404)
        use = 0x400;
    else
        return sym;
    ApplyCAttributesToSymbol(
        ClaimCAttributes(sym->m_id, CAttributeForThisDepth[ParenDepth], use, (CAttributeUsage_e)use), sym);
    return sym;
}

// @ 0x10a24a80
Id_t* __fastcall GenerateUniqueNameForUnnamedClass()
{
    char buf[4108];
    g_unnamedCount++;
    if (SymTabMgr->m_crc32File == 0)
        SymTabMgr->GetCRC32ForCurrentFileWorker();
    sprintf(buf, "%s0x%08x$%d$", szUnnamedClassPrefix, SymTabMgr->m_crc32File, g_unnamedCount);
    Id_t* id = GetIdForString(buf);
    id->m_flags |= 0x400000;
    return id;
}

// @ 0x10a24b10
// regs: id edi, fNew al; ct and pEnter on the stack
Symbol_t* __fastcall DefinePartialTag(Id_t* id, unsigned short ct, EnterFn* pEnter, unsigned char fNew)
{
    Declarator_t* d = new (LIFE_3) Declarator_t(id, Declarator_t::DK_Tag);
    d->m_flags39 |= 4;
    d->m_ct = ct;
    d->m_flags3b = (d->m_flags3b & ~0x20) | ((BlockScope != 0) << 5);
    Symbol_t* sym;
    if (id) {
        d->m_id = id;
        sym = d->MakeSymbol((lifetime_e)-1);
        if (ParenDepth > 0 && !(LexState & 0x2000000)) {
            warning(PC_cxx ? 4 : 1, (WarningNumber)0x73, sym);
            if (!fNew && PC_cxx) {
                *pEnter = 0;
                SymTabMgr->EnterSymbolInEnclosingScope(sym);
            }
        }
    } else {
        if (ParenDepth > 0 && !(LexState & 0x2000000))
            warning(1, (WarningNumber)0x74);
        d->m_id = PC_fClr ? GenerateUniqueNameForUnnamedClass() : g_idUnnamed;
        sym = d->MakeSymbol((lifetime_e)-1);
    }
    if (SourceBrowserNam && (!BlockScope || SourceBrowserExt))
        pSbr->NoteSymbol(sym);
    TagIsInCurrentBlock = 1;
    return sym;
}

// @ 0x10a24c50
// regs: sym esi, ct [esp+4]
Symbol_t* __fastcall CheckEsu(Symbol_t* sym, unsigned short bt, class_type_e ct)
{
    Type_t const* t = sym->m_type;
    Type_t const* base = t;
    while (base->m_code & 0x100)
        base = base->m_base;
    if (base->m_code != (unsigned short)ct) {
        if (sym->m_kind != 4)
            return 0;
        error((ErrorNumber2)0x7db, sym, t);
        sym->m_b2 |= 1;
    }
    return sym;
}

// @ 0x10a24ca0
// regs: id edi, pEnter ebx, ct [esp+4]
Symbol_t* __fastcall ReferenceEsu(Id_t* id, unsigned short bt, EnterFn* pEnter, class_type_e ct)
{
    SymbolTableManager_t::FoundSymbol_t* found = SymTabMgr->GetTag(id);
    if (found) {
        Symbol_t* sym = found->m_sym;
        if (sym->m_kind == 4 || sym->m_kind == 0x16) {
            *pEnter = 0;
            sym = CheckEsu(sym, bt, ct);
            if (sym && SourceBrowserNam && (!BlockScope || SourceBrowserExt))
                pSbr->NoteRef(sym);
            return sym;
        }
    }
    return DefinePartialTag(id, (unsigned short)ct, pEnter, 0);
}

// @ 0x10a24d20
Type_t const* __fastcall LeaveEnum()
{
    Symbol_t* tag = g_CurEnumType->m_sym;
    if (!PC_cxx && tag->m_enumInfo->m_count == 0)
        error((ErrorNumber2)0x85a);
    if (!((tag->m_id->m_flags >> 22) & 1) && SourceBrowserNam && (!BlockScope || SourceBrowserExt))
        pSbr->s2();
    LexState2 |= 0x10000;
    Type_t const* result = g_CurEnumType;
    if (!PC_cxx)
        result = DefaultIntType;
    g_CurEnumType = 0;
    return result;
}

// @ 0x10a24db0
Type_t const* __fastcall EndCSUDefinition()
{
    s_StunArray* e = &Stun_array[StunDepth];
    Type_t const* type = e->m_type;
    Symbol_t* sym = e->m_sym;
    if (!((sym->m_id->m_flags >> 22) & 1) && SourceBrowserNam && (!BlockScope || SourceBrowserExt))
        pSbr->s2();
    e = &Stun_array[StunDepth];
    if (e->m_bt != 0 && e->m_fx)
        e->m_cb += sizeof_bt[e->m_bt & 0xf];       // close the open bitfield container
    sym->m_align = e->m_align;
    unsigned short a = Stun_array[StunDepth].m_sym->get_align();
    for (SymAttr* n = Stun_array[StunDepth].m_sym->m_attrs; n; n = n->m_next) {
        if (n->m_kind == 5) {                        // an explicit __declspec(align)
            if (n->m_align < a)
                warning_with_forced_pos(sym->m_pos, 3, (WarningNumber)0x167, sym, (unsigned int)a);
            SymAttr** pp = &Stun_array[StunDepth].m_sym->m_attrs;
            while (*pp != n)
                pp = &(*pp)->m_next;
            *pp = n->m_next;
            break;
        }
    }
    salign(Stun_array[StunDepth].m_align, a);
    sym->m_size = Stun_array[StunDepth].m_cb;
    if (sym->m_size == 0)
        sym->m_size = 4;
    FigureHFAType(sym);
    sym->m_b1 |= 1;
    if (PchMustCreate && !PchFileCreated)
        sym->m_b1 |= 0x80;
    StunDepth--;
    TagIsInCurrentBlock = 1;
    int fOk = 0;
    if (TIS->m_top->m_stream->m_flags & 1) {
        unsigned long key = TIS->m_pos;
        PositionMapItem_t* item = (gPositionCache.m_first == key) ? &gPositionCache : gPositionMap.findPosition(key);
        if (!pIPM->noteEndClassDefn((unsigned short)(item->m_second - item->m_first + key), 0, &fOk))
            C1_ICE(0x1d61);
    }
    return type;
}

// @ 0x10a24fe0
// regs: type eax
HFA_t __fastcall GetHFAType(Type_t const* t)
{
    if ((t->m_code & 0x10f) == 0x103)
        t = t->m_base->getFirstNonArrayType();
    unsigned short c = t->m_code;
    if ((c >> 10) & 1)                               // a class: the answer was figured when it was defined
        return (HFA_t)t->m_sym->m_hfa;
    HFA_t r = HFA_NONE;
    if (c & 0x20)                                    // a floating type
        r = (HFA_t)(((c & 0x1fff) != 0x26) + 1);
    return r;
}

// @ 0x10a25050
void __fastcall FigureHFAType(Symbol_t* sym)
{
    // a class is an HFA when all its instance data members are floating (or HFAs) of one kind
    HFA_t kind = HFA_NONE, prev = HFA_NONE;
    InstanceDataMemberIterator_t it;
    it.m_fHas = sym->m_members != 0 && sym->m_members->m_first != 0;
    it.m_walk = sym->m_members ? (void**)sym->m_members->m_first : 0;
    it.m_cur = 0;
    it.m_next = it.m_fHas ? it.m_walk : 0;
    it.m_owner = (unsigned char*)&sym->m_id;
    if (!it.Iterate())
        goto done;
    do {
        unsigned char* m = (unsigned char*)it.m_cur;     // the member symbol's +8
        if (m[-7] & 0x40)
            return;
        if ((m[-8] & 0x1f) == 2)
            return;
        if (*(Id_t**)m == g_idAbstract)
            return;
        kind = GetHFAType(*(Type_t const**)(m + 0x10));
        if (kind == HFA_NONE)
            return;
        if (prev != HFA_NONE && prev != kind)
            return;
        prev = kind;
    } while (it.Iterate());
done:
    sym->m_hfa = kind;
}

// @ 0x10a25120
template<int N>
int __cdecl sprintf(char (&buf)[N], char const* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsprintf_s(buf, N, fmt, ap);
    va_end(ap);
    return r;
}
template int __cdecl sprintf<4108>(char (&)[4108], char const*, ...);

// @ 0x10a25140
// regs: this esi
bool MemberIterator_t::Iterate()
{
    m_cur = m_next;
    while (m_next) {
        if (m_walk) {
            m_walk = (void**)m_walk[1];
            m_next = m_walk;
        } else {
            m_next = 0;
        }
        if (IsMemberRequiredKind())
            return true;
        m_cur = m_next;
    }
    return false;
}

// @ 0x10a25190
bool InstanceDataMemberIterator_t::IsMemberRequiredKind() const
{
    unsigned char* m = (unsigned char*)m_cur;        // the member symbol's +8
    unsigned char kind = m[-8] & 0x1f;
    if (kind == 3)
        return !((m[-5] >> 6) & 1);
    return kind == 2;
}

// @ 0x10a251c0
// regs: this eax
unsigned short Symbol_t::get_align() const
{
    if (!(m_b2 & 4))
        return 0;
    return (unsigned short)(unsigned long)DictValueAtKey(AlignDict, (void*)(m_ord & 0xffffff));
}

// @ 0x10a25210
void SymbolTableManager_t::EnterSymbolInEnclosingScope(Symbol_t* sym) const
{
    ScopeData* s = m_cur;
    bool f = false;
    if (s->m_kind == 1) {
        do {
            if (m_scopes[m_idx] == s)
                f = true;
            s = s->m_up;
        } while (s->m_kind == 1);
        if (f)
            ((SymScope*)s)->v0();
    }
    ((SymScope*)s)->Declare(sym);
}

// @ 0x10a25260 SAClass<SymbolAllocator_t,1>::operator new is the template in c1.h (instantiated by StartCSUDefinition)

// @ 0x10a252d0
// regs: this eax, f dl
void Symbol_t::put_isDefined(bool f)
{
    m_b1 = (m_b1 & ~1) | (unsigned char)f;
    if (PchMustCreate && !PchFileCreated)
        m_b1 = (m_b1 & 0x7f) | ((unsigned char)f << 7);
}
