// output.obj (link.exe 0x485e70-0x4861b6): the /INFO-file and stdout streams. Status: output.md.
#include "link.h"

// A console handle: output goes through the console (_cputws/_putwch), not the CRT stream. Inlined at both uses.
static __forceinline bool FIsConsole(FILE* pf)
{
    HANDLE h = (HANDLE)_get_osfhandle(_fileno(pf));
    DWORD mode;
    return (GetFileType(h) & ~FILE_TYPE_REMOTE) == FILE_TYPE_CHAR && GetConsoleMode(h, &mode);
}

// 0x00485e70
bool FIsRunningUnderIDE(void)
{
    wchar_t* sz = NULL;
    _wdupenv_s(&sz, NULL, L"VS_UNICODE_OUTPUT");
    if (sz == NULL)
        return false;
    intptr_t h = (intptr_t)_wtoi64(sz);
    int fd = _open_osfhandle(h, _O_U16TEXT | _O_WRONLY);
    if (fd != -1) {
        pfileIDE = _wfdopen(fd, L"wt");
        return true;
    }
    free(sz);
    return false;
}

// 0x00485ee0
int InfoClose(void)
{
    if (InfoStream == NULL)
        return 0;
    if (InfoStream == stdout)
        return 0;
    int r = fclose(InfoStream);
    InfoStream = NULL;
    return r;
}

// 0x00485f20 regs: none (the argument is unused; the file is szInfoFilename)
void InfoOpen(const wchar_t* szFile)
{
    void* pvOld;
    BOOL fRedirected = FALSE;
    const wchar_t* szName = szInfoFilename;
    if (pfnWow64DisableWow64FsRedirection)
        fRedirected = pfnWow64DisableWow64FsRedirection(&pvOld);
    InfoStream = _wfsopen(szName, L"wt", _SH_DENYWR);
    if (fRedirected)
        pfnWow64RevertWow64FsRedirection(pvOld);
    if (InfoStream == NULL)
        Fatal(NULL, 0x450, szName);
    if (FIsConsole(InfoStream))
        InfoClose();
}

// 0x00485ff0
int __cdecl InfoPrintf(const wchar_t* szFmt, ...)
{
    FILE* pf = InfoStream;
    va_list va;
    va_start(va, szFmt);
    if (pf == NULL)
        return _vcwprintf(szFmt, va);
    return vfwprintf(pf, szFmt, va);
}

// 0x00486020 regs: ecx
int InfoPutc(wchar_t ch)
{
    if (InfoStream == NULL)
        return _putwch(ch);
    return fputwc(ch, InfoStream);
}

// 0x00486050 regs: ecx
int InfoPuts(const wchar_t* sz)
{
    if (InfoStream == NULL)
        return _cputws(sz);
    return fputws(sz, InfoStream);
}

// 0x00486070
void OutputInit(void)
{
    if (FIsConsole(stdout)) {
        fStdOutConsole = true;
        return;
    }
    if (FIsRunningUnderIDE()) {
        pfileStdOut = pfileIDE;
        InfoStream = pfileIDE;
        return;
    }
    pfileStdOut = stdout;
    InfoStream = stdout;
}

// 0x00486100
int StdOutFlush(void)
{
    if (fStdOutConsole)
        return 0;
    return fflush(pfileStdOut);
}

// 0x00486120
int __cdecl StdOutPrintf(const wchar_t* szFmt, ...)
{
    va_list va;
    va_start(va, szFmt);
    FILE* pf = pfileStdOut;
    if (fStdOutConsole)
        return _vcwprintf(szFmt, va);
    return vfwprintf(pf, szFmt, va);
}

// 0x00486160 regs: none (every caller passes L'\n', which LTCG propagated)
int StdOutPutc(wchar_t ch)
{
    if (fStdOutConsole)
        return _putwch(ch);
    return fputwc(ch, pfileStdOut);
}

// 0x00486190 regs: eax
int StdOutPuts(const wchar_t* sz)
{
    if (fStdOutConsole)
        return _cputws(sz);
    return fputws(sz, pfileStdOut);
}
