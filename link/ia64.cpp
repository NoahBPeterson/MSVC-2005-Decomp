// ia64.obj (link.exe 0x44f940-0x453593): IA-64 support. Bundle field encoders (IMM14/IMM22/IMM64/PCREL21/PCREL60),
// long-branch thunks, the per-relocation fixup routine ApplyIa64Fixups, base-relocation counting, the IA-64 link table
// (TOC), unwind-info reading and dumping. Status: ia64.md.  Compiled with /EHsc (ApplyIa64Fixups and CIa64BaseRelocs
// have C++ EH: COM smart pointers and the temporary wide-string copies).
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
struct LONG_BRANCH_REGION {                     // [C 0x450224]
    LONG_BRANCH_REGION* plbrNext;               // 0x00
    CON* pcon;                                  // 0x04 the jump-table contribution
    unsigned long cMax;                         // 0x08 thunks that fit
    unsigned long cThunk;                       // 0x0c thunks allocated
    unsigned __int64* rgdwlTarget;              // 0x10 target of each thunk
};
class TOCMgr {
public:
    unsigned long cEntries;                     // 0x00
    unsigned long cbEntry;                      // 0x04
    unsigned short wMachine;                    // 0x08
    void EmitTOC(int fd, unsigned long ib);                                                         // 0x498fd0
    void ReserveTOCEntry(EXTERNAL* pext, unsigned long ulAddend, unsigned long* pcb);               // 0x499390
    void ReserveTOCEntry(MOD* pmod, unsigned long ulAddend, unsigned long isym, unsigned long* pcb);   // 0x499440
    void Reset(void);                                                                               // 0x499500
    void SetTOCEntry(EXTERNAL* pext, unsigned long ulAddend, unsigned __int64 va, unsigned long* pib, bool* pfNew);  // 0x499650
    void SetTOCEntry(MOD* pmod, unsigned long ulAddend, unsigned long isym, unsigned __int64 va, unsigned long* pib, bool* pfNew);  // 0x499730
};
class JmpTblMgr { public: CON* PconNearestJmpTbl(unsigned long rva); };
class PdataMgr { public: void SaveDebugFixup(unsigned short, unsigned short, unsigned long, unsigned long); };
class TrampSyms { public: enum TRAMP_e { }; void Init(TRAMP_e, unsigned int, unsigned int);
                  void CreateSym(unsigned long, unsigned long, unsigned long, unsigned long, int, int); };
extern TrampSyms g_tramp;                       // the PDB trampoline symbol collector (tramp.obj)

class IMAGE {
public:
    union {
        char _size[0x3d0];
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
    bool FBuildGraph(void) const;                               // 0x412360
};

struct LINKER_UNWIND_INFO_IA64 { unsigned short wVersion; unsigned short wFlags; unsigned long cdw; };   // data follows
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
__forceinline void FileReadInl(int fd, void* pv, unsigned long cb)             // am.obj FileRead, inlined here
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (pfi->flags & 8)
        MappedRead(pfi, pv, cb);
    else
        BufferedRead(pfi, pv, cb);
}

// the IA-64 reloc types (IMAGE_REL_IA64_*)
enum {
    REL_IA64_ABS = 0, REL_IA64_IMM14, REL_IA64_IMM22, REL_IA64_IMM64, REL_IA64_DIR32, REL_IA64_DIR64,
    REL_IA64_PCREL21B, REL_IA64_PCREL21M, REL_IA64_PCREL21F, REL_IA64_GPREL22, REL_IA64_LTOFF22, REL_IA64_SECTION,
    REL_IA64_SECREL22, REL_IA64_SECREL64I, REL_IA64_SECREL32, REL_IA64_DIR32NB = 0x10, REL_IA64_SREL14,
    REL_IA64_SREL22, REL_IA64_SREL32, REL_IA64_UREL32, REL_IA64_PCREL60X, REL_IA64_PCREL60B, REL_IA64_PCREL60F,
    REL_IA64_PCREL60I, REL_IA64_PCREL60M, REL_IA64_IMMGPREL64, REL_IA64_TOKEN, REL_IA64_GPREL32, REL_IA64_ADDEND = 0x1f
};

// A bundle field's encoding for one instruction slot (filled by InitTblEncInfo). 25 fields, 72 bytes each: a field's
// width, its first bit in the instruction, the shift of its value, then the placement in slots 0..2 of the bundle:
// the dword and the shift/mask of the part in it and (if it straddles a dword) of the part in the next one.
struct ENCSLOT { int iword; int shift; unsigned long mask; int shift2; unsigned long mask2; };
struct ENCFIELD { int cbit; int ibit; int adj; ENCSLOT slot[3]; };
static ENCFIELD rgencfld[25];                   // 0x4b2148
static unsigned long rvaShortLo;                // 0x4b2140 the short-data (gp-relative) range, set by IMAGE::CalcShortSection
static unsigned long rvaShortHi;                // 0x4b213c
const unsigned short* __stdcall SzIa64RelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal);
void __stdcall Ia64CreateLinkTable(IMAGE* pimage);

static __forceinline void FillSlot(const ENCSLOT& e, unsigned long ul, unsigned char* pb)
{
    unsigned long v = e.shift < 0 ? ul >> (-e.shift & 0x1f) : ul << (e.shift & 0x1f);
    unsigned long* pdw = (unsigned long*)pb + e.iword;
    *pdw |= e.mask & v;
    v = ul >> (e.shift2 & 0x1f) & e.mask2;
    if (v != 0)
        pdw[1] |= v;
}

// 0x44f940 regs: eax=slot edx=ul esi=pb
// @ 0x0044f940
void __stdcall FillIMM14(unsigned long ul, unsigned char* pb, unsigned int slot)
{
    FillSlot(rgencfld[0].slot[slot], ul, pb);
    FillSlot(rgencfld[1].slot[slot], ul, pb);
    FillSlot(rgencfld[2].slot[slot], ul, pb);
}

// 0x44fa10 regs: eax=slot edx=ul esi=pb
// @ 0x0044fa10
void __stdcall FillIMM22(unsigned long ul, unsigned char* pb, unsigned int slot)
{
    FillSlot(rgencfld[3].slot[slot], ul, pb);
    FillSlot(rgencfld[4].slot[slot], ul, pb);
    FillSlot(rgencfld[5].slot[slot], ul, pb);
    FillSlot(rgencfld[6].slot[slot], ul, pb);
}

// 0x44fb20 regs: eax=pb, the 64-bit value on the stack. The movl's 64-bit immediate sits in slots 1 and 2 of an MLX bundle.
// @ 0x0044fb20
void __stdcall FillIMM64(unsigned __int64 dwl, unsigned char* pb)
{
    unsigned long lo = (unsigned long)dwl, hi = (unsigned long)(dwl >> 32);
    FillSlot(rgencfld[7].slot[2], lo, pb);
    FillSlot(rgencfld[8].slot[2], lo, pb);
    FillSlot(rgencfld[9].slot[2], lo, pb);
    FillSlot(rgencfld[10].slot[2], lo, pb);
    FillSlot(rgencfld[11].slot[2], hi, pb);
    FillSlot(rgencfld[12].slot[1], lo, pb);
    FillSlot(rgencfld[13].slot[1], hi, pb);
}

// 0x44fcf0 regs: eax=slot edx=ul edi=pb
// @ 0x0044fcf0
void __stdcall FillPCREL21B(unsigned long ul, unsigned char* pb, unsigned int slot)
{
    FillSlot(rgencfld[17].slot[slot], ul, pb);
    FillSlot(rgencfld[18].slot[slot], ul, pb);
}

// 0x44fd80 regs: eax=slot edx=ul esi=pb
// @ 0x0044fd80
void __stdcall FillPCREL21M(unsigned long ul, unsigned char* pb, unsigned int slot)
{
    FillSlot(rgencfld[14].slot[slot], ul, pb);
    FillSlot(rgencfld[15].slot[slot], ul, pb);
    FillSlot(rgencfld[16].slot[slot], ul, pb);
}

// 0x44fe50 regs: eax=slot edx=ul edi=pb
// @ 0x0044fe50
void __stdcall FillPCREL21F(unsigned long ul, unsigned char* pb, unsigned int slot)
{
    FillSlot(rgencfld[19].slot[slot], ul, pb);
    FillSlot(rgencfld[20].slot[slot], ul, pb);
}

// 0x44fee0 regs: eax=pb, the 64-bit displacement on the stack (the 60-bit branch of an MLX bundle)
// @ 0x0044fee0
void __stdcall FillPCREL60(unsigned __int64 dwl, unsigned char* pb)
{
    unsigned long lo = (unsigned long)dwl, hi = (unsigned long)(dwl >> 32);
    FillSlot(rgencfld[21].slot[2], lo, pb);
    FillSlot(rgencfld[22].slot[2], hi, pb);
    FillSlot(rgencfld[23].slot[1], hi, pb);
    FillSlot(rgencfld[24].slot[1], lo, pb);
}

// Write one 16-byte long-branch thunk (an MLX brl bundle) at the current file position of the output.
// @ 0x0044fff0
void __stdcall Ia64EmitThunk(unsigned __int64 vaTarget, unsigned __int64 vaThunk)
{
    unsigned char rgb[16] = { 5, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xc0 };
    FillPCREL60(vaTarget - vaThunk, rgb);
    FileWriteInl(FileWriteHandle, rgb, sizeof(rgb));
}

