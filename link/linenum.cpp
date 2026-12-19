// linenum.obj (link.exe 0x4630c0..0x464b30): source-path mapping (/PDBPATH style "from to" map file) and
// FeedLinenums, which walks a module's COFF symbol table to attribute each COFF line-number block to its source
// file and hands it to the PDB (DBG_AddLinesMod).
// Status: linenum.md.  First draft: compiled with /EHsc (COM smart pointers).  FeedLinenums' COM slot names are
// guesses from usage; the control flow follows the disassembly but is not byte-exact.
#include "link.h"
#include <stdio.h>
#include <wchar.h>

/* local declarations: to merge into the shared headers */

#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SOURCEMAP {                      // one "from to" prefix pair of the source map file
    SOURCEMAP* next;                    // 0x00
    unsigned long cchFrom;              // 0x04
    wchar_t* szFrom;                    // 0x08
    unsigned long cchTo;                // 0x0c
    wchar_t* szTo;                      // 0x10
};
static SOURCEMAP* psmHead;              // 0x4a5a4c
static SOURCEMAP* psmTail;              // 0x4a5a48

struct SEC { union { char _size[0x3c]; AT(0x10, unsigned short, isec) AT(0x14, unsigned long, rvaBase) }; };
struct GRP { union { char _size[0x2c]; AT(0x08, SEC*, psec) }; };
struct ISym;
struct IEnumSym;
struct IEnumAux;
struct IAux;
// COM objects of the module's symbol table; one superset interface per kind (slots named from their use)
struct ISym {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetAuxCount(unsigned char* pc) = 0;          // +0x0c
    virtual long __stdcall GetSection(int* pisec) = 0;                  // +0x10
    virtual long __stdcall GetIndex(unsigned long* pisym) = 0;          // +0x14
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;      // +0x18
    virtual long __stdcall GetLineCount(unsigned long* pc) = 0;         // +0x1c
    virtual long __stdcall GetNameObj(void** pp) = 0;                   // +0x20
    virtual long __stdcall v9(void) = 0;                                // +0x24
    virtual long __stdcall v10(void) = 0;                               // +0x28
    virtual long __stdcall GetValue(unsigned long* pul) = 0;            // +0x2c
    virtual long __stdcall GetAuxEnum(IEnumSym** pp) = 0;               // +0x30
    virtual long __stdcall v13(void) = 0;                               // +0x34
    virtual long __stdcall GetLine(long* pl) = 0;                       // +0x38
};
struct IEnumSym {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall Next(unsigned long c, ISym** pp, unsigned long* pcFetched) = 0;  // +0x0c
    virtual long __stdcall GetSymbol(unsigned long isym, ISym** pp) = 0;                    // +0x10
    virtual long __stdcall Reset(void) = 0;                                                  // +0x14
};
struct ISymTab {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ISym** pp) = 0;     // +0x10
    virtual long __stdcall GetNext(ISym* psym, unsigned long* pisym) = 0;    // +0x14
    virtual long __stdcall v6(void) = 0;
    virtual long __stdcall GetEnum(IEnumSym** pp) = 0;                       // +0x1c
};
struct IModObj {                        // MOD+0xb8
    virtual long __stdcall v0(void) = 0; virtual long __stdcall v1(void) = 0; virtual long __stdcall v2(void) = 0;
    virtual long __stdcall v3(void) = 0; virtual long __stdcall v4(void) = 0; virtual long __stdcall v5(void) = 0;
    virtual long __stdcall v6(void) = 0; virtual long __stdcall v7(void) = 0; virtual long __stdcall v8(void) = 0;
    virtual long __stdcall v9(void) = 0; virtual long __stdcall v10(void) = 0; virtual long __stdcall v11(void) = 0;
    virtual long __stdcall v12(void) = 0;
    virtual long __stdcall GetSymTab(ISymTab** pp) = 0;                      // +0x34
};
template <class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(0) { }
    ~COMRefPtr() { if (p != 0) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};
