# cmdline.obj (src/link/cmdline.cpp)

link.exe's argument-string parser (`name:key=val,key=val` into an ARP) and the incremental-link switch checks:
`CheckAndUpdateLinkerSwitches` compares the previous link's IMAGE switch records with the new ones and copies the values
that may change; `TransferLinkerSwitchValues` copies the previous link's state into a fresh IMAGE (re-allocating the lists).
0x422a50-0x42392f. First draft (2026-12-13): all 7 functions written and compile; **0 of 7 MATCH** (built alone).

## Build

    python3 tools/ltcg.py link.exe src/link/cmdline.cpp --all-internal --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

Declarations are in the "local declarations" block at the top of the .cpp (ARP, NAME_LIST, the IMAGE+0x148 / +0x200
switch records, FLD() raw field access on IMAGE), not link.h.

## Functions

| va | function | status |
|---|---|---|
| 0x422a50 | ParpParseSz | diff (same insn count; aligned 209 of 403 bytes) |
| 0x422bf0 | FNumParp | diff (custom regs: string in edx) |
| 0x422c20 | FNum64Parp | diff (custom regs eax/ecx/edi) |
| 0x422c80 | FIncludeInList | diff (custom: image in eax, sz in ebx) |
| 0x422cc0 | AddFileArgs | diff (custom: image in eax) |
| 0x422d30 | CheckAndUpdateLinkerSwitches | diff (468 vs 478 insns); the register-passed list arguments of FArgOnList / FUtf8ArgOnList / FMatchDefaultLib are guessed |
| 0x423430 | TransferLinkerSwitchValues | diff; Malloc / Strdup / SzAdd are not inlined when built alone (704 vs 1289 bytes) |

## Notes

- IMAGE offsets (all [I] unless noted): 0x148 switch record (0xb8 bytes), 0x200 given-switch flags + lists (0x34 bytes),
  0x208 /INCLUDE list, 0x23c input files, 0x248 default-lib list, 0x24c libs, 0x250 symbol table (ST, +0xc is its HT),
  0x230 alternate names (node: from, to, next, flag), 0x38c manifest file, 0x3d8 manifest dependency list.
- g_pdti (+0x5c) is the delay-load DLL name list: FSameDelayLoadDllsList takes it.
- Not resolved while built alone: every callee in another module (AddAlternateName, FArgOnList, FExportsChanged, ...).
