// cl.exe util.obj (F:\SP\vctools\compiler\cl\tn386\releaseX86\util.obj)
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include <conio.h>
#include <io.h>
#include <sys/timeb.h>
#include <stdarg.h>
#include <stdio.h>
#include <windows.h>
#include <wincrypt.h>

__declspec(noreturn) void cmderr(unsigned id, ...);
int screen_length();
wchar_t* format(int* len, const wchar_t* fmt, va_list args);
void _write_helper(int fd, const wchar_t* s, int len);
void do_rm_il(int keep);
void done(int code);
int IsOutputToConsole(HANDLE h);
int IsRunningUnderIDE(HANDLE* h);
int l2a(unsigned long v, wchar_t* out, int radix);
wchar_t* realloc_buf(wchar_t* buf, unsigned len, unsigned newlen);

// Shared driver types (partial layouts, from the offsets used here; reconcile with the other modules' headers)
struct passinfo_s {             // 0x24 bytes; Passinfo[10] at 0x417950
    int f0, f4, f8, fc;
    HMODULE hmod;               // 0x10
    int f14, f18, f1c, f20;
};
struct ilnode_s {               // list of IL file name stems (Context->ilfiles)
    ilnode_s* next;
    wchar_t* name;
};
struct context_s {
    int f0, f4;
    passinfo_s* pass;           // 0x08
    int fc;
    ilnode_s* ilfiles;          // 0x10
    int f14, f18;
    wchar_t* ilname;            // 0x1c  current IL stem (%t)
    wchar_t* ilbase;            // 0x20
};
struct ilsuffix_s {             // Il_suffix[] at 0x4127c0, terminated by a null suffix
    const wchar_t* suffix;
    int shared;                 // nonzero: one file per IL stem
};
extern const ilsuffix_s Il_suffix[];
extern int Keepfiles;           // 0x419184
extern int Preprocess;          // 0x41918c
wchar_t* replaca(wchar_t* dst, unsigned n, const wchar_t* fmt, context_s* ctx);
extern context_s* Context;      // 0x417030
extern passinfo_s Passinfo[];   // 0x417950
extern int Cmd_Prefast;         // 0x4191a0
extern int Verbose;             // 0x419e54
extern unsigned long g_hCryptProv;  // 0x419e80
extern int Nologo;              // 0x419178
extern HANDLE g_hMutex;         // 0x41aaf0 (mpcl)
HINSTANCE hUIModule;            // 0x419ff8  clui.dll, the message resources
wchar_t CluiPath[0x400];        // 0x419650
HINSTANCE LoadCLUI(wchar_t* path, unsigned cch);
int IsRunningUnderIDE();        // clmain.obj overload: no out parameter
bool isEdevSku();               // clmain.obj

// Serialises console output between /MP processes (clmain.obj; the destructor is inline)
class CConsoleLock {
public:
    CConsoleLock();
    ~CConsoleLock() { if (m_locked) ReleaseMutex(g_hMutex); }
    bool m_locked;
};
enum { PASS_C1AST = 3 };        // Passinfo[3]: the /analyze front end (c1ast.dll)

static struct __timeb64 starttime;   // 0x419fe8
static struct __timeb64 endtime;     // 0x419fd8

wchar_t* gobblewhite(wchar_t* p)
{
    while (*p && iswspace(*p))
        p++;
    return p;
}

wchar_t* concat(wchar_t* dst, size_t n, const wchar_t* src)
{
    if (src)
        wcscat_s(dst, n, src);
    return dst + wcslen(dst);
}

wchar_t* append(wchar_t* dst, size_t n, const wchar_t* src)
{
    if (src)
        wcscpy_s(dst, n, src);
    return dst + wcslen(dst);
}

wchar_t* strrchars(wchar_t* s, const wchar_t* set)
{
    wchar_t* r = 0;
    for (; *set; set++) {
        wchar_t* p = wcsrchr(s, *set);
        if (p && (!r || p > r))
            r = p;
    }
    return r;
}

wchar_t* xstrdup(const wchar_t* s)
{
    if (!s)
        return 0;
    wchar_t* p = _wcsdup(s);
    if (!p)
        cmderr(0);
    return p;
}

void xfree(void* p)
{
    if (p)
        free(p);
}

int IsRunningUnderIDE(HANDLE* pid)
{
    wchar_t buf[64];
    if (GetEnvironmentVariableW(L"VS_UNICODE_OUTPUT", 0, 0)) {
        GetEnvironmentVariableW(L"VS_UNICODE_OUTPUT", buf, 64);
        *(int*)pid = _wtoi(buf);
        return 1;
    }
    return 0;
}

