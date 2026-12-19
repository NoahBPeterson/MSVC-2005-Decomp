# ehgen.obj (C++ EH code generation) (src/c2/ehgen.c)

First draft: every function written from the Ghidra C and the disassembly, in original address order, and compiling.
**0 MATCH of 23** (first draft; no byte-matching effort). Workflow: docs/c2/decomp.md.

## Build

    python3 tools/ltcg.py c2.dll src/c2/ehgen.c src/c2/bitvect.c --all-internal

Output of the last run: work/decomp/ehgen_parts/ltcg.txt.

## Status (aligned = instruction-level diff, lower is closer)

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10c265b0 | @EhgStartupEhCodegen@4 | 80 | 48 diff  aligned 88 |
| 10c26600 | @EhgInitEHDataSegment@0 | 83 | 11 diff  aligned 23 |
| 10c26660 | @build_ehtext_segm@4 | 121 | 157 diff  aligned 146 |
| 10c266e0 | @EhgSetFuncletStackLevels@8 | 133 | 317 diff  aligned 271 |
| 10c26770 | @EhgSetOprStackLevels@8 | 112 | 38 diff  aligned 62 |
| 10c267e0 | @gen_ehentry@12 | 1070 | 765 diff  aligned 1384 |
| 10c26c10 | @gen_ehPrologCall@12 | 1066 | 763 diff  aligned 1031 |
| 10c27040 | @gen_ehEpilogCall@4 | 202 | 134 diff  aligned 249 |
| 10c27110 | @gen_ehexit@4 | 251 | 213 diff  aligned 254 |
| 10c27210 | @gen_ehtrycatch@4 | 163 | 113 diff  aligned 155 |
| 10c272c0 | @EhGenerateCookieCheck@12 | 1070 | 799 diff  aligned 1409 |
| 10c276f0 | @cxxeh_setjmp@16 | 518 | 456 diff  aligned 649 |
| 10c27900 | @EhgRegisterFuncinfo@4 | 869 | 740 diff  aligned 914 |
| 10c27c70 | @EhgIpToStateMap@8 | 116 | 70 diff  aligned 101 |
| 10c27cf0 | @EhgStateUpdateDst@4 | 54 | 43 diff  aligned 38 |
| 10c27d30 | @EhgUpdateEhState@16 | 450 | 360 diff  aligned 422 |
| 10c27f00 | @EhgInsertEHAlignInstr@8 | 223 | 169 diff  aligned 202 |
| 10c27fe0 | @EhgCheckFuncletForParamRef@4 | 48 | 29 diff  aligned 2 |
| 10c28010 | @EhgAddEHAlignCodeFunclet@4 | 200 | 150 diff  aligned 78 |
| 10c280e0 | @EhgAddEHAlignCode@4 | 256 | 194 diff  aligned 173 |
| 10c281e0 | @EhGetSehField@0 | 59 | 49 diff  aligned 37 |
| 10c28220 | @EhgMdPostProcessSEH@4 | 668 | 507 diff  aligned 685 |
| 10c284c0 | @EhRemoveExceptNodes@4 | 506 | 413 diff  aligned 485 |

## Notes

- gen_sehEpilogCall shares VA 0x10c27040 with gen_ehEpilogCall (identical code, folded by the linker): one body, so 23 bodies
  cover the 24 functions.
- Local declarations (types, globals, prototypes) are at the top of ehgen.c under "local declarations: to merge into the shared
  headers". Several global VAs were not read (EbpAdj, Synchronous_EH, RegAttrib, RegUsed, EHDataSeg).
- Guessed from Ghidra gaps (all marked [I] in the source): the operands of the "mov fs:[0], esp" in gen_ehentry, the argument of
  TupMakeUserAddr/libentry in cxxeh_setjmp and EhgRegisterFuncinfo, the SEH intrinsic rewrite in EhgMdPostProcessSEH.
- EhgSetOprStackLevels is (TUPLE*, FUNC*) as in the 14.00 code; c2sigs lists the 15.00 order (FUNC*, TUPLE*).
- EhgUpdateEhState keeps c2.h's 4-argument declaration; the 14.00 code reads a fifth value (ecx = state, then three stack args).
