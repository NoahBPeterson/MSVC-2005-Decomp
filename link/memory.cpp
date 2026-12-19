// memory.obj (link.exe 0x47cbc0-0x47d99f): byte buffers (BLK), virtual heaps (LHEAPV), the incremental-link
// heap that lives in the mapped .ilk file (Malloc/Free), string duplication. Status: memory.md.
#include "link.h"

// File-local state of the ILK heap (no publics; VAs from the code that uses them).
static unsigned int s_cbFree;           // 0x4b2af8 committed bytes left after s_pbNext (FileOpenMapped's *pcb)
static unsigned char* s_pbNext;         // 0x4b2afc next free byte
static void* s_pvBase;                  // 0x4b2b00 base of the mapped .ilk (CleanUp gets its address)
static unsigned int s_cbPage;           // 0x4b2b04 commit granularity of virtual heaps

void* Heap::hheap;                      // 0x4b2af4
// @ 0x4a0590 ??__Eheap@@YAXXZ
// @ 0x4a0c60 ??__Fheap@@YAXXZ
static Heap heap;                       // dynamic initializer 0x4a0590 (HeapCreate), atexit destructor 0x4a0c60

// 0x0047cbc0 regs: edi=pblk eax=cb
void AllocBlk(BLK* pblk, unsigned int cb)
{
    if (pblk->cbAlloc >= cb)
        return;
    if (pblk->pb)
        HeapFree(Heap::hheap, 0, pblk->pb);
    if (cb <= pblk->cbAlloc * 2)
        cb = pblk->cbAlloc * 2;
    if (cb <= 0x400)
        cb = 0x400;
    pblk->pb = (unsigned char*)PvAllocInl(cb);
    pblk->cbAlloc = cb;
}

