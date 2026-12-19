# p0gettok.obj: status

`src/c1/p0gettok.cpp` holds all 62 functions of c1.dll's p0gettok.obj (0x10a01d90 to 0x10a06072, 16,686 bytes with the
static initializer at 0x10a6e090): the C front end's token source. GetTokenFromCurrentChar is the character scanner
entry, LexerTypeGatherer collects declaration specifiers, yylex drives it, TokenStream/TokenBuffer/TokenStreamStack are
the token queues, plus Symbol_t/Type_t accessors and the declspec/storage-class checks.

**First draft: 63 of 63 rows written (the 63rd is the static initializer), all compiling and linking; 6 MATCH**
(EmitDigraphWarnings, class_t::SegmentInfo, TokenStream::peekToken, TokenStreamStack::popStream,
Type_t::getMostBasicType, new_key). No byte-matching effort beyond that.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/p0gettok.cpp --all-internal --flags "/O2 /MD /Gy /Gr /TP" --tag c1p0gettok
```

## Notes

- Local declarations sit in a block at the top of the .cpp (to merge into c1.h): Token, TokenStream, TokenBuffer,
  TokenStreamStack (c1.h's one-field class is renamed with `#define` around the include; merge by replacing it),
  Symbol_t/Type_t/class_t/Id_t layouts, LexerTypeGatherer (0x50 bytes), ParseCESUHead (0x34, a stack object of
  mf_LexerGetCESU), the lexer state words (LexState 0x10a8af8c, LexState2 0x10a8af90, LexState3 0x10a8af94), HardToken[]
  (0x10a8a668, `HT(va)` names the preallocated token at an address), Charmap (0x10a8be10).
- Uncertain: the Id/Symbol/Token field names; which register-folded constants the callers pass (ReferenceEsu /
  CheckEsu / DefineTagSymbol's class_type_e, MakeTypeToken's 2nd argument are passed as 0); the PDB signature of
  LexerResolveIdentifierWorker takes the token as its third (bool*) argument; the char_const/str_const argument
  plumbing (tmpValueme.dw[0..1] is the buffer and length) is inferred.
- `SAClass<Token,1>::operator new` is specialized: tokens are allocated with their real size, not sizeof(Token).
- `operator new(size_t, lifetime_e)` (0x10a05f80) is the inline one already in c1.h; the stand-in `ReadOpClass` and the
  `CurlyStackInit` object (the static initializer 0x10a6e090: 128 copies of the default Position) are ours.
- The `vector constructor iterator` (0x10a03d90) is compiler generated: written as a static stand-in
  (`VectorConstructorIterator`), not bound.
