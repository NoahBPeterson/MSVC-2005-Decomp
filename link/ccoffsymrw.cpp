// ccoffsymrw.obj (link.exe 0x417470-0x417cc3): the writable COFF symbol, CCoffSymRWT<IMAGE_FILE / IMAGE_FILE_EX>
// (SetISection/SetType/SetValue, its own SzFile/SzName/EnumAuxSym/Init) and the accessors CCoffSymROT and CCoffSymRWT
// share (ISection, ISym, StorageClass, Type, Value, Release). First draft, status: ccoffsymrw.md.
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
extern "C" extern const GUID _GUID_b966f266_47c9_42ee_bf73_e8b006231883 =       // 0x4033f8 (ICOFFSymRW)
    { 0xb966f266, 0x47c9, 0x42ee, { 0xbf, 0x73, 0xe8, 0xb0, 0x06, 0x23, 0x18, 0x83 } };
extern "C" extern const GUID _GUID_cbdfd0d1_b21f_11d1_a71b_0060083e8c78;   // ccoffsymro.obj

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
// the same, writable (CLinkDataRW), and the other COM classes whose AddRef the linker folded into one body
#define STUB_COM(cls) class cls { public: virtual unsigned long __stdcall AddRef(void); unsigned long cRef; }
STUB_COM(CLinkDataRW);
STUB_COM(CCoffContrib);
STUB_COM(CCoffEnumSections);
STUB_COM(CLinkNotify);
STUB_COM(CMetaError);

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

#define HEAPNEW static void* operator new(size_t cb) { return PvAllocInl(cb); } \
                static void operator delete(void* pv) { HeapFree(Heap::hheap, 0, pv); }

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


// SzSym (ccoffsymro.obj, 0x416cc0)
template<class S> const char* __stdcall SzSym(const S* psym, const char* szStrTab, char* const szBuf);

// the section number of a symbol record as an int (the 16-bit field of IMAGE_SYMBOL sign-extends the reserved values
// 0xff00-0xffff: absolute, debug, ...)
static inline int IsecOf(const _IMAGE_SYMBOL* psym)
{
    short isec = psym->SectionNumber;
    if ((unsigned short)isec > 0xfeff)
        return isec;
    return (unsigned short)isec;
}
static inline int IsecOf(const _IMAGE_SYMBOL_EX* psym) { return psym->SectionNumber; }

// @ 0x00417470 CCoffSymROT<IMAGE_FILE>::ISection, CCoffSymRWT<IMAGE_FILE>::ISection
template<class T> long __stdcall CCoffSymROT<T>::ISection(int* pisec)
{
    *pisec = IsecOf(psym);
    return S_OK;
}
template<class T> long __stdcall CCoffSymRWT<T>::ISection(int* pisec)
{
    *pisec = IsecOf(psym);
    return S_OK;
}
template long __stdcall CCoffSymROT<IMAGE_FILE>::ISection(int*);
template long __stdcall CCoffSymRWT<IMAGE_FILE>::ISection(int*);

// @ 0x004174a0 CCoffSymROT<IMAGE_FILE>::ISym, CCoffSymRWT<IMAGE_FILE>::ISym; @ 0x00417920 the IMAGE_FILE_EX pair
// the index of the symbol in the object's symbol table
template<class T> long __stdcall CCoffSymROT<T>::ISym(unsigned long* pisym)
{
    *pisym = (unsigned long)(psym - (const SYM*)pobj->psymtab);
    return S_OK;
}
template<class T> long __stdcall CCoffSymRWT<T>::ISym(unsigned long* pisym)
{
    *pisym = (unsigned long)(psym - (const SYM*)pobj->psymtab);
    return S_OK;
}
template long __stdcall CCoffSymROT<IMAGE_FILE>::ISym(unsigned long*);
template long __stdcall CCoffSymRWT<IMAGE_FILE>::ISym(unsigned long*);

// @ 0x004174d0 CCoffSymROT<IMAGE_FILE>::StorageClass, CCoffSymRWT<IMAGE_FILE>::StorageClass; @ 0x00417950 the EX pair
template<class T> long __stdcall CCoffSymROT<T>::StorageClass(unsigned char* pcls)
{
    *pcls = psym->StorageClass;
    return S_OK;
}
template<class T> long __stdcall CCoffSymRWT<T>::StorageClass(unsigned char* pcls)
{
    *pcls = psym->StorageClass;
    return S_OK;
}
template long __stdcall CCoffSymROT<IMAGE_FILE>::StorageClass(unsigned char*);
template long __stdcall CCoffSymRWT<IMAGE_FILE>::StorageClass(unsigned char*);

