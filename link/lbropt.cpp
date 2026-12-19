// lbropt.obj (link.exe 0x45e460-0x45fb2f): the IA64 long-branch optimizer. When the final code section is bigger
// than a branch can reach (16 MB), LayoutCode measures it, CollectLongBranch gathers the branches that cannot
// reach their targets (from the records CollectLongBranchRecord was handed during pass 2), EliminateLongBranch
// drops the ones the stubs make reachable, and GenerateLBR creates the long-branch-region contributions (stubs)
// between the code contributions. Plus the Array<> / Map<> template instances this module owns. 34 functions.
// Status: lbropt.md.
#include "link.h"
#include <stdlib.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#pragma warning(disable: 4201)

/* local declarations: to merge into the shared headers */

// A field at a byte offset: `AT(0x10, unsigned long, cb)` is `unsigned long cb;` at +0x10 (see image.cpp).
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;

struct SEC; struct GRP; struct CON; struct MOD; struct EXTERNAL; struct ST;
struct TkEmitTCEInfo; struct TKMOD; struct WEAK_DEFAULT;
class IMAGE;

struct SEC {                            // a section of the image
    union {
        char _size[0x48];
        AT(0x04, SEC*, psecNext)
        AT(0x0c, GRP*, pgrpHead)
        AT(0x2c, unsigned long, flags)  // 0x800 discarded; (flags & 0x1e0) == 0x20: code
        AT(0x34, unsigned long, cbAlign)
    };
};
struct GRP {                            // a group of contributions inside a section
    union {
        char _size[0x44];
        AT(0x08, SEC*, psec)
        AT(0x0c, GRP*, pgrpNext)
        AT(0x10, CON*, pconHead)
        AT(0x14, CON*, pconTail)
        AT(0x28, unsigned short, cbAlign)
    };
};
struct CON {                            // a contribution (0x40 bytes)
    union {
        char _size[0x40];
        AT0(unsigned long, rva)
        AT(0x04, unsigned long, flags)  // 8: no alignment; 0x800 discarded; 0x2000 selected; 0x4000 skipped; 0xf00000: alignment
        AT(0x08, unsigned long, cb)
        AT(0x0c, unsigned long, cLongBr)    // [I] long-branch candidates in the contribution (summed by LayoutCode)
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x18, CON*, pconNext)
    };
    void __cdecl Fatal(unsigned int msg, ...) const;      // 0x4292b0
};
struct MOD {
    union {
        char _size[0xc4];
        AT(0x9c, CON*, rgcon)           // the module's contributions (0x40 bytes each)
        AT(0xb8, void*, pobj)           // its object-file COM interface
    };
};
struct EXTERNAL {
    union {
        char _size[0x30];
        AT(0x08, unsigned long, ibValue)
    };
};
struct ST {
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ul);    // 0x495230
};
class IMAGE {
public:
    union {
        char _size[1000];
        AT(0x40, unsigned short, wMachine)
        AT(0x74, unsigned long, cbSecAlign)     // ImgOptHdr.SectionAlignment
        AT(0x162, bool, fSelective)
        AT(0x234, SEC*, psecHead)
        AT(0x250, ST*, pst)
    };
};

template<class T> class Array {
public:
    T* rg;                              // 0x00
    unsigned int c;                     // 0x04 elements in use
    unsigned int cMax;                  // 0x08 allocated
    int setSize(unsigned int cNew);
    int append(const T& t);
    void clear(void);
};
struct LongBranch; struct LongBranchTarget; struct LongBranchRecord;
template<> int Array<LongBranch>::append(const LongBranch&);
template<> void Array<LongBranch>::clear(void);
template<> int Array<LongBranchTarget>::append(const LongBranchTarget&);
template<> void Array<LongBranchTarget>::clear(void);
template<> int Array<LongBranchRecord>::setSize(unsigned int);
template<> int Array<LongBranch>::setSize(unsigned int);
template<> int Array<LongBranchTarget>::setSize(unsigned int);
template<> int Array<unsigned long>::setSize(unsigned int);         // image.obj 0x457d50 (also the 4-byte Map arrays)
template<> int Array<unsigned int>::setSize(unsigned int);

class ISet : public Array<unsigned long> {
    int ensureRoomFor(unsigned int i);  // 0x422a00 (private)
    template<class K, class V, class H> friend class Map;
};

template<class K, class V, class H> class Map;
template<class K, class V, class H> class EnumMap {
public:
    EnumMap(Map<K, V, H>& m) : pmap(&m), i(-1) {}
    virtual int next(void);
    Map<K, V, H>* pmap;                 // 0x04
    int i;                              // 0x08
};

