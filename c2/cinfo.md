# cinfo.obj: status

`src/c2/cinfo.c` holds all 6 functions of c2.dll's cinfo.obj, in address order. CIL (/clr) entry info: native entry symbols and unmanaged-entry data symbols for managed functions callable from native code (CiGetFormalDescrSym, CiCreateNativeEntrySymbol, CiCreateUnmanagedEntryDataSymbol, CiChangeManagedEntryToUnmanaged, CiEmitManagedToNativeEntryAddrData, CiEmitM2NandN2Mentries). First draft: written from the disassembly and Ghidra C, compiles; not tuned.

**6 of 6 written and compiling; 0 MATCH.**

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/cinfo.c src/c2/bitvect.c --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10b07390 | 148 | diff (70 diff aligned) | @CiGetFormalDescrSym@8 |
| 10b07430 | 77 | diff (35 diff aligned) | @CiEmitM2NandN2Mentries@4 |
| 10b07480 | 395 | diff (342 diff aligned) | @CiChangeManagedEntryToUnmanaged@12 |
| 10b07610 | 553 | diff (489 diff aligned) | @CiCreateNativeEntrySymbol@8 |
| 10b07840 | 101 | diff (28 diff aligned) | @CiEmitManagedToNativeEntryAddrData@8 |
| 10b078b0 | 596 | diff (440 diff aligned) | @CiCreateUnmanagedEntryDataSymbol@8 |

## Notes

- Fields of the SSR_FUNC record not yet named in il.h (+0x4c entry info, +0x94 partner, +0x8e flag byte, +0xa0/0xa8, +0xc0) are accessed through SF_* macros in the local block; the CIINFO overlay at +0x4c is new.
- Callee prototypes (is_entrypoint_helper, ModFindL2Ssr, putsym, SsrFixAaAddressed, ...) are declared as other modules declare them; argument registers (s in eax/esi/ebx) are in the comments. putsym is called putsym(Symtab0, s) per p2symtab.c's declaration though c2 passes s in eax.
- CiCreateUnmanagedEntryDataSymbol writes the function key into INITIL+8 (named next in the shared free-list layout).
