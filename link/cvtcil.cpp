// cvtcil.obj (link.exe 0x4316a0-0x4324af): the /cvtcil tool: converts IL object files and libraries to
// the LTCG form (cvtcil.exe's job inside link.exe). Status: cvtcil.md. Compiled with /EHsc (a Buffer and a
// CLinkDataRO live across calls in CvtCilAnObject).
#include "link.h"

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#pragma warning(disable: 4201)

struct MOD; struct LIB; struct ARGUMENT_LIST; struct NAME_LIST; struct IObjFile2; struct ICOFFObj; struct Buffer;
struct LinkerInputFileInfo;

struct ARP {                            // a parsed command line switch (ParpParseSz)
    const wchar_t* szName;              // 0x00 "out", "b2", ...
    unsigned short cval;                // 0x04 how many :values
    struct { int fFlag; const wchar_t* sz; } rgval[1];     // 0x08 (value i at 0x0c + 8*i is the string)
};
struct ARGUMENT_LIST {                  // a command-line argument (0x28 bytes, zeroed on allocation)
    MOD* pmod;                          // 0x00
    const wchar_t* szArg;               // 0x04 the argument as typed (switches: without the leading '/')
    const wchar_t* szFile;              // 0x08 file names: the path
    ARGUMENT_LIST* pNext;               // 0x0c
};
struct NAME_LIST {                      // a list of command-line arguments
    ARGUMENT_LIST* pFirst;              // 0x00
    ARGUMENT_LIST* pLast;               // 0x04
    unsigned long c;                    // 0x08
};
struct LIB {                            // an input library (or the object list)
    union {
        char _size[0x60];
        AT(0x30, unsigned long, flags)  // 0x10: IL conversion
        AT(0x40, MOD*, pmodFirst)
    };
};
struct MODFILE {                        // MOD::pfile (LinkerInputFileInfo-like)
    union {
        char _size[0x40];
        AT(0x30, unsigned long, flags)  // bit 4: the name is the module's own
    };
};
struct MOD {
    union {
        char _size[0x1c0];
        const wchar_t* szModName;
        AT(0x08, const wchar_t*, szFile)
        AT(0x98, MODFILE*, pfile)
        AT(0xa0, MOD*, pmodNext)
        AT(0x10, unsigned long, dwKind)         // (the Ghidra copy's in_EDX[4]: 4 = IL object)
        AT(0x44, bool, fIlOnly)
    };
    void __cdecl Fatal(unsigned int msg, ...) const;            // 0x4292b0 (as CON::Fatal)
    const wchar_t* SzComName(wchar_t* sz, unsigned int cch) const;      // 0x480cd0
    template <unsigned N> const wchar_t* SzComNameEx(wchar_t (&sz)[N]) const;   // 0x42fdd0
};
class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x040, unsigned short, wMachine)
        AT(0x098, unsigned short, wSubsystem)
        AT(0x19c, unsigned long, dwVerbose)
        AT(0x24c, LIB*, plibObj)
    };
    MOD* PmodCreate(const wchar_t* szFile, const wchar_t* szName, unsigned long, LIB* plib, unsigned long);   // 0x426f40 (private)
    LIB* PlibNew(const wchar_t* sz, unsigned long);             // 0x427130
};
struct IObjHandler2 {                   // the IL object handler (slot +0x0c: Convert, +0x14: Load)
    virtual long __stdcall v0(void) = 0;
    virtual long __stdcall v1(void) = 0;
    virtual long __stdcall v2(void) = 0;
    virtual long __stdcall Convert(void* pv, void* pvOut) = 0;          // +0x0c
    virtual long __stdcall v4(void) = 0;
    virtual long __stdcall Load(void* pv, unsigned short wMachine, void** ppObj) = 0;   // +0x14
};

