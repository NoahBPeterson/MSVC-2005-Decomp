// getflags.obj: command-line cracking for the front end. crack_cmd matches one argument against a cmdtab
// (name patterns: '-' = "-" or "/", '#' arg follows (joined or next argv), '$' like '#' but not hashed, '*' tail
// match, '%' optional), substr stores the matched value per the entry's kind; unconcat splits a command string
// into NewArgv honoring quotes and backslashes. c1.dll 0x10a1c7b0-0x10a1cea8, 9 rows. Status: src/c1/getflags.md.
#include "c1.h"

#define C1_FILE "getflags.c"

/* local declarations: to merge into the shared headers */
struct cmdtab {                                      // 12 bytes
    char const* m_name;                              // +0x00 pattern
    void* m_target;                                  // +0x04 where the value goes
    char m_ret;                                      // +0x08 crack_cmd's result
    unsigned char m_kind;                            // +0x09 0/1: flag on, 5: flag off, 0x20 bit: takes an argument,
                                                     //       0x22 string, 0x23 flag letters, 0x24 number, 0x26 list,
                                                     //       0x27 string (once), 0x28 hex number, 0x29 callback
    unsigned short m_pad;
};
template <class T> struct s_list {
    unsigned short m_count;                          // +0x00
    unsigned short m_cap;                            // +0x02
    int m_heap;                                      // +0x04 index into HeapManager::ActiveHeaps
    T* m_items;                                      // +0x08
};
class CRC32 {                                        // a running signature
public:
    unsigned long m_crc;
    CRC32(unsigned long v = 0) : m_crc(v) {}
    operator unsigned long() const { return m_crc; }
};
extern CRC32 crc32ClCmd;                             // 0x10abc5c4
extern char** NewArgv;                               // 0x10a8bdc0
extern char** Argv;                                  // 0x10ab5f74
extern int Argc;                                     // 0x10ab5f78
static char* (__fastcall* s_pArg)();                 // 0x10aa45f8 the argument text being cracked


int __fastcall getnumber(char* p);
unsigned long __fastcall gethexnum(char* p);
int __fastcall tailmatch(char* pat, char* arg, int);
void __fastcall substr(cmdtab const* e, char* arg, int);
template <class T> void __fastcall ListAppend(s_list<T>* l, T v);
template <class T> s_list<T>* __fastcall ListGrow(s_list<T>* l);

// @ 0x10a1c7b0
int __fastcall crack_cmd(cmdtab const* tab, char* /*unused*/, char* (__fastcall* arg)(), int)
{
    bool fHash = true;                               // the argument text feeds crc32ClCmd
    if (arg == 0)
        return 0;
    s_pArg = arg;
    for (cmdtab const* e = tab; ; ) {
        char const* pat = e->m_name;
        char const* a = (char const*)arg;
        for (;;) {
            char c = *pat;
            if (c == 0) {
                if (*a != 0)
                    break;                           // pattern ended early: no match
            } else if (c == '$' || c == '#') {
                if (c == '$')
                    fHash = false;
                if (*a != 0) {                       // joined value
                    substr(e, (char*)a, 0);
                } else {                             // value is the next argv
                    char* v;
                    if (--Argc < 1) {
                        v = 0;
                    } else {
                        v = Argv[1];
                        Argv++;
                    }
                    substr(e, v, 0);
                    if (fHash)
                        crc32ClCmd = SigForPbCb((unsigned char*)v, (unsigned int)strlen(v), crc32ClCmd);
                }
                if (fHash)
                    crc32ClCmd = SigForPbCb((unsigned char*)arg, (unsigned int)strlen((char*)arg), crc32ClCmd);
                return e->m_ret;
            } else if (c == '*') {
                if (*a != 0 && tailmatch((char*)pat, (char*)a, 0)) {
                    substr(e, (char*)a, 0);
                    if (fHash)
                        crc32ClCmd = SigForPbCb((unsigned char*)arg, (unsigned int)strlen((char*)arg), crc32ClCmd);
                    return e->m_ret;
                }
                break;
            } else if (c == '%') {
                fHash = false;
                pat++;
                continue;
            } else if (c == '-') {
                char const* d = "-/";
                for (;;) {
                    char dc = *d++;
                    if (dc == *a)
                        break;
                    if (*d == 0)
                        goto nextEntry;
                }
                a++;
                pat++;
                continue;
            } else {
                if (c == *a++) {
                    pat++;
                    continue;
                }
                break;
            }
            // pattern ended and arg ended together: a plain flag
            if (e->m_kind & 0x20) {
                char* v;
                if (--Argc < 1) {
                    v = 0;
                } else {
                    v = Argv[1];
                    Argv++;
                }
                substr(e, v, 0);
                crc32ClCmd = SigForPbCb((unsigned char*)v, (unsigned int)strlen(v), crc32ClCmd);
            } else {
                substr(e, 0, 0);
            }
            if (fHash)
                crc32ClCmd = SigForPbCb((unsigned char*)arg, (unsigned int)strlen((char*)arg), crc32ClCmd);
            return e->m_ret;
        }
    nextEntry:
        e++;
        if (e->m_kind == 0)
            return 0;
    }
}

