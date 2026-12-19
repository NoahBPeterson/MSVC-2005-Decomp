// clinknotify.obj (link.exe 0x4220a0-0x4225a0): CLinkNotify, the ILinkNotify callback the LTCG back end (c2.dll) is
// given: it reports compiler errors (OnError, with the module names resolved) and drives the "n% remaining"
// progress line (OnStatus). Compiled /EHsc is not needed. Status: clinknotify.md.
#include "link.h"
#include <objbase.h>
#include <oleauto.h>
#include <time.h>

/* local declarations: to merge into the shared headers */

struct MOD {
    unsigned short* SzComName(unsigned short* sz, unsigned int cch) const;      // 0x480cd0
};
class IMAGE {
public:
    union { char _size[0x3d0]; struct { char _p[0x18c]; unsigned long flags18c; }; }; // 0x18c bit 1: no multiple-definition errors
};
enum TOOL_TYPE { TOOL_LINK = 1, TOOL_LIB = 2, TOOL_EDIT = 3, TOOL_DUMPBIN = 4, TOOL_LINK_ALT = 5 };   // [I] 5: the LTCG link

// the error report the back end hands to OnError (an interface of c2.dll's); slots from the calls
struct ILinkError2 {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;                          // 0x08
    virtual long __stdcall GetType(unsigned long* ptype) = 0;                   // 0x0c 0 multiply defined, 1 warning, 2-5 text
    virtual long __stdcall GetMod1(MOD** ppmod) = 0;                            // 0x10
    virtual long __stdcall GetMod2(MOD** ppmod) = 0;                            // 0x14
    virtual long __stdcall GetText(BSTR* pbstr) = 0;                            // 0x18
    virtual long __stdcall GetExtra(unsigned long* pdw) = 0;                    // 0x1c
};

unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool fDemangle);   // 0x430bc0
extern bool fMultipleDefinitions;       // 0x4a5a6f
extern TOOL_TYPE Tool;                  // 0x4a5e94
extern bool g_fLTCGStatus;              // 0x4b2b4f
void __stdcall FreePv(void* pv);        // 0x412260 (operator delete[] shares it)

class CLinkNotify {
public:
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);        // 0x4220a0
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall OnError(ILinkError2* perr);                          // 0x422110
    virtual long __stdcall OnStatus(unsigned long cDone, unsigned long cTotal); // 0x422370
    unsigned long f04;
    IMAGE* pimage;                      // 0x08
    unsigned long cErrors;              // 0x0c
};

/* end of local declarations */

// c0c21495-7642-4e6b-8181-94ca7789b241 (0x403c60): ILinkNotify
static const GUID IID_ILinkNotify_ =
    { 0xc0c21495, 0x7642, 0x4e6b, { 0x81, 0x81, 0x94, 0xca, 0x77, 0x89, 0xb2, 0x41 } };

// state of the progress line (file statics, .data / .bss)
static int s_msLast = -100000;          // 0x4a5454 the estimate last shown, in ms
static int s_pctLast = -1;              // 0x4a5458
static int s_cHold = 20;                // 0x4a545c updates to skip before the estimate is shown again
static int s_cSpin;                     // 0x4b2fd0 the spinner phase
static int s_tickStart;                 // 0x4b2fd4 clock() at the first update