int IsOutputToConsole(HANDLE h)
{
    DWORD mode;
    if ((GetFileType(h) & ~FILE_TYPE_REMOTE) != FILE_TYPE_CHAR)
        return 0;
    return GetConsoleMode(h, &mode) != 0;
}

int nextbase(int base)
{
    if (base == 1)
        return 2;
    return base == 2 ? 3 : 1;
}

int initscreenline()
{
    if (_isatty(1)) {
        if (screen_length() - 1 > 1)
            return screen_length() - 1;
        return 1;
    }
    return 0x7fffffff;
}

void starttiming()
{
    _ftime64_s(&starttime);
}

void* xnew(size_t n)
{
    void* p = malloc(n);
    if (!p)
        cmderr(0);
    return p;
}

wchar_t* catinate(wchar_t* a, wchar_t* b)
{
    size_t n = wcslen(a) + 1 + wcslen(b);
    wchar_t* p = (wchar_t*)xnew(n * sizeof(wchar_t));
    wcscpy_s(p, n, a);
    wcscat_s(p, n, b);
    return p;
}

void print(int fd, const wchar_t* fmt, ...)
{
    int len;
    wchar_t* s = format(&len, fmt, (va_list)(&fmt + 1));
    _write_helper(fd, s, len);
    xfree(s);
}

void vprint(int fd, const wchar_t* fmt, va_list args)
{
    int len;
    wchar_t* s = format(&len, fmt, args);
    _write_helper(fd, s, len);
    xfree(s);
}

void echofprintf(FILE* f, const wchar_t* fmt, ...)
{
    int len;
    wchar_t* s = format(&len, fmt, (va_list)(&fmt + 1));
    if (f)
        fputws(s, f);
    if (Verbose)
        _write_helper(2, s, len);
    xfree(s);
}

void rm_il(int keep)
{
    do_rm_il(keep);
    if (Cmd_Prefast) {
        passinfo_s* save = Context->pass;
        Context->pass = &Passinfo[PASS_C1AST];
        do_rm_il(keep);
        Context->pass = save;
    }
}

void done(int code)
{
    rm_il(0);
    for (int i = 0; i < 10; i++)
        if (Passinfo[i].hmod)
            FreeLibrary(Passinfo[i].hmod);
    if (g_hCryptProv)
        CryptReleaseContext(g_hCryptProv, 0);
    exit(code);
}

wchar_t* realloc_buf(wchar_t* buf, unsigned len, unsigned newlen)
{
    if (newlen > len) {
        wchar_t* p = (wchar_t*)xnew(newlen * sizeof(wchar_t));
        memcpy(p, buf, len * sizeof(wchar_t));
        xfree(buf);
        return p;
    }
    cmderr(0);
}

// The original falls through into `return L""` and jumps to `return p + 1` (jne): `do { if (..) break; ...; return
// p + 1; } while (0); return L"";`. The last `if (!*p) break;` is a branch over a goto, so by the DFS rule (layout.md
// 2) the goto's target, `return L""`, is laid out before the branch target. Nested ifs, &&, ternary, a result local
// and `if (!*p) goto none;` all put `return p + 1` first.
const wchar_t* get_message(unsigned id)
{
    if (!hUIModule) {
        CluiPath[0] = 0;
        hUIModule = LoadCLUI(CluiPath, 0x400);
        if (!hUIModule) {
            print(1, L"fatal error C1510: Cannot load language resource clui.dll.\n");
            done(4);
        }
    }
    HRSRC r = FindResourceW(hUIModule, MAKEINTRESOURCEW((id >> 4) + 1), MAKEINTRESOURCEW(6) /* RT_STRING */);
    do {
        if (!r)
            break;
        const wchar_t* p = (const wchar_t*)LoadResource(hUIModule, r);
        if (!p)
            break;
        for (unsigned i = id & 15; i; i--)
            p += *p + 1;
        if (!*p)
            break;
        return p + 1;
    } while (0);
    return L"";
}

void cmderr(unsigned id, ...)
{
    if (!id)
        id = 8000;
    const wchar_t* msg = get_message(id);
    {
        CConsoleLock lock;
        print(2, get_message(103), L"error", id);
        vprint(2, msg, (va_list)(&id + 1));
        print(2, L"\n");
    }
    done(2);
}

void cmdwarn(int id, ...)
{
    const wchar_t* msg = get_message(id);
    CConsoleLock lock;
    print(2, get_message(103), L"warning", id);
    vprint(2, msg, (va_list)(&id + 1));
    print(2, L"\n");
}

