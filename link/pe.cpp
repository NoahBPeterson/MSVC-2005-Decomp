// pe.obj (link.exe 0x488110-0x488530): PE header sizing and writing: header size for PE32/PE32+, one section
// header, and the headers proper (signature, COFF header, optional header). Status: pe.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#pragma warning(disable: 4201)

struct SEC;
class IMAGE {
public:
    union {
        char _size[0x400];
        AT(0x040, unsigned short, wMachine)
        AT(0x042, unsigned short, cSec)
        AT(0x044, unsigned long, dwTimeDateStamp)
        AT(0x048, unsigned long, ulSymTab)
        AT(0x04c, unsigned long, cSyms)
        AT(0x050, unsigned short, cbOptHdr)              // 0xe0 (PE32) / 0xf0 (PE32+)
        AT(0x054, unsigned short, wMagic)                // optional header: 0x10b / 0x20b
        AT(0x098, unsigned short, wSubsystem)
        AT(0x0c0, unsigned long, cDataDirs)
        AT(0x0c4, unsigned char, rgDataDir[0x80])
        AT(0x174, int, Tool)
        AT(0x260, unsigned long, cbDosStub)              // offset of the PE signature
        AT(0x26c, unsigned long, ulOptHdr64)
        AT(0x270, unsigned char, rgDataDirSrc[0x80])
        AT(0x3c1, bool, fPE32Plus)                       // 0: PE32
        AT(0x3c4, bool, fFlag3c4)
        AT(0x3c5, bool, fFlag3c5)
    };
    unsigned long CbHdrPE(unsigned long* pcbPeOff);                                  // 0x488110
    void WriteSectionHeaderPE(int fd, SEC* psec, struct _IMAGE_SECTION_HEADER* psh); // 0x488160
    void WriteHeaderPE(int fd);                                                      // 0x4881b0
};
struct _IMAGE_OPTIONAL_HEADER;
struct _IMAGE_OPTIONAL_HEADER64;
unsigned long __stdcall MappedWrite(FI* pfi, const void* pv, unsigned long cb);          // 0x415550
unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb);        // 0x414db0
void __stdcall ConvertOHdr64To32(unsigned long ulSrc, _IMAGE_OPTIONAL_HEADER64* p64, _IMAGE_OPTIONAL_HEADER* p32);   // 0x488410?

/* end of local declarations */

// @ 0x00488110
unsigned long IMAGE::CbHdrPE(unsigned long* pcbPeOff)
{
    if (!fPE32Plus) {
        cbOptHdr = 0xe0;
        wMagic = 0x10b;
    } else {
        cbOptHdr = 0xf0;
        wMagic = 0x20b;
    }
    unsigned long cb = cbDosStub + 0x18 + cbOptHdr;
    *pcbPeOff = cb;
    return cb + cSec * 0x28;
}

// @ 0x00488160
void IMAGE::WriteSectionHeaderPE(int fd, SEC* psec, _IMAGE_SECTION_HEADER* psh)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (pfi->flags & 8)
        MappedWrite(pfi, psh, 0x28);
    else
        BufferedWrite(pfi, psh, 0x28);
}

// @ 0x004881b0
void IMAGE::WriteHeaderPE(int fd)
{
    if (wSubsystem != 0xe) {
        unsigned int cMax;
        switch (wMachine) {
        case 0x14c: case 0x166: case 0x1a6: case 0x1c0: case 0x1c2:
        case 0x266: case 0x366: case 0x466: case 0xebc: case 0x8664:
            cMax = 0x60;
            break;
        case 0x200:
            cMax = 0xc6;
            break;
        default:
            cMax = 0xffff;
        }
        if (cMax < cSec)
            Warning(NULL, 0xfe8, (unsigned int)cSec, cMax);
    }
    unsigned long cbOff = cbDosStub;
    unsigned long dwErr = 0;
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (!(pfi->flags & 8)) {
        BufferedSeek(pfi, cbOff, 0);
    } else {
        pfi->ibCur = cbOff;
        if (pfi->cbMapView < cbOff && !ExtendMapView(pfi, cbOff, &dwErr) && !pfi->fNoFatal) {
            if (dwErr == 0x70)
                Fatal(pfi->szFileName, 0x49c);
            Fatal(pfi->szFileName, 0x452, pfi->ibCur);
        }
    }

    unsigned long sig = 0x4550;                  // "PE\0\0"
    if (fCtrlCSignal)
        BadExitCleanup();
    if (!(rgpfi[fd]->flags & 8))
        BufferedWrite(rgpfi[fd], &sig, 4);
    else
        MappedWrite(rgpfi[fd], &sig, 4);

    unsigned long coff[5];                       // IMAGE_FILE_HEADER
    coff[0] = *(unsigned long*)&wMachine;
    coff[1] = dwTimeDateStamp;
    coff[2] = ulSymTab;
    coff[3] = cSyms;
    coff[4] = *(unsigned long*)&cbOptHdr;
    if (Tool == 3 && (fFlag3c5 || fFlag3c4) && wSubsystem != 9)
        *(unsigned short*)&coff[0] = 0x14c;
    if (!fPE32Plus)
        coff[4] |= 0x1000000;                    // IMAGE_FILE_32BIT_MACHINE
    if (fCtrlCSignal)
        BadExitCleanup();
    if (!(rgpfi[fd]->flags & 8))
        BufferedWrite(rgpfi[fd], coff, 0x14);
    else
        MappedWrite(rgpfi[fd], coff, 0x14);

    if (!fPE32Plus) {
        unsigned char oh32[0xe0];
        ConvertOHdr64To32(ulOptHdr64, NULL, (_IMAGE_OPTIONAL_HEADER*)oh32);
        *(unsigned long*)(oh32 + 0x5c) = 0x10;  // NumberOfRvaAndSizes
        memcpy(oh32 + 0x60, rgDataDirSrc, 0x80);
        if (fCtrlCSignal)
            BadExitCleanup();
        if (rgpfi[fd]->flags & 8)
            MappedWrite(rgpfi[fd], oh32, 0xe0);
        else
            BufferedWrite(rgpfi[fd], oh32, 0xe0);
        return;
    }
    cDataDirs = 0x10;
    memcpy(rgDataDir, rgDataDirSrc, 0x80);
    if (fCtrlCSignal)
        BadExitCleanup();
    if (rgpfi[fd]->flags & 8)
        MappedWrite(rgpfi[fd], &wMagic, 0xf0);
    else
        BufferedWrite(rgpfi[fd], &wMagic, 0xf0);
}
