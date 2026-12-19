// link.exe lib.obj: the librarian (LIB mode of link.exe): switch parser, archive reading/listing/extraction, archive
// building and the /DEF import-library driver. 14 functions at 0x45fb30..0x462b20 (plus the EH funclet of DefLibMain,
// which the compiler generates). First draft from the disassembly and Ghidra's C. Build: see lib.md.
#include "link.h"
#include <time.h>
#include <sys/stat.h>
#include <wchar.h>

/* local declarations: to merge into the shared headers */

class IMAGE;
struct MOD;
struct LIB;
struct LIBS;
struct EXTERNAL;
class UniqUTF16StringTable;
struct IObjFile2X;

struct NAME_LIST {              // list of ARGUMENT_LISTs (SwitchArguments at 0x4a61d8 ...); count at +8
    struct ARGUMENT_LIST* pargHead;     // 0x00
    struct ARGUMENT_LIST* pargTail;     // 0x04
    unsigned int carg;                  // 0x08
};

struct ARGUMENT_LIST {          // one command-line argument (0x28 bytes)
    MOD* pmod;                  // 0x00
    wchar_t* sz;                // 0x04 the argument without its leading '/' or '-'
    wchar_t* szOrig;            // 0x08
    ARGUMENT_LIST* pargNext;    // 0x0c
    char padTail[0x28 - 0x10];
};

struct ARP {                    // a parsed switch "name:val1,val2" (ParpParseSz)
    const wchar_t* szSwitch;    // 0x00
    unsigned short carg;        // 0x04
    struct { const wchar_t* szKey; const wchar_t* szVal; } rgarg[1];   // 0x08, 8 bytes each
};

struct EXTERNAL {               // symbol of the external table (ST); only the fields the librarian reads
    unsigned int flags;         // 0x00 0x4001: emitted, 0x2000 / 0x8000 / 0x100000 / 0x102000: kinds skipped or counted
    unsigned int ibName;        // 0x04 offset of the name in ST::pb
    char pad08[0x18 - 0x08];
    unsigned short iMember;     // 0x18 1-based number of the member that defines it
};

struct ST {                     // external symbol table (image->pst)
    unsigned char* pb;          // 0x00 string pool
    unsigned int cb;            // 0x04
    unsigned int cbAlloc;       // 0x08
    HT* pht;                    // 0x0c the hash table of EXTERNALs
    char pad10[0x14 - 0x10];
    EXTERNAL** rgpextByName;    // 0x14 sorted by name (RgpexternalSort, lazily)
    char pad18[0x1c - 0x18];
    EXTERNAL** rgpextByMod;     // 0x1c sorted by member number
    EXTERNAL* LookupExternSz(const wchar_t* sz, bool* pfNew);
};

struct MOD {                    // one input module (object file, or a member of an archive)
public:
    union {
        const wchar_t* szFile;  // 0x00 object-file pseudo library: the path
        unsigned long ibMember; // 0x00 archive member: file offset of its header
    };
    unsigned long cbMember;     // 0x04 archive member: size
    const wchar_t* szName;      // 0x08 member name
    char pad0c[0x98 - 0x0c];
    LIB* plib;                  // 0x98
    char pad9c[0xa0 - 0x9c];
    MOD* pmodNext;              // 0xa0
    char padA4[0xb8 - 0xa4];
    IObjFile2X* pobj;           // 0xb8
    char padBC[4];
    bool fBc0;                  // 0xc0 chooses the release method of pobj
    void Init(IMAGE* pimage, unsigned long, struct IObjFile2* pobj, bool, unsigned long);
    void GetCOFFObj(IMAGE* pimage);
    unsigned short* SzComName(unsigned short* rgwch, unsigned int cch) const;
    void __cdecl PostNote(unsigned int msg, ...) const;
    void __cdecl Fatal(unsigned int msg, ...) const;
};

struct LIB {                    // one input library (archive), or the pseudo library of the object files
    const wchar_t* szName;      // 0x00
    char pad04[0x2c - 0x04];
    char* szLongNames;          // 0x2c the "//" member's contents
    unsigned int flags;         // 0x30 0x10: pseudo library of object files
    char pad34[0x40 - 0x34];
    MOD* pmodFirst;             // 0x40
    LIB* plibNext;              // 0x44
    void ReadSpecialLinkerInterfaceMembers(int fd);
};

struct LIBS {                   // the image's list of libraries
    LIB* plibFirst;             // 0x00
    LIB* plibLast;              // 0x04
};

struct IObjFile2 { virtual long Slot0(); };
struct IObjFile2X {             // the object-file COM interface as BuildLibrary uses it (slots by vtable offset)
    virtual long Slot0(); virtual long Slot1(); virtual long Slot2(); virtual long Slot3();
    virtual long ReleaseA(int);                 // 0x10
    virtual long ReleaseB(int);                 // 0x14
    virtual long GetInfo(void** ppv);           // 0x18
    virtual long GetFileHeader(void* phdr);     // 0x1c
};

class IMAGE {
public:
    char pad000[0x40];
    unsigned short Machine;     // 0x40
    char pad042[0x84 - 0x42];
    unsigned short MajorSubsystemVersion;   // 0x84
    unsigned short MinorSubsystemVersion;   // 0x86
    char pad088[0x98 - 0x88];
    unsigned short Subsystem;   // 0x98
    char pad09a[0x14b - 0x9a];
    bool fRelease;              // 0x14b
    char pad14c[0x154 - 0x14c];
    bool fIgnoreIdl;            // 0x154
    bool fLtcg;                 // 0x155
    char pad156[0x15b - 0x156];
    bool fNoDefaultLib;         // 0x15b
    char pad15c[0x15d - 0x15c];
    bool fNoLtcgOptRef;         // 0x15d
    char pad15e[0x16a - 0x15e];
    bool fWindowsCE;            // 0x16a
    char pad16b[0x188 - 0x16b];
    unsigned int grfDebugType;  // 0x188
    char pad18c[0x19c - 0x18c];
    unsigned int grfVerbose;    // 0x19c
    char pad1a0[0x1b8 - 0x1a0];
    const wchar_t* szName;      // 0x1b8 /NAME
    bool fList;                 // 0x1bc /LIST
    bool fDef;                  // 0x1bd /DEF
    char pad1be[0x23c - 0x1be];
    LIBS libs;                  // 0x23c
    bool fNoDefaultLibNoted;    // 0x244
    char pad245[0x24c - 0x245];
    LIB* plibObjs;              // 0x24c pseudo library of the object files on the command line
    ST* pst;                    // 0x250
    char pad254[0x3c0 - 0x254];
    bool fBuildingSymtab;       // 0x3c0
    bool f3c1;                  // 0x3c1 /MACHINE is IA64 or X64 (selects the import-library flavour)
    char pad3c2[0x400 - 0x3c2];
    LIB* PlibNew(const wchar_t* szName, unsigned long);
    MOD* PmodNew(const wchar_t*, const wchar_t*, unsigned long, LIB*, bool*, unsigned long);
    void ContribInit();
    friend int __stdcall LibrarianMain(int, unsigned short** const);
private:
    MOD* PmodCreate(const wchar_t*, const wchar_t*, unsigned long, LIB*, unsigned long);
};

