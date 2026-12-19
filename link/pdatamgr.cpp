// pdatamgr.obj (link.exe 0x487300-0x48810f): PdataMgr, the collector of runtime function entries (.pdata): per
// contribution entries, tracked relocations, base-relocation and debug-fixup records, the sort by start address and the
// final write. Status: pdatamgr.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SEC; struct GRP; struct CON; struct MOD; struct EXTERNAL; struct ST; struct LONG_BRANCH_REGION;
class IMAGE; class TOCMgr; class JmpTblMgr; class PdataMgr;
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFSymTabRW;

// ---- COM interfaces of the COFF symbol tables (vtable slots confirmed by the calls: Release is +8) ----
struct ICOFFName {                          // what a symbol's name object offers
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetName(const char** psz, unsigned long* pcch) = 0;     // +0x0c [C 0x4520f4]
};
struct ICOFFSymRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;                      // +0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                               // +0x04
    virtual unsigned long __stdcall Release(void) = 0;                              // +0x08
    virtual long __stdcall v3(void) = 0;                                            // +0x0c
    virtual long __stdcall GetSection(int* pisec) = 0;                              // +0x10 [C 0x452081] -1: absolute
    virtual long __stdcall v5(void) = 0;                                            // +0x14
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                  // +0x18 [C 0x45209a]
    virtual long __stdcall v7(void) = 0;                                            // +0x1c
    virtual long __stdcall GetNameObj(ICOFFName** pp) = 0;                          // +0x20 [C 0x4520d6]
    virtual long __stdcall v9(void) = 0;                                            // +0x24
    virtual long __stdcall GetType(unsigned long* pul) = 0;                         // +0x28 [C 0x450751]
    virtual long __stdcall GetValue(unsigned long* pul) = 0;                        // +0x2c [C 0x45224a]
};
struct ICOFFSymRW : ICOFFSymRO { };
struct ICOFFSymTabRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** ppsym) = 0;   // +0x10 [C 0x45207e]
};
struct ICOFFSymTabRW {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRW** ppsym) = 0;   // +0x10
};
template <class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(0) { }
    ~COMRefPtr() { if (p != 0) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};
template <class K> class HashClassCRC { };
template <class K, class V, class H> class Map {
public:
    int map(K key, V* pval) const;                                              // 0x412430
};

