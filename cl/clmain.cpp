// cl.exe clmain.obj (F:\SP\vctools\compiler\cl\tn386\releaseX86\clmain.obj): the driver's main module
#define _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES 1   // wcscpy/wcscat on arrays use the CRT's template overloads
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <stdio.h>
#include <io.h>
#include <locale.h>
#include <errno.h>
#include <share.h>
#define WIN32_LEAN_AND_MEAN     // winioctl.h has an enumerator named Unknown
#include <windows.h>
#include <wincrypt.h>
#include <winver.h>

#include "cl.h"

// @ 0x4014b8 swprintf  (swprintf.inl's static inline, emitted out of line)

#define NOINLINE __declspec(noinline)

// The compiler switches the driver itself consumes (flags routed to pass 0)
struct ccswitch_s {             // 0x0c bytes
    const wchar_t* name;
    int kind;                   // & 7: 1 set, 2 clear, 3 string, 4 handler, else number; 8: first call only
    void* target;
};
extern const ccswitch_s Ccswitches[];   // 0x4124b0, defined before cc_switches
static int Ccswitches_first = 1;        // 0x417b9c

static wchar_t* Fakeargv[] = { L"-I", 0, 0 };   // 0x417ba0

static int Link_dll_pending = 1;        // 0x417bac

static wchar_t Verbuf[0x20];            // 0x419f88

static bool EdevSku;                    // 0x419fc8
static bool EdevSkuKnown;               // 0x419fc9

static int Late_warned;                 // 0x419fcc
static int Switch_after_source;         // 0x419fd0

static int Resp_first = 1;              // 0x417bb0
static int Resp_depth;                  // 0x419fd4

static wchar_t* Gi_argv[] = { L"-Gi-", 0 };  // 0x417bb4

// Switches that must be known before the command line is parsed: prescan() looks for them in the
// arguments and response files; the last occurrence wins.
struct early_s {                // 0x0c bytes
    const wchar_t* name;
    int* var;
    int seen;                   // 1: found by this prescan, 2: applied
};
static early_s Early[] = {      // 0x417ad0
    { L"nologo", &Nologo, 0 },
    { L"noover", &NoOverrideWarnings, 0 },
    { L"Be", &PrintReproInfo, 0 },
    { L"Zg", &ZgFlag, 0 },
    { L"ZX", &ZXSeen, 0 },
    { L"clr", &ComPlusIL, 0 },
    { L"CLR", &ComPlusIL, 0 },
    { L"Zm", &Cmd_ScaleMemory, 0 },
    { L"BUI", &CluiPathFlag, 0 },
    { L"analyze", &Cmd_Prefast, 0 },
    { L"prefast", &Cmd_Prefast, 0 },
    { L"astfe", &Cmd_OldPrefast, 0 },
    { L"astfe:nopft", &Cmd_Nopft, 0 },
    { L"astfe:Ba", &MspftPathFlag, 0 },
    { L"astfe:Bx", &C1xxastPathFlag, 0 },
    { L"astfe:B1", &C1astPathFlag, 0 },
    { L"MP", &MPSeen, 0 },
};

static wchar_t* Ilname;                 // 0x418920

static flag_s* Freeflags;               // 0x419e7c
static wchar_t Xoptbuf[0x80];           // 0x419e88

wchar_t* doexpand(wchar_t* src, wchar_t* dst, unsigned n, const wchar_t* ctx);
static void respfile(const wchar_t* name, int depth);
static void prescan(wchar_t** argv, int argc);
static void print_repro(wchar_t** argv, int argc);
static void dump_pass_info();
int handlematch(wchar_t** argv, int argc, int* pi, int record);

struct sqmheader_s {
    int magic;
    int version;
    int f8, fc;
};

struct sqmrec_s {               // 0x28 bytes, of which the first 0x0c are written
    unsigned short id;
    unsigned char type;
    unsigned char cb;
    int a, b;
    int rest[7];
};

// Drops one reference to a command-line flag; the last one frees it
#define RELEASE_ORIGIN(g)                                           \
    do {                                                            \
        (g)->origin->nkids--;                                       \
        if ((g)->origin->nkids == 0)                                \
            freeflag(unlinkflag(&Context->cmdflags, (g)->origin));        \
    } while (0)

CConsoleLock::CConsoleLock()
{
    if (g_hMutex) {
        DWORD r = WaitForSingleObject(g_hMutex, INFINITE);
        if (r == WAIT_OBJECT_0 || r == WAIT_ABANDONED) {
            m_locked = true;
            return;
        }
    }
    m_locked = false;
}

FILE* OpenClSqmLogFileForWriting(const wchar_t* name)
{
    FILE* f = _wfsopen(name, L"a+b", _SH_DENYRW);
    if (f) {
        unsigned len = _filelength(_fileno(f));
        if (len <= 0x200000) {
            sqmheader_s h;
            if (len == 0) {
                h.fc = 0;
                h.f8 = 0;
                h.magic = 'QSCV';
                h.version = 1;
                if (fwrite(&h, sizeof h, 1, f) == 1)
                    goto ok;    // the shared "return f" block is laid out last
            } else if (fread(&h, sizeof h, 1, f) == 1 && h.magic == 'QSCV' && h.version == 1
                       && fseek(f, 0, SEEK_END) == 0) {
ok:
                return f;
            }
        }
        fclose(f);
    }
    return 0;
}

void error_report_prompt(flag_s*)
{
    ErrorReportingSetMode((ErrorReportingMode)1);
}

void error_report_queue(flag_s*)
{
    ErrorReportingSetMode((ErrorReportingMode)2);
}

void error_report_send(flag_s*)
{
    ErrorReportingSetMode((ErrorReportingMode)3);
}

void error_report_none(flag_s*)
{
    ErrorReportingSetMode((ErrorReportingMode)0);
}

source_type source(const wchar_t* name)
{
    wchar_t ext[256];
    int i = 0;
    _wsplitpath_s(name, 0, 0, 0, 0, 0, 0, ext, 256);
    if (ext[0]) {
        do {
            if (!_wcsicmp(ext + 1, Sourceinfo[i].ext))
                return (source_type)i;
            i++;
        } while (Sourceinfo[i].kind != 2);
    }
    return (source_type)10;
}

source_s* newsource(const wchar_t* name, source_type type)
{
    source_s* s = (source_s*)xnew(sizeof(source_s));
    s->type = type;
    s->f18 = 1;
    wchar_t* p = xstrdup(name);
    s->ilfile = 0;
    s->next = 0;
    s->batch = -1;
    s->name = p;
    s->fullname = p;
    s->name3 = p;
    return s;
}

source_s* addsource(const wchar_t* name, source_type type, short n)
{
    source_s* s = newsource(name, type);
    s->f18 = n;
    source_s** pp;
    for (pp = &Context->sources; *pp != 0; pp = &(*pp)->next)
        ;
    *pp = s;
    if (Sourceinfo[type].kind == 0)
        SourceCount++;
    return s;
}

// @ 0x4016c5
static void canon_sources(flag_s*)
{
    wchar_t* buf = (wchar_t*)xnew(0x800);
    for (source_s* s = Context->sources; s; s = s->next) {
        if (Sourceinfo[s->type].kind == 0 && canonpath(buf, s->name, 0x400)) {
            wchar_t* p = xstrdup(buf);
            s->fullname = p;
            if (s->name[1] == L':')
                s->name3 = p;
            else
                s->name3 = s->name;
        }
    }
    xfree(buf);
}

// @ 0x40172e
static void canon_enc_paths(flag_s*)
{
    EnableENC = 1;
    wchar_t* buf = (wchar_t*)xnew(0x800);
    for (flag_s* f = Context->cmdflags; f; f = f->next) {
        if ((f->flags & 0x40) && (f->flags & 0xa1) != 0x81 && f->arg
            && canonpath(buf, f->arg, 0x400)) {
            xfree(f->arg);
            f->arg = xstrdup(buf);
        }
    }
    for (flag_s* f = Context->flags; f; f = f->next) {
        if (!wcscmp(f->name, L"I") && canonpath(buf, f->arg, 0x400)) {
            xfree(f->arg);
            f->arg = xstrdup(buf);
        }
    }
    xfree(buf);
}

// @ 0x4017e7
static NOINLINE void freeflag(flag_s* f)
{
    xfree(f->arg);
    xfree(f->name);
    xfree(f->passes);
    f->next = Freeflags;
    Freeflags = f;
}

// @ 0x401811
static void freeflags(flag_s* f)
{
    while (f) {
        flag_s* next = f->next;
        freeflag(f);
        f = next;
    }
}

flag_s* newflag(const wchar_t* name, const wchar_t* arg, const wchar_t* passes, int flags)
{
    flag_s* f;
    if (Freeflags) {
        f = Freeflags;
        Freeflags = Freeflags->next;
    } else {
        f = (flag_s*)xnew(sizeof(flag_s));
    }
    memset(f, 0, sizeof(flag_s));
    f->flags = (unsigned short)flags;
    f->arg = xstrdup(arg);
    f->name = xstrdup(name);
    f->passes = xstrdup(passes);
    return f;
}

flag_s* appendflag(flag_s** list, flag_s* f)
{
    flag_s* p;
    while ((p = *list) != 0)
        list = &p->next;
    *list = f;
    return f;
}

int flag_this_pass(flag_s* f, passinfo_s* pass)
{
    return wcschr(f->passes, pass->id) != 0;
}

unsigned short flag_these_pass_ids(flag_s* f, const wchar_t* ids)
{
    wchar_t* p = wcspbrk(f->passes, ids);
    return p == 0 ? 0 : *p;
}

// The loop is not rotated (test at the top, `je out`, `jmp` back): it is controlled by a flag. The loop's own test
// (`!done`) folds away after rotation, leaving the inner `p == f` exit at the top and an unconditional back edge.
// while/for(;;)/goto/do-while(1) on `p != f` itself all rotate (and /O1 then inverts: `jmp test; body; test; jne`).
// @ 0x4018d9
static NOINLINE flag_s* unlinkflag(flag_s** list, flag_s* f)
{
    flag_s* p;
    int done = 0;
    while (!done) {
        p = *list;
        if (p == f)
            done = 1;
        else
            list = &p->next;
    }
    *list = p->next;
    p->next = 0;
    return p;
}

void validate_arg(const wchar_t* opt, wchar_t* arg, unsigned n, const wchar_t* spec)
{
    int warn;
    unsigned long v;
    wchar_t* end;
    wchar_t* p = arg;
    int radix = 10;
    switch (*spec++) {
    case L'x':
        if (arg[0] == L'0') {
            switch (arg[1]) {
            case L'D':
            case L'T':
            case L'd':
            case L't':
                p = arg + 2;
                break;
            default:
                radix = 0;
                break;
            }
        }
        break;
    }
    v = wcstoul(p, &end, radix);
    if (*end)
        cmderr(0x1f55, opt, arg);
    if (*spec++ != L'[') {
        l2a(v, arg, 10);
    } else {
        warn = 0x2336;
        unsigned long lo, hi;
        do {
            lo = wcstoul(spec, &end, 10);
            if (*end != L'-')
                hi = lo;
            else {
                spec = end + 1;
                hi = wcstoul(spec, &end, 10);
                if (hi < lo) {
                    unsigned long t = hi;
                    hi = lo;
                    lo = t;
                }
            }
            bool e = false;
            spec = end;
            if (*end == L'e') {
                e = true;
                spec = end + 1;
            }
            if (lo <= v && hi >= v) {
                if (!e || opt[1] < L'1' || opt[1] > L'4') {
                    l2a(v, arg, 10);
                    return;
                }
                warn = 0x2353;
            }
        } while (*spec++ == L',');
        cmdwarn(warn, v, opt, lo);
        l2a(lo, arg, 10);
    }
}

