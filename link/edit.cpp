// edit.obj (link.exe 0x449c90-0x44cd5f): `link /edit` (editbin): the editor's usage, argument handling and the
// switches it implements (/ALLOWBIND /ALLOWISOLATION /BIND /DYNAMICBASE /HEAP /INTEGRITYCHECK /LARGEADDRESSAWARE
// /NOSTUB /NXCOMPAT /OSVERSION /REBASE /RELEASE /SECTION /STACK /SUBSYSTEM /SWAPRUN /SYMBOL /TSAWARE /VERSION),
// plus the two COFF symbol table renamers. 9 functions. Status: edit.md.
#include "link.h"
#include <time.h>
#include <errno.h>
#include <imagehlp.h>

#ifndef IMAGE_DLLCHARACTERISTICS_NX_COMPAT
#define IMAGE_DLLCHARACTERISTICS_NX_COMPAT 0x0100
#endif
#ifndef IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE
#define IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE 0x0040
#endif
#ifndef IMAGE_DLLCHARACTERISTICS_TERMINAL_SERVER_AWARE
#define IMAGE_DLLCHARACTERISTICS_TERMINAL_SERVER_AWARE 0x8000
#endif
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct ARP {                    // a parsed switch "name:val1,val2" (ParpParseSz; lnkmain.obj's)
    const wchar_t* szSwitch;    // 0x00
    unsigned short carg;        // 0x04
    struct { const wchar_t* szKey; const wchar_t* szVal; } rgarg[1];   // 0x08, 8 bytes each: "key=val" or just "val"
};

struct ARGUMENT_LIST {          // one command-line argument (0x28 bytes; the editor reads these fields only)
    void* pmod;                 // 0x00
    wchar_t* sz;                // 0x04 the argument without its leading '/' or '-'
    wchar_t* szOrig;            // 0x08
    ARGUMENT_LIST* pargNext;    // 0x0c
    ARP* parp;                  // 0x10 ParpParseSz of sz (set by EditorMain)
    char padTail[0x28 - 0x14];
};

struct NAME_LIST {              // list of ARGUMENT_LISTs (12 bytes)
    ARGUMENT_LIST* pargFirst;   // 0x00
    ARGUMENT_LIST* pargLast;    // 0x04
    unsigned long c;            // 0x08
};

struct _IMAGE_SYMBOL_EX {       // extended-section-number symbol (20 bytes; shared.obj's)
    union { BYTE ShortName[8]; struct { DWORD Short; DWORD Long; } Name; } N;
    DWORD Value;
    DWORD SectionNumber;
    WORD Type;
    BYTE StorageClass;
    BYTE NumberOfAuxSymbols;
};

struct LinkerInputFileHeaderInfo {      // ReadFileHeader's output (the payload depends on `type`)
    int type;                           // 0x00: 1 native obj (hdr), 2 /bigobj (56-byte header in rgdw)
    union {
        _IMAGE_FILE_HEADER hdr;         // 0x04
        unsigned long rgdw[14];
    };
};

struct BIGOBJ_HEADER {                  // ANON_OBJECT_HEADER_BIGOBJ (0x38 bytes); also holds the file header fields of
    WORD Sig1, Sig2, Version, Machine;  // a plain object at the same addresses (Machine, TimeDateStamp,
    DWORD TimeDateStamp;                // NumberOfSections, PointerToSymbolTable, NumberOfSymbols)
    BYTE ClassID[16];
    DWORD SizeOfData, Flags, MetaDataSize, MetaDataOffset;
    DWORD NumberOfSections, PointerToSymbolTable, NumberOfSymbols;
};

class IMAGE {                           // 1000 bytes (InitImage); only the fields the editor fills
public:
    char pad000[0x40];
    _IMAGE_FILE_HEADER ImgFileHdr;      // 0x40
    _IMAGE_OPTIONAL_HEADER64 ImgOptHdr; // 0x54
    char pad144[0x26c - 0x144];
    unsigned long dwOptExtra;           // 0x26c
    _IMAGE_DATA_DIRECTORY rgdd[16];     // 0x270
    char pad2f0[1000 - 0x2f0];
    void Init(void);                    // 0x456460
    void Checksum(void);                // 0x4930b0
};

// the editor's working copy of the file being edited (statics of this module's neighbours; VA in comments)
static _IMAGE_DATA_DIRECTORY g_rgdd[16];    // 0x4a8340 data directories (ReadOptionalHeader)
static unsigned long g_dwOh;                // 0x4a83c0
static unsigned short g_cbOptHdr;           // 0x4a83c4 SizeOfOptionalHeader
static _IMAGE_OPTIONAL_HEADER64 g_oh64;     // 0x4a83c8 (0x4a83f0 OS version, 0x4a83f4 image version, 0x4a83f8 subsystem version,
                                            //  0x4a8408 CheckSum, 0x4a840c Subsystem, 0x4a840e DllCharacteristics, 0x4a8410..0x4a8428 stack/heap sizes)
static unsigned short g_wCharacteristics;   // 0x4a84b8
static BIGOBJ_HEADER g_bh;                  // 0x4a84bc (Machine 0x4a84c2, TimeDateStamp 0x4a84c4, NumberOfSections 0x4a84e8,
                                            //  PointerToSymbolTable 0x4a84ec, NumberOfSymbols 0x4a84f0)
static _IMAGE_SECTION_HEADER* g_rgsh;       // 0x4a84f4 section headers, 1-based (entry 0 is spare)
static bool g_fStrTabMapped, g_fStrTabRead, g_fSymTabMapped, g_fSymTabAlloc;   // 0x4b2b20..0x4b2b23 (shared.obj's)

// globals owned by other modules
extern const wchar_t* szPhase;                          // 0x4a530c
extern bool fExceptionsOff;                             // 0x4a5a0e
extern bool fNoLogo;                                    // 0x4a5a50
extern bool fReproducible;                              // 0x4a5a52
extern char ShortName[9];                               // 0x4a5f08 scratch for a symbol's 8-byte short name
extern NAME_LIST ArchiveFilenameArguments;              // 0x4a618c
extern NAME_LIST ObjectFilenameArguments;               // 0x4a6198
extern NAME_LIST SwitchArguments;                       // 0x4a61d8
extern const wchar_t* OutFilename;                      // 0x4a6228
extern char* StringTable;                               // 0x4a622c
extern int FileWriteHandle;                             // 0x4a6238

