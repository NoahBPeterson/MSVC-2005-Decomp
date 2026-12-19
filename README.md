# MSVC-2005-Decomp

A decompilation of the Visual C++ 2005 SP1 toolchain (`VC/Bin`, build 14.00.50727.762): the compiler driver
`cl.exe`, the front ends `c1.dll` / `c1xx.dll`, the code generator `c2.dll` and the linker `link.exe`. The goal is
source that compiles, with the same compiler, to the original machine code.

It is the 2005 sibling of [MSVC-2012-Decomp](https://github.com/NoahBPeterson/MSVC-2012-Decomp) (VS2012's c2.dll),
and both feed [c2scope](https://github.com/NoahBPeterson/c2scope), the tools that trace and force c2's decisions.
What these compilers decide, and why, is what makes game decompilation (Spore, Mount & Blade, Fallout 3 and 4)
cheaper.

**No Microsoft binaries are here.** You need your own copy of the VS2005 SP1 toolchain to build and compare.

## Layout

| path | what |
|---|---|
| `cl/` | `cl.exe`: 230 of 248 functions byte-exact (31.1 of 42.2 KB); shared types in `cl/cl.h` (`/O1 /MD /Gy /TP /Zc:wchar_t-`) |
| `c1/` | `c1.dll` (the C front end): modules in progress, notes in `docs/c1.md` |
| `c2/` | `c2.dll`: C, `/O2 /Gr` with `/GL` + `/LTCG` (most functions have custom conventions, so only an /LTCG build is comparable); per module `*.nonmatching.txt` lists what differs |
| `link/` | `link.exe`: notes in `docs/link.md` |
| `docs/` | how each binary was approached |

## Building and checking

The tools live in c2scope. Check this repository out as `src/` inside a c2scope checkout; the tools look for it
there.

```sh
uv run tools/chk.py cl src/cl/util.cpp [--show]                           # an object compile against the original, by name
uv run tools/ltcg.py c2 src/c2/*.c --internal @TupFindBlock@4 [--show]   # /GL + /LTCG build against the original c2.dll
uv run tools/c2judge.py --tier A --jobs 3 --out J.tsv                    # c2 functions that differ: equivalent, or the first differing effect
uv run tools/c2force.py src/c2/M.c --func @F@4 --ltcg -- /MD /Gy /Gr /TC # force c2's choices for a near miss
```

`chk.py` scores every function in the object against the original's function with the same decorated name (the
public PDBs name every external function) and masks relocations on both sides. A c2 function counts when it
matches, matches with forced choices, or is proven equivalent.

## License

GPLv2, like MSVC-2012-Decomp.
