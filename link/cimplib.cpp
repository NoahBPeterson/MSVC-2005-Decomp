// link.exe cimplib.obj (src/link/cimplib.cpp): import-library generation (/DEF, /DLL implib: CImplib), plus the
// small Buffer / IMAGE / EXTERNAL members the compiler placed in this object. 72 functions, 0x419eb0..0x4218d0.
// First draft: every function is written in address order with a "// @ 0x<va>" marker; see cimplib.md.
#include "link.h"
#include <time.h>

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
struct CVTHUNK    { unsigned char rg[0x16]; unsigned short seg; unsigned short cb; unsigned char ord; };  // S_THUNK32 head (0x19)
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

struct NAME_LIST { void* pnlFirst; void* pnlLast; unsigned long c; };            // filename / export lists (12 bytes)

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
class IMAGE {                                               // 1000 bytes (InitImage); only the fields cimplib touches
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
private:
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

void __stdcall FileRead(int fd, void* pv, unsigned int cb);                             // 0x4214b0
void __stdcall InitImage(IMAGE** ppimage);                                              // 0x421440
long __stdcall FileTell(int fd);                                                        // 0x421630
CON* __stdcall PconICFPcon(CON* pcon);                                                  // 0x421810
template<class T> T* __stdcall PvAlloc(unsigned int c);                                  // 0x421410 (T = unsigned short)
unsigned long __stdcall sgetl(unsigned long* pul);                                      // 0x421600
bool __stdcall FIsASCIIString(const unsigned short* wsz);                               // 0x419eb0
bool __stdcall FIsANSIConvertible(const unsigned short* wsz);                           // 0x419ee0
void __stdcall BuildSectionHeader(_IMAGE_SECTION_HEADER* psh, unsigned long* pib, const char* szName, unsigned long cb,
                                  unsigned short cReloc, unsigned long flags);          // 0x41a230
// Other modules' functions (VA; the mangled name is the signature; see docs/link/decomp.md)
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);              // 0x412320 bufio (the inlined Buffered/MappedWrite pairs)
int __stdcall FileOpen(const wchar_t* szFile, int mode, int share, unsigned long);     // 0x414230
int __stdcall FileClose(int fd, bool fDelete);                                         // 0x4145d0
void __stdcall FilePad(int fd, unsigned long);                                         // 0x436cd0 deflib (pad to even)
void __stdcall WriteRelocations(int fd, struct _IMAGE_RELOCATION* prel, unsigned long c);   // 0x492980
void __stdcall WriteFileHeader(int fd, bool f, struct _IMAGE_FILE_HEADER* pfh, struct _IMAGE_FILE_HEADER*);   // 0x492670
void __stdcall WriteMemberHeader(int fd, const char* szName, bool fLong, long long cb, unsigned short, long, struct _IMAGE_ARCHIVE_MEMBER_HEADER*);   // 0x461360
void __stdcall EmitStrings(int fd, ST* pst, bool f);                                   // 0x461230
void __stdcall EmitOffsets(int fd, ST* pst, bool f);                                   // 0x4614d0
unsigned long __stdcall CountExternTable(ST* pst, unsigned long*, unsigned long*, unsigned long*);   // 0x461120
EXTERNAL** __stdcall RgpexternalSort(ST* pst, int (__cdecl* pfn)(const void*, const void*));   // 0x4957c0
int __cdecl CompareExternalName(const void*, const void*);                            // 0x495770
void __stdcall SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);                         // 0x495370
unsigned long __stdcall LookupLongName(StringTableUnique* pstu, const char* sz);       // 0x492030
void __stdcall SetSymbolShortName(char (&rgch)[8], const char* sz);                    // 0x496be0
const char* __stdcall SzCvName(const char* sz, unsigned int* pcb);                     // 0x435650
bool __stdcall IsMSILSymbol(const char* sz);                                           // 0x49d240
const char* __stdcall SzUMNFromMN(const char* sz, unsigned int mach);                  // 0x4571e0
wchar_t* __stdcall SzOutputSymbolName(const char* sz, bool f);                         // 0x430bc0
void __stdcall AppendList(NAME_LIST& pnl, NAME_LIST* pnl2);                            // 0x435730
void __stdcall FreeArgumentList(NAME_LIST* pnl);                                       // 0x48bb40
void __stdcall ParseDefinitionFile(IMAGE* pimage, const wchar_t* sz);                  // 0x436930
void __stdcall ParseExportDirectives(IMAGE* pimage, NAME_LIST& nl);                    // 0x4357d0
void __stdcall GetExportFilename(void);                                                // 0x435810
void __stdcall VerifyFilenames(IMAGE* pimage, bool f);                                 // 0x4358a0
void __stdcall FuzzyLookup(ST* pst, IMAGE* pimage, bool, bool, bool, bool);            // 0x496800
bool __stdcall FSetEntryPoint(IMAGE* pimage);                                          // 0x471e30
void __stdcall FreeImage(IMAGE** ppimage, bool f);                                     // 0x456db0
void __cdecl Message(unsigned int msg, ...);                                           // 0x44da20
void __stdcall OnExitCleanup(void);                                                    // 0x493590
unsigned long __stdcall BufferedRead(FI* pfi, void* pv, unsigned long cb);             // 0x414d00
unsigned long __stdcall MappedRead(FI* pfi, void* pv, unsigned long cb);              // 0x4154d0

// globals (VA, type from the PDB)
extern const unsigned short* szPhase;                                                  // 0x4a530c
extern CVOBJNAME CvObjNameC11;                                                         // 0x4a5318
extern CVCOMPILE2 CvCompile2C11;                                                       // 0x4a5320
extern CVTHUNK CvThunkC11;                                                             // 0x4a534c
extern CVSIG CvSig;                                                                    // 0x4a5368
extern CVOBJNAME CvObjName;                                                            // 0x4a5374
extern CVCOMPILE2 CvCompile2;                                                          // 0x4a537c
extern unsigned char CvEnd[4];                                                         // 0x4a5? S_END trailer
extern unsigned char CvSigHdr[4];                                                      // 0x40293c .debug$S signature word
extern unsigned short wCvMachine;                                                      // 0x4a5384/0x4a5328 (CvCompile machine)
extern const _IMAGE_SECTION_HEADER NullSectionHdr;                                     // zeroed 40-byte header template
extern char* EntryPointName;                                                           // 0x4a5a24
extern bool fReproducible;                                                             // 0x4a5a52
extern bool g_fSkipUnderscore;                                                         // 0x4a5a53
extern unsigned long LargestOrdinal;                                                   // 0x4a5a64
extern unsigned long SmallestOrdinal;                                                  // 0x4a5a68
extern bool g_fPrependUnderscore;                                                      // 0x4a5a6c
extern bool BadFuzzyMatch;                                                             // 0x4a5e8a
extern TOOL_TYPE Tool;                                                                 // 0x4a5e94
extern EXTERNAL* pextEntry;                                                            // 0x4a5ea0
extern unsigned long UndefinedSymbols;                                                 // 0x4a5f04
extern CImplib* g_pimplib;                                                             // 0x4a5f1c
extern wchar_t* szExportFilename;                                                      // 0x4a5f20
extern unsigned long* g_rgMemberStart;                                                 // 0x4a6128
extern NAME_LIST ArchiveFilenameArguments, ObjectFilenameArguments, FilenameArguments, ExportSwitches, ExportDirectives;
extern bool fMD5DefFilename;                                                           // 0x4a620c
extern unsigned char* rgbMD5DefFilename;                                               // 0x4a6210
extern const wchar_t* DefFilename;                                                     // 0x4a6220
extern const wchar_t* OutFilename;                                                     // 0x4a6228
extern BLK blkDirectives;                                                              // 0x4b2c1c
extern unsigned long g_stSortCtx[3];                                                   // 0x4b2ea0 snapshot of the ST fields RgpexternalSort's comparer reads
extern int g_fdOut;                                                                    // 0x4b3e4c the output file handle every CImplib uses
extern THUNK_INFO tiARM, tiX86, tiIA64, tiX64;                                         // 0x4029e0 / 0x4029fc / 0x402a18 / 0x402a88
extern THUNK_INFO tiMips, tiSH4, tiThumb;                                              // 0x402a34 / 0x402a50 / 0x402a6c
extern _IMAGE_SYMBOL g_symCvSymbol0, g_symCvSymbol1;                                   // 0x4028c4 / 0x4028ec
extern unsigned long g_cbThunkBuf;                                                     // 0x4a5450 size of the thunk scratch buffer
extern unsigned char* g_pbThunkBuf;                                                    // 0x4b3f30 thunk scratch buffer

// ST::RgpextSorted: the sort-once cache every export walker inlines
__forceinline EXTERNAL** RgpextSortedInl(ST* pst)
{
    if (pst->rgpext == NULL) {
        g_stSortCtx[0] = (unsigned long)pst->pbStrings;
        g_stSortCtx[1] = pst->cbStrings;
        g_stSortCtx[2] = pst->dw08;
        pst->rgpext = RgpexternalSort(pst, CompareExternalName);
    }
    return pst->rgpext;
}

// the CImplib's whole output goes through the bufio FileWrite; strings stay C strings
static const char szEmpty[] = "";
// phase strings (L"CImplib::...") are set into szPhase at each function's entry
#define PHASE(s) (szPhase = (const unsigned short*)(s))
// ---------------------------------------------------------------------------------------------------------

// @ 0x419eb0
bool __stdcall FIsASCIIString(const unsigned short* wsz)
{
    for (; *wsz != 0; wsz++) {
        if (!iswascii(*wsz))
            return false;
    }
    return true;
}

// @ 0x419ee0
bool __stdcall FIsANSIConvertible(const unsigned short* wsz)
{
    BOOL fUsedDefault = FALSE;
    int cch = (int)wcslen((const wchar_t*)wsz);
    if (cch != 0) {
        if (WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, (LPCWSTR)wsz, cch, NULL, 0, NULL, &fUsedDefault) == 0)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    }
    return fUsedDefault == FALSE;
}

// @ 0x419f40
CImplib::CImplib(IMAGE* pimage, int fdIgnored, const wchar_t* szDllName, unsigned short wMach, unsigned long tm)
{
    cMembers = 0;
    pimageDef = 0;
    pimageObj = 0;
    rgbOrdUsed = 0;
    pti = 0;
    ibLinkerMember2 = 0;
    cEAT = 0;
    rgwOrdinal = 0;
    dw54 = 0;
    timestamp = tm;
    wMachine = wMach;
    MakeDllNames(szDllName);
    szNullThunk = SzNullThunk();
    fd = g_fdOut;
    fNewImport = pimage->fMSILFlag;
    GetThunkInfo(true);
    pimageDef = pimage;
}

// @ 0x419fa0
CImplib::~CImplib()
{
    HeapFree(Heap::hheap, 0, rgbOrdUsed);
    HeapFree(Heap::hheap, 0, rgwOrdinal);
    HeapFree(Heap::hheap, 0, wszDll);
    HeapFree(Heap::hheap, 0, szDll);
    HeapFree(Heap::hheap, 0, szDllId);
    HeapFree(Heap::hheap, 0, szDllAnsi);
    HeapFree(Heap::hheap, 0, szNullThunk);
}

// @ 0x41a010
void CImplib::BuildRawDataFromExternTable(BLK* pblk, unsigned long* rgibName, unsigned long ibPtrs, unsigned long ibOrds)
{
    PHASE(L"CImplib::BuildRawDataFromExternTable");
    if (pimageDef == NULL)
        return;
    ST* pst = pimageDef->pst;
    EXTERNAL** rgpext = RgpextSortedInl(pst);
    unsigned long cext = pst->pht->celement;
    for (unsigned long i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        unsigned long ordBase = SmallestOrdinal;
        if (!(pext->flags & 1) || (pext->flags & 0x800))
            continue;
        unsigned short wOrd;
        if (pext->ordinal == 0) {
            // no ordinal given: take the first free slot
            char* pbUsed = (char*)rgbOrdUsed;
            wOrd = 0;
            while (pbUsed[wOrd] != 0)
                wOrd++;
            pbUsed[wOrd] = 1;
            pext->ordinal = wOrd + ordBase;
        } else {
            wOrd = (unsigned short)(pext->ordinal - SmallestOrdinal);
            pext->ordinal |= 0x80000000;
        }
        if ((pext->ulValue != -1 || !(pext->flags & 0x20)) && (pext->bFlags & 1) &&
            (IsMSILSymbol(pst->pbStrings + pext->ibName) || (pext->szAlias != NULL && IsMSILSymbol(pext->szAlias))))
            Fatal(NULL, 0x4e5, WszDupUtf8(pst->pbStrings + pext->ibName));
        if (!(pext->flags & 0x8000)) {
            const char* szExp = pst->pbStrings + pext->ibName;
            if (g_fPrependUnderscore && *szExp != '?' && *szExp != '@')
                szExp++;
            char* szDup = NULL;
            if (pext->flags & 0x10) {
                szDup = SzDup(szExp);
                szExp = szDup;
                char* pchAt = strchr(szDup, '@');
                if (pchAt != NULL)
                    *pchAt = '\0';
            }
            if (ibPtrs == 0) {
                *(unsigned long*)(pblk->pb + ibOrds) = pblk->cb;
                ibOrds += 4;
            } else {
                *(unsigned long*)ibPtrs = pblk->cb;
                ibPtrs += 4;
            }
            IbAppendStr(pblk, szExp, false);
            if (pext->flags & 0x10)
                HeapFree(Heap::hheap, 0, szDup);
            *(unsigned short*)(pblk->pb + (unsigned long)rgibName) = wOrd;
            rgibName = (unsigned long*)((char*)rgibName + 2);
        }
        if (pext->flags & 0x200)
            pext->ibData = IbAppendStr(pblk, szEmpty, false);
    }
}

