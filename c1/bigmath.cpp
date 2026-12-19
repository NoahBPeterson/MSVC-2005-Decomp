// bigmath.obj: 64-bit integer text conversion (_IMatoi, _IMltoa with its formatting helper) and the conversion
// of a real constant to a 64-bit integer with an overflow flag (_IMrt_bigint).
// Status: src/c1/bigmath.md.
#include "c1.h"
#include <math.h>

#define C1_FILE "bigmath.c"

/* local declarations: to merge into the shared headers */
struct s_realt {                                     // a real constant, 12 bytes (see fmath.cpp)
    double m_val;                                    // +0x00
    unsigned short m_x08;
    short m_size;                                    // +0x0a
};
extern "C" int __cdecl _FMrt_r8(s_realt const* src, double* dst);                          // 0x10a62d60

__int64 __fastcall _IMatoi(char*);                                                         // 0x10a1d840
char* __fastcall _IMltoa(__int64 const&, char*, int, int);                                 // 0x10a1d8c0
int __fastcall _IMrt_bigint(s_realt&, __int64&);                                           // 0x10a1d900

// the digits of v in the given radix, with a leading '-' if asked, written to buf
// @ 0x10a1d7c0
// regs: buf eax, v ecx
static void IMformat(char* buf, __int64 const& v, int radix, int neg)
{
    __int64 val = v;
    if (neg) {
        *buf++ = '-';
        val = -val;
    }
    char* first = buf;
    do {
        *buf++ = "0123456789abcdefghijklmnopqrstuvwxyz"[(unsigned __int64)val % (unsigned)radix];
        val = (unsigned __int64)val / (unsigned)radix;
    } while (val);
    *buf = 0;
    for (char* last = buf - 1; first < last; first++, last--) {
        char c = *first;
        *first = *last;
        *last = c;
    }
}

// @ 0x10a1d840
// regs: s eax
__int64 __fastcall _IMatoi(char* s)
{
    bool neg = false;
    if (*s == '-') {
        neg = true;
        s++;
    } else if (*s == '+') {
        s++;
    }
    __int64 v = 0;
    unsigned char c = *s;
    for (;;) {
        if (!isdigit(c) || (signed char)c < 0)
            return v;
        int d = (signed char)c - '0';
        c = s[1];
        v += d;
        s++;
        if (c == 0)
            return neg ? -v : v;
        v *= 10;
    }
}

// @ 0x10a1d8c0
// regs: v ecx, buf esi, radix edx
char* __fastcall _IMltoa(__int64 const& v, char* buf, int radix, int unsignedFlag)
{
    if (unsignedFlag == 0 && radix == 10 && v < 0)
        IMformat(buf, v, 10, 1);
    else
        IMformat(buf, v, radix, 0);
    return buf;
}

// out gets the truncated value; the result is nonzero if the magnitude exceeds what 64 bits hold
// @ 0x10a1d900
// regs: r [esp+4], out ecx
int __fastcall _IMrt_bigint(s_realt& r, __int64& out)
{
    double d;
    char buf[0x136];

    _FMrt_r8(&r, &d);
    memset(buf, 0, sizeof buf);
    d = (d < 0.0) ? ceil(d) : floor(d);
    sprintf_s(buf, sizeof buf, "%.lf", d);
    out = 0;
    out = _IMatoi(buf);
    size_t len = strlen(buf);
    char* digits = buf;
    if (buf[0] == '-')
        digits = buf + 1;
    if (len < 0x14)
        return 0;
    if (len > 0x14)
        return 1;
    return memcmp(digits, "18446744073709551615", 0x15) > 0;
}
