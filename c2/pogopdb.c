// c2.dll pogopdb.obj (F:\SP\vctools\compiler\utc\src\P2\pogopdb.c [I path]): the PGO database (.pgd) glue in the
// back end: open/close, the PGU (profile-guided update) report, and lookups of data sets by id.
// Functions in original address order; status in pogopdb.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly. PogoDumpPGUReport is a structured rewrite.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4306 4702 4189 4101 4018 4996)

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

__declspec(dllimport) int __cdecl _wunlink(wchar_t*);
__declspec(dllimport) errno_t __cdecl wcscat_s(wchar_t*, size_t, const wchar_t*);
__declspec(dllimport) errno_t __cdecl _wsplitpath_s(const wchar_t*, wchar_t*, size_t, wchar_t*, size_t, wchar_t*, size_t, wchar_t*, size_t);
__declspec(dllimport) errno_t __cdecl _wmakepath_s(wchar_t*, size_t, const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*);
__declspec(dllimport) errno_t __cdecl _wfopen_s(FILE**, const wchar_t*, const wchar_t*);
__declspec(dllimport) int __cdecl fwprintf(FILE*, const wchar_t*, ...);
__declspec(dllimport) int __cdecl fclose(FILE*);
__declspec(dllimport) void __cdecl qsort(void*, size_t, size_t, int (__cdecl *)(const void*, const void*));
__declspec(dllimport) void __stdcall Sleep(unsigned long);

// 10caf7b0
void __fastcall PogoDbFatal(void)
{
    int (__stdcall *lastError)(void) = PogoDbGetLastError;

    if (lastError() == 0xf)
        fatal(0x12d, PogoPGDName);
    fatal(300, PogoPGDName, PogoDbGetErrorText(lastError()));
}

// 10caf7f0
void __fastcall PogoOpenDatabase(unsigned short* a, unsigned short* b)
{
    wchar_t* name = PogoFilename;
    int openMode;
    void* hdr;
    unsigned flags;

    if (PogoDbGetDllVersion() != 0x2b)
        fatal(0x135);
    if (PogoDbOpened != 0) {
        if (PogoDisableCompletely != 0)
            PogoMasterFlag = 0;
        return;
    }
    PogoPGDName = name;
    if (Ltcg != 0 && PogoMasterFlag == 1)
        _wunlink(name);                     // an instrumented link starts a fresh database
    openMode = (PogoMasterFlag == 1) ? 3 : ((Ltcg != 0) ? 1 : 2);
    if (!PogoDbOpen(PogoPGDName, openMode, Ltcg))
        PogoDbFatal();
    PogoDbOpened = 1;
    hdr = PogoDbReadHeader();
    PogoDbHdr = hdr;
    if (hdr == 0) {
        // no header yet: only a fresh instrumented build may create one
        if (PogoDbGetLastError() != 0xf || PogoMasterFlag == 2)
            PogoDbFatal();
        hdr = PogoDbCreateGlobalStreams();
        PogoDbHdr = hdr;
        if (hdr == 0)
            PogoDbFatal();
        AT(hdr, 0xc, int) = 0x14c;
    } else {
        if (FPogoOverride == 0 && AT(hdr, 0xc, int) != 0x14c)
            fatal(0x131, PogoPGDName);
    }
    PogoUsingSweepData = AT(PogoDbHdr, 0x10, unsigned) & 0x20000000;
    if (!PogoDbReadGlobalStreams())
        PogoDbFatal();
    flags = AT(PogoDbHdr, 0x10, unsigned);
    if (flags & 0x40000000) {
        if (FPogoOverride != 0)
            return;
        PogoDbFatal();
    }
    if (PogoMasterFlag == 2 && (flags & 0x10000000)) {
        PogoMasterFlag = 0;
        PogoDisableCompletely = 1;
        return;
    }
    if (Ltcg == 0)
        PogoDbGenerateModuleName(PogoPGDName, b, PogoModuleName, 0x104);
    if (PogoDbSetModule(PogoModuleName) == 0)
        fatal(0x12e, AT(Module, 4, void*), PogoPGDName);
    if (PogoMasterFlag == 2) {
        int kind = 5;
        void* h2;
        void* (__stdcall *readHistory)(void*) = PogoDbReadHistory;

        for (h2 = readHistory(0); h2 != 0; h2 = readHistory(h2))
            kind = AT(h2, 0x20, int);       // the kind of the last history entry
        if (Ltcg != 0) {
            if (kind == 4 && PogoIncrementalAllowed == 0)
                FPogoSkipPGOPT = 1;
        } else if (kind != 4) {
            Module = ModListHead;
            fatal(0x132, PogoPGDName);
        }
        PogoDbReadVCallTargets(&PogoVCallSyms, &PogoVCallCount);
    }
}

