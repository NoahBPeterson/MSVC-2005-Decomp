// cpimport.obj: the .NET metadata emitter (MetaDataEmitter, CorSigEncode, AssemblyManager) behind /clr: importing
// mscorlib / Microsoft.VisualC through ALink, defining typedefs, fields, methods and member refs in the output
// metadata, and building signatures. Status: src/c1/cpimport.md.
#include "c1.h"
#include <objbase.h>

/* local declarations: to merge into the shared headers */

#define C1_FILE "cpimport.c"
#define WSTR(s) ((unsigned short const*)L##s)
#define FATAL_MD ((FatalNumber)0x5d)                  // "metadata API call failed": (what, hr, hr)

// ---------------------------------------------------------------------------------------------------- COM plumbing
// The metadata interfaces (IMetaDataEmit, IALink, ...) are called through raw vtable slots; slot = byte offset / 4.
template<class A1> long ComCall(void* o, int off, A1 a1)
{ typedef long (__stdcall* F)(void*, A1); return ((F)(*(void***)o)[off / 4])(o, a1); }
template<class A1, class A2> long ComCall(void* o, int off, A1 a1, A2 a2)
{ typedef long (__stdcall* F)(void*, A1, A2); return ((F)(*(void***)o)[off / 4])(o, a1, a2); }
template<class A1, class A2, class A3> long ComCall(void* o, int off, A1 a1, A2 a2, A3 a3)
{ typedef long (__stdcall* F)(void*, A1, A2, A3); return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3); }
template<class A1, class A2, class A3, class A4> long ComCall(void* o, int off, A1 a1, A2 a2, A3 a3, A4 a4)
{ typedef long (__stdcall* F)(void*, A1, A2, A3, A4); return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3, a4); }
template<class A1, class A2, class A3, class A4, class A5>
long ComCall(void* o, int off, A1 a1, A2 a2, A3 a3, A4 a4, A5 a5)
{ typedef long (__stdcall* F)(void*, A1, A2, A3, A4, A5); return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3, a4, a5); }
template<class A1, class A2, class A3, class A4, class A5, class A6>
long ComCall(void* o, int off, A1 a1, A2 a2, A3 a3, A4 a4, A5 a5, A6 a6)
{ typedef long (__stdcall* F)(void*, A1, A2, A3, A4, A5, A6);
  return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3, a4, a5, a6); }
template<class A1, class A2, class A3, class A4, class A5, class A6, class A7, class A8>
long ComCall(void* o, int off, A1 a1, A2 a2, A3 a3, A4 a4, A5 a5, A6 a6, A7 a7, A8 a8)
{ typedef long (__stdcall* F)(void*, A1, A2, A3, A4, A5, A6, A7, A8);
  return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3, a4, a5, a6, a7, a8); }
template<class A1, class A2, class A3, class A4, class A5, class A6, class A7, class A8, class A9>
long ComCall(void* o, int off, A1 a1, A2 a2, A3 a3, A4 a4, A5 a5, A6 a6, A7 a7, A8 a8, A9 a9)
{ typedef long (__stdcall* F)(void*, A1, A2, A3, A4, A5, A6, A7, A8, A9);
  return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3, a4, a5, a6, a7, a8, a9); }
template<class A1, class A2, class A3, class A4, class A5, class A6, class A7, class A8, class A9, class A10>
long ComCall(void* o, int off, A1 a1, A2 a2, A3 a3, A4 a4, A5 a5, A6 a6, A7 a7, A8 a8, A9 a9, A10 a10)
{ typedef long (__stdcall* F)(void*, A1, A2, A3, A4, A5, A6, A7, A8, A9, A10);
  return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10); }
inline void ComRelease(void* o) { ((void (__stdcall*)(void*))(*(void***)o)[2])(o); }

// IMetaDataEmit vtable byte offsets (the slots the compiler calls)
enum {
    EMIT_SetModuleProps = 0x0c, EMIT_Save = 0x10, EMIT_DefineTypeDef = 0x1c, EMIT_DefineMethod = 0x28,
    EMIT_DefineTypeRefByName = 0x30, EMIT_DefineMemberRef = 0x38, EMIT_SetClassLayout = 0x44,
    EMIT_GetTokenFromSig = 0x5c, EMIT_GetTokenFromTypeSpec = 0x68, EMIT_DefineCustomAttribute = 0x94,
    EMIT_DefineField = 0x9c, EMIT_DefineParam = 0xa4
};
// IALink
enum { ALINK_Init = 0x0c, ALINK_ImportFile = 0x10, ALINK_SetAssemblyFile = 0x18, ALINK_GetScope = 0x20,
       ALINK_GetAssemblyRefHash = 0x24, ALINK_GetResolutionScope = 0x48, ALINK_Release = 0x64 };
// IMetaDataDispenserEx
enum { DISP_DefineScope = 0x0c, DISP_GetCORSystemDirectory = 0x24 };

extern "C" {
const GUID CLSID_CLR_v1_MetaData;           // 0x10a828c8
const GUID CLSID_CLR_v2_MetaData;           // 0x10a828d8
const GUID CLSID_CorMetaDataDispenser;      // 0x10a828e8
const GUID IID_IMetaDataEmit;               // 0x10a828f8
const GUID IID_IMetaDataEmit2;              // 0x10a82908
const GUID IID_IMetaDataImport;             // 0x10a82918
const GUID IID_IMetaDataImport2;            // 0x10a82928
const GUID IID_IMetaDataAssemblyEmit;       // 0x10a82938
const GUID IID_IMetaDataDispenserEx;        // 0x10a82948
const GUID CLSID_TypeNameFactory;           // 0x10a82958
const GUID IID_ITypeNameFactory;            // 0x10a82968
const GUID IID_IALink;                      // 0x10a82978
long __stdcall LoadLibraryShim(const unsigned short* szDllName, const unsigned short* szVersion, void* pvReserved, HMODULE* phModDll);
}

// ---------------------------------------------------------------------------------------------------- front-end types
// Only the fields cpimport touches; offsets from the disassembly. Names are ours.
class Type_t;
class Symbol_t;
struct Id_t {
    unsigned long m_unk0;
    unsigned char* m_str;                            // +0x04 UTF-8 text
    unsigned long m_f8;                              // +0x08 flags (bit 22 used by va_arg)
};
class spId_t { public: Id_t* m_id; spId_t(Id_t* p) : m_id(p) {} };
class Filename {
public:
    Id_t* m_id;                                      // +0x00
    unsigned char m_rest[0x30];
    Filename(Id_t* id);                              // 0x10a579a0
};
struct s_flist;
struct s_tree {
    unsigned char m_unk00[6];
    unsigned char m_flags;                           // +0x06 bit 3 / low 3 bits [C 0x10a67420]
    unsigned char m_unk07;
    Type_t const* m_type;                            // +0x08 [C 0x10a674a0]
    s_tree* m_next;                                  // +0x0c next argument node [C 0x10a647b0]
    s_tree* m_expr;                                  // +0x10 the argument expression [C 0x10a647b0]
    s_tree* m_link;                                  // +0x14 [C 0x10a67420]
    s_tree* PruneArgumentExpressions(lifetime_e life);                                      // 0x10a3ee60
};
struct FormalTypes {                                 // a function type's parameter list [C 0x10a647b0, 0x10a67420]
    int m_count;                                     // +0x00
    int m_unk4;
    Type_t const* m_types[1];                        // +0x08 ...
};
struct AttrNode {                                    // Symbol_t's attribute list [C 0x10a68170]
    int m_kind;                                      // 3 function context, 4 arb multibyte type, 9 intrinsic, 0xe names
    AttrNode* m_next;
    void* m_value;
};
struct ParameterNames_t {                            // value of the kind-0xe attribute [C 0x10a66c80]
    int m_unk0;
    struct { Id_t* m_id; int m_unk; } m_p[1];        // +0x04 + 8*i
};
class Type_t {
public:
    unsigned short m_flags;                          // +0x00 kind in the low bits (0x103 array, 0x106 function ...)
    unsigned short m_flags2;                         // +0x02 calling convention in the low 3 bits; bit 15 varargs
    Type_t const* m_next;                            // +0x04 pointed-to / return type
    union { Symbol_t* m_tag; FormalTypes* m_formals; void* m_aux; };   // +0x08
    unsigned long m_f0c;
    unsigned long m_f10;
    Type_t const* getFirstNonArrayType() const;                                             // 0x10a05e40
    Type_t const* getTypeDecayArrayToPointer() const;                                       // 0x10a43f50
    bool isWchar_t() const;                                                                  // 0x10a1c6a0
    Type_t const* getTypePointerTo(unsigned short mods) const;                              // 0x10a440d0
    unsigned long getSizeofAllocation() const;                                              // 0x10a31ac0
    unsigned long getSizeofBasicType() const;                                               // 0x10a43430
    bool isCLRcall() const;                                                                  // 0x10a30ce0
    Type_t const* updateFormalList(s_flist* fl) const;                                      // 0x10a362d0
    Type_t const* updateArraySubscript(unsigned int) const;                                 // 0x10a68380
};
class Symbol_t {
public:
    unsigned char m_b0;                              // +0x00 low 5 bits: kind (4 tag, 5 constant, 6/7/8 functions)
    unsigned char m_b1;                              // +0x01 bit0 defined in this module, 0x40, 0x80
    unsigned char m_b2;
    unsigned char m_b3;                              // +0x03 0x10, 0x40, 0x80
    unsigned long m_f4;
    Id_t* m_name;                                    // +0x08
    unsigned long m_f0c;
    AttrNode* m_attrs;                               // +0x10
    unsigned long m_f14;
    Type_t const* m_type;                            // +0x18
    unsigned long m_f1c;
    unsigned long m_flags20;                         // +0x20 low 3 bits storage class; bit 17 dllimport
    unsigned long m_size;                            // +0x24
    unsigned char m_f28[4];
    unsigned char m_b2c;                             // +0x2c bit 0x20
    unsigned char m_b2d;                             // +0x2d bit 8
    unsigned short m_flags2e;                        // +0x2e (byte 0x2e used as a count; bit 0x2000)
    unsigned int kind() const { return m_b0 & 0x1f; }
    bool isDllImport() const { return (m_flags20 >> 17) & 1; }
    void SetParameterNames(ParameterNames_t* names);                                        // 0x10a68170
    template<bool B> bool IsPerProcessOrAppDomain(bool) const;                               // 0x10a30d20 / 0x10a35fe0
};
struct SymScope {                                    // *pSymTab's first member: the global scope
    virtual void v0();
    virtual void v1();
    virtual Symbol_t** LookupSym(Id_t* id);          // slot 2
    virtual Symbol_t** LookupTag(Id_t* id);          // slot 3
};
class SymbolTableManager_t {
public:
    SymScope* m_scope;                               // +0x000
    unsigned char m_unk04[0x208];
    unsigned long m_crc;                             // +0x20c CRC of the current file (lazily computed)
    unsigned long m_unk210, m_unk214;
    struct MDWorkListVector* m_workList;             // +0x218
    void EnterSymbolInGlobalScope(Symbol_t*) const;                                         // 0x10a28260
    void GetCRC32ForCurrentFileWorker();                                                    // 0x10a576a0
};
extern SymbolTableManager_t* pSymTab;                                                       // 0x10a8a5e0

class MDWorkListItem {                               // queued per-symbol metadata work (PCH use)
public:
    virtual void v0();
    virtual void UpdateEmitTokenForPchUse();
};
struct MDWorkListVector {
    unsigned long m_unk0;
    MDWorkListItem** m_begin;                        // +0x04
    MDWorkListItem** m_end;                          // +0x08
};

// ComPlus*MetaData_t: what the dictionary at 0x10a8a640 remembers per symbol
class ImportScopeMetaData {
public:
    void* m_import;                                  // +0x00 IMetaDataImport*
    class ImportAssemblyMetaData* m_asm;             // +0x04
    unsigned long m_count;                           // +0x08
    unsigned long m_cap;                             // +0x0c
    void* m_array;                                   // +0x10
    unsigned long m_mdFile;                          // +0x14
    unsigned long m_unk18;
    ImportScopeMetaData* m_next;                     // +0x1c
    ImportScopeMetaData();                           // 0x10a681d0
};
C1_SIZE(ImportScopeMetaData, 0x20);

extern unsigned long gMetaDataDefaultScope;                                                 // 0x10a8b2b4
class ImportAssemblyMetaData {
public:
    Filename* m_file;                                // +0x00
    unsigned long m_unk04, m_unk08;
    ImportScopeMetaData* m_scope;                    // +0x0c first scope of the assembly
    unsigned long m_def10;                           // +0x10
    unsigned long m_def14;                           // +0x14
    void* m_pAssembly;                               // +0x18 IUnknown* from ALink::ImportFile
    ImportAssemblyMetaData* m_next;                  // +0x1c
    unsigned long m_nScopes;                         // +0x20 count of scopes (set to 1 for the module itself)
    unsigned long m_mdAssembly;                      // +0x24
    unsigned long m_tkScope;                         // +0x28 resolution-scope token for TypeRefs
    const void* m_hash;                              // +0x2c
    unsigned long m_cbHash;                          // +0x30
    unsigned char m_unk34[0x0c];
};
C1_SIZE(ImportAssemblyMetaData, 0x40);

class AssemblyManager {                              // 0x10a8b2d4
public:
    ImportAssemblyMetaData* m_head;                  // +0x00 list head
    ImportAssemblyMetaData* m_mscorlib;              // +0x04 0x10a8b2d8
    ImportAssemblyMetaData* m_visualC;               // +0x08 0x10a8b2dc
    ImportAssemblyMetaData* m_module;                // +0x0c 0x10a8b2e0 the assembly being built
    void AddAssembly(ImportAssemblyMetaData* a);                                            // 0x10a67b70
    void ReopenAssembly(ImportAssemblyMetaData* a);                                         // 0x10a67b90
    void InvalidateEmitTokensForPchUse();                                                   // 0x10a67c40
};
extern AssemblyManager assemblyMgr;                                                         // 0x10a8b2d4

struct ComPlusMetaData_t {                           // 12 bytes
    unsigned long m_token;                           // +0x00 (0 until emitted)
    ImportScopeMetaData* m_scope;                    // +0x04 scope the token is valid in
    unsigned long m_unk08;
};
class ComPlusTagMetaData_t : public ComPlusMetaData_t {          // 0x1c bytes
public:
    unsigned long m_tokDef;                          // +0x0c
    unsigned long m_flags;                           // +0x10 low 3 bits layout kind, 0x40
    unsigned long m_cbClass;                         // +0x14
    unsigned long m_pack;                            // +0x18
};
class ComPlusMemberMetaData_t : public ComPlusMetaData_t {        // 0x10 bytes
public:
    unsigned long m_tokRef;                          // +0x0c
};
class ComPlusTokenMetaData_t : public ComPlusMetaData_t {         // vptr, then the 12 bytes
public:
    virtual void UpdateEmitTokenForPchUse() = 0;
};
enum INTRIN { INTRIN_va_start = 0xdc, INTRIN_va_arg = 0xdd, INTRIN_va_end = 0xde };
class ComPlusArgIteratorTokenSymMetaData_t : public ComPlusTokenMetaData_t {      // 0x14
public:
    INTRIN m_intrin;                                 // +0x10
    virtual void UpdateEmitTokenForPchUse();                                                // 0x10a67cf0
};
class ComPlusTypeTokenSymMetaData_t : public ComPlusTokenMetaData_t {              // 0x14
public:
    Type_t const* m_type;                            // +0x10
    virtual void UpdateEmitTokenForPchUse();                                                // 0x10a67d00
};
class ComPlusVarargCallSiteMetaData_t : public ComPlusTokenMetaData_t {            // 0x18
public:
    Symbol_t* m_sym;                                 // +0x10
    s_tree* m_args;                                  // +0x14
    virtual void UpdateEmitTokenForPchUse();                                                // 0x10a67d30
};
class ComPlusFuncPtrCallMetaData_t : public ComPlusTokenMetaData_t {               // 0x18
public:
    Type_t const* m_type;                            // +0x10
    s_tree* m_args;                                  // +0x14
    virtual void UpdateEmitTokenForPchUse();                                                // 0x10a67db0
};
// the unused-name variants share their update code (ICF) with the above; ComPlusMemberMetaData_t/ComPlusTagMetaData_t
// are stored in the same dictionary through ComPlusMetaData_t*.

