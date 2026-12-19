// objfile.obj (link.exe 0x480e10-0x485798): reading an object file (or import-library member) for the linker:
// CObjFileBase / CObjFileT<IMAGE_FILE|IMAGE_FILE_EX> / CImportObject, the COM-style IObjFile2 + ICOFFObj views of
// them, and the PObjFileForFile front end. Status: objfile.md.
#include "link.h"

#pragma warning(disable: 4311 4312 4244 4355)

/* local declarations: to merge into the shared headers */
// ---------------------------------------------------------------------------------------------------------
// LTCG_ROOTS as src/c1/c1.h: lets the generated forwarders call private/protected members
// ---------------------------------------------------------------------------------------------------------
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

// ---------------------------------------------------------------------------------------------------------
// Forward declarations of types owned by other modules. Class vs struct matters: it is in the mangled names.
// ---------------------------------------------------------------------------------------------------------
class IMAGE_FILE;                 // traits of a COFF object (20-byte header, 18-byte symbols)
class IMAGE_FILE_EX;              // traits of a /bigobj object (56-byte header, 20-byte symbols)
struct MOD;
struct CON;
struct LIB;
struct IMPORT_OBJECT_HEADER;
struct _IMAGE_ARCHIVE_MEMBER_HEADER;
struct ImportData;
struct StringTableUnique { unsigned long pv; unsigned long c; unsigned long cMax; unsigned long x; unsigned long y; };   // shared.obj (20 bytes)
class CImplib;
class CCoffContrib;
struct ILinkDataRO;
struct IObjectContrib;
struct IEnumContrib;
struct IEnumPublics;
struct IEnumExternalFilenames;
struct ICOFFSymTabRO;
struct ICOFFSymTabRW;
struct ICOFFSymRW;
struct ICOFFSymRO;
struct IObjFile2;
struct IObjHandler2;
struct IILObject;
typedef unsigned short* BSTR;       // OLECHAR* (oleaut32 SysAllocString)
enum CLRIMAGE_TYPE { CLRIMAGE_NONE = 0, CLRIMAGE_UNK1 = 1, CLRIMAGE_PURE = 2, CLRIMAGE_MIXED = 3 };
enum TOOL_TYPE { };

// the 56-byte header of a /bigobj object (ANON_OBJECT_HEADER_BIGOBJ; not in the VS2005 SDK)
struct _IMAGE_FILE_HEADER_EX {
    WORD Sig1;                  // 0x00
    WORD Sig2;                  // 0x02
    WORD Version;               // 0x04
    WORD Machine;               // 0x06
    DWORD TimeDateStamp;        // 0x08
    BYTE ClassID[16];           // 0x0c
    DWORD SizeOfData;           // 0x1c
    DWORD Flags;                // 0x20
    DWORD MetaDataSize;         // 0x24
    DWORD MetaDataOffset;       // 0x28
    DWORD NumberOfSections;     // 0x2c
    DWORD PointerToSymbolTable; // 0x30
    DWORD NumberOfSymbols;      // 0x34
};
#pragma pack(push, 2)
struct _IMAGE_SYMBOL_EX {       // 20-byte symbol of a /bigobj object
    BYTE Name[8];               // 0x00
    DWORD Value;                // 0x08
    DWORD SectionNumber;        // 0x0c
    WORD Type;                  // 0x10
    BYTE StorageClass;          // 0x12
    BYTE NumberOfAuxSymbols;    // 0x13
};
#pragma pack(pop)

// The traits the CObjFileT template is instantiated over (their names are in the mangled names: `class`).
class IMAGE_FILE {
public:
    typedef _IMAGE_FILE_HEADER HDR;
    typedef _IMAGE_SYMBOL SYM;
    enum { cbHdr = sizeof(_IMAGE_FILE_HEADER) };
    static unsigned long CSections(const HDR& h) { return h.NumberOfSections; }
    static void SetCSections(HDR& h, unsigned long c) { h.NumberOfSections = (WORD)c; }
    static unsigned short Machine(const HDR& h) { return h.Machine; }
    static unsigned long TimeStamp(const HDR& h) { return h.TimeDateStamp; }
    static unsigned long CSymbols(const HDR& h) { return h.NumberOfSymbols; }
    static unsigned long IbSymbols(const HDR& h) { return h.PointerToSymbolTable; }
    static unsigned long IbSections(const HDR& h) { return h.SizeOfOptionalHeader + 0x14; }
    static unsigned long Characteristics(const HDR& h) { return h.Characteristics; }
    static const bool fBigObj = false;
    static void Clear(HDR& h) { memset(&h, 0, 0x14); }
    static int Isec(const SYM& s) { return s.SectionNumber < 0xff00 ? (int)(unsigned short)s.SectionNumber : (int)s.SectionNumber; }
    static bool FFunc(const SYM& s) { return (s.Type & 0x30) == 0x20; }
};
class IMAGE_FILE_EX {
public:
    typedef _IMAGE_FILE_HEADER_EX HDR;
    typedef _IMAGE_SYMBOL_EX SYM;
    enum { cbHdr = sizeof(_IMAGE_FILE_HEADER_EX) };
    static unsigned long CSections(const HDR& h) { return h.NumberOfSections; }
    static void SetCSections(HDR& h, unsigned long c) { h.NumberOfSections = c; }
    static unsigned short Machine(const HDR& h) { return h.Machine; }
    static unsigned long TimeStamp(const HDR& h) { return h.TimeDateStamp; }
    static unsigned long CSymbols(const HDR& h) { return h.NumberOfSymbols; }
    static unsigned long IbSymbols(const HDR& h) { return h.PointerToSymbolTable; }
    static unsigned long IbSections(const HDR&) { return 0x38; }
    static unsigned long Characteristics(const HDR&) { return 0; }
    static const bool fBigObj = true;
    static void Clear(HDR& h) { memset(&h, 0, 0x14); }
    static int Isec(const SYM& s) { return (int)s.SectionNumber; }
    static bool FFunc(const SYM& s) { return (s.Type & 0x30) == 0x20; }
};

// ---- COM-style plumbing -------------------------------------------------------------------------------------
struct IUnk {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
};

