# sched.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/sched.c src/c2/bitvect.c --all-internal`

All 10 functions are written; 10 compile and score; 0 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of sched.c, for merging into the shared headers.

DagCreateGraph is called with two null constructor arguments; SchSelectInstrs is called with 0 for a leftover register argument.

| function | VA | status |
|---|---|---|
| Schedule | 10c71dc0 | diff (263 aligned 356) |
| SchComputeStaticPriority | 10c71f00 | diff (339 aligned 385) |
| SchSchedGraph | 10c720d0 | diff (286 aligned 380) |
| SchSelectInstrs | 10c722c0 | diff (328 aligned 727) |
| SchAddToReadyList | 10c72490 | diff (1 aligned 2) |
| SchRemoveFromReadyList | 10c72520 | diff (34 aligned 76) |
| SchResortReadyList | 10c72570 | diff (25 aligned 16) |
| SchBlockTail | 10c725c0 | diff (71 aligned 96) |
| SchNeedSchedule | 10c72650 | diff (69 aligned 63) |
| SchRemoveDag | 10c726b0 | diff (263 aligned 337) |
