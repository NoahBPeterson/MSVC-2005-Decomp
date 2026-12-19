# bufio.obj (src/link/bufio.cpp)

Buffered (4 KB page cache with LRU list) and memory-mapped file I/O behind FileOpen/FileClose/FileSeek, the closed-file cache, plus small helpers (GetTmpFile, FComputeMD5Hash, PvAllocZ, PvRealloc). 41 functions at 0x413e50..0x415f30. First draft (2026-12-13): **all 41 written and compiling, 1 MATCH** (BufferedCloseHard), stand-alone build.

## Build

    python3 tools/ltcg.py link.exe src/link/bufio.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

All new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of bufio.cpp. link.h's `FI` is a partial guess (and `rgpfi` is declared with it): the .cpp renames them for the include (`#define FI LINKH_FI`, `#define rgpfi LINKH_rgpfi`) and defines the full `FI` (0x28 bytes; the mapped/buffered fields share offsets via unions) and `BUF` (0x1028 bytes). When merging, replace link.h's FI/rgpfi with these and drop the renames. The file-local statics (closed/open/free file lists, buffer lists, the 16-slot temp-file table) are named after their addresses.

Notes: FileOpenMapped's `sz` argument is always szIncrDbFilename (LTCG folded it). FileCloseMap's argument is unused (the body reads FileIncrDbHandle). MappedOpen's call to ExtendMapView (for an existing mapping) passes ibCur as the size (guess). The signature of a few helpers (LookupCachedFiles' 3rd argument, FileInit's two) is unused in the original too. MappedOpen: the original calls ExtendMapView where this draft calls FMapPfi at offset 0x1f7 (reported as "wrong callee").

## Functions

