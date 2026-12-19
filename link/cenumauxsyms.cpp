// cenumauxsyms.obj (link.exe 0x418920-0x418d24): CEnumAuxSymsT<IMAGE_FILE> / <IMAGE_FILE_EX>, the COM enumerator
// over the auxiliary symbol records of one COFF symbol (ICOFFAuxSym), plus the two cached CCoffAuxSymT objects
// (_pAuxSymCur/_pAuxSymAlt) each instantiation hands out while nobody else holds them. Status: cenumauxsyms.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

void* __cdecl operator new(unsigned int cb);             // 0x412280 (am.obj)

// the two symbol-table flavours: 18-byte records (IMAGE_FILE) and 20-byte ones (IMAGE_FILE_EX, big-obj)
class IMAGE_FILE { public: enum { cbSym = 18, ibNumAux = 0x11 }; };
class IMAGE_FILE_EX { public: enum { cbSym = 20, ibNumAux = 0x13 }; };

struct ICOFFAuxSym {                                    // one auxiliary record, handed out by the enumerator
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;                   // +0x04
    virtual unsigned long __stdcall Release(void) = 0;
};
struct IEnumAuxSym {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall Next(unsigned long, ICOFFAuxSym**, unsigned long*) = 0;
    virtual long __stdcall Skip(unsigned long) = 0;
    virtual long __stdcall Reset(void) = 0;
};

template <class T> class CCoffAuxSymT : public ICOFFAuxSym {   // 0x0c bytes
public:
    long cRef;                                          // 0x04
    unsigned char* psym;                                // 0x08 the auxiliary record
    CCoffAuxSymT() : cRef(0), psym(NULL) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
};

template <class T> class CEnumAuxSymsT : public IEnumAuxSym {
    LTCG_ROOTS;
public:
    virtual long __stdcall Next(unsigned long celt, ICOFFAuxSym** rgelt, unsigned long* pceltFetched);  // 0x418920 / 0x418b20
    virtual long __stdcall Skip(unsigned long celt);                    // 0x418a70 / 0x418c70
    virtual long __stdcall Reset(void);                                 // 0x418cb0 (both)
    static void __stdcall Init(void);                                   // 0x418ab0 / 0x418cc0
    long cRef;                                          // 0x04
    void* f08;                                          // 0x08
    unsigned char* psymBase;                            // 0x0c the COFF symbol whose auxiliaries are enumerated
    unsigned long iCur;                                 // 0x10 next auxiliary to hand out
private:
    static CCoffAuxSymT<T>* _pAuxSymCur;                // 0x4b2fb8 / 0x4b2fc0
    static CCoffAuxSymT<T>* _pAuxSymAlt;                // 0x4b2fbc / 0x4b2fc4
};

// @ 0x00418920 CEnumAuxSymsT<IMAGE_FILE>
// @ 0x00418b20 CEnumAuxSymsT<IMAGE_FILE_EX>
template <class T>
long __stdcall CEnumAuxSymsT<T>::Next(unsigned long celt, ICOFFAuxSym** rgelt, unsigned long* pceltFetched)
{
    unsigned long cRemain = psymBase[T::ibNumAux] - iCur;
    unsigned long cFetch = celt < cRemain ? celt : cRemain;
    *pceltFetched = cFetch;
    if (cFetch == 0) {
        *pceltFetched = 1;
        rgelt[0] = NULL;
    } else {
        unsigned char* pbAux = psymBase + (iCur + 1) * T::cbSym;
        if (cFetch == 1) {
            CCoffAuxSymT<T>* paux = _pAuxSymCur;
            if (paux->cRef != 0) {
                paux = _pAuxSymAlt;
                if (paux->cRef != 0)
                    paux = new CCoffAuxSymT<T>;
            }
            paux->cRef = 0;
            paux->psym = pbAux;
            paux->AddRef();
            rgelt[0] = paux;
        } else {
            for (unsigned long i = 0; i < cFetch; i++) {
                CCoffAuxSymT<T>* paux = new CCoffAuxSymT<T>;
                paux->psym = pbAux + (iCur + i) * T::cbSym;
                rgelt[i] = paux;
                paux->AddRef();
            }
        }
    }
    iCur += *pceltFetched;
    if (*pceltFetched != celt || rgelt[0] == NULL)
        return S_FALSE;
    return S_OK;
}
template long __stdcall CEnumAuxSymsT<IMAGE_FILE>::Next(unsigned long, ICOFFAuxSym**, unsigned long*);
template long __stdcall CEnumAuxSymsT<IMAGE_FILE_EX>::Next(unsigned long, ICOFFAuxSym**, unsigned long*);

// @ 0x00418a70 CEnumAuxSymsT<IMAGE_FILE>
// @ 0x00418c70 CEnumAuxSymsT<IMAGE_FILE_EX>
template <class T>
long __stdcall CEnumAuxSymsT<T>::Skip(unsigned long celt)
{
    unsigned long cAux = psymBase[T::ibNumAux];
    if (celt <= cAux - iCur) {
        iCur += celt;
        return S_OK;
    }
    iCur = cAux;
    return S_FALSE;
}
template long __stdcall CEnumAuxSymsT<IMAGE_FILE>::Skip(unsigned long);
template long __stdcall CEnumAuxSymsT<IMAGE_FILE_EX>::Skip(unsigned long);

// @ 0x00418ab0 CEnumAuxSymsT<IMAGE_FILE>
// @ 0x00418cc0 CEnumAuxSymsT<IMAGE_FILE_EX>
template <class T>
void __stdcall CEnumAuxSymsT<T>::Init(void)
{
    _pAuxSymAlt = new CCoffAuxSymT<T>;
    _pAuxSymCur = new CCoffAuxSymT<T>;
}
template void __stdcall CEnumAuxSymsT<IMAGE_FILE>::Init(void);
template void __stdcall CEnumAuxSymsT<IMAGE_FILE_EX>::Init(void);

// @ 0x00418cb0 CEnumAuxSymsT<IMAGE_FILE> (ICF: the same code for both)
// @ 0x00418cb0 CEnumAuxSymsT<IMAGE_FILE_EX>
template <class T>
long __stdcall CEnumAuxSymsT<T>::Reset(void)
{
    iCur = 0;
    return S_OK;
}
template long __stdcall CEnumAuxSymsT<IMAGE_FILE>::Reset(void);
template long __stdcall CEnumAuxSymsT<IMAGE_FILE_EX>::Reset(void);
