// delay.obj (link.exe 0x4373f0..0x43abe6): /DELAYLOAD support. The option list (DelayLoad, FDelayLoadLib, ...), the
// delay-import thunks CImplib writes into an import library (EmitDataDL_* / EmitRelocsDL_*, one entry per COFF piece),
// the section and symbol layout of one delay-import member (CreateDelaySectionHeaders, CalcDelayLoadSymbols,
// EmitDelayLoadCode) and IMAGE::SortDelayIdata. 49 functions (with the ICF aliases), first draft: see delay.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

// Machine-type words, message numbers and phase strings used here.
#define IMAGE_FILE_MACHINE_IA64_ 0x200
enum TOOL_TYPE { };                                         // 0x4a5e94 Tool: 4 = lib, 5 = editbin-like


struct CVOBJNAME  { unsigned short reclen, rectyp; unsigned long sig; };          // S_OBJNAME head (+ len byte + name)
struct CVCOMPILE2 { unsigned char rg[0x2a]; };                                   // S_COMPILE2 record
#pragma pack(push, 1)
struct CVTHUNK    { unsigned char rg[0x14]; unsigned short seg; unsigned short cb; unsigned char ord; };  // S_THUNK32 (0x19 bytes: cb at 0x16, ord at 0x18)
struct CVEND      { unsigned long dw; };                                                        // S_END (02 00 06 00)
#pragma pack(pop)
struct CVSIG      { unsigned long sig; unsigned long dw4; unsigned long cbSyms; };   // .debug$S signature (12 bytes)
struct ARMTHUNKREGION;
struct THUNK_INFO {                                         // one machine's import thunk (0x1c bytes)
    const unsigned char* pbThunk;                           // 0x00 code bytes
    const unsigned char* prgReloc;                          // 0x04 {offset, iSymbol, type} x cReloc
    unsigned long cbThunk;                                  // 0x08
    unsigned short cReloc;                                  // 0x0c
    unsigned short isym0, isymIatSym, isymIntSym, isymDebugA, isymDebugB, isymSpare;   // 0x0e..0x18 (symbol indices)
};

struct ARGUMENT_LIST;
struct NAME_LIST { ARGUMENT_LIST* pargFirst; ARGUMENT_LIST* pargLast; unsigned long c; };   // filename / export / delayload lists (12 bytes)
struct SEC;

struct ST;
struct CON { unsigned char pad0[4]; unsigned long flags; unsigned char pad8[0x0c]; struct { unsigned char pad[8]; struct { unsigned char pad[0x10]; unsigned short isym; }* psym; }* pdbg; unsigned char pad1c[0x20]; CON* pconICF; };
// CON::flags & 0x4000 : folded by ICF into pconICF (0x3c)

struct EXTERNAL {                                           // one external symbol (name in the ST string table)
    unsigned long flags;                                    // 0x00 1 defined/exported, 4 emitted in deflib, 0x10 stdcall-decorated, 0x20 absolute?,
                                                            //      0x200 data, 0x400, 0x800 linker-generated, 0x1000, 0x2008, 0x8000 noname, 0x100000 import
    unsigned long ibName;                                   // 0x04 offset in ST strings
    unsigned long ordinal;                                  // 0x08 assigned ordinal (0x80000000: assigned)
    long ulValue;                                           // 0x0c -1 for an undefined absolute
    unsigned long dw10;                                     // 0x10 CImplib member / symbol info
    char* szAlias;                                          // 0x14 export alias (name = internal)
    unsigned short wMember;                                 // 0x18
    unsigned char bFlags;                                   // 0x1a bit 0: function
    unsigned char b1b;
    unsigned long ibData;                                   // 0x1c
    EXTERNAL** ppextPrev;                                   // 0x20
    EXTERNAL* pextNext;                                     // 0x24
    void* pv28;                                             // 0x28
    bool FFunction() const;                                 // 0x421890
    bool FPerAppDomain() const;                             // 0x4218b0
};

struct ST {                                                 // symbol table (IMAGE+0x250)
    char* pbStrings;                                        // 0x00
    unsigned long cbStrings;                                // 0x04
    unsigned long dw08;                                     // 0x08
    HT* pht;                                                // 0x0c externals' hash table
    unsigned long dw10;
    EXTERNAL** rgpext;                                      // 0x14 sorted by name (cached)
    unsigned char pad18[0x0c];
    EXTERNAL* pextList;                                     // 0x24
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long);        // 0x495230
    EXTERNAL* SearchExternSz(const char* sz);                                    // 0x495340
    void AllowInserts();                                                         // 0x4958b0
    void PrintUndefinedExternals(bool);                                          // 0x48c8e0
};
struct StringTableUnique { char* pb; unsigned long cb; unsigned long cbAlloc; unsigned long dw0c; unsigned long dw10; };

#define PAD(n) char _pad_##n[n]
class IMAGE {                                               // 1000 bytes (InitImage); only the fields cimplib/delay touch
    LTCG_ROOTS;
public:
    unsigned char pad0[0x40];
    unsigned short wMachine;                                // 0x40
    unsigned short w42;
    unsigned long dw44, dw48, dw4c, dw50;                   // 0x44..0x53 copied by CImplib::Init
    unsigned char pad54[0x148 - 0x54];
    unsigned long rgdw148[0x2e];                            // 0x148..0x1ff copied by CImplib::Init (0x155 = byte fFlag)
    unsigned long rgdw200[0x0d];                            // 0x200..0x233 copied by CImplib::Init
    unsigned char pad234[0x250 - 0x234];
    ST* pst;                                                // 0x250
    unsigned char pad254[0x3c1 - 0x254];
    unsigned char fMSILFlag;                                // 0x3c1 -> CImplib::fNewImport (offset 0x41)
    unsigned char pad3c2[2];
    unsigned char b3c4, b3c5;                               // 0x3c4/0x3c5 managed-code flags
    void Init();                                            // 0x456460
    void ContribInit();                                     // 0x4269a0
    void Pass1();                                           // 0x474560
    void ResolveEntryPoint(const char* sz, bool f);         // 0x4659a0
    bool FSafeMSIL() const;                                 // 0x421830
    bool FPureMSIL() const;                                 // 0x421860
private:
    void SortDelayIdata(void);                              // 0x43ab70 (delay.obj)
public:
    // offsets used through helpers below: 0x155 fMachineSet, 0x174 msil kind, 0x184, 0x1b8 szDllName
};
// IMAGE field access by offset (the class above is a stand-in until the real IMAGE is merged)
#define IMG_BYTE(p, off)  (*(unsigned char*)((char*)(p) + (off)))
#define IMG_INT(p, off)   (*(int*)((char*)(p) + (off)))
#define IMG_PTR(p, off)   (*(void**)((char*)(p) + (off)))
#define IMG_F155(p)       IMG_BYTE(p, 0x155)
#define IMG_MSILKIND(p)   IMG_INT(p, 0x174)
#define IMG_DLLNAME(p)    (*(wchar_t**)((char*)(p) + 0x1b8))

class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;
    virtual unsigned char* AllocZeroed(long cb) = 0;
    virtual void DeAlloc(unsigned char* pb) = 0;
};
class BufferDefaultAllocator : public BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb);                  // 0x4216c0
    virtual unsigned char* AllocZeroed(long cb);            // 0x4216f0
    virtual void DeAlloc(unsigned char* pb);                // 0x421720
};
class Buffer {                                              // growable byte buffer with a pluggable allocator
    LTCG_ROOTS;
    friend class CImplib;
    friend char* __stdcall SzHintName(bool, const struct IMPORT_OBJECT_HEADER*, int, struct _IMAGE_FILE_HEADER*, bool*, unsigned short*);
public:
    unsigned char* pbBase;                                  // 0x00
    unsigned char* pbCur;                                   // 0x04 (write pointer)
    long cbAlloc;                                           // 0x08
    long cbGrain;                                           // 0x0c
    unsigned char mode;                                     // 0x10
    unsigned char fGrown;                                   // 0x11
    void (__stdcall* pfnMoved)(void*, void*, void*);        // 0x14
    void* pvCtx;                                            // 0x18
    BufferAllocator* palloc;                                // 0x1c
    Buffer(void (__stdcall* pfnMoved)(void*, void*, void*), void* pvCtx, BufferAllocator* palloc);   // 0x421740
    ~Buffer();                                              // 0x421660
    int Ensure(long cb);                                    // 0x4214f0
    int Append(unsigned char* pb, long cb, unsigned char** ppb);    // 0x421770
    int Reserve(long cb, unsigned char** ppb);              // 0x4217e0
protected:
    int grow(long cb);                                      // 0x421520
    static BufferAllocator* __stdcall GetDefaultAllocator(void);    // 0x421690
};

struct ImportData {                                         // one import's emitted pieces (0x48 bytes; EmitDataAndRelocs fills it)
    char* szName;                                           // 0x00 name (hint/name table entry)
    unsigned long cbName;                                   // 0x04
    unsigned long cbPad;                                    // 0x08
    unsigned long cbThunk;                                  // 0x0c
    unsigned char* pbThunk;                                 // 0x10
    unsigned long cbName2;                                  // 0x14
    void* pvThunk;                                          // 0x18 (ushort at 0x1a: IMPORT_OBJECT_NAME_TYPE-ish)
    unsigned char pad[0x48 - 0x1c];
};
// ImportData is accessed by offset in the originals (0x1a nametype, 0x1c hint, 0x1e fNoThunk, 0x20.. section symbols
// indices, 0x22/0x26/0x2a symbols): see the helper macros in each function.
#define ID_NAMETYPE(p)  (*(unsigned short*)((char*)(p) + 0x1a))
#define ID_HINT(p)      (*(unsigned short*)((char*)(p) + 0x1c))
#define ID_NOTHUNK(p)   (*(unsigned char*)((char*)(p) + 0x1e))
#define ID_SYM(p, off)  (*(unsigned short*)((char*)(p) + (off)))

