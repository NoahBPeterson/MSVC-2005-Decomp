// dbg.obj (link.exe 0x432690-0x435128): the linker's debug-information writer: opens/creates the PDB through mspdb80
// (PDB, DBI, TPI, Mod, DBG interfaces), adds symbols, types, lines, section contributions, publics and link info, the
// FPO/PDATA/XDATA/XFIXUP/OMAP/section-header DBG streams, and the PDB-name logic. 51 functions.
// First draft: every function written in address order with a "// @ 0x<va>" marker; status in dbg.md.
// Build: python3 tools/ltcg.py link.exe src/link/dbg.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal
#include "link.h"
#include <wchar.h>
#include <direct.h>

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

enum ERROR_TYPES { };                                   // DBG_AddTypesMod's result (1: type merge skipped, 2: warned/failed)
struct SO;                                              // pdb.h section offset record
struct XFIXUP;
struct _FPO_DATA;
struct EXTERNAL;
struct LIB;
struct CON;
struct MOD;
struct Mod;
struct DBI;
struct DBG;
struct TPI;
struct PDB;
struct LINK_INFO {                                      // DBI::AddLinkInfo's record; wchar_t strings follow at +0x18
    unsigned long cb;               // 0x00 total bytes
    unsigned long ver;              // 0x04 2
    unsigned long offszCwd;         // 0x08 0xc: wchar_t index of the current directory
    unsigned long offszCommand;     // 0x0c wchar_t index of the command line
    unsigned long cchCommand;       // 0x10 length of  "link.exe" -re -out:
    unsigned long offszLibs;        // 0x14 wchar_t index of the ';' separated library list
};

// ---- mspdb80 interfaces (vtable slot = offset / 4; slots the linker never calls are padded) --------------------
struct DBG {
    virtual int Close() = 0;   // slot 0 (0x0)
    virtual void _s1() = 0; virtual void _s2() = 0; virtual void _s3() = 0; virtual void _s4() = 0; virtual void _s5() = 0;
    virtual int Clear() = 0;   // slot 6 (0x18)
    virtual int Append(unsigned long cb, const void* pv) = 0;   // slot 7 (0x1c)
};
struct TPI {
    virtual void _s0() = 0; virtual void _s1() = 0; virtual void _s2() = 0; virtual void _s3() = 0; virtual void _s4() = 0; virtual void _s5() = 0; virtual void _s6() = 0; virtual void _s7() = 0;
    virtual int Commit() = 0;   // slot 8 (0x20)
};
struct Mod {
    virtual void _s0() = 0; virtual void _s1() = 0; virtual void _s2() = 0;
    virtual int AddSymbols(void* pb, unsigned long cb) = 0;   // slot 3 (0xc)
    virtual void _s4() = 0; virtual void _s5() = 0; virtual void _s6() = 0; virtual void _s7() = 0; virtual void _s8() = 0; virtual void _s9() = 0; virtual void _s10() = 0; virtual void _s11() = 0; virtual void _s12() = 0; virtual void _s13() = 0; virtual void _s14() = 0; virtual void _s15() = 0;
    virtual int Close() = 0;   // slot 16 (0x40)
    virtual void _s17() = 0; virtual void _s18() = 0; virtual void _s19() = 0;
    virtual int AddSecContrib(unsigned short isect, unsigned long off, unsigned long cb, unsigned long dwChars, unsigned long dwDataCrc, unsigned long dwRelocCrc) = 0;   // slot 20 (0x50)
    virtual void _s21() = 0; virtual void _s22() = 0; virtual void _s23() = 0; virtual void _s24() = 0; virtual void _s25() = 0; virtual void _s26() = 0; virtual void _s27() = 0; virtual void _s28() = 0; virtual void _s29() = 0;
    virtual int AddLines(const wchar_t* szSrc, unsigned short isect, unsigned long off, unsigned long cb, unsigned long doff, unsigned long lineStart, void* pbCoff, unsigned long cbCoff) = 0;   // slot 30 (0x78)
    virtual void _s31() = 0; virtual void _s32() = 0; virtual void _s33() = 0; virtual void _s34() = 0;
    virtual int AddPublic2(const char* szPublic, unsigned long isect, unsigned long off, unsigned long cvpsFlags) = 0;   // slot 35 (0x8c)
};
struct DBI {
    virtual void _s0() = 0; virtual void _s1() = 0; virtual void _s2() = 0; virtual void _s3() = 0; virtual void _s4() = 0; virtual void _s5() = 0; virtual void _s6() = 0; virtual void _s7() = 0; virtual void _s8() = 0; virtual void _s9() = 0; virtual void _s10() = 0; virtual void _s11() = 0; virtual void _s12() = 0; virtual void _s13() = 0;
    virtual int Close() = 0;   // slot 14 (0x38)
    virtual int AddThunkMap(unsigned long* poffThunkMap, unsigned long nThunks, unsigned long cbSizeOfThunk, unsigned short isectThunkTable, unsigned long offThunkTable, SO* psoSectMap, unsigned short nSects) = 0;   // slot 15 (0x3c)
    virtual void _s16() = 0; virtual void _s17() = 0; virtual void _s18() = 0; virtual void _s19() = 0; virtual void _s20() = 0; virtual void _s21() = 0;
    virtual int SetLazyTypes(int f) = 0;   // slot 22 (0x58)
    virtual void _s23() = 0; virtual void _s24() = 0;
    virtual int OpenDbg(int dbgtype, DBG** ppdbg) = 0;   // slot 25 (0x64)
    virtual void _s26() = 0; virtual void _s27() = 0; virtual void _s28() = 0; virtual void _s29() = 0; virtual void _s30() = 0; virtual void _s31() = 0; virtual void _s32() = 0; virtual void _s33() = 0; virtual void _s34() = 0; virtual void _s35() = 0;
    virtual int OpenMod(const wchar_t* szModule, const wchar_t* szFile, Mod** ppmod) = 0;   // slot 36 (0x90)
    virtual void _s37() = 0; virtual void _s38() = 0; virtual void _s39() = 0;
    virtual int AddLinkInfo(LINK_INFO* pli) = 0;   // slot 40 (0xa0)
    virtual int AddPublic2(const char* szPublic, unsigned long isect, unsigned long off, unsigned long cvpsFlags) = 0;   // slot 41 (0xa4)
    virtual void _s42() = 0; virtual void _s43() = 0;
    virtual int NoteDiscardedRva(unsigned long rva, unsigned long cb) = 0;   // slot 44 (0xb0)
    virtual void _s45() = 0; virtual void _s46() = 0; virtual void _s47() = 0; virtual void _s48() = 0; virtual void _s49() = 0; virtual void _s50() = 0; virtual void _s51() = 0;
    virtual int AddSourceMap(const wchar_t* szTo, const wchar_t* szFrom, int) = 0;   // slot 52 (0xd0)
    virtual int SetPdbUsedCallback(int, void (__cdecl* pfn)(void*, const wchar_t*, int, int)) = 0;   // slot 53 (0xd4)
};
struct PDB {
    __declspec(dllimport) static int __cdecl Open2W(const wchar_t* szPdb, const char* szMode, long* pec, wchar_t* szError, unsigned int cchErrMax, PDB** pppdb);   // mspdb80 (imported)
    virtual void _s0() = 0; virtual void _s1() = 0; virtual void _s2() = 0; virtual void _s3() = 0; virtual void _s4() = 0; virtual void _s5() = 0;
    virtual int CreateDBI(const char* szTarget, DBI** ppdbi) = 0;   // slot 6 (0x18)
    virtual int OpenDBI(const char* szTarget, const char* szMode, DBI** ppdbi) = 0;   // slot 7 (0x1c)
    virtual int OpenTpi(const char* szMode, TPI** pptpi) = 0;   // slot 8 (0x20)
    virtual int Commit() = 0;   // slot 9 (0x24)
    virtual int Close() = 0;   // slot 10 (0x28)
    virtual void _s11() = 0; virtual void _s12() = 0; virtual void _s13() = 0; virtual void _s14() = 0; virtual void _s15() = 0; virtual void _s16() = 0; virtual void _s17() = 0;
    virtual int QueryLastErrorExW(wchar_t* szErr, size_t cch) = 0;   // slot 18 (0x48)
    virtual int QueryPDBNameExW(wchar_t* szName, size_t cch) = 0;   // slot 19 (0x4c)
    virtual void _s20() = 0;
    virtual int CopyToW(const wchar_t* szDst, unsigned long dwFilter, unsigned long dwReserved) = 0;   // slot 21 (0x54)
};


