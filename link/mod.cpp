// mod.obj (link.exe 0x47f020-0x480df0): MOD, one input module (object file or archive member): its COFF object,
// error reporting with the module's name, and pass 2 (contributions, symbols, line numbers, CodeView) for it.
// Compiled /EHsc: the COMRefPtr locals have unwind tables. First draft, status: mod.md.
#include "link.h"
#include <objbase.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct MOD; struct CON; struct GRP; struct SEC; struct LIB; struct EXTERNAL; struct LPEXT;
class IMAGE;
struct ICOFFSymRW; struct ICOFFSymTabRW; struct ICOFFSymRO; struct ICOFFSymTabRO; struct ICOFFName;
struct IEnumCOFFSymRO; struct IEnumCOFFSymRW; struct IEnumContrib; struct IObjectContrib; struct ILinkDataRO;
struct ICOFFObj; struct IObjFile2;

enum CLRIMAGE_TYPE { CLRIMAGE_NONE = 0, CLRIMAGE_MIXED = 1, CLRIMAGE_PURE = 2, CLRIMAGE_SAFE = 3 };  // [I] values 1..3 as returned
enum CV_DISCARDED_e { CV_DISCARDED_NONE = 0, CV_DISCARDED_COMDAT = 1, CV_DISCARDED_OPTREF = 2 };    // [C 0x4807a5, 0x4807c9]
enum MSGTYPE { MSGTYPE_FATAL = 0, MSGTYPE_ERROR = 1, MSGTYPE_WARNING = 2, MSGTYPE_NOTE = 4 };      // [I] errmsg.obj DisplayMessage

// COM interfaces of the object-file layer, by vtable slot (the names of the methods are guesses: [I]); __stdcall.
struct IUnknownBase {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;     // 0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                   // 0x04
    virtual unsigned long __stdcall Release(void) = 0;                  // 0x08
};

template<class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(NULL) {}
    ~COMRefPtr() { if (p != NULL) p->Release(); }
    T** operator&() { return &p; }
    COMRefPtr& operator=(const COMRefPtr& o)            // AddRef the new one, Release the old one
    {
        if (o.p != NULL) o.p->AddRef();
        if (p != NULL) p->Release();
        p = o.p;
        return *this;
    }
};

struct IObjFile2 : IUnknownBase { };
struct ILinkDataRO : IUnknownBase { };
struct ICOFFName : IUnknownBase {
    virtual long __stdcall GetName(const char** psz, unsigned long* pcch) = 0;      // 0x0c
};
struct ICOFFSymRO : IUnknownBase {
    virtual long __stdcall s3(void) = 0;
    virtual long __stdcall GetIsec(long* pisec) = 0;                    // 0x10 -1: absolute
    virtual long __stdcall s5(void) = 0;
    virtual long __stdcall GetStorageClass(unsigned char* pcls) = 0;    // 0x18
    virtual long __stdcall s7(void) = 0;
    virtual long __stdcall GetNameObj(ICOFFName** ppname) = 0;          // 0x20
    virtual long __stdcall s9(void) = 0;
    virtual long __stdcall s10(void) = 0;
    virtual long __stdcall GetValue(unsigned long* pul) = 0;            // 0x2c
};
struct ICOFFSymRW : IUnknownBase {
    virtual long __stdcall GetNumAux(unsigned char* pc) = 0;            // 0x0c
};
struct IEnumCOFFSymRO : IUnknownBase {
    virtual long __stdcall Next(unsigned long c, ICOFFSymRO** pp, unsigned long* pcFetched) = 0;    // 0x0c
};
struct IEnumCOFFSymRW : IUnknownBase {
    virtual long __stdcall Next(unsigned long c, ICOFFSymRW** pp, unsigned long* pcFetched) = 0;    // 0x0c
};
struct ICOFFSymTabRO : IUnknownBase {
    virtual long __stdcall s3(void) = 0;
    virtual long __stdcall s4(void) = 0;
    virtual long __stdcall s5(void) = 0;
    virtual long __stdcall s6(void) = 0;
    virtual long __stdcall EnumSyms(IEnumCOFFSymRO** ppenum) = 0;       // 0x1c
};
struct ICOFFSymTabRW : IUnknownBase {
    virtual long __stdcall s3(void) = 0;
    virtual long __stdcall s4(void) = 0;
    virtual long __stdcall s5(void) = 0;
    virtual long __stdcall s6(void) = 0;
    virtual long __stdcall EnumSyms(IEnumCOFFSymRW** ppenum) = 0;       // 0x1c
};
struct IObjectContrib : IUnknownBase {      // one contribution (section) of the object
    virtual long __stdcall GetCb(unsigned long* pcb) = 0;               // 0x0c
    virtual long __stdcall GetFlags(unsigned long* pfl) = 0;            // 0x10 section characteristics
    virtual long __stdcall GetAlign(unsigned long* pul) = 0;            // 0x14 (-> CON::dwSecB)
    virtual long __stdcall GetSecHdrA(unsigned long* pul) = 0;          // 0x18 (-> CON::dwSecA)
    virtual long __stdcall s7(void) = 0;
    virtual long __stdcall ReadRawData(void* pb, unsigned long cb, unsigned long* pcbRead) = 0;     // 0x20
    virtual long __stdcall GetRawData(ILinkDataRO** ppdata) = 0;        // 0x24
    virtual long __stdcall s10(void) = 0;
    virtual long __stdcall s11(void) = 0;
    virtual long __stdcall s12(void) = 0;
    virtual long __stdcall s13(void) = 0;
    virtual long __stdcall GetCILInfo(unsigned __int64* pq) = 0;        // 0x3c nonzero: a deferred CIL contribution
};
struct IEnumContrib : IUnknownBase {
    virtual long __stdcall Next(unsigned long c, IObjectContrib** pp, unsigned long* pcFetched) = 0;    // 0x0c
    virtual long __stdcall s4(void) = 0;
    virtual long __stdcall Reset(void) = 0;                             // 0x14
};
struct ICOFFObj : IUnknownBase {            // the COFF view of the object file (QueryInterface a9470bb0-911f-11d1-a712-0060083e8c78)
    virtual long __stdcall s3(void) = 0;
    virtual long __stdcall GetContribCount(unsigned long* pc) = 0;      // 0x10
    virtual long __stdcall Release2(int f) = 0;                         // 0x14 (FContainCode calls it with 0 before returning)
    virtual long __stdcall s6(void) = 0;
    virtual long __stdcall GetSymbolCount(unsigned long* pc) = 0;       // 0x1c
    virtual long __stdcall s8(void) = 0;
    virtual long __stdcall EnumContribs(IEnumContrib** ppenum) = 0;     // 0x24
    virtual long __stdcall GetContribByIsec(unsigned long isec, IObjectContrib** ppcontrib) = 0;    // 0x28
    virtual long __stdcall GetFlags(unsigned long* pfl) = 0;            // 0x2c 0: no flags; MOD::fImport
    virtual long __stdcall s12(void) = 0;
    virtual long __stdcall GetSymTabRO(ICOFFSymTabRO** pp) = 0;         // 0x34
    virtual long __stdcall GetSymTabRW(ICOFFSymTabRW** pp) = 0;         // 0x38
};
extern "C" const GUID __GUID_a9470bb0_911f_11d1_a712_0060083e8c78;      // 0x4055e4

