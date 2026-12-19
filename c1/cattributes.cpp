// cattributes.obj: C++/CLI-era custom attributes ([attribute(...)] syntax): the CAttributeInfo objects built while
// parsing an attribute list (the built-in "attribute" attribute and user-defined attribute classes), their
// application to symbols, target validation and consistency checks. Status: src/c1/cattributes.md.
#include "c1.h"
#include <stdio.h>

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class SymbolTableManager_t;
struct s_tree;
enum ErrorNumber2 { };
enum MessageNumber { };
enum e_token_t { };
enum CAttributeUsage_e { };                          // 1 assembly, 2 module, 4 class, 8 struct, 0x10 enum, 0x20 ctor,
                                                     // 0x40 method, 0x80 property, 0x100 field, 0x200 event,
                                                     // 0x400 interface, 0x800 parameter, 0x1000 delegate, 0x2000 return
struct Id_t { unsigned int m_unk0; char* m_name; unsigned int m_flags; };
class spId_t { public: Id_t* m_id; };                // an Id_t* handed around by value

struct s_tree {                                      // an expression tree node (the fields attribute arguments use)
    short m_op;                                      // +0x00 3: a string literal; 0x21: a cast
    unsigned char m_pad2[6];
    Type_t const* m_type;                            // +0x08
    unsigned char m_pad0c[4];
    unsigned long m_valLo;                           // +0x10
    unsigned long m_valHi;                           // +0x14
    unsigned char m_pad18[2];
    unsigned char m_fWide;                           // +0x16 bit 0: the literal is already wide
};

struct ClassInfo {                                   // an attribute class's record
    unsigned char m_x0;
    unsigned char m_flags;                           // +0x01 bit 0: defined
    unsigned char m_pad2[6];
    Id_t* m_id;                                      // +0x08
    unsigned char m_pad0c[0x24];
    struct MemberList { unsigned int m_u0; struct MemberNode* m_first; }* m_members;   // +0x30
    unsigned int m_validTargets;                     // +0x34 the AttributeUsage targets (0: not an attribute class)
};
struct MemberNode {                                  // links point at the member symbol's +8
    Id_t* m_id;                                      // +0x00
    MemberNode* m_next;                              // +0x04
    unsigned int m_pad8, m_padc;
    Type_t const* m_type;                            // +0x10
};

class Type_t {
public:
    unsigned short m_code;                           // +0x00
    unsigned short m_quals;                          // +0x02
    union { Type_t const* m_base; ClassInfo* m_info; };   // +0x04
    bool isWchar_t() const;                                                                 // 0x10a1c6a0
    bool isUnsigned() const;                                                                // 0x10a1d780
};

class CAttributeInfo;
struct SymAttr {                                     // a symbol's attribute list node, 0xc bytes
    int m_kind;                                      // +0x00 0xc: the symbol's c-attributes
    SymAttr* m_next;                                 // +0x04
    CAttributeInfo* m_attrs;                         // +0x08
};
class Symbol_t {
public:
    unsigned char m_pad0[8];
    Id_t* m_id;                                      // +0x08
    unsigned char m_pad0c[4];
    SymAttr* m_attrs;                                // +0x10
    unsigned char m_pad14[4];
    Type_t const* m_type;                            // +0x18
    void SetCAttributes(CAttributeInfo* attrs);                                             // 0x10a63d70 (this edi, attrs ebx)
};

class CAttributePropertyInfo {                       // 0x20 bytes: one named property value
public:
    Symbol_t* m_sym;                                 // +0x00 the property or field
    int m_kind;                                      // +0x04 1 integer, 2 narrow string, 3 wide string
    CAttributePropertyInfo* m_next;                  // +0x08
    unsigned int m_pad0c;
    union { __int64 m_int; char const* m_str; unsigned short const* m_wstr; };   // +0x10
    s_tree* m_tree;                                  // +0x18 the argument expression
    unsigned int m_pad1c;
};
C1_SIZE(CAttributePropertyInfo, 0x20);