// @ 0x41a230
void __stdcall BuildSectionHeader(_IMAGE_SECTION_HEADER* psh, unsigned long* pib, const char* szName, unsigned long cb,
                                  unsigned short cReloc, unsigned long flags)
{
    // zero the header, copy the name, then lay the raw data and relocations out after *pib (each 2-aligned)
    memset(psh, 0, sizeof(*psh));
    strncpy((char*)psh->Name, szName, 8);
    psh->SizeOfRawData = cb;
    psh->NumberOfRelocations = cReloc;
    psh->Characteristics = flags;
    unsigned long ib = *pib;
    if (ib & 1)
        ib = (ib & ~1u) + 2;
    psh->PointerToRawData = ib;
    ib += cb;
    if (cReloc != 0) {
        if (ib & 1)
            ib = (ib & ~1u) + 2;
        psh->PointerToRelocations = ib;
        ib += cReloc * 10;
    }
    *pib = ib;
}

// @ 0x41a230 (ICF alias of BuildSectionHeader)
void __stdcall CImplib::BuildThunkSectionHeader(_IMAGE_SECTION_HEADER* psh, unsigned long* pib, const char* szName,
                                                unsigned int cb, unsigned short cReloc, unsigned long flags)
{
    BuildSectionHeader(psh, pib, szName, cb, cReloc, flags);
}

// @ 0x41a2d0
unsigned long CImplib::CEATEntries(unsigned long cNames)
{
    unsigned long c = (LargestOrdinal - SmallestOrdinal) + 1;
    if (c <= cNames) {
        c = cNames;
        if (SmallestOrdinal + cNames > 0x10000)
            SmallestOrdinal = 0x10000 - cNames;
    }
    if (c >= 0x10000)
        Fatal(NULL, 0x49e);
    return c;
}

// @ 0x41a320
unsigned int CImplib::CbCvExportSyms(void) const
{
    ST* pst = pimageDef->pst;
    unsigned int cb = 0;
    PHASE(L"CImplib::CbCvExportSyms");
    EXTERNAL** rgpext = RgpextSortedInl(pst);
    for (unsigned int i = 0; i < pst->pht->celement; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 1) && !(pext->flags & 0x800)) {
            const char* sz = pext->szAlias;
            if (sz == NULL || (pext->flags & 0x200))
                sz = pext->ibName + pst->pbStrings;
            cb += strlen(sz) + 9;
        }
    }
    return cb;
}

// @ 0x41a3c0
void CImplib::CompleteLinkerMembers(void)
{
    unsigned long i;
    PHASE(L"CImplib::CompleteLinkerMembers");
    FileSeek(fd, 0x48, SEEK_SET);
    EmitOffsets(fd, pimageDef->pst, false);
    FileSeek(fd, ibLinkerMember2 + 0x40, SEEK_SET);
    for (i = 0; (unsigned short)i < cMembers; i++)
        FileWrite(fd, &g_rgMemberStart[(unsigned short)i + 1], 4);
    FileSeek(fd, 4, SEEK_CUR);
    EmitOffsets(fd, pimageDef->pst, true);
}

// @ 0x41a5c0
void CImplib::CreateImportSymbols(unsigned long* pc)
{
    ST* pst = pimageDef->pst;
    *pc += CsymCreateThunkSymbols();
    size_t cb = cbDllBase + 0x15;
    char* sz = (char*)PvAllocInl(cb);
    strcpy_s(sz, cb, "__IMPORT_DESCRIPTOR_");
    strcat_s(sz, cb, szDllBase);
    EXTERNAL* pext = pst->LookupExternSz(sz, NULL, 0);
    SetDefinedExt(pimageDef->pst->pextList, true, pst);
    pext->flags |= 0x800;
    pext->wMember = 1;
    HeapFree(Heap::hheap, 0, sz);
    pext = pst->LookupExternSz("__NULL_IMPORT_DESCRIPTOR", NULL, 0);
    SetDefinedExt(pext, true, pst);
    pext->flags |= 0x800;
    pext->wMember = 2;
    szNullThunk = SzNullThunk();
    pext = pst->LookupExternSz(szNullThunk, NULL, 0);
    SetDefinedExt(pimageDef->pst->pextList, true, pst);
    pext->flags |= 0x800;
    pext->wMember = 3;
}

// @ 0x41a6c0
unsigned long CImplib::CsymCreateThunkSymbols(void)
{
    ST* pst = pimageDef->pst;
    PHASE(L"CImplib::CsymCreateThunkSymbols");
    if (pst == NULL)
        return 0;
    // list the not-yet-thunked exports (reverse of the hash table's enumeration order)
    struct LNK { EXTERNAL* pext; LNK* plnkNext; };
    HT* pht = pst->pht;
    HTENUM* penumSave = pht->penum;
    pht->penum = (HTENUM*)PvAllocZInl(sizeof(HTENUM) + 4);          // push a fresh enumeration state (0x10 bytes)
    *(HTENUM**)((char*)pht->penum + 0xc) = penumSave;
    pht->penum->ibucket = 0;
    pht->penum->celement = 0;
    pht->penum->pelement = 0;
    LNK* plnk = NULL;
    ELEMENT* pel;
    while ((pel = PelementEnumerateNext_HT(pht)) != NULL && pel->pv != NULL) {
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        if ((pext->flags & 1) && !(pext->flags & 0x100000)) {
            LNK* plnkNew = (LNK*)PvAllocInl(sizeof(LNK));
            plnkNew->plnkNext = plnk;
            plnkNew->pext = pext;
            plnk = plnkNew;
        }
    }
    void* pvEnum = pst->pht->penum;                                // pop the enumeration state
    pst->pht->penum = *(HTENUM**)((char*)pvEnum + 0xc);
    HeapFree(Heap::hheap, 0, pvEnum);

    unsigned long csym = 0;
    while (plnk != NULL) {
        EXTERNAL* pext = plnk->pext;
        LNK* plnkNext = plnk->plnkNext;
        HeapFree(Heap::hheap, 0, plnk);
        const char* szName = pext->ibName + pst->pbStrings;
        size_t cb = strlen(szName) + 7;
        char* szImp = (char*)PvAllocInl(cb);
        strcpy_s(szImp, cb, "__imp_");
        strcat_s(szImp, cb, szName);
        EXTERNAL* pextImp = pst->LookupExternSz(szImp, NULL, 0);
        HeapFree(Heap::hheap, 0, szImp);
        if (!(pextImp->flags & 1)) {
            if (!fINCR && (pextImp->flags & 0x1000)) {
                while (pextImp->pv28 != NULL) {
                    void** pv = (void**)pextImp->pv28;
                    pextImp->pv28 = *pv;
                    HeapFree(Heap::hheap, 0, pv);
                }
                pextImp->flags &= ~0x1000u;
            }
            pextImp->flags |= 1;
            // unlink from the undefined list
            if (pextImp->pextNext != NULL)
                pextImp->pextNext->ppextPrev = pextImp->ppextPrev;
            *pextImp->ppextPrev = pextImp->pextNext;
            if (pst->pextList == pextImp->pextNext)
                *(EXTERNAL***)&pst->pextList = pextImp->ppextPrev;
            pextImp->ppextPrev = NULL;
            pextImp->pextNext = NULL;
        }
        pextImp->flags |= 0x800;
        pextImp->ibData = 0;
        pextImp->wMember = (unsigned short)pext->wMember;
        pextImp->dw10 = pext->dw10;
        plnk = plnkNext;
        csym++;
        if (!(pext->flags & 0x2008) && wMachine == 0x200) {
            // IA64: a ".name" label for the plabel as well
            size_t cb2 = strlen(szName) + 2;
            char* szDot = (char*)PvAllocInl(cb2);
            strcpy_s(szDot, cb2, ".");
            strcat_s(szDot, cb2, szName);
            EXTERNAL* pextDot = pst->LookupExternSz(szDot, NULL, 0);
            HeapFree(Heap::hheap, 0, szDot);
            SetDefinedExt(pextDot, true, pst);
            if (!(pextDot->flags & 0x400))
                pextDot->flags |= 0x800;
            pextDot->ibData = 0;
            pextDot->wMember = (unsigned short)pext->wMember;
            pextDot->dw10 = pext->dw10;
            csym++;
        }
    }
    return csym;
}

