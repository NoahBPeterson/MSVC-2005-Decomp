// link.exe ltcg.obj (src/link/ltcg.cpp): link-time code generation driver (the c2.dll "back end" handshake: command line,
// IL handler, CIL debug info, .ltcgnfo object), PGO (profile guided optimization) .pgd file handling, and the Map/Array
// template members the compiler placed in this object. 61 functions, 0x476590..0x47aaf0.
// First draft: every function is written in address order with a "// @ 0x<va>" marker; see ltcg.md.
#include "link.h"
#include <new>
#include <wchar.h>
#include <direct.h>
#include <process.h>
#include <ctype.h>
#include <sys/stat.h>

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

enum TOOL_TYPE { };                                     // 0x4a5e94 Tool: 5 = link (the PDB's W4TOOL_TYPE)
enum CV_DISCARDED_e { CV_DISCARDED_ICF = 1, CV_DISCARDED_REF = 2 };

// ---- COM interfaces reached by vtable slot (the objects are objfile.obj / c2.dll instances) --------------------
#define COMVT(p) (*(void***)(p))
template<class R> R ComCall0(void* p, int slot)
{ typedef R (__stdcall* PFN)(void*); return ((PFN)COMVT(p)[slot])(p); }
template<class R, class A> R ComCall1(void* p, int slot, A a)
{ typedef R (__stdcall* PFN)(void*, A); return ((PFN)COMVT(p)[slot])(p, a); }
template<class R, class A, class B> R ComCall2(void* p, int slot, A a, B b)
{ typedef R (__stdcall* PFN)(void*, A, B); return ((PFN)COMVT(p)[slot])(p, a, b); }
template<class R, class A, class B, class C> R ComCall3(void* p, int slot, A a, B b, C c)
{ typedef R (__stdcall* PFN)(void*, A, B, C); return ((PFN)COMVT(p)[slot])(p, a, b, c); }
template<class R, class A, class B, class C, class D> R ComCall4(void* p, int slot, A a, B b, C c, D d)
{ typedef R (__stdcall* PFN)(void*, A, B, C, D); return ((PFN)COMVT(p)[slot])(p, a, b, c, d); }
inline void ComRelease(void* p) { ComCall0<unsigned long>(p, 2); }          // IUnknown::Release

struct IObjHandler2;            // c2.dll's object handler (DllGetObjHandler); slot 4 = Init(notify, fNotLink, argc, argv),
                                //   slot 3 = CodeGen(argc, argv, ILinkDataRO*, &output)
struct IObjFile2;               // MOD::pobj before MOD::GetCOFFObj; slot 4/5 = Close, slot 9 = enumerate (count, sections)
struct ICOFFObj;                // MOD::pobj after GetCOFFObj
struct IObjectContrib;          // a contribution object of the CIL module (c2.dll's); indexed like CON
struct ICOFFSymTabRW;           // read/write symbol table of the CIL object
struct ILinkDataRO;             // read-only data blob handed to c2 (CLinkDataRO)
struct ILinkError2;
struct _GUID_;

template<class T> class COMRefPtr { public: T* p; };

struct LinkerInputFileInfo { char pad0[0x14]; char f14[0x10]; };         // &f14 goes to DllGetObjHandler
struct SectionInfo { const char* szName; unsigned long dwFlags; unsigned char* pb; unsigned long cb; };   // WriteCoffObj's extra section

// ---- records ---------------------------------------------------------------------------------------------------
struct SEC { char pad0[0x10]; unsigned short isec; unsigned short pad12; unsigned long rva; };           // 0x10 isec, 0x14 rva
struct GRP { char pad0[8]; SEC* psec; char pad0c[0x2a - 0x0c]; unsigned char fOrdered; };                // 0x08 psec, 0x2a LTCG-ordered
struct LIB;
struct MOD;
struct CON {                                                                // one contribution (0x40 bytes)
    unsigned long rva;                                                      // 0x00 (also the "already listed" mark = 1)
    unsigned long flags;                                                    // 0x04 0x800 discarded, 0x2000, 0x4000 folded by ICF
    unsigned long ulEnd;                                                    // 0x08
    char pad0c[4];
    MOD* pmod;                                                              // 0x10
    GRP* pgrp;                                                              // 0x14
    char pad18[4];
    unsigned long dw1c;                                                     // 0x1c
    char pad20[8];
    unsigned long dw28;                                                     // 0x28
    char pad2c[0x10];
    CON* pconICF;                                                           // 0x3c the contribution this one was folded into
    void __cdecl Fatal(unsigned int msg, ...) const;                        // 0x4292b0
    void __cdecl Warning(unsigned int msg, ...) const;                      // 0x429300
    void Pass2ReadWriteRawData(class IMAGE* pimage, IObjectContrib* pobjc, COMRefPtr<ICOFFSymTabRW>& rsym,
                               const unsigned long* pul, bool* pf);         // 0x429440
};
struct MOD {                                                                // one object module (0xc4 bytes)
    const wchar_t* szMemberName;                                            // 0x00
    char pad04[4];
    const wchar_t* szFileName;                                              // 0x08
    char pad0c[0x58 - 0x0c];
    unsigned long ftLow, ftHigh;                                            // 0x58 file time, 0x5c
    char pad60[0x7c - 0x60];
    void* plist7c; void* plist80; void* plist84;                            // 0x7c/0x80/0x84 singly linked lists (next at +4)
    void* pv88; void* pv8c;                                                 // 0x88, 0x8c
    char pad90[8];
    LIB* plib;                                                              // 0x98
    CON* rgcon;                                                             // 0x9c
    MOD* pmodNext;                                                          // 0xa0 next module of the library
    char pada4[0xac - 0xa4];
    unsigned short flags;                                                   // 0xac 0x40 CIL, 0x400, 0x800 discarded
    char padae[0xb4 - 0xae];
    unsigned char fDiscarded;                                               // 0xb4
    char padb5[3];
    void* pobj;                                                             // 0xb8 IObjFile2* (ICOFFObj* after GetCOFFObj)
    unsigned long ccon;                                                     // 0xbc
    unsigned char fPersist;                                                 // 0xc0
    void __cdecl Fatal(unsigned int msg, ...) const;                        // 0x47f230
    void GetCOFFObj(class IMAGE* pimage);                                   // 0x47fc10
    void EmitDiscardedSymbols(IObjectContrib* pobjc, CON* pcon, CV_DISCARDED_e e);   // 0x47ff30
};
struct LIB {                                                                // one library / the command-line object list
    const wchar_t* szName;                                                  // 0x00
    char pad04[0x30 - 0x04];
    unsigned long flags;                                                    // 0x30 4 / 0x10 / 0x18
    char pad34[4];
    unsigned long ftLow, ftHigh;                                            // 0x38, 0x3c
    MOD* pmodFirst;                                                         // 0x40
    LIB* plibNext;                                                          // 0x44
};
struct EXTERNAL {                                                           // one external symbol (partial)
    unsigned long flags;                                                    // 0x00 bit 0 defined, 0x1000000 load-config
    unsigned long ibName;                                                   // 0x04 offset in the string table
    char pad08[8];
    CON* pcon;                                                              // 0x10
};
struct LEXT { EXTERNAL* pext; LEXT* plextNext; };
struct ST {                                                                 // external symbol table (partial)
    char* pbStrings;                                                        // 0x00
    char pad04[8];
    HT* pht;                                                                // 0x0c
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long);   // 0x495230
};
struct ARGUMENT_LIST {                                                      // 0x28 bytes
    unsigned long dw0;                                                      // 0x00
    wchar_t* sz;                                                            // 0x04 the argument as given
    wchar_t* szOut;                                                         // 0x08 resolved name / replacement
    ARGUMENT_LIST* pnext;                                                   // 0x0c
    char pad10[0x28 - 0x10];
};
struct NAME_LIST { ARGUMENT_LIST* pFirst; ARGUMENT_LIST* pLast; unsigned long c; };   // 12 bytes
struct tagPGDOBJECTRECORD {                                                 // 0x18 bytes: one input object recorded in the .pgd
    wchar_t* szName;                                                        // 0x00
    unsigned long dw04, dw08, dw0c;
    unsigned long ftLow, ftHigh;                                            // 0x10, 0x14 file time when the profile was taken
};
struct LinkInfoW {                                                          // PogoDb's link info record
    unsigned long cb;                                                       // 0x00 total bytes
    unsigned long ver;                                                      // 0x04 2
    unsigned long ichCwd;                                                   // 0x08 (always 0xc: the cwd string follows the header)
    unsigned long ichCmd;                                                   // 0x0c wchar index of the quoted command line
    unsigned long ichOut;                                                   // 0x10 wchar index (in the command line) after "out:"
    unsigned long ichLibs;                                                  // 0x14 wchar index of the ';' separated library list
};
struct TKMOD; struct WEAK_DEFAULT; struct TkEmitTCEInfo; class RvaTargetHashClass;
template<class T> class HashClassCRC { };
template<class T, int N, int M> class LHashClass2 { };
typedef LHashClass2<void*, 7, 3> LHash;

template<class T> class Array {
public:
    T* rg;                                                  // 0x00
    unsigned long c;                                        // 0x04 elements
    unsigned long cAlloc;                                   // 0x08
    int setSize(unsigned int n);                            // 0x457d50 / 0x493e70 ... (one shape per element size)
    int append(const T& t);                                 // 0x45d860 ...
};
class ISet {                                                // growable bit set
public:
    unsigned long* rg;                                      // 0x00
    unsigned long cwords;                                   // 0x04
    unsigned long cAlloc;                                   // 0x08
private:
    template<class K, class V, class H> friend class Map;
    int ensureRoomFor(unsigned int i);                      // 0x422a00
};
template<class K, class V, class H> class Map {            // open hash map: keys, values, live and deleted bits (0x34 bytes)
public:
    Map() { }
    Map(unsigned int cInit);                                // 0x428xxx: sizes the arrays
    ~Map();                                                 // 0x47a170 (every instantiation folds to one body)
    int add(K k, V v);
    int remove(K k);
    int map(K k, V* pv) const;
    int transfer(K k, V* pv);
    void swap(Map& other);                                  // 0x45f9f0
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    Array<K> rgKey;                                         // 0x00
    Array<V> rgVal;                                         // 0x0c
    ISet setLive;                                           // 0x18
    ISet setDel;                                            // 0x24
    unsigned long cUsed;                                    // 0x30
protected:
    int grow();
    int find(K k, unsigned int* pi) const;                  // 0x494810: slot of k, else where to insert it (-1: full)
};
template<class K, class V, class H> class EnumMap {
public:
    EnumMap(Map<K, V, H>& m) : pmap(&m), i(-1) { }
    virtual void release();                                 // 0x422950
    virtual int next();                                     // 0x498df0
    Map<K, V, H>* pmap;                                     // 0x04
    int i;                                                  // 0x08
};

class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;
    virtual unsigned char* AllocZeroed(long cb) = 0;
    virtual void DeAlloc(unsigned char* pb) = 0;
};
class Buffer {                                              // growable byte buffer with a pluggable allocator (cimplib.obj)
public:
    unsigned char* pbBase;                                  // 0x00
    unsigned char* pbCur;                                   // 0x04
    unsigned char* pbEnd;                                   // 0x08
    long cbGrain;                                           // 0x0c
    unsigned char mode;                                     // 0x10
    unsigned char fGrown;                                   // 0x11
    void (__stdcall* pfnMoved)(void*, void*, void*);        // 0x14
    void* pvCtx;                                            // 0x18
    BufferAllocator* palloc;                                // 0x1c
    Buffer() : pbBase(0), pbCur(0), pbEnd(0), cbGrain(0x1000), mode(0), fGrown(0), pfnMoved(0), pvCtx(0),
               palloc(GetDefaultAllocator()) { }
    ~Buffer();                                              // 0x421660
    int Append(unsigned char* pb, long cb, unsigned char** ppb);   // 0x421770
    int Reserve(long cb, unsigned char** ppb);              // 0x4217e0
    int grow(long cb);                                      // 0x421520 (protected in the original)
protected:
    static BufferAllocator* __stdcall GetDefaultAllocator(void);   // 0x421690
};

