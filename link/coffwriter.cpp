// coffwriter.obj (link.exe 0x423940-0x426938): writes an in-memory object (an ICOFFObj view of a module, plus the
// linker's own extra sections) out as a COFF .obj file through an IFileIO: file header (or the /bigobj header),
// section headers and their data, the symbol table with its auxiliary records, and the string table.
// Status: coffwriter.md.
#include "link.h"
#include <time.h>

#pragma warning(disable: 4311 4312 4244 4355 4018 4146)

/* local declarations: to merge into the shared headers */
// ---------------------------------------------------------------------------------------------------------
// LTCG_ROOTS as src/c1/c1.h: lets the generated forwarders call private/protected members
// ---------------------------------------------------------------------------------------------------------
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

// ---- types owned by other modules (class vs struct is part of the mangled names) ------------------------
struct StringTableUnique { unsigned long pv; unsigned long c; unsigned long cMax; unsigned long x; unsigned long y; };  // shared.obj (20 bytes)
unsigned long __stdcall LookupLongName(StringTableUnique* pstu, const char* sz);                                       // 0x492030 shared.obj
extern bool fReproducible;                                                                                              // 0x4a5a52

struct SectionInfo {            // one of the linker's own extra sections (16 bytes)
    const char* szName;         // 0x00 [C 0x423f70]
    unsigned long dwFlags;      // 0x04 [C 0x423f70] section Characteristics
    const void* pbData;         // 0x08 [C 0x423f70]
    unsigned long cbData;       // 0x0c [C 0x423f70]
};

class IFileIO {                 // random-access output file: thiscall virtuals, slots 0 and 1
public:
    virtual long Read(long ib, void* pv, unsigned long cb) = 0;             // slot 0 [C 0x4266e0]
    virtual long Write(long ib, const void* pv, unsigned long cb) = 0;      // slot 1
};

// the COM-style plumbing, as objfile.cpp (slot numbers are vtable indices; each interface lists the slots this
// module calls by name and the others as vfN)
struct IUnk {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
};

template <class T> class COMRefPtr {            // smart pointer; operator& releases what it held and hands out the slot
public:
    T* p;
    COMRefPtr() : p(NULL) { }
    ~COMRefPtr() { if (p) p->Release(); }
    T** operator&();
    T* operator->() const { return p; }
};

