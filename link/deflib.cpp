// deflib.obj (link.exe 0x435650-0x4373ef): module-definition (.def) file parsing (EXPORTS, NAME/LIBRARY, SECTIONS, HEAPSIZE,
// STACKSIZE, VERSION: each turned into a linker directive), plus the small import-library helpers CreateTmpImplib /
// CreateMember. 20 functions. Compiled /EHsc (CreateTmpImplib has a static Buffer). First draft, status: deflib.md.
#include "link.h"
#include <new>
#include <wchar.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

class IMAGE;
class CImplib;
struct ARGUMENT_LIST;
struct LIB;
enum EMODE { EMODE_CODE = 0, EMODE_CONSTANT = 1, EMODE_DATA = 2, EMODE_PRIVATE = 3 };   // [C 0x43685b..0x436857]

struct ARGUMENT_LIST {          // one command-line argument (0x28 bytes)
    void* pmod;                 // 0x00
    wchar_t* sz;                // 0x04
    wchar_t* szOrig;            // 0x08
    ARGUMENT_LIST* pargNext;    // 0x0c
    char padTail[0x28 - 0x10];
};
struct NAME_LIST {              // list of ARGUMENT_LISTs
    ARGUMENT_LIST* pargHead;    // 0x00
    ARGUMENT_LIST* pargTail;    // 0x04
    unsigned long carg;         // 0x08
};

struct LIB {                    // [I] one struct seen from several modules; the fields deflib.obj touches
    const wchar_t* szName;      // 0x00 [C 0x43595b]
    CImplib** rgpimplib;        // 0x04 [C 0x436dc0] import libraries made so far
    unsigned long cAlloc;       // 0x08 [C 0x436e5e]
    unsigned long cimplib;      // 0x0c [C 0x436dc6]
    bool fFirstDelay;           // 0x10 [C 0x4373ad] first member of a delay-load import library
    char pad11[0x30 - 0x11];
    unsigned long flags;        // 0x30 [C 0x435961] 8: an object file given on the command line
    char pad34[0x44 - 0x34];
    LIB* plibNext;              // 0x44 [C 0x435950]
    char pad48[0x50 - 0x48];
};

class IMAGE {
public:
    char pad000[0x1b8];
    const wchar_t* szName;      // 0x1b8 [C 0x435e18] /NAME
    char pad1bc[0x23c - 0x1bc];
    LIB* plibFirst;             // 0x23c [C 0x435940]
};

struct ImportData { char pad[0x48]; };          // layout: delay.cpp / cimplib.cpp
#pragma pack(push, 1)
struct ImportDataHdr {                          // the first fields CreateMember fills (ImportData +0x18..0x1e)
    char pad00[0x18];
    unsigned short wMachine;    // 0x18 [C 0x437376]
    unsigned short wNameType;   // 0x1a [C 0x43737a]
    unsigned short wHint;       // 0x1c [C 0x43737e]
    unsigned char bType;        // 0x1e [C 0x43736b]
};
#pragma pack(pop)

class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;
    virtual unsigned char* AllocZeroed(long cb) = 0;
    virtual void DeAlloc(unsigned char* pb) = 0;
};
class BufferDefaultAllocator : public BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb);
    virtual unsigned char* AllocZeroed(long cb);
    virtual void DeAlloc(unsigned char* pb);
};
class Buffer {                  // cimplib.obj
    LTCG_ROOTS;
    friend CImplib* __stdcall CreateTmpImplib(IMAGE*, LIB*, int, const IMPORT_OBJECT_HEADER&, _IMAGE_FILE_HEADER*, const unsigned short*, bool);
public:
    unsigned char* pbBase;      // 0x00
    unsigned char* pbCur;       // 0x04
    long cbAlloc;               // 0x08
    long cbGrain;               // 0x0c
    unsigned char mode;         // 0x10
    unsigned char fGrown;       // 0x11
    void (__stdcall* pfnMoved)(void*, void*, void*);    // 0x14
    void* pvCtx;                // 0x18
    BufferAllocator* palloc;    // 0x1c
    Buffer(void (__stdcall* pfnMoved)(void*, void*, void*), void* pvCtx, BufferAllocator* palloc);   // 0x421740
    ~Buffer();                  // 0x421660
    int Ensure(long cb);        // 0x4214f0
protected:
    int grow(long cb);          // 0x421520
    static BufferAllocator* __stdcall GetDefaultAllocator(void);    // 0x421690
};

