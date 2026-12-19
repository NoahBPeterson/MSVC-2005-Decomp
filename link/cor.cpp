// cor.obj (link.exe 0x4299f0-0x42feb0): the linker's managed-code (CLR / .NET metadata) support: metadata emit and
// merge through IMetaDataEmit/IMetaDataImport, the assembly manifest through IALink, the CLR header and import
// stubs, and the IJW/pure-MSIL transition generation. Status: cor.md.
#include "link.h"
#include <oleauto.h>
#include <new>
#include <sys/stat.h>

#define LTCG_ROOTS template<int> friend struct c2root_access

/* local declarations: to merge into the shared headers */

// ---------------------------------------------------------------------------------------------------------
// COM calls through raw vtable slots (byte offset / 4). The metadata interfaces (IMetaDataEmit, IMetaDataImport,
// IALink, ICOFF*) are not in any SDK header available to the build, so each call names the slot it uses.
// ---------------------------------------------------------------------------------------------------------
template<class T> inline void* RAW(T* p) { return (void*)p; }
template<class T> class COMRefPtr;
template<class T> inline void* RAW(const COMRefPtr<T>& r);
enum { ELEMENT_TYPE_VOID = 1, ELEMENT_TYPE_I4 = 8, ELEMENT_TYPE_U4 = 9, ELEMENT_TYPE_STRING = 0xe, ELEMENT_TYPE_SZARRAY = 0x1d,
       ELEMENT_TYPE_CMOD_REQD = 0x1f, ELEMENT_TYPE_CMOD_OPT = 0x20 };
typedef unsigned long HCORENUM_T;
struct COR20HDR {
    unsigned long cb;
    unsigned short MajorRuntimeVersion, MinorRuntimeVersion;
    unsigned long MetaDataVA, MetaDataSize;
    unsigned long Flags;
    unsigned long EntryPointToken;
    unsigned long ResourcesVA, ResourcesSize;
    unsigned long StrongNameSignatureVA, StrongNameSignatureSize;
    unsigned long CodeManagerTableVA, CodeManagerTableSize;
    unsigned long VTableFixupsVA, VTableFixupsSize;
    unsigned long ExportAddressTableJumpsVA, ExportAddressTableJumpsSize;
    unsigned long ManagedNativeHeaderVA, ManagedNativeHeaderSize;
};
typedef HRESULT (__stdcall* PFN0)(void*);
typedef HRESULT (__stdcall* PFN1)(void*, UINT_PTR);
typedef HRESULT (__stdcall* PFN2)(void*, UINT_PTR, UINT_PTR);
typedef HRESULT (__stdcall* PFN3)(void*, UINT_PTR, UINT_PTR, UINT_PTR);
typedef HRESULT (__stdcall* PFN4)(void*, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR);
typedef HRESULT (__stdcall* PFN5)(void*, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR);
typedef HRESULT (__stdcall* PFN6)(void*, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR);
typedef HRESULT (__stdcall* PFN7)(void*, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR);
typedef HRESULT (__stdcall* PFN8)(void*, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR);
#define VSLOT(p, off)           ((*(void***)RAW(p))[(off) / 4])
#define COM0(p, off)            ((PFN0)VSLOT(p, off))(RAW(p))
#define COM1(p, off, a)         ((PFN1)VSLOT(p, off))(RAW(p), (UINT_PTR)(a))
#define COM2(p, off, a, b)      ((PFN2)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b))
#define COM3(p, off, a, b, c)   ((PFN3)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b), (UINT_PTR)(c))
#define COM4(p, off, a, b, c, d) ((PFN4)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b), (UINT_PTR)(c), (UINT_PTR)(d))
#define COM5(p, off, a, b, c, d, e) \
    ((PFN5)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b), (UINT_PTR)(c), (UINT_PTR)(d), (UINT_PTR)(e))
#define COM6(p, off, a, b, c, d, e, f) \
    ((PFN6)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b), (UINT_PTR)(c), (UINT_PTR)(d), (UINT_PTR)(e), (UINT_PTR)(f))
#define COM7(p, off, a, b, c, d, e, f, g) \
    ((PFN7)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b), (UINT_PTR)(c), (UINT_PTR)(d), (UINT_PTR)(e), (UINT_PTR)(f), \
                          (UINT_PTR)(g))
#define COM8(p, off, a, b, c, d, e, f, g, h) \
    ((PFN8)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b), (UINT_PTR)(c), (UINT_PTR)(d), (UINT_PTR)(e), (UINT_PTR)(f), \
                          (UINT_PTR)(g), (UINT_PTR)(h))
typedef HRESULT (__stdcall* PFN9)(void*, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR, UINT_PTR);
#define COM9(p, off, a, b, c, d, e, f, g, h, i) \
    ((PFN9)VSLOT(p, off))(RAW(p), (UINT_PTR)(a), (UINT_PTR)(b), (UINT_PTR)(c), (UINT_PTR)(d), (UINT_PTR)(e), (UINT_PTR)(f), \
                          (UINT_PTR)(g), (UINT_PTR)(h), (UINT_PTR)(i))
#define COM_QI(p, riid, pp)     COM2(p, 0x00, riid, pp)
#define COM_RELEASE(p)          COM0(p, 0x08)

// IMetaDataEmit slots used here
#define MDE_SAVETOSTREAM        0x14    // SaveToStream(IStream*, flags)
#define MDE_DEFINEMETHOD        0x28    // DefineMethod(tkClass, szName, flags, sig, cbSig, rva, implFlags, ptk)
#define MDE_DEFINEFIELD         0x9c    // DefineField(tkClass, szName, flags, sig, cbSig, cplus, pval, cch, ptk)
#define MDE_SETRVA              0x58    // SetRVA(tkMethod, rva)
#define MDE_SETFIELDRVA         0xc4    // SetFieldRVA(tkField, rva)
#define MDE_SETMETHODIMPLFLAGS  0xc0    // SetMethodImplFlags(tkMethod, flags)
#define MDE_SETHANDLER          0x24    // SetHandler(IUnknown*)
#define MDE_SETOPTION           0x18    // IMetaDataDispenserEx::SetOption(guid, VARIANT*)
#define CLDB_E_RECORD_NOTFOUND  E_FAIL  // 0x80004005: what the metadata API returns for "no such assembly ref"
#define MDE_DEFINETYPEREFBYNAME 0x30    // DefineTypeRefByName(tkResolutionScope, szName, ptr)
#define MDE_DEFINEMEMBERREF     0x38    // DefineMemberRef
#define MDE_DEFINEMODULEREF     0x60    // DefineModuleRef(szName, ptr)
#define MDE_DEFINEPINVOKEMAP    0x88    // DefinePinvokeMap
#define MDE_DEFINECUSTOMATTR    0x94    // DefineCustomAttribute
#define MDE_SETCUSTOMATTRVALUE  0x98    // SetCustomAttributeValue
#define MDE_MERGE               0xc8    // Merge(IMetaDataImport*, IMapToken*, IMetaDataError*)
#define MDE_MERGEEND            0xcc    // MergeEnd
// IMetaDataImport slots used here
#define MDI_CLOSEENUM           0x0c
#define MDI_ENUMTYPEREFS        0x20    // EnumTypeRefs
#define MDI_ENUMCUSTOMATTR      0xd4
#define MDI_GETTYPEREFPROPS     0x38
#define MDI_GETMODULEREFPROPS   0xa8
#define MDAI_GETFILEPROPS       0x14
#define MDAI_ENUMFILES          0x24
#define MDAI_CLOSEENUM          0x3c
#define TKASSEMBLY              0x20000001
#define MDI_FINDTYPEREF         0xdc    // FindTypeRef(tkScope, szName, ptk)
#define MDI_FINDCUSTOMATTR      0xf0    // GetCustomAttributeByName
#define MDI_ENUMMETHODSWITHNAME 0x4c

enum CLRIMAGE_TYPE { CLR_NONE = 0, CLR_IJW = 1, CLR_PURE = 2, CLR_SAFE = 3 };
enum CorPinvokeMap { CPM_None = 0 };
enum TOOL_TYPE { };
extern TOOL_TYPE Tool;                                  // 0x4a5e94

struct SEC { char _p[0x10]; unsigned short isec; };                                       // 0x10 section number
struct GRP { char _p0[8]; SEC* psec; char _p[0x1c - 0x0c]; unsigned int rva; char _p2[0x04]; unsigned int cb; };      // 0x08 psec, 0x1c rva, 0x24 size
GRP* __stdcall PgrpFind(SEC* psec, const char* szName);                                // 0x426b50
extern SEC* psecReadOnlyData;                                                           // 0x4a5ec0
struct NAME_LIST;
struct ARGUMENT_LIST {
    ARGUMENT_LIST* pargNext0;   // 0x00
    const wchar_t* szOrig;      // 0x04 [C 0x429b60] original name (owned)
    const wchar_t* szNew;       // 0x08 [C 0x429b60] mapped name
    ARGUMENT_LIST* pargNext;    // 0x0c [C 0x429bd0]
    unsigned long cb;           // 0x10 [C 0x42aa40] file size of a resource
    unsigned long ib;           // 0x14 [C 0x42aa40] offset of the resource in the CLR resources CON
    bool fPrivate;              // 0x18 [C 0x429c30] the resource is private
};
struct NAME_LIST {              // list head the argument parser keeps per option
    ARGUMENT_LIST* pargFirst;   // 0x00 [C 0x429bd0]
    ARGUMENT_LIST* pargLast;    // 0x04 [C 0x429c30]
    unsigned int carg;          // 0x08 [C 0x429bd0]
};
extern NAME_LIST FilenameArguments;                     // 0x4a61a4
ARGUMENT_LIST* __stdcall PargFindSz(const wchar_t* sz, NAME_LIST* pnl);                // 0x458620
void __stdcall AddArgumentToList(struct MOD* pmod, NAME_LIST* pnl, const wchar_t* szOrig, const wchar_t* szNew);  // 0x48bad0
bool __stdcall FDupFilename(const wchar_t* sz, ARGUMENT_LIST* parg, wchar_t* szOut);  // 0x492ef0
wchar_t* __stdcall SzDup(const wchar_t* wsz);                                          // 0x47d660 (link.h has it too)

// linker-input bookkeeping
struct LinkerInputFileInfo { char b[0x3c]; };
struct LinkerInputFileHeaderInfo { int type; char _p[0x2c]; unsigned short ordinal; unsigned short wMachine; unsigned int flags; unsigned long cbName; };

struct TKMOD { struct MOD* pmod; unsigned int tk; };
unsigned int __stdcall TkEmitFromPTkMod(const TKMOD* ptkmod);                           // 0x455e90

struct CON;
struct EXTERNAL {
    unsigned int flags;         // 0x00 [C 0x42c630] bit0 defined, 0x1000 has module list
    unsigned int ibName;        // 0x04 [C 0x42c630] offset of the name in the string table
    unsigned int idx;           // 0x08 [C 0x42d700] index into s_rgImplicitDllImportInfo / token of the transition
    CON* pconAlt;               // 0x0c [C 0x42e3f0]
    CON* pcon;                  // 0x10 [C 0x42a350]
    unsigned int f14;           // 0x14
    unsigned short f18;         // 0x18 [C 0x42d700]
    unsigned char f1a;          // 0x1a [C 0x42dc40] bit0 implicit dll import, bit1 transition done, bit2 reported
    unsigned char _pad1b;
    unsigned int tkMethod;      // 0x1c [C 0x42c630]
    union {
        struct MOD* pmodTk;     // 0x20 [C 0x42c630] TKMOD::pmod (0x20/0x24 are a TKMOD)
        EXTERNAL* pextNext;     // 0x20 [C 0x42d700] chain link while the external is linker-defined (incremental)
    };
    unsigned int tkEmit;        // 0x24 [C 0x42c630]
    unsigned int ichain;        // 0x28 [C 0x42ee00]
    bool FFunction() const;                                                             // 0x421890
};
extern EXTERNAL* pextComEntry;                          // 0x4a5e98
extern EXTERNAL* pextEntry;                             // 0x4a5ea0

struct CON {
    unsigned int rva;           // 0x00 [C 0x42c8e0]
    unsigned int flags;         // 0x04 [C 0x42b4c0] bit 11 removed, 0x2000, 0x4000 comdat chain
    unsigned int cb;            // 0x08 [C 0x42a490]
    unsigned int ibFile;        // 0x0c [C 0x42a490] file offset
    struct MOD* pmod;           // 0x10 [C 0x42e3f0]
    GRP* pgrp;                  // 0x14 [C 0x42f5e0]
    char _p[0x1c - 0x18];
    unsigned int cbTrail;       // 0x1c [C 0x42a490] bytes of the contribution not in the image (size = cb - cbTrail)
    char _p9[0x3c - 0x20];
    CON* pconNext;              // 0x3c [C 0x42ca90]
    struct MOD* PmodOrig() const;                                                       // 0x4298f0
    wchar_t* SzComName(wchar_t* rgch, unsigned int cch) const;                          // 0x429940
};

struct ILinkDataRO;
struct ST {
    EXTERNAL* SearchExternSz(const char* sz);                                           // 0x495340
};
struct ISet;
struct MOD;
struct LIB;
struct ICOFFAuxSym; struct ICOFFSymRO; struct ICOFFSymRW; struct IEnumAuxSym;

class IMAGE {
public:
    char _p0[0x40];
    unsigned short wMachine;            // 0x40 [C 0x42dd80]
    unsigned short cSections;           // 0x42 [C 0x42a490]
    char _p1[0x52 - 0x44];
    unsigned short wCharacteristics;    // 0x52 [C 0x42a350] bit 13: DLL
    char _p2[0x6c - 0x54];
    unsigned long ulImageBase;          // 0x6c [C 0x42f5e0]
    char _p2b[0x98 - 0x70];
    unsigned short wSubsystem;          // 0x98 [C 0x42a490] 3: console
    char _p3[0x149 - 0x9a];
    bool fDebugOpt;                     // 0x149 [C 0x42b5e0]
    char _p4[0x14d - 0x14a];
    bool fDelaySign;                    // 0x14d [C 0x42bd50]
    char _p5[0x152 - 0x14e];
    bool fFixed;                        // 0x152 [C 0x42f3c0] no base relocations
    char _p6[0x161 - 0x153];
    bool fTce1;                         // 0x161 [C 0x42aa40]
    bool fTce2;                         // 0x162 [C 0x42a350]
    char _p7[0x16d - 0x163];
    bool fRefToDefOff;                  // 0x16d [C 0x42ab00]
    char _p7b[0x174 - 0x16e];
    // CLRIMAGE_TYPE (stored as int)
    int clrType;                        // 0x174 [C 0x42d5a0] CLRIMAGE_TYPE
    bool fCLRStub;                      // 0x178 [C 0x42c630]
    bool fSupportLastError;             // 0x179 [C 0x429b00]
    bool fSupportLastErrorList;         // 0x17a [C 0x429b00]
    bool fNoSuppressUnmanaged;          // 0x17b [C 0x42a240]
    int clrThreadAttr;                  // 0x17c [C 0x42c630]
    char _p8[0x188 - 0x180];
    unsigned int flags188;              // 0x188 [C 0x42f5e0] bit 1: debug fixups
    char _p9[0x1b0 - 0x18c];
    const wchar_t* szKeyFile;           // 0x1b0 [C 0x42bd50]
    const wchar_t* szKeyContainer;      // 0x1b4 [C 0x42bd50]
    char _p10[0x1bd - 0x1b8];
    bool fSeen1bd;                      // 0x1bd [C 0x42d5a0]
    char _p11[0x200 - 0x1be];
    unsigned int flags200;              // 0x200 [C 0x42bd50]
    char _p12[0x23c - 0x204];
    LIB* plibHead;                      // 0x23c [C 0x42cb40]
    char _p13[0x250 - 0x240];
    struct ST_HT* psymtab;              // 0x250 [C 0x42c630] the external symbol table: string table and HT
    char _p14[0x29c - 0x254];
    int cMsilImport;                    // 0x29c [C 0x42f3c0]
    char _p15[0x37c - 0x2a0];
    MOD* pmodLinker;                    // 0x37c [C 0x42a490]
    char _p16[0x3c1 - 0x380];
    bool fFixedAfterMsil;               // 0x3c1 [C 0x42f3c0]
    char _p17[0x3c4 - 0x3c2];
    bool fMixedMsil;                    // 0x3c4 [C 0x42a490]
    bool fMsilMod;                      // 0x3c5 [C 0x42a490]

    void WriteComStructures(void);                                                      // 0x42a490
    void PrepClrResources(void);                                                        // 0x42aa40
    void GenerateTransitions(void);                                                     // 0x42ea50
    CON* PconNew(MOD* pmod, MOD* pmodLinker, const char* szSec, unsigned long flags, unsigned long cb);  // 0x426d70
    bool FBuildGraph(void) const;                                                       // 0x412360
    bool FSafeMSIL(void) const;                                                         // 0x421830
    bool FPureMSIL(void) const;                                                         // 0x421860
};
// the external symbol table object: IMAGE::psymtab points at {char* rgchStrings; ..., HT* pht at +0x?}; the
// code indexes psymtab->rgchStrings[ibName] and passes it as the HT to PelementLookup_HT
struct ST_HT { char* rgchStrings; };
#define SZ_OF_EXT(pimage, pext)   ((char*)((pimage)->psymtab->rgchStrings + (pext)->ibName))