// @ 0x004220a0
long __stdcall CLinkNotify::QueryInterface(const GUID& riid, void** ppv)
{
    if (IsEqualGUID(riid, IID_ILinkNotify_)) {
        *ppv = this;
        AddRef();
        return 0;
    }
    if (IsEqualGUID(riid, IID_IUnknown)) {
        *ppv = this;
        AddRef();
        return 0;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// @ 0x00422110
long __stdcall CLinkNotify::OnError(ILinkError2* perr)
{
    if (perr == NULL)
        return E_INVALIDARG;
    unsigned long type;
    if (perr->GetType(&type) < 0) {
        perr->Release();
        return E_FAIL;
    }
    unsigned short szA[0x200], szB[0x200];
    BSTR bstr;
    switch (type) {
    case 0: {                                           // a symbol defined in two modules
        MOD* pmod1 = NULL;
        MOD* pmod2;
        if (perr->GetMod1(&pmod1) < 0 || perr->GetMod2(&pmod2) < 0 || perr->GetText(&bstr) < 0) {
            perr->Release();
            return E_FAIL;
        }
        pmod1->SzComName(szA, 0x200);
        pmod2->SzComName(szB, 0x200);
        char* szUtf8 = SzUtf8Dup(bstr);
        unsigned short* szSym = SzOutputSymbolName(szUtf8, true);
        if (!(pimage->flags18c & 2) && Tool == 5)
            Error(szB, 0x7d5, szSym, szA);
        else
            Warning(szB, 0xfa6, szSym, szA);
        fMultipleDefinitions = true;
        FreePv(szSym);
        FreePv(szUtf8);
        SysFreeString(bstr);
        return 0;
    }
    case 1: {                                           // a warning about one module
        MOD* pmod = NULL;
        unsigned long dw;
        if (perr->GetMod1(&pmod) < 0 || perr->GetExtra(&dw) < 0 || perr->GetText(&bstr) < 0) {
            perr->Release();
            return E_FAIL;
        }
        pmod->SzComName(szB, 0x200);
        Warning(szB, 0xfee, bstr, dw);
        SysFreeString(bstr);
        return 0;
    }
    case 4:
    case 5:
        cErrors++;
        // fall through
    case 2:
    case 3:
        if (perr->GetText(&bstr) < 0) {
            perr->Release();
            return E_FAIL;
        }
        StdOutPuts(bstr);
        StdOutFlush();
        if (type == 5 || cErrors >= 100)
            Fatal(NULL, 0x4e9);
        SysFreeString(bstr);
        return 0;
    default:
        perr->Release();
        return E_FAIL;
    }
}

// @ 0x00422370
long __stdcall CLinkNotify::OnStatus(unsigned long cDone, unsigned long cTotal)
{
    if (!g_fLTCGStatus)
        return 0;
    if (cDone == 0 || s_tickStart == 0) {
        s_tickStart = clock();
        return 0;
    }
    if (cTotal == 0)
        return E_INVALIDARG;
    int tickNow = clock();
    unsigned int pct = cDone * 100 / cTotal;
    unsigned __int64 ms = (unsigned __int64)((unsigned int)((tickNow - s_tickStart) * 1000) / cDone) * (cTotal - cDone);
    int msLeft = (int)((__int64)ms / 1000) + 999;
    if (msLeft >= s_msLast && msLeft < s_msLast + 10000)
        msLeft = s_msLast;                              // don't let the estimate jitter
    if (pct != (unsigned int)s_pctLast || s_msLast != msLeft) {
        s_msLast = msLeft;
        s_pctLast = pct;
        if (s_cHold == 0 || --s_cHold == 0) {
            int min = (msLeft / 1000) / 60;
            int sec = (msLeft / 1000) % 60;
            if (min >= 5)
                StdOutPrintf(L"  %3d%%  %d minutes remaining           \r", pct, min);
            else if (min == 0)
                StdOutPrintf(L"  %3d%%  %2d second%c remaining              \r", pct, sec, sec != 1 ? 's' : ' ');
            else
                StdOutPrintf(L"  %3d%%  %d minute%c %2d second%c remaining  \r", pct, min, min != 1 ? 's' : ' ', sec,
                             sec != 1 ? 's' : ' ');
        } else {
            StdOutPrintf(L"  %3d%%\r", pct);
        }
    }
    if ((int)pct >= 100) {
        StdOutPrintf(L"  \r");
        StdOutFlush();
        return 0;
    }
    switch (s_cSpin++ & 3) {                            // the spinner
    case 0: StdOutPrintf(L" |\r"); break;
    case 1: StdOutPrintf(L" /\r"); break;
    case 2: StdOutPrintf(L" -\r"); break;
    case 3: StdOutPrintf(L" \\\r"); break;
    }
    StdOutFlush();
    return 0;
}