class CImplib {                 // cimplib.obj: the layout is cimplib.cpp's; everything public here
public:
    CImplib(IMAGE* pimage, int fd, const wchar_t* szDll, unsigned short wMachine, unsigned long tm);   // 0x419f40
    void GenerateThunk(int fd, const IMPORT_OBJECT_HEADER& hdr, bool fOrd, struct _IMAGE_ARCHIVE_MEMBER_HEADER* pah,
                       struct _IMAGE_FILE_HEADER* pfh, struct _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid);   // 0x420b10
    void EmitDelayLoadCode(bool fFirst, bool fImport, const IMPORT_OBJECT_HEADER& hdr, int fd, _IMAGE_FILE_HEADER* pfh, unsigned short wMachine,
                           const char* szName, _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid, bool* pfNew);   // 0x43a4e0
    char pad00[0x18];
    wchar_t* wszDll;            // 0x18
    char pad1c[0x60 - 0x1c];
    int fd;                     // 0x60 the temporary file
    char pad64[4];
};

extern ARGUMENT_LIST* pargFirst;                        // 0x4a5f18
extern CImplib* g_pimplib;                              // 0x4a5f1c
extern unsigned short szExportFilename[0x104];          // 0x4a5f20 (the PDB types it unsigned short*; an array mangles alike)
extern NAME_LIST ArchiveFilenameArguments;              // 0x4a618c
extern NAME_LIST ObjectFilenameArguments;               // 0x4a6198
extern NAME_LIST FilenameArguments;                     // 0x4a61a4
extern NAME_LIST SwitchArguments;                       // 0x4a61d8
extern bool fMD5DefFilename;                            // 0x4a620c
extern const wchar_t* const DefFilename;                // 0x4a6220
extern const wchar_t* const OutFilename;                // 0x4a6228
extern const wchar_t* const szPhase;                    // 0x4a530c (assigned through a cast)
extern bool g_fSkipUnderscore;                          // 0x4a5a53
extern unsigned long LargestOrdinal;                    // 0x4a5a64
extern unsigned long SmallestOrdinal;                   // 0x4a5a68
extern BLK blkDirectives;                               // 0x4b2c1c
#define SETPHASE(sz) (*(const wchar_t**)&szPhase = (sz))

extern "C" char* __cdecl __unDName(char*, const char*, int, void* (__cdecl*)(size_t), void (__cdecl*)(void*), unsigned short);

void __stdcall GrowBlk(BLK* pblk, unsigned int cb);
void __cdecl FatalLine(const wchar_t* szFile, unsigned int line, unsigned int msg, ...);     // 0x44d9b0 regs: ecx=szFile edx=line
void __cdecl WarningLine(const wchar_t* szFile, unsigned int line, unsigned int msg, ...);   // 0x44dbe0 regs: ecx=szFile eax=line
void __stdcall AddExportToSymbolTable(const wchar_t* szName, const wchar_t* szInternal, bool fNoName, EMODE mode, unsigned long ordinal,
                                      const wchar_t* szDef, bool fX, IMAGE* pimage, bool fY);           // 0x44dfc0
void __stdcall ParseExportDirective(const wchar_t*, IMAGE*, bool, const wchar_t*);                       // 0x44e420
void __stdcall CheckDupFilename(const wchar_t* sz, ARGUMENT_LIST* parg);                                 // 0x492fb0
wchar_t* __stdcall SzGetArgument(wchar_t*, bool*);                                                       // 0x48aa70
bool __stdcall FComputeMD5Hash(void* hFile, long cb, unsigned char* pb);                                 // 0x415da0
void __stdcall GetTmpFile(wchar_t* szOut, unsigned long cch);                                            // 0x415d30
int __stdcall FileOpen(const wchar_t*, int, int, unsigned long);                                         // 0x414230
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);                               // 0x412320
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                                              // 0x4214b0
long __stdcall FileTell(int fd);                                                                         // 0x421630
bool __stdcall FIsASCIIString(const unsigned short* wsz);                                                // 0x419eb0
bool __stdcall FIsANSIConvertible(const unsigned short* wsz);                                            // 0x419ee0

// statics of the .def reader (no public symbols)
static wchar_t rgwchLine[0x1000];       // 0x4a62b8 the current line
static unsigned long cLineDef;          // 0x4a62b4 its number
static wchar_t* pszCur;                 // 0x4a82b8 read position in it
static FILE* pfileDef;                  // 0x4a82bc
static bool fNameSeen;                  // 0x4b3e02 NAME or LIBRARY already parsed
static bool fTmpImplibOpen;             // 0x4b2fe4
static int fdTmpImplib;                 // 0x4b3e4c

