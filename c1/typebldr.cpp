// typebldr.obj: the grammar's type builder. The parser hands it declaration specifiers (the core type), then each
// declarator operator (pointer, array, function) in source order; it chains Type_t nodes, checks them (arrays of
// functions, functions returning arrays/functions), sorts out calling conventions and finally hash-conses the type.
// Also GTBFormalList (a function declarator's formals) and two Type_t helpers. Status: src/c1/typebldr.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class DLSymbolList_t;
struct Id_t;
enum ErrorNumber2 { };
enum WarningNumber { };

#define POSKEY(p) (*(unsigned long const*)&(p))

class Type_t {                                       // 0x14 bytes, hash-consed by hash_type
public:
    unsigned short m_code;                           // +0x00 low 4 bits: 1 function, 2 pointer, 3 array, 5, 6; 0x100 derived
    unsigned short m_quals;                          // +0x02 low 3 bits: calling convention; 0x60 cv; 0x8: ; sign bit: managed
    union {
        Type_t const* m_base;                        // +0x04 what a derived type refers to
        struct ClassInfo* m_info;                    // +0x04 a class type: its record
    };
    union { long m_val; Type_t const* m_sub; };      // +0x08 array size / based symbol / formals
    Symbol_t* m_typedef;                             // +0x0c the typedef this type was spelled with
    unsigned int m_x10;                              // +0x10
    Type_t const* updateTypedef(Symbol_t* sym) const;                                       // 0x10a45310 (this eax, sym ecx)
    Type_t const* CommitAll(Type_t const* end);                                             // 0x10a452d0
    void SetFunctionInfo(DLSymbolList_t* formals, int kind);                                // 0x10a44800 (this esi)
    Type_t const* getFirstNonArrayType() const;                                             // 0x10a05e40
    unsigned short getQualifiers() const;                                                   // 0x10a05e10
    unsigned short getModifiers() const;                                                    // 0x10a28270
    Type_t const* updateModifiersAndQualifiers(unsigned short m) const;                     // 0x10a43300
    static char const* __fastcall pubGetCCString(unsigned short q)
    {
        static char const* const CCString[] = { "", "__cdecl ", "__fastcall ", "__stdcall ", "__thiscall ",
                                                "__clrcall ", "" };
        return CCString[q & 7];
    }
};
struct ClassInfo { int m_x0; unsigned char m_flags; };   // +0x04 bit 0: abstract

class Symbol_t {
public:
    unsigned char m_kind : 5;                        // +0x00 10: a typedef
    unsigned char m_bits0 : 3;
    unsigned char m_pad1[7];
    unsigned long m_unk8;                            // +0x08 (list nodes point here)
    Symbol_t* m_nextNode;                            // +0x0c link of formals lists
    unsigned char m_pad10[0x10];
    unsigned int m_sflags;                           // +0x20 low 3 bits storage class (7: typedef)
    unsigned short get_align() const;                                                       // 0x10a251c0 (this eax)
};

// A symbol list head: kind, first and last link (links point at the symbol's +8); the pool's operator new is
// SAClass<SymbolAllocator_t,1>'s
class SymbolAllocator_t : public SAClass<SymbolAllocator_t, 1> {
public:
    SymbolAllocator_t(int kind) : m_kind(kind), m_first(0), m_last(0) {}
    int m_kind;                                      // +0x00 2: formals
    void* m_first;                                   // +0x04
    void* m_last;                                    // +0x08
};
C1_SIZE(SymbolAllocator_t, 0xc);

struct class_t {                                     // storage class / qualifier words, 0x18 bytes
    unsigned int m_flags;                            // +0x00
    unsigned int m_w1;                               // +0x04
    unsigned short m_align;                          // +0x08 alignment
    unsigned short m_w2hi;
    unsigned int m_w3;                               // +0x0c
    unsigned int m_w4;                               // +0x10
    unsigned int m_w5;                               // +0x14
};
C1_SIZE(class_t, 0x18);

