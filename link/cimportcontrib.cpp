// cimportcontrib.obj (link.exe 0x4218d0-0x421c30): CImportContrib, the section of an import object (short-form
// import library member): the section's bytes and relocations are not stored in the object but generated on
// demand by the CImplib emitter selected by the section's kind. Status: cimportcontrib.md.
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
protected:
    static bool _fRelocsInUse;                          // 0x4a58cc
    static bool _fMappedRelocs;                         // 0x4a58cd
    static BLK _blkRelocs;                              // 0x4b2b80
};

struct ILinkDataRO {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetDataPointer(unsigned char**, int*) = 0;
};
struct ILinkDataRW {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetDataPointer(unsigned char**, int*) = 0;
};
class CLinkDataRO : public ILinkDataRO {                // 0x14 bytes (clinkdataro.obj)
public:
    long cRef;                                          // 0x04
    bool fStatic;                                       // 0x08
    bool fExternal;                                     // 0x09 the buffer belongs to someone else
    unsigned char* pb;                                  // 0x0c
    int cb;                                             // 0x10
    CLinkDataRO() : cRef(0), fStatic(false), fExternal(false), pb(NULL), cb(0) { }
    void* malloc(unsigned int cbAlloc);                                             // 0x416a60 regs: eax=cbAlloc (this unused)
    void Init(unsigned char* pbSrc, unsigned int cbSrc, bool fExternalNew, bool f2);    // 0x421f00
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall GetDataPointer(unsigned char**, int*);
};
class CLinkDataRW : public ILinkDataRW {                // 0x14 bytes (clinkdatarw.obj)
public:
    long cRef;                                          // 0x04
    bool fExternal;                                     // 0x08
    unsigned char* pb;                                  // 0x0c
    int cb;                                             // 0x10
    CLinkDataRW() : cRef(0), fExternal(false), pb(NULL), cb(0) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall GetDataPointer(unsigned char**, int*);
};

// CImplib's emitter tables (cimplib.obj): indexed by the section's kind byte, called on the import's CImplib
struct ImportData;
class CImplib {
    LTCG_ROOTS;
    friend class CImportContrib;
    static void (CImplib::* const _rgpfnEmitData[])(ImportData*, unsigned char*, unsigned long);        // 0x402ab8
    static void (CImplib::* const _rgpfnEmitRelocs[])(ImportData*, unsigned char*, unsigned long);      // 0x402b58
};

// the import object's CObjFileBase, by offset: per-section kind bytes at 0x58f, the ImportData at 0x5b4, its CImplib at 0x5fc
#define OBJ_KIND(pobj, isec)   (*((unsigned char*)(pobj) + 0x58f + (isec)))
#define OBJ_IDATA(pobj)        ((ImportData*)((unsigned char*)(pobj) + 0x5b4))
#define OBJ_IMPLIB(pobj)       (*(CImplib**)((unsigned char*)(pobj) + 0x5fc))

class CImportContrib : public CCoffContrib {            // the section of an import object
    LTCG_ROOTS;
public:
    virtual long __stdcall PbContents(unsigned char* pb, unsigned long cbBuf, unsigned long* pcb);     // 0x4218d0
    virtual long __stdcall PbContentsRO(ILinkDataRO** ppdata);                                          // 0x421930
    virtual long __stdcall PbContentsRW(ILinkDataRW** ppdata);                                          // 0x421a20
    virtual long __stdcall RgRelocs(ILinkDataRO** ppdata);                                              // 0x421b00
    virtual long __stdcall RgRelocsEx(unsigned char* pb, unsigned long cb);                             // 0x421bd0
};

// @ 0x004218d0
long __stdcall CImportContrib::PbContents(unsigned char* pb, unsigned long cbBuf, unsigned long* pcb)
{
    unsigned long cb = psh->SizeOfRawData;
    if (cbBuf < cb) {
        *pcb = 0;
        return E_INVALIDARG;
    }
    *pcb = cb;
    (OBJ_IMPLIB(pobj)->*CImplib::_rgpfnEmitData[OBJ_KIND(pobj, isec)])(OBJ_IDATA(pobj), pb, cb);
    return S_OK;
}

// @ 0x00421930
long __stdcall CImportContrib::PbContentsRO(ILinkDataRO** ppdata)
{
    *ppdata = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    unsigned long cb = psh->SizeOfRawData;
    pld->cb = cb;
    unsigned char* pbTmp = (unsigned char*)PvAllocInl(cb);
    pld->pb = pbTmp;
    (OBJ_IMPLIB(pobj)->*CImplib::_rgpfnEmitData[OBJ_KIND(pobj, isec)])(OBJ_IDATA(pobj), pbTmp, cb);
    pld->fExternal = false;
    if (pld->pb == NULL) {
        pld->cb = cb;
        pld->pb = (unsigned char*)PvAllocInl(cb);
        memcpy(pld->pb, pbTmp, pld->cb);
    }
    pld->AddRef();
    *ppdata = pld;
    return S_OK;
}

// @ 0x00421a20
long __stdcall CImportContrib::PbContentsRW(ILinkDataRW** ppdata)
{
    *ppdata = NULL;
    CLinkDataRW* pld = new CLinkDataRW;
    unsigned long cb = psh->SizeOfRawData;
    pld->cb = cb;
    unsigned char* pbTmp = (unsigned char*)PvAllocInl(cb);
    pld->pb = pbTmp;
    (OBJ_IMPLIB(pobj)->*CImplib::_rgpfnEmitData[OBJ_KIND(pobj, isec)])(OBJ_IDATA(pobj), pbTmp, cb);
    pld->fExternal = false;
    if (pld->pb == NULL && cb != 0) {
        pld->cb = cb;
        pld->pb = (unsigned char*)((CLinkDataRO*)pld)->malloc(cb);
        memcpy(pld->pb, pbTmp, pld->cb);
    }
    pld->AddRef();
    *ppdata = pld;
    return S_OK;
}

// @ 0x00421b00
long __stdcall CImportContrib::RgRelocs(ILinkDataRO** ppdata)
{
    *ppdata = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    unsigned long cb = psh->NumberOfRelocations * 10;
    if (cb != 0) {
        _fRelocsInUse = true;
        _fMappedRelocs = false;
        AllocBlk(&_blkRelocs, cb);
        unsigned char* pbReloc = _blkRelocs.pb;
        (OBJ_IMPLIB(pobj)->*CImplib::_rgpfnEmitRelocs[OBJ_KIND(pobj, isec)])(OBJ_IDATA(pobj), pbReloc, cb);
        pld->fExternal = true;
        pld->cb = psh->NumberOfRelocations * 10;
        pld->pb = pbReloc;
    }
    pld->AddRef();
    *ppdata = pld;
    return S_OK;
}

// @ 0x00421bd0
long __stdcall CImportContrib::RgRelocsEx(unsigned char* pb, unsigned long cb)
{
    unsigned long cbReloc = psh->NumberOfRelocations * 10;
    if (pb == NULL || cb < cbReloc)
        return E_INVALIDARG;
    if (cbReloc != 0) {
        _fMappedRelocs = false;
        (OBJ_IMPLIB(pobj)->*CImplib::_rgpfnEmitRelocs[OBJ_KIND(pobj, isec)])(OBJ_IDATA(pobj), pb, cbReloc);
    }
    return S_OK;
}
