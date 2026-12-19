// main.obj: the C front end's driver: DllMain, InvokeCompilerPassW, command-line pre-parse, init_main2/3, main_compile,
// shutdown paths (CleanupMemory, ErrorCleanup, Ctrl-C), SQM telemetry log and the small helpers around them.
// c1.dll 0x10a47ba0-0x10a4af30 (+ the .rdata/.data it owns), 42 rows. Status: src/c1/main.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
// c1.h's TokenStreamStack (just a Position) is too small for this module: rename it for the include, then declare the
// real class below (same trick as p0gettok.cpp).
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack
#include <new>
#include <wchar.h>
#include <share.h>
#include <fcntl.h>

#define C1_FILE "main.c"
#define MAIN_ICE(line) fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, line)

/* local declarations: to merge into the shared headers */

// ---- enums / small types
enum FPM { FPM_0 = 0, FPM_1 = 1, FPM_4 = 4 };
enum PchXState_t { PCHXSTATE_NONE = 0 };
enum OPTYPE { };
enum SSR_TYPE { };
enum warn_t { };
enum WarningNumber { };
enum ErrorNumber2 { };
enum PchDirKind_t { };
enum { ES_INIT = 1, ES_COMPILE = 3, ES_DONE = 5, ES_ABORT = 6, ES_FATAL = 7, ES_CLEANED = 8 };
#define ES(n) ((CompilerExecutionState_t)(n))

class Symbol_t;
class SymbolTableManager_t;
class Type_t;
class Token;
class TokenStream;
class MetaDataEmitter;
class SBREnabled;
class SBRDisabled;
class ILSink;
class NameMap;
struct PDB;
struct Id_t {                                        // interned identifier
    unsigned int m_unk0;
    char* m_name;                                    // +0x04
    unsigned int m_flags;                            // +0x08
    void* m_defn;                                    // +0x0c macro definition / used flag
};
struct s_tree;
struct s_string;
struct Filename;
struct PDBSIG { unsigned long m_age; unsigned long m_sig; };      // 8 bytes (PchS+0xaa8)
struct Position_;
class spId_t { public: Id_t* m_id; };                // 4 bytes, passed by value
static __forceinline spId_t MkSpId(Id_t* id) { spId_t s; s.m_id = id; return s; }

template<class T> struct s_list {                    // [C 0x10a086f0] count (ushort) at +0, items at +8
    unsigned short m_count;
    unsigned short m_pad;
    unsigned long m_unk4;
    T* m_items;
};
typedef s_list<void*> s_list_pv;

// ---- compiler options (PchC, 0x10a8b2e8; the whole struct is saved in a PCH). Only the fields this module uses.
struct PchC_s { unsigned char m_raw[0x9c8]; };       // 0x9c8 bytes; fields by offset (see pch.cpp for the full layout)
#define PC_B(o) (((unsigned char*)&PchC)[o])
#define PC_L(o) (*(unsigned long*)((unsigned char*)&PchC + (o)))
#define PC_forScope   PC_B(0x05)                     // 0x10a8b2ed /Zc:forScope
#define PC_fDebug     PC_B(0x14)                     // 0x10a8b2fc debug info (CodeView) wanted
#define PC_fDebugZ7   PC_B(0x15)                     // 0x10a8b2fd
#define PC_b1a        PC_B(0x1a)                     // 0x10a8b302 (set unless preprocessing); 0 = emit #line
#define PC_fNoCwd     PC_B(0x1b)                     // 0x10a8b303 GetCurrentPath returns "."
#define PC_b1e        PC_B(0x1e)                     // 0x10a8b306
#define PC_b27        PC_B(0x27)                     // 0x10a8b30f
#define PC_b28        PC_B(0x28)                     // 0x10a8b310
#define PC_processor  PC_L(0x2c)                     // 0x10a8b314 /G<n>
#define PC_fBrowser   PC_B(0x30)                     // 0x10a8b318 source browser on
#define PC_fBrowserExt PC_B(0x31)                    // 0x10a8b319 browser name came from /FR's extension
#define PC_status     PC_L(0x34)                     // 0x10a8b31c PstatGetStatus() at start
#define PC_fClr       PC_B(0x3b)                     // 0x10a8b323 /clr
#define PC_fMr        PC_B(0x44)                     // 0x10a8b32c
#define PC_fIdb       PC_B(0x45)                     // 0x10a8b32d
#define PC_b46        PC_B(0x46)                     // 0x10a8b32e
#define PC_fPdb       PC_B(0x53)                     // 0x10a8b33b /Zi PDB (TPI) in use
#define PC_szPdb      ((char*)&PchC + 0x54)          // 0x10a8b33c PDB name
#define PC_sigTpi     ((unsigned long*)((unsigned char*)&PchC + 0x974))   // 0x10a8bc5c
#define PC_sigIdb     ((unsigned long*)((unsigned char*)&PchC + 0x988))   // 0x10a8bc70
#define PC_fGm        PC_B(0x99c)                    // 0x10a8bc84 /Gm minimal rebuild
#define PC_b99d       PC_B(0x99d)                    // 0x10a8bc85
#define PC_fWchar     PC_B(0x9a0)                    // 0x10a8bc88 /Zc:wchar_t
#define PC_b9a1       PC_B(0x9a1)                    // 0x10a8bc89
#define PC_packDefault (*(int*)((unsigned char*)&PchC + 0x9bc))   // 0x10a8bca4 /Zp (-1: 8)
extern PchC_s PchC;                                  // 0x10a8b2e8
extern PchC_s locPchC;                               // 0x10ab6700 copy kept for PCH use

// ---- front-end statics saved in a PCH (PchS, 0x10a8a4f0): the predefined types and a few pointers
struct PchS_s {
    unsigned char m_pad000[0x14];
    void* m_dictNative;                              // +0x014 dict<ushort, Id_t*> (native-to-managed ids) [C 0x10a48...]
    unsigned char m_pad018[0x0c];
    void* m_heapBlock;                               // +0x024 0x4000 bytes from LIFE_0
    unsigned char m_pad028[0x04];
    int** m_pPackStack;                              // +0x02c pack stack (top at [0], value at +8)
    int** m_pConformStack;                           // +0x030 conform(forScope) stack
    unsigned char m_pad034[0x24];
    void* m_lifeFree;                                // +0x058 free list of LifetimeStack nodes
    unsigned char m_pad05c[0x18];
    Type_t const* m_ty11_20;                         // +0x074 char | 0x20
    Type_t const* m_ty13_20;                         // +0x078
    Type_t const* m_ty4011_20;                       // +0x07c
    Type_t const* m_ty4012_20;                       // +0x080
    unsigned char m_pad084[4];
    Type_t const* m_ty26;                            // +0x088
    Type_t const* m_ty27;                            // +0x08c
    Type_t const* m_ty28;                            // +0x090
    Type_t const* m_ty13;                            // +0x094 (int)
    Type_t const* m_ty19;                            // +0x098
    Type_t const* m_ty4019;                          // +0x09c
    Type_t const* m_ty1003;                          // +0x0a0
    Type_t const* m_ty14;                            // +0x0a4
    Type_t const* m_ty4014;                          // +0x0a8
    Type_t const* m_ty802;                           // +0x0ac
    Type_t const* m_ty12;                            // +0x0b0
    Type_t const* m_ty4012;                          // +0x0b4
    Type_t const* m_ty11;                            // +0x0b8
    Type_t const* m_ty4011;                          // +0x0bc
    Type_t const* m_ty2011;                          // +0x0c0
    Type_t const* m_ty4013;                          // +0x0c4
    Type_t const* m_tyWchar;                         // +0x0c8 (0x4013, 0x4000 when /Zc:wchar_t)
    Type_t const* m_ty0;                             // +0x0cc
    Type_t const* m_ty40;                            // +0x0d0
    Type_t const* m_ty80;                            // +0x0d4
    Type_t const* m_tyFuncRet;                       // +0x0d8 get_funcret(m_ty13)
    Type_t const* m_tyBT;                            // +0x0dc PTypeForBT(..)
    Type_t const* m_ty14b;                           // +0x0e0
    Type_t const* m_ty100e;                          // +0x0e4
    Type_t const* m_ty100d;                          // +0x0e8
    unsigned char m_pad0ec[4];
    SymbolTableManager_t* m_symtab;                  // +0x0f0
};
extern PchS_s PchS;                                  // 0x10a8a4f0

// A Type_t as built on the stack for hash_type (0x14 bytes): the basic type bits and the qualifiers.
class Type_t {
public:
    unsigned short m_bt;                             // +0x00
    unsigned short m_quals;                          // +0x02
    unsigned long m_u04, m_u08, m_u0c, m_u10;
};
C1_SIZE(Type_t, 0x14);

struct PchHd_s;
extern PchHd_s PchHd;                                // 0x10a8a308

class SymbolTableManager_t : public SAClass<SymbolTableManager_t, 1> {   // 0x220 bytes
public:
    SymbolTableManager_t();                                                         // 0x10a?
    void DumpGlobalSymbols() const;                                                 // 0x10a571e0
    unsigned char m_pad000[0x20c];
    unsigned long m_x20c;                            // +0x20c
    unsigned char m_pad210[0x10];
};
C1_SIZE(SymbolTableManager_t, 0x220);
struct WarningTable_t { unsigned char* m_data; };    // +0x08.. holds a nibble per warning

// dictionaries (dict.obj's templates)
template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);
template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket { DictionaryBucket* m_next; K m_key; V m_value; };
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront {
public:
    lifetime_e m_life;                               // +0x00
    unsigned int m_nBuckets;                         // +0x04
    B** m_buckets;                                   // +0x08
};
template<class D, int N1, int N2> D* __fastcall dict_new(lifetime_e);
typedef DictionaryBucket<Id_t*, Id_t*, &BucketEq<Id_t*>, &GenericHash> IdIdBucket_t;
typedef DictionaryNoMoveToFront<Id_t*, Id_t*, IdIdBucket_t, &GenericHash> IdIdDict_t;
typedef DictionaryBucket<unsigned short, Id_t*, &BucketEq<unsigned short>, &GenericHash> UsIdBucket_t;
typedef DictionaryNoMoveToFront<unsigned short, Id_t*, UsIdBucket_t, &GenericHash> UsIdDict_t;
typedef DictionaryBucket<Symbol_t*, long, &BucketEq<Symbol_t*>, &GenericHash> SymLongBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, long, SymLongBucket_t, &GenericHash> SymLongDict_t;
typedef DictionaryBucket<Symbol_t*, unsigned long, &BucketEq<Symbol_t*>, &GenericHash> SymULBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, unsigned long, SymULBucket_t, &GenericHash> SymULDict_t;
template<> IdIdDict_t* __fastcall dict_new<IdIdDict_t, 251, 256>(lifetime_e);
template<> UsIdDict_t* __fastcall dict_new<UsIdDict_t, 31, 32>(lifetime_e);
template<> SymLongDict_t* __fastcall dict_new<SymLongDict_t, 31, 32>(lifetime_e);
template<> SymULDict_t* __fastcall dict_new<SymULDict_t, 31, 32>(lifetime_e);

