// image.obj (link.exe 0x456460-0x457e8f): the IMAGE object (the linker's in-memory description of the output and of
// the incremental database): IMAGE::Init, the .ilk file (name, validation, reading it back as an ILK heap), the
// full / incremental setup choice, FreeImage, and the managed-code (MSIL) symbol redirection (the __t2m@ thunks:
// ResolveManagedSymbols, WriteManagedSymbols) with a few Map<>/Array<> template instances. 30 functions.
// Status: image.md.
#include "link.h"
#include <sys/stat.h>
#include <wchar.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#pragma warning(disable: 4201)

/* local declarations: to merge into the shared headers */

// A field at a byte offset: `AT(0x10, unsigned long, cb)` is `unsigned long cb;` at +0x10. A record is a union of
// such members plus `_size`, so offsets and sizeof come out as in the original.
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;

struct SEC; struct GRP; struct CON; struct MOD; struct LIBS; struct LSL; struct LIB;
struct ARGUMENT_LIST;
struct TKMOD; struct WEAK_DEFAULT_;
class IMAGE;
template<class T> class Array;
template<class K, class V, class H> class Map;

struct EXTERNAL {                       // a symbol (>= 0x30 bytes)
    union {
        char _size[0x30];
        AT0(unsigned long, flags)       // 1 defined, 2 common, 0x20 abs, 0x40/0x80 weak/lazy, 0x100 referenced, 0x1000000 seen here
        AT(0x04, unsigned long, ibName) // [C 0x457475] offset of the name in the string table
        AT(0x08, unsigned long, ibValue)
        AT(0x0c, unsigned long, isec)   // -1 with flags&0x20: absolute
        AT(0x10, CON*, pcon)            // defining contribution
        AT(0x18, unsigned short, wType)
        AT(0x1a, unsigned char, fb1a)   // bit 0
        AT(0x24, EXTERNAL*, pextNext)   // next in the table's list
    };
    EXTERNAL* PextWeak(void);           // 0x496a40
};

struct CON {
    union {
        char _size[0x40];
        AT0(unsigned long, rva)
        AT(0x04, unsigned long, flags)  // 0x2000: selected (IMAGE fSelective)
        AT(0x10, MOD*, pmod)
    };
    MOD* PmodOrig(void) const;          // 0x4298f0 (unused here: AssignThunk2ManagedSymbol calls the string overload)
};

struct ST {                             // external symbol table (IMAGE::pst)
    union {
        char _size[0x30];
        AT0(char*, pchStrings)
        AT(0x04, unsigned long, cbStrings)
        AT(0x08, unsigned long, cbAlloc)
        AT(0x0c, HT*, pht)
        AT(0x20, EXTERNAL*, pextFirst)
        AT(0x24, EXTERNAL**, ppextTail)
    };
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ul);   // 0x495230
};

struct ILINKINFO { char _x[0x14]; };    // per-machine jump-table layout (incr.obj)

struct PEXTNODE { EXTERNAL* pext; PEXTNODE* pnext; };
struct SIG30 { char sz[30]; };
struct ILKVER { unsigned short w[6]; };
struct SWITCH { char _x[0xb8]; };       // the linker's switch values (IMAGE+0x148)
struct SWITCH_INFO { char _x[0x98]; };  // which switches were given (IMAGE+0x200, 0x34 bytes copied)

struct _stat64i32;

struct NAME_LIST;                       // lnkmain.obj's list of command-line arguments
struct ARGUMENT_LIST {
    union {
        char _size[0x28];
        AT(0x04, const wchar_t*, szName)
        AT(0x0c, ARGUMENT_LIST*, pargNext)
    };
};
struct NAME_LIST {
    ARGUMENT_LIST* pargFirst;           // 0x00
    ARGUMENT_LIST* pargLast;            // 0x04
    unsigned long c;                    // 0x08
};

// ---- Array<T> / ISet / Map<K,V,H>: link.exe's growable array and open-addressing hash map (all 4-byte elements) ----
template<class T> class Array {
public:
    T* rg;                              // 0x00
    unsigned int c;                     // 0x04 elements in use
    unsigned int cMax;                  // 0x08 allocated
    int setSize(unsigned int cNew);
};

class ISet : public Array<unsigned long> {   // a bit set: words in rg, c words in use
    int ensureRoomFor(unsigned int i);  // 0x422a00 (private)
    template<class K, class V, class H> friend class Map;
};

template<class K, class V, class H> class EnumMap {
public:
    EnumMap(Map<K, V, H>& m) : pmap(&m), i(-1) {}
    virtual int next(void);             // iterator over the used slots (tce.obj's instance)
    Map<K, V, H>* pmap;                 // 0x04
    int i;                              // 0x08 current slot
};

template<class K, class V, class H> class Map {
public:
    Array<K> keys;                      // 0x00
    Array<V> vals;                      // 0x0c
    ISet present;                       // 0x18 slots in use
    ISet deleted;                       // 0x24 slots once used
    unsigned int cEntries;              // 0x30
    Map() {
        keys.rg = (K*)PvAllocInl(sizeof(K)); keys.cMax = 1; keys.c = 1;
        vals.rg = (V*)PvAllocInl(sizeof(V)); vals.cMax = 1; vals.c = 1;
        present.rg = 0; present.c = 0; present.cMax = 0;
        deleted.rg = 0; deleted.c = 0; deleted.cMax = 0;
        cEntries = 0;
    }
    ~Map() {
        if (deleted.rg) HeapFree(Heap::hheap, 0, deleted.rg);
        if (present.rg) HeapFree(Heap::hheap, 0, present.rg);
        if (vals.rg) HeapFree(Heap::hheap, 0, vals.rg);
        if (keys.rg) HeapFree(Heap::hheap, 0, keys.rg);
    }
    int add(K k, V v);
    int transfer(K k, V* pv);
    void swap(Map<K, V, H>& other);
    void clear(void) {                  // ResetManagedTransitions' inline copy
        cEntries = 0;
        present.setSize(0);
        deleted.setSize(0);
        keys.setSize(1);
        vals.setSize(1);
    }
    int find(K k, unsigned int* pi) const;       // 0x494810 (shared.obj's instance)
protected:
    int grow(void);
};
template<class A, int B, int C> class LHashClass2 {};
template<class T> class HashClassCRC {};
struct TransInfo;

