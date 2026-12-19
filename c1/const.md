# const.obj: status

`src/c1/const.cpp` holds the 21 functions of c1.dll's const.obj (0x10a230e0 to 0x10a246b1, 5,421 bytes): building
integer / real / string-literal constant trees, the constant folder for binary operators (`crush_bcons` and its worker,
64-bit integer arithmetic with overflow warnings, or `float_op` for reals through the `__FM*` runtime), and a few
Type_t / s_tree predicates. First draft from Ghidra's C and the disassembly; field names are ours. Local declarations
(Type_t, s_tree, u_value, s_realt, s_string, PchS_s / PchC_s fields) are at the top of the .cpp, to merge into c1.h.

**21 of 21 written and compiling; 1 row MATCH** (BuildBigInt).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/const.cpp --all-internal --flags "/O2 /MD /Gy /Gr /TP"
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a230e0 | 176 | diff (160 bytes) | ValueSize |
| 10a23190 | 153 | diff (153 bytes) | create_type_for_string_constant |
| 10a23230 | 201 | diff (219 bytes) | build_const |
| 10a23300 | 148 | diff | BuildBigIntNoTTZero |
| 10a233a0 | 33 | MATCH | BuildBigInt |
| 10a233d0 | 100 | diff | BuildSizetInt |
| 10a23440 | 82 | diff | BuildCintNoTTZero |
| 10a234a0 | 17 | diff (LTCG inlined BuildCintNoTTZero) | BuildCint |
| 10a234c0 | 47 | diff | finish_constant(s_tree*, Type_t const*, __int64) |
| 10a234f0 | 76 | diff | finish_constant(..., s_realt&) |
| 10a23540 | 35 | diff | crush_bcons |
| 10a23570 | 2946 | diff (2816 bytes) | crush_bcons_worker |
| 10a24100 | 121 | diff | crush_bcons_strlit_ne_null |
| 10a24180 | 956 | diff (848 bytes) | float_op |
| 10a24540 | 54 | diff | newreal |
| 10a24580 | 79 | diff | copy_real_with_life |
| 10a245d0 | 39 | diff (register) | s_tree::TypeIsPointer |
| 10a24600 | 28 | diff (register) | Type_t::isDataAddress |
| 10a24620 | 44 | diff (register) | Type_t::isBasedPointerToData |
| 10a24650 | 36 | diff (register) | Type_t::isPointer |
| 10a24680 | 50 | diff | Type_t::createType |

## Notes

- finish_constant's first stack argument is the operator node (its `m_op` is copied to the new constant's +2 word);
  the type goes in edi and the value is the 8-byte `C_value` it stores (a real constant keeps a pointer to an
  `s_realt` in the low word). float_op takes (node ecx, left edx, right esi).
- crush_bcons_worker is reconstructed from Ghidra's C (heavily garbled) and the disassembly of the callers: the
  operand order `(node, right, left)` is the original's; result sizing (resSize / unsignedRes / the 0x14 type check) is
  the least certain part, as are the `ovachk/ovschk/ovmchk` argument lists. Comparison and logical ops give an `int`
  result (PchS +0x94); shifts take the node's type.
- The `__FM*` real-number runtime and `IntToReal` (0x10a1d7c0) are declared as plain externs; the original calls
  them with register arguments.
- Uncertain: PchS_s field names (+0x88/0x8c/0x90 real types for float_op), `s_realt` layout (12 bytes), the
  `s_string` layout (length word at +4, flag byte at +6).