// ---- the heaps, lifetimes and token streams
#define LH(n) (HeapManager::ActiveHeaps[n])

struct LifeNode {                                    // LifetimeStack node
    lifetime_e m_life;
    LifeNode* m_next;
};
class LifetimeStack {                                // Token::tokenLife (0x10a9c8b0)
public:
    lifetime_e m_cur;                                // +0x00
    LifeNode* m_top;                                 // +0x04
    void Push(lifetime_e life);                      // 0x10a14920
};
extern LifeNode* LifeFreeList;                       // 0x10a8a548 (PchS+0x58)

union s_lextype { unsigned long dw[10]; };

class Token : public SAClass<Token, 1> {
public:
    int m_kind;                                      // +0x00
    int m_unk4;
    unsigned long m_val;                             // +0x08
    static LifetimeStack tokenLife;                  // 0x10a9c8b0
    static s_lextype tmpValueme;                     // 0x10a9c8b8
};

class TokenStream {                                  // 0x40 bytes (p0gettok.obj)
public:
    TokenStream(lifetime_e life, bool f);            // 0x10a05660
    virtual Token const* getTokenWorker();           // slot 0
    virtual Token const* peekToken();                // slot 1
    virtual void pushToken(Token const* t);          // slot 2
    virtual void saveToken(Token const* t);          // slot 3
    virtual void unsaveToken();
    virtual void CleanUpStream();
    virtual int GetStreamKind();
    virtual void rewind();
    virtual ~TokenStream();
    Position m_posA;                                 // +0x04
    unsigned char m_pad08[0x28];
    lifetime_e m_life;                               // +0x30
};

class FileTokenStream : public TokenStream {         // 0x58 bytes, vftable 0x10a7dfac
public:
    unsigned char m_pad40[0x10];
    unsigned long m_x50, m_x54;
    int m_x58;
};

struct StreamNode {                                  // 0x14 bytes: one stacked stream
    TokenStream* m_stream;                           // +0x00
    StreamNode* m_next;                              // +0x04
    Position m_pos;                                  // +0x08 the stack's position to restore
    int m_flag;                                      // +0x0c
    void (__fastcall* m_cleanup)(void);              // +0x10
};

class TokenStreamStack {                             // replaces c1.h's one-field class
public:
    Position m_pos;                                  // +0x00
    StreamNode* m_top;                               // +0x04
    void newTOS(lifetime_e life, bool f);            // 0x10a05610 (in eax; this = &tokenOutputStack)
    Token const* getToken();                         // 0x10a0f930
    long getCurrentLineNumber() const;               // 0x10a09340
    void setCurrentLineNumber(long);                 // 0x10a09660
};
extern TokenStreamStack tokenInputStack;             // 0x10abb560
extern TokenStreamStack tokenOutputStack;            // 0x10abb558

// ---- tokens: the 4-byte hard-token record the stream saves for forced includes
#define TOK_FORCEDASM 0x1a9
#define TOK_FORCEDINC 0x1a8
#define TOK_FORCEDOPT 0x1a6
extern Token const* HardTokEnd;                      // 0x10a8ad24 (hard token: end of the forced-include stream)

// ---- other modules
class VirtualHeap_;
struct Scratch { };
class CScratchBuffer {                               // 0x10 bytes (MacroActuals 0x10abb538 ...)
public:
    void Create(unsigned int cbReserve, unsigned int cbCommit);                 // 0x10a0e800
    static bool __fastcall CheckException(_EXCEPTION_POINTERS*);                // 0x10a0e890
    unsigned char m_pad0[8];
    unsigned char* m_base;                           // +0x08
    int m_fCreated;                                  // +0x0c
};
extern CScratchBuffer MacroActuals;                  // 0x10abb538
extern CScratchBuffer MacroExpansion;                // 0x10abb548
extern unsigned char* pMacroExpBase;                 // 0x10a9c7a8
extern unsigned char* pMacroActBase;                 // 0x10a9c7ac

struct ScratchedBuf {                                // a scratch buffer and a pointer to its base
    unsigned char* m_p;                              // +0x00
    CScratchBuffer m_buf;                            // +0x04
};
class CRC32 {                                        // crc32ClCmd (0x10abc5c4)
public:
    unsigned long m_crc;                             // +0x00
    ScratchedBuf m_sb;                               // +0x04 (the buffer's base at +0x10, flag at +0x14)
};
extern ScratchedBuf g_sb680;                         // 0x10abc680
extern CRC32 crc32ClCmd;
class CurrentTreeWalker {                            // 0x10abc5e0
public:
    void* m_cur;                                     // +0x00
    unsigned char m_pad4[4];
    unsigned char m_fFlag;                           // +0x08
};
extern CurrentTreeWalker currentTreeWalker;

class ILSink {                                       // IL output sink (0x330 bytes each)
public:
    void fopen(char* ext, char* base, char* mode);   // 0x10a53730 (this pushed; ext in ecx, base in eax)
    void flushFile();                                // 0x10a53870
    void closeFile();                                // 0x10a53900
    unsigned char m_pad[0x20];
    FILE* m_fp;                                      // +0x20 (ilsGSym)
};
extern ILSink ilsDB, ilsLSym, ilsGSym, ilsExp, ilsInit;

class SBR {                                          // source browser (sbr.obj); vtable slots by offset
public:
    virtual void sv00();
    virtual void sv04();
    virtual void sv08(); virtual void sv0c(); virtual void sv10(); virtual void sv14(); virtual void sv18();
    virtual void sv1c(); virtual void sv20(); virtual void sv24(); virtual void sv28(); virtual void sv2c();
    virtual void sv30(); virtual void sv34(); virtual void sv38(); virtual void sv3c(); virtual void sv40();
    virtual void sv44();                             // +0x44 (browser: finish the module)
    virtual char sv48();                             // +0x48
    static SBR* __fastcall Open(char*);                                             // 0x10a22400
    void StartRgn(bool);                                                            // 0x10a22960
    static void __fastcall Interrupt();                                             // 0x10a22530
    static SBREnabled* pSbrEnabled;                  // 0x10a8bdb0
    static SBRDisabled* pSbrDisabled;                // 0x10a8bdb4
};
class SBRDisabled : public SBR { };                  // vftable 0x10a7e59c
class SBREnabled : public SBR { public: void* m_p4; };  // vftable 0x10a7e534
extern SBR* pSbr;                                    // 0x10a8bdac

class BrowserStatus {                                // 0xc bytes
public:
    int m_fEnabled;                                  // +0x00
    int m_unk4;                                      // +0x04
    SBR* m_sbr;                                      // +0x08
};
extern BrowserStatus* pTheBrowserStatus;             // 0x10a9c8e4

class WorkList_t {
    LTCG_ROOTS;
public:
    static bool m_createWorklistEnabled_PCH;         // 0x10a9c8ee
    static bool m_usingWorkList;                     // 0x10a9c8ef
};
struct stack_Tnode { bool m_v; stack_Tnode* m_next; };
template<class T, int N> class stack_T { public: stack_Tnode* m_head; };
class PositionGenerator_t {                          // the tail of PchS (0x10a8b2b4): next position, then the map
public:
    struct PositionMapItem_t { unsigned long m_a, m_b, m_c; };
    class PositionMap_t {
    public:
        PositionMapItem_t* m_items;                  // +0x00
        unsigned long m_count;                       // +0x04
        unsigned long m_cap;                         // +0x08
        PositionMapItem_t* AllocItem();                                             // 0x10a0e960
    };
    unsigned long m_next;                            // +0x00
    PositionMap_t m_map;                             // +0x04
    void Initialize();                                                              // 0x10a4af30
    static stack_T<bool, 0> m_state;                 // 0x10a9c8e0
};
extern PositionGenerator_t g_posgenPch;              // 0x10a8b2b4 (PchS+0xdc4)

// mspdb
struct PdbIface {                                    // mspdb's PDB (vtable slots by offset)
    virtual void p00(); virtual void p04(); virtual void p08(); virtual void p0c(); virtual void p10();
    virtual unsigned long QueryAge();                // +0x14
    virtual void p18(); virtual void p1c(); virtual void p20(); virtual void p24();
    virtual int Close();                             // +0x28
    virtual void p2c(); virtual void p30(); virtual void p34(); virtual void p38(); virtual void p3c();
    virtual void p40(); virtual void p44(); virtual void p48(); virtual void p4c();
    virtual void QuerySignature2(void*);             // +0x50
};
struct IfaceRelease { virtual void Release(); };     // +0x00
struct IfaceCommit { virtual void m0(); virtual void Close(int); };   // +0x04
struct IfaceMR { virtual void m0(); virtual void m1(); virtual void m2(); virtual void m3(); virtual void m4();
                 virtual void m5(); virtual void m6(); virtual void m7(); virtual void Close(); };  // +0x20
class PDBManager_t {                                 // 0x1c bytes (TPIMgr 0x10a8cf08, IDBMgr 0x10a8cf24)
public:
    bool OpenPDBFile(char* name, PDBSIG* sig, unsigned long* age, long cb, char* mode, bool f);   // 0x10a5b6c0
    void CloseMREngine(bool);                                                       // 0x10a5?
    void Cleanup();                                                                 // 0x10a5?
    void CloseNameServer();                                                         // 0x10a5b980
    char* QueryPDBName(char* const buf) const;                                      // 0x10a1c740
    PdbIface* m_pdb;                                 // +0x00
    IfaceRelease* m_pA;                              // +0x04 (released on cleanup); IDBMgr: the NameMap
    IfaceMR* m_pB;                                   // +0x08
    IfaceCommit* m_pC;                               // +0x0c
};
extern PDBManager_t TPIMgr;                          // 0x10a8cf08
extern PDBManager_t* pIDBMgr;                        // 0x10a8cef8
extern bool fClosePDB;                               // 0x10a8cefc
extern bool fSkipPDBOpen;                            // 0x10a8cefd
extern void* pInitDataOnHeap;                        // 0x10a8cf00
struct NameMapIface { };
extern "C" __declspec(dllimport) int __cdecl NameMapOpen(PDB*, int, NameMap**);   // mspdb80 ?open@NameMap@@SAHPAUPDB@@HPAPAU1@@Z

