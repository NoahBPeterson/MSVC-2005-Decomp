// nheapall.obj: the front end's memory (VirtualHeap: one reserved region per lifetime, committed on demand),
// fixed-size pools (AllSAClasses), and saving/loading heaps through a precompiled header (PCHHeap, LocalPCHHeap,
// PCHHeapManager). c1.dll 0x10a57ba0-0x10a5923b, 30 functions and one static.
#include "c1.h"

#define C1_FILE "nheapall.c"

// 0x10a75428: one entry per lifetime (unnamed in the PDB)
static const VirtualHeap::HeapParameters s_heapParams[7] = {
    { LIFE_0, 0x3200000, 0x10000, true,  false, false },
    { LIFE_1, 0x100000,  0x8000,  false, false, true  },
    { LIFE_2, 0x100000,  0x8000,  false, true,  true  },
    { LIFE_3, 0x100000,  0x4000,  false, true,  true  },
    { LIFE_4, 0x100000,  0x8000,  false, true,  true  },
    { LIFE_5, 0x100000,  0x8000,  false, true,  true  },
    { LIFE_6, 0x100000,  0x10000, false, true,  true  },
};

int VirtualHeap::Cmd_ScaleMemory;
void* VirtualHeap::Cmd_pPCHHeapAddress;
bool VirtualHeap::PCHHeapExceeded;
VirtualHeap HeapManager::ActiveHeaps[7];
PCHHeapManager HeapManager::ThePCH;
void* HeapManager::m_hMap;

static bool s_fMessagesLoaded;                       // 0x10a89843

// ReadFile/WriteFile of a whole object; the name is read before the call (it is reported if the transfer is short)
static __forceinline void ReadChecked(void* hFile, void* p, DWORD cb, unsigned char* name)
{
    DWORD got;
    ReadFile(hFile, p, cb, &got, NULL);
    if (got != cb)
        fatal_io_Win32(FATAL_READ, 0, name);
}

static __forceinline void WriteChecked(void* hFile, void const* p, DWORD cb, unsigned char* name)
{
    DWORD put;
    WriteFile(hFile, p, cb, &put, NULL);
    if (put != cb)
        fatal_io_Win32(FATAL_WRITE, 0, name);
}

// Refill one SAClass pool: as SAClass<T,N>::operator new does when the pool is empty
#define SA_INIT(T, N)                                                                                   \
    do {                                                                                                \
        VirtualHeap::SubAllocator& a = SAClass<T, N>::m_allocator;                                       \
        a.m_heap = &HeapManager::ActiveHeaps[0];                                                         \
        unsigned int pages = (1 - 1) / systemInfo.dwPageSize + 1;                                        \
        if (a.m_minPages > pages)                                                                       \
            pages = a.m_minPages;                                                                       \
        a.m_cur = (char*)a.m_heap->GetAlignedPages(pages, &a.m_left);                                   \
    } while (0)

class GeneralAllocator_t;
class SymbolAllocator_t;
class Token;
struct s_defn;
struct Id_t;
struct FlistEntry_t;
struct IndirEntry_t;
struct TypeEntry_t;

// @ 0x10a57ba0
void __fastcall AllSAClasses::Initialize()
{
    SA_INIT(GeneralAllocator_t, 1);
    SA_INIT(SymbolAllocator_t, 1);
    SA_INIT(TypeEntry_t, 1);
    SA_INIT(IndirEntry_t, 1);
    SA_INIT(FlistEntry_t, 1);
    SA_INIT(Assoc_t, 1);
    SA_INIT(Id_t, 1);
    SA_INIT(s_defn, 1);
    SA_INIT(Token, 1);
}

// @ 0x10a57d50
void __fastcall AllSAClasses::Reinitialize()
{
#define SA_REINIT(T, N) do { SAClass<T, N>::m_allocator.m_left = 0; SAClass<T, N>::m_allocator.m_cur = 0;       \
                             SA_INIT(T, N); } while (0)
    SA_REINIT(GeneralAllocator_t, 1);
    SA_REINIT(SymbolAllocator_t, 1);
    SA_REINIT(TypeEntry_t, 1);
    SA_REINIT(IndirEntry_t, 1);
    SA_REINIT(FlistEntry_t, 1);
    SA_REINIT(Assoc_t, 1);
    SA_REINIT(Id_t, 1);
    SA_REINIT(s_defn, 1);
    SA_REINIT(Token, 1);
#undef SA_REINIT
}

