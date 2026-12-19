# dll.obj (c2.dll DLL entry points and start-up/abort plumbing)

Source: src/c2/dll.c. First draft, all 10 functions written.

Build: `python3 tools/ltcg.py c2.dll src/c2/dll.c src/c2/bitvect.c --all-internal`

Status: the compile step succeeds (work/ltcg/dll/dll.obj is produced), but the link/compare step of ltcg.py
never finished (hung for 30+ minutes on two attempts, probably the /DLL link with DllMain defined), so no
per-function MATCH/diff was recorded. All functions are therefore "compiling, not scored".

| function | VA | status |
|---|---|---|
| DllMain | | compiling, not scored |
| DoStartupInits | | compiling, not scored |
| InvokeCompilerPass | | compiling, not scored |
| InvokeCompilerPassW | | compiling, not scored |
| WriteMessage | | compiling, not scored |
| OKToHandleCtrlC | | compiling, not scored |
| CheckForAbort | | compiling, not scored |
| AbortCompilerPass | | compiling, not scored |
| DllInitLtcg | | compiling, not scored |
| DllGetObjHandler | | compiling, not scored |

Notes: op_new/op_delete and CC2_ExternalQueryInterface stand in for C++ operator new/delete and a C++ method;
the message strings at 0x10d01504/0x10d01528 are inferred; DoStartupInits and InvokeCompilerPass(W) use __try/__except.