template <class T> class COMRefPtr {            // smart pointer: releases in the destructor
public:
    T* p;
    COMRefPtr() : p(NULL) { }
    ~COMRefPtr() { if (p) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};

struct ILinkDataRO : IUnk {                     // read-only byte blob
    virtual long __stdcall GetData(const unsigned char** ppb, unsigned long* pcb) = 0;
};
struct ICOFFSymRO : IUnk { };
struct ICOFFSymRW : IUnk {
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall vf4(void) = 0;
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall vf6(void) = 0;
    virtual long __stdcall vf7(void) = 0;
    virtual long __stdcall GetName(ILinkDataRO** ppld) = 0;           // 0x20
};
struct IObjectContrib : IUnk {
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall vf4(void) = 0;
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall CRelocs(unsigned long* pc) = 0;            // 0x18
    virtual long __stdcall vf7(void) = 0;
    virtual long __stdcall vf8(void) = 0;
    virtual long __stdcall vf9(void) = 0;
    virtual long __stdcall vf10(void) = 0;
    virtual long __stdcall vf11(void) = 0;
    virtual long __stdcall GetRelocs(ILinkDataRO** ppld) = 0;         // 0x30
    virtual long __stdcall GetMod(MOD** ppmod) = 0;                   // 0x34 (PmodOrig)
};
struct IEnumContrib : IUnk {
    virtual long __stdcall Next(unsigned long c, IObjectContrib** pp, unsigned long* pcFetched) = 0;
};
struct IEnumPublics : IUnk { };
struct IEnumExternalFilenames : IUnk { };
struct ICOFFSymTabRO : IUnk { };
struct ICOFFSymTabRW : IUnk { };

struct IObjFile2 : IUnk {                       // the object file seen as a whole (slots 3..9)
    virtual long __stdcall Characteristics(unsigned long* pdw) = 0;
    virtual long __stdcall CloseCache(int f) = 0;
    virtual long __stdcall EnumPublics(IEnumPublics** pp, unsigned __int64 tok) = 0;
    virtual long __stdcall FNative(int* pf) = 0;
    virtual long __stdcall Machine(unsigned short* pw) = 0;
    virtual long __stdcall PbDirectives(ILinkDataRO** ppld) = 0;
    virtual long __stdcall EnumExternalFilenames(IEnumExternalFilenames** pp) = 0;
};
struct ICOFFObj : IUnk {                        // the COFF view (slots 3..17)
    virtual long __stdcall BeginOptCaching(void) = 0;
    virtual long __stdcall CContrib(unsigned long* pc) = 0;
    virtual long __stdcall Close(int f) = 0;
    virtual long __stdcall COFFTimeStamp(unsigned long* pdw) = 0;
    virtual long __stdcall CSymbols(unsigned long* pc) = 0;
    virtual long __stdcall EndOptCaching(void) = 0;
    virtual long __stdcall EnumContrib(IEnumContrib** pp) = 0;
    virtual long __stdcall GetContribForISec(unsigned long isec, IObjectContrib** pp) = 0;
    virtual long __stdcall FImportObj(int* pf) = 0;
    virtual long __stdcall GetStringTable(ILinkDataRO** ppld) = 0;
    virtual long __stdcall GetSymbolTableRO(ICOFFSymTabRO** pp) = 0;
    virtual long __stdcall GetSymbolTableRW(ICOFFSymTabRW** pp) = 0;
    virtual long __stdcall ObjtkFromSzSymbol(ILinkDataRO* pld, unsigned __int64* ptok) = 0;
    virtual long __stdcall Tocid(unsigned char*) { return E_NOTIMPL; }
    virtual long __stdcall SzRefForIsym(unsigned __int64 isym, ILinkDataRO** ppld) = 0;
};

// ---- small classes the module allocates and fills inline ---------------------------------------------------
class CLinkDataRO : public ILinkDataRO {        // 0x14 bytes
public:
    unsigned long cRef;         // 0x04
    bool fStatic;               // 0x08 a shared instance
    bool fBorrowed;             // 0x09 the bytes belong to someone else
    unsigned char* pb;          // 0x0c
    unsigned long cb;           // 0x10
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    CLinkDataRO() : cRef(0), fStatic(false), fBorrowed(false), pb(NULL), cb(0) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall GetData(const unsigned char** ppb, unsigned long* pcb);
    // 0x421f00 CLinkDataRO::Init(pb, cb, fBorrow)
    __forceinline void Init(unsigned char* pbIn, unsigned long cbIn, bool fBorrow)
    {
        if (fBorrow) {
            fBorrowed = true;
            cb = cbIn;
            pb = pbIn;
            return;
        }
        fBorrowed = false;
        if (pb == NULL) {
            cb = cbIn;
            pb = (unsigned char*)PvAllocInl(cbIn);
            memcpy(pb, pbIn, cb);
        }
    }
};

class CCoffContrib : public IObjectContrib {    // 0x18 bytes: one section of an object file
public:
    unsigned long cRef;         // 0x04
    bool fStatic;               // 0x08 the shared instance (never freed)
    unsigned long isec;         // 0x0c
    const _IMAGE_SECTION_HEADER* psh;   // 0x10
    IObjFile2* pobj;            // 0x14
    static void* __stdcall operator new(unsigned int cb);        // another module (fINCR: ILK heap)
protected:
    template <class T> friend class CObjFileT;
    static bool _fRelocsInUse;
    static CLinkDataRO* _pldSecName;
    static CLinkDataRO* _pldDataRO;
    static CLinkDataRO* _pldDataROAlt;
public:
    CCoffContrib() : cRef(0), fStatic(false), isec(0), psh(NULL), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall vf3(void);
    virtual long __stdcall vf4(void);
    virtual long __stdcall vf5(void);
    virtual long __stdcall CRelocs(unsigned long* pc);
    virtual long __stdcall vf7(void);
    virtual long __stdcall vf8(void);
    virtual long __stdcall vf9(void);
    virtual long __stdcall vf10(void);
    virtual long __stdcall vf11(void);
    virtual long __stdcall GetRelocs(ILinkDataRO** ppld);
    virtual long __stdcall GetMod(MOD** ppmod);
};
class CImportContrib : public CCoffContrib {    // a contribution of an import-library member
public:
    virtual long __stdcall vf3(void);
};

class CCoffEnumSections : public IEnumContrib { // 0x1c bytes
public:
    unsigned long cRef;                 // 0x04
    const _IMAGE_SECTION_HEADER* psh;   // 0x08
    IObjFile2* pobj;                    // 0x0c
    unsigned long csec;                 // 0x10
    unsigned long isec;                 // 0x14
    CCoffContrib* pcontrib;             // 0x18
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall Next(unsigned long c, IObjectContrib** pp, unsigned long* pcFetched);
};
class CImportEnumSections : public CCoffEnumSections {  // 0x20 bytes
public:
    unsigned long f1c;                  // 0x1c
    LTCG_ROOTS;
protected:
    friend class CImportObject;
    virtual bool FInit(void);
};

class CObjFileBase;
template <class T> class CObjFileT;
template <class T> class CEnumPubsT : public IEnumPublics {   // 0x2c bytes
public:
    unsigned long cRef;                 // 0x04
    unsigned long f08;                  // 0x08
    unsigned char* pbSyms;              // 0x0c
    unsigned char* pbStrTab;            // 0x10
    unsigned long f14;                  // 0x14
    IObjFile2* pobj;                    // 0x18
    unsigned long f1c;                  // 0x1c
    unsigned long f20;                  // 0x20
    unsigned long cSymbols;             // 0x24
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    CEnumPubsT(unsigned char* pbSymsIn, unsigned char* pbStrTabIn, IObjFile2* pobjIn, unsigned long cSym)
        : cRef(0), f08(0), pbSyms(pbSymsIn), pbStrTab(pbStrTabIn), f14(0), pobj(pobjIn), f1c(0), f20(0), cSymbols(cSym) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual ~CEnumPubsT();
private:
    friend class CObjFileT<T>;
    bool FInit(void);
};

template <class T> class CCoffSymTabROT : public ICOFFSymTabRO {  // 0x1c bytes
public:
    unsigned long cRef;                 // 0x04
    bool fStatic;                       // 0x08
    unsigned long f0c;                  // 0x0c
    unsigned long cSymbols;             // 0x10
    unsigned long cisym;                // 0x14 (rgisym count)
    IObjFile2* pobj;                    // 0x18
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    CCoffSymTabROT() : cRef(0), fStatic(false), f0c(0), cSymbols(0), cisym(0), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    static void __stdcall Init(void);
};
template <class T> class CCoffSymTabRWT : public ICOFFSymTabRW {  // 0x18 bytes
public:
    unsigned long cRef;                 // 0x04
    unsigned long f08;                  // 0x08
    unsigned long cisym;                // 0x0c
    unsigned long cSymbols;             // 0x10
    IObjFile2* pobj;                    // 0x14
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    CCoffSymTabRWT() : cRef(0), f08(0), cisym(0), cSymbols(0), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    static void __stdcall Init(void);
};
template <class T> class CCoffSymROT { public: static void __stdcall Init(void); };
template <class T> class CCoffSymRWT { public: static void __stdcall Init(void); };
template <class T> class CEnumAuxSymsT { public: static void __stdcall Init(void); };

// ---- the other modules' classes whose fields this module reads ----------------------------------------------
struct LinkerInputFileHeaderInfo {      // ReadFileHeader's output (the payload depends on `type`)
    int type;                           // 0x00: 1 native obj, 2 /bigobj, 3 import obj, 4 managed image, 5 IL obj
    union {
        _IMAGE_FILE_HEADER hdr;         // 0x04 (type 1)
        unsigned long rgdw[14];
    };
};
struct LinkerInputFileInfo {            // 0x40 bytes
    unsigned long cb;                   // 0x00 size of the content
    LinkerInputFileHeaderInfo hi;       // 0x04: type, then the header or CLR data by type (FILImage/FUseLinkerHandler)
    CLRIMAGE_TYPE GetCLRImageType(void) const;     // mod.obj 0x480df0
};
#define LIFI_DW(p, off)   (*(unsigned long*)((char*)(p) + (off)))
#define LIFI_B(p, off)    (*(unsigned char*)((char*)(p) + (off)))

struct MOD {                            // mod.obj (only what this module touches)
    unsigned char rgb0[0xc];
    LinkerInputFileInfo lifi;           // 0x0c
    unsigned char rgb48[0xac - 0x48];
    unsigned short flags;               // 0xac: bit 11 = no common name
    wchar_t* SzComName(wchar_t* sz, unsigned int cch) const;   // 0x480cd0
    void __cdecl Fatal(unsigned int msg, ...) const;           // 0x47f230
};
struct CON {                            // conx.obj
    void __cdecl Fatal(unsigned int msg, ...) const;           // 0x4292b0
};

class Buffer;
class BufferAllocator {
public:
    virtual void* Alloc(size_t cb) = 0;
    virtual void* Realloc(void* pv, size_t cb) = 0;
    virtual void Free(void* pv) = 0;
};
class BufferDefaultAllocator : public BufferAllocator {
public:
    virtual void* Alloc(size_t cb);
    virtual void* Realloc(void* pv, size_t cb);
    virtual void Free(void* pv);
};
class Buffer {                          // cimplib.obj growable buffer
public:
    unsigned char* pb;                  // 0x00
    long cb;                            // 0x04
    long cbAlloc;                       // 0x08
    unsigned long ulAlign;              // 0x0c
    bool f10, f11;
    long l14, l18;
    BufferAllocator* palloc;            // 0x1c
    Buffer() : pb(NULL), cb(0), cbAlloc(0x1000), f10(false), f11(false), l14(0), l18(0), palloc(NULL) { }
    ~Buffer() { if (pb) palloc->Free(pb); }
protected:
    friend class CImportObject;
    int grow(long cbNeed);              // 0x421520
public:
    LTCG_ROOTS;
};

class CImplib {                         // cimplib.obj: the import library being generated
public:
    unsigned char rgb0[0x60];
    int fd;                             // 0x60
    void GenerateThunk(const IMPORT_OBJECT_HEADER& ioh, const char* szSym, bool f, _IMAGE_ARCHIVE_MEMBER_HEADER* pamh,
                       _IMAGE_FILE_HEADER* pfh, _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid);
    void GenerateThunk(int fd, const IMPORT_OBJECT_HEADER& ioh, bool f, _IMAGE_ARCHIVE_MEMBER_HEADER* pamh,
                       _IMAGE_FILE_HEADER* pfh, _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid);
    void EmitDelayLoadCode(bool f1, bool f2, const IMPORT_OBJECT_HEADER& ioh, int n, _IMAGE_FILE_HEADER* pfh,
                           unsigned short w, const char* sz, _IMAGE_SECTION_HEADER* psh, unsigned char* pb,
                           ImportData* pid, bool* pf);
};

struct IILFileEnum : IUnk {             // enumerates the files an IL object refers to (old form)
    virtual long __stdcall Next(unsigned long c, BSTR* pbstr, unsigned long* pcFetched) = 0;    // 0x0c
    virtual long __stdcall Skip(unsigned long c) = 0;
    virtual long __stdcall Reset(void) = 0;                                                       // 0x14
};
struct IILFileEnum2 : IUnk {            // the same with a kind per file (QueryInterface IID_IILFileEnum2)
    virtual long __stdcall Next(unsigned long c, int* pkind, BSTR* pbstr, unsigned long* pcFetched) = 0;   // 0x0c
    virtual long __stdcall Skip(unsigned long c) = 0;
    virtual long __stdcall Reset(void) = 0;                                                       // 0x14
};
struct IILObject : IUnk {               // an object the IL handler opened
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall vf4(void) = 0;
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall vf6(void) = 0;
    virtual long __stdcall vf7(void) = 0;
    virtual long __stdcall vf8(void) = 0;
    virtual long __stdcall GetFileEnum(IUnk** ppenum) = 0;                                        // 0x24
};
struct IObjHandler2 : IUnk {            // the IL (managed/LTCG) object handler
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall vf4(void) = 0;
    virtual long __stdcall OpenObject(BSTR bstr, unsigned short machine, unsigned long ib, unsigned long cb,
                                      unsigned __int64 tok, int flags, IILObject** ppobj) = 0;    // 0x14
};

class IMAGE {                           // image.obj (only the two fields this module reads)
public:
    unsigned char rgb0[0x40];
    unsigned short machine;             // 0x40
    unsigned char rgb42[0x155 - 0x42];
    bool fEdata;                        // 0x155: look for the .edata object (g_szFileEdata)
    unsigned char rgb156[0x200 - 0x156];
    unsigned long flags200;             // 0x200: 0x200000 = /LTCG:PGINSTRUMENT
};

// ---- the object file classes --------------------------------------------------------------------------------
// Layout of CObjFileBase (0x50 bytes) is from the constructors and accessors; the header `hdr` of CObjFileT follows
// at 0x50. The vtables are in the image: IObjFile2 slots 0-9 (IUnknown + 7), CObjFileBase's own 10-15
// (IncrInit, FInit, FInitDummy, VerifyOpen, LoadStringTable, dtor), CObjFileT's 16-19 (FComdatIsec, FInit,
// ReadSectionHeaders, ReadSymbolTable); the ICOFFObj vtable holds the COFF view (QI/AddRef/Release adjustor thunks).
class CObjFileBase : public IObjFile2, public ICOFFObj {
public:
    unsigned long cRef;                 // 0x08
    int fd;                             // 0x0c file handle of the object (bufio.obj)
    const wchar_t* szFile;              // 0x10
    unsigned long cbFile;               // 0x14
    union {                             // 0x18 the MOD (sign-extended to 64 bits by the callers)
        unsigned __int64 tokMod;
        struct { MOD* pmod; unsigned long ulHiMod; };
    };
    unsigned long ibMember;             // 0x20 offset of the member in an archive
    unsigned char* pbStrTab;            // 0x24 string table
    bool fOpen;                         // 0x28 fd is open
    bool fDummy;                        // 0x29 a dummy object (no file)
    bool fBig;                          // 0x2a /bigobj (IMAGE_FILE_EX)
    unsigned long f2c;                  // 0x2c
    unsigned char* pbSyms;              // 0x30 symbol table
    unsigned char* rgfComdat;           // 0x34 one byte per section: IMAGE_SCN_LNK_COMDAT
    unsigned long* rgisym;              // 0x38 index of each symbol (aux records skipped)
    unsigned long cisym;                // 0x3c
    int kindStr;                        // 0x40 how pbStrTab was got: 1 mapped, 2 ILK blk, 3 heap
    int kindSyms;                       // 0x44 same for pbSyms
    CCoffContrib* pcontribShared;       // 0x48
    bool fOptCaching;                   // 0x4c

    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);       // 0x481000
    virtual void IncrInit(unsigned long);                // slot 10
    LTCG_ROOTS;
protected:
    virtual bool FInit(int fd, void* pv, const wchar_t* szFile, const wchar_t* szLib, IMAGE* pimage, unsigned long ib,
                       LIB* plib, const wchar_t* szX, const char* szSym, bool f1, bool f2, unsigned long* pdw) = 0;
    virtual bool FInitDummy(void) = 0;
    virtual void VerifyOpen(void);                       // 0x4810d0
    virtual void LoadStringTable(void) = 0;
public:
    virtual ~CObjFileBase() { }
public:
    static IObjFile2* __stdcall PObjFileFromFile(const wchar_t* szFile, const wchar_t* szLib, IMAGE* pimage,
                                                 unsigned __int64 tok, unsigned long ib, LIB* plib, const wchar_t* szX,
                                                 const char* szSym, bool f, unsigned long* pdw);
protected:
    wchar_t* SzComNameObj(void);                         // 0x480fc0
    bool FFetchContent(unsigned char* pb, unsigned long ib, unsigned long cb);   // 0x481200
};