// near miss: aligned 171, register allocation: the original keeps the constant 2 in ebx (pointer steps) and pi
// in edx/a stack slot; here pi stays in ebx. icase and optional are one variable (they share a slot).
// Tried (no change or worse): `int* const ip = pi` (180), `src = argv[*pi]; src++`, `!= 0` spellings, `x += 1` steps, a
// local pc/sc pair for the towlower arm (334), a `k = *pat++` switch temp (174).
flag_s* domatch(const form_s* form, wchar_t** argv, int argc, int* pi)
{
    wchar_t argbuf[0x401];
    wchar_t name[128];
    const wchar_t* src;
    const wchar_t* pat;
    wchar_t* d;
    int opt;
    int flags;
    wchar_t* value;
    int next, dashok;

    if (*pi < 0 || *pi >= argc)
        cmderr(0);
    src = argv[*pi] + 1;
    pat = form->pattern;
    d = name;
    if (*pat == L'^')
        pat++;
    if (*pat == 3) {
        opt = 1;
        pat++;
    } else
        opt = 0;
    while (*pat && *pat != 1 && *pat != 2) {
        if (opt) {
            if (towlower(*pat) != towlower(*src))
                cmderr(0);
            *d = towlower(*src);
        } else {
            if (*pat != *src)
                cmderr(0);
            *d = *src;
        }
        d++;
        src++;
        pat++;
    }
    *d = 0;
    if (!*pat) {
        (*pi)++;
        return newflag(name, 0, 0, 0);
    }
    switch (*pat++) {
    case 1:
        opt = 1;
        break;
    case 2:
        opt = 0;
        break;
    default:
        cmderr(0);
    }
    flags = 0;
    if (*pat == L'?') {
        flags = 2;
        pat++;
        memmove(name + 1, name, 0x7f);
        name[0] = argv[*pi][0];
    }
    if (*pat == L'>') {
        flags |= 0x40;
        pat++;
    }
    switch (*pat++) {
    case L'#':
        dashok = 1;
        next = 0;
        break;
    case L'$':
        next = 0;
        dashok = 0;
        break;
    case L'*':
        next = 1;
        dashok = 0;
        break;
    case L'+':
        dashok = 1;
        next = 1;
        break;
    default:
        return form->handler(argv, argc, pi);
    }
    (*pi)++;
    if (next && !*src)
        src = argv[(*pi)++];
    if (!src || !*src || (!dashok && (*src == L'-' || *src == L'/'))) {
        if (!opt)
            cmderr(0x1f44, name);
        value = 0;
    } else {
        if (wcsncpy_s(argbuf, 0x401, src, _TRUNCATE) == STRUNCATE)
            cmderr(0x1f66, src);
        if (*pat)
            validate_arg(name, argbuf, 0x401, pat);
        value = argbuf;
    }
    return newflag(name, value, 0, flags);
}

int trymatch(const form_s* form, const wchar_t* const* argv, int argc, int i)
{
    int icase = 0;
    const wchar_t* arg = argv[i];
    const wchar_t* a = arg + 1;
    const wchar_t* pat = form->pattern;
    if (*pat == L'^') {
        if (!DefPhase)
            return 0;
        pat++;
    }
    if (*pat == 3) {
        icase = 1;
        pat++;
    }
    while (*pat != 1 && *pat != 2) {
        wchar_t pc = *pat;
        wchar_t ac = *a;
        if (icase) {
            pc = towlower(pc);
            ac = towlower(ac);
        }
        if (pc != ac)
            return 0;
        if (!*pat)
            break;
        a++;
        pat++;
    }
    int len = (int)(a - arg) - icase;
    if (!*pat && *a != L' ' && *a)
        return 0;
    return len;
}

// @ 0x401d3b
static const form_s* findform(const wchar_t* const* argv, int argc, int i)
{
    int best = 0;
    const form_s* bestform = 0;
    for (int k = 0; Forms[k].pattern; k++) {
        const wchar_t* pat = Forms[k].pattern;
        wchar_t c = pat[*pat == L'^'];
        if (c == 3 || c == argv[i][1]) {
            int len = trymatch(&Forms[k], argv, argc, i);
            if (len > 0 && (!best || len > best)) {
                best = len;
                bestform = &Forms[k];
            }
        }
    }
    return bestform;
}

wchar_t* xoption(wchar_t* src, wchar_t* buf, unsigned n, const wchar_t* ctx, wchar_t** xarg)
{
    *buf = 0;
    wchar_t* p = doexpand(src + 1, buf, n, ctx);
    p = doexpand(p + 1, Xoptbuf, 0x80, ctx);
    if (!*buf)
        wcscpy_s(buf, n, Xoptbuf);
    *xarg = Xoptbuf;
    return p + 1;
}

int flagmatch(flag_s* a, flag_s* b)
{
    if (wcscmp(a->name, L"?") && wcscmp(b->name, L"?") && wcscmp(a->name, b->name))
        return 0;
    if (!a->arg)
        return !b->arg || !wcscmp(b->arg, L"?");
    if (!b->arg)
        return !wcscmp(a->arg, L"?");
    int la = wcslen(a->arg);
    int lb = wcslen(b->arg);
    if (la >= 1 && a->arg[la - 1] == L'?')
        return !wcsncmp(a->arg, b->arg, la - 1);
    if (lb >= 1 && b->arg[lb - 1] == L'?')
        return !wcsncmp(a->arg, b->arg, lb - 1);
    return !wcscmp(a->arg, b->arg);
}

// Moves the flags of *list that match any of pats to the returned list; with out, a match that is not
// compatible is instead copied (from its origin flag) to *out, once per origin.
// @ 0x401eea
static NOINLINE flag_s* extractflags(flag_s* pats, flag_s** list, flag_s** out)
{
    flag_s head;                // a dummy list head: the result is head.next
    head.next = 0;
    for (; pats; pats = pats->next) {
        flag_s* next;
        for (flag_s* f = *list; f; f = next) {
            next = f->next;
            if (flagmatch(f, pats)) {
                if (out && (((pats->flags & 0x81) && !(f->flags & 0x91))
                            || ((pats->flags & 0x10) && !(f->flags & 0x10)))) {
                    flag_s* o;
                    for (o = *out; o; o = o->next)
                        if (o->origin == f->origin)
                            break;
                    if (!o) {
                        flag_s* src = f->origin;
                        flag_s* n = newflag(src->name, src->arg, src->passes, src->flags);
                        n->origin = src->origin;
                        appendflag(out, n);
                    }
                } else {
                    appendflag(&head.next, unlinkflag(list, f));
                }
            }
        }
    }
    return head.next;
}

// @ 0x401faf
static void flagconflict(int id, flag_s* a, flag_s* b)
{
    if (id >= 9000)
        cmdwarn(id, b->name, b->arg ? b->arg : L"", a->name, a->arg ? a->arg : L"");
    else
        cmderr(id, b->name, b->arg ? b->arg : L"", a->name, a->arg ? a->arg : L"");
}

// @ 0x40200a
static NOINLINE int isprefix(const wchar_t* p, const wchar_t* s)
{
    while (*p) {
        if (*p++ != *s++)
            return 0;
    }
    return 1;
}

static const combo_s* findcombo(const wchar_t* s);

// @ 0x40202a
static int countv(wchar_t** v)
{
    int n = 0;
    if (v)
        while (v[n])
            n++;
    return n;
}

wchar_t* read_line(FILE* f)
{
    int size = 0x400;
    size_t len = 0;
    wchar_t* buf = (wchar_t*)malloc(size * sizeof(wchar_t));
    if (!buf)
        cmderr(0x1f6a);
    *buf = 0;
    do {
        if (!fgetws(buf + len, size - len - 1, f))
            break;
        size *= 2;
        buf = (wchar_t*)realloc(buf, size * sizeof(wchar_t));
        if (!buf)
            cmderr(0x1f6a);
        len = wcslen(buf);
    } while (buf[len - 1] != L'\n');
    if (!len) {
        free(buf);
        return 0;
    }
    return buf;
}

// Runs the error-reporting filter on a fresh 512 KB stack when the exception is a stack overflow.
__declspec(naked) long StackExtendingFilter(EXCEPTION_POINTERS* ep)
{
    __asm {
        mov     eax, [esp + 4]
        mov     ecx, [eax]
        cmp     dword ptr [ecx], 0xc00000fd
        jne     ErrorReportingFilter
        push    PAGE_READWRITE
        push    MEM_COMMIT | MEM_RESERVE
        push    0x80000
        push    0
        call    dword ptr [VirtualAlloc]
        test    eax, eax
        je      ErrorReportingFilter
        lea     eax, [eax + 0x80000]
        mov     edx, [esp + 4]
        mov     [eax - 4], esp
        mov     [eax - 8], esi
        mov     esi, eax
        lea     esp, [eax - 0x10]
        push    edx
        call    ErrorReportingFilter
        mov     edx, esi
        mov     esi, [edx - 8]
        mov     esp, [edx - 4]
        ret
    }
}

// @ 0x402113
static void check_help(int argc, wchar_t** argv)
{
    wchar_t* cmd = GetCommandLineW();
    wchar_t* p = wcsstr(cmd, L"/?");
    if (p && p != cmd && (p[-1] == L' ' || p[-1] == L'\t') && (p[2] == L' ' || p[2] == L'\t' || !p[2])) {
        while (--argc > 0)
            if (wcsstr((const wchar_t*)*++argv, L"/?"))
                return;
        Help = 1;
    }
}

int IsRunningUnderIDE()
{
    return GetEnvironmentVariableW(L"VS_UNICODE_OUTPUT", 0, 0) != 0;
}