static const wchar_t* const rgszDefKeyword[] = { L"EXPORTS", L"HEAPSIZE", L"LIBRARY", L"NAME", L"SECTIONS", L"STACKSIZE", L"VERSION", NULL };   // 0x4022dc
static const wchar_t* const rgszSectAttr[] = { L"DISCARDABLE", L"EXECUTE", L"EXECUTEONLY", L"EXECUTEREAD", L"NONSHARED", L"READ",
                                               L"READONLY", L"READWRITE", L"SHARED", L"WRITE", NULL };                                    // 0x402134
static const wchar_t* const rgszNameKeyword[] = { L"BASE", L"WINDOWAPI", L"WINDOWCOMPAT", NULL };                                         // 0x4022fc

// ---------------------------------------------------------------------------------------------------------

// @ 0x00435650
// regs: ebx=szIn
const char* __stdcall SzCvName(const char* szIn, unsigned int* pcb)
{
    char* sz;
    if (szIn[0] == '?') {
        sz = __unDName(0, szIn, 0, malloc, free, 0x1800);
        if (sz == NULL)
            sz = (char*)szIn;
    } else {
        sz = (char*)PvAllocInl(strlen(szIn) + 1);
        memcpy(sz, szIn, strlen(szIn) + 1);
        if (sz[0] == '@' || (g_fSkipUnderscore && sz[0] == '_'))
            sz++;
        char* pch = strchr(sz, '@');
        if (pch != NULL)
            *pch = '\0';
    }
    size_t cch = strlen(sz);
    *pcb = cch;
    if (cch > 0xff)
        *pcb = 0xff;
    return sz;
}

// @ 0x00435730
// regs: dst=edi
void __stdcall AppendList(NAME_LIST& src, NAME_LIST* dst)
{
    ARGUMENT_LIST* parg = src.pargHead;
    for (unsigned long i = 0; i < src.carg; i++) {
        const wchar_t* szOrig = parg->szOrig;
        const wchar_t* sz = parg->sz;
        ARGUMENT_LIST* pargNew = (ARGUMENT_LIST*)PvAllocZInl(sizeof(ARGUMENT_LIST));
        pargNew->pmod = NULL;
        pargNew->sz = (wchar_t*)sz;
        pargNew->szOrig = (wchar_t*)szOrig;
        if (dst->pargHead == NULL)
            dst->pargHead = pargNew;
        else
            dst->pargTail->pargNext = pargNew;
        dst->carg++;
        dst->pargTail = pargNew;
        if (pargFirst == NULL && dst != &SwitchArguments)
            pargFirst = pargNew;
        parg = parg->pargNext;
    }
}

// @ 0x004357d0
// regs: nl=ebx
void __stdcall ParseExportDirectives(IMAGE* pimage, NAME_LIST& nl)
{
    ARGUMENT_LIST* parg = nl.pargHead;
    for (unsigned long i = 0; i < nl.carg; i++) {
        ParseExportDirective(parg->sz, pimage, parg->szOrig != NULL, parg->szOrig);
        parg = parg->pargNext;
    }
}

// @ 0x00435810
void __stdcall GetExportFilename(void)
{
    wchar_t szDrive[3];
    wchar_t szDir[256];
    wchar_t szFname[256];
    _wsplitpath_s(OutFilename, szDrive, 3, szDir, 0x100, szFname, 0x100, NULL, 0);
    _wmakepath_s(szExportFilename, 0x104, szDrive, szDir, szFname, L".exp");
}

// @ 0x004358a0
void __stdcall VerifyFilenames(IMAGE* pimage, bool fLib)
{
    wchar_t szFullOut[260];
    wchar_t szFullLib[260];
    if (lstrcmpiW(OutFilename, (const wchar_t*)szExportFilename) == 0)
        Fatal(NULL, 0x482, OutFilename);
    if (fLib) {
        CheckDupFilename(OutFilename, FilenameArguments.pargHead);
        CheckDupFilename((const wchar_t*)szExportFilename, FilenameArguments.pargHead);
        if (_wfullpath(szFullOut, OutFilename, 0x104) == NULL)
            Fatal(NULL, 0x450, OutFilename);
        LIB* plib = NULL;
        for (;;) {
            LIB* plibNext = plib != NULL ? plib->plibNext : pimage->plibFirst;
            if (plibNext == NULL)
                break;
            plib = plibNext;
            if (plib->szName != NULL && (plib->flags & 8)) {
                if (_wfullpath(szFullLib, plib->szName, 0x104) == NULL)
                    Fatal(NULL, 0x450, plib->szName);
                if (lstrcmpiW(szFullOut, szFullLib) == 0) {
                    *(const wchar_t**)&OutFilename = NULL;
                    Fatal(NULL, 0x47d, szFullOut);
                }
            }
        }
    } else {
        CheckDupFilename(OutFilename, ObjectFilenameArguments.pargHead);
        CheckDupFilename(OutFilename, ArchiveFilenameArguments.pargHead);
        CheckDupFilename((const wchar_t*)szExportFilename, ObjectFilenameArguments.pargHead);
        CheckDupFilename((const wchar_t*)szExportFilename, ArchiveFilenameArguments.pargHead);
    }
}

