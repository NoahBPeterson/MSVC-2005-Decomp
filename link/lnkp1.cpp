// link.exe lnkp1.obj: pass 1 of the linker (IMAGE::Pass1): entry-point and subsystem inference (main/WinMain/CRT
// startup lookup), machine-dependent init, command-line object/library/resource argument processing, the default
// output name, the .def file (export) handling, weak externals, MIDL invocation and the subsystem version defaults.
// 28 functions at 0x471940..0x474a9f (+ two EH funclets, static, 0x49e910 and 0x4a0040). Status: lnkp1.md.
#include "link.h"
#include <process.h>
#include <wchar.h>
#include <stddef.h>

#define LTCG_ROOTS template<int> friend struct c2root_access

/* local declarations: to merge into the shared headers */

enum TOOL_TYPE { TOOL_0, TOOL_1, TOOL_2, TOOL_3, TOOL_LIB = 4, TOOL_LINK = 5 };    // Tool == 4: LIB, 5: LINK

struct EXTERNAL; struct MOD; struct LIB; struct LIBS; struct ST; struct SEC; struct GRP; struct CON; struct EXPINFO;
struct IObjFile2; struct ARGUMENT_LIST; struct NAME_LIST;
class IMAGE;

// ---- containers (layouts as shared.cpp/cor.cpp: Array {rg, c, cAlloc}; Map = keys, values, two bit sets, count) ----
template<class T> class Array {
public:
    T* rg;                      // 0x00
    unsigned int c;             // 0x04 elements in use
    unsigned int cAlloc;        // 0x08
    int setSize(unsigned int cNew);
    int append(const T& t);
};
struct ISet : Array<unsigned long> { };
template<class T, int A, int B> class LHashClass2 { };
struct WEAK_DEFAULT {           // 8 bytes: the weak external's default definition
    EXTERNAL* pext;             // 0x00 the external to use when the weak one is undefined
    MOD* pmod;                  // 0x04
};
template<class K, class V, class H> class Map {
public:
    Array<K> rgKey;             // 0x00
    Array<V> rgVal;             // 0x0c
    ISet isetUsed;              // 0x18
    ISet isetDeleted;           // 0x24
    unsigned int cItems;        // 0x30
};
template<class K, class V, class H> class EnumMap {
public:
    EnumMap(Map<K, V, H>& m) : pmap(&m), iCur(-1) { }
    virtual int next();
    Map<K, V, H>* pmap;         // 0x04
    int iCur;                   // 0x08
};
typedef Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > WeakMap;
extern WeakMap g_mpPextWeak;                                                    // 0x4b2c40

template<unsigned int N> class SafeStackAllocator {     // an allocator with N bytes inline, then the heap (cor.obj)
public:
    SafeStackAllocator() : ibUsed(0), pheapList(NULL) { }
    ~SafeStackAllocator();
    virtual void* AllocBytes(unsigned int cb);
    unsigned int ibUsed;
    void* pheapList;
    char rgb[N];
};

// ---- records (only the fields lnkp1.obj touches) ----
struct ARGUMENT_LIST {          // one command-line file / switch argument
    ARGUMENT_LIST* pargNext0;   // 0x00
    const wchar_t* szOrig;      // 0x04 [C 0x472240] the name as given
    const wchar_t* szNew;       // 0x08 [C 0x472240] the full path / converted name
    ARGUMENT_LIST* pargNext;    // 0x0c [C 0x474280] next in the NAME_LIST
    unsigned long f10, f14;
    unsigned long ftLo;         // 0x18 [C 0x472490] last-write time
    unsigned long ftHi;         // 0x1c
    unsigned short flags;       // 0x20 [C 0x4728c0] 0x40: no longer pending, 0x400: resource, 0x800: primary resource
    unsigned short f22;
};
struct NAME_LIST {              // list head the argument parser keeps per option (12 bytes)
    ARGUMENT_LIST* pargFirst;   // 0x00
    ARGUMENT_LIST* pargLast;    // 0x04
    unsigned int c;             // 0x08
};

struct EXTERNAL {               // one external symbol
    unsigned int flags;         // 0x00 [C 0x473300] bit0 defined, 0x40c0 weak/lazy kinds, 0x1000000, 0xc0800000 copied
    unsigned int ibName;        // 0x04
    unsigned int value;         // 0x08 [C 0x4733e0]
    unsigned int dw0c;          // 0x0c
    CON* pcon;                  // 0x10 [C 0x4733e0]
    unsigned int dw14;          // 0x14
    unsigned short w18;         // 0x18
    unsigned char bFlags;       // 0x1a [C 0x4733e0] bit0 copied from the default
    unsigned char b1b;
    unsigned int dw1c;          // 0x1c [C 0x4733e0]
    EXTERNAL* pextNext;         // 0x20 [C 0x4733e0] chain through the module's linker-defined externals (incremental)
};
struct SEC { char _p[0x14]; unsigned long rva; char _p2[0x2c - 0x18]; unsigned long flags2c, flags30; };  // 0x14 rva, 0x2c/0x30 flags
struct GRP { char _p0[8]; SEC* psec; char _p1[0x10 - 0x0c]; CON* pconFirst; };                          // 0x08 psec, 0x10 first con
struct CON { char _p0[0x10]; MOD* pmod; GRP* pgrp; };                                                   // 0x10 pmod, 0x14 pgrp

struct IObjFile2 {              // the object file seen as a whole (cobjfile): slots 4/5 close or release the symbol table
    virtual long __stdcall vf0() = 0;
    virtual long __stdcall vf1() = 0;
    virtual long __stdcall vf2() = 0;
    virtual long __stdcall vf3() = 0;
    virtual long __stdcall vf4(int) = 0;        // 0x10
    virtual long __stdcall vf5(int) = 0;        // 0x14
};

struct MOD {                    // one module (object file) of the link
    char _p00[8];
    const wchar_t* szName;      // 0x08 [C 0x472240]
    char _p0c[0x4c - 0x0c];
    unsigned long imod;         // 0x4c [C 0x474280] module number
    unsigned long dw50, dw54;   // 0x50 0x54
    unsigned long ftLo, ftHi;   // 0x58 0x5c [C 0x472240]
    unsigned long dw60;         // 0x60
    char _p64[0x74 - 0x64];
    unsigned long dw74;         // 0x74
    char _p78[0xa0 - 0x78];
    MOD* pmodNext;              // 0xa0 [C 0x472240]
    unsigned short* pw4;        // 0xa4 [C 0x474280] (incremental) 12-byte record
    char _pa8[0xac - 0xa4 - 4];
    unsigned short flags;       // 0xac [C 0x472490]
    char _pae[0xb0 - 0xae];
    bool fb0;                   // 0xb0 [C 0x4728c0]
    char _pb1[0xb8 - 0xb1];
    IObjFile2* pobj;            // 0xb8 [C 0x472240] the symbol table object
    char _pbc[0xc0 - 0xbc];
    bool fSymtabRO;             // 0xc0 [C 0x472240] chooses the slot
public:
    __declspec(noreturn) void __cdecl Fatal(unsigned int msg, ...) const;               // 0x47f230
    void __cdecl PostNote(unsigned int msg, ...) const;                                 // 0x47f2c0
    void __cdecl Warning(unsigned int msg, ...) const;                                  // 0x47f3d0
    void GetCOFFObj(IMAGE* pimage);                                                     // 0x47fc10
    void Init(IMAGE* pimage, unsigned long ul, IObjFile2* pobj, bool f, unsigned long ul2);   // 0x47fe20
};
struct LIB {                    // one library (or the command-line object pseudo-library)
    const wchar_t* szName;      // 0x00 [C 0x472a40]
    char _p04[0x1c - 0x04];
    void* pv1c;                 // 0x1c [C 0x474560] freed after pass 1
    void* pv20;                 // 0x20
    void* pv24;                 // 0x24
    void* pv28;                 // 0x28 [C 0x472a40] nonzero: already opened
    void* pv2c;                 // 0x2c
    unsigned long flags;        // 0x30 [C 0x4724de] 4: not searched, 8, 0x10
    char _p34[0x38 - 0x34];
    unsigned long ftLo, ftHi;   // 0x38 0x3c [C 0x4724de]
    MOD* pmodFirst;             // 0x40 [C 0x472240]
    LIB* plibNext;              // 0x44 [C 0x472a40]
    void ReadSpecialLinkerInterfaceMembers(int fd);                                     // 0x48c000
    void Search(IMAGE* pimage, bool* pf1, bool* pf2, bool f3, bool f4);                 // 0x48cb90
};
struct DEFLIB {                 // a /DEFAULTLIB: entry
    DEFLIB* pdeflibNext;        // 0x00
    const wchar_t* szName;      // 0x04
    unsigned long flags;        // 0x08 [C 0x4732a0] 4, 8, 0x40
    MOD* pmod;                  // 0x0c
};
struct LIBS {                   // the image's library list (at IMAGE+0x23c)
    LIB* plibFirst;             // 0x00 [C 0x472a40]
    LIB* plibLast;              // 0x04
    bool f08;                   // 0x08 [C 0x4732a0]
    char _p09[3];
    DEFLIB* pdeflibFirst;       // 0x0c [C 0x4732a0]
};
struct ST {                     // the external symbol table
    char _p[0x0c];
    HT* pht;                    // 0x0c [C 0x471940] its hash table
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ul);            // 0x495230
};
struct EntryRecord {            // one candidate entry-point name (LookForEntry)
    const wchar_t* szDisplay;   // 0x00 shown in diagnostics
    const char* szName;         // 0x04 the symbol to look up (0: skip)
    const char* szAlt;          // 0x08 the startup function that goes with it
};
struct IDLStuff {               // the /MIDL arguments and the generated .tlb (cor.obj fills it)
    wchar_t* szTlb;             // 0x00 the type library name
    wchar_t* szIdl;             // 0x04 the .idl file
    wchar_t** rgszArgs;         // 0x08 extra MIDL arguments
    unsigned int cArgs;         // 0x0c
    char _p10[0x14 - 0x10];
    wchar_t* szDll;             // 0x14
    ARGUMENT_LIST arg;          // 0x18 the .tlb as a resource argument
    char _p3c[0x5a - 0x3c];
    bool fMidlRan;              // 0x5a
};