extern const wchar_t* szPhase;                          // 0x4a530c
extern struct IObjHandler2* g_pILHandler;               // 0x4a5efc
extern bool fWarningIsError;                            // 0x4a5a0d
extern bool fExceptionsOff;                             // 0x4a5a0e
extern struct _iobuf* pfileReproResponse;               // 0x4a5a18
extern wchar_t* szReproDir;                             // 0x4a5a1c
extern bool fNoLogo;                                    // 0x4a5a50
extern bool fReproducible;                              // 0x4a5a52
extern wchar_t szCombinedFilenames[];                   // 0x4a5a78
extern struct ARGUMENT_LIST* pargFirst;                 // 0x4a5f18
extern struct NAME_LIST PchMapping;                     // 0x4a6180
extern struct NAME_LIST ArchiveFilenameArguments;       // 0x4a618c
extern struct NAME_LIST ObjectFilenameArguments;        // 0x4a6198
extern struct NAME_LIST FilenameArguments;              // 0x4a61a4
extern struct NAME_LIST SwitchArguments;                // 0x4a61d8
extern bool g_fVerbose;                                 // 0x4a620f
extern const wchar_t* OutFilename;                      // 0x4a6228
extern wchar_t s_szAltBE[260];                          // 0x4b28c8
extern bool g_fLTCGStatus;                              // 0x4b2b4f

extern int FileWriteHandle;                             // 0x4a6238
bool __stdcall FGotVal(const ARP*, unsigned short);             // below
void __cdecl Message(unsigned int msg, ...);                    // errmsg.obj 0x44da20
void __stdcall EmitHelp(unsigned int, unsigned int);            // 0x493460
ARP* __stdcall ParpParseSz(const wchar_t*, const wchar_t*);     // 0x422a50
void __stdcall SetLTCGArgs(const wchar_t*);                     // 0x476be0
void __stdcall AddCompilerArg(wchar_t*);                        // 0x476750
void __stdcall AddArgumentToList(MOD*, NAME_LIST*, const wchar_t*, const wchar_t*);   // 0x48bad0
void __stdcall PrescanCommandLine(int, wchar_t* const*, const wchar_t*, const wchar_t*);   // 0x48b960
void __stdcall ParseCommandLine(int, wchar_t* const*, const wchar_t*, const wchar_t*, bool);   // 0x48b9d0
void __stdcall CheckForReproDir(void);                          // 0x46b6b0
void __stdcall InitImage(IMAGE**);                              // 0x421440
void __stdcall CheckDupFilename(const wchar_t*, ARGUMENT_LIST*);   // 0x492fb0
void __stdcall BuildLibrary(IMAGE*, bool);                      // 0x461cf0
LIB* __stdcall AddArchiveArg(IMAGE*, const wchar_t*);           // 0x460e40
bool __stdcall FRemoveModule(IMAGE*, const wchar_t*);           // 0x461070
int __stdcall FileOpen(const wchar_t*, int, int, unsigned long);    // 0x414230
int __stdcall FileClose(int, bool);                             // 0x4145d0
bool __stdcall FResFile(int);                                   // 0x4723c0
void __stdcall GetTmpFile(wchar_t*, unsigned long);             // 0x415d30
bool __stdcall FUseLinkerHandler(LinkerInputFileInfo*, const wchar_t*, unsigned long, unsigned long, unsigned long);   // 0x482480
void __stdcall InitializeILHandler(IMAGE*, const wchar_t*, const LinkerInputFileInfo&);   // 0x476d80
void __stdcall WriteLTCGObject(const wchar_t*, IObjFile2*, ICOFFObj*, bool, Buffer*);   // 0x479b70
void __stdcall FreePv(void*);                                   // 0x412260
void __stdcall PrintLogo(void);                                 // 0x492ab0
void __stdcall OnExitCleanup(void);                             // 0x493590
int __stdcall CvtCilMain(int, wchar_t** const);


// 0x004316a0
// @ 0x004316a0
void __stdcall CvtCilUsage(void)
{
    EmitHelp(0x2595, 0);
    exit(0x44c);
}

