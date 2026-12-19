// dmpdis.obj (link.exe 0x43ad10-0x43c1b7): the disassembler glue of the dumper (link /dump /disasm): the DIS (mspdis80.dll,
// delay-loaded) callbacks that turn an address or a fixup into a symbol name, the per-line instruction printer, the
// CodeView CPU lookup used to pick the instruction set of a section, and FDisasmBuffer, which disassembles or hex-dumps
// one section's bytes. 18 functions. First draft; status in dmpdis.md.
// Build: python3 tools/ltcg.py link.exe src/link/dmpdis.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal
#include "link.h"
#include <wchar.h>

/* local declarations: to merge into the shared headers */

#define AT0(T, n) T n;
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#pragma warning(disable: 4201 4200 4244 4018 4267 4996)

enum DFT { DFT_UNKNOWN = 0, DFT_COFF_OBJECT = 1, DFT_EXT_COFF_OBJECT = 2, DFT_ANON_OBJECT = 3, DFT_PE32 = 4, DFT_PE32PLUS = 5 };
enum CV_CPU_TYPE_e { CV_CPU_0 };                  // CodeView CPU codes (0x66 and 0x67 are the ones IdisLookup knows)
enum DUMP_DISASM_BYTES_TYPE { DISASM_BYTES_0 = 0, DISASM_BYTES_NONE = 1, DISASM_BYTES_2 = 2 };   // 1: no raw bytes next to the instruction

struct _IMAGE_SYMBOL_EX {               // 0x14 bytes
    union {
        unsigned char ShortName[8];
        struct { unsigned long Short; unsigned long Long; } Name;
        unsigned long LongName[2];
    } N;
    unsigned long Value;
    long SectionNumber;
    unsigned short Type;
    unsigned char StorageClass;
    unsigned char NumberOfAuxSymbols;
};
struct FIXUP {                          // 0x18 bytes, sorted by rva (dump.obj cmpPfixupPfixupRva)
    unsigned long dwType;               // 0x00
    unsigned long rva;                  // 0x04 the key CchFixup searches
    unsigned long rvaTarget;            // 0x08 (in an object: the symbol index)
    unsigned long dwExtra;              // 0x0c
    unsigned __int64 ullValue;          // 0x10 the value the patched field held
};

// --- mspdb80 interfaces: only the vtable slots the dumper calls are named (slot = offset / 4) ---
struct PUBSYM { unsigned short cb; unsigned short rectyp; char _p[8]; unsigned short seg; char name[1]; };    // rectyp 0x110e: S_PUB32
struct GSI {
    virtual void _v0() = 0; virtual void _v1() = 0; virtual void _v2() = 0; virtual void _v3() = 0;
    virtual PUBSYM* PsymByAddr(unsigned short isect, long off, long* pdisp) = 0;                // slot 4 (+0x10)
};
struct Mod {
    virtual void _v0() = 0; virtual void _v1() = 0; virtual void _v2() = 0; virtual void _v3() = 0; virtual void _v4() = 0;
    virtual void _v5() = 0; virtual void _v6() = 0; virtual void _v7() = 0; virtual void _v8() = 0;
    virtual int QuerySymbols(unsigned char* pbSym, long* pcb) = 0;                              // slot 9 (+0x24)
    virtual void _v10() = 0; virtual void _v11() = 0; virtual void _v12() = 0; virtual void _v13() = 0; virtual void _v14() = 0;
    virtual void _v15() = 0;
    virtual int Close() = 0;                                                                    // slot 16 (+0x40)
};
struct EnumContrib {
    virtual void release() = 0;                                                                 // slot 0
    virtual int reset() = 0;                                                                    // slot 1 (+4)
    virtual int next() = 0;                                                                     // slot 2 (+8)
    virtual int get(unsigned short* pimod, unsigned short* pisect, long* poff, long* pcb, unsigned long* pdwCharacteristics) = 0;   // slot 3 (+0xc)
};
struct DBI {
    virtual void _v0() = 0; virtual void _v1() = 0; virtual void _v2() = 0; virtual void _v3() = 0; virtual void _v4() = 0;
    virtual void _v5() = 0; virtual void _v6() = 0; virtual void _v7() = 0; virtual void _v8() = 0; virtual void _v9() = 0;
    virtual void _v10() = 0; virtual void _v11() = 0; virtual void _v12() = 0; virtual void _v13() = 0; virtual void _v14() = 0;
    virtual void _v15() = 0; virtual void _v16() = 0;
    virtual int QuerySecContribEnum(EnumContrib** ppenum) = 0;                                  // slot 17 (+0x44)
    virtual void _v18() = 0; virtual void _v19() = 0; virtual void _v20() = 0; virtual void _v21() = 0; virtual void _v22() = 0;
    virtual void _v23() = 0; virtual void _v24() = 0; virtual void _v25() = 0; virtual void _v26() = 0; virtual void _v27() = 0;
    virtual void _v28() = 0; virtual void _v29() = 0; virtual void _v30() = 0; virtual void _v31() = 0; virtual void _v32() = 0;
    virtual void _v33() = 0; virtual void _v34() = 0; virtual void _v35() = 0; virtual void _v36() = 0; virtual void _v37() = 0;
    virtual void _v38() = 0; virtual void _v39() = 0; virtual void _v40() = 0; virtual void _v41() = 0; virtual void _v42() = 0;
    virtual void _v43() = 0; virtual void _v44() = 0; virtual void _v45() = 0;
    virtual int QueryModFromAddr(unsigned short isect, long off, Mod** ppmod, unsigned short* pisectOut, long* poffOut,
                                 long* pcb, unsigned long* pdwCharacteristics) = 0;             // slot 46 (+0xb8)
};

