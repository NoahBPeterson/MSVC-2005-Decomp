// cl.exe util_watson.obj (F:\SP\vctools\compiler\cl\tn386\releaseX86\util_watson.obj): Watson (dw20.exe) error reporting
#define WIN32_LEAN_AND_MEAN     // winioctl.h has an enumerator named Unknown (cl.h declares the flag list)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "cl.h"

// Dr. Watson 2.0 shared-memory block (DWSharedMem), 0x9c9c bytes; offsets from the stores in ErrorReportingFilter.
struct DWSharedMem {
    DWORD dwSize;               // 0x00  0x9c9c
    DWORD dwVersion;            // 0x04  0x20000
    DWORD pid;                  // 0x08
    DWORD tid;                  // 0x0c
    void* eip;                  // 0x10
    EXCEPTION_POINTERS* pep;    // 0x14
    HANDLE hEventDone;          // 0x18
    HANDLE hEventNotifyDone;    // 0x1c
    HANDLE hEventAlive;         // 0x20
    HANDLE hMutex;              // 0x24
    HANDLE hProc;               // 0x28
    DWORD bfDWBehaviorFlags;    // 0x2c
    DWORD msoctdsResult;        // 0x30
    BOOL fReportProblem;        // 0x34
    DWORD bfmsoctdsOffer;       // 0x38
    DWORD bfmsoctdsNotify;      // 0x3c
    DWORD bfmsoctdsLetRun;      // 0x40
    int iPingCurrent;           // 0x44
    int iPingEnd;               // 0x48
    DWORD bfmsoctdsOfferEx;     // 0x4c  (name guessed)
    char pad50[0x258 - 0x50];
    wchar_t wzModuleFileName[MAX_PATH];     // 0x258
    char szRegSubPath[MAX_PATH];            // 0x460
    char pad564[0x7a4 - 0x564];
    wchar_t wzDotDataDlls[MAX_PATH];        // 0x7a4
    char pad9ac[0x21ac - 0x9ac];
    wchar_t wzFormalAppName[0x38];          // 0x21ac
    char pad221c[0x9a84 - 0x221c];
    DWORD bfDWRingFlags;                    // 0x9a84  (name guessed; bit 0x10 tested)
    char pad9a88[0x9c9c - 0x9a88];
};

static const wchar_t* g_wzDlls = L"";              // 0x417be8 (initialised data)
static const wchar_t* g_wzFormalAppName = L"";     // 0x417bec (initialised data)
static bool g_fExitOnError = true;             // 0x417bf0 (initialised data)

static SECURITY_ATTRIBUTES g_sa;            // 0x41a014
static ErrorReportingMode g_mode;           // 0x41a020
static bool g_fQueued;                      // 0x41a024  (name guessed)
static DWSharedMem* g_pShared;              // 0x41a028
static HANDLE g_hMapping;                   // 0x41a02c
static PROCESS_INFORMATION g_pi;            // 0x41a030
static STARTUPINFOA g_si;                   // 0x41a040
static char g_szCmdLine[MAX_PATH];          // 0x41a088
static char g_szDWPath[MAX_PATH];           // 0x41a190
static HANDLE g_hEventAlive;                // 0x41a294

ErrorReportingMode ErrorReportingGetMode()
{
    return g_mode;
}

bool ErrorReportingSetMode(ErrorReportingMode mode)
{
    g_mode = mode;
    return true;
}

bool ErrorReportingSetDlls(const wchar_t* dlls)
{
    g_wzDlls = dlls;
    return true;
}

bool ErrorReportingSetFormalAppName(const wchar_t* name)
{
    g_wzFormalAppName = name;
    return true;
}

bool ErrorReportingCheckOptIn()
{
    HKEY hkey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\VisualStudio\\8.0\\General", 0, KEY_READ, &hkey) == 0) {
        DWORD value;
        DWORD type;
        DWORD cb = 4;
        LONG r = RegQueryValueExA(hkey, "UserCanAutoSendErrorReport", 0, &type, (BYTE*)&value, &cb);
        RegCloseKey(hkey);
        if (r == 0 && type == REG_DWORD)
            return value == 1;
    }
    return false;
}

// @ 0x4099cc
static bool GetDWPath(char* path, DWORD cb)
{
    HKEY hkey;
    DWORD type;
    if (!path || cb < MAX_PATH)
        return false;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\PCHealth\\ErrorReporting\\DW\\Installed", 0, KEY_READ, &hkey) != 0)
        return false;
    DWORD cbData = cb;
    LONG r = RegQueryValueExA(hkey, "DW0200", 0, &type, (BYTE*)path, &cbData);
    RegCloseKey(hkey);
    path[cb - 1] = 0;
    if (r != 0)
        return false;
    if (type == REG_EXPAND_SZ) {
        DWORD n = ExpandEnvironmentStringsA(path, path, MAX_PATH);
        if (n > MAX_PATH || n == 0)
            return false;
    } else if (type != REG_SZ) {
        return false;
    }
    return true;
}

// @ 0x409a58
static bool CreateSharedMem()
{
    g_hMapping = CreateFileMappingA(INVALID_HANDLE_VALUE, &g_sa, PAGE_READWRITE, 0, sizeof(DWSharedMem), 0);
    if (!g_hMapping)
        return false;
    g_pShared = (DWSharedMem*)MapViewOfFile(g_hMapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0);
    if (!g_pShared) {
        CloseHandle(g_hMapping);
        g_hMapping = 0;
        return false;
    }
    return true;
}

void ErrorReportingInitialize()
{
    g_sa.lpSecurityDescriptor = 0;
    g_sa.nLength = sizeof(g_sa);
    g_sa.bInheritHandle = TRUE;
    CreateSharedMem();
}

