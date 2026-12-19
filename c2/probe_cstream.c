// probe_cstream.c: stand-in callers for cstream.obj (docs/c2/decomp.md). Never part of the module.
//
// ltcg.py generates callers only from the original's cross-references. The CStream methods have none (only the
// vtable points at them), so the two callees QueryInterface and Release make were left unresolved with a plain
// convention: IsEqualGUID (0x10b60bb0, imeta.obj: `mov esi,16; mov eax,<iid>` and the 4-dword compare inlined
// into QueryInterface) and C++ operator delete ??3@YAXPAX@Z (0x10cd6cf8, an ILT jmp to msvcr80, called by
// Release). Give each a real caller so LTCG gives it c2's convention.
//
//   python3 tools/ltcg.py c2.dll src/c2/cstream.c src/c2/probe_cstream.c src/c2/bitvect.c --all-internal --tag fl_cstream
#include "c2.h"

int __fastcall IsEqualGUID(const GUID* a, const GUID* b);       // 0x10b60bb0 imeta.obj
void __cdecl msvcrt_operator_delete(void* p);                   // MSVCRT.lib ??3@YAXPAX@Z (import thunk 0x10cd6cf8)

int __fastcall c2root_IsEqualGUID(const GUID* a, const GUID* b)
{
    return IsEqualGUID(a, b);
}

// CStream::Release's `delete this`; the probe passes a block from operator new.
void __cdecl c2root_operator_delete(void* p)
{
    msvcrt_operator_delete(p);
}