void incrementscreenline()
{
    static int line = Nologo ? 1 : 4;
    static int maxline = initscreenline();
    if (!line) {
        print(1, get_message(0x71));
        wint_t c;
        do
            c = fgetwc(stdin);
        while (c != L'\n' && c != WEOF);
    }
    line = (line + 1) % maxline;
}

int strqlen(const wchar_t* s)
{
    // Comparisons written as subtractions (c - L'"' == 0) give the original's lea/add + test; `==` gives cmp
    int bs = 0;
    int len = 0;
    int space = 0;
    for (; *s; s++) {
        if (iswspace(*s))
            space = 1;
        int c = *s;
        if (c - L'"' == 0)
            len += bs + 1;
        bs = c - L'\\' ? 0 : bs + 1;
        len++;
    }
    if (space)
        len += bs + 2;
    return len;
}

void rm_one_il(int i)
{
    wchar_t name[1024];
    if (wcslen(Context->ilbase) + 10 < 1024) {
        replaca(name, 1024, L"%t", Context);
        wcscat_s(name, 1024, Il_suffix[i].suffix);
        _wunlink(name);
        return;
    }
    cmderr(0);
}

// Arm order matters for which copy of the shared `rm_one_il(i)` call survives tail merging: the `ilname = 0` arm is
// the last else (its copy falls through into the kept call), and the list loop is the `if (ilfiles)` arm.
void do_rm_il(int all)
{
    if (!Keepfiles && Context->ilbase) {
        wchar_t* save = Context->ilname;
        for (int i = 0; Il_suffix[i].suffix; i++) {
            if (all) {
                if (Il_suffix[i].shared)
                    rm_one_il(i);
            } else if (Il_suffix[i].shared) {
                if (save) {
                    if (Context->ilfiles) {
                        for (ilnode_s* n = Context->ilfiles; n; n = n->next) {
                            Context->ilname = n->name;
                            rm_one_il(i);
                        }
                    } else {
                        Context->ilname = save;
                        rm_one_il(i);
                    }
                }
            } else {
                Context->ilname = 0;
                rm_one_il(i);
            }
        }
        Context->ilname = save;
    }
}

wchar_t* canonpath(wchar_t* buf, const wchar_t* path, unsigned n)
{
    wchar_t* tmp = (wchar_t*)xnew(n * sizeof(wchar_t));
    wcscpy_s(tmp, n, path);
    for (wchar_t* p = wcschr(tmp, L'/'); p; p = wcschr(p, L'/'))
        *p++ = L'\\';
    wchar_t* r = _wfullpath(buf, tmp, n);
    xfree(tmp);
    return r;
}

// Splits a command line into an argv vector using the CRT's quote/backslash rules. A first pass copies the
// tokens into one buffer as NUL-terminated strings; a second builds the pointer array. With `fixup` set the
// quotes are dropped and the backslashes before them halved; otherwise they are kept.
// matched: out/buf as two variables (buf = out copy after the call), copy=1 before nq=0, `p++; bs++` in the
// backslash loop, and the fills as `for (i = n; i; i--) *out++ = c` under `if (n)`.
wchar_t** sztoszv(wchar_t* s, int fixup)
{
    int count = 0;
    int inquote = 0;
    if (!s)
        return 0;
    wchar_t* p = gobblewhite(s);
    if (!*p)
        return 0;
    wchar_t* out = (wchar_t*)xnew((wcslen(p) + 1) * sizeof(wchar_t));
    wchar_t* buf = out;
    int copy;
    int nq;
    for (; *p; p = gobblewhite(p)) {
        for (;;) {
            copy = 1;
            nq = 0;
            unsigned bs = 0;
            while (*p - L'\\' == 0) {
                p++;
                bs++;
            }
            if (*p - L'"' == 0) {
                if ((bs & 1) == 0) {
                    if (inquote && p[1] - L'"' == 0) {
                        p++;
                        if (!fixup)
                            nq = 1;
                    } else
                        copy = !fixup;
                    inquote = !inquote;
                }
                if (fixup)
                    bs >>= 1;
            }
            if (bs) {
                for (unsigned i = bs; i; i--)
                    *out++ = L'\\';
            }
            if (nq) {
                for (int i = nq; i; i--)
                    *out++ = L'"';
            }
            if (!*p || (!inquote && iswspace(*p)))
                break;
            if (copy)
                *out++ = *p;
            p++;
        }
        *out++ = 0;
        count++;
    }
    wchar_t** argv = (wchar_t**)xnew(count * sizeof(wchar_t*) + sizeof(wchar_t*));
    int n = 0;
    p = buf;
    while (count--) {
        p = gobblewhite(p);
        if (*p)
            argv[n++] = p;
        p += wcslen(p) + 1;
    }
    argv[n] = 0;
    return argv;
}

