// main.obj (link.exe 0x47abd0-0x47bb36): wmain, the tool dispatcher (link/lib/dump/edit/cvtcil/helper), the
// Dr. Watson (error reporting) filter that spawns dw20.exe, the delay-load and fatal exception filters, the
// Ctrl-C handler. Status: main.md. Compiled with /EHsc (the delay-load filter has a WszDupUtf8 copy with a
// destructor-less cleanup: `__ehhandler` state table).
#include "link.h"

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
struct IObjHandler2 {                   // the IL object handler (slot +0x18 is called on Ctrl-C)
    virtual long __stdcall v0(void) = 0;
    virtual long __stdcall v1(void) = 0;
    virtual long __stdcall v2(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall v4(void) = 0;
    virtual long __stdcall v5(void) = 0;
    virtual long __stdcall Interrupt(void) = 0;     // +0x18
};
enum TOOL_TYPE { TOOL_HELPER = 0, TOOL_CVTCIL = 1, TOOL_DUMPER = 2, TOOL_EDITOR = 3, TOOL_LIBRARIAN = 4,
                 TOOL_LINKER = 5 };
struct calltype {                       // one entry of the tool table (ToolType[], zero-terminated)
    const wchar_t* szName;              // 0x00 "Linker": shown in the help list
    int cchSwitch;                      // 0x04 how many leading characters name the switch (/link, /lib, ...)
    TOOL_TYPE tool;                     // 0x08
    int (__stdcall* pfnMain)(int, wchar_t** const);     // 0x0c
};

int __stdcall LinkerMain(int, wchar_t** const);         // lnkmain.obj 0x470a30
int __stdcall LibrarianMain(int, wchar_t** const);      // lib.obj 0x462b20
int __stdcall DumperMain(int, wchar_t** const);         // dump.obj 0x449310
int __stdcall EditorMain(int, wchar_t** const);         // edit.obj 0x44b650
int __stdcall CvtCilMain(int, wchar_t** const);         // cvtcil.obj 0x432350
int __stdcall HelperMain(int, wchar_t** const);         // here
void __stdcall PrintLogo(void);                         // shared.obj 0x492ab0
void __stdcall dbsetflags(const wchar_t* szDb, const wchar_t* sz2);     // 0x4325a0 regs: eax=szDb
void __stdcall FileInit(unsigned long, unsigned long);  // bufio/am.obj 0x413e50
template <size_t N> __declspec(noinline) int __cdecl sprintf(char (&buf)[N], const char* szFmt, ...);   // below (sprintf<28>)
bool __stdcall ErrorReportingCheckOptIn(void);
#include <delayimp.h>
#include <locale.h>

extern const wchar_t* ToolName;                         // 0x4a5f14
extern const wchar_t* szPhase;                          // 0x4a530c
extern wchar_t szCombinedFilenames[];                   // 0x4a5a78 (the command line's file names, "" when none)
extern bool fExceptionsOff;                             // 0x4a5a0e
extern TOOL_TYPE Tool;                                  // 0x4a5e94
extern IObjHandler2* g_pILHandler;                      // 0x4a5efc
extern bool fWatsonTest;                                // 0x4b2b65 (-errorreport:test: crash on purpose)
extern int (__stdcall* pfnLoadStringW)(HINSTANCE, unsigned int, wchar_t*, int);     // 0x4a59bc
extern calltype ToolType[];                             // 0x4a5040

// file-local data of main.obj
static const wchar_t* szDwModule = L"";                 // 0x4a5034 module name shown by Watson
static const wchar_t* szDwApp = L"";                    // 0x4a5038 application name shown by Watson
static bool fExitAfterWatson = true;                    // 0x4a503c exit(1) after the error report
static SECURITY_ATTRIBUTES sa;                          // 0x4b2ae4 (inheritable)
static int ErrorReportMode;                             // 0x4b2b60 0 none, 1 prompt, 2 queue, 3 send
static bool fDwFlag;                                    // 0x4b2b64
static unsigned long* pdwShared;                        // 0x4b2b68 shared memory handed to dw20.exe
static HANDLE hmapShared;                               // 0x4b2b6c
static unsigned long cbPage;                            // 0x4b2b04
static HANDLE hEventAlive;                              // 0x4b302c
static wchar_t szDw20[260];                             // 0x4b30d0 path of dw20.exe
static PROCESS_INFORMATION piDw;                        // 0x4b3304
static STARTUPINFOW siDw;                               // 0x4b3318
static wchar_t szDwCmd[260];                            // 0x4b3360
static unsigned long cInPageError;                      // 0x4b3e6c
static unsigned long addrInPageError;                   // 0x4b3e70

// 0x0047abd0 true if Watson reporting is off (mode 0, or 3 without the user's opt-in)
// @ 0x0047abd0
bool __stdcall ErrorReportingDisabled(void)
{
    if (ErrorReportMode > 0) {
        if (ErrorReportMode < 3)
            return false;
        if (ErrorReportMode == 3)
            return !ErrorReportingCheckOptIn();
    }
    return true;
}

// 0x0047ac00 HKCU\Software\Microsoft\VisualStudio\8.0\General: UserCanAutoSendErrorReport == 1
// @ 0x0047ac00
bool __stdcall ErrorReportingCheckOptIn(void)
{
    HKEY hkey;
    DWORD cb;
    DWORD dwType;
    DWORD dwValue;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\VisualStudio\\8.0\\General", 0, KEY_READ, &hkey) == 0) {
        cb = 4;
        LSTATUS ls = RegQueryValueExW(hkey, L"UserCanAutoSendErrorReport", NULL, &dwType, (LPBYTE)&dwValue, &cb);
        RegCloseKey(hkey);
        if (ls == 0 && dwType == REG_DWORD)
            return dwValue == 1;
    }
    return false;
}

