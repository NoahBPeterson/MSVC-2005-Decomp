// hash.obj (link.exe 0x44e6a0-0x44ead1): linear-hashing string table (HT) over caller-owned elements, the key
// string of an element coming from HT::pfnSz. Status: hash.md.
#include "link.h"

// link.exe calls every hash.obj function out of line (its many callers keep LTCG from inlining them); our
// probe has few callers, so inlining is off for the whole module (forceinline copies still inline).
#pragma inline_depth(0)

// 0x0044e6a0 regs: eax=c ecx=pht, pplheapv on the stack (cb: every caller passes sizeof(void*), folded)
void* AllocHeap_HT(HT* pht, LHEAPV** pplheapv, unsigned long c, unsigned long cb)
{
    if (pht->fIlk)
        return PvCallocInl(c * cb);
    return PvAllocVirtHeap(pplheapv, c * cb);
}

// 0x0044e710 regs: esi=ppht (every caller passes 0x400, 0x80, SzFromExternal, 0: folded)
void Init_HT(HT** ppht, unsigned long cbucket, unsigned long cblk, const char* (__stdcall* pfnSz)(void*, void*),
             unsigned short flags)
{
    *ppht = (HT*)PvCallocInl(sizeof(HT));
    (*ppht)->cbucket = cbucket;
    (*ppht)->cbucketMod = cbucket;
    (*ppht)->ibucketSplit = 0;
    (*ppht)->cexpand = 0;
    (*ppht)->penum = NULL;
    (*ppht)->cbucketBlk = cbucket;
    (*ppht)->cblk = cblk;
    (*ppht)->pfnSz = pfnSz;
    (*ppht)->flags = 0;
    (*ppht)->flags |= flags;
    (*ppht)->plheapv = NULL;
    (*ppht)->fIlk = fINCR;
    (*ppht)->rgrgpelement = (ELEMENT***)AllocHeap_HT(*ppht, &(*ppht)->plheapv, cblk, sizeof(void*));
    (*ppht)->rgrgpelement[0] = (ELEMENT**)AllocHeap_HT(*ppht, &(*ppht)->plheapv, cbucket, sizeof(void*));
}

// 0x0044e7e0 regs: edx=sz edi=pht
unsigned long UlHash_HT(const char* sz, HT* pht)
{
    unsigned long ul = 0;
    while (*sz) {
        ul = *sz * 0x40001 + ul + ((ul >> 1) ^ ul);
        sz++;
    }
    ul %= 0x1eca9d3b;
    unsigned long ibucket = ul % pht->cbucketMod;
    if (ibucket < pht->ibucketSplit)
        ibucket = ul % (pht->cbucketMod * 2);
    return ibucket;
}

// @ 0x0044e920 (static; regs: eax=pht, pvCtx on the stack): split bucket ibucketSplit into a new bucket
static void Expand_HT(HT* pht, void* pvCtx)
{
    unsigned long ibucketNew = pht->cbucketMod + pht->ibucketSplit;
    if (ibucketNew >= pht->cblk * pht->cbucketBlk) {
        pht->flags |= 1;
        return;
    }
    pht->cexpand++;
    ELEMENT*** pprgOld = &pht->rgrgpelement[pht->ibucketSplit / pht->cbucketBlk];
    unsigned long iOld = pht->ibucketSplit % pht->cbucketBlk;
    if (ibucketNew % pht->cbucketBlk == 0)
        pht->rgrgpelement[ibucketNew / pht->cbucketBlk] =
            (ELEMENT**)AllocHeap_HT(pht, &pht->plheapv, pht->cbucketBlk, sizeof(void*));
    ELEMENT*** pprgNew = &pht->rgrgpelement[ibucketNew / pht->cbucketBlk];
    unsigned long iNew = ibucketNew % pht->cbucketBlk;
    pht->ibucketSplit++;
    if (pht->ibucketSplit == pht->cbucketMod) {
        pht->cbucketMod *= 2;
        pht->ibucketSplit = 0;
    }
    pht->cbucket++;
    ELEMENT* pelement = (*pprgOld)[iOld];
    ELEMENT* pelementPrev = NULL;
    ELEMENT* pelementLast = NULL;
    (*pprgNew)[iNew] = NULL;
    while (pelement) {
        if (UlHash_HT(pht->pfnSz(pelement->pv, pvCtx), pht) == ibucketNew) {
            if (pelementLast == NULL)
                (*pprgNew)[iNew] = pelement;
            else
                pelementLast->pelementNext = pelement;
            if (pelementPrev == NULL)
                (*pprgOld)[iOld] = pelement->pelementNext;
            else
                pelementPrev->pelementNext = pelement->pelementNext;
            pelementLast = pelement;
            pelement = pelement->pelementNext;
            pelementLast->pelementNext = NULL;
        } else {
            pelementPrev = pelement;
            pelement = pelement->pelementNext;
        }
    }
}

// 0x0044e840 regs: ebx=sz esi=pht
ELEMENT* PelementLookup_HT(const char* sz, HT* pht, bool fCreate, void* pvCtx, bool* pfNew)
{
    if (pht->celement * 16 / pht->cbucket > 0x30)
        Expand_HT(pht, pvCtx);
    unsigned long ibucket = UlHash_HT(sz, pht);
    ELEMENT** ppelement = &pht->rgrgpelement[ibucket / pht->cbucketBlk][ibucket % pht->cbucketBlk];
    for (ELEMENT* pelement = *ppelement; pelement; pelement = pelement->pelementNext) {
        if (strcmp(sz, pht->pfnSz(pelement->pv, pvCtx)) == 0)
            return pelement;
    }
    if (!fCreate)
        return NULL;
    *pfNew = true;
    ELEMENT* pelement = pht->fIlk ? (ELEMENT*)Malloc(sizeof(ELEMENT))
                                  : (ELEMENT*)PvAllocVirtHeap(&pht->plheapv, sizeof(ELEMENT));
    pelement->pv = NULL;
    pelement->pelementNext = NULL;
    pelement->pelementNext = *ppelement;
    *ppelement = pelement;
    pht->celement++;
    return pelement;
}

// 0x0044ea60 regs: ecx
ELEMENT* PelementEnumerateNext_HT(HT* pht)
{
    HTENUM* penum = pht->penum;
    if (penum->celement >= pht->celement)
        return NULL;
    ELEMENT* pelement = penum->pelement;
    if (pelement) {
        penum->pelement = pelement->pelementNext;
        pht->penum->celement++;
        return pelement;
    }
    while (penum->ibucket < pht->cbucket) {
        unsigned long ibucket = penum->ibucket++;
        pelement = pht->rgrgpelement[ibucket / pht->cbucketBlk][ibucket % pht->cbucketBlk];
        if (pelement) {
            pht->penum->celement++;
            pht->penum->pelement = pelement->pelementNext;
            return pelement;
        }
        penum = pht->penum;
    }
    return NULL;
}
#pragma inline_depth()
