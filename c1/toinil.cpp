// toinil.obj: the initializer half of the tree-to-IL conversion: initializer data records written into the IL stream
// (data_records: a table-driven writer over Init_info), string literal symbols (InitString / init_string_tree), the
// pending "init once the current record is done" list, the PCH offset list, and ILSink's float / bigint writers.
// c1.dll 0x10a3d800-0x10a3eb4d, 23 functions (+ 8 ICF'd FindBucket instances). Status: src/c1/toinil.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
#include "c1.h"

#define C1_FILE "toinil.c"

/* local declarations: to merge into the shared headers */

enum WarningNumber { WARNING_NONE = 0 };
struct s_realt { unsigned long m_w[3]; };
bool __cdecl warning(int, WarningNumber, ...);                                             // 0x10a50aa0
extern "C" int __cdecl __FMs_rt(void);                                                     // 0x10a62ff0
extern "C" void __cdecl __FMrt_r4(void);                                                   // 0x10a62d10
s_realt __fastcall IntToReal(__int64* v, int kind, int fNegative);                         // 0x10a1d7c0
enum e_token_t { TOK_NONE = 0 };
#define FATAL_SEGMENTS ((FatalNumber)0x37)

class Symbol_t;
class Type_t;
class ComPlusMetaData_t;
struct s_tree;
struct Id_t {
    unsigned long m_unk0;
    char* m_name;                                    // +0x04
};
struct s_string;
struct OmpPrivatizedSyms_t { struct Value; };

class Type_t {                                       // 0x14 bytes, hash-consed
public:
    unsigned short m_flags;                          // +0x00
    unsigned short m_quals;                          // +0x02
    Type_t const* m_sub;                             // +0x04
    unsigned long m_info;                            // +0x08 tag symbol for classes (+0x2e of it: bit 12 = packed)
    unsigned long m_x0c;
    unsigned long m_x10;
    bool isUnsigned() const;                         // 0x10a1d780
    bool isPack() const;                             // 0x10a3cb30
    bool isPointer() const;                          // 0x10a24650
    bool isAnyReference() const;                     // 0x10a2df50
    bool isPTM() const;                              // 0x10a2df90
    unsigned long getSizeofAllocation() const;       // 0x10a31ac0
    Type_t const* getMostBasicType() const;          // 0x10a05e80
    Type_t const* getFirstNonArrayType() const;      // 0x10a05e40
};
C1_SIZE(Type_t, 0x14);

struct s_tree {                                      // an expression node, 0x18 bytes
    unsigned short m_op;                             // +0x00
    unsigned short m_w2;
    unsigned char m_f4;
    unsigned char m_f5;
    unsigned char m_kind;                            // +0x06 low 3 bits: 2 operator, 3 constant, 4 symbol, 5 string
    unsigned char m_pad7;
    Type_t const* m_type;                            // +0x08
    s_tree* m_last;                                  // +0x0c
    union {
        struct { unsigned long m_lo; unsigned long m_hi; };         // +0x10 an integer constant
        struct { s_tree* m_left; s_tree* m_right; };                // +0x10, +0x14 operands
        struct { unsigned char* m_chars; unsigned short m_cb; unsigned char m_cbPad; unsigned char m_wide; };   // string
        void* m_ref;                                                // +0x10 the value of a real: pointer to an s_realt
    };
    bool TypeIsPointer() const;                      // 0x10a245d0
};
C1_SIZE(s_tree, 0x18);
#define TK_MASK 7
#define TK_OP 2
#define TK_CONST 3
#define TK_SYM 4
#define TK_STRING 5

struct s_symbolic_value {                            // what a symbolic address names (is_symbolic's out parameter)
    long m_x0;                                       // +0x00 constant byte offset
    Symbol_t* m_sym;                                 // +0x04 the symbol (0 for none)
};

class Symbol_t {                                     // variable size (sizeSymAlloc[kind])
public:
    unsigned char m_kind : 5;                        // +0x00
    unsigned char m_bits0 : 3;
    unsigned char m_b1;                              // +0x01 0x01 / 0x80 set on string symbols
    unsigned char m_b2;                              // +0x02 0x02: block scope
    unsigned char m_b3;                              // +0x03 0x08 / 0x10 / 0x40
    unsigned char m_b4;                              // +0x04 0x04 / 0x40
    unsigned char m_pad5[3];
    Id_t* m_id;                                      // +0x08 (the name for comdat strings)
    unsigned long m_x0c;
    unsigned long m_x10;
    unsigned long m_x14;
    Type_t const* m_type;                            // +0x18
    unsigned int m_key : 24;                         // +0x1c key for the side tables
    unsigned int m_keyHi : 8;
    unsigned long m_flags20;                         // +0x20 low 3 bits storage class; 0x40, 0x100; bit 22: segment index
    unsigned long m_x24, m_x28, m_x2c;
    unsigned long m_flags30;                         // +0x30 [I]
    void isAddressed(bool);                          // 0x10a2ae10 (in eax)
    void IncrementRefCount();                        // 0x10a352d0
};