class IFileIO {                                             // file access for WriteCoffObj
public:
    virtual long Read(long ib, void* pv, unsigned int cb) = 0;
    virtual long Write(long ib, const void* pv, unsigned int cb) = 0;
};
class CFileIO : public IFileIO {
public:
    int fd;                                                 // 0x04
    CFileIO() : fd(-1) { }
    ~CFileIO();                                             // 0x479400
    virtual long Read(long ib, void* pv, unsigned int cb);  // 0x479420
    virtual long Write(long ib, const void* pv, unsigned int cb);   // 0x479540
};

class CLinkNotify {                                         // c2.dll's callback object (link error reporting)
public:
    unsigned long cRef;                                     // 0x04
    class IMAGE* pimage;                                    // 0x08
    unsigned long dw0c;                                     // 0x0c
    CLinkNotify(class IMAGE* p) : cRef(1), pimage(p), dw0c(0) { }
    virtual long __stdcall QueryInterface(const _GUID_&, void**);     // 0x4220a0
    virtual unsigned long __stdcall AddRef(void);                      // 0x416ce0
    virtual unsigned long __stdcall Release(void);                     // 0x418320
    virtual long __stdcall OnError(ILinkError2*);                      // 0x422110
};
class CLinkDataRO {                                         // read-only data handed to c2.dll (entry points)
public:
    unsigned long cRef;                                     // 0x04
    unsigned char fOwn;                                     // 0x08
    unsigned char fCopied;                                  // 0x09
    void* pb;                                               // 0x0c
    unsigned long cb;                                       // 0x10
    CLinkDataRO() : cRef(0), fOwn(0), fCopied(0), pb(0), cb(0) { }
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    virtual long __stdcall QueryInterface(const _GUID_&, void**);     // 0x4220a0
    virtual unsigned long __stdcall AddRef(void);                      // 0x416ce0
    virtual unsigned long __stdcall Release(void);
    void* malloc(unsigned int cb);                                     // 0x416a60
};

class IMAGE {                                               // 1000 bytes; the fields ltcg.obj touches
public:
    char pad000[0x40];
    unsigned short wMachine;                                // 0x40 (0x14c x86, 0x200 IA64)
    char pad042[0x52 - 0x42];
    unsigned short wCharacteristics;                        // 0x52 0x2000: DLL
    char pad054[0x98 - 0x54];
    unsigned short wSubsystem;                              // 0x98
    char pad09a[0x150 - 0x9a];
    unsigned char f150;                                     // 0x150
    char pad151[4];
    unsigned char f155;                                     // 0x155
    char pad156[0x15d - 0x156];
    unsigned char f15d;                                     // 0x15d
    char pad15e[0x162 - 0x15e];
    unsigned char f162;                                     // 0x162 /OPT:REF
    char pad163[0x174 - 0x163];
    int iMsilKind;                                          // 0x174
    char pad178[0x18c - 0x178];
    unsigned char fFlags18c;                                // 0x18c
    char pad18d[0x200 - 0x18d];
    unsigned long dwFlags200;                               // 0x200 0x200000: PGO
    char pad204[4];
    LEXT* plextFirst;                                       // 0x208
    char pad20c[0x23c - 0x20c];
    LIB* plibFirst;                                         // 0x23c
    char pad240[0x24c - 0x240];
    LIB* plibCmdLine;                                       // 0x24c
    ST* pst;                                                // 0x250 external symbol table
    char pad254[0x358 - 0x254];
    CLinkNotify* pnotify;                                   // 0x358
    char pad35c[0x394 - 0x35c];
    MOD** rgpmod;                                           // 0x394
    unsigned long cpmod;                                    // 0x398
    char pad39c[0x3c4 - 0x39c];
    unsigned char f3c4;                                     // 0x3c4
    unsigned char f3c5;                                     // 0x3c5
    void ResolveLinkerDefinedSymbols(void);                 // 0x477110
    void ResetExternalSymbolTable(void);                    // 0x477570
    void BuildExternalSymbolTable(void);                    // 0x477800
    void ResolveEntryPoint(const char* sz, bool f);         // 0x4659a0
    void ResolveExternalsInLibs(bool fA, bool fB);          // 0x4729e0
private:
    void DefineSelfImports(CON** ppcon, LEXT** pplext);     // 0x467870
};

// the PogoDb imports (pgodb80.dll, delay loaded)
extern "C" {
int __stdcall PogoDbOpen(const wchar_t* szPgd, int mode, bool f);
int __stdcall PogoDbClose(void);
int __stdcall PogoDbGetLastError(void);
const wchar_t* __stdcall PogoDbGetErrorText(int err);
int __stdcall PogoDbReadLinkInfo(LinkInfoW** ppli);
int __stdcall PogoDbWriteLinkInfo(LinkInfoW* pli);
void __stdcall PogoDbFreeLinkInfo(LinkInfoW* pli);
int __stdcall PogoDbWriteObjectInfoStart(void);
int __stdcall PogoDbWriteObjectInfo(const wchar_t* szObj, unsigned long dw, unsigned long dw2, unsigned long ftLow, unsigned long ftHigh);
int __stdcall PogoDbWriteObjectInfoEnd(void);
tagPGDOBJECTRECORD* __stdcall PogoDbReadObjectInfo(tagPGDOBJECTRECORD* prev);
}

// other modules' functions (VA; the mangled name is the signature)
void* __stdcall PvRealloc(void* pv, unsigned int cb);                                  // 0x415ef0
template<class T> T* __stdcall PvReallocEx(T* pv, unsigned int c);                     // 0x47a2b0 (T = CON*)
template<> CON** __stdcall PvReallocEx<CON*>(CON** pv, unsigned int c);
void __cdecl Message(unsigned int msg, ...);                                           // 0x44da20
long __stdcall FileLength(int fd);                                                     // 0x414be0
unsigned long __stdcall BufferedRead(FI* pfi, void* pv, unsigned long cb);             // 0x414d00
unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb);      // 0x414db0
unsigned long __stdcall MappedRead(FI* pfi, void* pv, unsigned long cb);               // 0x4154d0
unsigned long __stdcall MappedWrite(FI* pfi, const void* pv, unsigned long cb);        // 0x415550
int __stdcall FileOpen(const wchar_t* szFile, int mode, int share, unsigned long);    // 0x414230
int __stdcall FileClose(int fd, bool fDelete);                                         // 0x4145d0
void __stdcall GetTmpFile(wchar_t* sz, unsigned long cch);                             // 0x415d30
wchar_t* __stdcall SzMachineForCvt(unsigned long wMachine);                            // 0x428550
long __cdecl WriteCoffObj(IFileIO* pio, IObjFile2* pobjf, ICOFFObj* pcoff, bool f, unsigned long dw, SectionInfo* psi);   // 0x424070
void __stdcall DBG_OpenMod(MOD* pmod, IMAGE* pimage);                                  // 0x4337e0
void __stdcall DBG_CloseModError(MOD* pmod);                                           // 0x433950
void __stdcall DBG_AddSecContribMod(unsigned short isec, unsigned long ib, unsigned long cb, unsigned long fl, unsigned long dw, unsigned long dw2);   // 0x4340d0
ARGUMENT_LIST* __stdcall PargFindSz(const wchar_t* sz, NAME_LIST* pnl);                // 0x458620
void __stdcall AppendList(NAME_LIST& pnlSrc, NAME_LIST* pnlDst);                       // 0x435730
void __stdcall ProcessArgument(wchar_t* sz, bool f1, bool f2);                         // 0x48b080
void __stdcall PrintCommandLine(const wchar_t** rgsz);                                 // 0x48b750
void __stdcall ParseCommandLine(int argc, wchar_t* const* argv, const wchar_t* sz1, const wchar_t* sz2, bool f);   // 0x48b9d0
void __stdcall AddArgumentToList(MOD* pmod, NAME_LIST* pnl, const wchar_t* sz, const wchar_t* sz2);   // 0x48bad0
bool __stdcall IsArchiveFile(int fd);                                                  // 0x48bc20
void __stdcall CopyFileToReproDir(const wchar_t* sz, const wchar_t* szSwitch, const wchar_t*, const wchar_t*, bool f);   // 0x46b870
MOD* __stdcall PmodPreprocessFile(ARGUMENT_LIST* parg, LIB* plib, IMAGE* pimage, bool* pf);   // 0x472490
void __stdcall BuildExternalSymbolTable(IMAGE* pimage, bool* pf, MOD* pmod, unsigned short w);   // 0x490b00
void __stdcall DefineSEHSymbols(IMAGE* pimage);                                        // 0x488880
void __stdcall SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);                         // 0x495370
void __stdcall InitExternalSymbolTable(ST** ppst, unsigned long, unsigned long);       // 0x4955e0
void __stdcall FreeExternalSymbolTable(ST** ppst);                                     // 0x495660
void __stdcall Pass2ReadWriteLineNumbersPCON(IMAGE* pimage, IObjectContrib* pobjc, CON* pcon);   // 0x475790
extern "C" void* _ReturnAddress(void);

// globals (VA, the PDB's type)
extern bool g_fLTCG;                                    // 0x4a5e8b
extern TOOL_TYPE Tool;                                  // 0x4a5e94
extern EXTERNAL* pextEntry;                             // 0x4a5ea0
extern EXTERNAL* pextGp;                                // 0x4a5a70
extern GRP* pgrpCvTypes;                                // 0x4a5eb0
extern GRP* pgrpCvSymbols;                              // 0x4a5eb4
extern GRP* pgrpCvPTypes;                               // 0x4a5eb8
extern SEC* psecDebug;                                  // 0x4a5eec
extern IObjHandler2* g_pILHandler;                      // 0x4a5efc
extern MOD* g_pmodCIL;                                  // 0x4a5f00 the CIL (managed / LTCG) pseudo module
extern bool g_fNoPogoOpt;                               // 0x4a5f11
extern bool g_fInternalPGI;                             // 0x4a5f12
extern bool g_fPGU;                                     // 0x4a5f13
extern ARGUMENT_LIST* pargFirst;                        // 0x4a5f18
extern LIB* plibCmdLineObjs;                            // 0x4a5a3c
extern wchar_t* g_szDefaultPGD;                         // 0x4a6144
extern wchar_t* g_szPGD;                                // 0x4a6148
extern bool g_fPGO;                                     // 0x4a614c
extern NAME_LIST ArchiveFilenameArgumentsPGO;           // 0x4a6150
extern NAME_LIST ObjectFilenameArgumentsPGO;            // 0x4a615c
extern NAME_LIST FilenameArgumentsPGO;                  // 0x4a6168
extern NAME_LIST SwitchArgumentsPGO;                    // 0x4a6174
extern NAME_LIST PchMapping;                            // 0x4a6180
extern NAME_LIST ArchiveFilenameArguments;              // 0x4a618c
extern NAME_LIST ObjectFilenameArguments;               // 0x4a6198
extern NAME_LIST FilenameArguments;                     // 0x4a61a4
extern NAME_LIST SwitchArguments;                       // 0x4a61d8
extern bool g_fVerbose;                                 // 0x4a620f
extern const wchar_t* DefFilename;                      // 0x4a6220
extern const wchar_t* OutFilename;                      // 0x4a6228
extern wchar_t* szReproDir;                             // 0x4a5a1c
extern bool g_fForcePGORepro;                           // 0x4b2b4d
extern bool g_fLTCGStatus;                              // 0x4b2b4f
extern NAME_LIST g_nlLTCGMetaOutFilenames;              // 0x4a59c4
extern const wchar_t* g_szLTCGMetaOutSuffix;            // 0x4a59d0
extern const wchar_t* g_szLTCGOutFilename;              // 0x4a59d4
extern wchar_t s_szAltBE[0x104];                        // 0x4b28c8 /LTCG back end override (SetLTCGBE)
extern Array<tagPGDOBJECTRECORD> g_rgObjRecPGO;         // 0x4b2c10
extern const wchar_t* const g_rgszPgoSwitches[28];      // 0x4019d8 switches a PGO link may differ in (sorted)
typedef Map<MOD*, unsigned long, LHash> MapModUl;
typedef Map<MOD*, Array<CON*>*, LHash> MapModRgpcon;
typedef Map<EXTERNAL*, unsigned __int64, LHash> MapExtQw;
typedef Map<CON*, MOD*, LHash> MapConMod;
extern MapConMod* g_pmpCILPconPmod;                     // 0x4a5a20

