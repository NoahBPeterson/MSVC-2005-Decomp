# type.obj: status

`src/c2/type.c` holds all 5 functions of c2.dll's type.obj, in address order. queries on the 16-bit type word (index, compatibility, precision, integer limits) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**5 of 5 written and compiling; 1 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/type.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10bf7940 | 528 | diff (302 diff aligned) | @TyGetIndex@4 |
| 10bf7b50 | 197 | diff (160 diff aligned) | @TyCompatible@8 |
| 10bf7c20 | 116 | diff (47 diff aligned) | @TyIsLessPrecise@8 |
| 10bf7ca0 | 69 | diff (10 diff aligned) | @TyMaxInt@4 |
| 10bf7cf0 | 45 | MATCH | @TyMinInt@4 |

## Notes

TyGetIndex's jump tables were read from the binary; sizes with holes in the table return 0. TyMinInt returns the sign-bit value as the original does.