class CImplib {                 // import-library builder (cimplib.obj); only its allocation is here (0x68 bytes)
public:
    void* pv00; void* pv04;
    IMAGE* pimage;              // 0x08
    unsigned long f0c, f10, f14, f18, f1c, f20, f24, f28, f2c, f30, f34, f38;
    char pad3c[5];
    bool f41;                   // 0x41 image->f3c1
    char pad42[2];
    unsigned long f44, f48;
    char pad4c[4];
    unsigned long f50, f54, f58;
    unsigned short f5c;
    char pad5e[2];
    unsigned long f60;
    char pad64[4];
    int DefLibMain();
    ~CImplib();
};

class CTickCount {              // elapsed-time reporter (as in lnkmain.cpp); here the dtor is inlined on the normal path
public:
    unsigned long tickStart;    // 0x00
    unsigned long tickEnd;      // 0x04
    FILE* pf;                   // 0x08
    const wchar_t* szLabel;     // 0x0c
    CTickCount* pparent;        // 0x10
    bool fTime;                 // 0x14 /TIME (copied from ticCounter)
    CTickCount(FILE* pfile, CTickCount* pp, const wchar_t* sz)
    {
        pf = pfile;
        pparent = pp;
        szLabel = sz;
        fTime = pp->fTime;
        tickStart = tickEnd = GetTickCount();
    }
    ~CTickCount()
    {
        tickEnd = GetTickCount();
        unsigned long ms = tickEnd - tickStart;
        if (fTime) {
            fwprintf(pf, L"%s: Total time = %d.%03ds\n", szLabel, ms / 1000, ms % 1000);
            fflush(pf);
        }
    }
};
extern CTickCount ticCounter;               // 0x4b2db4

struct StringTableUnique {      // the archive's long-name table ("//" member): data starts after a 4-byte header
    unsigned char* pv;          // 0x00
    unsigned long c;            // 0x04 bytes used
    unsigned long cMax;         // 0x08
    unsigned long x;            // 0x0c
    LHEAPV* plheapv;            // 0x10
};

// data of other modules
extern bool fWarningIsError, fNoLogo, fReproducible, fExceptionsOff;
extern bool g_fVerbose;
extern const wchar_t* szPhase;
extern unsigned short* szCombinedFilenames;     // 0x4a5a78: really a wchar_t[] buffer
extern unsigned short* s_szAltBE;               // 0x4b28c8: really a wchar_t[0x104] buffer (/B2)
extern unsigned long g_cbExeMapView;
extern wchar_t* szReproDir;
extern char* EntryPointName;
extern FILE* pfileReproResponse;
extern const wchar_t* DefFilename;
extern const wchar_t* OutFilename;
extern wchar_t** savArgv;
extern int savArgc;
extern int FileWriteHandle;
extern unsigned long* g_rgMemberStart;          // 0x4a6128
extern MOD* g_pmodCIL;
extern ARGUMENT_LIST* pargFirst;
extern CImplib* g_pimplib;
extern NAME_LIST SwitchArguments;               // 0x4a61d8
extern NAME_LIST ArchiveFilenameArguments;      // 0x4a618c
extern NAME_LIST ObjectFilenameArguments;       // 0x4a6198
extern NAME_LIST ExportSwitches;                // 0x4a61cc
extern NAME_LIST PchMapping;                    // 0x4a6180
extern const wchar_t* szListFile;               // 0x4b2898 /LIST:file
extern const wchar_t* szExtractMember;          // 0x4b289c /EXTRACT:member
extern bool fRemove;                            // 0x4a84ba /REMOVE seen
extern _IMAGE_SECTION_HEADER* GlobalImgSecHdr;  // 0x4b2b28
extern bool fDidInitRgci;                       // 0x4b2b2c
extern unsigned long cGlobalRgciCon;            // 0x4b2b30
extern unsigned long Ext_rgHdr[3];              // 0x4b2ea0: copy of the ST header the sort callbacks read

// other modules' functions (signatures from the PDB names)
ARP* __stdcall ParpParseSz(const wchar_t*, const wchar_t*);                            // 0x422a50
bool __stdcall FGotVal(const ARP*, unsigned short);                                    // 0x432490 regs: eax,ecx
bool __stdcall FNumParp(const ARP*, unsigned short, unsigned long*);                   // 0x422bf0
void __stdcall AddArgumentToList(MOD*, NAME_LIST*, const wchar_t*, const wchar_t*);    // 0x48bad0
void __stdcall CopyFileToReproDir(const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*, bool);  // 0x46b870
void __stdcall SetLTCGArgs(const wchar_t*);                                            // 0x476be0
unsigned short __stdcall wMachineFromSz(const wchar_t*);                               // 0x493180
void __stdcall NoDefaultLib(const wchar_t*, LIBS*);                                    // 0x435220
bool __stdcall FValidSubsystemVersion(unsigned short, _IMAGE_OPTIONAL_HEADER64&, unsigned short, unsigned short, bool);  // 0x4738a0
void __stdcall DisableWarning(unsigned int);                                           // 0x44d700
void __cdecl Message(unsigned int, ...);                                               // 0x44da20
void __stdcall EmitHelp(unsigned int, unsigned int);                                   // 0x493460
void __stdcall PrescanCommandLine(int, unsigned short* const* const, const wchar_t*, const wchar_t*);   // 0x48b960
void __stdcall CheckForReproDir(void);                                                 // 0x46b6b0
void __stdcall CloseReproDir(void);                                                    // 0x46bc00
void __stdcall ParseCommandLine(int, unsigned short* const* const, const wchar_t*, const wchar_t*, bool); // 0x48b9d0
void __stdcall InitImage(IMAGE**);                                                     // 0x421440
void __stdcall PrintLogo(void);                                                        // 0x492ab0
void __stdcall OnExitCleanup(void);                                                    // 0x493590
void __stdcall VerifyObjects(IMAGE*);                                                  // 0x428f40
void __stdcall FreePLIB(LIBS*);                                                        // 0x4271f0
void __stdcall GetTmpFile(unsigned short*, unsigned long);                             // 0x415d30
void __stdcall FreePv(void*);                                                          // 0x412260
void* __stdcall PvAlloc(unsigned int);                                                 // 0x412240
wchar_t* __stdcall SzDup(const wchar_t*);                                              // 0x47d660
wchar_t* __stdcall Strdup(const wchar_t*);                                             // 0x47d520
char* __stdcall SzUtf8Dup(const wchar_t*);                                             // 0x47d770
void __stdcall FreeVirtHeap(LHEAPV*);                                                  // 0x47ce30 regs: eax
int __stdcall SpawnFullBuild(bool, const wchar_t*);                                    // 0x470710
int __stdcall FileOpen(const wchar_t*, int, int, unsigned long);                       // 0x414230
int __stdcall FileClose(int, bool);                                                    // 0x4145d0
long __stdcall FileLength(int);                                                        // 0x414be0
long __stdcall FileSeek(int, long, int);                                               // 0x4122d0
void __stdcall FileRead(int, void*, unsigned int);                                     // 0x4214b0
unsigned int __stdcall FileWrite(int, const void*, unsigned int);                      // 0x412320
unsigned char* __stdcall PbMappedRegion(int, unsigned long, unsigned long);            // 0x415c20 regs: ecx=fd edi=ib
wchar_t* __stdcall ExpandMemberName(const char*, unsigned char*);                      // 0x48c6c0
EXTERNAL** __stdcall RgpexternalSort(ST*, int (__cdecl*)(const void*, const void*));  // 0x4957c0
int __cdecl CompareExternalName(const void*, const void*);                             // 0x495770
int __cdecl CompareExternalModName(const void*, const void*);                          // 0x495710
IObjFile2* __stdcall PObjFileForFile(const wchar_t*, const wchar_t*, IMAGE*, MOD*, bool*, unsigned long, unsigned long, LIB*,
                                     const wchar_t*, const char*, bool, unsigned long*, bool*, bool*);   // 0x482590