// @ 0x00435a10
unsigned short* __stdcall ReadDefinitionFile(void)
{
    wchar_t* pch;
    do {
        if (fgetws(rgwchLine, 0x1000, pfileDef) == NULL)
            return NULL;
        size_t cch = wcslen(rgwchLine);
        bool fNewline = rgwchLine[cch - 1] == L'\n';
        if (fNewline)
            rgwchLine[cch - 1] = 0;
        if (rgwchLine[cch - 2] == L'\r')
            rgwchLine[cch - 2] = 0;
        cLineDef += fNewline;
        wchar_t* pchComment = wcschr(rgwchLine, L';');
        if (pchComment != NULL)
            *pchComment = 0;
        pch = rgwchLine;
        while (iswspace(*pch))
            pch++;
    } while (*pch == 0);
    return pch;
}

// @ 0x00435af0
// regs: sz=edi
unsigned short __stdcall IsDefinitionKeyword(const unsigned short* sz)
{
    unsigned short i = 0;
    const wchar_t* szKw = rgszDefKeyword[0];
    while (wcscmp(sz, szKw) != 0) {
        i++;
        szKw = rgszDefKeyword[i];
        if (szKw == NULL)
            return 0xffff;
    }
    return i;
}

// @ 0x00435b50
unsigned short __stdcall SkipToNextKeyword(void)
{
    pszCur = ReadDefinitionFile();
    while (pszCur != NULL) {
        wchar_t* pchCtx = NULL;
        wchar_t* szTok = wcstok_s(pszCur, L" \t", &pchCtx);
        unsigned short k = IsDefinitionKeyword(szTok);
        if (k != 0xffff)
            return k;
        WarningLine(DefFilename, cLineDef, 0xfb1, szTok);
        pszCur = ReadDefinitionFile();
    }
    return 0xffff;
}

// @ 0x00435bd0
// regs: sz=ebx
void __stdcall CreateDirective(const unsigned short* sz)
{
    if (blkDirectives.cbAlloc - blkDirectives.cb < 2)
        GrowBlk(&blkDirectives, blkDirectives.cb + 2);
    *(wchar_t*)(blkDirectives.pb + blkDirectives.cb) = L' ';
    blkDirectives.cb += 2;
    unsigned int cb = wcslen(sz) * 2;
    if (blkDirectives.cbAlloc - blkDirectives.cb < cb)
        GrowBlk(&blkDirectives, blkDirectives.cb + cb);
    memcpy(blkDirectives.pb + blkDirectives.cb, sz, cb);
    blkDirectives.cb += cb;
}

// @ 0x00435c70
// regs: pimage not needed (removed)
unsigned short __stdcall ParseDefNameOrLibrary(IMAGE* pimageUnused, bool fLibrary)
{
    const wchar_t* szPhaseSave = szPhase;
    SETPHASE(L"ParseDefNameOrLibrary");
    if (!fNameSeen) {
        fNameSeen = true;
        bool fQuoted = false;
        wchar_t* szArg = SzGetArgument(pszCur, &fQuoted);
        if (szArg != NULL) {
            if (fLibrary)
                CreateDirective(L"/DLL");
            wchar_t szDrive[3];
            wchar_t szDir[256];
            wchar_t szFname[256];
            wchar_t szExt[256];
            _wsplitpath_s(szArg, szDrive, 3, szDir, 0x100, szFname, 0x100, szExt, 0x100);
            if (szDrive[0] != L'\0' || szDir[0] != L'\0')
                WarningLine(DefFilename, cLineDef, 0xffd, fLibrary ? L"LIBRARY" : L"NAME");
            IMAGE* pimageDef = *(IMAGE**)((char*)g_pimplib + 4);
            if (szExt[0] == L'\0')
                wcscpy(szExt, fLibrary ? L".dll" : L".exe");
            wchar_t szName[260];
            _wmakepath_s(szName, 0x104, NULL, NULL, szFname, szExt);
            pimageDef->szName = SzDup((const wchar_t*)szName);
            wchar_t szDirective[0x200];
            wcscpy(szDirective, L"/OUT:");
            if (fQuoted)
                wcscat(szDirective, L"\"");
            wcscat(szDirective, szName);
            if (fQuoted)
                wcscat(szDirective, L"\"");
            CreateDirective((const unsigned short*)szDirective);
            szArg = SzGetArgument(NULL, &fQuoted);
            while (szArg != NULL) {
                unsigned short k = 0;
                if (_wcsnicmp(szArg, L"BASE=", 5) != 0) {
                    while (_wcsicmp(szArg, rgszNameKeyword[k]) != 0) {
                        k++;
                        if (rgszNameKeyword[k] == NULL)
                            break;
                    }
                }
                if (k == 0) {
                    unsigned __int64 qBase;
                    if (swscanf_s(szArg + 5, L"%I64i", &qBase) != 1)
                        FatalLine(DefFilename, cLineDef, 0x45e, fLibrary ? L"LIBRARY" : L"NAME");
                    wcscpy(szDirective, L"/BASE:0x");
                    wchar_t szHex[35];
                    _ui64tow_s(qBase, szHex, 0x23, 0x10);
                    wcscat(szDirective, szHex);
                } else if (k != 1 && k != 2) {
                    FatalLine(DefFilename, cLineDef, 0x45e, fLibrary ? L"LIBRARY" : L"NAME");
                }
                CreateDirective((const unsigned short*)szDirective);
                szArg = SzGetArgument(NULL, &fQuoted);
            }
        }
        SETPHASE(szPhaseSave);
    } else {
        WarningLine(DefFilename, cLineDef, 0xfb1, fLibrary ? L"LIBRARY" : L"NAME");
        SETPHASE(szPhaseSave);
    }
    return SkipToNextKeyword();
}

