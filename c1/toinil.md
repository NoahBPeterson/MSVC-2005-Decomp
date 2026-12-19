# c1.dll toinil.obj (0x10a3d800-0x10a3eb4d)

First-draft C++ in `src/c1/toinil.cpp`: initializer data records written into the IL stream (23 functions, 24 rows with the
FindBucket aliases). Local class declarations sit at the top of the .cpp, to merge into the shared headers.

Build (LTCG, all functions as roots):

    python3 tools/ltcg.py c1.dll src/c1/toinil.cpp --flags "/O2 /MD /Gy /Gr /TP /DC1_SKIP_FB" --all-internal --tag c1toinil

`/DC1_SKIP_FB` leaves out the eight explicit FindBucket instantiations: tools/ltcgcpp.py cannot generate forwarders for
them (syntax error in the generated file), so they are written and compile but are not scored. The file also compiles
without the define (checked: the compile step passes; the link step of --no-ltcg then fails on a path-length error in the
tool for the long export name).

## Status per function (17 scored rows; 0 MATCH, all diff)

| VA | Function | Status |
|---|---|---|
| 0x10a3d800 | InitIlBigIntWrite | diff (24 vs 27 insns) |
| 0x10a3d840 | end_data | diff (25 vs 26) |
| 0x10a3d8b0 | FlushStringInits | diff (44 vs 48) |
| 0x10a3d960 | initial | diff (24 vs 26) |
| 0x10a3d9d0 | init_1 | diff (115 vs 117) |
| 0x10a3db60 | init_1_pch | diff (32 vs 33) |
| 0x10a3dbc0 | flush_init_1_pch_items | diff (69 vs 73) |
| 0x10a3dcc0 | data_records | diff (458 vs 447) |
| 0x10a3e2d0 | is_symbolic | diff (210 vs 103: my loop inlines InitString) |
| 0x10a3e4c0 | CodeBasedStringsSegment | diff (79 vs 80) |
| 0x10a3e5a0 | init_string_tree | diff (219 vs 208) |
| 0x10a3e870 | InitString | diff (83 vs 94) |
| 0x10a3e960 | FindBucket x8 (ICF) | written, compiles, not scored (generator limit) |
| 0x10a3e9e0 | ILSink::flwrite | diff (22 vs 30) |
| 0x10a3ea40 | ILSink::dowrite | diff (22 vs 30) |
| 0x10a3eaa0 | ILSink::bigintwrite | diff (58 vs 58) |
| 0x10a6e7e0 | static initializer (31 bytes) | written as the List_t ctor of init_pch_offsets (compiles; unbound, not scored) |

## Notes

- `ILSink::reserve` / `putbyte` are forceinline helpers standing for the inlined "room for n bytes, remember failure,
  store" pattern that every writer here repeats (`m_fOk &= (remaining >= n || grow(n))`).
- data_records is an interpreter over `Init_info[kind].m_ops`; opcode meanings are in the comment on the function.
  Unsure: the class byte logic of opcode 0x70 (reads `+0x2e` of the tag symbol, bit 12 = packed) and the real-number
  path of 0x76 (`__FMs_rt` / `__FMrt_r4` take their operands in registers, modelled as plain calls).
- init_1 stores `m_b3 |= 8` through a null symbol in one branch; the original does the same (decompiled as such).
- init_string_tree: the third and fourth arguments are `fComdat` and `fResetScope` (reset Lex_level / BlockScope); the
  fifth bool of the mangled name is not visible in the code.