void create_crypto_context()
{
    if (!CryptAcquireContextW(&g_hCryptProv, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
        GetLastError();
        cmderr(0x1f65);
    }
}

// The mode-3 `push 0x89; jmp` block sits after the epilogue: the guard `mode != 3 && mode != 2` followed by a `?:` of
// two calls on `mode == 3` (the second test is threaded into the guard's first arm). if-chains, a switch, an id
// variable and `get_message(mode == 3 ? a : b)` (setne arithmetic) do not give this layout.
void report_failure(int code, wchar_t* name)
{
    ErrorReportingMode mode = ErrorReportingGetMode();
    if (mode != 3 && mode != 2)
        return;
    const wchar_t* msg = mode == 3 ? get_message(0x89) : get_message(0x8a);
    CConsoleLock lock;
    print(2, msg, name);
    print(2, L"\n");
}

// @ 0x40222a
static int failure_filter(int code, EXCEPTION_POINTERS* ep, wchar_t* name)
{
    if (DontTrapExceptions || code == EXCEPTION_BREAKPOINT)
        return 0;
    if (ErrorReportingDisabled())
        return 1;
    report_failure(code, name);
    return StackExtendingFilter(ep);
}

int file_exists(const wchar_t* name, wchar_t* buf, const wchar_t* src)
{
    buf[0] = src[0];
    buf[1] = src[1];
    errno_t e = _waccess_s(name, 0);
    return e == 0 || e == EACCES;
}

void mark_defaults()
{
    for (flag_s* f = Context->flags; f; f = f->next)
        f->flags |= 0x80;
    int i = 0;
    for (flag_s* f = Context->cmdflags; f; f = f->next, i++) {
        f->flags |= 0x80;
        if (EncDefaults[i])
            f->flags |= 0x20;
    }
    DefaultsMarked = 1;
}

wchar_t* maketemp(wchar_t* name)
{
    wchar_t* p = name;
    while (*p)
        p++;
    p -= 2;
    for (int tries = 0; tries < 100; tries++) {
        unsigned char rnd[4];
        if (!CryptGenRandom(g_hCryptProv, 4, rnd))
            break;
        wchar_t* d = p - 1;
        for (int i = 0; i < 4; i++) {
            *d-- = L"0123456789abcdef"[rnd[i] & 0xf];
            *d-- = L"0123456789abcdef"[rnd[i] >> 4];
        }
        if (!file_exists(name, p, L"gl") && !file_exists(name, p, L"sy") && !file_exists(name, p, L"ex")
            && !file_exists(name, p, L"in") && !file_exists(name, p, L"db") && !file_exists(name, p, L"md")
            && !file_exists(name, p, L"lk")) {
            *p = 0;
            return name;
        }
    }
    cmderr(0x1f65);
}

wchar_t* get_ilfile()
{
    size_t len = 0;
    wchar_t buf[0x400];
    wchar_t* name;
    if (_wgetenv_s(&len, buf, 0x400, L"TMP") == 0 && len > 0) {
        size_t n = wcslen(buf);
        wchar_t c = buf[n - 1];
        if (c != L'\\' && c != L':' && c != L'/') {
            buf[n] = L'\\';
            buf[n + 1] = 0;
        }
        name = catinate(buf, L"_CL_XXXXXXXXgl");
    } else
        name = xstrdup(L"_CL_XXXXXXXXgl");
    return maketemp(name);
}

wchar_t* fullccpath()
{
    wchar_t* p = 0;
    _get_wpgmptr(&p);
    return p;
}

void alternate_clui(const wchar_t* path)
{
    hUIModule = LoadLibraryExW(path, 0, LOAD_LIBRARY_AS_DATAFILE);
}

void alternate_pass(flag_s* f)
{
    wchar_t c = f->arg[0];
    for (int i = 0; i < 10; i++)
        if (c == L'.' || Passinfo[i].id == c)
            Passinfo[i].exe = xstrdup(f->arg + 1);
}

void profile_pass(flag_s* f)
{
    wchar_t c = f->arg[0];
    for (int i = 0; i < 10; i++)
        if (c == L'.' || Passinfo[i].id == c)
            Passinfo[i].host = xstrdup(f->arg + 1);
}

void activate_pass(flag_s* f)
{
    wchar_t c = f->arg[0];
    for (int i = 0; i < 10; i++)
        if (c == L'.' || Passinfo[i].id == c)
            Passinfo[i].active = 1;
}

void deactivate_passes_except(flag_s* f)
{
    for (int i = 0; i < 10; i++)
        if (!wcschr(f->arg, Passinfo[i].id))
            Passinfo[i].active = 0;
}

void deactivate_passes(flag_s* f)
{
    int all = f->arg[0] == L'.';
    for (int i = 0; i < 10; i++)
        if (all || wcschr(f->arg, Passinfo[i].id))
            Passinfo[i].active = 0;
}

void copy_active_pass(flag_s* f)
{
    wchar_t from = f->arg[0];
    wchar_t to = f->arg[1];
    int active;
    int found = 0;
    for (int k = 0; !found && k < 10; k++) {
        passinfo_s* p = &Passinfo[k];
        if (p->id == from) {
            active = p->active;
            found = 1;
        }
    }
    if (active) {
        for (int i = 0; i < 10; i++) {
            if (Passinfo[i].id == to) {
                Passinfo[i].active = active;
                break;
            }
        }
    }
}

void undef_stddefs(flag_s*)
{
    flag_s* next;
    for (flag_s* f = Context->flags; f; f = next) {
        next = f->next;
        if ((f->flags & 0x81) && !wcscmp(f->name, L"D"))
            freeflag(unlinkflag(&Context->flags, f));
    }
}

// near miss: aligned 18, ebx/edi swapped for `wcschr(...) + 1` and the wcschr pointer (`if (b) {...} else cmderr(0)` fixed the block layout: 32 -> 18; a-forms, loop/test forms swept, no change)
void check_compile_collide(flag_s* f)
{
    if (!*f->arg)
        return;
    if (SourceCount >= 2) {
        wchar_t* a = wcschr(f->arg, L' ') + 1;
        wchar_t* b = wcschr(a, L' ');
        if (b) {
            *b++ = 0;
            wchar_t* last = b;
            for (wchar_t* q = b + 1; q && *q; q++)
                last = q;
            if (!wcsstr(b, L"%b") && !wcschr(L"\\/", *last))
                cmderr(0x1f64, a, b);
        } else
            cmderr(0);
    }
    *f->arg = 0;
}

void configure_asmlist(flag_s* f);
void link_dll(flag_s*);
void debug_link_dll(flag_s* f);

// The switches cc_switches() applies to the driver itself (kind & 7: 1 set, 2 clear, 3 string, 4 handler;
// 8: only on the first call)
const ccswitch_s Ccswitches[] = {       // 0x4124b0
    { L"Fo", 3, (void*)&Object },
    { L"Fe", 3, (void*)&Exefilename },
    { L"bA", 4, (void*)configure_asmlist },
    { L"ba", 4, (void*)activate_pass },
    { L"bD", 4, (void*)deactivate_passes_except },
    { L"bc", 4, (void*)copy_active_pass },
    { L"bCrt", 3, (void*)&CrtName },
    { L"bd", 4, (void*)deactivate_passes },
    { L"bE", 9, (void*)&Preprocess },
    { L"bFd", 3, (void*)&PdbName },
    { L"bh", 9, (void*)&Help },
    { L"bil", 3, (void*)&Ilname },
    { L"bm", 9, (void*)&Mapfile },
    { L"bo", 12, (void*)check_compile_collide },
    { L"bx", 12, (void*)profile_pass },
    { L"bp", 12, (void*)alternate_pass },
    { L"br", 10, (void*)&RedirStderr },
    { L"bt", 11, (void*)&ForceType },
    { L"bU", 4, (void*)undef_one_stddef },
    { L"bu", 4, (void*)undef_stddefs },
    { L"bv", 9, (void*)&Verbose },
    { L"BC", 9, (void*)&AllowCwithCLR },
    { L"Bk", 9, (void*)&Keepfiles },
    { L"Brepro", 9, (void*)&Reproducable },
    { L"Bsqm", 3, (void*)&ManualSQMLogFile },
    { L"Bt", 9, (void*)&Time },
    { L"Bd", 9, (void*)&DontTrapExceptions },
    { L"BUI", 11, (void*)&CluiPathFlag },
    { L"astfe:Ba", 11, (void*)&MspftPathFlag },
    { L"Bz", 9, (void*)&Nospawn },
    { L"Bv", 9, (void*)&DumpPassInfo },
    { L"Fm", 3, (void*)&Mapfilename },
    { L"FC", 12, (void*)canon_sources },
    { L"GL", 9, (void*)&fLTCG },
    { L"bLTCGDB", 11, (void*)&PdbNameLTCG },
    { L"LD", 12, (void*)link_dll },
    { L"LDd", 12, (void*)debug_link_dll },
    { L"openmp", 9, (void*)&OpenMP },
    { L"X", 10, (void*)&DefInclude },
    { L"Fd", 3, (void*)&IdbFileName },
    { L"Gm", 9, (void*)&MinimalRebuild },
    { L"FR", 3, (void*)&SbrFileName },
    { L"Fr", 3, (void*)&SbrFileName },
    { L"Zi", 12, (void*)canon_enc_paths },
    { L"ZI", 12, (void*)canon_enc_paths },
    { L"ZX", 11, (void*)&EncEventName },
    { L"Gi", 9, (void*)&IncrementalCompile },
    { L"Zm", 5, (void*)&Cmd_ScaleMemory },
    { L"ZM", 9, (void*)&BatchPasses },
    { L"clr", 9, (void*)&ComPlusIL },
    { L"clr-", 10, (void*)&ComPlusIL },
    { L"clrnoassembly", 9, (void*)&NoAssembly },
    { L"LN", 9, (void*)&NoAssembly },
    { L"MP", 11, (void*)&MPParams },
    { L"MPlowpri", 9, (void*)&MPLowPriority },
    { L"MPNo", 9, (void*)&MPCancel },
    { L"Msyncerr", 9, (void*)&MPSyncErrors },
    { L"Mdebug", 9, (void*)&MPDebug },
    { L"Mbatch", 9, (void*)&MPAllowBatching },
    { L"doc", 3, (void*)&XMLdocFileName },
    { L"errorreport:prompt", 12, (void*)error_report_prompt },
    { L"errorreport:queue", 12, (void*)error_report_queue },
    { L"errorreport:send", 12, (void*)error_report_send },
    { L"errorreport:none", 12, (void*)error_report_none },
    { 0, 0, 0 },
};

void cc_switches(context_s* ctx)
{
    for (flag_s* f = ctx->flags; f; f = f->next) {
        if (!flag_this_pass(f, &Passinfo[0]))
            continue;
        int done = 0;
        for (const ccswitch_s* s = Ccswitches; !done && s->name; s++) {
            if (f->name[0] != s->name[0] || wcscmp(f->name, s->name))
                continue;
            done = 1;
            if ((s->kind & 8) && !Ccswitches_first)
                continue;
            switch (s->kind & 7) {
            case 1:
                *(int*)s->target = 1;
                break;
            case 2:
                *(int*)s->target = 0;
                break;
            case 3:
                if (f->arg) {
                    if (*(wchar_t**)s->target)
                        xfree(*(wchar_t**)s->target);
                    int n = replaca_strlen(f->arg, ctx);
                    wchar_t* p = (wchar_t*)xnew(n * sizeof(wchar_t) + sizeof(wchar_t));
                    replaca(p, n + 1, f->arg, ctx);
                    *(wchar_t**)s->target = p;
                }
                break;
            case 4:
                ((void (*)(flag_s*))s->target)(f);
                break;
            default:
                if (f->arg)
                    *(int*)s->target = _wtoi(f->arg);
                else
                    *(int*)s->target = -1;
                break;
            }
        }
    }
    Ccswitches_first = 0;
}

wchar_t* complete_filename(wchar_t* spec, wchar_t* name, unsigned n, wchar_t* defext)
{
    int keep = *spec == L'<';
    wchar_t junk[256];
    if (keep)
        spec++;
    wchar_t* p = strrchars(name, L"\\/");
    wchar_t* d;
    if (p && p[1] == 0) {
        d = concat(name, n, defext ? defext : L"%b");
    } else {
        if (!p)
            p = name;
        d = wcsrchr(p, L'.');
        if (d) {
            if (!keep)
                d = junk;
        } else
            d = name + wcslen(name);
    }
    *d++ = L'.';
    while (*spec && *spec != L',')
        *d++ = *spec++;
    *d = 0;
    return spec;
}

void double_percent(wchar_t* dst, const wchar_t* src, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        *dst++ = *src;
        if (*src++ == L'%') {
            *dst++ = L'%';
            i++;
        }
    }
}