wchar_t* concatmeta(wchar_t* dst, unsigned n, const wchar_t* src)
{
    // matched by sweep: `n <= len` (not `len >= n`) and p computed before `n -= len`, together
    if (!dst || n <= 0)
        cmderr(0);
    size_t len = wcslen(dst);
    if (n <= len)
        cmderr(0);
    wchar_t* p = dst + len;
    n -= len;
    if (src) {
        while (*src && n > 0) {
            *p++ = *src;
            n--;
            if (*src == L'%' && n > 0) {
                *p++ = L'%';
                n--;
            }
            src++;
        }
        if (n == 0)
            cmderr(0);
        *p = 0;
    }
    return p;
}

void check_bufsize(wchar_t* buf, unsigned size, unsigned need, wchar_t** pbuf, unsigned* psize, wchar_t** pcur)
{
    unsigned used = *pcur - buf;
    unsigned total = need + used;
    if (total < used)
        cmderr(8042);
    unsigned req = total + 2;
    if (req < total)
        cmderr(8042);
    if (req > size) {
        unsigned newsize = size;
        do {
            newsize *= 2;
            if (newsize < size)
                newsize = req;
        } while (req > newsize);
        if (!(*pbuf = realloc_buf(buf, size, newsize)))
            cmderr(8042);
        if (used < newsize) {
            *pcur = *pbuf + used;
            *psize = newsize;
        } else
            cmderr(0);
    } else
        *pbuf = buf;
}

void _write_helper(int fd, const wchar_t* s, int len)
{
    UINT cp;
    if (fd == 1 || fd == 2) {
        if (IsOutputToConsole((HANDLE)_get_osfhandle(fd))) {
            _cputws(s);
            return;
        }
        HANDLE h;
        if (IsRunningUnderIDE(&h)) {
            DWORD written;
            WriteFile(h, s, wcslen(s) * sizeof(wchar_t), &written, 0);
            return;
        }
        cp = GetConsoleOutputCP();
    } else
        cp = GetACP();
    int size = len * 2 + 2;
    char* mb = (char*)xnew(size);
    int n = WideCharToMultiByte(cp, 0, s, -1, mb, size, 0, 0);
    if (n < 1)
        cmderr(0);
    _write(fd, mb, n - 1);
    xfree(mb);
}

void endtiming(const wchar_t* name)
{
    wchar_t buf[8];
    if (!Preprocess) {
        _ftime64_s(&endtime);
        print(1, L"time(%s)=", name);
        __time64_t secs = endtime.time - starttime.time;
        __int64 ms = endtime.millitm - starttime.millitm;
        if (ms < 0) {
            ms += 1000;
            secs--;
        }
        wcscpy_s(buf, 8, L"00");
        int n = l2a((unsigned long)ms, buf + 2, 10);
        print(1, L"%d.%ss\n", (int)secs, buf + n + 2 - 3);
    }
}

static wchar_t digits[] = L"0123456789abcdef";   // 0x417bc8

// Writes v in the given radix to out; returns the number of digits. The digits are built backwards after a 0
// sentinel and copied out in reverse (the branch-free `buf < p ? p - 1 : 0` select is the original's sbb/and).
int l2a(unsigned long v, wchar_t* out, int radix)
{
    wchar_t buf[66];
    int n = 0;
    wchar_t* p = buf;
    *p++ = 0;
    do {
        *p++ = digits[v % radix];
        v /= radix;
    } while (v);
    for (;; n++) {
        wchar_t c = *(p = buf < p ? p - 1 : 0);
        *out++ = c;
        if (!c)
            break;
    }
    return n;
}

// Copies src to dst, quoting it for a command line if it contains white space (backslashes before a quote are
// doubled, as the CRT's argv parser expects). Returns dst.
// near miss: aligned 27 (size 216 vs 211). The original fills the backslashes with rep stosd/stosw (count bs + 1
// under a `bs >= 0` guard, then `sub ebx, edx; dec ebx`): `while (bs-- >= 0) *d++ = L'\\';` gives that fill but
// spills bs; this indexed form keeps bs in ebx. The original also keeps src in edi with its home slot as the spill,
// and re-tests *src from memory. Sweeps: work/scratch/sw_sqc*.cpp (declaration orders, loop forms, c temporaries).
wchar_t* strqcpy(wchar_t* dst, const wchar_t* src)
{
    int bs = 0;
    int space = 0;
    wchar_t* d = dst;
    for (; *src; src++) {
        if (iswspace(*src))
            space = 1;
        if (*src - L'"' == 0) {
            int i;
            for (i = 0; i <= bs; i++)
                *d++ = L'\\';
            bs -= i;
            bs--;
        }
        bs = *src - L'\\' ? 0 : bs + 1;
        *d++ = *src;
    }
    if (space) {
        memmove(dst + 1, dst, (d - dst) * sizeof(wchar_t));
        d++;
        *dst = L'"';
        while (bs-- > 0)
            *d++ = L'\\';
        *d++ = L'"';
    }
    *d = 0;
    return dst;
}

