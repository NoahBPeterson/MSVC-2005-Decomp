// link.obj (link.exe 0x464b30-0x46bc3a): image building. Alternate names, default sections, section ordering,
// long-branch regions (IA64), image/section layout (CalculatePtrs), base relocations, self imports, debug directory,
// optional-header defaults, BuildImage itself, the /LINK_REPRO directory. Status: link.md.
#include "link.h"
#include <time.h>
#include <sys/stat.h>

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#ifndef C_ASSERT
#define C_ASSERT(e) typedef char __C_ASSERT__[(e) ? 1 : -1]
#endif

struct SEC; struct GRP; struct CON; struct EXTERNAL; struct ST; struct LIB; struct MOD; struct LEXT; struct FIXPAG;
struct JmpTblMgr; struct PdataMgr; struct ARGUMENT_LIST; struct NAME_LIST; struct SECS; struct SYM_DEF;
struct ENM_MOD_EXT; struct ENM_CON; struct IObjectContrib; struct IEnumContrib; struct BASEREL_INFO_; struct PLIST;
struct EXTERNAL_LIST;
class IMAGE;
class CTickCount;
class CCoffContrib {                        // coffobj: the one static the layout code clears
protected:
    static bool _fRelocsInUse;              // 0x4a58cc
    friend class IMAGE;
};

template <class T> class Array {            // growable vector (image.obj setSize)
public:
    T* rg;                                  // 0x00
    unsigned int c;                         // 0x04 elements in use
    unsigned int cMax;                      // 0x08 allocated
    int setSize(unsigned int cNew);         // ?setSize@?$Array@...@@QAEHI@Z
};

struct BASEREL_INFO {                       // incremental base-relocation table (IMAGE+0x35c)
    unsigned long* rgrva;                   // 0x00 file offset of each page's block
    unsigned long cPages;                   // 0x04
    unsigned long rvaBase;                  // 0x08
};

struct ALTERNATE_NAME {                     // /ALTERNATENAME
    char* szFrom;                           // 0x00
    char* szTo;                             // 0x04
    ALTERNATE_NAME* paltNext;               // 0x08
    bool fWeak;                             // 0x0c
};

struct LONG_BRANCH_REGION {                 // IA64 long-branch thunk region
    LONG_BRANCH_REGION* plbrNext;           // 0x00
    CON* pcon;                              // 0x04
    unsigned long cbMax;                    // 0x08
    unsigned long cbUsed;                   // 0x0c
    void* rgb;                              // 0x10
};

struct BASE_RELOC {                         // one pending base relocation (12 bytes)
    unsigned short wType;                   // 0x00 IMAGE_REL_BASED_*
    short swExtra;                          // 0x02
    unsigned long rva;                      // 0x04
    unsigned long ulExtra;                  // 0x08
};

struct FIXUP { unsigned short wType; unsigned short wExtra; unsigned long ulA; unsigned long ulB; };
struct FIXPAG {                             // page of debug fixups (SaveDebugFixup)
    FIXPAG* pfixpagNext;
    FIXUP rgfixup[0x155];
};

struct EXTERNAL_LIST { EXTERNAL* pext; EXTERNAL_LIST* pelNext; };
struct LEXT { EXTERNAL* pextImp; LEXT* plextNext; };
struct PLIST { PLIST* plNext; void* pv; };
struct ORPHAN { ORPHAN* pNext; void* pv; unsigned long kind; };
struct ARGUMENT_LIST { char _pad[8]; const wchar_t* szTarget; };

struct NAME_LIST_ENTRY {                    // /MERGE switch
    MOD* pmod;                              // 0x00
    const wchar_t* szFrom;                  // 0x04
    const wchar_t* szTo;                    // 0x08
    NAME_LIST_ENTRY* pnleNext;              // 0x0c
};
struct NAME_LIST { NAME_LIST_ENTRY* pnleFirst; NAME_LIST_ENTRY* pnleLast; unsigned int cnle; };

struct UTF8_NAME_ENTRY {                    // /SECTION and /ORDER names
    void* pv0;                              // 0x00
    wchar_t* szW;                           // 0x04
    char* szUtf8;                           // 0x08
    unsigned short wFlags;                  // 0x0c 0x100: matched a section
    UTF8_NAME_ENTRY* pnleNext;              // 0x10
};
struct UTF8_NAME_LIST { UTF8_NAME_ENTRY* pnleFirst; UTF8_NAME_ENTRY* pnleLast; unsigned int cnle; };

struct ENM_MOD_EXT {                        // enumeration of the modules that reference an external
    bool (__stdcall* pfnNext)(ENM_MOD_EXT*);   // 0x00
    void (__stdcall* pfnEnd)(ENM_CON*);     // 0x04
    MOD* pmod;                              // 0x08
    EXTERNAL* pext;                         // 0x0c
    unsigned long ul0;                      // 0x10
    unsigned long ul1;                      // 0x14
};

struct ARMTHUNKREGION {                     // 0x4a53e8
    CON* pcon;                              // 0x00
    char _pad[8];
    unsigned long rvaThunk;                 // 0x0c
    bool fPlaced;                           // 0x10
    unsigned long cbThunks;                 // 0x14
};

struct IDLStuff {                           // 0x4b2c80
    char _pad0[4];
    bool fOutput;                           // 0x04
    char _pad1[0x3b];
    Array<int> rgi;                         // 0x40
    unsigned long ul4c_pad;
    Array<void*> rgpv;                      // 0x4c (approximate)
};

class CTickCount {                          // cor.obj
public:
    CTickCount(FILE* pf, CTickCount* ptic, const wchar_t* szLabel);
    ~CTickCount();
    bool LapTime(const wchar_t* szA, const wchar_t* szB);
    void FinalTime(void);                   // 0x429a30 (the destructor's body; ICF alias)
    char _body[0x20];
};

struct IUnk { virtual long QueryInterface(); virtual unsigned long AddRef(); virtual unsigned long Release(); };
struct IObjectContrib : IUnk {
    virtual long v3(); virtual long v4(); virtual long v5(); virtual long v6(); virtual long v7(); virtual long v8();
    virtual long v9(); virtual long v10(); virtual long v11(); virtual long v12(); virtual long v13();
    virtual long v14(); virtual long v15();
    virtual long GetCbRaw(unsigned long* pcb);      // slot 16 (0x40)
};
struct IEnumContrib : IUnk {
    virtual long v3(); virtual long v4(); virtual long v5(); virtual long v6(); virtual long v7(); virtual long v8();
    virtual long v9();
    virtual long GetContrib(unsigned long iSec, IObjectContrib** ppobj);   // slot 10 (0x28)
};

struct PdataMgr {                           // pdatamgr.obj
    char _pad0[4];
    unsigned long cRfe;                     // 0x04 [C 0x469640]
    char _pad1[0x30];
    unsigned long cbRFEFixed;               // 0x38 [C 0x466450]
    unsigned short wMachine;                // 0x3c [C 0x46b0ca]
    unsigned char bFixed;                   // 0x3e
    unsigned char bDbg;                     // 0x3f
    void SetCbRFEMax(unsigned long cb);     // 0x487a60
    unsigned long CbRFE(void) const;        // 0x4873d0
    bool FInit(void);                       // 0x487530
};

struct JmpTblMgr {                          // incr.obj (IA64 jump tables)
    char _pad0[4];
    CON* pconCur;                           // 0x04
    char _pad1[0x3fc];
    unsigned long cTbl;                     // 0x404
    CON* PconCreateJmpTbl(IMAGE* pimage, GRP* pgrp, unsigned long rva);     // 0x459490
    CON* PconNearestJmpTbl(unsigned long rva);                              // 0x459730
};


struct SEC {
    char* szName;   // 0x0
    SEC* psecNext;   // 0x4
    SEC* psecMerge;   // 0x8
    GRP* pgrpHead;   // 0xc
    unsigned short isec;   // 0x10
    char _pad0[0x2];
    unsigned long rva;   // 0x14
    unsigned long foAligned;   // 0x18
    unsigned long cb;   // 0x1c
    unsigned long cbVirt;   // 0x20
    unsigned long cbRaw;   // 0x24
    unsigned long foRaw;   // 0x28
    unsigned long flags;   // 0x2c
    char _pad1[0x4];
    unsigned long cbAlign;   // 0x34
    unsigned char bMergedWarn;   // 0x38

};
C_ASSERT(FIELD_OFFSET(SEC, szName) == 0x0);
C_ASSERT(FIELD_OFFSET(SEC, psecNext) == 0x4);
C_ASSERT(FIELD_OFFSET(SEC, psecMerge) == 0x8);
C_ASSERT(FIELD_OFFSET(SEC, pgrpHead) == 0xc);
C_ASSERT(FIELD_OFFSET(SEC, isec) == 0x10);
C_ASSERT(FIELD_OFFSET(SEC, rva) == 0x14);
C_ASSERT(FIELD_OFFSET(SEC, foAligned) == 0x18);
C_ASSERT(FIELD_OFFSET(SEC, cb) == 0x1c);
C_ASSERT(FIELD_OFFSET(SEC, cbVirt) == 0x20);
C_ASSERT(FIELD_OFFSET(SEC, cbRaw) == 0x24);
C_ASSERT(FIELD_OFFSET(SEC, foRaw) == 0x28);
C_ASSERT(FIELD_OFFSET(SEC, flags) == 0x2c);
C_ASSERT(FIELD_OFFSET(SEC, cbAlign) == 0x34);
C_ASSERT(FIELD_OFFSET(SEC, bMergedWarn) == 0x38);

struct GRP {
    char* szName;   // 0x0
    char _pad0[0x4];
    SEC* psec;   // 0x8
    GRP* pgrpNext;   // 0xc
    CON* pconHead;   // 0x10
    CON* pconTail;   // 0x14
    unsigned long cpcon;   // 0x18
    unsigned long rva;   // 0x1c
    unsigned long foRaw;   // 0x20
    unsigned long cb;   // 0x24
    unsigned short wAlign;   // 0x28
    char _pad1[0x2];

};
C_ASSERT(FIELD_OFFSET(GRP, szName) == 0x0);
C_ASSERT(FIELD_OFFSET(GRP, psec) == 0x8);
C_ASSERT(FIELD_OFFSET(GRP, pgrpNext) == 0xc);
C_ASSERT(FIELD_OFFSET(GRP, pconHead) == 0x10);
C_ASSERT(FIELD_OFFSET(GRP, pconTail) == 0x14);
C_ASSERT(FIELD_OFFSET(GRP, cpcon) == 0x18);
C_ASSERT(FIELD_OFFSET(GRP, rva) == 0x1c);
C_ASSERT(FIELD_OFFSET(GRP, foRaw) == 0x20);
C_ASSERT(FIELD_OFFSET(GRP, cb) == 0x24);
C_ASSERT(FIELD_OFFSET(GRP, wAlign) == 0x28);

struct CON {
    void Warning(unsigned int msg, ...) const;      // 0x429300
    void Fatal(unsigned int msg, ...) const;        // 0x4292b0
    unsigned long rva;   // 0x0
    unsigned long flags;   // 0x4
    unsigned long cb;   // 0x8
    unsigned long foRaw;   // 0xc
    MOD* pmod;   // 0x10
    GRP* pgrp;   // 0x14
    CON* pconNext;   // 0x18
    unsigned long cbPad;   // 0x1c
    char _pad0[0x15];
    unsigned char bFlags2;   // 0x35
    char _pad1[0x2];
    unsigned long cThunk;   // 0x38
    CON* pconAlias;   // 0x3c

};
C_ASSERT(FIELD_OFFSET(CON, rva) == 0x0);
C_ASSERT(FIELD_OFFSET(CON, flags) == 0x4);
C_ASSERT(FIELD_OFFSET(CON, cb) == 0x8);
C_ASSERT(FIELD_OFFSET(CON, foRaw) == 0xc);
C_ASSERT(FIELD_OFFSET(CON, pmod) == 0x10);
C_ASSERT(FIELD_OFFSET(CON, pgrp) == 0x14);
C_ASSERT(FIELD_OFFSET(CON, pconNext) == 0x18);
C_ASSERT(FIELD_OFFSET(CON, cbPad) == 0x1c);
C_ASSERT(FIELD_OFFSET(CON, bFlags2) == 0x35);
C_ASSERT(FIELD_OFFSET(CON, cThunk) == 0x38);
C_ASSERT(FIELD_OFFSET(CON, pconAlias) == 0x3c);

struct EXTERNAL {
    unsigned long flags;   // 0x0
    unsigned long ibName;   // 0x4
    unsigned long cbCommon;   // 0x8
    unsigned long value;   // 0xc
    CON* pcon;   // 0x10
    char _pad0[0x6];
    unsigned char bFlags;   // 0x1a
    char _pad1[0x1];
    unsigned long rva;   // 0x1c
    EXTERNAL* pextIncrNext;   // 0x20
    EXTERNAL* pextNext;   // 0x24
    unsigned long flags2;   // 0x28
    unsigned long offIncr;   // 0x2c

};
C_ASSERT(FIELD_OFFSET(EXTERNAL, flags) == 0x0);
C_ASSERT(FIELD_OFFSET(EXTERNAL, ibName) == 0x4);
C_ASSERT(FIELD_OFFSET(EXTERNAL, cbCommon) == 0x8);
C_ASSERT(FIELD_OFFSET(EXTERNAL, value) == 0xc);
C_ASSERT(FIELD_OFFSET(EXTERNAL, pcon) == 0x10);
C_ASSERT(FIELD_OFFSET(EXTERNAL, bFlags) == 0x1a);
C_ASSERT(FIELD_OFFSET(EXTERNAL, rva) == 0x1c);
C_ASSERT(FIELD_OFFSET(EXTERNAL, pextIncrNext) == 0x20);
C_ASSERT(FIELD_OFFSET(EXTERNAL, pextNext) == 0x24);
C_ASSERT(FIELD_OFFSET(EXTERNAL, flags2) == 0x28);
C_ASSERT(FIELD_OFFSET(EXTERNAL, offIncr) == 0x2c);

struct ST {
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ul);   // 0x495230
    void AllowInserts(void);                        // 0x4958b0
    EXTERNAL* SearchExternSz(const char* sz);       // 0x495340
    void PrintUndefinedExternals(bool f);           // 0x48c8e0
    char* pbStrings;   // 0x0
    char _pad0[0x1c];
    EXTERNAL* pextFirst;   // 0x20

};
C_ASSERT(FIELD_OFFSET(ST, pbStrings) == 0x0);
C_ASSERT(FIELD_OFFSET(ST, pextFirst) == 0x20);

struct LIB {
    char _pad0[0x40];
    MOD* pmodFirst;   // 0x40
    LIB* plibNext;   // 0x44
    char _pad1[0x5c];

};
C_ASSERT(FIELD_OFFSET(LIB, pmodFirst) == 0x40);
C_ASSERT(FIELD_OFFSET(LIB, plibNext) == 0x44);

struct MOD {
    void Warning(unsigned int msg, ...) const;      // 0x47f3d0
    void Fatal(unsigned int msg, ...) const;        // 0x47f230
    void Close(bool f);                             // 0x4123d0
    char _pad0[0x8];
    const wchar_t* szName;   // 0x8
    char _pad1[0x5c];
    unsigned long cLinkerCon;   // 0x68
    char _pad2[0x8];
    unsigned long ulMachineFlags;   // 0x74
    char _pad3[0x4];
    EXTERNAL_LIST* pextlCommon;   // 0x7c
    char _pad4[0x1c];
    CON* pconBase;   // 0x9c
    MOD* pmodNext;   // 0xa0
    char _pad5[0x4];
    EXTERNAL* pextIncrHead;   // 0xa8
    unsigned short wFlags;   // 0xac
    char _pad6[0xa];
    IEnumContrib* penum;   // 0xb8

};
C_ASSERT(FIELD_OFFSET(MOD, szName) == 0x8);
C_ASSERT(FIELD_OFFSET(MOD, cLinkerCon) == 0x68);
C_ASSERT(FIELD_OFFSET(MOD, ulMachineFlags) == 0x74);
C_ASSERT(FIELD_OFFSET(MOD, pextlCommon) == 0x7c);
C_ASSERT(FIELD_OFFSET(MOD, pconBase) == 0x9c);
C_ASSERT(FIELD_OFFSET(MOD, pmodNext) == 0xa0);
C_ASSERT(FIELD_OFFSET(MOD, pextIncrHead) == 0xa8);
C_ASSERT(FIELD_OFFSET(MOD, wFlags) == 0xac);
C_ASSERT(FIELD_OFFSET(MOD, penum) == 0xb8);