unsigned long __stdcall LookupLongName(StringTableUnique*, const char*);               // 0x492030
void __stdcall BuildExternalSymbolTable(IMAGE*, bool*, MOD*, unsigned short);          // 0x490b00
void __stdcall BuildPublicSymbolTable(IMAGE*, bool*, MOD*, unsigned short);            // 0x490930
unsigned long* __stdcall PelementEnumerateNext_HTX(HT*);

// Warning's real shape is Warning(unsigned msg, ...): the PDB's mangled name types the first parameter const wchar_t*
#define WARN1(msg, a)       Warning((const wchar_t*)(msg), (unsigned int)(a))
#define WARN2(msg, a, b)    Warning((const wchar_t*)(msg), (unsigned int)(a), b)

// ---------------------------------------------------------------------------------------------------------

// @ 0x45fb30
void __stdcall LibrarianUsage(void)
{
    EmitHelp(0x2502, 0);
    exit(0x44c);
}

// @ 0x45fb50
void __stdcall ProcessLibrarianSwitches(IMAGE* pimage)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"ProcessLibrarianSwitches";
    bool fWx = false;

    wchar_t rgwchDrv[4], rgwchFName[0x200], rgwchExt[0x100], rgwchDir[0x100], rgwchOut[0x104];
    ARGUMENT_LIST* parg = SwitchArguments.pargHead;

    for (unsigned long iarg = 0; iarg < SwitchArguments.carg; iarg++) {
        if (_wcsicmp(parg->sz, L"def:") == 0)
            parg->sz[3] = 0;                        // "def:" with nothing after it is "def"
        ARP* parp = ParpParseSz(NULL, parg->sz);
        unsigned short i = 0;
        wchar_t* szRepro = Strdup(parg->sz);        // the text written to the repro response file
        bool fCheck = false;                        // warn about unused extra arguments (goto LCheckArgs)
        const wchar_t* sw = parp->szSwitch;
        const wchar_t* sz;
        unsigned long ulVal;
        unsigned int cch;

        if (wcscmp(sw, L"?") == 0)
            LibrarianUsage();

        if (_wcsicmp(sw, L"b2") == 0) {
            if (parp->carg == 0 || parp->rgarg[0].szVal[0] == 0)
                Fatal(NULL, 0x47a, parg->sz);
            wcsncpy_s((wchar_t*)&s_szAltBE, 0x104, parg->sz + 3, _TRUNCATE);
            i = 1;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"Brepro") == 0) {
            fReproducible = true;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"d2") == 0) {
            if (parp->carg == 0 || parp->rgarg[0].szVal[0] == 0)
                Fatal(NULL, 0x47a, parg->sz);
            SetLTCGArgs(parp->rgarg[0].szVal);
            i = parp->carg;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"debugtype") == 0) {
            if (parp->carg == 0 || parp->rgarg[0].szVal[0] == 0)
                Fatal(NULL, 0x47a, parg->sz);
            do {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"cv") != 0)
                    Fatal(NULL, 0x45d, parg->sz);
                WARN1(0x1080, L"/DEBUGTYPE:CV");
                i++;
                pimage->grfDebugType = 1;
            } while (i < parp->carg);
        }
        else if (_wcsicmp(sw, L"def") == 0) {
            pimage->fDef = true;
            if (parp->carg != 0) {
                DefFilename = parg->sz + 4;
                if (szReproDir != NULL) {
                    FreePv(szRepro);
                    szRepro = NULL;
                    CopyFileToReproDir(NULL, NULL, DefFilename, L"/def:", false);
                }
                if (OutFilename == NULL) {
                    _wsplitpath_s(DefFilename, NULL, 0, NULL, 0, rgwchFName, 0x104, NULL, 0);
                    wcscat(rgwchFName, L".lib");
                    OutFilename = SzDup(rgwchFName);
                }
            }
        }
        else if (_wcsicmp(sw, L"entry") == 0) {
            if (parp->carg == 0)
                Fatal(NULL, 0x47a, parg->sz);
            EntryPointName = SzUtf8Dup(parg->sz + 6);
        }
        else if (_wcsicmp(sw, L"expectedoutputsize") == 0) {
            if (!FGotVal(parp, 0))
                Fatal(NULL, 0x47a, parg->sz);
            if (*parp->rgarg[0].szVal != 0 && (!iswdigit(*parp->rgarg[0].szVal) || !FNumParp(parp, 0, &ulVal)))
                Fatal(NULL, 0x47b, parg->sz);
            i = 1;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"export") == 0) {
            if (parp->carg == 0)
                Fatal(NULL, 0x47a, parg->sz);
            AddArgumentToList(NULL, &ExportSwitches, parg->sz + 7, NULL);
        }
        else if (_wcsicmp(sw, L"extract") == 0) {
            if (parp->carg == 0)
                Fatal(NULL, 0x47a, parg->sz);
            if (ArchiveFilenameArguments.carg == 0)
                Fatal(NULL, 0x46b);
            szExtractMember = parg->sz + 8;
        }
        else if (_wcsicmp(sw, L"ignore") == 0) {
            if (!FGotVal(parp, 0))
                Fatal(NULL, 0x47a, parg->sz);
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    Fatal(NULL, 0x45d, parg->sz);
                if (!iswdigit(*parp->rgarg[i].szVal) || !FNumParp(parp, i, &ulVal) || ulVal - 4000 > 999)
                    Fatal(NULL, 0x47b, parg->sz);
                DisableWarning(ulVal);
            }
        }
        else if (_wcsicmp(sw, L"ignoreidl") == 0) {
            pimage->fIgnoreIdl = true;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"include") == 0) {
            if (parp->carg == 0)
                Fatal(NULL, 0x47a, parg->sz);
            bool fNew;
            pimage->pst->LookupExternSz(parg->sz + 8, &fNew);
        }
        else if (_wcsicmp(sw, L"libpath") == 0) {
        }
        else if (_wcsicmp(sw, L"list") == 0) {
            pimage->fList = true;
            if (parp->carg != 0) {
                szListFile = parg->sz + 5;
                if (szReproDir != NULL) {
                    _wsplitpath_s(szListFile, NULL, 0, NULL, 0, rgwchFName, 0x100, rgwchExt, 0x100);
                    FreePv(szRepro);
                    cch = (unsigned int)wcslen(rgwchFName) + (unsigned int)wcslen(rgwchExt) + 10;
                    szRepro = (wchar_t*)PvAlloc(cch * 2);
                    swprintf_s(szRepro, cch, L"list:.\\%s%s", rgwchFName, rgwchExt);
                }
            }
        }
        else if (_wcsicmp(sw, L"ltcg") == 0) {
            pimage->fLtcg = true;
        }
        else if (_wcsicmp(sw, L"machine") == 0) {
            if (!FGotVal(parp, 0))
                Fatal(NULL, 0x47a, parg->sz);
            sz = parp->rgarg[0].szVal;
            i = 1;
            unsigned short w = wMachineFromSz(sz);
            pimage->Machine = w;
            if (w == 0)
                WARN2(0xfac, sz, L"ARM, EBC, IA64, MIPS, MIPS16, MIPSFPU, MIPSFPU16, SH4, THUMB, X64, or X86");
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"name") == 0) {
            if (parp->carg == 0)
                Fatal(NULL, 0x47a, parg->sz);
            _wsplitpath_s(parg->sz + 5, rgwchDrv, 3, rgwchDir, 0x100, rgwchFName, 0x100, rgwchExt, 0x100);
            if (rgwchDrv[0] != 0 || rgwchDir[0] != 0)
                WARN1(0xffd, L"/NAME");
            if (rgwchExt[0] == 0)
                wcscpy(rgwchExt, L".dll");
            _wmakepath_s(rgwchOut, 0x104, NULL, NULL, rgwchFName, rgwchExt);
            pimage->szName = SzDup(rgwchOut);
        }
        else if (_wcsicmp(sw, L"nodefaultlib") == 0 || _wcsicmp(sw, L"nod") == 0) {
            if (parp->carg == 0) {
                pimage->fNoDefaultLib = true;
                if (!pimage->fNoDefaultLibNoted) {
                    if (g_fVerbose)
                        Message(0x2337);
                    pimage->fNoDefaultLibNoted = true;
                }
            } else {
                NoDefaultLib(parg->sz + (_wcsicmp(sw, L"nod") != 0 ? 13 : 4), NULL);
            }
        }
        else if (_wcsicmp(sw, L"nologo") == 0) {
            fNoLogo = true;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"noltcgoptref") == 0) {
            pimage->fNoLtcgOptRef = true;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"out") == 0) {
            if (parp->carg == 0)
                Fatal(NULL, 0x47a, parg->sz);
            OutFilename = parg->sz + 4;
            if (szReproDir != NULL) {
                _wsplitpath_s(OutFilename, NULL, 0, NULL, 0, rgwchFName, 0x200, rgwchExt, 0x100);
                FreePv(szRepro);
                cch = (unsigned int)wcslen(rgwchFName) + (unsigned int)wcslen(rgwchExt) + 9;
                szRepro = (wchar_t*)PvAlloc(cch * 2);
                swprintf_s(szRepro, cch, L"out:\".\\%s%s\"", rgwchFName, rgwchExt);
            }
        }
        else if (_wcsicmp(sw, L"pchmap") == 0) {
            if (!FGotVal(parp, 0))
                Fatal(NULL, 0x47a, parg->sz);
            wchar_t* szT = Strdup(parp->rgarg[0].szVal);
            wchar_t* pch = wcschr(szT, L'=');
            if (pch == NULL || pch == szT || pch[1] == 0)
                Fatal(NULL, 0x45d, parg->sz);
            AddArgumentToList(NULL, &PchMapping, szT, NULL);
            i = parp->carg;
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"remove") == 0) {
            if (parp->carg == 0)
                Fatal(NULL, 0x47a, parg->sz);
            fRemove = true;
        }
        else if (_wcsicmp(sw, L"subsystem") == 0) {
            if (!FGotVal(parp, 0))
                Fatal(NULL, 0x47a, parg->sz);
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    Fatal(NULL, 0x45d, parg->sz);
                sz = parp->rgarg[i].szVal;
                if (i == 0) {
                    if (_wcsicmp(sz, L"console") == 0) {
                        pimage->Subsystem = 3;
                    } else if (_wcsicmp(sz, L"efi_application") == 0) {
                        pimage->Subsystem = 10;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"efi_boot_service_driver") == 0) {
                        pimage->Subsystem = 11;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"efi_rom") == 0) {
                        pimage->Subsystem = 13;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"efi_runtime_driver") == 0) {
                        pimage->Subsystem = 12;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"native") == 0) {
                        pimage->Subsystem = 1;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"posix") == 0) {
                        pimage->Subsystem = 7;
                    } else if (_wcsicmp(sz, L"windows") == 0) {
                        pimage->Subsystem = 2;
                    } else if (_wcsicmp(sz, L"windowsce") == 0) {
                        pimage->Subsystem = 9;
                        pimage->fWindowsCE = true;
                    } else if (_wcsicmp(sz, L"xbox") == 0) {
                        pimage->Subsystem = 14;
                    } else if (_wcsicmp(sz, L"boot_application") == 0) {
                        pimage->Subsystem = 0x10;
                    } else {
                        Fatal(NULL, 0x45d, parg->sz);
                    }
                } else {
                    unsigned int ulMajor, ulMinor = 0;
                    if (i != 1)
                        Fatal(NULL, 0x45d, parg->sz);
                    wchar_t* pch = wcschr((wchar_t*)sz, L'.');
                    if ((pch != NULL && (swscanf_s(pch + 1, L"%u", &ulMinor) != 1 || ulMinor > 0xffff)) ||
                        swscanf_s(sz, L"%u", &ulMajor) != 1 || ulMajor > 0xffff)
                        Fatal(NULL, 0x47b, parg->sz);
                    if (FValidSubsystemVersion(pimage->Subsystem, *(_IMAGE_OPTIONAL_HEADER64*)0, (unsigned short)ulMajor, (unsigned short)ulMinor, false)) {
                        pimage->MajorSubsystemVersion = (unsigned short)ulMajor;
                        pimage->MinorSubsystemVersion = (unsigned short)ulMinor;
                    } else {
                        WARN1(0xfaa, sz);
                    }
                }
            }
        }
        else if (_wcsicmp(sw, L"verbose") == 0) {
            if (FGotVal(parp, 0)) {
                for (; i < parp->carg; i++) {
                    if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"lib") != 0)
                        Fatal(NULL, 0x45d, parg->sz);
                    pimage->grfVerbose |= 1;
                }
            } else {
                g_fVerbose = true;
                pimage->grfVerbose = 0x1f;
                fCheck = true;
            }
        }
        else if (_wcsicmp(sw, L"wx") == 0) {
            fWx = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    Fatal(NULL, 0x45d, parg->sz);
                fWx = false;
            }
            fCheck = true;
        }
        else if (_wcsicmp(sw, L"xoff") == 0) {
            fExceptionsOff = true;
            fCheck = true;
        }
        else {
            WARN1(0xfcc, parg->sz);                 // unknown switch
        }

        if (fCheck && i < parp->carg)
            WARN1(0xfd8, parg->sz);                 // more arguments than the switch takes

        parg = parg->pargNext;
        if (szReproDir != NULL && szRepro != NULL)
            fwprintf(pfileReproResponse, L"/%s\r\n", szRepro);
        FreePv(szRepro);
    }
    if (fWx)
        fWarningIsError = true;
    szPhase = szPhaseSave;
}