// @ 0x10a57f70
// regs: params edx
unsigned long __fastcall VirtualHeap::FigureHeapSize(HeapParameters const* params)
{
    unsigned long cb = params->cbReserve;
    if (params->fPCH)
        cb = (unsigned long)((double)cb * Cmd_ScaleMemory / 100.0);
    unsigned long g = params->cbCommit;
    unsigned long r = (cb + g - 1) & ~(g - 1);
    if (r != 0)
        g = r;
    return g;
}

// @ 0x10a57fe0
// regs: this ebx; base is never used (folded away: ret 8)
bool VirtualHeap::Create(HeapParameters const* params, void* base, unsigned int cb)
{
    m_params = params;
    VirtualHeap saved = *this;
    char* p;
    m_cbReserved = FigureHeapSize(params);
    if (params->fPCH) {
        if (PCHHeapExceeded) {
            m_cbReserved = FigureHeapSize(&s_heapParams[1]);
        } else if (HeapManager::ThePCH.m_name != 0) {
            m_base = (char*)Cmd_pPCHHeapAddress;
            char* end = (char*)((LocalPCHHeap*)HeapManager::ThePCH.m_heaps[0])->m_tail;
            if (end == 0)
                end = m_base + m_cbReserved;
            m_cur = end;
            m_cbCommitted = end - m_base;
            m_cbInitial = end - m_base;
            m_end = end;
            return true;
        } else if ((p = (char*)Cmd_pPCHHeapAddress) != 0) {
            goto have;
        }
    }
    if (m_cbReserved < cb + sizeof(VirtualHeap))
        m_cbReserved = (cb + sizeof(VirtualHeap) + params->cbCommit - 1) & ~(params->cbCommit - 1);
    p = (char*)VirtualAlloc(NULL, m_cbReserved, MEM_RESERVE, PAGE_READWRITE);
have:
    m_base = p;
    if (p == 0)
        return false;
    m_cbCommitted = 0;
    m_cbInitial = m_cbCommitted;
    m_cur = p;
    m_end = p;
    *(VirtualHeap*)AllocEven(sizeof(VirtualHeap)) = saved;
    return true;
}

// @ 0x10a580f0
// GetLastError's text as a warning on stderr
static void __fastcall ReportWin32Error()
{
    char buf[0x1000];
    if (!s_fMessagesLoaded) {
        preloadMessages();
        s_fMessagesLoaded = true;
    }
    _message* m = __MSGTAB;
    while (m->number != 0 && m->number != 0x38e)
        m++;
    format(buf, m->text, sizeof(buf), GetLastError());
    WriteMessageWorker(buf, strlen(buf) + 1, stderr);
}

// @ 0x10a581a0
void VirtualHeap::Destroy()
{
    VirtualHeap* prev = (VirtualHeap*)m_base;
    if (prev != 0) {
        if (prev->m_base != 0)
            prev->Destroy();
        BOOL ok;
        if (m_base == Cmd_pPCHHeapAddress) {
            HeapManager::ThePCH.Destroy();
            ok = VirtualFree(m_base, m_cbCommitted, MEM_DECOMMIT);
        } else {
            ok = VirtualFree(m_base, 0, MEM_RELEASE);
        }
        if (!ok)
            ReportWin32Error();
        m_base = 0;
    }
}

// @ 0x10a58200
// The PCH heap is full: say how big /Zm must be
void __fastcall VirtualHeap::emitPCHExceededFatal()
{
    unsigned long total = 0;
    VirtualHeap* h = &HeapManager::ActiveHeaps[0];
    for (VirtualHeap* prev = (VirtualHeap*)h->m_base; prev != 0; prev = (VirtualHeap*)prev->m_base) {
        total += h->m_cbCommitted;
        h = prev;
    }
    int pct = (int)(((double)total / (double)HeapManager::ActiveHeaps[0].m_params->cbReserve + 0.1) * 100.0);
    error(ERROR_PCH_MEMORY, pct);
    fatal_varargs(FATAL_PCH_TOOBIG);
}

// @ 0x10a582a0
bool VirtualHeap::HeapExtend(unsigned int cb)
{
    if ((unsigned long)(m_cur - m_base) + cb > m_cbReserved) {
        if (m_params->fPCH)
            PCHHeapExceeded = true;
        if (Create(m_params, 0, cb)) {
            char* p = m_cur;
            if (p + cb > m_end)
                HeapExtend(cb);
            m_cur = p;
            return true;
        }
    }
    unsigned long g = m_params->cbCommit;
    unsigned long n = (g - (unsigned long)m_end + (unsigned long)m_cur + cb - 1) & ~(g - 1);
    if (VirtualAlloc(m_end, n, MEM_COMMIT, PAGE_READWRITE) == 0)
        fatal_varargs(FATAL_NOMEM);
    m_end += n;
    m_cbCommitted += n;
    return true;
}