// Build the trampoline debug symbol of a thunk and a debug fixup for it.  regs: edi=pimage
// @ 0x004500b0
void __stdcall Ia64ThunkDebugInfo(IMAGE* pimage, unsigned __int64 dwlTarget, int isym, unsigned long rvaThunk,
                                  CON* pcon, bool fFixup, unsigned short wExtra)
{
    static bool fInit;
    static bool fBuildTrampSyms;
    unsigned long rvaTarget = (unsigned long)dwlTarget - pimage->ulBaseLo;
    if (!fInit) {
        fInit = true;
        if (pimage->dwDbgFlags & 1) {
            fBuildTrampSyms = true;
            g_tramp.Init((TrampSyms::TRAMP_e)1, 0, 0x10);
        }
    }
    if (fBuildTrampSyms) {
        SEC* psec = pimage->PsecFindIsec((int)(dwlTarget >> 32));
        SEC* psecCon = pcon->pgrp->psec;
        g_tramp.CreateSym(rvaTarget, rvaThunk, psecCon->rva, psec->rva, psecCon->isec, (int)(dwlTarget >> 32));
    }
    if (fFixup)
        SaveDebugFixup(0x15, wExtra, rvaThunk + 1, (unsigned long)dwlTarget - pimage->ulBaseLo);
}

// Find or make a long-branch thunk reaching dwlTarget from rvaFrom; returns its RVA, 0 when there is none.
// regs: eax=pconFrom (the jump-table CON, when linking incrementally)
// @ 0x00450150
unsigned long __stdcall RvaIa64Thunk(IMAGE* pimage, unsigned long rvaFrom, CON* pcon, bool fAbs, int isym,
                                     unsigned __int64 dwlTarget, bool fFixup, unsigned short wExtra)
{
    if (UndefinedSymbols != 0)
        return 0;
    int isecFrom = pcon->pgrp->psec->isec;
    if (fINCR) {
        // incremental: a new thunk goes after what is used in the jump-table contribution
        unsigned long cbPad = pcon->cbPad;
        unsigned long ib = pcon->cb - cbPad;
        unsigned long rvaNext = pcon->rva + ib;
        unsigned long rvaThunk = RvaAlign(rvaNext, IMAGE_SCN_ALIGN_16BYTES);
        unsigned long cbNeed = rvaThunk - rvaNext;
        ib += cbNeed;
        cbNeed += 0x10;
        if (cbPad < cbNeed)
            return 0;
        pcon->cbPad = cbPad - cbNeed;
        if (!fAbs)
            Ia64ThunkDebugInfo(pimage, dwlTarget, isym, rvaThunk, pcon, fFixup, wExtra);
        FileSeek(FileWriteHandle, pcon->ibFile + ib, SEEK_SET);
        Ia64EmitThunk(dwlTarget, (unsigned __int64)rvaThunk + ((unsigned __int64)pimage->ulBaseHi << 32 | pimage->ulBaseLo));
        return rvaThunk;
    }
    for (LONG_BRANCH_REGION* plbr = plbrHead; plbr != NULL; plbr = plbr->plbrNext) {
        unsigned long rvaThunk = plbr->pcon->rva;
        unsigned long dispBias = rvaThunk - rvaFrom + 0x1000000;
        if ((dispBias & 0xfe000000) != 0)
            continue;
        if (plbr->pcon->pgrp->psec->isec != isecFrom)
            continue;
        unsigned long c = plbr->cThunk;
        for (unsigned long i = 0; i < c; i++) {
            if (plbr->rgdwlTarget[i] == dwlTarget) {
                if ((dispBias & 0xfe000000) == 0)
                    return rvaThunk;
            } else {
                rvaThunk += 0x10;
                dispBias += 0x10;
            }
        }
        if (rvaThunk >= rvaFrom && c != plbr->cMax) {
            plbr->rgdwlTarget[c] = dwlTarget;
            plbr->cThunk++;
            if (!fAbs)
                Ia64ThunkDebugInfo(pimage, dwlTarget, isym, rvaThunk, pcon, fFixup, wExtra);
            return rvaThunk;
        }
    }
    return 0;
}

// Write every long-branch thunk of every region into the output file.
// @ 0x00450300
void __stdcall Ia64EmitThunks(IMAGE* pimage)
{
    for (LONG_BRANCH_REGION* plbr = plbrHead; plbr != NULL; plbr = plbr->plbrNext) {
        CON* pcon = plbr->pcon;
        unsigned long dwErr = 0;
        FileSeekSetInl(FileWriteHandle, pcon->ibFile, &dwErr);
        unsigned __int64 vaThunk = ((unsigned __int64)pimage->ulBaseHi << 32 | pimage->ulBaseLo) + pcon->rva;
        for (unsigned long i = 0; i < plbr->cThunk; i++) {
            Ia64EmitThunk(plbr->rgdwlTarget[i], vaThunk);
            vaThunk += 0x10;
        }
    }
}

// Consume a following IMAGE_REL_IA64_ADDEND relocation, if there is one, and return its addend.  regs: eax=pprel edx=pcrel
// @ 0x004503f0
unsigned long __stdcall GetAddend32(_IMAGE_RELOCATION** pprel, unsigned long* pcrel, bool fSave)
{
    if (*pcrel > 1 && (*pprel)[1].Type == REL_IA64_ADDEND) {
        --*pcrel;
        ++*pprel;
        unsigned long ulAddend = (*pprel)->VirtualAddress;
        if (fSave)
            SaveDebugFixup(REL_IA64_ADDEND, 0, ulAddend, (*pprel)->SymbolTableIndex);
        return ulAddend;
    }
    return 0;
}

// Relocations that must not be applied as fixups.  regs: ebx=pcon ebp=
// @ 0x00450430
bool __stdcall FIa64SkipRelocation(CON* pcon, unsigned short wType, bool fNoAddend)
{
    switch (wType) {
    case REL_IA64_ABS:
        return true;
    case REL_IA64_ADDEND:
        if (!fNoAddend)
            return true;
        pcon->Fatal(0x4a3, L"ADDEND");
    case 0xf:
    case 0x1d:
    case 0x1e:
        pcon->Fatal(0x4a6, (unsigned int)wType);
    default:
        if (wType > 0x1f)
            pcon->Fatal(0x4a6, (unsigned int)wType);
        return false;
    }
}

// a wide copy of a symbol's name for an error message, freed at the end of the statement block
struct WSZSYM {
    wchar_t* p;
    WSZSYM(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym) { p = WszDupUtf8(SzSymbol(pcon, psym)); }
    ~WSZSYM() { HeapFree(Heap::hheap, 0, p); }
};

