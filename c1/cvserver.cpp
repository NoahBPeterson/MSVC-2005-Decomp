// cvserver.obj: CodeView type records for the debug info: the type-record buffers (CVTypeBufferStack_t), the type
// server hookup (CVTSInit, WriteTypeServerRecord, CVTSEnd), the type-index builders (TiForType and its helpers for
// pointers, arrays, functions, const/volatile, enums and tags, member lists), the numeric / string insertion helpers
// (CbInsert*), the PCH records and WriteTypesToInil (which writes a record through the IL sink). The obj also holds
// the inline std::list / std::logic_error code the linker placed here and a few small WorkList_t / Type_t /
// ILSink / PDBManager_t methods.
// c1.dll 0x10a1a2c0-0x10a1c7a4 and the EH funclets 0x10a6e010 / 0x10a6e030, 66 rows. Status: src/c1/cvserver.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
#include "c1.h"
#include <stdarg.h>
#include <stdexcept>
#include <stdlib.h>

#define C1_FILE "cvserver.c"

/* local declarations: to merge into the shared headers */

enum PASS { PASS_NONE = 0 };
enum INIT_TYPE { INIT_NONE = 0 };
enum WarningNumber { WARNING_NONE = 0 };

bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
void __fastcall UTF8ToW_dummy();
extern "C" int __fastcall UnicodeToUTF8Cch(unsigned short const* src, int cchSrc, char* dst, int cchDst);   // 0x10a19e00
unsigned short* __fastcall UTF8ToW(char const*, lifetime_e);                               // 0x10a09380

class Symbol_t;
class Type_t;
struct Id_t {
    unsigned long m_unk00;
    char* m_text;                                    // +0x04 the name
    unsigned long m_flags;                           // +0x08 bit 22 (0x400000): the compiler-made name of an unnamed tag
};
extern Id_t* g_idAbstract;                                                                 // 0x10a8ae80 the nameless id

// a linked symbol (the scope's member list links symbols through +0x0c, to the next symbol's +0x08)
struct SymLink {
    Id_t* m_id;                                      // +0x00 (of the symbol)
    SymLink* m_next;                                 // +0x04
};

// the members of a tag or enum: a hash table of symbols plus the declaration-order list
struct SLSymbolList_t;
struct SymBucket {
    unsigned long m_unk;
    Symbol_t* m_sym;                                 // +0x04
    SymBucket* m_next;                               // +0x08
};
struct SLSymbolList_t {
    unsigned long m_unk00;
    SymLink* m_first;                                // +0x04 first member, in declaration order
    unsigned long m_unk08;
    unsigned short m_nBuckets;                       // +0x0c
    unsigned short m_unk0e;
    SymBucket** m_buckets;                           // +0x10
    unsigned int m_count;                            // +0x14
};
class TagSLSymbolBucket_t {
public:
    SLSymbolList_t* MemberList() const;              // 0x10a1c5d0
    unsigned char m_unk[0x28];
    SLSymbolList_t* m_members;                       // +0x28
};

class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: kind (2 data member, 4 tag, ...); 0x20: on the worklist
    unsigned char m_f1;                              // +0x01 bit 0: defined; bit 1: its type record is being built
    unsigned char m_f2;
    unsigned char m_f3;                              // +0x03 bit 4, bit 6
    unsigned long m_unk04;
    Id_t* m_id;                                      // +0x08
    SymLink* m_next;                                 // +0x0c
    unsigned long m_unk10[2];
    Type_t* m_type;                                  // +0x18
    unsigned long m_ord;                             // +0x1c low 24 bits: the order (enum constants)
    unsigned long m_sflags;                          // +0x20 low 3 bits (signed): storage class
    long m_val;                                      // +0x24 enum value / size of a tag / member offset
    unsigned long m_ti;                              // +0x28 type index of the tag's definition
    unsigned long m_unk2c;
    SLSymbolList_t* m_members;                       // +0x30
    void IncrementRefCount();                        // 0x10a?
};

struct s_flist {                                     // a function's parameter list
    int m_n;                                         // +0x00 count
    unsigned long m_ti;                              // +0x04 type index once built
    Type_t* m_args[1];                               // +0x08 (the first is checked against the void type)
};

class Type_t {
public:
    unsigned short m_flags;                          // +0x00 0x100 derived (0x102 pointer to data, 0x103 array, 0x101 function)
                                                     //       0x200 enum, 0x400 tag, 0x800 something with ti 2
    unsigned short m_quals;                          // +0x02 0x7e0: const / volatile bits (<< 5)
    union {
        Type_t* m_base;                              // +0x04 derived: the type derived from
        Symbol_t* m_sym;                             //       tag / enum: its symbol
    };
    s_flist* m_args;                                 // +0x08 function: parameter list
    union {
        Symbol_t* m_typedef;                         // +0x0c the first typedef name (a chain through the types it names)
        Type_t* m_unqual;                            //       a qualified type: the unqualified one
    };
    unsigned long m_ti;                              // +0x10 type index (0: not built yet)
    bool isWchar_t() const;                          // 0x10a1c6a0
    bool isHRESULT() const;                          // 0x10a1c6e0
    bool isSinglePointerToData() const;              // 0x10a1c710
    unsigned long getSizeofAllocation() const;
};
Type_t* __fastcall hash_type(Type_t*);
bool __fastcall TypesAreEqualFullCheck(Type_t const*, Type_t const*);
void __fastcall EnsureSegVarForSegment(Symbol_t*);
extern Type_t* g_voidType;                                                                 // 0x10a8a5c0
extern Id_t* g_idWchar_t;                                                                  // 0x10a8aeb8
extern Id_t* g_idHRESULT;                                                                  // 0x10a8aeb4

// ----- std::list over the lifetime-1 heap
namespace stl {
template<class T, int LIFE> class STLAlloc_t {
public:
    typedef T value_type;
    typedef T* pointer;
    typedef T const* const_pointer;
    typedef T& reference;
    typedef T const& const_reference;
    typedef size_t size_type;
    typedef ptrdiff_t difference_type;
    template<class U> struct rebind { typedef STLAlloc_t<U, LIFE> other; };
    STLAlloc_t() {}
    STLAlloc_t(STLAlloc_t const&) {}
    template<class U> STLAlloc_t(STLAlloc_t<U, LIFE> const&) {}
    pointer address(reference r) const { return &r; }
    const_pointer address(const_reference r) const { return &r; }
    pointer allocate(size_type n, void const* = 0) { return (T*)HeapManager::ActiveHeaps[LIFE].AllocEven((unsigned)(n * sizeof(T))); }
    void deallocate(pointer, size_type) {}
    void construct(pointer p, T const& v) { new ((void*)p) T(v); }
    void destroy(pointer p) { p->~T(); }
    size_type max_size() const { return (size_t)-1 / sizeof(T); }
};
template<class T, class U, int LIFE> bool operator==(STLAlloc_t<T, LIFE> const&, STLAlloc_t<U, LIFE> const&) { return true; }
template<class T, class U, int LIFE> bool operator!=(STLAlloc_t<T, LIFE> const&, STLAlloc_t<U, LIFE> const&) { return false; }
}


// A minimal std::list in the shape of Dinkumware's (the real header is not used: the build's stand-in callers cast
// erase()'s iterator result to a pointer, so the iterator converts to void*). Same names and layout (12 bytes:
// proxy, head node, size) as the instantiation in the original.
namespace std {
template<class _Ty, class _Ax> class list {
public:
    struct _Node {
        _Node* _Next;
        _Node* _Prev;
        _Ty _Myval;
    };
    typedef typename _Ax::template rebind<_Node>::other _Alnod_type;
    typedef size_t size_type;
    typedef _Ty value_type;
    typedef _Ty const& const_reference;
    typedef _Ty& reference;
    template<bool _Secure_validation> class _Iterator {
    public:
        _Iterator() : _Ptr(0) {}
        explicit _Iterator(_Node* p) : _Ptr(p) {}
        operator void*() const { return _Ptr; }
        _Node* _Ptr;
    };
    typedef _Iterator<true> iterator;
    list() : _Myproxy(0), _Myhead(_Buynode()), _Mysize(0) {}
    iterator begin() { return iterator(_Myhead->_Next); }
    size_type size() const { return _Mysize; }
    reference front() { return _Myhead->_Next->_Myval; }
    void push_front(const_reference v) { _Insert(begin(), v); }
    void pop_front() { erase(begin()); }
    void _Insert(iterator _Where, const_reference _Val)
    {
        _Node* p = _Where._Ptr;
        _Node* n = _Buynode(p, p->_Prev, _Val);
        _Incsize(1);
        p->_Prev = n;
        n->_Prev->_Next = n;
    }
    iterator erase(iterator _Where)
    {
        _Node* p = _Where._Ptr;
        _Node* next = p->_Next;
        p->_Prev->_Next = next;
        next->_Prev = p->_Prev;
        _Alnod_type a;
        a.destroy(p);
        a.deallocate(p, 1);
        _Mysize--;
        return iterator(next);
    }
private:
    _Node* _Buynode()
    {
        _Alnod_type a;
        _Node* n = a.allocate(1);
        n->_Next = n;
        n->_Prev = n;
        return n;
    }
    _Node* _Buynode(_Node* _Next, _Node* _Prev, const _Ty& _Val)
    {
        _Alnod_type a;
        _Node* n = a.allocate(1);
        n->_Next = _Next;
        n->_Prev = _Prev;
        n->_Myval = _Val;
        return n;
    }
    void _Incsize(size_type n)
    {
        if (max_size() - _Mysize < n)
            throw length_error("list<T> too long");
        _Mysize += n;
    }
    size_type max_size() const { return (size_t)-1 / sizeof(_Node); }
    void* _Myproxy;
    _Node* _Myhead;
    size_type _Mysize;
};
}

