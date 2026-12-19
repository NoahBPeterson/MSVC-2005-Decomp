# stmt.obj: status

`src/c1/stmt.cpp` holds all 16 functions of c1.dll's stmt.obj (0x10a31ba0 to 0x10a32940): statement actions that use the label stacks: return, do, switch/case, __try/__except/__finally/__leave.

**16 of 16 written and compiling; 1 of 16 rows MATCH.** First draft: written from Ghidra's C and the disassembly, field
names are ours; nothing is tuned. The class/struct/global/prototype declarations the module needs are in the "local
declarations" block at the top of the .cpp (to merge into c1.h; the shared headers were not touched).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/stmt.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1stmt
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a31ba0 | 53 | MATCH | ?CheckForTakingAddressOfLocalVariable@@YIXPAUs_tree@@@Z |
| 10a31be0 | 470 | diff (448 of 470 bytes) | ?ReturnStmt@@YIXPAUs_tree@@H@Z |
| 10a31dc0 | 47 | diff (47 of 47 bytes) | ?push_labs@@YIXPAPAUs_stack@@W4NA_TYPE@@@Z |
| 10a31df0 | 151 | diff (158 of 151 bytes) | ?do_stmt@@YIXXZ |
| 10a31e90 | 780 | diff (780 of 780 bytes) | ?switch_stmt@@YIXPAUs_tree@@@Z |
| 10a321a0 | 254 | diff (240 of 254 bytes) | ?end_switch@@YIXXZ |
| 10a322a0 | 105 | diff (129 of 105 bytes) | ?FindUniqueEnumerator@@YIPAVSymbol_t@@PAV1@_J@Z |
| 10a32310 | 280 | diff (256 of 280 bytes) | ?DuplicateCaseValueError@@YIXPAUs_tree@@PBVType_t@@@Z |
| 10a32430 | 596 | diff (592 of 596 bytes) | ?case_statement@@YIXPAUs_tree@@@Z |
| 10a32690 | 80 | diff (80 of 80 bytes) | ?EHleave_stmt@@YIXXZ |
| 10a326e0 | 150 | diff (128 of 150 bytes) | ?EHexcept@@YIXPAUs_tree@@@Z |
| 10a32780 | 61 | diff (61 of 61 bytes) | ?EHfinally@@YIXXZ |
| 10a327c0 | 145 | diff (147 of 145 bytes) | ?SEHEnterTryBlock@@YIXXZ |
| 10a32860 | 64 | diff (64 of 64 bytes) | ?SEHLeaveTryBlock@@YIXXZ |
| 10a328a0 | 66 | diff (66 of 66 bytes) | ?EHLeaveExceptBlock@@YIXXZ |
| 10a328f0 | 66 | diff (66 of 66 bytes) | ?EHLeaveFinallyBlock@@YIXXZ |

## Notes

- The tree-walker save/restore around `op_toil`/`ttoil_1` is `WalkerScope`; the original open-codes it.
- `case_statement`'s range check is written from the disassembly (limit = 2^(8*size) - 1 on the absolute value).
- `DuplicateCaseValueError` allocates a TextBuffer it never uses (as the original does).
