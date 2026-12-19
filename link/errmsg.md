# errmsg.obj (src/link/errmsg.cpp)

link.exe errmsg.obj: message/error display and UI-resource loader (15 functions, 0x44cd60-0x44dbf0).

First draft: every function is written and the file compiles. 1 of 15 bound functions MATCH (tools/ltcg.py, per module).

## Build

    python3 tools/ltcg.py link.exe src/link/errmsg.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

## Functions

| VA | size | status | symbol |
|---|---|---|---|
| 0x0044cd60 | 2065 | diff ( aligned 619 (ours 2016 bytes, 615 vs 595 insns)) | `?LoadUILibrary@VCUtil@@YGJPAG0KPAPAUHINSTANCE__@@0IPAK@Z` |
| 0x0044d580 | 32 | diff ( aligned 10 (ours 32 bytes, 8 vs 11 insns)) | `?FWarningAsError@@YG_NI@Z` |
| 0x0044d5a0 | 339 | diff ( aligned 139 (ours 320 bytes, 95 vs 96 insns)) | `?GetErrorFormatString@@YGPBGI@Z` |
| 0x0044d700 | 67 | MATCH | `?DisableWarning@@YGXI@Z` |
| 0x0044d750 | 294 | diff ( aligned 161 (ours 288 bytes, 95 vs 96 insns)) | `?DisplayMessage@@YGXPBGIW4MSGTYPE@@IPAD@Z` |
| 0x0044d880 | 29 | diff ( aligned 191 (ours 191 bytes, 11 vs 59 insns)) | `?Error@@YAXPBGIZZ` |
| 0x0044d8a0 | 225 | diff ( aligned 98 (ours 224 bytes, 70 vs 78 insns)) | `?DisplayFatal@@YGXPBGIW4MSGTYPE@@_NIPAD@Z` |
| 0x0044d990 | 30 | diff ( aligned 26 (ours 30 bytes, 14 vs 14 insns)) | `?Fatal@@YAXPBGIZZ` |
| 0x0044d9b0 | 26 | diff ( aligned 20 (ours 28 bytes, 11 vs 10 insns)) | `?FatalLine@@YAXPBGIIZZ` |
| 0x0044d9d0 | 74 | diff ( aligned 39 (ours 74 bytes, 25 vs 22 insns)) | `?FatalNoDelete@@YAXPBGIZZ` |
| 0x0044da20 | 146 | diff ( aligned 125 (ours 144 bytes, 47 vs 49 insns)) | `?Message@@YAXIZZ` |
| 0x0044dac0 | 176 | diff ( aligned 149 (ours 176 bytes, 59 vs 62 insns)) | `?PostNote@@YAXPBGIZZ` |
| 0x0044db70 | 79 | diff ( aligned 262 (ours 294 bytes, 32 vs 92 insns)) | `?DisplayWarning@@YGXPBGIIPAD@Z` |
| 0x0044dbc0 | 20 | diff ( aligned 18 (ours 23 bytes, 9 vs 9 insns)) | `?Warning@@YAXPBGIZZ` |
| 0x0044dbe0 | 18 | diff ( aligned 20 (ours 25 bytes, 8 vs 9 insns)) | `?WarningLine@@YAXPBGIIZZ` |

## Notes

Varargs wrappers (Error, Fatal, FatalLine, Warning, WarningLine): the declared prototypes carry a `szFile` that the original receives in ecx (LTCG convention) and, for FatalLine/WarningLine, a `line` that comes from edx/eax; the draft passes them as ordinary arguments, so the third argument of FatalLine/WarningLine is the guess `line`. LoadUILibrary: the tail loop (scan subdirectories for a numeric language directory) follows Ghidra literally, including `wcscat(szPath, szRoot)` onto a path that already holds szRoot; unverified. DBG_ClosePDB(NULL) is a guess for its register argument. Data statics (hmodUI 0x4b32e8, lcidUI 0x4b32e4, cDisabled 0x4b2138, rgDisabled 0x4a84f8, the no-disable table 0x401b88) are local to the module.

All local types, globals and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".
