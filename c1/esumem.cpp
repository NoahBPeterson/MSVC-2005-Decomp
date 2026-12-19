// esumem.obj of c1.dll (0x10a25610 to 0x10a265d0, 3,937 bytes): struct/union/enum member layout. get_offset places a
// member in the struct being defined (alignment, bit-field flush, overflow check), Declarator_t::DefineMember is the
// grammar's member action, AppendNamelessMembers splices an anonymous struct/union's members into its parent, and
// def_moe defines one enumerator (and numbers it). Status: src/c1/esumem.md.
#define C1_FILE "esumem.c"
#include "c1.h"
#include <new>

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
struct Id_t;
struct declspec_t;
class Declarator_t;
class DLSymbolList_t;
class SBR;
class PrimaryParser;
class SLSymbolBucket_t { };
template<class T> class ForwardListIterator_t;
enum e_token_t { };
enum WarningNumber { WARNING_MAX = 0x7fffffff };
#define ERR(n) ((ErrorNumber)(n))
#define WARN(n) ((WarningNumber)(n))

struct Id_t {
    unsigned char m_x0[8];
    unsigned long m_flags;                           // +0x08 bit 18 (0x40000): a member name seen in a struct
};
class spId_t {                                       // an Id_t* handed around by value
public:
    Id_t* m_id;
};
class Type_t {                                       // 0x14 bytes
public:
    unsigned short m_code;                           // +0x00 bits 0..3 basic type, 0x100 modifier, 0x200 struct,
                                                     //       0x400 union/class tag, 0x103 array (low bits 0x10f)
    unsigned short m_quals;                          // +0x02 bit 5 (0x20): const
    Type_t const* m_next;                            // +0x04 the element/pointed-to type
    Symbol_t* m_tag;                                 // +0x08 the tag symbol of a struct/union/enum; array: element count
    Type_t const* getFirstNonArrayType() const;                                             // 0x10a05e40 (ecx)
    Type_t const* getMostBasicType() const;                                                 // 0x10a05e80 (eax)
    unsigned long getSizeofAllocation() const;                                              // 0x10a31ac0
    unsigned long getSizeofBasicType() const;                                               // 0x10a43430
    bool isConst() const;                                                                   // 0x10a264e0
    Symbol_t* getUDTTag() const;                                                            // 0x10a265b0
};
struct SLSymbolBucket {                              // a symbol's name slot (Symbol_t +8), chained per scope or per struct
    Id_t* m_id;                                      // +0x00
    SLSymbolBucket* m_next;                          // +0x04
};
struct MemberList {                                  // a struct symbol's member list (Symbol_t +0x30)
    int m_x0;
    SLSymbolBucket* m_head;                          // +0x04
    SLSymbolBucket* m_tail;                          // +0x08
};
class Symbol_t {                                     // variable size (sizeSymAlloc[kind])
public:
    unsigned char m_kind : 5;                        // +0x00 2 struct tag, 3 member, 4 function, 8, 0x15 ...
    unsigned char m_bits0 : 3;                       //       bit 5: cleared on copy
    unsigned char m_flags1;                          // +0x01 bit 6 (0x40): a member
    unsigned char m_flags2;                          // +0x02 bit 2: has an explicit alignment (AlignDict key m_ordinal)
    unsigned char m_pad3;
    unsigned char m_flags4;                          // +0x04 bit 0: has a const/volatile bit-field member? 1: nameless
                                                     //       bits 3, 4: anonymous struct / union member
    unsigned char m_pad5[3];
    SLSymbolBucket m_bucket;                         // +0x08 id, next
    unsigned char m_pad10[8];
    Type_t const* m_type;                            // +0x18
    unsigned long m_ordinal;                         // +0x1c bits 0..23: creation order (the AlignDict key)
    unsigned char m_pad20[4];
    unsigned long m_offset;                          // +0x24 member offset / enumerator value (+0x24, +0x28)
    unsigned long m_valueHi;                         // +0x28
    unsigned short m_align;                          // +0x2c [C] a struct's alignment
    unsigned short m_flagsE;                         // +0x2e bit 8 (0x100): has a const member; 0x400 const member; 0x2000
    MemberList* m_members;                           // +0x30
    Symbol_t(Symbol_t const*);                                                              // 0x10a26550
    unsigned short get_align() const;                                                       // 0x10a251c0
    void put_align(unsigned short);                                                         // 0x10a05ec0
};
struct s_StunArray {                                 // one level of the struct nesting stack, 0x18 bytes
    Symbol_t* m_sym;                                 // +0x00 the struct/union being defined
    unsigned char m_pad4[8];
    unsigned long m_cb;                              // +0x0c size so far (union: the largest member)
    unsigned short m_bitPending;                     // +0x10 bits used in a pending bit-field word
    unsigned char m_pad12[2];
    unsigned char m_bitState;                        // +0x14
    unsigned char m_flags;                           // +0x15 bit 0: struct (not union); bit 2: bit-field open
};
extern s_StunArray Stun_array[];                                                           // 0x10aa4938 (stride 0x18)
extern int StunDepth;                                                                      // 0x10a8bd98
extern unsigned int sizeSymAlloc[];                                                        // 0x10a8a3f0
extern __int64 Enum_val;                                                                   // 0x10a8bd10
extern bool PchReuseCVTypes;                                                               // 0x10a8bccf
extern bool Out_funcdef;                                                                   // 0x10ab1de3
extern unsigned char BlockScope;                                                           // 0x10aa54e2
extern char* SourceBrowserExt;                                                             // 0x10ab5eac
extern char* SourceBrowserNam;                                                             // 0x10ab5eb0
extern char sizeof_bt[16];                                                                 // 0x10a7524c
class SBR {
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4();
    virtual void v5(); virtual void v6(); virtual void v7();
    virtual void NoteSymbol(Symbol_t*);              // slot 8 (+0x20)
};
extern SBR* pSbr;                                                                          // 0x10a8bdac
class PrimaryParser { public: int* m_state; };
extern PrimaryParser* CurrentPrimaryParser;                                                // 0x10a8bdbc
// unnamed statics of the original
extern Id_t* g_idAbstract;                                                                 // 0x10a8ae80 the nameless id
extern struct PackItem { int m_x0; int m_x4; unsigned int m_pack; }** g_PackStack;         // 0x10a8a51c
extern Type_t const* DefaultIntType;                                                       // 0x10a8a584
extern bool g_fCxxComments;                                                                // 0x10a8b2ec
extern unsigned int LexState;                                                              // 0x10a8af8c
extern unsigned int LexState2;                                                             // 0x10a8af90
extern unsigned long NextKey;                                                              // 0x10a8af64 next symbol ordinal
extern s_dict_t* AlignDict;                                                                // 0x10a8ad58

