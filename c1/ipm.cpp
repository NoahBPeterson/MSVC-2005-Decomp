// ipm.obj: the incremental parse manager (IPM), the front end's side of minimal rebuild. IncrParseMgr::open picks
// IPM (real: keeps the /ipm stream of the PDB, the per-file region signatures and the browse patches) or StubIPM
// (every note* a no-op). IPM is told as the parser enters and leaves files, functions, classes and conditional
// compilation; it records one Regn (a region: signature, length, flags) per module/function/include and compares
// them with the previous build's through the IPMSigMgr. Also here: the container templates it uses (Array, Stack,
// Map, EnumMap, ISet), FI (per-file state), and ciNil's dynamic initializer.
// c1.dll 0x10a53f10-0x10a560d0 + 0x10a70380, 141 rows. Status: src/c1/ipm.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
#include "c1.h"
#include <sys/stat.h>

#define C1_FILE "ipm.c"

/* local declarations: to merge into the shared headers */

enum FPM { FPM_MOD = 1, FPM_FN = 2, FPM_PCHUSE = 4 };          // what the parser does next (values are the states)
enum CLChanged { CL_UNCHANGED = 0, CL_CHANGED = 1, CL_SAME = 2 };

struct Id_t;
class Symbol_t;
struct MREFile;
class SBR;

// Array growth is done with malloc + fatal(FATAL_NOMEM), always inlined (see c1.h "global new/delete").
inline void* __cdecl operator new[](size_t cb)
{
    void* p = malloc(cb);
    if (!p)
        fatal(FATAL_NOMEM);
    return p;
}
inline void __cdecl operator delete[](void* p)
{
    free(p);
}

// ---- the 20-byte PDB signature (PDBSIG) and the browse patch records
struct PDBSIG {
    unsigned long m_w[5];                            // +0x00 signature (compared bytewise)
};
struct SbrPatch {                                    // 0xc bytes, as handed to the SBR side
    unsigned short m_ic0, m_cb0;                     // +0x00 [C 0x10a55340]
    unsigned short m_ic1, m_cb1;                     // +0x04 the patch recorded by noteBrowsePatch
    long m_l;                                        // +0x08 third argument of noteBrowsePatch, -1 = none
};
struct BRI {                                         // the array element behind a SbrPatch (same layout)
    unsigned short m_ic0, m_cb0;
    unsigned short m_ic1, m_cb1;
    long m_l;
};
C1_SIZE(BRI, 0xc);

// ---- mspdb80 interfaces (the slots IPM calls)
struct Stream {
    virtual long QueryCb() = 0;                                              // 0x00
    virtual int Read(long off, void* pv, long* pcb) = 0;                     // 0x04
    virtual int Write(long off, void* pv, long cb) = 0;                      // 0x08
    virtual int Replace(void* pv, long cb) = 0;                              // 0x0c
    virtual int Append(void* pv, long cb) = 0;                               // 0x10
    virtual int Delete() = 0;                                                // 0x14
    virtual int Release() = 0;                                               // 0x18
    virtual int Read2(long off, void* pv, long cb) = 0;                      // 0x1c
};
#define PAD(n) virtual void pad##n() = 0
struct PDB {
    PAD(0); PAD(1); PAD(2); PAD(3); PAD(4); PAD(5); PAD(6); PAD(7); PAD(8); PAD(9); PAD(10); PAD(11); PAD(12);
    PAD(13); PAD(14); PAD(15); PAD(16); PAD(17); PAD(18); PAD(19); PAD(20); PAD(21); PAD(22); PAD(23); PAD(24);
    virtual int OpenStreamEx(char const* szStream, char const* szMode, Stream** ppstream) = 0;   // 0x64
};
#undef PAD
struct NameMap {
    virtual int pad0() = 0;
    virtual int pad1() = 0;
    virtual int getNI(char const* sz, unsigned long* pni) = 0;               // 0x08
};

// ---- Buffer (another module's): a growable byte buffer; fields as inlined here
class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;
    virtual unsigned char* AllocZeroed(long cb) = 0;
    virtual void DeAlloc(unsigned char* p) = 0;
};
class BufferDefaultAllocator : public BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb);
    virtual unsigned char* AllocZeroed(long cb);
    virtual void DeAlloc(unsigned char* p);
};
class Buffer {
public:
    typedef void (__fastcall *Fn)(void*, void*, void*);
    Buffer(Fn, Fn, BufferAllocator*);
    ~Buffer();
    int Append(unsigned char* pb, long cb, unsigned char** ppb);
    int Reserve(long cb, unsigned char** ppb);
    unsigned char* m_pbStart;                        // +0x00
    unsigned char* m_pbCur;                          // +0x04
    unsigned char* m_pbEnd;                          // +0x08
protected:
    int grow(long cb);
};

// ---- SBR (browser info): IPM only pokes its slot 0x13
class SBR {
public:
    virtual void v00() = 0; virtual void v01() = 0; virtual void v02() = 0; virtual void v03() = 0;
    virtual void v04() = 0; virtual void v05() = 0; virtual void v06() = 0; virtual void v07() = 0;
    virtual void v08() = 0; virtual void v09() = 0; virtual void v0a() = 0; virtual void v0b() = 0;
    virtual void v0c() = 0; virtual void v0d() = 0; virtual void v0e() = 0; virtual void v0f() = 0;
    virtual void v10() = 0; virtual void v11() = 0; virtual void v12() = 0;
    virtual void noteRegion() = 0;                                           // 0x4c
};
extern SBR* pSbr;                                                            // 0x10a8bdac

// ---- stream classes whose trivial virtuals live in this obj (never given a vtable here)
class __declspec(novtable) TokenStream {
public:
    enum StreamKind { SK_NONE = 0, SK_FILE = 1 };
    virtual StreamKind Kind() const;
};
class __declspec(novtable) FileTokenStream : public TokenStream {
public:
    virtual StreamKind Kind() const;
};
class __declspec(novtable) WorkListItem {
public:
    virtual Symbol_t* GetSymbol();
};

// ---- ciNil: a zeroed CI (constructor = the dynamic initializer at 0x10a70380)
struct CI {
    CI() { m_a = m_b = m_c = m_d = m_e = 0; }
    unsigned long m_a, m_b, m_c, m_d, m_e;
};
extern CI ciNil;                                                             // 0x10abc64c
CI ciNil;

// ---- containers
template<class T> struct ArrayMax { static const unsigned int v = 0xffffffffu / sizeof(T); };
template<> struct ArrayMax<unsigned long> { static const unsigned int v = 0x20000000; };

template<class T> class Array {
public:
    Array() : m_p(0), m_cnt(0), m_cap(0) {}
    ~Array() { delete[] m_p; }
    Array& operator=(Array const& o);
    int append(T const& t);
    int setSize(unsigned int n);
    T* m_p;                                          // +0x00
    unsigned int m_cnt;                              // +0x04 elements in use
    unsigned int m_cap;                              // +0x08 allocated
};
template<class T> class Stack : public Array<T> {
public:
    int pop();
};

template<class K, int N> class LHashClass {};

template<class K, class V, class H> class Map;
// A bit set over an Array<unsigned long>; the Maps use two (slots in use / slots deleted).
class ISet : public Array<unsigned long> {
    LTCG_ROOTS;
public:
    ISet() {}
    ISet(unsigned int);
    bool test(unsigned int i) const { return i < (m_cnt << 5) && (m_p[i >> 5] & (1u << (i & 31))) != 0; }
private:
    int ensureRoomFor(unsigned int bit);
    template<class K, class V, class H> friend class Map;
    friend class IPM;
};

