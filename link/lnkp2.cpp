// lnkp2.obj (link.exe 0x474aa0-0x4764d0): pass 2 of the link. Writes each COFF symbol's final section and value back
// into the symbol table (Pass2PSYM and its per-storage-class workers), CLR token updates, public symbols for the PDB,
// zero-filling of uninitialised data, line numbers, the section/group symbols of the linker's PDB module, and
// IMAGE::Pass2 itself: it drives the per-module pass-2 work, emits .pdata, thunk maps and the PDB's debug streams.
// Status: lnkp2.md.  Compiled with /EHsc (COM smart pointers; IMAGE::Pass2 has none but its enumerators are on the stack).
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SEC; struct GRP; struct CON; struct MOD; struct EXTERNAL; struct ST; struct LIB; struct LEXT; struct SO; struct ILINKINFO;
struct FPOI; struct FIXPAG; struct XFIXUP; struct IObjectContrib; struct ENM_LIB; struct ENM_MOD; struct ENM_CON;
class IMAGE; class PdataMgr; class JmpTblMgr;
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFAuxSym; struct IEnumAuxSym;

// ---- COM interfaces (vtable slots confirmed by the calls) ----
struct ICOFFName {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetName(const char** psz, unsigned long* pcch) = 0;     // +0x0c
};
struct ICOFFSymRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;                      // +0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                               // +0x04
    virtual unsigned long __stdcall Release(void) = 0;                              // +0x08
    virtual long __stdcall v3(void) = 0;                                            // +0x0c
    virtual long __stdcall GetSection(int* pisec) = 0;                              // +0x10
    virtual long __stdcall GetIndex(unsigned long* pul) = 0;                        // +0x14
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                  // +0x18
    virtual long __stdcall v7(void) = 0;                                            // +0x1c
    virtual long __stdcall GetNameObj(ICOFFName** pp) = 0;                          // +0x20
    virtual long __stdcall GetOrigin(unsigned __int64* pqw) = 0;                    // +0x24 the owning module (pointer-sized)
    virtual long __stdcall GetType(unsigned long* pul) = 0;                         // +0x28
    virtual long __stdcall GetValue(unsigned long* pul) = 0;                        // +0x2c
};
struct ICOFFSymRW : ICOFFSymRO {
    virtual long __stdcall GetAuxEnum(IEnumAuxSym** pp) = 0;                        // +0x30
    virtual long __stdcall SetSection(int isec) = 0;                                // +0x34
    virtual long __stdcall SetFlags(unsigned long fl) = 0;                          // +0x38
    virtual long __stdcall SetValue(unsigned long ul) = 0;                          // +0x3c
};
struct ICOFFSymTabRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** ppsym) = 0;   // +0x10
};
struct IEnumAuxSym {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
};
struct ICOFFAuxSym {                                                                // an aux-symbol enumerator
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** ppsym) = 0;   // +0x10
    virtual long __stdcall v5(void) = 0; virtual long __stdcall v6(void) = 0; virtual long __stdcall v7(void) = 0;
    virtual long __stdcall v8(void) = 0; virtual long __stdcall v9(void) = 0; virtual long __stdcall v10(void) = 0;
    virtual long __stdcall v11(void) = 0; virtual long __stdcall v12(void) = 0; virtual long __stdcall v13(void) = 0;
    virtual long __stdcall v14(void) = 0; virtual long __stdcall v15(void) = 0; virtual long __stdcall v16(void) = 0;
    virtual long __stdcall v17(void) = 0; virtual long __stdcall v18(void) = 0; virtual long __stdcall v19(void) = 0;
    virtual long __stdcall v20(void) = 0;
    virtual long __stdcall GetCount(unsigned long* pc) = 0;                         // +0x54
};
struct IObjectContrib {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0; virtual long __stdcall v4(void) = 0; virtual long __stdcall v5(void) = 0;
    virtual long __stdcall v6(void) = 0; virtual long __stdcall v7(void) = 0; virtual long __stdcall v8(void) = 0;
    virtual long __stdcall v9(void) = 0; virtual long __stdcall v10(void) = 0;
    virtual long __stdcall GetLinenums(struct ILinkDataRO** pp) = 0;                // +0x2c
    virtual long __stdcall v12(void) = 0; virtual long __stdcall v13(void) = 0; virtual long __stdcall v14(void) = 0;
    virtual long __stdcall v15(void) = 0;
    virtual long __stdcall GetLinenumBase(unsigned long* pul) = 0;                  // +0x40
};
struct ILinkDataRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetData(unsigned char** ppb, unsigned long* pcb) = 0;    // +0x0c
};
struct IModObj {                                                                    // MOD +0xb8: the module's COM object
    virtual long __stdcall v0(void) = 0; virtual long __stdcall v1(void) = 0; virtual long __stdcall v2(void) = 0;
    virtual long __stdcall v3(void) = 0; virtual void __stdcall Close(bool f) = 0;
    virtual void __stdcall CloseAlt(bool f) = 0;
    virtual long __stdcall v6(void) = 0; virtual long __stdcall v7(void) = 0; virtual long __stdcall v8(void) = 0;
    virtual long __stdcall v9(void) = 0; virtual long __stdcall v10(void) = 0; virtual long __stdcall v11(void) = 0;
    virtual long __stdcall v12(void) = 0;
    virtual long __stdcall GetSymTab(ICOFFAuxSym** pp) = 0;                         // +0x34
};
template <class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(0) { }
    ~COMRefPtr() { if (p != 0) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};

