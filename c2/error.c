// c2.dll error.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\error.obj, source utc\src\Common\error.c):
// error/warning reporting, the user warning-level table (#pragma warning), and the wide-char printf-alike
// (do_format) behind every diagnostic.  Functions in address order; see work/fleet/error.md (src/c2/error.md)
// for what still differs from the original (this probe: probe_error.c for the callers whose arguments decide a
// callee's convention).
#define NOGDI           // wingdi.h CC_* macros clash with il.h enum CC
#include <windows.h>       // before c2.h: modules.h and types.h skip what windows.h declares (#ifndef _WINDOWS_)
#include "c2.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

/* ---- c2.h "error.obj" block ---- */

/* ---- other modules' functions and driver globals (c2.h "other modules") ---- */

/* MODULE overlay: the #pragma warning table is at MODULE+0x330, 4 bytes per entry (code, level); 0x39 entries */

#define MOD_WARNTAB(m) ((WARNENT*)((char*)(m) + 0x330))
/* MODULE.flags44c: MODFLAG_WLEVEL 0x700, MODFLAG_WALL 0x800, MODFLAG_WX 0x1000 (il.h) */

#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\Common\\error.c"
#define MSG_BUFSIZE 0x121e

// zero displacement: lets MASM emit the original's 6-byte `lea ebx,[ebx+0]` alignment nop
static int c2_nopdisp = 0;

// compiler helpers called from naked bodies (not declared in the headers we include)
extern void __cdecl __aulldvrm(void);
extern void __cdecl __security_check_cookie(void);

// The %s/%S body of do_format: copy `s` at `out` (room to `end` left), overflow is an ICE.  (2be is the
// original's line.)
__forceinline static wchar_t* AppendString(wchar_t* out, wchar_t* end, wchar_t* s)
{
    if (s != 0 && *s != 0) {
        wchar_t* e = out + wcslen(s);
        if (e >= end) {
            Nerrors++;
            *out = 0;
            fatal(1, ICE_FILE, 0x2be);
        }
        wcscpy_s(out, (size_t)(end - out), s);
        out = e;
    }
    return out;
}

// This module's GetWarnLevel loop for callers: c2 has the out-of-line GetWarnLevel for WillEmitWarning and
// warning_helper, and nothing else here calls it; kept as a static copy for callers to inline instead.
__forceinline static int GetWarnLevelInl(int code)
{
    unsigned n = LastWarnEntry;
    WARNENT* tab = MOD_WARNTAB(Module);
    unsigned i;
    if (n != 0) {
        for (i = 0; i < n; i++)
            if (tab[i].code == code)
                return tab[i].level;
    }
    return 0;
}

// 10b016e0 (123 bytes)  regs: out esi.  Reads VS_UNICODE_OUTPUT into *out when the variable is set.
int __fastcall IsRunningUnderIDE(void* out)
{
    wchar_t buf[64];
    if (GetEnvironmentVariableW(L"VS_UNICODE_OUTPUT", 0, 0) != 0) {
        GetEnvironmentVariableW(L"VS_UNICODE_OUTPUT", buf, 64);
        *(int*)out = _wtoi(buf);
        return 1;
    }
    return 0;
}

// 10b01760 (74 bytes)
void __cdecl error(int code, ...)
{
    preload_msgs();
    message(2000, code, get_msg(code, code + 2000), 0, (char*)(&code + 1));
    Nerrors = Nerrors + 1;
    if (Nerrors > 100)
        fatal(3, 100);
}

// 10b017b0 (51 bytes)
void __cdecl fatal_sz(int code, ...)
{
    preload_msgs();
    message(1000, code, get_msg(code, code + 1000), 1, (char*)(&code + 1));
    ExitP2(0);
}

// 10b017f0 (69 bytes)
__declspec(noreturn) void __cdecl fatal(int code, ...)
{
    preload_msgs();
    message(1000, code, get_msg(code, code + 1000), 0, (char*)(&code + 1));
    Nerrors++;
    exit(Nerrors);
}

// 10b01840 (47 bytes)
void __cdecl fatalnoexit(int code, ...)
{
    preload_msgs();
    message(1001, code, get_msg(code, code + 1000), 0, (char*)(&code + 1));
}