class IMAGE {
public:
    char _pad0[0x3c];
    unsigned long ulImageBaseHdr;   // 0x3c
    unsigned short wMachine;   // 0x40
    unsigned short cSec;   // 0x42
    unsigned long ulTimeDate;   // 0x44
    char _pad1[0xa];
    unsigned short wCharacteristics;   // 0x52
    char _pad2[0x4];
    unsigned long cbCode;   // 0x58
    unsigned long cbInitData;   // 0x5c
    unsigned long cbUninitData;   // 0x60
    unsigned long rvaEntry;   // 0x64
    unsigned long rvaFirstSec;   // 0x68
    unsigned long ulBaseLo;   // 0x6c
    unsigned long ulBaseHi;   // 0x70
    unsigned long cbSecAlign;   // 0x74
    unsigned long cbFileAlign;   // 0x78
    char _pad3[0x8];
    unsigned short wSubsysMajor;   // 0x84
    unsigned short wSubsysMinor;   // 0x86
    char _pad4[0x4];
    unsigned long cbImage;   // 0x8c
    unsigned long cbHeaders;   // 0x90
    char _pad5[0x4];
    unsigned short wSubsystem;   // 0x98
    unsigned short wDllChar;   // 0x9a
    char _pad6[0xac];
    bool fPadCode;   // 0x148
    char _pad7[0x1];
    bool fUserBase;   // 0x14a
    bool fChecksum;   // 0x14b
    char _pad8[0x4];
    bool fDriver;   // 0x150
    bool fEncSyms;   // 0x151
    bool fFixed;   // 0x152
    char _pad9[0x1];
    bool fNoMidl;   // 0x154
    bool fFullLink;   // 0x155
    char _pad10[0x2];
    bool fInfo;   // 0x158
    char _pad11[0x6];
    bool fNoOptIdata;   // 0x15f
    char _pad12[0x1];
    bool fIcf;   // 0x161
    bool fOptRef;   // 0x162
    bool fWin98Opt;   // 0x163
    bool fLbrOpt;   // 0x164
    char _pad13[0x1];
    bool fNoReloc;   // 0x166
    char _pad14[0x6];
    bool fAssembly;   // 0x16d
    char _pad15[0x6];
    int clrType;   // 0x174
    char _pad16[0x8];
    unsigned long cbLbrMin;   // 0x180
    unsigned long fDebug;   // 0x184
    unsigned long dwDbgFlags;   // 0x188
    unsigned long dwUndefFlags;   // 0x18c
    char _pad17[0xc];
    unsigned long dwVerbose;   // 0x19c
    const wchar_t* szRelocsFile;   // 0x1a0
    char _pad18[0x5c];
    unsigned long dwOpt;   // 0x200
    char _pad19[0x4];
    PLIST* plistTce;   // 0x208
    char _pad20[0x24];
    ALTERNATE_NAME* palt;   // 0x230
    SEC* psecFirst;   // 0x234
    SEC** ppsecLast;   // 0x238
    LIB* plibFirst;   // 0x23c
    char _pad21[0xc];
    LIB* plibRes;   // 0x24c
    ST* pst;   // 0x250
    char _pad22[0x4];
    unsigned char* pbDosStub;   // 0x258
    unsigned long cbDosStub;   // 0x25c
    unsigned long cbHdrProdid;   // 0x260
    unsigned long rvaCvSig;   // 0x264
    char _pad23[0x4];
    unsigned long rvaFirstNonCode;   // 0x26c
    unsigned long rvaExport;   // 0x270
    unsigned long cbExport;   // 0x274
    unsigned long rvaImport;   // 0x278
    unsigned long cbImport;   // 0x27c
    unsigned long rvaResource;   // 0x280
    unsigned long cbResource;   // 0x284
    unsigned long rvaException;   // 0x288
    unsigned long cbException;   // 0x28c
    char _pad24[0x8];
    unsigned long rvaBaseReloc;   // 0x298
    unsigned long cbBaseReloc;   // 0x29c
    unsigned long rvaDebug;   // 0x2a0
    unsigned long cbDebug;   // 0x2a4
    char _pad25[0x8];
    unsigned long rvaGp;   // 0x2b0
    char _pad26[0x4];
    unsigned long rvaTls;   // 0x2b8
    unsigned long cbTls;   // 0x2bc
    unsigned long rvaLoadCfg;   // 0x2c0
    unsigned long cbLoadCfg;   // 0x2c4
    char _pad27[0x8];
    unsigned long rvaIat;   // 0x2d0
    unsigned long cbIat;   // 0x2d4
    unsigned long rvaDelayImp;   // 0x2d8
    unsigned long cbDelayImp;   // 0x2dc
    unsigned long rvaComDesc;   // 0x2e0
    unsigned long cbComDesc;   // 0x2e4
    char _pad28[0x38];
    unsigned long guid0;   // 0x320
    unsigned long guid1;   // 0x324
    unsigned long guid2;   // 0x328
    unsigned long guid3;   // 0x32c
    char _pad29[0x4];
    unsigned long ulPdbAge;   // 0x334
    unsigned long cbHdrExtra;   // 0x338
    unsigned long cFpo;   // 0x33c
    char _pad30[0x4];
    void* pvFpo;   // 0x344
    char _pad31[0x4];
    PdataMgr* ppdata;   // 0x34c
    char _pad32[0x4];
    JmpTblMgr* pjmptbl;   // 0x354
    char _pad33[0x4];
    BASEREL_INFO brinfo;   // 0x35c
    char _pad34[0x14];
    MOD* pmodLinkerDef;   // 0x37c
    char _pad35[0x8];
    wchar_t* wszPdbCopy;   // 0x388
    char _pad36[0x4];
    CON* pconEntry;   // 0x390
    char _pad37[0x2d];
    bool fDll;   // 0x3c1
    char _pad38[0x1];
    bool fSafeSeh;   // 0x3c3
    bool fClrIl;   // 0x3c4
    bool fClrPure;   // 0x3c5
    char _pad39[0x2];
    LTCG_ROOTS;
private:
    void CreateDefaultSections(void);                                    // 0x464e10
    unsigned long CbBuildProdidBlock(void** ppv);                        // 0x4650e0
    bool FMergeSectionsSzSz(MOD* pmod, const char* szFrom, const char* szTo);   // 0x4652b0
    void ProcessMergeSwitches(void);                                     // 0x465410
    void MarkNonPAGESections(void);                                      // 0x465530
    bool FMergeBssIntoData(void) const;                                  // 0x465610
    bool FOptimizeIdata(void) const;                                     // 0x465650
    void OptimizeIdata(void);                                            // 0x4656b0
    unsigned short CsecNonEmpty(void);                                   // 0x465aa0
    void OrderSections(void);                                            // 0x465c70
    bool FCheckAddJumpTable(unsigned long*, unsigned long*, CON*, CON*, unsigned long, GRP*);   // 0x4660a0
    bool FUpdateLongBranchRegion(unsigned long*, unsigned long*, CON*, CON*, unsigned long, GRP*);   // 0x4661e0
    void CalculatePtrs(unsigned long* prva, unsigned long* pfo);         // 0x466450
    void EmitSectionHeaders(void);                                       // 0x467160
    void AllocateCommon(void);                                           // 0x467390
    void CheckForWin32Imports(void);                                     // 0x467400
    void ImportSemantics(void);                                          // 0x467530
    void DefineSelfImports(CON** ppcon, LEXT** pplext);                  // 0x467870
    void DefineImageBaseSymbol(void);                                    // 0x467bd0
    void DefineENCSymbols(CON** ppcon, LEXT** pplext);                   // 0x467e80
    void InitializeBaseRelocations(void);                                // 0x467ff0
    void WriteBaseRelocationsToFile(const unsigned short* szFile);       // 0x468490
    void WriteBaseRelocations(void);                                     // 0x468550
    void WriteSelfImports(CON* pcon, LEXT** pplext);                     // 0x468ea0
    void WriteENCSymbols(void);                                          // 0x469120
    void WriteDebugInfo(void);                                           // 0x4691e0
    bool FDefaultOptWin98(void);                                         // 0x469470
    void UpdateOptionalHeader(void);                                     // 0x469640
    void SortLibMods(void);                                              // 0x469970
    // defined in other modules (declared here with the access the PDB names give them)
    void SortDelayIdata(void);                                           // delay.obj 0x43ab70
    void OrderSemantics(void);                                           // order.obj 0x485ce0
    void ICFAnalysis(void);                                              // icf.obj 0x455830
    void VerboseICF(void);                                               // icf.obj 0x4559a0
    CON* PconCreateJumpTable(void);                                      // incr.obj 0x4595b0
public:
    void ResolveEntryPoint(const char* szEntry, bool f);                 // 0x4659a0
    unsigned long CalculateSectionSize(SEC* psec);                       // 0x467d00
    unsigned long CbTextSection(void);                                   // 0x467da0
    void EmitRelocations(void);                                          // 0x468b70
    void CheckCRTSection(const char* szSec);                             // 0x469dc0
    int BuildImage(void);                                                // 0x469f20
    SEC* PsecNewNoMerge(MOD* pmod, const char* szName, unsigned long flags);                        // contrib.obj
    SEC* PsecFindNoMerge(MOD* pmod, const char* szName, unsigned long flags, bool* pf);             // contrib.obj
    SEC* PsecFindNoFlags(const char* szName);                                                       // contrib.obj
    SEC* PsecFind(MOD* pmod, const char* szName, unsigned long flags, bool* pf);                    // contrib.obj
    SEC* PsecNew(MOD* pmod, const char* szName, unsigned long flags);                               // contrib.obj
    GRP* PgrpNew(const char* szName, SEC* psec, const char* szOther);                               // contrib.obj
    CON* PconNew(MOD*, MOD*, const char*, unsigned long, unsigned long);                            // contrib.obj
    void ResolveExternalsInLibs(bool, bool);                             // lnkp1.obj
    bool FBuildGraph(void) const;                                        // am.obj
    bool FPureMSIL(void) const;                                          // cimplib.obj
    void ContribInit(void);                                              // contrib.obj
    void PrepClrResources(void);                                         // cor.obj
    void GenerateTransitions(void);                                      // cor.obj
    void CalcShortSection(void);                                         // ia64.obj
    void Pass1(void);                                                    // lnkp1.obj
    void Pass2(CON* pcon, LEXT* plext);                                  // lnkp2.obj
    void ResolveLinkerDefinedSymbols(void);                              // ltcg.obj
    void ResetExternalSymbolTable(void);                                 // ltcg.obj
    void BuildExternalSymbolTable(void);                                 // ltcg.obj
    void ResetManagedTransitions(void);                                  // image.obj
    void ResolveManagedSymbols(bool f);                                  // image.obj
    void Checksum(void);                                                 // shared.obj

};
C_ASSERT(FIELD_OFFSET(IMAGE, ulImageBaseHdr) == 0x3c);
C_ASSERT(FIELD_OFFSET(IMAGE, wMachine) == 0x40);
C_ASSERT(FIELD_OFFSET(IMAGE, cSec) == 0x42);
C_ASSERT(FIELD_OFFSET(IMAGE, ulTimeDate) == 0x44);
C_ASSERT(FIELD_OFFSET(IMAGE, wCharacteristics) == 0x52);
C_ASSERT(FIELD_OFFSET(IMAGE, cbCode) == 0x58);
C_ASSERT(FIELD_OFFSET(IMAGE, cbInitData) == 0x5c);
C_ASSERT(FIELD_OFFSET(IMAGE, cbUninitData) == 0x60);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaEntry) == 0x64);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaFirstSec) == 0x68);
C_ASSERT(FIELD_OFFSET(IMAGE, ulBaseLo) == 0x6c);
C_ASSERT(FIELD_OFFSET(IMAGE, ulBaseHi) == 0x70);
C_ASSERT(FIELD_OFFSET(IMAGE, cbSecAlign) == 0x74);
C_ASSERT(FIELD_OFFSET(IMAGE, cbFileAlign) == 0x78);
C_ASSERT(FIELD_OFFSET(IMAGE, wSubsysMajor) == 0x84);
C_ASSERT(FIELD_OFFSET(IMAGE, wSubsysMinor) == 0x86);
C_ASSERT(FIELD_OFFSET(IMAGE, cbImage) == 0x8c);
C_ASSERT(FIELD_OFFSET(IMAGE, cbHeaders) == 0x90);
C_ASSERT(FIELD_OFFSET(IMAGE, wSubsystem) == 0x98);
C_ASSERT(FIELD_OFFSET(IMAGE, wDllChar) == 0x9a);
C_ASSERT(FIELD_OFFSET(IMAGE, fPadCode) == 0x148);
C_ASSERT(FIELD_OFFSET(IMAGE, fUserBase) == 0x14a);
C_ASSERT(FIELD_OFFSET(IMAGE, fChecksum) == 0x14b);
C_ASSERT(FIELD_OFFSET(IMAGE, fDriver) == 0x150);
C_ASSERT(FIELD_OFFSET(IMAGE, fEncSyms) == 0x151);
C_ASSERT(FIELD_OFFSET(IMAGE, fFixed) == 0x152);
C_ASSERT(FIELD_OFFSET(IMAGE, fNoMidl) == 0x154);
C_ASSERT(FIELD_OFFSET(IMAGE, fFullLink) == 0x155);
C_ASSERT(FIELD_OFFSET(IMAGE, fInfo) == 0x158);
C_ASSERT(FIELD_OFFSET(IMAGE, fNoOptIdata) == 0x15f);
C_ASSERT(FIELD_OFFSET(IMAGE, fIcf) == 0x161);
C_ASSERT(FIELD_OFFSET(IMAGE, fOptRef) == 0x162);
C_ASSERT(FIELD_OFFSET(IMAGE, fWin98Opt) == 0x163);
C_ASSERT(FIELD_OFFSET(IMAGE, fLbrOpt) == 0x164);
C_ASSERT(FIELD_OFFSET(IMAGE, fNoReloc) == 0x166);
C_ASSERT(FIELD_OFFSET(IMAGE, fAssembly) == 0x16d);
C_ASSERT(FIELD_OFFSET(IMAGE, clrType) == 0x174);
C_ASSERT(FIELD_OFFSET(IMAGE, cbLbrMin) == 0x180);
C_ASSERT(FIELD_OFFSET(IMAGE, fDebug) == 0x184);
C_ASSERT(FIELD_OFFSET(IMAGE, dwDbgFlags) == 0x188);
C_ASSERT(FIELD_OFFSET(IMAGE, dwUndefFlags) == 0x18c);
C_ASSERT(FIELD_OFFSET(IMAGE, dwVerbose) == 0x19c);
C_ASSERT(FIELD_OFFSET(IMAGE, szRelocsFile) == 0x1a0);
C_ASSERT(FIELD_OFFSET(IMAGE, dwOpt) == 0x200);
C_ASSERT(FIELD_OFFSET(IMAGE, plistTce) == 0x208);
C_ASSERT(FIELD_OFFSET(IMAGE, palt) == 0x230);
C_ASSERT(FIELD_OFFSET(IMAGE, psecFirst) == 0x234);
C_ASSERT(FIELD_OFFSET(IMAGE, ppsecLast) == 0x238);
C_ASSERT(FIELD_OFFSET(IMAGE, plibFirst) == 0x23c);
C_ASSERT(FIELD_OFFSET(IMAGE, plibRes) == 0x24c);
C_ASSERT(FIELD_OFFSET(IMAGE, pst) == 0x250);
C_ASSERT(FIELD_OFFSET(IMAGE, pbDosStub) == 0x258);
C_ASSERT(FIELD_OFFSET(IMAGE, cbDosStub) == 0x25c);
C_ASSERT(FIELD_OFFSET(IMAGE, cbHdrProdid) == 0x260);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaCvSig) == 0x264);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaFirstNonCode) == 0x26c);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaExport) == 0x270);
C_ASSERT(FIELD_OFFSET(IMAGE, cbExport) == 0x274);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaImport) == 0x278);
C_ASSERT(FIELD_OFFSET(IMAGE, cbImport) == 0x27c);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaResource) == 0x280);
C_ASSERT(FIELD_OFFSET(IMAGE, cbResource) == 0x284);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaException) == 0x288);
C_ASSERT(FIELD_OFFSET(IMAGE, cbException) == 0x28c);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaBaseReloc) == 0x298);
C_ASSERT(FIELD_OFFSET(IMAGE, cbBaseReloc) == 0x29c);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaDebug) == 0x2a0);
C_ASSERT(FIELD_OFFSET(IMAGE, cbDebug) == 0x2a4);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaGp) == 0x2b0);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaTls) == 0x2b8);
C_ASSERT(FIELD_OFFSET(IMAGE, cbTls) == 0x2bc);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaLoadCfg) == 0x2c0);
C_ASSERT(FIELD_OFFSET(IMAGE, cbLoadCfg) == 0x2c4);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaIat) == 0x2d0);
C_ASSERT(FIELD_OFFSET(IMAGE, cbIat) == 0x2d4);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaDelayImp) == 0x2d8);
C_ASSERT(FIELD_OFFSET(IMAGE, cbDelayImp) == 0x2dc);
C_ASSERT(FIELD_OFFSET(IMAGE, rvaComDesc) == 0x2e0);
C_ASSERT(FIELD_OFFSET(IMAGE, cbComDesc) == 0x2e4);
C_ASSERT(FIELD_OFFSET(IMAGE, guid0) == 0x320);
C_ASSERT(FIELD_OFFSET(IMAGE, guid1) == 0x324);
C_ASSERT(FIELD_OFFSET(IMAGE, guid2) == 0x328);
C_ASSERT(FIELD_OFFSET(IMAGE, guid3) == 0x32c);
C_ASSERT(FIELD_OFFSET(IMAGE, ulPdbAge) == 0x334);
C_ASSERT(FIELD_OFFSET(IMAGE, cbHdrExtra) == 0x338);
C_ASSERT(FIELD_OFFSET(IMAGE, cFpo) == 0x33c);
C_ASSERT(FIELD_OFFSET(IMAGE, pvFpo) == 0x344);
C_ASSERT(FIELD_OFFSET(IMAGE, ppdata) == 0x34c);
C_ASSERT(FIELD_OFFSET(IMAGE, pjmptbl) == 0x354);
C_ASSERT(FIELD_OFFSET(IMAGE, brinfo) == 0x35c);
C_ASSERT(FIELD_OFFSET(IMAGE, pmodLinkerDef) == 0x37c);
C_ASSERT(FIELD_OFFSET(IMAGE, wszPdbCopy) == 0x388);
C_ASSERT(FIELD_OFFSET(IMAGE, pconEntry) == 0x390);
C_ASSERT(FIELD_OFFSET(IMAGE, fDll) == 0x3c1);
C_ASSERT(FIELD_OFFSET(IMAGE, fSafeSeh) == 0x3c3);
C_ASSERT(FIELD_OFFSET(IMAGE, fClrIl) == 0x3c4);
C_ASSERT(FIELD_OFFSET(IMAGE, fClrPure) == 0x3c5);


// ---- globals not in link.h (VA, PDB type) ----
extern const wchar_t* const szPhase;                    // 0x4a530c ?szPhase@@3PBGB (assigned through a cast)
extern const wchar_t* const OutFilename;                // 0x4a6228
extern LONG_BRANCH_REGION** pplbrTail;                  // 0x4a5308
extern ARMTHUNKREGION ArmThunkRegion;                   // 0x4a53e8
extern bool g_fSEHEmpty;                                // 0x4a58ce
extern CON* pconMSILNullImportDescriptor;               // 0x4a5940
struct CMetaError { static unsigned int m_cerror; };    // 0x4a59ac
extern LEXT* g_plextTextBss;                            // 0x4a5a04
extern CON* g_pconTextBss;                              // 0x4a5a08
extern bool fNoBaseRelocs;                              // 0x4a5a0c
extern unsigned long rvaGpMax;                          // 0x4a5a10
extern unsigned long rvaGp;                             // 0x4a5a14
extern FILE* pfileReproResponse;                        // 0x4a5a18
extern wchar_t* szReproDir;                             // 0x4a5a1c
extern char* EntryPointName;                            // 0x4a5a24
extern unsigned long (__thiscall IMAGE::*CbHdr)(unsigned long*);                              // 0x4a5a2c
extern void (__thiscall IMAGE::*WriteSecHeader)(int, SEC*, _IMAGE_SECTION_HEADER*);           // 0x4a5a30
extern void (__thiscall IMAGE::*WriteHeader)(int);                                            // 0x4a5a34
extern LIB* plibCmdLineObjs;                            // 0x4a5a3c
extern CON* pconDebugDir;                               // 0x4a5a40
extern CON* pconCvSignature;                            // 0x4a5a44
extern bool fReproducible;                              // 0x4a5a52
extern unsigned long cxfixupCur;                        // 0x4a5a54
extern unsigned long cfixpag;                           // 0x4a5a58
extern FIXPAG* pfixpagCur;                              // 0x4a5a5c
extern FIXPAG* pfixpagHead;                             // 0x4a5a60
extern bool fImageMappedAsFile;                         // 0x4a5a6d
extern bool fMultipleDefinitions;                       // 0x4a5a6f
extern EXTERNAL* pextGp;                                // 0x4a5a70
extern BASE_RELOC* pbrEnd;                              // 0x4a5a74
extern bool BadFuzzyMatch;                              // 0x4a5e8a
extern BASE_RELOC* pbrCur;                              // 0x4a5e8c
extern BASE_RELOC* rgbr;                                // 0x4a5e90
extern EXTERNAL* pextComEntry;                          // 0x4a5e98
extern CON* pconMSILStubEntry;                          // 0x4a5e9c
extern EXTERNAL* pextEntry;                             // 0x4a5ea0
extern LONG_BRANCH_REGION* plbrHead;                    // 0x4a5ea4
extern GRP* pgrpFpoData;                                // 0x4a5ea8
extern GRP* pgrpExport;                                 // 0x4a5eac
extern GRP* pgrpCvTypes;                                // 0x4a5eb0
extern GRP* pgrpCvSymbols;                              // 0x4a5eb4
extern GRP* pgrpCvPTypes;                               // 0x4a5eb8
extern SEC* psecResource;                               // 0x4a5ebc
extern SEC* psecReadOnlyData;                           // 0x4a5ec0
extern SEC* g_psecTextBss;                              // 0x4a5ec4
extern SEC* psecIdata5;                                 // 0x4a5ec8
extern SEC* psecIdata2;                                 // 0x4a5ecc
extern SEC* psecDelayLoadDescriptor;                    // 0x4a5ed0
extern SEC* psecImportDescriptor;                       // 0x4a5ed4
extern SEC* psecXdata;                                  // 0x4a5ed8
extern SEC* psecVsData;                                 // 0x4a5edc
extern SEC* psecGpData;                                 // 0x4a5ee0
extern SEC* psecExport;                                 // 0x4a5ee4
extern SEC* psecException;                              // 0x4a5ee8
extern SEC* psecDebug;                                  // 0x4a5eec
extern SEC* psecData;                                   // 0x4a5ef0
extern SEC* psecCommon;                                 // 0x4a5ef4
extern SEC* psecBaseReloc;                              // 0x4a5ef8
extern MOD* g_pmodCIL;                                  // 0x4a5f00
extern unsigned long UndefinedSymbols;                  // 0x4a5f04
extern UTF8_NAME_LIST LastSectionNames;                 // 0x4a612c
extern UTF8_NAME_LIST SectionNames;                     // 0x4a6138
extern wchar_t* g_szPGD;                                // 0x4a6148
extern bool g_fPGO;                                     // 0x4a614c
extern NAME_LIST LibPaths;                              // 0x4a61b0
extern NAME_LIST MergeSwitches;                         // 0x4a61bc
extern unsigned long g_cbTextBss;                       // 0x4a61e4
extern char* szPdbOutputNameUtf8;                       // 0x4a61f4
extern wchar_t* szPdbFilename;                          // 0x4a61fc
extern bool g_fSawCORMeta;                              // 0x4a620b
extern bool g_fClearLinkRepro;                          // 0x4a620d
extern int FileWriteHandle;                             // 0x4a6238
extern unsigned long (__stdcall* pfnCbAdjustForDynamicBase)(unsigned long, unsigned long, _IMAGE_RELOCATION*, unsigned long);   // 0x4a6240
extern _IMAGE_SECTION_HEADER* GlobalImgSecHdr;          // 0x4b2b28
extern bool fDidInitRgci;                               // 0x4b2b2c
extern unsigned long cGlobalRgciCon;                    // 0x4b2b30
extern bool g_fForcePGORepro;                           // 0x4b2b4d
extern unsigned long g_cLBR;                            // 0x4b2b58
extern Array<CON*> rgpconLinkerDefined;                 // 0x4b2c28
extern Array<unsigned long> g_rgLBRSizes;               // 0x4b2c34
extern Array<ARGUMENT_LIST*> g_rgResFiles;              // 0x4b2c74
extern IDLStuff g_IDLStuff;                             // 0x4b2c80
extern CTickCount ticCounter;                           // 0x4b2db4
extern CON* pconComDesc;                                // 0x4a5990 (the COM descriptor contribution)
extern unsigned long g_cTceNodes;                       // 0x4b2b48
extern ORPHAN* g_porphanHead;                           // 0x4b2b74
extern NAME_LIST ReproFiles;                            // file-local list of copied files (/LINK_REPRO)

