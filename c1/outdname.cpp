// outdname.obj: decorated names for symbols and types (c1.dll 0x10a2c340-0x10a2e02b, 46 functions + 2 statics).
//
// Builds the Microsoft decorated ("?name@@YAHH@Z" style) names that the compiler hands to the linker: the DN_*
// functions append one production of the grammar to a buffer and return the new end; zeroTermDname terminates the
// name, replacing a name too long for a COFF symbol (0x1000 bytes) with an MD5-based one. Names accumulate in one
// static NameBuffer_t (4 KB of committed pages from a 1 MB reservation, shared via CScratchBuffer). The back-reference
// tables (first ten names, first ten argument types) are file globals reset at the start of every name.
// First draft: see src/c1/outdname.md.
#include "c1.h"
#include <stdarg.h>

#define C1_FILE "outdname.c"

/* local declarations: to merge into the shared headers */

enum e_token_t { };
enum WarningNumber { };
enum DN_DT_for_e { DN_DT_0 = 0, DN_DT_RETURN = 1, DN_DT_2 = 2 };       // how a data type is being named
enum SpecialCodes_e { SC_0 = 0, SC_1 = 1, SC_2 = 2, SC_3 = 3 };

class Symbol_t;
class Type_t;
struct Id_t;
struct s_tree;
struct s_flist;
struct s_string;
class SegState_t;

struct Id_t {                                        // interned identifier
    int m_x0;
    char* m_name;                                    // +0x04
    unsigned long m_flags;                           // +0x08
};

struct s_flist {                                     // formal parameter list of a function type
    int m_count;                                     // +0x00
    int m_x4;
    Type_t const* m_formal[1];                       // +0x08
};

struct s_string {                                    // a string literal
    char* m_pch;                                     // +0x00
    unsigned int m_cb;                               // +0x04 [I]
};

class Type_t {                                       // 0x14 bytes
public:
    unsigned short m_flags;                          // +0x00 0x100 derived (pointer/array/function/reference ...)
    unsigned short m_bits;                           // +0x02 qualifiers and calling convention
    Type_t const* m_sub;                             // +0x04
    void* m_info;                                    // +0x08 tag symbol for classes, flist for functions, dimension
    unsigned long m_x0c;
    unsigned long m_x10;                             // +0x10 (a Type_t* in generic wrappers)

    Type_t const* getFirstNonArrayType() const;                                // 0x10a05e40
    Type_t const* getMostBasicType() const;                                    // 0x10a05e80
    Type_t const* SubstituteCallingConvention(unsigned short) const;
    bool isGeneric() const;                                                    // 0x10a2df00
    bool isReferenceToFunction() const;                                        // 0x10a2df30
    bool isAnyReference() const;                                               // 0x10a2df50
    bool isPTM() const;                                                        // 0x10a2df90
    bool isSingleIndirection() const;                                          // 0x10a2dfb0
};
C1_SIZE(Type_t, 0x14);

struct SymAttr_t {                                   // a symbol's attribute list node
    int m_tag;                                       // +0x00 3 = containing function, 9 = intrinsic id
    SymAttr_t* m_next;                               // +0x04
    int m_value;                                     // +0x08
};

class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 6/7/8 functions, 10 data, 0x17 special
    unsigned char m_x01[3];
    unsigned char m_b4;                              // +0x04 bit 5: cbFormals computed
    unsigned char m_x05[3];
    Id_t* m_id;                                      // +0x08
    unsigned long m_x0c;
    SymAttr_t* m_attrs;                              // +0x10
    unsigned long m_x14;
    Type_t const* m_type;                            // +0x18
    unsigned long m_x1c;
    unsigned long m_sclass;                          // +0x20 low 3 bits storage class (3 static); bit 17; bits 22+ segment key
    unsigned long m_cbFormals;                       // +0x24
    unsigned char m_x28[6];
    unsigned char m_level;                           // +0x2e
};

class CRC32;
class SymbolTableManager_t {
public:
    unsigned char m_x00[0x20c];
    unsigned long m_crc32File;                       // +0x20c crc of the current file's name, 0 until computed
    void GetCRC32ForCurrentFileWorker();             // 0x10a56fa0
};

struct SegState_t {
    void* m_x0;
    void* m_x4;
    Symbol_t* m_seg;                                 // +0x08
};

class SegInfoDict_t {                                // Dictionary<unsigned long, Symbol_t*, ...>
public:
    Symbol_t* ValueAtKey(unsigned long key);                                   // 0x10a30b30
};

struct PchC_s {                                      // client-side switches (0x10a8b2e8)
    unsigned char m_x00[0x28];
    bool m_fConstSeg;                                // +0x28 [C 0x10a2c380]
    bool m_fFunctionSegs;                            // +0x29 [C 0x10a2c380]
    unsigned char m_x2a[0x3b - 0x2a];
    bool m_fClr;                                     // +0x3b /clr
};

class HashAPIWrapper {                               // CryptoAPI MD5 hash (not drafted)
public:
    HashAPIWrapper(unsigned char alg);
    void GetHash(unsigned char* pb, unsigned long cb);
    unsigned long m_hProv;
    HCRYPTHASH m_hHash;
};

// the shared scratch memory: every NameBuffer_t registers its slot here (private)
class CScratchBuffer {
public:
    unsigned long m_x[2];
private:
    static CScratchBuffer* m_buffers[];                                        // 0x10a9c7b0
    template<class C, int A, int B> friend class NameBuffer_t;
};

template<class C, int A, int B> class NameBuffer_t {
public:
    ~NameBuffer_t();                                                           // 0x10a2c340
    void Release();                                                            // 0x10a2de90
    C* m_p;                                          // +0x00 the name under construction (0x10abc5c8)
    CScratchBuffer m_scratch;                        // +0x04 slot registered in CScratchBuffer::m_buffers
    void* m_base;                                    // +0x0c the VirtualAlloc'ed reservation
    unsigned char m_x10;
    bool m_fAllocated;                               // +0x11
};

bool __cdecl warning(int level, WarningNumber, ...);                                      // 0x10a50aa0