// 0x0047cc20 regs: edi=pblk eax=cb
void GrowBlk(BLK* pblk, unsigned int cb)
{
    if (pblk->cbAlloc >= cb)
        return;
    if (cb <= pblk->cbAlloc * 2)
        cb = pblk->cbAlloc * 2;
    if (cb <= 0x400)
        cb = 0x400;
    void* pv;
    if (pblk->pb) {
        pv = HeapReAlloc(Heap::hheap, 0, pblk->pb, cb);
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else {
        pv = PvAllocInl(cb);
    }
    pblk->pb = (unsigned char*)pv;
    pblk->cbAlloc = cb;
}

// 0x0047cc90 regs: eax=pblk ebx=sz (the bool is unused, or constant in every caller)
unsigned int IbAppendStr(BLK* pblk, const char* sz, bool)
{
    unsigned int cb = strlen(sz) + 1;
    if (cb > pblk->cbAlloc - pblk->cb)
        GrowBlk(pblk, pblk->cb + cb);
    memcpy(pblk->pb + pblk->cb, sz, cb);
    pblk->cb += cb;
    return pblk->cb - cb;
}

// 0x0047cce0 regs: esi
void FreeBlk(BLK* pblk)
{
    if (pblk->pb) {
        HeapFree(Heap::hheap, 0, pblk->pb);
        pblk->pb = NULL;
        pblk->cbAlloc = 0;
        pblk->cb = 0;
    }
}

// 0x0047cd10
LHEAPV* PlheapvNew(unsigned int cbReserve, unsigned int cbCommit)
{
    LHEAPV* plheapv = (LHEAPV*)VirtualAlloc(NULL, cbReserve, MEM_RESERVE, PAGE_READWRITE);
    if (plheapv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned int cb = (cbCommit + sizeof(LHEAPV) + s_cbPage - 1) / s_cbPage * s_cbPage;
    if (VirtualAlloc(plheapv, cb, MEM_COMMIT, PAGE_READWRITE) == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    plheapv->cbCommit = cb;
    plheapv->cbReserve = cbReserve;
    plheapv->ibFree = sizeof(LHEAPV);
    plheapv->plheapvNext = NULL;
    return plheapv;
}

// 0x0047cd90 regs: eax=pplheapv edi=cb
void* PvAllocVirtHeap(LHEAPV** pplheapv, unsigned int cb)
{
    LHEAPV* plheapv = *pplheapv;
    if (plheapv == NULL || cb > plheapv->cbReserve - plheapv->ibFree) {
        LHEAPV* plheapvNew = PlheapvNew((cb + sizeof(LHEAPV) + 0x3fffff) >> 22 << 22, cb);
        if (plheapv)
            plheapvNew->plheapvNext = plheapv;
        *pplheapv = plheapvNew;
        plheapv = plheapvNew;
    } else if (cb > plheapv->cbCommit - plheapv->ibFree) {
        unsigned int ibEnd = plheapv->ibFree + cb;
        if (VirtualAlloc((unsigned char*)plheapv + plheapv->ibFree, cb, MEM_COMMIT, PAGE_READWRITE) == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        plheapv->cbCommit += (ibEnd - plheapv->cbCommit + s_cbPage - 1) / s_cbPage * s_cbPage;
    }
    unsigned int ib = plheapv->ibFree;
    plheapv->ibFree = ib + cb;
    return (unsigned char*)plheapv + ib;
}

// 0x0047ce30 regs: eax
void FreeVirtHeap(LHEAPV* plheapv)
{
    while (plheapv) {
        LHEAPV* plheapvNext = plheapv->plheapvNext;
        if (!VirtualFree(plheapv, 0, MEM_RELEASE))
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        plheapv = plheapvNext;
    }
}

// 0x0047ce70 regs: ecx=pvBase. Maps the .ilk file at pvBase; -1 when it can't.
void* CreateHeap(void* pvBase, unsigned long cb, bool fCreate, unsigned long* pdwErr)
{
    s_cbFree = cb;
    // [I] the flags and mode FileOpenMapped gets: 0x8302 / 0x8002 are in eax at the call, the mode is folded
    FileIncrDbHandle = FileOpenMapped(szIncrDbFilename, fCreate ? 0x8302 : 0x8002, 0, &pvBase, &s_cbFree, pdwErr);
    if (FileIncrDbHandle == -1)
        return (void*)-1;
    s_pvBase = pvBase;
    s_pbNext = fCreate ? (unsigned char*)pvBase : (unsigned char*)pvBase + FileSeek(FileIncrDbHandle, 0, SEEK_END);
    if (g_cbILKMax > 0x1000000) {
        for (;;) {
            unsigned int cbRest = g_cbILKMax - s_cbFree;
            if (cb > cbRest)
                break;
            cbRest -= cb;
            if (cbRest == 0)
                break;
            void* pv = s_pbNext + s_cbFree;
            void* pvGot = VirtualAlloc(pv, cbRest, MEM_RESERVE, PAGE_NOACCESS);
            if (pvGot != NULL && pvGot == pv)
                break;
            *pdwErr = GetLastError();
            if (g_cbILKMax < 0x400000 || g_cbILKMax - 0x400000 <= 0x1000000) {
                FileCloseMap(FileIncrDbHandle);
                s_pvBase = NULL;
                s_pbNext = NULL;
                s_cbFree = 0;
                return (void*)-1;
            }
            g_cbILKMax -= 0x400000;
        }
    }
    return s_pvBase;
}

// release the reserved, uncommitted tail of the ILK map
static __forceinline void FreeIlkReserve(void* pvRet)
{
    if ((unsigned int)(s_pbNext - (unsigned char*)s_pvBase) < g_cbILKMax - s_cbFree) {
        if (!VirtualFree(s_pbNext + s_cbFree, 0, MEM_RELEASE))
            Fatal(NULL, LNK_INTERNALERR, pvRet);
    }
}

// 0x0047cf80
void FreeHeap(void)
{
    if (s_pvBase == NULL)
        return;
    FreeIlkReserve(_ReturnAddress());
    FileCloseMap(FileIncrDbHandle);
    s_pvBase = NULL;
    s_pbNext = NULL;
    s_cbFree = 0;
}

// 0x0047d000
void CloseHeap(void)
{
    if (s_pvBase == NULL)
        return;
    FreeIlkReserve(_ReturnAddress());
    unsigned long dwErr = 0;
    FileSeekSetInl(FileIncrDbHandle, s_pbNext - (unsigned char*)s_pvBase, &dwErr);
    FI* pfi = rgpfi[FileIncrDbHandle];
    pfi->cbFile = pfi->ibCur;
    s_pvBase = NULL;
    s_pbNext = NULL;
    s_cbFree = 0;
}

// 0x0047d110
void UnableToExtendMap(void)
{
    errInc = (ERRINC)0x14;
    CleanUp((IMAGE**)&s_pvBase, NULL);
    if (fTest)
        PostNote(NULL, 0x1787);
    if (fPdb)
        DBG_ClosePDB(NULL);
    ExitProcess(SpawnFullBuild(true, NULL));
}

// 0x0047d160
void OutOfDiskSpace(void)
{
    if (fPdb)
        DBG_ClosePDB(NULL);
    errInc = (ERRINC)0x14;
    CleanUp((IMAGE**)&s_pvBase, NULL);
    if (fIncrDbFile) {
        PostNote(NULL, 0x1771);
        ExitProcess(SpawnFullBuild(true, NULL));
    }
    Warning(NULL, 0xff1);
    ExitProcess(SpawnFullBuild(false, NULL));
}

// 0x0047d1d0
void OutOfILKSpace(void)
{
    if (fPdb)
        DBG_ClosePDB(NULL);
    if (fIncrDbFile) {
        errInc = (ERRINC)0x15;
        CleanUp((IMAGE**)&s_pvBase, NULL);
        ExitProcess(SpawnFullBuild(true, NULL));
    }
    Fatal(NULL, 0x4ba);
}

// 0x0047d220 regs: ecx=cbCur edx=cbUsed esi=cb
unsigned int CalcILKMapSize(unsigned int cbCur, unsigned int cbUsed, unsigned int cb)
{
    while (cb >= cbCur * 2 - cbUsed)
        cbCur *= 2;
    return cbCur * 2;
}

// 0x0047d250 regs: eax
void GrowILKMap(unsigned int cb)
{
    unsigned long dwErr = 0;
    unsigned int cbUsed = s_pbNext - (unsigned char*)s_pvBase;
    if (g_cbILKMax - s_cbFree - cbUsed != 0) {
        if (!VirtualFree(s_pbNext + s_cbFree, 0, MEM_RELEASE))
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    }
    if (cb > g_cbILKMax - cbUsed)
        OutOfILKSpace();
    unsigned int cbMap = s_cbFree + cbUsed;
    unsigned int cbNew = min(g_cbILKMax, cb < cbMap * 2 - cbUsed ? cbMap * 2 : CalcILKMapSize(cbMap * 2, cbUsed, cb));
    unsigned int cbReserve = g_cbILKMax - cbNew;
    if (cbReserve != 0) {
        void* pv = (unsigned char*)s_pvBase + cbNew;
        void* pvGot = VirtualAlloc(pv, cbReserve, MEM_RESERVE, PAGE_NOACCESS);
        if (pvGot == NULL || pvGot != pv) {
            GetLastError();
            UnableToExtendMap();
        }
    }
    s_cbFree = cbNew - cbUsed;
    if (FileSeekSetInl(FileIncrDbHandle, cbNew, &dwErr) == -1) {
        if (dwErr != ERROR_DISK_FULL)
            UnableToExtendMap();
        OutOfDiskSpace();
    }
}

// 0x0047d3d0
void* Malloc(unsigned int cb)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    if (!fINCR)
        return PvAllocInl(cb);
    cb = (cb + 3) & ~3;
    if (cb > s_cbFree)
        GrowILKMap(cb);
    s_cbFree -= cb;
    s_pbNext += cb;
    return s_pbNext - cb;
}

// 0x0047d450
void* Calloc(unsigned int c, unsigned int cb)
{
    return PvCallocInl(c * cb);
}

// 0x0047d4a0 regs: ebx
char* Strdup(const char* sz)
{
    if (!fINCR)
        return SzDup(sz);
    unsigned int cb = strlen(sz) + 1;
    char* szNew = (char*)Malloc(cb);
    memcpy(szNew, sz, cb);
    return szNew;
}

// 0x0047d520 regs: eax (calls SzDup out of line, where Strdup(const char*) inlines it)
#pragma inline_depth(0)
wchar_t* Strdup(const wchar_t* wsz)
{
    if (!fINCR)
        return SzDup(wsz);
    unsigned int cb = (wcslen(wsz) + 1) * sizeof(wchar_t);
    wchar_t* wszNew = (wchar_t*)Malloc(cb);
    memcpy(wszNew, wsz, cb);
    return wszNew;
}
#pragma inline_depth()

// 0x0047d570 regs: eax=pv edi=cb. Gives back the last allocation of the ILK heap.
void Free(void* pv, unsigned int cb)
{
    unsigned long dwErr = 0;
    FileSeekSetInl(FileIncrDbHandle, (unsigned char*)pv - (unsigned char*)s_pvBase, &dwErr);
    s_pbNext -= cb;
    s_cbFree += cb;
}

// 0x0047d610 regs: ebx
char* SzDup(const char* sz)
{
    unsigned int cb = strlen(sz) + 1;
    char* szNew = (char*)PvAllocInl(cb);
    memcpy(szNew, sz, cb);
    return szNew;
}

// 0x0047d660 regs: ebx
wchar_t* SzDup(const wchar_t* wsz)
{
    unsigned int cb = (wcslen(wsz) + 1) * sizeof(wchar_t);
    wchar_t* wszNew = (wchar_t*)PvAllocInl(cb);
    memcpy(wszNew, wsz, cb);
    return wszNew;
}

// 0x0047d6b0
char* SzDupWsz(const wchar_t* wsz)
{
    CPINFO cpinfo;
    if (!GetCPInfo(CP_ACP, &cpinfo))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    int cch = wcslen(wsz) + 1;
    int cb = (cch - 1) * cpinfo.MaxCharSize + 1;
    char* sz = (char*)PvAllocInl(cb);
    if (!WideCharToMultiByte(CP_ACP, 0, wsz, cch, sz, cb, NULL, NULL))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    return sz;
}

// 0x0047d770
char* SzUtf8Dup(const wchar_t* wsz)
{
    int cch = wcslen(wsz) + 1;
    int cb = (cch - 1) * 3 + 1;
    char* sz = (char*)PvAllocInl(cb);
    if (!WideCharToMultiByte(CP_UTF8, 0, wsz, cch, sz, cb, NULL, NULL))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    return sz;
}

// 0x0047d7f0 regs: ebx
wchar_t* WszDupSz(const char* sz)
{
    int cch = strlen(sz) + 1;
    wchar_t* wsz = (wchar_t*)PvAllocInl(cch * sizeof(wchar_t));
    if (!MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED, sz, cch, wsz, cch))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    return wsz;
}

// 0x0047d860 regs: ebx
wchar_t* WszDupUtf8(const char* sz)
{
    int cch = strlen(sz) + 1;
    wchar_t* wsz = (wchar_t*)PvAllocInl(cch * sizeof(wchar_t));
    if (!MultiByteToWideChar(CP_UTF8, 0, sz, cch, wsz, cch))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    return wsz;
}

// 0x0047d8d0 regs: ecx=alloc ebx=sz
wchar_t* WszDupUtf8(const char* sz, Allocator& alloc)
{
    unsigned int cch = strlen(sz) + 1;
    wchar_t* wsz = cch > 0x7ffffffc ? NULL : (wchar_t*)alloc.Alloc(cch * sizeof(wchar_t));
    if (!MultiByteToWideChar(CP_UTF8, 0, sz, cch, wsz, cch))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    return wsz;
}

// 0x0047d930 regs: eax. Is sz well-formed UTF-8 (sequences of up to 4 bytes)?
bool FUTF8(const char* sz)
{
    int cTrail = 0;
    for (; *sz; sz++) {
        char ch = *sz;
        if ((ch & 0xc0) == 0x80) {
            if (cTrail-- == 0)
                return false;
        } else {
            if (cTrail != 0)
                return false;
            if (ch & 0x80) {
                if ((ch & 0xe0) == 0xc0)
                    cTrail = 1;
                else if ((ch & 0xf0) == 0xe0)
                    cTrail = 2;
                else if ((ch & 0xf8) == 0xf0)
                    cTrail = 3;
                else
                    return false;
            }
        }
    }
    return cTrail == 0;
}
