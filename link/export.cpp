// export.obj (link.exe 0x44dc00-0x44e693): the /EXPORT: option and the .def EXPORTS directives. ParseExportDirective
// splits "name[=internal][,@ordinal[,NONAME]][,DATA|PRIVATE]" and hands it to AddExportToSymbolTable, which enters the
// export in the symbol table of the import library being built (a pseudo module and contribution carry the
// definitions), FSameExport compares a repeated export against the first one, and WarnExports warns about names that
// are special for COM DLLs. First draft, status: export.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

class IMAGE;
struct LIB;
struct MOD;
struct CON;
struct GRP;
struct ST;
struct IObjFile2;
enum EMODE { EMODE_CODE = 0, EMODE_CONSTANT = 1, EMODE_DATA = 2, EMODE_PRIVATE = 3 };

// EXTERNAL.flags as the export code uses it
#define EXT_DEFINED     0x00000001
#define EXT_CONSTANT    0x00000008      // EXPORTS name CONSTANT (EMODE_CONSTANT)
#define EXT_NOAT        0x00000010      // a __stdcall-style name without @n
#define EXT_FORWARDER   0x00000200      // the internal name contains a '.': forwarded to another DLL
#define EXT_EXPORT      0x00000400      // the symbol is exported
#define EXT_DATA        0x00002000      // EMODE_DATA
#define EXT_NONAME      0x00008000      // exported by ordinal only
#define EXT_PRIVATE     0x00100000      // EMODE_PRIVATE

struct EXTERNAL {                       // the fields of an external symbol that exports use
    unsigned long flags;                // 0x00
    char _p04[4];
    unsigned long ordinal;              // 0x08
    char _p0c[4];
    CON* pcon;                          // 0x10 the pseudo contribution that defines it
    char* szInternal;                   // 0x14 the internal name (for a forwarder: "dll.name")
    unsigned short ordinalLocal;        // 0x18 index assigned in the import library (0 for PRIVATE)
    char _p1a[2];
    unsigned long f1c;                  // 0x1c
};

struct CON {
    char _p00[0x10];
    MOD* pmod;                          // 0x10
    GRP* pgrp;                          // 0x14
    CON* pconNext;                      // 0x18
};
struct GRP { char _p00[0x10]; CON* pconFirst; };    // 0x10

struct LIB {
    char _p00[0x30];
    unsigned int flags;                 // 0x30
    char _p34[0x40 - 0x34];
    MOD* pmodFirst;                     // 0x40
};

struct MOD {
    char _p00[8];
    const wchar_t* szName;              // 0x08
    char _p0c[0xa0 - 0x0c];
    MOD* pmodNext;                      // 0xa0
    void Init(IMAGE* pimage, unsigned long, IObjFile2* pobj, bool, unsigned long);      // 0x47fe20
    void GetCOFFObj(IMAGE* pimage);                                                     // 0x47fc10
};

struct ST { EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long); };   // 0x495230

class IMAGE {
public:
    char _p000[0x23c];
    LIB* plibObjs;                      // 0x23c
    char _p240[0x250 - 0x240];
    ST* pst;                            // 0x250
    LIB* PlibNew(const wchar_t* szName, unsigned long);                                 // 0x427130
    CON* PconNew(MOD* pmod, MOD* pmodLinker, const char* szSec, unsigned long flags, unsigned long cb);   // 0x426d70
    MOD* PmodCreate(const wchar_t*, const wchar_t*, unsigned long, LIB*, unsigned long); // 0x426f40
};

class CImplib {                         // the import library being built
public:
    unsigned long cExports;             // 0x00 exports numbered so far
    IMAGE* pimage;                      // 0x04 the image whose symbol table holds the exports
};

extern bool g_fPrependUnderscore;       // 0x4a5a6c
extern bool fMultipleDefinitions;       // 0x4a5a6f
extern unsigned long SmallestOrdinal;   // 0x4a5a68
extern unsigned long LargestOrdinal;    // 0x4a5a64
extern const wchar_t* ToolName;         // 0x4a5f14
extern CImplib* g_pimplib;              // 0x4a5f1c
extern GRP* pgrpExport;                 // 0x4b2fe8 the group of the exports' pseudo contribution
extern const char* const rgszSpecialExports[];      // 0x401b18 DllCanUnloadNow, DllGetClassObject, ... (null-ended)

