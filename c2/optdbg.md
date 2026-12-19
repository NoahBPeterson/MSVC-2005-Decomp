# optdbg.obj (src/c2/optdbg.c)

First draft, 80 original rows (78 distinct functions; 10cd3b90 and 10cd3cb0 each cover two folded instantiations). All compile; 2 MATCH.

Build: `python3 tools/ltcg.py c2.dll src/c2/optdbg.c src/c2/bitvect.c --all-internal`

Inferred (not certain): GenerateLocalSym field order, DefinitionInfo/outDefs semantics, GetProgramStringForDefn details, SetSize arguments in the DFS/BFS bitsets.

| VA | function | status |
|---|---|---|
| 10cd0620 | @SymSet_SymSet@4 | diff (aligned 65, ours 107 bytes vs 107) |
| 10cd0690 | @SymSet_Add@8 | diff (aligned 117, ours 142 bytes vs 103) |
| 10cd0700 | @SymSet_Reset@4 | diff (aligned 92, ours 93 bytes vs 90) |
| 10cd0760 | @SymSet_NotEqual@8 | diff (aligned 117, ours 144 bytes vs 156) |
| 10cd0800 | @SymSet_OrAssign@8 | diff (aligned 117, ours 96 bytes vs 99) |
| 10cd0870 | @SymSet_MinusAssign@8 | diff (aligned 177, ours 128 bytes vs 167) |
| 10cd0920 | @SymSet_MinusAssignOperands@8 | diff (aligned 109, ours 96 bytes vs 111) |
| 10cd0990 | @SymSet_Iterator_Next@4 | diff (aligned 69, ours 90 bytes vs 59) |
| 10cd09d0 | @SymSet_Iterator_Iterator@12 | diff (aligned 72, ours 80 bytes vs 85) |
| 10cd0a30 | @SymSet_CompressRgSymIds@4 | diff (aligned 191, ours 213 bytes vs 210) |
| 10cd0b10 | @CDbgSymbol_CDbgSymbol@28 | diff (aligned 179, ours 218 bytes vs 196) |
| 10cd0be0 | @CDbgSymbol_AddLiveRanges@20 | diff (aligned 197, ours 144 bytes vs 157) |
| 10cd0c80 | @CControlBlock_CControlBlock@20 | diff (aligned 107, ours 260 bytes vs 260) |
| 10cd0d90 | @CControlGraph_CControlGraph@12 | diff (aligned 106, ours 109 bytes vs 109) |
| 10cd0e00 | @DebugSOptimizedCodeSymbols_db_entry@8 | diff (aligned 31, ours 105 bytes vs 105) |
| 10cd0e70 | @CControlBlock_AddPredecessor@8 | diff (aligned 315, ours 192 bytes vs 337) |
| 10cd0fd0 | @CControlBlock_GenerateGenKillSets@4 | diff (aligned 1153, ours 688 bytes vs 936) |
| 10cd1380 | @CControlBlock_UpdateLiveSetsFromSuccessors@4 | diff (aligned 467, ours 539 bytes vs 318) |
| 10cd14c0 | @CControlBlock_ComputeOutgoingDefns@4 | diff (aligned 684, ours 711 bytes vs 605) |
| 10cd1720 | @CControlBlock_PropagateReachingDefinitions@4 | diff (aligned 895, ours 937 bytes vs 482) |
| 10cd1910 | @CControlGraph_FreeExistingFlowGraph@4 | diff (aligned 80, ours 125 bytes vs 125) |
| 10cd1990 | @CControlGraph_Init@4 | diff (aligned 801, ours 826 bytes vs 754) |
| 10cd1c90 | @CControlGraph_SetBlockOffsets@4 | diff (aligned 212, ours 274 bytes vs 252) |
| 10cd1d90 | @CControlGraph_GetOffsetForInstruction@16 | diff (aligned 56, ours 80 bytes vs 78) |
| 10cd1de0 | @CControlGraph_InitLiveVarAnalysis@4 | diff (aligned 473, ours 370 bytes vs 358) |
| 10cd1f50 | @CControlGraph_AnalyzeLiveVars@4 | diff (aligned 57, ours 127 bytes vs 113) |
| 10cd1fd0 | @CControlGraph_ProcessFunc@8 | diff (aligned 1143, ours 592 bytes vs 752) |
| 10cd22c0 | @CSymIdCallbackDefault_GetOperandsFromTuple@12 | diff (aligned 255, ours 305 bytes vs 250) |
| 10cd23c0 | @CSymIdCallbackDefault_GetDefsAndUsesForInstruction@16 | diff (aligned 49, ours 136 bytes vs 119) |
| 10cd2440 | @CDbgInfoGenerator_CDbgInfoGenerator@12 | diff (aligned 295, ours 320 bytes vs 161) |
| 10cd24f0 | @CDbgInfoGenerator_ProcessBlockEnd@12 | diff (aligned 197, ours 232 bytes vs 149) |
| 10cd2590 | @CDbgInfoGenerator_ProcessBlockStart@12 | diff (aligned 319, ours 272 bytes vs 234) |
| 10cd2680 | @CDbgInfoGenerator_ProcessLiveVars@24 | diff (aligned 716, ours 416 bytes vs 579) |
| 10cd28d0 | @CDbgInfoGenerator_GenerateLiveInstance@20 | diff (aligned 284, ours 425 bytes vs 413) |
| 10cd2a70 | @CDbgInfoGenerator_GetProgramStringForDefn@12 | diff (aligned 318, ours 270 bytes vs 268) |
| 10cd2b80 | @CVTypeForBEType@4 | MATCH |
| 10cd2be0 | @CDbgInfoGenerator_GetDbgSymbolForSymid@8 | diff (aligned 460, ours 490 bytes vs 470) |
| 10cd2dc0 | @CDbgInfoGenerator_GenerateSLocalSyms@4 | diff (aligned 296, ours 144 bytes vs 268) |
| 10cd2ed0 | @CDbgInfoGenerator_GenerateSDefRangeSyms@4 | diff (aligned 1618, ours 800 bytes vs 1267) |
| 10cd33d0 | @CDbgInfoGenerator_GenerateProcSym@4 | diff (aligned 608, ours 515 bytes vs 371) |
| 10cd3550 | @CDbgInfoGenerator_GenerateLocalSym@28 | diff (aligned 275, ours 269 bytes vs 223) |
| 10cd3630 | @CDbgInfoGenerator_GenerateDefRangeSym@28 | diff (aligned 352, ours 308 bytes vs 202) |
| 10cd3700 | @CDbgInfoGenerator_GenerateDefRange2Sym@24 | diff (aligned 528, ours 352 bytes vs 363) |
| 10cd3870 | @String_Append@8 | diff (aligned 349, ours 176 bytes vs 370) |
| 10cd39f0 | @StringTable_StringTable@4 | diff (aligned 165, ours 178 bytes vs 102) |
| 10cd3a60 | @BitSet_SetSize@8 | diff (aligned 33, ours 111 bytes vs 111) |
| 10cd3ad0 | @Array_U32_64_Append@8 | diff (aligned 39, ours 64 bytes vs 84) |
| 10cd3b30 | @Array_Operand_64_Append@8 | diff (aligned 61, ours 80 bytes vs 90) |
| 10cd3b90 | @Array_U32_256_Append@8 | diff (aligned 39, ours 64 bytes vs 84) |
| 10cd3bf0 | @MapBuckets_Add@12 | diff (aligned 256, ours 300 bytes vs 177) |
| 10cd3cb0 | @Array_U8_4096_Append@8 | diff (aligned 62, ours 64 bytes vs 78) |
| 10cd3d00 | @HA_LI_Find@12 | diff (aligned 224, ours 204 bytes vs 204) |
| 10cd3dd0 | @HA_LI_Add@12 | diff (aligned 87, ours 115 bytes vs 101) |
| 10cd3e40 | @HA_LI_FixedSizeArray@12 | diff (aligned 12, ours 96 bytes vs 98) |
| 10cd3eb0 | @HA_DEF_Find@16 | diff (aligned 231, ours 201 bytes vs 201) |
| 10cd3f80 | @HA_INSTR_Find@16 | diff (aligned 231, ours 201 bytes vs 201) |
| 10cd4050 | @HA_SYM_Find@16 | diff (aligned 219, ours 194 bytes vs 194) |
| 10cd4120 | @HA_SYM_begin@8 | diff (aligned 20, ours 55 bytes vs 55) |
| 10cd4160 | @FSA_TUP4096_FixedSizeArray@12 | diff (aligned 13, ours 96 bytes vs 97) |
| 10cd41d0 | @Array_U32_16_Append@8 | diff (aligned 45, ours 64 bytes vs 78) |
| 10cd4220 | _SortedArray_LiveRange_Compare | MATCH |
| 10cd4240 | @HA_LI_ExtendTable@8 | diff (aligned 358, ours 395 bytes vs 315) |
| 10cd4380 | @HA_DEF_Add@12 | diff (aligned 138, ours 112 bytes vs 113) |
| 10cd4400 | @HA_DEF_FixedSizeArray@12 | diff (aligned 18, ours 95 bytes vs 95) |
| 10cd4460 | @HA_INSTR_Add@12 | diff (aligned 102, ours 96 bytes vs 97) |
| 10cd44d0 | @HA_INSTR_FixedSizeArray@12 | diff (aligned 18, ours 95 bytes vs 95) |
| 10cd4530 | @HA_SYM_Add@12 | diff (aligned 99, ours 105 bytes vs 96) |
| 10cd4590 | @HA_SYM_FixedSizeArray@12 | diff (aligned 12, ours 96 bytes vs 98) |
| 10cd4600 | @HA_TUP_Find@16 | diff (aligned 219, ours 194 bytes vs 194) |
| 10cd46d0 | @HA_TUP_FixedSizeArray@12 | diff (aligned 12, ours 96 bytes vs 98) |
| 10cd4740 | @HA_DEF_ExtendTable@8 | diff (aligned 444, ours 381 bytes vs 291) |
| 10cd4870 | @HA_INSTR_ExtendTable@8 | diff (aligned 553, ours 473 bytes vs 316) |
| 10cd49b0 | @HA_SYM_ExtendTable@8 | diff (aligned 344, ours 396 bytes vs 302) |
| 10cd4ae0 | @HA_TUP_Add@12 | diff (aligned 135, ours 96 bytes vs 96) |
| 10cd4b40 | @HA_TUP_ExtendTable@8 | diff (aligned 481, ours 484 bytes vs 302) |
| 10cd4c70 | @CControlGraph_DepthFirstSearch_ProcessBlockForLiveVars@8 | diff (aligned 792, ours 592 bytes vs 814) |
| 10cd4fa0 | @CControlGraph_BreadthFirstSearch_ProcessBlockForReachingDefs@8 | diff (aligned 879, ours 795 bytes vs 633) |
| 10cd5220 | @Queue_U32_Grow@4 | diff (aligned 70, ours 138 bytes vs 138) |
