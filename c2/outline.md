# outline.obj: status

`src/c2/outline.c` holds all 20 functions of c2.dll's outline.obj (0x10bb7bf0 to 0x10bb9ed0, 8,789 bytes), in address
order: the outliner that splits OPBLKSTART/OPBLKEND blocks out of a function into a new function (used for /openmp-style and
EH regions). First draft: every function is written from the disassembly and Ghidra C and compiles; nothing is tuned.

**20 of 20 written and compiling; 1 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/outline.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10bb7bf0 | 520 | diff (296 aligned) | OtlPrepareOutlinePass |
| 10bb7e00 | 64 | diff | OtlFillBlkNestLookup |
| 10bb7e40 | 234 | diff (104 aligned) | OtlEnqueueOutlinedFuncs |
| 10bb7f30 | 820 | diff (1116 aligned) | OtlMakeOutlineEntry |
| 10bb8270 | 667 | diff (607 aligned; calls OtlInsertProperArgumentCasts where the original calls OtlMakeVolatile, likely tail merge) | OtlMakeOutlineFunction |
| 10bb8510 | 191 | diff (192 aligned) | OtlSplitDebugInfo |
| 10bb85d0 | 296 | diff (255 aligned) | OtlFinalizeFuncSplit |
| 10bb8700 | 337 | diff (192 aligned) | OtlCreateMetadataForOutlinee |
| 10bb8860 | 98 | diff (119 aligned) | OtlInsertProperArgumentCasts |
| 10bb88d0 | 1200 | diff (1109 aligned) | OtlScanTuplist |
| 10bb8d80 | 317 | diff (228 aligned) | OtlScanFuncLeaves |
| 10bb8ec0 | 1073 | diff (888 aligned) | OtlSplitSymbolTable |
| 10bb9300 | 92 | diff (21 aligned) | OtlSplitSymtabCallbackNew |
| 10bb9360 | 37 | MATCH | OtlSplitSymtabCallbackOld |
| 10bb9390 | 1899 | diff (1525 aligned; 620 vs 481 insns) | OtlSplitSharedSymbol |
| 10bb9b00 | 341 | diff (245 aligned) | OtlCopyUnsharedSymbol |
| 10bb9c60 | 367 | diff (378 aligned) | OtlSplitSymtabCallbackRewrite |
| 10bb9dd0 | 110 | diff (41 aligned) | OtlRetrieveOutlinedProc |
| 10bb9e40 | 38 | diff (32 aligned) | OtlReallocLocals |
| 10bb9e70 | 91 | diff (38 aligned) | OtlMakeVolatile |

## Notes

- Fields of FUNC, SSR_FUNC, SYM and TUPLE that no shared header names are reached through `B/W/D/P(p, off)` offset macros;
  the local-declarations block names the new ones (OUTLINEREC at SSR_FUNC+0xc0, BLKNEST, SYMWALKDATA, SYM scope/mark bytes at
  SYM+0x34..0x3c) for merging into il.h / il_sym.h.
- OtlFillBlkNestLookup is `static` (recursive, address 10bb7e00); the tool did not list it separately.
- OtlSplitSymtabCallbackOld and OtlReallocLocals have no Ghidra function; written from `tools/disasm.py`.
- Uncertain: the argument list of the TupMakeUnary call in OtlSplitSharedSymbol (Ghidra lost its arguments), the
  `__allshl` size tests in OtlScanFuncLeaves/OtlSplitSharedSymbol, the SYM scope byte semantics, the meaning of the
  first/last SymWalkTuples tail pointer in OtlSplitSymbolTable.
- OtlMakeOutlineEntry takes its arguments on the stack (ret 8), unlike Ghidra's fastcall reading.
