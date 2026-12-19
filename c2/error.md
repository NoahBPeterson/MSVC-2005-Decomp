# error.obj (src/c2/error.c)

First draft (see docs/c2/decomp.md): every function written in original address order, compiling under `ltcg.py` /LTCG; no byte-matching effort yet.

Build: `python3 tools/ltcg.py c2.dll src/c2/error.c src/c2/bitvect.c --all-internal`

Result: 25 functions written, 25 compiling, 1 MATCH.

No shared header was edited: new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of the .c file.

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10b016e0 | @IsRunningUnderIDE@4 | 123 | compiling, diff |
| 10b01760 | _error | 74 | compiling, diff |
| 10b017b0 | _fatal_sz | 51 | compiling, diff |
| 10b017f0 | _fatal | 69 | compiling, diff |
| 10b01840 | _fatalnoexit | 47 | compiling, diff |
| 10b01870 | @WillEmitWarning@8 | 143 | compiling, diff |
| 10b01900 | _is_known_warning | 62 | compiling, diff |
| 10b01940 | _warning_helper | 355 | compiling, diff |
| 10b01ab0 | _warning | 21 | compiling, diff |
| 10b01ad0 | _warning_sz | 21 | compiling, diff |
| 10b01af0 | @SetUserWarningLevel@8 | 200 | compiling, diff |
| 10b01bc0 | @MergeInlineeWarning@8 | 243 | compiling, diff |
| 10b01cc0 | @GetWarnLevel@4 | 65 | compiling, diff |
| 10b01d10 | @ResetUserWarningLevel@8 | 41 | compiling, diff |
| 10b01d40 | @OutputToFile@8 | 198 | compiling, MATCH |
| 10b01e10 | @OutputToStdErr@4 | 142 | compiling, diff |
| 10b01ea0 | _message | 700 | compiling, diff |
| 10b02160 | _print | 86 | compiling, diff |
| 10b021c0 | _format | 21 | compiling, diff |
| 10b021e0 | _do_format | 797 | compiling, diff |
| 10b02500 | @our_ltoa@16 | 203 | compiling, diff |
| 10b025d0 | @our_ltoaw@16 | 248 | compiling, diff |
| 10b026d0 | @our_lltoa@20 | 194 | compiling, diff |
| 10b027a0 | @io_fatal@12 | 102 | compiling, diff |
| 10b02810 | @check_filename@8 | 60 | compiling, diff |

Notes: `message` is written without the original's __try/__finally (ReleaseMutex in the handler): cl 14.00 under wine hangs compiling it under /LTCG. `get_msg`/`preload_msgs` are other modules' functions; the radix/size register arguments of our_ltoaw and the second argument of check_filename are guessed from the Ghidra output (check_filename is the least certain).
