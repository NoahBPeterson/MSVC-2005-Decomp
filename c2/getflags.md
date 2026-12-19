# getflags.obj: status

`src/c2/getflags.c` holds all 7 functions of c2.dll's getflags.obj, in address order. command-line switch parsing (crack_cmd over _p2tab, substr, unconcat) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**7 of 7 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/getflags.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b02a10 | 152 | diff (195 diff aligned) | @tailsubstr@12 |
| 10b02ab0 | 442 | diff (507 diff aligned) | @crack_cmd@16 |
| 10b02c70 | 587 | diff (762 diff aligned) | @substr@12 |
| 10b02ec0 | 136 | diff (28 diff aligned) | @getnumber@4 |
| 10b02f50 | 94 | diff (74 diff aligned) | @tailmatch@12 |
| 10b02fb0 | 97 | diff (59 diff aligned) | @copyover@0 |
| 10b03020 | 294 | diff (294 diff aligned) | @unconcat@4 |

## Notes

Argc/Argv/NextArg/ErrString/ArgvCopy declared locally; crack_cmd's switch is rebuilt as if-chain; ret-by-kind semantics inferred from il.h P2SWITCH.
