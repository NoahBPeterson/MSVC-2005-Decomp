# grammar.obj: status

`src/c1/grammar.cpp` holds all 22 functions of c1.dll's grammar.obj (0x10a1da10 to 0x10a2155b, 14,036 bytes) plus the
two unnamed statics (0x10a204c0, 0x10a206f0: the syntax-error reporters). `PrimaryParser::Parse` is the byte-oriented
yacc skeleton (yyexca/yypact/yyact/yychk/yydef/yyr1/yyr2/yypgo/yyrecover, 0x14b rules, stacks of 0x400 entries in a
0xa818-byte malloc'd block made by `CallPrimaryParser`); every reduction action is written as a `switch (n)` case.
Local declarations (types, globals, callee prototypes) sit at the top of the .cpp for merging into c1.h; the
`TokenStreamStack` of c1.h is renamed around the include because grammar.cpp needs the full class.

**22 of 22 written and compiling; 2 of 22 MATCH** (DecrementParenDepth, SetStorageClass). First draft: nothing was
tuned for bytes.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/grammar.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a1da10 | 10916 | diff (3110 vs 2929 insns; inline operator new vs AllocEven, rule bodies guessed) | PrimaryParser::Parse |
| 10a204c0 | 554 | diff (static, unnamed) | yyerror_unexpected |
| 10a206f0 | 567 | diff (static, unnamed) | yyerror_syntax |
| 10a20930 | 392 | diff | SkipToRcurly |
| 10a20ac0 | 476 | diff | SkipToToken |
| 10a20ca0 | 257 | diff | ClearExternalDefn |
| 10a20db0 | 146 | diff | CallPrimaryParser |
| 10a20e50 | 340 | diff | ReduceFunctionHead |
| 10a20fb0 | 129 | diff | ReducePascalFormal |
| 10a21040 | 139 | diff | ReduceTypeFormal |
| 10a210d0 | 38 | diff (inlined _Buynode/_Incsize) | list<Symbol_t*,..3>::push_back |
| 10a21100 | 38 | diff | list<OmpClauseVarList_t*,..3>::push_back |
| 10a21130 | 119 | diff (original has EH frame + cookie) | list<Symbol_t*,..3>::_Buynode() |
| 10a211b0 | 119 | diff | list<OmpClauseVarList_t*,..3>::_Buynode() |
| 10a21230 | 148 | diff | list<Symbol_t*,..3>::_Buynode(node*, node*, T const&) |
| 10a212d0 | 99 | diff (ICF: three _Incsize instances) | list<CVTypeBuffer_t*,..1> / <OmpClauseVarList_t*,..3> / <Symbol_t*,..3>::_Incsize |
| 10a21340 | 148 | diff | list<OmpClauseVarList_t*,..3>::_Buynode(node*, node*, T const&) |
| 10a213e0 | 101 | diff | AllocSymbol |
| 10a21450 | 75 | diff (16 aligned) | Type_t::addQualifiers |
| 10a214a0 | 17 | MATCH | DecrementParenDepth |
| 10a214c0 | 97 | diff | Declarator_t::Declarator_t(Id_t*, DeclaratorKind_t) |
| 10a21530 | 44 | MATCH | Declarator_t::SetStorageClass |

## Notes and open points

- The list `_Buynode` bodies in the original have an EH frame (security cookie, `__CxxThrowException` on allocation
  failure); ours is compiled without EH. `_Incsize` throws `length_error("list<T> too long")` as in <list>.
- Parse: `freemem(lifetime)` is a stand-in for the heap-reset calls whose callee is not identified; `OmpRelease`
  (0x10a5d670) and `OmpPopDirective` (0x10a605f0) are unnamed in the PDB; the `OmpPrivatizedSyms.Pop` `this`, the
  `build_snode` bool and rule 0x10b's e_token_t constant are guesses.
- yyerror_* use a null `DiagnosticState_t*` for the anonymous-namespace methods (the mangled name cannot match).
- Rules 0x35, 0x45, 0x4c, 0x9b, 0x9e: the `freemem` conditions are as in the Ghidra output (yyerrflag or
  FormalScopeDepth), unchecked against asm for every case.
