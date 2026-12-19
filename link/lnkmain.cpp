// link.exe lnkmain.obj: the linker's switch parser (ProcessLinkerSwitches), LinkerMain and the incremental-link checks.
// 17 functions at 0x46bc40..0x471920 (0x4718e0 has three ICF aliases). First draft from the disassembly and Ghidra's C.
// Build: see lnkmain.md.
#include "link.h"
#include <process.h>
#include <wchar.h>

/* local declarations: to merge into the shared headers */

typedef unsigned short WCHAR16;
class IMAGE;
struct MOD;
struct LIBS;
struct ARP;
struct EXTERNAL;
struct CON;
struct SEC;
struct ICF_GRP;
struct STR_LIST;
struct UTF8_NAME_LIST;
class UniqUTF16StringTable;
class CImplib;
class TOCMgr;

enum TOOL_TYPE { TOOL_0, TOOL_1, TOOL_2, TOOL_3, TOOL_LIB = 4, TOOL_LINK = 5 };   // Tool == 4: LIB, 5: LINK

// growable array (Array<T>::setSize is another module's)
template <class T> class Array {
public:
    T* rg;                      // 0x00
    unsigned int csz;           // 0x04 elements in use
    unsigned int cszAlloc;      // 0x08
    int setSize(unsigned int c);
    int append(T const& t);
};

struct NAME_LIST {              // list of ARGUMENT_LISTs (SwitchArguments at 0x4a61d8 ...)
    struct ARGUMENT_LIST* pargHead;     // 0x00
    struct ARGUMENT_LIST* pargTail;     // 0x04
    unsigned int carg;                  // 0x08
};