template<class K, class V, class H> class EnumMap;
template<class K, class V, class H> class Map {
    LTCG_ROOTS;
public:
    Map(unsigned int);
    ~Map();
    int add(K key, V val);
    int transfer(K key, V* pval);
    void swap(Map& o);
protected:
    int find(K key, unsigned int* pi) const;
    int grow();
    Array<K> m_keys;                                 // +0x00
    Array<V> m_vals;                                 // +0x0c
    ISet m_present;                                  // +0x18 slot holds an entry
    ISet m_deleted;                                  // +0x24 slot held one (probe sequences go on)
    unsigned int m_n;                                // +0x30 entries (+ deleted) counted for the load factor
    friend class EnumMap<K, V, H>;
    friend class IPM;
};

class Enum {
public:
    virtual void done() {}
    virtual void reset() = 0;
    virtual int next() = 0;
};
template<class K, class V, class H> class EnumMap : public Enum {
public:
    EnumMap(Map<K, V, H>& m) : m_map(&m), m_i((unsigned int)-1) {}
    virtual void reset();
    virtual int next();
    Map<K, V, H>* m_map;                             // +0x04
    unsigned int m_i;                                // +0x08
};

// ---- Regn (a recorded region), FI (state of the file being parsed)
struct Regn {
    enum Type { TypeMod = 1, TypeFn = 2 };
    Regn(unsigned long sig = 0, long cb = -1) : m_sig(sig), m_cb(cb), m_ic(0), m_cc(0), m_type(0), m_fGlobalEffect(1), m_fNeedsRegen(1), m_x5(0) {}
    unsigned long m_sig;                             // +0x00 signature of the region's source
    long m_cb;                                       // +0x04 its length, -1 = unknown
    unsigned short m_ic;                             // +0x08 first source line / item
    unsigned short m_cc;                             // +0x0a count
    unsigned char m_type : 3;                        // +0x0c bits 0-2
    unsigned char m_fGlobalEffect : 1;               //       bit 3: affects everything after it
    unsigned char m_fNeedsRegen : 1;                 //       bit 4: must be regenerated
    unsigned char m_x5 : 1;
    unsigned char m_x6 : 1;
    unsigned char m_x7 : 1;
};
C1_SIZE(Regn, 0x10);

class FI {                                           // 0x58 bytes: one source file's state
public:
    FI(bool fSig = false, int iUnused = 0);
    ~FI() {}
    FI& operator=(FI const& o);
    Array<Regn> m_rgn;                               // +0x00 regions seen / compared
    unsigned int m_iRgn;                             // +0x0c index of the region in progress
    Regn m_cur;                                      // +0x10
    CI m_ci;                                         // +0x20
    unsigned long m_unk34;                           // +0x34
    unsigned long m_ni;                              // +0x38 the file's name index in the NameMap
    unsigned long m_unk3c;                           // +0x3c
    __int64 m_mtime;                                 // +0x40 its modification time
    unsigned long m_unk48;                           // +0x48
    bool m_fUnk4c;                                   // +0x4c
    bool m_fKnown;                                   // +0x4d signature known (set by the ctor's first argument)
    unsigned long m_unk50;                           // +0x50 the ctor's second argument
    unsigned long m_unk54;                           // +0x54
};
C1_SIZE(FI, 0x58);

// ---- the interface (vtable order is the PDB's: [C 0x10a82ccc ??_7IPM@@6B@])
struct __declspec(novtable) IncrParseMgr {
    virtual int save() = 0;                                                  // 0x00
    virtual int release() = 0;                                               // 0x04
    virtual int noteStartMod(FPM* pfpm) = 0;                                 // 0x08
    virtual int noteStartPchUse(FPM* pfpm) = 0;                              // 0x0c
    virtual int noteEndMod() = 0;                                            // 0x10
    virtual int noteStartFn(unsigned long, unsigned short ic, int fRegen, FPM* pfpm) = 0;   // 0x14
    virtual int noteEndFn(unsigned long, unsigned short ic, int, FPM* pfpm, int* pf) = 0;   // 0x18
    virtual int noteDefine() = 0;                                            // 0x1c
    virtual int notePragmaHasGlobalEffect(int) = 0;                          // 0x20
    virtual int notePragmaNeedsRegen(int) = 0;                               // 0x24
    virtual int noteStartCondCompTrue() = 0;                                 // 0x28
    virtual int noteEndCondCompTrue() = 0;                                   // 0x2c
    virtual int noteStartInclude(char* name, bool fSystem, int n) = 0;       // 0x30
    virtual int noteEndInclude(unsigned short) = 0;                          // 0x34
    virtual int noteStartClassDefn(unsigned short, unsigned long) = 0;       // 0x38
    virtual int noteEndClassDefn(unsigned short, unsigned long, int* pf) = 0;   // 0x3c
    virtual int noteError() = 0;                                             // 0x40
    virtual int noteNeedsRegen() = 0;                                        // 0x44
    virtual int noteWarning() = 0;                                           // 0x48
    virtual int fCLChanged(unsigned long cl, CLChanged* pc) = 0;             // 0x4c
    virtual int noteEndPchCreate(FPM* pfpm) = 0;                             // 0x50
    virtual int noteEndPchUse(FPM* pfpm) = 0;                                // 0x54
    virtual void forceParseAll() = 0;                                        // 0x58
    virtual int noteHasGlobalEffect() = 0;                                   // 0x5c
    virtual int noteTemplateSpecialization() = 0;                            // 0x60
    virtual int noteUnprotoFn() = 0;                                         // 0x64
    virtual void noteUnused68() = 0;                                         // 0x68 (an empty void method)
    virtual int noteNameUse(char* name) = 0;                                 // 0x6c
    virtual int wasNameEverUsed(char* name) const = 0;                       // 0x70
    virtual int noteCurrentMREFile(MREFile*) = 0;                            // 0x74
    virtual int noteStartInlineMemberFn(unsigned short, int) = 0;            // 0x78
    virtual int noteEndInlineMemberFn(unsigned short, int, int* pf) = 0;     // 0x7c
    virtual int noteInlineMemberFnChange(unsigned long, Id_t*, Symbol_t*) = 0;   // 0x80
    virtual int noteDefeatsMR() = 0;                                         // 0x84
    virtual int noteStartDefaultArg(unsigned short, int) = 0;                // 0x88
    virtual int noteEndDefaultArg(unsigned short, int) = 0;                  // 0x8c
    virtual int notePragma() = 0;                                            // 0x90
    virtual int noteStartFriendDeclaration(unsigned short, int) = 0;         // 0x94
    virtual int noteEndFriendDeclaration(unsigned short, int) = 0;           // 0x98
    virtual int noteAccessDeclaration() = 0;                                 // 0x9c
    virtual int noteAttributeBlock() = 0;                                    // 0xa0
    virtual int noteQuasiTypeMod() = 0;                                      // 0xa4
    virtual int noteSizeof() = 0;                                            // 0xa8
    virtual int noteBscmakeUpdate() = 0;                                     // 0xac
    virtual int noteBrowsePatch(unsigned short, unsigned short) = 0;         // 0xb4 (overloads sit in reverse)
    virtual int noteBrowsePatch(unsigned short, unsigned short, long) = 0;   // 0xb0
    virtual long cbBrowsePatches() = 0;                                      // 0xb8
    virtual int queryBrowsePatch(unsigned int, SbrPatch**) = 0;              // 0xbc
    virtual int clearBrowsePatches() = 0;                                    // 0xc0
    virtual int noteGlobalEdit() = 0;                                        // 0xc4
    virtual void noteSbrFileSize(long) = 0;                                  // 0xc8
    virtual long cbSbrFileSize() = 0;                                        // 0xcc
    virtual int noteTPISigAge(PDBSIG&, unsigned long) = 0;                   // 0xd0
    virtual int noteMROnly() = 0;                                            // 0xd4

