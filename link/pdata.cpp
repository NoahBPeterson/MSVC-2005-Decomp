// pdata.obj (link.exe 0x4861c0-0x4872ff): the exception-handling function tables (.pdata) of the targets: reading the
// table and its base relocations back from the image file (LoadPdata, LoadRelocs) and printing them for DUMPBIN-style
// /EXCEPTIONS output (DumpFunctionTable, DumpObjFunctionTable, DumpDbgFunctionTable), plus PdataMgr's machine predicates.
// Status: pdata.md.
#define _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES 1      // sprintf<12>(char (&)[12], ...) is the CRT's template overload
#include "link.h"
#include <wchar.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

class IMAGE; struct DUMPSTATE; struct TFIXUP;
enum DFT { DFT_FIRST = 0 };

// only the two data directories DumpFunctionTable reads from the DUMPSTATE are used
struct DUMP_DIRS {
    char _p0[0x10]; IMAGE_DATA_DIRECTORY ddReloc;       // 0x10
    char _p1[0x38 - 0x18]; IMAGE_DATA_DIRECTORY ddException;    // 0x38
};

#define FLD(T, p, off) (*(T*)((char*)(p) + (off)))
#define IMG_pobjDump(p)     (p)
#define IMG_machine(p)      FLD(unsigned short, p, 0x40)
#define IMG_cSections(p)    FLD(unsigned short, p, 0x42)
#define IMG_cbOptHdr(p)     FLD(unsigned short, p, 0x50)
#define IMG_baseLo(p)       FLD(unsigned long, p, 0x6c)
#define IMG_fDumpUnwindInfo(p) FLD(bool, p, 0x1dd)
#define IMG_ibNtHeaders(p)  FLD(unsigned long, p, 0x260)

extern _IMAGE_SECTION_HEADER const NullSectionHdr;      // 0x402538
extern int FileReadHandle;                              // 0x4a8334
extern IMAGE* pimageDump;                               // 0x4a8338
extern DFT dft;                                         // 0x4a833c

void __stdcall FileRead(int fd, void* pv, unsigned int cb);                         // 0x4214b0 (cimplib)
bool __stdcall FPrintSymbolName(const DUMPSTATE* pds, const wchar_t* sz, unsigned long ib);   // 0x43e8e0
void __stdcall DumpIa64UnwindInfo(int fd, const DUMPSTATE* pds, unsigned long ib, const _IMAGE_RUNTIME_FUNCTION_ENTRY* prf);   // 0x452ad0
void __stdcall DumpX64UnwindInfo(int fd, const DUMPSTATE* pds, unsigned long ib);   // 0x49bb20

class PdataMgr {
public:
    static bool __stdcall FUseNewPdata(unsigned short wMachine);
    static bool __stdcall FUseCompressedPdata(unsigned short wMachine);
};

// @ 0x4861c0: base relocations of the image file at rva/cb (as IMAGE_BASE_RELOCATION blocks) as a list of fixup rvas
void __stdcall LoadRelocs(_IMAGE_SECTION_HEADER* phdr, unsigned long rva, unsigned long cb, int fd,
                          TFIXUP** pprgfixup, unsigned long* pcfixup)
{
    unsigned long ibFile = (phdr->PointerToRawData - phdr->VirtualAddress) + rva;
    unsigned long cAlloc = (cb == 0) ? 1 : cb >> 1;
    unsigned long* rgfixup = (unsigned long*)PvAllocInl(cAlloc * 4);
    unsigned long cfixup = 0;

    FileSeek(fd, ibFile, SEEK_SET);
    if (cb != 0) {
        unsigned short* rgw = (unsigned short*)PvAllocInl(0xffff);
        while (cb != 0) {
            unsigned long hdr[2];                       // IMAGE_BASE_RELOCATION: page rva, block size
            FileRead(fd, hdr, 8);
            if (hdr[1] <= 8)
                break;
            unsigned long cbBlock = hdr[1] - 8;
            FileRead(fd, rgw, cbBlock);
            unsigned int cw = cbBlock >> 1;
            for (unsigned int iw = 0; iw < cw; iw++) {
                if (rgw[iw] != 0) {
                    rgfixup[cfixup] = (rgw[iw] & 0xfff) + hdr[0];
                    if ((rgw[iw] & 0xf000) == 0x4000)           // HIGHADJ takes the next word too
                        iw++;
                    cfixup++;
                }
            }
            cb -= hdr[1];
        }
        HeapFree(Heap::hheap, 0, rgw);
    }
    *(unsigned long**)pprgfixup = rgfixup;
    *pcfixup = cfixup;
}