// ---- the PDB API objects this module calls through (vtable slots) ----
struct PDB {
    virtual void v0(void) = 0;
    virtual void v1(void) = 0;
    virtual void v2(void) = 0;
    virtual void v3(void) = 0;
    virtual void v4(void) = 0;
    virtual unsigned long __stdcall QueryAge(void) = 0;   // +0x14
    virtual void v6(void) = 0;
    virtual void v7(void) = 0;
    virtual void v8(void) = 0;
    virtual void v9(void) = 0;
    virtual void v10(void) = 0;
    virtual void v11(void) = 0;
    virtual void v12(void) = 0;
    virtual void v13(void) = 0;
    virtual void v14(void) = 0;
    virtual void v15(void) = 0;
    virtual void v16(void) = 0;
    virtual void v17(void) = 0;
    virtual int __stdcall QueryLastError(wchar_t* sz, unsigned int cch) = 0;   // +0x48
    virtual void v19(void) = 0;
    virtual int __stdcall QuerySignature2(void* pguid) = 0;   // +0x50
};
struct DBGSTREAM {
    virtual void v0(void) = 0;
    virtual void v1(void) = 0;
    virtual void v2(void) = 0;
    virtual void v3(void) = 0;
    virtual void v4(void) = 0;
    virtual void v5(void) = 0;
    virtual void v6(void) = 0;
    virtual int __stdcall Append(unsigned long celem, const void* pv) = 0;   // +0x1c
};
struct DBI {
    virtual void v0(void) = 0;
    virtual void v1(void) = 0;
    virtual void v2(void) = 0;
    virtual void v3(void) = 0;
    virtual void v4(void) = 0;
    virtual void v5(void) = 0;
    virtual void v6(void) = 0;
    virtual int __stdcall AddSec(unsigned short isect, unsigned short flags, long off, long cb) = 0;   // +0x1c
    virtual void v8(void) = 0;
    virtual void v9(void) = 0;
    virtual void v10(void) = 0;
    virtual void v11(void) = 0;
    virtual void v12(void) = 0;
    virtual void v13(void) = 0;
    virtual void v14(void) = 0;
    virtual void v15(void) = 0;
    virtual void v16(void) = 0;
    virtual void v17(void) = 0;
    virtual void v18(void) = 0;
    virtual void v19(void) = 0;
    virtual void v20(void) = 0;
    virtual void v21(void) = 0;
    virtual void v22(void) = 0;
    virtual void v23(void) = 0;
    virtual void v24(void) = 0;
    virtual void v25(void) = 0;
    virtual void v26(void) = 0;
    virtual void v27(void) = 0;
    virtual void v28(void) = 0;
    virtual void v29(void) = 0;
    virtual void v30(void) = 0;
    virtual void v31(void) = 0;
    virtual void v32(void) = 0;
    virtual void v33(void) = 0;
    virtual void v34(void) = 0;
    virtual void v35(void) = 0;
    virtual void v36(void) = 0;
    virtual void v37(void) = 0;
    virtual void v38(void) = 0;
    virtual void v39(void) = 0;
    virtual void v40(void) = 0;
    virtual void v41(void) = 0;
    virtual void v42(void) = 0;
    virtual int __stdcall SetMachineType(unsigned short w) = 0;   // +0xac
};
struct DbgThunkSymHdr { unsigned long a, b, c; };
extern const DbgThunkSymHdr g_c13SymHdr;            // 0x402634
static const wchar_t* const rgszPdbErr[0x1c] = {    // 0x402320 (dbg.obj's table of the PDB error names)
    L"OK", L"USAGE", L"OUT_OF_MEMORY", L"FILE_SYSTEM", L"NOT_FOUND", L"INVALID_SIG", L"INVALID_AGE",
    L"PRECOMP_REQUIRED", L"OUT_OF_TI", L"NOT_IMPLEMENTED", L"UNKNOWN_FORMAT", L"FORMAT", L"LIMIT", L"CORRUPT",
    L"TI16", L"ACCESS_DENIED", L"ILLEGAL_TYPE_EDIT", L"INVALID_EXECUTABLE", L"DBG_NOT_FOUND", L"NO_DEBUG_INFO",
    L"INVALID_EXE_TIMESTAMP", L"CORRUPT_TYPEPOOL", L"DEBUG_INFO_NOT_IN_PDB", L"RPC", L"UNKNOWN", L"BAD_CACHE_PATH",
    L"CACHE_FULL", L"TOO_MANY_MOD_ADDTYPE" };
template <class A, class B> unsigned int __stdcall TkFromCoffSym(A* pmod, B* psym);                              // 0x4764d0
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);                                      // 0x412320

// ---- link.exe records (only the fields this module touches; offsets from the disassembly) ----
struct SEC {
    union {
        char _size[0x38];
        AT0(const char*, szName)
        AT(0x04, SEC*, psecNext)
        AT(0x0c, GRP*, pgrpFirst)
        AT(0x10, short, isec)
        AT(0x14, unsigned long, rva)
        AT(0x20, unsigned long, cbVirt)
        AT(0x24, unsigned long, cbRaw)
        AT(0x2c, unsigned long, flags)              // IMAGE_SCN_* characteristics (0x40000000 read, 0x20000000 execute, sign: write)
        AT(0x30, unsigned long, flags2)
        AT(0x34, unsigned long, cbAlign)
    };
};
struct GRP {
    union {
        char _size[0x44];
        AT0(const char*, szName)
        AT(0x04, SEC*, psec)
        AT(0x0c, GRP*, pgrpNext)
        AT(0x10, CON*, pconFirst)
        AT(0x1c, unsigned long, rva)
        AT(0x20, unsigned long, ibFile)
        AT(0x24, unsigned long, cb)
    };
};
struct CON {
    union {
        char _size[0x40];
        AT0(unsigned long, rva)
        AT(0x04, unsigned long, flags)          // 0x800 discarded, 0x2000 referenced (/OPT:REF), 0x4000 folded (ICF), 0x20000 Thumb code
        AT(0x08, unsigned long, cb)
        AT(0x0c, unsigned long, ibFile)
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x18, CON*, pconNextInGrp)
        AT(0x1c, unsigned long, cbPad)
        AT(0x24, unsigned long, cLinenum)
        AT(0x28, unsigned long, dwDataCrc)
        AT(0x2c, unsigned long, dwRelocCrc)
        AT(0x3c, CON*, pconIcf)                 // the contribution this one was folded into
    };
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x4292b0
};
struct LIB {
    union {
        char _size[0x50];
        AT(0x30, unsigned long, flags)          // bit 4: not a real library
        AT(0x44, LIB*, plibNext)
    };
};
struct MOD {
    union {
        char _size[0xc4];
        AT(0x08, const wchar_t*, szName)
        AT(0x6c, unsigned long, isymFile)
        AT(0x98, LIB*, plib)
        AT(0x9c, CON*, rgcon)                   // the module's contributions (0x40 bytes each)
        AT(0xac, unsigned short, wFlags)        // bit 6: skip, bit 11: no debug info, bit 12: has been pre-processed
        AT(0xb8, IModObj*, pobj)
        AT(0xc0, bool, fAlt)
    };
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x47f230
    void Pass2Worker(IMAGE* pimage);                        // 0x480ac0
    void Close(bool f);                                     // 0x4123d0
    void Pass2InitCommon(bool f);                           // 0x47fdd0
};
struct EXTERNAL {
    union {
        char _size[0x30];
        AT0(unsigned long, flags)               // 1 defined, 2 common, 4 public noted, 0x20, 0x4000..
        AT(0x04, unsigned long, ibName)
        AT(0x08, unsigned long, ibValue)
        AT(0x0c, long, isec)
        AT(0x10, CON*, pcon)
        AT(0x1a, unsigned char, fByte1a)
        AT(0x1c, unsigned long, rva)
        AT(0x2c, unsigned long, ibThunk)
    };
    bool FFunction(void) const;                                                 // 0x421890
};
struct ST {
    union {
        char _size[0x30];
        AT0(char*, pchStrings)
    };
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ul);    // 0x495230
};
struct ILINKINFO { union { char _size[0x14]; AT(0x04, unsigned int, cbThunk) }; };
class JmpTblMgr {
public:
    void WriteJumpTable(IMAGE* pimage, unsigned long** prgrva, unsigned long* pc, SO** prgso, unsigned short* pcso);    // 0x4597a0
    void UpdateJumpTable(IMAGE* pimage, unsigned long** prgrva, unsigned long* pc, SO** prgso, unsigned short* pcso);   // 0x459cc0
private:
    static const ILINKINFO* _pilinkinfo;                                        // 0x4b2860
    friend class IMAGE;
    LTCG_ROOTS;
};
class PdataMgr {
public:
    void SortAndEmitPdata(IMAGE* pimage, bool f);                               // 0x487ad0
};
struct XFIXUP { unsigned short wType; unsigned short w2; unsigned long rva; unsigned long val; };    // 12 bytes
struct FIXPAG { FIXPAG* pfixpagNext; XFIXUP rgxfixup[0x155]; };
struct ENM_LIB { bool (__stdcall* pfnNext)(ENM_LIB*); void (__stdcall* pfnEnd)(ENM_CON*); LIB* plib; LIB* plibFirst; };
struct ENM_MOD { bool (__stdcall* pfnNext)(ENM_MOD*); void (__stdcall* pfnEnd)(ENM_CON*); MOD* pmod; LIB* plib; };