template <class T> class CObjFileT : public CObjFileBase {
public:
    typename T::HDR hdr;                // 0x50 (IMAGE_FILE: 0x14 bytes; IMAGE_FILE_EX: 0x38)

    static void* __stdcall operator new(unsigned int cb);                    // 0x482bf0 / 0x482c80
    CObjFileT(unsigned __int64 tok);                                         // 0x4856e0 / 0x482c40
    virtual ~CObjFileT();                                                    // 0x483630 / 0x484be0
    static void __stdcall Init(void);                                        // 0x4836d0 / 0x484c80

    // IObjFile2
    virtual long __stdcall Characteristics(unsigned long* pdw);
    virtual long __stdcall CloseCache(int f);
    virtual long __stdcall EnumPublics(IEnumPublics** pp, unsigned __int64 tok);
    virtual long __stdcall FNative(int* pf);
    virtual long __stdcall Machine(unsigned short* pw);
    virtual long __stdcall PbDirectives(ILinkDataRO** ppld);
    virtual long __stdcall EnumExternalFilenames(IEnumExternalFilenames** pp);
    // ICOFFObj
    virtual long __stdcall BeginOptCaching(void);
    virtual long __stdcall CContrib(unsigned long* pc);
    virtual long __stdcall Close(int f);
    virtual long __stdcall COFFTimeStamp(unsigned long* pdw);
    virtual long __stdcall CSymbols(unsigned long* pc);
    virtual long __stdcall EndOptCaching(void);
    virtual long __stdcall EnumContrib(IEnumContrib** pp);
    virtual long __stdcall GetContribForISec(unsigned long isec, IObjectContrib** pp);
    virtual long __stdcall FImportObj(int* pf);
    virtual long __stdcall GetStringTable(ILinkDataRO** ppld);
    virtual long __stdcall GetSymbolTableRO(ICOFFSymTabRO** pp);
    virtual long __stdcall GetSymbolTableRW(ICOFFSymTabRW** pp);
    virtual long __stdcall ObjtkFromSzSymbol(ILinkDataRO* pld, unsigned __int64* ptok);
    virtual long __stdcall SzRefForIsym(unsigned __int64 isym, ILinkDataRO** ppld);
    LTCG_ROOTS;
protected:
    // CObjFileBase's pure virtuals
    virtual bool FInit(int fd, void* pv, const wchar_t* szFile, const wchar_t* szLib, IMAGE* pimage, unsigned long ib,
                       LIB* plib, const wchar_t* szX, const char* szSym, bool f1, bool f2, unsigned long* pdw);
    virtual bool FInitDummy(void);
    virtual void LoadStringTable(void);
    // CObjFileT's own virtuals (slots 16-19)
    virtual bool FComdatIsec(int isec);
    virtual bool FInit(IMAGE* pimage, void* pv, LIB* plib, const wchar_t* szX, const char* szSym, bool f1, bool f2,
                       unsigned long* pdw);
    virtual void ReadSectionHeaders(_IMAGE_SECTION_HEADER** ppsh);
    virtual typename T::SYM* ReadSymbolTable(bool fForce);
    static CCoffSymTabROT<T>* _pSymTab;
    static CCoffSymTabROT<T>* _pSymTabAlt;
    // non-virtual helpers
    bool FIsecOffForRelocIsym(unsigned __int64 isym, int* pisec, unsigned long* pib);
    bool FLoadSectionHeaderInfo(_IMAGE_SECTION_HEADER* psh);
    void ReadStringTable(int fd, const wchar_t* sz, unsigned long ib);
    void SzFuncFromSecOff(int isec, unsigned long ib, ILinkDataRO** ppld);
    // the two loops of GetSymbolTableRO/RW that index the symbols (inlined in the original)
    __forceinline void BuildRgisym(void);
};

class CImportObject : public CObjFileT<IMAGE_FILE> {   // an import-library member (short import object)
public:
    _IMAGE_SECTION_HEADER rgsh[33];     // 0x068 (sections synthesized for the import)
    unsigned char rgbSh[0x24];          // 0x590
    unsigned char rgbImp[0x14];         // 0x5b4
    unsigned long ibContent;            // 0x5c8
    unsigned short wImpType;            // 0x5cc
    unsigned short wNameType;           // 0x5ce
    unsigned short wHint;               // 0x5d0
    unsigned char bImpKind;             // 0x5d2
    unsigned char rgb5d3[0x5fc - 0x5d3];
    CImplib* pimplib;                   // 0x5fc
    LIB* plib;                          // 0x600
    bool fDelay;                        // 0x604
    bool f605;                          // 0x605
    bool fRefresh;                      // 0x606 the import needs RefreshModuleContent
    bool f607;                          // 0x607

    static void* __stdcall operator new(unsigned int cb);                    // 0x4857a0
    CImportObject(unsigned __int64 tok, bool f);                             // 0x485720
    virtual unsigned long __stdcall Release(void);                           // 0x481050
    virtual long __stdcall PbDirectives(ILinkDataRO** ppld);                 // 0x481690
    virtual long __stdcall GetContribForISec(unsigned long isec, IObjectContrib** pp);   // 0x4816f0
    virtual long __stdcall EnumContrib(IEnumContrib** pp);                   // 0x481780
    virtual long __stdcall GetStringTable(ILinkDataRO** ppld);               // 0x481850
    virtual long __stdcall FImportObj(int* pf);                              // 0x484440
    virtual void IncrInit(unsigned long);
    LTCG_ROOTS;
protected:
    virtual void VerifyOpen(void);                                           // 0x481110
    virtual void LoadStringTable(void);                                      // 0x481170
    virtual bool FComdatIsec(int isec);                                      // 0x481aa0
    virtual bool FInit(IMAGE* pimage, void* pv, LIB* plib, const wchar_t* szX, const char* szSym, bool f1, bool f2,
                       unsigned long* pdw);                                  // 0x481570
    virtual void ReadSectionHeaders(_IMAGE_SECTION_HEADER** ppsh);           // 0x481840
    virtual _IMAGE_SYMBOL* ReadSymbolTable(bool fForce);                     // 0x481930
    void RefreshModuleContent(bool fDelayLoad);                              // 0x481ac0
};

// ---- other modules' functions, with the signatures their definitions have ----------------------------------------
extern "C" __declspec(dllimport) void SzCanonFilename(wchar_t* sz);          // mspdb80
extern "C" __declspec(dllimport) BSTR __stdcall SysAllocString(const wchar_t* sz);   // oleaut32 ordinal 2
extern "C" __declspec(dllimport) void __stdcall SysFreeString(BSTR bstr);            // oleaut32 ordinal 6
int __stdcall FileOpen(const wchar_t* sz, int flags, int mode, unsigned long dwFlags);          // bufio.obj
int __stdcall FileClose(int fd, bool fErr);                                                      // bufio.obj
long __stdcall FileLength(int fd);                                                               // bufio.obj
unsigned long __stdcall MappedRead(FI* pfi, void* pv, unsigned long cb);                        // bufio.obj
unsigned long __stdcall BufferedRead(FI* pfi, void* pv, unsigned long cb);                      // bufio.obj
unsigned char* __stdcall PbMappedRegion(int fd, unsigned long ib, unsigned long cb);             // bufio.obj
void* __stdcall PvRealloc(void* pv, unsigned int cb);                                            // bufio.obj
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                                      // cimplib.obj
long __stdcall FileTell(int fd);                                                                 // cimplib.obj
unsigned long __stdcall SearchLongName(StringTableUnique* pst, const char* sz);                 // shared.obj
unsigned long __stdcall LookupLongName(StringTableUnique* pst, const char* sz);                 // shared.obj
void __stdcall ReadFileHeader(int fd, const wchar_t* sz, LinkerInputFileHeaderInfo* pinfo, _IMAGE_FILE_HEADER* pfh);   // shared.obj
char* __stdcall ReadStringTable(int fd, const wchar_t* sz, long ib, unsigned long* pcb);        // shared.obj
bool __stdcall FLoadingImport(int fd, _IMAGE_FILE_HEADER* pfh, bool f, const wchar_t* sz, const char* szSym);   // delay.obj
bool __stdcall FWithinSection(const _IMAGE_SECTION_HEADER& sh, unsigned long rva);               // dump.obj
void __stdcall ReallocRgci(unsigned long c);                                                     // contrib.obj
void __stdcall CreateMember(IMAGE* pimage, LIB* plib, _IMAGE_FILE_HEADER& hdr, IMPORT_OBJECT_HEADER& ioh, int fd,
                            bool f1, bool f2, const char* szSym, const wchar_t* szDll, _IMAGE_SECTION_HEADER* psh,
                            unsigned char* pb, ImportData* pid, CImplib** ppimplib, bool* pf, bool f3,
                            _IMAGE_ARCHIVE_MEMBER_HEADER* pamh);                               // deflib.obj
bool __stdcall FExistsImplib(const wchar_t* szDll, LIB* plib, CImplib** ppimplib);               // deflib.obj
wchar_t* __stdcall SzOutputSymbolName(const char* sz, bool f);                                   // cpp.obj
void __stdcall CheckModMSILType(IMAGE* pimage, MOD* pmod, CLRIMAGE_TYPE type);                   // cor.obj
void __stdcall InitializeILHandler(IMAGE* pimage, const wchar_t* sz, const LinkerInputFileInfo& info);   // ltcg.obj
void __stdcall CopyFileToReproDir(const wchar_t* szFile, const wchar_t* szSub, const wchar_t* szX, const wchar_t* szY, bool f);   // link.obj

