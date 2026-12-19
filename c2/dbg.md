# dbg.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/dbg.c: all 82 functions of dbg.obj written (82 distinct rows; the two constructors at 0x10b1d940,
DebugSSymbols and DebugSOptimizedCodeSymbols, share one address and are written twice). Plus one static helper,
DbgSkipDigits, which sits at 0x10b1f920 in the original but has no row in work/index/c2.dll.csv.

The module is the CodeView debug-information writer: the C++ classes of namespace DebugInfoClasses (DebugSSubsection and its
subclasses DebugSSymbols / DebugSLines / DebugSFrameData, V6/V7DebugSSectionWriter, ModFileHash) and the CPPCollectionClasses
templates they use (GrowableBuffer, Array, SymbolBuffer, StringTable, HashedArray, PooledMemoryAllocator). They are written as
C: a method is `Class_Method(Class* self, ...)`; each definition has a `// @ 0x<va> name` marker so tools/ltcg.py binds it by
address (the original names are C++-decorated). Object layouts (GBUF, SB1K, ARR4K, RELOC, DebugSSubsection 0x52c bytes,
DebugSLines 0x116c, writer 0x1430, STRTAB 0x1428, ModFileHash 0x282c) were worked out from the constructors and are in the
"local declarations" block at the top of dbg.c, with the globals, function-pointer hooks (obj_setcurrent / obj_mbyte / obj_fix*)
and prototypes the shared headers lack (each says which header it belongs in).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/dbg.c src/c2/bitvect.c --all-internal

Result (2026-12-13): every function compiles; 1 MATCH (DebugSLines_dtor), the rest diff. None is "not compiling" or "not written".

Known weak spots (control flow follows the original, details approximate or guessed):
- DebugSLines_db_lines (0x10b1edb0): Ghidra's decompile is garbled by register arguments; the line/file-block bookkeeping is
  reconstructed by role. Ours is 128 insns against 247.
- Relocation kinds in DebugSSymbols_db_cconst, wmdb_procstart and db_attrSlotSym, and the S_* record layouts of the managed
  (Wvm_flag) records, are inferred from the record lengths.
- obj_* hook argument registers (ecx/edx) read from DebugSSectionWriter_EmitSection's disassembly; FpoGenerateFuncFPO's
  parameter order is a guess.
- The four small template Append helpers (GbAppend0/4, ArrAppend4K, RelAppend16/64, LineAppend256, Sb*AppendDWord) are written
  naturally but the original has custom register conventions (this in eax, data in edi, count in ebx) that only appear when
  its callers are in the same link; they show as diff here.
- DebugSSymbols_db_entry skips the original's `Module == 0` test (Module is never null there).