// ---- functions of other modules (VA in the module's own address range; signatures from the PDB names) ----
void __cdecl Message(unsigned int msg, ...);                                     // errmsg.obj 0x44da20
GRP* __stdcall PgrpFind(SEC* psec, const char* szName);                          // contrib.obj 0x426b50
void __stdcall MovePgrp(const char* szName, SEC* psecDst, SEC* psecSrc);         // contrib.obj 0x426cb0
void __stdcall MergePsec(MOD* pmod, SEC* psecFrom, SEC* psecTo);                 // contrib.obj 0x427850
void __stdcall AppendPsec(SEC* psecFrom, SEC* psecTo);                           // contrib.obj 0x427a30
void __stdcall OrderPsecs(SECS* psecs, unsigned int mask, unsigned long val, unsigned long ul);   // contrib.obj 0x427ac0
void __stdcall SortPGRPByPMOD(GRP* pgrp);                                        // contrib.obj 0x427e80
bool __stdcall MoveToEndOfPMODsPCON(CON* pcon);                                  // contrib.obj 0x427f30
void __stdcall MoveToBeginningOfPSECsPGRP(GRP* pgrp);                            // contrib.obj 0x427fc0
void __stdcall MoveToEndPSEC(SEC* psec, SECS* psecs);                            // contrib.obj 0x427ff0
unsigned long __stdcall RvaAlign(unsigned long rva, unsigned long flags);        // shared.obj 0x492ce0
unsigned long __stdcall CbDefPage(IMAGE* pimage);                                // shared.obj 0x4933a0
void __stdcall InitNodePcon(IMAGE* pimage, CON* pcon, const char* sz, bool f);   // tce.obj 0x497100
void __stdcall UpdateExternalSymbol(EXTERNAL* pext, ST* pst, CON* pcon, unsigned long ul, int i, unsigned short w, MOD* pmod, unsigned short w2, unsigned int ui);   // shared.obj 0x48e8e0
void __stdcall AddWeakExtToList(ST* pst, MOD* pmod, EXTERNAL* pext1, EXTERNAL* pext2);   // shared.obj 0x48d7c0
unsigned short* __stdcall SzRefFunc(ST* pst, EXTERNAL* pext, MOD* pmod);         // shared.obj 0x48c770
bool __stdcall FNextEnmModExt(ENM_MOD_EXT* penm);                                // symbol.obj 0x495530
void __stdcall EndEnmCon(ENM_CON* penm);                                         // tce.obj 0x498430
unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool f);            // cpp.obj 0x430bc0
void __stdcall PentNew_TCE(EXTERNAL* pext);                                      // tce.obj 0x497650
void __stdcall SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);                   // symbol.obj 0x495370
void __stdcall RecordSymDef(SYM_DEF** ppsd, EXTERNAL* pext, MOD* pmod);          // incr.obj 0x45d440
void __stdcall AddEntryISYMForPext(EXTERNAL* pext);                              // ltcg.obj 0x4767d0
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);       // am.obj 0x412320
int __stdcall FileClose(int fd, bool f);                                         // bufio.obj 0x4145d0
void __stdcall DBG_AddPublicDBI(const char* sz, bool f, unsigned short w, unsigned long ul);   // dbg.obj 0x4330b0
void __stdcall DBG_AddLinkInfo(IMAGE* pimage);                                   // dbg.obj 0x433170
void __stdcall InitPbri(BASEREL_INFO* pbri, unsigned long a, unsigned long b, unsigned long c);   // irelocs.obj 0x45db60
unsigned long __stdcall UpdateBaseRelocs(BASEREL_INFO* pbri);                    // irelocs.obj 0x45e150
void __stdcall GenerateOptimizedLBR(IMAGE* pimage);                              // lbropt.obj 0x45f210
unsigned long __stdcall CheckArmCodePad(CON* pcon, unsigned long ul);            // am.obj 0x413cb0
bool __stdcall GetTempSectionReloc(IObjectContrib* pobj, unsigned long* pc, _IMAGE_RELOCATION** pprel);   // shared.obj 0x48d1e0
ARGUMENT_LIST* __stdcall PargFindSz(const unsigned short* sz, NAME_LIST* pnl);   // incr.obj 0x458620
void __stdcall AddArgumentToList(MOD* pmod, NAME_LIST* pnl, const unsigned short* sz1, const unsigned short* sz2);   // shared.obj 0x48bad0
unsigned short* __stdcall SzModifyFilename(const unsigned short* a, const unsigned short* b);   // shared.obj 0x4929d0
unsigned short* __stdcall SzGenIncrDbFilename(IMAGE* pimage);                    // image.obj 0x456aa0
bool __stdcall FValidILKFile(const unsigned short* sz, bool f, IMAGE* pimage, struct _stat64i32* pst);   // image.obj 0x456f60
unsigned short* __stdcall DeterminePDBFilename(IMAGE* pimage, const unsigned short* a, const unsigned short* b);   // dbg.obj 0x434190
void __stdcall DBG_OpenPDB(IMAGE* pimage, const unsigned short* sz);             // dbg.obj 0x4326c0
void __stdcall DBG_CreateDBI(IMAGE* pimage);                                     // dbg.obj 0x432c70
void __stdcall DBG_CommitPDB(void);                                              // dbg.obj 0x432b70
char* __stdcall FuzzyLookupSz(const unsigned short* a, const char* sz, IMAGE* pimage, bool f1, bool f2, bool f3, bool f4);   // symbol.obj 0x4961b0
void __stdcall ArmThunkCount(IMAGE* pimage);                                     // am.obj 0x412470
void __stdcall ArmThunkRelocationsCount(IMAGE* pimage);                          // am.obj 0x412540
void __stdcall ArmEmitThunks(IMAGE* pimage);                                     // am.obj 0x412690
bool __stdcall FFriendAssembly(void);                                            // cor.obj 0x42a0f0
void __stdcall ComMetaMergeEnd(IMAGE* pimage);                                   // cor.obj 0x42b370
void __stdcall ComInitTCE(IMAGE* pimage);                                        // cor.obj 0x42b520
void __stdcall ComCloseAssembly(void);                                           // cor.obj 0x42b580
void __stdcall SetAssemblyDebug(IMAGE* pimage);                                  // cor.obj 0x42b5e0
void __stdcall ComBuildAssembly(IMAGE* pimage);                                  // cor.obj 0x42bd50
void __stdcall CreateCOREntry(IMAGE* pimage);                                    // cor.obj 0x42c630
void __stdcall VerifyCOREntry(IMAGE* pimage);                                    // cor.obj 0x42c7b0
void __stdcall CreateCORPcons(IMAGE* pimage);                                    // cor.obj 0x42c890
void __stdcall UpdateCORPcons(void);                                             // cor.obj 0x42c8e0
unsigned long __stdcall ComPrintUndefinedTokens(IMAGE* pimage);                  // cor.obj 0x42ee00
void __stdcall ReportUnusedDelayDlls(void);                                      // delay.obj 0x4375f0
void __stdcall Ia64EmitThunks(IMAGE* pimage);                                    // ia64.obj 0x450300
void __stdcall Ia64UpdateLinkTable(IMAGE* pimage);                               // ia64.obj 0x452540
bool __stdcall FPOInit(unsigned long c);                                         // ifpo.obj 0x455f10
void __stdcall DefineWeakExternals(IMAGE* pimage);                               // lnkp1.obj 0x473300
void __stdcall AssignWeakExternals(IMAGE* pimage);                               // lnkp1.obj 0x4733e0
void __stdcall InferComEntryPoint(IMAGE* pimage);                                // lnkp1.obj 0x473b80
void __stdcall InvokeMIDL(bool f, unsigned short w);                             // lnkp1.obj 0x473e00
void __stdcall ProcessResFiles(IMAGE* pimage, LIB* plib, bool f);                // lnkp1.obj 0x474280
void __stdcall DoCodeGen(IMAGE* pimage);                                         // ltcg.obj 0x476ee0
void __stdcall AddPogoLinkInfo(IMAGE* pimage);                                   // ltcg.obj 0x477f10
void __stdcall PogoOpt(void);                                                    // ltcg.obj 0x4791d0
void __stdcall InitSEHImage(IMAGE* pimage);                                      // safeseh.obj 0x488980
void __stdcall UpdateSXdata(IMAGE* pimage);                                      // safeseh.obj 0x488f20
void __stdcall UpdateSEHSymbols(IMAGE* pimage);                                  // safeseh.obj 0x489270
void __stdcall FreeArgumentList(NAME_LIST* pnl);                                 // shared.obj 0x48bb40
void __stdcall ResetWeakExtList(void);                                           // shared.obj 0x48d8f0
bool __stdcall MergeIDL(Array<void*>& rgpv, Array<int>& rgi, bool f, const unsigned short* sz);   // shared.obj 0x493660
void __stdcall WriteManifest(IMAGE* pimage);                                     // shared.obj 0x4939b0
void __stdcall CheckManagedDllEntry(IMAGE* pimage);                              // symbol.obj 0x4969b0
void __stdcall Cleanup_TCE(void);                                                // tce.obj 0x497090
void __stdcall CreateGraph_TCE(IMAGE* pimage);                                   // tce.obj 0x497700
void __stdcall WalkGraphEntryPoints_TCE(ST* pst);                                // tce.obj 0x497bd0
void __stdcall RemoveStaleRefs_TCE(IMAGE* pimage);                               // tce.obj 0x497f90
void __stdcall Verbose_TCE(IMAGE* pimage);                                       // tce.obj 0x498230

// the members of the other modules' classes declared in the IMAGE class above need their mangled names to match;
// the public ones used from here: IMAGE::PsecNew*, PgrpNew, PconNew, ResolveExternalsInLibs, FBuildGraph, ...

// ---- functions defined in this module (shared prototypes) ----
bool __stdcall FSubsetAlternateNames(IMAGE* pimageA, IMAGE* pimageB);             // 0x464b30
ALTERNATE_NAME* __stdcall FindAlternateName(IMAGE* pimage, const char* sz);       // 0x464ba0
void __stdcall AddAlternateName(IMAGE* pimage, const char* szFrom, const char* szTo, bool fWeak);   // 0x464bf0
void __stdcall ResolveAlternateNames(IMAGE* pimage, bool fA, bool fB);            // 0x464c80
unsigned long __stdcall CbSecDebugData(SEC* psec);                                // 0x465790
char* __stdcall SzEntryConv(const char* sz, bool f);                              // 0x4657c0
const char* __stdcall SzEntryConvToDot(const char* sz);                           // 0x4658f0
void __stdcall ZeroPadImageSections(IMAGE* pimage, unsigned char* pbZero);        // 0x465b70
void __stdcall AddLongBranchRegion(CON* pcon, unsigned long cEntries, unsigned int cbEntry);   // 0x465e80
CON* __stdcall PconCreateLBR(IMAGE* pimage, GRP* pgrp, unsigned long, unsigned long, unsigned long);   // 0x465f00
void __stdcall PrintLongBranchRegionsStat(void);                                  // 0x465fc0
void __stdcall FreeLongBranchRegions(void);                                       // 0x466050
void __stdcall AllocStaticThunkSpace(IMAGE* pimage, CON* pcon);                   // 0x4663a0
void __stdcall CalculateGpRange(IMAGE* pimage);                                   // 0x466ff0
void __stdcall BuildSectionHeader(SEC* psec, _IMAGE_SECTION_HEADER* phdr);        // 0x4670e0
void __stdcall AllocateCommonPEXT(IMAGE* pimage, EXTERNAL* pext);                 // 0x4671f0
void __stdcall AllocateCommonPMOD(IMAGE* pimage, MOD* pmod);                      // 0x4672f0
void __stdcall ApplyCommandLineSectionAttributes(IMAGE* pimage, SEC* psec);       // 0x468130
int __cdecl BaseRelocAddrCompare(const void* pv1, const void* pv2);               // 0x468480
unsigned short __stdcall DefaultRelocType(IMAGE* pimage);                         // 0x468cb0
unsigned short __stdcall RvaRelocType(IMAGE* pimage);                             // 0x468da0
int __cdecl cmpPmodOffCompare(const void* pv1, const void* pv2);                  // 0x469950
void __stdcall SetDefaultDynamicBase(IMAGE* pimage);                              // 0x469a90
void __stdcall SetDefaultNXCompat(IMAGE* pimage);                                 // 0x469b90
void __stdcall SetDefaultTSAware(IMAGE* pimage);                                  // 0x469ca0
unsigned short __stdcall WExtraFromScType(unsigned char bFlags, unsigned short scType);   // 0x46b550
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long ulA, unsigned long ulB);   // 0x46b600
void __stdcall CheckForReproDir(void);                                            // 0x46b6b0
void __stdcall CopyFileToReproDir(const unsigned short*, const unsigned short*, const unsigned short*, const unsigned short*, bool);   // 0x46b870
void __stdcall CloseReproDir(void);                                               // 0x46bc00
void __cdecl NotePdbUsed(void* pv, const unsigned short* szPdb, int fA, int fB);  // 0x46bc20

// ---------------------------------------------------------------------------------------------------------
// Functions
// ---------------------------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------------------------
// 0x464b30 .. 0x467160
// ---------------------------------------------------------------------------------------------------------

// @ 0x00464b30 regs: eax=pimageA ebx=? (list owner / lookup image)
bool __stdcall FSubsetAlternateNames(IMAGE* pimageA, IMAGE* pimageB)
{
    for (ALTERNATE_NAME* palt = pimageA->palt; palt != NULL; palt = palt->paltNext) {
        if (!palt->fWeak) {
            ALTERNATE_NAME* paltB = FindAlternateName(pimageB, palt->szFrom);
            if (paltB == NULL || paltB->fWeak)
                return false;
            if (strcmp(palt->szTo, paltB->szTo) != 0)
                return false;
        }
    }
    return true;
}

// @ 0x00464ba0 regs: eax=pimage esi=sz
ALTERNATE_NAME* __stdcall FindAlternateName(IMAGE* pimage, const char* sz)
{
    for (ALTERNATE_NAME* palt = pimage->palt; palt != NULL; palt = palt->paltNext) {
        if (strcmp(palt->szFrom, sz) == 0)
            return palt;
    }
    return NULL;
}

// @ 0x00464bf0 regs: eax=pimage
void __stdcall AddAlternateName(IMAGE* pimage, const char* szFrom, const char* szTo, bool fWeak)
{
    if (FindAlternateName(pimage, szFrom) != NULL)
        return;
    ALTERNATE_NAME* palt;
    if (!fINCR) {
        palt = (ALTERNATE_NAME*)PvAllocInl(sizeof(ALTERNATE_NAME));
    } else {
        palt = (ALTERNATE_NAME*)Malloc(sizeof(ALTERNATE_NAME));
        palt->szFrom = NULL;
        palt->szTo = NULL;
        palt->paltNext = NULL;
        palt->fWeak = false;
    }
    palt->szFrom = Strdup(szFrom);
    palt->szTo = Strdup(szTo);
    palt->fWeak = fWeak;
    palt->paltNext = pimage->palt;
    pimage->palt = palt;
}

// @ 0x00464c80 regs: none (ecx = pimage)
void __stdcall ResolveAlternateNames(IMAGE* pimage, bool fA, bool fB)
{
    if (pimage->palt == NULL)
        return;
    for (;;) {
        Array<EXTERNAL*> rgpextNew;
        rgpextNew.rg = NULL;
        rgpextNew.cMax = 0;
        rgpextNew.c = 0;
        EXTERNAL* pext = pimage->pst->pextFirst;
        while (pext != NULL) {
            EXTERNAL* pextNext = pext->pextNext;
            if ((pext->flags & 0x41c0) == 0 && pext->value == 0 && pext->cbCommon == 0) {
                bool fNew = false;
                ALTERNATE_NAME* palt = FindAlternateName(pimage, pimage->pst->pbStrings + pext->ibName);
                if (palt != NULL) {
                    EXTERNAL* pextAlt = pimage->pst->LookupExternSz(palt->szTo, &fNew, 0);
                    if (fNew && rgpextNew.c + 1 < 0x20000001 && rgpextNew.setSize(rgpextNew.c + 1))
                        rgpextNew.rg[rgpextNew.c - 1] = pextAlt;
                    pext->flags |= 0x80;
                    pextAlt->flags |= 0x1000000;
                    AddWeakExtToList(pimage->pst, NULL, pext, pextAlt);
                }
            }
            pext = pextNext;
        }
        if (rgpextNew.c == 0)
            break;
        pimage->ResolveExternalsInLibs(fA, fB);
        for (unsigned int i = 0; i < rgpextNew.c; i++) {
            EXTERNAL* pextAlt = rgpextNew.rg[i];
            if ((pextAlt->flags & 1) == 0)
                pextAlt->flags |= 0x100;
        }
        if (rgpextNew.rg != NULL)
            HeapFree(Heap::hheap, 0, rgpextNew.rg);
    }
}

// Looks up the section of that name (merging it with itself is a link error: a cycle in the merge chain) and
// returns the end of its merge chain.
static SEC* PsecFinalNoMerge(IMAGE* pimage, MOD* pmod, const char* szName, unsigned long flags)
{
    SEC* psec = pimage->PsecNewNoMerge(pmod, szName, flags);
    if (psec == NULL)
        return NULL;
    SEC* psecEnd = psec;
    while (psecEnd->psecMerge != NULL) {
        psecEnd = psecEnd->psecMerge;
        if (psecEnd == psec)
            Fatal(NULL, 0x479, WszDupUtf8(szName));
    }
    return psecEnd;
}

// @ 0x00464e10 regs: ebx esi
void IMAGE::CreateDefaultSections(void)
{
    psecCommon = PsecFinalNoMerge(this, NULL, ".bss", 0xc0000080);
    psecReadOnlyData = PsecFinalNoMerge(this, NULL, ".rdata", 0x40000040);
    psecData = PsecFinalNoMerge(this, NULL, ".data", 0xc0000040);
    psecException = PsecFinalNoMerge(this, NULL, ".pdata", 0x40000040);
    psecIdata5 = psecIdata2 = psecImportDescriptor = PsecFinalNoMerge(this, NULL, ".idata", 0xc0300040);
    psecDelayLoadDescriptor = PsecFinalNoMerge(this, NULL, ".didat", 0xc0300040);
    psecExport = PsecFinalNoMerge(this, NULL, ".edata", 0x40000040);
    pgrpExport = PgrpNew(".edata", NULL, NULL);
    psecXdata = PsecFinalNoMerge(this, NULL, ".xdata", 0x40000040);
    psecDebug = PsecFinalNoMerge(this, NULL, ".debug", 0x42100040);
    pgrpCvSymbols = PgrpNew(".debug$S", NULL, NULL);
    pgrpCvTypes = PgrpNew(".debug$T", NULL, NULL);
    pgrpCvPTypes = PgrpNew(".debug$P", NULL, NULL);
    pgrpFpoData = PgrpNew(".debug$F", NULL, NULL);
}

// @ 0x004650e0 regs: none (ret 8)
unsigned long IMAGE::CbBuildProdidBlock(void** ppv)
{
    // one record per distinct tool id (compid) seen in the objects: { next, comp, count }
    struct PRODID { PRODID* pNext; unsigned long comp; unsigned long cObj; };
    PRODID* pHead = (PRODID*)PvAllocInl(sizeof(PRODID));
    pHead->pNext = NULL;
    pHead->comp = 0x78c627;
    pHead->cObj = 1;
    int cRec = 1;

    for (LIB* plib = plibFirst; plib != NULL; plib = plib->plibNext) {
        for (MOD* pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext) {
            unsigned long comp = pmod->ulMachineFlags;
            if ((comp & 0xffff0000) == 0 && ((pmod->wFlags >> 6) & 1) != 0)
                comp = g_pmodCIL->ulMachineFlags;
            PRODID* p;
            for (p = pHead; p != NULL; p = p->pNext) {
                if (p->comp == comp) {
                    p->cObj++;
                    break;
                }
            }
            if (p == NULL) {
                p = (PRODID*)PvAllocInl(sizeof(PRODID));
                cRec++;
                p->pNext = pHead;
                p->comp = comp;
                p->cObj = 1;
                pHead = p;
            }
        }
    }

    // checksum: rotate-add of the DOS stub bytes and of every record
    unsigned long ulSum = cbDosStub;
    for (unsigned long i = 0; i < cbDosStub; i++) {
        unsigned char b = pbDosStub[i];
        unsigned int n = i & 0x1f;
        ulSum += (b << n) | (b >> (0x20 - n));
    }
    for (PRODID* p = pHead; p != NULL; p = p->pNext) {
        unsigned int n = p->cObj & 0x1f;
        ulSum += (p->comp << n) | (p->comp >> (0x20 - n));
    }

    unsigned long cb = ((ulSum >> 5) % 3 + cRec) * 8 + 0x20;
    unsigned long* pul = (unsigned long*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cb);
    if (pul == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    *ppv = pul;
    pul[0] = ulSum ^ 0x536e6144;        // "DanS"
    pul[1] = ulSum;
    pul[2] = ulSum;
    pul[3] = ulSum;
    unsigned long* pulOut = pul + 4;
    while (pHead != NULL) {
        pulOut[0] = pHead->comp ^ ulSum;
        pulOut[1] = pHead->cObj ^ ulSum;
        PRODID* pNext = pHead->pNext;
        pulOut += 2;
        HeapFree(Heap::hheap, 0, pHead);
        pHead = pNext;
    }
    pulOut[0] = 0x68636952;             // "Rich"
    pulOut[1] = ulSum;
    return cb;
}

// @ 0x004652b0 regs: ecx edx
bool IMAGE::FMergeSectionsSzSz(MOD* pmod, const char* szFrom, const char* szTo)
{
    bool fNewFlags;
    SEC* psecFrom = PsecFindNoFlags(szFrom);
    if (psecFrom == NULL)
        return false;
    SEC* psecTo = PsecFindNoMerge(pmod, szTo, psecFrom->flags, &fNewFlags);
    if (psecTo == NULL) {
        psecTo = PsecFindNoFlags(szFrom);
        if (psecTo == NULL)
            psecTo = PsecNewNoMerge(pmod, szTo, psecFrom->flags);
    } else if (fNewFlags) {
        if (wSubsystem == 9 && strcmp(szFrom, ".CRT") == 0 && strcmp(szTo, ".data") == 0) {
            // allowed under WinCE
        } else {
            wchar_t* wszFrom = WszDupUtf8(szFrom);
            wchar_t* wszTo = WszDupUtf8(szTo);
            pmod->Warning(0x109e, wszTo, psecFrom->flags, wszFrom, psecTo->flags);
            Free(wszTo, 0);
            Free(wszFrom, 0);
        }
    }
    MergePsec(pmod, psecFrom, psecTo);
    return true;
}

// @ 0x00465410 regs: none (ret 4)
void IMAGE::ProcessMergeSwitches(void)
{
    static const wchar_t* const rgszNoMerge[5] = { L".didat", L".idata", L".pdata", L".reloc", L".rsrc" };
    NAME_LIST_ENTRY* pnl = MergeSwitches.pnleFirst;
    for (unsigned int i = 0; i < MergeSwitches.cnle; i++) {
        for (unsigned int j = 0; j < 5; j++) {
            if (wcscmp(pnl->szFrom, rgszNoMerge[j]) == 0 || wcscmp(pnl->szTo, rgszNoMerge[j]) == 0)
                Fatal(NULL, 0x4f8, pnl->szFrom);
        }
        char* szFrom = SzUtf8Dup(pnl->szFrom);
        char* szTo = SzUtf8Dup(pnl->szTo);
        FMergeSectionsSzSz(pnl->pmod, szFrom, szTo);
        Free(szTo, 0);
        Free(szFrom, 0);
        pnl = pnl->pnleNext;
    }
}

// @ 0x00465530 regs: eax=this edi ebp
void IMAGE::MarkNonPAGESections(void)
{
    SEC* psecInit = PsecFinalNoMerge(this, NULL, "INIT", 0xe2000020);
    SEC* psecPrev = NULL;
    for (;;) {
        SEC* psec = (psecPrev != NULL) ? psecPrev->psecNext : psecFirst;
        if (psec == NULL)
            return;
        psecPrev = psec;
        if (strcmp(psec->szName, "INIT") == 0) {
            psec->flags |= 0x2000000;
            if (psec != psecInit)
                MergePsec(NULL, psec, psecInit);
            continue;
        }
        if ((psec->flags & 0x2000000) == 0 && strncmp(psec->szName, "PAGE", 4) != 0) {
            if (strcmp(psec->szName, ".edata") != 0)
                psec->flags |= 0x8000000;
        }
    }
}

// @ 0x00465610
bool IMAGE::FMergeBssIntoData(void) const
{
    if (fDll || wSubsystem < 2)
        return true;
    if (wSubsystem < 4) {
        if (wSubsysMajor > 2) {
            if (wSubsysMajor != 3)
                return true;
            if (wSubsysMinor > 0x32)
                return true;
        }
    } else if (wSubsystem != 7) {
        return true;
    }
    return false;
}

// @ 0x00465650
bool IMAGE::FOptimizeIdata(void) const
{
    if (fNoOptIdata)
        return false;
    if (fINCR)
        return false;
    if (psecImportDescriptor->psecMerge != NULL)
        return false;
    if (wSubsystem < 2)
        return true;
    if (wSubsystem < 4) {
        if (wSubsysMajor > 2) {
            if (wSubsysMajor != 3)
                return true;
            if (wSubsysMinor > 0x32)
                return true;
        }
    } else if (wSubsystem != 7) {
        return true;
    }
    return false;
}

// @ 0x004656b0 regs: eax=this
void IMAGE::OptimizeIdata(void)
{
    if (wMachine == 0x200) {
        MovePgrp(".idata$5", psecGpData, psecIdata5);
        psecIdata5 = psecGpData;
    }
    if (FOptimizeIdata()) {
        if (wMachine != 0x200) {
            SEC* psecDst = psecReadOnlyData;
            if (wSubsystem == 9)
                psecDst = psecData;
            MovePgrp(".idata$5", psecDst, psecIdata5);
            GRP* pgrp = PgrpFind(psecDst, ".idata$5");
            if (pgrp == NULL)
                return;
            MoveToBeginningOfPSECsPGRP(pgrp);
            psecIdata5 = psecDst;
        }
        if (!fDriver && wSubsystem != 0xe) {
            psecIdata2 = psecReadOnlyData;
            AppendPsec(psecIdata5, psecIdata2);
            return;
        }
        psecIdata2 = PsecNew(NULL, "INIT", 0x42000040);
        AppendPsec(psecIdata5, psecIdata2);
    }
}

// @ 0x00465790 regs: esi=psec
unsigned long __stdcall CbSecDebugData(SEC* psec)
{
    unsigned long cb = 0;
    for (GRP* pgrp = psec->pgrpHead; pgrp != NULL; pgrp = pgrp->pgrpNext) {
        for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext)
            cb += pcon->cb;
    }
    return cb;
}

