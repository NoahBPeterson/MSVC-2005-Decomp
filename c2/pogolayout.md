# pogolayout.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/pogolayout.c src/c2/bitvect.c --all-internal`

All 16 functions are written; 16 compile and score; 0 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of pogolayout.c, for merging into the shared headers.

Component, arc and procedure fields are local overlays (POGOCOMP, COMPARC, SSR_FUNC/CGNODE offsets). PogoLayoutCombineComponents' two-composite case was decoded from the jump table at 0x10cabfec (affinity 0 append, 1 swap, 2 reverse first, 3 reverse second). PogoLayoutInsertComponents is an equivalent insertion sort, not goto-faithful. Argument roles of the register-passed functions are inferred.

| function | VA | status |
|---|---|---|
| PogoLayoutAddArc | 10cab580 | diff (114 aligned 44) |
| PogoLayoutGetComponent | 10cab620 | diff (58 aligned 31) |
| PogoLayoutAddComponentArc | 10cab660 | diff (101 aligned 63) |
| PogoLayoutSubComponentArc | 10cab6d0 | diff (51 aligned 76) |
| PogoLayoutInsertArcForComp | 10cab770 | diff (16 aligned 16) |
| PogoLayoutInline | 10cab7f0 | diff (263 aligned 334) |
| PogoLayoutPlaceProcedures | 10cab920 | diff (210 aligned 310) |
| PogoLayoutInsertComponents | 10caba50 | diff (426 aligned 530) |
| PogoLayoutInsertComponent | 10cabc40 | diff (75 aligned 76) |
| PogoLayoutReinsert | 10cabca0 | diff (130 aligned 173) |
| PogoLayoutCombineComponents | 10cabd10 | diff (662 aligned 784) |
| PogoLayoutResortComp | 10cac000 | diff (163 aligned 154) |
| PogoLayoutUnlinkArc | 10cac0a0 | diff (82 aligned 112) |
| PogoLayoutAffinity | 10cac140 | diff (266 aligned 316) |
| PogoLayoutComputeAffinity | 10cac230 | diff (290 aligned 49) |
| PogoLayoutAllocArc | 10cac360 | diff (68 aligned 94) |