// --- the disassembler (mspdis80.dll, delay-loaded: the non-virtual members are imports) ---
class DIS {
public:
    enum DIST {         // instruction set; the names are from how this module uses them
        distNil = 0, distArm = 1, distArm2 = 2, distArm3 = 3, distIa64 = 5, distMips = 7, distMips16 = 8, distSh4 = 0xb,
        distThumb = 0xd, distX86 = 0xe, distX8616 = 0xf, distX64 = 0x10
    };
    typedef unsigned int (__stdcall* PFNCCHADDR)(const DIS*, unsigned __int64, wchar_t*, unsigned int, unsigned __int64*);
    typedef unsigned int (__stdcall* PFNCCHFIXUP)(const DIS*, unsigned __int64, unsigned int, wchar_t*, unsigned int, unsigned __int64*);

    __declspec(dllimport) static DIS* __stdcall PdisNew(DIST);
    __declspec(dllimport) void SetAddr64(bool);
    __declspec(dllimport) void* PvClientSet(void*);
    __declspec(dllimport) void* PvClient() const;
    __declspec(dllimport) DIST Dist() const;
    __declspec(dllimport) PFNCCHADDR PfncchaddrSet(PFNCCHADDR);
    __declspec(dllimport) PFNCCHFIXUP PfncchfixupSet(PFNCCHFIXUP);
    __declspec(dllimport) unsigned int CchFormatAddr(unsigned __int64, wchar_t*, unsigned int) const;
    __declspec(dllimport) unsigned int CchFormatInstr(wchar_t*, unsigned int) const;

    virtual ~DIS();                                                                             // slot 0 (the call passes the delete flag)
    virtual void _v1(); virtual void _v2(); virtual void _v3(); virtual void _v4();
    virtual unsigned __int64 AddrTarget(unsigned int ioperand) const = 0;                       // slot 5 (+0x14): 0 if the operand has no target
    virtual void _v6(); virtual void _v7();
    virtual unsigned int CbDisassemble(unsigned __int64 addr, const unsigned char* pb, unsigned int cb) = 0;   // slot 8 (+0x20)
    virtual void _v9(); virtual void _v10(); virtual void _v11();
    virtual unsigned int CchFormatBytes(wchar_t* sz, unsigned int cch) const = 0;               // slot 12 (+0x30)
    virtual unsigned int CchBytesWidth() const = 0;                                             // slot 13 (+0x34): columns of the first line of bytes
    virtual unsigned int Cline() const = 0;                                                     // slot 14 (+0x38): number of output lines of the instruction
    virtual void _v15(); virtual void _v16(); virtual void _v17(); virtual void _v18(); virtual void _v19(); virtual void _v20();
    virtual void _v21();
    virtual void SetLine(unsigned int iline) = 0;                                               // slot 22 (+0x58)
};

struct DUMPSTATE;
typedef unsigned int (__stdcall* PFNCCHADDRDS)(const DUMPSTATE*, unsigned __int64, wchar_t*, unsigned int, unsigned __int64*);   // DUMPSTATE::pfnCchAddr

// --- the dumper's state, fields this module reads (dump.obj's DUMPSTATE, 0xe8 bytes) ---
struct DUMPSTATE {
    union { char _size[0xe8];
        AT0(unsigned __int64, vaBase)
        AT(0x68, _IMAGE_SYMBOL_EX*, rgsym)
        AT(0x70, DBI*, pdbi)
        AT(0x74, GSI*, psymsrc)
        AT(0x80, unsigned long, cOmap)
        AT(0x98, unsigned long, cfixup)
        AT(0x9c, FIXUP*, rgfixup)
        AT(0xa0, PFNCCHADDRDS, pfnCchAddr)           // CchAddrGsi / CchAddrGsi16 / CchAddrCoff, set by FDisasmBuffer
        AT(0xb0, unsigned long, cpsym)
        AT(0xb8, unsigned __int64, vaWindow)            // the buffer being disassembled
        AT(0xc0, const unsigned char*, pbWindow)
        AT(0xc4, unsigned long, cbWindow)
        AT(0xc8, IMAGE_SECTION_HEADER*, rgsh)
        AT(0xcc, unsigned long, cSections)
    };
};
class IMAGE { public: static unsigned long __stdcall ProcessSectionFlags(const char* szName, unsigned long flags, unsigned long); };

