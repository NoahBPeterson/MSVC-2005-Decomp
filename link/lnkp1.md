# lnkp1.obj (src/link/lnkp1.cpp)

link.exe pass 1: entry-point / subsystem inference (LookForMain, LookForWinMain, FInferEntryPoint ...),
DoMachineDependentInit, command-line input processing (PmodPreprocessFile, Pass1Arg), the .def file handling
(FPass1DefFile), weak externals, MIDL invocation, subsystem version defaults, ResolveExternalsInLibs and `IMAGE::Pass1`.
28 functions at 0x471940..0x474a9f (12,408 bytes with the string data and two EH funclets). All 28 are written
and compile; **0 MATCH** (first draft, standalone link; callees from other modules are not in this link).

## Build

    python3 tools/ltcg.py link.exe src/link/lnkp1.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc"

`/EHsc` is needed (C++ EH state tables in InvokeMIDL via `SafeStackAllocator<4096>` and in FInferEntryPoint via a
temporary wide string). Local declarations (IMAGE/MOD/LIB/... views, Array/Map/EnumMap, globals, prototypes of other
modules' functions) are in the block at the top of the .cpp, to be merged into link.h.

## Functions (aligned = LTCG score output; all "diff")

| VA | function | status | notes |
|---|---|---|---|
| 0x471940 | LookForEntry | diff, aligned 217 | records of 3 pointers (display, name, startup); HT lookup with pv = the ST |
| 0x471a00 | LookForMain | diff, aligned 43 | machine switch with fall-through to the managed strings, 163 vs 163 insns |
| 0x471bf0 | LookForWinMain | diff, aligned 44 | same; image in ebx in the original |
| 0x471d80 | PextEntryPoint | diff, aligned 27 | `_` prefix for x86/SH4 non-`?` names |
| 0x471e30 | FSetEntryPoint | diff, aligned 40 | |
| 0x471e70 | DoMachineDependentInit | diff, aligned 175 | per-machine *LinkerInit(image, &f) switch |
| 0x4721b0 | ProcessLib | diff | FileSeek(fd, 8) + LIB::ReadSpecialLinkerInterfaceMembers; FileSeek is inlined in the original (am.obj not in this link) |
| 0x472240 | PmodProcessObjectFile | diff, aligned 248 | PmodCreate call keeps its 4 stack args (original drops one const param) |
| 0x4723c0 | FResFile | diff | FileSeek 0 + FileRead(fd, &dw, 4); inlined in the original |
| 0x472490 | PmodPreprocessFile | diff, aligned 235 | FileOpen(sz, 0x8000, 0, 0) |
| 0x4725b0 | SetDefaultOutFilename | diff, aligned 636 | the extension strcats are expanded inline in the original |
| 0x4728c0 | IMAGE::Pass1Arg | diff, aligned 173 | open question below |
| 0x4729e0 | IMAGE::ResolveExternalsInLibs | diff | FileOpen is inlined in the original (PfiClosedCached / MappedOpen / BufferedOpen) |
| 0x472c70 | WarningIgnoredExports | diff, aligned 10 | 17 vs 17 insns |
| 0x472cb0 | FPass1DefFile | diff | the local ARGUMENT_LIST for the .exp is only partly initialised in the original (flags left alone) |
| 0x4732a0 | WarningConflictingLibs | diff, aligned 66 | 36 vs 36 insns |
| 0x473300 | DefineWeakExternals | diff, aligned 161 | EnumMap<EXTERNAL*,WEAK_DEFAULT,..>::next is another module's |
| 0x4733e0 | AssignWeakExternals | diff, aligned 222 | |
| 0x473520 | IMAGE::FInferEntryPoint | diff | EH (temporary wide string freed on unwind) |
| 0x473790 | IMAGE::FInferSubsystemAndEntry | diff, aligned 118 | |
| 0x4738a0 | FValidSubsystemVersion | diff, aligned 26 | |
| 0x473970 | IMAGE::SetDefaultSubsystemVersion | diff | |
| 0x473af0 | IMAGE::CheckSubsystemVersion | diff, aligned 77 | the %u.%02u formatter is a static in cvtcil.obj (0x432470); written as swprintf_s |
| 0x473b80 | InferComEntryPoint | diff | |
| 0x473e00 | InvokeMIDL | diff | EH (SafeStackAllocator<4096> destructor) |
| 0x474280 | ProcessResFiles | diff | |
| 0x474560 | IMAGE::Pass1 | diff | |
| 0x474a00 | Array<WEAK_DEFAULT>::setSize | diff, aligned 86 | explicit specialisation, 8-byte elements |

The two `static` rows (0x49e910 and 0x4a0040) are the EH handlers of FInferEntryPoint / InvokeMIDL; they come
from the `/EHsc` state tables and are not written as source.

## Open questions / blockers

- **Pass1Arg**: the original has one stack argument (plib) and reads its low byte as the third argument
  (`OutFilename == 0 && (char)plib == 0` before the final SetDefaultOutFilename). The PDB signature is
  (parg, plib, bool). Written as (parg, plib, f) with `!f`; callers pass false.
- **IMAGE::PmodCreate** (private, 0x426f40) is called with (szNew, szOrig, 0, NULL, 0); the original passes four
  stack words (one constant parameter was dropped by LTCG). `friend` declarations give the two callers access.
- **FInferSubsystemAndEntry / ResolveExternalsInLibs arguments** that Ghidra shows as garbage (the two bool flags of
  ResolveExternalsInLibs, the bool of ProcessPGDFile and of SetMachine) are guessed as false/true constants.
- Cross-module callees (FileSeek, FileRead, FileOpen, EnumMap::next, ST::LookupExternSz ...) are inlined or
  re-registered by LTCG only when their modules are in the link: scores will move once the neighbours are in.
