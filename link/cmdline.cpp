// cmdline.obj (link.exe 0x422a50-0x42392f): parsing of "name:a=b,c" argument strings (ARP), the file-argument pass
// of incremental links, and the comparison / transfer of the command-line switch records between the previous
// link (the .ilk's IMAGE) and the current one. Status: cmdline.md.
#include "link.h"
#include <wchar.h>
#include <errno.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct DL; struct LIB; struct LIBS; struct MOD; struct EXTERNAL; struct EXPINFO; struct ST;
struct NAME_LIST; struct ARGUMENT_LIST; struct UTF8_NAME_LIST; struct UTF8_ARGUMENT_LIST;
class IMAGE; class UniqUTF16StringTable;

// raw field access for records whose layout is only partly known
#define FLD(T, p, off) (*(T*)((char*)(p) + (off)))

struct ARP {                    // one parsed "name:key=val,key=val" argument (ParpParseSz)
    wchar_t* szName;            // 0x00 text before the ':' (points into the copy)
    unsigned short carg;        // 0x04 number of comma-separated items
    struct { wchar_t* szKey; wchar_t* szVal; } rgarg[1];    // 0x08 key (NULL without '='), value
    // the string copy follows rgarg[carg]
};

struct NAME_LIST { void* pnodeFirst; void* pnodeLast; unsigned int cnode; };        // head, tail, count
struct UTF8_NAME_LIST { void* pnodeFirst; void* pnodeLast; unsigned int cnode; };

struct DTI { char _p[0x5c]; NAME_LIST nlDll; };         // g_pdti: delay-load info; +0x5c is the DLL name list

// IMAGE+0x148: 0xb8 bytes of switch state (mostly bytes and words; only the fields compared here are named)
struct SWITCHSTATE {
    unsigned short w00; unsigned char fBase;            // 0x02 /BASE given
    unsigned char b03;
    char b04; char b05; char b06; char b07; char b08; char b09; char b0a; char _p0b[5];
    unsigned int dw10;                                  // 0x10 (byte 3: /NODEFAULTLIB:)
    char b14; char _p15[0x20 - 0x15];
    char b20;                                           // 0x20
    char _p21[6];
    char b27;                                           // 0x27
    char _p28[0x3c - 0x28];
    int i3c; int i40;                                   // 0x3c, 0x40
    char _p44[0xb8 - 0x44];
};
// IMAGE+0x200: 0x34 bytes: which switches were given, and their lists
struct SWITCHFLAGS {
    unsigned int flags;         // 0x00 bit 0 /ORDER?, 3 /OUT, 6 /STUB.. (see the tests below)
    const wchar_t* szOpt;       // 0x04
    void* plInclude;            // 0x08 list of /INCLUDE symbols (next at +4)
    UTF8_NAME_LIST nlUtf8;      // 0x0c
    NAME_LIST nlArg;            // 0x18
    NAME_LIST nlMerge;          // 0x24
    void* palt;                 // 0x30
};

extern const unsigned short* const szCmdlineFmt;        // ?%i%c (0x403c70)
extern UTF8_NAME_LIST SectionNames;                     // 0x4a6138
extern unsigned char OAStub;                            // 0x4a614d
extern NAME_LIST MergeSwitches;                         // 0x4a61bc
extern DTI const* g_pdti;                               // 0x4a82c0

