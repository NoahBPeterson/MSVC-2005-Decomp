// unicode.obj: universal character names (\uXXXX, \UXXXXXXXX) and multibyte (UTF-8) identifiers: checking a UCN,
// converting one to UTF-8, reading an identifier that contains them (GetMultiByteString) and looking it up.
// c1.dll 0x10a06080-0x10a069e0, 10 rows. Status: src/c1/unicode.md.
#include "c1.h"

#define C1_FILE "unicode.c"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };

extern unsigned int Contmap[256];                    // 0x10a8bf10 character class bits (1,2: hex/alnum, 0x100, 0x400)
extern unsigned char Charmap[256];                   // 0x10a8be10 nonzero: plain character (zero: needs buffer/eos handling)
extern bool Prep;                                    // 0x10a8bcdd preprocess-only
extern int Nerrors;                                  // 0x10ab5ec0
extern int cAtExitFuncs;                             // 0x10ab643c
extern void (__cdecl* AtExitList[0x80])(void);       // 0x10ab6440

bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
int __fastcall checknl();                                                                  // 0x10a197a0
int __fastcall io_eob();                                                                   // 0x10a08310
int __fastcall handle_eos();                                                               // 0x10a0def0
__int64 __fastcall CheckInteger(unsigned char* s, int n, int base);                        // 0x10a18c80
void __fastcall LookupId(unsigned int hash, char const* name, unsigned int cb, bool fAdd); // 0x10a070c0
unsigned int __fastcall GetMultiByteIdInBuffer(unsigned char* buf, unsigned int off);        // 0x10a064c0
unsigned int __fastcall GetMultiByteString(unsigned char* dst);                            // 0x10a06550
extern "C" int __fastcall UTF8ToUnicodeCch(unsigned char const* src, int cchSrc, wchar_t* dst, int cchDst);
extern "C" int __fastcall UnicodeToUTF8Cch(unsigned short const* src, int cchSrc, char* dst, int cchDst);   // 0x10a19e00

// A page-reserving scratch buffer (a p0macros.obj class; Create 0x10a0e800)
class CScratchBuffer {
public:
    unsigned long m_cbReserve;                       // +0x00
    unsigned long m_cbCommit;                        // +0x04
    unsigned char* m_base;                           // +0x08
    unsigned char m_fOk;                             // +0x0c
    unsigned char m_fLive;                           // +0x0d
    CScratchBuffer() { m_fLive = false; }            // 0x10a6e0b0 (the dynamic initializer; registers ~ with atexit)
    void Create(unsigned int cbReserve, unsigned int cbCommit);                           // 0x10a0e800
    ~CScratchBuffer()                                // 0x10a70450
    {
        if (m_fLive) {
            m_fLive = false;
            int i = 0;
            while (m_buffers[i] != this)
                i++;
            m_buffers[i] = 0;
            VirtualFree(m_base, 0, MEM_RELEASE);
        }
    }
private:
    template<class C, int A, int B> friend class NameBuffer_t;
    static CScratchBuffer** m_buffers;               // 0x10a9c7b0
};

// A growing name buffer over a scratch reservation
template<class C, int A, int B> class NameBuffer_t {
public:
    C* m_cur;                                        // +0x00
    CScratchBuffer m_scratch;                        // +0x04
    void Release();                                  // 0x10a06990 (the first call does the work)
};

// UTF-8 sequence length by lead byte (0xff: not a lead byte)
class UTF8BytePerCharTable_t {
public:
    UTF8BytePerCharTable_t();                        // 0x10a06890
    static unsigned char m_cb[256];                  // 0x10abcab0
};
unsigned char UTF8BytePerCharTable_t::m_cb[256];

// the table is built on first use (a function-local static, one guard shared by its two users here)
static __forceinline unsigned char* Utf8Table()
{
    static UTF8BytePerCharTable_t t;
    return UTF8BytePerCharTable_t::m_cb;
}

// hash of an identifier's bytes (the same as p0id.obj's; inlined at 0x10a064d8)
static __forceinline unsigned int HashBytes(unsigned char const* p, unsigned int cb)
{
    unsigned int h = 0xb170a1bf;
    unsigned int n = cb >> 2;
    if (cb >= 4) {
        unsigned int const* w = (unsigned int const*)p;
        for (unsigned int i = 0; i < n; i++) {
            h = (h + *w++) * 0x401;
            h ^= h >> 6;
        }
        p = (unsigned char const*)w;
        cb &= 3;
    }
    while (cb > 0) {
        h = (h + (int)(signed char)*p++) * 0x401;
        h ^= h >> 6;
        cb--;
    }
    return h * 0x19660d + 0x3c6ef35f;
}

static inline void RegisterAtExit(void (__cdecl* fn)(void))
{
    if (cAtExitFuncs >= 0x80)
        fatal_varargs(FATAL_ICE, C1_SRCDIR "main.c", 0x10c2);
    AtExitList[cAtExitFuncs++] = fn;
}