// Finds dw20.exe: HKLM\Software\Microsoft\PCHealth\ErrorReporting\DW\Installed: DW0200 (REG_SZ, or REG_EXPAND_SZ
// which is expanded) into szDw20
// @ 0x0047ac80
static bool FFindDw20(void)
{
    HKEY hkey;
    DWORD cb;
    DWORD dwType;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\PCHealth\\ErrorReporting\\DW\\Installed", 0, KEY_READ,
                      &hkey) == 0) {
        cb = 0x208;
        LSTATUS ls = RegQueryValueExW(hkey, L"DW0200", NULL, &dwType, (LPBYTE)szDw20, &cb);
        RegCloseKey(hkey);
        szDw20[259] = 0;
        if (ls == 0) {
            if (dwType == REG_EXPAND_SZ) {
                DWORD cch = ExpandEnvironmentStringsW(szDw20, szDw20, 0x104);
                if (cch < 0x105 && cch != 0)
                    return true;
            } else if (dwType == REG_SZ) {
                return true;
            }
        }
    }
    return false;
}

// 0x0047ad30 creates the 0x9c9c-byte shared memory section for dw20.exe and maps it
// @ 0x0047ad30
static bool FCreateSharedMem(void)
{
    hmapShared = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, 0x9c9c, NULL);
    if (hmapShared != NULL) {
        pdwShared = (unsigned long*)MapViewOfFile(hmapShared, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0);
        if (pdwShared != NULL)
            return true;
        CloseHandle(hmapShared);
        hmapShared = NULL;
    }
    return false;
}

