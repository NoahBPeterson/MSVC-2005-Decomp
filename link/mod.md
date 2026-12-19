# mod.obj (src/link/mod.cpp)

link.exe's MOD (one input module): 19 functions, 0x47f020..0x480df0. All 19 are written in address order and compile
(`/EHsc`); **0 MATCH** (first draft, `ltcg.py` run alone; not scored in a full link).

## Build

    python3 tools/ltcg.py link.exe src/link/mod.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

## Functions

| VA | function | status | notes |
|---|---|---|---|
| 0x47f020 | MOD::AddSecContribs | diff | custom regs, `this` on the stack |
| 0x47f1c0 | MOD::Error | diff (aligned 104) | DisplayMessage(szFile, 0, 1, msg, args) |
| 0x47f230 | MOD::Fatal | diff (aligned 145) | the 1000 case calls ::Fatal(sz, 1000, retaddr) |
| 0x47f2c0 | MOD::PostNote | diff (aligned 199) | |
| 0x47f3d0 | MOD::Warning | diff (aligned 129) | |
| 0x47f440 | MOD::FContainCode | diff (aligned 392) | COM calls by slot; inlined COMRefPtr unwinding differs |
| 0x47f650 | MOD::FGetRawDataForIsec | diff (aligned 34) | |
| 0x47f780 | MOD::FImport | diff (aligned 30) | |
| 0x47f870 | MOD::GetCLRType | diff (aligned 434) | scans for the "@feat.00" absolute symbol |
| 0x47fc10 | MOD::GetCOFFObj | diff (aligned 151) | |
| 0x47fd60 | MOD::Init (private, 4 args) | diff (aligned 18) | |
| 0x47fdd0 | MOD::Pass2InitCommon | diff (aligned 50) | |
| 0x47fe20 | MOD::Init (public, 5 args) | diff (aligned 121) | |
| 0x47ff30 | MOD::EmitDiscardedSymbols | diff (aligned 953) | `this` unused by LTCG; contrib in eax |
| 0x4803e0 | MOD::Pass2 | diff (aligned 2209) | |
| 0x480ac0 | MOD::Pass2Worker | diff (aligned 110) | |
| 0x480ba0 | MOD::ReadImageSecHdrInfo | diff (aligned 245) | |
| 0x480cd0 | MOD::SzComName | diff (aligned 265) | cch always 0x209 (folded) |
| 0x480df0 | LinkerInputFileInfo::GetCLRImageType | diff (aligned 11) | |

## Open

- COM interface slots are named by guess (the vtable offsets are confirmed from the code, comments in mod.cpp).
- The global at 0x4b2b44 (heap of MOD::rgci, `PvAllocVirtHeap(&..., ccon*20)`) has no public symbol: it is a file-local
  `static LHEAPV*` here; the original is a module-level static elsewhere.
- COMRefPtr dtor/operator& are shared out-of-line functions in the original (0x493cb0, 0x424400); here they are inline.
- MOD::EmitDiscardedSymbols: the module blamed on a read error is `pcon->pmod`, or the CIL info's value when nonzero.