struct ARGUMENT_LIST {          // one command-line / directive argument (0x28 bytes)
    MOD* pmod;                  // 0x00 the module whose directive it is (the IMAGE's own for the command line)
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

struct IMAGE_EXT_LIST { EXTERNAL* pext; IMAGE_EXT_LIST* pnext; };   // /INCLUDE list (IMAGE+0x208), MOD+0x90

struct ST {                     // external symbol table (image->pst); LookupExternSz is symbol.obj's
    unsigned char* pb;          // 0x00
    unsigned int cb;            // 0x04
    void AllowInserts();
    EXTERNAL* LookupExternSz(const wchar_t* sz, bool* pfNew);
};

struct EXTERNAL { unsigned int flags; char pad[0x0c]; CON* pcon; };   // flags 0x1000000: /INCLUDE'd; pcon at 0x10
struct CON { char pad[0x10]; unsigned int rva; };
struct SEC { char pad[0x30]; unsigned int flags; };

struct LIBS {                   // one input library (also the object list holder): pmodFirst 0x40, plibNext 0x44
    char pad00[4];
    void** rgpv;                // 0x04
    int c08;                    // 0x08
    int cpv;                    // 0x0c
    char pad10[0x28 - 0x10];
    int c28;                    // 0x28
    char pad2c[4];
    unsigned int flags;         // 0x30 bit 4: no member list to reset
    char pad34[0x40 - 0x34];
    MOD* pmodFirst;             // 0x40
    LIBS* plibNext;             // 0x44
};

struct SZ_LIST_NODE { const wchar_t* sz; SZ_LIST_NODE* pnext; };

struct MOD {                    // one input module (object), 0xc0+ bytes
public:
    char pad00[0x10];
    int type;                   // 0x10 4: IL (CIL) object
    char pad14[0x40 - 0x14];
    const char* szEntryDirective;   // 0x40 entry name the module's directive gave
    bool fIL;                   // 0x44
    char pad45[0x84 - 0x45];
    SZ_LIST_NODE* pargsHead;    // 0x84 directive arguments kept for the incremental database
    SZ_LIST_NODE* pargsTail;    // 0x88
    int cargs;                  // 0x8c
    IMAGE_EXT_LIST* pextRefs;   // 0x90 externals the module's directives reference
    char pad94[4];
    LIBS* plib;                 // 0x98
    char pad9c[4];
    MOD* pmodNext;              // 0xa0
    char padA4[0xac - 0xa4];
    unsigned short flags;       // 0xac 0x800: discarded, 0x40: ...
    char padAE[0xb8 - 0xae];
    struct IUnknownLike { virtual void f0(); virtual void f1(); virtual void Release(); }* punk;  // 0xb8
    unsigned short* SzComName(unsigned short* rgwch, unsigned int cch) const;
    void __cdecl Warning(unsigned int msg, ...) const;
    void __cdecl Fatal(unsigned int msg, ...) const;
    bool FILImage() const;
};

class CImplib { public: void* pv; IMAGE* pimage; };     // g_pimplib->pimage at +4

struct IDLStuff {               // 0x4b2c80
    const wchar_t* szTlbOut;    // 0x00 /TLBOUT
    const wchar_t* szIdlOut;    // 0x04 /IDLOUT
    char pad08[0x14 - 0x08];
    const wchar_t* szMidlCompiler;      // 0x14 /FE (default c1xx.dll)
    char pad18[0x58 - 0x18];
    unsigned short tlbid;       // 0x58 /TLBID
};

// data of other modules
extern bool fWarningIsError, fExceptionsOff, fNoLogo, fReproducible, fSkipIncrChecks, fOpenedOutFilename;
extern bool g_fNoPogoOpt, g_fInternalPGI, g_fPGU, g_fPGO, g_fVerbose, g_fForcePGORepro, g_fPrintLBRStat, g_fLTCGStatus;
extern bool fIncrSwitchValue, fIncrSwitchUsed;
extern unsigned long VerifyImageSize, g_cICFIterMax, g_cbExeMapView, g_cbitsShiftInitialFileSize, g_cbTextBss, g_cbExternal;
extern const wchar_t* szPhase;
extern const wchar_t* g_szLTCGMetaOutSuffix;
extern const wchar_t* g_szLTCGOutFilename;
extern const wchar_t* ImplibFilename;
extern const wchar_t* DefFilename;
extern const wchar_t* OutFilename;
extern wchar_t* g_szPGD;
extern wchar_t* szReproDir;
extern wchar_t* szPdbAltPath;
extern wchar_t* szPdbFilename;
extern wchar_t* g_szIncrCmdLine;
extern wchar_t** savArgv;
extern int savArgc;
extern char* EntryPointName;
extern FILE* pfileReproResponse;
extern TOOL_TYPE Tool;
extern EXTERNAL* pextEntry;
extern SEC* psecDebug;
extern MOD* g_pmodCIL;
extern ARGUMENT_LIST* pargFirst;
extern CImplib* g_pimplib;
extern NAME_LIST SwitchArguments;           // 0x4a61d8
extern NAME_LIST FilenameArguments;         // 0x4a61a4
extern UTF8_NAME_LIST LastSectionNames;
extern IDLStuff g_IDLStuff;                 // 0x4b2c80
extern Array<unsigned long> g_rgLBRSizes;   // 0x4b2c34
extern unsigned int g_grfDebugType;         // 0x4b28ac (inside savArgc's 8 bytes): /DEBUGTYPE bits 1 cv, 2 fixup
extern NAME_LIST g_nlAssemblyLinkResources;  // 0x4a5970
extern NAME_LIST g_nlAssemblyResources;      // 0x4a597c
extern NAME_LIST g_nlAssemblyModules;        // 0x4a5980 (count at 0x4a5988)
extern NAME_LIST MergeSwitches;              // 0x4a61bc
extern NAME_LIST ExportSwitches;             // 0x4a61cc
extern NAME_LIST ExportDirectives;           // 0x4b28b0
extern NAME_LIST PchMapping;                 // 0x4a6180
extern NAME_LIST g_nlLTCGMetaOutFilenames;   // 0x4a59c4
extern UTF8_NAME_LIST SectionNames;          // 0x4a6138
extern UniqUTF16StringTable g_ustManifest;   // /MANIFESTDEPENDENCY string table (address not recovered)
extern STR_LIST g_slManifestDeps;            // /MANIFESTDEPENDENCY list (address not recovered)
extern Array<const wchar_t*> g_rgszMidlArgs; // /MIDL arguments (address not recovered)
extern Array<ICF_GRP*> g_rgpicfgrp;          // ICF groups (address not recovered)

template <> int Array<char*>::append(char* const& t);
template <> int Array<MOD*>::append(MOD* const& t);
template <> int Array<const wchar_t*>::append(const wchar_t* const& t);

// other modules' functions (signatures from the PDB names)
ARP* __stdcall ParpParseSz(const wchar_t*, const wchar_t*);                            // 0x422a50
bool __stdcall FGotVal(const ARP*, unsigned short);                                    // 0x432490 regs: eax,ecx
bool __stdcall FNumParp(const ARP*, unsigned short, unsigned long*);                   // 0x422bf0
bool __stdcall FNum64Parp(const ARP*, unsigned short, unsigned __int64*);              // 0x422c20
void __stdcall AddAlternateName(IMAGE*, const char*, const char*, bool);               // 0x464bf0
void __stdcall AddAssemblyLinkResource(const wchar_t*, const wchar_t*, bool);          // 0x429c90
void __stdcall AddAssemblyResource(const wchar_t*, const wchar_t*, bool);              // 0x429c30
void __stdcall AddAssemblyModuleMap(const wchar_t*, const wchar_t*);                   // 0x429b60
const wchar_t* __stdcall SzMapAssemblyModule(const wchar_t*);                          // 0x429bb0
ARGUMENT_LIST* __stdcall PargFindSz(const wchar_t*, NAME_LIST*);                       // 0x458620
void __stdcall AddArgumentToList(MOD*, NAME_LIST*, const wchar_t*, const wchar_t*);    // 0x48bad0
void __stdcall CopyFileToReproDir(const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*, bool);  // 0x46b870
void __stdcall SetLTCGBE(const wchar_t*);                                              // 0x477950
void __stdcall SetLTCGArgs(const wchar_t*);                                            // 0x476be0
wchar_t* __stdcall SzSearchLibEnv(const wchar_t*, const wchar_t*, bool*);              // 0x48ae90
void __stdcall AddSupportLastErrorDll(const wchar_t*);                                 // 0x429aa0
void __stdcall MakeDefaultLib(const wchar_t*, LIBS*);                                  // 0x4352d0
bool __stdcall FInvalidDelayLoadDll(const wchar_t*);                                   // 0x437640
void __stdcall DelayLoad(const wchar_t*);                                              // 0x4373f0
void __stdcall ExcludeLib(const wchar_t*, LIBS*, MOD*);                                // 0x4353d0
void __stdcall ParseExportDirective(const wchar_t*, IMAGE*, bool, const wchar_t*);     // 0x44e420
void __stdcall AddUtf8Argument(MOD*, UTF8_NAME_LIST*, const wchar_t*);                 // 0x48bb80
void __stdcall AddCompilerArg(wchar_t*);                                               // 0x476750
unsigned short __stdcall wMachineFromSz(const wchar_t*);                               // 0x493180
bool __stdcall FValidSecName(const wchar_t*);                                          // 0x427c80
void __stdcall NoDefaultLib(const wchar_t*, LIBS*);                                    // 0x435220
bool __stdcall FValidSubsystemVersion(unsigned short, _IMAGE_OPTIONAL_HEADER64&, unsigned short, unsigned short, bool);  // 0x4738a0
void __stdcall AddReferenceExt(EXTERNAL*, MOD*);                                       // 0x495440
void __stdcall DisableWarning(unsigned int);                                           // 0x44d700
void __cdecl Message(unsigned int, ...);                                               // 0x44da20
void __stdcall FileCloseAll(void);                                                     // 0x414800
int __stdcall FileOpen(const wchar_t*, int, int, unsigned long);                       // 0x414230
bool __stdcall IsArchiveFile(int);                                                     // 0x48bc20
int __stdcall FileClose(int, bool);                                                    // 0x4145d0
struct LinkerInputFileHeaderInfo { int type; unsigned short machine1; char pad[0x0a]; unsigned short machine2; char pad2[0x20]; };
void __stdcall ReadFileHeader(int, const wchar_t*, LinkerInputFileHeaderInfo*, _IMAGE_FILE_HEADER*);   // 0x492520
void __stdcall EmitHelp(unsigned int, unsigned int);                                   // 0x493460
void __stdcall PrescanCommandLine(int, unsigned short* const* const, const wchar_t*, const wchar_t*);   // 0x48b960
void __stdcall CheckForReproDir(void);                                                 // 0x46b6b0
void __stdcall ParseCommandLine(int, unsigned short* const* const, const wchar_t*, const wchar_t*, bool); // 0x48b9d0
void __stdcall ReadPogoLinkInfo(void);                                                 // 0x478ef0
void __stdcall InitImage(IMAGE**);                                                     // 0x421440
const wchar_t* __stdcall SzSubsystemOption(unsigned short);                            // 0x493010
void __stdcall PrintLogo(void);                                                        // 0x492ab0
void __stdcall ReadIncrDbFile(IMAGE**);                                                // 0x456c00
void __stdcall DetermineTimeStamps(void);                                              // 0x459020
int __stdcall IncrBuildImage(IMAGE**, unsigned long*);                                 // 0x45bd60
void __stdcall EmitMap(IMAGE*, const wchar_t*);                                        // 0x47c720
void __stdcall PrintLongBranchRegionsStat(void);                                       // 0x465fc0
void __stdcall FreeLongBranchRegions(void);                                            // 0x466050
void __stdcall FreeImage(IMAGE**, bool);                                               // 0x456db0
void __stdcall OnExitCleanup(void);                                                    // 0x493590
unsigned short* __stdcall SzGetArgument(unsigned short*, bool*);                       // 0x48aa70
void __stdcall SaveEXEInfo(const wchar_t*, IMAGE*);                                    // 0x456ef0
void __stdcall FreePv(void*);                                                          // 0x412260
void* __stdcall PvAlloc(unsigned int);                                                 // 0x412240
void* __stdcall Malloc(unsigned int);                                                  // 0x47d3d0
wchar_t* __stdcall SzDup(const wchar_t*);                                              // 0x47d660
wchar_t* __stdcall Strdup(const wchar_t*);                                             // 0x47d520
char* SzUtf8Dup(const wchar_t*);                                                       // 0x47d770
void __cdecl PostNote(const wchar_t* szFile, unsigned int msg, ...);                   // 0x44dac0
void __cdecl Warning(const wchar_t* szMsg, unsigned int a1, ...);                      // 0x44dbc0: really Warning(msg, ...) (szFile = NULL)
void CloseHeap(void);                                                                  // 0x47d000
void* __stdcall PvAllocZ(unsigned int);                                                // 0x415ed0

class UniqUTF16StringTable { public: const wchar_t* SzAdd(const wchar_t* sz, bool* pfNew); };   // 0x496b30
struct STR_LIST { void AddToList(const wchar_t* sz); };                                // 0x48bbe0
class TOCMgr { public: char pad[0x18]; bool FInit(); };                                // 0x4992e0

class CTickCount {              // elapsed-time reporter; ticCounter's constructor/destructor are inlined in this module
public:
    unsigned long tickStart;    // 0x00 0x4b2db4
    unsigned long tickEnd;      // 0x04
    FILE* pf;                   // 0x08
    const wchar_t* szLabel;     // 0x0c
    CTickCount* pparent;        // 0x10
    bool fTime;                 // 0x14 /TIME
    CTickCount(FILE* pfile = stdout, CTickCount* pp = NULL, const wchar_t* sz = L"Final")
    {
        pf = pfile;
        fTime = false;
        pparent = NULL;
        szLabel = sz;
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
        fTime = false;
    }
};
extern CTickCount ticCounter;               // 0x4b2db4

// Warning's real shape is Warning(unsigned msg, ...): the PDB's mangled name types the first parameter const wchar_t*
#define WARN0(msg)          Warning((const wchar_t*)(msg), 0)
#define WARN1(msg, a)       Warning((const wchar_t*)(msg), (unsigned int)(a))
#define WARN2(msg, a, b)    Warning((const wchar_t*)(msg), (unsigned int)(a), b)

class IMAGE {
public:
    char pad000[0x40];
    _IMAGE_FILE_HEADER ImgFileHdr;   // 0x40 Machine +0x40, Characteristics +0x52
    _IMAGE_OPTIONAL_HEADER64 ImgOptHdr;   // 0x54 ImageBase +0x6c, alignments +0x74/+0x78, versions, SizeOfImage +0x8c, Subsystem +0x98, DllCharacteristics +0x9a, stack/heap sizes
    char pad144[0x4];
    bool fArmPadCode;   // 0x148 
    bool fAssemblyDebug;   // 0x149 
    bool fBaseSpecified;   // 0x14a 
    bool fRelease;   // 0x14b 
    bool fDelayBind;   // 0x14c 
    bool fDelaySign;   // 0x14d 
    bool fDelayUnload;   // 0x14e 
    bool fDiscardTrack;   // 0x14f 
    bool fDriver;   // 0x150 
    bool fEditAndContinue;   // 0x151 
    bool fFixed;   // 0x152 
    bool f153;   // 0x153 
    bool fIgnoreIdl;   // 0x154 
    bool fLtcg;   // 0x155 
    bool fManifest;   // 0x156 
    bool fManifestHeader;   // 0x157 
    bool fMap;   // 0x158 
    bool fMapExports;   // 0x159 
    bool fMapTokens;   // 0x15a 
    bool fNoDefaultLib;   // 0x15b 
    bool fNoEntry;   // 0x15c 
    bool fNoLtcgOptRef;   // 0x15d 
    bool fManifestNo;   // 0x15e 
    bool fNoOptIData;   // 0x15f 
    bool fNotFullBuild;   // 0x160 cleared by /FULLBUILD
    bool fOptIcf;   // 0x161 
    bool fOptRef;   // 0x162 
    bool fOptWin98;   // 0x163 
    bool fOptLbr;   // 0x164 
    bool fOutSpecified;   // 0x165 
    bool fProfile;   // 0x166 
    bool fRe;   // 0x167 
    bool fSafeSeh;   // 0x168 
    bool fDebugPdata;   // 0x169 
    bool fWindowsCE;   // 0x16a 
    bool fWceEmulation;   // 0x16b 
    bool fWceConvert;   // 0x16c 
    bool fAssembly;   // 0x16d 
    bool fPdbCompress;   // 0x16e 
    bool fDebugCTypes;   // 0x16f 
    bool fDebugTypeMismatch;   // 0x170 
    char pad171[0x3];
    int clrImageType;   // 0x174 1 ijw, 2 pure, 3 safe
    bool fClrRvaEntry;   // 0x178 
    bool fClrSupportLastError;   // 0x179 
    bool fClrSystemDll;   // 0x17a 
    bool fClrUnmanagedCheck;   // 0x17b 
    int clrThreadAttr;   // 0x17c 1 none, 2 sta, 3 mta
    unsigned int cbFunctionPadMin;   // 0x180 
    int debugInfo;   // 0x184 0 none, 1 minimal, 2 partial, 3 full
    unsigned int grfDebugType;   // 0x188 
    unsigned int grfForce;   // 0x18c 1 unresolved, 2 multiple, 4 pgo
    int pdbPathMode;   // 0x190 1 none/altpath, 2 sourcemap
    unsigned int heapSpecified;   // 0x194 
    unsigned int stackSpecified;   // 0x198 
    unsigned int grfVerbose;   // 0x19c 
    const wchar_t* szSaveBaseRelocs;   // 0x1a0 
    const wchar_t* szOrder;   // 0x1a4 
    const wchar_t* szSourceMap;   // 0x1a8 
    wchar_t* szPdbStripped;   // 0x1ac 
    const wchar_t* szKeyFile;   // 0x1b0 
    const wchar_t* szKeyContainer;   // 0x1b4 
    char pad1b8[0x48];
    unsigned int grfSwitch;   // 0x200 bit set when a switch was given (0x1 align, 0x2 encpadsize, 0x8 entry, 0x10 filealign ...)
    char* szEntry;   // 0x204 
    IMAGE_EXT_LIST* pextIncludes;   // 0x208 
    char pad20c[0x30];
    LIBS* plibHead;   // 0x23c 
    char pad240[0x4];
    bool fNoDefaultLibNoted;   // 0x244 
    char pad245[0xb];
    ST* pst;   // 0x250 
    UniqUTF16StringTable* pustArgs;   // 0x254 
    void* pbStub;   // 0x258 
    unsigned int cbStub;   // 0x25c 
    char pad260[0xf0];
    TOCMgr* ptocmgr;   // 0x350 
    char pad354[0x2c];
    unsigned int rvaEntry;   // 0x380 
    char pad384[0x8];
    const wchar_t* szManifestFile;   // 0x38c 
    char pad390[0x31];
    bool f3c1;   // 0x3c1 
    char pad3c2[0x1];
    bool fSafeSeh2;   // 0x3c3 
    bool fClrOptions;   // 0x3c4 
    bool f3c5;   // 0x3c5 
    char padEnd[0x400 - 0x3c6];
    int BuildImage();
    void SaveIncrCmdLine();
    bool FSafeMSIL() const;
};

// ---------------------------------------------------------------------------------------------------------

// @ 0x46bc40  regs: none (always the "nologo" test)
bool __stdcall FScanSwitches(const wchar_t*)
{
    ARGUMENT_LIST* parg = SwitchArguments.pargHead;
    for (unsigned int i = 0; i < SwitchArguments.carg; i++) {
        if (_wcsicmp(L"nologo", parg->sz) == 0)
            return true;
        parg = parg->pargNext;
    }
    return false;
}

// @ 0x46bc90
void __stdcall LinkerUsage(void)
{
    EmitHelp(0x2496, 0);
    exit(0x44c);
}

// @ 0x46bcb0  regs: eax=pimage
bool __stdcall FIncrementalLinkSupported(IMAGE* pimage)
{
    unsigned short wMachine = pimage->ImgFileHdr.Machine;
    if (wMachine < 0x201) {
        if (wMachine == 0x200)              // IA64 is not supported
            return true;
        if (wMachine == 0) {
            // machine not set yet: take it from the first input file that is not a library
            ARGUMENT_LIST* parg = FilenameArguments.pargHead;
            LinkerInputFileHeaderInfo hdr;
            if (FilenameArguments.carg == 0)
                return true;
            for (unsigned int i = 0; i < FilenameArguments.carg; i++) {
                int fd = FileOpen(parg->sz, 0, 0, 0);
                if (IsArchiveFile(fd)) {
                    FileClose(fd, false);
                } else {
                    FileSeek(fd, 0, 0);
                    ReadFileHeader(fd, parg->sz, &hdr, NULL);
                    FileClose(fd, false);
                    wMachine = hdr.machine1;
                    if (hdr.type != 1) {
                        wMachine = hdr.machine2;
                        if (hdr.type != 2)
                            return false;
                    }
                    if (wMachine > 0x200)
                        return wMachine == 0x8664;
                    if (wMachine == 0x200)
                        return true;
                    if (wMachine != 0)
                        break;
                }
                parg = parg->pargNext;
            }
            if (wMachine == 0)
                return true;
        }
        return wMachine == 0x14c;
    }
    return wMachine == 0x8664;
}

static bool fEnCWarned;     // 0x4b3028 (file-local static of lnkmain.obj)

// @ 0x46bda0  regs: eax=pimage
void __stdcall CheckEnCSettings(IMAGE* pimage, const wchar_t*, bool)
{
    const wchar_t* szOpt;

    if (fINCR && fPdb && pimage->debugInfo != 0 && !pimage->fDriver &&
        ((pimage->grfSwitch & 0x2000000) == 0 || !pimage->fSafeSeh)) {
        pimage->fEditAndContinue = true;
        return;
    }
    if (fEnCWarned)
        return;
    if (pimage->fOptIcf)
        szOpt = L"OPT:ICF";
    else if (pimage->fOptRef)
        szOpt = L"OPT:REF";
    else if (pimage->fDriver)
        szOpt = L"DRIVER";
    else if (fIncrSwitchUsed && !fIncrSwitchValue)
        szOpt = L"INCREMENTAL:NO";
    else if ((pimage->grfSwitch & 0x2000000) != 0 && pimage->fSafeSeh)
        szOpt = L"SAFESEH";
    else {
        fEnCWarned = true;
        return;
    }
    WARN2(0xfeb, L"EDITANDCONTINUE", szOpt);
    fEnCWarned = true;
}

// @ 0x46be70  regs: ecx=pimage edx=pmod, stack: fDir (ret 4)
// fDir: false for the command line (and @response files), true for a module's /DEFAULTLIB-style directives
// (ApplyDirectives); the switches that are only legal on the command line fall through to the "unknown" warning.
void __stdcall ProcessLinkerSwitches(IMAGE* pimage, MOD* pmod, bool fDir)
{
    const wchar_t* szPhaseSave;
    wchar_t rgwchCom[526];
    const wchar_t* szCom;
    unsigned int cDone;
    ARGUMENT_LIST* parg;
    ARP* parp;
    wchar_t* szRepro;           // the switch's line for the repro response file (or NULL once it's been replaced)
    unsigned int i, cUsed;
    unsigned long ulVal, ulMajor, ulMinor, ulIcf;
    unsigned __int64 qw;
    wchar_t rgwchFName[0x200], rgwchExt[0x100], rgwchDir[0x100], rgwchDrv[3], rgwchPath[0x104], rgwchBuf[0x104];
    wchar_t rgwchOpt[16];
    wchar_t chJunk;
    const wchar_t* sz;
    const wchar_t* szFile;
    const wchar_t* szName;
    const wchar_t* szPriv;
    const wchar_t* szOpt;
    wchar_t* szT;
    wchar_t* pch;
    wchar_t* pchCtx;
    const wchar_t* szTok;
    void* pv;
    FILE* pf;
    bool f, fOk, fPrivate, fFound, fRedir, fMachine, fSource, fUnicode;
    unsigned int cch;
    int cb;
    unsigned char* pb;
    IMAGE_EXT_LIST* pextl;
    EXTERNAL* pext;
    bool fNew;
    unsigned int cbPad;

#define IS(s) (_wcsicmp(parp->szSwitch, L##s) == 0)

    szPhaseSave = szPhase;
    szPhase = L"ProcessLinkerSwitches";
    if (pmod == NULL || (pmod->flags & 0x800))
        szCom = NULL;
    else
        szCom = pmod->SzComName(rgwchCom, 0x209);

    cDone = 0;
    parg = SwitchArguments.pargHead;
    if (SwitchArguments.carg == 0)
        goto LDone;
    do {
        parp = ParpParseSz(szCom, parg->sz);
        szRepro = SzDup(parg->sz);
        cUsed = 0;
        i = 0;

        if (wcscmp(parp->szSwitch, L"?") == 0)
            LinkerUsage();

        if (IS("align")) {
            if (parp->carg == 0 || *parp->rgarg[0].szVal == 0)
                goto LMissArg;
            sz = parp->rgarg[0].szVal;
            fOk = iswdigit(*sz) && swscanf_s(sz, L"%i%c", &ulVal, &chJunk, 1) == 1;
            cUsed = 1;
            if (!fOk)
                goto LBadNum;
            if (ulVal != 0 && (ulVal & (ulVal - 1)) == 0) {
                pimage->grfSwitch |= 1;
                pimage->ImgOptHdr.SectionAlignment = ulVal;
            } else {
                WARN2(0xfcb, L"ALIGN", ulVal);
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("allowbind")) {
            pimage->ImgOptHdr.DllCharacteristics &= 0xf7ff;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->ImgOptHdr.DllCharacteristics |= 0x800;
            }
        }
        else if (!fDir && IS("allowisolation")) {
            pimage->ImgOptHdr.DllCharacteristics &= 0xfdff;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->ImgOptHdr.DllCharacteristics |= 0x200;
            }
            pimage->grfSwitch |= 0x8000000;
        }
        else if (IS("alternatename")) {
            for (; i < parp->carg; i++) {
                if (*parp->rgarg[i].szVal == 0)
                    goto LMissArg;
                if (parp->rgarg[i].szKey == NULL)
                    goto LBadArg;
                char* szFrom = SzUtf8Dup(parp->rgarg[i].szKey);
                char* szTo = SzUtf8Dup(parp->rgarg[i].szVal);
                AddAlternateName(pimage, szFrom, szTo, fDir);
            }
            cUsed = i;
            goto LCheckArgs;
        }
        else if (!fDir && IS("armpadcode")) {
            pimage->fArmPadCode = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("assemblydebug")) {
            if (parp->carg > 1)
                goto LBadArg;
            pimage->fAssemblyDebug = true;
            if (parp->carg == 1) {
                if (parp->rgarg[0].szKey != NULL || _wcsicmp(parp->rgarg[0].szVal, L"disable") != 0)
                    goto LBadArg;
                pimage->fAssemblyDebug = false;
            }
            pimage->grfSwitch |= 0x4000000;
        }
        else if (!fDir && IS("assemblylinkresource")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            szFile = parp->rgarg[0].szVal;
            szName = FGotVal(parp, 1) ? parp->rgarg[1].szVal : NULL;
            szPriv = FGotVal(parp, 2) ? parp->rgarg[2].szVal : NULL;
            cUsed = 3;
            if (szPriv != NULL && _wcsicmp(szPriv, L"private") != 0)
                goto LBadArg;
            fPrivate = (szPriv != NULL);
            if (szName == NULL) {
                _wsplitpath_s(szFile, NULL, 0, NULL, 0, rgwchFName, 0x100, rgwchExt, 0x100);
                _wmakepath_s(rgwchPath, 0x104, NULL, NULL, rgwchFName, rgwchExt);
                szName = Strdup(rgwchPath);
            }
            AddAssemblyLinkResource(szFile, szName, fPrivate);
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
                sz = szName;
                if (fPrivate) {
                    cch = (unsigned int)wcslen(szName) + 9;
                    szT = (wchar_t*)PvAlloc(cch * 2);
                    wcscpy_s(szT, cch, szName);
                    wcscat_s(szT, cch, L",private");
                    sz = szT;
                }
                CopyFileToReproDir(sz, NULL, szFile, L"/assemblylinkresource:", false);
                if (sz != szName)
                    FreePv((void*)sz);
            }
            goto LCheckArgs;
        }
        else if (IS("assemblymodule")) {
            if (parp->carg == 0 || *parp->rgarg[0].szVal == 0)
                goto LMissArg;
            sz = parg->sz + 15;                     // past "assemblymodule:"
            if (PargFindSz(sz, &g_nlAssemblyModules) == NULL)
                AddArgumentToList(NULL, &g_nlAssemblyModules, sz, sz);
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
                if (fDir)
                    CopyFileToReproDir(sz, NULL, SzMapAssemblyModule(sz), L"/assemblymodulemap:", false);
                else
                    CopyFileToReproDir(NULL, NULL, sz, L"/assemblymodule:", false);
            }
            cUsed = 1;
            goto LCheckArgs;
        }
        else if (!fDir && IS("assemblymodulemap")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            szT = SzDup(parp->rgarg[0].szVal);
            pch = wcschr(szT, L'=');
            if (pch == NULL || pch == szT || pch[1] == 0)
                goto LBadArg;
            *pch = 0;
            AddAssemblyModuleMap(pch + 1, szT);
            cUsed = parp->carg;
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("assemblyresource")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            szFile = parp->rgarg[0].szVal;
            szName = FGotVal(parp, 1) ? parp->rgarg[1].szVal : NULL;
            szPriv = FGotVal(parp, 2) ? parp->rgarg[2].szVal : NULL;
            cUsed = 3;
            if (szPriv != NULL && _wcsicmp(szPriv, L"private") != 0)
                goto LBadArg;
            fPrivate = (szPriv != NULL);
            if (szName == NULL) {
                _wsplitpath_s(szFile, NULL, 0, NULL, 0, rgwchFName, 0x100, rgwchExt, 0x100);
                _wmakepath_s(rgwchPath, 0x104, NULL, NULL, rgwchFName, rgwchExt);
                szName = Strdup(rgwchPath);
            }
            AddAssemblyResource(szFile, szName, fPrivate);
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
                sz = szName;
                if (fPrivate) {
                    cch = (unsigned int)wcslen(szName) + 9;
                    szT = (wchar_t*)PvAlloc(cch * 2);
                    wcscpy_s(szT, cch, szName);
                    wcscat_s(szT, cch, L",private");
                    sz = szT;
                }
                CopyFileToReproDir(sz, NULL, szFile, L"/assemblyresource:", false);
                if (sz != szName)
                    FreePv((void*)sz);
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("b2")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            SetLTCGBE(parp->rgarg[0].szVal);
            cUsed = 1;
            goto LCheckArgs;
        }
        else if (IS("base")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (pimage->fBaseSpecified && fDir)
                goto LNext;
            if (parp->rgarg[0].szVal[0] == L'@') {
                // /BASE:@file,key : look the base address up in a response-style map file
                if (!FGotVal(parp, 1))
                    goto LMissArg;
                szFile = SzSearchLibEnv(parp->rgarg[0].szVal + 1, NULL, &fNew);
                if (szReproDir != NULL) {
                    FreePv(szRepro);
                    szRepro = NULL;
                    CopyFileToReproDir(NULL, NULL, szFile, fDir ? NULL : L"/base:@", false);
                }
                pf = _wfsopen(szFile, L"rt,ccs=unicode", _SH_DENYWR);
                if (pf == NULL)
                    Fatal(szCom, 0x450, szFile);
                fFound = false;
                for (;;) {
                    if (fgetws(rgwchBuf, 0x104, pf) == NULL)
                        goto LBaseClose;
                    cch = (unsigned int)wcslen(rgwchBuf);
                    if (rgwchBuf[cch - 1] == L'\n')
                        rgwchBuf[cch - 1] = 0;
                    pch = wcschr(rgwchBuf, L';');
                    if (pch != NULL)
                        *pch = 0;
                    szTok = wcstok_s(rgwchBuf, L" \t", &pchCtx);
                    if (szTok != NULL && lstrcmpiW(szTok, parp->rgarg[1].szVal) == 0)
                        break;
                }
                szTok = wcstok_s(NULL, L" \t", &pchCtx);
                if (szTok == NULL || (fFound = (swscanf_s(szTok, L"%I64i", &qw) == 1)) == false)
                    Fatal(szFile, 0x457, szTok);
                pimage->ImgOptHdr.ImageBase = qw;
                szTok = wcstok_s(NULL, L" \t", &pchCtx);
                if (szTok != NULL) {
                    if (swscanf_s(szTok, L"%i", &VerifyImageSize) != 1)
                        Fatal(szFile, 0x457, szTok);
                    if (VerifyImageSize > 0x80000000)
                        goto LBadNum;
                }
LBaseClose:
                fclose(pf);
                if (!fFound)
                    WARN1(0x1066, parp->rgarg[1].szVal);
                FreePv((void*)szFile);
                pimage->fBaseSpecified = true;
                cUsed = 2;
            } else {
                if (parp->carg == 1) {
                    if (!FNum64Parp(parp, 0, &pimage->ImgOptHdr.ImageBase))
                        goto LBadNum;
                    cUsed = 1;
                } else {
                    if (parp->carg != 2)
                        Fatal(szCom, 0x457, parg->sz + 5);
                    if (!FNum64Parp(parp, 0, &pimage->ImgOptHdr.ImageBase) ||
                        !iswdigit(*parp->rgarg[1].szVal) ||
                        !FNumParp(parp, 1, &VerifyImageSize) ||
                        (cUsed = 2, VerifyImageSize > 0x80000000))
                        goto LBadNum;
                }
                pimage->fBaseSpecified = true;
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("biglink")) {
            g_cbExeMapView = 0x200000;
            if (parp->carg == 0) {
                g_cbitsShiftInitialFileSize = 1;
            } else {
                fOk = iswdigit(*parp->rgarg[0].szVal) && FNumParp(parp, 0, &ulVal);
                cUsed = 1;
                if (!fOk)
                    goto LBadNum;
                if (ulVal < 2) {
                    g_cbitsShiftInitialFileSize = 1;
                } else {
                    g_cbitsShiftInitialFileSize = ulVal;
                    if (ulVal > 9)
                        g_cbitsShiftInitialFileSize = 10;
                }
            }
            g_cbILKMax = g_cbILKMax * 2;
            for (cch = 0; g_cbExeMapView < 0x80000000 && cch < g_cbitsShiftInitialFileSize; cch++)
                g_cbExeMapView = g_cbExeMapView * 2;
            goto LCheckArgs;
        }
        else if (!fDir && IS("brepro")) {
            fReproducible = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("clrimagetype")) {
            if (parp->carg == 0)
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"ijw") == 0)
                    pimage->clrImageType = 1;
                else if (_wcsicmp(sz, L"pure") == 0)
                    pimage->clrImageType = 2;
                else if (_wcsicmp(sz, L"safe") == 0)
                    pimage->clrImageType = 3;
                else
                    goto LBadArg;
            }
            cUsed = i;
            pimage->grfSwitch |= 0x10000000;
            pimage->fClrOptions = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("clrrvaentry")) {
            pimage->fClrRvaEntry = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->fClrRvaEntry = false;
            }
            cUsed = i;
            goto LCheckArgs;
        }
        else if (!fDir && IS("clrsupportlasterror")) {
            pimage->fClrSupportLastError = true;
            pimage->fClrSystemDll = false;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"systemdll") == 0)
                    pimage->fClrSystemDll = true;
                else if (_wcsicmp(sz, L"no") == 0)
                    pimage->fClrSupportLastError = false;
                else
                    goto LBadArg;
            }
            cUsed = i;
            goto LCheckArgs;
        }
        else if (!fDir && IS("clrsupportlasterrordll")) {
            if (parp->carg == 0)
                goto LMissArg;
            AddSupportLastErrorDll(parp->rgarg[0].szVal);
        }
        else if (IS("clrthreadattribute")) {
            if (parp->carg == 0)
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"sta") == 0)
                    cb = 2;
                else if (_wcsicmp(sz, L"mta") == 0)
                    cb = 3;
                else if (_wcsicmp(sz, L"none") == 0)
                    cb = 1;
                else
                    goto LBadArg;
                if (!fDir || pimage->clrThreadAttr == 0 || pimage->clrThreadAttr == cb)
                    pimage->clrThreadAttr = cb;
                else
                    WARN1(0x1099, parg->sz);
            }
            cUsed = i;
            goto LCheckArgs;
        }
        else if (!fDir && IS("clrunmanagedcodecheck")) {
            pimage->fClrUnmanagedCheck = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->fClrUnmanagedCheck = false;
            }
            cUsed = i;
            pimage->grfSwitch |= 0x80000000;
            goto LCheckArgs;
        }
        else if (IS("comment")) {
            WARN1(0x1080, L"/COMMENT");
            cUsed = parp->carg;
            goto LCheckArgs;
        }
        else if (!fDir && IS("d2")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            SetLTCGArgs(parp->rgarg[0].szVal);
            cUsed = parp->carg;
            goto LCheckArgs;
        }
        else if (!fDir && IS("debug")) {
            pimage->debugInfo = 3;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"full") == 0) {
                    WARN1(0x1080, L"/DEBUG:FULL");
                    pimage->debugInfo = 3;
                } else if (_wcsicmp(sz, L"minimal") == 0)
                    pimage->debugInfo = 1;
                else if (_wcsicmp(sz, L"none") == 0)
                    pimage->debugInfo = 0;
                else if (_wcsicmp(sz, L"partial") == 0)
                    pimage->debugInfo = 2;
                else if (_wcsicmp(sz, L"ctypes") == 0)
                    pimage->fDebugCTypes = true;
                else if (_wcsicmp(sz, L"typemismatchwarnings") == 0)
                    pimage->fDebugTypeMismatch = true;
                else
                    goto LBadArg;
            }
        }
        else if (!fDir && IS("debugtype")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"cv") == 0)
                    g_grfDebugType |= 1;
                else if (_wcsicmp(sz, L"fixup") == 0)
                    g_grfDebugType |= 2;
                else if (_wcsicmp(sz, L"map") == 0) {
                    pimage->grfSwitch |= 0x400;
                    pimage->fMap = true;
                } else if (_wcsicmp(sz, L"pdata") == 0)
                    pimage->fDebugPdata = true;
                else
                    goto LBadArg;
            }
        }
        else if (!fDir && IS("def")) {
            if (parp->carg == 0)
                goto LMissArg;
            DefFilename = parg->sz + 4;
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
                CopyFileToReproDir(NULL, NULL, DefFilename, L"/def:", false);
            }
        }
        else if (IS("defaultlib")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (!pimage->fNoDefaultLib)
                MakeDefaultLib(parg->sz + 11, (LIBS*)pmod);
        }
        else if (!fDir && IS("delay")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"nobind") == 0)
                    pimage->fDelayBind = false;
                else if (_wcsicmp(sz, L"unload") == 0)
                    pimage->fDelayUnload = true;
                else
                    goto LBadArg;
            }
            cUsed = i;
            goto LCheckArgs;
        }
        else if (!fDir && IS("delayload")) {
            if (parp->carg == 0)
                goto LMissArg;
            sz = parg->sz + 10;
            if (FInvalidDelayLoadDll(sz)) {
                WARN1(0x1062, sz);
            } else {
                DelayLoad(sz);
                pimage->grfSwitch |= 0x400000;
            }
        }
        else if (!fDir && IS("delaysign")) {
            pimage->fDelaySign = true;
            if (parp->carg > 1)
                goto LBadArg;
            if (parp->carg == 1) {
                if (parp->rgarg[0].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[0].szVal;
                if (_wcsicmp(sz, L"no") == 0) {
                    pimage->grfSwitch |= 0x800000;
                    pimage->fDelaySign = false;
                    goto LNext;
                }
                if (_wcsicmp(sz, L"yes") != 0)
                    goto LBadArg;
            }
            pimage->grfSwitch |= 0x800000;
        }
        else if (IS("disallowlib")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (!pimage->fNoDefaultLib)
                ExcludeLib(parg->sz + 12, (LIBS*)pmod, pmod);
        }
        else if (!fDir && IS("discardtrack")) {
            pimage->fDiscardTrack = true;
            goto LCheckArgs;
        }
        else if (IS("dll")) {
            pimage->ImgFileHdr.Characteristics |= 0x2000;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"system") != 0)
                    goto LBadArg;
                pimage->ImgFileHdr.Characteristics |= 0x1000;
            }
        }
        else if (!fDir && IS("driver")) {
            pimage->fDriver = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"uponly") == 0)
                    pimage->ImgFileHdr.Characteristics |= 0x4000;
                else if (_wcsicmp(sz, L"wdm") == 0)
                    pimage->ImgOptHdr.DllCharacteristics |= 0x2000;
                else
                    goto LBadArg;
            }
        }
        else if (!fDir && IS("dynamicbase")) {
            pimage->ImgOptHdr.DllCharacteristics |= 0x40;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->ImgOptHdr.DllCharacteristics &= 0xffbf;
            }
            pimage->grfSwitch |= 4;
        }
        else if (IS("editandcontinue")) {
            if (fDir)
                CheckEnCSettings(pimage, szCom, fDir);
        }
        else if (IS("encpadsize")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (!iswdigit(*parp->rgarg[0].szVal) || !FNumParp(parp, 0, &ulVal))
                goto LBadNum;
            pimage->grfSwitch |= 2;
            g_cbTextBss = ulVal;
        }
        else if (IS("entry")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (pmod == NULL || !pmod->FILImage() || (pimage->grfSwitch & 8) == 0 || pmod->szEntryDirective == NULL) {
                EntryPointName = SzUtf8Dup(parg->sz + 6);
                pimage->grfSwitch |= 8;
                pimage->szEntry = EntryPointName;
            } else {
                pmod->Warning(0x1096, pmod->szEntryDirective);
            }
        }
        else if (!fDir && IS("expectedoutputsize")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (*parp->rgarg[0].szVal != 0 && (!iswdigit(*parp->rgarg[0].szVal) || !FNumParp(parp, 0, &ulVal)))
                goto LBadNum;
            cUsed = 1;
            goto LCheckArgs;
        }
        else if (IS("export")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (Tool == TOOL_LIB) {
                ParseExportDirective(parg->sz + 7, g_pimplib->pimage, true, szCom);
            } else if (Tool == TOOL_LINK) {
                if (!fDir) {
                    AddArgumentToList(pmod, &ExportSwitches, parg->sz + 7, NULL);
                } else {
                    if (szCom == rgwchCom)
                        szCom = SzDup(szCom);
                    AddArgumentToList(pmod, &ExportDirectives, parg->sz + 7, szCom);
                }
            }
        }
        else if (IS("fe")) {
            if (parp->carg == 0)
                goto LMissArg;
            g_IDLStuff.szMidlCompiler = parg->sz + 3;
        }
        else if (!fDir && IS("filealign")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            fOk = iswdigit(*parp->rgarg[0].szVal) && FNumParp(parp, 0, &ulVal);
            cUsed = 1;
            if (!fOk)
                goto LBadNum;
            if (ulVal == 0 || (ulVal & (ulVal - 1)) != 0) {
                WARN2(0xfcb, L"FILEALIGN", ulVal);
            } else {
                pimage->grfSwitch |= 0x10;
                pimage->ImgOptHdr.FileAlignment = ulVal;
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("fixed")) {
            pimage->fFixed = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->fFixed = false;
            }
            pimage->grfSwitch |= 0x20;
        }
        else if (!fDir && IS("force")) {
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"multiple") == 0)
                    pimage->grfForce |= 2;
                else if (_wcsicmp(sz, L"pgo") == 0)
                    pimage->grfForce |= 4;
                else if (_wcsicmp(sz, L"pgorepro") == 0)
                    g_fForcePGORepro = true;
                else if (_wcsicmp(sz, L"unresolved") == 0)
                    pimage->grfForce |= 1;
                else
                    goto LBadArg;
            }
            if (pimage->grfForce == 0)
                pimage->grfForce = 3;
        }
        else if (IS("fullbuild")) {
            pimage->fNotFullBuild = false;
        }
        else if (!fDir && IS("functionpadmin")) {
            pimage->grfSwitch |= 0x40000000;
            if (FGotVal(parp, 0)) {
                fOk = iswdigit(*parp->rgarg[0].szVal) && FNumParp(parp, 0, &ulVal);
                cUsed = 1;
                if (!fOk)
                    goto LBadNum;
                pimage->cbFunctionPadMin = ulVal;
            }
        }
        else if (IS("heap")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (pimage->heapSpecified == 0 || !fDir) {
                if (*parp->rgarg[0].szVal != 0 && !FNum64Parp(parp, 0, &pimage->ImgOptHdr.SizeOfHeapReserve))
                    goto LBadNum;
                if (parp->carg < 2 || *parp->rgarg[1].szVal == 0) {
                    f = false;
                } else {
                    f = true;
                    if (!FNum64Parp(parp, 1, &pimage->ImgOptHdr.SizeOfHeapCommit))
                        goto LBadNum;
                }
                cUsed = 2;
                pimage->heapSpecified = (f ? 2 : 0) + 1;
                if (pimage->ImgOptHdr.SizeOfHeapCommit & 3)
                    pimage->ImgOptHdr.SizeOfHeapCommit = (pimage->ImgOptHdr.SizeOfHeapCommit & ~3ui64) + 4;
                if (pimage->ImgOptHdr.SizeOfHeapReserve & 3)
                    pimage->ImgOptHdr.SizeOfHeapReserve = (pimage->ImgOptHdr.SizeOfHeapReserve & ~3ui64) + 4;
                if (pimage->ImgOptHdr.SizeOfHeapReserve < pimage->ImgOptHdr.SizeOfHeapCommit) {
                    if (f)
                        Fatal(NULL, 0x4cd, L"/HEAP");
                    pimage->ImgOptHdr.SizeOfHeapReserve = pimage->ImgOptHdr.SizeOfHeapCommit;
                    pimage->heapSpecified = 2;
                }
            } else {
                cUsed = 2;
            }
        }
        else if (!fDir && IS("idlout")) {
            if (parp->carg == 0)
                goto LMissArg;
            g_IDLStuff.szIdlOut = parg->sz + 7;
            cUsed = 1;
            goto LCheckArgs;
        }
        else if (!fDir && IS("ignore")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                if (!iswdigit(*parp->rgarg[i].szVal) || !FNumParp(parp, i, &ulVal) || ulVal - 4000 > 999)
                    goto LBadNum;
                DisableWarning(ulVal);
            }
        }
        else if (!fDir && IS("ignoreidl")) {
            pimage->fIgnoreIdl = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("implib")) {
            if (parp->carg == 0)
                goto LMissArg;
            ImplibFilename = parg->sz + 7;
            if (szReproDir != NULL) {
                FreePv(szRepro);
                _wsplitpath_s(ImplibFilename, NULL, 0, NULL, 0, rgwchFName, 0x100, rgwchExt, 0x100);
                cch = (unsigned int)wcslen(rgwchFName) + (unsigned int)wcslen(rgwchExt) + 10;
                szRepro = (wchar_t*)PvAlloc(cch * 2);
                wcscpy_s(szRepro, cch, L"implib:");
                wcscat_s(szRepro, cch, L".\\");
                wcscat_s(szRepro, cch, rgwchFName);
                wcscat_s(szRepro, cch, rgwchExt);
            }
        }
        else if (IS("include")) {
            if (parp->carg == 0)
                goto LMissArg;
            pext = pimage->pst->LookupExternSz(parg->sz + 8, &fNew);
            pext->flags |= 0x1000000;
            f = true;                       // also take the module's reference
            if (!fINCR || !fDir) {
                for (pextl = pimage->pextIncludes; pextl != NULL; pextl = pextl->pnext)
                    if (pextl->pext == pext)
                        break;
                if (pextl == NULL) {
                    pextl = (IMAGE_EXT_LIST*)PvAlloc(8);
                    pextl->pext = pext;
                    pextl->pnext = pimage->pextIncludes;
                    pimage->pextIncludes = pextl;
                }
                f = fDir;
            }
            if (f && pmod != NULL) {
                AddReferenceExt(pext, pmod);
                if (fINCR) {
                    pextl = (IMAGE_EXT_LIST*)Malloc(8);
                    pextl->pext = pext;
                    pextl->pnext = pmod->pextRefs;
                    pmod->pextRefs = pextl;
                }
            }
            pimage->grfSwitch |= 0x80;
        }
        else if (IS("incremental")) {
            if (FGotVal(parp, 0)) {
                for (; i < parp->carg; i++) {
                    if (parp->rgarg[i].szKey != NULL)
                        goto LBadArg;
                    sz = parp->rgarg[i].szVal;
                    if (_wcsicmp(sz, L"yes") == 0)
                        fIncrSwitchValue = true;
                    else if (_wcsicmp(sz, L"no") == 0)
                        fIncrSwitchValue = false;
                    else if (_wcsicmp(sz, L"enc") == 0)
                        goto LNext;
                    else
                        goto LBadArg;
                }
            } else {
                fIncrSwitchValue = true;
            }
            fIncrSwitchUsed = true;
        }
        else if (!fDir && IS("integritycheck")) {
            pimage->ImgOptHdr.DllCharacteristics |= 0x80;
            goto LCheckArgs;
        }
        else if (!fDir && IS("keyfile")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (parp->carg != 1 || parp->rgarg[0].szKey != NULL)
                goto LBadArg;
            pimage->szKeyFile = parg->sz + 8;
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
                CopyFileToReproDir(NULL, NULL, pimage->szKeyFile, L"/keyfile:", false);
            }
        }
        else if (!fDir && IS("keycontainer")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (parp->carg != 1 || parp->rgarg[0].szKey != NULL)
                goto LBadArg;
            pimage->szKeyContainer = parg->sz + 13;
        }
        else if (!fDir && IS("largeaddressaware")) {
            pimage->ImgFileHdr.Characteristics |= 0x20;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->ImgFileHdr.Characteristics &= 0xffdf;
            }
            pimage->grfSwitch |= 0x100;
        }
        else if (!fDir && IS("last")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            AddUtf8Argument(pmod, &LastSectionNames, parp->rgarg[0].szVal);
        }
        else if (!fDir && IS("lbr")) {
            g_fPrintLBRStat = true;
            if (parp->carg != 0) {
                g_rgLBRSizes.setSize(0);
                for (cUsed = 0; cUsed < parp->carg; cUsed++) {
                    if (!iswdigit(*parp->rgarg[cUsed].szVal) || !FNumParp(parp, cUsed, &ulVal))
                        goto LBadNum;
                    g_rgLBRSizes.append(ulVal);
                }
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("libpath")) {
            // handled by the command-line prescan
        }
        else if (!fDir && IS("ltcg")) {
            pimage->fLtcg = true;
            if (parp->carg != 0) {
                if (parp->carg != 1)
                    goto LBadArg;
                sz = parp->rgarg[0].szVal;
                if (_wcsicmp(sz, L"pgupdate") == 0 || _wcsicmp(sz, L"pgu") == 0) {
                    if ((pimage->grfSwitch & 0x200000) != 0)
                        WARN2(0xfeb, L"LTCG:PGO", L"LTCG:PGI");
                    else {
                        g_fPGU = true;
                        g_fPGO = true;
                    }
                } else if (_wcsicmp(sz, L"pgoptimize") == 0 || _wcsicmp(sz, L"pgo") == 0) {
                    if ((pimage->grfSwitch & 0x200000) != 0)
                        WARN2(0xfeb, L"LTCG:PGO", L"LTCG:PGI");
                    else
                        g_fPGO = true;
                } else if (_wcsicmp(sz, L"pginstrument") == 0 || _wcsicmp(sz, L"pgi") == 0) {
                    if (!g_fPGO)
                        pimage->grfSwitch |= 0x200000;
                    else
                        WARN2(0xfeb, L"LTCG:PGI", g_fPGU ? L"LTCG:PGU" : L"LTCG:PGO");
                } else if (_wcsicmp(sz, L"nostatus") == 0) {
                    g_fLTCGStatus = false;
                } else if (_wcsicmp(sz, L"status") == 0) {
                    g_fLTCGStatus = true;
                } else {
                    goto LBadArg;
                }
            }
        }
        else if (!fDir && IS("ltcgasmlist")) {
            fMachine = false;
            fSource = false;
            fUnicode = false;
            memset(rgwchOpt, 0, sizeof(rgwchOpt));
            rgwchOpt[0] = L'-';
            rgwchOpt[1] = L'F';
            rgwchOpt[2] = L'A';
            rgwchOpt[3] = L'a';
            for (; i < parp->carg; i++) {
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"machinecode") == 0) {
                    if (!fMachine) {
                        fMachine = true;
                        wcscat(rgwchOpt, L"c");
                    }
                } else if (_wcsicmp(sz, L"source") == 0) {
                    if (!fSource) {
                        fSource = true;
                        wcscat(rgwchOpt, L"s");
                    }
                } else if (_wcsicmp(sz, L"unicode") == 0) {
                    if (!fUnicode) {
                        fUnicode = true;
                        wcscat(rgwchOpt, L"u");
                    }
                } else {
                    goto LBadArg;
                }
            }
            AddCompilerArg(SzDup(rgwchOpt));
        }
        else if (!fDir && IS("ltcgout")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey == NULL) {
                    sz = parp->rgarg[i].szVal;
                    if (_wcsicmp(sz, L"allmeta") == 0)
                        g_szLTCGMetaOutSuffix = L"_meta";
                    else
                        g_szLTCGOutFilename = sz;
                } else if (_wcsicmp(parp->rgarg[i].szKey, L"allmeta") == 0) {
                    g_szLTCGMetaOutSuffix = parp->rgarg[i].szVal;
                } else {
                    _wfullpath(rgwchPath, parp->rgarg[i].szKey, 0x104);
                    sz = parp->rgarg[i].szVal;
                    AddArgumentToList(pmod, &g_nlLTCGMetaOutFilenames, SzDup(sz), sz);
                }
            }
        }
        else if (!fDir && IS("machine")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            sz = parp->rgarg[0].szVal;
            cUsed = 1;
            pimage->ImgFileHdr.Machine = wMachineFromSz(sz);
            if (pimage->ImgFileHdr.Machine == 0)
                WARN2(0xfac, sz, L"ARM, EBC, IA64, MIPS, MIPS16, MIPSFPU, MIPSFPU16, SH4, THUMB, X64, or X86");
            pimage->grfSwitch |= 0x200;
            goto LCheckArgs;
        }
        else if (!fDir && IS("manifest")) {
            pimage->fManifest = true;
            pimage->fManifestNo = false;
            if (parp->carg != 0) {
                if (parp->carg != 1 || _wcsicmp(parg->sz + 9, L"no") != 0)
                    goto LBadArg;
                pimage->fManifest = false;
                pimage->fManifestNo = true;
            }
        }
        else if (!fDir && IS("manifestheader")) {
            pimage->fManifestHeader = true;
            if (parp->carg != 0) {
                if (parp->carg != 1 || _wcsicmp(parg->sz + 15, L"no") != 0)
                    goto LBadArg;
                pimage->fManifestHeader = false;
            }
        }
        else if (!fDir && IS("manifestfile")) {
            if (parp->carg == 0)
                goto LMissArg;
            pimage->szManifestFile = parg->sz + 13;
            if (szReproDir != NULL) {
                _wsplitpath_s(pimage->szManifestFile, NULL, 0, NULL, 0, rgwchFName, 0x200, rgwchExt, 0x100);
                FreePv(szRepro);
                cch = (unsigned int)wcslen(rgwchFName) + (unsigned int)wcslen(rgwchExt) + 0x14;
                szRepro = (wchar_t*)PvAlloc(cch * 2);
                swprintf_s(szRepro, cch, L"manifestfile:.\\%s%s", rgwchFName, rgwchExt);
            }
        }
        else if (IS("manifestdependency")) {
            if (parp->carg == 0)
                goto LMissArg;
            pimage->fManifest = true;
            sz = g_ustManifest.SzAdd(parg->sz + 19, &fNew);
            g_slManifestDeps.AddToList(sz);
        }
        else if (!fDir && IS("map")) {
            pimage->fMap = true;
            if (parp->carg != 0) {
                szInfoFilename = parg->sz + 4;
                if (szReproDir != NULL) {
                    _wsplitpath_s(szInfoFilename, NULL, 0, NULL, 0, rgwchFName, 0x200, rgwchExt, 0x100);
                    FreePv(szRepro);
                    cch = (unsigned int)wcslen(rgwchFName) + (unsigned int)wcslen(rgwchExt) + 0xb;
                    szRepro = (wchar_t*)PvAlloc(cch * 2);
                    swprintf_s(szRepro, cch, L"map:.\\%s%s", rgwchFName, rgwchExt);
                }
            }
            pimage->grfSwitch |= 0x400;
        }
        else if (!fDir && IS("mapinfo")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            pimage->grfSwitch |= 0x400;
            pimage->fMap = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"exports") == 0)
                    pimage->fMapExports = true;
                else if (_wcsicmp(sz, L"tokens") == 0)
                    pimage->fMapTokens = true;
                else if (_wcsicmp(sz, L"lines") == 0)
                    WARN1(0x1080, L"/MAPINFO:LINES");
                else
                    goto LBadArg;
            }
            cUsed = i;
            goto LCheckArgs;
        }
        else if (IS("merge")) {
            if (parp->carg == 0)
                goto LMissArg;
            szT = Strdup(parg->sz + 6);
            pch = wcschr(szT, L'=');
            if (pch == NULL || pch == szT || pch[1] == 0)
                goto LBadArg;
            *pch = 0;
            if (!FValidSecName(szT))
                Fatal(szCom, 0x4a0, szT, parg->sz);
            if (!FValidSecName(pch + 1))
                Fatal(szCom, 0x4a0, pch + 1, parg->sz);
            AddArgumentToList(pmod, &MergeSwitches, szT, pch + 1);
            pimage->grfSwitch |= 0x800;
        }
        else if (!fDir && IS("midl")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (parp->carg == 1) {
                sz = parg->sz + 5;
                g_rgszMidlArgs.append(sz);
                if (szReproDir != NULL) {
                    FreePv(szRepro);
                    szRepro = NULL;
                    CopyFileToReproDir(NULL, NULL, parg->sz + 6, L"/midl:@", false);
                }
                cUsed = 1;
            }
            goto LCheckArgs;
        }
        else if (IS("name")) {
            if (parp->carg == 0)
                goto LMissArg;
            if (!fDir)
                WARN1(0xfcc, parg->sz);
        }
        else if (!fDir && IS("noassembly")) {
            pimage->fAssembly = false;
            goto LCheckArgs;
        }
        else if (IS("nodefaultlib") || IS("nod")) {
            if (parp->carg == 0) {
                pimage->fNoDefaultLib = true;
                if (!pimage->fNoDefaultLibNoted) {
                    if (g_fVerbose)
                        Message(0x2337);
                    pimage->fNoDefaultLibNoted = true;
                }
            } else {
                NoDefaultLib(parg->sz + (IS("nod") ? 4 : 13), (LIBS*)pmod);
            }
        }
        else if (!fDir && IS("noentry")) {
            pimage->fNoEntry = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("nologo")) {
            fNoLogo = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("nooptidata")) {
            pimage->fNoOptIData = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("noltcgoptref")) {
            pimage->fNoLtcgOptRef = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("nxcompat")) {
            pimage->ImgOptHdr.DllCharacteristics |= 0x100;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->ImgOptHdr.DllCharacteristics &= 0xfeff;
            }
            pimage->grfSwitch |= 0x20000000;
        }
        else if (!fDir && IS("opt")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL) {
                    // OPT:ICF=n
                    if (_wcsicmp(parp->rgarg[i].szKey, L"icf") != 0 ||
                        !iswdigit(*parp->rgarg[i].szVal) ||
                        !FNumParp(parp, i, &ulIcf))
                        goto LBadArg;
                    pimage->grfSwitch |= 0x1000;
                    g_cICFIterMax = ulIcf;
                    pimage->fOptIcf = true;
                    cUsed = i + 1;
                    goto LCheckArgs;
                }
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"icf") == 0) {
                    if (i + 1 < parp->carg) {
                        const wchar_t* szN = parp->rgarg[i + 1].szVal;
                        if (*szN == 0 || (iswdigit(*szN) && FNumParp(parp, i + 1, &ulIcf))) {
                            g_cICFIterMax = ulIcf;
                            i++;
                        }
                    }
                    pimage->grfSwitch |= 0x1000;
                    pimage->fOptIcf = true;
                } else if (_wcsicmp(sz, L"lbr") == 0) {
                    pimage->grfSwitch |= 0x1000000;
                    pimage->fOptLbr = true;
                } else if (_wcsicmp(sz, L"noicf") == 0) {
                    pimage->grfSwitch |= 0x1000;
                    pimage->fOptIcf = false;
                } else if (_wcsicmp(sz, L"nolbr") == 0) {
                    pimage->grfSwitch |= 0x1000000;
                    pimage->fOptLbr = false;
                } else if (_wcsicmp(sz, L"noref") == 0) {
                    pimage->grfSwitch |= 0x2000;
                    pimage->fOptRef = false;
                } else if (_wcsicmp(sz, L"nowin98") == 0) {
                    pimage->fOptWin98 = false;
                    pimage->grfSwitch |= 0x4000;
                } else if (_wcsicmp(sz, L"ref") == 0) {
                    pimage->grfSwitch |= 0x2000;
                    pimage->fOptRef = true;
                } else if (_wcsicmp(sz, L"win98") == 0) {
                    pimage->fOptWin98 = true;
                    pimage->grfSwitch |= 0x4000;
                } else {
                    goto LBadArg;
                }
            }
        }
        else if (!fDir && IS("order")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (parg->sz[6] != L'@')
                goto LBadArg;
            pimage->szOrder = parg->sz + 7;
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
                CopyFileToReproDir(NULL, NULL, pimage->szOrder, L"/order:@", false);
            }
        }
        else if (!fDir && IS("osversion")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (parp->rgarg[0].szKey != NULL)
                goto LBadArg;
            sz = parp->rgarg[0].szVal;
            cUsed = 1;
            ulMinor = 0;
            pch = wcschr((wchar_t*)sz, L'.');
            if ((pch != NULL && (swscanf_s(pch + 1, L"%u", &ulMinor) != 1 || ulMinor > 0xffff)) ||
                swscanf_s(sz, L"%u", &ulMajor) != 1 || ulMajor > 0xffff)
                goto LBadNum;
            pimage->grfSwitch |= 0x8000;
            pimage->ImgOptHdr.MajorOperatingSystemVersion = (unsigned short)ulMajor;
            pimage->ImgOptHdr.MinorOperatingSystemVersion = (unsigned short)ulMinor;
            goto LCheckArgs;
        }
        else if (IS("out")) {
            if (parp->carg == 0)
                goto LMissArg;
            sz = parg->sz + 4;
            if ((!pimage->fOutSpecified && !fOpenedOutFilename) || !fDir) {
                pimage->fOutSpecified = true;
                OutFilename = sz;
                if (szReproDir != NULL) {
                    _wsplitpath_s(sz, NULL, 0, NULL, 0, rgwchFName, 0x200, rgwchExt, 0x100);
                    FreePv(szRepro);
                    cch = (unsigned int)wcslen(rgwchFName) + (unsigned int)wcslen(rgwchExt) + 0xb;
                    szRepro = (wchar_t*)PvAlloc(cch * 2);
                    swprintf_s(szRepro, cch, L"out:.\\%s%s", rgwchFName, rgwchExt);
                }
            } else {
                _wsplitpath_s(OutFilename, NULL, 0, NULL, 0, rgwchFName, 0x200, rgwchExt, 0x100);
                wcscat(rgwchFName, rgwchExt);
                if (lstrcmpiW(rgwchFName, sz) != 0)
                    WARN2(0xfe6, sz, OutFilename);
            }
        }
        else if (!fDir && IS("pchmap")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            szT = Strdup(parp->rgarg[0].szVal);
            pch = wcschr(szT, L'=');
            if (pch == NULL || pch == szT || pch[1] == 0)
                goto LBadArg;
            AddArgumentToList(pmod, &PchMapping, szT, NULL);
            cUsed = parp->carg;
            goto LCheckArgs;
        }
        else if (!fDir && IS("pdb")) {
            if (parp->carg == 0)
                goto LMissArg;
            szPdbFilename = Strdup(parg->sz + 4);
            if (szReproDir != NULL) {
                _wsplitpath_s(szPdbFilename, NULL, 0, NULL, 0, rgwchFName, 0x200, rgwchExt, 0x100);
                if (rgwchFName[0] != 0 && rgwchExt[0] != 0) {
                    FreePv(szRepro);
                    cch = (unsigned int)wcslen(rgwchFName) + (unsigned int)wcslen(rgwchExt) + 0xb;
                    szRepro = (wchar_t*)PvAlloc(cch * 2);
                    swprintf_s(szRepro, cch, L"pdb:.\\%s%s", rgwchFName, rgwchExt);
                }
            }
        }
        else if (!fDir && IS("pdbaltpath")) {
            if (parp->carg == 0)
                goto LMissArg;
            szPdbAltPath = SzDup(parg->sz + 11);
            pimage->pdbPathMode = 1;
        }
        else if (!fDir && IS("pdbcompress")) {
            pimage->fPdbCompress = true;
        }
        else if (!fDir && IS("pdbpath")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (parp->rgarg[0].szKey != NULL)
                goto LBadArg;
            sz = parp->rgarg[0].szVal;
            cUsed = 1;
            if (_wcsicmp(sz, L"none") == 0) {
                szPdbAltPath = SzDup(sz);
                pimage->pdbPathMode = 1;
            } else if (_wcsicmp(sz, L"sourcemap") == 0) {
                pimage->pdbPathMode = 2;
            } else {
                goto LBadArg;
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("pdbstripped")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            pimage->szPdbStripped = Strdup(parp->rgarg[0].szVal);
        }
        else if (!fDir && IS("pgd")) {
            if (parp->carg == 0)
                goto LMissArg;
            g_szPGD = SzDup(parg->sz + 4);
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
            }
        }
        else if (!fDir && IS("pgi")) {
            if (g_fPGO)
                WARN2(0xfeb, L"PGI", L"PGO");
            pimage->grfSwitch |= 0x200000;
            g_fInternalPGI = true;
        }
        else if (!fDir && IS("pgo")) {
            if ((pimage->grfSwitch & 0x200000) != 0)
                WARN2(0xfeb, L"PGO", L"PGI");
            g_fPGO = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"noopt") != 0)
                    goto LBadArg;
                g_fNoPogoOpt = true;
            }
        }
        else if (!fDir && IS("profile")) {
            pimage->fProfile = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("release")) {
            pimage->fRelease = true;
            goto LCheckArgs;
        }
        else if (IS("re")) {
            pimage->fRe = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("savebaserelocations")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            pimage->szSaveBaseRelocs = Strdup(parp->rgarg[0].szVal);
        }
        else if (!fDir && IS("safeseh")) {
            pimage->fSafeSeh = true;
            pimage->fSafeSeh2 = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->fSafeSeh = false;
                pimage->fSafeSeh2 = false;
            }
            pimage->grfSwitch |= 0x2000000;
        }
        else if (IS("section")) {
            if (parp->carg == 0)
                goto LMissArg;
            sz = parg->sz + 8;
            pch = wcschr((wchar_t*)sz, L',');
            if (pch == NULL)
                goto LBadArg;
            cb = (int)(pch - sz) * 2;
            pv = PvAlloc(cb + 2);
            memcpy(pv, sz, cb);
            *(wchar_t*)((char*)pv + cb) = 0;
            if (!FValidSecName((const wchar_t*)pv))
                Fatal(szCom, 0x4a0, pv, parg->sz);
            FreePv(pv);
            AddUtf8Argument(pmod, &SectionNames, sz);
            if (!fDir)
                pimage->grfSwitch |= 0x10000;
        }
        else if (!fDir && IS("skipincrementalchecks")) {
            fSkipIncrChecks = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("sourcemap")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (parg->sz[10] != L'@')
                goto LBadArg;
            pimage->szSourceMap = parg->sz + 11;
            if (szReproDir != NULL) {
                FreePv(szRepro);
                szRepro = NULL;
                CopyFileToReproDir(NULL, NULL, pimage->szSourceMap, L"/sourcemap:@", false);
            }
        }
        else if (IS("stack")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (pimage->stackSpecified == 0 || !fDir) {
                if (*parp->rgarg[0].szVal != 0 && !FNum64Parp(parp, 0, &pimage->ImgOptHdr.SizeOfStackReserve))
                    goto LBadNum;
                if (parp->carg < 2 || *parp->rgarg[1].szVal == 0) {
                    f = false;
                } else {
                    f = true;
                    if (!FNum64Parp(parp, 1, &pimage->ImgOptHdr.SizeOfStackCommit))
                        goto LBadNum;
                }
                cUsed = 2;
                pimage->stackSpecified = (f ? 2 : 0) + 1;
                if (pimage->ImgOptHdr.SizeOfStackCommit & 3)
                    pimage->ImgOptHdr.SizeOfStackCommit = (pimage->ImgOptHdr.SizeOfStackCommit & ~3ui64) + 4;
                if (pimage->ImgOptHdr.SizeOfStackReserve & 3)
                    pimage->ImgOptHdr.SizeOfStackReserve = (pimage->ImgOptHdr.SizeOfStackReserve & ~3ui64) + 4;
                if (pimage->ImgOptHdr.SizeOfStackReserve < pimage->ImgOptHdr.SizeOfStackCommit) {
                    if (f)
                        Fatal(NULL, 0x4cd, L"/STACK");
                    pimage->ImgOptHdr.SizeOfStackReserve = pimage->ImgOptHdr.SizeOfStackCommit;
                    pimage->stackSpecified = 2;
                }
            } else {
                cUsed = 2;
            }
            goto LCheckArgs;
        }
        else if (!fDir && IS("stub")) {
            if (parp->carg == 0)
                goto LMissArg;
            szFile = parg->sz + 5;
            fRedir = false;
            if (pfnWow64DisableWow64FsRedirection != NULL)
                fRedir = pfnWow64DisableWow64FsRedirection(&pv) != 0;
            pf = _wfsopen(szFile, L"rb", _SH_DENYWR);
            if (pf == NULL) {
                _wsplitpath_s(szFile, rgwchDrv, 3, rgwchDir, 0x100, rgwchFName, 0x200, rgwchExt, 0x100);
                if (rgwchDrv[0] == 0 && rgwchDir[0] == 0) {
                    // no directory given: look next to link.exe itself
                    _wsplitpath_s(_wpgmptr, rgwchDrv, 3, rgwchDir, 0x100, NULL, 0, NULL, 0);
                    _wmakepath_s(rgwchPath, 0x104, rgwchDrv, rgwchDir, rgwchFName, rgwchExt);
                    pf = _wfsopen(rgwchPath, L"rb", _SH_DENYWR);
                }
            }
            if (fRedir)
                pfnWow64RevertWow64FsRedirection(pv);
            if (pf == NULL)
                Fatal(szFile, 0x450, szFile);
            cch = (unsigned int)_filelength(_fileno(pf));
            if (cch == 0xffffffff)
                Fatal(szFile, 0x453, szFile);
            if ((int)cch < 0x40)
                Fatal(szFile, 0x46c, szFile);
            cbPad = cch;
            if (cch & 7)
                cbPad = (cch & 0xfffffff8) + 8;
            pb = (unsigned char*)PvAlloc(cbPad);
            if (fread(pb, 1, cch, pf) != cch)
                Fatal(szFile, 0x453, szFile);
            fclose(pf);
            if ((int)cch < (int)cbPad)
                memset(pb + cch, 0, cbPad - cch);
            if (*(unsigned short*)pb != 0x5a4d)
                Fatal(szFile, 0x46c, szFile);
            if (*(unsigned short*)(pb + 0x18) < 0x40)           // e_lfarlc: not a PE-style stub
                WARN1(0xfdc, szFile);
            pimage->grfSwitch |= 0x20000;
            pimage->pbStub = pb;
            pimage->cbStub = cbPad;
        }
        else if (IS("subsystem")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (i == 0) {
                    if (_wcsicmp(sz, L"console") == 0) {
                        pimage->ImgOptHdr.Subsystem = 3;
                    } else if (_wcsicmp(sz, L"efi_application") == 0) {
                        pimage->ImgFileHdr.Characteristics |= 0x2000;
                        pimage->ImgOptHdr.Subsystem = 10;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"efi_boot_service_driver") == 0) {
                        pimage->ImgFileHdr.Characteristics |= 0x2000;
                        pimage->ImgOptHdr.Subsystem = 11;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"efi_runtime_driver") == 0) {
                        pimage->ImgFileHdr.Characteristics |= 0x2000;
                        pimage->ImgOptHdr.Subsystem = 12;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"efi_rom") == 0) {
                        pimage->ImgFileHdr.Characteristics |= 0x2000;
                        pimage->ImgOptHdr.Subsystem = 13;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"native") == 0) {
                        pimage->ImgOptHdr.Subsystem = 1;
                        pimage->fRelease = true;
                    } else if (_wcsicmp(sz, L"posix") == 0) {
                        pimage->ImgOptHdr.Subsystem = 7;
                    } else if (_wcsicmp(sz, L"windows") == 0) {
                        pimage->ImgOptHdr.Subsystem = 2;
                    } else if (_wcsicmp(sz, L"windowsce") == 0) {
                        pimage->ImgOptHdr.Subsystem = 9;
                        pimage->fWindowsCE = true;
                    } else if (_wcsicmp(sz, L"xbox") == 0) {
                        pimage->ImgOptHdr.Subsystem = 14;
                    } else if (_wcsicmp(sz, L"boot_application") == 0) {
                        pimage->ImgOptHdr.Subsystem = 0x10;
                        pimage->fRelease = true;
                    } else {
                        goto LBadArg;
                    }
                    pimage->grfSwitch |= 0x40000;
                } else {
                    if (i != 1)
                        goto LBadArg;
                    ulMinor = 0;
                    pch = wcschr((wchar_t*)sz, L'.');
                    if ((pch != NULL && (swscanf_s(pch + 1, L"%u", &ulMinor) != 1 || ulMinor > 0xffff)) ||
                        swscanf_s(sz, L"%u", &ulMajor) != 1 || ulMajor > 0xffff)
                        goto LBadNum;
                    if (FValidSubsystemVersion(pimage->ImgOptHdr.Subsystem, *(_IMAGE_OPTIONAL_HEADER64*)&pimage->ImgOptHdr, (unsigned short)ulMajor, (unsigned short)ulMinor, false)) {
                        pimage->grfSwitch |= 0x80000;
                        pimage->ImgOptHdr.MajorSubsystemVersion = (unsigned short)ulMajor;
                        pimage->ImgOptHdr.MinorSubsystemVersion = (unsigned short)ulMinor;
                    } else {
                        WARN1(0xfaa, sz);
                    }
                }
            }
        }
        else if (!fDir && IS("swaprun")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"cd") == 0)
                    pimage->ImgFileHdr.Characteristics |= 0x400;
                else if (_wcsicmp(sz, L"net") == 0)
                    pimage->ImgFileHdr.Characteristics |= 0x800;
                else
                    goto LBadArg;
            }
        }
        else if (!fDir && IS("test")) {
            fTest = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("time")) {
            ticCounter.fTime = true;
            goto LCheckArgs;
        }
        else if (!fDir && IS("tlbid")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            fOk = iswdigit(*parp->rgarg[0].szVal) && FNumParp(parp, 0, &ulVal);
            cUsed = 1;
            if (!fOk)
                goto LBadNum;
            if (ulVal == 0 || ulVal > 0xffff)
                WARN2(0x107c, L"TLBID", ulVal);
            else
                g_IDLStuff.tlbid = (unsigned short)ulVal;
            goto LCheckArgs;
        }
        else if (!fDir && IS("tlbout")) {
            if (parp->carg == 0)
                goto LMissArg;
            g_IDLStuff.szTlbOut = parg->sz + 7;
            cUsed = 1;
            goto LCheckArgs;
        }
        else if (!fDir && IS("tsaware")) {
            pimage->ImgOptHdr.DllCharacteristics |= 0x8000;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                pimage->ImgOptHdr.DllCharacteristics &= 0x7fff;
            }
            pimage->grfSwitch |= 0x100000;
        }
        else if (!fDir && IS("verbose")) {
            if (!FGotVal(parp, 0)) {
                g_fVerbose = true;
                pimage->grfVerbose = 0x1f;
                goto LCheckArgs;
            }
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"lib") == 0)
                    pimage->grfVerbose |= 1;
                else if (_wcsicmp(sz, L"ref") == 0)
                    pimage->grfVerbose |= 2;
                else if (_wcsicmp(sz, L"icf") == 0)
                    pimage->grfVerbose |= 4;
                else if (_wcsicmp(sz, L"safeseh") == 0)
                    pimage->grfVerbose |= 8;
                else if (_wcsicmp(sz, L"clr") == 0)
                    pimage->grfVerbose |= 0x10;
                else
                    goto LBadArg;
            }
        }
        else if (IS("version")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            if (parp->rgarg[0].szKey != NULL)
                goto LBadArg;
            sz = parp->rgarg[0].szVal;
            cUsed = 1;
            ulMinor = 0;
            pch = wcschr((wchar_t*)sz, L'.');
            if ((pch != NULL && (swscanf_s(pch + 1, L"%u", &ulMinor) != 1 || ulMinor > 0xffff)) ||
                swscanf_s(sz, L"%u", &ulMajor) != 1 || ulMajor > 0xffff)
                goto LBadNum;
            pimage->grfSwitch |= 0x40;
            pimage->ImgOptHdr.MajorImageVersion = (unsigned short)ulMajor;
            pimage->ImgOptHdr.MinorImageVersion = (unsigned short)ulMinor;
            goto LCheckArgs;
        }
        else if (!fDir && IS("windowsce")) {
            if (!FGotVal(parp, 0))
                goto LMissArg;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    goto LBadArg;
                sz = parp->rgarg[i].szVal;
                if (_wcsicmp(sz, L"emulation") == 0)
                    pimage->fWceEmulation = true;
                else if (_wcsicmp(sz, L"convert") == 0)
                    pimage->fWceConvert = true;
                else
                    goto LBadArg;
            }
        }
        else if (!fDir && IS("wx")) {
            fWarningIsError = true;
            for (; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL || _wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    goto LBadArg;
                fWarningIsError = false;
            }
            cUsed = i;
            goto LCheckArgs;
        }
        else if (!fDir && IS("xoff")) {
            fExceptionsOff = true;
            goto LCheckArgs;
        }
        else if (!fDir) {
            WARN1(0xfcc, parg->sz);                 // unknown option ignored
        }
        else {
            WARN1(0x1085, parg->sz);                // unknown (or command-line only) directive
        }
        goto LNext;

