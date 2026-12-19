// cstream.obj (link.exe 0x4313d0-0x4316a0): CStream, the in-memory IStream the CLR metadata code writes into (a
// growable Buffer, write-only), and the "not implemented" slots (return E_NOTIMPL) of the COFF enumerator and
// symbol templates: ICF folded them, so one 8-byte function stands for 4-23 methods of unrelated classes.
// Status: cstream.md.
#include "link.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

class IMAGE_FILE; class IMAGE_FILE_EX;
struct IEnumAuxSym; struct IEnumPublics; struct IEnumCOFFSymRO; struct IEnumCOFFSymRW; struct IEnumContrib;

class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;
    virtual unsigned char* AllocZeroed(long cb) = 0;
    virtual void DeAlloc(unsigned char* pb) = 0;
};
class Buffer {                                          // growable byte buffer with a pluggable allocator (cimplib.obj)
    LTCG_ROOTS;
public:
    unsigned char* pbBase;                              // 0x00
    unsigned char* pbCur;                               // 0x04 (write pointer)
    long cbAlloc;                                       // 0x08
    long cbGrain;                                       // 0x0c
    unsigned char mode;                                 // 0x10
    unsigned char fGrown;                               // 0x11
    void (__stdcall* pfnMoved)(void*, void*, void*);    // 0x14
    void* pvCtx;                                        // 0x18
    BufferAllocator* palloc;                            // 0x1c
    int Append(unsigned char* pb, long cb, unsigned char** ppb);    // 0x421770
    ~Buffer() {                                         // 0x421660 (inline here)
        if (pbBase != NULL) {
            palloc->DeAlloc(pbBase);
            pbBase = NULL;
            pbCur = NULL;
            cbAlloc = 0;
        }
    }
};

class CStream : public IStream {                        // 0x28 bytes
public:
    Buffer buf;                                         // 0x04
    long cRef;                                          // 0x24
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);    // 0x4313d0
    virtual unsigned long __stdcall AddRef(void);                           // 0x431520
    virtual unsigned long __stdcall Release(void);                          // 0x431530
    virtual long __stdcall Read(void*, unsigned long, unsigned long*);      // 0x4315a0
    virtual long __stdcall Write(const void*, unsigned long, unsigned long*);   // 0x4315b0
    virtual long __stdcall Seek(LARGE_INTEGER, unsigned long, ULARGE_INTEGER*); // 0x431600
    virtual long __stdcall SetSize(ULARGE_INTEGER);                         // 0x431680
    virtual long __stdcall CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*);  // 0x431670
    virtual long __stdcall Commit(unsigned long);                           // 0x431690
    virtual long __stdcall Revert(void);                                    // 0x431660
    virtual long __stdcall LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, unsigned long);   // 0x431670
    virtual long __stdcall UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, unsigned long); // 0x431670
    virtual long __stdcall Stat(STATSTG*, unsigned long);                   // 0x431680
    virtual long __stdcall Clone(IStream**);                                // 0x431690
    virtual ~CStream();                                                     // 0x431550 (scalar deleting form)
    static void operator delete(void* pv) { HeapFree(Heap::hheap, 0, pv); }
};
class CCoffEnumSections {
public:
    virtual long __stdcall Clone(IEnumContrib**);                           // 0x431690
};

template <class T> class CCoffAuxSymT {   // only the not-implemented slots of this module are declared
public:
    virtual long __stdcall AryDim(unsigned long *, unsigned long) { return E_NOTIMPL; }
    virtual long __stdcall FcnPLineNo(unsigned long *) { return E_NOTIMPL; }
    virtual long __stdcall FcnPNextFcn(unsigned long *) { return E_NOTIMPL; }
    virtual long __stdcall MiscLineNo(unsigned long *) { return E_NOTIMPL; }
    virtual long __stdcall MiscSize(unsigned long *) { return E_NOTIMPL; }
    virtual long __stdcall TkFile(unsigned __int64 *) { return E_NOTIMPL; }
    virtual long __stdcall Tocid(unsigned char *) { return E_NOTIMPL; }
};
template <class T> class CEnumAuxSymsT {   // only the not-implemented slots of this module are declared
public:
    virtual long __stdcall Clone(IEnumAuxSym **) { return E_NOTIMPL; }
};
template <class T> class CEnumPubsT {   // only the not-implemented slots of this module are declared
public:
    virtual long __stdcall Clone(IEnumPublics **) { return E_NOTIMPL; }
};
template <class T> class CEnumSymROT {   // only the not-implemented slots of this module are declared
public:
    virtual long __stdcall Clone(IEnumCOFFSymRO **) { return E_NOTIMPL; }
};
template <class T> class CEnumSymRWT {   // only the not-implemented slots of this module are declared
public:
    virtual long __stdcall Clone(IEnumCOFFSymRW **) { return E_NOTIMPL; }
};
template <class T> class CObjFileT {   // only the not-implemented slots of this module are declared
public:
    virtual long __stdcall TimeStamp(unsigned long *) { return E_NOTIMPL; }
};