    static int __fastcall open(PDB* pdb, PDB* pdb2, NameMap* nm, char* a, char* b, IPMSigMgr* sm,
                               int fIncr, int y, int z, IncrParseMgr** pp);  // 0x10a54100
};
extern IncrParseMgr* pIPM;                                                   // 0x10aa4ac4

class StubIPM : public IncrParseMgr {                // 4 bytes (the vtable pointer); vtable 0x10a82bec
public:
    virtual int save();
    virtual int release();
    virtual int noteStartMod(FPM* pfpm);
    virtual int noteStartPchUse(FPM* pfpm);
    virtual int noteEndMod();
    virtual int noteStartFn(unsigned long, unsigned short ic, int fRegen, FPM* pfpm);
    virtual int noteEndFn(unsigned long, unsigned short ic, int, FPM* pfpm, int* pf);
    virtual int noteDefine();
    virtual int notePragmaHasGlobalEffect(int);
    virtual int notePragmaNeedsRegen(int);
    virtual int noteStartCondCompTrue();
    virtual int noteEndCondCompTrue();
    virtual int noteStartInclude(char* name, bool fSystem, int n);
    virtual int noteEndInclude(unsigned short);
    virtual int noteStartClassDefn(unsigned short, unsigned long);
    virtual int noteEndClassDefn(unsigned short, unsigned long, int* pf);
    virtual int noteError();
    virtual int noteNeedsRegen();
    virtual int noteWarning();
    virtual int fCLChanged(unsigned long cl, CLChanged* pc);
    virtual int noteEndPchCreate(FPM* pfpm);
    virtual int noteEndPchUse(FPM* pfpm);
    virtual void forceParseAll() {}
    virtual int noteHasGlobalEffect();
    virtual int noteTemplateSpecialization();
    virtual int noteUnprotoFn();
    virtual void noteUnused68() {}
    virtual int noteNameUse(char* name);
    virtual int wasNameEverUsed(char* name) const;
    virtual int noteCurrentMREFile(MREFile*);
    virtual int noteStartInlineMemberFn(unsigned short, int);
    virtual int noteEndInlineMemberFn(unsigned short, int, int* pf);
    virtual int noteInlineMemberFnChange(unsigned long, Id_t*, Symbol_t*);
    virtual int noteDefeatsMR();
    virtual int noteStartDefaultArg(unsigned short, int);
    virtual int noteEndDefaultArg(unsigned short, int);
    virtual int notePragma();
    virtual int noteStartFriendDeclaration(unsigned short, int);
    virtual int noteEndFriendDeclaration(unsigned short, int);
    virtual int noteAccessDeclaration();
    virtual int noteAttributeBlock();
    virtual int noteQuasiTypeMod();
    virtual int noteSizeof();
    virtual int noteBscmakeUpdate();
    virtual int noteBrowsePatch(unsigned short, unsigned short);
    virtual int noteBrowsePatch(unsigned short, unsigned short, long);
    virtual long cbBrowsePatches();
    virtual int queryBrowsePatch(unsigned int, SbrPatch**);
    virtual int clearBrowsePatches();
    virtual int noteGlobalEdit();
    virtual void noteSbrFileSize(long) {}
    virtual long cbSbrFileSize();
    virtual int noteTPISigAge(PDBSIG&, unsigned long);
    virtual int noteMROnly();
};

class IPM : public IncrParseMgr {                    // 0x180 bytes; vtable 0x10a82ccc
    LTCG_ROOTS;
public:
    ~IPM();
    virtual int save();
    virtual int release();
    virtual int noteStartMod(FPM* pfpm);
    virtual int noteStartPchUse(FPM* pfpm);
    virtual int noteEndMod();
    virtual int noteStartFn(unsigned long, unsigned short ic, int fRegen, FPM* pfpm);
    virtual int noteEndFn(unsigned long, unsigned short ic, int, FPM* pfpm, int* pf);
    virtual int noteDefine();
    virtual int notePragmaHasGlobalEffect(int);
    virtual int notePragmaNeedsRegen(int);
    virtual int noteStartCondCompTrue();
    virtual int noteEndCondCompTrue();
    virtual int noteStartInclude(char* name, bool fSystem, int n);
    virtual int noteEndInclude(unsigned short);
    virtual int noteStartClassDefn(unsigned short, unsigned long);
    virtual int noteEndClassDefn(unsigned short, unsigned long, int* pf);
    virtual int noteError();
    virtual int noteNeedsRegen();
    virtual int noteWarning();
    virtual int fCLChanged(unsigned long cl, CLChanged* pc);
    virtual int noteEndPchCreate(FPM* pfpm);
    virtual int noteEndPchUse(FPM* pfpm);
    virtual void forceParseAll();
    virtual int noteHasGlobalEffect();
    virtual int noteTemplateSpecialization();
    virtual int noteUnprotoFn();
    virtual void noteUnused68() {}
    virtual int noteNameUse(char* name);
    virtual int wasNameEverUsed(char* name) const;
    virtual int noteCurrentMREFile(MREFile*);
    virtual int noteStartInlineMemberFn(unsigned short, int);
    virtual int noteEndInlineMemberFn(unsigned short, int, int* pf);
    virtual int noteInlineMemberFnChange(unsigned long, Id_t*, Symbol_t*);
    virtual int noteDefeatsMR();
    virtual int noteStartDefaultArg(unsigned short, int);
    virtual int noteEndDefaultArg(unsigned short, int);
    virtual int notePragma();
    virtual int noteStartFriendDeclaration(unsigned short, int);
    virtual int noteEndFriendDeclaration(unsigned short, int);
    virtual int noteAccessDeclaration();
    virtual int noteAttributeBlock();
    virtual int noteQuasiTypeMod();
    virtual int noteSizeof();
    virtual int noteBscmakeUpdate();
    virtual int noteBrowsePatch(unsigned short, unsigned short);
    virtual int noteBrowsePatch(unsigned short, unsigned short, long);
    virtual long cbBrowsePatches();
    virtual int queryBrowsePatch(unsigned int, SbrPatch**);
    virtual int clearBrowsePatches();
    virtual int noteGlobalEdit();
    virtual void noteSbrFileSize(long);
    virtual long cbSbrFileSize();
    virtual int noteTPISigAge(PDBSIG&, unsigned long);
    virtual int noteMROnly();
private:
    friend struct IncrParseMgr;
    IPM(PDB* pdb, PDB* pdb2, NameMap* nm, IPMSigMgr* sm, int a, int b, int c);
    int saveIPM();
    int reloadIPM();
    int noteStartGlobalRegn(int fCheck, Regn::Type t);
    int noteEndGlobalRegn(Regn::Type t);