template<class K, class V, class H> class Map {
public:
    Array<K> keys;                      // 0x00
    Array<V> vals;                      // 0x0c
    ISet present;                       // 0x18
    ISet deleted;                       // 0x24
    unsigned int cEntries;              // 0x30
    Map() {
        keys.rg = (K*)PvAllocInl(sizeof(K)); keys.cMax = 1; keys.c = 1;
        vals.rg = (V*)PvAllocInl(sizeof(V)); vals.cMax = 1; vals.c = 1;
        present.rg = 0; present.c = 0; present.cMax = 0;
        deleted.rg = 0; deleted.c = 0; deleted.cMax = 0;
        cEntries = 0;
    }
    ~Map() {
        if (deleted.rg) HeapFree(Heap::hheap, 0, deleted.rg);
        if (present.rg) HeapFree(Heap::hheap, 0, present.rg);
        if (vals.rg) HeapFree(Heap::hheap, 0, vals.rg);
        if (keys.rg) HeapFree(Heap::hheap, 0, keys.rg);
    }
    int map(K k, V* pv) const;
    int add(K k, V v);
    int transfer(K k, V* pv);
    void swap(Map<K, V, H>& other);
protected:
    int find(K k, unsigned int* pi) const;
    int grow(void);
};

template<class A, int B, int C> class LHashClass2 {};
template<class T> class HashClassCRC {};
class RvaTargetHashClass {              // the hash of the long-branch target map: bundle address / 16
public:
    static unsigned int hash(unsigned long rva) { return rva >> 4; }
};

struct LongBranch {                     // one branch that must be redirected through a stub
    unsigned long ibSrc;                // 0x00 address of the branch's bundle
    unsigned long itarget;              // 0x04 index in the LongBranchTarget array
};
struct LongBranchTarget {               // a distinct branch target
    unsigned long rva;                  // 0x00 target address (bundle aligned)
    unsigned long cRef;                 // 0x04 branches using it
};
struct LongBranchRecord {               // collected while relocations are processed (CollectLongBranchRecord)
    CON* pcon;                          // 0x00 contribution holding the branch
    unsigned long ibSrc;                // 0x04 offset of the branch in its contribution
    int iAddend;                        // 0x08 [I] target offset (or the target symbol's value once resolved)
    union {
        char* szSym;                    // 0x0c target symbol name (types 2, 0x69), Strdup'd
        int isec;                       // 0x0c target contribution index (types 3, 6, 7)
    };
    unsigned char type;                 // 0x10 relocation type
};

class CTickCount {                      // phase timer (incr.obj uses the same class)
public:
    unsigned long dwStart;              // 0x00
    unsigned long dwLast;               // 0x04
    FILE* pfile;                        // 0x08
    const wchar_t* szTag;               // 0x0c
    int cLaps;                          // 0x10
    bool fEnabled;                      // 0x14
    CTickCount(FILE* pf, CTickCount* ptic, const wchar_t* szLabel);     // 0x4299f0
    ~CTickCount();                                                      // 0x429a30
    bool LapTime(const wchar_t* szTag, const wchar_t* szUnused);        // 0x457e90
    void FinalTime(void);                                               // 0x429a30 (same code as ~CTickCount)
};
extern CTickCount ticCounter;                           // 0x4b2db4

// file-local data of lbropt.obj (no public name; address in the comment)
static Array<LongBranchRecord> g_rgLBRecord;            // 0x4b2d90
static Array<LongBranch> g_rgLB;                        // 0x4b2d9c
static Array<LongBranchTarget> g_rgLBT;                 // 0x4b2da8

// other modules' functions (mangled as their definers)
unsigned long RvaAlign(unsigned long rva, unsigned long flags);                 // 0x492ce0 (flags 0x500000: 16 bytes)
CON* PconCreateLBR(IMAGE* pimage, GRP* pgrp, unsigned long cbLBR, unsigned long cStubs, unsigned long);   // 0x465f00
CON* PconICFPcon(CON* pcon);                                                    // 0x421810

// ---------------------------------------------------------------------------------------------------------

// @ 0x0045e460
int __cdecl FRvaSourceCmp(const void* pv1, const void* pv2)
{
    return *(const int*)pv1 - *(const int*)pv2;
}