struct WEAK_DEFAULT { EXTERNAL* pextDefault; EXTERNAL* pextAlias; };

typedef Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > MapExtExt;

// ---- the string table's pool and the small objects Init allocates ----
template<int N> class POOL {
public:
    POOL(bool fHeap) : cbBlk(0x2000), fHeapAlloc(fHeap) { init(); pblkHead = 0; }
    char _pad0[0x0c];                   // 0x00 (init)
    unsigned long cbBlk;                // 0x0c block size
    bool fHeapAlloc;                    // 0x10 allocated from the ILK heap (fINCR)
    char _pad11[3];
    unsigned long pblkHead;             // 0x14
    void uninit(void);                  // 0x496c70
private:
    void init(void);                    // 0x496c10
    LTCG_ROOTS;
};

struct STRTAB {                         // IMAGE::pstrtab (0x28 bytes): the pool plus a unique-string table
    POOL<4> pool;                       // 0x00
    void* rgtbl;                        // 0x18
    unsigned long f1c;                  // 0x1c
    unsigned long f20;                  // 0x20
    bool fHeap;                         // 0x24
    STRTAB(bool f) : pool(f) { rgtbl = 0; f20 = 0; f1c = 0; fHeap = f; }
    static void* operator new(size_t cb) { return fINCR ? Malloc(cb) : PvAllocInl(cb); }
};

struct IMGAUX {                         // IMAGE::0x34c (0x40 bytes)
    unsigned long rg[15];
    unsigned short w3c;
    bool f3e;
    bool f3f;
    IMGAUX() { memset(rg, 0, sizeof(rg)); w3c = 0; f3e = true; f3f = false; }
    static void* operator new(size_t cb) {
        if (!fINCR)
            return PvAllocInl(cb);
        void* pv = Malloc(cb);
        memset(pv, 0, cb);
        return pv;
    }
};

class JmpTblMgr {                       // incremental jump tables
public:
    unsigned long cthunkMax;            // 0x000
    CON* rgpcon[0x100];                 // 0x004
    unsigned long cpcon;                // 0x404
    unsigned long* rgrvaThunk;          // 0x408
    unsigned long crvaThunk;            // 0x40c
    unsigned long f410;                 // 0x410
    JmpTblMgr() {
        crvaThunk = 0; f410 = 0; rgrvaThunk = 0;       // (Ghidra: [0x102],[0x104],[0x103] first)
        _pilinkinfo = 0;
        cthunkMax = 0;
        cpcon = 0;
    }
    ~JmpTblMgr() {
        if (!fINCR)
            HeapFree(Heap::hheap, 0, rgrvaThunk);
    }
    static void* operator new(size_t cb) {
        if (!fINCR)
            return PvAllocInl(cb);
        void* pv = Malloc(cb);
        memset(pv, 0, cb);
        return pv;
    }
    static void operator delete(void* pv) {
        if (!fINCR)
            HeapFree(Heap::hheap, 0, pv);
    }
private:
    static const ILINKINFO* _pilinkinfo;
    LTCG_ROOTS;
};

class IMAGE {                           // the linker's image object (1000 bytes)
public:
    union {
        char _size[1000];
        AT0(SIG30, sig)                 // 0x00 "Microsoft Linker Database\n\n\a\x1a"
        AT(0x20, ILKVER, ver)          // 0x20 ILK format stamp: 1000, 0x14c, 8, 0, 0xc627, 0x2fa
        AT(0x2c, IMAGE*, pimageSelf)    // the address the ILK heap was built at
        AT(0x30, unsigned long, ftLow)  // output file's last write time, saved by SaveEXEInfo
        AT(0x34, unsigned long, ftHigh)
        AT(0x38, unsigned long, cbExe)  // output file's size
        AT(0x40, _IMAGE_FILE_HEADER, ImgFileHdr)
        AT(0x40, unsigned short, wMachine)
        AT(0x54, _IMAGE_OPTIONAL_HEADER64, ImgOptHdr)
        AT(0x148, SWITCH, sw)
        AT(0x160, bool, f160)
        AT(0x162, bool, fSelective)     // only contributions with flags&0x2000 are laid out
        AT(0x167, bool, fHaveCmdLine)
        AT(0x184, void*, pvIlkBase)
        AT(0x200, SWITCH_INFO, swinfo)
        AT(0x208, void*, plistPext)     // list of {EXTERNAL* pext; next}: MSIL externals to leave alone
        AT(0x234, SEC*, psecHead)
        AT(0x238, SEC**, ppsecTail)
        AT(0x23c, LIB*, plibHead)
        AT(0x240, LIB**, pplibTail)
        AT(0x244, unsigned char, f244)
        AT(0x248, unsigned long, f248)
        AT(0x24c, LIB*, plibCmdLine)
        AT(0x250, ST*, pst)
        AT(0x254, STRTAB*, pstrtab)
        AT(0x258, const void*, pbHeader)
        AT(0x25c, unsigned long, cbHeader)
        AT(0x34c, IMGAUX*, paux)
        AT(0x350, void*, pv350)
        AT(0x354, JmpTblMgr*, pjmptbl)
        AT(0x358, void*, pv358)
        AT(0x37c, MOD*, pmodLinker)
        AT(0x388, const wchar_t*, szPdb)
        AT(0x3c3, bool, f3c3)
        AT(0x3c4, unsigned char, f3c4)
        AT(0x3c5, unsigned char, f3c5)
        AT(0x3c8, unsigned long, cTrans)
        AT(0x3cc, unsigned long, f3cc)
        AT(0x3d0, LHEAPV*, plheapvA)
        AT(0x3d4, LHEAPV*, plheapvB)
    };
    void Init(void);                                    // 0x456460
    void ResetManagedTransitions(void);                 // 0x457230
    void ResolveManagedSymbols(bool fDefine);           // 0x4573d0
    void WriteManagedSymbols(void);                     // 0x457a80
    unsigned long CbHdrPE(unsigned long* pcb);                                  // 0x488110
    void WriteSectionHeaderPE(int i, SEC* psec, _IMAGE_SECTION_HEADER* psh);    // 0x488160
    void WriteHeaderPE(int fd);                                                 // 0x4881b0
    bool FPureMSIL(void) const;                         // 0x421860
    void ResolveExternalsInLibs(bool f1, bool f2);      // 0x4729e0
};

