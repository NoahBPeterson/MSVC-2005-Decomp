# cvtoil.obj: status

`src/c1/cvtoil.cpp` holds all 10 functions of c1.dll's cvtoil.obj (0x10a3cb90 to 0x10a3d7f2, 3,101 bytes): the
DefdFuncs_t records (one per function defined in the translation unit, 20 to a 0x284-byte block from the
GeneralAllocator_t pool), the pass that stoils them after parsing, and the pragma opcodes written to the expression
IL (`op_pragma`, `EmitWarningPragma`).

**10 of 10 written and compiling; 0 MATCH** (first draft). New declarations are in the file's "local declarations" block
(to merge into c1.h): Symbol_t, Id_t, Filename, DefdFuncs_t, GeneralAllocator_t, WorkListItem/WorkListFilename, ILSink
methods, the globals of the module.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/cvtoil.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1cvtoil
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a3cb90 | 199 | diff | CollectDefdFuncs_setup |
| 10a3cc60 | 475 | diff | CollectDefdFuncs |
| 10a3ce40 | 630 | diff | StoilDefdFunc |
| 10a3d0c0 | 205 | diff | StoilDefdFuncs (the life-3 heap reset after each function is VirtualHeap::Reset inlined in the original) |
| 10a3d190 | 116 | diff | WarnUnreferencedLocalOrInlineFuncs |
| 10a3d210 | 141 | diff | fOutputLinenumber |
| 10a3d2a0 | 627 | diff | op_pragma |
| 10a3d520 | 563 | diff | EmitWarningPragma (the original inlines ILSink's varint writer; ours calls chwrite/shwrite) |
| 10a3d760 | 94 | diff | SAClass<GeneralAllocator_t,1>::operator new (template in c1.h) |
| 10a3d7c0 | 51 | diff | WorkList_t::AddToWorkList |

## Notes

- `addSymsToWorkList`'s argument in StoilDefdFunc is a guess (the record's worklist head).
- The anonymous-namespace DiagnosticState_t does not bind (hash differs); same as in p0macros.cpp.
