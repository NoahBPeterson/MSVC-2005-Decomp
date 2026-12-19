# dnutils.obj (c2.dll 14.00.50727.762) -> src/c2/dnutils.c

First draft: all 4 named functions and both file-local statics are written, in address order, and compile.
dnutils.obj comes from dnutils.lib (a C++ library; free functions, `__stdcall`), so the obj column of
work/index/c2.dll.csv is the .lib path: the rows are the `.\ReleaseX86\dnutils.obj` module (0x10cd5c70..0x10cd654c).
The `// @ 0x<va> name` markers bind the C names to the C++ decorated ones for tools/ltcg.py.

Build: `python3 tools/ltcg.py c2.dll src/c2/dnutils.c src/c2/bitvect.c --all-internal`

| VA | function | status |
|---|---|---|
| 10cd5c70 | ClassifyDName (static, 222 bytes) | diff (168 of 222 bytes aligned) |
| 10cd5d50 | IsMSILSymbol | diff |
| 10cd5d70 | ConvertManagedName (static, 1289 bytes; machine in eax) | diff (966 of 1289 bytes aligned; ours 1232 bytes) |
| 10cd6280 | ConvertDName | diff |
| 10cd6320 | GetAssemblyRefFromName | diff (COM calls through the vtable of IMetaDataEmit / IMetaDataAssemblyImport) |
| 10cd6500 | GetAssemblyRefForMSCORLIB | MATCH |

Notes: coff.c declares IsMSILSymbol `__fastcall`; the original is `__stdcall` (ret 4, argument on the stack at the call
sites in c2), which is what dnutils.c defines. Local declarations at the top of the .c are to be merged into the
shared headers.
