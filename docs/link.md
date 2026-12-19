# Decompiling a link.exe module

How to write one PDB module of link.exe (VC++ 2005 SP1, 14.00.50727.762) as C++ in `src/link/<obj>.cpp`, so that it
compiles, links with the modules already done, and scores against the original. Written from the pilot modules
output.obj, memory.obj and hash.obj (2026-12-13; status pages `src/link/<obj>.md`). Read docs/c2/decomp.md first:
the method is the same, only the language, the flags and the naming differ. This page lists what is different.

## The binary

2,046 functions (578 KB) in 85 objects (`obj` column of work/index/link.exe.csv), plus 207 file-local `static`
rows (no name; `flags` = static) and the CRT. Rich header: 88 "LTCG C++" objects. Every module was compiled as C++
with `/GL` and linked `/LTCG`, so, as in c2.dll, functions nothing outside link.exe reaches got **custom register
conventions** (about half: 960 of 1,987), and callees from other modules are inlined across objects.

Names are C++-mangled and carry the full signature: 906 free `__stdcall` functions (`?F@@YG...`: `/Gz` is the
default convention), 48 `__cdecl` (`YA`: varargs, qsort callbacks), 908 methods (`__thiscall`, and COM interfaces
`__stdcall` with `this` on the stack: `UAG`), templates (`Array<T>`, `Map<K,V,H>`, `CCoffSymROT<IMAGE_FILE>`...).
`wchar_t` is spelled `G` (unsigned short): `/Zc:wchar_t-`. Data publics (776, with types) are in the PDB but not in
work/index: `tools/ltcgcpp.py globals` prints them.

## Flags

    /O2 /MD /Gy /Gz /TP /Zc:wchar_t-      (+ /GL, added by the tools; /GS is the default and is on)

Confirmed on the pilot's 21 MATCHes (2026-12-13, all three modules in one link) (leaves and custom-convention functions alike), e.g.
`StdOutFlush` 0x486100, `OutputInit` 0x486070, `AllocBlk` 0x47cbc0 (args in edi/eax), `SzUtf8Dup` 0x47d770.
`/GS` is on: `SzDupWsz` 0x47d6b0 has the cookie (a local CPINFO) and its shape is right with the default. No
frame pointers except where LTCG aligns the stack (`and esp,-8` frames: `Malloc`, `FreeHeap`, `Fatal`; open, as in c2).
The image imports `__CxxFrameHandler3`, so some modules use C++ EH: add `/EHsc` per module when a function has an EH
state table (`__ehhandler$` statics, `mov fs:0` prologues); the pilot modules have none. link.exe aligns functions to
16 bytes (int3 padding), as our probe link does, so sizes compare directly.

## Files

| file | what |
|---|---|
| `src/link/link.h` | the one header a module includes: CRT/Win32 headers, message numbers, record types (BLK, LHEAPV, HT, ELEMENT, FI, ...), globals (VA + the PDB's type), every function prototype by module (VA, `regs:`), and inline copies of other modules' functions (`...Inl`) |
| `src/link/<obj>.cpp` | the module, functions in address order, each preceded by `// 0x<va>` and `regs:` when the original's convention is custom |
| `src/link/<obj>.md` | status: build command, MATCH count, per-function notes, blockers |
| `src/link/probe_<obj>.cpp` | hand-written stand-in callers (`probe_*` functions): never scored, never original code |

Header rules are c2's (declare once, in link.h, with the defining module's signature; no local declaration blocks;
globals next to their owner with their VA). In C++ a wrong declaration does not crash LTCG as in C; it **mangles
differently**, so the call stays an unresolved external and the cross-module link is lost silently. Take parameter
and return types from the PDB name (`ltcgcpp.py sigs`), including `const`, `unsigned long` vs `unsigned int`,
`bool`, references, and class vs struct (`PAVIMAGE@@` is `class IMAGE*`, `PAUFI@@` is `struct FI*`). Check the
`unresolved` line of a run for names that should resolve.