// globals owned by other modules
extern enum DFT dft;                                    // 0x4a833c
extern int FileReadHandle;                              // 0x4a8334
extern unsigned long MemberSeekBase;                    // 0x4a6234
extern char ShortName[12];                              // 0x4a5f08 a 8-byte name copied here to be zero terminated
extern char* szStringTable;                             // 0x4a832c (unnamed in dump.obj)

// other modules' functions
bool __stdcall FLsnIbFromRva(const DUMPSTATE* pds, unsigned long rva, unsigned short* plsn, unsigned long* pib);      // 0x43e7f0
_IMAGE_SYMBOL_EX* __stdcall PsymDisasmLookup(const DUMPSTATE* pds, unsigned __int64 va, bool f, unsigned __int64* pdisp);   // 0x43e500
void __stdcall DumpNamePsym(const wchar_t* szFmt, _IMAGE_SYMBOL_EX* psym);                                            // 0x43e770
unsigned char* __stdcall PbMappedRegion(int fd, unsigned long ib, unsigned long cb);                                   // 0x415c20
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                                                           // 0x4214b0
int __stdcall DelayLoadExceptionFilter(unsigned long dwCode, struct _EXCEPTION_POINTERS* pep, bool f);                // 0x47b250

static bool fDisasmUnavailable;                         // 0x4b3f38: mspdis80.dll could not be loaded

// The address callback for a PDB with public symbols: the public symbol at exactly this address, as wide text.
// @ 0x0043ad10
unsigned int __stdcall CchAddrGsi(const DUMPSTATE* pds, unsigned __int64 addr, unsigned short* sz, unsigned int cch,
                                  unsigned __int64* pdisp)
{
    if (addr >= pds->vaBase && addr <= pds->vaBase + 0x7fffffff) {
        unsigned short lsn;
        unsigned long ib;
        if (FLsnIbFromRva(pds, (unsigned long)addr - (unsigned long)pds->vaBase, &lsn, &ib)) {
            long disp;
            PUBSYM* psym = pds->psymsrc->PsymByAddr(lsn, ib, &disp);
            if (psym != NULL && psym->rectyp == 0x110e && psym->seg == lsn && disp == 0) {
                wchar_t* wsz = WszDupUtf8(psym->name);
                unsigned int cchName = (unsigned int)wcslen(wsz);
                if (cchName >= cch) {
                    delete[] wsz;
                    return 0;
                }
                wcscpy_s(sz, cch, wsz);
                delete[] wsz;
                if (pdisp != NULL)
                    *pdisp = 0;
                return cchName;
            }
        }
    }
    return 0;
}

// Same, for a 16-bit-code (Thumb/MIPS16) PDB: if there is no symbol at the address, try the odd address (low bit = Thumb).
// @ 0x0043ae10
unsigned int __stdcall CchAddrGsi16(const DUMPSTATE* pds, unsigned __int64 addr, unsigned short* sz, unsigned int cch,
                                    unsigned __int64* pdisp)
{
    unsigned int c = CchAddrGsi(pds, addr, sz, cch, pdisp);
    if (c == 0 && (addr & 1) == 0)
        c = CchAddrGsi(pds, addr | 1, sz, cch, pdisp);
    return c;
}

// The address callback for an object/image with a COFF symbol table.
// @ 0x0043ae70
unsigned int __stdcall CchAddrCoff(const DUMPSTATE* pds, unsigned __int64 addr, unsigned short* sz, unsigned int cch,
                                   unsigned __int64* pdisp)
{
    _IMAGE_SYMBOL_EX* psym = PsymDisasmLookup(pds, addr, false, pdisp);
    if (psym != NULL) {
        const char* szName;
        if (psym->N.Name.Short == 0) {
            szName = szStringTable + psym->N.Name.Long;
        } else {
            *(unsigned long*)ShortName = psym->N.LongName[0];
            *(unsigned long*)(ShortName + 4) = psym->N.LongName[1];
            ShortName[8] = 0;
            szName = ShortName;
        }
        wchar_t* wsz = WszDupUtf8(szName);
        unsigned int cchName = (unsigned int)wcslen(wsz);
        if (cchName < cch) {
            wcscpy_s(sz, cch, wsz);
            return cchName;
        }
    }
    return 0;
}

// DIS address callback: forwards to the dumper's current callback.
// @ 0x0043af10
unsigned int __stdcall CchAddr(const DIS* pdis, unsigned __int64 addr, unsigned short* sz, unsigned int cch,
                               unsigned __int64* pdisp)
{
    DUMPSTATE* pds = (DUMPSTATE*)pdis->PvClient();
    return pds->pfnCchAddr(pds, addr, sz, cch, pdisp);
}

// bsearch comparator: the key is an rva, the elements FIXUPs.
// @ 0x0043af40
int __cdecl cmpPrvaPfixup(const void* pvKey, const void* pvFixup)
{
    unsigned long rvaKey = *(const unsigned long*)pvKey;
    unsigned long rva = ((const FIXUP*)pvFixup)->rva;
    if (rva > rvaKey)
        return -1;
    return rva < rvaKey;
}