struct MOD {
    char _p00[0x10];
    int clrKind;                        // 0x10 [C 0x42d650] kind of the object (1,5: obj; 2,4: lib member)
    char _p01[0x28 - 0x14];
    unsigned char bKind28;              // 0x28 [C 0x42d650]
    char _p02[0x34 - 0x29];
    unsigned char bKind34;              // 0x34 [C 0x42d650]
    char _p03[0x50 - 0x35];
    struct CMapToken* pmaptoken;        // 0x50 [C 0x42ad00]
    struct CMetaError* pmeterr;         // 0x54 [C 0x42ad00]
    char _p04[0x70 - 0x58];
    int plibKind70;                     // 0x70 [C 0x42d650] nonzero: a C++/CLI mixed-mode library member
    char _p05[0x98 - 0x74];
    LIB* plib;                          // 0x98 [C 0x42cb40]
    CON* rgcon;                         // 0x9c [C 0x42ad00] contributions, 0x40 bytes each
    MOD* pmodNext;                      // 0xa0 [C 0x42cb40]
    char _p06[0xa8 - 0xa4];
    EXTERNAL* pextListHead;             // 0xa8 [C 0x42d700] linker-defined externals chain (incremental)
    unsigned short flags;               // 0xac [C 0x42cc30] bit 6: MSIL object, bit 11: no name
    char _p07[0xb8 - 0xae];
    void* psymtab;                      // 0xb8 [C 0x42ad00] ICOFFSymTabRW*
    char _p08[0xc0 - 0xbc];
    bool fSymtabRO;                     // 0xc0 [C 0x42cf60]

    __declspec(noreturn) void __cdecl Fatal(unsigned int msg, ...) const;               // 0x47f230
    void __cdecl Error(unsigned int msg, ...) const;                                    // 0x47f1c0
    void __cdecl Warning(unsigned int msg, ...) const;                                  // 0x47f3d0
    wchar_t* SzComName(wchar_t* rgch, unsigned int cch) const;                          // 0x480cd0
    template<unsigned int N> wchar_t* SzComNameEx(wchar_t (&rgch)[N]) const;            // 0x42fdd0
    void Close(bool f);                                                                 // 0x4123d0
    bool FImport(void) const;                                                           // 0x47f780
    bool FContainCode(void) const;                                                      // 0x47f440
    CLRIMAGE_TYPE GetCLRType(void) const;                                               // 0x47f870
};
extern MOD* g_pmodCIL;                                  // 0x4a5f00

struct ICOFFSymTabRW;
struct IUnk;
struct ENM_CON;
void __stdcall EndEnmCon(ENM_CON*);                                                     // 0x498430
class ENM_MOD_EXT {
public:
    bool (__stdcall* pfnNext)(ENM_MOD_EXT*);
    void (__stdcall* pfnEnd)(ENM_CON*);
    MOD* pmod;                  // 0x08 the module the enumeration returned
    EXTERNAL* pext;             // 0x0c
    unsigned int ich;           // 0x10
    unsigned int f14;           // 0x14
};
bool __stdcall FNextEnmModExt(ENM_MOD_EXT* penm);                                       // 0x495530

// ---- helper classes -------------------------------------------------------------------------------------
class CTickCount {
public:
    unsigned long tickStart;    // 0x00 [C 0x4299f0]
    unsigned long tickEnd;      // 0x04
    FILE* pfile;                // 0x08
    const wchar_t* szName;      // 0x0c
    unsigned long f10;          // 0x10
    bool fPrint;                // 0x14
    CTickCount(FILE* pf, CTickCount* pParent, const wchar_t* sz);                       // 0x4299f0
    ~CTickCount();                                                                      // 0x429a30
    void FinalTime(void);                                                               // 0x429a30 (ICF'd with the destructor)
};
extern CTickCount ticCounter;                           // 0x4b2db4

class BufferAllocator { public: virtual unsigned char* Alloc(long cb) = 0; virtual unsigned char* AllocZeroed(long cb) = 0; virtual void DeAlloc(unsigned char* pb) = 0; };
class Buffer {
    friend class IMAGE;
protected:
    int grow(long cb);                                                                  // 0x421520
    static BufferAllocator* __stdcall GetDefaultAllocator(void);                        // 0x421690
};
class CStream {
public:
    CStream();                                                                          // 0x430010
    virtual HRESULT __stdcall QueryInterface(const GUID&, void**);
    virtual ULONG __stdcall AddRef();
    virtual ULONG __stdcall Release();
    unsigned char* pbBase;      // 0x04 [C 0x42a490] data
    unsigned char* pbEnd;       // 0x08
    char _p[0x28 - 0x0c];
};

class CQuickBytes {
public:
    void* pb;
    unsigned int cb;
    unsigned int cbAlloc;
    ~CQuickBytes();                                                                     // 0x42fee0
};
long __stdcall _GetFixedSigOfVarArg(const unsigned char* pvSigBlob, unsigned long cbSigBlob, CQuickBytes* pqb, unsigned long* pcbSigBlob);  // 0x430410
unsigned long __stdcall CorSigUncompressBigData(const unsigned char*& pData);          // 0x42ff00
unsigned long __stdcall CorSigUncompressData(const unsigned char* pData, unsigned long* pDataOut);   // 0x42ff50
long __stdcall CorSigUncompressData(const unsigned char* pData, unsigned long cb, unsigned long* pDataOut, unsigned long* pcbOut);  // 0x42ff80
unsigned long __stdcall CorSigCompressToken(unsigned int tk, void* pOut);               // 0x430070

// Array<T>: growable array {T* rg; unsigned c; unsigned cAlloc;}
template<class T> class Array {
public:
    T* rg;
    unsigned int c;
    unsigned int cAlloc;
    int setSize(unsigned int cNew);
};
struct TransInfo { unsigned int tk; EXTERNAL* pext; };
struct ImplicitDllImportInfo { EXTERNAL* pext; wchar_t* szDll; wchar_t* szName; unsigned int tkMethod; };
extern Array<TransInfo>* g_prgMToUMTrans;               // 0x4a59dc
extern Array<ImplicitDllImportInfo> s_rgImplicitDllImportInfo;   // 0x4b2c04
extern unsigned int g_tkEntry;                          // 0x4a59e0

class ISet {
public:
    unsigned int* rgdw;
    unsigned int cdw;
    unsigned int cdwAlloc;
private:
    int ensureRoomFor(unsigned int i);                                                  // 0x422a00
    template<class K, class V, class H> friend class Map;
    friend void __stdcall VerifyModuleRef(void);
    LTCG_ROOTS;
};
class RvaTargetHashClass { };
template<class T> class HashClassCRC { };
template<class T, int A, int B> class LHashClass2 { };
struct WEAK_DEFAULT { };
template<class K, class V, class H> class Map {
public:
    K* rgKey;                   // 0x00
    unsigned int cKey, cKeyAlloc;
    V* rgVal;                   // 0x0c
    unsigned int cVal, cValAlloc;
    ISet isetUsed;              // 0x18
    ISet isetDeleted;           // 0x24
    unsigned int cEntries;      // 0x30
    Map(unsigned int c = 0);
    int add(K key, V val);
    int map(K key, V* pval) const;
    int remove(K key);
protected:
    int find(K key, unsigned int* pidx) const;
    int grow(void);
    friend CON* __stdcall PconSelectedComdat(CON*);
    friend void __stdcall ComMetaUpdate(MOD*, unsigned int, unsigned long);
    friend void __stdcall InconsistentMetadataError(IMAGE*, EXTERNAL*);
    friend void __stdcall GenerateMethodTransition(IMAGE*, const wchar_t*, const unsigned char*, unsigned long, const char*, unsigned long, unsigned int);
    friend bool __stdcall InvMapTk(IMAGE*, unsigned int, unsigned int, unsigned int*, MOD**);
    LTCG_ROOTS;
};
template<class K, class V, class H> class EnumMap {
public:
    virtual int next(void);
    Map<K, V, H>* pmap;
    int i;
};

template<unsigned int N> class SafeStackAllocator {
public:
    virtual void* AllocBytes(unsigned int cb);
    unsigned int ibUsed;
    void* pheapList;
    char rgb[N];
    ~SafeStackAllocator();
};
class Allocator;

// state of the metadata merge (CMapToken/CMetaError are the callbacks IMetaDataEmit::Merge takes)
class CMapToken {
public:
    virtual HRESULT __stdcall QueryInterface(const GUID&, void**);
    virtual ULONG __stdcall AddRef();
    virtual ULONG __stdcall Release();
    virtual HRESULT __stdcall Map(unsigned int tkImp, unsigned int tkEmit);
    ::Map<unsigned long, unsigned int, RvaTargetHashClass> mp;  // 0x04
    int cRef;                   // 0x38
    CMapToken() : cRef(1) { }
};
class CMetaError {
public:
    virtual HRESULT __stdcall QueryInterface(const GUID&, void**);
    virtual ULONG __stdcall AddRef();
    virtual ULONG __stdcall Release();
    virtual HRESULT __stdcall OnError(long hr, unsigned int tk);
    int cRef;                   // 0x04
    MOD* pmod;                  // 0x08
    static unsigned int m_cerror;                                                       // 0x4a59ac
    CMetaError(MOD* p) : cRef(1), pmod(p) { }
};

// COMRefPtr<T>: Release()s on destruction (slot 2)
template<class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(0) { }
    ~COMRefPtr() { if (p) COM_RELEASE(p); }
    T** operator&() { if (p) { COM_RELEASE(p); p = 0; } return &p; }
    operator T*() const { return p; }
};

template<class T> inline void* RAW(const COMRefPtr<T>& r) { return (void*)r.p; }

// ---- state of this module (all globals have a PDB name or a VA) ------------------------------------------
template<size_t N> int __cdecl sprintf(char (&rgch)[N], const char* szFmt, ...);       // 0x42fdb0
extern bool fInitCor;                                   // 0x4a5464 CLR support still to initialise
extern CON* pconCLRStrongName;                          // 0x4a5950
extern unsigned int mdAssembly;                         // 0x4a5954
extern void* pALink;                                    // 0x4a5958 IALink*
extern NAME_LIST nlAssemblyModuleMap;                   // 0x4a595c
extern NAME_LIST nlAssemblyLinkResource;                // 0x4a5968 (pargLast 0x4a596c, carg 0x4a5970)
extern NAME_LIST nlAssemblyResource;                    // 0x4a5974 (pargLast 0x4a5978, carg 0x4a597c)
extern NAME_LIST nlAssemblyFiles;                       // 0x4a5980 (carg 0x4a5988)
extern CON* pconCLRResources;                           // 0x4a598c
extern CON* pconCLRHeader;                              // 0x4a5990
extern CON* pconCLRMetadata;                            // 0x4a5994
extern unsigned int cbCLRMetadata;                      // 0x4a5998
extern void* pMDFilter;                                 // 0x4a599c IMetaDataFilter*
extern void* pMDImport;                                 // 0x4a59a0 IMetaDataImport*
extern void* pMDEmit;                                   // 0x4a59a4 IMetaDataEmit*
extern void* pMDDispenser;                              // 0x4a59a8 IMetaDataDispenserEx*
extern bool fCLRv1;                                     // 0x4b2b4c fell back to the v1 metadata CLSID
extern unsigned int tkLastTce;                          // 0x4b2b78
extern unsigned int tkMscorlibRef;                      // 0x4b2fd8
extern unsigned int tkMSVCRef;                          // 0x4b2fdc
extern unsigned int tkEmptyModuleRef;                   // 0x4b2fe0
extern Map<CON*, CON*, LHashClass2<void*, 7, 3> > g_mpconSelected;               // 0x4b2b8c
extern Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > g_mpMPextUMPext;     // 0x4b2cf4
extern Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> > g_mppexttkmodComdat;     // 0x4b2d28
extern unsigned int* g_mpisymtkExternal;                // 0x4a59d8
extern const wchar_t* szPhase;                          // 0x4a530c
extern const wchar_t* szReproDir;                       // 0x4a5a1c (declared PAG in the PDB: wchar_t*)
extern bool g_fLTCG, g_fSawILImage, g_fSawCORMeta, g_fVerbose;      // 0x4a5e8b 0x4a6209 0x4a620b 0x4a620f
extern struct BASE_RELOC* pbrCur;                       // 0x4a5e8c
extern CON* pconMSILImportDescriptor;                   // 0x4b2b50
extern CON* pconMSILNullImportDescriptor;               // 0x4a5940
extern CON* pconMSILINT;                                // 0x4a593c
extern CON* pconMSILIAT;                                // 0x4a5938
extern CON* pconMSILHintName;                           // 0x4a5934
extern CON* pconMSILImportData;                         // 0x4a5930
extern CON* pconMSILStubEntry;                          // 0x4a5e9c
extern const wchar_t* OutFilename;                      // 0x4a6228
extern int FileWriteHandle;                             // 0x4a6238
extern const unsigned int g_rgtkCompressedTokenBase[4];  // 0x402868: TypeDefOrRef coded-index table bases
extern const unsigned char g_rgbExeEntrySig[3];         // 0x402694
extern const GUID MetaDataCheckDuplicatesFor, MetaDataLinkerOptions, MetaDataMergerOptions;   // 0x40172c 0x40173c 0x40174c
extern CMapToken g_maptokenImage;                       // 0x4b2bc0 the handler IMetaDataEmit::SetHandler gets
extern IMAGE* g_pimageCor;                              // 0x4b2bfc
extern const unsigned short* g_rgszSupportLastErrorDll[0x70];   // 0x4026a8: sorted DLL names (bsearch'd with CompareW)

extern unsigned char g_rgbVoidCtorSig[3];               // 0x404bf0 (HASTHIS, 0 params, void)
extern unsigned char g_rgbVoidCtorBlob[4];              // 0x404c00 (custom attribute blob 01 00 00 00)

// ---- other modules' functions this one calls ------------------------------------------------------------
void __stdcall OnExitCleanup(void);                                                     // 0x493590
void __cdecl Message(unsigned int msg, ...);                                            // 0x44da20
bool __stdcall IsMSILSymbol(const char* sz);                                            // 0x49d240
wchar_t* __stdcall SzOutputSymbolName(const char* sz, bool f);                          // 0x430bc0
const char* __stdcall SzUMNFromMN(const char* sz, unsigned int mach);                   // 0x4571e0
long __stdcall GetAssemblyRefForMSCORLIB(void* pEmit, unsigned int* ptk);               // 0x49d9f0
long __stdcall GetAssemblyRefFromName(void* pEmit, unsigned int* ptk, const wchar_t* sz);   // 0x49d810
long __stdcall AttachMarshaling(void* pEmit, unsigned int tk, const unsigned char* sig, unsigned long cb);   // 0x49dbd0
unsigned long __stdcall AdditionalFlagsFromName(const wchar_t* sz);                     // 0x49da40
long __stdcall GenerateDecoratedName(unsigned int tk, void* pImport, char* szOut, unsigned long cch,
                                     int* pcc, unsigned long f, void* pv, unsigned int mach);   // 0x49d070
void __stdcall SaveTkEmitPcon_TCE(unsigned int tk, CON* pcon);                          // 0x496d70
void __stdcall BuildTokenMap(IMAGE* pimage);                                            // 0x496f90
void __stdcall InitNodePcon(IMAGE* pimage, CON* pcon, const char* sz, bool f);          // 0x497100
struct EDGE;
EDGE* __stdcall PedgeNew_TCE(CON* pconFrom, MOD* pmod, unsigned int tk, bool f, unsigned short w, unsigned long ul,
                             unsigned char b, MOD* pmod2);                              // 0x497340
void __stdcall SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);                          // 0x495370
void __stdcall UpdateExternalSymbol(EXTERNAL* pext, ST* pst, CON* pcon, unsigned long flags, int i, unsigned short w,
                                    MOD* pmod, unsigned short w2, unsigned int ul);     // 0x48e8e0
void __stdcall SaveDebugFixup(unsigned short mach, unsigned short w, unsigned long rva, unsigned long ul);   // 0x46b600
void __stdcall DBG_AddPublicDBI(const char* sz, bool f, unsigned short isec, unsigned long off);   // 0x4330b0
EXTERNAL* __stdcall LookForMain(IMAGE* pimage, bool* pf, const char** psz, const wchar_t** pwsz);     // 0x471a00
EXTERNAL* __stdcall LookForWinMain(IMAGE* pimage, bool* pf, const char** psz, const wchar_t** pwsz);  // 0x471bf0
wchar_t* __stdcall SzRefFunc(ST* pst, EXTERNAL* pext, MOD* pmod);                       // 0x48c770
void __stdcall CopyFileToReproDir(const wchar_t* sz, const wchar_t* szSwitch, const wchar_t* sz3, const wchar_t* sz4, bool f);  // 0x46b870
bool __stdcall FILImage(int fd, const wchar_t* sz, unsigned long cb, LinkerInputFileInfo* pinfo);   // 0x481ed0
void __stdcall ReadFileHeader(int fd, const wchar_t* sz, LinkerInputFileHeaderInfo* pinfo, IMAGE_FILE_HEADER* pfh);   // 0x492520
wchar_t* __stdcall SzCanonFilename(wchar_t* sz);                                        // (file name canonicaliser)
int __stdcall FileOpen(const wchar_t* sz, int flags, int mode, unsigned long ul);       // 0x414230
int __stdcall FileClose(int fd, bool f);                                                // 0x4145d0
long __stdcall FileLength(int fd);                                                      // 0x414be0
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                             // 0x4214b0
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);              // 0x412320
void __stdcall FreePv(void* pv);                                                        // free of a heap block
ELEMENT* PelementLookup_HT(const char* sz, HT* pht, bool fCreate, void* pv, bool* pfNew);   // 0x44e840 (link.h)
MOD* __stdcall PmodOrig(const char* sz);                                                // 0x495120
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, MOD* pmod);                                   // 0x480f60
ICOFFAuxSym* __stdcall PICOFFAuxSymComFind(MOD* pmod, COMRefPtr<IEnumAuxSym>& penum, unsigned char b);  // 0x48eac0
template<class M, class S> unsigned int __stdcall TkFromCoffSym(M* pmod, S* psym);      // 0x4764d0
extern "C" const GUID CLSID_CorMetaDataDispenser, IID_IMetaDataDispenserEx, CLSID_CLR_v2_MetaData, CLSID_CLR_v1_MetaData,
    IID_IMetaDataEmit, IID_IMetaDataImport, IID_IMetaDataFilter, IID_IMetaDataAssemblyImport, IID_IALink;