flag_s* ldargs(wchar_t** argv, int argc, int* pi)
{
    wchar_t* opt = argv[*pi] + 5;   // past "/link"
    if (*opt)
        appendflag(&Context->flags, newflag(opt, 0, L"C", 8));
    int i = *pi + 1;
    for (wchar_t** pa = &argv[i]; *pa; pa = &argv[++i]) {
        wchar_t* a = argv[i];
        int pct = 0;
        int len = wcslen(a);
        for (wchar_t* p = wcschr(a, L'%'); p; p = wcschr(p + 1, L'%'))
            pct++;
        len += pct;
        flag_s* f;
        wchar_t* q;
        if (wcschr(argv[i], L' ')) {
            q = (wchar_t*)xnew(len * sizeof(wchar_t) + 3 * sizeof(wchar_t));
            q[0] = L'"';
            double_percent(q + 1, argv[i], len);
            q[len + 1] = L'"';
            q[len + 2] = 0;
            f = newflag(q, 0, L"C", 8);
            xfree(q);
        } else {
            if (pct) {
                q = (wchar_t*)xnew(len * sizeof(wchar_t) + sizeof(wchar_t));
                double_percent(q, argv[i], len);
                q[len] = 0;
                f = newflag(q, 0, L"C", 8);
            } else
                f = newflag(argv[i], 0, L"C", 8);
            if (pct)
                xfree(q);
        }
        appendflag(&Context->flags, f);
    }
    *pi = i;
    return 0;
}

// /Tc<file>, /Tp<file>: the file name follows the option or is the next argument
// @ 0x402ac0
static void srcarg(wchar_t** argv, int* pi, const wchar_t* opt, source_type type)
{
    wchar_t* p = argv[(*pi)++];
    p++;    // a separate statement: `+ 1` in the index expression swaps eax/ecx
    for (const wchar_t* q = opt; *q; q++)
        p++;
    if (!*p)
        p = argv[(*pi)++];
    if (!p || !*p)
        cmderr(0x1f44, opt);
    addsource(p, type, 1);
}

// Looks for name in the PATH directories; returns the 1-based index of the directory, the path in buf.
// @ 0x402b10
static int searchpath(const wchar_t* name, int n, wchar_t* buf)
{
    wchar_t* env = 0;
    int count = 0;
    int namelen = wcslen(name);
    _wdupenv_s(&env, 0, L"PATH");
    wchar_t* p = env;
    if (p) {
        while (*p) {
            wchar_t c;
            while ((c = *p) == L' ' || c == L';')
                p++;
            if (!c)
                break;
            count++;
            int len = 0;
            wchar_t* d = buf;
            while (c && c != L';') {
                if (++len < n)
                    *d++ = c;
                c = *++p;
            }
            if (len == 0 || len >= n)
                continue;
            wchar_t last = d[-1];
            if (last != L'\\' && last != L':' && last != L'/') {
                len++;
                *d++ = L'\\';
            }
            if (len + namelen >= n)
                continue;
            wcscpy_s(d, n - (d - buf), name);
            if (_waccess_s(buf, 4) == 0)
                return count;
        }
    }
    free(env);
    *buf = 0;
    return 0;
}

void release_filelife_heap()
{
    VirtualFree(pPCHBaseAddress, 0, MEM_RELEASE);
}

void release_ast_extra_heap()
{
    VirtualFree(pPCHAstExtraBaseAddress, 0, MEM_RELEASE);
}

void reserve_filelife_heap()
{
    wchar_t buf[32];
    if (pPCHBaseAddress)
        return;
    int size = 0x3200000;
    if (Cmd_ScaleMemory) {
        size = (int)(Cmd_ScaleMemory * 52428800.0 / 100.0);
        saved_Cmd_ScaleMemory = Cmd_ScaleMemory;
    }
    pPCHBaseAddress = VirtualAlloc(pPCHDesiredBaseAddress, (size + 0xffff) & 0xffff0000,
                                   MEM_RESERVE | MEM_TOP_DOWN, PAGE_READWRITE);
    if (!pPCHBaseAddress)
        return;
    atexit(release_filelife_heap);
    swprintf(buf, 32, L"0x%p", pPCHBaseAddress);
    appendflag(&Context->flags, newflag(L"zm", buf, L"1PAT", 4));
    if (Cmd_Prefast || Cmd_OldPrefast) {
        size = 0x3200000;
        if (Cmd_ScaleMemory)
            size = (int)(Cmd_ScaleMemory * 52428800.0 / 100.0);
        pPCHAstExtraBaseAddress = VirtualAlloc(0, (size + 0xffff) & 0xffff0000, MEM_RESERVE | MEM_TOP_DOWN,
                                               PAGE_READWRITE);
        if (pPCHAstExtraBaseAddress) {
            atexit(release_ast_extra_heap);
            swprintf(buf, 32, L"0x%p", pPCHAstExtraBaseAddress);
            appendflag(&Context->flags, newflag(L"Azm", buf, L"AT", 4));
        }
    }
}

// @ 0x402d93
static void getversion(HMODULE h, size_t n, wchar_t* buf)
{
    *buf = 0;
    wchar_t path[0x400];
    GetModuleFileNameW(h, path, 0x400);
    DWORD handle;
    DWORD size = GetFileVersionInfoSizeW(path, &handle);
    if (size) {
        void* data = xnew(size);
        if (data) {
            VS_FIXEDFILEINFO* fi;
            UINT len;
            if (GetFileVersionInfoW(path, 0, size, data) && VerQueryValueW(data, L"\\", (void**)&fi, &len)
                && len)
                _snwprintf_s(buf, n, _TRUNCATE, L"%d.%02d.%04d.%d", HIWORD(fi->dwFileVersionMS),
                             LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS),
                             LOWORD(fi->dwFileVersionLS));
            xfree(data);
        }
    }
}

// @ 0x402e67
static int makedir(wchar_t* path)
{
    if (CreateDirectoryW(path, 0))
        return 1;
    if (GetLastError() != ERROR_PATH_NOT_FOUND)
        return 1;
    wchar_t* p = wcsrchr(path, L'\\');
    if (!p)
        return 0;
    *p = 0;
    int r = makedir(path);
    *p = L'\\';
    if (!r)
        return 0;
    return CreateDirectoryW(path, 0);
}

// @ 0x402ebf
static int sqm_write(FILE* f, int id, int a, int b)
{
    sqmrec_s r;
    r.id = id;
    r.a = a;
    r.b = b;
    r.type = 8;
    r.cb = 2;
    return fwrite(&r, 0xc, 1, f) == 1;
}

wchar_t* doexpand(wchar_t* src, wchar_t* dst, unsigned n, const wchar_t* ctx)
{
    wchar_t* xarg = 0;
    *dst = 0;
    wchar_t* d = dst;
    while (*src) {
        switch (*src++) {
        case L',':
        case L'!':
        case L')':
        case L'`':
        case L'|':
            src--;
            goto done;
        case L'*':
            *d = 0;
            if (DefPhase)
                d = concat(dst, n, ctx);
            else
                d = concatmeta(dst, n, ctx);
            break;
        case L'(':
            *d = 0;
            src = xoption(src - 1, d, n - (d - dst), ctx, &xarg);
            d = dst + wcslen(dst);
            break;
        case L'<':
            src = complete_filename(src, dst, n, xarg);
            d = dst + wcslen(dst);
            break;
        case L'\\':
            *d++ = *src++;
            break;
        default:
            *d++ = src[-1];
            break;
        }
    }
done:
    *d = 0;
    return src;
}

// a plain `while (*s)`: the rotated loop's zero-trip `cmp [esi],ax` then depends on the passes[0] store in the
// scheduler's DAG (with `if (*s) do {} while (*s)` it has no memory edge and rises above the store)  [C chk; I the edge]
flag_s* expand(wchar_t* s, flag_s* proto)
{
    wchar_t name[128];
    wchar_t passes[18];
    passes[0] = 0;
    flag_s* list = 0;
    while (*s) {
        {
            int flags = 0;
            wchar_t* p = gobblewhite(s);
            if (!*p)
                break;
            if (*p != L'=' && *p != L'#' && *p != L'-' && *p != L'~' && *p != L'$') {
                wchar_t* d = passes;
                while (*p != L'=' && *p != L'#' && *p != L'-' && *p != L'~' && *p != L'$')
                    *d++ = *p++;
                *d = 0;
            }
            switch (*p) {
            case L'#':
                flags = 8;
                break;
            case L'-':
                flags = 1;
                break;
            case L'~':
                flags = 0x10;
                break;
            }
            s = doexpand(p + 1, name, 0x80, proto->name);
            wchar_t* arg;
            switch (*s) {
            case L'!':
                flags |= 4;
                // fall through
            case L'`':
                s = doexpand(s + 1, Bigbuf, 0x400, proto->arg);
                arg = wcslen(Bigbuf) ? Bigbuf : 0;
                break;
            default:
                arg = 0;
                break;
            }
            if (*s == L',')
                s++;
            appendflag(&list, newflag(name, arg, passes, flags));
        }
    }
    return list;
}

// Matches s against form as the argument of a fake "-I" switch, records the flag in Context->cmdflags and its
// expansion in Context->flags.
// @ 0x40322e
static void addflag(wchar_t* s, const form_s* form)
{
    if (wcsspn(s, L" \t") >= wcslen(s))
        return;
    Fakeargv[1] = s;
    int i = 0;
    flag_s* nf = domatch(form, Fakeargv, countv(Fakeargv), &i);
    if (nf) {
        if (EnableENC) {
            wchar_t* buf = (wchar_t*)xnew(0x800);
            if (canonpath(buf, nf->arg, 0x400)) {
                xfree(nf->arg);
                nf->arg = xstrdup(buf);
            }
            xfree(buf);
        }
        nf->origin = (flag_s*)form;
        appendflag(&Context->cmdflags, nf);
        flag_s* kids = expand(form->expansion, nf);
        flag_s* k = kids;
        do {
            k->origin = nf;
            nf->nkids++;
            k = k->next;
        } while (k);
        appendflag(&Context->flags, kids);
    } else
        cmderr(0);
}

