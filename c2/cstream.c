// c2.dll cstream.obj (F:\SP\vctools\compiler\utc\src\P2\cstream.cpp): CStream, a minimal COM IStream the IL-metadata
// emitter (imeta.c) hands to IMetaDataEmit::SaveToStream. Write forwards to a callback; everything else but Seek
// to the current position is an internal error. First draft: see cstream.md.
//
// The original is C++ (member functions, __stdcall through the vtable at CStream::vftable); here each method is a
// plain __stdcall function taking the object first, named CStream_<method>. The `// @ 0x<va>` markers bind them.
#include "c2.h"
#include <stdlib.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)
#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\cstream.cpp"

long __stdcall CStream_QueryInterface(CStream* self, const CSTREAM_GUID* riid, void** ppv);
unsigned long __stdcall CStream_AddRef(CStream* self);
unsigned long __stdcall CStream_Release(CStream* self);
long __stdcall CStream_Read(CStream* self, void* pv, unsigned long cb, unsigned long* pcbRead);
long __stdcall CStream_Write(CStream* self, const void* pv, unsigned long cb, unsigned long* pcbWritten);
long __stdcall CStream_Seek(CStream* self, CSTREAM_LARGE off, unsigned long origin, CSTREAM_LARGE* newpos);
long __stdcall CStream_SetSize(CStream* self, CSTREAM_LARGE size);
long __stdcall CStream_CopyTo(CStream* self, void* dest, CSTREAM_LARGE cb, CSTREAM_LARGE* read, CSTREAM_LARGE* written);
long __stdcall CStream_Commit(CStream* self, unsigned long flags);
long __stdcall CStream_Revert(CStream* self);
long __stdcall CStream_LockRegion(CStream* self, CSTREAM_LARGE off, CSTREAM_LARGE cb, unsigned long type);
long __stdcall CStream_UnlockRegion(CStream* self, CSTREAM_LARGE off, CSTREAM_LARGE cb, unsigned long type);
long __stdcall CStream_Stat(CStream* self, void* statstg, unsigned long flags);
long __stdcall CStream_Clone(CStream* self, void** ppstm);

// CStream::vftable (0x10cd83f0): QueryInterface, AddRef, Release, Read, Write, Seek, SetSize, CopyTo, Commit,
// Revert, LockRegion, UnlockRegion, Stat, Clone. (Not reachable from this module: imeta.obj's IMetaWrite and
// IMetaEmit install it, which would let LTCG prove every method's object layout and devirtualize the AddRef call
// in QueryInterface. The methods' addresses being known is all their code needs.)
void* const CStream_vtbl_[14] = {
    (void*)&CStream_QueryInterface, (void*)&CStream_AddRef,     (void*)&CStream_Release,
    (void*)&CStream_Read,           (void*)&CStream_Write,      (void*)&CStream_Seek,
    (void*)&CStream_SetSize,        (void*)&CStream_CopyTo,     (void*)&CStream_Commit,
    (void*)&CStream_Revert,         (void*)&CStream_LockRegion, (void*)&CStream_UnlockRegion,
    (void*)&CStream_Stat,           (void*)&CStream_Clone,
};
// What the PDB names CStream::vftable keeps pointing at the table above.
void* CStream_vftable[1] = {(void*)CStream_vtbl_};      // modules.h declares it

// The vtable's address has to be taken (`s->vtbl = ...` in imeta.obj's IMetaWrite / IMetaEmit), or the linker
// drops the table. Nothing here calls this; it keeps the table alive.
void** __stdcall CStream_vftable_addr(void)
{
    return (void**)CStream_vtbl_;
}

#define S_OK_ 0L
#define E_NOINTERFACE_ ((long)0x80004002)
#define E_FAIL_ ((long)0x80004005)
#define STG_E_INVALIDFUNCTION_ ((long)0x80030001)

// 10cd0300
// @ 0x10cd0300 CStream_QueryInterface
__forceinline static int __fastcall CStream_EqualGuid_(const CSTREAM_GUID* a, const CSTREAM_GUID* b)
{
    return memcmp(a, b, 16) == 0;
}
long __stdcall CStream_QueryInterface(CStream* self, const CSTREAM_GUID* riid, void** ppv)
{
    if (CStream_EqualGuid_(riid, &IID_IStream_) || CStream_EqualGuid_(riid, &IID_IUnknown_)) {
        *ppv = self;
        (*(unsigned long (__stdcall **)(CStream*))&self->vtbl[1])(self);    // AddRef
        return S_OK_;
    }
    *ppv = 0;
    return E_NOINTERFACE_;
}