// globals (tools/ltcgcpp.py globals link.exe image.obj)
extern const unsigned char DosHeaderArray[0x80];        // 0x401a80
extern const _IMAGE_OPTIONAL_HEADER64 DefImageOptionalHdr;   // 0x402448
extern const SWITCH DefSwitch;                          // 0x402390
extern const SWITCH_INFO DefSwitchInfo;                 // 0x4021c4
extern unsigned int g_cbExternal;                       // 0x4a5314
extern MOD* g_pmodCIL;                                  // 0x4a5f00
extern EXTERNAL* pextEntry;                             // 0x4a5ea0
extern bool fSkipIncrChecks;                            // 0x4a614e
extern NAME_LIST FilenameArguments;                     // 0x4a61a4
extern wchar_t* szPdbFilename;                          // 0x4a61fc
extern bool g_fVerbose;                                 // 0x4a620f
extern const wchar_t* OutFilename;                      // 0x4a6228
extern Array<TransInfo>* g_prgMToUMTrans;               // 0x4a59dc
extern unsigned long (__thiscall IMAGE::*CbHdr)(unsigned long*);                                    // 0x4a5a2c
extern void (__thiscall IMAGE::*WriteSecHeader)(int, SEC*, _IMAGE_SECTION_HEADER*);                 // 0x4a5a30
extern void (__thiscall IMAGE::*WriteHeader)(int);                                                  // 0x4a5a34
extern Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > g_mpPextWeak;     // 0x4b2c40
extern MapExtExt g_mpMPextUMPext;                       // 0x4b2cf4 managed-to-unmanaged symbol map

// file-local data of image.obj (no public name; address in the comment)
static struct IMetaEmitLike { void** vtbl; }* s_pemit;  // 0x4a59a4 the metadata emitter (COM)
static unsigned char s_mpTokBuf[0x34];                  // 0x4b2bc8 token remap: a Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >
#define s_mpTok (*(Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >*)s_mpTokBuf)

// other modules' functions (mangled as their definers)
void InitExternalSymbolTable(ST** ppst, unsigned long, unsigned long);          // 0x4955e0 symbol.obj
void InitImage(IMAGE** ppimage);                                                // 0x421440
void TransferLinkerSwitchValues(IMAGE* pimageNew, IMAGE* pimageOld);            // 0x423430
bool CheckAndUpdateLinkerSwitches(IMAGE* pimageOld, IMAGE* pimageNew);          // 0x422d30
wchar_t* DeterminePDBFilename(IMAGE* pimage, const wchar_t* szPdb, const wchar_t* szOut);   // 0x434190
__declspec(noreturn) void __cdecl FatalNoDelete(const wchar_t* szFile, unsigned int msg, ...);   // 0x44d9d0
void FreePLIB(LIBS* plibs);                                                     // 0x4271f0
void FreeExternalSymbolTable(ST** ppst);                                        // 0x495660
int FileOpen(const wchar_t* sz, int flags, int mode, unsigned long dwErr);      // 0x414230
int FileClose(int fd, bool f);                                                  // 0x4145d0
bool IsArchiveFile(int fd);                                                     // 0x48bc20
void SetDefaultOutFilename(IMAGE* pimage, ARGUMENT_LIST* parg);                 // 0x4725b0
long FileTell(int fd);                                                          // 0x421630
long FileLength(int fd);                                                        // 0x414be0
void FileRead(int fd, void* pv, unsigned int cb);                               // 0x4214b0
void DisableIncrementalLink(IMAGE* pimage);                                     // 0x470460
bool ConvertDName(const char* szIn, char* szOut, unsigned int wMachine);        // 0x49d770
MOD* PmodOrig(const char* sz);                                                  // 0x495120
void UpdateExternalSymbol(EXTERNAL* pext, ST* pst, CON* pcon, unsigned long ib, int isec, unsigned short fl,
                          MOD* pmod, unsigned short wType, unsigned int dw);    // 0x48e8e0
void SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);                            // 0x495370
bool IsMSILSymbol(const char* sz);                                              // 0x49d240
void __cdecl Message(unsigned int msg, ...);                                    // 0x44da20
void ResolveAlternateNames(IMAGE* pimage, bool f1, bool f2);                    // 0x464c80
void CorFatal(MOD* pmod, unsigned int msg, long hr, bool f);                    // 0x429da0
void FreeImage(IMAGE** ppimage, bool fHeap);                                    // image.obj
bool FValidILKFile(const wchar_t* szIlk, bool fWarn, IMAGE* pimage, struct _stat64i32* pst);
void FreePv(void* pv);                                                          // 0x412260

// ---------------------------------------------------------------------------------------------------------

// @ 0x00456460 regs: this on the stack (ret 4)
void IMAGE::Init(void)
{
    pimageSelf = this;
    ver.w[0] = 1000;
    ver.w[1] = 0x14c;
    ver.w[2] = 8;
    ver.w[3] = 0;
    ver.w[4] = 0xc627;
    ver.w[5] = 0x2fa;
    memcpy(sig.sz, "Microsoft Linker Database\n\n\a\x1a", 30);
    memset(&ImgFileHdr, 0, sizeof(ImgFileHdr));         // 0x40..0x54
    memcpy(&ImgOptHdr, &DefImageOptionalHdr, 0xf0);
    memcpy(&sw, &DefSwitch, sizeof(DefSwitch));
    memcpy(&swinfo, &DefSwitchInfo, 0x34);
    InitExternalSymbolTable(&pst, 0, 0);
    pstrtab = new STRTAB(fINCR);
    plibHead = NULL;
    pplibTail = &plibHead;
    f244 = 0;
    f248 = 0;
    psecHead = NULL;
    ppsecTail = &psecHead;
    pbHeader = DosHeaderArray;
    cbHeader = 0x80;
    CbHdr = &IMAGE::CbHdrPE;
    WriteSecHeader = &IMAGE::WriteSectionHeaderPE;
    WriteHeader = &IMAGE::WriteHeaderPE;
    paux = new IMGAUX;
    pjmptbl = new JmpTblMgr;
    pv350 = NULL;
    pv358 = NULL;
    f3c4 = 0;
    f3c5 = 0;
    f3cc = 0;
    f3c3 = true;
}

// @ 0x004566e0 regs: eax=ppimage
void IncrInitImage(IMAGE** ppimage)
{
    IMAGE* pimage = *ppimage;
    pimage->pst->pht->pfnSz = SzFromExternal;
    pimage->pst->pextFirst = NULL;
    pimage->pst->ppextTail = &pimage->pst->pextFirst;
    STRTAB* pstrtab = pimage->pstrtab;
    pstrtab->rgtbl = NULL;
    pstrtab->f20 = 0;
    pstrtab->f1c = 0;
}

// @ 0x00456720 regs: esi=pimage (the file name is OutFilename)
bool FVerifyEXE(const wchar_t* szExe, IMAGE* pimage)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(OutFilename, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        FindClose(h);
        if (fd.ftLastWriteTime.dwLowDateTime == pimage->ftLow && fd.ftLastWriteTime.dwHighDateTime == pimage->ftHigh)
            return true;
    }
    return false;
}

// @ 0x004567a0 regs: ebx=pimage
void DetachMiscFromHeap(IMAGE* pimage)
{
    ST* pst = pimage->pst;
    if (pst->cbStrings != 0) {
        void* pv = PvAllocInl(pst->cbAlloc);
        memcpy(pv, pst->pchStrings, pst->cbStrings);
        Free(pst->pchStrings, pst->cbStrings);
        pimage->pst->pchStrings = (char*)pv;
    }
}

// @ 0x00456810
void SetupForFullIlinkBuild(IMAGE** ppimage)
{
    IMAGE* pimage = *ppimage;
    if (!pimage->fHaveCmdLine) {
        unsigned long dwErr;
        unsigned long cb = 0;
        void* pv;
        do {
            if (cb == 0)
                cb = 0x3fff0000;
            else if (cb > 0x7ffffffe || (cb += g_cbILKMax) == 0xffffffff) {
                PostNote((const wchar_t*)0, 0xfe9);
                goto fDisable;
            }
            pv = CreateHeap(NULL, cb, true, &dwErr);
        } while (pv == (void*)-1);
        InitImage(ppimage);
        TransferLinkerSwitchValues(*ppimage, pimage);
        FreeImage(&pimage, false);
        return;
    }
fDisable:
    fINCR = false;
    if (pimage->wMachine != 0)
        g_cbExternal = 0x2c;
}