// ---------------------------------------------------------------------------------------------------- dictionaries
// DictionaryNoMoveToFront<K, V, DictionaryBucket<K, V, &BucketEq<K>, &GenericHash>, &GenericHash>: chained hash table,
// {+0 lifetime, +4 bucket count, +8 bucket array}. Pointer keys hash to key * 0x19660d + 0x3c6ef35f; others go
// through GenericHash over the key's bytes first.
unsigned int __fastcall GenericHash(char const* p, unsigned int cb);                        // dict.obj
template<class T> bool __fastcall BucketEq(T a, T b) { return a == b; }
template<class K, class V, bool (__fastcall* EQ)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket {
    DictionaryBucket* m_next;                        // +0x00
    K m_key;                                         // +0x04
    V m_value;                                       // +0x08
};
template<class K> struct DictKeyHash {
    static unsigned int get(K k, unsigned int (__fastcall* H)(char const*, unsigned int))
    { return H((char const*)&k, sizeof(K)); }
};
template<class T> struct DictKeyHash<T*> {
    static unsigned int get(T* k, unsigned int (__fastcall*)(char const*, unsigned int)) { return (unsigned int)k; }
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront {
public:
    typedef B bucket_t;
    lifetime_e m_life;                               // +0x00
    unsigned int m_nBuckets;                         // +0x04
    B** m_buckets;                                   // +0x08
    B* FindBucket(K key, bool fCreate)
    {
        unsigned int h = DictKeyHash<K>::get(key, H) * 0x19660d + 0x3c6ef35f;
        unsigned int i = h % m_nBuckets;
        for (B* b = m_buckets[i]; b; b = b->m_next)
            if (b->m_key == key)
                return b;
        if (fCreate) {
            B* b = (B*)HeapManager::ActiveHeaps[m_life].AllocEven(sizeof(B));
            if (b) {
                b->m_key = key;
                b->m_next = m_buckets[i];
                m_buckets[i] = b;
            }
            return b;
        }
        return 0;
    }
    V Lookup(K key)
    {
        B* b = FindBucket(key, false);
        return b ? b->m_value : (V)0;
    }
};
template<class D, int N, int M> D* __fastcall dict_new(lifetime_e life)
{
    D* d = (D*)HeapManager::ActiveHeaps[life].AllocEven(sizeof(D));
    if (d) {
        d->m_nBuckets = N;
        d->m_life = life;
        d->m_buckets = (typename D::bucket_t**)HeapManager::ActiveHeaps[life].AllocEven(N * 4 + 0);
    }
    return d;
}

// ---------------------------------------------------------------------------------------------------- buffers
class Buffer {
public:
    unsigned char* m_base;                           // +0x00
    unsigned char* m_cur;                            // +0x04 end of the data written
    unsigned char m_unk08[0x1c];
    int Append(unsigned char* pb, long cb, unsigned char** ppOut);                          // 0x10a0e260
};
class TextBuffer : public Buffer {
public:
    TextBuffer(lifetime_e life, long cb);                                                   // 0x10a0e700
};
template<class T, int A, int B> class NameBuffer_t;
class CScratchBuffer {
public:
    unsigned char m_unk0[8];
    void* m_pBase;                                   // +0x08 reserved region, released at exit
    unsigned char m_unkc;
    bool m_fCreated;                                 // +0x0d
private:
    template<class T, int A, int B> friend class NameBuffer_t;
    static CScratchBuffer** m_buffers;               // 0x10a9c7b0
};
// the scratch buffer CombineNamespaceAndTypeName builds names in (0x10abc680)
template<class T, int A, int B> class NameBuffer_t {
public:
    T* m_p;                                          // +0x00
    CScratchBuffer m_scratch;                        // +0x04
    ~NameBuffer_t();                                                                        // 0x10a63dd0
    void Release();                                                                         // 0x10a67e10
};
static NameBuffer_t<unsigned short, 1024, 65536> s_nameBuf;                                 // 0x10abc680

// ---------------------------------------------------------------------------------------------------- FastMap
template<class K, class V> class FastMap {
public:
    struct Tree {
        Tree* m_left;                                // +0x00
        Tree* m_right;                               // +0x04
        K m_key;                                     // +0x08
        V m_value;                                   // +0x0c
    };
    bool insert(K const& key, V const& value);                                              // 0x10a67f00
    Tree* m_root;                                    // +0x00 (0x10abc750 as mdEmitter's member)
    lifetime_e m_life;                               // +0x04
    friend class MetaDataEmitter;                    // DefineCompilerCustomMetaData calls splay() directly
protected:
    bool insert(Tree* t);                                                                    // 0x10a68020
    bool splay(K const& key) const;                                                          // 0x10a680a0
};

// ---------------------------------------------------------------------------------------------------- CorSigEncode
enum CorElementType {
    ELEMENT_TYPE_END = 0, ELEMENT_TYPE_VOID = 1, ELEMENT_TYPE_BOOLEAN = 2, ELEMENT_TYPE_CHAR = 3,
    ELEMENT_TYPE_I1 = 4, ELEMENT_TYPE_U1 = 5, ELEMENT_TYPE_I2 = 6, ELEMENT_TYPE_U2 = 7, ELEMENT_TYPE_I4 = 8,
    ELEMENT_TYPE_U4 = 9, ELEMENT_TYPE_I8 = 10, ELEMENT_TYPE_U8 = 11, ELEMENT_TYPE_R4 = 12, ELEMENT_TYPE_R8 = 13,
    ELEMENT_TYPE_STRING = 14, ELEMENT_TYPE_PTR = 15, ELEMENT_TYPE_BYREF = 16, ELEMENT_TYPE_CLASS = 0x11,
    ELEMENT_TYPE_FNPTR = 0x1b, ELEMENT_TYPE_CMOD_REQD = 0x1f, ELEMENT_TYPE_CMOD_OPT = 0x20,
    ELEMENT_TYPE_SENTINEL = 0x41
};
class CorSigEncode {                                 // 0x24 bytes [C 0x10a3c700 ctor in toil.obj]
    LTCG_ROOTS;
public:
    enum Kind_t { Kind_Def = 0, Kind_Ref = 1, Kind_Field = 2 };
    unsigned char* m_buf;                            // +0x00 signature bytes (LIFE_3 heap)
    unsigned char* m_cur;                            // +0x04 write position
    unsigned long m_len;                             // +0x08 bytes written
    unsigned long m_cap;                             // +0x0c capacity (0x80 at first, doubles)
    unsigned long m_nParams;                         // +0x10 parameter count of the last function encoded
    Kind_t m_kind;                                   // +0x14
    Id_t* m_arrayId;                                 // +0x18 name of the array being encoded (CheckEncodeArrayDim)
    Symbol_t* m_func;                                // +0x1c function being encoded
    bool m_f20;                                      // +0x20
    bool m_f21;                                      // +0x21
    bool m_f22;                                      // +0x22
    CorSigEncode(Kind_t kind);                                                              // 0x10a3c700 (toil.obj)
    void CheckEncodeArrayDim(Symbol_t* sym);                                                // 0x10a64050
    CorElementType GetPrimitiveElementType(Type_t const* t);                                // 0x10a640b0
    bool EncodeType(Type_t const* t);                                                       // 0x10a641c0
    bool EncodeFunction(Symbol_t* sym, Type_t const* fnType, s_tree* args);                 // 0x10a647b0
    void EncodeToken(unsigned int tok);                                                     // 0x10a682e0
    void EncodeElementType(CorElementType e);                                               // 0x10a683c0
    // one byte appended (the pattern Grow-if-full, store, advance that is inlined everywhere)
    void Put(unsigned char b)
    {
        if (m_cap == m_len)
            Grow();
        *m_cur = b;
        m_len++;
        m_cur++;
    }
private:
    bool EncodeConstOrVolatileIfNeeded(Type_t const* t);                                    // 0x10a64550
    bool EncodeEmptyShellMultiByteTypeRef(Type_t const* t, Id_t* id);                       // 0x10a646a0
    bool EncodeEmptyShellMultiByte(Type_t const* t, Id_t* id);                              // 0x10a64700
    bool EncodeSimplePointer(Type_t const* t);                                              // 0x10a64770
    void Grow();                                                                             // 0x10a68210
};
unsigned long __fastcall CorSigCompressData(unsigned long v, void* pb);                     // 0x10a68280
unsigned long __fastcall CorSigCompressToken(unsigned int tok, void* pb);                   // 0x10a68310

// ---------------------------------------------------------------------------------------------------- MetaDataEmitter
struct BuiltInAttributes {                           // a one-argument built-in custom attribute (passed by value)
    int m_fString;                                   // 0: m_value is an int (I4); else a char* (STRING)
    void* m_value;
};
class MetaDataEmitter {
    LTCG_ROOTS;
public:
    unsigned int m_unk00;                           // +0x00
    unsigned int m_mdModule;                        // +0x04
    unsigned int m_mdAssembly;                      // +0x08
    void* m_pTypeNameFactory;                        // +0x0c ITypeNameFactory*
    HMODULE m_hALink;                                // +0x10 alink.dll
    void* m_pALink;                                  // +0x14 IALink*
    void* m_pDispenser;                              // +0x18 IMetaDataDispenserEx*
    void* m_pEmit;                                   // +0x1c IMetaDataEmit*
    void* m_pImport;                                 // +0x20 IMetaDataImport*
    void* m_pAsmEmit;                                // +0x24 IMetaDataAssemblyEmit*
    unsigned int m_tokCm28;                         // +0x28 custom-modifier / attribute type tokens, filled on demand
    unsigned int m_tokIsVolatile;                   // +0x2c
    unsigned int m_tokCm30;                         // +0x30
    unsigned int m_tok34, m_tok38, m_tok3c, m_tok40;
    unsigned int m_tokCm44;                         // +0x44
    unsigned int m_tok48;
    unsigned int m_tokDecoratedName;                // +0x4c ?
    unsigned int m_tokCa50, m_tokCa54, m_tokCa58, m_tokCa5c;
    unsigned int m_tokCallConv[5];                  // +0x60 [1..4]: cdecl fastcall stdcall thiscall type refs
    unsigned int m_unk74[3];
    unsigned int m_tok80, m_tok84, m_tok88;
    unsigned int m_tokCm8c;                         // +0x8c
    unsigned int m_tok90, m_tok94, m_tok98, m_tok9c;
    bool m_fInitialized;                             // +0xa0
    unsigned char m_unkA1[0x17];
    FastMap<unsigned int, unsigned int> m_doneTokens;    // +0xb8 tokens already given a decorated-name attribute

    MetaDataEmitter();                                                                      // 0x10a64b50
    void InitializeCustomModifier(Id_t* idVC, Id_t* idSys, unsigned int* pTok);             // 0x10a64cc0
    void InitializeCustomAttribute(Id_t* idVC, Id_t* idSys, unsigned int* pTok);            // 0x10a64e00
    long GetAssemblyInfo(ImportAssemblyMetaData* a);                                        // 0x10a65030
    long ImportFile(ImportAssemblyMetaData* a);                                             // 0x10a650d0
    void InitializeTypeRefTokens();                                                         // 0x10a65130
    void ImportSpecialFile(unsigned char* name);                                            // 0x10a65270
    void Initialize();                                                                      // 0x10a65360
    void Release();                                                                         // 0x10a65910
    void EmitCustomBlob(int* const types, void** const values, unsigned int n, bool, bool, TextBuffer* buf);   // 0x10a65990
    unsigned short* GetSymbolNameInMetadata(Symbol_t* sym, bool fDefine, bool fUnused);     // 0x10a65c10
    void DefineCompilerCustomMetaData(Symbol_t* sym, unsigned int tok);                     // 0x10a65e50
    Symbol_t* GetArbMultibyteTagForType(Id_t* id, Type_t const* t, bool fDefine);           // 0x10a661b0
    unsigned int DefineTypeRefByName(Symbol_t* tag);                                        // 0x10a662d0
    unsigned int GetEmitTokenForTag(Symbol_t* tag);                                         // 0x10a66350
    unsigned int GetEmitTokenForMember(Symbol_t* sym);                                      // 0x10a66420
    unsigned int GetEmitTokenForTokenSym(Symbol_t* sym);                                    // 0x10a66630
    void DefineClassMetadata(Symbol_t* tag);                                                // 0x10a66690
    void SetClassLayout(Symbol_t* tag);                                                     // 0x10a668e0
    void DefineMemberMetadata(Symbol_t* sym, Symbol_t* pClass);                             // 0x10a66960
    void DefineMethodParameters(Symbol_t* sym, CorSigEncode& enc, unsigned int tokMethod, bool fVarargs);   // 0x10a66c80
    bool NewTokenSymbol(Id_t* id, Symbol_t** ppSym);                                        // 0x10a66e20
    unsigned int GetArgIteratorMemberRef(INTRIN which);                                     // 0x10a67030
    Symbol_t* GetArgIteratorTokenSym(INTRIN which);                                         // 0x10a670e0
    unsigned int GetTokenFromFEtype(Type_t const* t);                                       // 0x10a671c0
    Symbol_t* GetTokenSymFor_va_arg(Type_t const* t);                                       // 0x10a67310
    Symbol_t* GetTokenSymForVarargCall(Symbol_t* sym, s_tree* args);                        // 0x10a674a0
    Symbol_t* GetTokenSymForFuncPtrCall(Type_t const* t, s_tree* args);                     // 0x10a675b0
    void SaveMetadata();                                                                    // 0x10a67660
    unsigned int GetMemberRefForDecoratedNameAttribute();                                   // 0x10a67cc0
private:
    void InternalRelease();                                                                 // 0x10a65850
    void CreateBuiltInCustomAttributeBlob(BuiltInAttributes ba, void*& pBlob, unsigned long& cb);   // 0x10a65b50
    unsigned int GetEmitTokenForMemberWorker(Symbol_t* sym);                                // 0x10a66480
};
C1_AT(MetaDataEmitter, m_doneTokens, 0xb8);
extern MetaDataEmitter mdEmitter;                                                           // 0x10abc698

// ---------------------------------------------------------------------------------------------------- free functions
typedef DictionaryNoMoveToFront<Symbol_t*, ComPlusMetaData_t*,
    DictionaryBucket<Symbol_t*, ComPlusMetaData_t*, &BucketEq<Symbol_t*>, &GenericHash>, &GenericHash> SymMetaDict;
typedef DictionaryNoMoveToFront<Type_t const*, Symbol_t*,
    DictionaryBucket<Type_t const*, Symbol_t*, &BucketEq<Type_t const*>, &GenericHash>, &GenericHash> TypeTagDict;
typedef DictionaryNoMoveToFront<unsigned short, Id_t*,
    DictionaryBucket<unsigned short, Id_t*, &BucketEq<unsigned short>, &GenericHash>, &GenericHash> NativeIdDict;
typedef DictionaryNoMoveToFront<Symbol_t*, unsigned long,
    DictionaryBucket<Symbol_t*, unsigned long, &BucketEq<Symbol_t*>, &GenericHash>, &GenericHash> VarargCodeDict;

char* __fastcall GetTagMetaDataNameA(Symbol_t* tag);                                        // 0x10a63e10
void __fastcall TruncateName(unsigned short* name, unsigned int cch, bool fError);          // 0x10a63ea0
unsigned short* __fastcall CombineNamespaceAndTypeName(unsigned short const* ns, unsigned short const* name, bool fError);   // 0x10a63fb0
unsigned short* __fastcall CombineNamespaceAndTypeNameForAttribute(bool fSystem, unsigned short const* nsSys,
    Id_t* idSys, unsigned short const* nsVC, Id_t* idVC);                                    // 0x10a64be0
void __fastcall Encode_va_method(int which, CorSigEncode& enc);                             // 0x10a66e80
unsigned long __fastcall GetVarargFuncTokenCode(Symbol_t* sym);                             // 0x10a673b0
Type_t const* __fastcall SynthesizeFuncTypeFromArgs(Type_t const* fn, s_tree* args);        // 0x10a67420
void __fastcall AssociatedComPlusMetaDataWithSymbol(Symbol_t* sym, ComPlusMetaData_t* md);  // 0x10a67720
ComPlusMemberMetaData_t* __fastcall GetComPlusMetaDataForMember(Symbol_t* sym);             // 0x10a67740 (ICF)
ComPlusTagMetaData_t* __fastcall GetComPlusMetaDataForTag(Symbol_t* sym);                   // 0x10a67740 (ICF)
unsigned char* __fastcall SearchForDLL(unsigned char* name, bool fFlag);                    // 0x10a67780
void __fastcall InitializeNativeToManagedIdsDict();                                         // 0x10a679a0

// globals (addresses in comments)
extern SymMetaDict* pComPlusDict;                                                           // 0x10a8a640
extern TypeTagDict* pTypeTagDict;                                                           // 0x10a8a648
extern VarargCodeDict* pVarargCodeDict;                                                     // 0x10a8a63c
extern NativeIdDict* pNativeToManagedIds;                                                   // 0x10a8ad60
extern unsigned long gVarargTokenCounter;                                                   // 0x10a8b2d0
extern Id_t* CLRIds[];                                                                      // 0x10a8ad74 well-known names
#define CLRID(va) CLRIds[((va) - 0x10a8ad74) / 4]
extern Type_t const* gTypeVoid;                                                             // 0x10a8a5c0
extern Type_t const* gTypeVarargFn;                                                         // 0x10a8a5bc
extern Type_t const* gTypeWchar;                                                            // 0x10a8a570
extern Type_t const* gTypeInt;                                                              // 0x10a8a584
extern Type_t const* gTypeDouble;                                                           // 0x10a8a57c
struct PchC_s {
    unsigned char m_unk00[4];
    bool m_f04;                                      // +0x04
    bool m_f08;                                      // +0x08
    unsigned char m_unk09[0x0b];
    bool m_fParamNames;                              // +0x14 emit method parameter names / tag attributes
    unsigned char m_unk15[0x25];
    bool m_f3a;                                      // +0x3a
    unsigned char m_unk3b[4];
    bool m_fNoCLRSupport;                            // +0x3f
    bool m_f40;                                      // +0x40 skip the CLR system directory
    bool m_f41;                                      // +0x41 skip mscorlib import
    unsigned char m_unk42[5];
    bool m_f47;                                      // +0x47
};
extern PchC_s PchC;                                                                  // 0x10a8b2e8
extern bool PchUFlag;                                                                       // 0x10a8a4e2
extern bool PchFileCreated;                                                                 // 0x10a8bcbb
extern bool PchMustCreate;                                                                  // 0x10a8bccc
extern bool SupportManagedCRT_dont_use;                                                     // 0x10a8bcd0
extern bool Cmd_BuildingMSVCDll;                                                            // 0x10a8bce7
extern bool everettRuntime;                                                                 // 0x10a89816
extern char* OutFil;                                                                        // 0x10a8bcfc
extern char* Path_chars;                                                                    // 0x10a8bd20
extern char* Basename;                                                                      // 0x10a8bd28
extern char* Input_file;                                                                    // 0x10ab5ef0
extern char* szFoName;                                                                      // 0x10a8bd00
extern int Comment_type;                                                                    // 0x10a8bddc
extern unsigned char* Comment_string;                                                       // 0x10a8bde0
extern int Nerrors;                                                                         // 0x10ab5ec0
extern Symbol_t* Current_function;                                                          // 0x10ab5f40
extern int* CLRVersion;                                                                     // 0x10ab99e8 (four ints)
extern unsigned int ZgFlags;                                                                // 0x10a8a3b0
extern int zgDepth;                                                                         // 0x10a8a3c8

// other modules (declared where this module calls them)
unsigned int __fastcall AllocateZGbuffer();                                                 // 0x10a46700
void __fastcall ZgClassName(unsigned int h, Symbol_t* tag);                                 // 0x10a45bf0
char* __fastcall RedeemZG(unsigned int h);                                                  // 0x10a46920
void __fastcall DeallocZG(unsigned int h);                                                  // 0x10a46830
void __fastcall DeallocAllZGbuffs();                                                        // 0x10a46880
char* __fastcall WToUTF8(unsigned short const* s, lifetime_e life);                         // 0x10a09200
unsigned short* __fastcall UTF8ToW(char const* s, lifetime_e life);                         // 0x10a09380
bool __cdecl warning(int level, int number, ...);                                           // 0x10a50aa0
Id_t* __fastcall GetIdForString(char const* s);                                             // 0x10a06de0
Id_t* __fastcall GetIdForTypeDname(Type_t const* t, char const* dname, bool f);             // 0x10a2de30
bool __fastcall TypesAreEqualFullCheck(Type_t const* a, Type_t const* b);                   // 0x10a44220
int __fastcall CountRightNodes(s_tree* t);                                                  // 0x10a431b0
Type_t const* __fastcall GetTypeForIntegralPromotion(Type_t const* t);                     // 0x10a3eb70
s_flist* __fastcall hash_flist(s_flist* fl);                                                // 0x10a43da0
Type_t const* __fastcall hash_type(Type_t* t);                                              // 0x10a43640
Symbol_t* __fastcall DefaultSymbol(spId_t id, unsigned char kind, lifetime_e life);         // 0x10a2a240
Symbol_t* __fastcall DefinePartialTag(Id_t* id, unsigned short kind,
    void (SymbolTableManager_t::* const* pmfEnter)(Symbol_t*) const, unsigned char f);      // 0x10a24b10
char* __fastcall szDname(Symbol_t* sym, Symbol_t* sym2);                                    // 0x10a2c630
unsigned short __fastcall CanonModifiers(unsigned short a, unsigned short b);               // 0x10a2a150
int __fastcall CheckFileAtPath(unsigned char* out, unsigned char* name, bool a, bool b, unsigned char* c,
    unsigned int cb, bool d);                                                               // 0x10a161c0
int __fastcall in_standard(unsigned char* name, bool a, unsigned char* b, unsigned int c, bool d, bool e);   // 0x10a164f0
bool __fastcall SearchAlongEnvVar(char const* name, char const* env, char* out, unsigned int cb);   // 0x10a165f0
char* __fastcall FullPath(char* dst, char const* src, unsigned int cb);                     // 0x10a09070
enum PRAGMA_TYPE { PRAGMA_COMMENT = 0 };
void __fastcall op_pragma(PRAGMA_TYPE t);                                                   // 0x10a3d2a0
template<int N> int sprintf(char (&buf)[N], char const* fmt, ...);                          // p0macros.obj
extern "C" int __cdecl _snprintf_s(char*, size_t, size_t, const char*, ...);

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------- data
SymMetaDict* pComPlusDict;                                                                  // 0x10a8a640
TypeTagDict* pTypeTagDict;                                                                  // 0x10a8a648
VarargCodeDict* pVarargCodeDict;                                                            // 0x10a8a63c
NativeIdDict* pNativeToManagedIds;                                                          // 0x10a8ad60
unsigned long gVarargTokenCounter;                                                          // 0x10a8b2d0
static int s_unnamedGlobalCounter;                                                          // 0x10a8cb68

#define ENC_TOKEN_OK(t) (((t) & 0xffffff) != 0)

// the UTF-8 -> UTF-16 conversion that is inlined at every call site: a LIFE_3-heap-sized buffer and UTF8ToUnicodeCch
static __forceinline unsigned short* Utf8ToHeapWide(unsigned char const* s)
{
    unsigned int cch = (unsigned int)strlen((char const*)s) + 1;
    unsigned short* w = (unsigned short*)HeapManager::ActiveHeaps[LIFE_3].AllocEven(cch * 2 + 3 & ~3u);
    UTF8ToUnicodeCch(s, cch, (wchar_t*)w, cch);
    return w;
}

// @ 0x10a63dd0
template<class T, int A, int B> NameBuffer_t<T, A, B>::~NameBuffer_t()
{
    if (m_scratch.m_fCreated) {
        m_scratch.m_fCreated = false;
        int i = 0;
        while (CScratchBuffer::m_buffers[i] != &m_scratch)
            i++;
        CScratchBuffer::m_buffers[i] = 0;
        VirtualFree(m_scratch.m_pBase, 0, MEM_RELEASE);
    }
}

// @ 0x10a63e10
// regs: tag eax
char* __fastcall GetTagMetaDataNameA(Symbol_t* tag)
{
    zgDepth++;
    ZgFlags |= 0x1001;
    unsigned int h = AllocateZGbuffer();
    bool fSet = false;
    if ((unsigned char)tag->m_flags2e > 1 && Current_function == 0) {
        for (AttrNode* n = tag->m_attrs; n; n = n->m_next) {
            if (n->m_kind == 3) {
                Current_function = (Symbol_t*)n->m_value;
                fSet = true;
                break;
            }
        }
    }
    ZgClassName(h, tag);
    if (fSet)
        Current_function = 0;
    char* p = RedeemZG(h);
    DeallocZG(h);
    ZgFlags &= 0xffffeffe;
    DeallocAllZGbuffs();
    return p;
}

// @ 0x10a63ea0
// A name that is too long for metadata: keep the head and put a hash of the whole name at the end.
void __fastcall TruncateName(unsigned short* name, unsigned int cch, bool fError)
{
    char* utf8 = WToUTF8(name, LIFE_3);
    if (!fError)
        warning(4, 0x218, utf8, 0x400, name);
    else
        error((ErrorNumber)0xc6c);
    unsigned long sig = SigForPbCb((unsigned char const*)utf8, (unsigned long)strlen(utf8), 0);
    static const char hex[] = "0123456789abcdef";
    unsigned short* p = name + 0x3f7;
    for (int shift = 28; shift >= 0; shift -= 4)
        *p++ = (unsigned short)hex[(sig >> shift) & 0xf];
    *p = 0;
}

// @ 0x10a63fb0
unsigned short* __fastcall CombineNamespaceAndTypeName(unsigned short const* ns, unsigned short const* name, bool fError)
{
    unsigned short* buf = s_nameBuf.m_p;
    buf[0] = 0;
    unsigned short* p = buf;
    if (ns) {
        unsigned int n = 0;
        while (ns[n])
            n++;
        memcpy(buf, ns, n * 2);
        buf[n] = '.';
        p = buf + n + 1;
    }
    unsigned int n = 0;
    while (name[n])
        n++;
    memcpy(p, name, (n + 1) * 2);
    unsigned int len = 0;
    while (buf[len])
        len++;
    if (len >= 0x400)
        TruncateName(buf, len, fError);
    return buf;
}

// @ 0x10a64050
// regs: sym eax, this edx
void CorSigEncode::CheckEncodeArrayDim(Symbol_t* sym)
{
    if (PchC.m_fNoCLRSupport && sym->kind() == 10 && (sym->m_type->m_flags & 0x10f) == 0x103) {
        int sc = ((int)sym->m_flags20 << 29) >> 29;
        if ((sc == 1 || sc == 2) && !(*((unsigned char const*)sym + 0x26) & 0x10) && !(sym->m_b1 & 0x40)) {
            m_arrayId = sym->m_name;
            m_f22 = (sym->m_flags20 & 7) != 1;
        }
    }
}

// @ 0x10a640b0
// regs: t eax
CorElementType CorSigEncode::GetPrimitiveElementType(Type_t const* t)
{
    unsigned int f = t->m_flags;
    if (!(f & 0x10)) {
        if (f & 0x20)
            return (CorElementType)((f != 0x26) + ELEMENT_TYPE_R4);
        if (f & 0x200)
            return ELEMENT_TYPE_CLASS;
        return (CorElementType)((-(int)((f >> 6) & 1) & 0xfffffff2) + ELEMENT_TYPE_PTR);
    }
    switch (f & 0xffffdfff) {                        // jump tables at 0x10a64184 and 0x10a6419c
    case 0x10:
        return ELEMENT_TYPE_BOOLEAN;
    case 0x11:
    case 0x16:
    case 0x4011:                                     // the char types: signed unless /J-style plain-char is unsigned
        if (!((f >> 14) & 1) && (PchC.m_f04 || !PchC.m_f08 || ((f >> 13) & 1)))
            return ELEMENT_TYPE_I1;
        return ELEMENT_TYPE_U1;
    case 0x12:
        return ELEMENT_TYPE_I2;
    case 0x13:
    case 0x14:
        return ELEMENT_TYPE_I4;
    case 0x15:
        return ELEMENT_TYPE_CHAR;
    case 0x17:
    case 0x4012:
        return ELEMENT_TYPE_U2;
    case 0x18:
    case 0x4013:
    case 0x4014:
        return ELEMENT_TYPE_U4;
    case 0x19:
        return ELEMENT_TYPE_I8;
    case 0x4019:
        return ELEMENT_TYPE_U8;
    }
    return ELEMENT_TYPE_END;
}

// @ 0x10a641c0
bool CorSigEncode::EncodeType(Type_t const* t)
{
    EncodeConstOrVolatileIfNeeded(t);
    for (;;) {
        unsigned int f = t->m_flags;
        if (!(f & 0x100)) {                          // not a derived type
            if ((f & 0x400) || (f & 0x200)) {        // class/struct/union or enum
                Symbol_t* tag = t->m_tag;
                if (!((tag->m_type->m_flags >> 9) & 1)) {
                    unsigned int tok = mdEmitter.GetEmitTokenForTag(tag);
                    Put(ELEMENT_TYPE_CLASS);
                    if (m_cap - m_len < 4)
                        Grow();
                    unsigned long n = CorSigCompressToken(tok, m_cur);
                    m_len += n;
                    m_cur += n;
                    return true;
                }
                Put(ELEMENT_TYPE_I4);                // an enum: its underlying int
                return true;
            }
            if ((f & 0x1f) == 0x14 || (f & 0x28) == 0x28) {
                Put(ELEMENT_TYPE_CMOD_OPT);
                if (!ENC_TOKEN_OK(mdEmitter.m_tokCm30))
                    mdEmitter.InitializeCustomModifier(CLRID(0x10a8adec), CLRID(0x10a8adf0), &mdEmitter.m_tokCm30);
                unsigned int tok = mdEmitter.m_tokCm30;
                if (m_cap - m_len < 4)
                    Grow();
                unsigned long n = CorSigCompressToken(tok, m_cur);
                m_len += n;
                m_cur += n;
            } else if ((f & 0x1fff) == 0x11 && !((f >> 14) & 1) && !((f >> 13) & 1)) {
                EncodeElementType(ELEMENT_TYPE_CMOD_OPT);
                if (!ENC_TOKEN_OK(mdEmitter.m_tokCm44))
                    mdEmitter.InitializeCustomModifier(CLRID(0x10a8adf4), CLRID(0x10a8adf8), &mdEmitter.m_tokCm44);
                EncodeToken(mdEmitter.m_tokCm44);
            }
            CorElementType e = GetPrimitiveElementType(t);
            if (e != ELEMENT_TYPE_END) {
                Put((unsigned char)e);
                return true;
            }
            return false;
        }
        switch (f & 0x10f) {
        case 0x103:                                  // array
            if (m_arrayId) {
                Type_t const* sub = t->updateArraySubscript(0);
                Id_t* id = GetIdForTypeDname(sub, 0, false);
                m_arrayId = 0;
                if (!m_f22)
                    return EncodeEmptyShellMultiByteTypeRef(t, id);
                return EncodeEmptyShellMultiByte(t, id);
            }
            break;
        case 0x106:                                  // function
            EncodeElementType(ELEMENT_TYPE_FNPTR);
            return EncodeFunction(0, t->m_next, 0);
        case 0x10a:
        case 0x10e:
            if (!PchC.m_f3a /* DAT_10a8b32f */ ) {
                unsigned long expect;
                if ((t->m_flags & 0x10f) == 0x10a)
                    expect = 4;
                else
                    expect = (-(int)((t->m_flags2 & 0x200) != 0) & 4) + 4;
                if (t->getSizeofAllocation() == expect) {
                    if ((t->m_flags & 0x10f) != 0x10e) {
                        m_f20 = false;
                        return EncodeSimplePointer(t);
                    }
                    EncodeElementType(ELEMENT_TYPE_FNPTR);
                    return EncodeFunction(0, t->m_next, 0);
                }
            }
            break;
        default:                                     // a pointer: PTR, then the pointee
            Put(ELEMENT_TYPE_PTR);
            t = t->m_next;
            EncodeConstOrVolatileIfNeeded(t);
            continue;
        }
        Id_t* id = GetIdForTypeDname(t, 0, false);
        return EncodeEmptyShellMultiByte(t, id);
    }
}

// @ 0x10a64550
// regs: this eax, t ebx
bool CorSigEncode::EncodeConstOrVolatileIfNeeded(Type_t const* t)
{
    unsigned int f = t->m_flags;
    Type_t const* base = t;
    if ((f & 0x10f) == 0x103)
        base = t->m_next->getFirstNonArrayType();
    if (((base->m_flags2 >> 5) & 1) ||
        ((f & 0x100) && ((f & 0x10f) == 0x106 || (f & 0x10f) == 0x102) && f == 0x8102)) {
        Put(ELEMENT_TYPE_CMOD_OPT);
        if (!ENC_TOKEN_OK(mdEmitter.m_tokCm28))
            mdEmitter.InitializeCustomModifier(CLRID(0x10a8addc), CLRID(0x10a8ade0), &mdEmitter.m_tokCm28);
        unsigned int tok = mdEmitter.m_tokCm28;
        if (m_cap - m_len < 4)
            Grow();
        unsigned long n = CorSigCompressToken(tok, m_cur);
        m_len += n;
        m_cur += n;
    }
    base = t;
    if ((t->m_flags & 0x10f) == 0x103)
        base = t->m_next->getFirstNonArrayType();
    if ((base->m_flags2 >> 6) & 1) {
        Put(ELEMENT_TYPE_CMOD_REQD);
        unsigned int tok = mdEmitter.m_tokIsVolatile;
        if (m_cap - m_len < 4)
            Grow();
        unsigned long n = CorSigCompressToken(tok, m_cur);
        m_len += n;
        m_cur += n;
    }
    return true;
}

// @ 0x10a646a0
// regs: this edx
bool CorSigEncode::EncodeEmptyShellMultiByteTypeRef(Type_t const* t, Id_t* id)
{
    Symbol_t* tag = mdEmitter.GetArbMultibyteTagForType(id, t, false);
    Put(ELEMENT_TYPE_CLASS);
    unsigned int tok = mdEmitter.DefineTypeRefByName(tag);
    if (m_cap - m_len < 4)
        Grow();
    unsigned long n = CorSigCompressToken(tok, m_cur);
    m_len += n;
    m_cur += n;
    return true;
}

// @ 0x10a64700
// regs: this edx
bool CorSigEncode::EncodeEmptyShellMultiByte(Type_t const* t, Id_t* id)
{
    Symbol_t* tag = mdEmitter.GetArbMultibyteTagForType(id, t, true);
    Put(ELEMENT_TYPE_CLASS);
    unsigned int tok = mdEmitter.GetEmitTokenForTag(tag);
    if (m_cap - m_len < 4)
        Grow();
    unsigned long n = CorSigCompressToken(tok, m_cur);
    m_len += n;
    m_cur += n;
    return true;
}

// @ 0x10a64770
// regs: this eax
bool CorSigEncode::EncodeSimplePointer(Type_t const* t)
{
    Put(ELEMENT_TYPE_PTR);
    return EncodeType(t->m_next);
}

// @ 0x10a647b0
bool CorSigEncode::EncodeFunction(Symbol_t* sym, Type_t const* fnType, s_tree* args)
{
    bool fHaveType = fnType != 0;
    m_func = sym;
    if (sym)
        fnType = sym->m_type;
    FormalTypes* formals = fnType->m_formals;
    int nFormals = formals->m_count;
    Type_t const** types = formals->m_types;
    bool fVarargs = (short)fnType->m_flags2 < 0;
    bool fThis = (short)fnType->m_flags < 0;
    if (nFormals == 1) {
        if (types[0] == gTypeVoid || TypesAreEqualFullCheck(types[0], gTypeVoid))
            nFormals = 0;
    }
    int nParams = ((int)fThis - (int)fVarargs) + nFormals;
    int nExtra = 0;
    if (fVarargs && args)
        nExtra = CountRightNodes(args) - nParams;
    unsigned char cc;
    if (fHaveType) {
        switch (fnType->m_flags2 & 7) {
        case 1: cc = 1; break;
        case 2: cc = 4; break;
        case 3: cc = 2; break;
        case 4: cc = 3; break;
        default: cc = fVarargs ? 5 : 0; break;       // 5 (and 0, which the original leaves unreachable)
        }
    } else {
        cc = fVarargs ? 5 : 0;
    }
    Put(cc);
    if (m_cap - m_len < 4)
        Grow();
    unsigned long n = CorSigCompressData(nExtra + nParams, m_cur);
    m_len += n;
    m_cur += n;
    unsigned int nCount = (unsigned int)fVarargs + nParams;
    Type_t const* ft = sym ? sym->m_type : fnType;
    unsigned int conv = ft->m_flags2 & 7;
    if (conv != 5) {
        Put(ELEMENT_TYPE_CMOD_OPT);
        unsigned int tok = mdEmitter.m_tokCallConv[conv];
        if (m_cap - m_len < 4)
            Grow();
        n = CorSigCompressToken(tok, m_cur);
        m_len += n;
        m_cur += n;
    }
    if (!everettRuntime && sym && (sym->m_b2d & 8)) {
        EncodeElementType(ELEMENT_TYPE_CMOD_OPT);
        if (!ENC_TOKEN_OK(mdEmitter.m_tokCm8c))
            mdEmitter.InitializeCustomModifier(CLRID(0x10a8ae34), 0, &mdEmitter.m_tokCm8c);
        EncodeToken(mdEmitter.m_tokCm8c);
    }
    Type_t const* ret = fnType->m_next;
    if (!EncodeType(ret))
        return false;
    s_tree* arg = args ? args->m_next : 0;
    if (fThis) {
        EncodeType(ret);                             // the hidden `this` slot repeats the return-type encoding
        nParams--;
    }
    for (; nParams > 0; nParams--) {
        if (!EncodeType(*types))
            return false;
        types++;
        arg = arg ? arg->m_next : 0;
    }
    if (fVarargs && nExtra > 0) {
        if ((cc & 5) == 5)
            EncodeElementType(ELEMENT_TYPE_SENTINEL);
        do {
            Type_t const* at = arg->m_expr->m_type;
            Type_t const* use = gTypeDouble;
            if ((at->m_flags & 0x1fff) != 0x26) {
                if ((at->m_flags & 0x10f) == 0x103) {
                    use = at->getTypeDecayArrayToPointer();
                } else {
                    use = GetTypeForIntegralPromotion(at);
                    if (use == gTypeInt || TypesAreEqualFullCheck(use, gTypeInt))
                        use = gTypeInt;
                    else
                        use = at;
                }
            }
            if ((use->m_flags & 0x10f) == 0x102 && use->isWchar_t())
                use = gTypeWchar->getTypePointerTo(0);
            bool saved = m_f20;
            if (!EncodeType(use))
                return false;
            nExtra--;
            m_f20 = saved;
            arg = arg->m_next;
        } while (nExtra > 0);
    }
    m_nParams = nCount;
    return true;
}

// @ 0x10a64b50
MetaDataEmitter::MetaDataEmitter()
{
    m_hALink = 0;
    m_pALink = 0;
    m_pDispenser = 0;
    m_pEmit = 0;
    m_pImport = 0;
    m_pAsmEmit = 0;
    m_tokCm28 = 0;
    m_tokIsVolatile = 0;
    m_tokCm30 = 0;
    m_tok34 = 0;
    m_tok38 = 0;
    m_tok40 = 0;
    m_tokCm44 = 0;
    m_tok48 = 0;
    m_tokDecoratedName = 0;
    m_tokCa50 = 0;
    m_tokCa58 = 0;
    m_tokCa5c = 0;
    m_tok80 = 0;
    m_tok84 = 0;
    m_tok88 = 0;
    m_tok90 = 0;
    m_tok94 = 0;
    m_tok98 = 0;
    m_fInitialized = false;
}

// @ 0x10a64be0
// regs: idSys eax, fSystem ecx (nsSys, nsVC folded to the literals below)
unsigned short* __fastcall CombineNamespaceAndTypeNameForAttribute(bool fSystem, unsigned short const* nsSys,
    Id_t* idSys, unsigned short const* nsVC, Id_t* idVC)
{
    unsigned short const* ns;
    unsigned short* name;
    if (fSystem) {
        name = Utf8ToHeapWide(idSys->m_str);
        ns = nsSys;
    } else {
        name = Utf8ToHeapWide(idVC->m_str);
        ns = nsVC;
    }
    unsigned short* combined = CombineNamespaceAndTypeName(ns, name, true);
    unsigned int cch = 0;
    while (combined[cch])
        cch++;
    cch++;
    unsigned short* copy = (unsigned short*)HeapManager::ActiveHeaps[LIFE_3].AllocEven(cch * 2 + 3 & ~3u);
    memcpy(copy, combined, cch * 2);
    return copy;
}

// @ 0x10a64cc0
// regs: idVC eax, idSys ecx (the "System.Runtime.CompilerServices" / "Microsoft.VisualC" literals folded)
void MetaDataEmitter::InitializeCustomModifier(Id_t* idVC, Id_t* idSys, unsigned int* pTok)
{
    unsigned long scope;
    unsigned short* name;
    if (idVC == CLRID(0x10a8ae14)) {
        unsigned short* w = Utf8ToHeapWide(idVC->m_str);
        name = CombineNamespaceAndTypeName(WSTR("System"), w, true);
        scope = assemblyMgr.m_mscorlib->m_tkScope;
    } else {
        bool fSystem = !everettRuntime && idSys != 0;
        name = CombineNamespaceAndTypeNameForAttribute(fSystem, WSTR("System.Runtime.CompilerServices"), idSys,
                                                       WSTR("Microsoft.VisualC"), idVC);
        if (!Cmd_BuildingMSVCDll) {
            if (!fSystem) {
                if (assemblyMgr.m_visualC == 0)
                    ImportSpecialFile((unsigned char*)"Microsoft.VisualC.dll");
                scope = assemblyMgr.m_visualC->m_tkScope;
            } else {
                scope = assemblyMgr.m_mscorlib->m_tkScope;
            }
        } else if (idSys) {
            scope = assemblyMgr.m_mscorlib->m_tkScope;
        } else {
            scope = 0;
        }
    }
    long hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, scope, name, pTok);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
}

