// Stand-in callers for output.obj (never scored; tools/ltcg.py links probe_* as roots): not original code.
#include "link.h"

// StdOutPutc 0x486160: every caller in link.exe passes L'\n', which LTCG propagated into the callee.
#pragma inline_depth(0)
void probe_output_StdOutPutc(void)
{
    StdOutPutc(L'\n');
}
#pragma inline_depth()