class SymScope {                                     // the current scope (virtual)
public:
    virtual void v0();
    virtual void Declare(Symbol_t* sym);             // slot 1 (+4)
    virtual SLSymbolBucket* Lookup(Id_t* id);        // slot 2 (+8)
};
struct SymbolTableManager_t {
    SymScope* m_global;                              // +0x00
    SymScope* m_cur;                                 // +0x04
};
extern SymbolTableManager_t* SymTabMgr;                                                    // 0x10a8a5e0

struct declspec_t {                                  // 0x24 bytes
    unsigned char m_x0[0x18];
    Type_t const* type;                              // +0x18
    unsigned char m_x1c[8];
};
class Declarator_t {                                 // 0x40 bytes, from LIFE_3
public:
    enum DeclaratorKind_t { DK_Normal = 0, DK_Bitfield = 1, DK_Field = 2, DK_Function = 4, DK_Enumerator = 9 };
    Declarator_t(Id_t* id, DeclaratorKind_t kind);                                          // 0x10a214c0
    bool DefineMember(declspec_t* ds);                                                      // 0x10a26280
    void UpdateAlignmentOnSymbol();                                                         // 0x10a261a0
    Symbol_t* AttributeSymbol(declspec_t* ds);                                              // 0x10a33060
    Symbol_t* MakeSymbol(lifetime_e life) const;                                            // 0x10a2a530
    Symbol_t* CheckEntryAgainstSymbol(Symbol_t* sym);                                       // 0x10a335b0
    Id_t* m_id;                                      // +0x00
    Symbol_t* m_sym;                                 // +0x04
    unsigned char m_pad8[4];
    void* m_gtb;                                     // +0x0c grammar type builder (+0x24: declspec(align))
    Type_t const* m_type;                            // +0x10 (def_moe: the enum type)
    unsigned long m_class;                           // +0x14 storage class (low 3 bits; 3: static)
    unsigned char m_pad18[0x18];
    int m_kind;                                      // +0x30 DeclaratorKind_t
    unsigned char m_pad34[4];
    unsigned char m_flags38;                         // +0x38 bit 4: do not export to the PCH
    unsigned char m_pad39[2];
    unsigned char m_flags3b;                         // +0x3b bit 7: a friend/ctor-initialiser-ish: skip layout
    int m_pad3c;
};