struct declspec_t {                                  // 0x24 bytes
    class_t cls;                                     // +0x00
    Type_t const* type;                              // +0x18
    Symbol_t* m_sym;                                 // +0x1c the typedef the type was spelled with
    void* m_fn;                                      // +0x20
};
C1_SIZE(declspec_t, 0x24);

class GTBModifiers {                                 // pointer/based modifiers
public:
    unsigned int m_flags;                            // +0x00 low 3: calling convention; 8; 0x10000 far, 0x20000
    Symbol_t* m_based;                               // +0x04
};

class GTBFormalList {                                // 0x0c bytes
public:
    enum FormalListKind_e { FLK_Unprototyped = 1, FLK_Ellipsis = 5, FLK_Prototype = 6 };
    void AddFormal(Symbol_t* sym);                                                          // 0x10a44870 (this eax)
    DLSymbolList_t* m_formals;                       // +0x00 the scope's formal list
    FormalListKind_e m_kind;                         // +0x04
    bool m_fOpen;                                    // +0x08 its scope is still open
};

class GrammarTypeBuilder {                           // 0x48 bytes, from LIFE_3
    LTCG_ROOTS;
public:
    void SetDeclSpecifiers(declspec_t const& ds);                                           // 0x10a44c70 (eax)
    void FinishType();                                                                      // 0x10a45220
    void AddDeclaratorModifiers(GTBModifiers const& m);                                     // 0x10a44c40
    void AddPointerTo(GTBModifiers const& a, GTBModifiers const& b);                        // 0x10a44900
    void AddArrayOf(__int64 n);                                                             // 0x10a44a20
    void AddFunctionReturning(GTBFormalList* formals);                                      // 0x10a44b90
private:
    void CheckToAddArray(Type_t* t);                                                        // 0x10a44980
    void CheckToAddFunction(Type_t* t);                                                     // 0x10a44a90
    void LinkDeclaratorIndirsToCoreTypeIndirs();                                            // 0x10a44d40
    unsigned short CheckCallingConvention(Type_t const* t, unsigned short cc);              // 0x10a44ec0
    void ProcessCallingConventions();                                                       // 0x10a44f40
public:
    Type_t const* m_core;                            // +0x00 the type from the specifiers
    Type_t* m_head;                                  // +0x04 declarator chain, outermost first
    Type_t* m_tail;                                  // +0x08
    GTBModifiers m_mods;                             // +0x0c modifiers awaiting a function/pointer
    unsigned char m_flags14;                         // +0x14 bit 0: a calling convention is in play
    unsigned char m_pad15[3];
    GTBFormalList* m_formals;                        // +0x18 the outermost function's formals
    class_t m_class;                                 // +0x1c copy of the specifiers' class_t
    Symbol_t* m_abstractSym;                         // +0x34 symbol for diagnostics (the typedef or an abstract one)
    Type_t const* m_result;                          // +0x38
    unsigned char m_flags3c;                         // +0x3c 1 error; 2; 4 no declarator; 8 formals kept; 0x10 function
    unsigned char m_pad3d[3];
    Id_t* m_id;                                      // +0x40
    unsigned int m_pad44;
};
C1_SIZE(GrammarTypeBuilder, 0x48);

struct PchC_s { unsigned char m_raw[0x9c8]; };
extern PchC_s PchC;                                                                        // 0x10a8b2e8
#define PC_cxx    (((unsigned char*)&PchC)[4])                                             // 0x10a8b2ec (C++ rules)
#define PC_fGz    (((unsigned char*)&PchC)[0x25])                                          // 0x10a8b30d default __stdcall
#define PC_fGr    (((unsigned char*)&PchC)[0x26])                                          // 0x10a8b30e default __fastcall
#define PC_fClr   (((unsigned char*)&PchC)[0x3b])                                          // 0x10a8b323 /clr
#define PC_fWarnClr (((unsigned char*)&PchC)[0x3f])                                        // 0x10a8b327
#define DEFAULT_CC (PC_fGr ? 2 : (PC_fGz ? 3 : 1))