// @ 0x004568f0 regs: eax=cb esi=ppimage; the last bool is the stack argument
void SetupForIncrIlinkBuild(IMAGE** ppimage, void* pvBase, unsigned long cb, bool fPdb, bool fUnused)
{
    unsigned long dwErr;
    IMAGE* pimageHeap = (IMAGE*)CreateHeap(pvBase, cb, false, &dwErr);
    if (pimageHeap == (IMAGE*)-1) {
        if (fTest)
            PostNote((const wchar_t*)0, 0x1786);
        SetupForFullIlinkBuild(ppimage);
        return;
    }
    ST* pst = pimageHeap->pst;
    IMAGE* pimageOld = *ppimage;
    unsigned long cbStr = pst->cbStrings;
    *ppimage = pimageHeap;
    if (cbStr != 0) {
        char* pb = pst->pchStrings;
        if (pb > (char*)pimageHeap && pb + cbStr <= (char*)pimageHeap + cb) {
            unsigned long ib = (unsigned long)(pb - (char*)pimageHeap) + cbStr;
            if (ib & 3)
                ib = (ib & ~3u) + 4;
            if (ib == cb)
                goto fOk;
        }
        if (fTest)
            PostNote((const wchar_t*)0, 0x1772);
        FreeHeap();
        *ppimage = pimageOld;
        SetupForFullIlinkBuild(ppimage);
        return;
    }
fOk:
    DetachMiscFromHeap(*ppimage);
    if (!CheckAndUpdateLinkerSwitches(pimageOld, *ppimage)) {
        if (fTest)
            PostNote((const wchar_t*)0, 0x1773);
        FreeHeap();
        *ppimage = pimageOld;
        SetupForFullIlinkBuild(ppimage);
        return;
    }
    const wchar_t* szPdb = szPdbFilename;
    if (fPdb) {
        if ((*ppimage)->fHaveCmdLine && (*ppimage)->szPdb != NULL)
            szPdbFilename = SzDup((*ppimage)->szPdb);
        szPdb = DeterminePDBFilename(*ppimage, (*ppimage)->szPdb, szPdbFilename);
        if (_waccess(szPdb, 0) == -1) {
            PostNote((const wchar_t*)0, 0x1776, szPdb);
            FreePv(szPdbFilename);
            FreeHeap();
            *ppimage = pimageOld;
            SetupForFullIlinkBuild(ppimage);
            return;
        }
        if (_waccess(szPdb, 2) == -1)
            FatalNoDelete(NULL, 0x490, szPdb);
    }
    szPdbFilename = (wchar_t*)szPdb;
    FreeImage(&pimageOld, false);
    fIncrDbFile = true;
}

// @ 0x00456aa0
wchar_t* SzGenIncrDbFilename(IMAGE* pimage)
{
    wchar_t szDrive[3];
    wchar_t szDir[256];
    wchar_t szFName[256];
    wchar_t szPath[260];

    if (OutFilename == NULL) {
        ARGUMENT_LIST* parg = FilenameArguments.pargFirst;
        if (FilenameArguments.c == 0)
            return NULL;
        unsigned long i = 0;
        do {
            int fd = FileOpen(parg->szName, 0, 0, 0);
            bool fArchive = IsArchiveFile(fd);
            FileClose(fd, false);
            if (!fArchive) {
                SetDefaultOutFilename(pimage, parg);
                break;
            }
            parg = parg->pargNext;
            i++;
        } while (i < FilenameArguments.c);
        if (OutFilename == NULL)
            return NULL;
    }
    _wsplitpath_s(OutFilename, szDrive, 3, szDir, 0x100, szFName, 0x100, NULL, 0);
    _wmakepath_s(szPath, 0x104, szDrive, szDir, szFName, L".ilk");
    return SzDup(szPath);
}

// @ 0x00456c00 regs: edi=ppimage
void ReadIncrDbFile(IMAGE** ppimage)
{
    struct _stat64i32 st;
    unsigned char rgbImage[1000];
    IMAGE* pimgbuf = (IMAGE*)rgbImage;

    szIncrDbFilename = SzGenIncrDbFilename(*ppimage);
    if (szIncrDbFilename == NULL) {
        fINCR = false;
        if ((*ppimage)->wMachine != 0)
            g_cbExternal = 0x2c;
        return;
    }
    if (FValidILKFile(szIncrDbFilename, true, pimgbuf, &st)) {
        if (!FVerifyEXE(NULL, pimgbuf)) {
            PostNote((const wchar_t*)0, 0x1774, OutFilename);
            (*ppimage)->f160 = false;
            SetupForFullIlinkBuild(ppimage);
            return;
        }
        void* pvPrev;
        BOOL fRedirect = 0;
        if (pfnWow64DisableWow64FsRedirection != NULL)
            fRedirect = pfnWow64DisableWow64FsRedirection(&pvPrev);
        HANDLE h = CreateFileW(OutFilename, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (fRedirect)
            pfnWow64RevertWow64FsRedirection(pvPrev);
        if (h == INVALID_HANDLE_VALUE)
            FatalNoDelete(NULL, 0x490, OutFilename);
        CloseHandle(h);
        SetupForIncrIlinkBuild(ppimage, pimgbuf->pimageSelf, *(unsigned long*)((char*)&st + 0x14),
                               pimgbuf->pvIlkBase != NULL, false);
        if (fIncrDbFile)
            IncrInitImage(ppimage);
    } else if (fINCR) {
        SetupForFullIlinkBuild(ppimage);
    }
}

// @ 0x00456d90 regs: eax=pv ecx=pvBase edx=cbBase (cb on the stack)
bool FValidPtrInfo(void* pv, unsigned long cb, void* pvBase, unsigned long cbBase)
{
    if ((char*)pv <= (char*)pvBase)
        return false;
    return (char*)pvBase + cbBase >= (char*)pv + cb;
}

// @ 0x00456db0 regs: ebx=ppimage
void FreeImage(IMAGE** ppimage, bool fHeap)
{
    if (fHeap) {
        FreeHeap();
        *ppimage = NULL;
        return;
    }
    FreePLIB((LIBS*)&(*ppimage)->plibHead);
    if ((*ppimage)->pjmptbl != NULL)
        delete (*ppimage)->pjmptbl;
    if (!fINCR)
        HeapFree(Heap::hheap, 0, (*ppimage)->paux);
    HeapFree(Heap::hheap, 0, (*ppimage)->pv358);
    if (!fINCR)
        HeapFree(Heap::hheap, 0, (*ppimage)->pv350);
    FreeVirtHeap((*ppimage)->plheapvA);
    FreeVirtHeap((*ppimage)->plheapvB);
    STRTAB* pstrtab = (*ppimage)->pstrtab;
    if (pstrtab != NULL) {
        if (pstrtab->rgtbl != NULL)
            HeapFree(Heap::hheap, 0, pstrtab->rgtbl);
        pstrtab->pool.uninit();
        HeapFree(Heap::hheap, 0, pstrtab);
    }
    FreeExternalSymbolTable(&(*ppimage)->pst);
    HeapFree(Heap::hheap, 0, *ppimage);
    *ppimage = NULL;
}

// @ 0x00456eb0 ??_GJmpTblMgr@@QAEPAXI@Z regs: esi=this
// (the scalar deleting destructor: compiler-made from ~JmpTblMgr and operator delete above, called by `delete` in FreeImage)

// @ 0x00456ef0 regs: esi=pimage
void SaveEXEInfo(const wchar_t* szExe, IMAGE* pimage)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(OutFilename, &fd);
    if (h == INVALID_HANDLE_VALUE)
        Fatal(NULL, 0x450, OutFilename);
    FindClose(h);
    pimage->ftLow = fd.ftLastWriteTime.dwLowDateTime;
    pimage->ftHigh = fd.ftLastWriteTime.dwHighDateTime;
    pimage->cbExe = fd.nFileSizeLow;
}

