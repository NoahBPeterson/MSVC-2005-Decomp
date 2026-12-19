// ccoffsymtabro.obj (link.exe 0x417cd0-0x4183ee): the read-only COFF symbol table of an object file,
// CCoffSymTabROT<IMAGE_FILE / IMAGE_FILE_EX>: GetCOFFSymRO, EnumCOFFSymRO, EmitCOFFSymbolTable, Init, and its scalar
// deleting destructor; plus QueryInterface/Release of its enumerator CEnumSymROT and the Release body folded for the
// other enumerators (ICF). First draft, status: ccoffsymtabro.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#pragma warning(disable: 4201)

// Symbol records. IMAGE_SYMBOL (18 bytes) is the SDK's; IMAGE_SYMBOL_EX is the big-object variant (20 bytes).
struct _IMAGE_SYMBOL_EX {
    union {
        BYTE ShortName[8];
        struct { DWORD Short; DWORD Long; } Name;
        DWORD LongName[2];
    } N;
    DWORD Value;                // 0x08
    LONG SectionNumber;         // 0x0c
    WORD Type;                  // 0x10
    BYTE StorageClass;          // 0x12
    BYTE NumberOfAuxSymbols;    // 0x13
};

// The two symbol-record flavours, as template arguments (COFF vs big-object files).
class IMAGE_FILE { public: typedef _IMAGE_SYMBOL SYM; };
class IMAGE_FILE_EX { public: typedef _IMAGE_SYMBOL_EX SYM; };

// The COM interfaces (objint.h) these classes implement.
struct IUnkX {
    virtual long __stdcall QueryInterface(const _GUID&, void**) = 0;            // 0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                           // 0x04
    virtual unsigned long __stdcall Release(void) = 0;                          // 0x08
};
struct ILinkDataRO : IUnkX { };
struct ICOFFAuxSym : IUnkX { };
struct IEnumAuxSym : IUnkX {
    virtual long __stdcall Next(unsigned long, ICOFFAuxSym**, unsigned long*) = 0;
    virtual long __stdcall Skip(unsigned long) = 0;
    virtual long __stdcall Reset(void) = 0;
    virtual long __stdcall Clone(IEnumAuxSym**) = 0;
};
struct ICOFFSymRO : IUnkX {
    virtual long __stdcall CAuxSym(unsigned char*) = 0;                         // 0x0c
    virtual long __stdcall ISection(int*) = 0;
    virtual long __stdcall ISym(unsigned long*) = 0;
    virtual long __stdcall StorageClass(unsigned char*) = 0;
    virtual long __stdcall SzFile(ILinkDataRO**) = 0;
    virtual long __stdcall SzName(ILinkDataRO**) = 0;
    virtual long __stdcall TkFile(unsigned __int64*) = 0;
    virtual long __stdcall Type(unsigned short*) = 0;
    virtual long __stdcall Value(unsigned long*) = 0;
    virtual long __stdcall EnumAuxSym(IEnumAuxSym**) = 0;                       // 0x30
};
struct ICOFFSymRW : ICOFFSymRO {
    virtual long __stdcall SetISection(int) = 0;                                // 0x34
    virtual long __stdcall SetType(unsigned short) = 0;
    virtual long __stdcall SetValue(unsigned long) = 0;
};
struct IEnumCOFFSymRO : IUnkX {
    virtual long __stdcall Next(unsigned long, ICOFFSymRO**, unsigned long*) = 0;
    virtual long __stdcall Skip(unsigned long) = 0;
    virtual long __stdcall Reset(void) = 0;
    virtual long __stdcall Clone(IEnumCOFFSymRO**) = 0;
};
struct ICOFFSymTabRO : IUnkX {
    virtual long __stdcall CSymbols(unsigned long*) = 0;                        // 0x0c
    virtual long __stdcall GetCOFFSymRO(unsigned long, ICOFFSymRO**) = 0;
    virtual long __stdcall ISYMNextCOFFSymRO(ICOFFSymRO*, unsigned long*) = 0;
    virtual long __stdcall EmitCOFFSymbolTable(unsigned char*, unsigned long) = 0;
    virtual long __stdcall EnumCOFFSymRO(IEnumCOFFSymRO**) = 0;
};