// @ 0x41a9a0
int CImplib::DefLibMain(void)
{
    CImplib* pimplib = g_pimplib;
    const unsigned short* szPhaseSave = szPhase;
    bool fThunkNew;
    PHASE(L"CImplib::DefLibMain");
    Init();
    fThunkNew = (ObjectFilenameArguments.c != 0 || FilenameArguments.c != 0);          // 0x4a61a0 / 0x4a6194
    if (Tool == 5 && (fThunkNew || ExportSwitches.c != 0))                              // 0x4a61ac
        fThunkNew = true;
    pimplib->cMembers = 3;
    pimplib->GetThunkInfo(fThunkNew);
    unsigned long cMembers = pimplib->cMembers;
    ParseDefinitionFile(pimplib->pimageDef, DefFilename);
    ParseExportDirectives(pimplib->pimageDef, ExportDirectives);
    IMG_INT(pimplib->pimageDef, 0x184) = 2;
    if (!fThunkNew) {
        IMG_INT(pimplib->pimageObj, 0x174) = 1;
    } else {
        if (Tool == 4) {
            AppendList(ObjectFilenameArguments, &FilenameArguments);
            AppendList(ArchiveFilenameArguments, &FilenameArguments);
            FreeArgumentList(&FilenameArguments);
            FreeArgumentList(&ObjectFilenameArguments);
            pimplib->pimageObj->ContribInit();
            pimplib->pimageObj->Pass1();
        } else {
            ParseExportDirectives(pimplib->pimageDef, ExportDirectives);
        }
        FuzzyLookup(pimplib->pimageObj->pst, pimplib->pimageDef, IMG_F155(pimplib->pimageDef) == 0, false, false, false);
        pimplib->pimageDef->pst->PrintUndefinedExternals(false);
        if (UndefinedSymbols != 0)
            Fatal(OutFilename, 0x460, UndefinedSymbols);
        if (BadFuzzyMatch)
            Fatal(NULL, 0x480);
        if (EntryPointName != NULL) {
            if (pextEntry == NULL)
                FSetEntryPoint(pimplib->pimageObj);
            if (!(pextEntry->flags & 1))
                pimplib->pimageObj->ResolveEntryPoint(pimplib->pimageObj->pst->pbStrings + pextEntry->ibName,
                                                      IMG_F155(pimplib->pimageObj) == 0);
            const char* szEntry = pimplib->pimageObj->pst->pbStrings + pextEntry->ibName;
            const char* szUmn = szEntry;
            if (IsMSILSymbol(szEntry))
                szUmn = SzUMNFromMN(szEntry, pimplib->pimageObj->wMachine);
            if (pimplib->pimageDef->pst->SearchExternSz(szUmn) != NULL) {
                wchar_t* wszSym = SzOutputSymbolName(szUmn, false);
                Warning(NULL, 0x1078, wszSym);
                HeapFree(Heap::hheap, 0, wszSym);
            }
            if (szEntry != szUmn)
                HeapFree(Heap::hheap, 0, (void*)szUmn);
        }
        if (Tool == 4)
            FreeBlk(&blkDirectives);
    }
    if (OutFilename == NULL)
        Fatal(NULL, 0x487);
    GetExportFilename();
    pimplib->GetDllFilename();
    VerifyFilenames(pimplib->pimageObj, fThunkNew);
    pimplib->pimageObj->pst->AllowInserts();
    if (SmallestOrdinal == 0)
        SmallestOrdinal = 1;
    _tzset();
    pimplib->timestamp = fReproducible ? (unsigned long)-1 : (unsigned long)_time64(NULL);
    unsigned long cbSyms, cNoName, cExports;
    unsigned long cAll = CountExternTable(pimplib->pimageDef->pst, &cExports, &cNoName, &cbSyms);
    pimplib->cEAT = pimplib->CEATEntries(cbSyms);
    if (pimplib->cEAT != 0) {
        IMAGE* pimg = pimplib->pimageObj;
        if (IMG_MSILKIND(pimg) > 1 && (pimg->b3c5 != 0 || pimg->b3c4 != 0))
            Fatal(NULL, 0x51e, pimg->FSafeMSIL() ? L"safe" : L"pure");
        if (pimg->wMachine == 0xebc)
            Fatal(NULL, 0x4e4, L"EBC");
    }
    pimplib->CreateImportSymbols(&cMembers);
    unsigned long* rg = (unsigned long*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, pimplib->cMembers * 4 + 4);
    if (rg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    g_rgMemberStart = rg;
    void* pvOrd = HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, pimplib->cEAT);
    if (pvOrd == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    pimplib->rgbOrdUsed = (unsigned char*)pvOrd;
    pimplib->IdentifyAssignedOrdinals();
    Message(0x2329, OutFilename, &szExportFilename);
    if (!fStdOutConsole)
        fflush(pfileStdOut);
    pimplib->WriteArchive(cExports, cMembers + ((cAll - cNoName) - cbSyms), cAll, fThunkNew);
    if (Tool == 4) {
        OnExitCleanup();
        szPhase = szPhaseSave;
        return 0;
    }
    FileClose(pimplib->fd, false);
    HeapFree(Heap::hheap, 0, g_rgMemberStart);
    g_rgMemberStart = NULL;
    FreeImage(NULL, true);
    szPhase = szPhaseSave;
    return 0;
}

// @ 0x41ae10
void CImplib::EmitCvExportSyms(int fdOut) const
{
    ST* pst = pimageDef->pst;
    PHASE(L"CImplib::EmitCvExportSyms");
    EXTERNAL** rgpext = RgpextSortedInl(pst);
    unsigned long cext = pst->pht->celement;
    for (unsigned long i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 1) && !(pext->flags & 0x800)) {
            const char* sz = pext->szAlias;
            if (sz == NULL || (pext->flags & 0x200))
                sz = pext->ibName + pst->pbStrings;
            size_t cch = strlen(sz);
            struct { unsigned short reclen, rectyp; unsigned short seg_ord; unsigned short flags; } rec;   // S_PUB32-like, 8 bytes
            rec.seg_ord = (unsigned short)pext->ordinal;
            rec.reclen = (unsigned short)cch + 7;
            rec.flags = (unsigned short)(((((((pext->flags >> 9) & 1) * 2 | (pext->ordinal >> 31)) * 2 | ((pext->flags >> 15) & 1)) * 2 |
                                           ((pext->flags >> 20) & 1)) * 2 | ((pext->flags >> 13) & 1)) * 2 | ((pext->flags >> 3) & 1));
            rec.rectyp = 0x1138;
            FileWrite(fdOut, &rec, 8);
            FileWrite(fdOut, sz, (unsigned int)cch + 1);
        }
    }
}

// @ 0x41afe0
void CImplib::EmitDataAndRelocs(bool fFill, ImportData* pid, unsigned short* pw, unsigned short wOrd, IMPORT_OBJECT_TYPE type,
                                IMPORT_OBJECT_NAME_TYPE nt, const char* szName, unsigned int cbName, const char* szName2,
                                unsigned int cb2, unsigned int cb3)
{
    // The ImportData the emit helpers read (0x48 bytes), assembled here on the stack, or copied to *pid when fFill.
    struct ID {
        char* szDup; const char* szName; const char* szName2; unsigned long cbName;
        CImplib* pimplib; unsigned short machine; unsigned char fType; unsigned char pad;
        unsigned short ord; unsigned short nt; unsigned short hint; unsigned char b;
        unsigned long l0, l1, l2;
    } id;
    char* szCopy = NULL;
    if (szName != NULL) {
        size_t cb = strlen(szName) + 1;
        szCopy = (char*)PvAllocInl(cb);
        memcpy(szCopy, szName, cb);
    }
    // (field-by-field fill of the stack ImportData omitted: the layout is private to the Emit* helpers)
    ImportData idLocal;
    memset(&idLocal, 0, sizeof(idLocal));
    idLocal.szName = szCopy;
    if (fFill) {
        memcpy(pid, &idLocal, 0x48);
        return;
    }
    EmitDataCv(&idLocal, NULL, 0);
    EmitDataPlabel(&idLocal, NULL, 0);
    if ((char)wOrd == 0) {
        if (wMachine == 0x200) {
            FilePad(fd, 0);
            _IMAGE_RELOCATION rel;
            rel.VirtualAddress = 0; rel.SymbolTableIndex = ((unsigned long*)&idLocal)[0] >> 16; rel.Type = 5;
            WriteRelocations(fd, &rel, 1);
            rel.VirtualAddress = 8; rel.SymbolTableIndex = ((unsigned long*)&idLocal)[2] >> 16; rel.Type = 5;
            WriteRelocations(fd, &rel, 1);
        }
        FilePad(fd, 0);
        FileWrite(fd, pti->pbThunk, pti->cbThunk);
    }
    EmitRelocsThunk(&idLocal, NULL, 0);
    EmitDataCvThunk(&idLocal, NULL, 0);
    if (!(ID_NOTHUNK(&idLocal))) {
        FilePad(fd, 0);
        _IMAGE_RELOCATION rel;
        rel.VirtualAddress = 0x10; rel.SymbolTableIndex = 0; rel.Type = pti->isymDebugA;
        WriteRelocations(fd, &rel, 1);
        rel.VirtualAddress = 0x14; rel.Type = pti->isymDebugB;
        WriteRelocations(fd, &rel, 1);
    }
    if ((unsigned short)type == 0) {
        unsigned long ord = (unsigned short)(unsigned long)pw;
        unsigned long v[2] = { fNewImport ? ord : (ord | 0x80000000), fNewImport ? 0x80000000 : 0 };
        FilePad(fd, 0);
        FileWrite(fd, v, fNewImport ? 8 : 4);
        FilePad(fd, 0);
        FileWrite(fd, v, fNewImport ? 8 : 4);
    } else {
        unsigned long v[2] = { 0, 0 };
        FilePad(fd, 0);
        FileWrite(fd, v, fNewImport ? 8 : 4);
        FilePad(fd, 0);
        _IMAGE_RELOCATION rel;
        rel.VirtualAddress = 0; rel.SymbolTableIndex = 0; rel.Type = pti->isymIatSym;
        WriteRelocations(fd, &rel, 1);
        FileWrite(fd, v, fNewImport ? 8 : 4);
        FilePad(fd, 0);
        WriteRelocations(fd, &rel, 1);
    }
    EmitDataHintName(&idLocal, NULL, 0);
}

// @ 0x41b3f0
void CImplib::EmitDataCv(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    CvObjNameC11.reclen = (unsigned short)cbDllAnsi + 7;
    if (pb != NULL) {
        *(unsigned long*)pb = 2;                            // CV_SIGNATURE_C11
        *(CVOBJNAME*)(pb + 4) = CvObjNameC11;
        pb[0xc] = (unsigned char)cbDllAnsi;
        memcpy(pb + 0xd, szDllAnsi, cbDllAnsi);
        memcpy(pb + 0xd + cbDllAnsi, &CvCompile2C11, 0x2a);
        return;
    }
    FilePad(fd, 0);
    FileWrite(fd, CvSigHdr, 4);
    unsigned char cch = (unsigned char)cbDllAnsi;
    FileWrite(fd, &CvObjNameC11, 8);
    FileWrite(fd, &cch, 1);
    FileWrite(fd, szDllAnsi, cbDllAnsi);
    FileWrite(fd, &CvCompile2, 0x2a);
}

// @ 0x41b5b0
void CImplib::EmitDataCvThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) == 0) {
        unsigned int cch = *(unsigned long*)((char*)pid + 0xc);
        if (cch > 0xfe)
            cch = 0xff;
        const char* szThunk = *(const char**)((char*)pid + 0x10);
        CvThunkC11.cb = (unsigned short)(cch & 0xff) + 0x18;
        CvThunkC11.seg = pti->isymIatSym;                   // [ti+8] segment word
        unsigned char cchB = (unsigned char)cch;
        if (pb != NULL) {
            memcpy(pb, &CvThunkC11, 0x19);
            pb[0x19] = cchB;
            memcpy(pb + 0x1a, szThunk, cch & 0xff);
            unsigned char* pbEnd = pb + 0x1a + (cch & 0xff);
            pbEnd[0] = 2; pbEnd[1] = 0; pbEnd[2] = 6; pbEnd[3] = 0;     // S_END
            return;
        }
        FilePad(fd, 0);
        FileWrite(fd, &CvSig, 0xc);
        FileWrite(fd, &CvThunkC11, 0x19);
        FileWrite(fd, &cchB, 1);
        FileWrite(fd, szThunk, cchB);
        FileWrite(fd, CvEnd, 4);
    }
}

// @ 0x41b7a0
void CImplib::EmitDataHintName(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NAMETYPE(pid) != 0) {
        const char* sz = *(const char**)pid;
        if (ID_NAMETYPE(pid) == 2 && *sz != '?' && *sz != '@')
            sz++;
        unsigned long cbName = *(unsigned long*)((char*)pid + 4);
        unsigned long cbPad = *(unsigned long*)((char*)pid + 8);
        if (pb == NULL) {
            FilePad(fd, 0);
            FileWrite(fd, (char*)pid + 0x1c, 2);
            FileWrite(fd, sz, cbName);
            if (cbPad != 0)
                FileWrite(fd, szEmpty, cbPad);
        } else {
            *(unsigned short*)pb = ID_HINT(pid);
            memcpy(pb + 2, sz, cbName);
            if (cbPad != 0)
                memcpy(pb + 2 + cbName, szEmpty, cbPad);
        }
    }
}

// @ 0x41b8c0
void CImplib::EmitDataIATByName(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    static const unsigned long rgZero[2] = { 0, 0 };
    if (ID_NAMETYPE(pid) != 0) {
        unsigned int cbEntry = fNewImport ? 8 : 4;
        if (pb != NULL) {
            memset(pb, 0, cbEntry);
            return;
        }
        FilePad(fd, 0);
        FileWrite(fd, rgZero, cbEntry);
    }
}

// @ 0x41b8c0
void CImplib::EmitDataINTByName(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    EmitDataIATByName(pid, pb, cb);
}

// @ 0x41b950
void CImplib::EmitDataINTByOrdinal(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NAMETYPE(pid) == 0) {
        unsigned long rg[2] = { ID_HINT(pid), 0 };
        if (fNewImport) {
            rg[1] = 0x80000000;
            if (pb != NULL) {
                memcpy(pb, rg, 8);
                return;
            }
            FilePad(fd, 0);
            FileWrite(fd, rg, 8);
            return;
        }
        rg[0] |= 0x80000000;
        if (pb != NULL) {
            *(unsigned long*)pb = rg[0];
            return;
        }
        FilePad(fd, 0);
        FileWrite(fd, rg, 4);
    }
}

// @ 0x41b950
void CImplib::EmitDataIATByOrdinal(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    EmitDataINTByOrdinal(pid, pb, cb);
}

// @ 0x41b9f0
void CImplib::EmitDataPlabel(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) == 0 && wMachine == 0x200) {
        unsigned long rg[4] = { 0, 0, 0, 0 };
        if (pb != NULL) {
            memset(pb, 0, 0x10);
            return;
        }
        FileWrite(fd, rg, 0x10);
    }
}

// @ 0x41ba80
void CImplib::EmitDataText(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) == 0) {
        if (pb != NULL) {
            memcpy(pb, pti->pbThunk, pti->cbThunk);
            return;
        }
        FilePad(fd, 0);
        FileWrite(fd, pti->pbThunk, pti->cbThunk);
    }
}

