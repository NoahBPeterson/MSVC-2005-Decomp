// link.exe bufio.obj: buffered and memory-mapped file I/O (FileOpen/FileClose/FileSeek back ends), the cache of
// closed files, the 4 KB buffer pool with its LRU list, and a few small helpers (tmp file name, MD5 of a mapping,
// PvAllocZ/PvRealloc). 41 functions at 0x413e50..0x415f30. First draft from the disassembly and Ghidra's C.
// Build: see bufio.md.
/* local declarations: to merge into the shared headers */

// link.h's FI is a partial guess (and its prototypes mention it); rename it for the include so that this module
// can use the full record without touching the header. Merge: replace link.h's FI by the one below.
#define FI LINKH_FI
#define rgpfi LINKH_rgpfi
#include "link.h"
#undef FI
#undef rgpfi
#include <wincrypt.h>
#include <sys/stat.h>

struct BUF;

struct FI {                     // one file slot (0x28 bytes); rgpfi[fd] indexes them by file number
    const wchar_t* szFileName;  // 0x00
    unsigned int flags;         // 0x04 1 read, 2 write, 4 closed (cached), 8 mapped, 0x10 truncate, 0x20 delete on close,
                                //      0x40 remote (FlushViewOfFile before unmap)
    int fd;                     // 0x08 index into rgpfi
    long cbFile;                // 0x0c current file length
    union {
        int fdOs;               // 0x10 buffered: CRT file handle
        HANDLE hFile;           //      mapped: Win32 handle
    };
    union {
        BUF** rgpbuf;           // 0x14 buffered: per 4 KB page: BUF*, 1 = on disk, 0 = never written
        unsigned char* pbMap;   //      mapped: base of the view
    };
    long cbMapView;             // 0x18 buffered: size estimate; mapped: size of the view
    union {
        long cbTable;           // 0x1c buffered: bytes covered by rgpbuf
        long ibCur;             //      mapped: file position
    };
    union {
        BUF* pbufCur;           // 0x20 buffered: current buffer
        void* pvHint;           //      mapped: preferred base address (nonzero: a failed extension returns -1)
    };
    FI* pfiNext;                // 0x24 next in whichever list the slot is on
};

struct BUF {                    // one 4 KB page buffer (0x1028 bytes)
    int fd;                     // 0x00 owner (rgpfi index); -1 free
    long ibBase;                // 0x04 file offset of the page
    long ibEnd;                 // 0x08 ibBase + 0x1000
    long ibCur;                 // 0x0c current offset
    long ibHigh;                // 0x10 highest offset written/valid
    unsigned int flags;         // 0x14 1 active, 2 dirty, 4 read from disk, 8 needs read, 0x10 current of its file
    unsigned char rgb[0x1000];  // 0x18
    unsigned char* pbCur;       // 0x1018 rgb + (ibCur - ibBase)
    BUF* pbufNext;              // 0x101c active / free list
    BUF* pbufLruNext;           // 0x1020 towards older
    BUF* pbufLruPrev;           // 0x1024 towards newer
};

extern FI** rgpfi;                                      // 0x4a5898
extern bool fErr;                                       // 0x4a83c6
extern unsigned long hProv;                             // 0x4a5894
extern unsigned char rgbMD5DefFilename[16];             // 0x4a6210
void __stdcall OnExitCleanup(void);                     // 0x493590 shared.obj


// prototypes of this module's functions that take FI/BUF (link.h's copies mention its own partial FI)
int __stdcall BufferedCloseHard(FI*);
int __stdcall MappedCloseHard(FI*);
void __stdcall CloseSoft(FI*);
int __stdcall MappedOpen(FI*, long, bool, unsigned long*, unsigned long);
int __stdcall BufferedOpen(FI*, int, int, bool);
long __stdcall BufferedSeek(FI*, long, int);
bool __stdcall ExtendMapView(FI*, unsigned long, unsigned long*);
bool __stdcall FMapPfi(FI*, bool, unsigned long*);
bool __stdcall FIsRemoteFile(FI*);
void __stdcall ReadpbufCur(FI*);
void __stdcall SlidePbufCur(FI*);
void __stdcall FlushBuffer(BUF*);
bool __stdcall FDeactivateBuf(BUF*);
BUF* __stdcall PbufAlloc(FI*, long);
void __stdcall MoveToHeadLRU(BUF*);
void __stdcall GrowMapTable(FI*);
void* __stdcall PvRealloc(void*, unsigned int);

// file-local state (addresses in the original: 0x4a589c..0x4a58d0, 0x4b2af8, 0x4b2f54)
static FI* pfiClosedTail;       // 0x4a589c last closed (cached) file
static FI* pfiClosedHead;       // 0x4a58a0 oldest closed file (evicted first)
static FI* pfiOpen;             // 0x4a58a4 open files
static FI* pfiFree;             // 0x4a58a8 unused slots
static int cClosedMax = 14;     // 0x4a58ac
static int cClosed;             // 0x4a58b0 closed files cached
static int cfiTotal;            // 0x4a58b4
static int cReads;              // 0x4a58b8
static BUF* pbufActive;         // 0x4a58bc
static BUF* pbufFree;           // 0x4a58c0
static BUF* pbufLRU;            // 0x4a58c4 least recently used
static BUF* pbufMRU;            // 0x4a58c8 most recently used
static FI* rgpfiTemp[16];       // 0x4a58d0 mapped files that must be deleted on a bad exit
static bool fBufInit;           // 0x4b2f54
unsigned long cbMapHint;        // 0x4b2af8

// the list manipulations the original has inline in several places
static __forceinline void UnlinkOpen(FI* pfi)
{
    if (pfi == pfiOpen) {
        pfiOpen = pfiOpen->pfiNext;
    } else {
        FI* pfiPrev = pfiOpen;
        for (FI* p = pfiPrev->pfiNext; p != NULL; p = p->pfiNext) {
            if (pfi == p) {
                pfiPrev->pfiNext = p->pfiNext;
                break;
            }
            pfiPrev = p;
        }
    }
}

