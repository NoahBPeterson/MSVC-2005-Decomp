// cpp.obj (link.exe 0x430bc0-0x430ec3): SzOutputSymbolName, the display form of a symbol name for messages: strips
// the import/thunk prefix (__imp_, __t2m@, __mep@, __m2mep@), undecorates C++ names (__unDNameEx) and prints them as
// `"undecorated" (decorated)` or `decorated (undecorated)`, returning a wide-character copy. Status: cpp.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
extern "C" char* __cdecl __unDNameEx(char* outputString, const char* name, int maxStringLength,
                                     void* (__cdecl* pAlloc)(size_t), void (__cdecl* pFree)(void*),
                                     char* (__cdecl* pGetParameter)(long), unsigned long disableFlags);
unsigned short* __stdcall WszDupUtf8(const char* sz);               // 0x47d860 regs: ebx=sz (strdup + widen)

// @ 0x00430bc0
unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool fQuote)
{
    // the recognised prefixes (a function-local table: initialised on first use)
    static const struct PREFIX {
        const char* szPrefix;       // 0x00
        unsigned int cchPrefix;     // 0x04
        const char* szDesc;         // 0x08 what to print for it
        unsigned int cchDesc;       // 0x0c
    } rgprefix[4] = {
        { "__imp_",  6, "__declspec(dllimport) ", 0x16 },
        { "__t2m@",  6, "[T2M] ", 6 },
        { "__mep@",  6, "[MEP] ", 6 },
        { "__m2mep@", 8, "[M2MEP] ", 8 },
    };

    const PREFIX* ppfx = NULL;
    const char* szName = sz;
    for (unsigned int i = 0; i < 4; i++) {
        if (strncmp(sz, rgprefix[i].szPrefix, rgprefix[i].cchPrefix) == 0) {
            ppfx = &rgprefix[i];
            if (ppfx != NULL)
                szName = sz + ppfx->cchPrefix;
            break;
        }
    }

    bool fEntry = strncmp(szName, ".", 1) == 0;         // a leading '.' marks the function entry
    if (fEntry)
        szName++;

    if (*szName != '?') {
        // plain C name: just widen it (UTF-8)
        int cch = strlen(sz) + 1;
        wchar_t* wsz = (wchar_t*)HeapAlloc(Heap::hheap, 0, cch * 2);
        if (wsz == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (MultiByteToWideChar(CP_UTF8, 0, sz, cch, wsz, cch) == 0)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        return wsz;
    }

    char* szUndec = __unDNameEx(NULL, szName, 0, malloc, free, NULL, 0x20800);
    if (szUndec == NULL)
        return WszDupUtf8(sz);

    size_t cbExtra = 0;
    if (ppfx != NULL)
        cbExtra = ppfx->cchDesc;
    if (fEntry)
        cbExtra += 8;

    size_t cb;
    if (fQuote)
        cb = strlen(szUndec) + strlen(sz) + cbExtra + 6;
    else
        cb = strlen(sz) + strlen(szUndec) + cbExtra + 4;

    char* szBuf = (char*)HeapAlloc(Heap::hheap, 0, cb);
    if (szBuf == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);

    if (fQuote) {
        strcpy_s(szBuf, cb, "\"");
    } else {
        strcpy_s(szBuf, cb, sz);
        strcat_s(szBuf, cb, " (");
    }
    if (ppfx != NULL)
        strcat_s(szBuf, cb, ppfx->szDesc);
    if (fEntry)
        strcat_s(szBuf, cb, "[Entry] ");
    strcat_s(szBuf, cb, szUndec);
    if (fQuote) {
        strcat_s(szBuf, cb, "\" (");
        strcat_s(szBuf, cb, sz);
    }
    strcat_s(szBuf, cb, ")");
    free(szUndec);

    unsigned short* wszRet = WszDupUtf8(szBuf);
    HeapFree(Heap::hheap, 0, szBuf);
    return wszRet;
}
