# globopt.obj: status

`src/c2/globopt.c` holds all 111 functions of c2.dll's globopt.obj, in address order (0x10b49300 to 0x10b562a2,
52,379 bytes): `GlobalOptimize` and the `Gopt*` global optimizer. That covers canonicalization
(GoptCanonicalize), the GOPTLIST def/use lists, value numbering (GoptRehash*), available expressions
(GoptUpdateAvail), CSE, invariant code motion, local and global copy propagation (forward, reverse and
single-use), constant folding, compare/branch folding and GoptCleanUp. lglobopt.obj's `Lgo*` functions are a
different object and are not here. Types, globals and prototypes are in the shared headers: the globopt
prototype and data blocks in `src/c2/opt.h`, SYM/BLOCK fields in il.h, and other modules' callees in c2.h.
Workflow: docs/c2/decomp.md.

`src/c2/globopt_stubs.c` is a stand-in for memallo.obj's `freelst`, with its pool argument in eax. It is not
globopt code. With it, GoptListInit/Term and every inlined `freemem` line up. Replace it when memallo.obj is
decompiled.

The module was written as six address-range parts (P1 0x10b49300, P2 0x10b4a920, P3 0x10b4d050, P4 0x10b4fa00,
P5 0x10b52320, P6 0x10b53f60) and merged. Each part's local macros and `__forceinline` copies of inlined helpers
stay just before the functions that use them (the `/* ==== part N ==== */` markers).

**111 of 111 written and compiling; 33 MATCH (2,854 bytes)** in the linked score below (first pass 29 MATCH,
2,371 bytes; round 2 of tuning on 2026-12-13 added GoptCheckLoop, GoptEquivClassIsLive, GoptSymFree and
GoptSingleUseCopyPropOptimizeExprOk).

## How it was checked

```sh
python3 tools/c2score.py --modules globopt,globopt_stubs,tuple,bitvect,misc,globlopt,interf -v
```

This is a subset, because the full `c2score.py` did not link at the time; see "Build state of the other modules"
below. To build the module on its own: `python3 tools/ltcg.py c2.dll src/c2/globopt.c src/c2/globopt_stubs.c
src/c2/tuple.c src/c2/bitvect.c src/c2/misc.c --all-internal`. That build gets no help from probe_globopt.c, so it
scores one or two fewer.

Linking globopt also moved globlopt.obj from 16 to 17 MATCH (1,249 to 1,332 bytes). The SymSetSyDef stand-in
gave tuple.obj one more MATCH (67 to 68).

## Stand-ins (not original code)

- **`src/c2/globopt_stubs.c`** holds three stand-ins for other modules' functions. Each copies the original's
  body shape, so LTCG gives it c2's register convention:
  - memallo's `freelst` (pool in eax).
  - sym.obj's `SymSetSyDef` (s in esi, def in edi). It MATCHes on its own, and it took
    GoptLocalReverseCopyPropagation from diff 40 to 1.
  - sym.obj's `SymFree` (s in eax). With it, GoptSymFree's tail jump passes s in eax, and GoptSymFree MATCHes.

  Replace them when memallo.obj and sym.obj are decompiled. A TyCompatible stand-in (type.obj) was tried and
  dropped: LTCG inlined it, and GoptLocalReverseCopyPropagation went to diff 240.
- **`src/c2/probe_globopt.c`** has two stand-in callers:
  - `probe_globopt_equiv` calls GoptEquivClassIsLive with the globals GoptLoopLiveIn/GoptLoopDeadIn, as its one c2
    caller does. LTCG folds them into the callee, and it MATCHes.
  - `probe_globopt_internal_only` names, in dead code, 65 of the 72 functions that c2 calls only from inside
    globopt.obj. tools/ltcg.py then generates no forwarder caller for them, so only the real callers in globopt.c
    choose their conventions, as in c2.
    - This helped GoptInvariantCodeMotion (diff 806 to 541), GlobalOptimize, GoptConstantFold and the loop
      functions.
    - Seven functions are left out of the list because they got worse with it: GoptAddUniqueDef (LTCG inlined it
      away), GoptSingleUseCpropUse/Def, GoptConvertConstant, GoptSummarizeExpression, GoptCanonMbAssign and
      GoptFindCopyValue.

## Source shapes that matched (round 2)

- **GoptCheckLoop:** the branch test written as one positive condition on `t->u.h.opcode`:
  `op <= OP_FIRSTWVM || op >= OP_LASTWVM || op == 0x381 ...`, then set the flag and return. The negated range form
  `op > OP_FIRSTWVM && op < OP_LASTWVM` folds into `lea`/`cmp`, which the original doesn't have.
