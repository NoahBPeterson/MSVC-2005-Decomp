// incr.obj (link.exe 0x457e90-0x45db20): incremental linking: the module file list (ModFileList / FilenameArguments),
// jump-table (thunk) management, PCON/PMOD slot allocation in the old image, weak/lazy extern resolution, the
// incremental build driver IncrBuildImage and its CleanUp, plus a few template instances (Array<T>, CObjFileT<T>).
// Status: incr.md.  Offsets in the records below are confirmed by the disassembly (the `[C va]` of the first use).
#include "link.h"
#include <new>
#include <time.h>

/* local declarations: to merge into the shared headers */

// A field at a byte offset: `AT(0x10, unsigned long, cb)` is `unsigned long cb;` at +0x10. Each record is a
// union of such members plus `_size`, so the offsets and the sizeof come out as in the original.
#define VSLOT(p, i) ((*(void***)(p))[i])
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#pragma warning(disable: 4201)

struct ARGUMENT_LIST; struct NAME_LIST; struct EXTERNAL; struct MOD; struct CON; struct GRP; struct SEC; struct LIB;
struct EXTNODE; struct ST; struct LPEXT; struct SO; struct EXPINFO; struct FPOI; struct SYM_DEF; struct ILINKINFO; struct ENM_CON;
struct UTF8_ARGUMENT_LIST; struct UTF8_NAME_LIST; struct ALTERNATE_NAME; struct LMOD; struct LEXT; struct BASEREL_INFO;
struct BASE_RELOC { unsigned long a, b, c; }; struct IObjectContrib;  struct WEAK_DEFAULT; struct RVACB;
class TIME64; class IncrISet;

struct ARGUMENT_LIST {          // one command-line file argument (0x28 bytes)
    union {
        char _size[0x28];
        AT(0x04, const wchar_t*, szName)        // [C 0x457fe0]
        AT(0x08, const wchar_t*, szOrig)        // [C 0x457fe0] second string (Strdup'd when present)
        AT(0x0c, ARGUMENT_LIST*, pargNext)      // [C 0x457fe0]
        AT(0x18, unsigned long, ftLow)          // [C 0x459020] last-write time
        AT(0x1c, unsigned long, ftHigh)
        AT(0x20, unsigned short, flags)         // [C 0x457f60] 0x100 seen, 0x40 changed, 0x20 new, 0x400 res, 0x1000
    };
};
struct NAME_LIST {              // singly linked list of ARGUMENT_LIST
    ARGUMENT_LIST* pargHead;    // 0x00
    ARGUMENT_LIST* pargTail;    // 0x04
    unsigned long carg;         // 0x08
};
struct UTF8_ARGUMENT_LIST {     // 0x14 bytes
    union {
        char _size[0x14];
        AT0(unsigned long, f00)
        AT(0x04, const wchar_t*, szName)
        AT(0x08, char*, szUtf8)
        AT(0x0c, unsigned short, flags)         // 0x100 seen
        AT(0x10, UTF8_ARGUMENT_LIST*, pargNext)
    };
};
struct UTF8_NAME_LIST {
    UTF8_ARGUMENT_LIST* pargHead;
    UTF8_ARGUMENT_LIST* pargTail;
    unsigned long carg;
};

struct LPEXT {                  // list of EXTERNAL*s kept in chunks (chunk: next, then cMax pointers)
    unsigned short cMax;        // 0x00 pointers per chunk
    unsigned short iCur;        // 0x02 used in the head chunk
    unsigned long cext;         // 0x04 total added
    unsigned long* pchunk;      // 0x08 head chunk: [0]=older chunk, [1..cMax]=EXTERNAL*
};

struct EXTERNAL {               // a symbol (>= 0x30 bytes)
    union {
        char _size[0x30];
        AT0(unsigned long, flags)          // 1 defined, 2 common, 0x20, 0x40/0x80 weak/lazy, 0x100, 0x1000 has mod list
        AT(0x08, unsigned long, ibValue)        // [C 0x459080]
        AT(0x0c, unsigned long, isec)           // -1 with flags&0x20: absolute
        AT(0x10, CON*, pcon)                    // defining contribution
        AT(0x1a, unsigned char, fByte1a)        // bit0
        AT(0x1c, unsigned long, rva)
        AT(0x20, EXTERNAL*, pextNextDef)        // next symbol defined in the same MOD (MOD::pextDefList)
        AT(0x24, EXTERNAL*, pextNext)           // next in the ST's list
        AT(0x28, void*, plistMods)              // MOD list (or single MOD when flags&0x1000 clear)
        AT(0x2c, unsigned long, ibThunk)        // [C 0x459970] offset of its jump-table slot
    };
};
struct ENM_MOD_EXT {            // enumerator over the modules referencing an EXTERNAL (symbol.obj FNextEnmModExt)
    bool (__stdcall* pfnNext)(ENM_MOD_EXT*);    // 0x00
    void (__stdcall* pfnEnd)(ENM_CON*);         // 0x04
    MOD* pmod;                  // 0x08 current
    EXTERNAL* pext;             // 0x0c
    void* pv;                   // 0x10
    int i;                      // 0x14
};
struct ENM_LIB { bool (__stdcall* pfnNext)(ENM_LIB*); void (__stdcall* pfnEnd)(ENM_CON*); LIB* plib; LIB* plibNext; int i; };
struct ENM_MOD { bool (__stdcall* pfnNext)(ENM_MOD*); void (__stdcall* pfnEnd)(ENM_CON*); MOD* pmod; LIB* plib; int i; };

struct CON {                    // a contribution (0x40 bytes)
    union {
        char _size[0x40];
        AT0(unsigned long, rva)
        AT(0x04, unsigned long, flags)          // bit 0xb: discarded; 0x1e0 mask: 0x20 code/0x80 bss
        AT(0x08, unsigned long, cb)
        AT(0x0c, unsigned long, ibFile)
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x18, CON*, pconNext)                // next in the GRP
        AT(0x1c, unsigned long, cbPad)          // free space after this con
        AT(0x3c, CON*, pconChain)
    };
};
struct GRP {
    union {
        char _size[0x44];
        AT0(const char*, szName)
        AT(0x08, SEC*, psec)
        AT(0x10, CON*, pconHead)
        AT(0x24, void*, pv24)
    };
};
struct SEC {
    union {
        char _size[0x30];
        AT0(void*, pimage)
        AT(0x08, SEC*, psecNext)
        AT(0x0c, GRP*, pgrpHead)
        AT(0x14, unsigned long, rva)
    };
};

struct LIB {
    union {
        char _size[0x50];
        AT0(const wchar_t*, szName)
        AT(0x18, unsigned long, csyms)
        AT(0x1c, unsigned long*, rgibMember)
        AT(0x20, unsigned short*, rgisym)
        AT(0x28, char**, rgszSym)
        AT(0x2c, const char*, szLongNames)
        AT(0x30, unsigned long, flags)          // 4 skip, 8, 1; bit 4: object (not a library) [~(f>>4)&1]
        AT(0x40, MOD*, pmodHead)
        AT(0x44, LIB*, plibNext)
        AT(0x48, struct EXTNODE*, plistExtract)  // symbols extracted from this library last build
    };
    bool FExtractedMembersModified(class IMAGE* pimage, ARGUMENT_LIST* parg);
    bool FGetMember(const char* sz, unsigned long* pib);
    MOD* PmodFind(const unsigned short* sz, unsigned long);
};

struct MOD {
    union {
        char _size[0xc4];
        AT0(unsigned long, f00)
        AT(0x08, const wchar_t*, szName)
        AT(0x4c, void*, pidset)
        AT(0x68, int, cconLinker)                 // ISet element (id in g_isetDeletedMods)
        AT(0x70, int, cbCode)
        AT(0x7c, unsigned long, f7c)
        AT(0x84, unsigned long, f84)
        AT(0x88, unsigned long, f88)
        AT(0x8c, unsigned long, f8c)
        AT(0x90, unsigned long, f90)
        AT(0x98, LIB*, plib)
        AT(0x9c, CON*, rgcon)
        AT(0xa0, MOD*, pmodNext)
        AT(0xa4, LPEXT*, plpext)                // symbols this module references
        AT(0xa8, EXTERNAL*, pextDefList)        // symbols it defines
        AT(0xac, unsigned short, flags)         // 1 pass2, 2, 8 walked, 0x200, 0x400, 0x800, 0x1000
        AT(0xb0, unsigned char, fb0)
        AT(0xb8, struct IObjFile2*, pobj)
        AT(0xbc, unsigned long, ccon)
        AT(0xc0, unsigned char, fc0)
    };
    unsigned short* SzComName(unsigned short*, unsigned int) const;
    bool FImport(void) const;
    void __cdecl Fatal(unsigned int, ...) const;
};

struct ST {                     // symbol table
    union {
        char _size[0x30];
        AT0(char*, pchStrings)
        AT(0x0c, HT*, pht)
        AT(0x20, EXTERNAL*, pextFirst)
        AT(0x24, EXTERNAL**, ppextTail)
    };
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long);
    EXTERNAL* SearchExternSz(const char* sz);
    void PrintUndefinedExternals(bool f);
};

struct LSL;
template<class T> class Array;
class IMAGE;
class UniqUTF16StringTable {
    const unsigned short* szFind(const unsigned short*, LSL**&, Array<LSL**>&);
    friend bool __stdcall FVerifyDirectivesPMOD(IMAGE*, MOD*, NAME_LIST*);
};
struct STRTAB { char _x[0x18]; UniqUTF16StringTable tbl; };
struct ILINKINFO {              // per-machine jump-table layout (x86 at 0x4019c4, IA64 at 0x401a68)
    union {
        char _size[0x14];
        AT0(const void*, pvThunk)          // template of one thunk
        AT(0x04, unsigned int, cbThunk)
        AT(0x08, int, ibFirst)
        AT(0x0c, int, ibBase)
        AT(0x10, unsigned char, bFill)
    };
};
extern const ILINKINFO ilinkinfoX86;            // 0x4019c4
extern const ILINKINFO ilinkinfoIA64;           // 0x401a68

struct EXTNODE { EXTERNAL* pext; EXTNODE* pnext; };
struct LinkerInputFileHeaderInfo { int type; int f4; unsigned long tsObj; unsigned long tsImp; char _x[0x30]; };
struct SO { unsigned long rva; unsigned short isec; unsigned short pad; };      // section-map entry (8 bytes)

struct EXPINFO {                // [C 0x45c850] what the previous link exported (0x30 bytes)
    union {
        char _size[0x30];
        AT0(const wchar_t*, szDef)         // .def file name
        AT(0x08, unsigned long, ftDefLow)
        AT(0x0c, unsigned long, ftDefHigh)
        AT(0x10, const wchar_t*, szImplib)
        AT(0x18, unsigned long, ftLibLow)
        AT(0x1c, unsigned long, ftLibHigh)
        AT(0x20, MOD*, pmodExp)                 // the .exp object, when there is one
        AT(0x24, NAME_LIST*, plistSwitches)
        AT(0x2c, unsigned long, cSwitches)
    };
};
struct FPOI { unsigned long a; unsigned long cb; void* pv; };

struct IDLStuff { char _x[0x60]; };
class ISet { public: int ensureRoomFor(unsigned int); };
class DiscardRVA { public: void append(unsigned long, unsigned long); char _x[0x10]; };
template<class T> class Array { public: int setSize(unsigned int); int append(const T&); T* rg; unsigned int c; unsigned int cMax;
    Array() : rg(0), c(0), cMax(0) {}
    Array(unsigned int c);  // @ 0x45d820 (Array<unsigned short*>)
};
template<class T> class IncrHeapArray { public: int setSize(unsigned int); };
template<class K, class V, class H> class Map { public: int find(K, unsigned int*) const; V& val(unsigned int i) const; unsigned long c; };
template<class K, class V, class H> class EnumMap { public: EnumMap(Map<K, V, H>&); virtual int next(void); K key() const; V& val() const; };
template<class A, int B, int C> class LHashClass2 {};
struct WEAK_DEFAULT { EXTERNAL* pextDefault; EXTERNAL* pextAlias; };
struct RVACB { char _x[8]; };
class TrampSyms { public: enum TRAMP_e { }; void Init(TRAMP_e, unsigned int, unsigned int); void CreateSym(unsigned long, unsigned long, unsigned long, unsigned long, int, int); void CompressSyms(void); };
class TOCMgr { public: void Remove(MOD*); };
class TIME64 { public: unsigned long lo, hi; };
class CTickCount {
public:
    unsigned long dwStart;      // 0x00
    unsigned long dwLast;       // 0x04 [C 0x457e90]
    FILE* pfile;                // 0x08
    unsigned long dw0c;
    int cLaps;                  // 0x10
    bool fEnabled;              // 0x14
    bool LapTime(const unsigned short* szTag, const unsigned short* szUnused);
    ~CTickCount();
};
extern TrampSyms g_tramp;                                // the PDB trampoline symbol collector
class PdataMgr { public: bool FInitIncr(void); };

class JmpTblMgr {               // incremental jump tables (thunk tables): up to 0x100 CONs of cbThunk-byte slots
public:
    unsigned long cthunkMax;                    // 0x000 [C 0x459490] slots per table
    CON* rgpcon[0x100];                         // 0x004
    unsigned long cpcon;                        // 0x404
    unsigned long* rgrvaThunk;                  // 0x408 (IA64: rva of each thunk)
    unsigned long crvaThunk;                    // 0x40c
    CON* PconCreateJmpTbl(class IMAGE* pimage, GRP* pgrp, unsigned long cthunk);
    CON* PconNearestJmpTbl(unsigned long rva);
    static unsigned char PbFill(void) { return _pilinkinfo->bFill; }
    void BuildThunkMap(const void* pvTbl, unsigned long** prgrva, unsigned long c, class IMAGE* pimage);
    void WriteJumpTable(class IMAGE* pimage, unsigned long** prgrva, unsigned long* pc, SO** prgso, unsigned short* pcso);
    void UpdateJumpTable(class IMAGE* pimage, unsigned long** prgrva, unsigned long* pc, SO** prgso, unsigned short* pcso);
    static void SetMachine(unsigned short wMachine) { _pilinkinfo = wMachine == 0x14c ? &ilinkinfoX86 : wMachine == 0x200 ? &ilinkinfoIA64 : wMachine == 0x8664 ? &ilinkinfoX86 : (const ILINKINFO*)0; }
private:
    static const ILINKINFO* _pilinkinfo;
    LTCG_ROOTS;
};

class IMAGE {
public:
    union {
        char _size[0x410];
        AT(0x040, unsigned short, wMachine)
        AT(0x042, unsigned short, csec)
        AT(0x044, unsigned long, tsImage)
        AT(0x09a, unsigned short, wDllChars)
        AT(0x151, unsigned char, fThunkLibsAlways)
        AT(0x152, bool, fNoRelocs)
        AT(0x154, bool, fResOnly)
        AT(0x158, bool, fMap)
        AT(0x167, bool, fHaveCmdLine)
        AT(0x184, void*, pvIA64Map)
        AT(0x18c, unsigned char, fb18c)
        AT(0x1ac, void*, ppdb)
        AT(0x208, void*, plistPext)
        AT(0x23c, LIB*, plibHead)
        AT(0x24c, LIB*, plibCmdLine)
        AT(0x250, ST*, pst)
        AT(0x254, struct STRTAB*, pstrtab)
        AT(0x258, void*, pbHeader)
        AT(0x25c, unsigned long, cbHeader)
        AT(0x260, unsigned long, tsStamp)
        AT(0x264, unsigned long, ibDebugDir)
        AT(0x28c, unsigned long, cbJmpTbls)
        AT(0x29c, unsigned long, cBaseRelocs)
        AT(0x2b0, unsigned long, rvaGpHdr)
        AT(0x2c0, unsigned long, rvaEntry)
        AT(0x2c4, unsigned long, cbHdrExtra)
        AT(0x310, int, fReloc310)
        AT(0x334, unsigned long, tsDebug)
        AT(0x34c, JmpTblMgr*, pjmptbl)
        AT(0x350, JmpTblMgr*, pjmptblB)
        AT(0x354, JmpTblMgr*, pjmptblC)
        AT(0x35c, BASEREL_INFO*, pbrinfo)
        AT(0x368, unsigned long, cBaseRelocsB)
        AT(0x36c, unsigned long, iModGen)
        AT(0x370, void*, plistMovedA)
        AT(0x374, void*, plistMovedB)
        AT(0x378, void*, plistMovedC)
        AT(0x37c, MOD*, pmodLinker)
        AT(0x380, MOD*, pmodA)
        AT(0x384, const wchar_t*, szCmdLine)
        AT(0x390, CON*, pconJmpTbl)
        AT(0x3b8, MOD*, pmodB)
        AT(0x3c1, bool, fb3c1)
        AT(0x3c3, bool, fb3c3)
        AT(0x404, unsigned long, cJmpTbl)
    };
    unsigned long CThunks(void);
    void IncrPass1(void);
    void IncrInit(void);
    bool FThunkLibs(void) const;
    GRP* PgrpNew(const char*, SEC*, SEC*);
    LIB* PlibNew(const unsigned short*, unsigned long);
    SEC* PsecFindFlags(unsigned long, unsigned long);
    SEC* PsecFindNoFlags(const char*);
    SEC* PsecFindNoMerge(MOD*, const char*, unsigned long, bool*);
    SEC* PsecNew(MOD*, const char*, unsigned long);
    void Pass1Arg(ARGUMENT_LIST*, LIB*, bool);
    void ResolveExternalsInLibs(bool, bool);
    void Pass2(CON*, LEXT*);
    void EmitRelocations(void);
    void CalcShortSection(void);
private:
    CON* PconCreateJumpTable(void);
    LTCG_ROOTS;
};

// COM-style object files (objfile.obj / incr.obj instances)
struct _GUID_;
class IObjFile2 { public: virtual unsigned long __stdcall AddRef(void) = 0; virtual unsigned long __stdcall Release(void) = 0;
                  virtual long __stdcall QueryInterface(const _GUID&, void**) = 0; };
class ICOFFObj { public: virtual unsigned long __stdcall AddRef(void) = 0; virtual unsigned long __stdcall Release(void) = 0;
                 virtual long __stdcall QueryInterface(const _GUID&, void**) = 0; };
class CCoffContrib { public: virtual ~CCoffContrib() {} };
class CObjFileBase : public IObjFile2, public ICOFFObj {
public:
    unsigned long cRef;                                 // 0x08
    unsigned long _pad0c[5];                            // 0x0c
    unsigned long f20; unsigned long f24; unsigned char f28; unsigned char _pad29; bool fEx;     // 0x20.. 0x2a: IMAGE_FILE_EX
    unsigned char _pad2b[5]; unsigned long f30; unsigned long _pad34[3]; unsigned long f40; unsigned long f44;
    CCoffContrib* pcontrib;                             // 0x48
    unsigned char f4c;
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall QueryInterface(const _GUID&, void**);
    virtual void IncrInit(unsigned long) = 0;
    static void operator delete(void* pv) { if (!fINCR) HeapFree(Heap::hheap, 0, pv); }
};
class IMAGE_FILE; class IMAGE_FILE_EX;
template<class T> class CObjFileT : public CObjFileBase {
public:
    virtual ~CObjFileT() {}
    virtual void IncrInit(unsigned long);
};
class CImportObject : public CObjFileT<IMAGE_FILE> {
public:
    unsigned char _pad4d[0x5fc - 0x4d]; unsigned long f5fc; unsigned char _pad600[6]; bool f606;
    virtual void IncrInit(unsigned long);
};