| VA | symbol | status |
|---|---|---|
| 0x00413e50 | ?FileInit@@YGXKK@Z | diff (aligned 32; ours 221 bytes, 59 vs 59 insns) |
| 0x00413f30 | ?BufferedIOInit@@YGXXZ | diff (aligned 10; ours 102 bytes, 31 vs 31 insns) |
| 0x00413fa0 | ?GrowMapTable@@YGXPAUFI@@@Z | diff (aligned 56; ours 128 bytes, 49 vs 47 insns) |
| 0x00414030 | ?PfiAlloc@@YGPAUFI@@XZ | diff (aligned 142; ours 142 bytes, 34 vs 38 insns) |
| 0x004140c0 | ?PfiClosedCached@@YGPAUFI@@PBG@Z | diff (aligned 37; ours 224 bytes, 83 vs 89 insns) |
| 0x004141b0 | ?LookupCachedFiles@@YGPAUFI@@PBGHHPA_N@Z | diff (aligned 46; ours 125 bytes, 46 vs 46 insns) |
| 0x00414230 | ?FileOpen@@YGHPBGHHK@Z | diff (aligned 57; ours 125 bytes, 46 vs 46 insns) |
| 0x004142b0 | ?RoundUpToNextPowerOf2@@YGKKK@Z | diff (aligned 8; ours 11 bytes, 6 vs 6 insns) |
| 0x004142c0 | ?FileOpenMapped@@YGHPBGHHPAPAXPAIPAK@Z | diff (aligned 234; ours 351 bytes, 121 vs 125 insns) |
| 0x00414420 | ?BufferedOpen@@YGHPAUFI@@HH_N@Z | diff (aligned 273; ours 422 bytes, 145 vs 153 insns) |
| 0x004145d0 | ?FileClose@@YGHH_N@Z | diff (aligned 281; ours 272 bytes, 85 vs 92 insns) |
| 0x004146f0 | ?BufferedCloseHard@@YGHPAUFI@@@Z | MATCH |
| 0x00414780 | ?CloseSoft@@YGXPAUFI@@@Z | diff (aligned 118; ours 125 bytes, 32 vs 37 insns) |
| 0x00414800 | ?FileCloseAll@@YGXXZ | diff (aligned 42; ours 288 bytes, 100 vs 99 insns) |
| 0x00414930 | ?FlushBuffer@@YGXPAUBUF@@@Z | diff (aligned 219; ours 224 bytes, 82 vs 85 insns) |
| 0x00414a20 | ?BufferedSeek@@YGJPAUFI@@JH@Z | diff (aligned 290; ours 317 bytes, 80 vs 112 insns) |
| 0x00414b00 | ?FIsRemoteFile@@YG_NPAUFI@@@Z | diff (aligned 38; ours 192 bytes, 60 vs 58 insns) |
| 0x00414be0 | ?FileLength@@YGJH@Z | diff (aligned 283; ours 64 bytes, 99 vs 37 insns) |
| 0x00414d00 | ?BufferedRead@@YGKPAUFI@@PAXK@Z | diff (aligned 86; ours 160 bytes, 61 vs 61 insns) |
| 0x00414db0 | ?BufferedWrite@@YGKPAUFI@@PBXK@Z | diff (aligned 193; ours 192 bytes, 79 vs 79 insns) |
| 0x00414e80 | ?ReadpbufCur@@YGXPAUFI@@@Z | diff (aligned 16; ours 127 bytes, 48 vs 48 insns) |
| 0x00414f00 | ?SlidePbufCur@@YGXPAUFI@@@Z | diff (aligned 4; ours 160 bytes, 56 vs 56 insns) |
| 0x00414fa0 | ?MoveToHeadLRU@@YGXPAUBUF@@@Z | diff (aligned 56; ours 176 bytes, 44 vs 46 insns) |
| 0x00415050 | ?PbufLRU@@YGPAUBUF@@XZ | diff (aligned 76; ours 126 bytes, 29 vs 32 insns) |
| 0x004150d0 | ?FDeactivateBuf@@YG_NPAUBUF@@@Z | diff (aligned 80; ours 144 bytes, 38 vs 43 insns) |
| 0x00415170 | ?PbufAlloc@@YGPAUBUF@@PAUFI@@J@Z | diff (aligned 24; ours 184 bytes, 57 vs 60 insns) |
| 0x00415230 | ?MappedOpen@@YGHPAUFI@@J_NPAKK@Z | diff (aligned 461; ours 553 bytes, 201 vs 188 insns) |
| 0x00415460 | ?MappedSeek@@YGJPAUFI@@JHPAK@Z | diff (aligned 95; ours 105 bytes, 42 vs 43 insns) |
| 0x004154d0 | ?MappedRead@@YGKPAUFI@@PAXK@Z | diff (aligned 84; ours 112 bytes, 41 vs 51 insns) |
| 0x00415550 | ?MappedWrite@@YGKPAUFI@@PBXK@Z | diff (aligned 51; ours 96 bytes, 38 vs 41 insns) |
| 0x004155c0 | ?MappedCloseHard@@YGHPAUFI@@@Z | diff (aligned 38; ours 240 bytes, 91 vs 91 insns) |
| 0x004156c0 | ?ExtendMapView@@YG_NPAUFI@@KPAK@Z | diff (aligned 225; ours 438 bytes, 159 vs 159 insns) |
| 0x00415860 | ?FMapPfi@@YG_NPAUFI@@_NPAK@Z | diff (aligned 23; ours 328 bytes, 131 vs 131 insns) |
| 0x004159b0 | ?MoveToFreeListPfi@@YGXPAUFI@@@Z | diff (aligned 81; ours 234 bytes, 77 vs 78 insns) |
| 0x00415a90 | ?BadExitCleanup@@YGXXZ | diff (aligned 291; ours 304 bytes, 109 vs 98 insns) |
| 0x00415c20 | ?PbMappedRegion@@YGPAEHKK@Z | diff (aligned 55; ours 138 bytes, 56 vs 56 insns) |
| 0x00415cb0 | ?FileCloseMap@@YGXH@Z | diff (aligned 36; ours 128 bytes, 45 vs 50 insns) |
| 0x00415d30 | ?GetTmpFile@@YGXPAGK@Z | diff (aligned 26; ours 100 bytes, 27 vs 27 insns) |
| 0x00415da0 | ?FComputeMD5Hash@@YG_NPAXJPAE@Z | diff (aligned 148; ours 256 bytes, 102 vs 91 insns) |
| 0x00415ed0 | ?PvAllocZ@@YGPAXI@Z | diff (aligned 26; ours 16 bytes, 11 vs 7 insns) |
| 0x00415ef0 | ?PvRealloc@@YGPAXPAXI@Z | diff (aligned 6; ours 66 bytes, 23 vs 24 insns) |
