// c2.dll p2pragma.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\p2pragma.obj): reads the operands of a
// #pragma / comment IL node (OPPRAGMA family) from the IL stream, as described by the per-pragma attribute string
// Pragma_attrs[kind]. First draft: see p2pragma.md.
#include "c2.h"
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)
#define ICE_FILE C2_SRCDIR L"p2pragma.c"

// one 16-bit value of the IL stream: a signed byte, or 0x80 followed by two bytes (low, high)
static __forceinline short ReadCompactShort(ILMAP* il)
{
    unsigned char* p;
    short v;
    signed char c;
    unsigned char lo, hi;
    p = il->cur;
    v = 0;
    c = (signed char)*p++;
    il->cur = p;
    if (c != -0x80)
        return c;
    lo = *p++;
    il->cur = p;
    *(char*)&v = (char)lo;
    hi = *p++;
    il->cur = p;
    ((char*)&v)[1] = (char)hi;
    return v;
}

extern void* __cdecl _memcpy(void*, const void*, unsigned int);   // asm name; memcpy is an intrinsic in inline asm

// 10bba130 read_pragma_info: walk the attribute string of the node's pragma kind; each character says how to read
// the next operand
void __fastcall read_pragma_info(PRAGNODE* n)
{
    char* volatile a = Pragma_attrs[n->kind].attrs;
    int i, len;
    int buf[58];

    if (a == 0)
        return;
    for (; *a != 0; a++) {
        switch (*a) {
        case 'l':                   // a line number
            if (!LinenumbersAre32bit) {
                n->u10.i64.lo = (unsigned short)shread();
                n->u10.i64.hi = 0;
                break;
            }
            /* fall through: 32-bit lines use the long read */
        case 0x14:                  // 32-bit value, sign-extended to 64 bits
            n->u10.i64.lo = loread();
            n->u10.i64.hi = n->u10.i64.lo >> 31;
            break;
        case 's':                   // a source file
            n->u20.file = getfilename(keyread());
            Filename = n->u20.file->name;
            n->op = 0x56;
            break;
        case 0x0b:                  // a comment record
            read_comment(*PIlPtr->cur++);
            break;
        case 0x0c:                  // a string: counted, copied to the pool
            len = lsread(Tmp_bufname, 0x1020);
            n->u10.str = (char*)getmem(0, len + 1);
            Tmp_bufname[len] = 0;
            memcpy(n->u10.str, Tmp_bufname, len + 1);
            break;
        case 0x0e:                  // 16-bit value
            n->u10.s16 = shread();
            break;
        case 0x15:                  // 16-bit value, sign-extended to 64 bits
            n->u10.i64.lo = shread();
            n->u10.i64.hi = n->u10.i64.lo >> 31;
            break;
        case 0x16:
            Key = P2_Start_Key = keyread();
            break;
        case 0x17:                  // warning table: copied out of the stack buffer
            len = ReadWarningInfo((short*)buf, 0) * 4;
            n->u20.warn = (struct warning_struct*)getmem(0, len);
            memcpy(n->u20.warn, buf, len);
            break;
        case 0x1a:                  // a list of (key, short) pairs
            n->count = shread();
            n->u10.list = (void*)getmem(0, 0xc);
            n->u10.list->keys = (int*)getmem(0, n->count * 4);
            n->u10.list->vals = (short*)getmem(0, n->count * 2);
            n->u10.list->n = n->count;
            for (i = 0; i < n->count; i++) {
                n->u10.list->keys[i] = keyread();
                n->u10.list->vals[i] = ReadCompactShort(PIlPtr);
            }
            break;
        case 0x0d:
            ICE(0x57);
        default:
            ICE(0x95);
        }
    }
}

// 10bba400 ReadWarningInfo: read (warning, level) pairs up to the terminating -1 into w; only known warnings are
// kept. Returns the number of entries including the terminator.
#pragma inline_depth(0)
int __fastcall ReadWarningInfo(short* w, int unused)
{
    int count = 1;

    for (;;) {
        short code = ReadCompactShort(PIlPtr);
        *w = code;
        if (code == -1)
            break;
        {
            int wc = code;
            if (wc < 0x2bc)
                wc += 0x2bc;
            if (is_known_warning(wc)) {
                unsigned char* p = PIlPtr->cur;
                signed char level = (signed char)*p++;
                PIlPtr->cur = p;
                w[1] = level;
                count++;
                w += 2;
                if (count >= 0x39)
                    ICE(0xb8);
            } else {
                PIlPtr->cur++;            // skip its level byte
            }
        }
    }
    return count;
}
#pragma inline_depth()
