// utf8.obj: UTF-8 <-> UTF-16 conversion used by the scanner and PCH/IDB name handling. Each takes a "max" (cchMax /
// cbMax); zero means "count only, write nothing", otherwise running out of room sets ERROR_INSUFFICIENT_BUFFER (0x7a)
// and returns 0. U+2028/U+2029 encode as CR LF; lone surrogates encode as three-byte sequences.
// c1.dll 0x10a19c70-0x10a1a2d0, 4 rows. Status: src/c1/utf8.md.
// c1.h guesses this prototype from a caller; the callee reads (src in ecx, dst in edx, cb, cchMax), so rename the
// header's copy out of the way.
#define UTF8ToUnicodeCch UTF8ToUnicodeCch_c1h
#include "c1.h"
#undef UTF8ToUnicodeCch

#define C1_FILE "utf8.c"

/* local declarations: to merge into the shared headers */
// Register roles under LTCG: the pointer arguments arrive in eax/ecx/edx/edi; the parameter lists below put them in
// the first slots so the generated stand-in callers pass them.

// @ 0x10a19c70
// Decodes cb bytes of UTF-8 at src into dst (UTF-16). Returns the UTF-16 length.
extern "C" unsigned int __fastcall UTF8ToUnicodeCch(unsigned char const* src, unsigned short* dst, int cb,
                                                    unsigned int cchMax)
{
    unsigned int cch = 0;
    int nCont = 0;                                   // continuation bytes still expected
    unsigned int cp = 0;
    bool fFour = false;                              // the sequence is a four-byte one (needs a surrogate pair)
    bool fRoom = true;
    unsigned int pos = 1;
    while (cb != 0) {
        cb--;
        if (cchMax != 0 && cchMax <= cch) {
            SetLastError(0x7a);
            return 0;
        }
        unsigned char b = *src;
        if ((signed char)b >= 0) {                   // ASCII
            if (cchMax != 0)
                dst[cch] = b;
            fFour = false;
            cch++;
            pos++;
        } else if ((b & 0x40) == 0) {                // continuation byte
            if (nCont == 0) {
                fFour = false;
            } else {
                nCont--;
                if (fFour) {
                    cp = (b & 0x3f) | (cp << 6);
                    if (nCont == 0) {
                        if (cchMax != 0 && pos < cchMax) {
                            if (cchMax <= cch)
                                fatal_varargs(FATAL_ICE, "F:\\SP\\VCTOOLS\\Compiler\\CxxFE\\sl\\P1\\C\\utf8.c", 0x4f);
                            dst[cch] = (unsigned short)(((cp - 0x10000) >> 10) - 0x2800);
                            dst[cch + 1] = (unsigned short)((cp & 0x3ff) + 0xdc00);
                        }
                        cch += 2;
                        pos += 2;
                        fFour = false;
                    }
                } else {
                    if (cchMax != 0) {
                        dst[cch] = (unsigned short)(dst[cch] << 6);
                        dst[cch] |= (unsigned short)(b & 0x3f);
                    }
                    if (nCont == 0) {
                        cch++;
                        pos++;
                    }
                }
            }
        } else if (nCont < 1) {                      // a lead byte: count its length
            unsigned char l = b;
            while ((signed char)l < 0) {
                l = (unsigned char)(l * 2);
                nCont++;
            }
            if (nCont == 4) {
                cp = (unsigned int)((signed char)l >> 4);
                fFour = true;
            }
            if (cchMax != 0)
                dst[cch] = (unsigned short)((signed char)l >> (nCont & 0x1f));
            nCont--;
        } else {                                     // a lead byte inside a sequence: the sequence was cut short
            nCont = 0;
            fFour = false;
            cch++;
            pos++;
        }
        src++;
    }
    (void)fRoom;
    return cch;
}