struct SEC {
    char pad00[0x10];
    unsigned short isec;        // 0x10 [C 0x47f161]
    char pad12[2];
    unsigned long rva;          // 0x14 [C 0x47f15d]
    char pad18[0x2c - 0x18];
    unsigned long flags;        // 0x2c [C 0x480856] bit 0xb: skipped
    char pad30[4];
};
struct GRP {
    char pad00[8];
    SEC* psec;                  // 0x08 [C 0x47f109]
    char pad0c[0x44 - 0xc];
};
struct CON {                    // a contribution (0x40 bytes)
    unsigned long rva;          // 0x00 [C 0x47f15b]
    unsigned long flags;        // 0x04 [C 0x47f0c1] 0x4000 line numbers, bit 0xb discarded, 0x2000 kept by OPT:REF
    unsigned long cb;           // 0x08 [C 0x47f0fe]
    unsigned long ibFile;       // 0x0c
    MOD* pmod;                  // 0x10 [C 0x47ff83]
    GRP* pgrp;                  // 0x14 [C 0x47f106]
    char pad18[4];
    unsigned long cbPad;        // 0x1c [C 0x47f101]
    unsigned long dwSecA;       // 0x20 [C 0x480c44] filled by MOD::ReadImageSecHdrInfo
    unsigned long dwSecB;       // 0x24 [C 0x480c58]
    unsigned long ulCrcA;       // 0x28 [C 0x47f158] DBG_AddSecContribMod argument
    unsigned long ulCrcB;       // 0x2c [C 0x47f168]
    char pad30[0x3c - 0x30];
    CON* pconChain;             // 0x3c [C 0x47fe19]
    void __cdecl Fatal(unsigned int, ...) const;                                                    // 0x4292b0
    void Pass2ReadWriteRawData(IMAGE*, IObjectContrib*, COMRefPtr<ICOFFSymTabRW>&, const unsigned long*, bool*);   // 0x429440
};
struct EXTERNAL {
    unsigned long flags;        // 0x00 [C 0x47fde9] bit 1: common
    char pad04[0x0c];
    CON* pcon;                  // 0x10 [C 0x47fde2]
    char pad14[0x30 - 0x14];
};
struct EXTERNAL_LIST {          // list of the module's common symbols (MOD::pextlCommon)
    EXTERNAL* pext;             // 0x00
    EXTERNAL_LIST* pnext;       // 0x04
};
struct LPEXT { unsigned short cMax; unsigned short iCur; unsigned long cext; unsigned long* pchunk; };  // [C 0x47fdab] 12 bytes
struct LIB {
    const wchar_t* szName;      // 0x00 [C 0x480d05]
    char pad04[0x30 - 4];
    unsigned long flags;        // 0x30 [C 0x480ce4] bit 4: pseudo library of object files
    char pad34[0x50 - 0x34];
};

class IMAGE {
public:
    char pad000[0x14f];
    bool fCil;                  // 0x14f [C 0x4807ca]
    char pad150[0x162 - 0x150];
    bool fOptRef;               // 0x162 [C 0x4807b0]
    char pad163[0x188 - 0x163];
    unsigned long fDebug;       // 0x188 [C 0x480a13] bit 0: debug info
    char pad18c[0x36c - 0x18c];
    unsigned long cMods;        // 0x36c [C 0x47fd75]
    char pad370[0x3d0 - 0x370];
    LHEAPV* plheapvMod;         // 0x3d0 [C 0x47fe49] MOD and LIB records
    LHEAPV* plheapvCon;         // 0x3d4 [C 0x47fcfd] CON arrays
    bool FBuildGraph(void) const;       // 0x412360
};

