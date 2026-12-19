# dict.obj: status

`src/c1/dict.cpp` holds all 11 functions of c1.dll's dict.obj (0x10a316e0 to 0x10a318d5): pointer-keyed hash tables
(`s_dict_t`, `Assoc_t` chains), the hash/equality function tables, and `SAClass<Assoc_t,1>::operator new` (the pooled
allocator instantiated here). Declarations are in `src/c1/c1.h` (dict.obj block). Stand-in caller: `probe_dict.cpp`.

**11 of 11 written and compiling; 9 MATCH** (8 functions + folded aliases: 13 rows, 9 MATCH counting ICF aliases
as rows in `c2score.py --bin c1.dll`).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/dict.cpp src/c1/nheapall.cpp src/c1/probe_dict.cpp src/c1/probe_error.cpp \
    --all-internal --flags "/O2 /MD /Gy /Gr /TP"
python3 tools/c2score.py --bin c1.dll --modules dict
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a316e0 | 104 | MATCH | DictNew (lifetime folded to 0 by LTCG: probe_dict passes LIFE_0) |
| 10a31750 | 84 | diff (14 aligned) | DictAtKeyPutValue |
| 10a317b0 | 50 | MATCH | DictValueAtKey |
| 10a317f0 | 63 | MATCH | DictFindAssoc |
| 10a31830 | 11 | MATCH | AliasHash = PtrHash (ICF) |
| 10a31840 | 8 | MATCH | AliasEq = PtrEq = NumericKeyEq (ICF) |
| 10a31850 | 3 | MATCH | NumericKeyHash |
| 10a31860 | 117 | diff (48 aligned) | SAClass<Assoc_t,1>::operator new |

## Notes

- DictNew is bracketed `NOINL1 ... INL`, DictAtKeyPutValue and DictValueAtKey `NOINL ... INL`: without them our
  LTCG inlines more than the original did.
- DictAtKeyPutValue: missing the `push ecx`/`pop ecx` 8-byte stack pad (it inherits alignment from the allocator
  chain, see docs/c1/decomp.md "8-byte stack alignment"), and the SAClass `operator new` call passes life in edx and
  the size in ecx where the original passes only eax (size parameter dropped by LTCG).
- SAClass<Assoc_t,1>::operator new: needs GetAlignedPages's custom convention (eax/ebx/esi) and the same pad; it is
  an operator, so ltcgcpp exports it instead of forwarding, which keeps its dead size parameter.