class CAttributeInfo {                               // 0x1c bytes
public:
    virtual bool IsRepeatable() const = 0;                                                  // +0x00
    virtual Id_t* GetIdentifier() const = 0;                                                // +0x04
    virtual void ProcessNamedArg(spId_t const& name, s_tree* value) = 0;                    // +0x08
    virtual void ProcessUnnamedArg(__int64 value) = 0;                                      // +0x0c
    virtual unsigned int GetValidTargets() const = 0;                                       // +0x10
    virtual void ApplyToSymbol(Symbol_t* sym) = 0;                                          // +0x14
    virtual bool IsEqualTo(CAttributeInfo* other) const = 0;                                // +0x18
    int m_life;                                      // +0x04 heap the node's properties come from
    int m_kind;                                      // +0x08 0: the "attribute" attribute, 1: a custom attribute
    unsigned int m_target;                           // +0x0c the target it was given (0x3fff: not yet known)
    CAttributeInfo* m_next;                          // +0x10
    struct ClassInfo* m_class;                       // +0x14 the attribute class (custom attributes)
};

class CAttributeAttributeInfo : public CAttributeInfo {   // [attribute(targets)]
public:
    virtual bool IsRepeatable() const;                                                      // 0x10a63790
    virtual Id_t* GetIdentifier() const;                                                    // 0x10a637a0
    virtual void ProcessNamedArg(spId_t const& name, s_tree* value);                        // 0x10a637b0
    virtual void ProcessUnnamedArg(__int64 value);                                          // 0x10a637e0
    virtual unsigned int GetValidTargets() const;                                           // 0x10a63780
    virtual void ApplyToSymbol(Symbol_t* sym);                                              // 0x10a63810
    virtual bool IsEqualTo(CAttributeInfo* other) const;                                    // 0x10a63840
    unsigned int m_targets;                          // +0x18 the AttributeUsage target mask
};

class CCustomAttributeInfo : public CAttributeInfo {      // a user-defined attribute class
public:
    virtual bool IsRepeatable() const;                                                      // 0x10a63880
    virtual Id_t* GetIdentifier() const;                                                    // 0x10a63870
    virtual void ProcessNamedArg(spId_t const& name, s_tree* value);                        // 0x10a63890
    virtual void ProcessUnnamedArg(__int64 value);                                          // 0x10a63a90
    virtual unsigned int GetValidTargets() const;                                           // 0x10a63860
    virtual void ApplyToSymbol(Symbol_t* sym);                                              // 0x10a223a0 (elsewhere)
    virtual bool IsEqualTo(CAttributeInfo* other) const;                                    // 0x10a63ab0
    CAttributePropertyInfo* m_props;                 // +0x18 named properties given so far (newest first)
    void AddProperty(Symbol_t* sym, s_tree* tree, char const* s);                           // 0x10a63bf0 (this esi)
    void AddProperty(Symbol_t* sym, s_tree* tree, unsigned short const* s);                 // 0x10a63c50 (this esi)
    void AddProperty(Symbol_t* sym, s_tree* tree, __int64 v);                               // 0x10a63cb0 (this esi)
    CAttributePropertyInfo* FindProperty(char const* name);                                 // 0x10a63d20 (this eax, name esi)
};
// the node layout both subclasses share: vptr, then
C1_SIZE(CAttributeAttributeInfo, 0x1c);

struct CAttributeTarget { char const* m_name; unsigned int m_usage; char const* m_pad; };   // 12-byte rows

class FoundSymbol_t { public: Symbol_t* m_sym; };
class SymbolTableManager_t {
public:
    FoundSymbol_t* GetSymbol(Id_t* id) const;                                               // 0x10a56e20
};
extern SymbolTableManager_t* SymTabMgr;                                                    // 0x10a8a5e0
Id_t* __fastcall GetIdForString(char const* s);                                            // 0x10a06de0
unsigned short* __fastcall ANSIToW(char const* s, lifetime_e life);                        // 0x10a19bf0
__int64 __fastcall con_e(s_tree* t);                                                       // 0x10a29e50
__int64 __fastcall cast_const(e_token_t tok, __int64 v, Type_t const* to, Type_t const* from);   // 0x10a5aef0
void __cdecl error(ErrorNumber2 n, ...);                                                   // 0x10a50590
void __cdecl message_continuation(MessageNumber n, ...);                                   // 0x10a50e40
__declspec(noreturn) void __cdecl fatal(FatalNumber n);                                    // 0x10a508b0

