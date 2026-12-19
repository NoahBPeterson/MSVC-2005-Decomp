// cmetaerror.obj (link.exe 0x430a20-0x430bb6): CMetaError, the IMetaDataError callback the metadata merge reports
// errors to: each error counts against the limit of 100 and goes to CorError, warnings to CorWarning.
// Status: cmetaerror.md.
#include "link.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */
struct MOD;
void __stdcall CorError(MOD* pmod, unsigned int, long hr);          // 0x429dd0 (cor.obj) the middle parameter is unused
void __stdcall CorWarning(MOD* pmod, unsigned int, long hr);        // 0x429e50 (cor.obj)
extern "C" const GUID IID_IMetaDataError;                           // 0x40176c

struct IMetaDataError {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;                   // +0x04
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall OnError(long hr, unsigned int tk) = 0;
};
class CMetaError : public IMetaDataError {              // (cor.obj creates it on the heap)
public:
    int cRef;                                           // 0x04
    MOD* pmod;                                          // 0x08
    static unsigned int m_cerror;                       // 0x4a59ac errors reported so far
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);    // 0x430a20
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall OnError(long hr, unsigned int tk);               // 0x430b70
};

// @ 0x00430a20
long __stdcall CMetaError::QueryInterface(const GUID& riid, void** ppv)
{
    if (memcmp(&riid, &IID_IMetaDataError, sizeof(GUID)) == 0 || memcmp(&riid, &IID_IUnknown, sizeof(GUID)) == 0) {
        *ppv = this;
        AddRef();
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// @ 0x00430b70
long __stdcall CMetaError::OnError(long hr, unsigned int tk)
{
    if (hr < 0) {
        CorError(pmod, tk, hr);
        m_cerror++;
        if (m_cerror == 100)
            Fatal(NULL, 0x4e7);
    } else {
        CorWarning(pmod, tk, hr);
    }
    return S_OK;
}
