# p0pragma.obj: status

`src/c1/p0pragma.cpp` holds all 53 rows of c1.dll's p0pragma.obj (0x10a0fe20 to 0x10a14c9b, 19,764 bytes): the
`#pragma` / `__pragma` parser. `ParsePragmaDirective` dispatches on the pragma id (p0keys' `is_pragma`) to pack,
conform, data/code/bss/const_seg, segment, section, alloc_text, optimize, runtime_checks, warning, comment, message,
component, push/pop_macro, include_alias, once, managed/unmanaged, float_control, fenv_access, fp_contract,
strict_gs_check, deprecated, hdrstop. Also here: the pragma value stacks (`s_StackOfPragmaItem_t`, the Init*Stack
functions), the warning-state table (`WarningTable_t::PushState/SetWarnLevel`, `PopWarningState`,
`setUserWarningLevel`), PCH name helpers (`SkipToPchUse`, `szDerivePchName`, `PchScanFname`), the pragma
preprocessor-output path (`prep_pragma`) and the pragma token capture (`gather_pragma`, `gather_l_pragma`).

**53 of 53 written and compiling (all bound); 7 of 53 rows MATCH.** First draft: sizes are within a few percent of the
original for most functions (ParsePragmaDirective 6,816 bytes vs 6,968), the diffs are instruction order and
register choice, not logic.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/p0pragma.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1p0pragma
```

No probe: the module's callers are not in the link, so the scorer's generated roots call every function.

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a0fe20 | 102 | diff (ours 150 bytes, 39 vs 49 insns) | ?checkAnyToken@ParsePragma@@CIPBVToken@@W4e_token_t@@@Z |
| 10a0fe90 | 219 | diff (ours 252 bytes, 75 vs 78 insns) | ?checkOnOffToken@ParsePragma@@CIPBVToken@@XZ |
| 10a0ff70 | 374 | diff (ours 368 bytes, 113 vs 106 insns) | ?checkStringToken@ParsePragma@@CIPBVToken@@XZ |
| 10a100f0 | 54 | diff (ours 54 bytes, 25 vs 25 insns) | ?CheckParenedToken@ParsePragma@@SIPBVToken@@W4e_token_t@@@Z |
| 10a10130 | 118 | diff (ours 118 bytes, 46 vs 44 insns) | ?CheckParenedOptionalToken@ParsePragma@@SIPBVToken@@W4e_token_t@@@Z |
| 10a101b0 | 33 | diff (ours 32 bytes, 13 vs 12 insns) | ?CheckEndOfPragma@ParsePragma@@SI_NXZ |
| 10a101e0 | 178 | diff (ours 176 bytes, 52 vs 61 insns) | ?HandleDirective@@YIPBVToken@@PBV1@@Z |
| 10a102a0 | 98 | diff (ours 105 bytes, 35 vs 38 insns) | ?p0name_list@@YIXP6IXPAUId_t@@@Z@Z |
| 10a10310 | 363 | diff (ours 352 bytes, 129 vs 125 insns) | ?setUserWarningLevel@@YIXW4WarningNumber@@W4warn_t@@@Z |
| 10a10480 | 264 | diff (ours 240 bytes, 79 vs 69 insns) | ?PopWarningState@@YIXXZ |
| 10a10590 | 72 | MATCH | ?CheckValidPackSize@@YIHH@Z |
| 10a105e0 | 128 | diff (ours 128 bytes, 50 vs 50 insns) | ?PragmaPop@s_StackOfPragmaItem_t@@QAEXPAUId_t@@PBD@Z |
| 10a10660 | 119 | diff (ours 119 bytes, 54 vs 54 insns) | ?CheckStandardSections@@YIEPAE@Z |
| 10a106e0 | 1888 | diff (ours 1920 bytes, 625 vs 632 insns) | ?ParsePragmaPushPop@@YIXH@Z |
| 10a10e40 | 27 | diff (ours 27 bytes, 7 vs 7 insns) | ?SetBrowserReference@@YIXPAUId_t@@@Z |
| 10a10e60 | 342 | diff (ours 380 bytes, 130 vs 140 insns) | ?ParseComponentBrowser@@YIXXZ |
| 10a10fc0 | 72 | diff (ours 72 bytes, 25 vs 25 insns) | ?ParseComponentMinimalTypeInfo@@YIXXZ |
| 10a10fc0 | 72 | diff (ours 72 bytes, 25 vs 25 insns) | ?ParseComponentMinimalRebuild@@YIXXZ |
| 10a11010 | 51 | diff (ours 51 bytes, 15 vs 15 insns) | ?FlushToEndOfDirectiveToken@@YIXPBVToken@@@Z |
| 10a11050 | 67 | diff (ours 64 bytes, 20 vs 18 insns) | ?DoPragmaOnce@@YIXXZ |
| 10a110a0 | 367 | diff (ours 367 bytes, 131 vs 129 insns) | ?DoPushPopMacro@@YI_NH@Z |
| 10a11210 | 41 | MATCH | ?GetCurrentFPM@@YIHXZ |
| 10a11240 | 104 | MATCH | ?IsFPMValid@@YI_NW4tagFPMFlag@@@Z |
| 10a112b0 | 827 | diff (ours 908 bytes, 262 vs 280 insns) | ?HandlePragmaFloatControl@@YIXXZ |
| 10a115f0 | 434 | diff (ours 432 bytes, 155 vs 150 insns) | ?HandlePragmaManaged@@YIXXZ |
| 10a117b0 | 282 | diff (ours 282 bytes, 95 vs 101 insns) | ?HandlePragmaStrictGSCheck@@YI_NXZ |
| 10a118d0 | 6968 | diff (ours 6816 bytes, 2308 vs 2334 insns) | ?ParsePragmaDirective@@YIPBVToken@@XZ |
| 10a13410 | 71 | diff (ours 71 bytes, 24 vs 24 insns) | ?PragmaPush@s_StackOfPragmaItem_t@@QAEXPAUId_t@@@Z |
| 10a13460 | 188 | diff (ours 191 bytes, 57 vs 65 insns) | ?InitPackSize@@YIXXZ |
| 10a13520 | 172 | diff (ours 172 bytes, 51 vs 62 insns) | ?InitConformStack@@YIXXZ |
| 10a135d0 | 172 | diff (ours 172 bytes, 51 vs 62 insns) | ?InitCLRKeywordStack@@YIXXZ |
| 10a13680 | 178 | diff (ours 176 bytes, 53 vs 64 insns) | ?InitManagedStack@@YIXXZ |
| 10a13740 | 251 | diff (ours 240 bytes, 73 vs 87 insns) | ?InitFPMControlStack@@YIXXZ |
| 10a13840 | 155 | diff (ours 164 bytes, 54 vs 59 insns) | ?InitStrictGSCheckStack@@YIXXZ |
| 10a138e0 | 70 | MATCH | ?GetString@s_StringSubstitution_t@@QAEPAEPAEAA_N@Z |
| 10a13930 | 232 | diff (ours 232 bytes, 80 vs 81 insns) | ?DoIncludeAlias@@YIXXZ |
| 10a13a20 | 851 | diff (ours 832 bytes, 257 vs 252 insns) | ?prep_pragma@@YIPBVToken@@_N@Z |
| 10a13d80 | 317 | diff (ours 304 bytes, 107 vs 97 insns) | ?gather_l_pragma@@YIPBVToken@@XZ |
| 10a13ec0 | 564 | diff (ours 560 bytes, 181 vs 166 insns) | ?gather_pragma@@YIPBVToken@@XZ |
| 10a14100 | 1351 | diff (ours 704 bytes, 354 vs 179 insns) | ?SkipToPchUse@@YIXPAE_N@Z |
| 10a14650 | 296 | diff (ours 296 bytes, 97 vs 100 insns) | ?szDerivePchName@@YIPADPAE@Z |
| 10a14780 | 25 | MATCH | ?PchCreateFname@@YIXPAE@Z |
| 10a147a0 | 269 | diff (ours 343 bytes, 88 vs 106 insns) | ?PchScanFname@@YIXPAPAE@Z |
| 10a14900 | 22 | diff (ours 28 bytes, 7 vs 10 insns) | ??0SaveAndRestoreMultibyteCodePage_t@@QAE@H@Z |
| 10a14920 | 83 | diff (ours 80 bytes, 20 vs 33 insns) | ?Push@LifetimeStack@@QAEXW4lifetime_e@@@Z |
| 10a14980 | 62 | diff (ours 62 bytes, 27 vs 26 insns) | ?UTF8ToANSI@@YIPADPBDW4lifetime_e@@@Z |
| 10a149c0 | 107 | diff (ours 110 bytes, 38 vs 39 insns) | ?WToANSI@@YIPADPBGW4lifetime_e@@@Z |
| 10a14a30 | 8 | MATCH | ?markDeprecated@Id_t@@SIXPAU1@@Z |
| 10a14a40 | 51 | diff (ours 51 bytes, 22 vs 22 insns) | ?Remove@SavedMacroList_t@@QAEXPAVSavedMacro_t@@@Z |
| 10a14a80 | 126 | diff (ours 126 bytes, 40 vs 43 insns) | ?SetOverallStatus@BrowserStatus@@QAEX_N@Z |
| 10a14b00 | 123 | diff (ours 123 bytes, 45 vs 43 insns) | ?PushState@WarningTable_t@@QAEXXZ |
| 10a14b80 | 283 | diff (ours 289 bytes, 97 vs 98 insns) | ?SetWarnLevel@WarningTable_t@@QAEXW4WarningNumber@@W4warn_t@@@Z |
| 10a148b0 | 73 | MATCH | ??$ListRemoveItem@PAX@@YIXPAU?$s_list@PAX@@PAU?$s_listIter@PAX@@@Z |

`ParseComponentMinimalRebuild` and `ParseComponentMinimalTypeInfo` share 0x10a10fc0 (ICF); both are written.

## Notes and open points

- Local declarations: every class and prototype this module needs is in the block at the top of `p0pragma.cpp`
  ("local declarations: to merge into the shared headers"); c1.h was not touched. `TokenStreamStack`'s members
  (getToken, peekToken, newTOS; tokstrm.obj) are not in c1.h's class, so `TSS_getToken`/`TSS_peekToken`/`TSS_newTOS`
  stand in (same functions, `this` in ecx). The token stream stack's top record is at `+4` of the stack object
  (`STK_TOP`), the Position at `+0` (`STK_POS`).
- `ParsePragma` has private statics (`checkAnyToken`, `checkOnOffToken`, `checkStringToken`); the handlers that call
  them are declared friends. `LTCG_ROOTS` is in the class.
- Many globals are unnamed statics of this obj (0x10a8a51c..0x10a8a560: the pack, conform, CLR keyword, managed,
  data/code/bss/const_seg, float_control and strict_gs_check stacks, the free-item list, alloc_text's segment); their
  names (`g_PackStack`, ...) are ours. `g_PackStack` .. `g_StrictGSCheckStack` hold the *address* of a 4-byte head.
- `fatal_varargs(0x49, ..."p0pragma.c", line)`: the internal-error number here is 0x49, not c1.h's `FATAL_ICE` (1);
  `P0_ICE(line)` in the file.
- LTCG custom conventions of the original are recorded in `// regs:` lines (checkAnyToken takes the expected token in
  edi, the stack operations their stack in esi/edi, PchScanFname its out-pointer in ebx). Write the normal prototype;
  the scorer's forwarders pick the registers.