// @ 0x10a64e00
// regs: idVC eax
void MetaDataEmitter::InitializeCustomAttribute(Id_t* idVC, Id_t* idSys, unsigned int* pTok)
{
    unsigned int tokType;
    InitializeCustomModifier(idVC, idSys, &tokType);
    CorSigEncode sig(CorSigEncode::Kind_Ref);
    // the .ctor signature: HASTHIS, <n args>, void, [arg types]
    static struct { Id_t* id; int elem; } s_known[3];
    static bool s_init;
    if (!s_init) {
        s_init = true;
        s_known[0].id = CLRID(0x10a8ae00); s_known[0].elem = 0xe;
        s_known[1].id = CLRID(0x10a8ae04); s_known[1].elem = 8;
        s_known[2].id = CLRID(0x10a8ae14); s_known[2].elem = 2;
    }
    sig.Put(0x20);                                   // HASTHIS
    unsigned char nArgs = 0;
    unsigned char elem = 0;
    for (unsigned int i = 0; i < 3; i++) {
        if (idVC == s_known[i].id) {
            elem = (unsigned char)s_known[i].elem;
            nArgs = 1;
            break;
        }
    }
    sig.Put(nArgs);
    sig.Put(ELEMENT_TYPE_VOID);
    if (nArgs)
        sig.Put(elem);
    long hr = ComCall(m_pEmit, EMIT_DefineMemberRef, tokType, WSTR(".ctor"), sig.m_buf, sig.m_len, pTok);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineMemberRef", hr, hr);
}

