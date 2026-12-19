// conx.obj (link.exe 0x429250-0x4299f0): CON (contribution) members: message routing with the owning module's
// name, ICF candidacy, the pass-2 raw-data read/write/dispatch, and relocation-source accessors. Status: conx.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#pragma warning(disable: 4201)

enum MSGTYPE { MSG_FATAL = 0, MSG_ERROR = 1, MSG_WARNING = 2, MSG_NOTE = 3, MSG_PLAIN = 4 };
enum ERROR_TYPES { ERR_OK = 0, ERR_INCR = 1, ERR_SKIP = 2 };
struct MOD; struct GRP; struct SEC; struct IObjectContrib; struct ICOFFSymTabRW; class IMAGE; class PdataMgr;
struct _IMAGE_RELOCATION; struct BASE_RELOC; struct EXTERNAL; struct _FPO_DATA;
template <class T> class COMRefPtr { public: T* p; T* operator->() const { return p; } };

struct MOD {
    union {
        char _size[0xb0];
        AT(0x4c, void*, pFpoData)
        AT(0xac, unsigned short, wFlags)                // bit 11 (0x800): no relocation source / CIL stub
    };
    bool FImport() const;                                // 0x47f780
    wchar_t* SzComName(wchar_t* sz, unsigned int cch) const;   // 0x480cd0
    void __cdecl Fatal(unsigned int msg, ...) const;     // 0x47f230
};
struct SEC { union { char _size[0x40]; AT(0x14, unsigned long, rva) AT(0x24, unsigned long, cb) AT(0x38, unsigned char, fRelocs) }; };
struct GRP { union { char _size[0x44]; AT(0x08, SEC*, psec) }; };
class PdataMgr {
public:
    bool FSetCurrentPcon(struct CON* pcon);              // 0x487990
    bool FAddRFEsForPcon(IMAGE* pimage, void* pb, struct CON* pcon);   // 0x487440
};
class IMAGE {
public:
    union {
        char _size[0x400];
        AT(0x040, unsigned short, wMachine)
        AT(0x153, bool, fFlag153)
        AT(0x34c, PdataMgr*, ppdata)
    };
};
template <class K, class V, class H> class Map { public: unsigned int* rgK; V* rgV_; int find(K k, unsigned int* pi) const; };
struct CON {
    union {
        char _size[0x40];
        unsigned long rvaFix;
        AT(0x04, unsigned long, flags)                  // 0x1000 code-ish, 0x20 code, 0x20000000 COMDAT, 0x80000000 discardable
        AT(0x08, unsigned long, cb)
        AT(0x0c, unsigned long, foRawData)
        AT(0x10, MOD*, pmodBack)
        AT(0x14, GRP*, pgrp)
        AT(0x1c, unsigned long, cbHdr)
        AT(0x20, unsigned long, crelocs)
    };
    void __cdecl Error(unsigned int msg, ...) const;     // 0x429250
    void __cdecl Fatal(unsigned int msg, ...) const;     // 0x4292b0
    void __cdecl Warning(unsigned int msg, ...) const;   // 0x429300
    bool FICFCandidate(IMAGE* pimage, const char* szName, bool fForce);   // 0x429360
    void Pass2ReadWriteRawData(IMAGE* pimage, IObjectContrib* pobj, COMRefPtr<ICOFFSymTabRW>& psymtab,
                               const unsigned long* rgul, bool* pfRetry);   // 0x429440
    MOD* PmodOrig() const;                               // 0x4298f0
    wchar_t* SzComName(wchar_t* sz, unsigned int cch) const;   // 0x429940
    bool FHasRelocSrc() const;                           // 0x4299a0
    unsigned long CRelocSrc() const;                     // 0x4299d0
};
struct ICOFFSymTabRW {
    virtual long __stdcall v0() = 0; virtual long __stdcall v1() = 0; virtual long __stdcall v2() = 0;
    virtual long __stdcall v3() = 0; virtual long __stdcall v4() = 0; virtual long __stdcall v5() = 0;
    virtual long __stdcall v6() = 0; virtual long __stdcall v7() = 0;
    virtual long __stdcall ReadRawData(void* pb, unsigned long cb, unsigned long* pcbRead) = 0;   // +0x20
    virtual long __stdcall v9() = 0; virtual long __stdcall v10() = 0; virtual long __stdcall v11() = 0;
    virtual long __stdcall v12() = 0; virtual long __stdcall v13() = 0; virtual long __stdcall v14() = 0;
    virtual long __stdcall v15() = 0;
    virtual long __stdcall GetSectionRelocs(unsigned long* pcrel) = 0;                           // +0x40
};

