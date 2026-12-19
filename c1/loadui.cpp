// loadui.obj: finding and loading the localized message DLL (clui.dll): LoadUILibrary looks in
// <dir>\<LCID>\clui.dll for the user's UI language, then the primary language, then 1033, then any subdirectory;
// LoadSearchPath tries every directory on PATH; LoadCLUI starts from the directory of the running module.
// c1.dll 0x10a52e50-0x10a53530, 3 rows. Status: src/c1/loadui.md.
#include "c1.h"
#include <wchar.h>

#define C1_FILE "loadui.c"

/* local declarations: to merge into the shared headers */

long __fastcall LoadUILibrary(unsigned short*, unsigned short*, unsigned long, HINSTANCE__**, unsigned short*,
                              unsigned int, unsigned long*);
HINSTANCE__* __fastcall LoadSearchPath(unsigned short* szOut, unsigned int);
HINSTANCE__* __fastcall LoadCLUI(unsigned short*, unsigned int);

#define E_FAIL_HR ((long)0x80004005)

// @ 0x10a52e50
// regs: dir in ecx, phmod in edx, szOut on the stack; the other four parameters are dead (folded away by LTCG)
// The mangled name types the parameters (WCHAR*, WCHAR*, ulong, HINSTANCE**, WCHAR*, uint, ulong*); the code uses
// the 2nd as the HMODULE out and the 3rd as the buffer for the DLL's path.
long __fastcall LoadUILibrary(unsigned short* dir, unsigned short* phmod, unsigned long szOut, HINSTANCE__** unused4,
                              unsigned short* unused5, unsigned int unused6, unsigned long* unused7)
{
    wchar_t path[0x104 + 1];
    long hr = E_FAIL_HR;
    path[0] = L'\0';
    memset(path + 1, 0, 0x206);
    if (*dir == 0)
        return hr;
    if (phmod != 0) {
        phmod[0] = 0;
        phmod[1] = 0;
    }
    wcsncpy_s(path, 0x104, (wchar_t*)dir, (size_t)-1);
    if (path[wcslen(path) - 1] != L'\\')
        wcsncat_s(path, 0x104, L"\\", (size_t)-1);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
        return hr;
    int cchBase = wcslen(path) < 0x103 ? (int)wcslen(path) : 0x103;
    LANGID lang = GetUserDefaultUILanguage();
    unsigned int langs[3];
    langs[0] = lang;
    langs[1] = (lang & 0x3ff) | 0x400;
    langs[2] = 0x409;
    for (unsigned int i = 0; i < 3; i++) {
        int j;
        for (j = 0; j < (int)i; j++) {
            if (langs[j] == langs[i])
                break;
        }
        if (j < (int)i)
            continue;                                // already tried
        unsigned int l = langs[i];
        wchar_t num[7];
        path[cchBase] = L'\0';
        _itow_s(l, num, 10, 10);
        wcsncat_s(path, 0x104, num, (size_t)-1);
        wcsncat_s(path, 0x104, L"\\", (size_t)-1);
        wcsncat_s(path, 0x104, L"clui.dll", (size_t)-1);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            UINT cp = GetConsoleOutputCP();
            if (l == 0x409)
                goto found;
            unsigned short primary = (unsigned short)l & 0x3ff;
            if (primary != 1 && primary != 0xd) {    // not Arabic or Hebrew
                WCHAR buf[12];
                GetLocaleInfoW(l & 0xffff, LOCALE_IDEFAULTCODEPAGE, buf, 12);
                UINT oem = _wtoi(buf);
                GetLocaleInfoW(l & 0xffff, LOCALE_IDEFAULTANSICODEPAGE, buf, 12);
                UINT ansi = _wtoi(buf);
                if (cp == 65001 || cp == oem || cp == ansi)
                    goto found;
            }
        }
    }
    // nothing for our languages: take any subdirectory that has a clui.dll
    {
        _WIN32_FIND_DATAW fd;
        path[cchBase] = L'\0';
        wcsncat_s(path, 0x104, L"*.*", (size_t)-1);
        HANDLE h = FindFirstFileW(path, &fd);
        int len = wcslen(path) < 0x103 ? (int)wcslen(path) : 0x103;
        if (h == INVALID_HANDLE_VALUE)
            return hr;
        while (FindNextFileW(h, &fd)) {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
                continue;
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
                continue;
            path[len - 3] = L'\0';
            wcsncat_s(path, 0x104, fd.cFileName, (size_t)-1);
            wcsncat_s(path, 0x104, L"\\", (size_t)-1);
            wcsncat_s(path, 0x104, L"clui.dll", (size_t)-1);
            if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
                _wtol(fd.cFileName);
                hr = 0;
                break;
            }
        }
        FindClose(h);
        if (hr < 0)
            return hr;
    }
found:
    hr = 0;
    if (phmod != 0) {
        HMODULE hm = LoadLibraryExW(path, 0, LOAD_LIBRARY_AS_DATAFILE);
        *(HMODULE*)phmod = hm;
        hr = hm != 0 ? 0 : E_FAIL_HR;
    }
    if (szOut != 0)
        wcscpy_s((wchar_t*)szOut, 0x104, path);
    return hr;
}

// @ 0x10a53380
// regs: szOut in ebx. Tries each directory of %PATH%
HINSTANCE__* __fastcall LoadSearchPath(unsigned short* szOut, unsigned int unused)
{
    wchar_t dir[0x106];
    wchar_t* env = 0;
    HINSTANCE__* hinst = 0;
    _wdupenv_s(&env, 0, L"PATH");
    wchar_t* p = env;
    if (p != 0 && *p != L'\0') {
        for (;;) {
            while (*p == L' ' || *p == L';')
                p++;
            wchar_t c = *p;
            if (c == L'\0')
                break;
            int n = 0;
            wchar_t* q = dir;
            do {
                if (c == L';' || ++n > 0x103)
                    break;
                p++;
                *q++ = c;
                c = *p;
            } while (c != L'\0');
            *q = L'\0';
            if (n != 0 && n < 0x104) {
                LoadUILibrary((unsigned short*)dir, (unsigned short*)&hinst, (unsigned long)szOut, 0, 0, 0, 0);
                if (hinst != 0)
                    break;
            }
            if (*p == L'\0')
                break;
        }
    }
    free(env);
    return hinst;
}

// @ 0x10a53460
// Loads clui.dll starting from the directory the running module lives in
HINSTANCE__* __fastcall LoadCLUI(unsigned short* unused1, unsigned int unused2)
{
    wchar_t dir[0x104];
    wchar_t out[0x104];
    HINSTANCE__* hinst = 0;
    GetModuleFileNameW(GetModuleHandleW(0), dir, 0x104);
    int n = wcslen(dir) < 0x103 ? (int)wcslen(dir) : 0x103;
    wchar_t* q = &dir[n];
    while (*q != L'\\' && q != dir)
        q--;
    *q = L'\0';
    LoadUILibrary((unsigned short*)dir, (unsigned short*)&hinst, (unsigned long)out, 0, 0, 0, 0);
    if (hinst == 0)
        LoadSearchPath((unsigned short*)out, 0);
    return hinst;
}
