// pch.obj: precompiled headers (/Yc create, /Yu use, persistent /Fp reuse). Status: src/c1/pch.md.
//
// A PCH file is: PchHd_s header (0x78) | PchC_s (the command-line options the PCH was built with, 0x9c8) | PchS_s
// (front-end statics, 0xdf4) | /Fo and /FR names | the IL sinks (exp, lsym, gsym, init, db) | the saved heaps |
// the directive stream. While creating (PchXState 1) the preprocessor routes every #include / #define / #pragma
// hdrstop through PchDir* which records it in PchDirMfile; while using (PchXState 2) the same calls compare the
// stream against what the PCH recorded and PchXRecover falls back to creating a fresh PCH on a mismatch.
#include "c1.h"
#include <mbctype.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/utime.h>

#define C1_FILE "pch.c"
#define PCH_ICE(line) fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, line)

/* local declarations: to merge into the shared headers */

// ---- enums
enum PchDirKind_t {
    PCHDIR_DONE = 0,        // consumed while matching
    PCHDIR_DEFINE = 1,      // #define: data = name\0 value\0, val = flags
    PCHDIR_INCLUDE = 2,     // header: val = segment, data = file name
    PCHDIR_HDRSTOP = 3,     // #pragma hdrstop tokens
    PCHDIR_CMDDEF = 4,      // -D on the command line
    PCHDIR_FORCEDINC = 5,   // /FI, /FU
    PCHDIR_PCHTIME = 6,
    PCHDIR_PATH = 7,        // current directory, -I paths
    PCHDIR_FILESTAMP = 8,   // header time stamp
    PCHDIR_IFEVAL = 9,
    PCHDIR_ID = 10,         // identifier seen (PchDirx from p0*.obj)
    PCHDIR_END = 0xc
};
enum PchXResCode_t { PCHX_NONE = 0, PCHX_1 = 1, PCHX_OK = 2, PCHX_RESTART = 3, PCHX_CREATED = 4 };
enum PchXState_t { PCHXSTATE_NONE = 0, PCHXSTATE_CREATE = 1, PCHXSTATE_USE = 2 };
enum FPM { FPM_0 = 0, FPM_4 = 4 };
enum SbrEmission { SBR_EMIT_0 = 0, SBR_EMIT_1 = 1, SBR_EMIT_PCH = 2 };
enum WarningNumber { };
enum PRAGMA_TYPE { PRAGMA_COMMENT = 0xb };
enum { FATAL_FLUSH = 0x58, FATAL_TRUNC = 0x59 };
class SaveAndRestoreMultibyteCodePage_t {            // 0x10a14900
public:
    SaveAndRestoreMultibyteCodePage_t(int);
    ~SaveAndRestoreMultibyteCodePage_t() { _setmbcp(m_old); }
    int m_old;
};
enum OPTYPE { };

// ---- records
struct PchDir_s {                                    // one directive in the stream
    long m_kind;                                     // +0x00 PchDirKind_t
    long m_cb;                                       // +0x04 bytes of data
    long m_val;                                      // +0x08
    unsigned char m_data[4];                         // +0x0c
};
static __forceinline PchDir_s* PchDirNext(PchDir_s* d)
{
    return (PchDir_s*)((char*)d + d->m_cb + 0xc);
}
struct PchDirHd {                                    // what mfwrite emits before the data
    long m_kind;
    long m_cb;
    long m_val;
};

struct mfblock {                                     // 0x800-byte block of a memfile_t
    unsigned char m_data[0x7f8];
    mfblock* m_next;                                 // +0x7f8
    unsigned long m_used;                            // +0x7fc bytes used, 0 = full
};
struct memfile_t {                                   // chain of mfblocks [C 0x10a26d20 mfflush]
    unsigned long m_pos;                             // +0x00 bytes written into the current block
    unsigned char* m_cur;                            // +0x04
    mfblock* m_blk;                                  // +0x08 current block
    mfblock* m_first;                                // +0x0c
};
void __fastcall mfwrite(void const* p, unsigned int cb, unsigned int n, memfile_t* mf);    // 0x10a26c20 (cb in eax)
void __fastcall mfcreate(memfile_t** ppmf);                                                 // 0x10a269f0
void __fastcall mffree(memfile_t** ppmf);                                                   // 0x10a26a90
unsigned int __fastcall mfflush(memfile_t* mf, _iobuf* fp, memfile_t* dst);                 // 0x10a26d20
bool __fastcall mfcompare(memfile_t* mf, unsigned char* p, unsigned long cb);               // 0x10a26da0
static __forceinline void mfrewind(memfile_t* mf)
{
    mfblock* b = mf->m_first;
    mf->m_blk = b;
    mf->m_pos = 0;
    mf->m_cur = (unsigned char*)b;
}

struct PchHd_s {                                     // 0x78 bytes, 0x10a8a308 (preset) and locPchHd 0x10ab6678 (read)
    char m_magic[12];                                // +0x00 "VCPCH0"
    unsigned long m_sig;                             // +0x0c 0x12517805
    unsigned long m_ver;                             // +0x10 0x0df478c8
    char m_build[0x14];                              // +0x14 "Dec  1 200622:57:19" (__DATE__ __TIME__ of c1)
    long m_cbLSym;                                   // +0x28 IL sink sizes [C 0x10a4ed70]
    long m_cbGSym;                                   // +0x2c
    long m_cbExp;                                    // +0x30
    long m_cbInit;                                   // +0x34
    long m_cbDB;                                     // +0x38
    long m_cbSbr;                                    // +0x3c browser info
    long m_cbExpHdr;                                 // +0x40 0xa40: the exp sink starts after this header
    long m_offPdb;                                   // +0x44 where the captured PDB data starts (0 = none)
    long m_cbTpi;                                    // +0x48 captured type PDB
    long m_cbIdb;                                    // +0x4c captured IDB
    long m_cbDirs;                                   // +0x50 directive stream
    long m_offDirs;                                  // +0x54
    long m_offHeaps;                                 // +0x58 saved heaps
    long m_nSegs;                                    // +0x5c
    long m_nSegsB;                                   // +0x60
    HINSTANCE m_hDll;                                // +0x64 g_hDLLHandle of the creating process
    long m_timeLo;                                   // +0x68 creation time (__time64_t)
    long m_timeHi;                                   // +0x6c
    unsigned long m_flags;                           // +0x70 bit 0 persistent, bit 1 build string valid
    long m_unk74;                                    // +0x74
};
C1_SIZE(PchHd_s, 0x78);

struct PchC_s {                                      // 0x9c8 bytes: the options a PCH was built with, 0x10a8b2e8
    unsigned char m_b00[4];
    unsigned char m_b04;                             // +0x04
    unsigned char m_b05;                             // +0x05 flipped (with a message) when it differs
    unsigned char m_b06[2];
    unsigned char m_b08, m_b09, m_b0a;               // +0x08..
    unsigned char m_b0b, m_b0c, m_b0d;               // +0x0b..
    unsigned char m_b0e[2];
    unsigned char m_b10;                             // +0x10
    unsigned char m_b11[3];
    bool m_fDebug;                                   // +0x14 /Zi or /Z7 (debug info)
    bool m_fDebugZ7;                                 // +0x15
    unsigned short m_cbFoName;                       // +0x16 strlen(szFoName) + 1
    unsigned short m_cbSbrName;                      // +0x18 strlen(SourceBrowserNamFlg) + 1
    unsigned char m_b1a;
    bool m_fNoRandom;                                // +0x1b
    unsigned char m_b1c[8];
    unsigned char m_b24, m_b25, m_b26;               // +0x24..
    unsigned char m_b27[9];
    unsigned char m_b30, m_b31;                      // +0x30
    unsigned char m_b32[2];
    unsigned long m_status;                          // +0x34 PstatGetStatus()
    unsigned char m_b38;
    unsigned char m_b39, m_b3a;                      // +0x39
    bool m_fClr;                                     // +0x3b /clr
    bool m_fClrOld;                                  // +0x3c /clr:oldSyntax
    unsigned char m_b3d;
    unsigned char m_b3e;                             // +0x3e /clr:safe
    unsigned char m_b3f;                             // +0x3f /clr:pure
    unsigned char m_b40[4];
    bool m_fMr;                                      // +0x44 /Gm
    bool m_fIdb;                                     // +0x45
    unsigned char m_b46[2];
    unsigned char m_b48, m_b49, m_b4a;               // +0x48
    unsigned char m_b4b[8];
    bool m_fPdb;                                     // +0x53 /Zi (PDB) rather than /Z7
    char m_szPdb[0x30a];                             // +0x54 the PDB name
    char m_szPchThru[0x30a];                         // +0x35e the /Yc /Yu header name
    char m_sz668[0x30a];                             // +0x668
    unsigned char m_pad972[2];
    unsigned char m_sigTpi[0x14];                    // +0x974 PDB signature
    unsigned char m_sigIdb[0x14];                    // +0x988 IDB signature
    unsigned char m_pad99c[8];
    unsigned long m_l9a4;                            // +0x9a4
    unsigned long m_l9a8;                            // +0x9a8
    unsigned long m_l9ac;                            // +0x9ac
    unsigned long m_l9b0;                            // +0x9b0
    unsigned char m_pad9b4[8];
    unsigned long m_l9bc;                            // +0x9bc
    unsigned long m_l9c0;                            // +0x9c0
    unsigned char m_pad9c4[4];
};
C1_SIZE(PchC_s, 0x9c8);

struct PdbSig { unsigned long m_a; unsigned char m_guid[16]; };          // 0x14 bytes
struct PDBSIG { unsigned long m_age; unsigned long m_sig; };

struct PositionMapItem_t {                           // PositionGenerator_t::PositionMapItem_t
    unsigned long m_start;
    unsigned long m_end;
    class Filename* m_file;
};
class PositionMap_t {                                // PositionGenerator_t::PositionMap_t (0x10a0e960, 0x10a0e9d0)
public:
    PositionMapItem_t* AllocItem();
    PositionMapItem_t* findPosition(unsigned long) const;
    unsigned char m_pad[0xc];
    PositionMapItem_t m_first;                       // +0x0c
};
struct stack_Tnode { bool m_v; stack_Tnode* m_next; };
template<class T, int N> class stack_T { public: stack_Tnode* m_head; };

class Id_t {                                         // interned identifier
public:
    unsigned char m_unk00[4];
    char* m_name;                                    // +0x04
};
class spId_t { public: Id_t* m_p; };
class Symbol_t {
public:
    void IncrementRefCount();                                                               // 0x10a352d0
    unsigned char m_unk00[0x20];
    unsigned long m_flags;                           // +0x20
};
Symbol_t* __fastcall DefaultSymbol(spId_t, unsigned char, lifetime_e);                     // 0x10a2a240
Id_t* __fastcall GetIdForString(char const*);                                               // 0x10a06de0

class Filename {                                     // file name symbol
public:
    static Id_t* __fastcall GetNormalizedIdForFileName(unsigned char*);                    // 0x10a59240
    unsigned char m_unk00[5];
    unsigned char m_b2 : 2;                          // +0x05
    unsigned char m_f2 : 1;                          // bit 2
    unsigned char m_f3 : 1;                          // bit 3
    unsigned char m_f4 : 1;                          // bit 4
    unsigned char m_b5 : 3;
    unsigned char m_unk06[0x0a];
    Filename* m_next;                                // +0x10
    unsigned char m_unk14[4];
    Id_t* m_id;                                      // +0x18
    unsigned long m_x1c, m_x20, m_x24;               // +0x1c
    PositionMap_t* m_map;                            // +0x28
};
struct SymScope {                                    // a symbol table level (virtual)
    virtual void sv0();
    virtual void sv1();
    virtual void sv2();
    virtual void sv3();
    virtual unsigned char** lookup(Id_t*);           // slot 4
};
struct WorkNode { unsigned char m_pad[4]; WorkNode* m_next; };
class SymbolTableManager_t {
public:
    Filename* GetFileNameSymbol(unsigned char*);                                            // 0x10a56f00
    Filename* PutNewFileNameSymbolWithNormalizedId(unsigned char*, Id_t*);                  // 0x10a56e50
    unsigned char m_pad0[8];
    SymScope* m_scopes[0x80];                        // +0x008
    unsigned char m_iScope;                          // +0x208
    unsigned char m_pad209[0xb];
    WorkNode* m_workList;                            // +0x214
    unsigned char m_pad218[4];
    Filename* m_fileList;                            // +0x21c
};

template<class T> struct s_list {
    unsigned short m_count;                          // +0x00
    unsigned short m_cap;                            // +0x02
    unsigned long m_pad04;
    T* m_items;                                      // +0x08
};
template<class T> struct s_listIter {
    s_list<T>* m_list;
    unsigned short m_i;
    T m_cur;                                         // +0x08
};
template<class T> s_list<T>* __fastcall ListNewSize(int n, lifetime_e);                     // 0x10a2ba60
template<class T> s_list<T>* __fastcall ListGrow(s_list<T>*);                               // 0x10a1ce80
template<class T> bool __fastcall FListIterNext(s_listIter<T>*);                            // 0x10a091d0
char* __fastcall pstrdup(char*, lifetime_e);                                                // 0x10a50320
template<class T>
s_list<T>* __fastcall ListItemsCopy(s_list<T>* src, lifetime_e life, T(__fastcall* copy)(T, lifetime_e));