- The TokenStream vtable slots 4 (unsaveToken), 6 (stream kind, 2 = injected text) and 8 (deleting destructor) have no body here.
- GetTokenFromCurrentChar: 3,392 bytes vs 4,381 (the original duplicates the end-of-buffer loop per operator; ours
  shares ReadOpClass).

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a01d40 | 46 | diff ours 46 bytes, 22 vs 25 insns | `?AllocEven@VirtualHeap@@QAEPAXI@Z` |
| 10a05f80 | 29 | diff ours 37 bytes, 8 vs 10 insns | `??2@YAPAXIW4lifetime_e@@@Z` |
| 10a05cf0 | 111 | diff ours 119 bytes, 38 vs 35 insns | `??2?$SAClass@VToken@@$00@@SIPAXIW4lifetime_e@@@Z` |
| 10a01d90 | 219 | MATCH | `?EmitDigraphWarnings@@YIXPAD@Z` |
| 10a01e70 | 158 | diff ours 158 bytes, 47 vs 49 insns | `?InitHardTokens@@YIXXZ` |
| 10a01f10 | 1328 | diff ours 1280 bytes, 444 vs 436 insns | `?LexerParseDeclspec@@YIXPAUclass_t@@@Z` |
| 10a02440 | 292 | diff ours 323 bytes, 103 vs 105 insns | `?AttachStorageClassToTag@Symbol_t@@QAEXABUclass_t@@PAU2@@Z` |
| 10a02570 | 336 | diff ours 304 bytes, 120 vs 112 insns | `?AddDeclaration@ParseCESUHead@@QAEPBVToken@@PBV2@_N@Z` |
| 10a026c0 | 381 | diff ours 381 bytes, 129 vs 122 insns | `?AddDefinition@ParseCESUHead@@QAEPBVToken@@PBV2@@Z` |
| 10a02840 | 22 | diff ours 22 bytes, 8 vs 11 insns | `?GotAnyTypeSpecifier@LexerTypeGatherer@@AAE_NXZ` |
| 10a02860 | 93 | diff ours 93 bytes, 29 vs 33 insns | `?HandleClassHead@LexerTypeGatherer@@AAEXXZ` |
| 10a028c0 | 302 | diff ours 303 bytes, 99 vs 92 insns | `?HandleElabTypeSpecifier@LexerTypeGatherer@@AAEXXZ` |
| 10a029f0 | 79 | diff ours 79 bytes, 23 vs 25 insns | `?HandleQualifier@LexerTypeGatherer@@AAEXXZ` |
| 10a02a40 | 882 | diff ours 848 bytes, 355 vs 308 insns | `?HandleBuiltinTypeSpecifier@LexerTypeGatherer@@AAEXXZ` |
| 10a02dc0 | 160 | diff ours 160 bytes, 46 vs 44 insns | `?HandleId@LexerTypeGatherer@@AAE_NXZ` |
| 10a02e60 | 104 | diff ours 104 bytes, 39 vs 39 insns | `?mf_ExpandTypeSym@LexerTypeGatherer@@AAEPBVType_t@@XZ` |
| 10a02ed0 | 343 | diff ours 304 bytes, 121 vs 99 insns | `?mf_LexerGetCESU@LexerTypeGatherer@@AAEPBVToken@@G@Z` |
| 10a03030 | 299 | diff ours 299 bytes, 96 vs 100 insns | `?mf_CombineTypeParts@LexerTypeGatherer@@AAEXXZ` |
| 10a03160 | 267 | diff ours 309 bytes, 75 vs 89 insns | `?mf_MakeReturnToken@LexerTypeGatherer@@AAEPBVToken@@W4e_token_t@@@Z` |
| 10a03270 | 969 | diff ours 1093 bytes, 324 vs 357 insns | `?mf_GatherTheType@LexerTypeGatherer@@AAEPBVToken@@XZ` |
| 10a03640 | 86 | diff ours 107 bytes, 24 vs 32 insns | `?LexerGatherType@@YIPBVToken@@PBV1@@Z` |
| 10a036a0 | 347 | diff ours 357 bytes, 105 vs 107 insns | `?LexerResolveIdentifierWorker@@YIPBVToken@@PBV1@IPA_N@Z` |
| 10a03800 | 1412 | diff ours 1392 bytes, 530 vs 490 insns | `?yylex@@YIPBVToken@@XZ` |
| 10a03dc0 | 325 | diff ours 320 bytes, 115 vs 109 insns | `?HandleId@@YI_N_NPAUs_defn@@PAPBVToken@@@Z` |
| 10a03f10 | 60 | diff ours 62 bytes, 17 vs 17 insns | `?PostProcess_fpop@@YIXXZ` |
| 10a03f50 | 4381 | diff ours 3392 bytes, 1347 vs 1063 insns | `?GetTokenFromCurrentChar@@YIPBVToken@@XZ` |
| 10a05070 | 1288 | diff ours 1328 bytes, 427 vs 404 insns | `?CheckStorageClass@@YAXPAUclass_t@@W4e_bclass@@W4e_token_t@@ZZ` |
| 10a05580 | 24 | MATCH | `?SegmentInfo@class_t@@QAEXPAVSymbol_t@@@Z` |
| 10a055a0 | 60 | diff ours 62 bytes, 15 vs 16 insns | `?checkop@@YIHE@Z` |
| 10a055e0 | 37 | diff ours 37 bytes, 11 vs 10 insns | `?get_non_eof@@YIEXZ` |
| 10a05610 | 72 | diff ours 72 bytes, 24 vs 26 insns | `?newTOS@TokenStreamStack@@QAEXW4lifetime_e@@_N@Z` |
| 10a05660 | 117 | diff ours 128 bytes, 36 vs 40 insns | `??0TokenStream@@QAE@W4lifetime_e@@_N@Z` |
| 10a0fdb0 | 32 | diff ours 32 bytes, 11 vs 13 insns | `??_GTokenStream@@UAEPAXI@Z` |
| 10a0fdb0 | 32 | diff ours 32 bytes, 11 vs 13 insns | `??_ETokenStream@@UAEPAXI@Z` |
| 10a056e0 | 55 | diff ours 55 bytes, 20 vs 20 insns | `?getTokenWorker@TokenStream@@UAEPBVToken@@XZ` |
| 10a05720 | 87 | diff ours 87 bytes, 28 vs 28 insns | `?getNextBuffer@TokenBuffer@@QAEPAV1@AAHW4lifetime_e@@@Z` |
| 10a05780 | 8 | MATCH | `?peekToken@TokenStream@@UAEPBVToken@@XZ` |
| 10a05790 | 85 | diff ours 85 bytes, 34 vs 34 insns | `?peekToken@TokenBufferHandle@@QAEPBVToken@@XZ` |
| 10a057f0 | 13 | diff ours 35 bytes, 4 vs 12 insns | `?pushToken@TokenStream@@UAEXPBVToken@@@Z` |
| 10a05800 | 337 | diff ours 320 bytes, 109 vs 110 insns | `?pushToken@TokenBuffer@@QAEXAAHPBVToken@@@Z` |
| 10a05960 | 41 | diff ours 115 bytes, 17 vs 38 insns | `?saveToken@TokenStream@@UAEXPBVToken@@@Z` |
| 10a05990 | 28 | diff ours 35 bytes, 12 vs 13 insns | `?CleanUpStream@TokenStream@@UAEXXZ` |
| 10a059b0 | 24 | diff ours 24 bytes, 9 vs 12 insns | `?rewind@TokenStream@@UAEXXZ` |
| 10a059d0 | 29 | diff ours 29 bytes, 14 vs 17 insns | `?IsBeginningOfUnicodeCharacter@@YI_NE@Z` |
| 10a059f0 | 242 | diff ours 240 bytes, 56 vs 59 insns | `?SkipComment_Cxx@@YIHXZ` |
| 10a05af0 | 381 | diff ours 381 bytes, 89 vs 90 insns | `?SkipComment_C@@YIHXZ` |
| 10a05c70 | 25 | diff ours 25 bytes, 10 vs 12 insns | `?IsInjectedTextStream@TokenStreamStack@@QBE_NXZ` |
| 10a05c90 | 35 | MATCH | `?popStream@TokenStreamStack@@QAEPAVTokenStream@@XZ` |
| 10a05cc0 | 43 | diff ours 43 bytes, 14 vs 13 insns | `?AllocToken@@YIPAVToken@@W4e_token_t@@PAUId_t@@W4lifetime_e@@@Z` |
| 10a05d60 | 34 | diff ours 34 bytes, 12 vs 11 insns | `?AllocToken@@YIPAVToken@@W4e_token_t@@W4CAttributeUsage_e@@W4lifetime_e@@@Z` |
| 10a05d90 | 56 | diff ours 56 bytes, 20 vs 26 insns | `?AllocToken@@YIPAVToken@@W4e_token_t@@W4lifetime_e@@ABTs_lextype@@@Z` |
| 10a05dd0 | 50 | diff ours 74 bytes, 15 vs 22 insns | `?isQualified@Type_t@@QBE_NG@Z` |
| 10a05e10 | 45 | diff ours 70 bytes, 13 vs 21 insns | `?getQualifiers@Type_t@@QBEGXZ` |
| 10a05e40 | 28 | diff ours 36 bytes, 8 vs 11 insns | `?getFirstNonArrayType@Type_t@@QBEPBV1@XZ` |
| 10a05e60 | 25 | diff ours 25 bytes, 12 vs 16 insns | `?IsRCAED@Symbol_t@@QBE_NXZ` |
| 10a05e80 | 27 | MATCH | `?getMostBasicType@Type_t@@QBEPBV1@XZ` |
| 10a05ea0 | 19 | diff ours 16 bytes, 7 vs 10 insns | `?isUDT@Type_t@@QBE_NXZ` |
| 10a05ec0 | 137 | diff ours 128 bytes, 49 vs 45 insns | `?put_align@Symbol_t@@QAEXG@Z` |
| 10a05f50 | 33 | MATCH | `?new_key@@YIKXZ` |
| 10a05fa0 | 19 | diff ours 16 bytes, 8 vs 8 insns | `?getCSUTag@Type_t@@QBEPAVSymbol_t@@XZ` |
| 10a05fc0 | 30 | diff ours 30 bytes, 12 vs 15 insns | `?IsTypedef@Symbol_t@@QBE_NXZ` |
| 10a05fe0 | 10 | diff ours 12 bytes, 4 vs 5 insns | `?EnterSymbolInCurrentScope@SymbolTableManager_t@@QBEXPAVSymbol_t@@@Z` |
| 10a05ff0 | 45 | diff ours 45 bytes, 15 vs 14 insns | `?TextForDeprecated@Symbol_t@@QAEXPAUId_t@@@Z` |
| 10a06020 | 60 | diff ours 60 bytes, 23 vs 25 insns | `?TextForDeprecated@Symbol_t@@QBEPAUId_t@@XZ` |
| 10a06060 | 19 | diff ours 20 bytes, 4 vs 4 insns | `?SegmentInfo@Symbol_t@@QBEPAV1@XZ` |
| 10a03d90 | 33 | not bound (compiler-generated; stand-in written) | `vector constructor iterator` |
| 10a05f80 | 29 | written (inline in c1.h) | `operator new(unsigned int, lifetime_e)` |
| 10a6e090 | 20 | written (static initializer, unbound) | CurlyStack initializer |
