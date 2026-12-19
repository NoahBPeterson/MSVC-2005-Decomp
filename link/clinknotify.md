# clinknotify.obj (link.exe)

First draft (2026-12-13). `src/link/clinknotify.cpp`: 3 functions, 3 written and compiling, 0 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/clinknotify.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x004220a0 | 104 | `?QueryInterface@CLinkNotify@@UAGJABU_GUID@@PAPAX@Z` | 38 diff  aligned 44 |
| 0x00422110 | 604 | `?OnError@CLinkNotify@@UAGJPAUILinkError2@@@Z` | 458 diff  aligned 460 |
| 0x00422370 | 556 | `?OnStatus@CLinkNotify@@UAGJKK@Z` | 205 diff  aligned 137 |