// Only the fields this module reads; offsets are the original's (checked below).
class IMAGE {
public:
    char _p0[0x40];
    unsigned short wMachine;            // 0x40 [C 0x471a00]
    char _p42[0x52 - 0x42];
    unsigned short wCharacteristics;    // 0x52 [C 0x4725b0] bit 13: DLL
    char _p54[0x74 - 0x54];
    unsigned long cbSectionAlign;       // 0x74 [C 0x471e70] (optional header SectionAlignment)
    char _p78[0x84 - 0x78];
    unsigned short wMajorSubsys;        // 0x84 [C 0x473970] MajorSubsystemVersion
    unsigned short wMinorSubsys;        // 0x86
    char _p88[0x98 - 0x88];
    unsigned short wSubsystem;          // 0x98 [C 0x473520]
    unsigned short wDllChars;           // 0x9a [C 0x473970] DllCharacteristics (0x2000: WDM driver)
    char _p9c[0x150 - 0x9c];
    bool fDriver;                       // 0x150 [C 0x4725b0] .sys instead of .exe
    char _p151[0x155 - 0x151];
    bool fPublics;                      // 0x155 [C 0x472240] building from a PDB's publics
    char _p156[0x15c - 0x156];
    bool fNoEntry;                      // 0x15c [C 0x473520]
    char _p15d[0x161 - 0x15d];
    bool fTce1, fTce2;                  // 0x161 0x162 [C 0x472cb0]
    char _p163[0x165 - 0x163];
    bool fOpenOutEarly;                 // 0x165 [C 0x474560]
    char _p166[0x168 - 0x166];
    bool fSafeSEH;                      // 0x168 [C 0x471e70]
    char _p169[0x16d - 0x169];
    bool fNotNetModule;                 // 0x16d [C 0x4725b0]
    char _p16e[0x174 - 0x16e];
    int clrType;                        // 0x174 [C 0x471a00] CLRIMAGE_TYPE: 1 native, 2 pure, 3 safe
    char _p178[0x180 - 0x178];
    int pad180;                         // 0x180 [C 0x471e70] /FUNCTIONPADMIN size
    char _p184[0x19c - 0x184];
    unsigned long flags19c;             // 0x19c [C 0x4729e0] bit 0: verbose, bit 3: safe SEH
    char _p1a0[0x1b8 - 0x1a0];
    wchar_t* szDllName;                 // 0x1b8 [C 0x472cb0]
    char _p1bc[0x1bd - 0x1bc];
    bool f1bd;                          // 0x1bd [C 0x472cb0]
    char _p1be[0x200 - 0x1be];
    unsigned long flags200;             // 0x200 [C 0x471e70]
    char* szEntry;                      // 0x204 [C 0x471d80] the /ENTRY: name
    char _p208[0x23c - 0x208];
    LIBS libs;                          // 0x23c [C 0x4729e0]
    LIB* plibCmdLine;                   // 0x24c [C 0x474560] the command-line objects' pseudo-library
    ST* pst;                            // 0x250 [C 0x471940] external symbol table
    char _p254[0x2f0 - 0x254];
    char rgbExpInfo[0x10];              // 0x2f0 [C 0x472cb0] EXPINFO (SaveExportInfo)
    wchar_t* szImplib;                   // 0x300 [C 0x472cb0]
    char _p304[0x308 - 0x304];
    unsigned long ftImplibLo, ftImplibHi;   // 0x308 0x30c
    MOD* pmodExp;                       // 0x310 [C 0x472cb0]
    char _p314[0x36c - 0x314];
    int cmod;                           // 0x36c [C 0x474280]
    char _p370[0x3c1 - 0x370];
    bool fClrKnown;                     // 0x3c1 [C 0x473970]
    char _p3c2;
    bool fb3c3;                         // 0x3c3 [C 0x471e70]
    bool fClrInit;                      // 0x3c4 [C 0x473520] set once the CLR kind is known
    bool fMixedMsil;                    // 0x3c5

    // pass 1 (lnkp1.obj)
    void Pass1Arg(ARGUMENT_LIST* parg, LIB* plib, bool f);                              // 0x4728c0
    void ResolveExternalsInLibs(bool f1, bool f2);                                      // 0x4729e0
    void Pass1();                                                                       // 0x474560
    // other modules
    LIB* PlibNew(const wchar_t* sz, unsigned long ul);                                  // 0x427130
    LIB* PlibInstantiateDefaultLib();                                                   // 0x435580
    void SetMachine(const wchar_t* sz, unsigned short w, bool f);                       // 0x48be50
private:
    MOD* PmodCreate(const wchar_t* sz1, const wchar_t* sz2, unsigned long ul, LIB* plib, unsigned long ul2);  // 0x426f40
    void DefineImageBaseSymbol();                                                       // 0x467bd0
    bool FInferEntryPoint();                                                            // 0x473520
    bool FInferSubsystemAndEntry();                                                     // 0x473790
    void SetDefaultSubsystemVersion();                                                  // 0x473970
    void CheckSubsystemVersion();                                                       // 0x473af0
    friend MOD* __stdcall PmodProcessObjectFile(ARGUMENT_LIST* parg, IMAGE* pimage, LIB* plib);
    friend void __stdcall ProcessResFiles(IMAGE* pimage, LIB* plib, bool f);
    LTCG_ROOTS;
};
C_ASSERT(offsetof(IMAGE, wCharacteristics) == 0x52);
C_ASSERT(offsetof(IMAGE, cbSectionAlign) == 0x74);
C_ASSERT(offsetof(IMAGE, wSubsystem) == 0x98);
C_ASSERT(offsetof(IMAGE, fDriver) == 0x150);
C_ASSERT(offsetof(IMAGE, clrType) == 0x174);
C_ASSERT(offsetof(IMAGE, flags200) == 0x200);
C_ASSERT(offsetof(IMAGE, libs) == 0x23c);
C_ASSERT(offsetof(IMAGE, pst) == 0x250);
C_ASSERT(offsetof(IMAGE, pmodExp) == 0x310);
C_ASSERT(offsetof(IMAGE, fMixedMsil) == 0x3c5);

// globals (VA: the PDB's type; owners elsewhere unless noted)
extern const wchar_t* szPhase;                          // 0x4a530c
extern int fdExeFile;                                   // 0x4a5310
extern unsigned long g_cbExeMapView;                    // 0x4a53c4
extern wchar_t* szReproDir;                             // 0x4a5a1c
extern char* EntryPointName;                            // 0x4a5a24
extern const wchar_t* ImplibFilename;                   // 0x4a5a28
extern LIB* plibCmdLineObjs;                            // 0x4a5a3c
extern bool fDidMachineDependentInit;                   // 0x4a5a51
extern bool fImageMappedAsFile;                         // 0x4a5a6d
extern wchar_t szCombinedFilenames[0x208];              // 0x4a5a78
extern TOOL_TYPE Tool;                                  // 0x4a5e94
extern EXTERNAL* pextComEntry;                          // 0x4a5e98
extern EXTERNAL* pextEntry;                             // 0x4a5ea0
extern GRP* pgrpExport;                                 // 0x4a5eac
extern SEC* psecCommon;                                 // 0x4a5ef4
extern bool g_fInternalPGI;                             // 0x4a5f12
extern bool g_fPGU;                                     // 0x4a5f13
extern wchar_t* g_szPGD;                                // 0x4a6148
extern bool g_fPGO;                                     // 0x4a614c
extern NAME_LIST FilenameArguments;                     // 0x4a61a4
extern const wchar_t* g_szFileEdata;                    // 0x4a61c8
extern NAME_LIST ExportSwitches;                        // 0x4a61cc
extern bool g_fSawCORMeta;                              // 0x4a620b
extern bool fOpenedOutFilename;                         // 0x4a620e
extern bool g_fVerbose;                                 // 0x4a620f
extern const wchar_t* DefFilename;                      // 0x4a6220
extern const wchar_t* OutFilename;                      // 0x4a6228
extern int FileWriteHandle;                             // 0x4a6238
extern NAME_LIST ExportDirectives;                      // 0x4b28b0
extern _IMAGE_SECTION_HEADER* GlobalImgSecHdr;          // 0x4b2b28
extern bool fDidInitRgci;                               // 0x4b2b2c
extern unsigned long cGlobalRgciCon;                    // 0x4b2b30
extern bool g_fForcePGORepro;                           // 0x4b2b4d
extern Array<ARGUMENT_LIST*> g_rgResFiles;              // 0x4b2c74
extern IDLStuff g_IDLStuff;                             // 0x4b2c80
extern IMAGE* g_pimageEarly;                            // 0x4b2ae0

