# atrees.obj: status

`src/c1/atrees.cpp` holds all 13 functions of c1.dll's atrees.obj (0x10a6c0f0 to 0x10a6cd8a): the inline assembler's operand trees: constant folding, scale/segment/offset operators, register and symbol nodes.

**13 of 13 written and compiling; 1 of 13 rows MATCH.** First draft: written from Ghidra's C and the disassembly, field
names are ours; nothing is tuned. The class/struct/global/prototype declarations the module needs are in the "local
declarations" block at the top of the .cpp (to merge into c1.h; the shared headers were not touched).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/atrees.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1atrees
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a6c0f0 | 677 | diff (560 of 677 bytes) | ?AsmConstOp@@YIPAUs_atree@@FPAU1@0@Z |
| 10a6c3a0 | 50 | diff (48 of 50 bytes) | ?AsmScaleLog2@@YIIK@Z |
| 10a6c3e0 | 200 | diff (206 of 200 bytes) | ?AsmScaleOp@@YIPAUs_atree@@FPAU1@0@Z |
| 10a6c4b0 | 290 | diff (256 of 290 bytes) | ?AsmOp@@YIPAUs_atree@@FPAU1@0@Z |
| 10a6c5e0 | 191 | diff (191 of 191 bytes) | ?AsmConstUnOp@@YIPAUs_atree@@FPAU1@@Z |
| 10a6c6a0 | 27 | MATCH | ?AsmConstVal@@YIPAUs_atree@@J@Z |
| 10a6c6c0 | 448 | diff (448 of 448 bytes) | ?AsmSymbol@@YIPAUs_atree@@PAUId_t@@@Z |
| 10a6c880 | 139 | diff (139 of 139 bytes) | ?AsmColonOpr@@YIPAUs_atree@@FPAU1@@Z |
| 10a6c910 | 90 | diff (90 of 90 bytes) | ?AsmSegOpr@@YIPAUs_atree@@PAU1@@Z |
| 10a6c970 | 122 | diff (122 of 122 bytes) | ?AsmOffsetOpr@@YIPAUs_atree@@PAU1@@Z |
| 10a6c9f0 | 431 | diff (431 of 431 bytes) | ?AsmRegBase@@YIPAUs_atree@@F@Z |
| 10a6cba0 | 211 | diff (350 of 211 bytes) | ?Register@@YIPAUs_atree@@F@Z |
| 10a6cc80 | 266 | diff (208 of 266 bytes) | ?FloatReg@@YIPAUs_atree@@FJ@Z |

## Notes

- `AsmConstOp` switches on a byte table (ops 1..25) in the original; the source keeps that table (kConstKind). `AsmOp`'s
  table covers ops 18..35 (0 add, 1 subtract); the source tests op == 23 for subtract.
- `Register` is 350 bytes against 211: LTCG inlines AsmRegBase and FloatReg here, the original keeps them out of line.