// ---- link.exe records (only the fields this module touches; offsets from the disassembly) ----
struct SEC {
    union {
        char _size[0x30];
        AT(0x04, SEC*, psecNext)
        AT(0x10, short, isec)
        AT(0x28, unsigned long, ibFile)
        AT(0x14, unsigned long, rva)
        AT(0x20, unsigned long, cbVirt)
        AT(0x2c, unsigned long, flags)          // 0x8000: IMAGE_SCN_GPREL
    };
};
struct GRP {
    union {
        char _size[0x44];
        AT(0x08, SEC*, psec)
    };
};
struct CON {
    union {
        char _size[0x40];
        AT0(unsigned long, rva)
        AT(0x04, unsigned long, flags)          // bit 3: no alignment
        AT(0x08, unsigned long, cb)
        AT(0x0c, unsigned long, ibFile)         // (during relocation counting: the long-branch count)
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x20, unsigned long, cReloc)         // relocations of the contribution
        AT(0x1c, unsigned long, cbPad)          // free space after the contribution
        AT(0x35, unsigned char, bFlags35)       // bit 1: has misaligned DIR32/DIR64 relocations
        AT(0x38, unsigned long, cLbrStatic)
    };
    void __cdecl Error(unsigned int msg, ...) const;        // 0x429250
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x4292b0
    void __cdecl Warning(unsigned int msg, ...) const;      // 0x429300

};
struct MOD {
    union {
        char _size[0xc4];
        AT(0x4c, unsigned long, imod)
        AT(0x54, (Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >), mapTk)    // token map [C 0x45158c]
    };
};
struct EXTERNAL {
    union {
        char _size[0x30];
        AT(0x08, unsigned long, ibValue)        // gp value
        AT(0x0c, long, isec)                    // -1: undefined
        AT(0x1c, unsigned long, rva)
    };
};
struct ST { EXTERNAL* SearchExternSz(const char* sz); EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ul); };
class JmpTblMgr { public: CON* PconNearestJmpTbl(unsigned long rva); };
class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x040, unsigned short, wMachine)
        AT(0x042, unsigned short, cSec)
        AT(0x052, unsigned short, wCharacteristics)     // 0x20: large address aware
        AT(0x06c, unsigned long, ulBaseLo)
        AT(0x070, unsigned long, ulBaseHi)
        AT(0x074, unsigned long, cbSecAlign)
        AT(0x078, unsigned long, cbFileAlign)
        AT(0x098, unsigned short, wSubsystem)           // 0xd: EFI ROM
        AT(0x09c, unsigned long, cbStackReserveLo)
        AT(0x0a0, unsigned long, cbStackReserveHi)
        AT(0x0a4, unsigned long, cbStackCommitLo)
        AT(0x0a8, unsigned long, cbStackCommitHi)
        AT(0x0ac, unsigned long, cbHeapReserveLo)
        AT(0x0b0, unsigned long, cbHeapReserveHi)
        AT(0x0b4, unsigned long, cbHeapCommitLo)
        AT(0x0b8, unsigned long, cbHeapCommitHi)
        AT(0x152, bool, fFixed)                         // no base relocations
        AT(0x161, bool, fIcf)
        AT(0x162, bool, fOptRef)
        AT(0x164, bool, fLbrOpt)
        AT(0x174, int, clrType)
        AT(0x188, unsigned long, dwDbgFlags)            // bit 0: build trampoline symbols, bit 1: save fixups
        AT(0x194, int, fHeapSize)                       // 0: default, 2: reserve given
        AT(0x198, int, fStackSize)
        AT(0x200, unsigned long, dwOpt)
        AT(0x234, SEC*, psecFirst)
        AT(0x250, ST*, pst)
        AT(0x34c, PdataMgr*, ppdata)
        AT(0x350, TOCMgr*, ptoc)
        AT(0x354, JmpTblMgr*, pjmptbl)
        AT(0x37c, MOD*, pmodLinker)
        AT(0x390, CON*, pconLink)                       // the ".srdata" contribution holding the IA-64 link table
        AT(0x3c1, bool, fIa64)
        AT(0x3c4, bool, fClrIl)
        AT(0x3c5, bool, fClrPure)
    };
    void CalcShortSection(void);                                // 0x4524a0
    SEC* PsecFindIsec(int isec);                                // 0x4275a0
    CON* PconNew(MOD* pmod, MOD* pmodLinker, const char* szSec, unsigned long flags, unsigned long cb);   // 0x426d70
    SEC* PsecFindNoFlags(const char* szName);                   // 0x4275f0
    bool FBuildGraph(void) const;                               // 0x412360
};

struct DUMPSTATE { unsigned __int64 ullImageBase; };
enum TOOL_TYPE { TOOL_5 = 5 };

// globals owned by other modules
extern int FileWriteHandle;                         // 0x4a6238
extern enum TOOL_TYPE Tool;                         // 0x4a5e94
extern struct SEC* psecException;                   // 0x4a5eec
extern struct SEC* psecDebug;                       // 0x4a5eec/0x4a5ee8
extern struct EXTERNAL* pextGp;                     // 0x4a5a70
extern unsigned long UndefinedSymbols;              // 0x4a5f04
extern struct LONG_BRANCH_REGION* plbrHead;         // 0x4a5ea4
extern void* bvGprel;                               // 0x4a59ec
extern void* bvLBrStaticTarget;                     // 0x4a59f8
extern void* bvLBrTarget;                           // 0x4a59fc
extern unsigned long cdwLBrBVLen;                   // 0x4a5a00
extern bool fImageMappedAsFile;                     // 0x4a5a6d
extern bool g_fVerbose;                             // 0x4a620f
extern bool (__stdcall* FSkipRelocation)(struct CON*, unsigned short, bool);                          // 0x4a623c
extern unsigned long (__stdcall* pfnCbAdjustForDynamicBase)(unsigned long, unsigned long, struct _IMAGE_RELOCATION*, unsigned long);   // 0x4a6240
extern void (__stdcall* ApplyFixups)(struct CON*, struct _IMAGE_RELOCATION*, unsigned long, unsigned char*, class COMRefPtr<struct ICOFFSymTabRW>&, class IMAGE*, unsigned long, unsigned long const*);   // 0x4a6244

