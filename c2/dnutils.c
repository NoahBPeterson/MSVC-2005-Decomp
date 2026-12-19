// c2.dll dnutils.obj (.\ReleaseX86\dnutils.obj from dnutils.lib, a C++ library: __stdcall free functions):
// .NET (managed) name utilities. Managed symbols carry a "@$$" marker in their decorated names; ConvertDName
// rewrites such names to plain linker names, and the assembly-ref helpers look up mscorlib in the metadata.
// First draft: see dnutils.md.
#include "c2.h"
#include <string.h>
#include <wchar.h>
#include <ctype.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

#define COMCALL(o, slot, T) ((T)((COMOBJ*)(o))->vt[slot])
#define E_FAIL_ ((long)0x80004005)
#define IMACHINE_IA64 0x200
#define IMACHINE_AMD64 0x8664

// 10cd5c70 (static) ClassifyDName: is this a managed name of the wanted kind? The type code after "@$$" (optionally
// after a 'P' pointer prefix): F H J L N are one kind, G I K M O the other; `flag` picks which counts as a hit.
// @ 0x10cd5c70 ClassifyDName
static int __cdecl ClassifyDName(const char* s, volatile unsigned char flag)
{
    const char* p;
    int i;
    int result = 0;

    p = strstr(s, "@$$");
    if (p == 0)
        p = strstr(s, "Z@$");
    if (p != 0) {
        p += 3;
    } else {
        if (s[0] == '?' && s[1] == '?') {
            i = 2;
        } else {
            if (s[0] != '.' || s[1] != '?' || s[2] != '?')
                return 0;
            i = 3;
        }
        while (s[i] == '_')
            i++;
        if (s[i + 1] != '@')
            return 0;
        p = 0;
        if (s[i + 2] == '$')
            p = s + i + 3;
    }
    while (p != 0) {
        if (*p == 'P')
            p++;
        switch (*p) {
        case 'F': case 'H': case 'J': case 'L': case 'N':
            result = flag;
            break;
        case 'G': case 'I': case 'K': case 'M': case 'O':
            result = !flag;
            break;
        default:
            p = strstr(p, "@$$");
            if (p != 0)
                p += 3;
            continue;
        }
        break;
    }
    return result;
}

// 10cd5d50 IsMSILSymbol
// @ 0x10cd5d50 IsMSILSymbol
int __stdcall IsMSILSymbol(const char* name)
{
    return ClassifyDName(name, 1);
}

// copy a string including its terminator
static void StrCopyAdv(char* d, const char* s)
{
    while ((*d++ = *s++) != 0)
        ;
}

