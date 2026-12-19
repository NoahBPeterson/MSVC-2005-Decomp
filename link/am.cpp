// am.obj (link.exe 0x412200-0x413e40): small allocation/file wrappers (PvAlloc, operator new/delete, FileSeek,
// FileWrite), the ARM/Thumb (and WinCE) machine support: thunk records and emission, the per-relocation fixup routine
// ApplyArmFixups, base-relocation counting, the hazard check, plus a few odd helpers (CRC32, TkFromSz, MOD::Close).
// Status: am.md.  Compiled with /EHsc (ApplyArmFixups, CArmBaseRelocs and CheckArmCodePad have C++ EH: COM smart
// pointers and temporary wide-string copies of symbol names).
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SEC; struct GRP; struct CON; struct MOD; struct EXTERNAL; struct ST; struct ARMTHUNKINFO; struct XFIXUP; struct FIXUP;
class IMAGE; class PdataMgr;
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFSymTabRW; struct ILinkDataRO;

// ---- COM interfaces (vtable slots confirmed by the calls) ----
struct ICOFFName {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetName(const char** psz, unsigned long* pcch) = 0;     // +0x0c
};
struct ICOFFSymRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;                      // +0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                               // +0x04
    virtual unsigned long __stdcall Release(void) = 0;                              // +0x08
    virtual long __stdcall v3(void) = 0;                                            // +0x0c
    virtual long __stdcall GetSection(int* pisec) = 0;                              // +0x10 -1: absolute
    virtual long __stdcall v5(void) = 0;                                            // +0x14
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                  // +0x18
    virtual long __stdcall v7(void) = 0;                                            // +0x1c
    virtual long __stdcall GetNameObj(ICOFFName** pp) = 0;                          // +0x20
    virtual long __stdcall v9(void) = 0;                                            // +0x24
    virtual long __stdcall GetType(unsigned long* pul) = 0;                         // +0x28
    virtual long __stdcall GetValue(unsigned long* pul) = 0;                        // +0x2c
};
struct ICOFFSymRW : ICOFFSymRO { };
struct ICOFFSymTabRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** ppsym) = 0;   // +0x10
};
struct ICOFFSymTabRW {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRW** ppsym) = 0;   // +0x10
};
struct ILinkDataRO {                                                                // raw section data of a module
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetData(unsigned char** ppb, unsigned long* pcb) = 0;    // +0x0c
};
struct IModObj {                                                                    // MOD +0xb8: the module's COM object
    virtual long __stdcall v0(void) = 0;
    virtual long __stdcall v1(void) = 0;
    virtual long __stdcall v2(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual void __stdcall Close(bool f) = 0;                                       // +0x10 (MOD +0xc0 clear)
    virtual void __stdcall CloseAlt(bool f) = 0;                                    // +0x14 (MOD +0xc0 set)
};
template <class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(0) { }
    ~COMRefPtr() { if (p != 0) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};
template <class K> class HashClassCRC { };
template <class K, class V, class H> class Map {
    LTCG_ROOTS;
public:
    int map(K key, V* pval) const;                                              // 0x412430
protected:
    int find(K key, unsigned int* pi) const;                                    // 0x498c00
    char _pad[0xc];
    V* rgval;                                                                   // 0x0c values, indexed by find's result
};
struct TOKMAP { unsigned long f0; Map<unsigned int, unsigned int, HashClassCRC<unsigned int> > map; };

// ---- link.exe records (only the fields this module touches; offsets from the disassembly) ----
struct SEC {
    union {
        char _size[0x30];
        AT(0x10, short, isec)
        AT(0x14, unsigned long, rva)
    };
};
struct GRP {
    union {
        char _size[0x44];
        AT(0x08, SEC*, psec)
    };
};
struct CON {
    union {
        char _size[0x40];
        AT0(unsigned long, rva)
        AT(0x04, unsigned long, flags)          // 8: no alignment, 0x20000: Thumb code
        AT(0x08, unsigned long, cb)
        AT(0x0c, unsigned long, ibFile)
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x35, unsigned char, bFlags35)       // bit 1: has misaligned ADDR32 relocations
    };
    void __cdecl Error(unsigned int msg, ...) const;        // 0x429250
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x4292b0
};
struct MOD {
    union {
        char _size[0xc4];
        AT(0x50, TOKMAP*, ptok)                 // token map holder
        AT(0x9c, CON*, rgcon)                   // the module's contributions (0x40 bytes each)
        AT(0xb8, IModObj*, pobj)
        AT(0xc0, bool, fAlt)
    };
    void Close(bool f);                                                         // 0x4123d0
    bool FGetRawDataForIsec(unsigned long isec, COMRefPtr<ILinkDataRO>& pdata); // 0x47f650
    void __cdecl Warning(unsigned int msg, ...) const;                          // 0x47f3d0
};
struct EXTERNAL {
    union {
        char _size[0x30];
        AT0(unsigned long, flags)               // 1 defined, 0x4040 skip, 0x40000000/0x80000000 thunk wanted
        AT(0x08, unsigned long, ibValue)
        AT(0x10, CON*, pcon)
        AT(0x1c, unsigned long, rva)
    };
};
struct ST {
    union {
        char _size[0x30];
        AT(0x0c, HT*, pht)
    };
    EXTERNAL* SearchExternSz(const char* sz);                                   // 0x495340
};
class PdataMgr {
public:
    void SaveDebugFixup(unsigned short, unsigned short, unsigned long, unsigned long);   // 0x487a10
    void AddBaseRelocation(unsigned short, unsigned long, int);                          // 0x487300
};
class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x03c, unsigned long, ulImageBase)
        AT(0x040, unsigned short, wMachine)             // 0x1c2: Thumb
        AT(0x042, unsigned short, cSec)
        AT(0x074, unsigned long, cbSecAlign)
        AT(0x078, unsigned long, cbFileAlign)
        AT(0x152, bool, fFixed)                         // no base relocations
        AT(0x161, bool, fIcf)
        AT(0x162, bool, fOptRef)
        AT(0x188, unsigned long, dwDbgFlags)            // bit 1: save fixups
        AT(0x200, unsigned long, dwOpt)
        AT(0x250, ST*, pst)
        AT(0x29c, unsigned long, cArmThunkReloc)
        AT(0x34c, PdataMgr*, ppdata)
    };
    SEC* PsecFindIsec(int isec);                                // 0x4275a0
    bool FBuildGraph(void) const;                               // 0x412360
};
struct WSZTEMPUTF8 {                    // a UTF-16 copy of a UTF-8 string that frees itself
    wchar_t* wsz;
    WSZTEMPUTF8(const char* sz) : wsz(WszDupUtf8(sz)) { }
    ~WSZTEMPUTF8();                                             // 0x412380
};

