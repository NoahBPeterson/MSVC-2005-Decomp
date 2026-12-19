# sigmgr.obj: status

`src/c1/sigmgr.cpp` holds all 19 functions of c1.dll's sigmgr.obj (0x10a53980 to 0x10a53f09, 1,322 bytes): source
signatures for minimal rebuild. `FESigMgr::open` makes a SigMgr (signing on) or a SigMgrStub; the front end notifies
it as files open/close and the scanner moves, and the PDB side (IPMSigMgr) asks for region signatures (nextRgn reads
ahead in the file and seeks back). Classes in `src/c1/c1.h` (sigmgr.obj block). Stand-ins: `probe_sigmgr.cpp`
(open's caller, pSigMgr/pIPMSigMgr), `probe_error.cpp` (fatal_io_CRT, inlined into nextRgn), `probe_p0chrmap.cpp`
(global operator new/delete).

**19 of 19 written and compiling; 18 of 23 rows MATCH** (ICF folds SigMgrStub's empty methods into
SBRDisabled::Abort at 0x10a22390 and both close() into one).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/sigmgr.cpp src/c1/probe_sigmgr.cpp src/c1/probe_error.cpp \
    src/c1/probe_p0chrmap.cpp src/c1/nheapall.cpp --all-internal --flags "/O2 /MD /Gy /Gr /TP"
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a53980 | 37 | MATCH | SigMgr::reset |
| 10a539b0 | 12 | MATCH | SigMgr::resetCurrentSource |
| 10a539c0 | 138 | diff (1 insn) | FESigMgr::open (ppFE/ppIPM folded to &pSigMgr/&pIPMSigMgr) |
| 10a53a50 | 5 | MATCH | SigMgrStub::noteOpenFile = noteCloseFile |
| 10a53a60 | 5 | MATCH | SigMgrStub::preceedingRgn |
| 10a53a70 | 5 | MATCH | SigMgrStub::nextRgn |
| 10a53a80 | 3 | MATCH | SigMgrStub::sigNonSource |
| 10a53a90 | 172 | diff | SigMgr::noteOpenFile |
| 10a53b40 | 83 | MATCH | SigMgr::noteCloseFile |
| 10a53ba0 | 39 | MATCH | SigMgr::freshBuf |
| 10a53bd0 | 61 | diff (store order) | SigMgr::sigToCurChar |
| 10a53c10 | 13 | MATCH | SigMgr::close = SigMgrStub::close (= EnumMap<...>::release) |
| 10a53c20 | 56 | diff (1 register) | SigMgr::preceedingRgn |
| 10a53c60 | 620 | diff (270 aligned) | SigMgr::nextRgn |
| 10a53ed0 | 33 | MATCH | SigMgr::sigNonSource |
| 10a53f00 | 9 | MATCH | SigMgr::adjustForCurrentChar |
| 10a22390 | 1 | MATCH | SigMgrStub::sigToCurChar/freshBuf/adjustForCurrentChar/resetCurrentSource/reset (inline, ICF) |

## Notes

- IPMSigMgr overrides get `this` = the IPMSigMgr subobject (+4): reset's `m_sig` is `[ecx+4]`. That is MSVC's
  normal multiple-inheritance convention; write the C++ normally.
- FESigMgr is `__declspec(novtable)` (no `??_7FESigMgr` in c1.dll; the ctor stores only IPMSigMgr's vtable).
- open: the original keeps -1 in edx before storing it (`or edx,-1; mov [eax+8],edx`); ours stores the immediate.
- noteCloseFile decrements `level` even when it is 0 (the original's `je` goes to the decrement).
- nextRgn: the file tell/seek (curFileNo == -5: in-memory file) are written as forceinline helpers here; in the
  original they may be p0io inlines. `0x155 + 2*(level != 0)` is the message number passed to fatal_io_CRT.