LCheckArgs:
        if (cUsed < parp->carg)
            WARN1(0xfd8, parg->sz);                 // extra arguments ignored

LNext:
        szT = szRepro;
        cDone++;
        parg = parg->pargNext;
        if (!fDir && szReproDir != NULL && szRepro != NULL)
            fwprintf(pfileReproResponse, L"\"/%s\"\r\n", szRepro);
        FreePv(szT);
    } while (cDone < SwitchArguments.carg);

LDone:
    szPhase = szPhaseSave;
    return;

LMissArg:
    Fatal(szCom, 0x47a, parg->sz);                  // a required argument is missing
LBadArg:
    Fatal(szCom, 0x45d, parg->sz);                  // bad argument
LBadNum:
    Fatal(szCom, 0x47b, parg->sz);                  // bad number

#undef IS
}

// @ 0x470460  regs: eax=pimage
void __stdcall DisableIncrementalLink(IMAGE* pimage)
{
    fINCR = false;
    if (pimage->ImgFileHdr.Machine != 0)
        g_cbExternal = 0x2c;
}

// @ 0x470480  regs: esi=pimage
void __stdcall CheckSwitchesForIncrementalLink(IMAGE* pimage)
{
    const wchar_t* szWhat;

    fINCR = true;
    if (pimage->fRe) {
        if (OutFilename != NULL) {
            fINCR = true;
            return;
        }
        Fatal(NULL, 0x4c4, L"/RE", L"/OUT");
    }
    if (!pimage->fProfile) {
        if (fPdb && g_grfDebugType != 1 && g_grfDebugType != 0 && pimage->debugInfo != 0) {
            if (fIncrSwitchValue)
                WARN2(0xfeb, L"INCREMENTAL", L"DEBUGTYPE");
            DisableIncrementalLink(pimage);
            return;
        }
        if (!pimage->fLtcg) {
            if (!g_fPGO && (pimage->grfSwitch & 0x200000) == 0) {
                bool fOff;
                if (fIncrSwitchUsed)
                    fOff = !fIncrSwitchValue;
                else
                    fOff = (pimage->debugInfo == 0);
                if (fOff) {
                    DisableIncrementalLink(pimage);
                    return;
                }
                if (pimage->grfForce != 0) {
                    if (fIncrSwitchUsed)
                        WARN2(0xfeb, L"INCREMENTAL", L"FORCE");
                    DisableIncrementalLink(pimage);
                    return;
                }
                if (pimage->fOptIcf) {
                    if (fIncrSwitchUsed)
                        WARN2(0xfeb, L"INCREMENTAL", L"OPT:ICF");
                    DisableIncrementalLink(pimage);
                    return;
                }
                if (pimage->fOptRef) {
                    if (fIncrSwitchUsed)
                        WARN2(0xfeb, L"INCREMENTAL", L"OPT:REF");
                    DisableIncrementalLink(pimage);
                    return;
                }
                if (pimage->szOrder != NULL) {
                    if (fIncrSwitchUsed)
                        WARN2(0xfeb, L"INCREMENTAL", L"ORDER");
                    DisableIncrementalLink(pimage);
                    return;
                }
                if (pimage->fRelease) {
                    if (fIncrSwitchUsed)
                        WARN2(0xfeb, L"INCREMENTAL", L"RELEASE");
                    DisableIncrementalLink(pimage);
                    return;
                }
                if ((pimage->grfSwitch & 0x10000000) == 0) {
                    if (FIncrementalLinkSupported(pimage))
                        return;
                    DisableIncrementalLink(pimage);
                    return;
                }
                if (fIncrSwitchUsed)
                    WARN2(0xfeb, L"INCREMENTAL", L"CLRIMAGETYPE");
                DisableIncrementalLink(pimage);
                return;
            }
            if (!fIncrSwitchValue)
                goto LOff;
            szWhat = g_fPGO ? L"PGO" : L"PGI";
        } else {
            if (!fIncrSwitchValue)
                goto LOff;
            szWhat = L"LTCG";
        }
    } else {
        if (!fIncrSwitchValue)
            goto LOff;
        szWhat = L"PROFILE";
    }
    WARN2(0xfeb, L"INCREMENTAL", szWhat);
LOff:
    fINCR = false;
    if (pimage->ImgFileHdr.Machine != 0)
        g_cbExternal = 0x2c;
}

