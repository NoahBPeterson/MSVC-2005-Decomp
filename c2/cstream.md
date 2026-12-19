# cstream.obj (c2.dll 14.00.50727.762) -> src/c2/cstream.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/cstream.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10cd0300 | diff |   328    51 diff  aligned 71  (ours 328 bytes, 126 vs 126 insns)  _CStream_QueryInterface@12  (bound by marker: original ?QueryInterface@CStream@@UAGJABU_GUID@@PAPAX@Z) |
| 10cd0450 | MATCH |    14  MATCH  _CStream_AddRef@4  (bound by marker: original ?AddRef@CStream@@UAGKXZ) |
| 10cd0460 | diff |    29    12 diff  aligned 6  (ours 30 bytes, 11 vs 11 insns)  _CStream_Release@4  (bound by marker: original ?Release@CStream@@UAGKXZ) |
| 10cd0480 | MATCH |    22  MATCH  _CStream_Read@16  (bound by marker: original ?Read@CStream@@UAGJPAXKPAK@Z) |
| 10cd04a0 | diff |    46    18 diff  aligned 14  (ours 50 bytes, 17 vs 19 insns)  _CStream_Write@16  (bound by marker: original ?Write@CStream@@UAGJPBXKPAK@Z) |
| 10cd04d0 | diff |    71    40 diff  aligned 18  (ours 71 bytes, 22 vs 22 insns)  _CStream_Seek@20  (bound by marker: original ?Seek@CStream@@UAGJT_LARGE_INTEGER@@KPAT_ULARGE_INTEGER@@@Z) |
| 10cd0520 | MATCH |    25  MATCH  _CStream_SetSize@12  (bound by marker: original ?SetSize@CStream@@UAGJT_ULARGE_INTEGER@@@Z) |
| 10cd0540 | MATCH |    25  MATCH  _CStream_CopyTo@24  (bound by marker: original ?CopyTo@CStream@@UAGJPAUIStream@@T_ULARGE_INTEGER@@PAT3@2@Z) |
| 10cd0560 | MATCH |    25  MATCH  _CStream_Commit@8  (bound by marker: original ?Commit@CStream@@UAGJK@Z) |
| 10cd0580 | MATCH |    25  MATCH  _CStream_Revert@4  (bound by marker: original ?Revert@CStream@@UAGJXZ) |
| 10cd05a0 | MATCH |    25  MATCH  _CStream_LockRegion@24  (bound by marker: original ?LockRegion@CStream@@UAGJT_ULARGE_INTEGER@@0K@Z) |
| 10cd05c0 | MATCH |    25  MATCH  _CStream_UnlockRegion@24  (bound by marker: original ?UnlockRegion@CStream@@UAGJT_ULARGE_INTEGER@@0K@Z) |
| 10cd05e0 | MATCH |    25  MATCH  _CStream_Stat@12  (bound by marker: original ?Stat@CStream@@UAGJPAUtagSTATSTG@@K@Z) |
| 10cd0600 | MATCH |    25  MATCH  _CStream_Clone@8  (bound by marker: original ?Clone@CStream@@UAGJPAPAUIStream@@@Z) |

Local declarations at the top of the .c are to be merged into the shared headers.
