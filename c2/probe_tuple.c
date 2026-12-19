// Stand-in callers for tuple.c functions that LTCG gave custom conventions (tools/ltcg.py --internal).
// Generated; not original code. inline_depth(0) keeps the callees out of line.
#include "c2.h"
#pragma inline_depth(0)

void stub_TupAlloc(unsigned char kind) { probe_use((int)TupAlloc(kind)); }
void stub_TupReadsVolatile(TUPLE* t) { probe_use((int)TupReadsVolatile(t)); }
void stub_TupHasVolatileSrc(TUPLE* t) { probe_use((int)TupHasVolatileSrc(t)); }
void stub_TupHasVolatileDst(TUPLE* t) { probe_use((int)TupHasVolatileDst(t)); }
void stub_TupRemoveVolatilePASes(TUPLE* t, int src) { TupRemoveVolatilePASes(t, src); }
void stub_TupFreeList(TUPLE* list) { TupFreeList(list); }
void stub_TupUnlink(TUPLE* t) { TupUnlink(t); }
void stub_TupMoveAfter(TUPLE* t, TUPLE* after) { TupMoveAfter(t, after); }
void stub_TupMoveBefore(TUPLE* t, TUPLE* before) { TupMoveBefore(t, before); }
void stub_TupMoveRangeBefore(TUPLE* first, TUPLE* last, TUPLE* before) { TupMoveRangeBefore(first, last, before); }
void stub_TupUnlinkMemRefRegs(TUPLE* instr, TUPLE* leaf) { TupUnlinkMemRefRegs(instr, leaf); }
void stub_TupRemoveLabel(TUPLE* lab) { TupRemoveLabel(lab); }
void stub_TupRemoveBranch(TUPLE* t) { TupRemoveBranch(t); }
void stub_TupRemoveSwitch(TUPLE* t) { TupRemoveSwitch(t); }
void stub_TupRemoveRange(TUPLE* first, TUPLE* end) { TupRemoveRange(first, end); }
void stub_TupReplace(TUPLE* old, TUPLE* t) { TupReplace(old, t); }
void stub_TupCopyList(TUPLE* list) { probe_use((int)TupCopyList(list)); }
void stub_TupCopyUniqueList(TUPLE* list) { probe_use((int)TupCopyUniqueList(list)); }
void stub_TupCopyUniqueTupleList(TUPLE* list) { probe_use((int)TupCopyUniqueTupleList(list)); }
void stub_TupCopyOneUnique(TUPLE* t, int unused) { probe_use((int)TupCopyOneUnique(t, unused)); }
void stub_TupClearRenameTmpSyms(TUPLE* t) { TupClearRenameTmpSyms(t); }
void stub_TupSetRenameTmpSym(SYM* s) { probe_use((int)TupSetRenameTmpSym(s)); }
void stub_TupUseLeaf(TUPLE* l) { probe_use((int)TupUseLeaf(l)); }
void stub_TupMakeIntConst(TY ty, __int64 value) { probe_use((int)TupMakeIntConst(ty, value)); }
void stub_TupMakeRegSet(unsigned value) { probe_use((int)TupMakeRegSet(value)); }
void stub_TupMakeSymSet(unsigned pas) { probe_use((int)TupMakeSymSet(pas)); }
void stub_TupMakeFloatConst(TY ty, const u32* value) { probe_use((int)TupMakeFloatConst(ty, value)); }
void stub_TupMakeReg(unsigned opcode, TY ty, SYM* sym, SYM* reg) { probe_use((int)TupMakeReg(opcode, ty, sym, reg)); }
void stub_TupMakeDataAddr(unsigned opcode, SYM* sym) { probe_use((int)TupMakeDataAddr(opcode, sym)); }
void stub_TupMakeCodeAddr(unsigned opcode, SSR* ssr) { probe_use((int)TupMakeCodeAddr(opcode, ssr)); }
void stub_TupMakeSym(unsigned opcode, TY ty, SYM* sym) { probe_use((int)TupMakeSym(opcode, ty, sym)); }
void stub_TupMakeSymSimple(SYM* sym) { probe_use((int)TupMakeSymSimple(sym)); }
void stub_TupMakeEa(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index) { probe_use((int)TupMakeEa(opcode, ty, sym, disp, base, index)); }
void stub_TupMakeIndir(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index, unsigned pas, unsigned char align) { probe_use((int)TupMakeIndir(opcode, ty, sym, disp, base, index, pas, align)); }
void stub_TupChangeToSym(TUPLE* l) { TupChangeToSym(l); }
void stub_TupChangeSDSUtoSDMU(TUPLE* t) { TupChangeSDSUtoSDMU(t); }
void stub_TupChangeLeafType(TUPLE* l, TY ty) { probe_use((int)TupChangeLeafType(l, ty)); }
void stub_TupMakeCondSetterList(TUPLE* br, TUPLE* setter) { TupMakeCondSetterList(br, setter); }
void stub_TupCopyCondSetterList(TUPLE* br) { probe_use((int)TupCopyCondSetterList(br)); }
void stub_TupMakeCaseListNext(TUPLE* sw, int v10, int v0c, TUPLE* label, TUPLE* next) { probe_use((int)TupMakeCaseListNext(sw, v10, v0c, label, next)); }
void stub_TupInsertBeforeSrc(TUPLE* instr, TUPLE* before, TUPLE* l) { TupInsertBeforeSrc(instr, before, l); }
void stub_TupAppendSrc(TUPLE* instr, TUPLE* l) { probe_use((int)TupAppendSrc(instr, l)); }
void stub_TupPrependSrc(TUPLE* instr, TUPLE* l) { probe_use((int)TupPrependSrc(instr, l)); }
void stub_TupAppendDst(TUPLE* instr, TUPLE* l) { probe_use((int)TupAppendDst(instr, l)); }
void stub_TupPrependDst(TUPLE* instr, TUPLE* l) { probe_use((int)TupPrependDst(instr, l)); }
void stub_TupAppendTmpregDst(TUPLE* instr, TUPLE* l) { TupAppendTmpregDst(instr, l); }
void stub_TupAppendMemRefReg(TUPLE* instr, TUPLE* r) { probe_use((int)TupAppendMemRefReg(instr, r)); }
void stub_TupAppendSrcInstrMemRefRegs(TUPLE* instr) { TupAppendSrcInstrMemRefRegs(instr); }
void stub_TupDetachInstrMemRefRegs(TUPLE* instr) { TupDetachInstrMemRefRegs(instr); }
void stub_TupAttachInstrMemRefRegs(TUPLE* instr) { TupAttachInstrMemRefRegs(instr); }
void stub_TupQueryLeafLocation(TUPLE* instr, TUPLE* l) { probe_use((int)TupQueryLeafLocation(instr, l)); }
void stub_TupRemoveMemRefRegs(TUPLE* instr, TUPLE* l) { TupRemoveMemRefRegs(instr, l); }
void stub_TupAddToBranchList(TUPLE* label, TUPLE* br) { TupAddToBranchList(label, br); }
void stub_TupRemoveFromBranchList(TUPLE* br, TUPLE* label) { TupRemoveFromBranchList(br, label); }
void stub_TupRemoveFromCondSetterList(TUPLE* br, TUPLE* setter) { TupRemoveFromCondSetterList(br, setter); }
void stub_TupFindMemRef(TUPLE* instr, TUPLE* reg, TUPLE** list) { probe_use((int)TupFindMemRef(instr, reg, list)); }
void stub_TupReplaceDstVolatile(TUPLE* instr, TUPLE* old, TUPLE* n, int unused1, int unused2) { probe_use((int)TupReplaceDstVolatile(instr, old, n, unused1, unused2)); }
void stub_TupReplaceTmpRegDst(TUPLE* instr, TUPLE* old, TUPLE* n) { TupReplaceTmpRegDst(instr, old, n); }
void stub_TupReplaceSrcVolatile(TUPLE* instr, TUPLE* old, TUPLE* n, int oldVol, int newVol) { probe_use((int)TupReplaceSrcVolatile(instr, old, n, oldVol, newVol)); }
void stub_TupReplaceBranchTarget(TUPLE* br, TUPLE* label, int all) { TupReplaceBranchTarget(br, label, all); }
void stub_TupReplaceSwitchCaseTarget(TUPLE* t, int all, TUPLE* label) { TupReplaceSwitchCaseTarget(t, all, label); }
void stub_TupReplaceJumpTableTarget(TUPLE* jmp, TUPLE* oldLabel, TUPLE* newLabel) { TupReplaceJumpTableTarget(jmp, oldLabel, newLabel); }
void stub_TupInsertAfterLeaf(TUPLE* instr, TUPLE* after, TUPLE* l) { probe_use((int)TupInsertAfterLeaf(instr, after, l)); }
void stub_TupMakeInstr(unsigned opcode, TY ty, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeInstr(opcode, ty, insert, where)); }
void stub_TupMakeInstrNoSrc(unsigned opcode, TY ty, TUPLE* dst, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeInstrNoSrc(opcode, ty, dst, insert, where)); }
void stub_TupMakeUnaryNoDst(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeUnaryNoDst(opcode, ty, src, insert, where)); }
void stub_TupVolatilize(TUPLE* t, int flag) { probe_use((int)TupVolatilize(t, flag)); }
void stub_TupMakeUnary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeUnary(opcode, ty, dst, src, insert, where)); }
void stub_TupMakeMbUnary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPLE* size, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeMbUnary(opcode, ty, dst, src, size, insert, where)); }
void stub_TupChangeMbOpToOp(TUPLE* t, unsigned opcode) { TupChangeMbOpToOp(t, opcode); }
void stub_TupMakeBinary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeBinary(opcode, ty, dst, src1, src2, insert, where)); }
void stub_TupSameArgsInCallSignature(CALLARG* a, int n, CALLARG* b) { probe_use((int)TupSameArgsInCallSignature(a, n, b)); }
void stub_TupLookUpCallSignature(unsigned hash, int nargs, unsigned char conv, TY rty, int rinfo, CALLARG* args) { probe_use((int)TupLookUpCallSignature(hash, nargs, conv, rty, rinfo, args)); }
void stub_TupEnterCallSignature(unsigned char conv, TY rty, int rinfo, int nargs, CALLARG* args) { probe_use((int)TupEnterCallSignature(conv, rty, rinfo, nargs, args)); }
void stub_TupGetCallSignature(TUPLE* t) { probe_use((int)TupGetCallSignature(t)); }
void stub_TupGetCallDescr(void* a, void* b) { probe_use((int)TupGetCallDescr(a, b)); }
void stub_TupMakeCall(unsigned opcode, TY ty, TUPLE* dst, TUPLE* target, unsigned char flags, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeCall(opcode, ty, dst, target, flags, insert, where)); }
void stub_TupChangeToCall(TUPLE* old, unsigned opcode, TUPLE* target, unsigned char flags) { probe_use((int)TupChangeToCall(old, opcode, target, flags)); }
void stub_TupMakeReturn(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeReturn(opcode, ty, dst, src, insert, where)); }
void stub_TupMakeBranch(unsigned opcode, unsigned char cc, TUPLE* target, TUPLE* cond, TUPLE* setter, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeBranch(opcode, cc, target, cond, setter, insert, where)); }
void stub_TupMakeTupList(unsigned opcode, TY ty) { probe_use((int)TupMakeTupList(opcode, ty)); }
void stub_TupMakeExcept(unsigned opcode, TY ty) { probe_use((int)TupMakeExcept(opcode, ty)); }
void stub_TupMakeProbe(int id) { probe_use((int)TupMakeProbe(id)); }
void stub_TupMakeLabel(SSR_LABEL* s) { probe_use((int)TupMakeLabel(s)); }
void stub_TupFindOrMakeAnAdjacentLabel(TUPLE* t) { probe_use((int)TupFindOrMakeAnAdjacentLabel(t)); }
void stub_TupIsAnnotation(TUPLE* t) { probe_use((int)TupIsAnnotation(t)); }
void stub_TupTransferAnnotationsInRange(TUPLE* first, TUPLE* last, TUPLE* before, int unused) { probe_use((int)TupTransferAnnotationsInRange(first, last, before, unused)); }
void stub_TupMakeExit(int value) { probe_use((int)TupMakeExit(value)); }
void stub_TupMakePragma(unsigned opcode) { probe_use((int)TupMakePragma(opcode)); }
void stub_TupMakePhysReg(int reg, TY ty) { probe_use((int)TupMakePhysReg(reg, ty)); }
void stub_TupMakePhysRegTmpReg(int reg, TY ty) { probe_use((int)TupMakePhysRegTmpReg(reg, ty)); }
void stub_TupMakeTmpReg(TY ty) { probe_use((int)TupMakeTmpReg(ty)); }
void stub_TupMakeTmpVar(TY ty) { probe_use((int)TupMakeTmpVar(ty)); }
void stub_TupMakeBLT(TY ty) { probe_use((int)TupMakeBLT(ty)); }
void stub_TupMakeUserVar(SSR* ssr) { probe_use((int)TupMakeUserVar(ssr)); }
void stub_TupMakeUserAddr(SSR* ssr) { probe_use((int)TupMakeUserAddr(ssr)); }
void stub_TupMakeTmpUnary(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeTmpUnary(opcode, ty, src, insert, where)); }
void stub_TupMakeTmpMbUnary(unsigned opcode, TY ty, TUPLE* src, TUPLE* size, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeTmpMbUnary(opcode, ty, src, size, insert, where)); }
void stub_TupMakeTmpBinary(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeTmpBinary(opcode, ty, src1, src2, insert, where)); }
void stub_TupMakeTmpQuestion(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPLE* src3, unsigned char cc, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeTmpQuestion(opcode, ty, src1, src2, src3, cc, insert, where)); }
void stub_TupMakeTmpCall(unsigned opcode, TY ty, TUPLE* target, unsigned char flags, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeTmpCall(opcode, ty, target, flags, insert, where)); }
void stub_TupFindNextBB(TUPLE* t, unsigned char kind) { probe_use((int)TupFindNextBB(t, kind)); }
void stub_TupFindNextInstrBB(TUPLE* t) { probe_use((int)TupFindNextInstrBB(t)); }
void stub_TupFindBlock(TUPLE* t) { probe_use((int)TupFindBlock(t)); }
void stub_TupFindPrevInstrBB(TUPLE* t) { probe_use((int)TupFindPrevInstrBB(t)); }
void stub_TupFindNextInstr(TUPLE* t) { probe_use((int)TupFindNextInstr(t)); }
void stub_TupFindPrevInstr(TUPLE* t) { probe_use((int)TupFindPrevInstr(t)); }
void stub_TupFindPrevLabelOrInstrBB(TUPLE* t) { probe_use((int)TupFindPrevLabelOrInstrBB(t)); }
void stub_TupFindNextLabelOrInstrBB(TUPLE* t) { probe_use((int)TupFindNextLabelOrInstrBB(t)); }
void stub_TupFindPrevLineOffset(TUPLE* t) { probe_use((int)TupFindPrevLineOffset(t)); }
void stub_TupMakeHshSym(unsigned opcode, TY ty, TUPLE* a, TUPLE* b) { probe_use((int)TupMakeHshSym(opcode, ty, a, b)); }
void stub_TupMakeHshBinary(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where) { probe_use((int)TupMakeHshBinary(opcode, ty, src1, src2, insert, where)); }
void stub_TupQuerySideEffectDst(TUPLE* t) { probe_use((int)TupQuerySideEffectDst(t)); }
void stub_TupQuerySideEffectForDeadStore(TUPLE* t) { probe_use((int)TupQuerySideEffectForDeadStore(t)); }
void stub_TupQuerySideEffectHelper(TUPLE* t, unsigned char forDeadStore) { probe_use((int)TupQuerySideEffectHelper(t, forDeadStore)); }
void stub_TupCallSideEffectCardinality(TUPLE* t) { probe_use((int)TupCallSideEffectCardinality(t)); }
void stub_TupQueryCallSideEffect(TUPLE* t) { probe_use((int)TupQueryCallSideEffect(t)); }
void stub_TupQueryCallSsrSideEffect(SSR* s) { probe_use((int)TupQueryCallSsrSideEffect(s)); }
void stub_TupCallReferenceTooBigPasIndex(TUPLE* t) { probe_use((int)TupCallReferenceTooBigPasIndex(t)); }
void stub_TupCallHasIEEE(TUPLE* t) { probe_use((int)TupCallHasIEEE(t)); }
void stub_TupQuerySideEffectInTree(TUPLE* t) { probe_use((int)TupQuerySideEffectInTree(t)); }
void stub_TupGetCallFeSym(TUPLE* t) { probe_use((int)TupGetCallFeSym(t)); }
void stub_TupFindReg(TUPLE* l, SYM* reg) { probe_use((int)TupFindReg(l, reg)); }
void stub_TupFindSrcRegInterf(TUPLE* t, SYM* reg) { probe_use((int)TupFindSrcRegInterf(t, reg)); }
void stub_TupFindDstRegInterf(TUPLE* t, SYM* reg) { probe_use((int)TupFindDstRegInterf(t, reg)); }
void stub_TupFindSrcSym(TUPLE* t, SYM* s) { probe_use((int)TupFindSrcSym(t, s)); }
void stub_TupFindDstSym(TUPLE* t, SYM* s) { probe_use((int)TupFindDstSym(t, s)); }
void stub_TupFindUseCallOrIntrinsic(TUPLE* t, TUPLE** use) { probe_use((int)TupFindUseCallOrIntrinsic(t, use)); }
void stub_TupFindUseSym(TUPLE* t, SYM* s, TUPLE** use) { probe_use((int)TupFindUseSym(t, s, use)); }
void stub_TupFindNextBLTUse(SYM* s, TUPLE* t, TUPLE** use) { probe_use((int)TupFindNextBLTUse(s, t, use)); }
void stub_TupFindFirstBLTDef(SYM* s, TUPLE* t, TUPLE** def) { probe_use((int)TupFindFirstBLTDef(s, t, def)); }
void stub_TupFindDefSym(TUPLE* t, SYM* s, TUPLE** def) { probe_use((int)TupFindDefSym(t, s, def)); }
void stub_TupFindNextUseBB(TUPLE* t, SYM* s) { probe_use((int)TupFindNextUseBB(t, s)); }
void stub_TupFindRegUseBB(TUPLE* t, SYM* reg, TUPLE** use) { probe_use((int)TupFindRegUseBB(t, reg, use)); }
void stub_TupFindRegDefBB(TUPLE* t, SYM* reg, TUPLE** def) { probe_use((int)TupFindRegDefBB(t, reg, def)); }
void stub_TupFindRegDefExtendedBB(TUPLE* t, SYM* reg, TUPLE** def) { probe_use((int)TupFindRegDefExtendedBB(t, reg, def)); }
void stub_TupListUsesRegInternal(TUPLE* t, SYM* reg) { probe_use((int)TupListUsesRegInternal(t, reg)); }
void stub_TupIsOpcodeSignSensitive(unsigned opcode) { probe_use((int)TupIsOpcodeSignSensitive(opcode)); }
void stub_TupIsOpcodeAssertion(unsigned opcode) { probe_use((int)TupIsOpcodeAssertion(opcode)); }
void stub_TupTransferSrcs(TUPLE* to, TUPLE* from) { TupTransferSrcs(to, from); }
void stub_TupTransferSymsets(TUPLE* to, TUPLE* from) { TupTransferSymsets(to, from); }
void stub_TupIsOpcodeUnary(unsigned opcode) { probe_use((int)TupIsOpcodeUnary(opcode)); }
void stub_TupIsBinary(TUPLE* t) { probe_use((int)TupIsBinary(t)); }
void stub_TupIsOpcodeCommutative(unsigned opcode) { probe_use((int)TupIsOpcodeCommutative(opcode)); }
void stub_TupIsCommutative(TUPLE* t) { probe_use((int)TupIsCommutative(t)); }
void stub_TupCmpMemRefFields(TUPLE* a, TUPLE* b) { probe_use((int)TupCmpMemRefFields(a, b)); }
void stub_TupLeafListsAreEquivalent(TUPLE* a, TUPLE* b) { probe_use((int)TupLeafListsAreEquivalent(a, b)); }
void stub_TupFixIval(__int64 v, TY ty) { probe_use((int)TupFixIval(v, ty)); }
void stub_TupMinValForType(TY ty) { probe_use((int)TupMinValForType(ty)); }
void stub_TupCmpIval(TUPLE* t, __int64 v) { probe_use((int)TupCmpIval(t, v)); }
void stub_TupSetInstrBlock(FUNC* f) { TupSetInstrBlock(f); }
void stub_TupInvertCBranch(TUPLE* t) { TupInvertCBranch(t); }
void stub_TupInvertCBranchCondCode(TUPLE* t) { TupInvertCBranchCondCode(t); }
void stub_TupReverseCBranch(TUPLE* t) { TupReverseCBranch(t); }
void stub_TupHasFallThrough(TUPLE* t) { probe_use((int)TupHasFallThrough(t)); }
void stub_TupCanonicalizeTupList(TUPLE* tl) { TupCanonicalizeTupList(tl); }
void stub_TupUncanonicalizeTupList(TUPLE* tl) { TupUncanonicalizeTupList(tl); }
void stub_TupHasStackSymRef(TUPLE* t, SYM* frame) { probe_use((int)TupHasStackSymRef(t, frame)); }
void stub_TupHasBranchLabel(TUPLE* t) { probe_use((int)TupHasBranchLabel(t)); }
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

