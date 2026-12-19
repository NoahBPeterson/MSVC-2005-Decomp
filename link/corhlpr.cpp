// corhlpr.obj (link.exe 0x430140-0x43079c): the CLR metadata-signature helpers of corhlpr.cpp: the size of one argument
// of a signature blob, the fixed part of a vararg signature, the compressed token / signed integer decoders and
// CQuickBytes' resize (a growable buffer with 512 bytes inline). Status: corhlpr.md.
#include "link.h"

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

// cor.h element types used here
enum {
    ELEMENT_TYPE_PTR = 0x0f, ELEMENT_TYPE_BYREF = 0x10, ELEMENT_TYPE_VALUETYPE = 0x11, ELEMENT_TYPE_CLASS = 0x12,
    ELEMENT_TYPE_ARRAY = 0x14, ELEMENT_TYPE_FNPTR = 0x1b, ELEMENT_TYPE_SZARRAY = 0x1d, ELEMENT_TYPE_MVAR = 0x1e,
    ELEMENT_TYPE_CMOD_REQD = 0x1f, ELEMENT_TYPE_CMOD_OPT = 0x20, ELEMENT_TYPE_MODIFIER = 0x40,
    ELEMENT_TYPE_SENTINEL = 0x41
};

// CQuickMemoryBase<SIZE, INCREMENT>: a buffer with SIZE bytes inline that moves to the heap when it outgrows them
template <int SIZE, int INCREMENT> class CQuickMemoryBase {
    LTCG_ROOTS;
public:
    long ReSizeNoThrow(unsigned long iItems);                   // 0x430640 regs: esi=this
    void* Ptr() { return pbBuff != NULL ? pbBuff : rgData; }
protected:
    unsigned char* pbBuff;              // 0x00 the heap block, or NULL while the inline buffer is used
    unsigned long iSize;                // 0x04 bytes in use
    unsigned long cbTotal;              // 0x08 bytes available
    unsigned long pad;
    unsigned char rgData[SIZE];         // 0x10
};
class CQuickBytes : public CQuickMemoryBase<512, 128> { };

unsigned long __stdcall CorSigUncompressData(const unsigned char* pData, unsigned long* pDataOut);   // 0x42ff50
long __stdcall CorSigUncompressData(const unsigned char* pData, unsigned long cb, unsigned long* pDataOut, unsigned long* pcbOut);   // 0x42ff80
unsigned long __stdcall CorSigUncompressToken(const unsigned char* pData, unsigned int* ptk);        // 0x4306d0 regs: none
unsigned long __stdcall CorSigUncompressSignedInt(const unsigned char* pData, int* pi);              // 0x430720 regs: none

// the token type of the two low bits of an encoded TypeDefOrRef (cor.h g_tkCorEncodeToken)
static const unsigned int g_tkCorEncodeToken[4] = { 0x02000000, 0x01000000, 0x1b000000, 0x72000000 };   // 0x402684

/* end of local declarations */

