// shared.obj (link.exe 0x48aa70-0x495117): command-line parsing, archive (library) member search, COFF symbol and
// section processing (pass 1), long-name AVL string tables, COFF header I/O, help/logo, manifest, and the generic
// Array/Map/ISet/COMRefPtr template instances the linker shares. Status: shared.md.
#include "link.h"
#include <new>
#include <imagehlp.h>
#include <objbase.h>
#include <sys/stat.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct MOD; struct CON; struct EXTERNAL; struct LIB; struct ST; struct GRP; struct SEC; struct SYM_DEF; struct ARP;
struct ICF_GRP; struct LSL; struct BufferAllocator; class IMAGE;
struct _IMAGE_SYMBOL_EX {       // extended-section-number symbol (20 bytes)
    union { BYTE ShortName[8]; struct { DWORD Short; DWORD Long; } Name; } N;
    DWORD Value;
    DWORD SectionNumber;
    WORD Type;
    BYTE StorageClass;
    BYTE NumberOfAuxSymbols;
};

// raw field access for records whose layout is only partly known ([C] = confirmed at the VA of the user)
#define FLD(T, p, off) (*(T*)((char*)(p) + (off)))
// call COM-style vtable slot at byte offset `off` of interface pointer pif: VCALL(pif, 0x18, int (__stdcall*)(void*, X), x)
#define VCALL(pif, off, T, ...) ((T)(((void**)*(void***)(pif))[(off) / 4]))((void*)(pif), __VA_ARGS__)
#define VCALL0(pif, off) ((unsigned long (__stdcall*)(void*))(((void**)*(void***)(pif))[(off) / 4]))((void*)(pif))

// ---- COM-ish interfaces (opaque here: used through VCALL) ----
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFSymTabRW; struct ICOFFAuxSym; struct ICOFFObj;
struct IEnumAuxSym; struct IEnumCOFFSymRO; struct IEnumCOFFSymRW; struct IEnumContrib; struct IEnumExternalFilenames;
struct IEnumExternalFilenames2; struct IEnumPublics; struct ILinkDataRO; struct ILinkDataRW; struct IMetaDataAssemblyImport;
struct IObjectContrib; struct IPublicSym; struct IObjFile2; struct IObjHandler2;

template<class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(NULL) {}
    COMRefPtr(T* q) : p(q) {}
    ~COMRefPtr();
    COMRefPtr& operator=(T* q) { if (p) VCALL0(p, 8); p = q; return *this; }
    T** operator&() { return &p; }
};

// ---- containers (cmaptoken.obj/image.obj: Array, ISet, Map; layouts from Array<int>::setSize, Map::find) ----
template<class T> class Array {
public:
    T* rg;                      // 0x00
    unsigned int cItem;         // 0x04
    unsigned int cAlloc;        // 0x08
    int setSize(unsigned int c);
    int append(const T& t);
};

template<class T> class IncrHeapArray {     // tocmgr.obj: Array allocated from the ILK heap
public:
    T* rg;
    unsigned int cItem;
    unsigned int cAlloc;
    ~IncrHeapArray();
    int setSize(unsigned int c);
};

class IncrISet : public IncrHeapArray<unsigned long> {     // bit set in the ILK heap
public:
    int add(unsigned int i);
    int contains(unsigned int i) const;
    ~IncrISet();
private:
    int ensureRoomFor(unsigned int i);
    LTCG_ROOTS;
};

template<class K, class V, class H> class Map;
class ISet {                    // cmaptoken.obj
public:
    unsigned int* rg;           // 0x00 bits
    unsigned int cdw;           // 0x04 dwords in use
    unsigned int cAlloc;        // 0x08
private:
    int ensureRoomFor(unsigned int i);
    template<class K, class V, class H> friend class Map;
    LTCG_ROOTS;
};

template<class T, int A, int B> class LHashClass2 { };
template<class K, int N> class LHashClass { };
template<class T> class HashClassCRC { };
class RvaTargetHashClass { };
struct WEAK_DEFAULT { EXTERNAL* pext; MOD* pmod; };
struct TKMOD { unsigned int tk; MOD* pmod; };
struct TkEmitTCEInfo;
struct TOCMgr { struct TOCEntry; struct StatID { unsigned long a, b; }; };

template<class K, class V, class H> class Map {
public:
    Array<K> rgKey;             // 0x00 keys; cItem is the table size (modulus)
    Array<V> rgVal;             // 0x0c
    ISet isetUsed;              // 0x18 slot holds a key
    ISet isetDeleted;           // 0x24 slot was deleted (probe continues)
    unsigned int cItems;        // 0x30
    Map(unsigned int);
    ~Map();
    int add(K k, V v);
    int map(K k, V* pv) const;
    int contains(K k) const;
    int transfer(K k, V* pv);
    void swap(Map& m);
protected:
    int find(K k, unsigned int* pi) const;
    int grow();
    LTCG_ROOTS;
};

template<class K, class V, class H> class EnumMap {
public:
    virtual int next();
    virtual void reset();
    Map<K, V, H>* pmap;         // 0x04
    int iCur;                   // 0x08
};
template<class K, class V, class H> class IncrEnumMap {
public:
    virtual int next();
    virtual void reset();
    void* pmap;
    int iCur;
};

// ---- ICF / LSL / string tables ----
struct ICF_GRP {
    GRP* pgrp;                  // 0x00
    Array<CON*> rgpcon;         // 0x04
    ICF_GRP(GRP* pgrp);
};
struct LSL {                    // AVL node of a long-name table
    LSL* left;                  // 0x00
    LSL* right;                 // 0x04
    int height;                 // 0x08
    unsigned long offset;       // 0x0c offset of the name in the block
};
struct StringTableBase { BLK blk; };                              // 0x00 the names (offset 0 reserved: 4-byte size)
struct StringTableUnique : StringTableBase { LSL* root; LHEAPV* plheapv; };   // root 0x0c, node heap 0x10 [I]
struct LEXT { EXTERNAL* pext; LEXT* plextNext; };
struct COMDAT_ISYMS { long isym1; long isym2; };
struct SYM_VALUE { EXTERNAL* pext; unsigned long ulValue; SYM_VALUE* pnext; };   // 0x0c: pext, value/module, next
struct LIBSYM { EXTERNAL* pext; LIBSYM* pnext; };
struct SYM_DEF;
struct MANIFEST_DEP { const wchar_t* sz; MANIFEST_DEP* pnext; };
struct IDLStuff { char pad0[0x14]; wchar_t* szDll; char pad1[0x40 - 0x18]; Array<void*> rgpv; Array<int> rgcb; };
struct COMDAT_GRP;

class __B64 {                   // base-64 digits of a "//xxxxxx" long section name
public:
    unsigned int status;        // 0x00 1 ok, 2 bad digit, 4 overflow
    unsigned int ui;            // 0x04 decoded value
    char szDigits[8];           // 0x08
private:
    void ConvertToUint(const char* sz);
    friend const char* SzObjSectionName(const char*, const char*);
    LTCG_ROOTS;
public:
    void Decode(const char* sz) { ConvertToUint(sz); }
};

class Buffer {                  // cimplib.obj growable byte buffer; the layout is only what the callers use
public:
    unsigned char* pbStart;     // 0x00
    unsigned char* pbEnd;       // 0x04
    Buffer() : pbStart(0), pbEnd(0) {}
    Buffer(void (__stdcall* pfn)(void*, void*, void*), void* pv, BufferAllocator* pa);
    ~Buffer();
    int Ensure(long cb);
    int Append(unsigned char* pb, long cb, unsigned char** ppb);
static BufferAllocator* __stdcall GetDefaultAllocator(void);
protected:
    int grow(long cb);
};

// ---- command-line records ----
struct ARP { int f0; unsigned short fValid; char pad[6]; const wchar_t* szDir; };    // ParpParseSz result: +4 valid, +0xc dir
struct ARGUMENT_LIST {          // 0x28 bytes
    MOD* pmod;                  // 0x00
    const wchar_t* szArg;       // 0x04
    const wchar_t* szOrig;      // 0x08
    ARGUMENT_LIST* pargNext;    // 0x0c
    ARP* parp;                  // 0x10 (/LIBPATH entries)
    char pad[0x28 - 0x14];
};
struct NAME_LIST { ARGUMENT_LIST* pargFirst; ARGUMENT_LIST* pargLast; unsigned int cArg; };
struct UTF8_ARGUMENT { MOD* pmod; const wchar_t* szArg; const char* szUtf8; UTF8_ARGUMENT* pargNext; };   // 0x14 bytes: next at 0x10 [I]
struct UTF8_NAME_LIST { UTF8_ARGUMENT* pargFirst; UTF8_ARGUMENT* pargLast; unsigned int cArg; };
struct STR_NODE { const wchar_t* sz; STR_NODE* pnodeNext; };
struct STR_LIST {
    STR_NODE* pnodeFirst; STR_NODE* pnodeLast; unsigned int cNode;
    void AddToList(const wchar_t* sz);
};
struct ARP;
struct LinkerInputFileHeaderInfo {
    unsigned int kind;          // 0x00 1 COFF, 2 bigobj, 3 short import, 4 anonymous-object header
    union {
        _IMAGE_FILE_HEADER hdr; // 0x04
        struct { unsigned short Sig1, Sig2, Version, Machine; unsigned long TimeDateStamp; unsigned char ClassID[16]; } anon;
    };
    unsigned char rgbExtra[0x2c];   // 0x18
};
#define wMachineBig anon.Machine

// ---- linker records used by offset (layouts partial; see the accessors) ----
struct SEC { const char* szName; };
struct GRP { char pad[0x18]; unsigned int ccon; };
struct ST;
struct EXTERNAL {
    unsigned int flags;         // 0x00 1 undefined, 2 common, 0x20 comdat, 0x40/0x80/0x4000 weak kinds, ...
    unsigned int ibName;        // 0x04
    unsigned long ulValue;      // 0x08
    long isec;                  // 0x0c
    CON* pcon;                  // 0x10
    const char* szLong;         // 0x14
    unsigned short wType;       // 0x18
    char pad1a; unsigned char bFlags1b; unsigned char bSelection;   // 0x1a fFunction bit0, 0x1c selection
    EXTERNAL** ppextPrev;       // 0x20
    EXTERNAL* pextNext;         // 0x24
    MOD* pmodDef;               // 0x28
    bool FPerAppDomain(void) const;
    MOD* PmodOrig(ST* pst);
};
class ENM_MOD_EXT { public: void* pfnNext; void* pfnEnd; MOD* pmod; EXTERNAL* pext; unsigned int u; unsigned int v; };
struct ST {
    char* pbNames;              // 0x00
    char pad[0x1c];
    EXTERNAL* pextFirst;        // 0x20
    EXTERNAL** ppextTail;       // 0x24
    void AllowInserts(void);
    void PrintUndefinedExternals(bool fSuppressRefFunc);
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long);
    EXTERNAL* LookupExternSz(const wchar_t* sz, bool* pfNew);
};
struct CON {
    void __cdecl Error(unsigned int, ...) const;
    void __cdecl Fatal(unsigned int, ...) const;
    void __cdecl Warning(unsigned int, ...) const;
    bool FICFCandidate(IMAGE*, const char*, bool);
    MOD* PmodOrig(void) const;
    wchar_t* SzComName(wchar_t*, unsigned int) const;
    unsigned int dw0;           // 0x00
    unsigned int flags;         // 0x04 0x800 discarded, 0x1000 comdat, 0x200 section flag
    char pad[0x40 - 8];
};
struct MOD {
    void __cdecl Error(unsigned int, ...) const;
    void __cdecl Fatal(unsigned int, ...) const;
    void __cdecl PostNote(unsigned int, ...) const;
    void __cdecl Warning(unsigned int, ...) const;
    void GetCOFFObj(IMAGE*);
    void Close(bool);
    wchar_t* SzComName(wchar_t*, unsigned int) const;
    void Init(IMAGE*, unsigned long, IObjFile2*, bool, unsigned long);
    void ReadImageSecHdrInfo(IEnumContrib**);
    char pad[0x100];
};
struct LIB { unsigned int flags; void ReadSpecialLinkerInterfaceMembers(int fd); bool FGetMember(const char* sz, unsigned long* pib);
             void Search(IMAGE*, bool*, bool*, bool, bool); char pad[0x400]; };
class IMAGE {
public:
    void SaveIncrCmdLine(void);
    void SetMachine(const wchar_t* szFile, unsigned short wMachine, bool f);
    void Checksum(void);
    SEC* PsecFindIsec(int isec);
    CON* PconNew(MOD*, MOD*, const char*, unsigned long, unsigned long);
    void PmodUncreate(MOD*);
    MOD* PmodNew(const wchar_t*, const wchar_t*, unsigned long, LIB*, bool*, unsigned long);
    bool FPureMSIL(void) const;
    bool FSafeMSIL(void) const;
    void BuildExternalSymbolTable(void);
    char pad[0x400];
};
extern void (__thiscall IMAGE::*WriteHeader)(int);
class Heap2;

// accessors for the offsets used by this module
#define IMG_wMachine(p)     FLD(unsigned short, p, 0x40)
#define IMG_flags(p)        FLD(unsigned int, p, 0xc0)             // [I]
#define IMG_pst(p)          FLD(ST*, p, 0x250)
#define IMG_szIncrCmdLine(p) FLD(wchar_t*, p, 900)
#define IMG_pabsList(p)     FLD(SYM_VALUE*, p, 0x374)
#define IMG_pcommonList(p)  FLD(SYM_VALUE*, p, 0x370)
#define IMG_plibsyms(p)     FLD(LIBSYM*, p, 0x48)                  // [I]
#define IMG_psymdef(p)      FLD(SYM_DEF*, p, 0x378)                // [I]
#define IMG_rgpmod(p)       FLD(Array<MOD*>, p, 0x394)
#define IMG_szManifest(p)   FLD(wchar_t*, p, 0x38c)
#define IMG_pdepFirst(p)    FLD(MANIFEST_DEP*, p, 0x3d8)
#define IMG_pnlDirectives(p) FLD(NAME_LIST*, p, 0x254)
#define IMG_ptblUtf16(p)    FLD(class UniqUTF16StringTable*, p, 0x258)   // [I]
#define IMG_pmodCur(p)      FLD(MOD*, p, 0x10)                     // [I]
#define IMG_pconCor(p)      FLD(CON*, p, 0x3c)
#define IMG_state(p)        FLD(unsigned char, p, 0x34)
#define IMG_checksum(p)     FLD(unsigned long, p, 0x94)
#define IMG_cBaseRelocs(p)  FLD(unsigned long, p, 0x29c)
#define IMG_cbBitVec(p)     FLD(unsigned int, p, 100)              // [I]
#define IMG_dbgType(p)      FLD(int, p, 0x184)
#define IMG_dbgFlags(p)     FLD(unsigned char, p, 0x188)
#define IMG_bFlags18c(p)    FLD(unsigned char, p, 0x18c)
#define IMG_fNoDirectives(p) FLD(unsigned char, p, 0x3c0)
#define IMG_fIncrDb(p)      FLD(unsigned char, p, 0x154)
#define IMG_fManifest(p)    FLD(unsigned char, p, 0x156)
#define IMG_fManifestHdr(p) FLD(unsigned char, p, 0x157)
#define IMG_fNoManifest(p)  FLD(unsigned char, p, 0x15e)
#define MOD_flags(p)        FLD(unsigned int, p, 0xac)
#define MOD_plib(p)         FLD(LIB*, p, 0x98)
#define MOD_rgcon(p)        FLD(CON*, p, 0x9c)
#define MOD_ccon(p)         FLD(unsigned int, p, 0xbc)
#define MOD_pobj(p)         FLD(void*, p, 0xb8)
#define MOD_psymtab(p)      FLD(void*, p, 0xb8)
#define MOD_pextDefList(p)  FLD(EXTERNAL*, p, 0xa8)
#define MOD_pcommonList(p)  FLD(void*, p, 0x7c)
#define MOD_cBaseRelocs(p)  FLD(unsigned long, p, 0x70)
#define MOD_fHasIDL(p)      FLD(unsigned char, p, 0xb0)
#define MOD_szName(p)       FLD(const wchar_t*, p, 0)
#define MOD_SzComName(p, sz, cch) (p)->SzComName(sz, cch)
#define MOD_ReadImageSecHdrInfo(p, pv) (p)->ReadImageSecHdrInfo((IEnumContrib**)(pv))
#define CON_flags(p)        FLD(unsigned int, p, 4)
#define CON_flags0(p)       FLD(unsigned int, p, 0)
#define CON_pcontrib(p)     FLD(void*, p, 8)
#define CON_cb(p)           FLD(unsigned long, p, 0x20)
#define CON_off(p)          FLD(unsigned long, p, 0x1c)
#define CON_crc(p)          FLD(unsigned long, p, 0x30)            // [I]
#define CON_pmod(p)         FLD(MOD*, p, 0x10)
#define CON_pgrp(p)         FLD(GRP*, p, 0x14)
#define CON_psec(p)         FLD(SEC*, *(char**)((char*)(p) + 0x14), 8)
#define CON_pszGrpName(p)   (*(const char***)((char*)*(char**)((char*)(p) + 0x14) + 8))
#define CON_szName(p)       (*(const char**)*(char**)((char*)(p) + 0x14))
#define CON_bSelection(p)   FLD(unsigned char, p, 0x34)
#define CON_pextAssoc(p)    FLD(EXTERNAL*, p, 0x3c)
#define CON_pconAssoc(p)    FLD(CON*, p, 0x3c)
#define EXT_flags(p)        FLD(unsigned int, p, 0)
#define EXT_ibName(p)       FLD(unsigned int, p, 4)
#define EXT_ulValue(p)      FLD(unsigned long, p, 8)
#define EXT_isec(p)         FLD(long, p, 0xc)
#define EXT_isym(p)         FLD(unsigned long, p, 0x1c)            // [I]
#define EXT_pcon(p)         FLD(CON*, p, 0x10)
#define EXT_szLong(p)       FLD(const char*, p, 0x14)
#define EXT_wType(p)        FLD(unsigned short, p, 0x18)
#define EXT_wSearch(p)      FLD(unsigned short, p, 0x18)
#define EXT_fFunction(p)    FLD(unsigned char, p, 0x1a)
#define EXT_bSelection(p)   FLD(unsigned char, p, 0x1c)
#define EXT_ppextPrev(p)    FLD(EXTERNAL**, p, 0x20)
#define EXT_pextNextMod(p)  FLD(EXTERNAL*, p, 0x20)
#define EXT_pextNext(p)     FLD(EXTERNAL*, p, 0x24)
#define EXT_pmodDef(p)      FLD(MOD*, p, 0x28)
#define EXT_pmod(p)         FLD(MOD*, p, 0x20)
#define ST_pbNames(p)       FLD(char*, p, 0)
#define ST_pextFirst(p)     FLD(EXTERNAL*, p, 0x20)
#define ST_ppextTail(p)     FLD(EXTERNAL**, p, 0x24)
#define ST_fHaveSymTab(p)   FLD(unsigned char, p, 0xc0)
#define ST_psymtab(p)       FLD(void*, p, 0xb8)
#define LIB_szName(p)       FLD(const wchar_t*, p, 0)
#define LIB_cSymbols(p)     FLD(unsigned int, p, 0x18)
#define LIB_rgibMember(p)   FLD(unsigned long*, p, 0x1c)
#define LIB_rgwIndex(p)     FLD(unsigned short*, p, 0x20)
#define LIB_pbNames(p)      FLD(char*, p, 0x24)
#define LIB_rgszSym(p)      FLD(const char**, p, 0x28)
#define LIB_szLongNames(p)  FLD(char*, p, 0x2c)
#define LIB_flags(p)        FLD(unsigned int, p, 0x30)
#define LIB_flagsB(p)       FLD(unsigned char, p, 0x19c)
#define LIB_fMSIL(p)        FLD(unsigned char, p, 0x3c4)
#define LIB_fNoDirectives(p) FLD(unsigned char, p, 0x155)
#define GRP_ccon(p)         FLD(unsigned int, p, 0x18)
#define ENM_pmod(p)         FLD(MOD*, p, 8)

// ---- functions of other modules (prototypes from the PDB names; see work/index/link.exe.csv) ----
template<class T> T* __stdcall PvAlloc(unsigned int c);                                    // ??$PvAlloc@...
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                                  // 0x4214b0 cimplib.obj
long __stdcall FileTell(int fd);                                                             // 0x421630
long __stdcall FileLength(int fd);                                                           // 0x414be0
int __stdcall FileOpen(const wchar_t* sz, int, int, unsigned long);                          // 0x414230
int __stdcall FileClose(int fd, bool f);                                                     // 0x4145d0
void __stdcall FileCloseAll(void);                                                           // 0x414800
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);                   // 0x412320
unsigned char* __stdcall PbMappedRegion(int fd, unsigned long ib, unsigned long cb);         // 0x415c20
void* __stdcall PvRealloc(void* pv, unsigned int cb);                                        // 0x415ef0
void __stdcall FreePv(void* pv);                                                             // 0x412260
void* __stdcall PvAllocZ(unsigned int cb);                                                   // 0x415ed0
ARP* __stdcall ParpParseSz(const wchar_t*, const wchar_t*);                                  // 0x422a50
GRP* __stdcall PgrpFind(SEC*, const char*);                                                  // 0x426b50
void __stdcall RemoveConvertTempFilesPNL(NAME_LIST*);                                        // 0x429170
const wchar_t* __stdcall GetErrorFormatString(unsigned int);                                 // 0x44d5a0
void __cdecl Message(unsigned int, ...);                                                     // 0x44da20
wchar_t* __stdcall SzOutputSymbolName(const char*, bool);                                    // 0x430bc0
bool __stdcall FDelayLoadLib(const wchar_t*);                                                // 0x437510
void __stdcall ConvertRgImgSymToRgImgSymEx(_IMAGE_SYMBOL*, unsigned long, _IMAGE_SYMBOL_EX*); // 0x445c30
void __stdcall AddPmodFromLibSearch(MOD*);                                                   // 0x457f10
void __stdcall AddExtToModRefList(MOD*, EXTERNAL*);                                          // 0x458270
void __stdcall RemoveAllRefsToPext(EXTERNAL*);                                               // 0x4582d0
void __stdcall RemovePrevDefn(EXTERNAL*);                                                    // 0x458370
void __stdcall RecordSymDef(SYM_DEF**, EXTERNAL*, MOD*);                                     // 0x45d440
MOD* __stdcall FindPmodDefiningSym(SYM_DEF*, EXTERNAL*);                                     // 0x45d470
void __stdcall BuildArgList(MOD*, NAME_LIST*, wchar_t*, class UniqUTF16StringTable*);        // 0x471700
void __stdcall ApplyDirectives(IMAGE*, MOD*, wchar_t*);                                      // 0x471850
void __stdcall AppendPogoLinkInfo(const wchar_t*);                                           // 0x477ea0
MOD* __stdcall PmodOrig(ICOFFSymRW*, MOD*);                                                  // 0x480f60
IObjFile2* __stdcall PObjFileForFile(const wchar_t*, const wchar_t*, IMAGE*, MOD*, bool*, unsigned long, unsigned long, LIB*,
                                     const wchar_t*, const char*, bool, unsigned long*, bool, bool);     // 0x482590
