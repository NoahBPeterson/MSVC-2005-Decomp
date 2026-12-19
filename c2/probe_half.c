// Stand-in callers for half.c functions that LTCG gave custom conventions. Not original code.
// is_const(leaf in esi, v in eax) called from c2 with v == 0xff (HalfSrcIsLoByte 10c3ba40:
// `mov eax,0xff; call is_const`).
#include "c2.h"
#pragma inline_depth(0)

int __fastcall is_const(TUPLE* leaf, int v);

int probe_half_is_const_ff(TUPLE* leaf) { return is_const(leaf, 0xff); }

BLOCK* probe_half_block(volatile int i) { return (BLOCK*)(__int64)i; }
