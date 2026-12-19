// convert.obj (link.exe 0x428550-0x42924a): converting .res files to COFF objects by running cvtres.exe, and checking
// the command-line objects (/machine detection). ConvertResFile builds the cvtres command line (/machine, /out:<tmp>,
// /readonly, the optional IDL typelib wrapped into a temporary .res, the .res inputs) and spawns it; EnsureCoffObject
// and VerifyObjects open each object argument, convert it first if it is a .res, and load it as an IObjFile2;
// RemoveConvertTempFilesPNL deletes the temporary objects. First draft, status: convert.md.
#include "link.h"
#include <io.h>
#include <process.h>
#include <stdio.h>
#include <sys/stat.h>
#include <conio.h>
#include <wchar.h>
#include <stdlib.h>

/* local declarations: to merge into the shared headers */

class IMAGE;
struct MOD { void __cdecl Fatal(unsigned int msg, ...) const; };   // 0x4292b0
struct LIB;
struct IObjFile2;
struct IDLStuffRaw;
struct ARGUMENT_LIST {                  // a command-line argument (0x28 bytes)
    MOD* pmod;                          // 0x00
    const wchar_t* szArg;               // 0x04 the argument as typed
    const wchar_t* szFile;              // 0x08 the file name (for a converted .res: the temporary object)
    ARGUMENT_LIST* pNext;               // 0x0c
    char _p10[0x20 - 0x10];
    unsigned short flags;               // 0x20 0x400: a converted temporary
};
struct NAME_LIST {                      // a list of command-line arguments
    ARGUMENT_LIST* pFirst;              // 0x00
    ARGUMENT_LIST* pLast;               // 0x04
    unsigned long c;                    // 0x08
};
enum TOOL_TYPE { TOOL_LINK = 0, TOOL_LIB = 1, TOOL_EDITBIN = 2, TOOL_DUMPBIN = 3, TOOL_4 = 4, TOOL_5 = 5 };

struct IObjFile2X {                     // the object-file COM interface (slots by vtable offset)
    virtual long Slot0(); virtual long Slot1(); virtual long Slot2(); virtual long Slot3();
    virtual long Release(int);                  // 0x10
    virtual long Slot5(); virtual long Slot6();
    virtual long GetFileHeader(void* phdr);     // 0x1c
};
struct IMAGE_FLAGS {                    // the fields of IMAGE used here
    char _p00[0x40];
    unsigned short Machine;             // 0x40
    char _p42[0x16a - 0x42];
    bool fWindowsCE;                    // 0x16a /windowsce
    bool fWindowsCEEmulation;           // 0x16b /windowsce:emulation
    bool fWindowsCEConvert;             // 0x16c /windowsce:convert
};
class IMAGE {
public:
    char _p000[0x400];
    void SetMachine(unsigned short wMachine, unsigned short, bool);   // 0x4281a0?
};

struct ResHdr {                         // the 0x4c-byte header of the .res entry that wraps the IDL typelib (g_resHdr)
    unsigned char b[0x4c];
};
#define RESHDR_CBDATA(h)    (*(unsigned long*)((h).b + 0x20))
#define RESHDR_LANG(h)      (*(unsigned short*)((h).b + 0x3a))
#define RESHDR_LANG2(h)     (*(unsigned short*)((h).b + 0x42))

struct IDLStuff {                       // the /IDLOUT bookkeeping
    const wchar_t* szFile;              // 0x00 the typelib file
    char _p04[0x58 - 0x04];
    unsigned short langid;              // 0x58
    bool fWrapTypelib;                  // 0x5a embed the typelib as a resource
};