// ---- link.exe records (fields named from the code here) ---------------------------------------------------------
template<class T, int A, int B> class LHashClass2 { };
template<class K, class V, class H> class Map {         // 0x0c: rgVal; find() is protected in the original
public:
    K* rgKey;                       // 0x00
    char pad04[0x0c - 0x04];
    V* rgVal;                       // 0x0c
protected:
    int find(K key, unsigned int* pidx) const;
    friend void __stdcall DBG_AddSymbolsMod(void*, unsigned long, CON*);
    friend enum ERROR_TYPES __stdcall DBG_AddTypesMod(CON*, const void*, unsigned long, bool);
    LTCG_ROOTS;
};
struct MI {                                             // a cached PDB module of a library (LIB::pmiHead)
    MOD* pmod;                      // 0x00 first member that opened it
    Mod* pmodPdb;                   // 0x04 its PDB module (NULL until opened)
    MI* pmiNext;                    // 0x08
};
struct LIB {
    const wchar_t* szName;          // 0x00
    char pad04[0x30 - 0x04];
    unsigned long flags;            // 0x30 0x04: not listed in the link info, 0x10: pseudo library of object files
    char pad34[0x44 - 0x34];
    LIB* plibNext;                  // 0x44
    char pad48[0x4c - 0x48];
    MI* pmiHead;                    // 0x4c
};
struct MOD {
    const wchar_t* szFile;          // 0x00 object-file pseudo library member: the path
    char pad04[0x08 - 0x04];
    const wchar_t* szName;          // 0x08
    char pad0c[0x98 - 0x0c];
    LIB* plib;                      // 0x98
    char pad9c[0xac - 0x9c];
    unsigned short flags;           // 0xac bit 10: the library's modules share one PDB module (MI list)
    char padae[0xb3 - 0xae];
    bool fSymbolsAdded;             // 0xb3
    bool fTypeSymbols;              // 0xb4 first record was CV_SIGNATURE_C13 (4)
    __declspec(noreturn) void __cdecl Fatal(unsigned int msg, ...) const;   // 0x47f230
    void __cdecl Warning(unsigned int msg, ...) const;                      // 0x47f3d0
};
struct CON {
    char pad00[0x10];
    MOD* pmod;                      // 0x10
    __declspec(noreturn) void __cdecl Fatal(unsigned int msg, ...) const;   // 0x4292b0
    void __cdecl Warning(unsigned int msg, ...) const;                      // 0x429300
    MOD* PmodOrig() const;                                                  // 0x4298f0
};
struct SOURCEMAP {                                      // /SOURCEMAP entries (psmHead)
    SOURCEMAP* psmNext;             // 0x00
    char pad04[4];
    const wchar_t* szTo;            // 0x08
    char pad0c[4];
    const wchar_t* szFrom;          // 0x10
};
struct CVCOMPILE2 {                                     // S_COMPILE2 record, 0x2a bytes (the linker's own)
    unsigned short cb;              // 0x00
    unsigned short rectyp;          // 0x02
    unsigned long flags;            // 0x04
    unsigned short machine;         // 0x08
    unsigned char rest[0x2a - 0x0a];
};
class DiscardRVA {                                      // RVAs of discarded (ICF/REF) contributions
public:
    struct RANGE { unsigned long rva, cb; } *rg;    // 0x00
    unsigned long c;                // 0x04
};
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
class Buffer {                                          // growable byte buffer (cimplib.obj); ctor/dtor inline here
public:
    unsigned char* pbBase;          // 0x00
    unsigned char* pbCur;           // 0x04
    unsigned char* pbEnd;           // 0x08
    long cbGrain;                   // 0x0c
    unsigned char mode;             // 0x10
    unsigned char fGrown;           // 0x11
    void (__stdcall* pfnMoved)(void*, void*, void*);    // 0x14
    void* pvCtx;                    // 0x18
    BufferAllocator* palloc;        // 0x1c
    Buffer() : pbBase(0), pbCur(0), pbEnd(0), cbGrain(0x1000), mode(0), fGrown(0), pfnMoved(0), pvCtx(0),
               palloc(GetDefaultAllocator()) { }
    ~Buffer() { if (pbBase) palloc->DeAlloc(pbBase); }
    int Append(unsigned char* pb, long cb, unsigned char** ppb);    // 0x421770
protected:
    static BufferAllocator* __stdcall GetDefaultAllocator(void);    // 0x421690
};