extern "C" const GUID IID_IUnknown;                                             // 0x4016dc
extern "C" extern const GUID _GUID_cbdfd0d0_b21f_11d1_a71b_0060083e8c78 =       // 0x403480 (ICOFFSymTabRO)
    { 0xcbdfd0d0, 0xb21f, 0x11d1, { 0xa7, 0x1b, 0x00, 0x60, 0x08, 0x3e, 0x8c, 0x78 } };
extern "C" extern const GUID _GUID_33640ad0_b2c6_11d1_a71b_0060083e8c78 =       // 0x403490 (IEnumCOFFSymRO)
    { 0x33640ad0, 0xb2c6, 0x11d1, { 0xa7, 0x1b, 0x00, 0x60, 0x08, 0x3e, 0x8c, 0x78 } };

// The buffer handed out through ILinkDataRO (0x14 bytes, ccoffcontrib.obj / clinkdataro.obj).
class CLinkDataRO : public ILinkDataRO {
public:
    explicit CLinkDataRO(bool fStaticNew) : cRef(0), fStatic(fStaticNew), fNoFree(false), pb(NULL), cb(0) { }
    virtual long __stdcall QueryInterface(const _GUID&, void**);                // 0x00
    virtual unsigned long __stdcall AddRef(void);                               // 0x04
    virtual unsigned long __stdcall Release(void);                              // 0x08
    virtual long __stdcall GetDataPointer(unsigned char** ppb, int* pcb);       // 0x0c
    void Init(unsigned char* pbNew, unsigned int cbNew, bool fCopy, bool fNoCopy);  // 0x421f00
    void* malloc(unsigned int cbNew);                                           // 0x416a60
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    unsigned long cRef;                 // 0x04
    bool fStatic;                       // 0x08 one of the module's two cached instances
    bool fNoFree;                       // 0x09 pb is not ours to free
    unsigned char* pb;                  // 0x0c
    unsigned int cb;                    // 0x10
};
#define HEAPNEW static void* operator new(size_t cb) { return PvAllocInl(cb); } \
                static void operator delete(void* pv) { HeapFree(Heap::hheap, 0, pv); }

// the same, writable (CLinkDataRW), and the other COM classes whose AddRef the linker folded into one body
#define STUB_COM(cls) class cls { public: virtual unsigned long __stdcall AddRef(void); unsigned long cRef; }
STUB_COM(CLinkDataRW);
STUB_COM(CCoffContrib);
STUB_COM(CCoffEnumSections);
class CLinkNotify { public: virtual unsigned long __stdcall AddRef(void); virtual unsigned long __stdcall Release(void); unsigned long cRef; HEAPNEW };
class CMetaError { public: virtual unsigned long __stdcall AddRef(void); virtual unsigned long __stdcall Release(void); unsigned long cRef; HEAPNEW };

// The object file behind the symbols (objfile.obj): slots 0x38 (LoadStringTable) and 0x4c (the symbol table loader).
#pragma pack(push, 4)
class CObjFileBase {
public:
    virtual long __stdcall QueryInterface(const _GUID&, void**);                // 0x00
    virtual unsigned long __stdcall AddRef(void);                               // 0x04
    virtual unsigned long __stdcall Release(void);                              // 0x08
    virtual void s3(void); virtual void s4(void); virtual void s5(void); virtual void s6(void); virtual void s7(void);
    virtual void s8(void); virtual void s9(void); virtual void s10(void); virtual void s11(void); virtual void s12(void);
    virtual void s13(void);
    virtual void LoadStringTable(void);                                         // 0x38
    virtual void s15(void); virtual void s16(void); virtual void s17(void); virtual void s18(void);
    virtual void* PsymtabLoad(int);                                             // 0x4c
    char _p04[0x18 - 4];
    unsigned __int64 tokMod;            // 0x18 the module token (TkFile)
    char _p20[0x24 - 0x20];
    unsigned char* pbStrTab;            // 0x24 string table (loaded on demand)
    char _p28[0x30 - 0x28];
    void* psymtab;                      // 0x30 symbol table (null until loaded)
    char _p34[0x44 - 0x34];
    int iLoadState;                     // 0x44
    char _p48[0x4c - 0x48];
    bool fLoadable;                     // 0x4c
};
#pragma pack(pop)

