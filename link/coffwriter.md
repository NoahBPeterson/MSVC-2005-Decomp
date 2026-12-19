# coffwriter.obj (src/link/coffwriter.cpp)

Writes a module's in-memory object (an `ICOFFObj` view plus the linker's own extra sections) out as a COFF .obj
through an `IFileIO`: file header (or the 56-byte /bigobj header when there are 0xfeff or more sections), section
headers and data, the symbol table with aux records, and the string table. 18 functions (0x423940..0x4268c0,
12,339 bytes; 24 bound rows counting the 8 ICF aliases at 0x424400). First draft: all 18 are written and compile;
**0 MATCH** (2026-12-13, coffwriter.obj-only link). Everything is `diff`.

## Build

    python3 tools/ltcg.py link.exe src/link/coffwriter.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc"

`/EHsc`: WriteCoffSections and both WriteCoffSymbolTableT instances have EH state tables (COMRefPtr destructors);
the three file-local statics (0x49e5e0, 0x49e6b0, 0x49e780) are their `__ehhandler`/unwind funclets.

All declarations (IFileIO, the COM interfaces, SectionInfo, StringTableUnique, IMAGE_FILE/IMAGE_FILE_EX traits,
`__B64`) are in the block at the top of coffwriter.cpp, marked "to merge into the shared headers". COM interfaces
are called by slot (each interface lists the slots used by name, the rest as vfN).

## Functions

| VA | function | status |
|---|---|---|
| 0x423940 | `WriteCoffSections` (regs: pstu ecx, pflags edx) | diff (aligned 1976; 453 vs 505 insns) |
| 0x423ee0 | `WriteWeakAuxSym<IMAGE_FILE_EX>` | diff (aligned 14) |
| 0x423f70 | `WriteExtraSection` | diff (aligned 104) |
| 0x424070 | `WriteCoffObj` | diff (aligned 681) |
| 0x424400 | `COMRefPtr<T>::operator&` x8 (ICOFFAuxSym, ICOFFSymRO, ICOFFSymRW, ICOFFSymTabRO, IEnumAuxSym, IEnumCOFFSymRO, ILinkDataRO, IObjectContrib; one ICF body) | diff (aligned 4 each; original takes the slot in esi) |
| 0x424420 | `WriteCoffSymbolTableT<IMAGE_FILE_EX>` | diff (aligned 6041) |
| 0x425650 | `WriteCoffSymbolTableT<IMAGE_FILE>` | diff (aligned 4747) |
| 0x4266e0 | `WriteAuxSym<IMAGE_FILE>` | diff (aligned 50) |
| 0x426790 | `WriteWeakAuxSym<IMAGE_FILE>` | diff (aligned 19) |
| 0x426820 | `WriteLineNumberAuxSym<IMAGE_FILE>` | diff (aligned 21) |
| 0x4268c0 | `__B64::ConvertToString` | diff (aligned 10; 34 vs 38 insns) |

## Notes

- The two symbol-table writers are one template here; the helpers `WriteAuxFor` / `WriteLineAuxFor` pick the
  per-size behaviour: the /bigobj writer has no WriteAuxSym (a non-absolute symbol with an aux record returns
  E_NOTIMPL 0x80004001) and no line-number aux (the record is fetched and dropped).
- WriteCoffSections' `*pcb` is `ibData_end - ibHdr`, and WriteCoffObj adds it to the data offset, as the binary does.
- WriteCoffObj's `bool` and `ulong` parameters are not used by the code (LTCG folded the one extra section into the
  loop `i < 1`); a probe caller passing the constants is not written.
- `__B64::m_rgchBase64Digits` (0x402640) and `fReproducible` (0x4a5a52) are declared, not defined: unresolved in the
  single-module link.
- Open: register allocation (the original keeps the symbol-table state in ebp/ebx and releases COM pointers
  through the ICF'd `operator&`), the order of the aux-record branches, and the custom conventions of the callees
  from other modules (LookupLongName).