// file-local data of ltcg.obj (no public name; address in the comment)
static IObjFile2* s_pobjCodeGen;                        // 0x4b28c4 c2.dll's output enumerator (CConOrderLTCG)
static unsigned long s_cArgs;                           // 0x4b2ad0 compiler (c2) arguments
static unsigned long s_cArgsAlloc;                      // 0x4b2ad4
static wchar_t** s_rgszArgs;                            // 0x4b2ad8 NULL terminated
static wchar_t* s_szArgBuf;                             // 0x4b2adc SetLTCGArgs' copy of the string
static Buffer s_bufPogoArgs;                            // 0x4a5410 ` "arg"` pieces of the link command line (AppendPogoLinkInfo)
static MapExtQw g_mpPextEntry;                          // 0x4b2dcc externals marked as c2 entry points -> value
static Array<unsigned __int64> g_rgqwEntry;             // 0x4b2e00 their values (GetLTCGEntryPoints)
static MapModRgpcon g_mpPmodRgpcon;                     // 0x4b2e0c CIL module -> contributions to emit debug info for
static void* g_pdbMod;                                  // 0x4a62a8 the PDB module being written (debug info interface)
void __stdcall AddPogoFileInfo(IMAGE* pimage);                                         // 0x478340
bool __stdcall GenerateLTCGInfo(ICOFFObj* pcoff, Buffer& buf);                         // 0x479640
void __stdcall WriteLTCGObject(const wchar_t* szName, IObjFile2* pobjf, ICOFFObj* pcoff, bool fMeta, Buffer* pbuf);   // 0x479b70
void __stdcall WriteLTCGMetaObject(const wchar_t* szOutDefault, IObjFile2* pobjf, ICOFFObj* pcoff, NAME_LIST* pnl, const wchar_t* szSuffix);   // 0x479d30
static const GUID GuidObjHandler2 = { 0x81f6cf5e, 0xfbf6, 0x4e9d, { 0xa7, 0x58, 0x93, 0xed, 0x52, 0x70, 0x76, 0x49 } };

// ===================================================================================================================
// command line handed to c2.dll
// ===================================================================================================================

// @ 0x476590
// bsearch comparer for the switches a PGO link may differ in: a switch matches its table entry when it is equal or
// when the entry is a prefix followed by ':' (the entry itself has no ':' then)
int __cdecl PgoAllowSwitchCmp(const void* pvKey, const void* pvElem)
{
    const wchar_t* szKey = (const wchar_t*)pvKey;
    const wchar_t* szElem = *(const wchar_t**)pvElem;
    size_t cch = wcslen(szElem);
    int r = _wcsnicmp(szKey, szElem, cch);
    if (r == 0 && szKey[cch] != 0) {
        if (wcschr(szElem, L':') != NULL || szKey[cch] != L':')
            return 1;
    }
    return r;
}

// @ 0x476600
// regs: eax = ccon (contributions already in *pprgpcon)
// Ask c2.dll for its output order (12-byte records: module, ?, index of the contribution) and append the
// contributions, ICF-resolved and each once, to *pprgpcon. Returns the new count.
unsigned long __stdcall CConOrderLTCG(CON*** pprgpcon, unsigned long ccon)
{
    struct ENTRY { MOD* pmod; unsigned long dw4; unsigned long icon; };
    ENTRY* rgent;
    unsigned long cbTable;
    if (ComCall2<long>(s_pobjCodeGen, 3, &rgent, &cbTable) < 0)
        g_pmodCIL->Fatal(0x470);
    unsigned long cent = cbTable / sizeof(ENTRY);
    if (ccon == 0) {
        if (cent > 0x3ffffffe)
            Fatal(NULL, LNK_OUTOFMEMORY);
        *pprgpcon = (CON**)PvAllocInl(cent * sizeof(CON*));
    } else {
        if (cent > 0xfffffff8 || 0xfffffff8 - cent < ccon)
            Fatal(NULL, LNK_OUTOFMEMORY);
        *pprgpcon = PvReallocEx<CON*>(*pprgpcon, cent + ccon);
    }
    for (unsigned long i = 0; i < cent; i++) {
        MOD* pmod = rgent[i].pmod;
        MOD* pmodCons = (pmod->flags & 0x40) ? g_pmodCIL : pmod;
        CON* pcon = pmodCons->rgcon + (rgent[i].icon - 1);          // icon is 1 based
        while (pcon != NULL && (pcon->flags & 0x4000))              // folded by ICF: take the survivor
            pcon = pcon->pconICF;
        pcon->pgrp->fOrdered = 1;
        if (pcon->rva != 1) {
            pcon->rva = 1;
            (*pprgpcon)[ccon++] = pcon;
        }
    }
    ComRelease(s_pobjCodeGen);
    return ccon;
}

// @ 0x476750
void __stdcall AddCompilerArg(wchar_t* sz)
{
    s_cArgs++;
    if (s_cArgsAlloc == 0) {
        s_cArgsAlloc = 10;
        s_rgszArgs = (wchar_t**)PvAllocInl(10 * sizeof(wchar_t*));
    } else if (s_cArgs == s_cArgsAlloc) {
        s_cArgsAlloc += 10;
        s_rgszArgs = (wchar_t**)PvRealloc(s_rgszArgs, s_cArgsAlloc * sizeof(wchar_t*));
    }
    s_rgszArgs[s_cArgs - 1] = sz;
    s_rgszArgs[s_cArgs] = NULL;
}

// @ 0x4767d0
// regs: ecx = pext
void __stdcall AddEntryISYMForPext(EXTERNAL* pext)
{
    unsigned __int64 qw;
    if (g_mpPextEntry.map(pext, &qw)) {
        if (g_rgqwEntry.setSize(g_rgqwEntry.c + 1))
            g_rgqwEntry.rg[g_rgqwEntry.c - 1] = qw;
    }
}

// @ 0x476840
void __stdcall GetLTCGEntryPoints(ILinkDataRO** ppld)
{
    CLinkDataRO* pld = new CLinkDataRO;
    unsigned long cb = g_rgqwEntry.c * 8;
    if (g_rgqwEntry.c != 0) {
        pld->fCopied = 0;
        if (pld->pb == NULL) {
            pld->cb = cb;
            pld->pb = PvAllocInl(cb);
            memcpy(pld->pb, g_rgqwEntry.rg, pld->cb);
        }
    }
    pld->AddRef();
    *ppld = (ILinkDataRO*)pld;
}

// @ 0x4768e0
// regs: ecx = pimage, edx = szOut
// The c2.dll command line: -optref, -msilDebug, the PGO switch (-pgi/-pgo/-pgu<pgd>) and the /pchmap: pairs
wchar_t** __stdcall argv_LTCG(IMAGE* pimage, const wchar_t* szOut)
{
    if (pimage->f162 && !pimage->f15d)
        AddCompilerArg(SzDup(L"-optref"));
    if (Tool == 5 && fPdb)
        AddCompilerArg(SzDup(L"-msilDebug"));
    if (g_fPGO || (pimage->dwFlags200 & 0x200000)) {
        wchar_t szDrive[4], szDir[0x100], szName[0x100], szNamePgd[0x100], szExtPgd[0x100], szPath[0x104];
        const wchar_t* szBase = OutFilename ? OutFilename : szOut;
        _wsplitpath_s(szBase, szDrive, 3, szDir, 0x100, szName, 0x100, NULL, 0);
        bool fDefault = (g_szPGD == NULL);
        if (fDefault) {
            szNamePgd[0] = 0;
            szExtPgd[0] = 0;
        } else {
            _wsplitpath_s(g_szPGD, szDrive, 3, szDir, 0x100, szNamePgd, 0x100, szExtPgd, 0x100);
            fDefault = (szNamePgd[0] == 0 && szExtPgd[0] == 0);
        }
        if (fDefault) {                                             // <output name>.pgd
            wcscpy(szNamePgd, szName);
            wcscpy(szExtPgd, L".pgd");
        }
        _wmakepath_s(szPath, 0x104, szDrive, szDir, szNamePgd, szExtPgd);
        g_szPGD = SzDup(szPath);
        size_t cch = wcslen(g_szPGD) + 5;
        wchar_t* szArg = (wchar_t*)PvAllocInl(cch * 2);
        if (g_fPGU)
            wcscpy_s(szArg, cch, L"-pgu");
        else if (g_fPGO)
            wcscpy_s(szArg, cch, L"-pgo");
        else
            wcscpy_s(szArg, cch, L"-pgi");
        wcscat_s(szArg, cch, g_szPGD);
        AddCompilerArg(szArg);
    }
    for (ARGUMENT_LIST* parg = PchMapping.pFirst; parg != NULL; parg = parg->pnext) {
        size_t cch = wcslen(parg->sz) + 9;
        wchar_t* szArg = (wchar_t*)PvAllocInl(cch * 2);
        wcscpy_s(szArg, cch, L"-pchmap:");
        wcscat_s(szArg, cch, parg->sz);
        AddCompilerArg(szArg);
    }
    return s_rgszArgs;
}

// @ 0x476be0
// regs: eax = sz
// Split a whitespace separated argument string (/LTCG back end options) into c2.dll arguments
void __stdcall SetLTCGArgs(const wchar_t* sz)
{
    if (s_szArgBuf != NULL)
        Fatal(NULL, 0x4d7);
    size_t cch = wcslen(sz) + 1;
    wchar_t* p = (wchar_t*)PvAllocInl(cch * 2);
    s_szArgBuf = p;
    wcscpy_s(p, cch, sz);
    wchar_t* pEnd = p + cch;
    for (;;) {
        for (;;) {
            if (p >= pEnd)
                return;
            if (!iswspace(*p))
                break;
            *p++ = 0;
        }
        AddCompilerArg(p);
        while (!iswspace(*p)) {
            p++;
            if (p >= pEnd)
                return;
        }
    }
}

// @ 0x476ca0
// The c2.dll to load: the /LTCG override if one was given, else c2.dll next to link.exe when it exists
const wchar_t* __stdcall SzBE(void)
{
    if (s_szAltBE[0] != 0)
        return s_szAltBE;
    wchar_t szDrive[4], szDir[0x100], szPath[0x104];
    _wsplitpath_s(_wpgmptr, szDrive, 3, szDir, 0x100, NULL, 0, NULL, 0);
    _wmakepath_s(szPath, 0x104, szDrive, szDir, L"c2", L".dll");
    if (_waccess(szPath, 0) == 0)
        return SzDup(szPath);
    return L"c2.dll";
}