// @ 0x004657c0 regs: eax=sz
char* __stdcall SzEntryConv(const char* sz, bool f)
{
    char* szCopy = (char*)PvAllocInl(strlen(sz) + 1);
    memcpy(szCopy, sz, strlen(sz) + 1);
    char* pchDot = strrchr(szCopy, '.');
    if (pchDot == NULL) {
        Free(szCopy, 0);
        return NULL;
    }
    char* szStart = szCopy;
    if (*szCopy == '?')
        szStart = szCopy + 1;
    char* pchAt = strchr(szStart, '@');
    if (pchAt != NULL)
        *pchAt = '\0';
    size_t cb = strlen(szStart) + 1;
    char* szOut = (char*)PvAllocInl(cb);
    *szOut = '\0';
    do {
        strcat_s(szOut, cb, pchDot + 1);
        strcat_s(szOut, cb, "@");
        *pchDot = '\0';
        pchDot = strrchr(szStart, '.');
    } while (pchDot != NULL);
    strcat_s(szOut, cb, szStart);
    Free(szCopy, 0);
    return szOut;
}

// @ 0x004658f0 regs: eax=sz
const char* __stdcall SzEntryConvToDot(const char* sz)
{
    const char* pchColons = strstr(sz, "::");
    if (pchColons == NULL)
        return sz;
    size_t cb = strlen(sz) + 1;
    char* szOut = (char*)PvAllocInl(cb);
    char* pchOut = szOut;
    do {
        size_t cbSeg = pchColons - sz;
        memcpy(pchOut, sz, cbSeg);
        sz = pchColons + 2;
        pchOut[cbSeg] = '.';
        pchOut += cbSeg + 1;
        pchColons = strstr(sz, "::");
    } while (pchColons != NULL);
    strcpy_s(pchOut, cb - (pchOut - szOut), sz);
    return szOut;
}

// @ 0x004659a0 regs: eax=this
void IMAGE::ResolveEntryPoint(const char* szEntry, bool fFlag)
{
    const wchar_t* szPhaseSave = szPhase;
    *(const wchar_t**)&szPhase = L"IMAGE::ResolveEntryPoint";
    bool fDecorated = false;
    if (wMachine == 0x14c || wMachine == 0x1a6) {
        if (*szEntry == '_')
            szEntry++;
        fDecorated = true;
    }
    const char* szDot = SzEntryConvToDot(szEntry);
    char* szFound = FuzzyLookupSz(NULL, szDot, NULL, fDecorated, fFlag, true, true);
    pst->AllowInserts();
    if (szDot != szEntry)
        Free((void*)szDot, 0);
    if (BadFuzzyMatch)
        Fatal(NULL, 0x480);
    if (szFound != NULL) {
        pextEntry->flags |= 0x100;
        bool fNew;
        ELEMENT* pel = PelementLookup_HT(szFound, (HT*)pst, true, NULL, &fNew);
        pextEntry = (pel != NULL) ? (EXTERNAL*)pel->pv : NULL;
        Free(szFound, 0);
        *(const wchar_t**)&szPhase = szPhaseSave;
    }
}

// @ 0x00465aa0 regs: none (ret 4, this on the stack)
unsigned short IMAGE::CsecNonEmpty(void)
{
    unsigned short csec = 0;
    for (SEC* psec = psecFirst; psec != NULL; psec = psec->psecNext) {
        if ((psec->flags >> 0xb) & 1)
            continue;
        if (psec->cb != 0) {
            csec++;
            continue;
        }
        if (psec == psecDebug)
            continue;
        bool fFound = false;
        for (GRP* pgrp = psec->pgrpHead; pgrp != NULL && !fFound; pgrp = pgrp->pgrpNext) {
            for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext) {
                unsigned long fl = pcon->flags;
                if (((fl >> 0xb) & 1) == 0 && (fl & 0x4000) == 0 && (!fOptRef || (fl & 0x2000) != 0)
                    && pcon->cb != 0) {
                    csec++;
                    fFound = true;
                    break;
                }
            }
        }
    }
    return csec;
}

// @ 0x00465b70 regs: ebx=pimage
void __stdcall ZeroPadImageSections(IMAGE* pimage, unsigned char* pbZero)
{
    *(const wchar_t**)&szPhase = L"ZeroPadImageSections";
    for (SEC* psec = pimage->psecFirst; psec != NULL; psec = psec->psecNext) {
        if (((psec->flags >> 0xb) & 1) != 0 || psec->cb == 0 || (psec->flags & 0x1e0) == 0x80 || psec == psecDebug)
            continue;
        unsigned long cbPad = ((psec->foAligned - 1U) / pimage->cbFileAlign + 1) * pimage->cbFileAlign - psec->foAligned;
        if (cbPad != 0) {
            FileSeek(FileWriteHandle, psec->foAligned, SEEK_SET);
            FileWrite(FileWriteHandle, pbZero, cbPad);
        }
        if (strcmp(psec->szName, ".rsrc") == 0) {
            pimage->rvaResource = psec->rva;
            pimage->cbResource = psec->cbVirt;
        }
    }
}

// Moves psec to the end of the image's section list.
static __forceinline void MoveSecToEnd(IMAGE* pimage, SEC* psec)
{
    SEC** ppsecNext = &psec->psecNext;
    if (pimage->ppsecLast == ppsecNext)
        return;
    SEC** ppsec = &pimage->psecFirst;
    while (*ppsec != psec)
        ppsec = &(*ppsec)->psecNext;
    *ppsec = psec->psecNext;
    *pimage->ppsecLast = psec;
    pimage->ppsecLast = ppsecNext;
    *ppsecNext = NULL;
}

// @ 0x00465c70 regs: none (ret 4)
void IMAGE::OrderSections(void)
{
    unsigned long flagsMask, flagsVal;
    if (wMachine == 0x200) {
        OrderPsecs(NULL, 0x80, 0x80, 0);
        OrderPsecs(NULL, 0xc0000040, 0xc0000040, 0);
        OrderPsecs(NULL, 0xc0000040, 0x40000040, 0);
        OrderPsecs(NULL, 0x8000, 0x8000, 0);
        flagsMask = 0xc0008040;
        flagsVal = 0x40000040;
    } else {
        OrderPsecs(NULL, 0x40, 0x40, 0);
        flagsMask = 0x80;
        flagsVal = 0x80;
    }
    OrderPsecs(NULL, flagsMask, flagsVal, 0);
    OrderPsecs(NULL, 0x20, 0x20, 0);
    OrderPsecs(NULL, 0x8000000, 0x8000000, 0);
    UTF8_NAME_ENTRY* pnle = LastSectionNames.pnleFirst;
    for (unsigned int i = 0; i < LastSectionNames.cnle; i++) {
        SEC* psec = PsecFindNoFlags(pnle->szUtf8);
        if (psec != NULL)
            MoveSecToEnd(this, psec);
        pnle = pnle->pnleNext;
    }
    OrderPsecs(NULL, 0x2000000, 0, 0);
    SEC* psecReloc = psecBaseReloc;
    if (psecReloc != NULL)
        MoveSecToEnd(this, psecReloc);
    if (psecResource != NULL)
        MoveSecToEnd(this, psecResource);
    if (psecReloc != NULL)
        MoveSecToEnd(this, psecReloc);
    MoveSecToEnd(this, psecDebug);
}

// @ 0x00465e80 regs: edi
void __stdcall AddLongBranchRegion(CON* pcon, unsigned long cEntries, unsigned int cbEntry)
{
    LONG_BRANCH_REGION* plbr = (LONG_BRANCH_REGION*)PvAllocInl(sizeof(LONG_BRANCH_REGION));
    plbr->plbrNext = NULL;
    plbr->pcon = pcon;
    plbr->cbMax = cbEntry;
    plbr->cbUsed = 0;
    plbr->rgb = PvAllocInl(cbEntry * 8);
    *pplbrTail = plbr;
    pplbrTail = &plbr->plbrNext;
}

// @ 0x00465f00 regs: eax ecx
CON* __stdcall PconCreateLBR(IMAGE* pimage, GRP* pgrp, unsigned long cbMin, unsigned long cEntries, unsigned long cbEntry)
{
    CON* pcon;
    if (fINCR) {
        pcon = (CON*)Malloc(sizeof(CON));
        memset(pcon, 0, sizeof(CON));
    } else {
        pcon = (CON*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(CON));
        if (pcon == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    }
    unsigned long cb = cbMin;
    if (g_cLBR < g_rgLBRSizes.c)
        cb = g_rgLBRSizes.rg[g_cLBR];
    pcon->cb = cb * (unsigned long)pgrp;
    pcon->pgrp = (GRP*)pimage;
    if (pimage->wMachine != 0x200)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    pcon->flags = 0x60502020;
    pcon->pmod = pimage->pmodLinkerDef;
    pcon->pconNext = NULL;
    pimage->pmodLinkerDef->cLinkerCon++;
    AddLongBranchRegion(pcon, cEntries, cbEntry);
    g_cLBR++;
    return pcon;
}

// @ 0x00465fc0
void __stdcall PrintLongBranchRegionsStat(void)
{
    int iLbr = 0, cUsed = 0, cMax = 0, rvaPrev = 0;
    StdOutPrintf(L"\nLBR Statistics:\n");
    for (LONG_BRANCH_REGION* plbr = plbrHead; plbr != NULL; plbr = plbr->plbrNext) {
        CON* pcon = plbr->pcon;
        iLbr++;
        StdOutPrintf(L"LBR %2d: %8d/%8d GRP:%-8S RVA:%8X SIZE:%8X CONTENT:%8X\n", iLbr, plbr->cbUsed, plbr->cbMax,
                     pcon->pgrp->szName, pcon->rva, pcon->cb, pcon->rva - rvaPrev);
        cUsed += plbr->cbUsed;
        cMax += plbr->cbMax;
        rvaPrev = plbr->pcon->cb + plbr->pcon->rva;
    }
    StdOutPrintf(L"Total : %8d/%8d (waste: %d)\n", cUsed, cMax, cMax - cUsed);
}

// @ 0x00466050
void __stdcall FreeLongBranchRegions(void)
{
    LONG_BRANCH_REGION* plbr = plbrHead;
    while (plbr != NULL) {
        LONG_BRANCH_REGION* plbrNext = plbr->plbrNext;
        HeapFree(Heap::hheap, 0, plbr->rgb);
        HeapFree(Heap::hheap, 0, plbr);
        plbr = plbrNext;
    }
    pplbrTail = &plbrHead;
    plbrHead = NULL;
}

// The three trailing parameters of FCheckAddJumpTable/FUpdateLongBranchRegion as the PDB spells them are
// (CON* rva-as-pointer, unsigned long pgrp-as-integer, GRP* pconCur-as-pointer): the original passes values through
// casts (Ghidra's types for them are unreliable; reconstructed from the uses).

// @ 0x004660a0 regs: ecx=this edi=pconCur
bool IMAGE::FCheckAddJumpTable(unsigned long* pcbJmp, unsigned long* prvaStart, CON* pconPrev, CON* pconRva,
                               unsigned long ulGrp, GRP* pgrpCon)
{
    GRP* pgrp = (GRP*)ulGrp;
    CON* pconCur = (CON*)pgrpCon;
    unsigned long rvaCur = (unsigned long)pconRva;
    if (wMachine == 0x200 && pjmptbl->cTbl != 0) {
        if (*pcbJmp == 0) {
            *prvaStart = rvaCur;
        } else {
            bool fNew = (pconCur == NULL);
            if (!fNew) {
                static unsigned long cbMaxDisp = 0x1000000;
                if ((pconCur->flags & 8) == 0)
                    RvaAlign(rvaCur, pconCur->flags);
                unsigned long rvaAl = RvaAlign(rvaCur, pconCur->flags);
                CON* pconJ = (pjmptbl->cTbl == 0) ? NULL : pjmptbl->pconCur;
                if ((pconJ->cb - *prvaStart) + rvaAl > cbMaxDisp)
                    fNew = true;
            }
            if (fNew) {
                CON* pconNew = pjmptbl->PconCreateJmpTbl(this, pgrp, rvaCur);
                pconNew->pconNext = pconCur;
                if (pconPrev != NULL)
                    pconPrev->pconNext = pconNew;
                if (pgrp->pconTail == pconPrev && pconCur == NULL)
                    pgrp->pconTail = pconNew;
                *pcbJmp = 0;
                return true;
            }
        }
        if (pconCur != NULL)
            *pcbJmp += pconCur->cbPad;
    }
    return false;
}

// @ 0x004661e0 regs: ebx=this esi=pconCur
bool IMAGE::FUpdateLongBranchRegion(unsigned long* pcbLbr, unsigned long* prvaStart, CON* pconPrev, CON* pconRva,
                                    unsigned long ulGrp, GRP* pgrpCon)
{
    GRP* pgrp = (GRP*)ulGrp;
    CON* pconCur = (CON*)pgrpCon;
    unsigned long rvaCur = (unsigned long)pconRva;
    if (*pcbLbr != 0) {
        static const unsigned long cbEntry = (wMachine == 0x200) ? 0x10 : (Fatal(NULL, LNK_INTERNALERR), 0);
        bool fNew = (pconCur == NULL);
        if (!fNew) {
            static const unsigned long cbMaxDisp = (wMachine == 0x200) ? 0x1000000 : (Fatal(NULL, LNK_INTERNALERR), 0);
            if (wMachine != 0x200)
                Fatal(NULL, LNK_INTERNALERR);
            if ((pconCur->flags & 8) == 0)
                RvaAlign(rvaCur, pconCur->flags);
            unsigned long rvaAl = RvaAlign(rvaCur, pconCur->flags);
            if (((pconCur->cbPad + 0) * cbEntry - *prvaStart) + rvaAl > cbMaxDisp)
                fNew = true;
        }
        if (fNew) {
            if (wMachine != 0x200)
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            CON* pconNew = PconCreateLBR(this, (GRP*)cbEntry, rvaCur, 0, 0);
            pconNew->pconNext = pconCur;
            if (pconPrev != NULL)
                pconPrev->pconNext = pconNew;
            if (pgrp->pconTail == pconPrev && pconCur == NULL)
                pgrp->pconTail = pconNew;
            *pcbLbr = 0;
            return true;
        }
    } else {
        *prvaStart = rvaCur;
    }
    if (pconCur != NULL)
        *pcbLbr += pconCur->cbPad;
    return false;
}

// @ 0x004663a0 regs: ecx=pimage
void __stdcall AllocStaticThunkSpace(IMAGE* pimage, CON* pcon)
{
    if (pcon->cThunk == 0)
        return;
    static const unsigned long cbThunk = (pimage->wMachine == 0x200) ? 0x10 : (Fatal(NULL, LNK_INTERNALERR), 0);
    if (pimage->wMachine == 0x200 && ((pcon->flags & 0x500000) == 0 || ((pcon->cb - pcon->cbPad) & 0xf) != 0))
        pcon->cThunk++;
    unsigned long cbAdd = pcon->cThunk * cbThunk;
    pcon->cb += cbAdd;
    pcon->cbPad += cbAdd;
}

// @ 0x00466450 regs: none (ret 12)
void IMAGE::CalculatePtrs(unsigned long* prva, unsigned long* pfo)
{
    unsigned long cbLbr = 0;            // bytes of branch targets since the last long-branch region / jump table
    unsigned long rvaLbrStart;
    bool fSawNonCode = false;
    bool fLbr;
    if (fINCR) {
        fLbr = (wMachine == 0x200);
    } else {
        fLbr = false;
        if (!fLbrOpt) {
            if (wMachine == 0x200 && CbTextSection() > 0xffffff)
                fLbr = true;
        } else if (wMachine == 0x200) {
            GenerateOptimizedLBR(this);
        }
    }
    rvaLbrStart = *prva;
    GRP* pgrpXdata = PgrpFind(psecXdata, ".xdata");

    for (SEC* psec = psecFirst; psec != NULL; psec = psec->psecNext) {
        bool fNonEmpty = false;
        if ((psec->flags >> 0xb) & 1)
            continue;
        unsigned long cbAlign = psec->cbAlign;
        unsigned long kind = psec->flags & 0x1e0;
        if (cbAlign != 0) {
            *prva = ((*prva - 1) / cbAlign + 1) * cbAlign;
            if (fImageMappedAsFile)
                *pfo = *prva;
        }
        unsigned long foSec = *pfo;
        unsigned long rvaSec = *prva;
        if (!fSawNonCode && kind != 0x20) {
            fSawNonCode = true;
            rvaFirstNonCode = rvaSec;
        }
        if (psec == psecBaseReloc && !fFixed) {
            if (!fNoBaseRelocs) {
                unsigned long cbReloc = cbBaseReloc;
                psec->cb = cbReloc * 2;
                unsigned long cPages = (rvaSec + (0xfff - (rvaFirstSec & 0xfffff000))) >> 12;
                if (cbBaseReloc < cPages)
                    cPages = cbBaseReloc;
                bool fInc = fINCR;
                psec->cb = cbReloc * 2 + cPages * 10;
                if (fInc) {
                    unsigned long cbExtra = psec->cb * 10 / 100 + 100;
                    InitPbri(&brinfo, (rvaSec + (0xfff - rvaFirstSec)) >> 12, rvaFirstSec, cbExtra);
                    psec->cb += cbExtra;
                }
            } else if (cbBaseReloc == 0) {
                psec->cb = 0;
            } else {
                psec->cb = 8;
            }
            foSec += psec->cb;
            rvaSec += psec->cb;
        }
        unsigned long cbSecPad = 0;
        CON* pconLast = NULL;
        unsigned long rvaCur = rvaSec;

        for (GRP* pgrp = psec->pgrpHead; pgrp != NULL; pgrp = pgrp->pgrpNext) {
            if (psec == psecDebug) {
                if (pgrp == pgrpFpoData) {
                    for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext)
                        cFpo += (pcon->cb & 0x7fffffff) >> 3;
                }
                continue;
            }
            unsigned long rvaAl = ~(pgrp->wAlign - 1) & rvaCur;
            if (rvaAl != rvaCur)
                rvaAl += pgrp->wAlign;
            int dAlign = rvaAl - rvaCur;
            if (dAlign != 0) {
                foSec += dAlign;
                cbSecPad += dAlign;
                pconLast->cb += dAlign;
                rvaCur += dAlign;
                pconLast->cbPad += dAlign;
            }
            pgrp->rva = rvaCur;
            pgrp->foRaw = foSec;
            unsigned long cbGrp = 0;
            CON* pconPrevPrev = NULL;
            CON* pconPrev = NULL;
            for (;;) {
                CON* pcon = (pconPrev != NULL) ? pconPrev->pconNext : pgrp->pconHead;
                if (pcon == NULL)
                    break;
                CON* pconBefore = pconPrevPrev;
                pconPrevPrev = pconPrev;
                unsigned long conFlags = pcon->flags;
                bool fCounted = ((conFlags >> 0xb) & 1) == 0 && (conFlags & 0x4000) == 0 && (!fOptRef || (conFlags & 0x2000) != 0);
                if (fCounted) {
                    if (pcon->cb != 0)
                        fNonEmpty = true;
                    if (psec == psecException) {
                        unsigned long cbRfe = ppdata->cbRFEFixed;
                        if (cbRfe == 0) {
                            unsigned short m = ppdata->wMachine;
                            if (m == 0x1c0 || m == 0x1a6 || m == 0x1c2)
                                ppdata->cbRFEFixed = 8;
                            else if (m == 0x200 || m == 0x8664)
                                ppdata->cbRFEFixed = 0xc;
                            else
                                ppdata->cbRFEFixed = 0x14;
                            cbRfe = ppdata->cbRFEFixed;
                        }
                        if (pcon->cb % cbRfe != 0)
                            pcon->Fatal(0x4c7);
                    }
                    if (fLbr && kind == 0x20) {
                        bool fMade;
                        if (!fINCR)
                            fMade = FUpdateLongBranchRegion(&cbLbr, &rvaLbrStart, pconPrevPrev, (CON*)rvaCur, (unsigned long)pgrp, (GRP*)pcon);
                        else
                            fMade = FCheckAddJumpTable(&cbLbr, &rvaLbrStart, pconPrev, (CON*)rvaCur, (unsigned long)pgrp, (GRP*)pcon);
                        if (fMade) {
                            pconPrev = fINCR ? pconPrev : pconBefore;
                            continue;
                        }
                    }
                    // place the contribution
                    if (ppdata != NULL && pconEntry != pcon)
                        cbGrp += pcon->cbPad;
                    unsigned long rvaPlace = rvaCur;
                    unsigned long conAlign = conFlags;
                    if ((conFlags & 8) == 0)
                        rvaPlace = RvaAlign(rvaCur, conFlags);
                    unsigned long cbPad = rvaPlace - rvaCur;
                    if ((dwOpt & 0x40000000) != 0 && (pcon->bFlags2 & 1) != 0 && cbPad < cbLbrMin) {
                        unsigned long cbMin = cbLbrMin;
                        do {
                            unsigned long d = 1;
                            if ((conAlign & 8) == 0)
                                d = RvaAlign(rvaCur, conFlags);
                            cbPad += d;
                        } while (cbPad < cbMin);
                    }
                    unsigned long cbArm = 0;
                    if (fPadCode && (wMachine == 0x1c2 || wMachine == 0x1c0) && (conFlags & 0x20020) == 0x20
                        && (cbArm = CheckArmCodePad(pcon, rvaCur)) != 0) {
                        cbPad += cbArm;
                    } else {
                        if (!fINCR && (wDllChar & 0x40) != 0 && pcon->cb != 0 && (pcon->bFlags2 & 2) != 0
                            && pfnCbAdjustForDynamicBase != NULL) {
                            unsigned long alignMax = 1;
                            if ((pcon->flags & 8) == 0)
                                alignMax = RvaAlign(rvaCur, pcon->flags);
                            if (alignMax <= 0x40) {
                                unsigned long rvaStart = rvaCur + cbPad;
                                if (((rvaStart + pcon->cb - 1) ^ rvaStart) & 0xfffff000) {
                                    // the contribution crosses a page: ask the object's relocations how much to pad
                                    IObjectContrib* pobj = NULL;
                                    unsigned long cRel = 0, cbRel = 0;
                                    _IMAGE_RELOCATION* prel = NULL;
                                    MOD* pmodCon = pcon->pmod;
                                    unsigned long iSec = ((pcon - pmodCon->pconBase) >> 6) + 1;
                                    if (pmodCon->penum->GetContrib(iSec, &pobj) < 0)
                                        pcon->Fatal(0x4d4);
                                    if (pobj->GetCbRaw(&cbRel) < 0)
                                        pmodCon->Fatal(0x4d4);
                                    if (!GetTempSectionReloc(pobj, &cRel, &prel))
                                        pmodCon->Fatal(0x4d4);
                                    cbPad += pfnCbAdjustForDynamicBase(0x1000 - (rvaStart & 0xfff), cbRel, prel, cRel);
                                    CCoffContrib::_fRelocsInUse = false;
                                    pmodCon->Close(false);
                                    if (pobj != NULL)
                                        pobj->Release();
                                }
                            }
                        }
                        if (cbPad == 0)
                            goto NoPad;
                    }
                    if (pconLast != NULL) {
                        pconLast->cb += cbPad;
                        pconLast->cbPad += cbPad;
                    }
                    rvaCur += cbPad;
                    foSec += cbPad;
                    cbSecPad += cbPad;
                NoPad:
                    if (fINCR)
                        AllocStaticThunkSpace(this, pcon);
                    unsigned long cbCon = pcon->cb;
                    pcon->rva = rvaCur;
                    pcon->foRaw = foSec;
                    if (~cbCon < foSec || ~cbCon < rvaCur) {
                        Fatal(NULL, 0x4e0, (foSec < rvaCur ? rvaCur : foSec) + cbCon, 0);
                    }
                    cbSecPad += cbCon;
                    foSec += cbCon;
                    rvaCur += cbCon;
                    if ((fImageMappedAsFile || kind != 0x80) && cbCon != 0 && psec != g_psecTextBss)
                        ;
                    pconLast = pcon;
                    if (fPdb && ((pcon->pmod->wFlags >> 0xb) & 1) != 0 && rgpconLinkerDefined.c + 1 < 0x20000001
                        && rgpconLinkerDefined.setSize(rgpconLinkerDefined.c + 1))
                        rgpconLinkerDefined.rg[rgpconLinkerDefined.c - 1] = pcon;
                }
                pconPrev = pcon;
                if (fLbr && kind == 0x20 && pcon == pgrp->pconTail) {
                    if (!fINCR)
                        FUpdateLongBranchRegion(&cbLbr, &rvaLbrStart, pcon, (CON*)rvaCur, (unsigned long)pgrp, (GRP*)0);
                    else
                        FCheckAddJumpTable(&cbLbr, &rvaLbrStart, pcon, (CON*)rvaCur, (unsigned long)pgrp, (GRP*)0);
                }
            }
            if (pconLast != NULL && wMachine == 0x1c2 && ArmThunkRegion.cbThunks != 0 && !ArmThunkRegion.fPlaced) {
                unsigned long rvaAl2 = RvaAlign(rvaCur, 0);
                int d = (rvaAl2 - rvaCur) + ArmThunkRegion.cbThunks;
                ArmThunkRegion.rvaThunk = rvaAl2;
                foSec += d;
                cbSecPad += d;
                rvaCur += d;
                ArmThunkRegion.pcon = pconLast;
                ArmThunkRegion.fPlaced = true;
                pconLast->rva += d;
                pconLast->cb += d;
            }
            pgrp->cb = rvaCur - pgrp->rva;
            if (fINCR && pgrp->cb != 0 && psec != psecException) {
                const char* szGrp = pgrp->szName;
                if (strcmp(szGrp, ".bss") != 0 && strcmp(szGrp, ".textbss") != 0 && strncmp(szGrp, ".CRT$XL", 7) != 0
                    && strncmp(szGrp, ".idata$", 7) != 0 && strncmp(szGrp, ".didat$", 7) != 0) {
                    unsigned long cbWant;
                    if (kind == 0x20)
                        cbWant = ((pgrp->cb - cbGrp) * 0x19) / 100 + 0x1000;
                    else if (pgrp == pgrpXdata)
                        cbWant = ((pgrp->cb - cbGrp) * 10) / 100 + 0x200;
                    else
                        cbWant = ((pgrp->cb - cbGrp) * 0x14) / 100 + 0x100;
                    int cbExtra = (cbGrp < cbWant) ? (int)(cbWant - cbGrp) : 0;
                    pconLast->rva += cbExtra;
                    pconLast->cb += cbExtra;
                    pgrp->cb += cbExtra;
                    foSec += cbExtra;
                    cbSecPad += cbExtra;
                    rvaCur += cbExtra;
                }
            }
        }
        if (psec == psecException) {
            ppdata->SetCbRFEMax(cbSecPad);
            if (fINCR && cbSecPad != 0) {
                unsigned long cbExtra = ppdata->CbRFE() * 0x19 + cbSecPad / 10;
                if (cbExtra > 0xffff)
                    cbExtra = 0xffff;
                int cbAdd = ppdata->CbRFE() * (cbExtra / ppdata->CbRFE());
                cbSecPad += cbAdd;
                ppdata->SetCbRFEMax(cbSecPad);
                pconLast->rva += cbAdd;
                pconLast->cb += cbAdd;
                rvaCur += cbAdd;
            }
        }
        psec->rva = *prva;
        psec->foRaw = *pfo;
        if (psec->cb == 0 && cbSecPad == 0) {
            if (fNonEmpty)
                cSec--;
            continue;
        }
        unsigned long cbVirt = cbSecPad + psec->cb;
        int cbRvaSpan = rvaCur - psec->rva;
        psec->cbVirt = cbVirt;
        psec->foAligned = *pfo + cbRvaSpan;
        unsigned long cbRaw = ((cbVirt - 1U) / cbFileAlign + 1) * cbFileAlign;
        psec->cb = cbRaw;
        if (kind == 0x20) {
            cbCode += cbRaw;
        } else if (kind == 0x40) {
            if (psec != psecDebug)
                cbInitData += cbRaw;
        } else if (kind == 0x80) {
            cbUninitData += cbRaw;
            psec->foRaw = 0;
            cbRaw = 0;
        }
        if (psec != psecDebug || kind == 0x20)
            ;
        if (psec != psecDebug)
            *prva += ((psec->cb - 1U) / cbSecAlign + 1) * cbSecAlign;
        if (cbRvaSpan == (int)cbVirt) {
            psec->cbRaw = cbRaw;
            *pfo += cbRaw;
        } else {
            unsigned long cbSpan = ((cbRvaSpan - 1U) / cbFileAlign + 1) * cbFileAlign;
            psec->cbRaw = cbSpan;
            *pfo += cbSpan;
        }
    }
}