static __forceinline void UnlinkClosed(FI* pfi)
{
    if (pfi == pfiClosedHead) {
        pfiClosedHead = pfiClosedHead->pfiNext;
        if (pfiClosedTail == pfi)
            pfiClosedTail = NULL;
    } else {
        FI* pfiPrev = pfiClosedHead;
        for (FI* p = pfiPrev->pfiNext; p != NULL; p = p->pfiNext) {
            if (pfi == p) {
                pfiPrev->pfiNext = p->pfiNext;
                break;
            }
            pfiPrev = p;
        }
        if (pfiClosedTail == pfi)
            pfiClosedTail = pfiPrev;
    }
}

static __forceinline void PushFree(FI* pfi)
{
    if (pfiFree == NULL) {
        pfiFree = pfi;
        pfi->pfiNext = NULL;
    } else {
        pfi->pfiNext = pfiFree;
        pfiFree = pfi;
    }
}

// 0x413e50 regs: ebx (both arguments unused: every caller passes constants)
void __stdcall FileInit(unsigned long, unsigned long)
{
    rgpfi = (FI**)PvAllocZInl(16 * sizeof(FI*));
    for (unsigned int i = 0; i < 16; i++) {
        FI* pfi = (FI*)PvAllocZInl(sizeof(FI));
        cfiTotal++;
        pfi->fd = i;
        if (pfiFree != NULL)
            pfi->pfiNext = pfiFree;
        pfiFree = pfi;
        rgpfi[i] = pfi;
    }
    cClosedMax = 14;
    for (int i = 0; i < 16; i++)
        rgpfiTemp[i] = NULL;
}

// 0x413f30
void __stdcall BufferedIOInit(void)
{
    if (!fBufInit) {
        fBufInit = true;
        for (unsigned int i = 0; i < 0x1e; i++) {
            BUF* pbuf = (BUF*)PvAllocZInl(sizeof(BUF));
            pbuf->fd = -1;
            if (pbufFree != NULL)
                pbuf->pbufNext = pbufFree;
            pbufFree = pbuf;
        }
    }
}

// 0x413fa0 regs: ebx=pfi
void __stdcall GrowMapTable(FI* pfi)
{
    int c = pfi->cbTable / 0x1000;
    pfi->rgpbuf = (BUF**)PvRealloc(pfi->rgpbuf, c * 8);
    memset((char*)pfi->rgpbuf + c * 4, 0, c * 4);
    pfi->cbTable = c << 13;
}

// 0x414030
FI* __stdcall PfiAlloc(void)
{
    FI* pfiOld = pfiClosedHead;
    if (pfiFree == NULL) {
        cClosed--;
        if (pfiClosedTail == pfiClosedHead)
            pfiClosedTail = NULL;
        pfiFree = pfiClosedHead;
        pfiClosedHead = pfiClosedHead->pfiNext;
        pfiOld->pfiNext = NULL;
        if (!(pfiOld->flags & 8))
            BufferedCloseHard(pfiOld);
        else
            MappedCloseHard(pfiOld);
    }
    FI* pfi = pfiFree;
    if (pfiOpen == NULL) {
        pfiOpen = pfi;
        pfiFree = pfi->pfiNext;
        pfi->pfiNext = NULL;
        return pfi;
    }
    pfiFree = pfi->pfiNext;
    pfi->pfiNext = pfiOpen;
    pfiOpen = pfi;
    return pfi;
}

// 0x4140c0 regs: ecx=sz
FI* __stdcall PfiClosedCached(const wchar_t* sz)
{
    if (sz == NULL)
        return NULL;
    for (FI* pfi = pfiClosedHead; pfi != NULL; pfi = pfi->pfiNext) {
        if (wcscmp(pfi->szFileName, sz) == 0) {
            cClosed--;
            UnlinkClosed(pfi);
            if (pfiOpen == NULL) {
                pfiOpen = pfi;
                pfi->flags &= ~4;
                pfi->pfiNext = NULL;
                return pfi;
            }
            pfi->pfiNext = pfiOpen;
            pfiOpen = pfi;
            pfi->flags &= ~4;
            return pfi;
        }
    }
    return NULL;
}

// 0x4141b0 regs: eax=sz (pmode unused)
FI* __stdcall LookupCachedFiles(const wchar_t* sz, int oflag, int pmode, bool* pfNew)
{
    FI* pfi = PfiClosedCached(sz);
    if (pfi == NULL) {
        pfi = PfiAlloc();
        *pfNew = true;
        if (sz == NULL)
            pfi->szFileName = NULL;
        else
            pfi->szFileName = SzDup(sz);
        pfi->flags = 0;
        pfi->cbFile = 0;
        pfi->fdOs = 0;
        pfi->rgpbuf = NULL;
        pfi->cbMapView = 0;
        pfi->ibCur = 0;
        pfi->pvHint = NULL;
        if ((oflag & 0xf) == 0 || (oflag & 2) != 0)
            pfi->flags = 1;
        if ((oflag & 3) != 0)
            pfi->flags |= 2;
        if ((oflag & 0x100) != 0)
            pfi->flags |= 0x10;
        if ((oflag & 0x40) != 0)
            pfi->flags |= 0x20;
    }
    return pfi;
}

// 0x414230 regs: edi=sz
int __stdcall FileOpen(const wchar_t* sz, int oflag, int pmode, unsigned long cbInit)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    bool fNew = false;
    FI* pfi = LookupCachedFiles(sz, oflag, pmode, &fNew);
    if (fNew || (pfi->flags & 8) != 0) {
        unsigned long dwErr;
        int r = MappedOpen(pfi, oflag, fNew, &dwErr, cbInit);
        if (r != -1 || (!fNew && (pfi->flags & 8) != 0))
            return pfi->fd;
    }
    BufferedIOInit();
    BufferedOpen(pfi, oflag, pmode, fNew);
    return pfi->fd;
}

// 0x4142b0 regs: eax=a ecx=b: a * 2^k, the first above b
unsigned long __stdcall RoundUpToNextPowerOf2(unsigned long a, unsigned long b)
{
    while (a <= b)
        a *= 2;
    return a;
}

