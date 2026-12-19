# c1.dll p0keys.obj

First-draft C++ in `src/c1/p0keys.cpp` (8 functions, keyword and pragma tables generated from the image by work/decomp/c1_p0keys_parts/gen.py). Build:

```
python3 tools/ltcg.py c1.dll src/c1/p0keys.cpp --flags "/O2 /MD /Gy /Gr /TP /DC1_SKIP_LONG_NAMES" --all-internal --tag c1p0keys
```

`/DC1_SKIP_LONG_NAMES` leaves out `dict_new<TokDict_t,127,128>` whose /EXPORT name exceeds 255 characters (tools/msvc.py crashes with Errno 36). It is written but not link-verified.

| VA | result | function |
|---|---|---|
| 10a096f0 | diff (796 vs 796 insns) | KeywordDefs_t::GetKeywordTable |
| 10a0ac00 | diff (399 vs 368 bytes) | AddKeywordsToIdTable |
| 10a0ad90 | diff | is_pkeyword |
| 10a0ae30 | diff | is_pragma |
| 10a0aec0 | diff | InitKeywords |
| 10a0af40 | MATCH | GetDeclspecName |
| 10a0af70 | diff (452 vs 448 bytes) | GetTokenForDisabledKeyword |
| 10a0b130 | not link-verified | dict_new<TokDict_t,127,128> |