enum ThunkType { THUNK_ARM2THUMB = 0, THUNK_THUMB2ARM = 1 };
struct ARMTHUNKINFO {                   // one thunk to emit, 12 or 16 bytes in the region
    ThunkType type;                     // 0x00
    unsigned long cbOff;                // 0x04 offset in the region
    unsigned long target;               // 0x08 the symbol's value
    ARMTHUNKINFO* pnext;                // 0x0c
};
struct THUMB2ARMTHUNK { unsigned char code[12]; unsigned long target; };      // 0x4a53cc (push r3; ldr r3,...; bx ip)
struct ARM2THUMBTHUNK { unsigned char code[8]; unsigned long target; };       // 0x4a53dc (ldr ip,[pc]; bx ip)
struct ARMTHUNKREGION {                 // 0x4a53e8
    CON* pcon;                          // 0x00 the contribution that holds the thunks
    ARMTHUNKINFO* phead;                // 0x04
    ARMTHUNKINFO** pptail;              // 0x08
    unsigned long cbOff;                // 0x0c offset of the thunks in the contribution
    unsigned long f10;
    unsigned long cbTotal;              // 0x14 bytes of thunks (counted by ArmThunkCount)
    unsigned long cbCur;                // 0x18 offset of the next thunk
};
struct XFIXUP { unsigned short wType; unsigned short w2; unsigned long rva; unsigned long val; };    // 12 bytes
struct FIXUP { unsigned long kind; unsigned long rva; unsigned long val; unsigned long ul; unsigned long lo; unsigned long hi; };  // 0x18 bytes

extern bool fCtrlCSignal;                           // 0x4a6248
extern FI** rgpfi;                                  // 0x4a5898
extern int FileWriteHandle;                         // 0x4a6238
extern struct BASE_RELOC* pbrCur;                   // 0x4a5e8c
extern struct SEC* psecException;                   // 0x4a5ee8
extern struct SEC* psecDebug;                       // 0x4a5eec
extern struct EXTERNAL* pextGp;                     // 0x4a5a70
extern unsigned long rvaGp;                         // 0x4a5a14
extern unsigned long rvaGpMax;                      // 0x4a5a10
extern void* bvGprel;                               // 0x4a59ec
extern void* bvBr11Target;                          // 0x4a59f0
extern void* bvBr24Target;                          // 0x4a59f4
extern bool fImageMappedAsFile;                     // 0x4a5a6d
extern bool (__stdcall* FSkipRelocation)(struct CON*, unsigned short, bool);                          // 0x4a623c
extern unsigned long (__stdcall* pfnCbAdjustForDynamicBase)(unsigned long, unsigned long, struct _IMAGE_RELOCATION*, unsigned long);   // 0x4a6240
extern void (__stdcall* ApplyFixups)(struct CON*, struct _IMAGE_RELOCATION*, unsigned long, unsigned char*, class COMRefPtr<struct ICOFFSymTabRW>&, class IMAGE*, unsigned long, unsigned long const*);   // 0x4a6244
struct BASE_RELOC { unsigned short wType; unsigned short wExtra; unsigned long rva; unsigned long ulExtra; };   // 12 bytes
extern THUMB2ARMTHUNK Thumb2ArmThunk;               // 0x4a53cc
extern ARM2THUMBTHUNK Arm2ThumbThunk;               // 0x4a53dc
extern ARMTHUNKREGION ArmThunkRegion;               // 0x4a53e8

