// irelocs.obj (link.exe 0x45db60-0x45e455): the incremental base-relocation table. The .reloc section of the output
// image is kept as page blocks (IMAGE_BASE_RELOCATION header + 16-bit entries); BASEREL_INFO remembers where each
// page's block sits in the file. InitPbri sets the table up, DeleteBaseRelocs zeroes the entries of a range that is
// being relinked (reading and rewriting the blocks in the output file), the ENM_BASE_RELOC functions enumerate the
// entries of the file's table, and UpdateBaseRelocs merges the new relocations (rgbr..pbrCur, sorted) with the old
// ones and rewrites the whole section. First draft, status: irelocs.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

struct SEC {                            // the section record; only the fields used here (see link.cpp / image.cpp)
    char _p00[0x18];
    unsigned long foAligned;            // 0x18 [C 0x45dc66] file offset of the end of the section's data
    unsigned long cb;                   // 0x1c [C 0x45e15e] size of the section
    char _p20[0x28 - 0x20];
    unsigned long foRaw;                // 0x28 [C 0x45df1a] file offset of the section
};

struct BASE_RELOC {                     // one base relocation (12 bytes); the enumerator embeds one
    unsigned short wType;               // 0x00 IMAGE_REL_BASED_*
    short swExtra;                      // 0x02
    unsigned long rva;                  // 0x04
    unsigned long ulExtra;              // 0x08 the second word of a HIGHADJ entry
};

struct BASEREL_INFO {                   // the incremental base-relocation table (IMAGE+0x35c)
    unsigned long* rgfo;                // 0x00 per page: file offset of the page's block (0: none)
    unsigned long cPages;               // 0x04
    unsigned long rvaBase;              // 0x08 first page's rva
    unsigned long cRelocs;              // 0x0c entries (16-bit) of the old table not yet merged
};

class ENM_BASE_RELOC {                  // enumerator over the base relocations stored in the output file
public:
    bool (__stdcall* pfnNext)(ENM_BASE_RELOC*);     // 0x00 FNextEnmBaseReloc
    void (__stdcall* pfnEnd)(ENM_BASE_RELOC*);      // 0x04 EndEnmBaseReloc
    BASE_RELOC reloc;                   // 0x08 the current relocation
    unsigned long rvaPage;              // 0x14 the current block's header: page rva
    unsigned long cbBlock;              // 0x18 and size
    unsigned short* pwEntries;          // 0x1c the block's entries (null between blocks)
    unsigned short iCur;                // 0x20 next entry
    unsigned short cEntries;            // 0x22
};

extern SEC* psecBaseReloc;              // 0x4a5ef8
extern BASE_RELOC* pbrCur;              // 0x4a5e8c end of the pending relocations
extern BASE_RELOC* rgbr;                // 0x4a5e90 the pending relocations, sorted by rva
extern int FileWriteHandle;             // 0x4a6238

// am.obj / deflib.obj file helpers (LTCG inlines the buffered/mapped selection into these callers)
long __stdcall FileSeek(int fd, long ib, int origin);                           // 0x4122d0
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);      // 0x412320
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                     // 0x4214b0
long __stdcall FileTell(int fd);                                                // 0x421630

/* end of local declarations */

// 0x0045db60 regs: edi=pbri
void __stdcall InitPbri(BASEREL_INFO* pbri, unsigned long cPages, unsigned long rvaBase, unsigned long cbTable)
{
    unsigned long cb = cPages * sizeof(unsigned long);
    void* pv;
    if (fINCR) {
        pv = Malloc(cb);
        memset(pv, 0, cb);
    } else {
        pv = HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cb);
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    }
    pbri->rgfo = (unsigned long*)pv;
    pbri->cPages = cPages;
    pbri->rvaBase = rvaBase & 0xfffff000;
    pbri->cRelocs = cbTable >> 1;
}