extern "C" HRESULT __stdcall LoadLibraryShim(const wchar_t* szDll, const wchar_t* szVersion, void* pvReserved, HMODULE* phmod);

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------------
// error reporting for metadata HRESULTs: CorFatal(NULL, 0x4bf, hr, false) after every failed metadata call
// ---------------------------------------------------------------------------------------------------------
#define MDHR(hr)    do { HRESULT _hr = (hr); if (_hr < 0) CorFatal(NULL, 0x4bf, _hr, false); } while (0)
#define ALHR(hr)    do { HRESULT _hr = (hr); if (_hr < 0) CorFatal(NULL, 0x4e8, _hr, false); } while (0)
#define CHECK_INTERNAL(f)   do { if (!(f)) Fatal(NULL, LNK_INTERNALERR, _ReturnAddress()); } while (0)

#define FILEWRITE_ENTRY(pv, cb)     FileWrite(FileWriteHandle, (pv), (cb))

extern NAME_LIST nlSupportLastError;                    // list FCorSupportLastError searches (/SUPPORTLASTERROR dlls)

// @ 0x004299f0
CTickCount::CTickCount(FILE* pf, CTickCount* pParent, const wchar_t* sz)
{
    pfile = pf;
    fPrint = pParent ? pParent->fPrint : false;
    f10 = 0;
    szName = sz ? sz : L"Final";
    tickStart = tickEnd = GetTickCount();
}

// @ 0x00429a30
CTickCount::~CTickCount()
{
    tickEnd = GetTickCount();
    if (fPrint) {
        fwprintf(pfile, L"%s: Total time = %d.%03ds\n", szName, (tickEnd - tickStart) / 1000,
                 (tickEnd - tickStart) % 1000);
        fflush(pfile);
    }
    fPrint = false;
}

// @ 0x00429a30
void CTickCount::FinalTime(void)
{
    tickEnd = GetTickCount();
    if (fPrint) {
        fwprintf(pfile, L"%s: Total time = %d.%03ds\n", szName, (tickEnd - tickStart) / 1000,
                 (tickEnd - tickStart) % 1000);
        fflush(pfile);
    }
    fPrint = false;
}

// @ 0x00429a80
int __cdecl CompareW(const void* pv1, const void* pv2)
{
    return _wcsicmp(*(const wchar_t* const*)pv1, *(const wchar_t* const*)pv2);
}

// @ 0x00429aa0 regs: ebx=sz
void __stdcall AddSupportLastErrorDll(const wchar_t* sz)
{
    AddArgumentToList(NULL, &nlSupportLastError, SzDup(sz), NULL);
}

// @ 0x00429b00 regs: esi=pimage edi=sz
bool __stdcall FCorSupportLastError(IMAGE* pimage, const wchar_t* sz)
{
    if (PargFindSz(sz, &nlSupportLastError) == NULL) {
        if (!pimage->fSupportLastError)
            return false;
        if (pimage->fSupportLastErrorList && bsearch(&sz, g_rgszSupportLastErrorDll, 0x70, 4, CompareW) == NULL)
            return false;
    }
    return true;
}

// @ 0x00429b60 regs: edi=szOrig
void __stdcall AddAssemblyModuleMap(const wchar_t* szOrig, const wchar_t* szNew)
{
    ARGUMENT_LIST* parg = PargFindSz(szOrig, &nlAssemblyModuleMap);
    if (parg != NULL) {
        HeapFree(Heap::hheap, 0, (void*)parg->szOrig);
        parg->szNew = szNew;
        parg->szOrig = szOrig;
        return;
    }
    AddArgumentToList(NULL, &nlAssemblyModuleMap, szOrig, szNew);
}

// @ 0x00429bb0 regs: esi=sz
const wchar_t* __stdcall SzMapAssemblyModule(const wchar_t* sz)
{
    ARGUMENT_LIST* parg = PargFindSz(sz, &nlAssemblyModuleMap);
    if (parg != NULL)
        return parg->szNew;
    return sz;
}

// @ 0x00429bd0 regs: ecx=pnl (the argument list is searched by the mapped name, szNew)
ARGUMENT_LIST* __stdcall PargFindSzModified(const wchar_t* sz, NAME_LIST* pnl)
{
    ARGUMENT_LIST* parg = pnl->pargFirst;
    for (unsigned int i = 0; i < pnl->carg; i++) {
        if (wcscmp(sz, parg->szNew) == 0)
            return parg;
        parg = parg->pargNext;
    }
    return NULL;
}

// @ 0x00429c30 regs: eax=szName
void __stdcall AddAssemblyResource(const wchar_t* szName, const wchar_t* szFile, bool fPrivate)
{
    if (PargFindSzModified(szName, &nlAssemblyResource) == NULL &&
        PargFindSzModified(szName, &nlAssemblyLinkResource) == NULL) {
        AddArgumentToList(NULL, &nlAssemblyResource, szFile, szName);
        nlAssemblyResource.pargLast->fPrivate = fPrivate;
        return;
    }
    Fatal(NULL, 0x524, szName);
}

// @ 0x00429c90 regs: eax=szName
void __stdcall AddAssemblyLinkResource(const wchar_t* szName, const wchar_t* szFile, bool fPrivate)
{
    if (PargFindSzModified(szName, &nlAssemblyLinkResource) == NULL &&
        PargFindSzModified(szName, &nlAssemblyResource) == NULL) {
        AddArgumentToList(NULL, &nlAssemblyLinkResource, szFile, szName);
        nlAssemblyLinkResource.pargLast->fPrivate = fPrivate;
        return;
    }
    Fatal(NULL, 0x524, szName);
}

// @ 0x00429cf0 the text of an HRESULT: the IErrorInfo description if there is one, else FormatMessage's
wchar_t* __stdcall CorGetErrorString(long hr, bool fNoErrorInfo)
{
    wchar_t* szMsg = NULL;
    if (!fNoErrorInfo) {
        IErrorInfo* perrinfo;
        HRESULT hrInfo = GetErrorInfo(0, &perrinfo);
        if (hrInfo >= 0 && hrInfo != S_FALSE) {
            BSTR bstr = NULL;
            if (perrinfo->GetDescription(&bstr) >= 0) {
                szMsg = SzDup(bstr);
                SysFreeString(bstr);
            }
            perrinfo->Release();
        }
        if (szMsg != NULL)
            return szMsg;
    }
    if (FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       NULL, hr, 0, (LPWSTR)&szMsg, 0, NULL) != 0)
        return szMsg;
    return NULL;
}

// @ 0x00429da0 regs: eax=fNoErrorInfo esi=hr
__declspec(noreturn) void __stdcall CorFatal(MOD* pmod, unsigned int msg, long hr, bool fNoErrorInfo)
{
    pmod->Fatal(msg, CorGetErrorString(hr, fNoErrorInfo));
}

// @ 0x00429dd0 regs: none (the message number 0x7e6 is fixed; callers' first argument is not used here)
void __stdcall CorError(MOD* pmod, unsigned int, long hr)
{
    IErrorInfo* perrinfo;
    wchar_t* szDesc = NULL;
    HRESULT hrInfo = GetErrorInfo(0, &perrinfo);
    if (hrInfo >= 0 && hrInfo != S_FALSE) {
        BSTR bstr = NULL;
        if (perrinfo->GetDescription(&bstr) >= 0) {
            szDesc = SzDup(bstr);
            SysFreeString(bstr);
        }
        perrinfo->Release();
    }
    if (szDesc == NULL)
        szDesc = L"";
    pmod->Error(0x7e6, hr, szDesc);
}

// @ 0x00429e50 regs: none (message number 0x1083 fixed)
void __stdcall CorWarning(MOD* pmod, unsigned int, long hr)
{
    IErrorInfo* perrinfo;
    wchar_t* szDesc = NULL;
    HRESULT hrInfo = GetErrorInfo(0, &perrinfo);
    if (hrInfo >= 0 && hrInfo != S_FALSE) {
        BSTR bstr = NULL;
        if (perrinfo->GetDescription(&bstr) >= 0) {
            szDesc = SzDup(bstr);
            SysFreeString(bstr);
        }
        perrinfo->Release();
    }
    if (szDesc == NULL)
        szDesc = L"";
    pmod->Warning(0x1083, hr, szDesc);
}