// 0x4142c0 regs: eax=oflag ebx=ppv (sz is always szIncrDbFilename; pcb unused)
int __stdcall FileOpenMapped(const wchar_t* sz, int oflag, int pmode, void** ppv, unsigned int* pcb, unsigned long* pdwErr)
{
    bool fNew = false;
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = LookupCachedFiles(szIncrDbFilename, oflag, pmode, &fNew);
    pfi->pvHint = *ppv;
    pfi->cbFile = cbMapHint;
    if ((oflag & 0x100) == 0) {
        unsigned long cb;
        if (cbMapHint < 0x400000)
            cb = 0x400000;
        else
            cb = RoundUpToNextPowerOf2(0x800000, cbMapHint);
        pfi->cbMapView = cb;
    } else {
        pfi->cbMapView = 0x400000;
    }
    if (MappedOpen(pfi, oflag, fNew, pdwErr, 0) != -1) {
        cbMapHint = pfi->cbMapView;
        if ((oflag & 0x100) == 0)
            cbMapHint -= pfi->cbFile;
        pfi->pvHint = pfi->pbMap;
        *ppv = pfi->pbMap;
        return pfi->fd;
    }
    UnlinkOpen(pfi);
    PushFree(pfi);
    if (pfi->szFileName != NULL) {
        int fRedir = 0;
        void* pvOld;
        if (pfnWow64DisableWow64FsRedirection != NULL)
            fRedir = pfnWow64DisableWow64FsRedirection(&pvOld);
        if (_waccess((const wchar_t*)pfi->szFileName, 0) == 0)
            _wunlink((const wchar_t*)pfi->szFileName);
        if (fRedir != 0)
            pfnWow64RevertWow64FsRedirection(pvOld);
        HeapFree(Heap::hheap, 0, (void*)pfi->szFileName);
    }
    return -1;
}

// 0x414420 regs: eax=oflag esi=pfi
int __stdcall BufferedOpen(FI* pfi, int oflag, int pmode, bool fNew)
{
    if (fNew) {
        int fRedir = 0;
        void* pvOld;
        if (pfnWow64DisableWow64FsRedirection != NULL)
            fRedir = pfnWow64DisableWow64FsRedirection(&pvOld);
        errno_t err = _wsopen_s(&pfi->fdOs, pfi->szFileName, oflag, (oflag & 3) != 0 ? _SH_DENYRW : _SH_DENYWR, pmode);
        if (fRedir != 0)
            pfnWow64RevertWow64FsRedirection(pvOld);
        if (err != 0) {
            pfi->fdOs = -1;
            UnlinkOpen(pfi);
            cfiTotal--;
            if (*__doserrno() == ERROR_DISK_FULL)
                Fatal(pfi->szFileName, 0x49c);
            Fatal(NULL, 0x450, pfi->szFileName);
        }
        pfi->cbFile = 0;
        unsigned int flags = pfi->flags;
        if ((flags & 2) == 0 || ((flags & 3) != 0 && (flags & 0x10) == 0)) {
            struct _stat64i32 st;
            if (_wstat64i32(pfi->szFileName, &st) == -1)
                Fatal(NULL, 0x450, pfi->szFileName);
            if (st.st_size == 0)
                Fatal(pfi->szFileName, 0x470);
            pfi->cbMapView = st.st_size;
            pfi->cbFile = st.st_size;
        } else {
            pfi->cbMapView = 0x400000;
        }
        unsigned int cpg = ((unsigned int)pfi->cbMapView + 0x1000) >> 12;
        pfi->cbTable = cpg << 12;
        if (cpg > 0x3ffffffe || (pfi->rgpbuf = (BUF**)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cpg * 4)) == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if ((~(pfi->flags >> 4) & pfi->flags & 1) != 0) {
            for (unsigned int i = 0; i < cpg; i++)
                pfi->rgpbuf[i] = (BUF*)1;
        }
    }
    BufferedSeek(pfi, 0, SEEK_SET);
    return 0;
}

// 0x4145d0
int __stdcall FileClose(int fd, bool fHard)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (fHard || (pfi->flags & 2) != 0) {
        UnlinkOpen(pfi);
        PushFree(pfi);
        if ((pfi->flags & 8) != 0)
            return MappedCloseHard(pfi);
        return BufferedCloseHard(pfi);
    }
    cClosed++;
    UnlinkOpen(pfi);
    if (pfiClosedHead == NULL) {
        pfiClosedHead = pfi;
        pfi->pfiNext = NULL;
        pfiClosedTail = pfi;
        CloseSoft(pfi);
        return 0;
    }
    pfi->pfiNext = NULL;
    pfiClosedTail->pfiNext = pfi;
    pfiClosedTail = pfi;
    CloseSoft(pfi);
    return 0;
}

// 0x4146f0 regs: eax=pfi
int __stdcall BufferedCloseHard(FI* pfi)
{
    BUF* pbuf = pbufActive;
    while (pbuf != NULL) {
        BUF* pbufNext = pbuf->pbufNext;
        if (pbuf->fd == pfi->fd) {
            if (pbuf == pfi->pbufCur)
                pfi->pbufCur->flags &= ~0x10;
            FDeactivateBuf(pbuf);
        }
        pbuf = pbufNext;
    }
    int r = _close(pfi->fdOs);
    if (r == -1)
        Fatal(NULL, 0x451, pfi->szFileName);
    HeapFree(Heap::hheap, 0, (void*)pfi->szFileName);
    if (pfi->rgpbuf != NULL)
        HeapFree(Heap::hheap, 0, pfi->rgpbuf);
    return r;
}

// 0x414780 regs: eax=pfi
void __stdcall CloseSoft(FI* pfi)
{
    pfi->flags |= 4;
    if ((pfi->flags & 8) == 0) {
        pfi->pbufCur->flags &= ~0x10;
        pfi->pbufCur = NULL;
    }
    FI* pfiOld = pfiClosedHead;
    if (cClosed == cClosedMax) {
        cClosed--;
        if (pfiClosedTail == pfiClosedHead)
            pfiClosedTail = NULL;
        if (pfiFree == NULL) {
            pfiFree = pfiClosedHead;
            pfiClosedHead = pfiClosedHead->pfiNext;
            pfiOld->pfiNext = NULL;
        } else {
            pfiClosedHead = pfiClosedHead->pfiNext;
            pfiOld->pfiNext = pfiFree;
            pfiFree = pfiOld;
        }
        if ((pfiOld->flags & 8) == 0) {
            BufferedCloseHard(pfiOld);
            return;
        }
        MappedCloseHard(pfiOld);
    }
}

