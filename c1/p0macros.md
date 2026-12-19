# p0macros.obj: status

`src/c1/p0macros.cpp` holds all 47 rows of c1.dll's p0macros.obj (0x10a0b180 to 0x10a0e7f7): `#define` / `#undef` parsing,
macro expansion (can_expand, get_actuals, tl_getid and the move_to_* helpers), end-of-source handling (handle_eos,
HandleFileEOS, iTrigraphEOS) and a few helpers that live in this obj (WarningTable_t::PopState, Buffer / TextBuffer,
FeBufferAllocator::Alloc, SAClass<s_defn,1>::operator new). First draft from Ghidra's C and the disassembly.

**47 of 47 written and compiling (all bound); 2 MATCH** (move_to_exp, move_to_exp_paste).

Declarations are in the `/* local declarations */` block at the top of the .cpp (c1.h untouched): s_defn / s_defn_body,
s_expstr (the real 0x18-byte macro-level record; c1.h's is too small), TokenStreamStack with positions, WarningTable_t,
Buffer / TextBuffer / BufferAllocator, CScratchBuffer, SBR / IncrParseMgr virtual slots. The file renames c1.h's
TokenStreamStack, tokenInputStack, s_expstr, Macro_expansion and SAClass around the include (as p0gettok.cpp does).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/p0macros.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a0e040 | 102 | 24 diff aligned 42 (ours 96 bytes, 30 vs 26 insns) | ??2?$SAClass@Us_defn@@$00@@SIPAXI@Z |
| 10a0b180 | 135 | 66 diff aligned 77 (ours 149 bytes, 37 vs 41 insns) | ?ReleaseMacroBuffers@@YIXXZ |
| 10a0b210 | 280 | 175 diff aligned 89 (ours 282 bytes, 83 vs 83 insns) | ?undefine@@YIXXZ |
| 10a0b330 | 408 | 236 diff aligned 323 (ours 452 bytes, 111 vs 119 insns) | ?define@@YIX_N@Z |
| 10a0b4d0 | 778 | 409 diff aligned 538 (ours 786 bytes, 224 vs 220 insns) | ?get_formals@@YIXXZ |
| 10a0b7e0 | 573 | 378 diff aligned 276 (ours 573 bytes, 181 vs 186 insns) | ?InstallDefine@@YIXPAEHH_N@Z |
| 10a0ba20 | 169 | 168 diff aligned 55 (ours 173 bytes, 70 vs 75 insns) | ?redefn@@YI_NPAE0H@Z |
| 10a0bad0 | 1867 | 1333 diff aligned 1689 (ours 1975 bytes, 553 vs 569 insns) | ?get_definition@@YIHXZ |
| 10a0c220 | 100 | 7 diff aligned 6 (ours 100 bytes, 42 vs 42 insns) | ?is_macro_arg@@YIHPAE@Z |
| 10a0c290 | 203 | 129 diff aligned 108 (ours 223 bytes, 69 vs 79 insns) | ?gather_chars@@YIPAEPAEE@Z |
| 10a0c360 | 2090 | 1722 diff aligned 2230 (ours 2838 bytes, 584 vs 783 insns) | ?can_expand@@YIPBVToken@@PAUs_defn@@@Z |
| 10a0cb90 | 1782 | 1072 diff aligned 1863 (ours 1834 bytes, 523 vs 524 insns) | ?get_actuals@@YIXPAUs_defn@@H@Z |
| 10a0d290 | 125 | 7 diff aligned 7 (ours 125 bytes, 32 vs 31 insns) | ?rescan_expansion@@YI_NXZ |
| 10a0d310 | 60 | 13 diff aligned 18 (ours 60 bytes, 23 vs 23 insns) | ?move_to_actual@@YIXPAE0@Z |
| 10a0d350 | 323 | 182 diff aligned 245 (ours 335 bytes, 111 vs 125 insns) | ?move_to_exp_esc@@YIXEPAE@Z |
| 10a0d4a0 | 37 | MATCH | ?move_to_exp@@YIXPAE@Z |
| 10a0d4d0 | 98 | MATCH | ?move_to_exp_paste@@YIXPAE@Z |
| 10a0d540 | 128 | 84 diff aligned 107 (ours 128 bytes, 47 vs 51 insns) | ?move_LINE_to_exp@@YIXAAPAE_N@Z |
| 10a0d5c0 | 97 | 5 diff aligned 8 (ours 97 bytes, 38 vs 38 insns) | ?fixup_line_expansion@@YIXXZ |
| 10a0d630 | 125 | 44 diff aligned 119 (ours 112 bytes, 30 vs 36 insns) | ?push_macro@@YIXPAUs_defn@@@Z |
| 10a0d6b0 | 81 | 44 diff aligned 42 (ours 80 bytes, 24 vs 23 insns) | ?expand_definition@@YIXXZ |
| 10a0d710 | 70 | 30 diff aligned 46 (ours 70 bytes, 20 vs 22 insns) | ?expand_macro@@YIXXZ |
| 10a0d760 | 865 | 586 diff aligned 738 (ours 832 bytes, 292 vs 286 insns) | ?tl_getid@@YI_NE@Z |
| 10a0dad0 | 67 | 37 diff aligned 54 (ours 67 bytes, 23 vs 21 insns) | ?do_strformal@@YIPAEXZ |
| 10a0db20 | 290 | 200 diff aligned 235 (ours 349 bytes, 81 vs 96 insns) | ?can_get_non_white@@YI_NPAH@Z |
| 10a0dc50 | 22 | 17 diff aligned 14 (ours 26 bytes, 7 vs 9 insns) | ?fatal_in_macro@@YIXW4FatalNumber@@@Z |
| 10a0dc70 | 165 | 111 diff aligned 157 (ours 171 bytes, 48 vs 46 insns) | ?HandleFileEOS@@YIHXZ |
| 10a0dd20 | 451 | 202 diff aligned 367 (ours 432 bytes, 155 vs 146 insns) | ?iTrigraphEOS@@YIHXZ |
| 10a0def0 | 329 | 191 diff aligned 160 (ours 304 bytes, 108 vs 97 insns) | ?handle_eos@@YIHXZ |
| 10a0e0d0 | 233 | 182 diff aligned 178 (ours 224 bytes, 83 vs 86 insns) | ?PopState@WarningTable_t@@QAEXXZ |
| 10a0e1c0 | 46 | 6 diff aligned 30 (ours 47 bytes, 13 vs 16 insns) | ?decrCurrentLineNumber@TokenStreamStack@@QAEXXZ |
| 10a0e1f0 | 58 | 15 diff aligned 14 (ours 59 bytes, 17 vs 17 insns) | ?skip_cwhite@@YIEXZ |
| 10a0e230 | 42 | 45 diff aligned 41 (ours 51 bytes, 15 vs 22 insns) | ?Terminate@TextBuffer@@QAEXXZ |
| 10a0e260 | 101 | 101 diff aligned 67 (ours 64 bytes, 46 vs 29 insns) | ?Append@Buffer@@QAEHPAEJPAPAE@Z |
| 10a0e2d0 | 40 | 40 diff aligned 41 (ours 32 bytes, 18 vs 19 insns) | ?Reserve@Buffer@@QAEHJPAPAE@Z |
| 10a0e300 | 211 | 214 diff aligned 104 (ours 220 bytes, 95 vs 96 insns) | ?grow@Buffer@@IAEHJ@Z |
| 10a0e3e0 | 15 | 16 diff aligned 12 (ours 19 bytes, 5 vs 6 insns) | ?Format@TextBuffer@@QAAXPBDZZ |
| 10a0e3f0 | 645 | 536 diff aligned 689 (ours 701 bytes, 270 vs 280 insns) | ?vFormat@TextBuffer@@QAEXPBDPAD@Z |
| 10a0e6a0 | 46 | 87 diff aligned 64 (ours 89 bytes, 20 vs 38 insns) | ?Append@TextBuffer@@QAEXPBD@Z |
| 10a0e6d0 | 38 | 37 diff aligned 4 (ours 42 bytes, 12 vs 15 insns) | ??1Buffer@@QAE@XZ |
| 10a0e6d0 | 38 | 37 diff aligned 4 (ours 42 bytes, 12 vs 15 insns) | ??1TextBuffer@@QAE@XZ |
| 10a0e700 | 147 | 123 diff aligned 101 (ours 112 bytes, 54 vs 48 insns) | ??0TextBuffer@@QAE@W4lifetime_e@@J@Z |
| 10a0e7a0 | 39 | 39 diff aligned 9 (ours 41 bytes, 12 vs 13 insns) | ??0Buffer@@QAE@P6IXPAX00@Z0PAVBufferAllocator@@@Z |
| 10a0e7d0 | 38 | 14 diff aligned 28 (ours 38 bytes, 9 vs 9 insns) | ?Alloc@FeBufferAllocator@@UAEPAEJ@Z |
| 10a0e7d0 | 38 | 14 diff aligned 28 (ours 38 bytes, 9 vs 9 insns) | ?AllocZeroed@FeBufferAllocator@@UAEPAEJ@Z |

## Notes

- The original keeps the macro-level records at Macro_expansion[depth] (0x18 bytes: saved Current_char, actuals base, start
  of the expansion text, defn, #actuals, next formal, active flag); entry 0 is unused. c1.h's s_expstr models only entry 0.
- Built-in macros are s_defn bodies with nFormals < -3: -4 __LINE__, -5 __FILE__, -6 __DATE__, -7 __TIME__, -8 "1",
  -9 __TIMESTAMP__, -14..-16 and -18/-19 keyword-like (tokens 0x89 / 0x8a), -21 __COUNTER__.
- can_expand is 200 instructions longer than the original: the original shares the tail of the built-in cases; the
  scan loop's switch is also compiled differently. get_actuals / get_definition differ mainly in block order.
- Unknown in the draft: the third argument PchDirx gets (it is passed as garbage), do_defined's real argument (the
  original passes Exp_ptr in ecx), the pragma-fix-up identifiers (Id_pragma*) in tl_getid, and the exact shape of the
  DiagnosticState_t calls (an anonymous-namespace class; BeginDiagnostic / EndDiagnostic are declared static).
- Buffer::Append does not inline grow the way the original does; TextBuffer::Append should call Buffer::Append with the
  tail-merged convention (ours inlines the strlen loop differently). Dead params of Buffer::Buffer (onMove, ctx) are dropped
  by LTCG as the original shows (callers pass 0).
- `sprintf<64>` (0x10a0e0b0) and `sprintf<32>` (0x10a0e680) are written as one template (`template<size_t N> sprintf`) but
  the scorer prints no row for them (instances not bound to the PDB names): status not compared.