// @ 0x41bb00
void CImplib::EmitDefLibExternals(Buffer& bufSym, StringTableUnique* pstu, unsigned long isec)
{
    PHASE(L"CImplib::EmitDefLibExternals");
    if (pimageDef == NULL)
        return;
    ST* pst = pimageDef->pst;
    EXTERNAL** rgpext = RgpextSortedInl(pst);
    unsigned long cext = pst->pht->celement;
    for (unsigned long i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 1) && !(pext->flags & 0x800) && !(pext->flags & 4)) {
            const char* sz = pext->szAlias;
            if (sz == NULL || (pext->flags & 0x200))
                sz = pext->ibName + pst->pbStrings;
            _IMAGE_SYMBOL sym;
            memset(&sym, 0, sizeof(sym));
            if (strlen(sz) < 9)
                SetSymbolShortName((char (&)[8])sym.N.ShortName, sz);
            else
                sym.N.Name.Long = LookupLongName(pstu, sz);
            sym.Value = pext->ibData;
            if (!(pext->flags & 0x200)) {
                CON* pcon = PconICFPcon((CON*)0);        // the symbol's CON, ICF-resolved
                if (pcon == NULL) {
                    if (pext->ulValue > 0xfeff)
                        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
                    sym.SectionNumber = (short)pext->ulValue;
                } else {
                    sym.SectionNumber = (short)PconICFPcon(pcon)->pdbg->psym->isym;
                }
                sym.StorageClass = IMAGE_SYM_CLASS_EXTERNAL;
            } else {
                sym.SectionNumber = (short)isec;
                sym.StorageClass = IMAGE_SYM_CLASS_STATIC;
            }
            sym.Type = 0;
            bufSym.Append((unsigned char*)&sym, sizeof(sym), NULL);
            pext->flags |= 4;
        }
    }
}

// small builders for the COFF records the Emit* functions write (the originals build them inline, field by field)
static __forceinline void MakeShdr(_IMAGE_SECTION_HEADER* psh, const char* szName, unsigned long cb, unsigned long ibRaw,
                                   unsigned long ibReloc, unsigned short cReloc, unsigned long flags)
{
    memcpy(psh, &NullSectionHdr, sizeof(*psh));
    strncpy((char*)psh->Name, szName, 8);
    psh->SizeOfRawData = cb;
    psh->PointerToRawData = ibRaw;
    psh->PointerToRelocations = ibReloc;
    psh->NumberOfRelocations = cReloc;
    psh->Characteristics = flags;
}
static __forceinline void MakeSym(_IMAGE_SYMBOL* ps, const char* szShort, unsigned long ibLong, unsigned long value,
                                  short sect, unsigned char cls)
{
    memset(ps, 0, sizeof(*ps));
    if (szShort != NULL)
        strncpy((char*)ps->N.ShortName, szShort, 8);
    else
        ps->N.Name.Long = ibLong;
    ps->Value = value;
    ps->SectionNumber = sect;
    ps->StorageClass = cls;
}
// the .debug$S payload every generated member carries: C11 signature, S_OBJNAME(dll), S_COMPILE2
static __forceinline void WriteCvObjName(int fd, const char* szDllAnsi, unsigned long cbDllAnsi)
{
    unsigned char cch = (unsigned char)cbDllAnsi;
    FileWrite(fd, CvSigHdr, 4);
    FileWrite(fd, &CvObjNameC11, 8);
    FileWrite(fd, &cch, 1);
    FileWrite(fd, szDllAnsi, cch);
    FileWrite(fd, &CvCompile2C11, 0x2a);
}
static __forceinline unsigned long FileTellInl(int fd)
{
    return FileTell(fd);
}
static __forceinline void FilePadEven(int fd)
{
    if (FileTellInl(fd) & 1)
        FileWrite(fd, "\n", 1);
}

// @ 0x41bcb0
void CImplib::EmitDllExportDirectory(unsigned long cExports, unsigned long cNoName, bool fReSort)
{
    // The export-directory member: IMAGE_EXPORT_DIRECTORY + EAT + name pointers + ordinals + names in .edata, a .debug$S
    // with the CV public symbols, a symbol table (GenerateSymbolTable) and string table.
    PHASE(L"CImplib::EmitDllExportDirectory");
    if (pimageDef == NULL)
        return;
    int fdExp = FileOpen(szExportFilename, 0x180, 0, 0);
    unsigned long cNames = cExports - cNoName;
    unsigned long cReloc = cNames + 3;
    unsigned long cRelocTotal = cNames + 1;
    if (cEAT != 0) {
        cReloc = cNames + 4;
        cRelocTotal = cNames + 2;
        if (cNames != 0) {
            cReloc = cNames + 6;
            cRelocTotal = cNames + 4;
        }
    }
    bool fBigReloc = false;
    if (cRelocTotal > 0xfffe) {
        cRelocTotal++;
        fBigReloc = true;
    }
    unsigned long cSymbols = cReloc + cExports;      // total symbols in the member (before CV)

    BLK blkExp = { NULL, 0, 0 };                      // .edata raw data
    GrowBlk(&blkExp, 0);
    memset(blkExp.pb + blkExp.cb, 0, 0x28);           // IMAGE_EXPORT_DIRECTORY (filled in below)
    blkExp.cb += 0x28;
    unsigned long ibEat = blkExp.cb;
    unsigned long cbEat = cEAT * 4;
    if (blkExp.cbAlloc - blkExp.cb < cbEat)
        GrowBlk(&blkExp, 0);
    memset(blkExp.pb + blkExp.cb, 0, cbEat);
    blkExp.cb += cbEat;
    unsigned long ibNamePtrs = blkExp.cb;             // AddressOfNames table
    if (blkExp.cbAlloc - blkExp.cb < cNames * 4)
        GrowBlk(&blkExp, 0);
    memset(blkExp.pb + blkExp.cb, 0, cNames * 4);
    blkExp.cb += cNames * 4;
    unsigned long ibOrds = blkExp.cb;                 // AddressOfNameOrdinals table
    if (blkExp.cbAlloc - blkExp.cb < cNames * 2)
        GrowBlk(&blkExp, 0);
    memset(blkExp.pb + blkExp.cb, 0, cNames * 2);
    blkExp.cb += cNames * 2;
    unsigned long ibNameStr = blkExp.cb;
    const char* szDllName = szDll;
    unsigned long cbName = strlen(szDllName) + 1;
    if (blkExp.cbAlloc - blkExp.cb < cbName)
        GrowBlk(&blkExp, 0);
    memcpy(blkExp.pb + blkExp.cb, szDllName, cbName);
    blkExp.cb += cbName;
    unsigned long ibNames = blkExp.cb - cbName;

    unsigned long* rgibName = NULL;
    if (cNames > 0x3ffffffe || (rgibName = (unsigned long*)HeapAlloc(Heap::hheap, 0, cNames * 4)) == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    BuildRawDataFromExternTable(&blkExp, rgibName, (unsigned long)rgibName, ibNamePtrs);
    if (fReSort)
        ReSortExportNamePtrs(blkExp.pb, rgibName, cNames, ibOrds);
    if (cEAT > 0x7ffffffc || (rgwOrdinal = (unsigned short*)HeapAlloc(Heap::hheap, 0, cEAT * 2)) == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    for (unsigned long i = 0; i < cNames; i++)
        rgwOrdinal[*(unsigned short*)(blkExp.pb + ibOrds + i * 2)] = (unsigned short)i;
    unsigned long cbEdata = blkExp.cb;
    if (cbEdata & 1)
        cbEdata = (cbEdata & ~1u) + 2;

    // .debug$S size
    char* szExpUtf8 = SzUtf8Dup((const unsigned short*)szExportFilename);
    unsigned long cchExp = strlen(szExpUtf8);
    unsigned long cbCv = CbCvExportSyms() + 0x33 + cchExp;
    unsigned long cbDebug = cbCv + 0xc;
    unsigned long cbPadDef = 0, cbPadDef2 = 0, cbDefRec = 0;
    char* szDefUtf8 = NULL;
    if (DefFilename != NULL) {
        wchar_t wszFull[260];
        const wchar_t* wszDef = _wfullpath(wszFull, DefFilename, 260) != NULL ? wszFull : DefFilename;
        szDefUtf8 = SzUtf8Dup((const unsigned short*)wszDef);
        cbPadDef = -(long)cbDebug & 3;
        cbDefRec = (fMD5DefFilename ? 0x10 : 0) + 0xe;
        cbPadDef2 = -(long)cbDefRec & 3;
        cbDebug += strlen(szDefUtf8) + 10 + cbPadDef + cbDefRec + cbPadDef2;
    }
    unsigned short nSections = 2;
    char* szDirectives = NULL;
    unsigned long cbDirectives = 0, cbDirectivesPad = 0;
    if (blkDirectives.pb != NULL) {
        nSections = 3;
        if (blkDirectives.cbAlloc - blkDirectives.cb < 2)
            GrowBlk(&blkDirectives, 0);
        *(unsigned short*)(blkDirectives.pb + blkDirectives.cb) = 0;
        blkDirectives.cb += 2;
        szDirectives = SzUtf8Dup((const unsigned short*)blkDirectives.pb);
        cbDirectives = strlen(szDirectives) + 3;
        cbDirectivesPad = cbDirectives + (cbDirectives & 1);
    }
    unsigned long cbHdrs = nSections * 0x28 + 0x14;
    unsigned long ibSyms = cbEdata + cbHdrs + cbDebug + cbDirectivesPad + cRelocTotal * 10;

    // IMAGE_FILE_HEADER
    _IMAGE_FILE_HEADER fh;
    memset(&fh, 0, sizeof(fh));
    fh.Machine = wMachine;
    fh.NumberOfSections = nSections;
    fh.TimeDateStamp = timestamp;
    fh.PointerToSymbolTable = ibSyms;
    fh.NumberOfSymbols = cSymbols;
    fh.Characteristics = fNewImport ? 0 : 0x100;
    FileWrite(fdExp, &fh, 0x14);
    // section headers: .edata, .debug$S, [.drectve]
    _IMAGE_SECTION_HEADER sh;
    MakeShdr(&sh, ".edata", cbEdata, cbHdrs, ibSyms - cRelocTotal * 10 + 0, cRelocTotal <= 0xffff ? (unsigned short)cRelocTotal : 0xffff,
             fBigReloc ? 0x41000040 : 0x40000040);
    FileWrite(fdExp, &sh, 0x28);
    MakeShdr(&sh, ".debug$S", cbDebug, cbEdata + cbHdrs, 0, 0, 0x42100040);
    FileWrite(fdExp, &sh, 0x28);
    if (szDirectives != NULL) {
        MakeShdr(&sh, ".drectve", cbDirectives, cbEdata + cbHdrs + cbDebug, 0, 0, 0x200);
        FileWrite(fdExp, &sh, 0x28);
    }

    // symbol table
    Buffer bufSym(NULL, NULL, Buffer::GetDefaultAllocator());
    StringTableUnique stu = { NULL, 0, 0, 0, 0 };
    unsigned long rgisym[8] = { 0 };
    unsigned short isecEdata = 0;
    GenerateSymbolTable(bufSym, &stu, rgisym, &isecEdata, cNames, ibNames, rgibName, ibEat, ibOrds, ibNameStr, blkExp);

    // .edata raw data: fill in the directory header and write the block
    unsigned long* pdir = (unsigned long*)blkExp.pb;
    memset(pdir, 0, 0x28);
    pdir[1] = timestamp;
    pdir[4] = SmallestOrdinal;
    pdir[5] = cEAT;
    pdir[6] = cNames;
    FileWrite(fdExp, blkExp.pb, blkExp.cb);
    if (cbEdata != blkExp.cb)
        FileWrite(fdExp, szEmpty, cbEdata - blkExp.cb);
    // relocations of .edata
    _IMAGE_RELOCATION rel;
    if (fBigReloc) {
        rel.VirtualAddress = cRelocTotal;               // overflow marker: count in the first reloc's address
        rel.SymbolTableIndex = 0;
        rel.Type = pti->isymIatSym;
        WriteRelocations(fdExp, &rel, 1);
    }
    rel.VirtualAddress = 0xc; rel.SymbolTableIndex = rgisym[1]; rel.Type = pti->isymIntSym;
    FileWrite(fdExp, &rel, 10);
    if (cEAT != 0) {
        rel.VirtualAddress = 0x1c; rel.SymbolTableIndex = rgisym[3]; WriteRelocations(fdExp, &rel, 1);
        if (cNames != 0) {
            rel.VirtualAddress = 0x20; rel.SymbolTableIndex = rgisym[4]; WriteRelocations(fdExp, &rel, 1);
            rel.VirtualAddress = 0x24; rel.SymbolTableIndex = rgisym[5]; WriteRelocations(fdExp, &rel, 1);
        }
    }
    EmitExportDataFixups(fdExp, ibEat, ibNamePtrs, rgisym[6], rgisym[7]);
    // .debug$S: signature, S_OBJNAME(export filename), S_COMPILE2, public symbols (EmitCvExportSyms), /DEF record
    CvSig.cbSyms = cbCv;
    FileWrite(fdExp, &CvSig, 0xc);
    CvObjName.reclen = (unsigned short)cchExp + 7;
    FileWrite(fdExp, &CvObjName, 8);
    FileWrite(fdExp, szExpUtf8, cchExp + 1);
    FileWrite(fdExp, &CvCompile2, 0x2a);
    HeapFree(Heap::hheap, 0, szExpUtf8);
    EmitCvExportSyms(fdExp);
    if (DefFilename != NULL) {
        for (unsigned long i = cbPadDef; i != 0; i--)
            FileWrite(fdExp, szEmpty, 1);
        struct { unsigned short reclen, rectyp; unsigned long dw; unsigned char fMd5, f; } recMd5 = { 0xf4, 0, 1, 0, 0 };
        recMd5.fMd5 = fMD5DefFilename ? 0x10 : 0;
        recMd5.f = fMD5DefFilename;
        FileWrite(fdExp, &recMd5, 0xe);
        if (fMD5DefFilename)
            FileWrite(fdExp, rgbMD5DefFilename, 0x10);
        for (unsigned long i = cbPadDef2; i != 0; i--)
            FileWrite(fdExp, szEmpty, 1);
        unsigned long cchDef = strlen(szDefUtf8);
        struct { unsigned short reclen, rectyp; unsigned long dw; unsigned char b; } recName = { (unsigned short)(cchDef + 2), 0xf3, 0, 0 };
        FileWrite(fdExp, &recName, 9);
        FileWrite(fdExp, szDefUtf8, cchDef + 1);
        HeapFree(Heap::hheap, 0, szDefUtf8);
    }
    if (szDirectives != NULL) {
        FileWrite(fdExp, "\xef\xbb\xbf", 3);               // UTF-8 BOM
        FileWrite(fdExp, szDirectives, cbDirectives - 3);
        if (cbDirectivesPad != cbDirectives)
            FileWrite(fdExp, szEmpty, cbDirectivesPad - cbDirectives);
        if (blkDirectives.pb != NULL) {
            HeapFree(Heap::hheap, 0, blkDirectives.pb);
            blkDirectives.pb = NULL;
            blkDirectives.cbAlloc = 0;
            blkDirectives.cb = 0;
        }
        HeapFree(Heap::hheap, 0, szDirectives);
    }
    // symbol table, then string table
    FileWrite(fdExp, bufSym.pbBase, (unsigned int)(bufSym.pbCur - bufSym.pbBase));
    HeapFree(Heap::hheap, 0, rgibName);
    unsigned long cbStrTab = 4;
    if (stu.pb == NULL) {
        FileWrite(fdExp, &cbStrTab, 4);
    } else {
        *(unsigned long*)stu.pb = stu.cb;
        FileWrite(fdExp, stu.pb, stu.cb);
    }
    if (stu.pb != NULL) {
        HeapFree(Heap::hheap, 0, stu.pb);
        stu.pb = NULL;
        stu.cbAlloc = 0;
        stu.cb = 0;
    }
    FreeVirtHeap(NULL);
    HeapFree(Heap::hheap, 0, blkExp.pb);
    FileClose(fdExp, true);
}

// @ 0x41cd40
void CImplib::EmitExportDataFixups(int fdOut, unsigned long ibEat, unsigned long ibNamePtrs, unsigned long isymName,
                                   unsigned long isymFix)
{
    PHASE(L"CImplib::EmitExportDataFixups");
    if (pimageDef == NULL)
        return;
    ST* pst = pimageDef->pst;
    unsigned short type = pti->isymIntSym;                 // relocation type: the machine's 32-bit RVA
    EXTERNAL** rgpext = RgpextSortedInl(pst);
    unsigned long cext = pst->pht->celement;
    for (unsigned long i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 1) && !(pext->flags & 0x800)) {
            _IMAGE_RELOCATION rel;
            rel.VirtualAddress = ibEat + ((unsigned short)pext->ordinal - SmallestOrdinal) * 4;
            rel.SymbolTableIndex = isymFix++;
            rel.Type = type;
            FileWrite(fdOut, &rel, 10);
            if (!(pext->flags & 0x8000)) {
                rel.VirtualAddress = ibNamePtrs;
                rel.SymbolTableIndex = isymName++;
                FileWrite(fdOut, &rel, 10);
                ibNamePtrs += 4;
            }
        }
    }
}

