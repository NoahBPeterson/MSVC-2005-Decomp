# icf.obj (src/link/icf.cpp)

Identical COMDAT folding (/OPT:ICF): contribution groups (ICF_GRP), CRC of each contribution's dependency edges, pairwise comparison (ICFCompareContext), folding and the verbose report. 31 functions at 0x4535b0..0x455f00 (plus compiler-generated EH funclets at 0x49e980..0x49fdc0, shown as unbound). First draft (2026-12-13): **all 31 written and compiling, 3 MATCH** (ICFCompareGrp, ICFCompareIcfGrp, CON::PconAssoc), stand-alone build.

## Build

    python3 tools/ltcg.py link.exe src/link/icf.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc"

`/EHsc` is needed (COMRefPtr locals in the COM-heavy comparison functions). All new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of icf.cpp: CON/MOD/SEC/GRP/EXTERNAL/ST with only the fields ICF reads, CONINFO (the 0x14-byte per-contribution record: edge list, CRC ping-pong words, relocation cache), EDGE/EDGECHUNK/EdgeIter (the inline edge enumerator), ICF_GRP, ICFCompareContext (ctor stores ulIter, the two CONs and their CONINFOs, ulMin=-1), IMAGE (private ICFAnalysis/VerboseICF, LTCG_ROOTS), COMRefPtr and COM interfaces by vtable slot, the other-module prototypes taken from the PDB names.

Approximations (not verified against the disassembly): the symbol comparison inside ICFCompareContext::FIdenticalRelocs (COM slots, argument order of FICFIdenticalStatics/Externals/Token), FICFIdenticalToken's gating on the storage class, the HeapFree'd name placeholder in VerboseICF (WszDupUtf8("")), ICFAnalysis' `g != 0` UpdateCrcEdges condition (Ghidra shows the group index), ICFCompareGrp's argument order in UpdateCrcEdges. FIdenticalDependencies/FIdenticalRelocs/InitICFGrps differ most in size (the original shares code the draft duplicates).

## Functions

| VA | symbol | status |
|---|---|---|
| 0x004535b0 | ??0ICFCompareContext@@QAE@PAUCON@@0K@Z | diff (aligned 176; ours 163 bytes, 52 vs 55 insns) |
| 0x00453650 | ?FICFData@@YG_NPAUICF_GRP@@@Z | diff (aligned 35; ours 64 bytes, 31 vs 33 insns) |
| 0x004536a0 | ?FICFGetNextBucket@@YG_NABV?$Array@PAUCON@@@@KPAK@Z | diff (aligned 658; ours 336 bytes, 118 vs 111 insns) |
| 0x00453810 | ?ICFCompareGrp@@YAHPAUCON@@0@Z | MATCH |
| 0x00453880 | ?ICFCompareIcfGrp@@YAHPBX0@Z | MATCH |
| 0x004538a0 | ?ICFComparePcon@@YAHPBX0@Z | diff (aligned 375; ours 320 bytes, 125 vs 125 insns) |
| 0x004539f0 | ?CrcEdges@@YG_NPAVIMAGE@@PAUCON@@K@Z | diff (aligned 585; ours 656 bytes, 239 vs 233 insns) |
| 0x00453c90 | ?CrcEdgesLoop@@YGXPAVIMAGE@@PAUCON@@K@Z | diff (aligned 337; ours 435 bytes, 137 vs 139 insns) |
| 0x00453e30 | ?UpdateCrcEdges@@YGXPAVIMAGE@@PAUCON@@@Z | diff (aligned 305; ours 422 bytes, 141 vs 141 insns) |
| 0x00453fd0 | ?InitCRC@@YGXPAVIMAGE@@@Z | diff (aligned 45; ours 282 bytes, 95 vs 99 insns) |
| 0x004540e0 | ?InitICFGrps@@YGX_N@Z | diff (aligned 428; ours 295 bytes, 75 vs 96 insns) |
| 0x004541c0 | ?ICFFold@@YGXPAUCON@@0_N@Z | diff (aligned 218; ours 183 bytes, 57 vs 64 insns) |
| 0x00454270 | ?FoldAssocEdges@@YGXPAUNODE@@0_N@Z | diff (aligned 232; ours 208 bytes, 86 vs 76 insns) |
| 0x00454360 | ?ReadSymsStringsAndRelocs@@YGXPAPAU_IMAGE_RELOCATION@@KPAUCON@@@Z | diff (aligned 350; ours 448 bytes, 157 vs 153 insns) |
| 0x00454530 | ?FIdenticalRelocs@@YG_NPAVIMAGE@@PAU_IMAGE_RELOCATION@@1@Z | diff (aligned 40; ours 96 bytes, 36 vs 34 insns) |
| 0x004545a0 | ?FSameDependency@ICFCompareContext@@AAE_NPAUCON@@0@Z | diff (aligned 178; ours 166 bytes, 69 vs 71 insns) |
| 0x00454650 | ?FFoldCONsEx@ICFCompareContext@@AAE_NAAK@Z | diff (aligned 139; ours 238 bytes, 94 vs 104 insns) |
| 0x00454740 | ?FICFIdenticalStatics@ICFCompareContext@@AAE_NEHKEHK@Z | diff (aligned 77; ours 185 bytes, 70 vs 74 insns) |
| 0x00454800 | ?FICFIdenticalToken@ICFCompareContext@@AAE_NAAV?$COMRefPtr@UICOFFSymRO@@@@0EE@Z | diff (aligned 561; 208 vs 205 insns) |
| 0x00454a60 | ?FICFIdenticalExternals@ICFCompareContext@@AAE_NAAV?$COMRefPtr@UICOFFSymRO@@@@0EE@Z | diff (aligned 754; 221 vs 235 insns) |
| 0x00454ce0 | ?FIdenticalDependencies@ICFCompareContext@@AAE_NXZ | diff (aligned 744; ours 684 bytes, 168 vs 222 insns) |
| 0x00454ed0 | ?FIdenticalRelocs@ICFCompareContext@@AAE_NXZ | diff (aligned 1050; ours 896 bytes, 326 vs 310 insns) |
| 0x004552b0 | ?FFoldCONs@ICFCompareContext@@QAE_NAAK@Z | diff (aligned 53; ours 80 bytes, 43 vs 37 insns) |
| 0x00455310 | ?FICFIdenticalCONs@ICFCompareContext@@AAE_NXZ | diff (aligned 911; ours 944 bytes, 347 vs 329 insns) |
| 0x00455730 | ?ICFLocateICs@@YGXABV?$Array@PAUCON@@@@IIPA_N@Z | diff (aligned 185; ours 240 bytes, 85 vs 87 insns) |
| 0x00455830 | ?ICFAnalysis@IMAGE@@AAEXXZ | diff (aligned 302; ours 365 bytes, 105 vs 111 insns) |
| 0x004559a0 | ?VerboseICF@IMAGE@@AAEXXZ | diff (aligned 1167; ours 992 bytes, 298 vs 301 insns) |
| 0x00455d90 | ?setSize@?$Array@PAUICF_GRP@@@@QAEHI@Z | diff (aligned 131; ours 160 bytes, 59 vs 67 insns) |
| 0x00455e50 | ?PconAssoc@CON@@QBEPAU1@XZ | MATCH |
| 0x00455e60 | ?ICFId@CON@@QBE_KXZ | diff (aligned 55; ours 51 bytes, 15 vs 19 insns) |
| 0x00455e90 | ?TkEmitFromPTkMod@@YGIPBUTKMOD@@@Z | diff (aligned 96; ours 96 bytes, 47 vs 43 insns) |
