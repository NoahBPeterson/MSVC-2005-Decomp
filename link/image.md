# image.obj (src/link/image.cpp)

The IMAGE object (the linker's in-memory description of the output and of the incremental database): IMAGE::Init,
the .ilk file (name, validation, read back as an ILK heap), the full / incremental setup choice, FreeImage, the
managed-code (MSIL) `__t2m@` thunk redirection (ResolveManagedSymbols, WriteManagedSymbols), and the Map<>/Array<>
template instances this module owns. 0x456460..0x457e8f.
**All 30 function rows written and compiling; 0 MATCH** (first draft, 2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/image.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of image.cpp (not merged into
link.h: several agents work at once). Offsets are written with an `AT(off, T, name)` union-member macro.

## Functions

| VA | bytes | symbol | status | notes |
|---|---|---|---|---|
| 0x00456460 | 632 | `?Init@IMAGE@@QAEXXZ` | 460 diff, aligned 584 (ours 592 bytes, 171 vs 166 insns) | new STRTAB/IMGAUX/JmpTblMgr via class operator new; XXX InitExternalSymbolTable args lost to LTCG (0,0) |
| 0x004566e0 | 63 | `?IncrInitImage@@YGXPAPAVIMAGE@@@Z` | 13 diff, aligned 23 (ours 63 bytes, 19 vs 21 insns) | resets the ILK copy of the symbol table (SzFromExternal as pfnSz) and the string-table hash |
| 0x00456720 | 120 | `?FVerifyEXE@@YG_NPBGPAVIMAGE@@@Z` | 87 diff, aligned 52 (ours 120 bytes, 33 vs 43 insns) | compares the output file's write time with the one SaveEXEInfo stored; the szExe parameter is unused (OutFilename) |
| 0x004567a0 | 112 | `?DetachMiscFromHeap@@YGXPAVIMAGE@@@Z` | 92 diff, aligned 87 (ours 96 bytes, 41 vs 42 insns) | size passed to Free() is a guess (cbStrings) |
| 0x00456810 | 218 | `?SetupForFullIlinkBuild@@YGXPAPAVIMAGE@@@Z` | 190 diff, aligned 195 (ours 160 bytes, 75 vs 55 insns) | goto into the else-arm is the original shape (PostNote failure falls to fINCR=false) |
| 0x004568f0 | 418 | `?SetupForIncrIlinkBuild@@YGXPAPAVIMAGE@@PAXK_N2@Z` | 337 diff, aligned 222 (ours 416 bytes, 143 vs 151 insns) | param meaning guessed from the disassembly (eax=cb, esi=ppimage); callee FreeImage vs FatalNoDelete mismatch at the tail |
| 0x00456aa0 | 341 | `?SzGenIncrDbFilename@@YGPAGPAVIMAGE@@@Z` | 250 diff, aligned 308 (ours 288 bytes, 108 vs 92 insns) |  |
| 0x00456c00 | 389 | `?ReadIncrDbFile@@YGXPAPAVIMAGE@@@Z` | 277 diff, aligned 272 (ours 384 bytes, 114 vs 121 insns) | the buffer for the ILK header is 1000 bytes on the stack (IMAGE size) |
| 0x00456d90 | 27 | `?FValidPtrInfo@@YG_NPAXK0K@Z` | 2 diff, aligned 4 (ours 27 bytes, 11 vs 11 insns) | diff only in register assignment (aligned 4) |
| 0x00456db0 | 252 | `?FreeImage@@YGXPAPAVIMAGE@@_N@Z` | 185 diff, aligned 210 (ours 272 bytes, 82 vs 92 insns) |  |
| 0x00456eb0 | 62 | `??_GJmpTblMgr@@QAEPAXI@Z` | 35 diff, aligned 30 (ours 72 bytes, 22 vs 25 insns) | scalar deleting destructor: made by the compiler from ~JmpTblMgr + class operator delete; no hand function |
| 0x00456ef0 | 107 | `?SaveEXEInfo@@YGXPBGPAVIMAGE@@@Z` | 77 diff, aligned 73 (ours 113 bytes, 30 vs 33 insns) |  |
| 0x00456f60 | 625 | `?FValidILKFile@@YG_NPBG_NPAVIMAGE@@PAU_stat64i32@@@Z` | 620 diff, aligned 999 (ours 742 bytes, 189 vs 236 insns) | first parameter (file name) is removed by LTCG (szIncrDbFilename is read instead); which five pointers FValidPtrInfo checks is a guess |
| 0x004571e0 | 76 | `?SzUMNFromMN@@YGPBDPBDI@Z` | 3 diff, aligned 8 (ours 76 bytes, 31 vs 31 insns) | diff in registers only (aligned 8) |
| 0x00457230 | 78 | `?ResetManagedTransitions@IMAGE@@QAEXXZ` | 61 diff, aligned 63 (ours 32 bytes, 18 vs 10 insns) | Map::clear inlined (setSize 0/0/1/1); original calls Array::setSize out of line |
| 0x00457280 | 198 | `?SzT2M@@YGPADPBDPADI@Z` | 141 diff, aligned 150 (ours 160 bytes, 87 vs 78 insns) |  |
| 0x00457350 | 127 | `?AssignThunk2ManagedSymbol@@YGXPAUST@@PAUEXTERNAL@@1_N@Z` | 114 diff, aligned 75 (ours 127 bytes, 53 vs 56 insns) |  |
| 0x004573d0 | 1712 | `?ResolveManagedSymbols@IMAGE@@QAEX_N@Z` | 1355 diff, aligned 2439 (ours 1632 bytes, 501 vs 520 insns) | two local Map<EXTERNAL*,EXTERNAL*>: mapA (new -> old), mapB (old -> new); ctor/dtor inline here, out of line in the original (tce.obj / 0x47a170) |
| 0x00457a80 | 214 | `?WriteManagedSymbols@IMAGE@@QAEXXZ` | 158 diff, aligned 258 (ours 208 bytes, 72 vs 70 insns) | metadata emitter (0x4a59a4) and token map (0x4b2bc8) are file-local statics here |
| 0x00457b60 | 178 | `?add@?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@0@Z` | 165 diff, aligned 115 (ours 176 bytes, 71 vs 66 insns) |  |
| 0x00457df0 | 149 | `?transfer@?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@PAPAU2@@Z` | 144 diff, aligned 109 (ours 149 bytes, 60 vs 57 insns) |  |
| 0x00457c20 | 302 | `?grow@?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@IAEHXZ` | 285 diff, aligned 246 (ours 256 bytes, 95 vs 95 insns) |  |
| 0x00457df0 | 149 | `?transfer@?$Map@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@PAPAU2@@Z` | 144 diff, aligned 109 (ours 149 bytes, 60 vs 57 insns) |  |
| 0x00457c20 | 302 | `?grow@?$Map@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@IAEHXZ` | 285 diff, aligned 246 (ours 256 bytes, 95 vs 95 insns) |  |
| 0x00457d50 | 147 | `?setSize@?$Array@PAPAULSL@@@@QAEHI@Z` | 129 diff, aligned 79 (ours 165 bytes, 56 vs 61 insns) |  |
| 0x00457d50 | 147 | `?setSize@?$Array@PAUEXTERNAL@@@@QAEHI@Z` | 129 diff, aligned 79 (ours 165 bytes, 56 vs 61 insns) |  |
| 0x00457d50 | 147 | `?setSize@?$Array@PAULIB@@@@QAEHI@Z` | 129 diff, aligned 79 (ours 165 bytes, 56 vs 61 insns) |  |
| 0x00457d50 | 147 | `?setSize@?$Array@PAUCON@@@@QAEHI@Z` | 129 diff, aligned 79 (ours 165 bytes, 56 vs 61 insns) |  |
| 0x00457d50 | 147 | `?setSize@?$Array@PAG@@QAEHI@Z` | 129 diff, aligned 79 (ours 165 bytes, 56 vs 61 insns) |  |
| 0x00457d50 | 147 | `?setSize@?$Array@K@@QAEHI@Z` | 129 diff, aligned 79 (ours 165 bytes, 56 vs 61 insns) |  |

## Blockers / guesses

- Register conventions: most functions here have LTCG-made conventions (see `tools/ltcgcpp.py sigs link.exe image.obj`);
  the draft uses the declared signatures, so every function is a `diff`. Arguments LTCG removed (InitExternalSymbolTable's
  two ulongs, FValidILKFile's file name, DeterminePDBFilename's strings, SetupForIncrIlinkBuild's pvBase/cb) were
  reconstructed from the disassembly and are marked in the source; the five pointers FValidILKFile range-checks
  (0x234, 0x23c, 0x24c, 0x37c, 0x254) are a guess from the sizes 0x3c/0x50/0x50/0xc8/0x28.
- The two local maps of ResolveManagedSymbols are Map<EXTERNAL*,EXTERNAL*>; the original constructs them with
  tce.obj's `Map(unsigned)` (out of line); here the constructor is inline in the local Map.
- JmpTblMgr's `??_G` scalar deleting destructor is compiler-generated from `~JmpTblMgr` plus a class `operator delete`;
  it shows as a diff row but has no hand-written function.
- Array<T>::setSize: one generic body, explicitly instantiated for the six folded types (unsigned long, unsigned
  short*, LSL**, CON*, EXTERNAL*, LIB*). Map::swap lives in lbropt.obj; Map::find (0x494810) in shared.obj.