class SymbolTableManager_t {
public:
    DLSymbolList_t* RemoveFormalsScope();                                                   // 0x10a56be0 (this esi)
};
extern SymbolTableManager_t* SymTabMgr;                                                    // 0x10a8a5e0

void __cdecl error(ErrorNumber2 n, ...);                                                   // 0x10a50590
bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
Type_t const* __fastcall hash_type(Type_t* t);                                             // 0x10a43640
bool __fastcall TypesAreEqualFullCheck(Type_t const* a, Type_t const* b);                  // 0x10a44220
Symbol_t* __fastcall MakeAbstractSymbol();                                                 // 0x10a2a970
Symbol_t* __fastcall CreateGlobalVoidFormalSymbol();                                       // 0x10a35230
GTBFormalList::FormalListKind_e __fastcall CheckFListType(DLSymbolList_t* list);           // 0x10a27e40
extern Symbol_t* g_voidFormal;                                                             // 0x10a8ad54
extern Type_t const* DefaultIntType;                                                       // 0x10a8a584

// ---------------------------------------------------------------------------------------------------- code

// @ 0x10a44870
// regs: this eax, sym [esp+4]
void GTBFormalList::AddFormal(Symbol_t* sym)
{
    if (!m_formals)
        m_formals = (DLSymbolList_t*) new (LIFE_2) SymbolAllocator_t(2);
    SymbolAllocator_t* list = (SymbolAllocator_t*)m_formals;
    void** node = sym ? (void**)&sym->m_unk8 : 0;
    if (sym)
        sym->m_nextNode = 0;
    if (list->m_last) {
        if (!g_voidFormal)
            g_voidFormal = CreateGlobalVoidFormalSymbol();
        // a formal list that already ends in (void) takes no more: start over
        if ((Symbol_t*)((char*)list->m_last - 8) != g_voidFormal) {
            ((void**)list->m_last)[1] = node;
            list->m_last = node;
            return;
        }
    }
    list->m_first = node;
    list->m_last = node;
}

// @ 0x10a44900
// regs: a esi, b edi
void GrammarTypeBuilder::AddPointerTo(GTBModifiers const& a, GTBModifiers const& b)
{
    unsigned short bq = (unsigned short)b.m_flags;
    unsigned int aflags = a.m_flags;
    if (bq & 7)
        m_flags14 |= 1;
    Type_t* t = (Type_t*) new (LIFE_3) char[0x14];
    t->m_code = 0x102;
    t->m_quals = bq | (unsigned short)aflags;
    t->m_sub = (Type_t const*)b.m_based;
    if ((aflags >> 16) & 1)
        t->m_code = 0x4102;
    else if ((aflags >> 17) & 1)
        t->m_code = 0x2102;
    if (!m_tail)
        m_head = t;
    else
        m_tail->m_base = t;
    m_tail = t;
}

// @ 0x10a44980
// regs: this esi, t edi
void GrammarTypeBuilder::CheckToAddArray(Type_t* t)
{
    if (m_head) {
        if (!m_abstractSym && m_core)
            m_abstractSym = m_core->m_typedef;
        if (t->m_val == 0 && (m_tail->m_code & 0x10f) == 0x103) {     // an unsized array inside an array
            error((ErrorNumber2)0x827, m_id);
            m_flags3c |= 1;
            t->m_val = 1;
        }
        if ((m_tail->m_code & 0x103) == 0x101) {                      // an array of functions: make it pointers
            if (!m_abstractSym)
                m_abstractSym = MakeAbstractSymbol();
            error((ErrorNumber2)0x82a, m_abstractSym);
            m_flags3c |= 1;
            t->m_val = 0;
            t->m_code = 0x102;
        }
    }
}