void __stdcall ProcessArgument(unsigned short*, bool, bool);                        // lnkmain/shared
bool __stdcall FMatchDefaultLib(const unsigned short*, DL*);
LIB* __stdcall FindLib(const unsigned short*, LIBS*);
void __stdcall NoDefaultLib(const unsigned short*, LIBS*);
void __stdcall MakeDefaultLib(const unsigned short*, LIBS*);
void __stdcall ExcludeLib(const unsigned short*, LIBS*, MOD*);
bool __stdcall FArgOnList(NAME_LIST*, ARGUMENT_LIST*);
bool __stdcall FUtf8ArgOnList(UTF8_NAME_LIST*, UTF8_ARGUMENT_LIST*);
bool __stdcall FExportsChanged(EXPINFO*, bool);
bool __stdcall FSameDelayLoadDllsList(NAME_LIST*);
bool __stdcall FSubsetAlternateNames(IMAGE*, IMAGE*);
void __stdcall AddUtf8ArgToListOnHeap(UTF8_NAME_LIST*, UTF8_ARGUMENT_LIST*);
void __stdcall AddArgToListOnHeap(NAME_LIST*, ARGUMENT_LIST*);
void __stdcall AddAlternateName(IMAGE*, const char*, const char*, bool);
struct ST { EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long); };   // symbol table (+0x0c: pht)
class UniqUTF16StringTable { public: const unsigned short* SzAdd(const unsigned short* sz, bool* pfNew); };  // 0x496b30
struct ELEMENT;
ELEMENT* __stdcall PelementLookup_HT(const char* sz, struct HT* pht, bool fCreate, void* pv, bool* pfNew);
void* __cdecl Malloc_(unsigned int);

#define IMG_pstLibs(p)      FLD(void*, p, 0x24c)
#define IMG_pnodeFiles(p)   FLD(void*, p, 0x23c)
#define IMG_pst(p)          FLD(void*, p, 0x250)
#define IMG_pdefLibs(p)     FLD(void*, p, 0x248)
#define IMG_sw(p)           FLD(SWITCHSTATE, p, 0x148)
#define IMG_swf(p)          FLD(SWITCHFLAGS, p, 0x200)

// @ 0x422a50
ARP* __stdcall ParpParseSz(const unsigned short* szFile, const unsigned short* sz)
{
    unsigned short carg = 0;
    const wchar_t* pchColon = wcschr(sz, L':');
    if (pchColon != NULL) {
        if (pchColon[1] == 0)
            Fatal(szFile, 0x47a, sz);
        carg = 1;
        for (const wchar_t* pch = wcschr(pchColon + 1, L','); pch != NULL; pch = wcschr(pch + 1, L','))
            carg++;
    }

    size_t cch = wcslen(sz);
    ARP* parp = (ARP*)PvAllocInl((cch + 5 + carg * 4) * 2);
    parp->szName = (wchar_t*)&parp->rgarg[carg];
    wcscpy_s(parp->szName, cch + 1, sz);

    wchar_t* pch = parp->szName;
    if (pchColon != NULL) {
        wchar_t* pchSep = parp->szName + (pchColon - sz);
        *pchSep = 0;
        pch = pchSep + 1;
    }
    if (parp->szName[0] == 0)
        Fatal(szFile, 0x45d, sz);

    for (unsigned short iarg = 0; iarg < carg; iarg++) {
        wchar_t* pchNext = wcschr(pch, L',');
        if (pchNext == NULL) {
            pchNext = pch + wcslen(pch);
        } else {
            *pchNext = 0;
            pchNext++;
        }
        wchar_t* pchEq = wcschr(pch, L'=');
        if (pchEq == NULL) {
            parp->rgarg[iarg].szKey = NULL;
            parp->rgarg[iarg].szVal = pch;
        } else {
            *pchEq = 0;
            parp->rgarg[iarg].szKey = pch;
            parp->rgarg[iarg].szVal = pchEq + 1;
        }
        pch = pchNext;
    }
    parp->carg = carg;
    return parp;
}

// @ 0x422bf0
bool __stdcall FNumParp(const ARP* parp, unsigned short iarg, unsigned long* pul)
{
    wchar_t chExtra;
    return swscanf_s(parp->rgarg[iarg].szVal, L"%i%c", pul, &chExtra, 1) == 1;
}