// @ 0x004174f0 CCoffSymRWT<IMAGE_FILE>::SzFile; @ 0x00417970 CCoffSymRWT<IMAGE_FILE_EX>::SzFile
template<class T> long __stdcall CCoffSymRWT<T>::SzFile(ILinkDataRO** ppld)
{
    static char s_rgch[0x104];
    *ppld = NULL;
    if (psym->StorageClass != IMAGE_SYM_CLASS_FILE || psym->NumberOfAuxSymbols == 0)
        return E_FAIL;
    unsigned short cb = (unsigned short)(psym->NumberOfAuxSymbols * sizeof(SYM));
    CLinkDataRO* pld = new CLinkDataRO(false);
    *ppld = pld;
    bool fStaticBuf = cb < sizeof(s_rgch);
    unsigned char* pb;
    if (fStaticBuf)
        pb = (unsigned char*)s_rgch;
    else
        pb = (unsigned char*)pld->malloc(cb + 1);
    memcpy(pb, psym + 1, cb);
    pb[cb] = 0;
    pld->Init(pb, cb, false, fStaticBuf);
    (*ppld)->AddRef();
    return S_OK;
}
template long __stdcall CCoffSymRWT<IMAGE_FILE>::SzFile(ILinkDataRO**);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::SzFile(ILinkDataRO**);

// @ 0x004175d0 CCoffSymRWT<IMAGE_FILE>::SzName; @ 0x00417a50 CCoffSymRWT<IMAGE_FILE_EX>::SzName
template<class T> long __stdcall CCoffSymRWT<T>::SzName(ILinkDataRO** ppld)
{
    *ppld = NULL;
    CLinkDataRO* pld = _pldSymName;
    if (pld->cRef != 0) {
        pld = _pldSymNameAlt;
        if (pld->cRef != 0)
            pld = new CLinkDataRO(false);
    }
    if (pld->pb != NULL && !pld->fNoFree) {
        HeapFree(Heap::hheap, 0, pld->pb);
        pld->pb = NULL;
        pld->cb = 0;
    }
    if (pobj->pbStrTab == NULL)
        pobj->LoadStringTable();
    const char* sz = SzSym<SYM>(psym, (const char*)pobj->pbStrTab, szBuf);
    pld->Init((unsigned char*)sz, strlen(sz) + 1, false, true);
    pld->AddRef();
    *ppld = pld;
    return S_OK;
}
template long __stdcall CCoffSymRWT<IMAGE_FILE>::SzName(ILinkDataRO**);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::SzName(ILinkDataRO**);

// @ 0x004176c0 CCoffSymROT<IMAGE_FILE>::Type, CCoffSymRWT<IMAGE_FILE>::Type
template<class T> long __stdcall CCoffSymROT<T>::Type(unsigned short* pw)
{
    *pw = psym->Type;
    return S_OK;
}
template<class T> long __stdcall CCoffSymRWT<T>::Type(unsigned short* pw)
{
    *pw = psym->Type;
    return S_OK;
}
template long __stdcall CCoffSymROT<IMAGE_FILE>::Type(unsigned short*);
template long __stdcall CCoffSymRWT<IMAGE_FILE>::Type(unsigned short*);

// @ 0x004176e0 CCoffSymRWT<IMAGE_FILE>::EnumAuxSym; @ 0x00417b60 CCoffSymRWT<IMAGE_FILE_EX>::EnumAuxSym
template<class T> long __stdcall CCoffSymRWT<T>::EnumAuxSym(IEnumAuxSym** ppenum)
{
    *ppenum = NULL;
    CEnumAuxSymsT<T>* penum = _pEnumAuxCur;
    if (penum->cRef != 0) {
        penum = _pEnumAuxAlt;
        if (penum->cRef != 0)
            return E_OUTOFMEMORY;
    }
    if (penum == NULL)
        return E_OUTOFMEMORY;
    penum->cRef = 0;
    penum->isym = 0;
    penum->psym = psym;
    penum->AddRef();
    *ppenum = penum;
    return S_OK;
}
template long __stdcall CCoffSymRWT<IMAGE_FILE>::EnumAuxSym(IEnumAuxSym**);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::EnumAuxSym(IEnumAuxSym**);

// @ 0x00417730 CCoffSymRWT<IMAGE_FILE>::SetISection; @ 0x00417bb0 CCoffSymRWT<IMAGE_FILE_EX>::SetISection
template<class T> long __stdcall CCoffSymRWT<T>::SetISection(int isec)
{
    psym->SectionNumber = (short)isec;
    return S_OK;
}
template long __stdcall CCoffSymRWT<IMAGE_FILE>::SetISection(int);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::SetISection(int);