// the token of the mscorlib assembly reference; created on first use
// @ 0x00429ed0
unsigned int __stdcall TkMscorlib(bool fMustExist)
{
    if (tkMscorlibRef == 0) {
        long hr = GetAssemblyRefForMSCORLIB(pMDEmit, &tkMscorlibRef);
        if (hr == CLDB_E_RECORD_NOTFOUND) {
            if (fMustExist)
                Fatal(NULL, 0x523);
        } else if (hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
    }
    return tkMscorlibRef;
}

// @ 0x00429f30
unsigned int __stdcall TkMSVC(void)
{
    if (tkMSVCRef == 0)
        GetAssemblyRefFromName(pMDEmit, &tkMSVCRef, L"Microsoft.VisualC");
    return tkMSVCRef;
}

// the signature blob of the "stdcall + IsLongModifier" calling convention for an unmanaged entry
extern unsigned char g_rgbCorDllSig[15];                // 0x4b3df4

// @ 0x00429f60
void __stdcall GetCorDLLSig(const unsigned char** ppbSig, unsigned long* pcbSig)
{
    unsigned int tk;
    g_rgbCorDllSig[0] = 0;
    g_rgbCorDllSig[1] = 3;
    g_rgbCorDllSig[2] = 0x20;                                   // ELEMENT_TYPE_CMOD_REQD
    if (tkMscorlibRef == 0) {
        long hr = GetAssemblyRefForMSCORLIB(pMDEmit, &tkMscorlibRef);
        if (hr == CLDB_E_RECORD_NOTFOUND)
            Fatal(NULL, 0x523);
        if (hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
    }
    MDHR(COM3(pMDEmit, MDE_DEFINETYPEREFBYNAME, tkMscorlibRef, L"System.Runtime.CompilerServices.CallConvStdcall", &tk));
    unsigned long cbTk = CorSigCompressToken(tk, &g_rgbCorDllSig[3]);
    if (cbTk - 1 >= 2)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    *(unsigned int*)&g_rgbCorDllSig[3 + cbTk] = 0x20010f08;
    unsigned long cbTk2;
    if (tkMSVCRef == 0 && (GetAssemblyRefFromName(pMDEmit, &tkMSVCRef, L"Microsoft.VisualC"), tkMSVCRef == 0)) {
        cbTk2 = 0xffffffff;
        *pcbSig = cbTk + 9;
    } else {
        MDHR(COM3(pMDEmit, MDE_DEFINETYPEREFBYNAME, TkMSVC(), L"Microsoft.VisualC.IsLongModifier", &tk));
        cbTk2 = CorSigCompressToken(tk, &g_rgbCorDllSig[7 + cbTk]);
        *pcbSig = cbTk2 + 10 + cbTk;
        if (*pcbSig > 0xe)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    }
    unsigned char* pb = &g_rgbCorDllSig[7 + cbTk + cbTk2];
    *(unsigned short*)pb = 0x0f09;
    pb[2] = 1;
    *ppbSig = g_rgbCorDllSig;
}

// @ 0x0042a0f0
bool __stdcall FFriendAssembly(void)
{
    unsigned int tk;
    if (tkMscorlibRef == 0) {
        long hr = GetAssemblyRefForMSCORLIB(pMDEmit, &tkMscorlibRef);
        if (hr != CLDB_E_RECORD_NOTFOUND && hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
    }
    if (COM3(pMDImport, MDI_FINDTYPEREF, tkMscorlibRef, L"System.Runtime.CompilerServices.AssemblyAttributesGoHereM", &tk) == 0 &&
        COM4(pMDImport, MDI_FINDCUSTOMATTR, tk, L"System.Runtime.CompilerServices.InternalsVisibleToAttribute", 0, 0) == 0)
        return true;
    return false;
}

// @ 0x0042a190
void __stdcall DefineVoidCtorCustomAttribute(unsigned int tkOwner, unsigned int tkScope, const wchar_t* szType)
{
    unsigned int tkType, tkCtor, tkCA;
    MDHR(COM3(pMDEmit, MDE_DEFINETYPEREFBYNAME, tkScope, szType, &tkType));
    MDHR(COM5(pMDEmit, MDE_DEFINEMEMBERREF, tkType, L".ctor", g_rgbVoidCtorSig, 3, &tkCtor));
    MDHR(COM5(pMDEmit, MDE_DEFINECUSTOMATTR, tkOwner, tkCtor, g_rgbVoidCtorBlob, 4, &tkCA));
}

// @ 0x0042a240 regs: ecx, edi=pimage
unsigned int __stdcall ComDefineMethod(IMAGE* pimage, const wchar_t* szName, const unsigned char* pbSig,
                                       unsigned long cbSig, unsigned long dwFlags)
{
    unsigned int tkMethod;
    bool fMsil = pimage->clrType >= CLR_PURE && (pimage->fMsilMod || pimage->fMixedMsil);
    MDHR(COM8(pMDEmit, MDE_DEFINEMETHOD, 0, szName, dwFlags | 0x2016, pbSig, cbSig, 0, fMsil ? 0x80 : 0x85, &tkMethod));
    if (!pimage->fNoSuppressUnmanaged) {
        if (tkMscorlibRef == 0) {
            long hr = GetAssemblyRefForMSCORLIB(pMDEmit, &tkMscorlibRef);
            if (hr == CLDB_E_RECORD_NOTFOUND)
                Fatal(NULL, 0x523);
            if (hr < 0)
                CorFatal(NULL, 0x4bf, hr, false);
        }
        DefineVoidCtorCustomAttribute(tkMethod, tkMscorlibRef, L"System.Security.SuppressUnmanagedCodeSecurityAttribute");
    }
    long hr = AttachMarshaling(pMDEmit, tkMethod, pbSig, cbSig);
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, false);
    return tkMethod;
}

// @ 0x0042a350 regs: eax=pimage
unsigned int __stdcall CreateUnmanagedEntry(IMAGE* pimage, const char* szName, EXTERNAL* pext)
{
    const unsigned char* pbSig;
    unsigned long cbSig;
    if (!(pextEntry->flags & 1))
        return 0;
    if (!(pimage->wCharacteristics >> 13 & 1)) {
        pbSig = g_rgbExeEntrySig;
        cbSig = 3;
    } else
        GetCorDLLSig(&pbSig, &cbSig);
    wchar_t* szW = WszDupUtf8(szName);
    unsigned int tk = ComDefineMethod(pimage, szW, pbSig, cbSig, 0);
    HeapFree(Heap::hheap, 0, szW);

    unsigned int tkEntryNew = g_tkEntry;
    unsigned int tkLastNew = tkLastTce;
    if (pimage->fTce2 || pimage->fTce1) {
        CON* pcon = pext->pcon;
        tkEntryNew = tk;
        tkLastNew = tk;
        if (pcon != NULL) {
            tkLastNew = tkLastTce;
            if (!(pcon->flags >> 11 & 1))
                SaveTkEmitPcon_TCE(tk, pcon);
        }
    }
    tkLastTce = tkLastNew;
    g_tkEntry = tkEntryNew;

    if (g_prgMToUMTrans == NULL) {
        Array<TransInfo>* prg = (Array<TransInfo>*)PvAllocInl(sizeof(Array<TransInfo>));
        prg->rg = NULL;
        prg->cAlloc = 0;
        prg->c = 0;
        g_prgMToUMTrans = prg;
    }
    Array<TransInfo>* prg = g_prgMToUMTrans;
    if (!prg->setSize(prg->c + 1))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    prg->rg[prg->c - 1].tk = tk;
    prg->rg[prg->c - 1].pext = pext;
    return tk;
}

// @ 0x0042a490 writes the CLR header, the metadata blob and the managed resources into the output file
void IMAGE::WriteComStructures(void)
{
    if (pconCLRHeader == NULL)
        return;
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"IMAGE::WriteComStructures";

    FileSeek(FileWriteHandle, pconCLRHeader->ibFile, SEEK_SET);

    COR20HDR hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.cb = sizeof(hdr);
    hdr.MajorRuntimeVersion = 2;
    hdr.MinorRuntimeVersion = 0;
    if (!fCLRv1)
        hdr.MinorRuntimeVersion = 5;
    if (cbCLRMetadata != 0) {
        hdr.MetaDataVA = pconCLRMetadata->rva;
        hdr.MetaDataSize = cbCLRMetadata;
    }
    if (pconCLRStrongName != NULL) {
        hdr.StrongNameSignatureSize = pconCLRStrongName->cb - pconCLRStrongName->cbTrail;
        hdr.StrongNameSignatureVA = pconCLRStrongName->rva;
    }
    if (pconCLRResources != NULL && pconCLRResources->cb - pconCLRResources->cbTrail != 0) {
        hdr.ResourcesVA = pconCLRResources->rva;
        hdr.ResourcesSize = pconCLRResources->cb - pconCLRResources->cbTrail;
    }
    hdr.Flags = 0;
    if (clrType > CLR_IJW && (fMsilMod || fMixedMsil)) {
        hdr.Flags = 1;                                  // COMIMAGE_FLAGS_ILONLY
        if (clrType != CLR_SAFE && wMachine == IMAGE_FILE_MACHINE_I386)
            hdr.Flags = 3;                              // + COMIMAGE_FLAGS_32BITREQUIRED
    }
    unsigned int tkEntry = 0;
    if (pextEntry != NULL && (pextEntry->pmodTk == NULL || (tkEntry = TkEmitFromPTkMod((TKMOD*)&pextEntry->pmodTk)) == 0)) {
        tkEntry = pextEntry->tkMethod;
        hdr.Flags |= 0x10;                              // COMIMAGE_FLAGS_NATIVE_ENTRYPOINT
    }
    hdr.EntryPointToken = tkEntry;

    if (fPdb && !(wCharacteristics >> 13 & 1) && pextEntry != NULL) {
        unsigned short isec = cSections;
        if (!FSafeMSIL() && !(flags200 & 8)) {
            bool fWide;
            const char* szMain = NULL;
            const wchar_t* wszMain = NULL;
            EXTERNAL* pextMain;
            if (wSubsystem == 3)
                pextMain = LookForMain(this, &fWide, &szMain, &wszMain);
            else
                pextMain = LookForWinMain(this, &fWide, &szMain, &wszMain);
            if (pextMain != NULL && (pextMain->flags & 1)) {
                HCORENUM_T henum = 0;
                unsigned int tkMain;
                unsigned long cTokens;
                HRESULT hr = COM6(pMDImport, MDI_ENUMMETHODSWITHNAME, &henum, 0, wszMain, &tkMain, 1, &cTokens);
                if (hr >= 0 && cTokens == 1)
                    tkEntry = tkMain;
                COM1(pMDImport, MDI_CLOSEENUM, henum);
            }
        }
        DBG_AddPublicDBI(NULL, (bool)(isec + 1), (unsigned short)tkEntry, 0);
    }

    GRP* pgrpFixup = PgrpFind(psecReadOnlyData, ".rdata$ilfixup");
    if (pgrpFixup != NULL) {
        hdr.VTableFixupsSize = pgrpFixup->cb;
        hdr.VTableFixupsVA = pgrpFixup->cb == 0 ? 0 : pgrpFixup->rva;
    }

    FileWrite(FileWriteHandle, &hdr, sizeof(hdr));

    CStream* pstm = (CStream*)PvAllocInl(sizeof(CStream));
    pstm = new (pstm) CStream();
    pstm->AddRef();
    MDHR(COM2(pMDEmit, MDE_SAVETOSTREAM, pstm, 0));

    if (pMDFilter != NULL) {
        COM_RELEASE(pMDFilter);
        pMDFilter = NULL;
    }
    COM_RELEASE(pMDEmit);
    pMDEmit = NULL;
    COM_RELEASE(pMDDispenser);
    pMDDispenser = NULL;
    COM_RELEASE(pMDImport);
    pMDImport = NULL;

    FileSeek(FileWriteHandle, pconCLRMetadata->ibFile, SEEK_SET);
    FileWrite(FileWriteHandle, pstm->pbBase, pstm->pbEnd - pstm->pbBase);
    pstm->Release();

    if (pconCLRResources != NULL && pconCLRResources->cb != pconCLRResources->cbTrail) {
        FileSeek(FileWriteHandle, pconCLRResources->ibFile, SEEK_SET);
        BufferAllocator* palloc = Buffer::GetDefaultAllocator();
        unsigned char* pbBuf = NULL;
        ARGUMENT_LIST* parg = nlAssemblyResource.pargFirst;
        for (unsigned int i = 0; i < nlAssemblyResource.carg; i++) {
            int fd = FileOpen(parg->szOrig, 0, 0, 0);
            if (FileLength(fd) != (long)parg->cb)
                Fatal(parg->szOrig, 0x470);
            unsigned int cbPadded = (parg->cb + 7) & ~3u;
            if (pbBuf != NULL)
                palloc->DeAlloc(pbBuf);
            pbBuf = palloc->Alloc(cbPadded);
            *(unsigned long*)pbBuf = parg->cb;
            FileRead(fd, pbBuf + 4, parg->cb);
            memset(pbBuf + 4 + parg->cb, 0, cbPadded - 4 - parg->cb);
            FileWrite(FileWriteHandle, pbBuf, cbPadded);
            FileClose(fd, true);
            parg = parg->pargNext;
        }
        if (pbBuf != NULL)
            palloc->DeAlloc(pbBuf);
    }
    CoUninitialize();
    szPhase = szPhaseSave;
}

// @ 0x0042aa40 sizes the managed resources and creates the .rdata contribution that holds them
void IMAGE::PrepClrResources(void)
{
    unsigned long cbTotal = 0;
    ARGUMENT_LIST* parg = nlAssemblyResource.pargFirst;
    for (unsigned int i = 0; i < nlAssemblyResource.carg; i++) {
        struct _stat64i32 st;
        if (_wstat64i32(parg->szOrig, &st) == -1)
            Fatal(NULL, 0x49d, parg->szOrig);
        parg->cb = st.st_size;
        parg->ib = cbTotal;
        cbTotal += (st.st_size + 7) & ~3u;
        parg = parg->pargNext;
    }
    if (cbTotal != 0) {
        pconCLRResources = PconNew((MOD*)this, pmodLinker, ".rdata", 0x40300040, cbTotal);
        if (fTce2 || fTce1)
            InitNodePcon(this, pconCLRResources, "<CLR resources>", true);
    }
}

// @ 0x0042ab00 regs: ebx=pimage; creates the metadata dispenser and the emit scope on first use
void __stdcall InitCor(IMAGE* pimage)
{
    if (!fInitCor)
        return;
    HRESULT hr = CoInitialize(NULL);
    if (hr < 0)
        CorFatal(NULL, 0x4be, hr, true);
    hr = CoCreateInstance(CLSID_CorMetaDataDispenser, NULL, CLSCTX_INPROC_SERVER, IID_IMetaDataDispenserEx,
                          (void**)&pMDDispenser);
    if (hr < 0)
        CorFatal(NULL, 0x4be, hr, true);

    VARIANT var;
    var.vt = VT_UI4;
    var.ulVal = 0x13b818;
    MDHR(COM2(pMDDispenser, MDE_SETOPTION, &MetaDataCheckDuplicatesFor, &var));
    var.vt = VT_UI4;
    var.ulVal = (pimage->fRefToDefOff == 0);
    MDHR(COM2(pMDDispenser, MDE_SETOPTION, &MetaDataLinkerOptions, &var));
    var.vt = VT_UI4;
    var.ulVal = 8;
    COM2(pMDDispenser, MDE_SETOPTION, &MetaDataMergerOptions, &var);

    hr = COM4(pMDDispenser, 0x0c, &CLSID_CLR_v2_MetaData, 0, &IID_IMetaDataEmit, &pMDEmit);   // DefineScope
    if (hr < 0) {
        fCLRv1 = true;
        hr = COM4(pMDDispenser, 0x0c, &CLSID_CLR_v1_MetaData, 0, &IID_IMetaDataEmit, &pMDEmit);
        if (hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
    }
    CON* pcon = pimage->PconNew((MOD*)pimage, pimage->pmodLinker, ".rdata", 0x40300040, 0x48);
    pconCLRHeader = pcon;
    if (pimage->FBuildGraph())
        InitNodePcon(pimage, pcon, "<CLR Header>", true);
    hr = COM2(pMDEmit, 0x00, &IID_IMetaDataImport, &pMDImport);                                // QueryInterface
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, true);
    MDHR(COM1(pMDEmit, MDE_SETHANDLER, &g_maptokenImage));
    g_pimageCor = pimage;
    fInitCor = false;
}

// @ 0x0042ad00 merges one object's CLR metadata into the output scope: opens the CON's bytes as a metadata scope,
// marks every token the object defines (the 'k' symbols that belong to the object and are still live) in the scope's
// IMetaDataFilter, records each external symbol's token, then IMetaDataEmit::Merge()s the filtered scope
void __stdcall ProcessCORMeta(IMAGE* pimage, MOD* pmod, CON* pcon)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"ProcessCORMeta";

    COMRefPtr<IUnk> psecsym;
    void* psymtab = pmod->psymtab;
    int isecCon = (int)(((char*)pcon - (char*)pcon->pmod->rgcon) >> 6) + 1;
    if (COM2(psymtab, 0x28, isecCon, &psecsym) < 0)
        Fatal(NULL, 0x4d4);

    MOD* pmodOwner;
    struct { MOD* pmod; unsigned long ul; } owner;
    if (COM1(psecsym, 0x3c, &owner) < 0 || (owner.pmod == NULL && owner.ul == 0))
        pmodOwner = pmod;
    else
        pmodOwner = owner.pmod;
    if (pmodOwner == g_pmodCIL)
        Fatal(NULL, 0x4d4);

    if (Tool != 4 && Tool != 1) {
        if (fINCR) {
            OnExitCleanup();
            ExitProcess(SpawnFullBuild(false, NULL));
        }
        if (!fIncrDbFile) {
            InitCor(pimage);

            // the section's raw bytes and size
            COMRefPtr<IUnk> psecdata;
            void* pvData;
            unsigned long cbData;
            if (COM2(psymtab, 0x24, isecCon, &psecdata) < 0 || COM2(psecdata, 0x0c, &pvData, &cbData) < 0 ||
                pvData == NULL || cbData != pcon->cb)
                Fatal(NULL, 0x4d4);

            COMRefPtr<IUnk> pimp;                                                   // the object's metadata scope
            MDHR(COM5(pMDDispenser, 0x14, pvData, pcon->cb, 2 /* ofReadOnly... */, &IID_IMetaDataImport, &pimp));
            COMRefPtr<IUnk> pfilter;
            if (COM2(pimp, 0x00, &IID_IMetaDataFilter, &pfilter) < 0)
                CorFatal(NULL, 0x4bf, E_NOINTERFACE, true);
            MDHR(COM0(pfilter, 0x0c));                                               // UnmarkAll

            COMRefPtr<IUnk> psymenum;
            if (COM1(psymtab, 0x34, &psymenum) < 0)
                pmod->Fatal(0x4d3);
            COMRefPtr<IUnk> psyms;
            if (COM1(psymenum, 0x1c, &psyms) < 0)
                pmod->Fatal(0x4d3);

            ICOFFSymRO* psym = NULL;
            unsigned long cFetched;
            unsigned int isym = 1;
            HRESULT hr = COM3(psyms, 0x0c, 1, &psym, &cFetched);
            while (hr >= 0 && psym != NULL) {
                MOD* pmodSym = PmodOrig(psym, pmodOwner);
                if (pmodSym == pmodOwner) {
                    unsigned char chType;
                    if (COM1(psym, 0x18, &chType) < 0)
                        pmod->Fatal(0x4d3);
                    if (chType == 'k') {
                        unsigned int tk = TkFromCoffSym<MOD, ICOFFSymRO>(pmodSym, psym);
                        int isecSym;
                        if (COM1(psym, 0x10, &isecSym) < 0)
                            pmod->Fatal(0x4d3);
                        bool fSkip = false;
                        if (isecSym > 0) {
                            CON* pconSym = (CON*)((char*)pmodOwner->rgcon + (isecSym - 1) * 0x40);
                            unsigned char bClass = *((unsigned char*)pconSym + 0x34);
                            if ((pconSym->flags & 0x1000) && (bClass == 8 || bClass == 5) && (pconSym->flags >> 11 & 1))
                                fSkip = true;
                        }
                        if (!fSkip) {
                            MDHR(COM1(pfilter, 0x10, tk));                           // MarkToken
                            if (isecSym > 0 || isecSym == -1) {
                                COMRefPtr<IEnumAuxSym> paux;
                                if (COM1(psym, 0x30, &paux) < 0)
                                    pmod->Fatal(0x4d3);
                                ICOFFAuxSym* pauxsym = PICOFFAuxSymComFind(pmodSym, paux, 1);
                                if (pauxsym == NULL)
                                    pmod->Fatal(0x4d3);
                                unsigned int iExt;
                                if (COM1(psymtab, 0x14, &iExt) < 0)
                                    pmod->Fatal(0x4d3);
                                if (COM1(pauxsym, 0x54, &isecSym) < 0)
                                    pmod->Fatal(0x4d3);
                                if (isecSym <= (int)isym)
                                    pmod->Fatal(0x4d3);
                                g_mpisymtkExternal[isym] = tk;
                                COM_RELEASE(pauxsym);
                            }
                        }
                    }
                }
                psym = NULL;
                isym++;
                hr = COM3(psyms, 0x0c, 1, &psym, &cFetched);
            }

            // hand the filtered scope to Merge with fresh token-map and error callbacks
            COM1(pimp, 0x18, 1);
            CMapToken* pmaptoken = new CMapToken;
            pmod->pmaptoken = pmaptoken;
            CMetaError* pmeterr = new CMetaError(pmod);
            pmod->pmeterr = pmeterr;
            MDHR(COM3(pMDEmit, MDE_MERGE, (IUnk*)pimp, pmod->pmaptoken, pmeterr));
            szPhase = szPhaseSave;
            return;
        }
        errInc = (ERRINC)6;
    }
}

// @ 0x0042b370 regs: none
void __stdcall ComMetaMergeEnd(IMAGE* pimage)
{
    szPhase = L"ComMetaMergeEnd";
    if (g_fVerbose)
        Message(0x2353);
    CTickCount tic(stdout, &ticCounter, L"  MD Merge");
    HRESULT hr = COM0(pMDEmit, MDE_MERGEEND);
    tic.FinalTime();
    if (g_fVerbose)
        Message(0x2354);
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, false);
}

// @ 0x0042b4c0 regs: eax=pcon: follows the selected-COMDAT map to its final selection
CON* __stdcall PconSelectedComdat(CON* pcon)
{
    unsigned int idx;
    while (g_mpconSelected.find(pcon, &idx)) {
        unsigned int idx2;
        if (g_mpconSelected.find(pcon, &idx2))
            pcon = g_mpconSelected.rgVal[idx2];
    }
    return pcon;
}

// @ 0x0042b520 regs: none
void __stdcall ComInitTCE(IMAGE* pimage)
{
    if (pMDEmit == NULL)
        return;
    HRESULT hr = COM2(pMDEmit, 0x00, &IID_IMetaDataFilter, &pMDFilter);
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, true);
    BuildTokenMap(pimage);
    MDHR(COM0(pMDFilter, 0x0c));                                // UnmarkAll
}

// @ 0x0042b580
void __stdcall ComCloseAssembly(void)
{
    if (pALink == NULL)
        return;
    HRESULT hr = COM1(pALink, 0x64, mdAssembly);                // IALink::EmitManifest/CloseAssembly
    if (hr < 0)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    if (CMetaError::m_cerror != 0)
        Fatal(NULL, 0x4e7);
    COM_RELEASE(pALink);
    pALink = NULL;
}

