# sehgenw.obj (c2.dll) first draft

Source: `F:\SP\vctools\compiler\utc\src\p2\wvm\sehgenw.c`. 39 functions, 17058 bytes, all written in `src/c2/sehgenw.c`, all compiling.
10 MATCH. Build: `python3 tools/ltcg.py c2.dll src/c2/sehgenw.c src/c2/bitvect.c --all-internal`

| function | VA | orig bytes | status |
|---|---|---|---|
| @WvmPostProcessSEH@4 | 10c89880 | 1659 | diff |
| @WvmEHTransformCatch@16 | 10c89f00 | 674 | diff |
| @ComEHTryCatchFinallyTransform@4 | 10c8a1b0 | 639 | diff |
| @WvmEHMakeVar@16 | 10c8a430 | 138 | diff |
| @WvmEhMakeComCall@16 | 10c8a4c0 | 252 | diff |
| @WvmEhMakeCrtCall@16 | 10c8a5c0 | 132 | diff |
| @WvmEHTransformUnmanagedHandler@12 | 10c8a650 | 4754 | diff |
| @TCFinTry@0 | 10c8b8f0 | 21 | MATCH |
| @TCFinCatch@0 | 10c8b910 | 21 | MATCH |
| @TCFgetCatch@0 | 10c8b930 | 34 | MATCH |
| @TCFinFinally@0 | 10c8b960 | 21 | MATCH |
| @TCFpushTry@4 | 10c8b980 | 63 | diff |
| @TCFpushCatch@4 | 10c8b9c0 | 63 | diff |
| @TCFpushFinally@4 | 10c8ba00 | 63 | diff |
| @TCFpushSEH@4 | 10c8ba40 | 63 | diff |
| @TCFenclosingSEHTry@0 | 10c8ba80 | 44 | MATCH |
| @TCFenclosingSEHTryOrHandler@0 | 10c8bab0 | 34 | MATCH |
| @ComEhPostprocess@4 | 10c8bae0 | 1223 | diff |
| @ComEHState@0 | 10c8bfb0 | 19 | MATCH |
| @ComEHStatePush@0 | 10c8bfd0 | 76 | diff |
| @ComEhRecalcStates@4 | 10c8c020 | 1168 | diff |
| @ExceptPrevInstrOrLab@4 | 10c8c4b0 | 40 | MATCH |
| @ExceptInsertScopeExit@16 | 10c8c4e0 | 981 | diff |
| @ExceptMakeScopeExit@12 | 10c8c8c0 | 111 | diff |
| @WvmEHLoInit@0 | 10c8c930 | 109 | MATCH |
| @WvmEhReachable@8 | 10c8c9a0 | 58 | diff |
| @WvmEhMakeFault@8) | 10c8c9e0 | 117 | diff |
| @WvmEhMakeTryForFault@4) | 10c8ca60 | 85 | diff |
| @WvmEhSetDtorFlag@16 | 10c8cac0 | 129 | diff |
| @WvmEhCloseState@8 | 10c8cb50 | 282 | diff |
| @WvmEhStateChange@12 | 10c8cc70 | 481 | diff |
| @WvmEhStatesToTryFaults@4 | 10c8ce60 | 1081 | diff |
| @WvmEhMoveCodeOut@12 | 10c8d2a0 | 77 | diff |
| @WvmEhRealignClauses@4 | 10c8d2f0 | 295 | diff |
| @WvmSplitTryFault@12 | 10c8d420 | 400 | diff |
| @WvmEhgSetUnknownEhState@4 | 10c8d5b0 | 48 | MATCH |
| @WvmEhgPropagateEhState@4 | 10c8d5e0 | 416 | diff |
| @WvmEhgPropagateEhStateTup@8 | 10c8d780 | 84 | diff |
| @WvmEhCreateRetStubs@12 | 10c8d7e0 | 1103 | diff |

## Notes / blockers
- Weak spots (inferred, marked `[I]` in the source): WvmEHTransformUnmanagedHandler (call argument sequences), WvmEhCreateRetStubs (non-void branch), WvmEhgPropagateEhState seed call, WvmEhMoveCodeOut / WvmEhRealignClauses register arguments, WvmSplitTryFault.
- `+0x24` of an instruction is an int EH state before WvmEhStatesToTryFaults and a try-tuple pointer after it.
- lowerw.c declares WvmEhCreateRetStubs(FUNC*, TCF*) and GetCorMethodSym differently from this file; reconcile when merging.
- Local declarations (EHINFO/EHTRY/EHCATCH/SEHINFO/TCF, globals) are in the top block, to merge into the shared headers.
