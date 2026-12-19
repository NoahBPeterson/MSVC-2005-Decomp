// cenumpubs.obj (link.exe 0x418d30-0x4199fb): CEnumPubsT<IMAGE_FILE / IMAGE_FILE_EX>, the enumerator of an object
// file's public symbols (the external and weak-external records of its COFF symbol table) that hands out CPubSymT
// objects (IPublicSym): the public-symbol count and index list, the section -> COMDAT-symbol mapping, the symbol type,
// and the PvAlloc<T> instances the module uses. First draft, status: cenumpubs.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#pragma warning(disable: 4201)

struct _IMAGE_SYMBOL_EX {               // the /bigobj symbol record (20 bytes)
    union {
        BYTE ShortName[8];
        struct { DWORD Short; DWORD Long; } Name;
        DWORD LongName[2];
    } N;
    DWORD Value;                        // 0x08
    LONG SectionNumber;                 // 0x0c
    WORD Type;                          // 0x10
    BYTE StorageClass;                  // 0x12
    BYTE NumberOfAuxSymbols;            // 0x13
};
class IMAGE_FILE { public: typedef _IMAGE_SYMBOL SYM; };
class IMAGE_FILE_EX { public: typedef _IMAGE_SYMBOL_EX SYM; };

struct IUnkX {
    virtual long __stdcall QueryInterface(const _GUID&, void**) = 0;            // 0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                           // 0x04
    virtual unsigned long __stdcall Release(void) = 0;                          // 0x08
};
struct ILinkDataRO : IUnkX {
    virtual long __stdcall GetDataPointer(unsigned char** ppb, int* pcb) = 0;   // 0x0c
};
enum __MIDL___MIDL_itf_objint_0000_0001 {      // the kind of a public symbol (objint.idl)
    PSYMT_0, PSYMT_1, PSYMT_2, PSYMT_3, PSYMT_4, PSYMT_5, PSYMT_6, PSYMT_7
};
struct IPublicSym : IUnkX {
    virtual long __stdcall FComdat(int* pf, unsigned char* pb) = 0;             // 0x0c
    virtual long __stdcall ISym(unsigned __int64* pisym) = 0;
    virtual long __stdcall TkFile(unsigned __int64* ptk) = 0;
    virtual long __stdcall SzName(ILinkDataRO** pp) = 0;
    virtual long __stdcall SymType(__MIDL___MIDL_itf_objint_0000_0001* pst) = 0;
    virtual long __stdcall SzNameDefaultSym(ILinkDataRO** pp) = 0;
};
struct IEnumPublicSym : IUnkX {
    virtual long __stdcall Next(unsigned long, IPublicSym**, unsigned long*) = 0;   // 0x0c
    virtual long __stdcall Skip(unsigned long) = 0;
    virtual long __stdcall Reset(void) = 0;
    virtual long __stdcall Clone(IEnumPublicSym**) = 0;
};

extern "C" const GUID IID_IUnknown;                                             // 0x4016dc
extern "C" extern const GUID _GUID_3bfa6690_9113_11d1_a712_0060083e8c78 =       // 0x403580 (IEnumPublicSym)
    { 0x3bfa6690, 0x9113, 0x11d1, { 0xa7, 0x12, 0x00, 0x60, 0x08, 0x3e, 0x8c, 0x78 } };

// A COM smart pointer (the destructor releases): gives PsymtForPImgSym its exception frame.
template<class I> class COMRefPtr {
public:
    COMRefPtr() : p(NULL) { }
    ~COMRefPtr() { if (p != NULL) p->Release(); }
    I** operator&() { return &p; }
    I* operator->() { return p; }
private:
    I* p;
};