// @ 0x10a58340
// regs: this esi
void VirtualHeap::Reset()
{
    if (((VirtualHeap*)m_base)->m_base != 0)
        ((VirtualHeap*)m_base)->Destroy();
    memset(m_base, 0, m_cur - m_base);
    m_cur = m_base;
    VirtualHeap* hdr = (VirtualHeap*)AllocEven(sizeof(VirtualHeap));
    C1_ASSERT(hdr != 0, 0x354);
    C1_ASSERT(hdr->m_base == 0, 0x355);
}

// @ 0x10a583a0
// regs: this esi, nPages eax, pcb ebx
void* VirtualHeap::GetAlignedPages(unsigned int nPages, unsigned int* pcb)
{
    for (;;) {
        unsigned int ps = systemInfo.dwPageSize;
        *pcb = (unsigned int)m_base + ((((nPages + 1) * ps - (unsigned int)m_base + (unsigned int)m_cur - 1)
                                        & ~(ps - 1)) - (unsigned int)m_cur);
        if (m_cur + *pcb <= m_end)
            break;
        if (!HeapExtend(*pcb))
            return 0;
    }
    char* p = m_cur;
    m_cur = p + *pcb;
    return p;
}

// @ 0x10a58420
void PCHHeap::SaveDescriptor(void* hFile)
{
    DWORD pos = SetFilePointer(hFile, 0, NULL, FILE_CURRENT);
    if (m_descOffset == 0)
        m_descOffset = pos;
    else if (pos != m_descOffset)
        C1_ICE(0x5f2);
    WriteChecked(hFile, &m_descOffset, 4, m_owner->m_name);
    WriteChecked(hFile, &m_mode, 4, m_owner->m_name);
}

// @ 0x10a584b0
// regs: hFile eax; owner is always &HeapManager::ThePCH (folded)
PCHHeap* __fastcall PCHHeap::LoadDescriptor(void* hFile, PCHHeapManager* owner)
{
    DWORD pos = SetFilePointer(hFile, 0, NULL, FILE_CURRENT);
    DWORD off = 0;
    ReadChecked(hFile, &off, 4, HeapManager::ThePCH.m_name);
    if (pos != off)
        fatal_varargs(FATAL_PCH_WRONG, HeapManager::ThePCH.m_name);
    DWORD mode = 0;
    ReadChecked(hFile, &mode, 4, HeapManager::ThePCH.m_name);
    PCHHeap* h = new (LIFE_1) LocalPCHHeap(hFile, (Mode_e)mode, owner);
    h->m_descOffset = pos;
    return h;
}

// @ 0x10a58580
// regs: this esi, heap edi, owner eax
LocalPCHHeap::LocalPCHHeap(VirtualHeap* heap, PCHHeapManager* owner)
{
    m_descOffset = 0;
    m_status = Status_0;
    m_owner = owner;
    m_cbRegion = 0;
    m_mode = Mode_2;
    m_base = heap->m_base;
    C1_ASSERT(m_base != 0, 0x674);
    m_cb = heap->m_cur - heap->m_base;
    if (m_cb == 0) {
        heap->AllocEvenInl(4);
        m_cb = heap->m_cur - heap->m_base;
    }
    C1_ASSERT(m_cb != 0, 0x685);
    m_fileOffset = 0;
    m_status = Status_1;
}

// @ 0x10a58610
// regs: this edi, hFile ebx, mode eax; owner is always &HeapManager::ThePCH (folded)
LocalPCHHeap::LocalPCHHeap(void* hFile, Mode_e mode, PCHHeapManager* owner)
{
    m_mode = mode;
    m_descOffset = 0;
    m_status = Status_0;
    m_owner = owner;
    m_cbRegion = 0;
    ReadChecked(hFile, &m_fileOffset, 4, m_owner->m_name);
    ReadChecked(hFile, &m_base, 4, m_owner->m_name);
    ReadChecked(hFile, &m_cb, 4, m_owner->m_name);
    m_status = Status_3;
}