struct MOD { union { char _size[0xc8];
    AT(0x64, unsigned long, ulBase)         // base value of the module's linenum symbols
    AT(0x6c, unsigned long, isymFirst)      // first symbol of the module (-1: none)
    AT(0xb8, IModObj*, pmodobj)
}; };
struct CON {
    union { char _size[0x40];
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
    };
    void Fatal(unsigned int msg, ...) const;        // 0x4292b0
    void Warning(unsigned int msg, ...) const;      // 0x429300
};
class IMAGE {
public:
    union { char _size[0x400];
        AT(0x1a8, const unsigned short*, szSourceMap)   // /SOURCEMAP file
        AT(0x3c2, bool, fSourceMapLoaded)
    };
};

// other modules
void __stdcall DBG_AddLinesMod(const unsigned short* szSrc, unsigned short isect, unsigned long off, unsigned long cb,
                               unsigned long doff, unsigned long lineStart, void* pbCoff, unsigned long cbCoff);   // 0x434000
void __stdcall FreePv(void* pv);                                                                                    // heap free

#define LNK_BADSOURCEMAP 0x4c0
#define LNK_CANTOPEN     0x450
#define LNK_BADLINENUM   0x1068
#define LNK_COMFAIL      0x4d3
#define SC_STATIC  3
#define SC_FCN     0x65
#define SC_FILE    0x67

#define CK(hr) do { if ((hr) < 0) pcon->Fatal(LNK_COMFAIL); } while (0)

// @ 0x004630c0 regs: ecx
void __stdcall LoadSourceMapFile(const unsigned short* szFile)
{
    FILE* pf = _wfsopen((const wchar_t*)szFile, L"rt,ccs=unicode", _SH_DENYNO);
    if (pf == NULL)
        Fatal(NULL, LNK_CANTOPEN);

    wchar_t szLine[0x20c / 2 + 0x100];
    while (fgetws(szLine, 0x20c, pf) != NULL) {
        // "from" token, optionally quoted
        wchar_t* pwFrom = szLine;
        while (*pwFrom != 0 && *pwFrom != L'\n' && iswspace(*pwFrom))
            pwFrom++;
        wchar_t* pwFromEnd;
        if (*pwFrom == L'"') {
            pwFrom++;
            pwFromEnd = wcschr(pwFrom, L'"');
            if (pwFromEnd == NULL)
                Fatal(szFile, LNK_BADSOURCEMAP, szLine);
        } else {
            pwFromEnd = pwFrom;
            while (!iswspace(*pwFromEnd))
                pwFromEnd++;
        }
        int cchFrom = (int)(pwFromEnd - pwFrom);
        if (cchFrom == 0 || cchFrom >= 0x104)
            Fatal(szFile, LNK_BADSOURCEMAP, szLine);

        // "to" token
        wchar_t* pwTo = pwFromEnd + 1;
        while (*pwTo != 0 && *pwTo != L'\n' && iswspace(*pwTo))
            pwTo++;
        wchar_t* pwToEnd;
        if (*pwTo == L'"') {
            pwTo++;
            pwToEnd = wcschr(pwFrom, L'"');
            if (pwToEnd == NULL)
                Fatal(szFile, LNK_BADSOURCEMAP, szLine);
        } else {
            pwToEnd = pwTo;
            while (!iswspace(*pwToEnd))
                pwToEnd++;
        }
        int cchTo = (int)(pwToEnd - pwTo);
        if (cchTo == 0 || cchTo >= 0x104)
            Fatal(szFile, LNK_BADSOURCEMAP, szLine);

        // nothing but white space may follow
        for (wchar_t* pw = pwToEnd + 1; *pw != 0; pw++) {
            if (*pw == L'\n' || !iswspace(*pw)) {
                if (*pw != 0 && *pw != L'\n')
                    Fatal(szFile, LNK_BADSOURCEMAP, szLine);
                break;
            }
        }
        *pwFromEnd = 0;
        *pwToEnd = 0;

        SOURCEMAP* psm = (SOURCEMAP*)Malloc(sizeof(SOURCEMAP));
        psm->next = NULL;
        psm->cchFrom = cchFrom;
        psm->szFrom = (wchar_t*)Strdup((const char*)pwFrom);      // (wide copy, wcslen*2+2 bytes)
        psm->cchTo = cchTo;
        psm->szTo = (wchar_t*)Strdup((const char*)pwTo);
        if (psmHead != NULL)
            psmTail->next = psm;
        else
            psmHead = psm;
        psmTail = psm;
    }
    fclose(pf);
}

