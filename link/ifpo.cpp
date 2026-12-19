// ifpo.obj (link.exe 0x455f10-0x45645a): incremental FPO (frame pointer omission) records: collect the new
// _FPO_DATA records of the modules being relinked (FPOInit/FPOAddFpo), then merge them, sorted by start offset, with
// the records kept from the previous link, dropping those of deleted modules (FPOUpdate). Status: ifpo.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

// the FPO table kept in the incremental database (FPOI): the records and, parallel to them, the id of the module each
// came from
struct FPOI {
    unsigned long cfpo;                 // 0x00 records in use (0: none yet)
    unsigned long cfpoMax;              // 0x04 capacity of the arrays
    _FPO_DATA* rgfpo;                   // 0x08 the records, sorted by ulOffStart
    unsigned long* rgmod;               // 0x0c module id of each record
};

class ISet {                            // a bit set (cmaptoken.obj's ISet)
public:
    unsigned long* rg;                  // 0x00
    unsigned int cdw;                   // 0x04
    unsigned int cdwMax;                // 0x08
};
extern ISet g_isetDeletedMods;          // 0x4b2d84 the modules removed from the incremental image

/* end of local declarations */

// the records collected by FPOAddFpo for this link (all file statics)
static unsigned long s_cfpoMax;                 // 0x4b2144 capacity
static unsigned long s_cfpo;                    // 0x4b2850 collected so far
static _FPO_DATA* s_rgfpo;                      // 0x4b285c the records
static unsigned long* s_rgmod;                  // 0x4b2858 module id of each
static unsigned long* s_rgidx;                  // 0x4b2854 indexes into the two, sorted by FPOUpdate

// a zero-initialized (flags 8) or plain array allocation with the overflow limit of its element size
#define ALLOC_ARRAY(pv, flags, c, limit, cb) \
    do { \
        (pv) = ((c) < (limit)) ? HeapAlloc(Heap::hheap, (flags), (c) * (cb)) : NULL; \
        if ((pv) == NULL) \
            Fatal(NULL, LNK_OUTOFMEMORY); \
    } while (0)

// @ 0x00455f10 regs: eax=cfpo
bool __stdcall FPOInit(unsigned long cfpo)
{
    if (cfpo == 0)
        return true;
    s_cfpoMax = cfpo;
    void* pv;
    ALLOC_ARRAY(pv, HEAP_ZERO_MEMORY, cfpo, 0x10000000, sizeof(_FPO_DATA));
    s_rgfpo = (_FPO_DATA*)pv;
    ALLOC_ARRAY(pv, HEAP_ZERO_MEMORY, s_cfpoMax, 0x3fffffff, sizeof(unsigned long));
    s_rgmod = (unsigned long*)pv;
    ALLOC_ARRAY(pv, 0, s_cfpoMax, 0x3fffffff, sizeof(unsigned long));
    s_rgidx = (unsigned long*)pv;
    for (unsigned long i = 0; i < s_cfpoMax; i++)
        s_rgidx[i] = i;
    return true;
}

// @ 0x00455fd0 regs: eax=cfpo ecx=pfpo ebx=mod
bool __stdcall FPOAddFpo(unsigned long cfpo, _FPO_DATA* pfpo, unsigned long mod)
{
    if (cfpo > s_cfpoMax - s_cfpo)
        return false;
    while (cfpo != 0) {
        s_rgfpo[s_cfpo] = *pfpo;
        s_rgmod[s_cfpo] = mod;
        s_cfpo++;
        pfpo++;
        cfpo--;
    }
    return true;
}

// @ 0x00456040
int __cdecl cmpifpo(const void* pa, const void* pb)
{
    return (int)s_rgfpo[*(const int*)pa].ulOffStart - (int)s_rgfpo[*(const int*)pb].ulOffStart;
}