// @ 0x00417750 CCoffSymRWT<IMAGE_FILE>::SetType; @ 0x00417bd0 CCoffSymRWT<IMAGE_FILE_EX>::SetType
template<class T> long __stdcall CCoffSymRWT<T>::SetType(unsigned short wType)
{
    psym->Type = wType;
    return S_OK;
}
template long __stdcall CCoffSymRWT<IMAGE_FILE>::SetType(unsigned short);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::SetType(unsigned short);

// @ 0x00417770 CCoffSymRWT<IMAGE_FILE>::SetValue, CCoffSymRWT<IMAGE_FILE_EX>::SetValue
template<class T> long __stdcall CCoffSymRWT<T>::SetValue(unsigned long ulValue)
{
    psym->Value = ulValue;
    return S_OK;
}
template long __stdcall CCoffSymRWT<IMAGE_FILE>::SetValue(unsigned long);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::SetValue(unsigned long);

// @ 0x00417790 CCoffSymRWT<IMAGE_FILE>::Init; @ 0x00417bf0 CCoffSymRWT<IMAGE_FILE_EX>::Init
template<class T> void __stdcall CCoffSymRWT<T>::Init(void)
{
    _pldSymName = new CLinkDataRO(true);
    _pldSymNameAlt = new CLinkDataRO(true);
    _pEnumAuxCur = new CEnumAuxSymsT<T>(true);
    _pEnumAuxAlt = new CEnumAuxSymsT<T>(true);
}
template void __stdcall CCoffSymRWT<IMAGE_FILE>::Init(void);
template void __stdcall CCoffSymRWT<IMAGE_FILE_EX>::Init(void);

// @ 0x00417870 CCoffSymRWT<IMAGE_FILE>::QueryInterface, CCoffSymRWT<IMAGE_FILE_EX>::QueryInterface
template<class T> long __stdcall CCoffSymRWT<T>::QueryInterface(const _GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, _GUID_b966f266_47c9_42ee_bf73_e8b006231883)) {
        *ppv = (ICOFFSymRW*)this;
        if (*ppv != NULL) {
            ((IUnkX*)*ppv)->AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}
template long __stdcall CCoffSymRWT<IMAGE_FILE>::QueryInterface(const _GUID&, void**);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::QueryInterface(const _GUID&, void**);

// @ 0x004178d0 CCoffSymROT<F/EX>::Release, CCoffSymRWT<F/EX>::Release
template<class T> unsigned long __stdcall CCoffSymROT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0 && !fStatic)
        delete this;
    return c;
}
template<class T> unsigned long __stdcall CCoffSymRWT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0 && !fStatic)
        delete this;
    return c;
}
template unsigned long __stdcall CCoffSymROT<IMAGE_FILE>::Release(void);
template unsigned long __stdcall CCoffSymROT<IMAGE_FILE_EX>::Release(void);
template unsigned long __stdcall CCoffSymRWT<IMAGE_FILE>::Release(void);
template unsigned long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::Release(void);

// @ 0x00417900 CCoffSymROT<IMAGE_FILE_EX>::CAuxSym, CCoffSymRWT<IMAGE_FILE_EX>::CAuxSym
template<class T> long __stdcall CCoffSymROT<T>::CAuxSym(unsigned char* pc)
{
    *pc = psym->NumberOfAuxSymbols;
    return S_OK;
}
template<class T> long __stdcall CCoffSymRWT<T>::CAuxSym(unsigned char* pc)
{
    *pc = psym->NumberOfAuxSymbols;
    return S_OK;
}
template long __stdcall CCoffSymROT<IMAGE_FILE_EX>::CAuxSym(unsigned char*);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::CAuxSym(unsigned char*);

// the EX pairs of ISym and StorageClass (0x00417920, 0x00417950)
template long __stdcall CCoffSymROT<IMAGE_FILE_EX>::ISym(unsigned long*);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::ISym(unsigned long*);
template long __stdcall CCoffSymROT<IMAGE_FILE_EX>::StorageClass(unsigned char*);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::StorageClass(unsigned char*);

// @ 0x00417b40 CCoffSymROT/CCoffSymRWT<IMAGE_FILE/IMAGE_FILE_EX>::Value
template<class T> long __stdcall CCoffSymROT<T>::Value(unsigned long* pul)
{
    *pul = psym->Value;
    return S_OK;
}
template<class T> long __stdcall CCoffSymRWT<T>::Value(unsigned long* pul)
{
    *pul = psym->Value;
    return S_OK;
}
template long __stdcall CCoffSymROT<IMAGE_FILE>::Value(unsigned long*);
template long __stdcall CCoffSymROT<IMAGE_FILE_EX>::Value(unsigned long*);
template long __stdcall CCoffSymRWT<IMAGE_FILE>::Value(unsigned long*);
template long __stdcall CCoffSymRWT<IMAGE_FILE_EX>::Value(unsigned long*);