class IMAGE {
public:
    char pad000[0x40];
    unsigned short Machine;         // 0x40
    char pad042[0x16e - 0x42];
    bool fPdbCompress;              // 0x16e 'C' in the PDB open mode
    bool fPdbTypeServer;            // 0x16f 't'
    bool fPdbMini;                  // 0x170 'm'
    char pad171[0x190 - 0x171];
    int pdbPathMode;                // 0x190 1: /PDBALTPATH, 2: /PDBPATH:SOURCEMAP
    char pad194[0x1a8 - 0x194];
    const wchar_t* szSourceMap;     // 0x1a8 /SOURCEMAP file
    char pad1ac[0x23c - 0x1ac];
    LIB* plibFirst;                 // 0x23c
    char pad240[0x37c - 0x240];
    MOD* pmodLinker;                // 0x37c the "* Linker *" module
    char pad380[0x3c2 - 0x380];
    bool fSourceMapLoaded;          // 0x3c2
};

// ---- mspdb80.dll ------------------------------------------------------------------------------------------------
extern "C" __declspec(dllimport) int __cdecl PDBExportValidateInterface(unsigned long ver);

// ---- other modules' functions this one calls (their definers' signatures) ---------------------------------------
bool __stdcall FCILExternalFile(const wchar_t* sz);                                         // 0x480e10
void __stdcall LoadSourceMapFile(const wchar_t* sz);                                        // 0x4630c0
void __stdcall LoadSourceMap(IMAGE* pimage);                                                // 0x463410
const wchar_t* __stdcall SzMapSourceFilename(const wchar_t* sz, wchar_t* szOut, unsigned int cch);   // 0x463440
void __stdcall CopyFileToReproDir(const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*, bool);  // 0x46b870
void __cdecl NotePdbUsed(void*, const wchar_t*, int, int);                                  // 0x46bc20
bool __stdcall IsMSILSymbol(const char* sz);                                                // 0x49d240

// ---- globals ----------------------------------------------------------------------------------------------------
extern const _IMAGE_SYMBOL NullSymbol;                  // 0x40230c (unused here: the PDB aliases sit next to it)
extern CVCOMPILE2 CvCompile2;                           // 0x4a537c (cimplib.obj)
extern unsigned short* szReproDir;                      // 0x4a5a1c
extern Map<CON*, MOD*, LHashClass2<void*, 7, 3> >* g_pmpCILPconPmod;    // 0x4a5a20
extern LIB* plibCmdLineObjs;                            // 0x4a5a3c
extern SOURCEMAP* psmHead;                              // 0x4a5a4c
extern bool fReproducible;                              // 0x4a5a52
extern MOD* g_pmodCIL;                                  // 0x4a5f00
extern char* szPdbOutputNameUtf8;                       // 0x4a61f4
extern unsigned short* szPdbAltPath;                    // 0x4a61f8
extern unsigned short* szPdbFilename;                   // 0x4a61fc
extern const unsigned short* OutFilename;               // 0x4a6228 (PDB: OutFilename@@3PBGB)
extern DiscardRVA g_discardRva;                         // 0x4b2d5c

// ---- this module's own prototypes (callers before the definition) ----------------------------------------------
void __stdcall DBG_StripPDB(const unsigned short*, const unsigned short*);
void __stdcall DBG_AddSymbolsMod(void*, unsigned long, CON*);
Mod* __stdcall PmodDBIOpenMod(const unsigned short*, const unsigned short*);
void __stdcall DBG_ClearOmap(bool);
void __stdcall DBG_CloseOmap(bool);

// file-local state (statics, no public names)
static PDB* g_ppdb;                                     // 0x4a62b0
static DBI* g_pdbi;                                     // 0x4a62ac
static Mod* g_pmodpdb;                                  // 0x4a62a8 the PDB module of the module being added
static TPI* g_ptpi;                                     // 0x4a62a4
static DBG* g_pdbgFpo;                                  // 0x4a62a0
static DBG* g_pdbgPdata;                                // 0x4a629c
static DBG* g_pdbgXdata;                                // 0x4a6298
static DBG* g_pdbgXFixup;                               // 0x4a6294
static DBG* g_pdbgOmapFromSrc;                          // 0x4a6290
static DBG* g_pdbgOmapToSrc;                            // 0x4a628c
static DBG* g_pdbgSectionHdr;                           // 0x4a6288
static bool fOutOfTiWarned;                             // 0x4a6249

// PDB error codes (EC): the names table at 0x402320
static const wchar_t* const rgszPdbError[0x1c] = {
    L"OK", L"USAGE", L"OUT_OF_MEMORY", L"FILE_SYSTEM", L"NOT_FOUND", L"INVALID_SIG", L"INVALID_AGE",
    L"PRECOMP_REQUIRED", L"OUT_OF_TI", L"NOT_IMPLEMENTED", L"UNKNOWN_FORMAT", L"FORMAT", L"LIMIT", L"CORRUPT",
    L"TI16", L"ACCESS_DENIED", L"ILLEGAL_TYPE_EDIT", L"INVALID_EXECUTABLE", L"DBG_NOT_FOUND", L"NO_DEBUG_INFO",
    L"INVALID_EXE_TIMESTAMP", L"CORRUPT_TYPEPOOL", L"DEBUG_INFO_NOT_IN_PDB", L"RPC", L"UNKNOWN", L"BAD_CACHE_PATH",
    L"CACHE_FULL", L"TOO_MANY_MOD_ADDTYPE" };
enum { LNK_PDB_OOM = 0x44e, LNK_PDB_UNEXPECTED = 0x526 };

static __forceinline const wchar_t* SzEc(long ec) { return ec < 0x1c ? rgszPdbError[ec] : L"Unknown"; }
// the common tail of every "PDB call failed" path: any other code than the ones a function handles
static __declspec(noreturn) __forceinline void FatalEc(long ec, const wchar_t* szErr)
{
    Fatal(NULL, LNK_PDB_UNEXPECTED, SzEc(ec), ec, szErr);
}
// "the call failed: out of memory, else report the PDB's last error"
static __declspec(noreturn) __forceinline void FatalLastErrorOom(void)
{
    wchar_t szErr[0x400];
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec != 2)
        FatalEc(ec, szErr);
    Fatal(NULL, LNK_PDB_OOM);
}

// ===================================================================================================================

// @ 0x00432690 regs: eax=pmod ecx=ec esi=szErr
void __stdcall PDBError(MOD* pmod, long ec, const unsigned short* szErr)
{
    if (pmod == NULL)
        Fatal(NULL, LNK_PDB_UNEXPECTED, SzEc(ec), ec, szErr);
    pmod->Fatal(LNK_PDB_UNEXPECTED, SzEc(ec), ec, szErr);
}

