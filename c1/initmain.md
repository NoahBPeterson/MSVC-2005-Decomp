# initmain.obj: status

`src/c1/initmain.cpp` holds all 9 functions of c1.dll's initmain.obj. Front-end start-up: warning table and its special warnings, command-line warnings, /clr version, init_main1 (response files, MSC_CMD_FLAGS, option post-processing).

**9 of 9 written and compiling; 1 MATCH** (first draft). New declarations are in the file's "local declarations"
block (to merge into c1.h).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/initmain.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1initmain
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a2aee0 | 64 | diff | void __fastcall InitSpecialWarnings(struct sWarn const *const) |
| 10a2af20 | 101 | diff | void __fastcall InitSpecialWarnings(void) |
| 10a2af90 | 227 | diff | void __fastcall InitCmdLineWarning(struct cmdtab *, char *) |
| 10a2b080 | 58 | diff | void __fastcall ApplyCmdLineWarningFlags(void) |
| 10a2b0c0 | 59 | MATCH | void __fastcall SetCLRVersion(struct cmdtab *, char *) |
| 10a2b100 | 33 | diff | char * __fastcall SzCanonFullPath(char *, char const *, unsigned int) |
| 10a2b130 | 2352 | diff | void __fastcall init_main1(int, char **) |
| 10a2ba60 | 80 | diff | struct s_list<void *> * __fastcall ListNewSize<void *>(int, enum lifetime_e) |
| 10a2bab0 | 91 | diff | public: __thiscall WarningTable_t::WarningTable_t(void) |

## Notes

- init_main1: crack_cmd's option table argument (0x10a7a158) is folded to a constant in the original; ours passes it.
- `Unknown` (0x10a8a4e4, ?Unknown@@3PADA) is spelled g_szUnknown here: winioctl.h has an enumerator of that name.
- The special-warning tables (specWarnings, zaErrors) were read out of the image.