class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x040, unsigned short, wMachine)             // 0x200: IA-64
        AT(0x042, unsigned short, cSec)
        AT(0x06c, unsigned long, ulBaseLo)
        AT(0x070, unsigned long, ulBaseHi)
        AT(0x150, bool, f150)
        AT(0x151, bool, f151)
        AT(0x158, bool, fMapFile)
        AT(0x162, bool, fOptRef)
        AT(0x169, bool, f169)
        AT(0x184, unsigned long, iDbgType)
        AT(0x188, unsigned long, dwDbgFlags)            // bit 0: line numbers, bit 1: save fixups
        AT(0x18c, unsigned char, bFlags18c)             // bit 0: ignore fixup errors
        AT(0x234, SEC*, psecFirst)
        AT(0x23c, LIB*, plibFirst)
        AT(0x250, ST*, pst)
        AT(0x320, unsigned char, rgbPdbSig[16])         // the PDB's signature (GUID)
        AT(0x334, unsigned long, ulPdbAge)
        AT(0x338, FPOI*, pfpoi)                         // (the FPO collector sits inline here: its address is passed)
        AT(0x34c, PdataMgr*, ppdata)
        AT(0x354, JmpTblMgr*, pjmptbl)
        AT(0x37c, MOD*, pmodLinker)
    };
    void Pass2(CON* pconSelfImports, LEXT* plext);                              // 0x475c60
    void AddSectionAndGroupSyms(void);                                          // 0x475a40
    SEC* PsecFindGrp(MOD* pmod, const char* szSec, unsigned long ul);           // 0x427510
    CON* PconFirstJmpTbl(void);                                                 // 0x426d50
    void WriteManagedSymbols(void);                                             // 0x457a80
    void WriteComStructures(void);                                              // 0x42a490
private:
    void WriteENCSymbols(void);                                                 // 0x469120
    void WriteSelfImports(CON* pcon, LEXT** pplext);                            // 0x468ea0
    void WriteSXdata(void);                                                     // 0x4892f0
    LTCG_ROOTS;
};

// globals owned by other modules
extern bool fPdb;                                   // 0x4a503d (link.h)
extern const unsigned short* szPhase;               // 0x4a530c
extern struct CON* g_pconTextBss;                   // 0x4a5a08
extern unsigned long (__thiscall IMAGE::*CbHdr)(unsigned long*);   // 0x4a5a2c
extern struct CON* pconDebugDir;                    // 0x4a5a40
extern struct CON* pconCvSignature;                 // 0x4a5a44
extern unsigned long cxfixupCur;                    // 0x4a5a54
extern struct FIXPAG* pfixpagCur;                   // 0x4a5a5c
extern struct FIXPAG* pfixpagHead;                  // 0x4a5a60
extern unsigned short* szCombinedFilenames;         // 0x4a5a78
extern struct SEC* psecXdata;                       // 0x4a5ed8
extern struct SEC* psecDebug;                       // 0x4a5eec
extern struct MOD* g_pmodCIL;                       // 0x4a5f00
extern bool fINCR;                                  // 0x4a614f
extern unsigned short* szPdbFilename;               // 0x4a61fc
extern bool fIncrDbFile;                            // 0x4a6208
extern bool g_fVerbose;                             // 0x4a620f
extern int FileWriteHandle;                         // 0x4a6238
extern bool fCtrlCSignal;                           // 0x4a6248
extern FI** rgpfi;                                  // 0x4a5898
extern struct SEC* psecException;
extern unsigned char* g_pbSymBuf;                   // 0x4b2cec the linker module's pending symbol records
extern unsigned char* g_pbSymBufEnd;                // 0x4b2cf0
struct CONARRAY { CON** rg; unsigned long c; unsigned long cAlloc; };
extern CONARRAY rgpconLinkerDefined;                // 0x4b2c28
// file-local state of other modules (no publics)
extern PDB* g_ppdb;                                 // 0x4a62b0 (dbg.obj)
extern DBI* g_pdbi;                                 // 0x4a62ac (dbg.obj)
extern DBGSTREAM* g_pdbgXdata;                      // 0x4a6298 (dbg.obj)
extern DBGSTREAM* g_pdbgSectionHdr;                 // 0x4a6288 (dbg.obj)
static unsigned long cFixupErr;                     // 0x4b28c0 fixup errors counted so far
static const unsigned char rgbZero[16];             // 0x40f77c

// prototypes of other modules' functions this one calls
void __cdecl Message(unsigned int msg, ...);                                                                    // 0x44da20
CON* __stdcall PconICFPcon(CON* pcon);                                                                          // 0x421810
CON* __stdcall PconSelectedComdat(CON* pcon);                                                                   // 0x42b4c0
void __stdcall ComMetaUpdate(MOD* pmod, unsigned int tk, unsigned long ul);                                     // 0x42ed80
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, MOD* pmod);                                                           // 0x480f60
void __stdcall SaveStaticForMapFile(const char* sz, CON* pcon, unsigned long ul, bool f);                       // 0x47cae0
ICOFFAuxSym* __stdcall PICOFFAuxSymComFind(MOD* pmod, COMRefPtr<IEnumAuxSym>& penum, unsigned char b);         // 0x48eac0
GRP* __stdcall PgrpFind(SEC* psec, const char* sz);                                                             // 0x426b50
unsigned char* __stdcall PbMappedRegion(int fd, unsigned long ib, unsigned long cb);                            // 0x415c20
unsigned long __stdcall MappedWrite(FI* pfi, const void* pv, unsigned long cb);                                 // 0x415550
unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb);                               // 0x414db0
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                                                     // 0x4214b0
void __stdcall FeedLinenums(IMAGE* pimage, unsigned long ulDelta, struct _IMAGE_LINENUMBER* pln, unsigned long cln,
                            CON* pcon, unsigned long rva, unsigned long ul);                                    // 0x4634e0
