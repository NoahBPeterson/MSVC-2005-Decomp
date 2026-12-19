# finlower.obj (src/c2/finlower.c)

First draft, all 22 functions written (c2.dll cl 14.00.50727.762). All compile; 1 MATCH (LoFinalTupIsCommutative).

Build: `python3 tools/ltcg.py c2.dll src/c2/finlower.c src/c2/bitvect.c --all-internal`

Local declarations (prototypes of other modules, `T_*` tuple shorthand, FUNC +0x70 overlay) are in the block at the top of finlower.c, each naming the header it belongs in. Register numbers are RegSym[] indices (2 ecx, 4 frame reg, 5 esp, 0x2f/0x30 st0/st1, 0x75 flags).

Inferred (not certain): the exact TupMakeUnary/TupMakeBinary arguments in several LoFinalLower arms (mov [mem],0 -> and, lea forms, the 0x108/0x5d x87 compare folds), what `pend` (the SYM of a pending flags temp) means, which constants LoFinalSahfOpt builds (read from the jump tables), and 0x63/0x60 x87 peep arms.

| VA | function | status |
|---|---|---|
| 10c286c0 | LoFinalLeftShiftToAdd | diff |
| 10c286f0 | LoFinishFinalLower | diff (aligned 617, ours 560 bytes vs 637) |
| 10c28970 | LoFinalLower | diff (ours 8110 bytes vs 7530) |
| 10c2a6e0 | LoFinalLEAtoMOV | diff (aligned 30) |
| 10c2a750 | TrySignBitTestPeep | diff |
| 10c2a850 | LoFinalSahfOpt | diff |
| 10c2a9d0 | LoFinalAddToIncOpt | diff |
| 10c2aa60 | LoFinalIncDecOpt | diff |
| 10c2ad80 | LoShortenLogicalInstrSize | diff |
| 10c2af30 | LoRewriteOpscale | diff |
| 10c2afb0 | LoRewriteEBPOpindexed | diff |
| 10c2b040 | LoFinalTupIsCommutative | MATCH |
| 10c2b110 | LoFinalNoopInst | diff |
| 10c2b190 | LfTryAnd0ToXorPeep | diff |
| 10c2b1d0 | LoFinalStackOpt | diff (ours 1328 bytes vs 1353) |
| 10c2b720 | LoFixStackIndir | diff (aligned 80) |
| 10c2b770 | LoLegalCMOV | diff |
| 10c2b7b0 | LoTupElseDefs | diff |
| 10c2b870 | LoConvertCMOVBlock | diff |
| 10c2b980 | LoTryCMOVBlock | diff |
| 10c2bcc0 | LoFinalSHLtoADD | diff |
| 10c2bd40 | loFixImplicitFCW | diff |