// functions of other modules (the PDB's mangled signature in the comment)
void __cdecl Message(unsigned int msg, ...);                                            // 0x44da20
struct EXPINFO;
EXTERNAL* __stdcall LookForEntry(IMAGE* pimage, const EntryRecord* rger, int c, bool* pfAmbiguous, const char** psz, const wchar_t** pszDisplay);
EXTERNAL* __stdcall LookForMain(IMAGE* pimage, bool* pfAmbiguous, const char** psz, const wchar_t** pszDisplay);
EXTERNAL* __stdcall LookForWinMain(IMAGE* pimage, bool* pfAmbiguous, const char** psz, const wchar_t** pszDisplay);
EXTERNAL* __stdcall PextEntryPoint(IMAGE* pimage);
bool __stdcall FSetEntryPoint(IMAGE* pimage);
void __stdcall DoMachineDependentInit(IMAGE* pimage);
void __stdcall ProcessLib(int fd, LIB* plib);
MOD* __stdcall PmodProcessObjectFile(ARGUMENT_LIST* parg, IMAGE* pimage, LIB* plib);
bool __stdcall FResFile(int fd);
MOD* __stdcall PmodPreprocessFile(ARGUMENT_LIST* parg, LIB* plib, IMAGE* pimage, bool* pf);
void __stdcall SetDefaultOutFilename(IMAGE* pimage, ARGUMENT_LIST* parg);
void __stdcall WarningIgnoredExports(const wchar_t* sz);
bool __stdcall FPass1DefFile(IMAGE* pimage, const wchar_t* sz);
void __stdcall WarningConflictingLibs(LIBS* plibs);
void __stdcall DefineWeakExternals(IMAGE* pimage);
void __stdcall AssignWeakExternals(IMAGE* pimage);
bool __stdcall FValidSubsystemVersion(unsigned short wMinor, _IMAGE_OPTIONAL_HEADER64& hdr, unsigned short wMachine,
                                      unsigned short wMajor, bool f);
void __stdcall InferComEntryPoint(IMAGE* pimage);
void __stdcall InvokeMIDL(bool f, unsigned short wMachine);
void __stdcall ProcessResFiles(IMAGE* pimage, LIB* plib, bool f);
// ... other modules
void __stdcall ArmLinkerInit(IMAGE* pimage, bool* pf);                                 // 0x413610
void __stdcall BufferedIOInit(void);                                                    // 0x413f30
int __stdcall FileOpen(const wchar_t* sz, int oflag, int pmode, unsigned long cb);      // 0x414230
int __stdcall FileClose(int fd, bool f);                                                // 0x4145d0
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                             // 0x4214b0
void __stdcall ConvertResFile(IMAGE* pimage, ARGUMENT_LIST* parg, const wchar_t** psz);  // 0x428680
unsigned short __stdcall EnsureCoffObject(IMAGE* pimage, ARGUMENT_LIST* parg, unsigned long* pul, IObjFile2** ppobj, MOD* pmod, bool* pf);   // 0x428e00
void __stdcall MSILCreateStub(IMAGE* pimage);                                           // 0x42f3c0
LIB* __stdcall FindLib(const wchar_t* sz, LIBS* plibs);                                 // 0x435130
void __stdcall CheckDisableDelayLoad(IMAGE* pimage);                                    // 0x437450
void __stdcall EbcLinkerInit(IMAGE* pimage, bool* pf);                                  // 0x4499e0
void __stdcall X86LinkerInit(IMAGE* pimage, bool* pf);                                  // 0x44f240
void __stdcall Ia64LinkerInit(IMAGE* pimage, bool* pf);                                 // 0x451bb0
void __stdcall SaveExportInfo(const wchar_t* sz, EXPINFO* pexp);                        // 0x45c850
void __stdcall CopyFileToReproDir(const wchar_t* sz1, const wchar_t* sz2, const wchar_t* sz3, const wchar_t* sz4, bool f);  // 0x46b870
int __stdcall DefLibMain(IMAGE* pimage);                                                // 0x4629c0 (CImplib::DefLibMain's free wrapper)
void __stdcall AppendPogoLinkInfo(const wchar_t* sz);                                   // 0x477ea0
void __stdcall ProcessPGDFile(IMAGE* pimage, bool f);                                   // 0x4771c0
void __stdcall FreePGDObjRec(void);                                                     // 0x4785e0
void __stdcall VerifyPogoFileTimes(IMAGE* pimage);                                      // 0x478650
IObjFile2* __stdcall PObjFileForFile(const wchar_t* sz1, const wchar_t* sz2, IMAGE* pimage, MOD* pmod, bool* pf, unsigned long ul1,
                                     unsigned long ul2, LIB* plib, const wchar_t* sz3, const char* sz4, bool f1,
                                     unsigned long* pul, bool f2, bool f3);             // 0x482590
void __stdcall MipsLinkerInit(IMAGE* pimage, bool* pf);                                 // 0x47e7f0
void __stdcall Sh4LinkerInit(IMAGE* pimage, bool* pf);                                  // 0x48a490
void __stdcall AddArgumentToList(MOD* pmod, NAME_LIST* pnl, const wchar_t* szOrig, const wchar_t* szNew);   // 0x48bad0
bool __stdcall IsArchiveFile(int fd);                                                   // 0x48bc20
const wchar_t* __stdcall SzMachine(unsigned long w);                                    // 0x48bd30
void __stdcall BuildPublicSymbolTable(IMAGE* pimage, bool* pf, MOD* pmod, unsigned short w);   // 0x490930
void __stdcall BuildExternalSymbolTable(IMAGE* pimage, bool* pf, MOD* pmod, unsigned short w);  // 0x490b00
void __stdcall CheckDupFilename(const wchar_t* sz, ARGUMENT_LIST* parg);                // 0x492fb0
const wchar_t* __stdcall SzSubsystemOption(unsigned short w);                           // 0x493010
unsigned long __stdcall CbDefPage(IMAGE* pimage);                                       // 0x4933a0
void __stdcall OnExitCleanup(void);                                                     // 0x493590
void __stdcall SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);                          // 0x495370
void __stdcall X64LinkerInit(IMAGE* pimage, bool* pf);                                  // 0x49b260
ELEMENT* PelementLookup_HT(const char* sz, HT* pht, bool fCreate, void* pv, bool* pfNew);   // link.h
long __stdcall FileSeek(int fd, long ib, int origin);                                   // (link.h: am.obj 0x4122d0)

// The static EntryRecord table of the managed (/clr:pure, /clr:safe) entry names at 0x40f11c.
static const EntryRecord s_rgerManaged[4] = {
    { L"main",  "?main@@$$HYMHXZ",  NULL },
    { L"wmain", "?wmain@@$$HYMHXZ", NULL },
    { L"main",  "?main@@$$HYMHP$01AP$AAVString@System@@@Z",   NULL },
    { L"main",  "?main@@$$HYMHP$01EAPE$AAVString@System@@@Z", NULL },
};

// frees a heap-allocated wide string at scope exit (the EH state in FInferEntryPoint)
struct WszFree {
    wchar_t* p;
    WszFree(wchar_t* q) : p(q) { }
    ~WszFree() { HeapFree(Heap::hheap, 0, p); }
};

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------------

// @ 0x00471940
// Looks the candidate names up in the external symbol table. Returns the first one defined; *pfAmbiguous is set
// when a second one is defined too. *psz gets the chosen record's startup name, *pszDisplay its display name.
EXTERNAL* __stdcall LookForEntry(IMAGE* pimage, const EntryRecord* rger, int c, bool* pfAmbiguous, const char** psz,
                                 const wchar_t** pszDisplay)
{
    int iBest = 0;
    EXTERNAL* pext = NULL;
    *pfAmbiguous = false;
    for (int i = 0; i < c; i++) {
        if (rger[i].szName == NULL)
            continue;
        bool fNew;
        ELEMENT* pelem = PelementLookup_HT(rger[i].szName, pimage->pst->pht, false, pimage->pst, &fNew);
        if (pelem != NULL && pelem->pv != NULL) {
            if (pext == NULL) {
                iBest = i;
                pext = (EXTERNAL*)pelem->pv;
            } else {
                *pfAmbiguous = true;
            }
        }
    }
    const char* szStart = rger[iBest].szAlt;
    if (szStart == NULL)
        szStart = rger[iBest].szName;
    *psz = szStart;
    if (pszDisplay != NULL)
        *pszDisplay = rger[iBest].szDisplay;
    return pext;
}

// @ 0x00471a00
// main / wmain (and the managed forms); LookForEntry over the table for this machine
EXTERNAL* __stdcall LookForMain(IMAGE* pimage, bool* pfAmbiguous, const char** psz, const wchar_t** pszDisplay)
{
    const char* szMain = NULL;              // the C name of main / wmain
    const char* szWmain = NULL;
    const char* szPureMain = NULL;          // managed (pure MSIL) entries
    const char* szPureWmain = NULL;
    const char* szManagedMain = NULL;
    const char* szManagedStrArray = NULL;
    const char* szManagedCRT = NULL;
    const char* szManagedWCRT = NULL;

    switch (pimage->wMachine) {
    case 0x14c:
        szPureMain = "?__CxxPureMSILEntry@@$$J0YMHHPAPAD0@Z";
        szPureWmain = "?__CxxPureMSILEntry@@$$J0YMHHPAPA_W0@Z";
        szManagedMain = "?main@@$$HYMHP$01AP$AAVString@System@@@Z";
        szManagedStrArray = "?mainCRTStartupStrArray@@$$FYMHP$01AP$AAVString@System@@@Z";
        szManagedCRT = "?mainCRTStartup@@$$FYMHP$01AP$AAVString@System@@@Z";
        szManagedWCRT = "?wmainCRTStartup@@$$FYMHP$01AP$AAVString@System@@@Z";
        // fall through
    case 0x1a6:
        szMain = "_main";
        szWmain = "_wmain";
        break;
    case 0x200:
    case 0x8664:
        szPureMain = "?__CxxPureMSILEntry@@$$J0YMHHPEAPEAD0@Z";
        szPureWmain = "?__CxxPureMSILEntry@@$$J0YMHHPEAPEA_W0@Z";
        szManagedMain = "?main@@$$HYMHP$01EAPE$AAVString@System@@@Z";
        szManagedStrArray = "?mainCRTStartupStrArray@@$$FYMHP$01EAPE$AAVString@System@@@Z";
        szManagedCRT = "?mainCRTStartup@@$$FYMHP$01EAPE$AAVString@System@@@Z";
        szManagedWCRT = "?wmainCRTStartup@@$$FYMHP$01EAPE$AAVString@System@@@Z";
        // fall through
    case 0x166: case 0x1c0: case 0x1c2: case 0x266: case 0x366: case 0x466: case 0xebc:
        szMain = "main";
        szWmain = "wmain";
        break;
    default:
        break;
    }

    EntryRecord rger[3];
    rger[0].szDisplay = L"main";
    rger[0].szName = szMain;
    rger[0].szAlt = "mainCRTStartup";
    rger[1].szDisplay = L"wmain";
    rger[1].szName = szWmain;
    rger[1].szAlt = "wmainCRTStartup";
    rger[2].szDisplay = L"main";
    rger[2].szName = szManagedMain;
    rger[2].szAlt = szManagedStrArray;
    int c = 3;
    if (g_fSawCORMeta) {
        if (pimage->clrType == 2) {
            rger[0].szAlt = szManagedCRT;
            rger[1].szAlt = szManagedWCRT;
            rger[0].szName = szPureMain;
            rger[1].szName = szPureWmain;
        }
    } else {
        c = 2;
    }
    return LookForEntry(pimage, rger, c, pfAmbiguous, psz, pszDisplay);
}

