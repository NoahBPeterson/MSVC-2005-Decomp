# c1.dll trees.obj (src/c1/trees.cpp)

First-draft C++ for all 49 functions (0x10a3eb50-0x10a433c1, 18187 bytes). All compile and bind.
Result: 4 of 49 MATCH, the rest diff (not byte-matched; no effort spent beyond the first draft).

Build and score:

    python3 tools/ltcg.py c1.dll src/c1/trees.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal

| VA | size | status | symbol |
|---|---|---|---|
| 10a3eb50 | 17 | diff | `?EncodeValueSize@@YIEK@Z` |
| 10a3eb70 | 73 | diff | `?GetTypeForIntegralPromotion@@YIPBVType_t@@PBV1@@Z` |
| 10a3ebc0 | 46 | diff | `?PerformIntegralPromotion@@YIPAUs_tree@@PAU1@@Z` |
| 10a3ebf0 | 46 | diff | `?PerformIntegralPromotionForEnumInSwitch@@YIPAUs_tree@@PAU1@@Z` |
| 10a3ec20 | 258 | diff | `?GetTypeForBigIntegralPromotion@@YIPBVType_t@@PBV1@PAPAUs_tree@@@Z` |
| 10a3ed30 | 115 | diff | `?PerformBinaryIntegralPromotion@@YIXPAPAUs_tree@@0@Z` |
| 10a3edb0 | 76 | diff | `?PerformUnaryIntegralPromotion@@YIPAUs_tree@@PBVType_t@@PAU1@@Z` |
| 10a3ee00 | 85 | diff | `?NoOpTree@@YIPAUs_tree@@XZ` |
| 10a3ee60 | 344 | diff | `?PruneArgumentExpressions@s_tree@@QAEPAU1@W4lifetime_e@@@Z` |
| 10a3efc0 | 92 | MATCH | `?build_arg_node@@YIPAUs_tree@@PAU1@0PBVType_t@@@Z` |
| 10a3f020 | 78 | diff | `?copy_arg_tree_with_life@@YIPAUs_tree@@PAU1@W4lifetime_e@@@Z` |
| 10a3f070 | 400 | diff | `?copy_tree_with_life@@YIPAUs_tree@@PAU1@W4lifetime_e@@@Z` |
| 10a3f200 | 80 | diff | `?copy_extended_tree_with_life@@YIPAVExtendedTree_t@@PAV1@W4lifetime_e@@@Z` |
| 10a3f250 | 476 | diff | `?result_type@@YIPBVType_t@@PBV1@0_N@Z` |
| 10a3f430 | 125 | diff | `?build_extract@@YIPAUs_tree@@PAU1@@Z` |
| 10a3f4b0 | 68 | diff | `?AddUnaryNode@@YIPAUs_tree@@W4e_token_t@@PBVType_t@@PAU1@@Z` |
| 10a3f500 | 223 | diff | `?SetValueSizeFromType@@YIXPAUs_tree@@PBVType_t@@@Z` |
| 10a3f5e0 | 33 | diff | `?ArrayToPointerStandardConversion@@YIPAUs_tree@@PAU1@@Z` |
| 10a3f610 | 76 | diff | `?FPossiblePrecedenceError@@YI_NPAUs_tree@@0W4tokProp_e@@@Z` |
| 10a3f660 | 3877 | diff | `?InternalBinaryTree@@YIPAUs_tree@@W4e_token_t@@PAU1@1@Z` |
| 10a40590 | 131 | diff | `?pTypeArrayToPointer@@YIPBVType_t@@PAUs_tree@@@Z` |
| 10a40620 | 366 | diff | `?FindSUPointer@@YIPAUs_tree@@PAU1@@Z` |
| 10a40790 | 2073 | diff | `?InternalUnaryTree@@YIPAUs_tree@@W4e_token_t@@PAU1@@Z` |
| 10a40fb0 | 690 | diff | `?InternalAddressOf@@YIPAUs_tree@@PAU1@H@Z` |
| 10a41270 | 613 | diff | `?FSignedUnsignedMismatch@@YI_NW4e_token_t@@PAUs_tree@@1@Z` |
| 10a414e0 | 84 | diff | `?IllegalPointerArithmetic@@YI_NPBVType_t@@W4e_token_t@@W4error_placement_e@@@Z` |
| 10a41540 | 103 | diff | `?CheckAssumeArgumentHelper@@YI?AW4e_token_t@@PAUs_tree@@@Z` |
| 10a415b0 | 1811 | diff | `?type_check@@YI_NPAUs_tree@@@Z` |
| 10a41cd0 | 64 | diff | `?trtr_type@@YI_NW4e_token_t@@PAUs_tree@@1PA_N@Z` |
| 10a41d10 | 408 | diff | `?tytr_type@@YI_NW4e_token_t@@PBVType_t@@PAUs_tree@@PA_N@Z` |
| 10a41eb0 | 41 | MATCH | `?WarnFuncDataPtr@@YIXXZ` |
| 10a41ee0 | 2647 | diff | `?tyty_type@@YI_NW4e_token_t@@PBVType_t@@1PA_N@Z` |
| 10a42940 | 388 | diff | `?FuncArgCheck@@YIHPBVType_t@@0@Z` |
| 10a42ad0 | 479 | diff | `?CheckQualifier@@YIHW4e_token_t@@GGHH@Z` |
| 10a42cb0 | 132 | diff | `?CheckBasedAttributes@@YIXPBVType_t@@0@Z` |
| 10a42d40 | 49 | diff | `?SameAttributes@@YIHGG@Z` |
| 10a42d80 | 61 | MATCH | `?BinaryTreeLeft@@YIPAUs_tree@@W4e_token_t@@PAU1@1@Z` |
| 10a42dc0 | 60 | diff | `?MakeComma@@YIPAUs_tree@@PAU1@0@Z` |
| 10a42e00 | 64 | MATCH | `?BinaryTree@@YIPAUs_tree@@W4e_token_t@@PAU1@1PBVType_t@@@Z` |
| 10a42e40 | 212 | diff | `?build_snode@@YIPAUs_tree@@PAVSymbol_t@@_N@Z` |
| 10a42f20 | 133 | diff | `?IsLegalOperatorForUDT@@YI_NW4e_token_t@@W4shape_e@@_N2@Z` |
| 10a42fb0 | 103 | diff | `?not_stun@@YI_NW4e_token_t@@W4shape_e@@PBVType_t@@2@Z` |
| 10a43020 | 400 | diff | `?PrepareLvalue@@YIPAUs_tree@@PAU1@H@Z` |
| 10a431b0 | 37 | diff | `?CountRightNodes@@YIHPAUs_tree@@@Z` |
| 10a431e0 | 216 | diff | `?CheckTree@TreeFinder_t@@QAE_NPAUs_tree@@@Z` |
| 10a432c0 | 59 | diff | `?sameBasicTypeAs@Type_t@@QBE_NPBV1@@Z` |
| 10a43300 | 60 | diff | `?updateModifiersAndQualifiers@Type_t@@QBEPBV1@G@Z` |
| 10a43340 | 50 | diff | `?TypeIsPtr64@s_tree@@QBE_NXZ` |
| 10a43380 | 65 | diff | `?AddUnaryNode@s_tree@@QBEPAU1@W4e_token_t@@PBVType_t@@@Z` |

Notes:
- New structs/enums are in the local declarations block at the top of trees.cpp and need merging into the shared
  headers (s_tree, Type_t, Symbol_t, ExtendedTree_t, TreeFinder_t, token/shape enums).
- Guessed spots: the key of build_snode's segment-info lookup, ChangeFabPFunc's int argument, the argument order of
  CheckLossOfData/error calls, the real-number negate path in InternalUnaryTree (newreal source), operand order of
  MakeComma.
- PerformIntegralPromotion/ForEnumInSwitch differ because the original has constant args folded by LTCG.