// @ 0x10a586d0
PCHHeap::Status_e LocalPCHHeap::MapAtAddress(void* hMap, bool keep, void* hFile)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualHeap::Cmd_pPCHHeapAddress != 0) {
        VirtualQuery(m_base, &mbi, sizeof(mbi));
        m_cbRegion = mbi.RegionSize;
        VirtualFree(m_base, 0, MEM_RELEASE);
    }
    m_view = m_mem = (char*)MapViewOfFileEx(hMap, m_mode == Mode_2 ? FILE_MAP_COPY : FILE_MAP_READ, 0,
                                            m_fileOffset, m_cb, m_base);
    if (m_mem == m_base) {
        m_status = Status_Loaded;
        if (VirtualHeap::Cmd_pPCHHeapAddress != 0)
            m_tail = VirtualAlloc(m_base + m_cb, m_cbRegion - m_cb, MEM_RESERVE, PAGE_READWRITE);
        if (fEncCompile != 0) {
            for (char* p = m_view; (unsigned long)(p - m_view) < m_cb; p += systemInfo.dwPageSize) {
                *(volatile int*)p;
                if (pEncMemBufHeader != 0 && WaitForSingleObject(pEncMemBufHeader->m_hAbort, 0) == WAIT_OBJECT_0)
                    fatal_varargs(FATAL_ENC_ABORT);
            }
        }
        if (keep) {
            m_hMap = hMap;
            m_hFile = hFile;
        }
    } else {
        m_status = Status_Failed;
    }
    return m_status;
}

// @ 0x10a587f0
PCHHeap::Status_e LocalPCHHeap::LoadAtAddress(void* hFile)
{
    m_view = m_mem = (char*)VirtualAlloc(m_base, m_cb, MEM_RESERVE, PAGE_READWRITE);
    m_fAllocated = true;
    if (m_mem != m_base) {
        if (m_hMap != 0) {
            CloseHandle(m_hMap);
            m_hMap = 0;
        }
        m_status = Status_Failed;
        return Status_Failed;
    }
    m_status = Status_Loaded;
    if (VirtualAlloc(m_base, m_cb, MEM_COMMIT, PAGE_READWRITE) != m_base)
        fatal_varargs(FATAL_NOMEM);
    ReadHeap(hFile);
    return m_status;
}

// @ 0x10a58880
// regs: this edi
void LocalPCHHeap::ReadHeap(void* hFile)
{
    if (HandlingControlC)
        OKToHandleCtrlC();
    IOGlobalVal = SetFilePointer(hFile, m_fileOffset, NULL, FILE_BEGIN);
    unsigned char* name = m_owner->m_name;
    if (IOGlobalVal == -1)
        fatal_io_Win32(FATAL_SEEK, 0, name);
    ReadChecked(hFile, m_mem, m_cb, name);
    if (HandlingControlC)
        OKToHandleCtrlC();
}

// @ 0x10a58900
// regs: this edi
void LocalPCHHeap::WriteHeap(void* hFile)
{
    IOGlobalVal = SetFilePointer(hFile, m_fileOffset, NULL, FILE_BEGIN);
    unsigned char* name = m_owner->m_name;
    if (IOGlobalVal == -1)
        fatal_io_Win32(FATAL_SEEK, 0, name);
    WriteChecked(hFile, m_base, m_cb, name);
}

// @ 0x10a58960
void LocalPCHHeap::UnLoad()
{
    if (m_mem != 0) {
        if (m_fAllocated) {
            VirtualFree(m_mem, m_cb, MEM_DECOMMIT);
            VirtualFree(m_mem, 0, MEM_RELEASE);
        } else {
            UnmapViewOfFile(m_view);
            if (VirtualHeap::Cmd_pPCHHeapAddress != 0) {
                if (m_tail != 0)
                    VirtualFree(m_tail, 0, MEM_RELEASE);
                VirtualAlloc(m_base, m_cbRegion, MEM_RESERVE, PAGE_READWRITE);
            }
        }
        if (m_hMap != 0) {
            CloseHandle(m_hMap);
            m_hMap = 0;
        }
        if (m_hFile != 0) {
            CloseHandle(m_hFile);
            m_hFile = 0;
        }
        m_view = 0;
        m_mem = 0;
        m_fAllocated = false;
    }
    m_status = Status_3;
}

// @ 0x10a58a10
void LocalPCHHeap::SaveNewHeap(void* hFile)
{
    DWORD high = 0;
    m_fileOffset = IOGlobalVal = GetFileSize(hFile, &high);
    if (IOGlobalVal == -1)
        fatal_io_Win32(FATAL_SIZE, 0, m_owner->m_name);
    if (high != 0)
        fatal_varargs(FATAL_PCH_FILESIZE);
    m_fileOffset = (IOGlobalVal + systemInfo.dwAllocationGranularity - 1) & ~(systemInfo.dwAllocationGranularity - 1);
    WriteHeap(hFile);
    m_status = Status_2;
}

