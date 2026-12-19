# defaultl.obj (link.exe)

First draft (2026-12-13). `src/link/defaultl.cpp`: 6 functions, 6 written and compiling, 0 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/defaultl.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00435130 | 227 | `?FindLib@@YGPAULIB@@PBGPAULIBS@@@Z` | 125 diff  aligned 145 |
| 0x00435220 | 175 | `?NoDefaultLib@@YGXPBGPAULIBS@@@Z` | 156 diff  aligned 32 |
| 0x004352d0 | 253 | `?MakeDefaultLib@@YGXPBGPAULIBS@@@Z` | 212 diff  aligned 144 |
| 0x004353d0 | 254 | `?ExcludeLib@@YGXPBGPAULIBS@@PAUMOD@@@Z` | 222 diff  aligned 150 |
| 0x004354d0 | 170 | `?FMatchDefaultLib@@YG_NPBGPAUDL@@@Z` | 93 diff  aligned 77 |
| 0x00435580 | 196 | `?PlibInstantiateDefaultLib@IMAGE@@QAEPAULIB@@XZ` | 171 diff  aligned 141 |
