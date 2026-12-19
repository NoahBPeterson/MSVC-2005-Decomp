// cl.exe loadui.obj (F:\SP\vctools\compiler\cl\tn386\releaseX86\loadui.obj): locate and load the localized clui.dll
#define WIN32_LEAN_AND_MEAN     // winioctl.h has an enumerator named Unknown (cl.h declares the flag list)
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include "cl.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))

long LoadUILibrary(wchar_t* dir, wchar_t* name, unsigned long flags, HINSTANCE__** phinst, wchar_t* path,
                   unsigned cchPath, unsigned long* plang)
{
    wchar_t buf[0x400] = {0};
    unsigned long lang = (unsigned long)-1;
    long hr = E_FAIL;
    if (!*dir || !*name)
        return E_INVALIDARG;
    if (phinst)
        *phinst = 0;
    wcsncpy_s(buf, 0x400, dir, _TRUNCATE);
    if (buf[wcslen(buf) - 1] != L'\\')
        wcsncat_s(buf, 0x400, L"\\", _TRUNCATE);
    if (GetFileAttributesW(buf) == INVALID_FILE_ATTRIBUTES)
        return E_FAIL;
    size_t len = MIN(wcslen(buf), 0x400 - 1);

    LCID langs[3];
    langs[0] = GetUserDefaultUILanguage();
    langs[1] = MAKELCID(MAKELANGID(PRIMARYLANGID(langs[0]), SUBLANG_DEFAULT), (WORD)((langs[0] >> 16) & 0xf));
    langs[2] = 0x409;
    for (int i = 0; i < sizeof(langs) / sizeof(langs[0]); i++) {
        int j;
        for (j = 0; j < i; j++)
            if (langs[j] == langs[i])
                break;
        if (j < i)
            continue;
        buf[len] = 0;
        wchar_t num[10];
        _itow_s(langs[i], num, 10, 10);
        wcsncat_s(buf, 0x400, num, _TRUNCATE);
        wcsncat_s(buf, 0x400, L"\\", _TRUNCATE);
        wcsncat_s(buf, 0x400, name, _TRUNCATE);
        if (GetFileAttributesW(buf) == INVALID_FILE_ATTRIBUTES)
            continue;
        UINT cp = GetConsoleOutputCP();
        if (langs[i] == 0x409)
            goto found;
        LANGID lid = LANGIDFROMLCID(langs[i]);
        if (PRIMARYLANGID(lid) == LANG_ARABIC || PRIMARYLANGID(lid) == LANG_HEBREW)
            continue;
        {
            wchar_t sz[12];
            LCID lcid = MAKELCID(lid, SORT_DEFAULT);
            GetLocaleInfoW(lcid, LOCALE_IDEFAULTCODEPAGE, sz, 12);
            UINT oemcp = _wtoi(sz);
            GetLocaleInfoW(lcid, LOCALE_IDEFAULTANSICODEPAGE, sz, 12);
            UINT ansicp = _wtoi(sz);
            if (cp == CP_UTF8 || cp == oemcp || cp == ansicp)
                goto found;
        }
        continue;
    found:
        lang = langs[i];
        hr = S_OK;
        goto done;
    }

    {
        buf[len] = 0;
        wcsncat_s(buf, 0x400, L"*.*", _TRUNCATE);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(buf, &fd);
        size_t n = MIN(wcslen(buf), 0x400 - 1);
        if (h != INVALID_HANDLE_VALUE) {
        while (FindNextFileW(h, &fd)) {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !wcscmp(fd.cFileName, L".")
                || !wcscmp(fd.cFileName, L".."))
                continue;
            buf[n - 3] = 0;
            wcsncat_s(buf, 0x400, fd.cFileName, _TRUNCATE);
            wcsncat_s(buf, 0x400, L"\\", _TRUNCATE);
            wcsncat_s(buf, 0x400, name, _TRUNCATE);
            if (GetFileAttributesW(buf) != INVALID_FILE_ATTRIBUTES) {
                lang = _wtol(fd.cFileName);
                hr = S_OK;
                break;
            }
        }
        FindClose(h);
        if (hr >= 0) goto done;
        }
        return hr;
    }
done:
    if (plang)
        *plang = lang;
    if (phinst) {
        *phinst = LoadLibraryExW(buf, 0, flags);
        hr = *phinst ? S_OK : E_FAIL;
    }
    if (path)
        wcscpy_s(path, cchPath, buf);
    return hr;
}

HINSTANCE__* LoadSearchPath(wchar_t* path, unsigned cchPath)
{
    wchar_t* env = 0;
    HINSTANCE__* h = 0;
    wchar_t dir[0x400];
    _wdupenv_s(&env, 0, L"PATH");
    wchar_t* p = env;
    if (p) {
        while (*p) {
            while (*p == L' ' || *p == L';')
                p++;
            if (!*p)
                break;
            int n = 0;
            wchar_t* d = dir;
            while (*p && *p != L';' && ++n < 0x400)
                *d++ = *p++;
            *d = 0;
            if (n && n < 0x400) {
                LoadUILibrary(dir, L"clui.dll", LOAD_LIBRARY_AS_DATAFILE, &h, path, cchPath, 0);
                if (h)
                    break;
            }
        }
    }
    free(env);
    return h;
}

HINSTANCE__* LoadCLUI(wchar_t* path, unsigned cchPath)
{
    wchar_t dir[0x400];
    wchar_t found[0x400];
    DWORD n = 0x400;
    GetModuleFileNameW(GetModuleHandleW(0), dir, n);
    wchar_t* p = &dir[MIN(wcslen(dir), n - 1) - 1];
    while (*p != L'\\' && p != dir)
        p--;
    *p = 0;
    HINSTANCE__* h;
    LoadUILibrary(dir, L"clui.dll", LOAD_LIBRARY_AS_DATAFILE, &h, found, n, 0);
    if (h || (h = LoadSearchPath(found, n)) != 0) {
        if (path)
            wcscpy_s(path, cchPath, found);
    }
    return h;
}