// @ 0x00436090
// regs: szKw on the stack; the second argument is unused
unsigned short __stdcall ParseSizes(const unsigned short* szKw, const unsigned short* szUnused)
{
    const wchar_t* szPhaseSave = szPhase;
    SETPHASE(L"ParseSizes");
    if (pszCur == NULL || *pszCur == 0)
        FatalLine(DefFilename, cLineDef, 0x45e, szKw);
    bool fFirst = true;
    bool fBoth = false;
    unsigned __int64 qA, qB;
    int n, nWant;
    if (wcschr(pszCur, L',') == NULL) {
        nWant = 1;
        n = swscanf_s(pszCur, L"%I64i", &qA);
    } else if (*pszCur == L',') {
        pszCur++;
        fFirst = false;
        nWant = 1;
        n = swscanf_s(pszCur, L"%I64i", &qB);
    } else {
        fBoth = true;
        nWant = 2;
        n = swscanf_s(pszCur, L"%I64i,%I64i", &qA, &qB);
    }
    if (n != nWant)
        FatalLine(DefFilename, cLineDef, 0x45e, szKw);
    wchar_t szDirective[0x80];
    if (fFirst) {
        if (fBoth) {
            if (qA < qB)
                FatalLine(DefFilename, cLineDef, 0x4cd, szKw);
            _snwprintf_s(szDirective, 0x80, -1, L"/%s:%I64u,%I64u", szKw, qA, qB);
        } else {
            _snwprintf_s(szDirective, 0x80, -1, L"/%s:%I64u", szKw, qA);
        }
    } else {
        _snwprintf_s(szDirective, 0x80, -1, L"/%s:,%I64u", szKw, qB);
    }
    CreateDirective((const unsigned short*)szDirective);
    SETPHASE(szPhaseSave);
    return SkipToNextKeyword();
}