// elsewhere
void __cdecl error(ErrorNumber, ...);
bool __cdecl warning(int, WarningNumber, ...);                                             // 0x10a50aa0
void __cdecl ExtensionUse(WarningNumber, ErrorNumber, ...);                                // 0x10a2ac90
bool __fastcall IsUnnamedTag(Symbol_t*);                                                   // 0x10a1c680
int __fastcall ovachk(__int64, __int64, int, unsigned short);                              // 0x10a1d250
void __fastcall def_bit_field(Symbol_t*, unsigned short);                                  // 0x10a25340
void __fastcall FixOffsetOfBitfield();                                                     // 0x10a26f00
bool __fastcall salign(unsigned short, unsigned long);                                     // 0x10a27150
void __fastcall member_insert(Symbol_t*);                                                  // 0x10a271b0
__int64 __fastcall cast_const(e_token_t, __int64, Type_t const*, Type_t const*);           // 0x10a5aef0
void __fastcall HandleBigValues(__int64 const&, Symbol_t*);

// esumem.obj
unsigned long __fastcall get_offset(Symbol_t*);
__int64 __fastcall IncrementEnum_val(__int64, Id_t*, Type_t const*);
Symbol_t* __fastcall def_moe(spId_t, Type_t const*, __int64);
Symbol_t* __fastcall GetUniqueMember(Id_t*);
Symbol_t* __fastcall GetUniqueMemberWorker(Id_t*, ForwardListIterator_t<SLSymbolBucket_t>*, Symbol_t*);
void __fastcall AppendNamelessMembers(Type_t const*);
Symbol_t* __fastcall CopyCtorSym(Symbol_t const*, lifetime_e);

// the iterator over a struct's member list, as GetUniqueMember builds it on the stack (the original's GetUniqueMemberWorker
// takes it in ecx; the mangled name's first two parameter types are the other way round, so the worker below casts)
template<class T> class ForwardListIterator_t {
public:
    bool m_fHasMembers;                              // +0x00
    SLSymbolBucket* m_cur;                           // +0x04
};

#define STUN() (Stun_array[StunDepth])

// AlignDict lookup keyed by a symbol's ordinal (DictValueAtKey inlined)
static __forceinline unsigned short ExplicitAlign(Symbol_t const* s)
{
    if (!(s->m_flags2 & 4))
        return 0;
    void* v = DictValueAtKey(AlignDict, (void*)(s->m_ordinal & 0xffffff));
    return (unsigned short)(unsigned long)v;
}

// the struct/union symbol or tag type behind a type, 0 for the rest
static __forceinline Symbol_t* TagOf(Type_t const* t)
{
    return (t->m_code & 0x600) ? t->m_tag : 0;
}

