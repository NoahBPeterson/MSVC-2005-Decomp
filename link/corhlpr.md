# corhlpr.obj (link.exe)

First draft (2026-12-13). `src/link/corhlpr.cpp`: 5 functions, 5 written and compiling, 0 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/corhlpr.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00430140 | 720 | `?_CountBytesOfOneArg@@YGJPBEPAK@Z` | 637 diff  aligned 679 |
| 0x00430410 | 548 | `?_GetFixedSigOfVarArg@@YGJPBEKPAVCQuickBytes@@PAK@Z` | 511 diff  aligned 449 |
| 0x00430640 | 132 | `?ReSizeNoThrow@?$CQuickMemoryBase@$0CAA@$0IA@@@QAEJK@Z` | 26 diff  aligned 35 |
| 0x004306d0 | 70 | `?CorSigUncompressToken@@YGKPBEPAI@Z` | 60 diff  aligned 25 |
| 0x00430720 | 124 | `?CorSigUncompressSignedInt@@YGKPBEPAH@Z` | 119 diff  aligned 83 |
