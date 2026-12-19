# export.obj (src/link/export.cpp)

The /EXPORT: option and .def EXPORTS directives, 0x44dc00..0x44e693. ParseExportDirective splits
"name[=internal][,@ordinal[,NONAME]][,DATA|PRIVATE]" and calls AddExportToSymbolTable, which defines the export in the
import library's symbol table (a pseudo module with an empty contribution carries the definitions). FSameExport
compares a repeated export with the first definition; WarnExports warns for "??_E/??_G" names and the special DLL entry
points (DllCanUnloadNow, DllGetClassObject, ... table at 0x401b18, read here as rgszSpecialExports).

Several callees take their `this` in odd registers (PlibNew/PmodCreate/PconNew are called with g_pimplib or the new MOD
as `this` and the real image as an argument); the draft keeps that with casts and comments. The diffs are mostly the
inlined strcmp/strchr/strlen sequences and register allocation.

**4 function rows written and compiling; 0 MATCH** (first draft, 2026-12-13; 0 / 4 bound functions MATCH  (LTCG, flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc, all internal); 6 written, 2 absent (0 original functions), 0 unbound).

## Build

    python3 tools/ltcg.py link.exe src/link/export.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of export.cpp (not merged into link.h: several agents work at once).

## Functions

| VA | bytes | symbol | status |
|---|---|---|---|
| 0x0044dc00 | 507 | `?WarnExports@@YGXPAUEXTERNAL@@PBDPBGK@Z` | 406 diff  aligned 260  (ours 368 bytes, 150 vs 129 insns) |
| 0x0044de00 | 443 | `?FSameExport@@YG_NPAUEXTERNAL@@PBD1_NW4EMODE@@K22@Z` | 364 diff  aligned 271  (ours 416 bytes, 174 vs 167 insns) |
| 0x0044dfc0 | 1113 | `?AddExportToSymbolTable@@YGXPBG0_NW4EMODE@@K01PAVIMAGE@@1@Z` | 869 diff  aligned 672  (ours 1056 bytes, 379 vs 376 insns) |
| 0x0044e420 | 627 | `?ParseExportDirective@@YGXPBGPAVIMAGE@@_N0@Z` | 422 diff  aligned 366  (ours 627 bytes, 203 vs 206 insns) |