// globals (data publics: ltcgcpp.py globals link.exe incr.obj)
extern const unsigned short* szPhase;                   // 0x4a530c
extern bool g_fSEHEmpty;                                // 0x4a58ce
extern bool fNoBaseRelocs;                              // 0x4a5a0c
extern unsigned long rvaGp;                             // 0x4a5a14
extern const unsigned short* ImplibFilename;            // 0x4a5a28
extern void (__thiscall IMAGE::*WriteHeader)(int);      // 0x4a5a34
extern bool fMultipleDefinitions;                       // 0x4a5a6f
extern EXTERNAL* pextGp;                                // 0x4a5a70
extern BASE_RELOC* pbrEnd;                              // 0x4a5a74
extern unsigned short* szCombinedFilenames;             // 0x4a5a78
extern BASE_RELOC* pbrCur;                              // 0x4a5e8c
extern BASE_RELOC* rgbr;                                // 0x4a5e90
extern EXTERNAL* pextEntry;                             // 0x4a5ea0
extern GRP* pgrpFpoData; extern GRP* pgrpExport; extern GRP* pgrpCvTypes; extern GRP* pgrpCvSymbols; extern GRP* pgrpCvPTypes;
extern SEC* psecDelayLoadDescriptor; extern SEC* psecImportDescriptor; extern SEC* psecXdata; extern SEC* psecGpData;
extern SEC* psecException; extern SEC* psecDebug; extern SEC* psecBaseReloc;
extern void* g_pdbDbi;                                   // 0x4a62a0 the PDB's DBI interface
extern unsigned short* szPdbFilename;                    // 0x4a61fc
extern unsigned long UndefinedSymbols;                  // 0x4a5f04
extern unsigned char OAStub;                            // 0x4a614d
extern NAME_LIST FilenameArguments;                     // 0x4a61a4
extern NAME_LIST ExportSwitches;                        // 0x4a61cc
extern NAME_LIST ModFileList;                           // 0x4a61e8
extern bool fOpenedOutFilename;                         // 0x4a620e
extern const unsigned short* DefFilename;               // 0x4a6220
extern const unsigned short* OutFilename;               // 0x4a6228
extern unsigned long MemberSize;                        // 0x4a6230
extern unsigned long MemberSeekBase;                    // 0x4a6234
extern int FileWriteHandle;                             // 0x4a6238
extern unsigned short* g_szIncrCmdLine;                 // 0x4b28a0
extern Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > g_mpPextWeak;     // 0x4b2c40
extern Array<ARGUMENT_LIST*> g_rgResFiles;              // 0x4b2c74
extern IDLStuff g_IDLStuff;                             // 0x4b2c80
extern DiscardRVA g_discardRva;                         // 0x4b2d5c
extern ISet g_isetDeletedMods;                          // 0x4b2d84
extern CTickCount ticCounter;                           // 0x4b2db4

// file-local data of incr.obj (no public name; address in the comment)
static struct PL { MOD* pmod; PL* pnext; }* s_plLibSearch;      // 0x4b2868 modules found by library search
static struct PW { MOD* pmod; PW* pnext; }* s_plWalk;           // 0x4b2864 modules still to walk (MarkAllRefPMODs)
static GRP* s_pgrpIdata4; static GRP* s_pgrpIdata6; static GRP* s_pgrpIdata5;             // 0x4b2888/80/84
static GRP* s_pgrpDidata4; static GRP* s_pgrpDidata5; static GRP* s_pgrpDidata6;          // 0x4b287c/78/74
static GRP* s_pgrpDidata7; static GRP* s_pgrpDidata8;                                     // 0x4b2870/6c
static int s_cbDiscarded;                                       // 0x4b288c bytes of modules moved to pass 2
static struct MV { EXTERNAL* pext; MV* pnext; }* s_plMoved;     // 0x4b2890 moved data referenced by .mod files
static LIB* s_plibIncr;                                         // 0x4b2894 the library of the previous build's objects
static LPEXT s_lpextWeak;                                       // 0x4a50b0 weak/lazy externs found in the new objects
static LPEXT s_lpextMultDef;                                    // 0x4a50c0 externs defined twice
static bool s_fPdbIncr;                                         // 0x4b2d68
static bool s_fResObjs;                                         // 0x4b2cdb
static bool s_fResMerged;                                       // 0x4b2cda

// prototypes of this module's functions (the PDB's signatures)
void __stdcall AddPmodFromLibSearch(MOD *);
bool __stdcall FArgOnList(NAME_LIST *, ARGUMENT_LIST *);
void __stdcall AddArgToListOnHeap(NAME_LIST *, ARGUMENT_LIST *);
bool __stdcall FUtf8ArgOnList(UTF8_NAME_LIST *, UTF8_ARGUMENT_LIST *);
void __stdcall AddUtf8ArgToListOnHeap(UTF8_NAME_LIST *, UTF8_ARGUMENT_LIST *);
void __stdcall AddExtToList(LPEXT *, bool, EXTERNAL *);
void __stdcall DelExtFromList(LPEXT *, EXTERNAL *);
void __stdcall AddExtToModRefList(MOD *, EXTERNAL *);
void __stdcall RemoveAllRefsToPext(EXTERNAL *);
bool __stdcall RemoveExtFromDefList(MOD *, EXTERNAL *);
void __stdcall RemovePrevDefn(EXTERNAL *);
void __stdcall ProcessUndefinedExternals(IMAGE *);
bool __stdcall IsExpObj(const unsigned short*);
ARGUMENT_LIST * __stdcall PargFindSz(const unsigned short*, NAME_LIST *);
ARGUMENT_LIST * __stdcall AddToModList(ARGUMENT_LIST *, unsigned short);
bool __stdcall ProcessFileArg(ARGUMENT_LIST *, unsigned short, TIME64 &, unsigned long, unsigned long, const unsigned short*, bool, bool, bool *, bool *, IMAGE *, LIB *);
void __stdcall InitModFileList(IMAGE *, bool *, bool *, bool *, bool *, NAME_LIST *, bool);
void __stdcall DoPass2PMOD(MOD *, bool);
void __stdcall ForceDoPass2PMOD(MOD *, bool);
void __stdcall DetermineTimeStamps(void);
void __stdcall AssignWeakDefinition(EXTERNAL *, EXTERNAL *, ST *);
void __stdcall ResolveExistingWeakAndLazyExterns(IMAGE *);
void __stdcall ResolveWeakExterns(IMAGE *);
void __stdcall CompressSecMap(SO *, unsigned short, unsigned short);
MOD * __stdcall PmodFindPrevPMOD(MOD *);
CON * __stdcall PconFindOldPMOD(MOD *, CON *);
void __stdcall ZeroPCONSpace(CON *, unsigned char);
void __stdcall FreePCONSpace(CON *, CON *, IMAGE *);
void __stdcall OverflowInPCON(CON *, CON *, IMAGE *);
void __stdcall GrowPCON(CON *, CON *);
void __stdcall FindSlotForPCON(IMAGE *, CON *);
void __stdcall FreePMOD(IMAGE *, MOD *);
void __stdcall AllocSpaceForImportPCON(IMAGE *, CON *, bool);
void __stdcall CalcPtrsPMOD(MOD *, MOD *, IMAGE *);
void __stdcall IncrCalcPtrs(IMAGE *);
void __stdcall CollectWeakAndLazyExterns(MOD *, IMAGE *);
void __stdcall RemoveReferencesPMOD(MOD *);
void __stdcall MarkSymbolsUndefinedPMOD(IMAGE *, MOD *);
void __stdcall MarkSymbols(IMAGE *);
ERRINC __stdcall ChckExtSym(const char*, unsigned long, unsigned short, EXTERNAL *, bool);
void __stdcall IncrAllocCommonPMOD(MOD *, IMAGE *);
void __stdcall IncrAllocateCommon(IMAGE *);
void __stdcall CollectIDL(IMAGE *);
bool __stdcall FRefByModFilesOnly(EXTERNAL *, ST *, unsigned long *);
void __stdcall CheckIfMovedDataRefByModFiles(ST *, unsigned long *);
void __stdcall ReleaseMovedDataRefList(void);
void __stdcall UpdateDebugDir(IMAGE *);
void __stdcall UpdateImgHdrsAndComment(IMAGE *, bool);
int __stdcall IncrBuildImage(IMAGE **, unsigned long *);
int __stdcall CleanUp(IMAGE **, unsigned long *);
void __stdcall SaveExportInfo(const unsigned short*, EXPINFO *);
bool __stdcall FExportsChanged(EXPINFO *, bool);
bool __stdcall FExpFileChanged(EXPINFO *);
void __stdcall WriteFpoRecordsToPdb(FPOI *);
bool __stdcall FVerifyDirectivesPMOD(IMAGE *, MOD *, NAME_LIST *);
void __stdcall MarkExtern_FuncFixup(const char*, IMAGE *, CON *);
void __stdcall WalkRefPext(EXTERNAL *, IMAGE *);
void __stdcall WalkRefListPMOD(MOD *, IMAGE *);
void __stdcall MarkAllRefPMODs(IMAGE *);
bool __stdcall AnyUnrefLibMods(IMAGE *);
void __stdcall RecordSymDef(SYM_DEF **, EXTERNAL *, MOD *);
MOD * __stdcall FindPmodDefiningSym(SYM_DEF *, EXTERNAL *);
void __stdcall MultDefFound(IMAGE *, LIB *, LPEXT *);
void __stdcall CheckForMultDefns(IMAGE *, LPEXT *);
bool __stdcall NoRefsByCmdLineObjs(EXTERNAL *);
void __stdcall AddExtToMultDefList(EXTERNAL *);
template<class T> T* __stdcall PvAlloc(unsigned int c);

template<> int Array<ARGUMENT_LIST*>::setSize(unsigned int);
template<> int Array<ARGUMENT_LIST*>::append(ARGUMENT_LIST* const&);
template<> int Array<unsigned long>::append(const unsigned long&);

// other modules' functions called here (declared with the definer's signature; custom registers appear in sigs)
__declspec(noreturn) void __cdecl Fatal(const unsigned short* szFile, unsigned int msg, ...);
void __cdecl Warning(const unsigned short* szFile, unsigned int msg, ...);
void __cdecl PostNote(const unsigned short* szFile, unsigned int msg, ...);
bool __stdcall FNextEnmModExt(ENM_MOD_EXT*);
void __stdcall EndEnmCon(ENM_CON*);
bool __stdcall FNextEnmLib(ENM_LIB*);
bool __stdcall FNextEnmMod(ENM_MOD*);
void __stdcall SetDefinedExt(EXTERNAL*, bool, ST*);
ALTERNATE_NAME* __stdcall FindAlternateName(IMAGE*, const char*);
int __stdcall FileOpen(const unsigned short*, int, int, unsigned long);
int __stdcall FileClose(int, bool);
long __stdcall FileLength(int);
unsigned int __stdcall FileWrite(int, const void*, unsigned int);
void __stdcall ProcessLib(int, LIB*);
void __stdcall ReadFileHeader(int, const unsigned short*, LinkerInputFileHeaderInfo*, _IMAGE_FILE_HEADER*);
struct _IMAGE_ARCHIVE_MEMBER_HEADER* __stdcall ReadArchiveMemberHeader(int);
unsigned short* __stdcall ExpandMemberName(const char*, unsigned char*);
LIB* __stdcall PlibFind(const unsigned short*, LIB*, bool);
unsigned short* __stdcall SzSearchLibEnv(const unsigned short*, const unsigned short*, bool*);
GRP* __stdcall PgrpFind(SEC*, const char*);
void __stdcall FreeModList(LMOD**);
void __stdcall DeleteBaseRelocs(BASEREL_INFO*, unsigned long, unsigned long);
unsigned long __stdcall RvaAlign(unsigned long, unsigned long);
void __stdcall FillPCREL60(unsigned __int64, unsigned char*);
void __stdcall AllocStaticThunkSpace(IMAGE*, CON*);
void __stdcall AllocateCommonPEXT(IMAGE*, EXTERNAL*);
void __stdcall AddWeakExtToList(ST*, MOD*, EXTERNAL*, EXTERNAL*);
void __stdcall SaveIDLSymSection(IObjectContrib*, unsigned long);
bool __stdcall MergeIDL(Array<void*>&, Array<int>&, bool, const unsigned short*);
void __stdcall InvokeMIDL(bool, unsigned short);
void __stdcall ProcessResFiles(IMAGE*, LIB*, bool);
void __stdcall SetDefaultDynamicBase(IMAGE*); void __stdcall SetDefaultNXCompat(IMAGE*); void __stdcall SetDefaultTSAware(IMAGE*);
void __stdcall WriteManifest(IMAGE*);
void __stdcall InitSEHImage(IMAGE*); void __stdcall UpdateSXdata(IMAGE*); void __stdcall UpdateSEHSymbols(IMAGE*);
void __stdcall CalculateGpRange(IMAGE*);
bool __stdcall FPOInit(unsigned long); bool __stdcall FPOUpdate(FPOI*);
void __stdcall DBG_OpenPDB(IMAGE*, const unsigned short*); void __stdcall DBG_StripPDB(const unsigned short*, const unsigned short*);
void __stdcall DBG_CommitPDB(void); void __stdcall DBG_ClearFpo(void);
void __stdcall DBG_AppendSectionHdr(unsigned long, const _IMAGE_SECTION_HEADER*);
void __stdcall Ia64EmitThunks(IMAGE*); void __stdcall EmitMap(IMAGE*, const unsigned short*);
void __stdcall SaveImage(IMAGE*, unsigned long*); void __stdcall OnExitCleanup(void);
void __stdcall FreeArgumentList(NAME_LIST*);
unsigned short* __stdcall SzOutputSymbolName(const char*, bool);
unsigned short* __stdcall SzModifyFilename(const unsigned short*, const unsigned short*);
int __cdecl cmpPcontribPcontrib(const void*, const void*);
int __cdecl Compare(const void*, const void*);
FI* __stdcall PfiClosedCached(const unsigned short*); FI* __stdcall PfiAlloc(void);
int __stdcall MappedOpen(FI*, long, bool, unsigned long*, unsigned long);
void __stdcall BufferedIOInit(void);
int __stdcall BufferedOpen(FI*, int, int, bool);
unsigned long __stdcall BufferedRead(FI*, void*, unsigned long); unsigned long __stdcall BufferedWrite(FI*, const void*, unsigned long);
unsigned long __stdcall MappedRead(FI*, void*, unsigned long); unsigned long __stdcall MappedWrite(FI*, const void*, unsigned long);

unsigned int __stdcall FileRead(int, void*, unsigned int);
long __stdcall FileSeek(int, long, int);

// cursors over the chunked pointer lists (LPEXT) and the symbol-table hash enumeration, as the compiler inlined them
struct LPEXT_ENUM {
    unsigned short cMax, iCur; unsigned long cext; unsigned long* pchunk;
    unsigned short i;
    LPEXT_ENUM(const LPEXT* p) { cMax = p->cMax; iCur = p->iCur; cext = p->cext; pchunk = p->pchunk; i = 0; }
    EXTERNAL* Next() {      // the head chunk is the partial one; older chunks are full
        EXTERNAL* p = (EXTERNAL*)pchunk[i + 1];
        i++;
        if (i == iCur) { pchunk = (unsigned long*)pchunk[0]; iCur = cMax; i = 0; }
        return p;
    }
};
static __forceinline void InitEnmModExt(ENM_MOD_EXT* e, EXTERNAL* pext)
{
    e->pfnNext = FNextEnmModExt;
    e->pfnEnd = EndEnmCon;
    e->pext = pext;
    if (pext->flags & 0x1000) { e->pv = pext->plistMods; e->i = 0; }
}
// HT::penum push/pop around an enumeration (the heap block is 0x10 bytes: HTENUM + the saved previous enum)
static __forceinline void PushHtEnum(HT* pht)
{
    HTENUM* penumOld = pht->penum;
    unsigned long* pen = (unsigned long*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, 0x10);
    if (!pen) Fatal(NULL, LNK_OUTOFMEMORY);
    pht->penum = (HTENUM*)pen;
    pen[3] = (unsigned long)penumOld;
    pen[0] = 0; pen[1] = 0; pen[2] = 0;
}
static __forceinline void PopHtEnum(HT* pht)
{
    HTENUM* pen = pht->penum;
    pht->penum = (HTENUM*)((unsigned long*)pen)[3];
    HeapFree(Heap::hheap, 0, pen);
}
// Seek the output file to ib and write cb bytes (FileSeek + FileWrite on FileWriteHandle, inlined from am.obj)
static __forceinline void WriteAt(long ib, const void* pv, unsigned long cb)
{
    FileSeek(FileWriteHandle, ib, 0);
    FileWrite(FileWriteHandle, pv, cb);
}
static __forceinline bool FObjLib(const LIB* plib) { return ((plib->flags >> 4) & 1) == 0; }   // a real library (not an object list)
#define ERR(n) ((ERRINC)(n))
// the bare `lstrcmpiW(...) == 0` over a NAME_LIST
static ARGUMENT_LIST* PargInList(NAME_LIST* pl, const wchar_t* sz)
{
    ARGUMENT_LIST* parg = pl->pargHead;
    for (unsigned long i = 0; i < pl->carg; i++, parg = parg->pargNext)
        if (lstrcmpiW(sz, parg->szName) == 0)
            return parg;
    return NULL;
}

// @ 0x00457e90 regs: esi=this, szTag and szUnused on the stack
bool CTickCount::LapTime(const unsigned short* szTag, const unsigned short* szUnused)
{
    unsigned long dwPrev = dwLast;
    dwLast = GetTickCount();
    unsigned long dwDelta = dwLast - dwPrev;
    if (fEnabled) {
        if (szTag)
            fwprintf(pfile, L"%s: ", szTag);
        cLaps++;
        fwprintf(pfile, L"Interval #%d, time = ", cLaps);
        fwprintf(pfile, L"%d.%03ds\n", dwDelta / 1000, dwDelta % 1000);
        fflush(pfile);
    }
    return fEnabled;
}

// @ 0x00457f10 regs: esi=pmod
void __stdcall AddPmodFromLibSearch(MOD* pmod)
{
    for (PL* p = s_plLibSearch; p; p = p->pnext)
        if (p->pmod == pmod)
            return;
    PL* pnew = (PL*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(PL));
    if (!pnew)
        Fatal(NULL, LNK_OUTOFMEMORY);
    pnew->pmod = pmod;
    pnew->pnext = s_plLibSearch;
    s_plLibSearch = pnew;
}

// @ 0x00457f60 regs: eax=plist (parg on the stack)
bool __stdcall FArgOnList(NAME_LIST* plist, ARGUMENT_LIST* parg)
{
    ARGUMENT_LIST* p = plist->pargHead;
    for (unsigned long i = 0; i < plist->carg; i++) {
        if (!(p->flags & 0x100) && wcscmp(p->szName, parg->szName) == 0) {
            p->flags |= 0x100;
            return true;
        }
        p = p->pargNext;
    }
    return false;
}