// 10b01870 (143 bytes)  regs: code eax (level of the warning in the user table is GetWarnLevel(code))
#pragma inline_depth(0)
int __fastcall WillEmitWarning(unsigned code, int level)
{
    unsigned lv = GetWarnLevel(code);
    switch (lv) {
    case 5: case 0xe:
        return 1;
    case 0xd:
        return 0;
    case 1: case 2: case 3: case 4:
        level = lv;
        /* fall through */
    case 0:
        if (lv == 0 && (Module->flags44c & MODFLAG_WALL))
            return 1;
        break;
    default:
        Nerrors++; fatal(1, ICE_FILE, 0xa9);
    }
    if (((Module->flags44c >> 8) & 7) < (unsigned)level)
        return 0;
    return level != 6;
}
#pragma inline_depth()

// 10b01900 (62 bytes)  regs: code ebx.  Binary search of the sorted _UTC_KNOWN_WARNINGS (57 entries).
int __cdecl is_known_warning(int code)
{
    int lo = 0, hi = 0x38;
    do {
        int mid = (hi + lo) / 2;
        if (code < UTC_KNOWN_WARNINGS[mid])
            hi = mid - 1;
        else if (code > UTC_KNOWN_WARNINGS[mid])
            lo = mid + 1;
        else
            return 1;
    } while (hi >= lo);
    return 0;
}

// switch tables for warning_helper (stored inline at the end of the original function)
#pragma section(".text$wrh", read, execute)
#pragma code_seg(".text$wrh")
extern unsigned c2_wrh_jt[6];
extern unsigned char c2_wrh_idx[15];

// 10b01940 (355 bytes)  regs: level ecx, code eax
__declspec(noinline) void __cdecl warning_helper(unsigned level, int code, int sz, char* args)
{
    MODULE* module;
    unsigned lv;
    unsigned flags;
    if (NoCodeGenPass)
        return;
    lv = GetWarnLevel(code);
    module = Module;
    switch (lv) {
    case 5:
        ResetUserWarningLevel(0xd, code);
        goto check_level;
    case 1: case 2: case 3: case 4:
        level = lv;
        /* fall through */
    case 0:
        flags = module->flags44c;
        if (lv == 0 && (flags & MODFLAG_WALL))
            goto emit;
check_level:
        flags = module->flags44c;
        if (((flags >> 8) & 7) < level)
            return;
        if (level == 6)
            return;
emit:
        flags = module->flags44c;
        if ((flags & MODFLAG_WX) && !Nerrors)
            error(0xdc, !Ltcg || Fcvtcil ? L"object" : L"executable");
        preload_msgs();
        message(4000, code, get_msg(code, code + 4000), sz, args);
        break;
    case 0xd:
        break;
    case 0xe:
        preload_msgs();
        message(2000, code, get_msg(code, code + 2000), sz, args);
        if (Nerrors == 0)
            Nerrors = 1;
        break;
    default:
        Nerrors++; fatal(1, ICE_FILE, 0x111);
    }
}

// 10b01ab0 (21 bytes)  regs: level ecx (4), code stack
void __cdecl warning(unsigned level, int code, ...)
{
    warning_helper(level, code, 0, (char*)&code + 4);
}

// 10b01ad0 (21 bytes)  regs: level ecx (4), code stack
void __cdecl warning_sz(unsigned level, int code, ...)
{
    warning_helper(level, code, 1, (char*)&code + 4);
}

// 10b01af0 (200 bytes)  regs: level ax, code stack.  #pragma warning: set the user level for `code`.
void __fastcall SetUserWarningLevel(short level, short code)
{
    MODULE* m = Module;
    WARNENT* tab;
    unsigned n;
    unsigned i;
    if (FromInlining)
        m = ModuleOfInliner;
    tab = MOD_WARNTAB(m);
    n = LastWarnEntry;
    if (code < 700)
        code += 700;
    for (i = 0; i < n; i++)
        if (tab[i].code == code)
            break;
    if (i < n) {
        if (!FromInlining)
            tab[i].level = level;
        else
            tab[i].level = MergeInlineeWarning(level, tab[i].level);
        return;
    }
    if (n >= 0x39) {
        Nerrors++; fatal(1, ICE_FILE, 0x151);
    }
    tab[n].code = code;
    if (FromInlining)
        level = MergeInlineeWarning(level, 0);
    tab[n].level = level;
    LastWarnEntry = n + 1;
}