// @ 0x10a06080
// regs: p in esi
void __fastcall CheckUCN(unsigned int* p)
{
    static const unsigned int ranges[3][2] = { { 0, 0x19 }, { 0x7f, 0x9f }, { 0xd800, 0xdfff } };
    char buf[16];
    unsigned int v = *p;
    for (unsigned int i = 0; i < 3; i++) {
        if (ranges[i][0] <= v && v <= ranges[i][1]) {
            _snprintf_s(buf, 0x10, (size_t)-1, "\\u%04X", v);
            error((ErrorNumber)0xf0a, buf);
            *p = '?';
            return;
        }
    }
    // already a surrogate pair (high word D800-DBFF, low word DC00-DFFF): leave it
    if ((unsigned short)((unsigned short)v + 0x2400) > 0x3ff || (unsigned short)(v >> 16) < 0xd800
        || (unsigned short)(v >> 16) > 0xdbff) {
        unsigned int c = v - 0x10000;
        if (c < 0x100000) {
            *p = (((c >> 10) + 0xd800) << 16) | ((c & 0x3ff) + 0xdc00);
            return;
        }
        if ((v >> 16) != 0) {
            char const* fmt = "\\U%08X";
            if ((v & 0xffff0000) == 0)
                fmt = "\\u%04X";
            _snprintf_s(buf, 0x10, (size_t)-1, fmt, v);
            warning(1, (WarningNumber)0x21b, buf);
            *(unsigned short*)((char*)p + 2) = 0;
            return;
        }
        if ((v & 0xff) == v && (Contmap[v & 0xff] & 0x400) != 0) {
            _snprintf_s(buf, 0x10, (size_t)-1, "\\u%04X", v);
            error((ErrorNumber)0xf0b, buf);
        }
    }
}

// @ 0x10a06220
// regs: pOut in ecx, n on the stack
bool __fastcall GetUniversalCharacterName(int n, unsigned int* pOut)
{
    unsigned char digits[12];
    for (int i = 0; i < n; i++) {
        unsigned char c;
        for (;;) {
            c = *Current_char++;
            if (Contmap[c] & 2)                      // a hex digit
                break;
            if (c == '\\') {
                checknl();
            } else {
                if (Charmap[c] != 0)
                    return false;
                if (io_eob() != 0)
                    fatal((FatalNumber)4);
            }
        }
        digits[i] = c;
    }
    digits[n] = 0;
    *pOut = (unsigned int)CheckInteger(digits, n, 16);
    CheckUCN(pOut);
    return true;
}

// @ 0x10a06300
// regs: dst in esi, nDigits (4 for \u, 8 for \U) in eax
int __fastcall ConvertUCNToUTF8(unsigned char* dst, int nDigits)
{
    unsigned int ucn;
    if (!GetUniversalCharacterName(nDigits, &ucn)) {
        int n = 0;
        if (Prep) {
            // not a UCN: copy the identifier characters through
            for (;;) {
                unsigned char c = *Current_char;
                if ((Contmap[c] & 3) == 0 && c != '\\')
                    break;
                dst[n++] = c;
                Current_char++;
            }
        }
        return n;
    }
    unsigned short hi = (unsigned short)(ucn >> 16);
    if (hi != 0) {
        unsigned short pair[2];                      // UTF-16 order: high surrogate first
        pair[0] = hi;
        pair[1] = (unsigned short)ucn;
        return UnicodeToUTF8Cch(pair, 2, (char*)dst, 8);
    }
    unsigned short one[2];
    one[0] = (unsigned short)ucn;
    one[1] = 0;
    return UnicodeToUTF8Cch(one, 1, (char*)dst, 4);
}

// The identifier-name buffer: a 4 KB commit out of a 4 KB reservation, made on the first call
static NameBuffer_t<unsigned char, 4096, 4096> s_idBuf;       // 0x10abb508
// @ 0x10a70490
static void __cdecl ReleaseIdBuf()                            // 0x10a70490
{
    s_idBuf.Release();
}
// @ 0x10a063a0
unsigned int __fastcall GetMultiByteId()
{
    static bool fInit;                               // 0x10abec4c (bit 0 of the guard)
    if (!fInit) {
        fInit = true;
        s_idBuf.m_scratch.Create(0x1000, 0x1000);
        s_idBuf.m_cur = s_idBuf.m_scratch.m_base;
        s_idBuf.m_scratch.m_fOk = true;
        RegisterAtExit(ReleaseIdBuf);
    }
    return GetMultiByteIdInBuffer(s_idBuf.m_cur, 0);
}

// @ 0x10a06420
// regs: n in eax, s on the stack
void __fastcall ValidateUnicodeIdentifier(unsigned char* s, unsigned int n)
{
    if (Prep)
        return;
    wchar_t* w = (wchar_t*)HeapManager::ActiveHeaps[LIFE_5].AllocEven((n * 2 + 3) & ~3);
    int cch = UTF8ToUnicodeCch(s, n, w, n);
    for (; cch != 0; cch--, w++) {
        wchar_t c = *w;
        if ((unsigned char)c == c && (Contmap[(unsigned char)c] & 0x400) != 0)
            continue;
        if (c > 0x80) {
            if (!iswspace(c))
                continue;
            c = *w;
        }
        error((ErrorNumber)0xf20, (unsigned int)c);
    }
}