// prototypes of other modules' functions this one calls (mangled names are in ia64.md)
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rvaFix, unsigned long rvaTarget);   // 0x46b600
void __stdcall StoreBaseRelocation(unsigned short wType, unsigned long rva, int swExtra, unsigned long ulExtra, bool f);    // 0x412400
void __stdcall CountFixupError(IMAGE* pimage);                                                                      // 0x475630
bool __stdcall FValid32BitTarget(unsigned __int64 va);                                                               // 0x475750
unsigned short __stdcall WExtraFromScType(unsigned char sc, unsigned short w);                                       // 0x46b550
const char* __stdcall SzNameFromISec(IMAGE* pimage, int isec);                                                       // 0x48abe0
const char* __stdcall SzSymbol(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym);                                        // 0x480e70
void __stdcall MarkExtern_FuncFixup(const char* sz, IMAGE* pimage, CON* pcon);                                       // 0x45cfc0
bool __stdcall FWarningAsError(unsigned int);                                                                        // 0x44d580
unsigned int __stdcall TkFromCoffSym(CON* pcon, ICOFFSymRO* psym);                                                   // 0x4944f0 (template TkFromCoffSym<CON,ICOFFSymRO>)
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, ICOFFSymRO* psym2);                                                        // 0x480f60
unsigned long __stdcall RvaAlign(unsigned long rva, unsigned long flags);                                            // 0x492ce0
bool __stdcall bv_setAndReadBit(void* bv, unsigned int i);                                                           // 0x4932e0
void __stdcall CollectLongBranchRecord(CON* pcon, unsigned char bClass, _IMAGE_RELOCATION* prel, int isec, const char* sz, unsigned long ulValue);   // 0x45e470
void __stdcall ProcessRelocForTCE(CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, _IMAGE_RELOCATION* prel);            // 0x4973a0
void __stdcall InitNodePcon(IMAGE* pimage, CON* pcon, const char* sz, bool f);                                       // 0x497100
unsigned long __stdcall MappedWrite(FI* pfi, const void* pv, unsigned long cb);                                      // 0x415550
unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb);                                    // 0x414db0
unsigned long __stdcall MappedRead(FI* pfi, void* pv, unsigned long cb);                                             // 0x4154d0
unsigned long __stdcall BufferedRead(FI* pfi, void* pv, unsigned long cb);                                           // 0x414d00
bool __stdcall FPrintSymbolName(const DUMPSTATE* pds, const unsigned short* szPrefix, unsigned long rva);            // 0x43e8e0
bool __stdcall FIsSymbolName(const DUMPSTATE* pds, unsigned long rva, const char* sz);                               // 0x43ea30


__forceinline void FileWriteInl(int fd, const void* pv, unsigned long cb)       // am.obj FileWrite, inlined here
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (pfi->flags & 8)
        MappedWrite(pfi, pv, cb);
    else
        BufferedWrite(pfi, pv, cb);
}

struct BASE_RELOC {                     // one base-relocation record collected for the .reloc builder (12 bytes)
    unsigned short wType;
    unsigned short wExtra;
    unsigned long rva;
    unsigned long dwReserved;
};
class ISet {                            // bit set; first member is the heap block of words
public:
    unsigned long* rgdw;                // 0x00
    unsigned long cdw;                  // 0x04 words in use
    bool FContains(unsigned long i) const { return i < (cdw << 5) && (rgdw[i >> 5] & (1ul << (i & 31))) != 0; }
};
struct IPdbWriter {                     // the PDB stream the .pdata copy is appended to (g_ppdbSec 0x4a629c)
    virtual void v0(void) = 0; virtual void v1(void) = 0; virtual void v2(void) = 0; virtual void v3(void) = 0;
    virtual void v4(void) = 0; virtual void v5(void) = 0; virtual void v6(void) = 0;
    virtual int __stdcall Append(unsigned long cb, const void* pv) = 0;                // +0x1c, 0: failed
};
struct IPdbError {                      // (g_ppdbErr 0x4a62b0)
    virtual void v0(void) = 0; virtual void v1(void) = 0; virtual void v2(void) = 0; virtual void v3(void) = 0;
    virtual void v4(void) = 0; virtual void v5(void) = 0; virtual void v6(void) = 0; virtual void v7(void) = 0;
    virtual void v8(void) = 0; virtual void v9(void) = 0; virtual void v10(void) = 0; virtual void v11(void) = 0;
    virtual void v12(void) = 0; virtual void v13(void) = 0; virtual void v14(void) = 0; virtual void v15(void) = 0;
    virtual void v16(void) = 0; virtual void v17(void) = 0;
    virtual int __stdcall GetLastError(char* szBuf, unsigned long cb) = 0;             // +0x48
};
extern IPdbWriter* g_ppdbWriter;        // 0x4a629c
extern IPdbError* g_ppdbError;          // 0x4a62b0
extern const wchar_t* const rgszPdbError[28];   // 0x402320 ("OK", ...)
extern ISet g_isetDeletedMods;          // 0x4b2d84
extern BASE_RELOC* pbrCur;              // 0x4a5e8c next base-relocation record
struct _FPO_DATA;
void __stdcall DBG_AppendFpo(unsigned long cb, const _FPO_DATA* pfpo);           // 0x434670