struct MOD {
    LTCG_ROOTS;
    char pad00[8];
    const wchar_t* szName;      // 0x08 [C 0x47fe88]
    char pad0c[4];
    unsigned long type;         // 0x10 [C 0x47fecf] 1,5: object; 2,4: ... (selects the CLR flags word)
    char pad14[0x28 - 0x14];
    unsigned char fClr28;       // 0x28 [C 0x47fee1] CLR flags byte for type 1,5
    char pad29[0x34 - 0x29];
    unsigned long ulClr34;      // 0x34 [C 0x47fee6] CLR flags for type 2,4 (bit 0)
    char pad38[0x4c - 0x38];
    unsigned long iMod;         // 0x4c [C 0x47fd7c] pimage->cMods at creation
    unsigned long f50;          // 0x50 [C 0x47fd9d]
    unsigned long f54;          // 0x54 [C 0x47fda0]
    char pad58[0x60 - 0x58];
    unsigned long ibMember;     // 0x60 [C 0x47fd9a] private Init's stack argument
    unsigned long csym;         // 0x64 [C 0x47fc79] symbols in the object
    char pad68[4];
    long f6c;                   // 0x6c [C 0x4804d5] -1 during pass 2
    char pad70[4];
    unsigned long ulMachineFlags;   // 0x74 [C 0x47fd70]
    unsigned long ulClr78;      // 0x78 [C 0x47f8a0] CLR flags once the object is open (fCached)
    EXTERNAL_LIST* pextlCommon; // 0x7c [C 0x47fdd2]
    char pad80[0x94 - 0x80];
    void* rgci;                 // 0x94 [C 0x47fd30] 20 bytes per contribution
    LIB* plib;                  // 0x98 [C 0x480ce4]
    CON* rgcon;                 // 0x9c [C 0x47f075]
    char pada0[4];
    LPEXT* plpext;              // 0xa4 [C 0x47fdbc]
    char pada8[4];
    unsigned short flags;       // 0xac [C 0x47f1dc] 0x40: the CIL module, bit 0xb: no name, 1/2: pass 2 pending, 4, 0x10
    char padae[2];
    unsigned char fb0;          // 0xb0 [C 0x47fda3]
    bool fImportObj;            // 0xb1 [C 0x47fcd6]
    bool fContainCode;          // 0xb2 [C 0x47f471]
    char padb3;
    bool fb4;                   // 0xb4 [C 0x480832] emit discarded symbols
    char padb5[3];
    ICOFFObj* pobj;             // 0xb8 [C 0x47fc36] IObjFile2 until GetCOFFObj
    unsigned long ccon;         // 0xbc [C 0x47fc9e]
    bool fCached;               // 0xc0 [C 0x47f465] GetCOFFObj has run: the answers are cached in the fields
    char padc1[7];

    void Close(bool f);                                                                 // 0x4123d0
    void AddSecContribs(bool fOptRef, COMRefPtr<IEnumContrib>& penum);                  // 0x47f020
    void __cdecl Error(unsigned int msg, ...) const;                                    // 0x47f1c0
    void __cdecl Fatal(unsigned int msg, ...) const;                                    // 0x47f230
    void __cdecl PostNote(unsigned int msg, ...) const;                                 // 0x47f2c0
    void __cdecl Warning(unsigned int msg, ...) const;                                  // 0x47f3d0
    bool FContainCode(void) const;                                                      // 0x47f440
    bool FGetRawDataForIsec(unsigned long isec, COMRefPtr<ILinkDataRO>& pdata);         // 0x47f650
    bool FImport(void) const;                                                           // 0x47f780
    CLRIMAGE_TYPE GetCLRType(void) const;                                               // 0x47f870
    void GetCOFFObj(IMAGE* pimage);                                                     // 0x47fc10
    void Pass2InitCommon(bool fOptRef);                                                 // 0x47fdd0
    void Init(IMAGE* pimage, unsigned long ibMember, IObjFile2* pobj, bool fCil, unsigned long ulMachine);   // 0x47fe20
    void EmitDiscardedSymbols(IObjectContrib* pcontrib, CON* pcon, CV_DISCARDED_e cvd); // 0x47ff30
    void Pass2(IMAGE* pimage, bool fAll);                                               // 0x4803e0
    void Pass2Worker(IMAGE* pimage);                                                    // 0x480ac0
    void ReadImageSecHdrInfo(IEnumContrib** ppenum);                                    // 0x480ba0
    unsigned short* SzComName(unsigned short* rgwch, unsigned int cch) const;           // 0x480cd0
private:
    void Init(IMAGE* pimage, unsigned long ibMember, IObjFile2* pobj, unsigned long ulMachine);   // 0x47fd60
};

struct LinkerInputFileInfo {
    char pad00[0x28];
    unsigned long flags;        // 0x28 [C 0x480df0]
    CLRIMAGE_TYPE GetCLRImageType(void) const;                                          // 0x480df0
};

extern bool g_fVerbose;                                 // 0x4a620f
extern unsigned short szCombinedFilenames[0x209];       // 0x4a5a78 (the PDB types it unsigned short*; arrays mangle alike)
extern GRP* pgrpCvTypes;                                // 0x4a5eb0
extern GRP* pgrpCvSymbols;                              // 0x4a5eb4
extern GRP* pgrpCvPTypes;                               // 0x4a5eb8
extern SEC* psecDebug;                                  // 0x4a5eec
extern MOD* g_pmodCIL;                                  // 0x4a5f00
extern const wchar_t* const ToolName;                   // 0x4a5f14
static LHEAPV* plheapvRgci;                             // 0x4b2b44 (no public symbol: a module-level static somewhere)