// 10b01bc0 (243 bytes)  regs: level ax, other si.  Combine the inlinee's warning state with the caller's.
short __fastcall MergeInlineeWarning(short level, short other)
{
    int lv;
    if (level != 0)
        lv = level;
    else {
        lv = (Module->flags44c >> 8) & 7;
        if (lv == 0)
            lv = 0xd;
    }
    switch (lv) {
    case 5:
        return (other == 0xd) * 8 + 5;
    case 0xd:
        return 0xd;
    case 0xe:
        return other;
    case 1: case 2: case 3: case 4:
        switch (other) {
        case 5:
            return 5;
        case 0xd:
            return 0xd;
        case 1: case 2: case 3: case 4:
            if (other > lv)
                return other;
            return level;
        case 0: case 0xe:
            return level;
        default:
            Nerrors++; fatal(1, ICE_FILE, 0x191);
        }
    }
    Nerrors++; fatal(1, ICE_FILE, 0x19e);
    return 0;
}

// 10b01cc0 (65 bytes)  regs: code esi
int __fastcall GetWarnLevel(int code)
{
    unsigned i;
    unsigned n = LastWarnEntry;
    WARNENT* tab = MOD_WARNTAB(Module);
    if (n == 0)
        return 0;
    for (i = 0; i < n; i++)
        if (tab[i].code == code)
            return tab[i].level;
    return 0;
}

// 10b01d10 (41 bytes)  regs: level di
void __fastcall ResetUserWarningLevel(short level, short code)
{
    MODULE* m = Module;
    WARNENT* e = MOD_WARNTAB(m);
    int i = 0;
    while (e->code != code) {
        e++;
        i++;
    }
    MOD_WARNTAB(m)[i].level = level;
}

// 10b01d40 (198 bytes)  regs: s esi, f stack.  Converts to the console code page and writes.
int __fastcall OutputToFile(FILE* f, const wchar_t* s)
{
    char local[256];
    char* mb = local;
    UINT cp = GetConsoleOutputCP();
    CPINFO info;
    int n;
    GetCPInfo(cp, &info);
    n = (int)wcslen(s) * info.MaxCharSize + 1;
    if (n > 256)
        mb = (char*)getmem(7, n);
    WideCharToMultiByte(cp, 0, s, -1, mb, n, 0, 0);
    fputs(mb, f);
    fflush(f);
    return (int)wcslen(s);
}

// 10b01e10 (142 bytes)  regs: s edi
void __fastcall OutputToStdErr(const wchar_t* s)
{
    DWORD written;
    if (!bIsStdErrConsoleEvaluated) {
        bIsStdErrConsoleResult = IsConsole((FILE*)((char*)&__iob_func()[2]));
        bIsStdErrConsoleEvaluated = 1;
    }
    if (bIsStdErrConsoleResult) {
        _cputws(s);
        return;
    }
    if (IsRunningUnderIDE(&written)) {
        WriteFile((HANDLE)written, s, (DWORD)wcslen(s) * 2, &written, 0);
        return;
    }
    OutputToFile(stderr, s);
}

// 10b01ea0 (700 bytes)  regs: base ecx.  Formats "file(line) : kind Cnnnn: text\n" into _mbuff and prints it.
void __cdecl message(int base, int code, wchar_t* fmt, int sz, char* args)
{
    wchar_t* p;
    wchar_t* file;
    int line;
    int isFatalTest = 0;
    if (base == 0x3e9) {
        isFatalTest = 1;
        base = base - 1;
    }
    if (Module && (Module->flags454 & 0x80) && Entry && (Entry->attr & 0x80000) && base != 1000
        && *(int*)((char*)Entry + 0x4c) && (*(unsigned*)(*(int**)((char*)Entry + 0x4c) + 0x37) & 0x4000))
        return;
    mbuff[0] = 0;
    file = (wchar_t*)(size_t)Modulename;
    line = LineNumber;
    p = mbuff;
    if (IsVirtualLineNumber) {
        struct tagSOURCEHASH* hash;
        if (line == 0)
            line = BaseLineNumber + 1;
        line = LinVirtualToPhysicalExtended(line, &file, &hash);
    }
    if (file) {
        if (*file) {
            format(mbuff, MSG_BUFSIZE, L"%s(%ld) : ", file, line);
            p = mbuff + wcslen(mbuff);
        }
    } else if (Filename) {
        format(mbuff, MSG_BUFSIZE, L"%s : ", Filename);
        p = mbuff + wcslen(mbuff);
    }
    if (base != 0) {
        const wchar_t* kind = base == 1000 ? L"fatal error" : base == 2000 ? L"error" : L"warning";
        wchar_t* q = p + wcslen(kind);
        if (q > mbuff + MSG_BUFSIZE - 1) {
            Nerrors++; fatal(1, ICE_FILE, 0x22c);
        }
        wcscpy_s(p, mbuff + MSG_BUFSIZE - p, kind);
        format(q, (int)(mbuff + MSG_BUFSIZE - q), L" %c%d: ", 'C', base + code);
        p = q + wcslen(q);
    }
    do_format(p, (int)(mbuff + MSG_BUFSIZE - p), fmt, sz, args);
    wcscat_s(mbuff, MSG_BUFSIZE, L"\n");
    // the original wraps the output in __try/__finally (ReleaseMutex in the handler, FUN_10b0214b); cl 14.00 under
    // wine hangs compiling that under /LTCG, so the draft releases the mutex inline
    if (MsgMutex)
        WaitForSingleObject(MsgMutex, 0xffffffff);
    if (Ltcg != 0) {
        if (p + 1 >= mbuff + MSG_BUFSIZE - 1)
            assert(ICE_FILE, 0x261);
        LtcgReportMessage(isFatalTest ? 2000 : base, mbuff);
    } else {
        OutputToStdErr(mbuff);
    }
    if (MsgMutex)
        ReleaseMutex(MsgMutex);
}