// Apply the IA-64 relocations of one contribution to its raw data.  prel/crel: its relocations; pbRaw: the raw data
// (ibRaw is the file offset of its first byte); rgrvaExtern: incremental, per symbol the RVA of its jump-table thunk.
// @ 0x004504b0
void __stdcall ApplyIa64Fixups(CON* pcon, _IMAGE_RELOCATION* prel, unsigned long crel, unsigned char* pbRaw,
                               COMRefPtr<ICOFFSymTabRW>& psymtab, IMAGE* pimage, unsigned long ibRaw,
                               const unsigned long* rgrvaExtern)
{
    bool fFixed = pimage->fFixed;
    bool fLaa = (pimage->wCharacteristics & 0x20) != 0;
    bool fInDebug = pcon->pgrp->psec == psecDebug;
    bool fSaveFixups = (pimage->dwDbgFlags & 2) != 0 && !fInDebug;
    bool fPdata = pcon->pgrp->psec == psecException;
    unsigned long rvaCon = pcon->rva;

    for (; crel != 0; ++prel, --crel) {
        unsigned short wType = prel->Type;
        if (wType == REL_IA64_ABS)
            continue;
        if (wType == 0xf || wType == 0x1d || wType == 0x1e || wType > 0x1f)
            pcon->Fatal(0x4a6, (unsigned int)wType);
        if (wType == REL_IA64_ADDEND)
            pcon->Fatal(0x4a3, L"ADDEND");

        unsigned long rvaFix = prel->VirtualAddress - ibRaw + rvaCon;
        unsigned long isymTarget = prel->SymbolTableIndex;
        unsigned char* pb = pbRaw + (prel->VirtualAddress - ibRaw);
        COMRefPtr<ICOFFSymRW> psym;
        int isecSym;
        unsigned char bClass;
        unsigned long rvaTarget;
        if (psymtab->GetSymbol(isymTarget, &psym) < 0 || psym->GetSection(&isecSym) < 0 ||
            psym->GetStorageClass(&bClass) < 0 || psym->GetValue(&rvaTarget) < 0)
            pcon->Fatal(0x4d3);

        if (psecException != NULL && isecSym != 0 && psecException->isec == isecSym && !fInDebug) {
            pcon->Error(0x7e8);
            CountFixupError(pimage);
        }
        if (fINCR && !fInDebug && !fPdata && rgrvaExtern[isymTarget] != 0 && (bClass == 2 || bClass == 0x69)) {
            // an external reached through the incremental jump table
            unsigned long rvaExt = rgrvaExtern[isymTarget];
            bool fMark = false;
            switch (wType) {
            case REL_IA64_IMM14: case REL_IA64_IMM22: case REL_IA64_PCREL21B: case REL_IA64_PCREL21M:
            case REL_IA64_PCREL21F: case REL_IA64_PCREL60X: case REL_IA64_PCREL60B: case REL_IA64_PCREL60F:
            case REL_IA64_PCREL60I: case REL_IA64_PCREL60M:
                break;
            case REL_IA64_IMM64: case REL_IA64_LTOFF22:
                if (crel > 1 && prel[1].Type == REL_IA64_ADDEND)
                    fMark = true;
                break;
            case REL_IA64_DIR32: case REL_IA64_DIR32NB:
                if (*(unsigned long*)pb != 0)
                    fMark = true;
                break;
            case REL_IA64_DIR64:
                if (((unsigned long*)pb)[0] != 0 || ((unsigned long*)pb)[1] != 0)
                    fMark = true;
                break;
            default:
                pcon->Fatal(0x4a6, (unsigned int)wType);
            }
            if (fMark)
                MarkExtern_FuncFixup(SzSymbol(pcon, psym), pimage, pcon);
            else
                rvaTarget = rvaExt + pimage->pjmptbl->PconNearestJmpTbl(rvaFix)->rva;
        }
        bool fAbs = isecSym == -1;
        unsigned __int64 vaTarget;
        if (fAbs)
            vaTarget = rvaTarget;
        else
            vaTarget = (unsigned __int64)rvaTarget + ((unsigned __int64)pimage->ulBaseHi << 32 | pimage->ulBaseLo);
        unsigned short wExtra = 0;
        if (fSaveFixups && !fAbs) {
            unsigned long scType;
            if (psym->GetType(&scType) < 0)
                pcon->Fatal(0x4d3);
            wExtra = WExtraFromScType(bClass, (unsigned short)scType);
            if (pextGp != NULL && rvaTarget == pextGp->rva && (bClass == 2 || bClass == 0x69)) {
                if (strcmp(SzSymbol(pcon, psym), "_gp") == 0)
                    wExtra |= 1;
            }
            if (!fPdata)
                SaveDebugFixup(wType, wExtra, rvaFix, rvaTarget);
            else
                pimage->ppdata->SaveDebugFixup(wType, wExtra, rvaFix - rvaCon, rvaTarget);
        }

        unsigned long slot;
        unsigned char* pbBundle;
        switch (wType) {
        case REL_IA64_IMM14:
        case REL_IA64_IMM22:
            slot = rvaFix & 0xf;
            if (slot > 2)
                pcon->Fatal(0x4c9);
            pbBundle = pb - slot;
            if (!fAbs && !fFixed) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d9, wsz.p);
                CountFixupError(pimage);
                break;
            }
            rvaTarget += GetAddend32(&prel, &crel, fSaveFixups && !fAbs);
            if (wType == REL_IA64_IMM14) {
                if (((rvaTarget + 0x2000) & 0xffffc000) != 0) {
                    WSZSYM wsz(pcon, psym);
                    pcon->Error(0x7dd, L"IMM14", wsz.p);
                    CountFixupError(pimage);
                }
                FillIMM14(rvaTarget, pbBundle, slot);
            } else {
                if (((rvaTarget + 0x200000) & 0xffc00000) != 0) {
                    WSZSYM wsz(pcon, psym);
                    pcon->Error(0x7dd, L"IMM22", wsz.p);
                    CountFixupError(pimage);
                }
                FillIMM22(rvaTarget, pbBundle, slot);
            }
            break;
        case REL_IA64_IMM64:
            if ((rvaFix & 0xf) != 1)
                pcon->Fatal(0x4c9);
            {
                long lAddend = (long)GetAddend32(&prel, &crel, fSaveFixups && !fAbs);
                FillIMM64(vaTarget + (__int64)lAddend, pb);
            }
            if (!fAbs && !fFixed)
                StoreBaseRelocation(9, rvaFix, 0, isecSym, false);
            break;
        case REL_IA64_DIR32: {
            unsigned long dwOld = *(unsigned long*)pb;
            *(unsigned long*)pb = (unsigned long)vaTarget + dwOld;
            if (!fAbs) {
                if (fLaa && (!fFixed || !FValid32BitTarget(vaTarget + (__int64)(long)dwOld))) {
                    WSZSYM wsz(pcon, psym);
                    pcon->Error(0x7e1, L"DIR32", wsz.p);
                    CountFixupError(pimage);
                }
                if (!fFixed)
                    StoreBaseRelocation(3, rvaFix, 0, isecSym, false);
            }
            break;
        }
        case REL_IA64_DIR64:
            *(unsigned __int64*)pb += vaTarget;
            if (!fAbs && !fFixed)
                StoreBaseRelocation(0xa, rvaFix, 0, isecSym, false);
            break;
        case REL_IA64_PCREL21B:
        case REL_IA64_PCREL21M:
        case REL_IA64_PCREL21F:
            slot = rvaFix & 0xf;
            if (slot > 2)
                pcon->Fatal(0x4c9);
            rvaFix -= slot;
            pbBundle = pb - slot;
            if (fAbs && !fFixed) {
                WSZSYM wsz(pcon, psym);
                unsigned short cb; bool f;
                pcon->Error(0x7e0, wsz.p, SzIa64RelocationType(wType, &cb, &f));
                CountFixupError(pimage);
                break;
            }
            if ((rvaTarget & 0xf) != 0) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d8, wsz.p);
                CountFixupError(pimage);
                rvaTarget &= ~0xf;
            }
            rvaTarget -= rvaFix;
            if (((rvaTarget + 0x1000000) & 0xfe000000) != 0) {
                // too far: go through a long-branch thunk
                unsigned short cb; bool f;
                const wchar_t* szType = SzIa64RelocationType(wType, &cb, &f);
                unsigned long rvaThunk = RvaIa64Thunk(pimage, rvaFix, pcon, fAbs, isymTarget, vaTarget, fSaveFixups, wExtra);
                if (rvaThunk != 0) {
                    rvaTarget = rvaThunk - rvaFix;
                    if (((rvaTarget + 0x1000000) & 0xfe000000) == 0) {
                        if (g_fVerbose && !FWarningAsError(0)) {
                            WSZSYM wsz(pcon, psym);
                            pcon->Warning(0x107b, szType, wsz.p);
                        }
                    } else {
                        WSZSYM wsz(pcon, psym);
                        pcon->Error(0x7dd, szType, wsz.p);
                        CountFixupError(pimage);
                    }
                } else {
                    WSZSYM wsz(pcon, psym);
                    pcon->Error(0x7dd, szType, wsz.p);
                    CountFixupError(pimage);
                }
            }
            if (wType == REL_IA64_PCREL21B)
                FillPCREL21B(rvaTarget, pbBundle, slot);
            else if (wType == REL_IA64_PCREL21M)
                FillPCREL21M(rvaTarget, pbBundle, slot);
            else if (wType == REL_IA64_PCREL21F)
                FillPCREL21F(rvaTarget, pbBundle, slot);
            break;
        case REL_IA64_GPREL22:
            if (pextGp->isec == -1) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
                break;
            }
            if (!fAbs && rvaShortLo <= rvaTarget && rvaTarget < rvaShortHi) {
                slot = rvaFix & 0xf;
                if (slot > 2)
                    pcon->Fatal(0x4c9);
                pbBundle = pb - slot;
                rvaTarget += GetAddend32(&prel, &crel, fSaveFixups) - pextGp->ibValue;
                if (((rvaTarget + 0x200000) & 0xffc00000) != 0) {
                    WSZSYM wszSec(pcon, psym);                       // (the section's name, then the symbol's)
                    wchar_t* wszSecName = WszDupUtf8(SzNameFromISec(pimage, isecSym));
                    pcon->Error(0x7d4, wszSec.p, wszSecName);
                    HeapFree(Heap::hheap, 0, wszSecName);
                    CountFixupError(pimage);
                }
                FillIMM22(rvaTarget, pbBundle, slot);
            } else {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
            }
            break;
        case REL_IA64_LTOFF22: {
            slot = rvaFix & 0xf;
            if (slot > 2)
                pcon->Fatal(0x4c9);
            pbBundle = pb - slot;
            long lAddend = (long)GetAddend32(&prel, &crel, fSaveFixups && !fAbs);
            if (pextGp->isec == -1) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
                break;
            }
            vaTarget += (__int64)lAddend;
            unsigned long ibEntry;
            bool fNew;
            if (bClass == 2 || bClass == 0x69) {
                EXTERNAL* pext = pimage->pst->SearchExternSz(SzSymbol(pcon, psym));
                pimage->ptoc->SetTOCEntry(pext, lAddend, vaTarget, &ibEntry, &fNew);
            } else {
                pimage->ptoc->SetTOCEntry(pcon->pmod, lAddend, isymTarget, vaTarget, &ibEntry, &fNew);
            }
            if (fNew && !fAbs && !fFixed)
                StoreBaseRelocation(0xa, pimage->pconLink->rva + ibEntry, 0, isecSym, false);
            FillIMM22(pimage->pconLink->rva - pextGp->rva + ibEntry, pbBundle, slot);
            break;
        }
        case REL_IA64_SECTION:
            if (isecSym < 1) {
                if (fAbs)
                    *(unsigned short*)pb += pimage->cSec + 1;
            } else {
                *(unsigned short*)pb += (unsigned short)isecSym;
            }
            break;
        case REL_IA64_SECREL22:
        case REL_IA64_SECREL64I:
        case REL_IA64_SECREL32: {
            bool fAdd = false;
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isecSym);
                if (psec != NULL)
                    rvaTarget -= psec->rva;
            } else if (fInDebug && wType == REL_IA64_SECREL32) {
                fAdd = true;
            } else {
                WSZSYM wsz(pcon, psym);
                unsigned short cb; bool f;
                pcon->Error(0x7e0, wsz.p, SzIa64RelocationType(wType, &cb, &f));
                CountFixupError(pimage);
            }
            if (!fAdd && wType != REL_IA64_SECREL32) {
                slot = rvaFix & 0xf;
                pbBundle = pb - slot;
                rvaTarget += GetAddend32(&prel, &crel, fSaveFixups && !fAbs);
                if (wType == REL_IA64_SECREL22) {
                    if (slot > 2)
                        pcon->Fatal(0x4c9);
                    if (((rvaTarget + 0x200000) & 0xffc00000) != 0) {
                        WSZSYM wsz(pcon, psym);
                        pcon->Error(0x7dd, L"SECREL22", wsz.p);
                        CountFixupError(pimage);
                    }
                    FillIMM22(rvaTarget, pbBundle, slot);
                } else {
                    if (slot != 1)
                        pcon->Fatal(0x4c9);
                    FillIMM64((unsigned __int64)rvaTarget, pbBundle);
                }
                break;
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        }
        case REL_IA64_DIR32NB:
            if (fAbs) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"DIR32NB");
                CountFixupError(pimage);
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        case REL_IA64_SREL14:
        case REL_IA64_SREL22:
        case REL_IA64_SREL32:
        case REL_IA64_UREL32:
            GetAddend32(&prel, &crel, fSaveFixups && !fAbs);
            break;
        case REL_IA64_PCREL60X:
        case REL_IA64_PCREL60B:
        case REL_IA64_PCREL60F:
        case REL_IA64_PCREL60I:
        case REL_IA64_PCREL60M: {
            if ((rvaFix & 0xf) != 1)
                pcon->Fatal(0x4c9);
            rvaFix -= 1;
            pbBundle = pb - 1;
            if ((pbBundle[0] & 0x1e) != 4 || (pb[0xe] & 0xe0) != 0xc0) {
                unsigned short cb; bool f;
                SzIa64RelocationType(wType, &cb, &f);
                pcon->Fatal(0x4fe);
            }
            if (fAbs && !fFixed) {
                WSZSYM wsz(pcon, psym);
                unsigned short cb; bool f;
                pcon->Error(0x7e0, wsz.p, SzIa64RelocationType(wType, &cb, &f));
                CountFixupError(pimage);
                break;
            }
            if ((rvaTarget & 0xf) != 0) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d8, wsz.p);
                CountFixupError(pimage);
                rvaTarget &= ~0xf;
            }
            rvaTarget -= rvaFix;
            if (wType == REL_IA64_PCREL60X || ((rvaTarget + 0x1000000) & 0xfe000000) != 0) {
                FillPCREL60((__int64)(int)rvaTarget, pbBundle);
                break;
            }
            // near enough: turn the MLX bundle into a bundle with a plain branch in slot 2
            unsigned long* pdw = (unsigned long*)pbBundle;
            pbBundle[0] &= 0xe1;
            pbBundle[0xf] &= 0x7f;
            unsigned char bTemplate = pbBundle[0];
            unsigned long dw2 = pdw[2] & 0xff800000;
            switch (wType) {
            case REL_IA64_PCREL60B: bTemplate |= 0x12; dw2 |= 0x100000; break;
            case REL_IA64_PCREL60F: bTemplate |= 0x1c; dw2 |= 0x200; break;
            case REL_IA64_PCREL60I: bTemplate |= 0x10; dw2 |= 0x200; break;
            case REL_IA64_PCREL60M: bTemplate |= 0x18; dw2 |= 0x200; break;
            }
            pbBundle[0] = bTemplate;
            pdw[1] &= 0x3fff;
            pdw[2] = dw2;
            FillPCREL21B(rvaTarget, pbBundle, 2);
            break;
        }
        case REL_IA64_IMMGPREL64:
            if (pextGp->isec == -1 || fAbs) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
                break;
            }
            if ((rvaFix & 0xf) != 1)
                pcon->Fatal(0x4c9);
            {
                long lAddend = (long)GetAddend32(&prel, &crel, fSaveFixups);
                FillIMM64((__int64)lAddend + ((__int64)rvaTarget - (__int64)pextGp->ibValue), pb);
            }
            break;
        case REL_IA64_TOKEN: {
            unsigned int tk = TkFromCoffSym(pcon, psym.p);
            MOD* pmodOrig = PmodOrig(psym.p, psym.p);
            unsigned int tkNew;
            if (!pmodOrig->mapTk.map(tk, &tkNew))
                pcon->Fatal(1000);
            *(unsigned int*)pb = tkNew;
            break;
        }
        case REL_IA64_GPREL32:
            if (pextGp->isec == -1) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
            } else if (!fAbs) {
                *(unsigned long*)pb += rvaTarget - pextGp->ibValue;
            } else {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
            }
            break;
        }
    }
}


