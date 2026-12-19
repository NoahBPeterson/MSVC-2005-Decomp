// Stand-in caller experiments for graph.obj. Not original code; not linked into the
// scored build (`tools/ltcg.py ... src/c2/graph.c src/c2/bitvect.c --all-internal`).
//
// Hand-written callers for all five graph functions were tried with several shapes
// (generated-forwarder-like signature-only callers, callers that keep a second value
// live across the call, callers that load the graph from a global, and callers that
// use the graph before the call). None changed which register LTCG picks for the
// graph argument in GrInitDFOWalk (always edx in our link, esi in c2) or the
// prologue/epilogue shape of GrInsertNode. The generated forwarders are therefore
// used; see work/fleet/graph.md.