class SymTable_t {                                   // a scope's table: vtable slots
public:
    struct FoundSymbol_t { Symbol_t* m_sym; };
    virtual void v0() = 0;
    virtual void Add(Symbol_t*) = 0;                 // +0x04
    virtual FoundSymbol_t* Find(Id_t*) = 0;          // +0x08
};
class SymbolTableManager_t {
public:
    SymTable_t* m_scope;                             // +0x00
    Symbol_t* GetSegment(Id_t* id) const;            // 0x10a56f90
};
struct SegHolder {                                   // reached through PchS +0x3c / +0x48
    unsigned char m_unk[8];
    Symbol_t* m_seg;                                 // +0x08
};
struct PchS_s {
    unsigned char m_unk00[0x10];
    void* m_unk10;                                   // +0x10 (0x10a8a500 is PchOffsets below)
    unsigned char m_unk14[0x28];
    SegHolder** m_ppDataSeg;                         // +0x3c 0x10a8a52c
    unsigned char m_unk40[8];
    SegHolder** m_ppCodeSeg;                         // +0x48 0x10a8a538
    unsigned char m_unk4c[0xf0 - 0x4c];
    SymbolTableManager_t* m_curSymTab;               // +0xf0 0x10a8a5e0
};
extern PchS_s PchS;
struct PchC_s {                                      // only the bytes read here
    unsigned char m_unk0[0x28];
    bool m_fComdatStrings;                           // +0x28 0x10a8b310
    bool m_fCodeBasedStrings;                        // +0x29 0x10a8b311
    unsigned char m_unk2a[0x11];
    bool m_fTrackLifetimes;                          // +0x3b 0x10a8b323
};
extern PchC_s PchC;
struct PchHd_s {
    unsigned char m_unk00[0x28];
    long m_x28;                                      // +0x28 0x10a8a330
    unsigned char m_unk2c[4];
    long m_x30;                                      // +0x30 0x10a8a338
};
extern PchHd_s PchHd;

extern bool fInInit;                                 // 0x10a8a3b9
extern bool PchMustCreate;                           // 0x10a8bccc
extern bool PchFileCreated;                          // 0x10a8bcbb
extern bool AutoInline;                              // 0x10a8bcfa
extern Symbol_t* Hold_I_DATA;                        // 0x10a8bd4c
extern unsigned char Lex_level;                      // 0x10aa54e1
extern unsigned char BlockScope;                     // 0x10aa54e2
extern unsigned int StrNoInCurFunc;                  // 0x10ab5f38
extern Symbol_t* Current_function;                   // 0x10ab5f40
extern unsigned int LexState;                        // 0x10a8af8c
extern unsigned int LexState2;                       // 0x10a8af90
extern unsigned int LexState3;                       // 0x10a8af94
extern unsigned long NextKey;                        // 0x10a8af64
extern unsigned int sizeSymAlloc[];                  // 0x10a8a3f0

template<class T, int N> class stack_T {
public:
    T* m_top;
};
struct DeferredInitItem {                            // a string initializer waiting for the current record to end (12 bytes, LIFE_2)
    Symbol_t* m_sym;                                 // +0x00
    s_tree* m_init;                                  // +0x04
    DeferredInitItem* m_next;                        // +0x08
};
extern stack_T<DeferredInitItem, 2> deferredStringInits;   // 0x10ab601c

// a sorted circular list of longs on LIFE_1 (the PCH offsets of initializers)
template<class T, int N> class List_t {
public:
    struct Node {
        T m_val;                                     // +0x00
        Node* m_next;                                // +0x04
        Node* m_prev;                                // +0x08
    };
    Node* m_head;                                    // +0x00 points at m_sentinel
    Node m_sentinel;                                 // +0x04
    unsigned long m_count;                           // +0x10
    List_t() { m_head = &m_sentinel; m_count = 0; m_sentinel.m_next = &m_sentinel; m_sentinel.m_prev = &m_sentinel; }
};
extern List_t<long, 1> init_pch_offsets;             // 0x10abc5ec

// ---- the IL sink: a Buffer plus the FILE it flushes to
class Buffer {                                       // 0x20 bytes (p0macros.obj)
public:
    unsigned char* m_base;                           // +0x00
    unsigned char* m_cur;                            // +0x04 next free byte
    long m_cap;                                      // +0x08 bytes allocated
    long m_align;
    char m_mode;
    char m_fGrown;
    unsigned char m_pad12[2];
    void* m_onMove;
    void* m_ctx;
    void* m_alloc;
protected:
    int grow(long cb);                               // 0x10a0e300
};
C1_SIZE(Buffer, 0x20);