template<class T> class CEnumAuxSymsT : public IEnumAuxSym {
public:
    explicit CEnumAuxSymsT(bool fStaticNew) : cRef(0), fStatic(fStaticNew), psym(NULL), isym(0) { }
    virtual long __stdcall QueryInterface(const _GUID&, void**);                // 0x4173d0
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                              // 0x417430
    virtual long __stdcall Next(unsigned long, ICOFFAuxSym**, unsigned long*);
    virtual long __stdcall Skip(unsigned long);
    virtual long __stdcall Reset(void);
    virtual long __stdcall Clone(IEnumAuxSym**);
    HEAPNEW
    unsigned long cRef;                 // 0x04
    bool fStatic;                       // 0x08
    const typename T::SYM* psym;        // 0x0c
    unsigned long isym;                 // 0x10
};

// One symbol of an object's COFF symbol table, read-only (ROT) or writable (RWT). Two instances per flavour are cached
// (_pccoffsymCur/Alt of the table, below) and reused while their reference count is zero.
template<class T> class CCoffSymROT : public ICOFFSymRO {
    LTCG_ROOTS;
public:
    typedef typename T::SYM SYM;
    explicit CCoffSymROT(bool fStaticNew) : cRef(0), fStatic(fStaticNew), psym(NULL), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const _GUID&, void**);                // 0x417010
    virtual unsigned long __stdcall AddRef(void);                               // 0x416ce0
    virtual unsigned long __stdcall Release(void);                              // 0x4178d0
    virtual long __stdcall CAuxSym(unsigned char*);                             // 0x416cf0
    virtual long __stdcall ISection(int*);
    virtual long __stdcall ISym(unsigned long*);
    virtual long __stdcall StorageClass(unsigned char*);
    virtual long __stdcall SzFile(ILinkDataRO**);
    virtual long __stdcall SzName(ILinkDataRO**);
    virtual long __stdcall TkFile(unsigned __int64*);                           // 0x417260
    virtual long __stdcall Type(unsigned short*);
    virtual long __stdcall Value(unsigned long*);
    virtual long __stdcall EnumAuxSym(IEnumAuxSym**);
    static void __stdcall Init(void);
    HEAPNEW
    unsigned long cRef;                 // 0x04
    bool fStatic;                       // 0x08 one of the table's two cached instances: never freed
    char szBuf[9];                      // 0x09 short name copied out of the record, NUL-terminated
    const SYM* psym;                    // 0x14 the symbol record
    CObjFileBase* pobj;                 // 0x18 its object file
private:
    static CLinkDataRO* _pldSymName;                                            // 0x4b2f58 / 0x4b2f68
    static CLinkDataRO* _pldSymNameAlt;
    static CEnumAuxSymsT<T>* _pEnumAuxCur;
    static CEnumAuxSymsT<T>* _pEnumAuxAlt;
};
template<class T> CLinkDataRO* CCoffSymROT<T>::_pldSymName;
template<class T> CLinkDataRO* CCoffSymROT<T>::_pldSymNameAlt;
template<class T> CEnumAuxSymsT<T>* CCoffSymROT<T>::_pEnumAuxCur;
template<class T> CEnumAuxSymsT<T>* CCoffSymROT<T>::_pEnumAuxAlt;

template<class T> class CCoffSymRWT : public ICOFFSymRW {
    LTCG_ROOTS;
public:
    typedef typename T::SYM SYM;
    explicit CCoffSymRWT(bool fStaticNew) : cRef(0), fStatic(fStaticNew), psym(NULL), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const _GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall CAuxSym(unsigned char*);
    virtual long __stdcall ISection(int*);
    virtual long __stdcall ISym(unsigned long*);
    virtual long __stdcall StorageClass(unsigned char*);
    virtual long __stdcall SzFile(ILinkDataRO**);
    virtual long __stdcall SzName(ILinkDataRO**);
    virtual long __stdcall TkFile(unsigned __int64*);
    virtual long __stdcall Type(unsigned short*);
    virtual long __stdcall Value(unsigned long*);
    virtual long __stdcall EnumAuxSym(IEnumAuxSym**);
    virtual long __stdcall SetISection(int);
    virtual long __stdcall SetType(unsigned short);
    virtual long __stdcall SetValue(unsigned long);
    static void __stdcall Init(void);
    HEAPNEW
    unsigned long cRef;                 // 0x04
    bool fStatic;                       // 0x08
    char szBuf[9];                      // 0x09
    SYM* psym;                          // 0x14
    CObjFileBase* pobj;                 // 0x18
private:
    static CLinkDataRO* _pldSymName;                                            // 0x4b2f78 / 0x4b2f88
    static CLinkDataRO* _pldSymNameAlt;
    static CEnumAuxSymsT<T>* _pEnumAuxCur;
    static CEnumAuxSymsT<T>* _pEnumAuxAlt;
};
template<class T> CLinkDataRO* CCoffSymRWT<T>::_pldSymName;
template<class T> CLinkDataRO* CCoffSymRWT<T>::_pldSymNameAlt;
template<class T> CEnumAuxSymsT<T>* CCoffSymRWT<T>::_pEnumAuxCur;
template<class T> CEnumAuxSymsT<T>* CCoffSymRWT<T>::_pEnumAuxAlt;