// @ 0x004313d0
long __stdcall CStream::QueryInterface(const GUID& riid, void** ppv)
{
    if (memcmp(&riid, &IID_IStream, sizeof(GUID)) == 0 || memcmp(&riid, &IID_IUnknown, sizeof(GUID)) == 0) {
        *ppv = this;
        AddRef();
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

// @ 0x00431520
unsigned long __stdcall CStream::AddRef(void)
{
    return ++cRef;
}

// @ 0x00431530
unsigned long __stdcall CStream::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0)
        delete this;
    return c;
}

// @ 0x00431550 regs: edi=this (the scalar deleting destructor: Buffer's destructor inline, then operator delete = HeapFree)
CStream::~CStream()
{
}

// @ 0x004315a0
long __stdcall CStream::Read(void *, unsigned long, unsigned long *)
{
    return E_NOTIMPL;
}

// @ 0x004315b0
long __stdcall CStream::Write(const void* pv, unsigned long cb, unsigned long* pcbWritten)
{
    if (cb > 0x7fffffff || !buf.Append((unsigned char*)pv, cb, NULL))
        return E_FAIL;
    *pcbWritten = buf.pbCur - buf.pbBase;
    return S_OK;
}

// @ 0x00431600
long __stdcall CStream::Seek(LARGE_INTEGER dlibMove, unsigned long dwOrigin, ULARGE_INTEGER* plibNewPosition)
{
    if (dlibMove.HighPart != 0 && dlibMove.HighPart != -1)
        return E_FAIL;
    if (dwOrigin == STREAM_SEEK_SET)
        return E_FAIL;
    if (dwOrigin == STREAM_SEEK_CUR) {
        if (dlibMove.LowPart != 0)
            return E_FAIL;
        if (plibNewPosition != NULL) {
            plibNewPosition->HighPart = 0;
            plibNewPosition->LowPart = buf.pbCur - buf.pbBase;
        }
        return S_OK;
    }
    if (dwOrigin == STREAM_SEEK_END)
        return E_FAIL;
    return STG_E_INVALIDFUNCTION;
}

// @ 0x00431660
long __stdcall CStream::Revert()
{
    return E_NOTIMPL;
}

// @ 0x00431670
long __stdcall CStream::CopyTo(IStream *, ULARGE_INTEGER, ULARGE_INTEGER *, ULARGE_INTEGER *)
{
    return E_NOTIMPL;
}

// @ 0x00431670
long __stdcall CStream::LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, unsigned long)
{
    return E_NOTIMPL;
}

// @ 0x00431670
long __stdcall CStream::UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, unsigned long)
{
    return E_NOTIMPL;
}

// @ 0x00431680
template long __stdcall CCoffAuxSymT<IMAGE_FILE>::AryDim(unsigned long *, unsigned long);

// @ 0x00431680
template long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::AryDim(unsigned long *, unsigned long);

// @ 0x00431680
long __stdcall CStream::SetSize(ULARGE_INTEGER)
{
    return E_NOTIMPL;
}

// @ 0x00431680
long __stdcall CStream::Stat(STATSTG *, unsigned long)
{
    return E_NOTIMPL;
}

// @ 0x00431690
template long __stdcall CEnumAuxSymsT<IMAGE_FILE>::Clone(IEnumAuxSym **);

// @ 0x00431690
template long __stdcall CEnumAuxSymsT<IMAGE_FILE_EX>::Clone(IEnumAuxSym **);

// @ 0x00431690
template long __stdcall CEnumPubsT<IMAGE_FILE>::Clone(IEnumPublics **);

// @ 0x00431690
template long __stdcall CEnumPubsT<IMAGE_FILE_EX>::Clone(IEnumPublics **);

// @ 0x00431690
template long __stdcall CEnumSymROT<IMAGE_FILE>::Clone(IEnumCOFFSymRO **);

// @ 0x00431690
template long __stdcall CEnumSymROT<IMAGE_FILE_EX>::Clone(IEnumCOFFSymRO **);

// @ 0x00431690
template long __stdcall CEnumSymRWT<IMAGE_FILE>::Clone(IEnumCOFFSymRW **);

// @ 0x00431690
template long __stdcall CEnumSymRWT<IMAGE_FILE_EX>::Clone(IEnumCOFFSymRW **);

// @ 0x00431690
long __stdcall CCoffEnumSections::Clone(IEnumContrib **)
{
    return E_NOTIMPL;
}

// @ 0x00431690
long __stdcall CStream::Clone(IStream **)
{
    return E_NOTIMPL;
}

// @ 0x00431690
long __stdcall CStream::Commit(unsigned long)
{
    return E_NOTIMPL;
}

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE>::FcnPLineNo(unsigned long *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::FcnPLineNo(unsigned long *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE>::FcnPNextFcn(unsigned long *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::FcnPNextFcn(unsigned long *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::MiscLineNo(unsigned long *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE>::MiscSize(unsigned long *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::MiscSize(unsigned long *);

// @ 0x00431690
template long __stdcall CObjFileT<IMAGE_FILE>::TimeStamp(unsigned long *);

// @ 0x00431690
template long __stdcall CObjFileT<IMAGE_FILE_EX>::TimeStamp(unsigned long *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE>::TkFile(unsigned __int64 *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::TkFile(unsigned __int64 *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE>::Tocid(unsigned char *);

// @ 0x00431690
template long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::Tocid(unsigned char *);