class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;
    virtual unsigned char* AllocZeroed(long cb) = 0;
    virtual void DeAlloc(unsigned char* pb) = 0;
};
class Buffer {                          // growable byte buffer (cimplib.obj)
public:
    unsigned char* pbBase;              // 0x00
    unsigned char* pbCur;               // 0x04
    long cbAlloc;                       // 0x08
    long cbGrain;                       // 0x0c
    unsigned char mode;                 // 0x10
    unsigned char fGrown;               // 0x11
    void (__stdcall* pfnMoved)(void*, void*, void*);    // 0x14
    void* pvCtx;                        // 0x18
    BufferAllocator* palloc;            // 0x1c
    int Alloc(long cb);                 // 0x429210
    ~Buffer();                          // 0x421660
    static BufferAllocator* __stdcall GetDefaultAllocator(void);    // 0x421690
};

template <class T> class Array { public: T* rg; unsigned long c; unsigned long cAlloc; };

extern struct ResHdr g_resHdr;                          // 0x4a52b8
extern int (__stdcall* pfnWow64RevertWow64FsRedirection)(void*);        // 0x4a59b4
extern int (__stdcall* pfnWow64DisableWow64FsRedirection)(void**);      // 0x4a59b8
extern bool fReproducible;                              // 0x4a5a52
extern enum TOOL_TYPE Tool;                             // 0x4a5e94
extern const wchar_t* g_szPGD;                          // 0x4a6148
extern struct NAME_LIST ObjectFilenameArguments;        // 0x4a6198
extern bool g_fVerbose;                                 // 0x4a620f
extern bool fCtrlCSignal;                               // 0x4a6248
extern bool fStdOutConsole;                             // 0x4b28be
extern FILE* pfileStdOut;                               // 0x4b2b10
extern Array<ARGUMENT_LIST*> g_rgResFiles;              // 0x4b2c74
extern struct IDLStuff g_IDLStuff;                      // 0x4b2c80

int __stdcall FileOpen(const wchar_t* szFile, int mode, int share, unsigned long);      // 0x414230
int __stdcall FileClose(int fd, bool fHard);                                            // 0x4145d0
long __stdcall FileLength(int fd);                                                      // 0x414a70?
long __stdcall FileSeek(int fd, long ib, int origin);                                   // 0x4122d0
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);              // 0x412320
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                             // 0x4214b0
void __stdcall GetTmpFile(wchar_t* szOut, unsigned long cch);                           // 0x415d30
bool __stdcall FResFile(int fd);                                                        // 0x4146f0?
void __cdecl Message(unsigned int msg, ...);                                            // 0x44da20
FI* __stdcall PfiClosedCached(const wchar_t* sz);                                       // 0x414a10?
FI* __stdcall PfiAlloc(void);
int __stdcall MappedOpen(FI*, long, bool, unsigned long*, unsigned long);
int __stdcall BufferedOpen(FI*, int, int, bool);
void __stdcall BufferedIOInit(void);
void __stdcall BadExitCleanup(void);                                                    // 0x415a90
IObjFile2* __stdcall PObjFileForFile(const wchar_t*, const wchar_t*, IMAGE*, MOD*, bool*, unsigned long, unsigned long, LIB*,
                                     const wchar_t*, const char*, bool, unsigned long*, bool*, bool*);   // 0x482590


/* end of local declarations */

// 0x00428550 regs: ecx=wMachine
// the /machine: switch cvtres wants for an IMAGE_FILE_MACHINE_* value, or null
wchar_t* __stdcall SzMachineForCvt(unsigned long wMachine)
{
    switch (wMachine) {
    case 0x14c:  return (wchar_t*)L"/machine:x86";
    case 0x166:  return (wchar_t*)L"/machine:mips";
    case 0x1a6:  return (wchar_t*)L"/machine:sh4";
    case 0x1c0:  return (wchar_t*)L"/machine:arm";
    case 0x1c2:  return (wchar_t*)L"/machine:thumb";
    case 0x200:  return (wchar_t*)L"/machine:ia64";
    case 0x266:  return (wchar_t*)L"/machine:mips16";
    case 0x366:  return (wchar_t*)L"/machine:mipsfpu";
    case 0x466:  return (wchar_t*)L"/machine:mipsfpu16";
    case 0xebc:  return (wchar_t*)L"/machine:ebc";
    case 0x8664: return (wchar_t*)L"/machine:amd64";
    }
    return NULL;
}

