# hash.obj: status

`src/c2/hash.c` holds all 35 functions of c2.dll's hash.obj (0x10b5e580 to 0x10b60951, 8,892 bytes), in address order: the
value-numbering hash table (`Hsh*`) of the global optimizer and the kill vectors/lists it maintains. First draft:
every function is written from the disassembly and Ghidra C and compiles; nothing is tuned beyond that.

**35 of 35 written and compiling; 6 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/hash.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b5e580 | 1240 | diff (742 diff aligned) | HshInit |
| 10b5ea60 | 83 | MATCH | HshFreeSymsAndLeafTuples |
| 10b5eac0 | 98 | diff (73 diff aligned) | HshMarkFreeSyms |
| 10b5eb30 | 1382 | diff (1291 diff aligned) | HshBuildTable |
| 10b5f0a0 | 66 | diff (140 diff aligned) | HshCompareAssertion |
| 10b5f0f0 | 191 | diff (165 diff aligned) | HshFixDst |
| 10b5f1b0 | 27 | diff (38 diff aligned) | HshOperand |
| 10b5f1d0 | 85 | diff (47 diff aligned) | HshMakeSrcList |
| 10b5f230 | 309 | diff (227 diff aligned) | HshEnterArgList |
| 10b5f370 | 121 | diff (85 diff aligned) | HshEnterSrcList |
| 10b5f3f0 | 133 | diff (102 diff aligned) | HshUseSrcList |
| 10b5f480 | 78 | diff (78 diff aligned) | HshEnter |
| 10b5f4d0 | 527 | diff (520 diff aligned) | HshEnterAssign |
| 10b5f6e0 | 353 | diff (266 diff aligned) | HshEnterAssertion |
| 10b5f850 | 43 | diff (40 diff aligned) | HshLookUp |
| 10b5f880 | 182 | diff (69 diff aligned) | HshInsertEntry |
| 10b5f940 | 100 | diff (62 diff aligned) | HshGetLeafVal |
| 10b5f9b0 | 77 | diff (111 diff aligned) | HshGetKey |
| 10b5fa00 | 857 | diff (1016 diff aligned) | HshFindEntry |
| 10b5fd60 | 76 | MATCH | HshGetAssertionOpcode |
| 10b5fdb0 | 72 | MATCH | HshGetTrueAssertionOpcodeTable |
| 10b5fe00 | 72 | MATCH | HshGetFalseAssertionOpcodeTable |
| 10b5fe50 | 362 | diff (243 diff aligned) | HshCleanupFPKillVectors |
| 10b5ffc0 | 352 | diff (236 diff aligned) | HshCleanupPtrKillVectors |
| 10b60120 | 116 | diff (34 diff aligned) | HshCleanupTypedKillVectors |
| 10b601a0 | 107 | MATCH | HshMarkKillVectorsUpdated |
| 10b60210 | 702 | diff (779 diff aligned) | HshUpdateKillVectors |
| 10b604d0 | 226 | diff (106 diff aligned) | HshInsertKill |
| 10b605c0 | 89 | diff (128 diff aligned) | HshDependsOn |
| 10b60620 | 35 | MATCH | HshAddToKillList |
| 10b60650 | 298 | diff (220 diff aligned) | HshUpdateKillLists |
| 10b60780 | 101 | diff (196 diff aligned) | HshInjectMassiveData |
| 10b607f0 | 97 | diff (10 diff aligned) | HshBuildKillLists |
| 10b60860 | 153 | diff (77 diff aligned) | HshRemoveInductionVariables |
| 10b60900 | 82 | diff (64 diff aligned) | HshCmpLeafs |

## Notes

- hash.c defines the globals hash.obj owns (HshTable, HshSrcArray, HshTmps, ...). `HshPasBvPairs` (0x10d11794) is
  defined in interf_stubs.c, so hash.c only declares it, with a local copy of `struct ITFBVPAIR` (interf.h is not
  included by c2.h). The "local declarations" block at the top lists what to merge into opt.h/interf.h/il.h.
- `HshInjectMassiveData` takes no argument here: LTCG folded the list argument into the global (15.00 passes it).
- `HshFixDst`, `HshCompareAssertion`, `HshFindEntry`, `HshGetKey`, `HshCmpLeafs` use custom registers in c2.dll (see
  the `regs:` comments); LTCG inlines several of the tiny ones into our callers, which is most of the diffs.
- `HshBuildTable`: our build inlines HshMakeSrcList where the original calls it (wrong callee at the first call).
- The 0x2b7..0x2bc assertion implication tables (`.rdata 0x10cf6498..`) are `static const u32` arrays in hash.c.