// @ 0x00471bf0 regs: ebx=pimage
// WinMain / wWinMain (and the managed forms)
EXTERNAL* __stdcall LookForWinMain(IMAGE* pimage, bool* pfAmbiguous, const char** psz, const wchar_t** pszDisplay)
{
    const char* szWinMain = NULL;
    const char* szWWinMain = NULL;
    const char* szPureWinMain = NULL;
    const char* szPureWWinMain = NULL;

    switch (pimage->wMachine) {
    case 0x14c:
        szWinMain = "_WinMain@16";
        szWWinMain = "_wWinMain@16";
        szPureWinMain = "?WinMain@@$$J0YMHPAUHINSTANCE__@@0PADH@Z";
        szPureWWinMain = "?wWinMain@@$$HYMHPAUHINSTANCE__@@0PA_WH@Z";
        break;
    case 0x1a6:
        szWinMain = "_WinMain";
        szWWinMain = "_wWinMain";
        break;
    case 0x200:
    case 0x8664:
        szPureWinMain = "?WinMain@@$$J0YMHPEAUHINSTANCE__@@0PEADH@Z";
        szPureWWinMain = "?wWinMain@@$$HYMHPEAUHINSTANCE__@@0PEA_WH@Z";
        // fall through
    case 0x166: case 0x1c0: case 0x1c2: case 0x266: case 0x366: case 0x466: case 0xebc:
        szWinMain = "WinMain";
        szWWinMain = "wWinMain";
        break;
    default:
        break;
    }

    EntryRecord rger[2];
    rger[0].szDisplay = L"WinMain";
    rger[0].szName = szWinMain;
    rger[0].szAlt = "WinMainCRTStartup";
    rger[1].szDisplay = L"wWinMain";
    rger[1].szName = szWWinMain;
    rger[1].szAlt = "wWinMainCRTStartup";
    if (pimage->clrType == 2) {
        rger[0].szAlt = "?WinMainCRTStartup@@$$FYMHXZ";
        rger[1].szAlt = "?wWinMainCRTStartup@@$$FYMHXZ";
        rger[0].szName = szPureWinMain;
        rger[1].szName = szPureWWinMain;
    }
    return LookForEntry(pimage, rger, 2, pfAmbiguous, psz, pszDisplay);
}

// @ 0x00471d80 regs: ebx=pimage
// The external symbol of the /ENTRY: name (x86 and SH4 decorate it with a leading underscore unless it is C++-mangled)
EXTERNAL* __stdcall PextEntryPoint(IMAGE* pimage)
{
    char* sz;
    if ((pimage->wMachine == 0x14c || pimage->wMachine == 0x1a6) && pimage->szEntry[0] != '?') {
        size_t cb = strlen(pimage->szEntry) + 2;
        sz = (char*)PvAllocInl(cb);
        sz[0] = '_';
        strcpy_s(sz + 1, cb - 1, pimage->szEntry);
    } else {
        sz = pimage->szEntry;
    }
    pextEntry = pimage->pst->LookupExternSz(sz, NULL, 0);
    if (sz != pimage->szEntry)
        HeapFree(Heap::hheap, 0, sz);
    return pextEntry;
}

// @ 0x00471e30 regs: esi=pimage
// Makes EntryPointName the image's entry point; true when it is not defined
bool __stdcall FSetEntryPoint(IMAGE* pimage)
{
    if (pimage->szEntry == NULL)
        pimage->szEntry = Strdup(EntryPointName);
    pextEntry = PextEntryPoint(pimage);
    return !(pextEntry->flags & 1);
}

// @ 0x00471e70 regs: eax=pimage
// Runs once, when the first object has fixed the machine: machine defaults and checks, the per-machine linker init
void __stdcall DoMachineDependentInit(IMAGE* pimage)
{
    bool fInit = false;

    if (pimage->wMachine == 0) {
        pimage->wMachine = 0x14c;
        Warning(NULL, 0xfe4, L"X86");
    }
    if (pimage->wMachine != 0x14c) {
        if (pimage->fSafeSEH)
            Fatal(NULL, 0x4de, L"SAFESEH", SzMachine(pimage->wMachine));
        pimage->flags19c &= ~8u;
        pimage->fb3c3 = false;
    }
    CheckDisableDelayLoad(pimage);
    switch (pimage->wMachine) {
    case 0x14c:
        X86LinkerInit(pimage, &fInit);
        break;
    case 0x166: case 0x266: case 0x366: case 0x466:
        MipsLinkerInit(pimage, &fInit);
        break;
    case 0x1a6:
        Sh4LinkerInit(pimage, &fInit);
        break;
    case 0x1c0: case 0x1c2:
        ArmLinkerInit(pimage, &fInit);
        break;
    case 0x200:
        Ia64LinkerInit(pimage, &fInit);
        break;
    case 0xebc:
        EbcLinkerInit(pimage, &fInit);
        break;
    case 0x8664:
        X64LinkerInit(pimage, &fInit);
        break;
    }

    if ((pimage->flags200 & 0x40000000) && pimage->pad180 == 0) {
        switch (pimage->wMachine) {
        case 0x14c:  pimage->pad180 = 5; break;
        case 0x200:  pimage->pad180 = 0x10; break;
        case 0x8664: pimage->pad180 = 6; break;
        default:     Fatal(NULL, 0x47a, L"/FUNCTIONPAD");
        }
    }
    if ((pimage->flags200 & 1) && pimage->fDriver) {
        unsigned long cb = CbDefPage(pimage);
        if (pimage->cbSectionAlign > cb)
            Warning(NULL, 0x1082, pimage->cbSectionAlign, cb);
    }
    if (fINCR && !fInit)
        Fatal(NULL, 0x45b);

    switch (pimage->wSubsystem) {
    case 9:
    case 0xe:
        goto lSafeSeh;
    case 0xd:
        fImageMappedAsFile = false;
        // fall through
    case 10: case 0xb: case 0xc:
        switch (pimage->wMachine) {
        case 0xebc: case 0x14c: case 0x200: case 0x8664:
            break;
        default:
            Fatal(NULL, 0x4de, SzSubsystemOption(pimage->wSubsystem) + 1, SzMachine(pimage->wMachine));
        }
    lSafeSeh:
        if ((pimage->flags200 & 0x2000000) == 0) {
            pimage->flags19c &= ~8u;
            pimage->fb3c3 = false;
        }
        break;
    default:
        break;
    }

    if (Tool == TOOL_LINK) {
        if (fImageMappedAsFile && !fIncrDbFile) {
            psecCommon->flags2c = (psecCommon->flags2c & ~0x80u) | 0x40;
            psecCommon->flags30 = (psecCommon->flags30 & ~0x80u) | 0x40;
        }
        if (pextEntry == NULL && EntryPointName != NULL)
            FSetEntryPoint(pimage);
    }
    fDidMachineDependentInit = true;
}

// @ 0x004721b0 regs: edi=fd
// Reads an archive's special linker members (after the 8-byte "!<arch>\n" signature)
void __stdcall ProcessLib(int fd, LIB* plib)
{
    FileSeek(fd, 8, SEEK_SET);
    plib->ReadSpecialLinkerInterfaceMembers(fd);
}

// @ 0x00472240
// A command-line object: finds or creates its MOD in the library, opens the COFF object, sets the machine
MOD* __stdcall PmodProcessObjectFile(ARGUMENT_LIST* parg, IMAGE* pimage, LIB* plib)
{
    const wchar_t* szNew = parg->szNew;
    const wchar_t* szOrig = parg->szOrig;
    MOD* pmod;
    for (pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext)
        if (lstrcmpiW(szOrig, pmod->szName) == 0)
            break;
    bool fNew = (pmod == NULL);
    if (pmod == NULL)
        pmod = pimage->PmodCreate(szNew, szOrig, 0, NULL, 0);
    if (!fNew) {
        Warning(szOrig, 0xfca);
        return NULL;
    }

    unsigned long ulSize;
    IObjFile2* pobj;
    bool fLtcg;
    unsigned short wMachine = EnsureCoffObject(pimage, parg, &ulSize, &pobj, pmod, &fLtcg);
    if (wMachine != 0)
        pimage->SetMachine(parg->szOrig, wMachine, false);
    if (fLtcg && !pimage->fPublics) {
        if (g_fInternalPGI)
            pmod->Fatal(0x4f7);
        pmod->PostNote(0x1793);
        OnExitCleanup();
        ExitProcess(SpawnFullBuild(false, L"/LTCG"));
    }
    if (!fDidMachineDependentInit)
        DoMachineDependentInit(pimage);
    pmod->Init(pimage, (unsigned long)szNew, pobj, fLtcg, 0);
    if (!pimage->fPublics)
        pmod->GetCOFFObj(pimage);
    pmod->ftLo = parg->ftLo;
    pmod->ftHi = parg->ftHi;
    if (pmod->fSymtabRO)
        pmod->pobj->vf5(0);
    else
        pmod->pobj->vf4(0);
    return pmod;
}