// prototypes of other modules' functions this one calls
unsigned long __stdcall MappedWrite(FI* pfi, const void* pv, unsigned long cb);                                      // 0x415550
unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb);                                    // 0x414db0
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rvaFix, unsigned long rvaTarget);   // 0x46b600
unsigned short __stdcall WExtraFromScType(unsigned char sc, unsigned short w);                                       // 0x46b550
void __stdcall CountFixupError(IMAGE* pimage);                                                                      // 0x475630
const char* __stdcall SzSymbol(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym);                                        // 0x480e70
const char* __stdcall SzNameFromISec(IMAGE* pimage, int isec);                                                       // 0x48abe0
unsigned long __stdcall RvaAlign(unsigned long rva, unsigned long flags);                                            // 0x492ce0
bool __stdcall bv_setAndReadBit(void* bv, unsigned int i);                                                           // 0x4932e0
void __stdcall ProcessRelocForTCE(CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, _IMAGE_RELOCATION* prel);            // 0x4973a0
template <class A, class B> unsigned int __stdcall TkFromCoffSym(A* pa, B* psym);                                    // 0x4944f0

static __forceinline void PushHtEnum(HT* pht)               // begin an enumeration (hash.obj's state record, inlined)
{
    HTENUM* penumOld = pht->penum;
    unsigned long* pen = (unsigned long*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, 0x10);
    if (!pen) Fatal(NULL, LNK_OUTOFMEMORY);
    pht->penum = (HTENUM*)pen;
    pen[3] = (unsigned long)penumOld;
    pen[0] = 0; pen[1] = 0; pen[2] = 0;
}
static __forceinline void PopHtEnum(HT* pht)
{
    HTENUM* pen = pht->penum;
    pht->penum = (HTENUM*)((unsigned long*)pen)[3];
    HeapFree(Heap::hheap, 0, pen);
}

// 0x4a53cc: the thunk templates (little-endian Thumb / ARM code, the target address follows)
THUMB2ARMTHUNK Thumb2ArmThunk = { { 0x08, 0xb4, 0x02, 0x4b, 0x9c, 0x46, 0x08, 0xbc, 0x60, 0x47, 0x00, 0x00 }, 0 };
ARM2THUMBTHUNK Arm2ThumbThunk = { { 0x00, 0xc0, 0x9f, 0xe5, 0x1c, 0xff, 0x2f, 0xe1 }, 0 };
ARMTHUNKREGION ArmThunkRegion = { 0, 0, &ArmThunkRegion.phead, 0, 0, 0, 0 };

// @ 0x00412200 regs: edx=pb ebx=cb
namespace PDBCRC32 {
unsigned long __stdcall SigForPbCb(unsigned char* pb, unsigned int cb, unsigned long ulSig)
{
    static const unsigned long rgcrc[256] = {
        0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f,
        0xe963a535, 0x9e6495a3, 0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988,
        0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91, 0x1db71064, 0x6ab020f2,
        0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
        0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9,
        0xfa0f3d63, 0x8d080df5, 0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172,
        0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b, 0x35b5a8fa, 0x42b2986c,
        0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
        0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423,
        0xcfba9599, 0xb8bda50f, 0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924,
        0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d, 0x76dc4190, 0x01db7106,
        0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
        0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d,
        0x91646c97, 0xe6635c01, 0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e,
        0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457, 0x65b0d9c6, 0x12b7e950,
        0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
        0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7,
        0xa4d1c46d, 0xd3d6f4fb, 0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0,
        0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9, 0x5005713c, 0x270241aa,
        0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
        0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81,
        0xb7bd5c3b, 0xc0ba6cad, 0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a,
        0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683, 0xe3630b12, 0x94643b84,
        0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
        0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb,
        0x196c3671, 0x6e6b06e7, 0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc,
        0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5, 0xd6d6a3e8, 0xa1d1937e,
        0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
        0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55,
        0x316e8eef, 0x4669be79, 0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236,
        0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f, 0xc5ba3bbe, 0xb2bd0b28,
        0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
        0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f,
        0x72076785, 0x05005713, 0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38,
        0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21, 0x86d3d2d4, 0xf1d4e242,
        0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
        0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69,
        0x616bffd3, 0x166ccf45, 0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2,
        0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db, 0xaed16a4a, 0xd9d65adc,
        0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
        0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693,
        0x54de5729, 0x23d967bf, 0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94,
        0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d,
    };
    unsigned long crc = 0xffffffff;
    for (unsigned int i = 0; i < 4; i++)
        crc = (crc >> 8) ^ rgcrc[(crc & 0xff) ^ pb[i]];
    return crc;
}
}

// @ 0x00412240 regs: eax=cb
void* __stdcall PvAlloc(unsigned int cb)
{
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pv;
}

// @ 0x00412260 regs: eax=pv
void __cdecl operator delete[](void* pv)
{
    HeapFree(Heap::hheap, 0, pv);
}

// @ 0x00412260 regs: eax=pv
void __stdcall FreePv(void* pv)
{
    HeapFree(Heap::hheap, 0, pv);
}

// @ 0x00412280
void* __cdecl operator new(unsigned int cb)
{
    void* pv = HeapAlloc(Heap::hheap, 0, cb);
    if (pv == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pv;
}

// @ 0x004122b0
void __cdecl operator delete(void* pv)
{
    HeapFree(Heap::hheap, 0, pv);
}

// @ 0x004122d0 regs: eax=origin ecx=ib (fd unused: the output handle)
long __stdcall FileSeek(int fd, long ib, int origin)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (pfi->flags & 8)
        return MappedSeek(pfi, ib, origin, NULL);
    return BufferedSeek(pfi, ib, origin);
}

// @ 0x00412320 regs: eax=pv ecx=pfi
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (pfi->flags & 8)
        return MappedWrite(pfi, pv, cb);
    return BufferedWrite(pfi, pv, cb);
}