// @ 0x460a10
void __stdcall ListLibrary(LIB* plib)
{
    const wchar_t* szPhaseSave = szPhase;
    FILE* pf = NULL;
    szPhase = L"ListLibrary";
    if (szListFile != NULL) {
        pf = _wfsopen(szListFile, L"wt", _SH_DENYWR);
        if (pf == NULL)
            Fatal(NULL, 0x450, szListFile);
    }
    MOD* pmod = NULL;
    for (;;) {
        if (plib != NULL)
            pmod = (pmod == NULL) ? plib->pmodFirst : pmod->pmodNext;
        if (pmod == NULL)
            break;
        if (pf == NULL)
            StdOutPrintf(L"%s\n", pmod->szName);
        else
            fwprintf(pf, L"%s\n", pmod->szName);
    }
    szPhase = szPhaseSave;
}

// @ 0x460ac0  regs: esi=pimage
void __stdcall ExtractMember(IMAGE* pimage)
{
    const wchar_t* szPhaseSave = szPhase;
    LIBS* plibs = &pimage->libs;
    LIB* plib = plibs->plibFirst;
    szPhase = L"ExtractMember";
    char hdr[0x3c];
    wchar_t rgwchExt[0x100], rgwchFName[0x200];
    unsigned long cb;

    int fd = FileOpen(plib->szName, 0x8000, 0, 0);
    long cbFile = FileLength(fd);
    unsigned long ib = 8;
    if (cbFile > 8) {
        do {
            FileSeek(fd, ib, SEEK_SET);
            FileRead(fd, hdr, 0x3c);
            if (sscanf_s(hdr + 0x30, "%u", &cb) != 1)
                Fatal(plib->szName, 0x467);
            wchar_t* szMember = ExpandMemberName(plib->szLongNames, (unsigned char*)hdr);
            if (szMember == NULL)
                Fatal(plib->szName, 0x467);
            if (lstrcmpiW(szExtractMember, szMember) == 0) {
                if (OutFilename == NULL) {
                    _wsplitpath_s(szMember, NULL, 0, NULL, 0, rgwchFName, 0x200, rgwchExt, 0x100);
                    wcscat(rgwchFName, rgwchExt);
                    OutFilename = SzDup(rgwchFName);
                }
                FileWriteHandle = FileOpen(OutFilename, 0x8302, 0x180, 0);
                unsigned char* pb = PbMappedRegion(FileWriteHandle, 0, cb);
                if (pb != NULL) {
                    FileRead(fd, pb, cb);
                } else {
                    unsigned long cbLeft = cb;
                    do {
                        unsigned int cbChunk = cbLeft > 0x200 ? 0x200 : cbLeft;
                        FileRead(fd, rgwchFName, cbChunk);
                        FileWrite(FileWriteHandle, rgwchFName, cbChunk);
                        cbLeft -= cbChunk;
                    } while (cbLeft != 0);
                }
                FreePLIB(plibs);
                FileClose(FileWriteHandle, true);
                FileClose(fd, false);
                exit(0);
            }
            FreePv(szMember);
            ib += 0x3c + cb;
            if (ib & 1)
                ib++;
        } while ((long)ib < cbFile);
    }
    FileClose(fd, false);
    WARN1(0xfae, szExtractMember);
    szPhase = szPhaseSave;
}

