// clinkdataro.obj (link.exe 0x421e90-0x421fe0): CLinkDataRO, a COM wrapper around a byte buffer (the raw data of a
// section, or its relocations): owned and freed with it, or external and left alone. CLinkDataRW::GetDataPointer
// shares the body of CLinkDataRO's (ICF). Status: clinkdataro.md.
#include "link.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */

struct __declspec(uuid("0ce9b320-ae0f-11d1-a719-0060083e8c78")) ILinkDataRO {          // read-only raw data of a section
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetDataPointer(unsigned char**, int*) = 0;
};
struct __declspec(uuid("db97c491-ae41-11d1-a719-0060083e8c78")) ILinkDataRW {          // read-write raw data of a section
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetDataPointer(unsigned char**, int*) = 0;
};

class CLinkDataRO : public ILinkDataRO {                // 0x14 bytes
public:
    long cRef;                                          // 0x04
    bool fStatic;                                       // 0x08 never deleted by Release
    bool fExternal;                                     // 0x09 the buffer belongs to someone else
    unsigned char* pb;                                  // 0x0c
    int cb;                                             // 0x10
    ~CLinkDataRO();                                                                 // 0x421e90
    void Init(unsigned char* pbSrc, unsigned int cbSrc, bool fExternalNew, bool f2);    // 0x421f00
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);            // 0x421f60
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                                  // 0x421fc0
    virtual long __stdcall GetDataPointer(unsigned char** ppb, int* pcb);           // 0x421ec0
};
class CLinkDataRW : public ILinkDataRW {                // 0x14 bytes
public:
    long cRef;                                          // 0x04
    bool fExternal;                                     // 0x08 the buffer belongs to someone else
    unsigned char* pb;                                  // 0x0c
    int cb;                                             // 0x10
    virtual long __stdcall GetDataPointer(unsigned char** ppb, int* pcb);           // 0x421ec0 (ICF alias)
};

// @ 0x00421e90 regs: eax=this
CLinkDataRO::~CLinkDataRO()
{
    if (pb != NULL && !fExternal)
        HeapFree(Heap::hheap, 0, pb);
}

// @ 0x00421ec0
long __stdcall CLinkDataRO::GetDataPointer(unsigned char** ppb, int* pcb)
{
    *ppb = pb;
    *pcb = cb;
    if ((pb == NULL) != (cb == 0))
        return E_UNEXPECTED;
    return S_OK;
}
// @ 0x00421ec0
long __stdcall CLinkDataRW::GetDataPointer(unsigned char** ppb, int* pcb)
{
    *ppb = pb;
    *pcb = cb;
    if ((pb == NULL) != (cb == 0))
        return E_UNEXPECTED;
    return S_OK;
}

// @ 0x00421f00 regs: eax=cbSrc esi=this edi=pbSrc, fExternalNew on the stack (f2 unused)
void CLinkDataRO::Init(unsigned char* pbSrc, unsigned int cbSrc, bool fExternalNew, bool)
{
    if (fExternalNew) {
        fExternal = true;
        cb = cbSrc;
        pb = pbSrc;
        return;
    }
    fExternal = false;
    if (pb == NULL) {
        cb = cbSrc;
        pb = (unsigned char*)PvAllocInl(cbSrc);
        memcpy(pb, pbSrc, cb);
    }
}

// @ 0x00421f60
long __stdcall CLinkDataRO::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, __uuidof(ILinkDataRO))) {
        *ppv = this;
        if (*ppv != NULL) {
            AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}

// @ 0x00421fc0
unsigned long __stdcall CLinkDataRO::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0 && !fStatic)
        delete this;
    return c;
}
