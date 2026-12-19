// order.obj (link.exe 0x4857f0-0x485e70): /ORDER support: read the function-order file, move the named COMDAT
// contributions to the front of their groups, and (verbose) list the ordering. Status: order.md.
#include "link.h"

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#pragma warning(disable: 4201)

struct ST;
struct MOD { union { char _size[0xb0]; AT(0xac, unsigned short, wFlags) }; };
struct GRP;
struct SYMBOL;                                          // an EXTERNAL-like symbol: flags, name offset, pcon
struct CON {
    union {
        char _size[0x40];
        unsigned long fOrdered;                         // +0x00: 1 once placed by /ORDER
        AT(0x04, unsigned long, flags)
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x18, CON*, pconNext)                        // next in the group's contribution list
    };
    wchar_t* SzComName(wchar_t* sz, unsigned int cch) const;   // 0x429940
};
struct GRP {
    union {
        char _size[0x44];
        AT(0x10, CON*, pconFirst)
        AT(0x14, CON*, pconLast)
    };
};
struct EXT {                                            // a hash-table symbol (ELEMENT's payload)
    union {
        char _size[0x28];
        unsigned long flags;                            // 1 defined, 0x22 COMDAT/function
        AT(0x04, unsigned long, ibName)                 // offset into the string table
        AT(0x0c, unsigned long, ulImport)
        AT(0x10, struct CON*, pcon)
    };
};
struct SECGRPNODE { union { char _size[0x20]; AT(0x0c, struct CONNODE*, pconnode) AT(0x04, SECGRPNODE*, pnext) }; };
struct CONNODE {                                        // a group's list node: +0x0c next, +0x10 first symbol bucket
    union { char _size[0x30]; AT(0x0c, CONNODE*, pnext) AT(0x10, int*, pfirst) AT(0x14, int*, plast) AT(0x2a, unsigned char, fHasOrder) };
};
struct HTHDR { union { char _size[0x30]; AT(0x24, void*, pvEnumState) }; };
struct STHDR { union { char _size[0x20]; const char* pbStrings; AT(0x0c, HTHDR*, pht) }; };

class IMAGE {
    LTCG_ROOTS;
public:
    union {
        char _size[0x3d0];
        AT(0x040, unsigned short, wMachine)
        AT(0x1a4, const wchar_t*, szOrderFile)          // /ORDER:@file
        AT(0x234, SECGRPNODE*, psecList)
        AT(0x250, STHDR*, pst)
    };
private:
    void VerboseOrder();                                // 0x4857f0 (this on the stack)
public:
    void OrderSemantics();                              // 0x485ce0
};

extern bool g_fVerbose;                                 // 0x4a5e50?
extern void* g_pLtcgOrder1;                             // 0x4b2ae0
extern void* g_pLtcgOrder2;                             // 0x4b28c4
unsigned long __stdcall CConOrderLTCG(CON*** pprgpcon, unsigned long c);        // LTCG /ORDER list
void __cdecl Message(unsigned int msg, ...);                                    // 0x44d7f0?
CON* __stdcall PconICFPcon(EXT* pext);                                          // the CON an ICF-folded symbol landed in
void* __stdcall PvRealloc(void* pv, unsigned int cb);

/* end of local declarations */

// @ 0x004857f0
void IMAGE::VerboseOrder()
{
    bool fAny = false;
    bool fDecorated = (wMachine == 0x14c || wMachine == 0x1a6);      // x86/PPC-era: names carry a leading _
    HTHDR* pht = pst->pht;
    void* pvSave = pht->pvEnumState;
    void* pvNew = HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, 0x10);
    if (pvNew == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    pht->pvEnumState = pvNew;
    *(void**)((char*)pvNew + 0xc) = pvSave;
    memset(pvNew, 0, 0xc);

    ELEMENT* pel;
    while ((pel = PelementEnumerateNext_HT((HT*)pht)) != NULL) {
        EXT* pext = *(EXT**)pel;
        if (pext == NULL)
            break;
        CON* pcon = pext->pcon;
        if ((pext->flags & 1) && (pext->flags & 0x22) &&
            (pext->ulImport != 0xffffffff || !(pext->flags & 0x20)) &&
            pcon->fOrdered != 1 && (pcon->flags & 0x1e0) == 0x20) {
            if (!fAny) {
                Message(0x2340);
                StdOutPutc(L'\n');
                fAny = true;
            }
            const char* sz = pst->pbStrings + pext->ibName;
            if (fDecorated && *sz == '_')
                sz++;
            StdOutPrintf(L"        %S", sz);
            if (!((pcon->pmod->wFlags >> 11) & 1)) {
                wchar_t szMod[0x200];
                StdOutPrintf(L"\t\t; %s", pcon->SzComName(szMod, 0x200));
            }
            StdOutPutc(L'\n');
        }
    }
    if (fAny)
        StdOutPutc(L'\n');

    pht = pst->pht;
    void* pvCur = pht->pvEnumState;
    pht->pvEnumState = *(void**)((char*)pvCur + 0xc);
    HeapFree(Heap::hheap, 0, pvCur);
}