// @ 0x470710
int __stdcall SpawnFullBuild(bool fIncr, const wchar_t* szOpt)
{
    const wchar_t** rgsz;
    wchar_t* szExe;
    const wchar_t* szCmd;
    wchar_t chEnd;
    unsigned int cch;
    int i;
    intptr_t rc;

    fflush(NULL);
    rgsz = (const wchar_t**)PvAllocInl(0x18);
    cch = (unsigned int)wcslen(savArgv[0]) + 3;
    szExe = (wchar_t*)PvAllocInl(cch * 2);
    swprintf_s(szExe, cch, L"\"%s\"", savArgv[0]);
    rgsz[0] = szExe;
    if (fIncr && g_szIncrCmdLine != NULL) {
        rgsz[1] = g_szIncrCmdLine;
        if (fTest)
            PostNote(NULL, 0x178b, g_szIncrCmdLine);
    } else {
        // the command line minus the program name
        szCmd = GetCommandLineW();
        chEnd = L' ';
        if (*szCmd == L'"') {
            chEnd = L'"';
            szCmd++;
        }
        while (*szCmd != chEnd)
            szCmd++;
        if (*szCmd == L'"')
            szCmd++;
        rgsz[1] = szCmd + 1;
    }
    if (szOpt == NULL) {
        rgsz[2] = fIncr ? L"/incremental:yes" : L"/incremental:no";
        rgsz[3] = L"/nologo";
        rgsz[4] = L"/fullbuild";
        rgsz[5] = NULL;
    } else {
        rgsz[2] = szOpt;
        rgsz[3] = NULL;
    }
    if (g_fVerbose) {
        if (!fStdOutConsole)
            fputwc(L'\n', pfileStdOut);
        else
            _putwch(L'\n');
        Message(0x2347, L"LINK.EXE");
        for (i = 1; rgsz[i] != NULL; i++)
            StdOutPrintf(L" %s\n", rgsz[i]);
    }
    fflush(NULL);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    rc = _wspawnv(_P_WAIT, _wpgmptr, rgsz);
    if (rc == -1)
        Fatal(NULL, 0x486, _wpgmptr);
    HeapFree(Heap::hheap, 0, rgsz);
    HeapFree(Heap::hheap, 0, szExe);
    return (int)rc;
}