// @ 0x004326c0 regs: edi=pimage (the file name argument is szPdbFilename)
void __stdcall DBG_OpenPDB(IMAGE* pimage, const unsigned short* szPdb)
{
    const wchar_t* szFile = szPdbFilename;
    wchar_t szErr[0x400];
    char szMode[8];
    long ec;

    if (!PDBExportValidateInterface(0x131a5b5))
        Fatal(NULL, 0x44d);
    if (FCILExternalFile(szFile))
        Fatal(szFile, 0x4bc, szFile);

    unsigned int i = 1;
    szMode[0] = 'w';
    if (!fIncrDbFile) {
        szMode[1] = 'f';
        i = 2;
    }
    if (pimage->fPdbCompress && i < 7)
        szMode[i++] = 'C';
    if (pimage->fPdbTypeServer && i < 7)
        szMode[i++] = 't';
    if (pimage->fPdbMini && i < 7)
        szMode[i++] = 'm';
    if (fReproducible)
        szMode[i++] = 'z';
    szMode[i] = 0;

    if (!PDB::Open2W(szFile, szMode, &ec, szErr, 0x400, &g_ppdb)) {
        switch (ec) {
        case 2:
            Fatal(NULL, LNK_PDB_OOM);
        case 3:
            Fatal(NULL, 0x4b1, szFile);
        case 4:
            Fatal(NULL, 0x450, szFile);
        case 10:
        case 11:
            Fatal(NULL, 0x4b7, szFile);
        case 13:
            Fatal(NULL, 0x505, szFile);
        case 15:
            Fatal(szFile, 0x4bc);
        default:
            FatalEc(ec, szErr);
        }
    }
    if (!g_ppdb->OpenTpi("w", &g_ptpi)) {
        ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
        switch (ec) {
        case 2:
            Fatal(NULL, LNK_PDB_OOM);
        case 3:
            Fatal(NULL, 0x4b0, szFile);
        case 11:
            Fatal(NULL, 0x4b7, szFile);
        case 13:
            Fatal(NULL, 0x505, szFile);
        default:
            FatalEc(ec, szErr);
        }
    }
}

// @ 0x00432920 regs: ecx=szStrip
void __stdcall DBG_ClosePDB(const unsigned short* szStrip)
{
    wchar_t szPdb[0x104];
    wchar_t szErr[0x400];

    if (g_ppdb == NULL)
        return;
    if (szStrip)
        g_ppdb->QueryPDBNameExW(szPdb, 0x104);
    if (!g_ppdb->Close()) {
        long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
        if (ec == 3)
            Fatal(NULL, 0x4b1, szErr);
        FatalEc(ec, szErr);
    }
    g_ppdb = NULL;
    if (szStrip)
        DBG_StripPDB(szPdb, szStrip);
}

// @ 0x00432a00 regs: esi=szPdb edi=szDst (strip private symbols into a copy)
void __stdcall DBG_StripPDB(const unsigned short* szPdb, const unsigned short* szDst)
{
    PDB* ppdb;
    long ec;
    wchar_t szErr[0x400];

    if (!PDB::Open2W(szPdb, "rx", &ec, szErr, 0x400, &ppdb)) {
        switch (ec) {
        case 2:
            Fatal(NULL, LNK_PDB_OOM);
        case 3:
            Fatal(NULL, 0x4b1, szPdb);
        case 4:
            Fatal(NULL, 0x450, szPdb);
        case 10:
        case 11:
            Fatal(NULL, 0x4b7, szPdb);
        case 15:
            Fatal(szPdb, 0x4bc);
        default:
            Fatal(NULL, LNK_PDB_UNEXPECTED, SzEc(ec), ec, szErr);
        }
    }
    if (!ppdb->CopyToW(szDst, 1, 0)) {
        ec = ppdb->QueryLastErrorExW(szErr, 0x400);
        if (ec == 3)
            Fatal(NULL, 0x4b1, szErr);
        if (ec == 15)
            Fatal(szPdb, 0x4bc);
        FatalEc(ec, szErr);
    }
    ppdb->Close();
}

// @ 0x00432b70
void __stdcall DBG_CommitPDB(void)
{
    wchar_t szErr[0x400];

    if (g_ptpi->Commit() && g_ppdb->Commit())
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    FatalEc(ec, szErr);
}

// @ 0x00432c10
void __stdcall DBG_SetLazyTypes(void)
{
    wchar_t szName[0x104];

    if (!g_pdbi->SetLazyTypes(0)) {
        long ec = g_ppdb->QueryPDBNameExW(szName, 0x104);
        Fatal(NULL, 0x4b9, ec);
    }
}

// @ 0x00432c70 regs: ecx=pimage
void __stdcall DBG_CreateDBI(IMAGE* pimage)
{
    wchar_t szErr[0x400];
    wchar_t szName[0x104];

    if (g_ppdb->CreateDBI(NULL, &g_pdbi)) {
        if (pimage->szSourceMap && !pimage->fSourceMapLoaded) {
            LoadSourceMapFile(pimage->szSourceMap);
            pimage->fSourceMapLoaded = true;
        }
        for (SOURCEMAP* psm = psmHead; psm != NULL; psm = psm->psmNext)
            g_pdbi->AddSourceMap(psm->szFrom, psm->szTo, 0);
        if (szReproDir != NULL)
            g_pdbi->SetPdbUsedCallback(0, NotePdbUsed);
        return;
    }
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    if (ec == 13) {
        g_ppdb->QueryPDBNameExW(szName, 0x104);
        Fatal(NULL, 0x505, szName);
    }
    FatalEc(ec, szErr);
}

// @ 0x00432dc0 regs: ecx=pimage
void __stdcall DBG_OpenDBI(IMAGE* pimage)
{
    wchar_t szErr[0x400];

    if (g_ppdb->OpenDBI(NULL, "w", &g_pdbi)) {
        if (pimage->szSourceMap && !pimage->fSourceMapLoaded) {
            LoadSourceMapFile(pimage->szSourceMap);
            pimage->fSourceMapLoaded = true;
        }
        for (SOURCEMAP* psm = psmHead; psm != NULL; psm = psm->psmNext)
            g_pdbi->AddSourceMap(psm->szFrom, psm->szTo, 0);
        if (szReproDir != NULL)
            g_pdbi->SetPdbUsedCallback(0, NotePdbUsed);
        return;
    }
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b0, szErr);
    if (ec != 11)
        FatalEc(ec, szErr);
    errInc = (ERRINC)8;
}