// 0x414800
void __stdcall FileCloseAll(void)
{
    FI* pfi = pfiOpen;
    while (pfi != NULL) {
        FI* pfiNext = pfi->pfiNext;
        UnlinkOpen(pfi);
        PushFree(pfi);
        if ((pfi->flags & 8) == 0)
            BufferedCloseHard(pfi);
        else
            MappedCloseHard(pfi);
        pfi = pfiNext;
    }
    pfi = pfiClosedHead;
    while (pfi != NULL) {
        cClosed--;
        FI* pfiNext = pfi->pfiNext;
        UnlinkClosed(pfi);
        PushFree(pfi);
        if ((pfi->flags & 8) == 0)
            BufferedCloseHard(pfi);
        else
            MappedCloseHard(pfi);
        pfi = pfiNext;
    }
}

// 0x414930 regs: eax=pbuf
void __stdcall FlushBuffer(BUF* pbuf)
{
    FI* pfi = rgpfi[pbuf->fd];
    if ((pbuf->flags & 2) == 0) {
        if ((pbuf->flags & 4) != 0)
            pfi->rgpbuf[pbuf->ibBase >> 12] = (BUF*)1;
        else
            pfi->rgpbuf[pbuf->ibBase >> 12] = NULL;
        return;
    }
    unsigned int cb = pbuf->ibHigh - pbuf->ibBase;
    if (_lseek(pfi->fdOs, pbuf->ibBase, SEEK_SET) == -1)
        Fatal(pfi->szFileName, 0x452, pbuf->ibBase);
    if ((unsigned int)_write(pfi->fdOs, pbuf->rgb, cb) == cb) {
        pfi->rgpbuf[pbuf->ibBase >> 12] = (BUF*)1;
        if ((pfi->flags & 2) != 0 && pfi->cbFile < pbuf->ibHigh)
            pfi->cbFile = pbuf->ibHigh;
        return;
    }
    if (*__doserrno() == ERROR_DISK_FULL)
        Fatal(pfi->szFileName, 0x49c);
    Fatal(pfi->szFileName, 0x454, _tell(pfi->fdOs));
}

// 0x414a20 regs: eax=origin ecx=ib edx=pfi
long __stdcall BufferedSeek(FI* pfi, long ib, int origin)
{
    if (origin != 0) {
        if (origin == 1) {
            ib = pfi->pbufCur->ibCur + ib;
        } else {
            long cb = pfi->cbFile;
            if ((pfi->flags & 2) != 0) {
                unsigned int u = (unsigned int)pfi->rgpbuf[cb >> 12];
                if (u > 1 && cb <= ((BUF*)u)->ibHigh)
                    cb = ((BUF*)u)->ibHigh;
            }
            ib = cb + ib;
        }
    }
    while (pfi->cbTable <= ib)
        GrowMapTable(pfi);
    BUF* pbuf = pfi->rgpbuf[ib >> 12];
    if (pfi->pbufCur != NULL) {
        pfi->pbufCur->flags &= ~0x10;
        pfi->pbufCur = NULL;
    }
    if ((unsigned int)pbuf < 2) {
        pfi->pbufCur = PbufAlloc(pfi, ib);
        pfi->pbufCur->flags |= 0x10;
        if ((unsigned int)pbuf == 1) {
            ReadpbufCur(pfi);
            cReads++;
            pfi->pbufCur->flags |= 4;
        }
    } else {
        pfi->pbufCur = pbuf;
        pbuf->flags |= 0x10;
    }
    pfi->pbufCur->ibCur = ib;
    BUF* pb = pfi->pbufCur;
    pb->pbCur = pb->rgb + (ib - pb->ibBase);
    if ((pfi->flags & 2) != 0) {
        if (pfi->pbufCur->ibHigh < pfi->pbufCur->ibCur)
            pfi->pbufCur->ibHigh = pfi->pbufCur->ibCur;
    }
    MoveToHeadLRU(pfi->pbufCur);
    return ib;
}

// 0x414b00
bool __stdcall FIsRemoteFile(FI* pfi)
{
    wchar_t szFull[MAX_PATH];
    wchar_t szDrive[4];
    _wfullpath(szFull, pfi->szFileName, MAX_PATH);
    if (szFull[0] == L'\\' && szFull[1] == L'\\')
        return true;
    _wsplitpath_s(szFull, szDrive, 4, NULL, 0, NULL, 0, NULL, 0);
    wcscat_s(szDrive, 4, L"\\");
    UINT type = GetDriveTypeW(szDrive);
    if (type != DRIVE_REMOTE && type != DRIVE_UNKNOWN)
        return false;
    return true;
}

// 0x414be0
long __stdcall FileLength(int fd)
{
    long ibCur = FileSeek(fd, 0, SEEK_CUR);
    long cb = FileSeek(fd, 0, SEEK_END);
    if (cb != ibCur)
        FileSeek(fd, ibCur, SEEK_SET);
    return cb;
}

// 0x414d00 regs: eax=pv edi=pfi
unsigned long __stdcall BufferedRead(FI* pfi, void* pv, unsigned long cb)
{
    if ((long)(cb + pfi->pbufCur->ibCur) > pfi->cbTable)
        Fatal(pfi->szFileName, 0x453, cb + pfi->pbufCur->ibCur);
    unsigned long cbLeft = cb;
    while (cbLeft != 0) {
        if ((pfi->pbufCur->flags & 8) != 0)
            ReadpbufCur(pfi);
        unsigned long n = cbLeft;
        if (pfi->pbufCur->ibEnd - pfi->pbufCur->ibCur <= (long)cbLeft)
            n = pfi->pbufCur->ibEnd - pfi->pbufCur->ibCur;
        memcpy(pv, pfi->pbufCur->pbCur, n);
        pfi->pbufCur->ibCur += n;
        pfi->pbufCur->pbCur += n;
        if (pfi->pbufCur->ibCur == pfi->pbufCur->ibEnd)
            SlidePbufCur(pfi);
        pv = (char*)pv + n;
        cbLeft -= n;
    }
    return cb;
}