// ---- globals (VA, the PDB's name where it has one) -----------------------------------------------------------------
extern bool g_fLTCG;                                    // 0x4a5e8b
extern bool g_fPGU;                                     // 0x4a5f13
extern bool g_fPGO;                                     // 0x4a614c
extern bool g_fSawILImage;                              // 0x4a6209
extern bool g_fSawCIL;                                  // 0x4a620a
extern bool g_fSawCORMeta;                              // 0x4a620b
extern unsigned short* g_szPGD;                         // 0x4a6148
extern unsigned short const* g_szFileEdata;             // 0x4a61c8
extern unsigned short* szReproDir;                      // 0x4a5a1c
extern IObjHandler2* g_pILHandler;                      // 0x4a5efc
extern enum TOOL_TYPE Tool;                             // 0x4a5e94
extern unsigned long MemberSize;                        // 0x4a6230
extern unsigned long MemberSeekBase;                    // 0x4a6234
extern bool fIncrDbFile;                                // 0x4a6208
extern unsigned long cGlobalRgciCon;                    // 0x4b2b30
extern _IMAGE_SECTION_HEADER* GlobalImgSecHdr;          // 0x4b2b28
extern char ShortName[9];                               // 0x4a5f08 (8-byte symbol name + NUL; the PDB says char*)
extern bool fNeedObjInit;                               // 0x4a5478 (unnamed): CObjFileT<>::Init not yet run
extern bool fStrTabInBlk;                               // 0x4b28bd (unnamed): a string table lives in blkStrTab
extern bool fLastNameStatic;                            // 0x4b2b21 (unnamed)
extern BLK blkStrTab;                                   // 0x4b2e58 (unnamed): scratch block the ILK string table is read into
extern StringTableUnique stuLongNames;                  // 0x4b2e44 (unnamed): long names seen so far
extern unsigned long cbSzBuf;                           // 0x4b3040 (unnamed): SzSymbol's buffer size
extern char* szBuf;                                     // 0x4b3044 (unnamed)
extern IILObject* pILObj;                                    // 0x4b3048 (unnamed): last object the IL handler opened
extern const unsigned long rgdwClrGuid[4];              // 0x4a5468 (unnamed): 16 constant bytes copied into an IL image's info
extern wchar_t szComNameBuf[];
extern const GUID IID_IILFileEnum2;                     // {47bfade0-1ca7-4b72-83db-018c5a316b54} at 0x410858                    // 0x4b39c0 (unnamed): MOD::SzComName's buffer
template <class T> CCoffSymTabROT<T>* CObjFileT<T>::_pSymTab;
template <class T> CCoffSymTabROT<T>* CObjFileT<T>::_pSymTabAlt;
bool CCoffContrib::_fRelocsInUse;
CLinkDataRO* CCoffContrib::_pldSecName;
CLinkDataRO* CCoffContrib::_pldDataRO;
CLinkDataRO* CCoffContrib::_pldDataROAlt;

// the inlined seek / read of bufio.obj (FileSeek with SEEK_SET and its error word; FileRead for the open fd)
static __forceinline void SeekSet(int fd, long ib)
{
    unsigned long dwErr = 0;
    FileSeekSetInl(fd, ib, &dwErr);
}
static __forceinline void ReadInl(int fd, void* pv, unsigned long cb)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    if (rgpfi[fd]->flags & 8)
        MappedRead(rgpfi[fd], pv, cb);
    else
        BufferedRead(rgpfi[fd], pv, cb);
}
/* end of local declarations */

// ---------------------------------------------------------------------------------------------------------------
// objfile.obj proper
// ---------------------------------------------------------------------------------------------------------------

// @ 0x00480e10 regs: ecx=szFile
bool FCILExternalFile(const wchar_t* szFile)
{
    if (!g_fLTCG)
        return false;
    wchar_t* sz = SzDup(szFile);
    SzCanonFilename(sz);
    char* szUtf8 = SzUtf8Dup(sz);
    unsigned long ul = SearchLongName(&stuLongNames, szUtf8);
    HeapFree(Heap::hheap, 0, sz);
    HeapFree(Heap::hheap, 0, szUtf8);
    return ul != 0xffffffff;
}

// @ 0x00480e70 the symbol's name, in a buffer that is reused by the next call
const char* __stdcall SzSymbol(CON* pcon, const COMRefPtr<ICOFFSymRW>& rsym)
{
    COMRefPtr<ILinkDataRO> pld;
    const unsigned char* pb;
    unsigned long cb;
    if (FAILED(rsym.p->GetName(&pld.p)) || FAILED(pld->GetData(&pb, &cb)))
        pcon->Fatal(0x4d3);
    if ((long)cbSzBuf < (long)cb) {
        szBuf = (char*)PvRealloc(szBuf, cb);
        cbSzBuf = cb;
    }
    memcpy(szBuf, pb, cb);
    return szBuf;
}

// @ 0x00480f60 regs: eax=psym (ICOFFSymRO, ICOFFSymRW and IObjectContrib versions: 0x480f60 twice, 0x480f90)
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, MOD* pmodDefault)
{
    unsigned __int64 tok;
    if (FAILED(((IObjectContrib*)psym)->GetMod((MOD**)&tok)) || tok == 0)
        return pmodDefault;
    return (MOD*)(unsigned long)tok;
}
// @ 0x00480f60
MOD* __stdcall PmodOrig(ICOFFSymRW* psym, MOD* pmodDefault)
{
    unsigned __int64 tok;
    if (FAILED(((IObjectContrib*)psym)->GetMod((MOD**)&tok)) || tok == 0)
        return pmodDefault;
    return (MOD*)(unsigned long)tok;
}
// @ 0x00480f90 (IObjectContrib's GetMod is slot 0x3c: one further than the symbols')
MOD* __stdcall PmodOrig(IObjectContrib* pcontrib, MOD* pmodDefault)
{
    unsigned __int64 tok;
    if (FAILED(pcontrib->GetMod((MOD**)&tok)) || tok == 0)
        return pmodDefault;
    return (MOD*)(unsigned long)tok;
}

// @ 0x00480fc0 regs: eax=this
wchar_t* CObjFileBase::SzComNameObj(void)
{
    if (pmod == NULL && ulHiMod == 0)
        return (wchar_t*)szFile;
    if (pmod != NULL && !(pmod->flags >> 11 & 1))
        return pmod->SzComName(szComNameBuf, 0x100);
    return NULL;
}

// @ 0x00481000
unsigned long __stdcall CObjFileBase::Release(void)
{
    unsigned long c = --cRef;
    if (cRef == 0) {
        if (fOpen)
            FileClose(fd, true);
        if (fINCR) {
            cRef = 1;
            return c;
        }
        HeapFree(Heap::hheap, 0, this);
    }
    return c;
}

// @ 0x00481050
unsigned long __stdcall CImportObject::Release(void)
{
    unsigned long c = --cRef;
    if (cRef == 0) {
        if (fOpen)
            FileClose(fd, true);
        if (fINCR) {
            cRef = 1;
            pimplib = NULL;
            fRefresh = true;
            return c;
        }
        delete this;
    }
    return c;
}

// @ 0x004810b0 (IMAGE_FILE_EX's is the alias at 0x483200: no characteristics)
template <class T> long __stdcall CObjFileT<T>::Characteristics(unsigned long* pdw)
{
    *pdw = T::Characteristics(hdr);
    return 0;
}

// @ 0x004810d0
void CObjFileBase::VerifyOpen(void)
{
    if (fDummy)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    if (!fOpen) {
        fd = FileOpen(szFile, 0, 0, 0x8000);
        fOpen = true;
    }
}

// @ 0x00481110
void CImportObject::VerifyOpen(void)
{
    if (fDummy)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    if (!fOpen) {
        fd = FileOpen(szFile, 0, 0, 0x8000);
        fOpen = true;
    }
    if (fIncrDbFile && fRefresh)
        RefreshModuleContent(false);
}

// @ 0x00481170
void CImportObject::LoadStringTable(void)
{
    if (pbStrTab == NULL || (fOptCaching && kindStr != 3) || kindStr == 0) {
        VerifyOpen();
        const wchar_t* szName = SzComNameObj();
        ReadStringTable(pimplib->fd, szName, hdr.PointerToSymbolTable + hdr.NumberOfSymbols * sizeof(_IMAGE_SYMBOL) + ibMember);
    }
}

// @ 0x00481200 regs: eax=ib ecx=cb edx=this, pb on the stack
bool CObjFileBase::FFetchContent(unsigned char* pb, unsigned long ib, unsigned long cb)
{
    VerifyOpen();
    if (ib + cb > cbFile)
        Fatal(szFile, 0x453, ib + cb);
    SeekSet(fd, ibMember + ib);
    ReadInl(fd, pb, cb);
    return true;
}

// @ 0x00481300
IObjFile2* __stdcall CObjFileBase::PObjFileFromFile(const wchar_t* szFile, const wchar_t* szLib, IMAGE* pimage,
                                                    unsigned __int64 tok, unsigned long ib, LIB* plib,
                                                    const wchar_t* szX, const char* szSym, bool fFlag,
                                                    unsigned long* pdw)
{
    CObjFileBase* pobj;
    if (szFile != NULL) {
        int fd = FileOpen(szFile, 0, 0, 0x8000);
        SeekSet(fd, (long)ib);
        LinkerInputFileHeaderInfo hi;
        ReadFileHeader(fd, szFile, &hi, NULL);
        bool fImport = hi.type == 3;
        bool fImportMember = false;
        if (!fImport && hi.type == 1 && FLoadingImport(fd, &hi.hdr, fFlag, szX, szSym))
            fImportMember = true;
        bool f2 = fImportMember && fFlag;
        if (fImport || f2)
            pobj = new CImportObject(tok, f2);
        else if (hi.type == 2)
            pobj = new CObjFileT<IMAGE_FILE_EX>(tok);
        else
            pobj = new CObjFileT<IMAGE_FILE>(tok);
        if (!pobj->FInit(fd, &hi.hdr, szFile, szLib, pimage, ib, plib, szX, szSym, fFlag, f2, pdw)) {
            HeapFree(Heap::hheap, 0, pobj);
            return NULL;
        }
    } else {
        pobj = new CObjFileT<IMAGE_FILE>(tok);
        if (!pobj->FInitDummy()) {
            HeapFree(Heap::hheap, 0, pobj);
            return NULL;
        }
    }
    pobj->IObjFile2::AddRef();
    return pobj;
}

// @ 0x00481570
bool CImportObject::FInit(IMAGE* pimage, void* pv, LIB* plibIn, const wchar_t* szDll, const char* szSym,
                          bool f1, bool f2, unsigned long* pdw)
{
    fDelay = *((bool*)plibIn + 0x10);
    plib = plibIn;
    fRefresh = false;
    unsigned long dwType;
    if (f2) {
        dwType = ((unsigned long*)pv)[1];
        if (f1 && (((unsigned long*)pv)[4] >> 16 & 3) != 0)
            Fatal(NULL, 0x4aa, szDll, SzOutputSymbolName(szSym, true), szDll);
        ((unsigned short*)&hdr)[0] = (unsigned short)(dwType >> 16);
    } else {
        memcpy(&hdr, pv, sizeof(hdr));
    }
    CreateMember(pimage, plibIn, hdr, *(IMPORT_OBJECT_HEADER*)&fd, fd, f1, f2, szSym, szDll + 0, rgsh,
                 rgbSh, (ImportData*)rgbImp, &pimplib, &f605, false, NULL);
    if (f2 && (unsigned short)dwType == 0 && pdw != NULL)
        *pdw = 0x10000;
    return true;
}

// @ 0x00481690
long __stdcall CImportObject::PbDirectives(ILinkDataRO** ppld)
{
    *ppld = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    pld->AddRef();
    *ppld = pld;
    return 0;
}