class PdataMgr {                        // the .pdata (runtime function table) collector: one PdataEntry per contribution
public:
    struct PdataReloc {                 // a relocation inside a .pdata contribution, tracked for the sort (16 bytes)
        unsigned long ib;               // 0x00 offset in the contribution
        unsigned long dwAddend;         // 0x04
        union {
            unsigned long rvaTarget;    // 0x08 before UpdateRelocTargets
            CON* pconTarget;            //      after: the contribution it points into
        };
        unsigned long offTarget;        // 0x0c offset in that contribution
    };
    struct PdataEntry {                 // 0x2c bytes
        CON* pcon;                      // 0x00
        unsigned long ibRFE;            // 0x04 first runtime function entry in pbRFE
        unsigned long cRFE;             // 0x08
        unsigned long ibBaseReloc0;     // 0x0c its base relocations in rgBaseReloc
        unsigned long ibBaseReloc1;     // 0x10
        unsigned long ibDbgFixup0;      // 0x14 its debug fixups in rgDbgFixup
        unsigned long ibDbgFixup1;      // 0x18
        unsigned long rvaFirst;         // 0x1c the sort key: its first entry's start address
        unsigned long cReloc;           // 0x20
        PdataReloc* rgReloc;            // 0x24
        bool fRelocsResolved;           // 0x28
    };
    struct BaseRelocRec { unsigned long rva; unsigned short wType; unsigned short wExtra; };       // 8 bytes
    struct DbgFixupRec { unsigned short wType; unsigned short wExtra; unsigned long rva; unsigned long rvaTarget; };   // 12

    void AddBaseRelocation(unsigned short wType, unsigned long rva, int swExtra);                  // 0x487300
    unsigned long CbRFE(void) const;                                                               // 0x4873d0
    bool FAddRFEsForPcon(IMAGE* pimage, void* pvRFE, CON* pcon);                                   // 0x487440
    bool FInit(void);                                                                              // 0x487530
    bool FInitIncr(void);                                                                          // 0x4876e0
    bool FSetCurrentPcon(CON* pcon);                                                               // 0x487990
    void SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rva, unsigned long rvaTarget);  // 0x487a10
    void SetCbRFEMax(unsigned long cb);                                                            // 0x487a60
    void SortAndEmitPdata(IMAGE* pimage, bool fDbg);                                               // 0x487ad0
    void TrackReloc(CON* pcon, unsigned long rvaFix, unsigned long rvaTarget, unsigned long dwAddend);   // 0x487eb0
    static bool __stdcall FUseNewPdata(unsigned short wMachine);                                   // 0x4872c0
    static bool __stdcall FUseCompressedPdata(unsigned short wMachine);                            // 0x4872e0
private:
    LTCG_ROOTS;
    void ApplyRelocs(IMAGE* pimage, PdataEntry* pentry, unsigned char* pb, unsigned long cb);      // 0x487340
    static int __cdecl ComparePdataEntries(const void* pv1, const void* pv2);                      // 0x487420
    void UpdateRelocTargets(void);                                                                 // 0x487f70
    static void __stdcall VerifyPdataContents(void* pvRFE, unsigned long cRFE, unsigned short wMachine, CON* pcon);  // 0x488070

    unsigned long cRFEMax;              // 0x00 capacity of pbRFE, in entries
    unsigned long cRFE;                 // 0x04 entries stored
    unsigned char* pbRFE;               // 0x08 the runtime function entries of every contribution
    unsigned long cEntryMax;            // 0x0c
    unsigned long cEntry;               // 0x10
    PdataEntry* rgEntry;                // 0x14
    PdataEntry* pentryCur;              // 0x18 the contribution being added
    unsigned long cBaseRelocMax;        // 0x1c
    unsigned long cDbgFixupMax;         // 0x20
    unsigned long cBaseReloc;           // 0x24
    BaseRelocRec* rgBaseReloc;          // 0x28
    unsigned long cDbgFixup;            // 0x2c
    DbgFixupRec* rgDbgFixup;            // 0x30
    unsigned long cbPad;                // 0x34 padding taken off the last contribution
    mutable unsigned long cbRFEntry;    // 0x38 size of one runtime function entry (machine dependent)
    unsigned short wMachine;            // 0x3c
    bool fNoBaseReloc;                  // 0x3e
    bool fSaveDbgFixups;                // 0x3f
};