// the attribute being parsed (the grammar calls BeginCAttribute..., ProcessCAttribute...Arg in order)
extern unsigned short* TmpReuseWCharBuf;                                                   // 0x10aa9d60
extern unsigned char g_attrFlag;                                                           // 0x10a89817
extern CAttributeInfo* g_curAttr;                                                          // 0x10a89820
extern unsigned int g_attrTarget;                                                          // 0x10a89824 default target
extern int g_namedArgs;                                                                    // 0x10a89828
extern int g_unnamedArgs;                                                                  // 0x10a8982c
extern CAttributeTarget CAttributeTargets[];                                               // 0x10a75138, name == 0 ends

class Buffer {
public:
    unsigned char* m_base;
    unsigned char* m_cur;                            // +0x04 end of the data written
    unsigned char m_unk08[0x1c];
    int Append(unsigned char* pb, long cb, unsigned char** ppOut);                          // 0x10a0e260
};
class TextBuffer : public Buffer {
public:
    TextBuffer(lifetime_e life, long cb);                                                   // 0x10a0e700
    void __cdecl Format(char const* fmt, ...);                                              // 0x10a0e3e0
    ~TextBuffer();
};

// ---------------------------------------------------------------------------------------------------- code

// @ 0x10a631c0
// a static helper: error 0xc2b "attribute not valid on this target", then a continuation listing the valid targets
static void ReportBadAttributeTarget(CAttributeInfo* attr, Id_t* id)
{
    unsigned int valid = attr->GetValidTargets();
    TextBuffer list(LIFE_3, 0x1000);
    for (CAttributeTarget* t = CAttributeTargets; t->m_name; ++t) {
        if (valid & t->m_usage) {
            if (list.m_cur - list.m_base > 0) {
                unsigned char* out;
                if (!list.Append((unsigned char*)", ", 2, &out))
                    fatal((FatalNumber)0x3c);
            }
            list.Format("'%s'", t->m_name);
        }
    }
    error((ErrorNumber2)0xc2b, (unsigned int)attr->m_class, id->m_name);
    message_continuation((MessageNumber)0x1a0e, list.m_base);
}

// @ 0x10a632f0
// regs: all three arguments on the stack
bool __fastcall CheckCAttributeConsistency(Symbol_t* sym, CAttributeInfo* mine, CAttributeInfo* theirs)
{
    if (!mine || !theirs)
        return true;
    size_t n = 0;
    for (CAttributeInfo* a = mine; a; a = a->m_next)
        ++n;
    unsigned char* used = (unsigned char*)HeapManager::ActiveHeaps[0].AllocEven((n + 3) & ~3u);
    if ((int)n > 0)
        memset(used, 0, n);
    bool ok = true;
    size_t matched = 0;
    for (;;) {
        size_t i = 0;
        CAttributeInfo* a = mine;
        do {
            if (!used[i] && theirs->IsEqualTo(a)) {
                ++matched;
                used[i] = 1;
                break;
            }
            a = a->m_next;
            ++i;
        } while (a);
        if (i == n)
            ok = false;
        theirs = theirs->m_next;
        if (!theirs) {
            if (matched == n && ok)
                return true;
            error((ErrorNumber2)0xc5b, sym);
            return false;
        }
    }
}

// @ 0x10a633e0
// regs: attrs ecx (the new list), sym eax
void __fastcall ApplyCAttributesToSymbol(CAttributeInfo* attrs, Symbol_t* sym)
{
    if (!attrs)
        return;
    for (SymAttr* a = sym->m_attrs; a; a = a->m_next) {
        if (a->m_kind == 0xc) {
            if (a && a->m_attrs) {                   // the symbol already has some: the new ones must agree
                CheckCAttributeConsistency(sym, attrs, a->m_attrs);
                return;
            }
            break;
        }
    }
    CAttributeInfo* a = attrs;
    do {
        a->ApplyToSymbol(sym);
        a = a->m_next;
    } while (a);
    sym->SetCAttributes(attrs);
}