// @ 0x0045e470 regs: ecx=isym edx=type (pcon, preloc, iAddend, sz on the stack)
void CollectLongBranchRecord(CON* pcon, unsigned char type, _IMAGE_RELOCATION* preloc, int iAddend, const char* sz,
                             unsigned long isym)
{
    unsigned long ibSym = 0;
    if ((long)isym >= 0) {
        void* pobj = pcon->pmod->pobj;
        void* pcontrib = NULL;
        typedef long (__stdcall* PFNGET)(void*, unsigned long, void**);
        typedef long (__stdcall* PFNOFF)(void*, unsigned long*);
        typedef unsigned long (__stdcall* PFNREL)(void*);
        // pobj->GetContrib(index of pcon in its module + 1, &pcontrib); pcontrib->GetOffset(&ibSym); pcontrib->Release()
        if (((PFNGET)(*(void***)pobj)[0x28 / 4])(pobj, (unsigned long)(pcon - pcon->pmod->rgcon) + 1, &pcontrib) < 0)
            pcon->Fatal(0x4d4);
        if (((PFNOFF)(*(void***)pcontrib)[0x40 / 4])(pcontrib, &ibSym) < 0)
            pcon->Fatal(0x4d4);
        if (pcontrib != NULL)
            ((PFNREL)(*(void***)pcontrib)[8 / 4])(pcontrib);
    }
    unsigned long ibSrc = *(unsigned long*)preloc - ibSym;           // reloc VirtualAddress
    char* szCopy;
    switch (type) {
    case 2:
    case 0x69:
        szCopy = SzDup(sz);
        break;
    case 3:
    case 6:
    case 7:
        szCopy = (char*)isym;
        break;
    default:
        szCopy = NULL;
        break;
    }
    if (g_rgLBRecord.setSize(g_rgLBRecord.c + 1)) {
        LongBranchRecord* prec = &g_rgLBRecord.rg[g_rgLBRecord.c - 1];
        prec->pcon = pcon;
        prec->ibSrc = ibSrc;
        prec->iAddend = iAddend;
        prec->szSym = szCopy;
        prec->type = type;
    }
}

// @ 0x0045e620
unsigned long LayoutCode(IMAGE* pimage, unsigned long cbReach, unsigned long cbLBR, unsigned long* pcLB,
                         unsigned long* pcRegions)
{
    unsigned long cbTotal = 0;
    unsigned long rvaBatch = 0;
    unsigned long rva = 0;
    bool fSeen = false;
    SEC* psec = NULL;

    *pcLB = 0;
    *pcRegions = 0;
    for (;;) {
        for (;;) {
            do {
                SEC* psecNext = psec ? psec->psecNext : pimage->psecHead;
                if (psecNext == NULL)
                    return rva;
                psec = psecNext;
            } while (psec->flags & 0x800);
            if ((psec->flags & 0x1e0) == 0x20)
                break;
            if (fSeen) {
                for (;;) {
                    SEC* psecNext = psec ? psec->psecNext : pimage->psecHead;
                    if (psecNext == NULL)
                        break;
                    psec = psecNext;
                    if ((psec->flags & 0x1e0) == 0x20)
                        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
                }
                return rva;
            }
        }
        fSeen = true;
        rva = ((rva - 1) / pimage->cbSecAlign + 1) * pimage->cbSecAlign;
        if (psec->cbAlign != 0)
            rva = ((rva - 1) / psec->cbAlign + 1) * psec->cbAlign;
        GRP* pgrp = NULL;
        for (;;) {
            pgrp = pgrp ? pgrp->pgrpNext : psec->pgrpHead;
            if (pgrp == NULL)
                break;
            unsigned long rvaMasked = ~(unsigned long)(pgrp->cbAlign - 1) & rva;
            if (rvaMasked != rva)
                rva = pgrp->cbAlign + rvaMasked;
            CON* pcon = NULL;
            for (;;) {
                pcon = pcon ? pcon->pconNext : pgrp->pconHead;
                if (pcon == NULL)
                    break;
                unsigned long fl = pcon->flags;
                if (!(fl & 0x800) && !(fl & 0x4000) && (!pimage->fSelective || (fl & 0x2000))) {
                    if (cbTotal == 0)
                        rvaBatch = rva;
                    unsigned long cLB = pcon->cLongBr;
                    cbTotal += cLB;
                    if (!(fl & 8))
                        rva = RvaAlign(rva, fl);
                    pcon->rva = rva;
                    rva = pcon->cb + rva;
                    if (pimage->wMachine != 0x200)
                        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
                    unsigned long rvaEnd = RvaAlign(rva, 0x500000);
                    if (cbReach < (cbTotal * cbLBR - rvaBatch) + rvaEnd) {
                        *pcLB += cbTotal - cLB;
                        rvaBatch = pcon->rva;
                        cbTotal = pcon->cLongBr;
                        *pcRegions += 1;
                    }
                }
            }
        }
        if (cbTotal != 0) {
            *pcLB += cbTotal;
            cbTotal = 0;
            *pcRegions += 1;
        }
    }
}

