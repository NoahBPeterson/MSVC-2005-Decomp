// cl.exe dos.obj (F:\SP\vctools\compiler\cl\tn386\releaseX86\dos.obj): running a compiler pass (DLL or exe)
#define WIN32_LEAN_AND_MEAN     // winioctl.h has an enumerator named Unknown (cl.h declares the flag list)
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <io.h>
#include <process.h>
#include <wchar.h>
#include <windows.h>

#include "cl.h"

int in_pass;                        // 0x41a008; not static: its stores must count as possible aliases of pi->invoke
static passinfo_s* cur_pass;        // 0x41a00c
static int ctrl_c;                  // 0x41a010

void ShutDownDLL(passinfo_s* pi)
{
    if (pi->hmod) {
        FreeLibrary(pi->hmod);
        pi->hmod = 0;
        pi->invoke = 0;
        pi->abort = 0;
    }
}

int FallThroughFilter(unsigned long code, passinfo_s* pi, int* status)
{
    if (code != EXCEPTION_BREAKPOINT)
        *status = 4;
    return EXCEPTION_CONTINUE_SEARCH;
}

int ExecuteCleanupPass(passinfo_s* pi, const wchar_t* dll)
{
    HMODULE h = GetModuleHandleW(dll);
    if (h) {
        CloseTypeServerPDB_t f = (CloseTypeServerPDB_t)GetProcAddress(h, "_CloseTypeServerPDB@0");
        if (!f)
            cmderr(0x1f67, L"_CloseTypeServerPDB@0", dll);
        pi->cleanup = f;
        f();
    }
    return 0;
}

// near miss: aligned 15 (was 54: `in_pass` is not static, so its store before the call kills the cached pi->invoke;
// the original then re-reads [pi+0x14] at each test and at the call, argc gets ecx and the constant 1 is built in eax).
// Left: ours spills argv to its home and, on the __except path, resets the try level and reloads edi / re-zeroes ebx
// (3 instructions); the original's handler falls straight into the shared spawn code with edi and ebx assumed intact.
// Tried: the spawn duplicated inside the handler (51), the whole success path inside the __try (35), a `failed` flag
// tested after the __try (221), duplicating the handler's spawn instead of `goto spawn` (120 / 90).
int execute(driver_phases phase, passinfo_s* pi, const wchar_t* path, const wchar_t* envvar, wchar_t** argv)
{
    int status = 0;
    wchar_t* args[2];

    switch (phase) {
    case PHASE_0:
        if (envvar) {
            size_t len = 4;
            int i;
            if (!(pi->flags & 4)) {
                for (i = 1; argv[i]; i++)
                    len += wcslen(argv[i]) + 1;
            }
            wchar_t* buf = (wchar_t*)xnew(len * sizeof(wchar_t));
            wchar_t* p = buf;
            *p = 0;
            if (!(pi->flags & 4)) {
                for (i = 1; argv[i]; i++) {
                    p = append(p, len - (p - buf), argv[i]);
                    *p++ = L' ';
                }
            }
            *p = 0;
            if (_wputenv_s(envvar, buf))
                cmderr(0x1f5d, path);
            xfree(buf);
            if (!(pi->flags & 4)) {
                args[0] = argv[0];
                args[1] = 0;
                argv = args;
            }
        }
        break;
    case PHASE_1:
    case PHASE_2:
    case PHASE_3:
        break;
    default:
        cmderr(0);
    }

    _flushall();
    errno = 0;
    ctrl_c = 0;
    cur_pass = pi;
    if (pi->id == L'U' || pi->id == L'V') {
        ExecuteCleanupPass(pi, path);
    } else if (pi->flags & 4) {
        if (!pi->invoke) {
            HMODULE h = LoadLibraryW(path);
            if (h) {
                InvokeCompilerPass_t inv = (InvokeCompilerPass_t)GetProcAddress(h, "_InvokeCompilerPassW@16");
                AbortCompilerPass_t ab = (AbortCompilerPass_t)GetProcAddress(h, "_AbortCompilerPass@4");
                if (inv && ab) {
                    pi->hmod = h;
                    pi->invoke = inv;
                    pi->abort = ab;
                } else {
                    if (!inv)
                        cmderr(0x1f67, L"_InvokeCompilerPassW@16", path);
                    if (!ab)
                        cmderr(0x1f67, L"_AbortCompilerPass@4", path);
                    FreeLibrary(h);
                }
            }
            if (!pi->invoke)
                cmderr(0x1f5b, path);
        }
        int argc = 0;
        wchar_t** a = argv;
        while (*a) { a++; argc++; }
        in_pass = 1;
        __try {
            status = pi->invoke(argc, argv, (pi->flags >> 3) & 1, &hUIModule);
        } __except (FallThroughFilter(GetExceptionCode(), pi, &status)) {
            goto spawn;
        }
        in_pass = 0;
        if (status)
            ShutDownDLL(pi);
    } else {
    spawn:
        in_pass = 1;
        status = _wspawnvp(_P_WAIT, path, argv);
        in_pass = 0;
    }
    if (ctrl_c || (status & 0xff00) == 0x8000 || (status & 0xff) == 0x80)
        done(4);
    if (status == 0xf101) {
        if (EncEventName) {
            HANDLE h = OpenEventW(EVENT_MODIFY_STATE, FALSE, EncEventName);
            if (h) {
                SetEvent(h);
                CloseHandle(h);
            }
        }
        done(6);
    }
    if (status < 0 && errno)
        cmderr(0x1f5b, path);
    if (status) {
        if (status == 0x20d)
            cmderr(0x1f5e, path);
        status = status != 0xf102 ? 2 : 8;
    }
    if (envvar)
        _wputenv_s(envvar, L"");
    return status;
}

// @ 0x409276
static BOOL WINAPI ctrl_handler(DWORD type)
{
    ctrl_c = 1;
    if (!in_pass) {
        SetConsoleCtrlHandler(0, TRUE);
        done(4);
    }
    if (cur_pass->flags & 4)
        cur_pass->abort(2);
    return TRUE;
}

void OS_init()
{
    SetConsoleCtrlHandler(ctrl_handler, TRUE);
}

void redirect()
{
    if (RedirStderr)
        _dup2(1, 2);
}

int screen_length()
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE h = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE)
        return 25;
    BOOL ok = GetConsoleScreenBufferInfo(h, &info);
    CloseHandle(h);
    if (!ok)
        return 25;
    int n = info.srWindow.Bottom - info.srWindow.Top + 1;
    if (n > 0)
        return n;
    return 1;
}