    int m_a;                                         // +0x04 the first int of the constructor (open's fIncr)
    int m_f08;                                       // +0x08
    int m_f0c;                                       // +0x0c reads the other PDB's stream when set
    int m_state;                                     // +0x10 an FPM value (1 module, 2 function, 4 PCH use)
    int m_fForceParseAll;                            // +0x14
    int m_nCondComp;                                 // +0x18 depth of #if true-branches inside a function
    int m_fGlobalEdit;                               // +0x1c
    int m_f20;                                       // +0x20
    Stack<FI> m_stack;                               // +0x24 enclosing files' state
    unsigned long m_ulPch;                           // +0x30 header word (as read)
    unsigned long m_ulPchGen;                        // +0x34 header word (as written)
    Map<unsigned long, __int64, LHashClass<unsigned long, 0> > m_mapA;      // +0x38
    Map<unsigned long, unsigned long, LHashClass<unsigned long, 0> > m_mapB;   // +0x6c
    FI m_fi;                                         // +0xa0 the file being parsed
    Array<BRI> m_bri;                                // +0xf8 browse patches, one per region
    unsigned long m_ulLast;                          // +0x104
    unsigned long m_clLast;                          // +0x108 last command line signature (fCLChanged)
    unsigned long m_x10c;                            // +0x10c
    long m_cbSbr;                                    // +0x110
    ISet m_names;                                    // +0x114 hashes of names ever used
    Map<unsigned long, __int64, LHashClass<unsigned long, 0> > m_mtimes;    // +0x120 NI -> modification time
    PDB* m_pdb;                                      // +0x154
    PDB* m_pdb2;                                     // +0x158
    IPMSigMgr* m_sigmgr;                             // +0x15c
    NameMap* m_nameMap;                              // +0x160
    PDBSIG m_sig;                                    // +0x164 the PCH's/TPI's signature
    unsigned long m_age;                             // +0x178
    bool m_fMROnly;                                  // +0x17c
};
C1_SIZE(IPM, 0x180);

// other modules' functions
void __fastcall DelObjFile();                                                // 0x10a4aec0
char* __fastcall FullPath(char* out, char const* in, unsigned int cb);      // 0x10a09070
unsigned short* __fastcall UTF8ToW(char const* s, lifetime_e life);         // 0x10a09380

static BufferAllocator* DefaultBufferAllocator()     // Buffer::GetDefaultAllocator, inlined in the original
{
    static BufferDefaultAllocator a;
    return &a;
}

#define IPM_MAGIC 0x131a627
static char const s_ipmStream[] = "/ipm";
static char const s_ipmMode[] = "x";

// ---------------------------------------------------------------------------------------------------- StubIPM

// @ 0x10a53f10
int StubIPM::release()
{
    if (this)
        free(this);
    return 1;
}

// @ 0x10a53f30
int StubIPM::noteEndPchCreate(FPM* pfpm)
{
    *pfpm = FPM_MOD;
    return 1;
}
// @ 0x10a53f30
int StubIPM::noteEndPchUse(FPM* pfpm)
{
    *pfpm = FPM_MOD;
    return 1;
}
// @ 0x10a53f30
int StubIPM::noteStartMod(FPM* pfpm)
{
    *pfpm = FPM_MOD;
    return 1;
}
// @ 0x10a53f30
int StubIPM::noteStartPchUse(FPM* pfpm)
{
    *pfpm = FPM_MOD;
    return 1;
}

// @ 0x10a53f50
int StubIPM::noteStartFn(unsigned long, unsigned short, int, FPM* pfpm)
{
    *pfpm = FPM_FN;
    return 1;
}

// @ 0x10a53f70
int StubIPM::noteEndFn(unsigned long, unsigned short, int, FPM* pfpm, int* pf)
{
    *pfpm = FPM_MOD;
    *pf = 0;
    return 1;
}

// @ 0x10a53f90
TokenStream::StreamKind FileTokenStream::Kind() const
{
    return SK_FILE;
}
// @ 0x10a53f90
int StubIPM::clearBrowsePatches() { return 1; }
// @ 0x10a53f90
int StubIPM::noteAccessDeclaration() { return 1; }
// @ 0x10a53f90
int StubIPM::noteAttributeBlock() { return 1; }
// @ 0x10a53f90
int StubIPM::noteBscmakeUpdate() { return 1; }
// @ 0x10a53f90
int IPM::noteDefeatsMR() { return 1; }
// @ 0x10a53f90
int StubIPM::noteDefeatsMR() { return 1; }
// @ 0x10a53f90
int StubIPM::noteDefine() { return 1; }
// @ 0x10a53f90
int StubIPM::noteEndCondCompTrue() { return 1; }
// @ 0x10a53f90
int StubIPM::noteEndMod() { return 1; }
// @ 0x10a53f90
int StubIPM::noteError() { return 1; }
// @ 0x10a53f90
int StubIPM::noteGlobalEdit() { return 1; }
// @ 0x10a53f90
int StubIPM::noteHasGlobalEffect() { return 1; }
// @ 0x10a53f90
int StubIPM::noteMROnly() { return 1; }
// @ 0x10a53f90
int StubIPM::noteNeedsRegen() { return 1; }
// @ 0x10a53f90
int IPM::notePragma() { return 1; }
// @ 0x10a53f90
int StubIPM::notePragma() { return 1; }
// @ 0x10a53f90
int StubIPM::noteQuasiTypeMod() { return 1; }
// @ 0x10a53f90
int StubIPM::noteSizeof() { return 1; }
// @ 0x10a53f90
int StubIPM::noteStartCondCompTrue() { return 1; }
// @ 0x10a53f90
int StubIPM::noteTemplateSpecialization() { return 1; }
// @ 0x10a53f90
int StubIPM::noteUnprotoFn() { return 1; }
// @ 0x10a53f90
int StubIPM::noteWarning() { return 1; }
// @ 0x10a53f90
int StubIPM::save() { return 1; }

// @ 0x10a53fa0
int StubIPM::fCLChanged(unsigned long, CLChanged* pc)
{
    *pc = CL_SAME;
    return 1;
}

// @ 0x10a53fc0
int IPM::noteCurrentMREFile(MREFile*) { return 1; }
// @ 0x10a53fc0
int StubIPM::noteCurrentMREFile(MREFile*) { return 1; }
// @ 0x10a53fc0
int StubIPM::noteEndInclude(unsigned short) { return 1; }
// @ 0x10a53fc0
int StubIPM::noteNameUse(char*) { return 1; }
// @ 0x10a53fc0
int StubIPM::notePragmaHasGlobalEffect(int) { return 1; }
// @ 0x10a53fc0
int StubIPM::notePragmaNeedsRegen(int) { return 1; }
// @ 0x10a53fc0
int StubIPM::wasNameEverUsed(char*) const { return 1; }