// 0x00487300 regs: eax=this (wType and swExtra on the stack: ret 8)
// @ 0x00487300
void PdataMgr::AddBaseRelocation(unsigned short wType, unsigned long rva, int swExtra)
{
    if (!fNoBaseReloc) {
        rgBaseReloc[cBaseReloc].rva = rva;
        rgBaseReloc[cBaseReloc].wType = wType;
        rgBaseReloc[cBaseReloc].wExtra = (unsigned short)swExtra;
        cBaseReloc++;
    }
}

// 0x00487340 regs: edx=pentry edi=pimage (pb on the stack: ret 4). Patches the pdata bytes of a contribution that
// point into other contributions (MIPS only: the entry holds absolute addresses).
// @ 0x00487340
void PdataMgr::ApplyRelocs(IMAGE* pimage, PdataEntry* pentry, unsigned char* pb, unsigned long cb)
{
    for (unsigned int i = 0; i < pentry->cReloc; i++) {
        PdataReloc* prel = &pentry->rgReloc[i];
        unsigned short wMachine = pimage->wMachine;
        if (wMachine != 0x366 && wMachine != 0x166 && wMachine != 0x266 && wMachine != 0x466)
            Fatal(NULL, 1000);
        *(unsigned long*)(pb + prel->ib) = prel->dwAddend + prel->pconTarget->rva + prel->offTarget + pimage->ulBaseLo;
    }
}

// 0x004873d0 regs: edx=this. Size of one runtime function entry for the machine, computed on first use
// @ 0x004873d0
unsigned long PdataMgr::CbRFE(void) const
{
    if (cbRFEntry == 0) {
        if (wMachine == 0x1c0 || wMachine == 0x1a6 || wMachine == 0x1c2)
            cbRFEntry = 8;                              // ARM, SH4, THUMB
        else if (wMachine == 0x200 || wMachine == 0x8664)
            cbRFEntry = 0xc;                            // IA-64, AMD64
        else
            cbRFEntry = 0x14;                           // MIPS, Alpha, PPC...
    }
    return cbRFEntry;
}

// 0x00487420 qsort callback: by the first entry's start address
// @ 0x00487420
int __cdecl PdataMgr::ComparePdataEntries(const void* pv1, const void* pv2)
{
    const PdataEntry* p1 = (const PdataEntry*)pv1;
    const PdataEntry* p2 = (const PdataEntry*)pv2;
    if (p1->rvaFirst < p2->rvaFirst)
        return -1;
    return p2->rvaFirst < p1->rvaFirst;
}

// 0x00487440 regs: esi=this ebx=pcon (pimage, pvRFE on the stack: ret 8). Copies the contribution's runtime
// function entries into pbRFE; false (errInc) when the incremental table is full.
// @ 0x00487440
bool PdataMgr::FAddRFEsForPcon(IMAGE* pimage, void* pvRFE, CON* pcon)
{
    if (pcon->cbPad != 0) {
        cbPad += pcon->cbPad;
        pcon->cb -= pcon->cbPad;
        pcon->cbPad = 0;
    }
    if (pcon != pentryCur->pcon)
        Fatal(NULL, 1000);
    unsigned long cNew = pcon->cb / cbRFEntry;
    if (cRFEMax < cRFE + cNew) {
        errInc = (ERRINC)0x16;
        return false;
    }
    pentryCur->ibRFE = cRFE;
    pentryCur->cRFE = cNew;
    memcpy(pbRFE + cRFE * cbRFEntry, pvRFE, cbRFEntry * cNew);
    cRFE += cNew;
    unsigned short wMach = pimage->wMachine;
    VerifyPdataContents(pvRFE, cNew, wMach, pcon);
    pentryCur->rvaFirst = *(unsigned long*)pvRFE;
    return true;
}