// @ 0x470920  regs: ecx=pimage
void __stdcall ResetLibsAndMods(IMAGE* pimage)
{
    for (LIBS* plib = pimage->plibHead; plib != NULL; plib = plib->plibNext) {
        for (MOD* pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext)
            pmod->flags &= ~8;
        if ((plib->flags & 4) == 0) {
            plib->c28 = 0;
            for (int i = 0; i < plib->cpv; i++)
                plib->rgpv[i] = NULL;
            plib->c08 = 0;
            plib->cpv = 0;
            plib->rgpv = NULL;
        }
    }
}

// @ 0x470990  regs: eax=pcb ecx=pimage (edi also pimage)
void __stdcall SaveImage(IMAGE* pimage, unsigned long* pcb)
{
    ResetLibsAndMods(pimage);
    if (!fIncrDbFile)
        pimage->rvaEntry = (pextEntry != NULL && pextEntry->pcon != NULL) ? pextEntry->pcon->rva : 0;
    if (pcb != NULL)
        *pcb = pimage->ImgOptHdr.SizeOfImage;
    pimage->pst->AllowInserts();
    if (psecDebug != NULL)
        psecDebug->flags &= ~0x800;
    SaveEXEInfo(OutFilename, pimage);
    ST* pst = pimage->pst;
    if (pst->cb != 0) {
        void* pv = Malloc(pst->cb);
        memcpy(pv, pst->pb, pst->cb);
        pst->pb = (unsigned char*)pv;
    }
    CloseHeap();
    FileClose(FileIncrDbHandle, true);
}