// 0x414db0 regs: eax=pfi
unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb)
{
    if (cb == 0)
        return 0;
    while (pfi->cbTable <= (long)(pfi->pbufCur->ibCur + cb))
        GrowMapTable(pfi);
    pfi->pbufCur->flags |= 2;
    unsigned long cbLeft = cb;
    do {
        unsigned long n = cbLeft;
        if (pfi->pbufCur->ibEnd - pfi->pbufCur->ibCur <= (long)cbLeft)
            n = pfi->pbufCur->ibEnd - pfi->pbufCur->ibCur;
        memcpy(pfi->pbufCur->pbCur, pv, n);
        pfi->pbufCur->ibCur += n;
        pfi->pbufCur->pbCur += n;
        if (pfi->pbufCur->ibHigh < pfi->pbufCur->ibCur)
            pfi->pbufCur->ibHigh = pfi->pbufCur->ibCur;
        if (pfi->pbufCur->ibCur == pfi->pbufCur->ibEnd)
            SlidePbufCur(pfi);
        if (cbLeft != 0)
            pfi->pbufCur->flags |= 2;
        cbLeft -= n;
        pv = (const char*)pv + n;
    } while (cbLeft != 0);
    return cb;
}

// 0x414e80 regs: eax=pfi
void __stdcall ReadpbufCur(FI* pfi)
{
    long r = _lseek(pfi->fdOs, pfi->pbufCur->ibBase, SEEK_SET);
    if (r == -1)
        Fatal(pfi->szFileName, 0x452, r);
    unsigned int cb = pfi->cbFile - pfi->pbufCur->ibBase;
    unsigned int cbRead = 0x1000;
    if ((int)cb < 0x1001)
        cbRead = cb;
    if ((unsigned int)_read(pfi->fdOs, pfi->pbufCur->rgb, cbRead) != cbRead)
        Fatal(pfi->szFileName, 0x453, _tell(pfi->fdOs));
    pfi->pbufCur->flags &= ~8;
}

// 0x414f00 regs: eax=pfi
void __stdcall SlidePbufCur(FI* pfi)
{
    BUF** rgpbuf = pfi->rgpbuf;
    int ipg = pfi->pbufCur->ibBase >> 12;
    BUF* pbufNext = rgpbuf[ipg + 1];
    if (pbufNext == NULL || pbufNext == (BUF*)1) {
        FlushBuffer(pfi->pbufCur);
        rgpbuf[ipg + 1] = pfi->pbufCur;
        pfi->pbufCur->ibBase += 0x1000;
        pfi->pbufCur->ibEnd += 0x1000;
        pfi->pbufCur->ibHigh = pfi->pbufCur->ibBase;
        if ((pfi->flags & 2) == 0)
            pfi->pbufCur->flags |= 8;
        if (pbufNext == (BUF*)1) {
            ReadpbufCur(pfi);
            cReads++;
            pfi->pbufCur->flags |= 4;
        }
    } else {
        pfi->pbufCur->flags &= ~0x10;
        FDeactivateBuf(pfi->pbufCur);
        pfi->pbufCur = rgpbuf[ipg + 1];
        pfi->pbufCur->flags |= 0x10;
    }
    pfi->pbufCur->ibCur = pfi->pbufCur->ibBase;
    pfi->pbufCur->pbCur = pfi->pbufCur->rgb;
}

// 0x414fa0 regs: eax=pbuf
void __stdcall MoveToHeadLRU(BUF* pbuf)
{
    BUF* p = pbufMRU;
    if (p != NULL) {
        do {
            if (p == pbuf) {
                if (pbuf->pbufLruPrev == NULL)
                    pbufMRU = pbuf->pbufLruNext;
                else
                    pbuf->pbufLruPrev->pbufLruNext = pbuf->pbufLruNext;
                if (pbuf->pbufLruNext == NULL)
                    pbufLRU = pbuf->pbufLruPrev;
                else
                    pbuf->pbufLruNext->pbufLruPrev = pbuf->pbufLruPrev;
                break;
            }
            p = p->pbufLruNext;
        } while (p != NULL);
        if (pbufMRU != NULL)
            goto link;
    }
    if (pbufLRU == NULL) {
        pbufLRU = pbuf;
        pbuf->pbufLruNext = NULL;
        pbuf->pbufLruPrev = NULL;
        pbufMRU = pbuf;
        return;
    }
link:
    pbuf->pbufLruNext = pbufMRU;
    pbuf->pbufLruPrev = NULL;
    pbufMRU->pbufLruPrev = pbuf;
    pbufMRU = pbuf;
}

// 0x415050 regs: edi
BUF* __stdcall PbufLRU(void)
{
    BUF* pbuf = pbufLRU;
    if (pbuf != NULL) {
        do {
            if ((pbuf->flags & 0x10) == 0)
                break;
            pbuf = pbuf->pbufLruPrev;
        } while (pbuf != NULL);
        if (pbuf != pbufLRU) {
            pbuf->pbufLruNext->pbufLruPrev = pbuf->pbufLruPrev;
            goto unlinkMru;
        }
    }
    pbufLRU = pbuf->pbufLruPrev;
unlinkMru:
    BUF* pbufMru = pbuf->pbufLruNext;
    if (pbuf != pbufMRU) {
        pbuf->pbufLruPrev->pbufLruNext = pbuf->pbufLruNext;
        pbufMru = pbufMRU;
    }
    pbufMRU = pbufMru;
    pbuf->pbufLruNext = NULL;
    pbuf->pbufLruPrev = NULL;
    return pbuf;
}

// 0x4150d0 regs: esi=pbuf
bool __stdcall FDeactivateBuf(BUF* pbuf)
{
    if (!fErr)
        FlushBuffer(pbuf);
    BUF* p = pbufActive;
    bool fHead = (p == pbuf);
    pbuf->flags = 0;
    pbuf->fd = -1;
    if (fHead) {
        pbufActive = p->pbufNext;
        pbuf->pbufNext = pbufFree;
        pbufFree = pbuf;
        return true;
    }
    BUF* pPrev = p;
    BUF* pCur = p->pbufNext;
    if (pCur != NULL) {
        while (pCur != pbuf) {
            pPrev = pCur;
            pCur = pCur->pbufNext;
            if (pCur == NULL) {
                pbuf->pbufNext = pbufFree;
                pbufFree = pbuf;
                return true;
            }
        }
        pPrev->pbufNext = pCur->pbufNext;
    }
    pbuf->pbufNext = pbufFree;
    pbufFree = pbuf;
    return true;
}