// data (unnamed in the PDB: names ours)
extern NameBuffer_t<char, 4096, 1048576> g_nameBuf;  // 0x10abc5c8
extern char* g_dnStart;                              // 0x10a8a4d4 start of the name being built
extern char* g_dnMgdStart;                           // 0x10a8a4d8 start of the "$$J.." managed part, or 0
extern char* g_dnMgdEnd;                             // 0x10a8a4dc its end
extern int g_dnInManaged;                            // 0x10a8a4e0
extern int g_nNames;                                 // 0x10ab5f8c names remembered for back references
extern Id_t* g_names[10];                            // 0x10ab5f90
extern unsigned int g_nArgSeen;                      // 0x10ab5fb8 argument types remembered
extern Type_t const* g_argSeen[10];                  // 0x10ab5fbc
extern int g_dnDepth;                                // 0x10a8ca28 DN_ArgumentTypes nesting
extern char g_fDnPlain;                              // 0x10a8ca2c emit plain names (error recovery)
extern int g_dnDup;                                  // 0x10a8ca30 counter for names of symbols with errors
extern bool g_fNoWideE;                              // 0x10a8bc9d
extern bool g_fA0;                                   // 0x10a8bca0
extern bool g_f9F;                                   // 0x10a8bc9f
extern PchC_s PchC;                                  // 0x10a8b2e8
extern SymbolTableManager_t* g_symtab;               // 0x10a8a5e0
extern SegState_t** g_segData;                       // 0x10a8a52c
extern SegState_t** g_segConst;                      // 0x10a8a538
extern SegInfoDict_t* g_segInfoDict;                 // 0x10a8ad3c
extern Symbol_t* Current_function;
extern int Nerrors;
extern int g_nAtExit;                                // 0x10ab643c main.obj's table of destructors to run at exit
extern void (*g_atExit[0x80])();                     // 0x10ab6440

// other modules
Type_t const* __fastcall hash_type(Type_t*);                                              // 0x10a43640
bool __fastcall TypesAreEqualFullCheck(Type_t const*, Type_t const*);                    // 0x10a44220
Id_t* __fastcall GetIdForString(char const*);                                            // 0x10a06de0
unsigned long __fastcall cbFormals(s_flist*);                                            // 0x10a29d90
template<int N> int __cdecl sprintf(char (&)[N], char const*, ...);
template<> int __cdecl sprintf<16>(char (&)[16], char const*, ...);

// forward declarations of this file's functions
char* __fastcall DN_BasicDataType(char*, Type_t const*);
char* __fastcall DN_PrimaryDataType(char*, Type_t const*, SpecialCodes_e);
char* __fastcall DN__DataType(char*, Type_t const*, DN_DT_for_e);
char* __fastcall DN__DataIndirectType(char*, Type_t const*, int);
char* __fastcall DN_FunctionIndirectType(char*, Type_t const*);
char* __fastcall DN_CallingConvention(char*, Type_t const*);
char* __fastcall DN_ArgumentTypes(char*, Type_t const*);
char* __fastcall DN_ArrayType(char*, Type_t const*);
char* __fastcall DN_PointerType(char*, Type_t const*);
char* __fastcall DN_PointerDataType(char*, Type_t const*);
char* __fastcall DN_ReferenceType(char*, Type_t const*);
char* __fastcall DN_BasedType(char*, Type_t const*);
char* __fastcall DN_Zname(char*, Id_t*, bool);
char* __fastcall DN_Scope(char*, Symbol_t*);
char* __fastcall DN_Dimension(char*, unsigned __int64);
char* __fastcall DN_ECSUName(char*, Symbol_t*);
char* __fastcall DN_SymFunctionType(char*, Symbol_t*);
char* __fastcall DN_String(char*, char const*, unsigned int, bool);
char* __fastcall DN_Segment(char*, char const*);
char* __fastcall DN_StringChar(char*, char);
char* __fastcall DN_GetDnameForString(char*, char const*, char const*, unsigned int, bool);
void __fastcall SetCbFormalsForDnameSym(Symbol_t*);
void __fastcall zeroTermDname(char*, char*, unsigned int&);
bool __fastcall fIsStdOrFastCall(Symbol_t*);
char* __fastcall DN_Dname(char*, Symbol_t*, Symbol_t*);
char* __fastcall DN_FunctionType(char*, Type_t const*);
char* __fastcall DN_BasedMods(char*, unsigned short, Symbol_t*);
char* __fastcall TypeDname(char*, Type_t const*, bool);
void __cdecl outdname_tcf();

#define IS_FUNCTION_KIND(k) ((k) == 7 || (k) == 8 || (k) == 6)

// reset the per-name state: back-reference tables and the managed-name markers
#define DN_RESET() do { g_nArgSeen = 0; g_nNames = 0; g_dnMgdStart = 0; g_dnMgdEnd = 0; g_dnStart = g_nameBuf.m_p; } while (0)

/* end of local declarations */

// @ 0x10a2c340
template<> NameBuffer_t<char, 4096, 1048576>::~NameBuffer_t()
{
    if (m_fAllocated) {
        m_fAllocated = false;
        int i = 0;
        while (CScratchBuffer::m_buffers[i] != &m_scratch)
            i++;
        CScratchBuffer::m_buffers[i] = 0;
        VirtualFree(m_base, 0, MEM_RELEASE);
    }
}

// @ 0x10a2c380
char* __fastcall DN_GetSegmentNameForComdatString()
{
    char* r = 0;
    Symbol_t* seg;
    if (!Current_function || !PchC.m_fFunctionSegs) {
        SegState_t** pp = PchC.m_fConstSeg ? g_segConst : g_segData;
        seg = (*pp)->m_seg;
    } else {
        if (!((Current_function->m_sclass >> 22) & 1))
            return ".text";
        seg = g_segInfoDict->ValueAtKey(Current_function->m_sclass >> 22);
    }
    if (seg)
        r = seg->m_id->m_name;
    return r;
}

