// ccoffcontrib.obj (link.exe 0x416250-0x416a90): CCoffContrib, the IObjectContrib view of one section header of an
// object file (size, relocations, line numbers, raw data), and the CLinkDataRO/CLinkDataRW buffers it hands out.
// First draft, status: ccoffcontrib.md.
#include "link.h"

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct MOD;
class CCoffContrib;
struct ILinkDataRO; struct ILinkDataRW;

extern "C" void* _ReturnAddress(void);

// A byte buffer handed out through ILinkDataRO / ILinkDataRW (0x14 bytes). Not freed when it points into a mapping.
class CLinkDataRO {
public:
    CLinkDataRO() : cRef(0), fWritable(false), fMapped(false), pb(NULL), cb(0) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);                 // 0x00
    virtual unsigned long __stdcall AddRef(void);                               // 0x04
    virtual unsigned long __stdcall Release(void);                              // 0x08
    virtual long __stdcall GetData(unsigned char** ppb, unsigned long* pcb);    // 0x0c
    virtual ~CLinkDataRO()                                                      // 0x4167c0 scalar deleting dtor
    {
        if (pb != NULL && !fMapped)
            HeapFree(Heap::hheap, 0, pb);
    }
    void Init(unsigned char* pbNew, unsigned int cbNew, bool fMappedNew, bool fWritableNew);   // 0x421f00
    void* malloc(unsigned int cbNew);                                           // 0x416a60
    unsigned long cRef;                 // 0x04
    bool fWritable;                     // 0x08
    bool fMapped;                       // 0x09 pb points into a mapped file region: don't free
    unsigned char* pb;                  // 0x0c
    unsigned int cb;                    // 0x10
};

class CLinkDataRW {
public:
    CLinkDataRW() : cRef(0), fWritable(false), pb(NULL), cb(0) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);                 // 0x00
    virtual unsigned long __stdcall AddRef(void);                               // 0x04
    virtual unsigned long __stdcall Release(void);                              // 0x08
    void* malloc(unsigned int cbNew);                                           // 0x416a60 (identical to CLinkDataRO's)
    unsigned long cRef;                 // 0x04
    bool fWritable;                     // 0x08
    unsigned char fPad;
    unsigned char* pb;                  // 0x0c
    unsigned int cb;                    // 0x10
};

// the object file behind a contribution (objfile.obj: CObjFileBase); the slots are the vtable's
class CObjFileBase {
public:
    virtual long __stdcall QueryInterface(const GUID&, void**);                 // 0x00
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual void __stdcall s3(void);
    virtual void __stdcall s4(void);
    virtual void __stdcall s5(void);
    virtual void __stdcall s6(void);
    virtual void __stdcall s7(void);
    virtual void __stdcall s8(void);
    virtual void __stdcall s9(void);
    virtual void IncrInit(unsigned long);                                       // 0x28
    virtual bool FInit(void);                                                   // 0x2c
    virtual bool FInitDummy(void);                                              // 0x30
    virtual void VerifyOpen(void);                                              // 0x34
    virtual void LoadStringTable(void);                                         // 0x38
    int fd;                             // 0x0c
    const wchar_t* szFile;              // 0x10
    unsigned long cbFile;               // 0x14
    union {                             // 0x18 the MOD
        unsigned __int64 tokMod;
        struct { MOD* pmod; unsigned long ulHiMod; };
    };
    unsigned long ibMember;             // 0x20
    unsigned char* pbStrTab;            // 0x24
    wchar_t* SzComNameObj(void);                                                // 0x480fc0
    bool FFetchContent(unsigned char* pb, unsigned long ib, unsigned long cb);  // 0x481200
};

struct MOD {
    char _pad[0xac];
    unsigned short flags;               // 0xac bit 11: no name
    wchar_t* SzComName(wchar_t* sz, unsigned int cch) const;                    // 0x480cd0
};

unsigned char* __stdcall PbMappedRegion(int fd, unsigned long ib, unsigned long cb);   // 0x415c20
const char* __stdcall SzObjSectionName(IMAGE_SECTION_HEADER* psh, unsigned char* pbStrTab);   // 0x4806a0