// 0x415170 regs: edi=ib
BUF* __stdcall PbufAlloc(FI* pfi, long ib)
{
    BUF* pbuf = pbufFree;
    if (pbuf == NULL) {
        pbuf = PbufLRU();
        FDeactivateBuf(pbuf);
    }
    BUF* pbufHead = pbufFree;
    int ipg = ib / 0x1000;
    long ibBase = ipg * 0x1000;
    pbuf->ibBase = ibBase;
    pbuf->ibHigh = ibBase;
    pbuf->ibEnd = ibBase + 0x1000;
    pbuf->ibCur = ib;
    pbuf->pbCur = pbuf->rgb + (ib - ibBase);
    if ((pfi->flags & 2) != 0)
        memset(pbuf->rgb, 0, 0x1000);
    else
        pbuf->flags |= 8;
    if (pbufHead != NULL) {
        pbufFree = pbuf->pbufNext;
        pbuf->flags |= 1;
        pbuf->fd = pfi->fd;
        pbuf->pbufNext = pbufActive;
        pbufActive = pbuf;
        pfi->rgpbuf[pbuf->ibBase >> 12] = pbuf;
    }
    return pbuf;
}

// 0x415230 regs: eax=oflag ecx=pfi
int __stdcall MappedOpen(FI* pfi, long oflag, bool fNew, unsigned long* pdwErr, unsigned long cbInit)
{
    if (!fNew) {
        pfi->ibCur = 0;
        if (pfi->cbMapView >= 0)
            return 0;
        if (ExtendMapView(pfi, pfi->ibCur, pdwErr))
            return 0;
        if (pfi->pvHint != NULL)
            return 0;
        if (*pdwErr != ERROR_DISK_FULL)
            Fatal(pfi->szFileName, 0x452, pfi->ibCur);
        Fatal(pfi->szFileName, 0x49c);
    }
    bool fRead = (oflag & 3) == 0;
    DWORD dwFlags = ((oflag & 0x40) != 0 ? 0x4000080 : 0) + 0x80;
    int fRedir = 0;
    void* pvOld;
    if (pfnWow64DisableWow64FsRedirection != NULL)
        fRedir = pfnWow64DisableWow64FsRedirection(&pvOld);
    DWORD dwAccess, dwShare, dwDisp;
    if (fRead) {
        dwAccess = GENERIC_READ;
        dwShare = FILE_SHARE_READ;
        dwDisp = OPEN_EXISTING;
        dwFlags = 0;
    } else {
        int i = 0;
        do {
            if (rgpfiTemp[i] == NULL) {
                rgpfiTemp[i] = pfi;
                break;
            }
            i++;
        } while (i < 16);
        dwAccess = GENERIC_READ | GENERIC_WRITE;
        dwShare = 0;
        dwDisp = 3 - ((oflag & 0x100) != 0);
    }
    pfi->hFile = CreateFileW(pfi->szFileName, dwAccess, dwShare, NULL, dwDisp, dwFlags, NULL);
    if (fRedir != 0)
        pfnWow64RevertWow64FsRedirection(pvOld);
    if (pfi->hFile == INVALID_HANDLE_VALUE) {
        DWORD dwLast = GetLastError();
        *pdwErr = dwLast;
        pfi->hFile = NULL;
        if (!fRead)
            return -1;
        if (dwLast != ERROR_PATH_NOT_FOUND && dwLast != ERROR_FILE_NOT_FOUND)
            return -1;
        UnlinkOpen(pfi);
        PushFree(pfi);
        Fatal(NULL, 0x49d, pfi->szFileName);
    }
    unsigned long cb;
    if ((oflag & 0x100) == 0) {
        cb = GetFileSize(pfi->hFile, NULL);
        if (cb == 0xffffffff)
            Fatal(NULL, 0x450, pfi->szFileName);
    } else {
        cb = 0;
    }
    pfi->cbFile = cb;
    if (!fRead) {
        if (cbInit == 0)
            cbInit = 0x100000;
        if (pfi->cbMapView != 0)
            goto map;
        if (cb < cbInit)
            cb = cbInit;
    }
    pfi->cbMapView = cb;
map:
    if (!FMapPfi(pfi, false, pdwErr))
        return -1;
    pfi->flags |= 8;
    if ((pfi->flags & 2) != 0 && FIsRemoteFile(pfi)) {
        pfi->flags |= 0x40;
        return 0;
    }
    return 0;
}

// 0x415460 regs: eax=origin ecx=ib esi=pfi edi=pdwErr
long __stdcall MappedSeek(FI* pfi, long ib, int origin, unsigned long* pdwErr)
{
    if (origin == 0)
        pfi->ibCur = ib;
    else if (origin == 1)
        pfi->ibCur = pfi->ibCur + ib;
    else if (origin == 2)
        pfi->ibCur = pfi->cbFile + ib;
    if (pfi->cbMapView < pfi->ibCur) {
        if (!ExtendMapView(pfi, ib, pdwErr)) {
            if (pfi->pvHint != NULL)
                return -1;
            if (*pdwErr == ERROR_DISK_FULL)
                Fatal(pfi->szFileName, 0x49c);
            Fatal(pfi->szFileName, 0x452, pfi->ibCur);
        }
    }
    return pfi->ibCur;
}

// 0x4154d0 regs: esi=pfi edi=cb
unsigned long __stdcall MappedRead(FI* pfi, void* pv, unsigned long cb)
{
    if (pfi->cbMapView - pfi->ibCur < (long)cb) {
        if ((pfi->flags & 2) == 0)
            Fatal(pfi->szFileName, 0x453, pfi->cbMapView);
        unsigned long dwErr;
        if (!ExtendMapView(pfi, pfi->ibCur + cb, &dwErr))
            Fatal(pfi->szFileName, 0x452, pfi->ibCur + cb);
    }
    memcpy(pv, pfi->pbMap + pfi->ibCur, cb);
    pfi->ibCur += cb;
    return cb;
}