// @ 0x10a63440
// regs: list eax; defTarget, usage and id on the stack
CAttributeInfo* __fastcall ClaimCAttributes(Id_t* id, CAttributeInfo* list, unsigned int defTarget, CAttributeUsage_e usage)
{
    CAttributeInfo* kept = 0;
    while (list) {
        CAttributeInfo* next = list->m_next;
        if (list->m_target == 0x3fff)
            list->m_target = defTarget;
        unsigned int valid = list->GetValidTargets();
        unsigned int target = list->m_target;
        if (!((unsigned int)usage & target)) {
            CAttributeTarget* t = CAttributeTargets;
            while (t->m_usage != target)
                ++t;
            error((ErrorNumber2)0xea8, list->GetIdentifier()->m_name, t->m_name);
        } else if (!(valid & target)) {
            ReportBadAttributeTarget(list, id);
        } else {
            list->m_next = kept;
            kept = list;
        }
        list = next;
    }
    return kept;
}

// @ 0x10a634d0
// regs: id eax
CAttributeUsage_e __fastcall GetCAttributeTarget(Id_t* id)
{
    for (CAttributeTarget* t = CAttributeTargets; t->m_name; ++t) {
        if (strcmp(id->m_name, t->m_name) == 0)
            return (CAttributeUsage_e)t->m_usage;
    }
    return (CAttributeUsage_e)0;
}

// @ 0x10a63530
// regs: tag eax
void __fastcall BeginCAttributeWithTag(Symbol_t* tag, lifetime_e life)
{
    unsigned short code = tag->m_type->m_code;
    if ((code & 0x40f) != 0x402) {
        error((ErrorNumber2)0x921, tag->m_id);
        return;
    }
    ClassInfo* info = ((code >> 10) & 1) ? tag->m_type->m_info : 0;
    if (!(info->m_flags & 1)) {
        error((ErrorNumber2)0x7eb, info);
        return;
    }
    if (info->m_validTargets == 0) {
        error((ErrorNumber2)0x921, info->m_id);
        return;
    }
    CCustomAttributeInfo* a = (CCustomAttributeInfo*)HeapManager::ActiveHeaps[0].AllocEven(0x1c);
    if (a) {
        a->m_life = 0;
        a->m_kind = 1;
        a->m_target = g_attrTarget;
        a->m_next = 0;
        a->m_class = info;
        a->m_props = 0;
    }
    g_curAttr = a;
    g_namedArgs = 0;
    g_unnamedArgs = 0;
    g_attrFlag = 0;
}

// @ 0x10a63600
// regs: name on the stack
void __fastcall BeginCAttributeWithIdent(spId_t const& name, lifetime_e life)
{
    if (name.m_id != GetIdForString("source_annotation_attribute") && name.m_id != GetIdForString("source_annotation_at")) {
        char* buf = (char*)&TmpReuseWCharBuf;
        sprintf_s(buf, 0x8000, "%s%s", name.m_id->m_name, "Attribute");
        FoundSymbol_t* f = SymTabMgr->GetSymbol(GetIdForString(buf));
        if (f)
            BeginCAttributeWithTag(f->m_sym, life);
        else
            error((ErrorNumber2)0x921, name.m_id);
        return;
    }
    CAttributeAttributeInfo* a = (CAttributeAttributeInfo*)HeapManager::ActiveHeaps[0].AllocEven(0x1c);
    if (a) {
        a->m_life = 0;
        a->m_kind = 0;
        a->m_target = g_attrTarget;
        a->m_next = 0;
        a->m_targets = 0x3fff;
    }
    g_curAttr = a;
    g_namedArgs = 0;
    g_unnamedArgs = 0;
    g_attrFlag = 0;
}

// @ 0x10a636f0
void __fastcall ProcessCAttributeUnnamedArg(__int64 v)
{
    if (!g_curAttr)
        return;
    if (g_namedArgs != 0) {                          // positional arguments must come first
        error((ErrorNumber2)0xd81, (unsigned int)g_curAttr->m_class);
        return;
    }
    g_curAttr->ProcessUnnamedArg(v);
    ++g_unnamedArgs;
}

// @ 0x10a63740
void __fastcall ProcessCAttributeDefaultArg(s_tree* value)
{
    if (!g_curAttr)
        return;
    spId_t name;
    name.m_id = g_curAttr->GetIdentifier();
    g_curAttr->ProcessNamedArg(name, value);
    ++g_namedArgs;
}

