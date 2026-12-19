// Stand-in callers for fmath.obj (never original code): the tiny REALT converters
// return a struct whose value the generated forwarders discard, so LTCG drops them.
// These callers consume the result and keep the functions out of line.
#include "c2.h"

REALT ProbeFmathSink;

#pragma inline_depth(0)
void __fastcall probe_FMr4(const float* v)
{
    _FMr4_rt(v, &ProbeFmathSink);
}
#pragma inline_depth()
