// c1.h: the one header a c1.dll module includes (c1.dll = the VS2005 SP1 C front end, 14.00.50727.762).
//
// c1.dll was built as C++ (/TP /O2 /Gr /GL, linked /LTCG; docs/c1/decomp.md). Its PDB names are mangled with full
// types, so every declaration here must mangle exactly as the original's name does: `struct` vs `class` (U vs V),
// `const`, `bool`, enums by name, static/virtual, access (public/protected/private are part of a member's name).
// `python3 tools/ltcgcpp.py sigs c1.dll <obj>` prints each function's demangled prototype; `... globals c1.dll <obj>`
// the data publics a module touches.
//
// Field comments: +0xNN offset, [C] confirmed at the VA given, [I] inferred.
#pragma once

#include <stddef.h>
#include <stdio.h>
#include <io.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <windows.h>

#define C1_AT(T, f, off) typedef char c1_at_##T##_##f[offsetof(T, f) == (off) ? 1 : -1]
#define C1_SIZE(T, n) typedef char c1_size_##T[sizeof(T) == (n) ? 1 : -1]

// Inlining brackets (docs/c2/decomp.md "Levers"): our probe has far fewer callers than c1, so LTCG inlines callees
// that the original calls. NOINL before a function, INL after it; NOINL1 allows one level.
#define NOINL __pragma(inline_depth(0))
#define NOINL1 __pragma(inline_depth(1))
#define INL __pragma(inline_depth())

// In the body of a class with private/protected functions: lets ltcg.py --all-internal's generated forwarders call
// them (tools/ltcgcpp.py befriends). A friend declaration changes neither layout nor mangled names.
#define LTCG_ROOTS template<int> friend struct c2root_access

// ---------------------------------------------------------------------------------------------------- memory
// Seven heaps, one per lifetime (HeapManager::ActiveHeaps is 7 * 0x1c bytes at 0x10ab8920). The value names are
// ours (the PDB is stripped of types); 0 is the lifetime SAClass pools serve.
enum lifetime_e {
    LIFE_0 = 0, LIFE_1, LIFE_2, LIFE_3, LIFE_4, LIFE_5, LIFE_6
};

extern SYSTEM_INFO systemInfo;                       // 0x10ab6650 ?systemInfo@@3U_SYSTEM_INFO@@A

class PCHHeapManager;

class VirtualHeap {                                  // 0x1c bytes [C] (ActiveHeaps stride, ??2@YAPAXIW4lifetime_e@@@Z)
public:
    // One per lifetime, in a static table in nheapall.obj (0x10a75428, 7 * 0x10 bytes)
    struct HeapParameters {
        lifetime_e life;                             // +0x00 [C 0x10a75428: 0..6]
        unsigned long cbReserve;                     // +0x04 bytes to reserve [C 0x10a57f70]
        unsigned long cbCommit;                      // +0x08 commit granularity, a power of 2 [C 0x10a57f70]
        bool fPCH : 1;                               // +0x0c bit 0: goes into the PCH; reserve scaled by /Zm [C]
        bool fBit1 : 1;                              // +0x0c bit 1 [I]
        bool fBit2 : 1;                              // +0x0c bit 2 [I]
    };
    // A pool of equal-sized objects carved out of whole pages (SAClass<T,N>::m_allocator, 0x10 bytes)
    struct SubAllocator {
        char* m_cur;                                 // +0x00 next free byte [C 0x10a31860]
        unsigned int m_left;                         // +0x04 bytes left in the current block [C 0x10a31860]
        unsigned int m_minPages;                     // +0x08 pages to take at least [C 0x10a31860]
        VirtualHeap* m_heap;                         // +0x0c heap the pages come from [C 0x10a31860]
    };

    char* m_cur;                                     // +0x00 next free byte [C 0x10a01d40]
    char* m_end;                                     // +0x04 end of the committed part [C 0x10a01d40]
    char* m_base;                                    // +0x08 start of the reservation; it begins with a copy of
                                                     //       the previous VirtualHeap (a chain) [C 0x10a57fe0]
    unsigned long m_cbCommitted;                     // +0x0c [C 0x10a582a0]
    HeapParameters const* m_params;                  // +0x10 [C 0x10a57fe0]
    unsigned long m_cbReserved;                      // +0x14 [C 0x10a57fe0]
    unsigned long m_cbInitial;                       // +0x18 committed bytes at Create [C 0x10a57fe0]

