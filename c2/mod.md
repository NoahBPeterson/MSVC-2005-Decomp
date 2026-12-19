# mod.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/mod.c: all 59 functions of mod.obj written and compiling; 3 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/mod.c src/c2/bitvect.c --all-internal

Types, field overlays (AT8/AT16/AT32/ATP raw offsets), globals and prototypes the shared headers lack are in the
"local declarations" block at the top of mod.c, each marked with the header it belongs in. No shared header was edited.

Notes: custom register conventions were read from the disassembly and are in the per-function comments; the C
prototypes follow c2sigs (ModGetILMap, ModAddSsrInNameSymtab, symlooklocal and CiGetFormalDescrSym take their
arguments in a different register order in 14.00 than the C++ names suggest). Guesses: the second pushed argument of
LtcgMapILSection, the argument of ModPatchSegmentName inside ModReplaceL2Ssr (nw), warning 0x2e6/0x2e7/0x2e8
argument lists, ModEnumerateExternalFilenames units (wchars).

| VA | bytes | status | function |
|---|---|---|---|
| 10ba5470 | 160 | diff (aligned 239) | ModRepointILPtrs |
| 10ba5510 | 211 | diff (aligned 164) | ModGetILMap |
| 10ba55f0 | 246 | diff (aligned 84) | ModNew |
| 10ba56f0 | 56 | MATCH | ModSaveLtcgModule |
| 10ba5730 | 875 | diff (aligned 1139) | ModSetModuleFlags |
| 10ba5aa0 | 137 | diff (aligned 298) | ModPutSsr |
| 10ba5b30 | 76 | diff (aligned 91) | ModNewMap |
| 10ba5b80 | 144 | diff (aligned 189) | ModPutL2Ssr |
| 10ba5c10 | 992 | diff (aligned 1110) | ModFormatSsrTypeInfo |
| 10ba5ff0 | 1594 | diff (aligned 452) | ModFindL2Ssr |
| 10ba6630 | 177 | diff (aligned 158) | ModDontMergeSymbol |
| 10ba66f0 | 386 | diff (aligned 456) | ModSymbolsNotCompatible |
| 10ba6880 | 55 | diff (aligned 23) | ModKeepNewRef |
| 10ba68c0 | 121 | diff (aligned 49) | ModKeepNewDef |
| 10ba6940 | 170 | diff (aligned 71) | ModFindL2GlobDefSymByName |
| 10ba69f0 | 488 | diff (aligned 484) | ModReplaceL2Ssr |
| 10ba6be0 | 331 | diff (aligned 148) | ModRevertReplacedSymbol |
| 10ba6d30 | 155 | diff (aligned 85) | ModGetReplacedSymbol |
| 10ba6dd0 | 80 | diff (aligned 77) | ModDeleteSsrInNameSymtab |
| 10ba6e20 | 95 | diff (aligned 67) | ModAddSsrInNameSymtab |
| 10ba6e80 | 134 | diff (aligned 84) | ModResetReplacedSymtab |
| 10ba6f10 | 115 | diff (aligned 56) | ModDeleteSsrInL2Symtab |
| 10ba6f90 | 240 | diff (aligned 18) | ModMergeL2Ssr |
| 10ba7080 | 136 | diff (aligned 20) | ModSymLook |
| 10ba7110 | 75 | diff (aligned 41) | ModGetL2KeyFromL1Key |
| 10ba7160 | 74 | diff (aligned 38) | ModGetL1KeyFromL2Key |
| 10ba71b0 | 37 | diff (aligned 4) | ModL2SymLook |
| 10ba71e0 | 80 | diff (aligned 2) | ModWalkL2SymsWithContext |
| 10ba7230 | 85 | diff (aligned 44) | ModRemoveFromToBeEmitted |
| 10ba7290 | 62 | diff (aligned 34) | ModHashFileName |
| 10ba72d0 | 61 | MATCH | ModHashName |
| 10ba7310 | 89 | diff (aligned 138) | ModGetPchData |
| 10ba7370 | 183 | diff (aligned 70) | ModPchMatches |
| 10ba7430 | 284 | diff (aligned 110) | ModPchAdjustPath |
| 10ba7550 | 84 | diff (aligned 57) | ModMapPch |
| 10ba75b0 | 476 | diff (aligned 335) | ModOpenPch |
| 10ba7790 | 325 | diff (aligned 294) | ModCheckPchTimestamp |
| 10ba78e0 | 475 | diff (aligned 470) | ModEnumerateExternalFilenames |
| 10ba7ac0 | 291 | diff (aligned 237) | ModReleasePchs |
| 10ba7bf0 | 339 | diff (aligned 562) | ModTransitiveReferenceClosure |
| 10ba7d50 | 247 | diff (aligned 233) | ModCheckReplacedSymtabReferences |
| 10ba7e50 | 304 | diff (aligned 212) | ModMarkExtEntryReferenced |
| 10ba7f80 | 354 | diff (aligned 170) | ModUpdateSsrFromCall |
| 10ba80f0 | 232 | diff (aligned 117) | ModMarkSubsidiariesAsReferenced |
| 10ba81e0 | 309 | diff (aligned 94) | ModMarkSymAsReferenced |
| 10ba8320 | 140 | diff (aligned 65) | ModMarkWeakEntryReferenced |
| 10ba83b0 | 370 | diff (aligned 268) | ModMarkSymKeyListAsReferenced |
| 10ba8530 | 70 | diff (aligned 27) | ModRemoveFromEeList |
| 10ba8580 | 170 | diff (aligned 134) | ModResetSsrList |
| 10ba8630 | 89 | diff (aligned 67) | ModAddToSsrList |
| 10ba8690 | 52 | MATCH | ModRemoveFromSsrList |
| 10ba86d0 | 307 | diff (aligned 309) | ModForeachSsr |
| 10ba8810 | 105 | diff (aligned 34) | ModPatchSegmentName |
| 10ba8880 | 62 | diff (aligned 37) | ModAddNotReadyList |
| 10ba88c0 | 82 | diff (aligned 136) | ModProcessNotReadyList |
| 10ba8920 | 81 | diff (aligned 7) | ModAddCorSig |
| 10ba8980 | 183 | diff (aligned 44) | ModAddCorSigToMod |
| 10ba8a40 | 128 | diff (aligned 89) | ModGetCorSig |
| 10ba8ac0 | 67 | diff (aligned 30) | ModGetCorSigInTable |
