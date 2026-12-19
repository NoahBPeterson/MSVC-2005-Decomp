# p0prepro.obj: status

`src/c1/p0prepro.cpp` holds all 26 rows of c1.dll's p0prepro.obj (0x10a14ca0 to 0x10a16f2a, 8,677 bytes): the
preprocessor's directive handling. `preprocess` dispatches on the directive name (#if / #ifdef / #ifndef / #elif /
#else / #endif, #define, #undef, #include, #pragma, #line, #error, #using), `skipto` and `next_control` skip the groups
that are not compiled, `GetIncludeName`, `OpenIncludeFile`, `in_standard` and `CheckFileAtPath` find and open include
files, and `doPoundLineBody` handles #line. The rest are small scanner helpers (skip_cnew, skip_NLonly, chk_newline,
TrimSpaces, fStrCleanCmp, isAbsolutePath).

**26 of 26 written and compiling; 2 of 26 rows MATCH** (first draft: only the build and a look at chk_newline were tried).

All classes and prototypes are in the "local declarations" block at the top of p0prepro.cpp (to be merged into c1.h).
Notes:

- The signatures' parameter order is the mangled one; LTCG moved several parameters into registers (CheckFileAtPath
  takes its buffer in ecx, in_standard its buffer in edi and size in ebx, doPoundInclude its bool in eax). The names
  and meanings of the parameters were worked out from the stack layout and the callers.
- `SearchAlongEnvVar` was compiled in the original with the environment variable name ("LIBPATH") and the buffer
  size folded in; the draft keeps them as parameters.
- `is_pkeyword` numbers: 0 #if, 1 #elif, 2 #else, 3 #endif, 4 #ifdef, 5 #ifndef, 6 #define, 7 #include, 8 #pragma,
  9 #undef, 10 #line, 0xb unknown directive, 0xc #error, 0xd #using (its stream token), 0xe and 0x10 unsupported.
  `skipto` returns 2 at an #elif, 3 at an #else, 4 at the #endif.
- `ifstack` entries: 1 = the group being compiled was taken, 3 = the #else group of a not-taken #if.
- The pIPM slots 0x28 and 0x2c are called noteStartCondCompTrue / noteEndCondCompTrue (names ours).
- chk_newline compiles to the same instructions as the original except for its tail (the original keeps a `push ecx`
  frame and calls skip_cnew instead of jumping to it).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/p0prepro.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1p0prepro
```

## Per function

| VA | size | status | symbol |
|---|---|---|---|
| 10a14ca0 | 102 | diff (45 diff aligned 29 (ours 107 bytes, 31 vs 30 insns)) | ?incr_ifstack@@YIHXZ |
| 10a14d10 | 254 | diff (142 diff aligned 80 (ours 256 bytes, 77 vs 78 insns)) | ?SystemInclude@@YIPAE_N@Z |
| 10a14e10 | 279 | diff (155 diff aligned 199 (ours 272 bytes, 101 vs 106 insns)) | ?PchLexScan@@YIXXZ |
| 10a14f30 | 235 | diff (160 diff aligned 221 (ours 224 bytes, 77 vs 73 insns)) | ?GetIncludeName@@YIPAEW4IncludeContext_t@@PA_N@Z |
| 10a15020 | 213 | diff (132 diff aligned 135 (ours 220 bytes, 61 vs 63 insns)) | ?printHeaderName@@YIXHPAE@Z |
| 10a15100 | 555 | diff (433 diff aligned 402 (ours 620 bytes, 187 vs 208 insns)) | ?OpenIncludeFile@@YIHPAE_N0I@Z |
| 10a15330 | 358 | diff (257 diff aligned 329 (ours 192 bytes, 103 vs 64 insns)) | ?MakeP0IncludeDirective@@YIPBVToken@@XZ |
| 10a154a0 | 2392 | diff (1410 diff aligned 2060 (ours 2272 bytes, 699 vs 636 insns)) | ?preprocess@@YIPBVToken@@XZ |
| 10a15e00 | 684 | diff (434 diff aligned 478 (ours 711 bytes, 210 vs 215 insns)) | ?doPoundLineBody@@YIPBVToken@@XZ |
| 10a160b0 | 31 | MATCH | ?doPoundInclude@@YIPBVToken@@PAE_N@Z |
| 10a160d0 | 232 | diff (155 diff aligned 195 (ours 224 bytes, 86 vs 81 insns)) | ?skipto@@YIHH@Z |
| 10a161c0 | 807 | diff (691 diff aligned 887 (ours 752 bytes, 259 vs 250 insns)) | ?CheckFileAtPath@@YIHPAE0_N10I1@Z |
| 10a164f0 | 243 | diff (225 diff aligned 226 (ours 240 bytes, 86 vs 87 insns)) | ?in_standard@@YIHPAE_N0I11@Z |
| 10a165f0 | 448 | diff (350 diff aligned 267 (ours 384 bytes, 151 vs 123 insns)) | ?SearchAlongEnvVar@@YI_NPBD0PADI@Z |
| 10a167b0 | 150 | diff (129 diff aligned 110 (ours 144 bytes, 66 vs 64 insns)) | ?GetEnvVarPath@@YIPADPBDPADI@Z |
| 10a16850 | 64 | diff (40 diff aligned 22 (ours 64 bytes, 21 vs 21 insns)) | ?chk_newline@@YIXPBD@Z |
| 10a16890 | 119 | diff (52 diff aligned 78 (ours 131 bytes, 41 vs 49 insns)) | ?skip_quoted@@YIXE@Z |
| 10a16910 | 506 | diff (248 diff aligned 286 (ours 508 bytes, 133 vs 135 insns)) | ?next_control@@YI?AW4e_token_t@@XZ |
| 10a16b10 | 374 | diff (278 diff aligned 413 (ours 409 bytes, 123 vs 133 insns)) | ?do_defined@@YIHPAUId_t@@@Z |
| 10a16c90 | 96 | diff (82 diff aligned 118 (ours 131 bytes, 29 vs 36 insns)) | ?skip_cnew@@YIXXZ |
| 10a16cf0 | 154 | diff (80 diff aligned 100 (ours 144 bytes, 46 vs 45 insns)) | ?handle_backslash_newline_in_slash_comment@@YIXXZ |
| 10a16d90 | 119 | diff (82 diff aligned 59 (ours 132 bytes, 34 vs 37 insns)) | ?skip_NLonly@@YIXXZ |
| 10a16e10 | 74 | diff (70 diff aligned 49 (ours 85 bytes, 34 vs 42 insns)) | ?TrimSpaces@@YIPAEPAE0@Z |
| 10a16e60 | 104 | diff (109 diff aligned 91 (ours 115 bytes, 52 vs 57 insns)) | ?fStrCleanCmp@@YI_NPAE0@Z |
| 10a16ed0 | 26 | written (no scored row: compiler-generated or folded) | ??$sprintf@$0EAB@@@YAHAAY0EAB@DPBDZZ |
| 10a16ef0 | 58 | MATCH | ?isAbsolutePath@@YI_NPAE@Z |
