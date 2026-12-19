// c2.dll ioin.obj (F:\SP\vctools\compiler\utc\src\Common\ioin.c): reading the front end's IL stream. The stream
// is a byte buffer (ILMAP) whose cursor _PIlPtr->cur every reader advances byte by byte; small numbers are
// stored in one byte with 0x80 as the "escape, a wider value follows" marker. Also the file mapping of the IL
// file (FMapFile, ilmap_open) and its error reporting. First draft; per-function status in ioin.md.
#include "c2.h"
#include <stdio.h>
#include <wchar.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102 4996)
#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\Common\\ioin.c"

#define RB() (*PIlPtr->cur++)       // the byte at the cursor, advancing it
#define RBCH() (*(char*)PIlPtr->cur++)  // signed byte load (keeps the load 8-bit)

// 10b03280
unsigned long __fastcall keyread(void)
{
    unsigned long v[2];
    char* p = (char*)v;
    memset(v, 0, sizeof v);
    p[0] = RB();
    p[1] = RB();
    if (p[1] < 0) {                     // long form: 15 bits here, 16 more follow
        p[1] &= 0x7f;
        p[6] = RB();
        p[7] = RB();
        return v[0] | v[1] >> 1;
    }
    return v[0];
}

// 10b032e0
__declspec(noinline) short __fastcall short_read(void)
{
    unsigned long v;
    char c;
    memset(&v, 0, sizeof v);
    c = RB();
    ((char*)&v)[0] = c;
    c = RB();
    ((char*)&v)[1] = c;
    return (short)v;
}

// 10b03310
short __fastcall shread(void)
{
    unsigned long v;
    char c;
    memset(&v, 0, sizeof v);
    c = RB();
    if (c != -0x80)
        return (short)c;
    c = RB(); ((char*)&v)[0] = c;
    c = RB(); ((char*)&v)[1] = c;
    return (short)v;
}

// 10b03350
long __fastcall loread(void)
{
    long v;
    char c;
    memset(&v, 0, sizeof v);
    c = RB();
    if (c != -0x80)
        return (long)c;
    c = RB(); ((char*)&v)[0] = c;
    c = RB(); ((char*)&v)[1] = c;
    c = RB(); ((char*)&v)[2] = c;
    c = RB(); ((char*)&v)[3] = c;
    return v;
}

// 10b033a0 regs: lo eax, hi ecx
void __fastcall int64read(long* lo, long* hi)
{
    char c = RB();
    if (c != -0x80) {                   // one byte, sign-extended
        *hi = (c >= 0) - 1;
        *lo = (long)c;
        return;
    }
    c = RB(); ((unsigned char*)lo)[0] = c;
    c = RB(); ((unsigned char*)lo)[1] = c;
    c = RB(); ((unsigned char*)lo)[2] = c;
    c = RB(); ((unsigned char*)lo)[3] = c;
    c = RB(); ((unsigned char*)hi)[0] = c;
    c = RB(); ((unsigned char*)hi)[1] = c;
    c = RB(); ((unsigned char*)hi)[2] = c;
    c = RB(); ((unsigned char*)hi)[3] = c;
}

// 10b03430
__int64 __fastcall int64read_return(void)
{
    unsigned __int64 v;
    char c;
    memset(&v, 0, sizeof v);
    c = RB();
    if (c != -0x80)
        return (__int64)(int)c;
    c = RB(); ((char*)&v)[0] = c;
    c = RB(); ((char*)&v)[1] = c;
    c = RB(); ((char*)&v)[2] = c;
    c = RB(); ((char*)&v)[3] = c;
    c = RB(); ((char*)&v)[4] = c;
    c = RB(); ((char*)&v)[5] = c;
    c = RB(); ((char*)&v)[6] = c;
    c = RB(); ((char*)&v)[7] = c;
    return v;
}

// 10b034c0
long __fastcall long_read(void)
{
    long v;
    char c;
    memset(&v, 0, sizeof v);
    c = RB(); ((char*)&v)[0] = c;
    c = RB(); ((char*)&v)[1] = c;
    c = RB(); ((char*)&v)[2] = c;
    c = RB(); ((char*)&v)[3] = c;
    return v;
}

// 10b03500
unsigned long __fastcall flread(void)
{
    unsigned long v;
    int i;
    char c;
    for (i = 0; i < 4; i++) {
        c = RB();
        ((char*)&v)[i] = c;
    }
    return v;
}

// 10b03540
__int64 __fastcall doread(void)
{
    unsigned __int64 v;
    int i;
    char c;
    for (i = 0; i < 8; i++) {
        c = RB();
        ((char*)&v)[i] = c;
    }
    return v;
}

// 10b035b0: the 12 bytes of a long double, 6 bytes per pass
REALT __fastcall rtread(void)
{
    REALT r;
    unsigned char* p = (unsigned char*)&r + 2;
    char c;
    int i = 2;
    do {
        c = RB(); p[-2] = c;
        c = RB(); p[-1] = c;
        c = RB(); p[0] = c;
        c = RB(); p[1] = c;
        c = RB(); p[2] = c;
        c = RB(); p[3] = c;
        p += 6;
    } while (--i != 0);
    return r;
}

// 10b03620 regs: size ebx, dst stack. A zero-terminated UTF-8 string, at most size*3 bytes, widened into dst.
void __fastcall zswread(unsigned short* dst, int size)
{
    char* buf = (char*)_alloca(size * 3);
    char* end = buf + size * 3;
    char* p = buf;
    char c;
    do {
        c = RB();
        *p = c;
        if (p > end)
            ICE(0xf2);
        p++;
    } while (c != 0);
    MultiByteToWideChar(65001, 0, buf, -1, dst, size);
}