// @ 0x00436250
unsigned short __stdcall ParseDefSections(const unsigned short* szKw)
{
    const wchar_t* szPhaseSave = szPhase;
    SETPHASE(L"ParseDefSections");
    if (*pszCur == 0)
        pszCur = ReadDefinitionFile();
    unsigned short k = 0xffff;
    while (pszCur != NULL) {
        unsigned long flags = 0;
        wchar_t* pchCtx = NULL;
        wchar_t* szSec = wcstok_s(pszCur, L" \t", &pchCtx);
        k = IsDefinitionKeyword(szSec);
        if (k != 0xffff)
            break;
        wchar_t chQuote = *szSec;
        if (chQuote == L'\'' || chQuote == L'"') {
            szSec++;
            wchar_t* pchEnd = wcschr(szSec, chQuote);
            if (pchEnd != NULL)
                *pchEnd = L'\0';
        }
        if (wcschr(szSec, L'$') != NULL || wcschr(szSec, L' ') != NULL)
            FatalLine(DefFilename, cLineDef, 0x4a1, szSec);
        wchar_t* szAttr = wcstok_s(NULL, L" \t", &pchCtx);
        if (szAttr != NULL) {
            do {
                unsigned short a = 0;
                while (_wcsicmp(szAttr, rgszSectAttr[a]) != 0) {
                    a++;
                    if (rgszSectAttr[a] == NULL) {
                        a = 0xffff;
                        break;
                    }
                }
                switch (a) {
                case 0: flags |= 0x2000000; break;                  // DISCARDABLE
                case 1: case 2: flags |= 0x20000000; break;         // EXECUTE, EXECUTEONLY
                case 3: flags |= 0x60000000; break;                 // EXECUTEREAD
                case 4: break;                                      // NONSHARED
                case 5: case 6: flags |= 0x40000000; break;         // READ, READONLY
                case 7: flags |= 0xc0000000; break;                 // READWRITE
                case 8: flags |= 0x10000000; break;                 // SHARED
                case 9: flags |= 0x80000000; break;                 // WRITE
                default: FatalLine(DefFilename, cLineDef, 0x45e, szKw);
                }
                szAttr = wcstok_s(NULL, L" \t", &pchCtx);
            } while (szAttr != NULL);
            if (flags != 0) {
                wchar_t szDirective[0x82];
                wcscpy(szDirective, L"/SECTION:");
                wcscat(szDirective, szSec);
                wcscat(szDirective, L",");
                if (flags & 0x2000000)  wcscat(szDirective, L"D");
                if (flags & 0x20000000) wcscat(szDirective, L"E");
                if (flags & 0x40000000) wcscat(szDirective, L"R");
                if (flags & 0x10000000) wcscat(szDirective, L"S");
                if ((int)flags < 0)     wcscat(szDirective, L"W");
                CreateDirective((const unsigned short*)szDirective);
            }
        }
        pszCur = ReadDefinitionFile();
    }
    SETPHASE(szPhaseSave);
    return k;
}

// @ 0x004365e0
// regs: ul=eax
void __stdcall AddOrdinal(unsigned long ul)
{
    if (SmallestOrdinal == 0) {
        SmallestOrdinal = ul;
        LargestOrdinal = ul;
        return;
    }
    if (ul < SmallestOrdinal) {
        SmallestOrdinal = ul;
        return;
    }
    if (LargestOrdinal < ul)
        LargestOrdinal = ul;
}

// @ 0x00436610
// regs: sz is always pszCur
unsigned short __stdcall ParseAnExport(IMAGE* pimage, unsigned short* sz)
{
    const wchar_t* szPhaseSave = szPhase;
    EMODE mode = EMODE_CODE;
    SETPHASE(L"ParseAnExport");
    if (*sz == 0) {
        SETPHASE(szPhaseSave);
        return 0xffff;
    }
    wchar_t ch = *sz;
    wchar_t* pch = sz;
    while (ch != L'\0') {
        if (ch == L' ' || ch == L'\t' || ch == L'=') {
            if (ch != L'\0') {
                *pch = L'\0';
                pch++;
            }
            break;
        }
        ch = *++pch;
    }
    unsigned short k = IsDefinitionKeyword(sz);
    if (k != 0xffff) {
        SETPHASE(szPhaseSave);
        return k;
    }
    const wchar_t* szInternal = NULL;
    bool fNoName = false;
    unsigned long ordinal = 0;
    wchar_t* pchCtx;
    wchar_t* szTok = wcstok_s(pch, L" \t", &pchCtx);
    if (ch == L'=') {
        szInternal = szTok;
        szTok = wcstok_s(NULL, L" \t", &pchCtx);
    } else {
        if (szTok == NULL)
            goto done;
        if (*szTok == L'=') {
            szTok++;
            if (*szTok == L'\0')
                szTok = wcstok_s(NULL, L" \t", &pchCtx);
            szInternal = szTok;
            szTok = wcstok_s(NULL, L" \t", &pchCtx);
        }
    }
    if (szTok == NULL)
        goto done;
    if (*szTok == L'@') {
        szTok++;
        if (*szTok == L'\0') {
            szTok = wcstok_s(NULL, L" \t", &pchCtx);
            if (szTok == NULL)
                FatalLine(DefFilename, cLineDef, 0x45f, L"@");
        }
        if (swscanf_s(szTok, L"%u", &ordinal) != 1 || ordinal == 0 || ordinal > 0xffff)
            FatalLine(DefFilename, cLineDef, 0x45f, szTok);
        AddOrdinal(ordinal);
        szTok = wcstok_s(NULL, L" \t", &pchCtx);
        if (szTok == NULL)
            goto done;
        if (_wcsicmp(szTok, L"NONAME") == 0) {
            fNoName = true;
            szTok = wcstok_s(NULL, L" \t", &pchCtx);
        }
    }
    if (szTok == NULL)
        goto done;
    if (_wcsicmp(szTok, L"CONSTANT") == 0) {
        WarningLine(DefFilename, cLineDef, 0xff7, sz);
        mode = EMODE_CONSTANT;
        szTok = wcstok_s(NULL, L" \t", &pchCtx);
    } else if (_wcsicmp(szTok, L"DATA") == 0) {
        mode = EMODE_DATA;
        szTok = wcstok_s(NULL, L" \t", &pchCtx);
    } else if (_wcsicmp(szTok, L"PRIVATE") == 0) {
        mode = EMODE_PRIVATE;
        szTok = wcstok_s(NULL, L" \t", &pchCtx);
    }
    if (szTok != NULL)
        FatalLine(DefFilename, cLineDef, 0x45e, szTok);
done:
    AddExportToSymbolTable(sz, szInternal, fNoName, mode, ordinal, DefFilename, false, pimage, false);
    SETPHASE(szPhaseSave);
    return 0xffff;
}