    // 0x10a01d40 (emitted in p0expr.obj; called, not inlined, by most callers: noinline keeps it out of line in our
    // smaller build, and its convention is the standard __thiscall anyway)
    __declspec(noinline) void* AllocEven(unsigned int cb) {
        char* p = m_cur;
        if (p + cb > m_end) {
            HeapExtend(cb);
            p = m_cur;
        }
        m_cur = p + cb;
        return p;
    }
    // AllocEven as LTCG inlined it in some callers (LocalPCHHeap::LocalPCHHeap 0x10a58580, CreatePCH 0x10a59140)
    __forceinline void* AllocEvenInl(unsigned int cb) {
        char* p = m_cur;
        if (p + cb > m_end) {
            HeapExtend(cb);
            p = m_cur;
        }
        m_cur = p + cb;
        return p;
    }

    static unsigned long __fastcall FigureHeapSize(HeapParameters const* params);          // 0x10a57f70
    bool Create(HeapParameters const* params, void* base, unsigned int cb);                // 0x10a57fe0
    void Destroy();                                                                         // 0x10a581a0
    static void __fastcall emitPCHExceededFatal();                                          // 0x10a58200
    bool HeapExtend(unsigned int cb);                                                       // 0x10a582a0
    void Reset();                                                                           // 0x10a58340
    void* GetAlignedPages(unsigned int nPages, unsigned int* pcb);                          // 0x10a583a0

    static int Cmd_ScaleMemory;                      // 0x10a89834 /Zm percentage
    static void* Cmd_pPCHHeapAddress;                // 0x10a89838
    static bool PCHHeapExceeded;                     // 0x10ab5f8a
};
C1_SIZE(VirtualHeap, 0x1c);

// One heap saved in (or loaded from) a precompiled header. Vtable order [C 0x10a82e7c ??_7LocalPCHHeap@@6B@].
class PCHHeap {
public:
    enum Mode_e { Mode_0 = 0, Mode_1 = 1, Mode_2 = 2 };   // 2: built here (mapped copy-on-write) [I]
    enum Status_e { Status_0 = 0, Status_1 = 1, Status_2 = 2, Status_3 = 3, Status_Failed = 4, Status_5 = 5,
                    Status_Loaded = 6 };
    virtual Status_e MapAtAddress(void* hMap, bool keep, void* hFile) = 0;                 // slot 0
    virtual Status_e LoadAtAddress(void* hFile) = 0;                                       // slot 1
    virtual void UnLoad() = 0;                                                              // slot 2
    virtual void SaveNewHeap(void* hFile) = 0;                                              // slot 3
    virtual void SaveDescriptor(void* hFile);                                               // slot 4, 0x10a58420
    virtual unsigned int GetExactSize() const = 0;                                          // slot 5
    static PCHHeap* __fastcall LoadDescriptor(void* hFile, PCHHeapManager* owner);          // 0x10a584b0

    unsigned long m_descOffset;                      // +0x04 file offset of the descriptor [C 0x10a58420]
    Mode_e m_mode;                                   // +0x08 [C 0x10a58420]
    Status_e m_status;                               // +0x0c [C 0x10a58d50]
    PCHHeapManager* m_owner;                         // +0x10 [C 0x10a58420]
};

class LocalPCHHeap : public PCHHeap {                // 0x3c bytes [C 0x10a584b0 AllocEven(0x3c)]
    LTCG_ROOTS;
public:
    LocalPCHHeap(VirtualHeap* heap, PCHHeapManager* owner);                                 // 0x10a58580
    virtual Status_e MapAtAddress(void* hMap, bool keep, void* hFile);                     // 0x10a586d0
    virtual Status_e LoadAtAddress(void* hFile);                                           // 0x10a587f0
    virtual void UnLoad();                                                                  // 0x10a58960
    virtual void SaveNewHeap(void* hFile);                                                  // 0x10a58a10
    virtual void SaveDescriptor(void* hFile);                                               // 0x10a58a90
    virtual unsigned int GetExactSize() const;                                              // 0x10a58b40
protected:
    friend class PCHHeap;                            // LoadDescriptor uses the protected constructor
    LocalPCHHeap(void* hFile, Mode_e mode, PCHHeapManager* owner);                          // 0x10a58610
    void ReadHeap(void* hFile);                                                             // 0x10a58880
    void WriteHeap(void* hFile);                                                            // 0x10a58900
public:
    unsigned long m_fileOffset;                      // +0x14 [C 0x10a58610]
    char* m_base;                                    // +0x18 address the heap lives at [C 0x10a58580]
    unsigned long m_cb;                              // +0x1c [C 0x10a58580]
    char* m_mem;                                     // +0x20 [C 0x10a586d0]
    void* m_tail;                                    // +0x24 reservation after the mapped part [C 0x10a586d0]
    void* m_hMap;                                    // +0x28 [C 0x10a586d0]
    void* m_hFile;                                   // +0x2c [C 0x10a586d0]
    char* m_view;                                    // +0x30 [C 0x10a586d0]
    bool m_fAllocated;                               // +0x34 read into VirtualAlloc'ed memory, not mapped [C 0x10a587f0]
    unsigned long m_cbRegion;                        // +0x38 [C 0x10a586d0]
};
C1_SIZE(LocalPCHHeap, 0x3c);