// Fill the encoding table: the fields' widths/positions are fixed by the IA-64 instruction formats; the per-slot
// placement is derived (a bundle is 5 bits of template + 3 slots of 41 bits).
// @ 0x004517d0
void __stdcall InitTblEncInfo(void)
{
    rgencfld[ 0].cbit = 7;   // 0x4b2148
    rgencfld[ 0].ibit = 13;   // 0x4b214c
    rgencfld[ 0].adj = 0;   // 0x4b2150
    rgencfld[ 1].cbit = 6;   // 0x4b2190
    rgencfld[ 1].ibit = 27;   // 0x4b2194
    rgencfld[ 1].adj = 7;   // 0x4b2198
    rgencfld[ 2].cbit = 1;   // 0x4b21d8
    rgencfld[ 2].ibit = 36;   // 0x4b21dc
    rgencfld[ 2].adj = 13;   // 0x4b21e0
    rgencfld[ 3].cbit = 7;   // 0x4b2220
    rgencfld[ 3].ibit = 13;   // 0x4b2224
    rgencfld[ 3].adj = 0;   // 0x4b2228
    rgencfld[ 4].cbit = 9;   // 0x4b2268
    rgencfld[ 4].ibit = 27;   // 0x4b226c
    rgencfld[ 4].adj = 7;   // 0x4b2270
    rgencfld[ 5].cbit = 5;   // 0x4b22b0
    rgencfld[ 5].ibit = 22;   // 0x4b22b4
    rgencfld[ 5].adj = 16;   // 0x4b22b8
    rgencfld[ 6].cbit = 1;   // 0x4b22f8
    rgencfld[ 6].ibit = 36;   // 0x4b22fc
    rgencfld[ 6].adj = 21;   // 0x4b2300
    rgencfld[ 7].cbit = 7;   // 0x4b2340
    rgencfld[ 7].ibit = 13;   // 0x4b2344
    rgencfld[ 7].adj = 0;   // 0x4b2348
    rgencfld[ 8].cbit = 9;   // 0x4b2388
    rgencfld[ 8].ibit = 27;   // 0x4b238c
    rgencfld[ 8].adj = 7;   // 0x4b2390
    rgencfld[ 9].cbit = 5;   // 0x4b23d0
    rgencfld[ 9].ibit = 22;   // 0x4b23d4
    rgencfld[ 9].adj = 16;   // 0x4b23d8
    rgencfld[10].cbit = 1;   // 0x4b2418
    rgencfld[10].ibit = 21;   // 0x4b241c
    rgencfld[10].adj = 21;   // 0x4b2420
    rgencfld[11].cbit = 1;   // 0x4b2460
    rgencfld[11].ibit = 36;   // 0x4b2464
    rgencfld[11].adj = 31;   // 0x4b2468
    rgencfld[12].cbit = 10;   // 0x4b24a8
    rgencfld[12].ibit = 0;   // 0x4b24ac
    rgencfld[12].adj = 22;   // 0x4b24b0
    rgencfld[13].cbit = 31;   // 0x4b24f0
    rgencfld[13].ibit = 10;   // 0x4b24f4
    rgencfld[13].adj = 0;   // 0x4b24f8
    rgencfld[14].cbit = 7;   // 0x4b2538
    rgencfld[14].ibit = 6;   // 0x4b253c
    rgencfld[14].adj = 4;   // 0x4b2540
    rgencfld[15].cbit = 13;   // 0x4b2580
    rgencfld[15].ibit = 20;   // 0x4b2584
    rgencfld[15].adj = 11;   // 0x4b2588
    rgencfld[16].cbit = 1;   // 0x4b25c8
    rgencfld[16].ibit = 36;   // 0x4b25cc
    rgencfld[16].adj = 24;   // 0x4b25d0
    rgencfld[17].cbit = 20;   // 0x4b2610
    rgencfld[17].ibit = 13;   // 0x4b2614
    rgencfld[17].adj = 4;   // 0x4b2618
    rgencfld[18].cbit = 1;   // 0x4b2658
    rgencfld[18].ibit = 36;   // 0x4b265c
    rgencfld[18].adj = 24;   // 0x4b2660
    rgencfld[19].cbit = 20;   // 0x4b26a0
    rgencfld[19].ibit = 6;   // 0x4b26a4
    rgencfld[19].adj = 4;   // 0x4b26a8
    rgencfld[20].cbit = 1;   // 0x4b26e8
    rgencfld[20].ibit = 36;   // 0x4b26ec
    rgencfld[20].adj = 24;   // 0x4b26f0
    rgencfld[21].cbit = 20;   // 0x4b2730
    rgencfld[21].ibit = 13;   // 0x4b2734
    rgencfld[21].adj = 4;   // 0x4b2738
    rgencfld[22].cbit = 1;   // 0x4b2778
    rgencfld[22].ibit = 36;   // 0x4b277c
    rgencfld[22].adj = 31;   // 0x4b2780
    rgencfld[23].cbit = 31;   // 0x4b27c0
    rgencfld[23].ibit = 10;   // 0x4b27c4
    rgencfld[23].adj = 0;   // 0x4b27c8
    rgencfld[24].cbit = 8;   // 0x4b2808
    rgencfld[24].ibit = 2;   // 0x4b280c
    rgencfld[24].adj = 24;   // 0x4b2810
    for (int k = 0; k < 25; k++) {
        ENCFIELD* pf = &rgencfld[k];
        for (int is = 0, ibSlot = 0; ibSlot < 0x7b; is++, ibSlot += 0x29) {
            int ibit = ibSlot + 5 + pf->ibit;
            int ibitDw = ibit & 0x1f;
            ENCSLOT* pe = &pf->slot[is];
            pe->iword = ibit >> 5;
            pe->shift = ibitDw - pf->adj;
            pe->mask = ((1 << (pf->cbit & 0x1f)) - 1) << ibitDw;
            int ibitEnd = pf->cbit + ibitDw;
            if (ibitEnd < 0x21) {
                pe->shift2 = 0;
                pe->mask2 = 0;
            } else {
                ibitEnd -= 0x20;
                pe->shift2 = (pf->cbit - ibitEnd) + pf->adj;
                pe->mask2 = (1 << (ibitEnd & 0x1f)) - 1;
            }
        }
    }
}