// @ 0x0042b5e0 emits System.Diagnostics.DebuggableAttribute on the assembly
void __stdcall SetAssemblyDebug(IMAGE* pimage)
{
    unsigned char rgbSigCtor[5] = { 0x20, 2, 1, 2, 2 };     // HASTHIS, 2 params, void, bool, bool
    unsigned char rgbBlob[6];                               // prolog 0x0001, (fTrackInfo, fDisableOpt), 0 named args
    rgbBlob[0] = 1;
    rgbBlob[1] = 0;
    rgbBlob[2] = pimage->fDebugOpt != 0;
    rgbBlob[3] = pimage->fDebugOpt != 0;
    rgbBlob[4] = 0;
    rgbBlob[5] = 0;
    unsigned int tkType, tkCtor, tkCA;

    if (tkMscorlibRef == 0) {
        long hr = GetAssemblyRefForMSCORLIB(pMDEmit, &tkMscorlibRef);
        if (hr == CLDB_E_RECORD_NOTFOUND)
            Fatal(NULL, 0x523);
        if (hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
    }
    MDHR(COM3(pMDEmit, MDE_DEFINETYPEREFBYNAME, tkMscorlibRef, L"System.Diagnostics.DebuggableAttribute", &tkType));
    MDHR(COM5(pMDEmit, MDE_DEFINEMEMBERREF, tkType, L".ctor", rgbSigCtor, 5, &tkCtor));

    const unsigned char* pbOld;
    unsigned long cbOld;
    if (COM4(pMDImport, MDI_FINDCUSTOMATTR, TKASSEMBLY, L"System.Diagnostics.DebuggableAttribute", &pbOld, &cbOld) == 0) {
        if (cbOld == 6 && memcmp(pbOld, rgbBlob, 6) == 0)
            return;
        Warning(NULL, 0x1092, L"/ASSEMBLYDEBUG");
        HCORENUM_T henum = 0;
        unsigned int tkAttr;
        unsigned long cAttr;
        HRESULT hr = COM6(pMDImport, MDI_ENUMCUSTOMATTR, &henum, TKASSEMBLY, tkCtor, &tkAttr, 1, &cAttr);
        if (hr < 0 || cAttr != 1)
            CorFatal(NULL, 0x4bf, hr, false);
        COM1(pMDImport, MDI_CLOSEENUM, henum);
        MDHR(COM3(pMDEmit, MDE_SETCUSTOMATTRVALUE, tkAttr, rgbBlob, 6));
        return;
    }
    MDHR(COM5(pMDEmit, MDE_DEFINECUSTOMATTR, TKASSEMBLY, tkCtor, rgbBlob, 6, &tkCA));
}

// @ 0x0042b8f0 is szFile one of the assembly's modules (after /ASSEMBLYMODULE name mapping)?
bool __stdcall FDupAssemblyModule(const wchar_t* szFile, ARGUMENT_LIST* parg)
{
    wchar_t szFull[MAX_PATH];
    for (; parg != NULL; parg = parg->pargNext) {
        const wchar_t* szCand = parg->szOrig;
        ARGUMENT_LIST* pmap = nlAssemblyModuleMap.pargFirst;
        for (unsigned int i = 0; i < nlAssemblyModuleMap.carg; i++) {
            if (lstrcmpiW(szCand, pmap->szOrig) == 0) {
                szCand = pmap->szNew;
                break;
            }
            pmap = pmap->pargNext;
        }
        if (_wfullpath(szFull, szCand, MAX_PATH) == NULL)
            Fatal(NULL, 0x450, szCand);
        if (lstrcmpiW(szFile, szFull) == 0)
            return true;
    }
    return false;
}

// @ 0x0042b9c0 every module a type reference resolves into must be a file of the assembly (error 0x7eb otherwise)
void __stdcall VerifyModuleRef(void)
{
    ISet setModRef;                                     // ModuleRef rids that some TypeRef resolves into
    setModRef.rgdw = NULL;
    setModRef.cdw = 0;
    setModRef.cdwAlloc = 0;

    HCORENUM_T henum = 0;
    unsigned int tkTypeRef;
    unsigned long cTokens;
    HRESULT hr = COM4(pMDImport, MDI_ENUMTYPEREFS, &henum, &tkTypeRef, 1, &cTokens);
    while (hr >= 0 && cTokens == 1) {
        unsigned int tkScope;
        MDHR(COM5(pMDImport, MDI_GETTYPEREFPROPS, tkTypeRef, &tkScope, 0, 0, 0));
        if ((tkScope & 0xff000000) == 0x1a000000) {     // mdtModuleRef
            unsigned int rid = tkScope & 0xffffff;
            if (!setModRef.ensureRoomFor(rid))
                Fatal(NULL, LNK_OUTOFMEMORY);
            setModRef.rgdw[rid >> 5] |= 1 << (rid & 31);
        }
        hr = COM4(pMDImport, MDI_ENUMTYPEREFS, &henum, &tkTypeRef, 1, &cTokens);
    }
    COM1(pMDImport, MDI_CLOSEENUM, henum);

    void* passemimp;
    hr = COM2(pMDEmit, 0x00, &IID_IMetaDataAssemblyImport, &passemimp);
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, false);

    unsigned int cBad = 0;
    for (unsigned int rid = 0; rid < setModRef.cdw * 32; rid++) {
        if (!(setModRef.rgdw[rid >> 5] & (1 << (rid & 31))))
            continue;
        wchar_t szModRef[MAX_PATH];
        unsigned long cch;
        hr = COM4(pMDImport, MDI_GETMODULEREFPROPS, rid | 0x1a000000, szModRef, MAX_PATH, &cch);
        if (hr < 0 || cch >= MAX_PATH)
            CorFatal(NULL, 0x4bf, hr, false);
        if (wcscmp(szModRef, L"") == 0)
            continue;
        bool fFound = false;
        HCORENUM_T henumFile = 0;
        unsigned int tkFile;
        unsigned long cFile;
        hr = COM4(passemimp, MDAI_ENUMFILES, &henumFile, &tkFile, 1, &cFile);
        while (hr >= 0 && cFile == 1) {
            wchar_t szFile[MAX_PATH];
            unsigned long cchFile;
            hr = COM7(passemimp, MDAI_GETFILEPROPS, tkFile, szFile, MAX_PATH, &cchFile, 0, 0, 0);
            if (hr < 0 || cchFile >= MAX_PATH)
                CorFatal(NULL, 0x4bf, hr, false);
            if (lstrcmpiW(szModRef, szFile) == 0) {
                fFound = true;
                break;
            }
            hr = COM4(passemimp, MDAI_ENUMFILES, &henumFile, &tkFile, 1, &cFile);
        }
        COM1(passemimp, MDAI_CLOSEENUM, henumFile);
        if (!fFound) {
            Error(OutFilename, 0x7eb, szModRef);
            cBad++;
        }
    }
    if (cBad != 0)
        Fatal(OutFilename, 0x51f, cBad);
    COM_RELEASE(passemimp);
    if (setModRef.rgdw != NULL)
        HeapFree(Heap::hheap, 0, setModRef.rgdw);
}

// @ 0x0042bd50 regs: ecx=pimage; builds the assembly manifest through alink.dll's IALink
void __stdcall ComBuildAssembly(IMAGE* pimage)
{
    HMODULE hmodALink;
    HRESULT hr = LoadLibraryShim(L"alink.dll", NULL, NULL, &hmodALink);
    if (hr < 0)
        CorFatal(NULL, 0x4be, hr, true);
    typedef HRESULT (__stdcall* PFNCREATEALINK)(const GUID&, void**);
    PFNCREATEALINK pfnCreateALink = (PFNCREATEALINK)GetProcAddress(hmodALink, "CreateALink");
    if (pfnCreateALink == NULL)
        Fatal(NULL, 0x495);
    hr = pfnCreateALink(IID_IALink, &pALink);
    if (hr < 0)
        CorFatal(NULL, 0x4be, hr, true);

    ALHR(COM1(pALink, 0x0c, pMDDispenser));                                     // IALink::Init
    wchar_t* szOut = SzDup(OutFilename);
    hr = COM4(pALink, 0x14, szOut, pMDEmit, 0, &mdAssembly);                    // SetAssemblyFile
    HeapFree(Heap::hheap, 0, szOut);
    ALHR(hr);
    ALHR(COM1(pALink, 0x68, mdAssembly));                                       // (assembly options)

    if (!pimage->FSafeMSIL() && !(pimage->flags200 & 0x80000000)) {
        unsigned int tkType;
        if (COM3(pMDImport, MDI_FINDTYPEREF, TkMscorlib(false), L"System.Runtime.CompilerServices.AssemblyAttributesGoHere",
                 &tkType) == 0) {
            const unsigned char* pbAttr;
            unsigned long cbAttr;
            if (COM4(pMDImport, MDI_FINDCUSTOMATTR, tkType, L"System.Security.AllowPartiallyTrustedCallersAttribute",
                     &pbAttr, &cbAttr) == 0 && cbAttr > 2)
                Warning(NULL, 0x109b, L"/ALLOWPARTIALLYTRUSTEDCALLERS");
        }
    }

    if (pimage->flags200 & 0x800000) {                                          // /DELAYSIGN
        VARIANT_BOOL fDelay = -(pimage->fDelaySign != 0);
        hr = COM6(pALink, 0x4c, mdAssembly, mdAssembly, 0x10, VT_BOOL, fDelay, 0);   // SetAssemblyProps
        ALHR(hr);
        if (hr == 1)
            Warning(NULL, 0x1092, L"/DELAYSIGN");
    }

    if (pimage->szKeyFile != NULL) {
        BSTR bstr = SysAllocString(pimage->szKeyFile);
        hr = COM6(pALink, 0x4c, mdAssembly, mdAssembly, 0xc, bstr, VT_BSTR, 0);
        SysFreeString(bstr);
        ALHR(hr);
        if (hr == 1)
            Warning(NULL, 0x1092, L"/KEYFILE");
        while (pimage->szKeyContainer != NULL) {
            bstr = SysAllocString(pimage->szKeyContainer);
            hr = COM6(pALink, 0x4c, mdAssembly, mdAssembly, 0xd, bstr, VT_BSTR, 0);
            SysFreeString(bstr);
            if (hr >= 0) {
                if (hr == 1)
                    Warning(NULL, 0x1092, L"/KEYCONTAINER");
                break;
            }
            ALHR(hr);
        }
    } else if (szReproDir != NULL) {
        unsigned int tkType;
        if (COM3(pMDImport, MDI_FINDTYPEREF, TkMscorlib(false), L"System.Runtime.CompilerServices.AssemblyAttributesGoHere",
                 &tkType) == 0) {
            const unsigned char* pbAttr;
            unsigned long cbAttr;
            if (COM4(pMDImport, MDI_FINDCUSTOMATTR, tkType, L"System.Reflection.AssemblyKeyFileAttribute", &pbAttr,
                     &cbAttr) == 0 && cbAttr > 2) {
                unsigned long cchName;
                CorSigUncompressData(pbAttr + 2, &cchName);
                wchar_t* szKey = WszDupUtf8((const char*)pbAttr);
                CopyFileToReproDir(szKey, L"/keyfile:", NULL, szKey, false);
                FreePv(szKey);
            }
        }
    }

    ARGUMENT_LIST* parg = nlAssemblyFiles.pargFirst;
    for (unsigned int i = 0; i < nlAssemblyFiles.carg; i++, parg = parg->pargNext) {
        wchar_t szFull[MAX_PATH];
        const wchar_t* szMapped = SzMapAssemblyModule(parg->szOrig);
        if (FDupFilename(szMapped, parg, szFull) || FDupAssemblyModule(szFull, parg->pargNext))
            continue;
        LinkerInputFileInfo info;
        memset(&info, 0, sizeof(info));
        int fd = FileOpen(szFull, 0, 0, 0x8000);
        long cb = FileSeek(fd, 0, SEEK_END);
        if (!FILImage(fd, szFull, cb, &info))
            Fatal(szFull, 0x520);
        FileClose(fd, true);
        SzCanonFilename(szFull);
        if (g_fVerbose)
            Message(0x2355, szFull);
        unsigned int tkFile;
        hr = COM6(pALink, 0x10, szFull, 0, 1, &tkFile, 0, 0);                   // ImportFile
        if (hr < 0)
            Fatal(NULL, 0x517, hr, CorGetErrorString(hr, false), parg->szOrig);
        ALHR(COM5(pALink, 0x1c, mdAssembly, tkFile, 0, 0, 0));                  // AddFile
    }

    VerifyModuleRef();

    parg = nlAssemblyResource.pargFirst;
    for (unsigned int i = 0; i < nlAssemblyResource.carg; i++, parg = parg->pargNext)
        ALHR(COM6(pALink, 0x40, mdAssembly, mdAssembly, parg->szNew, parg->ib, parg->fPrivate ? 2 : 1, 0));   // EmbedResource

    parg = nlAssemblyLinkResource.pargFirst;
    for (unsigned int i = 0; i < nlAssemblyLinkResource.carg; i++, parg = parg->pargNext)
        ALHR(COM6(pALink, 0x44, mdAssembly, parg->szOrig, 0, parg->szNew, parg->fPrivate ? 2 : 1, 0));         // AddResFile

    // strong name signature space
    unsigned long cbSignature = 0;
    ALHR(COM2(pALink, 0x5c, mdAssembly, &cbSignature));                         // GetStrongNameSize
    if (cbSignature != 0) {
        pconCLRStrongName = pimage->PconNew((MOD*)pimage, pimage->pmodLinker, ".rdata", 0x40000040, cbSignature);
        if (pimage->fTce2 || pimage->fTce1)
            InitNodePcon(pimage, pconCLRStrongName, "<CLR strong name>", true);
    }
    ALHR(COM1(pALink, 0x60, mdAssembly));                                       // EmitManifest
    if (CMetaError::m_cerror != 0)
        Fatal(NULL, 0x4e7);
}

// @ 0x0042c450 is the token a valid managed entry point: a static method, ()->void or ()->int, or (string[])->void/int
bool __stdcall FValidCorEntry(unsigned int tkMethod)
{
    void* pimp;
    HRESULT hr = COM2(pMDEmit, 0x00, &IID_IMetaDataImport, &pimp);
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, false);
    const unsigned char* pbSig;
    unsigned long cbSig;
    hr = COM4(pimp, 0x78, tkMethod, &pbSig, &cbSig, 0);                           // method signature
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, false);

    unsigned long callconv;
    if ((char)*pbSig < 0)
        callconv = CorSigUncompressBigData(pbSig);
    else
        callconv = *pbSig++;
    unsigned long cParams;
    if ((char)*pbSig < 0)
        cParams = CorSigUncompressBigData(pbSig);
    else
        cParams = *pbSig++;
    while (*pbSig == ELEMENT_TYPE_CMOD_REQD || *pbSig == ELEMENT_TYPE_CMOD_OPT)           // skip custom modifiers
        pbSig += ((char)pbSig[1] < 0) ? (((pbSig[1] & 0xc0) == 0x80) ? 3 : 5) : 2;
    unsigned char etRet = *pbSig++;
    bool fValid = true;
    if (callconv == 0 && cParams < 2 && (etRet == ELEMENT_TYPE_VOID || etRet == ELEMENT_TYPE_I4 || etRet == ELEMENT_TYPE_U4)) {
        if (cParams == 0)
            goto done;
        while (*pbSig == ELEMENT_TYPE_CMOD_REQD || *pbSig == ELEMENT_TYPE_CMOD_OPT)
            pbSig += ((char)pbSig[1] < 0) ? (((pbSig[1] & 0xc0) == 0x80) ? 3 : 5) : 2;
        if (*pbSig++ == ELEMENT_TYPE_SZARRAY) {
            while (*pbSig == ELEMENT_TYPE_CMOD_REQD || *pbSig == ELEMENT_TYPE_CMOD_OPT)
                pbSig += ((char)pbSig[1] < 0) ? (((pbSig[1] & 0xc0) == 0x80) ? 3 : 5) : 2;
            if (*pbSig == ELEMENT_TYPE_STRING)
                goto done;
        }
    }
    fValid = false;
done:
    COM_RELEASE(pimp);
    return fValid;
}

// @ 0x0042c630 regs: edi=pimage
void __stdcall CreateCOREntry(IMAGE* pimage)
{
    if ((pimage->fCLRStub && (pimage->wCharacteristics >> 13 & 1)) || !g_fSawCORMeta || !(pextEntry->flags & 1))
        return;
    const char* szEntry = SZ_OF_EXT(pimage, pextEntry);
    unsigned int tk;
    if (pextEntry->pmodTk == NULL || (tk = TkEmitFromPTkMod((TKMOD*)&pextEntry->pmodTk)) == 0) {
        if (IsMSILSymbol(szEntry))
            Fatal(NULL, 0x507, SzOutputSymbolName(szEntry, true));
        tk = CreateUnmanagedEntry(pimage, szEntry, pextEntry);
        pextEntry->pmodTk = pimage->pmodLinker;
        pextEntry->tkEmit = tk;
        if (tk == 0)
            return;
    }
    if (pimage->clrThreadAttr > 1 && !(pimage->wCharacteristics >> 13 & 1)) {
        int hrSTA = COM4(pMDImport, MDI_FINDCUSTOMATTR, tk, L"System.STAThreadAttribute", 0, 0);
        int hrMTA = COM4(pMDImport, MDI_FINDCUSTOMATTR, tk, L"System.MTAThreadAttribute", 0, 0);
        if (hrSTA == 0)
            Warning(NULL, 0x1097, SzOutputSymbolName(szEntry, true), L"/CLRTHREADATTRIBUTE:MTA");
        else if (hrMTA != 0)
            DefineVoidCtorCustomAttribute(tk, TkMscorlib(true), L"System.MTAThreadAttribute");
    }
}

// @ 0x0042c7b0 regs: esi=pimage
void __stdcall VerifyCOREntry(IMAGE* pimage)
{
    if (pextEntry == NULL || !g_fSawCORMeta)
        return;
    const char* szEntry = SZ_OF_EXT(pimage, pextEntry);
    unsigned int tk = 0;
    if (pextEntry->pmodTk != NULL)
        tk = TkEmitFromPTkMod((TKMOD*)&pextEntry->pmodTk);
    if (pimage->fCLRStub && (pimage->wCharacteristics >> 13 & 1) && (szEntry == NULL || !IsMSILSymbol(szEntry))) {
        if (!g_fLTCG || !g_fSawILImage || tk == 0)
            return;
    }
    if (pimage->clrType < CLR_PURE || (!pimage->fMsilMod && !pimage->fMixedMsil)) {
        if (pimage->wCharacteristics >> 13 & 1)
            return;
    } else if (pimage->wCharacteristics >> 13 & 1)
        Fatal(NULL, 0x506);
    if (!FValidCorEntry(tk))
        Fatal(NULL, 0x507, SzOutputSymbolName(szEntry, true));
}

// @ 0x0042c890 regs: esi=pimage
void __stdcall CreateCORPcons(IMAGE* pimage)
{
    if (pconCLRHeader != NULL) {
        pconCLRMetadata = pimage->PconNew((MOD*)pimage, pimage->pmodLinker, ".rdata", 0x40400040, 1);
        if (pimage->fTce2 || pimage->fTce1)
            InitNodePcon(pimage, pconCLRMetadata, "<CLR metadata>", true);
    }
}

// @ 0x0042c8e0 finalises the metadata (named after the output file) and records its size in the metadata CON
void __stdcall UpdateCORPcons(void)
{
    if (pconCLRMetadata == NULL)
        return;
    wchar_t szFName[256], szExt[256], szModName[512];
    _wsplitpath_s(OutFilename, NULL, 0, NULL, 0, szFName, 256, szExt, 256);
    wcscpy_s(szModName, 512, szFName);
    wcscat_s(szModName, 512, szExt);
    MDHR(COM1(pMDEmit, 0x0c, szModName));                                          // SetModuleProps

    CTickCount tic(stdout, &ticCounter, L"  MD Finalize");
    unsigned long cbMetadata = 0;
    HRESULT hr = COM2(pMDEmit, 0x18, 2, &cbMetadata);                              // GetSaveSize(cssAccurate)
    tic.FinalTime();
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, false);
    cbCLRMetadata = cbMetadata;
    pconCLRMetadata->cb = cbMetadata;                                              // CON +8
}