// @ 0x00456f60 (the file name is szIncrDbFilename; the first parameter is gone)
bool FValidILKFile(const wchar_t* szIlk, bool fWarn, IMAGE* pimage, struct _stat64i32* pst)
{
    if (_wstat64i32(szIncrDbFilename, pst) != 0)
        return false;
    pimage->f160 = false;
    unsigned int cbFile = *(unsigned int*)((char*)pst + 0x14);          // st_size
    unsigned short mode = *(unsigned short*)((char*)pst + 6);           // st_mode
    if (cbFile < 1000 || g_cbILKMax < cbFile) {
        if (fWarn && (int)cbFile > 0) {
            Warning(NULL, 0xfec, szIncrDbFilename);
            fINCR = false;
            if (pimage->wMachine != 0)
                g_cbExternal = 0x2c;
        }
        return false;
    }
    if ((mode & 0x180) != 0x180) {
        if (fWarn) {
            Warning(NULL, 0xfef, szIncrDbFilename);
            DisableIncrementalLink(pimage);
        }
        return false;
    }
    FileIncrDbHandle = FileOpen(szIncrDbFilename, 0, 0, 0);
    long ibCur = FileTell(FileIncrDbHandle);
    long cbLen = FileLength(FileIncrDbHandle);
    if (cbLen < ibCur + 1000) {
        FileClose(FileIncrDbHandle, true);
        if (fWarn) {
            Warning(NULL, 0xfec, szIncrDbFilename);
            DisableIncrementalLink(pimage);
        }
        return false;
    }
    FileRead(FileIncrDbHandle, pimage, 1000);
    FileClose(FileIncrDbHandle, true);
    bool fSig = memcmp(pimage, "Microsoft Linker Database\n\n\a\x1a", 30) == 0;
    FileIncrDbHandle = 0;
    if (!fSig) {
        if (fWarn) {
            Warning(NULL, 0xfec, szIncrDbFilename);
            DisableIncrementalLink(pimage);
        }
        return false;
    }
    if (!fWarn)
        return true;
    if (!fSkipIncrChecks &&
        (pimage->ver.w[0] != 1000 || pimage->ver.w[1] != 0x14c || pimage->ver.w[2] != 8 ||
         pimage->ver.w[3] != 0 || pimage->ver.w[4] != 0xc627 || pimage->ver.w[5] != 0x2fa)) {
        if (fTest)
            PostNote((const wchar_t*)0, 0x1784);
        return false;
    }
    // the saved pointers must lie inside the heap image (which pointers: see image.md)
    if (FValidPtrInfo(pimage->psecHead, 0x3c, pimage, cbFile) &&
        FValidPtrInfo(pimage->plibHead, 0x50, pimage, cbFile) &&
        FValidPtrInfo(pimage->plibCmdLine, 0x50, pimage, cbFile) &&
        FValidPtrInfo(pimage->pmodLinker, 0xc8, pimage, cbFile) &&
        FValidPtrInfo(pimage->pstrtab, 0x28, pimage, cbFile) &&
        pimage->plheapvA == NULL && pimage->plheapvB == NULL)
        return true;
    if (fTest)
        PostNote((const wchar_t*)0, 0x1772);
    return false;
}

// @ 0x004571e0 regs: edi=sz
const char* SzUMNFromMN(const char* sz, unsigned int wMachine)
{
    char* szOut = (char*)PvAllocInl(strlen(sz) + 1);
    if (ConvertDName(sz, szOut, wMachine))
        return szOut;
    return sz;
}

// @ 0x00457230
void IMAGE::ResetManagedTransitions(void)
{
    g_mpMPextUMPext.clear();
    cTrans = 0;
}

// @ 0x00457280 regs: eax=cb ecx=szOut (szIn on the stack)
char* SzT2M(const char* szIn, char* szOut, unsigned int cb)
{
    if (szOut == NULL) {
        cb = strlen(szIn) + 7;
        szOut = (char*)PvAllocInl(cb);
    }
    if (*szIn != '.') {
        strcpy_s(szOut, cb, "__t2m@");
        strcpy_s(szOut + 6, cb - 6, szIn);
        return szOut;
    }
    szOut[0] = '.';
    strcpy_s(szOut + 1, cb - 1, "__t2m@");
    strcpy_s(szOut + 7, cb - 7, szIn + 1);
    return szOut;
}

