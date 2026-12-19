# typebldr.obj: status

`src/c1/typebldr.cpp` holds all 14 functions of c1.dll's typebldr.obj. The grammar's type builder (GrammarTypeBuilder, GTBFormalList) and two Type_t helpers.

**14 of 14 written and compiling; 0 MATCH** (first draft). New declarations are in the file's "local declarations"
block (to merge into c1.h).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/typebldr.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1typebldr
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a44870 | 140 | diff | public: void __thiscall GTBFormalList::AddFormal(class Symbol_t *) |
| 10a44900 | 115 | diff | public: void __thiscall GrammarTypeBuilder::AddPointerTo(class GTBModifiers const &, class GTBModifiers const &) |
| 10a44980 | 149 | diff | private: void __thiscall GrammarTypeBuilder::CheckToAddArray(class Type_t *) |
| 10a44a20 | 104 | diff | public: void __thiscall GrammarTypeBuilder::AddArrayOf(__int64) |
| 10a44a90 | 252 | diff | private: void __thiscall GrammarTypeBuilder::CheckToAddFunction(class Type_t *) |
| 10a44b90 | 164 | diff | public: void __thiscall GrammarTypeBuilder::AddFunctionReturning(class GTBFormalList *) |
| 10a44c40 | 36 | diff | public: void __thiscall GrammarTypeBuilder::AddDeclaratorModifiers(class GTBModifiers const &) |
| 10a44c70 | 207 | diff | public: void __thiscall GrammarTypeBuilder::SetDeclSpecifiers(struct declspec_t const &) |
| 10a44d40 | 374 | diff | private: void __thiscall GrammarTypeBuilder::LinkDeclaratorIndirsToCoreTypeIndirs(void) |
| 10a44ec0 | 121 | diff | private: unsigned short __thiscall GrammarTypeBuilder::CheckCallingConvention(class Type_t const *, unsigned short) |
| 10a44f40 | 724 | diff | private: void __thiscall GrammarTypeBuilder::ProcessCallingConventions(void) |
| 10a45220 | 170 | diff | public: void __thiscall GrammarTypeBuilder::FinishType(void) |
| 10a452d0 | 53 | diff | public: class Type_t const * __thiscall Type_t::CommitAll(class Type_t const *) |
| 10a45310 | 58 | diff | public: class Type_t const * __thiscall Type_t::updateTypedef(class Symbol_t *) const |

## Notes

- Sizes of most functions already equal the original's (CheckToAddFunction 252, SetDeclSpecifiers 207, Link... 374).
- CheckToAddFunction's and Link...'s Type_t* argument is dead in the original (the node checked is m_tail); AddPointerTo's
  two-argument order (esi, edi) is a guess.
- GrammarTypeBuilder's layout: +0 core type, +4/+8 declarator chain, +0xc modifiers, +0x1c copy of the specifier class_t,
  +0x34 symbol for diagnostics, +0x38 result, +0x3c flags, +0x40 id.
- CheckToAddFunction's jump table (0x10a44b78) was read from the image: 0x101/0x105 error 0x82b, 0x102, 0x103 error 0x82c.