// @ 0x00430140
long __stdcall _CountBytesOfOneArg(const unsigned char* pbSig, unsigned long* pcbTotal)
{
    long hr = 0;
    if (pcbTotal == NULL)
        return E_FAIL;
    unsigned long cbMax = *pcbTotal;            // the bytes the blob has left
    if (cbMax == 0)
        return E_FAIL;
    unsigned long cb = 1;
    unsigned char bType = pbSig[0];
    unsigned char et;
    // pointers, byrefs and modifiers wrap the type that follows
    while ((et = bType & 0x7f) == ELEMENT_TYPE_PTR || et == ELEMENT_TYPE_BYREF || (bType & ELEMENT_TYPE_MODIFIER)) {
        if (cb >= cbMax)
            return E_FAIL;
        bType = pbSig[cb++];
    }
    unsigned long ulData;
    switch (et) {
    case ELEMENT_TYPE_VALUETYPE:
    case ELEMENT_TYPE_CLASS:
    case ELEMENT_TYPE_CMOD_REQD:
    case ELEMENT_TYPE_CMOD_OPT:
        if (cb >= cbMax)
            return E_FAIL;
        {
            unsigned int tk;
            cb += CorSigUncompressToken(pbSig + cb, &tk);
        }
        if (et != ELEMENT_TYPE_CMOD_REQD && et != ELEMENT_TYPE_CMOD_OPT)
            break;
        // a custom modifier is followed by the type it modifies
        if (cb >= cbMax)
            return E_FAIL;
        {
            unsigned long cbNext = cbMax - cb;
            hr = _CountBytesOfOneArg(pbSig + cb, &cbNext);
            if (hr < 0)
                return hr;
            cb += cbNext;
        }
        break;
    case ELEMENT_TYPE_ARRAY: {
        if (cb >= cbMax)
            return E_FAIL;
        unsigned long cbElem = cbMax - cb;
        hr = _CountBytesOfOneArg(pbSig + cb, &cbElem);
        if (hr < 0)
            return hr;
        cb += cbElem;
        if (cb >= cbMax)
            return E_FAIL;
        unsigned long ulRank;
        cb += CorSigUncompressData(pbSig + cb, &ulRank);
        if (ulRank != 0) {
            if (cb >= cbMax)
                return E_FAIL;
            unsigned long cSizes;
            cb += CorSigUncompressData(pbSig + cb, &cSizes);
            while (cSizes != 0) {
                cSizes--;
                if (cb >= cbMax)
                    return E_FAIL;
                cb += CorSigUncompressData(pbSig + cb, &ulData);
            }
            if (cb >= cbMax)
                return E_FAIL;
            unsigned long cLoBounds;
            cb += CorSigUncompressData(pbSig + cb, &cLoBounds);
            if (cLoBounds != 0) {
                do {
                    cLoBounds--;
                    if (cb >= cbMax)
                        return E_FAIL;
                    int iData;
                    cb += CorSigUncompressSignedInt(pbSig + cb, &iData);
                } while (cLoBounds != 0);
                *pcbTotal = cb;
                return hr;
            }
        }
        break;
    }
    case ELEMENT_TYPE_FNPTR: {
        if (cb >= cbMax)
            return E_FAIL;
        unsigned long ulCallConv, cArgs;
        cb += CorSigUncompressData(pbSig + cb, &ulCallConv);
        if (cb >= cbMax)
            return E_FAIL;
        cb += CorSigUncompressData(pbSig + cb, &cArgs);
        if (cb >= cbMax)
            return E_FAIL;
        unsigned long cbRet = cbMax - cb;
        hr = _CountBytesOfOneArg(pbSig + cb, &cbRet);
        if (hr < 0)
            return hr;
        cb += cbRet;
        for (unsigned int i = 0; i < cArgs; i++) {
            if (cb >= cbMax)
                return E_FAIL;
            unsigned long cbArg = cbMax - cb;
            hr = _CountBytesOfOneArg(pbSig + cb, &cbArg);
            if (hr < 0)
                return hr;
            cb += cbArg;
        }
        *pcbTotal = cb;
        return hr;
    }
    case ELEMENT_TYPE_SZARRAY:
    case ELEMENT_TYPE_MVAR:
        if (cb >= cbMax)
            return E_FAIL;
        {
            unsigned long cbNext = cbMax - cb;
            hr = _CountBytesOfOneArg(pbSig + cb, &cbNext);
            if (hr < 0)
                return hr;
            cb += cbNext;
        }
        break;
    }
    *pcbTotal = cb;
    return hr;
}

// the number of bytes CorSigCompressData needs for ul (-1: too big)
static __forceinline unsigned long CbCompressed(unsigned long ul)
{
    if (ul <= 0x7f)
        return 1;
    if (ul <= 0x3fff)
        return 2;
    if (ul <= 0x1fffffff)
        return 4;
    return (unsigned long)-1;
}

// CorSigCompressData: writes ul at pb, returns the bytes used (-1: too big)
static __forceinline int CorSigCompressDataInl(unsigned long ul, unsigned char* pb)
{
    if (ul <= 0x7f) {
        pb[0] = (unsigned char)ul;
        return 1;
    }
    if (ul <= 0x3fff) {
        pb[0] = (unsigned char)((ul >> 8) | 0x80);
        pb[1] = (unsigned char)ul;
        return 2;
    }
    if (ul <= 0x1fffffff) {
        pb[0] = (unsigned char)((ul >> 24) | 0xc0);
        pb[1] = (unsigned char)(ul >> 16);
        pb[2] = (unsigned char)(ul >> 8);
        pb[3] = (unsigned char)ul;
        return 4;
    }
    return -1;
}

