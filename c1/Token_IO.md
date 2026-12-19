# Token_IO.obj: status

`src/c1/Token_IO.cpp` holds the 27 functions of c1.dll's Token_IO.obj (0x10a0e960 to 0x10a0fe1f, plus three static
initializers at 0x10a6e1b0-0x10a6e244): the input token stack (`TokenStreamStack::getToken/peekToken/pushStream`), the
balanced-run capture (`TokenStream::captureTokenStream`, `captureAsmTokenStream`), `FileTokenStream`, the
`PositionMap_t` growth/lookup, and the position/type token constructors. First draft from Ghidra's C and the
disassembly; field names are ours. Local declarations (Token, TokenStream, FileTokenStream, TokenStreamStack,
PositionMap_t, DelimitterStack, ...) sit at the top of the .cpp, to merge into c1.h.

**27 of 27 written and compiling; 9 rows MATCH** (needCopy, FileTokenStream getTokenWorker/peekToken/pushToken/
CleanUpStream and the four ICF'd `int3` one-byte functions at 0x10a0fd70).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/Token_IO.cpp --all-internal --flags "/O2 /MD /Gy /Gr /TP /DC1_SKIP_MTT"
python3 tools/ltcg.py c1.dll src/c1/Token_IO.cpp --no-ltcg --flags "/O2 /MD /Gy /Gr /TP"      # includes MakeTypeToken
```

`/DC1_SKIP_MTT` leaves out `MakeTypeToken`: tools/ltcgcpp.py writes a broken forwarder for its pointer-to-member
parameter (`void (SymbolTableManager_t::*)(Symbol_t*) const c2r_4`). The `--no-ltcg` build compiles it.

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a0e960 | 104 | diff | PositionMap_t::AllocItem |
| 10a0e9d0 | 75 | diff (register allocation) | PositionMap_t::findPosition |
| 10a0ea20 | 46 | diff | CurrentPositionToken |
| 10a0ea50 | 69 | diff | DelimitterStack::push |
| 10a0eaa0 | 102 | diff | DelimitterStack::reset |
| 10a0eb10 | 27 | MATCH | TokenStream::needCopy |
| 10a0eb30 | 2840 | diff (2688 bytes ours) | TokenStream::captureTokenStream |
| 10a0f650 | 657 | diff | TokenStream::captureAsmTokenStream |
| 10a0f8f0 | 60 | diff | TokenStream::unsaveToken |
| 10a0f930 | 499 | diff | TokenStreamStack::getToken |
| 10a0fb30 | 168 | diff | TokenStreamStack::peekToken |
| 10a0fbe0 | 97 | diff | TokenStreamStack::pushStream |
| 10a0fc50 | 142 | diff (not in the LTCG build, see above) | MakeTypeToken |
| 10a0fce0 | 34 | diff | FileTokenStream::FileTokenStream |
| 10a0fd10 | 23 | MATCH | FileTokenStream::getTokenWorker |
| 10a0fd30 | 28 | MATCH | FileTokenStream::peekToken |
| 10a0fd50 | 18 | MATCH | FileTokenStream::pushToken |
| 10a0fd70 | 1 | MATCH | BufferDefaultAllocator::AllocZeroed = FileTokenStream::rewind = saveToken = unsaveToken (`__assume(0)`: one int3) |
| 10a0fd80 | 38 | MATCH | FileTokenStream::CleanUpStream |
| 10a0fdb0 | 32 | diff (ours is 11 insns) | the four deleting destructors (FileTokenStream/TokenStream, scalar/vector) |
| 10a0fdd0 | 73 | diff | AllocToken |
| 10a6e1b0/1d0/1f0 | 21/21/85 | unbound | static initializers of tokenOutputStack, tokenInputStack, seven more stacks |

## Notes

- The 3 DelimitterStacks of captureTokenStream (parens 0x168, braces 0x169, brackets 0x16a: the message numbers) are
  16-byte objects {top, message, fOpen, fSeen, count}; the "done" test at each closer is `fOpen == (stop & 1)`.
  `DelimitterStack::reset` is inlined three times at the end of capture. The mask bits for terminators are in the
  comment above captureTokenStream.
- getToken's switch table (byte table at 0x10a0f971 indexed by kind, 6 entries) only covers 0x1a6 (LoadInitTypes),
  0x1a8 (include name), 0x1a9 (return), 0x1ad (directive loop), 0x1b0 (debug break, `_CL_DEBUGBREAK`); other kinds
  just continue the loop or return as written.
- `unsaveToken`'s buffer walk does `do b = b->next while (b != write.buf)`, as the disassembly reads (it ends on the
  buffer it started from).
- The `__NMSG_TEXT` calls take their number in esi (custom); fatal 0x4b's text is `__NMSG_TEXT(0x168/0x169/0x16a)`.
- Uncertain: StopTokens bit meanings, the third PositionMapItem_t field, OpenIncludeFile's 2nd/4th arguments,
  MakeTypeToken's class_t argument (the original only keeps `(flags | 0x20) & ~7`, constant folded).