struct IncrParseMgr {                                // the incremental parse manager (vtable slots by offset)
    virtual int ipm00();
    virtual int ipm04();
    virtual int ipm08(FPM*);
    virtual int ipm0c(FPM*);
    virtual int ipm10();
    virtual int ipm14();
    virtual int ipm18();
    virtual int ipm1c();
    virtual int ipm20();
    virtual int ipm24();
    virtual int ipm28();
    virtual int ipm2c();
    virtual int ipm30();
    virtual int ipm34();
    virtual int ipm38();
    virtual int ipm3c();
    virtual int ipm40();
    virtual int ipm44();
    virtual int ipm48();
    virtual int ipm4c(unsigned long, int*);
    virtual int ipm50();
    virtual int ipm54();
    virtual int ipm58();
    virtual int ipm5c();
    virtual int ipm60();
    virtual int ipm64();
    virtual int ipm68();
    virtual int ipm6c();
    virtual int ipm70();
    virtual int ipm74(void*);
    virtual int ipm78();
    virtual int ipm7c();
    virtual int ipm80();
    virtual int ipm84();
    virtual int ipm88();
    virtual int ipm8c();
    virtual int ipm90();
    virtual int ipm94();
    virtual int ipm98();
    virtual int ipm9c();
    virtual int ipma0();
    virtual int ipma4();
    virtual int ipma8();
    virtual int ipmac();
    virtual int ipmb0();
    virtual int ipmb4();
    virtual int ipmb8();
    virtual int ipmbc();
    virtual int ipmc0();
    virtual int ipmc4();
    virtual int ipmc8();
    virtual int ipmcc();
    virtual int ipmd0(int*, void*);
    static int __fastcall open(PDB*, PDB*, NameMap*, char*, char*, IPMSigMgr*, int, int, int, IncrParseMgr**);   // 0x10a54100
};
extern IncrParseMgr* pIPM;                           // 0x10aa4ac4

class MRMgr_t {
public:
    int* m_pFiles;                                   // +0x00 [I] first dword points at a record with +4 = dependency
    bool StartCompilation(unsigned char*);                                          // 0x10a59480
    bool EnterFile(unsigned char*, int, bool);                                      // 0x10a59660
    bool EndCompilation(bool);                                                      // 0x10a59610
};
extern MRMgr_t* pMRMgr;                              // 0x10a8bd68

class MetaDataEmitter {
public:
    void Initialize();                                                              // 0x10a65360
    void SaveMetadata();                                                            // 0x10a67660
    void Release();                                                                 // 0x10a?
};

template<class C, int a, int b> class NameBuffer_t { public: void Release(); };
class SqmLogger_t;

// ---- functions of other modules (fastcall under /Gr)
void __fastcall InitHardTokens();                                                   // 0x10a01e70
void __fastcall InitKeywords();                                                     // 0x10a0aec0
void __fastcall InitTypes();                                                        // 0x10a433d0
void __fastcall OpenExpFile();                                                      // 0x10a4dac0
Type_t const* __fastcall hash_type(Type_t*);                                        // 0x10a43640
void __fastcall InitializeStandardIdentifiers();                                    // (other module)
void __fastcall ApplyCmdLineWarningFlags();                                         // 0x10a2b080
void __fastcall InitDefaultSymbols();
void __fastcall dflt_intrinsic();
void __fastcall p0_init(s_list_pv*);                                                // 0x10a086f0
Type_t const* __fastcall get_funcret(unsigned short, Type_t const*, bool);
Type_t const* __fastcall PTypeForBT(unsigned short);
bool __fastcall ValidatePersistentPch();                                            // 0x10a4f2b0
void __fastcall PchInitPersistentCreate();                                          // 0x10a4fab0
void __fastcall PchXInit();                                                         // 0x10a4bcf0
void __fastcall PchInterrupt();                                                     // 0x10a4e8d0
void __fastcall SkipToPchUse(unsigned char*, bool);                                 // 0x10a14100
void __fastcall CVTSInit(bool, bool);                                               // 0x10a1a3f0
void __fastcall CVTSEnd();                                                          // 0x10a1a5e0
unsigned long __fastcall PstatGetStatus();                                          // 0x10a53600
Symbol_t* __fastcall DefaultFunction(spId_t, unsigned char, unsigned char, Type_t const*);  // 0x10a280e0
Symbol_t* __fastcall MimicSimpleTypedef(Type_t const*, Id_t*, bool);                // 0x10a446d0
Id_t* __fastcall GetIdForString(char const*);                                       // 0x10a06de0
void __fastcall emit_line();                                                        // 0x10a081d0
void __fastcall InitializeNativeToManagedIdsDict();
bool __cdecl warning(int, WarningNumber, ...);                                      // 0x10a50aa0
void __fastcall formIDBName(char*);                                                 // 0x10a5c7a0
void __fastcall stoil_1(SSR_TYPE, Symbol_t*);                                       // 0x10a38aa0
void __fastcall stoil_SSR_WARNING(unsigned int, warn_t);                            // 0x10a38690
bool __fastcall isAbsolutePath(unsigned char*);                                     // 0x10a16ef0
int __fastcall in_standard(unsigned char*, bool, unsigned char*, unsigned int, bool, bool);   // 0x10a164f0
void __fastcall EnsureFilenameIsEmitted(unsigned char*);                            // 0x10a38640
int __fastcall CallPrimaryParser();                                                 // 0x10a20db0
void __fastcall op_toil(OPTYPE, s_tree*);                                           // 0x10a3b090
void __fastcall ttoil_specific(OPTYPE, s_tree*);                                    // 0x10a3a2d0
unsigned char __fastcall ValueSize(__int64);                                        // 0x10a230e0
void __fastcall CloseAllSources();                                                  // 0x10a07ec0
void __fastcall ReallyDeallocAllZGbuffs();
void __fastcall ReleaseMacroBuffers();
void __fastcall ReleaseMemFiles();                                                  // 0x10a4?
int __fastcall CloseIncludeFile();                                                  // 0x10a?
void __fastcall GaspAndDie(bool);
void __fastcall WriteMessage(char const*, FILE*);                                   // 0x10a08bd0
char* __fastcall pstrdup(char*, lifetime_e);                                        // 0x10a50320
unsigned short* __fastcall UTF8ToW(char const*, lifetime_e);                        // 0x10a09380
char* __fastcall WToUTF8(unsigned short const*, lifetime_e);
void __fastcall mfwrite(void const*, unsigned int, unsigned int, void*);            // 0x10a26c20
Type_t const* __fastcall create_type_for_string_constant(s_string*);
s_tree* __fastcall init_string_tree(s_tree*, Id_t*, bool, bool, bool);
Type_t const* __fastcall Type_updateTypedef(Symbol_t*);                           // Type_t::updateTypedef (this = typedef type)
__declspec(noreturn) void __cdecl fatal_varargs_noexit(FatalNumber, ...);           // 0x10a50... (msc1.cpp)

// ---- globals of other modules
extern unsigned char Lex_level;                      // 0x10aa54e1
extern int Processor;                                // 0x10aa9d10
extern bool Out_funcdef;                             // 0x10ab1de3
extern bool Prep;                                    // 0x10a8bcdd
extern bool BdFlg;                                   // 0x10ab5deb
extern int WarnIsError;                              // 0x10ab5dec
extern int Nerrors;                                  // 0x10ab5ec0
extern bool DontTrapExceptions;                      // 0x10a8bcdc
extern int Dump_tables;                              // 0x10ab5ee4
extern int Fdepth;                                   // 0x10a8be00
extern char* szEncCompileEvent;                      // 0x10ab5ed4
extern const char C1Str[];                           // 0x10a76e9c "c1"
void __fastcall RewindForcedIncludes(bool);                                         // 0x10a49fd0
extern char* Version;                                // 0x10ab5ee8
extern char* StdoutFile;                             // 0x10ab5eec
extern char* Basename;                               // 0x10a8bd28
extern char* szFoName;                               // 0x10a8bd00
extern char* SourceBrowserNamFlg;                    // 0x10ab5ea8
extern char* SourceBrowserExt;                       // 0x10ab5eac
extern char* SourceBrowserNam;                       // 0x10ab5eb0
extern s_list_pv* listForcedAssemblies;              // 0x10ab5f08
extern s_list_pv* listForcedIncludes;                // 0x10ab5f10
extern FILE* I_Eoutput;                              // 0x10ab5f60
extern FILE* I_stdoutfp;                             // 0x10ab5f64
extern char** Argv;                                  // 0x10ab5f74
extern int Argc;                                     // 0x10ab5f78
extern bool Cmd_DebugBreak;                          // 0x10ab5f88
extern bool Cmd_NativeTypesArePrivate;               // 0x10a8bcf8
extern char const* const* Tokstrings_text;           // 0x10a8c320 (pointer to the table)
extern unsigned char StringBuffer[];                 // 0x10ab1de8
extern unsigned char* PchUFile;                      // 0x10a8bcb0
extern unsigned char* PchCFile;                      // 0x10a8bcb4
extern unsigned char* PchOldUFile;                   // 0x10ab5f68
extern unsigned char* PchFinalFileName;              // 0x10a8bcc8
extern bool PchUFlag, PchCFlag, PchXFlag, PchOldUFlag, PchMustCreate, fPersistentPch, PchReuseCVTypes;
extern bool fReusePersistPch, fGenPersistPch, C7CompatCVInfo;
extern PchXState_t PchXState;                        // 0x10ab66f0
extern FPM fpm;                                      // 0x10a8bd94
extern int MemoryStatsLevel;                         // 0x10a8b2e4
extern unsigned long PstatInitState;                 // 0x10ab78d4
extern int cAtExitFuncs;                             // 0x10ab643c
extern void (__cdecl** AtExitList)(void);            // 0x10ab6440 (array)
extern int FrontendDataStart, FrontendDataEnd, FrontendBssStart, FrontendBssEnd;
extern void (__cdecl* InitFuncStart)(void);          // 0x10a85008
extern void (__cdecl* InitFuncEnd)(void);            // 0x10a8533c
extern HINSTANCE__* UIHandle;                        // 0x10a8a39c
extern HINSTANCE__* g_hDLLHandle;                    // 0x10a8cef4
extern HINSTANCE__* g_hDLLHandle2;                   // 0x10a8a36c (a second copy)
extern void* hSemaphore;                             // 0x10a8a3a4
extern int g_fFirstAttach, g_fFirstInit;             // 0x10a8cad8, 0x10a8cadc (data, initially 1)
extern int g_cCtrlC;                                 // 0x10abec2c
extern unsigned long InputFileExternLen;             // 0x10a8cee8
extern void* InputFileExternBuf;                     // 0x10a8ceec
struct ExtBuf { void* m_buf; unsigned long m_cb; void* m_cur; unsigned long m_left; };
extern ExtBuf* pExtBufInfo;                          // 0x10a8cef0
extern lifetime_e currentTreeLife;                   // 0x10a8a300
extern int* ifstack;                                 // 0x10a9c8e8
extern unsigned long g_cbPdbAge;                     // 0x10a8bc5c
extern PDBSIG g_tpiSig;                              // 0x10a8af98 (PchS+0xaa8)
extern PDBSIG g_idbSig;                              // 0x10a8afa0 (PchS+0xab0)
extern int g_exnKind;                                // 0x10ab6640 delay-load failure kind
extern char* g_exnDll;                               // 0x10ab6644
extern char* g_exnProc;                              // 0x10ab6648
extern unsigned long g_exnErr;                       // 0x10ab664c
extern Symbol_t* g_symDefaultFn;                     // 0x10a8ad5c (PchS+0x86c)
extern void* g_dictIds;                              // 0x10a8ad6c (PchS+0x87c)
extern WarningTable_t* g_pWarningTable;              // 0x10a8ad48 (PchS+0x858)
extern Id_t* g_idUnknownFn;                          // (string "<Unknown Function>")
extern Id_t* g_idTypedef;                            // 0x10a8aec4 (PchS+0x9d4)
extern unsigned char g_cmdFlags[1];