// @ 0x00430410
long __stdcall _GetFixedSigOfVarArg(const unsigned char* pvSigBlob, unsigned long cbSigBlob, CQuickBytes* pqbSig,
                                    unsigned long* pcbSigBlob)
{
    unsigned long ulCallConv, cArgs;
    unsigned long cbCallConv = 0, cbArgCount;
    long hr = CorSigUncompressData(pvSigBlob, cbSigBlob, &ulCallConv, &cbCallConv);
    if (hr < 0 || cbCallConv == (unsigned long)-1)
        return E_INVALIDARG;
    cbArgCount = 0;
    hr = CorSigUncompressData(pvSigBlob + cbCallConv, cbSigBlob - cbCallConv, &cArgs, &cbArgCount);
    if (hr < 0 || cbArgCount == (unsigned long)-1)
        return E_INVALIDARG;
    unsigned long cbHdr = cbCallConv + cbArgCount;          // the calling convention and the argument count
    unsigned long ib = cbHdr;
    unsigned long cbRet = cbSigBlob - ib;
    hr = _CountBytesOfOneArg(pvSigBlob + ib, &cbRet);       // the return type
    if (hr < 0)
        return hr;
    ib += cbRet;
    unsigned long cbFixed = cbRet;                          // bytes of the return type and the fixed arguments
    unsigned long cFixed = 0;
    if (cArgs != 0) {
        do {
            if ((pvSigBlob[ib] & 0x7f) == ELEMENT_TYPE_SENTINEL)
                break;                                      // the varargs start here
            unsigned long cbArg = cbSigBlob - ib;
            hr = _CountBytesOfOneArg(pvSigBlob + ib, &cbArg);
            if (hr < 0)
                return hr;
            cbFixed += cbArg;
            cFixed++;
            ib += cbArg;
        } while (cFixed < cArgs);
    }
    unsigned long cbNew = cbCallConv + CbCompressed(cFixed) + cbFixed;
    *pcbSigBlob = cbNew;
    hr = pqbSig->ReSizeNoThrow(cbNew);
    if (hr >= 0) {
        unsigned char* pb = (unsigned char*)pqbSig->Ptr();
        int cbA = CorSigCompressDataInl(ulCallConv, pb);
        int cbB = CorSigCompressDataInl(cFixed, pb + cbA);
        memcpy(pb + cbA + cbB, pvSigBlob + cbHdr, cbFixed);
    }
    return hr;
}

// @ 0x00430640 regs: esi=this
template <int SIZE, int INCREMENT> long CQuickMemoryBase<SIZE, INCREMENT>::ReSizeNoThrow(unsigned long iItems)
{
    if (iItems > cbTotal) {
        unsigned long cbNew = iItems + INCREMENT;
        unsigned char* pbNew = (unsigned char*)PvAllocInl(cbNew);
        if (pbBuff != NULL) {
            memcpy(pbNew, pbBuff, cbTotal);
            HeapFree(Heap::hheap, 0, pbBuff);
            pbBuff = pbNew;
            cbTotal = cbNew;
            iSize = iItems;
            return 0;
        }
        memcpy(pbNew, rgData, cbTotal);
        pbBuff = pbNew;
        cbTotal = cbNew;
    }
    iSize = iItems;
    return 0;
}
template long CQuickMemoryBase<512, 128>::ReSizeNoThrow(unsigned long);

// @ 0x004306d0
unsigned long __stdcall CorSigUncompressToken(const unsigned char* pData, unsigned int* ptk)
{
    unsigned long cb = 0;
    unsigned long tk;
    if (CorSigUncompressData(pData, 4, &tk, &cb) < 0)
        cb = (unsigned long)-1;
    *ptk = (tk >> 2) | g_tkCorEncodeToken[tk & 3];
    return cb;
}

// @ 0x00430720
unsigned long __stdcall CorSigUncompressSignedInt(const unsigned char* pData, int* pi)
{
    unsigned long cb = 0;
    unsigned long ulData;
    if (CorSigUncompressData(pData, 4, &ulData, &cb) < 0 || cb == (unsigned long)-1)
        return (unsigned long)-1;
    int iData = (int)(ulData >> 1);
    if (ulData & 1) {                   // negative: sign-extend from the width of the encoding
        if (cb == 1)
            iData |= 0xffffffc0;
        else if (cb == 2)
            iData |= 0xffffe000;
        else
            iData |= 0xf0000000;
    }
    *pi = iData;
    return cb;
}
