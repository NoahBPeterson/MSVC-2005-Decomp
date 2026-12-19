// sizes.obj: sizeof computation: Type_t::getSizeof (pointer, array and function sizes), the allocation size of an
// array, the overflow check on count * size, and the "size is zero" diagnostics.
// Status: src/c1/sizes.md.
#include "c1.h"

#define C1_FILE "sizes.c"

/* local declarations: to merge into the shared headers */
class Symbol_t;

class Type_t {                                       // 0x14 bytes, hash-consed
public:
    unsigned long getSizeof() const;                 // 0x10a319a0
    unsigned long getSizeofAllocation() const;       // 0x10a31ac0
    unsigned long getSizeofBasicType() const;        // 0x10a43430 (types.obj)
    bool isPointer() const;                          // 0x10a24650
    unsigned short m_flags;                          // +0x00 low 4 bits + bit 8: kind (0x101 .. 0x106); bit 8: derived
                                                     //       (0x8103 / 0x4103: unsized arrays); 0x200/0x400: tag types
    unsigned short m_mods;                           // +0x02 bit 9 (0x200): far pointer (8 bytes)
    Type_t* m_next;                                  // +0x04 element / pointee type (the tag symbol for 0x200/0x400)
    unsigned long m_count;                           // +0x08 array element count
    unsigned int m_x0c;
    unsigned int m_x10;
};
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00
    unsigned char m_f1;                              // +0x01 bit 0: defined
    unsigned char m_f2;                              // +0x02 bit 0: size error already given
};

extern bool Out_funcdef;                                                                   // 0x10ab1de3
extern Type_t* SizesBasicType;                       // 0x10a8a584 [C 0x10a31b08] the basic type of a char array's size

void __fastcall GiveSizeIsZeroError(Type_t const*);                                        // 0x10a318e0
unsigned long __fastcall NonZeroSizeOfType(Type_t const*);                                 // 0x10a31980
bool __fastcall IsArrayOverflow(unsigned long cb, unsigned int count, bool);               // 0x10a31b50

#define ERR_ARRAY_TOO_BIG ((ErrorNumber)0x864)
#define ERR_SIZE_ZERO_TAG ((ErrorNumber)0x7eb)
#define ERR_SIZE_ZERO ((ErrorNumber)0x7f4)

// the size of a pointer: 4, 8 for a far one
#define PTR_SIZE(t) (((t)->m_mods & 0x200) ? 8 : 4)

// @ 0x10a318e0
// regs: t edx
void __fastcall GiveSizeIsZeroError(Type_t const* t)
{
    unsigned short flags = t->m_flags;

    if ((flags & 0x10f) == 0x103) {
        if (flags != 0x8103 && flags != 0x4103 && t->m_count != 0) {
            error(ERR_ARRAY_TOO_BIG, 0x7fffffff, 0);
            return;
        }
    } else if ((flags & 0x400) || (flags & 0x200)) {
        Symbol_t* tag = (Symbol_t*)t->m_next;
        if (tag->m_f2 & 1)
            return;
        if (!(tag->m_f1 & 1)) {
            if (!Out_funcdef)
                error(ERR_SIZE_ZERO_TAG, tag);
            tag->m_f2 |= 1;
            return;
        }
    }
    error(ERR_SIZE_ZERO);
}

// @ 0x10a31980
// regs: t edi
unsigned long __fastcall NonZeroSizeOfType(Type_t const* t)
{
    unsigned long cb = t->getSizeof();
    if (cb == 0)
        GiveSizeIsZeroError(t);
    return cb;
}

// @ 0x10a319a0
unsigned long Type_t::getSizeof() const
{
    if (!(m_flags & 0x100))
        return getSizeofBasicType();
    switch (m_flags & 0x10f) {
    case 0x101:
    case 0x105:
        return PTR_SIZE(m_next);
    case 0x102: {
        Type_t const* e = m_next;
        if (!(e->m_flags & 0x100))
            return e->getSizeofBasicType();
        if ((e->m_flags & 0x10f) == 0x103) {
            if (IsArrayOverflow(e->getSizeof(), e->m_count, false))
                return 0;
            return e->getSizeof() * e->m_count;
        }
        return PTR_SIZE(e);
    }
    case 0x103: {
        Type_t const* e = m_next;
        if ((e->m_flags & 0x100) && e->isPointer())
            return PTR_SIZE(e);
        unsigned long cb = e->getSizeof();
        if ((e->m_flags & 0x10f) != 0x103)
            return cb;
        if (IsArrayOverflow(cb, e->m_count, false))
            return 0;
        return e->m_count * cb;
    }
    case 0x106:
        return PTR_SIZE(this);
    default:
        __assume(0);
    }
}

// @ 0x10a31ac0
// regs: this esi
unsigned long Type_t::getSizeofAllocation() const
{
    if (!(m_flags & 0x100))
        return getSizeofBasicType();
    if ((m_flags & 0x10f) == 0x103 && m_flags != 0x8103) {
        Type_t const* p = this;
        do
            p = p->m_next;
        while (p->m_flags & 0x100);
        unsigned long cb;
        if ((p->m_flags & 0x1fff) == 0x1002)
            cb = SizesBasicType->getSizeofBasicType();
        else
            cb = getSizeof();
        unsigned long count = m_count;
        if (IsArrayOverflow(cb, count, false))
            return 0;
        return count * cb;
    }
    return PTR_SIZE(this);
}

// count * cb must stay below 2G and divide back exactly
// @ 0x10a31b50
// regs: cb edi, count ebx
bool __fastcall IsArrayOverflow(unsigned long cb, unsigned int count, bool)
{
    if (cb == 0)
        return false;
    __int64 prod = (__int64)(unsigned __int64)count * (__int64)(unsigned __int64)cb;
    int hi = (int)(prod >> 32);
    if (hi > 0 || (hi == 0 && (unsigned int)prod > 0x7fffffff))
        return true;
    if (prod / (__int64)(unsigned __int64)cb == (__int64)(unsigned __int64)count)
        return false;
    return true;
}