// @ 0x004723c0 regs: eax=fd
// Is the file a .res file? (its first dword, the data size of the empty first resource, is 0)
bool __stdcall FResFile(int fd)
{
    unsigned long dw = 0;
    FileSeek(fd, 0, SEEK_SET);
    FileRead(fd, &dw, 4);
    return dw == 0;
}

// @ 0x00472490 regs: eax=pimage esi=pf
// Opens a command-line file and tells archives, resource files and objects apart. Objects go to
// PmodProcessObjectFile; archives become a LIB (and, for LIB.EXE, are read at once); .res files are queued
MOD* __stdcall PmodPreprocessFile(ARGUMENT_LIST* parg, LIB* plib, IMAGE* pimage, bool* pf)
{
    int fd = FileOpen(parg->szOrig, 0x8000, 0, 0);
    *pf = false;
    if (IsArchiveFile(fd)) {
        LIB* plibNew = pimage->PlibNew(parg->szOrig, 0);
        if (Tool != TOOL_LINK) {
            FileSeek(fd, 0, SEEK_SET);
            ProcessLib(fd, plibNew);
        }
        plibNew->flags &= ~4u;
        plibNew->ftLo = parg->ftLo;
        plibNew->ftHi = parg->ftHi;
        FileClose(fd, false);
        *pf = true;
        return NULL;
    }
    if (FResFile(fd)) {
        if (!fIncrDbFile)
            g_rgResFiles.append(parg);
        if (pimage->wMachine == 0) {
            Warning(NULL, 0xfe4, L"X86");
            pimage->wMachine = 0x14c;
        }
        FileClose(fd, false);
        return NULL;
    }
    bool fPgd = (g_szPGD != NULL && wcscmp(parg->szOrig, g_szPGD) == 0);
    FileClose(fd, fPgd);
    return PmodProcessObjectFile(parg, pimage, plib);
}

// @ 0x004725b0 regs: ecx=parg
// The default output name: the first input's base name plus .lib / .efi / .boot / .netmodule / .dll / .exe / .sys
void __stdcall SetDefaultOutFilename(IMAGE* pimage, ARGUMENT_LIST* parg)
{
    wchar_t szName[0x110];
    _wsplitpath_s(parg->szOrig, NULL, 0, NULL, 0, szName, 0x110, NULL, 0);
    if (Tool == TOOL_LIB) {
        wcscat(szName, L".lib");
    } else if (pimage->wMachine == 0xebc || pimage->wSubsystem == 10 || pimage->wSubsystem == 0xb ||
               pimage->wSubsystem == 0xd || pimage->wSubsystem == 0xc) {
        wcscat(szName, L".efi");
    } else if (pimage->wSubsystem == 0x10) {
        wcscat(szName, L".boot");
    } else if (pimage->wCharacteristics & 0x2000) {
        if (!pimage->fNotNetModule)
            wcscat(szName, L".netmodule");
        else
            wcscat(szName, L".dll");
    } else if (!pimage->fDriver) {
        wcscat(szName, L".exe");
    } else {
        wcscat(szName, L".sys");
    }
    OutFilename = SzDup(szName);
    if ((g_fPGO || (pimage->flags200 & 0x200000)) && g_szPGD == NULL) {
        _wsplitpath_s(parg->szOrig, NULL, 0, NULL, 0, szName, 0x110, NULL, 0);
        wcscat(szName, L".pgd");
        g_szPGD = SzDup(szName);
    }
}

// @ 0x004728c0 regs: ebx=parg edi=this
// One command-line input: remember its name, open and classify it, build its symbol table, close its module
void IMAGE::Pass1Arg(ARGUMENT_LIST* parg, LIB* plib, bool f)
{
    const wchar_t* szOrig = parg->szOrig;
    if (wcslen(szOrig) >= 0x208)
        Fatal(NULL, 0x450, szOrig);
    wcscpy(szCombinedFilenames, szOrig);

    bool fLib;
    MOD* pmod = PmodPreprocessFile(parg, plib, this, &fLib);
    if (pmod != NULL) {
        if (fIncrDbFile)
            pmod->fb0 = false;
        if (!fPublics) {
            pmod->GetCOFFObj(this);
            BuildExternalSymbolTable(this, NULL, pmod, 0);
        } else {
            BuildPublicSymbolTable(this, NULL, pmod, 0);
        }
        if (fIncrDbFile) {
            if ((parg->flags & 0x40) == 0)
                pmod->flags |= 0x100;
            if (errInc != 0)
                return;
        }
        if (OutFilename == NULL)
            SetDefaultOutFilename(this, parg);
        if (pmod->fSymtabRO)
            pmod->pobj->vf5(0);
        else
            pmod->pobj->vf4(0);
    }
    if (OutFilename == NULL && !f)
        SetDefaultOutFilename(this, parg);
}

// @ 0x004729e0 regs: this on the stack
// Pulls in library members until no undefined external is left that a library can define: loops over the
// libraries (then the default libraries, instantiated on demand), restarting while a pass found something
void IMAGE::ResolveExternalsInLibs(bool f1, bool f2)
{
    LIB* plibLast = NULL;
    bool fMore;
    bool fFound;

    if (flags19c & 1) {
        StdOutPutc(L'\n');
        Message(0x232a);
    }
lRestart:
    bool fFromList = true;
    LIB* plibIter = NULL;
    for (;;) {
        LIB* plibCur = NULL;
        if (fFromList) {
            plibIter = (plibIter == NULL) ? libs.plibFirst : plibIter->plibNext;
            plibCur = plibIter;
        }
        if (plibCur == NULL) {
            fFromList = false;
            plibCur = PlibInstantiateDefaultLib();
            if (plibCur == NULL) {
                if (plibLast != NULL && fMore)
                    goto lRestart;
                break;
            }
        }
        if (plibCur == plibLast)
            break;
        if ((plibCur->flags & 4) == 0) {
            if (plibCur->szName != NULL && plibCur->pv28 == NULL) {
                if (fCtrlCSignal)
                    BadExitCleanup();
                int fd = FileOpen(plibCur->szName, 0x8000, 0, 0);
                ProcessLib(fd, plibCur);
                FileClose(fd, false);
            }
            fFound = false;
            plibCur->Search(this, &fMore, &fFound, f1, f2);
            if (fIncrDbFile && errInc != 0)
                break;
            if (!fMore)
                break;
            if (fFound)
                plibLast = plibCur;
        }
    }
    if (flags19c & 1) {
        StdOutPutc(L'\n');
        Message(0x232b);
    }
    DefineImageBaseSymbol();
}

// @ 0x00472c70
void __stdcall WarningIgnoredExports(const wchar_t* sz)
{
    if (DefFilename != NULL)
        Warning(NULL, 0xfd4, DefFilename);
    if (ExportSwitches.c != 0)
        Warning(NULL, 0xfed, sz);
}

