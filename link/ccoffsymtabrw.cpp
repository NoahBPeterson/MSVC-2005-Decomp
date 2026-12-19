// ccoffsymtabrw.obj (link.exe 0x418350-0x418913): CCoffSymTabRWT<IMAGE_FILE / IMAGE_FILE_EX>, the writable COFF symbol
// table view of an object file (ICOFFSymTabRW), its symbol enumerator CEnumSymRWT and the two recycled CCoffSymRWT
// symbol objects it hands out (_pccoffsymCur/_pccoffsymAlt: a symbol is reused while nobody holds it).
// First draft, status: ccoffsymtabrw.md.
#include "link.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */

class IMAGE_FILE { };                   // 18-byte symbols
class IMAGE_FILE_EX { };                // /bigobj: 20-byte symbols
struct ICOFFSymRW; struct IEnumCOFFSymRW;

// the object file behind a symbol table (objfile.obj CObjFileT); only what is read here. Slot 19 reads the symbol
// table (fForWrite: 1 from EnumCOFFSymRW) and returns it.
class CObjFileBase {
public:
    virtual long __stdcall QueryInterface(const GUID&, void**);                 // 0x00
    virtual unsigned long __stdcall AddRef(void);                               // 0x04
    virtual unsigned long __stdcall Release(void);                              // 0x08
    virtual void v3(void); virtual void v4(void); virtual void v5(void); virtual void v6(void);
    virtual void v7(void); virtual void v8(void); virtual void v9(void); virtual void v10(void);
    virtual void v11(void); virtual void v12(void); virtual void v13(void); virtual void v14(void);
    virtual void v15(void); virtual void v16(void); virtual void v17(void); virtual void v18(void);
    virtual unsigned char* ReadSymbolTable(bool fForWrite);                     // 0x4c
    char _pad[0x30 - 4];
    unsigned char* pbSyms;              // 0x30 the object's symbol table (0 until read)
    char _pad2[0x44 - 0x34];
    int kindSyms;                       // 0x44 1: mapped from the file
    char _pad3[0x4c - 0x48];
    bool fOptCaching;                   // 0x4c
};

// one symbol (ICOFFSymRW); two of them are static and recycled
template <class T> class CCoffSymRWT {
public:
    CCoffSymRWT(bool fStaticNew) : cRef(0), fStatic(fStaticNew), psym(NULL), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    unsigned long cRef;                 // 0x04
    bool fStatic;                       // 0x08 one of the two statics: never freed
    unsigned long f0c, f10;
    unsigned char* psym;                // 0x14 the symbol record inside the table
    CObjFileBase* pobj;                 // 0x18
};

template <class T> class CEnumSymRWT {  // IEnumCOFFSymRW (0x20 bytes)
public:
    CEnumSymRWT(unsigned long cA, unsigned char* pbSymsNew, unsigned long cB, CObjFileBase* pobjNew,
                CCoffSymRWT<T>* psymNew)
        : cRef(0), cSymsA(cA), pbSyms(pbSymsNew), cSymsB(cB), iCur(0), pobj(pobjNew), psym(psymNew) { }
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);        // 0x4188c0
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    unsigned long cRef;                 // 0x04
    unsigned long cSymsA;               // 0x08 [I] the table's logical symbol count
    unsigned char* pbSyms;              // 0x0c
    unsigned long cSymsB;               // 0x10 [I] the table's record count
    unsigned long iCur;                 // 0x14
    CObjFileBase* pobj;                 // 0x18
    CCoffSymRWT<T>* psym;               // 0x1c the symbol object lent out while enumerating
};

template <class T> class CCoffSymTabROT {   // (read-only table: its CSymbols is the same code)
public:
    virtual long __stdcall CSymbols(unsigned long* pc);                         // 0x4183f0
    char _pad[0x10 - 4];
    unsigned long cSyms;                // 0x10
};

template <class T> class CCoffSymTabRWT {
public:
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);        // 0x418350
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                              // 0x4183b0 / 0x418610
    virtual long __stdcall CSymbols(unsigned long* pc);                         // 0x4183f0
    virtual long __stdcall GetCOFFSymRW(unsigned long isym, ICOFFSymRW** pp);   // 0x418410 / 0x418650
    virtual long __stdcall EnumCOFFSymRW(IEnumCOFFSymRW** pp);                  // 0x4184b0 / 0x418760
    virtual long __stdcall EmitCOFFSymbolTable(unsigned char* pb, unsigned long cb);   // 0x4186f0
    static void __stdcall Init(void);                                           // 0x418590 / 0x418840
    ~CCoffSymTabRWT() { pobj->Release(); pobj = NULL; cRecords = 0; }
    unsigned long cRef;                 // 0x04
    unsigned char* pbSyms;              // 0x08 the table as last read
    unsigned long cRecords;             // 0x0c symbol records, aux included (18 or 20 bytes each)
    unsigned long cSyms;                // 0x10
    CObjFileBase* pobj;                 // 0x14
