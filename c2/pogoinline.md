# pogoinline.obj (c2.dll 14.00, profile-guided inlining)

First draft: all 32 functions written and compiling; 1 MATCH (PogoInlineBusyTest). Source: src/c2/pogoinline.c.

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/pogoinline.c src/c2/bitvect.c --all-internal

| function | VA | size | status |
|---|---|---|---|
| PogoInlineDecisions | 10ca7fc0 | 207 | diff (aligned 139) |
| PogoInlineDecisionsFunc | 10ca8090 | 1846 | diff (aligned 1753) |
| PogoInlineProcessCallSite | 10ca87d0 | 331 | diff (aligned 230) |
| PogoInlineBenefit | 10ca8920 | 1010 | diff (aligned 724) |
| PogoInlineFoldableNum | 10ca8d20 | 44 | diff (aligned 36) |
| PogoInlineBusyTest | 10ca8d50 | 40 | MATCH |
| PogoInlineFindPartialInlinee | 10ca8d80 | 443 | diff (aligned 285) |
| PogoInlineMarkPtInlBlocks | 10ca8f40 | 339 | diff (aligned 236) |
| PogoInlineRmdrPathTooShort | 10ca90a0 | 231 | diff (aligned 218) |
| PogoInlineThwartedPath | 10ca9190 | 697 | diff (aligned 614) |
| PogoInlineFindRmdrEntries | 10ca9450 | 742 | diff (aligned 1072) |
| PogoInlinePruneRmdr | 10ca9740 | 383 | diff (aligned 319) |
| PogoInlinePruneArcsFromShape | 10ca98c0 | 174 | diff (aligned 168) |
| PogoInlineMarkPtInlSuccs | 10ca9970 | 37 | diff (aligned 33) |
| PogoInlineSplitDataSet | 10ca99a0 | 698 | diff (aligned 536) |
| PogoInlineSplitCountsBlock | 10ca9c60 | 1269 | diff (aligned 1332) |
| PogoInlineMarkDirectSubstParams | 10caa160 | 537 | diff (aligned 385) |
| PogoInlineMarkSubstParamsBlock | 10caa380 | 837 | diff (aligned 880) |
| PogoInlineGetSymParamNumber | 10caa6d0 | 60 | diff (aligned 50) |
| PogoInlineTryDirectSubstParams | 10caa710 | 569 | diff (aligned 650) |
| PogoInlineMarkDataAddrParam | 10caa950 | 141 | diff (aligned 70) |
| PogoInlineSetParamMapping | 10caa9e0 | 193 | diff (aligned 99) |
| PogoInlinePruneCallSites | 10caaab0 | 446 | diff (aligned 390) |
| PogoInlineCombineRmdrDS | 10caac70 | 250 | diff (aligned 136) |
| PogoInlineUndoPartialInlinee | 10caad70 | 138 | diff (aligned 39) |
| PogoInlineUndoPartialInlineDS | 10caae00 | 50 | diff (aligned 24) |
| PogoInlineReadPartialInlinee | 10caae40 | 63 | diff (aligned 70) |
| PogoInlineDecodeAllEntries | 10caae80 | 300 | diff (aligned 258) |
| PogoInlineDecodeInlineeShape | 10caafb0 | 357 | diff (aligned 467) |
| PogoInlineEntryBlockFromBranchNum | 10cab120 | 423 | diff (aligned 381) |
| PogoInlineAddEntryBlock | 10cab2d0 | 154 | diff (aligned 154) |
| PogoInlinePruneBadPICallSites | 10cab370 | 523 | diff (aligned 415) |

Notes and blockers:

- Written from the Ghidra output plus the disassembly where Ghidra lost register arguments. Parameter roles of
  PogoInlineProcessCallSite and PogoInlineBenefit follow the disassembly, not the 15.00 prototypes (the 14.00 versions pass the
  callee symbol and the flags in registers); PogoInlineSplitDataSet has an unused BLOCKLIST argument. These differ from the
  prototypes pogoprepass.c / pogo.c declare for the callers; reconcile when merging.
- Guesses: the parameter index passed to PogoInlineSetParamMapping from TryDirectSubstParams; the first argument of
  ValidateInlineeSwitches (declared (CGNODE*, MODULE*) locally; inline.c declares (MODULE*, SSR_FUNC*)); the total-count fallback in
  DecodeAllEntries (the original reads a stack slot there).
- PogoInlineSplitCountsBlock asserts count == 0 (ICE line 0x64f) and its divisions fold to 0 in the original; written as in the
  disassembly.
- Local layouts (PGINFO, PGDS, CGSITE, CGEDGE, BENEFITNODE, BLOCKLIST) are copies of pogoprepass.c's with this module's field
  names; merge into the shared headers together with pogoprepass.c's.
- Double constants read from c2.dll: 11.0 (budget scale), 10.0/1.0 (log), 2.5 (pow), 6e6, 1275, 3.5, 100.
