# linenum.obj

linenum.obj (4 functions): source-path map file and FeedLinenums. FeedLinenums' COM slot names are guesses and its control flow only approximates the original (first draft); the static at 0x49ef80 is an EH funclet with no source.

Build/check command:

```
python3 tools/ltcg.py link.exe src/link/linenum.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal
```

All functions are written and compile; local classes/globals/prototypes are in the "local declarations" block at the top of the .cpp, to be merged into the shared headers. Diffs come mostly from LTCG custom register conventions, EH state numbering and scheduling; no byte-matching effort was spent.

| VA | bytes | status | aligned diff | function |
|---|---|---|---|---|
| 0x004630c0 | 843 | diff | 523 | `?LoadSourceMapFile@@YGXPBG@Z` |
| 0x00463410 | 34 | diff | 2 | `?LoadSourceMap@@YGXPAVIMAGE@@@Z` |
| 0x00463440 | 145 | MATCH | 0 | `?SzMapSourceFilename@@YGPBGPBGPAGI@Z` |
| 0x004634e0 | 5712 | diff | 7192 | `?FeedLinenums@@YGXPAVIMAGE@@KPAU_IMAGE_LINENUMBER@@KPAUCON@@KK@Z` |

Rows listed are those the checker bound inside this module's address range; statics/EH funclets not listed are unbound.