struct ILinkDataRO : IUnk {
    virtual long __stdcall GetData(const char** ppb, unsigned long* pcb) = 0;           // 3
};
struct IObjectContrib : IUnk {                  // one section of the object
    virtual long __stdcall GetSizeOfRawData(unsigned long* pdw) = 0;                    // 3  0x0c
    virtual long __stdcall GetCharacteristics(unsigned long* pdw) = 0;                  // 4  0x10
    virtual long __stdcall CLinenumbers(unsigned long* pc) = 0;                         // 5  0x14
    virtual long __stdcall CRelocs(unsigned long* pc) = 0;                              // 6  0x18
    virtual long __stdcall vf7(void) = 0;
    virtual long __stdcall vf8(void) = 0;
    virtual long __stdcall GetRawData(ILinkDataRO** pp) = 0;                            // 9  0x24
    virtual long __stdcall vf10(void) = 0;
    virtual long __stdcall GetLinenumbers(ILinkDataRO** pp) = 0;                        // 11 0x2c
    virtual long __stdcall GetRelocs(ILinkDataRO** pp) = 0;                             // 12 0x30
    virtual long __stdcall vf13(void) = 0;
    virtual long __stdcall GetName(ILinkDataRO** pp) = 0;                               // 14 0x38
    virtual long __stdcall vf15(void) = 0;
    virtual long __stdcall GetVirtualAddress(unsigned long* pdw) = 0;                   // 16 0x40
};
struct ICOFFAuxSym : IUnk {                     // one auxiliary symbol record
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall vf4(void) = 0;
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall vf6(void) = 0;
    virtual long __stdcall vf7(void) = 0;
    virtual long __stdcall GetCheckSum(unsigned long* pdw) = 0;                         // 8  0x20 (section definition)
    virtual long __stdcall GetNumber(unsigned long* pdw) = 0;                           // 9  0x24
    virtual long __stdcall GetSelection(unsigned char* pb) = 0;                         // 10 0x28
    virtual long __stdcall GetTagIndex(unsigned long* pdw) = 0;                         // 11 0x2c
    virtual long __stdcall GetLinenumberOrSize(unsigned long* pdw) = 0;                 // 12 0x30
    virtual long __stdcall vf13(void) = 0;
    virtual long __stdcall GetTotalSizeOrChars(unsigned long* pdw) = 0;                 // 14 0x38
    virtual long __stdcall vf15(void) = 0;
    virtual long __stdcall vf16(void) = 0;
    virtual long __stdcall vf17(void) = 0;
    virtual long __stdcall vf18(void) = 0;
    virtual long __stdcall vf19(void) = 0;
    virtual long __stdcall vf20(void) = 0;
    virtual long __stdcall GetSectionValue(unsigned long* pdw) = 0;                     // 21 0x54 (C_SECTION)
};
struct IEnumAuxSym : IUnk {
    virtual long __stdcall Next(unsigned long c, ICOFFAuxSym** pp, unsigned long* pcFetched) = 0;   // 3
};
struct ICOFFSymRO : IUnk {                      // one symbol
    virtual long __stdcall GetNumAux(unsigned char* pb) = 0;                            // 3  0x0c
    virtual long __stdcall GetIsec(unsigned long* pdw) = 0;                             // 4  0x10
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                      // 6  0x18
    virtual long __stdcall GetFileName(ILinkDataRO** pp) = 0;                           // 7  0x1c (C_FILE)
    virtual long __stdcall GetName(ILinkDataRO** pp) = 0;                               // 8  0x20
    virtual long __stdcall vf9(void) = 0;
    virtual long __stdcall GetType(unsigned short* pw) = 0;                             // 10 0x28
    virtual long __stdcall GetValue(unsigned long* pdw) = 0;                            // 11 0x2c
    virtual long __stdcall GetAuxEnum(IEnumAuxSym** pp) = 0;                            // 12 0x30
};
struct ICOFFSymRW : IUnk { };
struct IEnumCOFFSymRO : IUnk { };
struct ICOFFSymTabRO : IUnk {
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** pp) = 0;          // 4  0x10
    virtual long __stdcall NextSymbol(ICOFFSymRO* psym, unsigned long* pisymNext) = 0;  // 5  0x14
};
struct IObjFile2 : IUnk {                       // the object seen as a whole
    virtual long __stdcall Characteristics(unsigned long* pdw) = 0;                     // 3  0x0c
    virtual long __stdcall vf4(void) = 0;
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall vf6(void) = 0;
    virtual long __stdcall Machine(unsigned short* pw) = 0;                             // 7  0x1c
};
struct ICOFFObj : IUnk {                        // the COFF view (slots 3..17)
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall CContrib(unsigned long* pc) = 0;                             // 4  0x10
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall vf6(void) = 0;
    virtual long __stdcall CSymbols(unsigned long* pc) = 0;                             // 7  0x1c
    virtual long __stdcall vf8(void) = 0;
    virtual long __stdcall vf9(void) = 0;
    virtual long __stdcall GetContribForISec(unsigned long isec, IObjectContrib** pp) = 0;   // 10 0x28
    virtual long __stdcall vf11(void) = 0;
    virtual long __stdcall vf12(void) = 0;
    virtual long __stdcall GetSymbolTableRO(ICOFFSymTabRO** pp) = 0;                    // 13 0x34
};

// the traits the symbol-table writer is instantiated over (names are in the mangled names: `class`)
#pragma pack(push, 2)
struct _IMAGE_SYMBOL_EX {       // 20-byte symbol of a /bigobj object
    union { BYTE ShortName[8]; struct { DWORD Short; DWORD Long; } Name; } N;
    DWORD Value;
    DWORD SectionNumber;
    WORD Type;
    BYTE StorageClass;
    BYTE NumberOfAuxSymbols;
};
#pragma pack(pop)
struct _IMAGE_FILE_HEADER_EX {  // the 56-byte header of a /bigobj object
    WORD Sig1; WORD Sig2; WORD Version; WORD Machine; DWORD TimeDateStamp; BYTE ClassID[16];
    DWORD SizeOfData; DWORD Flags; DWORD MetaDataSize; DWORD MetaDataOffset;
    DWORD NumberOfSections; DWORD PointerToSymbolTable; DWORD NumberOfSymbols;
};
class IMAGE_FILE {
public:
    typedef _IMAGE_SYMBOL SYM;
    enum { cbSym = 18 };
    static const long kSecMax = 0xfeff;
};
class IMAGE_FILE_EX {
public:
    typedef _IMAGE_SYMBOL_EX SYM;
    enum { cbSym = 20 };
    static const long kSecMax = 0x7fffffff;
};

// the auxiliary record of a section definition (C_STAT), common to both symbol sizes
struct AuxSection {
    unsigned long Length;               // 0x00
    unsigned short NumberOfRelocations; // 0x04
    unsigned short NumberOfLinenumbers; // 0x06
    unsigned long CheckSum;             // 0x08
    unsigned short Number;              // 0x0c
    unsigned char Selection;            // 0x0e
    unsigned char bReserved;            // 0x0f
    unsigned short HighNumber;          // 0x10
    unsigned short pad;                 // 0x12
};

// Base64 digits of a "//xxxxxx" section name (shared.obj has ConvertToUint, the reverse)
class __B64 {
public:
    unsigned int status;        // 0x00 0 after ConvertToString
    unsigned int ui;            // 0x04 the value
    char szDigits[8];           // 0x08 six digits and a NUL
private:
    void ConvertToString(unsigned int n);
    static const char m_rgchBase64Digits[64];                                   // 0x402640
    LTCG_ROOTS;
public:
    void Encode(unsigned int n) { ConvertToString(n); }
};