// @ 0x004816f0
long __stdcall CImportObject::GetContribForISec(unsigned long isec, IObjectContrib** pp)
{
    *pp = NULL;
    VerifyOpen();
    if (hdr.NumberOfSections == 0 || hdr.NumberOfSections <= isec)
        return E_FAIL;
    CImportContrib* pc = new CImportContrib;
    pc->pobj = this;
    pc->psh = &rgsh[isec - 1];
    pc->cRef = 0;
    pc->fStatic = false;
    pc->isec = isec;
    *pp = pc;
    if (pc == NULL)
        return E_OUTOFMEMORY;
    pc->AddRef();
    return 0;
}

// @ 0x00481780
long __stdcall CImportObject::EnumContrib(IEnumContrib** pp)
{
    VerifyOpen();
    CImportEnumSections* pe = new CImportEnumSections;
    pe->cRef = 0;
    pe->psh = rgsh;
    pe->pobj = this;
    pe->csec = hdr.NumberOfSections;
    pe->isec = 0;
    pe->pcontrib = (CCoffContrib*)pcontribShared;
    pe->f1c = 0;
    if (pe->FInit()) {
        IObjFile2::AddRef();
        pe->AddRef();
        *pp = pe;
        return 0;
    }
    delete pe;
    return E_OUTOFMEMORY;
}

// @ 0x00481840
void CImportObject::ReadSectionHeaders(_IMAGE_SECTION_HEADER** ppsh)
{
    *ppsh = rgsh;
}

// @ 0x00481850
long __stdcall CImportObject::GetStringTable(ILinkDataRO** ppld)
{
    *ppld = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    VerifyOpen();
    const wchar_t* szName = SzComNameObj();
    unsigned long cb;
    char* pch = ::ReadStringTable(pimplib->fd, szName, hdr.PointerToSymbolTable + hdr.NumberOfSymbols * sizeof(_IMAGE_SYMBOL), &cb);
    if (pch != NULL)
        pld->Init((unsigned char*)pch, 0, true);
    pld->AddRef();
    *ppld = pld;
    return 0;
}

// @ 0x00481930
_IMAGE_SYMBOL* CImportObject::ReadSymbolTable(bool fForce)
{
    if (pbSyms == NULL && !fForce && !fOptCaching) {
        pbSyms = PbMappedRegion(pimplib->fd, ibContent, hdr.NumberOfSymbols * sizeof(_IMAGE_SYMBOL));
        kindSyms = 1;
    }
    if (pbSyms != NULL && ((!fForce && !fOptCaching) || kindSyms != 1))
        return (_IMAGE_SYMBOL*)pbSyms;
    unsigned long cb = hdr.NumberOfSymbols * sizeof(_IMAGE_SYMBOL);
    pbSyms = (unsigned char*)PvAllocInl(cb);
    SeekSet(pimplib->fd, ibContent);
    ReadInl(pimplib->fd, pbSyms, cb);
    kindSyms = 3;
    return (_IMAGE_SYMBOL*)pbSyms;
}

// @ 0x00481aa0
bool CImportObject::FComdatIsec(int isec)
{
    return (rgsh[isec - 1].Characteristics >> 12 & 1) != 0;
}

// the short import object header the member starts with (IMPORT_OBJECT_HEADER, 0x14 bytes)
struct ImpObjHdr {
    unsigned short Sig1, Sig2, Version, Machine;
    unsigned long TimeDateStamp;
    unsigned long SizeOfData;
    unsigned short OrdinalHint;
    unsigned short flags;               // Type:2, NameType:3, Reserved:11
};

// @ 0x00481ac0 regs: this on the stack; re-reads the member's import header and regenerates its thunk
void CImportObject::RefreshModuleContent(bool fDelayLoad)
{
    MemberSeekBase = ibMember;
    MemberSize = 0;
    SeekSet(fd, ibMember);
    ImpObjHdr ioh;
    ReadInl(fd, &ioh, sizeof(ioh));
    long ibAfterHdr = FileTell(fd);
    Buffer buf;
    if (ioh.SizeOfData > 0)
        buf.grow(ioh.SizeOfData);
    ReadInl(fd, buf.pb, ioh.SizeOfData);
    const char* szSym = (const char*)buf.pb;
    const char* pchDll = szSym;
    while (*pchDll++ != '\0')
        ;
    wchar_t* wszDll = WszDupUtf8(pchDll);
    if (pimplib == NULL && !FExistsImplib(wszDll, plib, &pimplib))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    HeapFree(Heap::hheap, 0, wszDll);
    SeekSet(fd, ibAfterHdr);
    SeekSet(pimplib->fd, rgpfi[fd]->cbFile);
    bImpKind = (unsigned char)(ioh.flags & 3);
    wImpType = ioh.Machine;
    wNameType = (ioh.flags >> 2) & 7;
    wHint = ioh.OrdinalHint;
    if (!fDelayLoad) {
        pimplib->GenerateThunk(*(IMPORT_OBJECT_HEADER*)&ioh, szSym, true, NULL, (_IMAGE_FILE_HEADER*)&hdr,
                               (_IMAGE_SECTION_HEADER*)rgbSh, rgbImp, NULL);
    } else {
        pimplib->EmitDelayLoadCode(false, fDelay, *(IMPORT_OBJECT_HEADER*)&ioh, 1, (_IMAGE_FILE_HEADER*)&hdr,
                                   (unsigned short)ioh.Machine, szSym, (_IMAGE_SECTION_HEADER*)rgbSh, rgbImp, NULL,
                                   &f605);
        *((bool*)plib + 0x10) = false;
    }
    fRefresh = false;
}

// @ 0x00481ed0 regs: ecx=pinfo ebx=fd. Is this PE image a managed (IL) image? fills pinfo's CLR fields if so
bool __stdcall FILImage(int fd, const wchar_t* szFile, unsigned long cbFile, LinkerInputFileInfo* pinfo)
{
    unsigned short wMagic;
    SeekSet(fd, 0);
    ReadInl(fd, &wMagic, 2);
    SeekSet(fd, 0);
    if (wMagic != IMAGE_DOS_SIGNATURE || cbFile < 0x40)
        return false;
    IMAGE_DOS_HEADER dos;
    ReadInl(fd, &dos, sizeof(dos));
    if (dos.e_lfanew == 0 || (unsigned long)dos.e_lfanew + 4 > cbFile)
        return false;
    FileSeek(fd, dos.e_lfanew, SEEK_SET);
    unsigned long sig;
    FileRead(fd, &sig, 4);
    if (sig != IMAGE_NT_SIGNATURE)
        return false;
    long ibFileHdr = FileSeek(fd, 0, SEEK_CUR);
    LinkerInputFileHeaderInfo hi;
    ReadFileHeader(fd, szFile, &hi, NULL);
    if (hi.type != 1)
        Fatal(szFile, 0x470);
    if (hi.hdr.SizeOfOptionalHeader == 0)
        Fatal(szFile, 0x453, FileTell(fd));
    unsigned char rgbOpt[0xf0];
    FileRead(fd, rgbOpt, hi.hdr.SizeOfOptionalHeader < 0xf0 ? hi.hdr.SizeOfOptionalHeader : 0xf0);
    const IMAGE_DATA_DIRECTORY* pddCor;
    if (((IMAGE_OPTIONAL_HEADER32*)rgbOpt)->Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        IMAGE_OPTIONAL_HEADER32* poh = (IMAGE_OPTIONAL_HEADER32*)rgbOpt;
        if (poh->NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR) {
            LIFI_B(pinfo, 0x38) = 0;
            return false;
        }
        pddCor = &poh->DataDirectory[IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR];
    } else {
        IMAGE_OPTIONAL_HEADER64* poh = (IMAGE_OPTIONAL_HEADER64*)rgbOpt;
        if (poh->NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR) {
            LIFI_B(pinfo, 0x38) = 0;
            return false;
        }
        pddCor = &poh->DataDirectory[IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR];
    }
    unsigned long cSec = hi.hdr.NumberOfSections;
    _IMAGE_SECTION_HEADER* rgsh = (_IMAGE_SECTION_HEADER*)PvAlloc(cSec * sizeof(_IMAGE_SECTION_HEADER));
    FileSeek(fd, ibFileHdr + 0x14 + hi.hdr.SizeOfOptionalHeader, SEEK_SET);
    FileRead(fd, rgsh, cSec * sizeof(_IMAGE_SECTION_HEADER));
    _IMAGE_SECTION_HEADER sh;
    int isec = 1;
    unsigned long rva = pddCor->VirtualAddress;
    for (;;) {
        if (isec > (int)cSec)
            Fatal(szFile, 0x453, FileTell(fd));
        memcpy(&sh, &rgsh[isec - 1], sizeof(sh));
        if (FWithinSection(sh, rva))
            break;
        isec++;
    }
    unsigned long ibCor = rva - sh.VirtualAddress + sh.PointerToRawData;
    if (pddCor->Size + ibCor > cbFile)
        return false;
    FileSeek(fd, ibCor, SEEK_SET);
    IMAGE_COR20_HEADER cor;
    FileRead(fd, &cor, 0x48);
    if (cor.Flags & COMIMAGE_FLAGS_ILONLY) {
        FileSeek(fd, 0, SEEK_SET);
        if (hi.hdr.Machine == IMAGE_FILE_MACHINE_I386 && !(cor.Flags & COMIMAGE_FLAGS_32BITREQUIRED))
            LIFI_DW(pinfo, 0x28) |= 4;
        else
            LIFI_DW(pinfo, 0x28) |= 2;
    }
    LIFI_DW(pinfo, 0x28) |= 1;
    LIFI_DW(pinfo, 0x34) = cor.EntryPointToken;
    LIFI_DW(pinfo, 0x14) = rgdwClrGuid[0];
    LIFI_DW(pinfo, 0x18) = rgdwClrGuid[1];
    LIFI_DW(pinfo, 0x1c) = rgdwClrGuid[2];
    LIFI_B(pinfo, 0x38) = 1;
    pinfo->hi.type = 4;
    LIFI_DW(pinfo, 0x20) = rgdwClrGuid[3];
    return true;
}

// @ 0x004822f0 regs: ecx=ib ebx=fd. Does the object have a .cormeta section?
bool __stdcall FHasCorMeta(int fd, unsigned long ib, _IMAGE_FILE_HEADER& hdr)
{
    _IMAGE_SECTION_HEADER sh;
    SeekSet(fd, ib + 0x14);
    for (unsigned long i = 0; i < hdr.NumberOfSections; i++) {
        ReadInl(fd, &sh, sizeof(sh));
        if (strncmp((const char*)sh.Name, ".cormeta", 8) == 0)
            return true;
    }
    return false;
}

// @ 0x00482480 regs: eax=pinfo. false: the content is not for the native linker (a managed image, or an error)
bool __stdcall FUseLinkerHandler(LinkerInputFileInfo* pinfo, const wchar_t* szFile, unsigned long ibMember,
                                 unsigned long cb, unsigned long flags)
{
    if (szFile == NULL) {
        pinfo->hi.type = 5;
        LIFI_B(pinfo, 0x1c) = 0;
        return true;
    }
    int fd = FileOpen(szFile, 0, 0, 0x8000);
    if (cb == 0)
        cb = FileSeek(fd, 0, SEEK_END);
    pinfo->cb = cb;
    if (ibMember == 0 && FILImage(fd, szFile, cb, pinfo)) {
        FileClose(fd, false);
        return false;
    }
    FileSeek(fd, ibMember, SEEK_SET);
    ReadFileHeader(fd, szFile, &pinfo->hi, NULL);
    switch (pinfo->hi.type) {
    case 1:
        if (flags & 1)
            LIFI_B(pinfo, 0x1c) = FHasCorMeta(fd, ibMember, pinfo->hi.hdr);
        // fall through
    case 2:
    case 3:
        FileClose(fd, false);
        return true;
    case 4: {
        unsigned long cbNew = LIFI_DW(pinfo, 0x24) + 0x20;
        pinfo->cb = cbNew;
        unsigned long cbEnd = cbNew + ibMember;
        if (FileLength(fd) < (long)cbEnd)
            Fatal(szFile, 0x453, cbEnd);
        break;
    }
    }
    FileClose(fd, true);
    return false;
}