// @ 0x10a58a90
void LocalPCHHeap::SaveDescriptor(void* hFile)
{
    PCHHeap::SaveDescriptor(hFile);
    WriteChecked(hFile, &m_fileOffset, 4, m_owner->m_name);
    WriteChecked(hFile, &m_base, 4, m_owner->m_name);
    WriteChecked(hFile, &m_cb, 4, m_owner->m_name);
}

// @ 0x10a58b40
unsigned int LocalPCHHeap::GetExactSize() const
{
    return m_cb;
}

// @ 0x10a58b50
// regs: name ecx, offset eax; this is always &HeapManager::ThePCH (folded)
void PCHHeapManager::Create(unsigned char* name, unsigned long offset)
{
    m_offset = offset;
    m_name = name;
    int cch = strlen((char*)name) + 1;
    wchar_t* wname = (wchar_t*)operator new(cch * sizeof(wchar_t), LIFE_3);
    UTF8ToUnicodeCch(name, cch, wname, cch);
    IOGlobalVal = (int)(m_hFile = CreateFileW(wname, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL));
    if (m_hFile == INVALID_HANDLE_VALUE)
        fatal_io_Win32(FATAL_OPEN, 0, m_name);
    if (fEncCompile) {
        DWORD cb = GetFileSize(m_hFile, NULL);
        cb = cb == INVALID_FILE_SIZE ? 0x400000 : cb - m_offset;
        BOOL ok = SetProcessWorkingSetSize(GetCurrentProcess(), cb + (cb >> 2), (SIZE_T)-1);
        if (pEncMemBufHeader != 0) {
            pEncMemBufHeader->m_fWorkingSet = ok;
            pEncMemBufHeader->m_pos = Ftop ? Current_char + (Ftop->m_bufPos - Ftop->m_bufStart) : (unsigned char*)-1;
            SetEvent(pEncMemBufHeader->m_hEvent);
        }
    }
    IOGlobalVal = SetFilePointer(m_hFile, m_offset, NULL, FILE_BEGIN);
    if (IOGlobalVal == -1)
        fatal_io_Win32(FATAL_SEEK, 0, m_name);
    ReadChecked(m_hFile, &m_count, 4, m_name);
    m_heaps = new (LIFE_1) PCHHeap*[m_count];
    m_count2 = m_count;
    for (int i = 0; i < m_count; i++)
        m_heaps[i] = PCHHeap::LoadDescriptor(m_hFile, this);
    DWORD pos = SetFilePointer(m_hFile, 0, NULL, FILE_CURRENT);
    ReadChecked(m_hFile, &m_endOffset, 4, m_name);
    if (m_endOffset != pos)
        fatal_varargs(FATAL_PCH_WRONG, m_name);
}

// @ 0x10a58d50
// this is always &HeapManager::ThePCH (folded)
void PCHHeapManager::Destroy()
{
    if (m_heaps != 0) {
        for (int i = 0; i < m_count; i++)
            if (m_heaps[i] != 0 && m_heaps[i]->m_status == PCHHeap::Status_Loaded)
                m_heaps[i]->UnLoad();
        if (m_hMap != 0) {
            CloseHandle(m_hMap);
            m_hMap = 0;
        }
        if (m_hFile != 0) {
            CloseHandle(m_hFile);
            m_hFile = 0;
        }
    }
}

// @ 0x10a58dc0
// regs: offset eax, name on the stack
void PCHHeapManager::WriteToPCH(unsigned char* name, unsigned long offset)
{
    m_offset = offset;
    m_name = name;
    int cch = strlen((char*)name) + 1;
    wchar_t* wname = (wchar_t*)operator new(cch * sizeof(wchar_t), LIFE_3);
    UTF8ToUnicodeCch(name, cch, wname, cch);
    IOGlobalVal = (int)(m_hFile = CreateFileW(wname, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL));
    if (m_hFile == INVALID_HANDLE_VALUE)
        fatal_io_Win32(FATAL_OPEN, 0, m_name);
    WritePCHHeader();
    for (int i = 0; i < m_count; i++)
        m_heaps[i]->SaveNewHeap(m_hFile);
    WritePCHHeader();
    CloseHandle(m_hFile);
    m_hFile = 0;
}