void __stdcall DisplayMessage(const wchar_t* szFile, unsigned int line, MSGTYPE type, unsigned int msg, char* pargs);   // 0x44d750 regs: eax,ecx,ebx
void __stdcall DisplayFatal(const wchar_t* szFile, unsigned int line, MSGTYPE type, bool f, unsigned int msg, char* pargs);   // 0x44d8a0
void __stdcall DisplayWarning(const wchar_t* szFile, unsigned int line, unsigned int msg, char* pargs);                // 0x44db70
const wchar_t* __stdcall GetErrorFormatString(unsigned int msg);                        // 0x44d5a0
void __stdcall PrintLogo(void);                                                         // 0x492ab0
void __stdcall AddCILDeferredPCON(CON* pcon, unsigned __int64 q);                       // 0x477970
void __stdcall DBG_AddSecContribMod(unsigned short isec, unsigned long off, unsigned long cb, unsigned long fl, unsigned long a, unsigned long b);   // 0x4340d0
void __stdcall DBG_AddSymbolsMod(void* pv, unsigned long ul, CON* pcon);                // 0x433de0
void __stdcall DBG_OpenMod(MOD* pmod, IMAGE* pimage);                                   // 0x4337e0
void __stdcall DBG_CloseMod(MOD* pmod, IMAGE* pimage);                                  // 0x433ae0
void __stdcall EmitCILDebugInfo(IMAGE* pimage);                                         // 0x477c50
void __stdcall Pass2InitUninitDataPcon(CON* pcon);                                      // 0x475660
void __stdcall Pass2PSYM(IMAGE* pimage, MOD* pmod, ICOFFSymRW* psym, unsigned long* pul, bool f);   // 0x475490
void __stdcall Pass2ReadWriteLineNumbersPCON(IMAGE* pimage, IObjectContrib* pcontrib, CON* pcon);    // 0x475790
void __stdcall FreePv(void* pv);                                                        // 0x412260

// ---------------------------------------------------------------------------------------------------------

// @ 0x0047f020
void MOD::AddSecContribs(bool fOptRef, COMRefPtr<IEnumContrib>& penum)
{
    if (ccon != 0)
        penum.p->Reset();
    for (unsigned long icon = 0; icon < ccon; ) {
        CON* pcon = &rgcon[icon++];
        COMRefPtr<IObjectContrib> pcontrib;
        unsigned long cFetched;
        if (penum.p->Next(1, &pcontrib, &cFetched) < 0 || pcontrib.p == NULL)
            Fatal(0x4d4);
        if (pcon != NULL && (pcon->flags & 0x4000))
            continue;
        unsigned long fl = pcon->flags;
        if ((fl >> 0xb) & 1)
            continue;
        unsigned long cb = pcon->cb - pcon->cbPad;
        if (cb == 0)
            continue;
        SEC* psec = pcon->pgrp->psec;
        if (psec == psecDebug)
            continue;
        if (fOptRef && !(fl & 0x2000))
            continue;
        if (this == g_pmodCIL) {
            unsigned __int64 q;
            if (pcontrib.p->GetCILInfo(&q) < 0)
                pcon->Fatal(1000);
            if (q != 0)
                AddCILDeferredPCON(pcon, q);
        } else {
            DBG_AddSecContribMod(psec->isec, pcon->rva - psec->rva, cb, fl, pcon->ulCrcA, pcon->ulCrcB);
        }
    }
}

// @ 0x0047f1c0
void __cdecl MOD::Error(unsigned int msg, ...) const
{
    wchar_t rgwch[0x209];
    const wchar_t* szFile = NULL;
    if (this != NULL && !((flags >> 0xb) & 1))
        szFile = SzComName(rgwch, 0x209);
    va_list ap;
    va_start(ap, msg);
    DisplayMessage(szFile, 0, MSGTYPE_ERROR, msg, (char*)ap);
}

// @ 0x0047f230
void __cdecl MOD::Fatal(unsigned int msg, ...) const
{
    wchar_t rgwch[0x209];
    if (msg == LNK_INTERNALERR) {
        const wchar_t* szFile = NULL;
        if (this != NULL && !((flags >> 0xb) & 1))
            szFile = SzComName(rgwch, 0x209);
        ::Fatal(szFile, LNK_INTERNALERR, _ReturnAddress());
    }
    const wchar_t* szFile = NULL;
    if (this != NULL && !((flags >> 0xb) & 1))
        szFile = SzComName(rgwch, 0x209);
    va_list ap;
    va_start(ap, msg);
    DisplayFatal(szFile, 0, MSGTYPE_FATAL, true, msg, (char*)ap);
}

// @ 0x0047f2c0
void __cdecl MOD::PostNote(unsigned int msg, ...) const
{
    wchar_t rgwch[0x209];
    const wchar_t* szFile = NULL;
    if (this != NULL && !((flags >> 0xb) & 1))
        szFile = SzComName(rgwch, 0x209);
    PrintLogo();
    fflush(NULL);
    if (szFile == NULL)
        szFile = ToolName;
    StdOutPrintf(L"%s :", szFile);
    const wchar_t* szFmt = GetErrorFormatString(msg);
    va_list ap;
    va_start(ap, msg);
    if (szFmt != NULL) {
        if (!fStdOutConsole)
            vfwprintf(pfileStdOut, szFmt, ap);
        else
            _vcwprintf(szFmt, ap);
    }
    if (!fStdOutConsole)
        fputwc(L'\n', pfileStdOut);
    else
        _putwch(L'\n');
    if (!fStdOutConsole)
        fflush(pfileStdOut);
}

// @ 0x0047f3d0
void __cdecl MOD::Warning(unsigned int msg, ...) const
{
    wchar_t rgwch[0x209];
    const wchar_t* szFile = NULL;
    if (this != NULL && !((flags >> 0xb) & 1))
        szFile = SzComName(rgwch, 0x209);
    va_list ap;
    va_start(ap, msg);
    DisplayWarning(szFile, 0, msg, (char*)ap);
}