long __stdcall SzRefFuncToken(ST*, EXTERNAL*, MOD*, ILinkDataRO**);                          // 0x42cf60
void __stdcall CheckModMSIL(IMAGE*, MOD*);                                                   // 0x42d650
bool __stdcall FCorImplictDllImport(IMAGE*, EXTERNAL*, const wchar_t*, unsigned long, bool); // 0x42d7d0
void __stdcall PentNew_TCE(MOD*, unsigned int);                                              // 0x4976b0
struct EDGE;
EDGE* __stdcall PedgeNew_TCE(CON*, MOD*, unsigned int, bool, unsigned short, unsigned long, unsigned char, bool);  // 0x497340
void __stdcall SetDefinedExt(EXTERNAL*, bool, ST*);                                          // 0x495370
void __stdcall AddReferenceExt(EXTERNAL*, MOD*);                                             // 0x495440
void __stdcall InitEnmModExt(ENM_MOD_EXT*, EXTERNAL*);                                       // 0x495500
bool __stdcall FNextEnmModExt(ENM_MOD_EXT*);                                                 // 0x495530
BOOL WINAPI ControlCHandler(DWORD);
extern "C" char* __cdecl __unDName(char*, const char*, int, void* (__cdecl*)(size_t), void (__cdecl*)(void*), unsigned short);
unsigned long __stdcall CX86BaseRelocs(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, unsigned long, _IMAGE_RELOCATION*, unsigned long, unsigned long);   // 0x44f4c0
unsigned long __stdcall CSh4BaseRelocs(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, unsigned long, _IMAGE_RELOCATION*, unsigned long, unsigned long);   // 0x48a500
unsigned long __stdcall CArmBaseRelocs(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, unsigned long, _IMAGE_RELOCATION*, unsigned long, unsigned long);   // 0x413660
unsigned long __stdcall CIa64BaseRelocs(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, unsigned long, _IMAGE_RELOCATION*, unsigned long, unsigned long);  // 0x451fd0
unsigned long __stdcall CEbcBaseRelocs(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, unsigned long, _IMAGE_RELOCATION*, unsigned long, unsigned long);   // 0x449a60
unsigned long __stdcall CMipsBaseRelocs(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, unsigned long, _IMAGE_RELOCATION*, unsigned long, unsigned long);  // 0x47e8a0
unsigned long __stdcall CX64BaseRelocs(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, unsigned long, _IMAGE_RELOCATION*, unsigned long, unsigned long);   // 0x49b520

// functions defined here, declared for each other (mangled forms as the PDB's)
wchar_t* __stdcall SzGetArgument(wchar_t*, bool*);
const char* __stdcall SzNameFromISec(IMAGE*, int);
wchar_t* __stdcall _find(const wchar_t*);
void __stdcall ProcessWildCards(const wchar_t*);
bool __stdcall FSearchLibPath(const wchar_t*, wchar_t*, unsigned int);
wchar_t* __stdcall SzSearchLibEnv(const wchar_t*, const wchar_t*, bool*);
void __stdcall AppendArg(const wchar_t*);
void __stdcall ProcessArgument(wchar_t*, bool, bool);
void __stdcall ParseCommandString(wchar_t*);
void __stdcall PrintCommandLine(const wchar_t**);
void __stdcall ProcessCommandFile(const wchar_t*);
void __stdcall PrescanCommandLine(int, wchar_t* const* const, const wchar_t*, const wchar_t*);
void __stdcall ParseCommandLine(int, wchar_t* const* const, const wchar_t*, const wchar_t*, bool);
void __stdcall AddArgumentToList(MOD*, NAME_LIST*, const wchar_t*, const wchar_t*);
void __stdcall FreeArgumentList(NAME_LIST*);
void __stdcall AddUtf8Argument(MOD*, UTF8_NAME_LIST*, const wchar_t*);
bool __stdcall IsArchiveFile(int);
const wchar_t* __stdcall SzMachine(unsigned long);
_IMAGE_ARCHIVE_MEMBER_HEADER* __stdcall ReadArchiveMemberHeader(int);
wchar_t* __stdcall ExpandMemberName(const char*, unsigned char*);
wchar_t* __stdcall SzRefFunc(ST*, EXTERNAL*, MOD*);
bool __stdcall GetTempSectionReloc(IObjectContrib*, unsigned long*, _IMAGE_RELOCATION**);
void __stdcall AddDebugTokenToGraph(IMAGE*, CON*, IObjectContrib*, COMRefPtr<ICOFFSymTabRO>&);
void __stdcall CountRelocsInSection(IMAGE*, CON*, IObjectContrib*, COMRefPtr<ICOFFSymTabRO>&, MOD*);
void __stdcall DiscardSectionPCON(IMAGE*, CON*);
void __stdcall AddWeakExtToList(ST*, MOD*, EXTERNAL*, EXTERNAL*);
void __stdcall ResetWeakExtList(void);
void __stdcall ProcessWeakExtern(IMAGE*, ICOFFSymTabRO*, ICOFFSymRO*, EXTERNAL*, MOD*, bool*, bool, unsigned short);
void __stdcall SaveIDLSymSection(IObjectContrib*, unsigned long);
void __stdcall ProcessIDLSymSection(IMAGE*, IObjectContrib*, CON*, const char*);
void __stdcall ProcessDirectives(IMAGE*, CON*, IObjectContrib*, const char*, NAME_LIST*);
void __stdcall ProcessSectionInModule(IMAGE*, MOD*, int, IObjectContrib*, COMRefPtr<ICOFFSymTabRO>&, NAME_LIST*, Array<CON*>&, bool&);
template<class T> void __stdcall MultiplyDefinedSym(IMAGE*, const wchar_t*, const char*, T*);
template<> void __stdcall MultiplyDefinedSym<MOD>(IMAGE*, const wchar_t*, const char*, MOD*);
template<> void __stdcall MultiplyDefinedSym<CON>(IMAGE*, const wchar_t*, const char*, CON*);
void __stdcall ProcessAbsSymForIlink(IMAGE*, EXTERNAL*, unsigned long, const char*, bool, MOD*);
void __stdcall ProcessInitSymReplacingCommonSym(EXTERNAL*, const char*, bool);
void __stdcall ProcessCommonSymForIlink(IMAGE*, EXTERNAL*, unsigned long, const char*, bool, MOD*);
void __stdcall UpdateExternalSymbol(EXTERNAL*, ST*, CON*, unsigned long, int, unsigned short, MOD*, unsigned short, unsigned int);
void __stdcall SetIdataNullThunkPMOD(MOD*);
ICOFFAuxSym* __stdcall PICOFFAuxSymComFind(MOD*, COMRefPtr<IEnumAuxSym>&, unsigned char);
void __stdcall RemoveAssociativeSymbolComdats(EXTERNAL*);
bool __stdcall FPerAppDomainPickAny(COMRefPtr<ICOFFSymRO>&, MOD*);
void __stdcall ProcessSymbolsInModule(IMAGE*, MOD*, bool*, COMRefPtr<ICOFFSymTabRO>&, unsigned short, bool);
bool __stdcall FIncludeComdatEx(IMAGE*, const wchar_t*, EXTERNAL*, IPublicSym*, unsigned char);
void __stdcall ProcessWeakPublic(ST*, IPublicSym*, EXTERNAL*, MOD*, bool, unsigned short);
void __stdcall ProcessPublicSymbolsInModule(IMAGE*, MOD*, bool*, unsigned short);
void __stdcall BuildPublicSymbolTable(IMAGE*, bool*, MOD*, unsigned short);
void __stdcall BuildExternalSymbolTable(IMAGE*, bool*, MOD*, unsigned short);
COMDAT_ISYMS* __stdcall BuildIsecToIsymMapping(CON*, ICOFFSymTabRO*);
void __stdcall RemoveAssociativeComdats(CON*);
bool __stdcall FIncludeAssocativeComdat(IMAGE*, CON*, int, COMRefPtr<ICOFFAuxSym>&);
bool __stdcall FIncludeAssocativeSymbolComdat(IMAGE*, CON*, int, COMRefPtr<ICOFFAuxSym>&, COMRefPtr<ICOFFSymTabRO>&);
bool __stdcall FIncludeComdat(IMAGE*, CON*, COMRefPtr<ICOFFSymTabRO>&, int, ILinkDataRO**);
unsigned long __stdcall AppendLongName(StringTableBase*, const char*);
void __stdcall AVLRotateLeft(LSL**);
void __stdcall AVLRotateRight(LSL**);
void __stdcall AVLBalance(Array<LSL**>&);
unsigned long __stdcall LookupLongName(StringTableUnique*, const char*);
unsigned long __stdcall SearchLongName(StringTableUnique*, const char*);
int __cdecl Compare(const void*, const void*);
bool __stdcall ReadStringTableMapped(int, long, unsigned long*, char**, unsigned long);
char* __stdcall ReadStringTable(int, const wchar_t*, long, unsigned long*);
_IMAGE_SYMBOL_EX* __stdcall ReadSymbolTableEx(int, unsigned long, unsigned long, bool, bool);
void __stdcall ValidateImportHeader(const wchar_t*, const IMPORT_OBJECT_HEADER*);
void __stdcall ReadFileHeader(int, const wchar_t*, LinkerInputFileHeaderInfo*, _IMAGE_FILE_HEADER*);
void __stdcall WriteFileHeader(int, bool, _IMAGE_FILE_HEADER*, _IMAGE_FILE_HEADER*);
void __stdcall ConvertOHdr64To32(unsigned long, _IMAGE_OPTIONAL_HEADER64*, _IMAGE_OPTIONAL_HEADER*);
void __stdcall ConvertOHdr32To64(unsigned long&, _IMAGE_OPTIONAL_HEADER*, _IMAGE_OPTIONAL_HEADER64*);
void __stdcall ReadOptionalHeader(int, _IMAGE_OPTIONAL_HEADER64&, unsigned long&, unsigned long, _IMAGE_DATA_DIRECTORY*);
void __stdcall WriteRelocations(int, _IMAGE_RELOCATION*, unsigned long);
wchar_t* __stdcall SzModifyFilename(const wchar_t*, const wchar_t*);
void __stdcall PrintLogo(void);
const char* __stdcall SzObjSectionName(const char*, const char*);
unsigned long __stdcall RvaAlign(unsigned long, unsigned long);
void __stdcall AddToLext(LEXT**, EXTERNAL*);
bool __stdcall FValidFileHdr(const wchar_t*, const LinkerInputFileHeaderInfo&);
bool __stdcall FDupFilename(const wchar_t*, ARGUMENT_LIST*, wchar_t*);
void __stdcall CheckDupFilename(const wchar_t*, ARGUMENT_LIST*);
const wchar_t* __stdcall SzSubsystemOption(unsigned short);
unsigned short __stdcall wMachineFromSz(const wchar_t*);
bool __stdcall bv_readBit(void*, unsigned int);
bool __stdcall bv_setAndReadBit(void*, unsigned int);
unsigned long __stdcall CbDefPage(IMAGE*);
void __stdcall EmitHelp(unsigned int, unsigned int);
void __stdcall OnExitCleanup(void);
bool __stdcall MergeIDL(Array<void*>&, Array<int>&, bool, const wchar_t*);
void __stdcall WriteManifest(IMAGE*);
template<class T> T* __stdcall ReadSymbolTableT(int, unsigned long, unsigned long, bool);
template<> _IMAGE_SYMBOL_EX* __stdcall ReadSymbolTableT<_IMAGE_SYMBOL_EX>(int, unsigned long, unsigned long, bool);
template<> _IMAGE_SYMBOL* __stdcall ReadSymbolTableT<_IMAGE_SYMBOL>(int, unsigned long, unsigned long, bool);
template<class A, class B> unsigned int __stdcall TkFromCoffSym(A*, B*);
template<> unsigned int __stdcall TkFromCoffSym<CON, ICOFFSymRO>(CON*, ICOFFSymRO*);
template<> unsigned int __stdcall TkFromCoffSym<CON, ICOFFSymRW>(CON*, ICOFFSymRW*);
void __stdcall ICFAddPCON(CON*);
void __stdcall IncrReviveIgnoredExternal(IMAGE*, EXTERNAL*);

// ---- globals (VA; owner module) ----
extern const wchar_t* szPhase;                                  // 0x4a530c
extern unsigned int g_cbExternal;                               // 0x4a5314
extern bool fPdb;                                               // 0x4a503d
extern bool fTest;                                              // 0x4a58cf
extern bool fNoLogo;                                            // 0x4a5a50
extern bool fMultipleDefinitions;                               // 0x4a5a6f
extern bool g_fPrescanSwitches;                                 // 0x4a5a6e
extern bool g_fLTCG, g_fPGO, g_fPGU, g_fForcePGORepro, g_fVerbose, g_fSawCORMeta, g_fClearLinkRepro, g_fInternalPGI, fUnInitCOM;
extern enum TOOL_TYPE { TOOL_0 } Tool;                          // 0x4a5e94
extern GRP *pgrpFpoData, *pgrpCvTypes, *pgrpCvSymbols, *pgrpCvPTypes;
extern SEC* psecImportDescriptor;
extern IObjHandler2* g_pILHandler;                              // 0x4a5efc
extern MOD* g_pmodCIL;                                          // 0x4a5f00
extern unsigned long UndefinedSymbols;                          // 0x4a5f04
extern ARGUMENT_LIST* pargFirst;                                // 0x4a5f18
extern wchar_t *g_szDefaultPGD, *g_szPGD;
extern NAME_LIST ArchiveFilenameArgumentsPGO, ObjectFilenameArgumentsPGO, FilenameArgumentsPGO, SwitchArgumentsPGO;
extern NAME_LIST ArchiveFilenameArguments, ObjectFilenameArguments, FilenameArguments, LibPaths, SwitchArguments;
extern unsigned long MemberSize, MemberSeekBase;                // 0x4a6230, 0x4a6234
extern int FileWriteHandle;                                     // 0x4a6238
extern void* bvSafeSEH; extern void* bvGprel; extern void* bvBr11Target; extern void* bvBr24Target;
extern wchar_t* szReproDir; extern FILE* pfileReproResponse;
extern const wchar_t* OutFilename;
extern Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > g_mpPextWeak;     // 0x4b2c40
extern IDLStuff g_IDLStuff;                                     // 0x4b2c80
extern Array<ICF_GRP*> g_rgICFGrp;                              // 0x4b2d78
class CCoffContrib {                                            // 0x4a58cc _fRelocsInUse (objfile.obj)
protected:
    static bool _fRelocsInUse;
    friend void __stdcall AddDebugTokenToGraph(IMAGE*, CON*, IObjectContrib*, COMRefPtr<ICOFFSymTabRO>&);
    friend void __stdcall CountRelocsInSection(IMAGE*, CON*, IObjectContrib*, COMRefPtr<ICOFFSymTabRO>&, MOD*);
};

// file-local state of shared.obj (no publics; VAs from the code)
static wchar_t* s_pszNextArg;           // 0x4b304c SzGetArgument's cursor
static WIN32_FIND_DATAW* s_pfd;         // 0x4b3300 _find
static HANDLE s_hFind;                  // 0x4b32fc _find
static Buffer s_bufCmdLine;             // 0x4a5430 command line recorded for the PGO/incremental link
static BLK blkCmdLine;                  // 0x4b2e94 text of the command line (for the logo)
static unsigned int s_cRelocAlloc;      // 0x4b3054 GetTempSectionReloc
static void* s_prgRelocTemp;            // 0x4b3050
static _IMAGE_ARCHIVE_MEMBER_HEADER s_hdrMember;   // 0x4b3e84
static char s_szMemberName[0x11];       // 0x4b3e58
static char s_szSecName[9];             // 0x4b32f0
static BLK g_blkStrTab;                 // 0x4b2e88 [pb only]
static BLK g_blkSymTab;                 // 0x4b2e7c
static BLK g_blkSymTabEx;               // 0x4b305c
static bool s_fStrTabMapped, s_fStrTabRead, s_fSymTabMapped, s_fSymTabAlloc;   // 0x4b2b20..0x4b2b23
static StringTableUnique g_stLongNames; // 0x4b2e44
static bool s_fWeakChanged;             // 0x4b28bf
static bool s_fRestart;                 // 0x4b28bf (same flag)
static void* s_pvTemp;                  // 0x4b2b1c
static GUID s_guidBigObj;               // bigobj class id (constant data)
static void* g_pCOMObj;                 // 0x4a5958
static const char s_szManifestHeader[] = "<?xml version='1.0' encoding='UTF-8' standalone='yes'?>\r\n<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'>\r\n";
static const unsigned int s_cbManifestHeader = sizeof(s_szManifestHeader) - 1;
static unsigned char s_fInit;
static BLK s_blkSyms;
static void BlkAppendWch(BLK* pblk, wchar_t ch)
{
    if (pblk->cbAlloc - pblk->cb < 2)
        GrowBlk(pblk, pblk->cb + 2);
    *(wchar_t*)(pblk->pb + pblk->cb) = ch;
    pblk->cb += 2;
}

