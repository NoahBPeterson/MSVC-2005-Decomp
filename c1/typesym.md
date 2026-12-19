# typesym.obj: status

`src/c1/typesym.cpp` holds all 3 functions of c1.dll's typesym.obj. Declarator_t::TypeSymbol and its two helpers (function check, array decay)

**3 of 3 written and compiling; 0 MATCH** (first draft). New declarations are in the file's "local declarations"
block (to merge into c1.h).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/typesym.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1typesym
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a30d80 | 193 | diff | private: void __thiscall Declarator_t::CheckFunction(void); |
| 10a30e50 | 243 | diff | private: void __thiscall Declarator_t::CheckAndDecayArray(void); |
| 10a30f50 | 1932 | diff | public: void __thiscall Declarator_t::TypeSymbol(void); |

## Notes

- Sizes are close to the original (TypeSymbol 1712 vs 1932 bytes; CheckAndDecayArray 240 vs 243).
- The storage-class field at Declarator_t+0x14 is a signed 3-bit value (-4,-3,-1,0,1,2,3) with modifier bits above; written with SCV/SETSC macros.
- The jump table at 0x10a316d8 (indexed by the signed storage class) has one non-default entry, taken to be class 3.
- The Type_t argument of SubstituteCallingConvention (1) and the lifetime of MakeSymbol (-1) are guesses.
- CheckFunction's hash_type argument is Ghidra's reading of "m_type->quals & 0x1f"; likely wrong.