// @ 0x4863d0: find the .pdata and relocation sections by their rvas, read the function table and the fixups
void __stdcall LoadPdata(IMAGE* pimage, int fd, unsigned long rvaPdata, unsigned long cbPdata,
                         unsigned long rvaReloc, unsigned long cbReloc,
                         _IMAGE_SECTION_HEADER* phdrPdata, _IMAGE_SECTION_HEADER* phdrReloc,
                         _IMAGE_ALPHA_RUNTIME_FUNCTION_ENTRY** ppAlpha, _IMAGE_CE_RUNTIME_FUNCTION_ENTRY** ppCE,
                         _IMAGE_RUNTIME_FUNCTION_ENTRY** ppRF, unsigned long* pcEntries,
                         TFIXUP** pprgfixup, unsigned long* pcfixup)
{
    *phdrPdata = NullSectionHdr;
    *phdrReloc = NullSectionHdr;

    FileSeek(fd, IMG_cbOptHdr(pimage) + 0x18 + IMG_ibNtHeaders(pimage), SEEK_SET);
    for (unsigned int isec = 0; isec < IMG_cSections(pimage); isec++) {
        _IMAGE_SECTION_HEADER hdr;
        FileRead(fd, &hdr, sizeof(hdr));
        if (hdr.VirtualAddress <= rvaPdata && rvaPdata < hdr.VirtualAddress + hdr.SizeOfRawData)
            *phdrPdata = hdr;
        else if (hdr.VirtualAddress <= rvaReloc && rvaReloc < hdr.VirtualAddress + hdr.SizeOfRawData)
            *phdrReloc = hdr;
    }

    FileSeek(fd, phdrPdata->PointerToRawData, SEEK_SET);
    unsigned long cEntries;
    void* pv;
    if (PdataMgr::FUseCompressedPdata(IMG_machine(pimage))) {
        cEntries = cbPdata >> 3;
        pv = PvAllocInl(cbPdata);
        FileRead(fd, pv, cbPdata);
        *ppCE = (_IMAGE_CE_RUNTIME_FUNCTION_ENTRY*)pv;
    } else if (PdataMgr::FUseNewPdata(IMG_machine(pimage))) {
        cEntries = cbPdata / 0xc;
        pv = PvAllocInl(cbPdata);
        FileRead(fd, pv, cbPdata);
        *ppRF = (_IMAGE_RUNTIME_FUNCTION_ENTRY*)pv;
    } else {
        cEntries = cbPdata / 0x14;
        pv = PvAllocInl(cbPdata);
        FileRead(fd, pv, cbPdata);
        *ppAlpha = (_IMAGE_ALPHA_RUNTIME_FUNCTION_ENTRY*)pv;
    }
    LoadRelocs(phdrReloc, rvaReloc, cbReloc, fd, pprgfixup, pcfixup);
    *pcEntries = cEntries;
}

// @ 0x486790: the /EXCEPTIONS function table of a .dbg file
void __stdcall DumpDbgFunctionTable(int fd, DFT dftIn, const DUMPSTATE* pds, unsigned long cb, unsigned long ib)
{
    int fdIn = FileReadHandle;
    if ((int)dft == 5) {                                // 0x18-byte entries
        unsigned int c = cb / 0x18;
        InfoPrintf(L"\nFunction Table (%u)\n\n         Begin     End       Prolog    Function Name\n\n", c);
        unsigned long off = 0;
        FileSeek(fdIn, ib, SEEK_SET);
        for (; c != 0; c--) {
            unsigned long rg[6];
            FileRead(fdIn, rg, 0x18);
            InfoPrintf(L"%08X %08X  %08X  %08X", off, rg[0], rg[1], rg[2], rg[3], rg[4], rg[5]);
            FPrintSymbolName(pds, NULL, 0);
            InfoPutc(L'\n');
            off += 0x18;
        }
    } else {
        unsigned int c = cb / 0xc;
        InfoPrintf(L"\nFunction Table (%u)\n\n         Begin     End       Prolog    Function Name\n\n", c);
        unsigned long off = 0;
        FileSeek(fdIn, ib, SEEK_SET);
        for (; c != 0; c--) {
            unsigned long rg[3];
            FileRead(fdIn, rg, 0xc);
            InfoPrintf(L"%08X %08X  %08X  %08X", off, rg[0], rg[1], rg[2]);
            FPrintSymbolName(pds, NULL, 0);
            InfoPutc(L'\n');
            off += 0xc;
        }
    }
}