// @ 0x00472cb0 regs: ecx=pimage (the second argument is unused)
// The .def file / export switches: with no explicit .exp the exports are turned into an import library and an
// export object (DefLibMain), which is then processed like an input; with /PGO the names only
bool __stdcall FPass1DefFile(IMAGE* pimage, const wchar_t* /*unused*/)
{
    wchar_t szDrive[4];
    wchar_t szDir[0x100];
    wchar_t szFname[0x100];
    wchar_t szExt[0x100];
    wchar_t szLib[0x100];
    wchar_t szExp[0x100];
    wchar_t szTmp[0x104];
    wchar_t szArg[0x108];
    ARGUMENT_LIST argExp;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    unsigned long rgdwSaved[0x2e];
    const wchar_t* szDefFile = DefFilename;

    argExp.ftLo = 0;
    argExp.ftHi = 0;
    if (fINCR)
        SaveExportInfo(DefFilename, (EXPINFO*)pimage->rgbExpInfo);
    if (ExportSwitches.c == 0 && ExportDirectives.c == 0 && szDefFile == NULL)
        return false;

    if (!pimage->fClrInit) {
        pimage->fClrInit = true;
        if (!g_fSawCORMeta || !pimage->fMixedMsil)
            pimage->clrType = 1;
    }
    const wchar_t* szImplib = ImplibFilename;
    if (pgrpExport->pconFirst != NULL) {
        const wchar_t* szFirst = pgrpExport->pconFirst->pmod->szName;
        if (DefFilename != NULL)
            Warning(NULL, 0xfd4, DefFilename);
        if (ExportSwitches.c != 0)
            Warning(NULL, 0xfed, szFirst);
        return false;
    }
    if (g_szFileEdata != NULL) {
        WarningIgnoredExports(g_szFileEdata);
        return false;
    }
    switch (pimage->wSubsystem) {
    case 10: case 0xb: case 0xc: case 0xd: case 0xe: case 0x10:
        Fatal(NULL, 0x50e, SzSubsystemOption(pimage->wSubsystem));
    }
    if (OutFilename == NULL)
        Fatal(NULL, 0x487);

    if (!g_fPGO || g_fPGU) {
        _wsplitpath_s(szImplib != NULL ? szImplib : OutFilename, szDrive, 3, szDir, 0x100, szFname, 0x100, szExt, 0x100);
        if (szImplib == NULL) {
            _wmakepath_s(szLib, 0x100, szDrive, szDir, szFname, L".lib");
            szImplib = szLib;
        }
        const wchar_t* szOutSaved = OutFilename;
        memcpy(rgdwSaved, (char*)pimage + 0x148, sizeof(rgdwSaved));
        bool fIncrSaved = fINCR;
        bool fIncrDbSaved = fIncrDbFile;
        fINCR = false;
        fIncrDbFile = false;
        OutFilename = szImplib;
        _wmakepath_s(szTmp, 0x104, NULL, NULL, szFname, szExt);
        pimage->szDllName = SzDup(szTmp);
        pimage->fTce2 = false;
        pimage->fTce1 = false;
        pimage->f1bd = true;
        if (g_fVerbose) {
            StdOutPutc(L'\n');
            Message(0x232c);
        }
        if (DefLibMain(pimage) != 0)
            Fatal(NULL, 0x475);
        if (g_fVerbose) {
            StdOutPutc(L'\n');
            Message(0x232e);
        }
        OutFilename = szOutSaved;
        memcpy((char*)pimage + 0x148, rgdwSaved, sizeof(rgdwSaved));
        fINCR = fIncrSaved;
        fIncrDbFile = fIncrDbSaved;
        _wsplitpath_s(szImplib, szDrive, 3, szDir, 0x100, szFname, 0x100, NULL, 0);
        _wmakepath_s(szExp, 0x100, szDrive, szDir, szFname, L".exp");
        wcscpy(szArg, L"/implib:");
        memset(szArg + 8, 0, 0x212);
        wcscat(szArg, szImplib);
        AppendPogoLinkInfo(szArg);
    } else {
        if (szImplib == NULL) {
            _wsplitpath_s(OutFilename, szDrive, 3, szDir, 0x100, szFname, 0x100, szExt, 0x100);
            _wmakepath_s(szLib, 0x100, szDrive, szDir, szFname, L".lib");
            szImplib = szLib;
        } else {
            _wsplitpath_s(szImplib, szDrive, 3, szDir, 0x100, szFname, 0x100, szExt, 0x100);
        }
        _wmakepath_s(szExp, 0x100, szDrive, szDir, szFname, L".exp");
        if (szReproDir != NULL) {
            CopyFileToReproDir(NULL, NULL, szImplib, NULL, false);
            CopyFileToReproDir(NULL, NULL, szExp, NULL, false);
        }
    }

    argExp.szOrig = SzDup(szExp);
    argExp.szNew = SzDup(szExp);
    pimage->Pass1Arg(&argExp, pimage->plibCmdLine, false);
    szCombinedFilenames[0] = 0;
    if (fINCR) {
        MOD* pmod;
        for (pmod = pimage->plibCmdLine->pmodFirst; pmod != NULL; pmod = pmod->pmodNext)
            if (lstrcmpiW(szExp, pmod->szName) == 0)
                break;
        if (!GetFileAttributesExW(pmod->szName, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, pmod->szName);
        pmod->ftLo = fad.ftLastWriteTime.dwLowDateTime;
        pmod->ftHi = fad.ftLastWriteTime.dwHighDateTime;
        pimage->pmodExp = pmod;
        pimage->szImplib = Strdup(szImplib);
        if (!GetFileAttributesExW(szImplib, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, szImplib);
        pimage->ftImplibLo = fad.ftLastWriteTime.dwLowDateTime;
        pimage->ftImplibHi = fad.ftLastWriteTime.dwHighDateTime;
    }
    return true;
}

// @ 0x004732a0 regs: eax=plibs
// /DEFAULTLIB: entries that name a library already given on the command line with different options
void __stdcall WarningConflictingLibs(LIBS* plibs)
{
    if (!plibs->f08) {
        for (DEFLIB* pdl = plibs->pdeflibFirst; pdl != NULL; pdl = pdl->pdeflibNext) {
            if ((pdl->flags & 4) == 0) {
                LIB* plib = FindLib(pdl->szName, plibs);
                if ((plib == NULL || (plib->flags & 8) != 0) && (pdl->flags & 8) != 0 && (pdl->flags & 0x40) != 0)
                    pdl->pmod->Warning(0x1002, pdl->szName);
            }
        }
    }
}

// @ 0x00473300 regs: eax=pimage
// Defines the weak externals that a default definition exists for, then empties the map
void __stdcall DefineWeakExternals(IMAGE* pimage)
{
    if (g_mpPextWeak.cItems != 0) {
        EnumMap<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > e(g_mpPextWeak);
        while (e.next()) {
            EXTERNAL* pext = g_mpPextWeak.rgKey.rg[e.iCur];
            EXTERNAL* pextDef = g_mpPextWeak.rgVal.rg[e.iCur].pext;
            if ((pext->flags & 0x40c0) != 0 && (pextDef->flags & 1) != 0) {
                SetDefinedExt(pext, true, pimage->pst);
                if ((pextDef->flags & 0x1000000) != 0)
                    pext->flags |= 0x1000000;
            }
        }
        g_mpPextWeak.cItems = 0;
        g_mpPextWeak.isetUsed.setSize(0);
        g_mpPextWeak.isetDeleted.setSize(0);
        g_mpPextWeak.rgKey.setSize(1);
        g_mpPextWeak.rgVal.setSize(1);
    }
}

// @ 0x004733e0 regs: eax=pimage edi
// Copies each weak external's default definition into it (address, section, flags), then empties the map
void __stdcall AssignWeakExternals(IMAGE* pimage)
{
    if (g_mpPextWeak.cItems != 0) {
        EnumMap<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > e(g_mpPextWeak);
        while (e.next()) {
            EXTERNAL* pext = g_mpPextWeak.rgKey.rg[e.iCur];
            EXTERNAL* pextDef = g_mpPextWeak.rgVal.rg[e.iCur].pext;
            if ((pext->flags & 0x40c0) != 0 && (pextDef->flags & 1) != 0) {
                if (pextDef->pcon == NULL)
                    pext->value = pextDef->value;
                else
                    pext->value = pextDef->pcon->pgrp->psec->rva + pextDef->value;
                pext->dw0c = pextDef->dw0c;
                pext->bFlags ^= (pextDef->bFlags ^ pext->bFlags) & 1;
                SetDefinedExt(pext, true, pimage->pst);
                pext->pcon = pextDef->pcon;
                pext->dw1c = pextDef->dw1c;
                pext->flags |= pextDef->flags & 0xc0800000;
                pextDef->flags |= pext->flags & 0xc0800000;
                if (fINCR) {
                    MOD* pmod = pext->pcon->pmod;
                    pext->pextNext = *(EXTERNAL**)((char*)pmod + 0xa8);
                    *(EXTERNAL**)((char*)pmod + 0xa8) = pext;
                }
            }
        }
        g_mpPextWeak.cItems = 0;
        g_mpPextWeak.isetUsed.setSize(0);
        g_mpPextWeak.isetDeleted.setSize(0);
        g_mpPextWeak.rgKey.setSize(1);
        g_mpPextWeak.rgVal.setSize(1);
    }
}

// @ 0x00473520 regs: esi=this
// No /ENTRY: picks the CRT startup function that matches the subsystem (and, for main/WinMain, which one the
// program defines); sets EntryPointName and the entry external. True if the entry is still undefined
bool IMAGE::FInferEntryPoint()
{
    if (!fClrInit) {
        fClrInit = true;
        if (!g_fSawCORMeta || !fMixedMsil)
            clrType = 1;
    }
    const char* szName = NULL;
    bool fAmbiguous = false;

    if (wCharacteristics & 0x2000) {
        if (fNoEntry)
            return false;
        if (clrType != 1)
            return false;
        if (wSubsystem == 2 || wSubsystem == 3 || wSubsystem == 0xe)
            szName = (wMachine == 0x14c) ? "_DllMainCRTStartup@12" : "_DllMainCRTStartup";
        else if (wSubsystem == 9)
            szName = "_DllMainCRTStartup";
        else
            return false;
    } else {
        bool fCheck = false;
        if (clrType == 3 && (fMixedMsil || fClrInit)) {
            LookForEntry(this, s_rgerManaged, 4, &fAmbiguous, &szName, NULL);
            fCheck = true;
        } else {
            switch (wSubsystem) {
            case 1:
                szName = "NtProcessStartup";
                break;
            case 2:
            case 9:
                LookForWinMain(this, &fAmbiguous, &szName, NULL);
                fCheck = true;
                break;
            case 3:
                LookForMain(this, &fAmbiguous, &szName, NULL);
                fCheck = true;
                break;
            case 7:
                szName = "__PosixProcessStartup";
                break;
            case 0xe:
                szName = "mainCRTStartup";
                break;
            default:
                return false;
            }
        }
        if (fCheck) {
            if (szName == NULL)
                return false;
            if (fAmbiguous) {
                WszFree wsz(WszDupUtf8(szName));
                Warning(NULL, 0xfe3, wsz.p);
            }
        }
    }
    EntryPointName = Strdup(szName);
    if (szEntry == NULL)
        szEntry = Strdup(EntryPointName);
    pextEntry = PextEntryPoint(this);
    return !(pextEntry->flags & 1);
}

// @ 0x00473790 regs: eax=this
// No /SUBSYSTEM: console if main is defined, windows if WinMain is (or the image is a DLL); then the entry point
bool IMAGE::FInferSubsystemAndEntry()
{
    if (!fClrInit) {
        fClrInit = true;
        if (!g_fSawCORMeta || !fMixedMsil)
            clrType = 1;
    }
    bool fAmbiguous;
    const char* sz;
    bool fMain;
    bool fWin;
    if (clrType == 3 && (fMixedMsil || fClrInit)) {
        fMain = LookForEntry(this, s_rgerManaged, 4, &fAmbiguous, &sz, NULL) != NULL;
        fWin = false;
    } else {
        fMain = LookForMain(this, &fAmbiguous, &sz, NULL) != NULL;
        fWin = LookForWinMain(this, &fAmbiguous, &sz, NULL) != NULL;
    }
    if (!fMain) {
        if (!fWin && !(wCharacteristics & 0x2000))
            return false;
        wSubsystem = 2;
    } else {
        if (fWin)
            Warning(NULL, 0xfbf);
        wSubsystem = 3;
    }
    DefineImageBaseSymbol();
    if (pextEntry != NULL)
        return false;
    return FInferEntryPoint();
}

// @ 0x004738a0 regs: ecx=hdr edx=wMachine esi=wMajor (the others on the stack)
// Is (major, minor) at least the minimum subsystem version for this subsystem and machine?
bool __stdcall FValidSubsystemVersion(unsigned short wMinor, _IMAGE_OPTIONAL_HEADER64& hdr, unsigned short wMachine,
                                      unsigned short wMajor, bool f)
{
    unsigned short wReqMajor;
    unsigned short wReqMinor;
    switch (hdr.Subsystem) {
    case 1:
        if (hdr.DllCharacteristics & 0x2000) {
            if (wMachine == 0x8664 || wMachine == 0x200) {
                wReqMajor = 1;
                wReqMinor = 10;
                goto lCompare;
            }
            goto lOne;
        }
        if (f)
            goto lWin;
        wReqMajor = 1;
        break;
    case 2:
    case 3:
    lWin:
        if (wMachine == 0x8664) {
            wReqMajor = 5;
            wReqMinor = 2;
            goto lCompare;
        }
        if (wMachine == 0x200) {
            wReqMajor = 5;
            wReqMinor = 1;
            goto lCompare;
        }
        wReqMajor = 4;
        break;
    default:
        wReqMajor = 0;
        break;
    case 7: case 10: case 0xb: case 0xc: case 0xd: case 0xe: case 0x10:
    lOne:
        wReqMajor = 1;
        break;
    case 9:
        wReqMajor = 3;
        break;
    }
    wReqMinor = 0;
lCompare:
    if (wMajor <= wReqMajor && (wMajor != wReqMajor || wMinor < wReqMinor))
        return false;
    return true;
}

// @ 0x00473970 regs: edx=this
// The default subsystem version for the subsystem and machine
void IMAGE::SetDefaultSubsystemVersion()
{
    if (!fClrInit) {
        fClrInit = true;
        if (!g_fSawCORMeta || !fMixedMsil)
            clrType = 1;
    }
    unsigned short wMajor;
    switch (wSubsystem) {
    case 1:
        if (wDllChars & 0x2000) {
            wMajor = 1;
            if (fClrKnown) {
                wMajorSubsys = 1;
                wMinorSubsys = 10;
                return;
            }
            break;
        }
        // fall through
    case 2:
    case 3:
        wMajor = 4;
        if (clrType != 3 || (!fMixedMsil && !fClrInit)) {
            if (wMachine == 0x8664) {
                wMajorSubsys = 5;
                wMinorSubsys = 2;
                return;
            }
            if (wMachine == 0x200) {
                wMajorSubsys = 5;
                wMinorSubsys = 1;
                return;
            }
        }
        break;
    default:
        wMajor = 0;
        break;
    case 7:
        wMajorSubsys = 0x13;
        wMinorSubsys = 0x5a;
        return;
    case 9:
        wMajorSubsys = 4;
        wMinorSubsys = 10;
        return;
    case 10: case 0xb: case 0xc: case 0xd: case 0xe: case 0x10:
        wMajorSubsys = 1;
        wMinorSubsys = 0;
        return;
    }
    wMajorSubsys = wMajor;
    wMinorSubsys = 0;
}

// @ 0x00473af0 regs: edi=this
// Warns and falls back to the default when the /SUBSYSTEM version is below the minimum
void IMAGE::CheckSubsystemVersion()
{
    wchar_t szVer[30];
    unsigned short wMajor = wMajorSubsys;
    unsigned short wMinor = wMinorSubsys;
    if (wMajor != 0 || wMinor != 0) {
        if (FValidSubsystemVersion(wMinor, *(_IMAGE_OPTIONAL_HEADER64*)((char*)this + 0x54), wMachine, wMajor, true))
            return;
        swprintf_s(szVer, 30, L"%u.%02u", (unsigned)wMajor, (unsigned)wMinor);
        Warning(NULL, 0xfaa, szVer);
    }
    SetDefaultSubsystemVersion();
}

// @ 0x00473b80 regs: ebx esi edi
// Managed images: finds or creates the CLR entry (_CorExeMain / _CorDllMain) external
void __stdcall InferComEntryPoint(IMAGE* pimage)
{
    unsigned short wSub = pimage->wSubsystem;
    if (wSub < 2 || (wSub > 3 && wSub != 9)) {
        const wchar_t* szSub = L"Unknown";
        if (wSub == 10)
            szSub = L"EFI_APPLICATION";
        else if (wSub == 0xb)
            szSub = L"EFI_BOOT_SERVICE_DRIVER";
        else if (wSub == 0xd)
            szSub = L"EFI_ROM";
        else if (wSub == 0xc)
            szSub = L"EFI_RUNTIME_DRIVER";
        else if (wSub == 1)
            szSub = L"NATIVE";
        else if (wSub == 7)
            szSub = L"POSIX";
        else if (wSub == 0xe)
            szSub = L"XBOX";
        else if (wSub == 0x10)
            szSub = L"BOOT_APPLICATION";
        Fatal(NULL, 0x4dd, szSub);
    }
    int clr = pimage->clrType;
    if ((clr != 3 || (!pimage->fMixedMsil && !pimage->fClrInit)) && pimage->wMachine != 0x14c && clr > 1) {
        if (pimage->fMixedMsil)
            return;
        if (pimage->fClrInit)
            return;
    }
    const char* szExe;
    const char* szDll;
    switch (pimage->wMachine) {
    case 0x14c:
        szExe = "__CorExeMain@0";
        szDll = "__CorDllMain@12";
        break;
    case 0x1a6:
        szExe = "__CorExeMain";
        szDll = "__CorDllMain";
        break;
    case 0x166: case 0x1c0: case 0x1c2: case 0x200: case 0x266: case 0x366: case 0x466: case 0xebc: case 0x8664:
        szExe = "_CorExeMain";
        szDll = "_CorDllMain";
        break;
    default:
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    }
    const char* szName = (pimage->wCharacteristics & 0x2000) ? szDll : szExe;
    bool fNew;
    if (clr < 2 || (!pimage->fMixedMsil && !pimage->fClrInit)) {
        pextComEntry = pimage->pst->LookupExternSz(szName, &fNew, 0);
        if (fNew)
            pimage->ResolveExternalsInLibs(false, true);
        return;
    }
    ELEMENT* pelem = PelementLookup_HT(szName, pimage->pst->pht, false, pimage->pst, &fNew);
    pextComEntry = (pelem == NULL) ? NULL : (EXTERNAL*)pelem->pv;
    if (pextComEntry == NULL) {
        MSILCreateStub(pimage);
        return;
    }
    Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
}

// @ 0x00473e00
// Runs midl.exe on the IDL the compiler embedded: midl <args> /win32|/x64|/ia64 /tlb "<tlb>" "<idl>"
void __stdcall InvokeMIDL(bool fWide, unsigned short wMachine)
{
    SafeStackAllocator<4096> alloc;
    unsigned int cArgs = g_IDLStuff.cArgs;
    wchar_t szTlbArg[0x10c];
    wchar_t szIdlArg[0x10c];
    wchar_t szDrive[4];
    wchar_t szDir[0x100];
    wchar_t szPath[0x104];

    if (cArgs > 0xffffffee)
        Fatal(NULL, LNK_OUTOFMEMORY);
    wchar_t** rgsz;
    if (cArgs + 10 > 0x3ffffffe || (rgsz = (wchar_t**)alloc.AllocBytes((cArgs + 10) * 4)) == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    rgsz[0] = L"midl";
    int n = 1;
    for (unsigned int i = 0; i < cArgs; i++) {
        unsigned int cch = wcslen(g_IDLStuff.rgszArgs[i]) + 3;
        wchar_t* sz;
        if (cch > 0x7ffffffc || (sz = (wchar_t*)alloc.AllocBytes(cch * 2)) == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        wcscpy_s(sz, cch, L"\"");
        wcscat_s(sz, cch, g_IDLStuff.rgszArgs[i]);
        wcscat_s(sz, cch, L"\"");
        rgsz[n++] = sz;
    }
    if (fWide) {
        if (wMachine == 0x8664)
            rgsz[n] = L"/x64";
        else
            rgsz[n] = L"/ia64";
    } else {
        rgsz[n] = L"/win32";
    }
    wcscpy(szTlbArg, L"/tlb ");
    wcscat(szTlbArg, L"\"");
    wcscat(szTlbArg, g_IDLStuff.szTlb);
    wcscat(szTlbArg, L"\"");
    rgsz[n + 1] = szTlbArg;
    wcscpy(szIdlArg, L"\"");
    wcscat(szIdlArg, g_IDLStuff.szIdl);
    wcscat(szIdlArg, L"\"");
    rgsz[n + 2] = szIdlArg;
    rgsz[n + 3] = NULL;
    if (g_fVerbose) {
        StdOutPutc(L'\n');
        Message(0x2347, L"MIDL.EXE");
        for (int i = 1; rgsz[i] != NULL; i++)
            StdOutPrintf(L" %s\n", rgsz[i]);
    }
    fflush(NULL);
    _wsplitpath_s(*__p__wpgmptr(), szDrive, 3, szDir, 0x100, NULL, 0, NULL, 0);
    _wmakepath_s(szPath, 0x104, szDrive, szDir, L"midl", L".exe");
    int rc;
    const wchar_t* szRan;
    if (_waccess(szPath, 0) == 0) {
        rc = _wspawnv(_P_WAIT, szPath, (const wchar_t* const*)rgsz);
        szRan = szPath;
    } else {
        rc = _wspawnvp(_P_WAIT, L"midl.exe", (const wchar_t* const*)rgsz);
        szRan = L"midl.exe";
    }
    g_IDLStuff.fMidlRan = true;
    if (rc != 0) {
        if (rc == -1)
            Fatal(NULL, 0x486, szRan);
        Fatal(NULL, 0x4d8);
    }
}

// @ 0x00474280
// The .res inputs: converts them to COFF (ConvertResFile), creates a MOD and symbol table for each, and
// registers the primary resource module (the first, or the one marked 0x800 when linking incrementally)
void __stdcall ProcessResFiles(IMAGE* pimage, LIB* plib, bool fMidl)
{
    const wchar_t* szSave = szPhase;
    szPhase = L"ProcessResFiles";
    if (!fDidMachineDependentInit)
        DoMachineDependentInit(pimage);
    const wchar_t* szOut;
    ConvertResFile(pimage, NULL, &szOut);
    if (g_rgResFiles.c == 0 && fMidl) {
        g_IDLStuff.arg.flags |= 0x400;
        g_IDLStuff.arg.szOrig = g_IDLStuff.szTlb;
        if (g_rgResFiles.setSize(1))
            g_rgResFiles.rg[g_rgResFiles.c - 1] = &g_IDLStuff.arg;
        AddArgumentToList(NULL, &FilenameArguments, g_IDLStuff.arg.szOrig, g_IDLStuff.arg.szOrig);
    }
    MOD* pmodPrimary = NULL;
    ARGUMENT_LIST* pargPrimary = NULL;
    for (unsigned int i = 0; i < g_rgResFiles.c; i++) {
        ARGUMENT_LIST* parg = g_rgResFiles.rg[i];
        parg->flags |= 0x400;
        const wchar_t* szName = parg->szOrig;
        MOD* pmod;
        for (pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext)
            if (lstrcmpiW(szName, pmod->szName) == 0)
                break;
        if (pmod == NULL)
            pmod = pimage->PmodCreate(szOut, szName, 0, NULL, 0);
        bool fObj;
        IObjFile2* pobj = PObjFileForFile(szOut, parg->szOrig, pimage, pmod, &fObj, 0, 1, NULL, NULL, NULL, false, NULL, false, false);
        if (pobj == NULL)
            ((MOD*)NULL)->Fatal(LNK_INTERNALERR);
        pmod->pobj = pobj;
        pmod->dw74 = 0;
        if (!fIncrDbFile) {
            pimage->cmod++;
            pmod->imod = pimage->cmod;
        } else {
            pmod->imod = 0;
        }
        pmod->fSymtabRO = false;
        pmod->dw60 = 1;
        pmod->dw50 = 0;
        pmod->dw54 = 0;
        pmod->fb0 = false;
        if (fINCR) {
            unsigned long* pdw = (unsigned long*)Malloc(0xc);
            pdw[0] = 0;
            pdw[1] = 0;
            pdw[2] = 0;
            pmod->pw4 = (unsigned short*)pdw;
            *(unsigned short*)pdw = 8;
        }
        pmod->ftLo = parg->ftLo;
        pmod->ftHi = parg->ftHi;
        pmod->flags |= 4;

        const wchar_t* szFind = parg->szOrig;
        ARGUMENT_LIST* pargNode = FilenameArguments.pargFirst;
        unsigned int k;
        for (k = 0; k < FilenameArguments.c; k++) {
            if (lstrcmpiW(szFind, pargNode->szOrig) == 0)
                break;
            pargNode = pargNode->pargNext;
        }
        if (k >= FilenameArguments.c)
            pargNode = NULL;
        pargNode->szNew = szOut;
        if (!fIncrDbFile) {
            if (i == 0) {
                pmod->flags |= 0x10;
                pmodPrimary = pmod;
                pargPrimary = parg;
            }
        } else if ((parg->flags & 0x800) != 0) {
            pmod->flags |= 0x10;
            pmodPrimary = pmod;
            pargPrimary = parg;
        }
        if (pmod->fSymtabRO)
            pmod->pobj->vf5(0);
        else
            pmod->pobj->vf4(0);
    }
    if (pmodPrimary != NULL) {
        pmodPrimary->GetCOFFObj(pimage);
        BuildExternalSymbolTable(pimage, NULL, pmodPrimary, 0);
        if (OutFilename == NULL)
            SetDefaultOutFilename(pimage, pargPrimary);
        if (pmodPrimary->fSymtabRO)
            pmodPrimary->pobj->vf5(0);
        else
            pmodPrimary->pobj->vf4(0);
    }
    szPhase = szSave;
}

// @ 0x00474560
// Pass 1: process every command-line input, then resolve externals in the libraries, handle the .def file,
// infer the subsystem and entry point, check versions, open the output
void IMAGE::Pass1()
{
    const wchar_t* szSave = szPhase;
    szPhase = L"IMAGE::Pass1";
    if (g_fVerbose) {
        StdOutPutc(L'\n');
        Message(0x232f);
    }
    if (!fDidInitRgci) {
        _IMAGE_SECTION_HEADER* psh = (_IMAGE_SECTION_HEADER*)VirtualAlloc(NULL, 20000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (psh == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        GlobalImgSecHdr = psh;
        cGlobalRgciCon = 500;
        fDidInitRgci = true;
    }
    if (Tool == TOOL_LINK && fOpenOutEarly && !fOpenedOutFilename) {
        CheckDupFilename(OutFilename, FilenameArguments.pargFirst);
        fdExeFile = FileOpen(OutFilename, 0x8302, 0x180, g_cbExeMapView);
        fOpenedOutFilename = true;
        FileWriteHandle = fdExeFile;
    }
    plibCmdLine = PlibNew(NULL, 0);
    plibCmdLineObjs = plibCmdLine;
    if (fPublics)
        g_pimageEarly = this;
    plibCmdLine->flags |= 0x14;

    ARGUMENT_LIST* parg = FilenameArguments.pargFirst;
    for (unsigned int i = 0; i < FilenameArguments.c; i++) {
        if (szReproDir != NULL)
            CopyFileToReproDir(NULL, NULL, parg->szNew, L"", false);
        Pass1Arg(parg, plibCmdLine, false);
        parg = parg->pargNext;
    }
    if (g_fPGO && !g_fForcePGORepro && !g_fPGU)
        VerifyPogoFileTimes(this);
    FreePGDObjRec();
    if (!fPublics && g_szPGD != NULL && (flags200 & 0x200000))
        ProcessPGDFile(this, false);
    szCombinedFilenames[0] = 0;
    if ((plibCmdLine == NULL || plibCmdLine->pmodFirst == NULL) && g_rgResFiles.c == 0) {
        Warning(NULL, 0xfa1);
        DoMachineDependentInit(this);
    }
    if (Tool == TOOL_LINK) {
        if (pextEntry == NULL && EntryPointName != NULL) {
            if (szEntry == NULL)
                szEntry = Strdup(EntryPointName);
            pextEntry = PextEntryPoint(this);
        }
        if (wSubsystem == 0)
            FInferSubsystemAndEntry();
        else if (pextEntry == NULL)
            FInferEntryPoint();
    }
    if (!fDidMachineDependentInit)
        DoMachineDependentInit(this);
    ResolveExternalsInLibs(false, false);
    if (Tool == TOOL_LINK) {
        bool f;
        if (FPass1DefFile(this, NULL))
            ResolveExternalsInLibs(false, false);
        if (wSubsystem == 0) {
            f = FInferSubsystemAndEntry();
            goto lAfterInfer;
        } else if (pextEntry == NULL) {
            f = FInferEntryPoint();
        lAfterInfer:
            if (f)
                ResolveExternalsInLibs(false, false);
            if (pextEntry == NULL &&
                ((wCharacteristics & 0x2000) == 0 || wSubsystem == 10 || wSubsystem == 0xb || wSubsystem == 0xd ||
                 wSubsystem == 0xc))
                Fatal(NULL, 0x619);
        }
        if (wSubsystem == 0)
            Fatal(NULL, 0x4c5);
        CheckSubsystemVersion();
        if (!fOpenedOutFilename) {
            if (OutFilename == NULL)
                Fatal(NULL, 0x487);
            CheckDupFilename(OutFilename, FilenameArguments.pargFirst);
            FileWriteHandle = FileOpen(OutFilename, 0x8302, 0x180, g_cbExeMapView);
            fOpenedOutFilename = true;
        }
        fdExeFile = FileWriteHandle;
        if (Tool == TOOL_LINK) {
            WarningConflictingLibs(&libs);
            if (Tool == TOOL_LINK) {
                for (LIB* plib = NULL;;) {
                    plib = (plib == NULL) ? libs.plibFirst : plib->plibNext;
                    if (plib == NULL)
                        break;
                    if (plib != plibCmdLine) {
                        HeapFree(Heap::hheap, 0, plib->pv1c);
                        HeapFree(Heap::hheap, 0, plib->pv20);
                        HeapFree(Heap::hheap, 0, plib->pv24);
                        HeapFree(Heap::hheap, 0, plib->pv28);
                        HeapFree(Heap::hheap, 0, plib->pv2c);
                        plib->pv1c = NULL;
                        plib->pv20 = NULL;
                        plib->pv24 = NULL;
                        plib->pv28 = NULL;
                        plib->pv2c = NULL;
                    }
                }
            }
        }
    }
    if (g_fVerbose) {
        StdOutPutc(L'\n');
        Message(0x2330);
        StdOutPutc(L'\n');
    }
    szPhase = szSave;
}

// @ 0x00474a00 regs: ebx=cNew esi=this
template<> int Array<WEAK_DEFAULT>::setSize(unsigned int cNew)
{
    if (cAlloc < cNew) {
        unsigned int n = cAlloc * 3 / 2;
        if (cNew > n)
            n = cNew;
        if (n > 0x1fffffff)
            n = 0x1fffffff;
        WEAK_DEFAULT* pv = (WEAK_DEFAULT*)HeapAlloc(Heap::hheap, 0, n * sizeof(WEAK_DEFAULT));
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
        rg = pv;
        cAlloc = n;
    }
    c = cNew;
    return 1;
}