// @ 0x00412360 regs: eax=this
bool IMAGE::FBuildGraph(void) const
{
    if (!this->fOptRef && !this->fIcf)
        return false;
    return true;
}

// @ 0x00412380 regs: eax=this
WSZTEMPUTF8::~WSZTEMPUTF8()
{
    HeapFree(Heap::hheap, 0, this->wsz);
}

// @ 0x004123a0 regs: ecx=sz (the token is parsed as hex)
bool __stdcall TkFromSz(const char* sz, unsigned int& tk)
{
    char* pchEnd = (char*)sz;
    tk = strtoul(sz, &pchEnd, 16);
    return *pchEnd == '\0';
}

// @ 0x004123d0 regs: eax=this cl=f
void MOD::Close(bool f)
{
    if (this->fAlt)
        this->pobj->CloseAlt(f);
    else
        this->pobj->Close(f);
}

// @ 0x00412400 regs: ecx=wType edx=rva: append a base relocation record
void __stdcall StoreBaseRelocation(unsigned short wType, unsigned long rva, int swExtra, unsigned long ulExtra, bool f)
{
    pbrCur->wType = wType;
    pbrCur->rva = rva;
    pbrCur->wExtra = (unsigned short)ulExtra;
    pbrCur->ulExtra = swExtra;
    pbrCur++;
}

// @ 0x00412430 regs: eax=this ecx=key
template <class K, class V, class H>
int Map<K, V, H>::map(K key, V* pval) const
{
    unsigned int i;
    if (!this->find(key, &i))
        return 0;
    *pval = this->rgval[i];
    return 1;
}
template int Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >::map(unsigned int, unsigned int*) const;

// @ 0x00412470 regs: eax=pimage: add up the bytes of thunks the defined externals need
void __stdcall ArmThunkCount(IMAGE* pimage)
{
    HT* pht = pimage->pst->pht;
    PushHtEnum(pht);
    ELEMENT* pel;
    while ((pel = PelementEnumerateNext_HT(pht)) != NULL && pel->pv != NULL) {
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        if ((pext->flags & 1) && !(pext->flags & 0x4040) && pext->pcon != NULL) {
            if (pext->pcon->flags & 0x20000) {
                if (pext->flags & 0x40000000)
                    ArmThunkRegion.cbTotal += 0xc;
            } else if ((long)pext->flags < 0) {
                ArmThunkRegion.cbTotal += 0x10;
            }
        }
    }
    PopHtEnum(pht);
}

// @ 0x00412540
void __stdcall ArmThunkRelocationsCount(IMAGE* pimage)
{
    if (pimage->fFixed)
        return;
    HT* pht = pimage->pst->pht;
    int c = 0;
    PushHtEnum(pht);
    ELEMENT* pel;
    while ((pel = PelementEnumerateNext_HT(pht)) != NULL && pel->pv != NULL) {
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        if ((pext->flags & 1) && !(pext->flags & 0x4040) && pext->pcon != NULL) {
            if (pext->pcon->flags & 0x20000) {
                if (pext->flags & 0x40000000)
                    c++;
            } else if ((long)pext->flags < 0) {
                c++;
            }
        }
    }
    PopHtEnum(pht);
    pimage->cArmThunkReloc += c;
}

// @ 0x00412610 regs: ecx=target (the type is not compared)
ARMTHUNKINFO* __stdcall ArmThunkInfoSearch(ThunkType type, unsigned long target)
{
    ARMTHUNKINFO* p;
    for (p = ArmThunkRegion.phead; p != NULL && p->target != target; p = p->pnext)
        ;
    return p;
}

// @ 0x00412630 regs: esi=type
ARMTHUNKINFO* __stdcall ArmThunkInfoAdd(ThunkType type, unsigned long target)
{
    ARMTHUNKINFO* p = (ARMTHUNKINFO*)PvAlloc(sizeof(ARMTHUNKINFO));
    p->type = type;
    p->cbOff = ArmThunkRegion.cbCur;
    p->pnext = NULL;
    p->target = target;
    *ArmThunkRegion.pptail = p;
    ArmThunkRegion.pptail = &p->pnext;
    ArmThunkRegion.cbCur += (type != 0) * 4 + 0xc;
    return p;
}

// @ 0x00412690: write the collected thunks into their contribution and free the list
void __stdcall ArmEmitThunks(IMAGE* pimage)
{
    ARMTHUNKINFO* p = ArmThunkRegion.phead;
    if (ArmThunkRegion.pcon == NULL) {
        ARMTHUNKINFO* pnext;
        for (; p != NULL; p = pnext) {
            pnext = p->pnext;
            HeapFree(Heap::hheap, 0, p);
        }
        ArmThunkRegion.phead = NULL;
        return;
    }
    FileSeek(FileWriteHandle, ArmThunkRegion.pcon->ibFile - ArmThunkRegion.pcon->rva + ArmThunkRegion.cbOff, 0);
    while (p != NULL) {
        unsigned long va = p->target + pimage->ulImageBase;
        ARMTHUNKINFO* pnext = p->pnext;
        if (p->type == THUNK_ARM2THUMB) {
            Arm2ThumbThunk.target = va;
            FileWrite(FileWriteHandle, &Arm2ThumbThunk, sizeof(Arm2ThumbThunk));
        } else {
            Thumb2ArmThunk.target = va;
            FileWrite(FileWriteHandle, &Thumb2ArmThunk, sizeof(Thumb2ArmThunk));
        }
        HeapFree(Heap::hheap, 0, p);
        p = pnext;
    }
    ArmThunkRegion.phead = NULL;
}