// @ 0x10a58e80
// regs: this edi
void PCHHeapManager::WritePCHHeader()
{
    IOGlobalVal = SetFilePointer(m_hFile, m_offset, NULL, FILE_BEGIN);
    unsigned char* name = m_name;
    if (IOGlobalVal == -1)
        fatal_io_Win32(FATAL_SEEK, 0, name);
    WriteChecked(m_hFile, &m_count, 4, name);
    for (int i = 0; i < m_count; i++)
        m_heaps[i]->SaveDescriptor(m_hFile);
    DWORD pos = SetFilePointer(m_hFile, 0, NULL, FILE_CURRENT);
    if (m_endOffset == 0) {
        m_endOffset = pos;
        WriteChecked(m_hFile, &m_endOffset, 4, m_name);
    } else if (pos != m_endOffset) {
        C1_ICE(0xa13);
    }
}

// @ 0x10a58f50
// this is always &HeapManager::ThePCH (folded)
void PCHHeapManager::LoadFromPCH()
{
    bool failed = false;
    m_hMap = CreateFileMappingW(m_hFile, NULL, PAGE_WRITECOPY, 0, 0, NULL);
    if (m_hMap != 0) {
        int i;
        for (i = 0; !failed && i < m_count; i++)
            if (m_heaps[i]->MapAtAddress(m_hMap, false, 0) != PCHHeap::Status_Loaded)
                failed = true;
        if (!failed)
            return;
        for (i -= 2; i >= 0; i--)
            m_heaps[i]->UnLoad();
        m_hMap = 0;
    }
    failed = false;
    for (int i = 0; i < m_count; i++)
        if (m_heaps[i]->LoadAtAddress(m_hFile) != PCHHeap::Status_Loaded)
            failed = true;
    if (failed)
        fatal_varargs(FATAL_PCH_INCONSISTENT, m_name);
    if (m_hFile != 0) {
        IOGlobalVal = CloseHandle(m_hFile);
        if (!IOGlobalVal)
            fatal_io_Win32(FATAL_CLOSE, 0, m_name);
        m_hFile = 0;
    }
}

// @ 0x10a59050
// the argument is unused
void __fastcall HeapManager::InitGlobalHeaps(bool)
{
    ActiveHeaps[6].Create(&s_heapParams[6], 0, 0);
    InitPCHLifeHeaps();
    VirtualHeap* h = ActiveHeaps;
    int i = 0;
    for (VirtualHeap::HeapParameters const* p = s_heapParams; p < s_heapParams + 7; p++, i++, h++)
        if (i != 6 && !p->fPCH && !h->Create(p, 0, 0))
            fatal(FATAL_NOMEM);
    AllSAClasses::Initialize();
}

// @ 0x10a590b0
void __fastcall HeapManager::InitPCHLifeHeaps()
{
    VirtualHeap* h = ActiveHeaps;
    for (VirtualHeap::HeapParameters const* p = s_heapParams; p < s_heapParams + 7; p++, h++)
        if (p->fPCH && !h->Create(p, 0, 0))
            fatal(FATAL_NOMEM);
}

// @ 0x10a590f0
void __fastcall HeapManager::DestroyPCHLifeHeaps()
{
    VirtualHeap* h = ActiveHeaps;
    for (VirtualHeap::HeapParameters const* p = s_heapParams; p < s_heapParams + 7; p++, h++)
        if (p->fPCH)
            h->Destroy();
    if (m_hMap != 0) {
        CloseHandle(m_hMap);
        m_hMap = 0;
    }
}

// @ 0x10a59140
// the first argument is unused; the file is PchPFile
void __fastcall HeapManager::CreatePCH(unsigned char*, unsigned long offset)
{
    struct {
        unsigned char* name;
        PCHHeapManager mgr;
    } l = { PchPFile };
    l.mgr.m_count = 1;
    l.mgr.m_heaps = new (LIFE_1) PCHHeap*[l.mgr.m_count];
    VirtualHeap* h = ActiveHeaps;
    for (VirtualHeap::HeapParameters const* p = s_heapParams; p < s_heapParams + 7; p++, h++) {
        if (p->fPCH) {
            unsigned long used = h->m_cur - h->m_base;
            h->AllocEvenInl(((used + 0xffff) & 0xffff0000) - used);
            l.mgr.m_heaps[l.mgr.m_count2++] = new (LIFE_1) LocalPCHHeap(h, &l.mgr);
        }
    }
    l.mgr.WriteToPCH(l.name, offset);
}
