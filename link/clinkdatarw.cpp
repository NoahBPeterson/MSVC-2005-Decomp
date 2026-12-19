// clinkdatarw.obj (link.exe 0x421ff0-0x422098): CLinkDataRW, the read-write twin of CLinkDataRO (same buffer
// wrapper, own IID and a Release that frees the buffer itself). Status: clinkdatarw.md.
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

class CLinkDataRW : public ILinkDataRW {                // 0x14 bytes
public:
    long cRef;                                          // 0x04
    bool fExternal;                                     // 0x08 the buffer belongs to someone else
    unsigned char* pb;                                  // 0x0c
    int cb;                                             // 0x10
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);            // 0x421ff0
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);                                  // 0x422050
    virtual long __stdcall GetDataPointer(unsigned char** ppb, int* pcb);
};

// @ 0x00421ff0
long __stdcall CLinkDataRW::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (IsEqualGUID(riid, IID_IUnknown) || IsEqualGUID(riid, __uuidof(ILinkDataRW))) {
        *ppv = this;
        if (*ppv != NULL) {
            AddRef();
            return S_OK;
        }
    }
    return E_NOINTERFACE;
}

// @ 0x00422050
unsigned long __stdcall CLinkDataRW::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0) {
        if (pb != NULL && !fExternal)
            HeapFree(Heap::hheap, 0, pb);
        HeapFree(Heap::hheap, 0, this);
    }
    return c;
}
