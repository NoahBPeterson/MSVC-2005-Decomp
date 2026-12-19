// errmsg.obj (link.exe 0x44cd60-0x44dbf0): message and error display (fatal/error/warning/note), the localized
// UI resource DLL loader and the disabled-warnings list. Status: errmsg.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
enum MSGTYPE { MSG_FATAL = 0, MSG_ERROR = 1, MSG_WARNING = 2, MSG_NOTE = 3, MSG_PLAIN = 4 };

extern bool fErr;                                       // 0x4a83c6 (set once a fatal error is being reported)
extern bool fWarningIsError;                            // 0x4a5a0d (/WX)
extern const wchar_t* ToolName;                   // 0x4a5f14
extern const wchar_t* OutFilename;                // 0x4a6228

void __stdcall PrintLogo(void);                         // shared.obj 0x492ab0
void __stdcall OnExitCleanup(void);                     // shared.obj 0x493590

namespace VCUtil {
long __stdcall LoadUILibrary(unsigned short*, unsigned short*, unsigned long, struct HINSTANCE__**,
                             unsigned short*, unsigned int, unsigned long*);
}
long __stdcall DisplayWarningDummy();   // (not in the original)
void __stdcall DisplayMessage(const wchar_t* szFile, unsigned int line, MSGTYPE type, unsigned int msg, char* args);
__declspec(noreturn) void __stdcall DisplayFatal(const wchar_t* szFile, unsigned int line, MSGTYPE type,
                                                 bool fDelete, unsigned int msg, char* args);
void __stdcall DisplayWarning(const wchar_t* szFile, unsigned int line, unsigned int msg, char* args);
const wchar_t* __stdcall GetErrorFormatString(unsigned int msg);

// file-local data of errmsg.obj
static HMODULE hmodUI;                  // 0x4b32e8 resource DLL (link UI DLL, else the exe)
static unsigned int lcidUI;             // 0x4b32e4 its language
static unsigned int cDisabled;          // 0x4b2138 entries in rgDisabled
static unsigned int rgDisabled[256];       // 0x4a84f8 warnings turned off at run time (/ignore)
static const unsigned int rgNoDisable[18] = {   // 0x401b88 warnings that /ignore cannot turn off
    0xfb1, 0xfcc, 0xfde, 0xfeb, 0xff6, 0xff8, 0x1003, 0x1009, 0x106b, 0x106c, 0x106d, 0x106e, 0x106f, 0x1070,
    0x1071, 0x1080, 0x1084, 0x1085 };