// 0x0047ad90 regs: ecx=pexc. Hands the exception to dw20.exe (the "Send error report" dialog) through the shared
// section, waits for it, and returns EXCEPTION_EXECUTE_HANDLER (1) unless the user chose to debug.
// @ 0x0047ad90
long __stdcall ErrorReportingFilter(_EXCEPTION_POINTERS* pexc)
{
    HANDLE hProcDup = NULL;
    long lResult = 1;

    if (hEventAlive != NULL || ErrorReportMode < 1 ||
        (ErrorReportMode > 2 && (ErrorReportMode != 3 || !ErrorReportingCheckOptIn())))
        return 0;
    sa.nLength = 0xc;
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    if ((pdwShared == NULL && !FCreateSharedMem()) || !FFindDw20())
        return 0;

    hEventAlive = CreateEventW(&sa, FALSE, FALSE, NULL);
    HANDLE hEventDone = CreateEventW(&sa, FALSE, FALSE, NULL);
    HANDLE hMutex = CreateMutexW(&sa, FALSE, NULL);
    HANDLE hProc = GetCurrentProcess();
    BOOL fDup = DuplicateHandle(hProc, hProc, hProc, &hProcDup, 0x1f0fff, TRUE, 0);
    if (fDup && hEventAlive != NULL && hEventDone != NULL && hMutex != NULL && hProcDup != NULL) {
        memset(pdwShared, 0, 0x9c9c);
        pdwShared[10] = (unsigned long)hProcDup;
        pdwShared[2] = GetCurrentProcessId();
        pdwShared[3] = GetCurrentThreadId();
        pdwShared[8] = (unsigned long)hEventAlive;
        pdwShared[6] = (unsigned long)hEventDone;
        pdwShared[9] = (unsigned long)hMutex;
        pdwShared[0] = 0x9c9c;
        pdwShared[1] = 0x20000;
        pdwShared[5] = (unsigned long)pexc;
        pdwShared[4] = (unsigned long)pexc->ExceptionRecord->ExceptionAddress;
        if (ErrorReportMode == 1) {
            pdwShared[0xb] = 0;
            pdwShared[0xc] = 0;
        } else if (ErrorReportMode == 2) {
            pdwShared[0xb] = 8;
            pdwShared[0xc] = 1;
        } else if (ErrorReportMode == 3) {
            pdwShared[0xb] = 0;
            pdwShared[0xc] = 1;
        } else {
            goto done;
        }
        pdwShared[0xd] = 0;
        pdwShared[0xf] = 0;
        pdwShared[0x11] = 1;
        pdwShared[0xe] = (fDwFlag ? 0 : 0x10) | 4;
        pdwShared[0x13] = (fDwFlag ? 0x10 : 0) | 1;
        wcsncpy_s((wchar_t*)(pdwShared + 0x86b), 0x38, szDwApp, 0xffffffff);
        wcsncpy_s((wchar_t*)(pdwShared + 0x96), 0x104, *__p__wpgmptr(), 0xffffffff);
        char szReg[0x48];
        memcpy(szReg, "HKLM\\Software\\Microsoft\\Internet Explorer\\Registration\\DigitalProductID", 0x48);
        memcpy_s(pdwShared + 0x118, 0x104, szReg, 0x48);
        wcsncpy_s((wchar_t*)(pdwShared + 0x1e9), 0x104, szDwModule, 0xffffffff);
        swprintf_s(szDwCmd, 0x104, L"dw20.exe -x -s %u", hmapShared);
        memset(&siDw, 0, 0x44);
        siDw.cb = 0x44;
        if (CreateProcessW(szDw20, szDwCmd, NULL, NULL, TRUE, 0x4000020, NULL, NULL, &siDw, &piDw)) {
            CloseHandle(piDw.hProcess);
            CloseHandle(piDw.hThread);
            bool fWait = true;
            do {
                DWORD dw = WaitForSingleObject(hEventAlive, 20000);
                if (dw == 0) {
                    dw = WaitForSingleObject(hEventDone, 1);
                    if (dw == 0)
                        break;
                } else {
                    dw = WaitForSingleObject(hMutex, 20000);
                    if (dw == WAIT_TIMEOUT)
                        break;
                    if (dw == WAIT_ABANDONED)
                        {
                        ReleaseMutex(hMutex);
                        break;
                    }
                    dw = WaitForSingleObject(hEventAlive, 1);
                    if (dw == 0) {
                        dw = WaitForSingleObject(hEventDone, 1);
                        if (dw == 0)
                            fWait = false;
                    } else {
                        SetEvent(hEventDone);
                        fWait = false;
                    }
                    ReleaseMutex(hMutex);
                }
            } while (fWait);
            if (((unsigned char*)pdwShared)[0x26a1 * 4] & 0x10)
                lResult = 0;
        }
    }
done:
    if (hEventDone != NULL)
        CloseHandle(hEventDone);
    if (hMutex != NULL)
        CloseHandle(hMutex);
    if (hProcDup != NULL)
        CloseHandle(hProcDup);
    if (hEventAlive != NULL) {
        CloseHandle(hEventAlive);
        hEventAlive = NULL;
    }
    if (pdwShared != NULL) {
        UnmapViewOfFile(pdwShared);
        pdwShared = NULL;
    }
    if (hmapShared != NULL) {
        CloseHandle(hmapShared);
        hmapShared = NULL;
    }
    if (fExitAfterWatson)
        exit(1);
    return lResult;
}