// 10cafa30
#pragma strict_gs_check(push, on)
void __fastcall PogoCloseDatabase(void)
{
    unsigned rec[10];

    if (PogoDbOpened != 0) {
        PogoDbOpened = 0;
        if (PogoMasterFlag == 1) {
            memset(rec, 0, sizeof(rec));
            rec[9 - 1] = 0;
            rec[8] = 3;
            PogoDbUpdateHistory(rec, PogoModuleName);
        }
        if (PogoMasterFlag == 2 && PogoIncrementalAllowed != 0)
            PogoDumpPGUReport();
        PogoDbCloseModule();
        PogoDbClose();
    }
}
#pragma strict_gs_check(pop)

IL_CHK(PGUENT, sizeof(PGUENT) == 0x10);

#define PGU_MSG(n) GetMsgW()

// 10cafae0
void __fastcall PogoDumpPGUReport(void)
{
    unsigned hist[10];
    char     timebuf[0x1f];
    wchar_t  summary[0x104];
    wchar_t  logpath[0x104];
    wchar_t  drive[3];
    wchar_t  dir[0x100], dir2[0x100], file[0x100], ext[0x100], dirTmp[0x100];
    wchar_t  env[0x2000];
    wchar_t* path;
    void*    log;
    void*    mod;
    unsigned long long totalInstr = 0;      // all instructions
    unsigned long long coldInstr = 0;       // instructions of functions not optimized with profile data
    unsigned nCold = 0;                     // functions not optimized with profile data
    PGUENT*  ents = 0;
    double   pctFuncs = 0, pctInstr = 0;
    unsigned nFuncs;
    unsigned long n;
    int      err;

    memset(hist, 0, sizeof(hist));
    mod = PogoDbReadModule(0);
    nFuncs = AT(mod, 4, unsigned);
    if (nFuncs != 0) {
        unsigned long long* counts;
        void* fn;

        counts = (unsigned long long*)PogoDbReadStream(0x18, &fn);     // per-function instruction counts
        if (counts != 0 && fn != 0) {
            ents = (PGUENT*)getmem(7, nFuncs << 4);
            for (fn = PogoDbReadFunction(0); fn != 0; fn = PogoDbReadFunction(fn)) {
                unsigned long long c = *counts++;
                SYMBOL* sym;
                int key = AT(fn, 0x34, int);

                totalInstr += c;
                sym = (SYMBOL*)PogoSymHash[(key - PogoDbGetSymbolHashPrime()) >> 2];
                // a function was optimized with profile data if its call-graph node says so (flag 0x4000)
                if (sym == 0 || (AT(AT(sym, 0x88, void*), 0xb3, unsigned) & 0x4000) == 0) {
                    ents[nCold].func = fn;
                    ents[nCold].count = c;
                    nCold++;
                    coldInstr += c;
                }
            }
            pctFuncs = (double)(nFuncs - nCold) * 100.0 / (double)nFuncs;
            pctInstr = (double)(totalInstr - coldInstr) * 100.0 / (double)totalInstr;
            swprintf(summary, L"%d of %d functions (%4.1f%%) and %I64d of %I64d instructions (%4.1f%%) were optimized using profile data",
                     nFuncs - nCold, nFuncs, pctFuncs, totalInstr - coldInstr, totalInstr, pctInstr);
            hist[9 - 1 + 0] = 0;
            hist[8] = 4;
            PogoDbUpdateHistory(hist, summary);
            dbprint("%d of %d functions (%4.1f%%) were optimized using profile data\n", nFuncs - nCold, nFuncs, pctFuncs);
            dbprint("%I64d of %I64d instructions (%4.1f%%) were optimized using profile data\n",
                    totalInstr - coldInstr, totalInstr, pctInstr);
        }
    }

    // PGU_LOG selects the log file: unset or "0" means no log
    n = GetEnvironmentVariableW(L"PGU_LOG", env, 0x2000);
    if (n == 0 || n > 0x2000 || env[0] == L'0')
        return;
    n = GetEnvironmentVariableW(L"PGU_LOGNAME", env, 0x2000);
    if (n - 1 < 0x2000) {
        if (_wsplitpath_s(env, drive, 3, dir, 0x100, dir2, 0x100, file, 0x100) != 0)
            return;
        if (drive[0] == L'\0') {
            // no drive: put the log next to the .pgd
            if (_wsplitpath_s(PogoPGDName, drive, 3, dirTmp, 0x100, 0, 0, 0, 0) != 0)
                return;
            if (wcscat_s(dirTmp, 0x100, dir) != 0)
                return;
            if (_wmakepath_s(logpath, 0x104, drive, dirTmp, dir2, file) != 0)
                return;
            path = logpath;
        } else
            path = env;
    } else {
        if (_wsplitpath_s(PogoPGDName, drive, 3, dir, 0x100, dir2, 0x100, 0, 0) != 0)
            return;
        if (_wmakepath_s(logpath, 0x104, drive, dir, dir2, L".pgu.log") != 0)
            return;
        path = logpath;
    }
    {
        unsigned waited = 0;

        // the log may be shared with parallel links: retry a locked file (EACCES) for up to 5 minutes
        while ((err = _wfopen_s(&log, path, L"a")) != 0) {
            if (err != 0xd || waited > 299999) {
                dbprint("Unable to open PGU log file %S\n", path);
                return;
            }
            Sleep(500);
            waited += 500;
        }
    }
    if (nFuncs != 0) {
        fwprintf(log, L"\n");
        fwprintf(log, GetMsgW(0xfa));
        fwprintf(log, L"\n\n");
        fwprintf(log, GetMsgW(0xfb), PogoPGDName);
        fwprintf(log, L"\n");
        if (PogoDbFormatTime_s((char*)PogoDbHdr + 0x40, timebuf, 0x1f) != 0)
            fwprintf(log, L"  %S\n", timebuf);
        fwprintf(log, GetMsgW(0xfc), 0x3e, nFuncs - nCold, nFuncs, pctFuncs);
        fwprintf(log, L"\n");
        fwprintf(log, GetMsgW(0xfd), 0x3e, totalInstr - coldInstr, totalInstr, pctInstr);
        fwprintf(log, L"\n\n");
        if (nCold != 0) {
            unsigned i;

            qsort(ents, nCold, sizeof(PGUENT), PGUSortSelector);
            fwprintf(log, GetMsgW(0xfe));
            fwprintf(log, L"\n\n");
            fwprintf(log, GetMsgW(0xff), L"");
            fwprintf(log, L"\n");
            fwprintf(log, GetMsgW(0x100), GetMsgW(0x101));
            fwprintf(log, L"\n");
            for (i = 0; i < nCold; i++) {
                int key = AT(ents[i].func, 0x34, int);
                void* rec = PogoDbGetSymtabRecord(key);
                wchar_t* name = PogoDbGetSymbolW(key);
                const wchar_t* tag;

                if (wcslen(name) < 0x1f)
                    fwprintf(log, L"%-30.30s", name);
                else
                    fwprintf(log, L"%s\n%30c", name, 0x20);
                tag = (PogoSymHash[(key - PogoDbGetSymbolHashPrime()) >> 2] == 0) ? GetMsgW(0x102) : GetMsgW(0x103);
                fwprintf(log, L"  %10s", tag);
                fwprintf(log, L"%14I64d", ents[i].count);
                fwprintf(log, L"%6.1f%%\n", (double)ents[i].count * 100.0 / (double)coldInstr);
                fwprintf(log, L"\t%s\n", PogoDbGetSymbolW(AT(rec, 0xc, unsigned) & 0xfffff));
            }
        }
    }
    // functions the compiler saw that have no profile data at all
    {
        int seen = 0, nodata = 0;
        char* g;

        for (g = (char*)CGnodes; g != 0; g = AT(g, 0, char*)) {
            void* s = AT(g, 4, void*);
            if ((AT(s, 0x50, unsigned char) & 2) && (AT(s, 0xb0, unsigned char) & 0x80) == 0) {
                seen++;
                if (AT(g, 0xb3, unsigned) & 0x20000)
                    nodata++;
            }
        }
        if (seen != 0) {
            double pct = (double)(unsigned)(seen - nodata) * 100.0 / (double)(unsigned)seen;

            fwprintf(log, L"\n");
            fwprintf(log, GetMsgW(0x104), seen - nodata, seen, pct);
            fwprintf(log, L"\n\n");
            if (nodata != 0) {
                fwprintf(log, GetMsgW(0x105));
                fwprintf(log, L"\n\n");
                for (g = (char*)CGnodes; g != 0; g = AT(g, 0, char*)) {
                    void* s = AT(g, 4, void*);
                    if ((AT(s, 0x50, unsigned char) & 2) && (AT(s, 0xb0, unsigned char) & 0x80) == 0 &&
                        (AT(g, 0xb3, unsigned) & 0x20000)) {
                        char* nm = und_name_aux((SSR*)s, 0, 1);
                        MultiByteToWideChar(65001, 0, nm, -1, TmpWBufName, 0x1020);
                        fwprintf(log, L"%s\n\t%s\n", TmpWBufName, AT(AT(s, 8, void*), 4, wchar_t*));
                    }
                }
            }
        }
    }
    fclose(log);
}