// @ 0x0047f440
bool MOD::FContainCode(void) const
{
    if (fCached)
        return fContainCode;
    if (flags & 0x40)
        return true;
    COMRefPtr<ICOFFObj> pcoff;
    if (pobj->QueryInterface(__GUID_a9470bb0_911f_11d1_a712_0060083e8c78, (void**)&pcoff) < 0)
        Fatal(0x4d1);
    COMRefPtr<IEnumContrib> penum;
    if (pcoff.p->EnumContribs(&penum) < 0)
        Fatal(0x4d4);
    COMRefPtr<IObjectContrib> pcontrib;
    for (;;) {
        if (pcontrib.p != NULL) {
            pcontrib.p->Release();
            pcontrib.p = NULL;
        }
        unsigned long cFetched;
        if (penum.p->Next(1, &pcontrib, &cFetched) != 0) {
            pcoff.p->Release2(0);
            return false;
        }
        unsigned long cb, fl;
        if (pcontrib.p->GetCb(&cb) < 0 || pcontrib.p->GetFlags(&fl) < 0)
            Fatal(0x4d4);
        if ((fl & 0x20000000) && cb > 0) {      // IMAGE_SCN_MEM_EXECUTE
            pcoff.p->Release2(0);
            return true;
        }
    }
}

// @ 0x0047f650
bool MOD::FGetRawDataForIsec(unsigned long isec, COMRefPtr<ILinkDataRO>& pdata)
{
    COMRefPtr<IObjectContrib> pcontrib;
    if (pobj->GetContribByIsec(isec, &pcontrib) < 0 || pcontrib.p == NULL)
        Fatal(0x4d4);
    COMRefPtr<ILinkDataRO> pnew;
    if (pcontrib.p->GetRawData(&pnew) < 0)
        return false;
    pdata = pnew;
    return true;
}

// @ 0x0047f780
bool MOD::FImport(void) const
{
    if (fCached)
        return fImportObj;
    if (flags & 0x40)
        return false;
    COMRefPtr<ICOFFObj> pcoff;
    if (pobj->QueryInterface(__GUID_a9470bb0_911f_11d1_a712_0060083e8c78, (void**)&pcoff) < 0)
        Fatal(0x4d1);
    unsigned long fl;
    if (pcoff.p->GetFlags(&fl) < 0)
        Fatal(0x470);
    return fl != 0;
}

// @ 0x0047f870
CLRIMAGE_TYPE MOD::GetCLRType(void) const
{
    unsigned long ulClr;
    if (fCached) {
        ulClr = ulClr78;
    } else {
        if (type != 4 && type != 2) {
            // the object's "@feat.00" absolute symbol holds the CLR flags
            COMRefPtr<ICOFFObj> pcoff;
            if (pobj->QueryInterface(__GUID_a9470bb0_911f_11d1_a712_0060083e8c78, (void**)&pcoff) < 0)
                Fatal(0x4d1);
            COMRefPtr<ICOFFSymTabRO> psymtab;
            if (pcoff.p->GetSymTabRO(&psymtab) < 0)
                Fatal(0x4d3);
            COMRefPtr<IEnumCOFFSymRO> penum;
            if (psymtab.p->EnumSyms(&penum) < 0)
                Fatal(0x4d3);
            COMRefPtr<ICOFFSymRO> psym;
            for (;;) {
                if (psym.p != NULL) {
                    psym.p->Release();
                    psym.p = NULL;
                }
                unsigned long cFetched;
                if (penum.p->Next(1, &psym, &cFetched) < 0 || psym.p == NULL)
                    return CLRIMAGE_MIXED;
                long isec;
                unsigned char cls;
                if (psym.p->GetIsec(&isec) < 0 || psym.p->GetStorageClass(&cls) < 0)
                    Fatal(0x4d3);
                if (isec != -1 || cls != 3)
                    continue;
                COMRefPtr<ICOFFName> pname;
                const char* szName;
                unsigned long cch;
                if (psym.p->GetNameObj(&pname) < 0 || pname.p->GetName(&szName, &cch) < 0)
                    Fatal(0x4d3);
                if (memcmp(szName, "@feat.00", 9) != 0)
                    continue;
                unsigned long ulFeat;
                if (psym.p->GetValue(&ulFeat) < 0)
                    Fatal(0x4d3);
                if (ulFeat & 4)
                    return CLRIMAGE_SAFE;
                if (ulFeat & 2)
                    return CLRIMAGE_PURE;
                return CLRIMAGE_MIXED;
            }
        }
        ulClr = ulClr34;
    }
    if (ulClr & 4)
        return CLRIMAGE_SAFE;
    return (CLRIMAGE_TYPE)(((ulClr & 2) != 0) + 1);
}

// @ 0x0047fc10
void MOD::GetCOFFObj(IMAGE* pimage)
{
    if (fCached)
        return;
    if (flags & 0x40)
        return;
    fCached = true;
    ICOFFObj* pcoff;
    if (pobj->QueryInterface(__GUID_a9470bb0_911f_11d1_a712_0060083e8c78, (void**)&pcoff) < 0 || pcoff == NULL)
        ::Fatal(szName, 0x4d1);
    pobj->Release();
    pobj = pcoff;
    unsigned long fl;
    if (pobj->GetSymbolCount(&csym) < 0 || pobj->GetContribCount(&ccon) < 0 || pobj->GetFlags(&fl) < 0)
        ::Fatal(szName, LNK_INTERNALERR, _ReturnAddress());
    fImportObj = fl != 0;
    void* pv;
    if (fINCR)
        pv = ccon != 0 ? Calloc(1, ccon * sizeof(CON)) : NULL;
    else
        pv = ccon != 0 ? PvAllocVirtHeap(&pimage->plheapvCon, ccon * sizeof(CON)) : NULL;
    rgcon = (CON*)pv;
    if (pimage->FBuildGraph())
        rgci = PvAllocVirtHeap(&plheapvRgci, ccon * 20);
}

