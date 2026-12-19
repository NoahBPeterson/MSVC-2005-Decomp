// dump.obj (link.exe 0x43c250-0x449606): the DUMPBIN-style dumper (link /dump): command-line switches, COFF / PE / DBG /
// archive dumping, symbol tables, imports/exports, debug directories, unwind/load-config/TLS/CLR headers, relocations.
// Status: dump.md.  Names of unnamed data and of fields are mine; offsets were read from the disassembly.
#include "link.h"
#include <time.h>
#include <wchar.h>

/* local declarations: to merge into the shared headers */

#define AT0(T, n) T n;
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#pragma warning(disable: 4201 4200 4244 4018 4267 4996)

struct MOD; struct SEC; struct LIB; struct LIBS; struct SECS; struct ARP; struct NAME; struct UTF8_NAME;
struct DUMPSTATE; struct DTI; struct LinkerInputFileHeaderInfo;

enum DFT { DFT_UNKNOWN = 0, DFT_COFF_OBJECT = 1, DFT_EXT_COFF_OBJECT = 2, DFT_ANON_OBJECT = 3, DFT_PE32 = 4, DFT_PE32PLUS = 5 };
enum RCT { RCT_NORMAL = 0, RCT_OTHER = 1 };
enum PDBErrors { EC_OK = 0 };
enum POVC { POVC_DEBUGDIR = 0, POVC_OPENDBG = 1, POVC_OPENPDB = 2 };
enum TOOL_TYPE { TOOL_DUMPBIN = 4 };
enum VerifyPrefix { VERIFY_FILE = 0 };
enum DUMP_DISASM_BYTES_TYPE { DISASM_BYTES_DEFAULT = 0 };
typedef int (__cdecl* PFNDUMPCALLBACK)(void);

// --- COFF / PE records the SDK headers of this era lack --------------------------------------------------------------
struct _IMAGE_SYMBOL_EX {               // 0x14 bytes
    union {
        unsigned char ShortName[8];
        struct { unsigned long Short; unsigned long Long; } Name;
        unsigned long LongName[2];
    } N;
    unsigned long Value;
    long SectionNumber;
    unsigned short Type;
    unsigned char StorageClass;
    unsigned char NumberOfAuxSymbols;
};
typedef _IMAGE_SYMBOL_EX IMAGE_SYMBOL_EX;
union _IMAGE_AUX_SYMBOL_N {             // 0x12 bytes
    struct { unsigned long TagIndex; unsigned long TotalSize; unsigned long PointerToLinenumber; unsigned long PointerToNextFunction; } Function;
    struct { unsigned long Length; unsigned short NumberOfRelocations; unsigned short NumberOfLinenumbers; unsigned long CheckSum;
             unsigned short Number; unsigned char Selection; unsigned char bReserved; unsigned short HighNumber; } Section;
    unsigned char Bytes[0x12];
};
typedef _IMAGE_AUX_SYMBOL_N IMAGE_AUX_SYMBOL_N;
union _IMAGE_AUX_SYMBOL_EX { unsigned char Bytes[0x14]; _IMAGE_AUX_SYMBOL_N N; };
typedef _IMAGE_AUX_SYMBOL_EX IMAGE_AUX_SYMBOL_EX;
struct COR20HDR {
    unsigned long cb; unsigned short MajorRuntimeVersion, MinorRuntimeVersion;
    IMAGE_DATA_DIRECTORY MetaData; unsigned long Flags; unsigned long EntryPointToken;
    IMAGE_DATA_DIRECTORY Resources, StrongNameSignature, CodeManagerTable, VTableFixups, ExportAddressTableJumps, ManagedNativeHeader;
};
struct ANON_OBJECT_HEADER2 {
    unsigned short Sig1, Sig2, Version, Machine; unsigned long TimeDateStamp; GUID ClassID;
    unsigned long SizeOfData; unsigned long Flags; unsigned long MetaDataSize; unsigned long MetaDataOffset;
};
struct LOADCFG32 {
    unsigned long Size, TimeDateStamp; unsigned short MajorVersion, MinorVersion;
    unsigned long GlobalFlagsClear, GlobalFlagsSet, CriticalSectionDefaultTimeout, DeCommitFreeBlockThreshold,
        DeCommitTotalFreeThreshold, LockPrefixTable, MaximumAllocationSize, VirtualMemoryThreshold, ProcessHeapFlags,
        ProcessAffinityMask;
    unsigned short CSDVersion, Reserved1; unsigned long EditList, SecurityCookie, SEHandlerTable, SEHandlerCount;
};
struct LOADCFG64 {
    unsigned long Size, TimeDateStamp; unsigned short MajorVersion, MinorVersion;
    unsigned long GlobalFlagsClear, GlobalFlagsSet, CriticalSectionDefaultTimeout;
    unsigned __int64 DeCommitFreeBlockThreshold, DeCommitTotalFreeThreshold, LockPrefixTable, MaximumAllocationSize,
        VirtualMemoryThreshold, ProcessAffinityMask;
    unsigned long ProcessHeapFlags; unsigned short CSDVersion, Reserved1;
    unsigned __int64 EditList, SecurityCookie, SEHandlerTable, SEHandlerCount;
};
struct TLSDIR32 { unsigned long StartAddressOfRawData, EndAddressOfRawData, AddressOfIndex, AddressOfCallBacks, SizeOfZeroFill, Characteristics; };
struct TLSDIR64 { unsigned __int64 StartAddressOfRawData, EndAddressOfRawData, AddressOfIndex, AddressOfCallBacks;
                  unsigned long SizeOfZeroFill, Characteristics; };
struct FIXUP { unsigned long f0, rva, f8, fc, f10, f14; };      // 0x18 bytes, sorted by rva (cmpPfixupPfixupRva)
struct XFIXUP { unsigned short wType, wUnused; unsigned long rva, rvaTarget; };                         // the 0xc-byte entries of a debug FIXUP directory
struct OMAP { unsigned long rva, rvaTo; };
struct EXPORT { char* szName; unsigned long ulOrdinal; bool fByOrdinal; };

template<class T> class Array {          // growable array {T* rg; unsigned c; unsigned cAlloc;}
public:
    T* rg; unsigned int c; unsigned int cAlloc;
    Array(unsigned int cInit);
    int setSize(unsigned int cNew);
};

// --- PDB / DBI interfaces: only the slots dump.obj calls are named (slot numbers = vtable offset / 4) ---------------
struct PUBSYM { unsigned short cb; unsigned short rectyp; char _p[8]; unsigned short seg; char name[1]; };
struct SECCONTRIB { unsigned short isect; unsigned long off, cb; unsigned long imod; };
class EnumContrib { public: virtual void Release() = 0; virtual int Next() = 0; virtual void v2() = 0; virtual void v3() = 0;
                    virtual void Get(SECCONTRIB*) = 0; virtual int FNext() = 0; };
class DBG { public: virtual void Close() = 0; virtual unsigned long QuerySize() = 0; virtual void v2() = 0; virtual void v3() = 0;
            virtual int QueryNext(unsigned long c, void* pv) = 0; };
class GSI { public: virtual void v0() = 0; virtual void v1() = 0; virtual void v2() = 0; virtual void v3() = 0;
            virtual PUBSYM* PsymByAddr(unsigned short isect, long off, long* pdisp) = 0; virtual void Close() = 0; };
class DBI {
public:
    virtual void v0() = 0; virtual void v1() = 0; virtual void v2() = 0; virtual void v3() = 0; virtual void v4() = 0; virtual void v5() = 0;
    virtual int OpenGlobals(GSI** ppgsi) = 0; virtual void v7() = 0; virtual void v8() = 0;
    virtual int QuerySecMap(void* pv, long* pcb) = 0;
    virtual void v10() = 0; virtual void v11() = 0; virtual void v12() = 0; virtual void v13() = 0;
    virtual void Close() = 0; virtual void v15() = 0; virtual void v16() = 0; virtual void v17() = 0; virtual void v18() = 0;
    virtual void v19() = 0; virtual void v20() = 0; virtual void v21() = 0; virtual void v22() = 0; virtual void v23() = 0;
    virtual void v24() = 0; virtual int OpenDbg(int dbgtype, DBG** ppdbg) = 0; virtual void v26() = 0; virtual void v27() = 0;
    virtual void v28() = 0; virtual void v29() = 0; virtual void v30() = 0; virtual void v31() = 0; virtual void v32() = 0;
    virtual void v33() = 0; virtual void v34() = 0; virtual void v35() = 0; virtual void v36() = 0; virtual void v37() = 0;
    virtual void v38() = 0; virtual void v39() = 0; virtual void v40() = 0; virtual void v41() = 0; virtual void v42() = 0;
    virtual void v43() = 0; virtual void v44() = 0; virtual void v45() = 0; virtual void v46() = 0; virtual void v47() = 0;
    virtual void v48() = 0; virtual void v49() = 0; virtual void v50() = 0; virtual void v51() = 0; virtual void v52() = 0;
    virtual void v53() = 0; virtual void v54() = 0; virtual void v55() = 0; virtual void v56() = 0; virtual void v57() = 0;
    virtual void v58() = 0; virtual void v59() = 0; virtual void v60() = 0; virtual void v61() = 0; virtual void v62() = 0;
    virtual void v63() = 0; virtual void v64() = 0; virtual void v65() = 0; virtual void v66() = 0; virtual void v67() = 0;
    virtual int QuerySecContribEnum(EnumContrib** ppenum) = 0;
};
class PDB {
public:
    virtual void v0() = 0; virtual void v1() = 0; virtual void v2() = 0; virtual void v3() = 0; virtual void v4() = 0;
    virtual void v5() = 0; virtual void v6() = 0;
    virtual int OpenDBI(const char* szTarget, const char* szMode, DBI** ppdbi) = 0;
    virtual void v8() = 0; virtual void v9() = 0;
    virtual void Close() = 0;
    static int OpenValidate5(const wchar_t* szPdb, const wchar_t* szPath, void* pvClient,
                             int (__cdecl* (__cdecl* pfnQuery)(void*, POVC))(void), long* pec, const wchar_t* szErr,
                             unsigned int cchErr, PDB** pppdb);
};

// --- link.exe records used here -------------------------------------------------------------------------------------
struct NAME { char _p0[4]; const wchar_t* sz; char _p8[4]; NAME* pnameNext; };
struct UTF8_NAME { char _p0[8]; const wchar_t* sz; const char* sz2; UTF8_NAME* pnameNext; };
struct NAME_LIST { NAME* pnameFirst; NAME* pnameLast; unsigned long cname; };
struct UTF8_NAME_LIST { UTF8_NAME* pnameFirst; UTF8_NAME* pnameLast; unsigned long cname; };
struct ARP_ARG { unsigned long fNamed; const wchar_t* sz; };
struct ARP { const wchar_t* szName; unsigned short cArgs; unsigned short _pad; ARP_ARG rgArg[1]; };
struct SEC { const char* szName; SEC* psecNext; char _p8[0x14]; unsigned long cb; };
struct SECS { unsigned long c; SEC* psecFirst; };
struct LIB {
    union { char _size[0x40];
        AT0(const wchar_t*, szFile) AT(0x18, unsigned long, cSyms) AT(0x1c, unsigned long*, rgibMember1)
        AT(0x20, void*, rgiMember2) AT(0x24, char*, szNames) AT(0x28, char**, rgszSym) AT(0x2c, char*, szLongNames)
        AT(0x30, unsigned long, flags) };
};
struct LIBS { LIB* plibFirst; };
struct LinkerInputFileHeaderInfo {
    union { char _size[0x3c];
        AT0(int, kind)
        struct { char _p[4]; unsigned short Machine; unsigned short cSections; unsigned long TimeDateStamp; unsigned long ibSymTab;
                 unsigned long cSyms; unsigned short cbOptHdr; unsigned short Characteristics; } coff;
        struct { char _p[0xa]; unsigned short Machine; unsigned long TimeDateStamp; char _q[0x20]; unsigned long cSections;
                 unsigned long ibSymTab; unsigned long cSyms; } big;
    };
};

struct DUMPSTATE {                       // 0xe8 bytes, zeroed by memset in every dumper entry
    union { char _size[0xe8];
        AT0(unsigned __int64, vaBase)
        AT(0x08, IMAGE_DATA_DIRECTORY, ddCopyright)   AT(0x10, IMAGE_DATA_DIRECTORY, ddReloc)
        AT(0x18, IMAGE_DATA_DIRECTORY, ddBoundImport) AT(0x20, IMAGE_DATA_DIRECTORY, ddCom)
        AT(0x28, IMAGE_DATA_DIRECTORY, ddDebug)       AT(0x30, IMAGE_DATA_DIRECTORY, ddDelayImport)
        AT(0x38, IMAGE_DATA_DIRECTORY, ddException)   AT(0x40, IMAGE_DATA_DIRECTORY, ddExport)
        AT(0x48, IMAGE_DATA_DIRECTORY, ddGlobalPtr)   AT(0x50, IMAGE_DATA_DIRECTORY, ddImport)
        AT(0x58, IMAGE_DATA_DIRECTORY, ddTls)         AT(0x60, IMAGE_DATA_DIRECTORY, ddLoadConfig)
        AT(0x68, IMAGE_SYMBOL_EX*, rgsym) AT(0x6c, PDB*, ppdb) AT(0x70, DBI*, pdbi) AT(0x74, GSI*, psymsrc)
        AT(0x78, unsigned long, cxfixup) AT(0x7c, void*, rgxfixup) AT(0x80, unsigned long, cOmap) AT(0x84, OMAP*, rgomap)
        AT(0x88, unsigned long, cOmapFrom) AT(0x8c, OMAP*, rgomapFrom) AT(0x90, unsigned long, cLsn)
        AT(0x94, unsigned long*, rgibLsn) AT(0x98, unsigned long, cfixup) AT(0x9c, FIXUP*, rgfixup)
        AT(0xa4, wchar_t*, szPdbPath) AT(0xa8, wchar_t*, szDbgPath) AT(0xac, IMAGE_SYMBOL_EX**, rgpsym) AT(0xb0, unsigned long, cpsym)
        AT(0xc8, IMAGE_SECTION_HEADER*, rgsh) AT(0xcc, unsigned long, cSections) AT(0xd0, unsigned long, dwCharacteristics)
        AT(0xd4, unsigned short, cbOptHdr) AT(0xd6, unsigned short, wMachine) AT(0xd8, unsigned long, cSyms)
        AT(0xdc, unsigned long, ibSymTab) AT(0xe0, unsigned long, dwTimeDateStamp)
    };
};

class IMAGE {                            // the image being dumped (pimageDump); only the dumper's fields are named
public:
#pragma pack(push, 4)
    union { char _size[0x280];
        AT(0x040, IMAGE_FILE_HEADER, fileHdr)
        AT(0x054, IMAGE_OPTIONAL_HEADER64, optHdr)
        AT(0x1c0, DUMP_DISASM_BYTES_TYPE, disasmBytes)
        AT(0x1c4, bool, fDumpArchiveMembers) AT(0x1c5, bool, fDumpClrHeader) AT(0x1c7, bool, fDumpDependents)
        AT(0x1c8, bool, fDumpDirectives) AT(0x1c9, bool, fDumpDisasm) AT(0x1ca, bool, fDumpExports) AT(0x1cb, bool, fDumpFixup)
        AT(0x1cc, bool, fDumpFpo) AT(0x1cd, bool, fDumpHeaders) AT(0x1ce, bool, fDumpImports) AT(0x1cf, bool, fDumpLinenumbers)
        AT(0x1d0, bool, fDumpLoadConfig) AT(0x1d1, bool, fDumpMap) AT(0x1d2, bool, fNoPdb) AT(0x1d3, bool, fDumpOmapF)
        AT(0x1d4, bool, fDumpOmapT) AT(0x1d5, bool, fDumpPdata) AT(0x1d6, bool, fDumpPdbPath) AT(0x1d7, bool, fPdbPathVerbose)
        AT(0x1d8, bool, fDumpRawData) AT(0x1d9, bool, fDumpRelocations) AT(0x1da, bool, fDumpSummary) AT(0x1db, bool, fDumpSymbols)
        AT(0x1dc, bool, fDumpTls) AT(0x1dd, bool, fDumpUnwindInfo)
        AT(0x1de, unsigned short, wLinkerMember) AT(0x1e0, unsigned short, cRawPerLine) AT(0x1e4, int, rawFormat)
        AT(0x1e8, char*, szImportsFilter) AT(0x1f0, unsigned __int64, ullRangeStart) AT(0x1f8, unsigned __int64, ullRangeEnd)
        AT(0x234, SEC*, psecFirst) AT(0x230, SECS, secs) AT(0x23c, LIBS, libs) AT(0x260, unsigned long, ibNtHeaders)
        AT(0x26c, unsigned long, ulBaseOfData) AT(0x270, IMAGE_DATA_DIRECTORY, rgDataDir)
    };
#pragma pack(pop)
    SEC* PsecNewNoMerge(MOD* pmod, const char* szName, unsigned long flags);
    SEC* PsecNew(MOD* pmod, const char* szName, unsigned long flags);
    LIB* PlibNew(const wchar_t* szFile, unsigned long);
};

// --- globals (VA; owner dump.obj unless noted) -----------------------------------------------------------------------------
extern const wchar_t* szPhase;                          // 0x4a530c
extern IMAGE* pimageDump;                               // 0x4a8338
extern DFT dft;                                         // 0x4a833c
extern int FileReadHandle;                              // 0x4a8334
extern unsigned long MemberSeekBase;                    // 0x4a6234
extern unsigned long MemberSize;                        // 0x4a6230
extern TOOL_TYPE Tool;                                  // 0x4a5e94
extern bool fExceptionsOff;                             // 0x4a5a0e
extern char ShortName[12];                              // 0x4a5f08
extern NAME_LIST SwitchArguments;                       // 0x4a61d8
extern NAME_LIST FilenameArguments;                     // 0x4a61a4
extern UTF8_NAME_LIST SectionNames;                     // 0x4a6138
extern char* szStringTable;                             // 0x4a832c (unnamed)
extern unsigned long cbStringTable;                     // 0x4a8328 (unnamed)
extern bool fStringsLoaded;                             // 0x4a624b (unnamed)
extern bool fRawPerLineZero;                            // 0x4a6283 (unnamed)
extern unsigned long cbFileDump;                        // 0x4a8330 (unnamed)
extern bool fStringsFree;                               // 0x4b2b21 (unnamed)
extern bool fSymFree1;                                  // 0x4b2b22 (unnamed)
extern bool fSymFree2;                                  // 0x4b2b23 (unnamed)
extern Array<EXPORT> rgexport;                          // 0x4b2d6c (unnamed; constructed by the static initializer)

// --- other modules' functions the dumper calls (signatures as their PDB names spell them) ----------------------------
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                              // 0x4214b0 regs: eax ecx edx
long __stdcall FileTell(int fd);
long __stdcall FileLength(int fd);
int __stdcall FileOpen(const wchar_t* sz, int flags, int mode, unsigned long);
int __stdcall FileClose(int fd, bool fDelete);
bool __stdcall IsArchiveFile(int fd);
void __stdcall FreePLIB(LIBS* plibs);
void __stdcall InitImage(IMAGE** ppimage);
void __stdcall ParseCommandLine(int argc, unsigned short* const* const argv, const wchar_t*, const wchar_t*, bool);
void __stdcall PrintLogo(void);
void __stdcall OnExitCleanup(void);
void __stdcall SortSectionList(SECS* psecs, unsigned int, int (__cdecl* pfn)(const void*, const void*));
void __stdcall EmitHelp(unsigned int, unsigned int);
void __stdcall AddUtf8Argument(MOD* pmod, UTF8_NAME_LIST* plist, const wchar_t* sz);
ARP* __stdcall ParpParseSz(const wchar_t* szPrefix, const wchar_t* sz);
bool __stdcall FGotVal(const ARP* parp, unsigned short i);
bool __stdcall FNumParp(const ARP* parp, unsigned short i, unsigned long* pul);
bool __stdcall FNum64Parp(const ARP* parp, unsigned short i, unsigned __int64* pull);
void __stdcall FreePv(void* pv);
unsigned char* __stdcall PbMappedRegion(int fd, unsigned long ib, unsigned long cb);
unsigned long __stdcall BufferedRead(FI* pfi, void* pv, unsigned long cb);
unsigned long __stdcall sgetl(unsigned long* pul);
void __cdecl Message(unsigned int msg, ...);
wchar_t* __stdcall ExpandMemberName(const char* szLongNames, unsigned char* szName);
IMAGE_ARCHIVE_MEMBER_HEADER* __stdcall ReadArchiveMemberHeader(int fd);
void __stdcall ReadFileHeader(int fd, const wchar_t* szFile, LinkerInputFileHeaderInfo* phdr, IMAGE_FILE_HEADER* pfh);
bool __stdcall FValidFileHdr(const wchar_t* szFile, const LinkerInputFileHeaderInfo& hdr);
char* __stdcall ReadStringTable(int fd, const wchar_t* szFile, long ib, unsigned long* pcb);
IMAGE_SYMBOL_EX* __stdcall ReadSymbolTableEx(int fd, unsigned long ib, unsigned long c, bool fBigObj, bool);
const char* __stdcall SzObjSectionName(const char* szName, const char* szStringTable);
wchar_t* __stdcall SzOutputSymbolName(const char* sz, bool);
const wchar_t* __stdcall SzMachine(unsigned long machine);
const wchar_t* __stdcall SzArmRelocationType(unsigned short, unsigned short*, bool*);
const wchar_t* __stdcall SzEbcRelocationType(unsigned short, unsigned short*, bool*);
const wchar_t* __stdcall SzX86RelocationType(unsigned short, unsigned short*, bool*);
const wchar_t* __stdcall SzIa64RelocationType(unsigned short, unsigned short*, bool*);
const wchar_t* __stdcall SzMipsRelocationType(unsigned short, unsigned short*, bool*);
const wchar_t* __stdcall SzSh4RelocationType(unsigned short, unsigned short*, bool*);
const wchar_t* __stdcall SzX64RelocationType(unsigned short, unsigned short*, bool*);
bool __stdcall FDisasmBuffer(DUMPSTATE*, unsigned short, bool, int, unsigned __int64, const unsigned char*, unsigned int,
                             unsigned int, DUMP_DISASM_BYTES_TYPE);
unsigned long __stdcall CfixupX86FromRgimgreloc(IMAGE_RELOCATION*, unsigned long);
unsigned long __stdcall CfixupX64FromRgimgreloc(IMAGE_RELOCATION*, unsigned long);
void __stdcall X86BuildRgfixupFromRgimgreloc(IMAGE_RELOCATION*, unsigned long, unsigned char*, FIXUP*);
void __stdcall X64BuildRgfixupFromRgimgreloc(IMAGE_RELOCATION*, unsigned long, unsigned char*, FIXUP*);
unsigned long __stdcall CfixupX86FromRgxfixup(const XFIXUP*, unsigned int, unsigned long, unsigned long);
unsigned long __stdcall CfixupMipsFromRgxfixup(const XFIXUP*, unsigned int, unsigned long, unsigned long);
unsigned long __stdcall CfixupSh4FromRgxfixup(const XFIXUP*, unsigned int, unsigned long, unsigned long);
unsigned long __stdcall CfixupArmFromRgxfixup(const XFIXUP*, unsigned int, unsigned long, unsigned long);
unsigned long __stdcall CfixupX64FromRgxfixup(const XFIXUP*, unsigned int, unsigned long, unsigned long);
void __stdcall X86BuildRgfixupFromRgxfixup(unsigned __int64, unsigned __int64, const XFIXUP*, unsigned int, unsigned long, unsigned long, const unsigned char*, FIXUP*);
void __stdcall MipsBuildRgfixupFromRgxfixup(unsigned __int64, unsigned __int64, const XFIXUP*, unsigned int, unsigned long, unsigned long, const unsigned char*, FIXUP*);
void __stdcall Sh4BuildRgfixupFromRgxfixup(unsigned __int64, unsigned __int64, const XFIXUP*, unsigned int, unsigned long, unsigned long, const unsigned char*, FIXUP*);
void __stdcall ArmBuildRgfixupFromRgxfixup(unsigned __int64, unsigned __int64, const XFIXUP*, unsigned int, unsigned long, unsigned long, const unsigned char*, FIXUP*);
void __stdcall X64BuildRgfixupFromRgxfixup(unsigned __int64, unsigned __int64, const XFIXUP*, unsigned int, unsigned long, unsigned long, const unsigned char*, FIXUP*);
void __stdcall DumpFunctionTable(int fd, const DUMPSTATE* pds, IMAGE* pimage);
void __stdcall DumpObjFunctionTable(int fd, unsigned short wMachine, IMAGE_SECTION_HEADER* psh, short isec);
void __stdcall DumpDbgFunctionTable(int fd, DFT dft, const DUMPSTATE* pds, unsigned long cb, unsigned long ib);