// @ 0x00432f10
void __stdcall DBG_CloseDBI(void)
{
    wchar_t szErr[0x400];

    if (g_pdbi->Close()) {
        g_pdbi = NULL;
        return;
    }
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    if (ec != 12)
        FatalEc(ec, szErr);
    Fatal(NULL, 0x474, 0);
}

// @ 0x00432fd0 regs: none, 24 bytes of stack arguments popped
void __stdcall DBG_AddThunkMapDBI(unsigned long* poffThunkMap, unsigned long nThunks, unsigned long cbSizeOfThunk,
                                  unsigned short isectThunkTable, unsigned long offThunkTable, SO* psoSectMap,
                                  unsigned short nSects)
{
    if (poffThunkMap == NULL)
        return;
    if (!g_pdbi->AddThunkMap(poffThunkMap, nThunks, cbSizeOfThunk, isectThunkTable, offThunkTable, psoSectMap, nSects)) {
        FatalLastErrorOom();
    }
    HeapFree(Heap::hheap, 0, poffThunkMap);
}

// @ 0x004330b0 regs: edi=sz
void __stdcall DBG_AddPublicDBI(const char* sz, bool fFunction, unsigned short isect, unsigned long off)
{
    unsigned long cvpsFlags = 0;
    if (fFunction)
        cvpsFlags = 2;
    if (IsMSILSymbol(sz))
        cvpsFlags |= 0xc;
    if (!g_pdbi->AddPublic2(sz, isect, off, cvpsFlags))
        FatalLastErrorOom();
}

// @ 0x00433170 regs: edi=pimage (4 bytes of stack argument popped)
void __stdcall DBG_AddLinkInfo(IMAGE* pimage)
{
    wchar_t szCwd[0x104];
    wchar_t szOut[0x104];
    wchar_t szLib[0x104];
    wchar_t szArgs[12] = L" -re -out:";
    wchar_t szErr[0x400];

    if (_wgetcwd(szCwd, 0x104) == NULL)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    unsigned int cbCwd = (wcslen(szCwd) + 1) * sizeof(wchar_t);
    if (_wfullpath(szOut, OutFilename, 0x104) == NULL)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());

    // "<exe>" -re -out:"<output>"
    unsigned int cbCmd = (wcslen(*__p__wpgmptr()) + wcslen(szOut)) * sizeof(wchar_t) + 0x1e;

    Buffer bufLibs;                                     // the ';' separated list of the libraries
    LIB* plib = NULL;
    for (;;) {
        plib = (plib == NULL) ? pimage->plibFirst : plib->plibNext;
        if (plib == NULL)
            break;
        if ((plib->flags & 4) || plib == plibCmdLineObjs)
            continue;
        _wfullpath(szLib, plib->szName, 0x104);
        unsigned char* pbOut;
        bufLibs.Append((unsigned char*)szLib, wcslen(szLib) * sizeof(wchar_t), &pbOut);
        bufLibs.Append((unsigned char*)L";", sizeof(wchar_t), &pbOut);
    }
    unsigned char* pbOut;
    bufLibs.Append((unsigned char*)L"", sizeof(wchar_t), &pbOut);
    unsigned int cbLibs = bufLibs.pbCur - bufLibs.pbBase;

    unsigned int cbTotal = cbLibs + cbCmd + 0x18 + cbCwd;
    LINK_INFO* pli = (LINK_INFO*)HeapAlloc(Heap::hheap, 0, cbTotal);
    if (pli == NULL)
        Fatal(NULL, LNK_PDB_OOM);
    pli->cb = cbTotal;
    pli->offszCwd = 0xc;
    pli->ver = 2;
    pli->offszCommand = (cbCwd + 0x18) >> 1;
    pli->offszLibs = (cbCmd + 0x18 + cbCwd) >> 1;
    wchar_t* pwsz = (wchar_t*)(pli + 1);
    wcscpy_s(pwsz, cbCwd >> 1, szCwd);
    unsigned int ccCmd = cbCmd >> 1;
    wchar_t* szCmd = (wchar_t*)pli + pli->offszCommand;
    wcscpy_s(szCmd, ccCmd, L"\"");
    wcscat_s((wchar_t*)pli + pli->offszCommand, ccCmd, *__p__wpgmptr());
    wcscat_s((wchar_t*)pli + pli->offszCommand, ccCmd, L"\"");
    wcscat_s((wchar_t*)pli + pli->offszCommand, ccCmd, szArgs);
    szCmd = (wchar_t*)pli + pli->offszCommand;
    pli->cchCommand = wcslen(szCmd);
    wcscat_s(szCmd, ccCmd, L"\"");
    wcscat_s((wchar_t*)pli + pli->offszCommand, ccCmd, szOut);
    wcscat_s((wchar_t*)pli + pli->offszCommand, ccCmd, L"\"");
    wcscpy_s((wchar_t*)pli + pli->offszLibs, cbLibs >> 1, (wchar_t*)bufLibs.pbBase);

    if (!g_pdbi->AddLinkInfo(pli)) {
        long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
        if (ec == 2)
            Fatal(NULL, LNK_PDB_OOM);
        FatalEc(ec, szErr);
    }
    HeapFree(Heap::hheap, 0, pli);
}

// @ 0x00433590
MI* __stdcall PmiLookupCachedMods(MOD* pmod)
{
    LIB* plib = pmod->plib;
    const wchar_t* szName = pmod->szName;
    for (MI* pmi = plib->pmiHead; pmi != NULL; pmi = pmi->pmiNext) {
        if (lstrcmpiW(pmi->pmod->szName, szName) == 0)
            return pmi;
    }
    MI* pmi = (MI*)HeapAlloc(Heap::hheap, 0, sizeof(MI));
    if (pmi == NULL)
        Fatal(NULL, LNK_PDB_OOM);
    pmi->pmod = pmod;
    pmi->pmodPdb = NULL;
    pmi->pmiNext = plib->pmiHead;
    plib->pmiHead = pmi;
    return pmi;
}

// @ 0x00433610 regs: eax=machine (IMAGE_FILE_MACHINE_* to CV_CFL_*)
unsigned short __stdcall CvMachine(unsigned short machine)
{
    switch (machine) {
    case IMAGE_FILE_MACHINE_I386:       return 3;
    case IMAGE_FILE_MACHINE_R4000:      return 0x10;
    case IMAGE_FILE_MACHINE_SH4:        return 0x53;
    case IMAGE_FILE_MACHINE_ARM:        return 0x61;
    case IMAGE_FILE_MACHINE_THUMB:      return 0xf0;
    case IMAGE_FILE_MACHINE_IA64:       return 0x80;
    case 0x266:                         return 0x10;    // MIPS16
    case 0x366:                         return 0x10;    // MIPSFPU
    case 0x466:                         return 0x10;    // MIPSFPU16
    case IMAGE_FILE_MACHINE_AMD64:      return 0xd0;
    }
    Fatal(NULL, 0x45b);
}