// 10b02160 (86 bytes)
void __cdecl print(const wchar_t* fmt, ...)
{
    wchar_t buf[256];
    do_format(buf, 0x100, fmt, 0, (char*)&fmt + 4);
    OutputToStdErr(buf);
}

// 10b021c0 (21 bytes)
void __cdecl format(wchar_t* buf, int size, const wchar_t* fmt, ...)
{
    do_format(buf, size, fmt, 0, (char*)&fmt + 4);
}

// 10b021e0 (797 bytes)  regs: buf edx, fmt ecx.  Supports %s (%S/%M/%*/%pD variants take a char* when sz is set
// for the first), %c, %d/%x, %ld/%lld/%F/%w.  Overflow of the buffer is an ICE.
void __cdecl do_format(wchar_t* buf, int size, const wchar_t* fmt, int sz, char* args)
{
    wchar_t* out = buf;
    wchar_t* end = buf + size;
    int done = 0;
    char* ap = args;
    for (;;) {
        wchar_t c = *fmt;
        int isLong = 0;
        while (c != 0) {
            if (c != L'%') {
                if (out >= end) { Nerrors++; fatal(1, ICE_FILE, 0x2e6); }
                *out++ = c;
                fmt++;
                c = *fmt;
                isLong = 0;
                continue;
            }
            fmt++;
            c = *fmt;
        dfmt_switch:
            switch (c) {
            case L'l':
                isLong = 1;
                fmt++;
                c = *fmt;
                goto dfmt_switch;
            case L'F': case L'w':
                fmt++;
                c = *fmt;
                goto dfmt_switch;
            case L'$':
                fmt++;
                c = *fmt;
                if (c == L'p' && fmt[1] == L'D') {
                    fmt++;
                    goto str;
                }
                if (c != L'M' && c != L'*' && c != L'S') {
                    if (out >= end) { Nerrors++; fatal(1, ICE_FILE, 0x2e2); }
                    *out++ = c;
                    fmt++;
                    c = *fmt;
                    continue;
                }
                /* fall through */
            case L's':
str:
                if (sz != 0 && done == 0) {
                    char* mb = *(char**)ap;
                    int n = (int)strlen(mb) + 1;
                    wchar_t* w = (wchar_t*)_alloca(n * 2);
                    ap += 4;
                    MultiByteToWideChar(0xfde9, 0, mb, -1, w, n);
                    out = AppendString(out, end, w);
                    fmt += 2;
                    isLong = 0;
                    c = *fmt;
                    continue;
                }
                out = AppendString(out, end, *(wchar_t**)ap);
                ap += 4;
                fmt += 2;
                isLong = 0;
                c = *fmt;
                continue;
            case L'd': case L'x':
                out += our_ltoaw(*(long*)ap, out, (int)(end - out), isLong ? 10 : 16);
                ap += 4;
                fmt += 2;
                isLong = 0;
                c = *fmt;
                continue;
            case L'c':
                ap += 4;
                if (out >= end) { Nerrors++; fatal(1, ICE_FILE, 0x2d9); }
                *out++ = *(wchar_t*)ap;
                fmt += 2;
                isLong = 0;
                c = *fmt;
                continue;
            default:
                if (out >= end) { Nerrors++; fatal(1, ICE_FILE, 0x2e2); }
                *out++ = c;
                fmt++;
                c = *fmt;
                isLong = 0;
                continue;
            }
        }
        break;
    }
    *out = 0;
    if (out >= end) { Nerrors++; fatal(1, ICE_FILE, 0x2eb); }
}