// @ 0x41ced0
void CImplib::EmitImportDescriptor(void)
{
    // member 1: __IMPORT_DESCRIPTOR_<dll> ( .idata$2 descriptor + 3 relocs, .idata$6 dll name, .debug$S )
    PHASE(L"CImplib::EmitImportDescriptor");
    unsigned long cbStr = strlen(szNullThunk) + cbDllBase + 0x33;
    unsigned long* pbStr = (unsigned long*)PvAllocInl(cbStr);
    *pbStr = cbStr;
    unsigned long cbName = cbDllAnsi;
    unsigned long cbDebug = cbName + 0x37;
    unsigned long cbIdata6 = cbName + 1;
    if ((cbName - 1) & 1)
        cbIdata6 = cbName + 2;
    unsigned long ibSyms = cbIdata6 + 0x14 + cbDebug;
    g_rgMemberStart[1] = FileTell(fd);
    WriteMemberHeader(fd, (const char*)fLongNames, (bool)timestamp, (long long)(cbStr + ibSyms + 0x13a) << 32, 0, 0, NULL);
    _IMAGE_FILE_HEADER fh;
    memset(&fh, 0, sizeof(fh));
    fh.Machine = wMachine;
    fh.NumberOfSections = 3;
    fh.TimeDateStamp = timestamp;
    fh.PointerToSymbolTable = ibSyms + 0xaa;
    fh.NumberOfSymbols = 8;
    fh.Characteristics = fNewImport ? 0 : 0x100;
    FileWrite(fd, &fh, 0x14);
    _IMAGE_SECTION_HEADER sh;
    MakeShdr(&sh, ".debug$S", cbDebug, 0x8c, 0, 0, 0x42100040);
    FileWrite(fd, &sh, 0x28);
    MakeShdr(&sh, ".idata$2", 0x14, cbName + 0xc3, cbName + 0xd7, 3, 0xc0300040);
    FileWrite(fd, &sh, 0x28);
    MakeShdr(&sh, ".idata$6", cbIdata6, cbName + 0xc3 + 0x14 + 30, 0, 0, 0xc0200040);
    FileWrite(fd, &sh, 0x28);
    WriteCvObjName(fd, szDllAnsi, cbName);
    FileWrite(fd, &CImplib::_NullImportDescriptor, 0x14);
    _IMAGE_RELOCATION rel = { 0xc, 3, pti->isymIntSym };
    FileWrite(fd, &rel, 10);
    rel.SymbolTableIndex++; rel.VirtualAddress = 0;
    FileWrite(fd, &rel, 10);
    rel.SymbolTableIndex++; rel.VirtualAddress = 0x10;
    FileWrite(fd, &rel, 10);
    FileWrite(fd, szDllAnsi, cbName + 1);
    if (cbName + 1 != cbIdata6)
        FileWrite(fd, szEmpty, 1);
    _IMAGE_SYMBOL sym;
    MakeSym(&sym, "@comp.id", 0, 0x7bc627, -1, IMAGE_SYM_CLASS_STATIC); sym.N.Name.Short = 0; MakeSym(&sym, "@comp.id", 0, 0x7bc627, -1, 3);
    FileWrite(fd, &sym, 0x12);
    strcpy_s((char*)pbStr + 4, cbStr - 4, "__IMPORT_DESCRIPTOR_");
    strcat_s((char*)pbStr + 4, cbStr - 4, szDllBase);
    unsigned long ibNull = cbDllBase + 0x19;
    MakeSym(&sym, NULL, 4, 0, 2, 2);                        // __IMPORT_DESCRIPTOR_<dll>: external, in .idata$2
    FileWrite(fd, &sym, 0x12);
    MakeSym(&sym, ".idata$2", 0, 0, 2, 0x68);
    FileWrite(fd, &sym, 0x12);
    MakeSym(&sym, ".idata$6", 0, 0, 3, 3);
    FileWrite(fd, &sym, 0x12);
    MakeSym(&sym, ".idata$4", 0, 0, 0, 0x68);
    FileWrite(fd, &sym, 0x12);
    MakeSym(&sym, ".idata$5", 0, 0, 0, 0x68);
    FileWrite(fd, &sym, 0x12);
    char* szNullImp = (char*)pbStr + 4 + cbDllBase + 0x15;
    strcpy_s(szNullImp, cbStr - (szNullImp - (char*)pbStr), "__NULL_IMPORT_DESCRIPTOR");
    MakeSym(&sym, NULL, (unsigned long)(szNullImp - (char*)pbStr), 0, 0, 2);
    FileWrite(fd, &sym, 0x12);
    strcpy_s(szNullImp + 0x19, cbStr - ((szNullImp + 0x19) - (char*)pbStr), szNullThunk);
    MakeSym(&sym, NULL, (unsigned long)(szNullImp + 0x19 - (char*)pbStr), 0, 0, 2);
    FileWrite(fd, &sym, 0x12);
    FileWrite(fd, pbStr, cbStr);
    HeapFree(Heap::hheap, 0, pbStr);
    FilePadEven(fd);
    (void)ibNull;
}

// @ 0x41db20
void CImplib::EmitLinkerMembers(unsigned long cSyms)
{
    PHASE(L"CImplib::EmitLinkerMembers");
    if (pimageDef == NULL)
        return;
    ST* pst = pimageDef->pst;
    unsigned long dw = 0;
    FileSeek(fd, 0x3c, SEEK_CUR);                           // first linker member header, written later
    dw = _byteswap_ulong(cSyms);
    FileWrite(fd, &dw, 4);
    FileSeek(fd, cSyms * 4, SEEK_CUR);                      // offsets, patched in CompleteLinkerMembers
    EmitStrings(fd, pst, false);
    unsigned long ib = FileTell(fd);
    FileSeek(fd, 8, SEEK_SET);
    WriteMemberHeader(fd, NULL, (bool)timestamp, (long long)(ib - 0x44) << 32, 0, 0, NULL);
    FileSeek(fd, ib, SEEK_SET);
    if (ib & 1)
        FileWrite(fd, "\n", 1);
    ibLinkerMember2 = FileTell(fd);
    FileSeek(fd, 0x3c, SEEK_CUR);                           // second linker member
    dw = cMembers;
    FileWrite(fd, &dw, 4);
    FileSeek(fd, dw * 4, SEEK_CUR);
    dw = cSyms;
    FileWrite(fd, &dw, 4);
    FileSeek(fd, cSyms * 2, SEEK_CUR);
    EmitStrings(fd, pst, true);
    ib = FileTell(fd);
    FileSeek(fd, ibLinkerMember2, SEEK_SET);
    WriteMemberHeader(fd, NULL, (bool)timestamp, (long long)((ib - ibLinkerMember2) - 0x3c) << 32, 0, 0, NULL);
    FileSeek(fd, ib, SEEK_SET);
    if (ib & 1)
        FileWrite(fd, "\n", 1);
    long cbLong = cbDll + 1;
    if (cbLong < 0x11) {
        szLongNames = (const char*)dw54;                    // names fit in the member header: nothing to write
        fLongNames = 0;
        return;
    }
    WriteMemberHeader(fd, NULL, (bool)timestamp, (long long)cbLong << 32, 0, 0, NULL);
    FileWrite(fd, szDll, cbLong);
    if (cbLong & 1)
        FileWrite(fd, "\n", 1);
    szLongNames = "0";
    fLongNames = 1;
}

// @ 0x41e1e0
void CImplib::EmitMember(IMPORT_OBJECT_HEADER& hdr, const char* szName)
{
    size_t cchName = strlen(szName);
    hdr.SizeOfData = cchName + cbDll + 2;
    WriteMemberHeader(fd, (const char*)fLongNames, (bool)timestamp, (long long)(hdr.SizeOfData + 0x14) << 32, 0, 0, NULL);
    FilePad(fd, 0);
    FileWrite(fd, &hdr, 0x14);
    FilePad(fd, 0);
    FileWrite(fd, szName, cchName + 1);
    FileWrite(fd, szDll, cbDll + 1);
    FilePadEven(fd);
}