// @ 0x460e40  regs: ecx=pimage esi, ret 4
LIB* __stdcall AddArchiveArg(IMAGE* pimage, const wchar_t* szArchive)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"AddArchiveArg";
    char hdr[0x3c];
    unsigned long cb;

    LIB* plib = pimage->PlibNew(szArchive, 0);
    wcscpy((wchar_t*)&szCombinedFilenames, plib->szName);
    int fd = FileOpen(plib->szName, 0x8000, 0, 0);
    plib->ReadSpecialLinkerInterfaceMembers(fd);
    unsigned long ib = 8;
    long cbFile = FileLength(fd);
    if ((long)ib < cbFile) {
        do {
            FileSeek(fd, ib, SEEK_SET);
            FileRead(fd, hdr, 0x3c);
            if (sscanf_s(hdr + 0x30, "%u", &cb) != 1)
                Fatal(plib->szName, 0x467);
            if (strncmp(hdr, "/               ", 0x10) != 0 && strncmp(hdr, "//              ", 0x10) != 0) {
                wchar_t* szMember = ExpandMemberName(plib->szLongNames, (unsigned char*)hdr);
                if (szMember == NULL)
                    Fatal(szArchive, 0x467);
                pimage->PmodNew(szMember, NULL, ib + 0x3c, plib, NULL, cb);
            }
            ib += 0x3c + cb;
            if (ib & 1)
                ib++;
        } while ((long)ib < cbFile);
    }
    FileClose(fd, true);
    szPhase = szPhaseSave;
    return plib;
}

// @ 0x461070  regs: ecx=pimage, ret 4
bool __stdcall FRemoveModule(IMAGE* pimage, const wchar_t* szModule)
{
    const wchar_t* szPhaseSave = szPhase;
    LIB* plibHead = pimage->libs.plibFirst;
    szPhase = L"FRemoveModule";
    bool fRemoved = false;

    LIB* plib = NULL;
    for (;;) {
        plib = (plib == NULL) ? plibHead : plib->plibNext;
        if (plib == NULL)
            break;
        if ((plib->flags & 0x10) == 0) {
            MOD* pmod = NULL;
            MOD** ppmod = &plib->pmodFirst;
            for (;;) {
                pmod = (pmod == NULL) ? plib->pmodFirst : pmod->pmodNext;
                if (pmod == NULL)
                    break;
                if (lstrcmpiW(szModule, pmod->szName) == 0) {
                    fRemoved = true;
                    *ppmod = pmod->pmodNext;        // unlink
                } else {
                    ppmod = &pmod->pmodNext;
                }
            }
        }
    }
    szPhase = szPhaseSave;
    return fRemoved;
}

struct HTENUMX {                // the enumeration state CountExternTable pushes on the table (HTENUM plus the saved one)
    unsigned int ibucket, celement;
    ELEMENT* pelement;
    HTENUM* penumPrev;
};

// @ 0x461120  regs: ebx=pst, ret 12
unsigned long __stdcall CountExternTable(ST* pst, unsigned long* pcDefault, unsigned long* pcIndir, unsigned long* pcWeak)
{
    const wchar_t* szPhaseSave = szPhase;
    HT* pht = pst->pht;
    HTENUM* penumSaved = pht->penum;
    unsigned long cDefault = 0, cIndir = 0, cWeak = 0, cTotal = 0;
    szPhase = L"CountExternTable";

    HTENUMX* penum = (HTENUMX*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(HTENUMX));
    if (penum == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    pht->penum = (HTENUM*)penum;
    penum->penumPrev = penumSaved;
    penum->ibucket = 0;
    penum->celement = 0;
    penum->pelement = NULL;

    ELEMENT* pel;
    while ((pel = PelementEnumerateNext_HT(pht)) != NULL && pel->pv != NULL) {
        unsigned int flags = *(unsigned int*)pel->pv;
        if ((flags & 0x4001) != 0) {
            cTotal++;
            if ((flags & 0x100000) != 0)
                cWeak++;
            else if ((flags & 0x2000) != 0)
                cDefault++;
            if ((flags & 0x8000) != 0)
                cIndir++;
        }
    }
    HTENUMX* penumTop = (HTENUMX*)pst->pht->penum;
    pst->pht->penum = penumTop->penumPrev;
    HeapFree(Heap::hheap, 0, penumTop);

    *pcDefault = cDefault;
    if (pcIndir != NULL)
        *pcIndir = cIndir;
    if (pcWeak != NULL)
        *pcWeak = cWeak;
    szPhase = szPhaseSave;
    return cTotal;
}

// @ 0x461230
void __stdcall EmitStrings(int fd, ST* pst, bool fByName)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"EmitStrings";
    EXTERNAL** rgpext;

    if (fByName) {
        if (pst->rgpextByName == NULL) {
            Ext_rgHdr[0] = (unsigned long)pst->pb;
            Ext_rgHdr[1] = pst->cb;
            Ext_rgHdr[2] = pst->cbAlloc;
            pst->rgpextByName = RgpexternalSort(pst, CompareExternalName);
        }
        rgpext = pst->rgpextByName;
    } else {
        if (pst->rgpextByMod == NULL) {
            Ext_rgHdr[0] = (unsigned long)pst->pb;
            Ext_rgHdr[1] = pst->cb;
            Ext_rgHdr[2] = pst->cbAlloc;
            pst->rgpextByMod = RgpexternalSort(pst, CompareExternalModName);
        }
        rgpext = pst->rgpextByMod;
    }
    unsigned int cext = pst->pht->celement;
    for (unsigned int i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 0x102000) == 0 && (pext->flags & 0x4001) != 0) {
            const char* szName = (const char*)pst->pb + pext->ibName;
            FileWrite(fd, szName, (unsigned int)strlen(szName) + 1);
        }
    }
    szPhase = szPhaseSave;
}