// @ 0x10a1c9a0
// regs: value in eax, entry in esi
void __fastcall substr(cmdtab const* e, char* arg, int)
{
    switch (e->m_kind) {
    case 0: case 1:                                  // flag on
        *(bool*)e->m_target = true;
        break;
    case 5:                                          // flag off
        *(bool*)e->m_target = false;
        break;
    case 0x23: {                                     // a run of flag letters, each looked up in a sub-table
        char c = *arg;
        while (c != 0) {
            int* row = (int*)e->m_target;
            for (;;) {
                if (*row == 0)
                    fatal_varargs((FatalNumber)0x30, (int)*arg, s_pArg);
                if (c == (char)*row)
                    break;
                row += 3;
            }
            *(bool*)row[2] = row[1] == 1;
            c = *++arg;
        }
        break;
    }
    case 0x24:                                       // number
        *(int*)e->m_target = getnumber(arg);
        break;
    case 0x26:                                       // list
        ListAppend<void*>((s_list<void*>*)e->m_target, arg);
        break;
    case 0x27:                                       // string, only once
        if (*(int*)e->m_target != 0) {
            char* d = _strdup((char*)e->m_name);
            d[strlen(d) - 1] = 0;
            fatal_varargs((FatalNumber)0x2e, d, *(int*)e->m_target);
        }
        *(char**)e->m_target = arg;
        break;
    case 0x22:                                       // string
        *(char**)e->m_target = arg;
        break;
    case 0x28:                                       // hex number
        *(unsigned long*)e->m_target = gethexnum(arg);
        break;
    case 0x29:                                       // callback
        ((void (*)())e->m_target)();
        break;
    }
}

// @ 0x10a1cb00
// regs: string in edi
int __fastcall getnumber(char* p)
{
    while (isspace((unsigned char)*p))
        p++;
    if (isdigit((unsigned char)*p)) {
        long v = atol(p);
        if (v == 0) {
            while (*p != 0) {
                if (*p != '0')
                    goto bad;
                p++;
            }
        }
        return v;
    }
bad:
    fatal_varargs((FatalNumber)0x31);
    return 0;
}

// @ 0x10a1cb70
unsigned long __fastcall gethexnum(char* p)
{
    char* s = p;
    while (isspace((unsigned char)*s))
        s++;
    if (*s == '0' && (s[1] == 'x' || s[1] == 'X'))
        s += 2;
    errno = 0;
    if (isxdigit((unsigned char)*s)) {
        char* end = p;
        unsigned long v = strtoul(s, &end, 16);
        if (errno == 0 && end != s && *end == 0)
            return v;
    }
    fatal_varargs((FatalNumber)0x31);
    return 0;
}

