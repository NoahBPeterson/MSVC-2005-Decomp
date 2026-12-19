# nbrowser.obj: status

nbrowser.obj (0x10a21a50 to 0x10a230e0): the source browser (.sbr) writer. SBR is the event sink (SBREnabled queues LazyQueueEntry events and writes the stream; SBRDisabled only marks symbols); the module also holds the empty-function aliases at 0x10a22390 / 0x10a223a0 of other stub classes.

All 80 rows of the obj are written in `src/c1/nbrowser.cpp` (every function in address order, with `// @ 0x<va>` markers); new classes, globals and prototypes are in its "local declarations" block, to merge into the shared headers.

**37 of 80 rows MATCH** (first draft: written faithfully from the Ghidra C and the disassembly, untuned).

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/nbrowser.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1nbrowser
```

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a21a50 | 34 | diff | ?cwrite@@YIXD@Z |
| 10a21a80 | 129 | diff | ?WriteSbrkey@LazyQueueEntry@@QAEXXZ |
| 10a21b10 | 539 | diff | (no symbol) |
| 10a21d30 | 343 | diff | (no symbol) |
| 10a21e90 | 80 | diff | ?build_macrodef@@YIXPAULazyQueueEntry@@PAUs_defn@@@Z |
| 10a21ee0 | 89 | diff | ?SaveFileName@@YIXPAULazyQueueEntry@@@Z |
| 10a21f40 | 75 | diff | (no symbol) |
| 10a21f90 | 354 | diff | ?build_symdef@@YIXPAULazyQueueEntry@@PAVSymbol_t@@@Z |
| 10a22100 | 47 | diff | ?build_macroref@@YIXPAULazyQueueEntry@@PAUs_defn@@@Z |
| 10a22130 | 99 | diff | ?build_symref@@YIXPAULazyQueueEntry@@PAVSymbol_t@@@Z |
| 10a221a0 | 378 | diff | ?BuildEntry@@YIXPAULazyQueueEntry@@PAVSymbol_t@@@Z |
| 10a22320 | 108 | diff | ?LazyEnqueue@@YIXEPAVSymbol_t@@@Z |
| 10a22390 | 1 | MATCH | ?Abort@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?AddToWorkList@WorkListUnknownFunction@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Blkbeg@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Blkend@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?DoTheWork@WorkListUnknownFunction@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Error@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Finish@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Flush@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Flush@SBREnabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Macroend@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Modend@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?Module@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?PCHMark@SBRDisabled@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?UpdateForPchUse@MDWorkListItem@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?adjustForCurrentChar@SigMgrStub@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?forceParseAll@StubIPM@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?freshBuf@SigMgrStub@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?interrupt@SBRDisabled@@EAEXXZ |
| 10a22390 | 1 | MATCH | ?reset@SigMgrStub@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?resetCurrentSource@SigMgrStub@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?sigToCurChar@SigMgrStub@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?startRgn@SBRDisabled@@EAEXXZ |
| 10a22390 | 1 | MATCH | ?unused@IPM@@UAEXXZ |
| 10a22390 | 1 | MATCH | ?unused@StubIPM@@UAEXXZ |
| 10a223a0 | 3 | MATCH | ?ApplyToSymbol@CCustomAttributeInfo@@UAEXPAVSymbol_t@@@Z |
| 10a223a0 | 3 | MATCH | ?DeAlloc@FeBufferAllocator@@UAEXPAE@Z |
| 10a223a0 | 3 | MATCH | ?EndOfFile@SBRDisabled@@UAEXH@Z |
| 10a223a0 | 3 | MATCH | ?Macroref@SBRDisabled@@UAEXPAUs_defn@@@Z |
| 10a223a0 | 3 | MATCH | ?Owner@SBRDisabled@@UAEXPAVSymbol_t@@@Z |
| 10a223a0 | 3 | MATCH | ?PCHName@SBRDisabled@@UAEXPAD@Z |
| 10a223a0 | 3 | MATCH | ?Symref@SBRDisabled@@UAEXPAVSymbol_t@@@Z |
| 10a223a0 | 3 | MATCH | ?noteSbrFileSize@StubIPM@@UAEXJ@Z |
| 10a223b0 | 11 | MATCH | ?OpenFull@SBRDisabled@@UAEXXZ |
| 10a223c0 | 13 | MATCH | ?OpenIcc@SBRDisabled@@UAE_NXZ |
| 10a223d0 | 43 | diff | ?Disable@SBR@@SIPAV1@XZ |
| 10a22400 | 111 | diff | ?Open@SBR@@SIPAV1@PAD@Z |
| 10a22470 | 190 | diff | ?Finish@SBREnabled@@UAEXXZ |
| 10a22530 | 91 | diff | ?Interrupt@SBR@@SIXXZ |
| 10a22590 | 154 | diff | ?interrupt@SBREnabled@@EAEXXZ |
| 10a22630 | 280 | diff | ?OpenFull@SBREnabled@@UAEXXZ |
| 10a22750 | 521 | diff | ?OpenIcc@SBREnabled@@UAE_NXZ |
| 10a22960 | 160 | diff | ?StartRgn@SBR@@QAEX_N@Z |
| 10a22a00 | 90 | diff | ?startRgn@SBREnabled@@EAEXXZ |
| 10a22a60 | 111 | diff | ?EndRgn@SBREnabled@@UAEXXZ |
| 10a22ad0 | 105 | diff | ?EndRgn@SBRDisabled@@UAEXXZ |
| 10a22b40 | 37 | diff | ?Blkend@SBREnabled@@UAEXXZ |
| 10a22b70 | 17 | diff | ?Blkbeg@SBREnabled@@UAEXXZ |
| 10a22b90 | 24 | diff | ?Abort@SBREnabled@@UAEXXZ |
| 10a22bb0 | 19 | diff | ?Error@SBREnabled@@UAEXXZ |
| 10a22bd0 | 10 | diff | ?Modend@SBREnabled@@UAEXXZ |
| 10a22be0 | 26 | diff | ?EndOfFile@SBREnabled@@UAEXH@Z |
| 10a22c00 | 10 | diff | ?Module@SBREnabled@@UAEXXZ |
| 10a22c10 | 42 | diff | ?Symref@SBREnabled@@UAEXPAVSymbol_t@@@Z |
| 10a22c40 | 7 | diff | ?Symdef@SBREnabled@@UAEXPAVSymbol_t@@@Z |
| 10a22c50 | 26 | MATCH | ?Symdef@SBRDisabled@@UAEXPAVSymbol_t@@@Z |
| 10a22c70 | 41 | diff | ?Macroref@SBREnabled@@UAEXPAUs_defn@@@Z |
| 10a22ca0 | 32 | diff | ?Macrodef@SBREnabled@@UAEXPAUs_defn@@@Z |
| 10a22cc0 | 25 | MATCH | ?Macrodef@SBRDisabled@@UAEXPAUs_defn@@@Z |
| 10a22ce0 | 10 | diff | ?Macroend@SBREnabled@@UAEXXZ |
| 10a22cf0 | 7 | diff | ?Owner@SBREnabled@@UAEXPAVSymbol_t@@@Z |
| 10a22d00 | 154 | diff | ?PCHName@SBREnabled@@UAEXPAD@Z |
| 10a22da0 | 89 | diff | ?PCHMark@SBREnabled@@UAEXXZ |
| 10a22e00 | 361 | diff | ?writeSbrPatchTable@SBREnabled@@AAEXXZ |
| 10a22f70 | 36 | diff | ?keyRef@SBREnabled@@UAEKPAVSymbol_t@@@Z |
| 10a22fa0 | 91 | diff | ?keyAssign@SBREnabled@@UAE?AUSbrKey@@U2@@Z |
| 10a23000 | 15 | MATCH | ?keyRef@SBRDisabled@@UAEKPAVSymbol_t@@@Z |
| 10a23010 | 10 | diff | ?keyAssign@SBRDisabled@@UAE?AUSbrKey@@U2@@Z |
| 10a23020 | 191 | diff | ?adjustPchLine@SBR@@QAEXXZ |

## Notes

- Three rows have no PDB symbol and are written as statics: 0x10a21b10 (WriteEntry, writes one entry), 0x10a21d30 (EmitEntry, delta-codes the line then writes) and 0x10a21f40 (FillSymKey).
- The 22 aliases of the empty function at 0x10a22390 and the 8 `ret 4` aliases at 0x10a223a0 are each written with their own marker; SigMgrStub's five are inline in c1.h and only noted in a comment.
- IncrParseMgr (pIPM) is called through raw vtable slots (0xac, 0xb0, 0xb4, 0xb8, 0xbc, 0xc0, 0xc4, 0xc8, 0xcc): the class is not drafted. pSbr's slots are the SBR virtuals (vtable orders read from 0x10a7e534 and 0x10a7e59c).
- Tables g_symSkip (0x10a7a86c), g_symEntryKind (0x10a7a850) and g_entryDispatch (0x10a22300) are extern; BuildEntry's op-code switches (cases 3/0x19, 0x13) come from the Ghidra C and are unverified.
