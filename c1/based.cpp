// based.obj: __based pointers: the base symbol lookup, the base tree of a based type, conversion of a tree to a
// based type (adding or removing the segment base), and the type predicates it needs.
// Status: src/c1/based.md.
#include "c1.h"

#define C1_FILE "based.c"

/* local declarations: to merge into the shared headers */
enum e_token_t { };
class Symbol_t;
class Type_t;
struct s_tree;
struct Id_t;

class Type_t {                                       // 0x14 bytes, hash-consed (hash_type)
public:
    bool isAddress() const;                          // 0x10a21880
    bool isBased() const;                            // 0x10a218b0
    unsigned short m_flags;                          // +0x00 low 4 bits + bit 8: kind (0x102 pointer, 0x103 reference,
                                                     //       0x106 ...); bit 8: has an extension at +2/+8
    unsigned short m_mods;                           // +0x02 bits 3-4: based kind (8 = based on a symbol, 0x18 = based on a pointer)
    Type_t* m_next;                                  // +0x04 the pointed-to type
    void* m_x08;                                     // +0x08 the base symbol (Symbol_t*) when based
    unsigned int m_x0c;
    unsigned int m_x10;
};
struct s_tree {                                      // 0x18 bytes
    bool TypeIsAddress() const;                      // 0x10a21850
    short m_op;                                      // +0x00 0xe, 0x10: casts/paren; 0xac: constant; 0xf7: add base; 0xf8: base-relative
    unsigned char m_pad02[4];
    unsigned char m_f6;                              // +0x06 low 3 bits: shape; bit 7: constant null pointer
    unsigned char m_pad07;
    Type_t* m_type;                                  // +0x08
    s_tree* m_next;                                  // +0x0c
    s_tree* m_lhs;                                   // +0x10 (an __int constant's value for a constant leaf)
    s_tree* m_rhs;                                   // +0x14
};
struct SBSymbolHdr { unsigned short m_op; unsigned char m_pad[4]; unsigned char m_f6; unsigned char m_pad7; int m_pad8; int m_padc; int m_val; };