// @ 0x470a30
int __stdcall LinkerMain(int argc, unsigned short** const argv)
{
    IMAGE* pimage;
    const wchar_t* szPhaseSave;
    const wchar_t* szSub;
    const wchar_t* szWhat;
    wchar_t rgwchDrv[3], rgwchDir[0x100], rgwchFName[0x104];
    unsigned long cbImage;
    unsigned long baseLo, baseHi;
    bool fMap, fLaa, f64, fPgi, fDriver;
    unsigned __int64 qLimit;
    int rc;

    szPhaseSave = szPhase;
    szPhase = L"LinkerMain";
    if (argc < 2)
        LinkerUsage();
    PrescanCommandLine(argc, argv, L"LINK", L"_LINK_");
    CheckForReproDir();
    ParseCommandLine(argc, argv, L"_LINK_", L"LINK", false);
    if (g_fPGO)
        ReadPogoLinkInfo();
    g_IDLStuff.tlbid = 1;
    if (FScanSwitches(NULL))
        fNoLogo = true;
    InitImage(&pimage);
    ProcessLinkerSwitches(pimage, NULL, false);

    pimage->grfDebugType = g_grfDebugType;
    if (g_grfDebugType == 0)
        pimage->grfDebugType = 1;
    if (pimage->fProfile)
        pimage->grfDebugType |= 2;
    if (fTest)
        PostNote(NULL, 0x178c, pimage->ImgOptHdr.FileAlignment, pimage->ImgOptHdr.SectionAlignment);
    if (pimage->debugInfo == 0)
        pimage->grfDebugType = 0;
    CheckSwitchesForIncrementalLink(pimage);
    if (!pimage->fRe && (pimage->grfDebugType & 1) == 0 && ((pimage->grfDebugType >> 1) & 1) == 0)
        fPdb = false;

    szSub = SzSubsystemOption(pimage->ImgOptHdr.Subsystem);
    if (szSub != NULL)
        szSub++;
    if (pimage->fWceEmulation && szSub != NULL && pimage->ImgOptHdr.Subsystem != 2) {
        pimage->fWceEmulation = false;
        WARN2(0xfeb, L"WINDOWSCE:EMULATION", szSub);
    }
    if (pimage->fFixed) {
        if ((pimage->ImgOptHdr.DllCharacteristics & 0x40) != 0)
            Fatal(NULL, 0x50f, L"FIXED", L"DYNAMICBASE", L"FIXED");
        if (pimage->fProfile) {
            pimage->fFixed = false;
            WARN2(0xfeb, L"FIXED", L"PROFILE");
        }
        if (pimage->clrImageType > 1 && pimage->fClrOptions) {
            pimage->fFixed = false;
            WARN2(0x1095, L"FIXED", pimage->FSafeMSIL() ? L"safe" : L"pure");
        }
    }
    if ((pimage->grfSwitch & 0x4000) != 0 && pimage->fOptWin98 && (pimage->grfSwitch & 1) != 0) {
        pimage->fOptWin98 = false;
        WARN2(0xfeb, L"OPT:WIN98", L"ALIGN");
    }
    if ((pimage->grfSwitch & 0x4000) != 0 && pimage->fOptWin98 && (pimage->grfSwitch & 0x10) != 0) {
        pimage->fOptWin98 = false;
        WARN2(0xfeb, L"OPT:WIN98", L"FILEALIGN");
    }
    if (g_fPrintLBRStat && fINCR) {
        g_fPrintLBRStat = false;
        g_rgLBRSizes.setSize(0);
        WARN2(0xfeb, L"LBR", L"INCREMENTAL");
    }
    if (pimage->fOptLbr && fINCR) {
        pimage->fOptLbr = false;
        WARN2(0xfeb, L"OPT:LBR", L"INCREMENTAL");
    }
    if ((pimage->grfSwitch & 1) != 0 && !pimage->fDriver && pimage->ImgOptHdr.Subsystem != 9)
        WARN0(0x100c);
    if (pimage->ImgOptHdr.Subsystem == 0xe && !pimage->fDriver) {
        if (pimage->fBaseSpecified) {
            WARN2(0xfeb, L"BASE", L"SUBSYSTEM:XBOX");
            pimage->fBaseSpecified = false;
        }
        if (pimage->fFixed) {
            pimage->fFixed = false;
            WARN2(0xfeb, L"FIXED", L"SUBSYSTEM:XBOX");
        }
    }
    if (pimage->ImgOptHdr.Subsystem == 0xd) {
        if ((pimage->grfSwitch & 1) != 0) {
            WARN2(0xfeb, L"ALIGN", L"SUBSYSTEM:EFI_ROM");
            pimage->grfSwitch &= ~1u;
        }
        if (pimage->fBaseSpecified) {
            WARN2(0xfeb, L"BASE", L"SUBSYSTEM:EFI_ROM");
            pimage->fBaseSpecified = false;
        }
    }
    if ((pimage->ImgOptHdr.DllCharacteristics & 0x2000) != 0) {        // /DRIVER:WDM
        if (pimage->ImgOptHdr.Subsystem == 0)
            pimage->ImgOptHdr.Subsystem = 1;
        else if (pimage->ImgOptHdr.Subsystem != 1)
            Fatal(NULL, 0x4c4, L"/DRIVER:WDM", L"/SUBSYSTEM:NATIVE");
    }
    if (pimage->szOrder != NULL) {
        szWhat = NULL;
        if (g_fPGO)
            szWhat = g_fPGU ? L"LTCG:PGUPDATE" : L"LTCG:PGOPTIMIZE";
        else if ((pimage->grfSwitch & 0x200000) != 0)
            szWhat = L"LTCG:PGINSTRUMENT";
        if (szWhat != NULL) {
            WARN2(0xfeb, szWhat, L"ORDER");
            pimage->szOrder = NULL;
        }
    }
    if (g_szPGD != NULL && !g_fPGO && (pimage->grfSwitch & 0x200000) == 0)
        Fatal(NULL, 0x4c4, L"/PGD", L"/LTCG:[PGINSTRUMENT|PGOPTIMIZE]");
    if (g_szPGD == NULL && (g_fPGO || (pimage->grfSwitch & 0x200000) != 0) && pimage->fOutSpecified) {
        _wsplitpath_s(OutFilename, NULL, 0, NULL, 0, rgwchFName, 0x104, NULL, 0);
        wcscat(rgwchFName, L".pgd");
        g_szPGD = SzDup(rgwchFName);
    }
    if (!pimage->fIgnoreIdl) {
        if (g_IDLStuff.szTlbOut == NULL) {
            if (g_IDLStuff.szIdlOut == NULL) {
                g_IDLStuff.szIdlOut = L"vc80.idl";
                g_IDLStuff.szTlbOut = L"vc80.tlb";
            } else {
                g_IDLStuff.szTlbOut = (const wchar_t*)PvAlloc(0x208);
                _wsplitpath_s(g_IDLStuff.szIdlOut, rgwchDrv, 3, rgwchDir, 0x100, rgwchFName, 0x100, NULL, 0);
                _wmakepath_s((wchar_t*)g_IDLStuff.szTlbOut, 0x104, rgwchDrv, rgwchDir, rgwchFName, L".tlb");
            }
        } else if (g_IDLStuff.szIdlOut == NULL) {
            g_IDLStuff.szIdlOut = (const wchar_t*)PvAlloc(0x208);
            _wsplitpath_s(g_IDLStuff.szTlbOut, rgwchDrv, 3, rgwchDir, 0x100, rgwchFName, 0x100, NULL, 0);
            _wmakepath_s((wchar_t*)g_IDLStuff.szIdlOut, 0x104, rgwchDrv, rgwchDir, rgwchFName, L".idl");
        }
    } else {
        if (g_IDLStuff.szTlbOut != NULL) {
            WARN2(0xfeb, L"TLBOUT", L"IGNOREIDL");
            g_IDLStuff.szTlbOut = NULL;
        }
        if (g_IDLStuff.szIdlOut != NULL) {
            WARN2(0xfeb, L"IDLOUT", L"IGNOREIDL");
            g_IDLStuff.szIdlOut = NULL;
        }
    }
    if (g_IDLStuff.szMidlCompiler == NULL)
        g_IDLStuff.szMidlCompiler = L"c1xx.dll";

    if (!pimage->fAssembly) {
        if (g_nlAssemblyLinkResources.pargHead != NULL) {
            WARN2(0xfeb, L"NOASSEMBLY", L"ASSEMBLYLINKRESOURCE");
            pimage->fAssembly = true;
        }
        if (!pimage->fAssembly) {
            if (g_nlAssemblyModules.pargHead != NULL) {
                WARN2(0xfeb, L"NOASSEMBLY", L"ASSEMBLYMODULE");
                pimage->fAssembly = true;
            }
            if (!pimage->fAssembly) {
                if (g_nlAssemblyResources.pargHead != NULL) {
                    WARN2(0xfeb, L"NOASSEMBLY", L"ASSEMBLYRESOURCE");
                    pimage->fAssembly = true;
                }
                if (!pimage->fAssembly) {
                    if (pimage->szKeyFile != NULL) {
                        WARN2(0xfeb, L"NOASSEMBLY", L"KEYFILE");
                        pimage->fAssembly = true;
                    }
                    if (!pimage->fAssembly) {
                        if (pimage->szKeyContainer != NULL) {
                            WARN2(0xfeb, L"NOASSEMBLY", L"KEYCONTAINER");
                            pimage->fAssembly = true;
                        }
                        if (!pimage->fAssembly && ((pimage->ImgFileHdr.Characteristics >> 13) & 1) == 0)
                            Fatal(NULL, 0x4c4, L"/NOASSEMBLY", L"/DLL");
                    }
                }
            }
        }
    }
    if ((pimage->grfSwitch & 0x800000) != 0 && pimage->szKeyFile == NULL && pimage->szKeyContainer == NULL)
        Fatal(NULL, 0x4c4, L"/DELAYSIGN", L"/KEYFILE' or '/KEYCONTAINER");
    if (pimage->debugInfo != 3 && (pimage->fDebugCTypes || pimage->fDebugTypeMismatch)) {
        szWhat = L"";
        if (pimage->debugInfo == 0)
            szWhat = L"DEBUG:NONE";
        else if (pimage->debugInfo == 1)
            szWhat = L"DEBUG:MINIMAL";
        else if (pimage->debugInfo == 2)
            szWhat = L"DEBUG:PARTIAL";
        if (pimage->fDebugCTypes)
            WARN2(0xfeb, szWhat, L"DEBUG:CTYPES");
        if (pimage->fDebugTypeMismatch)
            WARN2(0xfeb, szWhat, L"DEBUG:TYPEMISMATCHWARNINGS");
        pimage->debugInfo = 3;
    }
    if (pimage->fOptIcf)
        pimage->f153 = true;
    PrintLogo();
    savArgc = argc;
    savArgv = (wchar_t**)argv;

    if (!fINCR) {
        goto LNewToc;
    } else {
        ReadIncrDbFile(&pimage);
        if (pimage->fRe && (!fINCR || !fIncrDbFile))
            Fatal(NULL, 0x4c3);
        if (!fINCR)
            goto LNewToc;
        DetermineTimeStamps();
        if (!fINCR || !fIncrDbFile) {
LNewToc:
            TOCMgr* ptocmgr = (TOCMgr*)Malloc(0x18);
            if (ptocmgr != NULL)
                memset(ptocmgr, 0, 0x18);
            pimage->ptocmgr = ptocmgr;
            ptocmgr->FInit();
        }
    }
    if ((pimage->grfSwitch & 0x2000) == 0) {
        if (!pimage->fProfile)
            pimage->fOptRef = (!fINCR && pimage->debugInfo == 0);
        else
            pimage->fOptRef = true;
    }
    if ((pimage->grfSwitch & 0x1000) == 0) {
        if (!pimage->fProfile)
            pimage->fOptIcf = pimage->fOptRef;
        else
            pimage->fOptIcf = false;
    }
    if (pimage->fOptIcf)
        g_rgpicfgrp.setSize(0);
    if (fINCR && !fIncrDbFile && pimage->fNotFullBuild && fTest)
        PostNote(NULL, 0x1785);

    fDriver = pimage->fDriver;
    fPgi = (pimage->grfSwitch & 0x200000) != 0;
    if (!fIncrDbFile) {
        fMap = pimage->fMap;
        pimage->BuildImage();
        baseLo = (unsigned long)pimage->ImgOptHdr.ImageBase;
        baseHi = (unsigned long)(pimage->ImgOptHdr.ImageBase >> 32);
        fLaa = (pimage->ImgFileHdr.Characteristics >> 5) & 1;
        f64 = pimage->f3c1;
        if (!fINCR) {
            cbImage = pimage->ImgOptHdr.SizeOfImage;
        } else {
            pimage->SaveIncrCmdLine();
            if (fMap) {
                EmitMap(pimage, szInfoFilename);
                fMap = false;
            }
            SaveImage(pimage, &cbImage);
        }
    } else {
        baseLo = (unsigned long)pimage->ImgOptHdr.ImageBase;
        baseHi = (unsigned long)(pimage->ImgOptHdr.ImageBase >> 32);
        fMap = false;
        fLaa = (pimage->ImgFileHdr.Characteristics >> 5) & 1;
        f64 = pimage->f3c1;
        if (IncrBuildImage(&pimage, &cbImage) == -1) {
            szPhase = szPhaseSave;
            return SpawnFullBuild(true, NULL);
        }
    }

    if (cbImage > 0x80000000)
        Fatal(NULL, 0x4e0, cbImage, 0);
    if (VerifyImageSize < cbImage && !fPgi)
        Warning((const wchar_t*)0xfad, cbImage, VerifyImageSize);

    // the image must fit below the top of the address space the load-time flags allow
    if (!fLaa && !fDriver)
        qLimit = 0x80000000ui64;
    else if (f64)
        qLimit = ~0ui64;
    else
        qLimit = fDriver ? 0xffffffffui64 : 0xc0000000ui64;
    if (f64) {
        unsigned __int64 qBase = ((unsigned __int64)baseHi << 32) | baseLo;
        if (qBase > qLimit - cbImage)
            Fatal(NULL, 0x4e1, baseLo, baseHi, cbImage);
    } else {
        if (baseLo > (unsigned long)(qLimit - cbImage))
            Fatal(NULL, 0x4e1, baseLo, 0, cbImage);
    }

    if (fMap)
        EmitMap(pimage, szInfoFilename);
    if (g_fPrintLBRStat)
        PrintLongBranchRegionsStat();
    FreeLongBranchRegions();
    if (!fINCR) {
        for (LIBS* plib = pimage->plibHead; plib != NULL; plib = plib->plibNext) {
            for (MOD* pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext) {
                if ((pmod->flags & 0x800) == 0 && (pmod->flags & 0x40) == 0) {
                    pmod->punk->Release();
                    pmod->punk = NULL;
                }
            }
        }
        if (g_pmodCIL != NULL) {
            g_pmodCIL->punk->Release();
            g_pmodCIL = NULL;
        }
        FreeImage(&pimage, false);
    }
    OnExitCleanup();
    rc = InfoClose();
    szPhase = szPhaseSave;
    return rc;
}

