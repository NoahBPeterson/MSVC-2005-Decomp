// No stand-ins needed for cinfo.c: the functions are all internal to the module's own link, and a
// hand-written is_entrypoint_helper would clash with p2symtab.c in the full c2score.py link.
// Kept as an empty placeholder so ltcg.py's --all-internal plan is not disturbed.
#include "c2.h"
