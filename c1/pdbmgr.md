# pdbmgr.obj: status

pdbmgr.obj (0x10a5b6c0 to 0x10a5c858): PDBManager_t (the front end's handle on the .pdb, its type server, the minimal-rebuild engine and .idb, through mspdb80 vtable slots) and ContribDB (the /fe/contrib/pch stream recording when each PCH contributor was built).

All 21 rows of the obj are written in `src/c1/pdbmgr.cpp` (every function in address order, with `// @ 0x<va>` markers); new classes, globals and prototypes are in its "local declarations" block, to merge into the shared headers.

**1 of 21 rows MATCH** (first draft: written faithfully from the Ghidra C and the disassembly, untuned).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/pdbmgr.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1pdbmgr
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a5b6c0 | 135 | diff | ?OpenPDBFile@PDBManager_t@@QAE_NPADPAUPDBSIG@@PAKJ0_N@Z |
| 10a5b750 | 400 | diff | ?OpenSomePDB@PDBManager_t@@AAE_NPADPAPAUPDB@@_NJ02@Z |
| 10a5b8e0 | 159 | diff | ?PdbError@PDBManager_t@@SIXPADJPAG@Z |
| 10a5b980 | 201 | diff | ?CloseNameServer@PDBManager_t@@QAEXXZ |
| 10a5ba50 | 170 | diff | ?OpenTypeServer@PDBManager_t@@QAE_NXZ |
| 10a5bb00 | 248 | diff | ?CloseTypeServer@PDBManager_t@@QAEXXZ |
| 10a5bc00 | 188 | diff | ?OpenMREngine@PDBManager_t@@QAE_NAAV1@@Z |
| 10a5bcc0 | 267 | diff | ?CloseMREngine@PDBManager_t@@QAEX_N@Z |
| 10a5bdd0 | 84 | MATCH | ?Cleanup@PDBManager_t@@QAEXXZ |
| 10a5be30 | 119 | diff | ?OpenPCHContribDB@PDBManager_t@@AAE_NXZ |
| 10a5beb0 | 82 | diff | ?QueryPCHContributor@PDBManager_t@@QAE_NPBDPA_J@Z |
| 10a5bf10 | 63 | diff | ?RecordPCHContributor@PDBManager_t@@QAEXPBD_J@Z |
| 10a5bf50 | 89 | diff | ?Commit@PDBManager_t@@QAE_NXZ |
| 10a5bfb0 | 123 | diff | ?Open@ContribDB@@SI_NPAUPDB@@PBDPAPAV1@@Z |
| 10a5c030 | 96 | diff | ??1ContribDB@@AAE@XZ |
| 10a5c090 | 616 | diff | ?loadStream@ContribDB@@AAE_NXZ |
| 10a5c300 | 573 | diff | ?storeStream@ContribDB@@AAE_NXZ |
| 10a5c540 | 412 | diff | ?Record@ContribDB@@QAE_NPBDPBXJ@Z |
| 10a5c6e0 | 190 | diff | ?Query@ContribDB@@QAE_NPBDPAPBXPAJ@Z |
| 10a5c7a0 | 76 | diff | ?formIDBName@@YIXPAD@Z |
| 10a5c7f0 | 105 | diff | ?CommitPDBFile@PDBManager_t@@QAE_NXZ |

## Notes

- mspdb80 interfaces (PDB, DBI, TPI, MREngine, streams) are called through raw vtable slots (`CallV<R>(obj, byteOffset, ...)`), as cpimport does for the metadata COM interfaces.
- Buffer / TextBuffer (the growable buffer ContribDB::loadStream/storeStream use, with the function-local-static default allocator) are declared minimally; their constructors are not inlined as in the original.
- Several functions operate on globals the original's callers fold in (pIDBMgr for the Close*/OpenMREngine group, TPIMgr for OpenTypeServer/CloseTypeServer/RecordPCHContributor); here they are written as members that use those globals.
- FullPath's argument order (0x10a09070) is from the call site, not confirmed.