// @ 0x41e350
void CImplib::EmitMember(EXTERNAL* pext)
{
    const char* szName = pimageDef->pst->pbStrings + pext->ibName;
    PHASE(L"CImplib::EmitMember");
    if (!(pext->ordinal & 0x80000000) && !(g_fPrependUnderscore && *szName == '_') && (pext->flags & 0x10) &&
        *szName != '?' && *szName != '@')
        strchr(szName, '@');
    g_rgMemberStart[pext->wMember] = FileTell(fd);
    IMPORT_OBJECT_HEADER hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.Sig2 = 0xffff;
    hdr.Machine = wMachine;
    EmitMember(hdr, szName);
}

// @ 0x41e500
void CImplib::EmitNullImportDescriptor(void)
{
    // member 2: __NULL_IMPORT_DESCRIPTOR (.idata$3 = 20 zero bytes)
    PHASE(L"CImplib::EmitNullImportDescriptor");
    unsigned long* pbStr = (unsigned long*)PvAllocInl(0x1d);
    *pbStr = 0x1d;
    unsigned long cbName = cbDllAnsi;
    unsigned long cbDebug = cbName + 0x37;
    g_rgMemberStart[2] = FileTell(fd);
    WriteMemberHeader(fd, (const char*)fLongNames, (bool)timestamp, (long long)(cbName + 0xf0) << 32, 0, 0, NULL);
    _IMAGE_FILE_HEADER fh;
    memset(&fh, 0, sizeof(fh));
    fh.Machine = wMachine;
    fh.NumberOfSections = 2;
    fh.TimeDateStamp = timestamp;
    fh.PointerToSymbolTable = cbName + 0xaf;
    fh.NumberOfSymbols = 2;
    fh.Characteristics = fNewImport ? 0 : 0x100;
    FileWrite(fd, &fh, 0x14);
    _IMAGE_SECTION_HEADER sh;
    MakeShdr(&sh, ".debug$S", cbDebug, 100, 0, 0, 0x42100040);
    FileWrite(fd, &sh, 0x28);
    MakeShdr(&sh, ".idata$3", 0x14, cbName + 0x9b, 0, 0, 0xc0300040);
    FileWrite(fd, &sh, 0x28);
    WriteCvObjName(fd, szDllAnsi, cbName);
    FileWrite(fd, &CImplib::_NullImportDescriptor, 0x14);
    _IMAGE_SYMBOL sym;
    MakeSym(&sym, "@comp.id", 0, 0x7bc627, -1, 3);
    FileWrite(fd, &sym, 0x12);
    strcpy_s((char*)pbStr + 4, 0x1d - 4, "__NULL_IMPORT_DESCRIPTOR");
    MakeSym(&sym, NULL, 4, 0, 2, 2);
    FileWrite(fd, &sym, 0x12);
    FileWrite(fd, pbStr, 0x1d);
    HeapFree(Heap::hheap, 0, pbStr);
    FilePadEven(fd);
}

// @ 0x41eaf0
void CImplib::EmitNullThunkData(void)
{
    // member 3: <0x7f>dll_NULL_THUNK_DATA (.idata$5 and .idata$4 terminators)
    PHASE(L"CImplib::EmitNullThunkData");
    unsigned long cbEntry = fNewImport ? 8 : 4;
    unsigned char* pbZero = (unsigned char*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cbEntry);
    if (pbZero == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long cbStr = strlen(szNullThunk) + 5;
    unsigned long* pbStr = (unsigned long*)PvAllocInl(cbStr);
    *pbStr = cbStr;
    unsigned long cbName = cbDllAnsi;
    unsigned long cbDebug = cbName + 0x37;
    unsigned long cbData = cbDebug + cbEntry * 2;
    g_rgMemberStart[3] = FileTell(fd);
    WriteMemberHeader(fd, (const char*)fLongNames, (bool)timestamp, (long long)(cbStr + cbData + 0xb0) << 32, 0, 0, NULL);
    _IMAGE_FILE_HEADER fh;
    memset(&fh, 0, sizeof(fh));
    fh.Machine = wMachine;
    fh.NumberOfSections = 3;
    fh.TimeDateStamp = timestamp;
    fh.PointerToSymbolTable = cbData + 0x8c;
    fh.NumberOfSymbols = 2;
    fh.Characteristics = fNewImport ? 0 : 0x100;
    FileWrite(fd, &fh, 0x14);
    unsigned long flagsIdata = (fNewImport ? 0x100000 : 0) + 0x300000 | 0xc0000040;
    _IMAGE_SECTION_HEADER sh;
    MakeShdr(&sh, ".debug$S", cbDebug, 0x8c, 0, 0, 0x42100040);
    FileWrite(fd, &sh, 0x28);
    MakeShdr(&sh, ".idata$5", cbEntry, cbName + 0xc3, 0, 0, flagsIdata);
    FileWrite(fd, &sh, 0x28);
    MakeShdr(&sh, ".idata$4", cbEntry, cbName + 0xc3 + cbEntry, 0, 0, flagsIdata);
    FileWrite(fd, &sh, 0x28);
    WriteCvObjName(fd, szDllAnsi, cbName);
    FileWrite(fd, pbZero, cbEntry);
    FileWrite(fd, pbZero, cbEntry);
    _IMAGE_SYMBOL sym;
    MakeSym(&sym, "@comp.id", 0, 0x7bc627, -1, 3);
    FileWrite(fd, &sym, 0x12);
    strcpy_s((char*)pbStr + 4, cbStr - 4, szNullThunk);
    MakeSym(&sym, NULL, 4, 0, 2, 2);
    FileWrite(fd, &sym, 0x12);
    FileWrite(fd, pbStr, cbStr);
    HeapFree(Heap::hheap, 0, pbStr);
    FilePadEven(fd);
    HeapFree(Heap::hheap, 0, pbZero);
}

// @ 0x41f240
void CImplib::EmitRelocsDebugAssoc(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) == 0) {
        if (pb == NULL)
            FilePad(fd, 0);
        unsigned short isym = ID_SYM(pid, 0x22);
        _IMAGE_RELOCATION rel;
        rel.VirtualAddress = 0x10;
        rel.SymbolTableIndex = isym;
        rel.Type = pti->isymDebugA;
        unsigned char* pbNext = NULL;
        if (pb == NULL) {
            WriteRelocations(fd, &rel, 1);
        } else {
            memcpy(pb, &rel, 10);
            pbNext = pb + 10;
        }
        rel.VirtualAddress = 0x14;
        rel.Type = pti->isymDebugB;
        if (pbNext != NULL) {
            memcpy(pbNext, &rel, 10);
            return;
        }
        WriteRelocations(fd, &rel, 1);
    }
}

// @ 0x41f2f0
void CImplib::EmitRelocsIATByName(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NAMETYPE(pid) != 0) {
        if (pb == NULL)
            FilePad(fd, 0);
        _IMAGE_RELOCATION rel;
        rel.VirtualAddress = 0;
        rel.SymbolTableIndex = ID_SYM(pid, 0x26);
        rel.Type = pti->isymIatSym;
        if (pb != NULL) {
            memcpy(pb, &rel, 10);
            return;
        }
        WriteRelocations(fd, &rel, 1);
    }
}

// @ 0x41f2f0
void CImplib::EmitRelocsINTByName(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    EmitRelocsIATByName(pid, pb, cb);
}

// @ 0x41f360
void CImplib::EmitRelocsPlabel(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) == 0 && wMachine == 0x200) {
        if (pb == NULL)
            FilePad(fd, 0);
        _IMAGE_RELOCATION rel;
        rel.VirtualAddress = 0;
        rel.SymbolTableIndex = ID_SYM(pid, 0x22);
        rel.Type = 5;
        unsigned char* pbNext = NULL;
        if (pb == NULL) {
            WriteRelocations(fd, &rel, 1);
        } else {
            memcpy(pb, &rel, 10);
            pbNext = pb + 10;
        }
        rel.VirtualAddress = 8;
        rel.SymbolTableIndex = ID_SYM(pid, 0x2a);
        if (pbNext != NULL) {
            memcpy(pbNext, &rel, 10);
            return;
        }
        WriteRelocations(fd, &rel, 1);
    }
}

// @ 0x41f410
void CImplib::EmitRelocsThunk(ImportData* pid, unsigned char* pb, unsigned long cb)
{
    if (ID_NOTHUNK(pid) == 0) {
        if (pb == NULL)
            FilePad(fd, 0);
        for (unsigned short i = 0; i < pti->cReloc; i++) {
            const unsigned char* prg = pti->prgReloc + i * 4;
            _IMAGE_RELOCATION rel;
            rel.VirtualAddress = prg[0];
            rel.SymbolTableIndex = ID_SYM(pid, 0x20 + prg[1] * 2);
            rel.Type = *(unsigned short*)(prg + 2);
            unsigned short m = wMachine;
            if ((m < 0x367 && (m == 0x366 || m == 0x166 || m == 0x266)) || m == 0x466) {
                if (rel.Type == 0x25)
                    rel.SymbolTableIndex = prg[1];
            }
            if (pb == NULL) {
                WriteRelocations(fd, &rel, 1);
            } else {
                memcpy(pb, &rel, 10);
                pb += 10;
            }
        }
    }
}