class CCoffContrib {
    LTCG_ROOTS;
public:
    virtual long __stdcall QueryInterface(const GUID&, void**);                 // 0x00
    virtual unsigned long __stdcall AddRef(void);                               // 0x04
    virtual unsigned long __stdcall Release(void);                              // 0x08
    virtual long __stdcall CbContents(unsigned long* pcb);                      // 0x416250
    virtual long __stdcall Characteristics(unsigned long* pdw);                 // 0x416270
    virtual long __stdcall CLineNo(unsigned long* pc);                          // 0x416290
    virtual long __stdcall CRelocs(unsigned long* pc);                          // 0x4162b0
    virtual long __stdcall ISection(unsigned long* pisec);                      // 0x4163d0
    virtual long __stdcall PbContents(unsigned char* pb, unsigned long cb, unsigned long* pcb);   // 0x4163f0
    virtual long __stdcall PbContentsRO(ILinkDataRO** pp);                      // 0x416440
    virtual long __stdcall PbContentsRW(ILinkDataRW** pp);                      // 0x416550
    virtual long __stdcall RgLineNo(ILinkDataRO** pp);                          // 0x4166c0
    virtual long __stdcall RgRelocs(ILinkDataRO** pp);                          // 0x416800
    virtual long __stdcall RgRelocsEx(unsigned char* pb, unsigned long cb);     // 0x416900
    virtual long __stdcall SzSectionName(ILinkDataRO** pp);                     // 0x416970
    virtual long __stdcall TkFile(unsigned __int64* ptk);                       // 0x416a20
    virtual long __stdcall VirtualAddress(unsigned long* prva);                 // 0x416a40
protected:
    IMAGE_RELOCATION* PImgRelocs(unsigned long crel, unsigned char* pbDest);    // 0x416600 regs: eax=crel esi=this
    unsigned long cRef;                         // 0x04
    bool fStatic;                               // 0x08 not heap allocated
    unsigned long isec;                         // 0x0c
    IMAGE_SECTION_HEADER* psh;                  // 0x10
    CObjFileBase* pobj;                         // 0x14
    static bool _fRelocsInUse;                  // 0x4a58cc
    static bool _fMappedRelocs;                 // 0x4a58cd
    static CLinkDataRO* _pldSecName;            // 0x4a5910
    static CLinkDataRO* _pldDataROAlt;          // 0x4a5914
    static CLinkDataRO* _pldDataRO;             // 0x4a5918
    static BLK _blkRelocs;                      // 0x4b2b80
};
bool CCoffContrib::_fRelocsInUse;
bool CCoffContrib::_fMappedRelocs;
CLinkDataRO* CCoffContrib::_pldSecName;
CLinkDataRO* CCoffContrib::_pldDataROAlt;
CLinkDataRO* CCoffContrib::_pldDataRO;
BLK CCoffContrib::_blkRelocs;

/* end of local declarations */

// the name of the module an object file belongs to, for messages (CObjFileBase::SzComNameObj inlined)
static __forceinline const wchar_t* SzNameObjInl(CObjFileBase* pobj)
{
    if (pobj->tokMod == 0)
        return pobj->szFile;
    MOD* pmod = pobj->pmod;
    if (pmod != NULL && !((pmod->flags >> 11) & 1)) {
        static wchar_t szBuf[512];
        return pmod->SzComName(szBuf, 512);
    }
    return NULL;
}

// @ 0x00416250
long __stdcall CCoffContrib::CbContents(unsigned long* pcb)
{
    *pcb = psh->SizeOfRawData;
    return 0;
}

// @ 0x00416270
long __stdcall CCoffContrib::Characteristics(unsigned long* pdw)
{
    *pdw = psh->Characteristics;
    return 0;
}

// @ 0x00416290
long __stdcall CCoffContrib::CLineNo(unsigned long* pc)
{
    *pc = psh->NumberOfLinenumbers;
    return 0;
}

