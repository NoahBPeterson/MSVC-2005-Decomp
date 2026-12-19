# code.obj: status

`src/c2/code.c` holds all 7 functions of c2.dll's code.obj (0x10c20fb0 to 0x10c22eac, 7,872 bytes), in address order: the x86 instruction encoder: decode turns one instruction tuple into machine-code bytes at Cp, csize measures it, ea/get_mod/immed/immedcall/value emit the modrm, displacement and immediate parts. First draft: every function is
written from the disassembly and Ghidra C and compiles; nothing is tuned beyond that. Register-level details
(which operand is checked, call arguments) were read from the disassembly where Ghidra's output was ambiguous,
but several bodies are reconstructions and may differ from the original in small conditions.

**7 of 7 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/code.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10c20fb0 | 83 | diff (8 diff aligned) | csize |
| 10c21010 | 5990 | diff (6303 diff aligned) | decode |
| 10c22780 | 584 | diff (588 diff aligned) | ea |
| 10c229d0 | 228 | diff (143 diff aligned) | get_mod |
| 10c22ac0 | 804 | diff (1030 diff aligned) | immed |
| 10c22df0 | 107 | diff (123 diff aligned) | immedcall |
| 10c22e60 | 76 | diff (82 diff aligned) | value |

## Notes

- decode is a condensed draft: the 31-way operand-form switch (jump table 0x10c22488) and the opcode-flag prefix logic are written, but several forms are simplified, a few secondary dispatches (the 0x10c224e4 / 0x10c22610 sub-switches for forms 12 and 18 over opcodes 4..0x267, and the 0x10c22730 Intel-syntax opcode fixups) are folded into single cases, and the fall-through to the next template on "bad" is approximated. Our decode is 2,736 of 5,990 bytes.
- ea takes its operand in edi in the original (custom convention); here it is an explicit parameter, so the LTCG score is for a different convention (ea@8 vs original ea@12).
- The local-declarations block names globals and tables (Pc, Fixups, Ihead, Cp, obj_fix* callbacks, Opc_* tables) with their addresses, to merge into c2.h.