static __forceinline bool FCorMeta(LinkerInputFileInfo* pinfo)
{
    switch (pinfo->hi.type) {
    case 1:
    case 5:
        return LIFI_B(pinfo, 0x1c) != 0;
    case 2:
    case 4:
        return (LIFI_B(pinfo, 0x28) & 1) != 0;
    }
    return false;
}

// @ 0x00482590 regs: ecx=pfIL (the others on the stack, 13 args)
IObjFile2* __stdcall PObjFileForFile(const wchar_t* szFile, const wchar_t* szLib, IMAGE* pimage, MOD* pmod,
                                     bool* pfIL, unsigned long ibMember, unsigned long cbMember, LIB* plib,
                                     const wchar_t* szX, const char* szSym, bool fFlag, unsigned long* pdw,
                                     bool fNoIL, bool fSkipCor)
{
    if (fNeedObjInit) {
        CObjFileT<IMAGE_FILE>::Init();
        CObjFileT<IMAGE_FILE_EX>::Init();
        fNeedObjInit = false;
    }
    LinkerInputFileInfo infoLocal;
    infoLocal.cb = 0;
    memset(&infoLocal.hi, 0, 0x3c);
    LinkerInputFileInfo* pinfo = pmod == NULL ? &infoLocal : &pmod->lifi;
    if (FUseLinkerHandler(pinfo, szFile, ibMember, cbMember, 1)) {
        *pfIL = false;
        bool fCor = FCorMeta(pinfo);
        if (fCor && fSkipCor)
            return NULL;
        IObjFile2* pobj = CObjFileBase::PObjFileFromFile(szFile, szLib, pimage, (unsigned __int64)(__int64)(long)pmod,
                                                         ibMember, plib, szX, szSym, fFlag, pdw);
        if (pobj == NULL)
            pmod->Fatal(LNK_INTERNALERR);
        if (fCor)
            g_fSawCORMeta = true;
        return pobj;
    }
    if (fNoIL) {
        *pfIL = true;
        return NULL;
    }
    if (g_pILHandler == NULL) {
        InitializeILHandler(pimage, szLib, *pinfo);
        stuLongNames.pv = 0;
        stuLongNames.x = 0;
        stuLongNames.c = 0;
        stuLongNames.y = 0;
        stuLongNames.cMax = 0;
    }
    *pfIL = true;
    bool fManaged = pinfo->hi.type == 4 && LIFI_B(pinfo, 0x38) != 0;
    if (FCorMeta(pinfo)) {
        if (fSkipCor)
            return NULL;
        g_fSawCORMeta = true;
        if (!fManaged) {
            const wchar_t* szOpt;
            if (g_fPGU)
                szOpt = L"PGUPDATE";
            else if (g_fPGO)
                szOpt = L"PGOPTIMIZE";
            else if (pimage->flags200 & 0x200000)
                szOpt = L"PGINSTRUMENT";
            else
                goto noClrError;
            Fatal(szLib, 0x515, szOpt);
        }
        if (pinfo->GetCLRImageType() != CLRIMAGE_MIXED)
            Fatal(szFile, 0x516, pinfo->GetCLRImageType() == CLRIMAGE_PURE ? L"pure" : L"ijw/native");
    }
noClrError:
    if ((Tool == 4 || Tool == 1) && fManaged)
        Fatal(szLib, 0x50b);
    unsigned long fl = LIFI_DW(pinfo, 0x28);
    CheckModMSILType(pimage, pmod, (CLRIMAGE_TYPE)(fl & 4 ? 3 : (fl & 2 ? 2 : 1)));
    if (g_fSawCIL || !fManaged)
        g_fSawCIL = true;
    else
        g_fSawCIL = false;
    if (g_fSawILImage || fManaged)
        g_fSawILImage = true;
    else
        g_fSawILImage = false;
    BSTR bstr = SysAllocString(szFile);
    if (FAILED(g_pILHandler->OpenObject(bstr, pimage->machine, ibMember, pinfo->cb,
                                        (unsigned __int64)(__int64)(long)pmod, fManaged ? 2 : 0, &pILObj))) {
        if (pmod != NULL)
            pmod->Fatal(LNK_INTERNALERR);
        Fatal(szFile, LNK_INTERNALERR);
    }
    IILObject* pobjIL = pILObj;
    COMRefPtr<IUnk> penum;
    if (SUCCEEDED(pobjIL->GetFileEnum(&penum.p))) {
        COMRefPtr<IILFileEnum2> penum2;
        if (FAILED(penum->QueryInterface(IID_IILFileEnum2, (void**)&penum2.p)) || penum2.p == NULL) {
            IILFileEnum* pe = (IILFileEnum*)penum.p;
            pe->Reset();
            BSTR bstrFile = NULL;
            unsigned long cFetched;
            HRESULT hr = pe->Next(1, &bstrFile, &cFetched);
            while (SUCCEEDED(hr) && cFetched == 1) {
                SzCanonFilename(bstrFile);
                char* szUtf8 = SzUtf8Dup(bstrFile);
                unsigned long cLong = stuLongNames.c;
                if (!g_fPGO || wcscmp(bstrFile, g_szPGD) != 0 || LookupLongName(&stuLongNames, (const char*)bstrFile) < cLong) {
                    if (szReproDir != NULL)
                        CopyFileToReproDir(bstrFile, L"/pchmap:", NULL, NULL, false);
                }
                SysFreeString(bstrFile);
                HeapFree(Heap::hheap, 0, szUtf8);
                bstrFile = NULL;
                hr = pe->Next(1, &bstrFile, &cFetched);
            }
        } else {
            penum2->Reset();
            int kind = 0;
            BSTR bstrFile = NULL;
            unsigned long cFetched;
            HRESULT hr = penum2->Next(1, &kind, &bstrFile, &cFetched);
            while (SUCCEEDED(hr) && cFetched == 1) {
                SzCanonFilename(bstrFile);
                char* szUtf8 = SzUtf8Dup(bstrFile);
                unsigned long cLong = stuLongNames.c;
                if (LookupLongName(&stuLongNames, szUtf8) >= cLong && szReproDir != NULL) {
                    const wchar_t* szSub;
                    if (kind == 0)
                        szSub = L"/pchmap:";
                    else if (kind >= 2 && kind <= 3)
                        szSub = NULL;
                    else
                        goto skip;
                    CopyFileToReproDir(bstrFile, szSub, NULL, NULL, false);
                }
            skip:
                SysFreeString(bstrFile);
                HeapFree(Heap::hheap, 0, szUtf8);
                bstrFile = NULL;
                hr = penum2->Next(1, &kind, &bstrFile, &cFetched);
            }
        }
    }
    return (IObjFile2*)pobjIL;
}

// ---------------------------------------------------------------------------------------------------------------
// CObjFileT<IMAGE_FILE> (0x482bf0-0x484440) and CObjFileT<IMAGE_FILE_EX> (0x482c40-0x4857..): one template; the
// instantiations at the end of the file. Each function carries the address of its IMAGE_FILE and IMAGE_FILE_EX
// copies (the identical ones were folded: two names at one address).
// ---------------------------------------------------------------------------------------------------------------

// @ 0x00482bf0 (IMAGE_FILE), @ 0x00482c80 (IMAGE_FILE_EX)
template <class T> void* __stdcall CObjFileT<T>::operator new(unsigned int)
{
    void* pv;
    if (fINCR) {
        pv = Malloc(sizeof(CObjFileT<T>));
        memset(pv, 0, sizeof(CObjFileT<T>));
    } else {
        pv = PvAllocInl(sizeof(CObjFileT<T>));
    }
    return pv;
}

// @ 0x004856e0 (IMAGE_FILE), @ 0x00482c40 (IMAGE_FILE_EX) regs: eax=this, the token on the stack
template <class T> CObjFileT<T>::CObjFileT(unsigned __int64 tok)
{
    tokMod = tok;
    pbStrTab = NULL;
    pbSyms = NULL;
    rgfComdat = NULL;
    rgisym = NULL;
    cisym = 0;
    kindStr = 0;
    kindSyms = 0;
    fOptCaching = false;
    fBig = T::fBigObj;
}

// @ 0x00482cd0 (both)
template <class T> long __stdcall CObjFileT<T>::CloseCache(int f)
{
    return Close(f);
}

// @ 0x00482cf0 (IMAGE_FILE), @ 0x00484390 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::EnumPublics(IEnumPublics** pp, unsigned __int64)
{
    *pp = NULL;
    LoadStringTable();
    ReadSymbolTable(false);
    CEnumPubsT<T>* pe = new CEnumPubsT<T>(pbSyms, pbStrTab, this, T::CSymbols(hdr));
    if (pe->FInit()) {
        IObjFile2::AddRef();
        pe->AddRef();
        *pp = pe;
        return 0;
    }
    delete pe;
    return 1;
}

// @ 0x00482da0 (IMAGE_FILE), @ 0x00484450 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::Machine(unsigned short* pw)
{
    *pw = T::Machine(hdr);
    return 0;
}

// @ 0x00482dc0 (IMAGE_FILE), @ 0x00484470 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::PbDirectives(ILinkDataRO** ppld)
{
    *ppld = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    _IMAGE_SECTION_HEADER* psh;
    ReadSectionHeaders(&psh);
    _IMAGE_SECTION_HEADER* pshEnd = psh + T::CSections(hdr);
    for (; psh < pshEnd; psh++) {
        if (strncmp((const char*)psh->Name, ".drectve", 8) == 0 && psh->SizeOfRawData != 0) {
            unsigned long cb = psh->SizeOfRawData;
            pld->cb = cb;
            pld->pb = (unsigned char*)PvAllocInl(cb);
            FFetchContent(pld->pb, psh->PointerToRawData, cb);
            pld->Init(pld->pb, cb, false);
            break;
        }
    }
    pld->AddRef();
    *ppld = pld;
    return 0;
}

// @ 0x00482ef0 (both)
template <class T> long __stdcall CObjFileT<T>::EnumExternalFilenames(IEnumExternalFilenames** pp)
{
    *pp = NULL;
    return E_NOTIMPL;
}

// @ 0x00482f10 (both)
template <class T> long __stdcall CObjFileT<T>::BeginOptCaching(void)
{
    fOptCaching = true;
    return 0;
}

// @ 0x00482f20 (IMAGE_FILE), @ 0x004845a0 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::CContrib(unsigned long* pc)
{
    *pc = T::CSections(hdr);
    return 0;
}