// the ILSink class (ilsExp, ilsLSym ... are 0x330 bytes apart)
class ILSink {
public:
    void fopen(char* name, char* ext, char* mode);                                          // 0x10a53730
    int fclose();                                                                           // 0x10a53830
    void flushFile();                                                                       // 0x10a53870
    void closeFile();                                                                       // 0x10a53900
    void chwrite(unsigned char);                                                            // 0x10a1c4b0
    unsigned char m_pad0[0x20];
    FILE* m_fp;                                      // +0x20
    unsigned char m_pad24[0x30c];
};
extern ILSink ilsDB, ilsLSym, ilsGSym, ilsExp, ilsInit;

struct s_tree {                                      // 0x18-byte constant node op_toil lowers
    short m_op;                                      // +0x00 0x21
    unsigned char m_pad2[3];
    unsigned char m_sizeBits;                        // +0x05 bits 1..3: ValueSize
    unsigned char m_b6;                              // +0x06 3
    unsigned char m_pad7;
    void* m_type;                                    // +0x08
    unsigned long m_pad0c;
    __int64 m_value;                                 // +0x10
};
struct CurrentTreeWalker {
    s_tree* m_tree;
    unsigned long m_pad;
    unsigned char m_f8;                              // +0x08
};
extern CurrentTreeWalker currentTreeWalker;                                                 // 0x10abc5e0
unsigned char __fastcall ValueSize(__int64);                                                // 0x10a230e0
void __fastcall op_toil(OPTYPE, s_tree*);                                                   // 0x10a3b090

struct PchNode { PchNode* m_next; long m_pad; long m_val; };                               // chain of saved state

struct PchS_s {                                      // 0xdf4 bytes: front-end statics saved in the PCH, 0x10a8a4f0
    unsigned char m_pad000[8];
    unsigned long m_l08;                             // +0x008
    unsigned long m_l0c;                             // +0x00c
    unsigned char m_pad010[0x1c];
    PchNode** m_pStackA;                             // +0x02c
    PchNode** m_pStackB;                             // +0x030
    unsigned char m_pad034[0x2c];
    s_list<void*>* m_defs;                           // +0x060 copy of listDefs
    s_list<void*>* m_includes;                       // +0x064
    s_list<void*>* m_asmIncludes;                    // +0x068
    unsigned char m_pad06c[0x28];
    void* m_a94;                                     // +0x094
    unsigned char m_pad098[0x58];
    SymbolTableManager_t* m_symtab;                  // +0x0f0
    unsigned char m_pad0f4[0x750];
    unsigned long m_mrDeps;                          // +0x844
    unsigned char m_pad848[0x228];
    unsigned long m_la70;                            // +0xa70
    unsigned char m_pada74[0xc];
    unsigned long m_la80;                            // +0xa80
    unsigned char m_pada84[4];
    unsigned long m_rnd;                             // +0xa88 random id (CryptGenRandom)
    unsigned char m_pada8c[0x10];
    unsigned long m_flagsA9c;                        // +0xa9c bit 13 survives the fread
    unsigned char m_pada9c[8];
    PDBSIG m_tpiSig;                                 // +0xaa8 (age, sig)
    unsigned long m_idbAge;                          // +0xab0
    bool m_fSymMade;                                 // +0xab4
    char m_symName[0x30b];                           // +0xab5 name of the PCH symbol (FUN_10a4fea0)
    unsigned char m_padDC0[4];
    unsigned long m_posNext;                         // +0xdc4 PositionGenerator state
    PositionMap_t m_posMap;                          // +0xdc8
    unsigned char m_padde0[0x14];
};
C1_SIZE(PchS_s, 0xdf4);

// ---- classes owned by other modules (just what pch.obj calls)
class SBREnabled;
class SBRDisabled;
class SBR {                                          // browser info (sbr.obj); vtable slots named by offset
    LTCG_ROOTS;
public:
    virtual void sv00();
    virtual void sv04();                             // +0x04 called as pch creation ends
    virtual void sv08(); virtual void sv0c(); virtual void sv10(); virtual void sv14(); virtual void sv18();
    virtual void sv1c(); virtual void sv20(); virtual void sv24(); virtual void sv28(); virtual void sv2c();
    virtual void sv30(); virtual void sv34(); virtual void sv38();
    virtual void sv3c(char*);                        // +0x3c: the browser file name read from a PCH
    virtual void sv40();                             // +0x40
    virtual void sv44();                             // +0x44
    virtual char sv48();                             // +0x48
    void StartRgn(bool);                                                                    // 0x10a22960
    void adjustPchLine();                                                                   // 0x10a23020
    static SBR* __fastcall Disable();                                                       // 0x10a223d0
protected:
    static SbrEmission emission;                     // 0x10a8bda4
    static long offPastModule;                       // 0x10a8bda8
private:
    static SBREnabled* pSbrEnabled;                  // 0x10a8bdb0
    static SBRDisabled* pSbrDisabled;                // 0x10a8bdb4
};
extern SBR* pSbr;                                                                           // 0x10a8bdac

class PDBManager_t;
struct PdbIface {                                    // mspdb's PDB (vtable slots by offset)
    virtual void p00(); virtual void p04(); virtual void p08(); virtual void p0c(); virtual void p10();
    virtual unsigned long QueryAge();                // +0x14
    virtual void p18(); virtual void p1c(); virtual void p20();
    virtual int Commit();                            // +0x24
    virtual int Close();                             // +0x28
    virtual void p2c(); virtual void p30();
    virtual int SaveTo(int (__cdecl*)(void const*, long));  // +0x34
    virtual void p38(); virtual void p3c(); virtual void p40(); virtual void p44(); virtual void p48(); virtual void p4c();
    virtual void QuerySignature2(void*);             // +0x50
};
class ContribDB {
    friend class PDBManager_t;
    ~ContribDB();                                                                           // 0x10a5c030
    bool storeStream();                                                                     // 0x10a5c300
};
class PDBManager_t {                                 // 0x1c bytes (TPIMgr 0x10a8cf08, IDBMgr 0x10a8cf24)
public:
    PDBManager_t();                                                                         // 0x10a29550
    bool OpenPDBFile(char* name, PDBSIG* sig, unsigned long* age, long cb, char* mode, bool f);   // 0x10a5b6c0
    bool ClosePDBFile();                                                                    // 0x10a501e0
    bool QueryPCHContributor(char const* name, __int64* t);                                 // 0x10a5beb0
    void RecordPCHContributor(char const* name, __int64 t);                                 // 0x10a5bf10
    bool Commit();                                                                          // 0x10a5bf50
    char* QueryPDBName(char* const buf) const;                                              // 0x10a1c740
    PdbIface* m_pdb;                                 // +0x00
    unsigned long m_pad04[4];
    ContribDB* m_contrib;                            // +0x14
    bool m_fFlag;                                    // +0x18
    unsigned char m_pad19[3];
};
extern PDBManager_t TPIMgr, IDBMgr;

struct IncrParseMgr {                                // the incremental parse manager (vtable slots by offset)
    virtual int im00();                              // +0x00
    virtual int im04();
    virtual int im08();                              // +0x08 asserted at PchXCreate
    virtual int im0c(); virtual int im10(); virtual int im14(); virtual int im18(); virtual int im1c();
    virtual int im20(); virtual int im24(); virtual int im28(); virtual int im2c(); virtual int im30();
    virtual int im34(); virtual int im38(); virtual int im3c(); virtual int im40(); virtual int im44();
    virtual int im48(); virtual int im4c();
    virtual int im50(FPM*);                          // +0x50 asserted in PchCreate
    virtual int im54(FPM*);                          // +0x54 asserted in PchFinishUse
};
extern IncrParseMgr* pIPM;

class MRMgr_t {
public:
    bool StoreMRDependencies();                                                             // 0x10a59880
    bool RestoreMRDependencies();                                                           // 0x10a599a0
};
extern MRMgr_t* pMRMgr;                              // [I] `this` of the two calls (not in the PDB)
class MetaDataEmitter { public: void Initialize(); };                                       // 0x10a65360
class CapturePdb {
    LTCG_ROOTS;
public:
    static int __cdecl SaveToPch(void const*, long);                                                // 0x10a4c460
    static void __fastcall RestoreFromPch(char*, long);                                     // 0x10a4c570
private:
    static void __fastcall DumpRun();                                                       // 0x10a4c210
    static long* pcb;                                // 0x10a8a390
    static int chRun;                                // 0x10a8a394
    static long cRunLen;                             // 0x10a8a398
};
class CryptAPIWrapper {
    LTCG_ROOTS;
protected:
    static unsigned long m_hCryptProv;               // 0x10ab70c8
};
class WorkList_t {
    LTCG_ROOTS;
    static bool m_usingWorkList;                     // 0x10a9c8ef
};
class PositionGenerator_t {
public:
    static stack_T<bool, 0> m_state;                 // 0x10a9c8e0
};

// ---- functions of other modules
void __fastcall PchCheckDefs();
void __fastcall CVTSInit(bool, bool);                                                       // 0x10a1a3f0
void __fastcall CVEmitUsePch(char*);                                                        // 0x10a1bd90
void __fastcall CVEmitEndPch();                                                             // 0x10a1be00
void __fastcall DumpPchCVInfo();                                                            // 0x10a35010
void __fastcall PstatSetFlags(unsigned long);                                               // 0x10a536b0
unsigned long __fastcall PstatGetStatus();                                                  // 0x10a53600
void __fastcall RewindSourceFile();                                                         // 0x10a07350
void __fastcall RewindForcedIncludes(bool);                                                 // 0x10a49fd0
void __fastcall FixFileNamePointers();                                                      // 0x10a08c30
void __fastcall ResetCurrentSourceFile(Position, unsigned long);                            // 0x10a074a0
void __fastcall init_main3();                                                               // 0x10a486e0
void __fastcall formIDBName(char*);                                                         // 0x10a5c7a0
char* __fastcall szIDBName();
void __fastcall op_pragma(PRAGMA_TYPE);                                                     // 0x10a3d2a0
void __fastcall PushNewOpenFile(Filename*, int, int, bool, bool);                           // 0x10a07940
void __fastcall TokenStreamStack_setCurrentLineNumber(TokenStreamStack*, long);             // 0x10a09660 (member)
void __fastcall WriteMessage(char const*, FILE*);                                           // 0x10a08bd0
bool __fastcall fStrCleanCmp(unsigned char*, unsigned char*);                               // 0x10a16e60
char* __fastcall szDerivePchName(unsigned char*);                                           // 0x10a14650
unsigned short* __fastcall UTF8ToW(char const*, lifetime_e);                                // 0x10a09380
char* __fastcall __NMSG_TEXT(unsigned int);                                                 // 0x10a50550
char* __fastcall GetCurrentPath();                                                          // 0x10a4a2f0
char* __fastcall FullPath(char*, char const*, unsigned int);                                // 0x10a09070
void __fastcall CommandDef(char const*);                                                    // 0x10a08a00
int __fastcall fpop();                                                                      // 0x10a07f00
bool __cdecl warning(int, WarningNumber, ...);                                              // 0x10a50aa0

// ---- this module's functions (declarations first: they call each other)
void __fastcall PchWriteDirHd(PchDirKind_t, long, long);
void __fastcall PchWriteDirString(PchDirKind_t, long, unsigned char*);
PchXResCode_t __fastcall PchDirx(PchDirKind_t, long, unsigned char*);
PchXResCode_t __fastcall PchDirDefine(unsigned char*, unsigned char*, unsigned short);
long __fastcall PchDirifeval(long);
void __fastcall PchXSetMfile();
PchXResCode_t __fastcall PchDirLex();
unsigned long __fastcall PchTimeStamp(unsigned char*);
PchXResCode_t __fastcall PchDirInclude(unsigned char*);
void __fastcall PchDirPath(unsigned char*, int);
void __fastcall PchXCreate();
PchXResCode_t __fastcall PchXRecover();
PchXResCode_t __fastcall PchX();
void __fastcall PchXInit();
void __fastcall PchFinishUse(bool);
bool __fastcall PchUseCheck(bool);
void __fastcall PchUse();
void __fastcall OpenExpFile();
void __fastcall SetUpPchFile();
void __fastcall PchCreate();
void __fastcall PchInterrupt();
long __fastcall PchCopyFile(_iobuf*, _iobuf*, long);
void __fastcall FinishPchSetup();
void __fastcall PchAppendIL();
void __fastcall PchCopyIL(bool);
bool __fastcall ValidatePersistentPch();
void __fastcall PchInitPersistentCreate();
void __fastcall ReleaseMemFiles();

// ---- globals defined here
PchHd_s PchHd = { "VCPCH0", 0x12517805, 0x0df478c8, "Dec  1 200622:57:19", 0, 0, 0, 0, 0, 0, 0xa40 };   // 0x10a8a308
PchHd_s locPchHd;                                    // 0x10ab6678 the header read from a PCH file
PchS_s PchS;                                         // 0x10a8a4f0
PchC_s PchC;                                         // 0x10a8b2e8
PchC_s locPchC;                                      // 0x10ab6700
memfile_t* PchDirMfile;                              // 0x10a8a304
memfile_t* PchValMfile;                              // 0x10a8a380
short PchHdrCount;                                   // 0x10a8a384
bool PchXStaleHeader;                                // 0x10a8a386
unsigned short PchHdrCurrSeg;                        // 0x10a8a388
bool NewPchPFile;                                    // 0x10a8a38a
bool New2PchPFile;                                   // 0x10a8a38b
char* PchCreateMsg;                                  // 0x10a8a38c
long* CapturePdb::pcb;                               // 0x10a8a390
int CapturePdb::chRun;                               // 0x10a8a394
long CapturePdb::cRunLen;                            // 0x10a8a398
static bool s_fInterrupted;                          // 0x10a8cae0
FILE* Newfp;                                         // 0x10ab6674
PchXState_t PchXState;                               // 0x10ab66f0
PchDir_s* PchCurrDir;                                // 0x10ab66f4
PchDir_s* PchDirectives;                             // 0x10ab66f8
char* PchILBuf;                                      // 0x10ab66fc

