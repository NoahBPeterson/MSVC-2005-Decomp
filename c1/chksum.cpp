// chksum.obj: InitCrc builds the lookup tables of the checksum used for source signatures (a 16-bit CRC
// split into high and low byte tables, plus a parity table).
// Status: src/c1/chksum.md.
#include "c1.h"

#define C1_FILE "chksum.c"

/* local declarations: to merge into the shared headers */
extern unsigned char crcTea[256];                    // 0x10aa4600 parity-style table
extern unsigned char crcTh[256];                     // 0x10aa4700 high byte of the CRC of each byte value
extern unsigned char crcTl[256];                     // 0x10aa4800 low byte
extern int const crcTaps[];                          // 0x10a7cbb0 bit positions {0,1,3,6,8,13,15,-1}
void __fastcall InitCrc();                           // 0x10a1cf70

unsigned char crcTea[256];
unsigned char crcTh[256];
unsigned char crcTl[256];

// @ 0x10a1cf70
void __fastcall InitCrc()
{
    for (unsigned int i = 0; i < 256; i++) {
        unsigned char hi = 0, lo = 0;
        crcTh[i] = 0;
        crcTl[i] = 0;
        for (unsigned int j = 0; j < 8; j++) {
            unsigned char a = 0, b = 0;
            int const* t = crcTaps;
            do {
                unsigned int k = *t + j;
                if (k < 8)
                    b ^= (unsigned char)(i >> k);
                else if (k < 16)
                    a ^= (unsigned char)(i >> (k - 8));
                else
                    break;
                t++;
            } while (*t != -1);
            lo |= (b & 1) << j;
            hi |= (a & 1) << j;
        }
        crcTh[i] = hi;
        crcTl[i] = lo;
    }
    for (unsigned int i = 0; i < 256; i++) {
        unsigned char v = (unsigned char)(((i & 1) << 1) ^ i);
        v ^= (v & 2) << 1;
        v ^= (v & 4) << 1;
        v ^= (v & 1) << 3;
        v ^= (v & 8) << 1;
        v ^= (v & 2) << 3;
        v ^= (v & 0x10) << 1;
        v ^= (v & 4) << 3;
        v ^= (v & 0x20) << 1;
        v ^= (v & 8) << 3;
        v ^= (v & 0xc0) << 1;
        crcTea[i] = ((v & 0xf0) << 3) ^ v;
    }
}

int const crcTaps[] = { 0, 1, 3, 6, 8, 13, 15, -1 };