// @ 0x00433720 (the S_OBJNAME + S_COMPILE2 pair of a module made up by the linker)
void __stdcall DBG_AddObjAndCompileRecord(unsigned short machine, const char* szObj)
{
    unsigned int cch = strlen(szObj);
    unsigned long* prec = (unsigned long*)HeapAlloc(Heap::hheap, 0, cch + 0x3f);
    if (prec == NULL)
        Fatal(NULL, LNK_PDB_OOM);
    prec[0] = 4;                                        // CV_SIGNATURE_C13
    prec[1] = 0xf1;                                     // DEBUG_S_SYMBOLS
    prec[2] = cch + 0x33;
    *(unsigned short*)(prec + 3) = (unsigned short)cch + 7;     // S_OBJNAME: reclen
    *(unsigned short*)((char*)prec + 0xe) = 0x1101;             //            rectyp
    prec[4] = 0;                                                //            signature
    memcpy(prec + 5, szObj, cch + 1);
    CvCompile2.machine = machine;
    memcpy((char*)prec + cch + 0x15, &CvCompile2, 0x2a);
    DBG_AddSymbolsMod(prec, cch + 0x3f, NULL);
    HeapFree(Heap::hheap, 0, prec);
}

// @ 0x004337e0 regs: ebx=pmod (pimage on the stack)
void __stdcall DBG_OpenMod(MOD* pmod, IMAGE* pimage)
{
    wchar_t szFull[0x106];
    const wchar_t* szModule;
    const wchar_t* szFile;
    Mod* pmodpdb;

    if (pmod == pimage->pmodLinker) {
        szFile = L"";
        szModule = L"* Linker *";
    } else if (pmod == g_pmodCIL) {
        szFile = L"";
        szModule = L"* CIL *";
    } else {
        szModule = pmod->szName;
        if (pmod->plib->flags & 0x10) {
            if (_wfullpath(szFull, szModule, 0x104) != NULL)
                szModule = szFull;
            szFile = szModule;
        } else {
            szFile = pmod->plib->szName;
            if (_wfullpath(szFull, szFile, 0x104) != NULL)
                szFile = szFull;
        }
    }
    if (!(pmod->flags & 0x400)) {
        pmodpdb = NULL;
        if (!g_pdbi->OpenMod(szModule, szFile, &pmodpdb))
            pmodpdb = PmodDBIOpenMod(szModule, szFile);
    } else {
        MI* pmi = PmiLookupCachedMods(pmod);
        pmodpdb = pmi->pmodPdb;
        if (pmodpdb == NULL) {
            if (!g_pdbi->OpenMod(szModule, szFile, &pmodpdb))
                pmodpdb = PmodDBIOpenMod(szModule, szFile);
            pmi->pmodPdb = pmodpdb;
        }
    }
    g_pmodpdb = pmodpdb;

    const char* szObj;
    if (pmod == pimage->pmodLinker)
        szObj = "* Linker *";
    else if (pmod == g_pmodCIL)
        szObj = "* CIL *";
    else
        return;
    DBG_AddObjAndCompileRecord(CvMachine(pimage->Machine), szObj);
}

// @ 0x00433950 regs: edi=pmod
void __stdcall DBG_CloseModError(MOD* pmod)
{
    wchar_t szErr[0x400];

    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    switch (ec) {
    case 2:
        Fatal(NULL, LNK_PDB_OOM);
    case 3:
        Fatal(NULL, 0x4b1, szErr);
    case 8:                                             // OUT_OF_TI: warn once
        if (!fOutOfTiWarned) {
            g_ppdb->QueryPDBNameExW(szErr, 0x400);
            Warning(NULL, 0xfb2, szErr);
            fOutOfTiWarned = true;
        }
        return;
    case 12:
        Fatal(NULL, 0x474, 0);
    case 13:
        pmod->Fatal(0x44f);
    case 21:
        pmod->Warning(0xfb4, szErr);
        return;
    default:
        PDBError(pmod, ec, szErr);
    }
}

// @ 0x00433a90
void __stdcall DBG_CloseCachedMod(LIB* plib)
{
    MI* pmi = plib->pmiHead;
    while (pmi != NULL) {
        if (!pmi->pmodPdb->Close())
            DBG_CloseModError(pmi->pmod);
        MI* pmiNext = pmi->pmiNext;
        HeapFree(Heap::hheap, 0, pmi);
        pmi = pmiNext;
    }
    plib->pmiHead = NULL;
}

// @ 0x00433ae0 regs: eax=pmod (pimage unused)
void __stdcall DBG_CloseMod(MOD* pmod, IMAGE* pimage)
{
    if (!(pmod->flags & 0x400) && !g_pmodpdb->Close())
        DBG_CloseModError(pmod);
    g_pmodpdb = NULL;
}

// @ 0x00433b30 (the failure path of a Mod::AddTypes call: pvTypes and cb are not used here)
ERROR_TYPES __stdcall DBG_AddTypesMod(CON* pcon, const void* pvTypes, unsigned long cb, bool fPrecompOk)
{
    wchar_t szErr[0x400];
    wchar_t szFname[0x100];
    wchar_t szExt[0x100];
    wchar_t szBase[0x200];
    ERROR_TYPES result = (ERROR_TYPES)2;

    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    switch (ec) {
    case 2:
        Fatal(NULL, LNK_PDB_OOM);
    case 3:
        pcon->Warning(0x106b, szErr);
        break;
    case 4:
    case 15: {
        _wsplitpath_s(szErr, NULL, 0, NULL, 0, szFname, 0x100, szExt, 0x100);
        wcscpy(szBase, szFname);
        wcscat(szBase, szExt);
        MOD* pmodOrig = pcon->PmodOrig();
        const wchar_t* szOwner = (pmodOrig->plib->flags & 0x10) ? pmodOrig->szFile : pmodOrig->plib->szName;
        pcon->Warning(0x1003, szBase, szOwner, szErr);
        break;
    }
    case 5:
        pcon->Warning(0x106c, szErr);
        break;
    case 6:
        pcon->Warning(0x106d, szErr);
        break;
    case 7:
        if (fPrecompOk)
            pcon->Warning(0x106e, szErr);
        else
            result = (ERROR_TYPES)1;
        break;
    case 9:
        pcon->Warning(0x106f, szErr);
        break;
    case 11:
        pcon->Warning(0x1070, szErr);
        break;
    case 13:
        pcon->Warning(0x1071);
        break;
    case 27:
        pcon->Warning(0x109f);
        break;
    default: {
        MOD* pmod = pcon->pmod;
        if (pmod == g_pmodCIL && g_pmpCILPconPmod != NULL) {
            unsigned int idx;
            if (g_pmpCILPconPmod->find(pcon, &idx))
                pmod = g_pmpCILPconPmod->rgVal[idx];
        }
        if (pmod->flags & 0x400)
            pcon->Fatal(0x494);
        PDBError(pcon->PmodOrig(), ec, szErr);
    }
    }
    return result;
}

