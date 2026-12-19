# irelocs.obj (src/link/irelocs.cpp)

The incremental base-relocation table, 0x45db60..0x45e455. The .reloc section of the output image is kept as page
blocks (IMAGE_BASE_RELOCATION header + 16-bit entries); BASEREL_INFO remembers where each page's block is in the file.
InitPbri sets the table up, DeleteBaseRelocs zeroes the entries of a range being relinked (reading and rewriting the
blocks in the output file), InitEnmBaseReloc/FNextEnmBaseReloc/EndEnmBaseReloc enumerate the entries stored in the file,
and UpdateBaseRelocs merges the new relocations (rgbr..pbrCur, sorted) into them and rewrites the section.

The file I/O (seek/tell/read/write on FileWriteHandle) are calls to the am.obj / cimplib.obj helpers here; in the
original LTCG inlined them (the buffered-versus-mapped choice and the Ctrl-C check), which is most of the size
difference of DeleteBaseRelocs and InitEnmBaseReloc, so those only compare fully in the all-modules link.
InitPbri/DeleteBaseRelocs/UpdateBaseRelocs/InitEnmBaseReloc have custom register conventions in the original (callers
pass pbri/penm in a register); the stand-in forwarders cover that.

**6 function rows written and compiling; 1 MATCH** (first draft, 2026-12-13; 1 / 6 bound functions MATCH  (LTCG, flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t-, all internal); 8 written, 2 absent (0 original functions), 0 unbound).

## Build

    python3 tools/ltcg.py link.exe src/link/irelocs.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of irelocs.cpp (not merged into link.h: several agents work at once).

## Functions

| VA | bytes | symbol | status |
|---|---|---|---|
| 0x0045db60 | 111 | `?InitPbri@@YGXPAUBASEREL_INFO@@KKK@Z` | 88 diff  aligned 132  (ours 111 bytes, 42 vs 43 insns) |
| 0x0045dbd0 | 811 | `?DeleteBaseRelocs@@YGXPAUBASEREL_INFO@@KK@Z` | 705 diff  aligned 988  (ours 464 bytes, 237 vs 150 insns) |
| 0x0045df00 | 157 | `?InitEnmBaseReloc@@YGXPAVENM_BASE_RELOC@@@Z` | 129 diff  aligned 151  (ours 48 bytes, 46 vs 15 insns) |
| 0x0045dfa0 | 379 | `?FNextEnmBaseReloc@@YG_NPAVENM_BASE_RELOC@@@Z` | 294 diff  aligned 360  (ours 304 bytes, 113 vs 101 insns) |
| 0x0045e120 | 38 | `?EndEnmBaseReloc@@YGXPAVENM_BASE_RELOC@@@Z` | MATCH |
| 0x0045e150 | 773 | `?UpdateBaseRelocs@@YGKPAUBASEREL_INFO@@@Z` | 605 diff  aligned 963  (ours 656 bytes, 248 vs 219 insns) |
