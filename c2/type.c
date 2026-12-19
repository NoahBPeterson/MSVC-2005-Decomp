// c2.dll type.obj (F:\SP\vctools\compiler\utc\src\...\type.c): queries on the 16-bit type word (class in bits
// 12-15, size in bytes in bits 0-11): TyGetIndex numbers each (class, size) pair for the attribute tables,
// TyCompatible / TyIsLessPrecise compare two types, TyMaxInt / TyMinInt give the integer limits. First draft.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"type.c"

#define TYCLASS(t) ((unsigned)(t) >> 12)
#define TYSIZE(t)  ((t) & 0xfff)
#define IS_INTCLASS(c) (((1 << (c)) & 0x1e) != 0)                   // classes 1..4

// 10bf7940 regs: ty ax: dense index of a type into TyAttrTab. Classes: 1 signed int, 2 unsigned int, 3/4/5 the
// pointer-like classes, 6 float, 7 block, 8..0xc the one-off types, 0xd..0xf the SIMD classes.
int __fastcall TyGetIndex(TY ty)
{
    switch (TYCLASS(ty)) {
    case 7:
        return 0x19;
    case 1:
        switch (TYSIZE(ty)) {
        case 1: return 1;
        case 2: return 2;
        case 4: return 4;
        case 6: return 5;
        case 8: return 6;
        default: __assume(0);
        }
    case 2:
        switch (TYSIZE(ty)) {
        case 1: return 7;
        case 2: return 8;
        case 4: return 0xa;
        case 6: return 0xb;
        case 8: return 0xc;
        default: __assume(0);
        }
    case 3:
        switch (TYSIZE(ty)) {
        case 4: return 0xd;
        case 8: return 0xe;
        case 10: return 0xf;
        default: __assume(0);
        }
    case 4:
        switch (TYSIZE(ty)) {
        case 4: return 0x10;
        case 6: return 0x12;
        default: return 0x13;
        }
    case 5:
        switch (TYSIZE(ty)) {
        case 4: return 0x11;
        case 6: return 0x12;
        default: return 0x13;
        }
    case 8:
        return 0x27;
    case 9:
        return 0x24;
    case 0xa:
        return 0x25;
    case 0xb:
        return 0x26;
    case 6:
        switch (TYSIZE(ty)) {
        case 1: return 0x14;
        case 2: return 0x15;
        case 4: return 0x16;
        case 8: return 0x17;
        default: return 0x18;
        }
    case 0xc:
        return 0x1a;
    case 0xd:
        switch (TYSIZE(ty)) {
        case 4: return 0x1b;
        case 8: return 0x1c;
        default: return 0x1d;
        }
    case 0xe:
        switch (TYSIZE(ty)) {
        case 4: return 0x21;
        case 8: return 0x22;
        default: return 0x23;
        }
    case 0xf:
        switch (TYSIZE(ty)) {
        case 4: return 0x1e;
        case 8: return 0x1f;
        default: return 0x20;
        }
    case 0:
        return 0;
    default: __assume(0);
    }
}

// 10bf7b50 regs: a eax, b edx: can a value of type b stand where type a is expected (same size within the
// integer-like classes, anything integer/block with a block, any SIMD class with any SIMD class)
#define IS_FLTCLASS(c)  ((c) == 6 || (c) == 7)
#define IS_VECCLASS(c)  ((c) == 0xd || (c) == 0xe || (c) == 0xf)
#define SAME_SIZE(a, b) ((((a) ^ (b)) & 0xfff) == 0)
__declspec(noinline) unsigned char __fastcall TyCompatible(TY a, TY b)
{
    if (a == b)
        return 1;
    if (IS_INTCLASS(TYCLASS(a)))
        return (IS_INTCLASS(TYCLASS(b)) || (Wvm_flag == 0 && IS_FLTCLASS(TYCLASS(b)))) && SAME_SIZE(a, b);
    if (!IS_FLTCLASS(TYCLASS(a))) {
        if (!IS_VECCLASS(TYCLASS(a)))
            return 0;
        return IS_VECCLASS(TYCLASS(b));
    }
    return ((IS_INTCLASS(TYCLASS(b)) && Wvm_flag == 0) || IS_FLTCLASS(TYCLASS(b))) && SAME_SIZE(a, b);
}

// 10bf7c20 regs: a eax, b esi: is b a less precise type than a (smaller, or integer against float of equal size)
unsigned char __fastcall TyIsLessPrecise(TY a, TY b)
{
    if (b != a) {
        unsigned short sb = b & 0xfff, sa = a & 0xfff;
        if (sb < sa)
            return 1;
        if (sb == sa && IS_INTCLASS(TYCLASS(a)) != IS_INTCLASS(TYCLASS(b)))
            return 1;
        if (IS_INTCLASS(TYCLASS(b)) && (a & 0xf000) == 0x5000)
            return 1;
    }
    return 0;
}

// 10bf7ca0 regs: ty esi: the largest value of an integer type, as a normalized integer constant value
i64 __fastcall TyMaxInt(TY ty)
{
    if ((ty & 0xf000) == 0x1000)
        return TupFixIval(((i64)1 << (TYSIZE(ty) * 8 - 1)) - 1, ty);
    return TupFixIval(-1, ty);
}

// 10bf7cf0 regs: ty eax: the sign-bit value of a signed type (unsigned types: 0)
i64 __fastcall TyMinInt(TY ty)
{
    if ((ty & 0xf000) == 0x1000)
        return (i64)1 << (TYSIZE(ty) * 8 - 1);
    return 0;
}
