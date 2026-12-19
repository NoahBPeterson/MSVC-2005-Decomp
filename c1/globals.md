# globals.obj: status

`src/c1/globals.cpp` holds all 4 functions of c1.dll's globals.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**4 of 4 written and compiling; 3 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/globals.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a29550 | 31 | diff (26 diff  aligned 2) | ??0PDBManager_t@@QAE@XZ |
| 10a29570 | 35 | MATCH | ?GetDefaultAllocator@Buffer@@KIPAVBufferAllocator@@XZ |
| 10a295a0 | 28 | MATCH | ?Alloc@BufferDefaultAllocator@@UAEPAEJ@Z |
| 10a295c0 | 19 | MATCH | ?DeAlloc@BufferDefaultAllocator@@UAEXPAE@Z |

## Notes

None.
