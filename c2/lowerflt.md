# lowerflt.obj: status

`src/c2/lowerflt.c` holds all 23 functions of c2.dll's lowerflt.obj (0x10c4b7b0 to 0x10c4fc66, 17,433 bytes): the x87 floating
point lowering (`LowerFloat`, `float_intrin`, the Fpstack model with spill, fcomi compares, float<->int converts and the
inline ftol). It is the -QImapX87-off path, not the default one (see docs/c2/x87.md).

First draft written from Ghidra's C and the disassembly: **all 23 written and compiling; 1 MATCH** (LfFPNeedSrc1AtST1). No shared
header was edited; the accessor macros, x87 opcode enum, ST0/ST1/ST2 aliases, FP_ALLOC_DST and the externs sit in the
`local declarations: to merge into the shared headers` block at the top of the .c. `LfFpOpcode` is a static helper that
folds the scan of the IL-to-x87 table (0x10ce2c88), which the original inlines.

Unverified spots (marked in the code): the uint64 -> float sequence's TupMake* arguments, the 0x60/0x61 hardintrin operand
registers, the MdmParamNum argument mapping in FindFltMov, the meaning of inum 0xe6 in the guarded intrinsic group, and the
SbvClrBit operand in the OPCALL xmm-return path. LoInlineFtol and FindFltMov are the least certain transcriptions.

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/lowerflt.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | function | status |
|---|---|---|---|
| 10c4b7b0 | 32 | LfInumToOp | diff (36 aligned) |
| 10c4b7d0 | 265 | force_src1_to_st0 | diff (183 aligned) |
| 10c4b8e0 | 92 | spill_fp_stack | diff (52 aligned) |
| 10c4b940 | 514 | spill_fp_stackreg | diff (531 aligned) |
| 10c4bb50 | 588 | handle_binary_fp | diff (387 aligned) |
| 10c4bda0 | 6920 | LowerFloat | diff (10739 aligned) |
| 10c4d8b0 | 2879 | float_intrin | diff (3130 aligned) |
| 10c4e3f0 | 731 | FindFltMov | diff (1121 aligned) |
| 10c4e6d0 | 1793 | LoInlineFtol | diff (2863 aligned) |
| 10c4ede0 | 62 | IsFloatConstant | diff (11 aligned) |
| 10c4ee20 | 424 | ConvertFltMovToIntMov | diff (266 aligned) |
| 10c4efd0 | 105 | float_const_to_int_const | diff (90 aligned) |
| 10c4f040 | 119 | LfMakeFxch | diff (81 aligned) |
| 10c4f0c0 | 121 | intrin_opcode | diff (87 aligned) |
| 10c4f140 | 107 | LfAllocAndDefST0 | diff (59 aligned) |
| 10c4f1b0 | 182 | pop_st0 | diff (166 aligned) |
| 10c4f270 | 89 | LfFindPrevFPOpInBlock | diff (10 aligned) |
| 10c4f2d0 | 479 | LfFPCanonicalFormSrc | diff (196 aligned) |
| 10c4f4b0 | 289 | LfFPCanonicalFormDst | diff (318 aligned) |
| 10c4f5e0 | 163 | LfFPNeedSrc1AtST1 | MATCH |
| 10c4f690 | 408 | LfFPRegsPressure | diff (34 aligned) |
| 10c4f830 | 776 | EmitFcomiCompare | diff (708 aligned) |
| 10c4fb40 | 295 | LoFltUseSdsuCC | diff (165 aligned) |