// @ 0x00463410 regs: esi
void __stdcall LoadSourceMap(IMAGE* pimage)
{
    if (pimage->szSourceMap != NULL && !pimage->fSourceMapLoaded) {
        LoadSourceMapFile(pimage->szSourceMap);
        pimage->fSourceMapLoaded = true;
    }
}

// @ 0x00463440 regs: ebx
const unsigned short* __stdcall SzMapSourceFilename(const unsigned short* szSrc, unsigned short* szOut, unsigned int cchOut)
{
    SOURCEMAP* psm;
    for (psm = psmHead; psm != NULL; psm = psm->next) {
        if (_wcsnicmp((const wchar_t*)szSrc, psm->szFrom, psm->cchFrom) == 0)
            break;
    }
    if (psm == NULL)
        return szSrc;
    if (wcslen((const wchar_t*)szSrc) - psm->cchFrom >= 0x104 - psm->cchTo)
        return szSrc;
    wcscpy_s((wchar_t*)szOut, 0x104, psm->szTo);
    wcscpy_s((wchar_t*)szOut + psm->cchTo, 0x104, (const wchar_t*)szSrc + psm->cchFrom);
    return szOut;
}

// @ 0x004634e0 regs: ecx
void __stdcall FeedLinenums(IMAGE* pimage, unsigned long ulDelta, _IMAGE_LINENUMBER* pln, unsigned long cln,
                            CON* pcon, unsigned long rvaCon, unsigned long ulIcf)
{
    LoadSourceMap(pimage);

    MOD* pmod = pcon->pmod;
    unsigned long ulBase = pmod->ulBase;
    unsigned char sc = 0, cAux = 0;
    unsigned long isym;

    COMRefPtr<ISymTab> ptab;
    COMRefPtr<IEnumSym> penum;
    COMRefPtr<ISym> psym;
    long hr = pmod->pmodobj->GetSymTab(&ptab);
    CK(hr);
    penum.p = NULL;
    hr = ptab->GetEnum(&penum);
    CK(hr);

    SEC* psec = pcon->pgrp->psec;

    if (pln->Linenumber != 0) {
        // Form 1: the block is addressed by the module's first line symbol; find the .lf / file symbol it belongs to
        unsigned long isymLine = 0, isymScan = 0;
        for (;;) {
            psym.p = NULL;
            unsigned long cf;
            if (penum->Next(1, &psym, &cf) < 0 || psym.p == NULL)
                break;
            hr = psym->GetStorageClass(&sc);
            CK(hr);
            hr = psym->GetAuxCount(&cAux);
            CK(hr);
            if (sc == SC_STATIC && cAux != 0) {
                COMRefPtr<IEnumSym> paux;
                hr = psym->GetAuxEnum(&paux);
                CK(hr);
                COMRefPtr<ISym> pa;
                hr = paux->Next(1, &pa, &cf);
                CK(hr);
                unsigned long cb = 0;
                hr = pa->GetLineCount(&cb);
                CK(hr);
                if (cb != 0) {
                    unsigned long va;
                    hr = psym->GetValue(&va);
                    CK(hr);
                    if (va - rvaCon + ulIcf == pln->Type.VirtualAddress)
                        break;                          // found the symbol of this block
                }
            }
            isymScan += cAux + 1;
        }
        isymLine = isymScan;
        if (isymScan == pmod->isymFirst) {
            pcon->Warning(LNK_BADLINENUM);
            return;
        }
        // walk back to the preceding C_FILE record
        penum->Reset();
        unsigned long isymFile = 0;
        for (;;) {
            COMRefPtr<ISym> pf;
            unsigned long cf;
            if (penum->Next(1, &pf, &cf) < 0 || psym.p == NULL) {
                pcon->Warning(LNK_BADLINENUM);
                return;
            }
            hr = psym->GetStorageClass(&sc);
            CK(hr);
            if (sc == SC_FILE)
                break;
        }
        COMRefPtr<ISym> pfile;
        hr = ptab->GetSymbol(isymFile, &pfile);
        CK(hr);
        unsigned long isymNextFile;
        hr = pfile->GetValue(&isymNextFile);
        CK(hr);
        while (isymNextFile != 0) {
            if (isymLine >= pmod->isymFirst)
                break;
            if (isymLine < isymNextFile)
                break;
            hr = ptab->GetSymbol(isymNextFile, &pfile);
            CK(hr);
            hr = pfile->GetValue(&isymNextFile);
            CK(hr);
        }
        if (isymFile >= pmod->isymFirst) {
            pcon->Warning(LNK_BADLINENUM);
            return;
        }
        COMRefPtr<ISym> pname;
        COMRefPtr<ISym> pfn;
        hr = ptab->GetSymbol(isymLine, &pfn);
        CK(hr);
        unsigned long cch;
        hr = pfn->GetValue(&cch);
        CK(hr);
        if (cln < cch) {
            pcon->Warning(LNK_BADLINENUM);
            return;
        }
        unsigned long ulSec = psec->rvaBase;
        void* pvName;
        hr = pfile->GetNameObj(&pvName);
        CK(hr);
        wchar_t* szSrc = WszDupSz((const char*)pvName);
        long lnFirst;
        hr = pfn->GetLine(&lnFirst);
        CK(hr);
        DBG_AddLinesMod((const unsigned short*)szSrc,
                        (unsigned short)(lnFirst + ((unsigned short)ulIcf - (unsigned short)ulSec) - (unsigned short)ulDelta),
                        ulIcf - ulDelta - psec->rvaBase, 0, cch * 6, (unsigned long)szSrc, NULL, 0);
        FreePv(szSrc);
        return;
    }

    // Form 2: line records headed by a symbol-index record (Linenumber == 0)
    unsigned long isymFirst = pmod->isymFirst;
    if (isymFirst == (unsigned long)-1) {
        pcon->Warning(LNK_BADLINENUM);
        return;
    }
    unsigned long iln = 0;
    while (iln < cln) {
        _IMAGE_LINENUMBER* pe = &pln[iln];
        if (pe->Linenumber != 0) {
            iln++;
            continue;
        }
        unsigned long isymFn = pe->Type.SymbolTableIndex;
        if (isymFn <= isymFirst) {
            pcon->Warning(LNK_BADLINENUM);
            return;
        }
        // the function symbol, its .bf/.lf aux records, and the file symbol that owns it
        COMRefPtr<ISym> pfn;
        hr = ptab->GetSymbol(isymFn, &pfn);
        CK(hr);
        COMRefPtr<ISym> pfile;
        unsigned long isymFile = 0;
        unsigned long isymLf = 0;
        COMRefPtr<IEnumSym> pauxe;
        hr = pfn->GetAuxEnum(&pauxe);
        CK(hr);
        COMRefPtr<ISym> pbf;
        unsigned long cf;
        hr = pauxe->Next(1, &pbf, &cf);
        CK(hr);
        hr = pbf->GetLine((long*)&isymLf);
        CK(hr);
        // advance to the .lf record that ends this function's block
        COMRefPtr<ISym> pcur;
        hr = ptab->GetSymbol(isymFn, &pcur);
        CK(hr);
        unsigned long cLines = 0;
        hr = pcur->GetLineCount(&cLines);
        CK(hr);
        if (cLines == 0) {
            iln++;
            continue;
        }
        if (cln < iln + cLines) {
            pcon->Warning(LNK_BADLINENUM);
            return;
        }
        // a record is "bf" until its line count's last in-range entry
        unsigned long cEntries = cLines;
        for (unsigned long i = 1; i < cLines; i++) {
            if (*(short*)((char*)pe + 10 + (i - 1) * 6) == 0)
                cEntries = i;
        }
        void* pvName;
        hr = pfile->GetNameObj(&pvName);
        CK(hr);
        wchar_t* szSrc = WszDupSz((const char*)pvName);
        unsigned short isec = psec->isec;
        unsigned long off = ulIcf - ulDelta - psec->rvaBase;
        unsigned short lnStart;
        unsigned long iNext = iln + cEntries;
        if (iNext < cln && *(short*)((char*)pln + iNext * 6 + 4) != 0)
            lnStart = (unsigned short)(ulIcf + (pln[iNext].Type.VirtualAddress - psec->rvaBase) - ulDelta - 1);
        else {
            long ln;
            hr = pfn->GetLine(&ln);
            CK(hr);
            lnStart = (unsigned short)(ln - 1);
        }
        DBG_AddLinesMod((const unsigned short*)szSrc, isec, off, lnStart, cEntries * 6, (unsigned long)szSrc, pe, 0);
        FreePv(szSrc);
        iln += cEntries;
    }
}