// 10b036b0 regs: size eax. A zero-terminated string of at most size bytes.
void __fastcall zsread(char* dst, int size)
{
    char* end = dst + size;
    char c;
    do {
        c = RB();
        *dst = c;
        if (dst > end)
            ICE(0xff);
        dst++;
    } while (c != 0);
}

// 10b03700 regs: dst eax
void __fastcall nread(int n, char* dst)
{
    char c;
    if (n > 0) {
        do {
            c = RB();
            *dst++ = c;
        } while (--n != 0);
    }
}

// 10b03730: a length-prefixed (shread-style) string into Tmp_bufname; returns the length.
// The two arguments are unused in 14.00 (the destination is the global Tmp_bufname).
short __fastcall lsread(char* dst, int size)
{
    char b = RB();
    short len;
    char* p = Tmp_bufname;
    if (b == -0x80) {
        unsigned char b1 = RB();
        unsigned char b2 = RB();
        len = (short)(b1 | b2 << 8);
    } else {
        len = (short)b;
    }
    if (len <= 0x1020) {
        if (len > 0) {
            unsigned n = (unsigned short)len;
            char c;
            do {
                c = RB();
                *p++ = c;
            } while (--n != 0);
        }
        return len;
    }
    ICE(0x111);
}

// 10b037c0 regs: size ecx; the three stack arguments are name, off, len. Maps a file (or a slice of it) read-only;
// returns the view, or 1 for an empty range. Failures are fatal (ilmap_error).
char* __fastcall FMapFile(unsigned short* name, unsigned* size, unsigned off, unsigned len)
{
    void* hFile;
    void* hMap;
    unsigned fsize;
    unsigned high[2];
    char* view;

    hFile = CreateFileW(name, 0x80000000, 1, 0, 3, 0, 0);
    if (hFile == (void*)-1)
        ilmap_error(name, GetLastError());
    fsize = GetFileSize(hFile, high);
    if (fsize == 0xffffffff) {
        CloseHandle(hFile);
        ilmap_error(name, GetLastError());
    }
    if (off + len >= fsize || len == 0)
        len = fsize - off;
    if (size)
        *size = len;
    if (len == 0) {
        CloseHandle(hFile);
        return (char*)1;
    }
    hMap = CreateFileMappingW(hFile, 0, 2, 0, 0, 0);
    if (hMap == 0) {
        CloseHandle(hFile);
        ilmap_error(name, GetLastError());
    }
    view = (char*)MapViewOfFile(hMap, 4, 0, off, len);
    CloseHandle(hFile);
    CloseHandle(hMap);
    if (view == 0)
        ilmap_error(name, GetLastError());
    return view;
}

// 10b038c0 regs: err eax. Maps a Win32 error to errno, then reports the file name with message 0xd3.
void __fastcall ilmap_error(unsigned short* name, unsigned err)
{
    int e;
    MSGENT* m;
    const unsigned short* msg;
    switch (err) {
    case 8:
    case 0xe:
        e = 0xc;                        // ENOMEM
        break;
    case 2:
    case 3:
        e = 2;                          // ENOENT
        break;
    default:
        e = 0xd;                        // EACCES
        break;
    }
    *_errno() = e;
    preload_msgs();
    for (m = MSGTAB; m->id != 0 && m->id != 0xd3; m++)
        ;
    msg = m->str;
    if (msg == 0)
        msg = L"";
    io_fatal(0x53, name, msg);
}

// 10b03950 regs: a ebx, b edi, map esi. Maps the file "<a><b>" and points the stream at it.
void __fastcall ilmap_open(unsigned short* a, unsigned short* b, ILMAP* map)
{
    wchar_t path[0x10a];
    char* p;
    if (wcslen(a) + wcslen(b) < 0x104) {
        wcscpy_s(path, 0x104, a);
        wcscat_s(path, 0x104, b);
        p = FMapFile(path, &map->aux, 0, 0);
        map->base = (u8*)p;
        map->cur = (u8*)p;
        return;
    }
    ICE(0x17e);
}

// 10b03a10 regs: b ecx, a ebx. fopen("<a><b>", "rb"); a failure reports message 0xd3 for the path.
// The third argument is unused in 14.00.
struct _iobuf* __fastcall il_file(unsigned short* b, unsigned short* a, unsigned short* unused)
{
    wchar_t path[0x10a];
    FILE* f = 0;
    if (wcslen(a) + wcslen(b) < 0x104) {
        wcscpy_s(path, 0x104, a);
        wcscat_s(path, 0x104, b);
        if (_wfopen_s(&f, path, L"rb") != 0)
            io_fatal(0x53, path, GetMsgW(0xd3));
        return f;
    }
    ICE(0x1a2);
}

// 10b03b00: a one-byte value below 0x80, or a 2/3-byte form (0x80 bit set; 0x40 selects three bytes)
unsigned int __fastcall primtype_read(void)
{
    char b0 = RB();
    if (b0 & 0x80) {                    // long form
        unsigned char b1 = RB();
        if (b0 & 0x40) {
            unsigned char b2 = RB();
            return ((b1 & 0x7f) << 8 | (b0 & 0x7f)) << 8 | b2;
        }
        return (b0 & 0x7f) << 8 | b1;
    }
    return (unsigned char)b0;
}
