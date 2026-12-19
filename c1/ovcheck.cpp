// ovcheck.obj: overflow checks for constant folding (multiply, add, subtract, assignment of a constant to a
// narrower integer type) and the warnings for integer/real literals that do not survive conversion to a narrower
// real type; Type_t::isUnsigned. c1.dll 0x10a1d0c0-0x10a1d7c0, 7 rows. Status: src/c1/ovcheck.md.
#include "c1.h"

#define C1_FILE "ovcheck.c"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };
enum e_token_t { };

class Type_t {
public:
    unsigned short m_flags;                          // +0x00 low 4 bits: basic type; 0x1fff: kind; 0x2000; 0x4000: unsigned
    unsigned short m_quals;
    bool isUnsigned() const;                         // 0x10a1d780 (this in eax)
};
struct s_tree {                                      // an expression node, 0x18 bytes
    unsigned short m_op;                             // +0x00
    unsigned char m_pad02[6];
    Type_t const* m_type;                            // +0x08
    unsigned char m_pad0c[4];
    __int64 m_val;                                   // +0x10 a constant's value (reals: a pointer to an s_realt)
};
struct s_realt {                                     // a real constant: 12 bytes (an x87 value and its size word)
    double m_d;                                      // +0x00
    unsigned short m_unk08;                          // +0x08
    unsigned short m_size;                           // +0x0a 4 or 8
};
struct PchC_s {
    unsigned char m_pad[4];
    bool m_f04;                                      // +0x04 (C mode: plain int is unsigned? with m_f08)
    unsigned char m_pad05[3];
    bool m_f08;                                      // +0x08
};
extern PchC_s PchC;                                  // 0x10a8b2e8
extern bool g_fFloatChecks;                          // 0x10a8af9d: round reals through float/double when narrowing
extern signed char sizeof_bt[16];                    // 0x10a7524c

bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
// the floating-point helper library (compiler-internal, register conventions)
void __fastcall i64toa_radix(char* buf, __int64* pv, unsigned int radix, int fNeg);        // 0x10a1d7c0 (buf in eax, pv in ecx)
extern "C" int __fastcall __FMs_rt(char const* s, s_realt* out);                           // string to real
extern "C" int __fastcall __FMrt_r4(s_realt* r, float* pf);                                // real to float; nonzero: inexact
int __fastcall _IMrt_bigint(s_realt& r, __int64& out);                                     // 0x10a1d900
extern "C" int __fastcall __FMcompare(s_realt* a, s_realt* b, int op);                     // compare reals; nonzero: differ

// @ 0x10a1d0c0
// regs: none (all on the stack, ret 24). Does a*b overflow a size-byte integer?
int __fastcall ovmchk(__int64 a, __int64 b, int fUnsigned, unsigned short size)
{
    if (!fUnsigned) {
        __int64 ua = a < 0 ? -a : a;
        __int64 ub = b < 0 ? -b : b;
        unsigned __int64 lim = ~((__int64)-1 << (size * 8 - 1));         // the largest value
        if ((b > 0) != (a > 0))
            lim++;                                   // the result is negative: one more is allowed
        if (ua == 0)
            return 0;
        unsigned __int64 q = lim / (unsigned __int64)ua;
        return (unsigned __int64)ub <= q ? 0 : 1;
    }
    unsigned int sh = (8 - size) * 8;
    unsigned __int64 ua = ((unsigned __int64)a << sh) >> sh;
    unsigned __int64 ub = ((unsigned __int64)b << sh) >> sh;
    unsigned __int64 max = ~((__int64)-1 << (size * 8 - 1));
    unsigned __int64 mask = max * 2 | max;
    if (ua == 0)
        return 0;
    unsigned __int64 q = mask / ua;
    return ub <= q ? 0 : 1;
}

// @ 0x10a1d250
// regs: size in ecx. Does a+b overflow a size-byte integer?
int __fastcall ovachk(__int64 a, __int64 b, int fUnsigned, unsigned short size)
{
    if (!fUnsigned) {
        if ((b >= 0) == (a >= 0)) {                  // different signs cannot overflow
            __int64 lim = (__int64)-1 << (size * 8 - 1);
            if (a > 0) {
                lim = ~lim;
                if (b <= lim - a)
                    return 0;
            } else if (lim - a <= b) {
                return 0;
            }
            return 1;
        }
        return 0;
    }
    unsigned int sh = (8 - size) * 8;
    unsigned __int64 ua = ((unsigned __int64)a << sh) >> sh;
    unsigned __int64 ub = ((unsigned __int64)b << sh) >> sh;
    unsigned __int64 max = ~((__int64)-1 << (size * 8 - 1));
    unsigned __int64 mask = max * 2 | max;
    return (mask - ua) < ub ? 1 : 0;
}