## Signatures and globals

    python3 tools/ltcgcpp.py sigs link.exe <obj>       # demangled prototype, VA, size, convention per function
    python3 tools/ltcgcpp.py globals link.exe <obj>    # data publics the module's code touches, with their types

`sigs` says `std` when the original's entry fits the declared convention, else `custom: in <regs>, ret N` (the
registers the entry reads, the bytes it pops). `custom: in -, ret 0` on a function with parameters means LTCG
removed them: either unused (InfoOpen 0x485f20 ignores its argument and reads szInfoFilename) or the **same
constant in every caller** (StdOutPutc 0x486160 always gets L'\n'; Init_HT 0x44e710 always 0x400, 0x80,
SzFromExternal, 0). Such a function needs a stand-in caller passing the constant (below). A static function has no
row name: bind it with `// @ 0x<va>` on the line before it (Expand_HT 0x44e920); a dynamic initializer or
destructor of a file-scope object with `// @ 0x<va> ??__Ename@@YAXXZ` (memory.obj's `heap`, 0x4a0590/0x4a0c60).
Known false positive: an alignment nop that reads a register (`lea ecx,[ecx]`) counts as an entry input, so a few
standard functions show as custom (SzUtf8Dup 0x47d770 "in ecx"); harmless, it still matched.

## Build and score

One module (C++ sources need no special flag: `.cpp` switches ltcg.py to mangled-name roots, tools/ltcgcpp.py):

    python3 tools/ltcg.py link.exe src/link/<obj>.cpp [src/link/probe_<obj>.cpp] --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" [--show] [--disasm SYM] [--tag NAME]

Everything in one /LTCG link (all `src/link/*.cpp` modules plus their `probe_*.cpp` files): the number that counts,
because LTCG inlines and re-registers other modules' helpers only when they are in the same link:

    python3 tools/c2score.py --bin link.exe [--modules memory,hash] [-v] [--disasm SYM]

It prints per module written / bound / MATCH / bytes and writes work/decomp/progress/link_summary.json and
link_functions.txt. Builds run on the AWS build box (work/c2box/IP) automatically; keep at most 4 in flight.

How `--all-internal` works for C++ (tools/ltcgcpp.py): the sources are first compiled and linked once to learn the
mangled names they define (cached per source by the hash of its include closure, work/ltcg/<tag>/names_<obj>.json);
each binds to the original function of the same mangled name; a standard-convention one is exported by that name, a
custom one gets an `extern "C"` forwarder `c2root_<obj>_<k>` (built from the demangled signature; methods are
called as `p->Class::Method(...)`, and the wrapper defines private/protected as public) under `inline_depth(0)`, so
LTCG keeps it out of line and picks its registers. File-local functions are never exported (a forwarder, or nothing
for initializers). Constructors, destructors and operators with a custom convention are exported (no forwarder).

## Workflow

1. `ltcgcpp.py sigs` and `globals` for the module; the disassembly (`python3 tools/disasm.py link.exe <va|symbol>`)
   and Ghidra's C (`work/decomp/link.exe/c/<64K block>.c`, functions.csv lists which block has which function).
2. Add the module's prototypes, types and globals to link.h (in the module's block, address order). Write every
   function in address order with `// 0x<va>` and `regs:` comments.
3. Stand-ins: a `probe_<obj>.cpp` with `#pragma inline_depth(0)` callers for functions whose constant arguments
   LTCG folded (see `sigs`: `in -` with parameters). A function a hand stand-in calls gets no generated forwarder.
4. Compile and tune with `ltcg.py ... --all-internal`; then `c2score.py --bin link.exe` and check no other module lost
   a MATCH.
5. Write `src/link/<obj>.md`. Commit only your paths (never `git stash`/`checkout`/`reset`/`commit -a`).