struct IDbgTypes { virtual long __stdcall v0() = 0; virtual long __stdcall v1() = 0;
                   virtual int __stdcall FIsTypesOutOfRange(const void* pb, unsigned long cb) = 0; };   // +8
extern IDbgTypes** g_ppdbgTypes;                         // 0x4a62a8
extern MOD* g_pmodCIL;                                   // 0x4a5f00
extern Map<CON*, MOD*, void>* g_pmpCILPconPmod;          // 0x4a5a20
extern void (__stdcall* ApplyFixups)(CON*, _IMAGE_RELOCATION*, unsigned long, unsigned char*,
                                     COMRefPtr<ICOFFSymTabRW>&, IMAGE*, unsigned long, const unsigned long*);   // 0x4a6244
extern bool fPdb, fIncrDbFile, CCoffContrib_fRelocsInUse;
extern SEC *psecDebug, *psecException;
extern GRP *pgrpCvTypes, *pgrpCvPTypes, *pgrpCvSymbols, *pgrpFpoData;
extern BASE_RELOC* pbrCur;
extern int cbPass2Buf;                                   // 0x4a5460
extern void* pbPass2Buf;                                 // 0x4b3e78
extern int FileWriteHandle;                              // 0x4a6238
extern bool fINCR;

enum { MSG_FATAL_CODE = 0x3e8 };
void __stdcall DisplayMessage(const wchar_t* szFile, unsigned int line, MSGTYPE type, unsigned int msg, char* args);
__declspec(noreturn) void __stdcall DisplayFatal(const wchar_t* szFile, unsigned int line, MSGTYPE type, bool f,
                                                 unsigned int msg, char* args);
void __stdcall DisplayWarning(const wchar_t* szFile, unsigned int line, unsigned int msg, char* args);
void __stdcall Pass2InitUninitDataPcon(CON* pcon);                                              // 0x475660
unsigned char* __stdcall PbMappedRegion(int cb, unsigned long a, unsigned long b);              // 0x415c20
void* __stdcall PvRealloc(void* pv, unsigned int cb);                                           // 0x415ef0
bool __stdcall GetTempSectionReloc(IObjectContrib* pobj, unsigned long* pc, _IMAGE_RELOCATION** pprel);   // 0x48d1e0
MOD* __stdcall PmodOrig(IObjectContrib* pobj, IObjectContrib* pobj2);                           // 0x480f90
void __stdcall DBG_AddSymbolsMod(void* pb, unsigned long cb, CON* pcon);                        // 0x433de0
ERROR_TYPES __stdcall DBG_AddTypesMod(CON* pcon, const void* pb, unsigned long cb, bool fIncr); // 0x433b30
bool __stdcall FPOAddFpo(unsigned long c, _FPO_DATA* pfpo, unsigned long x);                    // 0x455fd0
long __stdcall FileSeek(int h, long off, int whence);
unsigned int __stdcall FileWrite(int h, const void* pv, unsigned int cb);

/* end of local declarations */

// @ 0x00429250
void __cdecl CON::Error(unsigned int msg, ...) const
{
    wchar_t szName[0x200];
    wchar_t* sz = SzComName(szName, 0x200);
    DisplayMessage(sz, 0, MSG_ERROR, msg, (char*)(&msg + 1));
}