// @ 0x476d80
// regs: ebx = szFile, edi = pimage
// Load c2.dll, ask it for its object handler (DllGetObjHandler) and hand it the command line and a CLinkNotify
void __stdcall InitializeILHandler(IMAGE* pimage, const wchar_t* szFile, const LinkerInputFileInfo& info)
{
    const wchar_t* szBE = SzBE();
    HMODULE hmod = LoadLibraryW(szBE);
    if (hmod == NULL)
        Fatal(NULL, 0x493, szBE);
    typedef long (__stdcall* PFNGETOBJHANDLER)(const void* pv, const GUID* pguid, void** ppv);
    PFNGETOBJHANDLER pfn = (PFNGETOBJHANDLER)GetProcAddress(hmod, "DllGetObjHandler");
    if (pfn == NULL)
        Fatal(NULL, 0x495, "DllGetObjHandler", szBE);
    IObjHandler2* ph;
    long hr = pfn(info.f14, &GuidObjHandler2, (void**)&ph);
    if (hr == (long)0x80004002)                                     // E_NOINTERFACE
        Fatal(szFile, 0x4ee, szBE);
    if (hr == (long)0x80040111)                                     // CLASS_E_CLASSNOTAVAILABLE
        Fatal(szFile, 0x50c, szBE);
    if (hr < 0)
        Fatal(szFile, 0x50d, szBE, hr);
    g_pILHandler = ph;
    pimage->pnotify = new CLinkNotify(pimage);
    wchar_t** argv = argv_LTCG(pimage, szFile);
    hr = ComCall4<long>(g_pILHandler, 4, pimage->pnotify, (int)(Tool != 5), s_cArgs, argv);
    if (hr < 0)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
}

// @ 0x476ee0
// Run c2.dll's code generation over the CIL modules, handing it the entry points and the -GD/-GA switch
void __stdcall DoCodeGen(IMAGE* pimage)
{
    if (g_pmodCIL == NULL) {
        if (g_fPGO)
            Fatal(NULL, 0x4ef);
        if (pimage->dwFlags200 & 0x200000)
            Fatal(NULL, 0x4f0);
        PostNote(NULL, 0x1794);
        return;
    }
    if (g_fInternalPGI)
        Fatal(NULL, 0x4f7);
    const char* szLoadConfig = (pimage->wMachine == 0x14c || pimage->wMachine == 0x1a6) ? "__load_config_used" : "_load_config_used";
    bool fNew;
    ELEMENT* pel = PelementLookup_HT(szLoadConfig, pimage->pst->pht, false, pimage->pst, &fNew);
    if (pel != NULL && pel->pv != NULL)
        ((EXTERNAL*)pel->pv)->flags |= 0x1000000;
    EnumMap<EXTERNAL*, unsigned __int64, LHash> en(g_mpPextEntry);
    while (en.next()) {
        EXTERNAL* pext = en.pmap->rgKey.rg[en.i];
        unsigned __int64 qw = en.pmap->rgVal.rg[en.i];
        if ((pext->flags & 0x1000000) && g_rgqwEntry.setSize(g_rgqwEntry.c + 1))
            g_rgqwEntry.rg[g_rgqwEntry.c - 1] = qw;
    }
    ILinkDataRO* pld = NULL;
    GetLTCGEntryPoints(&pld);
    const wchar_t* rgsz[2];
    int c = 0;
    if (!pimage->f150 && pimage->wSubsystem != 0 && (pimage->wSubsystem < 4 || pimage->wSubsystem == 7)) {
        rgsz[0] = (pimage->wCharacteristics & 0x2000) ? L"-GD" : L"-GA";
        c = 1;
    }
    rgsz[c] = NULL;
    Message(0x2348);
    long hr = ComCall4<long>(g_pILHandler, 3, c, rgsz, pld, &s_pobjCodeGen);
    if (hr < 0)
        Fatal(NULL, 0x4e9);
    if (g_fLTCGStatus)
        StdOutPutc(L'\n');
    Message(0x2349);
    if (pld != NULL)
        ComRelease(pld);
}

// @ 0x477110
// regs: eax = this
void IMAGE::ResolveLinkerDefinedSymbols(void)
{
    if ((iMsilKind < 2 || (!f3c5 && !f3c4)) && wMachine == 0x200) {      // IA64: define the global pointer
        bool fNew;
        pextGp = pst->LookupExternSz("_gp", &fNew, 0);
        if (pextGp->flags & 1)
            pextGp->pcon->Fatal(0x483, "_gp");
        SetDefinedExt(pextGp, true, pst);
    }
    if (pextEntry != NULL && !(pextEntry->flags & 1))
        ResolveEntryPoint(pst->pbStrings + pextEntry->ibName, f155 == 0);
    DefineSelfImports(NULL, NULL);
    DefineSEHSymbols(this);
}

// @ 0x4771c0
// regs: none (the bool is unused); the PGD is converted to an object by pgocvt.exe and read in like an input file
void __stdcall ProcessPGDFile(IMAGE* pimage, bool)
{
    unsigned long wMachine = pimage->wMachine;
    if (wMachine == 0) {
        wMachine = 0x14c;
        Warning(NULL, 0xfe4, L"X86");
    }
    wchar_t szTmp[0x104];
    GetTmpFile(szTmp, 0x104);
    wchar_t* szObj = SzDup(szTmp);
    ProcessArgument(g_szPGD, false, false);
    ARGUMENT_LIST* parg = FilenameArguments.pLast;
    parg->szOut = szObj;

    wchar_t szOutArg[0x10c];
    wcscpy(szOutArg, L"/out ");
    wcscat(szOutArg, L"\"");
    wcscat(szOutArg, szObj);
    wcscat(szOutArg, L"\"");

    const wchar_t* rgszArg[6];
    rgszArg[0] = L"pgocvt";
    rgszArg[1] = SzMachineForCvt(wMachine);
    rgszArg[2] = g_fVerbose ? L"/verbose" : L"/nologo";
    rgszArg[3] = szOutArg;
    size_t cch = wcslen(g_szPGD) + 3;
    wchar_t* szPgdArg = (wchar_t*)PvAllocInl(cch * 2);
    _swprintf_c(szPgdArg, cch, L"\"%s\"", g_szPGD);
    rgszArg[4] = szPgdArg;
    rgszArg[5] = NULL;
    if (g_fVerbose) {
        StdOutPutc(L'\n');
        Message(0x2347, L"PGOCVT.EXE");
        for (int i = 1; rgszArg[i] != NULL; i++)
            StdOutPrintf(L" %s\n", rgszArg[i]);
    }
    fflush(NULL);

    wchar_t szDrive[4], szDir[0x100], szExe[0x104];
    _wsplitpath_s(_wpgmptr, szDrive, 3, szDir, 0x100, NULL, 0, NULL, 0);
    _wmakepath_s(szExe, 0x104, szDrive, szDir, L"pgocvt", L".exe");
    void* pvOld;
    int fRedir = 0;
    if (pfnWow64DisableWow64FsRedirection != NULL)
        fRedir = pfnWow64DisableWow64FsRedirection(&pvOld);
    int rc;
    const wchar_t* szTool;
    if (_waccess(szExe, 0) == 0) {
        rc = _wspawnv(_P_WAIT, szExe, rgszArg);
        szTool = szExe;
    } else {
        rc = _wspawnvp(_P_WAIT, L"pgocvt.exe", rgszArg);
        szTool = L"pgocvt.exe";
    }
    if (fRedir)
        pfnWow64RevertWow64FsRedirection(pvOld);
    HeapFree(Heap::hheap, 0, szPgdArg);
    if (rc != 0) {
        if (rc == -1)
            Fatal(NULL, 0x486, szTool);
        Fatal(parg->sz, 0x463);
    }
    MOD* pmod = PmodPreprocessFile(parg, pimage->plibCmdLine, pimage, NULL);
    if (pmod != NULL) {
        pmod->GetCOFFObj(pimage);
        ::BuildExternalSymbolTable(pimage, NULL, pmod, 0);
    }
}

// free a singly linked list whose nodes chain through +4
static void FreeList(void** pphead)
{
    void* pv = *pphead;
    while (pv != NULL) {
        void* pvNext = *(void**)((char*)pv + 4);
        HeapFree(Heap::hheap, 0, pv);
        pv = pvNext;
    }
}

// @ 0x477570
// regs: eax = this
// Rebuild the external symbol table from scratch (after the CIL modules were compiled) and re-point every LEXT, the
// entry point, and drop the per-module lists
void IMAGE::ResetExternalSymbolTable(void)
{
    ST* pstOld = pst;
    ST* pstNew;
    bool fNew;
    InitExternalSymbolTable(&pstNew, 0, 0);
    for (LEXT* plext = plextFirst; plext != NULL; plext = plext->plextNext)
        plext->pext = pstNew->LookupExternSz(pstOld->pbStrings + plext->pext->ibName, &fNew, 0);
    if (pextEntry != NULL)
        pextEntry = pstNew->LookupExternSz(pstOld->pbStrings + pextEntry->ibName, &fNew, 0);
    FreeExternalSymbolTable(&pst);
    pst = pstNew;
    for (LIB* plib = plibFirst; plib != NULL; plib = plib->plibNext) {
        for (MOD* pmod = plib->pmodFirst; pmod != NULL; pmod = pmod->pmodNext) {
            if (!(pmod->flags & 0x800)) {
                FreeList(&pmod->plist7c);  pmod->plist7c = NULL;
                FreeList(&pmod->plist80);  pmod->plist80 = NULL;
                FreeList(&pmod->plist84);  pmod->plist84 = NULL;
                pmod->pv88 = NULL;
                pmod->pv8c = NULL;
            }
        }
    }
    if (g_pmodCIL != NULL) {
        FreeList(&g_pmodCIL->plist7c);  g_pmodCIL->plist7c = NULL;
        FreeList(&g_pmodCIL->plist80);  g_pmodCIL->plist80 = NULL;
        FreeList(&g_pmodCIL->plist84);  g_pmodCIL->plist84 = NULL;
        g_pmodCIL->pv88 = NULL;
        g_pmodCIL->pv8c = NULL;
    }
}

// @ 0x477760
void __stdcall InitPconPmodMap(void)
{
    unsigned long c;
    ComCall1<long>(g_pmodCIL->pobj, 4, &c);                         // number of contributions of the CIL object
    unsigned long cGrown = c * 3 / 2;
    if (c <= cGrown)
        c = cGrown;
    g_pmpCILPconPmod = new MapConMod(c);
}

// @ 0x477800
// regs: edi = this
// Read the symbols of every module into the external symbol table; the CIL module is written out first when
// /LTCG:OUT or a meta object was asked for, the .pgd is converted when PGO is on
void IMAGE::BuildExternalSymbolTable(void)
{
    for (unsigned long i = 0; i < cpmod; i++) {
        MOD* pmod = rgpmod[i];
        pmod->GetCOFFObj(this);
        if (!(pmod->flags & 0x800)) {
            ::BuildExternalSymbolTable(this, NULL, pmod, 0);
            if (pmod->fPersist == 0)
                ComCall1<long>(pmod->pobj, 4, 1);
            else
                ComCall0<long>(pmod->pobj, 5);
        }
    }
    if (g_pmodCIL != NULL) {
        void* pobjf = NULL;
        if (g_szLTCGOutFilename != NULL || g_szLTCGMetaOutSuffix != NULL || g_nlLTCGMetaOutFilenames.c != 0)
            pobjf = g_pmodCIL->pobj;
        g_pmodCIL->GetCOFFObj(this);
        if (g_szLTCGOutFilename != NULL)
            WriteLTCGObject(g_szLTCGOutFilename, (IObjFile2*)pobjf, (ICOFFObj*)g_pmodCIL->pobj, false, NULL);
        if (g_szLTCGMetaOutSuffix != NULL || g_nlLTCGMetaOutFilenames.c != 0)
            WriteLTCGMetaObject(g_szLTCGOutFilename, (IObjFile2*)pobjf, (ICOFFObj*)g_pmodCIL->pobj,
                                &g_nlLTCGMetaOutFilenames, g_szLTCGMetaOutSuffix);
        InitPconPmodMap();
        ::BuildExternalSymbolTable(this, NULL, g_pmodCIL, 0);
        if (g_pmodCIL->fPersist == 0)
            ComCall1<long>(g_pmodCIL->pobj, 4, 1);
        else
            ComCall0<long>(g_pmodCIL->pobj, 5);
    }
    if (g_szPGD != NULL && (dwFlags200 & 0x200000))
        ProcessPGDFile(this, false);
    ResolveExternalsInLibs(true, false);
}