// The enumerator over all symbols of an object (0x20 bytes); Next/Skip/Reset/Clone are in cenumsym.obj.
template<class T> class CEnumSymROT : public IEnumCOFFSymRO {
public:
    typedef typename T::SYM SYM;
    CEnumSymROT(unsigned long csymNew, const SYM* psymbolsNew, unsigned long x14New, CObjFileBase* pobjNew,
                CCoffSymROT<T>* pcoffNew)
        : cRef(0), csym(csymNew), psymbols(psymbolsNew), x10(x14New), isymCur(0), pobj(pobjNew), pcoff(pcoffNew) { }
    virtual long __stdcall QueryInterface(const _GUID&, void**);                // 0x4182c0
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                              // 0x418320
    virtual long __stdcall Next(unsigned long, ICOFFSymRO**, unsigned long*);
    virtual long __stdcall Skip(unsigned long);
    virtual long __stdcall Reset(void);
    virtual long __stdcall Clone(IEnumCOFFSymRO**);
    HEAPNEW
    unsigned long cRef;                 // 0x04
    unsigned long csym;                 // 0x08
    const SYM* psymbols;                // 0x0c
    unsigned long x10;                  // 0x10 (the table's field at 0x14)
    unsigned long isymCur;              // 0x14
    CObjFileBase* pobj;                 // 0x18
    CCoffSymROT<T>* pcoff;              // 0x1c the symbol Next fills in
};

// The read-only symbol table of an object file (the COFF symbols as the object reader loaded them).
template<class T> class CCoffSymTabROT : public ICOFFSymTabRO {
    LTCG_ROOTS;
public:
    typedef typename T::SYM SYM;
    virtual long __stdcall QueryInterface(const _GUID&, void**);                // 0x417f40
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                              // 0x417cd0 / 0x417fa0
    virtual long __stdcall CSymbols(unsigned long*);
    virtual long __stdcall GetCOFFSymRO(unsigned long, ICOFFSymRO**);           // 0x417d00
    virtual long __stdcall ISYMNextCOFFSymRO(ICOFFSymRO*, unsigned long*);      // 0x417da0
    virtual long __stdcall EmitCOFFSymbolTable(unsigned char*, unsigned long);  // 0x4180b0
    virtual long __stdcall EnumCOFFSymRO(IEnumCOFFSymRO**);                     // 0x417de0
    static void __stdcall Init(void);                                           // 0x417ec0
    HEAPNEW
private:
    ~CCoffSymTabROT()                                                           // 0x418260 scalar deleting dtor
    {
        pobj->Release();
        pobj = NULL;
        x14 = 0;
        csym = 0;
    }
    SYM* LoadedSymbols(void)
    {
        if (pobj->psymtab == NULL || (pobj->fLoadable && pobj->iLoadState == 1))
            return (SYM*)pobj->PsymtabLoad(0);
        return (SYM*)pobj->psymtab;
    }
    unsigned long cRef;                 // 0x04
    bool fStatic;                       // 0x08
    SYM* psymbols;                      // 0x0c the loaded symbol records
    unsigned long csym;                 // 0x10 symbol records (aux records included)
    unsigned long x14;                  // 0x14
    CObjFileBase* pobj;                 // 0x18
    static CCoffSymROT<T>* _pccoffsymCur;                                       // 0x4b2f98 / 0x4b2fa0
    static CCoffSymROT<T>* _pccoffsymAlt;
};
template<class T> CCoffSymROT<T>* CCoffSymTabROT<T>::_pccoffsymCur;
template<class T> CCoffSymROT<T>* CCoffSymTabROT<T>::_pccoffsymAlt;

