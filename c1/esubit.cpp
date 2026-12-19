// esubit.obj: struct/union bit-field layout (def_bit_field packs a bit field into the storage unit of the
// struct being defined), the bit-field width check, and Declarator_t::MakeErrorSymbol.
// Status: src/c1/esubit.md.
#include "c1.h"

#define C1_FILE "esubit.c"

/* local declarations: to merge into the shared headers */
class Symbol_t;
class Type_t;
struct Id_t { unsigned char m_x0[4]; char* m_name; unsigned int m_flags; };               // +0x08 bit 18: has a bit field

class Declarator_t {
public:
    Symbol_t* MakeSymbol(lifetime_e) const;                                                // 0x10a2a530
    Symbol_t* MakeErrorSymbol() const;                                                     // 0x10a255f0
    Id_t* m_id;                                      // +0x00
    Symbol_t* m_sym;                                 // +0x04 the symbol made so far, if any
};

struct SymbolLink {                                  // a link in a struct's member list (at Symbol_t + 8)
    Id_t* m_id;                                      // +0x00
    SymbolLink* m_next;                              // +0x04
};
class Symbol_t {
public:
    unsigned short get_align() const;                // 0x10a251c0
    unsigned char m_x00[8];
    SymbolLink m_link;                               // +0x08 id, +0x0c next member
    unsigned char m_x10[8];
    Type_t* m_type;                                  // +0x18
    unsigned char m_x1c[8];
    unsigned long m_offset;                          // +0x24 byte offset of the storage unit
    unsigned char m_bitOff;                          // +0x28 first bit within the unit
    unsigned char m_width;                           // +0x29 width in bits
};
class Type_t {
public:
    unsigned short m_flags;                          // +0x00 bit 8: derived
};
struct MemberList {                                  // +0x30 of the struct's symbol
    unsigned long m_x00;
    SymbolLink* m_head;                              // +0x04
    SymbolLink* m_tail;                              // +0x08
};
struct StunSymbol {                                  // the struct/union being defined
    unsigned char m_x00[4];
    unsigned char m_f4;                              // +0x04 bit 0: size error pending [C 0x10a25363]
    unsigned char m_x05[0x13];
    Id_t* m_id;                                      // +0x18
    unsigned char m_x1c[0x14];
    MemberList* m_members;                           // +0x30
};
struct s_StunArray {                                 // one per nesting level of struct definitions, 0x18 bytes
    StunSymbol* m_stun;                              // +0x00
    unsigned long m_x04, m_x08;
    unsigned long m_cbUnit;                          // +0x0c size of the storage unit / largest member so far
    unsigned short m_bfType;                         // +0x10 type of the open bit-field unit; 0: none open
    unsigned char m_x12[2];
    unsigned char m_bitOff;                          // +0x14 bits used in the unit
    unsigned char m_flags;                           // +0x15 bit 0: struct (else union); bit 2: members were added
    unsigned char m_x16[2];
};
extern s_StunArray Stun_array[];                                                           // 0x10aa4938
extern int StunDepth;                                                                      // 0x10a8bd98
extern signed char sizeof_bt[];                                                            // 0x10a7524c
extern Id_t* AnonymousId;                                                                  // 0x10a8ae80
extern Type_t* IntType;                                                                    // 0x10a8a5b4
struct PchC_s { unsigned char m_x00[4]; bool m_f04; };                                     // +0x04 [C 0x10a253a0]
extern PchC_s PchC;                                                                        // 0x10a8b2e8
bool __cdecl warning(int level, int number, ...);                                          // 0x10a50aa0
void __fastcall FixOffsetOfBitfield();                                                     // 0x10a26f00
bool __fastcall salign(unsigned short align, unsigned long size);                          // 0x10a27150

unsigned char __fastcall CheckSizeofBitfield(Declarator_t*, __int64);                      // 0x10a25300
void __fastcall def_bit_field(Symbol_t*, unsigned short);                                  // 0x10a25340

#define ERR(n) ((ErrorNumber)(n))

// @ 0x10a25300
// regs: d ecx
unsigned char __fastcall CheckSizeofBitfield(Declarator_t* d, __int64 v)
{
    if ((unsigned __int64)v > 0xff) {
        Symbol_t* s = d->m_sym;
        if (!s)
            s = d->MakeSymbol(LIFE_3);
        error(ERR(0x7f2), s);
        v = 1;
    }
    return (unsigned char)v;
}

// @ 0x10a25340
// regs: sym esi
void __fastcall def_bit_field(Symbol_t* sym, unsigned short btype)
{
    s_StunArray* st = &Stun_array[StunDepth];
    if ((st->m_flags & 1) && (st->m_stun->m_f4 & 1)) {
        error(ERR(0x8b5), st->m_stun->m_id, st->m_stun);
        Stun_array[StunDepth].m_stun->m_f4 &= ~1;
    }
    if ((btype & 0x1f) != 0x13) {
        if (PchC.m_f04) {
            if (btype & 0x210) {
                warning(4, 0xd6);
            } else {
                warning(1, 0xf, sym);
                sym->m_type = IntType;
                btype = 0x4013;
            }
        } else if (btype & 0x10) {
            if (sizeof_bt[btype & 0xf] > 4)
                warning(4, 0xd6);
        } else {
            error(ERR(0x866), sym);
            sym->m_type = IntType;
            btype = 0x4013;
        }
    }
    if (sym->m_type->m_flags & 0x100)
        error(ERR(0x7f1), sym);

    unsigned int width = sym->m_width;
    if (width == 0) {
        if (sym->m_link.m_id != AnonymousId)
            error(ERR(0x865), sym);
        if (Stun_array[StunDepth].m_bfType == 0)
            return;
    }
    signed char cb = sizeof_bt[btype & 0xf];
    unsigned int bits = cb * 8;
    if (width > bits) {
        error(ERR(0x7f2), sym);
        width = bits;
    }
    st = &Stun_array[StunDepth];
    if (st->m_flags & 1) {
        unsigned short cur = st->m_bfType;
        // the open unit has the same size and the field still fits: keep packing into it
        if (!(cur && cb == sizeof_bt[cur & 0xf] && width != 0 && st->m_bitOff + width <= bits)) {
            if (cur)
                FixOffsetOfBitfield();
            st = &Stun_array[StunDepth];
            st->m_bitOff = 0;
            st->m_flags &= ~4;
            salign(sym->get_align(), cb);
        }
    } else if (st->m_cbUnit < (unsigned long)cb) {
        st->m_cbUnit = cb;
    }
    st = &Stun_array[StunDepth];
    st->m_bfType = width ? btype : 0;
    SymbolLink* link = &sym->m_link;
    if (link->m_id != AnonymousId) {
        if (link->m_id)
            link->m_id->m_flags |= 0x40000;
        MemberList* list = st->m_stun->m_members;
        link->m_next = 0;
        if (list->m_tail)
            list->m_tail->m_next = link;
        else
            list->m_head = link;
        list->m_tail = link;
        sym->m_width = (unsigned char)width;
        st->m_flags |= 4;
        sym->m_bitOff = st->m_bitOff;
    }
    if (st->m_flags & 1) {
        st->m_bitOff += (unsigned char)width;
        sym->m_offset = st->m_cbUnit;
    } else {
        sym->m_offset = 0;
    }
}

// @ 0x10a255f0
Symbol_t* Declarator_t::MakeErrorSymbol() const
{
    Symbol_t* s = m_sym;
    if (!s)
        s = MakeSymbol(LIFE_3);
    return s;
}