// ---- template bodies (instantiated explicitly below at the addresses of their original copies) ----
template<class T> int Array<T>::setSize(unsigned int c)
{
    if (c > 0x20000000)
        return 0;
    if (cAlloc < c) {
        unsigned int n = cAlloc * 3 / 2;
        if (c > n)
            n = c;
        if (n > 0x20000000)
            n = 0x20000000;
        T* pv = (T*)HeapAlloc(Heap::hheap, 0, n * sizeof(T));
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (rg != NULL) {
            for (unsigned int i = 0; i < cItem; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
        rg = pv;
        cAlloc = n;
    }
    cItem = c;
    return 1;
}

#define BIT_SET(iset, i) ((iset).rg[(i) >> 5] |= 1u << ((i) & 0x1f))

template<class K, class V, class H> int Map<K, V, H>::find(K k, unsigned int* pi) const
{
    unsigned int h = ((unsigned int)k >> 3) % rgKey.cItem;
    unsigned int iFree = (unsigned int)-1;
    unsigned int i = h;
    do {
        if (i < isetUsed.cdw * 32 && (isetUsed.rg[i >> 5] & (1u << (i & 0x1f))) != 0) {
            if (rgKey.rg[i] == k) {
                *pi = i;
                return 1;
            }
        } else {
            if (iFree == (unsigned int)-1)
                iFree = i;
            if (i >= isetDeleted.cdw * 32 || (isetDeleted.rg[i >> 5] & (1u << (i & 0x1f))) == 0)
                break;
        }
        i = (i + 1) & -(unsigned int)(i + 1 < rgKey.cItem);
    } while (i != h);
    *pi = iFree;
    return 0;
}

template<class K, class V, class H> int Map<K, V, H>::add(K k, V v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    if (i < isetDeleted.cdw * 32)
        isetDeleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (isetUsed.ensureRoomFor(i))
        BIT_SET(isetUsed, i);
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    return grow();
}

template<class K, class V, class H> int Map<K, V, H>::transfer(K k, V* pv)
{
    unsigned int i;
    find(k, &i);
    if (i < isetDeleted.cdw * 32)
        isetDeleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (isetUsed.ensureRoomFor(i))
        BIT_SET(isetUsed, i);
    rgKey.rg[i] = k;
    rgVal.rg[i] = *pv;
    return grow();
}

template<class K, class V, class H> int Map<K, V, H>::map(K k, V* pv) const
{
    unsigned int i;
    int f = find(k, &i);
    if (f)
        *pv = rgVal.rg[i];
    return f;
}

template<class K, class V, class H> int Map<K, V, H>::contains(K k) const
{
    unsigned int i;
    return find(k, &i);
}

// grows (rehashes into a table 4/3 as large) once the load passes 2/3
template<class K, class V, class H> int Map<K, V, H>::grow()
{
    cItems++;
    if (rgKey.cItem * 2 / 3 + 1 <= cItems) {
        Map<K, V, H> mapNew(cItems);
        unsigned int cNew = (((rgKey.cItem * 2) * 2 / 3) & ~1u) + 2;
        if (cNew > 0x20000000 || !mapNew.rgKey.setSize(cNew) || cNew > 0x1fffffff || !mapNew.rgVal.setSize(cNew))
            return 0;
        for (unsigned int i = 0; i < rgKey.cItem; i++) {
            if (i < isetUsed.cdw * 32 && (isetUsed.rg[i >> 5] & (1u << (i & 0x1f))) != 0) {
                if (!mapNew.transfer(rgKey.rg[i], &rgVal.rg[i]))
                    return 0;
            }
        }
        swap(mapNew);
    }
    return 1;
}

// @ 0x0048aa70
// splits the next argument off a command string (strtok-like); `"` quotes are removed, *pfQuoted set
wchar_t* SzGetArgument(wchar_t* sz, bool* pfQuoted)
{
    for (;;) {
        if (pfQuoted)
            *pfQuoted = false;
        if (sz)
            s_pszNextArg = sz;
        if (*s_pszNextArg == 0) {
            s_pszNextArg = NULL;
            return NULL;
        }
        while (iswspace(*s_pszNextArg)) {
            s_pszNextArg++;
            if (*s_pszNextArg == 0) {
                s_pszNextArg = NULL;
                return NULL;
            }
        }
        wchar_t* szStart = s_pszNextArg;
        if (*s_pszNextArg == 0) {
            s_pszNextArg = NULL;
            return NULL;
        }
        wchar_t* pch = s_pszNextArg;
        do {
            if (iswspace(*s_pszNextArg))
                break;
            if (*s_pszNextArg == L'"') {
                memmove(s_pszNextArg, s_pszNextArg + 1, (wcslen(s_pszNextArg + 1) + 1) * 2);
                wchar_t* pchQuote = wcschr(s_pszNextArg, L'"');
                pch = s_pszNextArg;
                if (pchQuote) {
                    memmove(pchQuote, pchQuote + 1, (wcslen(pchQuote + 1) + 1) * 2);
                    pch = pchQuote;
                    s_pszNextArg = pchQuote;
                    if (pfQuoted)
                        *pfQuoted = true;
                }
            } else {
                s_pszNextArg++;
                pch = s_pszNextArg;
            }
        } while (*pch != 0);
        if (*pch != 0) {
            *pch = 0;
            s_pszNextArg = pch + 1;
        }
        if (*szStart != 0)
            return szStart;
        sz = NULL;
    }
}

// @ 0x0048abe0
const char* SzNameFromISec(IMAGE* pimage, int isec)
{
    SEC* psec = pimage->PsecFindIsec(isec);
    if (psec != NULL)
        return psec->szName;
    return "";
}

// @ 0x0048ac00
// FindFirstFile/FindNextFile iterator over non-directories: szPattern starts a search, NULL continues it
wchar_t* _find(const wchar_t* szPattern)
{
    if (szPattern != NULL) {
        if (s_pfd == NULL)
            s_pfd = (WIN32_FIND_DATAW*)PvAllocInl(sizeof(WIN32_FIND_DATAW));
        if (s_hFind != NULL) {
            FindClose(s_hFind);
            s_hFind = NULL;
        }
        s_hFind = FindFirstFileW(szPattern, s_pfd);
        if (s_hFind == INVALID_HANDLE_VALUE) {
            s_hFind = NULL;
            return NULL;
        }
        if (!(s_pfd->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            return s_pfd->cFileName;
    }
    while (FindNextFileW(s_hFind, s_pfd)) {
        if (!(s_pfd->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            return s_pfd->cFileName;
    }
    FindClose(s_hFind);
    s_hFind = NULL;
    return NULL;
}

// @ 0x0048acc0
// expands a wildcard argument: every matching file goes through ProcessArgument
void ProcessWildCards(const wchar_t* szPattern)
{
    wchar_t szDrive[4];
    wchar_t szDir[256];
    wchar_t szPath[260];
    _wsplitpath_s(szPattern, szDrive, 3, szDir, 256, NULL, 0, NULL, 0);
    wchar_t* szName = _find(szPattern);
    while (szName != NULL) {
        _wmakepath_s(szPath, 260, szDrive, szDir, szName, NULL);
        ProcessArgument(szPath, true, false);
        szName = _find(NULL);
    }
}

// @ 0x0048ad70
// looks szFile up in each /LIBPATH directory; the first that exists is returned in szOut
bool FSearchLibPath(const wchar_t* szFile, wchar_t* szOut, unsigned int)
{
    ARGUMENT_LIST* parg = LibPaths.pargFirst;
    for (unsigned int i = 0; i < LibPaths.cArg; i++) {
        const wchar_t* szDir = parg->parp->szDir;
        if (parg->parp->fValid != 0) {
            size_t cchDir = wcslen(szDir);
            unsigned int cch = wcslen(szFile) + cchDir;
            bool fSlash;
            if (cchDir == 0 || szDir[cchDir - 1] == L'\\') {
                fSlash = false;
            } else {
                fSlash = true;
                cch++;
            }
            if (cch < 260) {
                wcscpy_s(szOut, 260, szDir);
                if (fSlash) {
                    szOut[cchDir] = L'\\';
                    cchDir++;
                }
                wcscpy_s(szOut + cchDir, 260 - cchDir, szFile);
                if (_waccess(szOut, 0) == 0)
                    return true;
            }
        }
        parg = parg->pargNext;
    }
    return false;
}

// @ 0x0048ae90
// finds an input file: as given, with szExt added, in the /LIBPATH directories, then on %LIB%
wchar_t* SzSearchLibEnv(const wchar_t* szFile, const wchar_t* szExt, bool* pfFound)
{
    wchar_t szDrive[4];
    wchar_t szFound[260];
    wchar_t szFname[256];
    wchar_t szExtOrig[256];
    wchar_t szDir[256];
    wchar_t szPath[260];
    const wchar_t* szResult = szFile;

    if (pfFound)
        *pfFound = true;
    _wsplitpath_s(szFile, szDrive, 3, szDir, 256, szFname, 256, szExtOrig, 256);
    if (szExt != NULL && szExtOrig[0] == L'\0') {
        _wmakepath_s(szPath, 260, szDrive, szDir, szFname, szExt);
        szResult = szPath;
    }
    if (_waccess(szResult, 0) != 0) {
        if (szDrive[0] != L'\0' || szDir[0] != L'\0'
            || (!FSearchLibPath(szResult, szFound, 260)
                && (_wsearchenv_s(szResult, L"LIB", szFound, 260), szFound[0] == L'\0'))) {
            if (pfFound)
                *pfFound = false;
        } else {
            szResult = szFound;
        }
    }
    return SzDup(szResult);
}

// @ 0x0048afb0
// appends ` "arg"` to the command line recorded for the PGO/incremental link
void AppendArg(const wchar_t* szArg)
{
    wchar_t chSpace = L' ';
    wchar_t chQuote = L'"';
    s_bufCmdLine.Append((unsigned char*)&chSpace, 2, NULL);
    s_bufCmdLine.Append((unsigned char*)&chQuote, 2, NULL);
    s_bufCmdLine.Append((unsigned char*)szArg, wcslen(szArg) * 2, NULL);
    s_bufCmdLine.Append((unsigned char*)&chQuote, 2, NULL);
}

// @ 0x0048b030
void IMAGE::SaveIncrCmdLine(void)
{
    if (IMG_szIncrCmdLine(this) == NULL && fINCR) {
        unsigned int cb = s_bufCmdLine.pbEnd - s_bufCmdLine.pbStart;
        IMG_szIncrCmdLine(this) = (wchar_t*)Malloc(cb + 2);
        memcpy(IMG_szIncrCmdLine(this), s_bufCmdLine.pbStart, cb);
        IMG_szIncrCmdLine(this)[cb / 2] = 0;
    }
}

// @ 0x0048b080
// handles one command-line argument: a switch (-x / /x), or a file name (object, archive, wildcard, other)
void ProcessArgument(wchar_t* szArg, bool fDup, bool fPgo)
{
    NAME_LIST* pnl;
    wchar_t* sz;
    bool fFound;
    wchar_t szDefPgd[260];
    struct _stat64i32 st;

    if (!g_fPrescanSwitches && !fPgo) {
        AppendArg(szArg);
        if ((g_szPGD == NULL || lstrcmpiW(szArg, g_szPGD) != 0) && _wcsnicmp(szArg + 1, L"pgd:", 4) != 0)
            AppendPogoLinkInfo(szArg);
    }
    if (szArg[0] == L'/' || szArg[0] == L'-') {
        sz = szArg + 1;
        bool fLibPath = false;
        if (!fPgo) {
            fLibPath = _wcsnicmp(sz, L"libpath:", 8) == 0;
            bool fPrescan = fLibPath || _wcsnicmp(sz, L"linkrepro:", 10) == 0;
            if (g_fPrescanSwitches != fPrescan)
                return;
        }
        if (g_fPrescanSwitches) {
            if (!fLibPath) {
                szReproDir = Strdup(szArg);
                return;
            }
            if (fDup)
                sz = SzDup(szArg);
            AddArgumentToList(NULL, &LibPaths, sz, szArg);
            return;
        }
        if (fPgo) {
            if (_wcsnicmp(sz, L"pchmap", 6) == 0 || _wcsnicmp(sz, L"b2", 2) == 0
                || _wcsnicmp(sz, L"d2", 2) == 0 || _wcsnicmp(sz, L"linkrepro", 9) == 0)
                return;
            pnl = &SwitchArgumentsPGO;
        } else {
            if (g_fPGU || _wcsicmp(sz, L"ltcg:pgupdate") == 0 || _wcsicmp(sz, L"ltcg:pgu") == 0)
                g_fPGU = true;
            else
                g_fPGU = false;
            if (g_fPGO || g_fPGU || _wcsicmp(sz, L"pgo") == 0 || _wcsicmp(sz, L"ltcg:pgoptimize") == 0
                || _wcsicmp(sz, L"ltcg:pgo") == 0)
                g_fPGO = true;
            else
                g_fPGO = false;
            if (g_fLTCG || _wcsnicmp(sz, L"ltcg", 4) == 0)
                g_fLTCG = true;
            else
                g_fLTCG = false;
            if (_wcsnicmp(sz, L"pgd", 3) == 0)
                g_szPGD = Strdup(szArg);
            if (g_fForcePGORepro || _wcsicmp(sz, L"force:pgorepro") == 0)
                g_fForcePGORepro = true;
            else
                g_fForcePGORepro = false;
            if (g_szPGD == NULL && g_szDefaultPGD == NULL && _wcsnicmp(sz, L"out", 3) == 0) {
                // default PGD name: the /OUT: file's base name + ".pgd"
                _wsplitpath_s(szArg + 5, NULL, 0, NULL, 0, szDefPgd, 272, NULL, 0);
                wcscat_s(szDefPgd, 272, L".pgd");
                g_szDefaultPGD = Strdup(szDefPgd);
            }
            pnl = &SwitchArguments;
        }
        if (sz[0] == L'?' && szArg[2] != 0)
            sz = szArg + 2;
        if (fDup)
            sz = SzDup(szArg);
    } else {
        if (g_fPrescanSwitches)
            return;
        if (wcspbrk(szArg, L"?*") != NULL) {
            ProcessWildCards(szArg);
            return;
        }
        sz = SzSearchLibEnv(szArg, NULL, &fFound);
        if (Tool == 3 || Tool == 4 || Tool == 1) {
            if (_wstat64i32(sz, &st) == -1) {
                pnl = fPgo ? &ObjectFilenameArgumentsPGO : &ObjectFilenameArguments;
            } else {
                int fd = FileOpen(sz, 0, 0, 0);
                if (IsArchiveFile(fd))
                    pnl = fPgo ? &ArchiveFilenameArgumentsPGO : &ArchiveFilenameArguments;
                else
                    pnl = fPgo ? &ObjectFilenameArgumentsPGO : &ObjectFilenameArguments;
                FileClose(fd, false);
            }
        } else if (fPgo) {
            if (g_fPGU && !fFound)
                return;
            pnl = &FilenameArgumentsPGO;
        } else {
            pnl = &FilenameArguments;
        }
    }
    // trim trailing blanks, then append to the list
    wchar_t* pchEnd = sz + wcslen(sz);
    while (sz < pchEnd && pchEnd[-1] == L' ')
        pchEnd--;
    *pchEnd = 0;
    ARGUMENT_LIST* parg = (ARGUMENT_LIST*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(ARGUMENT_LIST));
    if (parg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    parg->pmod = NULL;
    parg->szArg = sz;
    parg->szOrig = sz;
    if (pnl->pargFirst == NULL)
        pnl->pargFirst = parg;
    else
        pnl->pargLast->pargNext = parg;
    pnl->cArg++;
    bool fFirst = pargFirst == NULL;
    pnl->pargLast = parg;
    if (fFirst && pnl != &SwitchArguments)
        pargFirst = parg;
}

// @ 0x0048b5a0
// splits a command string (a response-file line or an environment variable) and processes each argument
void ParseCommandString(wchar_t* szCmd)
{
    bool fQuoted;
    wchar_t* szArg = SzGetArgument(szCmd, &fQuoted);
    if (szArg == NULL)
        return;
    do {
        if (!g_fPrescanSwitches) {
            // keep the original text in the command-line buffer
            if (fQuoted)
                BlkAppendWch(&blkCmdLine, L'"');
            unsigned int cb = wcslen(szArg) * 2;
            if (cb > blkCmdLine.cbAlloc - blkCmdLine.cb)
                GrowBlk(&blkCmdLine, blkCmdLine.cb + cb);
            memcpy(blkCmdLine.pb + blkCmdLine.cb, szArg, cb);
            blkCmdLine.cb += cb;
            if (fQuoted)
                BlkAppendWch(&blkCmdLine, L'"');
            BlkAppendWch(&blkCmdLine, L' ');
        }
        ProcessArgument(szArg, true, false);
        szArg = SzGetArgument(NULL, &fQuoted);
    } while (szArg != NULL);
    if (!g_fPrescanSwitches)
        BlkAppendWch(&blkCmdLine, L'\n');
}

// @ 0x0048b750
void PrintCommandLine(const wchar_t** rgsz)
{
    for (int i = 1; rgsz[i] != NULL; i++)
        StdOutPrintf(L" %s\n", rgsz[i]);
}

// @ 0x0048b780
// reads a response file (@file; "-" is stdin) line by line, growing the line buffer for long lines
void ProcessCommandFile(const wchar_t* szFile)
{
    FILE* pfile;
    if (wcscmp(szFile, L"-") == 0) {
        pfile = stdin;
    } else {
        pfile = _wfsopen(szFile, L"rt,ccs=unicode", _SH_DENYWR);
        if (pfile == NULL)
            Fatal(NULL, 0x450, szFile);
    }
    wchar_t* szLine = (wchar_t*)PvAllocInl(0x8000);
    unsigned int cch = 0x4000;
    long ibLine = ftell(pfile);
    wchar_t* sz = fgetws(szLine, 0x4000, pfile);
    while (sz != NULL) {
        unsigned int cchLine = wcslen(szLine);
        if (cchLine < cch - 1) {
            if (szLine[cchLine - 1] == L'\n')
                szLine[cchLine - 1] = L'\0';
            ParseCommandString(szLine);
            ibLine = ftell(pfile);
            cchLine = cch;
        } else {
            if (szLine[cchLine - 1] == L'\n') {
                szLine[cchLine - 1] = L'\0';
                ParseCommandString(szLine);
                ibLine = ftell(pfile);
                cchLine = cch;
            } else {
                // line longer than the buffer: grow it and read the line again
                if (cch >= 0x20000)
                    Fatal(szFile, 0x492, cch - 1);
                if (fseek(pfile, ibLine, SEEK_SET) != 0)
                    Fatal(szFile, 0x492, cch - 1);
                cchLine = cch * 2;
                if (szLine == NULL)
                    szLine = (wchar_t*)HeapAlloc(Heap::hheap, 0, cch * 4);
                else
                    szLine = (wchar_t*)HeapReAlloc(Heap::hheap, 0, szLine, cch * 4);
                if (szLine == NULL)
                    Fatal(NULL, LNK_OUTOFMEMORY);
            }
        }
        sz = fgetws(szLine, cchLine, pfile);
        cch = cchLine;
    }
    HeapFree(Heap::hheap, 0, szLine);
    StdOutFlush();
    if (pfile != stdin)
        fclose(pfile);
}

// @ 0x0048b960
// first pass over the command line: only /LIBPATH and /LINKREPRO are processed
void PrescanCommandLine(int argc, wchar_t* const* const argv, const wchar_t* szEnvPre, const wchar_t* szEnvPost)
{
    g_fPrescanSwitches = true;
    ParseCommandLine(argc, argv, szEnvPre, szEnvPost, false);
    g_fPrescanSwitches = false;
    ARGUMENT_LIST* parg = LibPaths.pargFirst;
    for (unsigned int i = 0; i < LibPaths.cArg; i++) {
        parg->parp = ParpParseSz(NULL, parg->szArg);
        if (parg->parp->fValid == 0)
            Warning(NULL, 0x1009, parg->szArg);
        parg = parg->pargNext;
    }
}

// @ 0x0048b9d0
// processes %szEnvPre%, the arguments, then %szEnvPost%
void ParseCommandLine(int argc, wchar_t* const* const argv, const wchar_t* szEnvPre, const wchar_t* szEnvPost, bool fPgo)
{
    wchar_t* szEnv;
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"ParseCommandLine";
    if (szEnvPre != NULL) {
        szEnv = NULL;
        _wdupenv_s(&szEnv, NULL, szEnvPre);
        if (szEnv != NULL) {
            ParseCommandString(szEnv);
            free(szEnv);
        }
    }
    pargFirst = NULL;
    for (int i = 1; i < argc; i++) {
        wchar_t* szArg = argv[i];
        if (szArg[0] == L'@') {
            if (szArg[1] == 0)
                Fatal(NULL, 0x513);
            ProcessCommandFile(szArg + 1);
        } else {
            ProcessArgument(szArg, false, fPgo);
        }
    }
    if (szEnvPost != NULL) {
        szEnv = NULL;
        _wdupenv_s(&szEnv, NULL, szEnvPost);
        if (szEnv != NULL) {
            ParseCommandString(szEnv);
            free(szEnv);
        }
    }
    szPhase = szPhaseSave;
}

// @ 0x0048bad0
void AddArgumentToList(MOD* pmod, NAME_LIST* pnl, const wchar_t* szArg, const wchar_t* szOrig)
{
    ARGUMENT_LIST* parg = (ARGUMENT_LIST*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(ARGUMENT_LIST));
    if (parg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    parg->pmod = pmod;
    parg->szArg = szArg;
    parg->szOrig = szOrig;
    if (pnl->pargFirst == NULL)
        pnl->pargFirst = parg;
    else
        pnl->pargLast->pargNext = parg;
    pnl->cArg++;
    bool fFirst = pargFirst == NULL;
    pnl->pargLast = parg;
    if (fFirst && pnl != &SwitchArguments)
        pargFirst = parg;
}

// @ 0x0048bb40
void FreeArgumentList(NAME_LIST* pnl)
{
    if (pnl->cArg != 0) {
        ARGUMENT_LIST* parg = pnl->pargFirst;
        while (parg != NULL) {
            ARGUMENT_LIST* pargNext = parg->pargNext;
            HeapFree(Heap::hheap, 0, parg);
            parg = pargNext;
        }
        pnl->cArg = 0;
        pnl->pargLast = NULL;
        pnl->pargFirst = NULL;
    }
}

// @ 0x0048bb80
void AddUtf8Argument(MOD* pmod, UTF8_NAME_LIST* pnl, const wchar_t* szArg)
{
    char* szUtf8 = SzUtf8Dup(szArg);
    UTF8_ARGUMENT* parg = (UTF8_ARGUMENT*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(UTF8_ARGUMENT));
    if (parg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    parg->pmod = pmod;
    parg->szArg = szArg;
    parg->szUtf8 = szUtf8;
    if (pnl->pargFirst == NULL) {
        pnl->cArg++;
        pnl->pargFirst = parg;
        pnl->pargLast = parg;
        return;
    }
    pnl->pargLast->pargNext = parg;
    pnl->cArg++;
    pnl->pargLast = parg;
}

// @ 0x0048bbe0
void STR_LIST::AddToList(const wchar_t* sz)
{
    STR_NODE* pnode = (STR_NODE*)Malloc(sizeof(STR_NODE));
    pnode->sz = sz;
    pnode->pnodeNext = NULL;
    if (pnodeFirst == NULL) {
        cNode++;
        pnodeFirst = pnode;
        pnodeLast = pnode;
        return;
    }
    pnodeLast->pnodeNext = pnode;
    cNode++;
    pnodeLast = pnode;
}

// @ 0x0048bc20
// true if the file starts with "!<arch>\n"; sets MemberSeekBase past it
bool IsArchiveFile(int fd)
{
    char rgb[8];
    FileRead(fd, rgb, 8);
    if (memcmp(rgb, "!<arch>\n", 8) == 0) {
        MemberSeekBase = 8;
        return true;
    }
    return false;
}

// @ 0x0048bd30
const wchar_t* SzMachine(unsigned long wMachine)
{
    switch (wMachine) {
    case 0x14c:  return L"X86";
    case 0x166:  return L"MIPS";
    case 0x1a6:  return L"SH4";
    case 0x1c0:  return L"ARM";
    case 0x1c2:  return L"THUMB";
    case 0x200:  return L"IA64";
    case 0x266:  return L"MIPS16";
    case 0x366:  return L"MIPSFPU";
    case 0x466:  return L"MIPSFPU16";
    case 0xebc:  return L"EBC";
    case 0x8664: return L"x64";
    }
    return L"UNKNOWN";
}


// @ 0x0048be50
// sets the image's target machine from a module's; compatible mixes (ARM/THUMB, MIPS/MIPS16, MIPSFPU/MIPSFPU16)
// widen it, anything else is the "conflicts with target machine type" error
void IMAGE::SetMachine(const wchar_t* szFile, unsigned short wMachine, bool)
{
    bool fIncr = fINCR;
    unsigned short wCur = IMG_wMachine(this);
    if (wCur == 0) {
        if (wMachine == 0x1c0)
            wMachine = 0x1c2;
        IMG_wMachine(this) = wMachine;
        if (fIncr)
            return;
        g_cbExternal = 0x2c;
        return;
    }
    if (wCur == wMachine)
        return;
    switch (wMachine) {
    case 0x14c:
    case 0x1a6:
    case 0x200:
    case 0xebc:
    case 0x8664:
        break;
    case 0x166:
        if (wCur == 0x266)
            return;
        break;
    case 0x1c0:
        if (wCur == 0x1c2)
            return;
        break;
    case 0x1c2:
        if (wCur == 0x1c0 && (IMG_flags(this) & 0x200) == 0) {
            IMG_wMachine(this) = 0x1c2;
            return;
        }
        break;
    case 0x266:
        if (wCur == 0x166 && (IMG_flags(this) & 0x200) == 0) {
            IMG_wMachine(this) = 0x266;
            return;
        }
        break;
    case 0x366:
        if (wCur == 0x466)
            return;
        break;
    case 0x466:
        if (wCur == 0x366 && (IMG_flags(this) & 0x200) == 0) {
            IMG_wMachine(this) = 0x466;
            return;
        }
        break;
    default:
        Fatal(szFile, 0x459, (unsigned int)wMachine);
    }
    Fatal(szFile, 0x458, SzMachine(wMachine), SzMachine(wCur));
}

// @ 0x0048c000
// reads an archive's linker members: the first ("/": big-endian symbol offsets and names), the second
// (sorted member offsets/indices, flag 1) and the long-names member ("//")
void LIB::ReadSpecialLinkerInterfaceMembers(int fd)
{
    MemberSeekBase = 8;
    MemberSize = 0;
    _IMAGE_ARCHIVE_MEMBER_HEADER* phdr = ReadArchiveMemberHeader(fd);
    if (memcmp(phdr->Name, IMAGE_ARCHIVE_LINKER_MEMBER, 16) != 0) {
        if (Tool != 4)
            Warning(LIB_szName(this), 0xfa3);
        return;
    }
    unsigned long cbRaw;
    FileRead(fd, &cbRaw, 4);
    unsigned int cSym = _byteswap_ulong(cbRaw);
    LIB_cSymbols(this) = cSym;
    long ibAfterCount = FileTell(fd);
    unsigned long ibNext = MemberSize + MemberSeekBase;
    if (ibNext & 1)
        ibNext++;
    FileSeek(fd, ibNext, SEEK_SET);
    _IMAGE_ARCHIVE_MEMBER_HEADER hdr2;
    FileRead(fd, &hdr2, sizeof(hdr2));
    long cbFile = FileLength(fd);
    long cbNames;
    if (memcmp(hdr2.Name, IMAGE_ARCHIVE_LINKER_MEMBER, 16) == 0) {
        // second linker member: member offsets, then name indices
        ReadArchiveMemberHeader(fd);
        LIB_flags(this) |= 1;
        unsigned long cMembers;
        FileRead(fd, &cMembers, 4);
        if ((unsigned long)(cbFile - FileTell(fd)) / 4 < cMembers)
            Fatal(LIB_szName(this), 0x467);
        LIB_rgibMember(this) = PvAlloc<unsigned long>(cMembers);
        FileRead(fd, LIB_rgibMember(this), cMembers * 4);
        unsigned long cIndex;
        FileRead(fd, &cIndex, 4);
        if ((unsigned long)(cbFile - FileTell(fd)) / 2 < cIndex)
            Fatal(LIB_szName(this), 0x467);
        LIB_rgwIndex(this) = PvAlloc<unsigned short>(cIndex);
        FileRead(fd, LIB_rgwIndex(this), cIndex * 2);
        for (unsigned int i = 0; i < cIndex; i++) {
            if (cMembers < LIB_rgwIndex(this)[i])
                Fatal(LIB_szName(this), 0x467);
        }
        cbNames = ((MemberSize + ibNext) - FileTell(fd)) + 0x3c;
    } else {
        FileSeek(fd, ibAfterCount, SEEK_SET);
        if ((unsigned long)(cbFile - FileTell(fd)) / 4 < cSym)
            Fatal(LIB_szName(this), 0x467);
        LIB_rgibMember(this) = PvAlloc<unsigned long>(cSym);
        FileRead(fd, LIB_rgibMember(this), cSym * 4);
        cbNames = (MemberSize - FileTell(fd)) + 0x44;
    }
    // symbol names: one block of NUL-terminated strings, rgszSym points into it
    LIB_pbNames(this) = (char*)PvAlloc(cbNames);
    FileRead(fd, LIB_pbNames(this), cbNames);
    LIB_rgszSym(this) = (const char**)PvAlloc<unsigned long>(cSym);
    char* pch = LIB_pbNames(this);
    char* pchEnd = pch + cbNames;
    for (unsigned int i = 0; i < LIB_cSymbols(this); i++) {
        LIB_rgszSym(this)[i] = pch;
        char ch;
        do {
            if (pchEnd <= pch)
                Fatal(LIB_szName(this), 0x467);
            ch = *pch++;
        } while (ch != '\0');
    }
    // long-names member
    ibNext = MemberSeekBase + MemberSize;
    if (ibNext & 1)
        ibNext++;
    FileSeek(fd, ibNext, SEEK_SET);
    _IMAGE_ARCHIVE_MEMBER_HEADER hdr3;
    FileRead(fd, &hdr3, sizeof(hdr3));
    if (memcmp(hdr3.Name, IMAGE_ARCHIVE_LONGNAMES_MEMBER, 16) == 0) {
        ReadArchiveMemberHeader(fd);
        if ((unsigned long)(cbFile - FileTell(fd)) < MemberSize)
            Fatal(LIB_szName(this), 0x467);
        char* pchLong = (char*)PvAlloc(MemberSize + 1);
        FileRead(fd, pchLong, MemberSize);
        LIB_szLongNames(this) = pchLong;
        pchLong[MemberSize] = '\0';
        char* pchLongEnd = pchLong + MemberSize;
        for (char* p = pchLong; p < pchLongEnd; p++) {
            if (*p == '\n') {
                *p = '\0';
                if (pchLong < p && p[-1] == '/')
                    p[-1] = '\0';
            }
        }
    } else {
        LIB_szLongNames(this) = NULL;
    }
}

// @ 0x0048c5b0
// positions at the next archive member header (2-byte aligned after the previous member), reads and returns it;
// MemberSize becomes the member's size and MemberSeekBase the offset of its data
_IMAGE_ARCHIVE_MEMBER_HEADER* ReadArchiveMemberHeader(int fd)
{
    unsigned int ib = MemberSeekBase + MemberSize;
    if (ib & 1)
        ib++;
    FileSeek(fd, ib, SEEK_SET);
    FileRead(fd, &s_hdrMember, 0x3c);
    MemberSeekBase = ib + 0x3c;
    if (sscanf_s((const char*)s_hdrMember.Size, "%u", &MemberSize) != 1)
        MemberSize = 0;
    return &s_hdrMember;
}

// @ 0x0048c6c0
// the member's file name: "/nnn" is an offset into the long-names member, "name/" is a short name
wchar_t* ExpandMemberName(const char* szHdrName, unsigned char* pbLongNames)
{
    char* sz;
    char* pch;
    strncpy_s(s_szMemberName, 0x11, szHdrName, _TRUNCATE);
    if (s_szMemberName[0] == '/') {
        if (s_szMemberName[1] != ' ' && s_szMemberName[1] != '/') {
            pch = strchr(s_szMemberName, ' ');
            if (pch == NULL)
                return NULL;
            *pch = '\0';
            sz = (char*)pbLongNames + atoi(&s_szMemberName[1]);
            goto done;
        }
        pch = strchr(s_szMemberName, ' ');
    } else {
        pch = strrchr(s_szMemberName, '/');
    }
    if (pch == NULL)
        return NULL;
    *pch = '\0';
    sz = s_szMemberName;
done:
    if (!FUTF8(sz))
        return WszDupSz(sz);
    return WszDupUtf8(sz);
}

// @ 0x0048c770
// text of the function a reference to pext lies in (for the "unresolved external symbol ... referenced in
// function" message); NULL when unknown
wchar_t* SzRefFunc(ST* pst, EXTERNAL* pext, MOD* pmod)
{
    COMRefPtr<ILinkDataRO> pld;
    if (ST_fHaveSymTab(pst)) {
        void* psymtab = ST_psymtab(pst);
        int hr = VCALL(psymtab, 0x44, int (__stdcall*)(void*, unsigned long, int, void**),
                       EXT_isym(pext), 0, (void**)&pld.p);
        if (hr >= 0) {
            if (hr == 1) {
                if (!g_fSawCORMeta)
                    return NULL;
                pld = NULL;
                hr = SzRefFuncToken(pst, pext, pmod, &pld.p);
                if (hr < 0 || hr == 1)
                    return NULL;
            }
            const char* szFunc;
            if (VCALL(pld.p, 0xc, int (__stdcall*)(void*, const char**), &szFunc) < 0)
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            if (pext == NULL)
                return NULL;
            return SzOutputSymbolName(szFunc, true);
        }
    }
    return NULL;
}

// @ 0x0048c8e0
// "unresolved external symbol" errors, one per referencing module, for each undefined extern of the table
void ST::PrintUndefinedExternals(bool fSuppressRefFunc)
{
    EXTERNAL* pext = ST_pextFirst(this);
    for (;;) {
        EXTERNAL* pextNext;
        const char* szName;
        do {
            if (pext == NULL) {
                AllowInserts();
                return;
            }
            pextNext = EXT_pextNext(pext);
            unsigned int flags = EXT_flags(pext);
            if ((flags & 0x100) != 0 || (flags & 1) != 0) {
                pext = pextNext;
                continue;
            }
            break;
        } while (true);
        szName = EXT_szLong(pext);
        if (szName == NULL) {
            szName = ST_pbNames(this) + EXT_ibName(pext);
        } else if ((EXT_flags(pext) & 0x200) != 0) {
            szName = strchr(szName, '.') + 1;
            if (*szName == '#')
                szName = ST_pbNames(this) + EXT_ibName(pext);
        }
        UndefinedSymbols++;
        EXTERNAL* pextCur = pext;
        wchar_t* szOut = SzOutputSymbolName(szName, true);
        bool fRefFunc = false;
        ENM_MOD_EXT enm;
        InitEnmModExt(&enm, pextCur);
        if (FNextEnmModExt(&enm)) {
            do {
                if (strncmp(szName, "___@@_PchSym_@", 14) == 0 || strncmp(szName, "__@@_PchSym_@", 13) == 0) {
                    ENM_pmod(&enm)->Error(0x7db);
                    break;
                }
                wchar_t* szFunc;
                if (fIncrDbFile || fSuppressRefFunc || fRefFunc || ENM_pmod(&enm) == g_pmodCIL
                    || (szFunc = SzRefFunc(this, pextCur, ENM_pmod(&enm))) == NULL) {
                    ENM_pmod(&enm)->Error(0x7d1, szOut);
                } else {
                    ENM_pmod(&enm)->Error(0x7e3, szOut, szFunc);
                    fRefFunc = true;
                    HeapFree(Heap::hheap, 0, szFunc);
                }
            } while (FNextEnmModExt(&enm));
        } else {
            Error(NULL, 0x7d1, szOut);
        }
        HeapFree(Heap::hheap, 0, szOut);
        if (fCtrlCSignal)
            BadExitCleanup();
        pext = pextNext;
    }
}

// @ 0x0048cab0
// finds the archive member that defines szSym; sets MemberSeekBase to its offset
bool LIB::FGetMember(const char* szSym, unsigned long* pib)
{
    if ((LIB_flags(this) & 1) != 0) {
        // second linker member: names are sorted
        const char** psz = (const char**)bsearch(&szSym, LIB_rgszSym(this), LIB_cSymbols(this), 4, Compare);
        if (psz == NULL)
            return false;
        MemberSeekBase = LIB_rgibMember(this)[LIB_rgwIndex(this)[psz - LIB_rgszSym(this)]];
        return true;
    }
    for (unsigned int i = 0; i < LIB_cSymbols(this); i++) {
        if (strcmp(LIB_rgszSym(this)[i], szSym) == 0) {
            MemberSeekBase = _byteswap_ulong(LIB_rgibMember(this)[i]);
            return true;
        }
    }
    return false;
}


// @ 0x0048cb90
// pulls the archive members that define currently-undefined externals into the link (one sweep over the
// undefined list; *pfNone is set when a symbol is not in this archive, *pfAdded when a member was loaded).
// DRAFT: the error/verbose paths and the incremental-link bookkeeping are condensed.
void LIB::Search(IMAGE* pimage, bool* pfAdded, bool* pfNone, bool fOne, bool fSkipInit)
{
    const wchar_t* szPhaseSave;
    if ((IMG_flags(pimage) & 4) != 0)
        return;
    szPhaseSave = szPhase;
    szPhase = L"LIB::Search";
    if (LIB_szName(this) != NULL && (LIB_flagsB(this) & 1) != 0) {
        if (fStdOutConsole)
            _cputws(L"    ");
        else
            fputws(L"    ", pfileStdOut);
        Message(0x2331, LIB_szName(this));
    }
    *pfNone = false;
    ST* pst = IMG_pst(pimage);
    EXTERNAL* pext = ST_pextFirst(pst);
    for (;;) {
        EXTERNAL* pextCur;
        do {
            pextCur = pext;
            if (pextCur == NULL) {
                szPhase = szPhaseSave;
                return;
            }
            pext = EXT_pextNext(pextCur);
        } while ((EXT_flags(pextCur) & 0x4140) != 0 || EXT_isec(pextCur) != 0 || EXT_ulValue(pextCur) != 0);
        const char* szSym = ST_pbNames(pst) + EXT_ibName(pextCur);
        unsigned long ibMember;
        if (!FGetMember(szSym, &ibMember)) {
            *pfNone = true;
            continue;
        }
        if (fINCR) {
            LIBSYM* p = (LIBSYM*)Malloc(8);
            p->pext = pextCur;
            p->pnext = IMG_plibsyms(pimage);
            IMG_plibsyms(pimage) = p;
        }
        if (g_fVerbose) {
            wchar_t* szOut = SzOutputSymbolName(szSym, true);
            StdOutPuts(L"    ");
            Message(0x2332, szOut);
            HeapFree(Heap::hheap, 0, szOut);
            ENM_MOD_EXT enm;
            InitEnmModExt(&enm, pextCur);
            while (FNextEnmModExt(&enm)) {
                if (fStdOutConsole)
                    _cputws(L"        ");
                else
                    fputws(L"        ", pfileStdOut);
                wchar_t szCom[524];
                Message(0x2333, ENM_pmod(&enm)->SzComName(szCom, 524));
            }
        }
        IMG_flags(pimage) |= 2;
        int fd = FileOpen(LIB_szName(this), 0, 0, 0);
        MemberSize = 0;
        unsigned int cbFile = FileLength(fd);
        if (cbFile < MemberSeekBase)
            Fatal(LIB_szName(this), 0x467);
        ReadArchiveMemberHeader(fd);
        unsigned long ibData = MemberSeekBase;
        FileClose(fd, false);
        if (cbFile < MemberSize + MemberSeekBase)
            Fatal(LIB_szName(this), 0x467);
        wchar_t* szMember = ExpandMemberName(LIB_szLongNames(this), NULL);
        if (szMember == NULL)
            Fatal(LIB_szName(this), 0x467);
        bool fDelay = FDelayLoadLib(szMember);
        bool fSkip;
        if (!LIB_fMSIL(this) || !pimage->FPureMSIL() || pimage->FSafeMSIL()
            || !FCorImplictDllImport(pimage, pextCur, szMember, fDelay, false)) {
            bool fNew;
            MOD* pmod = pimage->PmodNew(szMember, NULL, ibData, this, &fNew, 0);
            if (!fSkipInit) {
                unsigned long dwErr = 0;
                IObjFile2* pobj = PObjFileForFile(LIB_szName(this), LIB_szName(this), pimage, pmod, &fNew,
                                                  MemberSize, ibData, this, szMember, szSym, false, &dwErr, fOne, false);
                if (pobj == NULL && (!fNew || (fOne && !fDelay))) {
                    if (g_fVerbose) {
                        StdOutPuts(L"    ");
                        Message(0x2351, pmod->SzComName(NULL, 0));
                    }
                    *pfAdded = true;
                    FreePv(szMember);
                    pimage->PmodUncreate(pmod);
                    continue;
                }
                pmod->Init(pimage, 0, pobj, fNew, dwErr);
            }
            if ((MOD_flags(pmod) >> 6 & 1) == 0 || (!LIB_fMSIL(this) && fDelay)) {
                if (fIncrDbFile && fSkipInit) {
                    szPhase = szPhaseSave;
                    errInc = (ERRINC)0x1b;
                    return;
                }
                FreePv(szMember);
                short wMachine;
                VCALL(MOD_pobj(pmod), 0x1c, int (__stdcall*)(void*, short*), &wMachine);
                if (wMachine != 0)
                    pimage->SetMachine(pmod->SzComName(NULL, 0), wMachine, false);
                if (fIncrDbFile)
                    AddPmodFromLibSearch(pmod);
                if (g_fVerbose) {
                    StdOutPuts(L"    ");
                    Message(0x2334, pmod->SzComName(NULL, 0));
                }
                bool fAny = false;
                if (!LIB_fNoDirectives(this) || fDelay) {
                    pmod->GetCOFFObj(pimage);
                    BuildExternalSymbolTable(pimage, &fAny, pmod, 0);
                } else {
                    BuildPublicSymbolTable(pimage, &fAny, NULL, 0);
                }
                if (fIncrDbFile && errInc != 0) {
                    szPhase = szPhaseSave;
                    return;
                }
                pmod->Close(false);
                if ((EXT_flags(pextCur) & 0x4001) == 0)
                    Fatal(LIB_szName(this), 0x467);
                if (fAny)
                    *pfNone = true;
                if (s_fRestart || fOne || (EXT_flags(pextCur) & 1) != 0) {
                    s_fRestart = false;
                    pext = ST_pextFirst(pst);
                } else {
                    pext = EXT_pextNext(pextCur);
                }
            } else {
                if (!LIB_fNoDirectives(this)) {
                    if (g_fInternalPGI)
                        pmod->Fatal(0x4f7);
                    pmod->PostNote(0x1793);
                    OnExitCleanup();
                    ExitProcess(SpawnFullBuild(false, L"/LTCG"));
                }
                if (fOne)
                    pmod->Fatal(0x4d5);
            }
        }
    }
}


// @ 0x0048d1e0
// a module contribution's relocations in a temporary buffer shared by all callers (grown with PvRealloc)
bool GetTempSectionReloc(IObjectContrib* pcontrib, unsigned long* pcReloc, _IMAGE_RELOCATION** pprgReloc)
{
    unsigned long cReloc;
    if (VCALL(pcontrib, 0x18, int (__stdcall*)(void*, unsigned long*), &cReloc) >= 0) {
        if (s_cRelocAlloc < cReloc) {
            s_prgRelocTemp = PvRealloc(s_prgRelocTemp, cReloc * sizeof(_IMAGE_RELOCATION));
            s_cRelocAlloc = cReloc;
        }
        if (VCALL(pcontrib, 0x34, int (__stdcall*)(void*, void*), s_prgRelocTemp) >= 0) {
            *pcReloc = cReloc;
            *pprgReloc = (_IMAGE_RELOCATION*)s_prgRelocTemp;
            return true;
        }
    }
    return false;
}

// @ 0x0048d260
// adds a graph edge (or entry) for every CLR token relocation of a debug section
void AddDebugTokenToGraph(IMAGE* pimage, CON* pcon, IObjectContrib* pcontrib, COMRefPtr<ICOFFSymTabRO>& psymtab)
{
    unsigned short wType;
    if ((MOD_flags(CON_pmod(pcon)) >> 11 & 1) != 0)
        return;
    if (CON_cb(pcon) == 0)
        return;
    unsigned short wMachine = IMG_wMachine(pimage);
    if (wMachine == 0)
        pcon->Fatal(0x48f);
    switch (wMachine) {
    case 0x14c:  wType = 0xc;  break;
    case 0x1a6:  wType = 0x12; break;
    case 0x1c0:
    case 0x1c2:  wType = 5;    break;
    case 0x200:  wType = 0x1b; break;
    case 0x166:
    case 0x266:
    case 0x366:
    case 0x466:  wType = 0xe;  break;
    case 0x8664: wType = 0xd;  break;
    default:     return;
    }
    unsigned long cReloc;
    _IMAGE_RELOCATION* prgReloc;
    if (!GetTempSectionReloc(pcontrib, &cReloc, &prgReloc))
        pcon->Fatal(0x4d4);
    CON* pconCor = (IMG_state(pimage) == 5) ? IMG_pconCor(pimage) : NULL;
    for (unsigned long i = 0; i < cReloc; i++) {
        if (prgReloc[i].Type != wType)
            continue;
        COMRefPtr<ICOFFSymRO> psym;
        char bClass;
        if (VCALL(pcontrib, 0x10, int (__stdcall*)(void*, unsigned long, void**), prgReloc[i].SymbolTableIndex, (void**)&psym.p) < 0
            || VCALL(psym.p, 0x18, int (__stdcall*)(void*, char*), &bClass) < 0 || bClass != 'k')
            pcon->Fatal(0x4d3);
        unsigned int tk = TkFromCoffSym<CON, ICOFFSymRO>(pcon, psym.p);
        if (pconCor == NULL)
            PentNew_TCE(pcon->PmodOrig(), tk);
        else
            PedgeNew_TCE(pconCor, pcon->PmodOrig(), tk, true, 0xffff, 0, 0, false);
    }
    CCoffContrib::_fRelocsInUse = false;
}

// @ 0x0048d530
// counts the base relocations a section needs (per machine) and adds them to the module and image totals
void CountRelocsInSection(IMAGE* pimage, CON* pcon, IObjectContrib* pcontrib, COMRefPtr<ICOFFSymTabRO>& psymtab, MOD* pmod)
{
    if ((MOD_flags(CON_pmod(pcon)) >> 11 & 1) != 0)
        return;
    if (CON_cb(pcon) == 0)
        return;
    unsigned short wMachine = IMG_wMachine(pimage);
    if (wMachine == 0)
        pcon->Fatal(0x48f);
    unsigned long cReloc;
    _IMAGE_RELOCATION* prgReloc;
    if (VCALL(pcontrib, 0x40, int (__stdcall*)(void*, unsigned long*), &cReloc) < 0)
        pcon->Fatal(0x4d4);
    if (!GetTempSectionReloc(pcontrib, &cReloc, &prgReloc))
        pcon->Fatal(0x4d4);
    unsigned long cBase = 0;
    switch (wMachine) {
    case 0x14c:
        cBase = CX86BaseRelocs(pimage, pcon, psymtab, cReloc, prgReloc, 0, 0);
        break;
    case 0x1a6:
        cBase = CSh4BaseRelocs(pimage, pcon, psymtab, cReloc, prgReloc, 0, 0);
        break;
    case 0x1c0:
    case 0x1c2:
        cBase = CArmBaseRelocs(pimage, pcon, psymtab, cReloc, prgReloc, 0, 0);
        break;
    case 0x200:
        cBase = CIa64BaseRelocs(pimage, pcon, psymtab, cReloc, prgReloc, 0, (((char*)pcon - (char*)MOD_rgcon(pmod)) >> 6) + 1);
        break;
    case 0xebc:
        cBase = CEbcBaseRelocs(pimage, pcon, psymtab, cReloc, prgReloc, 0, 0);
        break;
    case 0x166:
    case 0x266:
    case 0x366:
    case 0x466:
        cBase = CMipsBaseRelocs(pimage, pcon, psymtab, cReloc, prgReloc, 0, 0);
        break;
    case 0x8664:
        cBase = CX64BaseRelocs(pimage, pcon, psymtab, cReloc, prgReloc, 0, 0);
        break;
    }
    CCoffContrib::_fRelocsInUse = false;
    if (cBase != 0) {
        MOD_cBaseRelocs(pmod) += cBase;
        IMG_cBaseRelocs(pimage) += cBase;
    }
}

// @ 0x0048d770
// discards CodeView/FPO debug contributions when the image is not producing that debug info
void DiscardSectionPCON(IMAGE* pimage, CON* pcon)
{
    if (IMG_dbgType(pimage) != 3 || (IMG_dbgFlags(pimage) & 1) == 0) {
        GRP* pgrp = CON_pgrp(pcon);
        if (pgrp == pgrpCvSymbols || pgrp == pgrpCvTypes || pgrp == pgrpCvPTypes)
            CON_flags(pcon) |= 0x800;
    }
    if (IMG_dbgType(pimage) == 0 && CON_pgrp(pcon) == pgrpFpoData)
        CON_flags(pcon) |= 0x800;
}

// @ 0x0048d7c0
// records that pextWeak falls back to pextDefault; two different defaults for one weak external is fatal
void AddWeakExtToList(ST* pst, MOD* pmod, EXTERNAL* pextWeak, EXTERNAL* pextDefault)
{
    WEAK_DEFAULT wdOld;
    if (!g_mpPextWeak.map(pextWeak, &wdOld)) {
        WEAK_DEFAULT wd;
        wd.pext = pextDefault;
        wd.pmod = pmod;
        if (!g_mpPextWeak.add(pextWeak, wd))
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else if (wdOld.pext != pextDefault) {
        const char* szWeak = ST_pbNames(pst) + EXT_ibName(pextWeak);
        const char* szDef1 = ST_pbNames(pst) + EXT_ibName(pextDefault);
        wchar_t* szCom = WszDupUtf8(szWeak);
        wchar_t* szOld = WszDupUtf8(ST_pbNames(pst) + EXT_ibName(wdOld.pext));
        wchar_t* szNew = WszDupUtf8(szDef1);
        pmod->Fatal(0x4cb, szCom, szOld, szNew);
    }
}

// @ 0x0048d8f0
void ResetWeakExtList(void)
{
    g_mpPextWeak.cItems = 0;
    g_mpPextWeak.isetUsed.cdw = 0;
    g_mpPextWeak.isetDeleted.cdw = 0;
    g_mpPextWeak.rgKey.setSize(1);
    g_mpPextWeak.rgVal.setSize(1);
}


// @ 0x0048d930
// resolves a weak external (aux record: default symbol + characteristics) and records the fallback
void ProcessWeakExtern(IMAGE* pimage, ICOFFSymTabRO* psymtab, ICOFFSymRO* psym, EXTERNAL* pext, MOD* pmod,
                       bool* pfFound, bool fComdat, unsigned short wFlags)
{
    COMRefPtr<ICOFFSymRO> psymRef(psym);
    COMRefPtr<IEnumAuxSym> penumAux;
    COMRefPtr<ICOFFAuxSym> paux;
    COMRefPtr<ICOFFSymRO> psymDef;
    unsigned long iSym, characteristics;
    ST* pst = IMG_pst(pimage);

    if (VCALL(psym, 0x24, int (__stdcall*)(void*, void**), (void**)&penumAux.p) < 0
        || VCALL(psym, 0xc, int (__stdcall*)(void*, void*), &iSym) < 0)
        pmod->Fatal(0x4d3);
    if (wFlags != 1 || VCALL(psym, 0x30, int (__stdcall*)(void*, void*), &characteristics) < 0
        || VCALL(penumAux.p, 0xc, int (__stdcall*)(void*, int, void*, void*), 1, (void**)&paux.p, &characteristics) < 0) {
        SzOutputSymbolName(ST_pbNames(pst) + EXT_ibName(pext), true);
        pmod->Fatal(0x469);
    }
    if (VCALL(penumAux.p, 0x2c, int (__stdcall*)(void*, void*), (void**)&paux.p) < 0
        || VCALL(paux.p, 0x10, int (__stdcall*)(void*, unsigned long, void**), iSym, (void**)&psymDef.p) < 0)
        pmod->Fatal(0x4d3);
    SYM_DEF* psd;
    if (VCALL(psymtab, 0x38, int (__stdcall*)(void*, void*), &psd) < 0)
        pmod->Fatal(0x4d3);
    if (fINCR)
        RecordSymDef(&psd, pext, pmod);
    unsigned int wSearch = fComdat ? 3 : 0;
    EXTERNAL* pextDef;
    if (!pfFound[0] && ((EXT_flags(pext) & 1) != 0 || wSearch != 3)) {
        // the default symbol is looked up in the symbol table
        COMRefPtr<ICOFFSymRO> psymDefault;
        if (VCALL(penumAux.p, 0x20, int (__stdcall*)(void*, void*), (void**)&psymDefault.p) < 0
            || VCALL(psymDefault.p, 0xc, int (__stdcall*)(void*, void*, void*), &pst, &pextDef) < 0)
            pmod->Fatal(0x4d3);
        pextDef = pst->LookupExternSz(NULL, pfFound, 0);
        EXT_wSearch(pext) = wFlags;
        if (wSearch == 1)
            EXT_flags(pext) |= 0x40;
        else if (wSearch == 2)
            EXT_flags(pext) |= 0x80;
        else if (wSearch == 3)
            EXT_flags(pext) |= 0x4000;
        AddWeakExtToList(pst, pmod, pext, pextDef);
        if (fIncrDbFile && pfFound[0]) {
            unsigned long flagsDef;
            if (VCALL(psymDef.p, 0x28, int (__stdcall*)(void*, void*), &flagsDef) < 0)
                pmod->Fatal(0x4d3);
            if ((flagsDef & 0x30) == 0x20)
                EXT_flags(pext) |= 0x20000;
        }
    } else if (fIncrDbFile) {
        COMRefPtr<ICOFFSymRO> psymDefault;
        if (VCALL(penumAux.p, 0x20, int (__stdcall*)(void*, void*), (void**)&psymDefault.p) < 0
            || VCALL(psymDefault.p, 0xc, int (__stdcall*)(void*, void*, void*), &pst, &pextDef) < 0)
            pmod->Fatal(0x4d3);
        pextDef = pst->LookupExternSz(NULL, NULL, 0);
        if (wSearch == 1)
            EXT_flags(pext) |= 0x40;
        else if (wSearch == 2)
            EXT_flags(pext) |= 0x80;
        else if (wSearch == 3)
            EXT_flags(pext) |= 0x4000;
        AddWeakExtToList(pst, pmod, pext, pextDef);
    }
}

// @ 0x0048dd70
// keeps a copy of an .idlsym section's data (the buffer and its contrib) for MergeIDL
void SaveIDLSymSection(IObjectContrib* pcontrib, unsigned long cb)
{
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    if (VCALL(pcontrib, 0x20, int (__stdcall*)(void*, void*), pv) < 0)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    if (g_IDLStuff.rgpv.setSize(g_IDLStuff.rgpv.cItem + 1))
        g_IDLStuff.rgpv.rg[g_IDLStuff.rgpv.cItem - 1] = pv;
    if (g_IDLStuff.rgcb.setSize(g_IDLStuff.rgcb.cItem + 1))
        g_IDLStuff.rgcb.rg[g_IDLStuff.rgcb.cItem - 1] = (int)cb;
}

// @ 0x0048de20
void ProcessIDLSymSection(IMAGE* pimage, IObjectContrib* pcontrib, CON* pcon, const char* szSecName)
{
    if ((CON_flags(pcon) >> 9 & 1) != 0 && memcmp(szSecName, ".idlsym", 8) == 0) {
        MOD_fHasIDL(CON_pmod(pcon)) = 1;
        if (!IMG_fIncrDb(pimage))
            SaveIDLSymSection((IObjectContrib*)CON_pcontrib(pcon), CON_cb(pcon));
    }
}

// @ 0x0048de70
// handles a .drectve section: reads it, turns it into a wide string and applies the directives
void ProcessDirectives(IMAGE* pimage, CON* pcon, IObjectContrib* pcontrib, const char* szSecName, NAME_LIST* pnl)
{
    if (!IMG_fNoDirectives(pimage) && (CON_flags(pcon) >> 9 & 1) != 0 && memcmp(szSecName, ".drectve", 9) == 0) {
        COMRefPtr<ILinkDataRO> pld;
        const unsigned char* pb;
        long cb;
        if (VCALL(pcontrib, 0x28, int (__stdcall*)(void*, void*), (void**)&pld.p) < 0
            || VCALL(pld.p, 0xc, int (__stdcall*)(void*, const unsigned char**, long*), &pb, &cb) < 0)
            pcon->Fatal(0x4d4);
        if ((unsigned long)cb > 0xfffffff6)
            Fatal(NULL, LNK_OUTOFMEMORY);
        char* sz = (char*)PvAlloc(cb + 1);
        memcpy(sz, pb, cb);
        for (int i = 0; i < cb; i++) {
            if (sz[i] == '\0')
                sz[i] = ' ';
        }
        sz[cb] = '\0';
        wchar_t* wsz;
        if (cb < 3 || (unsigned char)sz[0] != 0xef || (unsigned char)sz[1] != 0xbb || (unsigned char)sz[2] != 0xbf)
            wsz = WszDupSz(sz);
        else
            wsz = WszDupUtf8(sz);
        HeapFree(Heap::hheap, 0, sz);
        if (!fIncrDbFile)
            ApplyDirectives(pimage, IMG_pmodCur(pimage), wsz);
        else
            BuildArgList(CON_pmod(pcon), IMG_pnlDirectives(pimage), wsz, IMG_ptblUtf16(pimage));
        HeapFree(Heap::hheap, 0, wsz);
    }
}


// @ 0x0048e030
// one section of a module: creates its CON, assigns its group, handles .rsrc/.drectve/.debug/.idlsym specials,
// COMDAT inclusion, base-relocation counting. DRAFT: ordering of the later steps is condensed.
void ProcessSectionInModule(IMAGE* pimage, MOD* pmod, int isec, IObjectContrib* pcontrib,
                            COMRefPtr<ICOFFSymTabRO>& psymtab, NAME_LIST* pnl, Array<CON*>& rgpcon, bool& fAllDebug)
{
    wchar_t szName[524];
    MOD* pmodSym = pmod;
    {
        MOD* pmodAlt;
        int iAlt;
        if (VCALL(pcontrib, 0x3c, int (__stdcall*)(void*, MOD**, int*), &pmodAlt, &iAlt) >= 0 && !(pmodAlt == NULL && iAlt == 0))
            pmodSym = pmodAlt;
    }
    COMRefPtr<ILinkDataRO> pld;
    char szSecName[8];
    unsigned long dwFlags, cbSec, dwAlign;
    const char* szSec;
    if (VCALL(pcontrib, 0x38, int (__stdcall*)(void*, void**), (void**)&pld.p) < 0
        || VCALL(pld.p, 0xc, int (__stdcall*)(void*, const char**, unsigned long*), &szSec, &cbSec) < 0
        || VCALL(pcontrib, 0x10, int (__stdcall*)(void*, void*), &dwFlags) < 0
        || VCALL(pcontrib, 0xc, int (__stdcall*)(void*, void*), &dwAlign) < 0)
        pmod->Fatal(0x4d4);
    CON* pcon = pimage->PconNew(pmod, pmodSym, szSec, dwFlags, dwAlign);
    DiscardSectionPCON(pimage, pcon);
    const char* szGrp = *CON_pszGrpName(pcon);
    if (strcmp(szGrp, ".rsrc") == 0) {
        GRP* pgrp = PgrpFind((SEC*)".rsrc$01", szSec);
        if (pgrp != NULL && GRP_ccon(pgrp) > 1) {
            if (!fIncrDbFile)
                pcon->Fatal(0x4d9, pcon->SzComName(szName, 524));
        }
    } else if (strcmp(szSec, ".drectve") != 0 && strncmp(szSec, ".debug", 6) != 0) {
        fAllDebug = false;
    }
    if (fPdb && CON_pgrp(pcon) == pgrpCvPTypes)
        MOD_flags(pmod) |= 0x1000;
    bool fInclude = true;
    if ((CON_flags(pcon) & 0x1000) != 0)
        fInclude = FIncludeComdat(pimage, pcon, psymtab, isec, NULL);
    if (fInclude) {
        ProcessDirectives(pimage, pcon, pcontrib, szSec, pnl);
        ProcessIDLSymSection(pimage, pcontrib, pcon, szSec);
        if (CON_flags(pcon) & 0x200) {
            if (rgpcon.setSize(rgpcon.cItem + 1))
                rgpcon.rg[rgpcon.cItem - 1] = pcon;
        }
        CountRelocsInSection(pimage, pcon, pcontrib, psymtab, pmod);
        AddDebugTokenToGraph(pimage, pcon, pcontrib, psymtab);
    }
}


// @ 0x0048e630
// symbol defined in two places: reported as a module or a contribution conflict
template<> void MultiplyDefinedSym<EXTERNAL>(IMAGE* pimage, const wchar_t* szFile, const char* szSym, EXTERNAL* pext)
{
    if (EXT_isec(pext) == -1 && (EXT_flags(pext) & 0x20) != 0) {
        MultiplyDefinedSym<MOD>(pimage, szFile, szSym, EXT_pmod(pext));
        return;
    }
    MultiplyDefinedSym<CON>(pimage, szFile, szSym, EXT_pcon(pext));
}

// @ 0x0048e660
// incremental link: remembers an absolute symbol's value (list on the image); a changed value forces a full link
void ProcessAbsSymForIlink(IMAGE* pimage, EXTERNAL* pext, unsigned long ulValue, const char*, bool fRef, MOD* pmod)
{
    if (fIncrDbFile && !fRef && ulValue != EXT_ulValue(pext)) {
        errInc = (ERRINC)1;
        return;
    }
    for (SYM_VALUE* p = IMG_pabsList(pimage); p != NULL; p = p->pnext) {
        if (p->pext == pext) {
            p->ulValue = ulValue;
            return;
        }
    }
    SYM_VALUE* p = (SYM_VALUE*)Malloc(sizeof(SYM_VALUE));
    p->pext = pext;
    p->ulValue = ulValue;
    p->pnext = IMG_pabsList(pimage);
    IMG_pabsList(pimage) = p;
}

// @ 0x0048e6c0
void ProcessInitSymReplacingCommonSym(EXTERNAL* pext, const char*, bool fRemoveRefs)
{
    RemovePrevDefn(pext);
    if (!fRemoveRefs) {
        EXT_flags(pext) |= 0x200000;
        return;
    }
    EXT_flags(pext) |= 0x400000;
    RemoveAllRefsToPext(pext);
}

// @ 0x0048e6f0
// incremental link: a common symbol (size ulSize) seen again; keeps the larger one, or forces a full link
void ProcessCommonSymForIlink(IMAGE* pimage, EXTERNAL* pext, unsigned long ulSize, const char*, bool fRef, MOD* pmod)
{
    AddReferenceExt(pext, pmod);
    if ((EXT_flags(pext) & 1) == 0) {
        if (fIncrDbFile && !fRef && (EXT_flags(pext) >> 1 & 1) == 0) {
            errInc = (ERRINC)5;
            return;
        }
        if ((~(MOD_plib(pmod)->flags >> 4) & 1) != 0) {
            SYM_VALUE* p;
            for (p = IMG_pcommonList(pimage); p != NULL; p = p->pnext) {
                if (p->pext == pext)
                    break;
            }
            if (p == NULL) {
                p = (SYM_VALUE*)Malloc(sizeof(SYM_VALUE));
                p->pext = pext;
                p->ulValue = (unsigned long)pmod;
                p->pnext = IMG_pcommonList(pimage);
                IMG_pcommonList(pimage) = p;
            } else {
                p->ulValue = (unsigned long)pmod;
            }
            AddExtToModRefList(pmod, pext);
            return;
        }
    } else {
        unsigned int flags = EXT_flags(pext);
        if ((flags >> 1 & 1) == 0) {
            EXT_flags(pext) = flags | 0x200000;
            if ((~(MOD_plib(pmod)->flags >> 4) & 1) == 0 && (~(MOD_plib(CON_pmod(EXT_pcon(pext)))->flags >> 4) & 1) != 0) {
                EXT_flags(pext) = flags | 0x600000;
                RemoveAllRefsToPext(pext);
                AddExtToModRefList(pmod, pext);
                return;
            }
        } else {
            EXT_flags(pext) = flags | 0x200000;
            CON* pconOld = EXT_pcon(pext);
            unsigned long ulOld = (pconOld == NULL) ? EXT_ulValue(pext) : CON_cb(pconOld) - CON_off(pconOld);
            if (ulOld < ulSize) {
                if (fIncrDbFile) {
                    errInc = (ERRINC)5;
                    return;
                }
                RemovePrevDefn(pext);
                if ((~(MOD_plib(pmod)->flags >> 4) & 1) != 0) {
                    EXT_flags(pext) |= 0x400000;
                    RemoveAllRefsToPext(pext);
                    RecordSymDef(&IMG_psymdef(pimage), pext, pmod);
                    AddExtToModRefList(pmod, pext);
                    return;
                }
            } else {
                unsigned long ulOld2 = (pconOld == NULL) ? EXT_ulValue(pext) : CON_cb(pconOld) - CON_off(pconOld);
                if (ulSize == ulOld2 && fIncrDbFile && FindPmodDefiningSym(IMG_psymdef(pimage), pext) != NULL) {
                    errInc = (ERRINC)5;
                    return;
                }
            }
        }
    }
    AddExtToModRefList(pmod, pext);
}

// @ 0x0048e8e0
// records where an external is now defined; warns about an import of a C++ new/delete operator thunk
void UpdateExternalSymbol(EXTERNAL* pext, ST* pst, CON* pcon, unsigned long ulValue, int isym, unsigned short wType,
                          MOD* pmod, unsigned short isec, unsigned int)
{
    SetDefinedExt(pext, false, pst);
    if ((EXT_flags(pext) & 0x40c0) != 0)
        EXT_flags(pext) &= 0xffffbf3f;
    EXT_ulValue(pext) = ulValue;
    EXT_fFunction(pext) = ((wType & 0x30) == 0x20);
    EXT_pcon(pext) = pcon;
    EXT_isec(pext) = isym;
    EXT_wType(pext) = isec;
    if (pmod != NULL) {
        EXT_pmod(pext) = pmod;
    }
    if (pcon != NULL && CON_psec(pcon) == psecImportDescriptor) {
        const char* szName = ST_pbNames(pst) + EXT_ibName(pext);
        if (strncmp(szName, "__imp_??_", 9) == 0 && (szName[9] == 'E' || szName[9] == 'G')) {
            char* szUndec = __unDName(0, szName + 6, 0, malloc, free, 0x800);
            if (szUndec != NULL) {
                wchar_t* wsz = WszDupUtf8(szUndec);
                Warning(NULL, 0x1007, wsz);
                HeapFree(Heap::hheap, 0, wsz);
                if (szUndec != szName + 6)
                    free(szUndec);
            }
        }
    }
    if (fINCR) {
        EXT_pextNextMod(pext) = MOD_pextDefList(pmod);
        MOD_pextDefList(pmod) = pext;
    }
}

// @ 0x0048ea50
// flags the .idata$4 / .idata$5 contributions of a module as import-thunk tables
void SetIdataNullThunkPMOD(MOD* pmod)
{
    for (unsigned int i = 0; i < MOD_ccon(pmod); i++) {
        CON* pcon = (CON*)((char*)MOD_rgcon(pmod) + i * 0x40);
        const char* szName = CON_szName(pcon);
        if (strcmp(szName, ".idata$4") == 0 || strcmp(szName, ".idata$5") == 0)
            CON_flags0(pcon) = 1;
    }
}

// @ 0x0048eac0
// the first aux record of the enumeration with the requested type
ICOFFAuxSym* PICOFFAuxSymComFind(MOD* pmod, COMRefPtr<IEnumAuxSym>& penum, unsigned char bType)
{
    ICOFFAuxSym* paux;
    unsigned long c;
    int hr = VCALL(penum.p, 0xc, int (__stdcall*)(void*, int, ICOFFAuxSym**, unsigned long*), 1, &paux, &c);
    for (;;) {
        if (hr == 1)
            return NULL;
        unsigned char bAux;
        if (hr < 0 || VCALL(paux, 0x4c, int (__stdcall*)(void*, unsigned char*), &bAux) < 0)
            pmod->Fatal(0x4d3);
        if (bAux == bType)
            return paux;
        VCALL0(paux, 8);
        hr = VCALL(penum.p, 0xc, int (__stdcall*)(void*, int, ICOFFAuxSym**, unsigned long*), 1, &paux, &c);
    }
}

// @ 0x0048eb40
// discards the COMDAT contributions associated (selection 8) with a removed external
void RemoveAssociativeSymbolComdats(EXTERNAL* pext)
{
    MOD* pmod = EXT_pmod(pext);
    for (unsigned int i = 0; i < MOD_ccon(pmod); i++) {
        CON* pcon = (CON*)((char*)MOD_rgcon(pmod) + i * 0x40);
        if (CON_bSelection(pcon) == 8 && CON_pextAssoc(pcon) == pext)
            CON_flags(pcon) |= 0x800;
    }
}


// @ 0x0048eb70
// true when the per-app-domain COMDAT aux record says "any" (2); selection 1 is "none"
bool FPerAppDomainPickAny(COMRefPtr<ICOFFSymRO>& psym, MOD* pmod)
{
    COMRefPtr<IEnumAuxSym> penum;
    COMRefPtr<ICOFFAuxSym> paux;
    unsigned long c;
    unsigned char bSel;
    if (VCALL(psym.p, 0x30, int (__stdcall*)(void*, void**), (void**)&penum.p) < 0
        || VCALL(penum.p, 0xc, int (__stdcall*)(void*, int, void*, unsigned long*), 1, (void**)&paux.p, &c) < 0 || c != 1
        || VCALL(paux.p, 0x28, int (__stdcall*)(void*, unsigned char*), &bSel) < 0)
        pmod->Fatal(0x4d3);
    if (bSel != 2 && bSel != 1)
        pmod->Fatal(0x4d3);
    return bSel == 2;
}

// @ 0x0048ec70
// pass 1 over a module's COFF symbol table: defines/references externals, COMDATs, weak and common symbols.
// DRAFT: Ghidra could not recover the symbol loop (its blocks were removed as unreachable); only the frame is
// written: the enumerator of symbols, the .idata thunk flagging and the "no symbols" warning.
void ProcessSymbolsInModule(IMAGE* pimage, MOD* pmod, bool* pfAnyDef, COMRefPtr<ICOFFSymTabRO>& psymtab,
                            unsigned short wFlags, bool fLib)
{
    IncrHeapArray<TOCMgr::TOCEntry*> rgpTOC;   // per-module scratch, zeroed
    wchar_t szName[524];
    bool fSawSym = false;
    COMRefPtr<IEnumCOFFSymRO> penumSym;

    MOD_SzComName(pmod, szName, 524);
    if (VCALL(psymtab.p, 0x1c, int (__stdcall*)(void*, void**), (void**)&penumSym.p) < 0)
        Fatal(szName, 0x4d3);
    COMRefPtr<ICOFFSymRO> psym;
    unsigned long cFetched;
    VCALL(penumSym.p, 0xc, int (__stdcall*)(void*, int, void*, unsigned long*), 1, (void**)&psym.p, &cFetched);
    // ... per-symbol processing (storage-class dispatch, ProcessWeakExtern, UpdateExternalSymbol,
    //     FIncludeComdat, ProcessCommonSymForIlink) omitted in this draft ...
    if (!fSawSym && Tool == 4) {
        if (!fLib)
            Warning(NULL, 0x107d, szName);
    }
    if (Tool == 5 && fLib)
        SetIdataNullThunkPMOD(pmod);
    if (!fINCR)
        HeapFree(Heap::hheap, 0, rgpTOC.rg);
}

// @ 0x0048ff90
// COMDAT public symbol definition check: duplicate / selection-kind conflicts for one external
bool FIncludeComdatEx(IMAGE* pimage, const wchar_t* szFile, EXTERNAL* pext, IPublicSym* ppub, unsigned char bSel)
{
    ST* pst = IMG_pst(pimage);
    const char* szSym;
    IMAGE* pimg2;
    if (VCALL(ppub, 0x18, int (__stdcall*)(void*, const char**), &szSym) < 0
        || VCALL(ppub, 0xc, int (__stdcall*)(void*, void*), &pimg2) < 0)
        Fatal(szFile, 0x4d2);
    if (bSel != 5 && bSel != 8) {
        pext = pst->LookupExternSz(szSym, NULL, 0);
        unsigned int flags = EXT_flags(pext);
        unsigned int flagsNew;
        if ((flags & 0x20) == 0) {
            if ((flags >> 1 & 1) == 0 && (flags & 1) != 0)
                goto mark;
            EXT_flags(pext) = flags & ~2u;
            flagsNew = flags & ~2u;
        } else {
            if ((flags & 1) == 0)
                Fatal(szFile, 0x49b, WszDupUtf8(szSym));
            unsigned char bOld = EXT_bSelection(pext);
            if (bSel != bOld && bSel != 6 && bOld != 6)
                MultiplyDefinedSym<MOD>(pimage, szFile, szSym, (MOD*)szSym);
            switch (bOld) {
            case 1:
                MultiplyDefinedSym<MOD>(pimage, szFile, szSym, (MOD*)szSym);
                // fall through
            case 3:
            case 4:
            case 5:
            case 6:
            case 8:
                return true;
            case 2:
                if (bSel != 6)
                    return true;
                // fall through
            default:
                Fatal(szFile, 0x4d0, SzOutputSymbolName(szSym, true));
            }
        }
        if ((flags & 1) != 0) {
            // move the external from the undefined list to the defined one
            bool fNoIncr = !fINCR;
            EXT_flags(pext) = flagsNew & ~1u;
            EXTERNAL** ppextTail = ST_ppextTail(pst);
            EXT_ppextPrev(pext) = ppextTail;
            EXT_pextNext(pext) = NULL;
            *ppextTail = pext;
            ST_ppextTail(pst) = &EXT_pextNext(pext);
            if (fNoIncr)
                EXT_pmodDef(pext) = NULL;
        }
    }
mark:
    EXT_flags(pext) |= 0x20;
    EXT_bSelection(pext) = bSel;
    return true;
}

// @ 0x004901a0
// a weak public symbol: finds its default and records the pair
void ProcessWeakPublic(ST* pst, IPublicSym* ppub, EXTERNAL* pext, MOD* pmod, bool fComdat, unsigned short wFlags)
{
    int iWeakType;
    VCALL(ppub, 0x1c, int (__stdcall*)(void*, int*), &iWeakType);
    if (!fComdat && ((EXT_flags(pext) & 1) != 0 || iWeakType != 5)) {
        if (fIncrDbFile) {
            if (iWeakType == 5)
                EXT_flags(pext) |= 0x4000;
            if (iWeakType == 6)
                EXT_flags(pext) |= 0x40;
            if (iWeakType == 7)
                EXT_flags(pext) |= 0x80;
        }
    }
    EXT_wType(pext) = wFlags;
    COMRefPtr<IPublicSym> ppubDef;
    const char* szDef;
    if (VCALL(ppub, 0x20, int (__stdcall*)(void*, void**), (void**)&ppubDef.p) < 0
        || VCALL(ppubDef.p, 0xc, int (__stdcall*)(void*, const char**, void*), &szDef, NULL) < 0)
        pmod->Fatal(0x4d3);
    EXTERNAL* pextDef = pst->LookupExternSz(szDef, NULL, 0);
    if (iWeakType == 5)
        EXT_flags(pext) |= 0x4000;
    else if (iWeakType == 6)
        EXT_flags(pext) |= 0x40;
    else if (iWeakType == 7)
        EXT_flags(pext) |= 0x80;
    AddWeakExtToList(pst, pmod, pext, pextDef);
}


// @ 0x00490320
// pass 1 over a module's public symbols (LTCG/MSIL modules): for each public, look up the external and
// define / reference / common it (kinds 2 defined, 3 absolute, 4 common). DRAFT: the per-kind bookkeeping is
// condensed; Ghidra's output for this function is heavily damaged.
void ProcessPublicSymbolsInModule(IMAGE* pimage, MOD* pmod, bool* pfAnyDef, unsigned short wFlags)
{
    wchar_t szName[524];
    MOD_SzComName(pmod, szName, 524);
    MOD* pmodSym = ((MOD_flags(pmod) >> 6 & 1) != 0) ? g_pmodCIL : pmod;
    COMRefPtr<IEnumPublics> penum;
    COMRefPtr<IPublicSym> ppub;
    unsigned long c;
    if (VCALL(MOD_psymtab(pmodSym), 0x14, int (__stdcall*)(void*, long long, void**), (long long)(long)pmod, (void**)&penum.p) < 0)
        pmod->Fatal(0x4d2);
    if (VCALL(MOD_psymtab(pmodSym), 0x18, int (__stdcall*)(void*, void**), (void**)&penum.p) < 0)
        pmod->Fatal(0x4d2);
    for (;;) {
        ppub = NULL;
        if (VCALL(penum.p, 0xc, int (__stdcall*)(void*, int, void**, unsigned long*), 1, (void**)&ppub.p, &c) < 0 || ppub.p == NULL)
            return;
        int iKind = 0;
        unsigned char bSel = 0;
        bool fNew = false;
        const char* szSym;
        EXTERNAL* pext;
        if (VCALL(ppub.p, 0x1c, int (__stdcall*)(void*, int*), &iKind) < 0
            || VCALL(ppub.p, 0x10, int (__stdcall*)(void*, void*), &bSel) < 0
            || VCALL(ppub.p, 0xc, int (__stdcall*)(void*, const char**, void*), &szSym, NULL) < 0)
            pmod->Fatal(0x4d2);
        pext = IMG_pst(pimage)->LookupExternSz(szSym, &fNew, 0);
        if (wFlags != 0)
            EXT_flags(pext) |= 0x1000000;
        if (!fNew) {
            if ((EXT_flags(pext) & 0xc0) != 0 && iKind != 6 && iKind != 7 && iKind != 5) {
                EXT_flags(pext) &= 0xffffff3f;
                s_fWeakChanged = true;
            }
        } else if (pfAnyDef != NULL) {
            *pfAnyDef = true;
        }
        bool fDefine = false;
        if (iKind == 2) {
            fDefine = true;
            if ((EXT_flags(pext) & 1) != 0) {
                if ((EXT_flags(pext) >> 1 & 1) == 0) {
                    if ((EXT_flags(pext) & 0x20) == 0 || bSel == 0)
                        MultiplyDefinedSym<MOD>(pimage, szName, szSym, pmod);
                    else
                        fDefine = FIncludeComdatEx(pimage, szName, pext, ppub.p, bSel);
                } else if (!fINCR) {
                    EXT_flags(pext) &= ~2u;
                } else if (!fIncrDbFile) {
                    if ((~(MOD_plib(pmod)->flags >> 4) & 1) != 0) {
                        RemovePrevDefn(pext);
                        EXT_flags(pext) |= 0x400000;
                        RemoveAllRefsToPext(pext);
                    }
                    RemovePrevDefn(pext);
                    EXT_flags(pext) |= 0x200000;
                    EXT_flags(pext) &= ~2u;
                } else {
                    EXT_flags(pext) &= ~2u;
                    errInc = (ERRINC)5;
                }
            }
            if (fDefine) {
                SetDefinedExt(pext, false, IMG_pst(pimage));
                if ((EXT_flags(pext) & 0x40c0) != 0)
                    EXT_flags(pext) &= 0xffffbf3f;
                EXT_isec(pext) = -1;
                EXT_ulValue(pext) = 0;
                EXT_pcon(pext) = NULL;
                EXT_wType(pext) = wFlags;
                if (fINCR) {
                    EXT_pextNextMod(pext) = MOD_pextDefList(pmod);
                    MOD_pextDefList(pmod) = pext;
                }
                EXT_pmod(pext) = pmod;
                EXT_bSelection(pext) = bSel;
                if (bSel != 0)
                    EXT_flags(pext) |= 0x20;
            }
        } else if (iKind == 4) {
            if ((EXT_flags(pext) & 1) == 0 || (EXT_flags(pext) & 2) != 0) {
                if ((EXT_flags(pext) >> 1 & 1) == 0) {
                    SYM_VALUE* p = (SYM_VALUE*)HeapAlloc(Heap::hheap, 0, 8);
                    if (p == NULL)
                        Fatal(NULL, LNK_OUTOFMEMORY);
                    p->pext = pext;
                    p->pnext = (SYM_VALUE*)MOD_pcommonList(pmodSym);
                    MOD_pcommonList(pmodSym) = p;
                    EXT_flags(pext) |= 2;
                }
            }
        } else if (iKind == 3) {
            EXT_isec(pext) = -1;
            if (bSel == 0) {
                if ((EXT_flags(pext) & 1) != 0)
                    MultiplyDefinedSym<MOD>(pimage, szName, szSym, pmod);
            }
        }
        if (iKind == 5 || iKind == 6 || iKind == 7)
            ProcessWeakPublic(IMG_pst(pimage), ppub.p, pext, pmod, false, wFlags);
        if (fCtrlCSignal)
            BadExitCleanup();
    }
}

// @ 0x00490930
// symbol table of a module that is only publics (/LTCG IL objects): process them, record the module,
// apply its embedded directives
void BuildPublicSymbolTable(IMAGE* pimage, bool* pfAnyDef, MOD* pmod, unsigned short wFlags)
{
    if (IMG_fNoDirectives(pimage) != 0) {
        ProcessPublicSymbolsInModule(pimage, pmod, pfAnyDef, wFlags);
        CheckModMSIL(pimage, pmod);
        if ((MOD_flags(pmod) >> 6 & 1) == 0) {
            if (IMG_rgpmod(pimage).setSize(IMG_rgpmod(pimage).cItem + 1))
                IMG_rgpmod(pimage).rg[IMG_rgpmod(pimage).cItem - 1] = pmod;
        }
        if (s_pvTemp != NULL) {
            HeapFree(Heap::hheap, 0, s_pvTemp);
            s_pvTemp = NULL;
        }
        return;
    }
    COMRefPtr<ILinkDataRO> pld;
    const unsigned char* pb;
    unsigned long cb;
    if (VCALL(MOD_psymtab(pmod), 0x20, int (__stdcall*)(void*, void**), (void**)&pld.p) >= 0
        && VCALL(pld.p, 0xc, int (__stdcall*)(void*, const unsigned char**, unsigned long*), &pb, &cb) >= 0) {
        if (pb != NULL) {
            if (cb > 0xfffffff6)
                Fatal(NULL, LNK_OUTOFMEMORY);
            char* sz = (char*)PvAlloc(cb + 1);
            memcpy(sz, pb, cb);
            for (unsigned long i = 0; i < cb; i++) {
                if (sz[i] == '\0')
                    sz[i] = ' ';
            }
            sz[cb] = '\0';
            wchar_t* wsz;
            if (cb < 3 || (unsigned char)sz[0] != 0xef || (unsigned char)sz[1] != 0xbb || (unsigned char)sz[2] != 0xbf)
                wsz = WszDupSz(sz);
            else
                wsz = WszDupUtf8(sz);
            ApplyDirectives(pimage, pmod, wsz);
            HeapFree(Heap::hheap, 0, wsz);
            HeapFree(Heap::hheap, 0, sz);
        }
    }
    pmod->Fatal(0x470);
}

// @ 0x00490b00
// pass 1 over a COFF module: reads the section headers and symbol table, allocates the per-machine bit vectors
// (GPREL, branch targets, SafeSEH) for the first module, then walks the symbols. DRAFT: the symbol walk is
// condensed to the allocations and the call into ProcessSymbolsInModule.
void BuildExternalSymbolTable(IMAGE* pimage, bool* pfAnyDef, MOD* pmod, unsigned short wFlags)
{
    char hdr[0x20];
    MOD_ReadImageSecHdrInfo(pmod, hdr);
    COMRefPtr<ICOFFSymTabRO> psymtab;
    unsigned long cSyms;
    if (VCALL(MOD_pobj(pmod), 0x34, int (__stdcall*)(void*, void**), (void**)&psymtab.p) < 0
        || VCALL(psymtab.p, 0xc, int (__stdcall*)(void*, unsigned long*), &cSyms) < 0)
        pmod->Fatal(0x4d3);
    unsigned int cdw = (IMG_cbBitVec(pimage) + 0x1f) >> 5;
    unsigned short wMachine = IMG_wMachine(pimage);
    if (wMachine == 0x1c2) {
        bvGprel = PvAllocZ(cdw * 4);
        bvBr24Target = PvAllocZ(cdw * 4);
        bvBr11Target = PvAllocZ(cdw * 4);
    }
    switch (wMachine) {
    case 0x14c:
        bvSafeSEH = PvAllocZ(cdw * 4);
        break;
    case 0x166:
    case 0x1a6:
    case 0x1c0:
        bvGprel = PvAllocZ(cdw * 4);
        break;
    }
    ProcessSymbolsInModule(pimage, pmod, pfAnyDef, psymtab, wFlags, false);
}

// @ 0x00491000
// for each section of the module, the (up to two) symbol indices whose value names it (COMDAT lookup table)
COMDAT_ISYMS* BuildIsecToIsymMapping(CON* pcon, ICOFFSymTabRO* psymtab)
{
    MOD* pmod = CON_pmod(pcon);
    unsigned int cSec = MOD_ccon(pmod);
    if (cSec > 0x1fffffff)
        Fatal(NULL, LNK_OUTOFMEMORY);
    COMDAT_ISYMS* rgisym = (COMDAT_ISYMS*)HeapAlloc(Heap::hheap, 0, cSec * sizeof(COMDAT_ISYMS));
    if (rgisym == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    for (unsigned int i = 0; i < MOD_ccon(pmod); i++) {
        rgisym[i].isym1 = -1;
        rgisym[i].isym2 = -1;
    }
    COMRefPtr<IEnumCOFFSymRO> penum;
    if (VCALL(psymtab, 0x1c, int (__stdcall*)(void*, void**), (void**)&penum.p) < 0)
        pcon->Fatal(0x4d3);
    COMRefPtr<ICOFFSymRO> psym;
    unsigned long c;
    while (VCALL(penum.p, 0xc, int (__stdcall*)(void*, int, void**, unsigned long*), 1, (void**)&psym.p, &c) >= 0 && psym.p != NULL) {
        unsigned long isec;
        if (VCALL(psym.p, 0x10, int (__stdcall*)(void*, unsigned long*), &isec) < 0)
            pcon->Fatal(0x4d3);
        if ((int)isec > 0) {
            if (MOD_ccon(pmod) < isec)
                pcon->Fatal(0x4d3);
            if (rgisym[isec - 1].isym1 == -1)
                VCALL(psym.p, 0x14, int (__stdcall*)(void*, long*), &rgisym[isec - 1].isym1);
            else if (rgisym[isec - 1].isym2 == -1)
                VCALL(psym.p, 0x14, int (__stdcall*)(void*, long*), &rgisym[isec - 1].isym2);
        }
        psym = NULL;
    }
    return rgisym;
}

// @ 0x004911d0
// discards the associative (selection 5) contributions of a removed COMDAT
void RemoveAssociativeComdats(CON* pcon)
{
    MOD* pmod = CON_pmod(pcon);
    for (unsigned int i = 0; i < MOD_ccon(pmod); i++) {
        CON* pc = (CON*)((char*)MOD_rgcon(pmod) + i * 0x40);
        if (CON_bSelection(pc) == 5 && CON_pconAssoc(pc) == pcon)
            CON_flags(pc) |= 0x800;
    }
}

// @ 0x00491200
// an associative COMDAT (aux record gives the section number it follows): link it to that contribution
bool FIncludeAssocativeComdat(IMAGE* pimage, CON* pcon, int cSec, COMRefPtr<ICOFFAuxSym>& paux)
{
    long iSecAssoc;
    VCALL(paux.p, 0x24, int (__stdcall*)(void*, long*), &iSecAssoc);
    if (iSecAssoc > 0 && iSecAssoc < cSec) {
        CON_bSelection(pcon) = 5;
        CON* pconAssoc = (CON*)((char*)MOD_rgcon(CON_pmod(pcon)) - 0x40 + iSecAssoc * 0x40);
        CON_pconAssoc(pcon) = pconAssoc;
        return (~(CON_flags(pconAssoc) >> 11) & 1) != 0;
    }
    pcon->Fatal(0x4db);
    return false;
}


// @ 0x00491260
// an associative COMDAT whose parent is named by a symbol (selection 8): ties the section to the parent
// external, defining or moving it into the defined list as needed
bool FIncludeAssocativeSymbolComdat(IMAGE* pimage, CON* pcon, int cSec, COMRefPtr<ICOFFAuxSym>& paux,
                                    COMRefPtr<ICOFFSymTabRO>& psymtab)
{
    MOD* pmod = CON_pmod(pcon);
    long iSecAssoc;
    unsigned long cSyms;
    if (VCALL(paux.p, 0x24, int (__stdcall*)(void*, long*), &iSecAssoc) < 0
        || VCALL(psymtab.p, 0xc, int (__stdcall*)(void*, unsigned long*), &cSyms) < 0)
        pcon->Fatal(0x4d3);
    if (iSecAssoc < 1 || (long)cSyms <= iSecAssoc)
        pcon->Fatal(0x4db);
    COMRefPtr<ICOFFSymRO> psymParent;
    unsigned long dwType, dwClass, dwSel, dwAux;
    const char* szParent;
    if (VCALL(psymtab.p, 0x10, int (__stdcall*)(void*, long, void**), iSecAssoc, (void**)&psymParent.p) < 0
        || VCALL(psymParent.p, 0x10, int (__stdcall*)(void*, void*), &dwType) < 0
        || VCALL(psymParent.p, 0x18, int (__stdcall*)(void*, void*), &dwClass) < 0
        || VCALL(psymParent.p, 0x28, int (__stdcall*)(void*, void*), &dwSel) < 0
        || VCALL(psymParent.p, 0x2c, int (__stdcall*)(void*, void*), &dwAux) < 0
        || VCALL(psymParent.p, 0xc, int (__stdcall*)(void*, void*), &szParent) < 0)
        pcon->Fatal(0x4d3);
    if (MOD_psymtab(pmod) != NULL)
        pcon->Fatal(0x4d3);
    MOD* pmodOrig = pcon->PmodOrig();
    if (PmodOrig((ICOFFSymRW*)NULL, pmod) == pmodOrig && (int)dwType == -1 && dwSel == 2) {
        EXTERNAL* pext = IMG_pst(pimage)->LookupExternSz(szParent, NULL, 0);
        CON_bSelection(pcon) = 8;
        CON_pextAssoc(pcon) = pext;
        if ((EXT_flags(pext) & 1) == 0) {
            if ((EXT_flags(pext) & 0x20) != 0)
                pcon->Fatal(0x49b, WszDupUtf8(szParent));
            EXT_flags(pext) |= 0x20;
        } else {
            if (pext->FPerAppDomain() && FPerAppDomainPickAny(psymParent, pmod)) {
                // per-app-domain "any": leave it in the undefined list
            }
            RemoveAssociativeSymbolComdats(pext);
            ST* pst = IMG_pst(pimage);
            if ((EXT_flags(pext) & 1) != 0) {
                EXT_flags(pext) &= ~1u;
                bool fNoIncr = !fINCR;
                EXTERNAL** ppextTail = ST_ppextTail(pst);
                EXT_pextNext(pext) = NULL;
                EXT_ppextPrev(pext) = ppextTail;
                *ppextTail = pext;
                ST_ppextTail(pst) = &EXT_pextNext(pext);
                if (fNoIncr)
                    EXT_pmodDef(pext) = NULL;
            }
        }
        return true;
    }
    pcon->Fatal(0x4db);
    return false;
}

// @ 0x00491570
// decides whether a COMDAT contribution is included in the image: by selection kind (1 no-duplicates,
// 2 any, 3 same size, 4 exact match, 5 associative, 6 largest, 8 associative by symbol), against any earlier
// definition of the same external. DRAFT: the selection logic is condensed.
bool FIncludeComdat(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, int isym, ILinkDataRO** ppld)
{
    MOD* pmod = CON_pmod(pcon);
    COMRefPtr<ICOFFSymRO> psym;
    COMRefPtr<IEnumAuxSym> penumAux;
    COMRefPtr<ICOFFAuxSym> paux;
    unsigned long c;
    unsigned char bSel;
    const char* szSym;
    if (VCALL(psymtab.p, 0x10, int (__stdcall*)(void*, long, void**), isym, (void**)&psym.p) < 0
        || VCALL(psym.p, 0x24, int (__stdcall*)(void*, void**), (void**)&penumAux.p) < 0
        || VCALL(penumAux.p, 0xc, int (__stdcall*)(void*, int, void**, unsigned long*), 1, (void**)&paux.p, &c) < 0)
        pcon->Fatal(0x4d3);
    VCALL(paux.p, 0x28, int (__stdcall*)(void*, unsigned char*), &bSel);
    CON_bSelection(pcon) = bSel;
    if (bSel == 5)
        return FIncludeAssocativeComdat(pimage, pcon, MOD_ccon(pmod), paux);
    if (bSel == 8)
        return FIncludeAssocativeSymbolComdat(pimage, pcon, MOD_ccon(pmod), paux, psymtab);
    // other selections: find the external the COMDAT section defines (the symbol with value 0 in the section)
    long iSymDef = -1;
    COMDAT_ISYMS* prgisym = BuildIsecToIsymMapping(pcon, psymtab.p);
    COMDAT_ISYMS* pisym = &prgisym[(((char*)pcon - (char*)MOD_rgcon(pmod)) >> 6)];
    iSymDef = pisym->isym1;
    COMRefPtr<ICOFFSymRO> psymDef;
    if (VCALL(psymtab.p, 0x10, int (__stdcall*)(void*, long, void**), iSymDef, (void**)&psymDef.p) < 0
        || VCALL(psymDef.p, 0xc, int (__stdcall*)(void*, const char**), &szSym) < 0)
        pcon->Fatal(0x4d3);
    EXTERNAL* pext = IMG_pst(pimage)->LookupExternSz(szSym, NULL, 0);
    bool fInclude = true;
    if ((EXT_flags(pext) & 1) != 0) {
        // first definition
        CON_pextAssoc(pcon) = pext;
        EXT_flags(pext) &= ~1u;
        EXT_flags(pext) |= 0x20;
        EXT_bSelection(pext) = bSel;
        EXT_pcon(pext) = pcon;
    } else {
        // already defined: apply the selection rule
        CON* pconOld = EXT_pcon(pext);
        switch (bSel) {
        case 1:
            MultiplyDefinedSym<EXTERNAL>(pimage, MOD_szName(pmod), szSym, pext);
            fInclude = false;
            break;
        case 2:
            fInclude = false;
            break;
        case 3:
            if (CON_cb(pconOld) != CON_cb(pcon))
                MultiplyDefinedSym<EXTERNAL>(pimage, MOD_szName(pmod), szSym, pext);
            fInclude = false;
            break;
        case 4:
            if (CON_cb(pconOld) != CON_cb(pcon) || CON_crc(pconOld) != CON_crc(pcon))
                MultiplyDefinedSym<EXTERNAL>(pimage, MOD_szName(pmod), szSym, pext);
            fInclude = false;
            break;
        case 6:
            if (CON_cb(pconOld) < CON_cb(pcon)) {
                CON_flags(pconOld) |= 0x800;
                EXT_pcon(pext) = pcon;
            } else {
                fInclude = false;
            }
            break;
        default:
            pcon->Fatal(0x4d0);
        }
    }
    HeapFree(Heap::hheap, 0, prgisym);
    if (ppld != NULL && fInclude)
        *ppld = (ILinkDataRO*)psymDef.p;
    return fInclude;
}


// @ 0x00491de0
// appends a long name to the string table's block (after a 4-byte size slot on first use); returns its offset
unsigned long AppendLongName(StringTableBase* pst, const char* sz)
{
    if (pst->blk.pb == NULL) {
        AllocBlk(&pst->blk, 4);
        pst->blk.cb += 4;
    }
    unsigned long ib = pst->blk.cb;
    unsigned int cb = strlen(sz) + 1;
    if (pst->blk.cbAlloc - ib < cb)
        GrowBlk(&pst->blk, ib + cb);
    memcpy(pst->blk.pb + pst->blk.cb, sz, cb);
    pst->blk.cb += cb;
    return ib;
}

static int HeightLSL(LSL* p)
{
    return p ? p->height : 0;
}

// @ 0x00491e40
void AVLRotateLeft(LSL** pp)
{
    LSL* pn = *pp;
    LSL* pr = pn->right;
    *pp = pr;
    pn->right = pr->left;
    pr->left = pn;
    pn->height = (HeightLSL(pn->left) < HeightLSL(pn->right) ? HeightLSL(pn->right) : HeightLSL(pn->left)) + 1;
    pr->height = (HeightLSL(pr->left) < HeightLSL(pr->right) ? HeightLSL(pr->right) : HeightLSL(pr->left)) + 1;
}

// @ 0x00491ed0
void AVLRotateRight(LSL** pp)
{
    LSL* pn = *pp;
    LSL* pl = pn->left;
    *pp = pl;
    pn->left = pl->right;
    pl->right = pn;
    pn->height = (HeightLSL(pn->left) < HeightLSL(pn->right) ? HeightLSL(pn->right) : HeightLSL(pn->left)) + 1;
    pl->height = (HeightLSL(pl->left) < HeightLSL(pl->right) ? HeightLSL(pl->right) : HeightLSL(pl->left)) + 1;
}

// @ 0x00491f60
// retraces an AVL insertion: rebalances the nodes on the recorded path, deepest first
void AVLBalance(Array<LSL**>& path)
{
    for (unsigned int i = path.cItem; i != 0; i--) {
        LSL** pp = path.rg[i - 1];
        LSL* pn = *pp;
        int hl = HeightLSL(pn->left);
        int hr = HeightLSL(pn->right);
        if (hr - hl > 1) {
            if (HeightLSL(pn->right->left) > HeightLSL(pn->right->right))
                AVLRotateRight(&pn->right);
            AVLRotateLeft(pp);
        } else if (hr - hl < -1) {
            if (HeightLSL(pn->left->left) < HeightLSL(pn->left->right))
                AVLRotateLeft(&pn->left);
            AVLRotateRight(pp);
        } else {
            pn->height = (hl < hr ? hr : hl) + 1;
        }
    }
}

// @ 0x00492030
// offset of a long name in the string table, adding it (to the AVL tree and the block) when new
unsigned long LookupLongName(StringTableUnique* pst, const char* sz)
{
    static Array<LSL**> path;
    LSL* pn = pst->root;
    LSL** ppLink = &pst->root;
    path.setSize(0);
    for (;;) {
        if (pn == NULL) {
            LSL* pnew = (LSL*)PvAllocVirtHeap(&pst->plheapv, sizeof(LSL));
            pnew->height = 1;
            pnew->offset = AppendLongName(pst, sz);
            pnew->left = NULL;
            pnew->right = NULL;
            *ppLink = pnew;
            AVLBalance(path);
            return pnew->offset;
        }
        int cmp = strcmp(sz, (const char*)pst->blk.pb + pn->offset);
        if (cmp == 0)
            return pn->offset;
        if (path.cItem + 1 < 0x20000001 && path.setSize(path.cItem + 1))
            path.rg[path.cItem - 1] = ppLink;
        if (cmp > -1)
            ppLink = &pn->right;
        else
            ppLink = &pn->left;
        pn = *ppLink;
    }
}

// @ 0x00492160
// offset of an existing long name in the global long-name table (the table argument is constant)
unsigned long SearchLongName(StringTableUnique*, const char* sz)
{
    LSL* pn = g_stLongNames.root;
    for (;;) {
        if (pn == NULL)
            return 0;
        int cmp = strcmp(sz, (const char*)g_stLongNames.blk.pb + pn->offset);
        if (cmp == 0)
            return pn->offset;
        pn = (cmp < 0) ? pn->left : pn->right;
    }
}

// @ 0x004921d0
int __cdecl Compare(const void* pva, const void* pvb)
{
    return strcmp(*(const char* const*)pva, *(const char* const*)pvb);
}


// @ 0x00492210
// maps the COFF string table (4-byte size + strings); *ppsz is its address, 0 if it can't be mapped
bool ReadStringTableMapped(int fd, long ibSyms, unsigned long* pcb, char** ppsz, unsigned long cbSyms)
{
    if (fd == 0) {
        *ppsz = NULL;
        *pcb = 0;
    }
    s_fStrTabMapped = false;
    unsigned long* pcbTab = (unsigned long*)PbMappedRegion(fd, ibSyms, 4);
    if (pcbTab != NULL) {
        unsigned long cb = *pcbTab;
        *pcb = cb;
        if (cb == 0)
            *ppsz = NULL;
        if (cb == 4 && cbSyms == 0) {
            *pcb = 0;
            *ppsz = NULL;
        }
        unsigned char* pb = PbMappedRegion(fd, ibSyms, cb + cbSyms);
        if (pb != NULL && pb[*pcb - 1] == '\0') {
            *ppsz = (char*)pb;
            s_fStrTabMapped = true;
            s_fStrTabRead = true;
            return true;
        }
    }
    *ppsz = NULL;
    return false;
}

// @ 0x004922c0
// the COFF string table: mapped when possible, else read into the shared block; NULL (and a warning when
// the file is damaged) if there is none
char* ReadStringTable(int fd, const wchar_t* szFile, long ibStrTab, unsigned long* pcb)
{
    if (ibStrTab == 0) {
        *pcb = 0;
        return NULL;
    }
    s_fStrTabMapped = false;
    unsigned long* pcbTab = (unsigned long*)PbMappedRegion(fd, ibStrTab, 4);
    if (pcbTab != NULL) {
        unsigned long cb = *pcbTab;
        *pcb = cb;
        if (cb == 0)
            return NULL;
        if (cb == 4) {
            *pcb = 0;
            return NULL;
        }
        unsigned char* pb = PbMappedRegion(fd, ibStrTab, cb);
        if (pb != NULL && pb[*pcb - 1] == '\0') {
            s_fStrTabMapped = true;
            s_fStrTabRead = true;
            return (char*)pb;
        }
    }
    unsigned long cbFile = FileLength(fd);
    if (cbFile >= (unsigned long)ibStrTab && cbFile - ibStrTab > 3) {
        FileSeek(fd, ibStrTab, SEEK_SET);
        FileRead(fd, pcb, 4);
        unsigned long cb = *pcb;
        if (cb <= cbFile - ibStrTab) {
            if (cb == 0)
                return NULL;
            if (cb != 4) {
                AllocBlk(&g_blkStrTab, cb);
                char* pch = (char*)g_blkStrTab.pb;
                FileSeek(fd, ibStrTab, SEEK_SET);
                FileRead(fd, pch, cb);
                if (pch[*pcb - 1] != '\0')
                    Warning(szFile, 0xfb3);
                s_fStrTabRead = true;
                return pch;
            }
            *pcb = 0;
            return NULL;
        }
    }
    Warning(szFile, 0xfc8);
    *pcb = 0;
    return NULL;
}

// @ 0x004923e0
// the symbol table as extended-format symbols (reading standard ones and converting them when needed)
_IMAGE_SYMBOL_EX* ReadSymbolTableEx(int fd, unsigned long ibSyms, unsigned long cSyms, bool fEx, bool fMap)
{
    static bool s_fInit;
    static BLK s_blkSyms;
    if (!s_fInit) {
        s_fInit = true;
        s_blkSyms.pb = NULL;
        s_blkSyms.cb = 0;
        s_blkSyms.cbAlloc = 0;
    }
    if (!fEx) {
        _IMAGE_SYMBOL* psym = ReadSymbolTableT<_IMAGE_SYMBOL>(fd, ibSyms, cSyms, fMap);
        if (!s_fSymTabMapped) {
            AllocBlk(&g_blkSymTabEx, cSyms * sizeof(_IMAGE_SYMBOL_EX));
            BLK t = g_blkSymTab;
            g_blkSymTab = s_blkSyms;
            s_blkSyms = t;
        } else {
            AllocBlk(&g_blkSymTabEx, cSyms * sizeof(_IMAGE_SYMBOL_EX));
            s_fSymTabAlloc = true;
        }
        ConvertRgImgSymToRgImgSymEx(psym, cSyms, (_IMAGE_SYMBOL_EX*)g_blkSymTabEx.pb);
        return (_IMAGE_SYMBOL_EX*)g_blkSymTabEx.pb;
    }
    return ReadSymbolTableT<_IMAGE_SYMBOL_EX>(fd, ibSyms, cSyms, fMap);
}

// @ 0x004924c0
// checks the fields of a short-import object header
void ValidateImportHeader(const wchar_t* szFile, const IMPORT_OBJECT_HEADER* phdr)
{
    if (phdr->Version != 0)
        Fatal(szFile, 0x4ac);
    if (phdr->Type > 2)
        Fatal(szFile, 0x4ad);
    if (phdr->NameType > 3)
        Fatal(szFile, 0x4ae);
    if (phdr->Reserved != 0)
        Fatal(szFile, 0x4af);
}

// @ 0x00492520
// reads the first bytes of an input file and classifies it (1 COFF object, 2 bigobj, 3/4 import/anon object)
void ReadFileHeader(int fd, const wchar_t* szFile, LinkerInputFileHeaderInfo* pinfo, _IMAGE_FILE_HEADER* pfh)
{
    FileRead(fd, &pinfo->hdr, 0x14);
    if (pinfo->anon.Sig1 == 0 && pinfo->anon.Sig2 == 0xffff) {
        if (pinfo->anon.Version == 0) {   // short import object
            ValidateImportHeader(szFile, (IMPORT_OBJECT_HEADER*)&pinfo->hdr);
            pinfo->kind = 3;
            return;
        }
        pinfo->kind = 4;
        unsigned int cbMore;
        if (pinfo->anon.Version < 2) {
            cbMore = 0xc;
            *(unsigned long*)&pinfo->rgbExtra[0xc] = 0;
        } else {
            cbMore = 0x18;
        }
        FileRead(fd, pinfo->rgbExtra, cbMore);
        if (IsEqualGUID(*(GUID*)pinfo->anon.ClassID, s_guidBigObj)) {
            pinfo->kind = 2;
            FileRead(fd, pinfo->rgbExtra, 0x14);
        }
    } else {
        pinfo->kind = 1;
        if (pinfo->hdr.NumberOfSections > 0xfeff)
            Fatal(szFile, 0x470);
        if (pfh != NULL)
            *pfh = pinfo->hdr;
    }
}

// @ 0x00492670
// writes a COFF file header (flagging 0x100 = 32BIT_MACHINE when fNo32 is clear) and returns a copy
void WriteFileHeader(int fd, bool f32, _IMAGE_FILE_HEADER* pfhOut, _IMAGE_FILE_HEADER* pfh)
{
    if (!f32)
        pfh->Characteristics |= 0x100;
    if (pfhOut != NULL)
        *pfhOut = *pfh;
    if (fCtrlCSignal)
        BadExitCleanup();
    FileWrite(fd, pfh, 0x14);
}


// @ 0x004926f0
// PE32+ optional header -> PE32 (ImageBase and the stack/heap sizes are truncated; BaseOfData is supplied)
void ConvertOHdr64To32(unsigned long ulBaseOfData, _IMAGE_OPTIONAL_HEADER64* p64, _IMAGE_OPTIONAL_HEADER* p32)
{
    p32->Magic = p64->Magic;
    p32->MajorLinkerVersion = p64->MajorLinkerVersion;
    p32->MinorLinkerVersion = p64->MinorLinkerVersion;
    p32->SizeOfCode = p64->SizeOfCode;
    p32->SizeOfInitializedData = p64->SizeOfInitializedData;
    p32->SizeOfUninitializedData = p64->SizeOfUninitializedData;
    p32->AddressOfEntryPoint = p64->AddressOfEntryPoint;
    p32->BaseOfCode = p64->BaseOfCode;
    p32->BaseOfData = ulBaseOfData;
    p32->ImageBase = (DWORD)p64->ImageBase;
    p32->SectionAlignment = p64->SectionAlignment;
    p32->FileAlignment = p64->FileAlignment;
    p32->MajorOperatingSystemVersion = p64->MajorOperatingSystemVersion;
    p32->MinorOperatingSystemVersion = p64->MinorOperatingSystemVersion;
    p32->MajorImageVersion = p64->MajorImageVersion;
    p32->MinorImageVersion = p64->MinorImageVersion;
    p32->MajorSubsystemVersion = p64->MajorSubsystemVersion;
    p32->MinorSubsystemVersion = p64->MinorSubsystemVersion;
    p32->Win32VersionValue = p64->Win32VersionValue;
    p32->SizeOfImage = p64->SizeOfImage;
    p32->SizeOfHeaders = p64->SizeOfHeaders;
    p32->CheckSum = p64->CheckSum;
    p32->Subsystem = p64->Subsystem;
    p32->DllCharacteristics = p64->DllCharacteristics;
    p32->SizeOfStackReserve = (DWORD)p64->SizeOfStackReserve;
    p32->SizeOfStackCommit = (DWORD)p64->SizeOfStackCommit;
    p32->SizeOfHeapReserve = (DWORD)p64->SizeOfHeapReserve;
    p32->SizeOfHeapCommit = (DWORD)p64->SizeOfHeapCommit;
    p32->LoaderFlags = p64->LoaderFlags;
    p32->NumberOfRvaAndSizes = p64->NumberOfRvaAndSizes;
    memcpy(p32->DataDirectory, p64->DataDirectory, sizeof(p32->DataDirectory));
}

// @ 0x004927d0
// PE32 optional header -> PE32+ (BaseOfData is returned separately)
void ConvertOHdr32To64(unsigned long& ulBaseOfData, _IMAGE_OPTIONAL_HEADER* p32, _IMAGE_OPTIONAL_HEADER64* p64)
{
    p64->Magic = p32->Magic;
    p64->MajorLinkerVersion = p32->MajorLinkerVersion;
    p64->MinorLinkerVersion = p32->MinorLinkerVersion;
    p64->SizeOfCode = p32->SizeOfCode;
    p64->SizeOfInitializedData = p32->SizeOfInitializedData;
    p64->SizeOfUninitializedData = p32->SizeOfUninitializedData;
    p64->AddressOfEntryPoint = p32->AddressOfEntryPoint;
    p64->BaseOfCode = p32->BaseOfCode;
    ulBaseOfData = p32->BaseOfData;
    p64->ImageBase = p32->ImageBase;
    p64->SectionAlignment = p32->SectionAlignment;
    p64->FileAlignment = p32->FileAlignment;
    p64->MajorOperatingSystemVersion = p32->MajorOperatingSystemVersion;
    p64->MinorOperatingSystemVersion = p32->MinorOperatingSystemVersion;
    p64->MajorImageVersion = p32->MajorImageVersion;
    p64->MinorImageVersion = p32->MinorImageVersion;
    p64->MajorSubsystemVersion = p32->MajorSubsystemVersion;
    p64->MinorSubsystemVersion = p32->MinorSubsystemVersion;
    p64->Win32VersionValue = p32->Win32VersionValue;
    p64->SizeOfImage = p32->SizeOfImage;
    p64->SizeOfHeaders = p32->SizeOfHeaders;
    p64->CheckSum = p32->CheckSum;
    p64->Subsystem = p32->Subsystem;
    p64->DllCharacteristics = p32->DllCharacteristics;
    p64->SizeOfStackReserve = p32->SizeOfStackReserve;
    p64->SizeOfStackCommit = p32->SizeOfStackCommit;
    p64->SizeOfHeapReserve = p32->SizeOfHeapReserve;
    p64->SizeOfHeapCommit = p32->SizeOfHeapCommit;
    p64->LoaderFlags = p32->LoaderFlags;
    p64->NumberOfRvaAndSizes = p32->NumberOfRvaAndSizes;
    memcpy(p64->DataDirectory, p32->DataDirectory, sizeof(p64->DataDirectory));
}

// @ 0x004928c0
// reads cbOpt bytes of optional header (PE32 or PE32+) into a PE32+ header and copies up to 16 data directories
void ReadOptionalHeader(int fd, _IMAGE_OPTIONAL_HEADER64& oh, unsigned long& ulBaseOfData, unsigned long cbOpt,
                        _IMAGE_DATA_DIRECTORY* rgdd)
{
    union {
        _IMAGE_OPTIONAL_HEADER64 h64;
        _IMAGE_OPTIONAL_HEADER h32;
        unsigned char rgb[0xf0];
    } buf;
    if (cbOpt != 0) {
        if (cbOpt > 0xef)
            cbOpt = 0xf0;
        FileRead(fd, &buf, cbOpt);
        if (buf.h64.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC)
            memcpy(&oh, &buf, 0xf0);
        else
            ConvertOHdr32To64(ulBaseOfData, &buf.h32, &oh);
        unsigned long c = oh.NumberOfRvaAndSizes;
        if (c > 15)
            c = 16;
        memcpy(rgdd, oh.DataDirectory, c * sizeof(_IMAGE_DATA_DIRECTORY));
    }
}

// @ 0x00492980
void WriteRelocations(int fd, _IMAGE_RELOCATION* prgReloc, unsigned long cReloc)
{
    FileWrite(fd, prgReloc, cReloc * sizeof(_IMAGE_RELOCATION));
}

// @ 0x004929d0
// copy of the output file name with its extension replaced by ".map" (both arguments are constant in the
// callers and unused here)
wchar_t* SzModifyFilename(const wchar_t*, const wchar_t*)
{
    wchar_t szDrive[4];
    wchar_t szDir[256];
    wchar_t szFname[256];
    wchar_t szExt[256];
    wchar_t szPath[260];
    _wsplitpath_s(OutFilename, szDrive, 3, szDir, 256, szFname, 256, szExt, 256);
    _wmakepath_s(szPath, 260, szDrive, szDir, szFname, L".map");
    size_t cb = (wcslen(szPath) + 1) * 2;
    wchar_t* sz = (wchar_t*)PvAllocInl(cb);
    memcpy(sz, szPath, cb);
    return sz;
}

// @ 0x00492ab0
// "Microsoft (R) <tool> Version ..." banner, then the saved command line
void PrintLogo(void)
{
    if (fNoLogo)
        return;
    const wchar_t* szTool;
    switch (Tool) {
    case 1:  szTool = L"CIL to Native Converter"; break;
    case 2:  szTool = L"COFF/PE Dumper";          break;
    case 3:  szTool = L"COFF/PE Editor";          break;
    case 4:  szTool = L"Library Manager";         break;
    default: szTool = L"Incremental Linker";      break;
    }
    StdOutPrintf(L"Microsoft (R) %s Version 8.00.50727.762\nCopyright (C) Microsoft Corporation.  All rights reserved.\n\n", szTool);
    if (blkCmdLine.pb != NULL) {
        if (*(wchar_t*)(blkCmdLine.pb + (blkCmdLine.cb & ~1u) - 2) != L'\n')
            BlkAppendWch(&blkCmdLine, L'\n');
        BlkAppendWch(&blkCmdLine, 0);
        StdOutPrintf(L"%s", blkCmdLine.pb);
        if (blkCmdLine.pb != NULL) {
            HeapFree(Heap::hheap, 0, blkCmdLine.pb);
            blkCmdLine.pb = NULL;
            blkCmdLine.cbAlloc = 0;
            blkCmdLine.cb = 0;
        }
    }
    StdOutFlush();
    fNoLogo = true;
}


// @ 0x00492c10
// the real name of a section from an object's 8-byte name field: "/nnnnnnn" (decimal) and "//xxxxxx" (base 64)
// are offsets into the long-names table
const char* SzObjSectionName(const char* szName8, const char* szLongNames)
{
    size_t i;
    for (i = 0; i < 8; i++) {
        s_szSecName[i] = szName8[i];
        if (szName8[i] == '\0') {
            memset(&s_szSecName[i + 1], 0, 8 - i - 1);
            break;
        }
    }
    if (s_szSecName[0] == '/') {
        if (s_szSecName[1] == '/') {
            __B64 b64;
            b64.ConvertToUint(&s_szSecName[2]);
            if (b64.ui != 0)
                return szLongNames + b64.ui;
        } else {
            unsigned int ib;
            if (sscanf_s(&s_szSecName[1], "%7u", &ib) == 1)
                return szLongNames + ib;
        }
    }
    return s_szSecName;
}

// @ 0x00492ce0
// rounds an RVA up to the alignment in the section characteristics (IMAGE_SCN_ALIGN_*, default 16)
unsigned long RvaAlign(unsigned long rva, unsigned long flags)
{
    switch (flags & 0xf00000) {
    case 0:
    case 0x500000: return (rva + 0xf) & 0xfffffff0;
    case 0x200000: return (rva + 1) & 0xfffffffe;
    case 0x300000: return (rva + 3) & 0xfffffffc;
    case 0x400000: return (rva + 7) & 0xfffffff8;
    case 0x600000: return (rva + 0x1f) & 0xffffffe0;
    case 0x700000: return (rva + 0x3f) & 0xffffffc0;
    case 0x800000: return (rva + 0x7f) & 0xffffff80;
    case 0x900000: return (rva + 0xff) & 0xffffff00;
    case 0xa00000: return (rva + 0x1ff) & 0xfffffe00;
    case 0xb00000: return (rva + 0x3ff) & 0xfffffc00;
    case 0xc00000: return (rva + 0x7ff) & 0xfffff800;
    case 0xd00000: return (rva + 0xfff) & 0xfffff000;
    case 0xe00000: return (rva + 0x1fff) & 0xffffe000;
    }
    return rva;
}

// @ 0x00492e10
void AddToLext(LEXT** pplext, EXTERNAL* pext)
{
    LEXT* plext = (LEXT*)HeapAlloc(Heap::hheap, 0, sizeof(LEXT));
    if (plext == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    plext->pext = pext;
    plext->plextNext = *pplext;
    *pplext = plext;
}

// @ 0x00492e40
// true if the input file's machine type is one the linker knows; otherwise warns
bool FValidFileHdr(const wchar_t* szFile, const LinkerInputFileHeaderInfo& info)
{
    unsigned short wMachine;
    if (info.kind == 1) {
        wMachine = info.hdr.Machine;
    } else {
        if (info.kind != 2)
            Fatal(NULL, LNK_INTERNALERR);
        wMachine = info.wMachineBig;
    }
    switch (wMachine) {
    case 0:
    case 0x14c:
    case 0x162:
    case 0x166:
    case 0x168:
    case 0x1a6:
    case 0x1c0:
    case 0x1c2:
    case 0x200:
    case 0x266:
    case 0x366:
    case 0x466:
    case 0xebc:
    case 0x8664:
        return true;
    }
    Warning(szFile, 0xfd0, (unsigned int)wMachine);
    return false;
}

// @ 0x00492ef0
// true when the full path of szFile equals that of an earlier argument (case-insensitive)
bool FDupFilename(const wchar_t* szFile, ARGUMENT_LIST* parg, wchar_t* szFull)
{
    wchar_t szOther[260];
    if (_wfullpath(szFull, szFile, 260) == NULL)
        Fatal(NULL, 0x450);
    for (; parg != NULL; parg = parg->pargNext) {
        if (_wfullpath(szOther, parg->szArg, 260) == NULL)
            Fatal(NULL, 0x450, parg->szArg);
        if (lstrcmpiW(szFull, szOther) == 0)
            return true;
    }
    return false;
}

// @ 0x00492fb0
// the output file must not also be an input
void CheckDupFilename(const wchar_t* szFile, ARGUMENT_LIST* parg)
{
    wchar_t szFull[260];
    if (FDupFilename(szFile, parg, szFull)) {
        OutFilename = NULL;
        Fatal(NULL, 0x47d, szFull);
    }
}

// @ 0x00493010
const wchar_t* SzSubsystemOption(unsigned short wSubsystem)
{
    switch (wSubsystem) {
    case 1:    return L"/SUBSYSTEM:NATIVE";
    case 2:    return L"/SUBSYSTEM:WINDOWS";
    case 3:    return L"/SUBSYSTEM:CONSOLE";
    case 7:    return L"/SUBSYSTEM:POSIX";
    case 9:    return L"/SUBSYSTEM:WINDOWSCE";
    case 10:   return L"/SUBSYSTEM:EFI_APPLICATION";
    case 0xb:  return L"/SUBSYSTEM:EFI_BOOT_SERVICE_DRIVER";
    case 0xc:  return L"/SUBSYSTEM:EFI_RUNTIME_DRIVER";
    case 0xd:  return L"/SUBSYSTEM:EFI_ROM";
    case 0xe:  return L"/SUBSYSTEM:XBOX";
    case 0x10: return L"/SUBSYSTEM:BOOT_APPLICATION";
    }
    return NULL;
}

// @ 0x004930b0
// computes the PE checksum of the output file (mapped if possible, else through imagehlp) and stores it
void IMAGE::Checksum(void)
{
    DWORD dwHdrSum, dwSum;
    long cb = FileLength(FileWriteHandle);
    unsigned char* pb = PbMappedRegion(FileWriteHandle, 0, cb);
    if (pb == NULL) {
        FileClose(FileWriteHandle, true);
        const wchar_t* szOut = OutFilename;
        if (MapFileAndCheckSumW(szOut, &dwHdrSum, &dwSum) != 0)
            Warning(NULL, 0xfe5, szOut);
        FileWriteHandle = FileOpen(OutFilename, 0x180, 0, 0);
        IMG_checksum(this) = dwSum;
        (this->*WriteHeader)(FileWriteHandle);
        return;
    }
    PIMAGE_NT_HEADERS pnt = CheckSumMappedFile(pb, cb, &dwHdrSum, &dwSum);
    if (pnt == NULL)
        Warning(NULL, 0xfe5, OutFilename);
    else
        pnt->OptionalHeader.CheckSum = dwSum;
}


// @ 0x00493180
unsigned short wMachineFromSz(const wchar_t* sz)
{
    if (_wcsicmp(sz, L"AMD64") == 0)     return 0x8664;
    if (_wcsicmp(sz, L"ARM") == 0)       return 0x1c0;
    if (_wcsicmp(sz, L"EBC") == 0)       return 0xebc;
    if (_wcsicmp(sz, L"I386") == 0 || _wcsicmp(sz, L"IX86") == 0 || _wcsicmp(sz, L"X86") == 0)
        return 0x14c;
    if (_wcsicmp(sz, L"IA64") == 0)      return 0x200;
    if (_wcsicmp(sz, L"MIPS") == 0)      return 0x166;
    if (_wcsicmp(sz, L"MIPS16") == 0)    return 0x266;
    if (_wcsicmp(sz, L"MIPSFPU") == 0)   return 0x366;
    if (_wcsicmp(sz, L"MIPSFPU16") == 0) return 0x466;
    if (_wcsicmp(sz, L"SH4") == 0)       return 0x1a6;
    if (_wcsicmp(sz, L"THUMB") == 0)     return 0x1c2;
    if (_wcsicmp(sz, L"X64") == 0)       return 0x8664;
    return 0;
}

// @ 0x004932c0
bool bv_readBit(void* bv, unsigned int i)
{
    return ((1u << (i & 0x1f)) & ((unsigned int*)bv)[i >> 5]) != 0;
}

// @ 0x004932e0
// sets bit i and returns its previous value
bool bv_setAndReadBit(void* bv, unsigned int i)
{
    unsigned int mask = 1u << (i & 0x1f);
    unsigned int dw = ((unsigned int*)bv)[i >> 5];
    unsigned int old = dw & mask;
    if (old == 0)
        ((unsigned int*)bv)[i >> 5] = dw | mask;
    return old != 0;
}

// @ 0x00493310
// lines per page for the help pager: the console window height - 1, or "unlimited" when stdout is redirected
static int CLinesPage(void)
{
    if (_isatty(1) == 0)
        return 0x7fffffff - 1;
    HANDLE h = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        BOOL f = GetConsoleScreenBufferInfo(h, &csbi);
        CloseHandle(h);
        if (f) {
            int c = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
            if (c >= 2)
                return c - 1;
        }
    }
    return 0x7fffffff - 1;
}

// @ 0x004933a0
// default page size of the target machine (IA64: 8K)
unsigned long CbDefPage(IMAGE* pimage)
{
    unsigned long cb = 0x1000;
    if (IMG_wMachine(pimage) == 0x200)
        cb = 0x2000;
    return cb;
}

// @ 0x00493460
// prints the help messages iFirst..iLast, a console page at a time
void EmitHelp(unsigned int iFirst, unsigned int iLast)
{
    int cLinesPage = CLinesPage();
    PrintLogo();
    SetConsoleCtrlHandler(ControlCHandler, 0);
    const wchar_t* szLine = NULL;
    unsigned int cLines = 0;
    for (unsigned int i = iFirst; i <= iLast; i++) {
        if (szLine != NULL && cLines != 0 && cLines % cLinesPage == 0) {
            const wchar_t* szMore = GetErrorFormatString(0x2338);
            if (szMore == NULL)
                StdOutPrintf(L"(press <return> to continue)");
            else
                StdOutPrintf(L"%s", szMore);
            StdOutFlush();
            wint_t wc;
            do {
                wc = getwchar();
            } while (wc != L'\n' && wc != WEOF);
        }
        szLine = GetErrorFormatString(i);
        if (szLine != NULL) {
            cLines++;
            StdOutPuts(szLine);
            StdOutPutc(L'\n');
            StdOutFlush();
        }
    }
}

// @ 0x00493590
// releases everything that must not outlive the link (files, temp files, repro state, COM)
void OnExitCleanup(void)
{
    FileCloseAll();
    RemoveConvertTempFilesPNL(&FilenameArguments);
    RemoveConvertTempFilesPNL(&ObjectFilenameArguments);
    if (szReproDir != NULL) {
        if (pfileReproResponse != NULL)
            fclose(pfileReproResponse);
        free(szReproDir);
        szReproDir = NULL;
    }
    if (g_pmodCIL != NULL && MOD_pobj(g_pmodCIL) != NULL)
        VCALL0(MOD_pobj(g_pmodCIL), 8);
    if (g_pILHandler != NULL) {
        VCALL0(g_pILHandler, 8);
        g_pILHandler = NULL;
    }
    if (g_pCOMObj != NULL) {
        VCALL0(g_pCOMObj, 8);
        g_pCOMObj = NULL;
    }
    if (fUnInitCOM)
        CoUninitialize();
    if (g_fClearLinkRepro)
        _wputenv_s(L"LINK_REPRO", L"");
}


// @ 0x00493660
// merges the saved .idlsym buffers with the IDLMerge DLL (g_IDLStuff.szDll) into szOut; skips the rewrite when the
// file already has the same bytes. DRAFT: the exact IDLMerge argument list is not recovered.
bool MergeIDL(Array<void*>& rgpv, Array<int>& rgcb, bool fOverwrite, const wchar_t* szOut)
{
    Buffer buf(NULL, NULL, Buffer::GetDefaultAllocator());
    buf.Ensure(0x10000);
    HMODULE hmod = LoadLibraryW(g_IDLStuff.szDll);
    if (hmod == NULL)
        Fatal(NULL, 0x493, g_IDLStuff.szDll);
    typedef unsigned char (__stdcall* PFNIDLMERGE)(void*, int, void*, Buffer*);
    PFNIDLMERGE pfn = (PFNIDLMERGE)GetProcAddress(hmod, "IDLMerge");
    if (pfn == NULL)
        Fatal(NULL, 0x495, "IDLMerge", g_IDLStuff.szDll);
    szPhase = L"MergeIDL";
    if ((pfn(rgpv.rg, rgcb.cItem, rgcb.rg, &buf) & 0xff) != 0)
        Fatal(NULL, 0x4e2);
    unsigned char* pbNew = buf.pbStart;
    if (buf.pbEnd == buf.pbStart)
        return false;
    struct _stat64i32 st;
    if (fOverwrite && _wstat64i32(szOut, &st) == 0) {
        int fd = FileOpen(szOut, 0x100, 0, 0);
        long cb = FileSeek(fd, 0, SEEK_END);
        if (buf.pbEnd - buf.pbStart == cb) {
            Buffer bufOld(NULL, NULL, Buffer::GetDefaultAllocator());
            if (bufOld.Ensure(cb)) {
                FileSeek(fd, 0, SEEK_SET);
                FileRead(fd, bufOld.pbStart, cb);
                if (memcmp(bufOld.pbStart, pbNew, cb) == 0) {
                    FileClose(fd, true);
                    FreeLibrary(hmod);
                    if (fTest)
                        PostNote(NULL, 0x1790);
                    return false;
                }
            }
        }
        FileClose(fd, true);
    }
    int fd = FileOpen(szOut, 0x80, 0, 0);
    FileWrite(fd, pbNew, buf.pbEnd - buf.pbStart);
    FileClose(fd, true);
    FreeLibrary(hmod);
    return true;
}

// @ 0x004939b0
// writes the side-by-side .manifest: header, one <dependency> per distinct assembly, trailer
void WriteManifest(IMAGE* pimage)
{
    if (IMG_fManifest(pimage) == 0 || IMG_fNoManifest(pimage) != 0)
        return;
    wchar_t* szFile = IMG_szManifest(pimage);
    if (szFile == NULL) {
        size_t cch = wcslen(OutFilename) + 10;
        szFile = (wchar_t*)PvAllocInl(cch * 2);
        wcscpy_s(szFile, cch, OutFilename);
        wcscat_s(szFile, cch, L".manifest");
    }
    int fd = FileOpen(szFile, 0x80, 0, 0);
    if (IMG_fManifestHdr(pimage))
        FileWrite(fd, s_szManifestHeader, s_cbManifestHeader);
    Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> > mapSeen(0);
    for (MANIFEST_DEP* pdep = IMG_pdepFirst(pimage); pdep != NULL; pdep = pdep->pnext) {
        if (!mapSeen.contains((unsigned short*)pdep->sz)) {
            mapSeen.add((unsigned short*)pdep->sz, 1);
            char* szUtf8 = SzUtf8Dup(pdep->sz);
            FileWrite(fd, "  <dependency>\r\n    <dependentAssembly>\r\n      <assemblyIdentity ", 0x41);
            FileWrite(fd, szUtf8, strlen(szUtf8));
            FileWrite(fd, " />\r\n    </dependentAssembly>\r\n  </dependency>\r\n", 0x30);
            HeapFree(Heap::hheap, 0, szUtf8);
        }
    }
    if (IMG_fManifestHdr(pimage))
        FileWrite(fd, "</assembly>\r\n", 0xd);
    FileClose(fd, true);
    if (szFile != NULL && szFile != IMG_szManifest(pimage))
        HeapFree(Heap::hheap, 0, szFile);
}

// @ 0x00493cb0
// ICF'd release-on-destroy for every COMRefPtr<T> (the template's destructor body is the same code)
template<class T> COMRefPtr<T>::~COMRefPtr()
{
    if (p != NULL)
        VCALL0(p, 8);
}
// @ 0x00493cb0
template COMRefPtr<ICOFFAuxSym>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<ICOFFObj>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<ICOFFSymRO>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<ICOFFSymRW>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<ICOFFSymTabRO>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IEnumAuxSym>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IEnumCOFFSymRO>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IEnumCOFFSymRW>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IEnumContrib>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IEnumExternalFilenames2>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IEnumExternalFilenames>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IEnumPublics>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<ILinkDataRO>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<ILinkDataRW>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IMetaDataAssemblyImport>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IObjectContrib>::~COMRefPtr();
// @ 0x00493cb0
template COMRefPtr<IPublicSym>::~COMRefPtr();

// @ 0x00493cc0
template<class K, class V, class H> Map<K, V, H>::Map(unsigned int)
{
    rgKey.rg = (K*)PvAllocInl(sizeof(K));
    rgKey.cAlloc = 1;
    rgKey.cItem = 1;
    rgVal.rg = (V*)PvAllocInl(sizeof(V));
    rgVal.cAlloc = 1;
    rgVal.cItem = 1;
    isetUsed.rg = NULL;
    isetUsed.cdw = 0;
    isetUsed.cAlloc = 0;
    isetDeleted.rg = NULL;
    isetDeleted.cdw = 0;
    isetDeleted.cAlloc = 0;
    cItems = 0;
}
template Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::Map(unsigned int);


// @ 0x00493d80
template int Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::add(EXTERNAL*, WEAK_DEFAULT);

// @ 0x00493e70
template int Array<int>::setSize(unsigned int);
// @ 0x00493e70
template int Array<unsigned int>::setSize(unsigned int);
// @ 0x00493e70
template int Array<char*>::setSize(unsigned int);
// @ 0x00493e70
template int Array<MOD*>::setSize(unsigned int);
// @ 0x00493e70
template int Array<TkEmitTCEInfo*>::setSize(unsigned int);
// @ 0x00493e70
template int Array<Array<unsigned int>*>::setSize(unsigned int);
// @ 0x00493e70
template int Array<Array<CON*>*>::setSize(unsigned int);
// @ 0x00493e70
template int Array<void*>::setSize(unsigned int);
// @ 0x00493e70
template int Array<const char*>::setSize(unsigned int);
// @ 0x00493e70
template int Array<const unsigned short*>::setSize(unsigned int);

// @ 0x00493f20
// "symbol defined in <module>" warning/error for a symbol multiply defined across modules
template<> void __stdcall MultiplyDefinedSym<MOD>(IMAGE* pimage, const wchar_t* szFile, const char* szSym, MOD* pmod)
{
    wchar_t szCom[526];
    const wchar_t* szWhere = szCom;
    if (pmod == NULL)
        szWhere = L"a previous module";
    else
        MOD_SzComName(pmod, szCom, 524);
    wchar_t* szOut = SzOutputSymbolName(szSym, true);
    if (Tool == 5 && (IMG_bFlags18c(pimage) & 2) == 0)
        Error(szFile, 0x7d5, szOut, szWhere);
    else
        Warning(NULL, 0xfa6, szOut, szWhere);
    HeapFree(Heap::hheap, 0, szOut);
    fMultipleDefinitions = true;
}

// @ 0x00493fe0
template<> void __stdcall MultiplyDefinedSym<CON>(IMAGE* pimage, const wchar_t* szFile, const char* szSym, CON* pcon)
{
    wchar_t szCom[526];
    const wchar_t* szWhere = szCom;
    if (pcon == NULL)
        szWhere = L"a previous module";
    else
        pcon->SzComName(szCom, 524);
    wchar_t* szOut = SzOutputSymbolName(szSym, true);
    if (Tool == 5 && (IMG_bFlags18c(pimage) & 2) == 0)
        Error(szFile, 0x7d5, szOut, szWhere);
    else
        Warning(NULL, 0xfa6, szOut, szWhere);
    HeapFree(Heap::hheap, 0, szOut);
    fMultipleDefinitions = true;
}

// @ 0x00494090
template int Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::map(EXTERNAL*, TKMOD*) const;

// @ 0x004940d0
template int Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::contains(EXTERNAL*) const;

// @ 0x004940f0
template int Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::add(EXTERNAL*, TKMOD);

// @ 0x004941e0
// reads cSyms 18-byte-wide (extended: 20) COFF symbols at ibSyms; mapped when possible (extended variant)
template<> _IMAGE_SYMBOL_EX* __stdcall ReadSymbolTableT<_IMAGE_SYMBOL_EX>(int fd, unsigned long ibSyms, unsigned long cSyms, bool fNoMap)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"ReadSymbolTableT";
    _IMAGE_SYMBOL_EX* psym = fNoMap ? NULL : (_IMAGE_SYMBOL_EX*)PbMappedRegion(fd, ibSyms, cSyms * sizeof(_IMAGE_SYMBOL_EX));
    s_fSymTabMapped = psym != NULL;
    if (s_fSymTabMapped) {
        s_fSymTabAlloc = true;
        szPhase = szPhaseSave;
        return psym;
    }
    AllocBlk(&g_blkSymTab, cSyms * sizeof(_IMAGE_SYMBOL_EX));
    psym = (_IMAGE_SYMBOL_EX*)g_blkSymTab.pb;
    FileSeek(fd, ibSyms, SEEK_SET);
    FileRead(fd, psym, cSyms * sizeof(_IMAGE_SYMBOL_EX));
    szPhase = szPhaseSave;
    return psym;
}

// @ 0x00494310
template<> _IMAGE_SYMBOL* __stdcall ReadSymbolTableT<_IMAGE_SYMBOL>(int fd, unsigned long ibSyms, unsigned long cSyms, bool fNoMap)
{
    const wchar_t* szPhaseSave = szPhase;
    szPhase = L"ReadSymbolTableT";
    _IMAGE_SYMBOL* psym = fNoMap ? NULL : (_IMAGE_SYMBOL*)PbMappedRegion(fd, ibSyms, cSyms * sizeof(_IMAGE_SYMBOL));
    s_fSymTabMapped = psym != NULL;
    if (s_fSymTabMapped) {
        s_fSymTabAlloc = true;
        szPhase = szPhaseSave;
        return psym;
    }
    AllocBlk(&g_blkSymTab, cSyms * sizeof(_IMAGE_SYMBOL));
    psym = (_IMAGE_SYMBOL*)g_blkSymTab.pb;
    FileSeek(fd, ibSyms, SEEK_SET);
    FileRead(fd, psym, cSyms * sizeof(_IMAGE_SYMBOL));
    szPhase = szPhaseSave;
    return psym;
}

// @ 0x00494440
template int Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::add(unsigned short*, unsigned char);

// @ 0x004944f0
// the metadata token of a CLR token symbol: its name (an aux string) parsed as hex
template<> unsigned int __stdcall TkFromCoffSym<CON, ICOFFSymRO>(CON* pcon, ICOFFSymRO* psym)
{
    COMRefPtr<ILinkDataRO> pld;
    const char* sz;
    if (VCALL(psym, 0x20, int (__stdcall*)(void*, void**), (void**)&pld.p) >= 0
        && VCALL(pld.p, 0xc, int (__stdcall*)(void*, const char**, void*), &sz, NULL) >= 0) {
        char* pchEnd;
        unsigned long tk = strtoul(sz, &pchEnd, 16);
        if (*pchEnd == '\0')
            return tk;
    }
    pcon->Fatal(0x4d3);
    return 0;
}
// @ 0x004944f0
template<> unsigned int __stdcall TkFromCoffSym<CON, ICOFFSymRW>(CON* pcon, ICOFFSymRW* psym)
{
    return TkFromCoffSym<CON, ICOFFSymRO>(pcon, (ICOFFSymRO*)psym);
}

// @ 0x004945b0
template int Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::grow();

// @ 0x004946e0
template int Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::grow();

// @ 0x00494810
template int Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::find(unsigned short*, unsigned int*) const;
// @ 0x00494810
template int Map<CON*, CON*, LHashClass2<void*, 7, 3> >::find(CON*, unsigned int*) const;
// @ 0x00494810
template int Map<CON*, MOD*, LHashClass2<void*, 7, 3> >::find(CON*, unsigned int*) const;
// @ 0x00494810
template int Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::find(CON*, unsigned int*) const;
// @ 0x00494810
template int Map<CON*, const char*, LHashClass2<void*, 7, 3> >::find(CON*, unsigned int*) const;
// @ 0x00494810
template int Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >::find(EXTERNAL*, unsigned int*) const;
// @ 0x00494810
template int Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::find(EXTERNAL*, unsigned int*) const;
// @ 0x00494810
template int Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::find(EXTERNAL*, unsigned int*) const;
// @ 0x00494810
template int Map<EXTERNAL*, unsigned __int64, LHashClass2<void*, 7, 3> >::find(EXTERNAL*, unsigned int*) const;
// @ 0x00494810
template int Map<MOD*, unsigned long, LHashClass2<void*, 7, 3> >::find(MOD*, unsigned int*) const;
// @ 0x00494810
template int Map<MOD*, Array<CON*>*, LHashClass2<void*, 7, 3> >::find(MOD*, unsigned int*) const;

// @ 0x004948d0
template int Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::grow();

// @ 0x00494a00
// EnumMap::reset: restart the enumeration (current index = -1)
template<class K, class V, class H> void EnumMap<K, V, H>::reset()
{
    iCur = -1;
}
// @ 0x00494a00
template class EnumMap<unsigned int, unsigned int, HashClassCRC<unsigned int> >;
// @ 0x00494a00
template class EnumMap<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >;
// @ 0x00494a00
template class EnumMap<unsigned long, unsigned int, RvaTargetHashClass>;
// @ 0x00494a00
template class EnumMap<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<CON*, CON*, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<CON*, MOD*, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<CON*, const char*, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<EXTERNAL*, unsigned __int64, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<MOD*, unsigned long, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class EnumMap<MOD*, Array<CON*>*, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class IncrEnumMap<EXTERNAL*, TOCMgr::TOCEntry*, LHashClass2<void*, 7, 3> >;
// @ 0x00494a00
template class IncrEnumMap<TOCMgr::StatID, TOCMgr::TOCEntry*, LHashClass<TOCMgr::StatID, 0> >;

// @ 0x00494a10
template int Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::transfer(EXTERNAL*, WEAK_DEFAULT*);

// @ 0x00494ab0
template int Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::transfer(EXTERNAL*, TKMOD*);

// @ 0x00494b50
template int Array<TKMOD>::setSize(unsigned int);
// @ 0x00494b50
template int Array<unsigned __int64>::setSize(unsigned int);

// @ 0x00494c00
template int Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::transfer(unsigned short*, unsigned char*);

// @ 0x00494ca0
template int Array<unsigned char>::setSize(unsigned int);

// @ 0x00494d40
// decodes up to 6 base-64 digits ("A-Za-z0-9+/", right-aligned, padded with 'A') into ui; status 1 ok, 2 bad
// digit, 4 overflow
void __B64::ConvertToUint(const char* sz)
{
    status = 0;
    ui = 0;
    ((unsigned int*)this)[2] = 0;
    ((unsigned int*)this)[3] = 0;
    size_t cch = strlen(sz);
    if (cch < 7) {
        memcpy(szDigits, "AAAAAA", 6);
        memcpy(szDigits + (6 - cch), sz, cch);
        for (unsigned int i = 0; i < 6; i++) {
            char ch = szDigits[i];
            if ((unsigned char)(ch - 'A') > 25 && (unsigned char)(ch - 'a') > 25 && (unsigned char)(ch - '0') > 9
                && ch != '+' && ch != '/')
                status = 2;
            if (i == 5 && ui > 0x3ffffff)
                status = 4;
            unsigned int v;
            if (ch < '0')
                v = (ch != '+') + 0x3e;
            else if (ch < ':')
                v = ch + 4;
            else if (ch < '[')
                v = ch - 'A';
            else
                v = ch - 'G';
            ui = (ui << 6) | v;
        }
    }
    status = 1;
}

// @ 0x00494e30
// adds a contribution to the ICF group of its COMDAT group, creating the group on first use
void ICFAddPCON(CON* pcon)
{
    for (unsigned int i = 0; i < g_rgICFGrp.cItem; i++) {
        ICF_GRP* pg = g_rgICFGrp.rg[i];
        if (pg->pgrp == CON_pgrp(pcon)) {
            if (pg->rgpcon.cItem + 1 > 0x20000000)
                return;
            if (pg->rgpcon.setSize(pg->rgpcon.cItem + 1))
                pg->rgpcon.rg[pg->rgpcon.cItem - 1] = pcon;
            return;
        }
    }
    void* pv = HeapAlloc(Heap::hheap, 0, sizeof(ICF_GRP));
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    ICF_GRP* pg = new (pv) ICF_GRP(CON_pgrp(pcon));
    if (g_rgICFGrp.cItem + 1 < 0x20000001 && g_rgICFGrp.setSize(g_rgICFGrp.cItem + 1))
        g_rgICFGrp.rg[g_rgICFGrp.cItem - 1] = pg;
    if (pg->rgpcon.cItem + 1 < 0x20000001 && pg->rgpcon.setSize(pg->rgpcon.cItem + 1))
        pg->rgpcon.rg[pg->rgpcon.cItem - 1] = pcon;
}

// @ 0x00494f50
ICF_GRP::ICF_GRP(GRP* pgrpIn)
{
    rgpcon.rg = (CON**)PvAllocInl(0x1000);
    rgpcon.cAlloc = 0x400;
    rgpcon.cItem = 0x400;
    pgrp = pgrpIn;
    rgpcon.setSize(0);
}

// @ 0x00494ff0
int IncrISet::add(unsigned int i)
{
    if (!ensureRoomFor(i))
        return 0;
    rg[i >> 5] |= 1u << (i & 0x1f);
    return 1;
}

// @ 0x00495020
int IncrISet::ensureRoomFor(unsigned int i)
{
    unsigned int cdwNeed = (i >> 5) + 1;
    while (cdwNeed > cItem) {
        if (!setSize(cItem + 1))
            return 0;
        rg[cItem - 1] = 0;
    }
    return 1;
}

// @ 0x00495070
int IncrISet::contains(unsigned int i) const
{
    return i < cItem * 32 && (rg[i >> 5] & (1u << (i & 0x1f))) != 0;
}

// @ 0x004950a0
// an ignored external comes back to life: cleared and put at the tail of the undefined list again
void IncrReviveIgnoredExternal(IMAGE* pimage, EXTERNAL* pext)
{
    EXT_flags(pext) = 1;
    memset((char*)pext + 4, 0, 12);
    EXT_pmodDef(pext) = NULL;
    *(unsigned int*)((char*)pext + 0x2c) = 0;
    *(unsigned int*)((char*)pext + 0x20) = 0;
    *(unsigned int*)((char*)pext + 0x24) = 0;
    ST* pst = IMG_pst(pimage);
    if ((EXT_flags(pext) & 1) != 0) {
        bool fNoIncr = !fINCR;
        EXT_flags(pext) = 0;
        memset((char*)pext + 4, 0, 12);
        EXTERNAL** ppextTail = ST_ppextTail(pst);
        EXT_ppextPrev(pext) = ppextTail;
        EXT_pextNext(pext) = NULL;
        *ppextTail = pext;
        ST_ppextTail(pst) = &EXT_pextNext(pext);
        if (fNoIncr)
            *(unsigned int*)((char*)pext + 0x28) = 0;
    }
}

// @ 0x00495100
template<class T> IncrHeapArray<T>::~IncrHeapArray()
{
    if (!fINCR)
        HeapFree(Heap::hheap, 0, rg);
}
// @ 0x00495100
template IncrHeapArray<EXTERNAL*>::~IncrHeapArray();
// @ 0x00495100
template IncrHeapArray<TOCMgr::TOCEntry*>::~IncrHeapArray();
// @ 0x00495100
template IncrHeapArray<TOCMgr::StatID>::~IncrHeapArray();
// @ 0x00495100
IncrISet::~IncrISet()
{
    if (!fINCR)
        HeapFree(Heap::hheap, 0, rg);
}
