// Hand-written stand-in callers for dag.obj (not original code).
// inline_depth(0) keeps the callees out of line; their shape steers LTCG's register conventions.
#include "c2.h"
#pragma inline_depth(0)

void stub_DagAddSymRef(SYM* s, DAGNODE* n) { DagAddSymRef(s, n); }
void stub_DagAddSymDef(SYM* s, DAGNODE* n) { DagAddSymDef(s, n); }