## Levers that worked (pilot)

- **Separate early returns** (`if (!p) return 0; if (p == stdout) return 0;`) for the original's inline early exits:
  InfoClose 0x485ee0 (aligned 8 to MATCH); `||` or a nested if put the shared return at the end.
- **A temporary for an argument evaluated first**: `intptr_t h = (intptr_t)_wtoi64(sz); _open_osfhandle(h, ...)`
  (FIsRunningUnderIDE 0x485e70). Written inline, the constant argument was pushed before the call.
- **Compare operand order**: `if (pblk->cbAlloc >= cb) return;` vs `if (cb <= pblk->cbAlloc)` (GrowBlk 0x47cc20);
  `if (ch & 0x80)` gives `jns`, `if (ch < 0)` gives `jge` (FUTF8 0x47d930).
- **`strlen(sz) + 1` in one expression** (`lea esi,[eax+1]`), not `cb = strlen(sz); cb++` (IbAppendStr 0x47cc90).
- **`__declspec(noreturn)` on Fatal and BadExitCleanup**: link.exe's callers don't pop Fatal's arguments and jump to
  BadExitCleanup. LTCG also infers noreturn for functions that end in ExitProcess/Fatal (UnableToExtendMap,
  OutOfILKSpace: their callers `jmp` to them), so those need nothing.
- **`_ReturnAddress()`** is the third argument of `Fatal(NULL, LNK_INTERNALERR /*1000*/, ...)` everywhere (the
  pushed `[esp+N]` is the function's return address). Declare it yourself (`extern "C" void* _ReturnAddress(void);
  #pragma intrinsic(_ReturnAddress)`): intrin.h clashes with windows.h in VS2005.
- **Other modules' functions that LTCG inlined** get `__forceinline ...Inl` copies in link.h (PvAllocInl = am.obj
  PvAlloc, PvAllocZInl = bufio PvAllocZ, PvCallocInl = Calloc's body, FileSeekSetInl/MappedSeekSetInl = am.obj
  FileSeek + bufio MappedSeek with SEEK_SET). Branch order inside a copy matters: PvCallocInl tests `!fINCR` first.
- **`#pragma inline_depth(0)` brackets** where the original calls a function our small probe would inline:
  Strdup(const wchar_t*) calls SzDup (Strdup(const char*) inlines it); all of hash.obj.
- **Header inlines from the original** (a class's inline constructor/destructor) are fine in link.h: `Heap`'s
  HeapCreate/HeapDestroy pair came out right as memory.obj's dynamic initializer.

## Status (2026-12-13)

`python3 tools/c2score.py --bin link.exe`: **21 of 2,046 MATCH** (1,608 bytes): output 9 of 11, memory 11 of 30
(28 functions plus heap's dynamic initializer and atexit destructor), hash 1 of 6. Every function of the three
modules is written and compiles. Per-function notes: src/link/output.md, memory.md, hash.md.

## What still blocks matches

1. Callees in modules not yet decompiled: their custom conventions (CleanUp edi, PostNote eax, DBG_ClosePDB ecx,
   FileSeek eax/ecx, ExtendMapView eax/ecx) appear only when their module is in the link; until then the caller
   pushes arguments (UnableToExtendMap, OutOfDiskSpace, OutOfILKSpace: aligned 9-19). Either decompile the callee's
   module or write a stand-in with the right body shape in `<obj>_stubs.cpp` (docs/c2/decomp.md).
2. 8-byte stack alignment (`and esp,-8` frames in Malloc, FreeHeap, Fatal), as in c2.
3. Varargs printf wrappers (InfoPrintf/StdOutPrintf 0x485ff0/0x486120): the original loads the format into eax
   before the branch; no spelling found yet (6 tried).
4. Mangled-name details: a declaration differing from the definer's in `unsigned int`/`unsigned long` or const
   gives an unresolved external without an error; check the run's `unresolved` list.