void __stdcall DBG_AddPublicMod(IMAGE* pimage, const char* sz, bool fFunc, unsigned short isec, unsigned long rva); // 0x433f40
void __stdcall DBG_AddSymbolsMod(void* pv, unsigned long cb, CON* pcon);                                        // 0x433de0
void __stdcall DBG_AddSecContribMod(unsigned short isec, unsigned long off, unsigned long cb, unsigned long dwChars,
                                    unsigned long dwDataCrc, unsigned long dwRelocCrc);                         // 0x4340d0
void __stdcall DBG_AddThunkMapDBI(unsigned long* rgrva, unsigned long c, unsigned long ib, unsigned short isec,
                                  unsigned long rva, SO* rgso, unsigned short cso);                             // 0x432fd0
void __stdcall DBG_OpenDBI(IMAGE* pimage);                                                                      // 0x432dc0
void __stdcall DBG_NoteDiscardedRVAs(void);                                                                     // 0x4350e0
void __stdcall DBG_SetLazyTypes(void);                                                                          // 0x432c10
void __stdcall DBG_OpenFpo(void);                                                                               // 0x4344b0
void __stdcall DBG_OpenPdata(void);                                                                             // 0x4346e0
void __stdcall DBG_OpenXdata(void);                                                                             // 0x4348a0
void __stdcall DBG_ClearPdata(void);                                                                            // 0x434810
void __stdcall DBG_ClearXdata(void);                                                                            // 0x4349d0
void __stdcall DBG_OpenXFixup(void);                                                                            // 0x434a60
void __stdcall DBG_OpenSectionHdr(void);                                                                        // 0x434f20
void __stdcall DBG_ClearXFixup(void);                                                                           // 0x434b90
void __stdcall DBG_ClearSectionHdr(void);                                                                       // 0x435050
void __stdcall DBG_DeleteOmap(void);                                                                            // 0x434cc0
void __stdcall DBG_CloseDBI(void);                                                                              // 0x432f10
void __stdcall DBG_CloseCachedMod(LIB* plib);                                                                   // 0x433a90
void __stdcall DBG_OpenMod(MOD* pmod, IMAGE* pimage);                                                           // 0x4337e0
void __stdcall DBG_CloseMod(MOD* pmod, IMAGE* pimage);                                                          // 0x433ae0
void __stdcall DBG_CloseSectionHdr(void);                                                                       // 0x434fb0
void __stdcall DBG_CloseXFixup(void);                                                                           // 0x434af0
void __stdcall DBG_ClosePdata(void);                                                                            // 0x434770
void __stdcall DBG_CloseXdata(void);                                                                            // 0x434930
void __stdcall DBG_CloseFpo(void);                                                                              // 0x434540
void __stdcall DBG_AppendXFixup(unsigned long c, const XFIXUP* pxf);                                            // 0x434c20
void __stdcall DBG_AppendSectionHdr(unsigned long c, const _IMAGE_SECTION_HEADER* psh);                         // 0x434670 (the shared failure stub)
void __stdcall DBG_AppendXdata(unsigned long c, const unsigned char* pb);                                       // 0x434670 (the shared failure stub)
void __stdcall WriteFpoRecordsToPdb(FPOI* pfpoi);                                                               // 0x45cbc0
void __stdcall WriteComdatMetainfo(bool f);                                                                     // 0x42ca90
void __stdcall MSILWriteStubEntry(IMAGE* pimage);                                                               // 0x42f5e0
void __stdcall Ia64WriteLinkTable(IMAGE* pimage, int fd);                                                       // 0x4525f0
unsigned short __stdcall RvaRelocType(IMAGE* pimage);                                                           // 0x468da0
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rvaFix, unsigned long rvaTarget);   // 0x46b600
bool __stdcall FNextEnmLib(ENM_LIB* penm);                                                                      // 0x4280a0
bool __stdcall FNextEnmMod(ENM_MOD* penm);                                                                      // 0x4280d0
void __stdcall EndEnmCon(ENM_CON* penm);                                                                        // 0x498430
void __stdcall FreePv(void* pv);                                                                                // 0x412260
void __stdcall CountFixupError(IMAGE* pimage);

// ---------------------------------------------------------------------------------------------------------------------

// @ 0x00474aa0 regs: ecx=isec edi=psym. The final section and value of a static / label symbol.
void __stdcall Pass2PSYM_static_label(IMAGE* pimage, ICOFFSymRW* psym, MOD* pmodObj, MOD* pmod, unsigned char sc, int isec)
{
    unsigned long ulValue;
    if (psym->GetValue(&ulValue) < 0) {
        psym->Release();
        pmod->Fatal(0x4d3);
    }
    if (isec == 0) {
        psym->Release();
        pmod->Fatal(0x522);
    }
    if (isec > 0) {
        unsigned long ulType;
        if (psym->GetType(&ulType) < 0) {
            psym->Release();
            pmod->Fatal(0x4d3);
        }
        bool fMap = pimage->fMapFile && sc == 3 && (ulType & 0x30) == 0x20;
        CON* pcon = PconICFPcon(&pmodObj->rgcon[isec - 1]);
        if (fMap && pcon->cb != 0) {
            COMRefPtr<ICOFFName> pname;
            const char* szName;
            unsigned long cch;
            if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szName, &cch) < 0) {
                psym->Release();
                pmod->Fatal(0x4d3);
            }
            SaveStaticForMapFile(szName, pcon, ulValue, false);
        }
        if ((pcon->flags & 0x800) || (pimage->fOptRef && !(pcon->flags & 0x2000))) {
            psym->SetSection(0);
            psym->SetValue(0);
            return;
        }
        psym->SetSection(pcon->pgrp->psec->isec);
        unsigned long ul = pcon->rva + ulValue;
        if ((pcon->flags & 0x20000) && (pimage->wMachine == 0x266 || pimage->wMachine == 0x466 || pimage->wMachine == 0x1c2))
            ul |= 1;
        psym->SetValue(ul);
        return;
    }
    psym->SetValue(0);
}