bool ErrorReportingDisabled()
{
    switch (g_mode) {
    case 1:
    case 2:
        return false;
    case 3:
        return !ErrorReportingCheckOptIn();
    }
    return true;
}

long ErrorReportingFilter(EXCEPTION_POINTERS* pep)
{
    HANDLE hProc = 0;
    long ret = EXCEPTION_EXECUTE_HANDLER;
    if (g_hEventAlive)
        return ret;
    if (ErrorReportingDisabled())
        return ret;
    g_sa.nLength = sizeof(g_sa);
    g_sa.lpSecurityDescriptor = 0;
    g_sa.bInheritHandle = TRUE;
    if (!g_pShared && !CreateSharedMem())
        return ret;
    if (!GetDWPath(g_szDWPath, MAX_PATH))
        return EXCEPTION_EXECUTE_HANDLER;

    g_hEventAlive = CreateEventA(&g_sa, FALSE, FALSE, 0);
    HANDLE hEventDone = CreateEventA(&g_sa, FALSE, FALSE, 0);
    HANDLE hMutex = CreateMutexA(&g_sa, FALSE, 0);
    HANDLE hCur = GetCurrentProcess();
    if (DuplicateHandle(hCur, hCur, hCur, &hProc, STANDARD_RIGHTS_REQUIRED | SYNCHRONIZE | 0xFFF, TRUE, 0) && g_hEventAlive && hEventDone
        && hMutex && hProc) {
        memset(g_pShared, 0, sizeof(DWSharedMem));
        g_pShared->hProc = hProc;
        g_pShared->pid = GetCurrentProcessId();
        g_pShared->tid = GetCurrentThreadId();
        g_pShared->hEventAlive = g_hEventAlive;
        g_pShared->hMutex = hMutex;
        g_pShared->pep = pep;
        g_pShared->hEventDone = hEventDone;
        g_pShared->dwSize = sizeof(DWSharedMem);
        g_pShared->dwVersion = 0x20000;
        g_pShared->eip = pep->ExceptionRecord->ExceptionAddress;
        switch (g_mode) {
        case 1:
            g_pShared->msoctdsResult = 0;
            g_pShared->bfDWBehaviorFlags = 0;
            break;
        case 2:
            g_pShared->bfDWBehaviorFlags = 8;
            g_pShared->msoctdsResult = 1;
            break;
        case 3:
            g_pShared->msoctdsResult = 1;
            g_pShared->bfDWBehaviorFlags = 0;
            break;
        default:
            goto cleanup;
        }
        g_pShared->fReportProblem = 0;
        g_pShared->bfmsoctdsOffer = (g_fQueued ? 0 : 0x10) | 4;
        g_pShared->bfmsoctdsNotify = 0;
        g_pShared->iPingCurrent = 1;
        g_pShared->bfmsoctdsOfferEx = (g_fQueued ? 0x10 : 0) | 1;
        wcsncpy_s(g_pShared->wzFormalAppName, 0x38, g_wzFormalAppName, _TRUNCATE);
        wcsncpy_s(g_pShared->wzModuleFileName, MAX_PATH, _wpgmptr, _TRUNCATE);
        char szRegSubPath[] = "HKLM\\Software\\Microsoft\\Internet Explorer\\Registration\\DigitalProductID";
        memcpy_s(g_pShared->szRegSubPath, MAX_PATH, szRegSubPath, sizeof(szRegSubPath));
        wcsncpy_s(g_pShared->wzDotDataDlls, MAX_PATH, g_wzDlls, _TRUNCATE);
        sprintf_s(g_szCmdLine, MAX_PATH, "dw20.exe -x -s %u", g_hMapping);
        memset(&g_si, 0, sizeof(g_si));
        g_si.cb = sizeof(g_si);
        if (CreateProcessA(g_szDWPath, g_szCmdLine, 0, 0, TRUE, CREATE_DEFAULT_ERROR_MODE | NORMAL_PRIORITY_CLASS, 0,
                           0, &g_si, &g_pi)) {
            CloseHandle(g_pi.hProcess);
            CloseHandle(g_pi.hThread);
            bool fAgain = true;
            do {
                if (WaitForSingleObject(g_hEventAlive, 20000) == WAIT_OBJECT_0) {
                    if (WaitForSingleObject(hEventDone, 1) == WAIT_OBJECT_0)
                        fAgain = false;
                } else {
                    DWORD w = WaitForSingleObject(hMutex, 20000);
                    if (w == WAIT_TIMEOUT)
                        break;
                    if (w == WAIT_ABANDONED) {
                        ReleaseMutex(hMutex);
                        break;
                    }
                    if (WaitForSingleObject(g_hEventAlive, 1) != WAIT_OBJECT_0) {
                        SetEvent(hEventDone);
                        fAgain = false;
                    } else {
                        if (WaitForSingleObject(hEventDone, 1) == WAIT_OBJECT_0)
                            fAgain = false;
                    }
                    ReleaseMutex(hMutex);
                }
            } while (fAgain);
            if (g_pShared->bfDWRingFlags & 0x10)
                ret = EXCEPTION_CONTINUE_SEARCH;
        }
    }
cleanup:
    if (hEventDone)
        CloseHandle(hEventDone);
    if (hMutex)
        CloseHandle(hMutex);
    if (hProc)
        CloseHandle(hProc);
    if (g_hEventAlive) {
        CloseHandle(g_hEventAlive);
        g_hEventAlive = 0;
    }
    if (g_pShared) {
        UnmapViewOfFile(g_pShared);
        g_pShared = 0;
    }
    if (g_hMapping) {
        CloseHandle(g_hMapping);
        g_hMapping = 0;
    }
    if (g_fExitOnError)
        exit(1);
    return ret;
}
