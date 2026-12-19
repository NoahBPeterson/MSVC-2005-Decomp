# inittype.obj: status

`src/c1/inittype.cpp` holds all 1 functions of c1.dll's inittype.obj (first draft, 2026-12-13). Local classes/prototypes are in the
"local declarations" block at the top of the .cpp; they still have to be merged into `src/c1/c1.h`.

**1 of 1 written and compiling; 0 MATCH** (bound rows of `tools/ltcg.py`; helper rows from other modules not counted).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/inittype.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a630a0 | 288 | diff (171 diff  aligned 114) | ?LoadInitTypes@@YI_NW4InitTypeKind@@@Z |

## Notes

FileTokenStream's constructor is inlined; its vtable is emitted from our local class.