// @ 0x461360  regs: ecx=szName, ret 24 (the last parameter is unused)
void __stdcall WriteMemberHeader(int fd, const char* szName, bool fLongName, __int64 tm, unsigned short mode, long cb,
                                 _IMAGE_ARCHIVE_MEMBER_HEADER* /*unused*/)
{
    const wchar_t* szPhaseSave = szPhase;
    char hdr[0x3c];
    szPhase = L"WriteMemberHeader";
    memset(hdr, 0, sizeof(hdr));

    size_t cchName = strlen(szName);
    if (!fLongName) {
        memcpy(hdr, szName, cchName);
        hdr[cchName] = '/';
    } else {
        hdr[0] = '/';
        memcpy(hdr + 1, szName, cchName);
    }
    memset(hdr + cchName + 1, ' ', 0x10 - (cchName + 1));
    sprintf_s(hdr + 0x10, 0xd, "%-12d", (int)tm);           // date
    memset(hdr + 0x1c, ' ', 12);                            // user and group ids
    sprintf_s(hdr + 0x28, 9, "%-8ho", (unsigned int)mode);
    sprintf_s(hdr + 0x30, 0xb, "%-10d", cb);
    hdr[0x3a] = '`';
    hdr[0x3b] = '\n';
    FileWrite(fd, hdr, 0x3c);
    szPhase = szPhaseSave;
}

// @ 0x4614d0  regs: eax=pst ecx=fd, ret 8
void __stdcall EmitOffsets(int fd, ST* pst, bool fByName)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"EmitOffsets";
    EXTERNAL** rgpext;

    if (!fByName) {
        if (pst->rgpextByMod == NULL) {
            Ext_rgHdr[0] = (unsigned long)pst->pb;
            Ext_rgHdr[1] = pst->cb;
            Ext_rgHdr[2] = pst->cbAlloc;
            pst->rgpextByMod = RgpexternalSort(pst, CompareExternalModName);
        }
        rgpext = pst->rgpextByMod;
    } else {
        if (pst->rgpextByName == NULL) {
            Ext_rgHdr[0] = (unsigned long)pst->pb;
            Ext_rgHdr[1] = pst->cb;
            Ext_rgHdr[2] = pst->cbAlloc;
            pst->rgpextByName = RgpexternalSort(pst, CompareExternalName);
        }
        rgpext = pst->rgpextByName;
    }
    unsigned int cext = pst->pht->celement;
    for (unsigned int i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 0x102000) == 0 && (pext->flags & 0x4001) != 0) {
            if (!fByName) {
                unsigned long ibBE = _byteswap_ulong(g_rgMemberStart[pext->iMember]);   // first member: big-endian offsets
                FileWrite(fd, &ibBE, 4);
            } else {
                FileWrite(fd, &pext->iMember, 2);                                       // second member: indices
            }
        }
    }
    szPhase = szPhaseSave;
}

// @ 0x461670  regs: ecx=pimage, ret 12
unsigned long __stdcall BuildLinkerMember(IMAGE* pimage, __int64 tm, unsigned long cMembers)
{
    ST* pst = pimage->pst;
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"BuildLinkerMember";
    unsigned long cNoDef;

    // first linker member: big-endian count, offsets, then the names
    unsigned long cSyms = CountExternTable(pst, &cNoDef, NULL, NULL);
    long cPublics = cSyms - cNoDef;
    FileSeek(FileWriteHandle, 0x3c, SEEK_CUR);                  // header comes last
    unsigned long cBE = _byteswap_ulong(cPublics);
    FileWrite(FileWriteHandle, &cBE, 4);
    FileSeek(FileWriteHandle, cPublics * 4, SEEK_CUR);          // offsets: EmitOffsets fills them in later
    EmitStrings(FileWriteHandle, pst, false);
    unsigned long ibEnd = FileSeek(FileWriteHandle, 0, SEEK_CUR);
    FileSeek(FileWriteHandle, 8, SEEK_SET);
    WriteMemberHeader(FileWriteHandle, "", false, tm, 0, ibEnd - 0x44, NULL);
    FileSeek(FileWriteHandle, ibEnd, SEEK_SET);
    if (ibEnd & 1)
        FileWrite(FileWriteHandle, "\n", 1);

    // second linker member: member count, offsets, symbol count, indices, names
    unsigned long ibSecond = FileSeek(FileWriteHandle, 0, SEEK_CUR);
    FileSeek(FileWriteHandle, 0x3c, SEEK_CUR);
    FileWrite(FileWriteHandle, &cMembers, 4);
    FileSeek(FileWriteHandle, cMembers * 4, SEEK_CUR);
    FileWrite(FileWriteHandle, &cPublics, 4);
    FileSeek(FileWriteHandle, cPublics * 2, SEEK_CUR);
    EmitStrings(FileWriteHandle, pst, true);
    ibEnd = FileSeek(FileWriteHandle, 0, SEEK_CUR);
    FileSeek(FileWriteHandle, ibSecond, SEEK_SET);
    WriteMemberHeader(FileWriteHandle, "", false, tm, 0, ibEnd - ibSecond - 0x3c, NULL);
    FileSeek(FileWriteHandle, ibEnd, SEEK_SET);
    if (ibEnd & 1)
        FileWrite(FileWriteHandle, "\n", 1);
    szPhase = szPhaseSave;
    return ibSecond;
}