// @ 0x10a63780
unsigned int CAttributeAttributeInfo::GetValidTargets() const { return 8; }

// @ 0x10a63790
bool CAttributeAttributeInfo::IsRepeatable() const { return false; }

// @ 0x10a637a0
Id_t* CAttributeAttributeInfo::GetIdentifier() const { return GetIdForString("attribute"); }

// @ 0x10a637b0
void CAttributeAttributeInfo::ProcessNamedArg(spId_t const& name, s_tree*)
{
    error((ErrorNumber2)0xcfa, name.m_id->m_name, GetIdentifier()->m_name);
}

// @ 0x10a637e0
void CAttributeAttributeInfo::ProcessUnnamedArg(__int64 v)
{
    if (g_unnamedArgs != 0) {
        error((ErrorNumber2)0xcfd, GetIdentifier()->m_name);
        return;
    }
    m_targets = (unsigned int)v;
}

// @ 0x10a63810
void CAttributeAttributeInfo::ApplyToSymbol(Symbol_t* sym)
{
    unsigned int* validTargets = (unsigned int*)((char*)sym + 0x34);
    if (*validTargets != 0) {
        error((ErrorNumber2)0xcf7, GetIdentifier()->m_name);
        return;
    }
    *validTargets = m_targets;
}

// @ 0x10a63840
bool CAttributeAttributeInfo::IsEqualTo(CAttributeInfo* other) const
{
    if (other->m_kind != 0)
        return false;
    return ((CAttributeAttributeInfo*)other)->m_targets == m_targets;
}

// @ 0x10a63860
unsigned int CCustomAttributeInfo::GetValidTargets() const { return m_class->m_validTargets; }

// @ 0x10a63870
Id_t* CCustomAttributeInfo::GetIdentifier() const { return m_class->m_id; }

// @ 0x10a63880
bool CCustomAttributeInfo::IsRepeatable() const { return true; }

// @ 0x10a63890
void CCustomAttributeInfo::ProcessNamedArg(spId_t const& name, s_tree* value)
{
    MemberNode* m = m_class->m_members ? m_class->m_members->m_first : 0;
    for (; m; m = m->m_next) {
        if (m->m_id != name.m_id)
            continue;
        Symbol_t* sym = (Symbol_t*)((char*)m - 8);
        if (!sym)
            break;
        if (FindProperty(name.m_id->m_name)) {       // given twice
            error((ErrorNumber2)0xcfc, m->m_id->m_name, GetIdentifier()->m_name);
            return;
        }
        Type_t const* pt = m->m_type;                // the property's type
        Type_t const* vt = value->m_type;
        if (pt->m_code & 0x210) {                    // an integral/enum property
            if (!(vt->m_code & 0x210)) {
                error((ErrorNumber2)0x988, 0x2e, vt, pt);
                return;
            }
            value->m_type = pt;
            if (value->m_op == 0x21)
                *(__int64*)&value->m_valLo = cast_const((e_token_t)value->m_valHi, ((__int64)value->m_valLo << 32) | 0x20, vt, (Type_t const*)value->m_valHi);
            AddProperty(sym, value, con_e(value));
            return;
        }
        if ((pt->m_code & 0x10f) == 0x102 && !(pt->m_base->m_code & 0x100)) {   // a pointer to char / wchar_t
            unsigned short ec = pt->m_base->m_code;
            Type_t const* elem = pt->m_base;
            if ((ec & 0x1fff) == 0x11) {
                if (value->m_op == 3 && !(value->m_fWide & 1)) {
                    AddProperty(sym, value, (char const*)value->m_valLo);
                    return;
                }
                error((ErrorNumber2)0x988, 0x2e, vt, pt);
                return;
            }
            if (elem->isWchar_t() || ((ec & 0x1f) == 0x12 && elem->isUnsigned())) {
                if (value->m_op == 3) {
                    if (!(value->m_fWide & 1))
                        AddProperty(sym, value, (unsigned short const*)ANSIToW((char const*)value->m_valLo, LIFE_3));
                    else
                        AddProperty(sym, value, (unsigned short const*)value->m_valLo);
                    return;
                }
                error((ErrorNumber2)0x988, 0x2e, vt, pt);
                return;
            }
        }
        break;
    }
    error((ErrorNumber2)0xcfa, name.m_id->m_name, GetIdentifier()->m_name);
}