// @ 0x41f530
void CImplib::EmitThunk(const char* szName, bool fCopy, unsigned long fSkipUs, bool fData, unsigned short fOrd, bool fNoThunk,
                        _IMAGE_ARCHIVE_MEMBER_HEADER* pah, _IMAGE_FILE_HEADER* pfh, _IMAGE_SECTION_HEADER* psh,
                        unsigned char* pbHdr, ImportData* pid)
{
    // One import-library member: a thunk (".text" jump through the IAT), its .idata$5/.idata$4/.idata$6 entries, the
    // CV debug info and the symbols __imp_<name> / <name> / __IMPORT_DESCRIPTOR_<dll>. When pbHdr is non-NULL the
    // headers are built into it (GenerateThunk's short-import path) instead of being written to the file.
    PHASE(L"CImplib::EmitThunk");
    static unsigned char* pbScratch;                        // 0x4b3f30: the string-table scratch buffer, grown on demand
    if (pbScratch == NULL)
        pbScratch = (unsigned char*)PvAllocInl(g_cbThunkBuf);
    g_pbThunkBuf = pbScratch;
    unsigned long cchName = strlen(szName);
    unsigned int cbExp;
    const char* szExp = SzExport(false, (bool)fSkipUs, szName, &cbExp);
    unsigned long cbMember = (pah != NULL) ? 0 : 0x14;       // archive member header written by the caller when pah != NULL
    unsigned long cNames = 2;                                // symbols, filled in below
    unsigned long cSect = fData ? 3 : 5;
    unsigned long cSym = fData ? 0xb : 0xe;
    char* szDotName = NULL;
    unsigned long cbStr = cbDllBase + cchName + 0x20;
    if (!fData) {
        if (wMachine == IMAGE_FILE_MACHINE_IA64_) {
            szDotName = (char*)PvAllocInl(cchName + 2);
            strcpy_s(szDotName, cchName + 2, ".");
            strcat_s(szDotName, cchName + 2, szName);
            cSect = 6;
            cSym = 0x12;
            if (cchName + 2 > 8)
                cbStr += cchName + 2;
        }
        cSect++;
        cSym += 2;
    }
    if ((char)fOrd != 0) {
        cSect--;
        cSym -= 2;
    }
    if (g_cbThunkBuf < cbStr) {
        g_cbThunkBuf = cbStr;
        pbScratch = pbScratch ? (unsigned char*)HeapReAlloc(Heap::hheap, 0, pbScratch, cbStr) : (unsigned char*)PvAllocInl(cbStr);
        if (pbScratch == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        g_pbThunkBuf = pbScratch;
    }
    memset(pbScratch, 0, cbStr);
    *(unsigned long*)pbScratch = cbStr;                      // string table size word

    // section layout (offsets from the start of the member's COFF image)
    unsigned long cbHdrs = cbMember + cSect * 0x28;
    unsigned long ib = cbHdrs;
    _IMAGE_SECTION_HEADER rgsh[8];
    unsigned long isec = 0;
    unsigned long cbDebug = cbDllAnsi + 0x37;
    MakeShdr(&rgsh[isec], ".debug$S", cbDebug, ib, 0, 0, 0x42100040);
    ib += cbDebug + (ib & 1);
    isec++;
    if (!fData) {
        if (wMachine == IMAGE_FILE_MACHINE_IA64_) {
            BuildSectionHeader(&rgsh[isec], &ib, ".rdata", 0x10, 0, 0x40401040);
            isec++;
        }
        unsigned long flagsText = (wMachine == 0x14c || wMachine == 0x8664) ? 0x60201020 : (wMachine == 0x200 ? 0x60601020 : 0x60301020);
        BuildSectionHeader(&rgsh[isec], &ib, ".text", pti->cbThunk, pti->cReloc, flagsText);
        isec++;
        unsigned int cbCv;
        SzCvName(szName, &cbCv);
        BuildSectionHeader(&rgsh[isec], &ib, ".debug$S", cbCv + 0x1e, 0, 0x42101040);
        isec++;
    }
    unsigned long cbEntry = fNewImport ? 8 : 4;
    unsigned long flagsIdata = ((fNewImport ? 0x100000 : 0) + 0x300000) | 0xc0001040;
    BuildSectionHeader(&rgsh[isec++], &ib, ".idata$5", cbEntry, 0, flagsIdata);
    BuildSectionHeader(&rgsh[isec++], &ib, ".idata$4", cbEntry, 0, flagsIdata);
    unsigned long cbHint = 0;
    if ((char)fOrd == 0) {
        cbHint = cbExp + (cbExp & 1) + 2;
        BuildSectionHeader(&rgsh[isec++], &ib, ".idata$6", cbHint, 0, 0xc0201040);
    }
    unsigned long ibSyms = (pfh == NULL) ? ib + (ib & 1) : 0;

    _IMAGE_FILE_HEADER fh;
    memset(&fh, 0, sizeof(fh));
    fh.Machine = wMachine;
    fh.NumberOfSections = (unsigned short)isec;
    fh.TimeDateStamp = timestamp;
    fh.PointerToSymbolTable = ibSyms;
    fh.NumberOfSymbols = cSym;
    fh.Characteristics = 0;
    WriteFileHeader(fd, fNewImport, &fh, pfh);
    for (unsigned long i = 0; i < isec; i++) {
        if (psh != NULL)
            memcpy(&psh[i], &rgsh[i], 0x28);
        else
            FileWrite(fd, &rgsh[i], 0x28);
    }
    EmitDataAndRelocs(pfh != NULL, pid, NULL, fOrd, (IMPORT_OBJECT_TYPE)(fData ? 1 : 2), (IMPORT_OBJECT_NAME_TYPE)(cbExp > 0 ? 1 : 0),
                      szExp, cbExp, szDotName, 0, 0);

    // symbol table: @comp.id, @feat.00, .debug$S, [.rdata], .text, .idata$5, .idata$4, [.idata$6], __imp_<name>, <name>,
    // __IMPORT_DESCRIPTOR_<dll>
    unsigned char* pbStr = pbScratch + 4;
    _IMAGE_SYMBOL sym;
    MakeSym(&sym, Tool == 4 ? "@comp.id" : "@id.comp", 0, 0x7bc627, -1, 3);
    FileWrite(fd, &sym, 0x12);
    MakeSym(&sym, "@feat.00", 0, 1, -1, 3);
    FileWrite(fd, &sym, 0x12);
    MakeSym(&sym, ".debug$S", 0, 0, 1, 3);
    FileWrite(fd, &sym, 0x12);
    unsigned short isecCur = 2;
    if (!fData) {
        if (wMachine == IMAGE_FILE_MACHINE_IA64_) {
            MakeSym(&sym, ".rdata", 0, 0, isecCur++, 3);
            FileWrite(fd, &sym, 0x12);
        }
        MakeSym(&sym, ".text", 0, 0, isecCur++, 3);
        FileWrite(fd, &sym, 0x12);
        MakeSym(&sym, ".debug$S", 0, 0, isecCur++, 3);
        FileWrite(fd, &sym, 0x12);
    }
    MakeSym(&sym, ".idata$5", 0, 0, isecCur++, 3);
    FileWrite(fd, &sym, 0x12);
    MakeSym(&sym, ".idata$4", 0, 0, isecCur++, 3);
    FileWrite(fd, &sym, 0x12);
    if ((char)fOrd == 0) {
        MakeSym(&sym, ".idata$6", 0, 0, isecCur++, 3);
        FileWrite(fd, &sym, 0x12);
    }
    strcpy_s((char*)pbStr, g_cbThunkBuf - 4, "__imp_");
    strcpy_s((char*)pbStr + 6, g_cbThunkBuf - 10, szName);
    MakeSym(&sym, NULL, 4, 0, isecCur - ((char)fOrd == 0 ? 3 : 2), 2);
    FileWrite(fd, &sym, 0x12);
    if (!fData) {
        MakeSym(&sym, cchName < 9 ? szName : NULL, 4 + cchName + 7, 0, 3, 2);
        FileWrite(fd, &sym, 0x12);
    }
    unsigned char* pbDesc = pbStr + cchName + 7;
    strcpy_s((char*)pbDesc, g_cbThunkBuf - (pbDesc - pbScratch), "__IMPORT_DESCRIPTOR_");
    strcat_s((char*)pbDesc, g_cbThunkBuf - (pbDesc - pbScratch), szDllBase);
    MakeSym(&sym, NULL, (unsigned long)(pbDesc - pbScratch), 0, 0, 2);
    FileWrite(fd, &sym, 0x12);
    if (pfh != NULL) {
        FileTell(fd);                                       // member offset recorded into the header for the caller
    }
    FileWrite(fd, pbScratch, cbStr);
    FilePadEven(fd);
}

// @ 0x420520
bool CImplib::FEmitMembers(void)
{
    ST* pst = pimageDef->pst;
    EXTERNAL** rgpext = RgpextSortedInl(pst);
    unsigned long cext = pst->pht->celement;
    bool fAny = false;
    for (unsigned long i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 1) && !(pext->flags & 0x100800)) {
            EmitMember(pext);
            fAny = true;
        }
    }
    return fAny;
}

// @ 0x4205a0
void CImplib::GenerateSymbolTable(Buffer& bufSym, StringTableUnique* pstu, unsigned long* rgisym, unsigned short* pisec,
                                  unsigned long cNames, unsigned long ibNames, unsigned long* rgibNames, unsigned long ibEat,
                                  unsigned long ibOrds, unsigned long ibNameStr, BLK& blk)
{
    _IMAGE_SYMBOL sym;
    // @comp.id
    MakeSym(&sym, "@comp.id", 0, 0x7ac627, -1, 3);
    bufSym.Append((unsigned char*)&sym, sizeof(sym), NULL);
    // .edata
    MakeSym(&sym, ".edata", 0, 0, *pisec, 3);
    bufSym.Append((unsigned char*)&sym, sizeof(sym), NULL);
    rgisym[1] = 1;
    // szName: the dll name within .edata
    MakeSym(&sym, "szName", 0, ibNames, *pisec, 3);
    bufSym.Append((unsigned char*)&sym, sizeof(sym), NULL);
    rgisym[2] = 2;
    unsigned long isym = 3;
    if (cEAT != 0) {
        MakeSym(&sym, "rgpv", 0, ibEat, *pisec, 3);
        bufSym.Append((unsigned char*)&sym, sizeof(sym), NULL);
        rgisym[3] = 3;
        isym = 4;
        if (cNames != 0) {
            MakeSym(&sym, "rgszName", 0, ibOrds /* name pointer table */, *pisec, 3);
            bufSym.Append((unsigned char*)&sym, sizeof(sym), NULL);
            rgisym[4] = 4;
            MakeSym(&sym, "rgwOrd", 0, ibNameStr, *pisec, 3);
            bufSym.Append((unsigned char*)&sym, sizeof(sym), NULL);
            rgisym[5] = 5;
            isym = 6;
        }
    }
    rgisym[6] = isym;
    // "$N%05u" labels for the names, one per exported name
    memset(&sym, 0, sizeof(sym));
    sym.SectionNumber = *pisec;
    sym.StorageClass = 3;
    if (cNames != 0) {
        isym += cNames;
        for (unsigned long i = 0; i < cNames; i++) {
            sprintf_s((char*)sym.N.ShortName, 8, "$N%05u", *(unsigned short*)(blk.pb + ibNameStr + i * 2) + SmallestOrdinal);
            sym.Value = rgibNames[i];
            if ((unsigned long)(bufSym.cbAlloc - (bufSym.pbCur - bufSym.pbBase)) >= sizeof(sym) || bufSym.grow(sizeof(sym)) != 0) {
                memcpy(bufSym.pbCur, &sym, sizeof(sym));
                bufSym.pbCur += sizeof(sym);
            }
        }
    }
    rgisym[7] = isym;
    EmitDefLibExternals(bufSym, pstu, *pisec);
}

// @ 0x420a70
void CImplib::GenerateThunk(const IMPORT_OBJECT_HEADER& hdr, const char* szName, bool fOrd, _IMAGE_ARCHIVE_MEMBER_HEADER* pah,
                            _IMAGE_FILE_HEADER* pfh, _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid)
{
    bool fData = false;
    bool fByOrdinal = false;
    bool fUndecorate = false;
    if (hdr.Type == IMPORT_OBJECT_CODE)
        fData = false;
    else if (hdr.Type == IMPORT_OBJECT_DATA)
        fData = true;
    if (pfh != NULL)
        ((unsigned short*)pfh)[0x1a / 2] = hdr.NameType;
    if (hdr.NameType == IMPORT_OBJECT_ORDINAL)
        fByOrdinal = true;
    else if (hdr.NameType == IMPORT_OBJECT_NAME_NO_PREFIX)
        fUndecorate = true;
    EmitThunk(szName, fOrd, fUndecorate, fData, fByOrdinal, hdr.Hint != 0, pah, pfh, psh, pb, pid);
}

// @ 0x420b10
void CImplib::GenerateThunk(int fdIn, const IMPORT_OBJECT_HEADER& hdr, bool fOrd, _IMAGE_ARCHIVE_MEMBER_HEADER* pah,
                            _IMAGE_FILE_HEADER* pfh, _IMAGE_SECTION_HEADER* psh, unsigned char* pb, ImportData* pid)
{
    static Buffer bufName(NULL, NULL, Buffer::GetDefaultAllocator());       // 0x4b3f3c: the member's name string
    if (hdr.SizeOfData >= 0 && (long)(bufName.cbAlloc - (bufName.pbCur - bufName.pbBase)) < (long)hdr.SizeOfData)
        bufName.grow(hdr.SizeOfData);
    FileRead(fdIn, bufName.pbBase, hdr.SizeOfData);
    GenerateThunk(hdr, (const char*)bufName.pbBase, fOrd, pah, pfh, psh, pb, pid);
}

// @ 0x420c30
void CImplib::GetDllFilename(void)
{
    wchar_t wszBase[256];
    if (IMG_DLLNAME(pimageObj) == NULL) {
        const wchar_t* wszSrc = DefFilename != NULL ? DefFilename : OutFilename;
        _wsplitpath_s(wszSrc, NULL, 0, NULL, 0, wszBase, 256, NULL, 0);
        wchar_t wszPath[260];
        _wmakepath_s(wszPath, 260, NULL, NULL, wszBase, L".dll");
        size_t cb = (wcslen(wszPath) + 1) * 2;
        void* pv = HeapAlloc(Heap::hheap, 0, cb);
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        memcpy(pv, wszPath, cb);
        IMG_DLLNAME(pimageObj) = (wchar_t*)pv;
    }
    MakeDllNames(IMG_DLLNAME(pimageObj));
}

// @ 0x420d40
void CImplib::GetThunkInfo(bool fOldStyle)
{
    switch (wMachine) {
    case 0x200: pti = &tiIA64; wCvMachine = 0x80; break;
    case 0x1c0: pti = &tiARM; wCvMachine = 0x61; break;
    case 0x1c2: pti = &tiThumb; wCvMachine = 0xf0; break;
    case 0x1a6: pti = &tiSH4; g_fSkipUnderscore = true; wCvMachine = 0x53; break;
    case 0:     Fatal(NULL, 0x45b);
    case 0x14c: pti = &tiX86; g_fSkipUnderscore = true; wCvMachine = 3; break;
    case 0xebc: Fatal(NULL, 0x50e, L"/MACHINE:EBC");
    case 0x8664: pti = &tiX64; wCvMachine = 0xd0; break;
    case 0x166: case 0x266: case 0x366: case 0x466:
        pti = &tiMips; wCvMachine = 0x10; break;
    default:    Fatal(NULL, 0x459, (unsigned int)wMachine);
    }
    if (g_fSkipUnderscore && !fOldStyle)
        g_fPrependUnderscore = true;
}

