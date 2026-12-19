# cvtcil.obj (src/link/cvtcil.cpp)

link.exe cvtcil.obj: the /cvtcil tool (7 functions, 0x4316a0-0x4324af).

First draft: every function is written and the file compiles. 1 of 7 bound functions MATCH (tools/ltcg.py, per module).

## Build

    python3 tools/ltcg.py link.exe src/link/cvtcil.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

## Functions

| VA | size | status | symbol |
|---|---|---|---|
| 0x004316a0 | 27 | diff ( aligned 10 (ours 27 bytes, 6 vs 9 insns)) | `?CvtCilUsage@@YGXXZ` |
| 0x004316c0 | 1593 | diff ( aligned 1624 (ours 1844 bytes, 464 vs 541 insns)) | `?ProcessCvtCilSwitches@@YGXPAVIMAGE@@@Z` |
| 0x00431d00 | 781 | diff ( aligned 698 (ours 352 bytes, 243 vs 112 insns)) | `?CvtCilAnObject@@YG_NPAVIMAGE@@PAUMOD@@PBG@Z` |
| 0x00432010 | 215 | diff ( aligned 95 (ours 208 bytes, 77 vs 82 insns)) | `?CvtCilObject@@YGHPAVIMAGE@@PAUARGUMENT_LIST@@@Z` |
| 0x004320f0 | 595 | diff ( aligned 482 (ours 544 bytes, 181 vs 173 insns)) | `?CvtCilArchive@@YGHPAVIMAGE@@PAUARGUMENT_LIST@@@Z` |
| 0x00432350 | 279 | diff ( aligned 192 (ours 302 bytes, 76 vs 87 insns)) | `?CvtCilMain@@YGHHQAPAG@Z` |
| 0x00432490 | 28 | MATCH | `?FGotVal@@YG_NPBUARP@@G@Z` |

## Notes

CvtCilAnObject is approximate: the original drives IObjHandler2 through several vtable calls, a Buffer and a CLinkDataRO object (EH state table); the draft reduces it to Load/Convert/WriteLTCGObject and is about half the size. The static helper at 0x432470 (a vswprintf_c wrapper) is replaced by a direct _swprintf_c call. Command-line globals in CvtCilMain are passed as NULL where the original passes registers.

All local types, globals and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".
