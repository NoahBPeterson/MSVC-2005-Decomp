# nheapall.obj: status

`src/c1/nheapall.cpp` holds all 30 functions of c1.dll's nheapall.obj (0x10a57ba0 to 0x10a5918b, 5,410 bytes) plus
its file-local `ReportWin32Error` (0x10a580f0): the VirtualHeap reserve/commit heaps (one per `lifetime_e`), the
PCH heaps that are saved to and mapped back from the .pch (PCHHeap, LocalPCHHeap, PCHHeapManager), HeapManager, and
AllSAClasses::Initialize/Reinitialize (sets up every `SAClass<T,N>` pool). Classes are in `src/c1/c1.h`.

**30 of 30 written and compiling; 4 MATCH** (FigureHeapSize, VirtualHeap::Reset, LocalPCHHeap::UnLoad,
GetExactSize). First draft from Ghidra + disassembly; only lightly tuned.

## Build

```sh
python3 tools/ltcg.py c1.dll src/c1/nheapall.cpp src/c1/dict.cpp src/c1/probe_dict.cpp src/c1/probe_error.cpp \
    --all-internal --flags "/O2 /MD /Gy /Gr /TP"
```

## Per function (aligned = bytes in matching instructions)

| VA | size | status | function |
|---|---|---|---|
| 10a57ba0 | 424 | diff (77) | AllSAClasses::Initialize |
| 10a57d50 | 536 | diff (185) | AllSAClasses::Reinitialize |
| 10a57f70 | 100 | MATCH | VirtualHeap::FigureHeapSize |
| 10a57fe0 | 257 | diff (130) | VirtualHeap::Create |
| 10a580f0 | 175 | diff (110) | ReportWin32Error (static) |
| 10a581a0 | 94 | diff (20) | VirtualHeap::Destroy |
| 10a58200 | 153 | diff (104) | VirtualHeap::emitPCHExceededFatal |
| 10a582a0 | 156 | diff (91) | VirtualHeap::HeapExtend |
| 10a58340 | 92 | MATCH | VirtualHeap::Reset |
| 10a583a0 | 121 | diff (117) | VirtualHeap::GetAlignedPages |
| 10a58420 | 138 | diff (140) | PCHHeap::SaveDescriptor |
| 10a584b0 | 204 | diff (180) | PCHHeap::LoadDescriptor |
| 10a58580 | 143 | diff (39) | LocalPCHHeap::LocalPCHHeap(VirtualHeap*, PCHHeapManager*) |
| 10a58610 | 182 | diff (260) | LocalPCHHeap::LocalPCHHeap(void*, Mode_e, PCHHeapManager*) |
| 10a586d0 | 288 | diff (61) | LocalPCHHeap::MapAtAddress |
| 10a587f0 | 144 | diff (100) | LocalPCHHeap::LoadAtAddress |
| 10a58880 | 115 | diff (109) | LocalPCHHeap::ReadHeap |
| 10a58900 | 86 | diff (99) | LocalPCHHeap::WriteHeap |
| 10a58960 | 166 | MATCH | LocalPCHHeap::UnLoad |
| 10a58a10 | 118 | diff (92) | LocalPCHHeap::SaveNewHeap |
| 10a58a90 | 162 | diff (198) | LocalPCHHeap::SaveDescriptor |
| 10a58b40 | 4 | MATCH | LocalPCHHeap::GetExactSize |
| 10a58b50 | 507 | diff (322) | PCHHeapManager::Create |
| 10a58d50 | 110 | diff (88) | PCHHeapManager::Destroy |
| 10a58dc0 | 181 | diff (76) | PCHHeapManager::WriteToPCH |
| 10a58e80 | 200 | diff (140) | PCHHeapManager::WritePCHHeader |
| 10a58f50 | 254 | diff (172) | PCHHeapManager::LoadFromPCH |
| 10a59050 | 93 | diff (34) | HeapManager::InitGlobalHeaps |
| 10a590b0 | 59 | diff (23) | HeapManager::InitPCHLifeHeaps |
| 10a590f0 | 71 | diff (109) | HeapManager::DestroyPCHLifeHeaps |
| 10a59140 | 252 | diff (122) | HeapManager::CreatePCH |

## Notes

- LTCG constant folding: PCHHeapManager's methods all run on `HeapManager::ThePCH` (this folded away); in the
  original VirtualHeap::Destroy calls PCHHeapManager::Destroy without loading ecx. Our callers already pass &ThePCH,
  but LTCG still passes it in ecx; the constant `this` fold is not reproduced yet.
- 8-byte stack alignment: HeapExtend, Destroy, MapAtAddress, the ctors... open with `push ebp; mov ebp,esp;
  and esp,-8` and/or `push ecx` pads. They come from callees that need an aligned stack (fatal_varargs/format in
  error.obj, FigureHeapSize's double). `probe_error.cpp` gives fatal_varargs/fatal/format an aligned frame and that
  brought HeapExtend's frame back (now diff only in register choice). See docs/c1/decomp.md.
- Register choice (GetAlignedPages, HeapExtend: ebx vs esi for this) and expression order are untuned.
- `s_heapParams[7]` is the table at 0x10a75428 (values copied from the binary). SA_INIT/SA_REINIT expand the
  per-class pool setup that Initialize/Reinitialize repeat for each SAClass instantiation; the class list is
  forward-declared (GeneralAllocator_t, SymbolAllocator_t, Token, s_defn, Id_t, ...).
- DestroyPCHLifeHeaps (ours 145 vs 71 bytes): we inline Destroy for each heap; the original calls it.