// @ 0x10a25610
unsigned long __fastcall get_offset(Symbol_t* sym)
{
    if ((STUN().m_flags & 1) && (STUN().m_sym->m_flags4 & 1)) {
        error(ERR(0x8b5), STUN().m_sym->m_type, STUN().m_sym);
        STUN().m_sym->m_flags4 &= ~1;
    }
    Type_t const* type = sym->m_type;
    unsigned long cb = type->getSizeofAllocation();
    if (cb == 0) {
        if ((type->m_code & 0x10f) == 0x103) {
            if (type->m_tag == 0) {
                if (!g_fCxxComments && !(LexState2 & 0x800)) {
                    error(ERR(0x855), sym);
                    return 0;
                }
                warning(4, WARN(200));
                sym->m_flags4 |= 1;
                type = type->m_next;
            } else {
                error(ERR(0x864), 0x7fffffff, 0);
                do {
                    type = type->m_next;
                } while ((type->m_code & 0x10f) == 0x103);
            }
            cb = type->getSizeofAllocation();
        }
        if (cb == 0) {
            Type_t const* t = type;
            while (t->m_code & 0x100)
                t = t->m_next;
            Symbol_t* tag = ((t->m_code & 0x400) || (t->m_code & 0x200)) ? t->m_tag : 0;
            if (!(tag->m_flags1 & 1)) {
                error(ERR(0x81f), sym, type, tag);
                return 0;
            }
        }
    }
    if ((STUN().m_flags & 1) && STUN().m_bitPending != 0) {
        FixOffsetOfBitfield();
        STUN().m_flags &= ~4;
        STUN().m_bitState = 0;
    }
    // the member's natural alignment: its element size capped by #pragma pack, a struct's own alignment, or its size
    Type_t const* elem = ((type->m_code & 0x10f) == 0x103) ? type->m_next->getFirstNonArrayType() : type;
    unsigned long pack = (*g_PackStack)->m_pack;
    unsigned long align;
    unsigned short ec = elem->m_code;
    if (!(ec & 0x100) && (ec & 0x230) && (unsigned long)(int)sizeof_bt[ec & 0xf] < pack)
        align = (int)sizeof_bt[ec & 0xf];
    else if (!(ec & 0x100) && ((ec >> 10) & 1))
        align = elem->m_tag->m_align;
    else
        align = elem->getSizeofAllocation();
    unsigned short a = ExplicitAlign(sym);
    if (((type->m_code >> 10) & 1)) {
        Symbol_t* tag = ((type->m_code >> 10) & 1) ? type->m_tag : 0;
        if (a < tag->get_align())
            a = tag->get_align();
    }
    if (ExplicitAlign(STUN().m_sym) < a)
        STUN().m_sym->put_align(a);
    salign((unsigned short)align, a);
    unsigned long off;
    if (STUN().m_flags & 1) {
        off = STUN().m_cb;
        if (!(sym->m_flags4 & 1)) {
            if (cb != 0 && ovachk((__int64)(int)off, (unsigned long)(cb - 1), 4, 1)) {
                error(ERR(0x829), STUN().m_sym, STUN().m_sym->m_type);
                return 0;
            }
            STUN().m_cb = off + cb;
        }
    } else {
        off = 0;
        if (STUN().m_cb < cb)
            STUN().m_cb = cb;
    }
    if ((type->m_code >> 10) & 1) {
        Symbol_t* tag = TagOf(type);
        sym->m_flags4 ^= (tag->m_flags4 ^ sym->m_flags4) & 1;
        STUN().m_sym->m_flags4 |= tag->m_flags4 & 2;
        bool hasConst = (type->m_code & 0x40f) == 0x403 || (tag->m_flagsE & 0x100);
        STUN().m_sym->m_flagsE = (STUN().m_sym->m_flagsE & ~0x100) | (hasConst ? 0x100 : 0);
    }
    return off;
}

// @ 0x10a25a60
// regs: the enumerator's type is DefaultIntType's basic type (a table switch on its size and signedness)
__int64 __fastcall IncrementEnum_val(__int64 prev, Id_t* id, Type_t const* type)
{
    __int64 v = Enum_val;
    bool overflow;
    unsigned short code = DefaultIntType->m_code;
    int kind = ((~(code >> 0xe) & 1) ? -1 : 1) * (int)sizeof_bt[code & 0xf];   // signed size: 1/2/4/8, negated for unsigned
    switch (kind) {
    case 8:  overflow = v + 1 < v; break;                   // __int64
    case 4:  overflow = (int)((unsigned)v + 1) < (int)(unsigned)v; break;
    case 2:  overflow = (short)((unsigned short)v + 1) < (short)(unsigned short)v; break;
    case 1:  overflow = (char)((unsigned char)v + 1) < (char)(unsigned char)v; break;
    case -1: overflow = (unsigned char)((unsigned char)v + 1) < (unsigned char)v; break;
    case -2: overflow = (unsigned short)((unsigned short)v + 1) < (unsigned short)v; break;
    case -4: overflow = (unsigned)v + 1 < (unsigned)v; break;
    default: overflow = (unsigned __int64)v + 1 < (unsigned __int64)v; break;
    }
    if (overflow && (((unsigned)v & (unsigned)(v >> 32)) != 0xffffffff))
        warning(1, WARN(0x154), (int)prev);
    return v + 1;
}

// @ 0x10a25bb0
// regs: value eax, sym ecx
void __fastcall HandleBigValues(__int64 const& value, Symbol_t* sym)
{
    int hi = (int)(value >> 32);
    unsigned lo = (unsigned)value;
    if (hi > 0 || ((hi >= 0 && lo > 0x7fffffff) || (hi < -1 || (hi < 0 && lo < 0x80000000))) && hi != 0) {
        if (g_fCxxComments) {
            warning(3, WARN(0x155));
            return;
        }
        warning(1, WARN(0x155));
    }
}