// near miss: aligned 928, register/stack allocation differs throughout (the original keeps the constant 1 in edi
// and spills k*4, i, pa, left); same calls in the same order. The original keeps pf in ebx, recomputed from a spilled
// k*4 each outer pass (ours strength-reduces pf into ebp); k as int/unsigned, `pf = found + k`, `found[k]` without pf
// and a literal trip count all compile identically. Sharing the `*pf = 1; seen = 1` tails of the @file branch through
// gotos (as the original does) is worse (996: it moves esi/ebx roles, and ours then shrinks to 1158 vs 1262 bytes)
// @ 0x403310
static void prescan(wchar_t** argv, int argc)
{
    int found[30];
    FILE* f;
    wchar_t** pa;
    int left;
    wchar_t save;
    unsigned k;
    int i;
    wchar_t* m;
    int nlen;
    wchar_t* line;
    wchar_t* p;
    wchar_t* q;
    int* pf;
    int* var;
    for (k = 0; k < sizeof Early / sizeof Early[0]; k++) {
        nlen = wcslen(Early[k].name);
        pf = &found[k];
        *pf = 0;
        if (argc <= 0)
            continue;
        i = 1;
        pa = argv;
        left = argc;
        do {
            wchar_t* a = *pa;
            if (*a == L'-' || *a == L'/') {
                if (wcsncmp(a + 1, Early[k].name, nlen))
                    goto next;
                var = Early[k].var;
                if (var == &CluiPathFlag) {
                    if (a[4]) {
                        alternate_clui(a + 4);
                        wcsncpy_s(CluiPath, 0x400, a + 4, _TRUNCATE);
                    } else {
                        if (argc <= i)
                            goto on;
                        alternate_clui(pa[1]);
                        wcsncpy_s(CluiPath, 0x400, pa[1], _TRUNCATE);
                    }
                    goto on;
                }
                if (var == &C1astPathFlag || var == &C1xxastPathFlag)
                    goto on;
                if (var == &MspftPathFlag) {
                    if (a[9])
                        wcsncpy_s(MspftPath, 0x400, a + 9, _TRUNCATE);
                    else {
                        if (argc <= i)
                            goto next;
                        wcsncpy_s(MspftPath, 0x400, pa[1], _TRUNCATE);
                    }
                    goto next;
                }
                wchar_t* rest = a + nlen + 1;
                if (!*rest)
                    goto on;
                if (*rest == L'-' && !rest[1]) {
                    *pf = 0;
                    goto seen;
                }
                if (var == &Cmd_ScaleMemory) {
                    *pf = _wtoi(rest);
                    goto seen;
                }
                if (var == &ZXSeen || var == &MPSeen || var == &ComPlusIL || var == &Cmd_Prefast)
                    goto on;
                goto next;
            } else if (*a == L'@') {
                f = _wfsopen(a + 1, L"r,ccs=UNICODE", _SH_DENYNO);
                if (!f)
                    goto next;
                while ((line = read_line(f)) != 0) {
                    for (m = wcsstr(line + 1, Early[k].name); m; m = wcsstr(m + 1, Early[k].name)) {
                        if (m[-1] != L'-' && m[-1] != L'/')
                            continue;
                        if (m != line + 1 && !wcschr(L" \t\"", m[-2]))
                            continue;
                        var = Early[k].var;
                        if (var == &CluiPathFlag) {
                            p = m + wcslen(Early[k].name);
                            while (p < line + 0x3ff && iswspace(*p))
                                p++;
                            q = p;
                            while (q < line + 0x3ff && !iswspace(*q))
                                q++;
                            save = *q;
                            *q = 0;
                            alternate_clui(p);
                            wcsncpy_s(CluiPath, 0x400, p, _TRUNCATE);
                            *q = save;
                            *pf = 1;
                            Early[k].seen = 1;
                        } else if (var == &MspftPathFlag) {
                            p = m + wcslen(Early[k].name);
                            while (p < line + 0x3ff && iswspace(*p))
                                p++;
                            q = p;
                            while (q < line + 0x3ff && !iswspace(*q))
                                q++;
                            save = *q;
                            *q = 0;
                            wcsncpy_s(MspftPath, 0x400, p, _TRUNCATE);
                            *q = save;
                            *pf = 1;
                            Early[k].seen = 1;
                        } else {
                            wchar_t c = m[nlen];
                            if (!c || wcschr(L" \t\"\n\r", c)) {
                                *pf = 1;
                                Early[k].seen = 1;
                            } else if (c == L'-' && (!m[nlen + 1] || wcschr(L" \t\"\n\r", m[nlen + 1]))) {
                                *pf = 0;
                                Early[k].seen = 1;
                            } else if (var == &ZXSeen || var == &MPSeen) {
                                *pf = 1;
                                Early[k].seen = 1;
                            } else if (var == &Cmd_ScaleMemory) {
                                *pf = _wtoi(m + 2);
                                Early[k].seen = 1;
                            }
                        }
                    }
                    free(line);
                }
                fclose(f);
            }
            goto next;
on:
            *pf = 1;
seen:
            Early[k].seen = 1;
next:
            i++;
            pa++;
        } while (--left);
    }
    for (k = 0; k < sizeof Early / sizeof Early[0]; k++) {
        if (Early[k].seen == 1) {
            *Early[k].var = found[k];
            Early[k].seen = 2;
        }
    }
}

void undef_one_stddef(flag_s* f, int warn)
{
    flag_s* kids = expand(L"=D`*,=D`*=?", f);
    flag_s* matched = extractflags(kids, &Context->flags, 0);
    for (flag_s* m = matched; m; m = m->next) {
        if (!(m->flags & 0x81)) {
            m->origin->nkids--;
            if (m->origin->nkids == 0) {
                if (!NoOverrideWarnings && warn)
                    cmdwarn(0x2341, m->origin->name, m->origin->arg, L"U", f->arg);
                freeflag(unlinkflag(&Context->cmdflags, m->origin));
            }
        }
    }
    freeflags(matched);
    freeflags(kids);
}

// `if (opts) for (p = opts; *p; ...)`: p = opts sits in the zero-trip test block, where the scheduler puts the load and
// the test first; `bad` declared inside the if breaks the opts/p priority tie (7/7, rasim need 'opts>p') so opts gets ecx
void configure_asmlist(flag_s* f)
{
    wchar_t* a = f->arg;
    if (!*a)
        return;
    wchar_t* opts = wcschr(a, L' ');
    if (opts)
        *opts++ = 0;
    flag_s* fa = newflag(L"FA", L"?", a, 4);
    flag_s* fn = newflag(L"Fa", L"?", a, 0);
    flag_s* mfa = extractflags(fa, &Context->flags, 0);
    flag_s* mfn = extractflags(fn, &Context->flags, 0);
    if (!mfa) {
        xfree(fa->arg);
        fa->arg = xstrdup(opts);
        mfa = fa;
    } else {
        opts = mfa->arg;
        freeflag(fa);
    }
    if (!mfn) {
        xfree(fn->arg);
        fn->arg = xstrdup(L"%b");
        mfn = fn;
    } else
        freeflag(fn);
    wcscpy(Bigbuf, mfn->arg);
    int cod = 0;
    if (opts) {
        int bad = 0;
        for (wchar_t* p = opts; *p; p++) {
            switch (*p) {
            case L'a':
            case L'b':
            case L's':
            case L'u':
                break;
            case L'c':
                cod = 1;
                break;
            default:
                bad = 1;
                break;
            }
        }
        if (bad)
            cmdwarn(0x2337, L"/FA", opts + 1);
    }
    complete_filename(cod ? L"cod" : L"asm", Bigbuf, 0x400, 0);
    xfree(mfn->arg);
    mfn->arg = xstrdup(Bigbuf);
    appendflag(&Context->flags, mfa);
    appendflag(&Context->flags, mfn);
    *f->arg = 0;
}

void link_dll(flag_s*)
{
    if (!Link_dll_pending)
        return;
    Link_dll_pending = 1;
    DllFlg = 1;
    for (source_s* s = Context->sources; s; s = s->next) {
        if (s->type == 8) {
            flag_s* f = newflag(L"implib\\:", 0, 0, 0);
            flag_s* kids = expand(L"=implib\\::?", f);
            freeflags(extractflags(kids, &Context->flags, 0));
            freeflag(f);
            freeflags(kids);
            return;
        }
    }
}

void debug_link_dll(flag_s* f)
{
    LDdFlg = 1;
    link_dll(f);
}

// For each flag whose form requires one of a ';'-separated list of other flags: when none is present, warn
// and take back the flag's expansion.
// @ 0x403ace
static void check_requires()
{
    for (flag_s* f = Context->cmdflags; f; f = f->next) {
        const form_s* form = (const form_s*)f->origin;
        if (!form || !form->requires || !form->expansion)
            continue;
        wchar_t* list = xstrdup(form->requires);
        wchar_t* item = list;
        wchar_t* next;
        do {
            next = wcschr(item, L';');
            if (next)
                *next++ = 0;
            flag_s* pats = expand(item, f);
            for (flag_s* g = Context->cmdflags; g; g = g->next)
                for (flag_s* p = pats; p; p = p->next)
                    if (flagmatch(g, p))
                        goto found;
            if (!(f->flags & 0x81)) {
                wchar_t* opt = (wchar_t*)xnew(0x50 * sizeof(wchar_t));
                wchar_t* alts = (wchar_t*)xnew(0x50 * sizeof(wchar_t));
                opt[0] = L'/';
                alts[0] = 0;
                wcscpy_s(opt + 1, 0x4f, f->name);
                for (flag_s* g = pats; g; g = g->next) {
                    if (g != pats)
                        if (g->next)
                            wcscat_s(alts, 0x50, get_message(0x78));
                        else
                            wcscat_s(alts, 0x50, get_message(0x79));
                    wcscat_s(alts, 0x50, L"/");
                    wcscat_s(alts, 0x50, g->name);
                }
                cmdwarn(0x232f, opt, alts);
                xfree(alts);
                xfree(opt);
            }
            {
                flag_s* kids = expand(form->expansion, f);
                freeflags(extractflags(kids, &Context->flags, 0));
                freeflags(kids);
            }
found:
            freeflags(pats);
        } while ((item = next) != 0);
        xfree(list);
    }
}

flag_s* Dargs(wchar_t** argv, int argc, int* pi)
{
    wchar_t* p = argv[(*pi)++] + 2;
    if (!*p)
        p = argv[(*pi)++];
    if (!p || !*p)
        cmderr(0x1f44, L"D");
    wchar_t* h = wcschr(p, L'#');
    if (h)
        *h = L'=';
    wchar_t* eq = wcschr(p, L'=');
    int n = !eq ? wcslen(p) : eq - p;
    wchar_t* name = (wchar_t*)xnew(n * sizeof(wchar_t) + sizeof(wchar_t));
    wcsncpy_s(name, n + 1, p, _TRUNCATE);
    flag_s* f = newflag(L"D", name, 0, 0);
    undef_one_stddef(f, 0);
    freeflag(f);
    xfree(name);
    flag_s* d = newflag(L"D", p, 0, 0);
    appendflag(&Context->cmdflags, d);
    flag_s* k = newflag(L"D", p, L"1PATM", 4);
    appendflag(&Context->flags, k);
    k->origin = d;
    d->nkids = 1;
    return 0;
}

flag_s* Uargs(wchar_t** argv, int argc, int* pi)
{
    wchar_t* p = argv[(*pi)++] + 2;
    if (!*p)
        p = argv[(*pi)++];
    if (!p || !*p)
        cmderr(0x1f44, L"D");
    wchar_t* h = wcschr(p, L'#');
    if (h)
        *h = L'=';
    flag_s* f = newflag(L"D", p, 0, 0);
    undef_one_stddef(f, 1);
    freeflag(f);
    return 0;
}

flag_s* tcargs(wchar_t** argv, int argc, int* pi)
{
    srcarg(argv, pi, L"Tc", (source_type)0);
    return 0;
}

flag_s* tpargs(wchar_t** argv, int argc, int* pi)
{
    srcarg(argv, pi, L"Tp", (source_type)1);
    return 0;
}

