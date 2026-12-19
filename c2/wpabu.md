# wpabu.obj (src/c2/wpabu.c)

c2.dll's whole-program-analysis bottom-up pass (LTCG only): 34 functions, 0x10bfb030..0x10bfd8aa, 10,153 bytes.
First draft: all 34 written in original address order and compiling; **3 MATCH**. The rest are written from the
disassembly / Ghidra C and do the same thing as far as read, but are not byte-identical (sizes within a few percent
for most). Not tuned.

## Build

    python3 tools/ltcg.py c2.dll src/c2/wpabu.c src/c2/bitvect.c --all-internal

Output of the run: work/decomp/wpabu_parts/out1.txt. The other (wpautl.obj) WPA functions are not decompiled, so
they are declared in the "local declarations" block at the top of wpabu.c (to merge into c2.h / a wpa header).

## Notes

- The shared headers were not edited (many agents): every new type, global and prototype is in the block headed
  "local declarations: to merge into the shared headers" (WPACG = CGNODE's WPA view, WPASYM = SYM+0x34/0x38/0x40
  WPA bookkeeping, WPARANGEDESC, TUPLIST, globals with VAs, wpautl prototypes).
- Less sure: WpaBUProcessRanges (argument roles of WpaSetRange / WpaGetFormalParamPos from the 14.00 calls),
  WpaBUTupUsedInRestrictSafeContextOnly (switch on opcode; case bodies), WpaBottomUpExit (which summary each
  SbvOr merges), PUSHSTATE_BODY (the handler body behind an OPPUSHSTATE tuple: three pointer hops, [I]).
- WpaBottomUp / Core / Exit take unused SYMLIST*/SSR* parameters because 15.00's names say so (the 14.00 code
  reads globals).

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10bfb030 | 124 | diff (71 diff aligned 139) | @WpaBottomUp@4 |
| 10bfb0b0 | 198 | diff (121 diff aligned 87) | @WpaBottomUpCore@8 |
| 10bfb180 | 306 | diff (22 diff aligned 2) | @WpaBottomUpEnter@0 |
| 10bfb2c0 | 835 | diff (614 diff aligned 523) | @WpaBottomUpExit@4 |
| 10bfb610 | 688 | diff (602 diff aligned 440) | @WpaBottomUpProcessFunc@4 |
| 10bfb8c0 | 108 | diff (45 diff aligned 47) | @WpaBUSetUnoptimizedCaller@4 |
| 10bfb930 | 58 | MATCH | @WpaBUPropagateAlloca@4 |
| 10bfb970 | 104 | diff (53 diff aligned 71) | @WpaBUSetCallerInitsCookie@4 |
| 10bfb9e0 | 214 | diff (190 diff aligned 162) | @WpaBUMarkPagedCaller@8 |
| 10bfbac0 | 98 | diff (5 diff aligned 22) | @WpaBUMarkCallerPrecision@8 |
| 10bfbb30 | 391 | diff (348 diff aligned 333) | @WpaBottomUpLocalProcessFunc@4 |
| 10bfbcc0 | 46 | MATCH | @WpaRestoreRestrictness@0 |
| 10bfbcf0 | 296 | diff (185 diff aligned 112) | @WpaBUEnterFunc@8 |
| 10bfbe20 | 288 | diff (211 diff aligned 192) | @WpaBUEnterTupList@4 |
| 10bfbf40 | 240 | diff (216 diff aligned 147) | @WpaBUMakeAsmConserv@4 |
| 10bfc030 | 1306 | diff (1095 diff aligned 2186) | @WpaBUCollectTupUnaliasedGlobals@20 |
| 10bfc550 | 318 | diff (302 diff aligned 319) | @WpaBUProcessDefinitions@12 |
| 10bfc690 | 562 | diff (439 diff aligned 682) | @WpaBUProcessUses@16 |
| 10bfc8d0 | 383 | diff (315 diff aligned 241) | @WpaBUOpargIsRestrict@12 |
| 10bfca50 | 1082 | diff (1021 diff aligned 1031) | @WpaBUProcessRanges@12 |
| 10bfce90 | 424 | diff (401 diff aligned 352) | @WpaBUCopyRanges@12 |
| 10bfd040 | 207 | diff (202 diff aligned 226) | @WpaBUCompressRangeInfo@8 |
| 10bfd110 | 140 | diff (101 diff aligned 118) | @WpaBottomUpSetSymNoRestrict@12 |
| 10bfd1a0 | 175 | diff (100 diff aligned 127) | @WpaTupIsNoAliasIntrinsicCall@8 |
| 10bfd250 | 112 | diff (102 diff aligned 93) | @WpaTupIsWvmNoAliasIntrinsicCall@8 |
| 10bfd2c0 | 380 | diff (312 diff aligned 124) | @WpaBUCollectAlmostRestrictParams@4 |
| 10bfd440 | 246 | diff (226 diff aligned 88) | @WpaBUTryMakeFuncRestrict@8 |
| 10bfd540 | 59 | diff (57 diff aligned 16) | @WpaBUCheckVolatileMemRefBase@8 |
| 10bfd580 | 109 | diff (176 diff aligned 130) | @WpaBUSetNotRestrictAddrExprChain@12 |
| 10bfd5f0 | 265 | diff (194 diff aligned 277) | @WpaBUTupUsedInRestrictSafeContextOnly@16 |
| 10bfd700 | 83 | diff (57 diff aligned 47) | @WpaBUFindDef@4 |
| 10bfd760 | 71 | diff (69 diff aligned 50) | @WpaBUIsTempSDSU@4 |
| 10bfd7b0 | 163 | diff (125 diff aligned 140) | @WpaBUFindUse@8 |
| 10bfd860 | 74 | MATCH | @WpaBUInstrHasNoAlivePtrResults@4 |