// 0x00428680 regs: ecx=pszOut
// run cvtres on the .res arguments (and the IDL typelib wrapped as a .res), producing a temporary object; the name of
// the object goes to parg->szFile and *pszOut
void __stdcall ConvertResFile(IMAGE* pimage, ARGUMENT_LIST* parg, const wchar_t** pszOut)
{
    wchar_t szArg[0x106];
    szArg[0] = 0;
    wchar_t szTmpWrap[0x106];
    wchar_t szTmp[0x106];
    wchar_t szOutArg[0x110];
    unsigned long wMachine = ((IMAGE_FLAGS*)pimage)->Machine;

    const wchar_t** rgsz = (const wchar_t**)PvAllocInl(g_rgResFiles.c * 4 + 0x2c);
    if (wMachine == 0) {
        wMachine = 0x14c;
        Warning(NULL, 0xfe4, L"X86");
    }
    GetTmpFile(szTmp, 0x104);
    wchar_t* szObj = (wchar_t*)PvAllocInl((wcslen(szTmp) + 1) * sizeof(wchar_t));
    memcpy(szObj, szTmp, (wcslen(szTmp) + 1) * sizeof(wchar_t));
    if (parg != NULL)
        parg->szFile = szObj;
    if (pszOut != NULL)
        *pszOut = szObj;

    wcscpy(szOutArg, L"/out:\"");               // "/out:" quoted around the temporary object name
    wcscat(szOutArg, szObj);
    wcscat(szOutArg, L"\"");

    int i = 0;
    rgsz[i++] = L"cvtres";
    rgsz[i++] = SzMachineForCvt(wMachine);
    rgsz[i++] = g_fVerbose ? L"/verbose" : L"/nologo";
    rgsz[i++] = szOutArg;
    rgsz[i++] = L"/readonly";
    if (fReproducible)
        rgsz[i++] = L"/Brepro";
    if (((IMAGE_FLAGS*)pimage)->fWindowsCE)
        rgsz[i++] = L"/windowsce";
    else if (((IMAGE_FLAGS*)pimage)->fWindowsCEEmulation)
        rgsz[i++] = L"/windowsce:emulation";
    if (((IMAGE_FLAGS*)pimage)->fWindowsCEConvert)
        rgsz[i++] = L"/windowsce:convert";
    if (parg != NULL && parg->szArg != g_IDLStuff.szFile) {
        wcscpy_s(szArg, 0x106, L"\"");
        wcscat_s(szArg, 0x106, parg->szArg);
        wcscat_s(szArg, 0x106, L"\"");
        rgsz[i++] = szArg;
    }
    bool fIdlTemp = false;
    struct _stat64i32 st;
    if (g_IDLStuff.fWrapTypelib && g_IDLStuff.szFile != NULL && _wstat64i32(g_IDLStuff.szFile, &st) != -1) {
        // wrap the typelib in a .res entry: header + data, padded to 4 bytes, in a temporary file
        GetTmpFile(szTmpWrap, 0x104);
        fIdlTemp = true;
        int fdOut = FileOpen(szTmpWrap, 0, 0, 0x8000);
        if (fdOut == -1)
            Fatal(NULL, 0x450, L"TEMPFILE");
        int fdIn = FileOpen(g_IDLStuff.szFile, 0, 0, 0x8000);
        RESHDR_LANG2(g_resHdr) = 0x409;
        unsigned long cb = FileSeek(fdIn, 0, SEEK_END);
        RESHDR_LANG(g_resHdr) = g_IDLStuff.langid;
        unsigned long cbPad = (cb & 3) ? 4 - (cb & 3) : 0;
        RESHDR_CBDATA(g_resHdr) = cb + cbPad;
        FileSeek(fdIn, 0, SEEK_SET);
        FileWrite(fdOut, &g_resHdr, 0x4c);
        Buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.palloc = Buffer::GetDefaultAllocator();
        buf.cbGrain = 0x1000;
        buf.Alloc(RESHDR_CBDATA(g_resHdr) + cbPad);
        FileRead(fdIn, buf.pbBase, RESHDR_CBDATA(g_resHdr) - cbPad);
        FileWrite(fdOut, buf.pbBase, RESHDR_CBDATA(g_resHdr));
        FileClose(fdOut, true);
        wcscpy_s(szArg, 0x106, L"\"");
        wcscat_s(szArg, 0x106, szTmpWrap);
        wcscat_s(szArg, 0x106, L"\"");
        rgsz[i++] = SzDup(szArg);
    }
    for (unsigned long j = 0; j < g_rgResFiles.c; j++) {
        wcscpy_s(szArg, 0x106, L"\"");
        wcscat_s(szArg, 0x106, g_rgResFiles.rg[j]->szArg);
        wcscat_s(szArg, 0x106, L"\"");
        rgsz[i++] = SzDup(szArg);
    }
    rgsz[i] = NULL;

    if (g_fVerbose) {
        if (!fStdOutConsole)
            fputwc(L'\n', pfileStdOut);
        else
            _putwch(L'\n');
        Message(0x2347, L"CVTRES.EXE");
        for (int k = 1; rgsz[k] != NULL; k++)
            StdOutPrintf(L" %s\n", rgsz[k]);
    }
    fflush(NULL);

    wchar_t szDrive[4], szDir[0x100], szExe[0x104];
    _wsplitpath_s(*__p___wargv() ? _wpgmptr : _wpgmptr, szDrive, 3, szDir, 0x100, NULL, 0, NULL, 0);
    _wmakepath_s(szExe, 0x104, szDrive, szDir, L"cvtres", L".exe");
    void* pvOld;
    int fRedir = 0;
    if (pfnWow64DisableWow64FsRedirection != NULL)
        fRedir = pfnWow64DisableWow64FsRedirection(&pvOld);
    int rc;
    const wchar_t* szSpawned;
    if (_waccess(szExe, 0) == 0) {
        rc = (int)_wspawnv(_P_WAIT, szExe, (const wchar_t* const*)rgsz);
        szSpawned = szExe;
    } else {
        rc = (int)_wspawnvp(_P_WAIT, L"cvtres.exe", (const wchar_t* const*)rgsz);
        szSpawned = L"cvtres.exe";
    }
    if (fRedir != 0)
        pfnWow64RevertWow64FsRedirection(pvOld);
    if (fIdlTemp && _wremove(szTmpWrap) == -1)
        Fatal(NULL, 0x455, szTmpWrap);
    if (rc == 0)
        return;
    if (rc == -1)
        Fatal(NULL, 0x486, szSpawned);
    Fatal(parg != NULL ? parg->szArg : NULL, 0x463);
}

