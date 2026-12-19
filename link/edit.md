# edit.obj (src/link/edit.cpp)

`link /edit` (editbin): usage, `PrepareToModifyFile`, `/SECTION` and `/SYMBOL` parsing, `/HEAP` `/STACK` reserve/commit
parsing, `ProcessEditorSwitches` (ALLOWBIND, ALLOWISOLATION, DYNAMICBASE, HEAP, INTEGRITYCHECK, LARGEADDRESSAWARE,
NOSTUB, NXCOMPAT, OSVERSION, RELEASE, SECTION, STACK, SUBSYSTEM, SWAPRUN, SYMBOL, TSAWARE, VERSION, XOFF), `EditorMain`
(NOLOGO, BIND, REBASE, per-file header read/modify/write, checksum) and the two `ParseSymbolTable<T>` instances.
9 functions, 0x449c90..0x44cd5f. **All 9 written and compiling; 0 MATCH** (first draft, 2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/edit.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of edit.cpp (ARP, ARGUMENT_LIST,
NAME_LIST, LinkerInputFileHeaderInfo, BIGOBJ_HEADER, a stand-in IMAGE, the editor's working-copy statics g_oh64,
g_bh, g_rgsh, ... with their VAs, and other modules' prototypes).

## Functions

| VA | function | status | notes |
|---|---|---|---|
| 0x449c90 | EditorUsage | diff, aligned 11 | EmitHelp(0x24cf) then exit(0x44c); original has 3 more insns (EmitHelp's ecx arg) |
| 0x449cb0 | PrepareToModifyFile | diff, aligned 48 | regs esi=parg; FileOpen(sz, 0x8002, 0, 0) + FileClose; wcscmp inlined in the original |
| 0x449d60 | ParseSection | diff, aligned 1572 | ours 1776 bytes vs 1781; flag letters from the jump table (see source); FileSeek/FileRead inline in the original |
| 0x44a610 | ParseReserveCommit | diff, aligned 276 | regs ebx/esi/edi; %I64i scanf; 64-bit round-up to 4 |
| 0x44a760 | ParseSymbol | diff, aligned 320 | fd for ParseSymbolTable taken from FileWriteHandle |
| 0x44a9a0 | ProcessEditorSwitches | diff, aligned 3697 | same size as the original (3248); 4th argument is a long whose low byte is fBigObj, first is the fd, the bool is unused |
| 0x44b650 | EditorMain | diff, aligned 4347 | file I/O pairs (FileRead/Seek/Write) are inlined in the original, so ours is much smaller |
| 0x44c940 | ParseSymbolTable<_IMAGE_SYMBOL_EX> | diff, aligned 497 | regs ecx=fd |
| 0x44cb50 | ParseSymbolTable<_IMAGE_SYMBOL> | diff, aligned 359 | |

## Notes

- The headers of the file being edited live in unnamed statics (0x4a8340..0x4a84f4); they are static here (no
  public symbols), so the module does not link to the original's data until those addresses are bound.
- `FileSeek`/`FileRead`/`FileWrite`/`FileOpen` stand for the inlined `rgpfi[fd]` mapped-or-buffered pairs, as in
  cimplib.cpp.
- 0x1c is the offset /NOSTUB seeks to before writing e_lfanew (taken literally from the disassembly).
- Unresolved externals in the single-module link are the other modules' functions (expected).