// ---- templates over the symbol-size traits ----------------------------------------------------------------
template <class T> long __stdcall WriteWeakAuxSym(IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms);
template <class T> long __stdcall WriteAuxSym(IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms, unsigned long isec);
template <class T> long __stdcall WriteLineNumberAuxSym(IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms);
template <class T> long __stdcall WriteCoffSymbolTableT(IFileIO* pfile, long ibSyms, ICOFFObj* pcoff, StringTableUnique* pstu,
                                                         unsigned long* pcb, unsigned long* pflags);

long __stdcall WriteCoffSections(IFileIO* pfile, long ibHdr, long ibData, ICOFFObj* pcoff, StringTableUnique* pstu,
                                 unsigned long* pcb, unsigned long* pflags);
long __stdcall WriteExtraSection(IFileIO* pfile, long ibHdr, long ibData, SectionInfo* psi, unsigned long* pcb);
long __cdecl WriteCoffObj(IFileIO* pfile, IObjFile2* pobj, ICOFFObj* pcoff, bool f, unsigned long c, SectionInfo* rgsi);

// the /bigobj ClassID {D1BAA1C7-BAEE-4BA9-AF20-FAF66AA4DCB8}, at 0x402878
static const GUID clsidBigObj = { 0xD1BAA1C7, 0xBAEE, 0x4BA9, { 0xAF, 0x20, 0xFA, 0xF6, 0x6A, 0xA4, 0xDC, 0xB8 } };
/* end of local declarations */

