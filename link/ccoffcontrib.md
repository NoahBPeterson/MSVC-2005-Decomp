# ccoffcontrib.obj (link.exe)

First draft (2026-12-13). `src/link/ccoffcontrib.cpp`: 19 functions, 19 written and compiling, 8 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/ccoffcontrib.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00416250 | 21 | `?CbContents@CCoffContrib@@UAGJPAK@Z` | MATCH |
| 0x00416270 | 21 | `?Characteristics@CCoffContrib@@UAGJPAK@Z` | MATCH |
| 0x00416290 | 22 | `?CLineNo@CCoffContrib@@UAGJPAK@Z` | MATCH |
| 0x004162b0 | 274 | `?CRelocs@CCoffContrib@@UAGJPAK@Z` | 196 diff  aligned 228 |
| 0x004163d0 | 18 | `?ISection@CCoffContrib@@UAGJPAK@Z` | MATCH |
| 0x004163f0 | 69 | `?PbContents@CCoffContrib@@UAGJPAEKPAK@Z` | 33 diff  aligned 56 |
| 0x00416440 | 269 | `?PbContentsRO@CCoffContrib@@UAGJPAPAUILinkDataRO@@@Z` | 210 diff  aligned 204 |
| 0x00416550 | 174 | `?PbContentsRW@CCoffContrib@@UAGJPAPAUILinkDataRW@@@Z` | 141 diff  aligned 135 |
| 0x00416600 | 120 | `?PImgRelocs@CCoffContrib@@IAEPAU_IMAGE_RELOCATION@@KPAE@Z` | 90 diff  aligned 133 |
| 0x00416680 | 50 | `?Release@CCoffContrib@@UAGKXZ` | 28 diff  aligned 25 |
| 0x004166c0 | 241 | `?RgLineNo@CCoffContrib@@UAGJPAPAUILinkDataRO@@@Z` | 193 diff  aligned 227 |
| 0x004167c0 | 53 | `??_GCLinkDataRO@@QAEPAXI@Z` | not bound (compiled, name differs) |
| 0x00416800 | 250 | `?RgRelocs@CCoffContrib@@UAGJPAPAUILinkDataRO@@@Z` | 199 diff  aligned 342 |
| 0x00416900 | 106 | `?RgRelocsEx@CCoffContrib@@UAGJPAEK@Z` | 67 diff  aligned 33 |
| 0x00416970 | 161 | `?SzSectionName@CCoffContrib@@UAGJPAPAUILinkDataRO@@@Z` | 137 diff  aligned 105 |
| 0x00416a20 | 27 | `?TkFile@CCoffContrib@@UAGJPA_K@Z` | MATCH |
| 0x00416a40 | 21 | `?VirtualAddress@CCoffContrib@@UAGJPAK@Z` | MATCH |
| 0x00416a60 | 37 | `?malloc@CLinkDataRO@@QAEPAXI@Z` | MATCH |
| 0x00416a60 | 37 | `?malloc@CLinkDataRW@@QAEPAXI@Z` | MATCH |
