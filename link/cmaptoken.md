# cmaptoken.obj (link.exe)

First draft (2026-12-13). `src/link/cmaptoken.cpp`: 25 functions, 25 written and compiling, 17 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/cmaptoken.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x004225a0 | 328 | `?QueryInterface@CMapToken@@UAGJABU_GUID@@PAPAX@Z` | 43 diff  aligned 47 |
| 0x004226f0 | 14 | `?AddRef@CMapToken@@UAGKXZ` | MATCH |
| 0x00422700 | 47 | `?Release@CMapToken@@UAGKXZ` | 33 diff  aligned 34 |
| 0x00422730 | 39 | `?Map@CMapToken@@UAGJII@Z` | 36 diff  aligned 20 |
| 0x00422730 | 39 | `?Map@CMetadataHandler@@UAGJII@Z` | 36 diff  aligned 20 |
| 0x00422760 | 178 | `?add@?$Map@IIV?$HashClassCRC@I@@@@QAEHII@Z` | 152 diff  aligned 127 |
| 0x00422820 | 292 | `?grow@?$Map@IIV?$HashClassCRC@I@@@@IAEHXZ` | 304 diff  aligned 336 |
| 0x00422950 | 16 | `?release@?$EnumMap@IIV?$HashClassCRC@I@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@KIVRvaTargetHashClass@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAGEV?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$EnumMap@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$IncrEnumMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` | MATCH |
| 0x00422950 | 16 | `?release@?$IncrEnumMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@UAEXXZ` | MATCH |
| 0x00422960 | 149 | `?transfer@?$Map@IIV?$HashClassCRC@I@@@@QAEHIPAI@Z` | 133 diff  aligned 107 |
| 0x00422a00 | 75 | `?ensureRoomFor@ISet@@AAEHI@Z` | 72 diff  aligned 49 |