// ---------------------------------------------------------------------------------------------------------
// WriteCoffSections: the section headers (40 bytes each) at ibHdr and, behind them, each section's raw data,
// relocations and line numbers from ibData on. Names over 8 bytes go to the long-name table ("/nnn", or "//bbbbbb"
// in base 64 past 9,999,999). Sets bit 0 of *pflags when a ".cormeta" section is present; *pcb gets the bytes
// from ibHdr to the end of the data.
// ---------------------------------------------------------------------------------------------------------
// @ 0x00423940
// regs: pstu ecx, pflags edx; the rest on the stack
long __stdcall WriteCoffSections(IFileIO* pfile, long ibHdr, long ibData, ICOFFObj* pcoff, StringTableUnique* pstu,
                                 unsigned long* pcb, unsigned long* pflags)
{
    unsigned long cSec;
    long hr = pcoff->CContrib(&cSec);
    if (hr < 0)
        return hr;

    long ibHdrCur = ibHdr;
    for (unsigned long isec = 1; isec <= cSec; isec++) {
        IMAGE_SECTION_HEADER sh;
        COMRefPtr<ILinkDataRO> pld;
        COMRefPtr<IObjectContrib> pcontrib;
        unsigned long cLinenums = 0, cRelocs = 0, ul;
        const char* pb;
        unsigned long cb;

        memset(&sh, 0, sizeof(sh));
        hr = pcoff->GetContribForISec(isec, &pcontrib);
        if (hr < 0) return hr;
        hr = pcontrib->GetCharacteristics(&sh.Characteristics);
        if (hr < 0) return hr;
        hr = pcontrib->GetSizeOfRawData(&sh.SizeOfRawData);
        if (hr < 0) return hr;
        hr = pcontrib->CLinenumbers(&cLinenums);
        if (hr < 0) return hr;
        hr = pcontrib->CRelocs(&cRelocs);
        if (hr < 0) return hr;
        if (cRelocs > 0xffff) return E_FAIL;
        sh.NumberOfRelocations = (WORD)cRelocs;
        if (cLinenums > 0xffff) return E_FAIL;
        sh.NumberOfLinenumbers = (WORD)cLinenums;
        hr = pcontrib->GetVirtualAddress(&sh.VirtualAddress);
        if (hr < 0) return hr;

        // the name
        hr = pcontrib->GetName(&pld);
        if (hr < 0) return hr;
        hr = pld->GetData(&pb, &cb);
        if (hr < 0) return hr;
        const char* psz = pb;
        int cch = (int)strlen(psz);
        if (memcmp(psz, ".cormeta", 9) == 0)
            *pflags |= 1;
        memset(sh.Name, 0, 8);
        if (cch > 8) {
            unsigned long off = LookupLongName(pstu, psz);
            sh.Name[0] = '/';
            if (off < 10000000) {
                char szNum[8];
                _ultoa_s(off, szNum, 8, 10);
                memcpy(&sh.Name[1], szNum, strlen(szNum));
            } else {
                __B64 b64;
                b64.Encode(off);
                sh.Name[1] = '/';
                const char* pszDigits = b64.status == 0 ? b64.szDigits : (const char*)pcb;
                memcpy(&sh.Name[2], pszDigits, strlen(pszDigits));
            }
        } else {
            memcpy(sh.Name, psz, cch);
        }

        if ((sh.Characteristics & IMAGE_SCN_CNT_UNINITIALIZED_DATA) == 0) {
            if (sh.SizeOfRawData != 0) {
                hr = pcontrib->GetRawData(&pld);
                if (hr < 0) return hr;
                hr = pld->GetData(&pb, &cb);
                if (hr < 0) return hr;
                hr = pfile->Write(ibData, pb, cb);
                if (hr < 0) return hr;
                sh.PointerToRawData = ibData;
                ibData += sh.SizeOfRawData;
            }
            if (cRelocs != 0) {
                hr = pcontrib->GetRelocs(&pld);
                if (hr < 0) return hr;
                hr = pld->GetData(&pb, &cb);
                if (hr < 0) return hr;
                hr = pfile->Write(ibData, pb, cb);
                if (hr < 0) return hr;
                sh.PointerToRelocations = ibData;
                ibData += cb;
            }
            if (cLinenums != 0) {
                hr = pcontrib->GetLinenumbers(&pld);
                if (hr < 0) return hr;
                hr = pld->GetData(&pb, &cb);
                if (hr < 0) return hr;
                pfile->Write(ibData, pb, cb);
                sh.PointerToLinenumbers = ibData;
                ibData += cLinenums * 6;
            }
        } else if (cRelocs != 0 || cLinenums != 0) {
            return E_FAIL;      // a /bss section carries neither
        }

        hr = pfile->Write(ibHdrCur, &sh, sizeof(sh));
        if (hr < 0) return hr;
        ibHdrCur += sizeof(sh);
    }
    if (pcb != NULL)
        *pcb = ibData - ibHdr;
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// WriteWeakAuxSym: the aux record of a weak external (tag index, characteristics), written behind symbol isym
// ---------------------------------------------------------------------------------------------------------
template <class T> long __stdcall WriteWeakAuxSym(IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms)
{
    struct { unsigned long TagIndex; unsigned long Characteristics; unsigned char pad[T::cbSym - 8]; } aux;
    memset(&aux, 0, sizeof(aux));
    long hr = paux->GetTagIndex(&aux.TagIndex);
    if (hr >= 0) {
        hr = paux->GetTotalSizeOrChars(&aux.Characteristics);
        if (hr >= 0)
            hr = pfile->Write(ibSyms + (isym + 1) * T::cbSym, &aux, T::cbSym);
    }
    return hr < 0 ? hr : 0;
}

// @ 0x00423ee0
// regs: pfile edi, paux esi, isym ebx; ibSyms on the stack
template long __stdcall WriteWeakAuxSym<IMAGE_FILE_EX>(IFileIO*, ICOFFAuxSym*, long, unsigned long);

// ---------------------------------------------------------------------------------------------------------
// WriteExtraSection: one of the linker's own sections (SectionInfo): its 40-byte header at ibHdr and the data at
// ibData; *pcb gets the data size
// ---------------------------------------------------------------------------------------------------------
// @ 0x00423f70
// regs: pfile edi, ibData ebx, psi esi; ibHdr and pcb on the stack
long __stdcall WriteExtraSection(IFileIO* pfile, long ibHdr, long ibData, SectionInfo* psi, unsigned long* pcb)
{
    IMAGE_SECTION_HEADER sh;
    memset(&sh, 0, sizeof(sh));
    sh.Characteristics = psi->dwFlags;
    size_t cch = strlen(psi->szName);
    memcpy(sh.Name, psi->szName, cch < 9 ? cch : 8);
    sh.SizeOfRawData = psi->cbData;
    sh.PointerToRawData = ibData;
    long hr = pfile->Write(ibHdr, &sh, sizeof(sh));
    if (hr < 0)
        return hr;
    hr = pfile->Write(ibData, psi->pbData, psi->cbData);
    if (hr < 0)
        return hr;
    *pcb = psi->cbData;
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// WriteCoffObj: lays the file out (header, section headers + data, symbols, string table) and writes the
// header last, once every offset is known. A /bigobj header (56 bytes, 20-byte symbols) is used when there are
// 0xfeff or more sections.
// ---------------------------------------------------------------------------------------------------------
// @ 0x00424070
// regs: pfile edx, rgsi ecx; pobj and pcoff on the stack
long __cdecl WriteCoffObj(IFileIO* pfile, IObjFile2* pobj, ICOFFObj* pcoff, bool f, unsigned long c, SectionInfo* rgsi)
{
    unsigned long cSec = 0, cSym = 0;
    bool fBig = false;
    long hr;

    if (pcoff != NULL) {
        hr = pcoff->CContrib(&cSec);
        if (hr < 0) return hr;
        hr = pcoff->CSymbols(&cSym);
        if (hr < 0) return hr;
    }
    if (cSec + 1 == 0 && cSym == 0)
        return E_FAIL;
    if (cSec > 0x7fffffff || 0x7fffffff - cSec < 1)
        return E_FAIL;

    unsigned long cbHdr;
    if (cSec > 0xfeff || 0xfeff - cSec < 1) {
        cbHdr = sizeof(_IMAGE_FILE_HEADER_EX);
        fBig = true;
    } else {
        cbHdr = sizeof(IMAGE_FILE_HEADER);
    }

    unsigned long ib = cbHdr + (cSec + 1) * sizeof(IMAGE_SECTION_HEADER);
    StringTableUnique stu = { 0, 0, 0, 0, 0 };
    unsigned long flags = 0;
    unsigned long cb;

    if (cSec != 0) {
        hr = WriteCoffSections(pfile, cbHdr, ib, pcoff, &stu, &cb, &flags);
        if (hr < 0) return hr;
        ib += cb;
    }
    for (unsigned long i = 0; i < 1; i++) {                 // one extra section (the constant folded into the caller)
        hr = WriteExtraSection(pfile, cbHdr + (cSec + i) * sizeof(IMAGE_SECTION_HEADER), ib, &rgsi[i], &cb);
        if (hr < 0) return hr;
        ib += cb;
    }

    unsigned long ibSyms = 0;
    if (cSym != 0) {
        ibSyms = ib;
        if (fBig)
            hr = WriteCoffSymbolTableT<IMAGE_FILE_EX>(pfile, ib, pcoff, &stu, &cb, &flags);
        else
            hr = WriteCoffSymbolTableT<IMAGE_FILE>(pfile, ib, pcoff, &stu, &cb, &flags);
        if (hr < 0) return hr;
        ib += cb;
        if (stu.c != 0) {
            unsigned long cbStr = stu.c;
            *(unsigned long*)stu.pv = cbStr;                // the table starts with its own size
            hr = pfile->Write(ib, (void*)stu.pv, cbStr);
            if (hr < 0) return hr;
            ib += cbStr;
        } else {
            stu.c = 4;                                      // no strings: just the size field
            hr = pfile->Write(ib, &stu.c, 4);
            if (hr < 0) return hr;
            ib += 4;
        }
    }

    unsigned short wMachine;
    unsigned long dwChars;
    hr = pobj->Machine(&wMachine);
    if (hr < 0) return hr;
    hr = pobj->Characteristics(&dwChars);
    if (hr < 0) return hr;

    if (fBig) {
        _IMAGE_FILE_HEADER_EX hdr;
        hdr.Sig1 = 0;
        hdr.Sig2 = 0xffff;
        hdr.Version = 2;
        hdr.Machine = wMachine;
        hdr.TimeDateStamp = fReproducible ? 0xffffffff : (DWORD)_time64(NULL);
        memcpy(hdr.ClassID, &clsidBigObj, 16);
        hdr.NumberOfSections = cSec + 1;
        hdr.Flags = flags;
        hdr.MetaDataSize = 0;
        hdr.MetaDataOffset = 0;
        hdr.PointerToSymbolTable = ibSyms;
        hdr.NumberOfSymbols = cSym;
        hdr.SizeOfData = ib - 0x20;
        hr = pfile->Write(0, &hdr, sizeof(hdr));
        if (hr < 0) return hr;
    } else {
        IMAGE_FILE_HEADER hdr;
        hdr.Machine = wMachine;
        hdr.TimeDateStamp = fReproducible ? 0xffffffff : (DWORD)_time64(NULL);
        hdr.NumberOfSections = (WORD)(cSec + 1);
        if (dwChars > 0xffff)
            return E_FAIL;
        hdr.Characteristics = (WORD)dwChars;
        hdr.PointerToSymbolTable = ibSyms;
        hdr.NumberOfSymbols = cSym;
        hdr.SizeOfOptionalHeader = 0;
        hr = pfile->Write(0, &hdr, sizeof(hdr));
        if (hr < 0) return hr;
    }
    return 0;
}

// the per-size tail of a symbol: only the small (18-byte) layout has an aux-symbol writer and a line-number one
__forceinline long WriteAuxFor(IMAGE_FILE*, IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms, unsigned long isec)
{
    return WriteAuxSym<IMAGE_FILE>(pfile, paux, isym, ibSyms, isec);
}
__forceinline long WriteAuxFor(IMAGE_FILE_EX*, IFileIO*, ICOFFAuxSym*, long, unsigned long, unsigned long)
{
    return 0x80004001L;                 // E_NOTIMPL
}
__forceinline long WriteLineAuxFor(IMAGE_FILE*, IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms)
{
    return WriteLineNumberAuxSym<IMAGE_FILE>(pfile, paux, isym, ibSyms);
}
__forceinline long WriteLineAuxFor(IMAGE_FILE_EX*, IFileIO*, ICOFFAuxSym*, long, unsigned long)
{
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// COMRefPtr<T>::operator&: release what the pointer holds, return the (now empty) slot for an out parameter.
// The eight instantiations are one code body (ICF).
// ---------------------------------------------------------------------------------------------------------
template <class T> T** COMRefPtr<T>::operator&()
{
    if (p != NULL) {
        p->Release();
        p = NULL;
    }
    return &p;
}
// @ 0x00424400
template ICOFFAuxSym** COMRefPtr<ICOFFAuxSym>::operator&();
// @ 0x00424400
template ICOFFSymRO** COMRefPtr<ICOFFSymRO>::operator&();
// @ 0x00424400
template ICOFFSymRW** COMRefPtr<ICOFFSymRW>::operator&();
// @ 0x00424400
template ICOFFSymTabRO** COMRefPtr<ICOFFSymTabRO>::operator&();
// @ 0x00424400
template IEnumAuxSym** COMRefPtr<IEnumAuxSym>::operator&();
// @ 0x00424400
template IEnumCOFFSymRO** COMRefPtr<IEnumCOFFSymRO>::operator&();
// @ 0x00424400
template ILinkDataRO** COMRefPtr<ILinkDataRO>::operator&();
// @ 0x00424400
template IObjectContrib** COMRefPtr<IObjectContrib>::operator&();

// ---------------------------------------------------------------------------------------------------------
// WriteCoffSymbolTableT<T>: walks the symbol table (ICOFFSymTabRO, following NextSymbol from 0 until it wraps or
// runs off the end), writes each symbol and its auxiliary record(s). Long names go to the string table through
// LookupLongName; "@feat.00" feeds *pflags (bit 1: Value & 2, bit 2: Value & 4). *pcb gets cSym * sizeof(SYM).
// ---------------------------------------------------------------------------------------------------------
template <class T> long __stdcall WriteCoffSymbolTableT(IFileIO* pfile, long ibSyms, ICOFFObj* pcoff, StringTableUnique* pstu,
                                                         unsigned long* pcb, unsigned long* pflags)
{
    typedef typename T::SYM SYM;
    enum { cbSym = T::cbSym };
    COMRefPtr<ICOFFSymTabRO> psymtab;
    unsigned long cSym;
    long hr = pcoff->CSymbols(&cSym);
    if (hr < 0) return hr;
    hr = pcoff->GetSymbolTableRO(&psymtab);
    if (hr < 0) return hr;

    unsigned long isym = 0;
    for (;;) {
        COMRefPtr<ICOFFSymRO> psym;
        COMRefPtr<ILinkDataRO> pname;
        SYM sym;
        unsigned long isec;
        const char* psz;
        unsigned long cb;

        hr = psymtab->GetSymbol(isym, &psym);
        if (hr < 0) return hr;
        memset(&sym, 0, sizeof(sym));
        hr = psym->GetType(&sym.Type);
        if (hr < 0) return hr;
        hr = psym->GetStorageClass(&sym.StorageClass);
        if (hr < 0) return hr;
        hr = psym->GetValue(&sym.Value);
        if (hr < 0) return hr;
        hr = psym->GetIsec(&isec);
        if (hr < 0) return hr;
        sym.SectionNumber = isec;
        hr = psym->GetNumAux(&sym.NumberOfAuxSymbols);
        if (hr < 0) return hr;
        hr = psym->GetName(&pname);
        if (hr < 0) return hr;
        hr = pname->GetData(&psz, &cb);
        if (hr < 0) return hr;

        int cch = (int)strlen(psz);
        if (memcmp(psz, "@feat.00", 9) == 0) {
            if (sym.Value & 2)
                *pflags |= 2;
            else if (sym.Value & 4)
                *pflags |= 4;
        }
        if (cch > 8) {
            sym.N.Name.Short = 0;
            sym.N.Name.Long = LookupLongName(pstu, psz);
        } else {
            memset(sym.N.ShortName, 0, 8);
            memcpy(sym.N.ShortName, psz, cch);
        }

        unsigned char bAux = sym.NumberOfAuxSymbols;
        switch (sym.StorageClass) {
        case IMAGE_SYM_CLASS_FILE: {
            // the file name replaces the symbol's own name and fills the aux slot
            hr = psym->GetFileName(&pname);
            if (hr < 0) return hr;
            hr = pname->GetData(&psz, &cb);
            if (hr < 0) return hr;
            size_t cchFile = strlen(psz);
            memset(sym.N.ShortName, 0, 8);
            memcpy(sym.N.ShortName, ".file", 6);
            pfile->Write(ibSyms + (isym + 1) * cbSym, psz, cchFile);
            break;
        }
        case IMAGE_SYM_CLASS_STATIC:
        case IMAGE_SYM_CLASS_EXTERNAL:
            if (sym.StorageClass == IMAGE_SYM_CLASS_STATIC && bAux == 1 && sym.Type == 0 && (long)isec > 0 && sym.Value == 0) {
                // a section definition: its aux record comes from the section's contribution
                COMRefPtr<IObjectContrib> pcontrib;
                hr = pcoff->GetContribForISec(isec, &pcontrib);
                if (hr < 0) return hr;
                COMRefPtr<IEnumAuxSym> penum;
                COMRefPtr<ICOFFAuxSym> paux;
                hr = psym->GetAuxEnum(&penum);
                if (hr < 0) return hr;
                unsigned long cFetched;
                hr = penum->Next(1, &paux, &cFetched);
                if (hr < 0) return hr;
                if (cFetched != 1) return E_FAIL;
                AuxSection aux;
                memset(&aux, 0, sizeof(aux));
                unsigned long ul;
                hr = pcontrib->GetSizeOfRawData(&aux.Length);
                if (hr < 0) return hr;
                hr = paux->GetNumber(&ul);
                if (hr < 0) return hr;
                if ((long)ul > T::kSecMax) return E_FAIL;
                aux.Number = (unsigned short)ul;
                aux.HighNumber = (unsigned short)(ul >> 16);
                hr = pcontrib->CRelocs(&ul);
                if (hr < 0) return hr;
                if (ul > 0xffff) return E_FAIL;
                aux.NumberOfRelocations = (unsigned short)ul;
                hr = pcontrib->CLinenumbers(&ul);
                if (hr < 0) return hr;
                if (ul > 0xffff) return E_FAIL;
                aux.NumberOfLinenumbers = (unsigned short)ul;
                hr = paux->GetCheckSum(&aux.CheckSum);
                if (hr < 0) return hr;
                hr = paux->GetSelection(&aux.Selection);
                if (hr < 0) return hr;
                hr = pfile->Write(ibSyms + (isym + 1) * cbSym, &aux, cbSym);
                if (hr < 0) return hr;
                break;
            }
            if (bAux >= 1) {
                // any other aux record: a function's, or (isec == -1) a section-style one built here
                COMRefPtr<IEnumAuxSym> penum;
                COMRefPtr<ICOFFAuxSym> paux;
                hr = psym->GetAuxEnum(&penum);
                if (hr < 0) return hr;
                unsigned long cFetched;
                hr = penum->Next(1, &paux, &cFetched);
                if (hr < 0) return hr;
                if (cFetched != 1) return E_FAIL;
                if (isec == (unsigned long)-1) {
                    AuxSection aux;
                    memset(&aux, 0, sizeof(aux));
                    unsigned long ul;
                    hr = paux->GetSelection(&aux.Selection);
                    if (hr < 0) return hr;
                    hr = paux->GetNumber(&ul);
                    if (hr < 0) return hr;
                    if ((long)ul > T::kSecMax) return E_FAIL;
                    aux.Number = (unsigned short)ul;
                    aux.HighNumber = (unsigned short)(ul >> 16);
                    hr = pfile->Write(ibSyms + (isym + 1) * cbSym, &aux, cbSym);
                    if (hr < 0) return hr;
                } else {
                    hr = WriteAuxFor((T*)0, pfile, paux.p, isym, ibSyms, isec);
                    if (hr < 0) return hr;
                }
            }
            break;
        case IMAGE_SYM_CLASS_FUNCTION:
        case IMAGE_SYM_CLASS_END_OF_FUNCTION:
            if (bAux >= 1) {
                COMRefPtr<IEnumAuxSym> penum;
                COMRefPtr<ICOFFAuxSym> paux;
                hr = psym->GetAuxEnum(&penum);
                if (hr < 0) return hr;
                unsigned long cFetched;
                hr = penum->Next(1, &paux, &cFetched);
                if (hr < 0) return hr;
                if (cFetched != 1) return E_FAIL;
                hr = WriteLineAuxFor((T*)0, pfile, paux.p, isym, ibSyms);
                if (hr < 0) return hr;
            }
            break;
        case IMAGE_SYM_CLASS_WEAK_EXTERNAL:
            if (bAux >= 1) {
                COMRefPtr<IEnumAuxSym> penum;
                COMRefPtr<ICOFFAuxSym> paux;
                hr = psym->GetAuxEnum(&penum);
                if (hr < 0) return hr;
                unsigned long cFetched;
                hr = penum->Next(1, &paux, &cFetched);
                if (hr < 0) return hr;
                if (cFetched != 1) return E_FAIL;
                hr = WriteWeakAuxSym<T>(pfile, paux.p, isym, ibSyms);
                if (hr < 0) return hr;
            }
            break;
        case 0x6b:                  // C_SECTION: one byte 1 and a 32-bit value inside the aux record
            if (bAux >= 1) {
                COMRefPtr<IEnumAuxSym> penum;
                COMRefPtr<ICOFFAuxSym> paux;
                hr = psym->GetAuxEnum(&penum);
                if (hr < 0) return hr;
                unsigned long cFetched;
                hr = penum->Next(1, &paux, &cFetched);
                if (hr < 0) return hr;
                if (cFetched != 1) return E_FAIL;
                unsigned char aux[cbSym];
                memset(aux, 0, cbSym);
                aux[0] = 1;
                unsigned long ulSect;
                hr = paux->GetSectionValue(&ulSect);
                if (hr < 0) return hr;
                memcpy(aux + 10, &ulSect, 4);
                hr = pfile->Write(ibSyms + (isym + 1) * cbSym, aux, cbSym);
                if (hr < 0) return hr;
            }
            break;
        }

        hr = pfile->Write(ibSyms + isym * cbSym, &sym, cbSym);
        if (hr < 0) return hr;
        unsigned long isymNext = (unsigned long)-1;
        hr = psymtab->NextSymbol(psym.p, &isymNext);
        if (hr < 0) return hr;
        if (isymNext == isym || isymNext >= cSym) {
            if (pcb != NULL)
                *pcb = cSym * cbSym;
            return 0;
        }
        isym = isymNext;
    }
}

// @ 0x00424420
// regs: pstu ecx, pcb edx; pfile, ibSyms, pcoff, pflags on the stack
template long __stdcall WriteCoffSymbolTableT<IMAGE_FILE_EX>(IFileIO*, long, ICOFFObj*, StringTableUnique*, unsigned long*, unsigned long*);

// @ 0x00425650
// regs: pstu ecx, pcb edx; pfile, ibSyms, pcoff, pflags on the stack
template long __stdcall WriteCoffSymbolTableT<IMAGE_FILE>(IFileIO*, long, ICOFFObj*, StringTableUnique*, unsigned long*, unsigned long*);

// ---------------------------------------------------------------------------------------------------------
// WriteAuxSym<IMAGE_FILE>: the aux record of a function symbol (tag index, total size), with the line-number
// pointer taken from the section header already written for section isec
// ---------------------------------------------------------------------------------------------------------
template <class T> long __stdcall WriteAuxSym(IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms, unsigned long isec)
{
    struct { unsigned long TagIndex; unsigned long TotalSize; unsigned long PointerToLinenumber;
             unsigned long PointerToNextFunction; unsigned short pad; } aux;
    memset(&aux, 0, sizeof(aux));
    long hr = paux->GetTagIndex(&aux.TagIndex);
    if (hr >= 0) {
        hr = paux->GetTotalSizeOrChars(&aux.TotalSize);
        if (hr >= 0) {
            hr = pfile->Read(isec * sizeof(IMAGE_SECTION_HEADER) + 8, &aux.PointerToLinenumber, 4);     // the section header's PointerToLinenumbers
            if (hr >= 0)
                hr = pfile->Write(ibSyms + (isym + 1) * T::cbSym, &aux, T::cbSym);
        }
    }
    return hr < 0 ? hr : 0;
}

// @ 0x004266e0
// regs: pfile edi, paux esi, isym ebx; ibSyms and isec on the stack
template long __stdcall WriteAuxSym<IMAGE_FILE>(IFileIO*, ICOFFAuxSym*, long, unsigned long, unsigned long);

// @ 0x00426790
// regs: pfile edi, paux esi, isym ebx; ibSyms on the stack
template long __stdcall WriteWeakAuxSym<IMAGE_FILE>(IFileIO*, ICOFFAuxSym*, long, unsigned long);

// ---------------------------------------------------------------------------------------------------------
// WriteLineNumberAuxSym<IMAGE_FILE>: the aux record of .bf/.ef/function symbols: the line number (16 bits)
// ---------------------------------------------------------------------------------------------------------
template <class T> long __stdcall WriteLineNumberAuxSym(IFileIO* pfile, ICOFFAuxSym* paux, long isym, unsigned long ibSyms)
{
    struct { unsigned long Unused; unsigned short Linenumber; unsigned char pad[T::cbSym - 6]; } aux;
    memset(&aux, 0, sizeof(aux));
    unsigned long ul = 0;
    long hr = paux->GetLinenumberOrSize(&ul);
    if (hr < 0)
        return hr;
    if (ul > 0xffff)
        return E_FAIL;
    aux.Linenumber = (unsigned short)ul;
    hr = pfile->Write(ibSyms + (isym + 1) * T::cbSym, &aux, T::cbSym);
    return hr < 0 ? hr : 0;
}

// @ 0x00426820
// regs: paux ecx, pfile esi, isym edi; ibSyms on the stack
template long __stdcall WriteLineNumberAuxSym<IMAGE_FILE>(IFileIO*, ICOFFAuxSym*, long, unsigned long);

// ---------------------------------------------------------------------------------------------------------
// __B64::ConvertToString: the value as six base-64 digits, most significant first (for "//xxxxxx" names)
// ---------------------------------------------------------------------------------------------------------
// @ 0x004268c0
// regs: this ecx, n eax
void __B64::ConvertToString(unsigned int n)
{
    status = 0;
    ((unsigned long*)szDigits)[0] = 0;
    ((unsigned long*)szDigits)[1] = 0;
    ui = n;
    for (int i = 5; i >= 0; i--) {
        szDigits[i] = m_rgchBase64Digits[n & 0x3f];
        n >>= 6;
    }
}

// The three file-local statics at 0x49e5e0, 0x49e6b0 and 0x49e780 are the compiler's C++ EH unwind funclets/handlers
// for WriteCoffSections and the two symbol-table writers (COMRefPtr destructors); /EHsc generates them.