// @ 0x10a25c00
// regs: enumType eax (the identifier is the stack argument)
Symbol_t* __fastcall def_moe(spId_t id, Type_t const* enumType, __int64 value)
{
    if (enumType == 0)
        return 0;
    Symbol_t* tag = enumType->m_tag;
    Declarator_t* d = new (LIFE_3) Declarator_t(id.m_id, Declarator_t::DK_Enumerator);
    d->m_type = enumType;
    if (!(LexState & 0x4000) && !PchReuseCVTypes && !((tag->m_type->m_tag->m_ordinal >> 0x16) & 1))
        d->m_flags38 |= 0x10;
    Symbol_t* prev = 0;
    SLSymbolBucket* b = SymTabMgr->m_cur->Lookup(d->m_id);
    if (b) {
        Symbol_t* old = d->CheckEntryAgainstSymbol((Symbol_t*)b->m_id);
        if (old) {
            void* node = HeapManager::ActiveHeaps[3].AllocEven(8);       // a one-element result list
            if (node) {
                ((Symbol_t**)node)[0] = old;
                ((int*)node)[1] = 0;
                prev = old;
            }
        }
    }
    Symbol_t* sym;
    if (prev == 0) {
        sym = d->MakeSymbol((lifetime_e)-1);
        SymTabMgr->m_cur->Declare(sym);
    } else {
        error(ERR(0x826), prev);
        sym = prev;
    }
    if (tag->m_members == 0)
        return 0;
    HandleBigValues(value, sym);
    __int64 v = cast_const((e_token_t)0x2e, value, DefaultIntType, DefaultIntType);
    DictAtKeyPutValue((s_dict_t*)tag->m_members, id.m_id, sym);
    if ((sym->m_ordinal & 0xffffff) == 0) {
        if (NextKey >= 0x7fffffff)
            fatal(FatalNumber(0x37));
        sym->m_ordinal ^= (sym->m_ordinal ^ NextKey++) & 0xffffff;
    }
    sym->m_offset = (unsigned long)v;
    sym->m_valueHi = (unsigned long)(v >> 32);
    Enum_val = v;
    if (SourceBrowserNam && (!BlockScope || SourceBrowserExt))
        pSbr->NoteSymbol(sym);
    return sym;
}

// @ 0x10a25da0
// regs: id edx
Symbol_t* __fastcall GetUniqueMember(Id_t* id)
{
    if ((id->m_flags & 0x40000) && id != g_idAbstract) {
        Symbol_t* s = STUN().m_sym;
        ForwardListIterator_t<SLSymbolBucket_t> it;
        it.m_cur = s->m_members ? s->m_members->m_head : 0;
        it.m_fHasMembers = it.m_cur != 0;
        return GetUniqueMemberWorker((Id_t*)&it, (ForwardListIterator_t<SLSymbolBucket_t>*)id, s);
    }
    return 0;
}

// @ 0x10a25e00
// regs: it ecx, id edx (the mangled name's parameter types are swapped relative to the use)
Symbol_t* __fastcall GetUniqueMemberWorker(Id_t* itAsId, ForwardListIterator_t<SLSymbolBucket_t>* idAsIt, Symbol_t* s)
{
    ForwardListIterator_t<SLSymbolBucket_t>* it = (ForwardListIterator_t<SLSymbolBucket_t>*)itAsId;
    Id_t* id = (Id_t*)idAsIt;
    if (it->m_cur != 0) {
        while (it->m_cur->m_id != id) {
            if (it->m_cur != 0)
                it->m_cur = it->m_cur->m_next;
            if (it->m_cur == 0)
                return 0;
        }
        error(ERR(0x7e4), id, s->m_type);
    }
    return 0;
}

// a fresh symbol of the given kind in the lifetime-0 heap, named by id (Symbol_t's constructor, inlined)
static __forceinline Symbol_t* NewSym(unsigned kind, Id_t* id)
{
    char* p = (char*)HeapManager::ActiveHeaps[0].AllocEven((sizeSymAlloc[kind] + 3) & ~3);
    if (!p)
        return 0;
    *(unsigned char*)p = (*(unsigned char*)p & 0xe3) | kind;
    Symbol_t* s = (Symbol_t*)p;
    s->m_bucket.m_id = id;
    s->m_bucket.m_next = 0;
    return s;
}

