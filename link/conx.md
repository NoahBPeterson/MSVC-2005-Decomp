# conx.obj (link.exe)

First draft (2026-12-13). `src/link/conx.cpp`: 9 functions, 9 written and compiling, 0 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/conx.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00429250 | 92 | `?Error@CON@@QBAXIZZ` | 129 diff  aligned 142 |
| 0x004292b0 | 74 | `?Fatal@CON@@QBAXIZZ` | 137 diff  aligned 143 |
| 0x00429300 | 83 | `?Warning@CON@@QBAXIZZ` | 127 diff  aligned 166 |
| 0x00429360 | 212 | `?FICFCandidate@CON@@QAE_NPAVIMAGE@@PBD_N@Z` | 203 diff  aligned 122 |
| 0x00429440 | 1186 | `?Pass2ReadWriteRawData@CON@@QAEXPAVIMAGE@@PAUIObjectContrib@@AAV?$COMRefPtr@UICOFFSymTabRW@@@@PBKPA_N@Z` | 900 diff  aligned 1043 |
| 0x004298f0 | 66 | `?PmodOrig@CON@@QBEPAUMOD@@XZ` | 48 diff  aligned 49 |
| 0x00429940 | 95 | `?SzComName@CON@@QBEPAGPAGI@Z` | 80 diff  aligned 88 |
| 0x004299a0 | 44 | `?FHasRelocSrc@CON@@QBE_NXZ` | 36 diff  aligned 41 |
| 0x004299d0 | 26 | `?CRelocSrc@CON@@QBEKXZ` | 18 diff  aligned 19 |
