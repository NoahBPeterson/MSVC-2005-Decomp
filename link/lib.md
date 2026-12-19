# lib.obj (src/link/lib.cpp)

The librarian (LIB mode of link.exe): `ProcessLibrarianSwitches`, archive listing/extraction/building, `/DEF`
import-library driver (`DefLibMain`) and `LibrarianMain`. 14 functions at 0x45fb30..0x462b20 (13,593 bytes with
the strings), plus the 35-byte EH funclet at 0x4a0110 (DefLibMain's `~CTickCount` unwind; compiler-generated, shown
as "unbound"). First draft (2026-12-13): **all 14 written and compiling, 0 MATCH** (stand-alone build).

## Build

    python3 tools/ltcg.py link.exe src/link/lib.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc"

`/EHsc` is needed for DefLibMain (a local `CTickCount` with an EH state table). All new types, globals and
prototypes are in the block "local declarations: to merge into the shared headers" at the top of lib.cpp (IMAGE
with only the fields lib.obj touches, LIB/LIBS/MOD/ST/EXTERNAL, CImplib's allocation shape, CTickCount, a
StringTableUnique, prototypes of other modules' functions from the PDB names). Its `IMAGE`, `LIBS`, `MOD`, `ST`
differ from lnkmain.cpp's guesses (LIB is the archive record: name +0, long names +0x2c, flags +0x30 (0x10 =
pseudo library of the object files), first module +0x40, next +0x44; `image+0x23c` is a LIBS holder whose first
word is the first LIB). `CTickCount`'s ctor/dtor are inline here (the tool also lists the out-of-line copies
0x4299f0/0x429a30 as "diff"; they belong to another module).

## Functions

| VA | function | status |
|---|---|---|
| 0x45fb30 | LibrarianUsage | diff (aligned 11; EmitHelp arg / exit) |
| 0x45fb50 | ProcessLibrarianSwitches | diff (1044 vs 1132 insns; the original nests the chain differently) |
| 0x460a10 | ListLibrary | diff (aligned 58, 58 vs 61 insns) |
| 0x460ac0 | ExtractMember | diff (257 vs 196 insns: the original inlines FileSeek/FileRead/FileWrite/Mapped* bodies) |
| 0x460e40 | AddArchiveArg | diff (171 vs 127 insns; same inlining; PmodNew arguments guessed) |
| 0x461070 | FRemoveModule | diff (aligned 57, 56 vs 57 insns) |
| 0x461120 | CountExternTable | diff (86 vs 92 insns) |
| 0x461230 | EmitStrings | diff (90 vs 97 insns) |
| 0x461360 | WriteMemberHeader | diff (113 vs 86 insns; the 7th parameter is unused and dropped by LTCG) |
| 0x4614d0 | EmitOffsets | diff (114 vs 81 insns) |
| 0x461670 | BuildLinkerMember | diff (496 vs 188 insns: FileSeek/FileWrite are inlined in the original) |
| 0x461cf0 | BuildLibrary | diff (956 vs 615 insns; the original inlines FileOpen/Read/Write/Seek) |
| 0x4629c0 | DefLibMain | diff (108 vs 109 insns; needs /EHsc) |
| 0x462b20 | LibrarianMain | diff (403 vs 402 insns) |
| 0x4a0110 | DefLibMain EH funclet | not a source function (generated; "unbound") |

## Open

- The original inlines am.obj's FileSeek/FileRead/FileWrite (a `fCtrlCSignal` test, then Buffered* or Mapped*
  by `rgpfi[fd]->flags & 8`). Calling the real functions costs ~40% extra instructions in the I/O heavy functions;
  `...Inl` copies (as `FileSeekSetInl` in link.h) would close most of it.
- Guessed call shapes (registers are not recoverable from Ghidra's C): `PmodNew`/`PmodCreate` argument lists,
  `PObjFileForFile`'s 5th..7th arguments (the member's offset/size for archive members), `BuildExternalSymbolTable` /
  `BuildPublicSymbolTable` (image, NULL, mod, member number), `CopyFileToReproDir` (lnkmain's shape),
  `PrescanCommandLine`/`ParseCommandLine` environment names (`_LIB_`, `_PRELIB_`), the `FileOpen` flags (0x8000
  read, 0x8302 create; passed in edi in the original).
- `IObjFile2X` names the vtable slots BuildLibrary uses (0x10/0x14 release, 0x18 GetInfo, 0x1c GetFileHeader).
