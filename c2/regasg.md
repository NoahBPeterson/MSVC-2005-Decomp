# regasg.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/regasg.c: all 14 functions of regasg.obj written and compiling; 3 MATCH, the rest diff (not tuned;
sizes are within 10-25% of the original, so the structure is right).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/regasg.c src/c2/bitvect.c --all-internal

Types, globals (RegMap 0x10d0fd10, BvConflicts 0x10d0fba0, RegUsed, IntPhysRegs, cursors, RegAttrib 0x10cec9c0 ...),
SYM+0x30/+0x38 accessors (SYM_PREF, SYM_COST) and the prototypes the shared headers lack are in the "local
declarations" block at the top of regasg.c, each marked with the header it belongs in. No shared header was edited.

Notes
- RegFindInDstList / RegFindInSrcList return the found leaf (c2sigs: TUPLE*); regalloc.h declares them `int`, so they
  are defined with that and cast.
- RegRewriteBLTAppears takes the SYM in eax in 14.00 (c2sigs lists TUPLE*, SYM*); declared (SYM*, TUPLE*).
- RegSpill, RegFixConflict argument roles were read from the disassembly: RegSpill(r, cur, use): store r before cur,
  reload before use. RegFixConflict(t, r).
- The "alias" lookup (sub-register SYM of RegSym[r] by size and offset), inlined at 6 sites, is the static helper RegAlias.
- Guesses: CmdGetStartPos types for the EnC cursor reset (0x1004 / 0xc008 / 0xd010), CmdSubCost/CmdLoadCost argument
  (the SK_COMPLEX sym), TyCompatible argument order in the preference rules.
- RegBuildGlobalConflict's block weight shift: PogoCountSegment[] (0x10d0fee0, i64 thresholds) under -pogo, else BLOCK.f17e.

| VA | bytes | status | function |
|---|---|---|---|
| 10bda210 | 643 | diff (aligned 358) | RegSimpleAssignBody |
| 10bda4a0 | 281 | diff (aligned 167) | RegAssignSrcs |
| 10bda5c0 | 497 | diff (aligned 290) | RegAssignDsts |
| 10bda7c0 | 1229 | diff (aligned 1105) | RegAssign |
| 10bdac90 | 41 | MATCH | RegAssigned |
| 10bdacc0 | 163 | diff (aligned 165) | RegFindPhysRegUse |
| 10bdad70 | 1031 | diff (aligned 983; ours 736 bytes) | RegSpill |
| 10bdb180 | 137 | diff (aligned 20 of 135) | RegRewriteBLTAppears |
| 10bdb210 | 33 | MATCH | RegFindInDstList |
| 10bdb240 | 33 | MATCH | RegFindInSrcList |
| 10bdb270 | 1965 | diff (aligned 1937) | RegBuildConflict |
| 10bdba20 | 3599 | diff (aligned 3885) | RegBuildGlobalConflict |
| 10bdc830 | 176 | diff (aligned 125) | RegResetRegMap |
| 10bdc8e0 | 1198 | diff (aligned 1028) | RegFixConflict |