// @ 0x10a44a20
// regs: this eax, n [esp+4]
void GrammarTypeBuilder::AddArrayOf(__int64 n)
{
    if (n < 0) {
        error((ErrorNumber2)0x846);
        n = 1;
    }
    Type_t* t = (Type_t*) new (LIFE_3) char[0x14];
    t->m_code = 0x103;
    t->m_quals = 0;
    t->m_val = (long)n;
    CheckToAddArray(t);
    if (!m_tail)
        m_head = t;
    else
        m_tail->m_base = t;
    m_tail = t;
}

// @ 0x10a44a90
// the Type_t argument is dead; the node checked is m_tail
void GrammarTypeBuilder::CheckToAddFunction(Type_t*)
{
    m_flags14 |= 1;
    if (m_head) {
        switch (m_tail->m_code & 0x10f) {
        case 0x101:
        case 0x105: {                                // a function returning a function: returns a pointer to one
            error((ErrorNumber2)0x82b);
            GTBModifiers none = { 0, 0 };
            AddPointerTo(none, none);
            m_tail->m_code = 0x106;
            break;
        }
        case 0x102:
            m_tail->m_code = 0x106;
            break;
        case 0x103:                                  // a function returning an array
            error((ErrorNumber2)0x82c, m_id);
            m_tail->m_code = 0x106;
            m_tail->m_val = 0;
            break;
        default:
            break;
        }
        Type_t const* t = m_tail;
        Type_t const* core = ((t->m_code & 0x10f) == 0x103) ? t->m_base->getFirstNonArrayType() : t;
        if (core->m_quals & 8) {
            if (!m_abstractSym)
                m_abstractSym = MakeAbstractSymbol();
            error((ErrorNumber2)0x8a4, m_abstractSym);
            m_flags3c |= 1;
            m_tail->m_quals &= 0xffe7;
        }
    }
}

// @ 0x10a44b90
// regs: this edi, formals [esp+4]
void GrammarTypeBuilder::AddFunctionReturning(GTBFormalList* formals)
{
    bool first = (m_head == 0);
    m_flags3c |= 0x10;
    if (formals->m_fOpen)
        SymTabMgr->RemoveFormalsScope();
    if (formals->m_kind == GTBFormalList::FLK_Prototype)
        formals->m_kind = CheckFListType(formals->m_formals);
    Type_t* t = (Type_t*) new (LIFE_3) char[0x14];
    t->m_code = 0x101;
    t->m_quals = 0;
    t->m_val = 0;
    t->SetFunctionInfo(formals->m_formals, formals->m_kind);
    if (first) {
        unsigned short q = (unsigned short)m_mods.m_flags;
        if (q & 7) {                                 // a calling convention given before the declarator
            t->m_quals |= q & 7;
            m_mods.m_flags &= 0xfffffff8;
        }
    }
    CheckToAddFunction(t);
    if (!m_tail)
        m_head = t;
    else
        m_tail->m_base = t;
    m_tail = t;
    if (first) {
        m_flags3c |= 8;
        m_formals = formals;
    }
}

// @ 0x10a44c40
// regs: m edi, this esi
void GrammarTypeBuilder::AddDeclaratorModifiers(GTBModifiers const& m)
{
    if (m.m_flags & 8) {
        error((ErrorNumber2)0x9bd);
        m_flags3c |= 1;
    }
    m_mods = m;
}

// @ 0x10a44c70
// regs: ds eax, this esi
void GrammarTypeBuilder::SetDeclSpecifiers(declspec_t const& ds)
{
    Type_t const* type = ds.type;
    m_core = type;
    Symbol_t* sym = ds.m_sym;
    if (sym && sym->m_kind == 10 && (sym->m_sflags & 7) == 7)     // a typedef name: remember it in the type
        type = type->updateTypedef(sym);
    m_core = type;
    m_class = ds.cls;
    if (!ds.m_sym) {
        Type_t* h = m_head;
        if (h) {
            if ((h->m_code & 0x10f) == 0x103) {
                if (m_tail == h)
                    return;
                if (TypesAreEqualFullCheck(m_tail, h))
                    return;
            }
            m_class.m_align = 0;
        }
    } else if ((m_head == 0 || ((m_head->m_code & 0x10f) == 0x103 && (m_tail->m_code & 0x10f) == 0x103))
               && ds.m_sym->m_kind != 0 && ds.m_sym->m_kind < 0xf && ds.m_sym->m_kind != 5
               && m_class.m_align < ds.m_sym->get_align()) {
        m_class.m_align = ds.m_sym->get_align();
    }
}

