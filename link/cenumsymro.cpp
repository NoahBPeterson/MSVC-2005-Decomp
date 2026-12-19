// cenumsymro.obj (link.exe 0x419a20-0x419c90): CEnumSymROT<IMAGE_FILE> / <IMAGE_FILE_EX>, the COM enumerator over the
// (non-auxiliary) symbols of one object file (ICOFFSymRO). Skip and Reset are tiny and identical for the read-only
// and read-write enumerators and for the section enumerators, so ICF folded six classes' copies into one address
// each: they are listed here. Status: cenumsymro.md.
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

struct ICOFFSymRO {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;                   // +0x04
    virtual unsigned long __stdcall Release(void) = 0;
};
struct IEnumCOFFSymRO {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall Next(unsigned long, ICOFFSymRO**, unsigned long*) = 0;
    virtual long __stdcall Skip(unsigned long) = 0;
    virtual long __stdcall Reset(void) = 0;
    virtual long __stdcall Clone(IEnumCOFFSymRO**) = 0;
};

template <class T> class CCoffSymROT : public ICOFFSymRO {      // 0x1c bytes
public:
    long cRef;                                          // 0x04
    bool f08;                                           // 0x08
    unsigned char* psym;                                // 0x14 the symbol record
    CObjFile* pobj;                                     // 0x18
    CCoffSymROT() : cRef(0), f08(false), psym(NULL), pobj(NULL) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
};

// Skip/Reset bodies (identical in every enumerator class: count at +0x10, current index at +0x14)
#define ENUM_SKIP_BODY  { unsigned long c = cEnum; if (celt <= c - iCur) { iCur += celt; return S_OK; } iCur = c; return S_FALSE; }
#define ENUM_RESET_BODY { iCur = 0; return S_OK; }

template <class T> class CEnumSymROT : public IEnumCOFFSymRO {
    LTCG_ROOTS;
public:
    virtual long __stdcall Next(unsigned long celt, ICOFFSymRO** rgelt, unsigned long* pceltFetched);   // 0x419a20 / 0x419b70
    virtual long __stdcall Skip(unsigned long celt) ENUM_SKIP_BODY
    virtual long __stdcall Reset(void) ENUM_RESET_BODY
    long cRef;                                          // 0x04
    void* f08;                                          // 0x08
    unsigned char* psymBase;                            // 0x0c the object's symbol table
    unsigned long cEnum;                                // 0x10 symbols to enumerate
    unsigned long iCur;                                 // 0x14 next one to hand out
    CObjFile* pobj;                                     // 0x18
    CCoffSymROT<T>* pcache;                             // 0x1c the one object handed out while nobody holds it
};
template <class T> class CEnumSymRWT {
    LTCG_ROOTS;
public:
    virtual long __stdcall Skip(unsigned long celt) ENUM_SKIP_BODY
    virtual long __stdcall Reset(void) ENUM_RESET_BODY
    long cRef; void* f08; unsigned char* psymBase; unsigned long cEnum; unsigned long iCur;
};
struct IEnumContrib;
class CCoffEnumSections {
    LTCG_ROOTS;
public:
    virtual long __stdcall Skip(unsigned long celt);
    virtual long __stdcall Reset(void);
    long cRef; void* f08; unsigned char* psecBase; unsigned long cEnum; unsigned long iCur;
};
class CImportEnumSections : public CCoffEnumSections {
    LTCG_ROOTS;
public:
    virtual long __stdcall Skip(unsigned long celt);
    virtual long __stdcall Reset(void);
};

// @ 0x00419a20 CEnumSymROT<IMAGE_FILE>
// @ 0x00419b70 CEnumSymROT<IMAGE_FILE_EX>
template <class T>
long __stdcall CEnumSymROT<T>::Next(unsigned long celt, ICOFFSymRO** rgelt, unsigned long* pceltFetched)
{
    unsigned long cRemain = cEnum - iCur;
    unsigned long cFetch = celt < cRemain ? celt : cRemain;
    *pceltFetched = cFetch;
    if (cFetch == 0) {
        *pceltFetched = 1;
        rgelt[0] = NULL;
    } else if (cFetch == 1) {
        pcache->psym = psymBase + pobj->rgisym[iCur] * T::cbSym;
        pcache->cRef = 0;
        pcache->pobj = pobj;
        pcache->AddRef();
        rgelt[0] = pcache;
    } else {
        for (unsigned long i = 0; i < cFetch; i++) {
            unsigned long isym = pobj->rgisym[iCur + i];
            CCoffSymROT<T>* psym = (CCoffSymROT<T>*)PvAllocInl(sizeof(CCoffSymROT<T>));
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
template long __stdcall CEnumSymROT<IMAGE_FILE>::Next(unsigned long, ICOFFSymRO**, unsigned long*);
template long __stdcall CEnumSymROT<IMAGE_FILE_EX>::Next(unsigned long, ICOFFSymRO**, unsigned long*);

// Skip: one body at 0x419b30 for six classes (ICF)
// @ 0x00419b30 CEnumSymROT<IMAGE_FILE>
template long __stdcall CEnumSymROT<IMAGE_FILE>::Skip(unsigned long);
// @ 0x00419b30 CEnumSymROT<IMAGE_FILE_EX>
template long __stdcall CEnumSymROT<IMAGE_FILE_EX>::Skip(unsigned long);
// @ 0x00419b30 CEnumSymRWT<IMAGE_FILE>
template long __stdcall CEnumSymRWT<IMAGE_FILE>::Skip(unsigned long);
// @ 0x00419b30 CEnumSymRWT<IMAGE_FILE_EX>
template long __stdcall CEnumSymRWT<IMAGE_FILE_EX>::Skip(unsigned long);
// @ 0x00419b30 CCoffEnumSections
long __stdcall CCoffEnumSections::Skip(unsigned long celt) ENUM_SKIP_BODY
// @ 0x00419b30 CImportEnumSections
long __stdcall CImportEnumSections::Skip(unsigned long celt) ENUM_SKIP_BODY

// Reset: one body at 0x419c80 for the same six classes
// @ 0x00419c80 CEnumSymROT<IMAGE_FILE>
template long __stdcall CEnumSymROT<IMAGE_FILE>::Reset(void);
// @ 0x00419c80 CEnumSymROT<IMAGE_FILE_EX>
template long __stdcall CEnumSymROT<IMAGE_FILE_EX>::Reset(void);
// @ 0x00419c80 CEnumSymRWT<IMAGE_FILE>
template long __stdcall CEnumSymRWT<IMAGE_FILE>::Reset(void);
// @ 0x00419c80 CEnumSymRWT<IMAGE_FILE_EX>
template long __stdcall CEnumSymRWT<IMAGE_FILE_EX>::Reset(void);
// @ 0x00419c80 CCoffEnumSections
long __stdcall CCoffEnumSections::Reset(void) ENUM_RESET_BODY
// @ 0x00419c80 CImportEnumSections
long __stdcall CImportEnumSections::Reset(void) ENUM_RESET_BODY
