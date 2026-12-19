// cpubsym.obj (link.exe 0x430ed0-0x4313c3): CPubSymT<IMAGE_FILE / IMAGE_FILE_EX>, one public symbol handed out by
// the public-symbol enumerator CEnumPubsT (ICOFFPubSym): its COMDAT flag, type, index, token, and the names (as
// CLinkDataRO buffers). Status: cpubsym.md.
#include "link.h"
#include <objbase.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

class IMAGE_FILE { };                   // 18-byte symbols
class IMAGE_FILE_EX { };                // /bigobj: 20-byte symbols
struct ILinkDataRO;
enum __MIDL___MIDL_itf_objint_0000_0001 { };            // the public symbol's kind (objint.idl)

template <class T> struct PUBSYMTRAITS;
template <> struct PUBSYMTRAITS<IMAGE_FILE> {           // IMAGE_SYMBOL
    enum { cbSym = 0x12, ibNumAux = 0x11 };
};
template <> struct PUBSYMTRAITS<IMAGE_FILE_EX> {        // IMAGE_SYMBOL_EX
    enum { cbSym = 0x14, ibNumAux = 0x13 };
};

struct SYMREC {                         // the leading words of both symbol layouts
    unsigned long dwZero;               // 0x00 0: the name is in the string table
    unsigned long ibStr;                // 0x04 its offset
};

// the buffer behind ILinkDataRO (ccoffcontrib.obj)
class CLinkDataRO {
public:
    virtual long __stdcall QueryInterface(const GUID&, void**);                 // 0x00
    virtual unsigned long __stdcall AddRef(void);                               // 0x04
    virtual unsigned long __stdcall Release(void);                              // 0x08
    virtual long __stdcall GetData(unsigned char** ppb, unsigned long* pcb);    // 0x0c
    void Init(unsigned char* pbNew, unsigned int cbNew, bool fMappedNew, bool fWritableNew);   // 0x421f00
    unsigned long cRef;                 // 0x04
    bool fWritable;                     // 0x08
    bool fMapped;                       // 0x09
    unsigned char* pb;                  // 0x0c
    unsigned int cb;                    // 0x10
    CLinkDataRO() : cRef(0), fWritable(false), fMapped(false), pb(NULL), cb(0) { }
};

struct MOD {
    void __cdecl Fatal(unsigned int msg, ...) const;                            // 0x47f230
};
class CObjFileBase {
public:
    char _pad[0x18];
    MOD* pmod;                          // 0x18
};
template <class T> class CEnumPubsT {   // the public-symbol enumerator (0x4193d0 ...)
public:
    unsigned char _pad[0xc];
    unsigned char* pbSyms;              // 0x0c the symbol table
    unsigned char* pbStrTab;            // 0x10 the string table
    unsigned long f14;
    CObjFileBase* pobj;                 // 0x18
    virtual unsigned long __stdcall Release(void);
private:
    const char* SzSymForIsym(unsigned long isym, char* const rgch);             // 0x4193d0 (private)
    template <class U> friend class CPubSymT;
};

unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool fDemangle);   // 0x430bc0
extern char ShortName[9];               // 0x4a5f08 an 8-byte symbol name copied here, NUL terminated

template <class T> class CPubSymT {
public:
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);        // 0x430ed0
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                              // 0x430f70 / 0x431210
    virtual long __stdcall FComdat(int* pf, unsigned char* pb);                 // 0x430f30
    virtual long __stdcall SymType(__MIDL___MIDL_itf_objint_0000_0001* pst);    // 0x430f50
    virtual long __stdcall ISym(unsigned __int64* pisym);                       // 0x430fb0 / 0x431250
    virtual long __stdcall SzName(ILinkDataRO** pp);                            // 0x430fe0
    virtual long __stdcall SzNameDefaultSym(ILinkDataRO** pp);                  // 0x4310e0 / 0x4312a0
    virtual long __stdcall TkFile(unsigned __int64* ptk);                       // 0x431280
    ~CPubSymT() { penum->Release(); }
    unsigned long cRef;                 // 0x04
    unsigned long f08;
    CEnumPubsT<T>* penum;               // 0x0c
    unsigned char* psym;                // 0x10 the symbol record in the table
    __MIDL___MIDL_itf_objint_0000_0001 st;      // 0x14
    unsigned char fComdat;              // 0x18
    unsigned char fComdatAlt;           // 0x19
};

/* end of local declarations */

// 0x18851ad0-910f-11d1-a712-0060083e8c78 (0x405444): ICOFFPubSym
static const GUID IID_ICOFFPubSym_ =
    { 0x18851ad0, 0x910f, 0x11d1, { 0xa7, 0x12, 0x00, 0x60, 0x08, 0x3e, 0x8c, 0x78 } };

// the name of a symbol: in the string table, or the 8 bytes of the record copied to ShortName and terminated
static __forceinline const char* SzSymName(SYMREC* psym, unsigned char* pbStrTab)
{
    if (psym->dwZero == 0)
        return (const char*)(pbStrTab + psym->ibStr);
    *(unsigned long*)ShortName = psym->dwZero;
    *(unsigned long*)(ShortName + 4) = psym->ibStr;
    ShortName[8] = 0;
    return ShortName;
}

// @ 0x00430ed0
template <class T> long __stdcall CPubSymT<T>::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (!IsEqualGUID(riid, IID_IUnknown) && !IsEqualGUID(riid, IID_ICOFFPubSym_))
        return E_NOINTERFACE;
    CPubSymT<T>* p = this;
    *ppv = p;
    if (p == NULL)
        return E_NOINTERFACE;
    p->AddRef();
    return 0;
}
// @ 0x00430ed0
template long __stdcall CPubSymT<IMAGE_FILE>::QueryInterface(const GUID&, void**);
// @ 0x00430ed0
template long __stdcall CPubSymT<IMAGE_FILE_EX>::QueryInterface(const GUID&, void**);

