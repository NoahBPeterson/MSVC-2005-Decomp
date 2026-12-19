// defaultl.obj (link.exe 0x435130-0x435644): the default-library list (/DEFAULTLIB, /NODEFAULTLIB, /EXCLUDELIB and the
// directives objects carry): the DL records of a LIBS, matching a name against them ignoring a trailing ".lib", and
// loading the libraries that became defaults (IMAGE::PlibInstantiateDefaultLib). Status: defaultl.md.
#include "link.h"

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct MOD; struct LIB; struct LIBS;

struct DL {                             // one default-library entry
    DL* pdlNext;                        // 0x00
    wchar_t* szLib;                     // 0x04 Strdup'd name
    unsigned long flags;                // 0x08 4: /NODEFAULTLIB, 8: default, 0x20: already instantiated, 0x40: /EXCLUDELIB
    void* pv;                           // 0x0c the MOD that excluded it (/EXCLUDELIB), else 0
};
struct LIBS {                           // the libraries of an image (IMAGE + 0x23c)
    union {
        char _size[0x14];
        AT0(LIB*, plibHead)             // 0x00 list of loaded libraries
        AT(0x08, bool, fNoDefaultLibs)  // /NODEFAULTLIB with no argument
        AT(0x0c, DL*, pdl)              // 0x0c the default-library list
    };
};
struct LIB {
    union {
        char _size[0x40];
        AT(0x30, unsigned long, flags)  // 8: loaded
        AT(0x38, FILETIME, ftLastWrite)
    };
};
class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x23c, LIBS, libs)
    };
    LIB* PlibInstantiateDefaultLib(void);                       // 0x435580
    LIB* PlibNew(const wchar_t* szName, unsigned long ul);      // 0x427130
};

bool __stdcall FMatchDefaultLib(const wchar_t* szLib, DL* pdl);   // 0x4354d0
void __cdecl Message(unsigned int msg, ...);                    // 0x44da20
LIB* __stdcall PlibFind(const wchar_t* szLib, LIB* plibHead, bool fNoPath);                 // 0x427cb0
wchar_t* __stdcall SzSearchLibEnv(const wchar_t* szName, const wchar_t* szExt, bool* pfFound);   // 0x48ae90
void __stdcall CopyFileToReproDir(const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*, bool);   // 0x46b870
extern wchar_t* szReproDir;                                     // 0x4a5a1c
extern bool g_fVerbose;                                         // 0x4a620f

/* end of local declarations */

// Strdup(const wchar_t*) of memory.obj as the three callers below inline it
static __forceinline wchar_t* StrdupInl(const wchar_t* sz)
{
    unsigned int cb = (wcslen(sz) + 1) * sizeof(wchar_t);
    void* pv;
    if (!fINCR)
        pv = PvAllocInl(cb);
    else
        pv = Malloc(cb);
    memcpy(pv, sz, cb);
    return (wchar_t*)pv;
}

// @ 0x00435130 regs: esi=plibs
LIB* __stdcall FindLib(const wchar_t* szLib, LIBS* plibs)
{
    wchar_t szDrive[3], szDir[256], szFname[256], szExt[256], szPath[260];
    _wsplitpath_s(szLib, szDrive, 3, szDir, 256, szFname, 256, szExt, 256);
    if (szExt[0] == 0)
        wcscpy_s(szExt, 256, L".lib");
    _wmakepath_s(szPath, 260, szDrive, szDir, szFname, szExt);
    bool fNoPath = (szDrive[0] == 0 && szDir[0] == 0);
    return PlibFind(szPath, plibs->plibHead, fNoPath);
}