IObjFile2* __stdcall PObjFileForFile(const wchar_t*, const wchar_t*, IMAGE*, MOD*, bool*, unsigned long, unsigned long, LIB*,
                                     const wchar_t*, const char*, bool, unsigned long*, bool*, bool*);   // 0x482590
unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool fDemangle);   // 0x430bc0
void __stdcall SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);                  // 0x495370
extern "C" char* __cdecl __unDName(char*, const char*, int, void* (__cdecl*)(size_t), void (__cdecl*)(void*), unsigned short);

/* end of local declarations */

// 0x0044dc00 regs: edi=szName
// warn about DLL entry points with special meaning, and about "??_E"/"??_G" (vector/scalar deleting destructor) exports
void __stdcall WarnExports(EXTERNAL* pext, const char* szName, const wchar_t* szFile, unsigned long ordinal)
{
    if (strncmp(szName, "??_", 3) == 0) {
        if ((szName[3] == 'E' || szName[3] == 'G') && __unDName(0, szName, 0, malloc, free, 0x800) != NULL) {
            wchar_t* wsz = WszDupUtf8(szName);
            Warning(szFile, 0x1006, wsz);
            HeapFree(Heap::hheap, 0, wsz);
        }
        return;
    }
    bool fPublic = (~(pext->flags >> 20) & 1) != 0;     // not PRIVATE
    if (ordinal == 0 && !fPublic)
        return;
    for (int i = 0; rgszSpecialExports[i] != NULL; i++) {
        if (strcmp(szName, rgszSpecialExports[i]) != 0)
            continue;
        if (fPublic) {
            wchar_t* wsz = WszDupUtf8(szName);
            Warning(szFile, 0x1008, wsz);
            HeapFree(Heap::hheap, 0, wsz);
        } else if (ordinal != 0) {
            wchar_t* wsz = WszDupUtf8(szName);
            Warning(szFile, 0x107e, wsz);
            HeapFree(Heap::hheap, 0, wsz);
        }
    }
}

// 0x0044de00 regs: eax=mode ecx=szInternal
// is the existing export pext the same as the one described by the arguments?
bool __stdcall FSameExport(EXTERNAL* pext, const char* szName, const char* szInternal, bool fNoName, EMODE mode,
                           unsigned long ordinal, bool fNoAt, bool fPrependUnderscore)
{
    unsigned long flags = EXT_EXPORT | 1;
    if (mode == EMODE_CONSTANT)
        flags = EXT_EXPORT | 1 | EXT_CONSTANT;
    else if (mode == EMODE_DATA)
        flags = EXT_EXPORT | 1 | EXT_DATA;
    else if (mode == EMODE_PRIVATE)
        flags = EXT_EXPORT | 1 | EXT_PRIVATE;
    if (fNoAt && strchr(szName, '@') == NULL)
        flags |= EXT_NOAT;
    if (fNoName)
        flags |= EXT_NONAME;
    if (szInternal != NULL && strchr(szInternal, '.') != NULL)
        flags |= EXT_FORWARDER;
    if (flags != pext->flags)
        return false;
    if (mode == EMODE_PRIVATE && pext->ordinalLocal != 0)
        return false;
    if (pext->ordinal != ordinal)
        return false;
    if (szInternal == NULL)
        return pext->szInternal == NULL;
    if (pext->szInternal == NULL)
        return false;
    if (strchr(szInternal, '.') != NULL) {
        char* szDup = SzDup(szInternal);
        return strcmp(pext->szInternal, szDup) == 0;
    }
    size_t cb = strlen(szInternal) + 2;
    char* sz = (char*)PvAlloc(cb);
    char* pch = sz;
    if (fPrependUnderscore && szInternal[0] != '?' && szInternal[0] != '@')
        *pch++ = '_';
    strcpy_s(pch, cb - (pch - sz), szInternal);
    bool fSame = strcmp(sz, pext->szInternal) == 0;
    HeapFree(Heap::hheap, 0, sz);
    return fSame;
}