// @ 0x10a2c3f0
// regs: s esi, cch edi
char* __fastcall GetDnameForComdatString(s_string* s, bool fWide, bool)
{
    char* seg = DN_GetSegmentNameForComdatString();
    DN_RESET();
    char* e = DN_GetDnameForString(g_nameBuf.m_p, s->m_pch, seg, s->m_cb, fWide);
    if (e) {
        *e = '\0';
        return g_nameBuf.m_p;
    }
    return 0;
}

// @ 0x10a2c440
// A name of 0x1000 bytes or more: keep the first part, replace the rest with the MD5 of the whole name (32 hex
// digits), plus the managed-signature part ($$J...) if there is one. The result is 0xff bytes.
// regs: end ecx, start edi
void __fastcall zeroTermDname(char* end, char* start, unsigned int& cb)
{
    bool fManaged = g_dnMgdStart != 0 && start + 0xfe < g_dnMgdEnd;
    cb = 0xff;
    HashAPIWrapper h(0);
    if (!CryptHashData(h.m_hHash, (BYTE*)start, (DWORD)(end - start), 0))
        fatal(FATAL_ICE);
    unsigned char md[16];
    h.GetHash(md, 16);
    char* p = start + (cb - 1);
    unsigned int i = 0;
    do {
        p[0] = "0123456789abcdef"[md[i] & 0xf];
        p[-1] = "0123456789abcdef"[md[i] >> 4];
        p[-2] = "0123456789abcdef"[md[i + 1] & 0xf];
        p[-3] = "0123456789abcdef"[md[i + 1] >> 4];
        p[-4] = "0123456789abcdef"[md[i + 2] & 0xf];
        p[-5] = "0123456789abcdef"[md[i + 2] >> 4];
        p[-6] = "0123456789abcdef"[md[i + 3] & 0xf];
        p[-7] = "0123456789abcdef"[md[i + 3] >> 4];
        i += 4;
        p -= 8;
    } while (i < 16);
    if (fManaged) {
        char* q = g_dnMgdEnd;
        while (--q >= g_dnMgdStart)
            *p-- = *q;
        *p = '@';
    }
    if (!CryptDestroyHash(h.m_hHash))
        fatal(FATAL_ICE);
}

// @ 0x10a2c5d0
// regs: end esi
void __fastcall zeroTermDname(char* end, Symbol_t*)
{
    unsigned int cb = (unsigned int)(end - g_nameBuf.m_p);
    if (cb > 0xfff) {
        warning(1, (WarningNumber)0x1f7, 0x53);
        zeroTermDname(end, g_nameBuf.m_p, cb);
    }
    g_nameBuf.m_p[cb] = 0;
}

// @ 0x10a2c630
// regs: sym edi
char* __fastcall szDname(Symbol_t* scope, Symbol_t* sym)
{
    if ((sym->m_kind & 0x1f) == 0x17)
        return sym->m_id->m_name;
    DN_RESET();
    char* e = DN_Dname(g_nameBuf.m_p, scope, sym);
    zeroTermDname(e, sym);
    return g_nameBuf.m_p;
}

// @ 0x10a2c680
// regs: out eax, id esi
char* __fastcall DN_Zname(char* out, Id_t* id, bool)
{
    for (int i = 0; i < g_nNames; i++) {
        if (g_names[i] == id) {
            *out = (char)('0' + i);
            return out + 1;
        }
    }
    if (g_nNames < 10)
        g_names[g_nNames++] = id;
    char const* p = id->m_name;
    char c = *p;
    *out = c;
    while (c != '\0') {
        c = *++p;
        out++;
        *out = c;
    }
    *out = '@';
    return out + 1;
}

// @ 0x10a2c6e0
// regs: sym eax
char* __fastcall szCansiDname(Symbol_t* sym)
{
    char* buf = g_nameBuf.m_p;
    DN_RESET();
    unsigned char k = sym->m_kind & 0x1f;
    if (k == 7 || k == 8 || k == 6) {
        if (fIsStdOrFastCall(sym)) {
            int n = format(buf, "%s", 0x1800, sym->m_id->m_name);
            if (!(sym->m_b4 & 0x20))
                SetCbFormalsForDnameSym(sym);
            n += format(buf + n, "@%d", 0x1800, sym->m_cbFormals);
            zeroTermDname(buf + n, sym);
            return g_nameBuf.m_p;
        }
    }
    return sym->m_id->m_name;
}

// @ 0x10a2c790
// A number in decorated-name form: "A@" for 0, '0'..'9' for 1..10, else hex digits as 'A'..'P' then '@'.
char* __fastcall DN_Dimension(char* out, unsigned __int64 v)
{
    if (v == 0) {
        out[0] = 'A';
        out[1] = '@';
        return out + 2;
    }
    if (v <= 10) {
        *out = (char)('0' + (v - 1));
        return out + 1;
    }
    int shift = 60;
    while (shift != 0 && ((v >> shift) & 0xf) == 0)
        shift -= 4;
    for (; shift != 0; shift -= 4)
        *out++ = (char)('A' + ((v >> shift) & 0xf));
    *out++ = (char)('A' + (v & 0xf));
    *out++ = '@';
    return out;
}

