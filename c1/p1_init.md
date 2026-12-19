# p1_init.obj: status

`src/c1/p1_init.cpp` holds all 44 rows of c1.dll's p1_init.obj (0x10a2e210 to 0x10a30d7d, 10,898 bytes): initialiser
processing. A stack of `istr` records (`In_stack`, 32 deep) tracks the brace levels; `push_init`/`pop_init` walk into
and out of arrays and structs, `do_init` consumes one expression, statics go to `data_records`, autos become
assignment trees (`init_auto1`, `field_var_init`, `init_scalar`). First draft: **44 of 44 written and compiling; 3 of
41 scored rows MATCH** (the 3 dictionary template rows compile but the generator cannot score them).

All classes, globals and prototypes are in the "local declarations" block at the top of the .cpp (shared header
untouched); the block is to be merged into c1.h.

## Build

```sh
# full file: compile check (the link step of this plain run dies on the 400-character /EXPORT names, after compiling)
python3 tools/ltcg.py c1.dll src/c1/p1_init.cpp --flags "/O2 /MD /Gy /Gr /TP" --tag c1p1init_plain
# scoring: --all-internal cannot forward the three Dictionary<...> template rows (tools/ltcgcpp.py emits
# `&bool __fastcall BucketEq<...>` text), so score a copy with ValueAtKey/Grow removed (declarations kept):
python3 - <<'PY'
s = open('src/c1/p1_init.cpp').read()
a = s.index('// @ 0x10a30b30\ntemplate<class K'); b = s.index('// @ 0x10a30c50')
open('src/c1/zz_p1_init_score.cpp', 'w').write(s[:a] + s[b:])      # delete it afterwards
PY
python3 tools/ltcg.py c1.dll src/c1/zz_p1_init_score.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1p1init
```
(a copy sits in work/decomp/c1_p1_init_parts/p1_init_score.cpp)

## Per function

Size ratios are ours vs original bytes from the last run. Most diffs are register allocation (the original's custom
conventions) and call-site shapes, plus unnamed globals that do not bind.

| VA | size | status | function |
|---|---|---|---|
| 10a2e210 | 627 | diff (608 B) | IsStaticInit |
| 10a2e490 | 99 | diff (96 B) | CheckValidSymbolicInit |
| 10a2e500 | 119 | diff (119 B) | CheckValidStaticInit |
| 10a2e580 | 167 | diff (167 B) | build_struct |
| 10a2e630 | 426 | diff (436 B) | auto_pad |
| 10a2e7e0 | 164 | diff (166 B) | create_intrinsic |
| 10a2e890 | 100 | diff (101 B) | carray_size |
| 10a2e900 | 465 | diff (448 B) | init_auto1 |
| 10a2eae0 | 629 | diff (645 B) | field_var_init |
| 10a2ed60 | 108 | diff (108 B) | init_scalar |
| 10a2edd0 | 109 | MATCH | InternalSetupInit |
| 10a2ee40 | 131 | diff (128 B) | setup_init |
| 10a2eed0 | 82 | diff (89 B) | simple_init |
| 10a2ef30 | 829 | diff (829 B) | InternalSimpleInit |
| 10a2f270 | 227 | diff (208 B) | complex_init |
| 10a2f360 | 1137 | diff (1207 B) | do_init |
| 10a2f7e0 | 226 | diff (160 B) | go_scalar_or_aggregate |
| 10a2f8d0 | 624 | diff (624 B) | push_init |
| 10a2fb40 | 348 | diff (375 B) | FindNextInitMember |
| 10a2fca0 | 1019 | diff (1052 B) | pop_init |
| 10a300a0 | 82 | diff (80 B) | is_carray |
| 10a30100 | 63 | diff (63 B) | is_scalar |
| 10a30140 | 165 | diff (160 B) | new_itos |
| 10a301f0 | 147 | diff (128 B) | push_curly |
| 10a30290 | 261 | diff (265 B) | pop_curly |
| 10a303a0 | 110 | diff (110 B) | skip_lcurly |
| 10a30410 | 498 | diff (496 B) | GetSizeofSkippedMember |
| 10a30610 | 38 | MATCH | get_sub |
| 10a30640 | 97 | diff (96 B) | FinishUserInit |
| 10a306b0 | 63 | diff (63 B) | finish_init |
| 10a306f0 | 392 | diff (384 B) | InternalFinishInit |
| 10a30880 | 177 | diff (160 B) | carray_init |
| 10a30940 | 111 | diff (115 B) | skip_cast |
| 10a309b0 | 68 | diff (68 B) | skip_ptr_sized_casts |
| 10a30a00 | 69 | diff (79 B) | emit_end_of_bitfield |
| 10a30a50 | 210 | diff (219 B) | emit_datarec |
| 10a30b30 | 98 | compiles; not scored (generator cannot forward it) | Dictionary<Symbol_t*,GlobalObjectLifetimeKind_t,...>::ValueAtKey |
| 10a30ba0 | 167 | compiles; not scored | Dictionary<unsigned long,Symbol_t*,...>::Grow |
| 10a30ba0 | 167 | compiles; not scored (ICF alias) | Dictionary<Symbol_t*,GlobalObjectLifetimeKind_t,...>::Grow |
| 10a30c50 | 23 | MATCH | Symbol_t::HasAliasForLocalStaticVariable |
| 10a30c70 | 47 | diff (47 B) | Symbol_t::set_ConstantExpression |
| 10a30ca0 | 60 | diff (60 B) | Type_t::isConstExtendedIntegral |
| 10a30ce0 | 55 | diff (48 B) | Type_t::isCLRcall |
| 10a30d20 | 94 | diff (97 B) | Symbol_t::IsPerProcessOrAppDomain<0> |

## Notes

- The mangled signatures have dead parameters under LTCG (simple_init's Declarator_t and flags, FinishUserInit's
  symbol, FindNextInitMember's symbol in push_init is 0). The registers say which parameter is live; the .cpp comments
  have them (`regs:`).
- `is_scalar` returns 1 for types that take a braced list (struct/union/array-ish flags); the name is the PDB's.
- Unnamed globals (`g_State1/2/3` = 0x10a8af8c/90/94, `g_idAbstract` 0x10a8ae80, PchS/PchC fields) have our names; the
  fields of PchS/PchC used here are declared at their offsets.
- Dictionary<Symbol_t*,unsigned long> (PchS+0x14) is stood in for by `SymSizeFindBucket`/`SymSizeValueAtKey`.
- Unverified guesses: the lifetime passed to `Symbol_t::Copy` in new_itos (LIFE_1), the flag argument of data_records
  (false), the dead token argument of ExplicitTypeConversion (0).