// @ 0x00457fe0
void __stdcall AddArgToListOnHeap(NAME_LIST* plist, ARGUMENT_LIST* parg)
{
    ARGUMENT_LIST* pnew = (ARGUMENT_LIST*)Malloc(sizeof(ARGUMENT_LIST));
    const wchar_t* sz = parg->szName;
    if (!fINCR) {
        pnew->szName = SzDup(sz);
    } else {
        size_t cb = (wcslen(sz) + 1) * 2;
        pnew->szName = (wchar_t*)Malloc(cb);
        memcpy((void*)pnew->szName, sz, cb);
    }
    if (parg->szOrig)
        pnew->szOrig = Strdup(parg->szOrig);
    else
        pnew->szOrig = NULL;
    pnew->pargNext = NULL;
    if (plist->pargHead == NULL) {
        plist->carg++;
        plist->pargHead = pnew;
        plist->pargTail = pnew;
        return;
    }
    plist->pargTail->pargNext = pnew;
    plist->carg++;
    plist->pargTail = pnew;
}

// @ 0x00458090 regs: eax=plist (parg on the stack)
bool __stdcall FUtf8ArgOnList(UTF8_NAME_LIST* plist, UTF8_ARGUMENT_LIST* parg)
{
    UTF8_ARGUMENT_LIST* p = plist->pargHead;
    for (unsigned long i = 0; i < plist->carg; i++) {
        if (!(p->flags & 0x100) && wcscmp(p->szName, parg->szName) == 0) {
            p->flags |= 0x100;
            return true;
        }
        p = p->pargNext;
    }
    return false;
}

// @ 0x00458110
void __stdcall AddUtf8ArgToListOnHeap(UTF8_NAME_LIST* plist, UTF8_ARGUMENT_LIST* parg)
{
    UTF8_ARGUMENT_LIST* pnew = (UTF8_ARGUMENT_LIST*)Malloc(sizeof(UTF8_ARGUMENT_LIST));
    pnew->f00 = parg->f00;
    const wchar_t* sz = parg->szName;
    if (!fINCR) {
        pnew->szName = SzDup(sz);
    } else {
        size_t cb = (wcslen(sz) + 1) * 2;
        pnew->szName = (wchar_t*)Malloc(cb);
        memcpy((void*)pnew->szName, sz, cb);
    }
    pnew->szUtf8 = Strdup(parg->szUtf8);
    pnew->pargNext = NULL;
    if (plist->pargHead == NULL) {
        plist->carg++;
        plist->pargHead = pnew;
        plist->pargTail = pnew;
        return;
    }
    plist->pargTail->pargNext = pnew;
    plist->carg++;
    plist->pargTail = pnew;
}