// @ 0x10a65030
// regs: a eax
long MetaDataEmitter::GetAssemblyInfo(ImportAssemblyMetaData* a)
{
    unsigned short* wname = Utf8ToHeapWide(a->m_file->m_id->m_str);
    long hr = ComCall(m_pALink, ALINK_ImportFile, wname, (void*)0, (void*)0, &a->m_mdAssembly, &a->m_pAssembly,
                      &a->m_nScopes);
    if (hr >= 0 && a->m_pAssembly != 0) {
        hr = ComCall(m_pALink, ALINK_GetAssemblyRefHash, a->m_mdAssembly, &a->m_hash, &a->m_cbHash);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "GetAssemblyRefHash", hr, hr);
    }
    return hr;
}

// @ 0x10a650d0
// regs: a esi
long MetaDataEmitter::ImportFile(ImportAssemblyMetaData* a)
{
    long hr = GetAssemblyInfo(a);
    if (hr >= 0) {
        hr = ComCall(m_pALink, ALINK_GetResolutionScope, 0x20000000u, m_mdAssembly, a->m_mdAssembly, &a->m_tkScope);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "GetResolutionScope", hr, hr);
        if (a == assemblyMgr.m_mscorlib)
            InitializeTypeRefTokens();
    }
    return hr;
}