// 10b02500 (203 bytes)  regs: buf ecx, value/size stack.  Decimal long to ASCII; returns length written.
int __fastcall our_ltoa(char* buf, int unused, long value, int size)
{
    char tmp[32];
    char* t = tmp + 1;
    int n = 0;
    unsigned v = (unsigned)value;
    char* last;
    tmp[0] = 0;
    if (value < 0) {
        if (size < 1) { Nerrors++; fatal(1, ICE_FILE, 0x31f); }
        *buf++ = '-';
        size--;
        v = -v;
        n = 1;
    }
    do {
        last = t;
        *t++ = DigitsTab[v % 10];
        v /= 10;
    } while (v);
    if ((int)(last + 1 - tmp) > size) { Nerrors++; fatal(1, ICE_FILE, 0x32c); }
    do {
        *buf++ = *last;
    } while (*last-- != 0);
    return n + (int)(buf - 1 - t) + (int)(t - (tmp + 1));
}

// 10b025d0 (248 bytes)  regs: radix ebx, buf ecx, value/size stack.  Wide long to string in radix 2..16.
int __fastcall our_ltoaw(long value, wchar_t* buf, int size, int radix)
{
    wchar_t tmp[32];
    wchar_t* t = tmp + 1;
    int n = 0;
    unsigned v = (unsigned)value;
    wchar_t* last;
    if ((unsigned)(radix - 2) > 0xe) { Nerrors++; fatal(1, ICE_FILE, 0x345); }
    tmp[0] = 0;
    if (value < 0) {
        if (radix != 10)
            goto digits;
        if (size < 1) { Nerrors++; fatal(1, ICE_FILE, 0x34c); }
        *buf++ = L'-';
        size--;
        v = -v;
        n = radix - 9;
    }
digits:
    do {
        last = t;
        *t++ = (wchar_t)(signed char)DigitsTab[v % radix + 0x10];
        v /= radix;
    } while (v);
    if (size < (int)(last + 1 - tmp)) { Nerrors++; fatal(1, ICE_FILE, 0x359); }
    do {
        *buf++ = *last;
    } while (*last-- != 0);
    return n + (int)(buf - 1 - t) + (int)(t - (tmp + 1));
}

// 10b026d0 (194 bytes)  regs: buf ecx, value/size stack (params in source order value, buf, unused, size).
// 64-bit decimal to ASCII via __aulldvrm; the check bounds the caller's whole message buffer (0x1037).
int __fastcall our_lltoa(i64 value, char* buf, int unused, int size)
{
    char tmp[32];
    char* t = tmp + 1;
    int n = 0;
    char* last;
    unsigned __int64 v = (unsigned __int64)value;
    tmp[0] = 0;
    if (value < 0) {
        *buf++ = '-';
        v = (unsigned __int64)(-value);
        n = 1;
    }
    do {
        last = t;
        *t++ = DigitsTab[(unsigned)(v % 10)];
        v /= 10;
    } while (v);
    if ((int)(last + 1 - tmp) > 0x1037) { Nerrors++; fatal(1, ICE_FILE, 0x377); }
    do {
        *buf++ = *last;
    } while (*last-- != 0);
    return n + (int)(buf - 1 - t) + (int)(t - (tmp + 1));
}

// 10b027a0 (102 bytes)  regs: name esi.  Fatal I/O error: name too long -> error 0x51, else strerror text.
void __fastcall io_fatal(int code, wchar_t* name, wchar_t* extra)
{
    wchar_t msg[200];
    if (name && wcslen(name) >= 0x104) {
        name[0x103] = 0;
        fatal(0x51, name, 0x104);
    }
    __wcserror_s(msg, 200, L"unknown error");
    fatal(code, extra, name, msg);
}

// 10b02810 (60 bytes)  regs: name ecx.
void __fastcall check_filename(wchar_t* name, unsigned code)
{
    if (name != 0 && wcslen(name) >= 0x104) {
        name[0x103] = 0;
        fatal(0x51, name, 0x104);
    }
}
