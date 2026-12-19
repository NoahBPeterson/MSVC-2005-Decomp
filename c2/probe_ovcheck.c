// Stand-in callers for ovcheck.obj (not original code).
//
// globlopt.obj's LoptBoundOk 0x10b40760 is the only caller of the three Ov* functions: c2 inlined all three of
// their bodies into it, once per operator, so the call sites are the operator branches of LoptBoundOk
// (0x2a5 add, 0x2a6 sub, 0x2a7 mul). The three stand-ins below take the callee's arguments in LoptBoundOk's
// order (x, y, type for add/sub; y, x + 1, type for mul) and nothing else, so the conventions LTCG picks for
// Ov* here come from the same kind of caller that produced them in c2.
#include "c2.h"

__declspec(noinline) int __fastcall probe_ov_add(__int64 x, __int64 y, unsigned short t)
{
    return OvAddOverflowed(x, y, t);
}

__declspec(noinline) int __fastcall probe_ov_sub(__int64 x, __int64 y, unsigned short t)
{
    return OvSubtractOverflowed(x, y, t);
}

__declspec(noinline) int __fastcall probe_ov_mul(__int64 x, __int64 y, unsigned short t)
{
    return OvMultiplyOverflowed(y, x + 1, t);
}

// op 1 add, 2 sub, 3 mul: the three inlined copies of LoptBoundOk
__declspec(noinline) int __fastcall probe_ov_bound(int op, TUPLE* p, TUPLE* q, unsigned short ty)
{
    __int64 x = p->u.icon.value;
    __int64 y = q->u.icon.value;
    int r;

    switch (op) {
    case 1:  r = probe_ov_add(x, y, ty); break;
    case 2:  r = probe_ov_sub(x, y, ty); break;
    default: r = probe_ov_mul(x, y, ty); break;
    }
    return r;
}
