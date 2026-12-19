# peeps.obj (src/c2/peeps.c)

First draft, all 14 functions written (c2.dll cl 14.00.50727.762). All compile; 1 MATCH (PpSafeMove).

Build: `python3 tools/ltcg.py c2.dll src/c2/peeps.c src/c2/bitvect.c --all-internal`

Local declarations (tuple/leaf accessor macros, opcode and RegSym numbers, prototypes of other modules and of peeps.obj itself) are in the block at the top of peeps.c, each naming the header it belongs in.

Inferred (not certain): the register numbers passed to TupFindDstRegInterf/TupFindSrcRegInterf (0x75 flags, 0x76, 0x7f), the unsigned-condition arms of PpExtraCompare (read from the jump table at 0x10c5c968: ULT never, UGT -> NE, ULE -> EQ, UGE always), the argument lists of PpCallRetToJmpHelper and of the TupMakeBranch(0x10, ...) call, the stack-argument shuffle in the middle of PpCallRetToJmp. CCSetUse is much smaller than the original (192 vs 297 insns): its opcode switch has more arms than were recovered.

| VA | function | status |
|---|---|---|
| 10c5b790 | CCSetUse | diff (ours 704 bytes vs 737) |
| 10c5ba80 | Peeps | diff (ours 1330 bytes vs 1266) |
| 10c5bf80 | PpMovProp | diff |
| 10c5c070 | PpSafeSrc | diff (aligned 80) |
| 10c5c0e0 | PpSafeMove | MATCH |
| 10c5c110 | PpExtraCompare | diff |
| 10c5c980 | CCPChangeCC | diff (aligned 32) |
| 10c5c9f0 | CCPTupCondcode | diff |
| 10c5cba0 | PpCanShortenTest | diff |
| 10c5cc20 | PpTestFold | diff |
| 10c5cef0 | PpCallRetToJmp | diff |
| 10c5d6f0 | PpCallTupleReferencesStack | diff |
| 10c5d7f0 | PpCallRetToJmpHelper | diff |
| 10c5db10 | PpLookForLocalRefs | diff |