// The fixup callback for an object file: the symbol the fixup at this address refers to (rvaTarget is its index).
// @ 0x0043af60
unsigned int __stdcall CchFixupObject(const DIS* pdis, unsigned __int64 addr, unsigned int size, unsigned short* sz,
                                      unsigned int cch, unsigned __int64* pdisp)
{
    DUMPSTATE* pds = (DUMPSTATE*)pdis->PvClient();
    unsigned long rvaKey = (unsigned long)addr - (unsigned long)pds->vaBase;
    FIXUP* pfixup = (FIXUP*)bsearch(&rvaKey, pds->rgfixup, pds->cfixup, sizeof(FIXUP), cmpPrvaPfixup);
    if (pfixup != NULL) {
        *pdisp = pfixup->ullValue;
        _IMAGE_SYMBOL_EX* psym = &pds->rgsym[pfixup->rvaTarget];
        const char* szName;
        if (psym->N.Name.Short == 0) {
            szName = szStringTable + psym->N.Name.Long;
        } else {
            *(unsigned long*)ShortName = psym->N.LongName[0];
            *(unsigned long*)(ShortName + 4) = psym->N.LongName[1];
            ShortName[8] = 0;
            szName = ShortName;
        }
        wchar_t* wsz = WszDupUtf8(szName);
        unsigned int cchName = (unsigned int)wcslen(wsz);
        if (cchName < cch) {
            wcscpy_s(sz, cch, wsz);
            return cchName;
        }
    }
    return 0;
}

// The fixup callback for an image: the name of the fixup's target address.
// @ 0x0043b030
unsigned int __stdcall CchFixup(const DIS* pdis, unsigned __int64 addr, unsigned int size, unsigned short* sz,
                                unsigned int cch, unsigned __int64* pdisp)
{
    DUMPSTATE* pds = (DUMPSTATE*)pdis->PvClient();
    unsigned long rvaKey = (unsigned long)addr - (unsigned long)pds->vaBase;
    FIXUP* pfixup = (FIXUP*)bsearch(&rvaKey, pds->rgfixup, pds->cfixup, sizeof(FIXUP), cmpPrvaPfixup);
    if (pfixup == NULL)
        return 0;
    *pdisp = pfixup->ullValue;
    return pds->pfnCchAddr(pds, (unsigned __int64)pfixup->rvaTarget + pds->vaBase, sz, cch, 0);
}

// The fixup callback for an image without a fixup table: a 4-byte operand's value as an address.
// @ 0x0043b0b0
unsigned int __stdcall CchNoFixup32(const DIS* pdis, unsigned __int64 addr, unsigned int size, unsigned short* sz,
                                    unsigned int cch, unsigned __int64* pdisp)
{
    if (size != 4)
        return 0;
    DUMPSTATE* pds = (DUMPSTATE*)pdis->PvClient();
    if (addr < pds->vaWindow)
        return 0;
    unsigned long off = (unsigned long)addr - (unsigned long)pds->vaWindow;
    if (off + 4 <= pds->cbWindow && pdis->AddrTarget(1) == 0)
        return pds->pfnCchAddr(pds, *(const unsigned long*)(pds->pbWindow + off), sz, cch, pdisp);
    return 0;
}

// Same for an 8-byte operand.
// @ 0x0043b150
unsigned int __stdcall CchNoFixup64(const DIS* pdis, unsigned __int64 addr, unsigned int size, unsigned short* sz,
                                    unsigned int cch, unsigned __int64* pdisp)
{
    if (size != 8)
        return 0;
    DUMPSTATE* pds = (DUMPSTATE*)pdis->PvClient();
    if (addr >= pds->vaWindow) {
        unsigned long off = (unsigned long)addr - (unsigned long)pds->vaWindow;
        if (off + 8 <= pds->cbWindow && pdis->AddrTarget(1) == 0)
            return pds->pfnCchAddr(pds, *(const unsigned __int64*)(pds->pbWindow + off), sz, cch, pdisp);
    }
    return 0;
}

// qsort comparator on the first dword of each element (the two entry points are one ICF-folded body).
// @ 0x0043b1e0
int __cdecl ComparePtrValues(const void* pv1, const void* pv2)
{
    unsigned long ul1 = *(const unsigned long*)pv1;
    unsigned long ul2 = *(const unsigned long*)pv2;
    if (ul2 > ul1)
        return -1;
    return ul2 < ul1;
}

// qsort comparator on the section contributions (sorted by start offset).
// @ 0x0043b1e0
int __cdecl cmpPcontribPcontrib(const void* pv1, const void* pv2)
{
    unsigned long ul1 = *(const unsigned long*)pv1;
    unsigned long ul2 = *(const unsigned long*)pv2;
    if (ul2 > ul1)
        return -1;
    return ul2 < ul1;
}