// @ 0x00457350 regs: eax=pextOld ebx=pst edi=pextNew (fDefine on the stack)
void AssignThunk2ManagedSymbol(ST* pst, EXTERNAL* pextOld, EXTERNAL* pextNew, bool fDefine)
{
    if (fDefine) {
        SetDefinedExt(pextOld, true, pst);
        pextOld->flags &= ~0x80u;
        return;
    }
    MOD* pmod;
    if (pextNew->flags & 2) {
        pmod = NULL;
    } else {
        pmod = pextNew->pcon->pmod;
        if (pmod == g_pmodCIL)
            pmod = PmodOrig(pextNew->ibName + pst->pchStrings);
    }
    bool f;
    if (pextNew->isec == (unsigned long)-1 && (pextNew->flags & 0x20))
        f = false;
    else
        f = (pextNew->fb1a & 1) != 0;
    UpdateExternalSymbol(pextOld, pst, pextNew->pcon, pextNew->ibValue, (int)pextNew->isec, f ? 0x20 : 0, pmod,
                         pextNew->wType, 0);
}

// @ 0x004573d0
void IMAGE::ResolveManagedSymbols(bool fDefine)
{
    MapExtExt mapA;                     // managed names created (new -> old)
    MapExtExt mapB;                     // old -> new
    unsigned int i;

    for (;;) {
        bool fChanged = false;
        for (EXTERNAL* pext = pst->pextFirst; pext != NULL; ) {
            EXTERNAL* pextNext = pext->pextNext;
            if (pext != pextEntry && (pext->flags & 0x4140) == 0 && (pext->flags & 1) == 0) {
                const char* sz = pext->ibName + pst->pchStrings;
                if (IsMSILSymbol(sz)) {
                    if (g_mpMPextUMPext.find(pext, &i)) { pext = pextNext; continue; }
                    bool fSkip = false;
                    for (PEXTNODE* pn = (PEXTNODE*)plistPext; pn != NULL; pn = pn->pnext)
                        if (pn->pext == pext) { fSkip = true; break; }
                    if (fSkip) { pext = pextNext; continue; }
                    char* szCopy = SzDup(sz);
                    char* szConv = (char*)PvAllocInl(strlen(szCopy) + 1);
                    if (!ConvertDName(szCopy, szConv, wMachine))
                        szConv = szCopy;
                    bool fNew = false;
                    EXTERNAL* pextNew = pst->LookupExternSz(szConv, &fNew, (unsigned long)&fNew);
                    if (g_fVerbose) {
                        wchar_t* wszNew = WszDupUtf8(szConv);
                        wchar_t* wszOld = WszDupUtf8(szCopy);
                        Message(0x2352, wszOld, wszNew);
                        HeapFree(Heap::hheap, 0, wszOld);
                        HeapFree(Heap::hheap, 0, wszNew);
                    }
                    if (szConv != szCopy)
                        HeapFree(Heap::hheap, 0, szConv);
                    HeapFree(Heap::hheap, 0, szCopy);
                    if ((pextNew->flags & 1) == 0 &&
                        ((pextNew->flags & 0x40c0) == 0 || (pextNew->PextWeak()->flags & 1) == 0)) {
                        if (fNew) {
                            if (!g_mpMPextUMPext.add(pext, pextNew))
                                Fatal(NULL, LNK_OUTOFMEMORY);
                            fChanged = true;
                            if (!mapA.add(pextNew, pext))
                                Fatal(NULL, LNK_OUTOFMEMORY);
                        }
                    } else {
                        if (!g_mpMPextUMPext.add(pext, pextNew))
                            Fatal(NULL, LNK_OUTOFMEMORY);
                        if (fDefine)
                            SetDefinedExt(pext, true, pst);
                    }
                    pextNew->flags |= 0x1000000;
                } else if (!FPureMSIL() && !mapA.find(pext, &i) && !mapB.find(pext, &i)) {
                    const char* szCmp = sz;
                    if (*szCmp == '.')
                        szCmp++;
                    if (strncmp(szCmp, "__t2m@", 6) != 0) {
                        char* szCopy = SzDup(sz);
                        char* szT2m = SzT2M(szCopy, NULL, 0);
                        bool fNew = false;
                        EXTERNAL* pextNew = pst->LookupExternSz(szT2m, &fNew, (unsigned long)&fNew);
                        if (g_fVerbose) {
                            wchar_t* wszNew = WszDupUtf8(szT2m);
                            wchar_t* wszOld = WszDupUtf8(szCopy);
                            Message(0x2352, wszOld, wszNew);
                            HeapFree(Heap::hheap, 0, wszOld);
                            HeapFree(Heap::hheap, 0, wszNew);
                        }
                        HeapFree(Heap::hheap, 0, szT2m);
                        HeapFree(Heap::hheap, 0, szCopy);
                        if (pextNew->flags & 1) {
                            AssignThunk2ManagedSymbol(pst, pext, pextNew, fDefine);
                        } else if (fNew) {
                            if (!mapB.add(pext, pextNew))
                                Fatal(NULL, LNK_OUTOFMEMORY);
                            fChanged = true;
                        }
                        pextNew->flags |= 0x1000000;
                    }
                }
            }
            pext = pextNext;
        }
        if (!fChanged)
            break;
        ResolveExternalsInLibs(!fDefine, fDefine);
        ResolveAlternateNames(this, !fDefine, fDefine);
        if (mapB.cEntries != 0) {
            EnumMap<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > e(mapB);
            while (e.next()) {
                EXTERNAL* pextNew = mapB.vals.rg[e.i];
                if (pextNew->flags & 1)
                    AssignThunk2ManagedSymbol(pst, mapB.keys.rg[e.i], pextNew, fDefine);
                else
                    pextNew->flags |= 0x100;
            }
            mapB.clear();
        }
    }
    if (mapA.cEntries != 0) {
        EnumMap<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > e(mapA);
        while (e.next()) {
            EXTERNAL* pextNew = mapA.keys.rg[e.i];
            EXTERNAL* pextOld = mapA.vals.rg[e.i];
            bool fDefined = (pextNew->flags & 1) != 0;
            if (!fDefined) {
                unsigned long fl = pextNew->flags;
                if (fl & 0x40c0) {
                    WEAK_DEFAULT wd;
                    wd.pextDefault = pextNew;
                    if (g_mpPextWeak.find(pextNew, &i))
                        wd = g_mpPextWeak.vals.rg[i];
                    fDefined = (wd.pextDefault->flags & 1) != 0;
                }
                if (!fDefined)
                    pextNew->flags = fl | 0x100;
            }
            if (fDefined && fDefine)
                SetDefinedExt(pextOld, true, pst);
        }
    }
}