// 0x0045dbd0 regs: ebx=pbri
// zero the entries for [rva, rva + cb) in the output file's table
void __stdcall DeleteBaseRelocs(BASEREL_INFO* pbri, unsigned long rva, unsigned long cb)
{
    unsigned long ipage = ((rva & 0xfffff000) - pbri->rvaBase) >> 12;
    if (ipage >= pbri->cPages)
        return;
    while (pbri->rgfo[ipage] == 0) {
        ipage++;
        if (ipage >= pbri->cPages)
            return;
    }
    FileSeek(FileWriteHandle, pbri->rgfo[ipage], SEEK_SET);
    for (;;) {
        if ((unsigned long)FileTell(FileWriteHandle) >= psecBaseReloc->foAligned)
            return;
        unsigned long rgdw[2];                  // the block header: page rva, block size
        FileRead(FileWriteHandle, rgdw, sizeof(rgdw));
        unsigned long rvaEnd = rva + cb;
        if (rvaEnd < rgdw[0])
            return;
        unsigned long cbEntries = rgdw[1] - 8;
        unsigned short* pw = (unsigned short*)PvAllocInl(cbEntries);
        FileRead(FileWriteHandle, pw, cbEntries);
        bool fChanged = false;
        bool fPast = false;
        for (unsigned long i = 0; i < cbEntries / 2; i++) {
            unsigned long rvaEntry = (pw[i] & 0xfff) + rgdw[0];
            bool fHighAdj = (pw[i] & 0xf000) == 0x4000;        // IMAGE_REL_BASED_HIGHADJ: a second word follows
            if (fHighAdj)
                i++;
            if (rvaEntry < rva || rvaEntry >= rvaEnd) {
                if (rvaEnd < rvaEntry) {
                    fPast = true;
                    break;
                }
            } else {
                pbri->cRelocs++;
                pw[i] = 0;
                fChanged = true;
                if (fHighAdj) {
                    pw[i - 1] = 0;
                    pbri->cRelocs++;
                }
            }
        }
        if (fChanged) {
            FileSeek(FileWriteHandle, -(long)cbEntries, SEEK_CUR);
            FileWrite(FileWriteHandle, pw, cbEntries);
        }
        HeapFree(Heap::hheap, 0, pw);
        if (fPast)
            return;
    }
}

// 0x0045df00 regs: edi=penm
void __stdcall InitEnmBaseReloc(ENM_BASE_RELOC* penm);
bool __stdcall FNextEnmBaseReloc(ENM_BASE_RELOC* penm);
void __stdcall EndEnmBaseReloc(ENM_BASE_RELOC* penm);

void __stdcall InitEnmBaseReloc(ENM_BASE_RELOC* penm)
{
    penm->pfnNext = FNextEnmBaseReloc;
    penm->pfnEnd = EndEnmBaseReloc;
    FileSeek(FileWriteHandle, psecBaseReloc->foRaw, SEEK_SET);
    penm->pwEntries = NULL;
}

// 0x0045dfa0
bool __stdcall FNextEnmBaseReloc(ENM_BASE_RELOC* penm)
{
    for (;;) {
        if (penm->pwEntries != NULL) {
            unsigned short i = penm->iCur;
            unsigned short w = penm->pwEntries[i];
            penm->reloc.rva = (w & 0xfff) + penm->rvaPage;
            penm->reloc.wType = w >> 12;
            penm->iCur = i + 1;
            if (penm->reloc.wType == 4) {
                penm->reloc.ulExtra = penm->pwEntries[(unsigned short)(i + 1)];
                penm->iCur = i + 2;
            }
            if (penm->iCur == penm->cEntries) {
                HeapFree(Heap::hheap, 0, penm->pwEntries);
                penm->pwEntries = NULL;
            }
            return true;
        }
        if ((unsigned long)FileTell(FileWriteHandle) >= psecBaseReloc->foAligned || !fIncrDbFile)
            return false;
        FileRead(FileWriteHandle, &penm->rvaPage, 8);
        unsigned short cw = (unsigned short)((penm->cbBlock - 8) >> 1);
        penm->cEntries = cw;
        penm->iCur = 0;
        if (cw != 0) {
            penm->pwEntries = (unsigned short*)PvAllocInl(cw * 2);
            FileRead(FileWriteHandle, penm->pwEntries, cw * 2);
        }
    }
}

// 0x0045e120
void __stdcall EndEnmBaseReloc(ENM_BASE_RELOC* penm)
{
    if (penm->pwEntries != NULL) {
        HeapFree(Heap::hheap, 0, penm->pwEntries);
        penm->pwEntries = NULL;
    }
}

// the next stored relocation that is not an ABSOLUTE padding entry, or null at the end of the table
static BASE_RELOC* PbrNextOld(ENM_BASE_RELOC* penm)
{
    do {
        if (!FNextEnmBaseReloc(penm))
            return NULL;
    } while (penm->reloc.wType == 0);
    return &penm->reloc;
}