// @ 0x10a2c860
// The storage-class letter of a pointer/reference: qualifier bits (const 1, volatile 2, based 0xc, member 0x10), with
// 'E' (64-bit) and 'I' (restrict) prefixes. how == 2: pointer in a function argument position.
// regs: out eax, type esi
char* __fastcall DN__DataIndirectType(char* out, Type_t const* t, int how)
{
    unsigned int f = t->m_flags;
    Type_t const* p = t;
    bool fFunc;
    unsigned int bits;
    if ((f & 0x103) == 0x101 && !(t->m_sub->m_flags & 0x100)) {
        fFunc = true;
        goto strip;
    }
    fFunc = false;
    if ((f & 0x10f) == 0x103 || !(f & 0x100)) {
strip:
        while (f & 0x100) {
            p = p->m_sub;
            f = p->m_flags;
        }
        bits = p->m_bits;
    } else {
        bits = t->m_bits;
    }
    if ((bits & 0x200) && !g_fNoWideE)
        *out++ = 'E';
    if (bits & 0x100)
        *out++ = 'I';
    unsigned char c = (bits & 8) ? 0xc : 0;
    if (!fFunc && (t->m_flags & 0x100)) {
        if ((t->m_flags & 0x103) == 0x101)
            goto finish;
        if (!g_f9F || how != 2) {
            Type_t const* q;
            if (t->isSingleIndirection()) {
                q = t->getMostBasicType();
            } else {
                q = t->m_sub;
                if ((q->m_flags & 0x103) == 0x101)
                    goto finish;
            }
            bits = q->m_bits;
        }
    }
    if (bits != 0) {
        if (bits & 0x20)
            c |= 1;
        if (bits & 0x40)
            c |= 2;
    }
finish:
    if ((t->m_flags & 0x10f) == 0x10a || (t->m_flags & 0x10f) == 0x10e)
        c |= 0x10;
    if (c < 0x19)
        *out = (char)(c + 'A');
    else
        *out = (char)(c + 0x17);
    if ((c & 0xc) != 0xc)
        return out + 1;
    return DN_BasedType(out + 1, t);
}

// @ 0x10a2c9c0
// regs: out eax, type esi
char* __fastcall DN_FunctionIndirectType(char* out, Type_t const* t)
{
    unsigned char c = (t->m_bits >> 1) & 4;
    if ((t->m_flags & 0x10f) == 0x10e || (t->m_flags & 0x10f) == 0x105)
        c |= 2;
    if (c < 4) {
        *out = (char)(c + '6');
    } else {
        *out++ = '_';
        *out = (char)(c + 'A');
    }
    if (c & 4)
        return DN_BasedType(out + 1, t);
    return out + 1;
}

// @ 0x10a2ca20
// regs: sym esi
char* __fastcall DN_SymFunctionType(char* out, Symbol_t* sym)
{
    out = DN_CallingConvention(out, sym->m_type);
    DN__DataType(out, sym->m_type, DN_DT_0);
    out = DN_ArgumentTypes(out, sym->m_type);
    *out = 'Z';
    return out + 1;
}

// @ 0x10a2ca60
// regs: type esi
char* __fastcall DN_FunctionType(char* out, Type_t const* t)
{
    out = DN_CallingConvention(out, t);
    DN__DataType(out, t, DN_DT_0);
    out = DN_ArgumentTypes(out, t);
    *out = 'Z';
    return out + 1;
}

// @ 0x10a2ca90
// regs: type eax
char* __fastcall TypeDname(char* out, Type_t const* t, bool)
{
    if (t->m_flags == 0x8102)
        t = hash_type((Type_t*)t->m_x10);
    char* e = DN__DataType(out, t, DN_DT_RETURN);
    char* start = g_nameBuf.m_p;
    unsigned int cb = (unsigned int)(e - start);
    if (cb > 0xfff) {
        warning(1, (WarningNumber)0x1f7, 0x54, t);
        zeroTermDname(e, start, cb);
    }
    start[cb] = 0;
    return start + cb + 1;
}

// @ 0x10a2cb40
char* __fastcall DN__DataType(char* out, Type_t const* t, DN_DT_for_e how)
{
    unsigned int f = t->m_flags;
    bool fStrip;
    if (how == DN_DT_RETURN)
        fStrip = !(f & 0x100);
    else
        fStrip = (f & 0x103) == 0x101 && !(t->m_sub->m_flags & 0x100);
    if (fStrip) {
        // a return type: void is 'X'; a class/enum value is "?" + storage class; else "?" + const/volatile letter
        Type_t const* b = t;
        while (b->m_flags & 0x100)
            b = b->m_sub;
        if (b->m_flags & 0x40) {
            *out = 'X';
            return out + 1;
        }
        Type_t const* inner = t;
        while (inner->m_flags & 0x100)
            inner = inner->m_sub;
        if (!(inner->m_flags & 0x9f0)) {
            *out = '?';
            out = DN__DataIndirectType(out + 1, inner, 0);
        } else {
            Type_t const* q = t;
            while (q->m_flags & 0x100)
                q = q->m_sub;
            unsigned char c = (q->m_bits & 0x20) != 0;
            q = t;
            while (q->m_flags & 0x100)
                q = q->m_sub;
            if (q->m_bits & 0x40)
                c |= 2;
            if (c) {
                out[0] = '?';
                out[1] = (char)(c + 'A');
                out += 2;
            }
        }
    }
    if (how != DN_DT_RETURN || fStrip) {
        if (how != DN_DT_RETURN && (t->m_flags & 0x103) == 0x101)
            t = t->m_sub;
        if (how == DN_DT_2 && PchC.m_fClr)
            g_dnInManaged = 1;
    }
    char* r = DN_PrimaryDataType(out, t, (SpecialCodes_e)(how == DN_DT_2));
    g_dnInManaged = 0;
    return r;
}

// @ 0x10a2cc90
char* __fastcall DN_PrimaryDataType(char* out, Type_t const* t, SpecialCodes_e how)
{
    unsigned int f = t->m_flags;
    if (((f & 0x100) && (f & 0x10f) == 0x100) || ((f & 0x100) && (f & 0x10f) == 0x104)) {
        *out = (t->m_bits & 0x40) ? 'B' : 'A';
        return DN_ReferenceType(out + 1, t);
    }
    if ((f & 0x103) == 0x101) {
        out[0] = '$';
        out[1] = '$';
        out[2] = 'A';
        out = DN_FunctionIndirectType(out + 3, t);
        out = DN_CallingConvention(out, t);
        DN__DataType(out, t, DN_DT_0);
        out = DN_ArgumentTypes(out, t);
        *out = 'Z';
        return out + 1;
    }
    if (how != SC_1 && ((f & 0x10f) == 0x103 || (f & 0x40))) {
        out[0] = '$';
        out[1] = '$';
        out[2] = 'B';
        return DN_PointerDataType(out + 3, t);
    }
    if (how == SC_2 || how == SC_3) {
        out[0] = '$';
        out[1] = '$';
        out[2] = 'C';
        out = DN__DataIndirectType(out + 3, t, 0);
    }
    return DN_BasicDataType(out, t);
}