// ---- globals defined in other modules
extern bool PchUFlag, PchCFlag;                      // 0x10a8a4e2, 0x10a8a4e3
extern unsigned char* PchCFile;                      // 0x10a8bcb4
extern bool PchXFlag;                                // 0x10a8bcb8
extern bool PchFileCreated;                          // 0x10a8bcbb
extern unsigned char* PchXFile;                      // 0x10a8bcbc
extern unsigned char* PchFinalFileName;              // 0x10a8bcc8
extern bool PchMustCreate;                           // 0x10a8bccc
extern bool PchFileNameFromCmdLine;                  // 0x10a8bccd
extern bool fPersistentPch;                          // 0x10a8bcce
extern bool PchReuseCVTypes;                         // 0x10a8bccf
extern bool Prep;                                    // 0x10a8bcdd
extern int Prep_ifstack;                             // 0x10a8bcf4
extern char* szFoName;                               // 0x10a8bd00
extern unsigned char* pStringBuffer;                 // 0x10a8bd1c
extern char* Basename;                               // 0x10a8bd28
extern FPM fpm;                                      // 0x10a8bd94
extern int Comment_type;                             // 0x10a8bddc
extern unsigned char* Comment_string;                // 0x10a8bde0
extern int Fdepth;                                   // 0x10a8be00
extern unsigned int* Contmap;                        // 0x10a8bf10
extern HINSTANCE g_hDLLHandle;                       // 0x10a8cef4
extern lifetime_e currentTreeLife;                   // 0x10a8a300
extern bool Cmd_noWorkList;                          // 0x10ab1de1
extern bool Out_funcdef;                             // 0x10ab1de3
extern int WarnIsError;                              // 0x10ab5dec
extern bool Nologo;                                  // 0x10ab5e71
extern char* SourceBrowserNamFlg;                    // 0x10ab5ea8
extern char* SourceBrowserNam;                       // 0x10ab5eb0
extern FILE* I_sbrfp;                                // 0x10ab5eb4
extern int Nerrors;                                  // 0x10ab5ec0
extern char* Input_file;                             // 0x10ab5ef0
extern s_list<void*>* listForcedAssemblies;          // 0x10ab5f08
extern s_list<void*>* listAssemblyIncludes;          // 0x10ab5f0c
extern s_list<void*>* listForcedIncludes;            // 0x10ab5f10
extern s_list<void*>* listDefs;                      // 0x10ab5f14
extern s_list<void*>* listIncludes;                  // 0x10ab5f18
extern Id_t* pCurId;                                 // 0x10ab5f44
extern bool fReusePersistPch;                        // 0x10ab5f6c
extern bool fGenPersistPch;                          // 0x10ab5f6d
extern FILE* I_pchfp;                                // 0x10ab5f70
extern memfile_t* MF_inlinefunc;                     // 0x10aa54e4
class PrimaryParser;
extern PrimaryParser* CurrentPrimaryParser;          // 0x10a8bdbc

// Access to the private members the original reaches (scoring forwarders befriend c2root_access<N> via LTCG_ROOTS).
template<int> struct c2root_access;
template<> struct c2root_access<9001> {
    static SBR* sbr()                                // pSbr = SBR::pSbrEnabled ? pSbrEnabled : pSbrDisabled
    {
        SBR* p = (SBR*)SBR::pSbrEnabled;
        if (!SBR::pSbrEnabled)
            p = (SBR*)SBR::pSbrDisabled;
        return p;
    }
    static SbrEmission emission() { return SBR::emission; }
    static long offPastModule() { return SBR::offPastModule; }
    static bool usingWorkList() { return WorkList_t::m_usingWorkList; }
    static void destroyPchLifeHeaps() { HeapManager::DestroyPCHLifeHeaps(); }
    static void initPchLifeHeaps() { HeapManager::InitPCHLifeHeaps(); }
    static void captureInit(long* p) { CapturePdb::pcb = p; CapturePdb::chRun = -1; CapturePdb::cRunLen = 0; *p = 0; }
    static unsigned long& cryptProv() { return CryptAPIWrapper::m_hCryptProv; }
};
typedef c2root_access<9001> PchAccess;

#define TOKPOS (*(unsigned long*)&tokenInputStack)   // the scanner's position (first dword of tokenInputStack)
#define WPATH(s) ((wchar_t*)UTF8ToW((char*)(s), LIFE_3))
#define IOERR(n, id, file) fatal_io_CRT((FatalNumber)(n), (id), (file))

static void PchFinishSbr(bool fPchCreate);                        // 0x10a4eec0
static bool PchFindDir(unsigned int kind, unsigned char* str, bool fStopAtOther);   // 0x10a4f180
static char* PchMangleName(char* dst, unsigned char* src);                           // 0x10a4fd70
static int PchMakeSymName(char const* suffix);                                       // 0x10a4fea0
static void PchMarkSymbol();                                                         // 0x10a4ff90
static void PchAddInclude();                                                         // 0x10a4ffc0

// The position map item for a scanner position (Position::getFileName's lookup, inlined).
static __forceinline PositionMapItem_t* PchPosItem(unsigned long pos)
{
    if (PchS.m_posMap.m_first.m_start == pos)
        return &PchS.m_posMap.m_first;
    return PchS.m_posMap.findPosition(pos);
}

// @ 0x10a4afb0
// regs: ecx, edx, [esp+4]; the record is {third, second, first}: PchCreate writes (0, 0, 0xc) = the end marker
void __fastcall PchWriteDirHd(PchDirKind_t a, long b, long c)
{
    PchDirHd hd;
    hd.m_kind = c;
    hd.m_cb = b;
    hd.m_val = a;
    mfwrite(&hd, 0xc, 1, PchDirMfile);
}

// @ 0x10a4b000
// regs: str edi
void __fastcall PchWriteDirString(PchDirKind_t kind, long val, unsigned char* str)
{
    PchDirHd hd;
    hd.m_kind = kind;
    hd.m_cb = (unsigned short)(strlen((char*)str) + 1);
    hd.m_val = val;
    mfwrite(&hd, 0xc, 1, PchDirMfile);
    mfwrite(str, hd.m_cb, 1, PchDirMfile);
}

