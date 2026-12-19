// ccoffauxsym.obj (link.exe 0x415f40-0x416250): CCoffAuxSymT<IMAGE_FILE> / <IMAGE_FILE_EX>, the ICOFFAuxSym view of one
// auxiliary symbol record of an object file (18 bytes, or 20 for /bigobj). Every accessor reads one field of the
// record, so most bodies are identical across the two instantiations and across fields of equal offset and type
// (linker ICF folds them: one VA, several names). Status: ccoffauxsym.md.
#include "link.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */

class IMAGE_FILE { };                   // object-file flavours (objfile.obj): 18-byte symbols
class IMAGE_FILE_EX { };                // /bigobj: 20-byte symbols

// the common view of an aux record (section definition, function definition, .file, CLR token all use these offsets)
struct AUXREC {
    unsigned long dw0;                  // 0x00 section: Length; function: TagIndex; also NewSymCrc
    unsigned short w4;                  // 0x04 section: NumberOfRelocations; function: low word of TotalSize
    unsigned short w6;                  // 0x06 section: NumberOfLinenumbers
    unsigned long dw8;                  // 0x08 section: CheckSum
    unsigned short wNumber;             // 0x0c section: Number (associative section)
    unsigned char bSelection;           // 0x0e section: COMDAT selection
    unsigned char b0f;                  // 0x0f
    unsigned short wNumberHigh;         // 0x10 high word of Number for selection 8 / EX records
};

struct __declspec(uuid("63c3815f-9ffa-48cd-8b2b-472e795fba94")) ICOFFAuxSym : public IUnknown {
    virtual long __stdcall ISection(int* pisec) = 0;
    virtual long __stdcall MiscTotalSize(unsigned long* pcb) = 0;
    virtual long __stdcall ImgAuxSym(unsigned char* pb) = 0;
    virtual long __stdcall CRelocs(unsigned long* pc) = 0;
    virtual long __stdcall MiscLineNo(unsigned long* pc) = 0;
    virtual long __stdcall CLineNo(unsigned long* pc) = 0;
    virtual long __stdcall CheckSum(unsigned long* pdw) = 0;
    virtual long __stdcall SelType(unsigned char* pb) = 0;
    virtual long __stdcall Length(unsigned long* pcb) = 0;
    virtual long __stdcall NewSymCrc(unsigned long* pdw) = 0;
    virtual long __stdcall TagIndex(unsigned long* pdw) = 0;
    virtual long __stdcall AuxType(unsigned char* pb) = 0;
    virtual long __stdcall FileName(unsigned char* pb, unsigned long cb) = 0;
    virtual long __stdcall TokenDef(unsigned long* pdw) = 0;
};

template <class T> class CCoffAuxSymT : public ICOFFAuxSym {
public:
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);        // 0x415fd0
    virtual unsigned long __stdcall AddRef(void) { return ++cRef; }
    virtual unsigned long __stdcall Release(void);                              // 0x416030
    virtual long __stdcall ISection(int* pisec);                                // 0x415f40 / 0x415f90
    virtual long __stdcall MiscTotalSize(unsigned long* pcb);                   // 0x415fb0
    virtual long __stdcall ImgAuxSym(unsigned char* pb);                        // 0x416040 / 0x416070
    virtual long __stdcall CRelocs(unsigned long* pc);                          // 0x4160a0
    virtual long __stdcall MiscLineNo(unsigned long* pc);                       // 0x4160a0
    virtual long __stdcall CLineNo(unsigned long* pc);                          // 0x4160c0
    virtual long __stdcall CheckSum(unsigned long* pdw);                        // 0x4160e0
    virtual long __stdcall SelType(unsigned char* pb);                          // 0x416100
    virtual long __stdcall Length(unsigned long* pcb);                          // 0x416120
    virtual long __stdcall NewSymCrc(unsigned long* pdw);                       // 0x416120
    virtual long __stdcall TagIndex(unsigned long* pdw);                        // 0x416120
    virtual long __stdcall AuxType(unsigned char* pb);                          // 0x416140
    virtual long __stdcall FileName(unsigned char* pb, unsigned long cb);       // 0x416160
    virtual long __stdcall TokenDef(unsigned long* pdw);                        // 0x416190
    unsigned long cRef;                 // 0x04
    AUXREC* paux;                       // 0x08 the record inside the object's symbol table
};

// (the SDK's inline IsEqualGUID, `_IsEqualGUID@8` at 0x4161b0, is emitted into this object because the code below calls it)

/* end of local declarations */