class PCHHeapManager {                               // 0x20 bytes (HeapManager::ThePCH 0x10abc660)
    LTCG_ROOTS;
public:
    int m_count;                                     // +0x00 [C 0x10a58b50]
    PCHHeap** m_heaps;                               // +0x04 [C 0x10a58b50]
    unsigned long m_endOffset;                       // +0x08 [C 0x10a58e80]
    unsigned char* m_name;                           // +0x0c PCH file name (UTF-8) [C 0x10a58b50]
    unsigned long m_offset;                          // +0x10 file offset of the heap header [C 0x10a58b50]
    void* m_hFile;                                   // +0x14 [C 0x10a58b50]
    void* m_hMap;                                    // +0x18 [C 0x10a58f50]
    int m_count2;                                    // +0x1c [C 0x10a58b50]

    void Create(unsigned char* name, unsigned long offset);                                // 0x10a58b50
    void Destroy();                                                                         // 0x10a58d50
    void WriteToPCH(unsigned char* name, unsigned long offset);                            // 0x10a58dc0
    void LoadFromPCH();                                                                     // 0x10a58f50
private:
    void WritePCHHeader();                                                                  // 0x10a58e80
};
C1_SIZE(PCHHeapManager, 0x20);

class HeapManager {
    LTCG_ROOTS;
public:
    static VirtualHeap ActiveHeaps[7];               // 0x10ab8920 ?ActiveHeaps@HeapManager@@2PAVVirtualHeap@@A
    static PCHHeapManager ThePCH;                    // 0x10abc660
    static void __fastcall InitGlobalHeaps(bool);                                           // 0x10a59050
    static void __fastcall CreatePCH(unsigned char*, unsigned long);                       // 0x10a59140
private:
    static void __fastcall InitPCHLifeHeaps();                                              // 0x10a590b0
    static void __fastcall DestroyPCHLifeHeaps();                                           // 0x10a590f0
    static void* m_hMap;                                                                    // 0x10ab88e0
};

class AllSAClasses {
public:
    static void __fastcall Initialize();                                                    // 0x10a57ba0
    static void __fastcall Reinitialize();                                                  // 0x10a57d50
};

// 0x10a05f80 ??2@YAPAXIW4lifetime_e@@@Z (emitted in p0gettok.obj; LTCG passes cb in ecx, lifetime in eax).
// Global operator new is __cdecl whatever /Gr says (YA in the name).
inline void* __cdecl operator new(size_t cb, lifetime_e life)
{
    return HeapManager::ActiveHeaps[life].AllocEven((cb + 3) & ~3);
}
// operator new[] with a lifetime is never emitted out of line; `new (life) T[n]` gives the overflow check
// (mul / seto / neg / or) seen at 0x10a58c8f.
inline void* __cdecl operator new[](size_t cb, lifetime_e life)
{
    return HeapManager::ActiveHeaps[life].AllocEven((cb + 3) & ~3);
}

