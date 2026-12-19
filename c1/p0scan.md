# p0scan.obj: status

`src/c1/p0scan.cpp` holds all 32 functions of c1.dll's p0scan.obj (0x10a16f30 to 0x10a19c62, 11,338 bytes): the scanner's
string and character constants (`str_const`, `char_const`, `escape`, `PreprocessString`), numeric constants (`getnum`,
`get_real`, `CheckInteger` and the type choosers `uc_size`/`c_size`/`l_size`/`sized_iconst`/`u_size`), newline and
comment handling (`do_newline`, `checknl`, the comment dumpers and skippers) and a few conversions.

**First draft: 32 of 32 written and compiling; 4 of 32 MATCH** (CheckStringBuffer, CopyStringTokenValue,
skip_cwhite_special, ANSIToW). Declarations are in the "local declarations" block at the top of the .cpp (not yet merged
into c1.h): this module renames c1.h's `Position` / `TokenStreamStack` / `tokenInputStack` for the include and
declares fuller versions (Position needs a constructor for CheckStringBuffer's static local; the stack needs its top node).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/p0scan.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a16f30 | 80 | MATCH | CheckStringBuffer |
| 10a16f80 | 116 | diff | appendMBcharWide |
| 10a17000 | 56 | MATCH | CopyStringTokenValue |
| 10a17040 | 570 | diff | PreprocessString |
| 10a17280 | 262 | diff | char_const |
| 10a17390 | 250 | diff | get_FUNCDNAME |
| 10a17490 | 209 | diff | get_FUNCSTRING |
| 10a17570 | 208 | diff | convertPrefixedString |
| 10a17640 | 268 | diff | ConvertWideCharToANSI |
| 10a17750 | 1426 | diff | str_const |
| 10a17cf0 | 325 | diff | str_concat |
| 10a17e40 | 901 | diff | do_newline |
| 10a181d0 | 116 | diff | get_prep_num |
| 10a18250 | 1864 | diff | getnum |
| 10a189a0 | 725 | diff | get_real |
| 10a18c80 | 447 | diff | CheckInteger |
| 10a18e40 | 87 | diff | uc_size |
| 10a18ea0 | 73 | diff | c_size |
| 10a18ef0 | 73 | diff | l_size |
| 10a18f40 | 74 | diff | sized_iconst |
| 10a18f90 | 48 | diff | u_size |
| 10a18fc0 | 1075 | diff | escape |
| 10a19400 | 155 | diff | DumpSlashComment |
| 10a194a0 | 352 | diff | DumpStarComment |
| 10a19600 | 276 | diff | handle_star_comment |
| 10a19720 | 116 | MATCH | skip_cwhite_special |
| 10a197a0 | 267 | diff | checknl |
| 10a198b0 | 219 | diff | isLineContinuation |
| 10a19990 | 96 | diff | get_tok_char |
| 10a199f0 | 121 | diff | get_non_eof_rare |
| 10a19a70 | 369 | diff | IsCompleteUCN |
| 10a19bf0 | 114 | MATCH | ANSIToW |

## Notes

- The Ghidra parameter order is unreliable for the custom conventions here: `CheckInteger` is (digits, length, radix),
  `escape` is (character, fWide, bool* isUCN), `char_const` is (fWide, bytes, cch), `PreprocessString` is (delimiter, type);
  read the registers in the disassembly.
- `UTF8ToUnicodeCch` (utf8.obj) is called with (src, byte count, dst, wide-char limit); c1.h's declaration order was kept.
- `Token::tokenLife` with the value 3 maps to heap 0 for token text (`TokLife()`); `AllocToken` is called with the raw value.
- Unnamed globals are named by us: `LexState` (0x10a8af8c), `CurPosition` (0x10a8b2b4), `CurWarnTable` (0x10a8ad48),
  `FuncIdFUNCTION`/`FuncIdFUNCDNAME` (0x10a8aec8/c), `WideStringTree` (0x10a8aed8); PchS/PchC fields are in the .cpp.
- Diffs are unexamined (first draft): scheduling and register choices; none of the 28 diffs has been tuned.
- `DiagnosticState_t` lives in an anonymous namespace (error.obj's hash is `?A0x125bd505`; ours differs), so the two
  calls in `str_concat` will not bind to the original's names until that class is shared.