// classes of other modules whose methods were folded into ones defined here (only the folded method is declared)
template<class T> class CCoffSymTabRWT { public: virtual long __stdcall ISYMNextCOFFSymRW(ICOFFSymRW*, unsigned long*); };
template<class T> class CEnumSymRWT { public: virtual unsigned long __stdcall Release(void); unsigned long cRef; HEAPNEW };

// @ 0x00417cd0 CCoffSymTabROT<IMAGE_FILE>::Release; @ 0x00417fa0 CCoffSymTabROT<IMAGE_FILE_EX>::Release
template<class T> unsigned long __stdcall CCoffSymTabROT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0 && !fStatic)
        delete this;
    return c;
}
template unsigned long __stdcall CCoffSymTabROT<IMAGE_FILE>::Release(void);

// @ 0x00417d00 CCoffSymTabROT<IMAGE_FILE>::GetCOFFSymRO; @ 0x00417fd0 CCoffSymTabROT<IMAGE_FILE_EX>::GetCOFFSymRO
// a symbol by index: one of the two cached CCoffSymROT objects (or a new one) pointed at the record
template<class T> long __stdcall CCoffSymTabROT<T>::GetCOFFSymRO(unsigned long isym, ICOFFSymRO** ppsym)
{
    *ppsym = NULL;
    psymbols = LoadedSymbols();
    CCoffSymROT<T>* pcoff = _pccoffsymCur;
    if (pcoff->cRef != 0) {
        pcoff = _pccoffsymAlt;
        if (pcoff->cRef != 0)
            pcoff = new CCoffSymROT<T>(false);
    }
    pcoff->cRef = 0;
    pcoff->psym = psymbols + isym;
    pcoff->pobj = pobj;
    *ppsym = pcoff;
    pcoff->cRef++;
    return S_OK;
}
template long __stdcall CCoffSymTabROT<IMAGE_FILE>::GetCOFFSymRO(unsigned long, ICOFFSymRO**);

// @ 0x00417da0 CCoffSymTabROT<IMAGE_FILE>::ISYMNextCOFFSymRO, CCoffSymTabRWT<IMAGE_FILE>::ISYMNextCOFFSymRW
// @ 0x00418070 the IMAGE_FILE_EX pair: the index of the record after this symbol's auxiliary records
template<class T> long __stdcall CCoffSymTabROT<T>::ISYMNextCOFFSymRO(ICOFFSymRO* psymRO, unsigned long* pisymNext)
{
    CCoffSymROT<T>* pcoff = (CCoffSymROT<T>*)psymRO;
    *pisymNext = (unsigned long)(pcoff->psym - (const SYM*)pcoff->pobj->psymtab) + 1 + pcoff->psym->NumberOfAuxSymbols;
    return S_OK;
}
template<class T> long __stdcall CCoffSymTabRWT<T>::ISYMNextCOFFSymRW(ICOFFSymRW* psymRW, unsigned long* pisymNext)
{
    CCoffSymRWT<T>* pcoff = (CCoffSymRWT<T>*)psymRW;
    *pisymNext = (unsigned long)(pcoff->psym - (const typename T::SYM*)pcoff->pobj->psymtab) + 1
                 + pcoff->psym->NumberOfAuxSymbols;
    return S_OK;
}
template long __stdcall CCoffSymTabROT<IMAGE_FILE>::ISYMNextCOFFSymRO(ICOFFSymRO*, unsigned long*);
template long __stdcall CCoffSymTabRWT<IMAGE_FILE>::ISYMNextCOFFSymRW(ICOFFSymRW*, unsigned long*);

// @ 0x00417de0 CCoffSymTabROT<IMAGE_FILE>::EnumCOFFSymRO; @ 0x00418100 CCoffSymTabROT<IMAGE_FILE_EX>::EnumCOFFSymRO
template<class T> long __stdcall CCoffSymTabROT<T>::EnumCOFFSymRO(IEnumCOFFSymRO** ppenum)
{
    *ppenum = NULL;
    psymbols = LoadedSymbols();
    CCoffSymROT<T>* pcoff = _pccoffsymCur;
    if (pcoff->cRef != 0) {
        pcoff = _pccoffsymAlt;
        if (pcoff->cRef != 0)
            pcoff = new CCoffSymROT<T>(false);
    }
    CEnumSymROT<T>* penum = new CEnumSymROT<T>(csym, psymbols, x14, pobj, pcoff);
    penum->AddRef();
    *ppenum = penum;
    return S_OK;
}
template long __stdcall CCoffSymTabROT<IMAGE_FILE>::EnumCOFFSymRO(IEnumCOFFSymRO**);