// @ 0x00466ff0 regs: none
void __stdcall CalculateGpRange(IMAGE* pimage)
{
    if (psecGpData->psecMerge == NULL && psecGpData->cb == 0 && false)
        return;
    if (psecGpData->psecMerge != NULL) {
        rvaGp = psecGpData->rva;
        rvaGpMax = psecGpData->cb + psecGpData->rva;
        return;
    }
    unsigned short wMachine = pimage->wMachine;
    bool fVs = false;
    GRP* pgrp;
    if (wMachine == 0x1c0 || wMachine == 0x1a6 || wMachine == 0x1c2) {
        pgrp = PgrpFind(psecVsData, ".vsdata");
        if (pgrp == NULL)
            pgrp = PgrpFind(psecGpData, ".sdata");
        else
            fVs = true;
    } else {
        pgrp = PgrpFind(psecGpData, ".sdata");
    }
    if (pgrp != NULL) {
        if (fVs) {
            GRP* pgrpS = PgrpFind(psecGpData, ".sdata");
            if (pgrpS != NULL)
                pgrp = pgrpS;
        }
        rvaGp = pgrp->rva;
        while (pgrp->pgrpNext != NULL && strncmp(".sdata$", pgrp->pgrpNext->szName, 7) == 0)
            pgrp = pgrp->pgrpNext;
        rvaGpMax = pgrp->cb + pgrp->rva;
    }
}

// @ 0x004670e0 regs: esi=phdr
void __stdcall BuildSectionHeader(SEC* psec, _IMAGE_SECTION_HEADER* phdr)
{
    const char* pchSrc = psec->szName;
    unsigned char* pchDst = phdr->Name;
    size_t cch = 8;
    do {
        if (*pchSrc == '\0') {
            if (cch != 0)
                memset(pchDst, 0, cch);
            break;
        }
        *pchDst++ = *pchSrc++;
        cch--;
    } while (cch != 0);
    phdr->Misc.VirtualSize = psec->cbVirt;
    phdr->VirtualAddress = psec->rva;
    phdr->SizeOfRawData = psec->cbRaw;
    phdr->PointerToRawData = psec->foRaw;
    phdr->PointerToRelocations = 0;
    phdr->PointerToLinenumbers = 0;
    phdr->NumberOfRelocations = 0;
    phdr->NumberOfLinenumbers = 0;
    phdr->Characteristics = psec->flags & 0xffff7fff;
    if (psec->cbRaw == 0)
        phdr->PointerToRawData = 0;
}

// @ 0x00467160 regs: none (ret 4)
void IMAGE::EmitSectionHeaders(void)
{
    _IMAGE_SECTION_HEADER hdr;
    short isec = 1;
    for (SEC* psec = psecFirst; psec != NULL; psec = psec->psecNext) {
        if (psec->cb != 0) {
            BuildSectionHeader(psec, &hdr);
            if (psec != psecDebug) {
                (this->*WriteSecHeader)(FileWriteHandle, psec, &hdr);
                psec->isec = isec;
                isec++;
            }
        }
    }
}

// @ 0x004671f0 regs: ebx=pext esi=pimage
void __stdcall AllocateCommonPEXT(IMAGE* pimage, EXTERNAL* pext)
{
    if (((pext->flags >> 1) & 1) == 0)
        return;
    CON* pcon = pext->pcon;
    if (pcon != NULL) {
        for (; pcon != NULL; pcon = pcon->pconAlias) {
            if ((pcon->flags & 0x4000) == 0) {
                if (pcon != NULL)
                    return;
                break;
            }
        }
    }
    unsigned long cb = pext->cbCommon;
    const char* szSec;
    unsigned long flags;
    if ((pext->flags & 0x800000) == 0) {
        szSec = ".bss";
        flags = 0xc0000080;
    } else if (pimage->wMachine == 0x200) {
        szSec = ".sbss";
        flags = 0xc0008080;
    } else {
        szSec = ".sdata";
        flags = 0xc0000040;
    }
    if (cb < 2)
        flags |= 0x100000;
    else if (cb < 3)
        flags |= 0x200000;
    else if (cb < 5)
        flags |= 0x300000;
    else if (cb < 9)
        flags |= 0x400000;
    else if (cb < 0x11)
        flags |= 0x500000;
    else
        flags |= 0x600000;
    pcon = pimage->PconNew(NULL, pimage->pmodLinkerDef, szSec, flags, cb);
    pext->pcon = pcon;
    if (pimage->fOptRef || pimage->fIcf)
        InitNodePcon(pimage, pcon, pimage->pst->pbStrings + pext->ibName, false);
    pext->cbCommon = 0;
}

// @ 0x004672f0 regs: eax=pmod
void __stdcall AllocateCommonPMOD(IMAGE* pimage, MOD* pmod)
{
    unsigned long cbTotal = 0;
    for (EXTERNAL_LIST* pel = pmod->pextlCommon; pel != NULL; pel = pel->pelNext) {
        AllocateCommonPEXT(pimage, pel->pext);
        CON* pcon = pel->pext->pcon;
        while (pcon != NULL && (pcon->flags & 0x4000) != 0)
            pcon = pcon->pconAlias;
        cbTotal += pcon->cb;
    }
    if (fINCR && cbTotal != 0 && ((pmod->pextlCommon->pext->flags >> 1) & 1) != 0) {
        cbTotal = (cbTotal * 0x14) / 100 + 8;
        CON* pcon = pmod->pextlCommon->pext->pcon;
        while (pcon != NULL && (pcon->flags & 0x4000) != 0)
            pcon = pcon->pconAlias;
        pcon->cb += cbTotal;
        pcon->cbPad = cbTotal;
    }
}

// @ 0x00467390 regs: ebx=this
void IMAGE::AllocateCommon(void)
{
    LIB* plib = NULL;
    for (;;) {
        LIB* plibNext = (plib != NULL) ? plib->plibNext : plibFirst;
        if (plibNext == NULL)
            break;
        plib = plibNext;
        for (MOD* pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext) {
            if (((pmod->wFlags >> 6) & 1) == 0)
                AllocateCommonPMOD(this, pmod);
        }
    }
    if (g_pmodCIL != NULL)
        AllocateCommonPMOD(this, g_pmodCIL);
    AllocateCommonPMOD(this, pmodLinkerDef);
}

// @ 0x00467400 regs: ebx=this
void IMAGE::CheckForWin32Imports(void)
{
    extern const wchar_t* const rgszWin32Dll[11];   // 0x40da4c: ADVAPI32.DLL ... WSOCK32.DLL
    CON* rgpconFound[11];
    memset(rgpconFound, 0, sizeof(rgpconFound));
    GRP* pgrp = PgrpFind(psecImportDescriptor, ".idata$2");
    if (pgrp != NULL) {
        for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext) {
            const wchar_t* szDll = pcon->pmod->szName;
            for (unsigned int i = 0; i < 11; i++) {
                if (rgpconFound[i] == NULL && _wcsicmp(szDll, rgszWin32Dll[i]) == 0)
                    rgpconFound[i] = pcon;
            }
        }
    }
    pgrp = PgrpFind(psecDelayLoadDescriptor, ".didat$2");
    if (pgrp != NULL) {
        for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext) {
            const wchar_t* szDll = pcon->pmod->szName;
            for (unsigned int i = 0; i < 11; i++) {
                if (rgpconFound[i] == NULL && _wcsicmp(szDll, rgszWin32Dll[i]) == 0)
                    rgpconFound[i] = pcon;
            }
        }
    }
    for (unsigned int i = 0; i < 11; i++) {
        if (rgpconFound[i] != NULL)
            rgpconFound[i]->Warning(0x108d, rgszWin32Dll[i]);
    }
}

// @ 0x00467530 regs: eax=this
void IMAGE::ImportSemantics(void)
{
    GRP* pgrp = PgrpFind(psecImportDescriptor, ".idata$2");
    if (pgrp != NULL) {
        if (!fDll)
            pgrp->wAlign = 4;
        pgrp = PgrpFind(psecImportDescriptor, ".idata$3");
        if (pgrp != NULL && !fDll)
            pgrp->wAlign = 4;
    }
    // { section, prefix, name6, nameA, name4, name5, nameB } for .idata$ and .didat$
    struct IMPORT_NAMES { SEC* psec; const char* szPrefix; const char* sz6; const char* szA; const char* sz4; const char* sz5; const char* szB; };
    static IMPORT_NAMES rgin[2] = {
        { psecImportDescriptor, ".idata$", ".idata$6", "", ".idata$4", ".idata$5", "" },
        { psecDelayLoadDescriptor, ".didat$", ".didat$6", ".didat$7", ".didat$4", ".didat$5", ".didat$8" },
    };
    for (unsigned int i = 0; i < 2; i++) {
        IMPORT_NAMES* pin = &rgin[i];
        if (pin->psec == NULL)
            continue;
        for (GRP* pg = pin->psec->pgrpHead; pg != NULL; pg = pg->pgrpNext) {
            if (strncmp(pg->szName, pin->szPrefix, 7) != 0)
                continue;
            if (strcmp(pg->szName, pin->sz4) != 0 && strcmp(pg->szName, pin->sz5) != 0
                && strcmp(pg->szName, pin->szB) != 0) {
                if (fINCR && (strcmp(pg->szName, pin->sz6) == 0 || strcmp(pg->szName, pin->szA) == 0)) {
                    int cb = 0;
                    CON* pconLast = NULL;
                    for (CON* pcon = pg->pconHead; pcon != NULL; pcon = pcon->pconNext) {
                        cb += pcon->cb;
                        pconLast = pcon;
                    }
                    cb = (cb * 10) / 100 + 0x100;
                    pconLast->cb += cb;
                    pconLast->cbPad = cb;
                }
                continue;
            }
            SortPGRPByPMOD(pg);
            CON* pconFirst = NULL;
            for (CON* pcon = pg->pconHead; pcon != NULL; pcon = pcon->pconNext) {
                if (pconFirst == NULL)
                    pconFirst = pcon;
                if (pcon->pmod != NULL) {
                    if (pconFirst == pcon && fINCR)
                        pconFirst = pcon->pconNext;
                    MoveToEndOfPMODsPCON(pcon);
                    if (fINCR) {
                        unsigned int c = 0;
                        for (; pconFirst != pcon; pconFirst = pconFirst->pconNext)
                            c++;
                        int cb = (((c & 0xffff) * 0x14) / 100 + 10) * pcon->cb;
                        pcon->cb += cb;
                        pcon->cbPad = cb;
                    }
                    pconFirst = pcon->pconNext;
                    pcon->pmod = NULL;
                }
            }
        }
    }
}

// @ 0x00467870 regs: edx=pplextOut
void IMAGE::DefineSelfImports(CON** ppcon, LEXT** pplext)
{
    unsigned long cbEntry = fDll ? 8 : 4;   // IAT entry size: 4 (PE32) or 8 (PE32+); fDll stands for fPlus here
    unsigned long flagsSec = fDll ? 0x400000 : 0x300000;
    bool fScan = (pplext == NULL);
    LEXT** pplextTail = NULL;
    if (!fScan) {
        *pplext = NULL;
        pplextTail = pplext;
    }
    EXTERNAL* pext = pst->pextFirst;
    for (;;) {
        EXTERNAL* pextCur = pext;
        if (pextCur == NULL) {
            if (!fScan)
                *pplextTail = NULL;
            return;
        }
        pext = pextCur->pextNext;
        if ((pextCur->flags & 0x100) != 0)
            continue;
        const char* szName = pst->pbStrings + pextCur->ibName;
        if (strncmp(szName, "__imp_", 6) != 0)
            continue;
        bool fNew;
        ELEMENT* pel = PelementLookup_HT(szName + 6, (HT*)pst, false, NULL, &fNew);
        if (pel == NULL)
            continue;
        EXTERNAL* pextTarget = (EXTERNAL*)pel->pv;
        if (pextTarget == NULL || (pextTarget->flags & 1) == 0)
            continue;
        if (fScan) {
            pextTarget->flags |= 0x1000000;
            AddEntryISYMForPext(pextTarget);
        }
        ST* pstOff = NULL;
        if (!fScan) {
            wchar_t* wszName = SzOutputSymbolName(szName + 6, false);
            if (fIncrDbFile) {
                Warning(NULL, 0xfd1, wszName);
            } else {
                ENM_MOD_EXT enm;
                enm.pfnNext = FNextEnmModExt;
                enm.pfnEnd = EndEnmCon;
                if ((pextCur->flags & 0x1000) != 0) {
                    enm.ul0 = pextCur->flags2;
                    enm.ul1 = 0;
                }
                enm.pext = pextCur;
                if (!FNextEnmModExt(&enm)) {
                    Warning(NULL, 0xfd1, wszName);
                } else {
                    do {
                        if (!fFullLink && SzRefFunc(pst, pextCur, enm.pmod) != NULL) {
                            wchar_t* wszRef = SzRefFunc(pst, pextCur, enm.pmod);
                            enm.pmod->Warning(0x1079, wszName, wszRef);
                            HeapFree(Heap::hheap, 0, wszRef);
                        } else {
                            enm.pmod->Warning(0xfd1, wszName);
                        }
                    } while (FNextEnmModExt(&enm));
                }
            }
            HeapFree(Heap::hheap, 0, wszName);
            if (*ppcon == NULL) {
                const char* szSec;
                unsigned long flags;
                if (wMachine == 0x200) {
                    szSec = ".srdata";
                    flags = flagsSec | 0x40008040;
                } else {
                    szSec = ".rdata";
                    flags = flagsSec | 0x40000040;
                }
                *ppcon = PconNew(NULL, pmodLinkerDef, szSec, flags, 0);
                if (FBuildGraph()) {
                    size_t cch = strlen(szName) + 1;
                    char* szNode = (char*)PvAlloc(cch + 13);
                    strcpy_s(szNode, cch + 13, "<SELF_IMPORT>");
                    strcat_s(szNode, cch + 13, szName);
                    InitNodePcon(this, *ppcon, szNode, true);
                    HeapFree(Heap::hheap, 0, szNode);
                }
            }
            pstOff = (ST*)(unsigned long)(*ppcon)->cb;
            (*ppcon)->cb += cbEntry;
        }
        UpdateExternalSymbol(pextCur, pstOff, NULL, 0, (int)pmodLinkerDef, 0, NULL, 0, 0);
        if (fScan)
            continue;
        LEXT* plext = (LEXT*)PvAllocInl(sizeof(LEXT));
        *pplextTail = plext;
        plext->pextImp = pextCur;
        LEXT* plext2 = (LEXT*)PvAllocInl(sizeof(LEXT));
        plext->plextNext = plext2;
        plext2->pextImp = pextTarget;
        pplextTail = &plext2->plextNext;
        if (!fFixed)
            cbBaseReloc++;
        if (FBuildGraph())
            PentNew_TCE(pextTarget);
    }
}