// @ 0x004292b0
void __cdecl CON::Fatal(unsigned int msg, ...) const
{
    wchar_t szName[0x200];
    wchar_t* sz = SzComName(szName, 0x200);
    if (msg == MSG_FATAL_CODE)                   // the message was already issued: just exit
        ::Fatal(sz, msg);
    DisplayFatal(sz, 0, MSG_ERROR, true, msg, (char*)(&msg + 1));
}

// @ 0x00429300
void __cdecl CON::Warning(unsigned int msg, ...) const
{
    wchar_t szName[0x200];
    wchar_t* sz = SzComName(szName, 0x200);
    DisplayWarning(sz, 0, msg, (char*)(&msg + 1));
}

// @ 0x00429360
bool CON::FICFCandidate(IMAGE* pimage, const char* szName, bool fForce)
{
    if (!(flags & 0x1000) || pgrp->psec == psecDebug || pmodBack->FImport())
        return false;
    if (!pimage->fFlag153 && !(flags & 0x20000000) && !(flags & 0x20))
        return false;
    if (cb == cbHdr)
        return false;
    if (pmodBack->wFlags & 0x800)
        return false;
    if (flags & 0x20000000) {                    // a COMDAT: not one of the EH/unwind helpers
        if (fForce)
            return false;
        if (szName != NULL) {
            if (szName[0] == '?') {
                if (szName[1] == '?' && szName[2] == '_' && szName[3] == '_') {
                    if (szName[4] == 'E' || szName[4] == 'F')
                        return false;
                }
            } else {
                int i = (szName[0] == '_');
                if (szName[i] == '$' && szName[i + 1] == 'E')
                    return false;
            }
        }
    }
    return !(flags >> 31);
}