// @ 0x00412830 regs: ebp=this? (the CON is on the stack)
bool __stdcall FArmSkipRelocation(CON* pcon, unsigned short wType, bool f)
{
    switch (wType) {
    case 0:
        return true;
    case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 0xe: case 0xf:
        return false;
    }
    pcon->Fatal(0x4a6, wType);
    return false;
}

// @ 0x00412880: apply the fixups of one contribution (ARM / Thumb): rewrite each relocated field in pbRaw
void __stdcall ApplyArmFixups(CON* pcon, _IMAGE_RELOCATION* prel, unsigned long crel, unsigned char* pbRaw,
                              COMRefPtr<ICOFFSymTabRW>& psymtab, IMAGE* pimage, unsigned long rvaBase,
                              const unsigned long* rgul)
{
    bool fFixed = pimage->fFixed;
    bool fThumb = pimage->wMachine == 0x1c2;
    bool fDebugSec = pcon->pgrp->psec == psecDebug;
    bool fSaveDbg = ((pimage->dwDbgFlags >> 1) & 1) && !fDebugSec;
    bool fException = pcon->pgrp->psec == psecException;
    unsigned long rvaCon = pcon->rva;

    for (; crel != 0; crel--, prel++) {
        if (prel->Type == 0)
            continue;
        switch (prel->Type) {
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 0xe: case 0xf:
            break;
        default:
            pcon->Fatal(0x4a6, prel->Type);
        }

        unsigned long off = prel->VirtualAddress - rvaBase;     // offset of the field in the raw data
        unsigned long rvaFix = rvaCon + off;                    // its rva
        COMRefPtr<ICOFFSymRW> psym;
        int isec;
        unsigned long value;
        unsigned char sc;
        unsigned long wExtra = 0;
        if (psymtab->GetSymbol(prel->SymbolTableIndex, &psym) < 0 || psym->GetSection(&isec) < 0 ||
            psym->GetValue(&value) < 0 || psym->GetStorageClass(&sc) < 0)
            pcon->Fatal(0x4d3);
        if (psecException != NULL && isec != 0 && psecException->isec == isec) {
            pcon->Error(0x7e8);
            CountFixupError(pimage);
        }
        bool fAbs;
        unsigned long vaTarget;                                 // value + image base (absolute symbols: as is)
        if (isec == -1) {
            fAbs = true;
            vaTarget = value;
        } else {
            vaTarget = value + pimage->ulImageBase;
            fAbs = false;
        }
        bool fBlx = false;
        if (fSaveDbg && !fAbs) {
            unsigned long ulType;
            if (psym->GetType(&ulType) < 0)
                pcon->Fatal(0x4d3);
            wExtra = WExtraFromScType(sc, (unsigned short)ulType);
            if (pextGp != NULL && value == pextGp->rva && (sc == 2 || sc == 0x69)) {
                if (strncmp(SzSymbol(pcon, psym), "_gp", 4) == 0)
                    wExtra |= 1;
            }
        }
        if (fThumb && (sc == 2 || sc == 0x69)) {
            EXTERNAL* pext = pimage->pst->SearchExternSz(SzSymbol(pcon, psym));
            if ((pext->flags & 1) && pext->pcon != NULL) {
                switch (prel->Type) {
                case 3:
                    if (pext->pcon->flags & 0x20000) {      // ARM branch to Thumb code: go through a thunk
                        ARMTHUNKINFO* pinfo = ArmThunkInfoSearch(THUNK_ARM2THUMB, value);
                        if (pinfo == NULL) {
                            pinfo = ArmThunkInfoAdd(THUNK_ARM2THUMB, value);
                            if (fSaveDbg)
                                SaveDebugFixup(1, (unsigned short)wExtra, pinfo->cbOff + ArmThunkRegion.cbOff + 8, value);
                            if (!fFixed)
                                StoreBaseRelocation(3, pinfo->cbOff + ArmThunkRegion.cbOff + 8, 0, isec, false);
                        }
                        isec = ArmThunkRegion.pcon->pgrp->psec->isec;
                        value = pinfo->cbOff + ArmThunkRegion.cbOff;
                        wExtra = 0x4000;
                    }
                    break;
                case 4:
                    if (!(pext->pcon->flags & 0x20000)) {   // Thumb branch to ARM code
                        ARMTHUNKINFO* pinfo = ArmThunkInfoSearch(THUNK_THUMB2ARM, value);
                        if (pinfo == NULL) {
                            pinfo = ArmThunkInfoAdd(THUNK_THUMB2ARM, value);
                            if (fSaveDbg)
                                SaveDebugFixup(1, (unsigned short)wExtra, pinfo->cbOff + ArmThunkRegion.cbOff + 0xc, value);
                            if (!fFixed)
                                StoreBaseRelocation(3, pinfo->cbOff + ArmThunkRegion.cbOff + 0xc, 0, isec, false);
                        }
                        isec = ArmThunkRegion.pcon->pgrp->psec->isec;
                        value = pinfo->cbOff + ArmThunkRegion.cbOff;
                        wExtra = 0x4000;
                    }
                    break;
                case 8:
                    fBlx = (pext->pcon->flags >> 0x11) & 1;
                    break;
                case 9:
                    fBlx = (~(pext->pcon->flags >> 0x11)) & 1;
                    break;
                }
            }
        }
        if (fSaveDbg && !fAbs) {
            if (fException)
                pimage->ppdata->SaveDebugFixup(prel->Type, (unsigned short)wExtra, rvaFix - rvaCon, value);
            else
                SaveDebugFixup(prel->Type, (unsigned short)wExtra, rvaFix, value);
        }
        unsigned long vaRel = fAbs ? value : vaTarget;          // absolute symbols keep their value

        unsigned long* pdw = (unsigned long*)(pbRaw + off);
        unsigned short* pw = (unsigned short*)(pbRaw + off);
        switch (prel->Type) {
        case 1:                                                 // ADDR32
            *pdw += vaRel;
            if (!fAbs) {
                if (fException)
                    pimage->ppdata->AddBaseRelocation((unsigned short)(rvaFix - rvaCon), isec, 0);
                else if (!fFixed)
                    StoreBaseRelocation(3, rvaFix, 0, isec, false);
            }
            break;
        case 2:                                                 // ADDR32NB
            if (fAbs) {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7e0, name.wsz, L"ADDR32NB");
                CountFixupError(pimage);
            }
            *pdw += value;
            break;
        case 3:                                                 // BRANCH24
        case 8:                                                 // BLX24
            if (fAbs && !fFixed) {
                const wchar_t* szType = fBlx ? L"BLX24" : L"BRANCH24";
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7e0, name.wsz, szType);
                CountFixupError(pimage);
            }
            if (!fBlx && (value & 3) != 0) {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7d8, name.wsz);
                CountFixupError(pimage);
                value &= ~3;
            }
            {
                long diff = value - 8 - rvaFix;
                unsigned long ul = (unsigned long)(diff >> 2);
                if (!fBlx)
                    *pdw |= ul & 0xffffff;
                else
                    *pdw = (((unsigned long)diff & 2) | 0xfffffff4) << 0x17 | (ul & 0xffffff);
            }
            break;
        case 4:                                                 // BRANCH11
        case 9:                                                 // BLX11
            if (!fThumb)
                pcon->Fatal(0x4a6, prel->Type);
            if (fAbs && !fFixed) {
                const wchar_t* szType = fBlx ? L"BLX11" : L"BRANCH11";
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7e0, name.wsz, szType);
                CountFixupError(pimage);
            }
            if (fBlx && (value & 3) != 0) {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7d8, name.wsz);
                CountFixupError(pimage);
                value &= ~3;
            }
            {
                long diff = value - 4 - rvaFix;
                if (fBlx && (diff & 2) != 0)
                    diff = value - 2 - rvaFix;
                pw[0] |= (unsigned short)(diff >> 12) & 0x7ff;
                unsigned short w = (unsigned short)(diff >> 1) & 0x7ff;
                if (!fBlx)
                    pw[1] |= w;
                else
                    pw[1] = w | 0xe800;
            }
            break;
        case 5:                                                 // TOKEN
            {
                unsigned int tk = TkFromCoffSym<CON, ICOFFSymRO>(pcon, psym.p);
                unsigned int tkNew;
                if (!pcon->pmod->ptok->map.map(tk, &tkNew))
                    pcon->Fatal(1000);
                *pdw = tkNew;
            }
            break;
        case 6:                                                 // GPREL12
            if (pextGp == NULL) {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7d3, name.wsz);
                CountFixupError(pimage);
            } else if (!fAbs && rvaGp <= value && value < rvaGpMax) {
                unsigned long ul = *pdw;
                unsigned long imm = ul & 0xfff;
                if (!(ul & 0x800000))
                    imm = -(long)imm;
                long delta = value + (imm - 0xfff) - pextGp->ibValue;
                if (delta < -0xfff || delta > 0xfff) {
                    WSZTEMPUTF8 sec(SzNameFromISec(pimage, isec));
                    WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                    pcon->Error(0x7d4, name.wsz, sec.wsz);
                    CountFixupError(pimage);
                }
                ul &= 0xff7ff000;
                if (delta < 0) {
                    imm = -delta;
                } else {
                    ul |= 0x800000;
                    imm = delta;
                }
                *pdw = (imm & 0xfff) | ul;
            } else {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7d3, name.wsz);
                CountFixupError(pimage);
            }
            break;
        case 7:                                                 // GPREL7
            if (pextGp == NULL) {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7d3, name.wsz);
                CountFixupError(pimage);
            } else if (!fAbs && rvaGp <= value && value < rvaGpMax) {
                if ((value & 3) != 0) {
                    WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                    pcon->Error(0x7d8, name.wsz);
                    CountFixupError(pimage);
                    value &= ~3;
                }
                unsigned short w = *pw;
                unsigned long idx = ((value - pextGp->ibValue) >> 2) + ((w >> 6) & 0x1f);
                if (idx > 0x1f) {
                    WSZTEMPUTF8 sec(SzNameFromISec(pimage, isec));
                    WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                    pcon->Error(0x7d4, name.wsz, sec.wsz);
                    CountFixupError(pimage);
                }
                *pw = (unsigned short)((idx & 0x1f) << 6) | (w & 0xf83f);
            } else {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7d3, name.wsz);
                CountFixupError(pimage);
            }
            break;
        case 0xe:                                               // SECTION
            if (isec > 0)
                *pw += (short)isec;
            else if (fAbs)
                *pw += pimage->cSec + 1;
            break;
        case 0xf:                                               // SECREL
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isec);
                if (psec != NULL)
                    value -= psec->rva;
            } else if (!fDebugSec) {
                WSZTEMPUTF8 name(SzSymbol(pcon, psym));
                pcon->Error(0x7e0, name.wsz, L"SECREL");
                CountFixupError(pimage);
            }
            *pdw += value;
            break;
        }
    }
}