// @ 0x10a2cde0
char* __fastcall DN_ReferenceType(char* out, Type_t const* t)
{
    if ((t->m_flags & 0x100) && (t->m_flags & 0x10f) == 0x100) {
        out = DN__DataIndirectType(out, t, 0);
        Type_t const* sub = t->m_sub;
        if ((sub->m_flags & 0x10f) == 0x103) {
            *out = 'Y';
            return DN_ArrayType(out + 1, sub);
        }
        return DN_BasicDataType(out, sub);
    }
    out = DN_FunctionIndirectType(out, t);
    Type_t const* sub = t->m_sub;
    out = DN_CallingConvention(out, sub);
    DN__DataType(out, sub, DN_DT_0);
    out = DN_ArgumentTypes(out, sub);
    *out = 'Z';
    return out + 1;
}

// @ 0x10a2ce70
char* __fastcall DN_BasicDataType(char* out, Type_t const* t)
{
    unsigned int f = t->m_flags;
    if (f == 0x100f)
        return out;
    if (f & 0x100) {
        unsigned char c;
        if (!g_fA0 || (f & 0x10f) != 0x103) {
            c = 'P';
        } else {
            *out++ = '_';
            c = 'O';
        }
        if ((f & 0x10f) != 0x103 || (!g_fA0 && !g_f9F)) {
            Type_t const* b = t;
            if ((f & 0x10f) == 0x103)
                b = t->m_sub->getFirstNonArrayType();
            if ((b->m_bits & 0x20) || f == 0x8102)
                c |= 1;
            b = t;
            if ((f & 0x10f) == 0x103)
                b = t->m_sub->getFirstNonArrayType();
            if (b->m_bits & 0x40)
                c |= 2;
        }
        *out = (char)c;
        return DN_PointerType(out + 1, t);
    }
    if (f & 0x9f0) {
        unsigned char c;
        switch (f & 0x1fff) {
        case 0x11: c = (f & 0x2000) ? 'C' : 'D'; break;
        case 0x12: c = 'F'; break;
        case 0x13: c = 'H'; break;
        case 0x14: c = 'J'; break;
        case 0x19: *out++ = '_'; c = 'J'; break;
        case 0x1a: *out++ = '_'; c = 'L'; break;
        case 0x26: c = 'M'; break;
        case 0x27: c = 'N'; break;
        case 0x28: c = 'O'; break;
        default: c = 'L'; break;
        }
        if (t->m_flags & 0x4000)
            c |= 1;
        *out++ = (char)c;
        return out;
    }
    // class, struct, union or enum
    if ((f & 0x40f) == 0x401 || t->isGeneric()) {
        *out++ = 'V';
    } else if ((f & 0x40f) == 0x402) {
        *out++ = 'U';
    } else if ((f & 0x40f) == 0x403) {
        *out++ = 'T';
    } else {
        if (f == 0x100d)
            return out;
        out[0] = 'W';
        out[1] = '4';
        out += 2;
    }
    return DN_ECSUName(out, (Symbol_t*)t->m_info);
}

// @ 0x10a2d080
char* __fastcall DN_PointerType(char* out, Type_t const* t)
{
    unsigned int k = t->m_flags & 0x10f;
    if (k != 0x102 && k != 0x103 && k != 0x10a) {
        out = DN_FunctionIndirectType(out, t);
        return DN_FunctionType(out, t->m_sub);
    }
    out = DN__DataIndirectType(out, t, 0);
    Type_t const* sub = t->m_sub;
    if (sub->m_flags & 0x40) {
        *out = 'X';
        return out + 1;
    }
    if ((sub->m_flags & 0x10f) == 0x103) {
        *out = 'Y';
        return DN_ArrayType(out + 1, sub);
    }
    return DN_BasicDataType(out, sub);
}

// @ 0x10a2d120
// regs: type eax, out ecx
char* __fastcall DN_PointerDataType(char* out, Type_t const* t)
{
    if (t->m_flags & 0x40) {
        *out = 'X';
        return out + 1;
    }
    if ((t->m_flags & 0x10f) == 0x103) {
        *out = 'Y';
        return DN_ArrayType(out + 1, t);
    }
    return DN_BasicDataType(out, t);
}

// @ 0x10a2d170
// The argument list of a function type: void is 'X'; repeated types become back references '0'..'9'; '@' ends a
// fixed list, 'Z' a variable one (the ellipsis type has flags 0x100d).
// regs: type eax
char* __fastcall DN_ArgumentTypes(char* out, Type_t const* ft)
{
    s_flist* fl = (s_flist*)ft->m_info;
    int n = fl->m_count;
    g_dnDepth++;
    Type_t const* const* pf = fl->m_formal;
    if (n == 0 || (n == 1 && ((*pf)->m_flags & 0x40))) {
        *out = 'X';
        g_dnDepth--;
        return out + 1;
    }
    bool fVar = false;
    do {
        n--;
        if (fVar)
            break;
        Type_t const* a = *pf;
        if (a->m_flags == 0x100d) {
            fVar = true;
            continue;
        }
        bool fFound = false;
        for (unsigned int i = 0; i < g_nArgSeen; i++) {
            Type_t const* s = g_argSeen[i];
            if ((a == s || TypesAreEqualFullCheck(a, s)) && ((a->m_flags == 0x8102) == (s->m_flags == 0x8102))) {
                *out++ = (char)('0' + i);
                fFound = true;
                break;
            }
        }
        if (!fFound) {
            char* e = DN_PrimaryDataType(out, a, SC_0);
            if (g_nArgSeen < 10 && e - out > 1)
                g_argSeen[g_nArgSeen++] = a;
            out = e;
        }
        pf++;
    } while (n != 0);
    if (!fVar) {
        *out = '@';
        g_dnDepth--;
        return out + 1;
    }
    *out = 'Z';
    g_dnDepth--;
    return out + 1;
}