// 0x00428e00 regs: eax=pcb
// open the object argument, convert it with cvtres if it is a .res, and load it; *ppobj gets the object (released
// here when ppobj is null); returns the machine of the object
unsigned short __stdcall EnsureCoffObject(IMAGE* pimage, ARGUMENT_LIST* parg, unsigned long* pcb, IObjFile2** ppobj,
                                          MOD* pmod, bool* pf)
{
    bool fConvert = !((ppobj == NULL && Tool == TOOL_5) || Tool == TOOL_LIB);
    int fd = FileOpen(parg->szArg, 0, 0, 0x8000);
    if (pcb != NULL)
        *pcb = FileLength(fd);
    if (FResFile(fd)) {
        if (fConvert) {
            FileClose(fd, true);
            ConvertResFile(pimage, parg, NULL);
        }
    } else {
        FileClose(fd, g_szPGD != NULL && wcscmp(parg->szArg, g_szPGD) == 0);
    }
    IObjFile2* pobj = PObjFileForFile(parg->szFile, parg->szArg, pimage, pmod, NULL, 0, 0, NULL, NULL, NULL, false, NULL, false, false);
    if (pobj == NULL && ppobj != NULL)
        pmod->Fatal(1000);
    unsigned short rgHdr[2];                    // the file header: Machine first
    ((IObjFile2X*)pobj)->GetFileHeader(rgHdr);
    if (ppobj != NULL) {
        *ppobj = pobj;
        return rgHdr[0];
    }
    ((IObjFile2X*)pobj)->Release(1);
    return rgHdr[0];
}