// other modules' functions (signatures from the PDB names)
__declspec(noreturn) void __cdecl FatalNoDelete(const wchar_t* szFile, unsigned int msg, ...);   // 0x44d9d0 errmsg.obj
void __stdcall EmitHelp(unsigned int, unsigned int);                                   // 0x493460
void __stdcall ParseCommandLine(int, unsigned short* const* const, const wchar_t*, const wchar_t*, bool);   // 0x48b9d0
void __stdcall PrintLogo(void);                                                        // 0x492ab0
void __stdcall OnExitCleanup(void);                                                    // 0x493590
ARP* __stdcall ParpParseSz(const wchar_t*, const wchar_t*);                            // 0x422a50
bool __stdcall FGotVal(const ARP*, unsigned short);                                    // 0x432490 regs: eax,ecx
bool __stdcall FValidSubsystemVersion(unsigned short, _IMAGE_OPTIONAL_HEADER64&, unsigned short, unsigned short, bool);  // 0x4738a0
int __stdcall FileOpen(const wchar_t*, int, int, unsigned long);                       // 0x414230
int __stdcall FileClose(int, bool);                                                    // 0x4145d0
long __stdcall FileSeek(int, long, int);                                               // 0x4122d0
unsigned int __stdcall FileWrite(int, const void*, unsigned int);                      // 0x412320
void __stdcall FileRead(int, void*, unsigned int);                                     // 0x4214b0
long __stdcall FileTell(int);                                                          // 0x421630
unsigned char* __stdcall PbMappedRegion(int, unsigned long, unsigned long);            // 0x415c20
void __stdcall FreePv(void*);                                                          // 0x412260
const char* __stdcall SzObjSectionName(const char*, const char*);                      // 0x492c10 regs: edx,edi
void __stdcall SetSymbolShortName(char* const, const char*);                           // 0x496be0
void __stdcall ReadFileHeader(int, const wchar_t*, LinkerInputFileHeaderInfo*, _IMAGE_FILE_HEADER*);   // 0x492520
bool __stdcall FValidFileHdr(const wchar_t*, const LinkerInputFileHeaderInfo&);        // 0x492e40
void __stdcall ReadOptionalHeader(int, _IMAGE_OPTIONAL_HEADER64&, unsigned long&, unsigned long, _IMAGE_DATA_DIRECTORY*);   // 0x4928c0
void __stdcall ConvertOHdr64To32(unsigned long, _IMAGE_OPTIONAL_HEADER64*, _IMAGE_OPTIONAL_HEADER*);   // 0x4926f0
bool __stdcall ReadStringTableMapped(int, long, unsigned long*, char**, unsigned long);   // 0x492210
template<class T> T* __stdcall ReadSymbolTableT(int, unsigned long, unsigned long, bool);  // 0x4941e0 / 0x494310
template<> _IMAGE_SYMBOL_EX* __stdcall ReadSymbolTableT<_IMAGE_SYMBOL_EX>(int, unsigned long, unsigned long, bool);
template<> _IMAGE_SYMBOL* __stdcall ReadSymbolTableT<_IMAGE_SYMBOL>(int, unsigned long, unsigned long, bool);

// edit.obj
template<class T> bool __stdcall ParseSymbolTable(int, const char*, const char*, unsigned long);   // 0x44c940 / 0x44cb50
void __stdcall ParseSection(const wchar_t*, const char**, const char**, unsigned long*, const wchar_t*, unsigned long, bool);
void __stdcall ParseReserveCommit(const wchar_t*, unsigned __int64*, unsigned __int64*);
void __stdcall ParseSymbol(const wchar_t*, const wchar_t*, bool);

// @ 0x00449c90
// /? or no arguments: print the editbin help (message 0x24cf) and exit
void __stdcall EditorUsage(void)
{
    EmitHelp(0x24cf, 0);
    exit(0x44c);
}

// @ 0x00449cb0
// regs: esi=parg (the file's ARGUMENT_LIST); makes sure the file can be opened read/write, and when the
// user's name differs from the one found (szOrig), copies that one over it first
void __stdcall PrepareToModifyFile(ARGUMENT_LIST* parg)
{
    int fd = FileOpen(parg->sz, 0x8002, 0, 0);
    FileClose(fd, true);
    if (parg->szOrig != NULL && wcscmp(parg->szOrig, parg->sz) != 0) {
        fd = FileOpen(parg->szOrig, 0x8002, 0, 0);
        FileClose(fd, true);
        if (!CopyFileW(parg->szOrig, parg->sz, FALSE))
            FatalNoDelete(parg->sz, 0x47c, parg->szOrig);
    }
}