// Remember the identifier being scanned across a PchXRecover (which resets the heaps).
static __forceinline char* PchSaveCurId()
{
    char* name = pCurId->m_name;
    unsigned int cb = strlen(name) + 1;
    char* copy = (char*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((cb + 3) & ~3);
    memcpy(copy, name, cb);
    return copy;
}

// @ 0x10a4b080
// regs: str ecx, kind edx (val folded to 0)
PchXResCode_t __fastcall PchDirx(PchDirKind_t kind, long val, unsigned char* str)
{
    if (PchXState == PCHXSTATE_CREATE) {
        PchWriteDirString(kind, val, str);
        return PCHX_OK;
    }
    if (PchCurrDir->m_kind == kind && PchCurrDir->m_val == val
        && memcmp(PchCurrDir->m_data, str, (short)PchCurrDir->m_cb) == 0) {
        PchCurrDir = PchDirNext(PchCurrDir);
        return PCHX_OK;
    }
    char* name = PchSaveCurId();
    PchXResCode_t r = PchXRecover();
    if (r == PCHX_RESTART)
        GetIdForString(name);
    return r;
}

// @ 0x10a4b1b0
PchXResCode_t __fastcall PchDirDefine(unsigned char* name, unsigned char* value, unsigned short flags)
{
    if (PchXState == PCHXSTATE_CREATE) {
        PchDirHd hd;
        hd.m_kind = PCHDIR_DEFINE;
        hd.m_cb = (unsigned short)(strlen((char*)name) + 1) + (unsigned short)(strlen((char*)value) + 1);
        hd.m_val = flags;
        mfwrite(&hd, 0xc, 1, PchDirMfile);
        mfwrite(name, (unsigned short)(strlen((char*)name) + 1), 1, PchDirMfile);
        mfwrite(value, (unsigned short)(strlen((char*)value) + 1), 1, PchDirMfile);
        return PCHX_OK;
    }
    PchDir_s* first = PchCurrDir;
    PchDir_s* d = PchCurrDir;
    for (;;) {
        if (d->m_kind != PCHDIR_DONE) {
            if (d->m_kind != PCHDIR_DEFINE) {
                char* saved = PchSaveCurId();
                PchXResCode_t r = PchXRecover();
                if (r == PCHX_RESTART)
                    GetIdForString(saved);
                return r;
            }
            if ((unsigned short)d->m_val == flags && strcmp((char*)d->m_data, (char*)name) == 0) {
                char* pv = (char*)d->m_data + strlen((char*)d->m_data) + 1;
                if (strcmp(pv, (char*)value) == 0) {
                    d->m_kind = PCHDIR_DONE;
                    while (first->m_kind == PCHDIR_DONE) {
                        first = PchDirNext(first);
                        PchCurrDir = first;
                    }
                    return PCHX_OK;
                }
            }
        }
        d = PchDirNext(d);
    }
}

// @ 0x10a4b3d0
// regs: val esi
long __fastcall PchDirifeval(long val)
{
    if (Fdepth != 0)
        fpop();
    if (PchXState == PCHXSTATE_CREATE) {
        PchDirHd hd;
        hd.m_kind = PCHDIR_IFEVAL;
        hd.m_cb = 0;
        hd.m_val = val;
        mfwrite(&hd, 0xc, 1, PchDirMfile);
    } else if (PchXState == PCHXSTATE_USE) {
        long r = PchCurrDir->m_val;
        PchCurrDir = PchDirNext(PchCurrDir);
        return r;
    }
    return val;
}

// @ 0x10a4b460
// Point the scanner at the saved #pragma hdrstop tokens (PchValMfile) as if they were a file.
void __fastcall PchXSetMfile()
{
    unsigned long pos = TOKPOS;
    PositionMapItem_t* it = PchPosItem(pos);
    long line = it->m_end - it->m_start;
    mfrewind(PchValMfile);
    if (MF_inlinefunc != PchValMfile) {
        mffree(&MF_inlinefunc);
        MF_inlinefunc = PchValMfile;
    }
    unsigned char* name = tokenInputStack.m_pos.getFileName();
    mfrewind(MF_inlinefunc);
    Filename* f = PchS.m_symtab->GetFileNameSymbol(name);
    PushNewOpenFile(f, 2, -2, false, false);
    TokenStreamStack_setCurrentLineNumber(&tokenInputStack, line + pos);
    Current_char = Current_char + 1;
}

// @ 0x10a4b520
PchXResCode_t __fastcall PchDirLex()
{
    bool fCreate = PchXState == PCHXSTATE_CREATE;
    PchValMfile->m_blk->m_used = PchValMfile->m_pos;
    mfrewind(PchValMfile);
    PchDir_s* dir = PchCurrDir;
    if (fCreate) {
        unsigned char* p = PchValMfile->m_cur;
        if ((Contmap[p[7]] & 3) != 0 || strncmp((char*)p, "hdrstop", 7) != 0) {
            mfrewind(PchValMfile);
            long cb = 0;
            for (mfblock* b = PchValMfile->m_first; b; b = b->m_next)
                cb += b->m_used == 0 ? 0x7f8 : (unsigned short)b->m_used;
            PchDirHd hd;
            hd.m_kind = PCHDIR_HDRSTOP;
            hd.m_cb = cb;
            hd.m_val = 0;
            mfwrite(&hd, 0xc, 1, PchDirMfile);
            mfflush(PchValMfile, 0, PchDirMfile);
        }
        PchXSetMfile();
        return PCHX_OK;
    }
    if (dir->m_kind == PCHDIR_HDRSTOP && mfcompare(PchValMfile, (unsigned char*)dir->m_data, dir->m_cb)) {
        PchCurrDir = PchDirNext(dir);
        return PCHX_OK;
    }
    PchXResCode_t r = PchXRecover();
    if (r == PCHX_RESTART)
        PchXSetMfile();
    return r;
}

// @ 0x10a4b6a0
// regs: name ebx
unsigned long __fastcall PchTimeStamp(unsigned char* name)
{
    struct _stat64i32 st;
    int r = _wstat64i32(WPATH(name), &st);
    return r != 0 ? 0 : (unsigned long)st.st_mtime;
}

// @ 0x10a4b700
// regs: name eax
PchXResCode_t __fastcall PchDirInclude(unsigned char* name)
{
    if (PchXState == PCHXSTATE_CREATE) {
        PchWriteDirString(PCHDIR_INCLUDE, PchHd.m_nSegs, name);
        PchHdrCount--;
        if (PchHdrCount != 0 && PchXFile && fStrCleanCmp(PchXFile, name))
            PchHdrCount = 0;
        return PCHX_OK;
    }
    if (PchCurrDir->m_kind == PCHDIR_INCLUDE && fStrCleanCmp(name, PchCurrDir->m_data)) {
        PchHdrCurrSeg = (unsigned short)PchCurrDir->m_val;
        PchHdrCount++;
        PchCurrDir = PchDirNext(PchCurrDir);
        while (PchCurrDir->m_kind == PCHDIR_FILESTAMP) {
            if ((unsigned long)PchCurrDir->m_val != PchTimeStamp(PchCurrDir->m_data))
                PchXStaleHeader = true;
            PchCurrDir = PchDirNext(PchCurrDir);
        }
        return PCHX_OK;
    }
    return PchXRecover();
}

// @ 0x10a4b7e0
void __fastcall PchDirPath(unsigned char* name, int fd)
{
    struct _stat64i32 st;
    _fstat64i32(fd, &st);
    PchWriteDirString(PCHDIR_FILESTAMP, (long)st.st_mtime, name);
}

// @ 0x10a4b810
void __fastcall PchXCreate()
{
    if (PchMustCreate)
        return;
    PchXState = PCHXSTATE_CREATE;
    if (I_pchfp) {
        IOGlobalVal = fclose(I_pchfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_CLOSE, 0x158, PchPFile);
    }
    if (PchDirectives) {
        free(PchDirectives);
        PchCurrDir = 0;
        PchDirectives = 0;
    }
    PchMustCreate = true;
    mfcreate(&PchDirMfile);
    if (!pIPM->im08())
        PCH_ICE(0x26a);
    pSbr = PchAccess::sbr();
    pSbr->sv44();
    if (Fdepth == 0)
        pSbr->StartRgn(true);
    if (!Prep && !Out_funcdef && PchC.m_fDebug)
        CVTSInit(false, false);
    for (unsigned short i = 0; listDefs && i < listDefs->m_count; i++)
        PchDirDefine((unsigned char*)"", (unsigned char*)listDefs->m_items[i], 0);
    PchDirx(PCHDIR_PATH, 0, (unsigned char*)GetCurrentPath());
    for (unsigned short i = 0; listIncludes && i < listIncludes->m_count; i++)
        PchDirx(PCHDIR_PATH, 0, (unsigned char*)listIncludes->m_items[i]);
    for (unsigned short i = 0; listAssemblyIncludes && i < listAssemblyIncludes->m_count; i++)
        PchDirx(PCHDIR_PATH, 0, (unsigned char*)listAssemblyIncludes->m_items[i]);
}

// @ 0x10a4b9b0
PchXResCode_t __fastcall PchXRecover()
{
    char msg[0x100];
    if (!PchXStaleHeader && PchCurrDir->m_kind == PCHDIR_END) {
        // everything matched: the PCH is good
        PchHd = locPchHd;
        PchFinishUse(false);
        free(PchDirectives);
        PchCurrDir = 0;
        PchDirectives = 0;
        if (PchC.m_fDebug)
            CVTSInit(false, true);
        PchXState = PCHXSTATE_NONE;
        if (!Nologo) {
            unsigned char* name = PchPFile;
            if (!name)
                name = (unsigned char*)szDerivePchName((unsigned char*)"vc80.pch");
            format(msg, __NMSG_TEXT(0x386), 0x100, 0x15e, name);
            WriteMessageWorker(msg, strlen(msg) + 1, stderr);
        }
        return PCHX_RESTART;
    }
    // mismatch: decide whether to report it, then rebuild the PCH from here
    if (locPchHd.m_nSegsB == 0)
        locPchHd.m_nSegsB = locPchHd.m_nSegs;
    if (PchHdrCurrSeg == 0 || (locPchHd.m_nSegs << 7) / (int)PchHdrCurrSeg < 100
        || (locPchHd.m_nSegsB << 7) / (int)PchHdrCurrSeg < 0x50) {
        int nIncludes = 0;
        while (PchCurrDir->m_kind != PCHDIR_END) {
            if (PchCurrDir->m_kind == PCHDIR_INCLUDE)
                nIncludes++;
            PchCurrDir = PchDirNext(PchCurrDir);
        }
        int total = PchHdrCount + nIncludes;
        if (total == 0 || (PchHdrCount * 100) / total < 0x46)
            PchHdrCount = -1;
    }
    if (!Nologo) {
        if (PchHdrCount > 0)
            format(msg, __NMSG_TEXT(0x387), 0x100, (int)PchHdrCount, PchPFile);
        else
            format(msg, __NMSG_TEXT(0x386), 0x100, 0x160, PchPFile);
        size_t cb = strlen(msg) + 1;
        char* m = (char*)malloc(cb);
        if (!m)
            fatal(FATAL_NOMEM);
        PchCreateMsg = m;
        strcpy_s(m, cb, msg);
    }
    RewindSourceFile();
    PchXCreate();
    if (CurrentPrimaryParser) {
        RewindForcedIncludes(true);
        RaiseException(0xe0005032, 0xc0000025, 0, 0);
    }
    return PCHX_1;
}

// @ 0x10a4bc50
PchXResCode_t __fastcall PchX()
{
    PchValMfile->m_blk->m_used = PchValMfile->m_pos;
    if (PchXState == PCHXSTATE_CREATE) {
        pSbr->sv04();
        PchCreate();
        PchXState = PCHXSTATE_NONE;
        if (PchCreateMsg) {
            WriteMessageWorker(PchCreateMsg, strlen(PchCreateMsg) + 1, stderr);
            free(PchCreateMsg);
            PchCreateMsg = 0;
        }
        return PCHX_CREATED;
    }
    return PchXRecover();
}

// @ 0x10a4bcf0
// regs: file name edi
void __fastcall PchXInit()
{
    char msg[0x100];
    mfcreate(&PchDirMfile);
    PchXState = PCHXSTATE_USE;
    if (!PchPFile)
        PchPFile = (unsigned char*)szDerivePchName((unsigned char*)"vc80.pch");
    PchFinalFileName = PchPFile;
    I_pchfp = _wfsopen(WPATH(PchPFile), L"rb", 0x40);
    if (I_pchfp) {
        fread(&locPchHd, 1, 0x78, I_pchfp);
        if (ferror(I_pchfp))
            IOERR(FATAL_READ, 0x158, PchPFile);
        if (memcmp(locPchHd.m_magic, "VCPCH0", 7) == 0 && locPchHd.m_sig == 0x12517805 && locPchHd.m_ver == 0x0df478c8
            && ((locPchHd.m_flags & 2) == 0 || strcmp(locPchHd.m_build, PchHd.m_build) == 0)
            && locPchHd.m_cbDirs != 0 && (locPchHd.m_flags & 1) == 0) {
            fread(&locPchC, 1, 0x9c8, I_pchfp);
            if (PchC.m_fPdb && fStrCleanCmp((unsigned char*)PchC.m_szPdb, (unsigned char*)locPchC.m_szPdb))
                memcpy(PchC.m_szPdb, locPchC.m_szPdb, 0x30a);
            if (locPchC.m_b05 != PchC.m_b05) {
                bool f = PchC.m_b05 == 0;
                if (f)
                    format(msg, __NMSG_TEXT(0x38f), 0x100);
                else
                    format(msg, __NMSG_TEXT(0x390), 0x100);
                PchC.m_b05 = f;
                WriteMessage(msg, stderr);
                WriteMessage("\n", stderr);
            }
            if (memcmp(&PchC, &locPchC, 0x9c8) == 0) {
                PchDirectives = (PchDir_s*)malloc(locPchHd.m_cbDirs);
                if (!PchDirectives)
                    fatal(FATAL_NOMEM);
                IOGlobalVal = fseek(I_pchfp, locPchHd.m_offDirs, 0);
                if (IOGlobalVal != 0)
                    IOERR(FATAL_SEEK, 0, 0);
                fread(PchDirectives, 1, locPchHd.m_cbDirs, I_pchfp);
                PchCurrDir = PchDirectives;
                s_listIter<void*> it;
                it.m_list = listDefs;
                it.m_i = 0;
                while (FListIterNext(&it)) {
                    PchDirDefine((unsigned char*)"", (unsigned char*)it.m_cur, 0);
                    if (PchXState == PCHXSTATE_CREATE)
                        goto create;
                }
                PchDirx(PCHDIR_PATH, 0, (unsigned char*)GetCurrentPath());
                if (PchXState != PCHXSTATE_CREATE) {
                    it.m_list = listIncludes;
                    it.m_i = 0;
                    while (FListIterNext(&it)) {
                        PchDirx(PCHDIR_PATH, 0, (unsigned char*)it.m_cur);
                        if (PchXState == PCHXSTATE_CREATE)
                            goto create;
                    }
                    it.m_list = listAssemblyIncludes;
                    it.m_i = 0;
                    while (FListIterNext(&it)) {
                        PchDirx(PCHDIR_PATH, 0, (unsigned char*)it.m_cur);
                        if (PchXState == PCHXSTATE_CREATE)
                            goto create;
                    }
                    PchHdrCount = 0;
                    return;
                }
            }
        }
    }
create:
    if (!Nologo && !PchCreateMsg) {
        if (!I_pchfp)
            format(msg, __NMSG_TEXT(0x386), 0x100, 0x15f, PchPFile);
        else
            format(msg, __NMSG_TEXT(0x385), 0x100, 0x161, 0x160, PchPFile);
        size_t cb = strlen(msg) + 1;
        char* m = (char*)malloc(cb);
        if (!m)
            fatal(FATAL_NOMEM);
        PchCreateMsg = m;
        strcpy_s(m, cb, msg);
    }
    PchXCreate();
}

// ---- CapturePdb: run-length coder for the PDB data stored inside the PCH. 0xe5 n c = n copies of c.
// @ 0x10a4c210
void __fastcall CapturePdb::DumpRun()
{
    for (; cRunLen > 0xff; cRunLen -= 0x100) {
        putc(0xe5, I_pchfp);
        putc(0, I_pchfp);
        putc(chRun, I_pchfp);
        *pcb += 3;
    }
    if (cRunLen > 0) {
        if (cRunLen < 4 && chRun != 0xe5) {
            for (long i = 0; i < cRunLen; i++)
                putc(chRun, I_pchfp);
            *pcb += cRunLen;
            return;
        }
        putc(0xe5, I_pchfp);
        putc((int)cRunLen, I_pchfp);
        putc(chRun, I_pchfp);
        *pcb += 3;
    }
}

// @ 0x10a4c460
int __cdecl CapturePdb::SaveToPch(void const* p, long cb)
{
    if (p == 0) {
        DumpRun();
    } else {
        unsigned char const* q = (unsigned char const*)p;
        while (cb > 0) {
            cb--;
            if (*q == (unsigned int)chRun) {
                cRunLen++;
            } else {
                if (cRunLen == 1 && chRun != 0xe5) {
                    putc(chRun, I_pchfp);
                    *pcb += 1;
                } else {
                    DumpRun();
                }
                chRun = *q;
                cRunLen = 1;
            }
            q++;
        }
    }
    IOGlobalVal = ferror(I_pchfp);
    if (IOGlobalVal != 0)
        IOERR(FATAL_WRITE, 0x158, PchPFile);
    return 1;
}

// @ 0x10a4c570
// regs: both arguments on the stack
void __fastcall CapturePdb::RestoreFromPch(char* name, long cb)
{
    FILE* out = 0;
    _wfopen_s(&out, WPATH(name), L"wb");
    IOGlobalVal = out != 0;
    if (IOGlobalVal != 1)
        IOERR(FATAL_OPEN, 0x162, (unsigned char*)name);
    while (cb > 0) {
        int c = getc(I_pchfp);
        if (c == 0xe5) {
            int n = getc(I_pchfp);
            int v = getc(I_pchfp);
            cb -= 3;
            int count = n != 0 ? n : 0x100;
            while (count-- > 0)
                putc(v, out);
        } else {
            putc(c, out);
            cb--;
        }
    }
    IOGlobalVal = feof(I_pchfp) | ferror(I_pchfp);
    if (IOGlobalVal != 0)
        IOERR(FATAL_READ, 0x158, PchPFile);
    IOGlobalVal = ferror(out);
    if (IOGlobalVal != 0)
        IOERR(FATAL_WRITE, 0x162, (unsigned char*)name);
    IOGlobalVal = fclose(out);
    if (IOGlobalVal != 0)
        IOERR(FATAL_CLOSE, 0x162, (unsigned char*)name);
}

// @ 0x10a4c820
// -D options recorded in the PCH (PchS.m_defs) must all appear on this command line; a command-line -D the PCH
// does not have is processed now (CommandDef); a recorded one this line lacks is a warning.
void __fastcall PchCheckDefs()
{
    unsigned short i = 0;
    for (;;) {
        s_list<void*>* defs = PchS.m_defs;
        if (!listDefs || i >= listDefs->m_count) {
            for (unsigned short j = 0; defs && j < defs->m_count; j++) {
                char* s = (char*)defs->m_items[j];
                if (*s != '\0')
                    warning(1, (WarningNumber)0x28b, s);
            }
            return;
        }
        char* mine = (char*)listDefs->m_items[i++];
        unsigned int j = 0;
        for (;;) {
            if (!PchS.m_defs || j >= PchS.m_defs->m_count) {
                CommandDef(mine);
                break;
            }
            unsigned char* theirs = (unsigned char*)PchS.m_defs->m_items[j++];
            if (strcmp(mine, (char*)theirs) == 0) {
                *theirs = 0;                         // matched: blank it so the leftovers can be reported
                break;
            }
        }
    }
}

// The file-name symbol of the main source file (looked up, or made).
static __forceinline Filename* PchInputFileSym()
{
    Id_t* id = Filename::GetNormalizedIdForFileName((unsigned char*)Input_file);
    SymbolTableManager_t* st = PchS.m_symtab;
    for (Filename* f = st->m_fileList; f; f = f->m_next)
        if (f->m_id == id)
            return f;
    return st->PutNewFileNameSymbolWithNormalizedId((unsigned char*)Input_file, id);
}
#define ENC_AT(T, off) (*(T*)((char*)pEncMemBufHeader + (off)))

// @ 0x10a4c900
// Finish using a PCH: read the saved front-end state and heaps back, then check the PDB/IDB match.
void __fastcall PchFinishUse(bool fInit)
{
    char foName[0x310];
    char sbrName[0x310];
    PchCopyIL(PchC.m_fDebug && (locPchC.m_fDebugZ7 || (fReusePersistPch && !PchC.m_fPdb)));
    long ilEnd = ftell(I_pchfp);
    unsigned long pos = TOKPOS;
    PositionMapItem_t* it = PchPosItem(pos);
    unsigned long endPos = (it->m_end - it->m_start) + pos;
    TOKPOS = 0;
    if (PchHd.m_cbDirs != 0) {
        IOGlobalVal = fseek(I_pchfp, PchHd.m_offDirs + PchHd.m_cbDirs, 0);
        if (IOGlobalVal != 0)
            IOERR(FATAL_SEEK, 0x158, PchPFile);
    }
    fread(&locPchC, 1, 0x9c8, I_pchfp);
    PstatSetFlags(locPchC.m_status);
    if (PchXState == PCHXSTATE_USE)
        PchC = locPchC;
    long topA = (*PchS.m_pStackA)->m_val;
    unsigned int topB = PchC.m_b05;
    // keep the main file's symbol state across the reload of the saved statics
    Filename* f = PchInputFileSym();
    unsigned char fl2 = f->m_f2, fl3 = f->m_f3, fl4 = f->m_f4;
    unsigned long x1c = f->m_x1c, x20 = f->m_x20, x24 = f->m_x24;
    PositionMap_t* map = f->m_map;
    unsigned int bit13 = (PchS.m_flagsA9c >> 13) & 1;
    fread(&PchS, 1, 0xdf4, I_pchfp);
    PchS.m_flagsA9c ^= ((bit13 << 13) ^ PchS.m_flagsA9c) & 0x2000;
    if (locPchC.m_cbSbrName != 0)
        fread(sbrName, 1, locPchC.m_cbSbrName, I_pchfp);
    if (locPchC.m_cbFoName != 0)
        fread(foName, 1, locPchC.m_cbFoName, I_pchfp);
    PchAccess::destroyPchLifeHeaps();
    HeapManager::ThePCH.Create(PchPFile, ftell(I_pchfp));
    HeapManager::ThePCH.LoadFromPCH();
    PchAccess::initPchLifeHeaps();
    AllSAClasses::Reinitialize();
    PositionGenerator_t::m_state.m_head = 0;
    stack_Tnode* n = (stack_Tnode*)HeapManager::ActiveHeaps[LIFE_0].AllocEven(8);
    n->m_v = true;
    n->m_next = PositionGenerator_t::m_state.m_head;
    PositionGenerator_t::m_state.m_head = n;
    f = PchInputFileSym();
    f->m_x1c = x1c;
    f->m_x20 = x20;
    f->m_x24 = x24;
    f->m_f2 = fl2;
    f->m_f3 = fl3;
    f->m_f4 = fl4;
    f->m_map = map;
    if (PositionGenerator_t::m_state.m_head && PositionGenerator_t::m_state.m_head->m_v) {
        PchS.m_posNext++;
        PositionMapItem_t* item = map->AllocItem();
        item->m_start = PchS.m_posNext;
        item->m_end = endPos;
        item->m_file = f;
    }
    TOKPOS = PchS.m_posNext;
    FixFileNamePointers();
    if (pEncMemBufHeader) {
        // Edit and Continue: wait for the IDE, then take the source text length it hands over
        HANDLE h[3];
        h[1] = ENC_AT(HANDLE, 0x18);
        h[0] = ENC_AT(HANDLE, 0x1c);
        h[2] = OpenProcess(SYNCHRONIZE, 0, ENC_AT(DWORD, 0x20));
        DWORD r = WaitForMultipleObjects((h[2] != 0) + 2, h, 0, INFINITE);
        if (r != 0) {
            if (h[2])
                CloseHandle(h[2]);
            fatal(FATAL_ENC_ABORT);
        }
        if (h[2])
            CloseHandle(h[2]);
        unsigned long cb = ENC_AT(unsigned long, 8);
        MemFile_t* m = Ftop->m_mem;
        unsigned long avail = m->m_cb - m->m_left;
        if (cb < avail)
            avail = cb;
        m->m_cb = cb;
        m->m_cur = m->m_base + avail;
        m->m_left = cb - avail;
        Position p;
        memcpy(&p, &PchS.m_posNext, sizeof p);
        ResetCurrentSourceFile(p, avail);
    }
    if (fInit)
        init_main3();
    if (!pIPM->im54(&fpm))
        PCH_ICE(0x567);
    IOGlobalVal = fseek(I_pchfp, ilEnd, 0);
    if (IOGlobalVal != 0)
        IOERR(FATAL_SEEK, 0x158, PchPFile);
    PchFinishSbr(fpm == FPM_4);
    if (locPchC.m_cbSbrName != 0 && SourceBrowserNam && !PchXFlag && !fReusePersistPch)
        pSbr->sv3c(sbrName);
    if (PchC.m_fPdb) {
        PdbSig sig;
        unsigned long age = 0;
        if (TPIMgr.m_pdb) {
            sig.m_a = 0;
            TPIMgr.m_pdb->QuerySignature2(sig.m_guid);
            age = TPIMgr.m_pdb ? TPIMgr.m_pdb->QueryAge() : 0;
        }
        if (PchS.m_tpiSig.m_age > age || memcmp(&sig, locPchC.m_sigTpi, 0x14) != 0)
            error((ErrorNumber)0xb2b, PchC.m_szPdb, "pdb");
    }
    if (PchC.m_fIdb || PchC.m_fMr) {
        PdbSig sig;
        unsigned long age = 0;
        if (IDBMgr.m_pdb) {
            sig.m_a = 0;
            IDBMgr.m_pdb->QuerySignature2(sig.m_guid);
            age = IDBMgr.m_pdb ? IDBMgr.m_pdb->QueryAge() : 0;
        }
        if (PchS.m_idbAge > age || memcmp(&sig, locPchC.m_sigIdb, 0x14) != 0) {
            char* idb = szIDBName();
            error((ErrorNumber)0xb2b, idb, "idb");
        }
    }
    if (PchAccess::emission() == SBR_EMIT_PCH)
        pSbr->adjustPchLine();
    bool fCreate = fpm == FPM_4;
    if (Fdepth == 0)
        pSbr->StartRgn(fCreate);
    bool b = PchS.m_fSymMade;
    bool c = b;
    if (PchC.m_fDebug) {
        if (!locPchC.m_fDebugZ7) {
            if (fReusePersistPch && !PchC.m_fPdb) {
                CVTSInit(false, true);
                Comment_type = 7;
                Comment_string = (unsigned char*)"\x03";
                op_pragma(PRAGMA_COMMENT);
            } else {
                if (locPchC.m_fDebug && szFoName)
                    c = true;
                CVEmitUsePch(foName);
            }
            if (!PchXFlag && locPchC.m_szPchThru[0] != 0)
                b = true;
        } else {
            CVTSInit(false, true);
        }
    }
    if (c && !fPersistentPch && fStrCleanCmp((unsigned char*)foName, (unsigned char*)szFoName)) {
        if (!PchC.m_fPdb)
            warning(3, (WarningNumber)0x26e, szFoName);
        if (PchS.m_fSymMade)
            fatal_varargs((FatalNumber)0x356, szFoName);
        if (PchC.m_szPchThru[0] != 0)
            PchMarkSymbol();
    }
    if (b && !PchMustCreate) {
        if (!fPersistentPch)
            PchAddInclude();
        else
            PchMarkSymbol();
    }
    PchCheckDefs();
    PchNode* last = *PchS.m_pStackA;
    while (last->m_next)
        last = last->m_next;
    if (topA != last->m_val)
        warning(1, (WarningNumber)0x28d, 0x196);
    last = *PchS.m_pStackB;
    while (last->m_next)
        last = last->m_next;
    if (topB != (unsigned int)last->m_val)
        warning(1, (WarningNumber)0x28d, 0x1a5);
    PchC.m_l9ac = locPchC.m_l9ac;
    if (!PchMustCreate) {
        IOGlobalVal = fclose(I_pchfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_CLOSE, 0x158, PchPFile);
    }
    PchPFile = 0;
    if ((PchC.m_fIdb || PchC.m_fMr) && PchS.m_mrDeps != 0)
        ((MRMgr_t*)last)->RestoreMRDependencies();
    if (PchAccess::usingWorkList()) {
        for (WorkNode* w = PchS.m_symtab->m_workList; w; w = w->m_next)
            ((unsigned char*)w)[-7] &= 0xfd;
    }
    if (PchC.m_fClr)
        ((MetaDataEmitter*)last)->Initialize();
}

// Compare one option byte of this compile with the PCH's; (fQuiet) just say no, else warn.
#define PCH_OPT(cur, was, w, id) \
    if ((cur) != (was)) { if (fQuiet) return false; warning(1, (WarningNumber)(w), (id)); }

// @ 0x10a4d280
// regs: fQuiet ebx
bool __fastcall PchUseCheck(bool fQuiet)
{
    if (PchC.m_l9c0 != locPchC.m_l9c0) {
        if (fQuiet)
            return false;
        fatal_varargs((FatalNumber)0x5e, PchC.m_l9c0, locPchC.m_l9c0);
    }
    PCH_OPT(PchC.m_b26, locPchC.m_b26, 0x28c, 0x18a);
    PCH_OPT(PchC.m_b25, locPchC.m_b25, 0x28c, 0x19a);
    PCH_OPT(PchC.m_b24, locPchC.m_b24, 0x28c, 0x19b);
    PCH_OPT(PchC.m_b08, locPchC.m_b08, 0x28c, 0x18b);
    PCH_OPT(PchC.m_b09, locPchC.m_b09, 0x28c, 0x18c);
    PCH_OPT(PchC.m_b0a, locPchC.m_b0a, 0x28c, 0x18d);
    if (PchC.m_b0b != locPchC.m_b0b || PchC.m_b0c != locPchC.m_b0c || PchC.m_b0d != locPchC.m_b0d) {
        if (fQuiet)
            return false;
        warning(1, (WarningNumber)0x28c, 0x18e);
    }
    if (PchC.m_b49 != locPchC.m_b49 || PchC.m_b48 != locPchC.m_b48 || PchC.m_b4a != locPchC.m_b4a) {
        if (fQuiet)
            return false;
        warning(1, (WarningNumber)0x28c, 0x1ac);
    }
    PCH_OPT(PchC.m_b10, locPchC.m_b10, 0x28c, 0x18f);
    unsigned long status = PstatGetStatus();
    if (locPchC.m_status != status) {
        if (fQuiet)
            return false;
        warning(1, (WarningNumber)0x28d, 0x192);
    }
    PCH_OPT(PchC.m_b39, locPchC.m_b39, 0x28c, 0x1ab);
    PCH_OPT(PchC.m_b3a, locPchC.m_b3a, 0x28c, 0x1ad);
    if (PchC.m_fDebug == locPchC.m_fDebug) {
        if (PchC.m_fPdb != locPchC.m_fPdb) {
            if (fQuiet)
                return false;
            error((ErrorNumber)0xb27, PchC.m_fPdb ? "/Zi" : "/Z7");
        }
    } else {
        if (fQuiet)
            return false;
        if (PchC.m_fDebug && !locPchC.m_fDebug)
            warning(1, (WarningNumber)0x28a);
    }
    if (PchC.m_fClr != locPchC.m_fClr) {
        if (fQuiet)
            return false;
        error((ErrorNumber)0xb27, "/clr");
    }
    if (PchC.m_fClrOld != locPchC.m_fClrOld) {
        if (fQuiet)
            return false;
        error((ErrorNumber)0xb27, "/clr:oldSyntax");
    }
    if (PchC.m_b3f != locPchC.m_b3f) {
        if (fQuiet)
            return false;
        error((ErrorNumber)0xb27, "/clr:pure");
    } else if (PchC.m_b3e != locPchC.m_b3e) {
        if (fQuiet)
            return false;
        error((ErrorNumber)0xb27, "/clr:safe");
    }
    if (PchC.m_b30 != locPchC.m_b30 || PchC.m_b31 != locPchC.m_b31) {
        if (fQuiet)
            return false;
        if ((PchC.m_b30 && !locPchC.m_b30) || PchC.m_b31 != locPchC.m_b31) {
            warning(1, (WarningNumber)0x28c, 0x194);
            SourceBrowserNam = 0;
            PchC.m_b30 = 0;
        }
    }
    PCH_OPT(PchC.m_l9a4, locPchC.m_l9a4, 0x28c, 0x1a6);
    PCH_OPT(PchC.m_l9a8, locPchC.m_l9a8, 0x28c, 0x1a7);
    PCH_OPT(PchC.m_l9b0, locPchC.m_l9b0, 0x28c, 0x1aa);
    return true;
}

// @ 0x10a4d690
void __fastcall PchUse()
{
    unsigned char* name = PchPFile;
    if (PchC.m_l9b0 != 0)
        PchS.m_fSymMade = true;
    wchar_t const* mode = L"r+b";
    if (!fReusePersistPch)
        mode = L"rb";
    I_pchfp = _wfsopen(WPATH(name), mode, 0x20);
    if (!I_pchfp) {
        IOERR(FATAL_OPEN, 0x158, PchPFile);
        return;
    }
    fread(&PchHd, 1, 0x78, I_pchfp);
    if (memcmp(PchHd.m_magic, "VCPCH0", 7) != 0)
        fatal_varargs((FatalNumber)0x354, PchPFile);
    if (PchHd.m_sig != 0x12517805
        || ((PchHd.m_flags & 2) != 0 && memcmp(PchHd.m_build, "Dec  1 200622:57:19", 0x14) != 0)
        || PchHd.m_ver != 0x0df478c8)
        fatal_varargs((FatalNumber)0x355, PchPFile);
    if (PchHd.m_cbDirs != 0 && (PchHd.m_flags & 1) == 0)
        fatal_varargs((FatalNumber)0x354, PchPFile);
    if (PchHd.m_hDll != g_hDLLHandle)
        fatal_varargs((FatalNumber)0x35b, PchPFile);
    fread(&locPchC, 1, 0x9c8, I_pchfp);
    if (!PchUseCheck(false))
        return;
    if (PchC.m_fPdb) {
        SaveAndRestoreMultibyteCodePage_t cp(0);
        char fname1[0x300], ext1[0x300], fname2[0x300], ext2[0x300];
        _splitpath_s(PchC.m_szPdb, 0, 0, 0, 0, fname1, 0x2fe, ext1, 0x2fe);
        _splitpath_s(locPchC.m_szPdb, 0, 0, 0, 0, fname2, 0x2fe, ext2, 0x2fe);
        if (!fStrCleanCmp((unsigned char*)fname1, (unsigned char*)fname2)
            || !fStrCleanCmp((unsigned char*)ext1, (unsigned char*)ext2))
            error((ErrorNumber)0xb2a, 0x187, "/Fd", PchC.m_szPdb, "/Fd", locPchC.m_szPdb);
    }
    if (strcmp(PchC.m_szPchThru, locPchC.m_szPchThru) != 0 && !PchMustCreate && PchC.m_szPchThru[0] != 0)
        warning(1, (WarningNumber)0x28d, 0x195);
    if (!fReusePersistPch) {
        if (fGenPersistPch)
            PchWriteDirString(PCHDIR_PCHTIME, PchHd.m_timeLo, PchPFile);
    } else {
        IOGlobalVal = _futime64(_fileno(I_pchfp), 0);
        if (IOGlobalVal != 0)
            IOERR(FATAL_WRITE, 0x158, PchPFile);
        if (PchHd.m_offPdb != 0) {
            struct _stat64i32 st;
            if (_wstat64i32(WPATH(PchC.m_szPdb), &st) == -1 && *_errno() == ENOENT) {
                IOGlobalVal = fseek(I_pchfp, PchHd.m_offPdb, 0);
                if (IOGlobalVal != 0)
                    IOERR(FATAL_SEEK, 0x158, PchPFile);
                if (PchHd.m_cbTpi != 0)
                    CapturePdb::RestoreFromPch(PchC.m_szPdb, PchHd.m_cbTpi);
                if (PchHd.m_cbIdb != 0)
                    CapturePdb::RestoreFromPch(szIDBName(), PchHd.m_cbIdb);
            }
        }
    }
    PchFinishUse(false);
    if (PchAccess::usingWorkList() && !Cmd_noWorkList) {
        PchS.m_l08 = 0;
        PchS.m_l0c = 0;
        PchS.m_la70 = 0x13;
    }
}

// @ 0x10a4dac0
void __fastcall OpenExpFile()
{
    if (PchCFlag && !((!PchCFile && !PchPFile) || PchUFlag)) {
        if (!PchPFile)
            PchPFile = (unsigned char*)szDerivePchName(PchCFile);
        PchFinalFileName = PchPFile;
        ilsExp.fopen((char*)PchPFile, "", "wb");
        PchFileNameFromCmdLine = true;
    } else {
        ilsExp.fopen(Basename, "ex", "w+bT");
    }
    if (PchUFlag)
        return;
    // reserve the 0xa40-byte header: a constant node lowered into the exp sink, then back up over it
    s_tree* t = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
    t->m_b6 = 3;
    t->m_op = 0x21;
    t->m_type = PchS.m_a94;
    t->m_value = 0xa40;
    t->m_sizeBits ^= (ValueSize(0xa40) * 2 ^ t->m_sizeBits) & 0xe;
    s_tree* oldTree = currentTreeWalker.m_tree;
    unsigned char oldF8 = currentTreeWalker.m_f8;
    currentTreeWalker.m_f8 = 0;
    currentTreeWalker.m_tree = t;
    op_toil((OPTYPE)0x5b, t);
    currentTreeWalker.m_tree = oldTree;
    currentTreeWalker.m_f8 = oldF8;
    ilsExp.flushFile();
    fflush(ilsExp.m_fp);
    IOGlobalVal = fseek(ilsExp.m_fp, 0xa3f, 0);
    if (IOGlobalVal != 0)
        IOERR(FATAL_SEEK, 0x153, 0);
    ilsExp.chwrite(0);
    ilsExp.flushFile();
}

// @ 0x10a4dc80
// regs: edi
void __fastcall SetUpPchFile()
{
    char tmp[0x30a];
    if (PchUFlag) {
        // /Yu with an existing PCH to extend: write a new file with the old contents plus this compile's IL
        if (_wfopen_s(&Newfp, WPATH(PchPFile), L"w+b") != 0)
            IOERR(FATAL_OPEN, 0x158, PchPFile);
        New2PchPFile = true;
        rewind(I_pchfp);
        ilsExp.flushFile();
        fflush(ilsExp.m_fp);
        rewind(ilsExp.m_fp);
        char* buf = (char*)malloc(0x8000);
        if (!buf)
            fatal(FATAL_NOMEM);
        PchILBuf = buf;
        PchCopyFile(I_pchfp, Newfp, PchHd.m_cbExp + 0xa40);
        PchHd.m_cbExp += PchCopyFile(ilsExp.m_fp, Newfp, 0x7fffffff);
        PchS.m_la80 = PchHd.m_cbExp + 0xa40;
        ilsLSym.flushFile();
        fflush(ilsLSym.m_fp);
        rewind(ilsLSym.m_fp);
        PchCopyFile(I_pchfp, Newfp, PchHd.m_cbLSym);
        PchHd.m_cbLSym += PchCopyFile(ilsLSym.m_fp, Newfp, 0x7fffffff);
        ilsInit.flushFile();
        fflush(ilsInit.m_fp);
        rewind(ilsInit.m_fp);
        PchHd.m_cbInit = PchCopyFile(ilsInit.m_fp, Newfp, 0x7fffffff);
        ilsGSym.flushFile();
        fflush(ilsGSym.m_fp);
        rewind(ilsGSym.m_fp);
        PchHd.m_cbGSym = PchCopyFile(ilsGSym.m_fp, Newfp, 0x7fffffff);
        if (PchC.m_fDebug && (PchC.m_fDebugZ7 || (fGenPersistPch && !PchC.m_fPdb))) {
            ilsDB.flushFile();
            fflush(ilsDB.m_fp);
            rewind(ilsDB.m_fp);
            PchHd.m_cbDB = PchCopyFile(ilsDB.m_fp, Newfp, 0x7fffffff);
        }
        IOGlobalVal = fclose(I_pchfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_CLOSE, 0x153, 0);
        I_pchfp = Newfp;
        NewPchPFile = true;
        New2PchPFile = false;
        FinishPchSetup();
    } else {
        if (PchFileNameFromCmdLine) {
            ilsExp.flushFile();
            fflush(ilsExp.m_fp);
            I_pchfp = ilsExp.m_fp;
            ilsExp.fopen(Basename, "ex", "wb");
            PchFileNameFromCmdLine = false;
            NewPchPFile = true;
        } else {
            // the exp file becomes the PCH: rename it over the target
            strcpy_s(tmp, 0x30a, Basename);
            strcat_s(tmp, 0x30a, "ex");
            ilsExp.closeFile();
            if (_wremove(WPATH(PchPFile)) != 0 && *_errno() == EACCES)
                IOERR(FATAL_OPEN, 0x158, PchPFile);
            if (_wrename(WPATH(tmp), WPATH(PchPFile)) == 0) {
                I_pchfp = _wfsopen(WPATH(PchPFile), L"r+b", 0x40);
                if (!I_pchfp)
                    IOERR(FATAL_OPEN, 0x158, PchPFile);
                NewPchPFile = true;
                ilsExp.fopen(Basename, "ex", "wb");
            } else {
                switch (*_errno()) {
                case ENOENT:
                case EACCES:
                    IOERR(FATAL_OPEN, 0x158, PchPFile);
                    break;
                case EXDEV:
                    if (_wfopen_s(&I_pchfp, WPATH(PchPFile), L"wb") != 0)
                        IOERR(FATAL_OPEN, 0x158, PchPFile);
                    NewPchPFile = true;
                    ilsExp.fopen(Basename, "ex", "r+b");
                    PchILBuf = (char*)malloc(0x8000);
                    if (!PchILBuf)
                        fatal(FATAL_NOMEM);
                    PchCopyFile(ilsExp.m_fp, I_pchfp, 0x7fffffff);
                    free(PchILBuf);
                    break;
                case ENOSPC:
                    IOERR(FATAL_FLUSH, 0x158, PchPFile);
                    break;
                }
            }
        }
        IOGlobalVal = fflush(I_pchfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_FLUSH, 0x158, PchPFile);
        IOGlobalVal = fseek(I_pchfp, 0, SEEK_END);
        if (IOGlobalVal != 0)
            IOERR(FATAL_SEEK, 0x158, PchPFile);
        IOGlobalVal = ftell(I_pchfp);
        long size = IOGlobalVal;
        if (size == -1) {
            IOERR(FATAL_SIZE, 0x158, PchPFile);
            size = 0;
        }
        PchHd.m_cbExp = size - 0xa40;
        PchS.m_la80 = size;
        PchAppendIL();
    }
    ilsExp.flushFile();
    fflush(ilsExp.m_fp);
    rewind(ilsExp.m_fp);
    ilsLSym.flushFile();
    fflush(ilsLSym.m_fp);
    rewind(ilsLSym.m_fp);
    IOGlobalVal = _chsize_s(_fileno(ilsExp.m_fp), 0);
    if (IOGlobalVal != 0)
        IOERR(FATAL_TRUNC, 0x153, 0);
    IOGlobalVal = _chsize_s(_fileno(ilsLSym.m_fp), 0);
    if (IOGlobalVal != 0)
        IOERR(FATAL_TRUNC, 0x153, 0);
}

// @ 0x10a4e410
// regs: edi
void __fastcall PchCreate()
{
    PchHd.m_cbDirs = 0;
    PchHd.m_offDirs = 0;
    if (PchXState == PCHXSTATE_NONE && Prep_ifstack >= 0)
        error((ErrorNumber)0xb28);
    if ((WarnIsError > 1) + Nerrors != 0)
        return;
    if (!PchC.m_fNoRandom) {
        // a random id so that two PCHs of the same source can be told apart
        unsigned long& prov = PchAccess::cryptProv();
        if (prov == 0 && !CryptAcquireContextW((HCRYPTPROV*)&prov, 0, 0, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
            fatal((FatalNumber)0x79);
        unsigned long rnd;
        if (!CryptGenRandom(prov, 4, (BYTE*)&rnd))
            fatal((FatalNumber)0x79);
        PchS.m_rnd = rnd;
    } else {
        PchS.m_rnd = 0;
    }
    bool fMake;
    if (PchC.m_l9b0) {
        PchS.m_fSymMade = true;
        fMake = true;
    } else if (PchS.m_fSymMade) {
        fMake = true;
    } else if (PchC.m_fDebug && !PchC.m_fDebugZ7 && PchC.m_szPchThru[0] != 0) {
        fMake = true;
    } else {
        fMake = false;
    }
    if (fMake) {
        PchMakeSymName(PchC.m_szPchThru);
        strcpy_s(PchS.m_symName, 0x30b, (char*)pStringBuffer);
    }
    bool fCV = PchReuseCVTypes;
    if (fCV) {
        DumpPchCVInfo();
    } else if (PchC.m_fDebug && !PchC.m_fDebugZ7 && PchC.m_fClr) {
        CVEmitEndPch();
        fCV = true;
    }
    PchS.m_includes = ListItemsCopy<void*>(listIncludes, LIFE_0, (void*(__fastcall*)(void*, lifetime_e))pstrdup);
    PchS.m_asmIncludes = ListItemsCopy<void*>(listAssemblyIncludes, LIFE_0, (void*(__fastcall*)(void*, lifetime_e))pstrdup);
    PchS.m_defs = ListItemsCopy<void*>(listDefs, LIFE_0, (void*(__fastcall*)(void*, lifetime_e))pstrdup);
    if (PchC.m_fIdb || PchC.m_fMr)
        pMRMgr->StoreMRDependencies();
    if (szFoName)
        PchC.m_cbFoName = (unsigned short)(strlen(szFoName) + 1);
    if (SourceBrowserNam) {
        PchC.m_cbSbrName = (unsigned short)(strlen(SourceBrowserNamFlg) + 1);
        if (PchXState == PCHXSTATE_NONE)
            pSbr->sv40();
    }
    PchHd.m_flags ^= ((unsigned long)fPersistentPch ^ PchHd.m_flags) & 1;
    __int64 t = _time64(0);
    PchHd.m_timeLo = (long)t;
    PchHd.m_timeHi = (long)(t >> 32);
    if (fPersistentPch && !fEncCompile && TPIMgr.m_pdb)
        TPIMgr.RecordPCHContributor((char*)PchPFile, t);
    SetUpPchFile();
    if (!pIPM->im50(&fpm))
        PCH_ICE(0x9d5);
    if (Fdepth == 0)
        pSbr->StartRgn(fpm == FPM_4);
    if (PchXState == PCHXSTATE_CREATE || fGenPersistPch) {
        PchWriteDirHd(PCHDIR_DONE, 0, 0xc);
        PchDirMfile->m_blk->m_used = PchDirMfile->m_pos;
        IOGlobalVal = fflush(I_pchfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_FLUSH, 0x158, PchPFile);
        long off = ftell(I_pchfp);
        IOGlobalVal = off;
        if (off == -1)
            off = IOERR(FATAL_SIZE, 0x158, PchPFile);
        PchHd.m_offDirs = off;
        PchHd.m_cbDirs = mfflush(PchDirMfile, I_pchfp, 0);
    }
    PchC.m_status = PstatGetStatus();
    IOGlobalVal = fwrite(&PchC, 1, 0x9c8, I_pchfp);
    if (IOGlobalVal == -1)
        IOERR(FATAL_WRITE, 0x158, PchPFile);
    fwrite(&PchS, 1, 0xdf4, I_pchfp);
    fwrite(SourceBrowserNam, 1, PchC.m_cbSbrName, I_pchfp);
    fwrite(szFoName, 1, PchC.m_cbFoName, I_pchfp);
    if (VirtualHeap::PCHHeapExceeded) {
        VirtualHeap::emitPCHExceededFatal();
        return;
    }
    PchHd.m_offHeaps = ftell(I_pchfp);
    HeapManager::CreatePCH(PchPFile, PchHd.m_offHeaps);
    rewind(I_pchfp);
    IOGlobalVal = fwrite(&PchHd, 0x78, 1, I_pchfp);
    if (IOGlobalVal == -1)
        IOERR(FATAL_WRITE, 0x158, PchPFile);
    fwrite(PchUFlag ? &PchC : &locPchC, 1, 0x9c8, I_pchfp);
    PchFileCreated = true;
    IOGlobalVal = fclose(I_pchfp);
    if (IOGlobalVal == -1)
        IOERR(FATAL_CLOSE, 0x158, PchPFile);
    NewPchPFile = false;
    if (fMake)
        PchMarkSymbol();
    if (fCV && !PchC.m_fPdb) {
        Comment_type = 7;
        Comment_string = (unsigned char*)"\x03";
        op_pragma(PRAGMA_COMMENT);
    }
}

// @ 0x10a4e8d0
// Ctrl-C: remove the half-written PCH.
void __fastcall PchInterrupt()
{
    if (s_fInterrupted)
        return;
    if (!((PchMustCreate && (WarnIsError > 1) + Nerrors != 0) || PchFileNameFromCmdLine || New2PchPFile || NewPchPFile))
        return;
    s_fInterrupted = true;
    if (NewPchPFile) {
        IOGlobalVal = fclose(I_pchfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_CLOSE, 0x158, PchPFile);
        I_pchfp = 0;
    } else if (New2PchPFile) {
        IOGlobalVal = fclose(Newfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_CLOSE, 0x158, PchPFile);
        Newfp = 0;
    } else {
        if (!PchFileNameFromCmdLine) {
            s_fInterrupted = true;
            return;
        }
        IOGlobalVal = ilsExp.fclose();
        if (IOGlobalVal == -1)
            IOERR(FATAL_CLOSE, 0x158, PchPFile);
    }
    if (_wunlink(WPATH(PchPFile)) != 0)
        IOERR(FATAL_OPEN, 0x158, PchPFile);
    PchFileNameFromCmdLine = false;
    New2PchPFile = false;
    NewPchPFile = false;
}

// @ 0x10a4ea00
// Copy up to cb bytes of src to dst through PchILBuf (0x8000 bytes); returns the bytes copied.
// regs: src ebx, cb eax, dst [esp+4]
long __fastcall PchCopyFile(_iobuf* src, _iobuf* dst, long cb)
{
    long left = cb;
    for (;;) {
        size_t want = left >= 0x8000 ? 0x8000 : (unsigned short)left;
        size_t got = fread(PchILBuf, 1, want, src);
        left -= got;
        if (ferror(src))
            IOERR(FATAL_READ, 0x153, 0);
        IOGlobalVal = fwrite(PchILBuf, 1, got, dst);
        if (IOGlobalVal == -1)
            IOERR(FATAL_WRITE, 0x153, 0);
        if (got != 0x8000)
            return cb - left;
    }
}

// @ 0x10a4ead0
void __fastcall FinishPchSetup()
{
    if (SourceBrowserNam && (PchXState == PCHXSTATE_CREATE || fGenPersistPch)) {
        if (!PchILBuf) {
            PchILBuf = (char*)malloc(0x8000);
            if (!PchILBuf)
                fatal(FATAL_NOMEM);
        }
        IOGlobalVal = fflush(I_sbrfp);
        if (IOGlobalVal == -1)
            IOERR(FATAL_FLUSH, 0x153, 0);
        int r = fseek(I_sbrfp, PchAccess::offPastModule(), 0);
        IOGlobalVal = r == 0;
        if (r != 0)
            IOERR(FATAL_FLUSH, 0x153, 0);
        PchHd.m_cbSbr = PchCopyFile(I_sbrfp, I_pchfp, 0x7fffffff);
    }
    if (PchILBuf)
        free(PchILBuf);
    if (TPIMgr.m_pdb) {
        if (fGenPersistPch) {
            long off = ftell(I_pchfp);
            IOGlobalVal = off;
            if (off == -1)
                off = IOERR(FATAL_SIZE, 0x158, PchPFile);
            PchAccess::captureInit(&PchHd.m_cbTpi);
            PchHd.m_offPdb = off;
        }
        if (!TPIMgr.Commit() || (fGenPersistPch && !TPIMgr.m_pdb->SaveTo(CapturePdb::SaveToPch)))
            error((ErrorNumber)0x9a7, TPIMgr.QueryPDBName(PchC.m_szPdb));
    }
    if (IDBMgr.m_pdb) {
        if (fGenPersistPch) {
            long off = PchHd.m_offPdb;
            if (!TPIMgr.m_pdb) {
                IOGlobalVal = ftell(I_pchfp);
                off = IOGlobalVal;
                if (off == -1)
                    off = IOERR(FATAL_SIZE, 0x158, PchPFile);
            }
            PchHd.m_offPdb = off;
            PchAccess::captureInit(&PchHd.m_cbIdb);
        }
        if (!pIPM->im00() || !IDBMgr.Commit() || (fGenPersistPch && !IDBMgr.m_pdb->SaveTo(CapturePdb::SaveToPch)))
            error((ErrorNumber)0x9a7, IDBMgr.QueryPDBName(PchC.m_szPdb));
    }
}

// @ 0x10a4ed70
// Append the IL sinks to the PCH file being created.
void __fastcall PchAppendIL()
{
    PchILBuf = (char*)malloc(0x8000);
    if (!PchILBuf)
        fatal(FATAL_NOMEM);
    ilsLSym.flushFile();
    fflush(ilsLSym.m_fp);
    rewind(ilsLSym.m_fp);
    PchHd.m_cbLSym = PchCopyFile(ilsLSym.m_fp, I_pchfp, 0x7fffffff);
    ilsInit.flushFile();
    fflush(ilsInit.m_fp);
    rewind(ilsInit.m_fp);
    PchHd.m_cbInit = PchCopyFile(ilsInit.m_fp, I_pchfp, 0x7fffffff);
    ilsGSym.flushFile();
    fflush(ilsGSym.m_fp);
    rewind(ilsGSym.m_fp);
    PchHd.m_cbGSym = PchCopyFile(ilsGSym.m_fp, I_pchfp, 0x7fffffff);
    if (PchC.m_fDebug && (PchC.m_fDebugZ7 || (fGenPersistPch && !PchC.m_fPdb))) {
        ilsDB.flushFile();
        fflush(ilsDB.m_fp);
        rewind(ilsDB.m_fp);
        PchHd.m_cbDB = PchCopyFile(ilsDB.m_fp, I_pchfp, 0x7fffffff);
    }
    FinishPchSetup();
}

// @ 0x10a4eec0
// After the PCH is read back: bring the browser info across (or turn the browser off).
static void PchFinishSbr(bool fCreate)
{
    pSbr = PchAccess::sbr();
    if (fCreate || fReusePersistPch || !pSbr->sv48()) {
        pSbr->sv44();
        if (PchHd.m_cbSbr != 0 && (PchXFlag || fReusePersistPch)) {
            if (!PchILBuf) {
                PchILBuf = (char*)malloc(0x8000);
                if (!PchILBuf)
                    fatal(FATAL_NOMEM);
            }
            PchCopyFile(I_pchfp, I_sbrfp, PchHd.m_cbSbr);
        }
    } else {
        pSbr = SBR::Disable();
    }
    if (PchILBuf)
        free(PchILBuf);
}

// @ 0x10a4ef80
// Skip (or, with fCopyDB, copy) the IL sinks stored in the PCH: lsym/gsym go to their sinks unless a work list is in use.
void __fastcall PchCopyIL(bool fCopyDB)
{
    IOGlobalVal = fseek(I_pchfp, PchHd.m_cbLSym + 0xa40 + PchHd.m_cbExp, 0);
    if (IOGlobalVal != 0)
        IOERR(FATAL_SEEK, 0x158, PchPFile);
    PchILBuf = (char*)malloc(0x8000);
    if (!PchILBuf)
        fatal(FATAL_NOMEM);
    if (!PchAccess::usingWorkList()) {
        ilsInit.flushFile();
        fflush(ilsInit.m_fp);
        rewind(ilsInit.m_fp);
        PchCopyFile(I_pchfp, ilsInit.m_fp, PchHd.m_cbInit);
    } else if (PchHd.m_cbInit != 0) {
        IOGlobalVal = fseek(I_pchfp, PchHd.m_cbInit, 1);
        if (IOGlobalVal != 0)
            IOERR(FATAL_SEEK, 0, 0);
    }
    if (!PchAccess::usingWorkList()) {
        ilsGSym.flushFile();
        fflush(ilsGSym.m_fp);
        rewind(ilsGSym.m_fp);
        PchCopyFile(I_pchfp, ilsGSym.m_fp, PchHd.m_cbGSym);
    } else if (PchHd.m_cbGSym != 0) {
        IOGlobalVal = fseek(I_pchfp, PchHd.m_cbGSym, 1);
        if (IOGlobalVal != 0)
            IOERR(FATAL_SEEK, 0, 0);
    }
    if (fCopyDB) {
        ilsDB.flushFile();
        fflush(ilsDB.m_fp);
        rewind(ilsDB.m_fp);
        PchCopyFile(I_pchfp, ilsDB.m_fp, PchHd.m_cbDB);
        return;
    }
    if (PchHd.m_cbDB != 0) {
        IOGlobalVal = fseek(I_pchfp, PchHd.m_cbDB, 1);
        if (IOGlobalVal != 0)
            IOERR(FATAL_SEEK, 0, 0);
    }
}

// @ 0x10a4f180
// Persistent PCH validation: find (and consume) the recorded directive of this kind and text.
static bool PchFindDir(unsigned int kind, unsigned char* str, bool fStopAtOther)
{
    PchDir_s* first = PchCurrDir;
    PchDir_s* d = PchCurrDir;
    for (;;) {
        switch (d->m_kind) {
        case PCHDIR_CMDDEF:
        case PCHDIR_FORCEDINC:
        case PCHDIR_PATH:
            if ((unsigned int)d->m_kind == kind && d->m_val == 0 && memcmp(d->m_data, str, (short)d->m_cb) == 0) {
                d->m_kind = PCHDIR_DONE;
                while (first->m_kind == PCHDIR_DONE) {
                    first = PchDirNext(first);
                    PchCurrDir = first;
                }
                return true;
            }
            break;
        case PCHDIR_END:
            return false;
        }
        if (fStopAtOther)
            return false;
        d = PchDirNext(d);
    }
}

// Does every option the PCH was built with match this compile? (the long chain in ValidatePersistentPch)
#define PCH_SAME(f) (PchC.f == locPchC.f)

// @ 0x10a4f2b0
// Can the PCH named by /Fp be reused as is (/Yu with -Fp pointing at a persistent one)?
bool __fastcall ValidatePersistentPch()
{
    char msg[0x100];
    unsigned char* name = PchPFile;
    if (!PchPFile || PchUFlag)
        name = (unsigned char*)szDerivePchName(PchCFile);
    I_pchfp = _wfsopen(WPATH(name), L"rb", 0x20);
    if (!I_pchfp)
        return false;
    fread(&locPchHd, 1, 0x78, I_pchfp);
    if (ferror(I_pchfp))
        goto fail;
    if (memcmp(locPchHd.m_magic, "VCPCH0", 7) != 0 || locPchHd.m_sig != 0x12517805 || locPchHd.m_ver != 0x0df478c8)
        goto fail;
    if ((locPchHd.m_flags & 2) != 0 && strcmp(locPchHd.m_build, PchHd.m_build) != 0)
        goto fail;
    if ((locPchHd.m_flags & 1) == 0 || locPchHd.m_cbDirs == 0)
        goto fail;
    if (locPchHd.m_offPdb != 0) {
        struct _stat64i32 st;
        if (_wstat64i32(WPATH(PchC.m_szPdb), &st) != -1 || *_errno() != ENOENT) {
            __int64 t;
            bool ok;
            if (!TPIMgr.m_pdb) {
                PDBManager_t pm;
                if (!pm.OpenPDBFile(PchC.m_szPdb, (PDBSIG*)&PchS.m_tpiSig, 0, 0x1000, "r", false))
                    IOERR(FATAL_OPEN, 0x158, (unsigned char*)PchC.m_szPdb);
                ok = pm.QueryPCHContributor((char*)name, &t) && (long)t == locPchHd.m_timeLo
                     && (long)(t >> 32) == locPchHd.m_timeHi;
                if (!pm.ClosePDBFile())
                    error((ErrorNumber)0x9a7, PchC.m_szPdb);
                if (!ok)
                    goto fail;
            } else {
                ok = TPIMgr.QueryPCHContributor((char*)name, &t) && (long)t == locPchHd.m_timeLo
                     && (long)(t >> 32) == locPchHd.m_timeHi;
                if (!ok)
                    goto fail;
            }
        }
    }
    fread(&locPchC, 1, 0x9c8, I_pchfp);
    if (ferror(I_pchfp) || !fStrCleanCmp((unsigned char*)PchC.m_sz668, (unsigned char*)locPchC.m_sz668))
        goto fail;
    if (!(PCH_SAME(m_l9c0) && PCH_SAME(m_b26) && PCH_SAME(m_b25) && PCH_SAME(m_b24) && PCH_SAME(m_b08)
          && PCH_SAME(m_b09) && PCH_SAME(m_b0a) && PCH_SAME(m_b0b) && PCH_SAME(m_b0c) && PCH_SAME(m_b0d)
          && PCH_SAME(m_b49) && PCH_SAME(m_b48) && PCH_SAME(m_b4a) && PCH_SAME(m_b10)
          && PstatGetStatus() == locPchC.m_status && PCH_SAME(m_b39) && PCH_SAME(m_b3a) && PCH_SAME(m_fDebug)
          && PCH_SAME(m_fPdb) && PCH_SAME(m_fClr) && PCH_SAME(m_fClrOld) && PCH_SAME(m_b3f) && PCH_SAME(m_b3e)
          && PCH_SAME(m_b30) && PCH_SAME(m_b31) && PCH_SAME(m_l9a4) && PCH_SAME(m_l9a8) && PCH_SAME(m_l9b0)
          && PCH_SAME(m_l9bc)))
        goto fail;
    PchDirectives = (PchDir_s*)malloc(locPchHd.m_cbDirs);
    if (!PchDirectives)
        fatal(FATAL_NOMEM);
    fseek(I_pchfp, locPchHd.m_offDirs, 0);
    if (ferror(I_pchfp))
        goto fail;
    fread(PchDirectives, 1, locPchHd.m_cbDirs, I_pchfp);
    if (ferror(I_pchfp))
        goto fail;
    {
        s_listIter<void*> it;
        PchCurrDir = PchDirectives;
        it.m_list = listDefs;
        it.m_i = 0;
        while (FListIterNext(&it))
            if (!PchFindDir(PCHDIR_CMDDEF, (unsigned char*)it.m_cur, false))
                goto fail;
        if (!PchFindDir(PCHDIR_PATH, (unsigned char*)GetCurrentPath(), true))
            goto fail;
        it.m_list = listIncludes;
        it.m_i = 0;
        while (FListIterNext(&it))
            if (!PchFindDir(PCHDIR_PATH, (unsigned char*)it.m_cur, true))
                goto fail;
        it.m_list = listAssemblyIncludes;
        it.m_i = 0;
        while (FListIterNext(&it))
            if (!PchFindDir(PCHDIR_PATH, (unsigned char*)it.m_cur, true))
                goto fail;
        it.m_list = listForcedIncludes;
        it.m_i = 0;
        while (FListIterNext(&it))
            if (!PchFindDir(PCHDIR_FORCEDINC, (unsigned char*)it.m_cur, true))
                goto fail;
        it.m_list = listForcedAssemblies;
        it.m_i = 0;
        while (FListIterNext(&it))
            if (!PchFindDir(PCHDIR_FORCEDINC, (unsigned char*)it.m_cur, true))
                goto fail;
    }
    do {
        bool same;
        if (PchCurrDir->m_kind == PCHDIR_PCHTIME) {
            FILE* f = _wfsopen(WPATH(PchCurrDir->m_data), L"rb", 0x20);
            if (!f)
                goto fail;
            PchHd_s hd;
            fread(&hd, 1, 0x78, f);
            int err = ferror(f);
            fclose(f);
            if (err)
                goto fail;
            same = PchCurrDir->m_val == hd.m_timeLo;
        } else if (PchCurrDir->m_kind == PCHDIR_FILESTAMP) {
            same = (unsigned long)PchCurrDir->m_val == PchTimeStamp(PchCurrDir->m_data);
        } else {
            goto fail;
        }
        if (!same)
            goto fail;
        PchCurrDir = PchDirNext(PchCurrDir);
    } while (PchCurrDir->m_kind != PCHDIR_END);
    free(PchDirectives);
    PchCurrDir = 0;
    PchDirectives = 0;
    fclose(I_pchfp);
    I_pchfp = 0;
    if (!Nologo) {
        format(msg, __NMSG_TEXT(0x386), 0x100, 0x38c, name);
        WriteMessage(msg, stderr);
    }
    return true;
fail:
    fclose(I_pchfp);
    I_pchfp = 0;
    return false;
}

// @ 0x10a4fab0
// Record the command line (-D, the paths, forced includes) as the directive stream of a persistent PCH.
void __fastcall PchInitPersistentCreate()
{
    mfcreate(&PchDirMfile);
    for (unsigned short i = 0; listDefs && i < listDefs->m_count; i++)
        PchWriteDirString(PCHDIR_CMDDEF, 0, (unsigned char*)listDefs->m_items[i]);
    PchWriteDirString(PCHDIR_PATH, 0, (unsigned char*)GetCurrentPath());
    for (unsigned short i = 0; listIncludes && i < listIncludes->m_count; i++)
        PchWriteDirString(PCHDIR_PATH, 0, (unsigned char*)listIncludes->m_items[i]);
    for (unsigned short i = 0; listAssemblyIncludes && i < listAssemblyIncludes->m_count; i++)
        PchWriteDirString(PCHDIR_PATH, 0, (unsigned char*)listAssemblyIncludes->m_items[i]);
    for (unsigned short i = 0; listForcedIncludes && i < listForcedIncludes->m_count; i++)
        PchWriteDirString(PCHDIR_FORCEDINC, 0, (unsigned char*)listForcedIncludes->m_items[i]);
    for (unsigned short i = 0; listForcedAssemblies && i < listForcedAssemblies->m_count; i++)
        PchWriteDirString(PCHDIR_FORCEDINC, 0, (unsigned char*)listForcedAssemblies->m_items[i]);
}

static char const s_symChars[] = "abcdefghijklmnopqrstuvwxyz0123456789$ :/._+-()\\";
static char const s_symMap[] = "zyxwvutsrqponmlkjihgfedcbaABCDEFGHIJKLMNOPQRSTU";
static __forceinline unsigned char PchLower(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
}
static __forceinline char PchMapChar(unsigned char c)
{
    char const* p = strchr(s_symChars, c);
    return p ? s_symMap[p - s_symChars] : 0;
}

// @ 0x10a4fd70
// Squeeze a file name into the characters a symbol name allows: the 47 names in the first table map one for one
// through the second (a shuffled alphabet); anything else becomes '$' plus its two hex-ish nibbles.
// regs: dst eax
static char* PchMangleName(char* dst, unsigned char* src)
{
    if (src) {
        unsigned char ch = *src;
        while (ch != 0) {
            src++;
            char const* p = strchr(s_symChars, PchLower(ch));
            if (p && s_symMap[p - s_symChars] != 0) {
                *dst++ = s_symMap[p - s_symChars];
                if (ch == '$')
                    *dst++ = PchMapChar('$');
            } else {
                *dst++ = PchMapChar('$');
                *dst++ = PchMapChar(PchLower('a' + (ch >> 4)));
                *dst++ = PchMapChar(PchLower('a' + (ch & 0xf)));
            }
            ch = *src;
        }
    }
    *dst = 0;
    return dst;
}

// @ 0x10a4fea0
// regs: suffix edi. Builds "__@@_PchSym_@00@<mangled /Fo name>@<suffix>" in pStringBuffer; returns its length.
static int PchMakeSymName(char const* suffix)
{
    char* buf = (char*)pStringBuffer;
    char path[0x30a];
    memcpy(buf, "__@@_PchSym_@00@", 16);
    if (!FullPath(path, szFoName, 0x30a))
        strcpy_s(path, 0x30a, szFoName);
    unsigned char* src = (unsigned char*)(path[1] == ':' ? path + 2 : path);
    char* e = PchMangleName(buf + 16, src);
    *e++ = '@';
    if (suffix) {
        size_t n = strlen(suffix);
        memcpy(e, suffix, n);
        e += n;
    }
    if (e - buf > 0x30a)
        e = buf + 0x30a;
    *e = 0;
    return (int)(e - buf);
}

// @ 0x10a4ff90
// Mark the PCH's symbol (so the linker sees the PCH object referenced).
static void PchMarkSymbol()
{
    Id_t* id = GetIdForString(PchS.m_symName);
    spId_t sp;
    sp.m_p = id;
    Symbol_t* s = DefaultSymbol(sp, 0, LIFE_0);
    s->m_flags = (s->m_flags & 0xfffffffa) | 2;
    s->IncrementRefCount();
}

// @ 0x10a4ffc0
// Add "-INCLUDE:[_]<pch symbol>" to the object's linker comments and flag the symbol as referenced.
static void PchAddInclude()
{
    char const* prefix = PchC.m_b3f ? "-INCLUDE:" : "-INCLUDE:_";
    char* buf = (char*)pStringBuffer;
    size_t n = strlen(prefix);
    memcpy(buf, prefix, n);
    memcpy(buf + n, PchS.m_symName, strlen(PchS.m_symName) + 1);
    Comment_type = 10;
    Comment_string = (unsigned char*)buf;
    op_pragma(PRAGMA_COMMENT);
    Id_t* id = GetIdForString(buf + n);
    SymbolTableManager_t* st = PchS.m_symtab;
    unsigned char i = st->m_iScope;
    for (;;) {
        unsigned char** p = st->m_scopes[i]->lookup(id);
        if (p) {
            (*p)[1] |= 2;
            return;
        }
        if (i-- == 0)
            return;
    }
}

// @ 0x10a50090
void __fastcall ReleaseMemFiles()
{
    if (PchDirMfile) {
        for (mfblock* b = PchDirMfile->m_first; b;) {
            mfblock* next = b->m_next;
            free(b);
            b = next;
        }
        free(PchDirMfile);
        PchDirMfile = 0;
    }
    if (PchValMfile != MF_inlinefunc)
        mffree(&MF_inlinefunc);
    if (MF_inlinefunc) {
        for (mfblock* b = MF_inlinefunc->m_first; b;) {
            mfblock* next = b->m_next;
            free(b);
            b = next;
        }
        free(MF_inlinefunc);
        MF_inlinefunc = 0;
    }
}

// @ 0x10a50130
// Copy a list of strings (all callers pass pstrdup and lifetime 0).
template<class T>
s_list<T>* __fastcall ListItemsCopy(s_list<T>* src, lifetime_e life, T(__fastcall* copy)(T, lifetime_e))
{
    if (!src || src->m_count == 0)
        return 0;
    s_list<T>* dst = ListNewSize<T>(src->m_count, life);
    unsigned short i = 0;
    while (i < src->m_count) {
        T item = copy(src->m_items[i], life);
        i++;
        if (dst->m_count == dst->m_cap)
            ListGrow<T>(dst);
        dst->m_items[dst->m_count] = item;
        dst->m_count++;
    }
    return dst;
}
template s_list<void*>* __fastcall ListItemsCopy<void*>(s_list<void*>*, lifetime_e, void*(__fastcall*)(void*, lifetime_e));

// @ 0x10a501e0
// regs: this edi
bool PDBManager_t::ClosePDBFile()
{
    bool ok = true;
    ContribDB* c = m_contrib;
    if (c) {
        ok = c->storeStream();
        delete c;
        m_contrib = 0;
    }
    if ((WarnIsError > 1) + Nerrors == 0 && !m_fFlag) {
        if (!m_pdb->Commit()) {
            m_pdb = 0;
            return false;
        }
    }
    if (m_pdb->Close()) {
        m_pdb = 0;
        return ok;
    }
    m_pdb = 0;
    return false;
}