// 0x0044dfc0 regs: ecx=pimage
// define one export; the symbol table lives in the import library's image (g_pimplib), the definitions hang off a
// pseudo module named szFile (or the tool name) with an empty contribution
void __stdcall AddExportToSymbolTable(const wchar_t* szName, const wchar_t* szInternal, bool fNoName, EMODE mode,
                                      unsigned long ordinal, const wchar_t* szFile, bool fNoAt, IMAGE* pimage, bool fUnused)
{
    bool fPrefix = g_fPrependUnderscore;
    ST* pst = g_pimplib->pimage->pst;
    if (szFile == NULL)
        szFile = ToolName;

    LIB* plib = pimage->plibObjs;
    if (plib == NULL) {
        plib = ((IMAGE*)g_pimplib)->PlibNew((const wchar_t*)pimage, 0);     // [asm: this=g_pimplib, arg=pimage]
        plib->flags |= 0x14;
    }
    MOD* pmod;
    for (pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext) {
        if (lstrcmpiW(szFile, pmod->szName) == 0)
            break;
    }
    bool fNewMod = (pmod == NULL);
    if (fNewMod)
        pmod = ((IMAGE*)g_pimplib)->PmodCreate((const wchar_t*)pimage, szFile, (unsigned long)szFile, NULL, 0);

    CON* pcon = NULL;
    if (fNewMod) {
        IObjFile2* pobj = PObjFileForFile(NULL, NULL, NULL, pmod, NULL, 0, 0, NULL, NULL, NULL, false, NULL, NULL, NULL);
        pmod->Init(pimage, 0, pobj, false, 0);
        pmod->GetCOFFObj(pimage);
        pcon = ((IMAGE*)pmod)->PconNew((MOD*)pimage, pmod, "", 0, 0);       // [asm: this=pmod, first arg=pimage]
        if (pgrpExport == NULL)
            pgrpExport = pcon->pgrp;
    } else {
        for (CON* pc = NULL;;) {
            pc = (pc == NULL) ? pgrpExport->pconFirst : pc->pconNext;
            if (pc == NULL)
                break;
            pcon = pc;
            if (pc->pmod == pmod)
                break;
        }
    }

    if (szName[0] == L'.')
        Fatal(szFile, 0x4da, szName);
    char* szNameU = SzUtf8Dup(szName);
    char* szIntU = (szInternal != NULL) ? SzUtf8Dup(szInternal) : NULL;

    size_t cb = strlen(szNameU) + 2;
    char* szSym = (char*)PvAllocInl(cb);
    char* pch = szSym;
    if (fPrefix && szNameU[0] != '?' && szNameU[0] != '@')
        *pch++ = '_';
    strcpy_s(pch, cb - (pch - szSym), szNameU);

    EXTERNAL* pext = pst->LookupExternSz(szSym, NULL, 0);
    if (pext->flags & EXT_DEFINED) {
        if (pext->flags & EXT_EXPORT) {
            if (!FSameExport(pext, szNameU, szIntU, fNoName, mode, ordinal, fNoAt, fPrefix)) {
                wchar_t* wsz = WszDupUtf8(szNameU);
                Warning(szFile, 0x1065, wsz);
                HeapFree(Heap::hheap, 0, wsz);
            }
            HeapFree(Heap::hheap, 0, szNameU);
            HeapFree(Heap::hheap, 0, szIntU);
            return;
        }
        wchar_t* wsz = SzOutputSymbolName(szSym, true);
        Error(szFile, 0x7d5, wsz, szFile);
        fMultipleDefinitions = true;
        HeapFree(Heap::hheap, 0, wsz);
    }
    pext->flags |= EXT_EXPORT;
    SetDefinedExt(pext, true, pst);
    if (mode == EMODE_CONSTANT)
        pext->flags |= EXT_CONSTANT;
    else if (mode == EMODE_DATA)
        pext->flags |= EXT_DATA;
    else if (mode == EMODE_PRIVATE)
        pext->flags |= EXT_PRIVATE;
    pext->f1c = 0;
    if (mode == EMODE_PRIVATE) {
        pext->ordinalLocal = 0;
    } else {
        unsigned long iNext = g_pimplib->cExports + 1;
        if (iNext > 0xffff)
            Fatal(NULL, 0x4a5, 0xffff);
        pext->ordinalLocal = (unsigned short)iNext;
        g_pimplib->cExports = iNext;
    }
    pext->ordinal = ordinal;
    pext->pcon = pcon;
    if (ordinal != 0) {
        if (SmallestOrdinal == 0) {
            SmallestOrdinal = ordinal;
            LargestOrdinal = ordinal;
        } else if (ordinal < SmallestOrdinal) {
            SmallestOrdinal = ordinal;
        } else if (ordinal > LargestOrdinal) {
            LargestOrdinal = ordinal;
        }
    }
    if (fNoAt && strchr(szSym, '@') == NULL)
        pext->flags |= EXT_NOAT;
    if (fNoName)
        pext->flags |= EXT_NONAME;
    WarnExports(pext, szSym, szFile, ordinal);
    if (szIntU != NULL) {
        if (strchr(szIntU, '.') != NULL) {
            pext->flags |= EXT_FORWARDER;
            pext->szInternal = SzDup(szIntU);
        } else {
            size_t cbI = strlen(szIntU) + 2;
            char* szI = (char*)PvAlloc(cbI);
            char* pchI = szI;
            if (fPrefix && szIntU[0] != '?' && szIntU[0] != '@')
                *pchI++ = '_';
            strcpy_s(pchI, cbI - (pchI - szI), szIntU);
            pext->szInternal = szI;
        }
    }
    HeapFree(Heap::hheap, 0, szNameU);
    HeapFree(Heap::hheap, 0, szIntU);
}