// 10cb03d0: qsort comparator, heaviest first
int __cdecl PGUSortSelector(const void* a, const void* b)
{
    unsigned la = AT(a, 8, unsigned);
    int ha = AT(a, 0xc, int);
    unsigned lb = AT(b, 8, unsigned);
    int hb = AT(b, 0xc, int);

    if (ha < hb || (ha <= hb && la <= lb))
        return (la != lb || ha != hb) ? 1 : 0;
    return -1;
}

// 10cb0410
SYMBOL* __fastcall PogoGetVCallSymbol(unsigned id)
{
    unsigned symId = (unsigned)PogoVCallSyms[id];
    char* name = PogoDbGetSymbol(symId);

    if ((AT(Module, 0x454, unsigned char) & 0x80) == 0) {
        // not a Unicode/UTF-8 module: the name is copied to a local first
        size_t n = strlen(name) + 1;
        char* tmp = (char*)_alloca(n);
        strncpy_s(tmp, n, "", 0);
        strcpy_s(tmp, n, name);
        name = tmp;
    }
    {
        SSR* s = findsym(name);

        // the original keeps the symbol only when it is a function symbol with the inlinee flag
        if (s != 0 && AT(s, 0x30, unsigned char) == 4 && (AT(s, 0x37, unsigned) & 0x4000) != 0)
            return (SYMBOL*)s;
        return 0;
    }
}

