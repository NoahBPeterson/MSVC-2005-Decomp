// c2.dll getflags.obj (F:\SP\vctools\compiler\utc\src\Common\getflags.c): command-line switch parsing. crack_cmd
// matches one argument against the _p2tab switch table (P2SWITCH, il.h) and substr applies the match to the
// target variable by SWKIND; unconcat splits the single wide command line into Argv. First draft; getflags.md.
#include "c2.h"
#include <wchar.h>
#include <wctype.h>
#include <stdlib.h>
#include <errno.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\Common\\getflags.c"

// Module-private names for three entries whose arg counts in modules.h are wrong (see work/fleet/getflags.md).
// The VA markers below bind these to the original functions; no header is changed.
void __fastcall substr3(const u16* arg, int dummy, P2SWITCH* e);
int __fastcall tailmatch3(const u16* s, const u16* pat, int dummy);

// @ 0x10b02a10 tailsubstr3
// 10b02a10 regs: s eax, pat stack (one stack arg -> `ret 4`). Is the (shorter, non-empty) pat a suffix of s?
// modules.h:1036 wrongly declares 2 args; 14.00 is @tailsubstr@12 (3 args).
int __fastcall tailsubstr3(const u16* s, int dummy, const u16* pat)
{
    const u16* pe;
    const u16* se;
    const u16* ss = s;
    const u16* ps = pat;
    unsigned plen, slen;
    pe = pat;
    while (*pe) pe++;
    plen = pe - pat;
    se = s;
    while (*se) se++;
    slen = se - s;
    if (plen != 0 && plen < slen) {
        if (ps[1] != 0) {
            do {
                ps++;
            } while (ps[1] != 0);
        }
        if (ss[1] != 0) {
            do {
                ss++;
            } while (ss[1] != 0);
        }
        if (*ss == *ps) {
            do {
                if (ps == pat)
                    return 1;
                ss--;
                ps--;
            } while (*ss == *ps);
        }
    }
    return 0;
}

// 10b02ab0: match arg against the switch table; arg is the 4th (stack) argument (`ret 4`), so `arg` sits in ebp.
// modules.h:1037 wrongly declares 1 arg; 14.00 is @crack_cmd@16 (4 args).
// The pattern letters must match, '#' takes the argument that follows, '*' matches any tail,
// '-' is an optional dash. Each successful case calls substr with a different string pointer, as in c2.
int __fastcall crack_cmd(const P2SWITCH* p2tab, int d1, int d2, const u16* arg)
{
    const P2SWITCH* e;
    const u16* pp;
    const u16* ap;

    if (arg == 0)
        return 0;
    ErrString = arg;
    for (e = p2tab; ; e++) {
        pp = e->pattern;
        ap = arg;
        for (;;) {
            u16 c = *pp;
            switch (c) {
            case 0:                                 // end of pattern
                if (*ap != 0)
                    goto next_entry;
                if (e->kind & 0x20) {               // SWK_* that consumes the next argument
                    if (--Argc < 1) {
                        NextArg = 0;
                        substr3(0, 0, (P2SWITCH*)e);
                    } else {
                        Argv++;
                        NextArg = *Argv;
                        substr3(NextArg, 0, (P2SWITCH*)e);
                    }
                } else if (e->kind == SWK_ENUM) {   // enum matching uses the original argument
                    substr3(arg, 0, (P2SWITCH*)e);
                } else {
                    substr3(0, 0, (P2SWITCH*)e);
                }
                return e->ret;
            case '#':
                if (*ap != 0) {
                    substr3(ap, 0, (P2SWITCH*)e);
                    return e->ret;
                }
                if (--Argc < 1) {
                    NextArg = 0;
                    substr3(0, 0, (P2SWITCH*)e);
                } else {
                    Argv++;
                    NextArg = *Argv;
                    substr3(NextArg, 0, (P2SWITCH*)e);
                }
                return e->ret;
            case '*':
                if (*ap != 0 && tailmatch3(ap, pp, 0)) {
                    substr3(ap, 0, (P2SWITCH*)e);
                    return e->ret;
                }
                goto next_entry;
            case '-':
                if (*ap != '-')
                    goto next_entry;
                ap++;
                pp++;
                continue;
            default:
                if (c != *ap)
                    goto next_entry;
                ap++;
                pp++;
                continue;
            }
        next_entry:
            break;
        }
        if (e[1].kind == 0)
            break;
    }
    return 0;
}