// The object file behind the symbols (objfile.obj): two interfaces, IObjFile2 at +0 and ICOFFObj at +4.
struct ICOFFObjX {                      // the COFF view, slots by vtable offset
    virtual long __stdcall QueryInterface(const _GUID&, void**) = 0;            // 0x00
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall s3(void) = 0;
    virtual long __stdcall CSections(unsigned long* pc) = 0;                    // 0x10
    virtual long __stdcall s5(void) = 0; virtual long __stdcall s6(void) = 0; virtual long __stdcall s7(void) = 0;
    virtual long __stdcall s8(void) = 0; virtual long __stdcall s9(void) = 0; virtual long __stdcall s10(void) = 0;
    virtual long __stdcall s11(void) = 0;
    virtual long __stdcall GetStringTable(ILinkDataRO** pp) = 0;                // 0x30
};
struct IObjFile2X {
    virtual long __stdcall QueryInterface(const _GUID&, void**) = 0;            // 0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                           // 0x04
    virtual unsigned long __stdcall Release(void) = 0;                          // 0x08
    virtual void s3(void); virtual void s4(void); virtual void s5(void); virtual void s6(void); virtual void s7(void);
    virtual void s8(void); virtual void s9(void); virtual void s10(void); virtual void s11(void); virtual void s12(void);
    virtual void s13(void); virtual void s14(void); virtual void s15(void);
    virtual bool FComdatSection(int isec);                                      // 0x40
};
struct MOD {
    void __cdecl Fatal(unsigned int msg, ...) const;                            // 0x47f230
};
class CObjFileBase : public IObjFile2X, public ICOFFObjX {
    LTCG_ROOTS;
public:
    char _pad08[0x18 - 8];
    MOD* pmod;                          // 0x18
protected:
    wchar_t* SzComNameObj(void);                                                // 0x480fc0
    template<class T> friend class CEnumPubsT;
};
unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool fDemangle);   // 0x430bc0
extern char ShortName[9];               // 0x4a5f08 an 8-byte symbol name copied here, NUL terminated
template<class S> const char* __stdcall SzSym(const S* psym, const char* szStrTab, char* const szBuf);   // 0x416cc0

template<class T> class CEnumPubsT;