// Disassemble one instruction at addr and print it (with its raw bytes when fBytes, wrapping long byte lists and printing
// the extra operand lines of a multi-line instruction).  Falls back to the second disassembler pdis2 and then to a hex word
// of the instruction set's natural width.  Returns the instruction's size.
// @ 0x0043b200
unsigned int __stdcall CbDisassemble(DIS* pdis, DIS* pdis2, unsigned int cchIndent, unsigned __int64 addr,
                                     const unsigned char* pb, unsigned int cb, bool fBytes)
{
    wchar_t szBytes[0x40];
    wchar_t szInstr[0x400];

    unsigned int cbInstr = pdis->CbDisassemble(addr, pb, cb);
    if (cbInstr == 0 && (pdis2 == NULL || (pdis = pdis2, (cbInstr = pdis2->CbDisassemble(addr, pb, cb)) == 0))) {
        switch (pdis->Dist()) {
        case DIS::distArm: case DIS::distArm2: case DIS::distArm3: case DIS::distMips:
            InfoPrintf(L"%08X\n", *(const unsigned long*)pb);
            return 4;
        default:
            InfoPrintf(L"%02X\n", (unsigned int)*pb);
            return 1;
        case DIS::distIa64:
            InfoPrintf(L"%016I64X%016I64X\n", ((const unsigned __int64*)pb)[1], ((const unsigned __int64*)pb)[0]);
            return 16;
        case DIS::distMips16: case DIS::distSh4: case DIS::distThumb:
            InfoPrintf(L"%04X\n", (unsigned int)*(const unsigned short*)pb);
            return 2;
        }
    }

    unsigned int cchLead;
    if (!fBytes) {
        pdis->CchFormatInstr(szInstr, 0x400);
        InfoPrintf(L"%s\n", szInstr);
        cchLead = cchIndent;
    } else {
        unsigned int cchBytes = pdis->CchBytesWidth();
        DIS::DIST dist = pdis->Dist();
        if (dist - 0xe < 3 && cchBytes > 0x12)
            cchBytes = 0x12;
        pdis->CchFormatBytes(szBytes, 0x40);
        wchar_t* szLine = szBytes;
        do {
            wchar_t* szNext;
            if (wcslen(szLine) > cchBytes) {
                wchar_t wchSave = szLine[cchBytes];
                szLine[cchBytes] = 0;
                if (wchSave == L' ') {
                    szNext = szLine + cchBytes + 1;
                } else {
                    szNext = wcsrchr(szLine, L' ');
                    szLine[cchBytes] = wchSave;
                    *szNext = 0;
                    szNext++;
                }
            } else {
                szNext = NULL;
            }
            if (szLine == szBytes) {
                pdis->CchFormatInstr(szInstr, 0x400);
                InfoPrintf(L"%-*s %s\n", cchBytes, szLine, szInstr);
            } else {
                InfoPrintf(L"%*c%s\n", cchIndent, 0x20, szLine);
            }
            szLine = szNext;
        } while (szLine != NULL);
        cchLead = cchIndent + cchBytes + 1;
    }
    unsigned int cline = pdis->Cline();
    for (unsigned int iline = 1; iline < cline; iline++) {
        pdis->SetLine(iline);
        pdis->CchFormatInstr(szInstr, 0x400);
        InfoPrintf(L"%*c%s\n", cchLead, 0x20, szInstr);
    }
    return cbInstr;
}

// Find the CodeView compile record (S_COMPILE2) in a symbols buffer (for an object file: inside its first symbols
// subsection) and return the CPU it names.
// @ 0x0043b4e0
bool __stdcall FFindCvCpuInBuffer(unsigned char* pb, unsigned int cb, CV_CPU_TYPE_e* pcpu)
{
    if (cb < 4 || *(unsigned long*)pb != 4)            // CV_SIGNATURE_C13
        return false;
    unsigned int ib = 4;
    if ((dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT) && cb >= 0xc) {
        for (;;) {
            unsigned long dwType = *(unsigned long*)(pb + ib);
            unsigned long cbSub = *(unsigned long*)(pb + ib + 4);
            ib += 8;
            if (dwType == 0xf1) {                      // DEBUG_S_SYMBOLS
                if (cbSub != 0)
                    cb = ib + cbSub;
                break;
            }
            if (cbSub == 0)
                return false;
            if ((cbSub & 3) != 0)
                cbSub = (cbSub & ~3UL) + 4;
            ib += cbSub;
            if (ib + 8 > cb)
                break;
        }
    }
    for (; ib + 10 <= cb; ib += *(unsigned short*)(pb + ib) + 2) {
        if (*(unsigned short*)(pb + ib + 2) == 0x1116) {   // S_COMPILE2
            *pcpu = (CV_CPU_TYPE_e)*(unsigned short*)(pb + ib + 8);
            return true;
        }
    }
    return false;
}