// @ 0x10a2d2e0
// regs: type eax
char* __fastcall DN_ArrayType(char* out, Type_t const* t)
{
    int rank = 0;
    Type_t const* e = t;
    while ((e->m_flags & 0x10f) == 0x103) {
        e = e->m_sub;
        rank++;
    }
    out = DN_Dimension(out, (unsigned __int64)rank);
    e = t;
    do {
        rank--;
        out = DN_Dimension(out, *(unsigned __int64*)&e->m_info);
        e = e->m_sub;
    } while (rank != 0);
    if (!(e->m_flags & 0x100) && (e->m_bits & 0x7e0))
        return DN_PrimaryDataType(out, e, SC_2);
    return DN_PrimaryDataType(out, e, SC_0);
}

// @ 0x10a2d370
// regs: out eax, sym edi; bits on the stack
char* __fastcall DN_BasedMods(char* out, unsigned short bits, Symbol_t* sym)
{
    if ((bits & 0x18) == 8) {
        *out++ = '0';
        return out;
    }
    Type_t const* t = sym->m_type;
    unsigned int tbits = (t->m_flags & 0x100) ? t->m_bits : 0;
    if (tbits & 8) {
        *out++ = '5';
        out = DN_Zname(out, sym->m_id, false);
        out = DN_BasedType(out, t);
        out = DN_Scope(out, sym);
        *out++ = '@';
        return out;
    }
    *out++ = '2';
    out = DN_Zname(out, sym->m_id, false);
    out = DN_Scope(out, sym);
    *out++ = '@';
    return out;
}

// @ 0x10a2d3f0
char* __fastcall DN_BasedType(char* out, Type_t const* t)
{
    if ((t->m_flags & 0x103) == 0x101)
        t = t->m_sub;
    if ((t->m_flags & 0x10f) == 0x103) {
        *out++ = '9';
        return out;
    }
    unsigned short bits = t->m_bits;
    if ((bits & 0x18) != 0x18)
        return DN_BasedMods(out, bits, 0);
    return DN_BasedMods(out, bits, (Symbol_t*)t->m_info);
}

// @ 0x10a2d470
// A class/enum name: its Zname, plus "::<n>" for a local class (n = the nesting number) in /clr mode.
// regs: sym edi
char* __fastcall DN_ECSUName(char* out, Symbol_t* sym)
{
    out = DN_Zname(out, sym->m_id, false);
    if (sym->m_level > 1 && PchC.m_fClr) {
        Symbol_t* fn = Current_function;
        for (SymAttr_t* a = sym->m_attrs; a; a = a->m_next) {
            if (a->m_tag == 3) {
                fn = (Symbol_t*)a->m_value;
                break;
            }
        }
        if (fn) {
            char const* p = fn->m_id->m_name;
            char c = *p;
            while (c != '\0') {
                p++;
                *out++ = c;
                c = *p;
            }
            *out++ = ':';
            *out++ = ':';
            char num[16];
            sprintf<16>(num, "%d", (int)sym->m_level);
            char* q = num;
            c = *q;
            while (c != '\0') {
                q++;
                *out++ = c;
                c = *q;
            }
        }
    }
    *out = '@';
    return out;
}

// @ 0x10a2d550
// "??_C@_" + '0'/'1' (narrow/wide) + length + signature + the string's characters (first 32) [+ segment signature]
// regs: out eax, s ecx, seg ebx
char* __fastcall DN_GetDnameForString(char* out, char const* s, char const* seg, unsigned int cb, bool fWide)
{
    out[0] = '?';
    out[1] = '?';
    out[2] = '_';
    out[3] = 'C';
    out[4] = '@';
    out[5] = '_';
    out[6] = fWide ? '1' : '0';
    char* e = DN_Dimension(out + 7, (unsigned __int64)cb);
    static unsigned long sig;
    sig = (unsigned long)-1;
    sig = SigForPbCb((unsigned char const*)s, fWide ? cb * 2 : cb, sig);
    e = DN_Dimension(e, (unsigned __int64)sig);
    e = DN_String(e, s, cb, fWide);
    if (seg)
        e = DN_Segment(e, seg);
    return e;
}

// @ 0x10a2d5f0
char* __fastcall DN_String(char* out, char const* s, unsigned int cch, bool fWide)
{
    if (fWide) {
        unsigned int n = cch >> 1;
        if (n > 0x20)
            n = 0x20;
        for (unsigned int i = 0; i < n; i++) {
            unsigned short w = ((unsigned short const*)s)[i];
            DN_StringChar(out, (char)(w >> 8));
            out = DN_StringChar(out, (char)w);
        }
    } else {
        unsigned int n = cch > 0x20 ? 0x20 : cch;
        for (unsigned int i = 0; i < n; i++)
            out = DN_StringChar(out, s[i]);
    }
    *out = '@';
    return out + 1;
}

// @ 0x10a2d670
// regs: seg esi
char* __fastcall DN_Segment(char* out, char const* seg)
{
    char const* d = strchr(seg, '$');
    unsigned int cb = d ? (unsigned int)(d - seg) : (unsigned int)strlen(seg);
    static unsigned long sig;
    sig = (unsigned long)-1;
    sig = SigForPbCb((unsigned char const*)seg, cb, sig);
    return DN_Dimension(out, (unsigned __int64)sig);
}

// @ 0x10a2d6e0
// One character of a string literal: letters, digits, '_' and '$' as themselves, else '?' + a code.
char* __fastcall DN_StringChar(char* out, char c)
{
    unsigned char b = (unsigned char)c;
    if ((!isalnum(b) || (signed char)c < 0) && c != '_' && c != '$') {
        *out++ = '?';
        if (isalpha(c & 0x7f)) {
            *out++ = (char)(c & 0x7f);
            return out;
        }
        char code;
        switch ((int)(signed char)c) {
        case 9: code = '7'; break;
        case 10: code = '6'; break;
        case 0x20: code = '5'; break;
        case 0x27: code = '8'; break;
        case 0x2c: code = '0'; break;
        case 0x2d: code = '9'; break;
        case 0x2e: code = '4'; break;
        case 0x2f: code = '1'; break;
        case 0x3a: code = '3'; break;
        case 0x5c: code = '2'; break;
        default:
            *out++ = '$';
            *out++ = (char)('A' + ((b >> 4) & 0xf));
            *out++ = (char)('A' + (b & 0xf));
            return out;
        }
        *out++ = code;
        return out;
    }
    *out++ = c;
    return out;
}

