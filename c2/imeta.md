# imeta.obj (p2\\imeta.cpp): first draft

src/c2/imeta.c holds all 108 functions of c2.dll imeta.obj (0x10b60bb0..0x10b68590 and the 11-byte static initializer at
0x10cd7ba0) in address order, each with its VA. The CLR metadata interface: IMetaDataImport/Emit/AssemblyImport calls through
their vtables (macro `VT(p, byte offset)`, offsets as in IMetaDataImport2), CorSig compression, the signature skip/copy walkers,
imported-assembly scopes, EH markers, debug info through ISymUnmanagedReader.
First draft: every function is written, structurally faithful and compiling; byte-matching was not attempted.

Build / check:

    python3 tools/ltcg.py c2.dll src/c2/imeta.c src/c2/bitvect.c --all-internal

Result: 108 written, 108 compiling, 12 MATCH.

The block at the top of imeta.c headed "local declarations: to merge into the shared headers" holds every type (CILMETASCOPE,
ASSEMBLYLIST, CORSIG, ILDECODER, CORSIGBUILDER, EH clause/marker records), global and prototype of other modules not yet in the
shared headers. No shared header was edited. c2.h already declares six functions of this module with `void*` meta/sig arguments
(IMetaGetCallSiteInfo, IMetaIsPtrOrByRef, IMetaIsByRefOrPinned, IMetaIsConstructor, IMetaGetClassFromMember, IMetaIsSafeLayout);
imeta.c defines those with c2.h's types and casts inside.

Notes / uncertain parts (the Ghidra output is badly mangled by the custom register conventions):
- The two `CorSigUncompressData` overloads (C++ names) are `CorSigUncompressDataEx` (4-arg HRESULT form, 0x10b60c50) and
  `CorSigUncompressData` (0x10b60ce0); `COR_ILMETHOD_SECT::Next` is `COR_ILMETHOD_SECT_Next`; the four `CMapToken` methods are
  `CMapToken_*`. The tool cannot bind C++ names to those C functions, so they show as "not bound" (compiling).
- Output-parameter order of IMetaGetCallSiteInfo, IMetaGetFuncData, IMetaGetFieldInfo, IMetaGetSigInfo, IMetaGetMethodInfo is
  taken from c2sigs.py; the mapping of the first outputs is [uncertain] in places (comments say so).
- IMetaOpenImportedScope's ALink call, IMetaCanInlineSecurity (an unexplained CorSigUncompressData call), IMetaGetTokenFromMemberRef's
  last call, IMetaDeleteMethodDef's second DeleteToken, IMetaCollectSymNames (0x10b67780) are reconstructions of lossy output.
- IMetaMapGuidToLanguage's language codes and IMetaMapGuidToChksum's return values were read off the decompiler's returns.
- IMetaMapGuidToChksum (303 bytes) MATCHes though 15.00 has 81 bytes: the 14.00 build has the two GUID compares inline.