// @ 0x00456070 regs: eax=pfpoi edi
bool __stdcall FPOUpdate(FPOI* pfpoi)
{
    qsort(s_rgidx, s_cfpo, sizeof(unsigned long), cmpifpo);
    if (pfpoi->cfpo == 0) {
        // nothing from the previous link: take the new records in order
        for (unsigned long i = 0; i < s_cfpo; i++) {
            pfpoi->rgfpo[i] = s_rgfpo[s_rgidx[i]];
            pfpoi->rgmod[i] = s_rgmod[s_rgidx[i]];
        }
        pfpoi->cfpo = s_cfpo;
    } else {
        // keep the old records of modules that are still in the image
        _FPO_DATA* rgfpoKept;
        unsigned long* rgmodKept;
        unsigned long cKept = 0;
        void* pv;
        ALLOC_ARRAY(pv, HEAP_ZERO_MEMORY, pfpoi->cfpo, 0x10000000, sizeof(_FPO_DATA));
        rgfpoKept = (_FPO_DATA*)pv;
        ALLOC_ARRAY(pv, HEAP_ZERO_MEMORY, pfpoi->cfpo, 0x3fffffff, sizeof(unsigned long));
        rgmodKept = (unsigned long*)pv;
        for (unsigned long i = 0; i < pfpoi->cfpo; i++) {
            unsigned long mod = pfpoi->rgmod[i];
            if (mod >= (g_isetDeletedMods.cdw << 5) || !(g_isetDeletedMods.rg[mod >> 5] & (1u << (mod & 0x1f)))) {
                rgfpoKept[cKept] = pfpoi->rgfpo[i];
                rgmodKept[cKept] = pfpoi->rgmod[i];
                cKept++;
            }
        }
        pfpoi->cfpo = s_cfpo + cKept;
        if (s_cfpoMax < pfpoi->cfpo) {
            HeapFree(Heap::hheap, 0, rgfpoKept);
            HeapFree(Heap::hheap, 0, rgmodKept);
            HeapFree(Heap::hheap, 0, s_rgfpo);
            HeapFree(Heap::hheap, 0, s_rgmod);
            HeapFree(Heap::hheap, 0, s_rgidx);
            return false;
        }
        // merge the kept old records with the new sorted ones
        unsigned long iOld = 0, iNew = 0, iOut = 0;
        while (iOut < pfpoi->cfpo) {
            if (iOld >= cKept) {
                while (iOut < pfpoi->cfpo) {
                    pfpoi->rgfpo[iOut] = s_rgfpo[s_rgidx[iNew]];
                    pfpoi->rgmod[iOut] = s_rgmod[s_rgidx[iNew]];
                    iOut++;
                    iNew++;
                }
                break;
            }
            if (iNew >= s_cfpo) {
                memcpy(&pfpoi->rgfpo[iOut], &rgfpoKept[iOld], (pfpoi->cfpo - iOut) * sizeof(_FPO_DATA));
                memcpy(&pfpoi->rgmod[iOut], &rgmodKept[iOld], (pfpoi->cfpo - iOut) * sizeof(unsigned long));
                break;
            }
            _FPO_DATA* pfpoNew = &s_rgfpo[s_rgidx[iNew]];
            if ((int)rgfpoKept[iOld].ulOffStart - (int)pfpoNew->ulOffStart < 0) {
                pfpoi->rgfpo[iOut] = rgfpoKept[iOld];
                pfpoi->rgmod[iOut] = rgmodKept[iOld];
                iOld++;
            } else {
                pfpoi->rgfpo[iOut] = *pfpoNew;
                pfpoi->rgmod[iOut] = s_rgmod[s_rgidx[iNew]];
                iNew++;
            }
            iOut++;
        }
        HeapFree(Heap::hheap, 0, rgfpoKept);
        HeapFree(Heap::hheap, 0, rgmodKept);
    }
    pfpoi->cfpoMax = s_cfpoMax;
    HeapFree(Heap::hheap, 0, s_rgfpo);
    HeapFree(Heap::hheap, 0, s_rgmod);
    HeapFree(Heap::hheap, 0, s_rgidx);
    return true;
}