// @ 0x004859c0
unsigned long __stdcall CconOrderFile(ST* pst, CON*** pprgpcon, IMAGE* pimage, const wchar_t* szFile)
{
    unsigned long cMax = 0x40;
    CON** rgpcon = (CON**)HeapAlloc(Heap::hheap, 0, 0x1000);
    if (rgpcon == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    *pprgpcon = rgpcon;
    bool fDecorated = (pimage->wMachine == 0x14c || pimage->wMachine == 0x1a6);

    FILE* pf = _wfsopen(szFile, L"rt,ccs=unicode", _SH_DENYWR);
    if (pf == NULL)
        Fatal(NULL, 0x450, szFile);
    wchar_t* wszBuf = (wchar_t*)HeapAlloc(Heap::hheap, 0, 0x1200);
    if (wszBuf == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);

    unsigned long c = 0;
    while (fgetws(wszBuf + 2, 0x8ff, pf) != NULL) {
        wchar_t* wsz = wszBuf + 2;
        while (*wsz == L' ' || *wsz == L'\t')
            wsz++;
        // cut at a comment or newline and trim trailing blanks
        wchar_t* pEnd = wsz;
        for (wchar_t* p = wsz; *p != L'\0'; p++) {
            if (*p == L'\n' || *p == L'\r' || *p == L';') {
                *p = L'\0';
                break;
            }
            if (*p != L' ' && *p != L'\t')
                pEnd = p + 1;
        }
        *pEnd = L'\0';
        if (*wsz == L'\0')
            continue;
        if (fDecorated && *wsz != L'?' && *wsz != L'@') {
            wsz--;
            *wsz = L'_';
        }
        char* szUtf8 = SzUtf8Dup(wsz);
        ELEMENT* pel = PelementLookup_HT(szUtf8, (HT*)pst, true, NULL, NULL);
        EXT* pext = pel ? *(EXT**)pel : NULL;
        HeapFree(Heap::hheap, 0, szUtf8);

        if (pext == NULL || !(pext->flags & 1)) {
            Warning(NULL, 0xfc5, wsz);              // not found
        } else if (wcsncmp(wsz, L"__imp_", 6) == 0 || *wsz == 0x7f ||
                   wcsncmp(wsz, L"__IMPORT_DESCRIPTOR_", 0x14) == 0 ||
                   wcscmp(wsz, L"__NULL_IMPORT_DESCRIPTOR") == 0) {
            Warning(NULL, 0xfe1, wsz);              // not orderable
        } else if (!(pext->flags & 0x22)) {
            if (!(pext->flags & 0x40c0))
                Warning(NULL, 0xfe1, wsz);
        } else {
            PconICFPcon(pext)->pgrp;                // (the group's COMDAT flag)
            *((unsigned char*)PconICFPcon(pext)->pgrp + 0x2a) = 1;
            if (PconICFPcon(pext)->fOrdered == 1)
                Warning(NULL, 0x1001, wsz);         // listed twice
            PconICFPcon(pext)->fOrdered = 1;
            (*pprgpcon)[c++] = PconICFPcon(pext);
            if (c == cMax) {
                cMax *= 2;
                *pprgpcon = (CON**)PvRealloc(*pprgpcon, cMax * sizeof(CON*));
            }
        }
    }
    fclose(pf);
    HeapFree(Heap::hheap, 0, wszBuf);
    return c;
}

// @ 0x00485ce0
void IMAGE::OrderSemantics()
{
    if (szOrderFile == NULL && !(g_pLtcgOrder1 != NULL && g_pLtcgOrder2 != NULL))
        return;
    if (g_fVerbose) {
        StdOutPutc(L'\n');
        Message(0x233e);
    }
    CON** rgpcon = NULL;
    unsigned long c = 0;
    if (szOrderFile != NULL)
        c = CconOrderFile((ST*)pst, &rgpcon, this, szOrderFile);
    if (g_pLtcgOrder1 != NULL && g_pLtcgOrder2 != NULL)
        c = CConOrderLTCG(&rgpcon, c);

    // detach the ordered contributions from each group's list
    for (SECGRPNODE* psg = psecList; psg != NULL; psg = psg->pnext) {
        for (CONNODE* pn = psg->pconnode; pn != NULL; pn = pn->pnext) {
            if (!pn->fHasOrder)
                continue;
            int** ppLink = &pn->pfirst;
            int* pLast = NULL;
            for (int* p = pn->pfirst; p != NULL; p = (int*)p[6]) {
                if (*p == 0) {                      // not ordered: keep
                    *ppLink = p;
                    ppLink = (int**)(p + 6);
                    pLast = p;
                }
            }
            *ppLink = NULL;
            pn->plast = pLast;
        }
    }
    if (g_fVerbose)
        VerboseOrder();

    // re-insert the ordered contributions at the front, last first
    while (c != 0) {
        CON* pcon = rgpcon[--c];
        if (pcon->fOrdered != 0) {
            pcon->fOrdered = 0;
            pcon->pconNext = pcon->pgrp->pconFirst;
            pcon->pgrp->pconFirst = pcon;
            if (pcon->pgrp->pconLast == NULL)
                pcon->pgrp->pconLast = pcon;
        }
    }
    HeapFree(Heap::hheap, 0, rgpcon);
    if (g_fVerbose)
        Message(0x233f);
}
