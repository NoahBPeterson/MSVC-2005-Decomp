// Intentionally empty. Experiments with a getmem stand-in (both an inlinable one with a
// volatile double and a __declspec(noinline) one with an aligned local) were tried and
// reverted: LTCG either inlined it into every caller or gave callers `and esp,-8` frames,
// which moved several functions further from the original. See work/fleet/pogofg.md.
// Hand-written stand-in callers for internal pogofg functions can go here if needed.
#include "c2.h"