// 0x00487530 regs: esi=this. Allocates the tables once the capacity (cRFEMax) is known
// @ 0x00487530
bool PdataMgr::FInit(void)
{
    unsigned long c = cRFEMax;
    if (c == 0)
        return true;
    unsigned short wMach = wMachine;
    cEntryMax = c;
    if (wMach == 0x1c0 || wMach == 0x1a6 || wMach == 0x1c2) {
        cBaseRelocMax = c;
        cDbgFixupMax = c;
    } else if (wMach == 0x200 || wMach == 0x8664) {
        cBaseRelocMax = 0;
        cDbgFixupMax = c * 3;
    } else {
        cBaseRelocMax = c * 5;
        cDbgFixupMax = c * 5;
    }
    if (fINCR == false) {
        pbRFE = (unsigned char*)PvAllocInl(cbRFEntry * c);
        if (!fNoBaseReloc)
            rgBaseReloc = (BaseRelocRec*)PvAllocInl(cBaseRelocMax * 8);
        if (fSaveDbgFixups)
            rgDbgFixup = (DbgFixupRec*)PvAllocInl(cDbgFixupMax * 0xc);
    } else {
        pbRFE = (unsigned char*)Calloc(cbRFEntry * c, 1);
        if (!fNoBaseReloc && cBaseRelocMax != 0)
            rgBaseReloc = (BaseRelocRec*)Calloc(cBaseRelocMax * 8, 1);
        if (fSaveDbgFixups && cBaseRelocMax != 0)
            rgDbgFixup = (DbgFixupRec*)Calloc(cDbgFixupMax * 0xc, 1);
    }
    unsigned long cb = cEntryMax * sizeof(PdataEntry);
    if (fINCR != false) {
        void* pv = Malloc(cb);
        memset(pv, 0, cb);
        rgEntry = (PdataEntry*)pv;
        return true;
    }
    rgEntry = (PdataEntry*)PvAllocZInl(cb);
    return true;
}

// 0x004876e0 regs: ebx=this. After an incremental relink: drops the entries of deleted modules, compacting
// pbRFE, rgEntry and rgBaseReloc.
// @ 0x004876e0
bool PdataMgr::FInitIncr(void)
{
    unsigned long cRFENew = 0;
    unsigned long cEntryNew = 0;
    unsigned long cBaseRelocNew = 0;

    unsigned char* pbRFENew = (unsigned char*)PvAllocInl(cRFE * cbRFEntry);
    if (cEntry >= 0x5d1745d)
        Fatal(NULL, 0x44e);
    PdataEntry* rgEntryNew = (PdataEntry*)HeapAlloc(Heap::hheap, 0, cEntry * sizeof(PdataEntry));
    if (rgEntryNew == NULL)
        Fatal(NULL, 0x44e);
    if (cBaseReloc >= 0x20000000)
        Fatal(NULL, 0x44e);
    BaseRelocRec* rgBaseRelocNew = (BaseRelocRec*)HeapAlloc(Heap::hheap, 0, cBaseReloc * 8);
    if (rgBaseRelocNew == NULL)
        Fatal(NULL, 0x44e);

    if (cEntry != 0) {
        PdataEntry* pLast = &rgEntry[cEntry - 1];
        cbPad = pLast->pcon->cbPad;
        pLast->pcon->cbPad = 0;
        pLast->pcon->cb -= cbPad;
    }
    for (unsigned long i = 0; i < cEntry; i++) {
        PdataEntry* pold = &rgEntry[i];
        if (g_isetDeletedMods.FContains(pold->pcon->pmod->imod))
            continue;
        PdataEntry* pnew = &rgEntryNew[cEntryNew];
        *pnew = *pold;
        unsigned long ibOld = pnew->ibRFE;
        pnew->ibRFE = cRFENew;
        memcpy(pbRFENew + cbRFEntry * cRFENew, pbRFE + cbRFEntry * ibOld, pnew->cRFE * cbRFEntry);
        cRFENew += pnew->cRFE;
        if (!fNoBaseReloc && cBaseReloc != 0) {
            unsigned long ibOld0 = pnew->ibBaseReloc0;
            pnew->ibBaseReloc1 = pnew->ibBaseReloc1 - ibOld0 + cBaseRelocNew;
            pnew->ibBaseReloc0 = cBaseRelocNew;
            memcpy(rgBaseRelocNew + cBaseRelocNew, rgBaseReloc + ibOld0, pnew->pcon->cReloc * 8);
            cBaseRelocNew += pnew->pcon->cReloc;
        }
        cEntryNew++;
    }
    memset(pbRFE + cbRFEntry * cRFENew, 0, (cRFEMax - cRFENew) * cbRFEntry);
    memset((unsigned char*)rgEntry + cEntryNew * sizeof(PdataEntry), 0, (cEntryMax - cEntryNew) * sizeof(PdataEntry));
    if (!fNoBaseReloc && cBaseRelocMax != 0)
        memset(rgBaseReloc + cBaseRelocNew, 0, (cBaseRelocMax - cBaseRelocNew) * 8);
    memcpy(rgEntry, rgEntryNew, cEntryNew * sizeof(PdataEntry));
    cEntry = cEntryNew;
    memcpy(pbRFE, pbRFENew, cbRFEntry * cRFENew);
    cRFE = cRFENew;
    if (!fNoBaseReloc) {
        memcpy(rgBaseReloc, rgBaseRelocNew, cBaseRelocNew * 8);
        cBaseReloc = cBaseRelocNew;
    }
    return true;
}

