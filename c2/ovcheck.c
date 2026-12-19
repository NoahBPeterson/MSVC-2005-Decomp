// c2.dll ovcheck.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\ovcheck.obj): did a constant-folded integer
// operation overflow its type? Operands are 64-bit values; the type word's low 12 bits give the size in bytes and
// 0x2000 (in the 0xf000 class) marks an unsigned type. First draft: see ovcheck.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

#define OV_UNSIGNED(t)  (((t) & 0xf000) == 0x2000)
#define OV_SIZE(t)      ((t) & 0xfff)
#define OV_MASK(t)      OvTypeMask[OV_SIZE(t)]
#define OV_SIGNBIT(t)   OvTypeSignBit[OV_SIZE(t)]

// Fold operands to the 64-bit values the type word says they were written as (same-size typecast).
#define OV_TRUNC(v, t)  ((__int64)((__int64)(v) << (64 - OV_SIZE(t) * 8)) >> (64 - OV_SIZE(t) * 8))

// 10bb9ed0 OvMultiplyOverflowed  regs: edx (a), b, type on the stack
int __fastcall OvMultiplyOverflowed(__int64 a, __int64 b, unsigned short type)
{
    unsigned sz = OV_SIZE(type);

    if (a == 0 || b == 0)
        return 0;
    if (OV_UNSIGNED(type)) {
        if (((((unsigned __int64)a * (unsigned __int64)b) & OvTypeMask[sz]) / (unsigned __int64)a) != (unsigned __int64)b)
            return 1;
        return 0;
    } else {
        int sh = (8 - sz) * 8;
        if ((((a * b) << sh >> sh) / a) != b)   // truncate to the type, sign-extend back
            return 1;
        return 0;
    }
}

// 10bb9f90 OvAddOverflowed
int __fastcall OvAddOverflowed(__int64 a, __int64 b, unsigned short type)
{
    unsigned sz = OV_SIZE(type);

    if (OV_UNSIGNED(type)) {
        if ((((unsigned __int64)a + (unsigned __int64)b) & OV_MASK(type)) < (OV_MASK(type) & (unsigned __int64)a))
            return 1;
        return 0;
    }
    // signed: operands of the same sign whose sum has the other sign
    // masking with the sign bit already discards the high, non-type bits
    if ((a & OvTypeSignBit[sz]) == (b & OvTypeSignBit[sz]) &&
        (a & OvTypeSignBit[sz]) != ((a + b) & OvTypeSignBit[sz]))
        return 1;
    return 0;
}

// 10bba060 OvSubtractOverflowed
int __fastcall OvSubtractOverflowed(__int64 a, __int64 b, unsigned short type)
{
    unsigned sz = OV_SIZE(type);

    if (OV_UNSIGNED(type)) {
        if ((((unsigned __int64)a - (unsigned __int64)b) & OV_MASK(type)) > (OV_MASK(type) & (unsigned __int64)a))
            return 1;
        return 0;
    }
    // signed: operands of different signs whose difference has b's sign
    // masking with the sign bit already discards the high, non-type bits
    if ((a & OvTypeSignBit[sz]) != (b & OvTypeSignBit[sz]) &&
        (a & OvTypeSignBit[sz]) != ((a - b) & OvTypeSignBit[sz]))
        return 1;
    return 0;
}
