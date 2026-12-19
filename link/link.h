// link.exe (VC++ 2005 SP1, 14.00.50727.762): the one header every src/link/<obj>.cpp includes.
//
// Built as C++ with /GL and linked /LTCG (docs/link/decomp.md): flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t- (GS on).
// Free functions are __stdcall by default (/Gz: `?F@@YG...`); varargs ones are __cdecl (`YA`); methods __thiscall.
// wchar_t is a typedef of unsigned short (/Zc:wchar_t-: the PDB's names spell it `G`).
//
// Rules (as src/c2/c2.h): declare each function ONCE, here (or in a subsystem header included from here), with the
// signature its own module defines it with, in the mangled form the PDB has (`python3 tools/ltcgcpp.py sigs
// link.exe <obj>` prints them demangled, with VA and the convention LTCG gave it). In C++ a declaration that
// differs from the definition mangles differently and the call stays an unresolved external, so take the types
// from the PDB name. Globals likewise: `python3 tools/ltcgcpp.py globals link.exe <obj>` prints the data publics a
// module uses with their declared types. File-local statics (no public) stay in the module's .cpp.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>
#include <share.h>
#include <conio.h>
extern "C" void* _ReturnAddress(void);   // (intrin.h clashes with windows.h in VS2005)
#pragma intrinsic(_ReturnAddress)

// message numbers (errmsg.obj's table) used by more than one module
#define LNK_OUTOFMEMORY     0x44e       // Fatal(NULL, LNK_OUTOFMEMORY)
#define LNK_INTERNALERR     1000        // Fatal(NULL, LNK_INTERNALERR, _ReturnAddress())

// ---------------------------------------------------------------------------------------------------------
// Records (fields named from the code that uses them: [C] confirmed at the VA given, [I] inferred)
// ---------------------------------------------------------------------------------------------------------

struct BLK {                    // growable byte buffer (memory.obj)
    unsigned char* pb;          // 0x00 [C 0x47cbc0] HeapAlloc'd data
    unsigned int cb;            // 0x04 [C 0x47cc90] bytes used
    unsigned int cbAlloc;       // 0x08 [C 0x47cbc0] bytes allocated
};

struct LHEAPV {                 // one VirtualAlloc'd arena of a virtual heap (memory.obj); data follows the header
    LHEAPV* plheapvNext;        // 0x00 [C 0x47ce40] older arena
    unsigned int ibFree;        // 0x04 [C 0x47cd90] offset of the first free byte (starts at sizeof(LHEAPV))
    unsigned int cbCommit;      // 0x08 [C 0x47cd90] bytes committed
    unsigned int cbReserve;     // 0x0c [C 0x47cd10] bytes reserved
};

struct ELEMENT {                // hash.obj: one chained entry (8 bytes)
    void* pv;                   // 0x00 [C 0x44e884] the key's owner, handed to HT::pfnSz
    ELEMENT* pelementNext;      // 0x04 [C 0x44e8b9]
};

struct HTENUM {                 // hash.obj: enumeration state of an HT (HT::penum)
    unsigned int ibucket;       // 0x00 [C 0x44ea89] next bucket
    unsigned int celement;      // 0x04 [C 0x44ea63] elements returned
    ELEMENT* pelement;          // 0x08 [C 0x44ea6e] next element in the current chain
};