// @ 0x00417ec0 CCoffSymTabROT<IMAGE_FILE>::Init; @ 0x004181e0 CCoffSymTabROT<IMAGE_FILE_EX>::Init
template<class T> void __stdcall CCoffSymTabROT<T>::Init(void)
{
    _pccoffsymCur = new CCoffSymROT<T>(true);
    _pccoffsymAlt = new CCoffSymROT<T>(true);
}
template void __stdcall CCoffSymTabROT<IMAGE_FILE>::Init(void);

// @ 0x00417f40 CCoffSymTabROT<IMAGE_FILE>::QueryInterface, CCoffSymTabROT<IMAGE_FILE_EX>::QueryInterface
template<class T> long __stdcall CCoffSymTabROT<T>::QueryInterface(const _GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, _GUID_cbdfd0d0_b21f_11d1_a71b_0060083e8c78)) {
        *ppv = (ICOFFSymTabRO*)this;
        if (*ppv != NULL) {
            ((IUnkX*)*ppv)->AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}
template long __stdcall CCoffSymTabROT<IMAGE_FILE>::QueryInterface(const _GUID&, void**);
template long __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::QueryInterface(const _GUID&, void**);

// the IMAGE_FILE_EX instances of the methods above
template unsigned long __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::Release(void);
template long __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::GetCOFFSymRO(unsigned long, ICOFFSymRO**);
template long __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::ISYMNextCOFFSymRO(ICOFFSymRO*, unsigned long*);
template long __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::ISYMNextCOFFSymRW(ICOFFSymRW*, unsigned long*);

// @ 0x004180b0 CCoffSymTabROT<IMAGE_FILE>::EmitCOFFSymbolTable, CCoffSymTabROT<IMAGE_FILE_EX>::EmitCOFFSymbolTable
// copy the object's symbol records out; the buffer must be exactly csym records long
template<class T> long __stdcall CCoffSymTabROT<T>::EmitCOFFSymbolTable(unsigned char* pb, unsigned long cb)
{
    if (pb == NULL || cb != csym * sizeof(SYM))
        return E_INVALIDARG;
    psymbols = (SYM*)pobj->PsymtabLoad(0);
    memcpy(pb, psymbols, csym * sizeof(SYM));
    return S_OK;
}
template long __stdcall CCoffSymTabROT<IMAGE_FILE>::EmitCOFFSymbolTable(unsigned char*, unsigned long);
template long __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::EmitCOFFSymbolTable(unsigned char*, unsigned long);

template long __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::EnumCOFFSymRO(IEnumCOFFSymRO**);
template void __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::Init(void);

// @ 0x004182c0 CEnumSymROT<IMAGE_FILE>::QueryInterface, CEnumSymROT<IMAGE_FILE_EX>::QueryInterface
template<class T> long __stdcall CEnumSymROT<T>::QueryInterface(const _GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, _GUID_33640ad0_b2c6_11d1_a71b_0060083e8c78)) {
        *ppv = (IEnumCOFFSymRO*)this;
        if (*ppv != NULL) {
            ((IUnkX*)*ppv)->AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}
template long __stdcall CEnumSymROT<IMAGE_FILE>::QueryInterface(const _GUID&, void**);
template long __stdcall CEnumSymROT<IMAGE_FILE_EX>::QueryInterface(const _GUID&, void**);

// @ 0x00418320 CEnumSymROT/CEnumSymRWT<IMAGE_FILE/IMAGE_FILE_EX>::Release, CLinkNotify::Release, CMetaError::Release
template<class T> unsigned long __stdcall CEnumSymROT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}
template<class T> unsigned long __stdcall CEnumSymRWT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}
unsigned long __stdcall CLinkNotify::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}
unsigned long __stdcall CMetaError::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}
template unsigned long __stdcall CEnumSymROT<IMAGE_FILE>::Release(void);
template unsigned long __stdcall CEnumSymROT<IMAGE_FILE_EX>::Release(void);
template unsigned long __stdcall CEnumSymRWT<IMAGE_FILE>::Release(void);
template unsigned long __stdcall CEnumSymRWT<IMAGE_FILE_EX>::Release(void);