// 0x0044cd60 regs: ecx=szDir edx=szSub (the other parameters are unused or constant: folded)
// Finds <szDir>\<lcid>\<szSub> for the user's UI language (then its neutral, then 0x409, then any numbered
// subdirectory) and loads it as a data file into hmodUI / lcidUI. Returns S_OK or E_FAIL.
long __stdcall VCUtil::LoadUILibrary(unsigned short* szDir, unsigned short* szSub, unsigned long, HINSTANCE__**,
                                     unsigned short*, unsigned int, unsigned long*)
{
    wchar_t szRoot[260] = { 0 };
    wchar_t szPath[260] = { 0 };
    wchar_t szSave[260] = { 0 };
    wchar_t szNum[12];
    wchar_t szLoc[12];
    unsigned int rglcid[3];
    long hr = (long)0x80004005;             // E_FAIL
    unsigned int lcidFound = 0xffffffff;
    WIN32_FIND_DATAW fd;

    if (!szDir || !*szDir || !szSub || !*szSub)
        return hr;
    size_t cch = wcslen(szDir);
    if (cch >= 0x103)
        return hr;
    hmodUI = NULL;
    wcscpy(szRoot, szDir);
    if (szRoot[wcslen(szRoot) - 1] != L'\\') {
        if (cch > 0x101)
            return hr;
        wcsncat_s(szRoot, 0x104, L"\\", 0xffffffff);
    }
    if (GetFileAttributesW(szRoot) == INVALID_FILE_ATTRIBUTES)
        return hr;

    LANGID lang = GetUserDefaultUILanguage();
    unsigned int lcid = lang;
    unsigned int cpCon = GetConsoleOutputCP();
    if ((lang & 0x3ff) == LANG_ARABIC || (lang & 0x3ff) == LANG_HEBREW)
        lcid = 0x409;
    unsigned int cpOem = cpCon + 1;
    unsigned int cpAnsi = cpOem;
    if (GetLocaleInfoW(lcid, LOCALE_IDEFAULTCODEPAGE, szLoc, 12))
        cpOem = _wtoi(szLoc);
    if (GetLocaleInfoW(lcid, LOCALE_IDEFAULTANSICODEPAGE, szLoc, 12))
        cpAnsi = _wtoi(szLoc);
    if (cpCon != 65001 && cpCon != cpOem && cpCon != cpAnsi)
        lcid = 0x409;
    rglcid[0] = lcid;
    rglcid[1] = (lcid & 0x3ff) | 0x400;
    rglcid[2] = 0x409;

    wcsncat_s(szPath, 0x104, szRoot, 0xffffffff);
    wcsncpy_s(szSave, 0x104, szPath, 0xffffffff);
    for (unsigned int i = 0; i < 3; i++) {
        bool fDup = false;
        for (unsigned int j = 0; j < i; j++)
            if (rglcid[j] == rglcid[i]) { fDup = true; break; }
        if (fDup)
            continue;
        _itow_s(rglcid[i], szNum, 10, 10);
        if (0x103 - wcslen(szPath) < wcslen(szSub) + 1 + wcslen(szNum))
            return hr;
        wcscat(szPath, szNum);
        wcscat(szPath, L"\\");
        wcscat(szPath, szSub);
        if (GetFileAttributesW(szPath) != INVALID_FILE_ATTRIBUTES) {
            lcidFound = rglcid[i];
            goto load;
        }
        wcsncpy_s(szPath, 0x104, szSave, 0xffffffff);
    }

    // none of those: any subdirectory named by a number that holds szSub
    {
        bool fFirst = true;
        while (wcslen(szRoot) + 3 <= 0x104 - wcslen(szPath)) {
            wcscat(szPath, szRoot);
            wcscat(szPath, L"*.*");
            HANDLE hfind = FindFirstFileW(szPath, &fd);
            size_t cchPath = wcslen(szPath);
            if (hfind == INVALID_HANDLE_VALUE) {
                if (hr < 0)
                    return hr;
                goto load;
            }
            BOOL fMore = FindNextFileW(hfind, &fd);
            while (fMore) {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && wcscmp(fd.cFileName, L".") != 0 &&
                    wcscmp(fd.cFileName, L"..") != 0) {
                    szPath[cchPath - 3] = L'\0';
                    if (wcslen(szSub) + 1 + wcslen(fd.cFileName) <= 0x103 - wcslen(szPath)) {
                        wcscat(szPath, fd.cFileName);
                        wcscat(szPath, L"\\");
                        wcscat(szPath, szSub);
                        if (GetFileAttributesW(szPath) != INVALID_FILE_ATTRIBUTES) {
                            lcidFound = _wtol(fd.cFileName);
                            hr = 0;
                            break;
                        }
                    }
                }
                fMore = FindNextFileW(hfind, &fd);
            }
            FindClose(hfind);
            if (hr >= 0)
                goto load;
            if (!fFirst) {
                return hr;
            }
            fFirst = false;
        }
        return (long)0x80004005;
    }

load:
    if (hr < 0 && lcidFound == 0xffffffff)
        return hr;
    lcidUI = lcidFound;
    hmodUI = LoadLibraryExW(szPath, NULL, LOAD_LIBRARY_AS_DATAFILE);
    hr = hmodUI ? 0 : (long)0x80004005;
    return hr;
}

// 0x0044d580
bool __stdcall FWarningAsError(unsigned int msg)
{
    if (fWarningIsError && msg != 0x1080)
        return true;
    return false;
}