// @ 0x10a44d40
// regs: this eax, t edi (dead)
void GrammarTypeBuilder::LinkDeclaratorIndirsToCoreTypeIndirs()
{
    Type_t const* core = m_core;
    if (!(core->m_code & 0x100)) {
        if (m_head) {
            if (((core->m_code >> 6) & 1) && (m_tail->m_code & 0x10f) == 0x103) {     // an array of void
                error((ErrorNumber2)0x886, m_id);
                m_flags3c |= 1;
                m_core = DefaultIntType;
            }
            if ((m_tail->m_code & 0x10f) == 0x103 && ((m_core->m_code >> 10) & 1) && (m_core->m_info->m_flags & 1)) {
                error((ErrorNumber2)0x8b9, m_id);    // an array of an abstract class
                m_flags3c |= 1;
            }
            if (((m_tail->m_code & 0x103) == 0x101 || (m_tail->m_code & 0x10f) == 0x105) && !PC_cxx) {
                Type_t const* t = m_core;
                unsigned short q = t->getQualifiers();
                if ((q & 0x60) && !((t->m_code >> 10) & 1)) {   // cv on a function's return type in C
                    warning(1, (WarningNumber)0xb4);
                    unsigned short mods = m_core->getModifiers();
                    m_core = m_core->updateModifiersAndQualifiers(mods | (q & 0xff9f));
                }
            }
            m_tail->m_base = m_core;
        }
        return;
    }
    // the core type is itself derived (a typedef of a pointer or array): copy its first node into the chain
    Type_t* copy = (Type_t*) new (LIFE_3) char[0x14];
    *copy = *core;
    unsigned short k = copy->m_code & 0x10f;
    if (k == 0x103)
        CheckToAddArray(copy);
    else if (k == 0x101 || k == 0x105)
        CheckToAddFunction(copy);
    if (!m_tail)
        m_head = m_tail = copy;
    else {
        m_tail->m_base = copy;
        m_tail = copy;
    }
}

// @ 0x10a44ec0
// regs: t eax, cc ecx (this is dead)
unsigned short GrammarTypeBuilder::CheckCallingConvention(Type_t const* t, unsigned short cc)
{
    if ((short)t->m_quals < 0) {                     // a managed function
        unsigned short c = cc & 7;
        if (c != 3 && c != 2) {
            if (!(PC_fWarnClr || c == 1))
                error((ErrorNumber2)0x8a9, 0x27, 0xcb);
            else
                goto fast;
        }
        cc = 1;
    }
fast:
    if ((cc & 7) == 2 && PC_fClr) {
        warning(1, (WarningNumber)0x231);
        cc = (cc & 0xfffb) | 3;
    }
    return cc;
}