| VA | bytes | function | status |
|---|---|---|---|
| 10b60bb0 | 148 | @IsEqualGUID@8 | MATCH |
| 10b60c50 | 138 | ?CorSigUncompressData@@YIJPBEKPAK1@Z | compiling (not bound to the original by the tool: C++ or static name) |
| 10b60ce0 | 35 | ?CorSigUncompressData@@YIKPBEPAK@Z | compiling (not bound to the original by the tool: C++ or static name) |
| 10b60d10 | 124 | ?CorSigUncompressSignedInt@@YIKPBEPAH@Z | diff (77 aligned) |
| 10b60d90 | 72 | ?CorSigCompressData@@YIKKPAX@Z | diff (54 aligned) |
| 10b60de0 | 83 | ?CorSigCompressToken@@YIKIPAX@Z | diff (115 aligned) |
| 10b60e40 | 51 | ?Next@COR_ILMETHOD_SECT@@QBEPBU1@XZ | compiling (not bound to the original by the tool: C++ or static name) |
| 10b60e80 | 167 | _DecoderInit@8 | diff (287 aligned of 167 bytes) |
| 10b60f30 | 276 | @IMetaOpenScope@12 | diff (129 aligned of 276 bytes) |
| 10b61050 | 120 | @IMetaLoadALink@0 | diff (37 aligned of 120 bytes) |
| 10b610d0 | 36 | @IMetaUnloadALink@0 | MATCH |
| 10b61100 | 593 | @IMetaOpenImportedScope@8 | diff (462 aligned of 593 bytes) |
| 10b61360 | 152 | @IMetaGetAlternativeScopeName@4 | MATCH |
| 10b61400 | 100 | @IMetaGetImportedMetaData@0 | diff (52 aligned of 100 bytes) |
| 10b61470 | 107 | @IMetaCloseImportedScopes@0 | MATCH |
| 10b614e0 | 90 | @IMetaSigCompressData@8 | diff (73 aligned of 90 bytes) |
| 10b61540 | 111 | @IMetaWrite@4 | diff (16 aligned of 111 bytes) |
| 10b615b0 | 199 | @IMetaMakeGlobal@20 | diff (181 aligned of 199 bytes) |
| 10b61680 | 54 | ?IMetaGetVisualCScope@@YIIPAUtagCILMETASCOPE@@@Z | diff (24 aligned) |
| 10b616c0 | 120 | @IMetaClassToken@8 | diff (79 aligned of 120 bytes) |
| 10b61740 | 138 | @IMetaMakePrettyName@8 | MATCH |
| 10b617d0 | 34 | @IMetaIsPtrOrByRef@4 | diff (14 aligned of 34 bytes) |
| 10b61800 | 46 | @IMetaIsByRefOrPinned@4 | diff (22 aligned of 46 bytes) |
| 10b61830 | 177 | @IMetaDeleteMethodDef@12 | diff (120 aligned of 177 bytes) |
| 10b618f0 | 435 | @IMetaCreateUniqStruct@16 | diff (440 aligned of 435 bytes) |
| 10b61ab0 | 247 | @IMetaIsConstructor@8 | diff (82 aligned of 247 bytes) |
| 10b61bb0 | 131 | @IMetaResolveTypeRef@12 | diff (84 aligned of 131 bytes) |
| 10b61ca0 | 70 | @IMetaGetScopeName@8 | diff (14 aligned of 70 bytes) |
| 10b61d40 | 75 | @IMetaGetModuleRefName@12 | diff (12 aligned of 75 bytes) |
| 10b61d90 | 735 | @IMetaGetStrongAssemblyName@12 | diff (887 aligned of 735 bytes) |
| 10b62070 | 152 | @IMetaFindAssemblyByWeakName@8 | diff (4 aligned of 152 bytes) |
| 10b62110 | 106 | @IMetaFindAssemblyByName@8 | MATCH |
| 10b62180 | 374 | @IMetaGetInlineeMemberFlags@12 | diff (246 aligned of 374 bytes) |
| 10b62300 | 1486 | @IMetaSetTypeProperties@16 | diff (1384 aligned of 1486 bytes) |
| 10b62a00 | 478 | @IMetaResolveTypeRefImport@28 | diff (790 aligned of 478 bytes) |
| 10b62be0 | 157 | @IMetaFindTypeDefByName@16 | diff (147 aligned of 157 bytes) |
| 10b62c80 | 75 | @IMetaGetTypeDefFlags@12 | diff (26 aligned of 75 bytes) |
| 10b62cd0 | 193 | @IMetaIsDirectAncestor@16 | diff (165 aligned of 193 bytes) |
| 10b62da0 | 106 | @IMetaGetClassFromMember@8 | diff (40 aligned of 106 bytes) |
| 10b62e10 | 180 | @IMetaFindTypeFromScope@12 | diff (107 aligned of 180 bytes) |
| 10b62ed0 | 62 | @IMetaGetMemberFlags@8 | MATCH |
| 10b62f10 | 559 | @IMetaGetTypeSigFromToken@16 | diff (818 aligned of 559 bytes) |
| 10b63140 | 120 | @IMetaGetBaseTypeFromTypeSpec@12 | diff (180 aligned of 120 bytes) |
| 10b631c0 | 287 | @IMetaGetTokenFromMemberRef@8 | diff (213 aligned of 287 bytes) |
| 10b632e0 | 35 | @IMetaIsTypeToken@4 | MATCH |
| 10b63310 | 92 | @IMetaTypeHasCCTor@12 | MATCH |
| 10b63370 | 102 | @IMetaHasClassSecurityCheckHelper@8 | diff (12 aligned of 102 bytes) |
| 10b633e0 | 49 | @IMetaHasSecurityCheck@8 | diff (38 aligned of 49 bytes) |
| 10b63420 | 182 | @IMetaCanInlineSecurity@16 | diff (221 aligned of 182 bytes) |
| 10b634e0 | 205 | @IMetaFindPinnedInSigModifier@16 | diff (295 aligned of 205 bytes) |
| 10b635b0 | 194 | @IMetaSkipSigModifier@8 | diff (129 aligned of 194 bytes) |
| 10b63680 | 108 | @IMetaPeekElementType@12 | diff (72 aligned of 108 bytes) |
| 10b636f0 | 620 | ?IMetaSkipSubSignature@@YIKPBEK@Z | diff (480 aligned) |
| 10b63960 | 214 | @IMetaGetTypeSig@16 | diff (296 aligned of 214 bytes) |
| 10b63a40 | 1832 | @IMetaGetTokenFromScope@12 | diff (2187 aligned of 1832 bytes) |
| 10b64170 | 129 | @IMetaCopySigToken@24 | diff (150 aligned of 129 bytes) |
| 10b64200 | 283 | @IMetaCopySigModifier@24 | diff (375 aligned of 283 bytes) |
| 10b64320 | 128 | @IMetaCopyElementType@28 | diff (103 aligned of 128 bytes) |
| 10b643a0 | 1020 | ?IMetaCopySubSignature@@YIKPAUtagCILMETASCOPE@@0PBE1KPAK@Z | diff (1118 aligned) |
| 10b647a0 | 81 | ?IMetaCopyTypeSig@@YIKPAUtagCILMETASCOPE@@0PBE1KPAK@Z | MATCH |
| 10b64800 | 177 | @IMetaCopySig@24 | diff (230 aligned of 177 bytes) |
| 10b648c0 | 651 | @IMetaCopyMethodSig@24 | diff (940 aligned of 651 bytes) |
| 10b64b50 | 83 | @IMetaCopyCorSigToScope@16 | diff (62 aligned of 83 bytes) |
| 10b64c50 | 800 | ?IMetaConvertCorElemType@@YIHPAUtagCILMETASCOPE@@PBEKPAI2@Z | diff (766 aligned) |
| 10b64f70 | 616 | @IMetaGetSigInfo@40 | diff (701 aligned of 616 bytes) |
| 10b651e0 | 467 | @IMetaGetClassSize@8 | diff (425 aligned of 467 bytes) |
| 10b653c0 | 70 | ?CorSigUncompressToken@@YIKPBEPAI@Z | diff (21 aligned) |
| 10b653c0 | 70 | @IMetaCorSigUncompressToken@8 | diff (21 aligned of 70 bytes) |
| 10b65410 | 270 | @IMetaExeReadInit@16 | diff (129 aligned of 270 bytes) |
| 10b65520 | 152 | @IMetaGetSymbolStoreFileName@12 | diff (7 aligned of 152 bytes) |
| 10b655c0 | 100 | @IMetaExeReadFinish@4 | MATCH |
| 10b65630 | 87 | @IMetaEmit@8 | diff (8 aligned of 87 bytes) |
| 10b65690 | 41 | _MSILEHClauseSort | diff (42 aligned of 41 bytes) |
| 10b656c0 | 73 | _MSILEHMarkerSort | diff (60 aligned of 73 bytes) |
| 10b65710 | 450 | ?IMetaBuildEHMarkers@@YIXGPAXPAIPAPAXH@Z | diff (357 aligned) |
| 10b658e0 | 305 | @IMetaGetDefdFuncSyms@12 | diff (439 aligned of 305 bytes) |
| 10b65a20 | 317 | @IMetaEnumerateDefdMethods@12 | diff (465 aligned of 317 bytes) |
| 10b65b60 | 327 | @IMetaGetMethodType@8 | diff (198 aligned of 327 bytes) |
| 10b65cb0 | 1328 | @IMetaGetFuncData@64 | diff (1538 aligned of 1328 bytes) |
| 10b661e0 | 853 | @IMetaGetCallSiteInfo@44 | diff (814 aligned of 853 bytes) |
| 10b66540 | 68 | @IMetaCheckSize@8 | diff (42 aligned of 68 bytes) |
| 10b66590 | 34 | @IMetaEncodeElementType@8 | diff (77 aligned of 34 bytes) |
| 10b665c0 | 121 | @IMetaEncodeULong@8 | diff (202 aligned of 121 bytes) |
| 10b66640 | 179 | @IMetaGetCustomAttributeData@8 | diff (142 aligned of 179 bytes) |
| 10b66700 | 145 | @IMetaGetTypeRefToken@16 | diff (141 aligned of 145 bytes) |
| 10b667a0 | 82 | @IMetaGetMethodParentToken@8 | diff (16 aligned of 82 bytes) |
| 10b66800 | 183 | @IMetaDefineMemberDef@24 | diff (133 aligned of 183 bytes) |
| 10b668c0 | 177 | @IMetaDefineMemberRef@20 | diff (115 aligned of 177 bytes) |
| 10b66980 | 179 | @IMetaAddNewMemberDef@36 | diff (250 aligned of 179 bytes) |
| 10b66a40 | 545 | @IMetaAddNewMemberRef@44 | diff (865 aligned of 545 bytes) |
| 10b66c70 | 380 | @IMetaAddCustomAttribute@24 | diff (402 aligned of 380 bytes) |
| 10b66df0 | 262 | @IMetaGetFieldInfo@24 | diff (330 aligned of 262 bytes) |
| 10b66f00 | 123 | @IMetaIsSafeLayout@8 | diff (60 aligned of 123 bytes) |
| 10b66f80 | 128 | @IMetaGetFieldTypeDefToken@8 | diff (20 aligned of 128 bytes) |
| 10b67000 | 143 | @IMetaGetFieldRVA@8 | diff (137 aligned of 143 bytes) |
| 10b67090 | 141 | @IMetaIsMethodToken@8 | diff (156 aligned of 141 bytes) |
| 10b67120 | 355 | @IMetaGetMethodInfo@32 | diff (232 aligned of 355 bytes) |
| 10b67290 | 344 | @IMetaGetFullClassName@16 | diff (398 aligned of 344 bytes) |
| 10b673f0 | 683 | @IMetaGetName@12 | diff (828 aligned of 683 bytes) |
| 10b676a0 | 8 | ?AddRef@CMapToken@@EAGKXZ | compiling (not bound to the original by the tool: C++ or static name) |
| 10b676a0 | 8 | ?Release@CMapToken@@EAGKXZ | compiling (not bound to the original by the tool: C++ or static name) |
| 10b676b0 | 84 | ?QueryInterface@CMapToken@@EAGJABU_GUID@@PAPAX@Z | compiling (not bound to the original by the tool: C++ or static name) |
| 10b67710 | 97 | ?Map@CMapToken@@EAGJII@Z | compiling (not bound to the original by the tool: C++ or static name) |
| 10b679e0 | 1031 | @IMetaExtractDebugInfo@28 | diff (710 aligned of 1031 bytes) |
| 10b67df0 | 303 | @IMetaMapGuidToChksum@4 | MATCH |
| 10b67f20 | 176 | @IMetaExtractLanguage@4 | diff (133 aligned of 176 bytes) |
| 10b67fd0 | 1457 | @IMetaMapGuidToLanguage@4 | diff (12 aligned of 1457 bytes) |
| 10b68590 | 96 | @IMetaTokenIsDefOfMethodSpec@12 | diff (54 aligned of 96 bytes) |