// @ 0x00415f40
template <> long __stdcall CCoffAuxSymT<IMAGE_FILE>::ISection(int* pisec)
{
    if (paux->bSelection == 5) {                        // IMAGE_COMDAT_SELECT_ASSOCIATIVE: a 16-bit number
        int isec = (short)paux->wNumber;
        if ((unsigned short)isec <= 0xfeff)
            isec = (unsigned short)isec;
        *pisec = isec;
        return 0;
    }
    if (paux->bSelection == 8) {                        // the number continues in the high word
        *pisec = paux->wNumberHigh << 16 | paux->wNumber;
        return 0;
    }
    return E_FAIL;
}

// @ 0x00415f90
template <> long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::ISection(int* pisec)
{
    *pisec = paux->wNumberHigh << 16 | paux->wNumber;
    return 0;
}

// @ 0x00415fb0
template <class T> long __stdcall CCoffAuxSymT<T>::MiscTotalSize(unsigned long* pcb)
{
    *pcb = *(unsigned long*)&paux->w4;
    return 0;
}

// @ 0x00415fd0
template <class T> long __stdcall CCoffAuxSymT<T>::QueryInterface(const GUID& riid, void** ppv)
{
    *ppv = NULL;
    if (!IsEqualGUID(riid, IID_IUnknown) && !IsEqualGUID(riid, __uuidof(ICOFFAuxSym)))
        return E_NOINTERFACE;
    ICOFFAuxSym* p = this;
    *ppv = p;
    if (p == NULL)
        return E_NOINTERFACE;
    p->AddRef();
    return 0;
}

// @ 0x00416030
template <class T> unsigned long __stdcall CCoffAuxSymT<T>::Release(void)
{
    return --cRef;
}

// @ 0x00416040
template <> long __stdcall CCoffAuxSymT<IMAGE_FILE>::ImgAuxSym(unsigned char* pb)
{
    memcpy(pb, paux, 18);                               // IMAGE_AUX_SYMBOL
    return 0;
}

// @ 0x00416070
template <> long __stdcall CCoffAuxSymT<IMAGE_FILE_EX>::ImgAuxSym(unsigned char* pb)
{
    memcpy(pb, paux, 20);                               // IMAGE_AUX_SYMBOL_EX
    return 0;
}

// @ 0x004160a0
template <class T> long __stdcall CCoffAuxSymT<T>::CRelocs(unsigned long* pc)
{
    *pc = paux->w4;
    return 0;
}

// @ 0x004160a0 (same body as CRelocs: Misc.LnSz.Linenumber is also the word at 4)
template <class T> long __stdcall CCoffAuxSymT<T>::MiscLineNo(unsigned long* pc)
{
    *pc = paux->w4;
    return 0;
}

// @ 0x004160c0
template <class T> long __stdcall CCoffAuxSymT<T>::CLineNo(unsigned long* pc)
{
    *pc = paux->w6;
    return 0;
}

// @ 0x004160e0
template <class T> long __stdcall CCoffAuxSymT<T>::CheckSum(unsigned long* pdw)
{
    *pdw = paux->dw8;
    return 0;
}

// @ 0x00416100
template <class T> long __stdcall CCoffAuxSymT<T>::SelType(unsigned char* pb)
{
    *pb = paux->bSelection;
    return 0;
}

// @ 0x00416120
template <class T> long __stdcall CCoffAuxSymT<T>::Length(unsigned long* pcb)
{
    *pcb = paux->dw0;
    return 0;
}

// @ 0x00416120
template <class T> long __stdcall CCoffAuxSymT<T>::NewSymCrc(unsigned long* pdw)
{
    *pdw = paux->dw0;
    return 0;
}

// @ 0x00416120
template <class T> long __stdcall CCoffAuxSymT<T>::TagIndex(unsigned long* pdw)
{
    *pdw = paux->dw0;
    return 0;
}

// @ 0x00416140
template <class T> long __stdcall CCoffAuxSymT<T>::AuxType(unsigned char* pb)
{
    *pb = *(unsigned char*)paux;
    return 0;
}

// @ 0x00416160
template <class T> long __stdcall CCoffAuxSymT<T>::FileName(unsigned char* pb, unsigned long cb)
{
    if (cb >= 0x12 && pb != NULL) {
        memcpy(pb, paux, cb);
        return 0;
    }
    return E_INVALIDARG;
}

// @ 0x00416190
template <class T> long __stdcall CCoffAuxSymT<T>::TokenDef(unsigned long* pdw)
{
    *pdw = *(unsigned long*)((unsigned char*)paux + 2);
    return 0;
}

// @ 0x004161b0 regs: eax=b ecx=a (guiddef.h's IsEqualGUID, emitted here as a static)

// explicit instantiations: the vtables of both flavours (0x415f40-0x4161b0)
template class CCoffAuxSymT<IMAGE_FILE>;
template class CCoffAuxSymT<IMAGE_FILE_EX>;