// @ 0x10a63a90
void CCustomAttributeInfo::ProcessUnnamedArg(__int64)
{
    error((ErrorNumber2)0xce8, GetIdentifier()->m_name);
}

// @ 0x10a63ab0
// equal when both give the same set of (property, value) pairs
bool CCustomAttributeInfo::IsEqualTo(CAttributeInfo* other) const
{
    if (other->m_kind != 1)
        return false;
    CCustomAttributeInfo* o = (CCustomAttributeInfo*)other;
    int n1 = 0, n2 = 0;
    for (CAttributePropertyInfo* p = m_props; p; p = p->m_next) ++n1;
    for (CAttributePropertyInfo* p = o->m_props; p; p = p->m_next) ++n2;
    if (n1 != n2)
        return false;
    for (CAttributePropertyInfo* p = m_props; p; p = p->m_next) {
        bool found = false;
        for (CAttributePropertyInfo* q = o->m_props; q; q = q->m_next) {
            if (q->m_sym != p->m_sym || q->m_kind != p->m_kind)
                continue;
            bool same;
            if (p->m_kind == 1)
                same = q->m_int == p->m_int;
            else if (p->m_kind == 2)
                same = strcmp(q->m_str, p->m_str) == 0;
            else if (p->m_kind == 3)
                same = wcscmp((wchar_t const*)q->m_wstr, (wchar_t const*)p->m_wstr) == 0;
            else
                continue;
            if (same)
                found = true;
        }
        if (!found)
            return false;
    }
    return true;
}

// @ 0x10a63bf0
// regs: this esi
void CCustomAttributeInfo::AddProperty(Symbol_t* sym, s_tree* tree, char const* s)
{
    CAttributePropertyInfo* p = (CAttributePropertyInfo*)HeapManager::ActiveHeaps[m_life].AllocEven(0x20);
    if (p) {
        p->m_sym = sym;
        p->m_kind = 2;
        p->m_next = 0;
        p->m_str = s;
        p->m_tree = tree;
    }
    p->m_next = m_props;                             // (the original links through p unconditionally)
    m_props = p;
}

// @ 0x10a63c50
// regs: this esi
void CCustomAttributeInfo::AddProperty(Symbol_t* sym, s_tree* tree, unsigned short const* s)
{
    CAttributePropertyInfo* p = (CAttributePropertyInfo*)HeapManager::ActiveHeaps[m_life].AllocEven(0x20);
    if (p) {
        p->m_sym = sym;
        p->m_kind = 3;
        p->m_next = 0;
        p->m_wstr = s;
        p->m_tree = tree;
    }
    p->m_next = m_props;
    m_props = p;
}

// @ 0x10a63cb0
// regs: this esi
void CCustomAttributeInfo::AddProperty(Symbol_t* sym, s_tree* tree, __int64 v)
{
    CAttributePropertyInfo* p = (CAttributePropertyInfo*)HeapManager::ActiveHeaps[m_life].AllocEven(0x20);
    if (p) {
        p->m_sym = sym;
        p->m_int = v;
        p->m_kind = 1;
        p->m_next = 0;
        p->m_tree = tree;
    }
    p->m_next = m_props;
    m_props = p;
}

// @ 0x10a63d20
// regs: this eax, name esi
CAttributePropertyInfo* CCustomAttributeInfo::FindProperty(char const* name)
{
    for (CAttributePropertyInfo* p = m_props; p; p = p->m_next) {
        if (strcmp(p->m_sym->m_id->m_name, name) == 0)
            return p;
    }
    return 0;
}

// @ 0x10a63d70
// regs: this edi, attrs ebx
void Symbol_t::SetCAttributes(CAttributeInfo* attrs)
{
    SymAttr* n = m_attrs;
    while (n && n->m_kind != 0xc)
        n = n->m_next;
    if (!n) {
        n = (SymAttr*)HeapManager::ActiveHeaps[0].AllocEven(0xc);
        if (n) {
            n->m_kind = 0xc;
            n->m_next = m_attrs;
            m_attrs = n;
        }
    }
    n->m_attrs = attrs;
}