// @ 0x00413540: pick the base-relocation padding (in bytes) that makes the fewest ADDR32 fields straddle a 4K page
unsigned long __stdcall CbArmAdjustForDynamicBase(unsigned long rvaBase, unsigned long cbStep, _IMAGE_RELOCATION* prel, unsigned long crel)
{
    unsigned long rg[0x44];             // rg[k + 1]: slot k
    rg[0] = 0;
    memset(&rg[1], 0, 0x10c);
    for (; crel != 0; crel--, prel++) {
        if (prel->Type == 1 && rvaBase < prel->VirtualAddress + 0x44) {
            long v = ((prel->VirtualAddress - rvaBase + 0x44) & 0xfff) - 4;
            if (v + 4 > 0 && v <= 0x40) {
                if (v + 1 >= 0)
                    rg[v + 1]++;
                if (v + 2 >= 0)
                    rg[v + 2]++;
                if (v + 3 >= 0)
                    rg[v + 3]++;
            }
        }
    }
    unsigned long cbBest = 0;
    unsigned long cMin = 0xffffffff;
    for (unsigned long i = 0; i <= 0x40; i += cbStep) {
        if (rg[i] <= cMin) {
            cbBest = 0x40 - i;
            cMin = rg[i];
        }
    }
    return cbBest;
}

