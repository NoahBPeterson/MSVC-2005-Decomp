# fmath.obj: status

`src/c2/fmath.c` holds all 19 functions of c2.dll's fmath.obj, in address order. The long-double (x87 80-bit) float constant arithmetic: _FMget/_FMputrt convert to and from double, _FMcheck range-checks, _FMadd/sub/mul/div/neg/compare operate on TFCONST values. First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**19 of 19 written and compiling; 1 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/fmath.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10cd52b0 | 481 | diff (586 diff aligned) | __FMget |
| 10cd54a0 | 436 | diff (554 diff aligned) | __FMputrt |
| 10cd5660 | 151 | diff (111 diff aligned) | __FMcheck |
| 10cd5700 | 127 | diff (202 diff aligned) | __FMrt_trunc |
| 10cd5780 | 43 | diff (75 diff aligned) | __FMqnan |
| 10cd57b0 | 28 | compiles; absent from the probe (inlined or dropped) | __FMr4_rt |
| 10cd57d0 | 43 | diff (64 diff aligned) | __FMrt_r4 |
| 10cd5800 | 21 | compiles; absent from the probe (inlined or dropped) | __FMr8_rt |
| 10cd5820 | 27 | diff (14 diff aligned) | __FMrt_r8 |
| 10cd5840 | 21 | compiles; absent from the probe (inlined or dropped) | __FMi4_rt |
| 10cd5860 | 38 | compiles; absent from the probe (inlined or dropped) | __FMu4_rt |
| 10cd5890 | 65 | diff (66 diff aligned) | __FMrt_u4 |
| 10cd58e0 | 89 | diff (94 diff aligned) | __FMneg |
| 10cd5940 | 127 | diff (147 diff aligned) | __FMadd |
| 10cd59c0 | 127 | diff (151 diff aligned) | __FMsub |
| 10cd5a40 | 127 | diff (147 diff aligned) | __FMmul |
| 10cd5ac0 | 153 | diff (224 diff aligned) | __FMdiv |
| 10cd5b60 | 112 | diff (106 diff aligned) | __FMcompare |
| 10cd5bd0 | 148 | MATCH | __FMexact_match |

## Notes

- Operations are done in C double through _FMget/_FMputrt, as the original does. _FMget status return: lowerflt.c declares it void; the original returns the overflow flag, so that declaration should become int when merged.
- Custom register conventions (eax/ecx/esi arguments) are only noted in comments; the c2.h declarations for _FMputrt/_FMr4_rt/_FMcompare are kept.
- Argument roles of the not-yet-called helpers (_FMneg, _FMadd, ...) were read from the disassembly; misc.c's MscFltInit calls them with a different shape and should be fixed when merged.
