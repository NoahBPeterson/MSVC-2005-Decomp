# error.obj: status

`src/c1/error.cpp` holds all 48 functions of c1.dll's error.obj (0x10a50370 to 0x10a52e46, 10,696 bytes): the front end's
diagnostics. error/warning/fatal collect a message (text from clui.dll through get_message), `MessageItem_t::GenerateMessage`
expands the %-sequences (including the `%$<letter>` forms: symbols, types, positions, token spellings, system errors,
template keyword lists), the `DiagnosticState_t` queues it and `ReallyOutputDiagnosticString` prints it to the console,
the IDE pipe or a stream. The three classes (DiagnosticState_t, MessageBuffer_t, MessageItem_t) are in the obj's anonymous
namespace; their declarations, and everything else the module needs, are in the "local declarations" block at the top of
the .cpp (to merge into c1.h).

**48 of 48 written and compiling; 5 of 48 rows MATCH** (error, fatal_io_CRT, fatal_io_Win32, MessageBuffer_t::AppendStr,
dequeue_T::insertion_point::insert). First draft: the rest are written faithfully from the Ghidra C and the disassembly but
untuned.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/error.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1error
```

Do not combine with `probe_error.cpp`: it holds stand-ins for fatal_varargs, fatal, format, error and fatal_io_CRT, which
this file now defines. Delete it when this module is merged (or keep it out of full runs).

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a50370 | 123 | diff | ?IsRunningUnderIDE@@YIHPAPAX@Z |
| 10a503f0 | 107 | diff | ??0OutputTarget_t@@QAE@PAU_iobuf@@@Z |
| 10a50460 | 90 | diff | ?GetOutputTarget@@YIABVOutputTarget_t@@PAU_iobuf@@@Z |
| 10a504c0 | 143 | diff | ?preloadMessages@@YIXXZ |
| 10a50550 | 55 | diff | ?__NMSG_TEXT@@YIPADI@Z |
| 10a50590 | 48 | MATCH | ?error@@YAXW4ErrorNumber@@ZZ |
| 10a505c0 | 43 | diff | ?error_with_forced_pos@@YAXVPosition@@W4ErrorNumber@@ZZ |
| 10a505f0 | 203 | diff | ?MakeInjectedContextString@DiagnosticState_t@?A0x125bd505@@AAEPAEPAE@Z |
| 10a506c0 | 206 | diff | ?GenerateInjectedContext@DiagnosticState_t@?A0x125bd505@@QAEXH@Z |
| 10a50790 | 156 | diff | ?errorVA@@YIXVPosition@@W4ErrorNumber@@PAD@Z |
| 10a50830 | 60 | MATCH | ?fatal_io_CRT@@YIHW4FatalNumber@@HPAE@Z |
| 10a50870 | 55 | MATCH | ?fatal_io_Win32@@YIXW4FatalNumber@@HPAE@Z |
| 10a508b0 | 16 | diff | ?fatal@@YAXW4FatalNumber@@@Z |
| 10a508c0 | 57 | diff | ?GaspAndDie@@YIX_N@Z |
| 10a50900 | 28 | diff | ?fatal_varargs@@YAXW4FatalNumber@@ZZ |
| 10a50920 | 145 | diff | ?fatal_varargs_noexit@@YAXW4FatalNumber@@ZZ |
| 10a509c0 | 215 | diff | ?fatalVA@@YIXVPosition@@W4FatalNumber@@PAD@Z |
| 10a50aa0 | 35 | diff | ?warning@@YA_NHW4WarningNumber@@ZZ |
| 10a50ad0 | 28 | diff | ?warning_with_forced_pos@@YA_NVPosition@@HW4WarningNumber@@ZZ |
| 10a50af0 | 491 | diff | ?warningVA@@YI_NVPosition@@HW4WarningNumber@@PAD@Z |
| 10a50ce0 | 348 | diff | ?ReallyOutputDiagnosticString@@YIXPADIPAU_iobuf@@@Z |
| 10a50e40 | 76 | diff | ?message_continuation@@YAXW4MessageNumber@@ZZ |
| 10a50e90 | 32 | diff | ?format@@YAHPADPBDHZZ |
| 10a50eb0 | 224 | diff | ?do_format@@YIHPADPBDH0@Z |
| 10a50f90 | 61 | diff | ?PositionMessageContinuation@?A0x125bd505@@YIXPAVSymbol_t@@G@Z |
| 10a50fd0 | 84 | diff | ?BeginDiagnostic@DiagnosticState_t@?A0x125bd505@@QAEXVPosition@@@Z |
| 10a51030 | 167 | diff | ?EndDiagnostic@DiagnosticState_t@?A0x125bd505@@QAEXXZ |
| 10a510e0 | 158 | diff | ?ImmediateMessage@DiagnosticState_t@?A0x125bd505@@QAEXHHPAPAD@Z |
| 10a51180 | 460 | diff | ?ProcessMessage@DiagnosticState_t@?A0x125bd505@@AAEXPAVMessageBuffer_t@2@PAVMessageItem_t@2@@Z |
| 10a51350 | 393 | diff | ?ProcessImmediateQueue@DiagnosticState_t@?A0x125bd505@@AAEXXZ |
| 10a514e0 | 96 | diff | ?ProcessEndOfDiagnosticQueue@DiagnosticState_t@?A0x125bd505@@AAEXXZ |
| 10a51540 | 56 | diff (not scored: see notes) | ?ProcessContextStack@DiagnosticState_t@?A0x125bd505@@AAEXXZ |
| 10a51580 | 128 | diff | ??0MessageBuffer_t@?A0x125bd505@@QAE@XZ |
| 10a51600 | 77 | diff (not scored: see notes) | ?GetResult@MessageBuffer_t@?A0x125bd505@@QAEPADXZ |
| 10a51650 | 43 | diff | ?AppendChar@MessageBuffer_t@?A0x125bd505@@QAEXD@Z |
| 10a51680 | 55 | diff | ?AppendNChar@MessageBuffer_t@?A0x125bd505@@QAEXDI@Z |
| 10a516c0 | 32 | MATCH | ?AppendStr@MessageBuffer_t@?A0x125bd505@@QAEXPBD@Z |
| 10a516e0 | 147 | diff | ?AppendStrN@MessageBuffer_t@?A0x125bd505@@QAEXPBDI@Z |
| 10a51780 | 79 | diff | ?GrowBuffer@MessageBuffer_t@?A0x125bd505@@AAE_NXZ |
| 10a517d0 | 40 | diff (not scored: see notes) | ?Initialize@MessageItem_t@?A0x125bd505@@QAAXPBDZZ |
| 10a51800 | 66 | diff | ?Initialize@MessageItem_t@?A0x125bd505@@QAAXHHZZ |
| 10a51850 | 308 | diff | ?GetExtendedArgumentKind@MessageItem_t@?A0x125bd505@@AAE?AW4MessageArgumentKind@12@AAPBD@Z |
| 10a51990 | 676 | diff | ?ScanMessage@MessageItem_t@?A0x125bd505@@AAEXPAPAD@Z |
| 10a51c40 | 4172 | diff | ?GenerateMessage@MessageItem_t@?A0x125bd505@@QAEXPAVMessageBuffer_t@2@@Z |
| 10a52c90 | 153 | diff | ?ReportDeprecated@@YIXPAVSymbol_t@@VPosition@@@Z |
| 10a52d30 | 151 | diff | ?get_message@@YIPBGI@Z |
| 10a52dd0 | 87 | MATCH | ?insert@insertion_point@?$dequeue_T@PAVMessageItem_t@?A0x125bd505@@$05@@QAEXPAVMessageItem_t@?A0x125bd505@@@Z |
| 10a52e30 | 23 | diff | ??$sprintf@$05@@YAHAAY05DPBDZZ |

## Notes

- The two `MessageItem_t::Initialize` overloads (0x10a517d0 `(char const*, ...)`, 0x10a51800 `(int, int, ...)`) share an
  identifier, so the marker binder pairs both with 0x10a51800; 0x10a517d0 is not scored.
- `%$` argument kinds (our names) are in `MessageItem_t::MessageArgumentKind`; ScanMessage reads the kinds from the format
  text, then pulls each argument from the caller's va cursor (`char**`, pre-incremented like va_arg). `%$*` takes the
  letter from an argument (stored in `m_star[i]`); `%$p`/`%$q`/`%$^` are prefixes, `q` asks for the "file(line): " prefix.
- GenerateMessage wraps each %-sequence in `__try/__except`; the filter (`GenMsgFilter`, inline in the original) records
  delay-load failures (module/procedure) in four globals at 0x10ab6640 and shows message 0x134 on any exception.
- Numbers: errors keep their own number, fatal n + 1000, warnings n + 4000; message text index = that number.
- fatal_io_Win32's message argument is folded to the constant 0x158 in the original (we use the same constant; the
  parameter stays for the signature).
- Mismatch sources not chased: register allocation in the big functions (GenerateMessage: ours 3,104 bytes vs 4,172, the
  original keeps every `%$` letter inline with its own cases and strncmp chains unrolled), `and esp,-8` frames, ICF
  of the three sprintf<N> instantiations.
- Data names are ours where the PDB has none (g_diagFlags 0x10a8af90, g_fMsgBit 0x10a8bcac, g_deprecatedText 0x10a8ad40,
  g_ppWarnTab 0x10a8ad48, g_bFormatCaret 0x10a8b325, g_dload* 0x10ab6640).