// @ 0x0045e840 regs: ecx=cRegions edi=pimage
void CollectLongBranch(IMAGE* pimage, unsigned long cbLBR, unsigned long cRegions)
{
    Map<unsigned long, unsigned int, RvaTargetHashClass> mpTarget;      // target address -> index in g_rgLBT

    unsigned int c = g_rgLBRecord.c * 2 / 5;
    if (c < 0x20000000)
        g_rgLB.setSize(c);
    g_rgLB.setSize(0);
    unsigned int cT = cRegions / 0x32;
    if (cT < 0x20000000)
        g_rgLBT.setSize(cT);
    g_rgLBT.setSize(0);
    if ((cT == 0 || cT * 2 < 0x20000001) && mpTarget.keys.setSize(cT * 2))
        mpTarget.vals.setSize(cT * 2);

    for (unsigned int i = 0; i < g_rgLBRecord.c; i++) {
        LongBranchRecord* prec = &g_rgLBRecord.rg[i];
        CON* pcon = prec->pcon;
        if ((pcon->pgrp->psec->flags & 0x1e0) == 0x20 && !(pcon->flags & 0x800) && !(pcon->flags & 0x4000) &&
            (!pimage->fSelective || (pcon->flags & 0x2000))) {
            unsigned long rvaTarget;
            CON* pconTarget;
            switch (prec->type) {
            case 2:
            case 0x69: {
                EXTERNAL* pext = pimage->pst->LookupExternSz(prec->szSym, NULL, 0);
                HeapFree(Heap::hheap, 0, prec->szSym);
                prec->szSym = NULL;
                prec->iAddend = pext->ibValue;
                pconTarget = PconICFPcon(pcon);
                rvaTarget = pext->ibValue;
                goto fAddRva;
            }
            case 3:
            case 6:
            case 7:
                if (prec->isec >= 0) {
                    pconTarget = PconICFPcon(&pcon->pmod->rgcon[prec->isec]);
                    rvaTarget = prec->iAddend;
fAddRva:
                    if (pconTarget != NULL && !(pconTarget->flags & 0x800) &&
                        (!pimage->fSelective || (pconTarget->flags & 0x2000)))
                        rvaTarget += pconTarget->rva;
                } else {
                    rvaTarget = 0;
                }
                break;
            default:
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            }
            unsigned long ibSrc = prec->ibSrc + pcon->rva;
            unsigned long slot = ibSrc & 0xf;
            if (slot > 2)
                pcon->Fatal(0x4c9);
            unsigned long ibBundle = ibSrc - slot;
            if (rvaTarget & 0xf)
                rvaTarget &= 0xfffffff0;
            int disp = (int)(rvaTarget - ibBundle);
            int margin = (int)(cRegions * cbLBR);
            if (disp < 0)
                margin = -margin;
            if (((disp + margin + 0x1000000U) & 0xfe000000) != 0) {
                unsigned int idx;
                if (!mpTarget.map(rvaTarget, &idx)) {
                    LongBranchTarget t;
                    idx = g_rgLBT.c;
                    t.rva = rvaTarget;
                    t.cRef = 1;
                    g_rgLBT.append(t);
                    mpTarget.add(rvaTarget, idx);
                } else {
                    g_rgLBT.rg[idx].cRef++;
                }
                LongBranch lb;
                lb.ibSrc = ibBundle;
                lb.itarget = idx;
                g_rgLB.append(lb);
            }
        }
    }
    if (g_rgLBRecord.rg != NULL) {
        HeapFree(Heap::hheap, 0, g_rgLBRecord.rg);
        g_rgLBRecord.rg = NULL;
    }
    g_rgLBRecord.cMax = 0;
    g_rgLBRecord.c = 0;
}