// 0x0047b1c0
// @ 0x0047b1c0
int __stdcall ControlCHandler(unsigned long dwCtrlType)
{
    if (g_pILHandler != NULL)
        g_pILHandler->Interrupt();
    if (Tool == TOOL_LINKER) {
        fCtrlCSignal = true;
        return 1;
    }
    BadExitCleanup();
}

// 0x0047b1f0 (ignores the CRT's invalid-parameter report)
// @ 0x0047b1f0
void __cdecl LinkInvalidParameterHandler(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t)
{
}

// 0x0047b200 the unhandled-exception filter: link.exe's own crash goes to Watson as "c1xx.dll"
// @ 0x0047b200
long __stdcall WatsonExceptionFilter(_EXCEPTION_POINTERS* pexc)
{
    if (pexc->ExceptionRecord->ExceptionCode != 0x80000003 && !fExceptionsOff) {
        fExceptionsOff = true;
        szDwModule = L"c1xx.dll";
        szDwApp = L"Microsoft\xae Incremental Linker";
        fExitAfterWatson = false;
        return ErrorReportingFilter(pexc);
    }
    return 0;
}

// 0x0047b250 regs: ecx=pexc edx=fFatal. The delay-load helper's exceptions: module or procedure not found
// @ 0x0047b250
int __stdcall DelayLoadExceptionFilter(unsigned long dwCode, _EXCEPTION_POINTERS* pexc, bool fFatal)
{
    if (dwCode == 0xc06d007e || dwCode == 0xc06d007f) {
        DelayLoadInfo* pdli = (DelayLoadInfo*)pexc->ExceptionRecord->ExceptionInformation[0];
        if (dwCode == 0xc06d007e) {                     // module not found
            if (fFatal)
                Fatal(NULL, 0x510, pdli->szDll);
            Warning(NULL, 0x1063, pdli->szDll);
        } else {                                        // procedure not found
            char szProc[28];
            char szOrd[0x11];
            const char* sz = pdli->dlp.szProcName;
            if (!pdli->dlp.fImportByName) {
                _itoa_s((int)pdli->dlp.dwOrdinal, szOrd, 0x11, 10);
                sprintf(szProc, "%s%s", szOrd, " (ordinal)");
                sz = szProc;
            }
            if (fFatal)
                Fatal(NULL, 0x495, WszDupUtf8(sz), pdli->szDll);
            wchar_t* wsz = WszDupUtf8(sz);
            Warning(NULL, 0x1064, wsz, pdli->szDll);
            HeapFree(Heap::hheap, 0, wsz);
        }
    }
    return 0;
}

// 0x0047b3a0 regs: edx=code ebx=pexc. The __except filter of wmain: retries in-page errors, then reports the
// crash on stdout, copies the record and context for the dump and chooses between Watson and the handler.
// @ 0x0047b3a0
int __stdcall LinkExceptionFilter(unsigned long dwCode, _EXCEPTION_POINTERS* pexc, _EXCEPTION_RECORD* per,
                                  _CONTEXT* pctx)
{
    if (dwCode == 0xc0000006) {                         // EXCEPTION_IN_PAGE_ERROR (network/removable media)
        unsigned long addr = pexc->ExceptionRecord->ExceptionInformation[1];
        if (addr != addrInPageError) {
            cInPageError = 0;
            addrInPageError = addr;
        }
        unsigned long c = ++cInPageError;
        if (c - 1 < 0x32) {
            if (c != 1 && c != (c / 10) * 10) {
                Sleep(100);
                return -1;
            }
            Sleep(1000);
            return -1;
        }
    }
    DelayLoadExceptionFilter(dwCode, pexc, true);
    const wchar_t* szName = szCombinedFilenames[0] == 0 ? ToolName : szCombinedFilenames;
    PrintLogo();
    StdOutPrintf(L"\n%s : fatal error LNK1000: Internal error during %s\n", szName, szPhase);
    if (fStdOutConsole == false)
        fflush(pfileStdOut);
    *per = *pexc->ExceptionRecord;
    if (pctx != NULL)
        *pctx = *pexc->ContextRecord;
    if (ErrorReportMode > 0 &&
        (ErrorReportMode < 3 || (ErrorReportMode == 3 && ErrorReportingCheckOptIn())))
        return WatsonExceptionFilter(pexc);
    return fExceptionsOff == false;
}