// @ 0x10a1d3a0
// regs: none (ret 20). Does a-b overflow? (only when the signs differ; checks a + (-b))
int __fastcall ovschk(__int64 a, __int64 b, int fUnsigned, unsigned short size)
{
    if ((a >= 0) != (b >= 0))
        return ovachk(a, -b, 0, size);
    return 0;
}

// @ 0x10a1d410
// regs: p1 in ecx, size in eax, p3 in edx, value on the stack
// Does `value` fit in a size-byte integer (p1: the destination is unsigned; p3: the value is unsigned)?
int __fastcall ovassignchk(unsigned short p1, int size, int p3, __int64 value)
{
    unsigned int bits = size * 8 - 1;
    __int64 min = (__int64)-1 << bits;
    if (p3 == 0) {
        if (p1 == 0) {
            __int64 max = ~min;
            if (value > max || value < min)
                return 1;
        } else {
            unsigned __int64 mask = ~min * 2 | ~min;
            if ((unsigned __int64)value > mask)
                return 1;
        }
    } else {
        unsigned __int64 v = (unsigned __int64)value;
        if (p1 == 0 && value < 0)
            v = (unsigned __int64)-value;
        unsigned __int64 mask = ~min * 2 | ~min;
        if (v > mask)
            return 1;
    }
    return 0;
}

// @ 0x10a1d520
// regs: t in edx. An integer literal converted to a real type: warn if inexact or out of range
void __fastcall LiteralInt2Real_helper(e_token_t tok, s_tree* t, Type_t const* ty, s_realt* pr, bool)
{
    Type_t const* src = t->m_type;
    bool fUnsigned = src->isUnsigned();
    bool fNeg = !fUnsigned && t->m_val < 0;
    char buf[0x20];
    i64toa_radix(buf, &t->m_val, 10, fNeg);
    s_realt val;
    bool fInexact = __FMs_rt(buf, &val) != 0;
    int dstSize = sizeof_bt[*(unsigned char*)pr & 0xf];
    int srcSize = sizeof_bt[src->m_flags & 0xf];
    if (dstSize <= srcSize) {
        if (g_fFloatChecks) {
            if (dstSize == 8) {
                val.m_size = 8;
            } else if (dstSize == 4) {
                float f;
                int r = __FMrt_r4(&val, &f);
                val.m_d = (double)f;
                val.m_size = 4;
                if (r != 0)
                    fInexact = true;
            }
        }
        __int64 back;
        _IMrt_bigint(val, back);
        if (fInexact)
            warning(2, (WarningNumber)0x38);
        if (t->m_val != back)
            warning(2, (WarningNumber)0x131, ty, src, pr);
    }
}

// @ 0x10a1d680
// regs: dst type in esi. A real literal converted to a narrower real type
void __fastcall LiteralReal2Real_helper(e_token_t tok, s_tree* t, Type_t const* ty)
{
    Type_t const* src = t->m_type;
    int dstSize = sizeof_bt[ty->m_flags & 0xf];
    int srcSize = sizeof_bt[src->m_flags & 0xf];
    if (dstSize < srcSize) {
        s_realt* p = (s_realt*)(long)t->m_val;
        s_realt a = *p;
        s_realt b = *p;
        if (g_fFloatChecks) {
            if (dstSize == 8) {
                b.m_size = 8;
            } else if (dstSize == 4) {
                float f;
                int r = __FMrt_r4(&b, &f);
                b.m_d = (double)f;
                b.m_size = 4;
                if (r != 0) {
                    warning(2, (WarningNumber)0x38);
                    return;
                }
            }
        }
        if (__FMcompare(&b, &a, 6))
            warning(2, (WarningNumber)0x131, ty, src, ty);
    }
}

// @ 0x10a1d780
// regs: this in eax
bool Type_t::isUnsigned() const
{
    unsigned short f = m_flags;
    if ((f & 0x4000) != 0)
        return true;
    return !PchC.m_f04 && (f & 0x1fff) == 0x11 && (f & 0x2000) == 0 && PchC.m_f08;
}
