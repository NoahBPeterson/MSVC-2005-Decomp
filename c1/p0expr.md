# p0expr.obj: status

`src/c1/p0expr.cpp` holds all 18 functions of c1.dll's p0expr.obj (0x10a01020 to 0x10a01d90): the preprocessor's #if/#elif constant-expression evaluator (recursive descent plus p0eval's 64-bit folding).

**18 of 18 written and compiling; 0 of 18 rows MATCH.** First draft: written from Ghidra's C and the disassembly, field
names are ours; nothing is tuned. The class/struct/global/prototype declarations the module needs are in the "local
declarations" block at the top of the .cpp (to merge into c1.h; the shared headers were not touched).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/p0expr.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1p0expr
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a01020 | 336 | diff (610 of 336 bytes) | ?nextis@@YIHW4e_token_t@@@Z |
| 10a01170 | 1473 | diff (1562 of 1473 bytes) | ?p0eval@@YIPAUs_tree0@@W4e_token_t@@PAU1@1@Z |
| 10a01740 | 134 | diff (200 of 134 bytes) | ?do_constexpr@@YI_JXZ |
| 10a017d0 | 80 | diff (80 of 80 bytes) | ?constexpr@@YIPAUs_tree0@@XZ |
| 10a01820 | 86 | diff (93 of 86 bytes) | ?orelse@@YIPAUs_tree0@@XZ |
| 10a01880 | 86 | diff (93 of 86 bytes) | ?andif@@YIPAUs_tree0@@XZ |
| 10a018e0 | 96 | diff (109 of 96 bytes) | ?or@@YIPAUs_tree0@@XZ |
| 10a01940 | 52 | diff (67 of 52 bytes) | ?xor@@YIPAUs_tree0@@XZ |
| 10a01980 | 130 | diff (130 of 130 bytes) | ?and@@YIPAUs_tree0@@XZ |
| 10a01a10 | 82 | diff (96 of 82 bytes) | ?eqset@@YIPAUs_tree0@@XZ |
| 10a01a70 | 144 | diff (170 of 144 bytes) | ?relation@@YIPAUs_tree0@@XZ |
| 10a01b00 | 78 | diff (90 of 78 bytes) | ?shift@@YIPAUs_tree0@@XZ |
| 10a01b50 | 66 | diff (78 of 66 bytes) | ?plus@@YIPAUs_tree0@@XZ |
| 10a01ba0 | 93 | diff (106 of 93 bytes) | ?mult@@YIPAUs_tree0@@XZ |
| 10a01c00 | 129 | diff (128 of 129 bytes) | ?prim@@YIPAUs_tree0@@XZ |
| 10a01c90 | 167 | diff (226 of 167 bytes) | ?constant@@YIPAUs_tree0@@XZ |
| 10a01d40 | 46 | defined in c1.h (inline in the class; diff, 45 of 46 bytes) | ?AllocEven@VirtualHeap@@QAEPAXI@Z |
| 10a01d70 | 24 | diff (24 of 24 bytes) | ?freemem@@YIXW4lifetime_e@@@Z |

## Notes

- `p0eval(op, a, b)`: the mangled name's parameter order is (op, a, b); LTCG passes b in ecx, a (also the result) in esi
  and op on the stack. A unary operator passes b = 0. The original switches on a byte table indexed by the token number;
  the source switches on the token directly.
- `VirtualHeap::AllocEven` (0x10a01d40) is defined in the shared header; its out-of-line copy lands in this obj.