// @ 0x004162b0
long __stdcall CCoffContrib::CRelocs(unsigned long* pc)
{
    *pc = 0;
    unsigned long crel = psh->NumberOfRelocations;
    if (psh->Characteristics & IMAGE_SCN_LNK_NRELOC_OVFL) {
        if (crel != 0xffff)
            Fatal(SzNameObjInl(pobj), 0x49f, crel);
        // the real count is in the first relocation's VirtualAddress
        pobj->VerifyOpen();
        unsigned char* pbRel = PbMappedRegion(pobj->fd, psh->PointerToRelocations + pobj->ibMember, 10);
        _fMappedRelocs = (pbRel != NULL);
        if (pbRel == NULL) {
            AllocBlk(&_blkRelocs, 10);
            pbRel = _blkRelocs.pb;
            if (!pobj->FFetchContent(pbRel, psh->PointerToRelocations, 10))
                Fatal(pobj->SzComNameObj(), LNK_INTERNALERR, _ReturnAddress());
        }
        crel = *(unsigned long*)pbRel;
        if (crel < 0xffff)
            Fatal(pobj->SzComNameObj(), 0x49f, crel);
    }
    *pc = crel;
    return 0;
}

// @ 0x004163d0
long __stdcall CCoffContrib::ISection(unsigned long* pisec)
{
    *pisec = isec;
    return 0;
}

// @ 0x004163f0
long __stdcall CCoffContrib::PbContents(unsigned char* pb, unsigned long cb, unsigned long* pcb)
{
    if (cb < psh->SizeOfRawData) {
        *pcb = 0;
        return 0x80070057;      // E_INVALIDARG
    }
    unsigned long cbData = psh->SizeOfRawData;
    *pcb = cbData;
    pobj->FFetchContent(pb, psh->PointerToRawData, cbData);
    return 0;
}

// @ 0x00416440
long __stdcall CCoffContrib::PbContentsRO(ILinkDataRO** pp)
{
    unsigned long cbData = psh->SizeOfRawData;
    if (cbData != 0 && psh->PointerToRawData == 0)
        return 0x80004005;      // E_FAIL
    // reuse one of the two cached buffers when it has no other users
    CLinkDataRO* pld = _pldDataRO;
    if (pld->cRef != 0) {
        pld = _pldDataROAlt;
        if (pld->cRef != 0)
            pld = new CLinkDataRO;
    }
    *pp = NULL;
    bool fMapped = false;
    unsigned char* pbData = NULL;
    if (cbData != 0) {
        pobj->VerifyOpen();
        pbData = PbMappedRegion(pobj->fd, psh->PointerToRawData + pobj->ibMember, cbData);
        fMapped = (pbData != NULL);
        if (pbData == NULL) {
            pbData = (unsigned char*)pld->malloc(cbData);
            pobj->FFetchContent(pbData, psh->PointerToRawData, cbData);
        }
    }
    pld->Init(pbData, cbData, fMapped, false);
    pld->AddRef();
    *pp = (ILinkDataRO*)pld;
    return 0;
}

// @ 0x00416550
long __stdcall CCoffContrib::PbContentsRW(ILinkDataRW** pp)
{
    unsigned char* pbData = NULL;
    *pp = NULL;
    CLinkDataRW* pld = new CLinkDataRW;
    unsigned long cbData = psh->SizeOfRawData;
    if (cbData != 0) {
        pobj->VerifyOpen();
        pld->cb = cbData;
        pbData = (unsigned char*)pld->malloc(cbData);
        pobj->FFetchContent(pbData, psh->PointerToRawData, cbData);
    }
    pld->fWritable = true;
    pld->cb = cbData;
    pld->pb = pbData;
    pld->AddRef();
    *pp = (ILinkDataRW*)pld;
    return 0;
}

// @ 0x00416600 regs: eax=crel esi=this
IMAGE_RELOCATION* CCoffContrib::PImgRelocs(unsigned long crel, unsigned char* pbDest)
{
    pobj->VerifyOpen();
    unsigned char* pb = NULL;
    if (pbDest == NULL)
        pb = PbMappedRegion(pobj->fd, psh->PointerToRelocations + pobj->ibMember, crel * 10);
    _fMappedRelocs = (pb != NULL);
    if (pb == NULL) {
        pb = pbDest;
        if (pb == NULL) {
            AllocBlk(&_blkRelocs, crel * 10);
            pb = _blkRelocs.pb;
        }
        pobj->FFetchContent(pb, psh->PointerToRelocations, crel * 10);
    }
    return (IMAGE_RELOCATION*)pb;
}