// @ 0x471700  regs: eax=sz edi=pmod (stack: pnl, pust)
void __stdcall BuildArgList(MOD* pmod, NAME_LIST* pnl, unsigned short* sz, UniqUTF16StringTable* pust)
{
    const wchar_t* szArg;
    bool fNew;

    szArg = SzGetArgument(sz, NULL);
    while (szArg != NULL) {
        if (*szArg != L'/' && *szArg != L'-')
            pmod->Fatal(0x4fc, szArg);
        if (szArg[1] == L'?')
            szArg++;
        szArg = pust->SzAdd(szArg + 1, &fNew);
        if (fINCR && !fIncrDbFile && (pmod->plib->flags & 0x10) != 0) {
            // remember the module's directives for the incremental database
            SZ_LIST_NODE* pnode = (SZ_LIST_NODE*)Malloc(8);
            pnode->sz = szArg;
            pnode->pnext = NULL;
            if (pmod->pargsHead == NULL)
                pmod->pargsHead = pnode;
            else
                pmod->pargsTail->pnext = pnode;
            pmod->cargs++;
            pmod->pargsTail = pnode;
        }
        ARGUMENT_LIST* pargNew = (ARGUMENT_LIST*)PvAllocZInl(0x28);
        pargNew->pmod = pmod;
        pargNew->sz = (wchar_t*)szArg;
        pargNew->szOrig = (wchar_t*)szArg;
        if (pnl->pargHead == NULL)
            pnl->pargHead = pargNew;
        else
            pnl->pargTail->pargNext = pargNew;
        pnl->carg++;
        bool fFirst = (pargFirst == NULL);
        pnl->pargTail = pargNew;
        if (fFirst && pnl != &SwitchArguments)
            pargFirst = pargNew;
        szArg = SzGetArgument(NULL, NULL);
    }
}