// @ 0x00435220 regs: eax=plibs
void __stdcall NoDefaultLib(const wchar_t* szLib, LIBS* plibs)
{
    if (plibs->fNoDefaultLibs)
        return;
    if (szLib == NULL) {                                // /NODEFAULTLIB: no defaults at all
        if (g_fVerbose)
            Message(0x2337);
        plibs->fNoDefaultLibs = true;
        return;
    }
    DL** ppdl = &plibs->pdl;
    bool fFound = false;
    if (*ppdl != NULL) {
        do {
            if (FMatchDefaultLib(szLib, *ppdl)) {
                (*ppdl)->flags |= 4;
                fFound = true;
            }
            ppdl = &(*ppdl)->pdlNext;
        } while (*ppdl != NULL);
    }
    if (!fFound) {
        *ppdl = (DL*)Malloc(sizeof(DL));
        (*ppdl)->pdlNext = NULL;
        (*ppdl)->szLib = Strdup(szLib);
        (*ppdl)->flags = 4;
        (*ppdl)->pv = NULL;
    }
    if (g_fVerbose)
        Message(0x2338, szLib);
}

// @ 0x004352d0 regs: eax=plibs
void __stdcall MakeDefaultLib(const wchar_t* szLib, LIBS* plibs)
{
    if (plibs->fNoDefaultLibs)
        return;
    DL** ppdl = &plibs->pdl;
    while (*ppdl != NULL) {
        DL* pdl = *ppdl;
        ppdl = &pdl->pdlNext;
        if (FMatchDefaultLib(szLib, pdl)) {
            pdl->flags |= 8;
            return;
        }
    }
    *ppdl = (DL*)Malloc(sizeof(DL));
    (*ppdl)->pdlNext = NULL;
    (*ppdl)->szLib = StrdupInl(szLib);
    (*ppdl)->flags = 8;
    (*ppdl)->pv = NULL;
    if (g_fVerbose)
        Message(0x2339, szLib);
}

// @ 0x004353d0 regs: eax=plibs
void __stdcall ExcludeLib(const wchar_t* szLib, LIBS* plibs, MOD* pmod)
{
    if (plibs->fNoDefaultLibs)
        return;
    DL** ppdl = &plibs->pdl;
    while (*ppdl != NULL) {
        DL* pdl = *ppdl;
        ppdl = &pdl->pdlNext;
        if (FMatchDefaultLib(szLib, pdl)) {
            pdl->flags |= 0x40;
            return;
        }
    }
    *ppdl = (DL*)Malloc(sizeof(DL));
    (*ppdl)->pdlNext = NULL;
    (*ppdl)->szLib = StrdupInl(szLib);
    (*ppdl)->flags = 0x40;
    (*ppdl)->pv = pmod;
    if (g_fVerbose)
        Message(0x2341, szLib);
}

// @ 0x004354d0
bool __stdcall FMatchDefaultLib(const wchar_t* szLib, DL* pdl)
{
    // compare the names without a trailing ".lib"
    size_t cch1 = wcslen(szLib);
    if (cch1 > 3 && _wcsicmp(szLib + cch1 - 4, L".lib") == 0)
        cch1 -= 4;
    const wchar_t* szDefault = pdl->szLib;
    size_t cch2 = wcslen(szDefault);
    if (cch2 > 3 && _wcsicmp(szDefault + cch2 - 4, L".lib") == 0)
        cch2 -= 4;
    if (cch1 == cch2 && _wcsnicmp(szLib, pdl->szLib, cch1) == 0)
        return true;
    return false;
}

// @ 0x00435580
LIB* IMAGE::PlibInstantiateDefaultLib(void)
{
    if (!libs.fNoDefaultLibs) {
        for (DL* pdl = libs.pdl; pdl != NULL; pdl = pdl->pdlNext) {
            if (!(pdl->flags & 4) && (pdl->flags & 8) && !(pdl->flags & 0x20)) {
                pdl->flags |= 0x20;
                if (FindLib(pdl->szLib, &libs) == NULL) {
                    wchar_t* szPath = SzSearchLibEnv(pdl->szLib, L".lib", NULL);
                    LIB* plib = PlibNew(szPath, 0);
                    WIN32_FILE_ATTRIBUTE_DATA fad;
                    if (!GetFileAttributesExW(szPath, GetFileExInfoStandard, &fad))
                        Fatal(NULL, 0x450, szPath);
                    plib->flags |= 8;
                    plib->ftLastWrite = fad.ftLastWriteTime;
                    if (szReproDir != NULL)
                        CopyFileToReproDir(NULL, NULL, szPath, NULL, false);
                    return plib;
                }
            }
        }
    }
    return NULL;
}