class CImplib {
    LTCG_ROOTS;
public:
    CImplib(IMAGE* pimage, int fd, const wchar_t* szDll, unsigned short wMachine, unsigned long tm);   // 0x419f40
    ~CImplib();                                             // 0x419fa0
    int DefLibMain(void);                                   // 0x41a9a0
    void EmitMember(IMPORT_OBJECT_HEADER& hdr, const char* szName);                    // 0x41e1e0
    void GenerateThunk(const IMPORT_OBJECT_HEADER& hdr, const char* szName, bool fOrd, struct _IMAGE_ARCHIVE_MEMBER_HEADER* pah,
                       struct _IMAGE_FILE_HEADER* pfh, struct _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid);   // 0x420a70
    void GenerateThunk(int fd, const IMPORT_OBJECT_HEADER& hdr, bool fOrd, struct _IMAGE_ARCHIVE_MEMBER_HEADER* pah,
                       struct _IMAGE_FILE_HEADER* pfh, struct _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid);   // 0x420b10
public:
    void EmitDelayLoadCode(bool fFirst, bool fCv, const IMPORT_OBJECT_HEADER& hdr, int fd, _IMAGE_FILE_HEADER* pfh, unsigned short wMachine,
                           const char* szName, _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid, bool* pfNew);   // 0x43a4e0
private:
    // ---- delay.obj members (0x437bc0..0x43a4e0) ----
    void EmitDataDL_DelayDescr(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x437bc0
    void EmitDataDL_NullDelayDescr(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x437be0
    void EmitDataDL_CvCompile2(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x437c00
    void EmitDataDL_INT(ImportData* pid, unsigned char* pb, unsigned long cb);              // 0x437c80
    void EmitDataDL_IAT(ImportData* pid, unsigned char* pb, unsigned long cb);              // 0x437ce0
    void EmitDataDL_BoundIAT(ImportData* pid, unsigned char* pb, unsigned long cb);         // 0x437d00 (ICF alias)
    void EmitDataDL_NullBoundIAT(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x437d00 (ICF alias)
    void EmitDataDL_NullIAT(ImportData* pid, unsigned char* pb, unsigned long cb);          // 0x437d00 (ICF alias)
    void EmitDataDL_NullINT(ImportData* pid, unsigned char* pb, unsigned long cb);          // 0x437d00 (ICF alias)
    void EmitDataDL_HintName(ImportData* pid, unsigned char* pb, unsigned long cb);         // 0x437d40
    void EmitDataDL_DelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x437d70
    void EmitDataDL_ExternDefn(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x437d90
    void EmitDataDL_DllName(ImportData* pid, unsigned char* pb, unsigned long cb);          // 0x437db0
    void EmitDataDL_TailMerge(ImportData* pid, unsigned char* pb, unsigned long cb);        // 0x437dd0
    void EmitRelocsDL_DelayDescr(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x437df0
    void EmitRelocsDL_INT(ImportData* pid, unsigned char* pb, unsigned long cb);            // 0x437eb0
    void EmitRelocsDL_IAT(ImportData* pid, unsigned char* pb, unsigned long cb);            // 0x437ee0
    void EmitRelocsDL_DelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x437f30
    void EmitRelocsDL_ExternDefn(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x437f90
    void EmitRelocsDL_TailMerge(ImportData* pid, unsigned char* pb, unsigned long cb);      // 0x437ff0
    void EmitDataDL_CvDelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x438050
    void EmitRelocsDL_CvDelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x438110
    void EmitRelocsDL_CvTailMergeThunk(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x438160
    void EmitDataDL_CvTailMergeThunk(ImportData* pid, unsigned char* pb, unsigned long cb); // 0x4381b0
    void EmitDataDL_CvExpThunk(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x438260
    void EmitRelocsDL_CvExpThunk(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x4382f0
    void EmitDataDL_TailMergeXdata(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x438340
    void EmitDataDL_IA64Plabel(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x4383b0
    void EmitRelocsDL_IA64Plabel(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x438480
    void EmitRelocsDL_IA64ExternPlabel(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x438530
    void EmitDataDL_TailMergePdata(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x4385e0
    void EmitRelocsDL_TailMergePdata(ImportData* pid, unsigned char* pb, unsigned long cb); // 0x438650
    unsigned long cMembers;                                 // 0x00 members written so far (3: three linker members)
    IMAGE* pimageDef;                                       // 0x04 image holding the /DEF and exports
    IMAGE* pimageObj;                                       // 0x08 the real image
    unsigned char* rgbOrdUsed;                              // 0x0c cEAT bytes: ordinal assigned
    const THUNK_INFO* pti;                                  // 0x10
    unsigned long ibLinkerMember2;                          // 0x14
    wchar_t* wszDll;                                        // 0x18 (first MakeDllNames output)
    unsigned long cchDll;                                   // 0x1c
    char* szDll;                                            // 0x20 utf-8 dll name
    unsigned long cbDll;                                    // 0x24
    char* szDllId;                                          // 0x28 sanitized for symbols
    char* szDllAnsi;                                        // 0x2c
    unsigned long cbDllAnsi;                                // 0x30
    char* szDllBase;                                        // 0x34 without extension
    unsigned long cbDllBase;                                // 0x38
    const char* szLongNames;                                // 0x3c
    unsigned char fLongNames;                               // 0x40
    unsigned char fNewImport;                               // 0x41 IMAGE+0x3c1
    unsigned char pad42[2];
    unsigned long cEAT;                                     // 0x44 export address table entries
    unsigned short* rgwOrdinal;                             // 0x48
    unsigned long unused4c;
    unsigned long timestamp;                                // 0x50
    unsigned long dw54;                                     // 0x54
    char* szNullThunk;                                      // 0x58
    unsigned short wMachine;                                // 0x5c
    unsigned short pad5e;
    int fd;                                                 // 0x60 output file

    static void (CImplib::* const _rgpfnEmitData[])(ImportData*, unsigned char*, unsigned long);
    static void (CImplib::* const _rgpfnEmitRelocs[])(ImportData*, unsigned char*, unsigned long);
    static _IMAGE_IMPORT_DESCRIPTOR _NullImportDescriptor;                       // 0x4a591c

    void BuildRawDataFromExternTable(BLK* pblk, unsigned long* rgibName, unsigned long ibPtrs, unsigned long ibOrds);   // 0x41a010
    static void __stdcall BuildThunkSectionHeader(_IMAGE_SECTION_HEADER* psh, unsigned long* pib, const char* szName, unsigned int cb, unsigned short cReloc, unsigned long flags);   // 0x41a230
    unsigned long CEATEntries(unsigned long cNames);                             // 0x41a2d0
    unsigned int CbCvExportSyms(void) const;                                     // 0x41a320
    void CompleteLinkerMembers(void);                                            // 0x41a3c0
    void CreateImportSymbols(unsigned long* pc);                                 // 0x41a5c0
    unsigned long CsymCreateThunkSymbols(void);                                  // 0x41a6c0
    void EmitCvExportSyms(int fd) const;                                         // 0x41ae10
    void EmitDataAndRelocs(bool fFill, ImportData* pid, unsigned short* pw, unsigned short wOrd, IMPORT_OBJECT_TYPE type,
                           IMPORT_OBJECT_NAME_TYPE nt, const char* szName, unsigned int cbName, const char* szName2,
                           unsigned int cb2, unsigned int cb3);                  // 0x41afe0
    void EmitDataCv(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x41b3f0
    void EmitDataCvThunk(ImportData* pid, unsigned char* pb, unsigned long cb);  // 0x41b5b0
    void EmitDataHintName(ImportData* pid, unsigned char* pb, unsigned long cb); // 0x41b7a0
    void EmitDataIATByName(ImportData* pid, unsigned char* pb, unsigned long cb);    // 0x41b8c0
    void EmitDataINTByName(ImportData* pid, unsigned char* pb, unsigned long cb);    // 0x41b8c0 (ICF alias)
    void EmitDataIATByOrdinal(ImportData* pid, unsigned char* pb, unsigned long cb);  // 0x41b950
    void EmitDataINTByOrdinal(ImportData* pid, unsigned char* pb, unsigned long cb);  // 0x41b950 (ICF alias)
    void EmitDataPlabel(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x41b9f0
    void EmitDataText(ImportData* pid, unsigned char* pb, unsigned long cb);     // 0x41ba80
    void EmitDefLibExternals(Buffer& bufSym, StringTableUnique* pstu, unsigned long isec);   // 0x41bb00
    void EmitDllExportDirectory(unsigned long cExports, unsigned long cNoName, bool fReSort);   // 0x41bcb0
    void EmitExportDataFixups(int fd, unsigned long ibEat, unsigned long ibNamePtrs, unsigned long isymName, unsigned long isymFix);   // 0x41cd40
    void EmitImportDescriptor(void);                                             // 0x41ced0
    void EmitLinkerMembers(unsigned long cSyms);                                 // 0x41db20
    void EmitMember(EXTERNAL* pext);                                             // 0x41e350
    void EmitNullImportDescriptor(void);                                         // 0x41e500
    void EmitNullThunkData(void);                                                // 0x41eaf0
    void EmitRelocsDebugAssoc(ImportData* pid, unsigned char* pb, unsigned long cb);  // 0x41f240
    void EmitRelocsIATByName(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x41f2f0
    void EmitRelocsINTByName(ImportData* pid, unsigned char* pb, unsigned long cb);   // 0x41f2f0 (ICF alias)
    void EmitRelocsPlabel(ImportData* pid, unsigned char* pb, unsigned long cb);      // 0x41f360
    void EmitRelocsThunk(ImportData* pid, unsigned char* pb, unsigned long cb);       // 0x41f410
    void EmitThunk(const char* szName, bool fOrd, unsigned long ordinal, bool fData, unsigned short wHint, bool fNoThunk,
                   _IMAGE_ARCHIVE_MEMBER_HEADER* pah, _IMAGE_FILE_HEADER* pfh, _IMAGE_SECTION_HEADER* psh,
                   unsigned char* pbHdr, ImportData* pid);                       // 0x41f530
    bool FEmitMembers(void);                                                     // 0x420520
    void GenerateSymbolTable(Buffer& bufSym, StringTableUnique* pstu, unsigned long* rgisym, unsigned short* pisec,
                             unsigned long cNames, unsigned long ibNames, unsigned long* rgibNames, unsigned long ibEat,
                             unsigned long ibOrds, unsigned long ibNameStr, BLK& blk);   // 0x4205a0
    void GetDllFilename(void);                                                   // 0x420c30
    void GetThunkInfo(bool fOldStyle);                                           // 0x420d40
    void IdentifyAssignedOrdinals(void);                                         // 0x420e70
    void Init(void);                                                             // 0x420f20
    void MakeDllNames(const wchar_t* wszDll);                                    // 0x420fb0
    static void __stdcall ReSortExportNamePtrs(unsigned char* pbBlk, unsigned long* rgibName, unsigned long cNames, unsigned long ibOrds);   // 0x421150
    static const char* __stdcall SzExport(bool fCopy, bool fSkip, const char* sz, unsigned int* pcb);   // 0x421220
    char* SzNullThunk(void) const;                                               // 0x4212d0
    void WriteArchive(unsigned long cExports, unsigned long cNoName, unsigned long cNames, bool fReSort);   // 0x421330
};

// ---- delay.obj additions ----------------------------------------------------------------------------------

struct MOD;
struct ARP;
struct ARGUMENT_LIST {                                      // one /DELAYLOAD entry (0x28 bytes)
    MOD* pmod;                                              // 0x00
    const wchar_t* szArg;                                   // 0x04 the dll name
    const wchar_t* szOrig;                                  // 0x08
    ARGUMENT_LIST* pargNext;                                // 0x0c
    ARP* parp;                                              // 0x10
    unsigned char pad14[0x0c];
    unsigned short flags;                                   // 0x20 0x200: the dll was seen in an import (FDelayLoadLib)
    unsigned char pad22[0x28 - 0x22];
};
// NAME_LIST (cimplib's stand-in above is {pnlFirst, pnlLast, c}); the real one:

struct SecAttrib {                                          // one delay-import section kind (0x14 bytes)
    const char* szName;                                     // 0x00 .didat$2 ... .debug$S
    unsigned long characteristics;                          // 0x04
    unsigned long csymAlways;                               // 0x08 symbols it adds when present
    unsigned long flags;                                    // 0x0c 1 first-dll only, 2 not-first, 4 by-name, 8 never, 0x10 always, 0x20 bind, 0x40 unload
    unsigned long csymCond;                                 // 0x10 symbols it adds when the condition decides the other way
};

struct DLRELOC { unsigned char ib; unsigned char isym; unsigned short type; };   // {offset in the piece, index in ImportData::rgisym, COFF type}
struct DLPIECE {                                            // one machine-code / data piece of the delay import thunks
    const unsigned char* pb;
    const DLRELOC* prel;
    unsigned long cb;
    unsigned short crel;
    unsigned short pad;
};
struct CVSYMS { unsigned char pad[0x14]; unsigned short isymSecRel; unsigned short isymSection; };   // the machine's THUNK_INFO tail (cimplib)
struct DTI {                                                // per-machine delay-load description (0x64 bytes)
    const int* rgisec;                                      // 0x00 section kinds the machine emits, in order
    unsigned long cisec;                                    // 0x04
    DLPIECE thunk;                                          // 0x08 the per-import delay thunk
    DLPIECE tailMerge;                                      // 0x18 the shared tail merge
    DLPIECE externDefn;                                     // 0x28 the extern-definition thunk (__imp_load_)
    DLPIECE pdata;                                          // 0x38 tail merge .pdata
    DLPIECE xdata;                                          // 0x48 tail merge .xdata
    unsigned short relRva;                                  // 0x58 COFF reloc type: 32-bit RVA (DIR32NB)
    unsigned short relAddr;                                 // 0x5a COFF reloc type: 32-bit address (DIR32)
    const char* szHelper;                                   // 0x5c __delayLoadHelper2
    const CVSYMS* pcv;                                      // 0x60
};

#pragma pack(push, 1)
struct SYMREC {                                             // IMAGE_SYMBOL, 18 bytes
    union { char sz[8]; struct { unsigned long zero, ibStr; } l; } n;
    unsigned long value;
    short sec;
    unsigned short type;
    unsigned char cls, caux;
};
struct AUXREC {                                             // section-definition aux record, 18 bytes
    unsigned long cb;
    unsigned short cReloc, cLine;
    unsigned long checksum;
    unsigned short isecAssoc;
    unsigned char selection;
    unsigned char pad[3];
};
#pragma pack(pop)

// Other modules' functions (VA; the mangled name is the signature)
void __stdcall FreeArgumentList(NAME_LIST* pnl);                                       // 0x48bb40
void __stdcall AddArgumentToList(MOD* pmod, NAME_LIST* pnl, const wchar_t* szOrig, const wchar_t* szNew);   // 0x48bad0
const wchar_t* __stdcall SzMachine(unsigned long wMachine);                            // 0x48bd30
const wchar_t* __stdcall SzSubsystemOption(unsigned short wSubsystem);                 // 0x493010
void __stdcall ReallocRgci(unsigned long c);                                           // 0x426940
void __stdcall MovePgrp(const char* szName, SEC* psecDst, SEC* psecSrc);               // 0x426cb0
void __stdcall AppendPsec(SEC* psecFrom, SEC* psecTo);                                 // 0x427a30
void __stdcall BuildSectionHeader(_IMAGE_SECTION_HEADER* psh, unsigned long* pib, const char* szName, unsigned long cb,
                                  unsigned short cReloc, unsigned long flags);          // 0x41a230 cimplib
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);              // 0x412320 (the inlined Buffered/MappedWrite pairs)
long __stdcall FileSeek(int fd, long ib, int origin);                                   // 0x4122d0
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                             // 0x4214b0 cimplib
void __stdcall FilePad(int fd, unsigned long);                                          // 0x436cd0
void __stdcall WriteRelocations(int fd, struct _IMAGE_RELOCATION* prel, unsigned long c);   // 0x492980
void __stdcall SetSymbolShortName(char (&rgch)[8], const char* sz);                    // 0x496be0
const char* __stdcall SzCvName(const char* sz, unsigned int* pcb);                     // 0x435650
wchar_t* __stdcall SzOutputSymbolName(const char* sz, bool f);                         // 0x430bc0
__declspec(noreturn) void __cdecl Fatal(const wchar_t* szFile, unsigned int msg, ...);  // 0x44d990
void __cdecl Warning(const wchar_t* szFile, unsigned int msg, ...);                    // 0x44dbc0

// globals (VA, type from the PDB)
extern const DTI* const g_pdti;                                                        // 0x4a82c0 the current machine's DTI (assigned by EmitDelayLoadCode)
extern struct SEC* psecReadOnlyData;                                                   // 0x4a5ec0
extern struct SEC* psecDelayLoadDescriptor;                                            // 0x4a5ed0
extern struct SEC* psecGpData;                                                         // 0x4a5ee0
extern struct SEC* psecData;                                                           // 0x4a5ef0
extern _IMAGE_SECTION_HEADER* GlobalImgSecHdr;                                         // 0x4b2b28
extern unsigned long cGlobalRgciCon;                                                   // 0x4b2b30
extern unsigned long MemberSeekBase;                                                   // 0x4a6234
extern const wchar_t* const szPhase;                                                   // 0x4a530c (assigned through a cast)
extern CVSIG CvSig;                                                                    // 0x4a5368
extern CVOBJNAME CvObjName;                                                            // 0x4a5374
extern CVCOMPILE2 CvCompile2;                                                          // 0x4a537c
extern CVTHUNK CvThunk;                                                                // 0x4a53a8
long __stdcall FileTell(int fd);                                                        // 0x421630
extern bool fINCR;                                                                     // 0x4a614f
extern bool fIncrDbFile;                                                               // 0x4a6208
extern bool fCtrlCSignal;                                                              // 0x4a6248
extern FI** rgpfi;                                                                     // 0x4a5898
extern const CVEND CvEnd;                                                              // 0x402940

// IMAGE field access (offsets in the stand-in IMAGE above)
#define IMG_WORD(p, off)  (*(unsigned short*)((char*)(p) + (off)))
#define IMG_SUBSYSTEM(p)  IMG_WORD(p, 0x98)
#define IMG_FBIND(p)      IMG_BYTE(p, 0x14c)                    // /DELAY:NOBIND absent: emit the bound IAT
#define IMG_FUNLOAD(p)    IMG_BYTE(p, 0x14e)                    // /DELAY:UNLOAD: emit the unload IAT
#define IMG_FDRIVER(p)    IMG_BYTE(p, 0x150)                    // /DRIVER

// file-local state of delay.obj (statics in the original: no publics)
static NAME_LIST DelayLoadDlls;                                 // 0x4a831c the /DELAYLOAD:<dll> list (first, last, count at 0x4a8324)
static bool fNotFirstDll;                                       // 0x4a624a set once the first import thunk has been emitted
static bool fDelayInit;                                         // 0x4b2fe5 g_pdti chosen
static unsigned short rgisecDelay[24];                          // 0x4a82ec section index of each section kind (CreateDelaySectionHeaders)
static unsigned short rgisymDelay[20];                          // 0x4a82c4 symbol index of each delay symbol (CalcDelayLoadSymbols)
static const unsigned long DelayDescrTemplate[8] = { 1, 0, 0, 0, 0, 0, 0, 0 };   // 0x401c80 the ImgDelayDescr every import starts from (grAttrs = 1)

// 0x4a50d0: the section kinds (the table the thunks' rgisec indexes)
SecAttrib g_rgDelaySecAttrib[24] = {
    { ".didat$2", 0xc0301040, 3, 0x1, 0 },
    { ".didat$3", 0xc0300040, 3, 0x2, 0 },
    { ".debug$S", 0x42100040, 1, 0x8, 0 },
    { ".didat$4", 0xc0001040, 3, 0x10, 0 },
    { ".didat$4", 0xc0000040, 1, 0x1, 0 },
    { ".didat$5", 0xc0001040, 4, 0x10, 0 },
    { ".didat$5", 0xc0000040, 1, 0x1, 0 },
    { ".didat$6", 0xc0201040, 2, 0x4, 0 },
    { ".didat$7", 0xc0001040, 3, 0x20, 0 },
    { ".didat$7", 0xc0000040, 1, 0x21, 0 },
    { ".didat$8", 0xc0001040, 3, 0x40, 0 },
    { ".didat$8", 0xc0000040, 1, 0x41, 0 },
    { ".text", 0x60101020, 3, 0x10, 0 },
    { ".text", 0x60101020, 3, 0x10, 0 },
    { ".bss", 0xc0001080, 3, 0x1, 0 },
    { ".rdata", 0x40001040, 3, 0x1, 0 },
    { ".text", 0x60101020, 3, 0x1, 1 },
    { ".debug$S", 0x42100040, 2, 0x8, 0 },
    { ".debug$S", 0x42100040, 2, 0x8, 0 },
    { ".debug$S", 0x42100040, 2, 0x9, 0 },
    { ".pdata", 0x40301040, 2, 0x1, 0 },
    { ".rdata", 0x40401040, 3, 0x10, 0 },
    { ".rdata", 0x40401040, 3, 0x10, 0 },
    { ".xdata", 0x40401040, 3, 0x1, 0 },
};

// the four machines' tables (0x4020d0 x86, 0x402160 IA64, 0x4021f8 AMD64, 0x402270 ARM)
static const int rgisecX86[20] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 };
static const unsigned char pbX86_0[10] = { 0xb8, 0x00, 0x00, 0x00, 0x00, 0xe9, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relX86_0[2] = { {1, 5, 6}, {6, 9, 20} };
static const unsigned char pbX86_1[17] = { 0x51, 0x52, 0x50, 0x68, 0x00, 0x00, 0x00, 0x00, 0xe8, 0x00, 0x00, 0x00, 0x00, 0x5a, 0x59, 0xff, 0xe0 };
static const DLRELOC relX86_1[2] = { {4, 1, 6}, {9, 11, 20} };
static const unsigned char pbX86_2[6] = { 0xff, 0x25, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relX86_2[1] = { {2, 5, 6} };
static const CVSYMS cvsymsX86 = { {0}, 11, 10 };
static const DTI dtiX86 = { rgisecX86, 20, { pbX86_0, relX86_0, 10, 2 }, { pbX86_1, relX86_1, 17, 2 }, { pbX86_2, relX86_2, 6, 1 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, 7, 6, "___delayLoadHelper2@8", &cvsymsX86 };
static const int rgisecIA64[24] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 23, 21, 22 };
static const unsigned char pbIA64_0[16] = { 0x11, 0x00, 0x00, 0x00, 0x01, 0x00, 0x20, 0x00, 0x04, 0x00, 0x48, 0x00, 0x00, 0x00, 0x00, 0x40 };
static const DLRELOC relIA64_0[2] = { {1, 5, 9}, {2, 9, 6} };
static const unsigned char pbIA64_1[224] = { 0x00, 0x40, 0x31, 0x14, 0x80, 0x05, 0x90, 0x02, 0x00, 0x62, 0x00, 0x80, 0x01, 0x60, 0xfc, 0x8c, 0x0a, 0x50, 0x01, 0x02, 0x00, 0x24, 0xa0, 0x02, 0xa8, 0x30, 0x20, 0x60, 0x05, 0x10, 0x00, 0x84, 0x0d, 0x18, 0x40, 0x18, 0x00, 0x21, 0x00, 0x00, 0x00, 0x02, 0x00, 0xe0, 0x03, 0x62, 0x00, 0x84, 0x09, 0x00, 0x21, 0x06, 0xd8, 0x1d, 0x00, 0x4a, 0x7c, 0xb0, 0x3b, 0x00, 0x00, 0x00, 0x04, 0x00, 0x09, 0x00, 0x29, 0x06, 0xd8, 0x1d, 0x00, 0x5a, 0x7c, 0xb0, 0x3b, 0x00, 0x00, 0x00, 0x04, 0x00, 0x09, 0x00, 0x31, 0x06, 0xd8, 0x1d, 0x00, 0x6a, 0x7c, 0xb0, 0x3b, 0x00, 0x00, 0x00, 0x04, 0x00, 0x18, 0x00, 0x39, 0x06, 0xd8, 0x1d, 0x00, 0x7a, 0x7c, 0xb0, 0x3b, 0x00, 0x08, 0x00, 0x00, 0x50, 0x0d, 0x18, 0x40, 0x18, 0x00, 0x21, 0x00, 0x00, 0x00, 0x02, 0x00, 0xe0, 0x03, 0x62, 0x00, 0x84, 0x09, 0x40, 0x80, 0x06, 0xd8, 0x1c, 0x90, 0x00, 0x7d, 0xb0, 0x39, 0x00, 0x00, 0x00, 0x04, 0x00, 0x09, 0x50, 0x80, 0x06, 0xd8, 0x1c, 0xb0, 0x00, 0x7d, 0xb0, 0x39, 0x00, 0x00, 0x00, 0x04, 0x00, 0x09, 0x60, 0x80, 0x06, 0xd8, 0x1c, 0xd0, 0x00, 0x7d, 0xb0, 0x39, 0x00, 0x00, 0x00, 0x04, 0x00, 0x08, 0x70, 0x80, 0x06, 0xd8, 0x1c, 0xf0, 0x00, 0x7d, 0xb0, 0x39, 0x80, 0x01, 0x60, 0x04, 0x84, 0x01, 0x10, 0x20, 0x10, 0x18, 0x14, 0x00, 0x40, 0x01, 0x55, 0x00, 0x00, 0x90, 0x0a, 0x00, 0x07, 0x10, 0x08, 0x00, 0x10, 0x18, 0x10, 0x60, 0x10, 0x04, 0x80, 0x03, 0x00, 0x68, 0x00, 0x80, 0x00 };
static const DLRELOC relIA64_1[2] = { {16, 1, 10}, {98, 11, 6} };
static const unsigned char pbIA64_2[48] = { 0x0b, 0x10, 0x00, 0x02, 0x00, 0x24, 0x20, 0x00, 0x08, 0x30, 0x20, 0x00, 0x00, 0x00, 0x04, 0x00, 0x0a, 0x18, 0x20, 0x04, 0x18, 0x14, 0x10, 0x00, 0x08, 0x30, 0x20, 0xc0, 0x30, 0x08, 0x00, 0x07, 0x10, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x60, 0x00, 0x80, 0x00 };
static const DLRELOC relIA64_2[1] = { {0, 5, 9} };
static const unsigned char pbIA64_3[12] = { 0x00, 0x00, 0x00, 0x00, 0xe0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relIA64_3[3] = { {0, 9, 16}, {4, 9, 16}, {8, 10, 16} };
static const unsigned char pbIA64_4[24] = { 0x03, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x46, 0x28, 0x03, 0xe0, 0x02, 0x08, 0x61, 0x27, 0xc0, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const CVSYMS cvsymsIA64 = { {0}, 14, 11 };
static const DTI dtiIA64 = { rgisecIA64, 24, { pbIA64_0, relIA64_0, 16, 2 }, { pbIA64_1, relIA64_1, 224, 2 }, { pbIA64_2, relIA64_2, 48, 1 }, { pbIA64_3, relIA64_3, 12, 3 }, { pbIA64_4, 0, 24, 0 }, 16, 5, ".__delayLoadHelper2", &cvsymsIA64 };
static const int rgisecAMD64[22] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 23 };
static const unsigned char pbAMD64_0[12] = { 0x48, 0x8d, 0x05, 0x00, 0x00, 0x00, 0x00, 0xe9, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relAMD64_0[2] = { {3, 5, 4}, {8, 9, 4} };
static const unsigned char pbAMD64_1[121] = { 0x48, 0x89, 0x4c, 0x24, 0x08, 0x48, 0x89, 0x54, 0x24, 0x10, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x4c, 0x89, 0x4c, 0x24, 0x20, 0x48, 0x83, 0xec, 0x68, 0x66, 0x0f, 0x7f, 0x44, 0x24, 0x20, 0x66, 0x0f, 0x7f, 0x4c, 0x24, 0x30, 0x66, 0x0f, 0x7f, 0x54, 0x24, 0x40, 0x66, 0x0f, 0x7f, 0x5c, 0x24, 0x50, 0x48, 0x8b, 0xd0, 0x48, 0x8d, 0x0d, 0x00, 0x00, 0x00, 0x00, 0xe8, 0x00, 0x00, 0x00, 0x00, 0x66, 0x0f, 0x6f, 0x44, 0x24, 0x20, 0x66, 0x0f, 0x6f, 0x4c, 0x24, 0x30, 0x66, 0x0f, 0x6f, 0x54, 0x24, 0x40, 0x66, 0x0f, 0x6f, 0x5c, 0x24, 0x50, 0x48, 0x8b, 0x4c, 0x24, 0x70, 0x48, 0x8b, 0x54, 0x24, 0x78, 0x4c, 0x8b, 0x84, 0x24, 0x80, 0x00, 0x00, 0x00, 0x4c, 0x8b, 0x8c, 0x24, 0x88, 0x00, 0x00, 0x00, 0x48, 0x83, 0xc4, 0x68, 0xeb, 0x00, 0xff, 0xe0 };
static const DLRELOC relAMD64_1[2] = { {54, 1, 4}, {59, 11, 4} };
static const unsigned char pbAMD64_2[6] = { 0xff, 0x25, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relAMD64_2[1] = { {2, 5, 4} };
static const unsigned char pbAMD64_3[12] = { 0x00, 0x00, 0x00, 0x00, 0x77, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relAMD64_3[3] = { {0, 9, 3}, {4, 9, 3}, {8, 10, 3} };
static const unsigned char pbAMD64_4[8] = { 0x01, 0x18, 0x01, 0x00, 0x18, 0xc2, 0x00, 0x00 };
static const CVSYMS cvsymsAMD64 = { {0}, 11, 10 };
static const DTI dtiAMD64 = { rgisecAMD64, 22, { pbAMD64_0, relAMD64_0, 12, 2 }, { pbAMD64_1, relAMD64_1, 121, 2 }, { pbAMD64_2, relAMD64_2, 6, 1 }, { pbAMD64_3, relAMD64_3, 12, 3 }, { pbAMD64_4, 0, 8, 0 }, 3, 1, "__delayLoadHelper2", &cvsymsAMD64 };
static const int rgisecARM[21] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
static const unsigned char pbARM_0[12] = { 0x00, 0xc0, 0x9f, 0xe5, 0x00, 0x00, 0x00, 0xea, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relARM_0[2] = { {4, 9, 3}, {8, 5, 1} };
static const unsigned char pbARM_1[32] = { 0x0f, 0x40, 0x2d, 0xe9, 0x10, 0x00, 0x9f, 0xe5, 0x0c, 0x10, 0xa0, 0xe1, 0x00, 0x00, 0x00, 0xeb, 0x00, 0xc0, 0xa0, 0xe1, 0x0f, 0x40, 0xbd, 0xe8, 0x0c, 0xf0, 0xa0, 0xe1, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relARM_1[2] = { {12, 11, 8}, {28, 1, 1} };
static const unsigned char pbARM_2[12] = { 0x00, 0xc0, 0x9f, 0xe5, 0x00, 0xf0, 0x9c, 0xe5, 0x00, 0x00, 0x00, 0x00 };
static const DLRELOC relARM_2[1] = { {8, 5, 1} };
static const unsigned char pbARM_3[8] = { 0x00, 0x00, 0x00, 0x00, 0x01, 0x07, 0x00, 0x40 };
static const DLRELOC relARM_3[1] = { {0, 9, 1} };
static const CVSYMS cvsymsARM = { {0}, 15, 14 };
static const DTI dtiARM = { rgisecARM, 21, { pbARM_0, relARM_0, 12, 2 }, { pbARM_1, relARM_1, 32, 2 }, { pbARM_2, relARM_2, 12, 1 }, { pbARM_3, relARM_3, 8, 1 }, { 0, 0, 0, 0 }, 2, 1, "__delayLoadHelper2", &cvsymsARM };

/* ---------------------------------------------------------------------------------------------------------
   code
   --------------------------------------------------------------------------------------------------------- */

static const wchar_t* const rgszNoDelayDll[10] = {          // 0x406060: system dlls that cannot be delay-loaded
    L"kernel32.dll", L"ntdll.dll", L"msvcrt.dll", L"msvcrtd.dll", L"msvcr70.dll", L"msvcr70d.dll", L"msvcr71.dll", L"msvcr71d.dll",
    L"msvcr80.dll", L"msvcr80d.dll"
};

// 0x00 .. 0x4373f0 is the "/DELAYLOAD:" option handler's list; the first function is its adder.

// @ 0x4373f0
// regs: ebx=sz
void __stdcall DelayLoad(const wchar_t* sz)
{
    size_t cb = (wcslen(sz) + 1) * 2;
    wchar_t* szCopy = (wchar_t*)PvAllocInl(cb);
    memcpy(szCopy, sz, cb);
    AddArgumentToList(NULL, &DelayLoadDlls, szCopy, szCopy);
}

// @ 0x437450
// regs: esi=pimage
void __stdcall CheckDisableDelayLoad(IMAGE* pimage)
{
    if (DelayLoadDlls.c == 0)
        return;
    unsigned short wMachine = pimage->wMachine;
    if (wMachine != 0x14c && wMachine != 0x200 && wMachine != 0x8664 && wMachine != 0x1c0) {
        FreeArgumentList(&DelayLoadDlls);
        Warning(NULL, 0xfde, L"DELAYLOAD", SzMachine(pimage->wMachine));
        return;
    }
    if (IMG_FDRIVER(pimage) == 0) {
        unsigned short wSubsystem = IMG_SUBSYSTEM(pimage);
        if (wSubsystem == 0 || wSubsystem == 2 || wSubsystem == 3)
            return;
    }
    FreeArgumentList(&DelayLoadDlls);
    const wchar_t* szOpt;
    if (IMG_FDRIVER(pimage) != 0)
        szOpt = L"DRIVER";
    else
        szOpt = SzSubsystemOption(IMG_SUBSYSTEM(pimage)) + 1;
    Warning(NULL, 0xfeb, L"DELAYLOAD", szOpt);
}

// @ 0x437510
bool __stdcall FDelayLoadLib(const wchar_t* sz)
{
    ARGUMENT_LIST* parg = DelayLoadDlls.pargFirst;
    for (unsigned long i = 0; parg != NULL && i < DelayLoadDlls.c; i++) {
        if (parg->szArg != NULL && lstrcmpiW(parg->szArg, sz) == 0) {
            parg->flags |= 0x200;
            return true;
        }
        parg = parg->pargNext;
    }
    return false;
}

// @ 0x437570
// regs: eax=pnl
bool __stdcall FSameDelayLoadDllsList(NAME_LIST* pnl)
{
    if (DelayLoadDlls.c != pnl->c)
        return false;
    ARGUMENT_LIST* pargNew = pnl->pargFirst;
    ARGUMENT_LIST* pargCur = DelayLoadDlls.pargFirst;
    for (unsigned long i = 0; i < DelayLoadDlls.c; i++) {
        if (wcscmp(pargCur->szArg, pargNew->szArg) != 0)
            return false;
        pargCur = pargCur->pargNext;
        pargNew = pargNew->pargNext;
    }
    return true;
}

// @ 0x4375f0
void __stdcall ReportUnusedDelayDlls(void)
{
    ARGUMENT_LIST* parg = DelayLoadDlls.pargFirst;
    for (unsigned long i = 0; parg != NULL && i < DelayLoadDlls.c; i++) {
        if ((parg->flags & 0x200) == 0)
            Warning(NULL, 0x1067, parg->szArg, parg->szArg);
        parg = parg->pargNext;
    }
}

// @ 0x437640
// regs: ebx=sz
bool __stdcall FInvalidDelayLoadDll(const wchar_t* sz)
{
    for (unsigned int i = 0; i < 10; i++) {
        if (lstrcmpiW(rgszNoDelayDll[i], sz) == 0)
            return true;
    }
    return false;
}

// @ 0x437670
// regs: ecx=c ebx=sz, stack=pfText (the first parameter is unused)
_IMAGE_SECTION_HEADER* __stdcall PImgSectHdrFromSz(_IMAGE_SECTION_HEADER* pshUnused, unsigned long c, const char* sz, bool* pfText)
{
    _IMAGE_SECTION_HEADER* pshEnd = GlobalImgSecHdr + c;
    _IMAGE_SECTION_HEADER* pshFound = NULL;
    for (_IMAGE_SECTION_HEADER* psh = GlobalImgSecHdr; psh < pshEnd; psh++) {
        if (strncmp((char*)psh, sz, strlen(sz)) == 0)
            pshFound = psh;
        else if (pfText != NULL && strncmp((char*)psh, ".text", 5) == 0)
            *pfText = true;
    }
    return pshFound;
}

// @ 0x4376f0
// regs: eax=pfh ecx=fd, stack=pf (the section name is always ".idata$5")
_IMAGE_SECTION_HEADER* __stdcall PImgSectHdrFromSz(int fd, _IMAGE_FILE_HEADER* pfh, const char* sz, bool* pf)
{
    unsigned long cSect = pfh->NumberOfSections;
    if (cSect == 0)
        return NULL;
    if (cGlobalRgciCon < cSect)
        ReallocRgci(cSect);
    FileSeek(fd, pfh->SizeOfOptionalHeader, SEEK_CUR);          // skip the optional header
    FileRead(fd, GlobalImgSecHdr, cSect * sizeof(_IMAGE_SECTION_HEADER));
    return PImgSectHdrFromSz((_IMAGE_SECTION_HEADER*)NULL, cSect, ".idata$5", pf);
}

// @ 0x437800
// regs: eax=pioh, stack: fImport fd pfh pfOrd pwHint.
// Returns the import's name (NULL for an import by ordinal, which sets *pfOrd and *pwHint). A short import object
// carries the name after its header; a COFF object has it in .idata$6 (hint + name) and the ordinal in .idata$5.
char* __stdcall SzHintName(bool fImport, const IMPORT_OBJECT_HEADER* pioh, int fd, _IMAGE_FILE_HEADER* pfh, bool* pfOrd, unsigned short* pwHint)
{
    static Buffer bufName(NULL, NULL, Buffer::GetDefaultAllocator());        // 0x4b3f0c
    char* szName = NULL;
    unsigned long ibMember = MemberSeekBase;
    *pfOrd = false;
    *pwHint = 0;
    if (fImport) {
        if (pioh->NameType == IMPORT_OBJECT_ORDINAL) {
            *pfOrd = true;
            *pwHint = pioh->Hint;
            return NULL;
        }
        if ((long)pioh->SizeOfData >= 0)
            bufName.Ensure(pioh->SizeOfData);
        bufName.pbCur = bufName.pbBase;
        FileSeek(fd, MemberSeekBase + 0x14, SEEK_SET);
        FileRead(fd, bufName.pbBase, pioh->SizeOfData);
        szName = (char*)bufName.pbBase;
        unsigned int nt = pioh->NameType;
        if (nt == IMPORT_OBJECT_NAME)
            return szName;
        bool fX86 = pioh->Machine == 0x14c || pioh->Machine == 0x1a6;
        if (*szName == '?' || *szName == '@' || (fX86 && *szName == '_'))
            szName++;
        if (nt == IMPORT_OBJECT_NAME_UNDECORATE) {
            char* pchAt = strchr(szName, '@');
            if (pchAt != NULL)
                *pchAt = 0;
        }
        return szName;
    }

    FileSeek(fd, ibMember + 0x14, SEEK_SET);
    _IMAGE_SECTION_HEADER* psh = PImgSectHdrFromSz(fd, pfh, ".idata$5", NULL);
    long lThunk = 0;
    FileSeek(fd, psh->PointerToRawData + ibMember, SEEK_SET);
    FileRead(fd, &lThunk, 4);
    if (lThunk < 0) {
        *pfOrd = true;
        *pwHint = (unsigned short)lThunk;
        return szName;
    }
    psh = PImgSectHdrFromSz((_IMAGE_SECTION_HEADER*)NULL, pfh->NumberOfSections, ".idata$6", NULL);
    if ((long)psh->SizeOfRawData >= 0)
        bufName.Ensure(psh->SizeOfRawData);
    bufName.pbCur = bufName.pbBase;
    FileSeek(fd, psh->PointerToRawData + ibMember, SEEK_SET);
    FileRead(fd, bufName.pbBase, psh->SizeOfRawData);
    return (char*)bufName.pbBase + 2;                           // skip the hint
}

// ---- the thunk pieces CImplib emits for a delay import (CImplib::_rgpfnEmitData / _rgpfnEmitRelocs entries) ----

// one IMAGE_RELOCATION (10 bytes) at pb
static __forceinline unsigned char* PutRel(unsigned char* pb, unsigned long va, unsigned long isym, unsigned short type)
{
    *(unsigned long*)pb = va;
    *(unsigned long*)(pb + 4) = isym;
    *(unsigned short*)(pb + 8) = type;
    return pb + 10;
}

// @ 0x437bc0
void CImplib::EmitDataDL_DelayDescr(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    memcpy(pb, DelayDescrTemplate, sizeof(DelayDescrTemplate));
}

// @ 0x437be0
void CImplib::EmitDataDL_NullDelayDescr(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    memset(pb, 0, cb);
}

// @ 0x437c00
void CImplib::EmitDataDL_CvCompile2(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    CvSig.cbSyms = cb - 12;
    CvObjName.reclen = (unsigned short)(cbDll + 7);
    *(unsigned long*)pb = CvSig.sig;
    *(unsigned long*)(pb + 4) = CvSig.dw4;
    *(unsigned long*)(pb + 8) = CvSig.cbSyms;
    *(unsigned long*)(pb + 12) = *(unsigned long*)&CvObjName;
    *(unsigned long*)(pb + 16) = CvObjName.sig;
    memcpy(pb + 0x14, szDll, cbDll + 1);
    memcpy(pb + 0x14 + cbDll + 1, &CvCompile2, sizeof(CVCOMPILE2));
}

// @ 0x437c80
void CImplib::EmitDataDL_INT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (!fNewImport) {
        if (ID_NAMETYPE(pid) == 0)
            *(unsigned long*)pb = ID_HINT(pid) | 0x80000000;
        else
            *(unsigned long*)pb = 0;
        return;
    }
    if (ID_NAMETYPE(pid) == 0) {
        *(unsigned long*)pb = ID_HINT(pid);
        *(unsigned long*)(pb + 4) = 0x80000000;
        return;
    }
    *(unsigned long*)(pb + 4) = 0;
    *(unsigned long*)pb = 0;
}

// @ 0x437ce0
void CImplib::EmitDataDL_IAT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    *(unsigned long*)pb = 0;
    if (fNewImport)
        *(unsigned long*)(pb + 4) = 0;
}

// @ 0x437d00
void CImplib::EmitDataDL_BoundIAT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (fNewImport) {
        memset(pb, 0, cb);
        return;
    }
    memset(pb, 0, cb);
}

// @ 0x437d00
void CImplib::EmitDataDL_NullBoundIAT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (fNewImport) {
        memset(pb, 0, cb);
        return;
    }
    memset(pb, 0, cb);
}

// @ 0x437d00
void CImplib::EmitDataDL_NullIAT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (fNewImport) {
        memset(pb, 0, cb);
        return;
    }
    memset(pb, 0, cb);
}

// @ 0x437d00
void CImplib::EmitDataDL_NullINT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (fNewImport) {
        memset(pb, 0, cb);
        return;
    }
    memset(pb, 0, cb);
}

// @ 0x437d40
void CImplib::EmitDataDL_HintName(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    *(unsigned short*)pb = ID_HINT(pid);
    memcpy(pb + 2, pid->szName, pid->cbName + 1);
}

// @ 0x437d70
void CImplib::EmitDataDL_DelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    memcpy(pb, g_pdti->thunk.pb, g_pdti->thunk.cb);
}

// @ 0x437d90
void CImplib::EmitDataDL_ExternDefn(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    memcpy(pb, g_pdti->externDefn.pb, g_pdti->externDefn.cb);
}

// @ 0x437db0
void CImplib::EmitDataDL_DllName(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    memcpy(pb, szDllAnsi, cbDllAnsi + 1);
}

// @ 0x437dd0
void CImplib::EmitDataDL_TailMerge(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    memcpy(pb, g_pdti->tailMerge.pb, g_pdti->tailMerge.cb);
}

// @ 0x437df0
void CImplib::EmitRelocsDL_DelayDescr(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    bool fBind = IMG_FBIND(pimageDef) != 0;
    bool fUnload = IMG_FUNLOAD(pimageDef) != 0;
    unsigned short rva = g_pdti->relRva;
    unsigned char* p = pb;
    p = PutRel(p, 4, ID_SYM(pid, 0x30), rva);                   // rvaDLLName
    p = PutRel(p, 8, ID_SYM(pid, 0x24), rva);                   // rvaHmod
    p = PutRel(p, 12, ID_SYM(pid, 0x28), rva);                  // rvaIAT
    p = PutRel(p, 16, ID_SYM(pid, 0x2c), rva);                  // rvaINT
    if (fBind)
        p = PutRel(p, 20, ID_SYM(pid, 0x26), rva);              // rvaBoundIAT
    if (fUnload)
        p = PutRel(p, 24, ID_SYM(pid, 0x40), rva);              // rvaUnloadIAT
}

// @ 0x437eb0
void CImplib::EmitRelocsDL_INT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    PutRel(pb, 0, ID_SYM(pid, 0x2e), g_pdti->relRva);
}

// @ 0x437ee0
void CImplib::EmitRelocsDL_IAT(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_SYM(pid, 0x18) == 0x200)
        PutRel(pb, 0, ID_SYM(pid, 0x42), g_pdti->relAddr);
    else
        PutRel(pb, 0, ID_SYM(pid, 0x38), g_pdti->relAddr);
}

// the relocations of a DLPIECE: {offset, symbol (through the import's rgisym), type}
static __forceinline void PutPieceRels(const DLPIECE& pc, ImportData* pid, unsigned char* pb, bool fZeroOk)
{
    for (unsigned int i = 0; i < pc.crel; i++) {
        unsigned long isym = ID_SYM(pid, 0x20 + pc.prel[i].isym * 2);
        if (fZeroOk && pc.prel[i].isym == 0)
            isym = 0;
        pb = PutRel(pb, pc.prel[i].ib, isym, pc.prel[i].type);
    }
}

// @ 0x437f30
void CImplib::EmitRelocsDL_DelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    PutPieceRels(g_pdti->thunk, pid, pb, false);
}

// @ 0x437f90
void CImplib::EmitRelocsDL_ExternDefn(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    PutPieceRels(g_pdti->externDefn, pid, pb, true);
}

// @ 0x437ff0
void CImplib::EmitRelocsDL_TailMerge(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    PutPieceRels(g_pdti->tailMerge, pid, pb, true);
}

// @ 0x438050
void CImplib::EmitDataDL_CvDelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    CvSig.cbSyms = cb - 12;
    *(unsigned short*)&CvThunk = (unsigned short)(pid->cbThunk + 0x23);
    CvThunk.cb = g_pdti->thunk.cb;
    CvThunk.ord = 0;
    *(unsigned long*)pb = CvSig.sig;
    *(unsigned long*)(pb + 4) = CvSig.dw4;
    *(unsigned long*)(pb + 8) = CvSig.cbSyms;
    memcpy(pb + 0xc, &CvThunk, sizeof(CVTHUNK));
    memcpy(pb + 0x25, "__imp_load_", 11);
    memcpy(pb + 0x30, pid->pbThunk, pid->cbThunk + 1);
    memcpy(pb + 0x30 + pid->cbThunk + 1, &CvEnd, 4);
}

// @ 0x438110
void CImplib::EmitRelocsDL_CvDelayThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    unsigned char* p = PutRel(pb, 0x1c, ID_SYM(pid, 0x38), g_pdti->pcv->isymSecRel);
    PutRel(p, 0x20, ID_SYM(pid, 0x38), g_pdti->pcv->isymSection);
}

// @ 0x438160
void CImplib::EmitRelocsDL_CvTailMergeThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    unsigned char* p = PutRel(pb, 0x1c, ID_SYM(pid, 0x32), g_pdti->pcv->isymSecRel);
    PutRel(p, 0x20, ID_SYM(pid, 0x32), g_pdti->pcv->isymSection);
}

// @ 0x4381b0
void CImplib::EmitDataDL_CvTailMergeThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    CvSig.cbSyms = cb - 12;
    *(unsigned short*)&CvThunk = (unsigned short)(cbDll + 0x24);
    CvThunk.cb = g_pdti->tailMerge.cb;
    CvThunk.ord = 4;
    *(unsigned long*)pb = CvSig.sig;
    *(unsigned long*)(pb + 4) = CvSig.dw4;
    *(unsigned long*)(pb + 8) = CvSig.cbSyms;
    memcpy(pb + 0xc, &CvThunk, sizeof(CVTHUNK));
    memcpy(pb + 0x25, "__tailMerge_", 12);
    memcpy(pb + 0x31, szDllId, cbDll + 1);
    memcpy(pb + 0x31 + cbDll + 1, &CvEnd, 4);
}

// @ 0x438260
void CImplib::EmitDataDL_CvExpThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    CvSig.cbSyms = cb - 12;
    const void* pvName = pid->pbThunk;
    unsigned long cbName = pid->cbThunk;
    *(unsigned short*)&CvThunk = (unsigned short)(cbName + 0x18);
    CvThunk.cb = g_pdti->externDefn.cb;
    CvThunk.ord = 0;
    *(unsigned long*)pb = CvSig.sig;
    *(unsigned long*)(pb + 4) = CvSig.dw4;
    *(unsigned long*)(pb + 8) = CvSig.cbSyms;
    memcpy(pb + 0xc, &CvThunk, sizeof(CVTHUNK));
    memcpy(pb + 0x25, pvName, cbName + 1);
    memcpy(pb + cbName + 0x26, &CvEnd, 4);
}

// @ 0x4382f0
void CImplib::EmitRelocsDL_CvExpThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    unsigned char* p = PutRel(pb, 0x1c, ID_SYM(pid, 0x3a), g_pdti->pcv->isymSecRel);
    PutRel(p, 0x20, ID_SYM(pid, 0x3a), g_pdti->pcv->isymSection);
}

// @ 0x438340
void CImplib::EmitDataDL_TailMergeXdata(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) != 0)
        return;
    if (pb != NULL) {
        memcpy(pb, g_pdti->xdata.pb, g_pdti->xdata.cb);
        return;
    }
    FileWrite(fd, g_pdti->xdata.pb, g_pdti->xdata.cb);
}

// @ 0x4383b0
void CImplib::EmitDataDL_IA64Plabel(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) != 0)
        return;
    unsigned long rgdwZero[4] = { 0, 0, 0, 0 };                 // the 16-byte plabel
    if (pb != NULL) {
        memcpy(pb, rgdwZero, 16);
        return;
    }
    FileWrite(fd, rgdwZero, 16);
}

// @ 0x438480
void CImplib::EmitRelocsDL_IA64Plabel(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) != 0)
        return;
    _IMAGE_RELOCATION rel;
    if (pb == NULL)
        FilePad(fd, 0);
    unsigned long isym = ID_SYM(pid, 0x38);
    unsigned char* p;
    if (pb == NULL) {
        PutRel((unsigned char*)&rel, 0, isym, 5);
        WriteRelocations(fd, &rel, 1);
        p = NULL;
    } else
        p = PutRel(pb, 0, isym, 5);
    isym = ID_SYM(pid, 0x44);
    if (p != NULL) {
        PutRel(p, 8, isym, 5);
        return;
    }
    PutRel((unsigned char*)&rel, 8, isym, 5);
    WriteRelocations(fd, &rel, 1);
}

// @ 0x438530
void CImplib::EmitRelocsDL_IA64ExternPlabel(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) != 0)
        return;
    _IMAGE_RELOCATION rel;
    if (pb == NULL)
        FilePad(fd, 0);
    unsigned long isym = ID_SYM(pid, 0x3a);
    unsigned char* p;
    if (pb == NULL) {
        PutRel((unsigned char*)&rel, 0, isym, 5);
        WriteRelocations(fd, &rel, 1);
        p = NULL;
    } else
        p = PutRel(pb, 0, isym, 5);
    isym = ID_SYM(pid, 0x44);
    if (p != NULL) {
        PutRel(p, 8, isym, 5);
        return;
    }
    PutRel((unsigned char*)&rel, 8, isym, 5);
    WriteRelocations(fd, &rel, 1);
}