// one public symbol (cpubsym.obj); only the constructor the enumerator inlines
template<class T> class CPubSymT : public IPublicSym {
public:
    typedef typename T::SYM SYM;
    CPubSymT(CEnumPubsT<T>* penumNew, const SYM* psymNew, __MIDL___MIDL_itf_objint_0000_0001 stNew, bool fComdatNew,
             unsigned char bSelNew, unsigned long ulAuxNew)
        : cRef(0), ulAux(ulAuxNew), penum(penumNew), psym(psymNew), st(stNew), bSel(bSelNew), fComdat(fComdatNew) { }
    virtual long __stdcall QueryInterface(const _GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall FComdat(int* pf, unsigned char* pb);
    virtual long __stdcall ISym(unsigned __int64* pisym);
    virtual long __stdcall TkFile(unsigned __int64* ptk);
    virtual long __stdcall SzName(ILinkDataRO** pp);
    virtual long __stdcall SymType(__MIDL___MIDL_itf_objint_0000_0001* pst);
    virtual long __stdcall SzNameDefaultSym(ILinkDataRO** pp);
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    unsigned long cRef;                 // 0x04
    unsigned long ulAux;                // 0x08
    CEnumPubsT<T>* penum;               // 0x0c
    const SYM* psym;                    // 0x10
    __MIDL___MIDL_itf_objint_0000_0001 st;   // 0x14
    unsigned char bSel;                 // 0x18 the COMDAT selection
    bool fComdat;                       // 0x19
};

struct ISECSYM { unsigned long isymFirst, isymSecond; };    // the (up to two) records of a section: its name and its COMDAT symbol

// The enumerator of an object's public symbols. The object (pobj) is created and FInit'ed elsewhere.
template<class T> class CEnumPubsT : public IEnumPublicSym {
    LTCG_ROOTS;
public:
    typedef typename T::SYM SYM;
    virtual long __stdcall QueryInterface(const _GUID&, void**);                // 0x418d30
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                              // 0x418d90 / 0x418db0
    virtual long __stdcall Next(unsigned long, IPublicSym**, unsigned long*);   // 0x418e80 / 0x419420
    virtual long __stdcall Skip(unsigned long);                                 // 0x419540
    virtual long __stdcall Reset(void);                                         // 0x418dd0
    virtual long __stdcall Clone(IEnumPublicSym**);
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    static void operator delete(void* pv) { HeapFree(Heap::hheap, 0, pv); }
private:
    ~CEnumPubsT();                                                              // 0x418de0 scalar deleting dtor
    unsigned long CPublicSymbols(void);                                         // 0x418fa0 regs: ebx=this
    bool FBuildIsecToIsymMapping(void);                                         // 0x419010 regs: esi=this
    bool FComdat(unsigned long isym, unsigned char* pbSel);                     // 0x4190d0 regs: eax=isym esi=this
    bool FInit(void);                                                           // 0x4191a0 regs: eax=this
    __MIDL___MIDL_itf_objint_0000_0001 PsymtForPImgSym(SYM* psym, unsigned long* pulAux);   // 0x419200 regs: ecx edi
    const char* SzSymForIsym(unsigned long isym, char* const szBuf);            // 0x4193d0 regs: eax=isym ecx=this
    unsigned long cRef;                 // 0x04
    unsigned long cpub;                 // 0x08 public symbols
    SYM* psymtab;                       // 0x0c the symbol records
    unsigned char* pbStrTab;            // 0x10 the string table
    ISECSYM* rgisecisym;                // 0x14 per section: its first two symbol indexes
    CObjFileBase* pobj;                 // 0x18
    unsigned long* rgisymPub;           // 0x1c indexes of the public symbols
    unsigned long ipubCur;              // 0x20 next public to return
    unsigned long csym;                 // 0x24 symbol records (aux included)
    unsigned long isymCur;              // 0x28
};

// PvAlloc<T>: HeapAlloc c elements or die (0x4199f0)
template<class U> U* __stdcall PvAlloc(unsigned int c);

// the section number of a symbol record as an int (reserved values 0xff00-0xffff sign-extend)
static inline int IsecOf(const _IMAGE_SYMBOL* psym)
{
    short isec = psym->SectionNumber;
    if ((unsigned short)isec > 0xfeff)
        return isec;
    return (unsigned short)isec;
}
static inline int IsecOf(const _IMAGE_SYMBOL_EX* psym) { return psym->SectionNumber; }

// @ 0x00418d30 CEnumPubsT<IMAGE_FILE>::QueryInterface, CEnumPubsT<IMAGE_FILE_EX>::QueryInterface
template<class T> long __stdcall CEnumPubsT<T>::QueryInterface(const _GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, _GUID_3bfa6690_9113_11d1_a712_0060083e8c78)) {
        *ppv = (IEnumPublicSym*)this;
        if (*ppv != NULL) {
            ((IUnkX*)*ppv)->AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}
template long __stdcall CEnumPubsT<IMAGE_FILE>::QueryInterface(const _GUID&, void**);
template long __stdcall CEnumPubsT<IMAGE_FILE_EX>::QueryInterface(const _GUID&, void**);

// @ 0x00418d90 CEnumPubsT<IMAGE_FILE>::Release; @ 0x00418db0 CEnumPubsT<IMAGE_FILE_EX>::Release
template<class T> unsigned long __stdcall CEnumPubsT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}
template unsigned long __stdcall CEnumPubsT<IMAGE_FILE>::Release(void);
template unsigned long __stdcall CEnumPubsT<IMAGE_FILE_EX>::Release(void);

