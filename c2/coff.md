# coff.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/coff.c: all 38 functions of coff.obj written and compiling; 3 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/coff.c src/c2/bitvect.c --all-internal

Types, field overlays (AT8/AT16/AT32/ATP raw offsets and named macros), globals and prototypes the shared headers lack
are in the "local declarations" block at the top of coff.c, each marked with the header it belongs in. No shared header was edited.

coff.obj is the front half of the COFF object writer (the back half is coffemit.obj, not yet decompiled): coff_start/coff_end bracket the object, coff_symbol/coff_initfunc emit symbols, coff_fix* emit relocations, coff_initrec writes initializer data, coff_directive writes linker directives to .drectve.

Notes: Fourteen functions (coff_entry, coff_entryend, coff_fixfaroffset48, coff_fixTokenOffset, coff_initrec, coff_tokenfuncptrreloc, coff_funcptrreloc, coff_comment, coff_memallo, coff_fatal, CoffWriteMeta, coff_ltcg_comment, coff_fix2faroffsets48, coff_end) have no Ghidra body (only reached through function pointers) and were written from the disassembly. Guesses: the initil record layout and kind names (IK_*), coffemit/newcomdat/newseg argument lists (read from the stack pushes, the 14.00 register conventions are not reproduced), the names of globals 0x10d0d31c/0x10d0d320 and the meaning of the CIL token record. coff_fixfaroffset48 and coff_fix2faroffsets48 have identical native and managed branches in the original (c2 duplicated the code); written once.

| VA | bytes | status | function |
|---|---|---|---|
| 10b07b10 | 783 | diff (aligned 463) | coff_start |
| 10b07e20 | 58 | diff (aligned 31) | coff_closesection |
| 10b07e60 | 585 | diff (aligned 406) | coff_end |
| 10b080b0 | 674 | diff (aligned 962) | coff_initfunc |
| 10b08360 | 95 | diff (aligned 81) | coff_setsection |
| 10b083c0 | 104 | diff (aligned 74) | coff_entry |
| 10b08430 | 100 | diff (aligned 4) | coff_entryend |
| 10b084a0 | 1440 | diff (aligned 1124) | coff_symbol |
| 10b08a40 | 106 | diff (aligned 68) | coff_fixup |
| 10b08ab0 | 131 | diff (aligned 67) | coff_fixup_helper |
| 10b08b40 | 71 | diff (aligned 41) | coff_fixbase |
| 10b08b90 | 71 | diff (aligned 41) | coff_fixrelative |
| 10b08be0 | 241 | diff (aligned 177) | coff_fixfaroffset48 |
| 10b08ce0 | 71 | diff (aligned 41) | coff_FPOfixoffset |
| 10b08d30 | 130 | diff (aligned 121) | coff_fixManagedOffset |
| 10b08dc0 | 67 | MATCH | coff_fixWvmoffset |
| 10b08e10 | 20 | diff (aligned 120) | coff_fixTokenOffset |
| 10b08e30 | 996 | diff (aligned 661) | coff_initrec |
| 10b09220 | 367 | diff (aligned 290) | coff_tokenfuncptrreloc |
| 10b09390 | 382 | diff (aligned 357) | coff_funcptrreloc |
| 10b09510 | 206 | diff (aligned 52) | CoffAddAssembly |
| 10b095e0 | 184 | diff (aligned 131) | coff_comment |
| 10b096a0 | 613 | diff (aligned 841) | coff_directive |
| 10b09910 | 12 | MATCH | coff_memallo |
| 10b09920 | 86 | diff (aligned 39) | coff_fatal |
| 10b09980 | 212 | diff (aligned 98) | coff_sectid |
| 10b09a60 | 39 | MATCH | coff_gettime |
| 10b09a90 | 72 | diff (aligned 10) | coff_comdat_type |
| 10b09ae0 | 63 | diff (aligned 31) | coff_type |
| 10b09b20 | 236 | diff (aligned 98) | coff_scn_align |
| 10b09c10 | 162 | diff (aligned 169) | align_from_coff_scn_align |
| 10b09cc0 | 86 | diff (aligned 33) | new_assocseg |
| 10b09d20 | 592 | diff (aligned 573) | get_assocseg |
| 10b09f70 | 37 | diff (aligned 20) | CoffWriteMeta |
| 10b09fa0 | 305 | diff (aligned 174) | CoffOpenMetaData |
| 10b0a0e0 | 137 | diff (aligned 23) | CoffCloseMetaData |
| 10b0a170 | 236 | diff (aligned 185) | coff_ltcg_comment |
| 10b0a260 | 376 | diff (aligned 346) | coff_fix2faroffsets48 |