| VA | bytes | status | function | note |
|---|---|---|---|---|
| 10b1d730 | 55 | diff | DebugSSubsection_GenerateReloc | 45 diff aligned 45 |
| 10b1d770 | 64 | diff | DebugSSubsection_AppendWord | 55 diff aligned 78 |
| 10b1d7b0 | 72 | diff | V6DebugSSectionWriter_db_signature | 80 diff aligned 51 |
| 10b1d800 | 80 | diff | V7DebugSSectionWriter_ctor | 27 diff aligned 24 |
| 10b1d850 | 80 | diff | V7DebugSSectionWriter_db_signature | 48 diff aligned 58 |
| 10b1d8a0 | 153 | diff | DebugSLines_ctor | 105 diff aligned 106 |
| 10b1d940 | 74 | diff | DebugSSymbols_ctor | 30 diff aligned 28 |
| 10b1d940 | 74 | diff | DebugSOptimizedCodeSymbols_ctor | 30 diff aligned 28 |
| 10b1d990 | 216 | diff | DebugSSectionWriter_EmitSection | 78 diff aligned 57 |
| 10b1da70 | 121 | diff | V6DebugSSectionWriter_cpyname | 99 diff aligned 159 |
| 10b1daf0 | 94 | diff | V6DebugSSectionWriter_AppendName | 84 diff aligned 67 |
| 10b1db50 | 343 | diff | V6DebugSSectionWriter_db_objname | 302 diff aligned 241 |
| 10b1dcb0 | 1158 | diff | V6DebugSSectionWriter_db_compile2 | 950 diff aligned 1177 |
| 10b1e140 | 350 | diff | V7DebugSSectionWriter_AddSubsection | 307 diff aligned 475 |
| 10b1e2a0 | 140 | diff | V7DebugSSectionWriter_WriteSubsection | 81 diff aligned 79 |
| 10b1e330 | 38 | diff | V7DebugSSectionWriter_EmitSection | 21 diff aligned 25 |
| 10b1e360 | 269 | diff | DbgEmitStringTable | 302 diff aligned 445 |
| 10b1e470 | 71 | diff | DbgAddStringToStringTable | 53 diff aligned 19 |
| 10b1e4c0 | 1082 | diff | ModFileHash_AddSourceFile | 1027 diff aligned 1269 |
| 10b1e900 | 335 | diff | ModFileHash_EmitFileHashes | 276 diff aligned 499 |
| 10b1ea50 | 85 | diff | ModFileHash_ctor | 75 diff aligned 22 |
| 10b1eab0 | 115 | diff | DebugSFrameData_db_framedata | 108 diff aligned 164 |
| 10b1eb30 | 82 | diff | DebugSLines_ResetFileBlock | 58 diff aligned 58 |
| 10b1eb90 | 229 | diff | DebugSLines_InitLineNumbersForCon | 243 diff aligned 310 |
| 10b1ec80 | 153 | diff | DebugSLines_StartNewFileBlock | 135 diff aligned 105 |
| 10b1ed20 | 138 | diff | DebugSLines_FlushFileBlock | 115 diff aligned 185 |
| 10b1edb0 | 437 | diff | DebugSLines_db_lines | 824 diff aligned 976 |
| 10b1ef70 | 352 | diff | DebugSSymbols_db_entry | 196 diff aligned 279 |
| 10b1f0d0 | 314 | diff | DebugSSymbols_db_procstart | 320 diff aligned 566 |
| 10b1f210 | 222 | diff | DebugSSymbols_db_procinfo | 193 diff aligned 254 |
| 10b1f2f0 | 383 | diff | DebugSSymbols_db_thunk | 361 diff aligned 512 |
| 10b1f470 | 637 | diff | DebugSSymbols_db_frameproc | 522 diff aligned 496 |
| 10b1f6f0 | 72 | diff | DebugSSymbols_db_frameproc_update | 61 diff aligned 40 |
| 10b1f740 | 472 | diff | DebugSSymbols_db_stacksym | 439 diff aligned 493 |
| 10b1f960 | 529 | diff | DebugSSymbols_db_locsym | 499 diff aligned 609 |
| 10b1fb80 | 249 | diff | DebugSSymbols_db_regsym | 248 diff aligned 385 |
| 10b1fc80 | 233 | diff | DebugSSymbols_db_locals | 278 diff aligned 251 |
| 10b1fd70 | 876 | diff | DebugSSymbols_db_symbol_with_offset | 730 diff aligned 478 |
| 10b200e0 | 298 | diff | DebugSSymbols_db_sepstart | 282 diff aligned 405 |
| 10b20210 | 280 | diff | DebugSSymbols_db_blockstart | 266 diff aligned 367 |
| 10b20330 | 113 | diff | DebugSSymbols_db_blockend | 99 diff aligned 92 |
| 10b203b0 | 410 | diff | DebugSSymbols_db_globsym | 439 diff aligned 569 |
| 10b20550 | 348 | diff | DebugSSymbols_db_label | 319 diff aligned 501 |
| 10b206b0 | 525 | diff | DebugSSymbols_db_annotation | 485 diff aligned 721 |
| 10b208c0 | 265 | diff | DebugSSymbols_db_cconst | 224 diff aligned 237 |
| 10b209d0 | 186 | diff | DebugSSymbols_db_typedef | 180 diff aligned 228 |
| 10b20a90 | 480 | diff | DebugSSymbols_db_numeric | 469 diff aligned 526 |
| 10b20c70 | 492 | diff | DebugSSymbols_db_constant | 426 diff aligned 527 |
| 10b20e60 | 1612 | diff | DebugSSymbols_db_compile2 | 1350 diff aligned 2575 |
| 10b214b0 | 346 | diff | DebugSSymbols_db_objname | 273 diff aligned 351 |
| 10b21610 | 525 | diff | DebugSSymbols_wmdb_procstart | 502 diff aligned 817 |
| 10b21820 | 390 | diff | DebugSSymbols_db_attrSlotSym | 374 diff aligned 574 |
| 10b219b0 | 118 | diff | DebugSSymbols_db_funcwalk | 114 diff aligned 62 |
| 10b21a30 | 264 | diff | DebugSSymbols_db_callsiteinfo | 243 diff aligned 225 |
| 10b21b40 | 282 | diff | DebugSSymbols_db_framecookie | 263 diff aligned 339 |
| 10b21c60 | 204 | diff | DbgGetDebugSSectionForSymbol | 144 diff aligned 158 |
| 10b21d30 | 516 | diff | DbgCreateDebugSSectionForSymbol | 422 diff aligned 588 |
| 10b21f40 | 826 | diff | DbgInitModuleDebugInfo | 778 diff aligned 1048 |
| 10b22280 | 187 | diff | DbgEmitAllFileNames | 89 diff aligned 57 |
| 10b22340 | 594 | diff | DbgGenerateDebugInfoForFunc | 545 diff aligned 759 |
| 10b225a0 | 81 | MATCH | DebugSLines_dtor |  |
| 10b22600 | 441 | diff | DbgWriteFrameDataForFunc | 397 diff aligned 245 |
| 10b227c0 | 110 | diff | Sb1kAppendDWord | 108 diff aligned 160 |
| 10b22830 | 102 | diff | RelAppend16 | 150 diff aligned 166 |
| 10b228a0 | 69 | diff | Sb4kAppendDWord | 86 diff aligned 104 |
| 10b228f0 | 82 | diff | ArrAppend4K | 133 diff aligned 161 |
| 10b22950 | 102 | diff | RelAppend64 | 150 diff aligned 166 |
| 10b229c0 | 90 | diff | LineAppend256 | 136 diff aligned 167 |
| 10b22a20 | 221 | diff | StringTable_ctor | 218 diff aligned 331 |
| 10b22b00 | 76 | diff | GbAppend0 | 134 diff aligned 126 |
| 10b22b50 | 72 | diff | GbAppend4 | 135 diff aligned 125 |
| 10b22ba0 | 45 | diff | HashedArray_AppendHashed | 42 diff aligned 34 |
| 10b22bd0 | 234 | diff | HashedArray_Find | 223 diff aligned 230 |
| 10b22cc0 | 337 | diff | StringTable_Add | 426 diff aligned 409 |
| 10b22e20 | 137 | diff | StringTable_Find | 129 diff aligned 84 |
| 10b22eb0 | 73 | diff | GbGrow0 | 72 diff aligned 20 |
| 10b22f00 | 73 | diff | GbGrow4 | 72 diff aligned 20 |
| 10b22f50 | 115 | diff | HashedArray_Add | 107 diff aligned 133 |
| 10b22fd0 | 100 | diff | FixedSizeArray_ctor | 95 diff aligned 8 |
| 10b23040 | 319 | diff | HashedArray_ExtendTable | 351 diff aligned 315 |
| 10b23180 | 123 | diff | PMA4_AllocBytes | 3 diff aligned 8 |
| 10b23200 | 120 | diff | PMA0_AllocBytes | 3 diff aligned 8 |