// @ 0x00418dd0 CEnumPubsT<IMAGE_FILE>::Reset, CEnumPubsT<IMAGE_FILE_EX>::Reset
template<class T> long __stdcall CEnumPubsT<T>::Reset(void)
{
    isymCur = 0;
    return S_OK;
}
template long __stdcall CEnumPubsT<IMAGE_FILE>::Reset(void);
template long __stdcall CEnumPubsT<IMAGE_FILE_EX>::Reset(void);

// @ 0x00418de0 CEnumPubsT<IMAGE_FILE>::`scalar deleting destructor'; @ 0x00418e30 the IMAGE_FILE_EX one
template<class T> CEnumPubsT<T>::~CEnumPubsT()
{
    pobj->IObjFile2X::Release();
    if (rgisecisym != NULL)
        HeapFree(Heap::hheap, 0, rgisecisym);
    if (rgisymPub != NULL)
        HeapFree(Heap::hheap, 0, rgisymPub);
}

// @ 0x00418e80 CEnumPubsT<IMAGE_FILE>::Next; @ 0x00419420 CEnumPubsT<IMAGE_FILE_EX>::Next
// hand out up to celt of the remaining public symbols as new CPubSymT objects
template<class T> long __stdcall CEnumPubsT<T>::Next(unsigned long celt, IPublicSym** rgpsym, unsigned long* pceltFetched)
{
    unsigned long c = cpub - ipubCur;
    if (celt < c)
        c = celt;
    *pceltFetched = c;
    if (c == 0) {
        *pceltFetched = 1;
        *rgpsym = NULL;
    } else {
        for (unsigned long i = 0; i < c; i++) {
            unsigned long isym = rgisymPub[ipubCur + i];
            SYM* psym = psymtab + isym;
            unsigned char bSel = 0;
            bool fComdat = FComdat(isym, &bSel);
            unsigned long ulAux;
            __MIDL___MIDL_itf_objint_0000_0001 st = PsymtForPImgSym(psym, &ulAux);
            rgpsym[i] = new CPubSymT<T>(this, psym, st, fComdat, bSel, ulAux);
            AddRef();
            rgpsym[i]->AddRef();
        }
        ipubCur += *pceltFetched;
    }
    if (*pceltFetched == celt && *rgpsym != NULL)
        return S_OK;
    return S_FALSE;
}
template long __stdcall CEnumPubsT<IMAGE_FILE>::Next(unsigned long, IPublicSym**, unsigned long*);
template long __stdcall CEnumPubsT<IMAGE_FILE_EX>::Next(unsigned long, IPublicSym**, unsigned long*);

// @ 0x00418fa0 CEnumPubsT<IMAGE_FILE>::CPublicSymbols; @ 0x00419580 the IMAGE_FILE_EX one
// count the external and weak-external records; with rgisymPub allocated, record their indexes
template<class T> unsigned long CEnumPubsT<T>::CPublicSymbols(void)
{
    if (csym == 0)
        return 0;
    const SYM* psym = psymtab;
    const SYM* psymEnd = psymtab + csym;
    unsigned long c = 0;
    for (; psym < psymEnd; psym += 1 + psym->NumberOfAuxSymbols) {
        if (psym->StorageClass == IMAGE_SYM_CLASS_EXTERNAL || psym->StorageClass == IMAGE_SYM_CLASS_WEAK_EXTERNAL) {
            if (rgisymPub != NULL)
                rgisymPub[c] = (unsigned long)(psym - psymtab);
            c++;
        }
    }
    return c;
}

