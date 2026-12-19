// fmath.obj: the compiler's floating-point constant arithmetic ("FM"): a real constant is a double plus the
// precision (4 = float, 8 = double) it was written in. Operations return nonzero on overflow (when asked to check)
// or on a division by zero.
// Status: src/c1/fmath.md.
#include "c1.h"
#include <float.h>

#define C1_FILE "fmath.c"

/* local declarations: to merge into the shared headers */
struct s_realt {                                     // a real constant, 12 bytes
    double m_val;                                    // +0x00
    unsigned short m_x08;                            // +0x08
    short m_size;                                    // +0x0a 4: float, 8: double
};

int __cdecl _FMcheck(double* p, short size, int);                                          // 0x10a62c70
extern "C" int __cdecl _FMrt_trunc(int size, s_realt* x);                                  // 0x10a62cd0
extern "C" int __cdecl _FMrt_r4(s_realt const* src, float* dst);                           // 0x10a62d10
extern "C" int __cdecl _FMrt_r8(s_realt const* src, double* dst);                          // 0x10a62d60
extern "C" int __cdecl _FMneg(s_realt* dst, s_realt const* src, int check);                // 0x10a62d70
extern "C" int __cdecl _FMadd(s_realt* dst, s_realt const* a, s_realt const* b, int check);   // 0x10a62dc0
extern "C" int __cdecl _FMsub(s_realt* dst, s_realt const* a, s_realt const* b, int check);   // 0x10a62e30
extern "C" int __cdecl _FMmul(s_realt* dst, s_realt const* a, s_realt const* b, int check);   // 0x10a62ea0
extern "C" int __cdecl _FMdiv(s_realt* dst, s_realt const* a, s_realt const* b, int check);   // 0x10a62f10
extern "C" int __cdecl _FMcompare(s_realt const* a, s_realt const* b, int mask);           // 0x10a62f90
extern "C" int __cdecl _FMs_rt(char const* s, s_realt* dst);                               // 0x10a62ff0

// the result of an operation is checked against the range of its precision (a float result must fit a float)
// @ 0x10a62c70
// regs: p ecx
int __cdecl _FMcheck(double* p, short size, int)
{
    if (size == 4) {
        double v = *p;
        if (!(v <= (double)FLT_MAX && v >= -(double)FLT_MAX))
            return 1;
        *p = (double)(float)v;
    }
    return 0;
}

// @ 0x10a62cd0
// regs: size ecx, x edx
extern "C" int __cdecl _FMrt_trunc(int size, s_realt* x)
{
    int r = 0;
    if (size == 8) {
        x->m_size = 8;
        x->m_val = x->m_val;
        return r;
    }
    if (size == 4) {
        float f;
        r = _FMrt_r4(x, &f);
        x->m_val = (double)f;
        x->m_size = 4;
    }
    return r;
}

// @ 0x10a62d10
// regs: src eax, dst ecx
extern "C" int __cdecl _FMrt_r4(s_realt const* src, float* dst)
{
    double v = src->m_val;
    *dst = (float)v;
    if (v <= (double)FLT_MAX && v >= -(double)FLT_MAX)
        return 0;
    return 1;
}

// @ 0x10a62d60
// regs: src eax, dst ecx
extern "C" int __cdecl _FMrt_r8(s_realt const* src, double* dst)
{
    *dst = src->m_val;
    return 0;
}

// @ 0x10a62d70
// regs: src eax, dst edi
extern "C" int __cdecl _FMneg(s_realt* dst, s_realt const* src, int check)
{
    double v = -src->m_val;
    short size = src->m_size;
    if (check) {
        int r = _FMcheck(&v, size, check);
        dst->m_val = v;
        dst->m_size = size;
        return r;
    }
    dst->m_size = size;
    dst->m_val = v;
    return 0;
}

#define FM_BINARY(name, expr)                                                       \
    extern "C" int __cdecl name(s_realt* dst, s_realt const* a, s_realt const* b, int check) \
    {                                                                               \
        double va = a->m_val;                                                       \
        double vb = b->m_val;                                                       \
        short size = a->m_size < b->m_size ? b->m_size : a->m_size;                 \
        double v = expr;                                                            \
        if (check) {                                                                \
            int r = _FMcheck(&v, size, check);                                      \
            dst->m_val = v;                                                         \
            dst->m_size = size;                                                     \
            return r;                                                               \
        }                                                                           \
        dst->m_size = size;                                                         \
        dst->m_val = v;                                                             \
        return 0;                                                                   \
    }

// @ 0x10a62dc0
// regs: a ecx, b eax, dst edi
FM_BINARY(_FMadd, vb + va)

// @ 0x10a62e30
// regs: a ecx, b eax, dst edi
FM_BINARY(_FMsub, va - vb)

// @ 0x10a62ea0
// regs: a ecx, b eax, dst edi
FM_BINARY(_FMmul, vb * va)

// @ 0x10a62f10
// regs: b ecx, a edx, dst edi
extern "C" int __cdecl _FMdiv(s_realt* dst, s_realt const* a, s_realt const* b, int check)
{
    if (b->m_val == 0.0)
        return 1;
    short size = a->m_size < b->m_size ? b->m_size : a->m_size;
    double v = a->m_val / b->m_val;
    if (check) {
        int r = _FMcheck(&v, size, check);
        dst->m_val = v;
        dst->m_size = size;
        return r;
    }
    dst->m_val = v;
    dst->m_size = size;
    return 0;
}

// mask: 1 equal, 2 a > b, 4 a < b; true if the relation holds for one of the bits
// @ 0x10a62f90
// regs: a eax, b ecx
extern "C" int __cdecl _FMcompare(s_realt const* a, s_realt const* b, int mask)
{
    double va = a->m_val;
    double vb = b->m_val;
    if (va == vb)
        return (1 & mask) != 0;
    int rel = 2;
    if (va <= vb)
        rel = 4;
    return (rel & mask) != 0;
}

// a decimal constant's text to a real; a trailing f/F makes it a float. True if it does not fit.
// @ 0x10a62ff0
// regs: s eax, dst edi
extern "C" int __cdecl _FMs_rt(char const* s, s_realt* dst)
{
    double d = atof(s);
    dst->m_val = d;
    while (*++s)
        ;
    if ((s[-1] & 0xdf) != 'F') {
        dst->m_size = 8;
        return d > DBL_MAX;
    }
    dst->m_size = 4;
    if (d <= (double)FLT_MAX && d >= -(double)FLT_MAX) {
        dst->m_size = 4;
        dst->m_val = (double)(float)d;
        return 0;
    }
    return 1;
}