// A minimal printf for the driver's messages: %c %d %s %x; any other %X is copied as is. *plen gets the length.
// matched: `radix` is computed before the va_arg fetch of the value (the original does the compare before `add esi, 4`).
wchar_t* format(int* plen, const wchar_t* fmt, va_list ap)
{
    unsigned size = 0x800;
    wchar_t* buf = (wchar_t*)xnew(size * sizeof(wchar_t));
    wchar_t* p = buf;
    for (; *fmt; fmt++) {
        if (*fmt == L'%') {
            fmt++;
            switch (*fmt) {
            case L'c':
                check_bufsize(buf, size, 1, &buf, &size, &p);
                *p++ = va_arg(ap, int);
                break;
            case L'd':
            case L'x': {
                int radix = *fmt == L'd' ? 10 : 16;
                unsigned long v = va_arg(ap, unsigned long);
                check_bufsize(buf, size, 10, &buf, &size, &p);
                p += l2a(v, p, radix);
                break;
            }
            case L's': {
                const wchar_t* s = va_arg(ap, const wchar_t*);
                size_t n = wcslen(s);
                check_bufsize(buf, size, n, &buf, &size, &p);
                wcscpy_s(p, size - (p - buf), s);
                p += n;
                break;
            }
            default:
                check_bufsize(buf, size, 2, &buf, &size, &p);
                *p++ = L'%';
                *p++ = *fmt;
                break;
            }
        } else {
            check_bufsize(buf, size, 1, &buf, &size, &p);
            *p++ = *fmt;
        }
    }
    *p = 0;
    if ((*plen = p - buf) < (int)size)
        return buf;
    cmderr(0);
}

// cl /? : every help message (ids ((base + 10) * 20 + section) * 50 + i), two 40-column entries per line where they fit
// near miss: aligned 142. Same structure and calls; the original keeps nl in ebp and hoists the constants 1 and L"\n"
// into edi/ebx (frame 0x14), ours spills nl (frame 0x18). Types of col/nl/last don't move it (sw_help2).
// Also tried without effect (work/scratch/h_try.cpp): a named `out = 1`, bool/unsigned/ternary nl, nl/len/s/i hoisted to
// function scope, L"\n" in a local, `i`/`base` declared outside the loops, `len > 40 || nl` and `!nl && len <= 40`.
void help()
{
    int col = 0;
    UINT cp;
    if (IsRunningUnderIDE())
        cp = 0;
    else
        cp = IsOutputToConsole((HANDLE)_get_osfhandle(1)) ? GetConsoleOutputCP() : GetACP();
    int section = 0;
    do {
        int base = 1;
        do {
            for (int i = 1; i != 50; i++) {
                const wchar_t* s = get_message(((base + 10) * 20 + section) * 50 + i);
                if (*s) {
                    int nl = s[wcslen(s) - 1] == L'\n';
                    int len;
                    if (!cp)
                        len = wcslen(s);
                    else
                        len = WideCharToMultiByte(cp, 0, s, -1, 0, 0, 0, 0) - 1;
                    if (len <= 40 && !nl) {
                        print(1, s);
                        if (!col) {
                            if (len < 40) {
                                int k = 40 - len;
                                do
                                    print(1, L" ");
                                while (--k);
                            }
                        } else {
                            print(1, L"\n");
                            incrementscreenline();
                        }
                        col = !col;
                    } else {
                        if (col) {
                            col = 0;
                            print(1, L"\n");
                            incrementscreenline();
                        }
                        print(1, s);
                        print(1, L"\n");
                        incrementscreenline();
                    }
                    if (i == 1 && base == 1)
                        incrementscreenline();
                }
            }
            base = nextbase(base);
        } while (base != 1);
        print(1, L"\n");
        incrementscreenline();
        if (col) {
            col = 0;
            print(1, L"\n");
            incrementscreenline();
        }
    } while (++section < 8 || section == 8 && isEdevSku());
    exit(0);
}
