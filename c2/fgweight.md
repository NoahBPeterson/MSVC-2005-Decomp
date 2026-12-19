# fgweight.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/fgweight.c src/c2/bitvect.c --all-internal`

All 7 functions are written; 7 compile and score; 0 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of fgweight.c, for merging into the shared headers.

WGIdentifyLoops and WGWeightFG are restructured (flags instead of gotos); FgWeightGraph's argument roles are approximate.

| function | VA | status |
|---|---|---|
| FgWeightFlowGraph | 10b322d0 | diff (61 aligned 80) |
| FgWeightGraph | 10b32360 | diff (219 aligned 85) |
| WGIdentifyLoops | 10b324c0 | diff (356 aligned 376) |
| WGIdentifyBackArcs | 10b325d0 | diff (160 aligned 54) |
| WGIdentifyZeroTripTest | 10b326e0 | diff (76 aligned 48) |
| WGWeightFG | 10b32760 | diff (1007 aligned 893) |
| WGIdentifyLoopExits | 10b32b90 | diff (101 aligned 86) |
