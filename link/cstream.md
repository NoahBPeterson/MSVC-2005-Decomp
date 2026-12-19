# cstream.obj (src/link/cstream.cpp)

First-draft C++ of every function of this module: 39 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 38 compile and bind, **34 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cstream.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x4313d0 | `?QueryInterface@CStream@@UAGJABU_GUID@@PAPAX@Z` | diff |
| 0x431520 | `?AddRef@CStream@@UAGKXZ` | MATCH |
| 0x431530 | `?Release@CStream@@UAGKXZ` | diff |
| 0x431550 | `??_GCStream@@QAEPAXI@Z` | not bound |
| 0x4315a0 | `?Read@CStream@@UAGJPAXKPAK@Z` | MATCH |
| 0x4315b0 | `?Write@CStream@@UAGJPBXKPAK@Z` | diff |
| 0x431600 | `?Seek@CStream@@UAGJT_LARGE_INTEGER@@KPAT_ULARGE_INTEGER@@@Z` | diff |
| 0x431660 | `?Revert@CStream@@UAGJXZ` | MATCH |
| 0x431670 | `?CopyTo@CStream@@UAGJPAUIStream@@T_ULARGE_INTEGER@@PAT3@2@Z` | MATCH |
| 0x431670 | `?LockRegion@CStream@@UAGJT_ULARGE_INTEGER@@0K@Z` | MATCH |
| 0x431670 | `?UnlockRegion@CStream@@UAGJT_ULARGE_INTEGER@@0K@Z` | MATCH |
| 0x431680 | `?AryDim@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAKK@Z` | MATCH |
| 0x431680 | `?AryDim@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAKK@Z` | MATCH |
| 0x431680 | `?SetSize@CStream@@UAGJT_ULARGE_INTEGER@@@Z` | MATCH |
| 0x431680 | `?Stat@CStream@@UAGJPAUtagSTATSTG@@K@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumAuxSymsT@VIMAGE_FILE@@@@UAGJPAPAUIEnumAuxSym@@@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumAuxSym@@@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumPubsT@VIMAGE_FILE@@@@UAGJPAPAUIEnumPublics@@@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumPubsT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumPublics@@@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumSymROT@VIMAGE_FILE@@@@UAGJPAPAUIEnumCOFFSymRO@@@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumSymROT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumCOFFSymRO@@@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumSymRWT@VIMAGE_FILE@@@@UAGJPAPAUIEnumCOFFSymRW@@@Z` | MATCH |
| 0x431690 | `?Clone@?$CEnumSymRWT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumCOFFSymRW@@@Z` | MATCH |
| 0x431690 | `?Clone@CCoffEnumSections@@UAGJPAPAUIEnumContrib@@@Z` | MATCH |
| 0x431690 | `?Clone@CStream@@UAGJPAPAUIStream@@@Z` | MATCH |
| 0x431690 | `?Commit@CStream@@UAGJK@Z` | MATCH |
| 0x431690 | `?FcnPLineNo@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?FcnPLineNo@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?FcnPNextFcn@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?FcnPNextFcn@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?MiscLineNo@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?MiscSize@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?MiscSize@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?TimeStamp@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?TimeStamp@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x431690 | `?TkFile@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPA_K@Z` | MATCH |
| 0x431690 | `?TkFile@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPA_K@Z` | MATCH |
| 0x431690 | `?Tocid@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x431690 | `?Tocid@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |

## Notes

39 rows: 6 real CStream methods plus 33 E_NOTIMPL stubs of unrelated classes folded by ICF (templates declared with only the stub slots). CStream has a virtual destructor here so the scalar deleting destructor exists.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