// @ 0x486a50: file offset of the unwind data at rva (0 if rva is odd = not a pointer)
bool __stdcall FUnwindDataFileOffset(IMAGE* pimage, int fd, unsigned long rva, unsigned long* pib)
{
    if ((rva & 1) == 0) {
        unsigned int isec = 0;
        _IMAGE_SECTION_HEADER hdr;
        FileSeek(fd, IMG_cbOptHdr(pimage) + 0x18 + IMG_ibNtHeaders(pimage), SEEK_SET);
        if (IMG_cSections(pimage) != 0) {
            do {
                FileRead(fd, &hdr, sizeof(hdr));
                if (hdr.VirtualAddress <= rva && rva < hdr.SizeOfRawData + hdr.VirtualAddress)
                    break;
            } while (++isec < IMG_cSections(pimage));
        }
        if (isec != IMG_cSections(pimage)) {
            *pib = (hdr.PointerToRawData - hdr.VirtualAddress) + rva;
            return true;
        }
        *pib = 0;
    }
    return false;
}

// @ 0x486bb0: print the function table of the image being dumped, with a Y/N column for "has a base relocation"
void __stdcall DumpFunctionTable(int fdIn, const DUMPSTATE* pds, IMAGE* pimage)
{
    const DUMP_DIRS* pdd = (const DUMP_DIRS*)pds;
    IMAGE* pimg = pimageDump;
    int fd = FileReadHandle;
    _IMAGE_SECTION_HEADER hdrPdata, hdrReloc;
    _IMAGE_ALPHA_RUNTIME_FUNCTION_ENTRY* pAlpha;
    _IMAGE_CE_RUNTIME_FUNCTION_ENTRY* pCE;
    _IMAGE_RUNTIME_FUNCTION_ENTRY* pRF;
    unsigned long cEntries;
    unsigned long* rgfixup;
    unsigned long cfixup;

    LoadPdata(pimg, fd, pdd->ddException.VirtualAddress, pdd->ddException.Size, pdd->ddReloc.VirtualAddress,
              pdd->ddReloc.Size, &hdrPdata, &hdrReloc, &pAlpha, &pCE, &pRF, &cEntries, (TFIXUP**)&rgfixup, &cfixup);

    unsigned long rvaCur = hdrPdata.VirtualAddress;
    unsigned long ifix = 0;
    if (cfixup != 0) {
        for (; ifix < cfixup; ifix++) {
            if (rgfixup[ifix] > rvaCur - 1 + 0 && rgfixup[ifix] >= rvaCur)
                break;
        }
    }

    void* pvTable;
    unsigned short wMachine = IMG_machine(pimg);
    if (PdataMgr::FUseCompressedPdata(wMachine)) {
        InfoPrintf(L"\nFunction Table (%u)\n\n           Begin    End      Prolog   Excpt 32bit Fixup Function Name\n\n", cEntries);
        pvTable = pCE;
        for (unsigned long i = 0; i < cEntries; i++) {
            unsigned long ulBegin = pCE[i].FuncStart;
            unsigned long ulInfo = ((unsigned long*)pCE)[i * 2 + 1];
            unsigned int f32 = (ulInfo >> 30) & 1;
            InfoPrintf(L"  %08X %08X %08X %08X   %c     %c     ", i * 8, ulBegin,
                       (((ulInfo >> 8) & 0x3fffff) << (f32 + 1)) + ulBegin,
                       ((ulInfo & 0xff) << (f32 + 1)) + ulBegin,
                       (ulInfo & 0x80000000) != 0 ? 'Y' : 'N', f32 != 0 ? 'Y' : 'N');
            if (ifix < cfixup && rgfixup[ifix] == rvaCur) {
                InfoPutc(L'Y');
                ifix++;
            } else {
                InfoPutc(L'N');
            }
            rvaCur += 8;
            FPrintSymbolName(pds, NULL, 0);
            InfoPutc(L'\n');
        }
    } else if (PdataMgr::FUseNewPdata(wMachine)) {
        InfoPrintf(L"\nFunction Table (%u)\n\n           Begin    End      Info      Function Name\n\n", cEntries);
        pvTable = pRF;
        for (unsigned long i = 0; i < cEntries; i++) {
            InfoPrintf(L"  %08X %08X %08X %08X", i * 0xc, pRF[i].BeginAddress, pRF[i].EndAddress, pRF[i].UnwindInfoAddress);
            FPrintSymbolName(pds, NULL, 0);
            InfoPutc(L'\n');
            if (IMG_fDumpUnwindInfo(pimg)) {
                unsigned long ibUnwind;
                if (FUnwindDataFileOffset(pimg, fd, pRF[i].UnwindInfoAddress, &ibUnwind)) {
                    if (IMG_machine(pimg) == 0x200)
                        DumpIa64UnwindInfo(fd, pds, ibUnwind, &pRF[i]);
                    else if (IMG_machine(pimg) == 0x8664)
                        DumpX64UnwindInfo(fd, pds, ibUnwind);
                }
            }
        }
    } else {
        InfoPrintf(L"\nFunction Table (%u)\n\n           Begin    End      Excptn   ExcpDat  Prolog   Type        Fixups Function Name\n\n", cEntries);
        pvTable = pAlpha;
        unsigned long rvaBase = IMG_baseLo(pimg) + hdrPdata.VirtualAddress;
        for (unsigned long i = 0; i < cEntries; i++) {
            char szType[12];
            unsigned long ulPrologEnd = pAlpha[i].PrologEndAddress & 0xfffffffc;
            if (ulPrologEnd < pAlpha[i].BeginAddress || pAlpha[i].EndAddress < ulPrologEnd)
                sprintf(szType, "%u->%08X", pAlpha[i].PrologEndAddress & 3, ulPrologEnd - rvaBase);
            else
                strcpy(szType, "Primary");
            InfoPrintf(L"  %08X %08X %08X %08X %08X %08X %-11S ", i * 0x14, pAlpha[i].BeginAddress, pAlpha[i].EndAddress,
                       pAlpha[i].ExceptionHandler, pAlpha[i].HandlerData, pAlpha[i].PrologEndAddress, szType);
            for (int k = 0; k < 5; k++) {
                if (ifix < cfixup && rgfixup[ifix] == rvaCur) {
                    InfoPutc(L'Y');
                    ifix++;
                } else {
                    InfoPutc(L'N');
                }
                rvaCur += 4;
            }
            FPrintSymbolName(pds, NULL, 0);
            InfoPutc(L'\n');
        }
    }
    HeapFree(Heap::hheap, 0, pvTable);
    HeapFree(Heap::hheap, 0, rgfixup);
}

