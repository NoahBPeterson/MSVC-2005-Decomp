# lnkmain.obj (src/link/lnkmain.cpp)

The linker's driver: command-line / directive switch parser (`ProcessLinkerSwitches`, 17,901 bytes), `LinkerMain`,
the incremental-link checks, `SpawnFullBuild` (re-exec with /FULLBUILD), `SaveImage`, `BuildArgList`,
`ApplyDirectives`, three ICF'd `Array<T>::append` aliases at 0x4718e0, `MOD::FILImage`, and the `ticCounter`
object's dynamic initializer (0x4a04d0) and atexit destructor (0x4a0ad0). First draft (2026-12-13): every function
is written and compiles; **5 of 21 bound functions MATCH** in a stand-alone build (not scored in the full link).

## Build

    python3 tools/ltcg.py link.exe src/link/lnkmain.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

All new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the
top of lnkmain.cpp (IMAGE's fields up to 0x400 with explicit padding, MOD, LIBS, ARP, ARGUMENT_LIST, NAME_LIST, ST,
CTickCount, Array<T>, and prototypes of other modules' functions from the PDB names). `WARN0/1/2` wrap `Warning`:
its real shape is `Warning(msg, ...)` (szFile = NULL) while the PDB mangles `(const wchar_t*, unsigned, ...)`.

## Functions (address order)

| VA | function | status |
|---|---|---|
| 0x46bc40 | FScanSwitches | MATCH |
| 0x46bc90 | LinkerUsage | diff (aligned 11; EmitHelp arg, exit) |
| 0x46bcb0 | FIncrementalLinkSupported | diff (loop shape; aligned 292) |
| 0x46bda0 | CheckEnCSettings | diff (aligned 48, same instruction count) |
| 0x46be70 | ProcessLinkerSwitches | diff (compiles; 4834 vs 4907 insns; a flat if/else chain, the original nests by mode) |
| 0x470460 | DisableIncrementalLink | MATCH |
| 0x470480 | CheckSwitchesForIncrementalLink | diff (aligned 267) |
| 0x470710 | SpawnFullBuild | diff (aligned 126) |
| 0x470920 | ResetLibsAndMods | diff (aligned 112) |
| 0x470990 | SaveImage | diff (aligned 60) |
| 0x470a30 | LinkerMain | diff (aligned 2768; signature `QAPAG` fixed) |
| 0x471700 | BuildArgList | diff (aligned 264) |
| 0x471850 | ApplyDirectives | diff (aligned 50) |
| 0x4718e0 | Array<char*>, Array<MOD*>, Array<const wchar_t*>::append (3 ICF aliases) | diff (38) |
| 0x471920 | MOD::FILImage | MATCH |
| 0x4a04d0 | ??__EticCounter (dynamic initializer) | MATCH |
| 0x4a0ad0 | ??__FticCounter (atexit destructor) | MATCH |

Not written: none.

## Notes / blockers

- Some third-party calls were reconstructed from Ghidra's C with custom register conventions; argument order of
  `CopyFileToReproDir` (real params: szRepro?, NULL, file, prefix, false), `AddArgumentToList` (pmod, list, sz, szOrig),
  `FValidSubsystemVersion`, `SzSearchLibEnv`, `PrescanCommandLine`/`ParseCommandLine` strings are best guesses.
- Globals whose address was not recovered (declared extern, no VA): g_ustManifest, g_slManifestDeps, g_rgszMidlArgs,
  g_rgpicfgrp. NAME_LISTs at 0x4a5970/0x4a597c/0x4a5980 are the three assembly lists.
- The inline CTickCount ctor/dtor in the local block also bind to 0x4299f0/0x429a30 (another module's out-of-line
  copies); drop them when that module is written.
- IMAGE field names beyond 0x40 (file header) / 0x54 (optional header, PE32+ layout) are inferred from the switch
  each flag byte belongs to; unknown ones are named by offset.