// @ 0x00474cb0 regs: ecx=pimage edi=psym. The external a COFF external symbol resolves to; stores its section and value.
EXTERNAL* __stdcall PextPass2PSYM_external(IMAGE* pimage, ICOFFSymRW* psym, MOD* pmod)
{
    COMRefPtr<ICOFFName> pname;
    const char* szName;
    unsigned long cch;
    if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szName, &cch) < 0) {
        psym->Release();
        pmod->Fatal(0x4d3);
    }
    EXTERNAL* pext = pimage->pst->LookupExternSz(szName, NULL, 0);
    CON* pcon = pext->pcon;
    while (pcon != NULL && (pcon->flags & 0x4000))
        pcon = pcon->pconIcf;
    long isec = 0;
    unsigned long rva = 0;
    if (pext->flags & 1) {
        if (pcon == NULL) {
            isec = pext->isec;
            rva = pext->ibValue;
        } else if (!(pcon->flags & 0x800) && (!pimage->fOptRef || (pcon->flags & 0x2000))) {
            unsigned long ul = pcon->rva;
            if ((pcon->flags & 0x20000) && (pimage->wMachine == 0x266 || pimage->wMachine == 0x466 || pimage->wMachine == 0x1c2))
                ul |= 1;
            isec = pcon->pgrp->psec->isec;
            rva = pext->ibValue + ul;
        }
    }
    bool f;
    if (pext->isec == -1 && (pext->flags & 0x20))
        f = false;
    else
        f = (pext->fByte1a & 1) != 0;
    psym->SetFlags(f ? 0x20 : 0);
    psym->SetSection(isec);
    psym->SetValue(rva);
    pext->isec = isec;
    pext->rva = rva;
    return pext;
}

// @ 0x00474e40 regs: ecx=pmod2. A section symbol: the section (and for .idata$/.didat$ the matching contribution) it names.
void __stdcall Pass2PSYM_section(IMAGE* pimage, ICOFFSymRW* psym, MOD* pmod, MOD* pmod2)
{
    COMRefPtr<ICOFFName> pname;
    const char* szSec;
    unsigned long cch;
    unsigned long ulValue;
    if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szSec, &cch) < 0 || psym->GetValue(&ulValue) < 0) {
        psym->Release();
        pmod2->Fatal(0x4d3);
    }
    SEC* psec = pimage->PsecFindGrp(pmod, szSec, ulValue);
    if (psec == NULL)
        pmod->Fatal(0x7d1, WszDupUtf8(szSec));
    if (strncmp(szSec, ".idata$", 7) == 0 || strncmp(szSec, ".didat$", 7) == 0) {
        psym->SetValue(0);
        GRP* pgrp = PgrpFind(psec, szSec);
        CON* pcon = NULL;
        for (;;) {
            pcon = pcon == NULL ? pgrp->pconFirst : pcon->pconNextInGrp;
            if (pcon == NULL)
                break;
            if (pcon->flags & 0x800)
                continue;
            if (pimage->fOptRef && !(pcon->flags & 0x2000))
                continue;
            if (wcscmp((const wchar_t*)pmod->szName, (const wchar_t*)pcon->pmod->szName) != 0)
                continue;
            psym->SetValue(pcon->rva);
            break;
        }
    } else {
        psym->SetValue(psec->rva);
    }
    psym->SetSection(psec->isec);
}

// @ 0x00475010: copy a symbol's section and value from the module's CLR metadata symbol table and tell the metadata
void __stdcall ComMetaUpdateFromSymbol(IMAGE* pimage, ICOFFSymRW* psym, MOD* pmod, unsigned long ulUnused, bool fCheckSc)
{
    COMRefPtr<IEnumAuxSym> penum;
    if (psym->GetAuxEnum(&penum) < 0)
        pmod->Fatal(0x4d3);
    ICOFFAuxSym* paux = PICOFFAuxSymComFind(pmod, penum, 0);
    if (paux == NULL)
        pmod->Fatal(0x4d3);
    unsigned long isym;
    if (psym->GetIndex(&isym) < 0)
        pmod->Fatal(0x4d3);
    unsigned long cMax;
    if (paux->GetCount(&cMax) < 0)
        pmod->Fatal(0x4d3);
    if (isym <= cMax)
        pmod->Fatal(0x4d3);
    COMRefPtr<ICOFFAuxSym> psymtab;
    if (pmod->pobj->GetSymTab(&psymtab) < 0)
        pmod->Fatal(0x4d3);
    COMRefPtr<ICOFFSymRO> psymRO;
    if (psymtab->GetSymbol(cMax, &psymRO) < 0)
        pmod->Fatal(0x4d3);
    unsigned long ulValue;
    int isec;
    if (psymRO->GetValue(&ulValue) < 0 || psymRO->GetSection(&isec) < 0)
        pmod->Fatal(0x4d3);
    psym->SetValue(ulValue);
    psym->SetSection(isec);
    if (isec > 0) {
        if (fCheckSc) {
            unsigned char sc;
            if (psymRO->GetStorageClass(&sc) < 0)
                pmod->Fatal(0x4d3);
            if (sc != 2 && sc != 0x69)
                return;
        }
        MOD* pmodO = PmodOrig(psym, pmod);
        unsigned int tk = TkFromCoffSym<MOD, ICOFFSymRO>(pmod, psym);
        ComMetaUpdate(pmodO, tk, ulValue);
    }
}

// @ 0x00475260 regs: ecx=pimage esi=psym eax=isec. A CLR token symbol.
void __stdcall Pass2PSYM_clr_token(IMAGE* pimage, ICOFFSymRW* psym, MOD* pmod, int isec)
{
    unsigned long ulValue;
    if (psym->GetValue(&ulValue) < 0)
        pmod->Fatal(0x4d3);
    if (isec > 0) {
        CON* pcon = &pmod->rgcon[isec - 1];
        while (pcon != NULL && (pcon->flags & 0x4000))
            pcon = pcon->pconIcf;
        CON* pconSel = PconSelectedComdat(pcon);
        if (pconSel->flags & 0x800) {
            ComMetaUpdateFromSymbol(pimage, psym, pmod, ulValue, true);
            return;
        }
        psym->SetSection(pconSel->pgrp->psec->isec);
        ulValue += pconSel->rva;
        if ((pconSel->flags & 0x20000) && (pimage->wMachine == 0x266 || pimage->wMachine == 0x466 || pimage->wMachine == 0x1c2))
            ulValue |= 1;
        psym->SetValue(ulValue);
        if (!pimage->fOptRef || (pconSel->flags & 0x2000)) {
            MOD* pmodO = PmodOrig(psym, pmod);
            unsigned int tk = TkFromCoffSym<MOD, ICOFFSymRO>(pmod, psym);
            ComMetaUpdate(pmodO, tk, ulValue);
        }
    } else if (isec == 0) {
        if (ulValue != 0) {
            ComMetaUpdateFromSymbol(pimage, psym, pmod, ulValue, false);
        } else {
            psym->SetValue(0);
            psym->SetSection(0);
        }
    } else if (isec != -1) {
        pmod->Fatal(0x470);
    }
}