// @ 0x4385e0
void CImplib::EmitDataDL_TailMergePdata(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) != 0)
        return;
    if (pb != NULL) {
        memcpy(pb, g_pdti->pdata.pb, g_pdti->pdata.cb);
        return;
    }
    FileWrite(fd, g_pdti->pdata.pb, g_pdti->pdata.cb);
}

// @ 0x438650
void CImplib::EmitRelocsDL_TailMergePdata(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    PutPieceRels(g_pdti->pdata, pid, pb, false);
}

// @ 0x4386b0
// regs: eax=szName ebx=fFirst edi=machine
// Bytes of string table the import's symbols need (CalcDelayLoadSymbols writes them; it must agree).
unsigned long __stdcall CbStringTable(const char* szName, unsigned int cbDll, unsigned int cbBase, bool fUnload, bool fBind, bool fFirst, unsigned long machine)
{
    unsigned long cbName = strlen(szName);
    unsigned long cb = 4;
    if (machine == 0x200)
        cb = cbName + 6;
    cb += cbName + 7;
    if (!fNotFirstDll)
        cb += 0x1f;
    if (fFirst)
        cb += 0x1b + cbDll;
    cb += 0x19 + cbDll + cbName;
    if (machine == 0x200)
        cb += cbName + 0xc;
    if (fFirst) {
        cb += 9 + cbDll;
        if (cbDll + 5 > 8)
            cb += 6 + cbDll;
        short cSuffix = 2;
        if (fUnload)
            cSuffix = 3;
        if (fBind)
            cSuffix++;
        cb += (cbBase + 5) * cSuffix;
    }
    return cb + strlen(g_pdti->szHelper) + 1;
}