// @ 0x10a19e00
// Encodes cch UTF-16 units at src into dst as UTF-8. Returns the byte length.
extern "C" unsigned int __fastcall UnicodeToUTF8Cch(unsigned short const* src, unsigned char* dst, int cch,
                                                    unsigned int cbMax)
{
    unsigned int cb = 0;
    unsigned int hi = 0;                             // a pending high surrogate
    bool fFull = false;
    for (; cch != 0; cch--, src++) {
        if (cbMax != 0 && cbMax <= cb) {
            fFull = true;
            break;
        }
        unsigned int c = *src;
        bool fDone = false;
        if (c < 0xd800 || c > 0xdbff) {
            if ((unsigned short)hi != 0) {           // the pending high surrogate
                if (c < 0xdc00 || c > 0xdfff) {      // not followed by a low one: encode it alone
                    if (cbMax != 0) {
                        if (cb + 2 >= cbMax) {
                            fFull = true;
                            break;
                        }
                        dst[cb] = (unsigned char)((hi >> 12) | 0xe0);
                        dst[cb + 1] = (unsigned char)(((hi >> 6) & 0x3f) | 0x80);
                        dst[cb + 2] = (unsigned char)((hi & 0x3f) | 0x80);
                    }
                    cb += 3;
                } else {                             // a pair: one four-byte sequence
                    if (cbMax != 0) {
                        if (cb + 3 >= cbMax) {
                            fFull = true;
                            break;
                        }
                        unsigned int cp = (hi - 0xd7f7) * 0x400 + c;
                        dst[cb] = (unsigned char)((cp >> 18) | 0xf0);
                        dst[cb + 1] = (unsigned char)(((cp >> 12) & 0x3f) | 0x80);
                        dst[cb + 2] = (unsigned char)(((cp >> 6) & 0x3f) | 0x80);
                        dst[cb + 3] = (unsigned char)((cp & 0x3f) | 0x80);
                    }
                    cb += 4;
                    fDone = true;
                }
                hi = 0;
            }
            if (!fDone) {
                if (c < 0x80) {
                    if (cbMax != 0) {
                        if (cbMax <= cb)
                            fatal_varargs(FATAL_ICE, "F:\\SP\\VCTOOLS\\Compiler\\CxxFE\\sl\\P1\\C\\utf8.c", 0x144);
                        dst[cb] = (unsigned char)c;
                    }
                    cb++;
                } else if (c < 0x800) {
                    if (cbMax != 0) {
                        if (cbMax <= cb + 1) {
                            fFull = true;
                            break;
                        }
                        dst[cb] = (unsigned char)((c >> 6) | 0xc0);
                        dst[cb + 1] = (unsigned char)((c & 0x3f) | 0x80);
                    }
                    cb += 2;
                } else if (c == 0x2028 || c == 0x2029) {
                    dst[cb] = 0xd;
                    dst[cb + 1] = 10;
                    cb += 2;
                } else {
                    if (cbMax != 0) {
                        if (cbMax <= cb + 2) {
                            fFull = true;
                            break;
                        }
                        dst[cb] = (unsigned char)((c >> 12) | 0xe0);
                        dst[cb + 1] = (unsigned char)(((c >> 6) & 0x3f) | 0x80);
                        dst[cb + 2] = (unsigned char)((c & 0x3f) | 0x80);
                    }
                    cb += 3;
                }
            }
        } else {                                     // a high surrogate
            if (cbMax == 0) {
                cb += 3;
            } else if ((unsigned short)hi != 0) {    // two in a row: flush the first alone
                if (cb + 2 >= cbMax) {
                    fFull = true;
                    break;
                }
                dst[cb] = (unsigned char)((hi >> 12) | 0xe0);
                dst[cb + 1] = (unsigned char)(((hi >> 6) & 0x3f) | 0x80);
                dst[cb + 2] = (unsigned char)((hi & 0x3f) | 0x80);
                cb += 3;
            }
            hi = c;
        }
    }
    if (!fFull && (unsigned short)hi != 0) {        // a trailing lone high surrogate
        if (cbMax == 0)
            return cb;
        if (cb + 2 < cbMax) {
            dst[cb] = (unsigned char)((hi >> 12) | 0xe0);
            dst[cb + 1] = (unsigned char)(((hi >> 6) & 0x3f) | 0x80);
            dst[cb + 2] = (unsigned char)((hi & 0x3f) | 0x80);
            cb += 3;
        } else {
            fFull = true;
        }
    }
    if (cbMax != 0 && fFull) {
        SetLastError(0x7a);
        cb = 0;
    }
    return cb;
}

// @ 0x10a1a1b0
// How many UTF-16 units do cb bytes of UTF-8 decode to? (cb in eax)
extern "C" int __fastcall UnicodeLengthOfUTF8Cb(unsigned char const* src, int cb)
{
    int n = 0;
    int nCont = 0;
    unsigned int cp = 0;
    while (cb != 0) {
        unsigned char b = *src++;
        cb--;
        if (b <= 0x7f) {
            n++;
        } else if ((b & 0x40) == 0) {
            if (nCont == 0) {
                n++;
            } else {
                cp = (b & 0x3f) | (cp << 6);
                nCont--;
                if (nCont == 0) {
                    n++;
                    if (cp - 0x10000 < 0x100000)
                        n++;                         // needs a surrogate pair
                }
            }
        } else {
            if (nCont != 0)
                n++;
            unsigned int l = b;
            while ((signed char)l < 0) {
                l = (unsigned char)(l * 2);
                nCont++;
            }
            cp = l >> (nCont & 0x1f);
            nCont--;
        }
    }
    return n;
}

// @ 0x10a1a230
// How many UTF-8 bytes do cch UTF-16 units encode to?
extern "C" int __fastcall UTF8LengthOfUnicodeCch(int cch, unsigned short const* src)
{
    int n = 0;
    unsigned short const* p = src;
    unsigned short const* end = src + cch;
    while (p < end) {
        unsigned int c = *p++;
        if (c - 0xd800 < 0x400) {                    // a high surrogate
            if (p >= end)
                return n;
            if (*p - 0xdc00 < 0x400) {
                c = (c - 0xd7f7) * 0x400 + *p;
                p++;
            } else {
                n += 3;
                continue;
            }
        }
        if (c < 0x80)
            n += 1;
        else if (c < 0x800)
            n += 2;
        else if (c < 0x10000)
            n += 3;
        else if (c > 0x10ffff)
            n += 2;
        else
            n += 4;
    }
    return n;
}