struct HT {                     // hash.obj: hash table (0x30 bytes); buckets in blocks of cbucketBlk
    unsigned int ibucketSplit;  // 0x00 [C 0x44e82a] linear hashing: next bucket to split
    unsigned int cbucketMod;    // 0x04 [C 0x44e80d] modulus (doubles when ibucketSplit wraps)
    unsigned int cbucket;       // 0x08 [C 0x44e848] buckets in use
    unsigned int celement;      // 0x0c [C 0x44e840]
    unsigned int cexpand;       // 0x10 [C 0x44e951] splits done
    unsigned int cblk;          // 0x14 [C 0x44e775] block table entries (0x80 at Init_HT)
    unsigned int cbucketBlk;    // 0x18 [C 0x44e867] buckets per block (0x400)
    unsigned short flags;       // 0x1c [C 0x44e787] 1: full (can't split any more, 0x44e93e)
    bool fIlk;                  // 0x1e [C 0x44e6a0] fINCR at Init_HT: allocate from the ILK heap, else plheapv
    const char* (__stdcall* pfnSz)(void*, void*);   // 0x20 [C 0x44e886] key string of an element
    HTENUM* penum;              // 0x24 [C 0x44ea60]
    ELEMENT*** rgrgpelement;    // 0x28 [C 0x44e86e] block table
    LHEAPV* plheapv;            // 0x2c [C 0x44e8eb]
};

struct FI {                     // bufio.obj: an open file (rgpfi[fd])
    const wchar_t* szFileName;  // 0x00 [C 0x4154a1]
    unsigned int flags;         // 0x04 [C 0x4122f8] 8: mapped
    unsigned int f08;
    long cbFile;                // 0x0c [C 0x415470] (MappedSeek SEEK_END base)
    unsigned int f10, f14;
    long cbMapView;             // 0x18 [C 0x415485]
    long ibCur;                 // 0x1c [C 0x41547f]
    int fNoFatal;               // 0x20 [C 0x415496] a failed extension returns -1 instead of Fatal
};

class IMAGE;

class Allocator {               // memory.obj's WszDupUtf8(sz, Allocator&) calls vtable slot 0
public:
    virtual void* Alloc(size_t cb) = 0;
};

// ---------------------------------------------------------------------------------------------------------
// Globals: VA, then the declaration the PDB's public gives. Owner module in brackets.
// ---------------------------------------------------------------------------------------------------------

class Heap {                    // memory.obj: the process heap link.exe allocates from; memory.obj has one static
public:                         // instance whose constructor/destructor make and destroy it
    static void* hheap;         // 0x4b2af4 ?hheap@Heap@@2PAXA
    Heap() { hheap = HeapCreate(HEAP_NO_SERIALIZE, 0x800000, 0); }
    ~Heap() { HeapDestroy(hheap); }
};

extern bool fINCR;                                      // 0x4a614f
extern bool fCtrlCSignal;                               // 0x4a6248
extern bool fPdb;                                       // 0x4a503d
extern bool fTest;                                      // 0x4a58cf
extern unsigned long g_cbILKMax;                        // 0x4a5a38
extern int FileIncrDbHandle;                            // 0x4a6204
extern bool fIncrDbFile;                                // 0x4a6208
extern wchar_t* szIncrDbFilename;                       // 0x4a6200
extern FI** rgpfi;                                      // 0x4a5898 bufio
enum ERRINC { };
extern ERRINC errInc;                                   // 0x4b2b54
extern const wchar_t* szInfoFilename;                   // 0x4a6224
extern int (__stdcall* pfnWow64DisableWow64FsRedirection)(void**);  // 0x4a59b8
extern int (__stdcall* pfnWow64RevertWow64FsRedirection)(void*);    // 0x4a59b4

// output.obj
extern FILE* InfoStream;                                // 0x4b2b08
extern FILE* pfileIDE;                                  // 0x4b2b0c
extern FILE* pfileStdOut;                               // 0x4b2b10
extern bool fStdOutConsole;                             // 0x4b28be

// ---------------------------------------------------------------------------------------------------------
// Functions, by module (address order). `regs:` = the convention LTCG gave the original (tools/ltcgcpp.py sigs).
// ---------------------------------------------------------------------------------------------------------

// errmsg.obj
__declspec(noreturn) void __cdecl Fatal(const wchar_t* szFile, unsigned int msg, ...);  // 0x44d990 (callers don't pop its args)
void __cdecl Error(const wchar_t* szFile, unsigned int msg, ...);       // 0x44d880
void __cdecl Warning(const wchar_t* szFile, unsigned int msg, ...);     // 0x44dbc0
void __cdecl PostNote(const wchar_t* szFile, unsigned int msg, ...);    // 0x44dac0 regs: eax=szFile