// 0x415550 regs: esi=pfi edi=cb
unsigned long __stdcall MappedWrite(FI* pfi, const void* pv, unsigned long cb)
{
    if (pfi->cbMapView - pfi->ibCur < (long)cb) {
        unsigned long dwErr;
        if (!ExtendMapView(pfi, pfi->ibCur + cb, &dwErr))
            Fatal(pfi->szFileName, 0x452, pfi->ibCur + cb);
    }
    long ibEnd = pfi->ibCur + cb;
    if (pfi->cbFile < ibEnd)
        pfi->cbFile = ibEnd;
    memcpy(pfi->pbMap + pfi->ibCur, pv, cb);
    pfi->ibCur += cb;
    return cb;
}

// 0x4155c0
int __stdcall MappedCloseHard(FI* pfi)
{
    if (pfi->hFile == NULL)
        return 1;
    if ((pfi->flags & 0x40) != 0) {
        if (!FlushViewOfFile(pfi->pbMap, 0))
            Fatal(NULL, 0x451, pfi->szFileName);
    }
    if (!UnmapViewOfFile(pfi->pbMap))
        Fatal(NULL, 0x451, pfi->szFileName);
    if ((pfi->flags & 2) != 0) {
        if (SetFilePointer(pfi->hFile, pfi->cbFile, NULL, FILE_BEGIN) != (DWORD)pfi->cbFile || !SetEndOfFile(pfi->hFile))
            Fatal(NULL, 0x451, pfi->szFileName);
    }
    BOOL f = CloseHandle(pfi->hFile);
    if (!f)
        Fatal(NULL, 0x451, pfi->szFileName);
    for (unsigned int i = 0; i < 16; i++) {
        if (pfi == rgpfiTemp[i])
            rgpfiTemp[i] = NULL;
    }
    if (pfi->szFileName != NULL)
        HeapFree(Heap::hheap, 0, (void*)pfi->szFileName);
    return f;
}

// 0x4156c0 regs: eax=cb ecx=pfi
bool __stdcall ExtendMapView(FI* pfi, unsigned long cb, unsigned long* pdwErr)
{
    if ((pfi->flags & 0x40) != 0 && !FlushViewOfFile(pfi->pbMap, 0))
        return false;
    if (!UnmapViewOfFile(pfi->pbMap)) {
        *pdwErr = GetLastError();
        CloseHandle(pfi->hFile);
        pfi->hFile = NULL;
        return false;
    }
    long cbOld = pfi->cbMapView;
    long cbNew = cbOld * 2;
    if (cbNew < (long)cb)
        cbNew = cb;
    pfi->cbMapView = cbNew;
    bool fWrite = (pfi->flags & 2) != 0;
    HANDLE hMap;
    if ((!fWrite || (SetFilePointer(pfi->hFile, cbNew, NULL, FILE_BEGIN) == (DWORD)pfi->cbMapView && SetEndOfFile(pfi->hFile))) &&
        (hMap = CreateFileMappingW(pfi->hFile, NULL, fWrite ? PAGE_READWRITE : PAGE_READONLY, 0, pfi->cbMapView, NULL)) != NULL) {
        if ((pfi->flags & 0x20) != 0)
            pfi->pvHint = NULL;
        void* pvBase = pfi->pvHint;
        if (pvBase == NULL && (pvBase = VirtualAlloc(NULL, pfi->cbMapView, MEM_RESERVE | MEM_TOP_DOWN, PAGE_READWRITE)) != NULL)
            VirtualFree(pvBase, 0, MEM_RELEASE);
        pfi->pbMap = (unsigned char*)MapViewOfFileEx(hMap, ((pfi->flags & 2) != 0 ? 0xf001b : 0) + 4, 0, 0, pfi->cbMapView, pvBase);
        if (pfi->pbMap == NULL)
            *pdwErr = GetLastError();
        if (pfi->pbMap == NULL) {
            CloseHandle(hMap);
            CloseHandle(pfi->hFile);
            pfi->hFile = NULL;
        } else {
            if (CloseHandle(hMap))
                return true;
            *pdwErr = GetLastError();
        }
    } else {
        DWORD dwLast = GetLastError();
        HANDLE h = pfi->hFile;
        *pdwErr = dwLast;
        CloseHandle(h);
        pfi->hFile = NULL;
    }
    pfi->cbMapView = cbOld;
    if (FMapPfi(pfi, false, pdwErr))
        return false;
    Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
}

// 0x415860 regs: esi=pfi
bool __stdcall FMapPfi(FI* pfi, bool fExtend, unsigned long* pdwErr)
{
    if ((pfi->flags & 2) != 0 && fExtend) {
        if (SetFilePointer(pfi->hFile, pfi->cbMapView, NULL, FILE_BEGIN) != (DWORD)pfi->cbMapView || !SetEndOfFile(pfi->hFile)) {
            DWORD dwLast = GetLastError();
            HANDLE h = pfi->hFile;
            *pdwErr = dwLast;
            CloseHandle(h);
            pfi->hFile = NULL;
            return false;
        }
    }
    HANDLE hMap = CreateFileMappingW(pfi->hFile, NULL, (pfi->flags & 2) != 0 ? PAGE_READWRITE : PAGE_READONLY, 0, pfi->cbMapView, NULL);
    if (hMap == NULL) {
        DWORD dwLast = GetLastError();
        HANDLE h = pfi->hFile;
        *pdwErr = dwLast;
        CloseHandle(h);
        pfi->hFile = NULL;
        return false;
    }
    if ((pfi->flags & 0x20) != 0)
        pfi->pvHint = NULL;
    void* pvBase = pfi->pvHint;
    if (pvBase == NULL) {
        pvBase = VirtualAlloc(NULL, pfi->cbMapView, MEM_RESERVE | MEM_TOP_DOWN, PAGE_READWRITE);
        if (pvBase != NULL)
            VirtualFree(pvBase, 0, MEM_RELEASE);
    }
    pfi->pbMap = (unsigned char*)MapViewOfFileEx(hMap, ((pfi->flags & 2) != 0 ? 0xf001b : 0) + 4, 0, 0, pfi->cbMapView, pvBase);
    if (pfi->pbMap == NULL)
        *pdwErr = GetLastError();
    if (pfi->pbMap == NULL) {
        CloseHandle(hMap);
        CloseHandle(pfi->hFile);
        pfi->hFile = NULL;
        return false;
    }
    if (!CloseHandle(hMap)) {
        *pdwErr = GetLastError();
        return false;
    }
    return true;
}