// Fixed-size object pools: a class T derives from SAClass<T, 1> and gets T-sized blocks from its own page pool for
// lifetime 0, from the lifetime's heap otherwise. One out-of-line operator new per T, emitted in the first module
// that uses it (SAClass<Assoc_t,1> in dict.obj, 0x10a31860). m_allocator is private (`0` in its name).
template<class T, int N> class SAClass {
public:
    static void* __fastcall operator new(size_t cb, lifetime_e life)
    {
        if (life == LIFE_0) {
            VirtualHeap::SubAllocator& a = m_allocator;
            char* p;
            if (a.m_left < sizeof(T)) {
                unsigned int pages = (sizeof(T) - 1) / systemInfo.dwPageSize + 1;
                if (a.m_minPages > pages)
                    pages = a.m_minPages;
                p = (char*)a.m_heap->GetAlignedPages(pages, &a.m_left);
            } else {
                p = a.m_cur;
            }
            a.m_cur = p + sizeof(T);
            a.m_left -= sizeof(T);
            return p;
        }
        return ::operator new(sizeof(T), life);
    }
private:
    friend class AllSAClasses;
    static VirtualHeap::SubAllocator m_allocator;
};
template<class T, int N> VirtualHeap::SubAllocator SAClass<T, N>::m_allocator;

// ---------------------------------------------------------------------------------------------------- error.obj
// Message numbers; the values are the numbers the original passes (names ours).
enum FatalNumber { FATAL_ICE = 1, FATAL_PCH_INCONSISTENT = 0x17, FATAL_NOMEM = 0x3c, FATAL_PCH_TOOBIG = 0x4c,
                   FATAL_PCH_FILESIZE = 0x4f, FATAL_CLOSE = 0x52, FATAL_OPEN = 0x53, FATAL_READ = 0x54,
                   FATAL_WRITE = 0x55, FATAL_SEEK = 0x56, FATAL_SIZE = 0x57, FATAL_ENC_ABORT = 0x63,
                   FATAL_PCH_WRONG = 0x354 };
enum ErrorNumber { ERROR_PCH_MEMORY = 0xf13 };
struct _message {                                    // __MSGTAB entries
    int number;
    char const* text;
};
extern _message __MSGTAB[];                          // 0x10a89bd8 ?__MSGTAB@@3PAU_message@@A

void __fastcall preloadMessages();                                                         // 0x10a504c0
void __cdecl error(ErrorNumber, ...);                                                      // 0x10a50590
// fatal_io_*: fatal_varargs(n, msg, file ? file : "", 'e'/'E', errno/GetLastError()) unless ExecutionState is 6 or 7;
// file arrives in eax (LTCG). fatal_io_CRT returns 0 then, so it is not noreturn.
int __fastcall fatal_io_CRT(FatalNumber, int, unsigned char*);                             // 0x10a50830
__declspec(noreturn) void __fastcall fatal_io_Win32(FatalNumber, int, unsigned char*);     // 0x10a50870
__declspec(noreturn) void __cdecl fatal(FatalNumber);                                      // 0x10a508b0
__declspec(noreturn) void __cdecl fatal_varargs(FatalNumber, ...);                         // 0x10a50900
int __cdecl format(char*, char const*, int, ...);                                          // 0x10a50e90

// Internal-error check with the original file's line numbers: `C1_ASSERT(e, line)` after
// `#define C1_FILE "<obj>.c"` (the string is F:\SP\VCTOOLS\Compiler\CxxFE\sl\P1\C\<obj>.c in c1.dll).
#define C1_SRCDIR "F:\\SP\\VCTOOLS\\Compiler\\CxxFE\\sl\\P1\\C\\"
#define C1_ICE(line) fatal_varargs(FATAL_ICE, C1_SRCDIR C1_FILE, line)
#define C1_ASSERT(e, line) do { if (!(e)) C1_ICE(line); } while (0)