// @ 0x00467bd0 regs: none (ret 4)
void IMAGE::DefineImageBaseSymbol(void)
{
    if (!((clrType < 2 || (!fClrPure && !fClrIl)) && wMachine != 0xebc))
        return;
    unsigned short sub = wSubsystem;
    if (!(sub == 2 || sub == 3 || sub == 1 || sub == 7 || sub == 10 || sub == 0xb || sub == 0xd || sub == 0xc
          || sub == 0xe || sub == 0x10))
        return;
    bool fNew;
    ELEMENT* pel = PelementLookup_HT("___ImageBase", (HT*)pst, true, NULL, &fNew);
    if (pel == NULL)
        return;
    EXTERNAL* pext = (EXTERNAL*)pel->pv;
    if (pext == NULL || (pext->flags & 1) != 0)
        return;
    MOD* pmod = pmodLinkerDef;
    SetDefinedExt(pext, true, NULL);
    if ((pext->flags & 0x40c0) != 0)
        pext->flags &= 0xffffbf3f;
    pext->bFlags &= 0xfe;
    pext->pcon = NULL;
    pext->cbCommon = 0;
    pext->value = 0xfffffffe;
    *(unsigned short*)&pext->rva = 0;
    if (fINCR) {
        pext->pextIncrNext = pmod->pextIncrHead;
        pmod->pextIncrHead = pext;
    }
    RecordSymDef(NULL, pext, NULL);
}

// @ 0x00467d00 regs: none (ret 8)
unsigned long IMAGE::CalculateSectionSize(SEC* psec)
{
    unsigned long rva = 0;
    unsigned long cb = 0;
    for (GRP* pgrp = psec->pgrpHead; pgrp != NULL; pgrp = pgrp->pgrpNext) {
        unsigned long rvaAl = ~(pgrp->wAlign - 1) & rva;
        if (rvaAl != rva)
            rvaAl += pgrp->wAlign;
        int d = rvaAl - rva;
        rva += d;
        cb += d;
        for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext) {
            unsigned long fl = pcon->flags;
            if (((fl >> 0xb) & 1) == 0 && (fl & 0x4000) == 0 && (!fOptRef || (fl & 0x2000) != 0)) {
                int cbCon = pcon->cb;
                int dCon = 0;
                if (cbCon != 0) {
                    unsigned long rvaCon = rva;
                    if ((fl & 8) == 0)
                        rvaCon = RvaAlign(rva, fl);
                    dCon = cbCon + (rvaCon - rva);
                }
                rva += dCon;
                cb += dCon;
            }
        }
    }
    return cb;
}

// @ 0x00467da0 regs: none (ret 4)
unsigned long IMAGE::CbTextSection(void)
{
    SEC* psecPrev = NULL;
    SEC* psecCode = NULL;
    bool fMulti = false;
    for (;;) {
        SEC* psec = (psecPrev != NULL) ? psecPrev->psecNext : psecFirst;
        if (psec == NULL)
            break;
        psecPrev = psec;
        if ((psec->flags & 0x1e0) == 0x20 && psecCode != NULL) {
            fMulti = true;
            break;
        }
        if ((psec->flags & 0x1e0) == 0x20)
            psecCode = psec;
    }
    if (psecCode == NULL)
        return 0;
    if (!fMulti)
        return CalculateSectionSize(psecCode);
    bool fStarted = false;
    unsigned long cb = 0, cbCode2 = 0;
    for (SEC* psec = psecFirst; psec != NULL; psec = psec->psecNext) {
        bool fCode = (psec->flags & 0x1e0) == 0x20;
        if (fStarted || fCode) {
            unsigned long cbAlign = cbSecAlign;
            fStarted = true;
            cb = CalculateSectionSize(psec) + ((cb - 1) / cbAlign + 1) * cbAlign;
            if (fCode)
                cbCode2 = cb;
        }
    }
    return cbCode2;
}

// @ 0x00467e80 regs: esi=this
void IMAGE::DefineENCSymbols(CON** ppcon, LEXT** pplext)
{
    g_pconTextBss = NULL;
    unsigned long cb = g_cbTextBss;
    if ((dwOpt & 2) == 0) {
        unsigned long cbText = CbTextSection();
        if ((cbText & 0xfffffffe) < 0x20001)
            cb = 0x10000;
        else
            cb = CbTextSection() >> 1;
    }
    g_pconTextBss = PconNew(NULL, pmodLinkerDef, ".textbss", 0xe00000a0, cb);
    g_psecTextBss = g_pconTextBss->pgrp->psec;
    bool fNew;
    EXTERNAL* pextBegin = pst->LookupExternSz("__enc$textbss$begin", &fNew, 0);
    UpdateExternalSymbol(pextBegin, NULL, NULL, 0, (int)pmodLinkerDef, 0, NULL, 0, 0);
    LEXT* plext = (LEXT*)PvAllocInl(sizeof(LEXT));
    g_plextTextBss = plext;
    plext->pextImp = pextBegin;
    EXTERNAL* pextEnd = pst->LookupExternSz("__enc$textbss$end", &fNew, 0);
    UpdateExternalSymbol(pextEnd, (ST*)cb, NULL, 0, (int)pmodLinkerDef, 0, NULL, 0, 0);
    LEXT* plext2 = (LEXT*)PvAllocInl(sizeof(LEXT));
    plext->plextNext = plext2;
    plext2->pextImp = pextEnd;
    plext2->plextNext = NULL;
    if (wszPdbCopy == NULL)
        wszPdbCopy = Strdup(szPdbFilename);
}

// @ 0x00467ff0 regs: eax=this
void IMAGE::InitializeBaseRelocations(void)
{
    if ((dwOpt & 0x20) == 0 && ((wCharacteristics >> 0xd) & 1) == 0 && !fDriver && (wDllChar & 0x40) == 0
        && (!fClrIl || !FPureMSIL()) && !fNoReloc && wSubsystem != 1 && wSubsystem != 0xe && wSubsystem != 0x10)
        fFixed = true;
    if (fFixed) {
        wCharacteristics |= 1;
        cbBaseReloc = 0;
        return;
    }
    if (cbBaseReloc == 0) {
        fNoBaseRelocs = true;
        if (fINCR) {
            cbBaseReloc = 1;
        } else if (!fDll && wSubsystem > 1) {
            if (wSubsystem < 4) {
                if (wSubsysMajor < 5)
                    cbBaseReloc = 1;
            } else if (wSubsystem == 7) {
                cbBaseReloc = 1;
            }
        }
        if (cbBaseReloc == 0)
            goto Alloc;
    }
    psecBaseReloc = PsecNew(NULL, ".reloc", 0x42000040);
    psecBaseReloc->cb = 1;
Alloc:
    BASE_RELOC* pbr = (BASE_RELOC*)HeapAlloc(Heap::hheap, 0, cbBaseReloc * sizeof(BASE_RELOC));
    if (pbr == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    rgbr = pbr;
    pbrCur = pbr;
    pbrEnd = pbr + cbBaseReloc;
}

// @ 0x00468130
void __stdcall ApplyCommandLineSectionAttributes(IMAGE* pimage, SEC* psec)
{
    const char* szSec = psec->szName;
    UTF8_NAME_ENTRY* pnle = SectionNames.pnleFirst;
    for (unsigned int i = 0; i < SectionNames.cnle; i++, pnle = pnle->pnleNext) {
        const char* szSpec = pnle->szUtf8;
        const char* pchComma = strchr(szSpec, ',');
        size_t cchName = pchComma - szSpec;
        const char* pchAttr = pchComma + 1;
        if (strncmp(szSpec, szSec, cchName) != 0 || szSec[cchName] != '\0')
            continue;
        pnle->wFlags |= 0x100;
        if (*pchAttr != ',') {
            unsigned long flagsSet = 0;          // uVar12
            bool fPositive = true;
            unsigned long flagsToggle = 0;       // uVar11
            bool fShared = false;
            for (;;) {
                char ch = *pchAttr;
                if (ch == '\0' || ch == ',')
                    break;
                bool fNegAttr = false;
                unsigned long bit;
                switch (toupper(ch)) {
                case '!':
                case 'N':
                    fPositive = !fPositive;
                    bit = 0;
                    break;
                default:
                    Fatal(NULL, 0x471, pnle->szW);
                case 'D':
                    bit = 0x2000000;
                    break;
                case 'E':
                    if (fPositive)
                        flagsSet |= 0xc0000000;
                    bit = 0x20000000;
                    break;
                case 'K':
                    fNegAttr = true;
                    bit = 0x4000000;
                    break;
                case 'P':
                    fNegAttr = true;
                    bit = 0x8000000;
                    break;
                case 'R':
                    if (fPositive)
                        flagsSet |= 0xa0000000;
                    bit = 0x40000000;
                    break;
                case 'S':
                    bit = 0x10000000;
                    fShared = true;
                    break;
                case 'W':
                    if (fPositive)
                        flagsSet |= 0x60000000;
                    bit = 0x80000000;
                    break;
                }
                flagsSet |= bit;
                if (fNegAttr == fPositive)
                    flagsToggle &= ~bit;
                else
                    flagsToggle |= bit;
                pchAttr++;
            }
            psec->flags = (~flagsSet & psec->flags) | flagsToggle;
            if (fShared && (psec->flags & 0x10000000) != 0 && (int)psec->flags >= 0) {
                wchar_t* wszSec = WszDupUtf8(szSec);
                Warning(NULL, 0x107f, wszSec, L"WRITE (W)");
                HeapFree(Heap::hheap, 0, wszSec);
            }
            if (*pchAttr != ',')
                continue;
        }
        if (_strnicmp(pchAttr + 1, "align=", 6) == 0) {
            if (!pimage->fDriver)
                Fatal(NULL, 0x4c4, L"/SECTION:,,ALIGN=", L"/DRIVER");
            unsigned int cbAlign;
            char chExtra;
            int n = sscanf_s(pchAttr + 7, "%i%c", &cbAlign, &chExtra, 1);
            if (n != 1 || (cbAlign & (cbAlign - 1)) != 0 || cbAlign < pimage->cbSecAlign || cbAlign > 0x10000)
                Fatal(NULL, 0x471, pchAttr + 1);
            unsigned long cbDefPage = CbDefPage(pimage);
            if (cbDefPage < cbAlign)
                Warning(NULL, 0x1082, cbAlign, cbDefPage);
            psec->cbAlign = cbAlign;
        }
    }
}

// @ 0x00468480
int __cdecl BaseRelocAddrCompare(const void* pv1, const void* pv2)
{
    return ((const BASE_RELOC*)pv1)->rva - ((const BASE_RELOC*)pv2)->rva;
}

// @ 0x00468490 regs: eax=szFile
void IMAGE::WriteBaseRelocationsToFile(const unsigned short* szFile)
{
    FILE* pf = _wfsopen((const wchar_t*)szFile, L"wt", _SH_DENYWR);
    if (pf == NULL)
        Fatal(NULL, 0x490, szFile);
    __time64_t t = ulTimeDate;
    const wchar_t* szTime = _wctime64(&t);
    if (szTime == NULL)
        szTime = L"invalid\n";
    fwprintf(pf, L"Timestamp: %08X %s\n", (unsigned long)t, szTime);
    for (BASE_RELOC* pbr = rgbr; pbr != pbrCur; pbr++)
        fwprintf(pf, L"%04X %04X %08X %08X\n", (unsigned int)pbr->wType, (int)pbr->swExtra, pbr->rva, pbr->ulExtra);
    fclose(pf);
}

// the file position of the output image (FileTell of the original)
static __forceinline unsigned long FoCur(int fd)
{
    return (unsigned long)FileSeek(fd, 0, SEEK_CUR);
}

// @ 0x00468550 regs: none (ret 4)
void IMAGE::WriteBaseRelocations(void)
{
    unsigned long foBlock = psecBaseReloc->foRaw;
    unsigned long foEnd = psecBaseReloc->cb + foBlock;
    unsigned short wZero = 0;
    for (GRP* pgrp = psecBaseReloc->pgrpHead; pgrp != NULL; pgrp = pgrp->pgrpNext) {
        if (pgrp->foRaw <= foEnd)
            foEnd = pgrp->foRaw;
    }
    unsigned long rvaPage = (pbrCur == rgbr) ? 0 : (rgbr->rva & 0xfffff000);
    struct { unsigned long rva; unsigned long cb; } hdr;
    hdr.rva = rvaPage;
    FileSeek(FileWriteHandle, foBlock + 8, SEEK_SET);
    for (BASE_RELOC* pbr = rgbr; pbr != pbrCur; pbr++) {
        unsigned long rvaPageCur = pbr->rva & 0xfffff000;
        if (rvaPageCur != hdr.rva) {
            unsigned long foNow = FoCur(FileWriteHandle);
            unsigned long cbBlk = foNow - foBlock;
            if ((cbBlk & 2) != 0) {
                cbBlk += 2;
                FileWrite(FileWriteHandle, &wZero, 2);
                foNow += 2;
            }
            hdr.cb = cbBlk;
            FileSeek(FileWriteHandle, foBlock, SEEK_SET);
            FileWrite(FileWriteHandle, &hdr, 8);
            if (fINCR && cbBlk != 8)
                brinfo.rgrva[(hdr.rva - brinfo.rvaBase) >> 12] = foBlock;
            hdr.rva = rvaPageCur;
            FileSeek(FileWriteHandle, foNow + 8, SEEK_SET);
            foBlock = foNow;
        }
        unsigned short wEntry = (unsigned short)((pbr->wType << 12) | (pbr->rva & 0xfff));
        FileWrite(FileWriteHandle, &wEntry, 2);
        if (pbr->wType == 4)
            FileWrite(FileWriteHandle, &pbr->ulExtra, 2);
    }
    unsigned long foNow = FoCur(FileWriteHandle);
    unsigned long cbBlk = foNow - foBlock;
    if ((cbBlk & 2) != 0) {
        cbBlk += 2;
        FileWrite(FileWriteHandle, &wZero, 2);
        foNow += 2;
    }
    hdr.cb = cbBlk;
    FileSeek(FileWriteHandle, foBlock, SEEK_SET);
    FileWrite(FileWriteHandle, &hdr, 8);
    if (fINCR && cbBlk != 8)
        brinfo.rgrva[(hdr.rva - brinfo.rvaBase) >> 12] = foBlock;
    cbBaseReloc = foNow - psecBaseReloc->foRaw;
    if (foEnd < foNow)
        Fatal(OutFilename, 0x46a, foNow - foEnd);
    unsigned long cbTail = foEnd - foNow;
    psecBaseReloc->foAligned = foNow;
    if (cbTail != 0) {
        void* pv = HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cbTail);
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        FileSeek(FileWriteHandle, foNow, SEEK_SET);
        FileWrite(FileWriteHandle, pv, cbTail);
        HeapFree(Heap::hheap, 0, pv);
    }
    HeapFree(Heap::hheap, 0, rgbr);
}

// @ 0x00468b70 regs: none (ret 4)
void IMAGE::EmitRelocations(void)
{
    *(const wchar_t**)&szPhase = L"IMAGE::EmitRelocations";
    if (fFixed)
        return;
    qsort(rgbr, pbrCur - rgbr, sizeof(BASE_RELOC), BaseRelocAddrCompare);
    if (szRelocsFile != NULL)
        WriteBaseRelocationsToFile((const unsigned short*)szRelocsFile);
    if (!fIncrDbFile) {
        if (cbBaseReloc != 0) {
            for (SEC* psec = psecFirst; psec != NULL; psec = psec->psecNext) {
                if (psec->bMergedWarn != 0 && (psec->flags & 0x10000000) != 0 && (int)psec->flags < 0) {
                    wchar_t* wszSec = WszDupUtf8(psec->szName);
                    Warning(NULL, 0xffc, wszSec);
                    HeapFree(Heap::hheap, 0, wszSec);
                }
            }
            WriteBaseRelocations();
        }
    } else {
        cbBaseReloc = UpdateBaseRelocs(&brinfo);
    }
}

// @ 0x00468cb0 regs: eax=pimage
unsigned short __stdcall DefaultRelocType(IMAGE* pimage)
{
    switch (pimage->wMachine) {
    case 0x200:
        return 5;
    case 0x14c:
        return 6;
    case 0x166:
    case 0x1a6:
    case 0x266:
    case 0x366:
    case 0x466:
        return 2;
    case 0x1c0:
    case 0x1c2:
    case 0x8664:
        return 1;
    }
    return 0xffff;
}

// @ 0x00468da0 regs: eax=pimage
unsigned short __stdcall RvaRelocType(IMAGE* pimage)
{
    switch (pimage->wMachine) {
    case 0x14c:
        return 7;
    case 0x166:
    case 0x266:
    case 0x366:
    case 0x466:
        return 0x22;
    case 0x200:
    case 0x1a6:
        return 0x10;
    case 0x1c0:
    case 0x1c2:
        return 2;
    case 0x8664:
        return 3;
    }
    return 0xffff;
}

// @ 0x00468ea0 regs: ebx=this
void IMAGE::WriteSelfImports(CON* pconIat, LEXT** pplext)
{
    if (*pplext == NULL)
        return;
    unsigned short wRelocType = DefaultRelocType(this);
    FileSeek(FileWriteHandle, pconIat->foRaw, SEEK_SET);
    LEXT* plext = *pplext;
    while (plext != NULL) {
        EXTERNAL* pextImp = (*pplext)->pextImp;
        EXTERNAL* pextTarget = (*pplext)->plextNext->pextImp;
        CON* pcon = pextImp->pcon;
        while (pcon != NULL && (pcon->flags & 0x4000) != 0)
            pcon = pcon->pconAlias;
        unsigned long rvaTarget;
        if (!fINCR || pextTarget->offIncr == 0) {
            rvaTarget = pextTarget->rva;
        } else {
            CON* pconJmp = pjmptbl->PconNearestJmpTbl(pextTarget->offIncr);
            rvaTarget = pconJmp->rva + pextTarget->offIncr;
        }
        unsigned long long va = (unsigned long long)rvaTarget + ((unsigned long long)ulBaseHi << 32 | ulBaseLo);
        if (!fDll)
            FileWrite(FileWriteHandle, &va, 4);
        else
            FileWrite(FileWriteHandle, &va, 8);
        pextImp->rva = pextImp->cbCommon + pcon->rva;
        if (((dwDbgFlags >> 1) & 1) != 0) {
            unsigned char bPub;
            if (pextTarget->value == (unsigned long)-1 && (pextTarget->flags & 0x20) != 0)
                bPub = 0;
            else
                bPub = pextTarget->bFlags & 1;
            SaveDebugFixup(wRelocType, -(unsigned short)(bPub != 0) & 0x8000, pextImp->rva, rvaTarget);
        }
        if (!fFixed) {
            pbrCur->rva = pextImp->pcon->rva;
            pbrCur->swExtra = (short)pextTarget->value;
            pbrCur->ulExtra = 0;
            pbrCur->wType = (fDll ? 7 : 0) + 3;
            pbrCur++;
        }
        LEXT* plextNext = *pplext;
        *pplext = plextNext->plextNext->plextNext;
        HeapFree(Heap::hheap, 0, plextNext->plextNext);
        HeapFree(Heap::hheap, 0, plextNext);
        plext = *pplext;
    }
}

// @ 0x00469120 regs: ebx=this
void IMAGE::WriteENCSymbols(void)
{
    if (g_plextTextBss == NULL)
        return;
    EXTERNAL* pext = g_plextTextBss->pextImp;
    pext->rva = g_pconTextBss->rva;
    SEC* psec = pext->pcon->pgrp->psec;
    bool fPub;
    if (pext->value == (unsigned long)-1 && (pext->flags & 0x20) != 0)
        fPub = false;
    else
        fPub = (pext->bFlags & 1) != 0;
    DBG_AddPublicDBI(pext->pcon->pgrp->szName, fPub, (unsigned short)g_pconTextBss->rva - (unsigned short)psec->rva, 0);
    EXTERNAL* pextEnd = g_plextTextBss->plextNext->pextImp;
    unsigned long rvaEnd = g_pconTextBss->rva + (g_pconTextBss->cb - g_pconTextBss->cbPad);
    pextEnd->rva = rvaEnd;
    psec = pextEnd->pcon->pgrp->psec;
    if (pextEnd->value == (unsigned long)-1 && (pextEnd->flags & 0x20) != 0)
        fPub = false;
    else
        fPub = (pextEnd->bFlags & 1) != 0;
    DBG_AddPublicDBI(pextEnd->pcon->pgrp->szName, fPub, (unsigned short)rvaEnd - (unsigned short)psec->rva, 0);
    DBG_AddLinkInfo(this);
}