// 0x4159b0 regs: ecx=pfi
void __stdcall MoveToFreeListPfi(FI* pfi)
{
    FI* p;
    for (p = pfiOpen; p != NULL; p = p->pfiNext) {
        if (p == pfi) {
            UnlinkOpen(pfi);
            PushFree(pfi);
            return;
        }
    }
    for (p = pfiClosedHead; p != NULL; p = p->pfiNext) {
        if (p == pfi)
            break;
    }
    if (p == NULL)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    cClosed--;
    UnlinkClosed(pfi);
    PushFree(pfi);
}

// 0x415a90
void __stdcall BadExitCleanup(void)
{
    if (fINCR) {
        FreeHeap();
        if (_waccess(szIncrDbFilename, 0) == 0)
            _wunlink(szIncrDbFilename);
    }
    for (int i = 0; i < 16; i++) {
        FI* pfi = rgpfiTemp[i];
        if (pfi != NULL) {
            MoveToFreeListPfi(pfi);
            if ((pfi->flags & 0x40) != 0) {
                if (!FlushViewOfFile(pfi->pbMap, 0))
                    Fatal(NULL, 0x451, pfi->szFileName);
            }
            if (!UnmapViewOfFile(pfi->pbMap))
                Fatal(NULL, 0x451, pfi->szFileName);
            if ((pfi->flags & 2) != 0) {
                if (SetFilePointer(pfi->hFile, 0, NULL, FILE_BEGIN) != 0 || !SetEndOfFile(pfi->hFile))
                    Fatal(NULL, 0x451, pfi->szFileName);
            }
            if (!CloseHandle(pfi->hFile))
                Fatal(NULL, 0x451, pfi->szFileName);
            if (!DeleteFileW(pfi->szFileName)) {
                if (GetLastError() != ERROR_FILE_NOT_FOUND)
                    Fatal(NULL, 0x455, pfi->szFileName);
            }
        }
    }
    OnExitCleanup();
    if (fPdb)
        DBG_ClosePDB(NULL);
    ExitProcess(1);
}

// 0x415c20 regs: ecx=fd edi=ib
unsigned char* __stdcall PbMappedRegion(int fd, unsigned long ib, unsigned long cb)
{
    FI* pfi = rgpfi[fd];
    if ((pfi->flags & 8) == 0)
        return NULL;
    if ((unsigned long)pfi->cbMapView < ib || (unsigned long)pfi->cbMapView - ib < cb) {
        unsigned long dwErr = 0;
        if (!ExtendMapView(pfi, ib + cb, &dwErr)) {
            if (dwErr == ERROR_DISK_FULL)
                Fatal(pfi->szFileName, 0x49c);
            Fatal(pfi->szFileName, 0x452, ib + cb);
        }
    }
    if ((unsigned long)pfi->cbFile < ib || (unsigned long)pfi->cbFile - ib < cb)
        pfi->cbFile = ib + cb;
    return pfi->pbMap + ib;
}

// 0x415cb0 regs: none (the argument is always the incremental database's handle)
void __stdcall FileCloseMap(int fd)
{
    FI* pfi = rgpfi[FileIncrDbHandle];
    pfi->cbFile = 0;
    pfi = rgpfi[FileIncrDbHandle];
    UnlinkOpen(pfi);
    PushFree(pfi);
    MappedCloseHard(rgpfi[FileIncrDbHandle]);
}

// 0x415d30 regs: none (output buffer in esi)
void __stdcall GetTmpFile(wchar_t* szOut, unsigned long cch)
{
    wchar_t szDir[MAX_PATH];
    if (GetTempPathW(MAX_PATH, szDir) != 0 && GetTempFileNameW(szDir, L"lnk", 0, szOut) != 0)
        return;
    Fatal(NULL, 0x450, L"TEMPFILE");
}

// 0x415da0 regs: ebx=cb (the output is always rgbMD5DefFilename)
bool __stdcall FComputeMD5Hash(void* hFile, long cb, unsigned char* pb)
{
    if (cb == 0) {
        memset(rgbMD5DefFilename, 0, sizeof rgbMD5DefFilename);
        return true;
    }
    if (hProv == 0) {
        if (!CryptAcquireContextW(&hProv, NULL, L"Microsoft Base Cryptographic Provider v1.0", PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
            return false;
    }
    HANDLE hMap = CreateFileMappingW(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
    if (hMap == NULL)
        return false;
    BYTE* pbView = (BYTE*)MapViewOfFileEx(hMap, FILE_MAP_READ, 0, 0, 0, NULL);
    CloseHandle(hMap);
    if (pbView != NULL) {
        HCRYPTHASH hHash;
        if (CryptCreateHash(hProv, CALG_MD5, 0, 0, &hHash)) {
            if (CryptHashData(hHash, pbView, cb, 0)) {
                DWORD cbHash = 16;
                if (CryptGetHashParam(hHash, HP_HASHVAL, rgbMD5DefFilename, &cbHash, 0)) {
                    CryptDestroyHash(hHash);
                    UnmapViewOfFile(pbView);
                    return true;
                }
            }
            CryptDestroyHash(hHash);
        }
        UnmapViewOfFile(pbView);
    }
    return false;
}

// 0x415ed0 regs: eax=cb
void* __stdcall PvAllocZ(unsigned int cb)
{
    void* pv = HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pv;
}

// 0x415ef0 regs: eax=cb ecx=pv
void* __stdcall PvRealloc(void* pv, unsigned int cb)
{
    void* pvNew;
    if (pv == NULL) {
        pvNew = HeapAlloc(Heap::hheap, 0, cb);
        if (pvNew == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else {
        pvNew = HeapReAlloc(Heap::hheap, 0, pv, cb);
        if (pvNew == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    }
    return pvNew;
}
