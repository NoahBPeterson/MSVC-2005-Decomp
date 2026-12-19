# switch.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/switch.c src/c2/bitvect.c --all-internal`

All 15 functions are written and compile; 0 MATCH. Local types (`casenode_st`, a 0x48-byte case node whose list head has the same shape) and callee prototypes are at the top of switch.c for merging into the shared headers.
The draft is approximate wherever the Ghidra output hid register arguments.

| function | VA | status |
|---|---|---|
| SwGenSwitch | 10bed250 | diff (212); PGO count arguments approximate |
| SwNoDefPossibleCollapseCount | 10bed2e0 | diff (376) |
| SwChooseMethod | 10bed470 | diff (1325); the SwUseIgnore call arguments and the binary-search PGO recursion are guesses |
| SwCopyNodeList | 10bed900 | diff (100) |
| SwUseIgnore | 10bed980 | diff (214); decoded from the 3x3 jump table (rows = new method, columns = old method) but the argument roles are uncertain |
| SwSelectType | 10beda70 | diff (208); register arguments (count in eax) guessed |
| SwTidyCases | 10bedb20 | diff (1052); control flow restructured, not goto-faithful |
| SwNumCases | 10bedf20 | diff (203) |
| SwLinearSearch | 10bee000 | diff (1525); the inline TupAlloc of the OPICONST leaves is written as TupMakeIntConst |
| SwBinarySearch | 10bee590 | diff (594) |
| SwJumpTable | 10bee750 | diff (608) |
| SwJumpTableSplit | 10beea00 | diff (732); the run-grouping loop is approximate |
| SwSplit | 10beed10 | diff (204) |
| SwMakeCaseList | 10beee10 | diff (112) |
| SwNoDefault | 10beeee0 | diff (43) |