// @ 0x10a44f40
// regs: this [esp+4]
void GrammarTypeBuilder::ProcessCallingConventions()
{
    Type_t const* end = m_tail->m_base;
    if (m_flags3c & 8)
        m_flags3c |= 2;
    Type_t* cur = m_head;
    Type_t* prev = 0;
    for (;;) {
        if (cur == end || TypesAreEqualFullCheck(cur, end))
            return;
        unsigned short cc = cur->m_quals & 7;
        unsigned short use;
        if (cc == 0) {
            if ((cur->m_code & 0x103) != 0x101)
                goto next;
            if (cur != m_head && !TypesAreEqualFullCheck(cur, m_head)) {
                // an inner function: inherit the convention of what encloses it
                Type_t const* p = prev;
                if ((p->m_code & 0x10f) == 0x103)
                    p = p->m_base->getFirstNonArrayType();
                use = p->m_quals & 7;
                if (use == 0 || use == 7) {
                    if ((short)cur->m_quals < 0)
                        use = 1;
                    else
                        use = DEFAULT_CC;
                    prev->m_quals |= use;
                }
                cur->m_quals |= use;
                goto next;
            }
            // the outermost function: the convention comes from the modifiers, else the default
            use = (unsigned short)m_mods.m_flags;
            m_mods.m_flags &= 0xfffffff8;
            use &= 7;
            if (use != 0 && use != 7) {
                cur->m_quals |= use;
                goto next;
            }
            m_flags3c &= 0xfd;
            if ((short)cur->m_quals < 0)
                cur->m_quals |= 1;
            else
                cur->m_quals |= DEFAULT_CC;
            goto next;
        }
        cur->m_quals &= 0xfff8;
        switch (cur->m_code & 0x10f) {
        case 0x101:
        case 0x105:
            use = CheckCallingConvention(cur, cc);
            if ((use & 7) == 4 && (cur->m_code & 0x10f) != 0x105)
                error((ErrorNumber2)0xf19, 0xce);                 // __thiscall on a non-member function
            if (cur != m_head && !TypesAreEqualFullCheck(cur, m_head)) {
                prev->m_quals |= use;
                cur->m_quals |= use;
                goto next;
            }
            break;
        case 0x102:
            error((ErrorNumber2)0x875, 0x2f);
            m_flags3c |= 1;
            goto next;
        case 0x106:
            use = cc;
            if (cur->m_base != end && !TypesAreEqualFullCheck(cur->m_base, end))
                use = CheckCallingConvention(cur, cc);
            if (((Type_t*)m_core)->m_code != 0 && (m_core->m_code & 0x103) == 0x101) {
                Type_t const* c = m_core;
                if ((c->m_code & 0x10f) == 0x103)
                    c = c->m_base->getFirstNonArrayType();
                if ((c->m_quals & 7) != use)
                    warning(1, (WarningNumber)0x1b8, Type_t::pubGetCCString(m_core->m_quals), Type_t::pubGetCCString(use));
            }
            break;
        default:
            goto next;
        }
        cur->m_quals |= use;
    next:
        prev = cur;
        cur = (Type_t*)cur->m_base;
    }
}

// @ 0x10a45220
// regs: this esi
void GrammarTypeBuilder::FinishType()
{
    Type_t const* t;
    if (!m_head) {
        if ((unsigned short)m_mods.m_flags) {
            warning(1, (WarningNumber)0xe5);         // modifiers with nothing to apply to
            m_mods.m_flags = 0;
            m_mods.m_based = 0;
        }
        m_flags3c |= 4;
        t = m_core;
    } else {
        LinkDeclaratorIndirsToCoreTypeIndirs();
        if (m_flags14 & 1)
            ProcessCallingConventions();
        if ((unsigned short)m_mods.m_flags) {
            warning(1, (WarningNumber)0xe5);
            m_mods.m_flags = 0;
            m_mods.m_based = 0;
        }
        Type_t const* end = m_tail->m_base;
        Type_t* h = m_head;
        if (h != end && !TypesAreEqualFullCheck(h, end)) {
            h->m_base = const_cast<Type_t*>(h->m_base)->CommitAll(end);
            t = hash_type(h);
        } else {
            t = h;
        }
    }
    m_result = t;
    if (!t) {
        m_flags3c |= 1;
        m_result = DefaultIntType;
    }
}

// @ 0x10a452d0
Type_t const* Type_t::CommitAll(Type_t const* end)
{
    if (this != end && !TypesAreEqualFullCheck(this, end)) {
        m_base = const_cast<Type_t*>(m_base)->CommitAll(end);
        return hash_type(this);
    }
    return this;
}

// @ 0x10a45310
// regs: this eax, sym ecx
Type_t const* Type_t::updateTypedef(Symbol_t* sym) const
{
    if (m_typedef != sym) {
        Type_t t = *this;
        t.m_typedef = sym;
        return hash_type(&t);
    }
    return this;
}