// @ 0x0042ca90 regs: edi=pmod... calls ComMetaUpdate for every COMDAT definition that was emitted
void __stdcall WriteComdatMetainfo(bool fOnlyReferenced)
{
    EnumMap<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> > enm;
    enm.pmap = &g_mppexttkmodComdat;
    enm.i = -1;
    while (enm.next()) {
        EXTERNAL* pext = enm.pmap->rgKey[enm.i];
        CON* pcon = pext->pcon;
        while (pcon != NULL && (pcon->flags & 0x4000))
            pcon = pcon->pconNext;
        if (!(pcon->flags >> 11 & 1) && (!fOnlyReferenced || (pcon->flags & 0x2000))) {
            TKMOD tkmod = enm.pmap->rgVal[enm.i];
            ComMetaUpdate(tkmod.pmod, tkmod.tk, pcon->rva);
        }
    }
}

// @ 0x0042cb40 regs: ecx=pimage; finds the next module (after *ppmod) that defines token tk's image-relative symbol
bool __stdcall InvMapTk(IMAGE* pimage, unsigned int tk, unsigned int tkMask, unsigned int* ptkOut, MOD** ppmod)
{
    MOD* pmodStart = *ppmod;
    LIB* plib = NULL;
    for (;;) {
        plib = (plib == NULL) ? pimage->plibHead : *(LIB**)((char*)plib + 0x44);
        if (plib == NULL)
            return false;
        if (pmodStart != NULL && pmodStart->plib != plib)
            continue;
        MOD* pmod = NULL;
        for (;;) {
            pmod = (pmod == NULL) ? *(MOD**)((char*)plib + 0x40) : pmod->pmodNext;
            if (pmod == NULL)
                break;
            if (pmodStart == NULL) {
                if (pmod->pmaptoken != NULL) {
                    EnumMap<unsigned long, unsigned int, RvaTargetHashClass> enm;
                    enm.pmap = &pmod->pmaptoken->mp;
                    enm.i = -1;
                    while (enm.next()) {
                        unsigned int tkEmit = enm.pmap->rgKey[enm.i];
                        if ((IMAGE*)enm.pmap->rgVal[enm.i] == (IMAGE*)(UINT_PTR)tk && (tkMask == 0 || (tkEmit & 0xff000000) == tkMask)) {
                            *ppmod = pmod;
                            *ptkOut = tkEmit;
                            return true;
                        }
                    }
                }
            } else if (pmodStart == pmod)
                pmodStart = NULL;
        }
    }
}

// @ 0x0042cc30 regs: edi=pmod; the token of an MSIL symbol name in a module's own metadata
bool __stdcall TkFromSzSymbol(const char* szSym, MOD* pmodTk, unsigned int* ptkOut, unsigned long* pdwFlags)
{
    if (!IsMSILSymbol(szSym))
        return false;
    MOD* pmodScope = (pmodTk->flags >> 6 & 1) ? g_pmodCIL : pmodTk;
    COMRefPtr<IUnk> psymtab;
    COMRefPtr<IUnk> psyms;
    if (COM1(pmodScope->psymtab, 0x34, &psymtab) >= 0 && COM1(psymtab, 0x1c, &psyms) >= 0) {
        COMRefPtr<IUnk> psym;
        unsigned long cFetched;
        for (;;) {
            HRESULT hr = COM3(psyms, 0x0c, 1, &psym, &cFetched);
            if (hr < 0 || psym == NULL)
                return false;
            if (pmodScope != pmodTk) {
                MOD* pmodSym;
                if (COM1(psym, 0x24, &pmodSym) < 0)
                    pmodTk->Fatal(0x4d3);
                if (pmodSym != pmodTk)
                    continue;
            }
            COMRefPtr<IUnk> pname;
            const char* szName;
            unsigned long cchName;
            if (COM1(psym, 0x20, &pname) < 0 || COM2(pname, 0x0c, &szName, &cchName) < 0)
                pmodTk->Fatal(0x4d3);
            if (strcmp(szSym, szName) != 0)
                continue;
            COMRefPtr<IUnk> psym2;
            hr = COM3(psyms, 0x0c, 1, &psym2, &cFetched);
            unsigned char chType;
            if (hr < 0 || psym2 == NULL || COM1(psym2, 0x18, &chType) < 0 || chType != 'k')
                return false;
            *(unsigned int*)pdwFlags = 0;
            *ptkOut = TkFromCoffSym<MOD, ICOFFSymRO>(pmodTk, (ICOFFSymRO*)(IUnk*)psym2);
            if (pdwFlags != NULL && COM1(psym2, 0x14, pdwFlags) < 0)
                pmodTk->Fatal(0x4d3);
            return true;
        }
    }
    pmodTk->Fatal(0x4d3);
}

// @ 0x0042cf60 regs: eax=pst ecx=pext edx=pmod
long __stdcall SzRefFuncToken(ST* pst, EXTERNAL* pext, MOD* pmod, ILinkDataRO** ppld)
{
    unsigned int tk;
    unsigned long dw;
    unsigned long tkmod;
    if (TkFromSzSymbol((const char*)(*(char**)pst + pext->ibName), (MOD*)&tkmod, &tk, &dw))
        return COM4(pmod->psymtab, 0x44, tk, 0, ppld, 0);
    void* psymtab = pmod->psymtab;
    if (pmod->fSymtabRO) {
        COM0(psymtab, 0x14);
        return E_FAIL;
    }
    COM1(psymtab, 0x10, 1);
    return E_FAIL;
}

static void CloseModSymtab(MOD* pmod)                   // MOD::Close's body as inlined here
{
    if (!pmod->fSymtabRO)
        COM1(pmod->psymtab, 0x10, 1);
    else
        COM0(pmod->psymtab, 0x14);
}

// @ 0x0042cfe0 regs: edi=pmod; the external symbol (by name) that carries metadata token tk in module pmod
EXTERNAL* __stdcall PextFromTk(IMAGE* pimage, MOD* pmod, unsigned int tk)
{
    MOD* pmodScope = (pmod->flags >> 6 & 1) ? g_pmodCIL : pmod;
    COMRefPtr<IUnk> psymtab;
    COMRefPtr<IUnk> psyms;
    if (COM1(pmodScope->psymtab, 0x34, &psymtab) >= 0 && COM1(psymtab, 0x1c, &psyms) >= 0) {
        COMRefPtr<IUnk> psym;
        unsigned long cFetched;
        for (;;) {
            HRESULT hr = COM3(psyms, 0x0c, 1, &psym, &cFetched);
            if (hr < 0 || psym == NULL) {
                CloseModSymtab(pmod);
                return NULL;
            }
            if (pmodScope != pmod) {
                MOD* pmodSym;
                if (COM1(psym, 0x24, &pmodSym) < 0)
                    pmod->Fatal(0x4d3);
                if (pmodSym != pmod)
                    continue;
            }
            COMRefPtr<IUnk> pname;
            const char* szName;
            unsigned long cchName;
            if (COM1(psym, 0x20, &pname) < 0 || COM2(pname, 0x0c, &szName, &cchName) < 0)
                pmod->Fatal(0x4d3);
            if (!IsMSILSymbol(szName))
                continue;
            COMRefPtr<IUnk> psym2;
            unsigned char chType;
            hr = COM3(psyms, 0x0c, 1, &psym2, &cFetched);
            if (hr < 0 || psym2 == NULL || COM1(psym2, 0x18, &chType) < 0)
                pmod->Fatal(0x4d3);
            if (chType == 'k' && TkFromCoffSym<MOD, ICOFFSymRO>(pmod, (ICOFFSymRO*)(IUnk*)psym2) == tk) {
                EXTERNAL* pext = ((ST*)pimage->psymtab)->SearchExternSz(szName);
                CloseModSymtab(pmod);
                return pext;
            }
        }
    }
    pmod->Fatal(0x4d3);
}

// @ 0x0042d2d0 regs: edx=tk; the name (and signature) the metadata gives a token
bool __stdcall GetDecoratedNameFromTkInput(IMAGE* pimage, unsigned int tk, wchar_t* szName, unsigned long cchName,
                                           const unsigned char** ppbSig, unsigned long* pcbSig, char* szOut,
                                           unsigned long cchOut)
{
    HRESULT hr = COM8(pMDImport, 0x7c, tk, 0, szName, cchName, 0, ppbSig, pcbSig, 0);     // GetMemberRefProps
    if (hr < 0)
        CorFatal(NULL, 0x4bf, hr, false);
    long lr = GenerateDecoratedName(tk, pMDImport, szOut, cchOut, NULL, 0, NULL, pimage->wMachine);
    return lr >= 0;
}

// @ 0x0042d340 the calling convention a method signature carries as a modreq(CallConvXxx)
CorPinvokeMap __stdcall GetCallingConventionFromCorSig(const unsigned char* pbSig, unsigned long cbSig)
{
    wchar_t szName[2048];
    if (*pbSig & 0x80)
        CorSigUncompressBigData(pbSig);
    else
        pbSig++;
    if (*pbSig & 0x80)
        CorSigUncompressBigData(pbSig);
    else
        pbSig++;
    if (*pbSig == ELEMENT_TYPE_CMOD_REQD) {
        unsigned int tkMod = (unsigned int)pbSig[1];
        if ((signed char)pbSig[1] < 0)
        {
            const unsigned char* pbTk = pbSig + 1;
            tkMod = CorSigUncompressBigData(pbTk);
        }
        unsigned int tk = tkMod >> 2 | g_rgtkCompressedTokenBase[tkMod & 3];
        if ((tk & 0xff000000) == 0x01000000) {                  // mdtTypeRef
            if (COM5(pMDImport, MDI_GETTYPEREFPROPS, tk, 0, szName, 0x800, 0) >= 0) {
                if (wcscmp(szName, L"System.Runtime.CompilerServices.CallConvStdcall") == 0)
                    return (CorPinvokeMap)0x0300;               // pmCallConvStdcall
                if (wcscmp(szName, L"System.Runtime.CompilerServices.CallConvCdecl") == 0)
                    return (CorPinvokeMap)0x0200;               // pmCallConvCdecl
                if (wcscmp(szName, L"System.Runtime.CompilerServices.CallConvThiscall") == 0)
                    return (CorPinvokeMap)0x0400;               // pmCallConvThiscall
            }
        }
    }
    return CPM_None;
}

// @ 0x0042d540 regs: eax=type
const wchar_t* __stdcall SzClrImageType(CLRIMAGE_TYPE type)
{
    if (type == CLR_IJW)
        return L"ijw/native";
    if (type != CLR_PURE) {
        if (type != CLR_SAFE)
            return L"";
        return L"safe";
    }
    return L"pure";
}

// @ 0x0042d570 regs: eax=type
const wchar_t* __stdcall SzClrImageTypeSwitch(CLRIMAGE_TYPE type)
{
    if (type == CLR_IJW)
        return L"IJW";
    if (type != CLR_PURE) {
        if (type != CLR_SAFE)
            return L"";
        return L"SAFE";
    }
    return L"PURE";
}

// @ 0x0042d5a0 regs: ecx=type edx=pimage esi=pmod; the first managed object decides the image type, later ones must agree
void __stdcall CheckModMSILType(IMAGE* pimage, MOD* pmod, CLRIMAGE_TYPE type)
{
    if (!pimage->fMixedMsil) {
        if (Tool == 5 || pimage->fSeen1bd) {
            pimage->clrType = type;
            pimage->fMixedMsil = type != CLR_SAFE;
        }
    } else if (type != CLR_SAFE && type != pimage->clrType) {
        if (pimage->flags200 & 0x10000000)
            pmod->Fatal(0x51d, SzClrImageTypeSwitch(type), SzClrImageType((CLRIMAGE_TYPE)pimage->clrType));
        if (pimage->clrType == CLR_SAFE)
            pmod->Fatal(0x51c, SzClrImageTypeSwitch(type), SzClrImageType((CLRIMAGE_TYPE)pimage->clrType));
        pmod->Fatal(0x521, SzClrImageType(type), SzClrImageType((CLRIMAGE_TYPE)pimage->clrType));
    }
}

// @ 0x0042d650 regs: eax=pcon
void __stdcall CheckModMSIL(IMAGE* pimage, MOD* pmod)
{
    CLRIMAGE_TYPE type = pmod->GetCLRType();
    if (type < CLR_PURE) {
        if (!pmod->FContainCode()) {
            unsigned char b;
            switch (pmod->clrKind) {                            // MOD +0x10: object kind
            case 1:
            case 5:
                b = pmod->bKind28;
                break;
            case 2:
            case 4:
                b = pmod->bKind34 & 1;
                break;
            default:
                return;
            }
            if (b == 0)
                return;
        }
    } else if (pmod->plibKind70 != 0)
        pmod->Fatal(0x50a);
    pimage->fMsilMod = true;
    CheckModMSILType(pimage, pmod, type);
}

// @ 0x0042d700 regs: eax=pext; adds an import from a linker-generated import library member to the implicit table
void __stdcall DefineImplicitDllImport(IMAGE* pimage, EXTERNAL* pext, const char* szFunc, const char* szDll, bool fDefined)
{
    unsigned int idx = 0;
    if (!fDefined) {
        wchar_t* wszDll = WszDupUtf8(szFunc);
        wchar_t* wszName = WszDupUtf8(szDll);
        idx = s_rgImplicitDllImportInfo.c;
        if (!s_rgImplicitDllImportInfo.setSize(idx + 1))
            Fatal(NULL, LNK_OUTOFMEMORY);
        ImplicitDllImportInfo* pinfo = &s_rgImplicitDllImportInfo.rg[s_rgImplicitDllImportInfo.c - 1];
        pinfo->pext = pext;
        pinfo->szDll = wszDll;
        pinfo->szName = wszName;
        pinfo->tkMethod = 0;
    }
    MOD* pmodLinker = pimage->pmodLinker;
    SetDefinedExt(pext, false, (ST*)pimage->psymtab);
    if (pext->flags & 0x40c0)
        pext->flags &= 0xffffbf3f;
    pext->f1a |= 1;
    pext->pcon = NULL;
    pext->idx = idx;
    pext->pconAlt = (CON*)0xffffffff;
    pext->f18 = 0;
    if (fINCR) {
        pext->pextNext = pmodLinker->pextListHead;
        pmodLinker->pextListHead = pext;
    }
}

// @ 0x0042d7d0 regs: ecx=szFile; reads one import-library member and, when it is a short import, defines the import
bool __stdcall FCorImplictDllImport(IMAGE* pimage, EXTERNAL* pext, const wchar_t* szFile, unsigned long ibMember, bool fOrd)
{
    if (pext == pextComEntry)
        return false;
    bool fDefined = false;
    int fd = FileOpen(szFile, 0, 0, 0);
    FileSeek(fd, ibMember, SEEK_SET);
    FileSeek(fd, ibMember, SEEK_SET);
    LinkerInputFileHeaderInfo info;
    ReadFileHeader(fd, szFile, &info, NULL);
    if (info.type == 3 && (info.flags & 3) == 0) {
        char* szName = (char*)PvAllocInl(info.cbName);
        FileRead(fd, szName, info.cbName);
        const char* szDll = szName + strlen(szName) + 1;
        bool fX86 = info.wMachine == IMAGE_FILE_MACHINE_I386 || info.wMachine == 0x1a6;
        char szOrd[7];
        const char* szSym = szName;
        switch (info.flags >> 2 & 7) {
        case 0:                                         // import by ordinal
            sprintf<7>(szOrd, "#%u", info.ordinal);
            szSym = szOrd;
            break;
        case 2:
        case 3:                                         // undecorated names: strip the leading ? @ or _
            if (szName[0] == '?' || szName[0] == '@' || (fX86 && szName[0] == '_'))
                szSym = szName + 1;
            if ((info.flags & 0x1c) == 0xc) {
                char* pchAt = strchr((char*)szSym, '@');
                if (pchAt != NULL)
                    *pchAt = '\0';
            }
            // fall through
        case 1:
            break;
        default:
            HeapFree(Heap::hheap, 0, szName);
            FileClose(fd, false);
            return false;
        }
        DefineImplicitDllImport(pimage, pext, szSym, szDll, fOrd);
        fDefined = true;
        HeapFree(Heap::hheap, 0, szName);
    }
    FileClose(fd, false);
    return fDefined;
}

// @ 0x0042da80 regs: ebx=pext
void __stdcall RecordTransitionIJW(IMAGE* pimage, unsigned int tkNew, EXTERNAL* pext)
{
    if (g_prgMToUMTrans == NULL) {
        Array<TransInfo>* prg = (Array<TransInfo>*)PvAllocInl(sizeof(Array<TransInfo>));
        prg->rg = NULL;
        prg->cAlloc = 0;
        prg->c = 0;
        g_prgMToUMTrans = prg;
    }
    Array<TransInfo>* prg = g_prgMToUMTrans;
    if (!prg->setSize(prg->c + 1))
        Fatal(NULL, LNK_OUTOFMEMORY);
    prg->rg[prg->c - 1].tk = tkNew;
    prg->rg[prg->c - 1].pext = pext;
    if (pimage->fTce2 || pimage->fTce1) {
        if (pext->pcon != NULL)
            PedgeNew_TCE(pext->pcon, pimage->pmodLinker, tkNew, false, 0xffff, 0, 0, NULL);
        CON* pcon = pext->pcon;
        if (pcon == NULL) {
            tkLastTce = tkNew;
            return;
        }
        if (!(pcon->flags >> 11 & 1))
            SaveTkEmitPcon_TCE(tkNew, pcon);
    }
}

