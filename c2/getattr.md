# getattr.obj: status

`src/c2/getattr.c` holds all 4 functions of c2.dll's getattr.obj, in address order. reading front-end expression node attributes from the IL (getattrib, do_type, iltype, p2type) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**4 of 4 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/getattr.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b33060 | 1092 | diff (350 diff aligned) | @getattrib@12 |
| 10b334b0 | 262 | diff (84 diff aligned) | @do_type@4 |
| 10b335c0 | 176 | diff (20 diff aligned) | @iltype@4 |
| 10b33670 | 307 | diff (367 diff aligned) | @p2type@8 |

## Notes

Local FENODE overlay (named FENODE because c2.h has a NODE); the constant (class 6) branch and the register conventions are approximate.