// @ 0x0047fd60
void MOD::Init(IMAGE* pimage, unsigned long ibMember, IObjFile2* pobjfile, unsigned long ulMachine)
{
    pobj = (ICOFFObj*)pobjfile;
    ulMachineFlags = ulMachine;
    if (!fIncrDbFile)
        iMod = ++pimage->cMods;
    else
        iMod = 0;
    fCached = false;
    this->ibMember = ibMember;
    f50 = 0;
    f54 = 0;
    fb0 = 0;
    if (fINCR) {
        LPEXT* plpextNew = (LPEXT*)Malloc(sizeof(LPEXT));
        plpextNew->cMax = 0;
        plpextNew->iCur = 0;
        plpextNew->cext = 0;
        plpextNew->pchunk = NULL;
        plpext = plpextNew;
        plpextNew->cMax = 8;
    }
}

// @ 0x0047fdd0
void MOD::Pass2InitCommon(bool fOptRef)
{
    for (EXTERNAL_LIST* pl = pextlCommon; pl != NULL; pl = pl->pnext) {
        CON* pcon = pl->pext->pcon;
        while (pcon != NULL && (pcon->flags & 0x4000))
            pcon = pcon->pconChain;
        if (!((pl->pext->flags >> 1) & 1))
            return;
        if (!fOptRef || (pcon->flags & 0x2000))
            Pass2InitUninitDataPcon(pcon);
    }
}

// @ 0x0047fe20
void MOD::Init(IMAGE* pimage, unsigned long ibMember, IObjFile2* pobjfile, bool fCil, unsigned long ulMachine)
{
    if (fCil) {
        flags |= 0x40;
        if (g_pmodCIL == NULL) {
            g_pmodCIL = (MOD*)PvAllocVirtHeap(&pimage->plheapvMod, sizeof(MOD));
            g_pmodCIL->plib = (LIB*)PvAllocVirtHeap(&pimage->plheapvMod, sizeof(LIB));
            g_pmodCIL->szName = Strdup(L" CIL module");
            g_pmodCIL->plib->szName = Strdup(L" CIL library");
            g_pmodCIL->pobj = (ICOFFObj*)pobjfile;
            g_pmodCIL->f50 = 0;
            g_pmodCIL->type = 5;
            g_pmodCIL->fClr28 = 0;
            g_pmodCIL->iMod = ++pimage->cMods;
        }
        unsigned char fClr;
        switch (type) {
        case 1:
        case 5:
            fClr = fClr28;
            break;
        case 2:
        case 4:
            fClr = (unsigned char)(ulClr34 & 1);
            break;
        default:
            goto done;
        }
        if (fClr)
            g_pmodCIL->fClr28 = 1;
    }
done:
    Init(pimage, ibMember, pobjfile, ulMachine);
}

// @ 0x0047ff30
void MOD::EmitDiscardedSymbols(IObjectContrib* pcontrib, CON* pcon, CV_DISCARDED_e cvd)
{
    unsigned long cb = pcon->cb - pcon->cbPad;
    unsigned char* pb = (unsigned char*)PvAllocInl(cb);
    unsigned long cbRead;
    if (pcontrib->ReadRawData(pb, cb, &cbRead) < 0 || *(unsigned long*)pb != 4) {
        // the module to blame: the one the CIL info names, else the contribution's own
        MOD* pmodErr = pcon->pmod;
        unsigned __int64 q;
        if (pcontrib->GetCILInfo(&q) >= 0 && q != 0)
            pmodErr = (MOD*)(unsigned long)q;
        pmodErr->Fatal(0x4d4);
    }

    // walk the CodeView subsections: remember the first symbol record that starts a procedure or data symbol, the
    // frame-proc record after it, and the first line block (file id, first line number, offset)
    unsigned char* psym = NULL;
    unsigned char* pframe = NULL;
    unsigned long iFile = (unsigned long)-1;
    unsigned long lineStart = 0;
    unsigned long offLine = 0;
    unsigned long ib = 4;
    if (cb > 4) {
        do {
            if ((ib & 3) != 0) {
                ib += 4 - (ib & 3);
                if (ib == cb)
                    break;
            }
            unsigned long ulType = *(unsigned long*)(pb + ib);
            unsigned long cbSub = *(unsigned long*)(pb + ib + 4);
            ib += 8;
            if (cbSub == 0)
                cbSub = cb - ib;
            unsigned char* p = pb + ib;
            ib += cbSub;
            unsigned char* pEnd = pb + ib;
            if (ulType == 0xf1) {                   // DEBUG_S_SYMBOLS
                bool fContinue = true;
                while (p < pEnd) {
                    unsigned short rectyp = *(unsigned short*)(p + 2);
                    switch (rectyp) {
                    case 0x1012:                    // S_FRAMEPROC
                        if (psym != NULL) {
                            pframe = p;
                            fContinue = false;
                        }
                        break;
                    case 0x110c: case 0x110d: case 0x1112: case 0x1113:
                    set_sym:
                        fContinue = false;
                        psym = p;
                        break;
                    case 0x110f: case 0x1110:
                    case 0x1114: case 0x1115: case 0x1118: case 0x1119: case 0x112a: case 0x112b:
                        if (psym == NULL)
                            goto set_sym;
                        fContinue = false;
                        break;
                    }
                    if (!fContinue)
                        break;
                    p += *(unsigned short*)p + 2;
                }
            } else if (ulType == 0xf2 && iFile == (unsigned long)-1) {      // DEBUG_S_LINES
                for (p += 0xc; p < pEnd; ) {
                    unsigned long iFileBlk = *(unsigned long*)p;
                    unsigned long cbBlk = *(unsigned long*)(p + 8);
                    p += 12;
                    if (cbBlk >= 8) {
                        offLine = *(unsigned long*)p;
                        lineStart = *(unsigned long*)(p + 4) & 0xffffff;
                        iFile = iFileBlk;
                        break;
                    }
                    p += cbBlk;
                }
            }
        } while (ib < cb);

        if (psym != NULL) {
            // a new subsection holding one S_?? record (type 0x113b): flags, file, line, then the symbol and
            // frame-proc records, each padded to 4 bytes
            unsigned short cbSym = *(unsigned short*)psym + 2;
            unsigned short cbSymPad = (cbSym + 3) & 0xfffc;
            unsigned short cbFrame = pframe != NULL ? *(unsigned short*)pframe + 2 : 0;
            unsigned short cbFramePad = (cbFrame + 3) & 0xfffc;
            unsigned short cbRec = (unsigned short)(cbFramePad + cbSymPad + 0xe);
            unsigned long cbTotal = cbRec + 0xe;
            unsigned char* prec = (unsigned char*)PvAllocInl(cbTotal);
            *(unsigned long*)prec = 4;
            *(unsigned long*)(prec + 4) = 0xf1;
            *(unsigned long*)(prec + 8) = cbRec + 2;
            *(unsigned short*)(prec + 0xc) = cbRec;
            *(unsigned short*)(prec + 0xe) = 0x113b;
            *(unsigned long*)(prec + 0x10) = (unsigned char)cvd;
            *(unsigned long*)(prec + 0x14) = iFile;
            *(unsigned long*)(prec + 0x18) = lineStart;
            unsigned char* pdst = prec + 0x1c;
            memcpy(pdst, psym, *(unsigned short*)psym + 2);
            if (cbSymPad != cbSym) {
                unsigned short cbPad = cbSymPad - cbSym;
                memset(pdst + *(unsigned short*)pdst + 2, 0, cbPad);
                *(unsigned short*)pdst += cbPad;
            }
            if (pframe != NULL) {
                pdst = pdst + *(unsigned short*)pdst + 2;
                memcpy(pdst, pframe, *(unsigned short*)pframe + 2);
                if (cbFramePad != cbFrame) {
                    unsigned short cbPad = cbFramePad - cbFrame;
                    memset(pdst + *(unsigned short*)pdst + 2, 0, cbPad);
                    *(unsigned short*)pdst += cbPad;
                }
            }
            DBG_AddSymbolsMod(prec, offLine, pcon);
            HeapFree(Heap::hheap, 0, prec);
        }
    }
    HeapFree(Heap::hheap, 0, pb);
}