// link a member symbol at the end of the current struct's member list
static __forceinline void AppendMember(Symbol_t* m)
{
    MemberList* l = STUN().m_sym->m_members;
    m->m_bucket.m_next = 0;
    if (l->m_tail == 0)
        l->m_head = &m->m_bucket;
    else
        l->m_tail->m_next = &m->m_bucket;
    l->m_tail = &m->m_bucket;
}

// @ 0x10a25e40
void __fastcall AppendNamelessMembers(Type_t const* type)
{
    STUN().m_sym->m_flags4 |= 2;
    Id_t* none = g_idAbstract;
    // the anonymous aggregate itself becomes a nameless member symbol
    Symbol_t* m = NewSym(3, none);
    m->m_flags1 |= 0x40;
    m->m_flags4 |= 8;
    m->m_type = type;
    unsigned long base = get_offset(m);
    Symbol_t* tag = type->m_tag;
    m->m_offset = base;
    STUN().m_sym->m_flags4 ^= (tag->m_flags4 ^ STUN().m_sym->m_flags4) & 1;
    bool hasConst = (tag->m_flagsE & 0x100) != 0;
    if (!hasConst) {
        Type_t const* t = type;
        while (t->m_code & 0x100)
            t = t->m_next;
        hasConst = (t->m_code & 0x40f) == 0x403;
    }
    STUN().m_sym->m_flagsE = (STUN().m_sym->m_flagsE & ~0x100) | (hasConst ? 0x100 : 0);
    if (m->m_bucket.m_id)
        m->m_bucket.m_id->m_flags |= 0x40000;
    AppendMember(m);
    // then each member of the anonymous aggregate, copied into the parent
    SLSymbolBucket* cur = tag->m_members ? tag->m_members->m_head : 0;
    for (;;) {
        none = g_idAbstract;
        if (cur == 0) {
            Symbol_t* pad = NewSym(3, none);
            pad->m_flags1 |= 0x40;
            pad->m_flags4 |= 0x10;
            pad->m_type = type;
            if (pad->m_bucket.m_id)
                pad->m_bucket.m_id->m_flags |= 0x40000;
            AppendMember(pad);
            STUN().m_bitPending = 0;
            return;
        }
        Symbol_t* src = (Symbol_t*)((char*)cur - 8);
        unsigned k = src->m_kind;
        if (k != 0x15 && k != 8 && k != 4) {
            Id_t* mid = cur->m_id;
            bool dup = false;
            if ((mid->m_flags & 0x40000) && mid != none) {
                MemberList* l = STUN().m_sym->m_members;
                ForwardListIterator_t<SLSymbolBucket_t> it;
                it.m_cur = l ? l->m_head : 0;
                it.m_fHasMembers = it.m_cur != 0;
                dup = GetUniqueMemberWorker((Id_t*)&it, (ForwardListIterator_t<SLSymbolBucket_t>*)mid, STUN().m_sym) != 0;
            }
            if (!dup) {
                Symbol_t* c = CopyCtorSym(src, LIFE_0);
                if (c->m_kind == 3)
                    ((unsigned char*)c)[0x2c] |= 4;
                else if (c->m_kind == 2)
                    ((unsigned char*)c)[0x2a] = 1;
                if (c->m_bucket.m_id)
                    c->m_bucket.m_id->m_flags |= 0x40000;
                AppendMember(c);
                if (SourceBrowserNam && (!BlockScope || SourceBrowserExt) &&
                    !((STUN().m_sym->m_type->m_tag->m_ordinal >> 0x16) & 1))
                    pSbr->NoteSymbol(c);
                if ((STUN().m_flags & 1) && (c->m_kind == 3 || c->m_kind == 2) &&
                    c->m_bucket.m_id != g_idAbstract && (c->m_flags4 & 0x18) == 0)
                    c->m_offset += base;
            }
        }
        cur = cur->m_next;
    }
}