// @ 0x0045ebf0
unsigned long EliminateLongBranch(unsigned long cbLBR, unsigned long cRegions)
{
    unsigned long cTargets = g_rgLBT.c;
    unsigned int n = cTargets * cRegions;
    if (g_rgLB.c <= n)
        n = g_rgLB.c;
    int cbMargin = n * cbLBR;
    unsigned int cLB = g_rgLB.c;
    unsigned int cRemoved;
    do {
        unsigned int i = 0;
        cRemoved = 0;
        if (cLB == 0)
            return cTargets;
        unsigned int cMargin = cTargets * cRegions;
        do {
            LongBranchTarget* pt = &g_rgLBT.rg[g_rgLB.rg[i].itarget];
            int disp = pt->rva - g_rgLB.rg[i].ibSrc;
            int margin = cbMargin;
            if (disp < 0)
                margin = -cbMargin;
            if (((disp + margin + 0x1000000U) & 0xfe000000) == 0) {
                pt->cRef--;
                cLB = g_rgLB.c;
                if (pt->cRef == 0) {
                    cTargets--;
                    cMargin -= cRegions;
                }
                g_rgLB.rg[i] = g_rgLB.rg[cLB - 1];
                if (g_rgLB.c - 1 < 0x20000000)
                    g_rgLB.setSize(g_rgLB.c - 1);
                unsigned int m = cMargin;
                if (g_rgLB.c <= cMargin)
                    m = g_rgLB.c;
                cbMargin = m * cbLBR;
                cRemoved++;
                cLB = g_rgLB.c;
            } else {
                i++;
            }
        } while (i < cLB);
    } while (cRemoved != 0);
    return cTargets;
}

// @ 0x0045ed10 regs: ebx=pbm (the bitmap), iFirst iLimit cw rvaLimit cbSlack on the stack
unsigned long CountUniqueTargets(unsigned long iFirst, unsigned long iLimit, unsigned long* pbm, unsigned long cw,
                                 unsigned long rvaLimit, unsigned long cbSlack)
{
    memset(pbm, 0, cw * 4);
    for (; iFirst < iLimit; iFirst++) {
        unsigned int it = g_rgLB.rg[iFirst].itarget;
        unsigned int rvaT = g_rgLBT.rg[it].rva;
        if (rvaT < rvaLimit) {
            int disp = rvaT - g_rgLB.rg[iFirst].ibSrc;
            unsigned long margin = cbSlack;
            if (disp < 0)
                margin = -(long)cbSlack;
            if (((disp + margin + 0x1000000) & 0xfe000000) == 0)
                continue;
        }
        unsigned long w = pbm[it >> 5];
        unsigned long bit = 1u << (it & 0x1f);
        if ((bit & w) == 0)
            pbm[it >> 5] = w | bit;
    }
    unsigned long cUnique = 0;
    for (unsigned long i = 0; i < cw; i++) {
        unsigned int v = pbm[i];
        v = v - ((v >> 1) & 0x55555555);
        v = ((v >> 2) & 0x33333333) + (v & 0x33333333);
        v = ((v >> 4) & 0x0f0f0f0f) + (v & 0x0f0f0f0f);
        v = v + (v >> 8);
        cUnique += ((v >> 16) + v) & 0xff;
    }
    return cUnique;
}