// @ 0x00433de0 regs: ebx=pcon edi=? (pcon may be NULL: the linker's own records)
void __stdcall DBG_AddSymbolsMod(void* pvSyms, unsigned long cb, CON* pcon)
{
    wchar_t szErr[0x400];

    if (pcon != NULL) {
        MOD* pmod = pcon->pmod;
        if (pmod == g_pmodCIL && g_pmpCILPconPmod != NULL) {
            unsigned int idx;
            if (g_pmpCILPconPmod->find(pcon, &idx))
                pmod = g_pmpCILPconPmod->rgVal[idx];
        }
        if (!pmod->fSymbolsAdded) {
            pmod->fSymbolsAdded = true;
            pmod->fTypeSymbols = *(unsigned long*)pvSyms == 4;
        }
    }
    if (g_pmodpdb->AddSymbols(pvSyms, cb))
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    switch (ec) {
    case 1:
    case 13:
        if (pcon == NULL)
            Warning(NULL, 0x1071);
        else
            pcon->Warning(0x1071);
        return;
    case 2:
        Fatal(NULL, LNK_PDB_OOM);
    case 4:
        Fatal(NULL, 0x7e7, szErr);
    default:
        FatalEc(ec, szErr);
    }
}

// @ 0x00433f40 regs: edi=sz (pimage unused)
void __stdcall DBG_AddPublicMod(IMAGE* pimage, const char* sz, bool fFunction, unsigned short isect, unsigned long off)
{
    unsigned long cvpsFlags = 0;
    if (fFunction)
        cvpsFlags = 2;
    if (IsMSILSymbol(sz))
        cvpsFlags |= 0xc;
    if (!g_pmodpdb->AddPublic2(sz, isect, off, cvpsFlags))
        FatalLastErrorOom();
}

// @ 0x00434000 regs: ecx, edx
void __stdcall DBG_AddLinesMod(const unsigned short* szSrc, unsigned short isect, unsigned long off, unsigned long cb,
                               unsigned long doff, unsigned long lineStart, void* pbCoff, unsigned long cbCoff)
{
    if (!g_pmodpdb->AddLines(szSrc, isect, off, cb, doff, lineStart, pbCoff, cbCoff))
        FatalLastErrorOom();
}

// @ 0x004340d0 regs: edx
void __stdcall DBG_AddSecContribMod(unsigned short isect, unsigned long off, unsigned long cb, unsigned long dwChars,
                                    unsigned long dwDataCrc, unsigned long dwRelocCrc)
{
    if (!g_pmodpdb->AddSecContrib(isect, off, cb, dwChars, dwDataCrc, dwRelocCrc))
        FatalLastErrorOom();
}

// @ 0x00434190 regs: ebx=pimage (the two file name arguments are unused)
unsigned short* __stdcall DeterminePDBFilename(IMAGE* pimage, const unsigned short* szA, const unsigned short* szB)
{
    wchar_t szDrive[4];
    wchar_t szDir[0x100];
    wchar_t szOutName[0x100];
    wchar_t szOutExt[0x100];
    wchar_t szPdbDrive[4];
    wchar_t szPdbDir[0x100];
    wchar_t szPdbName[0x100];
    wchar_t szPdbExt[0x100];
    wchar_t szPath[0x104];
    wchar_t szFull[0x104];

    _wsplitpath_s(OutFilename, szDrive, 3, szDir, 0x100, szOutName, 0x100, szOutExt, 0x100);
    if (szPdbFilename == NULL) {
        szPdbName[0] = 0;
        szPdbExt[0] = 0;
    } else {
        _wsplitpath_s(szPdbFilename, szDrive, 3, szDir, 0x100, szPdbName, 0x100, szPdbExt, 0x100);
    }
    if (szPdbName[0] == 0 && szPdbExt[0] == 0) {        // no /PDB: name.pdb next to the output
        wcscpy(szPdbName, szOutName);
        wcscpy(szPdbExt, L".pdb");
    }
    _wmakepath_s(szPath, 0x104, szDrive, szDir, szPdbName, szPdbExt);
    if (_wfullpath(szFull, szPath, 0x104) == NULL)
        Fatal(NULL, 0x450, szPath);

    unsigned int cb = (wcslen(szFull) + 1) * sizeof(wchar_t);
    wchar_t* szResult = (wchar_t*)HeapAlloc(Heap::hheap, 0, cb);
    if (szResult == NULL)
        Fatal(NULL, LNK_PDB_OOM);
    memcpy(szResult, szFull, cb);
    if (szReproDir != NULL)
        CopyFileToReproDir(szResult, NULL, NULL, NULL, false);

    wchar_t* szFinal = szResult;
    if (pimage->pdbPathMode == 1) {                     // /PDBALTPATH: expand %_PDB% and %_EXT%
        SetEnvironmentVariableW(L"_EXT", szOutExt[0] == L'.' ? szOutExt + 1 : szOutExt);
        _wmakepath_s(szPath, 0x104, NULL, NULL, szPdbName, szPdbExt);
        SetEnvironmentVariableW(L"_PDB", szPath);
        DWORD cch = ExpandEnvironmentStringsW(szPdbAltPath, NULL, 0);
        if (cch != 0) {
            szFinal = (wchar_t*)HeapAlloc(Heap::hheap, 0, cch * sizeof(wchar_t));
            if (szFinal == NULL)
                Fatal(NULL, LNK_PDB_OOM);
            if (ExpandEnvironmentStringsW(szPdbAltPath, szFinal, cch) == 0) {
                HeapFree(Heap::hheap, 0, szFinal);
                szFinal = szResult;
            }
        }
    } else if (pimage->pdbPathMode == 2) {              // /PDBPATH:SOURCEMAP
        if (pimage->szSourceMap == NULL)
            Fatal(NULL, 0x4c4, L"/PDBPATH:SOURCEMAP", L"/SOURCEMAP");
        LoadSourceMap(pimage);
        const wchar_t* szMapped = SzMapSourceFilename(szPath, szFull, 0x104);
        szFinal = SzDup(szMapped);
    }
    szPdbOutputNameUtf8 = SzUtf8Dup(szFinal);
    return (unsigned short*)szResult;
}

