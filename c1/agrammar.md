# agrammar.obj: status

`src/c1/agrammar.cpp` holds all 1 functions of c1.dll's agrammar.obj. asm_yyparse: the inline assembler's yacc-generated parser, with its tables and three static error helpers.

**1 of 1 written and compiling; 0 MATCH** (first draft). New declarations are in the file's "local declarations"
block (to merge into c1.h).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/agrammar.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1agrammar
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a685a0 | 2556 | diff | int __fastcall asm_yyparse(void); |

## Notes

- asm_yyparse compiles to 2657 bytes / 701 instructions against the original's 2556 bytes (diff, not MATCH).
- Also written, as static helpers (not in the sigs list; each compiles, diff): yyexpect (0x10a683f0), yydefaultval (0x10a68480),
  yyerror (0x10a68510).
- The yacc tables (yypact, yytable, yycheck, yydefact, yyr1, yyr2, yypgoto, the exception list, yyexca and its per-state index)
  are copied from the image at 0x10a74c78, 0x10a74a68, 0x10a74ee0, 0x10a74ff8, 0x10a74d90, 0x10a74e38, 0x10a73504,
  0x10a7510c, 0x10a71f34, 0x10a72a2c. The parser's state (lookahead 0x10a8980c, yynerrs 0x10a89810, yyerrflag 0x10a89814, stacks at
  0x10ab99f8 / 0x10ab9b28) is declared static here.
- Rules 0x1e..0x2a share one action in the original (AsmConstOp with the operator at V(1)); Ghidra's three variants are register
  allocation only.
- The error-recovery switch on yyerrflag: 0 consults the exception list, 1 and 2 enter the pop-to-error-state loop with
  yyerrflag set to 3, 3 discards the lookahead.