class Symbol_t {
public:
    unsigned char m_pad[0x18];
    Type_t* m_type;                                  // +0x18
    void IncrementRefCount();                        // 0x10a352d0
};
struct FoundSymbol_t {
    Symbol_t* m_sym;
    void* m_scope;
};
class SymTabScope {
public:
    virtual bool HasSymbols() const = 0;
    virtual void EnterSymbol(Symbol_t*) = 0;
    virtual void* SearchScope(Id_t*) const = 0;
    virtual void* SearchScopeForTag(Id_t*) const = 0;
    virtual FoundSymbol_t* GetSymbol(Id_t*) const = 0;
};
struct SymTabMgr {
    SymTabScope* m_global;                           // +0x00
    SymTabScope* m_cur;                              // +0x04
    SymTabScope* m_stack[0x80];                      // +0x08
    unsigned char m_level;                           // +0x208
};
extern SymTabMgr* SymTab;                                                                  // 0x10a8a5e0
struct PchC_s {
    unsigned char m_x00[0x14];
    bool m_fRef;                                     // +0x14 [C 0x10a215c6] symbols are reference counted
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8

enum { OP_CAST_E = 0xe, OP_CAST_10 = 0x10, OP_CONST = 0xac, OP_ADD_BASE = 0xf7, OP_BASED_CONV = 0xf8 };

Symbol_t* __fastcall GetBasedSymbol(Id_t*);                                                // 0x10a21560
s_tree* __fastcall BaseOf(Type_t const*);                                                  // 0x10a215f0
s_tree* __fastcall ConvertToBased(Type_t const*, s_tree*);                                 // 0x10a21640
s_tree* __fastcall DeBase(s_tree*);                                                        // 0x10a21750
bool __fastcall IdenticalSegTrees(s_tree*, s_tree*);                                       // 0x10a217e0
s_tree* __fastcall BuildIdent(Symbol_t*, bool);                                            // 0x10a2abb0
unsigned short __fastcall CanonModifiers(unsigned short, unsigned short);                  // 0x10a2a150
Type_t const* __fastcall hash_type(Type_t*);                                               // 0x10a43640
s_tree* __fastcall BinaryTree(e_token_t, s_tree*, s_tree*, Type_t const*);                 // 0x10a42e00
s_tree* __fastcall BinaryTreeLeft(e_token_t, s_tree*, s_tree*);                            // 0x10a42d80
s_tree* __fastcall AddCastNode(Type_t const*, s_tree*);                                    // 0x10a5ae20

// the type has an extension (its bit 8) or is not looked at
#define EXT_OF(t) (((t)->m_flags & 0x100) ? (t) : (Type_t const*)0)

// @ 0x10a21560
// regs: id edi
Symbol_t* __fastcall GetBasedSymbol(Id_t* id)
{
    unsigned char level = SymTab->m_level;
    do {
        FoundSymbol_t* f = SymTab->m_stack[level]->GetSymbol(id);
        if (f) {
            Symbol_t* sym = f->m_sym;
            Type_t* t = sym->m_type;
            unsigned int k = t->m_flags & 0x10f;
            if (!(t->m_flags & 0x100) || (k != 0x106 && k != 0x102) || (t->m_mods & 8)) {
                error((ErrorNumber)0x8a5, id);
            } else if (PchC.m_fRef) {
                sym->IncrementRefCount();
                return sym;
            }
            return sym;
        }
    } while (level-- != 0);
    error((ErrorNumber)0x811, id);
    return 0;
}

// @ 0x10a215f0
s_tree* __fastcall BaseOf(Type_t const* t)
{
    Type_t const* x = EXT_OF(t);
    if ((x->m_mods & 0x18) != 8) {
        Symbol_t* base = (Symbol_t*)x->m_x08;
        if (PchC.m_fRef)
            base->IncrementRefCount();
        return BuildIdent(base, false);
    }
    return 0;
}

// @ 0x10a21640
// regs: t eax, to ecx
s_tree* __fastcall ConvertToBased(Type_t const* to, s_tree* t)
{
    if (t->m_f6 & 0x80) {
        Type_t ptr;
        ptr.m_mods = CanonModifiers(0, 0x102);
        ptr.m_x0c = 0;
        ptr.m_x10 = 0;
        ptr.m_flags = 0x102;
        ptr.m_next = to->m_next;
        ptr.m_x08 = 0;
        t->m_type = (Type_t*)hash_type(&ptr);
        return t;
    }
    if ((to->m_mods & 0x18) == 0x18 && (to->m_flags & 0x10f) == 0x102) {
        unsigned int k = ((Symbol_t*)to->m_x08)->m_type->m_flags & 0x10f;
        if ((k == 0x103 || k == 0x102 || k == 0x106) && t->m_type->isAddress())
            return BinaryTree((e_token_t)OP_BASED_CONV, t, BaseOf(to), to);
    }
    Type_t const* tt = t->m_type;
    if ((tt->m_flags & 0x100) && (EXT_OF(tt)->m_mods & 8))
        t->m_type = (Type_t*)to;
    else
        t = AddCastNode(to, t);
    if ((to->m_mods & 0x18) == 8)
        t = DeBase(t);
    return t;
}

// @ 0x10a21750
// regs: t eax
s_tree* __fastcall DeBase(s_tree* t)
{
    if (!t)
        return 0;
    Type_t* ty = t->m_type;
    if (!(ty->m_flags & 0x100))
        return t;
    unsigned int based = ty->m_mods & 0x18;
    if (based != 0x18 && based != 8)
        return t;
    s_tree* base = BaseOf(ty);
    s_tree* n = t;
    do {
        int op = n->m_op;
        if (op != OP_CAST_E && op != OP_CAST_10) {
            if (op == OP_ADD_BASE && n->m_rhs && IdenticalSegTrees(base, n->m_rhs))
                return t;
            break;
        }
        n = n->m_rhs;
    } while (n);
    if (!base)
        return t;
    return BinaryTreeLeft((e_token_t)OP_ADD_BASE, t, base);
}

// @ 0x10a217e0
// regs: a eax, b edx
bool __fastcall IdenticalSegTrees(s_tree* a, s_tree* b)
{
    if (a == b)
        return true;
    if (a && b && a->m_f6 == b->m_f6 && a->m_op == b->m_op && a->m_op == OP_CONST) {
        s_tree* ka = a->m_lhs;
        if (ka) {
            s_tree* kb = b->m_lhs;
            if (kb && (ka->m_f6 & 7) == 4 && ka->m_op == 2 && (kb->m_f6 & 7) == 4 && kb->m_op == 2)
                return ((SBSymbolHdr*)ka)->m_val == ((SBSymbolHdr*)kb)->m_val;
        }
    }
    return false;
}

// @ 0x10a21850
bool s_tree::TypeIsAddress() const
{
    return m_type->isAddress();
}

// @ 0x10a21880
bool Type_t::isAddress() const
{
    unsigned int k = m_flags & 0x10f;
    return k == 0x103 || k == 0x102 || k == 0x106;
}

// @ 0x10a218b0
bool Type_t::isBased() const
{
    unsigned int b = m_mods & 0x18;
    return b == 0x18 || b == 8;
}
