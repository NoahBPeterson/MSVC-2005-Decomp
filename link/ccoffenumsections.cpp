// ccoffenumsections.obj (link.exe 0x416a90-0x416cb2): CCoffEnumSections, the COM enumerator over the sections of one
// COFF object (IObjectContrib per section), and what ICF folded into its addresses: the QueryInterface shared with
// CCoffContrib and the zero-initialising operator new shared by CCoffContrib and CImportContrib.
// Status: ccoffenumsections.md.
#include "link.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

struct IObjFile {                                       // the object-file reader, seen only as a COM object here
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
};
class CObjFileBase : public IObjFile { };               // (the contributions keep a pointer to it)

struct __declspec(uuid("a461e470-911e-11d1-a712-0060083e8c78")) IObjectContrib {   // one section of an object file
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;                  // +0x04
    virtual unsigned long __stdcall Release(void) = 0;
};
struct __declspec(uuid("a461e470-911e-11d1-a712-0060083e8c78")) IEnumContrib {     // (same IID as IObjectContrib in the binary)
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall Next(unsigned long, IObjectContrib**, unsigned long*) = 0;
};

class CCoffContrib : public IObjectContrib {            // 0x18 bytes; a section of a COFF object
public:
    long cRef;                                          // 0x04
    bool f08;                                           // 0x08
    unsigned long isec;                                 // 0x0c section number
    _IMAGE_SECTION_HEADER* psh;                         // 0x10
    CObjFileBase* pobj;                                 // 0x14
    CCoffContrib(unsigned long isecNew, _IMAGE_SECTION_HEADER* pshNew, CObjFileBase* pobjNew)
        : cRef(0), f08(false), isec(isecNew), psh(pshNew), pobj(pobjNew) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);         // 0x416c10
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    static void* __stdcall operator new(unsigned int cb);               // 0x416c70
};

class CImportContrib : public CCoffContrib {            // the section of an import object (cimportcontrib.obj)
public:
    static void* __stdcall operator new(unsigned int cb);               // 0x416c70 (ICF alias)
};

class CCoffEnumSections : public IEnumContrib {
    LTCG_ROOTS;
public:
    long cRef;                                          // 0x04
    _IMAGE_SECTION_HEADER* psecBase;                    // 0x08 the object's section headers
    CObjFileBase* pobj;                                 // 0x0c
    unsigned long cEnum;                                // 0x10 sections to enumerate
    unsigned long iCur;                                 // 0x14 next one to hand out
    CCoffContrib* pcache;                               // 0x18 the one object handed out while nobody holds it
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);                                // 0x416c10
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                                                      // 0x416a90
    virtual long __stdcall Next(unsigned long celt, IObjectContrib** rgelt, unsigned long* pceltFetched);   // 0x416ad0
};

// @ 0x00416a90
unsigned long __stdcall CCoffEnumSections::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0) {
        pobj->Release();
        HeapFree(Heap::hheap, 0, this);
    }
    return c;
}

// @ 0x00416ad0
long __stdcall CCoffEnumSections::Next(unsigned long celt, IObjectContrib** rgelt, unsigned long* pceltFetched)
{
    unsigned long cRemain = cEnum - iCur;
    unsigned long cFetch = celt < cRemain ? celt : cRemain;
    *pceltFetched = cFetch;
    if (cFetch == 0) {
        *pceltFetched = 1;
        rgelt[0] = NULL;
    } else {
        for (unsigned long i = 0; i < cFetch; i++) {
            unsigned long isec = iCur + i;
            CCoffContrib* pc = pcache;
            if (pc->cRef == 0) {
                pc->psh = psecBase + isec;
                pc->pobj = pobj;
                pc->isec = isec;
                pc->cRef = 0;
                pc = pcache;
            } else {
                pc = new CCoffContrib(isec, psecBase + isec, pobj);
            }
            rgelt[i] = pc;
            if (pc == NULL)
                return E_OUTOFMEMORY;
            pc->AddRef();
        }
    }
    iCur += *pceltFetched;
    if (*pceltFetched != celt || rgelt[0] == NULL)
        return S_FALSE;
    return S_OK;
}

// @ 0x00416c10 CCoffContrib (ICF: the two QueryInterface bodies are identical)
long __stdcall CCoffContrib::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, __uuidof(IObjectContrib))) {
        *ppv = this;
        if (*ppv != NULL) {
            AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}
// @ 0x00416c10 CCoffEnumSections
long __stdcall CCoffEnumSections::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, __uuidof(IEnumContrib))) {
        *ppv = this;
        if (*ppv != NULL) {
            AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}

// @ 0x00416c70 regs: none (every caller passes 0x18; LTCG folded the size) -- zeroed memory in an incremental link
void* __stdcall CCoffContrib::operator new(unsigned int cb)
{
    if (fINCR) {
        void* pv = Malloc(cb);
        memset(pv, 0, cb);
        return pv;
    }
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pv;
}
// @ 0x00416c70
void* __stdcall CImportContrib::operator new(unsigned int cb)
{
    if (fINCR) {
        void* pv = Malloc(cb);
        memset(pv, 0, cb);
        return pv;
    }
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pv;
}