- **GoptSingleUseCopyPropOptimizeExprOk:** `if (IS_SYMREF(l) && sym->def) ... else if (IS_SYMREF(l) && sym != s)`.
  The original keeps the symref test's result in eax and re-tests it.
- **GoptWvmCanCopyProp:** `return (u8)!WvmSymRequiresIndir(...)` gives `test al, al; sete al`. Without the cast,
  the code is `neg; sbb; add`. What is left (1 byte) is WvmSymRequiresIndir's eax convention; lowerw.c is not in
  this score's module set.

## What blocks matches

1. **Callees in modules not yet decompiled** (Gdf*, Hsh*, Fg*, Lg*, Ssa*, Lur*, Pogo*, Itf*, Wvm*, Msc*, `_FMcompare`
   and others) have custom register conventions in c2. In our link they are plain `__fastcall`, so the argument
   setup around every such call differs. This holds back GlobalOptimize, GoptInitFunc/TermFunc,
   GoptRebuildFlowGraph, GoptConstantReturnBlk, GoptUpdateAvail and the Wvm checks.
2. **Inlined tuple constructors.** c2 inlines TupMakeTmpReg (SymMakeTmpReg + TupAlloc), TupMakeIntConst, TupAlloc's
   free-list pop and TupSetInstrBlock at many sites, differently per site. GoptCanonicalize (7,143 bytes),
   GoptSingleUseCopyProp (5,580; ours is about 190 instructions short) and the GoptRehash* family suffer most. A
   forceinline TupMakeTmpReg made GoptCanonicalize worse, so its call sites keep the calls.
3. **8-byte stack alignment** (`push ecx` slot, `and esp,-8`). The original has it in GoptListPush,
   GoptCheckTooCheapCse, GoptTrackInitializerReferenced, GoptDeleteTuples, GoptCanonicalize,
   GoptRewriteDeadPopState and GoptRemoveAssumes. Ours has it instead where 64-bit locals spill: GoptRangeCmpFold,
   GoptCompareSpecialCase, GoptConstantFoldCompareBlk, the strlen/wcslen folds and GoptFoldRotate.
4. **Register choice and scheduling** in near-misses: GoptListFree (1 byte), GoptAddUniqueDef/Use (store order),
   GoptCheckLoop (WVM range compare folded into lea/cmp), GoptIsSymAvail, GoptGenSym, GoptSymFree,
   GoptIsRedundantStore, GoptFindPrevTupNoArgPopState, GoptLocalReverseCopyPropagation and
   GoptOptimizeExpressionRange.
5. **Tail call kept as a call.** GoptFindTreeTop's self-tail-call is a `jmp` in the original; our compiler makes it
   a loop.
6. **Where TupFindUseSym gets its sym.** At every TupFindUseSym call (GoptFindTreeTop, GoptCoveredBySideEffect,
   GoptFindPrevTupNoArgPopState, GoptGetCondCode), the original first loads the sym into eax and then moves it to
   ecx (`mov eax, ecx` / `mov ecx, eax`). No source shape reproduced this.
7. **Alignment that depends on getmem.** GoptListAlloc MATCHes in a one-module build. In the linked score it gets
   a `push ecx` pad, because probe_tuple.c's getmem stand-in (8-byte-aligned frame) makes LTCG keep its callers
   aligned. The original GoptListPush has the pad and GoptListAlloc does not; ours is the other way round.
8. **Scheduling.** GoptIsSymAvail, GoptGenSym and GoptIsRedundantStore load s->key (and GoptAvail) before the
   `jne` in the original, after it in ours. Four source shapes did not move it. GoptListFree's 1 byte is the same
   kind of difference, and so is GoptOptimizeExpressionRange's reload of `line`.

## Unchecked guesses

- Parameter order of GoptRemoveRedundantCmp `(cmp, use, leaf, b, f, taken)` and of
  GoptReferencedInFlow `(from, to, leaf)`.
- GoptDetermineCondition's first argument is always GoptAvail.
- GoptCompareSpecialCase's unused 5th parameter.
- The jump tables in GoptSingleUseCopyProp (0x10b4f6a3, 0x10b4f6bf) and GoptFindCopyInitValue's default.
- The INITREC/GOPTINIT initializer-record field meanings.
- GoptCheckLoop takes `(FUNC*, LOOP*)` in 14.00, the loop in edx; 15.00's name says `(LOOP*, FUNC*)`.