// @ 0x00413610 regs: eax=pimage ecx=pf
void __stdcall ArmLinkerInit(IMAGE* pimage, bool* pf)
{
    if (!(pimage->dwOpt & 1))
        pimage->cbSecAlign = 0x1000;
    *pf = false;
    ApplyFixups = ApplyArmFixups;
    pfnCbAdjustForDynamicBase = CbArmAdjustForDynamicBase;
    FSkipRelocation = FArmSkipRelocation;
    if (pimage->cbSecAlign < 0x1000) {
        fImageMappedAsFile = true;
        pimage->cbFileAlign = pimage->cbSecAlign;
    }
}

// @ 0x00413660: count the ADDR32 relocations of a contribution and mark the branch/gp targets in the bit vectors
unsigned long __stdcall CArmBaseRelocs(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, unsigned long rvaBase,
                                       _IMAGE_RELOCATION* prel, unsigned long crel, unsigned long ulUnused)
{
    unsigned long cAddr32 = 0;
    bool fMisaligned = false;
    unsigned long cbAlign;
    if (pcon->flags & 8)
        cbAlign = 1;
    else
        cbAlign = RvaAlign(1, pcon->flags);
    for (; crel != 0; crel--, prel++) {
        switch (prel->Type) {
        case 0:
            continue;
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 0xe: case 0xf:
            break;
        default:
            pcon->Fatal(0x4a6, prel->Type);
        }
        unsigned long isym = prel->SymbolTableIndex;
        COMRefPtr<ICOFFSymRO> psym;
        if (psymtab->GetSymbol(isym, &psym) < 0)
            pcon->Fatal(0x4d3);
        unsigned char sc;
        if (psym->GetStorageClass(&sc) < 0)
            pcon->Fatal(0x4d3);
        {
            COMRefPtr<ICOFFName> pname;
            const char* szName;
            unsigned long cch;
            if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szName, &cch) < 0)
                pcon->Fatal(0x4d3);
            if (sc == 0xe)
                pcon->Fatal(0x4a2, WszDupUtf8(szName));
        }
        if (pimage->FBuildGraph())
            ProcessRelocForTCE(pcon, psymtab, prel);
        switch (prel->Type) {
        case 1:
            cAddr32++;
            if (cbAlign < 4 || ((prel->VirtualAddress - rvaBase) & 3) != 0)
                fMisaligned = true;
            break;
        case 3:
            if (pimage->wMachine == 0x1c2)
                bv_setAndReadBit(bvBr24Target, isym);
            break;
        case 4:
            if (pimage->wMachine == 0x1c2)
                bv_setAndReadBit(bvBr11Target, isym);
            break;
        case 6:
        case 7:
            bv_setAndReadBit(bvGprel, isym);
            break;
        }
    }
    pcon->bFlags35 = (pcon->bFlags35 & ~2) | (fMisaligned << 1);
    return cAddr32;
}