// near miss: aligned 66, register assignment: the original has name in edi, 0/0x400 in esi, _waccess_s in ebx
// (ours: name esi, 0/0x400 ebx, _waccess_s edi; tried named zero local, int zero, *where=0 first, name copy, char temp for dpart[0], single-exit with one xstrdup)
wchar_t* findpass(const wchar_t* dir, const wchar_t* name, int* where)
{
    wchar_t buf[0x400];
    wchar_t dpart[0x100];
    _wsplitpath_s(name, 0, 0, dpart, 0x100, 0, 0, 0, 0);
    if (dpart[0]) {
        if (wcschr(L"\\/", dpart[0])) {
            *where = _waccess_s(name, 4) == 0;
            return xstrdup(name);
        }
        if (dpart[0] && _waccess_s(name, 4) == 0) {
            *where = 2;
            return xstrdup(name);
        }
    }
    wcsncpy_s(buf, 0x400, dir, 0x3ff - wcslen(name));
    wcscat_s(buf, 0x400, name);
    if (_waccess_s(buf, 4) == 0) {
        *where = 3;
        return xstrdup(buf);
    }
    buf[0] = L'.';
    buf[1] = L'\\';
    buf[2] = 0;
    wcscat(buf, name);
    if (_waccess_s(buf, 4) == 0) {
        *where = 4;
        return xstrdup(buf);
    }
    int n = searchpath(name, 0x400, buf);
    if (n) {
        *where = n + 4;
        return xstrdup(buf);
    }
    *where = 0;
    return xstrdup(name);
}

// The directory part of path (with a trailing separator), allocated
// @ 0x403f92
static wchar_t* dirof(const wchar_t* path)
{
    wchar_t drive[MAX_PATH];
    wchar_t dir[256];
    wchar_t fname[256];
    wchar_t ext[256];
    _wsplitpath_s(path, drive, MAX_PATH, dir, 256, fname, 256, ext, 256);
    int n = wcslen(dir);
    if (n > 0 && dir[n - 1] != L'\\' && dir[n - 1] != L':' && dir[n - 1] != L'/') {
        dir[n] = L'\\';
        dir[n + 1] = 0;
    }
    return xstrdup(wcscat(drive, dir));
}

// The exe choice is written out twice (`else if (!wdll) {exe} else {exe}`): the two arms are merged only by the late
// flow opts, after stack packing, so `dll` has 5 uses when the frame slots are sorted (frame.md rule 6) and gets the
// slot above `where` and the ctx copy. One exe arm gives the same code with those slots permuted.
void acquire_pass(context_s* ctx)
{
    passinfo_s* pass = ctx->pass;
    if (pass->acquired)
        return;
    pass->acquired = 1;
    int where;
    wchar_t* path;
    if (wcschr(pass->exe, L'.'))
        path = findpass(ctx->dir, pass->exe, &where);
    else {
        path = 0;
        where = 0;
    }
    if (where) {
        wchar_t ext[0x100];
        _wsplitpath_s(path, 0, 0, 0, 0, 0, 0, ext, 0x100);
        if (!_wcsicmp(ext, L".dll"))
            pass->isdll = 1;
    } else {
        xfree(path);
        int n = wcslen(pass->exe) + 5;
        wchar_t* name = (wchar_t*)xnew(n * sizeof(wchar_t));
        wcscpy_s(name, n, pass->exe);
        wcscat_s(name, n, L".dll");
        int wdll;
        wchar_t* dll = findpass(ctx->dir, name, &wdll);
        wcscpy_s(name + wcslen(name) - 4, n - wcslen(name) + 4, L".exe");
        int wexe;
        wchar_t* exe = findpass(ctx->dir, name, &wexe);
        if (!wdll && !wexe) {
            xfree(dll);
            xfree(exe);
            path = xstrdup(pass->exe);
        } else if (wdll && (!wexe || wdll <= wexe)) {
            pass->isdll = 1;
            path = dll;
            xfree(exe);
        } else if (!wdll) {
            path = exe;
            xfree(dll);
        } else {
            path = exe;
            xfree(dll);
        }
        xfree(name);
    }
    pass->exe = path;
    if (pass->host)
        pass->host = findpass(ctx->dir, pass->host, &where);
}

// HIWORD/LOWORD (WORD casts) make cl narrow each to a word load from the struct; `>> 16` and `& 0xffff` on the
// DWORD fields keep one dword load per field and split it in registers, as the original does
wchar_t* get_version_string(const wchar_t* name)
{
    DWORD handle;
    Verbuf[0] = 0;
    DWORD size = GetFileVersionInfoSizeW(name, &handle);
    if (!size)
        return Verbuf;
    void* data = xnew(size);
    VS_FIXEDFILEINFO* fi;
    UINT len;
    if (GetFileVersionInfoW(name, 0, size, data) && VerQueryValueW(data, L"\\", (void**)&fi, &len)) {
        unsigned major = fi->dwFileVersionMS >> 16;
        unsigned minor = fi->dwFileVersionMS & 0xffff;
        unsigned build = fi->dwFileVersionLS >> 16;
        unsigned rev = fi->dwFileVersionLS & 0xffff;
        wchar_t num[32];
        num[0] = L' ';
        wcscpy(Verbuf, num + l2a(major, num + 1, 10) - 1);
        wcscat(Verbuf, L".");
        num[0] = L'0';
        wcscat(Verbuf, num + l2a(minor, num + 1, 10) - 1);
        wcscat(Verbuf, L".");
        wcscpy(num, L"0000");
        wcscat(Verbuf, num + l2a(build, num + 4, 10) - 1);
        wcscat(Verbuf, L".");
        l2a(rev, Verbuf + wcslen(Verbuf), 10);
    }
    xfree(data);
    return Verbuf;
}

// @ 0x404348
static void getclrversion()
{
    if (wszVerCLR[0])
        return;
    wcscpy(wszVerCLR, L"-----------");
    HMODULE h = LoadLibraryW(L"mscoree.dll");
    if (!h || h == INVALID_HANDLE_VALUE)
        return;
    typedef HRESULT(__stdcall * shim_t)(LPCWSTR, LPCWSTR, LPVOID, HMODULE*);
    shim_t shim = (shim_t)GetProcAddress(h, "LoadLibraryShim");
    if (!shim)
        return;
    HMODULE jit;
    if (shim(L"mscorjit.dll", 0, 0, &jit) < 0)
        return;
    getversion(jit, 0x400, wszVerCLR);
    FreeLibrary(jit);
}

// near miss: aligned 18, ebx/edi swapped for the wcschr result and the wcschr pointer (as check_compile_collide); p++ / named end / cast / declaration placement tried
// Counts a switch for the SQM log
// @ 0x4043bb
static void sqm_note(const form_s* form, flag_s* f)
{
    wchar_t buf[0x80];
    unsigned bits = form->id;
    unsigned id = bits & 0x1fffffff;
    if (bits & 0x20000000)
        SqmSwitches[id].perfile = 1;
    if (bits & 0x40000000)
        SqmSwitches[id].raw = 1;
    if (bits & 0x80000000) {
        const wchar_t* a = f->arg;
        if (!a) {
            const wchar_t* p = wcschr(form->expansion, L'|') + 1;
            wcsncpy_s(buf, p, wcschr(p, L')') - p);
            a = buf;
        }
        switch (id) {
        case 0x7f:
            if (wcscmp(a, L"0"))
                id = 0x80;
            break;
        case 0xe0:
            id = *a + 0xb0;
            break;
        case 0xe8:
            id = *a + 0xb8;
            break;
        case 0x103:
            switch (*a) {
            case L'1':
                id = 0x105;
                break;
            case L'6':
                id = 0x104;
                break;
            }
            break;
        default:
            switch (*a) {
            case L'1':
                if (a[1])
                    id = 0x119;
                break;
            case L'2':
                id = 0x116;
                break;
            case L'4':
                id = 0x117;
                break;
            default:
                id = 0x118;
                break;
            }
            break;
        }
    }
    SqmSwitches[id].count++;
}

// @ 0x4044f9
static void sqm_log()
{
    int nsrc = 0;
    int ncsrc = 0;
    for (source_s* s = Context->sources; s; s = s->next) {
        nsrc++;
        if (Sourceinfo[s->type].kind == 0)
            ncsrc++;
    }
    if (!nsrc)
        return;
    bool a, optedin;
    if (IsUserOptedIn(L"Software\\Microsoft\\VSCommon\\8.0\\SQM", &a, &optedin) < 0 || !optedin)
        return;
    wchar_t path[0x400];
    if (!ManualSQMLogFile || !canonpath(path, ManualSQMLogFile, 0x400))
        getSqmLogPath(L"Software\\Microsoft\\VSCommon\\8.0\\SQM", path, 0x400);
    makedir(path);
    size_t n = wcslen(path);
    if (n - 1 <= 0x3fd && path[n - 1] != L'\\') {
        path[n] = L'\\';
        path[n + 1] = 0;
    }
    wcscat_s(path, 0x400, L"sqmcpp80.log");
    appendflag(&Context->flags, newflag(L"sqm", path, L"1P", 0));
    if (MPSeen && MP_is_server())
        return;
    FILE* f = OpenClSqmLogFileForWriting(path);
    if (!f)
        return;
    sqm_write(f, 0xd2, IsRunningUnderIDE() ? 1 : 2, ncsrc);
    sqm_write(f, 0xd5, 0x11, ncsrc);
    int i = 1;
    SqmSwitches_t* e = &SqmSwitches[1];
    for (; i < 0x11e; i++, e++) {
        SqmSwitches_t sw = *e;
        if (!sw.count)
            continue;
        int v;
        if (sw.raw)
            v = sw.count;
        else if (sw.perfile)
            v = nsrc;
        else if (!(v = ncsrc))
            continue;
        sqm_write(f, 0xcf, i, v);
    }
    fclose(f);
}

bool isEdevSku()
{
    if (!EdevSkuKnown) {
        EdevSkuKnown = true;
        if (MspftPathFlag || C1astPathFlag || C1xxastPathFlag || Cmd_OldPrefast)
            EdevSku = true;
        else {
            wchar_t* name = Passinfo[4].exe;
            if (name) {
                int where = 0;
                wchar_t buf[0x400];
                size_t n = __min(wcslen(name), 0x3fb);
                wcsncpy_s(buf, 0x400, name, n);
                wcsncpy_s(buf + n, 0x400 - n, L".dll", 5);
                findpass(Context->dir, buf, &where);
                if (!where) {
                    wcsncpy_s(buf + n, 0x400 - n, L".exe", 5);
                    findpass(Context->dir, buf, &where);
                }
                EdevSku = where == 3;
            }
        }
    }
    return EdevSku;
}

