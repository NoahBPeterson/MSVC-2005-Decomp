# fpmodel.obj: status

`src/c2/fpmodel.c` holds all 8 functions of c2.dll's fpmodel.obj, in address order. floating-point model decisions from FUNC.pragstat (store-to-round, reassociation, inlining compatibility) First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**8 of 8 written and compiling; 1 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/fpmodel.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b32c90 | 103 | diff (93 diff aligned) | @FPMNeedToStoreToRound@4 |
| 10b32d00 | 195 | diff (36 diff aligned) | @FPMNeedToStoreCmp@4 |
| 10b32dd0 | 224 | diff (226 diff aligned) | @FPMIsPowTwo@4 |
| 10b32eb0 | 80 | diff (6 diff aligned) | @FPMIsTupAssociative@4 |
| 10b32f00 | 49 | diff (55 diff aligned) | @FPMInliningIsAllowed@12 |
| 10b32f40 | 82 | diff (109 diff aligned) | @FPMPropagateFlags@8 |
| 10b32fa0 | 94 | diff (69 diff aligned) | @FPMPrecisionsMatch@12 |
| 10b33000 | 93 | MATCH | @FPMShouldFWait@8 |

## Notes

PRAG_* bit names and the SSR_FUNC+0x8e bit are inferred; PogoInlineWarn's arguments are guessed; _FMget is implicitly declared.