// @ 0x477950
// regs: eax = sz
void __stdcall SetLTCGBE(const wchar_t* sz)
{
    wcsncpy_s(s_szAltBE, 0x104, sz, _TRUNCATE);
}

// @ 0x477970
// Remember that pcon (a CIL contribution) wants debug info emitted for module pmod = (MOD*)qw
void __stdcall AddCILDeferredPCON(CON* pcon, unsigned __int64 qw)
{
    MOD* pmod = (MOD*)(unsigned long)qw;
    Array<CON*>* parr;
    if (!g_mpPmodRgpcon.map(pmod, &parr)) {
        parr = (Array<CON*>*)PvAllocInl(sizeof(Array<CON*>));
        parr->rg = NULL;
        parr->c = 0;
        parr->cAlloc = 0;
        g_mpPmodRgpcon.add(pmod, parr);
    }
    for (int i = (int)parr->c - 1; i >= 0; i--) {
        if (parr->rg[i] == pcon)
            return;
    }
    if (parr->c + 1 < 0x20000001 && parr->setSize(parr->c + 1))
        parr->rg[parr->c - 1] = pcon;
}

// @ 0x477a20
// regs: ebx = rg, edi = c
static void ReleaseAll(IObjectContrib** rg, unsigned long c)
{
    for (unsigned long i = 0; i < c; i++)
        ComRelease(rg[i]);
}

// @ 0x477a40
// Emit the debug info of one CIL module's contributions: types first, then symbols/line numbers and section
// contributions, then close the module's debug info
void __stdcall EmitCILDebugInfoMOD(IMAGE* pimage, IObjectContrib** rgpobjc, COMRefPtr<ICOFFSymTabRW>& rsym,
                                   MOD* pmod, Array<CON*>* parr)
{
    DBG_OpenMod(pmod, pimage);
    bool fTypes = false;
    for (unsigned long i = 0; i < parr->c; i++) {
        CON* pcon = parr->rg[i];
        if (pcon->pgrp == pgrpCvTypes || pcon->pgrp == pgrpCvPTypes)
            pcon->Pass2ReadWriteRawData(pimage, rgpobjc[pcon - pcon->pmod->rgcon], rsym, NULL, &fTypes);
    }
    for (unsigned long i = 0; i < parr->c; i++) {
        CON* pcon = parr->rg[i];
        if (pcon->pgrp != pgrpCvTypes && pcon->pgrp != pgrpCvPTypes) {
            IObjectContrib* pobjc = rgpobjc[pcon - pcon->pmod->rgcon];
            Pass2ReadWriteLineNumbersPCON(pimage, pobjc, pcon);
            SEC* psec;
            if (!(pcon->flags & 0x4000) && !(pcon->flags & 0x800) && pcon->ulEnd - pcon->dw1c != 0 &&
                (psec = pcon->pgrp->psec) != psecDebug && (!pimage->f162 || (pcon->flags & 0x2000))) {
                DBG_AddSecContribMod(psec->isec, pcon->rva - psec->rva, pcon->ulEnd - pcon->dw1c, pcon->flags, pcon->dw28, 0);
            }
            if (!fTypes && pcon->pgrp == pgrpCvSymbols) {
                if (!pimage->f150) {
                    pcon->Pass2ReadWriteRawData(pimage, pobjc, rsym, NULL, NULL);
                } else {
                    CV_DISCARDED_e e;
                    if (pcon->flags & 0x800) {
                        e = CV_DISCARDED_ICF;
                    } else if (!pimage->f162 || (pcon->flags & 0x2000)) {
                        pcon->Pass2ReadWriteRawData(pimage, pobjc, rsym, NULL, NULL);
                        continue;
                    } else {
                        e = CV_DISCARDED_REF;
                    }
                    if (pmod->fDiscarded)
                        pmod->EmitDiscardedSymbols(pobjc, pcon, e);
                }
            }
        }
    }
    if (!(pmod->flags & 0x400)) {
        if (ComCall0<int>(g_pdbMod, 16) == 0)
            DBG_CloseModError(pmod);
    }
    g_pdbMod = NULL;
    if (parr->rg != NULL)
        HeapFree(Heap::hheap, 0, parr->rg);
    HeapFree(Heap::hheap, 0, parr);
}

// @ 0x477c50
// Emit debug info for the CIL modules recorded by AddCILDeferredPCON: the module with the types first (and its
// entry removed), then the others
void __stdcall EmitCILDebugInfo(IMAGE* pimage)
{
    EnumMap<MOD*, Array<CON*>*, LHash> en(g_mpPmodRgpcon);
    if (!en.next())
        return;
    en.i = -1;
    void* pobj = g_pmodCIL->pobj;
    unsigned long ccon = 0;
    if (ComCall1<long>(pobj, 9, &ccon) < 0)
        g_pmodCIL->Fatal(0x4d4);
    unsigned long cobj = g_pmodCIL->ccon;
    IObjectContrib** rgpobjc = (IObjectContrib**)PvAllocInl(cobj * sizeof(IObjectContrib*));
    ComCall0<long>(pobj, 5);
    COMRefPtr<ICOFFSymTabRW> rsym;
    rsym.p = NULL;
    if (ComCall3<long>(pobj, 3, cobj, rgpobjc, &rsym.p) < 0 || cobj != ccon)
        g_pmodCIL->Fatal(0x4d4);
    unsigned long cobjGot;
    if (ComCall1<long>(pobj, 14, &cobjGot) < 0) {
        ReleaseAll(rgpobjc, cobj);
        g_pmodCIL->Fatal(0x4d3);
    }
    while (en.next()) {                                             // the module holding the types goes first
        MOD* pmod = en.pmap->rgKey.rg[en.i];
        Array<CON*>* parr = en.pmap->rgVal.rg[en.i];
        for (unsigned long i = 0; i < parr->c; i++) {
            if (parr->rg[i]->pgrp == pgrpCvPTypes) {
                EmitCILDebugInfoMOD(pimage, rgpobjc, rsym, pmod, parr);
                g_mpPmodRgpcon.remove(pmod);
                break;
            }
        }
    }
    en.i = -1;
    while (en.next())
        EmitCILDebugInfoMOD(pimage, rgpobjc, rsym, en.pmap->rgKey.rg[en.i], en.pmap->rgVal.rg[en.i]);
    ReleaseAll(rgpobjc, cobjGot);
    if (rsym.p != NULL)
        ComRelease(rsym.p);
}

// ===================================================================================================================
// profile guided optimization (.pgd) bookkeeping
// ===================================================================================================================

// @ 0x477ea0
// regs: esi = sz
// Append ` "sz"` to the buffered link command line that AddPogoLinkInfo stores in the .pgd
void __stdcall AppendPogoLinkInfo(const wchar_t* sz)
{
    s_bufPogoArgs.Append((unsigned char*)L" ", 2, NULL);
    s_bufPogoArgs.Append((unsigned char*)L"\"", 2, NULL);
    s_bufPogoArgs.Append((unsigned char*)sz, (long)(wcslen(sz) * 2), NULL);
    s_bufPogoArgs.Append((unsigned char*)L"\"", 2, NULL);
}

#define POGO_FATAL(msg) Fatal(NULL, (msg), g_szPGD, PogoDbGetErrorText(PogoDbGetLastError()))

// @ 0x477f10
// Write the link information (cwd, command line, the library list) into the .pgd, followed by the object file times
void __stdcall AddPogoLinkInfo(IMAGE* pimage)
{
    wchar_t szCwd[0x104], szOutFull[0x104], szLib[0x104], szPgdFull[0x104];
    if (_wgetcwd(szCwd, 0x104) == NULL)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    unsigned long cbCwd = (unsigned long)(wcslen(szCwd) * 2 + 2);
    if (_wfullpath(szOutFull, OutFilename, 0x104) == NULL)
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    Buffer bufLibs;
    bufLibs.Append((unsigned char*)L"", 0, NULL);
    unsigned long cbCmd = (unsigned long)(wcslen(_wpgmptr) * 2 + 4) - (unsigned long)s_bufPogoArgs.pbBase + (unsigned long)s_bufPogoArgs.pbCur;
    for (LIB* plib = pimage->plibFirst; plib != NULL; plib = plib->plibNext) {
        if (!(plib->flags & 4) && plib != plibCmdLineObjs) {
            _wfullpath(szLib, plib->szName, 0x104);
            bufLibs.Append((unsigned char*)szLib, (long)(wcslen(szLib) * 2), NULL);
            bufLibs.Append((unsigned char*)L";", 2, NULL);
        }
    }
    bufLibs.Append((unsigned char*)L"", 2, NULL);
    unsigned long cbLibs = (unsigned long)(bufLibs.pbCur - bufLibs.pbBase);
    unsigned long cb = cbCmd + cbLibs + 0x18 + cbCwd;
    LinkInfoW* pli = (LinkInfoW*)PvAllocInl(cb);
    pli->cb = cb;
    pli->ver = 2;
    pli->ichCwd = 0xc;
    pli->ichCmd = (cbCwd + 0x1a) >> 1;
    pli->ichLibs = (cbCmd + 0x18 + cbCwd) >> 1;
    wcscpy_s((wchar_t*)((char*)pli + 0x18), cbCwd >> 1, szCwd);
    wchar_t* szCmd = (wchar_t*)((char*)pli + pli->ichCmd * 2);
    wcscpy_s(szCmd, cbCmd >> 1, L"\"");
    wcscat_s(szCmd, cbCmd >> 1, _wpgmptr);
    wcscat_s(szCmd, cbCmd >> 1, L"\"");
    wcscat_s(szCmd, cbCmd >> 1, (const wchar_t*)s_bufPogoArgs.pbBase);
    wcscpy_s((wchar_t*)((char*)pli + pli->ichLibs * 2), cbLibs >> 1, (const wchar_t*)bufLibs.pbBase);
    wchar_t* szOut = wcsstr(szCmd, L"out:");
    pli->ichOut = (szOut == NULL) ? 0 : (unsigned long)(szOut - szCmd) + 4;
    if (_wfullpath(szPgdFull, g_szPGD, 0x104) == NULL)
        Fatal(NULL, 0x450, g_szPGD);
    if (!PogoDbOpen(szPgdFull, 7, pimage->f155 != 0))
        POGO_FATAL(0x4f1);
    if (!PogoDbWriteLinkInfo(pli))
        POGO_FATAL(0x4f1);
    HeapFree(Heap::hheap, 0, pli);
    AddPogoFileInfo(pimage);
    if (!PogoDbClose())
        POGO_FATAL(0x4f1);
}