int handlematch(wchar_t** argv, int argc, int* pi, int record)
{
    flag_s* kids;
    flag_s* dropped;
    const form_s* form;
    flag_s* m;
    flag_s* pats;
    flag_s* f;
    form = findform(argv, argc, *pi);
    if (!form) {
        appendflag(&Unknown, newflag(argv[*pi], 0, 0, 0));
        (*pi)++;
        return 0;
    }
    f = domatch(form, argv, argc, pi);
    if (f) {
        if (f->flags & 2) {
            appendflag(&Unknown, f);
            return 0;
        }
        if (DefaultsMarked && form->warnid && !(f->flags & 0x80)) {
            cmdwarn(form->warnid, f->name);
            if (form->replacement)
                cmdwarn(0x234c, form->replacement, f->name);
        }
        f->origin = (flag_s*)form;
        if (form->expansion) {
            kids = expand(form->expansion, f);
            if (kids && wcscmp(f->name, L"I") && wcscmp(f->name, L"AI")) {
                dropped = 0;
                m = extractflags(kids, &Context->flags, &dropped);
                if (m) {
                    for (flag_s* g = m; g; g = g->next)
                        RELEASE_ORIGIN(g);
                    freeflags(m);
                    freeflags(dropped);
                }
                flag_s* next;
                for (flag_s* k = kids; k; k = next) {
                    next = k->next;
                    for (flag_s* c = Context->flags; c; c = c->next) {
                        if (flagmatch(k, c) && !wcscmp(k->passes, c->passes) && k->flags == c->flags) {
                            freeflag(unlinkflag(&kids, k));
                            break;
                        }
                    }
                }
            }
        } else
            kids = 0;
        if (form->overrides) {
            pats = expand((wchar_t*)form->overrides, f);
            dropped = 0;
            m = extractflags(pats, &Context->flags, &dropped);
            if (m) {
                for (flag_s* g = m; g; g = g->next) {
                    if (!(g->flags & 0x91)) {
                        if (!NoOverrideWarnings)
                            flagconflict(0x2341, f, g->origin);
                        RELEASE_ORIGIN(g);
                        flag_s* nx;
                        for (flag_s* c = Context->flags; c; c = nx) {
                            nx = c->next;
                            if (c->origin == g->origin)
                                freeflag(unlinkflag(&Context->flags, c));
                        }
                        while (g->next && g->next->origin == g->origin)
                            g = g->next;
                    } else {
                        g->origin->nkids--;
                        if (g->origin->nkids == 0)
                            freeflag(unlinkflag(&Context->cmdflags, g->origin));
                        else if (g->origin->flags & 0x20)
                            g->origin->flags &= ~0x20;
                    }
                }
                freeflags(m);
            }
            freeflags(pats);
            for (flag_s* d = dropped; d; d = d->next) {
                const form_s* df = (const form_s*)d->origin;
                if (df && df->overrides) {
                    flag_s* dd = 0;
                    flag_s* p2 = expand((wchar_t*)df->overrides, d);
                    freeflags(extractflags(p2, &kids, &dd));
                    freeflags(p2);
                    freeflags(dd);
                }
            }
            freeflags(dropped);
        }
        if (form->incompat) {
            pats = expand((wchar_t*)form->incompat, f);
            m = extractflags(pats, &Context->flags, 0);
            if (m) {
                flag_s* nx;
                for (flag_s* g = m; g; g = nx) {
                    nx = g->next;
                    if (!(g->flags & 0x80))
                        flagconflict(0x1f50, f, g->origin);
                    RELEASE_ORIGIN(g);
                }
                freeflags(m);
            }
            freeflags(pats);
        }
        if (record && kids) {
            flag_s* k = kids;
            do {
                k->origin = f;
                f->nkids++;
                k = k->next;
            } while (k);
            appendflag(&Context->cmdflags, f);
            appendflag(&Context->flags, kids);
        }
    }
    if (EnableSqmSwitchLog)
        sqm_note(form, f);
    return 1;
}

// near miss: aligned 181, register allocation (the original keeps p in esi, m in ebx) and the pattern loop layout
// Tried (all byte-identical output, the allocator canonicalises them): `*arg++` split, `p` merged into `arg`, `p += plen`,
// m/p declared at the top in either order, `after = ++p`, `m += 2` out of the for.
// Splits a combined switch (/Ox2, /Zi7, /Zc:wchar_t-,forScope) into one switch per letter and handles each
// @ 0x404c01
static void expand_combo(const combo_s* c, const wchar_t* arg)
{
    wchar_t* fake[2];
    wchar_t key[3];
    fake[1] = 0;
    key[2] = 0;
    wchar_t sw = *arg++;
    key[0] = L'|';
    int plen = wcslen(c->prefix);
    const wchar_t* p = arg + plen;
    while (*p) {
        key[1] = *p;
        const wchar_t* start = p++;
        const wchar_t* after = p;
        const wchar_t* m = wcsstr(c->list, key);
        while (m) {
            for (m += 2; *m != L'|'; m++) {
                wchar_t pc = *m;
                if (!pc)
                    break;
                if (pc == L'#') {
                    while (iswdigit(*p))
                        p++;
                } else if (pc == L'*') {
                    while (*p)
                        p++;
                    break;
                } else if (pc != *p)
                    break;
                else
                    p++;
            }
            if (*m == L'|' || *m == L'-' || !*m) {
                if (!c->commas || *p == L',' || !*p)
                    goto found;
            }
            m = wcsstr(m, key);
            if (m)
                p = after;
        }
        if (c->commas)
            while (*p != L',' && *p)
                p++;
found:
        int n = p - start;
        int len = n + plen + 2;
        wchar_t* buf = (wchar_t*)xnew(len * sizeof(wchar_t));
        buf[0] = sw;
        wcsncpy_s(buf + 1, len - 1, c->prefix, plen);
        wcsncpy_s(buf + 1 + plen, len - plen - 1, start, n);
        buf[len - 1] = 0;
        int k = 0;
        fake[0] = buf;
        handlematch(fake, countv(fake), &k, 1);
        xfree(buf);
        if (*p == L',')
            p++;
    }
}

// inlined into parse_args: the early return lays the found case out of line
static inline const combo_s* findcombo(const wchar_t* s)
{
    for (int k = 0; Combos[k].list; k++)
        if (isprefix(Combos[k].prefix, s))
            return &Combos[k];
    return 0;
}

// @ 0x404dcd
static void parse_args(wchar_t** argv, int argc)
{
    int i = 0;
    while (i < argc) {
        wchar_t* a = argv[i];
        if (*a == L'@') {
            respfile(a + 1, 0);
            i++;
            continue;
        }
        int before = SourceCount;
        if (*a != L'-' && *a != L'/') {
            addsource(argv[i], source(a), 0);
            i++;
        } else {
            const combo_s* c = findcombo(a + 1);
            if (c && argv[i][wcslen(c->prefix) + 1])
                expand_combo(c, argv[i++]);
            else
                handlematch(argv, argc, &i, 1);
            if (SourceCount && before == SourceCount)
                Switch_after_source = 1;
        }
        if (Switch_after_source && before != SourceCount && !Late_warned) {
            cmdwarn(0x2342);
            Late_warned = 1;
        }
    }
}

// Adds a /I for each directory in %INCLUDE%
// @ 0x404f06
static void include_env()
{
    wchar_t* env = 0;
    wchar_t* argv[2] = { L"-I", 0 };
    if (!DefInclude)
        return;
    _wdupenv_s(&env, 0, L"INCLUDE");
    if (!env)
        return;
    wchar_t* cur = env;
    const form_s* form = findform(argv, countv(argv), 0);
    for (wchar_t* p = wcschr(cur, L';'); p; p = wcschr(cur, L';')) {
        *p = 0;
        addflag(cur, form);
        *p = L';';
        cur = p + 1;
    }
    addflag(cur, form);
    free(env);
}

void prefast_init()
{
    if (Cmd_OldPrefast)
        MaxBatchId = 0;
    if (!Cmd_Prefast)
        return;
    if (!isEdevSku()) {
        Cmd_Prefast = 0;
        cmdwarn(0x2350);
        return;
    }
    if (ZXSeen) {
        Cmd_Prefast = 0;
        return;
    }
    Passinfo[3].active = 1;
    Passinfo[4].active = 1;
    wchar_t guid[] = L"{1F7B090C-16DB-4822-966A-A93D26ED4681}";
    if (!Cmd_Nopft) {
        appendflag(&Context->flags, newflag(L"ACf", guid, L"AT", 4));
        appendflag(&Context->flags, newflag(L"ACp", MspftPath, L"AT", 4));
    }
    appendflag(&Context->flags, newflag(L"Alint", 0, L"AT", 4));
    appendflag(&Context->flags, newflag(L"D_PREFAST_", 0, L"AT", 4));
    appendflag(&Context->flags, newflag(L"Analyze", 0, L"1PAT", 4));
}

void build_context(const wchar_t* name, context_s* ctx)
{
    memset(ctx, 0, sizeof(context_s));
    ctx->dir = dirof(name);
}

void LOGO(int)
{
    size_t len = wcslen(VersionNumber);
    int trimmed = 0;
    if (len > 2 && VersionNumber[len - 2] == L'.' && VersionNumber[len - 1] == L'0') {
        trimmed = 1;
        VersionNumber[len - 2] = 0;
    }
    if (ComPlusIL) {
        print(2, get_message(0x86), VersionNumber);
        getclrversion();
        print(2, get_message(0x87), wszVerCLR);
    } else
        print(2, get_message(0x91), VersionNumber);
    print(2, get_message(0x6b));
    if (trimmed)
        VersionNumber[len - 2] = L'.';
}

// near miss: aligned 28, the !feof error call is laid out inline (fall-through) in the original; tried: if(feof){ok}else err, early return, err inside the lock scope, loop errors as goto to the feof one (all 28 or worse)
// Reads a response file (@file): each line is split into arguments and parsed; with echo, only printed
// @ 0x40518e
static void respfile(const wchar_t* name, int echo)
{
    int size = 0x400;
    if (++Resp_depth > 13)
        cmderr(0x1f63, name);
    FILE* f = _wfsopen(name, L"r,ccs=UNICODE", _SH_DENYNO);
    if (!f)
        cmderr(0x1f56, name);
    wchar_t* line = (wchar_t*)xnew(size * sizeof(wchar_t));
    {
        CConsoleLock lock;
        long pos = ftell(f);
        while (fgetws(line, size, f)) {
            size_t len;
            while ((len = wcslen(line)) == size - 1 && line[len - 1] != L'\n') {
                fseek(f, pos, SEEK_SET);
                size *= 2;
                if (size <= 0)
                    cmderr(0x1f62, name);
                xfree(line);
                line = (wchar_t*)xnew(size * sizeof(wchar_t));
                if (!fgetws(line, size, f))
                    cmderr(0x1f62, name);
            }
            if (echo)
                print(2, L"%s", line);
            else {
                if (line[len - 1] == L'\n')
                    line[len - 1] = 0;
                if (!Nologo) {
                    print(2, Resp_first ? L"cl " : L"   ");
                    print(2, L"%s\n", line);
                    Resp_first = 0;
                    RespEcho = 1;
                }
                wchar_t** v = sztoszv(line, 1);
                if (v) {
                    parse_args(v, countv(v));
                    xfree(v[0]);
                    xfree(v);
                }
            }
            pos = ftell(f);
        }
    }
    if (!feof(f))
        cmderr(0x1f62, name);
    fclose(f);
    xfree(line);
    Resp_depth--;
}

void display_pass_info_line(const wchar_t* name, int width)
{
    print(2, L" %s: ", name);
    int len = wcslen(name);
    if (len < width) {
        int n = width - len;
        do
            print(2, L" ");
        while (--n);
    }
    print(2, L"%s %s\n", get_message(0x6f), get_version_string(name));
}