private:
    static CCoffSymRWT<T>* _pccoffsymCur;       // 0x4b2fa8 / 0x4b2fb0
    static CCoffSymRWT<T>* _pccoffsymAlt;       // 0x4b2fac / 0x4b2fb4
};
template <> CCoffSymRWT<IMAGE_FILE>* CCoffSymTabRWT<IMAGE_FILE>::_pccoffsymCur = NULL;
template <> CCoffSymRWT<IMAGE_FILE>* CCoffSymTabRWT<IMAGE_FILE>::_pccoffsymAlt = NULL;
template <> CCoffSymRWT<IMAGE_FILE_EX>* CCoffSymTabRWT<IMAGE_FILE_EX>::_pccoffsymCur = NULL;
template <> CCoffSymRWT<IMAGE_FILE_EX>* CCoffSymTabRWT<IMAGE_FILE_EX>::_pccoffsymAlt = NULL;

// size of one symbol record of each flavour
template <class T> struct SYMSIZE;
template <> struct SYMSIZE<IMAGE_FILE> { enum { cb = 0x12 }; };
template <> struct SYMSIZE<IMAGE_FILE_EX> { enum { cb = 0x14 }; };

/* end of local declarations */

// 0x6d2c4950-b788-11d1-a71b-0060083e8c78 (0x403518): ICOFFSymTabRW
static const GUID IID_ICOFFSymTabRW_ =
    { 0x6d2c4950, 0xb788, 0x11d1, { 0xa7, 0x1b, 0x00, 0x60, 0x08, 0x3e, 0x8c, 0x78 } };
// 01b3c322-b2fc-11d1-a71b-0060083e8c78 (0x403528): IEnumCOFFSymRW
static const GUID IID_IEnumCOFFSymRW_ =
    { 0x01b3c322, 0xb2fc, 0x11d1, { 0xa7, 0x1b, 0x00, 0x60, 0x08, 0x3e, 0x8c, 0x78 } };

// @ 0x00418350
template <class T> long __stdcall CCoffSymTabRWT<T>::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (!IsEqualGUID(riid, IID_IUnknown) && !IsEqualGUID(riid, IID_ICOFFSymTabRW_))
        return E_NOINTERFACE;
    CCoffSymTabRWT<T>* p = this;
    *ppv = p;
    if (p == NULL)
        return E_NOINTERFACE;
    p->AddRef();
    return 0;
}

// @ 0x00418350
template long __stdcall CCoffSymTabRWT<IMAGE_FILE>::QueryInterface(const GUID&, void**);
// @ 0x00418350
template long __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::QueryInterface(const GUID&, void**);

// @ 0x004183b0 (<IMAGE_FILE>), 0x00418610 (<IMAGE_FILE_EX>)
template <class T> unsigned long __stdcall CCoffSymTabRWT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}
// @ 0x004183b0
template unsigned long __stdcall CCoffSymTabRWT<IMAGE_FILE>::Release(void);

// @ 0x004183f0
template <class T> long __stdcall CCoffSymTabROT<T>::CSymbols(unsigned long* pc)
{
    *pc = cSyms;
    return 0;
}
// @ 0x004183f0
template long __stdcall CCoffSymTabROT<IMAGE_FILE>::CSymbols(unsigned long*);
// @ 0x004183f0
template long __stdcall CCoffSymTabROT<IMAGE_FILE_EX>::CSymbols(unsigned long*);

// @ 0x004183f0 (same body as the read-only table's)
template <class T> long __stdcall CCoffSymTabRWT<T>::CSymbols(unsigned long* pc)
{
    *pc = cSyms;
    return 0;
}
// @ 0x004183f0
template long __stdcall CCoffSymTabRWT<IMAGE_FILE>::CSymbols(unsigned long*);
// @ 0x004183f0
template long __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::CSymbols(unsigned long*);

