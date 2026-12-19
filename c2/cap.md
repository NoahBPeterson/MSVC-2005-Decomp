# cap.obj: status

`src/c2/cap.c` holds all 2 functions of c2.dll's cap.obj, in address order. call-attributed profiling probe insertion (/callcap, /fastcap) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**2 of 2 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/cap.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10cc2090 | 131 | diff (126 diff aligned) | @CapChangeSDSUtoSDMU@4 |
| 10cc2120 | 829 | diff (626 diff aligned) | @CapInsertProbes@4 |

## Notes

Probe construction is a forceinline MakeProbe stand-in for the inline tuple building; operand order of TupMakeIntrinsic inferred from the disassembly.
