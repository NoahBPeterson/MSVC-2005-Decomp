# loadui.obj: status

`src/c2/loadui.c` holds all 3 functions of c2.dll's loadui.obj, in address order. locating and loading the localized clui.dll (LoadUILibrary, LoadSearchPath, LoadCLUI) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**3 of 3 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/loadui.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b01000 | 1315 | diff (1633 diff aligned) | @LoadUILibrary@28 |
| 10b01530 | 217 | diff (66 diff aligned) | @LoadSearchPath@8 |
| 10b01610 | 201 | diff (72 diff aligned) | @LoadCLUI@8 |

## Notes

Uses windows.h directly; the 14.00 argument shapes (15.00 gives LoadUILibrary 7 args, LoadCLUI 2) are not reproduced.
