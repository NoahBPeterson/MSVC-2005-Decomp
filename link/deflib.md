# deflib.obj (src/link/deflib.cpp)

link.exe's .def-file reader and two import-library helpers: 20 functions, 0x435650..0x4373ef. All 20 are written in
address order and compile (`/EHsc`); **2 MATCH** (AppendList, GetExportFilename) in a stand-alone run (first draft).

## Build

    python3 tools/ltcg.py link.exe src/link/deflib.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

## Functions

| VA | function | status | notes |
|---|---|---|---|
| 0x435650 | SzCvName | diff (aligned 96) | |
| 0x435730 | AppendList | MATCH | |
| 0x4357d0 | ParseExportDirectives | diff (aligned 8) | |
| 0x435810 | GetExportFilename | MATCH | |
| 0x4358a0 | VerifyFilenames | diff (aligned 239) | |
| 0x435a10 | ReadDefinitionFile | diff (aligned 125) | |
| 0x435af0 | IsDefinitionKeyword | diff (aligned 104) | |
| 0x435b50 | SkipToNextKeyword | diff (aligned 17) | |
| 0x435bd0 | CreateDirective | diff (aligned 61) | |
| 0x435c70 | ParseDefNameOrLibrary | diff (aligned 756) | pimage argument removed by LTCG |
| 0x436090 | ParseSizes | diff (aligned 317) | second argument unused |
| 0x436250 | ParseDefSections | diff (aligned 470) | |
| 0x4365e0 | AddOrdinal | diff (aligned 8) | |
| 0x436610 | ParseAnExport | diff (aligned 562) | |
| 0x4368d0 | ParseDefExports | diff (aligned 9) | |
| 0x436930 | ParseDefinitionFile | diff (aligned 484) | |
| 0x436cd0 | FilePad | diff | the original inlines the Mapped/Buffered write; ours calls FileWrite |
| 0x436db0 | FExistsImplib | diff (aligned 27) | |
| 0x436e80 | CreateTmpImplib | diff | the original inlines seek/read of bufio and Buffer::Ensure |
| 0x4372a0 | CreateMember | diff | |

## Open

- Statics without public symbols (line buffer 0x4a62b8, line number 0x4a62b4, cursor 0x4a82b8, FILE* 0x4a82bc, flag
  0x4b3e02, temp-file state 0x4b2fe4/0x4b3e4c) are file-local here.
- `DefFilename`/`OutFilename` are `const wchar_t* const` here, which mangles `QBGB`; the PDB's names are `PBGB`
  (unresolved external in the stand-alone run, same for `szPhase` users); the right declaration is still open.
- AddExportToSymbolTable's last argument and FComputeMD5Hash's third are folded/unknown (passed false/NULL).
- ParseDefNameOrLibrary re-emits the previous directive for WINDOWAPI/WINDOWCOMPAT (as the decompilation shows).