// The CPU of an object file: read its first code-view debug$S section and look for the compile record.
// @ 0x0043b580
bool __stdcall FFindCvCpuInObj(DUMPSTATE* pds, CV_CPU_TYPE_e* pcpu)
{
    unsigned long csec = pds->cSections;
    IMAGE_SECTION_HEADER* rgsh = pds->rgsh;
    unsigned long isec = 0;
    for (; isec < csec; isec++) {
        IMAGE_SECTION_HEADER* psh = &rgsh[isec];
        if ((psh->Characteristics & 0x1000) == 0 && psh->PointerToRawData != 0 && psh->SizeOfRawData != 0 &&
            strncmp((const char*)psh->Name, ".debug$S", 8) == 0 &&
            IMAGE::ProcessSectionFlags(".debug", psh->Characteristics, 0) == 0x42000040)
            break;
    }
    if (isec == csec)
        return false;
    unsigned long cb = rgsh[isec].SizeOfRawData;
    unsigned long ib = rgsh[isec].PointerToRawData + MemberSeekBase;
    unsigned char* pbMapped = PbMappedRegion(FileReadHandle, ib, cb);
    bool fMapped = pbMapped != NULL;
    unsigned char* pbBuf = pbMapped;
    if (!fMapped) {
        pbBuf = (unsigned char*)PvAllocInl(cb);
        if (FileSeek(FileReadHandle, ib, SEEK_SET) == -1)
            Error(NULL, 0x452, ib);
        FileRead(FileReadHandle, pbBuf, cb);
    }
    bool f = FFindCvCpuInBuffer(pbBuf, cb, pcpu);
    if (!fMapped)
        HeapFree(Heap::hheap, 0, pbBuf);
    return f;
}

// The CPU of an image with a PDB: the compile record in the symbols of the module that contains rva.
// @ 0x0043b770
bool __stdcall FFindCvCpuInPdb(DUMPSTATE* pds, unsigned long rva, CV_CPU_TYPE_e* pcpu)
{
    if (pds->pdbi == NULL || pds->cOmap != 0)
        return false;
    unsigned short lsn;
    unsigned long ib;
    if (!FLsnIbFromRva(pds, rva, &lsn, &ib))
        return false;
    Mod* pmod;
    if (!pds->pdbi->QueryModFromAddr(lsn, ib, &pmod, 0, 0, 0, 0))
        return false;
    long cb = 0;
    bool f = false;
    if (pmod->QuerySymbols(0, &cb)) {
        unsigned char* pb = (unsigned char*)PvAlloc(cb);
        if (pmod->QuerySymbols(pb, &cb))
            f = FFindCvCpuInBuffer(pb, cb, pcpu);
        if (pb != NULL)
            HeapFree(Heap::hheap, 0, pb);
    }
    pmod->Close();
    return f;
}

// Which of the rgdist[0..cdist) instruction sets is the one the code at rva was compiled for (index; 0 if unknown).
// @ 0x0043b850
unsigned int __stdcall IdisLookup(DUMPSTATE* pds, unsigned long rva, const DIS::DIST* rgdist, unsigned int cdist,
                                  unsigned int)
{
    if (cdist < 2)
        return 0;
    CV_CPU_TYPE_e cpu;
    bool f;
    switch (dft) {
    case DFT_COFF_OBJECT:
    case DFT_EXT_COFF_OBJECT:
        f = FFindCvCpuInObj(pds, &cpu);
        break;
    case DFT_PE32:
    case DFT_PE32PLUS:
        f = FFindCvCpuInPdb(pds, rva, &cpu);
        break;
    default:
        return 0;
    }
    if (!f)
        return 0;
    unsigned int dist;
    if (cpu == 0x66)
        dist = 3;
    else if (cpu == 0x67)
        dist = 2;
    else
        return 0;
    for (unsigned int i = 0; i < cdist; i++) {
        if ((unsigned int)rgdist[i] == dist)
            return i;
    }
    return 0;
}

// Create the disassembler for one instruction set and hook up the dumper's address and fixup callbacks.
// @ 0x0043b8e0
DIS* __stdcall PdisInitDisasm(DUMPSTATE* pds, DIS::DIST dist)
{
    DIS* pdis = DIS::PdisNew(dist);
    if (pdis == NULL)
        Fatal(NULL, 0x44e);
    if (dft == DFT_PE32PLUS)
        pdis->SetAddr64(true);
    pdis->PvClientSet(pds);
    if (pds->psymsrc != NULL || pds->cpsym != 0) {
        pdis->PfncchaddrSet(CchAddr);
        if (dft == DFT_COFF_OBJECT || dft == DFT_EXT_COFF_OBJECT) {
            if (pds->rgfixup != NULL)
                pdis->PfncchfixupSet(CchFixupObject);
        } else if (pds->rgfixup != NULL) {
            pdis->PfncchfixupSet(CchFixup);
        } else if (dft == DFT_PE32PLUS) {
            pdis->PfncchfixupSet(CchNoFixup64);
        } else {
            pdis->PfncchfixupSet(CchNoFixup32);
        }
    }
    return pdis;
}

