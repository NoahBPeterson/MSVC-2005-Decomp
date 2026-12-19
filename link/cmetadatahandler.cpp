// cmetadatahandler.obj (link.exe 0x4307a0-0x430a1d): CMetadataHandler, the object the metadata merge calls back
// through two interfaces: IHostFilter (MarkToken: colour a token as used) and IMapToken (token remapping, whose
// Map slot lives elsewhere). Status: cmetadatahandler.md.
#include "link.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */
struct ST;
bool __stdcall ColorTkEmit(ST* pst, unsigned int tk);               // 0x497850 (tce.obj)
extern "C" const GUID IID_IHostFilter;                              // 0x4017bc
extern "C" const GUID IID_IMapToken;                                // 0x40177c

struct IHostFilter {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall MarkToken(unsigned int tk) = 0;
};
struct IMapToken {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall Map(unsigned int tkImp, unsigned int tkEmit) = 0;
};
template <class K> class HashClassCRC { };
template <class K, class V, class H> class Map {        // 0x34 bytes
public:
    ~Map();                                             // 0x47a170 regs: esi=this
    char _p[0x34];
};
struct IMAGE_ {                                         // the image being linked (only the field used here)
    union {
        char _size[0x254];
        struct { char _p[0x250]; ST* pst; };            // 0x250 the symbol table
    };
};

class CMetadataHandler : public IHostFilter, public IMapToken {
public:
    ::Map<unsigned int, unsigned int, HashClassCRC<unsigned int> > mapTok;   // 0x08 token map (the IMapToken half is at 0x04)
    IMAGE_* pimage;                                     // 0x3c
    long cRef;                                          // 0x40
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);    // 0x4307a0
    virtual unsigned long __stdcall AddRef(void);                           // 0x4309c0
    virtual unsigned long __stdcall Release(void);                          // 0x4309d0
    virtual long __stdcall MarkToken(unsigned int tk);                      // 0x430a00
    virtual long __stdcall Map(unsigned int tkImp, unsigned int tkEmit);    // (elsewhere)
};

// @ 0x004307a0
long __stdcall CMetadataHandler::QueryInterface(const GUID& riid, void** ppv)
{
    if (memcmp(&riid, &IID_IHostFilter, sizeof(GUID)) == 0) {
        IHostFilter* p = this;
        *ppv = p;
        p->AddRef();
        return S_OK;
    }
    if (memcmp(&riid, &IID_IMapToken, sizeof(GUID)) == 0) {
        IMapToken* p = this;
        *ppv = p;
        p->AddRef();
        return S_OK;
    }
    if (memcmp(&riid, &IID_IUnknown, sizeof(GUID)) == 0) {
        IHostFilter* p = this;
        *ppv = p;
        p->AddRef();
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// @ 0x004309c0
unsigned long __stdcall CMetadataHandler::AddRef(void)
{
    return ++cRef;
}

// @ 0x004309d0
unsigned long __stdcall CMetadataHandler::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0) {
        mapTok.~Map();
        HeapFree(Heap::hheap, 0, this);
    }
    return c;
}

// @ 0x00430a00
long __stdcall CMetadataHandler::MarkToken(unsigned int tk)
{
    ColorTkEmit(pimage->pst, tk);
    return S_OK;
}