// The section kinds a machine emits (DTI::rgisec) carry flags that say when each one is present: 0x10 always, 0x40 only
// with /DELAY:UNLOAD, 0x20 only with a bound IAT, 1 per first import of a dll, 2 once the first dll is past, 4 by name only,
// 8 never. csymAlways is added when the condition holds, csymCond when it does not.
// @ 0x438770
// regs: none (the first parameter is dead: every caller passes 0)
unsigned long __stdcall CsymDelayCode(unsigned short wUnused, bool fOrd, bool fFirst, bool fUnload, bool fBind, unsigned long machine)
{
    unsigned long csym = 2;
    if (machine == 0x200)
        csym = 3;
    const int* pisec = g_pdti->rgisec;
    for (unsigned long i = g_pdti->cisec; i != 0; i--, pisec++) {
        const SecAttrib* pattr = &g_rgDelaySecAttrib[*pisec];
        unsigned long flags = pattr->flags;
        if (flags & 0x10)
            csym += pattr->csymAlways;
        else if (flags & 0x40) {
            if (fUnload) {
                if (!(flags & 1) || fFirst)
                    csym += pattr->csymAlways;
            }
        } else if (flags & 0x20) {
            if (fBind) {
                if (!(flags & 1) || fFirst)
                    csym += pattr->csymAlways;
            }
        } else if (flags & 1) {
            if (fFirst)
                csym += pattr->csymAlways;
            else
                csym += pattr->csymCond;
        } else if (flags & 2) {
            if (!fNotFirstDll)
                csym += pattr->csymAlways;
            else
                csym += pattr->csymCond;
        } else if (flags & 4) {
            if (!fOrd)
                csym += pattr->csymAlways;
            else
                csym += pattr->csymCond;
        } else if (flags & 8)
            csym += pattr->csymAlways;
    }
    return csym;
}


