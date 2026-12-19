# cpimport.obj: status

`src/c1/cpimport.cpp` is a first draft of c1.dll's cpimport.obj (0x10a63dd0 to 0x10a685a0, 17,469 bytes, 77 functions):
the C++/CLI metadata importer/emitter, `MetaDataEmitter` (the `mdEmitter` singleton at 0x10abc698) and the
`CorSigEncode` signature blob builder. It talks to mscorpe/alink/metadata through raw COM vtable slots (`ComCall<>` and
the `EMIT_*`/`ALINK_*`/`DISP_*` slot enums at the top of the file), keeps a Symbol_t -> ComPlus*MetaData_t dictionary
(`pComPlusDict`) for token caching across PCH use, and tracks the imported assemblies in `assemblyMgr`.
All new classes, structs and globals are in the block headed `local declarations: to merge into the shared headers`
at the top of the file; c1.h is untouched.

**77 of 77 written and the whole file compiles (plain /c compile succeeds); 1 of 77 (the vcall thunk) MATCHes.** This is a
first draft: the instruction counts are within about 10% for most functions (the EncodeType family is about 2x too
long), but no function is byte-identical yet. The `MDWorkListItem` vcall thunk (0x10a68160) MATCHes.

## Build

```sh
# whole file, compile only
python3 tools/ltcg.py c1.dll src/c1/cpimport.cpp --flags "/O2 /MD /Gy /Gr /TP" --tag c1cpimport_plain
# scored (bodies of the Dictionary template functions removed, see Notes)
python3 tools/ltcg.py c1.dll src/c1/cpimport_t.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1cpimport
```