// 0x00487990 regs: eax=this. Starts the next contribution, closing the previous one's base-reloc/debug-fixup ranges
// @ 0x00487990
bool PdataMgr::FSetCurrentPcon(CON* pcon)
{
    if (pentryCur != NULL) {
        pentryCur->ibBaseReloc1 = cBaseReloc;
        pentryCur->ibDbgFixup1 = cDbgFixup;
    }
    unsigned long i = cEntry;
    if (cEntryMax <= i) {
        if (fINCR != false && fIncrDbFile != false) {
            errInc = (ERRINC)0x16;
            return false;
        }
        Fatal(NULL, 1000);
    }
    pentryCur = &rgEntry[i];
    cEntry = i + 1;
    pentryCur->pcon = pcon;
    pentryCur->ibBaseReloc0 = cBaseReloc;
    pentryCur->ibDbgFixup0 = cDbgFixup;
    return true;
}

// 0x00487a10 regs: eax=this
// @ 0x00487a10
void PdataMgr::SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rva, unsigned long rvaTarget)
{
    rgDbgFixup[cDbgFixup].wType = wType;
    rgDbgFixup[cDbgFixup].wExtra = wExtra;
    rgDbgFixup[cDbgFixup].rva = rva;
    rgDbgFixup[cDbgFixup].rvaTarget = rvaTarget;
    cDbgFixup++;
}

// 0x00487a60 the capacity in entries for cb bytes of .pdata
// @ 0x00487a60
void PdataMgr::SetCbRFEMax(unsigned long cb)
{
    CbRFE();
    cRFEMax = cb / cbRFEntry;
}

// 0x00487ad0 Orders the contributions by start address, assigns their RVAs, emits the .reloc records and debug
// fixups, then writes the patched entries to the image (and to the PDB when fDbg).
// @ 0x00487ad0
void PdataMgr::SortAndEmitPdata(IMAGE* pimage, bool fDbg)
{
    wchar_t szErr[0x400];
    SEC* psec = pimage->PsecFindNoFlags(".pdata");
    unsigned long rvaCur = (cRFE * cbRFEntry == 0) ? 0 : psec->rva;

    if (fDbg) {
        unsigned long rec[8];
        rec[0] = 1;
        rec[1] = 0x20;
        rec[2] = cRFE * cbRFEntry;
        rec[3] = rvaCur;
        rec[4] = pimage->ulBaseLo;
        rec[5] = pimage->ulBaseHi;
        rec[6] = 0;
        rec[7] = 0;
        if (g_ppdbWriter->Append(0x20, rec) == 0)
            DBG_AppendFpo(0x20, (const _FPO_DATA*)rec);
    }
    if (cEntry == 0)
        return;

    if (pentryCur != NULL) {
        pentryCur->ibBaseReloc1 = cBaseReloc;
        pentryCur->ibDbgFixup1 = cDbgFixup;
    }
    UpdateRelocTargets();
    qsort(rgEntry, cEntry, sizeof(PdataEntry), ComparePdataEntries);
    rgEntry[cEntry - 1].pcon->cbPad = cbPad;
    rgEntry[cEntry - 1].pcon->cb += cbPad;

    unsigned long dwErr = 0;
    FileSeekSetInl(FileWriteHandle, psec->ibFile, &dwErr);

    BASE_RELOC* pbr = pbrCur;
    for (unsigned long i = 0; i < cEntry; i++) {
        PdataEntry* pentry = &rgEntry[i];
        CON* pcon = pentry->pcon;
        pcon->rva = rvaCur;
        rvaCur += pentry->cRFE * cbRFEntry;
        if (!fNoBaseReloc) {
            for (unsigned long j = pentry->ibBaseReloc0; j < pentry->ibBaseReloc1; j++) {
                unsigned long rva = pcon->rva + rgBaseReloc[j].rva;
                unsigned short wExtra = rgBaseReloc[j].wExtra;
                if (!fNoBaseReloc) {
                    pbr->wType = rgBaseReloc[j].wType;
                    pbr->rva = rva;
                    pbr->wExtra = wExtra;
                    pbr->dwReserved = 0;
                    pbr++;
                }
                pbrCur = pbr;
            }
        }
        if (fSaveDbgFixups) {
            for (unsigned long j = pentry->ibDbgFixup0; j < pentry->ibDbgFixup1; j++) {
                DbgFixupRec* pf = &rgDbgFixup[j];
                ::SaveDebugFixup(pf->wType, pf->wExtra, pf->rva + pcon->rva, pf->rvaTarget);
                pbr = pbrCur;
            }
        }
    }

    for (unsigned long i = 0; i < cEntry; i++) {
        PdataEntry* pentry = &rgEntry[i];
        unsigned char* pb = pbRFE + pentry->ibRFE * cbRFEntry;
        unsigned long cb = pentry->cRFE * cbRFEntry;
        ApplyRelocs(pimage, pentry, pb, cb);
        FileWriteInl(FileWriteHandle, pb, cb);
        if (fDbg && g_ppdbWriter->Append(cb, pb) == 0) {
            int err = g_ppdbError->GetLastError((char*)szErr, 0x400);
            if (err != 2) {
                const wchar_t* szErrName = err < 0x1c ? rgszPdbError[err] : L"Unknown";
                Fatal(NULL, 0x526, szErrName, err, szErr);
            }
            Fatal(NULL, 0x44e);
        }
    }
}