// @ 0x00418410 (<IMAGE_FILE>), 0x00418650 (<IMAGE_FILE_EX>)
template <class T> long __stdcall CCoffSymTabRWT<T>::GetCOFFSymRW(unsigned long isym, ICOFFSymRW** pp)
{
    if (pbSyms == NULL || pobj->pbSyms == NULL || (pobj->fOptCaching && pobj->kindSyms == 1))
        pbSyms = pobj->ReadSymbolTable(false);
    // reuse one of the two static symbol objects when nobody holds it
    CCoffSymRWT<T>* psym = _pccoffsymCur;
    if (psym->cRef != 0) {
        psym = _pccoffsymAlt;
        if (psym->cRef != 0)
            psym = new CCoffSymRWT<T>(false);
    }
    psym->psym = pbSyms + isym * SYMSIZE<T>::cb;
    psym->cRef = 0;
    psym->pobj = pobj;
    *pp = (ICOFFSymRW*)psym;
    psym->cRef++;
    return 0;
}
// @ 0x00418410
template long __stdcall CCoffSymTabRWT<IMAGE_FILE>::GetCOFFSymRW(unsigned long, ICOFFSymRW**);
// @ 0x00418650
template long __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::GetCOFFSymRW(unsigned long, ICOFFSymRW**);

// @ 0x004184b0 (<IMAGE_FILE>), 0x00418760 (<IMAGE_FILE_EX>)
template <class T> long __stdcall CCoffSymTabRWT<T>::EnumCOFFSymRW(IEnumCOFFSymRW** pp)
{
    *pp = NULL;
    if (pobj->pbSyms == NULL || pobj->kindSyms == 1)
        pbSyms = pobj->ReadSymbolTable(true);
    else
        pbSyms = pobj->pbSyms;
    CCoffSymRWT<T>* psym = _pccoffsymCur;
    if (psym->cRef != 0) {
        psym = _pccoffsymAlt;
        if (psym->cRef != 0)
            psym = new CCoffSymRWT<T>(false);
    }
    CEnumSymRWT<T>* penum = new CEnumSymRWT<T>(cSyms, pbSyms, cRecords, pobj, psym);
    penum->AddRef();
    *pp = (IEnumCOFFSymRW*)penum;
    return 0;
}
// @ 0x004184b0
template long __stdcall CCoffSymTabRWT<IMAGE_FILE>::EnumCOFFSymRW(IEnumCOFFSymRW**);
// @ 0x00418760
template long __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::EnumCOFFSymRW(IEnumCOFFSymRW**);

// @ 0x00418590 (<IMAGE_FILE>), 0x00418840 (<IMAGE_FILE_EX>): the two recycled symbol objects
template <class T> void __stdcall CCoffSymTabRWT<T>::Init(void)
{
    _pccoffsymCur = new CCoffSymRWT<T>(true);
    _pccoffsymAlt = new CCoffSymRWT<T>(true);
}
// @ 0x00418590
template void __stdcall CCoffSymTabRWT<IMAGE_FILE>::Init(void);
// @ 0x00418840
template void __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::Init(void);

// @ 0x00418610
template unsigned long __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::Release(void);

// @ 0x004186f0 (one body for both flavours: the table is written out in 18-byte records)
template <class T> long __stdcall CCoffSymTabRWT<T>::EmitCOFFSymbolTable(unsigned char* pb, unsigned long cb)
{
    if (pb != NULL && cb == cRecords * 0x12) {
        if (pobj->pbSyms == NULL || (pobj->fOptCaching && pobj->kindSyms == 1))
            pbSyms = pobj->ReadSymbolTable(false);
        else
            pbSyms = pobj->pbSyms;
        memcpy(pb, pbSyms, cRecords * 0x12);
        return 0;
    }
    return E_INVALIDARG;
}
// @ 0x004186f0
template long __stdcall CCoffSymTabRWT<IMAGE_FILE>::EmitCOFFSymbolTable(unsigned char*, unsigned long);
// @ 0x004186f0
template long __stdcall CCoffSymTabRWT<IMAGE_FILE_EX>::EmitCOFFSymbolTable(unsigned char*, unsigned long);

// @ 0x004188c0
template <class T> long __stdcall CEnumSymRWT<T>::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (!IsEqualGUID(riid, IID_IUnknown) && !IsEqualGUID(riid, IID_IEnumCOFFSymRW_))
        return E_NOINTERFACE;
    CEnumSymRWT<T>* p = this;
    *ppv = p;
    if (p == NULL)
        return E_NOINTERFACE;
    p->AddRef();
    return 0;
}
// @ 0x004188c0
template long __stdcall CEnumSymRWT<IMAGE_FILE>::QueryInterface(const GUID&, void**);
// @ 0x004188c0
template long __stdcall CEnumSymRWT<IMAGE_FILE_EX>::QueryInterface(const GUID&, void**);