// @ 0x004368d0
// regs: pimage=ebx
unsigned short __stdcall ParseDefExports(IMAGE* pimage)
{
    const wchar_t* szPhaseSave = szPhase;
    SETPHASE(L"ParseDefExports");
    if (*pszCur == 0)
        pszCur = ReadDefinitionFile();
    for (;;) {
        if (pszCur == NULL) {
            SETPHASE(szPhaseSave);
            return 0xffff;
        }
        unsigned short k = ParseAnExport(pimage, pszCur);
        if (k != 0xffff) {
            SETPHASE(szPhaseSave);
            return k;
        }
        pszCur = ReadDefinitionFile();
    }
}

// @ 0x00436930
// regs: szDef is always DefFilename
void __stdcall ParseDefinitionFile(IMAGE* pimage, const unsigned short* szDef)
{
    const wchar_t* szPhaseSave = szPhase;
    SETPHASE(L"ParseDefinitionFile");
    if (szDef != NULL) {
        pfileDef = _wfsopen(szDef, L"rt,ccs=unicode", _SH_DENYWR);
        if (pfileDef == NULL)
            Fatal(NULL, 0x450, szDef);
        int fd = _fileno(pfileDef);
        void* h = (void*)_get_osfhandle(fd);
        long cb = _filelength(fd);
        fMD5DefFilename = FComputeMD5Hash(h, cb, NULL);
        unsigned short k = SkipToNextKeyword();
        while (k != 0xffff) {
            pszCur += wcslen(pszCur) + 1;
            while (iswspace(*pszCur))
                pszCur++;
            switch (k) {
            case 0:
                k = ParseDefExports(pimage);
                continue;
            case 1:
                k = ParseSizes(L"HEAPSIZE", (const unsigned short*)pimage);
                continue;
            case 2:
            case 3:
                k = ParseDefNameOrLibrary(pimage, k == 2);
                continue;
            case 4:
                k = ParseDefSections(L"SECTIONS");
                continue;
            case 5:
                k = ParseSizes(L"STACKSIZE", (const unsigned short*)pimage);
                continue;
            case 6: {
                unsigned long ulMinor = 0, ulMajor = 0;
                wchar_t* pchDot = wcschr(pszCur, L'.');
                if (pchDot != NULL && (swscanf_s(pchDot + 1, L"%u", &ulMinor) != 1 || ulMinor > 0xffff))
                    FatalLine(DefFilename, cLineDef, 0x45e, L"VERSION");
                if (swscanf_s(pszCur, L"%u", &ulMajor) != 1 || ulMajor > 0xffff)
                    FatalLine(DefFilename, cLineDef, 0x45e, L"VERSION");
                wchar_t szDirective[0x40];
                wchar_t szNum[25];
                wcscpy(szDirective, L"/VERSION:");
                _ultow_s(ulMajor, szNum, 25, 10);
                wcscat(szDirective, szNum);
                wcscat(szDirective, L".");
                _ultow_s(ulMinor, szNum, 25, 10);
                wcscat(szDirective, szNum);
                CreateDirective((const unsigned short*)szDirective);
                break;
            }
            default:
                WarningLine(DefFilename, cLineDef, 0xfb1, rgszDefKeyword[k]);
                break;
            }
            k = SkipToNextKeyword();
        }
        fclose(pfileDef);
    }
    SETPHASE(szPhaseSave);
}

// @ 0x00436cd0
// regs: cbAlign (always 2) removed
void __stdcall FilePad(int fd, unsigned long cbAlign)
{
    unsigned long ib = FileTell(fd);
    unsigned long ibEnd = ib;
    if (ib & 1)
        ibEnd = (ib & ~1UL) + 2;
    for (unsigned long cb = ibEnd - ib; cb != 0; cb--)
        FileWrite(fd, "", 1);
}