// 0x0044e420
// "name[=internal][,@ordinal[,NONAME]][,DATA|PRIVATE]"
void __stdcall ParseExportDirective(const wchar_t* szDirective, IMAGE* pimage, bool fNoAt, const wchar_t* szFile)
{
    size_t cb = (wcslen(szDirective) + 1) * sizeof(wchar_t);
    wchar_t* szCopy = (wchar_t*)PvAllocInl(cb);
    memcpy(szCopy, szDirective, cb);

    wchar_t* pwch = szCopy + wcscspn(szCopy, L"=,");
    wchar_t wchSep = 0;
    if (*pwch != 0) {
        if (pwch[1] == 0)
            Warning(szFile, 0xfd3);
        wchSep = *pwch;
        *pwch++ = 0;
        if (wchSep == L',')
            wchSep = *pwch;
    }
    wchar_t* szInternal = NULL;
    if (wchSep == L'=') {
        szInternal = pwch;
        pwch += wcscspn(pwch, L",");
        if (*pwch != 0) {
            if (pwch[1] == 0)
                Warning(szFile, 0xfd3);
            wchSep = *pwch;
            *pwch++ = 0;
            if (wchSep == L',')
                wchSep = *pwch;
        }
    }
    unsigned long ordinal = 0;
    bool fNoName = false;
    if (wchSep == L'@') {
        wchar_t* szOrd = pwch + 1;
        pwch = szOrd + wcscspn(szOrd, L",");
        if (*pwch != 0) {
            if (pwch[1] == 0)
                Warning(szFile, 0xfd3);
            *pwch++ = 0;
        }
        if (swscanf_s(szOrd, L"%u", &ordinal) != 1 || ordinal == 0 || ordinal > 0xffff)
            Fatal(szFile, 0x45f, szOrd);
        if (_wcsnicmp(pwch, L"NONAME", 6) == 0) {
            fNoName = true;
            pwch += 6;
            if (*pwch == L',') {
                pwch++;
                if (*pwch == 0)
                    Warning(szFile, 0xfd3);
            } else if (*pwch != 0) {
                Fatal(szFile, 0x489);
            }
        }
    }
    EMODE mode = EMODE_CODE;
    if (_wcsnicmp(pwch, L"DATA", 4) == 0) {
        mode = EMODE_DATA;
        pwch += 4;
    } else if (_wcsnicmp(pwch, L"PRIVATE", 7) == 0) {
        mode = EMODE_PRIVATE;
        pwch += 7;
    }
    if (*pwch == L',') {
        if (pwch[1] == 0)
            Warning(szFile, 0xfd3);
    } else if (*pwch != 0) {
        Fatal(szFile, 0x489);
    }
    AddExportToSymbolTable(szCopy, szInternal, fNoName, mode, ordinal, szFile, fNoAt, pimage, false);
    HeapFree(Heap::hheap, 0, szCopy);
}