// 10cb04b0
int __fastcall PogoLocateDataSet(unsigned long id)
{
    unsigned* ds;
    void* (__stdcall *readDS)(void*, void*) = PogoDbReadDataSetEx;

    for (ds = (unsigned*)readDS(0, PogoDataSetKind);
         ds != 0 && (*ds & 0x3fffffff) != id;
         ds = (unsigned*)readDS(ds, PogoDataSetKind))
        ;
    PogoCurDataSet = ds;
    return ds != 0;
}

// 10cb04f0
int __fastcall PogoQueryLinearFlowInlinee(SYMBOL* sym, PROBEINFO* pi)
{
    void* callee = *(void**)sym;
    unsigned key = AT(pi, 4, unsigned);
    unsigned* mod;
    void* rec;
    unsigned want;
    unsigned short* p;

    if (Ltcg != 0) {
        mod = AT(AT(pi, 8, void*), 0x2d8, unsigned*);
        if (mod == 0)
            return 0;
    } else
        mod = (unsigned*)PogoDbGetLogicalModule();
    rec = PogoDbLookupId(key, 0xfffff, *mod);
    if (rec == 0)
        return 0;
    want = AT(sym, 0x10, unsigned);
    {
        void* (__stdcall *readLFI)(void*) = PogoDbReadLinearFlowInlinees;

        rec = readLFI(rec);
        if (rec == 0)
            return 0;
        do {
            if (AT(rec, 4, int) == AT(callee, 0x14, int))
                break;
            rec = readLFI(0);
        } while (rec != 0);
        if (rec == 0)
            return 0;
    }
    p = (unsigned short*)((char*)rec + 8);
    if (*p != 0) {
        unsigned short w = *p;

        while (w != 0) {
            if (w == want)
                return 1;
            p++;
            w = *p;
        }
    }
    return 0;
}