// @ 0x004581b0 regs: esi=plpext (fHeap, pext on the stack)
void __stdcall AddExtToList(LPEXT* plpext, bool fHeap, EXTERNAL* pext)
{
    if (plpext->pchunk == NULL || plpext->cMax <= plpext->iCur) {
        unsigned int cb = plpext->cMax * 4 + 4;
        unsigned long* pchunk;
        if (!fHeap) {
            pchunk = (unsigned long*)Malloc(cb);
        } else {
            pchunk = (unsigned long*)HeapAlloc(Heap::hheap, 0, cb);
            if (!pchunk)
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
        pchunk[0] = (unsigned long)plpext->pchunk;
        plpext->pchunk = pchunk;
        plpext->iCur = 0;
    }
    plpext->pchunk[1 + plpext->iCur] = (unsigned long)pext;
    plpext->iCur++;
    plpext->cext++;
}

// @ 0x00458220 regs: esi=plpext edi=pext
void __stdcall DelExtFromList(LPEXT* plpext, EXTERNAL* pext)
{
    unsigned long* pchunk = plpext->pchunk;
    unsigned short c = plpext->iCur;
    if (pchunk == NULL)
        return;
    do {
        for (unsigned short i = 0; i < c; i++) {
            if (pchunk[1 + i] == (unsigned long)pext) {
                pchunk[1 + i] = 0;
                plpext->cext--;
                return;
            }
        }
        pchunk = (unsigned long*)pchunk[0];
        c = plpext->cMax;
    } while (pchunk != NULL);
}

// @ 0x00458270 regs: eax=pmod edi=pext
void __stdcall AddExtToModRefList(MOD* pmod, EXTERNAL* pext)
{
    if (!(pext->flags & 0x400000))
        AddExtToList(pmod->plpext, false, pext);        // (AddExtToList inlined with fHeap == false)
}

// @ 0x004582d0 regs: eax=pext (esi=pext too, edi=the module's LPEXT)
void __stdcall RemoveAllRefsToPext(EXTERNAL* pext)
{
    if (pext->plistMods != NULL) {
        ENM_MOD_EXT enm;
        InitEnmModExt(&enm, pext);
        while (FNextEnmModExt(&enm)) {
            if (enm.pmod != NULL)
                DelExtFromList(enm.pmod->plpext, pext);
        }
    }
}

// @ 0x00458340 regs: ecx=pmod edx=pext
bool __stdcall RemoveExtFromDefList(MOD* pmod, EXTERNAL* pext)
{
    EXTERNAL** pp = &pmod->pextDefList;
    EXTERNAL* p = *pp;
    for (;;) {
        if (p == NULL)
            return false;
        if (p == pext)
            break;
        pp = &p->pextNextDef;
        p = *pp;
    }
    *pp = p->pextNextDef;
    p->pextNextDef = NULL;
    return true;
}

// @ 0x00458370 regs: ebx, esi=pext
void __stdcall RemovePrevDefn(EXTERNAL* pext)
{
    ENM_MOD_EXT enm;
    enm.pfnNext = FNextEnmModExt; enm.pfnEnd = EndEnmCon; enm.pext = pext;
    while (FNextEnmModExt(&enm)) {
        if (enm.pmod != NULL) {
            EXTERNAL** pp = &enm.pmod->pextDefList;
            EXTERNAL* p = *pp;
            while (p != NULL) {
                if (p == pext) {
                    *pp = p->pextNextDef;
                    p->pextNextDef = NULL;
                    return;
                }
                pp = &p->pextNextDef;
                p = *pp;
            }
        }
    }
}

// @ 0x00458400 regs: ebx=pimage (and the ST in esi)
void __stdcall ProcessUndefinedExternals(IMAGE* pimage)
{
    ST* pst = pimage->pst;
    EXTERNAL* pextNext = pst->pextFirst;
    for (;;) {
        EXTERNAL* pext;
        do {
            pext = pextNext;
            if (pext == NULL)
                return;
            pextNext = pext->pextNext;
        } while ((pext->flags & 1) || (pext->flags & 0x100));
        ENM_MOD_EXT enm;
        InitEnmModExt(&enm, pext);
        if (!FNextEnmModExt(&enm)) {
            // nobody refers to it any more: mark it as gone
            SetDefinedExt(pext, false, pst);
            pext->fByte1a &= 0xfe;
            pext->flags = 0x100;
            pext->pcon = NULL;
            pext->ibValue = 0;
            ((unsigned long*)pext)[2] = 0;
            ((unsigned long*)pext)[3] = 0;
            continue;
        }
        if (pext->flags & 0x200000) { errInc = ERR(5); return; }
        if (pext->flags & 0x20) { errInc = ERR(4); return; }
        if (FindAlternateName(pimage, NULL /*pext's name*/) != NULL) { errInc = ERR(0x1b); return; }
        errInc = ERR(0x1a);
    }
}

// @ 0x00458510 regs: none (esi=sz)
bool __stdcall IsExpObj(const unsigned short* sz)
{
    wchar_t szDrive[4], szDir[256], szFname[256], szLib[256], szExp[256], szExt[256];
    const wchar_t* szImplib = ImplibFilename;
    if (szImplib == NULL) {
        _wsplitpath_s(OutFilename, szDrive, 3, szDir, 0x100, szFname, 0x100, szExt, 0x100);
        _wmakepath_s(szLib, 0x100, szDrive, szDir, szFname, L".lib");
        szImplib = szLib;
    }
    _wsplitpath_s(szImplib, szDrive, 3, szDir, 0x100, szFname, 0x100, NULL, 0);
    _wmakepath_s(szExp, 0x100, szDrive, szDir, szFname, L".exp");
    return lstrcmpiW(sz, szExp) == 0;
}

// @ 0x00458620 regs: ebx=plist (sz on the stack)
ARGUMENT_LIST* __stdcall PargFindSz(const unsigned short* sz, NAME_LIST* plist)
{
    return PargInList(plist, sz);
}

// @ 0x00458660 regs: esi=pargSrc (flags on the stack): copies the argument onto the front of ModFileList
ARGUMENT_LIST* __stdcall AddToModList(ARGUMENT_LIST* pargSrc, unsigned short flags)
{
    ARGUMENT_LIST* pnew = (ARGUMENT_LIST*)HeapAlloc(Heap::hheap, 0, sizeof(ARGUMENT_LIST));
    if (!pnew)
        Fatal(NULL, LNK_OUTOFMEMORY);
    pnew->szName = pargSrc->szName;
    pnew->szOrig = pargSrc->szOrig;
    pnew->ftLow = pargSrc->ftLow;
    pnew->ftHigh = pargSrc->ftHigh;
    pnew->flags = flags;
    pnew->pargNext = NULL;
    if (ModFileList.pargHead == NULL) {
        ModFileList.carg++;
        ModFileList.pargTail = pnew;
        ModFileList.pargHead = pnew;
        return pnew;
    }
    pnew->pargNext = ModFileList.pargHead;
    ModFileList.carg++;
    ModFileList.pargHead = pnew;
    return pnew;
}


// @ 0x004586e0 regs: none (all on the stack)
bool LIB::FExtractedMembersModified(IMAGE* pimage, ARGUMENT_LIST* parg)
{
    EXTNODE* pnode = this->plistExtract;
    bool fChanged = false;
    if (this->szName != NULL && this->rgszSym == NULL) {        // index not read yet
        int fd = FileOpen(this->szName, 0, 0, 0);
        ProcessLib(fd, this);
        FileClose(fd, false);
    }
    int fd = FileOpen(this->szName, 0, 0, 0);
    if (pnode != NULL) {
        for (;;) {
            EXTERNAL* pext = pnode->pext;
            unsigned long ibMember;
            if (!this->FGetMember(pimage->pst->pchStrings + ((unsigned long*)pext)[1], &ibMember)) {
                fChanged = true;
                break;
            }
            MemberSize = 0;
            unsigned long cbFile = FileLength(fd);
            unsigned short* szMember;
            if (cbFile < MemberSeekBase
                || (ReadArchiveMemberHeader(fd), cbFile < MemberSize + MemberSeekBase)
                || (szMember = ExpandMemberName(this->szLongNames, (unsigned char*)&ibMember)) == NULL) {
                fChanged = true;
                break;
            }
            LinkerInputFileHeaderInfo info;
            ReadFileHeader(fd, parg->szName, &info, NULL);
            unsigned long tsNew = (info.type == 2 || info.type == 3) ? info.tsImp : info.tsObj;
            MOD* pmod = NULL;
            if (pext->pcon == NULL) {
                for (unsigned long* p = (unsigned long*)pimage->plistMovedB; p; p = (unsigned long*)p[2])
                    if (p[0] == (unsigned long)pext) { pmod = (MOD*)p[1]; break; }
                if (pmod == NULL) {
                    for (unsigned long* p = (unsigned long*)pimage->plistMovedA; p; p = (unsigned long*)p[2])
                        if (p[0] == (unsigned long)pext) { pmod = (MOD*)p[1]; break; }
                }
            } else {
                pmod = pext->pcon->pmod;
            }
            if (pmod == NULL) {
                fChanged = true;
            } else {
                unsigned long tsOld = 0;
                if (pmod->pobj != NULL)
                    (*(void (__stdcall***)(IObjFile2*, unsigned long*))pmod->pobj)[6](pmod->pobj, &tsOld);   // GetTimeStamp
                if (tsNew == 0 || tsOld == 0 || tsNew != tsOld || wcscmp(szMember, pmod->szName) != 0)
                    fChanged = true;
                pmod->f00 = MemberSeekBase;
            }
            HeapFree(Heap::hheap, 0, szMember);
            if (fChanged || (pnode = pnode->pnext) == NULL)
                break;
        }
    }
    FileClose(fd, false);
    return fChanged;
}

// @ 0x00458910 regs: eax,ecx,edx (+ nine stack words)
bool __stdcall ProcessFileArg(ARGUMENT_LIST* parg, unsigned short flags, TIME64& time, unsigned long tsExpected,
                              unsigned long cbExpected, const unsigned short* sz, bool fCheckExp, bool fRes,
                              bool* pfAdded, bool* pfLibChanged, IMAGE* pimage, LIB* plib)
{
    if (parg == NULL) {                         // not on the previous build's list: a new file
        if (fCheckExp && IsExpObj(sz))
            return false;
        *pfAdded = true;
        unsigned short fl = flags | 0x20;
        if (fRes)
            fl = flags | 0x1020;
        ARGUMENT_LIST argNew; argNew.szName = sz; argNew.szOrig = NULL; argNew.ftLow = 0; argNew.ftHigh = 0;
        AddToModList(&argNew, fl);
        return true;
    }
    parg->flags |= 0x100;
    if (fRes)
        parg->flags |= 0x1000;
    unsigned long* ptime = (unsigned long*)&time;
    if (ptime[0] != parg->ftLow || ptime[1] != parg->ftHigh) {
        if (!(flags & 2)) {
            if (flags & 1) {                    // compare the file's own header stamp and length
                int fd = FileOpen(parg->szOrig, 0, 0, 0);
                LinkerInputFileHeaderInfo info;
                ReadFileHeader(fd, parg->szName, &info, NULL);
                if (info.type == 3)
                    Fatal(parg->szName, 0x4bd);
                unsigned long tsFile = (info.type != 1) ? info.tsImp : info.tsObj;
                if (tsFile == tsExpected && (unsigned long)FileLength(fd) == cbExpected) {
                    FileClose(fd, true);
                    return false;
                }
                FileClose(fd, false);
            }
            parg->flags |= 0x40;
            AddToModList(parg, flags | 0x40);
            return true;
        }
        if (plib->FExtractedMembersModified(pimage, parg)) {
            parg->flags |= 0x40;
            *pfLibChanged = true;
            AddToModList(parg, flags | 0x40);
            return true;
        }
    }
    return false;
}

// @ 0x00458a80 regs: ecx=pfA edx=pfB (pimage, pfC, pfD on the stack)
void __stdcall InitModFileList(IMAGE* pimage, bool* pfResChanged, bool* pfObjAdded, bool* pfObjRemoved, bool* pfLibChanged,
                               NAME_LIST* plistOld, bool fFlag)
{
    *pfObjAdded = false;
    *pfObjRemoved = false;
    *pfResChanged = false;
    *pfLibChanged = false;
    LIB* plibCmd = pimage->plibCmdLine;
    unsigned long ftNull[2] = { 0, 0 };
    MOD* pmod = NULL;
    for (;;) {                                  // 1. every module of the previous build's objects
        if (plibCmd != NULL)
            pmod = (pmod == NULL) ? plibCmd->pmodHead : pmod->pmodNext;
        if (pmod == NULL)
            break;
        ARGUMENT_LIST* parg = PargInList(plistOld, pmod->szName);
        if (!(pmod->flags & 4)) {
            unsigned long ft[2] = { *(unsigned long*)((char*)pmod + 0x58), *(unsigned long*)((char*)pmod + 0x5c) };
            unsigned long ts;
            (*(void (__stdcall***)(IObjFile2*, unsigned long*))pmod->pobj)[6](pmod->pobj, &ts);
            ProcessFileArg(parg, 1, *(TIME64*)ft, ts, *(unsigned long*)((char*)pmod + 0x60), NULL,
                           pimage->fReloc310 != 0, false, pfObjAdded, pfObjRemoved, pimage, NULL);
        } else {
            if ((pmod->flags & 0x10) && parg != NULL)
                parg->flags |= 0x800;
            bool f = ProcessFileArg(parg, 0x400, *(TIME64*)ftNull, 0, *(unsigned long*)((char*)pmod + 0x60), NULL,
                                    pimage->fReloc310 != 0, false, pfObjAdded, pfObjRemoved, pimage, NULL);
            *pfResChanged |= f;
            if (parg != NULL && g_rgResFiles.setSize(g_rgResFiles.c + 1) != 0)
                g_rgResFiles.rg[g_rgResFiles.c - 1] = parg;
        }
    }
    LIB* plib = NULL;
    for (;;) {                                  // 2. every library of the previous build
        LIB* plibNext = pimage->plibHead;
        if (plib != NULL)
            plibNext = plib->plibNext;
        if (plibNext == NULL) {
            // 3. command-line arguments the old build does not know
            ARGUMENT_LIST* parg = FilenameArguments.pargHead;
            for (unsigned long i = 0; i < FilenameArguments.carg; i++, parg = parg->pargNext) {
                if (parg->flags & 0x100)
                    continue;
                bool fFound = false;
                for (MOD* pm = pimage->plibCmdLine->pmodHead; pm; pm = pm->pmodNext)
                    if (lstrcmpiW(parg->szName, pm->szName) == 0) { fFound = true; break; }
                if (fFound)
                    continue;
                if (PlibFind(pimage->plibHead->szName, NULL, false) == NULL) {
                    parg->flags |= 0x100;
                    ARGUMENT_LIST argNew = *parg; (void)argNew;
                    AddToModList(parg, 0x10);
                    *pfObjAdded = true;
                }
            }
            return;
        }
        plib = plibNext;
        if (plib->flags & 4)
            continue;
        ARGUMENT_LIST* parg;
        ARGUMENT_LIST argTmp;
        if (!(plib->flags & 8)) {
            parg = PargInList(&FilenameArguments, plib->szName);
        } else {                                // a library found through LIB=: resolve its path and stat it
            wchar_t szName[256], szExt[256], szFull[512];
            _wsplitpath_s(plib->szName, NULL, 0, NULL, 0, szName, 0x100, szExt, 0x100);
            wcscpy(szFull, szName);
            wcscat(szFull, szExt);
            const wchar_t* szPath = (const wchar_t*)SzSearchLibEnv(szFull, NULL, NULL);
            if (lstrcmpiW(plib->szName, szPath) != 0) {
                parg = NULL;
            } else {
                WIN32_FILE_ATTRIBUTE_DATA fad;
                if (!GetFileAttributesExW(szPath, GetFileExInfoStandard, &fad))
                    Fatal(NULL, 0x450, szPath);
                argTmp.szName = szPath; argTmp.szOrig = szPath;
                argTmp.ftLow = fad.ftLastWriteTime.dwLowDateTime; argTmp.ftHigh = fad.ftLastWriteTime.dwHighDateTime;
                parg = &argTmp;
            }
        }
        ProcessFileArg(parg, 2, *(TIME64*)ftNull, 0, 0, NULL, false, false, pfObjAdded, pfObjRemoved, pimage, plib);
    }
}

// @ 0x00458e70
void __stdcall DoPass2PMOD(MOD* pmod, bool fForce)
{
    if (pmod->flags & 1)
        return;
    pmod->flags |= 1;
    if (fForce)
        pmod->flags |= 2;
    if (g_isetDeletedMods.ensureRoomFor((unsigned int)pmod->pidset)) {
        unsigned long* pw = (unsigned long*)((char*)&g_isetDeletedMods + ((unsigned int)pmod->pidset >> 5) * 4);
        *pw |= 1 << ((unsigned int)pmod->pidset & 0x1f);
    }
    LIB* plib = pmod->plib;
    if (!(plib->flags & 0x10) && (pmod->flags & 0x400)) {       // an object from a library: pass 2 every member of that name
        MOD* pm = NULL;
        for (;;) {
            if (plib != NULL)
                pm = (pm == NULL) ? plib->pmodHead : pm->pmodNext;
            if (pm == NULL)
                break;
            if (lstrcmpiW(pm->szName, pmod->szName) == 0) {
                pm->flags |= 1;
                if (g_isetDeletedMods.ensureRoomFor((unsigned int)pm->pidset)) {
                    unsigned long* pw = (unsigned long*)((char*)&g_isetDeletedMods + ((unsigned int)pm->pidset >> 5) * 4);
                    *pw |= 1 << ((unsigned int)pm->pidset & 0x1f);
                }
                s_cbDiscarded += pm->cbCode;
                if (pmod != pm) {
                    IObjFile2* pobj = pm->pobj ? (IObjFile2*)((char*)pm->pobj - 4) : NULL;
                    (*(void (__stdcall***)(IObjFile2*, unsigned long))pobj)[10](pobj, pm->f00);   // Free(this, f00)
                }
                if (fForce)
                    pm->flags |= 2;
            }
        }
    }
}

// @ 0x00458fb0 regs: eax=fForce esi=pmod
void __stdcall ForceDoPass2PMOD(MOD* pmod, bool fForce)
{
    if (pmod->flags & 1)
        return;
    DoPass2PMOD(pmod, fForce);
    s_cbDiscarded += pmod->cbCode;
    IObjFile2* pobj = pmod->pobj ? (IObjFile2*)((char*)pmod->pobj - 4) : NULL;
    if (!(pmod->plib->flags & 0x10)) {
        (*(void (__stdcall***)(IObjFile2*, unsigned long))pobj)[10](pobj, pmod->f00);
        pmod->f7c = 0;
        return;
    }
    (*(void (__stdcall***)(IObjFile2*, unsigned long))pobj)[10](pobj, 0);
    pmod->f7c = 0;
}

// @ 0x00459020
void __stdcall DetermineTimeStamps(void)
{
    ARGUMENT_LIST* parg = FilenameArguments.pargHead;
    for (unsigned long i = 0; i < FilenameArguments.carg; i++) {
        WIN32_FILE_ATTRIBUTE_DATA fad;
        const wchar_t* szFile = parg->szName;
        if (!GetFileAttributesExW(szFile, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, szFile);
        parg->ftLow = fad.ftLastWriteTime.dwLowDateTime;
        parg->ftHigh = fad.ftLastWriteTime.dwHighDateTime;
        parg = parg->pargNext;
    }
}

// @ 0x00459080 regs: eax=pext edi=pextWeak (pst on the stack)
void __stdcall AssignWeakDefinition(EXTERNAL* pext, EXTERNAL* pextDef, ST* pst)
{
    if (pextDef->flags & 1) {
        pext->ibValue = pextDef->ibValue;
        ((unsigned long*)pext)[3] = ((unsigned long*)pextDef)[3];
        pext->fByte1a ^= (pextDef->fByte1a ^ pext->fByte1a) & 1;
        SetDefinedExt(pext, false, pst);
        pext->flags |= 0x10001;
        pext->pcon = pextDef->pcon;
        pext->rva = pextDef->rva;
        pext->pextNextDef = pext->pcon->pmod->pextDefList;
        pext->pcon->pmod->pextDefList = pext;
    }
}

// @ 0x004590e0
void __stdcall ResolveExistingWeakAndLazyExterns(IMAGE* pimage)
{
    ST* pst = pimage->pst;
    LPEXT_ENUM en(&s_lpextWeak);
    for (;;) {
        EXTERNAL* pext;
        unsigned long fl;
        for (;;) {
            if (en.pchunk == NULL)
                return;
            pext = en.Next();
            fl = pext->flags;
            ENM_MOD_EXT enm;
            InitEnmModExt(&enm, pext);
            if (FNextEnmModExt(&enm) && !(fl & 0x100))
                break;
        }
        unsigned int iwd;
        if (fl & 0xc0) {                                // a weak/lazy extern: take its default
            if (!(fl & 1)) {
                if (!g_mpPextWeak.find(pext, &iwd)) { errInc = ERR(0x1b); return; }
                AssignWeakDefinition(pext, g_mpPextWeak.val(iwd).pextAlias, pst);
            }
            continue;
        }
        if (FindAlternateName(pimage, pst->pchStrings + ((unsigned long*)pext)[1]) == NULL) { errInc = ERR(0x1b); return; }
        if (!g_mpPextWeak.find(pext, &iwd)) { errInc = ERR(0x1b); return; }
        EXTERNAL* pextDef = g_mpPextWeak.val(iwd).pextDefault;
        if (!(fl & 1)) {
            AssignWeakDefinition(pext, pextDef, pst);
            continue;
        }
        // already defined: the alternate name must define the same thing
        if (pext->pcon != pextDef->pcon || pext->ibValue != pextDef->ibValue || pext->isec != pextDef->isec) {
            errInc = ERR(0x1b);
            return;
        }
        unsigned char b1 = (pext->isec == (unsigned long)-1 && (fl & 0x20)) ? 0 : (pext->fByte1a & 1);
        unsigned char b2 = (pextDef->isec == (unsigned long)-1 && (pextDef->flags & 0x20)) ? 0 : (pextDef->fByte1a & 1);
        if (b1 != b2) { errInc = ERR(0x1b); return; }
    }
}

// @ 0x004592c0 regs: eax=pimage
void __stdcall ResolveWeakExterns(IMAGE* pimage)
{
    if (g_mpPextWeak.c == 0)
        return;
    ST* pst = pimage->pst;
    EnumMap<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > enm(g_mpPextWeak);
    while (enm.next()) {
        EXTERNAL* pext = enm.key();
        EXTERNAL* pextDef = enm.val().pextDefault;
        unsigned long fl = pext->flags;
        if ((fl & 0x40c0) && !(fl & 1)) {
            if (!(fl & 0x60000)) { errInc = ERR(0x1b); return; }
            AssignWeakDefinition(pext, pextDef, pst);       // inlined: copy the definition's fields into pext
        }
    }
}

// @ 0x004593b0 regs: ebx=this: the number of defined externals that need a jump-table slot
unsigned long IMAGE::CThunks(void)
{
    HT* pht = this->pst->pht;
    unsigned long cthunk = 0;
    PushHtEnum(pht);
    for (;;) {
        ELEMENT* pel = PelementEnumerateNext_HT(pht);
        if (pel == NULL || pel->pv == NULL) {
            PopHtEnum(pht);
            return cthunk;
        }
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        if (!(pext->flags & 1) || pext->pcon == NULL)
            continue;
        IMAGE* pimageLib = (IMAGE*)pext->pcon->pmod->plib;       // the library it came from (plib->flags bit 4)
        LIB* plib = pext->pcon->pmod->plib;
        if (!(plib->flags & 0x10) || ((IMAGE*)this)->FThunkLibs()) {
            if ((pext->isec != (unsigned long)-1 || !(pext->flags & 0x20)) && (pext->fByte1a & 1))
                cthunk++;
        }
        (void)pimageLib;
    }
}

// @ 0x00459490 regs: edx=cthunk ebx=pimage esi=this (pgrp on the stack)
CON* JmpTblMgr::PconCreateJmpTbl(IMAGE* pimage, GRP* pgrp, unsigned long cthunk)
{
    if (_pilinkinfo == NULL) {
        _pilinkinfo = NULL;
        if (pimage->wMachine == 0x14c || pimage->wMachine == 0x8664)
            _pilinkinfo = &ilinkinfoX86;
        else if (pimage->wMachine == 0x200)
            _pilinkinfo = &ilinkinfoIA64;
    }
    if (cthunk != 0 && this->cthunkMax == 0)
        this->cthunkMax = cthunk;
    if (this->cpcon >= 0x100)
        Fatal(NULL, 0x4ce);
    CON* pcon;
    if (!fINCR) {
        pcon = (CON*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(CON));
        if (!pcon)
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else {
        pcon = (CON*)Malloc(sizeof(CON));
        memset(pcon, 0, sizeof(CON));
    }
    unsigned int cbThunk = _pilinkinfo->cbThunk;
    unsigned int cb = this->cthunkMax * cbThunk;
    if (cb > 0xffff)
        cb = 0x10000;
    pcon->cbPad = cb;
    pcon->cb = (this->cthunkMax + 1) * cbThunk + cb;
    pcon->pgrp = pgrp;
    pcon->flags = 0x60000020;
    pcon->pmod = pimage->pmodLinker;
    pcon->pconNext = NULL;
    if (pimage->wMachine == 0x200)
        pcon->flags = 0x60500020;
    pimage->pmodLinker->cconLinker++;
    this->rgpcon[this->cpcon] = pcon;
    this->cpcon++;
    return pcon;
}

// @ 0x004595b0 regs: eax=this
CON* IMAGE::PconCreateJumpTable(void)
{
    if (CThunks() == 0)
        return NULL;
    SEC* psec = PsecFindFlags(0x60000020, 0xe0000060);              // (flag mask: constants from the callee's registers)
    if (psec == NULL)
        psec = PsecNew(this->pmodLinker, ".text", 0x60000020);
    GRP* pgrp = psec->pgrpHead;
    if (pgrp == NULL)
        pgrp = ((IMAGE*)psec->pimage)->PgrpNew(NULL, psec, NULL);
    CON* pcon = this->pjmptblC->PconCreateJmpTbl(this, pgrp, CThunks());
    pcon->pconNext = pgrp->pconHead;
    pgrp->pconHead = pcon;
    return pcon;
}

// @ 0x00459610 regs: none (this and four arguments on the stack)
void JmpTblMgr::BuildThunkMap(const void* pvTbl, unsigned long** prgrva, unsigned long c, IMAGE* pimage)
{
    unsigned int cbThunk = _pilinkinfo->cbThunk;
    if (c < 0x3fffffff) {
        unsigned long* prva = (unsigned long*)HeapAlloc(Heap::hheap, 0, c * 4);
        if (prva != NULL) {
            *prgrva = prva;
            const unsigned long* pdw = (this->cpcon == 0) ? NULL : (const unsigned long*)this->rgpcon[0];
            unsigned long rva = _pilinkinfo->ibBase + pdw[0];
            const unsigned char* pb = (const unsigned char*)pvTbl + _pilinkinfo->ibFirst + cbThunk;
            for (unsigned long i = 0; i < c; i++) {
                rva += cbThunk;
                unsigned long v;
                if (pimage->wMachine == 0x200)
                    v = this->rgrvaThunk[i];
                else
                    v = *(const unsigned long*)pb + rva;
                prva[i] = v;
                pb += cbThunk;
            }
            return;
        }
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}

// @ 0x004596d0 regs: edx=c esi=prgso (the rest folded): squeeze the unused (-1) entries out of the section map
void __stdcall CompressSecMap(SO* prgso, unsigned short cso, unsigned short)
{
    unsigned short iOut = 0;
    while (iOut < cso && prgso[iOut].rva != (unsigned long)-1)
        iOut++;
    for (unsigned short i = iOut + 1; i < cso; i++) {
        if (prgso[i].rva != (unsigned long)-1) {
            prgso[iOut].rva = prgso[i].rva;
            *(unsigned long*)&prgso[iOut].isec = *(unsigned long*)&prgso[i].isec;
            iOut++;
        }
    }
}

// @ 0x00459730 regs: eax=rva (this on the stack)
CON* JmpTblMgr::PconNearestJmpTbl(unsigned long rva)
{
    if (this->cpcon == 1)
        return this->rgpcon[0];
    CON* pconBest = NULL;
    unsigned int iBest = 0;
    for (unsigned int i = 0; i < this->cpcon; i++) {
        if (pconBest == NULL || this->rgpcon[i]->rva < rva) {
            pconBest = this->rgpcon[i];
            iBest = i;
        }
    }
    if (iBest + 1 < this->cpcon) {
        CON* pconNext = this->rgpcon[iBest + 1];
        if (pconNext->rva - rva < rva - pconBest->rva)
            pconBest = pconNext;
    }
    return pconBest;
}

static __forceinline const ILINKINFO* PilinkinfoFor(unsigned short wMachine)
{
    if (wMachine == 0x14c || wMachine == 0x8664)
        return &ilinkinfoX86;
    if (wMachine == 0x200)
        return &ilinkinfoIA64;
    return NULL;
}
// does this symbol get a jump-table slot: defined, linkable, from a library that is thunked
static __forceinline bool FNeedsThunk(IMAGE* pimage, EXTERNAL* pext)
{
    return (pext->isec != (unsigned long)-1 || !(pext->flags & 0x20)) && (pext->fByte1a & 1) && (pext->flags & 1)
        && pext->pcon != NULL && ((pext->pcon->pmod->plib->flags & 0x10) || pimage->FThunkLibs());
}
// record a section the jump tables touch in the PDB section map (first jump table only)
static __forceinline void NoteSectionForMap(EXTERNAL* pext, SO* prgso, unsigned short* pcso)
{
    SEC* psec = pext->pcon->pgrp->psec;
    unsigned short isec = *(unsigned short*)((char*)psec + 0x10);
    if (prgso[isec - 1].rva == (unsigned long)-1) {
        prgso[isec - 1].isec = isec;
        prgso[isec - 1].rva = psec->rva;
        (*pcso)++;
    }
}

// @ 0x004597a0 regs: none (this + five arguments on the stack): lay out every jump table from scratch
void JmpTblMgr::WriteJumpTable(IMAGE* pimage, unsigned long** prgrva, unsigned long* pc, SO** prgso, unsigned short* pcso)
{
    bool fPdbLocal = fPdb;
    if (this->cpcon == 0 || this->cthunkMax == 0)
        return;
    _pilinkinfo = PilinkinfoFor(pimage->wMachine);
    unsigned int cbThunk = _pilinkinfo->cbThunk;
    if (fPdb)
        g_tramp.Init((TrampSyms::TRAMP_e)0, this->cthunkMax * this->cpcon, 0);
    unsigned long cbBuf = this->rgpcon[0]->cb;
    unsigned char* pbBuf = (unsigned char*)HeapAlloc(Heap::hheap, 0, cbBuf);
    if (pbBuf == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    bool fFirst = fPdb;
    for (unsigned long itbl = 0; itbl < this->cpcon; itbl++) {
        CON* pcon = this->rgpcon[itbl];
        if (cbBuf < pcon->cb) {
            cbBuf = pcon->cb;
            pbBuf = pbBuf ? (unsigned char*)HeapReAlloc(Heap::hheap, 0, pbBuf, cbBuf) : (unsigned char*)HeapAlloc(Heap::hheap, 0, cbBuf);
            if (pbBuf == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
        const ILINKINFO* pil = _pilinkinfo;
        memset(pbBuf, pil->bFill, cbThunk);
        unsigned char* pbSlot = pbBuf + cbThunk;
        for (unsigned long i = 0; i < this->cthunkMax; i++) {
            memcpy(pbSlot, pil->pvThunk, cbThunk);
            pbSlot += cbThunk;
        }
        if (fFirst) {
            unsigned int cb = pimage->csec * 8;
            *prgso = (SO*)HeapAlloc(Heap::hheap, 0, cb);
            if (*prgso == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
            memset(*prgso, -1, cb);
        }
        HT* pht = pimage->pst->pht;
        PushHtEnum(pht);
        unsigned char* pbPatch = pbBuf + cbThunk + _pilinkinfo->ibFirst;
        unsigned long ibCur = cbThunk;
        ELEMENT* pel;
        while ((pel = PelementEnumerateNext_HT(pht)) != NULL && pel->pv != NULL) {
            EXTERNAL* pext = (EXTERNAL*)pel->pv;
            if (!FNeedsThunk(pimage, pext))
                continue;
            if (fFirst)
                NoteSectionForMap(pext, *prgso, pcso);
            pext->ibThunk = ibCur;
            unsigned long rvaTarget = pext->ibValue + pext->pcon->rva;
            if (pimage->wMachine == 0x200) {
                FillPCREL60((__int64)(int)(rvaTarget - pcon->rva - (pbPatch - pbBuf)), pbPatch);
                if (itbl == 0 && pimage->pvIA64Map != NULL) {
                    if (IncrHeapArray<unsigned long>().setSize(this->crvaThunk + 1))
                        this->rgrvaThunk[this->crvaThunk - 1] = rvaTarget;
                }
            } else {
                *(unsigned long*)pbPatch = rvaTarget - pcon->rva - (unsigned long)(pbPatch - pbBuf) - 4;
            }
            if (fPdbLocal)
                g_tramp.CreateSym(pcon->rva + pext->ibThunk, 0, 0, 0, 0, 0);
            ibCur += cbThunk;
            pbPatch += cbThunk;
        }
        PopHtEnum(pht);
        memset(pbBuf + (pcon->cb - pcon->cbPad), _pilinkinfo->bFill, pcon->cbPad);
        if (pimage->pvIA64Map != NULL && itbl == 0) {
            *pc = this->cthunkMax;
            BuildThunkMap(pbBuf, prgrva, *pc, pimage);
        }
        if (fFirst)
            CompressSecMap(*prgso, pimage->csec, 0);
        FileSeek(FileWriteHandle, pcon->ibFile, 0);
        FileWrite(FileWriteHandle, pbBuf, pcon->cb);
        fFirst = false;
    }
    HeapFree(Heap::hheap, 0, pbBuf);
}

// @ 0x00459cc0 regs: none (this + five arguments on the stack): refresh the jump tables of an incremental link
void JmpTblMgr::UpdateJumpTable(IMAGE* pimage, unsigned long** prgrva, unsigned long* pc, SO** prgso, unsigned short* pcso)
{
    if (this->cpcon == 0 || this->cthunkMax == 0)
        return;
    bool fFirst = fPdb;
    unsigned long cbBuf = this->rgpcon[0]->cb;
    unsigned char* pbBuf = (unsigned char*)HeapAlloc(Heap::hheap, 0, cbBuf);
    if (pbBuf == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    bool fPdbLocal = fPdb;
    unsigned int csec = pimage->csec;
    if (fPdbLocal)
        g_tramp.Init((TrampSyms::TRAMP_e)0, this->cthunkMax * this->cpcon, 0);
    for (unsigned long itbl = 0; itbl < this->cpcon; itbl++) {
        CON* pcon = this->rgpcon[itbl];
        if (cbBuf < pcon->cb) {
            cbBuf = pcon->cb;
            pbBuf = pbBuf ? (unsigned char*)HeapReAlloc(Heap::hheap, 0, pbBuf, cbBuf) : (unsigned char*)HeapAlloc(Heap::hheap, 0, cbBuf);
            if (pbBuf == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
        FileSeek(FileWriteHandle, pcon->ibFile, 0);
        FileRead(FileWriteHandle, pbBuf, pcon->cb);              // the old table
        unsigned char* pbEnd = pbBuf + (pcon->cb - pcon->cbPad);
        if (fFirst) {
            *prgso = (SO*)HeapAlloc(Heap::hheap, 0, csec * 8);
            if (*prgso == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
            memset(*prgso, -1, csec * 8);
        }
        unsigned int cbThunk = _pilinkinfo->cbThunk;
        int ibFirst = _pilinkinfo->ibFirst;
        HT* pht = pimage->pst->pht;
        PushHtEnum(pht);
        ELEMENT* pel;
        while ((pel = PelementEnumerateNext_HT(pht)) != NULL && pel->pv != NULL) {
            EXTERNAL* pext = (EXTERNAL*)pel->pv;
            if ((pext->isec != (unsigned long)-1 || !(pext->flags & 0x20)) && (pext->fByte1a & 1) && (pext->flags & 1)
                && pext->pcon != NULL && ((pext->pcon->pmod->plib->flags & 0x10) || pimage->FThunkLibs())) {
                if (fFirst)
                    NoteSectionForMap(pext, *prgso, pcso);
                if (fPdbLocal) {
                    unsigned long ibSlot = (pext->flags & 0x20000) ? (unsigned long)(pbEnd - pbBuf) : pext->ibThunk;
                    g_tramp.CreateSym(pcon->rva + ibSlot, 0, 0, 0, 0, 0);
                }
            }
            if (pext->pcon != NULL && ((pext->pcon->pmod->plib->flags & 0x10) || pimage->FThunkLibs())
                && (pext->flags & 0x30000)) {
                if ((pext->isec == (unsigned long)-1 && (pext->flags & 0x20)) || !(pext->fByte1a & 1)) {
                    pext->flags &= 0xfffeffff;
                } else {
                    if (!(pext->flags & 0x20000)) {         // 0x10000: slot already exists, repoint it
                        if (this->cpcon - 1U <= itbl)
                            pext->flags &= 0xfffeffff;
                    } else {                                // 0x20000: append a new slot at the end of the table
                        if (this->cpcon - 1U <= itbl)
                            pext->flags &= 0xfffdffff;
                        if (pbEnd + cbThunk > pbBuf + pcon->cb) {
                            PopHtEnum(pht);
                            HeapFree(Heap::hheap, 0, pbBuf);
                            errInc = ERR(0xf);
                            return;
                        }
                        pext->ibThunk = (unsigned long)(pbEnd - pbBuf);
                        memcpy(pbEnd, _pilinkinfo->pvThunk, cbThunk);
                        ((unsigned long*)pcon)[7] -= cbThunk;       // cbPad
                        pbEnd += cbThunk;
                    }
                    unsigned long rvaTarget = pext->ibValue + pext->pcon->rva;
                    unsigned char* pbPatch = pbBuf + pext->ibThunk + ibFirst;
                    if (pimage->wMachine == 0x200) {
                        memcpy(pbBuf + pext->ibThunk, _pilinkinfo->pvThunk, cbThunk);
                        FillPCREL60((__int64)(int)(rvaTarget - pcon->rva - (pbPatch - pbBuf)), pbPatch);
                        if (itbl == 0 && pimage->pvIA64Map != NULL) {
                            unsigned int iSlot = (pext->ibThunk - cbThunk) / cbThunk;
                            if (this->crvaThunk <= iSlot)
                                IncrHeapArray<unsigned long>().setSize(iSlot + 1);
                            this->rgrvaThunk[iSlot] = rvaTarget;
                        }
                    } else {
                        *(unsigned long*)pbPatch = rvaTarget - pcon->rva - (unsigned long)(pbPatch - pbBuf) - 4;
                    }
                }
            }
        }
        PopHtEnum(pht);
        if (fPdbLocal) {
            CompressSecMap(*prgso, (unsigned short)csec, 0);
            g_tramp.CompressSyms();
        }
        FileSeek(FileWriteHandle, pcon->ibFile, 0);
        FileWrite(FileWriteHandle, pbBuf, pcon->cb);
        if (pimage->pvIA64Map != NULL) {
            *pc = (unsigned long)(pbEnd - pbBuf) / cbThunk - 1;
            BuildThunkMap(pbBuf, prgrva, *pc, pimage);
        }
        fFirst = false;
    }
    HeapFree(Heap::hheap, 0, pbBuf);
}

// ---- PCON / PMOD slot management in the old image ----

// @ 0x0045a360 regs: ebx, esi=pmod: the module before pmod in its library's list
MOD* __stdcall PmodFindPrevPMOD(MOD* pmod)
{
    MOD* pmodPrev = NULL;
    MOD* p = NULL;
    for (;;) {
        pmodPrev = p;
        if (pmod->plib != NULL)
            p = (pmodPrev == NULL) ? pmod->plib->pmodHead : pmodPrev->pmodNext;
        if (p == NULL)
            break;
        if (p == pmod)
            return pmodPrev;
    }
    return NULL;
}

// @ 0x0045a3a0 regs: eax=pmodOld esi=pcon: the contribution of the old module that matches pcon (same group and flags)
CON* __stdcall PconFindOldPMOD(MOD* pmodOld, CON* pcon)
{
    if (pmodOld == NULL)
        return NULL;
    CON* p = pmodOld->rgcon;
    for (unsigned long i = 0; i < pmodOld->ccon; i++, p++)
        if (p->ibFile != 0 && p->pgrp == pcon->pgrp && p->flags == pcon->flags)
            return p;
    return NULL;
}

// @ 0x0045a3e0 regs: esi=pcon (b on the stack): overwrite a CON's bytes in the output file with the fill byte
void __stdcall ZeroPCONSpace(CON* pcon, unsigned char bFill)
{
    if (!((pcon->flags >> 0xb) & 1) && pcon->cb != 0 && (pcon->flags & 0x1e0) != 0x80) {
        void* pv = HeapAlloc(Heap::hheap, 0, pcon->cb);
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        unsigned int b = ((pcon->flags & 0x1e0) == 0x20) ? bFill : 0;
        memset(pv, b, pcon->cb);
        FileSeek(FileWriteHandle, pcon->ibFile, 0);
        FileWrite(FileWriteHandle, pv, pcon->cb);
        HeapFree(Heap::hheap, 0, pv);
    }
}

// @ 0x0045a490 regs: eax=pcon ecx=pconPrev ebx=pimage: give a CON's space back to its neighbour or a free CON
void __stdcall FreePCONSpace(CON* pcon, CON* pconPrev, IMAGE* pimage)
{
    ZeroPCONSpace(pcon, JmpTblMgr::PbFill());
    if (pconPrev != NULL) {
        pconPrev->cb += pcon->cb;
        pconPrev->cbPad += pcon->cb;
        pconPrev->pconNext = pcon->pconNext;
        return;
    }
    CON* p = pcon->pgrp->pconHead;
    while (p != pcon)
        p = p->pconNext;
    CON* pfree;
    if (!fINCR) {
        pfree = (CON*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(CON));
        if (!pfree)
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else {
        pfree = (CON*)Malloc(sizeof(CON));
        memset(pfree, 0, sizeof(CON));
    }
    pfree->pgrp = pcon->pgrp;
    pfree->pmod = pimage->pmodLinker;
    pimage->pmodLinker->cconLinker++;
    pfree->cb = pcon->cb;
    pfree->cbPad = pcon->cb;
    pfree->rva = pcon->rva;
    pfree->ibFile = pcon->ibFile;
    pfree->pconNext = pcon->pconNext;
    pcon->pgrp->pconHead = pfree;
}

// @ 0x0045a560 regs: eax=pimage edi=pcon (the others on the stack): pcon outgrew its slot; free it and find a new one
void __stdcall OverflowInPCON(CON* pconNew, CON* pconOld, IMAGE* pimage)
{
    CON* pconPrev = NULL;
    CON* p = NULL;
    for (;;) {
        pconPrev = p;
        p = (pconPrev == NULL) ? pconOld->pgrp->pconHead : pconPrev->pconNext;
        if (p == NULL) { pconPrev = NULL; break; }
        if (p == pconOld)
            break;
    }
    if (pconPrev != NULL) {
        while ((pconPrev->flags >> 0xb) & 1) {              // skip back over discarded neighbours
            CON* q = NULL; CON* r = NULL;
            for (;;) {
                q = r;
                r = (q == NULL) ? pconPrev->pgrp->pconHead : q->pconNext;
                if (r == NULL) { q = NULL; goto done; }
                if (r == pconPrev)
                    break;
            }
            pconPrev = q;
            if (q == NULL)
                break;
        }
    }
done:
    FreePCONSpace(pconOld, pconPrev, pimage);
    FindSlotForPCON(pimage, pconNew);
    pconOld->ibFile = 0;
}

// @ 0x0045a5f0 regs: eax=pcon edx=pconOld: pcon takes over pconOld's slot (it fits, perhaps with room to spare)
void __stdcall GrowPCON(CON* pcon, CON* pconOld)
{
    pcon->ibFile = pconOld->ibFile;
    pcon->rva = pconOld->rva;
    int cbFree = pconOld->cb - pcon->cb;
    pcon->cbPad = cbFree;
    pcon->cb = cbFree + pcon->cb;
    CON* pconPrev = NULL;
    CON* p = NULL;
    for (;;) {
        pconPrev = p;
        p = (pconPrev == NULL) ? pconOld->pgrp->pconHead : pconPrev->pconNext;
        if (p == NULL) { pconPrev = NULL; break; }
        if (p == pconOld)
            break;
    }
    if (pconPrev != NULL)
        pconPrev->pconNext = pcon;
    else
        pcon->pgrp->pconHead = pcon;
    pcon->pconNext = pconOld->pconNext;
    pconOld->ibFile = 0;
}

// @ 0x0045a660 regs: none: find a CON with enough trailing free space in pcon's group and carve pcon out of it
void __stdcall FindSlotForPCON(IMAGE* pimage, CON* pcon)
{
    CON* p = NULL;
    for (;;) {
        p = (p == NULL) ? pcon->pgrp->pconHead : p->pconNext;
        if (p == NULL) { errInc = ERR(3); return; }
        if ((p->flags >> 0xb) & 1)
            continue;
        bool fSkip = false;
        for (unsigned int i = 0; i < pimage->pjmptblC->cpcon; i++)
            if (pimage->pjmptblC->rgpcon[i] == p) { fSkip = true; break; }
        if (fSkip)
            continue;
        if (pimage->pconJmpTbl == p || p->cbPad < pcon->cb)
            continue;
        int ibUsed = p->cb - p->cbPad;
        unsigned long rva = p->rva + ibUsed;
        if (!(pcon->flags & 8))
            rva = RvaAlign(rva, 0);
        int cbAlign = rva - (p->rva + ibUsed);
        if (pcon->cb + cbAlign > p->cbPad)
            continue;
        pcon->rva = cbAlign + ibUsed + p->rva;
        pcon->ibFile = p->ibFile + cbAlign + ibUsed;
        pcon->cbPad = (p->cbPad - pcon->cb) - cbAlign;
        pcon->cb += pcon->cbPad;
        pcon->pconNext = p->pconNext;
        p->cbPad = cbAlign;
        p->cb = cbAlign + ibUsed;
        p->pconNext = pcon;
        return;
    }
}

// @ 0x0045a740 regs: eax=pimageOrMod: release every contribution of pmod
void __stdcall FreePMOD(IMAGE* pimage, MOD* pmod)
{
    CON* pcon = pmod->rgcon;
    for (unsigned long i = 0; i < pmod->ccon; i++, pcon++) {
        if (pcon->ibFile == 0)
            continue;
        CON* pconPrev = NULL;
        CON* p = NULL;
        for (;;) {
            pconPrev = p;
            p = (pconPrev == NULL) ? pcon->pgrp->pconHead : pconPrev->pconNext;
            if (p == NULL) { pconPrev = NULL; break; }
            if (p == pcon)
                break;
        }
        if (pconPrev != NULL) {
            while ((pconPrev->flags >> 0xb) & 1) {
                CON* q = NULL; CON* r = NULL;
                for (;;) {
                    q = r;
                    r = (q == NULL) ? pconPrev->pgrp->pconHead : q->pconNext;
                    if (r == NULL) { q = NULL; goto done; }
                    if (r == pconPrev)
                        break;
                }
                pconPrev = q;
                if (q == NULL)
                    break;
            }
        }
done:
        FreePCONSpace(pcon, pconPrev, pimage);
        DeleteBaseRelocs(pimage->pbrinfo, pcon->rva, pcon->cb - pcon->cbPad);
    }
}

// @ 0x0045a820
void __stdcall AllocSpaceForImportPCON(IMAGE* pimage, CON* pcon, bool fData)
{
    GRP* pgrp = pcon->pgrp;
    SEC* psec = pgrp->psec;
    SEC* psecImportLike = (pimage->wMachine == 0x200) ? psecGpData : psecImportDescriptor;
    if (psec == psecImportLike || psec == psecImportDescriptor) {
        if (s_pgrpIdata4 == NULL) {
            s_pgrpIdata4 = PgrpFind(psecImportDescriptor, ".idata$4");
            s_pgrpIdata6 = PgrpFind(psecImportDescriptor, ".idata$6");
            s_pgrpIdata5 = PgrpFind(psecImportDescriptor, ".idata$5");
            if (s_pgrpIdata4 == NULL || s_pgrpIdata5 == NULL || s_pgrpIdata6 == NULL) { errInc = ERR(3); return; }
        }
    } else if (psec == psecDelayLoadDescriptor && s_pgrpDidata4 == NULL) {
        s_pgrpDidata4 = PgrpFind(psecDelayLoadDescriptor, ".didat$4");
        s_pgrpDidata5 = PgrpFind(psecDelayLoadDescriptor, ".didat$5");
        s_pgrpDidata6 = PgrpFind(psecDelayLoadDescriptor, ".didat$6");
        s_pgrpDidata7 = PgrpFind(psecDelayLoadDescriptor, ".didat$7");
        s_pgrpDidata8 = PgrpFind(psecDelayLoadDescriptor, ".didat$8");
        if (s_pgrpDidata4 == NULL || s_pgrpDidata5 == NULL || s_pgrpDidata6 == NULL) { errInc = ERR(3); return; }
    }
    if (psec == psecImportDescriptor) {
        if (pgrp != s_pgrpIdata4 && pgrp != s_pgrpIdata5) {
            if (pgrp != s_pgrpIdata6) { errInc = ERR(3); return; }
            FindSlotForPCON(pimage, pcon);
            return;
        }
    } else if (fData && psec == psecImportLike) {
        if (pgrp != s_pgrpIdata5) { errInc = ERR(3); return; }
    } else {
        if (psec != psecDelayLoadDescriptor) { errInc = ERR(3); return; }
        if (pgrp != s_pgrpDidata4 && pgrp != s_pgrpDidata5 && pgrp != s_pgrpDidata6 && pgrp != s_pgrpDidata7
            && pgrp != s_pgrpDidata8) { errInc = ERR(3); return; }
    }
    if (pgrp != s_pgrpIdata6 && pgrp != s_pgrpDidata6 && pgrp != s_pgrpDidata7) {
        // the import tables are laid out end to end: append after the last CON of the group with the same name
        CON** ppcon = &pcon->pgrp->pconHead;
        CON* p = NULL;
        for (;;) {
            p = (p == NULL) ? pcon->pgrp->pconHead : p->pconNext;
            if (p == NULL) { errInc = ERR(3); return; }
            if (wcscmp((const wchar_t*)p->pmod->szName, (const wchar_t*)pcon->pmod->szName) == 0 && pcon->cb <= p->cbPad) {
                pcon->rva = p->rva;
                pcon->ibFile = p->ibFile;
                pcon->pconNext = p;
                p->ibFile += pcon->cb;
                p->rva += pcon->cb;
                p->cb -= pcon->cb;
                p->cbPad -= pcon->cb;
                *ppcon = pcon;
                return;
            }
            ppcon = &p->pconNext;
        }
    }
    FindSlotForPCON(pimage, pcon);
}

// @ 0x0045aaa0
void __stdcall CalcPtrsPMOD(MOD* pmod, MOD* pmodOld, IMAGE* pimage)
{
    pmod->SzComName(szCombinedFilenames, 0x1000);              // names the module in progress for the error path
    unsigned long i = 0;
    for (;;) {
        CON* pcon;
        SEC* psec;
        for (;;) {
            if (pmod->ccon <= i) {
                for (EXTERNAL* pext = pmod->pextDefList; pext != NULL; pext = pext->pextNextDef)
                    if ((pext->flags >> 1) & 1)
                        FindSlotForPCON(pimage, pext->pcon);
                if (!(pmod->plib->flags & 0x10)) {              // a library member: it just gets the next generation id
                    pimage->iModGen++;
                    pmod->pidset = (void*)pimage->iModGen;
                    return;
                }
                MOD* pmodPrev = PmodFindPrevPMOD(pmodOld);
                if (pmodPrev == NULL)
                    pmodOld->plib->pmodHead = pmod;
                else
                    pmodPrev->pmodNext = pmod;
                pmod->pmodNext = pmodOld->pmodNext;
                pmod->plib = pmodOld->plib;
                pmod->pidset = pmodOld->pidset;
                FreePMOD(pimage, pmodOld);
                return;
            }
            pcon = &pmod->rgcon[i];
            i++;
            if ((pcon->flags >> 0xb) & 1)
                continue;
            psec = pcon->pgrp->psec;
            if (psec != psecDebug)
                break;
        }
        bool fData = false;
        if (pimage->wMachine == 0x200 && strcmp(pcon->pgrp->szName, ".idata$5") == 0) {
            fData = true;
            AllocSpaceForImportPCON(pimage, pcon, fData);
        } else if (psec == psecImportDescriptor || psec == psecDelayLoadDescriptor) {
            AllocSpaceForImportPCON(pimage, pcon, false);
        } else {
            AllocStaticThunkSpace(pimage, pcon);
            CON* pconOld = PconFindOldPMOD(pmodOld, pcon);
            if (pconOld == NULL) {
                FindSlotForPCON(pimage, pcon);
            } else {
                DeleteBaseRelocs(pimage->pbrinfo, pconOld->rva, pconOld->cb - pconOld->cbPad);
                g_discardRva.append(pconOld->rva, pconOld->cb);
                if (pconOld->cb < pcon->cb)
                    OverflowInPCON(pcon, pconOld, pimage);
                else
                    GrowPCON(pcon, pconOld);
            }
        }
        if (errInc != 0)
            return;
    }
}

// follow a section's merge chain to its end; a cycle is a fatal error (LNK 0x479)
static SEC* PsecMergeEnd(IMAGE* pimage, const char* szSec)
{
    SEC* psec = pimage->PsecFindNoMerge(NULL, szSec, 0xc0300040, NULL);
    if (psec == NULL)
        return NULL;
    SEC* p = psec;
    while (p->psecNext != NULL) {
        p = p->psecNext;
        if (p == psec)
            Fatal(NULL, 0x479, WszDupUtf8(szSec));
    }
    return p;
}

// @ 0x0045ac70 regs: ebx=pimage
void __stdcall IncrCalcPtrs(IMAGE* pimage)
{
    szPhase = L"IncrCalcPtrs";
    szCombinedFilenames[0] = 0;
    psecBaseReloc = pimage->PsecFindNoFlags(".reloc");
    psecImportDescriptor = PsecMergeEnd(pimage, ".idata");
    psecDelayLoadDescriptor = PsecMergeEnd(pimage, ".didat");
    s_fPdbIncr = (fPdb && fIncrDbFile);
    if (s_fPdbIncr)
        ((Array<RVACB>*)&g_discardRva)->setSize(0x100);
    ((Array<RVACB>*)&g_discardRva)->setSize(0);
    MOD* pmod = s_plibIncr->pmodHead;
    ERRINC err = errInc;
    for (;;) {
        for (;;) {
            errInc = err;
            if (pmod == NULL) {
                s_plibIncr->pmodHead = NULL;
                for (PL* p = s_plLibSearch; p != NULL; p = p->pnext) {
                    MOD* pm = p->pmod;
                    CalcPtrsPMOD(pm, NULL, pimage);
                    if (errInc == 0)
                        DoPass2PMOD(pm, true);
                }
                FreeModList(NULL);
                if (!pimage->fNoRelocs && pimage->cBaseRelocsB < pimage->cBaseRelocs)
                    errInc = ERR(2);
                fNoBaseRelocs = (pimage->pbrinfo == NULL);
                return;
            }
            pmod->flags &= 0xfdff;
            MOD* pmodNext = pmod->pmodNext;
            if (!(pmod->flags & 0x100)) {
                MOD* pmodOld;
                if (pimage->plibCmdLine == NULL)
                    pmodOld = NULL;
                else if (pmod->plib->flags & 0x10)
                    pmodOld = pimage->plibCmdLine->PmodFind(pmod->szName, 0);
                else
                    pmodOld = pimage->plibCmdLine->PmodFind(pmod->szName, 0);
                CalcPtrsPMOD(pmod, pmodOld, pimage);
                if (errInc != 0)
                    return;
                DoPass2PMOD(pmod, true);
                pmod = pmodNext;
                err = ERR(0);
                if (errInc != 0)
                    return;
                continue;
            }
            pmod->flags &= 0xfeff;
            pmod = pmodNext;
            err = errInc;
        }
    }
}

// @ 0x0045ae80 regs: eax=pmod (pimage on the stack)
void __stdcall CollectWeakAndLazyExterns(MOD* pmod, IMAGE* pimage)
{
    for (EXTERNAL* pext = pmod->pextDefList; pext != NULL; pext = pext->pextNextDef) {
        if (!(pext->flags & 0xc0))
            continue;
        if ((pext->isec == (unsigned long)-1 && (pext->flags & 0x20)) || !(pext->fByte1a & 1)) {
            // (inlined AddExtToList(&s_lpextWeak, true, pext))
            if (s_lpextWeak.pchunk == NULL || s_lpextWeak.cMax <= s_lpextWeak.iCur) {
                unsigned long* pchunk = (unsigned long*)HeapAlloc(Heap::hheap, 0, s_lpextWeak.cMax * 4 + 4);
                if (!pchunk)
                    Fatal(NULL, LNK_OUTOFMEMORY);
                pchunk[0] = (unsigned long)s_lpextWeak.pchunk;
                s_lpextWeak.iCur = 0;
                s_lpextWeak.pchunk = pchunk;
            }
            s_lpextWeak.pchunk[1 + s_lpextWeak.iCur] = (unsigned long)pext;
            s_lpextWeak.iCur++;
            s_lpextWeak.cext++;
        } else if (pext->ibThunk != 0) {
            if (s_lpextWeak.pchunk == NULL || s_lpextWeak.cMax <= s_lpextWeak.iCur) {
                unsigned long* pchunk = (unsigned long*)HeapAlloc(Heap::hheap, 0, s_lpextWeak.cMax * 4 + 4);
                if (!pchunk)
                    Fatal(NULL, LNK_OUTOFMEMORY);
                pchunk[0] = (unsigned long)s_lpextWeak.pchunk;
                s_lpextWeak.iCur = 0;
                s_lpextWeak.pchunk = pchunk;
            }
        }
        if (pimage->fReloc310 != 0 && (pext->flags & 0x40)) {
            ALTERNATE_NAME* palt = FindAlternateName(pimage, pimage->pst->pchStrings + ((unsigned long*)pext)[1]);
            if (palt != NULL) {
                bool fNew;
                EXTERNAL* pextAlt = pimage->pst->LookupExternSz(*(const char**)((char*)palt + 4), &fNew, 0);
                AddWeakExtToList(pimage->pst, NULL, pext, pextAlt);
            }
        }
    }
}

// @ 0x0045afe0 regs: edi=pmod: drop pmod from every symbol that lists it as a referencing module
void __stdcall RemoveReferencesPMOD(MOD* pmod)
{
    LPEXT* plpext = pmod->plpext;
    LPEXT_ENUM en(plpext ? plpext : (LPEXT*)NULL);
    if (plpext == NULL)
        en.pchunk = NULL;
    for (;;) {
        EXTERNAL* pext;
        do {
            if (en.pchunk == NULL)
                return;
            pext = en.Next();
        } while (pext == NULL);
        if (!(pext->flags & 0x1000)) {
            pext->plistMods = NULL;
            continue;
        }
        unsigned long* p = (unsigned long*)pext->plistMods;     // chain of 4-slot blocks: [0]=next, [1..4]=MOD*
        if (p == NULL)
            continue;
        bool fDone = false;
        do {
            for (unsigned int i = 0; i < 4; i++) {
                if (p[i + 1] == (unsigned long)pmod) {
                    p[i + 1] = 0;
                    fDone = true;
                    break;
                }
            }
            if (fDone)
                break;
            p = (unsigned long*)p[0];
        } while (p != NULL);
    }
}

// @ 0x0045b070
void __stdcall MarkSymbolsUndefinedPMOD(IMAGE* pimage, MOD* pmod)
{
    EXTERNAL* pext = pmod->pextDefList;
    while (pext != NULL) {
        EXTERNAL* pextNext = pext->pextNextDef;
        if ((pext->flags >> 1) & 1) {                           // common: give its space back
            CON* p = NULL;
            do {
                p = (p == NULL) ? pext->pcon->pgrp->pconHead : p->pconNext;
            } while (p != NULL && p != pext->pcon);
            FreePCONSpace(pext->pcon, NULL, pimage);
            pext->pcon = NULL;
        }
        ST* pst = pimage->pst;
        if (pext->flags & 1) {                                  // defined: return it to the undefined list
            pext->flags &= ~1UL;
            EXTERNAL** ppextTail = pst->ppextTail;
            bool fNoIncr = !fINCR;
            pext->pextNext = NULL;
            pext->pextNextDef = (EXTERNAL*)ppextTail;           // (links itself onto the end of the ST's list)
            *(EXTERNAL**)ppextTail = pext;
            pst->ppextTail = &pext->pextNext;
            if (fNoIncr)
                pext->plistMods = NULL;
        }
        pext->flags &= 0xfffffffa;
        pext->isec = 0;
        pext = pextNext;
    }
    pmod->pextDefList = NULL;
}

// @ 0x0045b130
void __stdcall MarkSymbols(IMAGE* pimage)
{
    LIB* plib = pimage->plibCmdLine;
    MOD* pmod = NULL;
    for (;;) {
        for (;;) {
            if (plib != NULL)
                pmod = (pmod == NULL) ? plib->pmodHead : pmod->pmodNext;
            if (pmod == NULL)
                return;
            CollectWeakAndLazyExterns(pmod, pimage);
            if (ModFileList.carg != 0)
                break;
        }
        ARGUMENT_LIST* parg = ModFileList.pargHead;
        for (unsigned long i = 0; i < ModFileList.carg; i++, parg = parg->pargNext) {
            if (lstrcmpiW(pmod->szName, parg->szName) == 0) {
                MarkSymbolsUndefinedPMOD(pimage, pmod);
                RemoveReferencesPMOD(pmod);
                ((TOCMgr*)NULL)->Remove(pmod);                  // (the image's TOC manager)
                break;
            }
        }
    }
}

// @ 0x0045b1d0 regs: ecx=fCommon esi=pext (flag word on the stack)
ERRINC __stdcall ChckExtSym(const char* szSym, unsigned long cb, unsigned short fl, EXTERNAL* pext, bool fCommon)
{
    if ((fl & 0x30) == 0x20) {
        if (fCommon) {
            pext->flags |= 0x20000;
            return ERR(0);
        }
        pext->flags |= 0x10000;
        if (!(pext->flags & 0x80000))
            return ERR(0);
    } else if (fCommon) {
        pext->flags |= 0x40000;
        return ERR(0);
    }
    MV* pmv = (MV*)HeapAlloc(Heap::hheap, 0, sizeof(MV));
    if (pmv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    pmv->pext = pext;
    pmv->pnext = s_plMoved;
    s_plMoved = pmv;
    return ERR(0);
}

// @ 0x0045b250 regs: eax=pmod ecx=pimage
void __stdcall IncrAllocCommonPMOD(MOD* pmod, IMAGE* pimage)
{
    for (EXTERNAL* pext = pmod->pextDefList; pext != NULL; pext = pext->pextNextDef) {
        if ((pext->flags >> 1) & 1) {
            AllocateCommonPEXT(pimage, pext);
            MV* pmv = (MV*)HeapAlloc(Heap::hheap, 0, sizeof(MV));
            if (pmv == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
            pmv->pext = pext;
            pmv->pnext = s_plMoved;
            s_plMoved = pmv;
        }
    }
}

// @ 0x0045b2b0 regs: ecx=pimage edi
void __stdcall IncrAllocateCommon(IMAGE* pimage)
{
    for (MOD* pmod = s_plibIncr->pmodHead; pmod != NULL; pmod = pmod->pmodNext)
        IncrAllocCommonPMOD(pmod, pimage);
    for (PL* p = s_plLibSearch; p != NULL; p = p->pnext)
        IncrAllocCommonPMOD(p->pmod, pimage);
}

// @ 0x0045b300
void __stdcall CollectIDL(IMAGE* pimage)
{
    for (LIB* plib = pimage->plibHead; plib != NULL; plib = plib->plibNext) {
        for (MOD* pmod = plib->pmodHead; pmod != NULL; pmod = pmod->pmodNext) {
            if (!pmod->fb0)
                continue;
            if ((pmod->plib->flags & 0x10) && ModFileList.carg != 0 && PargInList(&ModFileList, pmod->szName) != NULL)
                continue;                                       // being rebuilt: its IDL comes from the new object
            void* pobj = pmod->pobj;
            void* penum = NULL;
            if (((long (__stdcall*)(void*, void**))VSLOT(pobj, 9))(pobj, &penum) < 0)
                pmod->Fatal(0x4d4);
            void* psec = NULL;
            unsigned long cFetched;
            for (;;) {
                if (psec != NULL) {
                    ((unsigned long (__stdcall*)(void*))VSLOT(psec, 2))(psec);          // Release
                    psec = NULL;
                }
                if (((long (__stdcall*)(void*, unsigned long, void**, unsigned long*))VSLOT(penum, 3))(penum, 1, &psec, &cFetched) < 0)
                    break;
                unsigned long fl;
                if (((long (__stdcall*)(void*, unsigned long*))VSLOT(psec, 4))(psec, &fl) < 0)
                    pmod->Fatal(0x4d4);
                if (fl & 0x200) {                               // IMAGE_SCN_LNK_INFO-style section: look for ".idlsym"
                    char* szName;
                    if (((long (__stdcall*)(void*, void*))VSLOT(psec, 14))(psec, &fl) < 0
                        || ((long (__stdcall*)(void*, char**))VSLOT(psec, 3))(psec, &szName) < 0)
                        pmod->Fatal(0x4d4);
                    if (memcmp(szName, ".idlsym", 8) == 0) {
                        IObjectContrib* pcontrib;
                        if (((long (__stdcall*)(void*, IObjectContrib**))VSLOT(psec, 3))(psec, &pcontrib) < 0)
                            pmod->Fatal(0x4d4);
                        SaveIDLSymSection(pcontrib, (unsigned long)pobj);
                    }
                }
            }
            ((unsigned long (__stdcall*)(void*))VSLOT(pobj, 5))(pobj);                  // Release
            if (penum != NULL)
                ((unsigned long (__stdcall*)(void*))VSLOT(penum, 2))(penum);
        }
    }
}

// @ 0x0045b5c0 regs: eax=this
void IMAGE::IncrPass1(void)
{
    psecDebug = PsecFindNoFlags(".debug");
    pgrpCvSymbols = PgrpFind(psecDebug, ".debug$S");
    pgrpCvTypes = PgrpFind(psecDebug, ".debug$T");
    pgrpCvPTypes = PgrpFind(psecDebug, ".debug$P");
    pgrpFpoData = PgrpFind(psecDebug, ".debug$F");
    psecException = PsecFindNoFlags(".pdata");
    psecXdata = PsecFindNoFlags(".xdata");
    s_plibIncr = PlibNew(L"inc_lib", 0);
    s_plibIncr->flags |= 0x14;
    this->cBaseRelocs = 0;
    bool fRes = false;
    ARGUMENT_LIST* parg = ModFileList.pargHead;
    for (unsigned long i = 0; i < ModFileList.carg; i++, parg = parg->pargNext) {
        bool fIsRes = false;
        for (unsigned long j = 0; j < g_rgResFiles.c; j++) {
            if (lstrcmpiW(g_rgResFiles.rg[j]->szName, parg->szName) == 0) {
                fRes = true;
                fIsRes = true;
                break;
            }
        }
        if (fIsRes)
            continue;
        Pass1Arg(parg, s_plibIncr, false);
        if (errInc != 0)
            return;
    }
    bool fIdl = s_fResObjs;
    if (s_fResObjs) {
        CollectIDL(this);
        if (MergeIDL(*(Array<void*>*)((char*)&g_IDLStuff + 0x4c), *(Array<int>*)&g_IDLStuff, true, (const unsigned short*)szPdbFilename))
            InvokeMIDL(this->fb3c1, this->wMachine);
        else
            fIdl = false;
    }
    if (fRes || fIdl) {
        s_fResMerged = true;
        ProcessResFiles(this, s_plibIncr, fIdl);
    }
    szCombinedFilenames[0] = 0;
}

// @ 0x0045b770 regs: ecx=pext (pst, pdw on the stack): true when only .mod-file objects reference pext
bool __stdcall FRefByModFilesOnly(EXTERNAL* pext, ST* pst, unsigned long* pdw)
{
    if (pext->plistMods != NULL) {
        ENM_MOD_EXT enm;
        InitEnmModExt(&enm, pext);
        while (FNextEnmModExt(&enm)) {
            MOD* pmod = enm.pmod;
            if (pmod == NULL)
                continue;
            if (pmod->plib->flags & 0x10)
                return false;                                   // referenced from a command-line object
            if (PargInList(&ModFileList, pmod->szName) == NULL) {
                DoPass2PMOD(pmod, false);
                s_cbDiscarded += pmod->cbCode;
            }
        }
    }
    return true;
}

// @ 0x0045b840 regs: none
void __stdcall CheckIfMovedDataRefByModFiles(ST* pst, unsigned long* pdw)
{
    for (MV* p = s_plMoved; p != NULL; p = p->pnext) {
        EXTERNAL* pext = p->pext;
        if (pext->rva == pext->pcon->rva + pext->ibValue)
            continue;
        if (!FRefByModFilesOnly(pext, pst, pdw)) {
            errInc = ERR(7);
            return;
        }
    }
}

// @ 0x0045b880
void __stdcall ReleaseMovedDataRefList(void)
{
    MV* p = s_plMoved;
    while (p != NULL) {
        MV* pnext = p->pnext;
        HeapFree(Heap::hheap, 0, p);
        s_plMoved = pnext;
        p = pnext;
    }
    s_plMoved = NULL;
}

// @ 0x0045b8b0 regs: eax=pimage: rewrite the debug directory's timestamp
void __stdcall UpdateDebugDir(IMAGE* pimage)
{
    if (pimage->ibDebugDir != 0)
        WriteAt(pimage->ibDebugDir, &pimage->tsDebug, 4);
}

// @ 0x0045b980 regs: none
void __stdcall UpdateImgHdrsAndComment(IMAGE* pimage, bool fFlag)
{
    __time64_t t;
    _tzset();
    _time64(&t);
    pimage->tsImage = (unsigned long)t;
    if (OAStub & 1) {                                           // rewrite the DOS header and the PE time stamp
        WriteAt(0, pimage->pbHeader, pimage->cbHeader);
        WriteAt(0x3c, &pimage->tsStamp, 4);
    }
    if (pextGp != NULL)
        pimage->rvaGpHdr = pextGp->rva;
    bool fNew;
    ELEMENT* pel = PelementLookup_HT(NULL, pimage->pst->pht, false, NULL, &fNew);      // (the entry point symbol)
    pimage->rvaEntry = 0;
    pimage->cbHdrExtra = 0;
    if (pel != NULL && pel->pv != NULL) {
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        if ((pext->flags & 1) && pext->pcon != NULL) {
            for (CON* pcon = pext->pcon; pcon != NULL; pcon = pcon->pconChain) {
                if (!(pcon->flags & 0x4000)) {
                    pimage->rvaEntry = pext->rva;
                    if (pimage->wMachine == 0x200)
                        pimage->cbHdrExtra = 0x60;
                    else if (pimage->wMachine == 0x14c)
                        pimage->cbHdrExtra = 0x40;
                    else
                        pimage->cbHdrExtra = (pimage->fb3c1 ? 0x28 : 0) + 0x48;
                    break;
                }
            }
        }
    }
    if (pimage->fb3c3 && g_fSEHEmpty)
        pimage->wDllChars |= 0x400;
    else
        pimage->wDllChars &= 0xfbff;
    SetDefaultDynamicBase(pimage);
    SetDefaultNXCompat(pimage);
    SetDefaultTSAware(pimage);
    (pimage->*WriteHeader)(FileWriteHandle);
}

// @ 0x0045bc40 regs: eax=this: re-establish the object-file interfaces of every module read from the incremental database
void IMAGE::IncrInit(void)
{
    for (LIB* plib = this->plibHead; plib != NULL; plib = plib->plibNext) {
        for (MOD* pmod = plib->pmodHead; pmod != NULL; pmod = pmod->pmodNext) {
            if (pmod->FImport()) {
                CObjFileBase* pobj = pmod->pobj ? (CObjFileBase*)((char*)pmod->pobj - 4) : NULL;
                if (pobj == NULL) {
                    pmod->pobj = NULL;
                } else {
                    new (pobj) CObjFileT<IMAGE_FILE>;
                    if (pobj->pcontrib != NULL)
                        new (pobj->pcontrib) CCoffContrib;
                    new (pobj) CImportObject;
                    pmod->pobj = (IObjFile2*)(ICOFFObj*)pobj;
                }
            } else if (pmod->fc0 == 0) {
                CObjFileBase* pobj = (CObjFileBase*)pmod->pobj;
                if (!pobj->fEx)
                    new (pobj) CObjFileT<IMAGE_FILE>;
                else
                    new (pobj) CObjFileT<IMAGE_FILE_EX>;
                if (pobj->pcontrib != NULL)
                    new (pobj->pcontrib) CCoffContrib;
                pmod->pobj = (IObjFile2*)pobj;
            } else {
                CObjFileBase* pobj = pmod->pobj ? (CObjFileBase*)((char*)pmod->pobj - 4) : NULL;
                if (!pobj->fEx)
                    new (pobj) CObjFileT<IMAGE_FILE>;
                else
                    new (pobj) CObjFileT<IMAGE_FILE_EX>;
                if (pobj->pcontrib != NULL)
                    new (pobj->pcontrib) CCoffContrib;
                pmod->pobj = (IObjFile2*)(ICOFFObj*)pobj;
            }
        }
    }
}

static EXPINFO s_expinfo;       // the previous build's export info (read from the .ilk; passed in a register)

// @ 0x0045bd60
int __stdcall IncrBuildImage(IMAGE** ppimage, unsigned long* pdw)
{
    IMAGE* pimage = *ppimage;
    const unsigned short* szPhaseSaved = szPhase;
    szPhase = L"IncrBuildImage";
    pimage->IncrInit();
    if (FExpFileChanged(&s_expinfo)) {
        errInc = ERR(0xb);
        if (fTest)
            PostNote((const unsigned short*)0x1775, 0);
        szPhase = szPhaseSaved;
        return CleanUp(ppimage, pdw);
    }
    bool fNewArg, fAdded, fLibMod, fResChanged;
    InitModFileList(pimage, &fNewArg, &fAdded, &fLibMod, &fResChanged, &FilenameArguments, false);
    if (!pimage->fResOnly) {
        bool fAnyRes = false;
        s_fResObjs = false;
        ARGUMENT_LIST* parg = FilenameArguments.pargHead;
        for (unsigned long i = 0; i < FilenameArguments.carg; i++, parg = parg->pargNext) {
            if ((parg->flags & 0x1000) && (parg->flags & 0x40)) {
                if (fTest)
                    PostNote((const unsigned short*)0x178f, 0);
                fAnyRes = true;
                s_fResObjs = true;
            }
        }
        fResChanged |= fAnyRes;
    }
    if (fResChanged) {                                          // every .res file is reprocessed
        for (unsigned long i = 0; i < g_rgResFiles.c; i++) {
            ARGUMENT_LIST* pargRes = g_rgResFiles.rg[i];
            if (!(pargRes->flags & 0x40))
                g_rgResFiles.rg[i] = AddToModList(pargRes, pargRes->flags | 0x400);
        }
    }
    JmpTblMgr::SetMachine(pimage->wMachine);
    if (fCtrlCSignal)
        BadExitCleanup();
    // open the output file for writing (mapped when possible)
    const unsigned short* szOut = OutFilename;
    bool fNewFi = false;
    FI* pfi = PfiClosedCached(OutFilename);
    if (pfi == NULL) {
        pfi = PfiAlloc();
        fNewFi = true;
        if (szOut == NULL) {
            pfi->szFileName = NULL;
        } else {
            size_t cb = (wcslen(szOut) + 1) * 2;
            void* pv = HeapAlloc(Heap::hheap, 0, cb);
            if (!pv)
                Fatal(NULL, LNK_OUTOFMEMORY);
            memcpy(pv, szOut, cb);
            pfi->szFileName = (const wchar_t*)pv;
        }
        pfi->f08 = 0; pfi->f10 = 0; pfi->f14 = 0; pfi->cbMapView = 0; pfi->ibCur = 0; pfi->fNoFatal = 0;
        pfi->flags = 3;
    }
    unsigned long dwErr;
    if (!fNewFi && !(pfi->flags & 8)) {
        BufferedIOInit();
        BufferedOpen(NULL, fNewFi, 0, false);
    } else {
        int fd = MappedOpen(pfi, (long)&szOut, false, &dwErr, 0);
        if (fd == -1 && (fNewFi || !(pfi->flags & 8))) {
            BufferedIOInit();
            BufferedOpen(NULL, fNewFi, 0, false);
        }
    }
    FileWriteHandle = pfi->f08;
    fOpenedOutFilename = true;
    if (ModFileList.carg == 0) {                                // nothing changed: just refresh the headers
        if (fPdb && pimage->ppdb != NULL)
            DBG_StripPDB(NULL, NULL);
        UpdateImgHdrsAndComment(pimage, false);
        WriteManifest(pimage);
        errInc = ERR(0x13);
        szPhase = szPhaseSaved;
        return CleanUp(ppimage, pdw);
    }
    unsigned short idNote;
    if (!fLibMod) {
        if (fNewArg) { errInc = ERR(0xc); idNote = 0x1778; }
        else if (fAdded) { errInc = ERR(0xd); idNote = 0x1779; }
        else {
            FilenameArguments.pargHead = ModFileList.pargHead;
            FilenameArguments.pargTail = ModFileList.pargTail;
            FilenameArguments.carg = ModFileList.carg;
            MarkSymbols(pimage);
            szPhase = L"IncrBuildImage_Pass1";
            pimage->IncrPass1();
            if (errInc == 0) {
                if (pimage->wMachine == 0x200) {
                    pextGp = pimage->pst->SearchExternSz("_gp");
                    if (pextGp != NULL)
                        psecGpData = pimage->PsecNew(NULL, ".sdata", 0);
                }
                ResolveExistingWeakAndLazyExterns(pimage);
                if (errInc == 0) {
                    ProcessUndefinedExternals(pimage);
                    if (errInc == 0x1a) {
                        errInc = ERR(0);
                        pimage->ResolveExternalsInLibs(false, false);
                        if (errInc != 0 && errInc != 0x1a)
                            goto Finish;
                    }
                    ResolveWeakExterns(pimage);
                    if (errInc != 0)
                        goto FinishCleanup;
                    InitSEHImage(pimage);
                    pimage->pst->PrintUndefinedExternals(false);
                    if (UndefinedSymbols != 0 && (!(pimage->fb18c & 1) || (pextEntry != NULL && !(pextEntry->flags & 1))))
                        Fatal(OutFilename, 0x460, UndefinedSymbols);
                    if (errInc != 0)
                        goto Finish;
                    if (pimage->fMap) {
                        if (szInfoFilename == NULL)
                            szInfoFilename = SzModifyFilename(NULL, NULL);
                        InfoOpen(NULL);
                    }
                    WriteManifest(pimage);
                    IncrAllocateCommon(pimage);
                    szPhase = L"CheckForUnrefLibMods";
                    szCombinedFilenames[0] = 0;
                    MarkAllRefPMODs(pimage);
                    if (AnyUnrefLibMods(pimage)) {
                        errInc = ERR(0x11);
                        goto FinishCleanup;
                    }
                    CheckForMultDefns(pimage, NULL);
                    if (errInc != 0)
                        goto Done;
                    UpdateSXdata(pimage);
                    if (errInc == 0) {
                        if (fMultipleDefinitions)
                            Fatal(OutFilename, 0x491);
                        szCombinedFilenames[0] = 0;
                        unsigned long cbJmp = pimage->pjmptbl->cpcon * pimage->pjmptbl->cthunkMax;
                        szPhase = L"IncrBuildImage_CalcPtrs";
                        IncrCalcPtrs(pimage);
                        if (errInc == 0) {
                            ((PdataMgr*)NULL)->FInitIncr();
                            if (pextGp != NULL) {
                                CalculateGpRange(pimage);
                                unsigned short m = pimage->wMachine;
                                if (m == 0x1c0 || m == 0x1a6 || m == 0x1c2)
                                    pextGp->ibValue = rvaGp;
                                else
                                    pextGp->ibValue = rvaGp + 0x8000;
                                pextGp->rva = pextGp->ibValue;
                            }
                            if (fPdb) {                         // force pass 2 of the modules that need it
                                ENM_LIB enl; enl.pfnNext = FNextEnmLib; enl.pfnEnd = EndEnmCon; enl.plibNext = pimage->plibHead; enl.i = 0;
                                while (FNextEnmLib(&enl)) {
                                    ENM_MOD enm; enm.pfnNext = FNextEnmMod; enm.pfnEnd = EndEnmCon; enm.plib = enl.plib; enm.i = 0;
                                    while (FNextEnmMod(&enm))
                                        if ((enm.pmod->flags >> 0xc) & 1)
                                            ForceDoPass2PMOD(enm.pmod, false);
                                }
                            }
                            CheckIfMovedDataRefByModFiles(NULL, NULL);
                            if (errInc != 0)
                                goto FinishCleanup;
                            UpdateSEHSymbols(pimage);
                            if (!pimage->fNoRelocs) {
                                if (cbJmp != 0) {
                                    int cOld = pimage->cBaseRelocsB;
                                    DeleteBaseRelocs(pimage->pbrinfo, psecException->rva, cbJmp);
                                    s_cbDiscarded += pimage->cBaseRelocsB - cOld;
                                }
                                pimage->cBaseRelocs += s_cbDiscarded;
                                pbrCur = PvAlloc<BASE_RELOC>(pimage->cBaseRelocs);
                                pbrEnd = (BASE_RELOC*)((char*)pbrCur + pimage->cBaseRelocs * 0xc);
                                rgbr = pbrCur;
                            }
                            FPOInit(0);
                            ticCounter.LapTime(L"IncrPass2", NULL);
                            szPhase = L"IncrBuildImage_Pass2";
                            if (pimage->wMachine == 0x200) {
                                unsigned long cbTbl = pimage->pjmptblB->cthunkMax * pimage->pjmptblB->rgpcon[0]->cb;
                                unsigned long cbCon = pimage->pconJmpTbl->cb;
                                if (cbCon <= cbTbl && cbTbl - cbCon != 0) {
                                    errInc = ERR(0x18);
                                    goto FinishCleanup;
                                }
                                bool fErr = errInc != 0;
                                pimage->pconJmpTbl->cbPad = cbCon - cbTbl;
                                if (fErr)
                                    goto FinishCleanup;
                                pimage->CalcShortSection();
                            }
                            if (fPdb)
                                DBG_OpenPDB(pimage, NULL);
                            pimage->Pass2((CON*)pimage, NULL);
                            if (errInc == 0) {
                                if (fPdb) {
                                    DBG_CommitPDB();
                                    DBG_ClosePDB(NULL);
                                }
                                ReleaseMovedDataRefList();
                                UpdateDebugDir(pimage);
                                if (pimage->pjmptbl->cthunkMax != 0)
                                    pimage->cbJmpTbls = pimage->pjmptbl->cpcon * pimage->pjmptbl->cthunkMax;
                                szCombinedFilenames[0] = 0;
                                szPhase = L"IncrBuildImage_EmitRelocations";
                                if (!pimage->fNoRelocs)
                                    pimage->EmitRelocations();
                                if (pimage->wMachine == 0x200)
                                    Ia64EmitThunks(pimage);
                                if (errInc == 0) {
                                    szPhase = L"IncrBuildImage_UpdateImgHdrsAndComment";
                                    UpdateImgHdrsAndComment(pimage, false);
                                    if (pimage->fMap)
                                        EmitMap(pimage, NULL);
                                    int r = CleanUp(ppimage, pdw);
                                    ticCounter.LapTime(L"IncrPass2", NULL);
                                    ticCounter.~CTickCount();
                                    return r;
                                }
                            } else if (fPdb) {
                                DBG_ClosePDB(NULL);
                            }
                            goto Done;
                        }
                    }
                    goto Finish;
                }
                goto Done;
            }
            goto FinishCleanup;
        }
    } else {
        if (fNewArg) { errInc = ERR(0xc); idNote = 0x1778; }
        else if (fAdded) { errInc = ERR(0xd); idNote = 0x1779; }
        else { errInc = ERR(0x10); idNote = 0x177a; }
    }
    if (fTest)
        PostNote((const unsigned short*)idNote, 0);
Done:
    szPhase = szPhaseSaved;
    return CleanUp(ppimage, pdw);
FinishCleanup:
    szPhase = szPhaseSaved;
    return CleanUp(ppimage, pdw);
Finish:
    szPhase = szPhaseSaved;
    return CleanUp(ppimage, pdw);
}

// @ 0x0045c5d0 regs: edi=ppimage (pdw on the stack): shut down after a build; the error code says what to report
int __stdcall CleanUp(IMAGE** ppimage, unsigned long* pdw)
{
    szPhase = L"CleanUp";
    unsigned int idNote = 0;
    bool fCloseOut = false;
    switch ((int)errInc) {
    case 0:
    case 0x13:
        FileClose(FileWriteHandle, true);
        FileWriteHandle = 0;
        SaveImage(*ppimage, pdw);
        return 0;
    case 1:     idNote = 0x1780; break;
    case 2: case 0xf:   idNote = 0x177d; break;
    case 3: case 0xe: case 0x16: case 0x17: case 0x18:
        idNote = 0x177d; fCloseOut = true; break;
    case 4:     idNote = 0x1789; break;
    case 5:     idNote = 0x177f; break;
    case 6: case 0xb: case 0xc: case 0xd: case 0x10: case 0x12:
        break;
    case 7:     idNote = 0x177e; fCloseOut = true; break;
    case 8:     idNote = 0x178a; fCloseOut = true; break;
    case 9:     idNote = 0x1791; break;
    case 10:    idNote = 0x1783; break;
    case 0x11:  idNote = 0x1781; break;
    case 0x14:  fCloseOut = true; break;
    case 0x15:  idNote = 0x177b; fCloseOut = true; break;
    case 0x19:  idNote = 0x177c; fCloseOut = true; break;
    case 0x1a: case 0x1b:
        idNote = 0x177e; break;
    default:
        return -1;
    }
    if (idNote != 0 && fTest)
        PostNote((const unsigned short*)idNote, 0);
    if (fCloseOut && FileWriteHandle != 0) {
        FileClose(FileWriteHandle, true);
        FileWriteHandle = 0;
    }
    const wchar_t* szCmd = (*ppimage)->szCmdLine;
    fIncrDbFile = false;
    if (szCmd != NULL && (*ppimage)->fHaveCmdLine) {            // keep the command line for the next build's comparison
        size_t cch = wcslen(szCmd) + 1;
        g_szIncrCmdLine = (unsigned short*)calloc(1, cch * 2);
        if (g_szIncrCmdLine == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        wcscpy_s((wchar_t*)g_szIncrCmdLine, cch, szCmd);
    }
    FreeHeap();
    *ppimage = NULL;
    _wremove(szIncrDbFilename);
    OnExitCleanup();
    if (InfoStream != NULL && InfoStream != stdout) {
        fclose(InfoStream);
        InfoStream = NULL;
    }
    if (ModFileList.carg != 0)
        FreeArgumentList(&ModFileList);
    return -1;
}

// @ 0x0045c850 regs: eax=pgrp?, edi=pexpinfo (sz on the stack): record what the build exports
void __stdcall SaveExportInfo(const unsigned short* szDef, EXPINFO* pexp)
{
    if (pgrpExport->pconHead != NULL) {
        CON* pcon = pgrpExport->pconHead;
        MOD* pmod = pcon->pmod;
        pexp->szDef = pmod->szName;
        pexp->ftDefLow = *(unsigned long*)((char*)pmod + 0x58);
        pexp->ftDefHigh = *(unsigned long*)((char*)pmod + 0x5c);
        return;
    }
    if (szDef != NULL) {
        const wchar_t* szCopy = Strdup((const wchar_t*)szDef);
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (!GetFileAttributesExW(szCopy, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, szCopy);
        pexp->szDef = szCopy;
        pexp->ftDefLow = fad.ftLastWriteTime.dwLowDateTime;
        pexp->ftDefHigh = fad.ftLastWriteTime.dwHighDateTime;
    }
    if (ExportSwitches.carg != 0) {
        ARGUMENT_LIST* parg = ExportSwitches.pargHead;
        for (unsigned long i = 0; i < ExportSwitches.carg; i++, parg = parg->pargNext)
            if (parg->szOrig == NULL)
                AddArgToListOnHeap((NAME_LIST*)&pexp->plistSwitches, parg);
    }
}

// @ 0x0045c900 regs: eax=pexp (fFlag on the stack)
bool __stdcall FExportsChanged(EXPINFO* pexp, bool fFlag)
{
    if (pexp->plistSwitches == NULL && pexp->szDef != NULL) {
        if (DefFilename != NULL)
            Warning((const unsigned short*)0xfd4, (unsigned int)DefFilename);
        if (ExportSwitches.carg != 0)
            Warning((const unsigned short*)0xfed, (unsigned int)pexp->szDef);
        return false;
    }
    unsigned long c = pexp->cSwitches;
    ARGUMENT_LIST* parg = (ARGUMENT_LIST*)pexp->plistSwitches;
    int cFound = 0;
    for (unsigned long i = 0; i < c; i++) {
        if (parg->szOrig == NULL) {
            cFound++;
            if (!FArgOnList((NAME_LIST*)parg, NULL))
                return true;
        }
        parg = parg->pargNext;
    }
    return cFound != (int)ExportSwitches.carg;
}

// @ 0x0045c9b0 regs: esi=pexp
bool __stdcall FExpFileChanged(EXPINFO* pexp)
{
    wchar_t szDrive[4], szDir[256], szFname[256], szLib[256], szExt[256];
    WIN32_FILE_ATTRIBUTE_DATA fad;
    MOD* pmodExp = pexp->pmodExp;
    if (pmodExp == NULL && pexp->szDef != NULL) {
        ARGUMENT_LIST* parg = PargFindSz(pexp->szDef, NULL);
        if (parg == NULL || pexp->ftDefLow != parg->ftLow || pexp->ftDefHigh != parg->ftHigh)
            return true;
    } else {
        if (pmodExp != NULL) {
            const wchar_t* szExp = pmodExp->szName;
            if (lstrcmpiW(szExp, szExp) != 0 || !GetFileAttributesExW(szExp, GetFileExInfoStandard, &fad)
                || fad.ftLastWriteTime.dwLowDateTime != *(unsigned long*)((char*)pmodExp + 0x58)
                || fad.ftLastWriteTime.dwHighDateTime != *(unsigned long*)((char*)pmodExp + 0x5c))
                return true;
            const wchar_t* szImplib = ImplibFilename;
            if (szImplib == NULL) {
                _wsplitpath_s(OutFilename, szDrive, 3, szDir, 0x100, szFname, 0x100, szExt, 0x100);
                _wmakepath_s(szLib, 0x100, szDrive, szDir, szFname, L".lib");
                szImplib = szLib;
            }
            const wchar_t* szOld = pexp->szImplib;
            if (lstrcmpiW(szOld, szImplib) != 0 || !GetFileAttributesExW(szOld, GetFileExInfoStandard, &fad)
                || fad.ftLastWriteTime.dwLowDateTime != pexp->ftLibLow || fad.ftLastWriteTime.dwHighDateTime != pexp->ftLibHigh)
                return true;
        }
        if (pmodExp == NULL || pexp->szDef == NULL)
            return false;
        if (DefFilename == NULL || lstrcmpiW(pexp->szDef, DefFilename) != 0)
            return true;
        if (!GetFileAttributesExW(pexp->szDef, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, pexp->szDef);
        if (fad.ftLastWriteTime.dwLowDateTime != pexp->ftDefLow || fad.ftLastWriteTime.dwHighDateTime != pexp->ftDefHigh)
            return true;
    }
    return false;
}

// @ 0x0045cbc0 regs: ecx=pfpoi (the rest are on the stack): hand the FPO records to the PDB
void __stdcall WriteFpoRecordsToPdb(FPOI* pfpoi)
{
    unsigned long cb = pfpoi->cb;
    void* pdbi = ((void* (__stdcall*)(void*))VSLOT(g_pdbDbi, 1))(g_pdbDbi);
    unsigned char* pbRecs = (unsigned char*)HeapAlloc(Heap::hheap, 0, cb << 4);
    if (pbRecs == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    if (fIncrDbFile) {
        // read the old records back from the PDB; on failure append the section header instead
        int ok = ((int (__stdcall*)(void*, void*))VSLOT(g_pdbDbi, 4))(pdbi, pbRecs);
        if (ok == 0)
            DBG_AppendSectionHdr(0, (const _IMAGE_SECTION_HEADER*)pbRecs);
    }
    pfpoi->pv = pbRecs;
    if (!FPOUpdate(pfpoi)) {
        if (!fIncrDbFile)
            Fatal(NULL, 1000, _ReturnAddress());
        errInc = ERR(0xe);
        HeapFree(Heap::hheap, 0, pbRecs);
        return;
    }
    DBG_ClearFpo();
    unsigned long cbWritten = pfpoi->a;
    if (((int (__stdcall*)(void*))VSLOT(g_pdbDbi, 7))(pbRecs) == 0)
        DBG_AppendSectionHdr(cbWritten, (const _IMAGE_SECTION_HEADER*)pbRecs);
    HeapFree(Heap::hheap, 0, pbRecs);
}

// ---- directives check for an incremental link: did a module's linker directives change? ----
static Array<unsigned short*> s_rgszDirNew(0);      // function-local statics in the original (flag word 0x4b3de0 bits 0/1)
static Array<unsigned short*> s_rgszDirOld(0);
static Array<unsigned long> s_rgPtrNew;
static Array<unsigned long> s_rgPtrOld;

// @ 0x0045cca0
bool __stdcall FVerifyDirectivesPMOD(IMAGE* pimage, MOD* pmod, NAME_LIST* plist)
{
    if ((pmod->plib->flags & 0x10) == 0)
        return errInc == 0;
    // the module of the previous build with the same name
    MOD* pmodOld = pimage->plibCmdLine->pmodHead;
    for (; pmodOld != NULL; pmodOld = pmodOld->pmodNext)
        if (lstrcmpiW(pmod->szName, pmodOld->szName) == 0)
            break;
    pmod->f84 = pmodOld->f84;
    pmod->f88 = pmodOld->f88;
    pmod->f8c = pmodOld->f8c;
    if (plist->carg == pmod->f8c) {
        if ((unsigned int)(pmod->f8c * 2) < 0x20000001) {
            s_rgPtrNew.setSize(pmod->f8c * 2);
            s_rgPtrOld.setSize(pmod->f8c * 2);
        }
        s_rgPtrNew.setSize(0);
        s_rgPtrOld.setSize(0);
        ARGUMENT_LIST* pargNew = plist->pargHead;
        const unsigned long* pOld = (const unsigned long*)pmod->f84;
        bool fOk = true;
        for (; pOld != NULL && pargNew != NULL; pargNew = pargNew->pargNext) {
            LSL** ppl; static Array<LSL**> arrLsl(0);
            const wchar_t* szNew = (const wchar_t*)pimage->pstrtab->tbl.szFind((const unsigned short*)pargNew->szName, ppl, arrLsl);
            if (szNew == NULL || *(const wchar_t**)pOld == NULL) { fOk = false; break; }
            unsigned long vNew = (unsigned long)szNew;
            if (wcschr(szNew, L'=') != NULL)
                s_rgPtrNew.append(vNew);
            else
                s_rgPtrNew.append(vNew);
            unsigned long vOld = *(const unsigned long*)pOld;
            s_rgPtrOld.append(vOld);
            pOld = (const unsigned long*)pOld[1];
        }
        if (fOk && pOld == NULL) {
            unsigned long c = s_rgPtrNew.c;
            bool fSame = true;
            for (unsigned long i = 1; i < c; i += 2)
                if (s_rgPtrNew.rg[i - 1] != s_rgPtrNew.rg[i]) { fSame = false; break; }
            if (fSame) {
                qsort(s_rgPtrOld.rg, s_rgPtrOld.c, 4, cmpPcontribPcontrib);
                for (unsigned long i = 1; i < s_rgPtrOld.c; i += 2)
                    if (s_rgPtrOld.rg[i - 1] != s_rgPtrOld.rg[i]) { fSame = false; break; }
                if (fSame) {
                    pmod->f90 = pmodOld->f90;
                    return true;
                }
            }
        }
    }
    errInc = ERR(10);
    return false;
}

// @ 0x0045cfc0 regs: eax=pimage ecx=pcon (sz on the stack)
void __stdcall MarkExtern_FuncFixup(const char* sz, IMAGE* pimage, CON* pcon)
{
    bool fNew;
    ELEMENT* pel = PelementLookup_HT(sz, pimage->pst->pht, true, pcon, &fNew);
    EXTERNAL* pext = pel ? (EXTERNAL*)pel->pv : NULL;
    if (pext->pcon->pmod != pcon->pmod)
        pext->flags |= 0x80000;
}

static void AddToWalkList(MOD* pmod)
{
    for (PW* p = s_plWalk; p != NULL; p = p->pnext)
        if (p->pmod == pmod)
            return;
    PW* pnew = (PW*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(PW));
    if (pnew == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    pnew->pmod = pmod;
    pnew->pnext = s_plWalk;
    s_plWalk = pnew;
}

// @ 0x0045d000 regs: eax=pimage ecx=pext
void __stdcall WalkRefPext(EXTERNAL* pext, IMAGE* pimage)
{
    if (pext == NULL || (pext->flags & 0x100))
        return;
    MOD* pmod;
    if (pext->isec == (unsigned long)-1 || pext->pcon == NULL) {
        unsigned long* p = (unsigned long*)pimage->plistMovedB;
        if (p == NULL)
            return;
        while ((EXTERNAL*)p[0] != pext) {
            p = (unsigned long*)p[2];
            if (p == NULL)
                return;
        }
        pmod = (MOD*)p[1];
        if (pmod == NULL)
            return;
    } else {
        pmod = pext->pcon->pmod;
    }
    if ((pmod->flags >> 0xb) & 1) {                             // moved to the second list
        unsigned long* p = (unsigned long*)pimage->plistMovedA;
        if (p == NULL)
            return;
        while ((EXTERNAL*)p[0] != pext) {
            p = (unsigned long*)p[2];
            if (p == NULL)
                return;
        }
        pmod = (MOD*)p[1];
        if (pmod == NULL)
            return;
    }
    if (!((pmod->flags >> 3) & 1))
        AddToWalkList(pmod);
}

// @ 0x0045d0a0
void __stdcall WalkRefListPMOD(MOD* pmod, IMAGE* pimage)
{
    pmod->flags |= 8;
    if (pmod->plpext != NULL) {
        LPEXT_ENUM en(pmod->plpext);
        while (en.pchunk != NULL)
            WalkRefPext(en.Next(), pimage);
    }
    for (unsigned long* p = (unsigned long*)pmod->f90; p != NULL; p = (unsigned long*)p[1])
        WalkRefPext((EXTERNAL*)p[0], pimage);
}

// @ 0x0045d140
void __stdcall MarkAllRefPMODs(IMAGE* pimage)
{
    // every module of the previous build's object list is a root...
    for (MOD* pmod = s_plibIncr ? s_plibIncr->pmodHead : NULL; pmod != NULL; pmod = pmod->pmodNext)
        AddToWalkList(pmod);
    // ...and so is every command-line object (even one that is being rebuilt)
    for (MOD* pmod = pimage->plibCmdLine ? pimage->plibCmdLine->pmodHead : NULL; pmod != NULL; pmod = pmod->pmodNext) {
        if (PargInList(&ModFileList, pmod->szName) == NULL)
            AddToWalkList(pmod);
    }
    if (pimage->pmodA != NULL && (pimage->pmodA->plib->flags & 0x10))
        AddToWalkList(pimage->pmodA);
    if (pimage->pmodB != NULL && (pimage->pmodB->plib->flags & 0x10))
        AddToWalkList(pimage->pmodB);
    for (void** p = (void**)pimage->plistPext; p != NULL; p = (void**)p[1])
        WalkRefPext((EXTERNAL*)p[0], pimage);
    for (LIB* plib = pimage->plibHead; plib != NULL; plib = plib->plibNext) {
        if (plib->flags & 4)
            continue;
        for (MOD* pmod = plib->pmodHead; pmod != NULL; pmod = pmod->pmodNext)
            if (pmod->FImport())
                AddToWalkList(pmod);
    }
    while (s_plWalk != NULL) {
        PW* p = s_plWalk;
        s_plWalk = p->pnext;
        WalkRefListPMOD(p->pmod, pimage);
        HeapFree(Heap::hheap, 0, p);
    }
}

// @ 0x0045d3b0 regs: eax=pimage: is some library module's code still unreferenced (not walked) but present?
bool __stdcall AnyUnrefLibMods(IMAGE* pimage)
{
    for (LIB* plib = pimage->plibHead; plib != NULL; plib = plib->plibNext) {
        if (plib->flags & 4)
            continue;
        for (MOD* pmod = plib->pmodHead; pmod != NULL; pmod = pmod->pmodNext) {
            if ((pmod->flags >> 3) & 1)
                continue;
            for (unsigned long i = 0; i < pmod->ccon; i++) {
                CON* pcon = &pmod->rgcon[i];
                if (!((pcon->flags >> 0xb) & 1) && pcon->cb != pcon->cbPad)
                    return true;
            }
        }
    }
    return false;
}

struct SYM_DEF { EXTERNAL* pext; MOD* pmod; SYM_DEF* pnext; };

// @ 0x0045d440 regs: ebx=pmod esi=ppsd edi=pext
void __stdcall RecordSymDef(SYM_DEF** ppsd, EXTERNAL* pext, MOD* pmod)
{
    for (SYM_DEF* p = *ppsd; p != NULL; p = p->pnext) {
        if (p->pext == pext) {
            p->pmod = pmod;
            return;
        }
    }
    SYM_DEF* pnew = (SYM_DEF*)Malloc(sizeof(SYM_DEF));
    pnew->pext = pext;
    pnew->pmod = pmod;
    pnew->pnext = *ppsd;
    *ppsd = pnew;
}

// @ 0x0045d470 regs: eax=psd ecx=pext
MOD* __stdcall FindPmodDefiningSym(SYM_DEF* psd, EXTERNAL* pext)
{
    for (; psd != NULL; psd = psd->pnext)
        if (psd->pext == pext)
            return psd->pmod;
    return NULL;
}

// @ 0x0045d490 regs: none (all on the stack)
void __stdcall MultDefFound(IMAGE* pimage, LIB* plib, LPEXT* plpext)
{
    if (plib->szName != NULL && plib->rgszSym == NULL) {
        int fd = FileOpen(plib->szName, 0, 0, 0);
        ProcessLib(fd, plib);
        FileClose(fd, false);
    }
    LPEXT_ENUM en(&s_lpextMultDef);
    for (;;) {
        EXTERNAL* pext;
        do {
            if (en.pchunk == NULL)
                return;
            pext = en.Next();
        } while (pext == NULL);
        const unsigned char* szSym = (const unsigned char*)pimage->pst->pchStrings + ((unsigned long*)pext)[1];
        unsigned long ib;
        if (!(plib->flags & 1)) {                               // unsorted index: linear scan
            bool fFound = false;
            for (unsigned long i = 0; i < plib->csyms; i++) {
                if (wcscmp((const wchar_t*)plib->rgszSym[i], (const wchar_t*)szSym) == 0) {
                    ib = plib->rgibMember[i];
                    fFound = true;
                    break;
                }
            }
            if (!fFound)
                continue;
        } else {                                                // sorted: binary search
            const unsigned char* key = szSym;
            void* pv = bsearch(&key, plib->rgszSym, plib->csyms, 4, Compare);
            if (pv == NULL)
                continue;
            ib = plib->rgibMember[plib->rgisym[((char*)pv - (char*)plib->rgszSym) >> 2]];
        }
        if (ib & 1)
            ib++;
        MOD* pmodDef = pext->pcon->pmod;
        if (pext->flags & 0x40c0) {
            for (unsigned long* p = (unsigned long*)pimage->plistMovedC; p != NULL; p = (unsigned long*)p[2])
                if ((EXTERNAL*)p[0] == pext) {
                    if (p[1] != 0)
                        pmodDef = (MOD*)p[1];
                    break;
                }
        }
        if (pmodDef->plib != plib || pmodDef->f00 != ib + 0x3c) {
            errInc = ERR(0x12);
            if (fTest) {
                unsigned short* szOut = SzOutputSymbolName((const char*)szSym, true);
                PostNote((const unsigned short*)0x1782, (unsigned int)szOut);
                HeapFree(Heap::hheap, 0, szOut);
            }
            return;
        }
        DelExtFromList(plpext, pext);
    }
}

// @ 0x0045d6b0 regs: edi=pimage (plpext on the stack)
void __stdcall CheckForMultDefns(IMAGE* pimage, LPEXT* plpext)
{
    szPhase = L"CheckForMultDefns";
    szCombinedFilenames[0] = 0;
    if (s_lpextMultDef.cext != 0) {
        LIB* plib = pimage->plibHead;
        LIB* plibPrev = NULL;
        for (;;) {
            LIB* p = (plibPrev != NULL) ? plibPrev->plibNext : plib;
            if (p == NULL)
                break;
            plibPrev = p;
            if (p->flags & 4)
                continue;
            MultDefFound(pimage, p, plpext);
            if (errInc != 0 || s_lpextMultDef.cext == 0)
                break;
        }
    }
}

// @ 0x0045d710 regs: ecx=pext edi: true when no command-line object references pext
bool __stdcall NoRefsByCmdLineObjs(EXTERNAL* pext)
{
    if (pext->plistMods != NULL) {
        ENM_MOD_EXT enm;
        InitEnmModExt(&enm, pext);
        while (FNextEnmModExt(&enm))
            if (enm.pmod != NULL && (enm.pmod->plib->flags & 0x10))
                return false;
    }
    return true;
}

// @ 0x0045d790 regs: eax=pext
void __stdcall AddExtToMultDefList(EXTERNAL* pext)
{
    if (pext->isec != (unsigned long)-1 && pext->isec != (unsigned long)-2 && !((pext->flags >> 1) & 1)
        && !(pext->pcon->pmod->plib->flags & 0x10)) {
        if (NoRefsByCmdLineObjs(pext))
            AddExtToList(&s_lpextMultDef, true, pext);
    }
}

// ---- template instances and COM object-file glue ----

// @ 0x0045d7e0
template<> int Array<ARGUMENT_LIST*>::append(ARGUMENT_LIST* const& parg)
{
    if (setSize(g_rgResFiles.c + 1)) {
        g_rgResFiles.rg[g_rgResFiles.c - 1] = parg;
        return 1;
    }
    return 0;
}

// @ 0x0045d820 regs: esi=this edi=c
template<class T> Array<T>::Array(unsigned int cInit)
{
    size_t cb = (cInit <= 0x3fffffff) ? cInit * sizeof(T) : (size_t)-1;
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    rg = (T*)pv;
    cMax = cInit;
    c = cInit;
}

// @ 0x0045d860 regs: eax=this (the three instances below fold to one body)
template<> int Array<unsigned long>::append(const unsigned long& v)
{
    if (c + 1U < 0x20000001) {
        if (setSize(c + 1)) {
            rg[c - 1] = v;
            return 1;
        }
    }
    return 0;
}
// @ 0x0045d860
// (Array<unsigned short*>::append(unsigned short* const&) is the same code)
// @ 0x0045d860
// (Array<CON*>::append(CON* const&) is the same code)

// @ 0x0045d8a0 (CObjFileT<IMAGE_FILE_EX> vector/scalar deleting destructor: generated from the virtual destructor)
// @ 0x0045d8a0

// @ 0x0045d8d0
template<> int Array<ARGUMENT_LIST*>::setSize(unsigned int cNew)
{
    if (cNew > 0x20000000)
        return 0;
    ARGUMENT_LIST** prgNew = g_rgResFiles.rg;
    unsigned int cMaxNew = g_rgResFiles.cMax;
    if (g_rgResFiles.cMax < cNew) {
        unsigned int cGrow = g_rgResFiles.cMax * 3 >> 1;
        cMaxNew = (cNew <= cGrow) ? cGrow : cNew;
        if (cMaxNew > 0x20000000)
            cMaxNew = 0x20000000;
        prgNew = (ARGUMENT_LIST**)HeapAlloc(Heap::hheap, 0, cMaxNew * 4);
        if (prgNew == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (g_rgResFiles.rg != NULL) {
            for (unsigned int i = 0; i < g_rgResFiles.c; i++)
                prgNew[i] = g_rgResFiles.rg[i];
            HeapFree(Heap::hheap, 0, g_rgResFiles.rg);
        }
    }
    g_rgResFiles.cMax = cMaxNew;
    g_rgResFiles.rg = prgNew;
    g_rgResFiles.c = cNew;
    return 1;
}

// @ 0x0045d9a0 regs: eax=c
template<class T> T* __stdcall PvAlloc(unsigned int c)
{
    if (c < 0xffffffffU / sizeof(T)) {
        T* p = (T*)HeapAlloc(Heap::hheap, 0, c * sizeof(T));
        if (p != NULL)
            return p;
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}

// @ 0x0045d9d0 (CObjFileBase::Release adjustor{4}: compiler-generated thunk to the ICOFFObj base)
// @ 0x0045d9e0 (CObjFileBase::AddRef adjustor{4})
// @ 0x0045d9f0 (CObjFileBase::QueryInterface adjustor{4})

// @ 0x0045da00
template<> void CObjFileT<IMAGE_FILE>::IncrInit(unsigned long dw)
{
    f30 = 0;
    f40 = 0;
    f44 = 0;
    f4c = 0;
    f28 = 0;
    f20 = dw;
    f24 = 0;
}
// @ 0x0045da00 (CObjFileT<IMAGE_FILE_EX>::IncrInit is the same body)

// @ 0x0045da20
unsigned long __stdcall CObjFileBase::AddRef(void)
{
    cRef++;
    return cRef;
}

extern const _GUID IID_IUnknown_; extern const _GUID IID_IObjFile2_; extern const _GUID IID_ICOFFObj_;
// @ 0x0045da30
long __stdcall CObjFileBase::QueryInterface(const _GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (!IsEqualGUID(riid, IID_IUnknown_)) {
        if (IsEqualGUID(riid, IID_IObjFile2_)) {
            *ppv = (IObjFile2*)this;
        } else {
            if (!IsEqualGUID(riid, IID_ICOFFObj_))
                return E_NOINTERFACE;
            *ppv = (ICOFFObj*)this;
        }
    } else {
        *ppv = (IObjFile2*)this;
    }
    if (*ppv == NULL)
        return E_NOINTERFACE;
    ((unsigned long (__stdcall*)(void*))VSLOT(*ppv, 1))(*ppv);
    return 0;
}

// @ 0x0045dab0 (CObjFileT<IMAGE_FILE> / CImportObject vector and scalar deleting destructors: generated)
// @ 0x0045dab0
// @ 0x0045dab0
// @ 0x0045dab0

// @ 0x0045dae0
void CImportObject::IncrInit(unsigned long dw)
{
    f606 = true;
    f5fc = 0;
    f30 = 0;
    f40 = 0;
    f44 = 0;
    f4c = 0;
    f28 = 0;
    f20 = dw;
    f24 = 0;
}

// @ 0x0045db10 (CImportObject::Release adjustor{4})

// @ 0x0045db20 regs: eax=this
bool IMAGE::FThunkLibs(void) const
{
    if (!this->fThunkLibsAlways) {
        unsigned short m = this->wMachine;
        if (m != 0x266 && m != 0x366 && m != 0x466 && m != 0x166 && m != 0x200)
            return false;
    }
    return true;
}

template BASE_RELOC* __stdcall PvAlloc<BASE_RELOC>(unsigned int);