// ---- the SQM telemetry logger (0x10ab5e78, 0x2c bytes)
class SqmLogger_t {
    LTCG_ROOTS;
public:
    void FlushToDisk(bool fAbort);                                                  // 0x10a4ac50
private:
    bool OpenLog();                                                                 // 0x10a4ace0
    bool WriteSqmDatapoint(unsigned short id, unsigned long value);                 // 0x10a4ad50
    bool WriteSqmArray(unsigned short id, int n, unsigned long* data);              // 0x10a4adb0
    unsigned long m_counts[9];                       // +0x00 per-datapoint counters (written as one array record)
    int m_nCounts;                                   // +0x24
    FILE* m_fp;                                      // +0x28
};
extern SqmLogger_t SqmLogger;                        // 0x10ab5e78
extern char* SqmLogFile;                             // 0x10ab5ea4

// ---- the command-line pre-parse (-Bm, -ZB, -zm, -Zm)
class preParseArgsHelpers {
    LTCG_ROOTS;
    friend void __fastcall PreParseArgs(char**);
    static int __fastcall inspectArgument(char* arg, int state);                    // 0x10a48b50
    static char* __fastcall gatherOneCommandLineNugget(char* dst, char* src, unsigned int cb);   // 0x10a48cd0
};

// ---- the wide command line as UTF-8 (mspdb-free argv for the front end)
class ArgConvertor_t {
public:
    ArgConvertor_t(int argc, unsigned short** wargv);                               // 0x10a48eb0
    ~ArgConvertor_t();                                                              // 0x10a48f70
    char** m_argv;                                   // +0x00
    int m_argc;                                      // +0x04
};

extern "C" int __stdcall InvokeCompilerPassW(int, unsigned short**, unsigned char, int*);
extern "C" int __stdcall CloseTypeServerPDB(void);
extern "C" void __stdcall AbortCompilerPass(int);
extern "C" int __stdcall DllMain(HMODULE, DWORD, LPVOID);

int __fastcall CheckException(_EXCEPTION_POINTERS*, int);
int __fastcall CheckFrontendExitException(_EXCEPTION_POINTERS*, int*);
int __fastcall Trap_main_compile(void);
int __cdecl CallMain(int, char**);
int __fastcall Trap_CallMain(int, char**);
int __fastcall main_compile(void);
void __fastcall init_main3(void);
void __fastcall init_main1(int, char**);                                            // 0x10a2b130 (initmain.obj)
void __fastcall ErrorCleanup(void);
void __fastcall CleanupMemory(void);
void __fastcall ExitPass(int);
char* __fastcall szIDBName(void);
void __fastcall DelObjFile(void);
void __fastcall CheckDelayLoadErrors(void);
void __fastcall PreParseArgs(char**);
void __fastcall to_human(void);
int __fastcall DoStartupInits(void);
int __fastcall DoAtExitFuncs(void);

// ---- data this obj owns
static const struct { char const* m_name; unsigned long m_id; } s_aSqmDefs[13] = {   // 0x10a823c8 (name, datapoint id)
    { "__ATLHTTP_H__", 1 }, { "_ATL_ATTRIBUTES", 2 }, { "__AFX_H__", 3 }, { "_AFXDLL", 4 }, { "_USRDLL", 5 },
    { "_AFXEXT", 6 }, { "__ATLDEF_H__", 7 }, { "_ATL_STATIC_REGISTRY", 8 }, { "_UNICODE", 9 }, { "_MBCS", 10 },
    { "_CRT_SECURE_NO_DEPRECATE", 11 }, { "__AFX_WINFORMS_H__", 12 }, { "_CLI_XUTILITY_", 13 },
};

// malloc + fatal(FATAL_NOMEM): the global operator new, which has no body in c1.dll (always inlined)
static __forceinline void* xnew(size_t cb)
{
    void* p = malloc(cb);
    if (!p)
        fatal(FATAL_NOMEM);
    return p;
}

// Keep every function out of line: the scoring roots would otherwise inline each single-caller callee.
NOINL

// @ 0x10a47ba0
// regs: name eax
FILE* __fastcall OpenClSqmLogFileForWriting(unsigned short const* name)
{
    FILE* fp = _wfsopen((wchar_t const*)name, L"a+b", _SH_DENYRW);
    if (fp) {
        long cb = _filelength(_fileno(fp));
        if ((unsigned long)cb <= 0x200000) {
            int hdr[4];
            if (cb == 0) {
                hdr[0] = 0x51534356;                 // 'VCSQ'
                hdr[1] = 1;
                hdr[2] = 0;
                hdr[3] = 0;
                if (fwrite(hdr, 0x10, 1, fp) == 1)
                    return fp;
            } else if (fread(hdr, 0x10, 1, fp) == 1 && hdr[0] == 0x51534356 && hdr[1] == 1 &&
                       fseek(fp, 0, SEEK_END) == 0) {
                return fp;
            }
        }
        fclose(fp);
    }
    return 0;
}

// the 1<<cl | 0x80 mask of /G<n>
// @ 0x10a47c60
void __fastcall init_main2(void)
{
    bool fSig = PC_fGm && !Prep && !Out_funcdef;
    if (!FESigMgr::open(fSig, &pSigMgr, &pIPMSigMgr))
        MAIN_ICE(0xdb);
    PC_b1a = PC_b1a || !Prep;
    int pack = PC_packDefault;
    if (pack == -1)
        pack = 8;
    (*PchS.m_pPackStack)[2] = pack;
    (*PchS.m_pConformStack)[2] = PC_forScope;
    PC_b46 = PC_b1e;
    PC_b28 = PC_b27;
    unsigned long cpu = PC_processor;
    if (cpu > 7) {
        char buf[8];
        format(buf, "-G%d", 0x14, cpu);
        fatal_varargs((FatalNumber)7, buf, C1Str);
    }
    Processor = (1 << (cpu & 31)) | 0x80;
    bool fBrowser = false;
    if (!Prep && !Out_funcdef) {
        if (SourceBrowserExt) {
            SourceBrowserNamFlg = SourceBrowserExt;
            PC_fBrowserExt = 1;
        }
        PC_fBrowser = SourceBrowserNamFlg != 0;
        SourceBrowserNam = SourceBrowserNamFlg;
        fBrowser = PC_fBrowser;
    } else {
        SourceBrowserNamFlg = 0;
        SourceBrowserExt = 0;
        PC_fBrowserExt = 0;
        PC_fBrowser = 0;
    }
    SBR::Open((char*)fBrowser);
    if (!SBR::pSbrDisabled) {
        SBRDisabled* p = (SBRDisabled*)xnew(4);
        new (p) SBRDisabled;                         // sets the vftable (0x10a7e59c)
        SBR::pSbrDisabled = p;
    }
    WorkList_t::m_usingWorkList = !PchCFlag && PchUFlag;
    WorkList_t::m_createWorklistEnabled_PCH = PchCFlag;
    pSbr = SBR::pSbrDisabled;
    if (fPersistentPch) {
        if (!PchCFile && (!PchPFile || PchUFlag)) {
            fPersistentPch = false;
        } else if (ValidatePersistentPch()) {
            fReusePersistPch = true;
            PchOldUFlag = PchUFlag;
            PchOldUFile = PchUFile;
            if (PchUFlag)
                PchPFile = 0;
            PchUFile = PchCFile;
            PchUFlag = true;
            PchCFlag = false;
            PchCFile = 0;
        } else {
            fGenPersistPch = true;
            PchInitPersistentCreate();
        }
    }
    PchReuseCVTypes = PC_fDebug && !PC_fDebugZ7 && PchCFlag && !PC_fClr;
    PchMustCreate = PchCFlag;
    InitHardTokens();
    if (!PchS.m_heapBlock)
        PchS.m_heapBlock = LH(0).AllocEven(0x4000);
    InitKeywords();
    InitTypes();
    if (!Prep && !Out_funcdef) {
        OpenExpFile();
        ilsLSym.fopen("sy", Basename, "w+bT");
        ilsGSym.fopen("gl", Basename, "w+bT");
        ilsInit.fopen("in", Basename, "w+bT");
        if (PC_fDebug)
            ilsDB.fopen("db", Basename, "w+bT");
    }
    // the predefined types: hash_type of a stack Type_t with these basic-type bits and qualifiers
#define HT(dst, bt, q) do { Type_t t; memset(&t, 0, sizeof t); t.m_bt = (bt); t.m_quals = (q); dst = hash_type(&t); } while (0)
    HT(PchS.m_ty0, 0, 0);
    HT(PchS.m_ty4011, 0x4011, 0);
    HT(PchS.m_ty2011, 0x2011, 0);
    HT(PchS.m_ty11, 0x11, 0);
    HT(PchS.m_ty13, 0x13, 0);
    HT(PchS.m_ty4013, 0x4013, 0);
    HT(PchS.m_ty19, 0x19, 0);
    HT(PchS.m_ty4019, 0x4019, 0);
    HT(PchS.m_ty1003, 0x1003, 0);
    HT(PchS.m_ty12, 0x12, 0);
    HT(PchS.m_ty4012, 0x4012, 0);
    HT(PchS.m_ty14, 0x14, 0);
    HT(PchS.m_ty4014, 0x4014, 0);
    HT(PchS.m_ty26, 0x26, 0);
    HT(PchS.m_ty27, 0x27, 0);
    HT(PchS.m_ty28, 0x28, 0);
    HT(PchS.m_ty802, 0x802, 0);
    HT(PchS.m_ty40, 0x40, 0);
    HT(PchS.m_ty80, 0x80, 0);
    HT(PchS.m_tyWchar, 0x4013, PC_fWchar ? 0x4000 : 0);
    HT(PchS.m_ty14b, 0x14, 0);
    HT(PchS.m_ty11_20, 0x11, 0x20);
    HT(PchS.m_ty4011_20, 0x4011, 0x20);
    HT(PchS.m_ty4012_20, 0x4012, 0x20);
    HT(PchS.m_ty13_20, 0x13, 0x20);
    HT(PchS.m_ty100e, 0x100e, 0);
    HT(PchS.m_ty100d, 0x100d, 0);
#undef HT
    Token::tokenLife.m_top = 0;
    Token::tokenLife.m_cur = LIFE_2;
    InitializeStandardIdentifiers();
    g_posgenPch.Initialize();
    ApplyCmdLineWarningFlags();
    // the symbol table manager comes from its SAClass pool (0x220 bytes)
    PchS.m_symtab = new (LIFE_0) SymbolTableManager_t;
    g_dictIds = dict_new<IdIdDict_t, 251, 256>(LIFE_0);
    if (PC_fIdb || PC_fMr) {
        pMRMgr = (MRMgr_t*)LH(1).AllocEven(4);
        if (pMRMgr)
            pMRMgr->m_pFiles = 0;
    }
    s_list_pv* arg = 0;
    if (!Prep) {
        PchS.m_dictNative = dict_new<UsIdDict_t, 31, 32>(LIFE_0);
        PchS.m_tyFuncRet = get_funcret(0, PchS.m_ty13, 0);
        PchS.m_tyBT = PTypeForBT(0);
        if (!Out_funcdef)
            dflt_intrinsic();
        InitDefaultSymbols();
    }
    p0_init(arg);
    if (StdoutFile) {
        if (_dup(1) == -1 || _wfreopen_s(&I_stdoutfp, (wchar_t*)UTF8ToW(StdoutFile, LIFE_3), L"wt+", stdout) != 0)
            fatal_io_CRT(FATAL_OPEN, 0x16b, (unsigned char*)StdoutFile);
    }
    I_Eoutput = stdout;
    if (!PC_b1a)
        emit_line();
    if (!Prep && !PchUFlag) {
        g_symDefaultFn = DefaultFunction(MkSpId(GetIdForString("<Unknown Function>")), 0, 0, PchS.m_tyFuncRet);
        if (PC_fWchar) {
            Symbol_t* s = MimicSimpleTypedef(PchS.m_tyWchar, g_idTypedef, false);
            PchS.m_tyWchar = Type_updateTypedef(s);
        }
    }
    FileTokenStream* fts = (FileTokenStream*)LH(1).AllocEven(0x58);
    if (fts) {
        new (fts) TokenStream(LIFE_0, false);
        // *fts = FileTokenStream::vftable; fts->m_x50 = 0 (in-place construction above sets the base)
        fts->m_x50 = 0;
    }
    StreamNode* node = (StreamNode*)LH(((TokenStream*)fts)->m_life).AllocEven(0x14);
    if (node) {
        node->m_stream = fts;
        node->m_next = tokenInputStack.m_top;
        node->m_pos = tokenInputStack.m_pos;
        node->m_flag = 0;
        node->m_cleanup = 0;
        tokenInputStack.m_top = node;
    } else {
        tokenInputStack.m_top = 0;
    }
    tokenInputStack.m_pos = fts->m_posA;
    if (!pTheBrowserStatus) {
        BrowserStatus* b = (BrowserStatus*)xnew(sizeof(BrowserStatus));
        SBR* sbr = pSbr;
        b->m_unk4 = 0;
        b->m_fEnabled = SourceBrowserNam != 0;
        b->m_sbr = sbr;
        pTheBrowserStatus = b;
    }
    if (!PchUFlag)
        init_main3();
    InitializeNativeToManagedIdsDict();
    if (Cmd_NativeTypesArePrivate)
        warning(1, (WarningNumber)0x179);
}

