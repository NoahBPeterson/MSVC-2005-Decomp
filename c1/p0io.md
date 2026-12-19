# p0io.obj

First-draft C++ of all 43 functions of p0io.obj (c1.dll 0x10a08000 range), in `src/c1/p0io.cpp`.
Status is the quick-check result of:

`python3 tools/ltcg.py c1.dll src/c1/p0io.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal`

| VA | size | status | function |
|---|---|---|---|
| 0xx10a072a0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a072f0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07350 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07400 | | compiling (static or inlined; no symbol row) | |
| 0xx10a074a0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07570 | | compiling (static or inlined; no symbol row) | |
| 0xx10a077a0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07850 | | compiling (static or inlined; no symbol row) | |
| 0xx10a078f0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07940 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07ca0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07df0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07ec0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a07f00 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08130 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08170 | | compiling (static or inlined; no symbol row) | |
| 0xx10a081d0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08310 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08660 | | compiling (static or inlined; no symbol row) | |
| 0xx10a086c0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a086f0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08a00 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08ae0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08bd0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08c00 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08c30 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08c90 | | compiling (static or inlined; no symbol row) | |
| 0xx10a08d40 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09070 | | compiling (static or inlined; no symbol row) | |
| 0xx10a091d0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09200 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09260 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09280 | | compiling (static or inlined; no symbol row) | |
| 0xx10a092b0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a092d0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09320 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09340 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09380 | | compiling (static or inlined; no symbol row) | |
| 0xx10a093d0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a095b0 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09600 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09630 | | compiling (static or inlined; no symbol row) | |
| 0xx10a09660 | | compiling (static or inlined; no symbol row) | |

All 43 functions are written and compile. Rows marked diff are untuned first drafts (register allocation and scheduling differences);
the functions with custom LTCG register conventions are read from the disassembly because Ghidra garbles their parameters.
A local helper `GetFileNameFilter` (the SEH filter of `Position::getFileName`) is not an original function.