// @ 0x10a2d850
// The name of a function-local static for C-ANSI debug info: ?<name>@?<n>??<function>@@9@9
// regs: sym esi
char* __fastcall CANSI_IdForLocalStaticData(Symbol_t* sym, unsigned short n)
{
    char* buf = g_nameBuf.m_p;
    g_dnStart = buf;
    char const* name = sym->m_id->m_name;
    *buf = '?';
    char c = *name;
    DN_RESET();
    char* p = g_dnStart;
    while (p++, c != '\0') {
        name++;
        *p = c;
        c = *name;
    }
    p[0] = '@';
    p[1] = '?';
    p = DN_Dimension(p + 2, (unsigned __int64)n);
    p[0] = '?';
    p[1] = '?';
    char* q = p + 2;
    if (sym->m_id == Current_function->m_id) {
        *q++ = '0';
    } else {
        char const* fn = Current_function->m_id->m_name;
        c = *fn;
        while (c != '\0') {
            fn++;
            *q++ = c;
            c = *fn;
        }
    }
    char const* tail = "@@9@9";
    c = '@';
    do {
        tail++;
        *q++ = c;
        c = *tail;
    } while (c != '\0');
    *q = '\0';
    return g_nameBuf.m_p;
}

// @ 0x10a2d920
// The bytes of a function's formals (for @n decoration of __stdcall/__fastcall names), 0 for a variable list.
// regs: sym esi
void __fastcall SetCbFormalsForDnameSym(Symbol_t* sym)
{
    Type_t const* t = sym->m_type;
    Type_t const* ft = (t->m_flags & 0x100) ? t : 0;
    unsigned long cb = 0;
    if (!((ft->m_bits >> 13) & 1)) {
        cb = cbFormals((s_flist*)ft->m_info);
        if (cb > 0xffff)
            fatal_varargs((FatalNumber)0x1fc);
    } else {
        warning(1, (WarningNumber)0x114);
    }
    sym->m_b4 |= 0x20;
    sym->m_cbFormals = cb & 0xffff;
}

// @ 0x10a2d980
// regs: type eax
char* __fastcall DN_CallingConvention(char* out, Type_t const* t)
{
    switch (t->m_bits & 7) {
    case 1: *out = 'A'; break;
    case 2: *out = 'I'; break;
    case 3: *out = 'G'; break;
    case 4:
    case 7: *out = 'E'; break;
    case 5: *out = 'M'; break;
    default: *out = 'L'; break;
    }
    return out + 1;
}

// @ 0x10a2d9f0
// The /clr part of a function's name: "$$J" + 0 or the byte count of the formals (digit-count prefixed).
char* __fastcall DN_EncodeManagedness(char* out, Symbol_t* sym)
{
    *out = '$';
    g_dnMgdStart = out;
    out[1] = '$';
    char* p = out + 2;
    unsigned char k = sym->m_kind & 0x1f;
    if (k == 7 || k == 8 || k == 6) {
        *p = 'J';
        unsigned int cc = sym->m_type->m_bits & 7;
        p = out + 3;
        if (cc == 1 || cc > 3) {
            *p = '0';
            p = out + 4;
        } else {
            if (!(sym->m_b4 & 0x20))
                SetCbFormalsForDnameSym(sym);
            char num[16];
            sprintf<16>(num, "%d", (int)sym->m_cbFormals);
            int len = (int)strlen(num);
            p += format(p, "%c%s", -1, '0' + len, num);
        }
    }
    g_dnMgdEnd = p;
    return p;
}

// @ 0x10a2dac0
// regs: out eax, sym ecx, code ebx
char* __fastcall DN_TypeEncoding(char* out, Symbol_t* sym, unsigned int code)
{
    unsigned char k = sym->m_kind & 0x1f;
    unsigned int idx = code;
    if ((k == 7 || k == 8 || k == 6) && PchC.m_fClr) {
        out = DN_EncodeManagedness(out, sym);
        *out++ = (char)(code & 0x7f);
    }
    if ((code & 0x7f) >= 0x41)
        idx = code - 0x41;
    switch ((idx & 0x7f) - 2) {
    case 0:
    case 0x16:
        return DN_SymFunctionType(out, sym);
    case 0x2e:
    case 0x31:
    case 0x32:
        DN__DataType(out, sym->m_type, DN_DT_2);
        return DN__DataIndirectType(out, sym->m_type, 2);
    }
    return out;
}

// @ 0x10a2db90
// A static symbol: the file's CRC as an anonymous namespace "_?A0x%08x" in front of the closing '@'.
char* __fastcall DN_Scope(char* out, Symbol_t* sym)
{
    if ((sym->m_sclass & 7) == 3 && ((sym->m_kind & 0x1f) == 7 || (sym->m_kind & 0x1f) == 10)) {
        unsigned long* pcrc = &g_symtab->m_crc32File;
        if (*pcrc == 0)
            g_symtab->GetCRC32ForCurrentFileWorker();
        char buf[32];
        sprintf<32>(buf, "?A0x%08x", *pcrc);
        out[-1] = '_';
        char* p = buf;
        char c = *p;
        while (c != '\0') {
            p++;
            *out++ = c;
            c = *p;
        }
        *out = '@';
    }
    return out;
}