// Lays out the delay-import member's sections: the section headers (rgsh) and a table of section kinds (rgbKind) in
// file order, the running file offset *pib, and the 1-based section number of each kind (rgisecDelay).
// The parameter roles are reconstructed from the compiler's use (see delay.md): fOrd p9, fBind p10, fFirst p11,
// fUnload p14, the symbol name p7, the .debug$S sizes p12/p13/p15/p16.
// @ 0x438840
// regs: eax=fNew edi=pib
void __stdcall CreateDelaySectionHeaders(unsigned long machine, bool fNew, _IMAGE_SECTION_HEADER* rgsh, unsigned char* rgbKind,
                                         unsigned long* pib, unsigned long cbRdata, const char* szName, const char* szUnused,
                                         bool fOrd, bool fBind, bool fFirst, unsigned long cbDbgThunk, unsigned long cbDbgTail,
                                         bool fUnload, unsigned long cbDbg0, unsigned long cbDbg1)
{
    unsigned long cbAlign = fNew ? 8 : 4;
    unsigned long flAlign = (fNew ? 0x100000 : 0) + 0x300000;
    memset(rgisecDelay, 0, sizeof(rgisecDelay));
    unsigned int idx = 0;
    const SecAttrib* rgattr = g_rgDelaySecAttrib;
    if (!fNotFirstDll) {
        rgisecDelay[1] = 1;
        rgbKind[0] = 10;
        BuildSectionHeader(&rgsh[0], pib, rgattr[1].szName, 0x20, 0, rgattr[1].characteristics);
        idx = 1;
    }
    if (fFirst) {
        unsigned short cReloc = 6;
        if (!fBind)
            cReloc = 5;
        if (!fUnload)
            cReloc--;
        rgisecDelay[0] = (unsigned short)(idx + 1);
        rgbKind[idx] = 9;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[0].szName, 0x20, cReloc, rgattr[0].characteristics);
        idx++;
    }
    rgisecDelay[2] = (unsigned short)(idx + 1);
    rgbKind[idx] = 11;
    BuildSectionHeader(&rgsh[idx], pib, rgattr[2].szName, cbDbg0, 0, 0x42100040);
    idx++;
    rgisecDelay[5] = (unsigned short)(idx + 1);
    rgbKind[idx] = 14;
    BuildSectionHeader(&rgsh[idx], pib, rgattr[5].szName, cbAlign, 1, rgattr[5].characteristics | flAlign);
    idx++;
    if (fUnload) {
        rgisecDelay[10] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x1b;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[10].szName, cbAlign, 1, rgattr[10].characteristics | flAlign);
        idx++;
    }
    rgisecDelay[3] = (unsigned short)(idx + 1);
    rgbKind[idx] = 12;
    BuildSectionHeader(&rgsh[idx], pib, rgattr[3].szName, cbAlign, 1, rgattr[3].characteristics | flAlign);
    idx++;
    if (fFirst) {
        rgisecDelay[4] = (unsigned short)(idx + 1);
        rgbKind[idx] = 13;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[4].szName, cbAlign, 1, rgattr[4].characteristics | flAlign);
        idx++;
        rgisecDelay[6] = (unsigned short)(idx + 1);
        rgbKind[idx] = 15;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[6].szName, cbAlign, 1, rgattr[6].characteristics | flAlign);
        idx++;
        if (fUnload) {
            rgisecDelay[11] = (unsigned short)(idx + 1);
            rgbKind[idx] = 0x1c;
            BuildSectionHeader(&rgsh[idx], pib, rgattr[11].szName, cbAlign, 1, rgattr[11].characteristics | flAlign);
            idx++;
        }
    }
    if (fBind) {
        rgisecDelay[8] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x10;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[8].szName, cbAlign, 1, rgattr[8].characteristics | flAlign);
        idx++;
        if (fFirst) {
            rgisecDelay[9] = (unsigned short)(idx + 1);
            rgbKind[idx] = 0x11;
            BuildSectionHeader(&rgsh[idx], pib, rgattr[9].szName, cbAlign, 1, rgattr[9].characteristics | flAlign);
            idx++;
        }
    }
    if (!fOrd) {
        unsigned long cb = strlen(szName) + 1;
        if (cb & 1)
            cb = (cb & ~1UL) + 2;                                   // even
        rgisecDelay[7] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x12;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[7].szName, cb + 2, 1, rgattr[7].characteristics);
        idx++;
    }
    unsigned long flText = rgattr[12].characteristics;
    if (machine == 0x200)
        flText = 0x60601020;
    unsigned long flXdata = rgattr[23].characteristics;
    if (machine == 0x8664)
        flXdata = 0x40300040;
    rgisecDelay[12] = (unsigned short)(idx + 1);
    rgbKind[idx] = 0x13;
    BuildSectionHeader(&rgsh[idx], pib, rgattr[12].szName, g_pdti->thunk.cb, g_pdti->thunk.crel, flText);
    idx++;
    if (fFirst) {
        rgisecDelay[16] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x17;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[16].szName, g_pdti->tailMerge.cb, g_pdti->tailMerge.crel, flText);
        idx++;
        if (machine == 0x8664 || machine == 0x200 || machine == 0x1c0) {
            rgisecDelay[20] = (unsigned short)(idx + 1);
            rgbKind[idx] = 0x1d;
            BuildSectionHeader(&rgsh[idx], pib, rgattr[20].szName, g_pdti->pdata.cb, g_pdti->pdata.crel, rgattr[20].characteristics);
            idx++;
            if (machine == 0x8664 || machine == 0x200) {
                rgisecDelay[23] = (unsigned short)(idx + 1);
                rgbKind[idx] = 0x20;
                BuildSectionHeader(&rgsh[idx], pib, rgattr[23].szName, g_pdti->xdata.cb, g_pdti->xdata.crel, flXdata);
                idx++;
            }
        }
    }
    rgisecDelay[13] = (unsigned short)(idx + 1);
    rgbKind[idx] = 0x14;
    BuildSectionHeader(&rgsh[idx], pib, rgattr[13].szName, g_pdti->externDefn.cb, g_pdti->externDefn.crel, flText);
    idx++;
    if (machine == 0x200) {
        rgisecDelay[21] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x1e;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[21].szName, 0x10, 0, rgattr[21].characteristics);
        idx++;
        rgisecDelay[22] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x1f;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[22].szName, 0x10, 0, rgattr[22].characteristics);
        idx++;
    }
    if (fFirst) {
        rgisecDelay[14] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x15;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[14].szName, cbAlign, 1, rgattr[14].characteristics | flAlign);
        idx++;
        rgisecDelay[15] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x16;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[15].szName, cbRdata + 1, 1, rgattr[15].characteristics);
        idx++;
    }
    rgisecDelay[17] = (unsigned short)(idx + 1);
    rgbKind[idx] = 0x18;
    BuildSectionHeader(&rgsh[idx], pib, rgattr[2].szName, cbDbg1, 0, 0x42101040);
    idx++;
    rgisecDelay[18] = (unsigned short)(idx + 1);
    rgbKind[idx] = 0x19;
    BuildSectionHeader(&rgsh[idx], pib, rgattr[2].szName, cbDbgThunk, 0, 0x42101040);
    idx++;
    if (fFirst) {
        rgisecDelay[19] = (unsigned short)(idx + 1);
        rgbKind[idx] = 0x1a;
        BuildSectionHeader(&rgsh[idx], pib, rgattr[2].szName, cbDbgTail, 0, 0x42101040);
    }
}