// Parses the /cvtcil switches in SwitchArguments: /b2:, /Brepro, /d2:, /ltcgasmlist[:...], /nologo, /out:, /pchmap:,
// /verbose, /wx[:no], /xoff; anything else is warning 4044-ish (0xfcc), a bad argument fatal 0x47a / 0x45d.
// @ 0x004316c0
void __stdcall ProcessCvtCilSwitches(IMAGE* pimage)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"ProcessCvtCilSwitches";
    bool fWx = false;
    unsigned long iarg = 0;
    ARGUMENT_LIST* parg = SwitchArguments.pFirst;

    if (SwitchArguments.c != 0) {
        do {
            ARP* parp = ParpParseSz(NULL, parg->szArg);
            const wchar_t* szRaw = parg->szArg;
            unsigned int ival = 0;
            wchar_t* szCopy = (wchar_t*)PvAllocInl((wcslen(szRaw) + 1) * sizeof(wchar_t));
            memcpy(szCopy, szRaw, (wcslen(szRaw) + 1) * sizeof(wchar_t));

            if (wcscmp(parp->szName, L"?") == 0) {
                CvtCilUsage();
                Fatal(NULL, 0x47a, parg->szArg);
            }
            if (_wcsicmp(parp->szName, L"b2") == 0) {
                if (parp->cval == 0 || *parp->rgval[0].sz == 0)
                    Fatal(NULL, 0x47a, parg->szArg);
                wcsncpy_s(s_szAltBE, 0x104, parg->szArg + 3, 0xffffffff);
                ival = 1;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"Brepro") == 0) {
                fReproducible = true;
                ival = (unsigned short)ival;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"d2") == 0) {
                if (parp->cval == 0 || *parp->rgval[0].sz == 0)
                    Fatal(NULL, 0x47a, parg->szArg);
                SetLTCGArgs(parp->rgval[0].sz);
                ival = parp->cval;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"ltcgasmlist") == 0) {
                bool fMachine = false, fSource = false, fUnicode = false;
                wchar_t szOpt[17] = L"-FAa";
                for (ival = 0; (unsigned short)ival < parp->cval; ival++) {
                    const wchar_t* szVal = parp->rgval[(unsigned short)ival].sz;
                    if (_wcsicmp(szVal, L"machinecode") == 0) {
                        if (!fMachine) { fMachine = true; wcscat(szOpt, L"c"); }
                    } else if (_wcsicmp(szVal, L"source") == 0) {
                        if (!fSource) { fSource = true; wcscat(szOpt, L"s"); }
                    } else if (_wcsicmp(szVal, L"unicode") == 0) {
                        if (!fUnicode) { fUnicode = true; wcscat(szOpt, L"u"); }
                    } else {
                        Fatal(NULL, 0x45d, parg->szArg);
                    }
                }
                wchar_t* szDup = (wchar_t*)PvAllocInl((wcslen(szOpt) + 1) * sizeof(wchar_t));
                memcpy(szDup, szOpt, (wcslen(szOpt) + 1) * sizeof(wchar_t));
                AddCompilerArg(szDup);
                ival = (unsigned short)ival;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"nologo") == 0) {
                fNoLogo = true;
                ival = (unsigned short)ival;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"out") == 0) {
                if (parp->cval == 0)
                    Fatal(NULL, 0x47a, parg->szArg);
                OutFilename = parg->szArg + 4;
                if (szReproDir != NULL) {
                    wchar_t szDir[0x200];
                    wchar_t szExt[0x100];
                    _wsplitpath_s(OutFilename, NULL, 0, NULL, 0, szDir, 0x200, szExt, 0x100);
                    FreePv(szCopy);
                    size_t cch = wcslen(szDir) + wcslen(szExt) + 9;
                    szCopy = (wchar_t*)PvAllocInl(cch * sizeof(wchar_t));
                    _swprintf_c(szCopy, cch, L"out:\".\\%s%s\"", szDir, szExt);
                }
            } else if (_wcsicmp(parp->szName, L"pchmap") == 0) {
                if (!FGotVal(parp, 0))
                    Fatal(NULL, 0x47a, parg->szArg);
                wchar_t* szMap = Strdup(parp->rgval[0].sz);
                wchar_t* szEq = wcschr(szMap, L'=');
                if (szEq == NULL || szEq == szMap || szEq[1] == 0)
                    Fatal(NULL, 0x45d, parg->szArg);
                AddArgumentToList(NULL, &PchMapping, szMap, NULL);
                ival = parp->cval;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"verbose") == 0) {
                if (FGotVal(parp, 0))
                    Fatal(NULL, 0x45d, parg->szArg);
                g_fVerbose = true;
                pimage->dwVerbose = 0x1f;
                ival = (unsigned short)ival;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"wx") == 0) {
                fWx = true;
                for (ival = 0; (unsigned short)ival < parp->cval; ival++) {
                    if (parp->rgval[(unsigned short)ival].fFlag != 0 ||
                        _wcsicmp(parp->rgval[(unsigned short)ival].sz, L"no") != 0)
                        Fatal(NULL, 0x45d, parg->szArg);
                    fWx = false;
                }
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else if (_wcsicmp(parp->szName, L"xoff") == 0) {
                fExceptionsOff = true;
                ival = (unsigned short)ival;
                if (ival < parp->cval)
                    Warning(NULL, 0xfd8, parg->szArg);
            } else {
                Warning(NULL, 0xfcc, parg->szArg);
            }

            iarg++;
            parg = parg->pNext;
            if (szReproDir != NULL)
                fwprintf(pfileReproResponse, L"/%s\r\n", szCopy);
            HeapFree(Heap::hheap, 0, szCopy);
        } while (iarg < SwitchArguments.c);
        if (fWx)
            fWarningIsError = true;
    }
    szPhase = szPhaseSave;
}