// @ 0x471850  regs: eax=pmod esi=pimage (stack: sz)
void __stdcall ApplyDirectives(IMAGE* pimage, MOD* pmod, unsigned short* sz)
{
    SwitchArguments.pargTail = NULL;
    SwitchArguments.pargHead = NULL;
    SwitchArguments.carg = 0;
    BuildArgList(pmod, &SwitchArguments, sz, pimage->pustArgs);
    ProcessLinkerSwitches(pimage, pmod, true);
    if (fINCR && fIncrSwitchUsed && !fIncrSwitchValue) {
        pmod->Warning(0x106a, L"INCREMENTAL:NO");
        FileCloseAll();
        ExitProcess(SpawnFullBuild(false, NULL));
    }
}

// @ 0x4718e0  regs: eax=this (three ICF'd aliases: char*, MOD*, const wchar_t*)
template <> int Array<char*>::append(char* const& t)
{
    if (!setSize(csz + 1))
        return 0;
    rg[csz - 1] = t;
    return 1;
}
// @ 0x4718e0
template <> int Array<MOD*>::append(MOD* const& t)
{
    if (!setSize(csz + 1))
        return 0;
    rg[csz - 1] = t;
    return 1;
}
// @ 0x4718e0
template <> int Array<const wchar_t*>::append(const wchar_t* const& t)
{
    if (!setSize(csz + 1))
        return 0;
    rg[csz - 1] = t;
    return 1;
}

// @ 0x471920  regs: eax=this
bool MOD::FILImage() const
{
    return type == 4 && fIL;
}

// @ 0x4a04d0 ??__EticCounter@@YAXXZ
// @ 0x4a0ad0 ??__FticCounter@@YAXXZ
CTickCount ticCounter;                  // 0x4b2db4: dynamic initializer 0x4a04d0, atexit destructor 0x4a0ad0