// ---------------------------------------------------------------------------------------------------- other modules
// p0io.obj
void __fastcall WriteMessageWorker(char const*, unsigned int, FILE*);                      // 0x10a08ae0
extern unsigned char* PchPFile;                                                            // 0x10a8bcc4
struct MemFile_t {                                   // an in-memory source file (curFileNo == -5) [C 0x10a53c60]
    unsigned char* m_base;                           // +0x00
    long m_cb;                                       // +0x04
    unsigned char* m_cur;                            // +0x08
    long m_left;                                     // +0x0c  bytes after m_cur
};
struct s_filelist {
    unsigned char m_unk00[4];
    MemFile_t* m_mem;                                // +0x04 [C 0x10a53c60]
    unsigned char m_unk08[0x0c];
    unsigned char* m_bufStart;                       // +0x14 [I 0x10a58c14]
    long m_cbBuf;                                    // +0x18 bytes read into the buffer [C 0x10a53c60]
    unsigned char* m_bufPos;                         // +0x1c [I 0x10a58c14]
    unsigned char m_unk20[0x0c];
    unsigned char m_fEofNewline : 1;                 // +0x2c bit 0 [C 0x10a53c60] (name a guess)
};
extern s_filelist* Ftop;                                                                   // 0x10a8bdf4
extern int curFileNo;                                // 0x10a8be04  CRT handle; -5 = in-memory (Ftop->m_mem)
int __fastcall FtopRead(void* buf, unsigned int cb);                                       // 0x10a08c90 (eax, ecx)
// p0scan / p0gettok
extern unsigned char* Current_char;                                                        // 0x10ab1de4
struct s_expstr {
    unsigned char m_unk00[0x18];
    unsigned char* m_cur;                            // +0x18 [C 0x10a53980]
};
extern s_expstr Macro_expansion[];                                                         // 0x10a9afa8
extern int Macro_depth;                                                                    // 0x10ab5ec4
// The scanner's position: the macro expansion's while expanding, else Current_char.
#define C1_CUR_CHAR() (Macro_depth ? Macro_expansion[0].m_cur : Current_char)
// position.obj / tokstrm
class Position {
public:
    unsigned char* getFileName() const;              // 0x10a093d0 (this pushed: LTCG)
private:
    void* m_p;                                       // 4 bytes: fatalVA takes a Position by value
};
class TokenStreamStack {
public:
    Position m_pos;                                  // +0x00 (the only member we use)
};
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560
// main.obj
enum CompilerExecutionState_t { };                   // values 6 and 7: shutting down (fatal errors are dropped)
extern CompilerExecutionState_t ExecutionState;                                            // 0x10a8bd70
// main.obj
void __fastcall OKToHandleCtrlC();                                                         // 0x10a4a580
extern int HandlingControlC;                                                               // 0x10a8a3a0
// Edit and Continue
struct EncMemBufHeader {
    unsigned char m_unk00[0x0c];
    unsigned char* m_pos;                            // +0x0c [C 0x10a58c21]
    int m_fWorkingSet;                               // +0x10 [C 0x10a58c0c]
    void* m_hEvent;                                  // +0x14 [C 0x10a58c25]
    void* m_hAbort;                                  // +0x18 [C 0x10a58796]
};
extern EncMemBufHeader* pEncMemBufHeader;                                                  // 0x10ab5ed0
extern int fEncCompile;                                                                    // 0x10ab5ed8
extern int IOGlobalVal;                                                                    // 0x10ab70cc
// utf8.obj (C, not C++: @UTF8ToUnicodeCch@16)
extern "C" int __fastcall UTF8ToUnicodeCch(unsigned char const* src, int cchSrc, wchar_t* dst, int cchDst);

// mspdb80.dll (import by name)
extern "C" __declspec(dllimport) unsigned long __cdecl SigForPbCb(unsigned char const* pb, unsigned long cb,
                                                                  unsigned long sig);

// ---------------------------------------------------------------------------------------------------- global new/delete
// ??3@YAXPAX@Z (p0chrmap.obj, 0x10a01000) is free() with a null check; ??2@YAPAXI@Z has no body in c1.dll (always
// inlined): malloc, fatal(FATAL_NOMEM) on failure [C 0x10a539c0]. Stand-ins in probe_p0chrmap.cpp.
void* __cdecl operator new(size_t cb);
void __cdecl operator delete(void* p);

// ---------------------------------------------------------------------------------------------------- sigmgr.obj
// Source signatures for minimal rebuild: FESigMgr is the front end's side (notified as files open and close),
// IPMSigMgr the side the PDB's IPM queries. FESigMgr::open picks SigMgr (signatures on) or SigMgrStub.
struct IPMSigMgr {                                   // vtable 0x10a82b6c (pure)
    virtual bool preceedingRgn(unsigned long* psig, long* pcb) = 0;
    virtual bool nextRgn(long cb, unsigned long* psig, long* pcb) = 0;
    virtual void reset() = 0;
};
struct __declspec(novtable) FESigMgr {               // no vtable of its own in c1.dll
    virtual bool noteOpenFile(IPMSigMgr*) = 0;
    virtual bool noteCloseFile(IPMSigMgr*) = 0;
    virtual void sigToCurChar() = 0;
    virtual void freshBuf() = 0;
    virtual void close() = 0;
    virtual void sigNonSource(unsigned char* pb, long cb) = 0;
    virtual void adjustForCurrentChar() = 0;
    virtual void resetCurrentSource() = 0;
    static bool open(bool fSig, FESigMgr** ppFE, IPMSigMgr** ppIPM);   // 0x10a539c0 (the pointers folded)
};
extern FESigMgr* pSigMgr;                                                                  // 0x10aa4ac8
extern IPMSigMgr* pIPMSigMgr;                                                              // 0x10ab88dc