// @ 0x00436db0
// regs: plib=esi
bool __stdcall FExistsImplib(const unsigned short* sz, LIB* plib, CImplib** ppimplib)
{
    for (unsigned long i = 0; i < plib->cimplib; i++) {
        if (wcscmp(sz, plib->rgpimplib[i]->wszDll) == 0) {
            *ppimplib = plib->rgpimplib[i];
            return true;
        }
    }
    void* pv;
    if (plib->rgpimplib == NULL) {
        plib->cAlloc = 5;
        pv = HeapAlloc(Heap::hheap, 0, 0x14);
    } else {
        unsigned long cOld = plib->cAlloc;
        if (plib->cimplib <= cOld - 1)
            return false;
        plib->cAlloc = cOld * 2;
        pv = HeapReAlloc(Heap::hheap, 0, plib->rgpimplib, cOld * 8);
    }
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    plib->rgpimplib = (CImplib**)pv;
    return false;
}

// @ 0x00436e80
// regs: plib=ecx szDll=edx
CImplib* __stdcall CreateTmpImplib(IMAGE* pimage, LIB* plib, int fd, const IMPORT_OBJECT_HEADER& hdr, _IMAGE_FILE_HEADER* pfh,
                                   const unsigned short* szDll, bool fNameInObj)
{
    static Buffer bufName(NULL, NULL, Buffer::GetDefaultAllocator());         // 0x4b3ee8
    long ibSave = FileTell(fd);
    const unsigned short* sz;
    unsigned short wMachine;
    unsigned long tm;
    if (fNameInObj) {
        // the DLL name follows in the file, 2-byte aligned
        FileSeek(fd, (ibSave + 1) & ~1L, SEEK_SET);
        bufName.Ensure(hdr.SizeOfData);
        FileRead(fd, bufName.pbBase, hdr.SizeOfData);
        sz = WszDupUtf8((const char*)bufName.pbBase);
        wMachine = hdr.Machine;
        tm = hdr.TimeDateStamp;
    } else {
        sz = szDll;
        wMachine = pfh->Machine;
        tm = pfh->TimeDateStamp;
    }
    CImplib* pimplib;
    if (!FExistsImplib(sz, plib, &pimplib)) {
        if (!FIsANSIConvertible(sz))
            Fatal(NULL, 0x51b, sz, GetACP());
        if (!FIsASCIIString(sz))
            Warning(NULL, 0x1089, sz);
        if (!fTmpImplibOpen) {
            wchar_t szTmp[0x104];
            GetTmpFile(szTmp, 0x104);
            fdTmpImplib = FileOpen(szTmp, 0x8142, 0, 0);
            if (fdTmpImplib == -1)
                Fatal(NULL, 0x450, L"TEMPFILE");
            FileSeek(fdTmpImplib, 0, SEEK_END);
            fTmpImplibOpen = true;
        }
        void* pv = PvAllocInl(0x68);
        pimplib = new (pv) CImplib(pimage, fdTmpImplib, sz, wMachine, tm);
        plib->rgpimplib[plib->cimplib++] = pimplib;
        FileSeek(fdTmpImplib, 0, SEEK_END);
    }
    if (fNameInObj)
        HeapFree(Heap::hheap, 0, (void*)sz);
    FileSeek(fd, ibSave, SEEK_SET);
    return pimplib;
}

// @ 0x004372a0
// regs: hdr=edi
void __stdcall CreateMember(IMAGE* pimage, LIB* plib, _IMAGE_FILE_HEADER& fh, IMPORT_OBJECT_HEADER& hdr, int fd, bool fNameInObj, bool fDelay,
                            const char* szName, const unsigned short* szDll, _IMAGE_SECTION_HEADER* psh, unsigned char* pb,
                            ImportData* pid, CImplib** ppimplib, bool* pfNew, bool fOrd, _IMAGE_ARCHIVE_MEMBER_HEADER* pah)
{
    CImplib* pimplib = CreateTmpImplib(pimage, plib, fd, hdr, &fh, szDll, fNameInObj);
    *ppimplib = pimplib;
    FileSeek(pimplib->fd, 0, SEEK_END);
    ImportDataHdr* pidh = (ImportDataHdr*)pid;
    pidh->bType = hdr.Type;
    pidh->wMachine = hdr.Machine;
    pidh->wNameType = hdr.NameType;
    pidh->wHint = hdr.Ordinal;
    if (fDelay) {
        unsigned short wMachine = fNameInObj ? hdr.Machine : fh.Machine;
        pimplib->EmitDelayLoadCode(plib->fFirstDelay, fNameInObj, hdr, fd, &fh, wMachine, szName, psh, pb, pid, pfNew);
        plib->fFirstDelay = false;
    } else {
        pimplib->GenerateThunk(fd, hdr, fOrd, pah, &fh, psh, pb, pid);
    }
}
