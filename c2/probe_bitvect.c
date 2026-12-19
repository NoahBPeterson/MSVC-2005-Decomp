// Stand-in callers for bitvect.obj functions with LTCG custom conventions (tools/ltcg.py --internal).
// Not original code.
#include "c2.h"    // bitvect.h, and modules.h for the g1..g7/garr probe globals (defined in c2data.c)

__declspec(noinline) void probe_bitvect(FBV* a, FBV* b, FBV* c, SBV* s, SBV* t, unsigned n, FBVITER* it, SBVITER* sit, char* ch)
{
    probe_use(FbvTestBit(n, a));
    probe_use(FbvIsEmpty(a));
    probe_use(FbvCount(b));
    probe_use(SbvCount(s));
    probe_use(SbvCmp(s, t));
    probe_use((int)FbvCreate(n, 99));
    probe_use((int)FbvCreateFrom(a));
    FbvAnd3(a, b, c);
    FbvSetAll(a, 0);
    probe_use(FbvAnyCommon(a, b));
    probe_use(FbvNextEx(a, it));
    probe_use(FbvNext(a));
    probe_use((int)SbvCreate(n));
    probe_use((int)SbvCreateFrom(s));
    SbvFree(s);
    SbvSetBit(n, s);
    SbvClrBit(s, n);
    probe_use(SbvTestBit(s, n));
    probe_use(SbvTestAndSetBit(n, s));
    probe_use(SbvTestAndClrBit(n, t));
    SbvSetAll(s, n);
    SbvAnd(s, t);
    SbvOr(s, t);
    probe_use(SbvOrWithChange(s, t));
    SbvCopy(s, t);
    SbvMinus(s, t);
    SbvCalcDataFlow(s, t, s, t, ch);
    probe_use(SbvNextEx(s, sit));
    probe_use(SbvNext(s));
    probe_use(SbvAnyCommon(s, t));
    probe_use(SbvIsSubset(s, t));
    probe_use(SbvFirstBitCommon(s, t));
}

__declspec(noinline) void probe_pressure(int a, int b, int c, int d, int e, int f, int g)
{
    int x1 = a * 3, x2 = b * 5, x3 = c * 7, x4 = d * 9, x5 = e * 11, x6 = f * 13, x7 = g * 15;
    probe_use((int)SbvCreate(a));
    g1 = x1 + x2; g2 = x2 + x3; g3 = x3 + x4; g4 = x4 + x5; g5 = x5 + x6; g6 = x6 + x7; g7 = x7 + x1;
    probe_use(x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7);
}

__declspec(noinline) void probe_loop(SBV* s, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++) {
        SbvTestAndSetBit(i, s);
        SbvSetBit(i + 1, s);
        SbvSetAll(s, i);
        probe_use((int)SbvGetOrAddNode(s, i));
    }
}

__declspec(noinline) SBV* probe_p2(int a, int b, int c, int d, int e, int f, int g)
{
    int x1 = a * 3, x2 = b * 5, x3 = c * 7, x4 = d * 9, x5 = e * 11, x6 = f * 13, x7 = g * 15;
    SBV* s = SbvCreate(a);
    g1 = x1 + x2; g2 = x2 + x3; g3 = x3 + x4; g4 = x4 + x5; g5 = x5 + x6; g6 = x6 + x7; g7 = x7 + x1;
    return s;
}

__declspec(noinline) void probe_loop2(SBV* a, int n, int p, int q, int r, int s)
{
    int i, t = 0, u = 1, w = 2;
    for (i = 0; i < n; i++) {
        SBV* x = SbvCreate(i + p);
        SBVNODE* y = SbvGetOrAddNode(a, i * q);
        garr[i] = x;
        t += r * i; u ^= s + t; w += (int)y + u;
        y->bits |= t;
        SbvSetBit(i, x);
    }
    g1 = t; g2 = u; g3 = w;
}