// 0x0047b4c0 (custom: nothing in registers) the entry point: names the tool, sets up error reporting and output,
// strips -db/-errorreport, picks the tool from a leading /link /lib /dump /edit /cvtcil /help and runs it under a
// crash handler that dumps the exception and CONTEXT (and returns LNK1000).
// @ 0x0047b4c0
int __cdecl wmain(int argc, wchar_t** argv, wchar_t** envp)
{
    wchar_t szTool[256];
    EXCEPTION_RECORD er;
    CONTEXT ctx;

    __try {
        _wsplitpath_s(argv[0], NULL, 0, NULL, 0, szTool, 0x100, NULL, 0);
        _wcsupr_s(szTool, 0x100);
        ToolName = szTool;
        sa.nLength = 0xc;
        sa.lpSecurityDescriptor = NULL;
        sa.bInheritHandle = TRUE;
        FCreateSharedMem();
        ErrorReportMode = 2;
        pfnLoadStringW = (int (__stdcall*)(HINSTANCE, unsigned int, wchar_t*, int))LoadStringW;
        HMODULE hmod = GetModuleHandleW(L"KERNEL32.DLL");
        pfnWow64DisableWow64FsRedirection = (int (__stdcall*)(void**))GetProcAddress(hmod, "Wow64DisableWow64FsRedirection");
        pfnWow64RevertWow64FsRedirection = (int (__stdcall*)(void*))GetProcAddress(hmod, "Wow64RevertWow64FsRedirection");
        if (pfnWow64DisableWow64FsRedirection == NULL || pfnWow64RevertWow64FsRedirection == NULL) {
            pfnWow64DisableWow64FsRedirection = NULL;
            pfnWow64RevertWow64FsRedirection = NULL;
        }
        SetErrorMode(SEM_FAILCRITICALERRORS);
        setlocale(LC_CTYPE, ".ACP");
        OutputInit();
        SetConsoleCtrlHandler(ControlCHandler, TRUE);
        _set_invalid_parameter_handler(LinkInvalidParameterHandler);
        size_t cchEnv = 0;
        _wgetenv_s(&cchEnv, NULL, 0, L"VS_UNICODE_OUTPUT");
        if (cchEnv != 0)
            ErrorReportMode = 1;

        const wchar_t* szDb = NULL;
        for (int i = 1; i < argc; i++) {
            wchar_t* p = argv[i];
            if (*p == L'-' || *p == L'/') {
                bool fRemove = true;
                if ((p[1] == L'd' || p[1] == L'D') && (p[2] == L'b' || p[2] == L'B') &&
                    (p[3] == L'\0' || iswdigit(p[3]))) {
                    szDb = argv[i] + 3;
                } else if (_wcsicmp(p + 1, L"errorreport:none") == 0) {
                    ErrorReportMode = 0;
                } else if (_wcsicmp(p + 1, L"errorreport:prompt") == 0) {
                    ErrorReportMode = 1;
                } else if (_wcsicmp(p + 1, L"errorreport:queue") == 0) {
                    ErrorReportMode = 2;
                } else if (_wcsicmp(p + 1, L"errorreport:send") == 0) {
                    ErrorReportMode = 3;
                } else if (_wcsicmp(p + 1, L"errorreport:test") == 0) {
                    fWatsonTest = true;
                } else {
                    fRemove = false;
                }
                if (fRemove) {
                    memmove(&argv[i], &argv[i + 1], (argc - i) * 4 - 4);
                    argc--;
                    i--;
                }
            }
        }
        if (ErrorReportMode == 3 && !ErrorReportingCheckOptIn())
            Warning(NULL, 0x109c, L"http://go.microsoft.com/fwlink/?LinkId=...");
        if (!ErrorReportingDisabled())
            SetUnhandledExceptionFilter(WatsonExceptionFilter);
        dbsetflags(szDb, NULL);
        FileInit(0, 0);
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        if (cbPage == 0)
            cbPage = si.dwPageSize;
        if ((unsigned long)si.lpMaximumApplicationAddress > 0xc0000000)
            g_cbILKMax = 0x18000000;
        else
            g_cbILKMax = ((unsigned long)si.lpMaximumApplicationAddress > 0x80000000 ? 0x4000000 : 0) + 0xc000000;
        if (fWatsonTest != false)
            *(volatile char*)0 = 0;                     // -errorreport:test: crash on purpose

        int iTool = 0;
        if (argc > 1 && (argv[1][0] == L'/' || argv[1][0] == L'-')) {
            for (int j = 0; ToolType[j].szName != NULL; j++) {
                if (_wcsnicmp(argv[1] + 1, ToolType[j].szName, ToolType[j].cchSwitch) == 0 &&
                    argv[1][ToolType[j].cchSwitch + 1] == L'\0') {
                    for (int k = 1; k < argc; k++)
                        argv[k] = argv[k + 1];
                    argc--;
                    iTool = j;
                    break;
                }
            }
        }
        Tool = ToolType[iTool].tool;
        if (Tool != TOOL_DUMPER) {
            setvbuf(__iob_func() + 1, NULL, _IOFBF, 0x800);
            setvbuf(__iob_func() + 2, NULL, _IOFBF, 0x800);
        }
        return ToolType[iTool].pfnMain(argc, argv);
    } __except (LinkExceptionFilter(GetExceptionCode(), GetExceptionInformation(), &er, &ctx)) {
        StdOutPrintf(L"\n  Version 8.00.50727.762\n\n  ExceptionCode            = %08X\n  ExceptionFlags           = %08X\n"
                     L"  ExceptionAddress         = %p",
                     er.ExceptionCode, er.ExceptionFlags, er.ExceptionAddress);
        MEMORY_BASIC_INFORMATION mbi;
        wchar_t szModule[260];
        if (VirtualQuery(er.ExceptionAddress, &mbi, sizeof(mbi)) && GetModuleFileNameW((HMODULE)mbi.AllocationBase, szModule, 260))
            StdOutPrintf(L" (%p) \"%s\"", mbi.AllocationBase, szModule);
        StdOutPrintf(L"\n  NumberParameters         = %08X\n", er.NumberParameters);
        for (unsigned int i = 0; i < er.NumberParameters; i++)
            StdOutPrintf(L"  ExceptionInformation[%2u] = %p\n", i, er.ExceptionInformation[i]);
        StdOutPrintf(L"\nCONTEXT:\n  Eax    = %p  Esp    = %p\n  Ebx    = %p  Ebp    = %p\n  Ecx    = %p  Esi    = %p\n"
                     L"  Edx    = %p  Edi    = %p\n  Eip    = %p  EFlags = %p\n  SegCs  = %p  SegDs  = %p\n"
                     L"  SegSs  = %p  SegEs  = %p\n  SegFs  = %p  SegGs  = %p\n  Dr0    = %p  Dr3    = %p\n"
                     L"  Dr1    = %p  Dr6    = %p\n  Dr2    = %p  Dr7    = %p\n",
                     ctx.Eax, ctx.Esp, ctx.Ebx, ctx.Ebp, ctx.Ecx, ctx.Esi, ctx.Edx, ctx.Edi, ctx.Eip, ctx.EFlags,
                     ctx.SegCs, ctx.SegDs, ctx.SegSs, ctx.SegEs, ctx.SegFs, ctx.SegGs, ctx.Dr0, ctx.Dr3, ctx.Dr1,
                     ctx.Dr6, ctx.Dr2, ctx.Dr7);
        StdOutFlush();
        return 1000;
    }
}

// 0x0047bad0 regs: edi (the tool table is walked) /help: lists the tools and their switches
// @ 0x0047bad0
int __stdcall HelperMain(int argc, wchar_t** const argv)
{
    for (int i = 0; ToolType[i].szName != NULL; i++)
        StdOutPrintf(L"%s /%.*s for help on %s\n", ToolName, ToolType[i].cchSwitch, ToolType[i].szName,
                     ToolType[i].szName);
    return 0x44c;
}

// 0x0047bb20 regs: edx=buffer. The CRT's secure-overload template for a 28-byte buffer
// @ 0x0047bb20
template <size_t N> __declspec(noinline) int __cdecl sprintf(char (&buf)[N], const char* szFmt, ...)
{
    va_list ap;
    va_start(ap, szFmt);
    return vsprintf_s(buf, N, szFmt, ap);
}