// @ 0x10b02c70 substr3
// 10b02c70 regs: arg eax, e stack (`ret 4`). Apply the switch to its target by kind.
// modules.h:1038 wrongly declares 2 args; 14.00 is @substr@12 (3 args).
void __fastcall substr3(const u16* arg, int dummy, P2SWITCH* e)
{
    // Case order follows c2's block layout (STR1 falls through into STR).
    switch (e->kind) {
    case SWK_SET1:
        *(int*)e->target = 1;
        break;
    case SWK_SET0:
        *(int*)e->target = 0;
        break;
    case SWK_STR1:
        if (*(int*)e->target != 0) {
            u16* d = p2wcsdup(e->pattern);
            d[wcslen(d) - 1] = 0;
            fatal(0x5d, d, *(int*)e->target, arg);
        }
        // fall through
    case SWK_STR:
        *(const u16**)e->target = arg;
        break;
    case SWK_NUM:
        *(int*)e->target = getnumber(arg);
        break;
    case SWK_LIST: {
        int* list = (int*)e->target;             // [count, items...], up to 200
        if (*list < 200) {
            list[*list + 1] = (int)arg;
            (*list)++;
        } else {
            fatal(0x5e, e->pattern, arg);
        }
        break;
    }
    case SWK_CHARS: {
        P2CHAR* pc;
        if (*arg == 0)
            break;
        for (;;) {
            pc = (P2CHAR*)e->target;
            if (pc->ch == 0)
                goto chars_bad;
            while ((signed char)pc->ch != *arg) {
                pc++;
                if (pc->ch == 0)
                    goto chars_bad;
            }
            switch (pc->kind) {
            case 1:
                *pc->var = 1;
                break;
            case 5:
                *pc->var = 0;
                break;
            case 0x24:
                *pc->var = getnumber(arg);
                while (*arg >= '0' && *arg <= '9')
                    arg++;
                arg--;
                break;
            default:
                ICE(0xf6);
            }
            if (pc->ch == 0)
                goto chars_bad;
            if (*++arg == 0)
                return;
        }
    chars_bad:
        fatal(0x30, *arg, ErrString);
    }
    break;
    case SWK_ENUM: {
        P2ENUM* pe = (P2ENUM*)e->target;
        while (pe->str != 0) {
            if (tailsubstr3(arg, 0, pe->str))
                break;
            pe++;
        }
        if (pe->str == 0)
            fatal(0x30, *arg, ErrString);
        if (pe->kind != 8)
            ICE(0x107);
        *pe->var = pe->value;
        break;
    }
    default:
        ICE(0x10f);
    }
}

// 10b02ec0 regs: s ebx: a decimal number after optional white space; anything else is error 0x31
int __fastcall getnumber(const u16* s)
{
    const u16* p = s;
    u16* end;
    long v;
    while (iswctype(*p, _SPACE))
        p++;
    if (iswctype(*p, _DIGIT) || *p == '-') {
        errno = 0;
        v = wcstol(p, &end, 0);
        if (errno != ERANGE && *end == 0)
            return v;
    } else {
        fatal(0x31, s);
    }
    fatal(0x31, s);
}

// @ 0x10b02f50 tailmatch3
// 10b02f50 regs: s esi, pat edi (pat points at the '*'): does the text after the '*' end s, with s not shorter?
// modules.h:1040 wrongly declares 2 args; 14.00 is @tailmatch@12 (3 args, third unused).
__declspec(noinline) int __fastcall tailmatch3(const u16* s, const u16* pat, int dummy)
{
    const u16 *ps, *ss;
    if (pat[1] == 0)
        return 1;
    ps = pat;
    ss = s;
    while (ps[1] != 0)
        ps++;
    while (ss[1] != 0)
        ss++;
    if (*ss == *ps) {
        do {
            ss--;
            ps--;
        } while (*ss == *ps);
    }
    if (ps != pat || ss < s)
        return 0;
    return 1;
}

// 10b02fb0: move the NULL-terminated Argv array into ArgvCopy (50 slots) so more arguments can be appended
u16** __fastcall copyover(void)
{
    u16** src = Argv;
    u16** dst = ArgvCopy;
    *dst = *src;
    if (*dst != 0) {
        do {
            ++dst;
            ++src;
            if ((((int)dst - (int)ArgvCopy) & ~3) >= 200)
                ICE(0x17a);
            *dst = *src;
        } while (*dst != 0);
    }
    Argv = ArgvCopy;
    return dst;
}

// 10b03020 regs: cmdline eax: split a command line at spaces into Argv entries; double quotes group and are
// removed, \" is a literal quote
void __fastcall unconcat(u16* p)
{
    u16** out;
    int inq = 0;
    u16 c;
    int q = 0;

    if (p == 0)
        return;
    out = copyover();
    c = *p;
    if (c == 0) {
        *out = 0;
        return;
    }
    for (;;) {
        u16 *w, *arg;
        inq = q;
        while (c == ' ')
            c = *++p;
        c = *p;
        if (c == 0)
            break;
        if (Argc >= 0x32)
            ICE(0x19f);
        Argc++;
        w = p;
        arg = p;
        do {
            if (c == ' ' && !inq) {
                if (*p != 0)
                    p++;
                break;
            }
            if (c == '"') {
                if (p[-1] == '\\') {
                    w[-1] = '"';
                } else {
                    inq = !inq;
                    q = inq;
                }
            } else {
                *w++ = c;
            }
            c = *++p;
        } while (c != 0);
        *w = 0;
        {
            unsigned n = wcslen(arg) + 1;
            u16* d = (u16*)getmem(4, n * 2);
            *out = d;
            wcscpy_s(d, n, arg);
        }
        out++;
        c = *p;
        if (c == 0) {
            *out = 0;
            return;
        }
    }
    *out = 0;
}