// the instruction sets to try, per machine (rdata arrays)
static const DIS::DIST rgdistArm[]     = { DIS::distArm, DIS::distArm2, DIS::distArm3 };               // 0x40615c
static const DIS::DIST rgdistThumb[]   = { DIS::distArm, DIS::distThumb, DIS::distArm2, DIS::distArm3 };   // 0x406168
static const DIS::DIST rgdistIa64[]    = { DIS::distIa64 };                                          // 0x406178
static const DIS::DIST rgdistMips[]    = { DIS::distMips };                                          // 0x40617c
static const DIS::DIST rgdistMips16[]  = { DIS::distMips16 };                                        // 0x406180
static const DIS::DIST rgdistMipsBoth[] = { DIS::distMips, DIS::distMips16 };                        // 0x406184
static const DIS::DIST rgdistSh4[]     = { DIS::distSh4 };                                           // 0x40618c
static const DIS::DIST rgdistThumbOnly[] = { DIS::distThumb };                                       // 0x406190
static const DIS::DIST rgdistX64[]     = { DIS::distX64 };                                           // 0x406194
static const DIS::DIST rgdistX86[]     = { DIS::distX86 };                                           // 0x406198
static const DIS::DIST rgdistX8616[]   = { DIS::distX8616 };                                         // 0x40619c