// @ 0x00416680
unsigned long __stdcall CCoffContrib::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0 && !fStatic && !fINCR)
        HeapFree(Heap::hheap, 0, this);
    return cRef;
}

// @ 0x004166c0
long __stdcall CCoffContrib::RgLineNo(ILinkDataRO** pp)
{
    *pp = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    unsigned int cbLines = psh->NumberOfLinenumbers * sizeof(IMAGE_LINENUMBER);
    unsigned char* pbLines = (unsigned char*)pld->malloc(cbLines);
    if (!pobj->FFetchContent(pbLines, psh->PointerToLinenumbers, cbLines)) {
        delete pld;
        return 0x80004005;      // E_FAIL
    }
    pld->fMapped = false;
    if (pld->pb == NULL)
        memcpy(pld->malloc(cbLines), pbLines, pld->cb);
    pld->AddRef();
    *pp = (ILinkDataRO*)pld;
    return 0;
}

// @ 0x004167c0 (CLinkDataRO's scalar deleting destructor: defined in the class above)

// @ 0x00416800
long __stdcall CCoffContrib::RgRelocs(ILinkDataRO** pp)
{
    *pp = NULL;
    CLinkDataRO* pld = new CLinkDataRO;
    _fRelocsInUse = true;
    unsigned long crel;
    if (CRelocs(&crel) < 0)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    pobj->VerifyOpen();
    unsigned char* pb = PbMappedRegion(pobj->fd, psh->PointerToRelocations + pobj->ibMember, crel * 10);
    _fMappedRelocs = (pb != NULL);
    if (pb == NULL) {
        AllocBlk(&_blkRelocs, crel * 10);
        pb = _blkRelocs.pb;
        pobj->FFetchContent(pb, psh->PointerToRelocations, crel * 10);
    }
    pld->cb = crel * 10;
    pld->fMapped = true;
    pld->pb = pb;
    pld->AddRef();
    *pp = (ILinkDataRO*)pld;
    return 0;
}

// @ 0x00416900
long __stdcall CCoffContrib::RgRelocsEx(unsigned char* pb, unsigned long cb)
{
    unsigned long crel;
    if (CRelocs(&crel) < 0)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    if (pb != NULL && cb >= crel * 10) {
        IMAGE_RELOCATION* prel = PImgRelocs(crel, pb);
        memcpy(pb, prel, crel * 10);
        return 0;
    }
    return 0x80070057;          // E_INVALIDARG
}

// @ 0x00416970
long __stdcall CCoffContrib::SzSectionName(ILinkDataRO** pp)
{
    CLinkDataRO* pld = _pldSecName;
    *pp = NULL;
    if (pld->cRef != 0)
        pld = new CLinkDataRO;
    if (pobj->pbStrTab == NULL)
        pobj->LoadStringTable();
    const char* szName = SzObjSectionName(psh, pobj->pbStrTab);
    pld->cb = strlen(szName) + 1;
    pld->fMapped = true;
    pld->pb = (unsigned char*)szName;
    pld->AddRef();
    *pp = (ILinkDataRO*)pld;
    return 0;
}

// @ 0x00416a20
long __stdcall CCoffContrib::TkFile(unsigned __int64* ptk)
{
    *ptk = pobj->tokMod;
    return 0;
}

// @ 0x00416a40
long __stdcall CCoffContrib::VirtualAddress(unsigned long* prva)
{
    *prva = psh->VirtualAddress;
    return 0;
}

// @ 0x00416a60 regs: eax=cb esi=this
void* CLinkDataRO::malloc(unsigned int cbNew)
{
    cb = cbNew;
    pb = (unsigned char*)PvAllocInl(cbNew);
    return pb;
}

// @ 0x00416a60 regs: eax=cb esi=this (identical to CLinkDataRO::malloc: ICF)
void* CLinkDataRW::malloc(unsigned int cbNew)
{
    cb = cbNew;
    pb = (unsigned char*)PvAllocInl(cbNew);
    return pb;
}