// @ 0x004753b0 regs: eax=pext. Tell the PDB about a public symbol (once).
void __stdcall AddPublicMod(IMAGE* pimage, EXTERNAL* pext)
{
    if (pext->flags & 4)
        return;
    pext->flags |= 4;
    if (!(pext->flags & 1))
        return;
    const char* sz = pimage->pst->pchStrings + pext->ibName;
    CON* pcon = pext->pcon;
    if (pcon == NULL) {
        if (pext->isec == -1) {
            unsigned short isec = pimage->cSec + 1;
            if (pext->flags & 0x20)
                DBG_AddPublicMod(pimage, sz, false, isec, pext->rva);
            else
                DBG_AddPublicMod(pimage, sz, (pext->fByte1a & 1) != 0, isec, pext->rva);
        }
        return;
    }
    if ((pcon->flags & 0x800) || (pimage->fOptRef && !(pcon->flags & 0x2000)))
        return;
    SEC* psec = pcon->pgrp->psec;
    unsigned long rva = pext->rva - psec->rva;
    if (pext->flags & 2) {
        DBG_AddPublicMod(pimage, sz, pext->FFunction(), psec->isec, rva);
    } else if (pcon->pmod != NULL) {
        DBG_AddPublicMod(pimage, sz, pext->FFunction(), psec->isec, rva);
    }
}

// @ 0x00475490 regs: eax=psym ebx=pmod. Pass 2 of one COFF symbol: dispatch on its storage class.
void __stdcall Pass2PSYM(IMAGE* pimage, MOD* pmod, ICOFFSymRW* psym, unsigned long* pisym, bool fPublic)
{
    unsigned __int64 qwOrigin;
    MOD* pmodOrig;
    if (psym->GetOrigin(&qwOrigin) < 0 || qwOrigin == 0)
        pmodOrig = pmod;
    else
        pmodOrig = (MOD*)(unsigned long)qwOrigin;
    int isec;
    unsigned char sc;
    if (psym->GetSection(&isec) < 0 || psym->GetStorageClass(&sc) < 0)
        pmodOrig->Fatal(0x4d3);
    switch (sc) {
    case 2:
    case 0x69:
        {
            EXTERNAL* pext = PextPass2PSYM_external(pimage, psym, pmodOrig);
            if (fINCR)
                *pisym = pext->ibThunk;
            if (fPublic && fPdb)
                AddPublicMod(pimage, pext);
        }
        break;
    case 3:
    case 6:
    case 7:
    case 0xe:
        Pass2PSYM_static_label(pimage, psym, pmod, pmodOrig, sc, isec);
        break;
    case 0x67:
        if (pmod->isymFile == (unsigned long)-1)
            psym->GetIndex(&pmod->isymFile);
        break;
    case 0x68:
        Pass2PSYM_section(pimage, psym, pmod, pmodOrig);
        break;
    case 0x6b:
        Pass2PSYM_clr_token(pimage, psym, pmod, isec);
        break;
    }
}

// @ 0x00475630
void __stdcall CountFixupError(IMAGE* pimage)
{
    if (++cFixupErr >= 100 && !(pimage->bFlags18c & 1))
        Fatal(NULL, 0x48d);
}

// @ 0x00475660 regs: eax=pcon. Zero the part of a contribution that has no raw data (uninitialised data).
void __stdcall Pass2InitUninitDataPcon(CON* pcon)
{
    SEC* psec = pcon->pgrp->psec;
    unsigned long off = pcon->rva - psec->rva;
    unsigned long cbSec = psec->cbRaw;
    if (off >= cbSec)
        return;
    unsigned long cb = pcon->cb;
    if (cb >= cbSec - off)
        cb = cbSec - off;
    unsigned char* pb = PbMappedRegion(FileWriteHandle, pcon->ibFile, cb);
    if (pb != NULL) {
        memset(pb, 0, cb);
        return;
    }
    FileSeek(FileWriteHandle, pcon->ibFile, 0);
    while (cb > 0x10) {
        FileWrite(FileWriteHandle, rgbZero, 0x10);
        cb -= 0x10;
    }
    FileWrite(FileWriteHandle, rgbZero, cb);
}

// @ 0x00475750
bool __stdcall FValid32BitTarget(unsigned __int64 va)
{
    if (va & 0x80000000)
        return (long)(va >> 32) == -1;
    return (va >> 32) == 0;
}

// @ 0x00475790 regs: ebx=pimage esi=pcon
void __stdcall Pass2ReadWriteLineNumbersPCON(IMAGE* pimage, IObjectContrib* pobj, CON* pcon)
{
    if ((pcon->pmod->wFlags >> 0xb) & 1)
        return;
    unsigned long cLines = pcon->cLinenum;
    if (cLines == 0)
        return;
    if (pimage->iDbgType == 0 || pimage->iDbgType == 1)
        return;
    COMRefPtr<ILinkDataRO> pdata;
    if (pobj->GetLinenums(&pdata) < 0)
        pcon->Fatal(0x4d4);
    unsigned char* pb;
    unsigned long cb;
    if (pdata->GetData(&pb, &cb) < 0)
        pcon->Fatal(0x4d4);
    if (pimage->dwDbgFlags & 1) {
        unsigned long ulDelta;
        if ((pcon->flags & 0x20000) && (pimage->wMachine == 0x266 || pimage->wMachine == 0x466 || pimage->wMachine == 0x1c2))
            ulDelta = (unsigned long)-2;
        else
            ulDelta = (unsigned long)-1;
        unsigned long ul;
        if (pobj->GetLinenumBase(&ul) < 0)
            pcon->Fatal(0x4d4);
        CON* pconIcf = PconICFPcon(pcon);
        FeedLinenums(pimage, ulDelta, (_IMAGE_LINENUMBER*)pb, cLines, pcon, pconIcf->rva, ul);
    }
}

// @ 0x004758e0 regs: edi=pimage. Tell the PDB's DBI about every output section.
void __stdcall AddSectionsToDBI(IMAGE* pimage)
{
    for (unsigned short isec = 1; isec <= pimage->cSec; isec++) {
        SEC* psec = NULL;
        for (SEC* p = pimage->psecFirst; p != NULL; p = p->psecNext) {
            psec = p;
            if (p->isec == isec)
                break;
        }
        unsigned long fl = psec->flags;
        unsigned short attr = (fl & 0x40000000) ? 0x109 : 0x108;
        if ((long)fl < 0)
            attr |= 2;
        if (fl & 0x20000000)
            attr |= 4;
        if (!g_pdbi->AddSec(isec, attr, 0, psec->cbVirt))
            goto fail;
    }
    if (g_pdbi->AddSec(0, 0x208, 0, -1))
        return;
fail:
    {
        wchar_t szBuf[0x400];
        int ec = g_ppdb->QueryLastError(szBuf, 0x400);
        if (ec == 2)
            Fatal(NULL, 0x44e);
        Fatal(NULL, 0x526, ec < 0x1c ? rgszPdbErr[ec] : L"Unknown", ec, szBuf);
    }
}