// @ 0x10a486e0
void __fastcall init_main3(void)
{
    if ((!Prep || PC_fMr) && !Out_funcdef && !fSkipPDBOpen) {
        if (PC_fPdb && !Prep) {
            // the type-server PDB (/Zi): created, or on an /ZI edit-and-continue build opened for update first
            if (!TPIMgr.OpenPDBFile(PC_szPdb, &g_tpiSig, PC_sigTpi, 0x1000, fEncCompile ? "ai" : "i", fEncCompile != 0)) {
                if (!fEncCompile ||
                    !TPIMgr.OpenPDBFile(PC_szPdb, &g_tpiSig, PC_sigTpi, 0x1000, "ri", false))
                    fatal_io_CRT(FATAL_OPEN, 0x162, (unsigned char*)PC_szPdb);
            }
        }
        if (_strnicmp(PC_szPdb, szIDBName(), 0x2fe) == 0)
            fatal_varargs((FatalNumber)0x4a, PC_szPdb);
        if (PC_fGm || PC_fIdb || PC_fMr || PC_b9a1) {
            if (!pIDBMgr->OpenPDBFile(szIDBName(), &g_idbSig, PC_sigIdb, 0x400, 0, false))
                fatal_io_CRT(FATAL_OPEN, 0x162, (unsigned char*)szIDBName());
            if ((PC_fGm || PC_b9a1) && !NameMapOpen((PDB*)pIDBMgr->m_pdb, 1, (NameMap**)&pIDBMgr->m_pA)) {
                szIDBName();
                fatal_io_CRT(FATAL_OPEN, 0x162, (unsigned char*)szIDBName());
            }
        }
    }
    bool fIpm = PC_fGm && !Prep && !Out_funcdef;
    if (!IncrParseMgr::open((PDB*)pIDBMgr->m_pdb, 0, (NameMap*)pIDBMgr->m_pA, 0, 0, pIPMSigMgr, fIpm, 0, 0, &pIPM))
        MAIN_ICE(0x327);
    int rc;
    if (!pIPM->ipm4c(crc32ClCmd.m_crc, &rc))
        MAIN_ICE(0x32c);
    if (rc != 2)
        DelObjFile();
    if (PC_fPdb) {
        unsigned long age = 0;
        if (TPIMgr.m_pdb) {
            TPIMgr.m_pdb->QuerySignature2(&age);
            age = TPIMgr.m_pdb ? TPIMgr.m_pdb->QueryAge() : 0;
        }
        int sig[2];
        if (!pIPM->ipmd0(sig, (void*)age))
            MAIN_ICE(0x33d);
    }
    if (PC_b99d || C7CompatCVInfo)
        pIPM->ipm58();
    if (PC_fIdb || PC_fMr) {
        pMRMgr->StartCompilation(0);
        pMRMgr->EnterFile(tokenInputStack.m_pos.getFileName(), -1, true);
        if (PC_fIdb && pMRMgr->m_pFiles && *(int**)pMRMgr->m_pFiles && ((int*)*(int**)pMRMgr->m_pFiles)[1]) {
            if (!pIPM->ipm74((void*)((int*)*(int**)pMRMgr->m_pFiles)[1]))
                MAIN_ICE(0x35e);
        }
    }
    pSbr = SBR::pSbrEnabled ? (SBR*)SBR::pSbrEnabled : (SBR*)SBR::pSbrDisabled;
    if (PchUFlag || PchXFlag) {
        if (!pIPM->ipm0c(&fpm))
            MAIN_ICE(0x36b);
    } else {
        if (!pIPM->ipm08(&fpm))
            MAIN_ICE(0x36f);
        if (PchMustCreate || fpm != FPM_1 || !pSbr->sv48())
            pSbr->sv44();
    }
    if (PchUFlag) {
        long line = tokenInputStack.getCurrentLineNumber();
        tokenInputStack.setCurrentLineNumber(0);
        if (Fdepth == 0)
            pSbr->StartRgn(fpm == FPM_4);
        tokenInputStack.setCurrentLineNumber(line);
        return;
    }
    if (Fdepth == 0)
        pSbr->StartRgn(fpm == FPM_4);
}

// @ 0x10a48b50
// regs: arg ecx, state eax
int __fastcall preParseArgsHelpers::inspectArgument(char* arg, int state)
{
    if (!arg)
        return 0;
    for (;;) {
        switch (state) {
        case 0:
            if (strncmp(arg, "-Bm", 3) == 0)
                state = 1;
            else if (strncmp(arg, "-ZB", 3) == 0)
                state = 2;
            else if (strncmp(arg, "-zm", 3) == 0) {
                VirtualHeap::Cmd_pPCHHeapAddress = (void*)strtoul(arg + 3, 0, 16);
                return 0;
            } else if (strncmp(arg, "-Zm", 3) == 0)
                state = 3;
            else
                return 0;
            arg += 3;
            break;
        case 1:
            MemoryStatsLevel = atoi(arg);
            return 0;
        case 2:
            PC_L(0) = atoi(arg);
            return 0;
        case 3:
            VirtualHeap::Cmd_ScaleMemory = atoi(arg);
            if (VirtualHeap::Cmd_ScaleMemory == 0)
                VirtualHeap::Cmd_ScaleMemory = 100;
            return 0;
        }
        if (*arg == 0)
            return state;
        if (state == 0)
            return 0;
    }
}

extern unsigned char Charmap[];                      // character classes: 0 = special, 0x16 = '"'

// @ 0x10a48cd0
// regs: src eax, dst ecx; cb is 0x1002 at every caller
char* __fastcall preParseArgsHelpers::gatherOneCommandLineNugget(char* dst, char* src, unsigned int cb)
{
    bool fQuote = false;
    unsigned char* s = (unsigned char*)src;
    while (*s == ' ')
        s++;
    unsigned char* d = (unsigned char*)dst;
    unsigned char c = *s;
    for (;;) {
        if (c == 0 || (c == ' ' && !fQuote) || (unsigned char*)dst + cb <= d) {
            if (d < (unsigned char*)dst + cb) {
                *d = 0;
                if (*s != 0)
                    s++;
                return (char*)s;
            }
            fatal_varargs((FatalNumber)0x50, cb);
        }
        unsigned char cls = Charmap[c];
        if (cls == 0) {
            if (c == '?') {
                *d++ = '?';
            } else {
                s++;
                if (*s == '"') {
                    *d++ = '"';
                } else {
                    *d++ = '\\';
                    c = *s;
                    if (c != 0 && (c != ' ' || fQuote)) {
                        *d++ = c;
                    }
                    goto next;
                }
            }
        } else if (cls == 0x16) {
            fQuote = !fQuote;
        } else {
            *d++ = c;
        }
next:
        c = *++s;
    }
}

// @ 0x10a48d90
void __fastcall PreParseArgs(char** argv)
{
    int state = 0;
    for (int i = 1; argv[i]; i++)
        state = preParseArgsHelpers::inspectArgument(argv[i], state);
    wchar_t* wenv = 0;
    _wdupenv_s(&wenv, 0, L"MSC_CMD_FLAGS");
    if (wenv) {
        size_t cb = (wcslen(wenv) + 1) * 2;
        char* utf8 = (char*)xnew(cb);
        *utf8 = 0;
        WideCharToMultiByte(CP_UTF8, 0, wenv, -1, utf8, (int)cb, 0, 0);
        free(wenv);
        char nugget[0x100c];
        char* p = preParseArgsHelpers::gatherOneCommandLineNugget(nugget, utf8, 0x1002);
        state = 0;
        while (nugget[0]) {
            state = preParseArgsHelpers::inspectArgument(nugget, state);
            p = preParseArgsHelpers::gatherOneCommandLineNugget(nugget, p, 0x1002);
        }
    }
}

// @ 0x10a48eb0
// regs: argc ebx, this/wargv on the stack
ArgConvertor_t::ArgConvertor_t(int argc, unsigned short** wargv)
{
    m_argv = (char**)xnew((argc + 1) * sizeof(char*));
    m_argc = argc;
    for (int i = 0; i < argc; i++) {
        size_t cb = wcslen((wchar_t*)wargv[i]) * 4 + 1;
        m_argv[i] = (char*)xnew(cb);
        WideCharToMultiByte(CP_UTF8, 0, (wchar_t*)wargv[i], -1, m_argv[i], (int)cb, 0, 0);
    }
    m_argv[argc] = 0;
}

// @ 0x10a48f70
// regs: this eax
ArgConvertor_t::~ArgConvertor_t()
{
    for (int i = 0; i < m_argc; i++)
        if (m_argv[i])
            free(m_argv[i]);
    if (m_argv)
        free(m_argv);
}