The plain command stops at the link step (the `/EXPORT:` argument for the long `FindBucket` name is a file-name-too-long
error in tools/msvc.py), after the compile has succeeded. `--all-internal` does not work on the full file because the
stand-in generator writes unparsable text for the Dictionary template families (`FindBucket`, `dict_new<...>`), as in
toil.md; `cpimport_t.cpp` is a generated copy (work/decomp/c1_cpimport_parts/mk_t.py) with those bodies replaced
by declarations.

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a63dd0 | 63 | diff (ours 66 bytes, 17 vs 21 insns) | $0BAAAA::G$0EAA::1?$NameBuffer_t |
| 10a63dd0 | 63 | diff (ours 66 bytes, 17 vs 21 insns) | NameBuffer_t<unsigned short,1024,65536>::~NameBuffer_t |
| 10a63e10 | 139 | diff (ours 139 bytes, 43 vs 45 insns) | GetTagMetaDataNameA |
| 10a63ea0 | 260 | diff (ours 144 bytes, 64 vs 52 insns) | TruncateName |
| 10a63fb0 | 158 | diff (ours 158 bytes, 65 vs 64 insns) | CombineNamespaceAndTypeName |
| 10a64050 | 90 | diff (ours 90 bytes, 30 vs 34 insns) | CorSigEncode::CheckEncodeArrayDim |
| 10a640b0 | 272 | diff (ours 272 bytes, 99 vs 101 insns) | CorSigEncode::GetPrimitiveElementType |
| 10a641c0 | 900 | diff (ours 1728 bytes, 308 vs 606 insns) | CorSigEncode::EncodeType |
| 10a64550 | 324 | diff (ours 606 bytes, 101 vs 196 insns) | CorSigEncode::EncodeConstOrVolatileIfNeeded |
| 10a646a0 | 92 | diff (ours 298 bytes, 35 vs 112 insns) | CorSigEncode::EncodeEmptyShellMultiByteTypeRef |
| 10a64700 | 99 | diff (ours 296 bytes, 38 vs 110 insns) | CorSigEncode::EncodeEmptyShellMultiByte |
| 10a64770 | 54 | diff (ours 95 bytes, 20 vs 34 insns) | CorSigEncode::EncodeSimplePointer |
| 10a647b0 | 920 | diff (ours 1200 bytes, 293 vs 398 insns) | CorSigEncode::EncodeFunction |
| 10a64b50 | 133 | diff (ours 112 bytes, 28 vs 39 insns) | MetaDataEmitter::MetaDataEmitter |
| 10a64be0 | 223 | diff (ours 208 bytes, 88 vs 83 insns) | CombineNamespaceAndTypeNameForAttribute |
| 10a64cc0 | 318 | diff (ours 256 bytes, 117 vs 93 insns) | MetaDataEmitter::InitializeCustomModifier |
| 10a64e00 | 553 | diff (ours 571 bytes, 166 vs 177 insns) | MetaDataEmitter::InitializeCustomAttribute |
| 10a65030 | 148 | diff (ours 156 bytes, 67 vs 70 insns) | MetaDataEmitter::GetAssemblyInfo |
| 10a650d0 | 82 | diff (ours 84 bytes, 31 vs 36 insns) | MetaDataEmitter::ImportFile |
| 10a65130 | 314 | diff (ours 224 bytes, 105 vs 102 insns) | MetaDataEmitter::InitializeTypeRefTokens |
| 10a65270 | 236 | diff (ours 224 bytes, 78 vs 87 insns) | MetaDataEmitter::ImportSpecialFile |
| 10a65360 | 1263 | diff (ours 1200 bytes, 373 vs 399 insns) | MetaDataEmitter::Initialize |
| 10a65850 | 185 | diff (ours 160 bytes, 62 vs 71 insns) | MetaDataEmitter::InternalRelease |
| 10a65910 | 119 | diff (ours 123 bytes, 46 vs 50 insns) | MetaDataEmitter::Release |
| 10a65990 | 444 | diff (ours 400 bytes, 138 vs 144 insns) | MetaDataEmitter::EmitCustomBlob |
| 10a65b50 | 182 | diff (ours 216 bytes, 55 vs 61 insns) | MetaDataEmitter::CreateBuiltInCustomAttributeBlob |
| 10a65c10 | 561 | diff (ours 573 bytes, 195 vs 194 insns) | MetaDataEmitter::GetSymbolNameInMetadata |
| 10a65e50 | 864 | diff (ours 816 bytes, 284 vs 275 insns) | MetaDataEmitter::DefineCompilerCustomMetaData |
| 10a661b0 | 274 | diff (ours 208 bytes, 88 vs 65 insns) | MetaDataEmitter::GetArbMultibyteTagForType |
| 10a662d0 | 123 | diff (ours 190 bytes, 49 vs 73 insns) | MetaDataEmitter::DefineTypeRefByName |
| 10a66350 | 207 | diff (ours 192 bytes, 75 vs 80 insns) | MetaDataEmitter::GetEmitTokenForTag |
| 10a66420 | 84 | diff (ours 48 bytes, 32 vs 19 insns) | MetaDataEmitter::GetEmitTokenForMember |
| 10a66480 | 431 | diff (ours 518 bytes, 160 vs 181 insns) | MetaDataEmitter::GetEmitTokenForMemberWorker |
| 10a66630 | 86 | diff (ours 64 bytes, 33 vs 31 insns) | MetaDataEmitter::GetEmitTokenForTokenSym |
| 10a66690 | 588 | diff (ours 560 bytes, 206 vs 215 insns) | MetaDataEmitter::DefineClassMetadata |
| 10a668e0 | 121 | diff (ours 96 bytes, 49 vs 44 insns) | MetaDataEmitter::SetClassLayout |
| 10a66960 | 798 | diff (ours 768 bytes, 256 vs 251 insns) | MetaDataEmitter::DefineMemberMetadata |
| 10a66c80 | 404 | diff (ours 384 bytes, 135 vs 138 insns) | MetaDataEmitter::DefineMethodParameters |
| 10a66e20 | 87 | diff (ours 64 bytes, 34 vs 21 insns) | MetaDataEmitter::NewTokenSymbol |
| 10a66e80 | 427 | diff (ours 384 bytes, 149 vs 146 insns) | Encode_va_method |
| 10a67030 | 175 | diff (ours 175 bytes, 66 vs 67 insns) | MetaDataEmitter::GetArgIteratorMemberRef |
| 10a670e0 | 224 | diff (ours 276 bytes, 75 vs 88 insns) | MetaDataEmitter::GetArgIteratorTokenSym |
| 10a671c0 | 323 | diff (ours 320 bytes, 120 vs 123 insns) | MetaDataEmitter::GetTokenFromFEtype |
| 10a67310 | 159 | diff (ours 202 bytes, 57 vs 69 insns) | MetaDataEmitter::GetTokenSymFor_va_arg |
| 10a673b0 | 110 | diff (ours 80 bytes, 40 vs 28 insns) | GetVarargFuncTokenCode |
| 10a67420 | 117 | diff (ours 119 bytes, 51 vs 49 insns) | SynthesizeFuncTypeFromArgs |
| 10a674a0 | 265 | diff (ours 339 bytes, 78 vs 106 insns) | MetaDataEmitter::GetTokenSymForVarargCall |
| 10a675b0 | 163 | diff (ours 230 bytes, 58 vs 85 insns) | MetaDataEmitter::GetTokenSymForFuncPtrCall |
| 10a67660 | 183 | diff (ours 194 bytes, 63 vs 71 insns) | MetaDataEmitter::SaveMetadata |
| 10a67720 | 26 | diff (ours 26 bytes, 9 vs 9 insns) | AssociatedComPlusMetaDataWithSymbol |
| 10a67740 | 56 | diff (ours 32 bytes, 21 vs 17 insns) | GetComPlusMetaDataForMember |
| 10a67740 | 56 | diff (ours 32 bytes, 21 vs 17 insns) | GetComPlusMetaDataForTag |
| 10a67780 | 539 | diff (ours 585 bytes, 169 vs 180 insns) | SearchForDLL |
| 10a679a0 | 461 | diff (ours 461 bytes, 82 vs 81 insns) | InitializeNativeToManagedIdsDict |
| 10a67b70 | 29 | diff (ours 31 bytes, 13 vs 10 insns) | AssemblyManager::AddAssembly |
| 10a67b90 | 164 | diff (ours 244 bytes, 70 vs 95 insns) | AssemblyManager::ReopenAssembly |
| 10a67c40 | 115 | diff (ours 115 bytes, 46 vs 44 insns) | AssemblyManager::InvalidateEmitTokensForPchUse |
| 10a67cc0 | 37 | diff (ours 32 bytes, 11 vs 13 insns) | MetaDataEmitter::GetMemberRefForDecoratedNameAttribute |
| 10a67cf0 | 16 | diff (ours 23 bytes, 7 vs 10 insns) | ComPlusArgIteratorTokenSymMetaData_t::UpdateEmitTokenForPchUse |
| 10a67d00 | 40 | diff (ours 48 bytes, 16 vs 18 insns) | ComPlusTypeTokenSymMetaData_t::UpdateEmitTokenForPchUse |
| 10a67d30 | 121 | diff (ours 129 bytes, 48 vs 50 insns) | ComPlusVarargCallSiteMetaData_t::UpdateEmitTokenForPchUse |
| 10a67db0 | 86 | diff (ours 86 bytes, 36 vs 34 insns) | ComPlusFuncPtrCallMetaData_t::UpdateEmitTokenForPchUse |
| 10a67e10 | 72 | diff (ours 72 bytes, 19 vs 23 insns) | $0BAAAA::G$0EAA::?$NameBuffer_t::Release |
| 10a67e10 | 72 | diff (ours 72 bytes, 19 vs 23 insns) | NameBuffer_t<unsigned short,1024,65536>::Release |
| 10a67e60 | - | compiling, not scored | dict_new<SymMetaDict,2039,2048> |
| 10a67eb0 | - | compiling, not scored | dict_new<TypeTagDict,61,64> |
| 10a67f00 | 101 | diff (ours 96 bytes, 34 vs 37 insns) | II::?$FastMap::insert |
| 10a67f00 | 101 | diff (ours 96 bytes, 34 vs 37 insns) | FastMap<unsigned,unsigned>::insert(key, value) |
| 10a67f70 | - | compiling, not scored | NativeIdDict::FindBucket(unsigned short, bool) |
| 10a68020 | 116 | diff (ours 112 bytes, 37 vs 55 insns) | II::?$FastMap::insert |
| 10a68020 | 116 | diff (ours 112 bytes, 37 vs 55 insns) | FastMap<unsigned,unsigned>::insert(Tree*) |
| 10a680a0 | 187 | diff (ours 187 bytes, 76 vs 80 insns) | II::?$FastMap::splay |
| 10a680a0 | 187 | diff (ours 187 bytes, 76 vs 80 insns) | FastMap<unsigned,unsigned>::splay |
| 10a68160 | 5 | MATCH | MDWorkListItem::`vcall'{4,{flat}}' thunk (emitted by the global pointer-to-virtual-member g_pfnMDWorkItemUpdate) |
| 10a68170 | 87 | diff (ours 80 bytes, 29 vs 33 insns) | Symbol_t::SetParameterNames |
| 10a681d0 | 54 | diff (ours 48 bytes, 17 vs 20 insns) | ImportScopeMetaData::ImportScopeMetaData |
| 10a68210 | 97 | diff (ours 64 bytes, 36 vs 31 insns) | CorSigEncode::Grow |
| 10a68280 | 85 | diff (ours 85 bytes, 31 vs 32 insns) | CorSigCompressData |
| 10a682e0 | 44 | diff (ours 154 bytes, 17 vs 57 insns) | CorSigEncode::EncodeToken |
| 10a68310 | 99 | diff (ours 64 bytes, 27 vs 21 insns) | CorSigCompressToken |
| 10a68380 | 63 | diff (ours 63 bytes, 19 vs 19 insns) | Type_t::updateArraySubscript |
| 10a683c0 | 42 | diff (ours 83 bytes, 16 vs 31 insns) | CorSigEncode::EncodeElementType |

## Notes

- Guessed or unverified: the meaning of CheckFileAtPath / in_standard / SearchAlongEnvVar arguments in SearchForDLL;
  the second attribute blob in EmitCustomBlob kind 4; DefineMemberMetadata's second Symbol_t* parameter (unused);
  the names of the custom-modifier ids; the two folded bool parameters of EmitCustomBlob.
- The ComPlus* classes' field names are inferred from the offsets (base `{token, scope, unk}`; token-sym subclasses
  have a vptr at 0 and the base at +4; tag objects 0x1c bytes, member objects 0x10 bytes).
- The signature constants of `Encode_va_method` come from the asm (0xdc: 20,00,16; 0xdd: 20,02,01,11 tok,0F,01;
  else 20,00,01).
- ICF aliases: GetComPlusMetaDataForMember = GetComPlusMetaDataForTag (0x10a67740).
- Constant-folded namespace literals do not appear as parameters of CombineNamespaceAndTypeNameForAttribute (LTCG).
- SaveMetadata builds the path with a manual wide buffer;
  the original uses `std::basic_string<unsigned short>`.
- Largest gap: EncodeType and its helpers (the draft emits roughly 2x the instructions).