// How many of the last 0x40 bytes of a page need adjusting for dynamic base: pick the offset into the page where the
// fewest DIR32/DIR64 relocations (which must not straddle a bundle) fall.
// @ 0x00451a90
unsigned long __stdcall CbIa64AdjustForDynamicBase(unsigned long ulBase, unsigned long cStep, _IMAGE_RELOCATION* prel,
                                                    unsigned long crel)
{
    unsigned int rgc[0x48];
    rgc[0] = 0;
    memset(&rgc[1], 0, 0x11c);
    for (; crel != 0; crel--, prel++) {
        int cb;
        if (prel->Type == REL_IA64_DIR32)
            cb = 4;
        else if (prel->Type == REL_IA64_DIR64)
            cb = 8;
        else
            continue;
        if (ulBase < prel->VirtualAddress + 0x40 + cb) {
            int ib = (int)(((prel->VirtualAddress - ulBase + 0x40 + cb) & 0xfff) - cb);
            if (ib + cb > 0 && ib < 0x41) {
                for (int j = 1; j < 4 + (cb == 8 ? 4 : 0); j++)
                    if (ib + j >= 0)
                        rgc[ib + j]++;
            }
        }
    }
    unsigned long cbBest = 0;
    unsigned int cMin = 0xffffffff;
    unsigned int i = 0;
    do {
        if (rgc[i] <= cMin) {
            cbBest = 0x40 - i;
            cMin = rgc[i];
        }
        i += cStep;
    } while (i < 0x41);
    return cbBest;
}

// Machine-specific setup: default section alignment, stack/heap sizes, the fixup hooks, the link table.  regs: eax=pimage
// @ 0x00451bb0
void __stdcall Ia64LinkerInit(IMAGE* pimage, bool* pfInit)
{
    if (pimage->wSubsystem == 0xd)
        pimage->cbSecAlign = 0x80;
    else if ((pimage->dwOpt & 1) == 0)
        pimage->cbSecAlign = 0x2000;
    if (pimage->fStackSize == 0 || pimage->fStackSize == 2) {
        if (pimage->fStackSize == 0) {
            pimage->cbStackCommitLo = 0x4000;
            pimage->cbStackReserveLo = 0x400000;
        } else {
            pimage->cbStackReserveLo = 0x4000;
            pimage->cbStackCommitLo = 0x4000;
        }
        pimage->cbStackCommitHi = 0;
        pimage->cbStackReserveHi = 0;
    }
    if (pimage->fHeapSize == 0 || pimage->fHeapSize == 2) {
        if (pimage->fHeapSize == 2) {
            pimage->cbHeapReserveLo = 0x2000;
            pimage->cbHeapReserveHi = 0;
        }
        pimage->cbHeapCommitHi = 0;
        pimage->cbHeapCommitLo = 0x2000;
    }
    if (Tool == TOOL_5) {
        pimage->ptoc->cbEntry = 8;
        pimage->ptoc->wMachine = 0x200;
    }
    *pfInit = true;
    ApplyFixups = ApplyIa64Fixups;
    pfnCbAdjustForDynamicBase = CbIa64AdjustForDynamicBase;
    FSkipRelocation = FIa64SkipRelocation;
    Ia64CreateLinkTable(pimage);
    InitTblEncInfo();
    pimage->fIa64 = true;
    if (pimage->wSubsystem != 0xd && pimage->cbSecAlign < 0x2000) {
        fImageMappedAsFile = true;
        pimage->cbFileAlign = pimage->cbSecAlign;
    }
}

// The name of a relocation type; *pcb is the size of the field it patches (when that is a plain integer) and *pfReal is
// false for the pseudo-relocations ABS and ADDEND.
// @ 0x00451cc0
const unsigned short* __stdcall SzIa64RelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal)
{
    *pfReal = true;
    switch (wType) {
    case REL_IA64_ABS:        *pcb = 0; *pfReal = false; return L"ABS";
    case REL_IA64_IMM14:      *pcb = 0; return L"IMM14";
    case REL_IA64_IMM22:      *pcb = 0; return L"IMM22";
    case REL_IA64_IMM64:      *pcb = 0; return L"IMM64";
    case REL_IA64_DIR32:      *pcb = 4; return L"DIR32";
    case REL_IA64_DIR64:      *pcb = 8; return L"DIR64";
    case REL_IA64_PCREL21B:   *pcb = 0; return L"PCREL21B";
    case REL_IA64_PCREL21M:   *pcb = 0; return L"PCREL21M";
    case REL_IA64_PCREL21F:   *pcb = 0; return L"PCREL21F";
    case REL_IA64_GPREL22:    *pcb = 0; return L"GPREL22";
    case REL_IA64_LTOFF22:    *pcb = 0; return L"LTOFF22";
    case REL_IA64_SECTION:    *pcb = 2; return L"SECTION";
    case REL_IA64_SECREL22:   *pcb = 0; return L"SECREL22";
    case REL_IA64_SECREL64I:  *pcb = 0; return L"SECREL64I";
    case REL_IA64_SECREL32:   *pcb = 4; return L"SECREL32";
    case REL_IA64_DIR32NB:    *pcb = 4; return L"DIR32NB";
    case REL_IA64_SREL14:     *pcb = 0; return L"SREL14";
    case REL_IA64_SREL22:     *pcb = 0; return L"SREL22";
    case REL_IA64_SREL32:     *pcb = 4; return L"SREL32";
    case REL_IA64_UREL32:     *pcb = 4; return L"UREL32";
    case REL_IA64_PCREL60X:   *pcb = 0; return L"PCREL60X";
    case REL_IA64_PCREL60B:   *pcb = 0; return L"PCREL60B";
    case REL_IA64_PCREL60F:   *pcb = 0; return L"PCREL60F";
    case REL_IA64_PCREL60I:   *pcb = 0; return L"PCREL60I";
    case REL_IA64_PCREL60M:   *pcb = 0; return L"PCREL60M";
    case REL_IA64_IMMGPREL64: *pcb = 0; return L"IMMGPREL64";
    case REL_IA64_TOKEN:      *pcb = 4; return L"TOKEN";
    case REL_IA64_GPREL32:    *pcb = 4; return L"GPREL32";
    case REL_IA64_ADDEND:     *pcb = 0; *pfReal = false; return L"ADDEND";
    default:                  *pcb = 0; return NULL;
    }
}

// Number of set bits in the long-branch target bit vector.  regs: eax=bv (the length is the global cdwLBrBVLen)
// @ 0x00451f60
unsigned long __stdcall CountLongBranch(void* pbv, unsigned long cdw)
{
    unsigned long c = 0;
    unsigned long* pdw = (unsigned long*)pbv;
    for (unsigned long n = cdwLBrBVLen; n != 0; n--) {
        unsigned long dw = *pdw++;
        if (dw != 0) {
            dw = dw - (dw >> 1 & 0x55555555);
            dw = (dw >> 2 & 0x33333333) + (dw & 0x33333333);
            dw = (dw >> 4 & 0x0f0f0f0f) + (dw & 0x0f0f0f0f);
            dw = dw + (dw >> 8);
            c += (dw >> 16) + dw & 0xff;
        }
    }
    return c;
}

