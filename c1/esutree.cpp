// esutree.obj: member selection trees for structs/unions/classes (strop builds `base.member` / `base->member`),
// plus the Type_t predicates it needs.
// Status: src/c1/esutree.md.
#include "c1.h"

#define C1_FILE "esutree.c"

/* local declarations: to merge into the shared headers */
enum e_token_t { };
struct Id_t;
struct s_tree;
class Symbol_t;

class spId_t {                                       // an Id_t passed by value (on the stack even under /Gr)
public:
    Id_t* m_id;
    operator Id_t*() const { return m_id; }
};

class Type_t {                                       // 0x14 bytes, hash-consed
public:
    unsigned short getTypeQualifierOfUnderlyingType() const;                               // 0x10a26950
    bool isSingleAddress() const;                                                          // 0x10a269b0
    Type_t const* getFirstNonArrayType() const;                                            // 0x10a05e40
    Type_t const* getTypeAddQualifiers(unsigned short) const;                              // 0x10a44030
    Type_t const* addQualifiers(unsigned short) const;                                     // 0x10a21450
    unsigned short m_flags;                          // +0x00 low 4 bits + bit 8: kind (0x102 pointer, 0x103 array/ref);
                                                     //       bit 8: derived; bit 10: tag type (struct/union/class)
    unsigned short m_mods;                           // +0x02 bits 5-10 (0x7e0): cv qualifiers
    Type_t* m_next;                                  // +0x04 the type derived from
    void* m_x08;                                     // +0x08 the tag symbol for a tag type
};

struct MemberLink {                                  // the link at Symbol_t + 8 in a tag's member list
    Id_t* m_id;                                      // +0x00
    MemberLink* m_next;                              // +0x04
};
struct MemberList {                                  // +0x30 of a tag symbol
    unsigned long m_x00;
    MemberLink* m_head;                              // +0x04
    MemberLink* m_tail;                              // +0x08
};
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 2 = bit field [C 0x10a2688a]
    unsigned char m_f1;                              // +0x01 bit 0: defined
    unsigned char m_x02[2];
    unsigned char m_f4;                              // +0x04 bit 2: a member needing no extract [C 0x10a26875]
    unsigned char m_x05[3];
    MemberLink m_link;                               // +0x08 id, +0x0c next member
    unsigned char m_x10[8];
    Type_t* m_type;                                  // +0x18
    unsigned char m_x1c[8];
    unsigned long m_offset;                          // +0x24 byte offset in the aggregate
    unsigned char m_bitOff;                          // +0x28
    unsigned char m_width;                           // +0x29 bit-field width
    unsigned char m_x2a[6];
    MemberList* m_members;                           // +0x30
};

struct s_tree {                                      // 0x18 bytes from the lifetime heaps
    short m_op;                                      // +0x00
    unsigned char m_x02[4];
    unsigned char m_f6;                              // +0x06 low 3 bits: shape; 0x20: stripped extract; 0x80: constant zero
    unsigned char m_x07;
    Type_t const* m_type;                            // +0x08
    unsigned char m_x0c[4];
    s_tree* m_lhs;                                   // +0x10 (for a constant: the 64-bit value)
    s_tree* m_rhs;                                   // +0x14
};
struct s_tree_const {                                // a constant leaf's value
    unsigned char m_x00[0x10];
    __int64 m_val;                                   // +0x10
};

extern e_token_t const Tokstrings_token[];                                                 // 0x10a75868
extern lifetime_e currentTreeLife;                                                         // 0x10a8a300

s_tree* __fastcall BuildCintNoTTZero(long);                                                // 0x10a23440
s_tree* __fastcall InternalAddressOf(s_tree*, int);                                        // 0x10a40fb0
s_tree* __fastcall BinaryTreeLeft(e_token_t, s_tree*, s_tree*);                            // 0x10a42d80
s_tree* __fastcall build_extract(s_tree*);                                                 // 0x10a3f430

s_tree* __fastcall StropStripExtract(s_tree*);                                             // 0x10a265d0
s_tree* __fastcall strop(e_token_t, s_tree*, spId_t);                                      // 0x10a26620

enum { TOK_STRIP_A = 0x20, TOK_STRIP_B = 0x34, TOK_ADD = 0x39, TOK_PTR_MEMBER = 0xf1 };

// @ 0x10a265d0
s_tree* __fastcall StropStripExtract(s_tree* t)
{
    while ((int)Tokstrings_token[t->m_op] == TOK_STRIP_A || t->m_op == TOK_STRIP_B)
        t = t->m_lhs;
    if (t->m_op == 0x10) {
        t->m_rhs = StropStripExtract(t->m_rhs);
        t->m_type = t->m_rhs->m_type;
        return t;
    }
    return InternalAddressOf(t, 2);
}