// @ 0x004803e0
void MOD::Pass2(IMAGE* pimage, bool fAll)
{
    COMRefPtr<IEnumContrib> penum;
    COMRefPtr<ICOFFSymTabRW> psymtab;
    unsigned long* rgipsym = NULL;
    unsigned char fSkipSyms = 0;
    unsigned long isym = 0;

    if (g_fVerbose)
        StdOutPrintf(L"     %s\n", szCombinedFilenames);
    if (ccon != 0) {
        if (penum.p != NULL) {
            penum.p->Release();
            penum.p = NULL;
        }
        if (pobj->EnumContribs(&penum) < 0)
            Fatal(0x4d4);
    }
    if (pobj->GetSymTabRW(&psymtab) < 0)
        Fatal(0x4d3);
    if (fINCR) {
        rgipsym = (unsigned long*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, csym * sizeof(unsigned long));
        if (rgipsym == NULL)
            ::Fatal(NULL, LNK_OUTOFMEMORY);
    }
    f6c = -1;

    // the type and PType contributions first
    if (fAll) {
        for (unsigned long icon = 0; icon < ccon; ) {
            CON* pcon = &rgcon[icon++];
            COMRefPtr<IObjectContrib> pcontrib;
            unsigned long cFetched;
            if (penum.p->Next(1, &pcontrib, &cFetched) < 0 || pcontrib.p == NULL)
                Fatal(0x4d4);
            if (pcon->pgrp != pgrpCvTypes && pcon->pgrp != pgrpCvPTypes)
                continue;
            if (this == g_pmodCIL) {
                unsigned __int64 q;
                if (pcontrib.p->GetCILInfo(&q) < 0)
                    pcon->Fatal(1000);
                if (q != 0) {
                    AddCILDeferredPCON(pcon, q);
                    continue;
                }
            }
            pcon->Pass2ReadWriteRawData(pimage, pcontrib.p, psymtab, rgipsym, (bool*)&fSkipSyms);
            if (errInc != 0)
                return;
        }
    }

    // then the symbols
    COMRefPtr<IEnumCOFFSymRW> penumsym;
    if (psymtab.p->EnumSyms(&penumsym) < 0)
        Fatal(0x4d3);
    COMRefPtr<ICOFFSymRW> psym;
    unsigned long cFetched;
    long hr = penumsym.p->Next(1, &psym, &cFetched);
    while (hr >= 0 && psym.p != NULL) {
        Pass2PSYM(pimage, this, psym.p, fINCR ? &rgipsym[isym] : NULL, fAll);
        unsigned char cAux;
        psym.p->GetNumAux(&cAux);
        isym += cAux + 1;
        psym.p->Release();
        psym.p = NULL;
        hr = penumsym.p->Next(1, &psym, &cFetched);
    }
    if (ccon != 0)
        penum.p->Reset();

    // then everything else the contributions carry: raw data and line numbers
    for (unsigned long icon = 0; icon < ccon; ) {
        CON* pcon = &rgcon[icon++];
        COMRefPtr<IObjectContrib> pcontrib;
        if (penum.p->Next(1, &pcontrib, &cFetched) < 0 || pcontrib.p == NULL)
            Fatal(0x4d4);
        if (!fAll && pcon->pgrp->psec == psecDebug)
            continue;
        unsigned long fl = pcon->flags;
        CV_DISCARDED_e cvd;
        if ((fl >> 0xb) & 1) {
            cvd = CV_DISCARDED_COMDAT;
            goto discarded;
        }
        if (pimage->fOptRef && !(fl & 0x2000)) {
            cvd = CV_DISCARDED_OPTREF;
        discarded:
            if (pimage->fCil && pcon->pgrp == pgrpCvSymbols) {
                if (fSkipSyms)
                    continue;
                if (this == g_pmodCIL) {
                    unsigned __int64 q;
                    if (pcontrib.p->GetCILInfo(&q) < 0)
                        pcon->Fatal(1000);
                    if (q != 0) {
                        AddCILDeferredPCON(pcon, q);
                        continue;
                    }
                }
                if (fb4)
                    EmitDiscardedSymbols(pcontrib.p, pcon, cvd);
            }
            continue;
        }
        GRP* pgrp = pcon->pgrp;
        if ((pgrp->psec->flags >> 0xb) & 1)
            continue;
        if (pgrp == pgrpCvTypes)
            continue;
        if (pgrp == pgrpCvPTypes)
            continue;
        if (fl & 0x4000) {
            if (fAll && pcon->cb != 0 && this != g_pmodCIL)
                Pass2ReadWriteLineNumbersPCON(pimage, pcontrib.p, pcon);
            continue;
        }
        if (pgrp == pgrpCvSymbols) {
            if (fSkipSyms)
                continue;
            if (this == g_pmodCIL) {
                unsigned __int64 q;
                if (pcontrib.p->GetCILInfo(&q) < 0)
                    pcon->Fatal(1000);
                if (q != 0) {
                    AddCILDeferredPCON(pcon, q);
                    continue;
                }
            }
        }
        pcon->Pass2ReadWriteRawData(pimage, pcontrib.p, psymtab, rgipsym, (bool*)&fSkipSyms);
        if (fAll && pcon->cb != 0) {
            if (this == g_pmodCIL) {
                unsigned __int64 q;
                if (pcontrib.p->GetCILInfo(&q) < 0)
                    pcon->Fatal(1000);
                if (q != 0) {
                    AddCILDeferredPCON(pcon, q);
                    continue;
                }
            }
            Pass2ReadWriteLineNumbersPCON(pimage, pcontrib.p, pcon);
        }
    }
    if (fAll)
        Pass2InitCommon(pimage->fOptRef);
    if ((pimage->fDebug & 1) && fAll && this != g_pmodCIL)
        AddSecContribs(pimage->fOptRef, penum);
    Close((plib->flags >> 4) & 1);
    if (fINCR)
        FreePv(rgipsym);
}