// @ 0x10a65130
void MetaDataEmitter::InitializeTypeRefTokens()
{
    long hr;
    unsigned long scope = assemblyMgr.m_mscorlib->m_tkScope;
    hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, scope, WSTR("System.Runtime.CompilerServices.CallConvStdcall"),
                 &m_tokCallConv[3]);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, scope, WSTR("System.Runtime.CompilerServices.CallConvCdecl"),
                 &m_tokCallConv[1]);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, scope, WSTR("System.Runtime.CompilerServices.CallConvFastcall"),
                 &m_tokCallConv[2]);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, scope, WSTR("System.Runtime.CompilerServices.CallConvThiscall"),
                 &m_tokCallConv[4]);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, scope, WSTR("System.Runtime.CompilerServices.IsVolatile"),
                 &m_tokIsVolatile);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
}

// @ 0x10a65270
// regs: name eax
void MetaDataEmitter::ImportSpecialFile(unsigned char* name)
{
    unsigned char* path = SearchForDLL(name, false);
    if (!path) {
        Release();
        fatal_varargs((FatalNumber)0x6c, name);
    }
    ImportAssemblyMetaData* a = new (LIFE_0) ImportAssemblyMetaData;
    if (a) {
        a->m_def10 = gMetaDataDefaultScope;
        a->m_def14 = gMetaDataDefaultScope;
    }
    Filename* f = new (LIFE_0) Filename(GetIdForString((char const*)path));
    a->m_file = f;
    if (name != (unsigned char*)"mscorlib.dll") {
        ImportAssemblyMetaData* last = assemblyMgr.m_head;
        while (last->m_next)
            last = last->m_next;
        assemblyMgr.m_visualC = a;
        last->m_next = a;
    } else {
        assemblyMgr.m_mscorlib = a;
        if (assemblyMgr.m_head == 0)
            assemblyMgr.m_head = a;
    }
    long hr = ImportFile(a);
    if (hr < 0)
        fatal_varargs(FATAL_READ, 0x167, path, 0x78, hr);
}

// @ 0x10a65360
void MetaDataEmitter::Initialize()
{
    HRESULT hres = CoInitialize(0);
    if (hres < 0) {
        error((ErrorNumber)0xc5f);
        return;
    }
    if (pComPlusDict == 0) {
        pComPlusDict = dict_new<SymMetaDict, 2039, 2048>(LIFE_0);
        pTypeTagDict = dict_new<TypeTagDict, 61, 64>(LIFE_0);
    }
    HMODULE hmod;
    long hr = LoadLibraryShim(WSTR("alink.dll"), 0, 0, &hmod);
    m_hALink = (HMODULE)((hr < 0) - 1 & (unsigned int)hmod);
    if (m_hALink == 0) {
        InternalRelease();
        fatal_varargs((FatalNumber)0x6c, "alink.dll");
    }
    typedef long (__stdcall* PFNCreateALink)(const GUID*, void**);
    PFNCreateALink pfnCreateALink = (PFNCreateALink)GetProcAddress(m_hALink, "CreateALink");
    hr = pfnCreateALink(&IID_IALink, &m_pALink);
    if (hr < 0) {
        InternalRelease();
        fatal_varargs((FatalNumber)0x66, hr);
    }
    hres = CoCreateInstance(CLSID_CorMetaDataDispenser, 0, CLSCTX_INPROC_SERVER, IID_IMetaDataDispenserEx, &m_pDispenser);
    if (hres < 0) {
        InternalRelease();
        fatal_varargs((FatalNumber)0x66, hres);
    }
    hr = ComCall(m_pDispenser, DISP_DefineScope, &CLSID_CLR_v2_MetaData, 0, &IID_IMetaDataEmit2, &m_pEmit);
    if (hr < 0) {
        hr = ComCall(m_pDispenser, DISP_DefineScope, &CLSID_CLR_v1_MetaData, 0, &IID_IMetaDataEmit2, &m_pEmit);
        if (hr < 0) {
            hr = ComCall(m_pDispenser, DISP_DefineScope, &CLSID_CLR_v1_MetaData, 0, &IID_IMetaDataEmit, &m_pEmit);
            everettRuntime = true;
            if (PchC.m_fNoCLRSupport)
                fatal_varargs((FatalNumber)0xd2);
            char ver[0x40];
            sprintf_s(ver, 0x40, "%d.%d.%d.%d", CLRVersion[0], CLRVersion[1], CLRVersion[2], CLRVersion[3]);
            warning(1, 0x17b, ver);
            if (hr < 0) {
                InternalRelease();
                fatal_varargs(FATAL_MD, hr, hr);
            }
        }
    }
    m_pTypeNameFactory = 0;
    hres = CoCreateInstance(CLSID_TypeNameFactory, 0, 0x17, IID_ITypeNameFactory, &m_pTypeNameFactory);
    if (hres < 0 && !everettRuntime) {
        InternalRelease();
        fatal_varargs((FatalNumber)0x66, hres);
    }
    hr = ComCall(m_pEmit, 0, &IID_IMetaDataImport2, &m_pImport);                 // QueryInterface
    if (hr < 0) {
        hr = ComCall(m_pEmit, 0, &IID_IMetaDataImport, &m_pImport);
        if (hr < 0) {
            InternalRelease();
            fatal_varargs(FATAL_MD, hr, hr);
        }
    }
    hr = ComCall(m_pALink, ALINK_Init, m_pDispenser, (void*)0);
    if (hr < 0) {
        InternalRelease();
        fatal_varargs(FATAL_MD, hr, hr);
    }
    hr = ComCall(m_pALink, ALINK_SetAssemblyFile, 0x20000000u, UTF8ToW(Input_file, LIFE_3), (void*)0, m_pEmit,
                 &m_mdAssembly);
    if (hr < 0) {
        InternalRelease();
        fatal_varargs(FATAL_MD, hr, hr);
    }
    if (PchUFlag) {
        for (ImportAssemblyMetaData* a = assemblyMgr.m_head; a; a = a->m_next)
            assemblyMgr.ReopenAssembly(a);
        assemblyMgr.ReopenAssembly(assemblyMgr.m_module);
    } else if (!PchC.m_f41) {
        ImportSpecialFile((unsigned char*)"mscorlib.dll");
    }
    hr = ComCall(m_pEmit, EMIT_SetModuleProps, UTF8ToW(OutFil, LIFE_3));
    if (hr < 0)
        fatal_varargs(FATAL_MD, "SetModuleProps");
    hr = ComCall(m_pImport, 0x2c, &m_mdModule);                                  // GetModuleFromScope
    if (hr < 0) {
        Release();
        fatal_varargs(FATAL_MD, "GetModuleFromScope", hr, hr);
    }
    hr = ComCall(m_pImport, 0, &IID_IMetaDataAssemblyEmit, &m_pAsmEmit);         // QueryInterface
    if (hr < 0) {
        Release();
        fatal_varargs(FATAL_MD, "QueryInterface", hr, hr);
    }
    if (PchUFlag) {
        assemblyMgr.InvalidateEmitTokensForPchUse();
        assemblyMgr.AddAssembly(assemblyMgr.m_module);
    }
    ImportAssemblyMetaData* mod = new (LIFE_0) ImportAssemblyMetaData;
    if (mod) {
        mod->m_def10 = gMetaDataDefaultScope;
        mod->m_def14 = gMetaDataDefaultScope;
    }
    assemblyMgr.m_module = mod;
    Filename* f = new (LIFE_0) Filename(GetIdForString(szFoName));
    assemblyMgr.m_module->m_file = f;
    assemblyMgr.m_module->m_pAssembly = 0;
    assemblyMgr.m_module->m_nScopes = 1;
    ImportScopeMetaData* scope = new (LIFE_0) ImportScopeMetaData;
    assemblyMgr.m_module->m_scope = scope;
    scope->m_import = m_pImport;
    scope->m_asm = assemblyMgr.m_module;
    if (PchUFlag && pSymTab->m_workList != 0) {
        MDWorkListVector* v = pSymTab->m_workList;
        for (MDWorkListItem** it = v->m_begin; it != v->m_end; ++it)
            (*it)->UpdateEmitTokenForPchUse();
    }
    m_fInitialized = true;
    if (SupportManagedCRT_dont_use && !everettRuntime) {
        Comment_type = 10;
        Comment_string = (unsigned char*)"/include:?.cctor@@$$FYMXXZ";
        op_pragma(PRAGMA_COMMENT);
    }
}

// @ 0x10a65850
void MetaDataEmitter::InternalRelease()
{
    if (m_pTypeNameFactory) {
        ComRelease(m_pTypeNameFactory);
        m_pTypeNameFactory = 0;
    }
    if (m_pDispenser) {
        ComRelease(m_pDispenser);
        m_pDispenser = 0;
    }
    if (m_pEmit) {
        ComRelease(m_pEmit);
        m_pEmit = 0;
    }
    if (m_pImport) {
        ComRelease(m_pImport);
        m_pImport = 0;
    }
    if (m_pAsmEmit) {
        ComRelease(m_pAsmEmit);
        m_pAsmEmit = 0;
    }
    if (m_pALink) {
        ComRelease(m_pALink);
        m_pALink = 0;
    }
    if (m_hALink) {
        FreeLibrary(m_hALink);
        m_hALink = 0;
    }
    if (m_fInitialized) {
        CoUninitialize();
        m_fInitialized = false;
    }
}

// @ 0x10a65910
void MetaDataEmitter::Release()
{
    if (m_fInitialized) {
        if (m_pALink)
            ComCall(m_pALink, ALINK_Release, 0x20000000u);
        for (ImportAssemblyMetaData* a = assemblyMgr.m_head; a; a = a->m_next) {
            for (ImportScopeMetaData* s = a->m_scope; s; s = s->m_next) {
                if (s->m_import) {
                    ComRelease(s->m_import);
                    s->m_import = 0;
                }
            }
            if (a->m_pAssembly) {
                ComRelease(a->m_pAssembly);
                a->m_pAssembly = 0;
            }
        }
        InternalRelease();
    }
}

// @ 0x10a65990
// regs: types eax, values ecx, buf esi
void MetaDataEmitter::EmitCustomBlob(int* const types, void** const values, unsigned int n, bool, bool, TextBuffer* buf)
{
    // custom-attribute element encodings by CorElementType (the byte table at 0x10a65af6, jump table 0x10a65ae0)
    for (unsigned int i = 0; i < n; i++) {
        unsigned char* pv = (unsigned char*)values[i];
        long cb;
        switch (types[i]) {
        case ELEMENT_TYPE_BOOLEAN: case ELEMENT_TYPE_I1: case ELEMENT_TYPE_U1:
            cb = 1;
            break;
        case ELEMENT_TYPE_CHAR: case ELEMENT_TYPE_I2: case ELEMENT_TYPE_U2:
            cb = 2;
            break;
        case ELEMENT_TYPE_I4: case ELEMENT_TYPE_U4: case ELEMENT_TYPE_R4:
            cb = 4;
            break;
        case ELEMENT_TYPE_I8: case ELEMENT_TYPE_U8: case ELEMENT_TYPE_R8:
            cb = 8;
            break;
        case ELEMENT_TYPE_STRING: {
            // SerString: a null string is 0xFF; else a packed length and the UTF-8 bytes
            unsigned char nullMark = 0xff;
            unsigned char* p;
            if (pv == 0) {
                if (!buf->Append(&nullMark, 1, &p))
                    fatal_varargs(FATAL_NOMEM);
                continue;
            }
            unsigned int len = (unsigned int)strlen((char const*)pv);
            unsigned char lenBytes[4];
            long cbLen;
            if ((int)len < 0x80) {
                lenBytes[0] = (unsigned char)len;
                cbLen = 1;
            } else if ((int)len < 0x4000) {
                unsigned int w = (len | 0x8000) & 0xffff;
                lenBytes[0] = (unsigned char)(w >> 8);
                lenBytes[1] = (unsigned char)w;
                cbLen = 2;
            } else {
                unsigned int w = len | 0xc0000000;
                lenBytes[0] = (unsigned char)(w >> 24);
                lenBytes[1] = (unsigned char)(w >> 16);
                lenBytes[2] = (unsigned char)(w >> 8);
                lenBytes[3] = (unsigned char)w;
                cbLen = 4;
            }
            if (!buf->Append(lenBytes, cbLen, &p))
                fatal_varargs(FATAL_NOMEM);
            if (!buf->Append(pv, (long)len, &p))
                fatal_varargs(FATAL_NOMEM);
            continue;
        }
        default:
            cb = 1;
            break;
        }
        unsigned char* p;
        if (!buf->Append(pv, cb, &p))
            fatal_varargs(FATAL_NOMEM);
    }
}

// @ 0x10a65b50
void MetaDataEmitter::CreateBuiltInCustomAttributeBlob(BuiltInAttributes ba, void*& pBlob, unsigned long& cb)
{
    TextBuffer buf(LIFE_3, 0x80);
    unsigned long prolog = 1;                        // the 0x0001 custom-attribute prolog
    unsigned char* p;
    if (!buf.Append((unsigned char*)&prolog, 2, &p))
        fatal_varargs(FATAL_NOMEM);
    void* values[1];
    int types[1];
    if (ba.m_fString) {
        values[0] = ba.m_value;
        types[0] = ELEMENT_TYPE_STRING;
    } else {
        values[0] = &ba.m_value;
        types[0] = ELEMENT_TYPE_I4;
    }
    EmitCustomBlob(types, values, 1, false, false, &buf);
    unsigned long numNamed = 0;                      // no named arguments
    if (!buf.Append((unsigned char*)&numNamed, 2, &p))
        fatal_varargs(FATAL_NOMEM);
    pBlob = buf.m_base;
    cb = (unsigned long)(buf.m_cur - buf.m_base);
}

