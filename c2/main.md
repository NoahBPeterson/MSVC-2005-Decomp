# main.obj (src/c2/main.c)

c2.dll's driver (F:\SP\vctools\compiler\utc\src\P2\main.c): 31 functions, 0x10c05620..0x10c0804b, 10,594 bytes.
First draft: all 31 written in original address order and compiling; **1 MATCH**. Written from the disassembly and Ghidra C; sizes of the dop2_* phases are within a few percent of the original. Not tuned.

## Build

    python3 tools/ltcg.py c2.dll src/c2/main.c src/c2/bitvect.c --all-internal

Output of the run: work/decomp/main_parts/out1.txt (run with C2_BOX=0 when the build box hangs).

## Notes

- Shared headers not edited: every new global and prototype is in the block headed "local declarations: to merge into the shared headers" in main.c (about 170 callee prototypes from tools/c2sigs.py are in a second block).
- SEH: the real functions wrap MainInit/MainCont/MainEnd/MainFinal in __try/__except(ExceptFilter) -> ExceptHandler. The 14.00 linker crashes (LNK1000, BuildImage) on an /LTCG probe holding __try, so main.c checks the plain-call form; define C2_REAL_SEH for the real one. That is why MainInit, MainCont, MainEnd and MainFinal differ in size (no SEH prolog / scope table).
- Unknown extra arguments of callees (OptFuncExpr, Schedule, MscProcessParams, FgDFOReorderLoopRecog, LateGlobalOptimize, FgDoLateFlowOpts, preprocess_EH, CxxEH_canons, postprocess_CxxEH) are passed as 0.
- Global names/types marked [I] in the local block are inferred; the suffix string for the IL_GL stream in MainContReal ("gl") is a guess.
- IlOpen takes (suffix, map) in registers (ecx, edx); 15.00's c2sigs name order is the reverse.

## Per function (ltcg.py result)

| VA | bytes | result | function |
|---|---|---|---|
| 10c05620 | 37 | MATCH | @GetDllName@8 |
| 10c05650 | 331 | diff (176 diff  aligned 18  (ours 332 bytes, 77 vs 77 insns)) | @ExceptFilter@8 |
| 10c057a0 | 205 | diff (160 diff  aligned 93  (ours 226 bytes, 55 vs 58 insns)) | @ExceptHandler@8 |
| 10c05870 | 66 | diff (55 diff  aligned 30  (ours 92 bytes, 14 vs 19 insns)) | _CallMain |
| 10c058c0 | 464 | diff (303 diff  aligned 431  (ours 272 bytes, 114 vs 65 insns)) | @MainInit@8 |
| 10c05a90 | 422 | diff (217 diff  aligned 194  (ours 436 bytes, 108 vs 110 insns)) | @MainContReal@0 |
| 10c05c40 | 130 | diff (122 diff  aligned 136  (ours 16 bytes, 44 vs 12 insns)) | @MainCont@0 |
| 10c05cd0 | 247 | diff (172 diff  aligned 196  (ours 144 bytes, 73 vs 38 insns)) | @MainEnd@0 |
| 10c05dd0 | 158 | diff (143 diff  aligned 126  (ours 32 bytes, 51 vs 9 insns)) | @MainFinal@0 |
| 10c05e70 | 305 | diff (184 diff  aligned 466  (ours 304 bytes, 92 vs 94 insns)) | @read_globsym@0 |
| 10c05fb0 | 1217 | diff (530 diff  aligned 991  (ours 1200 bytes, 314 vs 304 insns)) | @dop2@0 |
| 10c06480 | 184 | diff (106 diff  aligned 66  (ours 192 bytes, 51 vs 52 insns)) | @ReadFunction@4 |
| 10c06540 | 302 | diff (159 diff  aligned 59  (ours 302 bytes, 78 vs 81 insns)) | @EmitFunction@4 |
| 10c06670 | 539 | diff (284 diff  aligned 393  (ours 547 bytes, 136 vs 137 insns)) | @dop2_GetInitialTuples@0 |
| 10c06890 | 1060 | diff (544 diff  aligned 853  (ours 1078 bytes, 268 vs 255 insns)) | @dop2_InitialOptsAndSetup@4 |
| 10c06cc0 | 734 | diff (302 diff  aligned 449  (ours 734 bytes, 181 vs 168 insns)) | @dop2_PreLowerGlobalOpts@4 |
| 10c06fa0 | 774 | diff (353 diff  aligned 573  (ours 774 bytes, 201 vs 188 insns)) | @dop2_Codegen@4 |
| 10c072b0 | 152 | diff (91 diff  aligned 113  (ours 144 bytes, 48 vs 39 insns)) | @dop2_PostLowerPreRegAllocGlobalOpts@4 |
| 10c07350 | 173 | diff (69 diff  aligned 120  (ours 173 bytes, 46 vs 42 insns)) | @dop2_GlobalRegAlloc@4 |
| 10c07400 | 546 | diff (227 diff  aligned 133  (ours 544 bytes, 133 vs 134 insns)) | @dop2_CodegenUpdate@4 |
| 10c07630 | 86 | diff (28 diff  aligned 6  (ours 87 bytes, 23 vs 23 insns)) | @dop2_PostCodegenFlowOpts@4 |
| 10c07690 | 236 | diff (120 diff  aligned 56  (ours 246 bytes, 62 vs 63 insns)) | @dop2_CodegenFinish@4 |
| 10c07780 | 194 | diff (71 diff  aligned 140  (ours 192 bytes, 50 vs 49 insns)) | @dop2_FinalFlowOpts@4 |
| 10c07850 | 332 | diff (112 diff  aligned 193  (ours 334 bytes, 82 vs 79 insns)) | @dop2_PreEncode@4 |
| 10c079a0 | 184 | diff (102 diff  aligned 111  (ours 184 bytes, 48 vs 46 insns)) | @dop2_EncodeAndRelated@4 |
| 10c07a60 | 213 | diff (91 diff  aligned 178  (ours 219 bytes, 47 vs 45 insns)) | @startproc@0 |
| 10c07b40 | 487 | diff (55 diff  aligned 87  (ours 464 bytes, 92 vs 102 insns)) | @endproc@0 |
| 10c07d30 | 512 | diff (382 diff  aligned 456  (ours 638 bytes, 137 vs 184 insns)) | _ExitCleanup |
| 10c07f30 | 79 | diff (53 diff  aligned 28  (ours 79 bytes, 25 vs 28 insns)) | @ExitP2@4 |
| 10c07f80 | 132 | diff (92 diff  aligned 54  (ours 128 bytes, 46 vs 42 insns)) | @IlOpen@8 |
| 10c08010 | 93 | diff (29 diff  aligned 55  (ours 80 bytes, 22 vs 20 insns)) | @IlClose@4 |