// @ 0x10a48fb0
int __cdecl CallMain(int argc, char** argv)
{
    ExecutionState = ES(ES_INIT);
    MacroActuals.Create(0x500000, 0x4000);
    MacroActuals.m_fCreated = 1;
    pMacroActBase = MacroActuals.m_base;
    MacroExpansion.Create(0x500000, 0x4000);
    pMacroExpBase = MacroExpansion.m_base;
    MacroExpansion.m_fCreated = 1;
    crc32ClCmd.m_sb.m_buf.Create(0x100000, 0x1000);
    crc32ClCmd.m_sb.m_buf.m_fCreated = 1;
    crc32ClCmd.m_sb.m_p = crc32ClCmd.m_sb.m_buf.m_base;
    g_sb680.m_buf.Create(0x20000, 0x800);
    g_sb680.m_buf.m_fCreated = 1;
    g_sb680.m_p = g_sb680.m_buf.m_base;
    Argc = argc;
    Argv = argv;
    PreParseArgs(argv);
    HeapManager::InitGlobalHeaps(false);
    init_main1(argc, argv);
    if (Cmd_DebugBreak)
        __debugbreak();
    pEncMemBufHeader = 0;
    if (szEncCompileEvent) {
        size_t n = strlen(szEncCompileEvent) + 8;
        char* name = (char*)_alloca(n);
        strcpy_s(name, n, szEncCompileEvent);
        strcat_s(name, n, "_SOURCE");
        int cch = (int)strlen(name) + 1;
        wchar_t* wname = (wchar_t*)LH(3).AllocEven((cch * 2 + 3) & ~3);
        UTF8ToUnicodeCch((unsigned char*)name, cch, wname, cch);
        HANDLE hMap = OpenFileMappingW(FILE_MAP_WRITE, FALSE, wname);
        if (hMap) {
            pEncMemBufHeader = (EncMemBufHeader*)MapViewOfFile(hMap, FILE_MAP_WRITE, 0, 0, 0);
            CloseHandle(hMap);
            if (pEncMemBufHeader) {
                int* hdr = (int*)pEncMemBufHeader;
                if (hdr[0] != 2)
                    fatal((FatalNumber)0x62);
                InputFileExternLen = hdr[2];
                InputFileExternBuf = (char*)hdr + hdr[1];
            }
        }
    }
    ExtBuf ext;
    ext.m_cb = InputFileExternLen;
    ext.m_left = InputFileExternLen;
    if (InputFileExternBuf)
        pExtBufInfo = &ext;
    ext.m_buf = InputFileExternBuf;
    ext.m_cur = InputFileExternBuf;
    return Trap_main_compile();
}

// @ 0x10a491b0
// regs: ep eax, pcode esi
int __fastcall CheckFrontendExitException(_EXCEPTION_POINTERS* ep, int* pcode)
{
    if (ep->ExceptionRecord->ExceptionCode == 0xe0005031) {
        *pcode = (int)ep->ExceptionRecord->ExceptionInformation[0];     // the exit code ExitPass raised with
        return 1;
    }
    if (ep->ExceptionRecord->ExceptionCode != 0x80000003) {
        if (CScratchBuffer::CheckException(ep))
            return -1;
        *pcode = 1;
        if (!DontTrapExceptions)
            return !BdFlg;
        if (Nerrors > 0)
            fatal_varargs((FatalNumber)0x387);
        fatal_varargs_noexit((FatalNumber)1, "msc1.cpp", 0x571, ep);
    }
    return 0;
}

// @ 0x10a49230
int __fastcall Trap_CallMain(int argc, char** argv)
{
    int code = 1;
    unsigned long ec;
    __try {
        code = CallMain(argc, argv);
    } __except (ec = GetExceptionCode(), CheckFrontendExitException(GetExceptionInformation(), &code)) {
        if (ec != 0xe0005031)
            C1_ICE(0x588);
    }
    return code;
}

// @ 0x10a492d0
// regs: none (stdcall; the PDB's name is _InvokeCompilerPassW@16)
extern "C" int __stdcall InvokeCompilerPassW(int hInst, unsigned short** wargv, unsigned char fClosePdb, int* pUIHandle)
{
    UIHandle = (HINSTANCE__*)*pUIHandle;
    int rc = DoStartupInits();
    if (rc == 0) {
        fClosePDB = fClosePdb != 0;
        ArgConvertor_t args(hInst, wargv);
        rc = Trap_CallMain(args.m_argc, args.m_argv);
        if (DoAtExitFuncs())
            rc = 1;
        if (*pUIHandle == 0)
            *pUIHandle = (int)UIHandle;
    }
    return rc;
}

// @ 0x10a49350
extern "C" int __stdcall CloseTypeServerPDB(void)
{
    fClosePDB = true;
    if (pIDBMgr) {
        pIDBMgr->CloseMREngine(false);
        pIDBMgr->Cleanup();
    }
    if (TPIMgr.m_pC) {
        TPIMgr.m_pC->Close(0);
        TPIMgr.m_pC = 0;
    }
    if (TPIMgr.m_pB) {
        TPIMgr.m_pB->Close();
        TPIMgr.m_pB = 0;
    }
    if (TPIMgr.m_pA) {
        TPIMgr.m_pA->Release();
        TPIMgr.m_pA = 0;
    }
    if (TPIMgr.m_pdb) {
        TPIMgr.m_pdb->Close();
        TPIMgr.m_pdb = 0;
    }
    return 0;
}

// @ 0x10a493e0
// regs: ep edi (a filter helper; fContinueOnStackOverflow on the stack)
int __fastcall CheckException(_EXCEPTION_POINTERS* ep, int fStackOvfl)
{
    unsigned long code = ep->ExceptionRecord->ExceptionCode;
    if (code == 0x80000003 || (fStackOvfl && code == 0xc00000fd))
        return 0;
    if (CScratchBuffer::CheckException(ep))
        return -1;
    unsigned long c2 = ep->ExceptionRecord->ExceptionCode;
    if (c2 == 0xc06d007e || c2 == 0xc06d007f) {
        // a delay-load failure: remember what failed
        unsigned long* info = (unsigned long*)ep->ExceptionRecord->ExceptionInformation[0];   // DelayLoadInfo
        g_exnDll = pstrdup((char*)info[3], LIFE_0);
        if (ep->ExceptionRecord->ExceptionCode == 0xc06d007e) {
            g_exnKind = 1;
            return 1;
        }
        if (ep->ExceptionRecord->ExceptionCode == 0xc06d007f) {
            if (info[4] != 0) {
                g_exnKind = 2;
                g_exnProc = pstrdup((char*)info[5], LIFE_0);
                return 1;
            }
            g_exnKind = 3;
            g_exnErr = info[5];
            return 1;
        }
    }
    if (code != 0xe0005031 && !BdFlg && !DontTrapExceptions)
        return 1;
    return 0;
}

// @ 0x10a494d0
void __fastcall CheckDelayLoadErrors(void)
{
    char buf[16];
    switch (g_exnKind) {
    case 1:
        fatal_varargs((FatalNumber)0x6c, g_exnDll);
    case 2:
        fatal_varargs((FatalNumber)0x6d, g_exnProc, g_exnDll);
    case 3:
        sprintf(buf, "@%u", g_exnErr);
        fatal_varargs((FatalNumber)0x6d, buf, g_exnDll);
    }
}

// @ 0x10a49560
int __fastcall Trap_main_compile(void)
{
    int rc;
    unsigned long ec;
    __try {
        rc = main_compile();
    } __except (ec = GetExceptionCode(), CheckException(GetExceptionInformation(), 0)) {
        CheckDelayLoadErrors();
        if (ec == 0xc00000fd)
            _resetstkoflw();
        if (Nerrors > 0)
            fatal((FatalNumber)0x387);
        C1_ICE(0x9b1);
    }
    return rc;
}

// @ 0x10a49610
extern "C" int __cdecl _purecall(void)
{
    C1_ICE(0x9c0);
    return 0;
}

// @ 0x10a49630
void __fastcall OutputNV(void)
{
    if (!Version)
        return;
    unsigned short* t = (unsigned short*)LH(currentTreeLife).AllocEven(0x18);
    *(unsigned char*)(t + 3) = 5;
    t[0] = 3;
    unsigned short cb = (unsigned short)(strlen(Version) + 1);
    t[10] = cb;
    *(unsigned char**)(t + 8) = StringBuffer;
    memcpy(StringBuffer, Version, cb);
    Type_t const* ty = create_type_for_string_constant((s_string*)t);
    *(Type_t const**)(t + 4) = ty;
    init_string_tree((s_tree*)t, 0, false, false, false);
    Dump_tables = 1;
}

// ---- forced-include token streams (RewindForcedIncludes, main_compile's preprocess-only path)
// A hard token {kind, -, value} saved into the output stream on top of tokenOutputStack
static __forceinline void SaveForcedToken(int kind, unsigned long value)
{
    Token::tmpValueme.dw[0] = value;
    Token* t = new (Token::tokenLife.m_cur) Token;
    t->m_kind = kind;
    t->m_val = Token::tmpValueme.dw[0];
    tokenOutputStack.m_top->m_stream->saveToken(t);
}
// the output stream becomes the input stream (the front end then reads the forced tokens), and the lifetime pops
static __forceinline void FinishForcedStream()
{
    tokenOutputStack.m_top->m_stream->saveToken(HardTokEnd);
    StreamNode* n = tokenOutputStack.m_top;
    TokenStream* s = 0;
    if (n) {
        s = n->m_stream;
        tokenOutputStack.m_pos = n->m_pos;
        tokenOutputStack.m_top = n->m_next;
        if (n->m_cleanup)
            n->m_cleanup();
    }
    StreamNode* in = (StreamNode*)LH(1).AllocEven(0x14);
    if (in) {
        in->m_stream = s;
        in->m_next = tokenInputStack.m_top;
        in->m_pos = tokenInputStack.m_pos;
        in->m_flag = 1;
        in->m_cleanup = 0;
        tokenInputStack.m_top = in;
    } else {
        tokenInputStack.m_top = 0;
    }
    tokenInputStack.m_pos = s->m_posA;
    LifeNode* top = Token::tokenLife.m_top;
    Token::tokenLife.m_cur = top->m_life;
    Token::tokenLife.m_top = top->m_next;
    top->m_next = LifeFreeList;
    LifeFreeList = top;
}