// ---- symbol-table builders for CalcDelayLoadSymbols (18-byte IMAGE_SYMBOLs written back to back at pbSym) ----

#define ISYM(p)  ((unsigned short)(((unsigned char*)(p) - pbSym) / sizeof(SYMREC)))

// name of an import symbol in the string table: copies szPre then szPost at *ppc, records the offset in the symbol
static __forceinline void SymLongName(SYMREC* ps, unsigned char* pbStr, unsigned char** ppc, const char* szPre, const char* szPost)
{
    ps->n.l.ibStr = (unsigned long)(*ppc - pbStr);
    strcpy((char*)*ppc, szPre);
    strcat((char*)*ppc, szPost);
    *ppc += strlen((char*)*ppc) + 1;
}

// a section symbol (class STATIC, one aux record): returns the next symbol slot
static __forceinline SYMREC* SymSection(SYMREC* ps, const char* szName, unsigned short isec, const _IMAGE_SECTION_HEADER* psh, unsigned short cReloc,
                          unsigned short isecAssoc, unsigned char sel)
{
    SetSymbolShortName(ps->n.sz, szName);
    ps->value = 0;
    ps->sec = isec;
    ps->type = 0;
    ps->cls = 3;
    ps->caux = 1;
    AUXREC* pa = (AUXREC*)(ps + 1);
    pa->cb = psh[isec].SizeOfRawData;
    pa->cReloc = cReloc;
    pa->cLine = 0;
    pa->checksum = 0;
    pa->isecAssoc = isecAssoc;
    pa->selection = sel;
    memset(pa->pad, 0, sizeof(pa->pad));
    return ps + 2;
}

