/* Stand-in callers for codew.obj (not original code). */
#include "c2.h"

void probe_codew_applyfixup(TUPLE* t, long off)
{
    WvmCoApplyFixup(t, off);
}