// 10cd5d70 (static) ConvertManagedName: rewrite one managed decorated name `in` to `out`. Handles the special
// entry points (main, WinMain, DllMain...), global variables and functions of the several type codes. machine:
// 0x200 IA64 (names start with '.'), 0x8664 AMD64 (undecorated), else x86 (leading '_', @N suffix)
// @ 0x10cd5d70 ConvertManagedName
static unsigned char __fastcall ConvertManagedName(int machine, const char* in, char* out)
{
    int ia64 = (machine == IMACHINE_IA64);
    int amd64 = (machine == IMACHINE_AMD64);
    const char* p;
    const char* q;
    const char* after;      // first char after "@$$"
    const char* kind;       // the type code (after an optional 'P')
    const char* name;
    int i, len;

    if (in == 0 || out == 0)
        return 0;
    p = strstr(in, "@$$");
    for (;;) {
        while (p == 0) {
            q = strstr(in, "@$");
            if (q == 0) {
                if (in[0] == '?' && in[1] == '?') {
                    i = 2;
                } else {
                    if (in[0] != '.' || in[1] != '?' || in[2] != '?')
                        return 0;
                    i = 3;
                }
                if (in[i] == '_')
                    i++;
                if (in[i + 1] != '@')
                    return 0;
                if (in[i + 2] != '$')
                    return 0;
                after = in + i + 3;
                goto have_after;
            }
            p = q - 1;
            if (*p != 'Z' && !isdigit((unsigned char)*p))
                return 0;
        }
        after = p + 3;
        if (p[3] > 'E' && p[3] < 'Q')
            break;
        p = strstr(after, "@$$");
    }
have_after:
    if (after == 0)
        return 0;
    kind = after;
    if (*after == 'P')
        kind = after + 1;
    switch (*kind) {
    case 'F': case 'G':
    case 'L': case 'M':
        len = (int)(after - 2 - in);
        strncpy(out, in, len);
        StrCopyAdv(out + len, kind + 1);
        return 1;
    case 'H': case 'I':
        name = (ia64 && in[0] == '.') ? in + 2 : in + 1;
        if (strncmp(name, "main", 4) == 0) {
            StrCopyAdv(out, ia64 ? ".main" : amd64 ? "main" : "_main");
            return 1;
        }
        if (strncmp(name, "wmain", 5) == 0) {
            StrCopyAdv(out, ia64 ? ".wmain" : amd64 ? "wmain" : "_wmain");
            return 1;
        }
        if (strncmp(name, "WinMain", 7) == 0) {
            StrCopyAdv(out, ia64 ? ".WinMain" : amd64 ? "WinMain" : "_WinMain@16");
            return 1;
        }
        if (strncmp(name, "wWinMain", 8) == 0) {
            StrCopyAdv(out, ia64 ? ".wWinMain" : amd64 ? "wWinMain" : "_wWinMain@16");
            return 1;
        }
        if (strncmp(name, "DllMain", 7) == 0) {
            StrCopyAdv(out, ia64 ? ".DllMain" : amd64 ? "DllMain" : "_DllMain@12");
            return 1;
        }
        return 0;
    case 'J': case 'K': {
        const char* digits = kind + 1;      // the argument-size field: a digit n, then n bytes (or '0')
        int n = kind[1] - '0';
        int isA = 0;
        int pre = 0;
        char* d;
        char* last;
        char c;
        const char* s;

        if (n == 0) {
            kind += 2;
        } else {
            digits = kind + 2;
            kind = digits + n;
        }
        if (!ia64 && !amd64) {
            pre = 1;
            switch (kind[1]) {
            case 'A': case 'M':
                isA = 1;
                out[0] = '_';
                break;
            case 'G':
                out[0] = '_';
                break;
            case 'I':
                out[0] = '@';
                break;
            default:
                return 0;
            }
        }
        s = (ia64 && in[0] == '.') ? in + 2 : in + 1;
        c = *s;
        d = out + pre;
        do {
            last = d;
            s++;
            *last = c;
            c = *s;
            d = last + 1;
        } while (c != '@');
        q = strstr(s, "?A0x");
        if (q != 0) {
            *d = '@';
            last[2] = q[2];
            last[3] = q[3];
            d = last + 4;
            q += 4;
            for (i = 0; i < 8; i++) {
                if (!isxdigit((unsigned char)*q)) {
                    out[0] = 0;
                    return 0;
                }
                *d++ = *q++;
            }
        }
        if (!ia64 && !amd64 && !isA) {
            char* t;
            *d = '@';
            t = d + 1;
            if (n != 0) {
                do {
                    *t++ = *digits++;
                    n--;
                } while (n > 0);
                *t = 0;
                return 1;
            }
            *t = '0';
            d += 2;
        }
        *d = 0;
        return 1;
    }
    case 'N': case 'O':
        if (kind - in > 3) {
            len = (int)(kind - in) - 4;
            strncpy(out, in, len);
            out[len] = 0;
            return 1;
        }
        return 0;
    }
    return 0;
}

