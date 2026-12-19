# delay.obj (src/link/delay.cpp)

link.exe's /DELAYLOAD support: the option list (`DelayLoad`, `FDelayLoadLib`, `FSameDelayLoadDllsList`, `ReportUnusedDelayDlls`, `FInvalidDelayLoadDll`, `CheckDisableDelayLoad`), the COFF-section readers used for short imports (`PImgSectHdrFromSz` x2, `SzHintName`, `FLoadingImport`), the 33 `CImplib::EmitDataDL_*` / `EmitRelocsDL_*` thunk pieces (incl. 4 ICF aliases at 0x437d00), the layout of one delay-import member (`CsymDelayCode`, `CsecDelayCode`, `CbStringTable`, `CreateDelaySectionHeaders`, `CalcDelayLoadSymbols`, `CImplib::EmitDelayLoadCode`) and `IMAGE::SortDelayIdata`. 0x4373f0..0x43abe6, 49 functions (rows of work/index with the ICF aliases), first draft. **All 49 written and compiling; 13 MATCH** (ltcg.py, 2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/delay.cpp --all-internal --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

No probe file. All new types and globals are in the "local declarations: to merge into the shared headers" block at the top of delay.cpp: a copy of cimplib.cpp's CImplib/Buffer/IMAGE stand-ins extended with the delay members (CImplib::EmitDataDL_*, EmitDelayLoadCode, IMAGE::SortDelayIdata), plus `DTI` (per-machine delay description), `SecAttrib`, `ARGUMENT_LIST`, `SYMREC`/`AUXREC`. The data this module owns is defined in the file: `g_rgDelaySecAttrib` (0x4a50d0, 24 kinds) and the four machine tables (x86 0x4020d0, IA64 0x402160, AMD64 0x4021f8, ARM 0x402270; code bytes, relocation lists and section-kind lists dumped from the binary). `g_szNullDelayDescriptor` (0x401c50) is declared extern.

## Notes / uncertainty

