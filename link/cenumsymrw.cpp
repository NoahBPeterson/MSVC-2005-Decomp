// cenumsymrw.obj (link.exe 0x419c90-0x419ea0): CEnumSymRWT<IMAGE_FILE> / <IMAGE_FILE_EX>::Next, the read-write twin of
// cenumsymro.obj's enumerator over the (non-auxiliary) symbols of one object file (ICOFFSymRW). Status: cenumsymrw.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

// the two symbol-table flavours: 18-byte records (IMAGE_FILE) and 20-byte ones (IMAGE_FILE_EX, big-obj)
class IMAGE_FILE { public: enum { cbSym = 18 }; };
class IMAGE_FILE_EX { public: enum { cbSym = 20 }; };

struct CObjFile {                                       // the object-file reader (only the field used here)
    union {
        char _size[0x3c];
        struct { char _p[0x38]; unsigned long* rgisym; };   // 0x38 symbol numbers of the non-auxiliary records
    };
};

struct ICOFFSymRW {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;                   // +0x04
    virtual unsigned long __stdcall Release(void) = 0;
};
struct IEnumCOFFSymRW {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall Next(unsigned long, ICOFFSymRW**, unsigned long*) = 0;
    virtual long __stdcall Skip(unsigned long) = 0;
    virtual long __stdcall Reset(void) = 0;
    virtual long __stdcall Clone(IEnumCOFFSymRW**) = 0;
};

template <class T> class CCoffSymRWT : public ICOFFSymRW {      // 0x1c bytes
public:
    long cRef;                                          // 0x04
    bool f08;                                           // 0x08
    unsigned char* psym;                                // 0x14 the symbol record
    CObjFile* pobj;                                     // 0x18
    CCoffSymRWT() : cRef(0), f08(false), psym(NULL), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
};

template <class T> class CEnumSymRWT : public IEnumCOFFSymRW {
    LTCG_ROOTS;
public:
    virtual long __stdcall Next(unsigned long celt, ICOFFSymRW** rgelt, unsigned long* pceltFetched);   // 0x419c90 / 0x419da0
    long cRef;                                          // 0x04
    void* f08;                                          // 0x08
    unsigned char* psymBase;                            // 0x0c the object's symbol table
    unsigned long cEnum;                                // 0x10 symbols to enumerate
    unsigned long iCur;                                 // 0x14 next one to hand out
    CObjFile* pobj;                                     // 0x18
    CCoffSymRWT<T>* pcache;                             // 0x1c the one object handed out while nobody holds it
};

// @ 0x00419c90 CEnumSymRWT<IMAGE_FILE>
// @ 0x00419da0 CEnumSymRWT<IMAGE_FILE_EX>
template <class T>
long __stdcall CEnumSymRWT<T>::Next(unsigned long celt, ICOFFSymRW** rgelt, unsigned long* pceltFetched)
{
    unsigned long cRemain = cEnum - iCur;
    unsigned long cFetch = celt < cRemain ? celt : cRemain;
    *pceltFetched = cFetch;
    if (cFetch == 0) {
        *pceltFetched = 1;
        rgelt[0] = NULL;
    } else if (cFetch == 1) {
        pcache->cRef = 0;
        pcache->psym = psymBase + pobj->rgisym[iCur] * T::cbSym;
        pcache->pobj = pobj;
        pcache->cRef = 1;                               // AddRef, inline (the object is known to be a CCoffSymRWT)
        rgelt[0] = pcache;
    } else {
        for (unsigned long i = 0; i < cFetch; i++) {
            unsigned long isym = pobj->rgisym[iCur + i];
            CCoffSymRWT<T>* psym = (CCoffSymRWT<T>*)PvAllocInl(sizeof(CCoffSymRWT<T>));
            psym->psym = psymBase + isym * T::cbSym;
            psym->cRef = 0;
            psym->pobj = pobj;
            psym->f08 = false;
            rgelt[i] = psym;
            psym->AddRef();
        }
    }
    iCur += *pceltFetched;
    if (*pceltFetched != celt || rgelt[0] == NULL)
        return S_FALSE;
    return S_OK;
}
template long __stdcall CEnumSymRWT<IMAGE_FILE>::Next(unsigned long, ICOFFSymRW**, unsigned long*);
template long __stdcall CEnumSymRWT<IMAGE_FILE_EX>::Next(unsigned long, ICOFFSymRW**, unsigned long*);