// 10cd6280 ConvertDName: convert a managed decorated name; repeat while the result is itself a managed name
// @ 0x10cd6280 ConvertDName
int __stdcall ConvertDName(const char* in, char* out, unsigned machine)
{
    unsigned n = (unsigned)strlen(in) + 1;
    char* tmp = (char*)_alloca(n);
    int ok;

    strcpy_s(tmp, n, in);
    ok = ConvertManagedName(machine, tmp, out);
    while (ok) {
        if (!(unsigned char)ClassifyDName(out, 1))
            return 1;
        strcpy_s(tmp, n, out);
        ok = ConvertManagedName(machine, tmp, out);
    }
    return 0;
}

// 10cd6320 GetAssemblyRefFromName: the mdAssemblyRef token of the assembly called `name`, found by enumerating
// the emit scope's assembly refs (IMetaDataAssemblyImport, queried from the emit interface); 0 + E_FAIL if none
// @ 0x10cd6320 GetAssemblyRefFromName
long __stdcall GetAssemblyRefFromName(void* emit, unsigned* out, const wchar_t* name)
{
    void* import;
    void* hEnum;
    unsigned tokens[4];
    unsigned count;
    wchar_t buf[0x20];
    unsigned len;
    unsigned i;
    long hr;

    if (emit == 0 || out == 0)
        return E_FAIL_;
    hr = COMCALL(emit, 0, long (__stdcall *)(void*, const void*, void**))(emit, IID_IMetaDataAssemblyImport_, &import);
    if (hr < 0)
        return hr;
    // EnumAssemblyRefs
    hEnum = 0;
    hr = COMCALL(import, 8, long (__stdcall *)(void*, void**, unsigned*, unsigned, unsigned*))
            (import, &hEnum, tokens, 4, &count);
    while (hr >= 0 && count > 0) {
        for (i = 0; i < count; i++) {
            hr = COMCALL(import, 4, long (__stdcall *)(void*, unsigned, void*, void*, unsigned short*, unsigned,
                                                       unsigned*, void*, void*, void*, void*))
                    (import, tokens[i], 0, 0, buf, 0x20, &len, 0, 0, 0, 0);       // GetAssemblyRefProps
            if (hr < 0)
                return hr;
            if (wcslen(name) + 1 == len) {
                if (wcscmp(buf, name) == 0) {
                    *out = tokens[i];
                    COMCALL(import, 15, long (__stdcall *)(void*, void*))(import, hEnum);     // CloseEnum
                    COMCALL(import, 2, unsigned long (__stdcall *)(void*))(import);          // Release
                    return 0;
                }
            }
        }
        hr = COMCALL(import, 8, long (__stdcall *)(void*, void**, unsigned*, unsigned, unsigned*))
                (import, &hEnum, tokens, 4, &count);
    }
    *out = 0;
    if (hEnum != 0)
        COMCALL(import, 15, long (__stdcall *)(void*, void*))(import, hEnum);
    COMCALL(import, 2, unsigned long (__stdcall *)(void*))(import);
    return E_FAIL_;
}

// 10cd6500 GetAssemblyRefForMSCORLIB: the token of the mscorlib assembly ref (cached after the first lookup)
// @ 0x10cd6500 GetAssemblyRefForMSCORLIB
long __stdcall GetAssemblyRefForMSCORLIB(void* emit, unsigned* out)
{
    long hr;

    if (emit == 0 || out == 0)
        return E_FAIL_;
    if (MscorlibAssemblyRef != 0x23000000) {
        *out = MscorlibAssemblyRef;
        return 0;
    }
    hr = GetAssemblyRefFromName(emit, out, MscorlibName);
    if (hr >= 0)
        MscorlibAssemblyRef = *out;
    return hr;
}

// Hand-written stand-in caller: keeps ConvertDName __stdcall (address taken pins its convention); never scored.
int (__stdcall *probe_dnutils_pfn)(const char*, char*, unsigned) = ConvertDName;
int __fastcall probe_dnutils_ConvertDName(const char* in, char* out, unsigned machine)
{
    return probe_dnutils_pfn(in, out, machine);
}