// @ 0x00482f40 (both)
template <class T> long __stdcall CObjFileT<T>::Close(int fReally)
{
    if (fOpen) {
        fOpen = false;
        FileClose(fd, fReally != 0);
    }
    if (pbSyms != NULL && (kindSyms != 3 || fReally)) {
        if (kindSyms == 3)
            HeapFree(Heap::hheap, 0, pbSyms);
        kindSyms = 0;
        pbSyms = NULL;
    }
    if (pbStrTab != NULL) {
        if (kindStr != 3) {
            if (kindStr == 2)
                fStrTabInBlk = false;
            kindStr = 0;
            pbStrTab = NULL;
        } else if (fReally) {
            HeapFree(Heap::hheap, 0, pbStrTab);
            kindStr = 0;
            pbStrTab = NULL;
        }
    }
    if (fReally || fINCR) {
        HeapFree(Heap::hheap, 0, rgisym);
        rgisym = NULL;
    }
    return 0;
}

// @ 0x00482ff0 (IMAGE_FILE), @ 0x004845c0 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::COFFTimeStamp(unsigned long* pdw)
{
    *pdw = T::TimeStamp(hdr);
    return 0;
}

// @ 0x00483010 (IMAGE_FILE), @ 0x004845e0 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::CSymbols(unsigned long* pc)
{
    *pc = T::CSymbols(hdr);
    return 0;
}

// @ 0x00483030 (IMAGE_FILE), @ 0x00484610 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::EnumContrib(IEnumContrib** pp)
{
    *pp = NULL;
    VerifyOpen();
    _IMAGE_SECTION_HEADER* psh;
    if (T::CSections(hdr) == 0) {
        psh = NULL;
    } else {
        ReadSectionHeaders(&psh);
        if (rgfComdat == NULL && !FLoadSectionHeaderInfo(psh))
            return E_FAIL;
    }
    CCoffEnumSections* pe = new CCoffEnumSections;
    pe->psh = psh;
    pe->pobj = this;
    pe->csec = T::CSections(hdr);
    pe->isec = 0;
    pe->cRef = 0;
    pe->pcontrib = pcontribShared;
    pe->AddRef();
    IObjFile2::AddRef();
    *pp = pe;
    return 0;
}

// @ 0x00483100 (IMAGE_FILE), @ 0x004846d0 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::GetContribForISec(unsigned long isec, IObjectContrib** pp)
{
    *pp = NULL;
    if (T::CSections(hdr) == 0 || T::CSections(hdr) < isec)
        return E_FAIL;
    _IMAGE_SECTION_HEADER* psh;
    ReadSectionHeaders(&psh);
    if (rgfComdat == NULL && !FLoadSectionHeaderInfo(psh))
        return E_FAIL;
    CCoffContrib* pc = pcontribShared;
    if (pc->cRef == 0) {
        pc->psh = psh + (isec - 1);
        pc->pobj = this;
        pc->isec = isec;
        pc->cRef = 0;
        *pp = pc;
    } else {
        pc = new CCoffContrib;
        if (pc != NULL) {
            pc->pobj = this;
            pc->psh = psh + (isec - 1);
            pc->isec = isec;
            pc->cRef = 0;
            pc->fStatic = false;
        }
        *pp = pc;
    }
    pc = (CCoffContrib*)*pp;
    if (pc == NULL)
        return E_OUTOFMEMORY;
    pc->AddRef();
    return 0;
}

// @ 0x00483200 (IMAGE_FILE_EX::Characteristics, IMAGE_FILE::FImportObj, IMAGE_FILE_EX::FImportObj)
template <class T> long __stdcall CObjFileT<T>::FImportObj(int* pf)
{
    *pf = 0;
    return 0;
}

// @ 0x00483210 (IMAGE_FILE), @ 0x004847c0 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::GetStringTable(ILinkDataRO** ppld)
{
    *ppld = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    VerifyOpen();
    unsigned long cb;
    char* pch = ::ReadStringTable(fd, NULL, T::IbSymbols(hdr) + T::CSymbols(hdr) * sizeof(typename T::SYM) + ibMember, &cb);
    if (pch != NULL)
        pld->Init((unsigned char*)pch, 0, true);
    pld->AddRef();
    *ppld = pld;
    return 0;
}

// the loop of GetSymbolTableRO/RW that numbers the symbols (an aux record belongs to the symbol before it)
template <class T> __forceinline void CObjFileT<T>::BuildRgisym(void)
{
    if (rgisym == NULL) {
        unsigned long c = T::CSymbols(hdr);
        void* pv = NULL;
        if (c < 0x3fffffff)
            pv = HeapAlloc(Heap::hheap, 0, c * 4);
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        rgisym = (unsigned long*)pv;
        cisym = 0;
        for (unsigned long i = 0; i < c; ) {
            rgisym[cisym] = i;
            cisym++;
            i += ((typename T::SYM*)pbSyms)[i].NumberOfAuxSymbols + 1;
        }
    }
}

// @ 0x004832b0 (IMAGE_FILE), @ 0x00484860 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::GetSymbolTableRO(ICOFFSymTabRO** pp)
{
    *pp = NULL;
    if (pbSyms == NULL || (fOptCaching && kindSyms == 1))
        ReadSymbolTable(false);
    BuildRgisym();
    CCoffSymTabROT<T>* pst = _pSymTab;
    if (pst->cRef == 0) {
        pst->cisym = cisym;
        pst->pobj = this;
        pst->fStatic = true;
        if (SUCCEEDED(CSymbols(&pst->cSymbols))) {
            pst->AddRef();
            *pp = pst;
            return 0;
        }
    }
    pst = _pSymTabAlt;
    if (pst->cRef == 0) {
        pst->cisym = cisym;
        pst->pobj = this;
        pst->fStatic = true;
        if (SUCCEEDED(CSymbols(&pst->cSymbols))) {
            pst->AddRef();
            *pp = pst;
            return 0;
        }
    }
    pst = new CCoffSymTabROT<T>;
    pst->pobj = this;
    pst->cisym = T::CSymbols(hdr);
    if (SUCCEEDED(CSymbols(&pst->cSymbols))) {
        pst->AddRef();
        IObjFile2::AddRef();
        *pp = pst;
    }
    return 0;
}

// @ 0x00483450 (IMAGE_FILE), @ 0x00484a10 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::GetSymbolTableRW(ICOFFSymTabRW** pp)
{
    *pp = NULL;
    CCoffSymTabRWT<T>* pst = new CCoffSymTabRWT<T>;
    pst->pobj = this;
    if (pbSyms == NULL || kindSyms == 1)
        ReadSymbolTable(true);
    BuildRgisym();
    pst->cisym = cisym;
    if (SUCCEEDED(CSymbols(&pst->cSymbols))) {
        pst->AddRef();
        IObjFile2::AddRef();
        *pp = pst;
        return 0;
    }
    pst->pobj->Release();
    pst->pobj = NULL;
    pst->cisym = 0;
    HeapFree(Heap::hheap, 0, pst);
    return E_FAIL;
}

// @ 0x00483590 (both): the token a symbol's name object carries at +0x14
template <class T> long __stdcall CObjFileT<T>::ObjtkFromSzSymbol(ILinkDataRO* pld, unsigned __int64* ptok)
{
    *ptok = *(unsigned __int64*)((char*)pld + 0x14);
    return 0;
}

// @ 0x004835b0 (IMAGE_FILE), @ 0x00484b60 (IMAGE_FILE_EX)
template <class T> long __stdcall CObjFileT<T>::SzRefForIsym(unsigned __int64 isym, ILinkDataRO** ppld)
{
    if (!fDummy) {
        int isec;
        unsigned long ib;
        bool f = FIsecOffForRelocIsym(isym, &isec, &ib);
        if (f)
            SzFuncFromSecOff(isec, ib, ppld);
        Close(1);
        return !f;
    }
    return E_FAIL;
}

// @ 0x00483630 (IMAGE_FILE), @ 0x00484be0 (IMAGE_FILE_EX)
template <class T> CObjFileT<T>::~CObjFileT()
{
    if (pbSyms != NULL && kindSyms == 3)
        HeapFree(Heap::hheap, 0, pbSyms);
    pbSyms = NULL;
    if (rgfComdat != NULL) {
        HeapFree(Heap::hheap, 0, rgfComdat);
        rgfComdat = NULL;
    }
    if (pbStrTab != NULL && kindStr == 3)
        HeapFree(Heap::hheap, 0, pbStrTab);
    if (pbStrTab != NULL)
        fStrTabInBlk = false;
    if (!fINCR)
        HeapFree(Heap::hheap, 0, pcontribShared);
}

// @ 0x004836d0 (IMAGE_FILE), @ 0x00484c80 (IMAGE_FILE_EX)
template <class T> void __stdcall CObjFileT<T>::Init(void)
{
    _pSymTab = new CCoffSymTabROT<T>;
    _pSymTabAlt = new CCoffSymTabROT<T>;
    CCoffSymROT<T>::Init();
    CCoffSymRWT<T>::Init();
    CEnumAuxSymsT<T>::Init();
    CCoffSymTabROT<T>::Init();
    CCoffSymTabRWT<T>::Init();
    CLinkDataRO* pld = new CLinkDataRO;
    pld->fStatic = true;
    CCoffContrib::_pldDataRO = pld;
    pld = new CLinkDataRO;
    pld->fStatic = true;
    CCoffContrib::_pldDataROAlt = pld;
    pld = new CLinkDataRO;
    pld->fStatic = true;
    CCoffContrib::_pldSecName = pld;
}

// @ 0x00483800 (IMAGE_FILE), @ 0x00484db0 (IMAGE_FILE_EX)
template <class T> bool CObjFileT<T>::FComdatIsec(int isec)
{
    if (rgfComdat == NULL && !FLoadSectionHeaderInfo(NULL))
        return false;
    return rgfComdat[isec - 1] != 0;
}

// @ 0x00483830 (IMAGE_FILE), @ 0x00484de0 (IMAGE_FILE_EX)
template <class T> bool CObjFileT<T>::FInit(IMAGE* pimage, void* pv, LIB*, const wchar_t*, const char*, bool, bool,
                                            unsigned long*)
{
    if (fDummy)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    hdr = *(typename T::HDR*)pv;
    if (pimage->fEdata && T::CSections(hdr) != 0 && g_szFileEdata == NULL) {
        _IMAGE_SECTION_HEADER* psh;
        ReadSectionHeaders(&psh);
        _IMAGE_SECTION_HEADER* pshEnd = psh + T::CSections(hdr);
        for (; psh < pshEnd; psh++) {
            if (strncmp((const char*)psh->Name, ".edata", 8) == 0) {
                g_szFileEdata = szFile;
                break;
            }
        }
    }
    return true;
}

// @ 0x004838f0 (IMAGE_FILE), @ 0x00484e90 (IMAGE_FILE_EX)
template <class T> bool CObjFileT<T>::FInit(int fdIn, void* pv, const wchar_t* szFileIn, const wchar_t*, IMAGE* pimage,
                                            unsigned long ib, LIB* plib, const wchar_t* szX, const char* szSym,
                                            bool f1, bool f2, unsigned long* pdw)
{
    fd = fdIn;
    cRef = 0;
    cbFile = FileLength(fdIn);
    fOpen = true;
    ibMember = ib;
    if (!fINCR) {
        szFile = SzDup(szFileIn);
    } else {
        unsigned int cb = (wcslen(szFileIn) + 1) * sizeof(wchar_t);
        wchar_t* sz = (wchar_t*)Malloc(cb);
        memcpy(sz, szFileIn, cb);
        szFile = sz;
    }
    fDummy = false;
    if (!FInit(pimage, pv, plib, szX, szSym, f1, f2, pdw))
        return false;
    switch (T::Machine(hdr)) {
    case 0:
    case IMAGE_FILE_MACHINE_I386:
    case 0x166:
    case 0x1a6:
    case 0x1c0:
    case 0x1c2:
    case 0x200:
    case 0x266:
    case 0x366:
    case 0x466:
    case 0xebc:
    case 0x8664:
        break;
    default:
        Fatal(szFileIn, 0x470);
    }
    CCoffContrib* pc = new CCoffContrib;
    if (pc == NULL) {
        pcontribShared = NULL;
        return false;
    }
    pc->fStatic = true;
    pcontribShared = pc;
    return true;
}

