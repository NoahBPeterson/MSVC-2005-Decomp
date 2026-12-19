# encode.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/encode.c src/c2/bitvect.c --all-internal`

All 14 functions are written and compile; 0 MATCH. Every function is a diff (aligned diffs below).
Uncertain areas are noted. Raw FUNC/SSR/MODULE offsets go through the local `AT()` macro, to be named in the shared headers later.

| function | VA | status |
|---|---|---|
| EncPutEntryInitOnGlobalEmitList | 10b23410 | diff (124) |
| EncEmitGlobalInitializers | 10b234d0 | diff (201) |
| EncInit | 10b235a0 | diff (109) |
| EncEmitFunc | 10b23700 | diff (~600); the stack-level branch structure (MdmSetStackLevels/ClearStackLevels), the call to MdPrepAdjustBranchLength, and the ehprolog flag logic are approximate |
| EncProcessSymbols | 10b23a50 | diff (1097); inlined callee-marking helper is a static `EncMarkCallees` (unbound); symbol-kind switch approximate |
| EncAllocInitSymbols | 10b23ea0 | diff (248) |
| EncEmitSymbols | 10b24040 | diff (10) |
| Encode | 10b24080 | diff (805) |
| AlignmentWins | 10b243f0 | diff (116) |
| EncSetOffsets | 10b24480 | diff (1940); the tail (FPO frame data, pool 5 reset) and the label alignment branch are approximate; nop insertion via TupMakeInstr(0xa9) is a guess |
| EncMainstreamAsm | 10b24b40 | diff (438) |
| EncCondCodes | 10b24d70 | diff (194) |
| EncLengthenBranches | 10b24ee0 | diff (528) |
| EncExpandLateIntrins | 10b25140 | diff (33) |

Local declarations (callee prototypes, hook pointers, globals) are at the top of encode.c for merging into the shared headers.