// @ 0x00475a40: build the PDB's section (S_SECTION) and group (S_COFFGROUP) records for the linker's module
void IMAGE::AddSectionAndGroupSyms(void)
{
    unsigned long cb = 0xc;
    for (SEC* psec = this->psecFirst; psec != NULL; psec = psec->psecNext) {
        if (psec->isec == 0 || psec == psecDebug)
            continue;
        cb += strlen(psec->szName) + 0x15;
        for (GRP* pgrp = psec->pgrpFirst; pgrp != NULL; pgrp = pgrp->pgrpNext)
            cb += strlen(pgrp->szName) + 0x13;
    }
    unsigned char* pbBuf = (unsigned char*)HeapAlloc(Heap::hheap, 0, cb);
    if (pbBuf == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    memcpy(pbBuf, &g_c13SymHdr, 0xc);
    unsigned char* pb = pbBuf + 0xc;
    for (SEC* psec = this->psecFirst; psec != NULL; psec = psec->psecNext) {
        if (psec->isec == 0 || psec == psecDebug)
            continue;
        unsigned long cbAlign = psec->cbAlign;
        if (cbAlign == 0)
            cbAlign = *(unsigned long*)((char*)this + 0x74);
        unsigned char bAlign = 0;
        while (cbAlign > 1) {
            cbAlign >>= 1;
            bAlign++;
        }
        size_t cch = strlen(psec->szName);
        *(unsigned short*)(pb + 2) = 0x1136;                    // S_SECTION
        *(unsigned short*)pb = (unsigned short)(cch + 0x13);
        *(unsigned short*)(pb + 4) = psec->isec;
        pb[6] = bAlign;
        pb[7] = 0;
        *(unsigned long*)(pb + 8) = psec->rva;
        *(unsigned long*)(pb + 0xc) = psec->cbVirt;
        *(unsigned long*)(pb + 0x10) = psec->flags2;
        strcpy_s((char*)pb + 0x14, cch + 1, psec->szName);
        pb += cch + 0x15;
        for (GRP* pgrp = psec->pgrpFirst; pgrp != NULL; pgrp = pgrp->pgrpNext) {
            size_t cchG = strlen(pgrp->szName);
            *(unsigned short*)(pb + 2) = 0x1137;                // S_COFFGROUP
            *(unsigned short*)pb = (unsigned short)(cchG + 0x11);
            *(unsigned long*)(pb + 4) = pgrp->cb;
            *(unsigned long*)(pb + 8) = pgrp->psec->flags2;
            *(unsigned long*)(pb + 0xc) = pgrp->rva - psec->rva;
            *(unsigned short*)(pb + 0x10) = psec->isec;
            strcpy_s((char*)pb + 0x12, cchG + 1, pgrp->szName);
            pb += cchG + 0x13;
        }
    }
    DBG_AddSymbolsMod(pbBuf, cb, NULL);
    HeapFree(Heap::hheap, 0, pbBuf);
}

// @ 0x00475c60: pass 2 over every module, then the debug info and the linker-generated records
void IMAGE::Pass2(CON* pconSelfImports, LEXT* plext)
{
    const unsigned short* szPhaseOld = szPhase;
    szPhase = (const unsigned short*)L"IMAGE::Pass2";
    unsigned long* rgrvaThunk = NULL;
    unsigned long cThunk;
    SO* rgso = NULL;
    unsigned short cso = 0;
    LEXT* plextLocal = plext;
    bool fSaveXdata = fPdb && (this->f150 || this->f169);
    if (g_fVerbose)
        Message(0x2335);
    if (fINCR) {
        if (!fIncrDbFile)
            this->pjmptbl->WriteJumpTable(this, &rgrvaThunk, &cThunk, &rgso, &cso);
        else
            this->pjmptbl->UpdateJumpTable(this, &rgrvaThunk, &cThunk, &rgso, &cso);
    }
    if (fPdb) {
        unsigned char rgbSig[16];
        g_ppdb->QuerySignature2(rgbSig);
        unsigned long ulAge = g_ppdb->QueryAge();
        if (fIncrDbFile) {
            if (memcmp(rgbSig, this->rgbPdbSig, 16) != 0)
                Fatal(NULL, 0x4b9, szPdbFilename);
            if (ulAge < this->ulPdbAge)
                Fatal(NULL, 0x4b9, szPdbFilename);
            this->ulPdbAge = ulAge;
            DBG_OpenDBI(this);
            DBG_NoteDiscardedRVAs();
            if (errInc != 0)
                return;
        } else {
            memcpy(this->rgbPdbSig, rgbSig, 16);
            this->ulPdbAge = ulAge;
            DBG_SetLazyTypes();
            if (this->f151 && fINCR)
                this->WriteENCSymbols();
        }
        DBG_OpenFpo();
        DBG_OpenPdata();
        DBG_OpenXdata();
        DBG_ClearPdata();
        DBG_ClearXdata();
        DBG_OpenXFixup();
        DBG_OpenSectionHdr();
        DBG_ClearXFixup();
        if (!fIncrDbFile)
            DBG_ClearSectionHdr();
        DBG_DeleteOmap();
    }

    // the modules that have been pre-processed come first (the CIL module last)
    LIB* plibFirst = this->plibFirst;
    MOD* pmodCil = g_pmodCIL;
    for (LIB* plib = NULL;;) {
        plib = plib == NULL ? plibFirst : plib->plibNext;
        if (plib == NULL)
            break;
        ENM_MOD enmMod = { FNextEnmMod, EndEnmCon, NULL, plib };
        while (FNextEnmMod(&enmMod)) {
            MOD* pmod = enmMod.pmod;
            if (((pmod->wFlags >> 0xc) & 1) && !((pmod->wFlags >> 6) & 1) && pmod != pmodCil) {
                pmod->Pass2Worker(this);
                if (fIncrDbFile && errInc != 0) {
                    DBG_CloseDBI();
                    return;
                }
                pmodCil = g_pmodCIL;
            }
        }
    }
    if (pmodCil != NULL)
        pmodCil->Pass2Worker(this);

    ENM_LIB enmLib = { FNextEnmLib, EndEnmCon, NULL, this->plibFirst };
    if (FNextEnmLib(&enmLib)) {
        do {
            LIB* plib = enmLib.plib;
            ENM_MOD enmMod = { FNextEnmMod, EndEnmCon, NULL, plib };
            while (FNextEnmMod(&enmMod)) {
                MOD* pmod = enmMod.pmod;
                if ((fIncrDbFile || !((pmod->wFlags >> 0xc) & 1)) && !((pmod->wFlags >> 6) & 1)) {
                    pmod->Pass2Worker(this);
                    if (fIncrDbFile && errInc != 0) {
                        DBG_CloseDBI();
                        return;
                    }
                    pmod->Close(((pmod->plib->flags >> 4) & 1) != 0);
                }
            }
            DBG_CloseCachedMod(plib);
        } while (FNextEnmLib(&enmLib));
    }
    if (!fIncrDbFile)
        this->pmodLinker->Pass2InitCommon(this->fOptRef);
    *(unsigned short*)&szCombinedFilenames = 0;
    if (cFixupErr != 0 && !(this->bFlags18c & 1))
        Fatal(NULL, 0x48d);
    this->ppdata->SortAndEmitPdata(this, fSaveXdata);
    if (fIncrDbFile && errInc != 0)
        return;
    WriteComdatMetainfo(this->fOptRef);
    this->WriteManagedSymbols();
    this->WriteComStructures();
    if (pconSelfImports != NULL)
        this->WriteSelfImports(pconSelfImports, &plextLocal);
    MSILWriteStubEntry(this);
    if (this->wMachine == 0x200)
        Ia64WriteLinkTable(this, FileWriteHandle);
    this->WriteSXdata();
    if (fPdb) {
        CON* pconJmp = this->PconFirstJmpTbl();
        if (fINCR && pconJmp != NULL) {
            SEC* psecJmp = pconJmp->pgrp->psec;
            unsigned long ibJmp = *(unsigned long*)((char*)JmpTblMgr::_pilinkinfo + 4);
            DBG_AddThunkMapDBI(rgrvaThunk, cThunk, ibJmp, psecJmp->isec, ibJmp - psecJmp->rva + pconJmp->rva, rgso, cso);
            FreePv(rgrvaThunk);
        }
        AddSectionsToDBI(this);
        if (!fIncrDbFile || g_pbSymBuf != NULL) {
            MOD* pmodLinker = this->pmodLinker;
            DBG_OpenMod(pmodLinker, this);
            for (unsigned long i = 0; i < rgpconLinkerDefined.c; i++) {
                CON* pcon = rgpconLinkerDefined.rg[i];
                if (pcon == g_pconTextBss)
                    continue;
                unsigned long cbCon = pcon->cb - pcon->cbPad;
                if (cbCon == 0)
                    continue;
                SEC* psec = pcon->pgrp->psec;
                if (psec == psecDebug)
                    continue;
                DBG_AddSecContribMod(psec->isec, pcon->rva - psec->rva, cbCon, pcon->flags, pcon->dwDataCrc, pcon->dwRelocCrc);
            }
            if (g_pbSymBuf != NULL)
                DBG_AddSymbolsMod(g_pbSymBuf, g_pbSymBufEnd - g_pbSymBuf, NULL);
            this->AddSectionAndGroupSyms();
            DBG_CloseMod(pmodLinker, this);
        }
        WriteFpoRecordsToPdb((FPOI*)((char*)this + 0x338));
        if (this->dwDbgFlags & 2) {
            SaveDebugFixup(RvaRelocType(this), 0, pconDebugDir->rva + 0x14, pconCvSignature->rva);
            bool fAny = false;
            FIXPAG* pfixpag = pfixpagHead;
            if (pfixpag != NULL) {
                do {
                    unsigned long c = pfixpag == pfixpagCur ? cxfixupCur : 0x155;
                    fAny |= c != 0;
                    DBG_AppendXFixup(c, pfixpag->rgxfixup);
                    FIXPAG* pnext = pfixpag->pfixpagNext;
                    FreePv(pfixpag);
                    pfixpag = pnext;
                } while (pfixpag != NULL);
            }
            if (!fAny) {
                XFIXUP xf = { 0, 0, 0, 0 };
                DBG_AppendXFixup(1, &xf);
            }
        }
        if (!fIncrDbFile) {
            unsigned long cbHdr;
            (this->*CbHdr)(&cbHdr);
            unsigned short csec = this->cSec;
            unsigned long cbSh = csec * 0x28;
            void* pvSh = PvAlloc(cbSh);
            FileSeek(FileWriteHandle, cbHdr, 0);
            FileRead(FileWriteHandle, pvSh, cbSh);
            if (!g_pdbgSectionHdr->Append(csec, pvSh))
                DBG_AppendSectionHdr(csec, (const _IMAGE_SECTION_HEADER*)pvSh);
            FreePv(pvSh);
        }
        DBG_CloseSectionHdr();
        DBG_CloseXFixup();
        if (fSaveXdata) {
            unsigned long rec[8];
            rec[0] = 1;
            rec[1] = 0x20;
            rec[2] = 0;
            rec[3] = 0;
            rec[4] = this->ulBaseLo;
            rec[5] = this->ulBaseHi;
            rec[6] = 0;
            rec[7] = 0;
            GRP* pgrp = PgrpFind(psecXdata, ".xdata");
            if (pgrp != NULL) {
                rec[3] = pgrp->rva;
                rec[2] = pgrp->cb;
            }
            if (!g_pdbgXdata->Append(0x20, rec))
                DBG_AppendXdata(0x20, (const unsigned char*)rec);
            if (pgrp != NULL) {
                bool fAlloc = false;
                unsigned char* pbX = PbMappedRegion(FileWriteHandle, pgrp->ibFile, pgrp->cb);
                if (pbX == NULL) {
                    pbX = (unsigned char*)PvAlloc(pgrp->cb);
                    FileSeek(FileWriteHandle, pgrp->ibFile, 0);
                    FileRead(FileWriteHandle, pbX, pgrp->cb);
                    fAlloc = true;
                }
                if (!g_pdbgXdata->Append(pgrp->cb, pbX))
                    DBG_AppendXdata(pgrp->cb, pbX);
                if (fAlloc)
                    FreePv(pbX);
            }
        }
        DBG_ClosePdata();
        DBG_CloseXdata();
        g_pdbi->SetMachineType(this->wMachine);
        DBG_CloseFpo();
        DBG_CloseDBI();
    }
    if (g_fVerbose)
        Message(0x2336);
    szPhase = szPhaseOld;
}

// @ 0x004764d0: the CLR token a symbol's name spells (a hex number)
template <class A, class B>
unsigned int __stdcall TkFromCoffSym(A* pmod, B* psym)
{
    COMRefPtr<ICOFFName> pname;
    const char* sz;
    unsigned long cch;
    if (psym->GetNameObj(&pname) < 0 || pname->GetName(&sz, &cch) < 0)
        pmod->Fatal(0x4d3);
    char* pchEnd;
    unsigned long tk = strtoul(sz, &pchEnd, 16);
    if (*pchEnd != '\0')
        pmod->Fatal(0x4d3);
    return tk;
}
// @ 0x004764d0
template unsigned int __stdcall TkFromCoffSym<MOD, ICOFFSymRO>(MOD*, ICOFFSymRO*);
// @ 0x004764d0
template unsigned int __stdcall TkFromCoffSym<MOD, ICOFFSymRW>(MOD*, ICOFFSymRW*);