// @ 0x00449d60
// /SECTION:name[=newname][,flags]: finds the section(s) called `name` in the section header table, renames
// and/or changes the characteristics, writes each changed header back. A new name longer than 8 characters
// goes into the string table: *pibNewName is then the offset it will have there (else 0), and the caller
// renames the symbols too (ParseSymbolTable). Out: *ppszOld/*ppszNew = the UTF-8 names (caller frees).
void __stdcall ParseSection(const wchar_t* sz, const char** ppszOld, const char** ppszNew, unsigned long* pibNewName,
                            const wchar_t* szFile, unsigned long ibPe, bool fBigObj)
{
    bool fFound = false;
    bool fAppend = false;           // new name needs a string table entry
    unsigned long cbNew = 0;        // strlen of the new name
    unsigned long cbStr = (StringTable == NULL) ? 4 : *(unsigned long*)StringTable;

    // old name
    const wchar_t* pw = sz;
    while (*pw != 0 && *pw != L'=' && *pw != L',')
        pw++;
    size_t cch = pw - sz;
    if (cch == 0)
        FatalNoDelete(NULL, 0x471, sz);
    wchar_t* wszOld = (wchar_t*)PvAllocInl((cch + 1) * sizeof(wchar_t));
    wcsncpy_s(wszOld, cch + 1, sz, _TRUNCATE);
    char* szOld = SzUtf8Dup(wszOld);

    // new name
    char* szNew = NULL;
    if (*pw == L'=') {
        const wchar_t* pwNew = ++pw;
        while (*pw != 0 && *pw != L'=' && *pw != L',')
            pw++;
        cch = pw - pwNew;
        if (cch == 0)
            FatalNoDelete(NULL, 0x471, sz);
        wchar_t* wszNew = (wchar_t*)PvAllocInl((cch + 1) * sizeof(wchar_t));
        wcsncpy_s(wszNew, cch + 1, pwNew, _TRUNCATE);
        szNew = SzUtf8Dup(wszNew);
        HeapFree(Heap::hheap, 0, wszNew);
        cbNew = (unsigned long)strlen(szNew);
        if (cbNew > 8 && strlen(szOld) < cbNew) {
            // the name must go into the string table: not possible in an image
            unsigned long dw = 0;
            FileSeek(FileWriteHandle, 0, SEEK_SET);
            FileRead(FileWriteHandle, &dw, 4);
            if (dw == 0x5a4d)
                FatalNoDelete(NULL, 0x471, sz);
            if (cbStr > 9999999)
                FatalNoDelete(NULL, 0x518, sz);
            fAppend = true;
        }
    }

    // ,flags
    if (*pw == L',')
        pw++;
    else if (*pw != 0)
        FatalNoDelete(NULL, 0x471, sz);

    unsigned long mskSet = 0, mskClr = 0;
    unsigned long* pmsk = &mskSet;
    for (; *pw != 0; pw++) {
        switch (*pw) {
        case L'!':
        case L'n':                          // the next flag is removed instead of set
            if (pw[1] == 0)
                FatalNoDelete(NULL, 0x471, sz);
            pmsk = &mskClr;
            continue;
        case L'a':                          // alignment: a1 a2 a4 a8 ap at as ax
            *pmsk &= ~0x00f00008UL;
            mskClr |= 0x00f00008UL;
            if (pmsk != &mskClr) {
                pw++;
                switch (*pw) {
                case L'1': *pmsk |= 0x100000; break;
                case L'2': *pmsk |= 0x200000; break;
                case L'4': *pmsk |= 0x300000; break;
                case L'8': *pmsk |= 0x400000; break;
                case L'p': *pmsk |= 0x500000; break;
                case L's': *pmsk |= 0x700000; break;
                case L't': *pmsk |= 0x600000; break;
                case L'x': *pmsk |= 8; break;
                default:   FatalNoDelete(NULL, 0x471, sz);
                }
            }
            break;
        case L'c': *pmsk |= IMAGE_SCN_CNT_CODE; break;
        case L'd': *pmsk |= IMAGE_SCN_MEM_DISCARDABLE; break;
        case L'e': *pmsk |= IMAGE_SCN_MEM_EXECUTE; break;
        case L'i': *pmsk |= IMAGE_SCN_CNT_INITIALIZED_DATA; break;
        case L'k': (pmsk == &mskSet ? mskClr : mskSet) |= IMAGE_SCN_MEM_NOT_CACHED; break;
        case L'm': *pmsk |= IMAGE_SCN_LNK_REMOVE; break;
        case L'o': *pmsk |= IMAGE_SCN_LNK_INFO; break;
        case L'p': (pmsk == &mskSet ? mskClr : mskSet) |= IMAGE_SCN_MEM_NOT_PAGED; break;
        case L'r': *pmsk |= IMAGE_SCN_MEM_READ; break;
        case L's': *pmsk |= IMAGE_SCN_MEM_SHARED; break;
        case L'u': *pmsk |= IMAGE_SCN_CNT_UNINITIALIZED_DATA; break;
        case L'w': *pmsk |= IMAGE_SCN_MEM_WRITE; break;
        default:
            FatalNoDelete(NULL, 0x471, sz);
        }
        pmsk = &mskSet;
    }

    // every section called `name`
    for (unsigned long i = 1; i <= g_bh.NumberOfSections; i++) {
        _IMAGE_SECTION_HEADER* psh = &g_rgsh[i];
        const char* szName = SzObjSectionName((const char*)psh->Name, StringTable);
        if (strcmp(szOld, szName) != 0)
            continue;
        fFound = true;
        if (szNew != NULL) {
            if (cbNew <= 8) {
                memcpy(psh->Name, szNew, 8);
            } else if (fAppend) {
                _snprintf_s((char*)psh->Name, 8, _TRUNCATE, "/%7u", cbStr);
            } else {
                unsigned int ib;
                if (sscanf_s((const char*)psh->Name + 1, "%7u", &ib) == 1)
                    strcpy(StringTable + ib, szNew);
            }
        }
        psh->Characteristics = (psh->Characteristics & ~mskClr) | mskSet;
        unsigned long ib = ibPe + (fBigObj ? 0x38 : 0x14) + g_cbOptHdr + (i - 1) * sizeof(_IMAGE_SECTION_HEADER);
        FileSeek(FileWriteHandle, ib, SEEK_SET);
        FileWrite(FileWriteHandle, psh, sizeof(_IMAGE_SECTION_HEADER));
    }

    if (!fFound) {
        Warning(NULL, 0xfc7, wszOld);
    } else if (szNew != NULL && fAppend) {
        unsigned long cbDummy;
        g_fStrTabRead = false;
        if (!ReadStringTableMapped(FileWriteHandle,
                                   g_bh.PointerToSymbolTable + g_bh.NumberOfSymbols * (fBigObj ? 0x14 : 0x12),
                                   &cbDummy, &StringTable, cbNew + 1))
            Fatal(NULL, LNK_OUTOFMEMORY);
        *(unsigned long*)StringTable = cbStr + cbNew + 1;
        memcpy(StringTable + cbStr, szNew, cbNew + 1);
    }
    HeapFree(Heap::hheap, 0, wszOld);
    *pibNewName = fAppend ? cbStr : 0;
    *ppszNew = szNew;
    *ppszOld = szOld;
}

