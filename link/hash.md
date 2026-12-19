# hash.obj (src/link/hash.cpp)

link.exe's growable hash table (linear hashing over a block array; HT, ELEMENT, HTENUM in link.h): 6 functions
(5 public plus the static Expand_HT), 0x44e6a0..0x44ead1. All 6 are written and compile; **1 MATCH**
(UlHash_HT) in the full link (2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/hash.cpp src/link/probe_hash.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

- The whole file sits inside `#pragma inline_depth(0)`. Without it, LTCG inlines AllocHeap_HT and Expand_HT into
  their callers, and the original keeps them out of line.
- `probe_hash.cpp`: `Init_HT(ppht, 0x400, 0x80, SzFromExternal, 0)`, the constants the original callers pass.
- Expand_HT is static. It is bound with the marker `// @ 0x0044e920` (in the map it shows as "CIL").

## Functions

| VA | function | status | aligned | what differs |
|---|---|---|---|---|
| 0x44e6a0 | AllocHeap_HT | diff | 25 | the original tests `pht->fIlk` ([ecx+0x1e]) first and computes `c*4`: cb is folded to sizeof(void*). Its two arms, PvAllocVirtHeap (ILK) and the process heap, are in the other order |
| 0x44e710 | Init_HT | diff | 63 | the AllocHeap_HT calls are inlined differently, and the original reloads `*ppht` each time |
| 0x44e7e0 | UlHash_HT | MATCH | | |
| 0x44e840 | PelementLookup_HT | diff | 36 | register choice (the original keeps pht in esi and the element in edi) and the order of the prologue pushes |
| 0x44e920 | Expand_HT | diff | 96 | callee conventions plus the register choice |
| 0x44ea60 | PelementEnumerateNext_HT | diff | 53 | one instruction short: the loop shape |

## Open

The remaining diffs are register allocation and the fIlk branch order. AllocHeap_HT is the starting point: write it
as `if (pht->fIlk) return PvAllocVirtHeap(...); ...heap path...` with `c * sizeof(void*)` and no cb parameter use.
Then check whether its callers (Init_HT, Expand_HT) align. A probe caller that passed cb = sizeof(void*) made it worse (aligned 50, 80 bytes, the fIlk branch dropped), so
the probe was removed.