// 0x00431d00 regs: ecx=pimage? edx=pmod. Converts one IL object (pmod) to the LTCG object format: false when
// the module is not IL (the caller copies it unchanged), true when it was converted.
// @ 0x00431d00
bool __stdcall CvtCilAnObject(IMAGE* pimage, MOD* pmod, const wchar_t* szOut)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"CvtCilAnObject";
    LinkerInputFileInfo* pfi;
    const wchar_t* szArchive;
    if (!(pmod->pfile->flags & 0x10)) {
        pfi = (LinkerInputFileInfo*)pmod->szModName;
        szArchive = NULL;
    } else {
        pfi = *(LinkerInputFileInfo**)pmod->pfile;
        szArchive = pmod->szModName;
    }
    if (FUseLinkerHandler(pfi, szArchive, 0, 0, 0)) {
        szPhase = szPhaseSave;
        return false;
    }
    if (pmod->dwKind != 4 || !pmod->fIlOnly) {
        pmod->Fatal(0x470);
    }
    if (g_pILHandler == NULL) {
        wchar_t szName[0x20a];
        if (!(*(unsigned short*)((char*)pmod + 0xac) & 0x800))
            pmod->SzComName(szName, 0);
        InitializeILHandler(pimage, szName, *pfi);
    }
    void* pvObj = NULL;
    if (g_pILHandler->Load(pmod, pimage->wMachine, &pvObj) < 0)
        pmod->Fatal(1000);
    // the loaded IL object is read into a Buffer and written back as an LTCG object
    Buffer* pbuf = NULL;
    IObjFile2* pobjfile = NULL;
    wchar_t szCom[0x20a];
    Message(0x2356, pmod->SzComNameEx(szCom));
    if (g_pILHandler->Convert(pvObj, pbuf) < 0)
        pmod->Fatal(0x4e9);
    if (g_fLTCGStatus != false)
        StdOutPutc(L'\n');
    WriteLTCGObject(szOut, pobjfile, (ICOFFObj*)1, true, pbuf);
    szPhase = szPhaseSave;
    return true;
}

// 0x00432010 regs: eax=parg. Converts the one object file on the command line to /out
// @ 0x00432010
int __stdcall CvtCilObject(IMAGE* pimage, ARGUMENT_LIST* parg)
{
    int fd = FileOpen(parg->szArg, 0, 0, 0);
    if (FResFile(fd)) {
        FileClose(fd, false);
        Fatal(parg->szArg, 0x470);
    }
    FileClose(fd, false);
    const wchar_t* szFile = ObjectFilenameArguments.pFirst->szFile;
    const wchar_t* szName = ObjectFilenameArguments.pFirst->szArg;
    MOD* pmod;
    for (pmod = pimage->plibObj->pmodFirst; pmod != NULL; pmod = pmod->pmodNext)
        if (lstrcmpiW(szName, pmod->szFile) == 0)
            break;
    if (pmod == NULL)
        pmod = pimage->PmodCreate(szName, szFile, 0, NULL, 0);
    if (!CvtCilAnObject(pimage, pmod, szFile) && !CopyFileW(ObjectFilenameArguments.pFirst->szFile, OutFilename, FALSE))
        Fatal(NULL, 0x450, OutFilename);
    return 0;
}