// /Bv: the version of each pass
// @ 0x4053cd
static void dump_pass_info()
{
    int width = 0;
    CConsoleLock lock;
    wchar_t pdbpath[0x400];
    wchar_t mspft[0x400];
    pdbpath[0] = 0;
    HMODULE h = LoadLibraryW(L"mspdb80.dll");
    if (h)
        width = GetModuleFileNameW(h, pdbpath, 0x400);
    mspft[0] = 0;
    if (Cmd_Prefast && !Cmd_Nopft) {
        int where;
        wchar_t* p = findpass(Context->dir, MspftPath, &where);
        if (where) {
            wcscpy_s(mspft, 0x400, p);
            int n = wcslen(p);
            if (n > width)
                width = n;
        }
        xfree(p);
    }
    if (!hUIModule) {
        CluiPath[0] = 0;
        hUIModule = LoadCLUI(CluiPath, 0x400);
    }
    if (hUIModule) {
        int n = wcslen(CluiPath);
        if (n > width)
            width = n;
    }
    print(2, get_message(0x6e));
    int i;
    for (i = 0; i < 10; i++) {
        passinfo_s* p = &Passinfo[i];
        const wchar_t* path;
        if (!p->exe) {
            if (p->id != L'D')
                continue;
            path = fullccpath();
        } else {
            if (!Cmd_Prefast && wcschr(L"AT", p->id))
                continue;
            Context->pass = p;
            acquire_pass(Context);
            path = p->exe;
            if (!path)
                cmderr(0x1f6a);
        }
        int n = wcslen(path);
        if (n > width)
            width = n;
    }
    width = __max((int)wcslen(get_message(0x88)), width);
    for (i = 0; i < 10; i++) {
        passinfo_s* p = &Passinfo[i];
        const wchar_t* path;
        if (!p->exe) {
            if (p->id != L'D')
                continue;
            path = fullccpath();
        } else {
            if (!Cmd_Prefast && wcschr(L"AT", p->id))
                continue;
            if (p->id == L'U' || p->id == L'V')
                continue;
            path = p->exe;
        }
        display_pass_info_line(path, width);
    }
    if (pdbpath[0])
        display_pass_info_line(pdbpath, width);
    if (mspft[0])
        display_pass_info_line(mspft, width);
    display_pass_info_line(CluiPath, width);
    if (ComPlusIL) {
        getclrversion();
        print(2, L" %s: ", get_message(0x88));
        int len = wcslen(get_message(0x88));
        if (len < width) {
            int n = width - len;
            do
                print(2, L" ");
            while (--n);
        }
        print(2, L"Version  %s \n", wszVerCLR);
    }
    print(2, L"\n");
}

#define PRINT_ENV(label, name)          \
    print(2, label);                    \
    env = 0;                            \
    _wdupenv_s(&env, 0, name);          \
    if (env) {                          \
        print(2, L"%s", env);           \
        free(env);                      \
    }

// /Bz: prints a makefile that reproduces this compile
// @ 0x405683
static void print_repro(wchar_t** argv, int argc)
{
    wchar_t* resp[32];
    wchar_t* env;
    wchar_t cwd[0x400];
    CConsoleLock lock;
    print(2, L"all:\n");
    if (!_wgetcwd(cwd, 0x400))
        wcscpy(cwd, L"unknown working directory");
    print(2, L"\t@cd %s\n", cwd);
    PRINT_ENV(L"\t@set INCLUDE=", L"INCLUDE");
    PRINT_ENV(L"\n\t@set LIB=", L"LIB");
    PRINT_ENV(L"\n\t@set CL=", L"CL");
    PRINT_ENV(L"\n\t@set _CL_=", L"_CL_");
    PRINT_ENV(L"\n\t@set LINK=", L"LINK");
    print(2, L"\n\t%s", fullccpath());
    int nresp = 0;
    for (int i = 0; i < argc; i++) {
        wchar_t** pa = &argv[i];
        if (**pa == L'@') {
            if (nresp < 32) {
                print(2, L" @<<");
                resp[nresp++] = *pa + 1;
            } else
                print(2, L"\nWARNING: too many response files\n");
        } else
            print(2, L" %s", *pa);
    }
    print(2, L"\n");
    int k;
    for (k = 0; k < nresp; k++) {
        respfile(resp[k], 1);
        print(2, L"<<\n");
    }
    if (k)
        print(2, L"\n");
}

__declspec(noreturn) void usage()
{
    LOGO(0);
    print(1, get_message(0x69));
    exit(0);
}

// near miss: aligned 304, frame 0x7c vs 0x68 and register allocation: the original keeps the constant 4 in edi across
// the sources loop (`s->type = 4`, `pp++`) and spills `forced` to a stack slot, and homes the `u` loop variable (5 dead
// loop-variable slots, ours 4). Tried with no effect: hoisting clv/clc/cl2v/cl2c/clenv/code in several orders, `forced`
// as int/unsigned/enum/char, if-chain (393) and permuted switch for `forced`, while-form of the `u` loop (440),
// declaring `u`/`s` outside their for loops, `u->arg != 0` spellings
int wmain(int argc, wchar_t** argv, wchar_t** envp)
{
    wchar_t* clenv = 0;
    wchar_t* clenv2 = 0;
    DWORD code;
    ErrorReportingInitialize();
    ErrorReportingSetMode((ErrorReportingMode)2);
    ErrorReportingSetDlls(ErrorReportingDlls);
    ErrorReportingSetFormalAppName(get_message(0x8b));
    setlocale(LC_ALL, "");
    SetErrorMode(SEM_FAILCRITICALERRORS);
    __try {
        OS_init();
        if (MP_is_server())
            MP_get_mutex();
        _wdupenv_s(&clenv, 0, L"CL");
        _wdupenv_s(&clenv2, 0, L"_CL_");
        wchar_t** clv = sztoszv(clenv, 1);
        int clc = countv(clv);
        wchar_t** cl2v = sztoszv(clenv2, 1);
        int cl2c = countv(cl2v);
        free(clenv);
        clenv = 0;
        free(clenv2);
        clenv2 = 0;
        argv[0] = fullccpath();
        build_context(argv[0], Context);
        if (argc == 1 && clc == 0)
            usage();
        prescan(clv, clc);
        prescan(argv + 1, argc - 1);
        prescan(cl2v, cl2c);
        if (!Nologo && !MP_is_server())
            LOGO(0);
        prefast_init();
        reserve_filelife_heap();
        create_crypto_context();
        if (PrintReproInfo)
            print_repro(argv + 1, argc - 1);
        check_help(argc, argv);
        parse_args(Defaults, 0x18);
        mark_defaults();
        DefPhase = 0;
        EnableSqmSwitchLog = 1;
        if (clc > 0 && !ZXSeen)
            parse_args(clv, clc);
        if (argc > 1)
            parse_args(argv + 1, argc - 1);
        if (cl2c > 0)
            parse_args(cl2v, cl2c);
        EnableSqmSwitchLog = 0;
        if (RespEcho)
            print(2, L"\n");
        check_requires();
        cc_switches(Context);
        if (DumpPassInfo)
            dump_pass_info();
        if (Help)
            help();
        if (Verbose)
            MinimalRebuild = 0;
        if (ComPlusIL) {
            getclrversion();
            if (wszVerCLR[0] >= L'0' && wszVerCLR[0] <= L'9') {
                appendflag(&Context->flags, newflag(L"clrver", wszVerCLR, L"1PAT", 4));
                int v0 = -1, v1 = -1, v2 = -1, v3 = -1;
                swscanf_s(wszVerCLR, L"%d.%d.%d.%d", &v0, &v1, &v2, &v3);
                wchar_t def[0x40];
                swprintf_s(def, 0x40, L"__CLR_VER=%d%02d%05d", v0, v1, v2);
                appendflag(&Context->flags, newflag(L"D", def, L"1PAT", 4));
            }
        }
        if (!CrtName) {
            wchar_t** defs;
            if (ComPlusIL)
                defs = LDdFlg ? DllDefaultsDebug : DllDefaults;
            else
                defs = LDdFlg ? MultiThreadLibDefaultsDebug : MultiThreadLibDefaults;
            parse_args(defs, countv(defs));
        }
        if (EnableENC && IncrementalCompile) {
            int save = NoOverrideWarnings;
            int k = 0;
            NoOverrideWarnings = 1;
            handlematch(Gi_argv, countv(Gi_argv), &k, 0);
            NoOverrideWarnings = save;
            IncrementalCompile = 0;
        }
        if (EncEventName) {
            if (SourceCount >= 2)
                cmderr(0x1f64, L"ZX", EncEventName);
            NoMinRebuildAnalysis = 1;
        }
        if (ErrorReportingGetMode() == 3 && !ErrorReportingCheckOptIn())
            cmdwarn(0x2354, L"http://go.microsoft.com/fwlink/?LinkId=42039");
        if (PdbNameLTCG && PdbName && !wcscmp(PdbNameLTCG, PdbName))
            cmderr(0x1f69, PdbName);
        include_env();
        if (!Context->tmpname)
            Context->tmpname = get_ilfile();
        else
            BatchPassOK = 0;
        for (flag_s* u = Unknown; u; u = u->next) {
            if (u->arg) {
                int n = wcslen(u->arg) + wcslen(u->name) + 2;
                wchar_t* buf = (wchar_t*)xnew(n * sizeof(wchar_t));
                wchar_t* p = append(buf, n, u->name);
                append(p, n - (p - buf), u->arg);
                cmdwarn(0x232a, buf);
                xfree(buf);
            } else
                cmdwarn(0x232a, u->name);
        }
        if (!Context->sources)
            cmderr(0x1f43);
        int forced;
        if (!ForceType)
            forced = 10;
        else {
            switch (*ForceType) {
            case L'C':
                forced = 0;
                break;
            case L'O':
                forced = 4;
                break;
            default:
                forced = 1;
                break;
            }
        }
        for (source_s* s = Context->sources; s; s = s->next) {
            if (forced != 10 && !s->f18) {
                s->type = (source_type)forced;
                s->f18 = 1;
            } else if (s->type == 10) {
                if (Preprocess)
                    s->type = (source_type)0;
                else {
                    s->type = (source_type)4;
                    cmdwarn(0x2340, s->name);
                }
            }
            for (const pass_type* pp = Sourceinfo[s->type].passes;; pp++) {
                if (*pp == 10) {
                    cmdwarn(0x2343, s->name);
                    break;
                }
                if (Passinfo[*pp].active)
                    break;
            }
            if (!AllowCwithCLR && ComPlusIL && s->type == 0 && !Preprocess)
                cmderr(0x1f6d, s->name);
            if (ZgFlag && s->type == 1 && !Preprocess)
                cmderr(0x1f6e, s->name);
        }
        sqm_log();
        redirect();
        setlocale(LC_ALL, "C");
        if (saved_Cmd_ScaleMemory != Cmd_ScaleMemory)
            cmderr(0);
        if (MP_is_server())
            MP_server_main();
        else {
            int n = 0;
            for (source_s* s = Context->sources; s; s = s->next)
                n++;
            if (MPSeen && (MPDebug || n >= 2)) {
                if (MPCancel) {
                    MPCount = -1;
                    cmdwarn(0x2346);
                    compile(Context);
                } else {
                    if (!MPParams) {
                        SYSTEM_INFO si;
                        GetSystemInfo(&si);
                        MPCount = si.dwNumberOfProcessors;
                    } else
                        MPCount = _wtoi(MPParams);
                    if (MPCount > n)
                        MPCount = n;
                    MP_main();
                }
            } else {
                MPCount = -1;
                compile(Context);
            }
        }
        Context->source = 0;
        if (!Action)
            cmdwarn(0x233d);
    } __except (failure_filter(code = GetExceptionCode(), GetExceptionInformation(), argv[0])) {
        if (code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_STACK_OVERFLOW) {
            print(2, get_message(0x1f5e), argv[0]);
            print(2, L"\n");
            done(2);
        }
    }
    done(Nerrors ? 2 : 0);
}