// a CodeView record buffer: a length word, the record, and the used count kept at +0x10000
class CVTypeBuffer_t {
public:
    unsigned short m_cb;                             // +0x00 record length (written when the record is finished)
    unsigned char m_data[0xfffe];                    // +0x02
    unsigned short m_used;                           // +0x10000 bytes used when this buffer was pushed down
};
C1_SIZE(CVTypeBuffer_t, 0x10002);
typedef std::list<CVTypeBuffer_t*, stl::STLAlloc_t<CVTypeBuffer_t*, 1> > CVTypeBufferList;

class CVTypeBufferStack_t {                          // the methods work on the global stack below, not on `this`
public:
    bool PushTypeBuffer(unsigned short cbUsed);      // 0x10a1a2c0
    void PopTypeBuffer();                            // 0x10a1a380
};

// the work list
class WorkListItem;
class WorkListSymbol {                               // vftable 0x10a7e49c; 8 bytes
public:
    WorkListSymbol(Symbol_t* s) : m_sym(s) {}
    virtual Symbol_t* GetSymbol();                   // 0x10a1c650
    Symbol_t* m_sym;                                 // +0x04
};
class WorkList_t {
    LTCG_ROOTS;
public:
    static void __fastcall AddToWorkList(Symbol_t* sym);                                    // 0x10a1c5e0
    static bool __fastcall MightAddToWorkList(Symbol_t* sym);                               // 0x10a1c660
    static bool __fastcall MightAddToWorkList_helper(Symbol_t* sym);                        // another obj
private:
    static bool m_usingWorkList;                     // 0x10a9c8ef
    struct WLNode { WorkListItem* m_item; WLNode* m_next; };
    static WLNode* workListItems;                    // 0x10aa4ac0 the stack_T<WorkListItem*, 0>'s top
};

// the PDB / type server
struct ITPI {                                        // mspdb's TPI (vtable slots by offset)
    virtual void s0(); virtual void s1(); virtual void s2(); virtual void s3(); virtual void s4();
    virtual unsigned long QueryAge();                // slot 5 (+0x14)
    virtual void s6(); virtual void s7(); virtual void s8(); virtual void s9(); virtual void s10();
    virtual void s11(); virtual void s12(); virtual void s13(); virtual void s14(); virtual void s15();
    virtual void s16(); virtual void s17();
    virtual int QueryRecord(void* buf, int cb);      // slot 18 (+0x48)
    virtual void s19();
    virtual void QuerySig(unsigned long* sig);       // slot 20 (+0x50)
};
struct IPDB {                                        // mspdb's PDB (slot 19: +0x4c)
    virtual void s0(); virtual void s1(); virtual void s2(); virtual void s3(); virtual void s4();
    virtual void s5(); virtual void s6(); virtual void s7(); virtual void s8(); virtual void s9();
    virtual void s10(); virtual void s11(); virtual void s12(); virtual void s13(); virtual void s14();
    virtual void s15(); virtual void s16(); virtual void s17(); virtual void s18();
    virtual void QueryPDBName(wchar_t* buf, size_t cch);   // slot 19 (+0x4c)
};
class PDBManager_t {
public:
    IPDB* m_pdb;                                     // +0x00
    unsigned long m_unk04;
    ITPI* m_tpi;                                     // +0x08 (0x10a8cf10)
    bool OpenTypeServer();                           // another obj
    void CloseTypeServer();                          // another obj
    char* QueryPDBName(char* const buf) const;       // 0x10a1c740
    static void PdbError(char* name, int err, unsigned short* msg);
};
extern PDBManager_t TPIMgr;                                                                // 0x10a8cf08
extern "C" int TypesQueryTiForCVRecordEx(ITPI* tpi, void* rec, long* pti);                 // mspdb80
extern bool fSkipPDBOpen;                                                                  // 0x10a8cefd
extern bool PchReuseCVTypes;                                                               // 0x10a8bccf
extern unsigned int CVMaxTypeLen;                                                          // 0x10a8bdc8