// @ 0x420e70
void CImplib::IdentifyAssignedOrdinals(void)
{
    PHASE(L"CImplib::IdentifyAssignedOrdinals");
    if (pimageDef == NULL)
        return;
    ST* pst = pimageDef->pst;
    EXTERNAL** rgpext = RgpextSortedInl(pst);
    unsigned long ordBase = SmallestOrdinal;
    unsigned long cext = pst->pht->celement;
    for (unsigned long i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        if ((pext->flags & 1) && pext->ordinal != 0) {
            unsigned long ib = pext->ordinal - ordBase;
            char* pb = (char*)rgbOrdUsed + ib;
            if (*pb != 0)
                Fatal(DefFilename, 0x461, ordBase + ib);
            *pb = 1;
        }
    }
}

// @ 0x420f20
void CImplib::Init(void)
{
    InitImage(&pimageDef);
    IMAGE* pi = pimageDef;
    IMAGE* po = pimageObj;
    pi->wMachine = po->wMachine; pi->w42 = po->w42;
    pi->dw44 = po->dw44; pi->dw48 = po->dw48; pi->dw4c = po->dw4c; pi->dw50 = po->dw50;
    memcpy(pi->rgdw148, po->rgdw148, sizeof(pi->rgdw148));
    memcpy(pi->rgdw200, po->rgdw200, sizeof(pi->rgdw200));
    pi->ContribInit();
    wMachine = pimageDef->wMachine;
}

// @ 0x420fb0
void CImplib::MakeDllNames(const wchar_t* wszName)
{
    size_t cb = (wcslen(wszName) + 1) * 2;
    wchar_t* wszCopy = (wchar_t*)HeapAlloc(Heap::hheap, 0, cb);
    if (wszCopy == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    memcpy(wszCopy, wszName, cb);
    wszDll = wszCopy;
    cchDll = wcslen(wszCopy);
    char* sz = SzUtf8Dup((const unsigned short*)wszCopy);
    szDll = sz;
    cbDll = strlen(sz);
    unsigned char* pb = (unsigned char*)HeapAlloc(Heap::hheap, 0, strlen(sz) + 1);
    if (pb == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    memcpy(pb, sz, strlen(sz) + 1);
    szDllId = (char*)pb;
    while (*pb != 0) {
        if (*pb < 0x80 && !isalnum(*pb))
            *pb = '_';
        pb++;
    }
    char* szAnsi = SzDupWsz((const unsigned short*)wszName);
    szDllAnsi = szAnsi;
    cbDllAnsi = strlen(szAnsi);
    char* szBase = (char*)HeapAlloc(Heap::hheap, 0, strlen(szAnsi) + 1);
    if (szBase == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    memcpy(szBase, szAnsi, strlen(szAnsi) + 1);
    szDllBase = szBase;
    char* pchDot = strrchr(szBase, '.');
    if (pchDot != NULL)
        *pchDot = '\0';
    cbDllBase = strlen(szDllBase);
}

// @ 0x421150
void __stdcall CImplib::ReSortExportNamePtrs(unsigned char* pbBlk, unsigned long* rgibName, unsigned long cNames, unsigned long ibOrds)
{
    // insertion-style exchange sort of the name pointers (and their ordinals) by name, descending as the loop compares
    PHASE(L"CImplib::ReSortExportNamePtrs");
    unsigned short* rgwOrd = (unsigned short*)(pbBlk + ibOrds);
    if (cNames > 1) {
        for (unsigned long i = 0; i + 1 < cNames; i++) {
            for (unsigned long j = i + 1; j < cNames; j++) {
                unsigned long ibI = rgibName[i];
                if (strcmp((const char*)(pbBlk + rgibName[j]), (const char*)(pbBlk + ibI)) < 0) {
                    rgibName[i] = rgibName[j];
                    rgibName[j] = ibI;
                    unsigned short w = rgwOrd[i];
                    rgwOrd[i] = rgwOrd[j];
                    rgwOrd[j] = w;
                }
            }
        }
    }
}

// @ 0x421220
const char* __stdcall CImplib::SzExport(bool fCopy, bool fSkip, const char* sz, unsigned int* pcb)
{
    if (fCopy) {
        size_t cb = strlen(sz) + 1;
        char* szDup = (char*)PvAllocInl(cb);
        memcpy(szDup, sz, cb);
        sz = szDup;
        if (*szDup == '?' || *szDup == '@' || (g_fSkipUnderscore && *szDup == '_'))
            sz = szDup + 1;
        char* pchAt = (char*)strchr(sz, '@');
        if (pchAt != NULL)
            *pchAt = '\0';
    }
    size_t cch = strlen(sz);
    *pcb = (unsigned int)cch + 1;
    if (fSkip && *sz != '?' && *sz != '@')
        *pcb = (unsigned int)cch;
    return sz;
}

// @ 0x4212d0
char* CImplib::SzNullThunk(void) const
{
    size_t cb = cbDllBase + 0x12;
    char* sz = (char*)PvAllocInl(cb);
    *sz = '\x7f';
    strcpy_s(sz + 1, cbDllBase + 0x11, szDllBase);
    strcat_s(sz, cb, "_NULL_THUNK_DATA");
    return sz;
}

// @ 0x421330
void CImplib::WriteArchive(unsigned long cExports, unsigned long cNoName, unsigned long cNames, bool fReSort)
{
    PHASE(L"CImplib::WriteArchive");
    fd = FileOpen(OutFilename, 0x180, 0, 0);
    FileWrite(fd, "!<arch>\n", 8);
    EmitLinkerMembers(cExports);
    CvObjNameC11.reclen = (unsigned short)cbDllAnsi + 7;
    EmitImportDescriptor();
    EmitNullImportDescriptor();
    EmitNullThunkData();
    EmitDllExportDirectory(cNoName, cNames, fReSort);
    if (FEmitMembers() && !FIsASCIIString((const unsigned short*)wszDll))
        Warning(NULL, 0x1088, wszDll, GetACP());
    CompleteLinkerMembers();
}

// @ 0x421410
template<> unsigned short* __stdcall PvAlloc<unsigned short>(unsigned int c)
{
    if (c < 0x7ffffffd) {
        unsigned short* pw = (unsigned short*)HeapAlloc(Heap::hheap, 0, c * 2);
        if (pw != NULL)
            return pw;
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}

// @ 0x421440
void __stdcall InitImage(IMAGE** ppimage)
{
    IMAGE* pimage;
    if (fINCR) {
        pimage = (IMAGE*)Malloc(1000);
        memset(pimage, 0, 1000);
        *ppimage = pimage;
        pimage->Init();
        return;
    }
    pimage = (IMAGE*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, 1000);
    if (pimage == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    *ppimage = pimage;
    pimage->Init();
}

// @ 0x4214b0
void __stdcall FileRead(int fdIn, void* pv, unsigned int cb)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fdIn];
    if (pfi->flags & 8)
        MappedRead(pfi, pv, cb);
    else
        BufferedRead(pfi, pv, cb);
}

// @ 0x4214f0
int Buffer::Ensure(long cb)
{
    if (cb < 0)
        return 0;
    if ((pbBase + cbAlloc - pbCur) < cb && grow(cb) == 0)
        return 0;
    return 1;
}

// @ 0x421520
int Buffer::grow(long cbNeed)
{
    long cbOld = cbAlloc;
    if ((unsigned long)(0x7fffffff - cbOld) < (unsigned long)cbNeed)
        return 0;
    long cbNew;
    if (mode == 0 || (mode == 2 && fGrown != 0) || (mode == 1 && fGrown == 0)) {
        cbNew = cbNeed;
        if (cbNew <= cbOld / 2)
            cbNew = cbOld / 2;
        cbNew = (cbNew + cbOld - 1 + cbGrain) & ~(cbGrain - 1);
        if (cbNew < cbOld + cbNeed)
            cbNew = cbOld + cbNeed;
    } else {
        cbNew = cbOld + cbNeed;
    }
    unsigned char* pbNew = palloc->Alloc(cbNew);
    if (pbNew == NULL)
        return 0;
    cbAlloc = cbNew;
    size_t cbUsed = pbCur - pbBase;
    memcpy(pbNew, pbBase, cbUsed);
    memset(pbNew + cbUsed, 0, cbAlloc - cbUsed);
    palloc->DeAlloc(pbBase);
    unsigned char* pbOld = pbBase;
    pbCur = pbNew + cbUsed;
    pbBase = pbNew;
    if (pbOld != pbNew && pfnMoved != NULL)
        pfnMoved(pvCtx, pbOld, pbNew);
    fGrown = 1;
    cbGrain = 0x1000;
    return 1;
}

// @ 0x421600
unsigned long __stdcall sgetl(unsigned long* pul)
{
    const unsigned char* pb = (const unsigned char*)pul;
    return ((unsigned long)pb[0] << 24) | ((unsigned long)pb[1] << 16) | ((unsigned long)pb[2] << 8) | pb[3];
}

// @ 0x421630
long __stdcall FileTell(int fdIn)
{
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fdIn];
    if (pfi->flags & 8)
        return pfi->ibCur;
    return *(long*)(*(char**)&pfi->f10 + 0xc);              // buffered: the file's position record
}

// @ 0x421660
Buffer::~Buffer()
{
    if (pbBase != NULL) {
        palloc->DeAlloc(pbBase);
        pbBase = NULL;
        pbCur = NULL;
        cbAlloc = 0;
    }
}

// @ 0x421690
BufferAllocator* __stdcall Buffer::GetDefaultAllocator(void)
{
    static BufferDefaultAllocator DefaultAllocator;
    return &DefaultAllocator;
}

// @ 0x4216c0
unsigned char* BufferDefaultAllocator::Alloc(long cb)
{
    unsigned char* pb = (unsigned char*)HeapAlloc(Heap::hheap, 0, cb);
    if (pb == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pb;
}

// @ 0x4216f0
unsigned char* BufferDefaultAllocator::AllocZeroed(long cb)
{
    unsigned char* pb = (unsigned char*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cb);
    if (pb == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return pb;
}

// @ 0x421720
void BufferDefaultAllocator::DeAlloc(unsigned char* pb)
{
    HeapFree(Heap::hheap, 0, pb);
}

// @ 0x421740
Buffer::Buffer(void (__stdcall* pfn)(void*, void*, void*), void* pv, BufferAllocator* pa)
{
    pbBase = NULL;
    pbCur = NULL;
    cbAlloc = 0;
    mode = 0;
    fGrown = 0;
    pfnMoved = pfn;
    pvCtx = pv;
    palloc = pa;
    cbGrain = 0x1000;
}

// @ 0x421770
int Buffer::Append(unsigned char* pb, long cb, unsigned char** ppb)
{
    if (pb != NULL && cb >= 0 && (cb <= (pbBase + cbAlloc - pbCur) || grow(cb) != 0)) {
        unsigned char* pbDst = pbCur;
        pbCur += cb;
        memcpy(pbDst, pb, cb);
        return 1;
    }
    return 0;
}

// @ 0x4217e0
int Buffer::Reserve(long cb, unsigned char** ppb)
{
    if (cb >= 0 && (cb <= (pbBase + cbAlloc - pbCur) || grow(cb) != 0)) {
        if (ppb != NULL)
            *ppb = pbCur;
        pbCur += cb;
        return 1;
    }
    return 0;
}

// @ 0x421810
CON* __stdcall PconICFPcon(CON* pcon)
{
    if (pcon != NULL) {
        while (pcon != NULL && (pcon->flags & 0x4000))
            pcon = pcon->pconICF;
    }
    return pcon;
}

// @ 0x421830
bool IMAGE::FSafeMSIL() const
{
    return IMG_INT(this, 0x174) == 3 && (b3c5 != 0 || b3c4 != 0);
}

// @ 0x421860
bool IMAGE::FPureMSIL() const
{
    return IMG_INT(this, 0x174) > 1 && (b3c5 != 0 || b3c4 != 0);
}

// @ 0x421890
bool EXTERNAL::FFunction() const
{
    if (ulValue == -1 && (flags & 0x20))
        return false;
    return (bFlags & 1) != 0;
}

// @ 0x4218b0
bool EXTERNAL::FPerAppDomain() const
{
    return ulValue == -1 && (flags & 0x20);
}