// @ 0x10a064c0
// regs: buf in ebx, off in eax
unsigned int __fastcall GetMultiByteIdInBuffer(unsigned char* buf, unsigned int off)
{
    unsigned int len = off + GetMultiByteString(buf + off);
    ValidateUnicodeIdentifier(buf, len);
    LookupId(HashBytes(buf, len), 0, len, false);
    return len;
}

// @ 0x10a06550
// Copies the identifier at Current_char (starting one byte back) to dst as UTF-8, converting UCNs; returns the number
// of bytes written and leaves Current_char on the first byte that is not part of the identifier.
unsigned int __fastcall GetMultiByteString(unsigned char* dst)
{
    unsigned char ucn[0x1004];
    unsigned char* out = dst;
    int cont = 0;                                    // continuation bytes still expected
    unsigned char* start;
    unsigned char* next;
    int n;

    Current_char--;
    start = Current_char;
top:
    {
        unsigned char c = *Current_char;
        next = Current_char + 1;
        Current_char = next;
        if (c != '\\' || cont != 0) {
            if (Charmap[c] == 0) {
                n = next - 1 - start;
                memcpy(out, start, n);
                out += n;
                if (Macro_depth < 1) {
                    if (io_eob() != 0)
                        fatal((FatalNumber)4);
                } else {
                    if (Nerrors < 1 && *next != 'R' && *next != 'A')
                        error((ErrorNumber)0x7e1);
                    handle_eos();
                }
                start = Current_char;
                goto top;
            }
            if (cont == 0) {
                if ((Contmap[c] & 3) == 0 && (Contmap[c] & 0x100) == 0)
                    goto finish;                     // not an identifier character
                int cb = Utf8Table()[c];
                if (cb == 0xff) {
                    if (!Prep)
                        error((ErrorNumber)0x7e2, (unsigned int)c);
                    cb = 1;
                }
                cont = cb - 1;
            } else {
                if ((c & 0xc0) != 0x80)
                    error((ErrorNumber)0x7e2, (unsigned int)c);
                cont--;
            }
            goto top;
        }
    }
    // a backslash outside a multibyte sequence
bslash:
    {
        unsigned char k = *Current_char;             // what follows the backslash
        next = Current_char;
        Current_char++;
        if (k == 0) {
            Current_char = next;
            n = next - 1 - start;
            memcpy(out, start, n);
            out += n;
            if (Macro_depth < 1) {
                if (io_eob() != 0)
                    fatal((FatalNumber)4);
            } else {
                if (Nerrors < 1 && *next != 'R' && *next != 'A')
                    error((ErrorNumber)0x7e1);
                handle_eos();
            }
            start = Current_char - 1;
            if (Nerrors > 0)
                goto top;
            goto bslash;
        }
        if (k == '\r') {
            Current_char = next;
            n = next - 1 - start;
            memcpy(out, start, n);
            out += n;
            checknl();
            start = Current_char;
            goto top;
        }
        if (k == 'u' || k == 'U') {
            n = (next + 1) - start - 2;
            memcpy(out, start, n);
            out += n;
            n = ConvertUCNToUTF8(ucn, k != 'u' ? 8 : 4);
            memcpy(out, ucn, n);
            out += n;
            start = Current_char;
            goto top;
        }
        // any other escape ends the identifier at the backslash
        n = next - 1 - start;
        memcpy(out, start, n);
        Current_char = next - 1;
        return (out + n) - dst;
    }
finish:
    n = next - 1 - start;
    memcpy(out, start, n);
    Current_char = next - 1;
    return (out + n) - dst;
}

// @ 0x10a06890
UTF8BytePerCharTable_t::UTF8BytePerCharTable_t()
{
    static const int ranges[4][3] = { { 0, 0x80, 1 }, { 0xc0, 0xe0, 2 }, { 0xe0, 0xf0, 3 }, { 0xf0, 0xf8, 4 } };
    memset(m_cb, 0xff, 0x100);
    for (int i = 0; i < 4; i++)
        memset(m_cb + ranges[i][0], ranges[i][2], ranges[i][1] - ranges[i][0]);
}

// @ 0x10a06940
// regs: c, fQuiet on the stack
int __fastcall GetBytesPerCharacter(unsigned char c, bool fQuiet)
{
    unsigned int cb = Utf8Table()[c];
    if (cb == 0xff) {
        if (!Prep && !fQuiet)
            error((ErrorNumber)0x7e2, (unsigned int)c);
        cb = 1;
    }
    return cb;
}

// @ 0x10a06990
template<> void NameBuffer_t<unsigned char, 4096, 4096>::Release()
{
    static bool fAlreadyDone;                        // 0x10a?c9ee
    if (!fAlreadyDone) {
        fAlreadyDone = true;
        m_scratch.m_fLive = false;
        int i = 0;
        while (CScratchBuffer::m_buffers[i] != &m_scratch)
            i++;
        CScratchBuffer::m_buffers[i] = 0;
        VirtualFree(m_scratch.m_base, 0, MEM_RELEASE);
    }
}