// @ 0x0042db60 regs: eax=pext; (sig and cbSig are not used: LTCG dropped them)
void __stdcall GenerateTransitionIJW(IMAGE* pimage, EXTERNAL* pext, unsigned int tkNew, const unsigned char* pbSig,
                                     unsigned long cbSig, CorPinvokeMap cc)
{
    if (!(pext->flags >> 1 & 1)) {
        CON* pcon = pext->pcon;
        MOD* pmod = pcon->pmod;
        if (pmod == g_pmodCIL)
            pmod = PmodOrig(SZ_OF_EXT(pimage, pext));
        if (pmod != NULL && pmod->FImport() && FCorSupportLastError(pimage, s_rgImplicitDllImportInfo.rg[pext->idx].szDll)) {
            if (tkEmptyModuleRef == 0)
                MDHR(COM2(pMDEmit, MDE_DEFINEMODULEREF, L"", &tkEmptyModuleRef));
            MDHR(COM4(pMDEmit, MDE_DEFINEPINVOKEMAP, tkNew, cc | 0x40, L"", tkEmptyModuleRef));
        }
    }
    RecordTransitionIJW(pimage, tkNew, pext);
}

// @ 0x0042dc40 regs: ebx=pextUM; the pure-MSIL flavour: the unmanaged target becomes a P/Invoke of the new method
void __stdcall GenerateTransitionPure(IMAGE* pimage, EXTERNAL* pextMgd, EXTERNAL* pextUM, unsigned int tkNew,
                                      const unsigned char* pbSig, unsigned long cbSig, CorPinvokeMap cc)
{
    ImplicitDllImportInfo* pinfo = NULL;
    const wchar_t* szImport;
    unsigned int tkModRef;
    unsigned long dwMapping;
    if (!(pextUM->f1a & 2)) {
        pinfo = &s_rgImplicitDllImportInfo.rg[pextUM->idx];
        szImport = pinfo->szName;
        const wchar_t* szDll = pinfo->szDll;
        dwMapping = cc;
        if (FCorSupportLastError(pimage, szDll))
            dwMapping |= 0x40;
        MDHR(COM2(pMDEmit, MDE_DEFINEMODULEREF, szDll, &tkModRef));
    } else {
        szImport = NULL;
        dwMapping = cc;
        MDHR(COM7(pMDImport, 0xc0, pextUM->idx, &dwMapping, 0, 0, 0, 0, &tkModRef));            // GetPinvokeMap
    }
    MDHR(COM4(pMDEmit, MDE_DEFINEPINVOKEMAP, tkNew, dwMapping, szImport, tkModRef));
    if (pinfo != NULL) {
        pextUM->f1a |= 2;
        pextUM->idx = tkNew;
        pextUM->tkMethod = tkNew;
        pinfo->tkMethod = tkNew;
        if (pinfo->pext == pextUM)
            pinfo->pext = NULL;
    }
}

