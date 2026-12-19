# c1.dll omp.obj

OpenMP front end (`#pragma omp`): directive/clause parsing, structured-block bookkeeping, the privatization stack
(`OmpPrivatizedSyms_t`) and the `__vcomp_*` runtime-call lowering. c1.dll 0x10a5c860-0x10a62330 (+ two EH funclets at
0x10a6df10/0x10a6df30). Source: `src/c1/omp.cpp`.

Build / check:

    python3 tools/ltcg.py c1.dll src/c1/omp.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal

Result: compiles and links; 64 bound functions, **2 MATCH** (`SymSearchTreeChecker::CheckNode`, `LocalContext::Apply`),
the other 62 diff (first draft, no byte-matching attempted). 166 functions written, 131 `absent` (inlined library code).

Counting: the harness listed 53 functions plus the 19 continuation rows below; omp.cpp defines the 59 omp functions and
uses `std::map` for the tree.

## STL and dictionary rows (continuation)

`OmpVarMap_t` is now the real `std::map<Symbol_t*, int, less, stl::STLAlloc_t<pair<Symbol_t* const, int>, 2>>` (built with
`_SECURE_SCL 0`, as the original's iterators are one pointer). All 12 tree rows (10a61840 operator[], 10a618b0 insert,
10a61970 erase, 10a61ca0 insert(hint), 10a61dc0 _Insert, 10a61fd0 _Lrotate, 10a62020 _Max, 10a62040 _Rrotate, 10a62090 and
10a62170 _Buynode, 10a62120 _Inc, 10a62210 _Dec) come from that instantiation: written and compiling, but this compiler
inlines them, so they show as `absent` (not separate functions, no MATCH). A small std::_Bidit / std::pair<iterator,bool>
specialization block (stand-in glue, marked in the source) lets tools/ltcgcpp.py's `(void*)` forwarders compile.

| address | what | status |
|---|---|---|
| 10a61840-10a62210 (12 rows) | std::map / _Tree members | compiling (inlined, absent) |
| 10a61c20, 10a61c60 (x2 ICF), 10a62270 (x2 ICF) | `Dictionary::ValueAtKey` x3, `dict_new<..., 31, 32>` | written as inline helpers `SingleUnderscoreToken`, `OmpDictFind`, `NewOmpDict` (forwarders for function-pointer template args do not parse) |
| 10a622c0, 10a62310 | `std::out_of_range::_Doraise`, copy constructor | from `<stdexcept>`; library code, absent |
| 10a6df10, 10a6df30 | `__ehhandler$` stubs | compiler-generated, no source |

## Per function

MATCH: 10a5f020 (`SymSearchTreeChecker::CheckNode`), 10a60110 (`LocalContext::Apply`). Everything else compiles and
differs. Unwritten pieces inside written functions:

- `Privatize` (10a61360): the private-copy creation is `MakePrivateCopy`, an approximation (Declarator_t + declspec +
  GrammarTypeBuilder::FinishType; the g_alignDict alignment lookup is not modelled).
- `CheckVarForClause` (10a5dd30): the per-clause class-type checks (a jump table in the original) are only partly
  decoded.
- `OmpForCheckCondition` (10a5e6a0) and `OmpForLoopStart` (10a5e820): the relational/assignment operator switches use
  jump tables that Ghidra did not decode; the shape is right, the per-operator flag values are approximate.
- Several `Convert(...)` calls pass placeholder arguments (the real ones come in custom registers).

| address | function | status |
|---|---|---|
| 10a5c860 | ClassifyOmpToken | diff |
| 10a5c9f0 | ParsePragmaOmp | diff |
| 10a5d000 | TokenText | inlined (absent) |
| 10a5d020 | ParseDefaultClause | diff |
| 10a5d120 | ParseScheduleClause | diff |
| 10a5d290 | ParseParenExpr | diff |
| 10a5d390 | ParseReductionClause | diff |
| 10a5d4e0 | ParseVarList | diff |
| 10a5d620 | SkipToCloseParen | diff |
| 10a5d670 | InjectStream | diff |
| 10a5d7b0 | OmpLeaveStructuredBlock | diff |
| 10a5d800 | OmpBoolArgExpr | diff |
| 10a5d8e0 | OmpIntArgExpr | diff |
| 10a5d990 | OmpCheckIdent | diff |
| 10a5da00 | OmpCheckDataSharingArgLists | diff |
| 10a5dd30 | CheckVarForClause | diff |
| 10a5e1c0 | OmpParallelInjectStreams | diff |
| 10a5e1f0 | OmpEmitParallel | diff |
| 10a5e530 | OmpForCheckInit | diff |
| 10a5e6a0 | OmpForCheckCondition | diff |
| 10a5e820 | OmpForLoopStart | diff |
| 10a5ee80 | FindLoopStep | diff |
| 10a5eff0 | CheckLoopInvariant | diff |
| 10a5f020 | SymSearchTreeChecker::CheckNode | MATCH |
| 10a5f040 | DefaultNoneTreeChecker::CheckNode | diff |
| 10a5f060 | OmpForLoopEnd | diff |
| 10a5f0d0 | OmpEmitSections | diff |
| 10a5f2f0 | OmpEmitSection | diff |
| 10a5f380 | OmpEmitSectionStructuredBlock | diff |
| 10a5f3c0 | OmpEmitSectionsEnd | diff |
| 10a5f480 | OmpEmitSingle | diff |
| 10a5f540 | OmpEmitSingleEnd | diff |
| 10a5f5a0 | ParseCriticalDirective | diff |
| 10a5f740 | OmpEmitCritical | diff |
| 10a5fa60 | OmpEmitCriticalEnd | diff |
| 10a5faa0 | OmpEmitAtomic | diff |
| 10a5fcc0 | ParseVarListDirective | diff |
| 10a5fe60 | OmpEmitFlush | diff |
| 10a60000 | CheckThreadprivateSym | diff |
| 10a600a0 | OmpHandleThreadPrivate | diff |
| 10a60110 | LocalContext::Apply | MATCH |
| 10a60130 | ApplyPrivates | diff |
| 10a60280 | FirstprivateOne | diff |
| 10a60500 | ReductionIdentity | diff |
| 10a605f0 | EmitReductions | diff |
| 10a608a0 | EmitLastprivate | diff |
| 10a609b0 | LastprivateOne | diff |
| 10a60b50 | EmitCopyin | diff |
| 10a60c50 | CopyinOne | diff |
| 10a60e70 | EmitCopyprivate | diff |
| 10a60f50 | CopyprivateOne | diff |
| 10a61250 | OmpPrivatizedSyms_t::Push | diff |
| 10a61290 | Pop | diff |
| 10a61360 | Privatize | diff |
| 10a615a0 | IsPrivate | diff |
| 10a61620 | GetValue | diff |
| 10a61670 | ReplacementPair | diff |
| 10a61720 | IsParallelReduction | diff |
| 10a61750 | CheckAvailable | diff |