// Disassemble (or, for data, hex-dump) the buffer pb[0..cb) of the section isec of the machine wMachine, starting at pb+ib,
// printing "  <address>: <bytes> <instruction>" per line and the public symbol names at each address.  The section
// contributions of the PDB say which ranges are code and which instruction set (mode bit 0x20000: 16-bit code) they use.
// Returns false for a machine without a disassembler; true also when mspdis80.dll is unavailable (nothing is printed).
// @ 0x0043b9a0
bool __stdcall FDisasmBuffer(DUMPSTATE* pds, unsigned short wMachine, bool fMode, int isec, unsigned __int64 va,
                             const unsigned char* pb, unsigned int cb, unsigned int ib, DUMP_DISASM_BYTES_TYPE bt)
{
    if (fDisasmUnavailable)
        return true;

    bool fPdbMode = false;                  // the PDB has contributions and the instruction set may change per contribution
    bool fThumb = false;
    bool fBytes = bt != DISASM_BYTES_NONE;
    const DIS::DIST* rgdist;
    unsigned int cdist;

    switch (wMachine) {
    case 0x14c:
        cdist = 1;
        rgdist = fMode ? rgdistX8616 : rgdistX86;
        break;
    case 0x162: case 0x166: case 0x168: case 0x366:
        rgdist = rgdistMips;
        cdist = 1;
        break;
    case 0x1a6:
        rgdist = rgdistSh4;
        cdist = 1;
        break;
    case 0x1c0:
        rgdist = rgdistArm;
        cdist = 3;
        break;
    case 0x1c2:
        if (fMode) {
            rgdist = rgdistThumbOnly;
            cdist = 1;
            fThumb = true;
        } else {
            rgdist = rgdistThumb;
            cdist = 4;
            if (pds->pdbi != NULL && pds->cOmap == 0)
                fPdbMode = true;
        }
        break;
    case 0x200:
        rgdist = rgdistIa64;
        cdist = 1;
        fBytes = bt == DISASM_BYTES_2;
        break;
    case 0x266: case 0x466:
        if (fMode) {
            rgdist = rgdistMips16;
            cdist = 1;
            fThumb = true;
        } else {
            rgdist = rgdistMipsBoth;
            cdist = 2;
            if (pds->pdbi != NULL && pds->cOmap == 0)
                fPdbMode = true;
        }
        break;
    case 0x8664:
        rgdist = rgdistX64;
        cdist = 1;
        break;
    default:
        return false;
    }

    DIS** rgpdis = (DIS**)HeapAlloc(Heap::hheap, 0, cdist * sizeof(DIS*));
    if (rgpdis == NULL)
        Fatal(NULL, 0x44e);
    for (unsigned int i = 0; i < cdist; i++) {
        __try {
            rgpdis[i] = PdisInitDisasm(pds, rgdist[i]);
        } __except (DelayLoadExceptionFilter(GetExceptionCode(), GetExceptionInformation(), false)) {
            fDisasmUnavailable = true;
            return true;
        }
    }

    pds->vaWindow = va;
    pds->pbWindow = pb;
    pds->cbWindow = cb;
    if (pds->psymsrc == NULL) {
        if (pds->cpsym != 0)
            pds->pfnCchAddr = CchAddrCoff;
    } else if (!fPdbMode && !fThumb) {
        pds->pfnCchAddr = CchAddrGsi;
    } else {
        pds->pfnCchAddr = CchAddrGsi16;
    }

    // the section contributions of this section that end after ib, sorted: {offset, end, characteristics}, then {-1,-1,0}
    unsigned long* rgcontrib = NULL;
    if (pds->pdbi != NULL && pds->cOmap == 0) {
        EnumContrib* penum;
        if (pds->pdbi->QuerySecContribEnum(&penum)) {
            unsigned long ccontrib = 0;
            unsigned short imod, isect;
            long off, cbContrib;
            unsigned long dwChar;
            while (penum->next()) {
                penum->get(&imod, &isect, &off, &cbContrib, &dwChar);
                if (isect == isec && cbContrib != 0 && (unsigned long)(off + cbContrib) > ib)
                    ccontrib++;
            }
            ccontrib++;
            rgcontrib = (unsigned long*)HeapAlloc(Heap::hheap, 0, ccontrib * 12);
            if (rgcontrib == NULL)
                Fatal(NULL, 0x44e);
            penum->reset();
            unsigned long* pcontrib = rgcontrib;
            while (penum->next()) {
                penum->get(&imod, &isect, &off, &cbContrib, &dwChar);
                if (isect == isec && cbContrib != 0 && (unsigned long)(cbContrib + off) > ib) {
                    pcontrib[0] = off;
                    pcontrib[1] = off + cbContrib;
                    pcontrib[2] = dwChar;
                    pcontrib += 3;
                }
            }
            pcontrib[0] = 0xffffffff;
            pcontrib[1] = 0xffffffff;
            pcontrib[2] = 0;
            penum->release();
            qsort(rgcontrib, ccontrib, 12, ComparePtrValues);
        }
    }

    unsigned long* pcontrib = rgcontrib;
    const unsigned char* pbCur = pb + ib;
    unsigned int idisBase = IdisLookup(pds, (unsigned long)va - (unsigned long)pds->vaBase + ib, rgdist, cdist, 0);
    bool fCode = false;
    bool fMode2 = false;
    unsigned int idis;
    unsigned int cbRemain;
    while (ib < cb) {
        cbRemain = cb - ib;
        if (pcontrib == NULL) {
            fCode = true;
            fMode2 = false;
            idis = idisBase;
        } else {
            if (ib >= pcontrib[1])
                pcontrib += 3;
            if (ib < pcontrib[0]) {
                fCode = false;
                cbRemain = pcontrib[0] - ib;
            } else {
                unsigned long dwChar = pcontrib[2];
                fCode = ((dwChar >> 5) & 1) != 0;                           // IMAGE_SCN_CNT_CODE
                fMode2 = fPdbMode && (dwChar & 0x20000) == 0x20000;
                if (fCode && !fMode2)
                    idisBase = IdisLookup(pds, (unsigned long)va - (unsigned long)pds->vaBase + ib, rgdist, cdist, 0);
                cbRemain = pcontrib[1] - ib;
            }
            idis = fMode2 ? fPdbMode : idisBase;
        }

        // a label for the address
        if (pds->psymsrc != NULL) {
            unsigned short lsn;
            unsigned long ibSym;
            if (FLsnIbFromRva(pds, (unsigned long)va - (unsigned long)pds->vaBase + ib, &lsn, &ibSym)) {
                long disp;
                PUBSYM* psym = pds->psymsrc->PsymByAddr(lsn, ibSym, &disp);
                bool fRetry = (ibSym & 1) == 0 && fCode && (fMode2 || fThumb);
                for (;;) {
                    if (psym != NULL && psym->rectyp == 0x110e && psym->seg == lsn && disp == 0) {
                        InfoPrintf(L"%S:\n", psym->name);
                        break;
                    }
                    if (!fRetry)
                        break;
                    fRetry = false;
                    psym = pds->psymsrc->PsymByAddr(lsn, ibSym | 1, &disp);
                }
            }
        } else if (pds->cpsym != 0) {
            _IMAGE_SYMBOL_EX* psym = PsymDisasmLookup(pds, va + ib, false, NULL);
            if (psym != NULL)
                DumpNamePsym(L"%s:\n", psym);
        }

        wchar_t szAddr[0x18];
        rgpdis[idis]->CchFormatAddr(va + ib, szAddr, 0x18);
        int cchPrefix = InfoPrintf(L"  %s: ", szAddr);
        if (fCode) {
            DIS* pdis2 = (idis != 0 && idis != (unsigned int)fPdbMode) ? rgpdis[0] : NULL;
            unsigned int cbInstr = CbDisassemble(rgpdis[idis], pdis2, cchPrefix, va + ib, pbCur, cbRemain, fBytes);
            ib += cbInstr;
            pbCur += cbInstr;
        } else {
            char szText[0x11];
            if (cbRemain >= 0x10)
                cbRemain = 0x10;
            char* pchText = szText;
            if (ib < ib + cbRemain) {
                unsigned int c = cbRemain;
                ib += c;
                do {
                    InfoPrintf(L"%02X ", (unsigned int)*pbCur);
                    *pchText = isprint(*pbCur) ? (char)*pbCur : '.';
                    pchText++;
                    pbCur++;
                } while (--c != 0);
            }
            *pchText = 0;
            for (unsigned int i = cbRemain; i < 0x10; i++)
                InfoPrintf(L"   ");
            InfoPrintf(L" %S\n", szText);
        }
    }

    HeapFree(Heap::hheap, 0, rgcontrib);
    for (unsigned int i = 0; i < cdist; i++) {
        if (rgpdis[i] != NULL)
            delete rgpdis[i];
    }
    HeapFree(Heap::hheap, 0, rgpdis);
    return true;
}