// @ 0x0044a610
// regs: ebx=pCommit esi=sz edi=pReserve. "reserve[,commit]" for /STACK and /HEAP (decimal, 0x hex or 0 octal),
// each rounded up to a multiple of 4
void __stdcall ParseReserveCommit(const wchar_t* sz, unsigned __int64* pReserve, unsigned __int64* pCommit)
{
    unsigned __int64 cbReserve, cbCommit;
    wchar_t szJunk[256];
    int ret;

    if (*sz == 0) {
        ret = 0;
    } else if (*sz == L',') {
        swscanf_s(sz, L",%I64i%s", &cbCommit, szJunk, 256);
        ret = 2;
    } else {
        int n = swscanf_s(sz, L"%I64i,%I64i%s", &cbReserve, &cbCommit, szJunk, 256);
        ret = (n == 1) ? 1 : (n == 2) ? 3 : 0;
    }
    if (ret == 1) {                     // reserve only
        if (cbReserve & 3)
            cbReserve = (cbReserve & ~3ULL) + 4;
        *pReserve = cbReserve;
        return;
    }
    if (ret != 2) {                     // 3: both, 0: nothing usable
        if (ret != 3)
            FatalNoDelete(NULL, 0x45d, sz);
        if (cbReserve & 3)
            cbReserve = (cbReserve & ~3ULL) + 4;
        *pReserve = cbReserve;
    }
    if (cbCommit & 3)
        cbCommit = (cbCommit & ~3ULL) + 4;
    *pCommit = cbCommit;
}

// @ 0x0044a760
// /SYMBOL:old=new: renames a symbol in the COFF symbol table (a name longer than 8 characters that is not
// shorter than the old one goes at the end of the string table)
void __stdcall ParseSymbol(const wchar_t* sz, const wchar_t* szFile, bool fBigObj)
{
    unsigned long cbStr = (StringTable == NULL) ? 4 : *(unsigned long*)StringTable;
    bool fAppend = false;
    unsigned long dw;

    const wchar_t* pwEq = wcschr(sz, L'=');
    if (pwEq == NULL)
        FatalNoDelete(NULL, 0x519, sz);
    size_t cch = (pwEq - sz) + 1;
    wchar_t* wszOld = (wchar_t*)PvAllocInl(cch * sizeof(wchar_t));
    wcsncpy_s(wszOld, cch, sz, _TRUNCATE);
    char* szOld = SzUtf8Dup(wszOld);
    if (wcschr(pwEq + 1, L'=') != NULL)
        FatalNoDelete(NULL, 0x519, sz);
    char* szNew = SzUtf8Dup(pwEq + 1);
    size_t cbNew = strlen(szNew);
    if (cbNew > 8 && strlen(szOld) < cbNew) {
        FileSeek(FileWriteHandle, 0, SEEK_SET);
        FileRead(FileWriteHandle, &dw, 4);
        if (dw == 0x5a4d)
            FatalNoDelete(NULL, 0x519, sz);
        fAppend = true;
    }
    bool fOk;
    if (!fBigObj)
        fOk = ParseSymbolTable<_IMAGE_SYMBOL>(FileWriteHandle, szOld, szNew, fAppend ? cbStr : 0);
    else
        fOk = ParseSymbolTable<_IMAGE_SYMBOL_EX>(FileWriteHandle, szOld, szNew, fAppend ? cbStr : 0);
    if (!fOk) {
        Warning(NULL, 0x109a, wszOld);
    } else if (fAppend) {
        unsigned long cbDummy;
        g_fStrTabRead = false;
        if (!ReadStringTableMapped(FileWriteHandle,
                                   g_bh.PointerToSymbolTable + g_bh.NumberOfSymbols * (fBigObj ? 0x14 : 0x12),
                                   &cbDummy, &StringTable, cbNew + 1))
            Fatal(NULL, LNK_OUTOFMEMORY);
        *(unsigned long*)StringTable = cbStr + 1 + (unsigned long)cbNew;
        memcpy(StringTable + cbStr, szNew, cbNew + 1);
    }
    HeapFree(Heap::hheap, 0, wszOld);
    HeapFree(Heap::hheap, 0, szOld);
    HeapFree(Heap::hheap, 0, szNew);
}

