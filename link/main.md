# main.obj (src/link/main.cpp)

link.exe main.obj: wmain, tool dispatch, Watson error reporting, exception filters (11 functions plus the two statics FFindDw20 0x47ac80 and FCreateSharedMem 0x47ad30).

First draft: every function is written and the file compiles. 3 of 11 bound functions MATCH (tools/ltcg.py, per module).

## Build

    python3 tools/ltcg.py link.exe src/link/main.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

## Functions

| VA | size | status | symbol |
|---|---|---|---|
| 0x0047abd0 | 38 | diff ( aligned 16 (ours 38 bytes, 16 vs 18 insns)) | `?ErrorReportingDisabled@@YG_NXZ` |
| 0x0047ac00 | 121 | MATCH | `?ErrorReportingCheckOptIn@@YG_NXZ` |
| 0x0047ad90 | 1064 | diff ( aligned 402 (ours 1085 bytes, 319 vs 318 insns)) | `?ErrorReportingFilter@@YGJPAU_EXCEPTION_POINTERS@@@Z` |
| 0x0047b1c0 | 45 | MATCH | `?ControlCHandler@@YGHK@Z` |
| 0x0047b1f0 | 1 | MATCH | `?LinkInvalidParameterHandler@@YAXPBG00II@Z` |
| 0x0047b200 | 70 | diff ( aligned 12 (ours 70 bytes, 14 vs 14 insns)) | `?WatsonExceptionFilter@@YGJPAU_EXCEPTION_POINTERS@@@Z` |
| 0x0047b250 | 322 | diff ( aligned 226 (ours 272 bytes, 101 vs 100 insns)) | `?DelayLoadExceptionFilter@@YGHKPAU_EXCEPTION_POINTERS@@_N@Z` |
| 0x0047b3a0 | 286 | diff ( aligned 284 (ours 477 bytes, 92 vs 151 insns)) | `?LinkExceptionFilter@@YGHKPAU_EXCEPTION_POINTERS@@PAU_EXCEPTION_RECORD@@PAU_CONTEXT@@@Z` |
| 0x0047bad0 | 74 | diff ( aligned 3 (ours 74 bytes, 26 vs 28 insns)) | `?HelperMain@@YGHHQAPAG@Z` |
| 0x0047ac80 | 172 | diff ( aligned 89 (ours 160 bytes, 52 vs 49 insns)) | `?FFindDw20@@YG_NXZ` |
| 0x0047ad30 | 85 | diff ( aligned 8 (ours 85 bytes, 27 vs 27 insns)) | `?FCreateSharedMem@@YG_NXZ` |

## Notes

wmain and the sprintf<28> template compile but are not listed by tools/ltcg.py (the names pass does not export `_wmain` and the template is dropped as unreferenced), so they are not scored; their status is `compiles, unscored`. wmain is the __try/__except entry: the handler prints the exception record and CONTEXT (strings recovered from 0x40fe68..0x410010) and returns 1000. The ToolType table (0x4a5040, 6 tools + terminator) is declared extern here; its owner is main.obj's .data and needs an initializer when the headers are merged: {L"Linker",4,5,LinkerMain} {L"Library Manager",3,4,LibrarianMain} {L"Dumper",4,2,DumperMain} {L"Editor",4,3,EditorMain} {L"CvtCIL",6,1,CvtCilMain} {L"Helper",4,0,HelperMain} {0}. The fwlink URL in the /errorreport:send warning is truncated in the draft (the original string is at 0x40fdf8).

All local types, globals and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".