// @ 0x00430f30
template <class T> long __stdcall CPubSymT<T>::FComdat(int* pf, unsigned char* pb)
{
    *pf = fComdatAlt;
    *pb = fComdat;
    return 0;
}
// @ 0x00430f30
template long __stdcall CPubSymT<IMAGE_FILE>::FComdat(int*, unsigned char*);
// @ 0x00430f30
template long __stdcall CPubSymT<IMAGE_FILE_EX>::FComdat(int*, unsigned char*);

// @ 0x00430f50
template <class T> long __stdcall CPubSymT<T>::SymType(__MIDL___MIDL_itf_objint_0000_0001* pst)
{
    *pst = st;
    return 0;
}
// @ 0x00430f50
template long __stdcall CPubSymT<IMAGE_FILE>::SymType(__MIDL___MIDL_itf_objint_0000_0001*);
// @ 0x00430f50
template long __stdcall CPubSymT<IMAGE_FILE_EX>::SymType(__MIDL___MIDL_itf_objint_0000_0001*);

// @ 0x00430f70 (<IMAGE_FILE>), 0x00431210 (<IMAGE_FILE_EX>)
template <class T> unsigned long __stdcall CPubSymT<T>::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}
// @ 0x00430f70
template unsigned long __stdcall CPubSymT<IMAGE_FILE>::Release(void);

// @ 0x00430fb0 (<IMAGE_FILE>), 0x00431250 (<IMAGE_FILE_EX>)
template <class T> long __stdcall CPubSymT<T>::ISym(unsigned __int64* pisym)
{
    int isym = (int)(psym - penum->pbSyms) / PUBSYMTRAITS<T>::cbSym;
    *pisym = (__int64)isym;
    return 0;
}
// @ 0x00430fb0
template long __stdcall CPubSymT<IMAGE_FILE>::ISym(unsigned __int64*);

// @ 0x00430fe0 (one body for both flavours)
template <class T> long __stdcall CPubSymT<T>::SzName(ILinkDataRO** pp)
{
    *pp = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    const char* szName = SzSymName((SYMREC*)psym, penum->pbStrTab);
    unsigned int cb = strlen(szName) + 1;
    pld->fMapped = false;
    if (pld->pb == NULL) {
        pld->cb = cb;
        pld->pb = (unsigned char*)PvAllocInl(cb);
        memcpy(pld->pb, szName, pld->cb);
    }
    unsigned char* pbData;
    unsigned long cbData;
    pld->GetData(&pbData, &cbData);
    pbData[cb - 1] = 0;
    pld->AddRef();
    *pp = (ILinkDataRO*)pld;
    return 0;
}
// @ 0x00430fe0
template long __stdcall CPubSymT<IMAGE_FILE>::SzName(ILinkDataRO**);
// @ 0x00430fe0
template long __stdcall CPubSymT<IMAGE_FILE_EX>::SzName(ILinkDataRO**);

// @ 0x004310e0 (<IMAGE_FILE>), 0x004312a0 (<IMAGE_FILE_EX>): the name of the default symbol of a weak external
template <class T> long __stdcall CPubSymT<T>::SzNameDefaultSym(ILinkDataRO** pp)
{
    *pp = NULL;
    if (st - 5 > 2)                     // only the three weak-external kinds have one
        return E_FAIL;
    CLinkDataRO* pld = new CLinkDataRO;
    if (psym[PUBSYMTRAITS<T>::ibNumAux] != 1) {
        const char* szName = SzSymName((SYMREC*)psym, penum->pbStrTab);
        penum->pobj->pmod->Fatal(0x469, SzOutputSymbolName(szName, true));
    }
    unsigned long isymDefault = *(unsigned long*)(psym + PUBSYMTRAITS<T>::cbSym);   // the aux record's tag index
    const char* szDefault = penum->SzSymForIsym(isymDefault, ShortName);
    if (szDefault == NULL)
        penum->pobj->pmod->Fatal(0x4d3);
    unsigned int cb = strlen(szDefault) + 1;
    pld->Init((unsigned char*)szDefault, cb, false, false);
    unsigned char* pbData;
    unsigned long cbData;
    pld->GetData(&pbData, &cbData);
    pbData[cb - 1] = 0;
    pld->AddRef();
    *pp = (ILinkDataRO*)pld;
    return 0;
}
// @ 0x004310e0
template long __stdcall CPubSymT<IMAGE_FILE>::SzNameDefaultSym(ILinkDataRO**);
// @ 0x004312a0
template long __stdcall CPubSymT<IMAGE_FILE_EX>::SzNameDefaultSym(ILinkDataRO**);

// @ 0x00431210
template unsigned long __stdcall CPubSymT<IMAGE_FILE_EX>::Release(void);
// @ 0x00431250
template long __stdcall CPubSymT<IMAGE_FILE_EX>::ISym(unsigned __int64*);

// @ 0x00431280 (one body for both flavours)
template <class T> long __stdcall CPubSymT<T>::TkFile(unsigned __int64* ptk)
{
    CObjFileBase* pobj = penum->pobj;
    *ptk = *(unsigned __int64*)((char*)pobj + 0x18);
    return 0;
}
// @ 0x00431280
template long __stdcall CPubSymT<IMAGE_FILE>::TkFile(unsigned __int64*);
// @ 0x00431280
template long __stdcall CPubSymT<IMAGE_FILE_EX>::TkFile(unsigned __int64*);