// @ 0x0044a9a0
// regs: none (the first argument, the file handle, is also in FileWriteHandle). Applies each editing switch
// (those after the first are processed with the file's headers already read into the g_* working copy).
// fBigObj is passed as a long whose low byte is the flag.
void __stdcall ProcessEditorSwitches(int fd, const wchar_t* szFile, int ibPe, long fBigObj, bool)
{
    if (SwitchArguments.c == 0)
        Warning(NULL, 0xfc9);
    ARGUMENT_LIST* parg = SwitchArguments.pargFirst;
    for (unsigned long iarg = 0; iarg < SwitchArguments.c; iarg++, parg = parg->pargNext) {
        ARP* parp = parg->parp;
        unsigned short i;
        const wchar_t* sw = parp->szSwitch;

        if (wcscmp(sw, L"?") == 0)
            continue;

        if (_wcsicmp(sw, L"allowbind") == 0) {                      // /ALLOWBIND[:NO]
            g_oh64.DllCharacteristics &= ~0x800;
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                if (_wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                g_oh64.DllCharacteristics |= 0x800;
            }
        } else if (_wcsicmp(sw, L"allowisolation") == 0) {          // /ALLOWISOLATION[:NO]
            if (g_wCharacteristics & IMAGE_FILE_DLL) {
                Warning(szFile, 0x1084, L"ALLOWISOLATION");
                continue;
            }
            g_oh64.DllCharacteristics &= ~0x200;
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                if (_wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                g_oh64.DllCharacteristics |= 0x200;
            }
        } else if (_wcsicmp(sw, L"bind") == 0) {                    // done by EditorMain
            continue;
        } else if (_wcsicmp(sw, L"dynamicbase") == 0) {             // /DYNAMICBASE[:NO]
            g_oh64.DllCharacteristics |= IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE;
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                if (_wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                g_oh64.DllCharacteristics &= ~IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE;
            }
        } else if (_wcsicmp(sw, L"heap") == 0) {                    // /HEAP:reserve[,commit]
            ParseReserveCommit(parg->sz + 5, &g_oh64.SizeOfHeapReserve, &g_oh64.SizeOfHeapCommit);
        } else if (_wcsicmp(sw, L"integritycheck") == 0) {          // /INTEGRITYCHECK[:NO]
            g_oh64.DllCharacteristics |= 0x80;
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                if (_wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                g_oh64.DllCharacteristics &= ~0x80;
            }
        } else if (_wcsicmp(sw, L"largeaddressaware") == 0) {       // /LARGEADDRESSAWARE[:NO]
            g_wCharacteristics |= IMAGE_FILE_LARGE_ADDRESS_AWARE;
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                if (_wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                g_wCharacteristics &= ~IMAGE_FILE_LARGE_ADDRESS_AWARE;
            }
        } else if (_wcsicmp(sw, L"nostub") == 0) {                  // /NOSTUB: replace the DOS stub by the bare 0x80-byte header
            int cbStub = ibPe - 4;
            if (g_cbOptHdr == 0 || cbStub < 0x80) {
                Warning(NULL, 0xfdd);
                continue;
            }
            extern const unsigned char DosHeaderArray[0x80];        // 0x401a80
            FileSeek(FileWriteHandle, 0, SEEK_SET);
            FileWrite(FileWriteHandle, DosHeaderArray, 0x80);
            unsigned char b = 0;
            for (int n = cbStub - 0x80; n > 0; n--)                 // zero the rest of the old stub
                FileWrite(FileWriteHandle, &b, 1);
            FileSeek(FileWriteHandle, 0x1c, SEEK_SET);
            FileWrite(FileWriteHandle, &cbStub, 4);                 // e_lfanew
        } else if (_wcsicmp(sw, L"nxcompat") == 0) {                // /NXCOMPAT[:NO]
            g_oh64.DllCharacteristics |= IMAGE_DLLCHARACTERISTICS_NX_COMPAT;
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                if (_wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                g_oh64.DllCharacteristics &= ~IMAGE_DLLCHARACTERISTICS_NX_COMPAT;
            }
        } else if (_wcsicmp(sw, L"osversion") == 0 || _wcsicmp(sw, L"version") == 0) {   // /OSVERSION:major[.minor]  /VERSION:major[.minor]
            bool fOs = _wcsicmp(sw, L"osversion") == 0;
            if (!FGotVal(parp, 0))
                FatalNoDelete(NULL, 0x47a, parg->sz);
            if (parp->rgarg[0].szKey != NULL)
                FatalNoDelete(fOs ? NULL : szFile, 0x45d, parg->sz);
            const wchar_t* szVer = parp->rgarg[0].szVal;
            unsigned int major, minor = 0;
            i = 1;
            const wchar_t* pwDot = wcschr(szVer, L'.');
            if (pwDot != NULL && (swscanf_s(pwDot + 1, L"%u", &minor) != 1 || minor > 0xffff))
                FatalNoDelete(szFile, 0x47b, parg->sz);
            if (swscanf_s(szVer, L"%u", &major) != 1 || major > 0xffff)
                FatalNoDelete(szFile, 0x47b, parg->sz);
            if (fOs) {
                g_oh64.MajorOperatingSystemVersion = (WORD)major;
                g_oh64.MinorOperatingSystemVersion = (WORD)minor;
            } else {
                g_oh64.MajorImageVersion = (WORD)major;
                g_oh64.MinorImageVersion = (WORD)minor;
            }
            if (parp->carg > i)
                Warning(NULL, 0xfd8, parg->sz);
        } else if (_wcsicmp(sw, L"rebase") == 0) {                  // done by EditorMain
            continue;
        } else if (_wcsicmp(sw, L"release") == 0) {                 // /RELEASE: set the image checksum
            if (g_cbOptHdr != 0)
                g_oh64.CheckSum = 1;
        } else if (_wcsicmp(sw, L"section") == 0) {                 // /SECTION:name[=new][,flags]
            const char* szOld;
            const char* szNew;
            unsigned long ibNewName;
            ParseSection(parg->sz + 8, &szOld, &szNew, &ibNewName, szFile, ibPe, (bool)(char)fBigObj);
            if (szNew != NULL) {
                if ((char)fBigObj)
                    ParseSymbolTable<_IMAGE_SYMBOL_EX>(fd, szOld, szNew, ibNewName);
                else
                    ParseSymbolTable<_IMAGE_SYMBOL>(fd, szOld, szNew, ibNewName);
            }
            FreePv((void*)szOld);
            FreePv((void*)szNew);
        } else if (_wcsicmp(sw, L"stack") == 0) {                   // /STACK:reserve[,commit]
            ParseReserveCommit(parg->sz + 6, &g_oh64.SizeOfStackReserve, &g_oh64.SizeOfStackCommit);
        } else if (_wcsicmp(sw, L"subsystem") == 0) {               // /SUBSYSTEM:name[,major.minor]
            if (!FGotVal(parp, 0))
                FatalNoDelete(NULL, 0x47a, parg->sz);
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                const wchar_t* szVal = parp->rgarg[i].szVal;
                if (i == 0) {
                    if (_wcsicmp(szVal, L"console") == 0)                        g_oh64.Subsystem = IMAGE_SUBSYSTEM_WINDOWS_CUI;
                    else if (_wcsicmp(szVal, L"efi_application") == 0)           g_oh64.Subsystem = 10;
                    else if (_wcsicmp(szVal, L"efi_boot_service_driver") == 0)   g_oh64.Subsystem = 11;
                    else if (_wcsicmp(szVal, L"efi_rom") == 0)                   g_oh64.Subsystem = 13;
                    else if (_wcsicmp(szVal, L"efi_runtime_driver") == 0)        g_oh64.Subsystem = 12;
                    else if (_wcsicmp(szVal, L"native") == 0)                    g_oh64.Subsystem = IMAGE_SUBSYSTEM_NATIVE;
                    else if (_wcsicmp(szVal, L"posix") == 0)                     g_oh64.Subsystem = IMAGE_SUBSYSTEM_POSIX_CUI;
                    else if (_wcsicmp(szVal, L"windows") == 0)                   g_oh64.Subsystem = IMAGE_SUBSYSTEM_WINDOWS_GUI;
                    else if (_wcsicmp(szVal, L"windowsce") == 0)                 g_oh64.Subsystem = IMAGE_SUBSYSTEM_WINDOWS_CE_GUI;
                    else if (_wcsicmp(szVal, L"xbox") == 0)                      g_oh64.Subsystem = 14;
                    else if (_wcsicmp(szVal, L"boot_application") == 0)          g_oh64.Subsystem = 16;
                    else
                        FatalNoDelete(NULL, 0x45d, parg->sz);
                } else if (i == 1) {
                    unsigned int major, minor = 0;
                    const wchar_t* pwDot = wcschr(szVal, L'.');
                    if (pwDot != NULL && (swscanf_s(pwDot + 1, L"%u", &minor) != 1 || minor > 0xffff))
                        FatalNoDelete(szFile, 0x47b, parg->sz);
                    if (swscanf_s(szVal, L"%u", &major) != 1 || major > 0xffff)
                        FatalNoDelete(szFile, 0x47b, parg->sz);
                    if (!FValidSubsystemVersion(g_bh.Machine, g_oh64, (unsigned short)major, (unsigned short)minor, true))
                        Warning(NULL, 0x1091, szVal);
                    g_oh64.MajorSubsystemVersion = (WORD)major;
                    g_oh64.MinorSubsystemVersion = (WORD)minor;
                } else {
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                }
            }
        } else if (_wcsicmp(sw, L"swaprun") == 0) {                 // /SWAPRUN:{CD|NET|!CD|!NET}
            if (!FGotVal(parp, 0))
                FatalNoDelete(NULL, 0x47a, parg->sz);
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                const wchar_t* szVal = parp->rgarg[i].szVal;
                if (_wcsicmp(szVal, L"cd") == 0)
                    g_wCharacteristics |= IMAGE_FILE_REMOVABLE_RUN_FROM_SWAP;
                else if (_wcsicmp(szVal, L"net") == 0)
                    g_wCharacteristics |= IMAGE_FILE_NET_RUN_FROM_SWAP;
                else if (_wcsicmp(szVal, L"!cd") == 0)
                    g_wCharacteristics &= ~IMAGE_FILE_REMOVABLE_RUN_FROM_SWAP;
                else if (_wcsicmp(szVal, L"!net") == 0)
                    g_wCharacteristics &= ~IMAGE_FILE_NET_RUN_FROM_SWAP;
                else
                    FatalNoDelete(NULL, 0x45d, parg->sz);
            }
        } else if (_wcsicmp(sw, L"symbol") == 0) {                  // /SYMBOL:old=new
            ParseSymbol(parg->sz + 7, szFile, (bool)(char)fBigObj);
        } else if (_wcsicmp(sw, L"tsaware") == 0) {                 // /TSAWARE[:NO]
            if ((g_wCharacteristics & IMAGE_FILE_DLL) && parp->carg == 0) {
                Warning(szFile, 0x1084, L"TSAWARE");
                continue;
            }
            g_oh64.DllCharacteristics |= IMAGE_DLLCHARACTERISTICS_TERMINAL_SERVER_AWARE;
            for (i = 0; i < parp->carg; i++) {
                if (parp->rgarg[i].szKey != NULL)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                if (_wcsicmp(parp->rgarg[i].szVal, L"no") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                g_oh64.DllCharacteristics &= ~IMAGE_DLLCHARACTERISTICS_TERMINAL_SERVER_AWARE;
            }
        } else if (_wcsicmp(sw, L"xoff") == 0) {                    // /XOFF
            fExceptionsOff = true;
            if (parp->carg > 0)
                Warning(NULL, 0xfd8, parg->sz);
        } else {
            Warning(NULL, 0xfcc, parg->sz);                         // unrecognized switch
        }
    }
}