// @ 0x487070: the function table of one section of an object file (read straight from the file)
void __stdcall DumpObjFunctionTable(int fd, unsigned short wMachine, _IMAGE_SECTION_HEADER* phdr, short isec)
{
    int fdIn = FileReadHandle;
    if (PdataMgr::FUseCompressedPdata(wMachine)) {
        unsigned int c = phdr->SizeOfRawData >> 3;
        InfoPrintf(L"\nFunction Table #%d (%u)\n\n           Begin    End      Prolog   Excpt 32bit\n\n", (int)isec, c);
        unsigned long off = 0;
        for (; c != 0; c--) {
            unsigned long rg[2];
            FileRead(fdIn, rg, 8);
            unsigned int f32 = (rg[1] >> 30) & 1;
            InfoPrintf(L"  %08X %08X %08X %08X   %c     %c\n", off, rg[0],
                       (((rg[1] >> 8) & 0x3fffff) << (f32 + 1)) + rg[0],
                       ((rg[1] & 0xff) << (f32 + 1)) + rg[0],
                       (rg[1] & 0x80000000) != 0 ? 'Y' : 'N', f32 != 0 ? 'Y' : 'N');
            off += 8;
        }
    } else if (PdataMgr::FUseNewPdata(wMachine)) {
        unsigned int c = phdr->SizeOfRawData / 0xc;
        InfoPrintf(L"\nFunction Table #%d (%u)\n\n           Begin     End       Info\n\n", (int)isec, c);
        unsigned long off = 0;
        for (; c != 0; c--) {
            unsigned long rg[3];
            FileRead(fdIn, rg, 0xc);
            InfoPrintf(L"  %08X %08X  %08X  %08X\n", off, rg[0], rg[1], rg[2]);
            off += 0xc;
        }
    } else {
        unsigned int c = phdr->SizeOfRawData / 0x14;
        InfoPrintf(L"\nFunction Table #%d (%u)\n\n           Begin     End       Excptn    ExcpDat   PrologEnd\n\n", (int)isec, c);
        unsigned long off = 0;
        for (; c != 0; c--) {
            unsigned long rg[5];
            FileRead(fdIn, rg, 0x14);
            InfoPrintf(L"  %08X %08X  %08X  %08X  %08X  %08X\n", off, rg[0], rg[1], rg[2], rg[3], rg[4]);
            off += 0x14;
        }
    }
}

// @ 0x4872a0: sprintf<12> is the CRT's template overload (_CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES), instantiated by
// DumpFunctionTable's sprintf(szType, ...); it shows up as its own function (custom: buffer in edx)

// @ 0x4872c0
bool __stdcall PdataMgr::FUseNewPdata(unsigned short wMachine)
{
    return wMachine == 0x200 || wMachine == 0x8664;
}

// @ 0x4872e0
bool __stdcall PdataMgr::FUseCompressedPdata(unsigned short wMachine)
{
    return wMachine == 0x1c0 || wMachine == 0x1a6 || wMachine == 0x1c2;
}