// @ 0x478340
// Record every input object (modules, then the other command line objects and the .def file) and its file time
void __stdcall AddPogoFileInfo(IMAGE* pimage)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!PogoDbWriteObjectInfoStart())
        POGO_FATAL(0x4f1);
    LIB* plibCmd = pimage->plibCmdLine;
    MOD* pmod = NULL;
    for (;;) {
        if (plibCmd != NULL)
            pmod = (pmod == NULL) ? plibCmd->pmodFirst : pmod->pmodNext;
        if (pmod == NULL)
            break;
        const wchar_t* szFile = pmod->szFileName;
        if (wcscmp(szFile, g_szPGD) != 0) {                         // not the .pgd's own object
            if (!GetFileAttributesExW(szFile, GetFileExInfoStandard, &fad))
                Fatal(NULL, 0x450, szFile);
            pmod->ftLow = fad.ftLastWriteTime.dwLowDateTime;
            pmod->ftHigh = fad.ftLastWriteTime.dwHighDateTime;
            unsigned long dw = 0;
            if (!(pmod->flags & 0x40))
                ComCall1<long>(pmod->pobj, 6, &dw);
            if (!PogoDbWriteObjectInfo(pmod->szFileName, dw, 0, fad.ftLastWriteTime.dwLowDateTime, fad.ftLastWriteTime.dwHighDateTime))
                POGO_FATAL(0x4f1);
        }
    }
    LIB* plib = NULL;
    for (;;) {
        LIB* plibNext = (plib == NULL) ? pimage->plibFirst : plib->plibNext;
        if (plibNext == NULL) {
            if (DefFilename != NULL) {
                if (!GetFileAttributesExW(DefFilename, GetFileExInfoStandard, &fad))
                    Fatal(NULL, 0x450, DefFilename);
                if (!PogoDbWriteObjectInfo(DefFilename, 0, 0, fad.ftLastWriteTime.dwLowDateTime, fad.ftLastWriteTime.dwHighDateTime))
                    POGO_FATAL(0x4f1);
            }
            if (!PogoDbWriteObjectInfoEnd())
                POGO_FATAL(0x4f1);
            return;
        }
        plib = plibNext;
        if (plib->flags & 0x10)
            continue;
        if (!GetFileAttributesExW(plib->szName, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, plib->szName);
        plib->ftLow = fad.ftLastWriteTime.dwLowDateTime;
        plib->ftHigh = fad.ftLastWriteTime.dwHighDateTime;
        if (!PogoDbWriteObjectInfo(plib->szName, 0, 0, fad.ftLastWriteTime.dwLowDateTime, fad.ftLastWriteTime.dwHighDateTime))
            POGO_FATAL(0x4f1);
    }
}

// @ 0x478580
tagPGDOBJECTRECORD* __stdcall PPGDObjRecFromSz(const wchar_t* sz)
{
    for (unsigned long i = 0; i < g_rgObjRecPGO.c; i++) {
        if (lstrcmpiW(g_rgObjRecPGO.rg[i].szName, sz) == 0)
            return &g_rgObjRecPGO.rg[i];
    }
    return NULL;
}

// @ 0x4785e0
void __stdcall FreePGDObjRec(void)
{
    for (unsigned long i = 0; i < g_rgObjRecPGO.c; i++)
        HeapFree(Heap::hheap, 0, g_rgObjRecPGO.rg[i].szName);
    if (g_rgObjRecPGO.rg != NULL) {
        HeapFree(Heap::hheap, 0, g_rgObjRecPGO.rg);
        g_rgObjRecPGO.rg = NULL;
    }
    g_rgObjRecPGO.c = 0;
    g_rgObjRecPGO.cAlloc = 0;
}