// @ 0x422c20
bool __stdcall FNum64Parp(const ARP* parp, unsigned short iarg, unsigned __int64* pull)
{
    const wchar_t* sz = parp->rgarg[iarg].szVal;
    wchar_t* pchEnd = NULL;
    errno = 0;
    *pull = _wcstoui64(sz, &pchEnd, 0);
    if (pchEnd != sz && *pchEnd == 0 && errno != ERANGE)
        return true;
    return false;
}

// @ 0x422c80
bool __stdcall FIncludeInList(const char* sz, IMAGE* pimage)
{
    bool fNew;
    void* pst = IMG_pst(pimage);
    ELEMENT* pel = PelementLookup_HT(sz, FLD(HT*, pst, 0xc), false, pst, &fNew);
    if (pel != NULL)
        return FLD(void*, pel, 0) != NULL;
    return false;
}

// @ 0x422cc0
void __stdcall AddFileArgs(IMAGE* pimage)
{
    // the libraries of the previous link, then its other input files that were given by name
    void* plibs = IMG_pstLibs(pimage);
    void* plib = NULL;
    for (;;) {
        if (plibs != NULL)
            plib = (plib == NULL) ? FLD(void*, plibs, 0x40) : FLD(void*, plib, 0xa0);
        if (plib == NULL)
            break;
        ProcessArgument(FLD(unsigned short*, plib, 8), false, false);
    }

    void* pnodeHead = IMG_pnodeFiles(pimage);
    void* pnode = NULL;
    for (;;) {
        void* pnodeCur = pnodeHead;
        if (pnode != NULL)
            pnodeCur = FLD(void*, pnode, 0x44);
        if (pnodeCur == NULL)
            break;
        pnode = pnodeCur;
        if ((FLD(unsigned char, pnode, 0x30) & 0x18) == 0)
            ProcessArgument(FLD(unsigned short*, pnode, 0), false, false);
    }
}