class SigMgr : public FESigMgr, public IPMSigMgr {   // 0x14 bytes; vtables 0x10a82bb0, 0x10a82bd4
public:
    SigMgr() : m_sig((unsigned long)-1), m_cb(0) {}
    virtual bool noteOpenFile(IPMSigMgr*);
    virtual bool noteCloseFile(IPMSigMgr*);
    virtual void sigToCurChar();
    virtual void freshBuf();
    virtual void close();
    virtual void sigNonSource(unsigned char* pb, long cb);
    virtual void adjustForCurrentChar();
    virtual void resetCurrentSource();
    virtual bool preceedingRgn(unsigned long* psig, long* pcb);
    virtual bool nextRgn(long cb, unsigned long* psig, long* pcb);
    virtual void reset();
    unsigned long m_sig;                             // +0x08 running signature
    long m_cb;                                       // +0x0c bytes signed
    unsigned char* m_pbStart;                        // +0x10 first byte not yet signed
private:
    static unsigned int level;                       // 0x10a8983c include depth
    static SigMgr* rgSigMgrStack[0x401];             // 0x10ab78d8 saved state per include level
};

class SigMgrStub : public FESigMgr, public IPMSigMgr {   // 8 bytes; vtables 0x10a82b7c, 0x10a82ba0
public:
    virtual bool noteOpenFile(IPMSigMgr*);
    virtual bool noteCloseFile(IPMSigMgr*);
    virtual void sigToCurChar() {}                   // the empty ones fold (ICF) into SBRDisabled::Abort
    virtual void freshBuf() {}
    virtual void close();
    virtual void sigNonSource(unsigned char* pb, long cb);
    virtual void adjustForCurrentChar() {}
    virtual void resetCurrentSource() {}
    virtual bool preceedingRgn(unsigned long* psig, long* pcb);
    virtual bool nextRgn(long cb, unsigned long* psig, long* pcb);
    virtual void reset() {}
};

// ---------------------------------------------------------------------------------------------------- dict.obj
// Hash tables keyed by pointer-sized values. The hash and equality functions are picked by index from two tables.
enum fnHash_et { fnAliasHash = 0, fnPtrHash = 1, fnNumericKeyHash = 2 };
enum fnEq_et { fnAliasEq = 0, fnPtrEq = 1, fnNumericKeyEq = 2 };

struct Assoc_t : public SAClass<Assoc_t, 1> {        // 0x0c bytes [C 0x10a31750]
    void* key;                                       // +0x00
    void* value;                                     // +0x04
    Assoc_t* next;                                   // +0x08 next in the bucket
};

struct s_dict_t {                                    // 0x18 bytes [C 0x10a316e0]
    lifetime_e life;                                 // +0x00 heap for the Assoc_t entries
    fnEq_et eq;                                      // +0x04
    fnHash_et hash;                                  // +0x08
    unsigned short nBuckets;                         // +0x0c
    bool flag0 : 1;                                  // +0x0e bit 0 (DictNew's 5th argument; unused here)
    bool flag1 : 1;                                  // +0x0e bit 1 (DictNew's 6th argument; unused here)
    Assoc_t** buckets;                               // +0x10
    int count;                                       // +0x14
};
C1_SIZE(s_dict_t, 0x18);

s_dict_t* __fastcall DictNew(int nBuckets, lifetime_e life, fnHash_et hash, fnEq_et eq, bool f0, bool f1);
void __fastcall DictAtKeyPutValue(s_dict_t* d, void* key, void* value);
void* __fastcall DictValueAtKey(s_dict_t* d, void* key);
Assoc_t* __fastcall DictFindAssoc(s_dict_t* d, void* key, unsigned int bucket);
unsigned int __fastcall AliasHash(void*);
unsigned int __fastcall PtrHash(void*);
unsigned int __fastcall NumericKeyHash(void*);
bool __fastcall AliasEq(void*, void*);
bool __fastcall PtrEq(void*, void*);
bool __fastcall NumericKeyEq(void*, void*);