- Ghidra got the pragma-id switch cases and several register arguments wrong; the draft follows the disassembly for
  `ParsePragmaPushPop` (locals: stack, kind 0/1/2 = number/on-off/string, name, segment kind), the `warning` pragma
  (warn_t 0..4 level, 5 once, 13 disable, 14 error; `error` is 1 under /ignore-pragma-warning-error), `section`
  (attribute bits, kind derived from them) and `optimize`/`runtime_checks` (letter tables at 0x10a7cbd0/0x10a7cbf8).
- PopWarningState passes warning number 0x2e7 twice (the fifth check, for 0x2e8's nibble); the asm does too.
- `GetSegment` call in `section`: the asm pushes `[0x10a8a5e0]` and calls `SymbolTableManager_t::GetSegment`; we
  treat 0x10a8a5e0 as the symbol table manager and pass the segment Id. Unverified which operand is `this`.
- `SavedMacroList_t::Remove`: the original's `this` is the list in edx and the item in ecx; written as a normal
  method on the list.
- `gather_pragma` allocates its token with `::operator new((Tokstrings_size[id] + 0xb) & ~3, LIFE_1)` (a
  variable-size token); `SAClass<Token,1>::operator new` in c1.h ignores `cb` for nonzero lifetimes.
- Helpers not in the original (probably inlined there): `ApplyOptimizeLetters`, `DropForcedList` (the two
  forced-include/assembly list loops of `SkipToPchUse`), `IterNext`. The scorer lists them as unbound; ours
  `SkipToPchUse` is therefore about half the original's size until they are expanded in place.
- Known diffs worth a look first: `checkAnyToken` (ours 150 bytes vs 102: the original merges the warn paths),
  `Init*Stack` (the original inlines PragmaPush twice with the free-list test; ours calls it), `Push@LifetimeStack`
  (the folded `life` argument is always 1), `PopWarningState` (register allocation of the saved nibbles).