// ---- the DBG streams (FPO, PDATA, XDATA, XFIXUP, OMAP, section headers) -----------------------------------------
// @ 0x004344b0
void __stdcall DBG_OpenFpo(void)
{
    if (g_pdbi->OpenDbg(0, &g_pdbgFpo))
        return;
    FatalLastErrorOom();
}

// @ 0x00434540
void __stdcall DBG_CloseFpo(void)
{
    wchar_t szErr[0x400];

    if (g_pdbgFpo->Close())
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    FatalEc(ec, szErr);
}

// @ 0x004345e0
void __stdcall DBG_ClearFpo(void)
{
    if (g_pdbgFpo->Clear())
        return;
    FatalLastErrorOom();
}

// @ 0x00434670 regs: none. Six functions share this one body (ICF): the failure path of a DBG/DBI call whose
// arguments the linker no longer passes on; each only reports the PDB's last error.
// @ 0x00434670
void __stdcall DBG_AppendFpo(unsigned long cb, const _FPO_DATA* pfpo)
{
    FatalLastErrorOom();
}

// @ 0x00434670
void __stdcall DBG_AppendPdata(unsigned long cb, const unsigned char* pb)
{
    FatalLastErrorOom();
}

// @ 0x00434670
void __stdcall DBG_AppendSectionHdr(unsigned long cb, const _IMAGE_SECTION_HEADER* psh)
{
    FatalLastErrorOom();
}

// @ 0x00434670
void __stdcall DBG_AppendXdata(unsigned long cb, const unsigned char* pb)
{
    FatalLastErrorOom();
}

// @ 0x00434670
void __stdcall DBG_QueryNextFpo(unsigned long ifpo, _FPO_DATA* pfpo)
{
    FatalLastErrorOom();
}

// @ 0x00434670
Mod* __stdcall PmodDBIOpenMod(const unsigned short* szModule, const unsigned short* szFile)
{
    FatalLastErrorOom();
}

// @ 0x004346e0
void __stdcall DBG_OpenPdata(void)
{
    if (g_pdbi->OpenDbg(8, &g_pdbgPdata))
        return;
    FatalLastErrorOom();
}

// @ 0x00434770
void __stdcall DBG_ClosePdata(void)
{
    wchar_t szErr[0x400];

    if (g_pdbgPdata->Close())
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    FatalEc(ec, szErr);
}

// @ 0x00434810
void __stdcall DBG_ClearPdata(void)
{
    if (g_pdbgPdata->Clear())
        return;
    FatalLastErrorOom();
}

// @ 0x004348a0
void __stdcall DBG_OpenXdata(void)
{
    if (g_pdbi->OpenDbg(7, &g_pdbgXdata))
        return;
    FatalLastErrorOom();
}

// @ 0x00434930
void __stdcall DBG_CloseXdata(void)
{
    wchar_t szErr[0x400];

    if (g_pdbgXdata->Close())
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    FatalEc(ec, szErr);
}

// @ 0x004349d0
void __stdcall DBG_ClearXdata(void)
{
    if (g_pdbgXdata->Clear())
        return;
    FatalLastErrorOom();
}

// @ 0x00434a60
void __stdcall DBG_OpenXFixup(void)
{
    if (g_pdbi->OpenDbg(2, &g_pdbgXFixup))
        return;
    FatalLastErrorOom();
}

// @ 0x00434af0
void __stdcall DBG_CloseXFixup(void)
{
    wchar_t szErr[0x400];

    if (g_pdbgXFixup->Close())
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    FatalEc(ec, szErr);
}

// @ 0x00434b90
void __stdcall DBG_ClearXFixup(void)
{
    if (g_pdbgXFixup->Clear())
        return;
    FatalLastErrorOom();
}

// @ 0x00434c20
void __stdcall DBG_AppendXFixup(unsigned long cb, const XFIXUP* pxfixup)
{
    if (g_pdbgXFixup->Append(cb, pxfixup))
        return;
    FatalLastErrorOom();
}

// @ 0x00434cc0
void __stdcall DBG_DeleteOmap(void)
{
    if (!g_pdbi->OpenDbg(3, &g_pdbgOmapToSrc))
        FatalLastErrorOom();
    DBG_ClearOmap(false);
    DBG_CloseOmap(false);
    if (!g_pdbi->OpenDbg(4, &g_pdbgOmapFromSrc))
        FatalLastErrorOom();
    DBG_ClearOmap(true);
    DBG_CloseOmap(true);
}

// @ 0x00434dd0
void __stdcall DBG_CloseOmap(bool fFromSrc)
{
    wchar_t szErr[0x400];
    DBG* pdbg = fFromSrc ? g_pdbgOmapFromSrc : g_pdbgOmapToSrc;

    if (pdbg->Close())
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec != 3)
        FatalEc(ec, szErr);
    Fatal(NULL, 0x4b1, szErr);
}

// @ 0x00434e80
void __stdcall DBG_ClearOmap(bool fFromSrc)
{
    DBG* pdbg = fFromSrc ? g_pdbgOmapFromSrc : g_pdbgOmapToSrc;

    if (pdbg->Clear())
        return;
    FatalLastErrorOom();
}

// @ 0x00434f20
void __stdcall DBG_OpenSectionHdr(void)
{
    if (g_pdbi->OpenDbg(5, &g_pdbgSectionHdr))
        return;
    FatalLastErrorOom();
}

// @ 0x00434fb0
void __stdcall DBG_CloseSectionHdr(void)
{
    wchar_t szErr[0x400];

    if (g_pdbgSectionHdr->Close())
        return;
    long ec = g_ppdb->QueryLastErrorExW(szErr, 0x400);
    if (ec == 2)
        Fatal(NULL, LNK_PDB_OOM);
    if (ec == 3)
        Fatal(NULL, 0x4b1, szErr);
    FatalEc(ec, szErr);
}

// @ 0x00435050
void __stdcall DBG_ClearSectionHdr(void)
{
    if (g_pdbgSectionHdr->Clear())
        return;
    FatalLastErrorOom();
}

// @ 0x004350e0
void __stdcall DBG_NoteDiscardedRVAs(void)
{
    for (unsigned long i = 0; i < g_discardRva.c; i++)
        g_pdbi->NoteDiscardedRva(g_discardRva.rg[i].rva, g_discardRva.rg[i].cb);
}
