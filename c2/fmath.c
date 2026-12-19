// c2.dll fmath.obj (F:\SP\vctools\compiler\utc\src\P2\x86\fmath.c [path inferred]): 10-byte long double constant
// arithmetic ("FM" = float math). The compiler keeps floating-point constants (TFCONST.value) as x87 80-bit
// reals with the operand size (4 or 8) stored in the high half of the third dword; every operation converts the
// operands to a C double (_FMget), computes in double, range-checks for the destination size (_FMcheck) and
// converts back (_FMputrt). First draft: written from the disassembly; per-function status in fmath.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)

// operand size tag of a long double: the word at +10
#define FM_SIZE(r) (*(unsigned short*)((const char*)(r) + 10))
#define FM_SSIZE(r) (*(short*)((const char*)(r) + 10))      // signed in the larger-of-two choice

// 0x10cd52b0  long double -> double. Returns 1 when the value overflows a double (the result is then infinity).
int __cdecl _FMget(double* out, const void* v)
{
    u32* o = (u32*)out;
    const u32* r = (const u32*)v;
    u32 lo = r[0], hi = r[1];
    unsigned short se = (unsigned short)r[2];
    u32 sign = (u32)se << 16;
    int exp = (se & 0x7fff) - 0x3c00;          // rebias 0x3fff -> 0x3ff
    int status = 0;
    u32 rlo, rhi;
    char pad[8];

    pad[0] = 0;
    if ((se & 0x7fff) == 0x7fff) {              // infinity / NaN
        u32 e = 0x7ff00000;
        if (lo == 0 && (hi & 0x7fffffff) == 0x40000000) {
            rlo = hi << 21;
            rhi = e ^ ((hi >> 11 ^ e) & 0xfffff);
        } else if (lo != 0 || (hi & 0x7fffffff) != 0) {
            rlo = lo >> 11 | hi << 21;
            rhi = e ^ (((hi & ~0x40000000u) >> 11 ^ e) & 0xfffff);
            if (rlo == 0 && (rhi & 0xfffff) == 0) {
                rhi &= 0xfff00000;
                rlo = 1;                        // keep it a NaN
            }
        } else {
            rlo = 0;
            rhi = e;
        }
    } else if (exp < -0x33) {                   // underflows to zero
        rlo = 0;
        rhi = 0;
    } else {
        if (exp < 1) {                          // denormal result
            unsigned __int64 m = (((unsigned __int64)hi << 32) | lo) >> (12 - exp);
            rlo = (u32)m;
            rhi = (u32)(m >> 32) & 0xfffff;
        } else if (exp < 0x7ff) {               // normal
            rlo = lo >> 11 | hi << 21;
            rhi = (u32)(exp & 0x7ff) << 20 | (hi >> 11 & 0xfffff);
        } else {                                // overflow
            rhi = 0x7ff00000;
            rlo = 0;
            status = 1;
        }
    }
    o[0] = rlo;
    o[1] = ((sign ^ rhi) & 0x7fffffff) ^ sign;     // sign from the long double, the rest from the result
    return status;
}

// 0x10cd54a0  double -> long double tagged with operand size `bytes`
void __cdecl _FMputrt(REALT* dst, int bytes, double v)
{
    const u32* d = (const u32*)&v;
    u32 lo = d[0], hi = d[1];
    u32 e = hi >> 20 & 0x7ff;
    u32 mlo, mhi;
    u32 se = 0;

    if (e == 0 && lo == 0 && (hi & 0xfffff) == 0) {          // +-0
        mlo = 0;
        mhi = 0;
    } else {
        if (e == 0x7ff) {                       // inf / NaN
            se = 0x7fff;
        } else if (e == 0 && (lo != 0 || (hi & 0xfffff) != 0)) {   // double denormal: normalize
            u32 h = (hi & 0xfffff) << 11;
            u32 l = lo << 11;
            u32 m = h | lo >> 21 | 0x80000000;
            int n = 0;
            while ((h & 0x40000000) == 0) {
                h = (m & 0x3fffffff) << 1;
                m = (m & 0x80000000) | h | (l >> 31);
                l <<= 1;
                n++;
            }
            mlo = l << 1;
            mhi = (m & 0x3fffffff) << 1 | l >> 31 | (m & 0x80000000);
            se = (unsigned short)(0x3c00 - n);
            goto done;
        } else {
            se = (unsigned short)(e + 0x3c00);
        }
        mlo = lo << 11;
        mhi = (hi & 0xfffff) << 11 | lo >> 21 | 0x80000000;
    }
done:
    se ^= (hi >> 16 ^ se) & 0x8000;             // sign
    dst->w[0] = mlo;
    dst->w[1] = mhi;
    dst->w[2] = (u32)(unsigned short)bytes << 16 | (se & 0xffff);
}

// 0x10cd5660  does the double fit the destination size? size 4: also rounds *p to float. 0 = fits, 1 = out of range
__declspec(noinline) int __cdecl _FMcheck(double* p, int size)
{
    volatile double t;
    if (size == 4) {
        if (!(*p <= 3.4028234663852886e+38 && *p >= -3.4028234663852886e+38)) {
            double u;
            t = *p;
            u = t;
            if (u == u)
                return 1;
        }
        *p = (float)*p;
        return 0;
    }
    if (size == 8) {
        if (!(*p <= 1.7976931348623157e+308 && *p >= -1.7976931348623157e+308)) {
            double u;
            t = *p;
            u = t;
            if (u == u)
                return 1;
        }
    }
    return 0;
}