// 0x004320f0 regs: ecx=pimage. Converts every member of the archive on the command line into a temporary object and
// rebuilds the library at /out from the results.
// @ 0x004320f0
int __stdcall CvtCilArchive(IMAGE* pimage, ARGUMENT_LIST* parg)
{
    wchar_t szTmp[260];
    wchar_t szTmpDir[262];
    LIB* plib = AddArchiveArg(pimage, parg->szArg);
    GetTmpFile(szTmp, 0);
    MOD* pmod = NULL;
    for (;;) {
        bool fConverted;
        do {
            if (plib != NULL)
                pmod = (pmod == NULL) ? plib->pmodFirst : pmod->pmodNext;
            if (pmod == NULL) {
                _wunlink(szTmp);
                FileWriteHandle = FileOpen(OutFilename, 0x180, 0, 0);
                BuildLibrary(pimage, false);
                return 0;
            }
            fConverted = CvtCilAnObject(pimage, pmod, szTmp);
        } while (!fConverted);
        if (!FRemoveModule(pimage, pmod->szFile))
            Fatal(NULL, 1000);
        wcscpy(szCombinedFilenames, pmod->szFile);
        MOD* pmodNew;
        for (pmodNew = pimage->plibObj->pmodFirst; pmodNew != NULL; pmodNew = pmodNew->pmodNext)
            if (lstrcmpiW(pmod->szFile, pmodNew->szFile) == 0)
                break;
        bool fNew = pmodNew == NULL;
        if (fNew)
            pmodNew = pimage->PmodCreate(szTmp, szTmp, 0, NULL, 0);
        if (!fNew)
            Warning(NULL, 0xfca, pmodNew);
        const wchar_t* szName = (pmodNew->pfile->flags & 0x10) ? pmodNew->szModName : *(const wchar_t**)pmodNew->pfile;
        ARGUMENT_LIST* pargNew = (ARGUMENT_LIST*)PvAllocZInl(0x28);
        pargNew->pmod = pmodNew;
        pargNew->szArg = pmodNew->szFile;
        pargNew->szFile = szName;
        ARGUMENT_LIST* pFirst = pargNew;
        if (FilenameArguments.pFirst != NULL) {
            FilenameArguments.pLast->pNext = pargNew;
            pFirst = FilenameArguments.pFirst;
        }
        FilenameArguments.pFirst = pFirst;
        FilenameArguments.c++;
        if (pargFirst == NULL)
            pargFirst = pargNew;
        szCombinedFilenames[0] = 0;
        FilenameArguments.pLast = pargNew;
        if (GetTempPathW(0x104, szTmpDir) == 0 || GetTempFileNameW(szTmpDir, L"lnk", 0, szTmp) == 0)
            Fatal(NULL, 0x450, L"TEMPFILE");
    }
}

// 0x00432350 The /cvtcil entry: one object or one archive in, the converted file at /out
// @ 0x00432350
int __stdcall CvtCilMain(int argc, wchar_t** const argv)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"CvtCilMain";
    if (argc < 2)
        CvtCilUsage();
    PrescanCommandLine(argc, argv, NULL, NULL);
    CheckForReproDir();
    ParseCommandLine(argc, argv, L"_CVTCIL_", NULL, false);
    IMAGE* pimage;
    InitImage(&pimage);
    pimage->wSubsystem = 0;
    pimage->wMachine = 0;
    ProcessCvtCilSwitches(pimage);
    PrintLogo();
    if (ArchiveFilenameArguments.c + ObjectFilenameArguments.c == 0)
        Fatal(NULL, 0x511);
    if (ArchiveFilenameArguments.c + ObjectFilenameArguments.c > 1)
        Fatal(NULL, 0x512);
    if (OutFilename == NULL)
        Fatal(NULL, 0x487);
    CheckDupFilename(NULL, NULL);
    AddCompilerArg(SzDup((const wchar_t*)NULL));
    LIB* plib = pimage->PlibNew(NULL, 0);
    pimage->plibObj = plib;
    plib->flags |= 0x10;
    int rc;
    if (ObjectFilenameArguments.c == 1)
        rc = CvtCilObject(pimage, NULL);
    else
        rc = CvtCilArchive(pimage, NULL);
    OnExitCleanup();
    szPhase = szPhaseSave;
    return rc;
}

// 0x00432470 a vswprintf_c wrapper, fastcall in the original (_swprintf_c)
// @ 0x00432470 (static)

// 0x00432490 regs: eax=ival ecx=parp. Whether switch value ival exists and is not empty
// @ 0x00432490
bool __stdcall FGotVal(const ARP* parp, unsigned short ival)
{
    return ival < parp->cval && *parp->rgval[ival].sz != 0;
}
