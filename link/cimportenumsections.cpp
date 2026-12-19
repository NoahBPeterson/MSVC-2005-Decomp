// cimportenumsections.obj (link.exe 0x421c30-0x421e90): CImportEnumSections, the section enumerator of an import
// object (a CCoffEnumSections whose sections are CImportContrib), and CImportContrib::Init.
// Status: cimportenumsections.md.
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
private:
    friend class CImportEnumSections;
    virtual void Init(unsigned long isecNew, CObjFileBase* pobjNew, _IMAGE_SECTION_HEADER* pshNew);   // slot 0x11
};

class CImportContrib : public CCoffContrib {            // the section of an import object (cimportcontrib.obj)
    LTCG_ROOTS;
    friend class CImportEnumSections;
public:
    CImportContrib() : CCoffContrib(0, NULL, NULL) { f08 = true; }
    static void* __stdcall operator new(unsigned int cb);               // 0x416c70 (ccoffenumsections.obj)
private:
    virtual void Init(unsigned long isecNew, CObjFileBase* pobjNew, _IMAGE_SECTION_HEADER* pshNew);     // 0x421e70
};

class CCoffEnumSections : public IEnumContrib {
public:
    long cRef;                                          // 0x04
    _IMAGE_SECTION_HEADER* psecBase;                    // 0x08
    CObjFileBase* pobj;                                 // 0x0c
    unsigned long cEnum;                                // 0x10
    unsigned long iCur;                                 // 0x14
    CCoffContrib* pcache;                               // 0x18
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall Next(unsigned long celt, IObjectContrib** rgelt, unsigned long* pceltFetched);
};
class CImportEnumSections : public CCoffEnumSections {
    LTCG_ROOTS;
public:
    CImportContrib* pcacheImp;                          // 0x1c the one object handed out while nobody holds it
    virtual unsigned long __stdcall Release(void);                                                      // 0x421cc0
    virtual long __stdcall Next(unsigned long celt, IObjectContrib** rgelt, unsigned long* pceltFetched);   // 0x421d20
protected:
    bool FInit(void);                                                                                   // 0x421c30
};

// @ 0x00421c30 regs: this on the stack
bool CImportEnumSections::FInit(void)
{
    CImportContrib* pc = new CImportContrib;
    pcacheImp = pc;
    return pc != NULL;
}

// @ 0x00421cc0
unsigned long __stdcall CImportEnumSections::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0) {
        if (!fINCR)
            HeapFree(Heap::hheap, 0, pcacheImp);
        pobj->Release();
        HeapFree(Heap::hheap, 0, this);
    }
    return c;
}

// @ 0x00421d20
long __stdcall CImportEnumSections::Next(unsigned long celt, IObjectContrib** rgelt, unsigned long* pceltFetched)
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
            CImportContrib* pc = pcacheImp;
            if (pc->cRef == 0) {
                pc->Init(isec + 1, pobj, psecBase + isec);
                pc = pcacheImp;
            } else {
                pc = new CImportContrib;
                if (pc != NULL) {
                    pc->psh = psecBase + isec;
                    pc->pobj = pobj;
                    pc->cRef = 0;
                    pc->f08 = false;
                    pc->isec = isec + 1;
                }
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

// @ 0x00421e70
void CImportContrib::Init(unsigned long isecNew, CObjFileBase* pobjNew, _IMAGE_SECTION_HEADER* pshNew)
{
    pobj = pobjNew;
    psh = pshNew;
    cRef = 0;
    isec = isecNew;
}