// 0x00487eb0 regs: eax=rvaFix ecx=this. Remembers a relocation inside the current contribution (for the sort)
// @ 0x00487eb0
void PdataMgr::TrackReloc(CON* pcon, unsigned long rvaFix, unsigned long rvaTarget, unsigned long dwAddend)
{
    if (pcon != pentryCur->pcon)
        Fatal(NULL, 1000);
    if (pentryCur->rgReloc == NULL) {
        unsigned long cb = pcon->cb / cbRFEntry << 4;
        void* pv;
        if (fINCR)
            pv = Calloc(cb, 1);
        else
            pv = PvAllocZInl(cb);
        pentryCur->rgReloc = (PdataReloc*)pv;
        pentryCur->fRelocsResolved = false;
        pentryCur->cReloc = 0;
    }
    PdataReloc* prel = &pentryCur->rgReloc[pentryCur->cReloc];
    prel->ib = rvaFix - pcon->rva;
    prel->rvaTarget = rvaTarget;
    prel->dwAddend = dwAddend;
    pentryCur->cReloc++;
}

// 0x00487f70 regs: edi=this. Resolves every tracked relocation's target RVA to (contribution, offset)
// @ 0x00487f70
void PdataMgr::UpdateRelocTargets(void)
{
    for (unsigned long i = 0; i < cEntry; i++) {
        PdataEntry* pentry = &rgEntry[i];
        if (pentry->fRelocsResolved)
            continue;
        for (unsigned long j = 0; j < pentry->cReloc; j++) {
            PdataReloc* prel = &pentry->rgReloc[j];
            unsigned long rva = prel->rvaTarget;
            unsigned long k = 0;
            CON* pcon;
            for (;;) {
                if (k >= cEntry)
                    Fatal(NULL, 1000);
                pcon = rgEntry[k].pcon;
                if (pcon->rva <= rva && rva < pcon->rva + pcon->cb - pcon->cbPad)
                    break;
                k++;
            }
            prel->pconTarget = pcon;
            prel->offTarget = rva - pcon->rva;
        }
        pentry->fRelocsResolved = true;
    }
}

// 0x00488070 Entries must be in increasing order of their start address
// @ 0x00488070
void __stdcall PdataMgr::VerifyPdataContents(void* pvRFE, unsigned long cRFE, unsigned short wMachine, CON* pcon)
{
    if (cRFE == 0)
        return;
    bool fCompressed = FUseCompressedPdata(wMachine);
    unsigned long ulPrev = 0;
    for (unsigned long i = 0; i < cRFE; i++) {
        unsigned long ul;
        if (fCompressed)
            ul = ((unsigned long*)pvRFE)[i * 2];
        else if (FUseNewPdata(wMachine))
            ul = ((unsigned long*)pvRFE)[i * 3];
        else
            ul = ((unsigned long*)pvRFE)[i * 5];
        if (ul <= ulPrev)
            pcon->Fatal(0x4c7);
        ulPrev = ul;
    }
}