// @ 0x00419010 CEnumPubsT<IMAGE_FILE>::FBuildIsecToIsymMapping; @ 0x004195f0 the IMAGE_FILE_EX one
// for every section the first two symbol records that belong to it (its name record and its COMDAT symbol)
template<class T> bool CEnumPubsT<T>::FBuildIsecToIsymMapping(void)
{
    unsigned long csec;
    ((ICOFFObjX*)pobj)->CSections(&csec);
    if (csec > 0x1fffffff)
        Fatal(NULL, LNK_OUTOFMEMORY);
    void* pv = HeapAlloc(Heap::hheap, 0, csec * sizeof(ISECSYM));
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    rgisecisym = (ISECSYM*)pv;
    for (unsigned long i = 0; i < csec; i++) {
        rgisecisym[i].isymFirst = (unsigned long)-1;
        rgisecisym[i].isymSecond = (unsigned long)-1;
    }
    const SYM* psym = psymtab;
    for (unsigned long isym = 0; isym < csym; ) {
        int isec = IsecOf(psym);
        if (isec > 0) {
            if (rgisecisym[isec - 1].isymFirst == (unsigned long)-1)
                rgisecisym[isec - 1].isymFirst = isym;
            else if (rgisecisym[isec - 1].isymSecond == (unsigned long)-1)
                rgisecisym[isec - 1].isymSecond = isym;
        }
        isym += psym->NumberOfAuxSymbols + 1;
        psym += psym->NumberOfAuxSymbols + 1;
    }
    return true;
}

// @ 0x004190d0 CEnumPubsT<IMAGE_FILE>::FComdat; @ 0x004196b0 the IMAGE_FILE_EX one
// is the symbol a COMDAT section's name record? then *pbSel is the section's selection byte (from its aux record)
template<class T> bool CEnumPubsT<T>::FComdat(unsigned long isym, unsigned char* pbSel)
{
    const SYM* psym = psymtab + isym;
    int isec = IsecOf(psym);
    if (isec > 0) {
        if (!pobj->FComdatSection(isec))
            return false;
        unsigned long isymFirst = rgisecisym[isec - 1].isymFirst;
        unsigned long isymSecond = rgisecisym[isec - 1].isymSecond;
        if (isymFirst == (unsigned long)-1 || isymSecond == (unsigned long)-1
            || psymtab[isymFirst].StorageClass != IMAGE_SYM_CLASS_STATIC)
            Fatal(pobj->SzComNameObj(), 0x477, isec);
        psym = &psymtab[isymFirst];
        if (psym->NumberOfAuxSymbols == 0)
            Fatal(pobj->SzComNameObj(), 0x48a, isec);
        unsigned char cls = psymtab[isymSecond].StorageClass;
        if (cls != IMAGE_SYM_CLASS_STATIC && cls != IMAGE_SYM_CLASS_EXTERNAL)
            Fatal(pobj->SzComNameObj(), 0x477, isec);
    } else if (!(isec == -1 && psym->NumberOfAuxSymbols != 0)) {
        return false;
    }
    *pbSel = ((unsigned char*)(psym + 1))[14];     // IMAGE_AUX_SYMBOL.Section.Selection
    return true;
}

// @ 0x004191a0 CEnumPubsT<IMAGE_FILE>::FInit; @ 0x00419780 the IMAGE_FILE_EX one
template<class T> bool CEnumPubsT<T>::FInit(void)
{
    cpub = CPublicSymbols();
    ipubCur = 0;
    if (cpub == 0) {
        rgisymPub = NULL;
        return true;
    }
    rgisymPub = PvAlloc<unsigned long>(cpub);
    CPublicSymbols();
    return FBuildIsecToIsymMapping();
}