// 10cd0450
// @ 0x10cd0450 CStream_AddRef
unsigned long __stdcall CStream_AddRef(CStream* self)
{
    self->refs++;
    return self->refs;
}

// 10cd0460 (delete: C++ operator delete, ??3@YAXPAX@Z)
// @ 0x10cd0460 CStream_Release
void __cdecl msvcrt_operator_delete(void* p);            // MSVCRT.lib ??3@YAXPAX@Z (import thunk 0x10cd6cf8)
unsigned long __stdcall CStream_Release(CStream* self)
{
    int r = --self->refs;
    if (r == 0)
        msvcrt_operator_delete(self);
    return r;
}

// 10cd0480
// @ 0x10cd0480 CStream_Read
long __stdcall CStream_Read(CStream* self, void* pv, unsigned long cb, unsigned long* pcbRead)
{
    ICE(0x46);
}

// 10cd04a0 Write: hand the bytes to the callback; report the running total. pcbWritten is dereferenced
// unconditionally (the original has no null test: the IL metadata emitter always passes one).
// @ 0x10cd04a0 CStream_Write
long __stdcall CStream_Write(CStream* self, const void* pv, unsigned long cb, unsigned long* pcbWritten)
{
    if (self->write((void*)pv, cb) == 0)
        return E_FAIL_;
    *pcbWritten = self->pos;
    return S_OK_;
}

// 10cd04d0 Seek: only "stay where you are" is supported. A high half of 0 or -1 passes; the three origin codes
// come before the position test, so STG_E_INVALIDFUNCTION has its own exit below the body.
// @ 0x10cd04d0 CStream_Seek
long __stdcall CStream_Seek(CStream* self, CSTREAM_LARGE off, unsigned long origin, CSTREAM_LARGE* newpos)
{
    if (off.u.hi != 0 && off.u.hi != -1)
        return E_FAIL_;
    switch (origin) {
    default:
        return STG_E_INVALIDFUNCTION_;
    case 0: case 1: case 2:
        break;
    }
    if (off.u.lo != self->pos)
        return E_FAIL_;     // merged with the high-half E_FAIL exit above
    if (newpos != 0) {
        newpos->u.lo = off.u.lo;
        newpos->u.hi = 0;
    }
    return S_OK_;
}

// 10cd0520
// @ 0x10cd0520 CStream_SetSize
long __stdcall CStream_SetSize(CStream* self, CSTREAM_LARGE size)
{
    ICE(0x81);
}

// 10cd0540
// @ 0x10cd0540 CStream_CopyTo
long __stdcall CStream_CopyTo(CStream* self, void* dest, CSTREAM_LARGE cb, CSTREAM_LARGE* read, CSTREAM_LARGE* written)
{
    ICE(0x89);
}

// 10cd0560
// @ 0x10cd0560 CStream_Commit
long __stdcall CStream_Commit(CStream* self, unsigned long flags)
{
    ICE(0x91);
}

// 10cd0580
// @ 0x10cd0580 CStream_Revert
long __stdcall CStream_Revert(CStream* self)
{
    ICE(0x99);
}

// 10cd05a0
// @ 0x10cd05a0 CStream_LockRegion
long __stdcall CStream_LockRegion(CStream* self, CSTREAM_LARGE off, CSTREAM_LARGE cb, unsigned long type)
{
    ICE(0xa1);
}

// 10cd05c0
// @ 0x10cd05c0 CStream_UnlockRegion
long __stdcall CStream_UnlockRegion(CStream* self, CSTREAM_LARGE off, CSTREAM_LARGE cb, unsigned long type)
{
    ICE(0xa9);
}

// 10cd05e0
// @ 0x10cd05e0 CStream_Stat
long __stdcall CStream_Stat(CStream* self, void* statstg, unsigned long flags)
{
    ICE(0xb1);
}

// 10cd0600
// @ 0x10cd0600 CStream_Clone
long __stdcall CStream_Clone(CStream* self, void** ppstm)
{
    ICE(0xb9);
}