// @ 0x0042dd80 a data import (a field transition): define the symbol the import-library member names
void __stdcall GenerateFieldTransition(IMAGE* pimage, const wchar_t* szDll, const unsigned char* pbSig, unsigned long cbSig,
                                       const char* szName, unsigned long)
{
    if (pimage->clrType > CLR_IJW && (pimage->fMsilMod || pimage->fMixedMsil))
        return;
    const char* szUM = SzUMNFromMN(szName, pimage->wMachine);
    char* szFinal;
    if (szUM[0] == '?' || strncmp(szUM, "__imp_", 6) == 0 ||
        (pimage->wMachine != IMAGE_FILE_MACHINE_I386 && pimage->wMachine != 0x1a6)) {
        size_t cch = strlen(szUM) + 1;
        szFinal = (char*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cch);
        if (szFinal == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        strcpy_s(szFinal, cch, szUM);
    } else {
        size_t cch = strlen(szUM) + 2;
        szFinal = (char*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cch);
        if (szFinal == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        szFinal[0] = '_';
        strcat_s(szFinal, cch, szUM);
    }
    if (szUM != szName)
        HeapFree(Heap::hheap, 0, (void*)szUM);
    bool fNew;
    ELEMENT* pelem = PelementLookup_HT(NULL, (HT*)pimage->psymtab, true, szFinal, &fNew);
    EXTERNAL* pext = pelem != NULL ? (EXTERNAL*)pelem->pv : NULL;
    HeapFree(Heap::hheap, 0, szFinal);
    if (pext != NULL && (pext->flags & 1)) {
        unsigned int tkNew;
        MDHR(COM9(pMDEmit, MDE_DEFINEFIELD, 0, szDll, 0x16, pbSig, cbSig, 0, 0, 0, &tkNew));
        MDHR(COM2(pMDEmit, MDE_SETFIELDRVA, tkNew, 0));
        RecordTransitionIJW(pimage, tkNew, pext);
    }
}

// @ 0x0042df60 regs: eax=pimage esi=pext; the P/Invoke has no calling convention modreq
void __stdcall PinvokeNoCallConvError(IMAGE* pimage, EXTERNAL* pext)
{
    wchar_t* szName = SzOutputSymbolName(SZ_OF_EXT(pimage, pext), true);
    ENM_MOD_EXT enm;
    enm.pfnNext = FNextEnmModExt;
    enm.pfnEnd = EndEnmCon;
    enm.pext = pext;
    enm.ich = 0;
    enm.f14 = 0;
    if (FNextEnmModExt(&enm)) {
        do
            enm.pmod->Error(0x7ef, szName);
        while (FNextEnmModExt(&enm));
    } else
        Error(NULL, 0x7ef, szName);
    HeapFree(Heap::hheap, 0, szName);
}


// @ 0x0042e000 a managed method and an unmanaged one disagree about token tk
void __stdcall InconsistentMetadata3(IMAGE* pimage, EXTERNAL* pext, unsigned int tk)
{
    SafeStackAllocator<4096> alloc;
    wchar_t* szName = WszDupUtf8(SZ_OF_EXT(pimage, pext), (Allocator&)alloc);
    MOD* pmodCur = NULL;
    unsigned int tkOut;
    wchar_t szMod[521];
    while (InvMapTk(pimage, tk, 0, &tkOut, &pmodCur)) {
        wchar_t* szModName = NULL;
        if (pmodCur != NULL && !(pmodCur->flags >> 11 & 1))
            szModName = pmodCur->SzComName(szMod, 521);
        pext->pmodTk->Error(0x7f2, szName, pext->tkEmit, tkOut, szModName);
    }
}

// @ 0x0042e160 more than one metadata definition for an unmanaged symbol
void __stdcall MultipleMetadataError(IMAGE* pimage, EXTERNAL* pext)
{
    wchar_t* szName = SzOutputSymbolName(SZ_OF_EXT(pimage, pext), true);
    unsigned int cReported = 0;
    EnumMap<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > enm;
    enm.pmap = &g_mpMPextUMPext;
    enm.i = -1;
    while (enm.next()) {
        EXTERNAL* pextMP = enm.pmap->rgKey[enm.i];
        if (enm.pmap->rgVal[enm.i] != pext)
            continue;
        const char* szSym = SZ_OF_EXT(pimage, pextMP);
        if (!(pextMP->flags & 1)) {
            ENM_MOD_EXT enmMod;
            enmMod.pfnNext = FNextEnmModExt;
            enmMod.pfnEnd = EndEnmCon;
            if (pextMP->flags & 0x1000) {
                enmMod.ich = pextMP->ichain;
                enmMod.f14 = 0;
            }
            enmMod.pext = pextMP;
            while (FNextEnmModExt(&enmMod)) {
                MOD* pmod = enmMod.pmod;
                if (pmod == g_pmodCIL)
                    continue;
                unsigned int tk;
                if (TkFromSzSymbol(szSym, (MOD*)&tk, NULL, NULL)) {
                    if (cReported == 0)
                        Warning(NULL, 0x7f4, szName);
                    pmod->Warning(0x7f5, szName, SzOutputSymbolName(szSym, true), tk);
                    cReported++;
                }
                CloseModSymtab(pmod);
            }
        } else {
            LIB* plib = NULL;
            for (;;) {
                plib = (plib == NULL) ? pimage->plibHead : *(LIB**)((char*)plib + 0x44);
                if (plib == NULL)
                    break;
                for (MOD* pmod = *(MOD**)((char*)plib + 0x40); pmod != NULL; pmod = pmod->pmodNext) {
                    unsigned int tk;
                    if (TkFromSzSymbol(szSym, (MOD*)&tk, NULL, NULL)) {
                        if (cReported == 0)
                            Warning(NULL, 0x7f4, szName);
                        pmod->Warning(0x7f5, szName, SzOutputSymbolName(szSym, true), tk);
                        cReported++;
                    }
                    CloseModSymtab(pmod);
                }
            }
        }
    }
    pext->f1a |= 4;
}

// @ 0x0042e3f0 regs: ecx=pimage; one metadata method definition: pair it with its unmanaged twin and emit the transition
void __stdcall GenerateMethodTransition(IMAGE* pimage, const wchar_t* szName, const unsigned char* pbSig,
                                        unsigned long cbSig, const char* szDeco, unsigned long dwMethodFlags,
                                        unsigned int tkMethod)
{
    bool fNew;
    ELEMENT* pelem = PelementLookup_HT(szDeco, (HT*)pimage->psymtab, false, NULL, &fNew);
    EXTERNAL* pext = pelem != NULL ? (EXTERNAL*)pelem->pv : NULL;
    if (pext == NULL)
        return;
    if (!(pext->flags & 1)) {
        unsigned int idx;
        if (!g_mpMPextUMPext.find(pext, &idx))
            return;
        EXTERNAL* pextMgd = g_mpMPextUMPext.rgVal[idx];
        if (!(pextMgd->flags & 1))
            return;
        CorPinvokeMap cc = GetCallingConventionFromCorSig(pbSig, cbSig);
        if (cc == CPM_None) {
            PinvokeNoCallConvError(pimage, pext);
            g_mpMPextUMPext.remove(pext);
            return;
        }
        if ((pextMgd->f1a & 2) && !(pextMgd->f1a & 4))
            MultipleMetadataError(pimage, pextMgd);
        CQuickBytes qbSig;
        qbSig.pb = NULL;
        qbSig.cb = 0;
        qbSig.cbAlloc = 0x200;
        if ((dwMethodFlags & 0xf) == 5) {                                   // vararg: use the fixed part of the signature
            long hr = _GetFixedSigOfVarArg(pbSig, cbSig, &qbSig, &cbSig);
            if (hr < 0) {
                if (hr != E_OUTOFMEMORY)
                    Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
                Fatal(NULL, LNK_OUTOFMEMORY);
            }
            if (qbSig.pb != NULL)
                pbSig = (const unsigned char*)qbSig.pb;
        }
        unsigned long dwFlags = AdditionalFlagsFromName(szName);
        unsigned int tkNew = ComDefineMethod(pimage, szName, pbSig, cbSig, dwFlags);
        UpdateExternalSymbol((EXTERNAL*)pimage->psymtab, (ST*)pextMgd->pcon, pextMgd->pconAlt,
                             pextMgd->FFunction() ? 0x20 : 0, (int)pimage->pmodLinker, 0, (MOD*)tkNew, 0, tkMethod);
        if (pimage->FPureMSIL())
            GenerateTransitionPure(pimage, (EXTERNAL*)tkNew, pextMgd, tkMethod, pbSig, cbSig, cc);
        else
            GenerateTransitionIJW(pimage, (EXTERNAL*)tkNew, tkMethod, pbSig, cbSig, cc);
    } else if ((dwMethodFlags & 0xf) != 5)
        InconsistentMetadata3(pimage, pext, tkMethod);
}

// @ 0x0042e620 an unmanaged symbol's metadata does not match any managed definition: say which one is wrong
void __stdcall InconsistentMetadataError(IMAGE* pimage, EXTERNAL* pext)
{
    SafeStackAllocator<4096> alloc;
    const char* szSym = SZ_OF_EXT(pimage, pext);
    wchar_t* szName = WszDupUtf8(szSym, (Allocator&)alloc);
    ENM_MOD_EXT enm;
    enm.pfnNext = FNextEnmModExt;
    enm.pfnEnd = EndEnmCon;
    if (pext->flags & 0x1000) {
        enm.ich = pext->ichain;
        enm.f14 = 0;
    }
    enm.pext = pext;
    while (FNextEnmModExt(&enm)) {
        MOD* pmod = enm.pmod;
        if (pmod == g_pmodCIL)
            continue;
        unsigned int tkSym;
        if (!TkFromSzSymbol(szSym, (MOD*)&tkSym, NULL, NULL)) {
            CloseModSymtab(pmod);
            continue;
        }
        unsigned int idx;
        if (!pmod->pmaptoken->mp.find(tkSym, &idx)) {
            CloseModSymtab(pmod);
            continue;
        }
        unsigned int tkEmit = pmod->pmaptoken->mp.rgVal[idx];
        if ((tkEmit & 0xff000000) == 0x0a000000) {                              // mdtMemberRef
            wchar_t szMember[1024];
            unsigned char rgbSig[4096];
            const unsigned char* pbSig;
            unsigned long cbSig;
            char szDeco[4096];
            if (GetDecoratedNameFromTkInput(pimage, tkEmit, szMember, 1024, &pbSig, &cbSig, szDeco, 4096) &&
                strcmp(szDeco, szSym) != 0) {
                wchar_t* szOther = WszDupUtf8(szDeco, (Allocator&)alloc);
                pmod->Error(0x7ee, szName, tkSym, szOther);
                CloseModSymtab(pmod);
                return;
            }
            if (COM8(pMDImport, 0x7c, tkEmit, &tkEmit, 0, 0, 0, 0, 0, 0) < 0) {
                CloseModSymtab(pmod);
                continue;
            }
        }
        MOD* pmodOther = NULL;
        unsigned int tkOther;
        bool fAny = false;
        while (InvMapTk(pimage, tkEmit, 0, &tkOther, &pmodOther)) {
            fAny = true;
            EXTERNAL* pextOther = PextFromTk(pimage, (MOD*)(UINT_PTR)tkOther, 0);
            if (pmodOther == pmod && (MOD*)(UINT_PTR)tkOther == (MOD*)(UINT_PTR)tkSym)
                pmod->Error(0x7f3, szName, tkSym);
            else {
                const wchar_t* szOtherName;
                wchar_t szTmp[521];
                if (pextOther == NULL)
                    szOtherName = L"<unknown symbol>";
                else {
                    const char* szO = SZ_OF_EXT(pimage, pextOther);
                    int cch = (int)strlen(szO) + 1;
                    wchar_t* sz = cch < 0x7ffffffd ? (wchar_t*)alloc.AllocBytes(cch * 2) : NULL;
                    if (MultiByteToWideChar(CP_UTF8, 0, szO, cch, sz, cch) == 0)
                        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
                    szOtherName = sz;
                }
                pmod->Error(0x7f0, szName, tkSym, szOtherName, tkOther, pmodOther->SzComName(szTmp, 521));
            }
        }
        CloseModSymtab(pmod);
        if (fAny)
            return;
    }
    Error(NULL, 0x7ed, szName);
}

// @ 0x0042ea50 walks the metadata's methods and fields and generates the managed/unmanaged transitions
void IMAGE::GenerateTransitions(void)
{
    CTickCount tic(stdout, &ticCounter, L"  Generate Transitions");
    HCORENUM_T henum = 0;
    unsigned int tkMember;
    unsigned long cTokens;
    HRESULT hr = COM4(pMDImport, 0xb8, &henum, &tkMember, 1, &cTokens);               // EnumUnresolvedMethods
    while (hr == 0 && cTokens != 0) {
        if ((tkMember & 0xff000000) == 0x0a000000) {                                  // mdtMemberRef
            wchar_t szMember[1024];
            const unsigned char* pbSig;
            unsigned long cbSig;
            char szDeco[4096];
            hr = COM8(pMDImport, 0x7c, tkMember, 0, szMember, 1024, 0, &pbSig, &cbSig, 0);
            if (hr < 0)
                CorFatal(NULL, 0x4bf, hr, false);
            if (GenerateDecoratedName(tkMember, pMDImport, szDeco, 0x1000, NULL, 0, NULL, wMachine) >= 0) {
                unsigned long callconv;
                CorSigUncompressData(pbSig, &callconv);
                if ((callconv & 0xf) == 6)                                            // IMAGE_CEE_CS_CALLCONV_FIELD
                    GenerateFieldTransition(this, szMember, pbSig, cbSig, szDeco, tkMember);
                else
                    GenerateMethodTransition(this, szMember, pbSig, cbSig, szDeco, callconv, tkMember);
            }
        }
        hr = COM4(pMDImport, 0xb8, &henum, &tkMember, 1, &cTokens);
    }
    COM1(pMDImport, MDI_CLOSEENUM, henum);

    EnumMap<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > enm;
    enm.pmap = &g_mpMPextUMPext;
    enm.i = -1;
    while (enm.next()) {
        if (!(enm.pmap->rgKey[enm.i]->flags & 1) && (enm.pmap->rgVal[enm.i]->flags & 1))
            InconsistentMetadataError(this, enm.pmap->rgKey[enm.i]);
    }

    for (unsigned int i = 0; i < s_rgImplicitDllImportInfo.c; i++) {
        ImplicitDllImportInfo* pinfo = &s_rgImplicitDllImportInfo.rg[i];
        if (pinfo->pext != NULL) {
            pinfo->pext->idx = pinfo->tkMethod;
            pinfo->pext->tkMethod = pinfo->tkMethod;
        }
        HeapFree(Heap::hheap, 0, pinfo->szDll);
        HeapFree(Heap::hheap, 0, pinfo->szName);
    }
    if (s_rgImplicitDllImportInfo.rg != NULL) {
        HeapFree(Heap::hheap, 0, s_rgImplicitDllImportInfo.rg);
        s_rgImplicitDllImportInfo.rg = NULL;
    }
    s_rgImplicitDllImportInfo.cAlloc = 0;
    s_rgImplicitDllImportInfo.c = 0;
}

// @ 0x0042ed80 regs: ecx=tk ebx=pmod: sets the RVA of an emitted method/field token
void __stdcall ComMetaUpdate(MOD* pmod, unsigned int tk, unsigned long rva)
{
    unsigned int idx;
    if (!pmod->pmaptoken->mp.find(tk, &idx))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    unsigned int tkEmit = pmod->pmaptoken->mp.rgVal[idx];
    HRESULT hr;
    if ((tkEmit & 0xff000000) == 0x04000000)                                          // mdtFieldDef
        hr = COM2(pMDEmit, MDE_SETFIELDRVA, tkEmit, rva);
    else
        hr = COM2(pMDEmit, MDE_SETRVA, tkEmit, rva);
    if (hr < 0)
        CorFatal(pmod, 0x4bf, hr, false);
}

// @ 0x0042ee00 regs: edi=pimage: reports every token the metadata still leaves undefined; returns the error count
unsigned long __stdcall ComPrintUndefinedTokens(IMAGE* pimage)
{
    unsigned long cErrors = 0;
    if (pconCLRHeader == NULL)
        return 0;
    HCORENUM_T henum = 0;
    unsigned int tkRef;
    unsigned long cTokens;
    unsigned int tkResScope;
    HRESULT hr = COM4(pMDImport, MDI_ENUMTYPEREFS, &henum, &tkRef, 1, &cTokens);
    while (hr == 0 && cTokens != 0) {
        wchar_t szTypeRef[512];
        hr = COM5(pMDImport, MDI_GETTYPEREFPROPS, tkRef, &tkResScope, szTypeRef, 512, 0);
        if (hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
        if (tkResScope == 0) {                                                        // unresolved type reference
            MOD* pmod = NULL;
            unsigned int tkOut;
            if (InvMapTk(pimage, tkRef, 0, &tkOut, &pmod)) {
                do {
                    if (pimage->FSafeMSIL()) {
                        pmod->Error(0x7f1, tkOut, szTypeRef);
                        cErrors++;
                    } else
                        pmod->Warning(0x1098, tkOut, szTypeRef);
                    if (fCtrlCSignal)
                        BadExitCleanup();
                } while (InvMapTk(pimage, tkRef, 0, &tkOut, &pmod));
            } else if (pimage->FSafeMSIL()) {
                Error(NULL, 0x7f1, tkOut, szTypeRef);
                cErrors++;
            } else
                Warning(NULL, 0x1098, tkOut, szTypeRef);
            if (!pimage->FSafeMSIL()) {
                // not safe MSIL: resolve the reference against System.ValueType so the image still loads
                unsigned int tkValueType = 0;
                if (tkResScope == 0) {
                    if (tkMscorlibRef == 0) {
                        long hr2 = GetAssemblyRefForMSCORLIB(pMDEmit, &tkMscorlibRef);
                        if (hr2 == CLDB_E_RECORD_NOTFOUND)
                            Fatal(NULL, 0x523);
                        if (hr2 < 0)
                            CorFatal(NULL, 0x4bf, hr2, false);
                    }
                    MDHR(COM3(pMDEmit, MDE_DEFINETYPEREFBYNAME, tkMscorlibRef, L"System.ValueType", &tkValueType));
                }
                MDHR(COM5(pMDEmit, 0x1c, szTypeRef, 0x108, tkValueType, 0, &tkRef));                 // DefineTypeDef
            }
        }
        hr = COM4(pMDImport, MDI_ENUMTYPEREFS, &henum, &tkRef, 1, &cTokens);
    }
    COM1(pMDImport, MDI_CLOSEENUM, henum);

    unsigned int tkUnresolved;
    hr = COM4(pMDImport, 0xb8, &henum, &tkUnresolved, 1, &cTokens);                   // EnumUnresolvedMethods
    while (hr == 0) {
        char szDeco[4096];
        wchar_t* szName;
        const char* szSym = NULL;
        if (GenerateDecoratedName(tkUnresolved, pMDImport, szDeco, 0x1000, NULL, 0, NULL, pimage->wMachine) < 0) {
            if ((tkUnresolved & 0xff000000) == 0x06000000) {                          // mdtMethodDef: Class::Method
                wchar_t szMethod[512], szClass[512];
                unsigned int tkClass;
                MDHR(COM8(pMDImport, 0x78, tkUnresolved, &tkClass, szMethod, 512, 0, 0, 0, 0));
                MDHR(COM7(pMDImport, 0x30, tkClass, szClass, 512, 0, 0, 0, 0));
                size_t cch = wcslen(szMethod) + wcslen(szClass) + 3;
                szName = (wchar_t*)PvAllocInl(cch * 2);
                _snwprintf_s(szName, cch, cch - 1, L"%s::%s", szMethod, szClass);
            } else {
                if ((tkUnresolved & 0xff000000) != 0x0a000000)
                    Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
                wchar_t szMember[512];
                MDHR(COM8(pMDImport, 0x7c, tkUnresolved, 0, szMember, 512, 0, 0, 0, 0));
                szName = SzDup(szMember);
            }
        } else {
            szName = SzOutputSymbolName(szDeco, true);
            bool fNew;
            ELEMENT* pelem = PelementLookup_HT(NULL, (HT*)pimage->psymtab, false, szDeco, &fNew);
            szSym = pelem != NULL ? (const char*)pelem->pv : NULL;
        }
        MOD* pmod = NULL;
        unsigned int tkOut;
        EXTERNAL* pextSym = (EXTERNAL*)szSym;
        if (InvMapTk(pimage, tkUnresolved, 0, &tkOut, &pmod)) {
            do {
                cErrors++;
                wchar_t* szRef;
                if (pextSym == NULL || (pextSym->flags & 1) || (szRef = SzRefFunc((ST*)pimage->psymtab, pextSym, pmod)) == NULL)
                    pmod->Error(0x7e4, tkOut, szName);
                else
                    pmod->Error(0x7ec, tkOut, szName, szRef);
                if (fCtrlCSignal)
                    BadExitCleanup();
            } while (InvMapTk(pimage, tkUnresolved, 0, &tkOut, &pmod));
        } else {
            cErrors++;
            Error(NULL, 0x7e4, tkUnresolved, szName);
        }
        HeapFree(Heap::hheap, 0, szName);
        hr = COM4(pMDImport, 0xb8, &henum, &tkUnresolved, 1, &cTokens);
    }
    COM1(pMDImport, MDI_CLOSEENUM, henum);
    return cErrors;
}

// @ 0x0042f3c0 regs: esi=pimage: the CLR import descriptor contributions (mscoree.dll's _CorExeMain/_CorDllMain stub)
void __stdcall MSILCreateStub(IMAGE* pimage)
{
    if (pconMSILImportDescriptor != NULL)
        return;
    if (pimage->clrType == CLR_SAFE && (pimage->fMsilMod || pimage->fMixedMsil))
        pimage->fFixedAfterMsil = false;
    if (pimage->fFixed) {
        pimage->wCharacteristics &= ~1;
        pimage->fFixed = false;
        if (pimage->flags200 & 0x20) {
            const wchar_t* szType = (pimage->clrType == CLR_SAFE && (pimage->fMsilMod || pimage->fMixedMsil)) ? L"safe" : L"pure";
            Warning(NULL, 0x1095, L"/FIXED", szType);
        }
    }
    if (pimage->wSubsystem == 9)
        return;
    MOD* pmodLinker = pimage->pmodLinker;
    pconMSILImportDescriptor = pimage->PconNew((MOD*)pimage, pmodLinker, ".idata$2", 0xc0300040, 0x14);
    pconMSILNullImportDescriptor = pimage->PconNew((MOD*)pimage, pmodLinker, ".idata$3", 0xc0300040, 0x14);
    pconMSILINT = pimage->PconNew((MOD*)pimage, pmodLinker, ".idata$4", 0xc0300040, 8);
    pconMSILIAT = pimage->PconNew((MOD*)pimage, pmodLinker, ".idata$5", 0xc0300040, 8);
    pconMSILHintName = pimage->PconNew((MOD*)pimage, pmodLinker, ".idata$6", 0xc0200040, 0xe);
    pconMSILImportData = pimage->PconNew((MOD*)pimage, pmodLinker, ".idata$6", 0xc0200040, 0xc);
    pconMSILStubEntry = pimage->PconNew((MOD*)pimage, pmodLinker, ".text", 0x60100020, 6);
    pimage->cMsilImport++;
    if (pimage->fTce2 || pimage->fTce1) {
        InitNodePcon(pimage, pconMSILImportDescriptor, "<CLR import descriptor>", true);
        InitNodePcon(pimage, pconMSILNullImportDescriptor, "<CLR null import descriptor>", true);
        InitNodePcon(pimage, pconMSILINT, "<CLR INT>", true);
        InitNodePcon(pimage, pconMSILIAT, "<CLR IAT>", true);
        InitNodePcon(pimage, pconMSILHintName, "<CLR hint name>", true);
        InitNodePcon(pimage, pconMSILImportData, "<CLR import data>", true);
        InitNodePcon(pimage, pconMSILStubEntry, "<CLR stub entry>", true);
    }
}

// @ 0x0042f5e0 writes the import descriptor, hint/name, DLL name and the jmp [IAT] stub entry
void __stdcall MSILWriteStubEntry(IMAGE* pimage)
{
    if (pconMSILImportData == NULL || pimage->wSubsystem == 9)
        return;
    IMAGE_IMPORT_DESCRIPTOR desc;
    desc.OriginalFirstThunk = pconMSILINT->rva;
    desc.TimeDateStamp = 0;
    desc.ForwarderChain = 0;
    desc.Name = pconMSILImportData->rva;
    desc.FirstThunk = pconMSILIAT->rva;
    FileSeek(FileWriteHandle, pconMSILImportDescriptor->ibFile, SEEK_SET);
    FileWrite(FileWriteHandle, &desc, 0x14);

    unsigned long rvaHint = pconMSILHintName->rva;
    FileSeek(FileWriteHandle, pconMSILINT->ibFile, SEEK_SET);
    FileWrite(FileWriteHandle, &rvaHint, 4);
    FileSeek(FileWriteHandle, pconMSILIAT->ibFile, SEEK_SET);
    FileWrite(FileWriteHandle, &rvaHint, 4);

    unsigned short wHint = 0;
    FileSeek(FileWriteHandle, pconMSILHintName->ibFile, SEEK_SET);
    FileWrite(FileWriteHandle, &wHint, 2);
    const char* szEntry = (pimage->wCharacteristics >> 13 & 1) ? "_CorDllMain" : "_CorExeMain";
    FileWrite(FileWriteHandle, szEntry, 12);
    FileSeek(FileWriteHandle, pconMSILImportData->ibFile, SEEK_SET);
    FileWrite(FileWriteHandle, "MSCOREE.DLL", 12);

    unsigned char rgbJmp[6];                                    // jmp dword ptr [IAT]
    rgbJmp[0] = 0xff;
    rgbJmp[1] = 0x25;
    *(unsigned long*)&rgbJmp[2] = pimage->ulImageBase + pconMSILIAT->rva;
    FileSeek(FileWriteHandle, pconMSILStubEntry->ibFile, SEEK_SET);
    FileWrite(FileWriteHandle, rgbJmp, 6);

    unsigned short wFixupMachine;
    switch (pimage->wMachine) {
    case 0x200:
        wFixupMachine = 4;
        break;
    case 0x14c:
        wFixupMachine = 6;
        break;
    case 0x166: case 0x1a6: case 0x266: case 0x366: case 0x466: case 0x8664:
        wFixupMachine = 2;
        break;
    case 0x1c0: case 0x1c2:
        wFixupMachine = 1;
        break;
    default:
        wFixupMachine = 0xffff;
    }
    if (pimage->flags188 >> 1 & 1)
        SaveDebugFixup(wFixupMachine, 0, pconMSILStubEntry->rva + 2, pconMSILIAT->rva);
    unsigned short wSection = pconMSILIAT->pgrp->psec->isec;                  // section of the IAT CON
    unsigned long rvaStub = pconMSILStubEntry->rva;
    if (!pimage->fFixed) {
        unsigned char* pbr = (unsigned char*)pbrCur;
        *(unsigned short*)pbr = 3;                              // IMAGE_REL_BASED_HIGHLOW
        *(unsigned long*)(pbr + 4) = rvaStub + 2;
        *(unsigned short*)(pbr + 2) = wSection;
        *(unsigned long*)(pbr + 8) = 0;
        pbrCur = (BASE_RELOC*)(pbr + 0xc);
    }
}

// frees an allocator's blocks (SafeStackAllocator<4096>'s destructor)
// @ 0x0042fa30 regs: edi=this
template<unsigned int N> SafeStackAllocator<N>::~SafeStackAllocator()
{
    void* pv = pheapList;
    while (pv != NULL) {
        void* pvNext = *(void**)pv;
        HeapFree(Heap::hheap, 0, pv);
        pv = pvNext;
    }
    ibUsed = 0;
    pheapList = NULL;
}

// @ 0x0042fa70
template<unsigned int N> void* SafeStackAllocator<N>::AllocBytes(unsigned int cb)
{
    if (cb > 0xfffffff7)
        return NULL;
    unsigned int cbRound = (cb + 3) & ~3u;
    if (cbRound <= N - ibUsed) {
        void* pv = &rgb[ibUsed];
        ibUsed += cbRound;
        return pv;
    }
    void** pblk = (void**)HeapAlloc(Heap::hheap, 0, cbRound + 4);
    if (pblk == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    *pblk = pheapList;
    pheapList = pblk;
    return pblk + 1;
}

// @ 0x0042fae0 regs: ebx=val edi=key
template<> int Map<CON*, CON*, LHashClass2<void*, 7, 3> >::add(CON* key, CON* val)
{
    unsigned int idx;
    if (find(key, &idx)) {
        rgVal[idx] = val;
        return 1;
    }
    if (idx == 0xffffffff)
        return 0;
    if (idx < (isetDeleted.cdw << 5))
        isetDeleted.rgdw[idx >> 5] &= ~(1 << (idx & 31));
    if (isetUsed.ensureRoomFor(idx))
        isetUsed.rgdw[idx >> 5] |= 1 << (idx & 31);
    rgKey[idx] = key;
    rgVal[idx] = val;
    grow();
    return 1;
}

// @ 0x0042fba0 regs: ecx=this edi=this
template<> int Array<TransInfo>::setSize(unsigned int cNew)
{
    if (cNew > 0x1fffffff)
        return 0;
    if (cAlloc < cNew) {
        unsigned int cGrow = (cAlloc * 3) >> 1;
        unsigned int cAllocNew = cNew > cGrow ? cNew : cGrow;
        if (cAllocNew > 0x1fffffff)
            cAllocNew = 0x1fffffff;
        TransInfo* rgNew = (TransInfo*)PvAllocInl(cAllocNew * sizeof(TransInfo));
        for (unsigned int i = 0; i < cAllocNew; i++)            // vector constructor: TransInfo has no constructor
            ;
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

// @ 0x0042fcc0
template<> int Array<ImplicitDllImportInfo>::setSize(unsigned int cNew)
{
    if (cNew > 0xfffffff)
        return 0;
    ImplicitDllImportInfo* rgNew = rg;
    unsigned int cAllocNew = cAlloc;
    if (cAlloc < cNew) {
        unsigned int cGrow = cAlloc * 3 >> 1;
        cAllocNew = cNew > cGrow ? cNew : cGrow;
        if (cAllocNew > 0xfffffff)
            cAllocNew = 0xfffffff;
        rgNew = (ImplicitDllImportInfo*)PvAllocInl(cAllocNew * sizeof(ImplicitDllImportInfo));
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                rgNew[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cAlloc = cAllocNew;
    rg = rgNew;
    c = cNew;
    return 1;
}

template<size_t N> int __cdecl sprintf(char (&rgch)[N], const char* szFmt, ...)   // @ 0x0042fdb0 (sprintf<7>)
{
    va_list args;
    va_start(args, szFmt);
    return vsprintf_s(rgch, N, szFmt, args);
}


// @ 0x0042fdd0 regs: eax=this
// (tools/ltcgcpp.py's forwarder generator cannot spell an array-reference parameter: the --all-internal run defines
// COR_NO_ARRAYREF_FN to leave this one function out; see cor.md)
#ifndef COR_NO_ARRAYREF_FN
template<unsigned int N> wchar_t* MOD::SzComNameEx(wchar_t (&rgch)[N]) const
{
    if (this != NULL && !(flags >> 11 & 1))
        return SzComName(rgch, N);
    return NULL;
}
template wchar_t* MOD::SzComNameEx<521>(wchar_t (&)[521]) const;
#endif

// @ 0x0042fe00 regs: ecx=this
template<> int Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >::map(EXTERNAL* key, EXTERNAL** pval) const
{
    unsigned int idx;
    if (find(key, &idx)) {
        *pval = rgVal[idx];
        return 1;
    }
    return 0;
}

// @ 0x0042fe40 regs: ecx=this
template<> int Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >::remove(EXTERNAL* key)
{
    unsigned int idx;
    if (find(key, &idx)) {
        if (idx < (isetUsed.cdw << 5))
            isetUsed.rgdw[idx >> 5] &= ~(1 << (idx & 31));
        if (isetDeleted.ensureRoomFor(idx))
            isetDeleted.rgdw[idx >> 5] |= 1 << (idx & 31);
        cEntries--;
    }
    return 1;
}