// @ 0x422d30: can the new link (pimageNew) reuse the previous one's (pimageOld's) state? true when every switch that
// matters agrees; copies the few values that may legitimately change
bool __stdcall CheckAndUpdateLinkerSwitches(IMAGE* pimageOld, IMAGE* pimageNew)
{
    if (FLD(char, pimageOld, 0x167) != 0) {
        AddFileArgs(pimageOld);
        FLD(char, pimageNew, 0x167) = 1;
        return true;
    }

    SWITCHSTATE swOld = IMG_sw(pimageOld);
    SWITCHSTATE swNew = IMG_sw(pimageNew);
    SWITCHFLAGS sfOld = IMG_swf(pimageOld);
    SWITCHFLAGS sfNew = IMG_swf(pimageNew);

    if ((sfOld.flags & 1) != 0 || (sfNew.flags & 1) != 0) {
        unsigned int dw = FLD(unsigned int, pimageOld, 0x74);
        if (dw < 0x11)
            dw = 0x10;
        if (FLD(unsigned int, pimageNew, 0x74) != dw)
            return false;
    }
    if ((sfOld.flags & 0x400) != 0 && (sfNew.flags & 0x400) == 0)
        return false;

    if (((swOld.dw10 >> 0) , swOld.fBase != 0) || swNew.fBase != 0) {
        if (FLD(int, pimageOld, 0x6c) != FLD(int, pimageNew, 0x6c))
            return false;
        if (FLD(int, pimageOld, 0x70) != FLD(int, pimageNew, 0x70))
            return false;
    }
    if (swOld.i3c != 0 || swNew.i3c != 0) {
        if (swOld.i3c != swNew.i3c)
            return false;
        if (swOld.i40 != swNew.i40)
            return false;
    }
    if (swOld.b27 != swNew.b27)
        return false;
    char fNoDefLibs = (char)(swOld.dw10 >> 24);
    if ((char)(swNew.dw10 >> 24) != fNoDefLibs)
        return false;

    if (fNoDefLibs == 0) {
        // default libraries of the previous link must be reproducible by the new one
        for (void** pdl = (void**)IMG_pdefLibs(pimageOld); pdl != NULL; pdl = (void**)*pdl) {
            const unsigned short* szLib = (const unsigned short*)pdl[1];
            DL* pdlNew;
            for (pdlNew = FLD(DL*, pimageNew, 0x248); pdlNew != NULL; pdlNew = *(DL**)pdlNew) {
                if (FMatchDefaultLib(szLib, pdlNew))
                    break;
            }
            LIB* plib = FindLib((const unsigned short*)pdl[1], (LIBS*)pimageNew);
            unsigned int fl = (unsigned int)pdl[2];
            if ((fl & 8) != 0) {
                if (plib == NULL) {
                    if (pdlNew == NULL)
                        return false;
                    if ((FLD(unsigned char, pdlNew, 8) & 4) != 0)
                        return false;
                }
                MakeDefaultLib((const unsigned short*)pdl[1], (LIBS*)pimageNew);
            } else if ((fl & 4) != 0) {
                if (plib != NULL)
                    return false;
                NoDefaultLib((const unsigned short*)pdl[1], (LIBS*)pimageNew);
            }
        }
    }

    unsigned int fl = sfOld.flags;
    if ((fl & 8) != 0 || (sfNew.flags & 8) != 0) {
        if ((fl & 8) == 0)
            return false;
        if (wcscmp(sfOld.szOpt, sfNew.szOpt) != 0)
            return false;
    }
    if (((fl & 0x20) != 0 || (sfNew.flags & 0x20) != 0) && swOld.b0a != swNew.b0a)
        return false;

    if ((char)fl < 0 || (char)sfNew.flags < 0) {            // bit 7: /INCLUDE
        int cOld = 0, cNew = 0;
        for (void* p = sfOld.plInclude; p != NULL; p = FLD(void*, p, 4))
            cOld++;
        for (void* p = sfNew.plInclude; p != NULL; p = FLD(void*, p, 4))
            cNew++;
        if (cOld != cNew)
            return false;
        for (void* p = sfOld.plInclude; p != NULL; p = FLD(void*, p, 4)) {
            if (!FIncludeInList((const char*)FLD(void*, p, 0), pimageNew))
                return false;
        }
    }
    if ((fl & 0x200) != 0 && FLD(short, pimageOld, 0x40) != FLD(short, pimageNew, 0x40))
        return false;

    const wchar_t* szManNew = FLD(const wchar_t*, pimageNew, 0x38c);
    const wchar_t* szManOld = FLD(const wchar_t*, pimageOld, 0x38c);
    if (szManNew == NULL) {
        if (szManOld != NULL)
            return false;
    } else {
        if (szManOld == NULL)
            return false;
        if (lstrcmpiW(szManNew, szManOld) != 0)
            return false;
    }

    if ((fl & 0x800) != 0 || (sfNew.flags & 0x800) != 0) {  // /MERGE
        if (MergeSwitches.cnode != sfNew.nlMerge.cnode)
            return false;
        void* pnode = sfNew.nlMerge.pnodeFirst;
        for (unsigned int i = 0; i < sfNew.nlMerge.cnode; i++) {
            if (!FArgOnList((NAME_LIST*)pnode, (ARGUMENT_LIST*)&MergeSwitches))
                return false;
            pnode = FLD(void*, pnode, 0xc);
        }
    }

    if (swNew.b14 != swOld.b14)
        return false;

    if ((fl & 0x10000) != 0 || (sfNew.flags & 0x10000) != 0) {      // /SECTION
        if (SectionNames.cnode != sfNew.nlUtf8.cnode)
            return false;
        void* pnode = sfNew.nlUtf8.pnodeFirst;
        for (unsigned int i = 0; i < sfNew.nlUtf8.cnode; i++) {
            if (!FUtf8ArgOnList((UTF8_NAME_LIST*)pnode, (UTF8_ARGUMENT_LIST*)&SectionNames))
                return false;
            pnode = FLD(void*, pnode, 0x10);
        }
    }

    if (FLD(int, pimageNew, 0x198) == 0) {                  // stack size not given: inherit
        FLD(int, pimageNew, 0x9c) = FLD(int, pimageOld, 0x9c);
        FLD(int, pimageNew, 0xa0) = FLD(int, pimageOld, 0xa0);
        FLD(int, pimageNew, 0xa4) = FLD(int, pimageOld, 0xa4);
        FLD(int, pimageNew, 0xa8) = FLD(int, pimageOld, 0xa8);
    }
    if (FLD(int, pimageNew, 0x194) == 0) {                  // heap size not given: inherit
        FLD(int, pimageNew, 0xac) = FLD(int, pimageOld, 0xac);
        FLD(int, pimageNew, 0xb0) = FLD(int, pimageOld, 0xb0);
        FLD(int, pimageNew, 0xb4) = FLD(int, pimageOld, 0xb4);
        FLD(int, pimageNew, 0xb8) = FLD(int, pimageOld, 0xb8);
    }

    unsigned int flNew = sfNew.flags;
    if ((fl & 0x20000) != 0 || (flNew & 0x20000) != 0) {
        if (FLD(int, pimageOld, 0x25c) != FLD(int, pimageNew, 0x25c))
            return false;
        FLD(int, pimageNew, 0x25c) = FLD(int, pimageOld, 0x25c);
        FLD(int, pimageNew, 0x258) = FLD(int, pimageOld, 0x258);
        FLD(int, pimageNew, 0x260) = FLD(int, pimageOld, 0x260);
        if ((fl & 0x20000) == 0)
            flNew &= ~0x20000u;
        else
            flNew |= 0x20000;
        OAStub |= 1;
    }
    if ((fl & 0x40000) != 0 || (flNew & 0x40000) != 0) {
        if ((fl & 0x40000) == 0)
            return false;
        if (FLD(short, pimageOld, 0x98) != FLD(short, pimageNew, 0x98))
            return false;
        if ((fl & 0x80000) != 0) {
            FLD(short, pimageNew, 0x84) = FLD(short, pimageOld, 0x84);
            FLD(short, pimageNew, 0x86) = FLD(short, pimageOld, 0x86);
        }
    }
    if ((fl & 0x40) != 0) {
        FLD(short, pimageNew, 0x80) = FLD(short, pimageOld, 0x80);
        FLD(short, pimageNew, 0x82) = FLD(short, pimageOld, 0x82);
    }
    if ((fl & 0x8000) != 0) {
        FLD(short, pimageNew, 0x7c) = FLD(short, pimageOld, 0x7c);
        FLD(short, pimageNew, 0x7e) = FLD(short, pimageOld, 0x7e);
    }

    if (FExportsChanged((EXPINFO*)pimageNew, false))
        return false;
    if (swNew.b04 != swOld.b04 || swNew.b06 != swOld.b06)
        return false;
    if (((fl & 0x400000) != 0 || (flNew & 0x400000) != 0) && !FSameDelayLoadDllsList((NAME_LIST*)&g_pdti->nlDll))
        return false;
    if (!FSubsetAlternateNames(pimageOld, pimageNew))
        return false;
    if (!FSubsetAlternateNames(pimageNew, pimageOld))
        return false;

    if ((fl & 0x2000000) == 0) {
        if ((flNew & 0x2000000) != 0) {
            if (swNew.b20 == 0)
                return false;
            flNew &= ~0x2000000u;
        }
    } else {
        if ((flNew & 0x2000000) == 0) {
            if (swOld.b20 == 0)
                return false;
        } else if (swOld.b20 != swNew.b20) {
            return false;
        }
        if (FLD(char, pimageNew, 0x3c3) != swOld.b20)
            return false;
        FLD(char, pimageNew, 0x168) = swOld.b20;
        flNew |= 0x2000000;
    }

    if ((fl & 0x100) == 0) {
        if ((flNew & 0x100) != 0)
            return false;
    } else if (((FLD(unsigned char, pimageOld, 0x52) ^ FLD(unsigned char, pimageNew, 0x52)) & 0x20) != 0) {
        return false;
    }
    if ((fl & 4) == 0) {
        if ((flNew & 4) != 0)
            return false;
    } else if (((FLD(unsigned char, pimageOld, 0x52) ^ FLD(unsigned char, pimageNew, 0x52)) & 0x40) != 0) {
        return false;
    }

    FLD(unsigned short, pimageNew, 0x9a) &= 0x743f;
    FLD(unsigned short, pimageNew, 0x9a) |= FLD(unsigned short, pimageOld, 0x9a) & 0x8bc0;
    if ((fl & 0x100000) == 0)
        flNew &= ~0x100000u;
    else
        flNew |= 0x100000;
    FLD(int, pimageNew, 0x1ac) = FLD(int, pimageOld, 0x1ac);
    IMG_swf(pimageNew).flags = flNew;
    return true;
}