class ILSink : public Buffer {                       // 0x28 bytes; the one instance is ilsInit (0x10abc260)
public:
    FILE* m_file;                                    // +0x20 0x10abc280
    bool m_fOk;                                      // +0x24 0x10abc284: cleared when a write failed
    void flwrite(float& f);                          // 0x10a3e9e0
    void dowrite(double& d);                         // 0x10a3ea40
    void bigintwrite(__int64* p, int cb);            // 0x10a3eaa0
    void lowrite(long v);                            // 0x10a1c570
    void shwrite(short v);                           // 0x10a3c9c0
    void loshwrite(long v);                          // 0x10a1c440
    void lswrite(unsigned short cb, unsigned char* p);   // 0x10a1c4f0
    void chwrite(unsigned char c);                   // 0x10a1c4b0
    void fwrite(unsigned char* p, long cb);          // 0x10a3c770
    void flushFile();                                // 0x10a53870
    // Room for n bytes (growing when needed), remembered in m_fOk: the writers' common prologue, inlined
    __forceinline bool reserve(long n)
    {
        bool ok;
        if ((m_cap - (m_cur - m_base)) < n)
            ok = grow(n) != 0;
        else
            ok = true;
        m_fOk &= ok;
        return m_fOk;
    }
    __forceinline void putbyte(unsigned char c)
    {
        *m_cur = c;
        m_cur++;
    }
};
extern ILSink ilsInit;                               // 0x10abc260

// the initializer record table: for each kind of initializer, a string of record opcodes (Init_info[kind].m_ops)
struct IL_INFO {
    char const* m_ops;                               // +0x00
    unsigned long m_unk4;                            // +0x04
};
extern IL_INFO const Init_info[];                    // 0x10a754c0

// ---- dictionaries (dict.obj's templates; only what this obj instantiates)
template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);

template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket {
    DictionaryBucket* m_next;                        // +0x00
    K m_key;                                         // +0x04
    V m_value;                                       // +0x08
};