// Pass 1 over a contribution's relocations: count the base relocations (DIR32/DIR64/IMM64/LTOFF22 TOC entries), mark
// long-branch targets (PCREL21 to another section) and gp-relative symbols, note misaligned DIR32/DIR64 fields.
// isecCon: the section of the contribution.
// @ 0x00451fd0
unsigned long __stdcall CIa64BaseRelocs(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, unsigned long ibRaw,
                                         _IMAGE_RELOCATION* prel, unsigned long crel, unsigned long isecCon)
{
    unsigned long cBase = 0;
    bool fMisaligned = false;
    bool fLbrInit = false;
    unsigned long cbAlign = (pcon->flags & 8) != 0 ? 1 : RvaAlign(1, pcon->flags);

    if (crel != 0) {
        do {
            unsigned short wType = prel->Type;
            if (wType > 0x1f || wType == 0xf || wType == 0x1d || wType == 0x1e)
                pcon->Fatal(0x4a6, (unsigned int)wType);
            if (wType != REL_IA64_ABS && wType != REL_IA64_ADDEND) {
                unsigned long isymTarget = prel->SymbolTableIndex;
                COMRefPtr<ICOFFSymRO> psym;
                int isecSym;
                unsigned char bClass;
                if (psymtab->GetSymbol(isymTarget, &psym) < 0 || psym->GetStorageClass(&bClass) < 0 ||
                    psym->GetSection(&isecSym) < 0)
                    pcon->Fatal(0x4d3);
                const char* szName;
                {
                    COMRefPtr<ICOFFName> pname;
                    unsigned long cch;
                    if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szName, &cch) < 0)
                        pcon->Fatal(0x4d3);
                    if (bClass == 0xe)
                        pcon->Fatal(0x4a2, WszDupUtf8(szName));
                    if (pimage->FBuildGraph())
                        ProcessRelocForTCE(pcon, psymtab, prel);
                    unsigned long dRva = prel->VirtualAddress - ibRaw;
                    switch (wType) {
                    case REL_IA64_IMM14: case REL_IA64_IMM22: case REL_IA64_SECREL22: case REL_IA64_SECREL64I:
                    case REL_IA64_SECREL32: case REL_IA64_IMMGPREL64:
                        if (crel > 1 && prel[1].Type == REL_IA64_ADDEND) {
                            crel--;
                            prel++;
                        }
                        break;
                    case REL_IA64_IMM64:
                        if (crel > 1 && prel[1].Type == REL_IA64_ADDEND) {
                            crel--;
                            prel++;
                        }
                        cBase += 1;
                        break;
                    case REL_IA64_DIR32:
                        cBase++;
                        if (cbAlign < 4 || (dRva & 3) != 0)
                            fMisaligned = true;
                        break;
                    case REL_IA64_DIR64:
                        cBase++;
                        if (cbAlign < 8 || (dRva & 7) != 0)
                            fMisaligned = true;
                        break;
                    case REL_IA64_PCREL21B: case REL_IA64_PCREL21M: case REL_IA64_PCREL21F:
                        if (isecCon != (unsigned long)isecSym) {
                            if (!fLbrInit) {
                                memset(bvLBrTarget, 0, cdwLBrBVLen * 4);
                                if (fINCR)
                                    memset(bvLBrStaticTarget, 0, cdwLBrBVLen * 4);
                                fLbrInit = true;
                            }
                            void* bv = (fINCR && bClass == 3) ? bvLBrStaticTarget : bvLBrTarget;
                            bv_setAndReadBit(bv, isymTarget);
                            if (pimage->fLbrOpt) {
                                unsigned long ulValue;
                                if (psym->GetValue(&ulValue) < 0)
                                    pcon->Fatal(0x4d3);
                                CollectLongBranchRecord(pcon, bClass, prel, isecSym, szName, ulValue);
                            }
                        }
                        break;
                    case REL_IA64_GPREL22:
                        if (crel > 1 && prel[1].Type == REL_IA64_ADDEND) {
                            crel--;
                            prel++;
                        }
                        bv_setAndReadBit(bvGprel, isymTarget);
                        break;
                    case REL_IA64_LTOFF22: {
                        unsigned long ulAddend = 0;
                        if (crel > 1 && prel[1].Type == REL_IA64_ADDEND) {
                            crel--;
                            prel++;
                            ulAddend = prel->VirtualAddress;
                        }
                        unsigned long cbEntry;
                        if (bClass == 2 || bClass == 0x69) {
                            EXTERNAL* pext = pimage->pst->LookupExternSz(szName, NULL, isymTarget);
                            pimage->ptoc->ReserveTOCEntry(pext, ulAddend, &cbEntry);
                        } else {
                            pimage->ptoc->ReserveTOCEntry(pcon->pmod, ulAddend, isymTarget, &cbEntry);
                        }
                        cBase += cbEntry;
                        break;
                    }
                    }
                }
            }
            prel++;
        } while (--crel != 0);
        if (fLbrInit) {
            pcon->ibFile += CountLongBranch(bvLBrTarget, cdwLBrBVLen);
            if (fINCR)
                pcon->cLbrStatic += CountLongBranch(bvLBrStaticTarget, cdwLBrBVLen);
        }
    }
    pcon->bFlags35 = (pcon->bFlags35 & ~2) | (fMisaligned ? 2 : 0);
    return cBase;
}

// The short-data range the gp covers: the .sdata-style sections (IMAGE_SCN_GPREL), and gp = its start + 2 MB.
// @ 0x004524a0
void IMAGE::CalcShortSection(void)
{
    if (clrType < 2 || (!fClrPure && !fClrIl)) {
        rvaShortHi = 0;
        rvaShortLo = 0;
        SEC* psec = NULL;
        for (;;) {
            SEC* psecNext = psec == NULL ? psecFirst : psec->psecNext;
            if (psecNext == NULL)
                break;
            psec = psecNext;
            if ((psec->flags & 0x8000) != 0 && psec->cbVirt != 0) {
                if (rvaShortLo == 0)
                    rvaShortLo = psec->rva;
                rvaShortHi = psec->rva + psec->cbVirt;
            }
        }
        if (rvaShortLo == 0) {
            pextGp->rva = 0;
            pextGp->ibValue = 0;
            return;
        }
        pextGp->ibValue = rvaShortLo + 0x200000;
        pextGp->rva = rvaShortLo + 0x200000;
    }
}

// The link table's size is the TOC's; incrementally it gets 20% slack.  regs: ecx=pimage
// @ 0x00452540
void __stdcall Ia64UpdateLinkTable(IMAGE* pimage)
{
    unsigned long cb = pimage->ptoc->cbEntry * pimage->ptoc->cEntries;
    if (cb != 0) {
        pimage->pconLink->cb = cb;
        if (fINCR) {
            pimage->pconLink->cbPad = pimage->pconLink->cb * 0x14 / 100;
            pimage->pconLink->cb += pimage->pconLink->cbPad;
        }
    }
}

// Make the contribution that holds the link table.  regs: esi=pimage
// @ 0x00452590
void __stdcall Ia64CreateLinkTable(IMAGE* pimage)
{
    if (!fINCR || !fIncrDbFile) {
        CON* pcon = pimage->PconNew((MOD*)pimage, pimage->pmodLinker, ".srdata", 0x40408040, 0);
        pimage->pconLink = pcon;
        if (pimage->fOptRef || pimage->fIcf)
            InitNodePcon(pimage, pcon, "<IA64 link table>", true);
    }
}

// Emit the link table (TOC) into the image.  regs: esi=pimage (the int argument is dropped: the callee reads the global)
// @ 0x004525f0
void __stdcall Ia64WriteLinkTable(IMAGE* pimage, int fd)
{
    if (pimage->ptoc->cbEntry * pimage->ptoc->cEntries != 0) {
        pimage->ptoc->EmitTOC(FileWriteHandle, pimage->pconLink->ibFile);
        if (!fINCR)
            pimage->ptoc->Reset();
    }
}

// Read the unwind info at file offset ib of fd into a heap block; *ppinfo is NULL for a version other than 3.
// regs: ecx=ib ebx=pbuf (an 8-byte header buffer)
// @ 0x00452630
bool __stdcall FLoadIa64UnwindInfo(int fd, unsigned long ib, LINKER_UNWIND_INFO_IA64* phdr, LINKER_UNWIND_INFO_IA64** ppinfo)
{
    unsigned long dwErr = 0;
    FileSeekSetInl(fd, ib, &dwErr);
    FileReadInl(fd, phdr, 8);
    if (phdr->wVersion != 3) {
        *ppinfo = NULL;
        return true;
    }
    unsigned long cb = phdr->cdw * 8 + ((phdr->wFlags & 3) != 0 ? 8 : 0);
    LINKER_UNWIND_INFO_IA64* pinfo = (LINKER_UNWIND_INFO_IA64*)PvAllocInl(cb + 8);
    pinfo->wVersion = phdr->wVersion;
    pinfo->wFlags = phdr->wFlags;
    pinfo->cdw = phdr->cdw;
    FileReadInl(fd, pinfo + 1, cb);
    *ppinfo = pinfo;
    return true;
}

