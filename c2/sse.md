# sse.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/sse.c: all 20 functions of sse.obj written and compiling; 2 MATCH (SseMarkXfyTup,
SseElimIntrinConverts), the rest diff (not tuned). Sizes are within ~10% except SseTypeExpr (1120 vs 1391 bytes, 513 vs
331 insns: the original shares its state updates), SseDoXfyTup (+80) and SseFloatToXmm (+85, the original inlines
freemem with the kind in edi).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/sse.c src/c2/bitvect.c --all-internal

Types (EXPRTREE, EXPRTUP, SSESYMUSE, XNODE), prototypes, globals (ExprList, NumToExpr, SymList) and the raw-offset
accessors sse.c needs are in the "local declarations" block at the top of sse.c, each marked with the header it belongs
in. No shared header was edited.

Notes
- Tree state in EXPRTREE.state: 0 undecided, 1 keep x87, 2 convert, 3 forced x87. Tuple +0x1c is the per-tuple "convert"
  mark (+0x1d "candidate"). XMM type class is 0xe000 (floats) / 0xf000 (ints), x87 float class 0x5000.
- Guesses: the second argument of TupAppendSrc in SsePeep (b), the eax flag argument of SseXfyExpr called from
  SseXfyCheckUses (0), TupFindUseSym's third argument in SseElimOneIntrinConverts and SseDoXfyTup, the LoXmmChainLegalSrc
  second operand in SseTypeExpr, which node field of SYM (+0x38/+0x3c) SseInlXfy walks, the SseTypeExpr 0x2cc intrinsic
  branches (read from the Ghidra switch; the 0xc4/0xe8 pair shares one tail).
- SseGetLibmFuncName: the libm sse2 name table is a switch on the intrinsic number (21 entries).

| VA | bytes | status | function |
|---|---|---|---|
| 10c654d0 | 233 | diff (aligned 160, ours 318 bytes) | SseFloatToXmm |
| 10c655c0 | 272 | diff (aligned 119, ours 276 bytes) | SseInitTup |
| 10c656d0 | 304 | diff (aligned 120, ours 288 bytes) | SseBuildExprList |
| 10c65800 | 235 | diff (aligned 37, ours 245 bytes) | SseExprSearch |
| 10c658f0 | 174 | diff (aligned 58, ours 160 bytes) | SseFindNearbyMix |
| 10c659a0 | 168 | MATCH | SseMarkXfyTup |
| 10c65a50 | 414 | diff (aligned 442, ours 493 bytes) | SseDoXfyTup |
| 10c65bf0 | 47 | diff (aligned 38, ours 47 bytes) | SseXfyTup |
| 10c65c20 | 103 | diff (aligned 94, ours 103 bytes) | SseRetypeOpr |
| 10c65c90 | 248 | diff (aligned 172, ours 240 bytes) | SseInsertConvert |
| 10c65d90 | 152 | diff (aligned 41, ours 152 bytes) | SseAddSym |
| 10c65e30 | 495 | diff (aligned 259, ours 503 bytes) | SsePeep |
| 10c66020 | 1391 | diff (aligned 1413, ours 1120 bytes) | SseTypeExpr |
| 10c66590 | 657 | diff (aligned 453, ours 656 bytes) | SseXfyCheckUses |
| 10c66830 | 76 | diff (aligned 22, ours 76 bytes) | SseInlXfy |
| 10c66880 | 585 | diff (aligned 143, ours 585 bytes) | SseGetLibmFuncName |
| 10c66ad0 | 68 | diff (aligned 42, ours 64 bytes) | SseXfyExpr |
| 10c66b20 | 76 | diff (aligned 71, ours 118 bytes) | SseExprFloatToXmm |
| 10c66b70 | 51 | MATCH | SseElimIntrinConverts |
| 10c66bb0 | 386 | diff (aligned 176, ours 384 bytes) | SseElimOneIntrinConverts |
