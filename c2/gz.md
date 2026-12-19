# gz.obj (c2.dll 0x10b5cdb0..0x10b5e57f): /RTC runtime-check support

First draft: src/c2/gz.c, 13 functions in address order, compiling. 1 of 13 MATCH.

Build / check: `python3 tools/ltcg.py c2.dll src/c2/gz.c src/c2/bitvect.c --all-internal`

| VA | function | status |
|---|---|---|
| 10b5cdb0 | RtcInitSeg | diff |
| 10b5ce50 | RtcEmitInitialization | diff |
| 10b5cea0 | RtcEmitSymb | diff |
| 10b5d060 | RtcConvertCheck | diff |
| 10b5d1d0 | RtcGetOverflowFnName | diff |
| 10b5d240 | RtcFindOrCreateSymDesc | diff |
| 10b5d330 | RtcAllocateAddrTaken | diff |
| 10b5d370 | RtcReallocateLocal | diff |
| 10b5d3d0 | RtcEmitFrameDescriptor | diff |
| 10b5d870 | RtcUninitAddSym | MATCH |
| 10b5d8b0 | RtcUninitMakeChecks | diff |
| 10b5e0b0 | RtcUninitUse | diff |
| 10b5e2b0 | RtcInsertAllocaChecks | diff |

Notes
- Tuple-builder arguments follow the disassembly (calls to TupMakeUnary/TupMakeTmpUnary/TupMakeCall/TupMakeIntConst);
  several field names on TUPLE/SYM/SSR leaves are approximate (u.label.i.x24, SYM base/ty/fl5).
- newseg/newcomdat prototypes (emit.obj) are declared locally; they take register extras (ebx/eax) in the original.
- RtcUninitMakeChecks is the least certain function (control flow condensed from Ghidra).
- Local declarations at the top of gz.c are to be merged into the shared headers.