// @ 0x0045ee00
void GenerateLBR(IMAGE* pimage, unsigned long cbReach, unsigned long cbLBR)
{
    unsigned long cw = (g_rgLBT.c + 0x1f) >> 5;
    unsigned long* pbm = (unsigned long*)PvAllocInl(cw * 4);
    unsigned long iCur = 0;             // first branch not yet assigned to a region's end
    unsigned long iFirst = 0;           // first branch of the pending region
    unsigned long rva = 0;
    SEC* psec = NULL;

    for (;;) {
        do {
            psec = psec ? psec->psecNext : pimage->psecHead;
            if (psec == NULL)
                goto fDone;
        } while ((psec->flags & 0x800) || (psec->flags & 0x1e0) != 0x20);
        rva = ((rva - 1) / pimage->cbSecAlign + 1) * pimage->cbSecAlign;
        if (psec->cbAlign != 0)
            rva = ((rva - 1) / psec->cbAlign + 1) * psec->cbAlign;
        GRP* pgrpLast = NULL;
        CON* pconLast = NULL;
        GRP* pgrp = NULL;
        for (;;) {
            pgrp = pgrp ? pgrp->pgrpNext : psec->pgrpHead;
            if (pgrp == NULL)
                break;
            unsigned long rvaMasked = ~(unsigned long)(pgrp->cbAlign - 1) & rva;
            if (rvaMasked != rva)
                rva = pgrp->cbAlign + rvaMasked;
            CON* pcon = NULL;
            CON* pconPrev = NULL;
            for (;;) {
                pconPrev = pcon;
                pcon = pcon ? pcon->pconNext : pgrp->pconHead;
                if (pcon == NULL) {
                    pcon = pconLast;
                    break;
                }
                unsigned long fl = pcon->flags;
                if ((fl & 0x800) || (fl & 0x4000) || (pimage->fSelective && !(fl & 0x2000)))
                    continue;
                pgrpLast = pgrp;
                pconLast = pcon;
                unsigned long rvaBefore = rva;
                if (!(fl & 8))
                    rva = RvaAlign(rva, fl);
                rva += pcon->cb;
                if (iCur == iFirst) {
                    while (iCur < g_rgLB.c && pcon->rva >= g_rgLB.rg[iCur].ibSrc)
                        iCur++;
                    if (iCur == iFirst)
                        continue;
                }
                if (pimage->wMachine != 0x200)
                    Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
                unsigned long rvaEnd = pcon->rva + pcon->cb;
                unsigned long rvaEndAligned = RvaAlign(rvaEnd, 0x500000);
                unsigned long iEnd = iCur;
                while (iEnd < g_rgLB.c && g_rgLB.rg[iEnd].ibSrc < rvaEnd)
                    iEnd++;
                if (iCur != g_rgLB.c &&
                    ((iEnd - iFirst) * cbLBR - g_rgLB.rg[iFirst].ibSrc) + rvaEndAligned <= cbReach) {
                    iCur = iEnd;
                    continue;
                }
                // the pending branches' stubs no longer reach: put the long-branch region in front of pcon
                unsigned long rvaSrcAligned = RvaAlign(pcon->rva, 0x500000);
                unsigned long rvaStub = RvaAlign(rvaBefore, 0x500000);
                unsigned long cbSlack = pconPrev ? rvaStub - pconPrev->cb - pconPrev->rva : 0;
                unsigned long cUnique = CountUniqueTargets(iFirst, iCur, pbm, cw, rvaSrcAligned, cbSlack);
                CON* pconNew = PconCreateLBR(pimage, pgrp, cbLBR, cUnique, 0);
                pconNew->pconNext = pcon;
                if (pgrp->pconHead == pcon)
                    pgrp->pconHead = pconNew;
                if (pconPrev != NULL)
                    pconPrev->pconNext = pconNew;
                if (iCur == g_rgLB.c)
                    goto fDone;
                rva = rvaStub + cUnique * cbLBR;
                if (!(pcon->flags & 8))
                    rva = RvaAlign(rva, pcon->flags);
                rva += pcon->cb;
                iFirst = iCur;
                iCur = iEnd;
            }
        }
        // end of the section: flush the pending region after its last contribution
        if (pgrpLast == NULL || pconLast == NULL)
            continue;
        {
            unsigned long rvaEnd = pconLast->cb + pconLast->rva;
            if (rvaEnd <= g_rgLB.rg[iFirst].ibSrc)
                continue;
            while (iCur < g_rgLB.c && g_rgLB.rg[iCur].ibSrc < rvaEnd)
                iCur++;
            if (pimage->wMachine != 0x200)
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            unsigned long rvaEndAligned = RvaAlign(rvaEnd, 0x500000);
            unsigned long rvaStub = RvaAlign(rva, 0x500000);
            unsigned long cUnique = CountUniqueTargets(iFirst, iCur, pbm, cw, rvaEndAligned, rvaStub - rvaEnd);
            CON* pconNew = PconCreateLBR(pimage, pgrpLast, cbLBR, cUnique, 0);
            pconNew->pconNext = NULL;
            if (pgrpLast->pconHead == NULL)
                pgrpLast->pconHead = pconNew;
            pconLast->pconNext = pconNew;
            pgrpLast->pconTail = pconNew;
            if (iCur == g_rgLB.c)
                goto fDone;
            iFirst = iCur;
            iCur = iCur + 1;
            rva = rvaStub + cUnique * cbLBR;
        }
    }
fDone:
    HeapFree(Heap::hheap, 0, pbm);
}

// @ 0x0045f210 regs: edi=pimage
void GenerateOptimizedLBR(IMAGE* pimage)
{
    if (pimage->wMachine != 0x200)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    if (g_rgLBRecord.c != 0) {
        CTickCount tc(stdout, &ticCounter, L"Final");
        unsigned long cLB, cRegions;
        unsigned long cbCode = LayoutCode(pimage, 0x1000000, 0x10, &cLB, &cRegions);
        tc.LapTime(L"Layout", NULL);
        if (cbCode > 0xffffff) {
            CollectLongBranch(pimage, 0x10, cRegions);
            tc.LapTime(L"Collect", NULL);
            EliminateLongBranch(0x10, cRegions);
            tc.LapTime(L"Eliminate", NULL);
            if (g_rgLB.c != 0) {
                qsort(g_rgLB.rg, g_rgLB.c, 8, FRvaSourceCmp);
                GenerateLBR(pimage, 0x1000000, 0x10);
                tc.LapTime(L"Generate", NULL);
                tc.FinalTime();
                g_rgLB.clear();
                g_rgLBT.clear();
            }
        }
    }
}