// @ 0x00457a80
void IMAGE::WriteManagedSymbols(void)
{
    if (g_prgMToUMTrans != NULL && g_prgMToUMTrans->c != 0) {
        struct TI { unsigned long tok; struct { char _p[0x10]; CON* pcon; char _q[0x0c]; long l1c; }* prec; };
        TI* rg = (TI*)g_prgMToUMTrans->rg;
        for (unsigned int i = 0; i < g_prgMToUMTrans->c; i++) {
            CON* pcon = rg[i].prec->pcon;
            if (pcon != NULL && (!fSelective || (pcon->flags & 0x2000))) {
                unsigned int tok = rg[i].tok;
                unsigned int idx;
                if (s_mpTok.find(tok, &idx))
                    tok = s_mpTok.vals.rg[idx];
                typedef long (__stdcall* PFN)(void*, unsigned int, long);
                PFN pfn = ((tok & 0xff000000) == 0x04000000) ? (PFN)s_pemit->vtbl[0xc4 / 4] : (PFN)s_pemit->vtbl[0x58 / 4];
                long hr = pfn(s_pemit, tok, rg[i].prec->l1c);
                if (hr < 0)
                    CorFatal(NULL, 0x4bf, hr, false);
            }
        }
    }
}

// ---- template instances: Map<EXTERNAL*, EXTERNAL*>, Array<T> (all 4-byte T) ----

// @ 0x00457b60 regs: eax=this
template<class K, class V, class H> int Map<K, V, H>::add(K k, V v)
{
    unsigned int i;
    if (find(k, &i)) {
        vals.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    if (i < (deleted.c << 5))
        deleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (present.ensureRoomFor(i))
        present.rg[i >> 5] |= 1u << (i & 0x1f);
    keys.rg[i] = k;
    vals.rg[i] = v;
    grow();
    return 1;
}
template int MapExtExt::add(EXTERNAL*, EXTERNAL*);

// @ 0x00457c20
template<class K, class V, class H> int Map<K, V, H>::grow(void)
{
    cEntries++;
    if (keys.c * 2 / 3 + 1 <= cEntries) {
        Map<K, V, H> mapNew;
        unsigned int cNew = keys.c * 2;
        if (((cNew / 3) & ~1u) + 2 > 0x20000000 || !mapNew.keys.setSize(cNew) || !mapNew.vals.setSize(cNew))
            return 0;
        EnumMap<K, V, H> e(*this);
        while (e.next()) {
            if (!mapNew.transfer(keys.rg[e.i], &vals.rg[e.i]))
                return 0;
        }
        swap(mapNew);
    }
    return 1;
}
// @ 0x00457c20
template int Map<CON*, CON*, LHashClass2<void*, 7, 3> >::grow(void);
// @ 0x00457c20
template int MapExtExt::grow(void);

// @ 0x00457d50 regs: ebx=cNew esi=this
template<class T> int Array<T>::setSize(unsigned int cNew)
{
    if (cMax < cNew) {
        unsigned int cGrow = (cMax * 3) >> 1;
        unsigned int cAlloc = cNew;
        if (cNew <= cGrow)
            cAlloc = cGrow;
        if (cAlloc > 0x20000000)
            cAlloc = 0x20000000;
        unsigned long long cbAlloc = (unsigned long long)cAlloc * sizeof(T);
        T* pv = (T*)PvAllocInl((cbAlloc >> 32) ? 0xffffffffu : (unsigned int)cbAlloc);
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
        rg = pv;
        cMax = cAlloc;
    }
    c = cNew;
    return 1;
}
// @ 0x00457d50
template int Array<unsigned long>::setSize(unsigned int);
// @ 0x00457d50
template int Array<unsigned short*>::setSize(unsigned int);
// @ 0x00457d50
template int Array<LSL**>::setSize(unsigned int);
// @ 0x00457d50
template int Array<CON*>::setSize(unsigned int);
// @ 0x00457d50
template int Array<EXTERNAL*>::setSize(unsigned int);
// @ 0x00457d50
template int Array<LIB*>::setSize(unsigned int);

// @ 0x00457df0 regs: eax=this
template<class K, class V, class H> int Map<K, V, H>::transfer(K k, V* pv)
{
    unsigned int i;
    if (find(k, &i))
        return 0;
    if (i < (deleted.c << 5))
        deleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (present.ensureRoomFor(i))
        present.rg[i >> 5] |= 1u << (i & 0x1f);
    keys.rg[i] = k;
    vals.rg[i] = *pv;
    grow();
    return 1;
}
// @ 0x00457df0
template int Map<CON*, CON*, LHashClass2<void*, 7, 3> >::transfer(CON*, CON**);
// @ 0x00457df0
template int MapExtExt::transfer(EXTERNAL*, EXTERNAL**);

// Map::swap is defined in lbropt.obj (0x45f9f0); only declared here