// @ 0x10a496d0
int __fastcall main_compile(void)
{
    init_main2();
    PstatInitState = PstatGetStatus();
    bool fNoPdb = !PC_fPdb;
    PC_fDebugZ7 = PC_fDebugZ7 & fNoPdb;
    ExecutionState = ES(ES_COMPILE);
    if (Prep) {
        // preprocess-only: feed the forced assemblies/includes through the token streams, then print the tokens
        if (listForcedAssemblies && listForcedAssemblies->m_count > 1) {
            Token::tokenLife.Push(LIFE_1);
            tokenOutputStack.newTOS(LIFE_1, false);
            for (unsigned short i = 1; listForcedAssemblies && i < listForcedAssemblies->m_count; i++)
                SaveForcedToken(TOK_FORCEDASM, (unsigned long)listForcedAssemblies->m_items[i]);
        }
        bool fMore = false;
        if (listForcedIncludes) {
            if (listForcedIncludes->m_count != 0) {
                Token::tokenLife.Push(LIFE_1);
                tokenOutputStack.newTOS(LIFE_1, false);
                for (unsigned short i = 0; listForcedIncludes && i < listForcedIncludes->m_count; i++)
                    SaveForcedToken(TOK_FORCEDINC, (unsigned long)listForcedIncludes->m_items[i]);
            }
            fMore = listForcedIncludes && listForcedIncludes->m_count != 0;
        }
        if (fMore || (listForcedAssemblies && listForcedAssemblies->m_count > 1))
            FinishForcedStream();
        to_human();
        if (PC_fMr) {
            pMRMgr->EndCompilation(false);
            pIDBMgr->CloseNameServer();
        }
        ExecutionState = ES(ES_DONE);
    } else {
        if (!PchUFlag) {
            PC_status = PstatGetStatus();
            if (!PchXFlag) {
                PchXState = PCHXSTATE_NONE;
                if (!Out_funcdef && PC_fDebug)
                    CVTSInit(false, false);
            } else {
                PC_fDebugZ7 = fNoPdb;
                PchXInit();
            }
            locPchC = PchC;
        } else {
            if (PchCFlag && PC_fClr)
                fatal((FatalNumber)0xc3);
            if (PchOldUFlag)
                SkipToPchUse(PchOldUFile, false);
            SkipToPchUse(PchUFile, true);
        }
        RewindForcedIncludes(false);
        ApplyCmdLineWarningFlags();
        if (PC_fClr) {
            if (!PchUFlag)
                ((MetaDataEmitter*)0)->Initialize();         // [I] the managed metadata emitter (this not recovered)
            if (PC_fClr)
                PchS.m_symtab->m_x20c = 0;
        }
        if (!Out_funcdef && (!PchUFlag || WorkList_t::m_usingWorkList)) {
            ilsGSym.flushFile();
            fflush(ilsGSym.m_fp);
            rewind(ilsGSym.m_fp);
            Lex_level = 0;
            stoil_1((SSR_TYPE)0x11, 0);
            unsigned char* w = g_pWarningTable->m_data + 8;
            stoil_SSR_WARNING(0x312, (warn_t)(w[0x189] & 0xf));
            stoil_SSR_WARNING(0x3c1, (warn_t)(w[0x1e0] >> 4));
            stoil_SSR_WARNING(0x2e6, (warn_t)(w[0x173] & 0xf));
            stoil_SSR_WARNING(0x2e7, (warn_t)(w[0x173] >> 4));
            stoil_SSR_WARNING(0x2e8, (warn_t)(w[0x174] & 0xf));
            if (PchUFile) {
                unsigned char* name = PchUFile;
                if (!isAbsolutePath(PchUFile)) {
                    unsigned char* buf = (unsigned char*)LH(3).AllocEven(0x30c);
                    *buf = 0;
                    if (in_standard(buf, false, PchUFile, 0, false, false) != -1)
                        name = buf;
                }
                EnsureFilenameIsEmitted(name);
            }
            if (PchFinalFileName)
                EnsureFilenameIsEmitted(PchFinalFileName);
        }
        // run the parser; a restartable PCH exception (0xe0005032) clears a PCH flag and retries
        for (;;) {
            __try {
                CallPrimaryParser();
                break;
            } __except (GetExceptionCode() == 0xe0005032) {
                *(unsigned long*)((unsigned char*)&PchS + 0xa9c) &= ~0x2000ul;
            }
        }
        if (!Out_funcdef) {
            PchS.m_symtab->DumpGlobalSymbols();
            void* saveTree;
            unsigned char saveFlag;
            if (Dump_tables) {
                saveTree = currentTreeWalker.m_cur;
                saveFlag = currentTreeWalker.m_fFlag;
                currentTreeWalker.m_cur = 0;
                currentTreeWalker.m_fFlag = 0;
                op_toil((OPTYPE)0x53, 0);
                currentTreeWalker.m_cur = saveTree;
                currentTreeWalker.m_fFlag = saveFlag;
                unsigned char* t = (unsigned char*)LH(currentTreeLife).AllocEven(0x18);
                t[6] = 3;
                *(unsigned short*)t = 0x21;
                *(Type_t const**)(t + 8) = PchS.m_ty13;
                *(unsigned long*)(t + 0x10) = 0;
                *(unsigned long*)(t + 0x14) = 0;
                unsigned char sz = ValueSize(0);
                t[5] ^= (sz * 2 ^ t[5]) & 0xe;
                t[6] = 0x83;
                ttoil_specific((OPTYPE)0x54, (s_tree*)t);
            }
            saveTree = currentTreeWalker.m_cur;
            saveFlag = currentTreeWalker.m_fFlag;
            currentTreeWalker.m_cur = 0;
            currentTreeWalker.m_fFlag = 0;
            op_toil((OPTYPE)0x4d, 0);
            currentTreeWalker.m_cur = saveTree;
            currentTreeWalker.m_fFlag = saveFlag;
            ilsGSym.flushFile();
            fflush(ilsGSym.m_fp);
            rewind(ilsGSym.m_fp);
            Lex_level = 0;
            stoil_1((SSR_TYPE)0x11, 0);
        }
        ExecutionState = ES(ES_DONE);
        if ((WarnIsError > 1) + Nerrors != 0)
            fClosePDB = true;
        pSbr = SBR::pSbrEnabled ? (SBR*)SBR::pSbrEnabled : (SBR*)SBR::pSbrDisabled;
        pSbr->sv00();
        if (!SBR::pSbrDisabled) {
            SBRDisabled* p = (SBRDisabled*)xnew(4);
            new (p) SBRDisabled;
            SBR::pSbrDisabled = p;
        }
        pSbr = SBR::pSbrDisabled;
        if ((WarnIsError > 1) + Nerrors == 0 && pIPM->ipm00() == 0)
            error((ErrorNumber)0x9a7, pIDBMgr->QueryPDBName((char*)pIDBMgr));
        if (pIPM->ipm04() == 0)
            MAIN_ICE(0xc2e);
        pIPM = 0;
        if (!Out_funcdef) {
            if (PC_fIdb || PC_fMr)
                pMRMgr->EndCompilation(((WarnIsError > 1) + Nerrors) != 0);
            if (!Prep && (PC_fDebug || PC_fPdb))
                CVTSEnd();
            ilsDB.closeFile();
            ilsLSym.closeFile();
            ilsGSym.closeFile();
            ilsExp.closeFile();
            if (PC_fDebug)
                ilsInit.closeFile();
            pIDBMgr->CloseNameServer();
        }
        pSigMgr->close();
        pSigMgr = 0;
    }
    if (StdoutFile) {
        if ((!I_stdoutfp || fclose(I_stdoutfp) != 0) && ExecutionState != ES(ES_FATAL) && ExecutionState != ES(ES_ABORT))
            fatal_varargs((FatalNumber)0x55, 0x154, StdoutFile ? StdoutFile : "", 'e', *_errno());
    }
    if (fflush(stdout) != 0 && ExecutionState != ES(ES_FATAL) && ExecutionState != ES(ES_ABORT))
        fatal_varargs((FatalNumber)0x55, 0x154, "", 'e', *_errno());
    PchInterrupt();
    if (PC_fClr && !Prep)
        ((MetaDataEmitter*)0)->SaveMetadata();
    SBREnabled* en = SBR::pSbrEnabled;
    if (en) {
        new (en) SBREnabled;
        free(en->m_p4);
        free(en);
        SBR::pSbrEnabled = 0;
    }
    if (SBR::pSbrDisabled) {
        free(SBR::pSbrDisabled);
        SBR::pSbrDisabled = 0;
    }
    CloseAllSources();
    SqmLogger.FlushToDisk(false);
    CleanupMemory();
    ExecutionState = ES(ES_CLEANED);
    if (HandlingControlC)
        OKToHandleCtrlC();
    return (WarnIsError > 1) + Nerrors;
}

// @ 0x10a49fd0
void __fastcall RewindForcedIncludes(bool fSkipHeader)
{
    bool fHeader = !PchUFlag && !fSkipHeader;
    bool fIncs = listForcedIncludes && listForcedIncludes->m_count != 0;
    bool fAsm = listForcedAssemblies && listForcedAssemblies->m_count != 0 && PC_fClr;
    if (!fHeader && !fIncs && !fAsm)
        return;
    Token::tokenLife.Push(LIFE_1);
    tokenOutputStack.newTOS(LIFE_1, false);
    if (fHeader) {
        tokenInputStack.m_pos = tokenOutputStack.m_top->m_stream->m_posA;
        SaveForcedToken(TOK_FORCEDOPT, 0);
        SaveForcedToken(TOK_FORCEDOPT, 1);
        SaveForcedToken(TOK_FORCEDOPT, 3);
    }
    if (fIncs) {
        for (unsigned short i = 0; listForcedIncludes && i < listForcedIncludes->m_count; i++)
            SaveForcedToken(TOK_FORCEDINC, (unsigned long)listForcedIncludes->m_items[i]);
    }
    FinishForcedStream();
}

// @ 0x10a4a2f0
char* __fastcall GetCurrentPath(void)
{
    wchar_t wbuf[0x106];
    char* out = (char*)LH(3).AllocEven(0x30c);
    if (PC_fNoCwd) {
        out[0] = '.';
        out[1] = 0;
        return out;
    }
    _wgetcwd(wbuf, 0x104);
    return WToUTF8((unsigned short*)wbuf, LIFE_3);
}

// @ 0x10a4a370
// regs: name ebx
int __fastcall OpenFileName(unsigned char* name)
{
    int fd = -1;
    for (int tries = 1; tries <= 1; tries++) {
        int cch = (int)strlen((char*)name) + 1;
        wchar_t* wname = (wchar_t*)LH(3).AllocEven((cch * 2 + 3) & ~3);
        UTF8ToUnicodeCch(name, cch, wname, cch);
        if (_wsopen_s(&fd, wname, _O_BINARY, _SH_DENYWR, 0) != EMFILE)
            break;
        CloseIncludeFile();                      // out of handles: close one and try once more
        if (fd != -1)
            break;
    }
    return fd;
}

// @ 0x10a4a410
void __fastcall CleanupMemory(void)
{
    if (pTheBrowserStatus) {
        free(pTheBrowserStatus);
        pTheBrowserStatus = 0;
    }
    if (PC_fClr)
        ((MetaDataEmitter*)0)->Release();
    ReallyDeallocAllZGbuffs();
    for (VirtualHeap* h = HeapManager::ActiveHeaps; h < HeapManager::ActiveHeaps + 7; h++)
        h->Destroy();
    ReleaseMacroBuffers();
    ((NameBuffer_t<char, 4096, 1048576>*)0)->Release();
    ((NameBuffer_t<unsigned short, 1024, 65536>*)0)->Release();
    ReleaseMemFiles();
    free(ifstack);
    if (pEncMemBufHeader)
        UnmapViewOfFile(pEncMemBufHeader);
}