// ---- the module's Array<> / Map<> template instances ----

// @ 0x0045f370 regs: esi=this
template<> int Array<LongBranch>::append(const LongBranch& lb)
{
    if (c + 1 < 0x20000000) {
        if (setSize(c + 1)) {
            rg[c - 1] = lb;
            return 1;
        }
    }
    return 0;
}

// @ 0x0045f3c0
template<> void Array<LongBranch>::clear(void)
{
    if (rg != NULL) {
        HeapFree(Heap::hheap, 0, rg);
        rg = NULL;
    }
    c = 0;
    cMax = 0;
}

// @ 0x0045f3f0 regs: esi=this
template<> int Array<LongBranchTarget>::append(const LongBranchTarget& t)
{
    if (c + 1 < 0x20000000) {
        if (setSize(c + 1)) {
            rg[c - 1] = t;
            return 1;
        }
    }
    return 0;
}

// @ 0x0045f440
template<> void Array<LongBranchTarget>::clear(void)
{
    if (rg != NULL) {
        HeapFree(Heap::hheap, 0, rg);
        rg = NULL;
    }
    c = 0;
    cMax = 0;
}

// @ 0x0045f470
template<> int Array<LongBranchRecord>::setSize(unsigned int cNew)
{
    if (cNew > 0xccccccc)
        return 0;
    LongBranchRecord* pv = rg;
    unsigned int cAlloc = cMax;
    if (cMax < cNew) {
        unsigned int cGrow = (cMax * 3) >> 1;
        cAlloc = cNew;
        if (cNew <= cGrow)
            cAlloc = cGrow;
        if (cAlloc > 0xccccccc)
            cAlloc = 0xccccccc;
        unsigned long long cb = (unsigned long long)cAlloc * sizeof(LongBranchRecord);
        pv = (LongBranchRecord*)PvAllocInl((cb >> 32) ? 0xffffffffu : (unsigned int)cb);
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cMax = cAlloc;
    rg = pv;
    c = cNew;
    return 1;
}

// @ 0x0045f560
template<> int Array<LongBranch>::setSize(unsigned int cNew)
{
    LongBranch* pv = rg;
    unsigned int cAlloc = cMax;
    if (cMax < cNew) {
        unsigned int cGrow = (cMax * 3) >> 1;
        cAlloc = cNew;
        if (cNew <= cGrow)
            cAlloc = cGrow;
        if (cAlloc > 0x1fffffff)
            cAlloc = 0x1fffffff;
        unsigned long long cb = (unsigned long long)cAlloc * sizeof(LongBranch);
        pv = (LongBranch*)PvAllocInl((cb >> 32) ? 0xffffffffu : (unsigned int)cb);
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cMax = cAlloc;
    rg = pv;
    c = cNew;
    return 1;
}

// @ 0x0045f630
template<> int Array<LongBranchTarget>::setSize(unsigned int cNew)
{
    LongBranchTarget* pv = rg;
    unsigned int cAlloc = cMax;
    if (cMax < cNew) {
        unsigned int cGrow = (cMax * 3) >> 1;
        cAlloc = cNew;
        if (cNew <= cGrow)
            cAlloc = cGrow;
        if (cAlloc > 0x1fffffff)
            cAlloc = 0x1fffffff;
        unsigned long long cb = (unsigned long long)cAlloc * sizeof(LongBranchTarget);
        pv = (LongBranchTarget*)PvAllocInl((cb >> 32) ? 0xffffffffu : (unsigned int)cb);
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cMax = cAlloc;
    rg = pv;
    c = cNew;
    return 1;
}

typedef Map<unsigned long, unsigned int, RvaTargetHashClass> MapRva;

// @ 0x0045f700 regs: eax=this
template<class K, class V, class H> int Map<K, V, H>::map(K k, V* pv) const
{
    unsigned int i;
    if (find(k, &i)) {
        *pv = vals.rg[i];
        return 1;
    }
    return 0;
}
template int MapRva::map(unsigned long, unsigned int*) const;

// @ 0x0045f740 regs: eax=this
template<class K, class V, class H> int Map<K, V, H>::add(K k, V v)
{
    unsigned int i;
    if (find(k, &i)) {
        vals.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    if (i < (deleted.c << 5))
        deleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (present.ensureRoomFor(i))
        present.rg[i >> 5] |= 1u << (i & 0x1f);
    keys.rg[i] = k;
    vals.rg[i] = v;
    grow();
    return 1;
}
template int MapRva::add(unsigned long, unsigned int);

// @ 0x0045f800 regs: esi=this
template<class K, class V, class H> int Map<K, V, H>::find(K k, unsigned int* pi) const
{
    unsigned int iStart = H::hash(k) % keys.c;
    unsigned int iFree = (unsigned int)-1;
    unsigned int i = iStart;
    do {
        if (i < (present.c << 5) && (present.rg[i >> 5] & (1u << (i & 0x1f)))) {
            if (keys.rg[i] == k) {
                *pi = i;
                return 1;
            }
        } else {
            if (iFree == (unsigned int)-1)
                iFree = i;
            if ((deleted.c << 5) <= i || (deleted.rg[i >> 5] & (1u << (i & 0x1f))) == 0)
                break;
        }
        i = (i + 1) & -(unsigned int)(i + 1 < keys.c);
    } while (i != iStart);
    *pi = iFree;
    return 0;
}
template int MapRva::find(unsigned long, unsigned int*) const;

// @ 0x0045f8c0
template<class K, class V, class H> int Map<K, V, H>::grow(void)
{
    cEntries++;
    if (keys.c * 2 / 3 + 1 <= cEntries) {
        Map<K, V, H> mapNew;
        unsigned int cNew = keys.c * 2;
        if (((cNew / 3) & ~1u) + 2 > 0x20000000 || !mapNew.keys.setSize(cNew) || !mapNew.vals.setSize(cNew))
            return 0;
        EnumMap<K, V, H> e(*this);
        while (e.next()) {
            if (!mapNew.transfer(keys.rg[e.i], &vals.rg[e.i]))
                return 0;
        }
        swap(mapNew);
    }
    return 1;
}
template int MapRva::grow(void);

template<class T> static void Swp(T& a, T& b) { T t = a; a = b; b = t; }

// @ 0x0045f9f0 regs: eax=this ecx=other (all 14 instances fold into one body)
template<class K, class V, class H> void Map<K, V, H>::swap(Map<K, V, H>& o)
{
    Swp(present.rg, o.present.rg); Swp(present.c, o.present.c); Swp(present.cMax, o.present.cMax);
    Swp(deleted.rg, o.deleted.rg); Swp(deleted.c, o.deleted.c); Swp(deleted.cMax, o.deleted.cMax);
    Swp(keys.rg, o.keys.rg); Swp(keys.c, o.keys.c); Swp(keys.cMax, o.keys.cMax);
    Swp(vals.rg, o.vals.rg); Swp(vals.c, o.vals.c); Swp(vals.cMax, o.vals.cMax);
    Swp(cEntries, o.cEntries);
}
// @ 0x0045f9f0
template void Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >::swap(Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >&);
// @ 0x0045f9f0
template void Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::swap(Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >&);
// @ 0x0045f9f0
template void MapRva::swap(MapRva&);
// @ 0x0045f9f0
template void Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::swap(Map<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<CON*, CON*, LHashClass2<void*, 7, 3> >::swap(Map<CON*, CON*, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<CON*, MOD*, LHashClass2<void*, 7, 3> >::swap(Map<CON*, MOD*, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::swap(Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<CON*, const char*, LHashClass2<void*, 7, 3> >::swap(Map<CON*, const char*, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >::swap(Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::swap(Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::swap(Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<EXTERNAL*, unsigned __int64, LHashClass2<void*, 7, 3> >::swap(Map<EXTERNAL*, unsigned __int64, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<MOD*, unsigned long, LHashClass2<void*, 7, 3> >::swap(Map<MOD*, unsigned long, LHashClass2<void*, 7, 3> >&);
// @ 0x0045f9f0
template void Map<MOD*, Array<CON*>*, LHashClass2<void*, 7, 3> >::swap(Map<MOD*, Array<CON*>*, LHashClass2<void*, 7, 3> >&);

// @ 0x0045fa90 regs: eax=this
template<class K, class V, class H> int Map<K, V, H>::transfer(K k, V* pv)
{
    unsigned int i;
    if (find(k, &i))
        return 0;
    if (i < (deleted.c << 5))
        deleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (present.ensureRoomFor(i))
        present.rg[i >> 5] |= 1u << (i & 0x1f);
    keys.rg[i] = k;
    vals.rg[i] = *pv;
    grow();
    return 1;
}
template int MapRva::transfer(unsigned long, unsigned int*);