// @ 0x004138e0: the name of an ARM relocation type; *pcb = the field size, *pfReal = a real type
const unsigned short* __stdcall SzArmRelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal)
{
    const wchar_t* sz;
    unsigned short cb;
    switch (wType) {
    case 0:  sz = L"ABS"; *pcb = 0; *pfReal = false; return (const unsigned short*)sz;
    case 1:  sz = L"ADDR32"; cb = 4; break;
    case 2:  sz = L"ADDR32NB"; cb = 4; break;
    case 3:  sz = L"BRANCH24"; cb = 4; break;
    case 4:  sz = L"BRANCH11"; cb = 4; break;
    case 5:  sz = L"TOKEN"; cb = 4; break;
    case 6:  sz = L"GPREL12"; cb = 4; break;
    case 7:  sz = L"GPREL7"; cb = 2; break;
    case 8:  sz = L"BLX24"; cb = 4; break;
    case 9:  sz = L"BLX11"; cb = 4; break;
    case 0xe: sz = L"SECTION"; cb = 2; break;
    case 0xf: sz = L"SECREL"; cb = 4; break;
    default: *pcb = 0; *pfReal = false; return NULL;
    }
    *pcb = cb;
    *pfReal = true;
    return (const unsigned short*)sz;
}

// @ 0x00413ac0: how many of the fixups are ADDR32 / ADDR32NB inside [rvaLo, rvaHi)
unsigned int __stdcall CfixupArmFromRgxfixup(const XFIXUP* rgxfixup, unsigned int cxfixup, unsigned long rvaLo, unsigned long rvaHi)
{
    unsigned int c = 0;
    const XFIXUP* pend = rgxfixup + cxfixup;
    for (const XFIXUP* p = rgxfixup; p < pend; p++) {
        switch (p->wType) {
        case 0: case 3: case 4: case 5: case 8: case 9: case 0xe: case 0xf:
            break;
        case 1: case 2:
            if (rvaLo <= p->rva && p->rva < rvaHi)
                c++;
            break;
        default:
            return 0;
        }
    }
    return c;
}

// @ 0x00413b40: expand the cross-reference fixups into FIXUP records (value read from the raw bytes at each rva)
void __stdcall ArmBuildRgfixupFromRgxfixup(unsigned __int64 dwlBase, unsigned __int64 dwlExtra, const XFIXUP* rgxfixup,
                                           unsigned int cxfixup, unsigned long rvaLo, unsigned long rvaHi,
                                           const unsigned char* pb, FIXUP* pfixup)
{
    unsigned long ulZero = 0;
    const XFIXUP* pend = rgxfixup + cxfixup;
    for (const XFIXUP* p = rgxfixup; p < pend; p++) {
        unsigned long rva = p->rva;
        unsigned long val = p->val;
        unsigned __int64 sum = dwlBase + val;
        bool fOut = rva < rvaLo || rva >= rvaHi;
        const unsigned long* pdw = fOut ? &ulZero : (const unsigned long*)(pb + (rva - rvaLo));
        unsigned long kind, lo, hi;
        if (p->wType == 1) {
            kind = 0;
            lo = *pdw - (unsigned long)sum;
            hi = 0 - (unsigned long)(sum >> 32) - (*pdw < (unsigned long)sum);
        } else if (p->wType == 2) {
            kind = 1;
            lo = *pdw - val;
            hi = 0 - (*pdw < val);
        } else {
            continue;
        }
        if (!fOut) {
            pfixup->kind = kind;
            pfixup->rva = rva;
            pfixup->val = val;
            pfixup->ul = (unsigned long)dwlExtra;
            pfixup->lo = lo;
            pfixup->hi = hi;
            pfixup++;
        }
    }
}

// @ 0x00413c30 regs: eax=pb ecx=ibStart: does any word at ibStart + k*0x1000 look like a branch the hazard applies to?
bool __stdcall CheckArmHazard(unsigned char* pb, unsigned long ibStart, unsigned long cb)
{
    for (unsigned long* p = (unsigned long*)(pb + ibStart); p < (unsigned long*)(pb + cb); p += 0x400) {
        switch ((*p >> 0x19) & 7) {
        case 0:
            {
                unsigned long u = *p & 0xf0;
                if (u == 0xb0 || u == 0xd0 || u == 0xf0)
                    return true;
            }
            break;
        case 2: case 3: case 4: case 6:
            return true;
        }
    }
    return false;
}

// @ 0x00413cb0 regs: ebx=rva: bytes of padding needed before a contribution so no hazard word lands at the end of a page
unsigned long __stdcall CheckArmCodePad(CON* pcon, unsigned long rva)
{
    unsigned long rvaEnd = RvaAlign(rva, 0xd00000) - 0xc;
    if (rva > rvaEnd || rva + pcon->cb <= rvaEnd)
        return 0;
    MOD* pmod = pcon->pmod;
    COMRefPtr<ILinkDataRO> pdata;
    if (!pmod->FGetRawDataForIsec((unsigned long)(pcon - pmod->rgcon) + 1, pdata)) {
        pmod->Close(false);
        return 0;
    }
    unsigned long cbPad = 0;
    unsigned long cbAlign;
    if (pcon->flags & 8)
        cbAlign = 1;
    else
        cbAlign = RvaAlign(1, pcon->flags);
    unsigned char* pb;
    unsigned long cb;
    if (pdata->GetData(&pb, &cb) >= 0) {
        do {
            if (!CheckArmHazard(pb, (rvaEnd - cbPad - rva) & 0xfff, cb))
                break;
            cbPad += cbAlign;
        } while (cbPad < 0x1000);
    }
    pmod->Close(false);
    if (cbPad == 0x1000) {
        pmod->Warning(0x48e, cbPad, rva);
        cbPad = 0;
    }
    return cbPad;
}