// 0x00428f40
// check each object on the command line and let the first one that names a machine set /MACHINE
void __stdcall VerifyObjects(IMAGE* pimage)
{
    ARGUMENT_LIST* parg = ObjectFilenameArguments.pFirst;
    for (unsigned long i = 0; i < ObjectFilenameArguments.c; i++, parg = parg->pNext) {
        bool fConvert = !(Tool == TOOL_5 || Tool == TOOL_LIB);
        const wchar_t* szFile = parg->szArg;
        if (fCtrlCSignal)
            BadExitCleanup();
        bool fNew = false;
        FI* pfi = PfiClosedCached(szFile);
        if (pfi == NULL) {
            pfi = PfiAlloc();
            fNew = true;
            pfi->szFileName = (szFile != NULL) ? (const wchar_t*)memcpy(PvAllocInl((wcslen(szFile) + 1) * 2), szFile, (wcslen(szFile) + 1) * 2) : NULL;
            pfi->cbFile = 0; pfi->f10 = pfi->f14 = 0; pfi->cbMapView = 0; pfi->ibCur = 0; pfi->fNoFatal = 0;
            pfi->flags = 1;
        }
        unsigned long dwErr;
        if (pfi->szFileName == NULL || (pfi->flags & 8) || fNew) {
            if (MappedOpen(pfi, 0, fNew, &dwErr, 0x8000) == -1 && (fNew || !(pfi->flags & 8))) {
                BufferedIOInit();
                BufferedOpen(pfi, 0, 0, fNew);
            }
        } else {
            BufferedIOInit();
            BufferedOpen(pfi, 0, 0, fNew);
        }
        int fd = (int)pfi->f08;
        if (FResFile(fd)) {
            if (fConvert) {
                FileClose(fd, true);
                ConvertResFile(pimage, parg, NULL);
            }
        } else {
            FileClose(fd, g_szPGD != NULL && wcscmp(parg->szArg, g_szPGD) == 0);
        }
        IObjFile2* pobj = PObjFileForFile(parg->szFile, parg->szArg, pimage, NULL, NULL, 0, 0, NULL, NULL, NULL, false, NULL, false, false);
        unsigned short rgHdr[2];
        ((IObjFile2X*)pobj)->GetFileHeader(rgHdr);
        ((IObjFile2X*)pobj)->Release(1);
        if (rgHdr[0] != 0)
            pimage->SetMachine(rgHdr[0], 0, false);
    }
}

// 0x00429170
// delete the temporary objects the conversions created (the name differs from the argument), once per run of
// arguments that share a temporary
void __stdcall RemoveConvertTempFilesPNL(NAME_LIST* pnl)
{
    bool fPrevTemp = false;
    ARGUMENT_LIST* parg = pnl->pFirst;
    for (unsigned long i = 0; i < pnl->c; i++, parg = parg->pNext) {
        if (wcscmp(parg->szArg, parg->szFile) == 0)
            continue;
        if ((!(parg->flags & 0x400) || !fPrevTemp) && _wremove(parg->szFile) == -1)
            Fatal(NULL, 0x455, parg->szFile);
        fPrevTemp = (parg->flags >> 10) & 1;
    }
}

// 0x00429210 regs: esi=this edi=cb
// first allocation of the buffer: zeroed block from the allocator; a resize callback is told about the move
int Buffer::Alloc(long cb)
{
    if (pbBase != NULL)
        return 0;
    unsigned char* pbOld = pbBase;
    unsigned char* pb = palloc->AllocZeroed(cb);
    pbBase = pb;
    pbCur = pb;
    if (pb == NULL)
        return 0;
    if (pbOld != pb && pfnMoved != NULL)
        pfnMoved(pvCtx, pbOld, pb);
    cbAlloc = cb;
    return 1;
}