struct PchC_s {
    unsigned char m_unk00[0x14];
    bool m_fCV;                                      // +0x14 debug info is being written
    unsigned char m_unk15[0x3e];
    bool m_fTypeServer;                              // +0x53 types go to a type server (PDB)
    char m_pdbName[1];                               // +0x54
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8

// the IL sink (ilsDB) and its buffer
class Buffer {
    LTCG_ROOTS;
public:
    long m_cbSlack;                                  // +0x00
    unsigned char* m_cur;                            // +0x04
    unsigned char* m_end;                            // +0x08
protected:
    int grow(long cb);                               // 0x10a0e300
};
class ILSink : public Buffer {
public:
    void loshwrite(long v);                          // 0x10a1c440
    void chwrite(unsigned char c);                   // 0x10a1c4b0
    void lswrite(unsigned short n, unsigned char* p);   // 0x10a1c4f0
    void lowrite(long v);                            // 0x10a1c570
    // the sink's own inline "room for n bytes" test (ok &= room || grow)
    bool room(long n)
    {
        bool r = ((m_end - m_cur) + m_cbSlack >= n) || grow(n) != 0;
        m_ok &= r;
        return m_ok;
    }
    unsigned char m_unk0c[0x18];
    bool m_ok;                                       // +0x24
    unsigned char m_rest[0x30b];
};
extern ILSink ilsDB;                                                                       // 0x10abb5a0
struct IL_INFO {
    char const* m_ops;
    unsigned long m_u4;
};
extern IL_INFO const Init_info[];                                                          // 0x10a754c0

// CodeView tables
extern signed char sizeof_bt[];                                                            // per base type: its size class
extern unsigned long const g_tiEnumBt[];                                                   // 0x10a7e31c
extern unsigned long const g_tiPtrFlagBt[];                                                // 0x10a7e348
extern unsigned long const g_tiPtrBt[];                                                    // 0x10a7e390
extern unsigned long const g_tiNearBt[];                                                   // 0x10a7e3d8
extern unsigned long const g_tiBt[];                                                       // 0x10a7e420

// the current record and the type index counters
extern bool g_cvIsCpp;                                                                     // the record property bit 0 source
extern unsigned long g_cvAttr;                                                             // 0x10a8bdc4 default property bits for new records
static CVTypeBufferList* s_bufStack;                                                       // 0x10a8bdcc
struct CtxNode { Symbol_t* m_sym; CtxNode* m_next; };
static CtxNode** s_symCtx;                                                                 // 0x10a8bdd0 stack of tags being built
static unsigned long* s_tiArray;                                                           // 0x10a8bdd4 current end of the member / argument TI array
static bool s_cvInit;                                                                      // 0x10a8ca00
static CVTypeBuffer_t* s_cvBase;                                                           // 0x10aa45f4 the current buffer
static unsigned short* s_cvRec;                                                            // 0x10aa45f0 its record (+2)
static unsigned short s_cvUsed;                                                            // 0x10a9c8ec bytes used so far in the current buffer
extern long g_nextTi;                                                                      // 0x10a8af74
extern unsigned long g_pchSig;                                                             // 0x10a8af78
extern unsigned long g_cvBytes;                                                            // 0x10a8af7c bytes of type records written

struct CV_prop_t { unsigned long m_count; };                                               // field count and property bits
struct lfMember;
struct cmdtab;

struct DiagnosticState_t {
    static void BeginDiagnostic();
    static void EndDiagnostic();
};

// The record bytes of a type record are padded with LF_PADn bytes to a multiple of 4.
static __forceinline unsigned short PadRecord(unsigned short cb)
{
    unsigned short pad = (unsigned char)(-(cb + 2)) & 3;
    char* p = (char*)s_cvRec + cb;
    char fill = (char)pad - 0x10;
    for (unsigned short i = pad; i != 0; i--) {
        *p++ = fill;
        fill--;
    }
    return pad;
}

extern unsigned short __fastcall CbInsertUnsigned(char*, unsigned __int64);
extern unsigned short __fastcall CbInsertSigned(char*, __int64);
unsigned short __fastcall CbInsertString(char*, char*);
unsigned short __fastcall CbInsertTagName(char*, Symbol_t*);
unsigned short __fastcall CbInsertSymbol(char*, Symbol_t*);
unsigned short __fastcall CbInsertNumeric(char*, __int64);
unsigned long __fastcall TiForBuf(unsigned short);
unsigned long __fastcall TiForType(Type_t const*);
unsigned long __fastcall TiForIndirType(Type_t const*);
unsigned long __fastcall TiForPrimitiveIndir(Type_t const*);
unsigned long __fastcall TiForPartialPrimitiveBtype(unsigned short);
unsigned long __fastcall TiForPtrType(Type_t const*, unsigned long);
unsigned long __fastcall TiForArrayType(Type_t const*, unsigned long);
unsigned long __fastcall TiForFuncType(Type_t const*, unsigned long);
unsigned long __fastcall TiForFuncArgs(s_flist*);
unsigned long __fastcall TiForConstVolType(Type_t const*);
unsigned long __fastcall TiForPrimitiveType(Type_t const*);
unsigned long __fastcall TiForEnumDecl(Symbol_t*);
unsigned long __fastcall TiForEnumDefn(Symbol_t*);
unsigned long __fastcall TiForEnumFlist(Symbol_t*);
unsigned long __fastcall TiForTagDecl(Symbol_t*);
unsigned long __fastcall TiForTagDefn(Symbol_t*);
unsigned long __fastcall TiForMemberListPass(PASS, Symbol_t*, unsigned int*, CV_prop_t*);
void __fastcall WriteTypeServerRecord();
void __fastcall WriteCVProlog(bool, bool);
void __fastcall CVSetSymContext(Symbol_t*);
void __cdecl WriteTypesToInil(INIT_TYPE, ...);
int __cdecl CmpMoe(Symbol_t**, Symbol_t**);
void __fastcall EmitTypeRecord(unsigned short cbRec);
unsigned short __fastcall PadRecordAt(char* p, unsigned short total);
Symbol_t* __fastcall ResolveSymbolAlias(Symbol_t*);
unsigned short __fastcall CvPdbName(char* dst, char const* name);
unsigned long __fastcall FinishFieldList(unsigned short cb);
unsigned short __fastcall CbInsertDataMember(PASS, Symbol_t*, lfMember*);

// ===================================================================================================== buffers

// @ 0x10a1a2c0
// Start a fresh record buffer on the stack (the previous one keeps cbUsed bytes).
bool CVTypeBufferStack_t::PushTypeBuffer(unsigned short cbUsed)
{
    CVTypeBufferList* l = s_bufStack;
    if (l->size() != 0)
        l->front()->m_used = cbUsed;
    CVTypeBuffer_t* b = (CVTypeBuffer_t*)malloc(0x10002);
    if (b == 0)
        fatal(FATAL_NOMEM);
    b->m_used = 0;
    l->push_front(b);
    if (l->size() != 0) {
        s_cvBase = l->front();
        s_cvUsed = s_cvBase->m_used;
        s_cvRec = (unsigned short*)((char*)s_cvBase + 2);
    }
    return true;
}

// @ 0x10a1a380
void CVTypeBufferStack_t::PopTypeBuffer()
{
    CVTypeBufferList* l = s_bufStack;
    CVTypeBuffer_t* b = l->front();
    if (b != 0)
        free(b);
    if (l->size() != 0)
        l->pop_front();
    if (l->size() != 0) {
        s_cvBase = l->front();
        s_cvUsed = s_cvBase->m_used;
        s_cvRec = (unsigned short*)((char*)s_cvBase + 2);
    }
}

// @ 0x10a1a3f0
// Start the type records: open the type server, size the record limit, make the buffer stack and its first buffer.
void __fastcall CVTSInit(bool fNoProlog, bool)
{
    if (!s_cvInit) {
        s_cvInit = true;
        if (!fSkipPDBOpen && PchC.m_fTypeServer && !TPIMgr.OpenTypeServer())
            return;
        if (CVMaxTypeLen < 0x440)
            CVMaxTypeLen = 0x440;
        else if (CVMaxTypeLen > 0x10000)
            CVMaxTypeLen = 0x10000;
        void* mem = HeapManager::ActiveHeaps[1].AllocEven(0xc);
        s_bufStack = mem ? new (mem) CVTypeBufferList : 0;
        CVTypeBufferStack_t stk;
        if (!stk.PushTypeBuffer(0))
            fatal(FATAL_NOMEM);
        if (PchC.m_fCV)
            WriteCVProlog(fNoProlog, false);
    }
}

// @ 0x10a1a4b0
// regs: second flag on the stack. The CV prolog: the signature record, then the type server record.
void __fastcall WriteCVProlog(bool fNoSig, bool)
{
    if (!fNoSig) {
        WriteTypesToInil((INIT_TYPE)0xc);
        WriteTypesToInil((INIT_TYPE)10);
        unsigned short* p = (unsigned short*)s_cvBase;
        *(unsigned long*)p = 4;
        WriteTypesToInil((INIT_TYPE)3, 4, p);
    }
    if (PchC.m_fTypeServer)
        WriteTypeServerRecord();
}

// @ 0x10a1a4f0
// LF_TYPESERVER2 (0x1515): the type server's signature, age and PDB name.
void __fastcall WriteTypeServerRecord()
{
    if (TPIMgr.m_pdb != 0) {
        unsigned long sig[4];
        TPIMgr.m_tpi->QuerySig(sig);
        unsigned short* rec = s_cvRec;
        rec[0] = 0x1515;
        *(unsigned long*)(rec + 1) = sig[0];
        *(unsigned long*)(rec + 3) = sig[1];
        *(unsigned long*)(rec + 5) = sig[2];
        *(unsigned long*)(rec + 7) = sig[3];
        *(unsigned long*)(rec + 9) = TPIMgr.m_tpi != 0 ? TPIMgr.m_tpi->QueryAge() : 0;
        unsigned short cb = CvPdbName((char*)(rec + 0xb), PchC.m_pdbName) + 0x16;
        unsigned short pad = PadRecord(cb);
        *(unsigned short*)s_cvBase = cb + pad;
        WriteTypesToInil((INIT_TYPE)0xb, s_cvBase);
    }
}

// @ 0x10a1a5e0
void __fastcall CVTSEnd()
{
    if (PchC.m_fCV)
        WriteTypesToInil((INIT_TYPE)7);
    if (PchC.m_fTypeServer)
        TPIMgr.CloseTypeServer();
    CVTypeBufferStack_t stk;
    stk.PopTypeBuffer();
    s_cvRec = 0;
    s_cvBase = 0;
}

// @ 0x10a1a620
// Remember the symbol whose type record is being built (recursion guard).
void __fastcall CVSetSymContext(Symbol_t* sym)
{
    if (s_symCtx == 0)
        s_symCtx = (CtxNode**)HeapManager::ActiveHeaps[1].AllocEven(4);
    CtxNode** top = s_symCtx;
    CtxNode* n = (CtxNode*)HeapManager::ActiveHeaps[3].AllocEven(8);
    n->m_sym = sym;
    n->m_next = *top;
    *top = n;
}

// @ 0x10a1a660
// Finish the record of cb bytes in the current buffer and get its type index (from the next-index counter, or from
// the type server).
unsigned long __fastcall TiForBuf(unsigned short cb)
{
    unsigned short* rec = (unsigned short*)s_cvBase;
    long ti = 0;
    char name[0x30a];
    unsigned short msg[0x402];
    if (PchC.m_fTypeServer && TPIMgr.m_tpi == 0)
        return 0;
    unsigned short total = cb + PadRecord(cb);
    *rec = total;
    if (total >= CVMaxTypeLen - 2)
        fatal_varargs((FatalNumber)0x43);
    if (!PchC.m_fTypeServer) {
        ti = g_nextTi++;
        EmitTypeRecord(total);
    } else if (TypesQueryTiForCVRecordEx(TPIMgr.m_tpi, rec, &ti) == 0) {
        int err = TPIMgr.m_tpi->QueryRecord(msg, 0x400);
        if (err == 8) {
            TPIMgr.QueryPDBName(name);
            warning(1, (WarningNumber)0xa8, name);
            return ti;
        }
        if (err == 0x10) {
            Symbol_t* sym;
            if (s_symCtx == 0 || *s_symCtx == 0 || (sym = (*s_symCtx)->m_sym) == 0) {
                warning(1, (WarningNumber)0x291);
            } else {
                DiagnosticState_t::BeginDiagnostic();
                unsigned char k = sym->m_kind & 0x1f;
                WarningNumber n;
                if (k == 4)
                    n = (WarningNumber)0x290;
                else if (k == 7 || k == 8)
                    n = (WarningNumber)0x292;
                else
                    n = (WarningNumber)0x28f;
                warning(1, n, sym);
                DiagnosticState_t::EndDiagnostic();
            }
        }
        TPIMgr.QueryPDBName(name);
        PDBManager_t::PdbError(name, err, msg);
        return ti;
    }
    memset(s_cvBase, 0, total + 2);
    return ti;
}

// ===================================================================================================== types

// @ 0x10a1a860
unsigned long __fastcall TiForType(Type_t const* t)
{
    if (t->m_typedef != 0)
        t->m_typedef->IncrementRefCount();
    unsigned long ti = t->m_ti;
    if (ti == 0) {
        if (t->m_flags & 0x100)
            return TiForIndirType(t);
        if (t->m_quals & 0x7e0)
            return TiForConstVolType(t);
        ti = TiForPrimitiveType(t);
        ((Type_t*)t)->m_ti = ti;
    }
    return ti;
}

// @ 0x10a1a8c0
// regs: type in eax. Pointers, references, arrays and functions (the record builders take the derived type and the
// type index of the type it is derived from).
unsigned long __fastcall TiForIndirType(Type_t const* t)
{
    unsigned long ti = TiForPrimitiveIndir(t);
    if (ti == 0) {
        unsigned long base = TiForType(t->m_base);
        unsigned int f = t->m_flags;
        if ((f & 0x10f) == 0x103) {
            ti = TiForArrayType(t, base);
            ((Type_t*)t)->m_ti = ti;
            return ti;
        }
        if ((f & 0x103) == 0x101) {
            ti = TiForFuncType(t, base);
            ((Type_t*)t)->m_ti = ti;
            return ti;
        }
        ti = TiForPtrType(t, base);
    }
    ((Type_t*)t)->m_ti = ti;
    return ti;
}

// @ 0x10a1a930
// regs: type in ebx. A pointer to a primitive gets a primitive-pointer index directly (no record).
unsigned long __fastcall TiForPrimitiveIndir(Type_t const* t)
{
    if ((t->m_flags & 0x10f) == 0x102) {
        Type_t* base = t->m_base;
        if ((base->m_flags & 0x100) == 0 && (t->m_quals & 0x1e8) == 0 && (base->m_quals & 0x7e0) == 0) {
            unsigned long ti;
            if (base->isHRESULT()) {
                ti = 8;
            } else {
                ti = TiForPartialPrimitiveBtype(base->m_flags);
                if (ti == 0)
                    return 0;
            }
            if (base->m_typedef != 0)
                base->m_typedef->IncrementRefCount();
            return (t->m_quals & 0x200) | (ti & 0xfffffcff) | 0x400;
        }
    }
    return 0;
}

// @ 0x10a1a9b0
// regs: flags in eax. The primitive type index of a base type (0 if it has none).
unsigned long __fastcall TiForPartialPrimitiveBtype(unsigned short f)
{
    unsigned int v = f;
    if (v & 0x40)
        return 3;
    if ((v & 0x30) == 0)
        return 0;
    if (v & 0x20)
        return g_tiEnumBt[sizeof_bt[v & 0xf]];
    char sz = sizeof_bt[v & 0xf];
    if ((v & 0x1f) != 0x13 && (sz != 1 || (v & 0x6000) != 0)) {
        if (v & 0x4000)
            return g_tiNearBt[sz];
        return g_tiBt[sz];
    }
    if (v & 0x4000)
        return g_tiPtrFlagBt[sz];
    return g_tiPtrBt[sz];
}

// @ 0x10a1aa40
// regs: derived type in eax, base type's TI on the stack. LF_POINTER (0x1002).
unsigned long __fastcall TiForPtrType(Type_t const* t, unsigned long baseTi)
{
    unsigned short* rec = s_cvRec;
    unsigned short cb = 0;
    Type_t const* d = (t->m_flags & 0x100) ? t : 0;
    unsigned short q = d->m_quals;
    if (q & 8) {                                     // pointer to member: make sure the class has its record
        unsigned char* sym = (unsigned char*)d->m_sym;
        if ((q & 0x18) == 0x18) {
            if ((*sym & 0x1f) == 0xe) {
                if ((*(unsigned long*)(sym + 0x1c) & 0xffffff) != 6) {
                    EnsureSegVarForSegment((Symbol_t*)(*(unsigned long*)(sym + 0x1c) & 0xffffff));
                    sym = *(unsigned char**)(sym + 0x2c);
                    TiForType(*(Type_t**)(sym + 0x18));
                }
            } else {
                TiForType(*(Type_t**)(sym + 0x18));
            }
        }
    }
    rec[0] = 0x1002;
    unsigned long attr = g_cvAttr;
    *(unsigned long*)(rec + 3) = attr;
    *(unsigned long*)(rec + 1) = baseTi;
    if ((d->m_flags & 0x10f) == 0x100) {
        *(unsigned long*)(rec + 3) = (attr & 0xffffff3f) | 0x20;
    } else {
        *(unsigned long*)(rec + 3) &= 0xffffff1f;
    }
    if (q & 0x20)
        *(unsigned long*)(rec + 3) |= 0x400;
    if (q & 0x40)
        *(unsigned long*)(rec + 3) |= 0x200;
    if (q & 0x100)
        *(unsigned long*)(rec + 3) |= 0x1000;
    if ((q & 8) == 0) {
        unsigned long a = *(unsigned long*)(rec + 3);
        *(unsigned long*)(rec + 3) = a ^ ((((q & 0x200) != 0) * 2 + 10 ^ a) & 0x1f);
    } else if ((q & 0x18) == 8) {
        *(unsigned long*)(rec + 3) = (*(unsigned long*)(rec + 3) & 0xffffffe8) | 8;
        *(unsigned long*)(rec + 5) = 3;
        *(unsigned char*)(rec + 7) = 0;
        cb = 5;
    } else if ((q & 0x18) == 0x18) {
        *(unsigned long*)(rec + 3) = (*(unsigned long*)(rec + 3) & 0xffffffe4) | 4;
        cb = CbInsertSymbol((char*)(rec + 5), (Symbol_t*)d->m_sym);
    }
    return TiForBuf(cb + 10);
}

// @ 0x10a1ab90
// LF_ARRAY (0x1503): element TI, index type (0x22), size in bytes.
unsigned long __fastcall TiForArrayType(Type_t const* t, unsigned long elemTi)
{
    unsigned short* rec = s_cvRec;
    rec[0] = 0x1503;
    *(unsigned long*)(rec + 1) = elemTi;
    *(unsigned long*)(rec + 3) = 0x22;
    unsigned long size = t->getSizeofAllocation();
    if (size > 0x7fff) {
        unsigned short n = CbInsertUnsigned((char*)(rec + 5), size);
        *((unsigned char*)rec + n + 10) = 0;
        return TiForBuf(n + 0xb);
    }
    rec[5] = (unsigned short)size;
    *(unsigned char*)(rec + 6) = 0;
    return TiForBuf(0xd);
}

// @ 0x10a1ac10
// regs: function type in eax, return type's TI on the stack. LF_PROCEDURE (0x1008).
unsigned long __fastcall TiForFuncType(Type_t const* t, unsigned long retTi)
{
    unsigned long args = TiForFuncArgs(t->m_args);
    unsigned short* rec = s_cvRec;
    rec[0] = 0x1008;
    *(unsigned long*)(rec + 1) = retTi;
    unsigned char cc;
    switch (t->m_quals & 7) {
    case 2: cc = 4; break;
    case 3: cc = 7; break;
    case 4: cc = 0xb; break;
    case 5: cc = 0x16; break;
    default: cc = 0; break;
    }
    *(unsigned char*)(rec + 3) = cc;
    *((unsigned char*)rec + 7) = 0;
    s_flist* a = t->m_args;
    unsigned short n;
    if (a->m_args[0] != g_voidType && !TypesAreEqualFullCheck(a->m_args[0], g_voidType))
        n = (unsigned short)a->m_n;
    else
        n = 0;
    rec[4] = n;
    *(unsigned long*)(rec + 5) = args;
    return TiForBuf(0xe);
}

// @ 0x10a1acc0
// regs: list in ecx. LF_ARGLIST (0x1201): the parameter types.
unsigned long __fastcall TiForFuncArgs(s_flist* a)
{
    unsigned long* saved = s_tiArray;
    unsigned long ti = a->m_ti;
    if (ti == 0) {
        Type_t** p = &a->m_args[0];
        int n;
        if (a->m_args[0] == g_voidType || TypesAreEqualFullCheck(a->m_args[0], g_voidType))
            n = 0;
        else
            n = a->m_n;
        unsigned short* rec = s_cvRec;
        for (int i = n; i != 0; i--) {
            unsigned long t = TiForType(*p);
            *s_tiArray = t;
            s_tiArray++;
            p++;
            rec = s_cvRec;
        }
        if (n * 4 + 6U >= CVMaxTypeLen - 0x402)
            fatal_varargs((FatalNumber)0x43);
        rec[0] = 0x1201;
        *(int*)(rec + 1) = n;
        memcpy(rec + 3, saved, n * 4);
        s_tiArray = saved;
        ti = TiForBuf((unsigned short)(n * 4 + 6));
        a->m_ti = ti;
    }
    return ti;
}

// @ 0x10a1ad90
// regs: type in edi. LF_MODIFIER (0x1001): const / volatile / unaligned of the unqualified type.
unsigned long __fastcall TiForConstVolType(Type_t const* t)
{
    unsigned short* rec = s_cvRec;
    Type_t const* u = t;
    if (t->m_quals & 0x7e0)
        u = hash_type(t->m_unqual);
    unsigned long base = TiForType(u);
    rec[0] = 0x1001;
    rec[3] = (unsigned short)g_cvAttr;
    unsigned int a = (unsigned short)g_cvAttr;
    a = ((((unsigned char)t->m_quals >> 5) ^ (unsigned char)a) & 1) ^ a;
    rec[3] = (unsigned short)a;
    a = ((((unsigned char)t->m_quals >> 5) ^ (unsigned char)a) & 2) ^ a;
    rec[3] = (unsigned short)a;
    *(unsigned long*)(rec + 1) = base;
    rec[3] = ((((unsigned char)t->m_quals >> 5) ^ (unsigned char)a) & 4) ^ (unsigned short)a;
    unsigned long ti = TiForBuf(8);
    ((Type_t*)t)->m_ti = ti;
    return ti;
}

// @ 0x10a1ae50
// regs: type in esi. An unqualified, non-derived type.
unsigned long __fastcall TiForPrimitiveType(Type_t const* t)
{
    unsigned short f = t->m_flags;
    if ((f >> 9) & 1) {
        unsigned long ti = TiForEnumDefn(t->m_sym);
        ((Type_t*)t)->m_ti = ti;
        return ti;
    }
    if ((f >> 10) & 1) {
        unsigned long ti = TiForTagDecl(t->m_sym);
        ((Type_t*)t)->m_ti = ti;
        return ti;
    }
    if ((f >> 11) & 1)
        return 2;
    if (t->isHRESULT())
        return 8;
    if (t->isWchar_t())
        return 0x71;
    return TiForPartialPrimitiveBtype(f);
}

// @ 0x10a1aec0
// regs: symbol in ebx. A forward LF_ENUM (0x1507) for an enum whose body is not (yet) known.
unsigned long __fastcall TiForEnumDecl(Symbol_t* e)
{
    unsigned short* rec = s_cvRec;
    unsigned long ti = e->m_type->m_ti;
    if (ti == 0) {
        CVSetSymContext(e);
        e->m_f1 &= 0xfd;
        rec[0] = 0x1507;
        rec[1] = 0;
        *(unsigned long*)(rec + 3) = 0;
        *(unsigned long*)(rec + 5) = 0;
        rec[2] = (unsigned short)g_cvAttr;
        rec[2] = (unsigned short)g_cvAttr | 0x80;
        unsigned short n = CbInsertTagName((char*)rec + 14, e);
        ti = TiForBuf(n + 0xe);
        e->m_type->m_ti = ti;
        CtxNode** top = s_symCtx;
        if (*top != 0)
            *top = (*top)->m_next;
    }
    return ti;
}

// @ 0x10a1af70
// regs: symbol in eax. LF_ENUM (0x1507) with its field list.
unsigned long __fastcall TiForEnumDefn(Symbol_t* e)
{
    unsigned short* rec = s_cvRec;
    unsigned short attr = (unsigned short)g_cvAttr;
    unsigned long ti = e->m_ti;
    if (ti == 0) {
        if ((e->m_f1 & 1) == 0)
            return TiForEnumDecl(e);
        CVSetSymContext(e);
        e->m_f1 &= 0xfd;
        unsigned long flist = TiForEnumFlist(e);
        unsigned long under = TiForPartialPrimitiveBtype(e->m_type->m_flags);
        rec[0] = 0x1507;
        unsigned short n0 = (unsigned short)e->m_members->m_count;
        *(unsigned long*)(rec + 3) = under;
        *(unsigned long*)(rec + 5) = flist;
        rec[1] = n0;
        rec[2] = attr;
        unsigned short n = CbInsertTagName((char*)rec + 14, e);
        ti = TiForBuf(n + 0xe);
        e->m_ti = ti;
        e->m_type->m_ti = ti;
        CtxNode** top = s_symCtx;
        if (*top != 0)
            *top = (*top)->m_next;
        ti = e->m_ti;
    }
    return ti;
}

// @ 0x10a1b040
// The enumerators of an enum in value order (a lifetime-3 array); the count comes back in n.
Symbol_t** __fastcall SortedEnumFlist(Symbol_t* e, unsigned int& n, lifetime_e life)
{
    SLSymbolList_t* l = e->m_members;
    n = l->m_count;
    if (n == 0)
        return 0;
    Symbol_t** arr = new (life) Symbol_t*[n];
    SymBucket* node = 0;
    unsigned int bucket = 0;
    Symbol_t* cur = 0;
    for (unsigned int k = 0; k < n; k++) {
        if (node == 0) {
            do {
                if (l->m_nBuckets <= bucket)
                    goto have;
                node = l->m_buckets[bucket];
                bucket++;
            } while (node == 0);
        }
        cur = node->m_sym;
        node = node->m_next;
    have:
        arr[k] = cur;
    }
    qsort(arr, n, 4, (int (__cdecl*)(void const*, void const*))CmpMoe);
    return arr;
}

// @ 0x10a1b0f0 (no symbol)
// Finish a field list of cb bytes. A list that spilled over several buffers is chained back to front with LF_INDEX
// (0x1404) records: each earlier buffer ends with a continuation to the TI of the one after it.
unsigned long __fastcall FinishFieldList(unsigned short cb)
{
    unsigned long ti = TiForBuf(cb);
    while (s_bufStack->size() != 1 && s_bufStack->size() >= 1) {
        CVTypeBufferStack_t stk;
        stk.PopTypeBuffer();
        unsigned short* r = (unsigned short*)((char*)s_cvRec + s_cvUsed);
        unsigned short used = s_cvUsed;
        r[0] = 0x1404;
        r[1] = 0;
        *(unsigned long*)(r + 2) = ti;
        ti = TiForBuf(used + 8);
    }
    return ti;
}

// @ 0x10a1b1b0
// LF_FIELDLIST (0x1203) of LF_ENUMERATE (0x1502) members, in value order; a new buffer is started when the record
// would outgrow CVMaxTypeLen.
unsigned long __fastcall TiForEnumFlist(Symbol_t* e)
{
    unsigned int n;
    Symbol_t** arr = SortedEnumFlist(e, n, LIFE_3);
    *s_cvRec = 0x1203;
    unsigned int cur = 0;
    unsigned int i = 0;
    if (n != 0) {
        do {
            Symbol_t* m = arr[i];
            m->m_f1 &= 0xfd;
            unsigned short* r = (unsigned short*)((char*)s_cvRec + cur + 2);
            r[0] = 0x1502;
            r[1] = (unsigned short)g_cvAttr | 3;
            unsigned short nv = CbInsertNumeric((char*)(r + 2), (__int64)m->m_val);
            unsigned short nm = CbInsertString((char*)r + nv + 4, m->m_id->m_text);
            unsigned int total = nm + nv + 4 + cur;
            unsigned short sz = (unsigned short)total;
            unsigned short pad = (unsigned char)(-(int)total) & 3;
            char* p = (char*)s_cvRec + sz + 2;
            char fill = (char)pad - 0x10;
            for (unsigned short k = pad; k != 0; k--) {
                *p++ = fill;
                fill--;
            }
            sz += pad;
            if ((unsigned int)sz + 2 < CVMaxTypeLen - 0x402) {
                cur = sz;
            } else {
                CVTypeBufferStack_t stk;
                if (!stk.PushTypeBuffer((unsigned short)(cur + 2)))
                    fatal_varargs(FATAL_NOMEM);
                i--;                                 // this enumerator goes into the new buffer
                *s_cvRec = 0x1203;
                cur = 0;
            }
            i++;
        } while (i < n);
    }
    return FinishFieldList((unsigned short)cur + 2);
}

// @ 0x10a1b3c0
int __cdecl CmpMoe(Symbol_t** a, Symbol_t** b)
{
    return (int)((*a)->m_ord & 0xffffff) - (int)((*b)->m_ord & 0xffffff);
}

// @ 0x10a1b3e0
// A forward declaration record of a struct / class (0x1505) or union (0x1506); an enum is defined instead.
unsigned long __fastcall TiForTagDecl(Symbol_t* s)
{
    unsigned short* rec = s_cvRec;
    unsigned short tf = s->m_type->m_flags;
    unsigned long ti = s->m_type->m_ti;
    if (ti == 0) {
        if ((s->m_id->m_flags >> 22) & 1) {          // an unnamed tag has no forward declaration: define it
            ti = TiForTagDefn(s);
            s->m_type->m_ti = ti;
            return ti;
        }
        CVSetSymContext(s);
        if (WorkList_t::MightAddToWorkList(s))
            WorkList_t::AddToWorkList(s);
        s->IncrementRefCount();
        rec[1] = 0;
        unsigned short cb;
        if (tf == 0x402) {
            rec[0] = 0x1505;
            rec[2] = (unsigned short)g_cvAttr | 0x80;
            *(unsigned long*)(rec + 3) = 0;
            *(unsigned long*)(rec + 7) = 0;
            *(unsigned long*)(rec + 5) = 0;
            rec[9] = 0;
            cb = CbInsertTagName((char*)rec + 0x14, s) + 0x14;
        } else if (tf == 0x403) {
            rec[0] = 0x1506;
            rec[2] = (unsigned short)g_cvAttr | 0x80;
            *(unsigned long*)(rec + 3) = 0;
            rec[5] = 0;
            cb = CbInsertTagName((char*)rec + 0xc, s) + 0xc;
        } else {
            if (*s_symCtx != 0)
                *s_symCtx = (*s_symCtx)->m_next;
            return TiForEnumDefn(s);
        }
        ti = TiForBuf(cb);
        s->m_type->m_ti = ti;
        if (*s_symCtx != 0)
            *s_symCtx = (*s_symCtx)->m_next;
    }
    return ti;
}

// @ 0x10a1b560
// regs: symbol in esi. The full record of a struct / class (0x1505) or union (0x1506): the members' field list
// (two passes: the member types first, then the list), the size and the name.
unsigned long __fastcall TiForTagDefn(Symbol_t* s)
{
    Type_t* t = s->m_type;
    Type_t* base = t;
    while (base->m_flags & 0x100)
        base = base->m_base;
    unsigned short tf = base->m_flags;
    unsigned long ti = s->m_ti;
    if (ti == 0) {
        if (tf & 0x200)
            return TiForEnumDefn(s);
        if (t->m_ti == 0 && ((s->m_id->m_flags >> 22) & 1) == 0)
            TiForTagDecl(s);
        unsigned short* rec = s_cvRec;
        unsigned short attr = (unsigned short)g_cvAttr;
        if ((s->m_f1 & 1) == 0)
            return 0;
        CV_prop_t prop;
        prop.m_count = 0;
        CVSetSymContext(s);
        if (WorkList_t::MightAddToWorkList(s))
            WorkList_t::AddToWorkList(s);
        s->m_f1 &= 0xfd;
        unsigned long* saved = s_tiArray;
        TiForMemberListPass(PASS_NONE, s, (unsigned int*)1, &prop);
        s_tiArray = saved;
        unsigned long flist = TiForMemberListPass(PASS_NONE, s, (unsigned int*)2, &prop);
        rec[1] = (unsigned short)prop.m_count;
        unsigned short cb;
        if (tf == 0x402) {
            s_tiArray = saved;
            *(unsigned long*)(rec + 3) = flist;
            rec[0] = 0x1505;
            rec[2] = attr;
            *(unsigned long*)(rec + 7) = 0;
            *(unsigned long*)(rec + 5) = 0;
            unsigned long size = s->m_val;
            unsigned short n;
            if (size < 0x8000) {
                rec[9] = (unsigned short)size;
                n = 2;
            } else {
                n = CbInsertUnsigned((char*)(rec + 9), size);
            }
            cb = n + CbInsertTagName((char*)rec + 0x12 + n, s) + 0x12;
        } else {
            s_tiArray = saved;
            rec[2] = attr;
            *(unsigned long*)(rec + 3) = flist;
            rec[0] = 0x1506;
            rec[2] = ((((unsigned char)g_cvIsCpp) ^ (unsigned char)attr) & 1) ^ attr;
            unsigned long size = s->m_val;
            unsigned short n;
            if (size < 0x8000) {
                rec[5] = (unsigned short)size;
                n = 2;
            } else {
                n = CbInsertUnsigned((char*)(rec + 5), size);
            }
            cb = n + CbInsertTagName((char*)rec + 10 + n, s) + 10;
        }
        ti = TiForBuf(cb);
        s->m_ti = ti;
        if ((s->m_id->m_flags >> 22) & 1)
            s->m_type->m_ti = ti;
        if (*s_symCtx != 0)
            *s_symCtx = (*s_symCtx)->m_next;
        ti = s->m_ti;
    }
    return ti;
}

// @ 0x10a1b780
// One pass over a tag's members. Pass 1 builds the types of the members and base classes (and the TI array);
// pass 2 writes the LF_FIELDLIST (0x1203) of LF_MEMBER records, returning its TI. prop counts the real members.
// The pass number arrives in the third parameter, cast to a pointer.
unsigned long __fastcall TiForMemberListPass(PASS, Symbol_t* s, unsigned int* passNo, CV_prop_t* prop)
{
    unsigned int pass = (unsigned int)passNo;
    unsigned short* rec = s_cvRec;
    unsigned short cur = 0;
    unsigned short committed = 0;
    prop->m_count = 0;
    if (pass == 2)
        *rec = 0x1203;
    SymLink* link = s->m_members ? s->m_members->m_first : 0;
    while (link != 0) {
        Symbol_t* m = (Symbol_t*)((char*)link - 8);
        unsigned char kind = m->m_kind & 0x1f;
        bool emit = false;
        if (kind == 4 && ((m->m_id->m_flags >> 22) & 1)) {      // an unnamed tag: only an enum is a member
            Type_t* ty = m->m_type;
            while (ty->m_flags & 0x100)
                ty = ty->m_base;
            if (ty->m_flags & 0x200)
                emit = true;
        }
        if (!emit && ((m->m_id->m_flags >> 22) & 1) == 0 && m->m_id != g_idAbstract &&
            (kind == 0 || kind > 0xe || kind == 5 || m->m_type != 0))
            emit = true;
        if (emit) {
            unsigned short total, pad;
            for (;;) {
                unsigned short n = CbInsertDataMember((PASS)(unsigned long)m, (Symbol_t*)((char*)rec + cur + 2),
                                                      (lfMember*)pass);
                total = n + cur;
                if (pass == 2)
                    pad = PadRecordAt((char*)rec + total + 2, total);
                else
                    pad = 0;
                total = (unsigned short)(total + pad);
                if ((unsigned int)total + 2 < CVMaxTypeLen - 0x402)
                    break;
                CVTypeBufferStack_t stk;
                if (!stk.PushTypeBuffer(committed + 2))
                    fatal_varargs(FATAL_NOMEM);
                rec = s_cvRec;
                committed = 0;
                cur = 0;
                *rec = 0x1203;
            }
            cur = total;
            committed = total;
            unsigned char k2 = m->m_kind & 0x1f;
            if (k2 != 0x15 && k2 != 8)
                prop->m_count++;
        }
        link = link->m_next;
    }
    if (pass != 2)
        return 0;
    return FinishFieldList(committed + 2);
}

// @ 0x10a1b950
// regs: dst in eax, member in ecx, pass on the stack (the PDB's names for the parameter types are not the roles).
// Pass 1: build the member's type (and a base class's own record). Pass 2: an LF_MEMBER (0x150d) at dst; returns its
// size.
unsigned short __fastcall CbInsertDataMember(PASS memberAsPass, Symbol_t* dstAsSym, lfMember* passAsPtr)
{
    Symbol_t* mem = (Symbol_t*)(unsigned long)memberAsPass;
    unsigned short* dst = (unsigned short*)dstAsSym;
    unsigned int pass = (unsigned int)passAsPtr;
    unsigned short* rec = s_cvRec;
    if (pass == 1) {
        if ((mem->m_kind & 0x1f) == 2) {
            unsigned long ti = TiForType(mem->m_type);
            rec[0] = 0x1205;
            *(unsigned char*)(rec + 3) = *((unsigned char*)mem + 0x29);
            *((unsigned char*)rec + 7) = *((unsigned char*)mem + 0x28);
            *(unsigned long*)(rec + 1) = ti;
            *s_tiArray = TiForBuf(8);
            s_tiArray++;
            return 0;
        }
        TiForType(mem->m_type);
        return 0;
    }
    dst[0] = 0x150d;
    dst[1] = (unsigned short)g_cvAttr | 3;
    unsigned long ti;
    if ((mem->m_kind & 0x1f) == 2) {
        ti = *s_tiArray;
        s_tiArray++;
    } else {
        ti = mem->m_type->m_ti;
    }
    *(unsigned long*)(dst + 2) = ti;
    unsigned short n = CbInsertNumeric((char*)(dst + 4), (__int64)mem->m_val);
    return n + 8 + CbInsertString((char*)dst + n + 8, mem->m_id->m_text);
}

// @ 0x10a1ba80
// regs: dst in edi, tag in eax. The tag's name (zero length if it has no room left).
unsigned short __fastcall CbInsertTagName(char* dst, Symbol_t* tag)
{
    return CbInsertString(dst, tag->m_id->m_text);
}

// @ 0x10a1bae0
unsigned short __fastcall CbInsertNumeric(char* dst, __int64 v)
{
    if (v < 0)
        return CbInsertSigned(dst, v);
    if ((unsigned __int64)v < 0x8000) {
        *(short*)dst = (short)v;
        return 2;
    }
    return CbInsertUnsigned(dst, (unsigned __int64)v);
}

// @ 0x10a1bb40
// regs: dst in esi. A negative number: the smallest of LF_CHAR (0x8000), LF_SHORT (0x8001), LF_LONG (0x8003) or
// LF_QUADWORD (0x8009).
unsigned short __fastcall CbInsertSigned(char* dst, __int64 v)
{
    if (v + 0x80 >= 0 && (unsigned __int64)(v + 0x80) < 0x100) {
        *(unsigned short*)dst = 0x8000;
        dst[2] = (char)v;
        return 3;
    }
    if ((unsigned __int64)(v + 0x8000) < 0x10000) {
        *(unsigned short*)dst = 0x8001;
        *(short*)(dst + 2) = (short)v;
        return 4;
    }
    if (v < 0x80000000LL && v > -0x100000001LL && ((unsigned __int64)v < 0x8000000000000000ULL || (unsigned int)v > 0x7fffffff)) {
        *(unsigned short*)dst = 0x8003;
        *(int*)(dst + 2) = (int)v;
        return 6;
    }
    *(int*)(dst + 6) = (int)(v >> 32);
    *(unsigned short*)dst = 0x8009;
    *(int*)(dst + 2) = (int)v;
    return 10;
}

// @ 0x10a1bbe0
// regs: value in eax:edx. LF_USHORT (0x8002), LF_ULONG (0x8004) or LF_UQUADWORD (0x800a).
unsigned short __fastcall CbInsertUnsigned(char* dst, unsigned __int64 v)
{
    unsigned int lo = (unsigned int)v;
    unsigned int hi = (unsigned int)(v >> 32);
    if (hi != 0) {
        *(unsigned int*)(dst + 6) = hi;
        dst[0] = 10;
        dst[1] = (char)0x80;
        *(unsigned int*)(dst + 2) = lo;
        return 10;
    }
    if (lo > 0xffff) {
        dst[0] = 4;
        dst[1] = (char)0x80;
        *(unsigned int*)(dst + 2) = lo;
        return 6;
    }
    *(unsigned short*)(dst + 2) = (unsigned short)lo;
    dst[0] = 2;
    dst[1] = (char)0x80;
    return 4;
}

// @ 0x10a1bc40
// regs: src in ebx, dst in edi. Copy a name into the record as long as the buffer has room (CVMaxTypeLen - 0x403);
// returns the bytes written including the terminator, or 0 when there was no room.
unsigned short __fastcall CbInsertString(char* dst, char* src)
{
    int room = (int)((char*)s_cvBase - dst) - 0x403 + (int)CVMaxTypeLen;
    if (room < 1)
        return 0;
    unsigned int n = (unsigned int)strlen(src);
    if (n >= (unsigned int)room)
        n = (unsigned int)room;
    memcpy(dst, src, n & 0xffff);
    dst[n & 0xffff] = 0;
    return (unsigned short)n + 1;
}

// @ 0x10a1bc90
// regs: dst in esi, symbol in eax. The symbol-reference part of an LF_POINTER to member: a data symbol (S_PROCREF-like
// 0x110b with the symbol's TI and name) or a code one (0x110c / 0x110d with the type's TI).
unsigned short __fastcall CbInsertSymbol(char* dstc, Symbol_t* sym)
{
    unsigned short* dst = (unsigned short*)dstc;
    int cls = ((int)sym->m_sflags << 29) >> 29;
    if (cls != -4 && cls != -3) {
        dst[4] = 0;
        dst[5] = 0;
        dst[6] = 0;
        dst[1] = (cls != 3) + 0x110c;
        Type_t* ty = sym->m_type;
        unsigned long ti = ty->m_ti;
        *(unsigned long*)(dst + 2) = ti;
        unsigned short n = CbInsertString((char*)ty, (char*)ti);
        dst[0] = n + 0xe;
        return n + 0xe;
    }
    dst[1] = 0x110b;
    dst[2] = 0;
    dst[3] = 0;
    *(unsigned long*)(dst + 4) = sym->m_type->m_ti;
    unsigned short n = CbInsertString((char*)(dst + 6), sym->m_id->m_text);
    if ((int)((char*)s_cvBase - (char*)(dst + 6)) - 0x403 + (int)CVMaxTypeLen < 1) {
        dst[0] = 0xc;
        return 0xc;
    }
    dst[0] = n + 0xc;
    return n + 0xc;
}

// @ 0x10a1bd70
// regs: symbol in eax.
unsigned long __fastcall CVAssignTagTi(Symbol_t* s)
{
    TiForTagDefn(s);
    return TiForTagDecl(s);
}

// @ 0x10a1bd90
// regs: name in ebx. Start the type records of a /Yu compile: LF_PRECOMP (0x1509) naming the PCH, unless the PDB holds
// the types.
void __fastcall CVEmitUsePch(char* pchName)
{
    if (PchC.m_fTypeServer) {
        CVTSInit(false, false);
        return;
    }
    g_cvBytes = 0;
    CVTSInit(false, false);
    unsigned short* b = (unsigned short*)s_cvBase;
    b[1] = 0x1509;
    *(unsigned long*)(b + 2) = 0x1000;
    g_nextTi--;
    *(long*)(b + 4) = g_nextTi - 0x1000;
    *(unsigned long*)(b + 6) = g_pchSig;
    unsigned short n = CvPdbName((char*)(b + 8), pchName);
    EmitTypeRecord(n + 0xe);
}

// @ 0x10a1be00
// The end of a PCH's types: LF_ENDPRECOMP (0x0014) with the signature.
void __fastcall CVEmitEndPch()
{
    unsigned short* b = (unsigned short*)s_cvBase;
    PchReuseCVTypes = false;
    if (!PchC.m_fTypeServer) {
        b[1] = 0x14;
        *(unsigned long*)(b + 2) = g_pchSig;
        *b = 6;
        WriteTypesToInil((INIT_TYPE)0xb, b);
        g_cvBytes += 8;
        g_nextTi++;
    }
}

// @ 0x10a1be50 (no symbol)
// regs: cb in eax. Pad the record in the buffer to a multiple of 4, set its length word, write it to the IL.
void __fastcall EmitTypeRecord(unsigned short cb)
{
    unsigned short* b = (unsigned short*)s_cvBase;
    unsigned int pad = (unsigned int)(-(int)cb - 2) & 3;
    char* p = (char*)s_cvBase + cb + 2;
    char fill = (char)pad - 0x10;
    for (unsigned int i = pad; i != 0; i--) {
        *p++ = fill;
        fill--;
    }
    *b = (unsigned short)(cb + pad);
    WriteTypesToInil((INIT_TYPE)0xb, b);
    g_cvBytes += 2 + cb + pad;
}

// @ 0x10a1beb0 (no symbol)
// regs: name in ebx. Convert a (UTF-8) name through UTF-16 into the record at dst; returns its size.
unsigned short __fastcall CvPdbName(char* dst, char const* name)
{
    unsigned short* w = UTF8ToW(name, LIFE_3);
    return (unsigned short)UnicodeToUTF8Cch(w, (int)wcslen((wchar_t const*)w) + 1, dst, (int)CVMaxTypeLen - 0x402);
}

// @ 0x10a1bf20
// Write one record to the IL: Init_info[type] is a string of operand codes, the operands follow in the variable
// arguments. b: counted string (pointer to length word + bytes); l: length + pointer; f, g, m/t, r, z: a byte
// (0, 0, the record type, 1, an argument); o: the file offset; s: a symbol's index; x: nothing.
void __cdecl WriteTypesToInil(INIT_TYPE type, ...)
{
    char const* ops = Init_info[type].m_ops;
    if (ops == 0 || *ops == 0)
        return;
    va_list ap;
    va_start(ap, type);
    for (; *ops != 0; ops++) {
        switch (*ops) {
        case 'b': {
            unsigned char* p = va_arg(ap, unsigned char*);
            ilsDB.lswrite(*(unsigned short*)p, p + 2);
            continue;
        }
        case 'l': {
            unsigned short n = (unsigned short)va_arg(ap, int);
            unsigned char* p = va_arg(ap, unsigned char*);
            ilsDB.lswrite(n, p);
            continue;
        }
        case 'f':
            if (ilsDB.room(6))
                *ilsDB.m_cur++ = 0;
            continue;
        case 'g':
            if (ilsDB.room(2))
                *ilsDB.m_cur++ = 0;
            continue;
        case 'm':
        case 't':
            if (ilsDB.room(2))
                *ilsDB.m_cur++ = (unsigned char)type;
            continue;
        case 'o':
            ilsDB.lowrite((long)g_cvBytes);
            continue;
        case 'r':
            if (ilsDB.room(6))
                *ilsDB.m_cur++ = 1;
            continue;
        case 's': {
            Symbol_t* sym = va_arg(ap, Symbol_t*);
            if (((unsigned char*)sym)[3] & 0x40) {
                if ((sym->m_kind & 0x1f) == 0xa && (((unsigned char*)sym)[3] & 0x10) == 0)
                    sym = ResolveSymbolAlias(sym);
                else
                    sym = 0;
            }
            ilsDB.loshwrite(sym->m_ord & 0xffffff);
            continue;
        }
        case 'x':
            continue;
        case 'z': {
            unsigned char c = (unsigned char)va_arg(ap, int);
            if (ilsDB.room(2))
                *ilsDB.m_cur++ = c;
            continue;
        }
        }
    }
    va_end(ap);
}

// @ 0x10a1c1c0
// std::list<CVTypeBuffer_t*>::_Buynode() and the three-argument form are instantiated by the list above.
// (The head-node constructor: next and prev point at the node itself.)

// @ 0x10a1c240
// (see above: _Buynode(Next, Prev, Val))

// @ 0x10a1c2e0
// std::length_error::~length_error = std::logic_error::~logic_error = std::out_of_range::~out_of_range (ICF)
// @ 0x10a1c2e0
// @ 0x10a1c2e0
// @ 0x10a1c300
// std::logic_error::what
// @ 0x10a1c310
// std::length_error::_Doraise
// @ 0x10a1c360
// std::length_error::length_error(length_error const&)
// @ 0x10a1c390
// std::logic_error::logic_error(logic_error const&)
// @ 0x10a1c3c0
// std::length_error / logic_error / out_of_range vector and scalar deleting destructors (ICF, six aliases)
// @ 0x10a1c3c0
// @ 0x10a1c3c0
// @ 0x10a1c3c0
// @ 0x10a1c3c0
// @ 0x10a1c3c0
// @ 0x10a1c400
// std::logic_error::_Doraise
//   All of these are the Dinkumware <stdexcept> inlines; they are emitted from the header when the list's
//   _Incsize throws length_error. Nothing is written by hand here.

// @ 0x10a1c440
// regs: this in eax, value in ecx. A 15-bit value as a short, a larger one in the 4-byte form with bit 15 set.
void ILSink::loshwrite(long v)
{
    if (room(5)) {
        if (v < 0x8000) {
            *(short*)m_cur = (short)v;
            m_cur += 2;
            return;
        }
        *(unsigned long*)m_cur = (((unsigned long)v & 0xffffc000 | 0x4000) * 2) | ((unsigned long)v & 0x7fff);
        m_cur += 4;
    }
}

// @ 0x10a1c4b0
// regs: this in eax.
void ILSink::chwrite(unsigned char c)
{
    if (room(2)) {
        *m_cur = c;
        m_cur++;
    }
}

// @ 0x10a1c4f0
// regs: this in eax. A counted string: length in 1 byte, or 0x80 and 2 bytes when it is 128 or more.
void ILSink::lswrite(unsigned short n, unsigned char* p)
{
    if (room(n + 4)) {
        if ((n & 0xff80) == 0) {
            *m_cur = (unsigned char)n;
            m_cur++;
        } else {
            *m_cur = 0x80;
            m_cur++;
            *(unsigned short*)m_cur = n;
            m_cur += 2;
        }
        memcpy(m_cur, p, n);
        m_cur += n;
    }
}

// @ 0x10a1c570
// regs: this in eax, value in ebx. A value of 0..127 in 1 byte, else 0x80 and 4 bytes.
void ILSink::lowrite(long v)
{
    if (room(6)) {
        if (((unsigned long)v & 0xffffff80) == 0) {
            *m_cur = (unsigned char)v;
            m_cur++;
            return;
        }
        *m_cur = 0x80;
        m_cur++;
        *(long*)m_cur = v;
        m_cur += 4;
    }
}

// @ 0x10a1c5d0
SLSymbolList_t* TagSLSymbolBucket_t::MemberList() const
{
    return m_members;
}

// @ 0x10a1c5e0
// Put a symbol on the work list (once): a WorkListSymbol item, flagged on the symbol, pushed on the item stack.
void __fastcall WorkList_t::AddToWorkList(Symbol_t* sym)
{
    WorkListSymbol* item = (WorkListSymbol*)HeapManager::ActiveHeaps[1].AllocEven(8);
    if (item != 0)
        new (item) WorkListSymbol(sym);
    if (m_usingWorkList && (item->m_sym->m_kind & 0x20) == 0) {
        if (MightAddToWorkList_helper(sym)) {
            item->m_sym->m_kind |= 0x20;
            item->m_sym->m_f1 &= 0xfd;
            WLNode* n = (WLNode*)HeapManager::ActiveHeaps[0].AllocEven(8);
            n->m_item = (WorkListItem*)item;
            n->m_next = workListItems;
            workListItems = n;
        }
    }
}

// @ 0x10a1c650
Symbol_t* WorkListSymbol::GetSymbol()
{
    return m_sym;
}

// @ 0x10a1c660
// regs: symbol in eax.
bool __fastcall WorkList_t::MightAddToWorkList(Symbol_t* sym)
{
    if (m_usingWorkList && (sym->m_kind & 0x20) == 0)
        return MightAddToWorkList_helper(sym);
    return false;
}

// @ 0x10a1c680
bool __fastcall IsUnnamedTag(Symbol_t* s)
{
    return ((s->m_id->m_flags >> 22) & 1) != 0;
}

// @ 0x10a1c6a0
// regs: this in eax. wchar_t is a base type of kind 0x15 or a typedef named wchar_t.
bool Type_t::isWchar_t() const
{
    if ((m_flags & 0x1f) != 0x15) {
        Symbol_t* td = m_typedef;
        for (;;) {
            if (td == 0)
                return false;
            if (td->m_id == g_idWchar_t)
                break;
            td = td->m_type->m_typedef;
        }
    }
    return true;
}

// @ 0x10a1c6e0
// regs: this in eax. HRESULT: a long (kind 0x14) with a typedef named HRESULT.
bool Type_t::isHRESULT() const
{
    if (m_flags == 0x14) {
        for (Symbol_t* td = m_typedef; td != 0; td = td->m_type->m_typedef) {
            if (td->m_id == g_idHRESULT)
                return true;
        }
    }
    return false;
}

// @ 0x10a1c710
bool Type_t::isSinglePointerToData() const
{
    return (m_flags & 0x10f) == 0x102 && (m_base->m_flags & 0x100) == 0;
}

// @ 0x10a1c740
// regs: this in esi. The PDB's name (UTF-16) converted to UTF-8 into buf.
char* PDBManager_t::QueryPDBName(char* const buf) const
{
    wchar_t w[0x104];
    m_pdb->QueryPDBName(w, 0x104);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, 0x30a, 0, 0);
    return buf;
}

// @ 0x10a6e010
// @ 0x10a6e030
// The two static rows here are the compiler's __ehhandler stubs for the _Buynode overloads (mov eax, xdata; jmp
// ___CxxFrameHandler3); they come with the list instantiation.
