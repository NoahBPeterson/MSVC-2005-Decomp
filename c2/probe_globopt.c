// Stand-in callers for globopt.obj (src/c2/globopt.c). Not original code.
#include "c2.h"

// GoptEquivClassIsLive's one caller in c2 (GoptCodeMotionBlock's family) passes the globals GoptLoopLiveIn and
// GoptLoopDeadIn, which LTCG folded into the callee; this caller does the same.
int probe_globopt_equiv(SYM* s)
{
    return GoptEquivClassIsLive(s, GoptLoopLiveIn, GoptLoopDeadIn);
}

// The globopt functions that c2.dll calls only from inside globopt.obj (original cross-references). Naming them in
// a hand-written stand-in stops tools/ltcg.py from generating a forwarder caller for each, so (as in c2) only the
// real callers in globopt.c decide each one's register convention. The calls are dead code.
void probe_globopt_internal_only(void)
{
    if (0) {
        GoptInitFunc(0); GoptCheckLoop(0, 0); GoptDeleteTuples(0, 0); GoptRebuildFlowGraph(0, 0); GoptTermFunc(0);
        GoptRebuildHashTable(0); GoptCheckTooCheapCse(0); GoptCheckTooCheapCseTree(0);
        GoptTrackInitializerReferenced(0, 0); GoptCanonicalize(0); GoptFoldRotate(0);
        GoptFoldConstantStrlen(0); GoptFoldConstantWcslen(0); GoptCheckAssumeExpr(0, 0, 0); GoptRemoveAssumes(0);
        GoptQuickInstrDominates(0, 0); GoptQuickInstrPostDominates(0, 0); GoptReferencedInFlow(0, 0, 0);
        GoptReverseCopyProp(0); GoptUpdateDataFlow(0, 0); GoptCalcLoopAltered(0); GoptSortRegionConstants(0);
        GoptSingleUseCpropAliasRefIndex(0);
        GoptSingleUseCopyPropOptimizeExprOk(0, 0); GoptSingleUseCopyProp(0);
        GoptSingleUseCopyPropLegal(0, 0, 0); GoptSideEffectsInRange(0, 0); GoptRebuildSdsu(0);
        GoptLocalReverseCopyPropagation(0); GoptLocalForwardCopyPropagation(0); GoptLocalCopyPropagation(0);
        GoptOptimizeInstr(0, 0, 0); GoptOptimizeLoop(0, 0); GoptCountLoopAvailOut(0); GoptOptimizeLoopHelper(0, 0);
        GoptCodeMotionBlock(0, 0, 0); GoptRehashDst(0, 0, 0, 0); GoptRehashExpr(0, 0, 0, 0, 0); GoptRehashValue(0);
        GoptIsRedundantStore(0, 0); GoptDetermineCondition(0, 0); GoptCommonSubExpression(0, 0, 0);
        GoptRemoveRedundantCmp(0, 0, 0, 0, 0, 0); GoptCantCse(0); GoptLimitCsesFromLoop(0);
        GoptInvariantCodeMotionOk(0); GoptInvariantCodeMotion(0, 0, 0); GoptEquivable(0, 0);
        GoptChangeSDSUtoSDMU(0); GoptWvmCanCopyPropInto(0, 0); GoptWvmCanCopyProp(0, 0);
        GoptSimpleConstantFoldFunc(0); GoptGetCondCode(0); GoptRangeCmpFold(0, 0);
        GoptIsSymAvail(0); GoptGenSym(0); GoptKillExpr(0, 0); GoptKillAssigns(0, 0); GoptCleanUp(0);
        GoptEquivClassIsLive(0, 0, 0); GoptCompareSpecialCase(0, 0, 0, 0, 0, 0);
        GoptConstantFoldCompareBlk(0, 0, 0); GoptRedirectConstantCompareJump(0, 0, 0, 0, 0, 0);
        GoptConstantReturnBlk(0, 0); GoptSymFree(0);
    }
}
