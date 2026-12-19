// c2.dll loadui.obj (F:\SP\vctools\compiler\utc\src\...\loadui.c): finds and loads the localized message DLL
// clui.dll. LoadUILibrary looks for <dir>\<lcid>\clui.dll for the user's UI language, its primary-language
// neutral variant and 0x409, accepting a language only when the console code page can show it, then falls back to
// any numbered subdirectory; LoadCLUI starts in the directory of the host executable, then LoadSearchPath walks
// %PATH%. First draft; status in loadui.md.
#define NOGDI           // wingdi.h CC_* macros clash with il.h enum CC
#include <windows.h>       // before c2.h: modules.h and types.h skip what windows.h declares (#ifndef _WINDOWS_)
#include "c2.h"
#include <wchar.h>
#include <stdlib.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\Common\\loadui.c"

#define LOADUI_FAIL ((long)0x80004005)
#define UI_MAXPATH  0x104

// 10b01000
long __fastcall LoadUILibrary(const wchar_t* dir, HINSTANCE* phInst, wchar_t* outPath)
{
    wchar_t path[UI_MAXPATH];
    wchar_t num[10];
    wchar_t cp[12];
    WIN32_FIND_DATAW fd;
    long hr = LOADUI_FAIL;
    unsigned langs[3];
    unsigned i, j, lang;
    int base;
    HANDLE hf;

    path[0] = 0;
    memset(path, 0, 0x206);
    if (*dir == 0)
        return 0x80070057;
    if (phInst != 0)
        *phInst = 0;
    wcsncpy_s(path, UI_MAXPATH, dir, _TRUNCATE);
    if (path[wcslen(path) - 1] != L'\\')
        wcsncat_s(path, UI_MAXPATH, L"\\", _TRUNCATE);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
        return hr;
    base = wcslen(path) < 0x103 ? (int)wcslen(path) : 0x103;

    langs[0] = GetUserDefaultUILanguage();
    langs[1] = (langs[0] & 0x3ff) | 0x400;
    langs[2] = 0x409;
    for (i = 0; i < 3; i++) {
        for (j = 0; (int)j < (int)i; j++) {
            if (langs[j] == langs[i])
                break;
        }
        if ((int)j < (int)i)
            continue;                               // already tried
        lang = langs[i];
        path[base - 1] = 0;
        _itow_s(lang, num, 10, 10);
        wcsncat_s(path, UI_MAXPATH, num, _TRUNCATE);
        wcsncat_s(path, UI_MAXPATH, L"\\", _TRUNCATE);
        wcsncat_s(path, UI_MAXPATH, L"clui.dll", _TRUNCATE);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            UINT console = GetConsoleOutputCP();
            unsigned short prim = (unsigned short)(lang & 0x3ff);
            if (lang == 0x409) {
                hr = 0;
                goto load;
            }
            if (prim != 1 && prim != 0xd) {         // not Arabic / Hebrew
                UINT oem, ansi;
                GetLocaleInfoW((unsigned short)lang, LOCALE_IDEFAULTCODEPAGE, cp, 12);
                oem = _wtoi(cp);
                GetLocaleInfoW((unsigned short)lang, LOCALE_IDEFAULTANSICODEPAGE, cp, 12);
                ansi = _wtoi(cp);
                if (console == CP_UTF8 || console == oem || console == ansi) {
                    hr = 0;
                    goto load;
                }
            }
        }
    }
    path[base - 1] = 0;
    wcsncat_s(path, UI_MAXPATH, L"*.*", _TRUNCATE);
    hf = FindFirstFileW(path, &fd);
    base = wcslen(path) < 0x103 ? (int)wcslen(path) : 0x103;
    if (hf != INVALID_HANDLE_VALUE) {
        while (FindNextFileW(hf, &fd)) {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0) {
                path[base - 3] = 0;                 // chop the "*.*"
                wcsncat_s(path, UI_MAXPATH, fd.cFileName, _TRUNCATE);
                wcsncat_s(path, UI_MAXPATH, L"\\", _TRUNCATE);
                wcsncat_s(path, UI_MAXPATH, L"clui.dll", _TRUNCATE);
                if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
                    _wtol(fd.cFileName);
                    hr = 0;
                    break;
                }
            }
        }
        FindClose(hf);
        if (hr >= 0) {
load:
            if (phInst != 0) {
                HMODULE h = LoadLibraryExW(path, 0, LOAD_LIBRARY_AS_DATAFILE);
                *phInst = h;
                hr = h != 0 ? 0 : LOADUI_FAIL;
            }
            if (outPath != 0)
                wcscpy_s(outPath, UI_MAXPATH, path);
        }
    }
    return hr;
}

// 10b01530 regs: outPath ebx: try every directory in %PATH%
void* __fastcall LoadSearchPath(int unused1, int unused2, wchar_t* outPath)
{
    wchar_t* env = 0;
    HINSTANCE h = 0;
    wchar_t dir[UI_MAXPATH];
    wchar_t* p;

    _wdupenv_s(&env, 0, L"PATH");
    if (env != 0 && *env != 0) {
        p = env;
        for (;;) {
            wchar_t c;
            int n;
            wchar_t* d;
            while ((c = *p) == L' ' || c == L';')
                p++;
            if (c == 0)
                break;
            n = 0;
            d = dir;
            do {
                if (c == L';' || ++n >= 0x104)
                    break;
                p++;
                *d++ = c;
                c = *p;
            } while (c != 0);
            *d = 0;
            if (n != 0 && n < UI_MAXPATH) {
                LoadUILibrary(dir, &h, outPath);   // (unused1/unused2 keep outPath off ecx/edx)
                if (h != 0)
                    break;
            }
            if (*p == 0)
                break;
        }
    }
    free(env);
    return h;
}

// 10b01610: look next to the host executable first
void* __fastcall LoadCLUI(int unused1, int unused2)    // @LoadCLUI@8: ecx, edx unused; returns the handle
{
    wchar_t exe[UI_MAXPATH + 2];
    wchar_t found[UI_MAXPATH];
    HINSTANCE h;
    wchar_t* p;
    int n;

    GetModuleFileNameW(GetModuleHandleW(0), exe, UI_MAXPATH);
    n = wcslen(exe) < 0x103 ? (int)wcslen(exe) : 0x103;
    p = &exe[n];
    while (*p != L'\\' && p != exe)
        p--;
    *p = 0;
    LoadUILibrary(exe, &h, found);
    if (h == 0)
        return LoadSearchPath(0, 0, found);
    return h;
}