// @ 0x478650
// regs: ebx = pimage
// A /LTCG:PGO link: every input must have the file time the profile was recorded with
void __stdcall VerifyPogoFileTimes(IMAGE* pimage)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!g_fLTCG || g_fForcePGORepro || (pimage->fFlags18c & 4))
        return;
    MOD* pmod = NULL;
    for (;;) {
        if (pimage->plibCmdLine != NULL)
            pmod = (pmod == NULL) ? pimage->plibCmdLine->pmodFirst : pmod->pmodNext;
        if (pmod == NULL)
            break;
        if (g_szPGD != NULL && wcscmp(pmod->szFileName, g_szPGD) == 0)
            continue;
        const wchar_t* szFile = pmod->szFileName;
        if (!GetFileAttributesExW(szFile, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, szFile);
        pmod->ftLow = fad.ftLastWriteTime.dwLowDateTime;
        pmod->ftHigh = fad.ftLastWriteTime.dwHighDateTime;
        tagPGDOBJECTRECORD* prec = PPGDObjRecFromSz(pmod->szFileName);
        if (prec == NULL)
            pmod->Fatal(0x4fd);
        if (prec->ftLow != pmod->ftLow || prec->ftHigh != pmod->ftHigh)
            pmod->Fatal(0x4f6);
    }
    LIB* plib = NULL;
    for (;;) {
        LIB* plibNext = (plib == NULL) ? pimage->plibFirst : plib->plibNext;
        if (plibNext == NULL)
            break;
        plib = plibNext;
        if (plib->flags & 0x18)
            continue;
        if (!GetFileAttributesExW(plib->szName, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, plib->szName);
        plib->ftLow = fad.ftLastWriteTime.dwLowDateTime;
        plib->ftHigh = fad.ftLastWriteTime.dwHighDateTime;
        tagPGDOBJECTRECORD* prec = PPGDObjRecFromSz(plib->szName);
        if (prec == NULL)
            Fatal(plib->szName, 0x4fd, plib->szName);
        if (prec->ftLow != plib->ftLow || prec->ftHigh != plib->ftHigh)
            Fatal(plib->szName, 0x4f6);
    }
    if (DefFilename != NULL) {
        if (!GetFileAttributesExW(DefFilename, GetFileExInfoStandard, &fad))
            Fatal(NULL, 0x450, DefFilename);
        tagPGDOBJECTRECORD* prec = PPGDObjRecFromSz(DefFilename);
        if (prec == NULL)
            Fatal(DefFilename, 0x4fd, DefFilename);
        if (prec->ftLow != fad.ftLastWriteTime.dwLowDateTime || prec->ftHigh != fad.ftLastWriteTime.dwHighDateTime)
            Fatal(DefFilename, 0x4f6);
    }
}

// append a node (a copy of sz as both the argument and its replacement) to a PGO argument list
static void AddPgoArg(NAME_LIST* pnl, wchar_t* sz)
{
    ARGUMENT_LIST* parg = (ARGUMENT_LIST*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(ARGUMENT_LIST));
    if (parg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    parg->dw0 = 0;
    parg->sz = sz;
    parg->szOut = sz;
    ARGUMENT_LIST* pFirst = parg;
    if (pnl->pFirst != NULL) {
        pnl->pLast->pnext = parg;
        pFirst = pnl->pFirst;
    }
    pnl->pFirst = pFirst;
    pnl->c++;
    pnl->pLast = parg;
    if (pargFirst == NULL)
        pargFirst = parg;
}

static void FreeArgList(NAME_LIST* pnl)
{
    if (pnl->c != 0) {
        ARGUMENT_LIST* parg = pnl->pFirst;
        while (parg != NULL) {
            ARGUMENT_LIST* pargNext = parg->pnext;
            HeapFree(Heap::hheap, 0, parg);
            parg = pargNext;
        }
        pnl->c = 0;
        pnl->pLast = NULL;
        pnl->pFirst = NULL;
    }
}

// @ 0x478850
// Compare the command line recorded in the .pgd with this one: switches not allowed to differ and inputs that are
// missing are errors (/LTCG:PGO); /LTCG:PGU may add inputs. The recorded lists then replace the current ones.
void __stdcall CheckPogoCommandLine(LinkInfoW* pli)
{
    if (g_fForcePGORepro)
        return;
    if (pli->ver != 2)
        Fatal(NULL, 0x4f3, g_szPGD);
    Array<wchar_t*> rgszArg;
    rgszArg.rg = NULL; rgszArg.c = 0; rgszArg.cAlloc = 0;
    wchar_t* pch = (wchar_t*)((char*)pli + pli->ichCmd * 2);
    char* pbEnd1 = (char*)pli + pli->cb;
    char* pbEnd2 = (char*)pli + pli->ichLibs * 2;
    while (pch != NULL && (char*)pch < pbEnd1 && (char*)pch < pbEnd2) {
        wchar_t* pq = wcschr(pch + 1, L'"');                        // each argument is quoted
        if (pq == NULL)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        *pq = 0;
        if (rgszArg.setSize(rgszArg.c + 1))
            rgszArg.rg[rgszArg.c - 1] = pch + 1;
        pch = pq + 2;
    }
    ParseCommandLine((int)rgszArg.c, rgszArg.rg, NULL, NULL, true);

    ARGUMENT_LIST* parg = SwitchArguments.pFirst;
    for (unsigned long i = 0; i < SwitchArguments.c; i++, parg = parg->pnext) {
        if (PargFindSz(parg->sz, &SwitchArgumentsPGO) == NULL) {
            if (bsearch(parg->sz, g_rgszPgoSwitches, 28, sizeof(wchar_t*), PgoAllowSwitchCmp) == NULL)
                Fatal(NULL, 0x4f4);
            AddArgumentToList(NULL, &SwitchArgumentsPGO, parg->sz, parg->sz);
        }
    }
    parg = FilenameArguments.pFirst;
    for (unsigned long i = 0; i < FilenameArguments.c; i++, parg = parg->pnext) {
        ARGUMENT_LIST* pargPgo = FilenameArgumentsPGO.pFirst;
        unsigned long j;
        for (j = 0; j < FilenameArgumentsPGO.c; j++, pargPgo = pargPgo->pnext) {
            if (lstrcmpiW(parg->sz, pargPgo->sz) == 0)
                break;
        }
        if (j >= FilenameArgumentsPGO.c) {
            if (!g_fPGU)
                Fatal(NULL, 0x4f5, parg->sz);
            AddPgoArg(&FilenameArgumentsPGO, parg->sz);
        }
    }
    parg = ObjectFilenameArguments.pFirst;
    for (unsigned long i = 0; i < ObjectFilenameArguments.c; i++, parg = parg->pnext) {
        ARGUMENT_LIST* pargPgo = ObjectFilenameArgumentsPGO.pFirst;
        unsigned long j;
        for (j = 0; j < ObjectFilenameArgumentsPGO.c; j++, pargPgo = pargPgo->pnext) {
            if (lstrcmpiW(parg->sz, pargPgo->sz) == 0)
                break;
        }
        if (j >= ObjectFilenameArgumentsPGO.c) {
            if (!g_fPGU)
                Fatal(NULL, 0x4f5, parg->sz);
            AddPgoArg(&FilenameArgumentsPGO, parg->sz);
        }
    }
    parg = ArchiveFilenameArguments.pFirst;
    for (unsigned long i = 0; i < ArchiveFilenameArguments.c; i++, parg = parg->pnext) {
        ARGUMENT_LIST* pargPgo = ArchiveFilenameArgumentsPGO.pFirst;
        unsigned long j;
        for (j = 0; j < ArchiveFilenameArgumentsPGO.c; j++, pargPgo = pargPgo->pnext) {
            if (lstrcmpiW(parg->sz, pargPgo->sz) == 0)
                break;
        }
        if (j >= ArchiveFilenameArgumentsPGO.c) {
            if (!g_fPGU)
                Fatal(NULL, 0x4f5, parg->sz);
            AddPgoArg(&FilenameArgumentsPGO, parg->sz);
        }
    }
    FreeArgList(&SwitchArguments);
    parg = SwitchArgumentsPGO.pFirst;                                // the recorded switches (but the -pgi family) replace them
    for (unsigned long i = 0; i < SwitchArgumentsPGO.c; i++, parg = parg->pnext) {
        if (_wcsicmp(parg->sz, L"pgi") != 0 && _wcsicmp(parg->sz, L"ltcg:pgi") != 0 &&
            _wcsicmp(parg->sz, L"ltcg:pginstrument") != 0) {
            AddPgoArg(&SwitchArguments, SzDup(parg->sz));
        }
    }
    FreeArgList(&FilenameArguments);
    AppendList(FilenameArgumentsPGO, &FilenameArguments);
    FreeArgList(&ObjectFilenameArguments);
    AppendList(ObjectFilenameArgumentsPGO, &ObjectFilenameArguments);
    FreeArgList(&ArchiveFilenameArguments);
    AppendList(ArchiveFilenameArgumentsPGO, &ArchiveFilenameArguments);
}

// @ 0x478ef0
// Open the .pgd (named, defaulted, or derived from the first non-archive input), check the recorded command line
// and load the recorded object list
void __stdcall ReadPogoLinkInfo(void)
{
    wchar_t szFull[0x104];
    if (g_szPGD == NULL) {
        if (g_szDefaultPGD != NULL) {
            g_szPGD = g_szDefaultPGD;
        } else {
            ARGUMENT_LIST* parg = FilenameArguments.pFirst;
            for (unsigned long i = 0; i < FilenameArguments.c; i++, parg = parg->pnext) {
                int fd = FileOpen(parg->sz, 0, 0, 0);
                bool fArchive = IsArchiveFile(fd);
                FileClose(fd, false);
                if (!fArchive) {                                    // <first object's name>.pgd
                    wchar_t szName[0x110];
                    _wsplitpath_s(parg->sz, NULL, 0, NULL, 0, szName, 0x110, NULL, 0);
                    wcscat(szName, L".pgd");
                    g_szPGD = SzDup(szName);
                    break;
                }
            }
        }
    }
    if (_wfullpath(szFull, g_szPGD, 0x104) == NULL)
        Fatal(NULL, 0x450, g_szPGD);
    if (!PogoDbOpen(szFull, 6, g_fLTCG))
        Fatal(NULL, 0x4f2, g_szPGD, PogoDbGetErrorText(PogoDbGetLastError()));
    LinkInfoW* pli;
    if (!PogoDbReadLinkInfo(&pli))
        Fatal(NULL, 0x4f2, g_szPGD, PogoDbGetErrorText(PogoDbGetLastError()));
    CheckPogoCommandLine(pli);
    PogoDbFreeLinkInfo(pli);
    for (tagPGDOBJECTRECORD* prec = PogoDbReadObjectInfo(NULL); prec != NULL; prec = PogoDbReadObjectInfo(prec)) {
        prec->szName = SzDup(prec->szName);
        if (g_rgObjRecPGO.setSize(g_rgObjRecPGO.c + 1))
            g_rgObjRecPGO.rg[g_rgObjRecPGO.c - 1] = *prec;
    }
    if (!PogoDbClose())
        Fatal(NULL, 0x4f1, g_szPGD, PogoDbGetErrorText(PogoDbGetLastError()));
}

// @ 0x4791d0
// Merge the .pgd's data with pgomgr.exe /merge after a profile run
void __stdcall PogoOpt(void)
{
    if (g_fNoPogoOpt)
        return;
    const wchar_t* rgszArg[5];
    rgszArg[0] = L"pgomgr";
    rgszArg[1] = L"/merge";
    int c = 2;
    if (!g_fVerbose)
        rgszArg[c++] = L"/nologo";
    size_t cch = wcslen(g_szPGD) + 3;
    wchar_t* szPgdArg = (wchar_t*)PvAllocInl(cch * 2);
    _swprintf_c(szPgdArg, cch, L"\"%s\"", g_szPGD);
    rgszArg[c] = szPgdArg;
    rgszArg[c + 1] = NULL;
    if (g_fVerbose) {
        StdOutPutc(L'\n');
        Message(0x2347, L"PGOMGR.EXE");
        PrintCommandLine(rgszArg);
    }
    fflush(NULL);
    wchar_t szDrive[4], szDir[0x100], szExe[0x104];
    _wsplitpath_s(_wpgmptr, szDrive, 3, szDir, 0x100, NULL, 0, NULL, 0);
    _wmakepath_s(szExe, 0x104, szDrive, szDir, L"pgomgr", L".exe");
    void* pvOld;
    int fRedir = 0;
    if (pfnWow64DisableWow64FsRedirection != NULL)
        fRedir = pfnWow64DisableWow64FsRedirection(&pvOld);
    int rc;
    const wchar_t* szTool;
    if (_waccess(szExe, 0) == 0) {
        rc = _wspawnv(_P_WAIT, szExe, rgszArg);
        szTool = szExe;
    } else {
        rc = _wspawnvp(_P_WAIT, L"pgomgr.exe", rgszArg);
        szTool = L"pgomgr.exe";
    }
    if (fRedir)
        pfnWow64RevertWow64FsRedirection(pvOld);
    if (rc != 0) {
        if (rc == -1)
            Fatal(NULL, 0x486, szTool);
        Fatal(NULL, 0x4fa);
    }
    HeapFree(Heap::hheap, 0, szPgdArg);
    if (szReproDir != NULL)
        CopyFileToReproDir(g_szPGD, L"/pgd:", NULL, NULL, false);
}

// ===================================================================================================================
// CFileIO: IFileIO over a link.exe file handle (bufio.obj)
// ===================================================================================================================

// @ 0x479400
// regs: esi = this
CFileIO::~CFileIO()
{
    if (fd != -1) {
        FileClose(fd, true);
        fd = -1;
    }
}

// @ 0x479420
// Read cb bytes at ib: the file must already be there (seek lands on ib) and long enough
long CFileIO::Read(long ib, void* pv, unsigned int cb)
{
    unsigned long dwErr = 0;
    if (FileSeekSetInl(fd, ib, &dwErr) != ib)
        return (long)0x80004005;                                    // E_FAIL
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    long ibCur = (pfi->flags & 8) ? pfi->ibCur : *(long*)(*(char**)((char*)pfi + 0x20) + 0xc);
    if ((long)(ibCur + cb) > FileLength(fd))
        return (long)0x80004005;
    if (fCtrlCSignal)
        BadExitCleanup();
    if (rgpfi[fd]->flags & 8)
        MappedRead(rgpfi[fd], pv, cb);
    else
        BufferedRead(rgpfi[fd], pv, cb);
    return 0;
}

// @ 0x479540
long CFileIO::Write(long ib, const void* pv, unsigned int cb)
{
    unsigned long dwErr = 0;
    if (FileSeekSetInl(fd, ib, &dwErr) != ib)
        return (long)0x80004005;
    if (fCtrlCSignal)
        BadExitCleanup();
    unsigned long cbWritten;
    if (rgpfi[fd]->flags & 8)
        cbWritten = MappedWrite(rgpfi[fd], pv, cb);
    else
        cbWritten = BufferedWrite(rgpfi[fd], pv, cb);
    return (cbWritten != cb) ? (long)0x80004005 : 0;
}

// ===================================================================================================================
// the .ltcgnfo object
// ===================================================================================================================

// @ 0x479640
// Build the .ltcgnfo section: u32 count of modules, then per contribution of the CIL object the index of its module
// and the index of the contribution's module in the unique module list, then the module names (utf-8)
bool __stdcall GenerateLTCGInfo(ICOFFObj* pcoff, Buffer& buf)
{
    Array<MOD*> rgpmod;                                             // the unique modules, in first use order
    rgpmod.rg = NULL; rgpmod.c = 0; rgpmod.cAlloc = 0;
    MapModUl mpMod(0);
    unsigned long c1, c2;
    if (ComCall1<long>(pcoff, 4, &c1) < 0)
        Fatal(NULL, 0x4d4);
    if (ComCall1<long>(pcoff, 7, &c2) < 0)
        Fatal(NULL, 0x4d3);
    if (!mpMod.add(g_pmodCIL, 0xffffffff))
        Fatal(NULL, LNK_OUTOFMEMORY);
    long cbTables = (long)((c2 + c1) * 4 + 4);
    if (cbTables < 0)
        Fatal(NULL, LNK_OUTOFMEMORY);
    if (cbTables > buf.pbEnd - buf.pbCur + (long)buf.pbBase && !buf.grow(cbTables))
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long* pulHdr = (unsigned long*)buf.pbCur;              // [count][c1 module slots][c2 slots, -1 filled]
    buf.pbCur += cbTables;
    unsigned long* rgulA = pulHdr + 1;
    unsigned long* rgulB = rgulA + c1;
    memset(rgulB, 0xff, c2 * 4);
    unsigned long i;
    for (i = 0; i < c1; i++) {
        void* pcontrib;
        if (ComCall2<long>(pcoff, 10, i + 1, &pcontrib) < 0)
            Fatal(NULL, 0x4d3);
        MOD* pmod = g_pmodCIL;
        unsigned __int64 qw;
        if (ComCall1<long>(pcontrib, 15, &qw) >= 0 && qw != 0)
            pmod = (MOD*)(unsigned long)qw;
        if (!mpMod.map(pmod, &rgulA[i])) {
            rgulA[i] = rgpmod.c;
            if (!rgpmod.append(pmod) || !mpMod.add(pmod, rgulA[i]))
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
        ComRelease(pcontrib);
    }
    void* pcontribs;
    if (ComCall1<long>(pcoff, 13, &pcontribs) < 0)
        Fatal(NULL, 0x4d3);
    void* penum;
    if (ComCall1<long>(pcontribs, 7, &penum) < 0)
        Fatal(NULL, 0x4d3);
    void* pcontrib = NULL;
    unsigned long cFetched;
    for (;;) {
        if (pcontrib != NULL) {
            ComRelease(pcontrib);
            pcontrib = NULL;
        }
        if (ComCall3<long>(penum, 3, 1, &pcontrib, &cFetched) < 0 || pcontrib == NULL)
            break;
        unsigned long idx;
        if (ComCall1<long>(pcontrib, 5, &idx) < 0 || idx >= c2)
            Fatal(NULL, 0x4d3);
        MOD* pmod = g_pmodCIL;
        unsigned __int64 qw;
        if (ComCall1<long>(pcontrib, 9, &qw) >= 0 && qw != 0)
            pmod = (MOD*)(unsigned long)qw;
        unsigned long iMod;
        if (mpMod.map(pmod, &iMod)) {
            rgulB[idx] = iMod;
        } else {
            rgulB[idx] = rgpmod.c;
            if (!rgpmod.append(pmod) || !mpMod.add(pmod, rgulA[idx]))
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
    }
    *pulHdr = rgpmod.c;
    unsigned long* rgibName = (unsigned long*)buf.pbCur;            // offsets of the names, then the names
    long cbOffsets = (long)(rgpmod.c * 4 + 4);
    if (cbOffsets < 0 || (cbOffsets > buf.pbEnd - buf.pbCur + (long)buf.pbBase && !buf.grow(cbOffsets)) ||
        !buf.Reserve(cbOffsets, NULL))
        Fatal(NULL, LNK_OUTOFMEMORY);
    unsigned long ib = 0;
    for (i = 0; i < rgpmod.c; i++) {
        rgibName[i] = ib;
        MOD* pmod = rgpmod.rg[i];
        const wchar_t* szName = (pmod->plib->flags & 0x10) ? pmod->szMemberName : pmod->plib->szName;
        char* szUtf8 = SzUtf8Dup(szName);
        unsigned long cb = (unsigned long)strlen(szUtf8) + 1;
        if (cb > 0x7fffffff || !buf.Append((unsigned char*)szUtf8, (long)cb, NULL))
            Fatal(NULL, LNK_OUTOFMEMORY);
        HeapFree(Heap::hheap, 0, szUtf8);
        ib += cb;
    }
    rgibName[i] = ib;
    ComRelease(penum);
    ComRelease(pcontribs);
    ComRelease(pcoff);
    if (rgpmod.rg != NULL)
        HeapFree(Heap::hheap, 0, rgpmod.rg);
    return true;
}

// @ 0x479b70
// regs: esi = szName
// Write the CIL object (/LTCG:OUT): with fMeta the caller's buffer becomes a .drectve section, else .ltcgnfo is generated
void __stdcall WriteLTCGObject(const wchar_t* szName, IObjFile2* pobjf, ICOFFObj* pcoff, bool fMeta, Buffer* pbuf)
{
    CFileIO fio;
    Buffer buf;
    SectionInfo si;
    si.dwFlags = 0x100a00;
    if (fMeta) {
        long cb = (long)(pbuf->pbCur - pbuf->pbBase);
        if (cb > 0) {
            si.szName = ".drectve";
            si.pb = pbuf->pbBase;
            si.cb = cb;
        }
    } else {
        si.szName = ".ltcgnfo";
        si.pb = NULL;
        si.cb = 0;
        if (!GenerateLTCGInfo(pcoff, buf)) {
            Warning(szName, 0x1094);
            return;
        }
    }
    fio.fd = FileOpen(szName, _O_BINARY | _O_CREAT | _O_RDWR | _O_TRUNC, _S_IREAD | _S_IWRITE, 0);
    if (WriteCoffObj(&fio, pobjf, pcoff, false, 0, &si) < 0)
        Warning(szName, 0x1094);
    if (fio.fd != -1) {
        FileClose(fio.fd, true);
        fio.fd = -1;
    }
}

// @ 0x479d30
// regs: ecx = pnl
// For every .cormeta section of the CIL object whose module came from an LTCG library write a meta object: named by
// the /LTCG:... list when the module's path is in it, else the module's path with the suffix appended
void __stdcall WriteLTCGMetaObject(const wchar_t* szOutDefault, IObjFile2* pobjf, ICOFFObj* pcoff, NAME_LIST* pnl,
                                   const wchar_t* szSuffix)
{
    void* pSecs;
    if (ComCall1<long>(pcoff, 9, &pSecs) < 0)
        Fatal(NULL, 0x4d4);
    void* psec = NULL;
    for (;;) {
        if (psec != NULL) {
            ComRelease(psec);
            psec = NULL;
        }
        unsigned long cFetched;
        if (ComCall3<long>(pSecs, 3, 1, &psec, &cFetched) != 0 || cFetched != 1)
            break;
        void* psym = NULL;
        if (ComCall1<long>(psec, 14, &psym) < 0)
            Fatal(NULL, 0x4d4);
        const char* szSecName;
        unsigned long dwName;
        if (ComCall2<long>(psym, 3, &szSecName, &dwName) < 0)
            Fatal(NULL, 0x4d4);
        if (memcmp(szSecName, ".cormeta", 9) == 0) {
            MOD* pmod = g_pmodCIL;
            unsigned __int64 qw;
            if (ComCall1<long>(psec, 15, &qw) >= 0 && qw != 0)
                pmod = (MOD*)(unsigned long)qw;
            if (pmod->plib->flags & 0x10) {
                const wchar_t* szModPath = (g_pmodCIL != pmod) ? pmod->szFileName : szOutDefault;
                wchar_t szFull[0x104];
                _wfullpath(szFull, szModPath, 0x104);
                const wchar_t* szOutPath = NULL;
                ARGUMENT_LIST* parg = pnl->pFirst;
                for (unsigned long j = 0; j < pnl->c; j++, parg = parg->pnext) {
                    if (lstrcmpiW(szFull, parg->sz) == 0) {
                        szOutPath = parg->szOut;
                        break;
                    }
                }
                if (szOutPath == NULL && szSuffix != NULL) {
                    wchar_t szDrive[4], szDir[0x100], szFName[0x100], szExt[0x100];
                    _wsplitpath_s(szModPath, szDrive, 3, szDir, 0x100, szFName, 0x100, szExt, 0x100);
                    wcsncat_s(szFName, 0x100, szSuffix, _TRUNCATE);
                    _wmakepath_s(szFull, 0x104, szDrive, szDir, szFName, szExt);
                    szOutPath = szFull;
                }
                if (szOutPath != NULL) {
                    SectionInfo si;
                    si.szName = szSecName;
                    void* pdata = NULL;
                    if (ComCall1<long>(psec, 4, &si.dwFlags) < 0)
                        Fatal(NULL, 0x4d4);
                    if (ComCall1<long>(psec, 9, &pdata) < 0)
                        Fatal(NULL, 0x4d4);
                    if (ComCall2<long>(pdata, 3, &si.pb, &si.cb) < 0)
                        Fatal(NULL, 0x4d4);
                    CFileIO fio;
                    fio.fd = FileOpen(szOutPath, _O_BINARY | _O_CREAT | _O_RDWR | _O_TRUNC, _S_IREAD | _S_IWRITE, 0);
                    if (WriteCoffObj(&fio, pobjf, NULL, false, 0, &si) < 0)
                        Warning(szOutPath, 0x1094);
                    if (fio.fd != -1) {
                        FileClose(fio.fd, true);
                        fio.fd = -1;
                    }
                    if (pdata != NULL)
                        ComRelease(pdata);
                }
            }
        }
        if (psym != NULL)
            ComRelease(psym);
    }
    if (psec != NULL)
        ComRelease(psec);
    if (pSecs != NULL)
        ComRelease(pSecs);
}

// ===================================================================================================================
// template members the compiler placed in this object (Map / Array / PvReallocEx instantiations)
// ===================================================================================================================

// every Map<K,V,H> destructor has the same body (free the four arrays) and folded into one function
#define MAP_DTOR_BODY \
    if (setDel.rg != NULL) HeapFree(Heap::hheap, 0, setDel.rg); \
    if (setLive.rg != NULL) HeapFree(Heap::hheap, 0, setLive.rg); \
    if (rgVal.rg != NULL) HeapFree(Heap::hheap, 0, rgVal.rg); \
    if (rgKey.rg != NULL) HeapFree(Heap::hheap, 0, rgKey.rg);

// @ 0x47a170
// regs: esi = this
template<> Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<unsigned long, unsigned int, RvaTargetHashClass>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<unsigned short*, unsigned char, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<CON*, CON*, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<CON*, MOD*, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<CON*, Array<unsigned int>*, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<CON*, const char*, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<EXTERNAL*, EXTERNAL*, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<EXTERNAL*, TKMOD, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<EXTERNAL*, WEAK_DEFAULT, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<EXTERNAL*, unsigned __int64, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<MOD*, unsigned long, LHash>::~Map() { MAP_DTOR_BODY }
// @ 0x47a170
template<> Map<MOD*, Array<CON*>*, LHash>::~Map() { MAP_DTOR_BODY }

// the "slot found" tail of add/transfer: clear the deleted bit, set the live bit (growing the set)
#define MAP_CLAIM_SLOT(i) \
    if ((i) < (setDel.cwords << 5)) \
        setDel.rg[(i) >> 5] &= ~(1 << ((i) & 0x1f)); \
    if (setLive.ensureRoomFor(i)) \
        setLive.rg[(i) >> 5] |= 1 << ((i) & 0x1f);

// @ 0x47a1d0
// regs: edi = this
template<> int Map<EXTERNAL*, unsigned __int64, LHash>::add(EXTERNAL* k, unsigned __int64 v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    MAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    grow();
    return 1;
}

// @ 0x47a2b0
// regs: eax = c, ecx = pv
template<> CON** __stdcall PvReallocEx<CON*>(CON** pv, unsigned int c)
{
    if (pv == NULL) {
        if (c >= 0x3fffffff)
            Fatal(NULL, LNK_OUTOFMEMORY);
        CON** p = (CON**)HeapAlloc(Heap::hheap, 0, c * sizeof(CON*));
        if (p == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        return p;
    }
    if (c >= 0x3fffffff)
        Fatal(NULL, LNK_OUTOFMEMORY);
    CON** p = (CON**)HeapReAlloc(Heap::hheap, 0, pv, c * sizeof(CON*));
    if (p == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    return p;
}

// @ 0x47a310
// regs: ebx = v, edi = k
template<> int Map<MOD*, Array<CON*>*, LHash>::add(MOD* k, Array<CON*>* v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    MAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    grow();
    return 1;
}

// @ 0x47a3d0
// regs: ecx = this
template<> int Map<MOD*, Array<CON*>*, LHash>::remove(MOD* k)
{
    unsigned int i;
    if (find(k, &i)) {
        if (i < (setLive.cwords << 5))
            setLive.rg[i >> 5] &= ~(1 << (i & 0x1f));
        if (setDel.ensureRoomFor(i))
            setDel.rg[i >> 5] |= 1 << (i & 0x1f);
        cUsed--;
    }
    return 1;
}

// @ 0x47a450
template<> int Array<tagPGDOBJECTRECORD>::setSize(unsigned int n)
{
    if (n > 0xffffffffU / sizeof(tagPGDOBJECTRECORD))
        return 0;
    tagPGDOBJECTRECORD* pNew = rg;
    unsigned long cNew = cAlloc;
    if (cAlloc < n) {
        unsigned long cGrown = cAlloc * 3 / 2;
        cNew = (n <= cGrown) ? cGrown : n;
        if (cNew > 0xffffffffU / sizeof(tagPGDOBJECTRECORD))
            cNew = 0xffffffffU / sizeof(tagPGDOBJECTRECORD);
        unsigned __int64 cb = (unsigned __int64)cNew * sizeof(tagPGDOBJECTRECORD);
        pNew = (tagPGDOBJECTRECORD*)HeapAlloc(Heap::hheap, 0, (cb >> 32) != 0 ? (SIZE_T)-1 : (SIZE_T)cb);
        if (pNew == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (rg != NULL) {
            for (unsigned long i = 0; i < c; i++)
                pNew[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cAlloc = cNew;
    rg = pNew;
    c = n;
    return 1;
}

// @ 0x47a550
// regs: eax = this, ecx = k
template<> int Map<MOD*, unsigned long, LHash>::map(MOD* k, unsigned long* pv) const
{
    unsigned int i;
    if (find(k, &i)) {
        *pv = rgVal.rg[i];
        return 1;
    }
    return 0;
}

// @ 0x47a590
// regs: eax = this
template<> int Map<MOD*, unsigned long, LHash>::add(MOD* k, unsigned long v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    MAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    grow();
    return 1;
}

// grow: once the live count reaches two thirds of the slots, rebuild into a map twice as big and swap
#define MAP_GROW_BODY(...) \
    cUsed++; \
    if (cUsed >= (rgKey.c * 2) / 3 + 1) { \
        MapT mpNew(cUsed); \
        unsigned long cNew = rgKey.c * 2; \
        if (0x20000000 < ((unsigned long)(((unsigned __int64)cNew * 0xaaaaaaabULL) >> 32) & 0xfffffffe) + 2 || \
            !mpNew.rgKey.setSize(cNew) || !mpNew.rgVal.setSize(cNew)) \
            return 0; \
        EnumMap<__VA_ARGS__> en(*this); \
        while (en.next()) { \
            if (!mpNew.transfer(rgKey.rg[en.i], &rgVal.rg[en.i])) \
                return 0; \
        } \
        swap(mpNew); \
    } \
    return 1;

// @ 0x47a650
template<> int Map<EXTERNAL*, unsigned __int64, LHash>::grow()
{
    typedef Map<EXTERNAL*, unsigned __int64, LHash> MapT;
    MAP_GROW_BODY(EXTERNAL*, unsigned __int64, LHash)
}

// @ 0x47a780
template<> int Map<MOD*, Array<CON*>*, LHash>::grow()
{
    typedef Map<MOD*, Array<CON*>*, LHash> MapT;
    MAP_GROW_BODY(MOD*, Array<CON*>*, LHash)
}

// @ 0x47a8b0
// regs: edi = this
template<> int Map<MOD*, unsigned long, LHash>::grow()
{
    typedef Map<MOD*, unsigned long, LHash> MapT;
    MAP_GROW_BODY(MOD*, unsigned long, LHash)
}

// @ 0x47a9e0
// regs: eax = this
template<> int Map<EXTERNAL*, unsigned __int64, LHash>::transfer(EXTERNAL* k, unsigned __int64* pv)
{
    unsigned int i;
    if (find(k, &i))
        return 0;
    MAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = *pv;
    grow();
    return 1;
}

// @ 0x47aa90
// regs: eax = this
template<> int Map<MOD*, Array<CON*>*, LHash>::transfer(MOD* k, Array<CON*>** pv)
{
    unsigned int i;
    if (find(k, &i))
        return 0;
    MAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = *pv;
    grow();
    return 1;
}
