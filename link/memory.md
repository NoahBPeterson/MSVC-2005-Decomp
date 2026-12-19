# memory.obj (src/link/memory.cpp)

link.exe's allocators: BLK growable buffers, the virtual-heap (LHEAPV) used for ILK, the ILK map, Malloc/Free
wrappers, and string duplicators (ANSI, wide, UTF-8). There are 28 functions in 0x47cbc0..0x47d99f, plus the static
`heap` object's dynamic initializer `??__Eheap` 0x4a0590 and atexit destructor `??__Fheap` 0x4a0c60. All 30 are
written and compile; **11 MATCH** in the full link (2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/memory.cpp src/link/probe_memory.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

- `probe_memory.cpp`: `IbAppendStr(pblk, sz, true)`. The original folded the bool.
- Statics at their original addresses: s_cbFree 0x4b2af8, s_pbNext 0x4b2afc, s_pvBase 0x4b2b00,
  s_cbPage 0x4b2b04, plus `Heap::hheap`. The `static Heap heap;` object (class Heap in link.h, with an inline
  ctor/dtor that calls HeapCreate/HeapDestroy) produces both ??__E and ??__F, and both MATCH. Their markers bind them.
- FreeIlkReserve is a `__forceinline` static. The original has no copy of its own.
- Strdup(const wchar_t*) is inside `inline_depth(0)`, because it calls SzDup, while Strdup(const char*) inlines it.

## Functions

MATCH: AllocBlk, GrowBlk (`if (pblk->cbAlloc >= cb) return;`), IbAppendStr (`strlen(sz)+1` in one expression,
unnamed bool), FreeBlk, PlheapvNew, SzDup (both), SzUtf8Dup, FUTF8 (`ch & 0x80`), ??__Eheap, ??__Fheap.

| VA | function | aligned | what differs |
|---|---|---|---|
| 0x47cd90 | PvAllocVirtHeap | 17 | one instruction more. The commit path's order |
| 0x47ce30 | FreeVirtHeap | 30 | |
| 0x47ce70 | CreateHeap | 236 | 80 vs 96 instructions: the original inlines less, or a helper is shaped differently |
| 0x47cf80 | FreeHeap | 55 | `and esp,-8` frame (8-byte stack alignment), as in c2 |
| 0x47d000 | CloseHeap | 138 | calls into other modules (FileCloseMap, DBG_ClosePDB in ecx) |
| 0x47d110 | UnableToExtendMap | 14 | callee conventions: CleanUp (edi) and PostNote (eax) are in modules not yet written |
| 0x47d160 | OutOfDiskSpace | 19 | same |
| 0x47d1d0 | OutOfILKSpace | 9 | same |
| 0x47d220 | CalcILKMapSize | 8 | the registers its custom convention uses for parameters |
| 0x47d250 | GrowILKMap | 261 | the inlined FileSeek/MappedSeek/ExtendMapView copies (`...Inl` in link.h) |
| 0x47d3d0 | Malloc | 50 | `and esp,-8` frame. PvAllocInl's shape |
| 0x47d450 | Calloc | 6 | PvCallocInl branch order |
| 0x47d4a0 | Strdup(char) | 6 | |
| 0x47d520 | Strdup(wchar_t) | 21 | |
| 0x47d570 | Free | 92 | the ILK versus heap paths |
| 0x47d6b0 | SzDupWsz | 32 | /GS cookie frame (local CPINFO): the shape is right, register choice differs |
| 0x47d7f0 | WszDupSz | 10 | |
| 0x47d860 | WszDupUtf8 | 12 | |
| 0x47d8d0 | WszDupUtf8(Allocator&) | 18 | virtual call through Allocator |

## Open

Most of the small diffs (UnableToExtendMap, OutOfDiskSpace, OutOfILKSpace, CloseHeap) should close once their
callees' modules (error/cleanup, pdb, file I/O: bufio, am) are in the same link. Malloc and FreeHeap wait on the
`and esp,-8` frame lever, the same open item as c2.
