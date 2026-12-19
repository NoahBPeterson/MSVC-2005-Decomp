// Stand-in callers for sse.c functions that LTCG gave custom conventions (tools/ltcg.py --all-internal).
// A function some hand-written stand-in calls gets no generated forwarder, so these shape the convention
// the way c2's own callers did. Not original code.
#include "c2.h"
#pragma inline_depth(0)

void stub_SseDoXfyTup(TUPLE* t) { SseDoXfyTup(t, 1); }
void stub_SseDoXfyTup0(TUPLE* t) { SseDoXfyTup(t, 0); }
void stub_SseXfyTup(FUNC* f) { SseXfyTup(f); }
void stub_SseXfyExpr(EXPRTREE* e) { SseXfyExpr(e, 0, 0); }
