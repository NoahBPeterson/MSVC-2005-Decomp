# rgn.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/rgn.c: all 22 functions of rgn.obj written and compiling; 4 MATCH (RgnPopTry, RgnPopExcept,
RgnIs1ContainedBy2, RgnIs1DominatedBy2), the rest diff (not tuned). Sizes are within ~10% except RgnCleanupTransfer
(816 vs 1234 bytes: the switch-case and EH-marker paths are written through two shared helpers) and
RgnCreateRegionTree (+110).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/rgn.c src/c2/bitvect.c --all-internal

Types, prototypes, globals and the REGION/BLOCK/TUPLE raw-offset accessors rgn.c needs are in the "local declarations"
block at the top of rgn.c, each marked with the header it belongs in. No shared header was edited.

Notes
- RgnMakeRegion(kind, tuple, num, parent): parent in eax, the other three on the stack; REGION+0 is the running number of
  the region among its kind (try/catch/filter/except/finally counters in RgnCreateRegionTree), REGION+8 the opening tuple
  (il.h calls them begin/end).
- RgnCreateRegionTree was read from the disassembly (Ghidra's switch tables were wrong): opcode table 0x2cf..0x2e1,
  second table 0x2c3..0x2e1 for the tuples that keep their region.
- Guesses: the register arguments of the RgnBacktrack* helpers (label ecx, instr edi), TupMakeBranch's arguments in
  RgnCleanupTransfer / RgnCleanupNewStates (opcode 0x2c8 OPLEAVE, target label tuple), TupReplaceSwitchCaseTarget's
  arguments, the TSWITCH flag byte at +0x3c (bit 1 = cases kept in a side list), the EH info record layouts
  (state range at +0x10/+0x18, handler list at +0x20, flags at +0x48), RgnBacktrackFromInstrForRgnTup re-reads the
  original tuple's link at the loop bottom as the disassembly does.
- RgnPopTry/RgnPopFinally/RgnPopExcept take their register arguments as read: t in edx / eax / eax.

| VA | bytes | status | function |
|---|---|---|---|
| 10bdcd90 | 103 | diff (aligned 107, ours 147 bytes) | RgnMakeRegion |
| 10bdce00 | 57 | diff (aligned 40, ours 57 bytes) | RgnPushRegionChild |
| 10bdce40 | 75 | diff (aligned 15, ours 75 bytes) | RgnCreateAndPushTry |
| 10bdce90 | 75 | MATCH | RgnPopTry |
| 10bdcee0 | 79 | MATCH | RgnPopExcept |
| 10bdcf30 | 111 | diff (aligned 41, ours 119 bytes) | RgnPopFinally |
| 10bdcfa0 | 91 | diff (aligned 26, ours 91 bytes) | RgnCreateAndPushRoot |
| 10bdd000 | 971 | diff (aligned 1003, ours 1079 bytes) | RgnCreateRegionTree |
| 10bdd3d0 | 78 | MATCH | RgnIs1ContainedBy2 |
| 10bdd420 | 32 | MATCH | RgnIs1DominatedBy2 |
| 10bdd440 | 904 | diff (aligned 752, ours 704 bytes) | RgnPropagateRegionsThruFlowGraph |
| 10bdd7d0 | 289 | diff (aligned 278, ours 293 bytes) | RgnPropagateRegionInfo |
| 10bdd900 | 98 | diff (aligned 14, ours 96 bytes) | RgnBacktrackFromLabelForRgnTup |
| 10bdd970 | 112 | diff (aligned 22, ours 114 bytes) | RgnBacktrackFromInstrForRgnTup |
| 10bdd9e0 | 401 | diff (aligned 297, ours 384 bytes) | RgnCleanupInitialEh |
| 10bddb80 | 1234 | diff (aligned 869, ours 816 bytes) | RgnCleanupTransfer |
| 10bde060 | 267 | diff (aligned 67, ours 267 bytes) | RgnCleanupNewStatesHelper |
| 10bde170 | 278 | diff (aligned 148, ours 256 bytes) | RgnCleanupNewStates |
| 10bde290 | 164 | diff (aligned 131, ours 160 bytes) | RgnTranslateTry |
| 10bde340 | 98 | diff (aligned 82, ours 102 bytes) | RgnTranslateFilter |
| 10bde3b0 | 72 | diff (aligned 34, ours 82 bytes) | RgnTranslateExcept |
| 10bde400 | 767 | diff (aligned 756, ours 902 bytes) | RgnRemoveOpleave |