// 0x0044d5a0 regs: ecx=msg. Message strings live in RT_STRING blocks of 16: block (msg >> 4) + 1, entry msg & 15
const wchar_t* __stdcall GetErrorFormatString(unsigned int msg)
{
    wchar_t szExe[260];
    wchar_t szDrive[3];
    wchar_t szDir[256];
    wchar_t szFile[260];

    if (hmodUI == NULL) {
        GetModuleFileNameW(NULL, szExe, 260);
        _wsplitpath_s(szExe, szDrive, 3, szDir, 256, szFile, 260, NULL, 0);
        _wmakepath_s(szExe, 260, szDrive, szDir, NULL, NULL);
        errno_t err = wcsncat_s(szFile, 260, L"UI.DLL", 0xffffffff);
        if (err == 80 /* STRUNCATE */ ||
            VCUtil::LoadUILibrary((unsigned short*)szExe, (unsigned short*)szFile, 0, NULL, NULL, 0, NULL) < 0) {
            hmodUI = GetModuleHandleW(NULL);
            lcidUI = 0x409;
        }
    }
    HRSRC hrsrc = FindResourceW(hmodUI, MAKEINTRESOURCEW(((msg >> 4) + 1) & 0xffff), MAKEINTRESOURCEW(6));
    if (hrsrc) {
        const unsigned short* pw = (const unsigned short*)LoadResource(hmodUI, hrsrc);
        if (pw) {
            for (unsigned int i = msg & 0xf; i != 0; i--)
                pw += *pw + 1;
            if (*pw != 0)
                return (const wchar_t*)pw;      // (the resource is length-prefixed; the original returns it as is)
        }
    }
    return NULL;
}

// 0x0044d700 regs: edx=msg. Records msg as disabled unless it is listed in rgNoDisable
void __stdcall DisableWarning(unsigned int msg)
{
    for (unsigned int i = 0; i < cDisabled; i++)
        if (rgDisabled[i] == msg)
            return;
    for (unsigned int i = 0; i < sizeof(rgNoDisable); i += 4)
        if (msg == *(const unsigned int*)((const char*)rgNoDisable + i))
            return;
    rgDisabled[cDisabled++] = msg;
}

// 0x0044d750 regs: ecx=szFile eax=line ebx=type; msg and args on the stack (ret 8)
void __stdcall DisplayMessage(const wchar_t* szFile, unsigned int line, MSGTYPE type, unsigned int msg, char* args)
{
    PrintLogo();
    fflush(NULL);
    if (szFile == NULL) {
        line = 0;
        szFile = ToolName;
    }
    if (type != MSG_PLAIN) {
        if (line == 0)
            StdOutPrintf(L"%s :", szFile);
        else
            StdOutPrintf(L"%s(%u) :", szFile, line);
    }
    if (type == MSG_FATAL)
        StdOutPrintf(L" fatal error");
    else if (type == MSG_ERROR)
        StdOutPrintf(L" error");
    else if (type == MSG_WARNING)
        StdOutPrintf(L" warning");
    else if (type == MSG_PLAIN || type == MSG_NOTE)
        goto text;
    StdOutPrintf(L" LNK%04u:", msg);
text:
    const wchar_t* szFmt = GetErrorFormatString(msg);
    if (szFmt) {
        if (fStdOutConsole == false)
            vfwprintf(pfileStdOut, szFmt, (va_list)args);
        else
            _vcwprintf(szFmt, (va_list)args);
    }
    if (fStdOutConsole == false)
        fputwc(L'\n', pfileStdOut);
    else
        _putwch(L'\n');
    if (fStdOutConsole == false)
        fflush(pfileStdOut);
}

// 0x0044d880
void __cdecl Error(const wchar_t* szFile, unsigned int msg, ...)
{
    DisplayMessage(szFile, 0, MSG_ERROR, msg, (char*)(&msg + 1));
}