// an external symbol (class EXTERNAL, no aux): the name is filled by the caller
static __forceinline SYMREC* SymExternal(SYMREC* ps, unsigned short isec, unsigned short type)
{
    ps->value = 0;
    ps->sec = isec;
    ps->type = type;
    ps->cls = 2;
    ps->caux = 0;
    return ps + 1;
}

// a class-SECTION (0x68) symbol: the section's name and its characteristics (without the COMDAT bit) as the value
static __forceinline SYMREC* SymSecClass(SYMREC* ps, const char* szName, unsigned long characteristics)
{
    SetSymbolShortName(ps->n.sz, szName);
    ps->value = characteristics;
    ps->sec = 0;
    ps->type = 0;
    ps->cls = 0x68;
    ps->caux = 0;
    return ps + 1;
}

extern const char g_szNullDelayDescriptor[];                   // 0x401c50 "__NULL_DELAY_IMPORT_DESCRIPTOR"

// Builds the symbol table and string table of one delay-import member (the sections CreateDelaySectionHeaders laid
// out): the dll's descriptor and hmod, the import's __imp_<name> and its thunk, the tail merge, the debug sections.
// pbStr: the string table (first string at +4), pbSym: the symbols, *pcsym: symbols written.
// Parameter roles as in CreateDelaySectionHeaders (fOrd p9, fUnload p10, fBind p11, fFirst p12).
// @ 0x438f70
void __stdcall CalcDelayLoadSymbols(unsigned char* pbStr, unsigned char* pbSym, unsigned long* pcsym, const char* szName, const char* szDllId,
                                    unsigned int cbDllId, const char* szBase, _IMAGE_SECTION_HEADER* psh, bool fOrd, bool fUnload,
                                    bool fBind, bool fFirst, unsigned long machine)
{
    const SecAttrib* rgattr = g_rgDelaySecAttrib;
    unsigned char* pc = pbStr + 4;                              // string cursor
    unsigned long cbName = strlen(szName);
    SYMREC* ps = (SYMREC*)pbSym;

    // .feat (absolute, value 1), then the .debug$S section symbol
    memset(ps, 0, sizeof(SYMREC));
    SetSymbolShortName(ps->n.sz, ".feat");
    ps->value = 1;
    ps->sec = -1;
    ps->cls = 3;
    ps++;
    SetSymbolShortName(ps->n.sz, ".debug$S");
    ps->value = 0;
    ps->sec = rgisecDelay[2];
    ps->type = 0;
    ps->cls = 3;
    ps->caux = 0;
    ps++;

    if (!fNotFirstDll) {                                        // the null descriptor ends the dll table
        ps = SymSection(ps, rgattr[1].szName, rgisecDelay[1], psh, 0, 0, 2);
        SymLongName(ps, pbStr, &pc, g_szNullDelayDescriptor, "");
        ps = SymExternal(ps, rgisecDelay[1], 0);
    }
    if (fFirst) {
        unsigned short cReloc = 6;
        if (!fUnload)
            cReloc = 5;
        if (!fBind)
            cReloc--;
        ps = SymSection(ps, rgattr[0].szName, rgisecDelay[0], psh, cReloc, 0, 2);
        rgisymDelay[1] = ISYM(ps);
        SymLongName(ps, pbStr, &pc, "__DELAY_IMPORT_DESCRIPTOR_", szDllId);
        ps = SymExternal(ps, rgisecDelay[0], 0);
        ps = SymSection(ps, rgattr[14].szName, rgisecDelay[14], psh, 0, 0, 2);
        rgisymDelay[2] = ISYM(ps);
        SymLongName(ps, pbStr, &pc, "__hmod__", szDllId);
        ps = SymExternal(ps, rgisecDelay[14], 0);
    }
    if (fBind) {
        ps = SymSection(ps, rgattr[8].szName, rgisecDelay[8], psh, 0, rgisecDelay[5], 5);
        if (fFirst) {
            SymLongName(ps, pbStr, &pc, szBase, "_DLB");
            ps = SymExternal(ps, rgisecDelay[9], 0);
        }
        rgisymDelay[3] = ISYM(ps);
        ps = SymSecClass(ps, rgattr[8].szName, rgattr[8].characteristics & 0xffffefff);
    }
    if (fUnload) {
        ps = SymSection(ps, rgattr[10].szName, rgisecDelay[10], psh, 0, rgisecDelay[5], 5);
        if (fFirst) {
            SymLongName(ps, pbStr, &pc, szBase, "_DLU");
            ps = SymExternal(ps, rgisecDelay[11], 0);
        }
        rgisymDelay[16] = ISYM(ps);
        ps = SymSecClass(ps, rgattr[10].szName, rgattr[10].characteristics & 0xffffefff);
    }

    // the import address table slot: .didat$5 and __imp_<name>
    ps = SymSection(ps, rgattr[5].szName, rgisecDelay[5], psh, 1, 0, 1);
    SymLongName(ps, pbStr, &pc, "__imp_", szName);
    rgisymDelay[5] = ISYM(ps);
    ps = SymExternal(ps, rgisecDelay[5], 0);
    rgisymDelay[4] = ISYM(ps);
    ps = SymSecClass(ps, rgattr[5].szName, rgattr[5].characteristics & 0xffffefff);
    if (fFirst) {
        SymLongName(ps, pbStr, &pc, szBase, "_DLA");
        ps = SymExternal(ps, rgisecDelay[6], 0);
    }

    // the thunk's entry point: .text and the symbol (the name itself, '.'-prefixed on IA64)
    ps = SymSection(ps, rgattr[13].szName, rgisecDelay[13], psh, g_pdti->externDefn.crel, 0, 1);
    unsigned long ibDotName = 0;
    if (machine == 0x200) {
        ps->n.l.ibStr = (unsigned long)(pc - pbStr);
        ibDotName = ps->n.l.ibStr + 1;
        *pc++ = '.';
        strcpy((char*)pc, szName);
        pc += strlen(szName) + 1;
    } else
        ps->n.l.ibStr = (unsigned long)(pc - pbStr) - cbName - 1;       // the name copied after "__imp_"
    rgisymDelay[13] = ISYM(ps);
    ps = SymExternal(ps, rgisecDelay[13], 0x20);
    if (machine == 0x200) {
        ps = SymSection(ps, rgattr[21].szName, rgisecDelay[22], psh, 2, 0, 1);
        ps->n.l.ibStr = ibDotName;
        rgisymDelay[19] = ISYM(ps);
        ps = SymExternal(ps, rgisecDelay[22], 0);
    }

    // .debug$S of the import
    SetSymbolShortName(ps->n.sz, ".debug$S");
    ps->value = 0;
    ps->sec = rgisecDelay[17];
    ps->type = 0;
    ps->cls = 3;
    ps->caux = 1;
    {
        AUXREC* pa = (AUXREC*)(ps + 1);
        pa->cb = psh[rgisecDelay[17]].SizeOfRawData;
        pa->cReloc = 2;
        pa->cLine = 0;
        pa->checksum = 0;
        pa->isecAssoc = rgisecDelay[13];
        pa->selection = 5;
        ps += 2;
    }

    // the import's name table entry (.didat$4) and its section-class symbol
    ps = SymSection(ps, rgattr[3].szName, rgisecDelay[3], psh, (unsigned short)!fOrd, rgisecDelay[5], 5);
    rgisymDelay[6] = ISYM(ps);
    ps = SymSecClass(ps, rgattr[3].szName, rgattr[3].characteristics);
    if (!fOrd) {
        rgisymDelay[7] = ISYM(ps);
        ps = SymSection(ps, rgattr[7].szName, rgisecDelay[7], psh, 0, rgisecDelay[5], 5);
    }

    if (fFirst) {
        // the shared tail merge thunk: defined by the dll's first import, referenced by the others
        SymLongName(ps, pbStr, &pc, szBase, "_DLN");
        ps = SymExternal(ps, rgisecDelay[4], 0);
        ps = SymSection(ps, rgattr[16].szName, rgisecDelay[16], psh, g_pdti->tailMerge.crel, 0, 2);
        SymLongName(ps, pbStr, &pc, "__tailMerge_", szDllId);
        if (machine == 0x200)
            pbStr[ps->n.l.ibStr] = '.';
        rgisymDelay[9] = ISYM(ps);
        ps = SymExternal(ps, rgisecDelay[16], 0);
        if (machine == 0x8664 || machine == 0x200 || machine == 0x1c0) {
            ps = SymSection(ps, rgattr[20].szName, rgisecDelay[20], psh, g_pdti->pdata.crel, rgisecDelay[16], 5);
            if (machine == 0x8664 || machine == 0x200) {
                ps = SymSection(ps, rgattr[23].szName, rgisecDelay[23], psh, 0, rgisecDelay[16], 5);
                rgisymDelay[10] = ISYM(ps);
                SetSymbolShortName(ps->n.sz, rgattr[23].szName);
                ps->value = 0;
                ps->sec = rgisecDelay[23];
                ps->type = 0;
                ps->cls = 3;
                ps->caux = 0;
                ps++;
            }
        }
        SetSymbolShortName(ps->n.sz, ".debug$S");
        ps->value = 0;
        ps->sec = rgisecDelay[19];
        ps->type = 0;
        ps->cls = 3;
        ps->caux = 1;
        {
            AUXREC* pa = (AUXREC*)(ps + 1);
            pa->cb = psh[rgisecDelay[19]].SizeOfRawData;
            pa->cReloc = 2;
            pa->cLine = 0;
            pa->checksum = 0;
            pa->isecAssoc = rgisecDelay[16];
            pa->selection = 5;
            ps += 2;
        }
    } else {
        // an undefined reference to the tail merge of the dll's first import
        SymLongName(ps, pbStr, &pc, "__tailMerge_", szDllId);
        if (machine == 0x200)
            pbStr[ps->n.l.ibStr] = '.';
        rgisymDelay[9] = ISYM(ps);
        ps = SymExternal(ps, 0, 0);
    }

    // the delay thunk itself: .text and __imp_load_<name>
    ps = SymSection(ps, rgattr[12].szName, rgisecDelay[12], psh, g_pdti->thunk.crel, 0, 1);
    SymLongName(ps, pbStr, &pc, "__imp_load_", szName);
    if (machine == 0x200)
        pbStr[ps->n.l.ibStr] = '.';
    rgisymDelay[12] = ISYM(ps);
    ps = SymExternal(ps, rgisecDelay[12], 0);
    if (machine == 0x200) {
        ps = SymSection(ps, rgattr[21].szName, rgisecDelay[21], psh, 0, 0, 2);
        SymLongName(ps, pbStr, &pc, "__imp_load_", szName);
        rgisymDelay[17] = ISYM(ps);
        ps = SymExternal(ps, rgisecDelay[21], 0);
    }
    // .debug$S of the delay thunk, and the reference to the delay-load helper
    SetSymbolShortName(ps->n.sz, ".debug$S");
    ps->value = 0;
    ps->sec = rgisecDelay[18];
    ps->type = 0;
    ps->cls = 3;
    ps->caux = 1;
    rgisymDelay[14] = ISYM(ps);
    {
        AUXREC* pa = (AUXREC*)(ps + 1);
        pa->cb = psh[rgisecDelay[18]].SizeOfRawData;
        pa->cReloc = 2;
        pa->cLine = 0;
        pa->checksum = 0;
        pa->isecAssoc = rgisecDelay[12];
        pa->selection = 5;
        ps += 2;
    }
    ps->n.l.ibStr = (unsigned long)(pc - pbStr);
    strcpy((char*)pc, g_pdti->szHelper);
    pc += strlen(g_pdti->szHelper) + 1;
    rgisymDelay[11] = ISYM(ps);
    ps = SymExternal(ps, 0, 0);

    if (fFirst) {                                               // the dll name string: .rdata and __sz_<dll>
        ps = SymSection(ps, rgattr[15].szName, rgisecDelay[15], psh, 0, 0, 2);
        if (cbDllId + 5 < 9) {
            char rgch[16];
            strcpy_s(rgch, sizeof(rgch), "__sz_");
            strcat_s(rgch, sizeof(rgch), szDllId);
            SetSymbolShortName(ps->n.sz, rgch);
        } else
            SymLongName(ps, pbStr, &pc, "__sz_", szDllId);
        rgisymDelay[8] = ISYM(ps);
        ps = SymExternal(ps, rgisecDelay[15], 0);
    }
    if (machine == 0x200) {                                     // the undefined global pointer
        SetSymbolShortName(ps->n.sz, "__gp");
        rgisymDelay[18] = ISYM(ps);
        ps = SymExternal(ps, 0, 0);
    }
    *pcsym = (unsigned long)(((unsigned char*)ps - pbSym) / sizeof(SYMREC));
}