// hash.obj
void* AllocHeap_HT(HT* pht, LHEAPV** pplheapv, unsigned long c, unsigned long cb);      // 0x44e6a0 regs: eax=c ecx=pht
void Init_HT(HT** ppht, unsigned long, unsigned long, const char* (__stdcall* pfnSz)(void*, void*), unsigned short);
                                                                                        // 0x44e710 regs: esi=ppht
unsigned long UlHash_HT(const char* sz, HT* pht);                                       // 0x44e7e0 regs: edx=sz edi=pht
ELEMENT* PelementLookup_HT(const char* sz, HT* pht, bool fCreate, void* pv, bool* pfNew);
                                                                                        // 0x44e840 regs: ebx=sz esi=pht
ELEMENT* PelementEnumerateNext_HT(HT* pht);                                             // 0x44ea60 regs: ecx

// memory.obj
void AllocBlk(BLK* pblk, unsigned int cb);              // 0x47cbc0 regs: edi=pblk eax=cb
void GrowBlk(BLK* pblk, unsigned int cb);               // 0x47cc20 regs: edi=pblk eax=cb
unsigned int IbAppendStr(BLK* pblk, const char* sz, bool);  // 0x47cc90 regs: eax=pblk ebx=sz
void FreeBlk(BLK* pblk);                                // 0x47cce0 regs: esi
LHEAPV* PlheapvNew(unsigned int cbReserve, unsigned int cbCommit);  // 0x47cd10
void* PvAllocVirtHeap(LHEAPV** pplheapv, unsigned int cb);  // 0x47cd90 regs: eax=pplheapv edi=cb
void FreeVirtHeap(LHEAPV* plheapv);                     // 0x47ce30 regs: eax
void* CreateHeap(void* pvBase, unsigned long cb, bool fCreate, unsigned long* pdwErr);  // 0x47ce70 regs: ecx=pvBase
void FreeHeap(void);                                    // 0x47cf80
void CloseHeap(void);                                   // 0x47d000
void UnableToExtendMap(void);                           // 0x47d110
void OutOfDiskSpace(void);                              // 0x47d160
void OutOfILKSpace(void);                               // 0x47d1d0
unsigned int CalcILKMapSize(unsigned int, unsigned int, unsigned int);  // 0x47d220 regs: ecx edx esi
void GrowILKMap(unsigned int cb);                       // 0x47d250 regs: eax
void* Malloc(unsigned int cb);                          // 0x47d3d0
void* Calloc(unsigned int c, unsigned int cb);          // 0x47d450
char* Strdup(const char* sz);                           // 0x47d4a0
wchar_t* Strdup(const wchar_t* wsz);                    // 0x47d520
void Free(void* pv, unsigned int cb);                   // 0x47d570
char* SzDup(const char* sz);                            // 0x47d610
wchar_t* SzDup(const wchar_t* wsz);                     // 0x47d660
char* SzDupWsz(const wchar_t* wsz);                     // 0x47d6b0
char* SzUtf8Dup(const wchar_t* wsz);                    // 0x47d770
wchar_t* WszDupSz(const char* sz);                      // 0x47d7f0
wchar_t* WszDupUtf8(const char* sz);                    // 0x47d860
wchar_t* WszDupUtf8(const char* sz, Allocator& alloc);  // 0x47d8d0
bool FUTF8(const char* sz);                             // 0x47d930

// output.obj
bool FIsRunningUnderIDE(void);                          // 0x485e70
int InfoClose(void);                                    // 0x485ee0
void InfoOpen(const wchar_t* szFile);                   // 0x485f20 regs: none (argument unused)
int __cdecl InfoPrintf(const wchar_t* szFmt, ...);      // 0x485ff0
int InfoPutc(wchar_t ch);                               // 0x486020 regs: ecx
int InfoPuts(const wchar_t* sz);                        // 0x486050 regs: ecx
void OutputInit(void);                                  // 0x486070
int StdOutFlush(void);                                  // 0x486100
int __cdecl StdOutPrintf(const wchar_t* szFmt, ...);    // 0x486120
int StdOutPutc(wchar_t ch);                             // 0x486160 regs: none (every caller passes L'\n')
int StdOutPuts(const wchar_t* sz);                      // 0x486190 regs: eax