// @ 0x004527a0
unsigned __int64 __stdcall DwlDecodeULEB128(const unsigned char* pb)
{
    unsigned __int64 dwl = 0;
    unsigned int cShift = 0;
    unsigned char b;
    do {
        b = *pb++;
        dwl += (unsigned __int64)(b & 0x7f) << cShift;
        cShift += 7;
    } while ((b & 0x80) != 0);
    return dwl;
}

// @ 0x004527f0
unsigned int __stdcall CbULEB128(const unsigned char* pb)
{
    unsigned int cb = 0;
    unsigned char b;
    do {
        b = *pb & 0x80;
        cb++;
        pb++;
    } while (b != 0);
    return cb;
}

// print one byte of a dump row: 4 bytes a row, the description (szFmt, va) after the 4th byte
static __forceinline void DumpByteRow(const unsigned char*& pb, unsigned int& cb, bool& fIndent, const wchar_t* szFmt, va_list va)
{
    if (fIndent)
        InfoPrintf(L"    ");
    fIndent = false;
    InfoPrintf(L"%02X ", *pb);
    cb++;
    pb++;
    if (cb == 4) {
        InfoPrintf(L" ");
        if (InfoStream == NULL)
            _vcwprintf(szFmt, va);
        else
            vfwprintf(InfoStream, szFmt, va);
    }
    if ((cb & 3) == 0) {
        InfoPutc(L'\n');
        fIndent = true;
    }
}

// Hex-dump an unwind descriptor: cbFixed bytes, then cULEB ULEB128 numbers, four bytes to a row; the description
// (szFmt with the varargs) follows the fourth byte.  Returns the descriptor's size.  regs: ecx=pb eax=cbFixed
// @ 0x00452810
unsigned int __cdecl CbDumpBytes(const unsigned char* pb, unsigned int cbFixed, unsigned int cULEB, const unsigned short* szFmt, ...)
{
    va_list va;
    va_start(va, szFmt);
    unsigned int cb = 0;
    bool fIndent = false;
    for (unsigned int i = cbFixed; i != 0; i--)
        DumpByteRow(pb, cb, fIndent, szFmt, va);
    while (cULEB-- != 0) {
        while ((*pb & 0x80) != 0)
            DumpByteRow(pb, cb, fIndent, szFmt, va);
        DumpByteRow(pb, cb, fIndent, szFmt, va);
    }
    if (cb < 4) {
        for (unsigned int i = cb; i < 4; i++)
            InfoPrintf(L"   ");
        InfoPrintf(L" ");
        if (InfoStream == NULL)
            _vcwprintf(szFmt, va);
        else
            vfwprintf(InfoStream, szFmt, va);
    } else if ((cb & 3) == 0) {
        return cb;
    }
    InfoPutc(L'\n');
    return cb;
}

// unwind descriptor name tables (ia64.obj's .rdata, 0x40c718 ...)
static const wchar_t* const rgszP3[12] = { L"psp_gr", L"rp_gr", L"pfs_gr", L"preds_gr", L"unat_gr", L"lc_gr", L"rp_br",
                                           L"rnat_gr", L"bsp_gr", L"bspstore_gr", L"fpsr_gr", L"priunat_gr" };
static const wchar_t* const rgszP6[2] = { L"fr_mem", L"gr_mem" };
struct UWNAME { const wchar_t* sz; unsigned long fl; };      // fl: 1 time, 2 spoff, 4 pspoff, 8 size
static const UWNAME rgP7[16] = {
    { L"mem_stack_f", 9 }, { L"mem_stack_v", 1 }, { L"spill_base", 4 }, { L"psp_sprel", 2 },
    { L"rp_when", 1 }, { L"rp_psprel", 4 }, { L"pfs_when", 1 }, { L"pfs_psprel", 4 },
    { L"preds_when", 1 }, { L"preds_psprel", 4 }, { L"lc_when", 1 }, { L"lc_psprel", 4 },
    { L"unat_when", 1 }, { L"unat_psprel", 4 }, { L"fpsr_when", 1 }, { L"fpsr_psprel", 4 } };
static const UWNAME rgP8[0x14] = {
    { NULL, 0 }, { L"rp_sprel", 2 }, { L"pfs_sprel", 2 }, { L"preds_sprel", 2 }, { L"lc_sprel", 2 },
    { L"unat_sprel", 2 }, { L"fpsr_sprel", 2 }, { L"bsp_when", 1 }, { L"bsp_psprel", 4 }, { L"bsp_sprel", 2 },
    { L"bspstore_when", 1 }, { L"bspstore_psprel", 4 }, { L"bspstore_sprel", 2 }, { L"rnat_when", 1 },
    { L"rnat_psprel", 4 }, { L"rnat_sprel", 2 }, { L"priunat_when_gr", 1 }, { L"priunat_psprel", 4 },
    { L"priunat_sprel", 2 }, { L"priunat_when_mem", 1 } };
static const wchar_t* const rgszLabel[2] = { L"label_state", L"copy_state" };
static const wchar_t* const rgszSpill[2] = { L"spill_psprel", L"spill_sprel" };
static const wchar_t* const rgszSpillP[2] = { L"spill_psprel_p", L"spill_sprel_p" };
static const wchar_t* const rgszRegion[2] = { L"prologue", L"body" };