// @ 0x00480ac0
void MOD::Pass2Worker(IMAGE* pimage)
{
    if (fIncrDbFile && !(flags & 1))
        return;
    if ((flags & 4) && !(flags & 0x10))
        return;
    SzComName(szCombinedFilenames, 0x209);
    bool fDbg;
    if (!fIncrDbFile)
        fDbg = true;
    else
        fDbg = (flags >> 1) & 1;
    if (fPdb && fDbg)
        DBG_OpenMod(this, pimage);
    Pass2(pimage, fDbg);
    if (fIncrDbFile && errInc != 0)
        return;
    if (fPdb && fDbg)
        DBG_CloseMod(this, pimage);
    if (this == g_pmodCIL && fDbg && fPdb)
        EmitCILDebugInfo(pimage);
    if (fIncrDbFile)
        flags &= 0xfffc;
}

// @ 0x00480ba0
void MOD::ReadImageSecHdrInfo(IEnumContrib** ppenum)
{
    if (ccon == 0)
        return;
    COMRefPtr<IEnumContrib> penum;
    if (pobj->EnumContribs(&penum) < 0)
        Fatal(0x4d4);
    COMRefPtr<IObjectContrib> pcontrib;
    unsigned long cFetched;
    unsigned long ib = 0;
    while (penum.p->Next(1, &pcontrib, &cFetched) >= 0 && pcontrib.p != NULL) {
        CON* pcon = (CON*)((char*)rgcon + ib);
        if (pcontrib.p->GetSecHdrA(&pcon->dwSecA) < 0 || pcontrib.p->GetAlign(&pcon->dwSecB) < 0)
            pcon->Fatal(0x4d4);
        ib += sizeof(CON);
        pcontrib.p->Release();
        pcontrib.p = NULL;
    }
    if (ppenum != NULL) {
        *ppenum = penum.p;
        penum.p = NULL;
    }
}

// @ 0x00480cd0
unsigned short* MOD::SzComName(unsigned short* rgwch, unsigned int cch) const
{
    wchar_t szFname[256];
    wchar_t szExt[256];
    if (!((~(plib->flags >> 4)) & 1)) {
        rgwch[0] = 0;
    } else {
        _wsplitpath_s(plib->szName, NULL, 0, NULL, 0, szFname, 256, szExt, 256);
        wcscpy_s(rgwch, cch, szFname);
        wcscat_s(rgwch, cch, szExt);
        wcscat_s(rgwch, cch, L"(");
    }
    _wsplitpath_s(szName, NULL, 0, NULL, 0, szFname, 256, szExt, 256);
    wcscat_s(rgwch, cch, szFname);
    wcscat_s(rgwch, cch, szExt);
    if ((~(plib->flags >> 4)) & 1)
        wcscat_s(rgwch, cch, L")");
    return rgwch;
}

// @ 0x00480df0
CLRIMAGE_TYPE LinkerInputFileInfo::GetCLRImageType(void) const
{
    if (flags & 4)
        return CLRIMAGE_SAFE;
    return (CLRIMAGE_TYPE)(((flags & 2) != 0) + 1);
}