// am.obj
void* PvAlloc(unsigned int cb);                         // 0x412240 regs: eax
long FileSeek(int fd, long ib, int origin);             // 0x4122d0 regs: eax=origin ecx=ib

// bufio.obj
int FileOpenMapped(const wchar_t* szFile, int flags, int mode, void** ppv, unsigned int* pcb, unsigned long* pdwErr);
                                                        // 0x4142c0 regs: eax ebx
long BufferedSeek(FI* pfi, long ib, int origin);        // 0x414a20 regs: eax=origin ecx=ib edx=pfi
long MappedSeek(FI* pfi, long ib, int origin, unsigned long* pdwErr);  // 0x415460 regs: eax=origin ecx=ib esi=pfi edi
bool ExtendMapView(FI* pfi, unsigned long cb, unsigned long* pdwErr);  // 0x4156c0 regs: eax=cb ecx=pfi
__declspec(noreturn) void BadExitCleanup(void);         // 0x415a90 (callers jump to it: noreturn under LTCG)
void FileCloseMap(int fd);                              // 0x415cb0 regs: none
void* PvAllocZ(unsigned int cb);                        // 0x415ed0 regs: eax

// dbg.obj, incr.obj, lnkmain.obj, symbol.obj
void DBG_ClosePDB(const wchar_t* sz);                   // 0x432920 regs: ecx
int CleanUp(IMAGE** ppimage, unsigned long* pdw);       // 0x45c5d0 regs: edi=ppimage
int SpawnFullBuild(bool f, const wchar_t* sz);          // 0x470710
const char* SzFromExternal(void* pv, void* pvCtx);      // 0x4955d0 (HT::pfnSz of the external table)

// ---------------------------------------------------------------------------------------------------------
// Inline copies of other modules' functions, as LTCG inlined them into the modules here (c2's `...Inl`
// convention: one copy per shape). Replace a call to the copy by the real function once its module is in the
// same /LTCG link and LTCG inlines it by itself.
// ---------------------------------------------------------------------------------------------------------

__forceinline void* PvAllocInl(size_t cb)               // am.obj PvAlloc 0x412240
{
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pv;
}

__forceinline void* PvAllocZInl(size_t cb)              // bufio.obj PvAllocZ 0x415ed0
{
    void* pv = HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pv;
}

// zeroed memory from the ILK heap when linking incrementally, else the process heap (Calloc's body; inlined into
// AllocHeap_HT and Init_HT)
__forceinline void* PvCallocInl(size_t cb)
{
    if (!fINCR)
        return PvAllocZInl(cb);
    void* pv = Malloc(cb);
    memset(pv, 0, cb);
    return pv;
}

__forceinline long MappedSeekSetInl(FI* pfi, long ib, unsigned long* pdwErr)   // MappedSeek 0x415460, SEEK_SET
{
    pfi->ibCur = ib;
    if (pfi->ibCur > pfi->cbMapView && !ExtendMapView(pfi, pfi->ibCur, pdwErr)) {
        if (pfi->fNoFatal)
            return -1;
        if (*pdwErr == ERROR_DISK_FULL)
            Fatal(pfi->szFileName, 0x49c);
        Fatal(pfi->szFileName, 0x452, pfi->ibCur);
    }
    return pfi->ibCur;
}

// FileSeek 0x4122d0 with SEEK_SET and the caller's error word (memory.obj: CloseHeap, GrowILKMap, Free)
__forceinline long FileSeekSetInl(int fd, long ib, unsigned long* pdwErr)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (pfi->flags & 8)
        return MappedSeekSetInl(pfi, ib, pdwErr);
    return BufferedSeek(pfi, ib, SEEK_SET);
}