// @ 0x00419200 CEnumPubsT<IMAGE_FILE>::PsymtForPImgSym; @ 0x004197e0 the IMAGE_FILE_EX one
// the kind of a public symbol; for a weak external with one aux record the record's tag index goes to *pulAux
template<class T> __MIDL___MIDL_itf_objint_0000_0001 CEnumPubsT<T>::PsymtForPImgSym(SYM* psym, unsigned long* pulAux)
{
    if (pulAux != NULL)
        *pulAux = (unsigned long)-1;
    int isec = IsecOf(psym);
    if (isec > 0)
        return PSYMT_2;
    if (isec != 0)
        return (isec == -1) ? PSYMT_3 : PSYMT_0;
    if (psym->Value != 0)
        return PSYMT_4;
    if (psym->StorageClass != IMAGE_SYM_CLASS_WEAK_EXTERNAL)
        return PSYMT_1;
    if (psym->NumberOfAuxSymbols == 1) {
        const IMAGE_AUX_SYMBOL* paux = (const IMAGE_AUX_SYMBOL*)(psym + 1);
        if (pulAux != NULL)
            *pulAux = paux->Sym.TagIndex;
        switch (paux->Sym.Misc.TotalSize | (paux->Sym.Misc.LnSz.Size << 16)) {
        case 1: return PSYMT_6;
        case 2: return PSYMT_7;
        case 3: return PSYMT_5;
        }
    }
    COMRefPtr<ILinkDataRO> pldStrTab;
    unsigned char* pbStrTab = NULL;
    int cbStrTab = 0;
    long hr = ((ICOFFObjX*)pobj)->GetStringTable(&pldStrTab);
    if (hr >= 0)
        hr = pldStrTab->GetDataPointer(&pbStrTab, &cbStrTab);
    if (hr < 0)
        Fatal(pobj->SzComNameObj(), LNK_INTERNALERR, hr);
    pobj->pmod->Fatal(0x469, SzOutputSymbolName(SzSym<SYM>(psym, (const char*)pbStrTab, ShortName), true));
    return PSYMT_0;
}

// @ 0x004193d0 CEnumPubsT<IMAGE_FILE>::SzSymForIsym; @ 0x004199a0 the IMAGE_FILE_EX one
// the name of symbol isym (every caller passes the global ShortName as the buffer)
template<class T> const char* CEnumPubsT<T>::SzSymForIsym(unsigned long isym, char* const szBuf)
{
    if (isym != (unsigned long)-1 && isym < csym)
        return SzSym<SYM>(psymtab + isym, (const char*)pbStrTab, szBuf);
    return NULL;
}

// @ 0x00419540 CEnumPubsT<IMAGE_FILE>::Skip, CEnumPubsT<IMAGE_FILE_EX>::Skip
template<class T> long __stdcall CEnumPubsT<T>::Skip(unsigned long celt)
{
    if (celt <= cpub - ipubCur) {
        ipubCur += celt;
        return S_OK;
    }
    ipubCur = cpub;
    isymCur = csym;
    return S_FALSE;
}
template long __stdcall CEnumPubsT<IMAGE_FILE>::Skip(unsigned long);
template long __stdcall CEnumPubsT<IMAGE_FILE_EX>::Skip(unsigned long);

// @ 0x004199f0 PvAlloc<unsigned long>, PvAlloc<char *>
template<class U> U* __stdcall PvAlloc(unsigned int c)
{
    if (c <= 0x3ffffffe) {
        void* pv = HeapAlloc(Heap::hheap, 0, c * sizeof(U));
        if (pv != NULL)
            return (U*)pv;
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}
template unsigned long* __stdcall PvAlloc<unsigned long>(unsigned int);
template char** __stdcall PvAlloc<char*>(unsigned int);

// the private helpers are only called from other modules (FInit) or from each other: instantiate them
template unsigned long CEnumPubsT<IMAGE_FILE>::CPublicSymbols(void);
template unsigned long CEnumPubsT<IMAGE_FILE_EX>::CPublicSymbols(void);
template bool CEnumPubsT<IMAGE_FILE>::FBuildIsecToIsymMapping(void);
template bool CEnumPubsT<IMAGE_FILE_EX>::FBuildIsecToIsymMapping(void);
template bool CEnumPubsT<IMAGE_FILE>::FInit(void);
template bool CEnumPubsT<IMAGE_FILE_EX>::FInit(void);
template const char* CEnumPubsT<IMAGE_FILE>::SzSymForIsym(unsigned long, char* const);
template const char* CEnumPubsT<IMAGE_FILE_EX>::SzSymForIsym(unsigned long, char* const);