- Ghidra's C is badly damaged for the register-convention functions (this/arguments in eax/ecx/ebx/edi, lost stack arguments); the parameter *roles* of **CreateDelaySectionHeaders** (0x438840), **CalcDelayLoadSymbols** (0x438f70) and **EmitDelayLoadCode** (0x43a4e0) are inferred from the disassembly and Ghidra together and are the least certain part: which of the bool/ulong parameters is fOrd / fBind / fFirst / fUnload and which ulong is which .debug$S size (the call in EmitDelayLoadCode passes cbDll+0x3f, cbCv+0x2a, +0x35, +0x36 in guessed slots), and the symbol-table layout of the rare IA64/AMD64/ARM branches. The section/symbol layout of the x86 case follows Ghidra's field offsets (18-byte symbols, aux records at +0x12).
- In EmitDelayLoadCode the section-header scratch array and the 0x708-byte symbol array live on the stack in the original; here the headers use GlobalImgSecHdr as scratch and CalcDelayLoadSymbols gets `rgsh - 1` (the original indexes the header array by 1-based section number).
- ImportData (cimplib's 0x48-byte record) is read through the ID_* offset macros: +0x14 file position (kept in `cbPad` here), +0x18 machine, +0x1a by-name flag, +0x1c hint, +0x1e fNoThunk, +0x20 rgisym[20].
- PImgSectHdrFromSz(int, IFH*, ...) ignores its name parameter: the original always searches ".idata$5". SzHintName's static `Buffer` (0x4b3f0c) shows as unbound (its dynamic initializer is not matched).
- The two `PImgSectHdrFromSz` overloads, `FLoadingImport` and the other callees' conventions (custom in the original) only appear when their modules are in the same link.
- The file-local state (`DelayLoadDlls` at 0x4a831c, `fNotFirstDll` 0x4a624a, `rgisecDelay` 0x4a82ec, `rgisymDelay` 0x4a82c4, `fDelayInit` 0x4b2fe5) has no public symbol; the names are ours.

## Functions

| VA | size | status | function |
|---|---|---|---|
| 0x004373f0 | 86 | diff, 1   aligned 10 | `?DelayLoad@@YGXPBG@Z` |
| 0x00437450 | 181 | diff, 99   aligned 33 | `?CheckDisableDelayLoad@@YGXPAVIMAGE@@@Z` |
| 0x00437510 | 89 | diff, 13   aligned 17 | `?FDelayLoadLib@@YG_NPBG@Z` |
| 0x00437570 | 113 | MATCH | `?FSameDelayLoadDllsList@@YG_NPAUNAME_LIST@@@Z` |
| 0x004375f0 | 66 | diff, 16   aligned 10 | `?ReportUnusedDelayDlls@@YGXXZ` |
| 0x00437640 | 48 | MATCH | `?FInvalidDelayLoadDll@@YG_NPBG@Z` |
| 0x00437670 | 124 | diff, 104   aligned 51 | `?PImgSectHdrFromSz@@YGPAU_IMAGE_SECTION_HEADER@@PAU1@KPBDPA_N@Z` |
| 0x004376f0 | 259 | diff, 234   aligned 241 | `?PImgSectHdrFromSz@@YGPAU_IMAGE_SECTION_HEADER@@HPAU_IMAGE_FILE_HEADER@@PBDPA_N@Z` |
| 0x00437800 | 953 | diff, 756   aligned 831 | `?SzHintName@@YGPAD_NPBUIMPORT_OBJECT_HEADER@@HPAU_IMAGE_FILE_HEADER@@PA_NPAG@Z` |
| 0x00437bc0 | 23 | MATCH | `?EmitDataDL_DelayDescr@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437be0 | 23 | MATCH | `?EmitDataDL_NullDelayDescr@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437c00 | 128 | diff, 63   aligned 86 | `?EmitDataDL_CvCompile2@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437c80 | 92 | diff, 70   aligned 103 | `?EmitDataDL_INT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437ce0 | 26 | diff, 7   aligned 12 | `?EmitDataDL_IAT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437d00 | 52 | MATCH | `?EmitDataDL_NullIAT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437d00 | 52 | MATCH | `?EmitDataDL_NullINT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437d00 | 52 | MATCH | `?EmitDataDL_NullBoundIAT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437d00 | 52 | MATCH | `?EmitDataDL_BoundIAT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437d40 | 40 | MATCH | `?EmitDataDL_HintName@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437d70 | 29 | MATCH | `?EmitDataDL_DelayThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437d90 | 29 | MATCH | `?EmitDataDL_ExternDefn@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437db0 | 27 | MATCH | `?EmitDataDL_DllName@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437dd0 | 29 | MATCH | `?EmitDataDL_TailMerge@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437df0 | 188 | diff, 174   aligned 309 | `?EmitRelocsDL_DelayDescr@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437eb0 | 38 | diff, 30   aligned 40 | `?EmitRelocsDL_INT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437ee0 | 70 | diff, 53   aligned 90 | `?EmitRelocsDL_IAT@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437f30 | 85 | diff, 77   aligned 92 | `?EmitRelocsDL_DelayThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437f90 | 93 | diff, 91   aligned 111 | `?EmitRelocsDL_ExternDefn@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00437ff0 | 93 | diff, 91   aligned 111 | `?EmitRelocsDL_TailMerge@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438050 | 189 | diff, 89   aligned 213 | `?EmitDataDL_CvDelayThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438110 | 68 | diff, 61   aligned 63 | `?EmitRelocsDL_CvDelayThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438160 | 68 | diff, 61   aligned 63 | `?EmitRelocsDL_CvTailMergeThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x004381b0 | 175 | diff, 82   aligned 164 | `?EmitDataDL_CvTailMergeThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438260 | 139 | diff, 67   aligned 89 | `?EmitDataDL_CvExpThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x004382f0 | 68 | diff, 61   aligned 63 | `?EmitRelocsDL_CvExpThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438340 | 108 | diff, 58   aligned 62 | `?EmitDataDL_TailMergeXdata@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x004383b0 | 196 | diff, 192   aligned 161 | `?EmitDataDL_IA64Plabel@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438480 | 163 | diff, 153   aligned 204 | `?EmitRelocsDL_IA64Plabel@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438530 | 163 | diff, 153   aligned 204 | `?EmitRelocsDL_IA64ExternPlabel@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x004385e0 | 108 | diff, 58   aligned 62 | `?EmitDataDL_TailMergePdata@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x00438650 | 85 | diff, 77   aligned 92 | `?EmitRelocsDL_TailMergePdata@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x004386b0 | 180 | diff, 158   aligned 87 | `?CbStringTable@@YGKPBDII_N11K@Z` |
| 0x00438770 | 195 | diff, 126   aligned 151 | `?CsymDelayCode@@YGKG_N000K@Z` |
| 0x00438840 | 1838 | diff, 1319   aligned 3064 | `?CreateDelaySectionHeaders@@YGXK_NPAU_IMAGE_SECTION_HEADER@@PAEPAKKPBD4000KK0KK@Z` |
| 0x00438f70 | 5331 | diff, 4312   aligned 7925 | `?CalcDelayLoadSymbols@@YGXPAE0PAKPBD2I2PAU_IMAGE_SECTION_HEADER@@_N444K@Z` |
| 0x0043a450 | 138 | diff, 116   aligned 43 | `?CsecDelayCode@@YGG_N000@Z` |
| 0x0043a4e0 | 1574 | diff, 1230   aligned 1553 | `?EmitDelayLoadCode@CImplib@@QAEX_N0ABUIMPORT_OBJECT_HEADER@@HPAU_IMAGE_FILE_HEADER@@GPBDPAU_IMAGE_SECTION_HEADER@@PAEPAUImportData@@PA_N@Z` |
| 0x0043ab10 | 87 | diff, 137   aligned 117 | `?FLoadingImport@@YG_NHPAU_IMAGE_FILE_HEADER@@_NPBGPBD@Z` |
| 0x0043ab70 | 118 | diff, 45   aligned 100 | `?SortDelayIdata@IMAGE@@AAEXXZ` |