// @ 0x0044b650
// link /edit: parses the command line, runs /BIND and /REBASE over the files, then for each file reads its
// headers, applies ProcessEditorSwitches and writes the headers back
int __stdcall EditorMain(int argc, unsigned short** const argv)
{
    if (argc < 2)
        EditorUsage();
    ParseCommandLine(argc, argv, NULL, NULL, false);

    // /NOLOGO: take it out of the switch list
    ARGUMENT_LIST* parg = SwitchArguments.pargFirst;
    ARGUMENT_LIST** ppargPrev = &SwitchArguments.pargFirst;
    for (unsigned long i = 0; i < SwitchArguments.c; i++) {
        if (_wcsicmp(parg->sz, L"nologo") == 0) {
            *ppargPrev = parg->pargNext;
            fNoLogo = true;
            HeapFree(Heap::hheap, 0, parg);
            SwitchArguments.c--;
            break;
        }
        ppargPrev = &parg->pargNext;
        parg = parg->pargNext;
    }
    PrintLogo();

    // libraries make no sense for the editor
    parg = ArchiveFilenameArguments.pargFirst;
    for (unsigned long i = 0; i < ArchiveFilenameArguments.c; i++, parg = parg->pargNext)
        Warning(NULL, 0xfcf, parg->szOrig);

    // /BIND and /REBASE act on the files as a whole
    parg = SwitchArguments.pargFirst;
    for (unsigned long iarg = 0; iarg < SwitchArguments.c; iarg++, parg = parg->pargNext) {
        ARP* parp = ParpParseSz(NULL, parg->sz);
        parg->parp = parp;
        if (wcscmp(parp->szSwitch, L"?") == 0)
            EditorUsage();

        if (_wcsicmp(parp->szSwitch, L"bind") == 0) {          // /BIND[:PATH=path]
            const wchar_t* szPath = NULL;
            for (unsigned short i = 0; i < parp->carg; i++) {
                szPath = parp->rgarg[i].szVal;
                if (parp->rgarg[i].szKey == NULL || _wcsicmp(parp->rgarg[i].szKey, L"path") != 0)
                    FatalNoDelete(NULL, 0x45d, parg->sz);
            }
            ARGUMENT_LIST* pargFile = ObjectFilenameArguments.pargFirst;
            for (unsigned long ifile = 0; ifile < ObjectFilenameArguments.c; ifile++, pargFile = pargFile->pargNext) {
                PrepareToModifyFile(pargFile);
                char* szFile = SzDupWsz(pargFile->sz);
                char* szDllPath = (szPath == NULL) ? NULL : SzDupWsz(szPath);
                BindImageEx(0, szFile, szDllPath, NULL, NULL);
                HeapFree(Heap::hheap, 0, szFile);
                if (szDllPath != NULL)
                    HeapFree(Heap::hheap, 0, szDllPath);
            }
        } else if (_wcsicmp(parp->szSwitch, L"rebase") == 0) { // /REBASE[:BASE=addr][,BASEFILE][,DOWN]
            unsigned __int64 base = 0x400000;
            bool fDown = false;
            const wchar_t* szBaseFile = NULL;
            FILE* pfBase = NULL;
            _tzset();
            __time64_t tm = fReproducible ? -1 : _time64(NULL);
            for (unsigned short i = 0; i < parp->carg; i++) {
                const wchar_t* szKey = parp->rgarg[i].szKey;
                const wchar_t* szVal = parp->rgarg[i].szVal;
                if (szKey != NULL) {
                    if (_wcsicmp(szKey, L"base") != 0)
                        FatalNoDelete(NULL, 0x45d);
                    wchar_t* pwEnd = NULL;
                    *_errno() = 0;
                    unsigned __int64 v = _wcstoui64(szVal, &pwEnd, 0);
                    if (pwEnd == szVal || *pwEnd != 0 || *_errno() == ERANGE)
                        FatalNoDelete(NULL, 0x47b, parg->sz);
                    base = v;
                } else if (_wcsicmp(szVal, L"basefile") == 0) {
                    szBaseFile = L"coffbase.txt";
                } else if (_wcsicmp(szVal, L"down") == 0) {
                    fDown = true;
                } else {
                    FatalNoDelete(NULL, 0x45d, parg->sz);
                }
            }
            if (szBaseFile != NULL) {
                pfBase = _wfsopen(szBaseFile, L"wt", _SH_DENYWR);
                if (pfBase == NULL)
                    FatalNoDelete(NULL, 0x490, szBaseFile);
            }
            ARGUMENT_LIST* pargFile = ObjectFilenameArguments.pargFirst;
            for (unsigned long ifile = 0; ifile < ObjectFilenameArguments.c; ifile++, pargFile = pargFile->pargNext) {
                PrepareToModifyFile(pargFile);
                unsigned __int64 baseIn = base;
                ULONG cbOld, cbNew;
                ULONG64 baseOld;
                char* szFile = SzDupWsz(pargFile->sz);
                if (!ReBaseImage64(szFile, NULL, TRUE, TRUE, fDown, 0, &cbOld, &baseOld, &cbNew, &base, (ULONG)tm)) {
                    DWORD dwErr = GetLastError();
                    if (dwErr == 0xc1)
                        Fatal(NULL, 0x496, pargFile->sz);
                    if (dwErr == 0xd9)
                        Fatal(NULL, 0x502, pargFile->sz);
                    if (dwErr == 0xda)
                        Fatal(NULL, 0x503, pargFile->sz);
                    Fatal(NULL, 0x497, pargFile->sz);
                }
                HeapFree(Heap::hheap, 0, szFile);
                if (pfBase != NULL) {
                    wchar_t szName[256];
                    _wsplitpath_s(pargFile->sz, NULL, 0, NULL, 0, szName, 256, NULL, 0);
                    fwprintf(pfBase, L"%s\t0x%016I64x\n", szName, fDown ? base : baseIn);
                }
            }
            if (pfBase != NULL)
                fclose(pfBase);
        }
    }

    // each file: read the headers, apply the switches, write the headers back
    parg = ObjectFilenameArguments.pargFirst;
    for (unsigned long ifile = 0; ifile < ObjectFilenameArguments.c; ifile++, parg = parg->pargNext) {
        PrepareToModifyFile(parg);
        OutFilename = parg->sz;
        int fd = FileOpen(parg->sz, 0x8002, 0, 0);
        FileWriteHandle = fd;

        unsigned short wMagic;
        FileRead(fd, &wMagic, 2);
        FileSeek(fd, -2, SEEK_CUR);
        if (wMagic == IMAGE_DOS_SIGNATURE) {
            IMAGE_DOS_HEADER dos;
            DWORD dwSig;
            FileRead(fd, &dos, sizeof(dos));
            FileSeek(fd, dos.e_lfanew, SEEK_SET);
            FileRead(fd, &dwSig, 4);
            if (dwSig != IMAGE_NT_SIGNATURE) {
                StdOutPuts(L"\nPE signature not found\n");
                FileClose(FileWriteHandle, true);
                continue;
            }
        }
        long ibPe = FileTell(fd);

        LinkerInputFileHeaderInfo hi;
        ReadFileHeader(fd, parg->sz, &hi, NULL);
        int cbFileHdr;
        int cbSym;
        if (hi.type == 1) {
            g_bh.NumberOfSections = hi.hdr.NumberOfSections;
            g_bh.Machine = hi.hdr.Machine;
            g_bh.PointerToSymbolTable = hi.hdr.PointerToSymbolTable;
            g_bh.TimeDateStamp = hi.hdr.TimeDateStamp;
            g_bh.NumberOfSymbols = hi.hdr.NumberOfSymbols;
            g_wCharacteristics = hi.hdr.Characteristics;
            g_cbOptHdr = hi.hdr.SizeOfOptionalHeader;
            cbFileHdr = 0x14;
            cbSym = 0x12;
        } else if (hi.type == 2) {
            g_cbOptHdr = 0;
            memcpy(&g_bh, hi.rgdw, sizeof(g_bh));
            g_wCharacteristics = 0;
            cbFileHdr = 0x38;
            cbSym = 0x14;
        } else {
            Warning(NULL, 0x1081, parg->sz);
            continue;
        }
        if (!FValidFileHdr(parg->szOrig, hi))
            continue;
        if (g_cbOptHdr != 0)
            ReadOptionalHeader(fd, g_oh64, g_dwOh, g_cbOptHdr, g_rgdd);
        StdOutPutc(L'\n');

        // section headers (1-based: entry 0 is spare)
        unsigned long cbSecHdrs = g_bh.NumberOfSections * sizeof(_IMAGE_SECTION_HEADER);
        g_rgsh = (_IMAGE_SECTION_HEADER*)PvAllocInl(cbSecHdrs + sizeof(_IMAGE_SECTION_HEADER));
        FileSeek(FileWriteHandle, ibPe + cbFileHdr + g_cbOptHdr, SEEK_SET);
        FileRead(FileWriteHandle, g_rgsh + 1, cbSecHdrs);

        // string table (objects only)
        if (wMagic != IMAGE_DOS_SIGNATURE) {
            unsigned long ibStr = g_bh.PointerToSymbolTable + g_bh.NumberOfSymbols * cbSym;
            if (ibStr == 0) {
                StringTable = NULL;
            } else {
                g_fStrTabMapped = false;
                unsigned long* pcb = (unsigned long*)PbMappedRegion(fd, ibStr, 4);
                if (pcb == NULL) {
                    StringTable = NULL;
                    FatalNoDelete(NULL, LNK_OUTOFMEMORY);
                }
                unsigned long cb = *pcb;
                if (cb == 0 || cb == 4) {
                    StringTable = NULL;
                } else {
                    char* pb = (char*)PbMappedRegion(fd, ibStr, cb);
                    if (pb == NULL || pb[cb - 1] != 0) {
                        StringTable = NULL;
                        FatalNoDelete(NULL, LNK_OUTOFMEMORY);
                    }
                    g_fStrTabMapped = true;
                    g_fStrTabRead = true;
                    StringTable = pb;
                }
            }
        }

        ProcessEditorSwitches(fd, parg->sz, ibPe, (long)(hi.type == 2), false);

        if (wMagic != IMAGE_DOS_SIGNATURE) {
            g_fStrTabRead = false;
            StringTable = NULL;
            _tzset();
            __time64_t tmNow;
            _time64(&tmNow);
            g_bh.TimeDateStamp = (DWORD)tmNow;
        }

        // write the (possibly modified) file header and optional header back
        FileSeek(FileWriteHandle, ibPe, SEEK_SET);
        _IMAGE_FILE_HEADER fh;
        fh.Machine = g_bh.Machine;
        fh.NumberOfSections = (WORD)g_bh.NumberOfSections;
        fh.TimeDateStamp = g_bh.TimeDateStamp;
        fh.PointerToSymbolTable = g_bh.PointerToSymbolTable;
        fh.NumberOfSymbols = g_bh.NumberOfSymbols;
        fh.SizeOfOptionalHeader = g_cbOptHdr;
        fh.Characteristics = g_wCharacteristics;
        if (hi.type == 2)
            FileWrite(FileWriteHandle, &g_bh, sizeof(g_bh));
        else
            FileWrite(FileWriteHandle, &fh, sizeof(fh));
        if (g_cbOptHdr != 0) {
            if (g_oh64.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
                _IMAGE_OPTIONAL_HEADER oh32;
                ConvertOHdr64To32(g_dwOh, &g_oh64, &oh32);
                FileWrite(FileWriteHandle, &oh32, g_cbOptHdr);
            } else {
                FileWrite(FileWriteHandle, &g_oh64, g_cbOptHdr);
            }
        }
        HeapFree(Heap::hheap, 0, g_rgsh);

        if (wMagic == IMAGE_DOS_SIGNATURE) {
            // an image: fix its checksum
            IMAGE* pimage = (IMAGE*)PvCallocInl(1000);
            pimage->Init();
            pimage->ImgFileHdr = fh;
            pimage->ImgOptHdr = g_oh64;
            pimage->dwOptExtra = g_dwOh;
            memcpy(pimage->rgdd, g_rgdd, sizeof(g_rgdd));
            pimage->Checksum();
        }
        FileClose(FileWriteHandle, true);
    }
    OnExitCleanup();
    return 0;
}