// op 0xf1 selects through a pointer (->), anything else is a plain `.`; id names the member
// @ 0x10a26620
// regs: t eax, op [esp+4], id [esp+8]
s_tree* __fastcall strop(e_token_t op, s_tree* t, spId_t id)
{
    if (!t)
        return 0;
    Type_t const* ty = t->m_type;
    unsigned short derived = ty->m_flags & 0x100;
    Type_t const* base = ty;
    while (base->m_flags & 0x100)
        base = base->m_next;
    int tok = (int)op;
    unsigned int flagStripped = 0;

    if (!(base->m_flags & 0x400)) {
        if (tok == TOK_PTR_MEMBER)
            error((ErrorNumber)0x8af, (Id_t*)id);
        else
            error((ErrorNumber)0x8b0, (Id_t*)id);
        return 0;
    }
    Symbol_t* tag = (Symbol_t*)base->m_x08;
    if (!(tag->m_f1 & 1)) {
        error((ErrorNumber)0x7f5, (Id_t*)id, tag);
        return 0;
    }
    MemberLink* l = tag->m_members ? tag->m_members->m_head : 0;
    for (; l; l = l->m_next)
        if (l->m_id == (Id_t*)id)
            break;
    Symbol_t* member = l ? (Symbol_t*)((char*)l - 8) : 0;
    if (!member) {
        error((ErrorNumber)0x7f7, 0x49, (Id_t*)id, tag);
        return 0;
    }
    unsigned long offset = member->m_offset;

    if (tok == TOK_PTR_MEMBER) {
        unsigned int k = ty->m_flags & 0x10f;
        if (!((k == 0x102 || k == 0x103) && !(ty->m_next->m_flags & 0x100))) {
            if (derived)
                error((ErrorNumber)0x8af, member->m_link.m_id);
            else
                error((ErrorNumber)0x8b8, 0x49, (Id_t*)id, ty);
            return 0;
        }
    } else if (!derived) {
        flagStripped = t->m_f6 & 0x20;
        t = StropStripExtract(t);
        tok = TOK_PTR_MEMBER;
        if (t->m_op == 0xe && !(t->m_type->m_flags & 0x100))
            flagStripped = 1;
    } else if (ty->isSingleAddress()) {
        error((ErrorNumber)0x8b7, 0x49, (Id_t*)id, ty);
    } else {
        error((ErrorNumber)0x8b0, member->m_link.m_id);
    }

    unsigned short q = ty->getTypeQualifierOfUnderlyingType() & 0xfeff;
    s_tree* r;
    if ((int)Tokstrings_token[t->m_op] == TOK_ADD) {
        s_tree_const* k = (s_tree_const*)t->m_rhs;
        k->m_val += (long)offset;
        r = t;
    } else {
        r = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(sizeof(s_tree));
        r->m_f6 = 2;
        r->m_op = (short)tok;
        r->m_lhs = t;
        s_tree* k = BuildCintNoTTZero(offset);
        if (offset == 0)
            k->m_f6 |= 0x80;
        r->m_rhs = k;
    }
    r->m_type = member->m_type;
    if (q)
        r->m_type = member->m_type->getTypeAddQualifiers(q);
    if (member->m_f4 & 4)
        return r;
    if ((member->m_kind & 0x1f) == 2) {
        unsigned int width = member->m_width;
        s_tree* w = BuildCintNoTTZero(width);
        if (!width)
            w->m_f6 |= 0x80;
        unsigned int bit = member->m_bitOff;
        s_tree* b = BuildCintNoTTZero(bit);
        if (!bit)
            b->m_f6 |= 0x80;
        s_tree* both = BinaryTreeLeft((e_token_t)0xf, b, w);
        r = BinaryTreeLeft((e_token_t)0xdb, r, both);
        if (q)
            r->m_type = r->m_type->addQualifiers(q);
    }
    s_tree* res = build_extract(r);
    if (flagStripped)
        res->m_f6 |= 0x20;
    return res;
}

// @ 0x10a26950
unsigned short Type_t::getTypeQualifierOfUnderlyingType() const
{
    Type_t const* t = this;
    while ((t->m_flags & 0x10f) == 0x103 || (t->m_flags & 0x103) == 0x101)
        t = t->m_next;
    if (t->m_flags & 0x100)
        t = t->m_next;
    if ((t->m_flags & 0x10f) == 0x103)
        return t->m_next->getFirstNonArrayType()->m_mods & 0x7e0;
    return t->m_mods & 0x7e0;
}

// @ 0x10a269b0
bool Type_t::isSingleAddress() const
{
    if (((m_flags & 0x10f) == 0x102 || (m_flags & 0x10f) == 0x103) && !(m_next->m_flags & 0x100))
        return true;
    return false;
}