// 0x0044d8a0 regs: ecx=szFile; the rest on the stack
__declspec(noreturn) void __stdcall DisplayFatal(const wchar_t* szFile, unsigned int line, MSGTYPE type,
                                                 bool fDelete, unsigned int msg, char* args)
{
    if (!fErr) {
        fErr = true;
        DisplayMessage(szFile, line, MSG_FATAL, msg, args);
        if (fPdb != false)
            DBG_ClosePDB(NULL);
        if (fINCR != false && fDelete) {
            if (OutFilename != NULL)
                OutFilename = SzDup(OutFilename);
            FreeHeap();
        }
        OnExitCleanup();
        if (fDelete) {
            if (OutFilename != NULL && *OutFilename != 0)
                _wunlink((const wchar_t*)OutFilename);
            if (fINCR != false && szIncrDbFilename != NULL) {
                if (_waccess((const wchar_t*)szIncrDbFilename, 0) == 0)
                    _wunlink((const wchar_t*)szIncrDbFilename);
            }
        }
    }
    if (type == MSG_WARNING)
        Error(NULL, 0x4c2);
    exit(msg);
}

// 0x0044d990
__declspec(noreturn) void __cdecl Fatal(const wchar_t* szFile, unsigned int msg, ...)
{
    DisplayFatal(szFile, 0, MSG_FATAL, true, msg, (char*)(&msg + 1));
}

// 0x0044d9b0 regs: edx=line (the original reads it from a register; the varargs start right after msg)
__declspec(noreturn) void __cdecl FatalLine(const wchar_t* szFile, unsigned int msg, unsigned int line, ...)
{
    DisplayFatal(szFile, line, MSG_FATAL, true, msg, (char*)(&msg + 1));
}

// 0x0044d9d0
__declspec(noreturn) void __cdecl FatalNoDelete(const wchar_t* szFile, unsigned int msg, ...)
{
    if (!fErr) {
        fErr = true;
        DisplayMessage(szFile, 0, MSG_FATAL, msg, (char*)(&msg + 1));
        if (fPdb != false)
            DBG_ClosePDB(NULL);
        OnExitCleanup();
    }
    exit(msg);
}

// 0x0044da20
void __cdecl Message(unsigned int msg, ...)
{
    PrintLogo();
    fflush(NULL);
    const wchar_t* szFmt = GetErrorFormatString(msg);
    if (szFmt) {
        if (fStdOutConsole == false)
            vfwprintf(pfileStdOut, szFmt, (va_list)(&msg + 1));
        else
            _vcwprintf(szFmt, (va_list)(&msg + 1));
    }
    if (fStdOutConsole == false)
        fputwc(L'\n', pfileStdOut);
    else
        _putwch(L'\n');
    if (fStdOutConsole == false)
        fflush(pfileStdOut);
}

// 0x0044dac0 regs: eax=szFile
void __cdecl PostNote(const wchar_t* szFile, unsigned int msg, ...)
{
    PrintLogo();
    fflush(NULL);
    if (szFile == NULL)
        szFile = ToolName;
    StdOutPrintf(L"%s :", szFile);
    const wchar_t* szFmt = GetErrorFormatString(msg);
    if (szFmt) {
        if (fStdOutConsole == false)
            vfwprintf(pfileStdOut, szFmt, (va_list)(&msg + 1));
        else
            _vcwprintf(szFmt, (va_list)(&msg + 1));
    }
    if (fStdOutConsole == false)
        fputwc(L'\n', pfileStdOut);
    else
        _putwch(L'\n');
    if (fStdOutConsole == false)
        fflush(pfileStdOut);
}

// 0x0044db70 regs: ecx=szFile eax=line edi=msg edx=args
void __stdcall DisplayWarning(const wchar_t* szFile, unsigned int line, unsigned int msg, char* args)
{
    for (unsigned int i = 0; i < cDisabled; i++)
        if (rgDisabled[i] == msg)
            return;
    if (fWarningIsError && msg != 0x1080)
        DisplayFatal(szFile, line, MSG_WARNING, true, msg, args);
    DisplayMessage(szFile, line, MSG_WARNING, msg, args);
}

// 0x0044dbc0
void __cdecl Warning(const wchar_t* szFile, unsigned int msg, ...)
{
    DisplayWarning(szFile, 0, msg, (char*)(&msg + 1));
}

// 0x0044dbe0
void __cdecl WarningLine(const wchar_t* szFile, unsigned int msg, unsigned int line, ...)
{
    DisplayWarning(szFile, line, msg, (char*)(&msg + 1));
}