// @ 0x004691e0 regs: edi=this
void IMAGE::WriteDebugInfo(void)
{
    if (fDebug == 0)
        return;
    struct { unsigned long sig; unsigned long guid[4]; unsigned long age; } cv;
    if (fPdb) {
        FileSeek(FileWriteHandle, pconCvSignature->foRaw, SEEK_SET);
        cv.sig = 0x53445352;            // "RSDS"
        cv.guid[0] = guid0;
        cv.guid[1] = guid1;
        cv.guid[2] = guid2;
        cv.guid[3] = guid3;
        cv.age = ulPdbAge;
        FileWrite(FileWriteHandle, &cv, 0x18);
        FileWrite(FileWriteHandle, szPdbOutputNameUtf8, strlen(szPdbOutputNameUtf8) + 1);
        cbDebug += 0x1c;
        rvaCvSig = pconCvSignature->foRaw + 0x14;
    }
    CON* pconDir = pconDebugDir;
    if (cbDebug != 0)
        rvaDebug = pconDir->rva;
    _IMAGE_DEBUG_DIRECTORY dbg;
    memset(&dbg, 0, sizeof(dbg));
    dbg.TimeDateStamp = ulTimeDate;
    FileSeek(FileWriteHandle, pconDir->foRaw, SEEK_SET);
    if (fPdb) {
        dbg.Type = 2;                   // IMAGE_DEBUG_TYPE_CODEVIEW
        dbg.SizeOfData = strlen(szPdbOutputNameUtf8) + 0x19;
        dbg.AddressOfRawData = pconCvSignature->foRaw;
        dbg.PointerToRawData = pconCvSignature->cb;
        HeapFree(Heap::hheap, 0, szPdbFilename);
        FileWrite(FileWriteHandle, &dbg, 0x1c);
    }
}

// @ 0x00469470 regs: none (ret 4)
bool IMAGE::FDefaultOptWin98(void)
{
    if (cbFileAlign == 0x1000)
        return false;
    unsigned long cbMapped = 0, cbFile = 0, rva = 0;
    for (SEC* psec = psecFirst; psec != NULL; psec = psec->psecNext) {
        if (psec == psecDebug || (psec->flags & 0x1e0) == 0x80)
            continue;
        unsigned long cbExtra = psec->cb;
        if (psecBaseReloc == psec && !fFixed) {
            if (!fNoBaseRelocs) {
                unsigned long cPages = (rva - (rvaFirstSec & 0xfffff000) + 0xfff) >> 12;
                if (cbBaseReloc < cPages)
                    cPages = cbBaseReloc;
                cbExtra = cbBaseReloc * 2 + cPages * 10;
            } else {
                cbExtra = (cbBaseReloc != 0) ? 8 : 0;
            }
        }
        int cbSec = 0;
        for (GRP* pgrp = psec->pgrpHead; pgrp != NULL; pgrp = pgrp->pgrpNext) {
            unsigned long rvaAl = ~(pgrp->wAlign - 1) & rva;
            if (rvaAl != rva)
                rvaAl += pgrp->wAlign;
            if (rvaAl - rva != 0)
                cbSec += rvaAl - rva;
            for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext) {
                if (((pcon->flags >> 0xb) & 1) == 0) {
                    unsigned long rvaCon = rva;
                    if ((pcon->flags & 8) == 0)
                        rvaCon = RvaAlign(rva, pcon->flags);
                    if (rvaCon - rva != 0)
                        cbSec += rvaCon - rva;
                    cbSec += pcon->cb;
                }
            }
        }
        if (cbExtra != 0 || cbSec != 0) {
            cbExtra = cbSec - 1 + cbExtra;
            cbMapped += 0x1000 + (cbExtra & 0xfffff000);
            int cbRaw = (cbExtra / cbFileAlign + 1) * cbFileAlign;
            cbFile += cbRaw;
            rva += ((cbRaw - 1U) / cbSecAlign + 1) * cbSecAlign;
        }
    }
    if (cbMapped <= cbFile || ((cbMapped - cbFile) * 100) / cbFile < 0x15)
        return true;
    return false;
}

// @ 0x00469640 regs: edi=this
void IMAGE::UpdateOptionalHeader(void)
{
    EXTERNAL* pextE = pextEntry;
    if (g_fSawCORMeta) {
        if (pextComEntry == NULL) {
            if (pconMSILStubEntry != NULL)
                rvaEntry = pconMSILStubEntry->rva;
        } else {
            rvaEntry = pextComEntry->rva;
        }
    } else if (pextE != NULL) {
        if (fINCR && pextE->offIncr != 0) {
            if (pjmptbl->cTbl == 0)
                rvaEntry = 0 + pextE->offIncr;
            else
                rvaEntry = pjmptbl->pconCur->rva + pextE->offIncr;
        } else {
            unsigned long rva = pextE->rva;
            rvaEntry = rva;
            if (((pextE->pcon->flags & 0x20000) != 0) && (wMachine == 0x266 || wMachine == 0x466 || wMachine == 0x1c2))
                rvaEntry = rva | 1;
        }
    }
    if (pgrpExport->cb != 0) {
        rvaExport = pgrpExport->rva;
        cbExport = pgrpExport->cb;
    }
    GRP* pgrp = PgrpFind(psecImportDescriptor, ".idata$2");
    if (pgrp != NULL && pgrp->cb != 0) {
        rvaImport = pgrp->rva;
        cbImport = pgrp->cb + 0x14;
    }
    pgrp = PgrpFind(psecImportDescriptor, ".idata$5");
    if (pgrp != NULL && pgrp->cb != 0) {
        rvaIat = pgrp->rva;
        cbIat = pgrp->cb;
    }
    pgrp = PgrpFind(psecDelayLoadDescriptor, ".didat$2");
    if (pgrp != NULL && pgrp->cb != 0) {
        rvaDelayImp = pgrp->rva;
        cbDelayImp = pgrp->cb + 0x20;
    }
    if (pconComDesc != NULL) {
        rvaComDesc = pconComDesc->rva;
        cbComDesc = 0x48;
    }
    if (psecException->cbVirt != 0 && ppdata->cRfe != 0) {
        cbException = ppdata->cbRFEFixed * ppdata->cRfe;
        rvaException = psecException->rva;
    }
    if (psecBaseReloc != NULL && psecBaseReloc->cbVirt != 0)
        rvaBaseReloc = psecBaseReloc->rva;
    if (pextGp != NULL)
        rvaGp = pextGp->rva;
    bool fNew;
    ELEMENT* pel = PelementLookup_HT("__tls_used", (HT*)pst, true, NULL, &fNew);
    if (pel != NULL) {
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        if (pext != NULL && (pext->flags & 1) != 0 && pext->pcon != NULL) {
            for (CON* pcon = pext->pcon; pcon != NULL; pcon = pcon->pconAlias) {
                if ((pcon->flags & 0x4000) == 0) {
                    rvaTls = pext->rva;
                    cbTls = (fDll ? 0x10 : 0) + 0x18;
                    break;
                }
            }
        }
    }
    pel = PelementLookup_HT("__load_config_used", (HT*)pst, true, NULL, &fNew);
    if (pel != NULL) {
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        if (pext != NULL && (pext->flags & 1) != 0 && pext->pcon != NULL) {
            for (CON* pcon = pext->pcon; pcon != NULL; pcon = pcon->pconAlias) {
                if ((pcon->flags & 0x4000) == 0) {
                    rvaLoadCfg = pext->rva;
                    if (wMachine == 0x200)
                        cbLoadCfg = 0x60;
                    else if (wMachine == 0x14c)
                        cbLoadCfg = 0x40;
                    else
                        cbLoadCfg = (fDll ? 0x28 : 0) + 0x48;
                    break;
                }
            }
        }
    }
    if ((clrType > 1 && (fClrPure || fClrIl)) || (fSafeSeh && g_fSEHEmpty))
        wDllChar |= 0x400;
}

// @ 0x00469950
int __cdecl cmpPmodOffCompare(const void* pv1, const void* pv2)
{
    return **(const int* const*)pv1 - **(const int* const*)pv2;
}

// @ 0x00469970 regs: none (ret 4)
void IMAGE::SortLibMods(void)
{
    unsigned int cAlloc = 0x400;
    MOD** rgpmod = (MOD**)PvAllocInl(0x1000);
    LIB* plib = NULL;
    for (;;) {
        LIB* plibCur = (plib != NULL) ? plib->plibNext : plibFirst;
        if (plibCur == NULL)
            break;
        plib = plibCur;
        if (plib == plibCmdLineObjs)
            continue;
        unsigned int cmod = 0;
        for (MOD* pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext) {
            if (cAlloc <= cmod) {
                cAlloc *= 2;
                if (rgpmod == NULL)
                    rgpmod = (MOD**)HeapAlloc(Heap::hheap, 0, cAlloc * 4);
                else
                    rgpmod = (MOD**)HeapReAlloc(Heap::hheap, 0, rgpmod, cAlloc * 4);
                if (rgpmod == NULL)
                    Fatal(NULL, LNK_OUTOFMEMORY);
            }
            rgpmod[cmod++] = pmod;
        }
        qsort(rgpmod, cmod, 4, cmpPmodOffCompare);
        plib->pmodFirst = NULL;
        for (unsigned int i = 0; i < cmod; i++) {
            rgpmod[i]->pmodNext = plib->pmodFirst;
            plib->pmodFirst = rgpmod[i];
        }
    }
    HeapFree(Heap::hheap, 0, rgpmod);
}

// The text of the subsystem switch that conflicts with a default (the original's switch ladder).
static const wchar_t* SzSubsysSwitch(IMAGE* pimage, bool fNative)
{
    unsigned short sub = pimage->wSubsystem;
    if (fNative) {
        if (sub == 1) return L"SUBSYSTEM:NATIVE";
        if (sub == 7) return L"SUBSYSTEM:POSIX";
        if (sub == 9) return L"SUBSYSTEM:WINDOWSCE";
    }
    if (sub == 10) return L"SUBSYSTEM:EFI_APPLICATION";
    if (sub == 0xb) return L"SUBSYSTEM:EFI_BOOT_SERVICE_DRIVER";
    if (sub == 0xd) return L"SUBSYSTEM:EFI_ROM";
    if (sub == 0xc) return L"SUBSYSTEM:EFI_RUNTIME_DRIVER";
    if (sub == 0xe) return L"SUBSYSTEM:XBOX";
    if (sub == 0x10) return L"SUBSYSTEM:BOOT_APPLICATION";
    return NULL;
}

// @ 0x00469a90 regs: esi=pimage
void __stdcall SetDefaultDynamicBase(IMAGE* pimage)
{
    const wchar_t* szConflict = pimage->fDriver ? L"DRIVER" : SzSubsysSwitch(pimage, false);
    if ((pimage->dwOpt & 4) == 0) {
        if (!pimage->fFixed && szConflict == NULL) {
            unsigned short sub = pimage->wSubsystem;
            if ((sub != 1 && sub != 2 && sub != 3) || pimage->wSubsysMajor < 6) {
                if (!pimage->FPureMSIL())
                    return;
                if (!pimage->fClrIl)
                    return;
            }
            pimage->wDllChar |= 0x40;
        }
    } else if (szConflict != NULL) {
        const wchar_t* szSwitch;
        if ((pimage->wDllChar & 0x40) == 0) {
            szSwitch = L"DYNAMICBASE:NO";
        } else {
            szSwitch = L"DYNAMICBASE";
            pimage->wDllChar &= 0xffbf;
        }
        Fatal(OutFilename, 0x50f, szSwitch, szConflict, szSwitch);
    }
}

// @ 0x00469b90 regs: esi=pimage
void __stdcall SetDefaultNXCompat(IMAGE* pimage)
{
    const wchar_t* szConflict = pimage->fDriver ? L"DRIVER" : SzSubsysSwitch(pimage, false);
    if ((pimage->dwOpt & 0x20000000) == 0) {
        if (szConflict == NULL) {
            unsigned short sub = pimage->wSubsystem;
            if ((sub != 1 && sub != 2 && sub != 3) || pimage->wSubsysMajor < 6) {
                if (((pimage->wCharacteristics >> 0xd) & 1) == 0)
                    return;
                if (!pimage->FPureMSIL())
                    return;
                if (!pimage->fClrIl)
                    return;
            }
            pimage->wDllChar |= 0x100;
        }
    } else if (szConflict != NULL) {
        const wchar_t* szSwitch;
        if ((pimage->wDllChar & 0x100) == 0) {
            szSwitch = L"NXCOMPAT:NO";
        } else {
            szSwitch = L"NXCOMPAT";
            pimage->wDllChar &= 0xfeff;
        }
        Fatal(OutFilename, 0x50f, szSwitch, szConflict, szSwitch);
    }
}

// @ 0x00469ca0 regs: esi=pimage
void __stdcall SetDefaultTSAware(IMAGE* pimage)
{
    const wchar_t* szConflict;
    if ((pimage->wCharacteristics & 0x2000) != 0)
        szConflict = L"DLL";
    else if (pimage->fDriver)
        szConflict = L"DRIVER";
    else
        szConflict = SzSubsysSwitch(pimage, true);
    if ((pimage->dwOpt & 0x100000) == 0) {
        if (szConflict == NULL && (pimage->wSubsystem == 2 || pimage->wSubsystem == 3) && pimage->wSubsysMajor > 4)
            pimage->wDllChar |= 0x8000;
    } else if (szConflict != NULL) {
        const wchar_t* szSwitch;
        if ((pimage->wDllChar & 0x8000) == 0) {
            szSwitch = L"TSAWARE:NO";
        } else {
            szSwitch = L"TSAWARE";
            pimage->wDllChar &= 0x7fff;
        }
        Warning(NULL, 0xfeb, szSwitch, szConflict);
    }
}

// @ 0x00469dc0 regs: std
void IMAGE::CheckCRTSection(const char* szSec)
{
    SEC* psec = PsecFindNoFlags(szSec);
    if (psec == NULL || psec->cb == 0)
        return;
    MOD* pmodLast = NULL;
    for (GRP* pgrp = psec->pgrpHead; pgrp != NULL; pgrp = pgrp->pgrpNext) {
        for (CON* pcon = pgrp->pconHead; pcon != NULL; pcon = pcon->pconNext) {
            MOD* pmod = pcon->pmod;
            if (pmod == pmodLast)
                continue;
            size_t cb = strlen(szSec) + 1;
            wchar_t* wsz = (wchar_t*)PvAllocInl(cb * 2);
            if (MultiByteToWideChar(CP_UTF8, 0, szSec, cb, wsz, cb) == 0)
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            pmod->Warning(0x1072, wsz);
            HeapFree(Heap::hheap, 0, wsz);
            pmodLast = pmod;
        }
    }
}