// @ 0x10a2dc30
// The symbol's own name; intrinsics (ids 0xa8/0xa9/0xaf/0xb0, 0xe0/0xe1, 0x405/0x406) get a leading '_'.
// regs: out eax, sym edx
char* __fastcall DN_Symbol(char* out, Symbol_t* sym, unsigned int)
{
    if ((sym->m_kind & 0x1f) == 6) {
        SymAttr_t* a = sym->m_attrs;
        while (a && a->m_tag != 9)
            a = a->m_next;
        int id = a->m_value;
        bool fUnderscore = false;
        if (id < 0xe2) {
            if (id < 0xe0) {
                if ((unsigned int)(id - 0xa8) < 9) {
                    switch (id) {
                    case 0xa8: case 0xa9: case 0xaf: case 0xb0:
                        fUnderscore = true;
                        break;
                    }
                }
            } else {
                fUnderscore = true;
            }
        } else if ((unsigned int)(id - 0x405) < 2) {
            fUnderscore = true;
        }
        if (fUnderscore && *sym->m_id->m_name != '_')
            *out++ = '_';
    }
    return DN_Zname(out, sym->m_id, false);
}

// @ 0x10a2dcc0
// The decorated name of a symbol. While compiling with errors the name stays readable (" name n"), and in
// plain mode (g_fDnPlain) just the name.
// regs: out eax; the symbol is the third argument
char* __fastcall DN_Dname(char* out, Symbol_t*, Symbol_t* sym)
{
    bool fSubst = false;
    if ((sym->m_kind & 0x1f) == 6 && (sym->m_type->m_bits & 7) != 1) {
        sym->m_type = sym->m_type->SubstituteCallingConvention(1);
        fSubst = true;
    }
    int dup = g_dnDup;
    char saved = g_fDnPlain;
    g_fDnPlain = 0;
    unsigned char k = sym->m_kind & 0x1f;
    int code = (k == 7 || k == 8 || k == 6) ? 0x59 : 0;
    char* e;
    if (Nerrors == 0 && code != 0) {
        *out++ = '?';
        out = DN_Symbol(out, sym, 0);
        out = DN_Scope(out, sym);
        *out++ = '@';
        e = DN_TypeEncoding(out, sym, code);
    } else {
        char const* name = sym->m_id->m_name;
        if (code == 0 || Nerrors == 0) {
            if (saved == 0) {
                *out++ = '?';
                e = DN_Zname(out, sym->m_id, false);
                e[0] = '@';
                e[1] = '9';
                e += 2;
            } else {
                char c;
                do {
                    e = out;
                    c = *name++;
                    *e = c;
                    out = e + 1;
                } while (c != '\0');
            }
            if ((sym->m_sclass >> 17) & 1) {
                memcpy(e, "@@$$N", 5);
                e += 5;
            }
        } else {
            g_dnDup++;
            e = out + format(out, " %s %d", -1, name, dup);
        }
    }
    if (fSubst)
        sym->m_type = sym->m_type->SubstituteCallingConvention(1);
    g_fDnPlain = saved;
    return e;
}

// @ 0x10a2de30
// regs: type esi
Id_t* __fastcall GetIdForTypeDname(Type_t const* t, char const* prefix, bool)
{
    DN_RESET();
    char* p = g_nameBuf.m_p;
    if (t) {
        // (the original copies the prefix string; it is the first argument slot)
    }
    if (prefix) {
        char c = *prefix;
        while (c != '\0') {
            prefix++;
            *p++ = c;
            c = *prefix;
        }
    }
    TypeDname(p, t, false);
    return GetIdForString(g_nameBuf.m_p);
}

// @ 0x10a2de90
template<> void NameBuffer_t<char, 4096, 1048576>::Release()
{
    static bool fAlreadyDone;
    if (!fAlreadyDone) {
        fAlreadyDone = true;
        m_fAllocated = false;
        int i = 0;
        while (CScratchBuffer::m_buffers[i] != &m_scratch)
            i++;
        CScratchBuffer::m_buffers[i] = 0;
        VirtualFree(m_base, 0, MEM_RELEASE);
    }
}

// @ 0x10a2dee0
// regs: buf edx
template<> int __cdecl sprintf<16>(char (&buf)[16], char const* fmt, ...)
{
    va_list va;
    va_start(va, fmt);
    return vsprintf_s(buf, 16, fmt, va);
}

// @ 0x10a2df00
bool Type_t::isGeneric() const
{
    unsigned int f = m_flags;
    return (f & 0x1000) || ((f & 0x10f) == 0x103 && f == 0x8103);
}

// @ 0x10a2df30
bool Type_t::isReferenceToFunction() const
{
    return (m_flags & 0x100) && (m_flags & 0x10f) == 0x104;
}

// @ 0x10a2df50
bool Type_t::isAnyReference() const
{
    unsigned int f = m_flags;
    return ((f & 0x100) && (f & 0x10f) == 0x100) || ((f & 0x100) && (f & 0x10f) == 0x104);
}

// @ 0x10a2df90
bool Type_t::isPTM() const
{
    return (m_flags & 0x10f) == 0x10a || (m_flags & 0x10f) == 0x10e;
}

// @ 0x10a2dfb0
bool Type_t::isSingleIndirection() const
{
    return (m_flags & 0x100) && !(m_sub->m_flags & 0x100);
}

// @ 0x10a2dfd0
// __stdcall or __fastcall (calling convention bits 3 and 2)
// regs: sym eax
bool __fastcall fIsStdOrFastCall(Symbol_t* sym)
{
    Type_t const* t = sym->m_type;
    Type_t const* b = t;
    if ((t->m_flags & 0x10f) == 0x103)
        b = t->m_sub->getFirstNonArrayType();
    if ((b->m_bits & 0x1f) != 3) {
        if ((t->m_flags & 0x10f) == 0x103)
            t = t->m_sub->getFirstNonArrayType();
        if ((t->m_bits & 0x1f) != 2)
            return false;
    }
    return true;
}

// @ 0x10a6e780  (static: the dynamic initializer of g_nameBuf; main.obj's table of destructors to run at exit)
void __cdecl outdname_sti()
{
    int n = g_nAtExit;
    g_nameBuf.m_fAllocated = false;
    if (n >= 0x80)
        fatal_varargs(FATAL_ICE, C1_SRCDIR "main.c", 0x10c2);
    g_atExit[n] = (void (*)())outdname_tcf;
    g_nAtExit = n + 1;
}

// @ 0x10a70720  (static: the exit-time destructor thunk of g_nameBuf)
void __cdecl outdname_tcf()
{
    g_nameBuf.~NameBuffer_t();
}