// @ 0x10a65c10
// regs: sym ecx
unsigned short* MetaDataEmitter::GetSymbolNameInMetadata(Symbol_t* sym, bool fDefine, bool fUnused)
{
    TextBuffer buf(LIFE_3, 0x1000);
    unsigned char* p;
    if ((sym->m_flags20 & 7) == 3) {                 // file-local: prefix with the file's CRC
        if (pSymTab->m_crc == 0)
            pSymTab->GetCRC32ForCurrentFileWorker();
        char pre[32];
        sprintf<32>(pre, "?A0x%08x.", pSymTab->m_crc);
        if (!buf.Append((unsigned char*)pre, (long)strlen(pre), &p))
            fatal(FATAL_NOMEM);
    }
    unsigned int kind = sym->kind();
    if (sym->isDllImport() && kind != 7 && kind != 8 && kind != 6) {
        if (!buf.Append((unsigned char*)"__imp_", 6, &p))
            fatal(FATAL_NOMEM);
    }
    if (kind == 6) {
        AttrNode* n = sym->m_attrs;
        while (n && n->m_kind != 9)
            n = n->m_next;
        int intrin = (int)n->m_value;
        bool fPrefix = false;
        if (intrin < 0xe2) {
            if (intrin < 0xe0) {
                if ((unsigned int)(intrin - 0xa8) < 9) {                 // table at 0x10a65d90
                    switch (intrin) {
                    case 0xa8: case 0xa9: case 0xaf: case 0xb0:
                        fPrefix = true;
                        break;
                    }
                }
            } else {
                fPrefix = true;
            }
        } else if (!(1 < (unsigned int)(intrin - 0x405))) {
            fPrefix = true;
        }
        if (fPrefix && sym->m_name->m_str[0] != '_') {
            unsigned char us = '_';
            if (!buf.Append(&us, 1, &p))
                fatal(FATAL_NOMEM);
        }
    }
    unsigned char* name = sym->m_name->m_str;
    if (!buf.Append(name, (long)strlen((char const*)name), &p))
        fatal(FATAL_NOMEM);
    unsigned char zero = 0;
    if (!buf.Append(&zero, 1, &p))
        fatal(FATAL_NOMEM);
    unsigned short* w = Utf8ToHeapWide(buf.m_base);
    unsigned int cch = 0;
    while (w[cch])
        cch++;
    if (cch >= 0x400)
        TruncateName(w, cch, !fDefine);
    return w;
}

// @ 0x10a65e50
// regs: sym eax, tok [esp+4]
void MetaDataEmitter::DefineCompilerCustomMetaData(Symbol_t* sym, unsigned int tok)
{
    unsigned int kind = sym->kind();
    long hr;
    if (kind == 4) {                                 // a tag: class, struct or union
        unsigned int u = sym->m_type->m_flags & 0x40f;
        unsigned int attr = 0x40;
        if (u != 0x401) {
            if (u == 0x402)
                attr = 0x41;
            if (u == 0x403)
                attr |= 2;
            if (attr == 0)
                return;
        }
        BuiltInAttributes ba;
        ba.m_fString = 0;
        ba.m_value = (void*)attr;
        void* blob;
        unsigned long cb;
        CreateBuiltInCustomAttributeBlob(ba, blob, cb);
        if (!ENC_TOKEN_OK(m_tokCa50))
            InitializeCustomAttribute(CLRID(0x10a8ae00), 0, &m_tokCa50);
        hr = ComCall(m_pEmit, EMIT_DefineCustomAttribute, tok, m_tokCa50, blob, cb, (void*)0);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "DefineCustomAttribute", hr, hr);
        if (everettRuntime || !(attr & 0x40))
            return;
        if (!ENC_TOKEN_OK(m_tokCa54))
            InitializeCustomAttribute(CLRID(0x10a8ae08), 0, &m_tokCa54);
        hr = ComCall(m_pEmit, EMIT_DefineCustomAttribute, tok, m_tokCa54, &ba, 4u, (void*)0);
    } else {
        if (kind == 7 || kind == 8 || kind == 6) {
            bool fPublic = (kind == 7 || kind == 6) || sym->isDllImport();
            if ((tok & 0xff000000) == 0x6000000)
                return;
            if (!fPublic)
                return;
            // already attributed?  (the lookup splays the entry to the root)
            if (!m_doneTokens.splay(tok)) {
                unsigned int zero = 0;
                m_doneTokens.insert(tok, zero);
            }
            if (m_doneTokens.m_root->m_value != 0)
                return;
            char* name = szDname(sym, 0);
            BuiltInAttributes ba;
            ba.m_fString = 1;
            ba.m_value = name;
            void* blob;
            unsigned long cb;
            CreateBuiltInCustomAttributeBlob(ba, blob, cb);
            if (!ENC_TOKEN_OK(m_tokDecoratedName))
                InitializeCustomAttribute(CLRID(0x10a8ae00), 0, &m_tokDecoratedName);
            hr = ComCall(m_pEmit, EMIT_DefineCustomAttribute, tok, m_tokDecoratedName, blob, cb, (void*)0);
            if (hr >= 0) {
                unsigned int one = 1;
                m_doneTokens.insert(tok, one);
                return;
            }
            fatal_varargs(FATAL_MD, "DefineCustomValueByToken", hr, hr);
        }
        char* name = szDname(sym, 0);
        BuiltInAttributes ba;
        ba.m_fString = 1;
        void* blob;
        unsigned long cb;
        if (sym->isDllImport()) {
            size_t n = strlen(name) + 9;
            char* imp = new char[n];
            strcpy_s(imp, n, "__imp_");
            char* dst = imp + 6;
            if (*name != '?') {
                *dst = '_';
                dst = imp + 7;
            }
            strcpy_s(dst, n - (dst - imp), name);
            ba.m_value = imp;
            CreateBuiltInCustomAttributeBlob(ba, blob, cb);
            hr = ComCall(m_pEmit, EMIT_DefineCustomAttribute, tok, GetMemberRefForDecoratedNameAttribute(), blob, cb,
                         (void*)0);
            if (hr >= 0) {
                free(imp);
                return;
            }
            fatal_varargs(FATAL_MD, "DefineCustomAttribute", hr, hr);
        }
        ba.m_value = name;
        CreateBuiltInCustomAttributeBlob(ba, blob, cb);
        hr = ComCall(m_pEmit, EMIT_DefineCustomAttribute, tok, GetMemberRefForDecoratedNameAttribute(), blob, cb,
                     (void*)0);
    }
    if (hr >= 0)
        return;
    fatal_varargs(FATAL_MD, "DefineCustomAttribute", hr, hr);
}

// @ 0x10a661b0
// regs: id eax, t ecx
Symbol_t* MetaDataEmitter::GetArbMultibyteTagForType(Id_t* id, Type_t const* t, bool fDefine)
{
    Symbol_t** found = pSymTab->m_scope->LookupTag(id);
    if (found)
        return *found;
    void (SymbolTableManager_t::* pmfEnter)(Symbol_t*) const = &SymbolTableManager_t::EnterSymbolInGlobalScope;
    Symbol_t* sym = DefinePartialTag(id, 0x402, &pmfEnter, 0);
    if (PchC.m_f3a && (t->m_flags & 0x10f) == 0x103 && (t->m_next->m_flags & 0x10) &&
        t->m_next->getSizeofBasicType() < 3)
        sym->m_flags2e |= 0x2000;
    if (fDefine) {
        sym->m_b1 |= 1;
        if (PchMustCreate && !PchFileCreated)
            sym->m_b1 |= 0x80;
        unsigned long size = t->getSizeofAllocation();
        if (size == 0)
            size = 1;
        sym->m_size = size;
        (pSymTab->*pmfEnter)(sym);
        if (PchC.m_fParamNames) {
            AttrNode* n = new (LIFE_0) AttrNode;
            if (n) {
                n->m_kind = 4;
                n->m_next = 0;
                n->m_value = (void*)t;
                n->m_next = sym->m_attrs;
                sym->m_attrs = n;
            }
        }
    }
    return sym;
}

// @ 0x10a662d0
// regs: tag eax
unsigned int MetaDataEmitter::DefineTypeRefByName(Symbol_t* tag)
{
    unsigned char* name = (unsigned char*)GetTagMetaDataNameA(tag);
    unsigned short* w = Utf8ToHeapWide(name);
    unsigned short* full = CombineNamespaceAndTypeName(0, w, true);
    unsigned int tok;
    long hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, 0x1a000000u, full, &tok);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    return tok;
}

// @ 0x10a66350
// regs: tag eax
unsigned int MetaDataEmitter::GetEmitTokenForTag(Symbol_t* tag)
{
    ComPlusTagMetaData_t* p = (ComPlusTagMetaData_t*)pComPlusDict->Lookup(tag);
    if (p == 0) {
        if (!(tag->m_b1 & 1)) {
            unsigned int tok = DefineTypeRefByName(tag);
            p = new (LIFE_0) ComPlusTagMetaData_t;
            if (p) {
                p->m_scope = assemblyMgr.m_module->m_scope;
                p->m_flags &= ~0x40u;
                p->m_token = tok;
                p->m_tokDef = 0x2000000;
                p->m_cbClass = 0;
                p->m_pack = 0;
            }
            pComPlusDict->FindBucket(tag, true)->m_value = p;
        }
        DefineClassMetadata(tag);
        SetClassLayout(tag);
        p = GetComPlusMetaDataForTag(tag);
    }
    return p->m_token;
}

// @ 0x10a66420
// regs: sym esi
unsigned int MetaDataEmitter::GetEmitTokenForMember(Symbol_t* sym)
{
    ComPlusMetaData_t* p = pComPlusDict->Lookup(sym);
    if (p && ENC_TOKEN_OK(p->m_token))
        return p->m_token;
    return GetEmitTokenForMemberWorker(sym);
}

// @ 0x10a66480
// regs: sym eax
unsigned int MetaDataEmitter::GetEmitTokenForMemberWorker(Symbol_t* sym)
{
    unsigned int kind = sym->kind();
    if ((sym->m_b1 & 1) && !sym->isDllImport() && ((kind != 7 && kind != 8) || !(sym->m_b2c & 0x20))) {
        DefineMemberMetadata(sym, 0);
        return GetComPlusMetaDataForTag(sym)->m_token;
    }
    bool fFunc = kind == 7 || kind == 8 || kind == 6;
    CorSigEncode sig(fFunc ? CorSigEncode::Kind_Def : CorSigEncode::Kind_Field);
    if (fFunc) {
        sig.EncodeFunction(sym, 0, 0);
    } else {
        sig.Put(6);                                  // FIELD
        Type_t const* t = sym->m_type;
        if (sym->isDllImport()) {
            Type_t ptr;
            ptr.m_flags = 0x102;
            ptr.m_flags2 = CanonModifiers(0x102, (unsigned short)(sym->m_flags20 >> 17));
            ptr.m_next = t;
            ptr.m_aux = 0;
            ptr.m_f0c = 0;
            ptr.m_f10 = 0;
            t = hash_type(&ptr);
        }
        sig.CheckEncodeArrayDim(sym);
        sig.EncodeType(t);
    }
    unsigned short* name = GetSymbolNameInMetadata(sym, true, false);
    unsigned int tok;
    long hr = ComCall(m_pEmit, EMIT_DefineMemberRef, 0u, name, sig.m_buf, sig.m_len, &tok);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineMemberRef", hr, hr);
    DefineCompilerCustomMetaData(sym, tok);
    ComPlusMemberMetaData_t* p = GetComPlusMetaDataForMember(sym);
    if (p == 0) {
        p = new (LIFE_0) ComPlusMemberMetaData_t;
        if (p) {
            p->m_token = tok;
            p->m_scope = assemblyMgr.m_module->m_scope;
            p->m_tokRef = 0x6000000;
        }
        pComPlusDict->FindBucket(sym, true)->m_value = p;
    }
    p->m_token = tok;
    return tok;
}

// @ 0x10a66630
// regs: sym eax
unsigned int MetaDataEmitter::GetEmitTokenForTokenSym(Symbol_t* sym)
{
    ComPlusTokenMetaData_t* p = static_cast<ComPlusTokenMetaData_t*>(pComPlusDict->Lookup(sym));
    if (!ENC_TOKEN_OK(p->m_token))
        p->UpdateEmitTokenForPchUse();
    return p->m_token;
}

// @ 0x10a66690
// regs: tag ebx
void MetaDataEmitter::DefineClassMetadata(Symbol_t* tag)
{
    if (Nerrors != 0)
        return;
    unsigned int tkExtends;
    unsigned int flags = ((tag->m_type->m_flags & 0x40f) == 0x403) * 8 + 8 | 0x100;
    long hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, assemblyMgr.m_mscorlib->m_tkScope, WSTR("System.ValueType"),
                      &tkExtends);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    unsigned char* name = (unsigned char*)GetTagMetaDataNameA(tag);
    unsigned short* w = Utf8ToHeapWide(name);
    unsigned int tkDef;
    hr = ComCall(m_pEmit, EMIT_DefineTypeDef, w, flags, tkExtends, (void*)0, &tkDef);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeDef", hr, hr);
    unsigned int one = 1;
    if (!ENC_TOKEN_OK(m_tokCa58))
        InitializeCustomAttribute(CLRID(0x10a8ae10), 0, &m_tokCa58);
    hr = ComCall(m_pEmit, EMIT_DefineCustomAttribute, tkDef, m_tokCa58, &one, 4u, (void*)0);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineCustomAttribute", hr, hr);
    if ((tag->m_flags20 & 7) == 1) {
        static const unsigned char blob5[5] = { 1, 0, 0, 0, 0 };
        if (!ENC_TOKEN_OK(m_tokCa5c))
            InitializeCustomAttribute(CLRID(0x10a8ae14), 0, &m_tokCa5c);
        hr = ComCall(m_pEmit, EMIT_DefineCustomAttribute, tkDef, m_tokCa5c, (void*)blob5, 5u, (void*)0);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "DefineCustomAttribute", hr, hr);
    }
    DefineCompilerCustomMetaData(tag, tkDef);
    hr = ComCall(m_pEmit, EMIT_SetClassLayout, tkDef, 0u, (void*)0, tag->m_size);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "SetClassLayout", hr, hr);
    ComPlusTagMetaData_t* p = GetComPlusMetaDataForTag(tag);
    if (p) {
        p->m_tokDef = tkDef;
        p->m_token = tkDef;
        return;
    }
    p = new (LIFE_0) ComPlusTagMetaData_t;
    if (p) {
        p->m_scope = assemblyMgr.m_module->m_scope;
        p->m_flags &= ~0x40u;
        p->m_token = tkDef;
        p->m_tokDef = tkDef;
        p->m_cbClass = 0;
        p->m_pack = 0;
    }
    AssociatedComPlusMetaDataWithSymbol(tag, p);
}

// @ 0x10a668e0
// regs: tag eax
void MetaDataEmitter::SetClassLayout(Symbol_t* tag)
{
    ComPlusTagMetaData_t* p = (ComPlusTagMetaData_t*)pComPlusDict->Lookup(tag);
    if (((int)p->m_flags << 29 >> 29) == 3) {
        long hr = ComCall(m_pEmit, EMIT_SetClassLayout, p->m_tokDef, p->m_pack, (void*)0, p->m_cbClass);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "SetClassLayout", hr, hr);
    }
}