// @ 0x10a261a0
void Declarator_t::UpdateAlignmentOnSymbol()
{
    Type_t const* t = m_sym->m_type;
    unsigned short code = t->m_code;
    if (!(code & 0x100) || (code & 0x10f) == 0x103) {
        while ((t->m_code & 0x10f) == 0x103)
            t = t->m_next;
        unsigned short a = *(unsigned short*)((char*)m_gtb + 0x24);      // the declspec(align) value
        if (a == 0 && ((t->m_code >> 10) & 1))
            a = t->m_tag->get_align();
        if (ExplicitAlign(m_sym) < a)
            m_sym->put_align(a);
    }
}

// @ 0x10a26280
bool Declarator_t::DefineMember(declspec_t* ds)
{
    if (StunDepth < 0) {
        error(ERR(0x7ec));
        return false;
    }
    Type_t const* dst = ds->type;
    if (m_id == 0) {
        Symbol_t* tag;
        if (!((dst->m_code >> 10) & 1) || (tag = dst->m_tag) == 0) {
            error(ERR(0x8a0), dst);
            return false;
        }
        ExtensionUse(WARN(0x9a3), ERR((int)dst));
        if (tag->m_flags1 & 1) {
            AppendNamelessMembers(dst);
            return false;
        }
        if (Out_funcdef)
            return false;
        error(ERR(0x7eb), tag);
        return false;
    }
    m_sym = AttributeSymbol(ds);
    if (m_sym == 0)
        return false;
    if (m_flags3b & 0x80) {
        if (CurrentPrimaryParser->m_state && *CurrentPrimaryParser->m_state == 0x15)
            error(ERR(0xeab), m_id);
        return true;
    }
    if (GetUniqueMember(m_id) != 0)
        return false;
    bool isConst = m_type->isConst();
    if (isConst)
        STUN().m_sym->m_flagsE |= 0x400;
    if ((m_class & 7) != 3) {
        Type_t const* t = m_type;
        if ((t->m_code & 0x10f) == 0x103) {
            Type_t const* e = t->m_next;
            unsigned short ec = e->m_code;
            if ((ec & 0x10) == 0) {
                if (((ec >> 10) & 1) && ((e->m_tag->m_flagsE >> 0xd) & 1))
                    STUN().m_sym->m_flagsE |= 0x2000;
            } else if (e->getSizeofBasicType() <= 2) {
                STUN().m_sym->m_flagsE |= 0x2000;
            }
        } else if (((t->m_code >> 10) & 1) && ((t->m_tag->m_flagsE >> 0xd) & 1)) {
            STUN().m_sym->m_flagsE |= 0x2000;
        }
    }
    if (m_kind == 1) {
        def_bit_field(m_sym, (unsigned short)(int)m_type->getMostBasicType());
    } else {
        if (m_sym->m_bucket.m_id != g_idAbstract) {
            UpdateAlignmentOnSymbol();
            m_sym->m_offset = get_offset(m_sym);
        }
        member_insert(m_sym);
        STUN().m_sym->m_flags4 ^= (m_sym->m_flags4 ^ STUN().m_sym->m_flags4) & 1;
        STUN().m_bitPending = 0;
    }
    if (SourceBrowserNam && (!BlockScope || SourceBrowserExt) && !IsUnnamedTag(STUN().m_sym))
        pSbr->NoteSymbol(m_sym);
    return false;
}

// @ 0x10a264e0
bool Type_t::isConst() const
{
    if ((m_code & 0x10f) == 0x103)
        return (m_next->getFirstNonArrayType()->m_quals >> 5) & 1;
    return (m_quals >> 5) & 1;
}

// @ 0x10a26510
// regs: sym edi
Symbol_t* __fastcall CopyCtorSym(Symbol_t const* sym, lifetime_e life)
{
    void* p = HeapManager::ActiveHeaps[0].AllocEven((sizeSymAlloc[sym->m_kind] + 3) & ~3);
    if (p)
        return new (p) Symbol_t(sym);
    return 0;
}

// @ 0x10a26550
// regs: this esi, src eax
Symbol_t::Symbol_t(Symbol_t const* src)
{
    memcpy(this, src, sizeSymAlloc[src->m_kind]);
    m_bits0 &= ~1;                                        // bit 5 of the first byte
    m_bucket.m_id = src->m_bucket.m_id;
    m_bucket.m_next = 0;
    if (src->m_kind == 4)
        m_members = src->m_members;
}

// @ 0x10a265b0
// regs: this eax
Symbol_t* Type_t::getUDTTag() const
{
    if (m_code & 0x600)
        return m_tag;
    return 0;
}
