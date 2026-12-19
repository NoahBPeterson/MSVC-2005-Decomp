// Stand-ins for callees in other c2 modules, appended to the generated probe_tuple.c. Not original code.
// getmem: memallo.c's real one (its stand-in here was dropped at the 2026-12-13 integration).
#pragma inline_depth()

#pragma inline_depth(0)
// Callers whose constant arguments LTCG propagated into the callee in c2.
void stub_TupMakeTernary(unsigned op, TUPLE* d, TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* w)
{
    probe_use((int)TupMakeTernary(op, 0x2004, d, a, b, c, TupInsertBefore, w));
}
void stub_TupMakeMultiSrc(unsigned op, TY ty, TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* w)
{
    probe_use((int)TupMakeMultiSrc(op, ty, 0, a, b, c, 0, TupInsertBefore, w));
}
void stub_TupMakeQuestion(TY ty, TUPLE* d, TUPLE* a, TUPLE* b, TUPLE* c, unsigned char cc, TUPINSERTFN f, TUPLE* w)
{
    probe_use((int)TupMakeQuestion(OPQUESTION, ty, d, a, b, c, cc, f, w));
}
void stub_TupMakeIntrinsic(TY ty, TUPLE* d, TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* e, unsigned short n,
                            TUPINSERTFN f, TUPLE* w)
{
    probe_use((int)TupMakeIntrinsic(OPINTRINSIC, ty, d, a, b, c, e, n, f, w));
}
void stub_TupMakeSwitch(unsigned op, TY ty, TUPLE* s, TUPLE* d, TUPINSERTFN f, TUPLE* w)
{
    probe_use((int)TupMakeSwitch(op, ty, s, d, 0, f, w));
}
void stub_TupMakeTupListFromStream(TUPLE* a, TUPLE* b)
{
    probe_use((int)TupMakeTupListFromStream(OPTUPLIST, 0x8000, a, b));
}
void stub_TupMakeTmpCompare(TY ty, TUPLE* a, TUPLE* b, TUPINSERTFN f, TUPLE* w)
{
    probe_use((int)TupMakeTmpCompare(0x2b6, ty, a, b, f, w));
}
void stub_TupMakeTmpIntrinsic(TY ty, unsigned op, TUPLE* a, TUPLE* b, TUPLE* c, unsigned short n,
                               TUPINSERTFN f, TUPLE* w)
{
    probe_use((int)TupMakeTmpIntrinsic(op, ty, a, b, c, 0, n, f, w));
}
void stub_TupMakeBLTUnary(unsigned op, TUPLE* a, TUPLE* w)
{
    probe_use((int)TupMakeBLTUnary(op, 0xf010, a, TupInsertBefore, w));
}
void stub_TupFindDefSymBBLimited(TUPLE* t, SYM* s, TUPLE** d)
{
    probe_use((int)TupFindDefSymBBLimited(t, s, d, 0x7fffffff));
}
void stub_TupFindProperDefSymBBLimited(TUPLE* t, SYM* s)
{
    probe_use((int)TupFindProperDefSymBBLimited(t, s, 0, 0x7fffffff));
}
#pragma inline_depth()