// @ 0x423430: pimageDst takes over the switch state of the previous link (pimageSrc), re-allocating the lists
void __stdcall TransferLinkerSwitchValues(IMAGE* pimageDst, IMAGE* pimageSrc)
{
    IMG_sw(pimageDst) = IMG_sw(pimageSrc);
    FLD(int, pimageDst, 0x40) = FLD(int, pimageSrc, 0x40);
    FLD(int, pimageDst, 0x44) = FLD(int, pimageSrc, 0x44);
    FLD(int, pimageDst, 0x48) = FLD(int, pimageSrc, 0x48);
    FLD(int, pimageDst, 0x4c) = FLD(int, pimageSrc, 0x4c);
    FLD(int, pimageDst, 0x50) = FLD(int, pimageSrc, 0x50);
    memcpy((char*)pimageDst + 0x54, (char*)pimageSrc + 0x54, 0xf0);
    IMG_swf(pimageDst) = IMG_swf(pimageSrc);
    FLD(int, pimageDst, 0x20c) = 0;
    FLD(int, pimageDst, 0x208) = 0;
    FLD(int, pimageDst, 0x210) = 0;
    FLD(int, pimageDst, 0x214) = 0;
    FLD(int, pimageDst, 0x228) = 0;
    FLD(int, pimageDst, 0x224) = 0;
    FLD(int, pimageDst, 0x22c) = 0;
    if (FLD(void*, pimageSrc, 0x204) != NULL)
        FLD(char*, pimageDst, 0x204) = Strdup(FLD(const char*, pimageSrc, 0x204));
    FLD(char, pimageDst, 0x244) = FLD(char, pimageSrc, 0x244);

    if (FLD(char, pimageSrc, 0x15b) == 0) {
        for (void** pdl = FLD(void**, pimageSrc, 0x248); pdl != NULL; pdl = (void**)*pdl) {
            unsigned int fl = (unsigned int)pdl[2];
            if ((fl & 8) != 0)
                MakeDefaultLib((const unsigned short*)pdl[1], (LIBS*)pimageDst);
            else if ((fl & 4) != 0)
                NoDefaultLib((const unsigned short*)pdl[1], (LIBS*)pimageDst);
            else
                ExcludeLib((const unsigned short*)pdl[1], (LIBS*)pdl[3], (MOD*)pimageDst);
        }
    }

    // /INCLUDE symbols: look each one up in the new image's symbol table, push on its list
    for (void** pnode = FLD(void**, pimageSrc, 0x208); pnode != NULL; pnode = (void**)pnode[1]) {
        EXTERNAL* pext = ((ST*)pnode[0])->LookupExternSz(FLD(const char*, pimageDst, 0x250), NULL, 0);
        void** pnodeNew = (void**)Malloc(8);
        pnodeNew[0] = pext;
        pnodeNew[1] = FLD(void*, pimageDst, 0x208);
        FLD(void**, pimageDst, 0x208) = pnodeNew;
    }

    // section-name, delay-load and merge lists
    UTF8_ARGUMENT_LIST* puarg = (UTF8_ARGUMENT_LIST*)SectionNames.pnodeFirst;
    for (unsigned int i = 0; i < SectionNames.cnode; i++) {
        AddUtf8ArgToListOnHeap((UTF8_NAME_LIST*)((char*)pimageDst + 0x20c), puarg);
        puarg = FLD(UTF8_ARGUMENT_LIST*, puarg, 0x10);
    }
    ARGUMENT_LIST* parg = (ARGUMENT_LIST*)g_pdti->nlDll.pnodeFirst;
    for (unsigned int i = 0; i < g_pdti->nlDll.cnode; i++) {
        AddArgToListOnHeap((NAME_LIST*)((char*)pimageDst + 0x218), parg);
        parg = FLD(ARGUMENT_LIST*, parg, 0xc);
    }
    if (MergeSwitches.cnode != 0) {
        parg = (ARGUMENT_LIST*)MergeSwitches.pnodeFirst;
        for (unsigned int i = 0; i < MergeSwitches.cnode; i++) {
            AddArgToListOnHeap((NAME_LIST*)((char*)pimageDst + 0x224), parg);
            parg = FLD(ARGUMENT_LIST*, parg, 0xc);
        }
    }

    if ((IMG_swf(pimageSrc).flags & 0x20000) != 0) {
        FLD(int, pimageDst, 0x258) = FLD(int, pimageSrc, 0x258);
        FLD(int, pimageDst, 0x25c) = FLD(int, pimageSrc, 0x25c);
        FLD(int, pimageSrc, 0x260) = FLD(int, pimageDst, 0x260);
    }

    // alternate names: re-add each (and free the old node)
    void* pnodeAlt = FLD(void*, pimageSrc, 0x230);
    FLD(int, pimageDst, 0x230) = 0;
    while (pnodeAlt != NULL) {
        AddAlternateName(pimageDst, FLD(const char*, pnodeAlt, 0), FLD(const char*, pnodeAlt, 4),
                         FLD(unsigned char, pnodeAlt, 0xc) != 0);
        void* pnodeNext = FLD(void*, pnodeAlt, 8);
        HeapFree(Heap::hheap, 0, pnodeAlt);
        pnodeAlt = pnodeNext;
    }

    FLD(char, pimageDst, 0x3c3) = FLD(char, pimageSrc, 0x3c3);
    const wchar_t* szMan = FLD(const wchar_t*, pimageSrc, 0x38c);
    if (szMan != NULL)
        FLD(wchar_t*, pimageDst, 0x38c) = Strdup(szMan);

    // /MANIFESTDEPENDENCY strings: intern in the new image's table, append to its list
    for (void** pnode = FLD(void**, pimageSrc, 0x3d8); pnode != NULL; pnode = (void**)pnode[1]) {
        UniqUTF16StringTable* ptbl = (UniqUTF16StringTable*)(FLD(char*, pimageDst, 0x254) + 0x18);
        const wchar_t* sz = (const wchar_t*)ptbl->SzAdd((const unsigned short*)pnode[0], NULL);
        void** pnodeNew = (void**)Malloc(8);
        pnodeNew[0] = (void*)sz;
        pnodeNew[1] = NULL;
        if (FLD(void*, pimageDst, 0x3d8) == NULL)
            FLD(void**, pimageDst, 0x3d8) = pnodeNew;
        else
            FLD(void**, FLD(void*, pimageDst, 0x3dc), 4) = pnodeNew;
        FLD(int, pimageDst, 0x3e0)++;
        FLD(void**, pimageDst, 0x3dc) = pnodeNew;
    }
}