// @ 0x0044c940
// regs: ecx=fd. Renames the symbol called szOld to szNew in the COFF symbol table and writes the table back;
// a new name over 8 characters is written into the string table at its old position (ibNewName == 0) or
// pointed at ibNewName (appended by the caller). Returns whether the symbol was found.
template<class T>
bool __stdcall ParseSymbolTable(int fd, const char* szOld, const char* szNew, unsigned long ibNewName)
{
    if ((g_wCharacteristics & IMAGE_FILE_EXECUTABLE_IMAGE) || g_bh.PointerToSymbolTable == 0 || g_bh.NumberOfSymbols == 0)
        return false;
    szPhase = L"ParseSymbolTable.ReadSymbolTable";
    T* psym = ReadSymbolTableT<T>(fd, g_bh.PointerToSymbolTable, g_bh.NumberOfSymbols, true);
    bool fFound = false;
    for (unsigned long i = 0; i < g_bh.NumberOfSymbols; i += 1 + psym[i].NumberOfAuxSymbols) {
        T* ps = &psym[i];
        const char* szName;
        if (ps->N.Name.Short == 0) {
            szName = StringTable + ps->N.Name.Long;
        } else {
            memcpy(ShortName, ps->N.ShortName, 8);
            ShortName[8] = 0;
            szName = ShortName;
        }
        if (strcmp(szName, szOld) != 0)
            continue;
        fFound = true;
        if (strlen(szNew) <= 8) {
            SetSymbolShortName((char*)ps->N.ShortName, szNew);
        } else if (ibNewName == 0) {
            strcpy(StringTable + ps->N.Name.Long, szNew);
        } else {
            ps->N.Name.Short = 0;
            ps->N.Name.Long = ibNewName;
        }
    }
    FileSeek(FileWriteHandle, g_bh.PointerToSymbolTable, SEEK_SET);
    FileWrite(FileWriteHandle, psym, g_bh.NumberOfSymbols * sizeof(T));
    g_fSymTabAlloc = false;
    g_fSymTabMapped = false;
    return fFound;
}
template bool __stdcall ParseSymbolTable<_IMAGE_SYMBOL_EX>(int, const char*, const char*, unsigned long);

// @ 0x0044cb50
// the 18-byte-symbol variant of the above
template bool __stdcall ParseSymbolTable<_IMAGE_SYMBOL>(int, const char*, const char*, unsigned long);