// 0x0045e150 regs: ebx=pbri
// merge the pending relocations (rgbr..pbrCur) into the table stored in the file and rewrite the .reloc section;
// returns the new size
unsigned long __stdcall UpdateBaseRelocs(BASEREL_INFO* pbri)
{
    unsigned char* pbOut = (unsigned char*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, psecBaseReloc->cb);
    if (pbOut == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    for (unsigned long i = 0; i < pbri->cPages; i++)
        pbri->rgfo[i] = 0;
    ENM_BASE_RELOC enm;
    InitEnmBaseReloc(&enm);
    BASE_RELOC* pbrOld = PbrNextOld(&enm);
    BASE_RELOC* pbrNew = rgbr;
    unsigned long rvaPage;
    if (pbrOld == NULL) {
        rvaPage = (rgbr == pbrCur) ? 0 : (rgbr->rva & 0xfffff000);
    } else {
        rvaPage = pbrOld->rva & 0xfffff000;
        if (rgbr != pbrCur && rgbr->rva < pbrOld->rva)
            rvaPage = rgbr->rva & 0xfffff000;
    }
    unsigned char* pbHdr = pbOut;               // header of the block being built
    unsigned char* pbCur = pbOut + 8;           // where its next entry goes
    for (;;) {
        BASE_RELOC* pbr;
        if (pbrNew == pbrCur) {
            pbr = pbrOld;
            if (pbrOld == NULL) {
                unsigned long cbBlock = (unsigned long)(pbCur - pbHdr);
                if (cbBlock & 2) {
                    cbBlock += 2;
                    pbCur += 2;
                }
                *(unsigned long*)pbHdr = rvaPage;
                *(unsigned long*)(pbHdr + 4) = cbBlock;
                if (cbBlock != 8)
                    pbri->rgfo[(rvaPage - pbri->rvaBase) >> 12] = psecBaseReloc->foRaw + (unsigned long)(pbHdr - pbOut);
                psecBaseReloc->foAligned = psecBaseReloc->foRaw + (unsigned long)(pbCur - pbOut);
                FileSeek(FileWriteHandle, psecBaseReloc->foRaw, SEEK_SET);
                FileWrite(FileWriteHandle, pbOut, psecBaseReloc->cb);
                unsigned long cbTotal = (unsigned long)(pbCur - pbOut);
                HeapFree(Heap::hheap, 0, pbOut);
                HeapFree(Heap::hheap, 0, rgbr);
                if (enm.pwEntries != NULL)
                    HeapFree(Heap::hheap, 0, enm.pwEntries);
                return cbTotal;
            }
        } else {
            pbr = pbrNew;
            if (pbrOld != NULL) {
                if (pbrNew->rva <= pbrOld->rva) {
                    if (pbrOld->rva <= pbrNew->rva) {       // the same rva: the old entry wins, the new one is dropped
                        pbrNew++;
                        pbr = pbrOld;
                    }
                } else {
                    pbr = pbrOld;
                }
            }
        }
        unsigned char* pbEntry = pbCur;
        if ((pbr->rva & 0xfffff000) != rvaPage) {   // a new page: close the block
            unsigned long cbBlock = (unsigned long)(pbCur - pbHdr);
            unsigned char* pbNext = pbCur;
            if (cbBlock & 2) {
                cbBlock += 2;
                pbNext += 2;
            }
            *(unsigned long*)(pbHdr + 4) = cbBlock;
            *(unsigned long*)pbHdr = rvaPage;
            pbri->rgfo[(rvaPage - pbri->rvaBase) >> 12] = psecBaseReloc->foRaw + (unsigned long)(pbHdr - pbOut);
            pbHdr = pbNext;
            pbEntry = pbNext + 8;
            rvaPage = pbr->rva & 0xfffff000;
        }
        *(unsigned short*)pbEntry = (unsigned short)((pbr->wType << 12) | (pbr->rva & 0xfff));
        pbCur = pbEntry + 2;
        if (pbr->wType == 4) {
            *(unsigned short*)pbCur = (unsigned short)pbr->ulExtra;
            pbCur = pbEntry + 4;
        }
        if (pbr == pbrOld) {
            pbrOld = PbrNextOld(&enm);
        } else {
            pbrNew++;
            pbri->cRelocs--;
        }
    }
}
