# output.obj (src/link/output.cpp)

link.exe's console and /INFO output: 11 functions, 0x485e70..0x4861b6. All 11 are written in address order and
compile; **9 MATCH** in the full link (`python3 tools/c2score.py --bin link.exe`, 2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/output.cpp src/link/probe_output.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

- `probe_output.cpp`: calls `StdOutPutc(L'\n')` inside `inline_depth(0)`. LTCG folded the constant argument into
  StdOutPutc in the original, so the caller has to pass the same constant. This file is not link.exe code.
- FIsConsole is a `__forceinline` helper. The original has no out-of-line copy.

## Functions

| VA | function | status | notes |
|---|---|---|---|
| 0x485e70 | FIsRunningUnderIDE | MATCH | `intptr_t h = (intptr_t)_wtoi64(sz);` as a temporary, so the call comes before the constant push |
| 0x485ee0 | InfoClose | MATCH | separate early returns, not `||` |
| 0x485f20 | InfoOpen | MATCH | |
| 0x485ff0 | InfoPrintf | diff, aligned 21 | varargs (`__cdecl`). The original loads the format into eax before the branch |
| 0x486020 | InfoPutc | MATCH | |
| 0x486050 | InfoPuts | MATCH | |
| 0x486070 | OutputInit | MATCH | |
| 0x486100 | StdOutFlush | MATCH | |
| 0x486120 | StdOutPrintf | diff, aligned 21 | same shape as InfoPrintf |
| 0x486160 | StdOutPutc | MATCH | needs the probe's constant |
| 0x486190 | StdOutPuts | MATCH | |

## Open

InfoPrintf and StdOutPrintf: six spellings tried, none matched. The current source keeps the best one (a
`FILE* pf` local, placed after va_start for StdOutPrintf and before the va_list for InfoPrintf). The original loads
the format argument into a register before the `pf == NULL` test.