// @ 0x10a4a4a0
void __fastcall ErrorCleanup(void)
{
    CloseAllSources();
    PchInterrupt();
    SBR::Interrupt();
    if (TPIMgr.m_pC) {
        TPIMgr.m_pC->Close(0);
        TPIMgr.m_pC = 0;
    }
    if (TPIMgr.m_pB) {
        TPIMgr.m_pB->Close();
        TPIMgr.m_pB = 0;
    }
    if (TPIMgr.m_pA) {
        TPIMgr.m_pA->Release();
        TPIMgr.m_pA = 0;
    }
    if (TPIMgr.m_pdb) {
        TPIMgr.m_pdb->Close();
        TPIMgr.m_pdb = 0;
    }
    fClosePDB = true;
    if (pIDBMgr)
        pIDBMgr->Cleanup();
    SqmLogger.FlushToDisk(true);
    CleanupMemory();
    ExecutionState = ES(ES_CLEANED);
    if (HandlingControlC)
        OKToHandleCtrlC();
}

// @ 0x10a4a560
// regs: code eax
void __fastcall ExitPass(int code)
{
    ULONG_PTR arg = code;
    RaiseException(0xe0005031, 0xc0000025, 1, &arg);
}

// @ 0x10a4a580
void __fastcall OKToHandleCtrlC(void)
{
    if (ExecutionState != ES(ES_CLEANED)) {
        if (ExecutionState == ES(ES_ABORT))
            return;
        if (g_cCtrlC > 0) {
            g_cCtrlC++;
            GaspAndDie(g_cCtrlC != 0);
            return;
        }
        ExecutionState = ES(ES_ABORT);
        g_cCtrlC++;
        ErrorCleanup();
    }
    if (hSemaphore)
        ReleaseSemaphore(hSemaphore, 1, 0);
    Sleep(0);
    ExitPass(0);
}

// @ 0x10a4a5e0
extern "C" void __stdcall AbortCompilerPass(int)
{
    if (!hSemaphore) {
        hSemaphore = CreateSemaphoreW(0, 0, 1, 0);
        if (hSemaphore) {
            HandlingControlC = 1;
            if (ExecutionState != ES(ES_CLEANED) && WaitForSingleObject(hSemaphore, 4000) == WAIT_TIMEOUT) {
                WriteMessage("Compiler terminating.  Please wait.", stdout);
                int i = 0;
                do {
                    if (ExecutionState == ES(ES_CLEANED) || WaitForSingleObject(hSemaphore, 2000) != WAIT_TIMEOUT)
                        break;
                    WriteMessageWorker(".", sizeof("."), stdout);
                    i++;
                } while (i < 30);
                WriteMessageWorker(" Abort complete.\n", sizeof(" Abort complete.\n"), stdout);
                if (i >= 30)
                    ExitProcess(0x8000);
            }
            CloseHandle(hSemaphore);
            hSemaphore = 0;
        }
    }
}

// @ 0x10a4a6d0
extern "C" int __stdcall DllMain(HMODULE hMod, DWORD reason, LPVOID)
{
    g_hDLLHandle2 = hMod;
    g_hDLLHandle = hMod;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hMod);
        if (g_fFirstAttach) {
            g_fFirstAttach = 0;
            void* p = xnew(0x3384);
            pInitDataOnHeap = p;
            memcpy(p, &FrontendDataStart, 0x3384);       // a pristine copy of the initialized data
            fSkipPDBOpen = false;
            return 1;
        }
    } else if (reason == DLL_PROCESS_DETACH && pInitDataOnHeap) {
        free(pInitDataOnHeap);
    }
    return 1;
}

// @ 0x10a4a770
int __fastcall DoStartupInits(void)
{
    int rc = 0;
    HINSTANCE__* h = UIHandle;
    if (g_fFirstInit == 0) {
        // a second call in this process: restore the initialized data, zero the bss
        memcpy(&FrontendDataStart, pInitDataOnHeap, (char*)&FrontendDataEnd - (char*)&FrontendDataStart);
        memset(&FrontendBssStart, 0, (char*)&FrontendBssEnd - (char*)&FrontendBssStart);
        UIHandle = h;
        fSkipPDBOpen = !fClosePDB;
    }
    g_fFirstInit = 0;
    GetSystemInfo(&systemInfo);
    for (void (__cdecl** pp)(void) = &InitFuncStart; pp < &InitFuncEnd; pp++) {
        if (*pp) {
            __try {
                (**pp)();
            } __except (CheckException(GetExceptionInformation(), 1)) {
                rc = 1;
            }
        }
    }
    return rc;
}

// @ 0x10a4a9a0
int __fastcall DoAtExitFuncs(void)
{
    int rc = 0;
    while (cAtExitFuncs > 0) {
        __try {
            cAtExitFuncs--;
            AtExitList[cAtExitFuncs]();
        } __except (CheckException(GetExceptionInformation(), 1)) {
            rc = 1;
        }
    }
    return rc;
}

// @ 0x10a4ab60
void __fastcall to_human(void)
{
    for (;;) {
        Token const* t = tokenInputStack.getToken();
        int kind = t->m_kind;
        if (kind == 0 || kind == 0xfb)
            return;
        if (kind == 0x101 || kind == 0x1ab || kind == 0x1ad)
            continue;
        char const* s;
        unsigned int cb;
        if (kind == 3 || kind == 0x21) {
            // a string/number token: its text and length are in the token
            s = (char const*)t->m_val;
            cb = *(unsigned short*)((char*)t + 0xc) - 1;
        } else if (kind == 2) {
            s = ((Id_t*)t->m_val)->m_name;
            cb = (unsigned int)strlen(s) + 1;
        } else {
            s = Tokstrings_text[kind];
            cb = (unsigned int)strlen(s) + 1;
        }
        WriteMessageWorker(s, cb, stdout);
    }
}

// @ 0x10a4ac50
// regs: this folded to &SqmLogger
void SqmLogger_t::FlushToDisk(bool fAbort)
{
    if (!SqmLogFile)
        return;
    int n = m_nCounts;
    m_fp = 0;
    if ((n == 0 || WriteSqmArray(0xd0, n, m_counts)) && !fAbort) {
        for (int i = 0; i < 13; i++) {
            if (GetIdForString(s_aSqmDefs[i].m_name)->m_defn != 0 && !WriteSqmDatapoint(0xd8, s_aSqmDefs[i].m_id))
                break;
        }
    }
    if (m_fp)
        fclose(m_fp);
}

// @ 0x10a4ace0
// regs: this on the stack
bool SqmLogger_t::OpenLog()
{
    if (m_fp)
        return true;
    int cch = (int)strlen(SqmLogFile) + 1;
    wchar_t* w = (wchar_t*)LH(3).AllocEven((cch * 2 + 3) & ~3);
    UTF8ToUnicodeCch((unsigned char*)SqmLogFile, cch, w, cch);
    m_fp = OpenClSqmLogFileForWriting((unsigned short*)w);
    return m_fp != 0;
}

// @ 0x10a4ad50
// regs: this esi
bool SqmLogger_t::WriteSqmDatapoint(unsigned short id, unsigned long value)
{
    if (!OpenLog())
        return false;
    struct { unsigned short id; unsigned char a, b; unsigned long v; } rec;
    rec.id = id;
    rec.a = 1;
    rec.b = 1;
    rec.v = value;
    return fwrite(&rec, 8, 1, m_fp) == 1;
}

// @ 0x10a4adb0
// regs: n ebx
bool SqmLogger_t::WriteSqmArray(unsigned short id, int n, unsigned long* data)
{
    if (!OpenLog())
        return false;
    struct { unsigned short id; unsigned char a, n; unsigned long v[9]; } rec;
    rec.id = id;
    rec.a = 8;
    rec.n = (unsigned char)n;
    for (int i = 0; i < n; i++)
        rec.v[i] = data[i];
    return fwrite(&rec, n * 4 + 4, 1, m_fp) == 1;
}

// @ 0x10a4ae20
template<> IdIdDict_t* __fastcall dict_new<IdIdDict_t, 251, 256>(lifetime_e)
{
    IdIdDict_t* d = (IdIdDict_t*)LH(0).AllocEven(0xc);
    if (d) {
        d->m_nBuckets = 251;
        d->m_life = LIFE_0;
        d->m_buckets = (IdIdBucket_t**)LH(0).AllocEven(251 * 4);
    }
    return d;
}

// @ 0x10a4ae70
template<> UsIdDict_t* __fastcall dict_new<UsIdDict_t, 31, 32>(lifetime_e)
{
    UsIdDict_t* d = (UsIdDict_t*)LH(0).AllocEven(0xc);
    if (d) {
        d->m_nBuckets = 31;
        d->m_life = LIFE_0;
        d->m_buckets = (UsIdBucket_t**)LH(0).AllocEven(31 * 4);
    }
    return d;
}

// @ 0x10a4ae70
template<> SymLongDict_t* __fastcall dict_new<SymLongDict_t, 31, 32>(lifetime_e)
{
    SymLongDict_t* d = (SymLongDict_t*)LH(0).AllocEven(0xc);
    if (d) {
        d->m_nBuckets = 31;
        d->m_life = LIFE_0;
        d->m_buckets = (SymLongBucket_t**)LH(0).AllocEven(31 * 4);
    }
    return d;
}

// @ 0x10a4ae70
template<> SymULDict_t* __fastcall dict_new<SymULDict_t, 31, 32>(lifetime_e)
{
    SymULDict_t* d = (SymULDict_t*)LH(0).AllocEven(0xc);
    if (d) {
        d->m_nBuckets = 31;
        d->m_life = LIFE_0;
        d->m_buckets = (SymULBucket_t**)LH(0).AllocEven(31 * 4);
    }
    return d;
}

// @ 0x10a4aec0
void __fastcall DelObjFile(void)
{
    int cch = (int)strlen(szFoName) + 1;
    wchar_t* w = (wchar_t*)LH(3).AllocEven((cch * 2 + 3) & ~3);
    UTF8ToUnicodeCch((unsigned char*)szFoName, cch, w, cch);
    _wunlink(w);
}

// @ 0x10a4af10
char* __fastcall szIDBName(void)
{
    static char rgchIDBName[0x302];                  // 0x10abc788
    if (rgchIDBName[0] == 0)
        formIDBName(rgchIDBName);
    return rgchIDBName;
}

// @ 0x10a4af30
// regs: this on the stack
void PositionGenerator_t::Initialize()
{
    m_state.m_head = 0;
    stack_Tnode* n = (stack_Tnode*)LH(0).AllocEven(8);
    n->m_v = true;
    n->m_next = m_state.m_head;
    m_state.m_head = n;
    m_map.m_cap = (this != &g_posgenPch ? 0x40 : 0x400);
    m_map.m_items = (PositionMapItem_t*)LH(0).AllocEven(m_map.m_cap * sizeof(PositionMapItem_t));
    m_map.m_count = 0;
    PositionMapItem_t* it = m_map.AllocItem();
    it->m_a = 0;
    it->m_b = 0;
    it->m_c = 0;
}