// @ 0x43a450
// regs: ebx=fFirst
unsigned short __stdcall CsecDelayCode(bool fOrd, bool fFirst, bool fUnload, bool fBind)
{
    unsigned short csec = 0;
    const int* pisec = g_pdti->rgisec;
    for (unsigned long i = g_pdti->cisec; i != 0; i--, pisec++) {
        unsigned long flags = g_rgDelaySecAttrib[*pisec].flags;
        if (flags & 0x10)
            csec++;
        else if (flags & 0x40) {
            if (fUnload) {
                if (!(flags & 1) || fFirst)
                    csec++;
            }
        } else if (flags & 0x20) {
            if (fBind) {
                if (!(flags & 1) || fFirst)
                    csec++;
            }
        } else if (flags & 1) {
            if (fFirst)
                csec++;
        } else if (flags & 2) {
            if (!fNotFirstDll)
                csec++;
        } else if (flags & 4) {
            if (!fOrd)
                csec++;
        } else if (flags & 8)
            csec++;
    }
    return csec;
}

// Emits one delay-load import: lays out its sections (CreateDelaySectionHeaders), writes the COFF header fields into
// pfh, then the symbol table and string table at the end of the output (the caller writes the section contents
// through the Emit*DL_* pieces). Fills *pid with what the pieces need; *pfNew says whether this import starts the
// dll's descriptor.
// @ 0x43a4e0
// regs: this=[esp] szName=ecx
void CImplib::EmitDelayLoadCode(bool fFirst, bool fImport, const IMPORT_OBJECT_HEADER& hdr, int fdIn, _IMAGE_FILE_HEADER* pfh,
                                unsigned short wMachineIn, const char* szName, _IMAGE_SECTION_HEADER* pshUnused, unsigned char* pbUnused,
                                ImportData* pid, bool* pfNew)
{
    Buffer bufStr(NULL, NULL, Buffer::GetDefaultAllocator());
    bool fBind = IMG_FBIND(pimageDef) != 0;
    bool fUnload = IMG_FUNLOAD(pimageDef) != 0;
    *(const wchar_t**)&szPhase = L"CImplib::EmitDelayLoadCode";
    if (!fDelayInit) {
        switch (wMachine) {
        case 0x200:  *(const DTI**)&g_pdti = &dtiIA64;  break;
        case 0x14c:  *(const DTI**)&g_pdti = &dtiX86;   break;
        case 0x1c0:  *(const DTI**)&g_pdti = &dtiARM;   break;
        case 0x8664: *(const DTI**)&g_pdti = &dtiAMD64; break;
        }
        if (fNotFirstDll || !fFirst)
            fNotFirstDll = true;
        else
            fNotFirstDll = false;
        fDelayInit = true;
    }
    if (fINCR && fIncrDbFile)
        fNotFirstDll = !*pfNew;
    else
        *pfNew = !fNotFirstDll;
    memset(rgisymDelay, 0, sizeof(rgisymDelay));
    if (strncmp(szName, "__imp_", 6) == 0)
        szName += 6;
    if (wMachineIn == 0x200 && *szName == '.')
        szName++;

    bool fOrd;
    unsigned short wHint;
    char* szHint = SzHintName(fImport, &hdr, fdIn, pfh, &fOrd, &wHint);
    unsigned int cbCv;
    const char* szCv = SzCvName(szHint, &cbCv);
    unsigned int cbBase = strlen(szNullThunk);
    unsigned long cbStr = CbStringTable(szName, cbDll, cbBase, fUnload, fBind, fFirst, wMachineIn);
    unsigned char* pbStr;
    bufStr.Reserve(cbStr, &pbStr);
    *(unsigned long*)pbStr = cbStr;

    unsigned short csec = CsecDelayCode(fOrd, fFirst, fUnload, fBind);
    unsigned long csym = CsymDelayCode(0, fOrd, fFirst, fUnload, fBind, wMachineIn);
    if (fFirst)
        CvObjName.reclen = (unsigned short)(cbDll + 7);
    unsigned long ib = csec * sizeof(_IMAGE_SECTION_HEADER) + sizeof(_IMAGE_FILE_HEADER);
    _IMAGE_SECTION_HEADER* rgsh = (_IMAGE_SECTION_HEADER*)GlobalImgSecHdr;      // scratch: the original uses stack space
    unsigned char rgbKind[64];
    CreateDelaySectionHeaders(wMachineIn, fNewImport != 0, rgsh, rgbKind, &ib, cbBase, szName, szDllId, fOrd, fBind, fFirst,
                              cbDll + 0x3f, cbCv + 0x2a, fUnload, cbCv + 0x35, cbDll + 0x36);

    FileSeek(fdIn, 0, SEEK_END);
    pfh->NumberOfSections = csec;
    pfh->NumberOfSymbols = csym;
    pfh->PointerToSymbolTable = 0;
    pfh->SizeOfOptionalHeader = 0;
    pfh->Machine = wMachineIn;

    unsigned char rgSym[0x708];
    memset(rgSym, 0, sizeof(rgSym));
    unsigned long csymOut = csym;
    CalcDelayLoadSymbols(pbStr, rgSym, &csymOut, szName, szDllId, cbDll, szNullThunk, rgsh - 1, fOrd, fUnload, fBind, fFirst, wMachine);

    size_t cbHint = szHint != NULL ? strlen(szHint) + 1 : 0;
    char* szHintCopy = NULL;
    if (szHint != NULL) {
        szHintCopy = (char*)PvAllocInl(cbHint);
        memcpy(szHintCopy, szHint, cbHint);
    }
    pid->szName = szHintCopy;
    pid->cbName = szHint != NULL ? strlen(szHint) : 0;
    pid->cbPad = FileTell(fd);                                  // 0x14: the file position of the member
    char* szCvCopy = NULL;
    if (szCv != NULL) {
        size_t cbCvCopy = strlen(szCv) + 1;
        szCvCopy = (char*)PvAllocInl(cbCvCopy);
        memcpy(szCvCopy, szCv, cbCvCopy);
    }
    pid->cbThunk = cbCv;
    pid->pbThunk = (unsigned char*)szCvCopy;
    ID_SYM(pid, 0x18) = wMachine;
    ID_NAMETYPE(pid) = !fOrd;
    ID_HINT(pid) = wHint;
    ID_NOTHUNK(pid) = 0;
    memcpy((char*)pid + 0x20, rgisymDelay, sizeof(rgisymDelay));

    FileWrite(fd, rgSym, csymOut * sizeof(SYMREC));
    FileWrite(fd, pbStr, cbStr);
    fNotFirstDll = true;
}

// @ 0x43ab10
// regs: none (fd and pfh arrive on the stack)
bool __stdcall FLoadingImport(int fdIn, _IMAGE_FILE_HEADER* pfh, bool fImplicit, const wchar_t* szDll, const char* szSym)
{
    bool fText = false;
    if (PImgSectHdrFromSz(fdIn, pfh, ".idata$5", &fText) == NULL)
        return false;
    if (!fText && fImplicit)
        Fatal(NULL, 0x4aa, szDll, SzOutputSymbolName(szSym, true));
    return true;
}

// @ 0x43ab70
// regs: this=eax
void IMAGE::SortDelayIdata(void)
{
    if (DelayLoadDlls.c == 0)
        return;
    if (wMachine == 0x200)
        MovePgrp(".didat$5", psecDelayLoadDescriptor, psecGpData);
    if (!fINCR) {
        if (wMachine != 0x200)
            MovePgrp(".didat$5", psecDelayLoadDescriptor, psecData);
        AppendPsec(psecDelayLoadDescriptor, psecReadOnlyData);
        psecDelayLoadDescriptor = psecReadOnlyData;
    }
}