// 0x10cd5700  round *p to the given size (4 or 8) in place
int __cdecl _FMrt_trunc(REALT* p, int size)
{
    double d;
    float f;
    int st = 0;
    if (size == 8) {
        st = _FMget(&d, p);
        _FMputrt(p, 8, d);
        return st;
    }
    if (size == 4) {
        int i;
        _FMget(&d, p);
        f = (float)d;
        i = _FMcheck(&d, 4);
        _FMputrt(p, 4, (double)f);
        st = i;
    }
    return st;
}

// 0x10cd5780
__declspec(noinline) void __cdecl _FMqnan(void)
{
    double q;
    ((u32*)&q)[0] = 0;
    ((u32*)&q)[1] = 0x7ff80000;
    _FMputrt(&Flqnan, 8, q);
}

// 0x10cd57b0  float -> long double (size 4)
__declspec(noinline) void __cdecl _FMr4_rt(const float* v, REALT* dst)
{
    _FMputrt(dst, 4, (double)*v);
}

// 0x10cd57d0  long double -> float; returns the range check of the double value
int __cdecl _FMrt_r4(const REALT* v, float* out)
{
    double d;
    _FMget(&d, v);
    *out = (float)d;
    return _FMcheck(&d, 4);
}

// 0x10cd5800  double -> long double (size 8)
__declspec(noinline) void __cdecl _FMr8_rt(const double* v, REALT* dst)
{
    _FMputrt(dst, 8, *v);
}

// 0x10cd5820  long double -> double
int __cdecl _FMrt_r8(const REALT* v, double* out)
{
    double d;
    int st = _FMget(&d, v);
    *out = d;
    return st;
}

// 0x10cd5840  int -> long double (size 4)
__declspec(noinline) void __cdecl _FMi4_rt(const int* v, REALT* dst)
{
    _FMputrt(dst, 4, (double)*v);
}

// 0x10cd5860  unsigned -> long double (size 4)
__declspec(noinline) void __cdecl _FMu4_rt(const unsigned* v, REALT* dst)
{
    double d = (double)(int)*v;
    if ((int)*v < 0)
        d += 4294967296.0;
    _FMputrt(dst, 4, d);
}

// 0x10cd5890  long double -> unsigned (the double rounded to int64, low dword stored)
int __cdecl _FMrt_u4(const REALT* v, unsigned* out)
{
    double d;
    unsigned u;
    int st;
    st = _FMget(&d, v);
    u = (unsigned)d;
    *out = u;
    return st;
}

// 0x10cd58e0  negate. check != 0: range-check the result against the operand size
int __cdecl _FMneg(const REALT* a, REALT* dst, int check)
{
    double d;
    int sz;
    int st;
    _FMget(&d, a);
    d = -d;
    sz = FM_SIZE(a);
    st = check ? _FMcheck(&d, sz) : 0;
    _FMputrt(dst, sz, d);
    return st;
}

// 0x10cd5940
int __cdecl _FMadd(const REALT* a, const REALT* b, REALT* dst, int check)
{
    double da, db;
    int sz;
    int st;
    _FMget(&da, a);
    _FMget(&db, b);
    sz = FM_SSIZE(a);
    if (FM_SSIZE(b) > FM_SSIZE(a))
        sz = FM_SSIZE(b);
    db = da + db;
    st = check ? _FMcheck(&db, sz) : 0;
    _FMputrt(dst, sz, db);
    return st;
}

// 0x10cd59c0
int __cdecl _FMsub(const REALT* b, const REALT* a, REALT* dst, int check)
{
    double da, db;
    int sz;
    int st;
    _FMget(&db, b);
    _FMget(&da, a);
    sz = FM_SSIZE(a);
    if (FM_SSIZE(b) > FM_SSIZE(a))
        sz = FM_SSIZE(b);
    db = da - db;
    st = check ? _FMcheck(&db, sz) : 0;
    _FMputrt(dst, sz, db);
    return st;
}

// 0x10cd5a40
int __cdecl _FMmul(const REALT* a, const REALT* b, REALT* dst, int check)
{
    double da, db;
    int sz;
    int st;
    _FMget(&da, a);
    _FMget(&db, b);
    sz = FM_SSIZE(a);
    if (FM_SSIZE(b) > FM_SSIZE(a))
        sz = FM_SSIZE(b);
    db = da * db;
    st = check ? _FMcheck(&db, sz) : 0;
    _FMputrt(dst, sz, db);
    return st;
}

// 0x10cd5ac0  a / b; division by zero returns 1 without writing dst
int __cdecl _FMdiv(const REALT* a, const REALT* b, REALT* dst, int check)
{
    double da, db;
    int sz;
    int st = 1;
    _FMget(&db, b);
    if (db != 0.0) {
        _FMget(&da, a);
        sz = FM_SIZE(a);
        if (FM_SIZE(b) > FM_SIZE(a))
            sz = FM_SIZE(b);
        db = da / db;
        st = check ? _FMcheck(&db, sz) : 0;
        _FMputrt(dst, sz, db);
    }
    return st;
}

// 0x10cd5b60  compare a with b; op bit 1 = equal, 2 = greater, 4 = less; returns whether the relation is in op
int __cdecl _FMcompare(const void* a, int op, const void* b)
{
    double da, db;
    int flag;
    _FMget(&da, a);
    _FMget(&db, b);
    if (da == db)
        flag = 1;
    else {
        flag = 2;
        if (da <= db)
            flag = 4;
    }
    return (flag & op) != 0;
}

// 0x10cd5bd0  1 when the 10 significant bytes are identical
int __cdecl _FMexact_match(const void* a, const void* b)
{
    return memcmp(a, b, 10) == 0;
}
