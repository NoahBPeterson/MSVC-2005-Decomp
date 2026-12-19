// Stand-in callees for pogomd.c (src/c2/pogomd.c). Never original code.
// These are c2 functions pogomd calls that live in modules not decompiled into src/c2 yet; each keeps the
// argument/return shape the original gives it, so LTCG picks the same registers as in c2.dll. (An inlined-callee
// stand-in changes codegen elsewhere, so a stand-in that would be inlined must be left out: only put one here when
// the original c2.dll calls the function out of line.)
#include "c2.h"
#pragma inline_depth(0)
