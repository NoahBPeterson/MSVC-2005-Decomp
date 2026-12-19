# esu.obj: status

`src/c1/esu.cpp` holds all 18 functions of c1.dll's esu.obj. Tag (enum/struct/union) definition and reference, the nested class-definition stack, HFA detection and small symbol helpers.

**18 of 18 written and compiling; 0 MATCH** (first draft). New declarations are in the file's "local declarations"
block (to merge into c1.h).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/esu.cpp --flags "/O2 /MD /Gy /Gr /TP"  --tag c1esu
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a246c0 | 119 | diff | public: class Symbol_t * __thiscall ParseCESUHead::DefineEsuInTable(struct Id_t *, unsigned short, void (__thiscall SymbolTableManager_t::**)(class Symbol_t *) const, enum class_type_e) |
| 10a24740 | 182 | diff | class Symbol_t * __fastcall DefineTagSymbol(class Symbol_t *, unsigned short, enum class_type_e) |
| 10a24800 | 632 | diff | class Symbol_t * __fastcall StartCSUDefinition(class Symbol_t *, class Type_t const *) |
| 10a24a80 | 129 | diff | struct Id_t * __fastcall GenerateUniqueNameForUnnamedClass(void) |
| 10a24b10 | 309 | diff | class Symbol_t * __fastcall DefinePartialTag(struct Id_t *, unsigned short, void (__thiscall SymbolTableManager_t::**)(class Symbol_t *) const, unsigned char) |
| 10a24c50 | 75 | diff | class Symbol_t * __fastcall CheckEsu(class Symbol_t *, unsigned short, enum class_type_e) |
| 10a24ca0 | 128 | diff | class Symbol_t * __fastcall ReferenceEsu(struct Id_t *, unsigned short, void (__thiscall SymbolTableManager_t::**)(class Symbol_t *) const, enum class_type_e) |
| 10a24d20 | 134 | diff | class Type_t const * __fastcall LeaveEnum(void) |
| 10a24db0 | 560 | diff | class Type_t const * __fastcall EndCSUDefinition(void) |
| 10a24fe0 | 99 | diff | enum HFA_t __fastcall GetHFAType(class Type_t const *) |
| 10a25050 | 201 | diff | void __fastcall FigureHFAType(class Symbol_t *) |
| 10a25120 | 26 | diff | int __cdecl sprintf<4108>(char (&)[4108], char const *, ...) |
| 10a25140 | 73 | diff | public: bool __thiscall MemberIterator_t::Iterate(void) |
| 10a25190 | 37 | diff | public: virtual bool __thiscall InstanceDataMemberIterator_t::IsMemberRequiredKind(void) const |
| 10a251c0 | 70 | diff | public: unsigned short __thiscall Symbol_t::get_align(void) const |
| 10a25210 | 69 | diff | public: void __thiscall SymbolTableManager_t::EnterSymbolInEnclosingScope(class Symbol_t *) const |
| 10a25260 | 111 | diff | public: static void * __fastcall SAClass<class SymbolAllocator_t, 1>::operator new(unsigned int, enum lifetime_e) |
| 10a252d0 | 45 | diff | public: void __thiscall Symbol_t::put_isDefined(bool) |

## Notes

- Built WITHOUT --all-internal: tools/ltcgcpp.py cannot declare forwarders for DefineEsuInTable, DefinePartialTag and
  ReferenceEsu (their `pEnter` parameter is a pointer to a pointer to a member function; param_decl only knows `(*)`), so
  the wrapper fails to compile. Without forwarders the custom-convention functions are exported with the standard
  convention and none can MATCH.
- `this` of ParseCESUHead::DefineEsuInTable is dead and dropped by LTCG; id arrives in ecx, bt in edx, pEnter in eax.
- DefinePartialTag's `unsigned short` is the tag's class_type code (callers pass ct), stored in the declarator at +0x34.
- SAClass<SymbolAllocator_t,1>::operator new (0x10a25260) is the c1.h template instantiated by StartCSUDefinition.
- FigureHFAType builds the iterator on the stack as the original does; our constructor is not the original's (unbound ??0 lines).