// --- this module's functions ------------------------------------------------------------------------------------------
bool __stdcall FDftObject(void);   // 0x0043c250 regs: std
void __stdcall DumperUsage(void);   // 0x0043c270 regs: std
void __stdcall ProcessDumperSwitches(void);   // 0x0043c290 regs: custom: in -, ret 67
unsigned short const * __stdcall SzCoffMachine(unsigned short);   // 0x0043cd40 regs: custom: in ecx, ret 0
void __stdcall ReadOptionalHeader(struct DUMPSTATE *);   // 0x0043ce80 regs: custom: in esi, ret 0
void __stdcall DumpFileType(bool);   // 0x0043d050 regs: std
void __stdcall ReadSectionHeaders(struct DUMPSTATE *, unsigned long, unsigned long);   // 0x0043d150 regs: custom: in eax, ret 8
void __stdcall DumpAnonObjHeader(struct ANON_OBJECT_HEADER2 const &);   // 0x0043d280 regs: custom: in esi, ret 0
void __stdcall DumpHeaders(struct DUMPSTATE *);   // 0x0043d350 regs: custom: in ecx, ret 0
void __stdcall LoadStrings(struct DUMPSTATE *, unsigned short const *, unsigned long);   // 0x0043dae0 regs: custom: in eax,edx, ret 4
void __stdcall DumpSectionHeader(struct DUMPSTATE const *, int, struct _IMAGE_SECTION_HEADER *);   // 0x0043db40 regs: custom: in ebx, ret 8
int __cdecl cmpPfixupPfixupRva(void const *, void const *);   // 0x0043e280 regs: std
int __cdecl ComparePsym(void const *, void const *);   // 0x0043e2a0 regs: std
void __stdcall BuildDumpSymbolTable(struct DUMPSTATE *, int, unsigned __int64);   // 0x0043e2f0 regs: custom: in esi, ret 12
struct _IMAGE_SYMBOL_EX * __stdcall PsymDisasmLookup(struct DUMPSTATE const *, unsigned __int64, bool, unsigned __int64 *);   // 0x0043e500 regs: custom: in eax,ebx, ret 12
bool __stdcall FDisasmSection(struct DUMPSTATE *, unsigned short, struct _IMAGE_SECTION_HEADER *, int, unsigned __int64, unsigned char const *, unsigned long);   // 0x0043e5e0 regs: custom: in edx, ret 28
void __stdcall DumpNamePsym(unsigned short const *, struct _IMAGE_SYMBOL_EX *);   // 0x0043e770 regs: std
bool __stdcall FLsnIbFromRva(struct DUMPSTATE const *, unsigned long, unsigned short *, unsigned long *);   // 0x0043e7f0 regs: custom: in eax,ecx, ret 8
unsigned long __stdcall RvaMapToSrc(struct DUMPSTATE const *, unsigned long);   // 0x0043e850 regs: custom: in ecx, ret 4
bool __stdcall FPrintSymbolName(struct DUMPSTATE const *, unsigned short const *, unsigned long);   // 0x0043e8e0 regs: custom: in eax,ecx, ret 0
bool __stdcall FIsSymbolName(struct DUMPSTATE const *, unsigned long, char const *);   // 0x0043ea30 regs: custom: in eax,ecx,edi, ret 0
bool __stdcall FWithinSection(struct _IMAGE_SECTION_HEADER const &, unsigned long);   // 0x0043eb80 regs: custom: in eax,edx, ret 0
void __stdcall DumpRawData(struct DUMPSTATE *, unsigned __int64, unsigned char const *, unsigned long);   // 0x0043eba0 regs: custom: in eax,ecx, ret 12
void __stdcall DumpFpoData(struct DUMPSTATE const *, unsigned long, unsigned long, unsigned long);   // 0x0043f070 regs: custom: in eax,ecx, ret 4
void __stdcall DumpOmap(struct DUMPSTATE const *, unsigned long, unsigned long, bool, unsigned long);   // 0x0043f270 regs: custom: in eax,ecx, ret 8
void __stdcall DumpFixup(struct DUMPSTATE const *, unsigned long, unsigned long, unsigned long);   // 0x0043f400 regs: custom: in eax,ecx, ret 4
void __stdcall DumpDebugData(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *, unsigned long);   // 0x0043f5c0 regs: custom: in eax,ebx, ret 0
void __stdcall DumpDebugDirectory(struct _IMAGE_DEBUG_DIRECTORY *);   // 0x0043f850 regs: custom: in ecx, ret 0
void __stdcall DumpDebugDirectories(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x0043fd80 regs: custom: in eax,ecx, ret 0
void __stdcall DumpDirectives(unsigned long, unsigned long);   // 0x0043ff70 regs: custom: in eax,ecx, ret 0
struct _IMAGE_SECTION_HEADER * __stdcall PImgSectHdrFromRva(struct DUMPSTATE const *, unsigned long);   // 0x004401f0 regs: custom: in eax,edi, ret 0
char * __stdcall SzFromFo(int, unsigned long);   // 0x00440240 regs: custom: in ebx, ret 4
void __stdcall DumpDependencies(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x00440400 regs: custom: in eax, ret 4
void __stdcall DumpDelayLoadDependencies(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x00440680 regs: custom: in eax, ret 4
void __stdcall DumpExports(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x00440920 regs: std
void __stdcall DumpHintWord(struct DUMPSTATE const *, unsigned long);   // 0x00441360 regs: custom: in ecx, ret 0
void __stdcall DumpImports(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x004414e0 regs: custom: in eax,edi, ret 4
void __stdcall DumpComHeader(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x00442030 regs: std
void __stdcall DumpDelayLoadImports(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x00442280 regs: custom: in eax,ebx,edi, ret 4
void __stdcall DumpLoadConfig(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x004431a0 regs: custom: in ecx,edx, ret 0
void __stdcall DumpTLS(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *);   // 0x00443af0 regs: custom: in edx, ret 4
void __stdcall DumpBaseRelocations(struct DUMPSTATE *, struct _IMAGE_BASE_RELOCATION *, unsigned short *, unsigned char const *);   // 0x00443fe0 regs: custom: in ecx,edx, ret 8
void __stdcall DumpRelocations(struct DUMPSTATE const *, struct _IMAGE_SECTION_HEADER *, unsigned long, unsigned char const *, unsigned long, enum RCT, int);   // 0x00444290 regs: custom: in -, ret 20
void __stdcall DumpLinenumbers(struct DUMPSTATE const *, unsigned long, short, struct _IMAGE_SECTION_HEADER *);   // 0x00444700 regs: custom: in eax, ret 4
void __stdcall ExtractImplibExports(struct DUMPSTATE const *, unsigned char *, unsigned long, int);   // 0x00444940 regs: custom: in eax, ret 8
void __stdcall DumpSections(struct DUMPSTATE *, bool);   // 0x00444a70 regs: std
void __stdcall ConvertRgImgSymToRgImgSymEx(struct _IMAGE_SYMBOL *, unsigned long, struct _IMAGE_SYMBOL_EX *);   // 0x00445c30 regs: custom: in eax,ebx, ret 4
struct _IMAGE_SYMBOL_EX * __stdcall FetchNextSymbol(struct _IMAGE_SYMBOL_EX **);   // 0x00445d30 regs: custom: in -, ret 0
void __stdcall DumpSecContribMap(struct DUMPSTATE const *);   // 0x00445df0 regs: custom: in edi, ret 0
void __stdcall DumpSymbolMap(struct DUMPSTATE const *);   // 0x00445f30 regs: custom: in ecx, ret 0
unsigned short const * __stdcall SzClass(struct _IMAGE_SYMBOL_EX *);   // 0x004460f0 regs: custom: in edx, ret 0
void __stdcall DumpSymbolInfo(struct _IMAGE_SYMBOL_EX *, unsigned short *, unsigned int);   // 0x004462e0 regs: custom: in eax, ret 4
void __stdcall DumpSymbolTableEntry(struct _IMAGE_SYMBOL_EX *);   // 0x00446570 regs: custom: in esi, ret 0
void __stdcall DumpComdatSelection(union _IMAGE_AUX_SYMBOL_N *, struct _IMAGE_SYMBOL_EX *);   // 0x004465e0 regs: custom: in esi, ret 0
void __stdcall DumpFunctionAuxSym(union _IMAGE_AUX_SYMBOL_N *);   // 0x004466e0 regs: custom: in eax, ret 0
void __stdcall DumpPerAppDomainAuxSym(union _IMAGE_AUX_SYMBOL_N *, struct _IMAGE_SYMBOL_EX *);   // 0x00446700 regs: custom: in -, ret 0
void __stdcall DumpAuxSymbolTableEntry(struct DUMPSTATE const *, struct _IMAGE_SYMBOL_EX *, unsigned short, union _IMAGE_AUX_SYMBOL_EX *, struct _IMAGE_SYMBOL_EX *);   // 0x00446730 regs: custom: in eax,ecx, ret 8
void __stdcall DumpCoffSymbols(struct DUMPSTATE const *);   // 0x00446ad0 regs: std
void __stdcall ReadStringsAndSymbols(struct DUMPSTATE *, int, unsigned short const *);   // 0x00446c00 regs: custom: in edi, ret 0
void __stdcall InitializeDumpstateFromHeader(struct DUMPSTATE *, struct LinkerInputFileHeaderInfo const &, unsigned long *);   // 0x00446c80 regs: custom: in eax,ecx,edx, ret 0
void __stdcall DumpCOFFObject(struct LinkerInputFileHeaderInfo const &, bool, unsigned short const *);   // 0x00446d20 regs: custom: in eax,ecx, ret 4
void __stdcall DumpMemberHeader(struct LIB *, struct _IMAGE_ARCHIVE_MEMBER_HEADER, unsigned long);   // 0x00446e30 regs: custom: in ebx, ret 64
void __stdcall DumpSpecialLinkerInterfaceMembers(struct LIB *);   // 0x004471a0 regs: custom: in ebx, ret 4
void __stdcall DumpImportObject(int, struct IMPORT_OBJECT_HEADER const &);   // 0x004478e0 regs: custom: in -, ret 4
void __stdcall DumpObjectFile(bool, unsigned short const *);   // 0x00447cd0 regs: custom: in eax,ebx, ret 0
void __stdcall DumpArchiveMembers(struct LIB *, unsigned short const *);   // 0x00447da0 regs: std
void __stdcall DumpArchiveExports(void);   // 0x00447e40 regs: std
void __stdcall DumpArchive(unsigned short const *);   // 0x00447ee0 regs: custom: in -, ret 0
void __stdcall LoadCoffSymbolTable(struct DUMPSTATE *, unsigned long, unsigned short const *);   // 0x00447f50 regs: custom: in ebx, ret 8
unsigned short const * __stdcall SzErrorFromEc(enum PDBErrors, unsigned short *, unsigned int);   // 0x00448040 regs: custom: in ecx,esi, ret 0
void __cdecl DumpNotifyDebugDir(void *, int, struct _IMAGE_DEBUG_DIRECTORY const *);   // 0x004480f0 regs: std
void __cdecl DumpNotifyOpenDBG(void *, unsigned short const *, enum PDBErrors, unsigned short const *);   // 0x00448250 regs: std
void __cdecl DumpNotifyOpenPDB(void *, unsigned short const *, enum PDBErrors, unsigned short const *);   // 0x004482f0 regs: std
int (__cdecl * __cdecl PfnDumpQueryCallback(void *, enum POVC))(void);   // 0x00448380 regs: std
void __stdcall InitializeDumpstateFromFile(struct DUMPSTATE *, unsigned short const *, unsigned __int64, unsigned long);   // 0x004483b0 regs: custom: in eax,ecx, ret 12
void __stdcall FreeDumpstate(struct DUMPSTATE *);   // 0x004487c0 regs: custom: in esi, ret 0
void __stdcall DumpDebugFile(unsigned short const *);   // 0x00448890 regs: custom: in ecx, ret 0
void __stdcall DumpPeFile(unsigned short const *);   // 0x00448e90 regs: custom: in eax, ret 0
void __stdcall DumpFile(unsigned short const *);   // 0x00449060 regs: std
int __stdcall DumperMain(int, unsigned short **const);   // 0x00449310 regs: custom: in ecx, ret 8

int __cdecl VerifyPrintf(VerifyPrefix prefix, const wchar_t* szFmt, ...);   // 0x449600
static IMAGE_SYMBOL_EX symFetched;                      // 0x4b3ed4 (FetchNextSymbol's static record)
static unsigned short isecImplibCur;                    // set by DumpSections for ExtractImplibExports

class Buffer {                                          // growable byte buffer (the module-local copy of link.exe's Buffer)
public:
    unsigned char* pb; unsigned long cb;
    Buffer() : pb(NULL), cb(0) {}
    void grow(long cbNew) { pb = (unsigned char*)PvAllocInl(cbNew); cb = cbNew; }
    ~Buffer() { if (pb != NULL) HeapFree(Heap::hheap, 0, pb); }
};
struct IMAGE_DELAYLOAD_DESCRIPTOR { unsigned long grAttrs, rvaDLLName, rvaHmod, rvaIAT, rvaINT, rvaBoundIAT, rvaUnloadIAT, dwTimeStamp; };
extern "C" __declspec(dllimport) int __stdcall StringFromGUID2(const GUID& rguid, unsigned short* lpsz, int cchMax);
void __stdcall ReadOptionalHeader(int fd, IMAGE_OPTIONAL_HEADER64& opt, unsigned long& ulBaseOfData, unsigned long cbOptHdr,
                                  IMAGE_DATA_DIRECTORY* rgdd);
static const wchar_t* const rgszSubsystem[13] = { L"Unknown", L"Native", L"Windows GUI", L"Windows CUI", L"Posix CUI",
    L"Native Windows", L"Windows CE GUI", L"EFI Application", L"EFI Boot Service Driver", L"EFI Runtime Driver", L"EFI ROM",
    L"Xbox", L"Boot Application" };                      // 0x401b54
static const wchar_t* const rgszDirectory[15] = { L"Export", L"Import", L"Resource", L"Exception", L"Certificates",
    L"Base Relocation", L"Debug", L"Architecture", L"Global Pointer", L"Thread Storage", L"Load Configuration",
    L"Bound Import", L"Import Address Table", L"Delay Import", L"COM Descriptor" };   // 0x401bd0
static const wchar_t* const rgszFpoFrame[4] = { L"fpo", L"trap", L"tss", L"std" };   // 0x407de8

// @ 0x0043c250
bool FDftObject(void)
{
    if (dft != DFT_COFF_OBJECT && dft != DFT_EXT_COFF_OBJECT)
        return false;
    return true;
}

// @ 0x0043c270
void DumperUsage(void)
{
    EmitHelp(0x2539, 0);
    exit(0x44c);
}

// @ 0x0043c290
void ProcessDumperSwitches(void)
{
    bool fRawNotNone = true;
    unsigned long ulNum;
    unsigned __int64 ullNum;
    unsigned long iarg = 0;
    NAME* pname = SwitchArguments.pnameFirst;

    for (unsigned long iswitch = 0; iswitch < SwitchArguments.cname; iswitch++, pname = pname->pnameNext) {
        ARP* parp = ParpParseSz(NULL, pname->sz);
        unsigned short ia = 0;
        if (wcscmp(parp->szName, L"?") == 0) {
            DumperUsage();
            return;
        }
        if (_wcsicmp(parp->szName, L"all") == 0) {
            pimageDump->fDumpArchiveMembers = true;
            pimageDump->fDumpClrHeader = true;
            pimageDump->fDumpDirectives = true;
            pimageDump->fDumpExports = true;
            pimageDump->fDumpFixup = true;
            pimageDump->fDumpFpo = true;
            pimageDump->fDumpHeaders = true;
            pimageDump->fDumpImports = true;
            pimageDump->fDumpLinenumbers = true;
            pimageDump->fDumpLoadConfig = true;
            pimageDump->fDumpPdata = true;
            pimageDump->fDumpRawData = fRawNotNone;
            pimageDump->fDumpRelocations = true;
            pimageDump->fDumpSummary = true;
            pimageDump->fDumpSymbols = true;
            pimageDump->fDumpTls = true;
            pimageDump->wLinkerMember = 3;
        } else if (_wcsicmp(parp->szName, L"archivemembers") == 0) {
            pimageDump->fDumpArchiveMembers = true;
        } else if (_wcsicmp(parp->szName, L"clrheader") == 0) {
            pimageDump->fDumpClrHeader = true;
        } else if (_wcsicmp(parp->szName, L"dependents") == 0) {
            pimageDump->fDumpDependents = true;
        } else if (_wcsicmp(parp->szName, L"directives") == 0) {
            pimageDump->fDumpDirectives = true;
        } else if (_wcsicmp(parp->szName, L"disasm") == 0) {
            pimageDump->fDumpDisasm = true;
            for (; ia < parp->cArgs; ia++) {
                if (parp->rgArg[ia].fNamed != 0)
                    Fatal(NULL, 0x45d, pname->sz);
                const wchar_t* szArg = parp->rgArg[ia].sz;
                if (_wcsicmp(szArg, L"bytes") == 0)
                    pimageDump->disasmBytes = (DUMP_DISASM_BYTES_TYPE)2;
                else if (_wcsicmp(szArg, L"nobytes") == 0)
                    pimageDump->disasmBytes = (DUMP_DISASM_BYTES_TYPE)1;
                else
                    Fatal(NULL, 0x45d, pname->sz);
            }
            continue;
        } else if (_wcsicmp(parp->szName, L"exports") == 0) {
            pimageDump->fDumpExports = true;
        } else if (_wcsicmp(parp->szName, L"fixup") == 0) {
            pimageDump->fDumpFixup = true;
        } else if (_wcsicmp(parp->szName, L"fpo") == 0) {
            pimageDump->fDumpFpo = true;
        } else if (_wcsicmp(parp->szName, L"headers") == 0) {
            pimageDump->fDumpHeaders = true;
        } else if (_wcsicmp(parp->szName, L"imports") == 0) {
            pimageDump->fDumpImports = true;
            if (parp->cArgs != 0) {
                pimageDump->szImportsFilter = SzDupWsz(pname->sz + 8);
                continue;
            }
        } else if (_wcsicmp(parp->szName, L"linenumbers") == 0) {
            pimageDump->fDumpLinenumbers = true;
        } else if (_wcsicmp(parp->szName, L"linkermember") == 0) {
            if (FGotVal(parp, 0)) {
                if (parp->rgArg[0].fNamed != 0)
                    Fatal(NULL, 0x45d, pname->sz);
                if (!iswdigit(*parp->rgArg[0].sz) || !FNumParp(parp, 0, &ulNum))
                    Fatal(NULL, 0x47b, pname->sz);
                pimageDump->wLinkerMember |= (unsigned short)ulNum;
                ia = 1;
            } else {
                pimageDump->wLinkerMember |= 3;
            }
        } else if (_wcsicmp(parp->szName, L"loadconfig") == 0) {
            pimageDump->fDumpLoadConfig = true;
        } else if (_wcsicmp(parp->szName, L"map") == 0) {
            pimageDump->fDumpMap = true;
        } else if (_wcsicmp(parp->szName, L"nopdb") == 0) {
            pimageDump->fNoPdb = true;
        } else if (_wcsicmp(parp->szName, L"omapf") == 0) {
            pimageDump->fDumpOmapF = true;
        } else if (_wcsicmp(parp->szName, L"omapt") == 0) {
            pimageDump->fDumpOmapT = true;
        } else if (_wcsicmp(parp->szName, L"out") == 0) {
            if (parp->cArgs == 0)
                Fatal(NULL, 0x47a, pname->sz);
            szInfoFilename = pname->sz + 4;
            InfoOpen(NULL);
            continue;
        } else if (_wcsicmp(parp->szName, L"pdata") == 0) {
            pimageDump->fDumpPdata = true;
        } else if (_wcsicmp(parp->szName, L"pdbpath") == 0) {
            pimageDump->fDumpPdbPath = true;
            for (; ia < parp->cArgs; ia++) {
                if (parp->rgArg[ia].fNamed != 0 || _wcsicmp(parp->rgArg[ia].sz, L"verbose") != 0)
                    Fatal(NULL, 0x45d, pname->sz);
                pimageDump->fPdbPathVerbose = true;
            }
        } else if (_wcsicmp(parp->szName, L"range") == 0) {
            if (!FGotVal(parp, 0))
                Fatal(NULL, 0x47a, pname->sz);
            if (parp->cArgs == 1) {
                if (!FNum64Parp(parp, 0, &pimageDump->ullRangeStart))
                    Fatal(NULL, 0x47b, pname->sz);
                ia = 1;
            } else {
                if (parp->cArgs != 2)
                    Fatal(NULL, 0x45d, pname->sz);
                if (!FNum64Parp(parp, 0, &pimageDump->ullRangeStart) ||
                    !FNum64Parp(parp, 1, &pimageDump->ullRangeEnd))
                    Fatal(NULL, 0x47b, pname->sz);
                if (pimageDump->ullRangeEnd < pimageDump->ullRangeStart)
                    Fatal(NULL, 0x45d, pname->sz);
                ia = 2;
            }
        } else if (_wcsicmp(parp->szName, L"rawdata") == 0) {
            pimageDump->fDumpRawData = true;
            if (pname->sz[7] != L':')
                continue;
            int ich = 8;
            if (!iswdigit(*parp->rgArg[0].sz) || !FNumParp(parp, 0, &ulNum)) {
                if (_wcsnicmp(pname->sz + 8, L"bytes", 5) == 0) {
                    pimageDump->rawFormat = 0;
                    ich = 13;
                } else if (_wcsnicmp(pname->sz + 8, L"shorts", 6) == 0) {
                    pimageDump->rawFormat = 1;
                    ich = 14;
                } else if (_wcsnicmp(pname->sz + 8, L"longs", 5) == 0) {
                    pimageDump->rawFormat = 2;
                    ich = 13;
                } else if (_wcsnicmp(pname->sz + 8, L"rva", 5) == 0) {
                    pimageDump->rawFormat = 4;
                    ich = 11;
                } else if (_wcsnicmp(pname->sz + 8, L"va", 5) == 0) {
                    pimageDump->rawFormat = 5;
                    ich = 10;
                } else if (_wcsnicmp(pname->sz + 8, L"none", 4) == 0) {
                    ich = 12;
                    fRawNotNone = false;
                    pimageDump->fDumpRawData = false;
                }
            } else {
                switch (ulNum) {
                case 1: pimageDump->rawFormat = 0; break;
                case 2: pimageDump->rawFormat = 1; break;
                case 4: pimageDump->rawFormat = 2; break;
                case 8: pimageDump->rawFormat = 3; break;
                default: break;
                }
                ich = 9;
            }
            wchar_t wch = pname->sz[ich];
            if (wch == L',') {
                if (pimageDump->rawFormat > 3 && pimageDump->rawFormat < 6)
                    Fatal(NULL, 0x45d, pname->sz);
                pimageDump->cRawPerLine = 0;
                if (swscanf_s(pname->sz + ich + 1, L"%hu", &pimageDump->cRawPerLine) != 1)
                    Fatal(NULL, 0x45d, pname->sz);
                if (pimageDump->cRawPerLine == 0)
                    fRawPerLineZero = true;
            } else if (wch != 0) {
                Fatal(NULL, 0x45d, pname->sz);
            }
            continue;
        } else if (_wcsicmp(parp->szName, L"relocations") == 0) {
            pimageDump->fDumpRelocations = true;
        } else if (_wcsicmp(parp->szName, L"section") == 0) {
            if (parp->cArgs == 0)
                Fatal(NULL, 0x47a, pname->sz);
            AddUtf8Argument(NULL, &SectionNames, pname->sz);
            continue;
        } else if (_wcsicmp(parp->szName, L"summary") == 0) {
            pimageDump->fDumpSummary = true;
        } else if (_wcsicmp(parp->szName, L"symbols") == 0) {
            pimageDump->fDumpSymbols = true;
        } else if (_wcsicmp(parp->szName, L"tls") == 0) {
            pimageDump->fDumpTls = true;
        } else if (_wcsicmp(parp->szName, L"unwindinfo") == 0) {
            pimageDump->fDumpPdata = true;
            pimageDump->fDumpUnwindInfo = true;
        } else if (_wcsicmp(parp->szName, L"xoff") == 0) {
            fExceptionsOff = true;
        } else {
            Warning(NULL, 0xfcc, pname->sz);
            continue;
        }
        if (ia < parp->cArgs)
            Warning(NULL, 0xfd8, pname->sz);
    }
}

// @ 0x0043cd40 regs: ecx = wMachine
const wchar_t* SzCoffMachine(unsigned short wMachine)
{
    const wchar_t* sz = L"Unknown";
    if (wMachine < 0x1c3) {
        if (wMachine == 0x1c2)
            return L"Thumb";
        switch (wMachine) {
        case 0x14c: return L"x86";
        case 0x162: return L"R3000";
        case 0x166: return L"R4000";
        case 0x168: return L"R10000";
        case 0x1a6: return L"SH4";
        case 0x1c0: return L"ARM";
        }
    } else if (wMachine < 0x467) {
        if (wMachine == 0x466)
            return L"MIPS16 (FPU)";
        if (wMachine == 0x200)
            return L"IA64";
        if (wMachine == 0x266)
            return L"MIPS16";
        if (wMachine == 0x366)
            return L"MIPS (FPU)";
    } else if (wMachine == 0xebc) {
        sz = L"EBC";
    } else if (wMachine == 0x8664) {
        return L"x64";
    }
    return sz;
}

// @ 0x0043ce80 regs: esi = pds
void ReadOptionalHeader(DUMPSTATE* pds)
{
    szPhase = L"ReadOptionalHeader";
    if (pds->cbOptHdr != 0) {
        ReadOptionalHeader(FileReadHandle, pimageDump->optHdr, pimageDump->ulBaseOfData, pds->cbOptHdr,
                           &pimageDump->rgDataDir);
        if (dft == DFT_PE32) {
            if (pimageDump->optHdr.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC)
                dft = DFT_PE32PLUS;
            pds->ddCopyright = pimageDump->optHdr.DataDirectory[7];
            pds->ddReloc = pimageDump->optHdr.DataDirectory[5];
            pds->ddBoundImport = pimageDump->optHdr.DataDirectory[11];
            pds->ddCom = pimageDump->optHdr.DataDirectory[14];
            pds->ddDebug = pimageDump->optHdr.DataDirectory[6];
            pds->ddDelayImport = pimageDump->optHdr.DataDirectory[13];
            pds->ddException = pimageDump->optHdr.DataDirectory[3];
            pds->ddExport = pimageDump->optHdr.DataDirectory[0];
            pds->ddGlobalPtr = pimageDump->optHdr.DataDirectory[8];
            pds->ddImport = pimageDump->optHdr.DataDirectory[1];
            pds->ddTls = pimageDump->optHdr.DataDirectory[9];
            pds->ddLoadConfig = pimageDump->optHdr.DataDirectory[10];
        }
    }
}

// @ 0x0043d050
void DumpFileType(bool fDll)
{
    switch (dft) {
    case DFT_COFF_OBJECT:
        InfoPuts(L"\nFile Type: COFF OBJECT\n");
        return;
    case DFT_EXT_COFF_OBJECT:
        InfoPuts(L"\nFile Type: EXTENDED COFF OBJECT\n");
        return;
    case DFT_ANON_OBJECT:
        InfoPuts(L"\nFile Type: ANONYMOUS OBJECT\n");
        return;
    case DFT_PE32:
    case DFT_PE32PLUS:
        if (!fDll)
            InfoPuts(L"\nFile Type: EXECUTABLE IMAGE\n");
        else
            InfoPuts(L"\nFile Type: DLL\n");
        return;
    default:
        InfoPuts(L"\nFile Type: UNKNOWN\n");
        return;
    }
}

// @ 0x0043d150 regs: eax = pds
void ReadSectionHeaders(DUMPSTATE* pds, unsigned long ibBase, unsigned long ibOptHdr)
{
    if (pds->cSections < 0x6666667) {
        pds->rgsh = (IMAGE_SECTION_HEADER*)HeapAlloc(Heap::hheap, 0, pds->cSections * sizeof(IMAGE_SECTION_HEADER));
        if (pds->rgsh != NULL) {
            unsigned long cb = pds->cSections * sizeof(IMAGE_SECTION_HEADER);
            FileSeek(FileReadHandle, ibBase + ibOptHdr + pds->cbOptHdr + MemberSeekBase, SEEK_SET);
            FileRead(FileReadHandle, pds->rgsh, cb);
            return;
        }
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}

// @ 0x0043d280 regs: esi = &hdr
void DumpAnonObjHeader(const ANON_OBJECT_HEADER2& hdr)
{
    InfoPrintf(L"\nANON OBJECT HEADER VALUES\n%16hX version\n%16hX machine (%s)\n%16X time date stamp",
               hdr.Version, hdr.Machine, SzCoffMachine(hdr.Machine), hdr.TimeDateStamp);
    __time64_t t = hdr.TimeDateStamp;
    const wchar_t* szTime = _wctime64(&t);
    if (szTime == NULL)
        InfoPutc(L'\n');
    else
        InfoPrintf(L" %s", szTime);
    wchar_t szGuid[40];
    StringFromGUID2(hdr.ClassID, szGuid, 0x27);
    InfoPrintf(L"                 ClassID: %s\n", szGuid);
    InfoPrintf(L"%16hX size\n%16hX flags\n", hdr.SizeOfData, hdr.Flags);
}

// "Characteristics" bit names, as the original's switch gave them
static const wchar_t* SzFileCharacteristic(int bit)
{
    if (bit < 0x101) {
        if (bit == 0x100)
            return L"32 bit word machine";
        switch (bit) {
        case 0x01: return L"Relocations stripped";
        case 0x02: return L"Executable";
        case 0x04: return L"Line numbers stripped";
        case 0x08: return L"Symbols stripped";
        case 0x10: return L"Aggressively trim working set";
        case 0x20: return L"Application can handle large (>2GB) addresses";
        case 0x80: return L"Bytes reversed";
        }
        return L"RESERVED - UNKNOWN";
    }
    if (bit < 0x1001) {
        if (bit == 0x1000)
            return L"System";
        if (bit == 0x200)
            return L"Debug information stripped";
        if (bit == 0x400)
            return L"CD - run from swapfile";
        if (bit == 0x800)
            return L"Net - run from swapfile";
        return L"RESERVED - UNKNOWN";
    }
    if (bit == 0x2000)
        return L"DLL";
    if (bit == 0x4000)
        return L"Uniprocessor Only";
    if (bit == 0x8000)
        return NULL;
    return L"RESERVED - UNKNOWN";
}

// @ 0x0043d350 regs: ecx = pds
void DumpHeaders(DUMPSTATE* pds)
{
    szPhase = L"DumpHeaders";
    if (!pimageDump->fDumpHeaders)
        return;
    InfoPrintf(L"\nFILE HEADER VALUES\n%16hX machine (%s)\n%16X number of sections\n%16X time date stamp",
               pds->wMachine, SzCoffMachine(pds->wMachine), pds->cSections, pds->dwTimeDateStamp);
    __time64_t t = pds->dwTimeDateStamp;
    const wchar_t* szTime = _wctime64(&t);
    if (szTime == NULL)
        InfoPutc(L'\n');
    else
        InfoPrintf(L" %s", szTime);
    InfoPrintf(L"%16X file pointer to symbol table\n%16X number of symbols\n%16hX size of optional header\n"
               L"%16X characteristics\n",
               pds->ibSymTab, pds->cSyms, pds->cbOptHdr, pds->dwCharacteristics);
    int ibit = 0;
    for (unsigned long fl = pds->dwCharacteristics; fl != 0; fl >>= 1, ibit++) {
        if (fl & 1) {
            const wchar_t* sz = SzFileCharacteristic(1 << (ibit & 0x1f));
            if (sz != NULL)
                InfoPrintf(L"                   %s\n", sz);
        }
    }
    if (pds->cbOptHdr == 0)
        return;

    wchar_t szVer[16];
    _swprintf_c(szVer, 16, L"%u.%02u", pimageDump->optHdr.MajorLinkerVersion, pimageDump->optHdr.MinorLinkerVersion);
    const wchar_t* szMagic;
    if (pimageDump->optHdr.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        szMagic = L"PE32";
    else if (pimageDump->optHdr.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        szMagic = L"PE32+";
    else
        szMagic = L"Unknown";
    InfoPrintf(L"\nOPTIONAL HEADER VALUES\n%16hX magic # (%s)\n%16s linker version\n%16X size of code\n"
               L"%16X size of initialized data\n%16X size of uninitialized data\n%16X entry point",
               pimageDump->optHdr.Magic, szMagic, szVer, pimageDump->optHdr.SizeOfCode,
               pimageDump->optHdr.SizeOfInitializedData, pimageDump->optHdr.SizeOfUninitializedData,
               pimageDump->optHdr.AddressOfEntryPoint);
    if (pimageDump->optHdr.AddressOfEntryPoint != 0) {
        unsigned __int64 va = pimageDump->optHdr.ImageBase + pimageDump->optHdr.AddressOfEntryPoint;
        InfoPrintf(L" (%0*I64X)", (dft == DFT_PE32PLUS) * 8 + 8, va);
        FPrintSymbolName(pds, NULL, pimageDump->optHdr.AddressOfEntryPoint);
    }
    InfoPrintf(L"\n%16X base of code\n", pimageDump->optHdr.BaseOfCode);
    if (pimageDump->optHdr.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC)
        InfoPrintf(L"%16X base of data\n", pimageDump->ulBaseOfData);
    if (pimageDump->optHdr.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC || pimageDump->optHdr.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        int isub;
        switch (pimageDump->optHdr.Subsystem) {
        case 1: isub = 1; break;
        case 2: isub = 2; break;
        case 3: isub = 3; break;
        default: isub = 0; break;
        case 7: isub = 4; break;
        case 8: isub = 5; break;
        case 9: isub = 6; break;
        case 10: isub = 7; break;
        case 11: isub = 8; break;
        case 12: isub = 9; break;
        case 13: isub = 10; break;
        case 14: isub = 11; break;
        case 16: isub = 12; break;
        }
        wchar_t szOs[30], szImg[30], szSub[30];
        _swprintf_c(szOs, 30, L"%hu.%02hu", pimageDump->optHdr.MajorOperatingSystemVersion,
                    pimageDump->optHdr.MinorOperatingSystemVersion);
        _swprintf_c(szImg, 30, L"%hu.%02hu", pimageDump->optHdr.MajorImageVersion,
                    pimageDump->optHdr.MinorImageVersion);
        _swprintf_c(szSub, 30, L"%hu.%02hu", pimageDump->optHdr.MajorSubsystemVersion,
                    pimageDump->optHdr.MinorSubsystemVersion);
        unsigned __int64 base = pimageDump->optHdr.ImageBase;
        unsigned long cbImage = pimageDump->optHdr.SizeOfImage;
        int cch = (dft == DFT_PE32PLUS) * 8 + 8;
        InfoPrintf(L"%16I64X image base (%0*I64X to %0*I64X)\n%16X section alignment\n%16X file alignment\n"
                   L"%16s operating system version\n%16s image version\n%16s subsystem version\n"
                   L"%16X Win32 version\n%16X size of image\n%16X size of headers\n%16X checksum\n"
                   L"%16hX subsystem (%s)\n%16hX DLL characteristics\n",
                   base, cch, base, cch, base + cbImage - 1, pimageDump->optHdr.SectionAlignment,
                   pimageDump->optHdr.FileAlignment, szOs, szImg, szSub, pimageDump->optHdr.Win32VersionValue,
                   cbImage, pimageDump->optHdr.SizeOfHeaders, pimageDump->optHdr.CheckSum,
                   pimageDump->optHdr.Subsystem, rgszSubsystem[isub], pimageDump->optHdr.DllCharacteristics);
        ibit = 0;
        for (unsigned long fl = pimageDump->optHdr.DllCharacteristics; fl != 0; fl >>= 1, ibit++) {
            if (fl & 1) {
                const wchar_t* sz;
                switch (1 << (ibit & 0x1f)) {
                case 0x40: sz = L"Dynamic base"; break;
                case 0x80: sz = L"Check integrity"; break;
                case 0x100: sz = L"NX compatible"; break;
                case 0x200: sz = L"Isolation disabled"; break;
                case 0x400: sz = L"No structured exception handler"; break;
                case 0x800: sz = L"Do not bind"; break;
                case 0x2000: sz = L"WDM Driver"; break;
                case 0x8000: sz = L"Terminal Server Aware"; break;
                default: sz = L"RESERVED - UNKNOWN"; break;
                }
                InfoPrintf(L"                   %s\n", sz);
            }
        }
        InfoPrintf(L"%16I64X size of stack reserve\n%16I64X size of stack commit\n%16I64X size of heap reserve\n"
                   L"%16I64X size of heap commit\n%16X loader flags\n",
                   pimageDump->optHdr.SizeOfStackReserve, pimageDump->optHdr.SizeOfStackCommit,
                   pimageDump->optHdr.SizeOfHeapReserve, pimageDump->optHdr.SizeOfHeapCommit,
                   pimageDump->optHdr.LoaderFlags);
        ibit = 0;
        for (unsigned long fl = pimageDump->optHdr.LoaderFlags; fl != 0; fl >>= 1, ibit++) {
            if (fl & 1) {
                const wchar_t* sz = L"RESERVED - UNKNOWN";
                if ((1 << (ibit & 0x1f)) == 0x1000000)
                    sz = L"Global subsections apply across TS sessions";
                InfoPrintf(L"                   %s\n", sz);
            }
        }
        InfoPrintf(L"%16X number of directories\n", pimageDump->optHdr.NumberOfRvaAndSizes);
        unsigned short idir = 0;
        for (unsigned long i = 0; i < pimageDump->optHdr.NumberOfRvaAndSizes; i = ++idir) {
            const wchar_t* sz = idir < 0xf ? rgszDirectory[i] : L"Reserved";
            InfoPrintf(L"%16X [%8X] RVA [size] of %s Directory\n", pimageDump->optHdr.DataDirectory[i].VirtualAddress,
                       pimageDump->optHdr.DataDirectory[i].Size, sz);
        }
    }
    InfoPutc(L'\n');
}

// @ 0x0043dae0 regs: eax = pds, edx = cch, ebx, esi
void LoadStrings(DUMPSTATE* pds, const wchar_t* szFile, unsigned long cbSym)
{
    if (!fStringsLoaded) {
        szStringTable = ReadStringTable(FileReadHandle, szFile, pds->cSyms * cbSym + pds->ibSymTab + MemberSeekBase, &cbStringTable);
        fStringsLoaded = true;
    }
}

// @ 0x0043db40 regs: ebx = psh
void DumpSectionHeader(const DUMPSTATE* pds, int isec, IMAGE_SECTION_HEADER* psh)
{
    InfoPrintf(L"\nSECTION HEADER #%X\n%8.8S name", isec, psh->Name);
    if (psh->Name[0] == '/') {
        const char* szLong = SzObjSectionName((const char*)psh->Name, szStringTable);
        InfoPrintf(L" (%S)", szLong);
    }
    const wchar_t* szSize;
    if (dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT)
        szSize = L"physical address";
    else
        szSize = L"virtual size";
    InfoPrintf(L"\n%8X %s\n%8X virtual address", psh->Misc.VirtualSize, szSize, psh->VirtualAddress);
    if (dft == DFT_PE32) {
        unsigned __int64 va = pimageDump->optHdr.ImageBase + psh->VirtualAddress;
        InfoPrintf(L" (%08I64X to %08I64X)", va, va + psh->Misc.VirtualSize - 1);
    } else if (dft == DFT_PE32PLUS) {
        unsigned __int64 va = pimageDump->optHdr.ImageBase + psh->VirtualAddress;
        InfoPrintf(L" (%016I64X to %016I64X)", va, va + psh->Misc.VirtualSize - 1);
    }
    InfoPrintf(L"\n%8X size of raw data\n%8X file pointer to raw data", psh->SizeOfRawData, psh->PointerToRawData);
    if (psh->SizeOfRawData != 0 && psh->PointerToRawData != 0)
        InfoPrintf(L" (%08X to %08X)", psh->PointerToRawData, psh->PointerToRawData + psh->SizeOfRawData - 1);
    InfoPrintf(L"\n%8X file pointer to relocation table\n%8X file pointer to line numbers\n"
               L"%8hX number of relocations\n%8hX number of line numbers\n%8X flags\n",
               psh->PointerToRelocations, psh->PointerToLinenumbers, psh->NumberOfRelocations,
               psh->NumberOfLinenumbers, psh->Characteristics);
    unsigned long flags = psh->Characteristics;
    unsigned short wRwx = 0;
    if (dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT)
        flags &= 0xff0fffff;
    unsigned char ibit = 0;
    for (; flags != 0; flags >>= 1, ibit++) {
        if (!(flags & 1))
            continue;
        unsigned long bit = (flags & 1) << (ibit & 0x1f);
        const wchar_t* sz;
        switch (bit) {
        case 0x00000008: sz = L"No Pad"; break;
        case 0x00000020: sz = L"Code"; break;
        case 0x00000040: sz = L"Initialized Data"; break;
        case 0x00000080: sz = L"Uninitialized Data"; break;
        case 0x00000100: sz = L"Other"; break;
        case 0x00000200: sz = L"Info"; break;
        case 0x00000800: sz = L"Remove"; break;
        case 0x00001000: sz = L"COMDAT"; break;
        case 0x00004000: sz = L"No Defer Spec Exc"; break;
        case 0x00008000: sz = L"Short (GP Relative)"; break;
        case 0x00020000:
            if (pds->wMachine == 0x1c2)
                sz = L"Thumb instructions";
            else if (pds->wMachine == 0x266 || pds->wMachine == 0x466)
                sz = L"MIPS16 instructions";
            else
                sz = L"Purgeable";
            break;
        case 0x00040000: sz = L"Locked"; break;
        case 0x00080000: sz = L"Preload"; break;
        case 0x01000000: sz = L"Extended relocations"; break;
        case 0x02000000: sz = L"Discardable"; break;
        case 0x04000000: sz = L"Not Cached"; break;
        case 0x08000000: sz = L"Not Paged"; break;
        case 0x10000000: sz = L"Shared"; break;
        case 0x20000000: wRwx |= 1; continue;
        case 0x40000000: wRwx |= 2; continue;
        case 0x80000000: wRwx |= 4; continue;
        default: sz = L"RESERVED - UNKNOWN"; break;
        }
        InfoPrintf(L"         %s", sz);
        if (bit == 0x1000 && FDftObject()) {
            unsigned long isym = 0;
            for (; isym < pds->cSyms;) {
                IMAGE_SYMBOL_EX* psym = &pds->rgsym[isym];
                if (psym->SectionNumber == isec &&
                    (psym->StorageClass == IMAGE_SYM_CLASS_EXTERNAL ||
                     (psym->StorageClass == IMAGE_SYM_CLASS_STATIC &&
                      (psym->NumberOfAuxSymbols == 0 || (psym->Type & 0x30) == 0x20)))) {
                    const char* pszName;
                    if (psym->N.Name.Short == 0) {
                        pszName = (const char*)(psym->N.Name.Long + szStringTable);
                    } else {
                        ((unsigned long*)&ShortName)[0] = psym->N.Name.Short;
                        ((unsigned long*)&ShortName)[1] = psym->N.Name.Long;
                        ((unsigned char*)&ShortName)[8] = 0;
                        pszName = (const char*)&ShortName;
                    }
                    wchar_t* szOut = SzOutputSymbolName(pszName, true);
                    InfoPrintf(L"; sym= %s", szOut);
                    HeapFree(Heap::hheap, 0, szOut);
                    goto LNewline;
                }
                isym += 1 + pds->rgsym[isym].NumberOfAuxSymbols;
            }
            InfoPuts(L" (no symbol)");
        }
    LNewline:
        InfoPutc(L'\n');
    }
    if (dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT) {
        const wchar_t* sz;
        switch (psh->Characteristics & 0xf00000) {
        case 0x100000: sz = L"1 byte align"; break;
        case 0x200000: sz = L"2 byte align"; break;
        case 0x300000: sz = L"4 byte align"; break;
        case 0x400000: sz = L"8 byte align"; break;
        case 0x500000: sz = L"16 byte align"; break;
        case 0x600000: sz = L"32 byte align"; break;
        case 0x700000: sz = L"64 byte align"; break;
        case 0x800000: sz = L"128 byte align"; break;
        case 0x900000: sz = L"256 byte align"; break;
        case 0xa00000: sz = L"512 byte align"; break;
        case 0xb00000: sz = L"1024 byte align"; break;
        case 0xc00000: sz = L"2048 byte align"; break;
        case 0xd00000: sz = L"4096 byte align"; break;
        case 0xe00000: sz = L"8192 byte align"; break;
        default: sz = L"(no align specified)"; break;
        }
        InfoPrintf(L"         %s\n", sz);
    }
    if (wRwx != 0) {
        const wchar_t* sz = NULL;
        switch (wRwx) {
        case 1: sz = L"Execute Only"; break;
        case 2: sz = L"Read Only"; break;
        case 3: sz = L"Execute Read"; break;
        case 4: sz = L"Write Only"; break;
        case 5: sz = L"Execute Write"; break;
        case 6: sz = L"Read Write"; break;
        case 7: sz = L"Execute Read Write"; break;
        }
        InfoPrintf(L"         %s\n", sz);
    }
}

// @ 0x0043e280
int __cdecl cmpPfixupPfixupRva(const void* pv1, const void* pv2)
{
    const FIXUP* p1 = (const FIXUP*)pv1;
    const FIXUP* p2 = (const FIXUP*)pv2;
    if (p1->rva < p2->rva)
        return -1;
    return p2->rva < p1->rva;
}

// @ 0x0043e2a0
int __cdecl ComparePsym(const void* pv1, const void* pv2)
{
    const IMAGE_SYMBOL_EX* ps1 = *(IMAGE_SYMBOL_EX* const*)pv1;
    const IMAGE_SYMBOL_EX* ps2 = *(IMAGE_SYMBOL_EX* const*)pv2;
    if (ps1->Value < ps2->Value)
        return -1;
    if (ps1->Value <= ps2->Value) {
        bool fExt2 = ps2->StorageClass == IMAGE_SYM_CLASS_EXTERNAL;
        if (ps1->StorageClass == IMAGE_SYM_CLASS_EXTERNAL) {
            if (!fExt2)
                return -1;
        } else if (fExt2) {
            return 1;
        }
        return 0;
    }
    return 1;
}

// @ 0x0043e2f0 regs: esi = pds
void BuildDumpSymbolTable(DUMPSTATE* pds, int isec, unsigned __int64 va)
{
    pds->cpsym = 0;
    if (dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT)
        va = 0;
    pds->vaBase = va;
    if (pds->psymsrc != NULL || pds->rgsym == NULL) {
        pds->rgpsym = NULL;
        return;
    }
    unsigned long csym = pds->cSyms;
    if (csym > 0x3ffffffe || (pds->rgpsym = (IMAGE_SYMBOL_EX**)HeapAlloc(Heap::hheap, 0, csym * 4)) == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    for (unsigned long isym = 0; isym < csym;) {
        if (dft == DFT_PE32 || dft == DFT_PE32PLUS || pds->rgsym[isym].SectionNumber == isec) {
            IMAGE_SYMBOL_EX* psym = &pds->rgsym[isym];
            switch (psym->StorageClass) {
            case IMAGE_SYM_CLASS_EXTERNAL:
            case IMAGE_SYM_CLASS_FUNCTION:
            case 0x69:
                pds->rgpsym[pds->cpsym++] = psym;
                break;
            case IMAGE_SYM_CLASS_STATIC:
                if (psym->NumberOfAuxSymbols == 0 || (psym->Type & 0x30) == 0x20)
                    pds->rgpsym[pds->cpsym++] = psym;
                break;
            }
        }
        isym += 1 + pds->rgsym[isym].NumberOfAuxSymbols;
    }
    qsort(pds->rgpsym, pds->cpsym, sizeof(IMAGE_SYMBOL_EX*), ComparePsym);
    IMAGE_SYMBOL_EX** rgpsymNew;
    if (pds->rgpsym == NULL) {
        rgpsymNew = (IMAGE_SYMBOL_EX**)HeapAlloc(Heap::hheap, 0, pds->cpsym * 4);
        if (rgpsymNew == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else {
        rgpsymNew = (IMAGE_SYMBOL_EX**)HeapReAlloc(Heap::hheap, 0, pds->rgpsym, pds->cpsym * 4);
        if (rgpsymNew == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    }
    pds->rgpsym = rgpsymNew;
}

// @ 0x0043e500 regs: eax = pds, ebx = pdisp
IMAGE_SYMBOL_EX* PsymDisasmLookup(const DUMPSTATE* pds, unsigned __int64 va, bool fExact, unsigned __int64* pdisp)
{
    unsigned long rva = (unsigned long)va - (unsigned long)pds->vaBase;
    if (dft != DFT_COFF_OBJECT) {
        rva = RvaMapToSrc(pds, rva);
        if (rva == 0)
            return NULL;
    }
    IMAGE_SYMBOL_EX** ppsymLo = pds->rgpsym;
    unsigned long n = pds->cpsym;
    IMAGE_SYMBOL_EX** ppsymHi = ppsymLo + n;
    while (ppsymLo < ppsymHi) {
        unsigned long half = n >> 1;
        unsigned long imid = half;
        if ((n & 1) == 0)
            imid = half - 1;
        IMAGE_SYMBOL_EX** ppsymMid = ppsymLo + imid;
        if (rva == (*ppsymMid)->Value) {
            if (pdisp != NULL)
                *pdisp = 0;
            while (ppsymLo < ppsymMid && ppsymMid[-1]->Value == rva)
                ppsymMid--;
            return *ppsymMid;
        }
        if (rva < (*ppsymMid)->Value) {
            ppsymHi = ppsymMid;
            if ((n & 1) == 0)
                half--;
        } else {
            ppsymLo = ppsymMid + 1;
        }
        n = half;
    }
    return NULL;
}

// @ 0x0043e5e0 regs: edx = psh
bool FDisasmSection(DUMPSTATE* pds, unsigned short wMachine, IMAGE_SECTION_HEADER* psh, int nSeg,
                    unsigned __int64 vaBase, const unsigned char* pb, unsigned long cb)
{
    bool f16 = false;
    bool fObj = dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT;
    if (fObj)
        vaBase = 0;
    unsigned __int64 va = vaBase + psh->VirtualAddress;
    unsigned long cbSkip = 0;
    if (!fObj) {
        if (va < pimageDump->ullRangeStart)
            cbSkip = (unsigned long)(pimageDump->ullRangeStart - va);
        if (va + cb > pimageDump->ullRangeEnd)
            cb = (unsigned long)(pimageDump->ullRangeEnd - va) + 1;
    }
    switch (wMachine) {
    case 0x14c:
        if (psh->Characteristics & 0x20000) {
            va = (unsigned __int64)(__int64)nSeg << 16;
            f16 = true;
        }
        break;
    case 0x1c2:
    case 0x266:
    case 0x466:
        if (fObj && (psh->Characteristics & 0x20000))
            f16 = true;
        break;
    }
    if (dft != DFT_PE32 && dft != DFT_PE32PLUS)
        BuildDumpSymbolTable(pds, nSeg, vaBase);
    bool fRet = FDisasmBuffer(pds, wMachine, f16, nSeg, va, pb, cbSkip, cb, pimageDump->disasmBytes);
    if (dft != DFT_PE32 && dft != DFT_PE32PLUS) {
        HeapFree(Heap::hheap, 0, pds->rgpsym);
        pds->cpsym = 0;
    }
    return fRet;
}

// @ 0x0043e770
void DumpNamePsym(const wchar_t* szFmt, IMAGE_SYMBOL_EX* psym)
{
    char szShort[12];
    const char* pszName;
    if (psym->N.Name.Short == 0) {
        pszName = (const char*)(psym->N.Name.Long + szStringTable);
    } else {
        *(unsigned long*)&szShort[0] = psym->N.Name.Short;
        *(unsigned long*)&szShort[4] = psym->N.Name.Long;
        szShort[8] = 0;
        pszName = szShort;
    }
    wchar_t* szOut = SzOutputSymbolName(pszName, false);
    InfoPrintf(szFmt, szOut);
    HeapFree(Heap::hheap, 0, szOut);
}

// @ 0x0043e7f0 regs: ecx = pds, eax = rva
bool FLsnIbFromRva(const DUMPSTATE* pds, unsigned long rva, unsigned short* plsn, unsigned long* pib)
{
    unsigned long ibSrc = RvaMapToSrc(pds, rva);
    if (ibSrc == 0)
        return false;
    unsigned short lsn = 0;
    if (pds->cLsn != 0) {
        unsigned long i = 0;
        do {
            if (ibSrc < pds->rgibLsn[i])
                break;
            lsn++;
            i = lsn;
        } while (i < pds->cLsn);
        if (lsn != 0) {
            *plsn = lsn;
            *pib = ibSrc - pds->rgibLsn[lsn - 1];
            return true;
        }
    }
    return false;
}

// @ 0x0043e850 regs: ecx = pds
unsigned long RvaMapToSrc(const DUMPSTATE* pds, unsigned long rva)
{
    unsigned long n = pds->cOmap;
    if (n == 0)
        return rva;
    const OMAP* pomapBase = pds->rgomap;
    const OMAP* pomapHi = pomapBase + n;
    const OMAP* pomapLo = pomapBase;
    while (pomapLo < pomapHi) {
        unsigned long half = n >> 1;
        unsigned long imid = half;
        if ((n & 1) == 0)
            imid = half - 1;
        const OMAP* pomapMid = pomapLo + imid;
        if (rva == pomapMid->rva)
            return pomapMid->rvaTo;
        if (rva < pomapMid->rva) {
            pomapHi = pomapMid;
            if ((n & 1) == 0)
                half--;
        } else {
            pomapLo = pomapMid + 1;
        }
        n = half;
    }
    if (pomapLo != pomapBase && pomapLo[-1].rvaTo != 0)
        return rva + (pomapLo[-1].rvaTo - pomapLo[-1].rva);
    return 0;
}

// @ 0x0043e8e0 regs: ecx = pds, eax = rva
bool FPrintSymbolName(const DUMPSTATE* pds, const wchar_t* szPrefix, unsigned long rva)
{
    IMAGE_SYMBOL_EX* psym;
    if (pds->psymsrc == NULL) {
        if (pds->cpsym == 0) {
            IMAGE_SYMBOL_EX* rgsym = pds->rgsym;
            if (rgsym != NULL && dft != DFT_COFF_OBJECT && dft != DFT_EXT_COFF_OBJECT) {
                unsigned long isym = 0;
                while (isym < pds->cSyms) {
                    psym = &rgsym[isym];
                    if (psym->Value == rva &&
                        (psym->StorageClass == IMAGE_SYM_CLASS_EXTERNAL || psym->StorageClass == IMAGE_SYM_CLASS_STATIC) &&
                        (psym->Type & 0x30) == 0x20)
                        goto LFound;
                    isym += 1 + psym->NumberOfAuxSymbols;
                }
            }
        } else {
            unsigned __int64 disp;
            psym = PsymDisasmLookup(pds, rva + pds->vaBase, true, &disp);
            if (psym != NULL && disp == 0) {
            LFound:
                InfoPrintf(szPrefix);
                DumpNamePsym(L"%s", psym);
                return true;
            }
        }
    } else {
        unsigned short lsn;
        unsigned long ib;
        if (FLsnIbFromRva(pds, rva, &lsn, &ib)) {
            long disp;
            PUBSYM* ppub = pds->psymsrc->PsymByAddr(lsn, ib, &disp);
            if (ppub != NULL && ppub->rectyp == 0x110e && ppub->seg == lsn && disp == 0) {
                wchar_t* szName = SzOutputSymbolName((const char*)ppub->name, false);
                InfoPrintf(L"%s%s", szPrefix, szName);
                FreePv(szName);
                return true;
            }
        }
    }
    return false;
}

// @ 0x0043ea30 regs: ecx = pds, eax = rva, edi = sz
bool FIsSymbolName(const DUMPSTATE* pds, unsigned long rva, const char* sz)
{
    if (pds->psymsrc == NULL) {
        if (pds->cpsym != 0) {
            unsigned __int64 disp;
            IMAGE_SYMBOL_EX* psym = PsymDisasmLookup(pds, rva + pds->vaBase, true, &disp);
            if (psym != NULL && disp == 0) {
                const char* pszName;
                if (psym->N.Name.Short == 0) {
                    pszName = (const char*)(psym->N.Name.Long + szStringTable);
                } else {
                    ((unsigned long*)&ShortName)[0] = psym->N.Name.Short;
                    ((unsigned long*)&ShortName)[1] = psym->N.Name.Long;
                    ((unsigned char*)&ShortName)[8] = 0;
                    pszName = (const char*)&ShortName;
                }
                return strcmp(pszName, sz) == 0;
            }
        }
    } else {
        unsigned short lsn;
        unsigned long ib;
        if (FLsnIbFromRva(pds, rva, &lsn, &ib)) {
            long disp;
            PUBSYM* ppub = pds->psymsrc->PsymByAddr(lsn, ib, &disp);
            if (ppub != NULL && ppub->rectyp == 0x110e && ppub->seg == lsn && disp == 0)
                return strcmp((const char*)ppub->name, sz) == 0;
        }
    }
    return false;
}

// @ 0x0043eb80 regs: eax = rva, edx = &sh
bool FWithinSection(const IMAGE_SECTION_HEADER& sh, unsigned long rva)
{
    if (rva != 0 && sh.VirtualAddress <= rva)
        return rva - sh.VirtualAddress < sh.SizeOfRawData;
    return false;
}

// @ 0x0043eba0 regs: eax = cb, ecx = pb
void DumpRawData(DUMPSTATE* pds, unsigned __int64 va, const unsigned char* pb, unsigned long cb)
{
    if (dft != DFT_COFF_OBJECT && dft != DFT_EXT_COFF_OBJECT) {
        if (va < pimageDump->ullRangeStart) {
            unsigned long cbSkip = (unsigned long)(pimageDump->ullRangeStart - va);
            pb += cbSkip;
            cb -= cbSkip;
            va = pimageDump->ullRangeStart;
        }
        if (va + cb > pimageDump->ullRangeEnd)
            cb = (unsigned long)(pimageDump->ullRangeEnd - va) + 1;
    }
    short cPerLine = pimageDump->cRawPerLine;
    int fmt = pimageDump->rawFormat;
    bool fNoAscii = cPerLine != 0;
    int cchExtra = (dft == DFT_PE32PLUS) * 8;
    unsigned long cchPad = 0;
    if (!fNoAscii) {
        switch (fmt) {
        case 0: cchPad = cchExtra + 0x3d; cPerLine = 16; break;
        case 1: cchPad = cchExtra + 0x35; cPerLine = 8; break;
        case 2: cchPad = cchExtra + 0x31; cPerLine = 4; break;
        case 3: cchPad = cchExtra + 0x30; cPerLine = 2; break;
        case 4:
        case 5: cPerLine = 1; fNoAscii = true; break;
        }
    }
    const unsigned char* pbEnd = pb + cb;
    unsigned long ibLine = 0;
    const unsigned char* pbLine = pb;
    while (pbLine < pbEnd) {
        unsigned long cchPrinted = InfoPrintf(L"  %0*I64X: ", cchExtra + 8, va + ibLine);
        const unsigned char* pbCur = pbLine;
        for (short i = cPerLine; i != 0 && pbCur < pbEnd; i--) {
            switch (fmt) {
            case 0:
                cchPrinted += InfoPrintf(L"%02X ", *pbCur);
                pbCur += 1;
                ibLine += 1;
                break;
            case 1:
                cchPrinted += InfoPrintf(L"%04hX ", *(unsigned short*)pbCur);
                pbCur += 2;
                ibLine += 2;
                if (pbEnd < pbCur + 0) {
                    fmt = 0;
                    cPerLine = 16;
                }
                break;
            case 2:
                cchPrinted += InfoPrintf(L"%08X ", *(unsigned long*)pbCur);
                pbCur += 4;
                ibLine += 4;
                if (pbEnd < pbCur) {
                    fmt = 0;
                    cPerLine = 16;
                }
                break;
            case 3:
                cchPrinted += InfoPrintf(L"%016I64X ", *(unsigned __int64*)pbCur);
                pbCur += 8;
                ibLine += 8;
                if (pbEnd < pbCur) {
                    fmt = 0;
                    cPerLine = 16;
                }
                break;
            case 4:
                cchPrinted += InfoPrintf(L"%08X", *(unsigned long*)pbCur);
                FPrintSymbolName(pds, L" ", *(unsigned long*)pbCur);
                pbCur += 4;
                ibLine += 4;
                if (pbEnd < pbCur) {
                    fmt = 0;
                    cPerLine = 16;
                }
                break;
            case 5: {
                unsigned __int64 vaTarget;
                if (dft == DFT_PE32PLUS) {
                    vaTarget = *(unsigned __int64*)pbCur;
                    pbCur += 8;
                    ibLine += 8;
                } else {
                    vaTarget = *(unsigned long*)pbCur;
                    pbCur += 4;
                    ibLine += 4;
                }
                if (pbEnd < pbCur) {
                    cPerLine = 16;
                    fmt = 0;
                }
                InfoPrintf(L"%0*I64X", cchExtra + 8, vaTarget);
                if (vaTarget >= pds->vaBase && vaTarget < pds->vaBase + pimageDump->optHdr.SizeOfImage)
                    FPrintSymbolName(pds, L" ", (unsigned long)(vaTarget - pds->vaBase));
                break;
            }
            }
        }
        if (!fNoAscii) {
            if (cchPrinted < cchPad) {
                for (unsigned long n = cchPad - cchPrinted; n != 0; n--)
                    InfoPutc(L' ');
            }
            for (unsigned long n = 0; n < 0x10 && pbLine != pbEnd; n++) {
                unsigned long ch = *pbLine++;
                if (ch == 9 || !iswprint((unsigned short)ch))
                    ch = L'.';
                InfoPrintf(L"%c", ch);
            }
        }
        pbLine = pbCur;
        InfoPutc(L'\n');
    }
}

// @ 0x0043f070 regs: eax = cb, ecx = ib
void DumpFpoData(const DUMPSTATE* pds, unsigned long cb, unsigned long ib, unsigned long ibRva)
{
    FileSeek(FileReadHandle, ib, SEEK_SET);
    unsigned long cfpo = cb >> 4;
    InfoPrintf(L"\nFPO Data (%d)\n", cfpo);
    FPO_DATA* rgfpo = (FPO_DATA*)PvAllocInl(cb + 0x10);
    FileRead(FileReadHandle, rgfpo, cb);
    InfoPuts(L"                                             Use Has  Frame\n"
             L" RVA      Proc Size   Locals  Regs   Prolog  BP  SEH  Type   Params\n");
    for (unsigned long i = 0; i < cfpo; i++) {
        const FPO_DATA* pfpo = &rgfpo[i];
        InfoPrintf(L" %08X  %8u %8u     %1d %8u   %c   %c   %4s     %4u", pfpo->ulOffStart, pfpo->cbProcSize,
                   pfpo->cdwLocals * 4, pfpo->cbRegs, pfpo->cbProlog, pfpo->fUseBP ? L'Y' : L'N',
                   pfpo->fHasSEH ? L'Y' : L'N', rgszFpoFrame[pfpo->cbFrame], pfpo->cdwParams * 4);
        FPrintSymbolName(pds, L" ", pfpo->ulOffStart);
        InfoPutc(L'\n');
    }
    HeapFree(Heap::hheap, 0, rgfpo);
}

// @ 0x0043f270 regs: eax = cb, ecx = ib
void DumpOmap(const DUMPSTATE* pds, unsigned long cb, unsigned long ib, bool fTo, unsigned long ulUnused)
{
    OMAP* rgomap = (OMAP*)PvAllocInl(cb);
    FileSeek(FileReadHandle, ib, SEEK_SET);
    FileRead(FileReadHandle, rgomap, cb);
    unsigned long comap = cb >> 3;
    InfoPrintf(L"\nOMAP Data (%s_SRC) - (%u):\n\n  Rva        RvaTo      Symbol\n"
               L"  --------   --------   --------\n",
               fTo ? L"TO" : L"FROM", comap);
    for (unsigned long i = 0; i < comap; i++) {
        InfoPrintf(L"  %08X   %08X", rgomap[i].rva, rgomap[i].rvaTo);
        unsigned long rva = fTo ? rgomap[i].rva : rgomap[i].rvaTo;
        if (rva != 0)
            FPrintSymbolName(pds, L" ", rva);
        InfoPutc(L'\n');
    }
    HeapFree(Heap::hheap, 0, rgomap);
}

// @ 0x0043f400 regs: eax = cb, ecx = ib
void DumpFixup(const DUMPSTATE* pds, unsigned long cb, unsigned long ib, unsigned long ulUnused)
{
    XFIXUP* rgxf = (XFIXUP*)PvAllocInl(cb);
    FileSeek(FileReadHandle, ib, SEEK_SET);
    FileRead(FileReadHandle, rgxf, cb);
    InfoPrintf(L"\nFixup Data (%d):\n\n", cb / sizeof(XFIXUP));
    InfoPuts(L"  Type        Rva        RvaTarget  Symbol\n  ----  ----  --------   --------   --------\n");
    for (unsigned long i = 0; i < (cb == 0 ? 0 : (cb - 1) / sizeof(XFIXUP) + 1); i++) {
        InfoPrintf(L"  %04X  %04X  %08X   %08X", rgxf[i].wType, rgxf[i].wUnused, rgxf[i].rva,
                   rgxf[i].rvaTarget);
        if (rgxf[i].rvaTarget != 0)
            FPrintSymbolName(pds, L" ", rgxf[i].rvaTarget);
        InfoPutc(L'\n');
    }
    HeapFree(Heap::hheap, 0, rgxf);
}

// @ 0x0043f5c0 regs: eax = psh, ebx = pds
void DumpDebugData(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh, unsigned long ulUnused)
{
    long ib = pds->ddDebug.VirtualAddress - psh->VirtualAddress + psh->PointerToRawData + MemberSeekBase;
    unsigned long cdir = pds->ddDebug.Size / sizeof(IMAGE_DEBUG_DIRECTORY);
    if (dft == DFT_PE32) {
        unsigned long sig = 0;
        FileSeek(FileReadHandle, ib, SEEK_SET);
        FileRead(FileReadHandle, &sig, 4);
        if (sig == 0x3030424e || sig == 0x3430424e)   // 'NB00', 'NB04'
            return;
    }
    while (cdir != 0) {
        cdir--;
        IMAGE_DEBUG_DIRECTORY dbg;
        FileSeek(FileReadHandle, ib, SEEK_SET);
        FileRead(FileReadHandle, &dbg, sizeof(dbg));
        if (dbg.Type == 0)
            return;
        switch (dbg.Type) {
        case IMAGE_DEBUG_TYPE_FPO:
            if (pimageDump->fDumpFpo)
                DumpFpoData(pds, dbg.SizeOfData, dbg.PointerToRawData, dbg.AddressOfRawData);
            break;
        case IMAGE_DEBUG_TYPE_FIXUP:
            if (pimageDump->fDumpFixup)
                DumpFixup(pds, dbg.SizeOfData, dbg.PointerToRawData, dbg.AddressOfRawData);
            break;
        case IMAGE_DEBUG_TYPE_OMAP_TO_SRC:
            if (pimageDump->fDumpOmapT)
                DumpOmap(pds, dbg.SizeOfData, dbg.PointerToRawData, true, dbg.AddressOfRawData);
            break;
        case IMAGE_DEBUG_TYPE_OMAP_FROM_SRC:
            if (pimageDump->fDumpOmapF)
                DumpOmap(pds, dbg.SizeOfData, dbg.PointerToRawData, false, dbg.AddressOfRawData);
            break;
        }
        ib += sizeof(IMAGE_DEBUG_DIRECTORY);
    }
}

// @ 0x0043f850 regs: ecx = pdbg
void DumpDebugDirectory(IMAGE_DEBUG_DIRECTORY* pdbg)
{
    szPhase = L"DumpDebugDirectory";
    InfoPrintf(L"    %08X ", pdbg->TimeDateStamp);
    switch (pdbg->Type) {
    case IMAGE_DEBUG_TYPE_COFF: InfoPuts(L"coff   "); break;
    case IMAGE_DEBUG_TYPE_CODEVIEW: InfoPuts(L"cv     "); break;
    case IMAGE_DEBUG_TYPE_FPO: InfoPuts(L"fpo    "); break;
    case IMAGE_DEBUG_TYPE_MISC: InfoPuts(L"misc   "); break;
    case IMAGE_DEBUG_TYPE_EXCEPTION: InfoPuts(L"pdata  "); break;
    case IMAGE_DEBUG_TYPE_FIXUP: InfoPuts(L"fixup  "); break;
    case IMAGE_DEBUG_TYPE_OMAP_TO_SRC: InfoPuts(L"-> src "); break;
    case IMAGE_DEBUG_TYPE_OMAP_FROM_SRC: InfoPuts(L"src -> "); break;
    default: InfoPrintf(L"(%4X) ", pdbg->Type);
    }
    InfoPrintf(L"%8X %08X %8X", pdbg->SizeOfData, pdbg->AddressOfRawData, pdbg->PointerToRawData);
    long ibSave = FileTell(FileReadHandle);
    unsigned long cbData = pdbg->SizeOfData;
    FileSeek(FileReadHandle, pdbg->PointerToRawData, SEEK_SET);
    if (pdbg->Type == IMAGE_DEBUG_TYPE_MISC) {
        unsigned char* pbMisc = (unsigned char*)PvAllocInl(cbData);
        FileRead(FileReadHandle, pbMisc, cbData);
        IMAGE_DEBUG_MISC* pmisc = (IMAGE_DEBUG_MISC*)pbMisc;
        unsigned long cbLeft = cbData;
        do {
            if (pmisc->Length < 0xc)
                break;
            if (pmisc->DataType == IMAGE_DEBUG_MISC_EXENAME) {
                InfoPrintf(L"    Image Name: %S", pmisc->Data);
                break;
            }
            cbLeft -= pmisc->Length;
            pmisc = (IMAGE_DEBUG_MISC*)((unsigned char*)pmisc + pmisc->Length);
        } while (cbLeft != 0);
        HeapFree(Heap::hheap, 0, pbMisc);
    }
    if (pdbg->Type == IMAGE_DEBUG_TYPE_CODEVIEW) {
        unsigned long sig = 0;
        FileRead(FileReadHandle, &sig, 4);
        InfoPrintf(L"    Format: %4.4S", &sig);
        if (sig == 0x3031424e) {   // 'NB10'
            if (cbData > 0x10) {
                struct { unsigned long ibOffset, sig, age; } nb10;
                FileRead(FileReadHandle, &nb10, sizeof(nb10));
                char* szPdb = (char*)PvAllocInl(cbData - 0xf);
                FileRead(FileReadHandle, szPdb, cbData - 0x10);
                szPdb[cbData - 0x10] = 0;
                InfoPrintf(L", %08X, %u, %S", nb10.sig, nb10.age, szPdb);
                HeapFree(Heap::hheap, 0, szPdb);
            }
        } else if (sig == 0x53445352 && cbData > 0x18) {   // 'RSDS'
            struct { GUID guid; unsigned long age; } rsds;
            FileRead(FileReadHandle, &rsds, sizeof(rsds));
            wchar_t szGuid[42];
            StringFromGUID2(rsds.guid, szGuid, 0x27);
            char* szPdb = (char*)PvAllocInl(cbData - 0x17);
            FileRead(FileReadHandle, szPdb, cbData - 0x18);
            szPdb[cbData - 0x18] = 0;
            wchar_t* wszPdb = WszDupUtf8(szPdb);
            InfoPrintf(L", %s, %u, %s", szGuid, rsds.age, wszPdb);
            HeapFree(Heap::hheap, 0, szPdb);
            HeapFree(Heap::hheap, 0, wszPdb);
        }
    }
    if (pdbg->Type == 10) {
        bool fFirst = true;
        for (; cbData > 3; cbData -= 4) {
            if (fFirst) {
                fFirst = false;
                InfoPrintf(L"   ");
            } else {
                InfoPutc(L',');
            }
            unsigned long dw;
            FileRead(FileReadHandle, &dw, 4);
            InfoPrintf(L" %08X", dw);
        }
    }
    FileSeek(FileReadHandle, ibSave, SEEK_SET);
    InfoPutc(L'\n');
}

// @ 0x0043fd80 regs: eax = psh, ecx = pds
void DumpDebugDirectories(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    long ib = pds->ddDebug.VirtualAddress - psh->VirtualAddress + psh->PointerToRawData + MemberSeekBase;
    unsigned long cdir = pds->ddDebug.Size / sizeof(IMAGE_DEBUG_DIRECTORY);
    szPhase = L"DumpDebugDirectories";
    if (dft == DFT_PE32) {
        unsigned long sig = 0;
        FileSeek(FileReadHandle, ib, SEEK_SET);
        FileRead(FileReadHandle, &sig, 4);
        if (sig == 0x3030424e || sig == 0x3430424e)   // 'NB00', 'NB04'
            return;
    }
    InfoPrintf(L"\n  Debug Directories\n\n        Time Type       Size      RVA  Pointer\n"
               L"    -------- ------ -------- -------- --------\n");
    FileSeek(FileReadHandle, ib, SEEK_SET);
    while (cdir != 0) {
        cdir--;
        IMAGE_DEBUG_DIRECTORY dbg;
        FileRead(FileReadHandle, &dbg, sizeof(dbg));
        DumpDebugDirectory(&dbg);
    }
}

// @ 0x0043ff70 regs: eax = cb, ecx = ib
void DumpDirectives(unsigned long cb, unsigned long ib)
{
    if (cb > 0xfffffff7)
        Fatal(NULL, LNK_OUTOFMEMORY);
    char* pch = (char*)HeapAlloc(Heap::hheap, 0, cb + 1);
    if (pch == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileSeek(FileReadHandle, ib, SEEK_SET);
    FileRead(FileReadHandle, pch, cb);
    for (unsigned long i = 0; i < cb; i++) {
        if (pch[i] == 0)
            pch[i] = ' ';
    }
    pch[cb] = 0;
    wchar_t* wsz;
    int cch;
    if (cb >= 3 && (unsigned char)pch[0] == 0xef && (unsigned char)pch[1] == 0xbb && (unsigned char)pch[2] == 0xbf) {
        cch = (int)strlen(pch + 3) + 1;
        wsz = (wchar_t*)HeapAlloc(Heap::hheap, 0, cch * 2);
        if (wsz == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (MultiByteToWideChar(CP_UTF8, 0, pch + 3, cch, wsz, cch) == 0)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    } else {
        cch = (int)strlen(pch) + 1;
        wsz = (wchar_t*)HeapAlloc(Heap::hheap, 0, cch * 2);
        if (wsz == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED, pch, cch, wsz, cch) == 0)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    }
    HeapFree(Heap::hheap, 0, pch);
    InfoPuts(L"\n   Linker Directives\n   -----------------\n");
    wchar_t* szCtx = NULL;
    for (wchar_t* szTok = wcstok_s(wsz, L" ", &szCtx); szTok != NULL; szTok = wcstok_s(NULL, L" ", &szCtx))
        InfoPrintf(L"   %s\n", szTok);
    HeapFree(Heap::hheap, 0, wsz);
}

// @ 0x004401f0 regs: eax = pds, edi = rva
IMAGE_SECTION_HEADER* PImgSectHdrFromRva(const DUMPSTATE* pds, unsigned long rva)
{
    for (unsigned long isec = 0; isec < pds->cSections; isec++) {
        IMAGE_SECTION_HEADER* psh = &pds->rgsh[isec];
        if (rva != 0 && psh->VirtualAddress <= rva && rva - psh->VirtualAddress < psh->SizeOfRawData)
            return psh;
    }
    return NULL;
}

// @ 0x00440240 regs: ebx = fo
char* SzFromFo(int fd, unsigned long fo)
{
    unsigned long cb = 0;
    char ch;
    FileSeek(fd, fo, SEEK_SET);
    do {
        FileRead(fd, &ch, 1);
        cb++;
    } while (ch != 0);
    char* sz = (char*)PvAllocInl(cb);
    FileSeek(fd, fo, SEEK_SET);
    char* pch = sz;
    do {
        FileRead(fd, &ch, 1);
        *pch++ = ch;
    } while (ch != 0);
    return sz;
}

// the name of the DLL at an RVA, read from the file ("<Invalid RVA>" when no section holds it)
static char* SzDllNameFromRva(const DUMPSTATE* pds, unsigned long rva)
{
    for (unsigned long isec = 0; isec < pds->cSections; isec++) {
        IMAGE_SECTION_HEADER* psh = &pds->rgsh[isec];
        if (rva != 0 && psh->VirtualAddress <= rva && rva - psh->VirtualAddress < psh->SizeOfRawData) {
            if (psh == NULL)
                break;
            return SzFromFo(FileReadHandle, rva - psh->VirtualAddress + psh->PointerToRawData);
        }
    }
    char* sz = (char*)PvAllocInl(14);
    strncpy(sz, "<Invalid RVA>", 14);
    return sz;
}

// @ 0x00440400 regs: eax = psh
void DumpDependencies(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    szPhase = L"DumpDependencies";
    InfoPuts(L"\n  Image has the following dependencies:\n");
    unsigned long ib = pds->ddImport.VirtualAddress - psh->VirtualAddress + psh->PointerToRawData;
    unsigned long ibNext = ib;
    for (;;) {
        ibNext += sizeof(IMAGE_IMPORT_DESCRIPTOR);
        if (cbFileDump < ibNext) {
            Warning(NULL, 0xfbe, L"IMPORTS");
            return;
        }
        IMAGE_IMPORT_DESCRIPTOR imp;
        FileSeek(FileReadHandle, ib, SEEK_SET);
        FileRead(FileReadHandle, &imp, sizeof(imp));
        ib += sizeof(IMAGE_IMPORT_DESCRIPTOR);
        if (imp.OriginalFirstThunk == 0 && imp.Name == 0 && imp.FirstThunk == 0) {
            InfoPutc(L'\n');
            return;
        }
        char* szDll = SzDllNameFromRva(pds, imp.Name);
        InfoPrintf(L"\n    %S", szDll);
        HeapFree(Heap::hheap, 0, szDll);
    }
}

// @ 0x00440680 regs: eax = psh
void DumpDelayLoadDependencies(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    szPhase = L"DumpDelayLoadDependencies";
    InfoPuts(L"\n  Image has the following delay load dependencies:\n");
    unsigned long ib = pds->ddDelayImport.VirtualAddress - psh->VirtualAddress + psh->PointerToRawData;
    unsigned long ibNext = ib;
    unsigned __int64 base = pimageDump->optHdr.ImageBase;
    for (;;) {
        ibNext += sizeof(IMAGE_DELAYLOAD_DESCRIPTOR);
        if (cbFileDump < ibNext) {
            Warning(NULL, 0xfbe, L"IMPORTS");
            return;
        }
        IMAGE_DELAYLOAD_DESCRIPTOR dly;
        FileSeek(FileReadHandle, ib, SEEK_SET);
        FileRead(FileReadHandle, &dly, sizeof(dly));
        ib += sizeof(IMAGE_DELAYLOAD_DESCRIPTOR);
        if (dly.rvaIAT == 0 && dly.rvaINT == 0 && dly.rvaHmod == 0) {
            InfoPutc(L'\n');
            return;
        }
        unsigned long rvaName = dly.rvaDLLName;
        if (!(dly.grAttrs & 1))
            rvaName -= (unsigned long)base;
        char* szDll = SzDllNameFromRva(pds, rvaName);
        InfoPrintf(L"\n    %S", szDll);
        HeapFree(Heap::hheap, 0, szDll);
    }
}

// prints the NUL-terminated ASCII string at a file offset, one "%C" per character
static void PrintSzAtFo(unsigned long fo)
{
    char ch;
    FileSeek(FileReadHandle, fo, SEEK_SET);
    for (;;) {
        FileRead(FileReadHandle, &ch, 1);
        if (ch == 0)
            break;
        InfoPrintf(L"%C", (int)ch);
    }
}

// @ 0x00440920
void DumpExports(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    unsigned long ib = pds->ddExport.VirtualAddress - psh->VirtualAddress + psh->PointerToRawData;
    szPhase = L"DumpExports";
    if (cbFileDump < ib + sizeof(IMAGE_EXPORT_DIRECTORY)) {
        Warning(NULL, 0xfbe, L"EXPORTS");
        return;
    }
    IMAGE_EXPORT_DIRECTORY exp;
    FileSeek(FileReadHandle, ib, SEEK_SET);
    FileRead(FileReadHandle, &exp, sizeof(exp));
    unsigned long ibName = exp.Name - psh->VirtualAddress + psh->PointerToRawData;
    InfoPuts(L"\n  Section contains the following exports for ");
    PrintSzAtFo(ibName);
    InfoPrintf(L"\n\n    %08X characteristics\n    %8X time date stamp", exp.Characteristics, exp.TimeDateStamp);
    __time64_t t = exp.TimeDateStamp;
    const wchar_t* szTime = _wctime64(&t);
    if (szTime == NULL)
        InfoPutc(L'\n');
    else
        InfoPrintf(L" %s", szTime);
    wchar_t szVer[30];
    _swprintf_c(szVer, 30, L"%hu.%02hu", exp.MajorVersion, exp.MinorVersion);
    InfoPrintf(L"    %8s version\n    %8u ordinal base\n    %8u number of functions\n    %8u number of names\n\n"
               L"    ordinal hint RVA      name\n\n",
               szVer, exp.Base, exp.NumberOfFunctions, exp.NumberOfNames);
    unsigned long cfunc = exp.NumberOfFunctions;
    if (cfunc == 0)
        return;
    if (cfunc >= 0x3fffffff)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long* rgrvaFunc = (unsigned long*)HeapAlloc(Heap::hheap, 0, cfunc * 4);
    if (rgrvaFunc == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long cname = exp.NumberOfNames;
    if (cname > 0x3ffffffe)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long* rgrvaName = (unsigned long*)HeapAlloc(Heap::hheap, 0, cname * 4);
    if (rgrvaName == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned short* rgord = (unsigned short*)HeapAlloc(Heap::hheap, 0, cname * 2);
    if (rgord == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileSeek(FileReadHandle, exp.AddressOfFunctions - psh->VirtualAddress + psh->PointerToRawData, SEEK_SET);
    FileRead(FileReadHandle, rgrvaFunc, cfunc * 4);
    if (cname != 0) {
        FileSeek(FileReadHandle, exp.AddressOfNames - psh->VirtualAddress + psh->PointerToRawData, SEEK_SET);
        FileRead(FileReadHandle, rgrvaName, cname * 4);
        FileSeek(FileReadHandle, exp.AddressOfNameOrdinals - psh->VirtualAddress + psh->PointerToRawData, SEEK_SET);
        FileRead(FileReadHandle, rgord, cname * 2);
    }
    unsigned long rvaExpLo = pds->ddExport.VirtualAddress;
    unsigned long rvaExpHi = pds->ddExport.Size + rvaExpLo;
    for (unsigned long iname = 0; iname < cname; iname++) {
        unsigned long ord = rgord[iname];
        unsigned long rvaFunc = rgrvaFunc[ord];
        rgrvaFunc[ord] = 0;
        InfoPrintf(L"      %5u %4X ", ord + exp.Base, iname);
        bool fForward;
        if (rvaFunc < rvaExpLo || rvaExpHi <= rvaFunc) {
            fForward = false;
            InfoPrintf(L"%08X ", rvaFunc);
        } else {
            fForward = true;
            InfoPuts(L"         ");
        }
        PrintSzAtFo(rgrvaName[iname] - psh->VirtualAddress + psh->PointerToRawData);
        if (!fForward) {
            FPrintSymbolName(pds, L" ", rvaFunc);
        } else {
            InfoPuts(L" (forwarded to ");
            PrintSzAtFo(rvaFunc - psh->VirtualAddress + psh->PointerToRawData);
            InfoPutc(L')');
        }
        InfoPutc(L'\n');
    }
    for (unsigned long ifunc = 0; ifunc < cfunc; ifunc++) {
        unsigned long rvaFunc = rgrvaFunc[ifunc];
        if (rvaFunc == 0)
            continue;
        InfoPrintf(L"      %5u      ", exp.Base + ifunc);
        bool fForward;
        if (rvaFunc < rvaExpLo || rvaExpHi <= rvaFunc) {
            fForward = false;
            InfoPrintf(L"%08X ", rvaFunc);
        } else {
            fForward = true;
            InfoPuts(L"         ");
        }
        InfoPuts(L"[NONAME]");
        if (!fForward) {
            FPrintSymbolName(pds, L" ", rvaFunc);
        } else {
            InfoPuts(L" (forwarded to ");
            PrintSzAtFo(rvaFunc - psh->VirtualAddress + psh->PointerToRawData);
            InfoPutc(L')');
        }
        InfoPutc(L'\n');
    }
    HeapFree(Heap::hheap, 0, rgrvaFunc);
    HeapFree(Heap::hheap, 0, rgrvaName);
    HeapFree(Heap::hheap, 0, rgord);
}

// @ 0x00441360 regs: ecx = rva
void DumpHintWord(const DUMPSTATE* pds, unsigned long rva)
{
    IMAGE_SECTION_HEADER* psh = PImgSectHdrFromRva(pds, rva);
    if (psh != NULL) {
        unsigned short wHint = 0;
        FileSeek(FileReadHandle, psh->PointerToRawData - psh->VirtualAddress + rva, SEEK_SET);
        FileRead(FileReadHandle, &wHint, 2);
        InfoPrintf(L"% 4hX ", wHint);
        PrintSzAtFo(psh->PointerToRawData - psh->VirtualAddress + rva + 2);
    }
    InfoPutc(L'\n');
}

// prints " <ctime>" for a time stamp, or just a newline when it can't be converted
static void PrintTimeDateStamp(unsigned long ts)
{
    __time64_t t = ts;
    const wchar_t* szTime = _wctime64(&t);
    if (szTime == NULL)
        InfoPutc(L'\n');
    else
        InfoPrintf(L" %s", szTime);
}

// @ 0x004414e0 regs: eax = psh
void DumpImports(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    szPhase = L"DumpImports";
    InfoPuts(L"\n  Section contains the following imports:\n");
    unsigned long ibDesc = pds->ddImport.VirtualAddress - psh->VirtualAddress + psh->PointerToRawData;
    for (;;) {
        unsigned long ibDescNext = ibDesc + sizeof(IMAGE_IMPORT_DESCRIPTOR);
        if (cbFileDump < ibDescNext) {
            Warning(NULL, 0xfbe, L"IMPORTS");
            return;
        }
        IMAGE_IMPORT_DESCRIPTOR imp;
        FileSeek(FileReadHandle, ibDesc, SEEK_SET);
        FileRead(FileReadHandle, &imp, sizeof(imp));
        ibDesc = ibDescNext;
        if (imp.OriginalFirstThunk == 0 && imp.Name == 0 && imp.FirstThunk == 0)
            break;

        IMAGE_SECTION_HEADER* pshInt = NULL;
        for (unsigned long isec = 0; isec < pds->cSections; isec++) {
            IMAGE_SECTION_HEADER* p = &pds->rgsh[isec];
            if (imp.OriginalFirstThunk != 0 && p->VirtualAddress <= imp.OriginalFirstThunk &&
                imp.OriginalFirstThunk - p->VirtualAddress < p->SizeOfRawData) {
                pshInt = p;
                break;
            }
        }
        IMAGE_SECTION_HEADER* pshIat = NULL;
        for (unsigned long isec = 0; isec < pds->cSections; isec++) {
            IMAGE_SECTION_HEADER* p = &pds->rgsh[isec];
            if (imp.FirstThunk != 0 && p->VirtualAddress <= imp.FirstThunk &&
                imp.FirstThunk - p->VirtualAddress < p->SizeOfRawData) {
                pshIat = p;
                break;
            }
        }
        if (pshIat == NULL)
            break;
        unsigned long ibIat = pshIat->PointerToRawData - pshIat->VirtualAddress + imp.FirstThunk;
        unsigned long ibInt;       // where the thunks are read from
        unsigned long ibBound;     // the bound IAT (0: not bound)
        unsigned __int64 vaInt;
        if (imp.OriginalFirstThunk == 0) {
            ibBound = 0;
            vaInt = 0;
            ibInt = ibIat;
        } else {
            if (pshInt == NULL)
                break;
            ibInt = pshInt->PointerToRawData - pshInt->VirtualAddress + imp.OriginalFirstThunk;
            ibBound = ibIat;
            if (imp.TimeDateStamp == 0)
                ibBound = 0;
            vaInt = (unsigned __int64)imp.OriginalFirstThunk + pimageDump->optHdr.ImageBase;
        }
        unsigned __int64 vaIat = (unsigned __int64)imp.FirstThunk + pimageDump->optHdr.ImageBase;
        char* szDll = SzDllNameFromRva(pds, imp.Name);
        if (pimageDump->szImportsFilter != NULL && _stricmp(pimageDump->szImportsFilter, szDll) != 0) {
            HeapFree(Heap::hheap, 0, szDll);
            continue;
        }
        InfoPrintf(L"\n    %S\n      %16I64X Import Address Table\n      %16I64X Import Name Table\n"
                   L"      %16X time date stamp",
                   szDll, vaIat, vaInt, imp.TimeDateStamp);
        HeapFree(Heap::hheap, 0, szDll);
        if (imp.TimeDateStamp == 0 || imp.TimeDateStamp == (unsigned long)-1)
            InfoPutc(L'\n');
        else
            PrintTimeDateStamp(imp.TimeDateStamp);
        InfoPrintf(L"              %8X Index of first forwarder reference\n\n", imp.ForwarderChain);

        for (;;) {
            if (dft != DFT_PE32PLUS) {
                unsigned long thunk, thunkBound = 0;
                FileSeek(FileReadHandle, ibInt, SEEK_SET);
                FileRead(FileReadHandle, &thunk, 4);
                ibInt += 4;
                if (thunk == 0)
                    break;
                if (ibBound != 0) {
                    FileSeek(FileReadHandle, ibBound, SEEK_SET);
                    FileRead(FileReadHandle, &thunkBound, 4);
                    ibBound += 4;
                }
                InfoPuts(L"      ");
                if (ibBound == 0)
                    InfoPrintf(L"           ");
                else
                    InfoPrintf(L"%08X   ", thunkBound);
                if ((long)thunk < 0)
                    InfoPrintf(L"     Ordinal %5u\n", thunk & 0xffff);
                else
                    DumpHintWord(pds, thunk);
            } else {
                unsigned __int64 thunk, thunkBound = 0;
                FileSeek(FileReadHandle, ibInt, SEEK_SET);
                FileRead(FileReadHandle, &thunk, 8);
                ibInt += 8;
                if (thunk == 0)
                    break;
                if (ibBound != 0) {
                    FileSeek(FileReadHandle, ibBound, SEEK_SET);
                    FileRead(FileReadHandle, &thunkBound, 8);
                    ibBound += 8;
                }
                InfoPuts(L"      ");
                if (ibBound == 0)
                    InfoPrintf(L"                  ");
                else
                    InfoPrintf(L"%16I64X  ", thunkBound);
                if (thunk & 0x8000000000000000ui64)
                    InfoPrintf(L"     Ordinal %5u\n", (unsigned long)thunk & 0xffff, 0);
                else
                    DumpHintWord(pds, (unsigned long)thunk);
            }
        }
    }

    // bound imports
    if (pimageDump->szImportsFilter != NULL)
        return;
    unsigned long ibBoundDir = pds->ddBoundImport.VirtualAddress;
    if (ibBoundDir == 0)
        return;
    InfoPuts(L"\n  Header contains the following bound import information:\n");
    if (pimageDump->optHdr.SizeOfHeaders <= ibBoundDir) {
        InfoPrintf(L"        **** Invalid offset %X\n", ibBoundDir);
        return;
    }
    unsigned char* pbBound = (unsigned char*)HeapAlloc(Heap::hheap, 0, pds->ddBoundImport.Size);
    if (pbBound == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileSeek(FileReadHandle, ibBoundDir, SEEK_SET);
    FileRead(FileReadHandle, pbBound, pds->ddBoundImport.Size);
    IMAGE_BOUND_IMPORT_DESCRIPTOR* pbid = (IMAGE_BOUND_IMPORT_DESCRIPTOR*)pbBound;
    while (pbid->OffsetModuleName != 0) {
        InfoPrintf(L"    Bound to %S [%8X]", pbBound + pbid->OffsetModuleName, pbid->TimeDateStamp);
        PrintTimeDateStamp(pbid->TimeDateStamp);
        IMAGE_BOUND_FORWARDER_REF* pfwd = (IMAGE_BOUND_FORWARDER_REF*)(pbid + 1);
        for (unsigned short i = 0; i < pbid->NumberOfModuleForwarderRefs; i++, pfwd++) {
            InfoPrintf(L"      Contained forwarders bound to %S [%8X]", pbBound + pfwd->OffsetModuleName,
                       pfwd->TimeDateStamp);
            PrintTimeDateStamp(pfwd->TimeDateStamp);
        }
        pbid = (IMAGE_BOUND_IMPORT_DESCRIPTOR*)pfwd;
    }
    HeapFree(Heap::hheap, 0, pbBound);
}

// @ 0x00442030
void DumpComHeader(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    unsigned long ib = psh->PointerToRawData - psh->VirtualAddress + pds->ddCom.VirtualAddress;
    szPhase = L"DumpComHeader";
    if (cbFileDump < pds->ddCom.Size + ib) {
        Warning(NULL, 0xfbe, L"CLR Header");
        return;
    }
    COR20HDR cor;
    FileSeek(FileReadHandle, ib, SEEK_SET);
    FileRead(FileReadHandle, &cor, sizeof(cor));
    wchar_t szVer[30];
    _swprintf_c(szVer, 30, L"%u.%02u", cor.MajorRuntimeVersion, cor.MinorRuntimeVersion);
    InfoPrintf(L"\n  clr Header:\n\n%16X cb\n%16s runtime version\n%16X [%8X] RVA [size] of MetaData Directory\n"
               L"%16X flags\n",
               cor.cb, szVer, cor.MetaData.VirtualAddress, cor.MetaData.Size, cor.Flags);
    if ((cor.Flags & 0x10) == 0) {
        InfoPrintf(L"%16X entry point token\n", cor.EntryPointToken);
    } else {
        InfoPrintf(L"%16X entry point", cor.EntryPointToken);
        if (pimageDump->optHdr.AddressOfEntryPoint != 0) {
            InfoPrintf(L" (%0*I64X)", (dft == DFT_PE32PLUS) * 8 + 8, pimageDump->optHdr.ImageBase + cor.EntryPointToken);
            FPrintSymbolName(pds, L" ", cor.EntryPointToken);
        }
        InfoPrintf(L"\n");
    }
    InfoPrintf(L"%16X [%8X] RVA [size] of Resources Directory\n"
               L"%16X [%8X] RVA [size] of StrongNameSignature Directory\n"
               L"%16X [%8X] RVA [size] of CodeManagerTable Directory\n"
               L"%16X [%8X] RVA [size] of VTableFixups Directory\n"
               L"%16X [%8X] RVA [size] of ExportAddressTableJumps Directory\n"
               L"%16X [%8X] RVA [size] of ManagedNativeHeader Directory\n\n",
               cor.Resources.VirtualAddress, cor.Resources.Size, cor.StrongNameSignature.VirtualAddress,
               cor.StrongNameSignature.Size, cor.CodeManagerTable.VirtualAddress, cor.CodeManagerTable.Size,
               cor.VTableFixups.VirtualAddress, cor.VTableFixups.Size, cor.ExportAddressTableJumps.VirtualAddress,
               cor.ExportAddressTableJumps.Size, cor.ManagedNativeHeader.VirtualAddress, cor.ManagedNativeHeader.Size);
}

// the index of the section whose [VA, VA + SizeOfRawData) holds a virtual address, or 0xffff
static unsigned short IsecFromVa(const DUMPSTATE* pds, unsigned __int64 va, unsigned __int64 base)
{
    unsigned short isecFound = 0xffff;
    for (unsigned long isec = 0; (isec & 0xffff) < pds->cSections; isec++) {
        const IMAGE_SECTION_HEADER* p = &pds->rgsh[isec & 0xffff];
        unsigned __int64 vaLo = (unsigned __int64)p->VirtualAddress + base;
        unsigned __int64 vaHi = vaLo + p->SizeOfRawData;
        if (vaLo <= va && va < vaHi)
            isecFound = (unsigned short)isec;
    }
    return isecFound;
}

// @ 0x00442280 regs: eax = psh
void DumpDelayLoadImports(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    szPhase = L"DumpDelayLoadImports";
    InfoPuts(L"\n  Section contains the following delay load imports:\n");
    unsigned __int64 imageBase = pimageDump->optHdr.ImageBase;
    unsigned long ibDesc = pds->ddDelayImport.VirtualAddress - psh->VirtualAddress + psh->PointerToRawData;
    for (;;) {
        unsigned long ibDescNext = ibDesc + sizeof(IMAGE_DELAYLOAD_DESCRIPTOR);
        if (cbFileDump < ibDescNext) {
            Warning(NULL, 0xfbe, L"DELAY LOAD IMPORTS");
            return;
        }
        IMAGE_DELAYLOAD_DESCRIPTOR dly;
        FileSeek(FileReadHandle, ibDesc, SEEK_SET);
        FileRead(FileReadHandle, &dly, sizeof(dly));
        ibDesc = ibDescNext;
        if (dly.rvaIAT == 0 && dly.rvaINT == 0 && dly.rvaHmod == 0)
            return;

        unsigned __int64 base = (dly.grAttrs & 1) ? imageBase : 0;
        unsigned __int64 vaIat = dly.rvaIAT == 0 ? 0 : dly.rvaIAT + base;
        unsigned __int64 vaInt = dly.rvaINT == 0 ? 0 : dly.rvaINT + base;
        unsigned __int64 vaUnload = dly.rvaUnloadIAT == 0 ? 0 : dly.rvaUnloadIAT + base;
        unsigned __int64 vaName = dly.rvaDLLName == 0 ? 0 : dly.rvaDLLName + base;
        unsigned __int64 vaBound = dly.rvaBoundIAT == 0 ? 0 : dly.rvaBoundIAT + base;
        unsigned __int64 vaHmod = dly.rvaHmod == 0 ? 0 : dly.rvaHmod + base;
        unsigned short isecIat = IsecFromVa(pds, vaIat, imageBase);
        unsigned short isecInt = IsecFromVa(pds, vaInt, imageBase);
        unsigned short isecBound = IsecFromVa(pds, vaBound, imageBase);
        unsigned short isecUnload = IsecFromVa(pds, vaUnload, imageBase);
        if (isecIat == 0xffff || isecInt == 0xffff)
            continue;

        char* szDll = SzDllNameFromRva(pds, (unsigned long)(vaName - imageBase));
        if (pimageDump->szImportsFilter != NULL && _stricmp(pimageDump->szImportsFilter, szDll) != 0) {
            HeapFree(Heap::hheap, 0, szDll);
            continue;
        }
        int cch = (dft == DFT_PE32PLUS) * 8 + 8;
        InfoPrintf(L"\n    %S\n      %016.8X Characteristics\n      %016.*I64X Address of HMODULE\n"
                   L"      %016.*I64X Import Address Table\n      %016.*I64X Import Name Table\n"
                   L"      %016.*I64X Bound Import Name Table\n      %016.*I64X Unload Import Name Table\n"
                   L"      %16X time date stamp",
                   szDll, dly.grAttrs, cch, vaHmod, cch, vaIat, cch, vaInt, cch, vaBound, cch, vaUnload,
                   dly.dwTimeStamp);
        HeapFree(Heap::hheap, 0, szDll);
        if (dly.dwTimeStamp == 0)
            InfoPutc(L'\n');
        else
            PrintTimeDateStamp(dly.dwTimeStamp);
        InfoPutc(L'\n');

        const IMAGE_SECTION_HEADER* rgsh = pds->rgsh;
        unsigned long ibIat = rgsh[isecIat].PointerToRawData - rgsh[isecIat].VirtualAddress - (unsigned long)imageBase + (unsigned long)vaIat;
        unsigned long ibInt = rgsh[isecInt].PointerToRawData - rgsh[isecInt].VirtualAddress - (unsigned long)imageBase + (unsigned long)vaInt;
        unsigned long ibBound = 0;
        if (isecBound != 0xffff)
            ibBound = rgsh[isecBound].PointerToRawData - rgsh[isecBound].VirtualAddress - (unsigned long)imageBase + (unsigned long)vaBound;
        unsigned long ibUnload = 0;
        if (isecUnload != 0xffff)
            ibUnload = rgsh[isecUnload].PointerToRawData - rgsh[isecUnload].VirtualAddress - (unsigned long)imageBase + (unsigned long)vaUnload;

        for (;;) {
            if (dft == DFT_PE32PLUS) {
                unsigned __int64 thunkInt, thunkIat, thunk;
                FileSeek(FileReadHandle, ibInt, SEEK_SET);
                FileRead(FileReadHandle, &thunkInt, 8);
                ibInt += 8;
                if (thunkInt == 0)
                    break;
                if (ibBound == 0 || dly.dwTimeStamp == 0) {
                    InfoPrintf(L"                  ");
                } else {
                    FileSeek(FileReadHandle, ibBound, SEEK_SET);
                    FileRead(FileReadHandle, &thunk, 8);
                    ibBound += 8;
                    InfoPrintf(L"%016I64X  ", thunk);
                }
                FileSeek(FileReadHandle, ibIat, SEEK_SET);
                FileRead(FileReadHandle, &thunkIat, 8);
                ibIat += 8;
                if (ibUnload == 0) {
                    InfoPrintf(L"                  ");
                } else {
                    FileSeek(FileReadHandle, ibUnload, SEEK_SET);
                    FileRead(FileReadHandle, &thunk, 8);
                    ibUnload += 8;
                    InfoPrintf(L"%016I64X  ", thunk);
                }
                InfoPrintf(L"%016I64X  ", thunkIat);
                if (!(thunkInt & 0x8000000000000000ui64))
                    DumpHintWord(pds, (unsigned long)thunkInt);
                else
                    InfoPrintf(L"     Ordinal %5u\n", (unsigned long)thunkInt & 0xffff, 0);
            } else {
                unsigned long thunkInt, thunkIat, thunk;
                FileSeek(FileReadHandle, ibInt, SEEK_SET);
                FileRead(FileReadHandle, &thunkInt, 4);
                ibInt += 4;
                if (thunkInt == 0)
                    break;
                if (ibBound == 0 || dly.dwTimeStamp == 0) {
                    InfoPrintf(L"          ");
                } else {
                    FileSeek(FileReadHandle, ibBound, SEEK_SET);
                    FileRead(FileReadHandle, &thunk, 4);
                    ibBound += 4;
                    InfoPrintf(L"%08X  ", thunk);
                }
                FileSeek(FileReadHandle, ibIat, SEEK_SET);
                FileRead(FileReadHandle, &thunkIat, 4);
                ibIat += 4;
                InfoPrintf(L"%08X  ", thunkIat);
                if (ibUnload == 0) {
                    InfoPrintf(L"          ");
                } else {
                    FileSeek(FileReadHandle, ibUnload, SEEK_SET);
                    FileRead(FileReadHandle, &thunk, 4);
                    ibUnload += 4;
                    InfoPrintf(L"%08X  ", thunk);
                }
                if ((long)thunkInt < 0)
                    InfoPrintf(L"     Ordinal %5u\n", thunkInt & 0xffff);
                else
                    DumpHintWord(pds, thunkInt);
            }
        }
    }
}

// @ 0x004431a0 regs: ecx = pds, edx = psh
void DumpLoadConfig(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    szPhase = L"DumpLoadConfig";
    LOADCFG64 lc;
    memset(&lc, 0, sizeof(lc));
    unsigned long cbDir = pds->ddLoadConfig.Size;
    unsigned long ibDir = pds->ddLoadConfig.VirtualAddress;
    if (psh != NULL)
        ibDir += psh->PointerToRawData - psh->VirtualAddress;
    if (cbFileDump < cbDir + ibDir) {
        Warning(NULL, 0xfbe, L"LOADCONFIG");
        return;
    }
    FileSeek(FileReadHandle, ibDir, SEEK_SET);
    if (dft == DFT_PE32PLUS) {
        FileRead(FileReadHandle, &lc, cbDir);
    } else {
        LOADCFG32 lc32;
        memset(&lc32, 0, sizeof(lc32));
        FileRead(FileReadHandle, &lc32, cbDir);
        lc.Size = lc32.Size;
        lc.TimeDateStamp = lc32.TimeDateStamp;
        lc.MajorVersion = lc32.MajorVersion;
        lc.MinorVersion = lc32.MinorVersion;
        lc.GlobalFlagsClear = lc32.GlobalFlagsClear;
        lc.GlobalFlagsSet = lc32.GlobalFlagsSet;
        lc.CriticalSectionDefaultTimeout = lc32.CriticalSectionDefaultTimeout;
        lc.DeCommitFreeBlockThreshold = lc32.DeCommitFreeBlockThreshold;
        lc.DeCommitTotalFreeThreshold = lc32.DeCommitTotalFreeThreshold;
        lc.LockPrefixTable = lc32.LockPrefixTable;
        lc.MaximumAllocationSize = lc32.MaximumAllocationSize;
        lc.VirtualMemoryThreshold = lc32.VirtualMemoryThreshold;
        lc.ProcessAffinityMask = lc32.ProcessAffinityMask;
        lc.ProcessHeapFlags = lc32.ProcessHeapFlags;
        lc.CSDVersion = lc32.CSDVersion;
        lc.Reserved1 = lc32.Reserved1;
        lc.EditList = lc32.EditList;
        lc.SecurityCookie = lc32.SecurityCookie;
        lc.SEHandlerTable = lc32.SEHandlerTable;
        lc.SEHandlerCount = lc32.SEHandlerCount;
    }
    if (lc.Size != 0 && cbFileDump < lc.Size + ibDir)
        Warning(NULL, 0xfbe, L"LOADCONFIG");
    InfoPrintf(psh == NULL ? L"\n  Image contains the following load config:\n"
                           : L"\n  Section contains the following load config:\n");
    InfoPrintf(L"\n    %016.8X size\n    %16X time date stamp", lc.Size, lc.TimeDateStamp);
    if (lc.TimeDateStamp == 0 || lc.TimeDateStamp == (unsigned long)-1)
        InfoPutc(L'\n');
    else
        PrintTimeDateStamp(lc.TimeDateStamp);
    wchar_t szVer[30];
    _swprintf_c(szVer, 30, L"%u.%02u", lc.MajorVersion, lc.MinorVersion);
    int cch = (dft == DFT_PE32PLUS) * 8 + 8;
    InfoPrintf(L"    %16s Version\n    %16X GlobalFlags Clear\n    %16X GlobalFlags Set\n"
               L"    %16u Critical Section Default Timeout\n    %16I64X Decommit Free Block Threshold\n"
               L"    %16I64X Decommit Total Free Threshold\n    %016.*I64X Lock Prefix Table\n"
               L"    %16I64X Maximum Allocation Size\n    %16I64X Virtual Memory Threshold\n"
               L"    %16X Process Heap Flags\n    %16I64X Process Affinity Mask\n    %16u CSD Version\n"
               L"    %016.4X Reserved\n    %016.*I64X Edit list\n    %016.*I64X Security Cookie\n",
               szVer, lc.GlobalFlagsClear, lc.GlobalFlagsSet, lc.CriticalSectionDefaultTimeout,
               lc.DeCommitFreeBlockThreshold, lc.DeCommitTotalFreeThreshold, cch, lc.LockPrefixTable,
               lc.MaximumAllocationSize, lc.VirtualMemoryThreshold, lc.ProcessHeapFlags, lc.ProcessAffinityMask,
               lc.CSDVersion, lc.Reserved1, cch, lc.EditList, cch, lc.SecurityCookie);
    unsigned long cSehandler = 0;
    unsigned long vaSehandler = 0;
    unsigned long vaLockPrefix = (unsigned long)lc.LockPrefixTable;
    if (dft != DFT_PE32PLUS && lc.Size > 0x47) {
        vaSehandler = (unsigned long)lc.SEHandlerTable;
        cSehandler = (unsigned long)lc.SEHandlerCount;
        InfoPrintf(L"    %016.*I64X Safe Exception Handler Table\n    %16X Safe Exception Handler Count\n", cch,
                   lc.SEHandlerTable, cSehandler);
        if (cSehandler != 0 && pds->wMachine != 0x14c) {
            Warning(NULL, 0x1090, SzMachine(pds->wMachine));
            cSehandler = 0;
        }
    }
    unsigned long base = (unsigned long)pimageDump->optHdr.ImageBase;
    if (vaLockPrefix != 0) {
        IMAGE_SECTION_HEADER* pshLock = PImgSectHdrFromRva(pds, vaLockPrefix - base);
        if (pshLock != NULL) {
            unsigned long ib = pshLock->PointerToRawData - pshLock->VirtualAddress + (vaLockPrefix - base);
            InfoPuts(L"\n    Lock Prefix Table\n\n          Address\n      --  --------\n");
            for (;;) {
                if (cbFileDump < ib + 4) {
                    Warning(NULL, 0xfbe, L"Lock Prefix Table");
                    break;
                }
                unsigned long vaEntry;
                FileSeek(FileReadHandle, ib, SEEK_SET);
                FileRead(FileReadHandle, &vaEntry, 4);
                ib += 4;
                InfoPrintf(L"      ");
                IMAGE_SECTION_HEADER* pshEntry = PImgSectHdrFromRva(pds, vaEntry - base);
                if (pshEntry == NULL) {
                    InfoPrintf(L"**");
                } else {
                    unsigned long ibEntry = pshEntry->PointerToRawData - pshEntry->VirtualAddress + (vaEntry - base);
                    if (cbFileDump < ibEntry + 1)
                        Warning(NULL, 0xfbe, L"Lock Prefix");
                    unsigned char bPrefix;
                    FileSeek(FileReadHandle, ibEntry, SEEK_SET);
                    FileRead(FileReadHandle, &bPrefix, 1);
                    InfoPrintf(L"%02X", bPrefix);
                }
                InfoPrintf(L"  %08X", vaEntry);
                FPrintSymbolName(pds, L" ", vaEntry - base);
                InfoPutc(L'\n');
                if (vaEntry == 0)
                    break;
            }
        }
    }
    if (cSehandler != 0) {
        IMAGE_SECTION_HEADER* pshSeh = PImgSectHdrFromRva(pds, vaSehandler - base);
        if (pshSeh != NULL) {
            unsigned long ib = pshSeh->PointerToRawData - pshSeh->VirtualAddress + (vaSehandler - base);
            InfoPuts(L"\n    Safe Exception Handler Table\n\n          Address\n          --------\n");
            for (unsigned long i = 0; i < cSehandler; i++) {
                if (cbFileDump < ib + 4) {
                    Warning(NULL, 0xfbe, L"Safe Exception Handler Table");
                    break;
                }
                unsigned long rva;
                FileSeek(FileReadHandle, ib, SEEK_SET);
                FileRead(FileReadHandle, &rva, 4);
                ib += 4;
                InfoPrintf(L"          %08X", rva + base);
                FPrintSymbolName(pds, L" ", rva);
                InfoPutc(L'\n');
            }
        }
    }
}

// @ 0x00443af0 regs: edx = psh
void DumpTLS(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh)
{
    szPhase = L"DumpTLS";
    TLSDIR64 tls;
    memset(&tls, 0, sizeof(tls));
    unsigned long cbDir = pds->ddTls.Size;
    unsigned long ib = pds->ddTls.VirtualAddress;
    if (psh != NULL)
        ib += psh->PointerToRawData - psh->VirtualAddress;
    if (cbFileDump < cbDir + ib) {
        Warning(NULL, 0xfbe, L"TLS");
        return;
    }
    FileSeek(FileReadHandle, ib, SEEK_SET);
    if (dft == DFT_PE32PLUS) {
        FileRead(FileReadHandle, &tls, cbDir);
    } else {
        TLSDIR32 tls32;
        memset(&tls32, 0, sizeof(tls32));
        FileRead(FileReadHandle, &tls32, cbDir);
        tls.StartAddressOfRawData = tls32.StartAddressOfRawData;
        tls.EndAddressOfRawData = tls32.EndAddressOfRawData;
        tls.AddressOfIndex = tls32.AddressOfIndex;
        tls.AddressOfCallBacks = tls32.AddressOfCallBacks;
        tls.SizeOfZeroFill = tls32.SizeOfZeroFill;
        tls.Characteristics = tls32.Characteristics;
    }
    int cch = (dft == DFT_PE32PLUS) * 8 + 8;
    InfoPrintf(L"\n  Section contains the following TLS directory:\n\n    %016.*I64X Start of raw data\n"
               L"    %016.*I64X End of raw data\n    %016.*I64X Address of index\n"
               L"    %016.*I64X Address of callbacks\n    %16X Size of zero fill\n"
               L"    %016.8X Characteristics\n",
               cch, tls.StartAddressOfRawData, cch, tls.EndAddressOfRawData, cch, tls.AddressOfIndex, cch,
               tls.AddressOfCallBacks, tls.SizeOfZeroFill, tls.Characteristics);
    if (tls.AddressOfCallBacks == 0)
        return;
    unsigned long base = (unsigned long)pimageDump->optHdr.ImageBase;
    IMAGE_SECTION_HEADER* pshCb = PImgSectHdrFromRva(pds, (unsigned long)tls.AddressOfCallBacks - base);
    if (pshCb == NULL)
        return;
    unsigned long ibCb = pshCb->PointerToRawData - pshCb->VirtualAddress + ((unsigned long)tls.AddressOfCallBacks - base);
    InfoPuts(L"\n    TLS Callbacks\n\n          Address\n");
    if (dft == DFT_PE32PLUS) {
        InfoPuts(L"          ----------------\n");
        for (; ibCb + 8 <= cbFileDump; ibCb += 8) {
            unsigned __int64 va;
            FileSeek(FileReadHandle, ibCb, SEEK_SET);
            FileRead(FileReadHandle, &va, 8);
            InfoPrintf(L"          %016I64X", va);
            if (va != 0)
                FPrintSymbolName(pds, L" ", (unsigned long)(va - pimageDump->optHdr.ImageBase));
            InfoPutc(L'\n');
            if (va == 0)
                return;
        }
    } else {
        InfoPuts(L"          --------\n");
        for (; ibCb + 4 <= cbFileDump; ibCb += 4) {
            unsigned long va;
            FileSeek(FileReadHandle, ibCb, SEEK_SET);
            FileRead(FileReadHandle, &va, 4);
            InfoPrintf(L"          %08X", va);
            if (va != 0)
                FPrintSymbolName(pds, L" ", va - base);
            InfoPutc(L'\n');
            if (va == 0)
                return;
        }
    }
    Warning(NULL, 0xfbe, L"TLS Callback Array");
}

// hex dump of cb bytes, most significant first, into the end of a buffer; "**" per byte when not available
static wchar_t* SzHexBytes(wchar_t* pwchEnd, const unsigned char* pb, int cb, bool fValid)
{
    static const wchar_t rgwchHex[] = L"0123456789ABCDEF";
    wchar_t* pwch = pwchEnd;
    *pwch = 0;
    for (int i = 0; i < cb; i++, pb++) {
        if (!fValid) {
            pwch[-1] = L'*';
            pwch[-2] = L'*';
        } else {
            pwch[-1] = rgwchHex[*pb & 0xf];
            pwch[-2] = rgwchHex[*pb >> 4];
        }
        pwch -= 2;
    }
    return pwch;
}

// @ 0x00443fe0 regs: ecx = &reloc block header, edx = &first entry
void DumpBaseRelocations(DUMPSTATE* pds, IMAGE_BASE_RELOCATION* pbr, unsigned short* pw, const unsigned char* pbPage)
{
    szPhase = L"DumpBaseRelocations";
    InfoPrintf(L"%8X RVA, %8X SizeOfBlock\n", pbr->VirtualAddress, pbr->SizeOfBlock);
    unsigned short* pwEnd = (unsigned short*)((unsigned char*)pw + ((pbr->SizeOfBlock - 8) & 0xfffffffe));
    while (pw < pwEnd) {
        unsigned short* pwNext = pw + 1;
        unsigned int type = *pw >> 12;
        unsigned int off = *pw & 0xfff;
        const unsigned char* pbTarget = pbPage + off;
        unsigned long long value = 0;
        bool fValue = false;
        int cbFix;
        const wchar_t* szType;
        wchar_t szUnknown[16];
        switch (type) {
        case 0: cbFix = 0; szType = L"ABS"; break;
        case 1: cbFix = 2; szType = L"HIGH"; break;
        case 2: cbFix = 2; szType = L"LOW"; break;
        case 3:
            value = *(unsigned long*)pbTarget;
            cbFix = 4;
            szType = L"HIGHLOW";
            fValue = true;
            break;
        case 4:
            value = (unsigned long long)(long long)(long)((unsigned long)*(unsigned short*)pbTarget << 16);
            cbFix = 2;
            szType = L"HIGHADJ";
            fValue = true;
            break;
        case 5: cbFix = 4; szType = L"JMPADDR"; break;
        default:
            cbFix = 0;
            _swprintf_c(szUnknown, 16, L"UNKNOWN(%X)", type);
            szType = szUnknown;
            break;
        case 9: cbFix = 0; szType = L"IMM64"; break;
        case 10:
            value = *(unsigned __int64*)pbTarget;
            cbFix = 8;
            szType = L"DIR64";
            fValue = true;
            break;
        }
        wchar_t szHex[18];
        wchar_t* pszHex = SzHexBytes(szHex + 17, pbTarget, cbFix, pbPage != NULL);
        InfoPrintf(L"%8hX  %-8s  %17s", off, szType, pszHex);
        if ((short)type == 4) {
            value += (long)(short)*pwNext;
            InfoPrintf(L" (%04hX)", (unsigned int)*pwNext);
            pwNext++;
        }
        if (fValue && value >= pimageDump->optHdr.ImageBase &&
            value < pimageDump->optHdr.ImageBase + pimageDump->optHdr.SizeOfImage)
            FPrintSymbolName(pds, L" ", (unsigned long)(value - pimageDump->optHdr.ImageBase));
        InfoPutc(L'\n');
        pw = pwNext;
    }
}

typedef const wchar_t* (__stdcall* PFNRELTYPE)(unsigned short, unsigned short*, bool*);

// @ 0x00444290
void DumpRelocations(const DUMPSTATE* pds, IMAGE_SECTION_HEADER* psh, unsigned long crel, const unsigned char* pbRaw,
                     unsigned long cbRaw, RCT rct, int fUnused)
{
    szPhase = L"DumpRelocations";
    if ((psh->Characteristics & IMAGE_SCN_LNK_NRELOC_OVFL) && crel == 0xffff &&
        (dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT)) {
        unsigned long crelExt;
        FileRead(FileReadHandle, &crelExt, 4);
        crel = crelExt;
        if (crel < 0xffff)
            Fatal(NULL, 0x49f, crel);
        FileSeek(FileReadHandle, -4, SEEK_CUR);
    }
    InfoPuts(L"                                                Symbol    Symbol\n"
             L" Offset    Type              Applied To         Index     Name\n"
             L" --------  ----------------  -----------------  --------  ------\n");
    const unsigned char* pbRawEnd = pbRaw + cbRaw;
    IMAGE_RELOCATION* rgrel = (IMAGE_RELOCATION*)HeapAlloc(Heap::hheap, 0, crel * 10);
    if (rgrel == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileRead(FileReadHandle, rgrel, crel * 10);
    PFNRELTYPE pfnType;
    switch (pds->wMachine) {
    case 0x14c: pfnType = SzX86RelocationType; break;
    case 0x162:
    case 0x166:
    case 0x168:
    case 0x266:
    case 0x366:
    case 0x466: pfnType = SzMipsRelocationType; break;
    case 0x1a6: pfnType = SzSh4RelocationType; break;
    case 0x1c0:
    case 0x1c2: pfnType = SzArmRelocationType; break;
    case 0x200: pfnType = SzIa64RelocationType; break;
    case 0xebc: pfnType = SzEbcRelocationType; break;
    case 0x8664: pfnType = SzX64RelocationType; break;
    default: pfnType = NULL; break;
    }
    for (unsigned long irel = 0; irel < crel; irel++) {
        const IMAGE_RELOCATION* prel = &rgrel[irel];
        wchar_t szBuf[0x11];
        const wchar_t* szType;
        unsigned short cbFix = 0;
        bool fSym = false;
        if (pfnType == NULL) {
            _swprintf_c(szBuf, 0x11, L"0x%04X", prel->Type);
            szType = szBuf;
        } else {
            szType = pfnType(prel->Type, &cbFix, &fSym);
            if (szType == NULL) {
                _swprintf_c(szBuf, 0x11, L"Unknown (0x%04X)", prel->Type);
                szType = szBuf;
                cbFix = 0;
                fSym = false;
            }
        }
        const unsigned char* pbFix = pbRaw + (prel->VirtualAddress - psh->VirtualAddress);
        wchar_t szHex[0x20];
        wchar_t* pszHex = szHex + 0x1f;
        *pszHex = 0;
        for (unsigned short ib = 0; ib < cbFix; ib++, pbFix++) {
            if (ib == 4) {
                pszHex--;
                *pszHex = L' ';
            }
            if (pbRaw == NULL || pbRawEnd <= pbFix) {
                pszHex[-1] = L'*';
                pszHex[-2] = L'*';
            } else {
                pszHex[-1] = L"0123456789ABCDEF"[*pbFix & 0xf];
                pszHex[-2] = L"0123456789ABCDEF"[*pbFix >> 4];
            }
            pszHex -= 2;
        }
        InfoPrintf(L" %08X  %-16s  %17s  %8X", prel->VirtualAddress, szType, pszHex, prel->SymbolTableIndex);
        if (fSym) {
            const IMAGE_SYMBOL_EX* psym = &pds->rgsym[prel->SymbolTableIndex];
            const char* pszName;
            char szShort[12];
            if (psym->N.Name.Short == 0) {
                pszName = (const char*)(psym->N.Name.Long + szStringTable);
            } else {
                *(unsigned long*)&szShort[0] = psym->N.Name.Short;
                *(unsigned long*)&szShort[4] = psym->N.Name.Long;
                szShort[8] = 0;
                pszName = szShort;
            }
            wchar_t* szOut = SzOutputSymbolName(pszName, false);
            InfoPrintf(L"  %s", szOut);
            HeapFree(Heap::hheap, 0, szOut);
        }
        InfoPutc(L'\n');
    }
    HeapFree(Heap::hheap, 0, rgrel);
}

// @ 0x00444700 regs: eax = clin
void DumpLinenumbers(const DUMPSTATE* pds, unsigned long clin, short isec, IMAGE_SECTION_HEADER* psh)
{
    unsigned long ibLine = psh->PointerToLinenumbers + MemberSeekBase;
    unsigned long uBase = 0;
    szPhase = L"DumpLinenumbers";
    if (clin >= 0x2aaaaaaa)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long cb = clin * 6;
    unsigned char* pbLines = (unsigned char*)HeapAlloc(Heap::hheap, 0, cb);
    if (pbLines == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileSeek(FileReadHandle, ibLine, SEEK_SET);
    FileRead(FileReadHandle, pbLines, cb);
    int cOnLine = 0;
    for (unsigned char* pb = pbLines; pb < pbLines + cb; pb += 6) {
        if (cOnLine == 4) {
            cOnLine = 0;
            InfoPutc(L'\n');
        }
        unsigned short line = *(unsigned short*)(pb + 4);
        if (line == 0) {
            uBase = 0;
            if (cOnLine != 0)
                InfoPutc(L'\n');
            unsigned long isym = *(unsigned long*)pb;
            InfoPrintf(L"\n Symbol index: %8X", isym);
            if (pds->rgsym == NULL) {
                InfoPutc(L'\n');
            } else {
                if (isym < pds->cSyms) {
                    const IMAGE_SYMBOL_EX* psym = &pds->rgsym[isym];
                    if ((psym->StorageClass == IMAGE_SYM_CLASS_EXTERNAL ||
                         (psym->StorageClass == IMAGE_SYM_CLASS_STATIC && (psym->Type & 0x30) == 0x20)) &&
                        psym->NumberOfAuxSymbols != 0) {
                        unsigned long isymBf = *(unsigned long*)(psym + 1);   // aux: TagIndex
                        if (isymBf != 0 && pds->rgsym[isymBf].NumberOfAuxSymbols != 0) {
                            uBase = *(unsigned short*)((unsigned char*)&pds->rgsym[isymBf] + 0x18);
                            InfoPrintf(L" Base line number: %5hu\n", uBase);
                        }
                    }
                    DumpNamePsym(L" Symbol name = %s\n", (IMAGE_SYMBOL_EX*)psym);
                } else {
                    InfoPuts(L" (error: invalid symbol index)\n");
                }
            }
            cOnLine = 0;
        } else {
            unsigned long uLine = line == 0x7fff ? 0 : line;
            InfoPrintf(L"%s %08X(%5hu)", cOnLine == 0 ? L"" : L" ", *(unsigned long*)pb, uBase + uLine);
            cOnLine++;
        }
    }
    if (cOnLine != 0)
        InfoPutc(L'\n');
    HeapFree(Heap::hheap, 0, pbLines);
}

// @ 0x00444940 regs: eax = pbData (the section's contents), esi = isec (the section number to match)
void ExtractImplibExports(const DUMPSTATE* pds, unsigned char* pbData, unsigned long cbData, int fUnused)
{
    unsigned long dwFirst = *(unsigned long*)pbData;
    unsigned long ulOrdinal = 0;
    unsigned long isec = isecImplibCur;
    if (dwFirst != 0)
        ulOrdinal = dwFirst & 0xffff;
    if (pds->cSyms == 0)
        return;
    for (unsigned long isym = 0; isym < pds->cSyms;) {
        IMAGE_SYMBOL_EX* psym = &pds->rgsym[isym];
        if ((unsigned long)psym->SectionNumber == isec &&
            (psym->StorageClass == IMAGE_SYM_CLASS_EXTERNAL ||
             (psym->StorageClass == IMAGE_SYM_CLASS_STATIC &&
              (psym->NumberOfAuxSymbols == 0 || (psym->Type & 0x30) == 0x20)))) {
            const char* pszName;
            if (psym->N.Name.Short == 0) {
                pszName = (const char*)(psym->N.Name.Long + szStringTable);
            } else {
                ((unsigned long*)&ShortName)[0] = psym->N.Name.Short;
                ((unsigned long*)&ShortName)[1] = psym->N.Name.Long;
                ((unsigned char*)&ShortName)[8] = 0;
                pszName = (const char*)&ShortName;
            }
            if (strncmp(pszName, "__imp_", 6) == 0) {
                char* szDup = SzDup(pszName + 6);
                bool fByOrdinal = dwFirst != 0;
                if (0x15555555 < rgexport.c + 1U)
                    return;
                if (!rgexport.setSize(rgexport.c + 1U))
                    return;
                EXPORT* pexp = &rgexport.rg[rgexport.c - 1];
                pexp->szName = szDup;
                pexp->ulOrdinal = ulOrdinal;
                pexp->fByOrdinal = fByOrdinal;
                return;
            }
        }
        isym += 1 + pds->rgsym[isym].NumberOfAuxSymbols;
    }
}

// @ 0x00444a70
void DumpSections(DUMPSTATE* pds, bool fArchiveMember)
{
    szPhase = L"DumpSections";

    // every section named on the command line must exist
    UTF8_NAME* pname = SectionNames.pnameFirst;
    for (unsigned long iname = 0; iname < SectionNames.cname; iname++, pname = pname->pnameNext) {
        bool fFound = false;
        for (unsigned long isec = 1; isec <= pds->cSections; isec++) {
            const char* szSec = SzObjSectionName((const char*)pds->rgsh[isec - 1].Name, szStringTable);
            if (strcmp(szSec, (const char*)pname->sz2) == 0) {
                fFound = true;
                break;
            }
        }
        if (!fFound)
            Warning(NULL, 0xfc7, pname->sz);
    }

    for (unsigned long isec = 1; isec <= pds->cSections; isec++) {
        IMAGE_SECTION_HEADER sh = pds->rgsh[isec - 1];
        const char* szSec = SzObjSectionName((const char*)sh.Name, szStringTable);
        unsigned long cbData = 0;
        unsigned long cbMapped = 0;

        if (SectionNames.cname == 0) {
            if (FDftObject()) {
                cbData = sh.SizeOfRawData;
                if (pimageDump->fDumpSummary) {
                    SEC* psec = pimageDump->PsecNewNoMerge(NULL, szSec, sh.Characteristics);
                    if (psec == NULL) {
                        wchar_t* wsz = WszDupUtf8(szSec);
                        Fatal(NULL, 0x479, wsz);
                    }
                    if (dft == DFT_PE32 || dft == DFT_PE32PLUS) {
                        unsigned long ulAlign = pimageDump->optHdr.SectionAlignment;
                        psec->cb += ((cbData - 1) / ulAlign + 1) * ulAlign;
                    }
                    psec->cb += cbData;
                }
            }
        }
        cbData = sh.Misc.VirtualSize;
        if (cbData == 0)
            cbData = sh.SizeOfRawData;
        if (FDftObject())
            cbData = sh.SizeOfRawData;
        unsigned __int64 vaSec = (FDftObject() ? 0 : pimageDump->optHdr.ImageBase) + sh.VirtualAddress;
        if (sh.SizeOfRawData < cbData) {
            cbData = sh.SizeOfRawData;
            if (!FDftObject()) {
                if (vaSec + sh.SizeOfRawData > pimageDump->ullRangeEnd)
                    cbData = (unsigned long)(pimageDump->ullRangeEnd - vaSec) + 1;
            }
        }

        bool fSelected = SectionNames.cname == 0;
        if (!fSelected) {
            UTF8_NAME* pn = SectionNames.pnameFirst;
            for (unsigned long i = 0; i < SectionNames.cname; i++, pn = pn->pnameNext) {
                if (strcmp(szSec, (const char*)pn->sz2) == 0) {
                    fSelected = true;
                    break;
                }
            }
        }
        if (!fSelected)
            continue;
        if (pimageDump->fDumpHeaders || SectionNames.cname != 0)
            DumpSectionHeader(pds, isec, &sh);

        unsigned char* pb = NULL;
        bool fMapped = false;
        if (sh.PointerToRawData != 0 && sh.SizeOfRawData != 0) {
            pb = PbMappedRegion(FileReadHandle, MemberSeekBase + sh.PointerToRawData, cbData);
            fMapped = pb != NULL;
            if (!fMapped) {
                pb = (unsigned char*)PvAllocInl(cbData);
                FileSeek(FileReadHandle, MemberSeekBase + sh.PointerToRawData, SEEK_SET);
                FileRead(FileReadHandle, pb, cbData);
            }
        }
        if (pb != NULL) {
            if (pimageDump->fDumpDisasm && (sh.Characteristics & IMAGE_SCN_CNT_CODE)) {
                InfoPutc(L'\n');
                FIXUP* rgfixup = NULL;
                unsigned long cfixup = 0;
                if (pds->rgxfixup == NULL) {
                    if (FDftObject() && sh.NumberOfRelocations != 0) {
                        unsigned long crel = sh.NumberOfRelocations;
                        if (sh.PointerToRelocations + crel * 10 + MemberSeekBase <= cbFileDump) {
                            FileSeek(FileReadHandle, sh.PointerToRelocations + MemberSeekBase, SEEK_SET);
                            if ((sh.Characteristics & IMAGE_SCN_LNK_NRELOC_OVFL) && crel == 0xffff) {
                                FileRead(FileReadHandle, &crel, 4);
                                if (crel < 0xffff)
                                    Fatal(NULL, 0x49f, crel);
                                FileSeek(FileReadHandle, sh.PointerToRelocations + MemberSeekBase, SEEK_SET);
                            }
                            IMAGE_RELOCATION* rgrel = (IMAGE_RELOCATION*)HeapAlloc(Heap::hheap, 0, crel * 10);
                            if (rgrel != NULL) {
                                FileRead(FileReadHandle, rgrel, crel * 10);
                                if (pds->wMachine == 0x14c) {
                                    cfixup = CfixupX86FromRgimgreloc(rgrel, crel);
                                    if (cfixup != 0) {
                                        rgfixup = (FIXUP*)HeapAlloc(Heap::hheap, 0, cfixup * sizeof(FIXUP));
                                        X86BuildRgfixupFromRgimgreloc(rgrel, crel, pb, rgfixup);
                                    }
                                } else if (pds->wMachine == 0x8664) {
                                    cfixup = CfixupX64FromRgimgreloc(rgrel, crel);
                                    if (cfixup != 0) {
                                        rgfixup = (FIXUP*)HeapAlloc(Heap::hheap, 0, cfixup * sizeof(FIXUP));
                                        X64BuildRgfixupFromRgimgreloc(rgrel, crel, pb, rgfixup);
                                    }
                                }
                                HeapFree(Heap::hheap, 0, rgrel);
                            }
                        }
                    }
                } else {
                    if (dft == DFT_PE32 || dft == DFT_PE32PLUS)
                        cfixup = 0;
                    unsigned long ulBase = (unsigned long)pimageDump->optHdr.ImageBase;
                    unsigned __int64 vaBase = pimageDump->optHdr.ImageBase;
                    unsigned __int64 vaSecStart = vaBase + sh.VirtualAddress;
                    unsigned long (__stdcall* pfnCount)(const XFIXUP*, unsigned int, unsigned long, unsigned long) = NULL;
                    void (__stdcall* pfnBuild)(unsigned __int64, unsigned __int64, const XFIXUP*, unsigned int,
                                                unsigned long, unsigned long, const unsigned char*, FIXUP*) = NULL;
                    switch (pds->wMachine) {
                    case 0x14c: pfnCount = CfixupX86FromRgxfixup; pfnBuild = X86BuildRgfixupFromRgxfixup; break;
                    case 0x162:
                    case 0x166:
                    case 0x168:
                    case 0x266:
                    case 0x366:
                    case 0x466: pfnCount = CfixupMipsFromRgxfixup; pfnBuild = MipsBuildRgfixupFromRgxfixup; break;
                    case 0x1a6: pfnCount = CfixupSh4FromRgxfixup; pfnBuild = Sh4BuildRgfixupFromRgxfixup; break;
                    case 0x1c0:
                    case 0x1c2: pfnCount = CfixupArmFromRgxfixup; pfnBuild = ArmBuildRgfixupFromRgxfixup; break;
                    case 0x8664: pfnCount = CfixupX64FromRgxfixup; pfnBuild = X64BuildRgfixupFromRgxfixup; break;
                    }
                    if (pfnCount != NULL) {
                        cfixup = pfnCount((const XFIXUP*)pds->rgxfixup, pds->cxfixup, (unsigned long)vaSecStart,
                                          (unsigned long)(vaSecStart + cbData));
                        if (cfixup != 0) {
                            rgfixup = (FIXUP*)HeapAlloc(Heap::hheap, 0, cfixup * sizeof(FIXUP));
                            pfnBuild(vaBase, vaSecStart, (const XFIXUP*)pds->rgxfixup, pds->cxfixup,
                                     (unsigned long)vaSecStart, (unsigned long)(vaSecStart + cbData), pb, rgfixup);
                        }
                    }
                }
                if (cfixup != 0) {
                    qsort(rgfixup, cfixup, sizeof(FIXUP), cmpPfixupPfixupRva);
                    pds->rgfixup = rgfixup;
                    pds->cfixup = cfixup;
                }
                if (!FDisasmSection(pds, pds->wMachine, &sh, (int)pimageDump->optHdr.ImageBase,
                                    pimageDump->optHdr.ImageBase, pb, cbData))
                    InfoPuts(L"LINK : warning : Disassembly not supported for this target machine\n");
                HeapFree(Heap::hheap, 0, pds->rgfixup);
                pds->cfixup = 0;
                pds->rgfixup = NULL;
            }
            if (pimageDump->fDumpRawData) {
                unsigned __int64 vaRaw = FDftObject() ? 0 : pimageDump->optHdr.ImageBase;
                InfoPrintf(L"\nRAW DATA #%hX\n", (unsigned short)isec);
                DumpRawData(pds, vaRaw + sh.VirtualAddress, pb, cbData);
            }
            if (fArchiveMember && pimageDump->fDumpExports && _strnicmp(szSec, ".idata$5", 8) == 0) {
                isecImplibCur = isec;
                ExtractImplibExports(pds, pb, cbData, 0);
            }
        }
        if (FDftObject()) {
            if (pimageDump->fDumpFpo && strcmp(szSec, ".debug$F") == 0)
                DumpFpoData(pds, sh.SizeOfRawData, sh.PointerToRawData + MemberSeekBase, 0);
            if (pimageDump->fDumpPdata && strcmp(szSec, ".pdata") == 0) {
                FileSeek(FileReadHandle, MemberSeekBase + sh.PointerToRawData, SEEK_SET);
                DumpObjFunctionTable(FileReadHandle, (unsigned short)pds->wMachine, &sh, (short)isec);
            }
            if (pimageDump->fDumpDirectives && strcmp(szSec, ".drectve") == 0)
                DumpDirectives(sh.SizeOfRawData, sh.PointerToRawData + MemberSeekBase);
        }
        if (pimageDump->fDumpRelocations && sh.NumberOfRelocations != 0) {
            InfoPrintf(L"\nRELOCATIONS #%hX\n", (unsigned short)isec);
            unsigned long ibRel = sh.PointerToRelocations + MemberSeekBase;
            if (cbFileDump < ibRel + sh.NumberOfRelocations * 10) {
                Warning(NULL, 0xfbe, L"RELOCATIONS");
            } else {
                FileSeek(FileReadHandle, ibRel, SEEK_SET);
                if (FDftObject())
                    DumpRelocations(pds, &sh, sh.NumberOfRelocations, pb, cbData, RCT_NORMAL, 0);
            }
        }
        if (dft == DFT_PE32 || dft == DFT_PE32PLUS) {
            unsigned long rvaDir = pds->ddDebug.VirtualAddress;
            if (rvaDir != 0 && sh.VirtualAddress <= rvaDir && rvaDir - sh.VirtualAddress < sh.SizeOfRawData) {
                if (pimageDump->fDumpHeaders)
                    DumpDebugDirectories(pds, &sh);
                DumpDebugData(pds, &sh, 0);
            }
            if (pimageDump->fDumpClrHeader) {
                unsigned long rva = pds->ddCom.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpComHeader(pds, &sh);
            }
            if (pimageDump->fDumpDependents) {
                unsigned long rva = pds->ddImport.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpDependencies(pds, &sh);
                rva = pds->ddDelayImport.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpDelayLoadDependencies(pds, &sh);
            }
            if (pimageDump->fDumpExports) {
                unsigned long rva = pds->ddExport.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpExports(pds, &sh);
            }
            if (pimageDump->fDumpImports) {
                unsigned long rva = pds->ddImport.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpImports(pds, &sh);
                rva = pds->ddDelayImport.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpDelayLoadImports(pds, &sh);
            }
            if (pimageDump->fDumpLoadConfig) {
                unsigned long rva = pds->ddLoadConfig.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpLoadConfig(pds, &sh);
            }
            if (pimageDump->fDumpPdata) {
                unsigned long rva = pds->ddException.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpFunctionTable(FileReadHandle, pds, pimageDump);
            }
            if (pimageDump->fDumpTls) {
                unsigned long rva = pds->ddTls.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData)
                    DumpTLS(pds, &sh);
            }
            if (pimageDump->fDumpRelocations) {
                unsigned long rva = pds->ddReloc.VirtualAddress;
                if (rva != 0 && sh.VirtualAddress <= rva && rva - sh.VirtualAddress < sh.SizeOfRawData) {
                    InfoPrintf(L"\nBASE RELOCATIONS #%hX\n", (unsigned short)isec);
                    unsigned char* pbBlock = pb + (pds->ddReloc.VirtualAddress - sh.VirtualAddress);
                    for (unsigned long cbLeft = pds->ddReloc.Size; cbLeft != 0;) {
                        IMAGE_BASE_RELOCATION* pbr = (IMAGE_BASE_RELOCATION*)pbBlock;
                        unsigned long rvaPage = pbr->VirtualAddress;
                        unsigned long cbBlock = pbr->SizeOfBlock;
                        if (cbBlock == 0)
                            break;
                        // the page the block refers to, gathered across sections into a zero-filled buffer
                        unsigned char rgbPage[0x100f];
                        memset(rgbPage, 0, sizeof(rgbPage));
                        unsigned long rvaCur = rvaPage;
                        if (rvaCur < pds->rgsh[0].VirtualAddress)
                            rvaCur = pds->rgsh[0].VirtualAddress;
                        while (rvaCur < rvaPage + 0x100f) {
                            IMAGE_SECTION_HEADER* pshPage = PImgSectHdrFromRva(pds, rvaCur);
                            if (pshPage == NULL)
                                break;
                            unsigned long off = rvaCur - pshPage->VirtualAddress;
                            unsigned long cbCopy = pshPage->SizeOfRawData < off ? 0 : pshPage->SizeOfRawData - off;
                            if (rvaPage + 0x100f - rvaCur < cbCopy)
                                cbCopy = rvaPage + 0x100f - rvaCur;
                            FileSeek(FileReadHandle, pshPage->PointerToRawData + off, SEEK_SET);
                            FileRead(FileReadHandle, rgbPage + (rvaCur - rvaPage), cbCopy);
                            rvaCur = ((pshPage->Misc.VirtualSize - 1 + pshPage->VirtualAddress) /
                                          pimageDump->optHdr.SectionAlignment + 1) * pimageDump->optHdr.SectionAlignment;
                            if (rvaPage + 0x100f <= rvaCur)
                                break;
                        }
                        DumpBaseRelocations(pds, pbr, (unsigned short*)(pbBlock + 8), rgbPage);
                        pbBlock += cbBlock;
                        cbLeft -= cbBlock;
                    }
                }
            }
        }
        if (pimageDump->fDumpLinenumbers && sh.NumberOfLinenumbers != 0) {
            InfoPrintf(L"\nLINENUMBERS #%hX\n", (unsigned short)isec);
            unsigned long ibLine = sh.PointerToLinenumbers + MemberSeekBase;
            if (cbFileDump < ibLine + sh.NumberOfLinenumbers * 6)
                Warning(NULL, 0xfbe, L"LINENUMBERS");
            else
                DumpLinenumbers(pds, sh.NumberOfLinenumbers, (short)isec, &sh);
        }
        if (!fMapped && pb != NULL)
            HeapFree(Heap::hheap, 0, pb);
    }
}

// @ 0x00445c30 regs: eax = rgsymIn, ebx = rgsymEx
void ConvertRgImgSymToRgImgSymEx(IMAGE_SYMBOL* rgsymIn, unsigned long csym, IMAGE_SYMBOL_EX* rgsymEx)
{
    const unsigned char* pb = (const unsigned char*)rgsymIn;
    unsigned long isym = 0;
    while (isym < csym) {
        IMAGE_SYMBOL_EX* psymOut = &rgsymEx[isym];
        psymOut->N.Name.Short = *(unsigned long*)pb;
        psymOut->N.Name.Long = *(unsigned long*)(pb + 4);
        psymOut->Value = *(unsigned long*)(pb + 8);
        unsigned short sec = *(unsigned short*)(pb + 0xc);
        psymOut->SectionNumber = sec < 0xff00 ? (long)sec : (long)(short)sec;
        psymOut->Type = *(unsigned short*)(pb + 0xe);
        psymOut->StorageClass = pb[0x10];
        psymOut->NumberOfAuxSymbols = pb[0x11];
        isym++;
        unsigned char naux = pb[0x11];
        if (strncmp((const char*)pb, ".file", 5) == 0) {
            memcpy(&rgsymEx[isym], pb + 0x12, naux * 0x12);
            isym += naux;
            for (unsigned char i = 0; i < naux; i++) {
                IMAGE_SYMBOL_EX* paux = &rgsymEx[isym - naux + i];
                const unsigned char* pbAux = pb + (i + 1) * 0x12;
                ((unsigned long*)paux)[0] = *(unsigned long*)pbAux;
                ((unsigned long*)paux)[1] = *(unsigned long*)(pbAux + 4);
                ((unsigned long*)paux)[2] = *(unsigned long*)(pbAux + 8);
                ((unsigned long*)paux)[3] = *(unsigned long*)(pbAux + 0xc);
                *(unsigned short*)((unsigned char*)paux + 0x10) = *(unsigned short*)(pbAux + 0x10);
            }
        }
        pb += naux * 0x12 + 0x12;
    }
}

// @ 0x00445d30
IMAGE_SYMBOL_EX* FetchNextSymbol(IMAGE_SYMBOL_EX** ppsym)
{
    IMAGE_SYMBOL sym;
    FileRead(FileReadHandle, &sym, 0x12);
    symFetched.N.Name.Short = *(unsigned long*)&sym.N;
    symFetched.N.Name.Long = *((unsigned long*)&sym.N + 1);
    symFetched.Value = sym.Value;
    symFetched.SectionNumber = (unsigned short)sym.SectionNumber < 0xff00 ? (long)(unsigned short)sym.SectionNumber
                                                                           : (long)sym.SectionNumber;
    symFetched.Type = sym.Type;
    symFetched.StorageClass = sym.StorageClass;
    symFetched.NumberOfAuxSymbols = sym.NumberOfAuxSymbols;
    return &symFetched;
}

// @ 0x00445df0 regs: edi = pds
void DumpSecContribMap(const DUMPSTATE* pds)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"DumpSecContribMap";
    InfoPuts(L"\n  Address       RVA               Size\n  ------------- -------- -------- ----------\n");
    EnumContrib* penum = NULL;
    if (pds->pdbi->QuerySecContribEnum(&penum)) {
        while (penum->FNext()) {
            SECCONTRIB sc;
            penum->Get(&sc);
            if (sc.isect != 0 && sc.isect < pds->cLsn) {
                InfoPrintf(L"  %04X:%08X %08X %08X %10u", sc.isect, sc.off, pds->rgibLsn[sc.isect - 1] + sc.off, sc.cb,
                           sc.imod);
                FPrintSymbolName(pds, L" ", pds->rgibLsn[sc.isect - 1] + sc.off);
                InfoPutc(L'\n');
            }
        }
        penum->Release();
        szPhase = szPhaseSave;
    }
}

// @ 0x00445f30 regs: ecx = pds
void DumpSymbolMap(const DUMPSTATE* pds)
{
    unsigned long isym = 0;
    szPhase = L"DumpSymbolMap";
    InfoPuts(L"\nSYMBOL MAP\n");
    IMAGE_SYMBOL_EX* pNext = pds->rgsym;
    if (pds->cSyms == 0)
        return;
    do {
        IMAGE_SYMBOL_EX* psym;
        isym++;
        if (pNext == NULL) {
            psym = FetchNextSymbol(&pNext);
        } else {
            psym = pNext;
            pNext++;
        }
        for (unsigned short naux = psym->NumberOfAuxSymbols; naux != 0; naux--) {
            if (pNext == NULL) {
                unsigned char rgb[0x12];
                FileRead(FileReadHandle, rgb, 0x12);
            } else {
                pNext++;
            }
            isym++;
        }
        if (0 < psym->SectionNumber && psym->StorageClass == IMAGE_SYM_CLASS_EXTERNAL) {
            const char* pszName;
            if (psym->N.Name.Short == 0) {
                pszName = (const char*)(psym->N.Name.Long + szStringTable);
            } else {
                ((unsigned long*)&ShortName)[0] = psym->N.Name.Short;
                ((unsigned long*)&ShortName)[1] = psym->N.Name.Long;
                ((unsigned char*)&ShortName)[8] = 0;
                pszName = (const char*)&ShortName;
            }
            if (*pszName == '_')
                pszName++;
            InfoPrintf(L"%08X", psym->Value);
            unsigned long cb;
            if (isym + 1 < pds->cSyms && pNext->SectionNumber == psym->SectionNumber) {
                cb = pNext->Value - psym->Value;
            } else {
                const IMAGE_SECTION_HEADER* pshSym = &pds->rgsh[psym->SectionNumber - 1];
                cb = pshSym->VirtualAddress + pshSym->Misc.VirtualSize - psym->Value;
            }
            InfoPrintf(L" , %8u", cb);
            InfoPrintf(L", %S\n", pszName);
        }
    } while (isym < pds->cSyms);
}

// @ 0x004460f0 regs: edx = psym
const wchar_t* SzClass(IMAGE_SYMBOL_EX* psym)
{
    unsigned int sc = psym->StorageClass;
    if (sc >= 0x100)
        return NULL;
    if (sc == 0xff)
        return L"EndOfFunction";
    switch (sc) {
    case 0: return L"NoClass";
    case 1: return L"AutoVar";
    case 2: return L"External";
    case 3: return L"Static";
    case 4: return L"RegisterVar";
    case 5: return L"ExternalDef";
    case 6: return L"Label";
    case 7: return L"UndefinedLabel";
    case 8: return L"MemberOfStruct";
    case 9: return L"FunctionArg";
    case 10: return L"StructTag";
    case 0xb: return L"MemberOfUnion";
    case 0xc: return L"UnionTag";
    case 0xd: return L"TypeDefinition";
    case 0xe: return L"UndefinedStatic";
    case 0xf: return L"EnumTag";
    case 0x10: return L"MemberOfEnum";
    case 0x11: return L"RegisterParam";
    case 0x12: return L"BitField";
    case 0x44: return L"Far External";
    case 100:
        if (psym->N.ShortName[1] == 'b')
            return L"BeginBlock";
        if (psym->N.ShortName[1] != 'e')
            return L".bb or.eb";
        return L"EndBlock";
    case 0x65:
        if (psym->N.ShortName[1] == 'b')
            return L"BeginFunction";
        if (psym->N.ShortName[1] != 'e')
            return L".bf or.ef";
        return L"EndFunction";
    case 0x66: return L"EndOfStruct";
    case 0x67: return L"Filename";
    case 0x68: return L"Section";
    case 0x69: return L"WeakExternal";
    case 0x6b: return L"clr Token";
    }
    return NULL;
}

// @ 0x004462e0 regs: eax = szOut
void DumpSymbolInfo(IMAGE_SYMBOL_EX* psym, wchar_t* szOut, unsigned int cch)
{
    const wchar_t* szSect;
    if (psym->SectionNumber == -2) {
        szSect = L"DEBUG  ";
    } else if (psym->SectionNumber == -1) {
        szSect = L"ABS    ";
    } else {
        if (psym->SectionNumber != 0) {
            _swprintf_c(szOut, 0x100, L"SECT%hX ", psym->SectionNumber);
            if (0 < psym->SectionNumber && psym->SectionNumber < 0x10)
                wcscat_s(szOut, 0x100, L" ");
            goto LType;
        }
        szSect = L"UNDEF  ";
    }
    wcscpy_s(szOut, 0x100, szSect);
LType:
    size_t cchUsed = wcslen(szOut);
    rsize_t cchLeft = 0x100 - cchUsed;
    wchar_t* pwch = szOut + cchUsed;
    const wchar_t* szBase;
    switch (psym->Type & 0xf) {
    case 0: szBase = L"notype"; break;
    case 1: szBase = L"void"; break;
    case 2: szBase = L"char"; break;
    case 3: szBase = L"short"; break;
    case 4: szBase = L"int"; break;
    case 5: szBase = L"long"; break;
    case 6: szBase = L"float"; break;
    case 7: szBase = L"double"; break;
    case 8: szBase = L"struct"; break;
    case 9: szBase = L"union"; break;
    case 10: szBase = L"enum"; break;
    case 0xb: szBase = L"moe"; break;
    case 0xc: szBase = L"byte"; break;
    case 0xd: szBase = L"word"; break;
    case 0xe: szBase = L"uint"; break;
    case 0xf: szBase = L"dword"; break;
    default: szBase = L"????"; break;
    }
    wcscpy_s(pwch, cchLeft, szBase);
    wcscat_s(pwch, cchLeft, L" ");
    unsigned int cchLine = (unsigned int)wcslen(pwch);
    size_t cchRest = cchLeft - cchLine;
    pwch += cchLine;
    short shift = 0xe;
    for (int i = 6; i != 0; i--, shift -= 2) {
        unsigned int dt = (psym->Type >> (shift & 0x1f)) & 3;
        if (dt == 1) {
            cchLine += _swprintf_c(pwch, cchRest, L"*");
            cchRest -= 1;
            pwch += 1;
        } else if (dt != 0) {
            cchLine += _swprintf_c(pwch, cchRest, dt == 3 ? L"[]" : L"()");
            cchRest -= 2;
            pwch += 2;
        }
    }
    if (cchLine < 0xc) {
        unsigned int cchPad = 0xc - cchLine;
        for (unsigned int i = 0; i < cchPad; i++)
            pwch[i] = L' ';
        pwch += cchPad;
        cchRest -= cchPad;
    }
    *pwch++ = L' ';
    cchRest--;
    const wchar_t* szClass = SzClass(psym);
    if (szClass == NULL) {
        int n = _swprintf_c(pwch, cchRest, L"0x%hx ", psym->StorageClass);
        cchRest -= n;
        pwch += n;
        szClass = L"UNKNOWN SYMBOL CLASS";
    }
    wcscpy_s(pwch, cchRest, szClass);
}

// @ 0x00446570 regs: esi = psym
void DumpSymbolTableEntry(IMAGE_SYMBOL_EX* psym)
{
    wchar_t szInfo[0x100];
    InfoPrintf(L"%08X ", psym->Value);
    DumpSymbolInfo(psym, szInfo, 0x100);
    InfoPrintf(L"%-32s | ", szInfo);
    DumpNamePsym(L"%s\n", psym);
}

// @ 0x004465e0 regs: esi = paux
void DumpComdatSelection(IMAGE_AUX_SYMBOL_N* paux, IMAGE_SYMBOL_EX* psym)
{
    const wchar_t* szPick;
    InfoPrintf(L"selection % 4hX", paux->Section.Selection);
    switch (paux->Section.Selection) {
    case 1: szPick = L"no duplicates"; break;
    case 2: szPick = L"any"; break;
    case 3: szPick = L"same size"; break;
    case 4: szPick = L"exact match"; break;
    case 5: szPick = L"associative Section"; goto LAssoc;
    case 6: szPick = L"largest"; break;
    case 7: szPick = L"newest"; break;
    case 8: szPick = L"associative Symbol"; goto LAssoc;
    default: szPick = L"unknown"; break;
    }
    InfoPrintf(L" (pick %s)", szPick);
    return;
LAssoc:
    InfoPrintf(L" (pick %s 0x%hX)", szPick, (paux->Section.HighNumber << 16) | paux->Section.Number);
}

// @ 0x004466e0 regs: eax = paux
void DumpFunctionAuxSym(IMAGE_AUX_SYMBOL_N* paux)
{
    InfoPrintf(L"tag index %08X size %08X lines %08X next function %08X\n", paux->Function.TagIndex,
               paux->Function.TotalSize, paux->Function.PointerToLinenumber, paux->Function.PointerToNextFunction);
}

// @ 0x00446700 regs: none (the arguments are folded)
void DumpPerAppDomainAuxSym(IMAGE_AUX_SYMBOL_N* paux, IMAGE_SYMBOL_EX* psym)
{
    DumpComdatSelection(paux, psym);
    InfoPutc(L'\n');
}

// @ 0x00446730 regs: eax = paux, ecx = psym
void DumpAuxSymbolTableEntry(const DUMPSTATE* pds, IMAGE_SYMBOL_EX* psym, unsigned short iaux,
                             IMAGE_AUX_SYMBOL_EX* paux, IMAGE_SYMBOL_EX* psymFirst)
{
    unsigned char* pb = (unsigned char*)paux;
    InfoPuts(L"    ");
    long sec = psym->SectionNumber;
    switch (psym->StorageClass) {
    case IMAGE_SYM_CLASS_EXTERNAL:
        if (sec == -1) {
            DumpPerAppDomainAuxSym((IMAGE_AUX_SYMBOL_N*)paux, psym);
            return;
        }
        break;
    case IMAGE_SYM_CLASS_STATIC:
        if ((psym->Value == 0 || !FDftObject()) && 0 < sec && psym->Type == 0 &&
            (psym->N.ShortName[0] == '.' || *(unsigned long*)pb != 0)) {
            if ((iaux & 0xffff) == 0) {
                InfoPrintf(L"Section length % 4X, #relocs % 4hX, #linenums % 4hX", *(unsigned long*)pb,
                           *(unsigned short*)(pb + 4), *(unsigned short*)(pb + 6));
                InfoPrintf(L", checksum %8X", *(unsigned long*)(pb + 8));
                if (pds->rgsh[sec - 1].Characteristics & IMAGE_SCN_LNK_COMDAT) {
                    InfoPrintf(L", ");
                    DumpComdatSelection((IMAGE_AUX_SYMBOL_N*)paux, psym);
                }
                InfoPutc(L'\n');
                return;
            }
            if ((iaux & 0xffff) == 1) {
                InfoPrintf(L"Relocation CRC %08X\n", *(unsigned long*)pb);
                return;
            }
        }
        break;
    case IMAGE_SYM_CLASS_STRUCT_TAG:
    case IMAGE_SYM_CLASS_UNION_TAG:
    case IMAGE_SYM_CLASS_ENUM_TAG:
        InfoPrintf(L"tag index %08X size %08X\n", *(unsigned long*)pb, *(unsigned long*)(pb + 4));
        return;
    case IMAGE_SYM_CLASS_BLOCK:
    case IMAGE_SYM_CLASS_FUNCTION:
        InfoPrintf(L"line# %04hx", *(unsigned short*)(pb + 4));
        if (strncmp((const char*)psym->N.ShortName, ".b", 2) == 0)
            InfoPrintf(L" end %08X", *(unsigned long*)(pb + 0xc));
        InfoPutc(L'\n');
        return;
    case IMAGE_SYM_CLASS_END_OF_STRUCT:
        InfoPrintf(L"tag index %08X size %08X\n", *(unsigned long*)pb, *(unsigned long*)(pb + 4));
        return;
    case IMAGE_SYM_CLASS_FILE:
        InfoPrintf(L"%-18.18s\n", pb);
        return;
    default:
        if ((psym->Type & 0x30) == 0x30) {
            InfoPuts(L"Array Bounds ");
            unsigned short* pw = (unsigned short*)(pb + 8);
            for (int i = 4; i != 0; i--, pw++) {
                if (*pw != 0)
                    InfoPrintf(L"[%04X]", *pw);
            }
            for (int i = 0x12; i != 0; i--, pb++) {
                InfoPrintf(L"%1X", *pb >> 4);
                InfoPrintf(L"%1X ", *pb & 0xf);
            }
        }
        InfoPutc(L'\n');
        return;
    case IMAGE_SYM_CLASS_WEAK_EXTERNAL:
        InfoPrintf(L"Default index %8X", *(unsigned long*)pb);
        switch (*(unsigned long*)(pb + 4)) {
        case 1: InfoPuts(L" No library search\n"); break;
        case 2: InfoPuts(L" library search\n"); break;
        case 3: InfoPuts(L" Alias record\n"); break;
        default: InfoPuts(L" Unknown\n"); break;
        }
        return;
    case 0x6b:
        InfoPrintf(L"Symbol index %8X\n", *(unsigned long*)(pb + 2));
        return;
    }
    DumpFunctionAuxSym((IMAGE_AUX_SYMBOL_N*)paux);
}

// @ 0x00446ad0
void DumpCoffSymbols(const DUMPSTATE* pds)
{
    szPhase = L"DumpCoffSymbols";
    if (pds->ibSymTab != 0 && pds->cSyms != 0) {
        InfoPuts(L"\nCOFF SYMBOL TABLE\n");
        unsigned long isym = 0;
        IMAGE_SYMBOL_EX* psym = pds->rgsym;
        while (isym < pds->cSyms) {
            IMAGE_SYMBOL_EX* psymNext = psym + 1;
            InfoPrintf(L"%03X ", isym);
            isym++;
            DumpSymbolTableEntry(psym);
            unsigned char naux = psym->NumberOfAuxSymbols;
            if (naux != 0) {
                if (strncmp((const char*)psym->N.ShortName, ".file", 5) == 0) {
                    InfoPrintf(L"    %.*S\n", naux * 0x14, (const char*)psymNext);
                    psymNext = (IMAGE_SYMBOL_EX*)((char*)psymNext + naux * 0x14);
                } else {
                    for (unsigned short iaux = 0; iaux < naux; iaux++) {
                        DumpAuxSymbolTableEntry(pds, psym, iaux, (IMAGE_AUX_SYMBOL_EX*)psymNext, psym);
                        psymNext++;
                    }
                }
                isym += naux;
            }
            psym = psymNext;
        }
        InfoPrintf(L"\nString Table Size = 0x%X bytes\n", cbStringTable);
    }
}

// @ 0x00446c00 regs: edi = pds
void ReadStringsAndSymbols(DUMPSTATE* pds, int fd, const wchar_t* szFile)
{
    if (pds->ibSymTab != 0 && pds->cSyms != 0) {
        szPhase = L"ReadStringsAndSymbols:LoadString";
        LoadStrings(pds, szFile, (dft == DFT_EXT_COFF_OBJECT) * 2 + 0x12);
        szPhase = L"ReadStringsAndSymbols:ReadSymbol";
        pds->rgsym = ReadSymbolTableEx(fd, pds->ibSymTab, pds->cSyms, dft == DFT_EXT_COFF_OBJECT, false);
        return;
    }
    pds->rgsym = NULL;
}

// @ 0x00446c80 regs: eax = pds, ecx = &hdr, edx = pcbHdr
void InitializeDumpstateFromHeader(DUMPSTATE* pds, const LinkerInputFileHeaderInfo& hdr, unsigned long* pcbHdr)
{
    if (hdr.kind == 1) {
        *pcbHdr = 0x14;
        pds->wMachine = hdr.coff.Machine;
        pds->cSections = hdr.coff.cSections;
        pds->cbOptHdr = hdr.coff.cbOptHdr;
        pds->dwCharacteristics = hdr.coff.Characteristics;
        pds->cSyms = hdr.coff.cSyms;
        pds->ibSymTab = hdr.coff.ibSymTab;
        pds->dwTimeDateStamp = hdr.coff.TimeDateStamp;
        return;
    }
    *pcbHdr = 0x38;
    pds->wMachine = hdr.big.Machine;
    pds->cSections = hdr.big.cSections;
    pds->cbOptHdr = 0;
    pds->dwCharacteristics = 0;
    pds->cSyms = hdr.big.cSyms;
    pds->ibSymTab = hdr.big.ibSymTab;
    pds->dwTimeDateStamp = hdr.big.TimeDateStamp;
}

// @ 0x00446d20 regs: eax = szName
void DumpCOFFObject(const LinkerInputFileHeaderInfo& hdr, bool fArchiveMember, const wchar_t* szName)
{
    DUMPSTATE ds;
    memset(&ds, 0, sizeof(ds));
    unsigned long cbHdr;
    if (FValidFileHdr(szName, hdr)) {
        InitializeDumpstateFromHeader(&ds, hdr, &cbHdr);
        ReadOptionalHeader(&ds);
        if (!fArchiveMember)
            DumpFileType((ds.dwCharacteristics >> 13) & 1);
        ReadSectionHeaders(&ds, 0, cbHdr);
        DumpHeaders(&ds);
        ReadStringsAndSymbols(&ds, FileReadHandle, szName);
        DumpSections(&ds, fArchiveMember);
        if (pimageDump->fDumpSymbols)
            DumpCoffSymbols(&ds);
        if (ds.rgsym != NULL) {
            fSymFree2 = false;
            fSymFree1 = false;
            ds.rgsym = NULL;
        }
        if (ds.rgsh != NULL)
            HeapFree(Heap::hheap, 0, ds.rgsh);
        if (fStringsLoaded) {
            fStringsFree = false;
            fStringsLoaded = false;
        }
    }
}

// @ 0x00446e30 regs: ebx = plib
void DumpMemberHeader(LIB* plib, IMAGE_ARCHIVE_MEMBER_HEADER hdr, unsigned long ibMember)
{
    unsigned __int64 ullDate;
    unsigned short wMode;
    unsigned long cbSize;
    char szName[16];
    memcpy(szName, hdr.Name, 16);
    szPhase = L"DumpMemberHeader";
    sscanf_s((const char*)hdr.Date, "%I64u", &ullDate);
    sscanf_s((const char*)hdr.Mode, "%ho", &wMode);
    sscanf_s((const char*)hdr.Size, "%u", &cbSize);
    InfoPrintf(L"\nArchive member name at %X: %.16S", ibMember, szName);
    if (plib != NULL && szName[0] == '/') {
        wchar_t* szLong = ExpandMemberName(plib->szLongNames, (unsigned char*)szName);
        InfoPrintf(L"%s", szLong != NULL ? szLong : L"member corrupt");
        HeapFree(Heap::hheap, 0, szLong);
    }
    InfoPutc(L'\n');
    InfoPrintf(L"%8X time/date", (unsigned long)ullDate);
    __time64_t t = (__time64_t)ullDate;
    const wchar_t* szTime = _wctime64(&t);
    if (szTime == NULL)
        InfoPutc(L'\n');
    else
        InfoPrintf(L" %s", szTime);
    unsigned short wUid;
    if (memcmp(hdr.UserID, "      ", 6) == 0) {
        InfoPuts(L"        ");
    } else {
        sscanf_s((const char*)hdr.UserID, "%hu", &wUid);
        InfoPrintf(L"%8hX", wUid);
    }
    InfoPuts(L" uid\n");
    unsigned short wGid;
    if (memcmp(hdr.GroupID, "      ", 6) == 0) {
        InfoPuts(L"        ");
    } else {
        sscanf_s((const char*)hdr.GroupID, "%hu", &wGid);
        InfoPrintf(L"%8hX", wGid);
    }
    InfoPuts(L" gid\n");
    InfoPrintf(L"%8ho mode\n%8X size\n", wMode, cbSize);
    if (hdr.EndHeader[0] != 0x60 || hdr.EndHeader[1] != '\n')
        InfoPuts(L"in");
    InfoPuts(L"correct header end\n");
}

// @ 0x004471a0 regs: ebx = plib
void DumpSpecialLinkerInterfaceMembers(LIB* plib)
{
    szPhase = L"DumpSpecialLinkerInterfaceMembers";
    MemberSeekBase = 8;
    MemberSize = 0;
    IMAGE_ARCHIVE_MEMBER_HEADER* phdr = ReadArchiveMemberHeader(FileReadHandle);
    if (memcmp(phdr->Name, IMAGE_ARCHIVE_LINKER_MEMBER, 16) != 0) {
        if (Tool != TOOL_DUMPBIN) {
            Warning(NULL, 0xfa3, plib->szFile);
            return;
        }
    }
    if (pimageDump->wLinkerMember & 1)
        DumpMemberHeader(plib, *phdr, 8);
    // first linker member: big-endian count, offsets, then the names
    unsigned long cSyms;
    FileRead(FileReadHandle, &cSyms, 4);
    cSyms = _byteswap_ulong(cSyms);
    plib->cSyms = cSyms;
    if (cSyms > 0xfffffff7)
        Fatal(NULL, LNK_OUTOFMEMORY);
    if (cSyms + 1 > 0x3ffffffe || (plib->rgibMember1 = (unsigned long*)HeapAlloc(Heap::hheap, 0, (cSyms + 1) * 4)) == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileRead(FileReadHandle, plib->rgibMember1, cSyms * 4);
    unsigned long cbNames = (MemberSize - cSyms * 4) + 0x44 - 4;
    plib->szNames = (char*)HeapAlloc(Heap::hheap, 0, cbNames);
    if (plib->szNames == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileRead(FileReadHandle, plib->szNames, cbNames - 0x40);
    if (pimageDump->wLinkerMember & 1) {
        InfoPrintf(L"\n    %u public symbols\n\n", plib->cSyms);
        const char* pszSym = plib->szNames;
        for (unsigned long i = 0; i < plib->cSyms; i++) {
            InfoPrintf(L" %8X ", sgetl(&plib->rgibMember1[i]));
            InfoPrintf(L"%S\n", pszSym);
            pszSym += strlen(pszSym) + 1;
        }
    }
    unsigned long ibNext = MemberSeekBase + MemberSize;
    if (ibNext & 1)
        ibNext++;
    IMAGE_ARCHIVE_MEMBER_HEADER hdr2;
    FileSeek(FileReadHandle, ibNext, SEEK_SET);
    FileRead(FileReadHandle, &hdr2, sizeof(hdr2));
    if (memcmp(hdr2.Name, IMAGE_ARCHIVE_LINKER_MEMBER, 16) == 0) {
        phdr = ReadArchiveMemberHeader(FileReadHandle);
        if (pimageDump->wLinkerMember & 2)
            DumpMemberHeader(plib, *phdr, ibNext);
        plib->flags |= 1;
        FreePv(plib->rgibMember1);
        unsigned long cMembers;
        FileRead(FileReadHandle, &cMembers, 4);
        if (cMembers > 0xfffffff7)
            Fatal(NULL, LNK_OUTOFMEMORY);
        plib->rgibMember1 = (unsigned long*)PvAlloc(cMembers * 4);
        FileRead(FileReadHandle, plib->rgibMember1, cMembers * 4);
        FileRead(FileReadHandle, &plib->cSyms, 4);
        plib->rgiMember2 = PvAlloc(plib->cSyms * 2);
        FileRead(FileReadHandle, plib->rgiMember2, plib->cSyms * 2);
        long ibHere = FileTell(FileReadHandle);
        unsigned long cbNames2 = ibNext + MemberSize - ibHere + 0x44;
        plib->szNames = (char*)PvAlloc(cbNames2);
        FileRead(FileReadHandle, plib->szNames, cbNames2 - 0x44);
        if (pimageDump->wLinkerMember & 2) {
            InfoPrintf(L"\n    %u offsets\n\n", cMembers);
            for (unsigned long i = 1; i <= cMembers; i++)
                InfoPrintf(L" %8X %8X\n", i, plib->rgibMember1[i - 1]);
            InfoPrintf(L"\n    %u public symbols\n\n", plib->cSyms);
            const char* pszSym = plib->szNames;
            for (unsigned long i = 0; i < plib->cSyms; i++) {
                InfoPrintf(L" %8hX ", ((unsigned short*)plib->rgiMember2)[i]);
                InfoPrintf(L"%S\n", pszSym);
                pszSym += strlen(pszSym) + 1;
            }
        }
    }
    plib->rgszSym = (char**)PvAlloc(plib->cSyms * 4);
    char* pszName = plib->szNames;
    for (unsigned long i = 0; i < plib->cSyms; i++) {
        plib->rgszSym[i] = pszName;
        pszName += strlen(pszName) + 1;
    }
    // the longnames member, if there is one
    unsigned long ibLong = MemberSeekBase + MemberSize;
    if (ibLong & 1)
        ibLong++;
    IMAGE_ARCHIVE_MEMBER_HEADER hdr3;
    FileSeek(FileReadHandle, ibLong, SEEK_SET);
    FileRead(FileReadHandle, &hdr3, sizeof(hdr3));
    if (memcmp(hdr3.Name, IMAGE_ARCHIVE_LONGNAMES_MEMBER, 16) == 0) {
        phdr = ReadArchiveMemberHeader(FileReadHandle);
        if (pimageDump->wLinkerMember & 2)
            DumpMemberHeader(plib, *phdr, ibLong);
        plib->szLongNames = (char*)PvAlloc(MemberSize);
        FileRead(FileReadHandle, plib->szLongNames, MemberSize);
        return;
    }
    plib->szLongNames = NULL;
}

// @ 0x004478e0
void DumpImportObject(int fd, const IMPORT_OBJECT_HEADER& hdr)
{
    Buffer buf;
    const char* szSym;
    if (hdr.SizeOfData == 0) {
        szSym = "<Invalid Header>";
    } else {
        buf.grow(hdr.SizeOfData);
        FileRead(fd, buf.pb, hdr.SizeOfData);
        szSym = (const char*)buf.pb;
    }
    if (pimageDump->fDumpExports) {
        size_t cch = strlen(szSym) + 1;
        char* szCopy = (char*)HeapAlloc(Heap::hheap, 0, cch);
        if (szCopy == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        memcpy(szCopy, szSym, cch);
        bool fData = hdr.NameType == 0;
        if (rgexport.c + 1U < 0x15555556 && rgexport.setSize(rgexport.c + 1U)) {
            EXPORT* pexp = &rgexport.rg[rgexport.c - 1];
            pexp->szName = szCopy;
            pexp->ulOrdinal = hdr.Ordinal;
            pexp->fByOrdinal = fData;
        }
    }
    if (pimageDump->fDumpHeaders)
        return;
    wchar_t* szDll = WszDupUtf8(szSym + strlen(szSym) + 1);
    wchar_t* szName = SzOutputSymbolName(szSym, false);
    const wchar_t* szType;
    switch (hdr.Type) {
    case 0: szType = L"code"; break;
    case 1: szType = L"data"; break;
    case 2: szType = L"const"; break;
    default: szType = L"unknown"; break;
    }
    const wchar_t* szNameType;
    switch (hdr.NameType) {
    case 0: szNameType = L"ordinal"; break;
    case 1: szNameType = L"name"; break;
    case 2: szNameType = L"no prefix"; break;
    case 3: szNameType = L"undecorate"; break;
    default: szNameType = L"unknown"; break;
    }
    InfoPrintf(L"\n  Version      : %hX\n  Machine      : %hX (%s)\n  TimeDateStamp: %08X", hdr.Version, hdr.Machine,
               SzCoffMachine(hdr.Machine), hdr.TimeDateStamp);
    __time64_t t = hdr.TimeDateStamp;
    const wchar_t* szTime = _wctime64(&t);
    if (szTime == NULL)
        InfoPutc(L'\n');
    else
        InfoPrintf(L" %s", szTime);
    InfoPrintf(L"  SizeOfData   : %08X\n  DLL name     : %s\n  Symbol name  : %s\n  Type         : %s\n"
               L"  Name type    : %s\n",
               hdr.SizeOfData, szDll, szName, szType, szNameType);
    HeapFree(Heap::hheap, 0, szDll);
    HeapFree(Heap::hheap, 0, szName);
    bool fUnderscore = hdr.Machine == 0x14c || hdr.Machine == 0x1a6;
    switch (hdr.NameType) {
    case 0:
        InfoPrintf(L"  Ordinal      : %hu\n", hdr.Ordinal);
        break;
    case 2:
    case 3:
        if (*szSym == '?' || *szSym == '@' || (fUnderscore && *szSym == '_'))
            szSym++;
        if (hdr.NameType == 3) {
            char* pchAt = strchr((char*)szSym, '@');
            if (pchAt != NULL)
                *pchAt = '\0';
        }
        // fall through
    case 1: {
        wchar_t* szWide = WszDupUtf8(szSym);
        InfoPrintf(L"  Hint         : %hu\n  Name         : %s\n", hdr.Ordinal, szWide);
        HeapFree(Heap::hheap, 0, szWide);
        break;
    }
    }
}

// @ 0x00447cd0 regs: eax = szName, ebx = pfHdr
void DumpObjectFile(bool fArchiveMember, const wchar_t* szName)
{
    union {
        LinkerInputFileHeaderInfo hdr;
        IMPORT_OBJECT_HEADER imp;
        ANON_OBJECT_HEADER2 anon;
    } u;
    dft = DFT_UNKNOWN;
    ReadFileHeader(FileReadHandle, szName, &u.hdr, NULL);
    switch (u.hdr.kind) {
    case 1:
        dft = DFT_COFF_OBJECT;
        DumpCOFFObject(u.hdr, fArchiveMember, szName);
        break;
    case 2:
        dft = DFT_EXT_COFF_OBJECT;
        DumpCOFFObject(u.hdr, fArchiveMember, szName);
        return;
    case 3:
        DumpImportObject(FileReadHandle, u.imp);
        return;
    case 4:
        pimageDump->fDumpSummary = false;
        dft = DFT_ANON_OBJECT;
        if (!fArchiveMember)
            DumpFileType(false);
        if (pimageDump->fDumpHeaders)
            DumpAnonObjHeader(u.anon);
        return;
    }
}

// @ 0x00447da0 regs: ebx = plib
void DumpArchiveMembers(LIB* plib, const wchar_t* szFile)
{
    do {
        IMAGE_ARCHIVE_MEMBER_HEADER* phdr = ReadArchiveMemberHeader(FileReadHandle);
        long ib = FileTell(FileReadHandle) - 0x3c;
        if (pimageDump->fDumpArchiveMembers)
            DumpMemberHeader(plib, *phdr, ib);
        DumpObjectFile(true, szFile);
    } while (MemberSize + 1 + MemberSeekBase < cbFileDump);
}

// @ 0x00447e40
void DumpArchiveExports(void)
{
    if (pimageDump->fDumpExports && rgexport.c != 0) {
        EXPORT* pexp = rgexport.rg;
        EXPORT* pexpEnd = rgexport.rg + rgexport.c;
        InfoPrintf(L"\n     Exports\n\n       ordinal    name\n\n");
        for (; pexp < pexpEnd; pexp++) {
            wchar_t* szOut = SzOutputSymbolName(pexp->szName, false);
            if (pexp->fByOrdinal)
                InfoPrintf(L"              ");
            else
                InfoPrintf(L"         %5u", pexp->ulOrdinal);
            InfoPrintf(L"    %s\n", szOut);
            HeapFree(Heap::hheap, 0, szOut);
        }
    }
}

// @ 0x00447ee0 regs: none
void DumpArchive(const wchar_t* szFile)
{
    szPhase = L"DumpArchive";
    InfoPuts(L"\nFile Type: LIBRARY\n");
    pimageDump->fileHdr.Machine = 0;
    rgexport.setSize(0);
    LIB* plib = pimageDump->PlibNew(szFile, 0);
    DumpSpecialLinkerInterfaceMembers(plib);
    DumpArchiveMembers(plib, szFile);
    DumpArchiveExports();
}

// @ 0x00447f50 regs: ebx = pds
void LoadCoffSymbolTable(DUMPSTATE* pds, unsigned long ibHdr, const wchar_t* szFile)
{
    LinkerInputFileHeaderInfo hdr;   // the 0x20 bytes read from the file
    unsigned long rgdw[8];
    FileSeek(FileReadHandle, ibHdr, SEEK_SET);
    FileRead(FileReadHandle, rgdw, 0x20);
    pds->cSyms = rgdw[1];
    pds->ibSymTab = ibHdr + rgdw[0];
    ReadStringsAndSymbols(pds, FileReadHandle, szFile);
}

// @ 0x00448040 regs: ecx = ec, esi = szBuf
const wchar_t* SzErrorFromEc(PDBErrors ec, wchar_t* szBuf, unsigned int cch)
{
    switch (ec) {
    case 2: return L"Out of Memory";
    case 3: return L"I/O error";
    case 4: return L"File not found";
    case 5: return L"PDB signature mismatch";
    case 6: return L"PDB age mismatch";
    case 0xb: return L"Invalid file format";
    case 0xd: return L"Corrupt PDB";
    case 0x14: return L"DBG timestamp mismatch";
    case 0x19: return L"Bad SYMSRV cache path";
    case 0x1a: return L"SYMSRV cache is full";
    default:
        _itow_s(ec, szBuf, 0xb, 10);
        return szBuf;
    }
}

// @ 0x004480f0
void __cdecl DumpNotifyDebugDir(void* pvClient, int fPdbSide, const IMAGE_DEBUG_DIRECTORY* pdbg)
{
    DUMPSTATE* pds = (DUMPSTATE*)pvClient;
    unsigned long type = pdbg->Type;
    if (type == IMAGE_DEBUG_TYPE_FIXUP) {
        if (!pimageDump->fDumpDisasm)
            return;
    } else if (type < IMAGE_DEBUG_TYPE_OMAP_TO_SRC || type > IMAGE_DEBUG_TYPE_OMAP_FROM_SRC) {
        return;
    }
    const wchar_t* szFile = fPdbSide == 0 ? pds->szDbgPath : pds->szPdbPath;
    int fd = FileOpen(szFile, 0, 0, 0);
    unsigned long cb = pdbg->SizeOfData;
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    FileSeek(fd, pdbg->PointerToRawData, SEEK_SET);
    FileRead(fd, pv, cb);
    if (type == IMAGE_DEBUG_TYPE_FIXUP) {
        pds->rgxfixup = pv;
        pds->cxfixup = cb / 0xc;
    } else if (type == IMAGE_DEBUG_TYPE_OMAP_TO_SRC) {
        pds->rgomap = (OMAP*)pv;
        pds->cOmap = cb >> 3;
    } else if (type == IMAGE_DEBUG_TYPE_OMAP_FROM_SRC) {
        pds->rgomapFrom = (OMAP*)pv;
        pds->cOmapFrom = cb >> 3;
    }
    FileClose(fd, false);
}

// @ 0x00448250
void __cdecl DumpNotifyOpenDBG(void* pvClient, const wchar_t* szDbg, PDBErrors ec, const wchar_t* szResolved)
{
    DUMPSTATE* pds = (DUMPSTATE*)pvClient;
    wchar_t szBuf[11];
    if (ec == 0) {
        pds->szDbgPath = SzDup(szResolved);
        if (pimageDump->fDumpPdbPath)
            Message(0x234b, L"DBG", szDbg);
    } else if (pimageDump->fPdbPathVerbose) {
        Message(0x234c, L"DBG", szDbg, SzErrorFromEc(ec, szBuf, 11));
    }
}

// @ 0x004482f0
void __cdecl DumpNotifyOpenPDB(void* pvClient, const wchar_t* szPdb, PDBErrors ec, const wchar_t* szResolved)
{
    wchar_t szBuf[11];
    if (ec == 0) {
        if (pimageDump->fDumpPdbPath)
            Message(0x234b, L"PDB", szPdb);
    } else if (pimageDump->fPdbPathVerbose) {
        Message(0x234c, L"PDB", szPdb, SzErrorFromEc(ec, szBuf, 11));
    }
}

// @ 0x00448380
PFNDUMPCALLBACK __cdecl PfnDumpQueryCallback(void* pvClient, POVC povc)
{
    switch (povc) {
    case POVC_DEBUGDIR: return (PFNDUMPCALLBACK)DumpNotifyDebugDir;
    case POVC_OPENDBG: return (PFNDUMPCALLBACK)DumpNotifyOpenDBG;
    case POVC_OPENPDB: return (PFNDUMPCALLBACK)DumpNotifyOpenPDB;
    }
    return NULL;
}

// fetches one table of a DBG stream into a newly allocated array
static void* PvReadDbgTable(DBI* pdbi, int dbgtype, unsigned long cbEach, unsigned long* pc)
{
    DBG* pdbg;
    if (!pdbi->OpenDbg(dbgtype, &pdbg))
        return NULL;
    unsigned long c = pdbg->QuerySize();
    *pc = c;
    void* pv = HeapAlloc(Heap::hheap, 0, c * cbEach);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    if (!pdbg->QueryNext(c, pv)) {
        HeapFree(Heap::hheap, 0, pv);
        *pc = 0;
        pv = NULL;
    }
    pdbg->Close();
    return pv;
}

// @ 0x004483b0 regs: eax = pds, ecx = szFile
void InitializeDumpstateFromFile(DUMPSTATE* pds, const wchar_t* szFile, unsigned __int64 vaBase, unsigned long cbAlign)
{
    long ec;
    bool fNoPdbNeeded = pimageDump->fNoPdb ||
                        (!pimageDump->fDumpClrHeader && !pimageDump->fDumpDisasm && !pimageDump->fDumpExports &&
                         !pimageDump->fDumpFixup && !pimageDump->fDumpFpo && !pimageDump->fDumpHeaders &&
                         !pimageDump->fDumpLoadConfig && !pimageDump->fDumpMap && !pimageDump->fDumpOmapF &&
                         !pimageDump->fDumpOmapT && !pimageDump->fDumpPdata && !pimageDump->fDumpPdbPath &&
                         !pimageDump->fDumpRelocations && !pimageDump->fDumpTls);
    if (!fNoPdbNeeded) {
        pds->szPdbPath = SzDup(szFile);
        if (PDB::OpenValidate5(szFile, NULL, pds, PfnDumpQueryCallback, &ec, NULL, 0, &pds->ppdb)) {
            if (pds->ppdb->OpenDBI(NULL, "r", &pds->pdbi)) {
                if (pds->pdbi->OpenGlobals(&pds->psymsrc))
                    goto LOpened;
            }
            pds->pdbi = NULL;
        }
    LOpened:;
    }
    BuildDumpSymbolTable(pds, 0, vaBase);
    if (pds->pdbi != NULL) {
        if (pimageDump->fDumpDisasm && pds->rgxfixup == NULL)
            pds->rgxfixup = PvReadDbgTable(pds->pdbi, 2, 0xc, &pds->cxfixup);
        if (pds->rgomap == NULL)
            pds->rgomap = (OMAP*)PvReadDbgTable(pds->pdbi, 3, 8, &pds->cOmap);
        if (pds->rgomapFrom == NULL)
            pds->rgomapFrom = (OMAP*)PvReadDbgTable(pds->pdbi, 4, 8, &pds->cOmapFrom);
    }
    if (pds->psymsrc != NULL) {
        long cbSecMap;
        if (pds->pdbi->QuerySecMap(NULL, &cbSecMap)) {
            unsigned short* pwSecMap = (unsigned short*)HeapAlloc(Heap::hheap, 0, cbSecMap);
            if (pwSecMap == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
            if (pds->pdbi->QuerySecMap(pwSecMap, &cbSecMap)) {
                while (pds->cLsn < *pwSecMap) {
                    if (pwSecMap[pds->cLsn * 10 + 2] & 0x200)
                        break;
                    pds->cLsn++;
                }
                if (pds->cLsn != 0) {
                    pds->rgibLsn = (unsigned long*)PvAlloc(pds->cLsn * 4);
                    if (pds->cOmapFrom == 0) {
                        for (unsigned long i = 0; i < pds->cLsn; i++)
                            pds->rgibLsn[i] = pds->rgsh[i].VirtualAddress;
                    } else {
                        unsigned long ib = pds->rgomapFrom->rva;
                        for (unsigned long i = 0; i < pds->cLsn; i++) {
                            pds->rgibLsn[i] = ib;
                            ib += ((*(unsigned long*)&pwSecMap[(i + 1) * 10 + 0 - 0 + 0] - 1U) / cbAlign + 1) * cbAlign;
                        }
                    }
                }
            }
            HeapFree(Heap::hheap, 0, pwSecMap);
        }
    }
}

// @ 0x004487c0 regs: esi = pds
void FreeDumpstate(DUMPSTATE* pds)
{
    HeapFree(Heap::hheap, 0, pds->rgpsym);
    pds->cpsym = 0;
    if (pds->rgsym != NULL) {
        fSymFree2 = false;
        fSymFree1 = false;
    }
    HeapFree(Heap::hheap, 0, pds->rgxfixup);
    HeapFree(Heap::hheap, 0, pds->rgomap);
    HeapFree(Heap::hheap, 0, pds->rgomapFrom);
    HeapFree(Heap::hheap, 0, pds->rgibLsn);
    if (pds->ppdb != NULL) {
        if (pds->pdbi != NULL) {
            if (pds->psymsrc != NULL)
                pds->psymsrc->Close();
            pds->pdbi->Close();
        }
        pds->ppdb->Close();
    }
    HeapFree(Heap::hheap, 0, pds->szPdbPath);
    HeapFree(Heap::hheap, 0, pds->szDbgPath);
}

// @ 0x00448890 regs: ecx = szFile
void DumpDebugFile(const wchar_t* szFile)
{
    szPhase = L"DumpDebugFile";
    if (cbFileDump > 0x30) {
        IMAGE_SEPARATE_DEBUG_HEADER hdr;
        FileRead(FileReadHandle, &hdr, sizeof(hdr));
        unsigned long cbLeft = cbFileDump - 0x30;
        if (hdr.NumberOfSections < 0x10000 && hdr.NumberOfSections * 0x28 <= cbLeft && hdr.DebugDirectorySize <= cbLeft &&
            hdr.ExportedNamesSize <= cbLeft) {
            DUMPSTATE ds;
            memset(&ds, 0, sizeof(ds));
            IMAGE_SECTION_HEADER* rgsh = (IMAGE_SECTION_HEADER*)PvAlloc(hdr.NumberOfSections * 0x28);
            ds.rgsh = rgsh;
            ds.cSections = hdr.NumberOfSections;
            FileRead(FileReadHandle, rgsh, hdr.NumberOfSections * 0x28);
            if (pimageDump->fDumpSummary) {
                for (unsigned long i = 0; i < hdr.NumberOfSections; i++) {
                    IMAGE_SECTION_HEADER sh = rgsh[i];
                    const char* szSec = SzObjSectionName((const char*)sh.Name, NULL);
                    unsigned long cb = sh.Misc.VirtualSize;
                    if (cb == 0)
                        cb = sh.SizeOfRawData;
                    SEC* psec = pimageDump->PsecNew(NULL, szSec, sh.Characteristics);
                    psec->cb += ((cb - 1) / hdr.SectionAlignment + 1) * hdr.SectionAlignment;
                }
            }
            if (pimageDump->fDumpHeaders) {
                InfoPrintf(L"\n%8hX signature\n%8hX flags\n%8hX machine (%s)\n%8hX characteristics\n%8X time date stamp",
                           hdr.Signature, hdr.Flags, hdr.Machine, SzCoffMachine(hdr.Machine), hdr.Characteristics,
                           hdr.TimeDateStamp);
                __time64_t t = hdr.TimeDateStamp;
                const wchar_t* szTime = _wctime64(&t);
                if (szTime == NULL)
                    InfoPutc(L'\n');
                else
                    InfoPrintf(L" %s", szTime);
                InfoPrintf(L"%8X checksum of image\n%8X base of image\n%8X size of image\n%8X number of sections\n"
                           L"%8X size of exported names table\n%8X size of debug directories\n%8X section alignment\n",
                           hdr.CheckSum, hdr.ImageBase, hdr.SizeOfImage, hdr.NumberOfSections, hdr.ExportedNamesSize,
                           hdr.DebugDirectorySize, hdr.SectionAlignment);
                for (int isec = 1; isec <= (int)hdr.NumberOfSections; isec++)
                    DumpSectionHeader(NULL, isec, &rgsh[isec - 1]);
            }
            if (hdr.ExportedNamesSize != 0) {
                char* szNames = (char*)HeapAlloc(Heap::hheap, 0, hdr.ExportedNamesSize);
                if (szNames == NULL)
                    Fatal(NULL, LNK_OUTOFMEMORY);
                FileRead(FileReadHandle, szNames, hdr.ExportedNamesSize);
                if (pimageDump->fDumpExports) {
                    InfoPrintf(L"\nExported Names:  %8X bytes\n", hdr.ExportedNamesSize);
                    const char* psz = szNames;
                    while (*psz != '\0') {
                        InfoPrintf(L"  %S\n", psz);
                        psz += strlen(psz) + 1;
                    }
                }
                HeapFree(Heap::hheap, 0, szNames);
            }
            unsigned long cdbg = hdr.DebugDirectorySize / 0x1c;
            if (pimageDump->fDumpHeaders)
                InfoPrintf(L"\n  Debug Directories (%u)\n\n        Time Type       Size      RVA  Pointer\n"
                           L"    -------- ------ -------- -------- --------\n", cdbg);
            unsigned long cbCoff = 0, cbFpo = 0, cbPdata = 0, cbFixup = 0, cbOmapTo = 0, cbOmapFrom = 0;
            unsigned long ibCoff = 0, ibFpo = 0, ibPdata = 0, ibFixup = 0, ibOmapTo = 0, ibOmapFrom = 0;
            while (cdbg != 0) {
                cdbg--;
                IMAGE_DEBUG_DIRECTORY dbg;
                FileRead(FileReadHandle, &dbg, 0x1c);
                if (pimageDump->fDumpHeaders)
                    DumpDebugDirectory(&dbg);
                switch (dbg.Type) {
                case IMAGE_DEBUG_TYPE_COFF: cbCoff = dbg.SizeOfData; ibCoff = dbg.PointerToRawData; break;
                case IMAGE_DEBUG_TYPE_FPO: cbFpo = dbg.SizeOfData; ibFpo = dbg.PointerToRawData; break;
                case IMAGE_DEBUG_TYPE_EXCEPTION: cbPdata = dbg.SizeOfData; ibPdata = dbg.PointerToRawData; break;
                case IMAGE_DEBUG_TYPE_FIXUP: cbFixup = dbg.SizeOfData; ibFixup = dbg.PointerToRawData; break;
                case IMAGE_DEBUG_TYPE_OMAP_TO_SRC: cbOmapTo = dbg.SizeOfData; ibOmapTo = dbg.PointerToRawData; break;
                case IMAGE_DEBUG_TYPE_OMAP_FROM_SRC: cbOmapFrom = dbg.SizeOfData; ibOmapFrom = dbg.PointerToRawData; break;
                }
            }
            InitializeDumpstateFromFile(&ds, szFile, hdr.ImageBase, hdr.SectionAlignment);
            if (cbCoff != 0)
                LoadCoffSymbolTable(&ds, ibCoff, szFile);
            if (pimageDump->fDumpPdata && cbPdata != 0)
                DumpDbgFunctionTable(FileReadHandle, dft, &ds, cbPdata, ibPdata);
            if (pimageDump->fDumpOmapT && cbOmapTo != 0)
                DumpOmap(&ds, cbOmapTo, ibOmapTo, true, 0);
            if (pimageDump->fDumpOmapF && cbOmapFrom != 0)
                DumpOmap(&ds, cbOmapFrom, ibOmapFrom, false, 0);
            if (pimageDump->fDumpFixup && cbFixup != 0)
                DumpFixup(&ds, cbFixup, ibFixup, 0);
            if (pimageDump->fDumpFpo && cbFpo != 0)
                DumpFpoData(&ds, cbFpo, ibFpo, 0);
            if (pimageDump->fDumpMap) {
                if (ds.rgsym == NULL)
                    DumpSymbolMap(&ds);
                else
                    DumpSecContribMap(&ds);
            }
            if (pimageDump->fDumpSymbols)
                DumpCoffSymbols(&ds);
            FreeDumpstate(&ds);
            if (fStringsLoaded) {
                fStringsFree = false;
                fStringsLoaded = false;
            }
            return;
        }
    }
    Warning(NULL, 0xfd0, szFile);
}

// @ 0x00448e90 regs: eax = szFile
void DumpPeFile(const wchar_t* szFile)
{
    LinkerInputFileHeaderInfo hdr;
    if (pimageDump->fDumpHeaders)
        InfoPuts(L"\nPE signature found\n");
    ReadFileHeader(FileReadHandle, szFile, &hdr, (IMAGE_FILE_HEADER*)&pimageDump->fileHdr);
    if (hdr.kind != 1)
        Fatal(szFile, 0x470);
    DUMPSTATE ds;
    memset(&ds, 0, sizeof(ds));
    unsigned long cbHdr;
    InitializeDumpstateFromHeader(&ds, hdr, &cbHdr);
    ReadOptionalHeader(&ds);
    DumpFileType((ds.dwCharacteristics >> 13) & 1);
    ReadSectionHeaders(&ds, 0x14, cbHdr);
    InitializeDumpstateFromFile(&ds, szFile, pimageDump->optHdr.ImageBase, pimageDump->optHdr.SectionAlignment);
    ReadStringsAndSymbols(&ds, FileReadHandle, szFile);
    if (pimageDump->fileHdr.Characteristics & IMAGE_FILE_LINE_NUMS_STRIPPED)
        pimageDump->fDumpLinenumbers = false;
    DumpHeaders(&ds);
    if (pimageDump->fDumpLoadConfig && ds.ddLoadConfig.VirtualAddress != 0 &&
        ds.ddLoadConfig.VirtualAddress < pimageDump->optHdr.SizeOfImage)
        DumpLoadConfig(&ds, NULL);
    DumpSections(&ds, false);
    if (pimageDump->fDumpMap) {
        if (ds.rgsym == NULL)
            DumpSymbolMap(&ds);
        else
            DumpSecContribMap(&ds);
    }
    if (pimageDump->fDumpSymbols)
        DumpCoffSymbols(&ds);
    FreeDumpstate(&ds);
    if (fStringsLoaded) {
        fStringsFree = false;
        fStringsLoaded = false;
    }
}

// @ 0x00449060
void DumpFile(const wchar_t* szFile)
{
    if (!pimageDump->fDumpMap)
        InfoPrintf(L"\nDump of file %s\n", szFile);
    else
        fwprintf(stdout, L"\nDump of file %s\n", szFile);
    VerifyPrintf(VERIFY_FILE, szFile);
    MemberSize = 0;
    MemberSeekBase = 0;
    FileReadHandle = FileOpen(szFile, 0, 0, 0);
    cbFileDump = FileLength(FileReadHandle);
    if (IsArchiveFile(FileReadHandle)) {
        DumpArchive(szFile);
    } else {
        unsigned short wMagic = 0;
        FileRead(FileReadHandle, &wMagic, 2);
        FileSeek(FileReadHandle, 0, SEEK_SET);
        unsigned long dwSig = 0;
        FileRead(FileReadHandle, &dwSig, 2);
        FileSeek(FileReadHandle, 0, SEEK_SET);
        if (wMagic == 0x4944) {                         // 'DI': separate .DBG file
            DumpDebugFile(szFile);
        } else {
            bool fPe = false;
            if (wMagic == IMAGE_DOS_SIGNATURE && cbFileDump > 0x3f) {
                IMAGE_DOS_HEADER dos;
                FileRead(FileReadHandle, &dos, sizeof(dos));
                if (dos.e_lfanew != 0 && dos.e_lfanew + 4U <= cbFileDump) {
                    pimageDump->ibNtHeaders = dos.e_lfanew;
                    FileSeek(FileReadHandle, dos.e_lfanew, SEEK_SET);
                    unsigned long sig = 0;
                    FileRead(FileReadHandle, &sig, 4);
                    if (sig == IMAGE_NT_SIGNATURE) {
                        dft = DFT_PE32;
                        DumpPeFile(szFile);
                        fPe = true;
                    }
                }
            }
            if (!fPe) {
                dft = DFT_UNKNOWN;
                Warning(NULL, 0xffe, szFile);
                DumpObjectFile(false, szFile);
            }
        }
    }
    FileClose(FileReadHandle, true);
    FreePLIB(&pimageDump->libs);
}

// @ 0x00449310 regs: ecx = argc
int __stdcall DumperMain(int argc, unsigned short** const argv)
{
    if (argc < 2)
        DumperUsage();
    InitImage(&pimageDump);
    ParseCommandLine(argc, argv, NULL, NULL, false);
    ProcessDumperSwitches();
    PrintLogo();
    if (fRawPerLineZero) {
        unsigned long cPerLine = 1;
        switch (pimageDump->rawFormat) {
        case 0: cPerLine = 0x10; break;
        case 1: cPerLine = 8; break;
        case 2: cPerLine = 4; break;
        case 3: cPerLine = 2; break;
        }
        Warning(NULL, 0xfc6, cPerLine);
    }
    NAME* pname = FilenameArguments.pnameFirst;
    for (unsigned long i = 0; i < FilenameArguments.cname; i++) {
        if (i != 0)
            InfoPutc(L'\f');
        DumpFile(pname->sz);
        pname = pname->pnameNext;
    }
    if (pimageDump->fDumpSummary) {
        InfoPuts(L"\n  Summary\n\n");
        SortSectionList(&pimageDump->secs, 0, NULL);
        SEC* psec = NULL;
        for (;;) {
            SEC* psecNext = psec == NULL ? pimageDump->psecFirst : psec->psecNext;
            if (psecNext == NULL)
                break;
            InfoPrintf(L"    %8X %S\n", psecNext->cb, psecNext->szName);
            psec = psecNext;
        }
    }
    if (InfoStream != NULL && InfoStream != stdout) {
        fclose(InfoStream);
        InfoStream = NULL;
    }
    OnExitCleanup();
    return 0;
}

// @ 0x004494c0
template<> Array<EXPORT>::Array(unsigned int cInit)
{
    c = 0x400;
    rg = (EXPORT*)PvAllocInl(0x400 * sizeof(EXPORT));
    cAlloc = 0x400;
}

Array<EXPORT> rgexport(0x400);                          // 0x4b2d6c: the static initializer runs the constructor

// @ 0x00449520
template<> int Array<EXPORT>::setSize(unsigned int cNew)
{
    if (cNew > cAlloc) {
        unsigned int cGrow = (cAlloc * 3) >> 1;
        unsigned int cAllocNew = cNew > cGrow ? cNew : cGrow;
        if (cAllocNew > 0x15555555)
            cAllocNew = 0x15555555;
        EXPORT* rgNew = (EXPORT*)PvAllocInl(cAllocNew * sizeof(EXPORT));
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                rgNew[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
        rg = rgNew;
        cAlloc = cAllocNew;
    }
    c = cNew;
    return 1;
}

// @ 0x00449600
int __cdecl VerifyPrintf(VerifyPrefix prefix, const wchar_t* szFmt, ...)
{
    return 1;
}

