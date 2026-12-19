// Stand-in callers for msil.obj operand readers that the original reaches only through MsilReadTab.
// Not original code. Keeps them out of /OPT:REF so ltcg.py can score them.
#include "c2.h"

__pragma(inline_depth(0))
__declspec(noinline) void probe_msil_readers(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    probe_use((int)MSILReadLocNum(scope, pp, remaining));
    probe_use((int)MSILReadLocNum_S(scope, pp, remaining));
    probe_use((int)MSILGenLocNum0(scope, pp, remaining));
    probe_use((int)MSILGenLocNum1(scope, pp, remaining));
    probe_use((int)MSILGenLocNum2(scope, pp, remaining));
    probe_use((int)MSILGenLocNum3(scope, pp, remaining));
    probe_use((int)MSILReadArgNum(scope, pp, remaining));
    probe_use((int)MSILReadArgNum_S(scope, pp, remaining));
    probe_use((int)MSILGenArgNum0(scope, pp, remaining));
    probe_use((int)MSILGenArgNum1(scope, pp, remaining));
    probe_use((int)MSILGenArgNum2(scope, pp, remaining));
    probe_use((int)MSILGenArgNum3(scope, pp, remaining));
    probe_use((int)MSILReadI1(scope, pp, remaining));
    probe_use((int)MSILReadI4(scope, pp, remaining));
    probe_use((int)MSILReadI8(scope, pp, remaining));
    probe_use((int)MSILReadU1(scope, pp, remaining));
    probe_use((int)MSILReadU2(scope, pp, remaining));
    probe_use((int)MSILGenConstM1(scope, pp, remaining));
    probe_use((int)MSILGenConst0(scope, pp, remaining));
    probe_use((int)MSILGenConst1(scope, pp, remaining));
    probe_use((int)MSILGenConst2(scope, pp, remaining));
    probe_use((int)MSILGenConst3(scope, pp, remaining));
    probe_use((int)MSILGenConst4(scope, pp, remaining));
    probe_use((int)MSILGenConst5(scope, pp, remaining));
    probe_use((int)MSILGenConst6(scope, pp, remaining));
    probe_use((int)MSILGenConst7(scope, pp, remaining));
    probe_use((int)MSILGenConst8(scope, pp, remaining));
}
__pragma(inline_depth())
