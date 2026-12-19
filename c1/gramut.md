# gramut.obj (c1.dll)

First draft (2026-12-13): all 32 functions written and compiling; 1 of 32 MATCH (`Type_t::isReference`).
Source: src/c1/gramut.cpp. The classes, globals and prototypes it needs are in its "local declarations" block (not yet
merged into c1.h).

Build:

```
python3 tools/ltcg.py c1.dll src/c1/gramut.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1gramut
```

| VA | function | status |
|---|---|---|
| 10a295e0 | ErrorGivenDeclSpec | diff (the ErrorNumber argument is folded to 0x9d1 in the original; needs a probe caller) |
| 10a29660 | CheckExpressionForEffect | diff |
| 10a29910 | enter_label | diff |
| 10a29970 | get_label | diff |
| 10a299c0 | DefinePartialLabel | diff |
| 10a29a20 | DefineUserLabel | diff |
| 10a29aa0 | MakeMyLabel | diff |
| 10a29b10 | dump_labels | diff |
| 10a29b90 | EHMarkLabels | diff |
| 10a29be0 | void_ptr | diff |
| 10a29c20 | size_term | diff |
| 10a29cb0 | size_const | diff |
| 10a29d30 | align_const | diff |
| 10a29e50 | con_e | diff |
| 10a29eb0 | check_empty_decl | diff |
| 10a29fe0 | AsmDefineLabel | diff |
| 10a2a150 | CanonModifiers | diff |
| 10a2a240 | DefaultSymbol | diff |
| 10a2a370 | Declarator_t::SaveParameterNames | diff |
| 10a2a500 | MakeFunctionUnmanagedIfNeeded | diff |
| 10a2a530 | Declarator_t::MakeSymbol | diff |
| 10a2a970 | MakeAbstractSymbol | diff |
| 10a2a9f0 | IdentifierNotFound | diff |
| 10a2aa60 | ident | diff |
| 10a2ab10 | TreeAMoe | diff |
| 10a2abb0 | BuildIdent | diff |
| 10a2ac90 | ExtensionUse | diff |
| 10a2acd0 | crUniqueId | diff |
| 10a2ad20 | CreateInternalVariable | diff |
| 10a2ae10 | Symbol_t::isAddressed | diff |
| 10a2aea0 | Symbol_t::GetCAttributes | diff |
| 10a2aec0 | Type_t::isReference | MATCH |

Notes:

- Symbol_t / Type_t / s_tree / Declarator_t are drafted from the offsets seen here (comments give the VA); the
  real classes are bigger. Bit flags are written as masks on byte fields (`m_f1` etc.).
- Unsure spots: DefaultSymbol's arguments from ident/IdentifierNotFound (level, lifetime) are guesses;
  CreateInternalVariable's Declarator kind (10) and the on-stack declspec are guesses; TreeAMoe's two
  IncrementRefCount calls are on the symbol (the original's receivers are unclear in Ghidra's C).
- The bit-copy idiom `(a ^ (b ^ a) & m)` is written with COPYBIT; the original's xor-merge form is the usual cause of
  the instruction-count differences.
- anonymous-namespace `DiagnosticState_t` cannot be spelled; dump_labels uses a stand-in class.