// @ 0x10a66960
// regs: sym edi
void MetaDataEmitter::DefineMemberMetadata(Symbol_t* sym, Symbol_t* pClass)
{
    if (Nerrors != 0)
        return;
    Id_t* nameId = sym->m_name;
    unsigned int kind = sym->kind();
    bool fFunc = kind == 7 || kind == 8;
    unsigned int tokMember = ((-(int)fFunc & 0x2000000) + 0x4000000);
    CorSigEncode sig(fFunc ? (CorSigEncode::Kind_t)(~sym->m_b1 & 1) : CorSigEncode::Kind_Field);
    Type_t const* type = sym->m_type;
    unsigned long attrs = 0x13;
    unsigned short* name;
    long hr;
    if (kind == 7 || kind == 8) {
        if (!sig.EncodeFunction(sym, 0, 0))
            return;
        name = GetSymbolNameInMetadata(sym, true, false);
        hr = ComCall(m_pEmit, EMIT_DefineMethod, 0u, name, 0x1bul, sig.m_buf, sig.m_len, 0u, 0u, &tokMember);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "DefineMethod", hr, hr);
        if (PchC.m_fParamNames)
            DefineMethodParameters(sym, sig, tokMember, false);
    } else {
        sig.CheckEncodeArrayDim(sym);
        sig.Put(6);                                  // FIELD
        if (!sig.EncodeType(type))
            return;
        unsigned long cplus = 1;
        void* value = 0;
        if (kind == 5) {                             // a constant: its value rides along
            cplus = sig.GetPrimitiveElementType(type);
            value = &sym->m_size;
        }
        if (nameId == 0) {
            if (pSymTab->m_crc == 0)
                pSymTab->GetCRC32ForCurrentFileWorker();
            char buf[64];
            int n = s_unnamedGlobalCounter++;
            sprintf<64>(buf, "?A0x%08x.unnamed-global-%d", pSymTab->m_crc, n);
            name = UTF8ToW(buf, LIFE_3);
        } else {
            name = GetSymbolNameInMetadata(sym, true, false);
        }
        if (sym->IsPerProcessOrAppDomain<true>(!PchC.m_fNoCLRSupport))
            attrs = 0x113;
        hr = ComCall(m_pEmit, EMIT_DefineField, 0u, name, attrs, sig.m_buf, sig.m_len, cplus, value, 0u, &tokMember);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "DefineField", hr, hr);
    }
    unsigned int tokRef = tokMember;
    if (kind == 7 || kind == 8) {
        if (!sym->m_type->isCLRcall()) {
            hr = ComCall(m_pEmit, EMIT_DefineMemberRef, 0x1a000000u, name, sig.m_buf, sig.m_len, &tokRef);
            if (hr < 0)
                fatal_varargs(FATAL_MD, "DefineMemberRef", hr, hr);
        }
    }
    ComPlusMemberMetaData_t* p = GetComPlusMetaDataForMember(sym);
    if (p) {
        p->m_tokRef = tokMember;
        p->m_token = tokRef;
        return;
    }
    p = new (LIFE_0) ComPlusMemberMetaData_t;
    if (p) {
        p->m_token = tokRef;
        p->m_scope = assemblyMgr.m_module->m_scope;
        p->m_tokRef = tokMember;
    }
    pComPlusDict->FindBucket(sym, true)->m_value = p;
}

// @ 0x10a66c80
// regs: sym ecx
void MetaDataEmitter::DefineMethodParameters(Symbol_t* sym, CorSigEncode& sig, unsigned int tokMethod, bool fVarargs)
{
    if (Nerrors != 0)
        return;
    int seq = (int)sig.m_nParams;
    ParameterNames_t* names = 0;
    for (AttrNode* n = sym->m_attrs; n; n = n->m_next) {
        if (n->m_kind == 0xe) {
            names = (ParameterNames_t*)n->m_value;
            break;
        }
    }
    int idx = seq - 1;
    FormalTypes* f = sym->m_type->m_formals;
    if (f->m_types[f->m_count - 1]->m_flags == 0x100d) {     // trailing "..."
        idx = seq - 2;
        seq--;
    }
    for (; idx >= 0; idx--, seq--) {
        unsigned short* wname;
        if (names == 0) {
            wname = 0;
        } else if (names->m_p[idx].m_id == 0) {
            char buf[16];
            sprintf<16>(buf, "__unnamed%03d", idx);
            wname = Utf8ToHeapWide((unsigned char*)buf);
        } else {
            wname = Utf8ToHeapWide(names->m_p[idx].m_id->m_str);
        }
        unsigned int tokParam;
        long hr = ComCall(m_pEmit, EMIT_DefineParam, tokMethod, (unsigned long)seq, wname, 0ul, 1ul, (void*)0, 0ul,
                          &tokParam);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "DefineParam", hr, hr);
    }
}

// @ 0x10a66e20
// regs: id edi
bool MetaDataEmitter::NewTokenSymbol(Id_t* id, Symbol_t** ppSym)
{
    Symbol_t** found = pSymTab->m_scope->LookupSym(id);
    if (found) {
        *ppSym = *found;
        return false;
    }
    Symbol_t* sym = DefaultSymbol(spId_t(id), 0, LIFE_0);
    sym->m_flags20 = (sym->m_flags20 & 0xfffffffb) | 3;
    sym->m_b1 |= 0x41;
    *ppSym = sym;
    if (PchMustCreate && !PchFileCreated)
        sym->m_b1 |= 0x80;
    sym->m_b3 |= 0x80;
    return true;
}

// @ 0x10a66e80
// regs: which eax, sig ecx
void __fastcall Encode_va_method(int which, CorSigEncode& sig)
{
    if (which == INTRIN_va_start) {                  // ArgIterator.GetNextArg: instance, no params, TypedReference
        sig.Put(0x20);
        sig.Put(0);
        sig.Put(0x16);
        return;
    }
    if (which == INTRIN_va_arg) {                    // ArgIterator..ctor(RuntimeArgumentHandle, void*)
        sig.Put(0x20);
        sig.Put(2);
        sig.Put(ELEMENT_TYPE_VOID);
        unsigned int tok;
        long hr = ComCall(mdEmitter.m_pEmit, EMIT_DefineTypeRefByName, assemblyMgr.m_mscorlib->m_tkScope,
                          WSTR("System.RuntimeArgumentHandle"), &tok);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
        sig.Put(ELEMENT_TYPE_CLASS);
        sig.EncodeToken(tok);
        sig.Put(ELEMENT_TYPE_PTR);
    } else {                                         // ArgIterator.End
        sig.Put(0x20);
        sig.Put(0);
    }
    sig.Put(ELEMENT_TYPE_VOID);
}

// @ 0x10a67030
// regs: which eax
unsigned int MetaDataEmitter::GetArgIteratorMemberRef(INTRIN which)
{
    CorSigEncode sig(CorSigEncode::Kind_Ref);
    Encode_va_method(which, sig);
    unsigned short const* name;
    if (which == INTRIN_va_start)
        name = WSTR("GetNextArg");
    else if (which == INTRIN_va_arg)
        name = WSTR(".ctor");
    else
        name = WSTR("End");
    unsigned int tokType;
    long hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, assemblyMgr.m_mscorlib->m_tkScope, WSTR("System.ArgIterator"),
                      &tokType);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    unsigned int tok;
    hr = ComCall(m_pEmit, EMIT_DefineMemberRef, tokType, name, sig.m_buf, sig.m_len, &tok);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineMemberRef", hr, hr);
    return tok;
}

// @ 0x10a670e0
Symbol_t* MetaDataEmitter::GetArgIteratorTokenSym(INTRIN which)
{
    unsigned short const* name;
    if (which == INTRIN_va_start)
        name = WSTR("GetNextArg");
    else if (which == INTRIN_va_arg)
        name = WSTR(".ctor");
    else
        name = WSTR("End");
    char buf[0x40];
    _snprintf_s(buf, 0x40, (size_t)-1, "$ArgIteratorTok$%S$", name);
    Id_t* id = GetIdForString(buf);
    Symbol_t* sym;
    if (NewTokenSymbol(id, &sym)) {
        ComPlusArgIteratorTokenSymMetaData_t* md = new (LIFE_0) ComPlusArgIteratorTokenSymMetaData_t;
        if (md) {
            md->m_token = 0x0a000000;
            md->m_scope = assemblyMgr.m_module->m_scope;
            md->m_intrin = which;
        }
        pComPlusDict->FindBucket(sym, true)->m_value = md;
    }
    return sym;
}

// @ 0x10a671c0
// regs: t eax
unsigned int MetaDataEmitter::GetTokenFromFEtype(Type_t const* t)
{
    unsigned int tok;
    long hr;
    unsigned int f = t->m_flags;
    if (!(f & 0x100)) {
        Id_t* id;
        if (!(f & 0x400) && !(f & 0x200)) {          // a scalar: its managed name from the native-to-managed table
            NativeIdDict::bucket_t* b = pNativeToManagedIds->FindBucket((unsigned short)f, false);
            id = b ? b->m_value : 0;
        } else {
            id = t->m_tag->m_name;                   // an enum / class: the tag's own name
        }
        unsigned short* name = Utf8ToHeapWide(id->m_str);
        unsigned short* ns = Utf8ToHeapWide(CLRID(0x10a8ada8)->m_str);
        unsigned short* full = CombineNamespaceAndTypeName(ns, name, true);
        hr = ComCall(m_pEmit, EMIT_DefineTypeRefByName, assemblyMgr.m_mscorlib->m_tkScope, full, &tok);
        if (hr >= 0)
            return tok;
        fatal_varargs(FATAL_MD, "DefineTypeRefByName", hr, hr);
    }
    CorSigEncode sig(CorSigEncode::Kind_Def);
    sig.EncodeType(t);
    hr = ComCall(m_pEmit, EMIT_GetTokenFromTypeSpec, sig.m_buf, sig.m_len, &tok);
    if (hr >= 0)
        return tok;
    fatal_varargs(FATAL_MD, "GetTokenFromTypeSpec", hr, hr);
    return 0;
}

// @ 0x10a67310
// regs: t eax
Symbol_t* MetaDataEmitter::GetTokenSymFor_va_arg(Type_t const* t)
{
    if (((t->m_flags >> 9) & 1) && ((t->m_tag->m_name->m_f8 >> 22) & 1))     // an enum passed as its int
        t = gTypeInt;
    Id_t* id = GetIdForTypeDname(t, 0, false);
    Symbol_t* sym;
    if (NewTokenSymbol(id, &sym)) {
        ComPlusTypeTokenSymMetaData_t* md = new (LIFE_0) ComPlusTypeTokenSymMetaData_t;
        if (md) {
            md->m_token = 0x01000000;
            md->m_scope = assemblyMgr.m_module->m_scope;
            md->m_type = t;
        }
        pComPlusDict->FindBucket(sym, true)->m_value = md;
    }
    return sym;
}

// @ 0x10a673b0
// regs: sym ebx
unsigned long __fastcall GetVarargFuncTokenCode(Symbol_t* sym)
{
    if (pVarargCodeDict == 0) {
        pVarargCodeDict = dict_new<VarargCodeDict, 31, 32>(LIFE_0);
    } else {
        VarargCodeDict::bucket_t* b = pVarargCodeDict->FindBucket(sym, false);
        if (b && b->m_value)
            return b->m_value;
    }
    unsigned long code = ++gVarargTokenCounter;
    pVarargCodeDict->FindBucket(sym, true)->m_value = code;
    return code;
}

// @ 0x10a67420
// regs: fn eax, args ecx
Type_t const* __fastcall SynthesizeFuncTypeFromArgs(Type_t const* fn, s_tree* args)
{
    int n = 0;
    for (s_tree* a = args; a; a = a->m_link) {
        n++;
        if (a->m_flags & 8) {
            n = -1;
            break;
        }
        if ((a->m_flags & 7) != 2)
            break;
    }
    if (n == 0)
        return fn;
    FormalTypes* ft = (FormalTypes*)HeapManager::ActiveHeaps[LIFE_3].AllocEven(n * 4 + 8);
    ft->m_count = n;
    s_tree* a = args->m_next;
    Type_t const** out = ft->m_types;
    do {
        *out = a->m_expr->m_type;
        a = a->m_next;
        n--;
        out++;
    } while (n > 0);
    s_flist* hashed = hash_flist((s_flist*)ft);
    return fn->updateFormalList(hashed);
}

// @ 0x10a674a0
// regs: sym ecx (this folded)
Symbol_t* MetaDataEmitter::GetTokenSymForVarargCall(Symbol_t* sym, s_tree* args)
{
    if (Nerrors != 0 || args == 0)
        return 0;
    if (args->m_type != gTypeVarargFn && !TypesAreEqualFullCheck(args->m_type, gTypeVarargFn))
        return 0;
    unsigned long code = GetVarargFuncTokenCode(sym);
    char buf[0xc0];
    _snprintf_s(buf, 0xc0, (size_t)-1, "$VarArgTok$%ld$", code);
    Type_t const* fn = SynthesizeFuncTypeFromArgs(sym->m_type, args);
    Id_t* id = GetIdForTypeDname(fn, 0, false);
    Symbol_t* tokSym;
    if (NewTokenSymbol(id, &tokSym)) {
        s_tree* pruned = args->PruneArgumentExpressions(LIFE_0);
        ComPlusVarargCallSiteMetaData_t* md = new (LIFE_0) ComPlusVarargCallSiteMetaData_t;
        if (md) {
            md->m_token = 0x0a000000;
            md->m_scope = assemblyMgr.m_module->m_scope;
            md->m_sym = sym;
            md->m_args = pruned;
        }
        pComPlusDict->FindBucket(tokSym, true)->m_value = md;
    }
    return tokSym;
}

// @ 0x10a675b0
// regs: t ebx
Symbol_t* MetaDataEmitter::GetTokenSymForFuncPtrCall(Type_t const* t, s_tree* args)
{
    if (Nerrors != 0)
        return 0;
    Type_t const* fn = SynthesizeFuncTypeFromArgs(t, args);
    Id_t* id = GetIdForTypeDname(fn, 0, false);
    Symbol_t* tokSym;
    if (NewTokenSymbol(id, &tokSym)) {
        s_tree* pruned = 0;
        if (args)
            pruned = args->PruneArgumentExpressions(LIFE_0);
        ComPlusFuncPtrCallMetaData_t* md = new (LIFE_0) ComPlusFuncPtrCallMetaData_t;
        if (md) {
            md->m_token = 0x0a000000;
            md->m_scope = assemblyMgr.m_module->m_scope;
            md->m_type = t;
            md->m_args = pruned;
        }
        pComPlusDict->FindBucket(tokSym, true)->m_value = md;
    }
    return tokSym;
}

// @ 0x10a67660
void MetaDataEmitter::SaveMetadata()
{
    // <Basename> + L"md" (the original builds this in a std::basic_string<unsigned short>)
    unsigned short* base = Utf8ToHeapWide((unsigned char*)Basename);
    unsigned int cch = 0;
    while (base[cch])
        cch++;
    unsigned short* path = (unsigned short*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((cch + 3) * 2 + 3 & ~3u);
    memcpy(path, base, cch * 2);
    path[cch] = 'm';
    path[cch + 1] = 'd';
    path[cch + 2] = 0;
    long hr = ComCall(m_pEmit, EMIT_Save, path, 0u);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "Save", hr, hr);
    Release();
}

// @ 0x10a67720
// regs: sym eax, md [esp+4]
void __fastcall AssociatedComPlusMetaDataWithSymbol(Symbol_t* sym, ComPlusMetaData_t* md)
{
    pComPlusDict->FindBucket(sym, true)->m_value = md;
}

// @ 0x10a67740
// regs: sym esi
ComPlusMemberMetaData_t* __fastcall GetComPlusMetaDataForMember(Symbol_t* sym)
{
    SymMetaDict::bucket_t* b = pComPlusDict->FindBucket(sym, false);
    return b ? (ComPlusMemberMetaData_t*)b->m_value : 0;
}

// @ 0x10a67740 (ICF alias of GetComPlusMetaDataForMember)
ComPlusTagMetaData_t* __fastcall GetComPlusMetaDataForTag(Symbol_t* sym)
{
    SymMetaDict::bucket_t* b = pComPlusDict->FindBucket(sym, false);
    return b ? (ComPlusTagMetaData_t*)b->m_value : 0;
}