// @ 0x00469f20 regs: none (ret 4)
int IMAGE::BuildImage(void)
{
    const wchar_t* szPhaseSave = szPhase;
    *(const wchar_t**)&szPhase = L"IMAGE::BuildImage";
    ContribInit();
    _IMAGE_SECTION_HEADER* phdrAll = (_IMAGE_SECTION_HEADER*)VirtualAlloc(NULL, 20000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (phdrAll == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    cGlobalRgciCon = 500;
    fDidInitRgci = true;
    if (fOptRef || fIcf)
        g_cTceNodes = 0;
    GlobalImgSecHdr = phdrAll;
    CreateDefaultSections();
    if (fDebug != 0) {
        pconDebugDir = PconNew(NULL, pmodLinkerDef, ".rdata", 0x40000040, fPdb ? 0x1c : 0);
        if (fOptRef || fIcf)
            InitNodePcon(this, pconDebugDir, "<Debug Directory>", true);
    }
    if (g_fPGO && !g_fForcePGORepro)
        PogoOpt();
    Pass1();
    ResolveAlternateNames(this, false, false);
    bool fSawMeta = g_fSawCORMeta;
    if (!fClrIl) {
        fClrIl = true;
        if (!fSawMeta || !fClrPure)
            clrType = 1;
    }
    if (fFullLink) {
        if (fSawMeta && (clrType != 3 || (!fClrPure && !fClrIl)))
            ResolveManagedSymbols(false);
        ResolveLinkerDefinedSymbols();
        if (pextComEntry != NULL)
            pextComEntry->flags |= 0x1000000;
        if (pextEntry != NULL)
            pextEntry->flags |= 0x1000000;
        DefineWeakExternals(this);
        pst->PrintUndefinedExternals(false);
        if (UndefinedSymbols != 0 && ((dwUndefFlags & 1) == 0 || (pextEntry != NULL && (pextEntry->flags & 1) == 0)))
            Fatal(OutFilename, 0x460, UndefinedSymbols);
        if (fMultipleDefinitions) {
            if ((dwUndefFlags & 2) == 0)
                Fatal(OutFilename, 0x491);
            Warning(NULL, 0xff8);
        } else if (UndefinedSymbols != 0) {
            Warning(NULL, 0xff8);
        }
        UndefinedSymbols = 0;
        fMultipleDefinitions = false;
        DoCodeGen(this);
        ResetExternalSymbolTable();
        ResetManagedTransitions();
        ResetWeakExtList();
        FreeArgumentList(&LibPaths);
        if (wMachine == 0x200)
            pextGp = NULL;
        BuildExternalSymbolTable();
        ResolveAlternateNames(this, true, false);
    }
    bool fMidl = true;
    if (g_szPGD != NULL && (dwOpt & 0x200000) != 0)
        AddPogoLinkInfo(this);
    if (!g_fSawCORMeta) {
        if (clrType == 2)
            Fatal(OutFilename, 0x509);
    } else {
        if (clrType != 3 || (!fClrPure && !fClrIl))
            ResolveManagedSymbols(false);
        ComMetaMergeEnd(this);
        InferComEntryPoint(this);
        if (pgrpExport->cpcon != 0 && clrType > 1 && (fClrPure || fClrIl))
            pgrpExport->pconHead->Fatal(0x51e);
        if ((dwVerbose & 0x10) != 0) {
            const wchar_t* szType;
            if (clrType == 1)
                szType = L"ijw/native";
            else if (clrType == 2)
                szType = L"pure";
            else if (clrType == 3)
                szType = L"safe";
            else
                szType = L"";
            Message(0x2350, szType);
        }
        if ((dwOpt & 0x2000) == 0 && fOptRef && FFriendAssembly()) {
            fOptRef = false;
            if (!FBuildGraph())
                Cleanup_TCE();
        }
    }
    InitSEHImage(this);
    bool fRunMidl;
    if (g_IDLStuff.rgi.c != 0 && !fNoMidl) {
        fRunMidl = true;
        if (MergeIDL(g_IDLStuff.rgpv, g_IDLStuff.rgi, g_IDLStuff.fOutput, NULL))
            InvokeMIDL(fDll, wMachine);
        else
            fRunMidl = fMidl = false;
    } else {
        fMidl = false;
        fRunMidl = false;
    }
    if (g_rgResFiles.c != 0 || fMidl)
        ProcessResFiles(this, plibRes, fRunMidl);
    AssignWeakExternals(this);
    if (fPdb) {
        szPdbFilename = DeterminePDBFilename(this, NULL, NULL);
        DBG_OpenPDB(this, NULL);
        if (!fIncrDbFile)
            DBG_CreateDBI(this);
    }
    if (!fINCR) {
        szIncrDbFilename = SzGenIncrDbFilename(this);
        if (szIncrDbFilename != NULL) {
            struct _stat64i32 st;
            if (FValidILKFile(szIncrDbFilename, false, this, &st))
                _wunlink(szIncrDbFilename);
            HeapFree(Heap::hheap, 0, szIncrDbFilename);
        }
    }
    if (fInfo) {
        if (szInfoFilename == NULL)
            szInfoFilename = SzModifyFilename(NULL, NULL);
        InfoOpen(NULL);
    }
    WriteManifest(this);
    AllocateCommon();
    psecGpData = PsecNew(NULL, ".sdata", 0);
    psecVsData = PsecNew(NULL, ".vsdata", 0);
    unsigned short m = wMachine;
    if (m == 0x1c0 || m == 0x266 || m == 0x366 || m == 0x466 || m == 0x166 || m == 0x1a6 || m == 0x1c2) {
        SEC* psecSdata = PsecFindNoFlags(".sdata");
        if (psecSdata != NULL && CbSecDebugData(psecSdata) != 0)
            Fatal(NULL, 0x484);
        if (CbSecDebugData(psecGpData) != 0 || CbSecDebugData(psecVsData) != 0) {
            if (((wCharacteristics >> 0xd) & 1) != 0 && m != 0x1c0 && m != 0x1a6 && m != 0x1c2)
                Warning(NULL, 0xfe2);
            bool fNew;
            pextGp = pst->LookupExternSz("_gp", &fNew, 0);
            if ((pextGp->flags & 1) != 0)
                pextGp->pcon->Fatal(0x483);
            SetDefinedExt(pextGp, false, NULL);
            pextGp->value = 0xfffffffe;
        }
    }
    if ((clrType < 2 || (!fClrPure && !fClrIl)) && wMachine == 0x200) {
        bool fNew;
        pextGp = pst->LookupExternSz("_gp", &fNew, 0);
        if ((pextGp->flags & 1) != 0)
            pextGp->pcon->Fatal(0x483);
        SetDefinedExt(pextGp, false, NULL);
        pextGp->value = 0xfffffffe;
    }
    if (pextEntry != NULL) {
        if ((pextEntry->flags & 1) == 0
            || (g_fSawCORMeta && EntryPointName != NULL && *EntryPointName != '?'))
            ResolveEntryPoint(pst->pbStrings + pextEntry->ibName, true);
        if ((pextEntry->flags & 1) != 0) {
            if (((wCharacteristics >> 0xd) & 1) == 0) {
                if (wSubsystem == 0x10 && wMachine == 0x14c) {
                    const char* szEntry = pst->pbStrings + pextEntry->ibName;
                    if (*szEntry != '?') {
                        size_t cch = strlen(szEntry);
                        if (!(*szEntry == '_' && cch > 3 && strcmp(szEntry + cch - 2, "@4") == 0)) {
                            wchar_t* wsz = WszDupUtf8(szEntry);
                            Warning(NULL, 0xff6, wsz, 4);
                            HeapFree(Heap::hheap, 0, wsz);
                        }
                    }
                }
            } else {
                if ((wSubsystem == 2 || wSubsystem == 3) && wMachine == 0x14c) {
                    const char* szEntry = pst->pbStrings + pextEntry->ibName;
                    if (*szEntry != '?') {
                        size_t cch = strlen(szEntry);
                        if (!(*szEntry == '_' && cch > 4 && strcmp(szEntry + cch - 3, "@12") == 0)) {
                            wchar_t* wsz = WszDupUtf8(szEntry);
                            Warning(NULL, 0xff6, wsz, 0xc);
                            HeapFree(Heap::hheap, 0, wsz);
                        }
                    }
                }
                CheckManagedDllEntry(this);
            }
            CreateCOREntry(this);
        }
    }
    CON* pconSelfImp = NULL;
    LEXT* plextSelfImp = NULL;
    DefineSelfImports(&pconSelfImp, &plextSelfImp);
    if (fEncSyms && fINCR && !fIncrDbFile)
        DefineENCSymbols(&pconSelfImp, &plextSelfImp);
    if (g_fSawCORMeta) {
        if (clrType != 3 || (!fClrPure && !fClrIl))
            GenerateTransitions();
        if ((dwOpt & 0x4000000) != 0)
            SetAssemblyDebug(this);
        if (fAssembly) {
            PrepClrResources();
            ComBuildAssembly(this);
        }
    }
    if (CMetaError::m_cerror != 0)
        Fatal(NULL, 0x4e7);
    ReportUnusedDelayDlls();
    if (!fDriver && wSubsystem == 1)
        CheckForWin32Imports();
    unsigned long cUndefTokens = ComPrintUndefinedTokens(this);
    pst->PrintUndefinedExternals(false);
    if (cUndefTokens != 0 || (UndefinedSymbols != 0 && (dwUndefFlags & 1) == 0)
        || (pextEntry != NULL && (pextEntry->flags & 1) == 0))
        Fatal(OutFilename, 0x460, UndefinedSymbols);
    if (fMultipleDefinitions) {
        if ((dwUndefFlags & 2) == 0)
            Fatal(OutFilename, 0x491);
        if (fINCR)
            Warning(NULL, 0xfe7);
    }
    if (fMultipleDefinitions || UndefinedSymbols != 0)
        Warning(NULL, 0xff8);
    if (wMachine == 0x200)
        Ia64UpdateLinkTable(this);
    psecResource = PsecFindNoFlags(".rsrc");
    if (psecResource != NULL) {
        if (wSubsystem == 1)
            psecResource->flags |= 0x2000000;
        MoveToEndPSEC(psecResource, NULL);
    }
    ProcessMergeSwitches();
    SEC* psecStls = PsecFind(NULL, ".stls", 0, NULL);
    if (psecStls != NULL) {
        SEC* psecTls = PsecFind(NULL, ".tls", 0, NULL);
        if (psecTls != NULL) {
            if (psecStls->flags != psecTls->flags)
                Fatal(NULL, 0x4ea, L".stls", L".tls");
            if (psecStls->psecMerge == NULL) {
                GRP* pgrpTls = PgrpFind(psecTls, ".tls");
                if (pgrpTls != NULL) {
                    GRP* pgrpStls = psecStls->pgrpHead;
                    GRP* pgrpTlsNext = pgrpTls->pgrpNext;
                    pgrpTls->pgrpNext = pgrpStls;
                    GRP* pgrpLast = pgrpStls;
                    while (pgrpLast->pgrpNext != NULL) {
                        pgrpLast->psec = psecTls;
                        pgrpLast = pgrpLast->pgrpNext;
                    }
                    pgrpLast->psec = psecTls;
                    pgrpLast->pgrpNext = pgrpTlsNext;
                    psecStls->psecMerge = psecTls;
                    psecStls->pgrpHead = NULL;
                }
            }
        }
    }
    if (SectionNames.cnle != 0) {
        for (SEC* psec = psecFirst; psec != NULL; psec = psec->psecNext)
            ApplyCommandLineSectionAttributes(this, psec);
        UTF8_NAME_ENTRY* pnle = SectionNames.pnleFirst;
        for (unsigned int i = 0; i < SectionNames.cnle; i++, pnle = pnle->pnleNext) {
            if ((pnle->wFlags & 0x100) == 0) {
                wchar_t* pwchComma = wcschr(pnle->szW, L',');
                if (pwchComma != NULL)
                    *pwchComma = L'\0';
                Warning(NULL, 0xfc7, pnle->szW);
                if (pwchComma != NULL)
                    *pwchComma = L',';
            }
        }
    }
    ImportSemantics();
    m = wMachine;
    if (m == 0x1c0 || m == 0x1a6 || m == 0x1c2) {
        MergePsec(NULL, psecVsData, psecGpData);
        GRP* pgrp = PgrpFind(psecGpData, ".vsdata");
        if (pgrp != NULL)
            MoveToBeginningOfPSECsPGRP(pgrp);
    }
    if (wMachine != 0x200 && psecData != NULL && psecGpData->flags == psecData->flags) {
        MergePsec(NULL, psecGpData, psecData);
        m = wMachine;
        if (m == 0x1c0 || m == 0x1a6 || m == 0x1c2) {
            GRP* pgrp = PgrpFind(psecData, ".sdata");
            if (pgrp != NULL)
                MoveToBeginningOfPSECsPGRP(pgrp);
            pgrp = PgrpFind(psecData, ".vsdata");
            if (pgrp != NULL)
                MoveToBeginningOfPSECsPGRP(pgrp);
        }
    }
    if (psecXdata->flags == psecReadOnlyData->flags)
        MergePsec(NULL, psecXdata, psecReadOnlyData);
    if (wMachine == 0x1c2)
        ArmThunkRelocationsCount(this);
    SetDefaultDynamicBase(this);
    SetDefaultNXCompat(this);
    SetDefaultTSAware(this);
    InitializeBaseRelocations();
    if (fDriver)
        MarkNonPAGESections();
    SortDelayIdata();
    if (FMergeBssIntoData() && psecData != NULL && (psecData->flags | 0xc0) == (psecCommon->flags | 0xc0))
        AppendPsec(psecCommon, psecData);
    if (wMachine == 0x200) {
        SEC* psecSbss = PsecNew(NULL, ".sbss", 0);
        AppendPsec(psecSbss, psecGpData);
    }
    OptimizeIdata();
    if ((psecIdata5->flags & 0x10000000) != 0 && (int)psecIdata5->flags < 0) {
        wchar_t* wsz = WszDupUtf8(psecIdata5->szName);
        Warning(NULL, 0x108e, wsz);
        HeapFree(Heap::hheap, 0, wsz);
    }
    if (!fDriver && psecExport->flags == psecReadOnlyData->flags)
        AppendPsec(psecExport, psecReadOnlyData);
    OrderSemantics();
    if (fDebug == 0) {
        psecDebug->flags |= 0x800;
    } else if (fPdb) {
        CON* pcon = PconNew(NULL, pmodLinkerDef, ".rdata$debug", 0x40300040, 0);
        pconCvSignature = pcon;
        if (FBuildGraph()) {
            InitNodePcon(this, pcon, "<CV signature>", true);
            pcon = pconCvSignature;
        }
        pcon->cb = strlen(szPdbOutputNameUtf8) + 0x19;
    }
    psecDebug->cb = 0;
    if (fINCR)
        PconCreateJumpTable();
    unsigned long opt = dwOpt;
    if ((opt & 0x10) == 0) {
        if (!fWin98Opt || (opt & 1) != 0 || wMachine != 0x14c || (wSubsystem != 2 && wSubsystem != 3)
            || wSubsysMajor != 4 || wSubsysMinor > 0x5a || ((opt & 0x4000) == 0 && !FDefaultOptWin98())) {
            if (wSubsystem == 0xd)
                cbFileAlign = 0x10;
        } else {
            cbFileAlign = 0x1000;
        }
    }
    PLIST* pl = plistTce;
    while (pl != NULL) {
        PLIST* plNext = pl->plNext;
        if (FBuildGraph()) {
            void* pv = pl->pv;
            ORPHAN* porph = (ORPHAN*)PvAllocVirtHeap(NULL, sizeof(ORPHAN));
            porph->pNext = g_porphanHead;
            g_porphanHead = porph;
            porph->pv = pv;
            porph->kind = 2;
        }
        if (!fINCR)
            HeapFree(Heap::hheap, 0, pl);
        pl = plNext;
    }
    if (fOptRef || fIcf) {
        if (pextEntry != NULL)
            PentNew_TCE(pextEntry);
        if (pextComEntry != NULL)
            PentNew_TCE(pextComEntry);
        EXTERNAL* pext = pst->SearchExternSz("__tls_used");
        if (pext != NULL)
            PentNew_TCE(pext);
        pext = pst->SearchExternSz("__load_config_used");
        if (pext != NULL)
            PentNew_TCE(pext);
        CreateGraph_TCE(this);
    }
    SortLibMods();
    CreateCORPcons(this);
    if (fOptRef) {
        CTickCount tic(stdout, &ticCounter, L"  OptRef");
        if (g_fSawCORMeta) {
            ComInitTCE(this);
            tic.LapTime(L"  OptRef", NULL);
        }
        WalkGraphEntryPoints_TCE(pst);
        RemoveStaleRefs_TCE(this);
        tic.FinalTime();
        if ((dwVerbose & 2) != 0)
            Verbose_TCE(this);
    }
    if (fIcf) {
        CTickCount tic(stdout, &ticCounter, L"  OptIcf");
        ICFAnalysis();
        tic.FinalTime();
        if ((dwVerbose & 4) != 0)
            VerboseICF();
    }
    UpdateCORPcons();
    VerifyCOREntry(this);
    if (fOptRef || fIcf)
        Cleanup_TCE();
    UpdateSXdata(this);
    void* pvProdid;
    unsigned long cbProdid = CbBuildProdidBlock(&pvProdid);
    cbHdrProdid = cbDosStub + cbProdid;
    _tzset();
    if (!fReproducible) {
        __time64_t t;
        _time64(&t);
        ulTimeDate = (unsigned long)t;
    } else {
        ulTimeDate = 0xffffffff;
    }
    cSec += CsecNonEmpty();
    unsigned long cbHdr = (this->*CbHdr)(&cbHdrExtra);
    cbHeaders = ((cbHdr - 1) / cbFileAlign + 1) * cbFileAlign;
    if (fDll && (wCharacteristics & 0x20) == 0) {
        if ((dwOpt & 0x100) == 0) {
            wCharacteristics |= 0x20;
        } else {
            if ((wCharacteristics & 0x2000) != 0) {
                Warning(NULL, 0xfeb, L"LARGEADDRESSAWARE", L"DLL");
                wCharacteristics |= 0x20;
            }
            if (fDriver) {
                Warning(NULL, 0xfeb, L"LARGEADDRESSAWARE", L"DRIVER");
                wCharacteristics |= 0x20;
            }
        }
    }
    if (!fUserBase) {
        if ((wCharacteristics >> 0xd) & 1) {
            if (fDll) {
                ulBaseLo = 0x80000000;
                ulBaseHi = 1;
                goto BaseDone;
            }
            ulBaseLo = 0x10000000;
        } else if (wSubsystem == 9) {
            ulBaseLo = 0x10000;
        } else {
            if (fDll && (wCharacteristics & 0x20) != 0) {
                ulBaseLo = 0x40000000;
                ulBaseHi = 1;
                goto BaseDone;
            }
            ulBaseLo = 0x400000;
        }
        ulBaseHi = 0;
    }
BaseDone:
    if ((dwOpt & 0x8000000) != 0 && ((wCharacteristics >> 0xd) & 1) != 0)
        Fatal(NULL, 0x50f, L"ALLOWISOLATION", L"DLL", L"ALLOWISOLATION");
    unsigned long baseLo = ulBaseLo;
    long baseHi = ulBaseHi;
    if ((baseLo & 0xffff) != 0
        || !(!fDll ? ((baseHi == 0) || ((baseLo & 0x80000000) == 0x80000000 && baseHi == -1))
                   : (((((unsigned char*)this)[0x52] & 0x20) != 0) || ((baseLo & 0x80000000) == 0 && baseHi == 0)))) {
        Fatal(NULL, 0x4c8, baseLo, baseHi);
    }
    if (baseHi == 0 && baseLo < 0x400000 && wMachine == 0x14c && (wSubsystem == 3 || wSubsystem == 2) && wSubsysMajor < 5)
        Warning(NULL, 0x1000, baseLo, 0);
    if (!fDll) {
        if ((ulBaseLo & 0x80000000) != 0) {
            ulBaseHi = 0xffffffff;
        }
    }
    unsigned long rvaFirst = ((cbHeaders - 1U) / cbSecAlign + 1) * cbSecAlign;
    rvaFirstSec = rvaFirst;
    ulImageBaseHdr = ulBaseLo;
    OrderSections();
    if (wMachine == 0x1c2)
        ArmThunkCount(this);
    ppdata->bFixed = fFixed;
    ppdata->bDbg = (dwDbgFlags >> 1) & 1;
    ppdata->wMachine = wMachine;
    unsigned long rva = cbHeaders;
    unsigned long fo = rvaFirst;
    CalculatePtrs(&fo, &rva);
    if (wMachine != 0x200 && pextGp != NULL) {
        CalculateGpRange(this);
        if (wMachine == 0x1c0 || wMachine == 0x1a6 || wMachine == 0x1c2)
            pextGp->cbCommon = rvaGp;
        else
            pextGp->cbCommon = rvaGp + 0x8000;
        pextGp->rva = pextGp->cbCommon;
    }
    CheckCRTSection(".CRT");
    CheckCRTSection(".CRTMP");
    CheckCRTSection(".CRTMA");
    CheckCRTSection(".CRTVT");
    FileSeek(FileWriteHandle, 0, SEEK_SET);
    FileWrite(FileWriteHandle, NULL, 0);        // DOS header and stub
    FileWrite(FileWriteHandle, pvProdid, cbProdid);
    FileSeek(FileWriteHandle, cbHdrProdid, SEEK_SET);
    FileWrite(FileWriteHandle, NULL, 0);        // PE header
    HeapFree(Heap::hheap, 0, pvProdid);
    FileSeek(FileWriteHandle, 0, SEEK_SET);
    EmitSectionHeaders();
    if (wMachine == 0x200)
        CalcShortSection();
    unsigned char* pbZero = (unsigned char*)PvAllocZInl(cbFileAlign);
    if (fPdb && cFpo != 0) {
        pvFpo = Calloc(4, cFpo);
        FPOInit(cFpo);
    }
    ppdata->FInit();
    UpdateSEHSymbols(this);
    ticCounter.LapTime(L"Pass 1", NULL);
    Pass2(pconSelfImp, plextSelfImp);
    EmitRelocations();
    FreeArgumentList(&LibPaths);
    WriteDebugInfo();
    ZeroPadImageSections(this, pbZero);
    HeapFree(Heap::hheap, 0, pbZero);
    *(const wchar_t**)&szPhase = L"IMAGE::BuildImage.FinalPhase";
    bool fUndefLeft = true;
    if (UndefinedSymbols == 0 || (dwUndefFlags & 1) != 0) {
        wCharacteristics |= 2;
        fUndefLeft = false;
    }
    cbImage = rva;
    UpdateOptionalHeader();
    (this->*WriteHeader)(FileWriteHandle);
    if (wMachine == 0x200)
        Ia64EmitThunks(this);
    if (wMachine == 0x1c2)
        ArmEmitThunks(this);
    if (fUndefLeft)
        Fatal(OutFilename, 0x460, UndefinedSymbols);
    if (fChecksum)
        Checksum();
    FileClose(FileWriteHandle, true);
    if (g_fSawCORMeta && fAssembly)
        ComCloseAssembly();
    if (fPdb) {
        DBG_CommitPDB();
        DBG_ClosePDB(NULL);
    }
    ticCounter.LapTime(L"Pass 2", NULL);
    *(const wchar_t**)&szPhase = szPhaseSave;
    return 0;
}

// @ 0x0046b550 regs: ecx=scType
unsigned short __stdcall WExtraFromScType(unsigned char bFlags, unsigned short scType)
{
    switch ((unsigned char)scType) {
    case 2:
    case 3:
    case 0x69:
        if ((bFlags & 0x30) == 0x20)
            return 0x8000;
        break;
    case 6:
        return 0x4000;
    }
    return 0;
}

// @ 0x0046b600
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long ulA, unsigned long ulB)
{
    if (pfixpagHead == NULL)
        cxfixupCur = 0x155;
    if (cxfixupCur == 0x155) {
        FIXPAG* pfixpag = (FIXPAG*)PvAllocInl(0x1000);
        pfixpag->pfixpagNext = NULL;
        FIXPAG* pfixpagHeadNew = pfixpag;
        if (pfixpagHead != NULL) {
            cfixpag++;
            pfixpagCur->pfixpagNext = pfixpag;
            pfixpagHeadNew = pfixpagHead;
        }
        pfixpagHead = pfixpagHeadNew;
        cxfixupCur = 0;
        pfixpagCur = pfixpag;
    }
    FIXUP* pfixup = &pfixpagCur->rgfixup[cxfixupCur];
    pfixup->wType = wType;
    pfixup->wExtra = wExtra;
    pfixup->ulA = ulA;
    pfixup->ulB = ulB;
    cxfixupCur++;
}

// @ 0x0046b6b0
void __stdcall CheckForReproDir(void)
{
    wchar_t szFull[260];
    wchar_t szDot[262];
    wchar_t* szName = NULL;
    if (szReproDir == NULL) {
        _wdupenv_s((wchar_t**)&szReproDir, NULL, L"LINK_REPRO");
    } else {
        _wputenv_s(L"LINK_REPRO", szReproDir);
        g_fClearLinkRepro = true;
    }
    if (szReproDir == NULL)
        return;
    _wfullpath(szFull, szReproDir, 260);
    _wfullpath(szDot, L".", 260);
    if (lstrcmpiW(szFull, szDot) == 0) {
        Warning(NULL, 0xfce, szReproDir);
        szReproDir = NULL;
        return;
    }
    PostNote(NULL, 0x1792, szReproDir);
    _wdupenv_s(&szName, NULL, L"LINK_REPRO_NAME");
    const wchar_t* szSrc = (szName != NULL) ? szName : L"\\link.rsp";
    wcscat(szFull, szSrc);
    free(szName);
    szName = NULL;
    pfileReproResponse = _wfsopen(szFull, L"wb", _SH_DENYWR);
    if (pfileReproResponse == NULL)
        Fatal(NULL, 0x478, szFull);
    fwrite(L"\xfeff", 2, 1, pfileReproResponse);
}

// @ 0x0046b870 regs: ecx edx
void __stdcall CopyFileToReproDir(const unsigned short* szFile, const unsigned short* szPrefix, const unsigned short* szSuffix,
                                  const unsigned short* szOpt, bool fVerbose)
{
    wchar_t szPath[270];
    wchar_t szName[266];
    wchar_t szExt[256];
    wchar_t szFull[260];
    size_t cchEnv = 0;
    static bool fHaveReproName;
    _wgetenv_s(&cchEnv, NULL, 0, L"LINK_REPRO_NAME");
    fHaveReproName = (cchEnv != 0);
    _wsplitpath_s(szFile, NULL, 0, NULL, 0, szName, 266, szExt, 256);
    size_t cchName = wcslen(szName);
    unsigned int iDup = 1;
    _wfullpath(szFull, szFile, 260);
    ARGUMENT_LIST* parg = PargFindSz(szFull, &ReproFiles);
    if (parg == NULL) {
        for (;;) {
            wcscpy(szPath, szReproDir);
            wcscat(szPath, L"\\");
            wcscat(szPath, szName);
            wcscat(szPath, szExt);
            HANDLE h = CreateFileW(szPath, 0, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                CloseHandle(h);
                BOOL fCopied = CopyFileW(szFile, szPath, FALSE);
                const wchar_t* szTo = (fVerbose && fCopied && iDup >= 2) ? szPath : L"";
                const wchar_t* szToLabel = (fVerbose && fCopied && iDup >= 2) ? L" to: " : L"";
                StdOutPrintf(L"Copying: %s%s%s%s\n", szFile, fCopied ? L"" : L" - FAILED", szToLabel, szTo);
                if (!fCopied) {
                    DeleteFileW(szPath);
                } else {
                    wchar_t* szCopy = SzDup(szFull);
                    AddArgumentToList(NULL, &ReproFiles, szCopy, SzDup(szPath));
                }
                break;
            }
            if (fHaveReproName)
                goto Flush;
            iDup++;
            swprintf_s(szName + cchName, 266 - cchName, L".%u", iDup);
        }
Flush:
        if (!fStdOutConsole)
            fflush(pfileStdOut);
    } else {
        _wsplitpath_s(parg->szTarget, NULL, 0, NULL, 0, szName, 266, szExt, 256);
    }
    if (szPrefix != NULL) {
        fwprintf(pfileReproResponse, L"\"%s", szPrefix);
        if (szSuffix != NULL)
            fwprintf(pfileReproResponse, L"%s=", szSuffix);
        fwprintf(pfileReproResponse, L".\\%s%s", szName, szExt);
        if (szOpt != NULL)
            fwprintf(pfileReproResponse, L",%s", szOpt);
        fwprintf(pfileReproResponse, L"\"\r\n");
    }
}

// @ 0x0046bc00
void __stdcall CloseReproDir(void)
{
    if (pfileReproResponse != NULL)
        fclose(pfileReproResponse);
    szReproDir = NULL;
}

// @ 0x0046bc20
void __cdecl NotePdbUsed(void* pv, const unsigned short* szPdb, int fA, int fB)
{
    if (fB == 0)
        CopyFileToReproDir(szPdb, NULL, (const unsigned short*)1, NULL, false);
}