// @ 0x10a53fd0
int StubIPM::noteBrowsePatch(unsigned short, unsigned short) { return 1; }
// @ 0x10a53fd0
int IPM::noteEndDefaultArg(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int StubIPM::noteEndDefaultArg(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int IPM::noteEndFriendDeclaration(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int StubIPM::noteEndFriendDeclaration(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int IPM::noteStartClassDefn(unsigned short, unsigned long) { return 1; }
// @ 0x10a53fd0
int StubIPM::noteStartClassDefn(unsigned short, unsigned long) { return 1; }
// @ 0x10a53fd0
int IPM::noteStartDefaultArg(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int StubIPM::noteStartDefaultArg(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int IPM::noteStartFriendDeclaration(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int StubIPM::noteStartFriendDeclaration(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int IPM::noteStartInlineMemberFn(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int StubIPM::noteStartInlineMemberFn(unsigned short, int) { return 1; }
// @ 0x10a53fd0
int StubIPM::noteTPISigAge(PDBSIG&, unsigned long) { return 1; }

// @ 0x10a53fe0
int StubIPM::noteBrowsePatch(unsigned short, unsigned short, long) { return 1; }
// @ 0x10a53fe0
int IPM::noteEndInlineMemberFn(unsigned short, int, int*) { return 1; }
// @ 0x10a53fe0
int IPM::noteInlineMemberFnChange(unsigned long, Id_t*, Symbol_t*) { return 1; }
// @ 0x10a53fe0
int StubIPM::noteInlineMemberFnChange(unsigned long, Id_t*, Symbol_t*) { return 1; }
// @ 0x10a53fe0
int StubIPM::noteStartInclude(char*, bool, int) { return 1; }

// @ 0x10a53ff0
Symbol_t* WorkListItem::GetSymbol() { return 0; }
// @ 0x10a53ff0
TokenStream::StreamKind TokenStream::Kind() const { return SK_NONE; }
// @ 0x10a53ff0
long StubIPM::cbBrowsePatches() { return 0; }
// @ 0x10a53ff0
long StubIPM::cbSbrFileSize() { return 0; }

// @ 0x10a54000
int StubIPM::queryBrowsePatch(unsigned int, SbrPatch** pp)
{
    *pp = 0;
    return 0;
}

// ---------------------------------------------------------------------------------------------------- FI

// @ 0x10a54010
// regs: this eax; the arguments on the stack (ret 8)
FI::FI(bool fSig, int iUnused)
{
    // the array, m_iRgn and the regions' default Regn come from the members' own constructors
    m_iRgn = 0;
    m_cur = Regn();
    m_ci = ciNil;
    m_unk34 = 0;
    m_ni = 0;
    m_mtime = -1;
    m_unk48 = 0;
    m_fUnk4c = false;
    m_fKnown = fSig;
    m_unk50 = iUnused;
}

// @ 0x10a540b0
void IPM::noteSbrFileSize(long cb)
{
    m_cbSbr = cb;
}

// @ 0x10a540c0
long IPM::cbSbrFileSize()
{
    return m_cbSbr;
}

// @ 0x10a540d0
void IPM::forceParseAll()
{
    m_fForceParseAll = 1;
}

// @ 0x10a540e0
int IPM::noteMROnly()
{
    forceParseAll();
    m_fMROnly = true;
    return 1;
}

// ---------------------------------------------------------------------------------------------------- open, ctor, dtor

// @ 0x10a54100
// regs: fIncr eax; pdb, nm on the stack (ret 8); sm folded to pIPMSigMgr, pp to &pIPM
int __fastcall IncrParseMgr::open(PDB* pdb, PDB* pdb2, NameMap* nm, char* a, char* b, IPMSigMgr* sm, int fIncr,
                                  int y, int z, IncrParseMgr** pp)
{
    if (fIncr) {
        if (sm) {
            IPM* p = new IPM(pdb, pdb2, nm, sm, fIncr, y, z);
            if (p) {
                if (p->reloadIPM()) {
                    *pp = p;
                    return 1;
                }
                delete p;
            }
        }
        *pp = 0;
        return 0;
    }
    *pp = new StubIPM;
    return 1;
}

// @ 0x10a541b0
// the scalar deleting destructor of IPM (compiler-generated for `delete p` above)

// @ 0x10a541d0
// the destructor frees the members in reverse order (Array/Map/ISet/FI destructors are inline)
IPM::~IPM()
{
}

// @ 0x10a542e0
// regs: this edi; the four pointers on the stack (ret 0x10); b and c folded to 0
IPM::IPM(PDB* pdb, PDB* pdb2, NameMap* nm, IPMSigMgr* sm, int a, int b, int c)
    : m_mapA(0), m_mapB(0), m_fi(false, 0), m_names(0), m_mtimes(0)
{
    m_a = a;
    m_f08 = b;
    m_f0c = c;
    m_state = FPM_MOD;
    m_fForceParseAll = 0;
    m_nCondComp = 0;
    m_fGlobalEdit = 0;
    m_f20 = 0;
    m_ulPch = 0;
    m_ulPchGen = 0;
    m_ulLast = 0;
    m_clLast = (unsigned long)-1;
    m_x10c = (unsigned long)-1;
    m_cbSbr = 0;
    m_pdb = pdb;
    m_pdb2 = 0;                                      // pdb2 is not kept
    m_sigmgr = sm;
    m_nameMap = nm;
    for (int i = 0; i < 5; i++)
        m_sig.m_w[i] = 0;
    m_age = 0;
    m_fMROnly = false;
}

// @ 0x10a543d0
int IPM::save()
{
    return saveIPM();
}

// @ 0x10a543e0
// regs: this eax; /GS-free frame aligned to 8
int IPM::saveIPM()
{
    Stream* ps = 0;
    if (!m_pdb->OpenStreamEx(s_ipmStream, s_ipmMode, &ps))
        return 0;
    if (m_f08 && !m_f0c) {
        // copy the other PDB's /ipm stream into this one first
        Stream* ps2 = 0;
        if (!m_pdb2->OpenStreamEx(s_ipmStream, s_ipmMode, &ps2)) {
            ps->Release();
            return 0;
        }
        long cb = ps2->QueryCb();
        if (cb > 0) {
            Buffer buf(0, 0, DefaultBufferAllocator());
            unsigned char* pb;
            if (!buf.Reserve(cb, &pb) || !ps2->Read2(0, pb, cb) || !ps->Replace(pb, cb)) {
                ps->Release();
                ps2->Release();
                return 0;
            }
        }
        if (!ps2->Release()) {
            ps->Release();
            return 0;
        }
    }
    // the header: magic, the generation word, the signature, the age
    unsigned long magic = IPM_MAGIC;
    Buffer buf(0, 0, DefaultBufferAllocator());
    int ok;
    if (buf.Append((unsigned char*)&magic, 4, 0) && buf.Append((unsigned char*)&m_ulPchGen, 4, 0) &&
        buf.Append((unsigned char*)&m_sig, 0x14, 0) && buf.Append((unsigned char*)&m_age, 4, 0) &&
        ps->Replace(buf.m_pbStart, buf.m_pbCur - buf.m_pbStart))
        ok = 1;
    else
        ok = 0;
    return ps->Release() & ok;
}

// @ 0x10a54630
// regs: this eax
int IPM::reloadIPM()
{
    Stream* ps;
    PDB* pdb = m_f0c ? m_pdb2 : m_pdb;
    if (!pdb->OpenStreamEx(s_ipmStream, s_ipmMode, &ps))
        return 0;
    if (!ps->QueryCb())
        return ps->Release();
    unsigned int cb = ps->QueryCb();
    if (cb < 4) {
        ps->Release();
        return 0;
    }
    Buffer buf(0, 0, DefaultBufferAllocator());
    unsigned char* pb;
    if (!buf.Reserve(cb, &pb) || !ps->Read2(0, pb, cb)) {
        ps->Release();
        return 0;
    }
    unsigned long* p = (unsigned long*)pb;
    int ok = 1;
    if (p[0] != IPM_MAGIC) {
        DelObjFile();
    } else {
        m_ulPch = p[1];
        m_ulPchGen = p[1];
        for (int i = 0; i < 5; i++)
            m_sig.m_w[i] = p[2 + i];
        m_age = p[7];
        ok = (p + 8 == (unsigned long*)(pb + cb));
    }
    return ps->Release() & ok;
}

// @ 0x10a547f0
int IPM::release()
{
    if (this) {
        this->~IPM();
        free(this);
    }
    return 1;
}

// @ 0x10a54810
int IPM::noteStartMod(FPM* pfpm)
{
    int r = noteStartGlobalRegn(1, Regn::TypeMod);
    *pfpm = (FPM)m_state;
    return r;
}

// @ 0x10a54830
int IPM::noteStartPchUse(FPM* pfpm)
{
    m_state = FPM_PCHUSE;
    *pfpm = FPM_MOD;
    return 1;
}

// @ 0x10a54850
int IPM::noteEndMod()
{
    if (noteEndGlobalRegn(Regn::TypeMod)) {
        if (m_bri.setSize(m_fi.m_iRgn))
            return 1;
    }
    return 0;
}

// @ 0x10a54880
// regs: this edi, fCheck [esp+4] (ret 4)
int IPM::noteStartGlobalRegn(int fCheck, Regn::Type)
{
    int r = 1;
    m_state = FPM_PCHUSE;
    if (m_fi.m_iRgn < m_fi.m_rgn.m_cnt && fCheck) {
        Regn* pr = &m_fi.m_rgn.m_p[m_fi.m_iRgn];
        Regn cur = *pr;
        r = m_sigmgr->nextRgn(pr->m_cb, &cur.m_sig, &cur.m_cb) & 1;
        if (r) {
            if (pr->m_sig == cur.m_sig && pr->m_cb == cur.m_cb) {
                m_state = FPM_MOD;
                return r;
            }
            r &= noteGlobalEdit();
        }
    }
    return r;
}

// @ 0x10a54930
// regs: this esi
int IPM::noteEndGlobalRegn(Regn::Type)
{
    int r = 1;
    if (m_state == FPM_MOD) {
        m_sigmgr->reset();
    } else {
        Regn cur;
        cur.m_type = 1;
        cur.m_fGlobalEffect = 1;
        cur.m_fNeedsRegen = 1;
        cur.m_x5 = 0;
        cur.m_sig = 0;
        cur.m_cb = -1;
        cur.m_ic = 0;
        cur.m_cc = 0;
        r = m_sigmgr->preceedingRgn(&cur.m_sig, &cur.m_cb) ? 1 : 0;
        if (!r)
            return 0;
        if (m_fi.m_iRgn == m_fi.m_rgn.m_cnt) {
            r = m_fi.m_rgn.append(cur);
            if (!r)
                return 0;
        } else {
            m_fi.m_rgn.m_p[m_fi.m_iRgn] = cur;
        }
    }
    pSbr->noteRegion();
    m_fi.m_iRgn++;
    return r;
}

// @ 0x10a54a10
int IPM::noteStartFn(unsigned long, unsigned short ic, int fRegen, FPM* pfpm)
{
    if (m_stack.m_cnt != 0) {
        *pfpm = FPM_MOD;
        return 1;
    }
    int r = noteEndGlobalRegn(Regn::TypeMod);
    if (r) {
        m_state = FPM_FN;
        *pfpm = FPM_FN;
        bool fNeed = m_fForceParseAll || fRegen;
        m_fi.m_cur.m_sig = 0;
        m_fi.m_cur.m_cb = -1;
        m_fi.m_cur.m_ic = ic;
        m_fi.m_cur.m_cc = 0;
        m_fi.m_cur.m_type = Regn::TypeFn;
        m_fi.m_cur.m_fGlobalEffect = 0;
        m_fi.m_cur.m_fNeedsRegen = fNeed;
        m_fi.m_cur.m_x5 = 0;
        m_nCondComp = 0;
    }
    return r;
}

// @ 0x10a54ad0
int IPM::noteEndFn(unsigned long, unsigned short ic, int, FPM* pfpm, int* pf)
{
    *pf = 0;
    if (m_stack.m_cnt == 0 && m_state != FPM_MOD && m_state != FPM_PCHUSE) {
        unsigned int ok = 1;
        if (m_nCondComp)
            m_fi.m_cur.m_fGlobalEffect = 1;
        unsigned int i = m_fi.m_iRgn;
        m_fi.m_cur.m_cc = ic - m_fi.m_cur.m_ic;
        if (i < m_fi.m_rgn.m_cnt) {
            if (!m_fi.m_cur.m_fGlobalEffect || m_fi.m_rgn.m_p[i].m_fGlobalEffect) {
                m_fi.m_rgn.m_p[i] = m_fi.m_cur;
            } else {
                unsigned int r1 = noteGlobalEdit();
                ok = r1 & 1 & m_fi.m_rgn.append(m_fi.m_cur);
            }
        } else {
            ok = m_fi.m_rgn.append(m_fi.m_cur) & 1;
        }
        pSbr->noteRegion();
        m_fi.m_iRgn++;
        int r = 0;
        if (ok) {
            r = noteStartGlobalRegn(1, Regn::TypeMod);
            *pfpm = (FPM)m_state;
        }
        return r;
    }
    *pfpm = (FPM)m_state;
    return 1;
}

// @ 0x10a54c10
int IPM::noteDefine()
{
    m_fi.m_cur.m_fGlobalEffect = 1;
    return noteDefeatsMR();
}

// @ 0x10a54c30
int IPM::notePragmaHasGlobalEffect(int)
{
    m_fi.m_cur.m_fGlobalEffect = 1;
    return 1;
}

// @ 0x10a54c40
int IPM::notePragmaNeedsRegen(int)
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fNeedsRegen = 1;
    return 1;
}

// @ 0x10a54c70
int IPM::noteStartCondCompTrue()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_nCondComp++;
    return 1;
}

// @ 0x10a54c90
int IPM::noteEndCondCompTrue()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_nCondComp--;
    return 1;
}

// @ 0x10a54cb0
// regs: this ecx; name, fSystem, n on the stack (ret 0xc); /GS, a 0x30a-byte path buffer
int IPM::noteStartInclude(char* name, bool fSystem, int n)
{
    char path[0x30a];
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fGlobalEffect = 1;
    // push the includer's state, start the included file's
    if (m_stack.setSize(m_stack.m_cnt + 1))
        m_stack.m_p[m_stack.m_cnt - 1] = m_fi;
    FI nfi(fSystem, n);
    m_fi = nfi;
    if (!m_fi.m_fKnown) {
        if (!FullPath(path, name, sizeof path))
            strcpy_s(path, sizeof path, name);
        if (!m_nameMap->getNI(path, &m_fi.m_ni))
            return 0;
        unsigned int idx;
        __int64 mtime = 0;
        if (m_mtimes.find(m_fi.m_ni, &idx)) {
            mtime = m_mtimes.m_vals.m_p[idx];
        } else {
            struct _stat64i32 st;
            if (_wstat64i32((wchar_t*)UTF8ToW(path, LIFE_3), &st) != 0)
                return 0;
            mtime = st.st_mtime;
        }
        m_fi.m_mtime = mtime;
        if (!m_mtimes.add(m_fi.m_ni, mtime))
            return 0;
        m_fi.m_fKnown = true;
    }
    // the included file starts with an unknown, empty region
    m_fi.m_cur.m_sig = 0;
    m_fi.m_cur.m_cb = -1;
    m_fi.m_cur.m_ic = 1;
    m_fi.m_cur.m_cc = 0;
    m_fi.m_cur.m_type = 1;
    m_fi.m_cur.m_fGlobalEffect = 0;
    m_fi.m_cur.m_fNeedsRegen = 0;
    m_fi.m_cur.m_x5 = 0;
    return 1;
}

// @ 0x10a54eb0
// regs: this eax, o edi
FI& FI::operator=(FI const& o)
{
    m_rgn = o.m_rgn;
    m_iRgn = o.m_iRgn;
    m_cur = o.m_cur;
    m_ci = o.m_ci;
    m_unk34 = o.m_unk34;
    m_ni = o.m_ni;
    m_mtime = o.m_mtime;
    m_unk48 = o.m_unk48;
    m_fUnk4c = o.m_fUnk4c;
    m_fKnown = o.m_fKnown;
    m_unk50 = o.m_unk50;
    return *this;
}

// @ 0x10a54f30
int IPM::noteEndInclude(unsigned short)
{
    if (m_stack.m_cnt != 0) {
        if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
            m_fi.m_cur.m_fGlobalEffect = 1;
        m_fi = m_stack.m_p[m_stack.m_cnt - 1];
        m_stack.pop();
    }
    return 1;
}

// @ 0x10a54f80
int IPM::noteEndClassDefn(unsigned short, unsigned long, int* pf)
{
    *pf = 0;
    return 1;
}
// @ 0x10a54f80
int StubIPM::noteEndClassDefn(unsigned short, unsigned long, int* pf)
{
    *pf = 0;
    return 1;
}
// @ 0x10a54f80
int StubIPM::noteEndInlineMemberFn(unsigned short, int, int* pf)
{
    *pf = 0;
    return 1;
}

// @ 0x10a54fa0
int IPM::noteAccessDeclaration() { return noteDefeatsMR(); }
// @ 0x10a54fa0
int IPM::noteAttributeBlock() { return noteDefeatsMR(); }
// @ 0x10a54fa0
int IPM::noteQuasiTypeMod() { return noteDefeatsMR(); }
// @ 0x10a54fa0
int IPM::noteSizeof() { return noteDefeatsMR(); }

// @ 0x10a54fb0
int IPM::noteError()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fNeedsRegen = 1;
    return 1;
}
// @ 0x10a54fb0
int IPM::noteNeedsRegen()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fNeedsRegen = 1;
    return 1;
}
// @ 0x10a54fb0
int IPM::noteWarning()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fNeedsRegen = 1;
    return 1;
}

// @ 0x10a54fd0
int IPM::fCLChanged(unsigned long cl, CLChanged* pc)
{
    if (m_fi.m_rgn.m_cnt == 0) {
        *pc = CL_UNCHANGED;
        m_clLast = cl;
        return 1;
    }
    if (m_clLast == cl) {
        *pc = CL_SAME;
        m_clLast = cl;
        return 1;
    }
    *pc = CL_CHANGED;
    if (m_fi.m_iRgn == 0) {
        if (noteGlobalEdit()) {
            m_clLast = cl;
            return 1;
        }
    }
    return 0;
}

// @ 0x10a55060
int IPM::noteTPISigAge(PDBSIG& sig, unsigned long age)
{
    if (memcmp(&m_sig, &sig, sizeof(PDBSIG)) != 0 || age < m_age) {
        m_sig = sig;
        if (!noteGlobalEdit())
            return 0;
    }
    m_age = age;
    return 1;
}

// @ 0x10a55160
int IPM::noteEndPchCreate(FPM* pfpm)
{
    *pfpm = FPM_MOD;
    if (m_stack.m_cnt != 0)
        return 0;
    unsigned int r = noteEndGlobalRegn(Regn::TypeMod);
    unsigned int ok = 0;
    if (r & 1) {
        if (m_fGlobalEdit) {
            m_ulPchGen++;
            m_ulLast = m_ulPchGen;
        }
        ok = noteStartGlobalRegn(1, Regn::TypeMod);
        ok = r & 1 & ok;
        if (ok)
            *pfpm = (FPM)m_state;
    }
    return ok;
}

// @ 0x10a551c0
int IPM::noteEndPchUse(FPM* pfpm)
{
    unsigned int r = 1;
    *pfpm = FPM_MOD;
    if (m_stack.m_cnt != 0)
        return 0;
    if (m_ulLast < m_ulPch) {
        m_ulLast = m_ulPch;
        r = noteGlobalEdit() & 1;
        if (r == 0)
            return 0;
    }
    int ok = (noteEndGlobalRegn(Regn::TypeMod) && noteStartGlobalRegn(1, Regn::TypeMod)) ? 1 : 0;
    if (r & ok)
        *pfpm = (FPM)m_state;
    return r & ok;
}

// @ 0x10a55240
int IPM::noteHasGlobalEffect()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fGlobalEffect = 1;
    return 1;
}
// @ 0x10a55240
int IPM::noteTemplateSpecialization()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fGlobalEffect = 1;
    return 1;
}
// @ 0x10a55240
int IPM::noteUnprotoFn()
{
    if (m_state != FPM_MOD && m_state != FPM_PCHUSE)
        m_fi.m_cur.m_fGlobalEffect = 1;
    return 1;
}

// @ 0x10a55260
int IPM::noteNameUse(char* name)
{
    unsigned int h = SigForPbCb((unsigned char const*)name, (unsigned long)strlen(name), 0) & 0x3fff;
    if (!m_names.ensureRoomFor(h))
        return 0;
    m_names.m_p[h >> 5] |= 1u << (h & 31);
    return 1;
}

// @ 0x10a552d0
int IPM::wasNameEverUsed(char* name) const
{
    unsigned int h = SigForPbCb((unsigned char const*)name, (unsigned long)strlen(name), 0) & 0x3fff;
    if (h < (m_names.m_cnt << 5) && (m_names.m_p[h >> 5] & (1u << (h & 31))) != 0)
        return 1;
    return 0;
}

// @ 0x10a55340
int IPM::noteBrowsePatch(unsigned short a, unsigned short b)
{
    if (m_bri.m_cnt <= m_fi.m_iRgn) {
        BRI t;
        t.m_ic0 = a;
        t.m_cb0 = b;
        t.m_l = -1;
        if (m_bri.setSize(m_bri.m_cnt + 1))
            m_bri.m_p[m_bri.m_cnt - 1] = t;
    }
    m_bri.m_p[m_fi.m_iRgn].m_ic1 = a;
    m_bri.m_p[m_fi.m_iRgn].m_cb1 = b;
    return 1;
}

// @ 0x10a553e0
int IPM::noteBrowsePatch(unsigned short a, unsigned short b, long l)
{
    noteBrowsePatch(a, b);
    m_bri.m_p[m_fi.m_iRgn].m_l = l;
    return 1;
}

// @ 0x10a55420
long IPM::cbBrowsePatches()
{
    return m_bri.m_cnt;
}

// @ 0x10a55430
int IPM::queryBrowsePatch(unsigned int i, SbrPatch** pp)
{
    if (m_bri.m_cnt <= i) {
        *pp = 0;
        return 0;
    }
    *pp = (SbrPatch*)&m_bri.m_p[i];
    return 1;
}

// @ 0x10a55470
int IPM::clearBrowsePatches()
{
    m_bri.setSize(m_fi.m_iRgn);
    return 1;
}

// @ 0x10a55490
int IPM::noteBscmakeUpdate()
{
    for (unsigned int i = 0; i < m_bri.m_cnt; i++) {
        BRI* p = &m_bri.m_p[i];
        p->m_ic0 = p->m_ic1;
        p->m_cb0 = p->m_cb1;
        p->m_l = -1;
    }
    return 1;
}

// @ 0x10a554e0
int IPM::noteGlobalEdit()
{
    m_fGlobalEdit = 1;
    if (m_state == FPM_MOD)
        m_state = FPM_PCHUSE;
    return m_fi.m_rgn.setSize(m_fi.m_iRgn);
}

// ---------------------------------------------------------------------------------------------------- containers

// @ 0x10a55510
template<class T> Array<T>& Array<T>::operator=(Array<T> const& o)
{
    if (&o != this) {
        if (m_cap < o.m_cnt) {
            delete[] m_p;
            m_cap = o.m_cnt;
            m_p = new T[o.m_cnt];
        }
        m_cnt = o.m_cnt;
        for (unsigned int i = 0; i < m_cnt; i++)
            m_p[i] = o.m_p[i];
    }
    return *this;
}

// @ 0x10a555d0
template<class T> int Array<T>::append(T const& t)
{
    if (setSize(m_cnt + 1)) {
        m_p[m_cnt - 1] = t;
        return 1;
    }
    return 0;
}

// @ 0x10a55610
template<class T> int Stack<T>::pop()
{
    if (this->m_cnt != 0) {
        T fresh(false, 0);
        this->m_p[this->m_cnt - 1] = fresh;
        this->setSize(this->m_cnt - 1);
        return 1;
    }
    return 0;
}

// @ 0x10a55680
template<class K, class V, class H> Map<K, V, H>::Map(unsigned int)
{
    m_keys.m_p = new K[1];
    m_keys.m_cap = 1;
    m_keys.m_cnt = 1;
    m_vals.m_p = new V[1];
    m_vals.m_cap = 1;
    m_vals.m_cnt = 1;
    m_n = 0;
}

// @ 0x10a55710
template<class K, class V, class H> Map<K, V, H>::~Map()
{
}

// @ 0x10a55750
// (Map<unsigned long, unsigned long>::Map, the same template)

// @ 0x10a557e0
// Regn::`default ctor closure' (compiler-generated from Regn(), used by the vector constructor in Array<Regn>)

// @ 0x10a55800
// `vector dtor iterator' for FI (compiler-generated: Array<FI>'s delete[])

// @ 0x10a55830
// Array<Regn>::setSize: the one template below, for each element type
template<class T> int Array<T>::setSize(unsigned int n)
{
    if (n > ArrayMax<T>::v)
        return 0;
    if (m_cap < n) {
        unsigned int cap = (m_cap * 3) >> 1;
        if (cap < n)
            cap = n;
        if (cap > ArrayMax<T>::v)
            cap = ArrayMax<T>::v;
        T* p = new T[cap];
        if (m_p) {
            for (unsigned int i = 0; i < m_cnt; i++)
                p[i] = m_p[i];
            delete[] m_p;
        }
        m_p = p;
        m_cap = cap;
    }
    m_cnt = n;
    return 1;
}
// @ 0x10a55920 Array<FI>::setSize
// @ 0x10a55b10 Array<BRI>::setSize
// @ 0x10a55f40 Array<__int64>::setSize
// @ 0x10a55fe0 Array<unsigned long>::setSize

// @ 0x10a55a40
template<class K, class V, class H> int Map<K, V, H>::add(K key, V val)
{
    unsigned int i;
    if (find(key, &i)) {
        m_vals.m_p[i] = val;
        return 1;
    }
    if (i != (unsigned int)-1) {
        if (i < (m_deleted.m_cnt << 5))
            m_deleted.m_p[i >> 5] &= ~(1u << (i & 31));
        if (m_present.ensureRoomFor(i))
            m_present.m_p[i >> 5] |= 1u << (i & 31);
        m_keys.m_p[i] = key;
        m_vals.m_p[i] = val;
        grow();
        return 1;
    }
    return 0;
}

// @ 0x10a55be0
// FI::`default ctor closure' (compiler-generated: FI(false, 0), used by the vector constructor in Array<FI>)

// @ 0x10a55bf0
// regs: this esi, key and pi on the stack (ret 8)
template<class K, class V, class H> int Map<K, V, H>::find(K key, unsigned int* pi) const
{
    unsigned int i0 = key % m_keys.m_cnt;
    unsigned int firstFree = (unsigned int)-1;
    unsigned int i = i0;
    do {
        if (m_present.test(i)) {
            if (m_keys.m_p[i] == key) {
                *pi = i;
                return 1;
            }
        } else {
            if (firstFree == (unsigned int)-1)
                firstFree = i;
            if (!m_deleted.test(i))
                break;
        }
        i = (i + 1) & -(int)(i + 1 < m_keys.m_cnt);
    } while (i != i0);
    *pi = firstFree;
    return 0;
}

// @ 0x10a55cb0
// regs: this edi
template<class K, class V, class H> int Map<K, V, H>::grow()
{
    m_n++;
    if (m_n >= (m_keys.m_cnt * 2) / 3 + 1) {
        Map bigger(m_n);
        unsigned int size = ((m_keys.m_cnt * 2) / 3) * 2 + 2;
        if (!bigger.m_keys.setSize(size) || !bigger.m_vals.setSize(size))
            return 0;
        EnumMap<K, V, H> e(*this);
        while (e.next()) {
            if (!bigger.transfer(m_keys.m_p[e.m_i], &m_vals.m_p[e.m_i]))
                return 0;
        }
        swap(bigger);
    }
    return 1;
}

// @ 0x10a55d90
template<class K, class V, class H> void EnumMap<K, V, H>::reset()
{
    m_i = (unsigned int)-1;
}

// @ 0x10a55da0
template<class K, class V, class H> int EnumMap<K, V, H>::next()
{
    m_i++;
    while (m_i < m_map->m_keys.m_cnt) {
        if (m_map->m_present.test(m_i))
            return 1;
        m_i++;
    }
    return 0;
}

// @ 0x10a55e00
// regs: this ecx, o eax
template<class K, class V, class H> void Map<K, V, H>::swap(Map& o)
{
#define SWAP1(f) { unsigned long t = *(unsigned long*)&(f); *(unsigned long*)&(f) = *(unsigned long*)&(o.f); *(unsigned long*)&(o.f) = t; }
    SWAP1(m_present.m_p); SWAP1(m_present.m_cnt); SWAP1(m_present.m_cap);
    SWAP1(m_deleted.m_p); SWAP1(m_deleted.m_cnt); SWAP1(m_deleted.m_cap);
    SWAP1(m_keys.m_p); SWAP1(m_keys.m_cnt); SWAP1(m_keys.m_cap);
    SWAP1(m_vals.m_p); SWAP1(m_vals.m_cnt); SWAP1(m_vals.m_cap);
    SWAP1(m_n);
#undef SWAP1
}

// @ 0x10a55ea0
template<class K, class V, class H> int Map<K, V, H>::transfer(K key, V* pval)
{
    unsigned int i;
    if (find(key, &i))
        return 0;
    if (i < (m_deleted.m_cnt << 5))
        m_deleted.m_p[i >> 5] &= ~(1u << (i & 31));
    if (m_present.ensureRoomFor(i))
        m_present.m_p[i >> 5] |= 1u << (i & 31);
    m_keys.m_p[i] = key;
    m_vals.m_p[i] = *pval;
    grow();
    return 1;
}

// @ 0x10a56080
int ISet::ensureRoomFor(unsigned int bit)
{
    unsigned int need = (bit >> 5) + 1;
    while (m_cnt < need) {
        if (!setSize(m_cnt + 1))
            return 0;
        m_p[m_cnt - 1] = 0;
    }
    return 1;
}

// @ 0x10a560d0
ISet::ISet(unsigned int)
{
    m_p = new unsigned long[0x200];
    m_cap = 0x200;
    m_cnt = 0x200;
    for (unsigned int i = 0; i < m_cnt; i++)
        m_p[i] = 0;
}

// @ 0x10a70380
// ciNil's dynamic initializer (CI::CI zeroes the five words)