// @ 0x00429440
void CON::Pass2ReadWriteRawData(IMAGE* pimage, IObjectContrib* pobj, COMRefPtr<ICOFFSymTabRW>& psymtab,
                                const unsigned long* rgul, bool* pfRetry)
{
    if ((flags >> 11) & 1)
        return;
    if (cb == 0)
        return;
    if ((flags & 0x1e0) == 0x80) {               // uninitialised data
        Pass2InitUninitDataPcon(this);
        return;
    }
    unsigned char* pb = NULL;
    bool fMapped = false;
    if (!pmodBack->FImport() && !(fPdb && pgrp->psec == psecDebug) && pgrp->psec != psecException) {
        pb = PbMappedRegion(cb, 0, 0);
        fMapped = (pb != NULL);
    }
    if (!fMapped) {
        static void* pbBuf = PvAlloc(cbPass2Buf);
        pb = (unsigned char*)pbBuf;
        if (cbPass2Buf < (int)cb) {
            cbPass2Buf = cb;
            pb = (unsigned char*)(pbBuf = PvRealloc(pbBuf, cb));
        }
    }
    unsigned long cbRead;
    if (psymtab->ReadRawData(pb, cb - cbHdr, &cbRead) < 0)
        ::PmodOrig((IObjectContrib*)pmodBack, NULL)->Fatal(0x4d4);

    if (pgrp->psec == psecException)
        pimage->ppdata->FSetCurrentPcon(this);

    if (FHasRelocSrc()) {
        BASE_RELOC* pbrSave = pbrCur;
        unsigned long crel;
        _IMAGE_RELOCATION* prel;
        if (psymtab->GetSectionRelocs(&crel) < 0)
            ::PmodOrig((IObjectContrib*)pmodBack, NULL)->Fatal(0x4d4);
        if (!GetTempSectionReloc(pobj, &crel, &prel))
            ::PmodOrig((IObjectContrib*)pmodBack, NULL)->Fatal(0x4d4);
        ApplyFixups(this, prel, crel, pb, psymtab, pimage, (unsigned long)pobj, rgul);
        pgrp->psec->fRelocs |= (pbrSave != pbrCur);
        CCoffContrib_fRelocsInUse = false;
    }

    if (fPdb && pgrp->psec == psecDebug) {
        if (pgrp == pgrpCvTypes || pgrp == pgrpCvPTypes) {
            ERROR_TYPES e = ERR_OK;
            if ((*g_ppdbgTypes)->FIsTypesOutOfRange(pb, cb - cbHdr) == 0)
                e = DBG_AddTypesMod(this, pb, cb - cbHdr, !fIncrDbFile);
            if (e == ERR_OK)
                return;
            if (e == ERR_INCR) {
                if (fIncrDbFile) {
                    errInc = (ERRINC)0x19;
                    return;
                }
                Fatal(MSG_FATAL_CODE);
            }
            if (e == ERR_SKIP) {
                if (pfRetry != NULL)
                    *pfRetry = true;
                return;
            }
            Fatal(MSG_FATAL_CODE);
        }
        if (pgrp == pgrpCvSymbols) {
            DBG_AddSymbolsMod(pb, cb - cbHdr, this);
            return;
        }
        if (pgrp == pgrpFpoData) {
            if (FPOAddFpo((cb - cbHdr) >> 4, (_FPO_DATA*)pb, (unsigned long)pmodBack->pFpoData))
                return;
            if (!fIncrDbFile)
                Fatal(MSG_FATAL_CODE);
            errInc = (ERRINC)0xe;
            return;
        }
    }

    if (pgrp->psec == psecException) {
        if (!pimage->ppdata->FAddRFEsForPcon(pimage, pb, this)) {
            if (!fIncrDbFile)
                Fatal(MSG_FATAL_CODE);
            errInc = (ERRINC)0x16;
        }
        if (fINCR)
            return;
    }

    SEC* psec = pgrp->psec;
    unsigned long rvaEnd = psec->cb + psec->rva;
    unsigned long cbPad = cbHdr;
    if (rvaEnd < rvaFix + cb)
        cbPad = cbHdr - rvaFix - cb + rvaEnd;    // clip the padding at the section end
    if (!fMapped) {
        FileSeek(FileWriteHandle, foRawData, 0);
        FileWrite(FileWriteHandle, pb, cb - cbHdr);
        unsigned char bFill = 0;
        if ((flags & 0x1e0) == 0x20 && (pimage->wMachine == 0x14c || pimage->wMachine == 0x8664))
            bFill = 0xcc;
        for (; cbPad != 0; cbPad--)
            FileWrite(FileWriteHandle, &bFill, 1);
    } else if (cbPad != 0) {
        int bFill = 0;
        if ((flags & 0x1e0) == 0x20 && (pimage->wMachine == 0x14c || pimage->wMachine == 0x8664))
            bFill = 0xcc;
        memset(pb + (cb - cbHdr), bFill, cbPad);
    }
}

// @ 0x004298f0 regs: eax=this
MOD* CON::PmodOrig() const
{
    MOD* pmod = pmodBack;
    if (pmod == g_pmodCIL && g_pmpCILPconPmod != NULL) {
        unsigned int i;
        if (g_pmpCILPconPmod->find((CON*)this, &i))
            return g_pmpCILPconPmod->rgV_[i];
    }
    return pmod;
}

// @ 0x00429940 regs: eax=this
wchar_t* CON::SzComName(wchar_t* sz, unsigned int cch) const
{
    MOD* pmod = PmodOrig();
    if (pmod != NULL && !((pmod->wFlags >> 11) & 1))
        return pmod->SzComName(sz, cch);
    return NULL;
}

// @ 0x004299a0 regs: eax=this
bool CON::FHasRelocSrc() const
{
    if ((pmodBack->wFlags >> 11) & 1)
        return false;
    return crelocs != 0;
}

// @ 0x004299d0 regs: eax=this
unsigned long CON::CRelocSrc() const
{
    if ((pmodBack->wFlags >> 11) & 1)
        return 0;
    return crelocs;
}
