# switchmd.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/switchmd.c: all 6 functions of switchmd.obj written and compiling; 1 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/switchmd.c src/c2/bitvect.c --all-internal

Types, field overlays, globals and prototypes the shared headers lack are in the "local declarations" block at the top of switchmd.c, each marked with the header it belongs in. No shared header was edited.

First draft from Ghidra and disassembly. SwMdLowerJumpTable takes the insertion tuple in eax (0 = before the exit tuple), switch and FUNC on the stack (c2sigs' order differs). Profile-record details in SwMdLowerSubSwitch are raw offsets.

| VA | bytes | status | function |
|---|---|---|---|
| 10c63bc0 | 104 | MATCH | SwMdLinearSearchSize |
| 10c63c30 | 63 | diff (aligned 37) | SwMdJumpTableSize |
| 10c63c70 | 128 | diff (aligned 95) | SwMdTwoLevelJumpTable |
| 10c63cf0 | 3392 | diff (aligned 3983) | SwMdLowerJumpTable |
| 10c64a30 | 171 | diff (aligned 144) | SwMdDoCmpAsSub |
| 10c64ae0 | 1306 | diff (aligned 1352) | SwMdLowerSubSwitch |