// @ 0x10a67780
// regs: name ecx
unsigned char* __fastcall SearchForDLL(unsigned char* name, bool fFlag)
{
    unsigned char found[0x30a];
    unsigned char const* src = found;
    if (strchr(Path_chars, *name) == 0 && (*name == 0 || name[1] != ':')) {
        if (CheckFileAtPath(found, name, true, true, 0, 0x30a, true) == -1) {
            wchar_t sysdir[0x104];
            sysdir[0] = 0;
            bool fOk = false;
            if (!PchC.m_f40) {
                unsigned long cch;
                long hr = ComCall(mdEmitter.m_pDispenser, DISP_GetCORSystemDirectory, sysdir, 0x104ul, &cch);
                if (hr < 0)
                    fatal_varargs(FATAL_MD, "GetCORSystemDirectory", hr, hr);
                if (cch > 2 && wcschr(L"\\:/", sysdir[cch - 2]) == 0 && cch < 0x103) {
                    wcscat_s(sysdir, 0x104, L"\\");
                    cch++;
                }
                wcsncpy_s(sysdir + (cch - 1), 0x105 - cch, (wchar_t*)UTF8ToW((char const*)name, LIFE_3), (size_t)-1);
                if (!PchC.m_f40 && _waccess_s(sysdir, 0) == 0) {
                    strncpy_s((char*)found, 0x30a, WToUTF8((unsigned short const*)sysdir, LIFE_3), (size_t)-1);
                    fOk = true;
                }
            }
            if (!fOk) {
                if (in_standard(name, fFlag, 0, 0, true, false) != 0 &&
                    !SearchAlongEnvVar((char const*)name, 0, (char*)found, 0x30a)) {
                    mdEmitter.Release();
                    fatal_varargs((FatalNumber)0x6b, name);
                }
            }
        }
    } else {
        unsigned short* w = Utf8ToHeapWide(name);
        if (_waccess_s((wchar_t*)w, 0) != 0)
            return 0;
        src = name;
    }
    char* dst = (char*)HeapManager::ActiveHeaps[LIFE_3].AllocEven(0x30c);
    return FullPath(dst, (char const*)src, 0x30c) ? (unsigned char*)dst : 0;
}

// @ 0x10a679a0
void __fastcall InitializeNativeToManagedIdsDict()
{
    if (pNativeToManagedIds != 0)
        return;
    // native type kind -> the managed type's name (System.Int32 ...); the first key is static, the rest are set at run time
    static struct { unsigned short key; Id_t* id; } tbl[20] = {
        { 0x10, CLRID(0x10a8ad74) },
        { 0x11, (PchC.m_f04 || !PchC.m_f08) ? CLRID(0x10a8ad7c) : CLRID(0x10a8ad80) },
        { 0x2011, CLRID(0x10a8ad7c) },
        { 0x4011, CLRID(0x10a8ad80) },
        { 0x12, CLRID(0x10a8ad84) },
        { 0x2012, CLRID(0x10a8ad84) },
        { 0x4012, CLRID(0x10a8ad88) },
        { 0x13, CLRID(0x10a8ad8c) },
        { 0x2013, CLRID(0x10a8ad8c) },
        { 0x4013, CLRID(0x10a8ad90) },
        { 0x14, CLRID(0x10a8ad8c) },
        { 0x2014, CLRID(0x10a8ad8c) },
        { 0x4014, CLRID(0x10a8ad90) },
        { 0x19, CLRID(0x10a8ad94) },
        { 0x2019, CLRID(0x10a8ad94) },
        { 0x4019, CLRID(0x10a8ad98) },
        { 0x26, CLRID(0x10a8ad9c) },
        { 0x27, CLRID(0x10a8ada0) },
        { 0x28, CLRID(0x10a8ada0) },
        { 0x40, CLRID(0x10a8ada4) },
    };
    pNativeToManagedIds = dict_new<NativeIdDict, 31, 32>(LIFE_0);
    for (unsigned int i = 0; i < 20; i++)
        pNativeToManagedIds->FindBucket(tbl[i].key, true)->m_value = tbl[i].id;
}

// @ 0x10a67b70
// regs: a edx
void AssemblyManager::AddAssembly(ImportAssemblyMetaData* a)
{
    ImportAssemblyMetaData* p = m_head;
    if (p == 0) {
        m_head = a;
        return;
    }
    while (p->m_next)
        p = p->m_next;
    p->m_next = a;
}

// @ 0x10a67b90
// regs: a eax
void AssemblyManager::ReopenAssembly(ImportAssemblyMetaData* a)
{
    long hr = mdEmitter.ImportFile(a);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "ImportFile", hr, hr);
    for (ImportScopeMetaData* s = a->m_scope; s; s = s->m_next) {
        void* pScope;
        hr = ComCall(mdEmitter.m_pALink, ALINK_GetScope, 0x20000000u, a->m_mdAssembly, s->m_mdFile, &pScope);
        if (hr < 0)
            fatal_varargs(FATAL_MD, "GetScope2", hr, hr);
        hr = ComCall(pScope, 0, &IID_IMetaDataImport2, &s->m_import);            // QueryInterface
        if (hr < 0) {
            hr = ComCall(pScope, 0, &IID_IMetaDataImport, &s->m_import);
            if (hr < 0)
                fatal_varargs(FATAL_MD, "QueryInterface", hr, hr);
        }
        ComRelease(pScope);
    }
}

// @ 0x10a67c40
void AssemblyManager::InvalidateEmitTokensForPchUse()
{
    SymMetaDict* d = pComPlusDict;
    for (unsigned int i = 0; i < d->m_nBuckets; i++) {
        for (SymMetaDict::bucket_t* b = d->m_buckets[i]; b; b = b->m_next) {
            ComPlusMetaData_t* md = b->m_value;
            if (md->m_scope == m_module->m_scope) {
                unsigned int cls = md->m_token & 0xff000000;
                if (cls == 0x6000000 || cls == 0x2000000 || cls == 0x4000000 || cls == 0x1b000000)
                    ((unsigned long*)md)[3] = 0;     // the second token (ComPlusTagMetaData_t::m_tokDef et al.)
            }
            md->m_token = 0;
        }
    }
}

// @ 0x10a67cc0
unsigned int MetaDataEmitter::GetMemberRefForDecoratedNameAttribute()
{
    if (!ENC_TOKEN_OK(m_tokDecoratedName))
        InitializeCustomAttribute(CLRID(0x10a8ae00), 0, &m_tokDecoratedName);
    return m_tokDecoratedName;
}

// @ 0x10a67cf0
void ComPlusArgIteratorTokenSymMetaData_t::UpdateEmitTokenForPchUse()
{
    m_token = mdEmitter.GetArgIteratorMemberRef(m_intrin);
}

// @ 0x10a67d00
void ComPlusTypeTokenSymMetaData_t::UpdateEmitTokenForPchUse()
{
    unsigned int f = m_type->m_flags;
    if ((f >> 10) & 1)
        m_token = mdEmitter.GetEmitTokenForTag(m_type->m_tag);
    else
        m_token = mdEmitter.GetTokenFromFEtype(m_type);
}

// @ 0x10a67d30
void ComPlusVarargCallSiteMetaData_t::UpdateEmitTokenForPchUse()
{
    CorSigEncode sig(CorSigEncode::Kind_Ref);
    sig.m_f21 = true;
    sig.EncodeFunction(m_sym, 0, m_args);
    unsigned short* name = mdEmitter.GetSymbolNameInMetadata(m_sym, true, false);
    long hr = ComCall(mdEmitter.m_pEmit, EMIT_DefineMemberRef, 0x1000000u, name, sig.m_buf, sig.m_len, &m_token);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "DefineMemberRef", hr, hr);
    mdEmitter.DefineCompilerCustomMetaData(m_sym, m_token);
}

// @ 0x10a67db0
void ComPlusFuncPtrCallMetaData_t::UpdateEmitTokenForPchUse()
{
    CorSigEncode sig(CorSigEncode::Kind_Ref);
    sig.EncodeFunction(0, m_type, m_args);
    long hr = ComCall(mdEmitter.m_pEmit, EMIT_GetTokenFromSig, sig.m_buf, sig.m_len, &m_token);
    if (hr < 0)
        fatal_varargs(FATAL_MD, "GetTokenFromSig", hr, hr);
}

// @ 0x10a67e10
template<class T, int A, int B> void NameBuffer_t<T, A, B>::Release()
{
    static bool fAlreadyDone;
    if (!fAlreadyDone) {
        fAlreadyDone = true;
        m_scratch.m_fCreated = false;
        int i = 0;
        while (CScratchBuffer::m_buffers[i] != &m_scratch)
            i++;
        CScratchBuffer::m_buffers[i] = 0;
        VirtualFree(m_scratch.m_pBase, 0, MEM_RELEASE);
    }
}
template class NameBuffer_t<unsigned short, 1024, 65536>;

// @ 0x10a67e60
template SymMetaDict* __fastcall dict_new<SymMetaDict, 2039, 2048>(lifetime_e);
// @ 0x10a67eb0
template TypeTagDict* __fastcall dict_new<TypeTagDict, 61, 64>(lifetime_e);

// @ 0x10a67f00
template<class K, class V> bool FastMap<K, V>::insert(K const& key, V const& value)
{
    Tree* t = (Tree*)HeapManager::ActiveHeaps[m_life].AllocEven(sizeof(Tree));
    if (t) {
        t->m_key = key;
        t->m_value = value;
        t->m_left = 0;
        t->m_right = 0;
    }
    if (insert(t))
        return true;
    m_root->m_value = value;
    return false;
}

// @ 0x10a67f70
template NativeIdDict::bucket_t* NativeIdDict::FindBucket(unsigned short, bool);

// @ 0x10a68020
template<class K, class V> bool FastMap<K, V>::insert(Tree* t)
{
    if (m_root) {
        if (splay(t->m_key))
            return false;
        K k = t->m_key;
        if (k < m_root->m_key) {
            t->m_left = m_root->m_left;
            t->m_right = m_root;
            m_root->m_left = 0;
            m_root = t;
            return true;
        }
        if (m_root->m_key < k) {
            t->m_right = m_root->m_right;
            t->m_left = m_root;
            m_root->m_right = 0;
        }
    }
    m_root = t;
    return true;
}

// @ 0x10a680a0
// Top-down splay: brings the node for `key` (or its neighbour) to the root; true when found.
template<class K, class V> bool FastMap<K, V>::splay(K const& key) const
{
    Tree* self_root = m_root;
    Tree header;
    header.m_left = 0;
    header.m_right = 0;
    if (self_root == 0)
        return false;
    Tree* l = &header;
    Tree* r = &header;
    bool found = false;
    Tree* t = self_root;
    for (;;) {
        if (key < t->m_key) {
            if (t->m_left == 0)
                break;
            if (key < t->m_left->m_key) {
                Tree* y = t->m_left;
                t->m_left = y->m_right;
                y->m_right = t;
                t = y;
                if (t->m_left == 0)
                    break;
            }
            r->m_left = t;
            r = t;
            t = t->m_left;
        } else if (t->m_key < key) {
            if (t->m_right == 0)
                break;
            if (t->m_right->m_key < key) {
                Tree* y = t->m_right;
                t->m_right = y->m_left;
                y->m_left = t;
                t = y;
                if (t->m_right == 0)
                    break;
            }
            l->m_right = t;
            l = t;
            t = t->m_right;
        } else {
            found = true;
            break;
        }
    }
    l->m_right = t->m_left;
    r->m_left = t->m_right;
    t->m_left = header.m_right;
    t->m_right = header.m_left;
    const_cast<FastMap*>(this)->m_root = t;
    return found;
}
template class FastMap<unsigned int, unsigned int>;

// @ 0x10a68160
// MDWorkListItem::`vcall'{4,{flat}}': the thunk behind a pointer-to-virtual-member (used by std::for_each in Initialize)
// compiler-generated: taking the address of the virtual member emits mov eax,[ecx]; jmp [eax+4]
void (MDWorkListItem::*g_pfnMDWorkItemUpdate)() = &MDWorkListItem::UpdateEmitTokenForPchUse;

// @ 0x10a68170
// regs: this esi, names ebx
void Symbol_t::SetParameterNames(ParameterNames_t* names)
{
    AttrNode* n = m_attrs;
    while (n && n->m_kind != 0xe)
        n = n->m_next;
    if (n == 0) {
        n = new (LIFE_0) AttrNode;
        if (n) {
            n->m_kind = 0xe;
            n->m_next = 0;
            n->m_value = 0;
            n->m_next = m_attrs;
            m_attrs = n;
        }
    }
    n->m_value = names;
}

// @ 0x10a681d0
ImportScopeMetaData::ImportScopeMetaData()
{
    m_cap = 0x40;
    m_count = 0;
    m_array = HeapManager::ActiveHeaps[LIFE_0].AllocEven(0x100);
}

// @ 0x10a68210
void CorSigEncode::Grow()
{
    unsigned long old = m_cap;
    m_cap = old * 2;
    unsigned char* nb = (unsigned char*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((old * 2 + 3) & ~3u);
    memcpy(nb, m_buf, m_len);
    m_buf = nb;
    m_cur = nb + m_len;
}

// @ 0x10a68280
// regs: v eax, pb ecx
unsigned long __fastcall CorSigCompressData(unsigned long v, void* pb)
{
    unsigned char* p = (unsigned char*)pb;
    if (v < 0x80) {
        p[0] = (unsigned char)v;
        return 1;
    }
    if (v < 0x4000) {
        p[1] = (unsigned char)v;
        p[0] = (unsigned char)(v >> 8) | 0x80;
        return 2;
    }
    if (v < 0x20000000) {
        p[0] = (unsigned char)(v >> 24) | 0xc0;
        p[1] = (unsigned char)(v >> 16);
        p[3] = (unsigned char)v;
        p[2] = (unsigned char)(v >> 8);
        return 4;
    }
    return (unsigned long)-1;
}

// @ 0x10a682e0
// regs: this eax, tok ecx
void CorSigEncode::EncodeToken(unsigned int tok)
{
    if (m_cap - m_len < 4)
        Grow();
    unsigned long n = CorSigCompressToken(tok, m_cur);
    m_len += n;
    m_cur += n;
}

// @ 0x10a68310
// regs: tok ecx, pb edx
unsigned long __fastcall CorSigCompressToken(unsigned int tok, void* pb)
{
    if ((tok & 0xffffff) > 0x3ffffff)
        return (unsigned long)-1;
    unsigned int table = tok & 0xff000000;
    unsigned int rid = tok & 0xffffff;
    if (table == 0x1000000)                          // TypeRef
        return CorSigCompressData((rid << 2) | 1, pb);
    if (table == 0x1b000000)                         // TypeSpec
        return CorSigCompressData((rid << 2) | 2, pb);
    return CorSigCompressData(rid << 2, pb);         // TypeDef
}

// @ 0x10a68380
// regs: this eax
Type_t const* Type_t::updateArraySubscript(unsigned int) const
{
    if (m_aux != 0) {
        Type_t copy = *this;
        copy.m_aux = 0;
        return hash_type(&copy);
    }
    return this;
}

// @ 0x10a683c0
// regs: this eax, e ecx
void CorSigEncode::EncodeElementType(CorElementType e)
{
    Put((unsigned char)e);
}

// the global emitter (its constructor is the function at 0x10a64b50)
MetaDataEmitter mdEmitter;                                                                  // 0x10abc698