// Print the unwind info of one function (fd/ib: where it is in the file; prfe: its runtime function entry) as dump output.
// @ 0x00452ad0
void __stdcall DumpIa64UnwindInfo(int fd, const DUMPSTATE* pds, unsigned long ib, const _IMAGE_RUNTIME_FUNCTION_ENTRY* prfe)
{
    LINKER_UNWIND_INFO_IA64 hdr;
    LINKER_UNWIND_INFO_IA64* pinfo;
    wchar_t szP7[100];
    wchar_t szP8[100];

    if (!FLoadIa64UnwindInfo(fd, ib, &hdr, &pinfo))
        return;
    InfoPrintf(L"    %04X         Version\n    %04X         Flags\n    %08X     Data length\n",
               (unsigned int)hdr.wVersion, (unsigned int)hdr.wFlags, hdr.cdw);
    if (pinfo == NULL)
        return;

    const unsigned char* pb = (const unsigned char*)(pinfo + 1);
    const unsigned char* pbEnd = pb + pinfo->cdw * 8;
    __int64 cSlots = (unsigned long)(((prfe->EndAddress - prfe->BeginAddress) >> 4) * 3);
    int iState = 0;                         // 1: in a prologue, 2: in a body
    bool fCorrupt = false;

    while (pb != pbEnd) {
        InfoPrintf(L"    ");
        unsigned char b = *pb;
        if (b == 0) {
            const unsigned char* pbZ = pb + 1;
            while (pbZ < pbEnd && *pbZ == 0)
                pbZ++;
            if (pbZ == pbEnd) {
                CbDumpBytes(pb, (unsigned int)(pbEnd - pb), 0, L"padding");
                break;
            }
        }
        if ((signed char)b >= 0) {
            // region descriptors R1..R3
            if ((b & 0xc0) == 0) {
                unsigned int cb = b & 0x1f;
                iState = (b >> 5 & 1) + 1;
                cSlots -= cb;
                pb += CbDumpBytes(pb, 1, 0, L"R1: %s size %I64u", rgszRegion[b >> 5 & 1], (unsigned __int64)cb);
            } else if ((b & 0xe0) == 0x40 && (b & 0x18) == 0) {
                unsigned __int64 dwlSize = DwlDecodeULEB128(pb + 2);
                cSlots -= dwlSize;
                iState = 1;
                pb += CbDumpBytes(pb, 2, 1, L"R2: size %I64u mask 0x%X grsave %u", dwlSize,
                                  (unsigned int)((b & 7) * 2 | pb[1] >> 7), (unsigned int)(pb[1] & 0x7f));
            } else if ((b & 0xe0) == 0x60 && (b & 0x1e) == 0) {
                unsigned __int64 dwlSize = DwlDecodeULEB128(pb + 1);
                iState = (b & 3) != 0 ? 2 : 1;
                cSlots -= dwlSize;
                pb += CbDumpBytes(pb, 1, 1, L"R3: %s size %I64u", rgszRegion[b & 3], dwlSize);
            } else {
                fCorrupt = true;
                break;
            }
            continue;
        }
        if (iState == 1) {
            // prologue descriptors P1..P10
            if ((b & 0xe0) == 0x80) {
                pb += CbDumpBytes(pb, 1, 0, L"P1: brmask 0x%X", (unsigned int)(b & 0x1f));
            } else if ((b & 0xf0) == 0xa0) {
                pb += CbDumpBytes(pb, 2, 0, L"P2: brmask 0x%X gr %u", (unsigned int)((b & 0xf) * 2 | pb[1] >> 7),
                                  (unsigned int)(pb[1] & 0x7f));
            } else if ((b & 0xf8) == 0xb0) {
                unsigned int i = (b & 7) * 2 | pb[1] >> 7;
                if (i > 0xb) {
                    fCorrupt = true;
                    break;
                }
                pb += CbDumpBytes(pb, 2, 0, L"P3: %s %u", rgszP3[i], (unsigned int)(pb[1] & 0x7f));
            } else if (b == 0xb8) {
                unsigned __int64 dwlSpan = 0;                   // the region size is what the last R descriptor gave
                pb += CbDumpBytes(pb, (unsigned int)(((dwlSpan * 2 + 7) >> 3) + 1), 0, L"P4");
            } else if (b == 0xb9) {
                pb += CbDumpBytes(pb, 4, 0, L"P5: grmask 0x%X frmask 0x%X", (unsigned int)(pb[1] >> 4),
                                  (unsigned int)(((pb[1] & 0xf) << 8 | pb[2]) << 8 | pb[3]));
            } else if ((b & 0xe0) == 0xc0) {
                pb += CbDumpBytes(pb, 1, 0, L"P6: %s rmask 0x%X", rgszP6[b >> 4 & 1], (unsigned int)(b & 0xf));
            } else if ((b & 0xf0) == 0xe0) {
                unsigned int i = b & 0xf;
                unsigned long fl = rgP7[i].fl;
                unsigned int cULEB = 0, ibU = 1;
                unsigned __int64 dwlTime = 0, dwlSize = 0, dwlPsp = 0, dwlSp = 0;
                if (fl & 1) { cULEB++; dwlTime = DwlDecodeULEB128(pb + ibU); ibU += CbULEB128(pb + ibU); }
                if (fl & 8) { cULEB++; dwlSize = DwlDecodeULEB128(pb + ibU); ibU += CbULEB128(pb + ibU); }
                if (fl & 4) { cULEB++; dwlPsp = DwlDecodeULEB128(pb + ibU); ibU += CbULEB128(pb + ibU); }
                if (fl & 2) { cULEB++; dwlSp = DwlDecodeULEB128(pb + ibU); }
                int cch = _swprintf_c(szP7, 100, L"P7: %s", rgP7[i].sz);
                if (fl & 1) cch += _swprintf_c(szP7 + cch, 100 - cch, L" time %I64u", dwlTime);
                if (fl & 8) cch += _swprintf_c(szP7 + cch, 100 - cch, L" size %I64u", dwlSize);
                if (fl & 4) cch += _swprintf_c(szP7 + cch, 100 - cch, L" pspoff %I64u", dwlPsp);
                if (fl & 2) _swprintf_c(szP7 + cch, 100 - cch, L" spoff %I64u", dwlSp);
                pb += CbDumpBytes(pb, 1, cULEB, L"%s", szP7);
            } else if (b == 0xf0) {
                unsigned int i = pb[1];
                if (i - 1 > 0x12) {
                    fCorrupt = true;
                    break;
                }
                unsigned long fl = rgP8[i].fl;
                unsigned __int64 dwlTime = 0, dwlPsp = 0, dwlSp = 0;
                if (fl & 1) dwlTime = DwlDecodeULEB128(pb + 2);
                if (fl & 4) dwlPsp = DwlDecodeULEB128(pb + 2);
                if (fl & 2) dwlSp = DwlDecodeULEB128(pb + 2);
                int cch = _swprintf_c(szP8, 100, L"P8: %s", rgP8[i].sz);
                if (fl & 1) cch += _swprintf_c(szP8 + cch, 100 - cch, L" time %I64u", dwlTime);
                if (fl & 4) cch += _swprintf_c(szP8 + cch, 100 - cch, L" pspoff %I64u", dwlPsp);
                if (fl & 2) _swprintf_c(szP8 + cch, 100 - cch, L" spoff %I64u", dwlSp);
                pb += CbDumpBytes(pb, 2, 1, L"%s", szP8);
            } else if (b == 0xf1) {
                if ((pb[1] & 0xf0) != 0 || (signed char)pb[2] < 0) {
                    fCorrupt = true;
                    break;
                }
                pb += CbDumpBytes(pb, 3, 0, L"P9: grmask 0x%X gr %u", (unsigned int)(pb[1] & 0xf), (unsigned int)(pb[2] & 0x7f));
            } else if (b == 0xff) {
                pb += CbDumpBytes(pb, 3, 0, L"P10: abi %u context 0x%X", (unsigned int)pb[1], (unsigned int)pb[2]);
            }
            continue;
        }
        if (iState != 2) {
            fCorrupt = true;
            break;
        }
        // body descriptors B1..B4, X1..X4
        if ((b & 0xc0) == 0x80) {
            pb += CbDumpBytes(pb, 1, 0, L"B1: %s %I64u", rgszLabel[b >> 5 & 1], (unsigned __int64)(b & 0x1f));
        } else if ((b & 0xe0) == 0xc0) {
            unsigned __int64 dwlTime = DwlDecodeULEB128(pb + 1);
            pb += CbDumpBytes(pb, 1, 1, L"B2: ecount %I64u time %I64u", (unsigned __int64)(b & 0x1f), dwlTime);
        } else if (b == 0xe0) {
            unsigned __int64 dwl1 = DwlDecodeULEB128(pb + 1);
            unsigned __int64 dwl2 = DwlDecodeULEB128(pb + 1 + CbULEB128(pb + 1));
            pb += CbDumpBytes(pb, 1, 2, L"B3: ecount %I64u time %I64u", dwl2, dwl1);
        } else if ((b & 0xf7) == 0xf0) {
            unsigned __int64 dwlLabel = DwlDecodeULEB128(pb + 1);
            pb += CbDumpBytes(pb, 1, 1, L"B4: %s label %I64u", rgszLabel[b >> 3 & 1], dwlLabel);
        } else if (b == 0xf9) {
            unsigned char b1 = pb[1];
            unsigned __int64 dwlTime = DwlDecodeULEB128(pb + 2);
            unsigned __int64 dwlOff = DwlDecodeULEB128(pb + 2 + CbULEB128(pb + 2));
            pb += CbDumpBytes(pb, 2, 2, L"X1: %s a %u b %u reg %u time %I64u off %I64u", rgszSpill[b1 >> 7],
                              (unsigned int)(b1 >> 6 & 1), (unsigned int)(b1 >> 5 & 1), (unsigned int)(b1 & 0x1f), dwlTime, dwlOff);
        } else if (b == 0xfa) {
            unsigned char b1 = pb[1], b2 = pb[2];
            unsigned __int64 dwlTime = DwlDecodeULEB128(pb + 3);
            pb += CbDumpBytes(pb, 3, 1, L"X2: x %u a %u b %u y %u reg %u treg %u time %I64u", (unsigned int)(b1 >> 7),
                              (unsigned int)(b1 >> 6 & 1), (unsigned int)(b1 >> 5 & 1), (unsigned int)(b2 >> 7),
                              (unsigned int)(b1 & 0x1f), (unsigned int)(b2 & 0x7f), dwlTime);
        } else if (b == 0xfb) {
            unsigned char b1 = pb[1], b2 = pb[2];
            if ((b1 & 0x40) != 0 || (signed char)b2 < 0) {
                fCorrupt = true;
                break;
            }
            unsigned __int64 dwlTime = DwlDecodeULEB128(pb + 3);
            unsigned __int64 dwlOff = DwlDecodeULEB128(pb + 3 + CbULEB128(pb + 3));
            pb += CbDumpBytes(pb, 3, 2, L"X3: %s qp %u a %u b %u reg %u time %I64u off %I64u", rgszSpillP[b1 >> 7],
                              (unsigned int)(b1 & 0x3f), (unsigned int)(b2 >> 6 & 1), (unsigned int)(b2 >> 5 & 1),
                              (unsigned int)(b2 & 0x1f), dwlTime, dwlOff);
        } else if (b == 0xfc) {
            unsigned char b1 = pb[1], b2 = pb[2], b3 = pb[3];
            if ((b1 & 0xc0) != 0) {
                fCorrupt = true;
                break;
            }
            unsigned __int64 dwlTime = DwlDecodeULEB128(pb + 3);
            pb += CbDumpBytes(pb, 4, 1, L"X4: qp %u x %u a %u b %u y %u reg %u treg %u time %I64u", (unsigned int)(b1 & 0x3f),
                              (unsigned int)(b2 >> 7), (unsigned int)(b2 >> 6 & 1), (unsigned int)(b2 >> 5 & 1),
                              (unsigned int)(b3 >> 7), (unsigned int)(b2 & 0x1f), (unsigned int)(b3 & 0x7f), dwlTime);
        }
    }
    if (fCorrupt)
        InfoPrintf(L"Error: unwind info is corrupt!\n");
    if (cSlots != 0) {
        if (cSlots > 0)
            InfoPrintf(L"Error: unwind info is corrupt!  Too many slots!\n");
        else
            InfoPrintf(L"Error: unwind info is corrupt!  Too few slots!\n");
    }
    if ((pinfo->wFlags & 3) != 0) {
        unsigned long rvaHandler = ((const unsigned long*)pbEnd)[0];
        InfoPrintf(L"    %08X     Personality routine (%016I64X)", rvaHandler, (unsigned __int64)rvaHandler + pds->ullImageBase);
        FPrintSymbolName(pds, L" ", rvaHandler);
        InfoPutc(L'\n');
        if (FIsSymbolName(pds, rvaHandler, "__C_specific_handler") || FIsSymbolName(pds, rvaHandler, "__CxxFrameHandler") ||
            FIsSymbolName(pds, rvaHandler, "__CxxFrameHandler3"))
            InfoPrintf(L"    %08X     Handler data\n", ((const unsigned long*)pbEnd)[1]);
    }
    HeapFree(Heap::hheap, 0, pinfo);
}