// @ 0x00483a90 (IMAGE_FILE), @ 0x00485030 (IMAGE_FILE_EX)
template <class T> bool CObjFileT<T>::FInitDummy(void)
{
    fd = 0;
    cRef = 0;
    szFile = NULL;
    cbFile = 0;
    ibMember = 0;
    fOpen = false;
    T::Clear(hdr);
    T::SetCSections(hdr, 1);
    fDummy = true;
    return true;
}

// @ 0x00483ac0 (both: identical code) regs: ebp=this. Which section and offset does relocation target symbol isym?
template <class T> bool CObjFileT<T>::FIsecOffForRelocIsym(unsigned __int64 isym, int* pisec, unsigned long* pib)
{
    COMRefPtr<IEnumContrib> penum;
    if (FAILED(ICOFFObj::EnumContrib(&penum.p)))
        return false;
    int isec = 1;
    COMRefPtr<IObjectContrib> pc;
    unsigned long cFetched;
    HRESULT hr = penum->Next(1, &pc.p, &cFetched);
    while (SUCCEEDED(hr) && pc.p != NULL) {
        COMRefPtr<ILinkDataRO> pld;
        unsigned long cRelocs;
        if (FAILED(pc->CRelocs(&cRelocs)))
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        if (cRelocs != 0) {
            const unsigned char* pbRel;
            unsigned long cbRel;
            if (FAILED(pc->GetRelocs(&pld.p)) || FAILED(pld->GetData(&pbRel, &cbRel)))
                break;
            unsigned long cRel = cbRel / 10;
            const unsigned char* p = pbRel + 4;
            for (unsigned long i = 0; i < cRel; i++, p += 10) {
                if (*(const unsigned long*)p == (unsigned long)isym && (unsigned long)(isym >> 32) == 0) {
                    *pisec = isec;
                    *pib = *(const unsigned long*)(pbRel + i * 10);
                    pc.p->Release();
                    pc.p = NULL;
                    CCoffContrib::_fRelocsInUse = false;
                    return true;
                }
            }
        }
        isec++;
        pc.p->Release();
        pc.p = NULL;
        CCoffContrib::_fRelocsInUse = false;
        hr = penum->Next(1, &pc.p, &cFetched);
    }
    return false;
}

// @ 0x00483d00 (IMAGE_FILE), @ 0x00485060 (IMAGE_FILE_EX) regs: eax=psh esi=this
template <class T> bool CObjFileT<T>::FLoadSectionHeaderInfo(_IMAGE_SECTION_HEADER* psh)
{
    if (psh == NULL)
        ReadSectionHeaders(&psh);
    unsigned long c = T::CSections(hdr);
    rgfComdat = (unsigned char*)PvAllocInl(c);
    for (unsigned long i = 0; i < c; i++)
        rgfComdat[i] = (unsigned char)(psh[i].Characteristics >> 12 & 1);
    return true;
}

// @ 0x00483d70 (IMAGE_FILE), @ 0x004850d0 (IMAGE_FILE_EX)
template <class T> void CObjFileT<T>::LoadStringTable(void)
{
    if (pbStrTab == NULL || (fOptCaching && kindStr != 3) || kindStr == 0) {
        VerifyOpen();
        ReadStringTable(fd, NULL, T::IbSymbols(hdr) + T::CSymbols(hdr) * sizeof(typename T::SYM) + ibMember);
    }
}

// @ 0x00483dc0 (IMAGE_FILE), @ 0x00485120 (IMAGE_FILE_EX)
template <class T> void CObjFileT<T>::ReadSectionHeaders(_IMAGE_SECTION_HEADER** ppsh)
{
    VerifyOpen();
    unsigned long c = T::CSections(hdr);
    unsigned long ib = T::IbSections(hdr) + ibMember;
    _IMAGE_SECTION_HEADER* psh = (_IMAGE_SECTION_HEADER*)PbMappedRegion(fd, ib, c * sizeof(_IMAGE_SECTION_HEADER));
    if (psh == NULL) {
        if (cGlobalRgciCon < c)
            ReallocRgci(c);
        SeekSet(fd, ib);
        ReadInl(fd, GlobalImgSecHdr, c * sizeof(_IMAGE_SECTION_HEADER));
        psh = GlobalImgSecHdr;
    }
    *ppsh = psh;
}

// @ 0x00483ef0 (IMAGE_FILE), @ 0x00485240 (IMAGE_FILE_EX) regs: ebx=ib esi=this
template <class T> void CObjFileT<T>::ReadStringTable(int fdIn, const wchar_t* sz, unsigned long ib)
{
    if (pbStrTab != NULL) {
        if (!fOptCaching)
            return;
        if (kindStr == 3)
            return;
        if (kindStr == 2)
            fStrTabInBlk = false;
    }
    kindStr = 0;
    if (ib == 0) {
        pbStrTab = NULL;
        return;
    }
    if (!fOptCaching) {
        pbStrTab = PbMappedRegion(fdIn, ib, 4);
        if (pbStrTab != NULL) {
            unsigned long cb = *(unsigned long*)pbStrTab;
            if (cb == 0 || cb == 4) {
                pbStrTab = NULL;
                return;
            }
            pbStrTab = PbMappedRegion(fdIn, ib, cb);
            if (pbStrTab != NULL && pbStrTab[cb - 1] == 0) {
                kindStr = 1;
                return;
            }
        }
    }
    if (cbFile >= ib && cbFile - ib >= 4) {
        unsigned long cb;
        FileSeek(fdIn, ib, SEEK_SET);
        FileRead(fdIn, &cb, 4);
        if (cb <= cbFile - ib) {
            if (cb == 0 || cb == 4) {
                pbStrTab = NULL;
                return;
            }
            if (cb > 0xfffffff7)
                Fatal(NULL, LNK_OUTOFMEMORY);
            if (!fOptCaching) {
                kindStr = 2;
                fStrTabInBlk = true;
                AllocBlk(&blkStrTab, cb + 1);
                pbStrTab = blkStrTab.pb;
            } else {
                kindStr = 3;
                pbStrTab = (unsigned char*)PvAlloc(cb + 1);
            }
            FileSeek(fdIn, ib, SEEK_SET);
            FileRead(fdIn, pbStrTab, cb);
            if (pbStrTab[cb - 1] != 0)
                Warning(sz != NULL ? sz : szFile, 0xfb3);
            return;
        }
    }
    Warning(sz != NULL ? sz : szFile, 0xfc8);
}

// @ 0x00484090 (IMAGE_FILE), @ 0x004853d0 (IMAGE_FILE_EX)
template <class T> typename T::SYM* CObjFileT<T>::ReadSymbolTable(bool fForce)
{
    unsigned long cb = T::CSymbols(hdr) * sizeof(typename T::SYM);
    if (pbSyms == NULL && !fForce && !fOptCaching) {
        VerifyOpen();
        pbSyms = PbMappedRegion(fd, T::IbSymbols(hdr) + ibMember, cb);
        kindSyms = 1;
    }
    if (pbSyms != NULL && ((!fForce && !fOptCaching) || kindSyms != 1))
        return (typename T::SYM*)pbSyms;
    VerifyOpen();
    pbSyms = (unsigned char*)PvAllocInl(cb);
    SeekSet(fd, T::IbSymbols(hdr) + ibMember);
    ReadInl(fd, pbSyms, cb);
    kindSyms = 3;
    return (typename T::SYM*)pbSyms;
}

// @ 0x004841f0 (IMAGE_FILE), @ 0x00485540 (IMAGE_FILE_EX): the function symbol of section isec that covers offset ib
template <class T> void CObjFileT<T>::SzFuncFromSecOff(int isec, unsigned long ib, ILinkDataRO** ppld)
{
    typename T::SYM* psym = ReadSymbolTable(false);
    unsigned long iBest = 0xffffffff;
    unsigned long i = 0;
    if (T::CSymbols(hdr) != 0) {
        do {
            typename T::SYM& s = psym[i];
            if (T::Isec(s) == isec && s.Value <= ib && T::FFunc(s) &&
                (s.StorageClass == IMAGE_SYM_CLASS_EXTERNAL || s.StorageClass == 0x69 ||
                 s.StorageClass == IMAGE_SYM_CLASS_STATIC))
                iBest = i;
            i += 1 + s.NumberOfAuxSymbols;
        } while (i < T::CSymbols(hdr));
    }
    CLinkDataRO* pld = new CLinkDataRO;
    *ppld = NULL;
    if (iBest != 0xffffffff) {
        unsigned long cbStr;
        char* pchStrTab = ::ReadStringTable(fd, NULL, T::IbSymbols(hdr) + T::CSymbols(hdr) * sizeof(typename T::SYM) + ibMember, &cbStr);
        const unsigned long* pdwName = (const unsigned long*)&((typename T::SYM*)pbSyms)[iBest];
        const char* szName;
        if (pdwName[0] == 0) {
            szName = pchStrTab + pdwName[1];
        } else {
            memcpy(ShortName, pdwName, 8);
            ShortName[8] = 0;
            szName = ShortName;
        }
        unsigned long cb = strlen(szName) + 1;
        pld->Init((unsigned char*)szName, cb, false);
        const unsigned char* pb;
        unsigned long cbData;
        pld->GetData(&pb, &cbData);
        ((char*)pb)[cb - 1] = '\0';
        fLastNameStatic = false;
    }
    pld->AddRef();
    *ppld = pld;
}

// @ 0x00484440 (also CObjFileT<*>::FNative)
long __stdcall CImportObject::FImportObj(int* pf)
{
    *pf = 1;
    return 0;
}
template <class T> long __stdcall CObjFileT<T>::FNative(int* pf)
{
    *pf = 1;
    return 0;
}

// @ 0x00484600 (both)
template <class T> long __stdcall CObjFileT<T>::EndOptCaching(void)
{
    fOptCaching = false;
    return 0;
}

// @ 0x00485720 regs: eax=this, the token and the flag on the stack
CImportObject::CImportObject(unsigned __int64 tok, bool f) : CObjFileT<IMAGE_FILE>(tok)
{
    f607 = f;
    fRefresh = fINCR && fIncrDbFile;
    if (fINCR && fIncrDbFile)
        pimplib = NULL;
}

// @ 0x004857a0
void* __stdcall CImportObject::operator new(unsigned int)
{
    void* pv;
    if (fINCR) {
        pv = Malloc(sizeof(CImportObject));
        memset(pv, 0, sizeof(CImportObject));
    } else {
        pv = PvAllocInl(sizeof(CImportObject));
    }
    return pv;
}

template class CObjFileT<IMAGE_FILE>;
template class CObjFileT<IMAGE_FILE_EX>;