template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront {
public:
    lifetime_e m_life;                               // +0x00
    unsigned int m_nBuckets;                         // +0x04
    B** m_buckets;                                   // +0x08
    B* FindBucket(K key, bool fCreate);
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class ExtensibleDictionaryNoMoveToFront {
public:
    lifetime_e m_life;
    unsigned int m_nBuckets;
    B** m_buckets;
    B* FindBucket(K key, bool fCreate);
    void Grow();
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int), class Impl>
class Dictionary : public Impl {
public:
    V ValueAtKey(K key);                             // elsewhere
};
template<class D, int N1, int N2> D* __fastcall dict_new(lifetime_e);

typedef DictionaryBucket<Symbol_t*, Symbol_t*, &BucketEq<Symbol_t*>, &GenericHash> AliasBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, Symbol_t*, AliasBucket_t, &GenericHash> LocalStaticAliasDict_t;
typedef Dictionary<Symbol_t*, Symbol_t*, AliasBucket_t, &GenericHash, LocalStaticAliasDict_t> LocalStaticAliasDictV_t;
typedef DictionaryBucket<unsigned long, Symbol_t*, &BucketEq<unsigned long>, &GenericHash> SegInfoBucket_t;
typedef ExtensibleDictionaryNoMoveToFront<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash> SegInfoImpl_t;
typedef Dictionary<unsigned long, Symbol_t*, SegInfoBucket_t, &GenericHash, SegInfoImpl_t> SegInfoDict_t;
typedef DictionaryBucket<Symbol_t*, long, &BucketEq<Symbol_t*>, &GenericHash> GolkBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, long, GolkBucket_t, &GenericHash> PchOffDict_t;   // PchS +0x10: symbol -> PCH file offset
// The dictionary of symbol file offsets (PchS +0x10) is, by its dict_new name, keyed by a short, but FindBucket is
// shared by every pointer-keyed instance (ICF).
typedef ExtensibleDictionaryNoMoveToFront<Symbol_t*, long, GolkBucket_t, &GenericHash> GolkImpl_t;
extern LocalStaticAliasDict_t* LocalStaticAliases;   // symbols.obj
extern SegInfoDict_t* g_segInfoDict;                 // 0x10a8ad3c
extern PchOffDict_t* PchOffsets;                     // 0x10a8a500
extern GolkImpl_t* g_golkDict;                       // 0x10a8ad64
template<> GolkImpl_t* __fastcall dict_new<GolkImpl_t, 61, 64>(lifetime_e);
template<> PchOffDict_t* __fastcall dict_new<PchOffDict_t, 31, 32>(lifetime_e);   // 0x10a4ae70
template<> Symbol_t* LocalStaticAliasDictV_t::ValueAtKey(Symbol_t* key);
template<> Symbol_t* SegInfoDict_t::ValueAtKey(unsigned long key);

// this obj's functions
void __fastcall InitIlBigIntWrite(__int64*, unsigned long);
void __fastcall end_data();
void __fastcall FlushStringInits();
void __fastcall initial(Symbol_t*, s_tree*);
void __fastcall init_1(Symbol_t*, s_tree*);
void __fastcall init_1_pch(long);
void __fastcall flush_init_1_pch_items();
void __fastcall data_records(Symbol_t*, s_tree*, bool);
bool __fastcall is_symbolic(s_tree*, s_symbolic_value*);
Symbol_t* __fastcall CodeBasedStringsSegment(Symbol_t*);
s_tree* __fastcall init_string_tree(s_tree*, Id_t*, bool, bool, bool);
s_tree* __fastcall InitString(s_tree*, bool);

// other modules
bool __fastcall is_carray(Symbol_t*, s_tree*);                                             // 0x10a300a0
s_tree* __fastcall skip_cast(s_tree*);                                                     // 0x10a30940
s_tree* __fastcall BuildCint(long);                                                        // 0x10a234a0
s_tree* __fastcall build_snode(Symbol_t*, bool);                                           // 0x10a42e40
s_tree* __fastcall copy_tree_with_life(s_tree*, lifetime_e);                               // 0x10a3f070
void __fastcall stoil(Symbol_t*);                                                          // 0x10a37e50
void __fastcall AddSegmentIndir(Symbol_t*, Symbol_t*);                                     // 0x10a43990
void __fastcall SetSegmentInfoForSym(Symbol_t*, Symbol_t*);                                // 0x10a35110
unsigned long __fastcall SymRefKey(Symbol_t*);                                             // 0x10a3c630
Id_t* __fastcall GetIdForString(char const*);                                              // 0x10a06de0
char* __fastcall GetDnameForComdatString(s_string*, bool, bool);                           // 0x10a2c3f0
Symbol_t* __fastcall AllocSegment(Id_t*, Id_t*, unsigned long, unsigned char, unsigned long);   // 0x10a348f0
Symbol_t* __fastcall CheckNewSegmentAgainstExistingSegment(Id_t*, unsigned char, Symbol_t*, unsigned long);   // 0x10a34b00
int __fastcall _IMrt_bigint(s_realt* realt, __int64* out);                                    // 0x10a1d900


// ---- globals of this obj
// @ 0x10ab601c
stack_T<DeferredInitItem, 2> deferredStringInits;
// @ 0x10abc5ec
// @ 0x10a6e7e0 (the static initializer of init_pch_offsets: empty circular list, 31 bytes)
List_t<long, 1> init_pch_offsets;

// @ 0x10a3d800
// regs: cb eax, p ecx. A big integer of cb bytes into the IL: 2 and 4 bytes are short / long writes.
void __fastcall InitIlBigIntWrite(__int64* p, unsigned long cb)
{
    if (cb == 2)
        ilsInit.shwrite(*(short*)p);
    else if (cb == 4)
        ilsInit.lowrite(*(long*)p);
    else
        ilsInit.bigintwrite(p, cb);
}

// @ 0x10a3d840
// Ends one initializer's records: the terminating 7 byte, then whatever strings were deferred.
void __fastcall end_data()
{
    if (!(LexState2 & 0x400000)) {
        if (ilsInit.reserve(2))
            ilsInit.putbyte(7);
        fInInit = false;
        FlushStringInits();
    }
}

// @ 0x10a3d8b0
void __fastcall FlushStringInits()
{
    if (!(LexState3 & 0x1000)) {
        DeferredInitItem* it = deferredStringInits.m_top;
        if (it) {
            do {
                init_1(it->m_sym, it->m_init);
                if (ilsInit.reserve(2))
                    ilsInit.putbyte(7);
                fInInit = false;
                it = it->m_next;
            } while (it);
            deferredStringInits.m_top = 0;
        }
    }
}

// @ 0x10a3d960
void __fastcall initial(Symbol_t* sym, s_tree* init)
{
    init_1(sym, init);
    if (!(LexState2 & 0x400000)) {
        if (ilsInit.reserve(2))
            ilsInit.putbyte(7);
        fInInit = false;
    }
}

// @ 0x10a3d9d0
// Begins the IL for one initialized object: its symbol key, then the table-driven records of its initializer.
void __fastcall init_1(Symbol_t* sym, s_tree* init)
{
    if (LexState2 & 0x400000)
        return;
    fInInit = true;
    Symbol_t* key = sym;
    if (sym->m_b3 & 0x40) {
        if (sym->m_kind == 10 && !(sym->m_b3 & 0x10)) {
            key = ((LocalStaticAliasDictV_t*)LocalStaticAliases)->ValueAtKey(sym);
            key->m_b3 |= 8;
        } else {
            ((Symbol_t*)0)->m_b3 |= 8;                // the original stores through a null symbol here
            key = 0;
        }
    }
    if (PchMustCreate && !PchFileCreated) {
        ilsInit.flushFile();
        long off = ftell(ilsInit.m_file);
        if (!PchOffsets)
            PchOffsets = dict_new<PchOffDict_t, 31, 32>(LIFE_0);
        PchOffsets->FindBucket(key, true)->m_value = off;
    }
    if (ilsInit.reserve(2))
        ilsInit.putbyte(0);
    ilsInit.loshwrite(sym->m_key);
    sym->m_b3 |= 8;
    sym->m_b4 |= 0x40;
    if ((sym->m_flags20 >> 22) & 1) {
        Symbol_t* seg = g_segInfoDict->ValueAtKey(sym->m_key);
        if (seg->m_flags30)
            seg->m_flags30 |= 0x40;
    }
    if (ilsInit.reserve(6))
        ilsInit.putbyte(0);
    data_records(sym, init, false);
}

// @ 0x10a3db60
// regs: off ebx. Inserts a PCH offset into the sorted circular list of initializers to re-emit.
void __fastcall init_1_pch(long off)
{
    if (!(LexState2 & 0x400000)) {
        typedef List_t<long, 1>::Node Node;
        Node* head = init_pch_offsets.m_head;
        Node* n = head->m_next;
        while (n != head && n->m_val < off)
            n = n->m_next;
        Node* prev = n->m_prev;
        Node* node = (Node*)::operator new(sizeof(Node), LIFE_1);
        node->m_next = n;
        if (!prev)
            prev = node;
        node->m_prev = prev;
        n->m_prev = node;
        node->m_prev->m_next = node;
        node->m_val = off;
        init_pch_offsets.m_count++;
    }
}

// @ 0x10a3dbc0
void __fastcall flush_init_1_pch_items()
{
    typedef List_t<long, 1>::Node Node;
    Node* head = init_pch_offsets.m_head;
    for (Node* n = head->m_next; n != head; n = n->m_next) {
        if (ilsInit.reserve(2))
            ilsInit.putbyte(0x13);
        unsigned long v = PchHd.m_x28 + PchHd.m_x30 + n->m_val + 0xa40;
        if (ilsInit.reserve(6)) {
            if ((v & 0xffffff80) == 0) {
                ilsInit.putbyte((unsigned char)v);
            } else {
                ilsInit.putbyte(0x80);
                *(unsigned long*)ilsInit.m_cur = v;
                ilsInit.m_cur += 4;
            }
        }
    }
}

// @ 0x10a3dcc0
// Writes the IL records for sym's initializer: Init_info[kind] is a string of record opcodes (66 offset, 69 zero byte,
// 6c string, 6e long, 70 type class byte, 73 symbol reference, 74 kind byte, 76 the value, 7a size byte).
void __fastcall data_records(Symbol_t* sym, s_tree* tree, bool)
{
    s_symbolic_value sv = { 0, 0 };
    unsigned long kind = 0;
    int cls = 0;                                     // the class byte of op 0x70
    unsigned long size = 0;                          // the object size of op 0x7a
    bool fString = false;
    unsigned long cLo = 0, cHi = 0;                  // the integer value of op 0x76

    if (!tree || (LexState2 & 0x400000))
        return;
    if (Hold_I_DATA) {
        init_1(Hold_I_DATA, 0);
        LexState |= 0x8000;
        Hold_I_DATA = 0;
    }
    if (!sym) {
        kind = 8;
    } else if ((tree->m_kind & TK_MASK) == TK_STRING) {
        fString = true;
        if (is_carray(sym, tree)) {
            kind = 3;
        } else {
            tree = InitString(tree, true);
            is_symbolic(tree, &sv);
            kind = 2;
        }
    } else if ((tree->m_kind & TK_MASK) == TK_CONST) {
        kind = 1;
    } else if (is_symbolic(tree, &sv)) {
        if (sv.m_sym) {
            kind = 2;
        } else {
            tree = BuildCint(sv.m_x0);
            kind = 1;
        }
    }
    char const* ops = Init_info[kind].m_ops;
    Symbol_t* target = sv.m_sym;
    if (!ops)
        return;
    while (*ops) {
        switch (*ops++) {
        case 0x66:
            ilsInit.lowrite(sv.m_x0);
            break;
        case 0x69:
            ilsInit.chwrite(0);
            break;
        case 0x6c:
            ilsInit.lswrite(tree->m_cb, tree->m_chars);
            break;
        case 0x6e:
            ilsInit.lowrite(tree->m_lo);
            break;
        case 0x70: {
            Type_t const* t = sym->m_type;
            unsigned short f = t->m_flags;
            if ((f & 0x100) && ((f & 0x10f) == 0x106 || (f & 0x10f) == 0x102)) {
                if (!((f >> 14) & 1) && (f & 0x10f) != 0x106)
                    cls = 3;
                else
                    cls = 4;
            } else if ((f & 0x10f) == 0x10e) {
                cls = 4;
            } else if (t->isUnsigned()) {
                cls = 2;
            } else if (f & 0x210) {
                cls = 1;
            } else if ((f >> 5) & 1) {
                cls = 5;
            } else if (((f >> 10) & 1) && ((((Symbol_t*)t->m_info)->m_flags30 >> 0) , (*(unsigned short*)((char*)t->m_info + 0x2e) >> 12) & 1)) {
                if (t->isPack())
                    cls = 0xd;
            } else {
                cls = 2;
            }
            ilsInit.chwrite((unsigned char)cls);
            break;
        }
        case 0x73:
            target->isAddressed(false);
            ilsInit.loshwrite(SymRefKey(target));
            break;
        case 0x74:
            ilsInit.chwrite((unsigned char)kind);
            break;
        case 0x76: {
            Type_t const* t = tree->m_type;
            Type_t const* p = t;
            while (p->m_flags & 0x100)
                p = p->m_sub;
            bool fInt = false, fUns = false;
            if ((p->m_flags & 0x10) || tree->TypeIsPointer() || (t->m_flags & 0x10f) == 0x10a ||
                (t->getMostBasicType()->m_flags & 0x200)) {
                fInt = true;
                fUns = t->isUnsigned();
                cLo = tree->m_lo;
                cHi = tree->m_hi;
            }
            if (cls == 5) {
                unsigned long raw[3];
                if (fInt) {
                    s_realt r = IntToReal((__int64*)&cLo, 10, !fUns && (long)cHi < 0);
                    __FMs_rt();
                    raw[0] = r.m_w[0]; raw[1] = r.m_w[1]; raw[2] = r.m_w[2];
                } else {
                    unsigned long* src = (unsigned long*)tree->m_ref;
                    raw[0] = src[0]; raw[1] = src[1]; raw[2] = src[2];
                }
                if (size == 8) {
                    double d = *(double*)raw;
                    ilsInit.dowrite(d);
                } else if (size == 4) {
                    float fl;
                    __FMrt_r4();
                    ilsInit.flwrite(fl);
                } else {
                    ilsInit.fwrite((unsigned char*)raw, 8);
                    ilsInit.fwrite((unsigned char*)raw + 10, 2);
                }
            } else if (size == 1) {
                unsigned char b;
                if (fInt)
                    b = (unsigned char)cLo;
                else
                    b = (unsigned char)(long)*(double*)tree->m_ref;
                ilsInit.chwrite(b);
                continue;
            } else if (size == 2) {
                short v = fInt ? (short)cLo : (short)(long)*(double*)tree->m_ref;
                __int64 w = v;
                InitIlBigIntWrite(&w, 2);
            } else if (size == 4) {
                long v = fInt ? (long)cLo : (long)*(double*)tree->m_ref;
                __int64 w = v;
                InitIlBigIntWrite(&w, 4);
            } else if (fInt) {
                __int64 w = ((__int64)cHi << 32) | cLo;
                InitIlBigIntWrite(&w, size);
            } else {
                __int64 w;
                if (_IMrt_bigint((s_realt*)&w, (__int64*)tree->m_ref))
                    warning(2, (WarningNumber)0x38);
                InitIlBigIntWrite(&w, size);
            }
            break;
        }
        case 0x7a: {
            Type_t const* t = sym->m_type;
            if ((t->m_flags & 0x10f) == 0x103)
                t = t->getFirstNonArrayType();
            size = t->getSizeofAllocation();
            if ((kind == 2 || kind == 0x14 || kind == 0x12) && (!fString || size == 1) &&
                !(t->getMostBasicType()->m_flags & 0x10) && !(t->getMostBasicType()->m_flags & 0x800) &&
                !t->isPointer() && !t->isAnyReference() && !t->isPTM())
                error((ErrorNumber)0x831);
            ilsInit.chwrite((unsigned char)size);
            break;
        }
        default:
            break;
        }
    }
}

// @ 0x10a3e2d0
// regs: tree eax? (via skip_cast), out ebp. Whether a constant address expression is "symbol + offset": adds the
// constant parts into out->m_x0 and finds the symbol (a string literal becomes a symbol through InitString).
bool __fastcall is_symbolic(s_tree* tree, s_symbolic_value* out)
{
    s_tree* t = skip_cast(tree);
    for (;;) {
        switch (t->m_kind & TK_MASK) {
        case TK_CONST:
            out->m_x0 += t->m_lo;
            return true;
        case TK_STRING:
            t = InitString(t, true);
            // fall through
        case TK_SYM:
            out->m_sym = (Symbol_t*)t->m_ref;
            return true;
        case TK_OP: {
            unsigned short op = t->m_op;
            if (op == 0x1a) {                        // commutative add: put the constant on the right
                if ((t->m_left->m_kind & TK_MASK) == TK_CONST) {
                    s_tree* l = t->m_left;
                    t->m_left = t->m_right;
                    t->m_right = l;
                }
            } else if (op != 0x12 && op != 0x16 && op != 0xf0 && op != 0xf1) {
                return false;
            }
            s_tree* r = t->m_right;
            s_tree* next;
            if ((r->m_kind & TK_MASK) == TK_CONST && (r->m_type->getMostBasicType()->m_flags & 0x10)) {
                long v = r->m_lo;
                if (op == 0x16)
                    v = -v;
                out->m_x0 += v;
                next = t->m_left;
            } else if (r->m_type->m_flags == 0x100c) {
                next = r;
            } else {
                return false;
            }
            t = skip_cast(next);
            break;
        }
        default:
            return false;
        }
    }
}

// @ 0x10a3e4c0
// The segment for strings placed in code: the current function's segment name with a suffix, created on demand.
Symbol_t* __fastcall CodeBasedStringsSegment(Symbol_t* fn)
{
    char const* name;
    if ((Current_function->m_flags20 >> 22) & 1) {
        Symbol_t* seg = g_segInfoDict->ValueAtKey(Current_function->m_key);
        name = seg->m_id->m_name;
    } else {
        name = (char const*)0x10a7dfec;              // the default code segment name
    }
    size_t cb = strlen(name);
    char* buf = (char*)::operator new((cb + 6) & ~3, LIFE_0);
    strncpy_s(buf, cb + 3, name, cb);
    strncpy_s(buf + cb, 3, (char const*)0x10a81010, 2);   // the suffix
    Id_t* idSuffix = GetIdForString((char const*)0x10a81014);
    Id_t* idName = GetIdForString(buf);
    Symbol_t* seg = PchS.m_curSymTab->GetSegment(idName);
    if (seg)
        return CheckNewSegmentAgainstExistingSegment(idSuffix, 0, 0, 0);
    if (NextKey >= 0x7fffffff)
        fatal(FATAL_SEGMENTS);
    return AllocSegment(idSuffix, idName, NextKey++, 0, 0);
}

// @ 0x10a3e5a0
// Makes the anonymous symbol for a string literal, puts it in its segment and returns a symbol node for it.
s_tree* __fastcall init_string_tree(s_tree* str, Id_t* id, bool fComdat, bool fResetScope, bool)
{
    unsigned char savedLex = Lex_level;
    unsigned char savedBlock = BlockScope;
    Symbol_t* s = (Symbol_t*)::operator new((sizeSymAlloc[10] + 3) & ~3, LIFE_0);
    if (s) {
        s->m_kind = 10;
        s->m_id = 0;
        s->m_x0c = 0;
    }
    if (NextKey >= 0x7fffffff)
        fatal(FATAL_SEGMENTS);
    s->m_key = NextKey++;
    Type_t const* t = str->m_type;
    if ((t->m_flags & 0x100) && (t->m_flags & 0x10f) == 0x102)
        t = t->m_sub;
    s->m_b3 |= 0x10;
    s->m_type = t;
    s->m_flags20 &= 7;
    s->m_b1 |= 1;
    s->m_b4 |= 4;
    s->m_b3 |= 8;
    if (PchMustCreate && !PchFileCreated)
        s->m_b1 |= 0x80;
    if (PchC.m_fTrackLifetimes)
        (g_golkDict ? g_golkDict : (g_golkDict = dict_new<GolkImpl_t, 61, 64>(LIFE_0)))->FindBucket(s, true)->m_value = 1;
    if (fComdat) {
        s->m_flags20 |= 0x40;
        s->m_flags20 = (s->m_flags20 & ~5) | 2;
        s->m_id = id;
        if (PchC.m_fTrackLifetimes)
            (g_golkDict ? g_golkDict : (g_golkDict = dict_new<GolkImpl_t, 61, 64>(LIFE_0)))->FindBucket(s, true)->m_value = 1;
    } else {
        s->m_flags20 = (s->m_flags20 & ~4) | 3;
    }
    if (fComdat || fResetScope) {
        Lex_level = 0;
        BlockScope = 0;
    }
    Symbol_t* seg = 0;
    if (fComdat && Current_function && PchC.m_fCodeBasedStrings) {
        seg = CodeBasedStringsSegment(Current_function);
    } else {
        SegHolder* h = (fComdat && PchC.m_fComdatStrings) ? *PchS.m_ppCodeSeg : *PchS.m_ppDataSeg;
        if (h->m_seg)
            seg = h->m_seg;
    }
    if (seg) {
        if (fComdat)
            AddSegmentIndir(s, seg);
        else
            SetSegmentInfoForSym(s, seg);
        stoil(seg);
    }
    if (fComdat)
        PchS.m_curSymTab->m_scope->Add(s);
    else
        s->m_b2 = (s->m_b2 & ~2) | ((BlockScope != 0) << 1);
    s->IncrementRefCount();
    s->isAddressed(false);
    s_tree* node = build_snode(s, false);
    node->m_type = s->m_type;
    if (!fInInit && !Hold_I_DATA) {
        unsigned int fl = LexState2;
        LexState2 &= ~0x400000;
        initial(s, str);
        LexState2 = (LexState2 & ~0x400000) | (fl & 0x400000);
    } else {
        s_tree* copy = copy_tree_with_life(str, LIFE_2);
        DeferredInitItem* it = (DeferredInitItem*)::operator new(sizeof(DeferredInitItem), LIFE_2);
        it->m_sym = s;
        it->m_init = copy;
        it->m_next = deferredStringInits.m_top;
        deferredStringInits.m_top = it;
    }
    stoil(s);
    BlockScope = savedBlock;
    node->m_kind = TK_SYM;
    node->m_op = 2;
    Lex_level = savedLex;
    return node;
}

// @ 0x10a3e870
// Turns a string literal tree into a symbol node (a comdat string when strings are folded, else a plain one).
s_tree* __fastcall InitString(s_tree* str, bool)
{
    Symbol_t* fn = Current_function;
    bool fComdat;
    if (PchC.m_fComdatStrings)
        fComdat = true;
    else
        fComdat = fn && (fn->m_flags20 & 0x100) && (fn->m_flags20 & 7) != 3 ? true : false;
    bool fReset;
    if (Lex_level && fn && ((fn->m_flags20 & 0x100) || (LexState & 0x10) || AutoInline) && PchC.m_fCodeBasedStrings)
        fReset = true;
    else
        fReset = false;
    StrNoInCurFunc += 1;
    if (fComdat) {
        char* name = GetDnameForComdatString((s_string*)&str->m_chars, str->m_cbPad & 1, true);
        Id_t* id = 0;
        if (name) {
            id = GetIdForString(name);
            SymTable_t::FoundSymbol_t* f = PchS.m_curSymTab->m_scope->Find(id);
            Symbol_t* found = f ? f->m_sym : 0;
            if (found)
                return build_snode(found, true);
        }
        return init_string_tree(str, id, fComdat, fReset, false);
    }
    return init_string_tree(str, 0, fComdat, fReset, false);
}

// ---- the pointer-keyed FindBucket instances (ICF'd into one body) -----------------------------------------------
#ifndef C1_SKIP_FB
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
B* DictionaryNoMoveToFront<K, V, B, H>::FindBucket(K key, bool fCreate)
{
    unsigned int h = ((unsigned int)key * 0x19660d + 0x3c6ef35f) % m_nBuckets;
    B* b = m_buckets[h];
    for (; b; b = b->m_next) {
        if (b->m_key == key)
            return b;
    }
    if (fCreate) {
        b = (B*)::operator new(sizeof(B), m_life);
        if (b)
            b->m_key = key;
        b->m_next = m_buckets[h];
        m_buckets[h] = b;
    }
    return b;
}
#endif

typedef DictionaryBucket<Id_t*, Id_t*, &BucketEq<Id_t*>, &GenericHash> IdIdBucket_t;
typedef DictionaryNoMoveToFront<Id_t*, Id_t*, IdIdBucket_t, &GenericHash> IdIdDict_t;
typedef DictionaryBucket<Symbol_t*, unsigned long, &BucketEq<Symbol_t*>, &GenericHash> SymULBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, unsigned long, SymULBucket_t, &GenericHash> SymULDict_t;
typedef DictionaryBucket<Symbol_t*, OmpPrivatizedSyms_t::Value*, &BucketEq<Symbol_t*>, &GenericHash> SymOmpBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, OmpPrivatizedSyms_t::Value*, SymOmpBucket_t, &GenericHash> SymOmpDict_t;
typedef DictionaryBucket<Symbol_t*, Symbol_t*, &BucketEq<Symbol_t*>, &GenericHash> SymSymBucket_t;
typedef DictionaryBucket<Symbol_t*, ComPlusMetaData_t*, &BucketEq<Symbol_t*>, &GenericHash> SymCpBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t*, ComPlusMetaData_t*, SymCpBucket_t, &GenericHash> SymCpDict_t;
typedef DictionaryBucket<Symbol_t const*, Id_t*, &BucketEq<Symbol_t const*>, &GenericHash> CSymIdBucket_t;
typedef DictionaryNoMoveToFront<Symbol_t const*, Id_t*, CSymIdBucket_t, &GenericHash> CSymIdDict_t;
typedef DictionaryBucket<e_token_t, bool, &BucketEq<e_token_t>, &GenericHash> TokBoolBucket_t;
typedef DictionaryNoMoveToFront<e_token_t, bool, TokBoolBucket_t, &GenericHash> TokBoolDict_t;

#ifndef C1_SKIP_FB
// @ 0x10a3e960 (regs: this esi; key, fCreate on the stack); the other seven instances are ICF aliases
template IdIdBucket_t* IdIdDict_t::FindBucket(Id_t*, bool);
// @ 0x10a3e960
template GolkBucket_t* PchOffDict_t::FindBucket(Symbol_t*, bool);
// @ 0x10a3e960
template SymULBucket_t* SymULDict_t::FindBucket(Symbol_t*, bool);
// @ 0x10a3e960
template SymOmpBucket_t* SymOmpDict_t::FindBucket(Symbol_t*, bool);
// @ 0x10a3e960
template SymSymBucket_t* LocalStaticAliasDict_t::FindBucket(Symbol_t*, bool);
// @ 0x10a3e960
template SymCpBucket_t* SymCpDict_t::FindBucket(Symbol_t*, bool);
// @ 0x10a3e960
template CSymIdBucket_t* CSymIdDict_t::FindBucket(Symbol_t const*, bool);
// @ 0x10a3e960
template TokBoolBucket_t* TokBoolDict_t::FindBucket(e_token_t, bool);
#endif

// ---- ILSink writers ----------------------------------------------------------------------------------------------

// @ 0x10a3e9e0
// regs: this eax? (the one instance, ilsInit), f on the stack
void ILSink::flwrite(float& f)
{
    if (reserve(5)) {
        *(float*)m_cur = f;
        m_cur += 4;
    }
}

// @ 0x10a3ea40
void ILSink::dowrite(double& d)
{
    if (reserve(9)) {
        *(double*)m_cur = d;
        m_cur += 8;
    }
}

// @ 0x10a3eaa0
// regs: p ebx, cb edi. cb bytes of a big integer: one byte when it fits a signed char, else 0x80 and the dwords.
void ILSink::bigintwrite(__int64* p, int cb)
{
    bool ok;
    if (cb + 2 < 0)
        ok = false;
    else if ((m_cap - (m_cur - m_base)) < cb + 2)
        ok = grow(cb + 2) != 0;
    else
        ok = true;
    m_fOk &= ok;
    if (m_fOk) {
        __int64 v = *p;
        if (v >= -128 && v <= 127) {
            putbyte((unsigned char)(char)v);
            return;
        }
        putbyte(0x80);
        for (int i = 0; i < cb; i += 4) {
            *(unsigned long*)m_cur = ((unsigned long*)p)[i >> 2];
            m_cur += 4;
        }
    }
}
