# gzmd.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/gzmd.c: all 4 functions of gzmd.obj written and compiling; 0 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/gzmd.c src/c2/bitvect.c --all-internal

Types, field overlays, globals and prototypes the shared headers lack are in the "local declarations" block at the top of gzmd.c, each marked with the header it belongs in. No shared header was edited.

First draft from Ghidra and disassembly; constructors written as TupMake* calls. RtcMDAddCallEspCheck is a reconstruction of the intent (the middle section is approximate); operand order of the cmp in RtcMDAddChkEsp is unverified.

| VA | bytes | status | function |
|---|---|---|---|
| 10c398f0 | 503 | diff (aligned 509) | RtcMDAddChkEsp |
| 10c39af0 | 2110 | diff (aligned 2067) | RtcMDAddCallEspCheck |
| 10c3a330 | 977 | diff (aligned 994) | RtcMDInsertStackInitialization |
| 10c3a710 | 879 | diff (aligned 1032) | RtcMDCheckStackVars |
