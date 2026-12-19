# pe.obj (link.exe)

First draft (2026-12-13). `src/link/pe.cpp`: 3 functions, 3 written and compiling, 0 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/pe.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00488110 | 68 | `?CbHdrPE@IMAGE@@QAEKPAK@Z` | 5 diff  aligned 30 |
| 0x00488160 | 74 | `?WriteSectionHeaderPE@IMAGE@@QAEXHPAUSEC@@PAU_IMAGE_SECTION_HEADER@@@Z` | 56 diff  aligned 31 |
| 0x004881b0 | 891 | `?WriteHeaderPE@IMAGE@@QAEXH@Z` | 628 diff  aligned 745 |