## Build state of the other modules (2026-12-13, not globopt's)

The full `c2score.py` did not link at the time, for reasons outside globopt:
- ptinl.c does not compile.
- interf_stubs.c and misc.c both define `MscCorManagedMemAccessIntrin` (LNK1179 duplicate COMDAT).
- Even without those two, the link of all modules fails with rc 1 and no message, with or without globopt.

## Per function (linked subset score above)

| VA | function | bytes | status | ours bytes | insns orig / ours |
|---|---|---|---|---|---|
| 10b49300 | GlobalOptimize | 2477 | diff 1332, aligned 1165 | 2613 | 645 / 673 |
| 10b49cb0 | GoptInitFunc | 245 | diff 57, aligned 10 | 245 | 46 / 46 |
| 10b49db0 | GoptCheckLoop | 136 | MATCH | | |
| 10b49e40 | GoptDeleteTuples | 280 | diff 204, aligned 181 | 272 | 107 / 109 |
| 10b49f60 | GoptDeleteFlowArc | 315 | diff 286, aligned 317 | 328 | 108 / 109 |
| 10b4a0a0 | GoptRebuildFlowGraph | 313 | diff 198, aligned 117 | 304 | 92 / 90 |
| 10b4a1e0 | GoptTermFunc | 277 | diff 79, aligned 8 | 277 | 52 / 52 |
| 10b4a300 | GoptRebuildHashTable | 216 | diff 194, aligned 135 | 228 | 71 / 76 |
| 10b4a3e0 | GoptListAlloc | 50 | diff 25, aligned 4 | 51 | 15 / 17 |
| 10b4a420 | GoptListInit | 58 | MATCH | | |
| 10b4a460 | GoptListTerm | 63 | MATCH | | |
| 10b4a4a0 | GoptListPush | 45 | diff 28, aligned 12 | 45 | 13 / 13 |
| 10b4a4d0 | GoptListPop | 33 | MATCH | | |
| 10b4a500 | GoptListRemove | 34 | MATCH | | |
| 10b4a530 | GoptListFree | 46 | diff 1, aligned 2 | 46 | 17 / 17 |
| 10b4a560 | GoptAddUniqueDef | 71 | diff 4, aligned 4 | 71 | 26 / 26 |
| 10b4a5b0 | GoptRemoveDef | 49 | MATCH | | |
| 10b4a5f0 | GoptAddUniqueUse | 71 | diff 4, aligned 4 | 71 | 26 / 26 |
| 10b4a640 | GoptGetUse | 40 | MATCH | | |
| 10b4a670 | GoptRemoveUse | 49 | MATCH | | |
| 10b4a6b0 | GoptIsOnList | 21 | MATCH | | |
| 10b4a6d0 | GoptCheckTooCheapCse | 368 | diff 319, aligned 24 | 368 | 114 / 115 |
| 10b4a840 | GoptCheckTooCheapCseTree | 59 | MATCH | | |
| 10b4a880 | GoptTrackInitializerReferenced | 147 | diff 52, aligned 41 | 150 | 54 / 57 |
| 10b4a920 | GoptCanonicalize | 7143 | diff 6265, aligned 5334 | 6480 | 2144 / 1892 |
| 10b4c510 | GoptRewriteDeadPopState | 138 | diff 131, aligned 69 | 128 | 57 / 55 |
| 10b4c5a0 | GoptFindPrevTupNoArgPopState | 78 | diff 3, aligned 9 | 78 | 28 / 28 |
| 10b4c5f0 | GoptCanonMbAssign | 384 | diff 347, aligned 50 | 387 | 120 / 119 |
| 10b4c770 | GoptFoldRotate | 597 | diff 600, aligned 380 | 628 | 207 / 216 |
| 10b4c9d0 | GoptFoldConstantStrlen | 316 | diff 276, aligned 116 | 332 | 113 / 119 |
| 10b4cb10 | GoptFoldConstantWcslen | 328 | diff 292, aligned 120 | 348 | 115 / 122 |
| 10b4cc60 | GoptCheckAssumeNoevalExpr | 14 | MATCH | | |
| 10b4cc70 | GoptCheckAssumeExpr | 87 | MATCH | | |
| 10b4ccd0 | GoptRemoveAssumes | 379 | diff 342, aligned 180 | 368 | 127 / 123 |
| 10b4ce50 | GoptInstrDominates | 164 | MATCH | | |
| 10b4cf00 | GoptQuickInstrDominates | 106 | MATCH | | |
| 10b4cf70 | GoptQuickInstrPostDominates | 87 | MATCH | | |
| 10b4cfd0 | GoptReferencedInFlow | 115 | diff 88, aligned 90 | 121 | 53 / 56 |
| 10b4d050 | GoptReverseCopyProp | 1153 | diff 956, aligned 779 | 1072 | 352 / 326 |
| 10b4d4e0 | GoptUpdateDataFlow | 637 | diff 323, aligned 227 | 637 | 204 / 208 |
| 10b4d760 | GoptCalcLoopAltered | 48 | MATCH | | |
| 10b4d790 | GoptSortRegionConstants | 435 | diff 304, aligned 111 | 416 | 140 / 140 |
| 10b4d950 | GoptCalcLoopLiveOut | 72 | MATCH | | |
| 10b4d9a0 | GoptSingleUseCpropUse | 532 | diff 326, aligned 163 | 532 | 168 / 167 |
| 10b4dbc0 | GoptSingleUseCpropDef | 264 | diff 165, aligned 111 | 264 | 100 / 101 |
| 10b4dcd0 | GoptSingleUseCpropAliasRefIndex | 119 | MATCH | | |
| 10b4dd50 | GoptSummarizeExpression | 619 | diff 565, aligned 329 | 592 | 215 / 221 |
| 10b4dfc0 | GoptFindTreeTop | 69 | diff 62, aligned 30 | 72 | 29 / 31 |
| 10b4e010 | GoptCoveredBySideEffect | 155 | diff 39, aligned 16 | 155 | 60 / 61 |
| 10b4e0b0 | GoptSingleUseCopyPropOptimizeExprOk | 82 | MATCH | | |
| 10b4e110 | GoptSingleUseCopyProp | 5580 | diff 4659, aligned 6599 | 4880 | 1778 / 1561 |
| 10b4f6e0 | GoptSingleUseCopyPropLegal | 799 | diff 753, aligned 562 | 799 | 269 / 287 |
| 10b4fa00 | GoptSetInstrBlock | 11 | MATCH | | |
| 10b4fa10 | GoptSetTempvarCANT_MAKE_SDSU | 72 | MATCH | | |
| 10b4fa60 | GoptCCKilledInRange | 48 | MATCH | | |
| 10b4fa90 | GoptSideEffectsInRange | 30 | MATCH | | |
| 10b4fab0 | GoptRebuildSdsu | 155 | diff 112, aligned 87 | 144 | 52 / 48 |
| 10b4fb50 | GoptLocalReverseCopyPropagation | 224 | diff 1, aligned 4 | 224 | 78 / 78 |
| 10b4fc30 | GoptLocalForwardCopyPropagation | 312 | diff 326, aligned 204 | 348 | 100 / 110 |
| 10b4fd70 | GoptLocalCopyPropagation | 290 | diff 343, aligned 123 | 349 | 100 / 125 |
| 10b4fea0 | GoptOptimizeBlock | 270 | diff 196, aligned 123 | 273 | 87 / 93 |
| 10b4ffb0 | GoptOptimizeInstr | 342 | diff 250, aligned 141 | 348 | 117 / 118 |
| 10b50110 | GoptOptimizeExpressionRange | 147 | diff 35, aligned 39 | 147 | 57 / 58 |
| 10b501b0 | GoptOptimizeLoop | 324 | diff 251, aligned 215 | 320 | 106 / 118 |
| 10b50300 | GoptCountLoopAvailOut | 81 | MATCH | | |
| 10b50360 | GoptOptimizeLoopHelper | 347 | diff 227, aligned 142 | 360 | 101 / 109 |
| 10b504c0 | GoptCodeMotionBlock | 355 | diff 168, aligned 107 | 357 | 121 / 119 |
| 10b50630 | GoptRehashMemRefs | 712 | diff 616, aligned 487 | 656 | 242 / 218 |
| 10b50900 | GoptRehashLexicalHelper | 974 | diff 923, aligned 1168 | 994 | 326 / 328 |
| 10b50cd0 | GoptRehashDst | 654 | diff 577, aligned 557 | 688 | 212 / 222 |
| 10b50f60 | GoptRehashExpr | 350 | diff 337, aligned 274 | 398 | 107 / 117 |
| 10b510c0 | GoptRehashValue | 730 | diff 711, aligned 595 | 786 | 232 / 251 |
| 10b513a0 | GoptIsRedundantStore | 92 | diff 5, aligned 4 | 92 | 36 / 36 |
| 10b51400 | GoptDetermineCondition | 480 | diff 373, aligned 212 | 496 | 183 / 182 |
| 10b515e0 | GoptCommonSubExpression | 447 | diff 399, aligned 110 | 432 | 160 / 168 |
| 10b517a0 | GoptRemoveRedundantCmp | 336 | diff 380, aligned 244 | 483 | 124 / 179 |
| 10b518f0 | GoptCantCse | 32 | MATCH | | |
| 10b51910 | GoptLimitCsesFromLoop | 248 | diff 115, aligned 22 | 240 | 76 / 75 |
| 10b51a10 | GoptInvariantCodeMotionOk | 66 | MATCH | | |
| 10b51a60 | GoptInvariantCodeMotion | 930 | diff 541, aligned 116 | 939 | 309 / 312 |
| 10b51e10 | GoptCopyPropagation | 1048 | diff 888, aligned 480 | 1094 | 322 / 333 |
| 10b52230 | GoptEquivable | 136 | MATCH | | |
| 10b522c0 | GoptChangeSDSUtoSDMU | 85 | diff 79, aligned 63 | 91 | 29 / 36 |
| 10b52320 | GoptFindCopyInitValue | 952 | diff 828, aligned 609 | 912 | 313 / 305 |
| 10b526e0 | GoptFindCopyValue | 1958 | diff 1585, aligned 817 | 1952 | 573 / 593 |
| 10b52e90 | GoptWvmCanCopyPropInto | 138 | diff 96, aligned 48 | 112 | 44 / 39 |
| 10b52f20 | GoptWvmCanCopyProp | 64 | diff 1, aligned 3 | 64 | 25 / 25 |
| 10b52f60 | GoptWvmCanCopyPropValue | 204 | diff 183, aligned 87 | 192 | 80 / 73 |
| 10b53030 | GoptSimpleConstantFoldBlock | 54 | diff 47, aligned 37 | 62 | 22 / 26 |
| 10b53070 | GoptRehashLexicalBlock | 47 | diff 55, aligned 24 | 56 | 24 / 29 |
| 10b530a0 | GoptSimpleConstantFoldFunc | 92 | diff 93, aligned 91 | 111 | 38 / 45 |
| 10b53100 | GoptConvertConstant | 246 | diff 199, aligned 120 | 246 | 84 / 86 |
| 10b53200 | GoptGetCondCode | 34 | diff 8, aligned 10 | 34 | 15 / 15 |
| 10b53230 | GoptRemove | 90 | diff 69, aligned 50 | 80 | 38 / 37 |
| 10b53290 | GoptConstantFold | 1612 | diff 1447, aligned 1943 | 1647 | 531 / 547 |
| 10b538e0 | GoptIntCmpEval | 596 | MATCH | | |
| 10b53b40 | GoptRangeCmpFold | 1052 | diff 954, aligned 533 | 1068 | 312 / 308 |
| 10b53f60 | GoptUpdateAvail | 1247 | diff 773, aligned 341 | 1255 | 389 / 388 |
| 10b54440 | GoptIsSymAvail | 29 | diff 5, aligned 4 | 29 | 11 / 11 |
| 10b54460 | GoptGenSym | 51 | diff 4, aligned 16 | 51 | 14 / 14 |
| 10b544a0 | GoptKillExpr | 98 | MATCH | | |
| 10b54510 | GoptKillAssigns | 82 | MATCH | | |
| 10b54570 | GoptCleanUp | 2572 | diff 2335, aligned 807 | 2544 | 786 / 769 |
| 10b54f80 | GoptEquivClassIsLive | 247 | MATCH | | |
| 10b55080 | GoptCompareSpecialCase | 992 | diff 907, aligned 955 | 880 | 340 / 319 |
| 10b55460 | GoptConstantFoldCompareBlk | 1725 | diff 1616, aligned 1312 | 1749 | 501 / 506 |
| 10b55b20 | GoptRedirectConstantCompareJump | 1214 | diff 1044, aligned 680 | 1264 | 370 / 373 |
| 10b55fe0 | GoptFindNextCompareInstr | 367 | diff 345, aligned 133 | 367 | 115 / 120 |
| 10b56150 | GoptConstantReturnBlk | 291 | diff 31, aligned 33 | 291 | 91 / 91 |
| 10b56280 | GoptMarkNodesDontUse4CSE | 16 | MATCH | | |
| 10b56290 | GoptSymFree | 18 | MATCH | | |