// @ 0x461cf0
void __stdcall BuildLibrary(IMAGE* pimage, bool fTemp)
{
    ST* pst = pimage->pst;
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"BuildLibrary";
    StringTableUnique stLongNames;
    stLongNames.pv = NULL; stLongNames.c = 0; stLongNames.cMax = 0; stLongNames.x = 0; stLongNames.plheapv = NULL;
    __int64 tm;
    char hdr[0x3c];
    char szShort[0x10];
    struct _stat64i32 st;

    _tzset();
    if (fReproducible)
        tm = -1;
    else
        tm = _time64(NULL);

    GlobalImgSecHdr = (_IMAGE_SECTION_HEADER*)VirtualAlloc(NULL, 20000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (GlobalImgSecHdr == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    cGlobalRgciCon = 500;
    fDidInitRgci = true;

    // pass 1: read every member's symbols, collect the long names
    unsigned long cMembers = 0;
    LIB* plib = NULL;
    for (;;) {
        plib = (plib == NULL) ? pimage->libs.plibFirst : plib->plibNext;
        if (plib == NULL)
            break;
        unsigned short wMember = (unsigned short)(cMembers + 1);
        MOD* pmod = NULL;
        for (;;) {
            pmod = (pmod == NULL) ? plib->pmodFirst : pmod->pmodNext;
            if (pmod == NULL)
                break;
            if ((cMembers & 0xffff) + 1 > 0xffff)
                Fatal(NULL, 0x4a5, 0xffff);
            IObjFile2* pobj;
            if (plib == pimage->plibObjs)
                pobj = PObjFileForFile(pmod->szFile, pmod->szName, pimage, pmod, NULL, 0, 0, NULL, NULL, NULL, false, NULL, NULL, NULL);
            else
                pobj = PObjFileForFile(plib->szName, plib->szName, pimage, pmod, (bool*)pmod->ibMember, pmod->cbMember, (unsigned long)plib, NULL, NULL, NULL, false, NULL, NULL, NULL);
            pmod->Init(pimage, 0, pobj, false, 0);
            pmod->pobj->GetFileHeader(&pimage->Machine);
            void* pvInfo = NULL;
            if (pmod->pobj->GetInfo(&pvInfo) < 0)
                pmod->Fatal(0x4d2);
            if (!pimage->fLtcg)
                pmod->GetCOFFObj(pimage);

            char* szUtf8 = SzUtf8Dup(pmod->szName);
            if (strlen(szUtf8) > 15)
                LookupLongName(&stLongNames, szUtf8);
            HeapFree(Heap::hheap, 0, szUtf8);

            pimage->fBuildingSymtab = true;
            if (!pimage->fLtcg) {
                if (pvInfo == NULL) {
                    pmod->PostNote(0x1793);             // not an IL object: rebuild with /LTCG
                    OnExitCleanup();
                    ExitProcess(SpawnFullBuild(false, L"/LTCG"));
                }
                BuildExternalSymbolTable(pimage, NULL, pmod, wMember);
            } else {
                BuildPublicSymbolTable(pimage, NULL, pmod, wMember);
            }
            pimage->fBuildingSymtab = false;
            if (pimage->fLtcg)
                pmod->GetCOFFObj(pimage);
            if (!pmod->fBc0)
                pmod->pobj->ReleaseA(0);
            else
                pmod->pobj->ReleaseB(0);
            cMembers++;
            wMember++;
        }
    }
    cMembers &= 0xffff;
    if (cMembers == 0) {
        if (fTemp)
            OutFilename = NULL;
        Fatal(NULL, 0x488);
    }
    *(unsigned short*)&szCombinedFilenames = 0;

    // the archive: signature, the two linker members, the long names member
    FileWrite(FileWriteHandle, "!<arch>\n", 8);
    unsigned long ibSecond = BuildLinkerMember(pimage, tm, cMembers);
    if (stLongNames.c != 0) {
        szPhase = L"BuildLibrary.EmitLongNames";
        unsigned long cbNames = stLongNames.c - 4;
        WriteMemberHeader(FileWriteHandle, "/", true, tm, 0, cbNames, NULL);
        FileWrite(FileWriteHandle, stLongNames.pv + 4, cbNames);
        if (cbNames & 1)
            FileWrite(FileWriteHandle, "\n", 1);
    }

    // pass 2: copy every member
    szPhase = L"BuildLibrary.EmitMember";
    g_rgMemberStart = (unsigned long*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cMembers * 4 + 0x10);
    if (g_rgMemberStart == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long iMember = 0;
    plib = NULL;
    for (;;) {
        plib = (plib == NULL) ? pimage->libs.plibFirst : plib->plibNext;
        if (plib == NULL)
            break;
        MOD* pmod = NULL;
        for (;;) {
            pmod = (pmod == NULL) ? plib->pmodFirst : pmod->pmodNext;
            if (pmod == NULL)
                break;
            if (pmod == g_pmodCIL)
                continue;
            pmod->SzComName(NULL, 0);
            if (g_fVerbose)
                StdOutPrintf(L"Appending %s\n", pmod->szName);

            const char* szNameField;
            char* szUtf8 = SzUtf8Dup(pmod->szName);
            bool fLong = strlen(szUtf8) > 15;
            szNameField = szUtf8;
            if (fLong) {
                unsigned long ibLong = LookupLongName(&stLongNames, szUtf8);
                _ultoa_s(ibLong - 4, szShort, 0x10, 10);
                HeapFree(Heap::hheap, 0, szUtf8);
                szNameField = szShort;
            }

            const wchar_t* szFile = (pmod->plib->flags & 0x10) ? pmod->szFile : pmod->plib->szName;
            int fdMember = FileOpen(szFile, 0x8000, 0, 0);

            __int64 tmMember;
            unsigned short modeMember;
            unsigned long cbMember;
            if (pmod->plib->flags & 0x10) {             // an object file: take the times from the file system
                if (_wstat64i32(szFile, &st) == -1) {
                    modeMember = 0;
                    tmMember = tm;
                } else {
                    modeMember = st.st_mode;
                    tmMember = st.st_mtime;
                }
                cbMember = FileLength(fdMember);
            } else {                                    // an archive member: read its header
                unsigned int dwDate;
                unsigned short wMode;
                FileSeek(fdMember, pmod->ibMember - 0x3c, SEEK_SET);
                FileRead(fdMember, hdr, 0x3c);
                if (sscanf_s(hdr + 0x10, "%u", &dwDate) != 1)
                    dwDate = (unsigned int)tm;
                if (sscanf_s(hdr + 0x28, "%ho", &wMode) != 1)
                    wMode = 0;
                if (sscanf_s(hdr + 0x30, "%u", &cbMember) != 1)
                    Fatal(plib->szName, 0x467);
                tmMember = dwDate;
                modeMember = wMode;
            }

            g_rgMemberStart[(iMember & 0xffff) + 1] = FileSeek(FileWriteHandle, 0, SEEK_CUR);
            WriteMemberHeader(FileWriteHandle, szNameField, fLong, tmMember, modeMember, cbMember, NULL);
            if (szNameField != szShort)
                HeapFree(Heap::hheap, 0, (void*)szNameField);

            unsigned char* pbRegion = PbMappedRegion(fdMember, 0, cbMember);
            if (pbRegion == NULL) {
                unsigned char rgb[0x200];
                unsigned long cbLeft = cbMember;
                do {
                    unsigned int cbChunk = cbLeft > 0x200 ? 0x200 : cbLeft;
                    FileRead(fdMember, rgb, cbChunk);
                    FileWrite(FileWriteHandle, rgb, cbChunk);
                    cbLeft -= cbChunk;
                } while (cbLeft != 0);
            } else {
                FileRead(fdMember, pbRegion, cbMember);
                FileSeek(FileWriteHandle, cbMember, SEEK_CUR);
            }
            if (cbMember & 1)
                FileWrite(FileWriteHandle, "\n", 1);
            FileClose(fdMember, false);
            iMember++;
        }
    }
    *(unsigned short*)&szCombinedFilenames = 0;
    if (stLongNames.pv != NULL) {
        HeapFree(Heap::hheap, 0, stLongNames.pv);
        stLongNames.pv = NULL;
        stLongNames.cMax = 0;
        stLongNames.c = 0;
    }
    FreeVirtHeap(stLongNames.plheapv);

    // go back and fill in the offsets of both linker members
    if (pst->pht->celement != 0) {
        szPhase = L"BuildLibrary.EmitOffsets";
        FileSeek(FileWriteHandle, 0x48, SEEK_SET);
        EmitOffsets(FileWriteHandle, pst, false);
        FileSeek(FileWriteHandle, ibSecond + 0x40, SEEK_SET);
        FileWrite(FileWriteHandle, g_rgMemberStart + 1, cMembers * 4);
        FileSeek(FileWriteHandle, 4, SEEK_CUR);
        EmitOffsets(FileWriteHandle, pst, true);
    }
    HeapFree(Heap::hheap, 0, g_rgMemberStart);
    szPhase = szPhaseSave;
}

// @ 0x4629c0  regs: ecx=pimage
int __stdcall DefLibMain(IMAGE* pimage)
{
    CTickCount tic(stdout, &ticCounter, L"LibDef");
    CImplib* pimplib = (CImplib*)PvAllocInl(sizeof(CImplib));
    pimplib->pv00 = NULL;
    pimplib->pv04 = NULL;
    pimplib->pimage = pimage;
    pimplib->f0c = 0; pimplib->f10 = 0; pimplib->f14 = 0;
    pimplib->f44 = 0; pimplib->f48 = 0;
    pimplib->f50 = 0; pimplib->f54 = 0;
    pimplib->f5c = 0;
    pimplib->f18 = 0; pimplib->f1c = 0; pimplib->f20 = 0; pimplib->f24 = 0;
    pimplib->f28 = 0; pimplib->f2c = 0; pimplib->f30 = 0; pimplib->f34 = 0; pimplib->f38 = 0;
    pimplib->f58 = 0;
    pimplib->f60 = 0;
    pimplib->f41 = pimage->f3c1;
    g_pimplib = pimplib;
    int rc = pimplib->DefLibMain();
    pimplib = g_pimplib;
    if (g_pimplib != NULL) {
        pimplib->~CImplib();
        HeapFree(Heap::hheap, 0, pimplib);
    }
    g_pimplib = NULL;
    return rc;
}

// @ 0x462b20
int __stdcall LibrarianMain(int argc, unsigned short** const argv)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"LibrarianMain";
    bool fTemp = false;
    IMAGE* pimage;
    wchar_t rgwchDrv[4], rgwchDir[0x100], rgwchFName[0x100], rgwchPath[0x207], rgwchOut[0x104], rgwchTmp[0x104];

    if (argc < 2)
        LibrarianUsage();
    PrescanCommandLine(argc, argv, L"_LIB_", L"_PRELIB_");
    CheckForReproDir();
    ParseCommandLine(argc, argv, L"_PRELIB_", L"_LIB_", false);
    InitImage(&pimage);
    pimage->Subsystem = 0;
    pimage->Machine = 0;
    ProcessLibrarianSwitches(pimage);
    PrintLogo();
    savArgc = argc;
    savArgv = argv;

    if (pimage->fDef) {
        if (ObjectFilenameArguments.carg != 0)
            VerifyObjects(pimage);
        if (pimage->Machine == 0) {
            pimage->Machine = 0x14c;
            WARN1(0xfe4, L"X86");
        }
        if (pimage->Machine != 0x200 && pimage->Machine != 0x8664) {
            pimage->f3c1 = false;
            return DefLibMain(pimage);
        }
        pimage->f3c1 = true;
        return DefLibMain(pimage);
    }

    pimage->ContribInit();
    if (ObjectFilenameArguments.carg == 0 && ArchiveFilenameArguments.carg == 0) {
        if (szReproDir != NULL)
            CloseReproDir();
        return 0;
    }

    ARGUMENT_LIST* parg = ArchiveFilenameArguments.pargHead;
    for (unsigned int i = 0; i < ArchiveFilenameArguments.carg; i++) {
        if (szReproDir != NULL)
            CopyFileToReproDir(NULL, NULL, parg->sz, L"", false);
        AddArchiveArg(pimage, parg->sz);
        parg = parg->pargNext;
    }
    *(unsigned short*)&szCombinedFilenames = 0;

    if (pimage->fList) {
        if (pimage->libs.plibFirst != NULL)
            ListLibrary(pimage->libs.plibFirst);
    }
    else if (szExtractMember != NULL) {
        ExtractMember(pimage);
        FreePLIB(&pimage->libs);
    }
    else {
        if (OutFilename == NULL) {
            _wsplitpath_s(pargFirst->sz, rgwchDrv, 3, rgwchDir, 0x100, rgwchFName, 0x100, NULL, 0);
            _wmakepath_s(rgwchPath, 0x207, rgwchDrv, rgwchDir, rgwchFName, L".lib");
            OutFilename = SzDup(rgwchPath);
        }
        wchar_t* szFull = _wfullpath(NULL, OutFilename, 0);
        if (szFull == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        wcscpy(rgwchOut, OutFilename);

        // an input library with the output's name: write to a temporary file and move it over at the end
        for (LIB* plib = pimage->libs.plibFirst; plib != NULL; plib = plib->plibNext) {
            _wfullpath(rgwchTmp, plib->szName, 0x104);
            if (lstrcmpiW(rgwchTmp, szFull) == 0) {
                fTemp = true;
                GetTmpFile(rgwchOut, 0x104);
                break;
            }
        }
        free(szFull);
        FileWriteHandle = FileOpen(rgwchOut, 0x8302, 0x180, g_cbExeMapView);
        const wchar_t* szOutSaved = OutFilename;
        if (fTemp)
            OutFilename = NULL;

        if (ObjectFilenameArguments.carg != 0) {
            VerifyObjects(pimage);
            LIB* plibObjs = pimage->PlibNew(NULL, 0);
            pimage->plibObjs = plibObjs;
            plibObjs->flags |= 0x10;
            parg = ObjectFilenameArguments.pargHead;
            for (unsigned int i = 0; i < ObjectFilenameArguments.carg; i++) {
                if (szReproDir != NULL)
                    CopyFileToReproDir(NULL, NULL, parg->szOrig, L"", false);
                if (FRemoveModule(pimage, parg->sz))
                    Message(0x233d, parg->sz);
                wcscpy((wchar_t*)&szCombinedFilenames, parg->sz);
                MOD* pmod;
                for (pmod = pimage->plibObjs->pmodFirst; pmod != NULL; pmod = pmod->pmodNext)
                    if (lstrcmpiW(parg->sz, pmod->szName) == 0)
                        break;
                bool fNew = (pmod == NULL);
                if (fNew)
                    pimage->PmodCreate(parg->sz, parg->szOrig, 0, NULL, 0);
                if (!fNew)
                    WARN1(0xfca, parg->sz);                     // duplicate object file
                parg = parg->pargNext;
            }
            *(unsigned short*)&szCombinedFilenames = 0;
        }

        if (fRemove && SwitchArguments.carg != 0) {
            parg = SwitchArguments.pargHead;
            for (unsigned int i = 0; i < SwitchArguments.carg; i++) {
                if (_wcsnicmp(parg->sz, L"remove:", 7) == 0 && !FRemoveModule(pimage, parg->sz + 7))
                    WARN1(0xfae, parg->sz + 7);
                parg = parg->pargNext;
            }
        }
        OutFilename = szOutSaved;
        BuildLibrary(pimage, fTemp);
        OnExitCleanup();
        if (fTemp && !MoveFileExW(rgwchOut, OutFilename, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH))
            Fatal(NULL, 0x45a, OutFilename);
        szPhase = szPhaseSave;
        return 0;
    }
    if (szReproDir != NULL) {
        if (pfileReproResponse != NULL)
            fclose(pfileReproResponse);
        szReproDir = NULL;
    }
    return 0;
}