// @ 0x10a1cc10
// regs: pattern in esi, string in edi. Does the string end with the pattern's tail (the text after the '*')?
int __fastcall tailmatch(char* pat, char* arg, int)
{
    if (*pat != 0 && *arg != 0) {
        char* p = pat;
        if (pat[1] == 0)
            return 1;
        while (p[1] != 0)
            p++;
        char* a = arg;
        while (a[1] != 0)
            a++;
        while (pat <= p) {
            if (a < arg || *a != *p)
                break;
            p--;
            a--;
        }
        if (p == pat && arg <= a)
            return 1;
    }
    return 0;
}

// @ 0x10a1cc80
// Make Argv a private, growable copy (the original argv is read-only to us) and return its NULL terminator.
static char** CopyArgv()
{
    if (NewArgv != 0) {
        char** p = Argv;
        while (*p != 0)
            p++;
        return p;
    }
    char** n = (char**)malloc(0x1000);
    if (n == 0)
        fatal((FatalNumber)0x3c);
    char** old = Argv;
    NewArgv = n;
    *n = *old;
    int cb = 0;
    char** q = n;
    char* v = *old;
    while (v != 0) {
        cb += 4;
        q++;
        if ((cb & ~3) >= 0x1000)
            fatal_varargs((FatalNumber)0x4d, 0x400);
        v = *(char**)((char*)q + ((char*)old - (char*)n));
        *q = v;
    }
    Argv = n;
    return q;
}

// @ 0x10a1cd10
// regs: command string in eax. Appends the words of the string to Argv/Argc, removing quotes and halving
// backslash runs the way the CRT does.
void __fastcall unconcat(unsigned char* s)
{
    char* in = (char*)s;
    if (in == 0)
        return;
    char** out = CopyArgv();
    while (*in == ' ')
        in++;
    if (*in == 0) {
        *out = 0;
        return;
    }
    unsigned int off = (char*)out - (char*)NewArgv;
    do {
        off += 4;
        bool fInQuote = false;
        bool fWasQuote = false;
        *out++ = in;
        if ((off & ~3u) >= 0x1000)
            fatal_varargs((FatalNumber)0x4d, 0x400);
        Argc++;
        char* src = in;
        char* dst = in;
        for (;;) {
            unsigned int nSlash = 0;
            bool fCopy = true;
            while (*src == '\\') {
                src++;
                nSlash++;
            }
            if (*src == '"') {
                if ((nSlash & 1) == 0) {
                    if (fInQuote && src[1] == '"')
                        src++;
                    else
                        fCopy = false;
                    fInQuote = !fInQuote;
                    fWasQuote = fInQuote;
                }
                nSlash /= 2;
            }
            if (nSlash != 0) {
                memset(dst, '\\', nSlash);
                dst += nSlash;
                fInQuote = fWasQuote;
            }
            char c = *src;
            if (c == 0)
                break;
            if (!fInQuote && c == ' ') {
                do {
                    src++;
                } while (*src == ' ');
                goto done;
            }
            if (fCopy)
                *dst++ = c;
            src++;
        }
        if (*src == ' ') {
            do {
                src++;
            } while (*src == ' ');
        }
    done:
        *dst = 0;
        in = src;
    } while (*in != 0);
    *out = 0;
}

// @ 0x10a1ce50
// regs: list in eax, value on the stack
template <class T>
void __fastcall ListAppend(s_list<T>* l, T v)
{
    if (l->m_count == l->m_cap)
        ListGrow<T>(l);
    l->m_items[l->m_count] = v;
    l->m_count++;
}

// @ 0x10a1ce80
// regs: list in esi
template <class T>
s_list<T>* __fastcall ListGrow(s_list<T>* l)
{
    unsigned short oldCap = l->m_cap;
    T* old = l->m_items;
    unsigned short add = oldCap < 1000 ? 4 : 1000;
    l->m_cap = oldCap + add;
    l->m_items = (T*)HeapManager::ActiveHeaps[l->m_heap].AllocEven(l->m_cap * 4);
    if (l->m_count != 0)
        memcpy(l->m_items, old, l->m_count * 4);
    return l;
}

template void __fastcall ListAppend<void*>(s_list<void*>*, void*);
template s_list<void*>* __fastcall ListGrow<void*>(s_list<void*>*);
