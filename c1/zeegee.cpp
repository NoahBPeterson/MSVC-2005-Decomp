// zeegee.obj: "ZG" text generation. Renders types, declarators and declarations back to source text (for the /Zg
// function-prototype output, and in its "X" variants the CLR metadata names, ZgFlags & 0x4000). Text is built in
// numbered scratch buffers (ZGbuff) that grow in both directions: Append writes at the tail, Prepend at the head.
// Status: src/c1/zeegee.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class DLSymbolList_t;
struct Id_t;
struct s_flist;
union u_ivalue;

struct Id_t {                                        // an identifier: the spelling and flags
    unsigned int m_unk0;
    char* m_name;                                    // +0x04 [C 0x10a46ad0]
    unsigned int m_flags;                            // +0x08 bit 22 (0x400000): anonymous tag [C 0x10a45f75]
};

// Storage class / declspec words gathered for one declaration (0x18 bytes, passed by value).
struct class_t {
    unsigned int m_flags;                            // +0x00 low 3 bits storage class (signed); 0x10000 dllexport,
                                                     //       0x20000 dllimport, 0x4000 naked, 0x8000 thread,
                                                     //       0x400000 allocate(seg), 0x100000 selectany [C 0x10a45fe0]
    Symbol_t* m_seg;                                 // +0x04 allocate() segment [C 0x10a45fe0]
    unsigned int m_w2;                               // +0x08
    unsigned int m_w3;                               // +0x0c
    unsigned int m_flags4;                           // +0x10 bit 1 noreturn [C 0x10a45fe0]
    unsigned int m_flags5;                           // +0x14 0x2000 prefix keyword; 0x8000 appdomain, 0x10000 process
};
C1_SIZE(class_t, 0x18);

union u_ivalue {                                     // a Type_t's +8 word, by meaning of the type
    long m_val;
    Symbol_t* m_sym;                                 // the __based symbol
};

class Symbol_t {                                     // [I] only the fields zeegee reads
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 4 class/tag-ish, 7/8 function kinds, 0xb
    unsigned char m_pad1[7];
    Id_t* m_id;                                      // +0x08
    unsigned char m_pad0c[0x0c];
    Type_t const* m_type;                            // +0x18
    unsigned char m_pad1c[0x12];
    unsigned char m_depth;                           // +0x2e nesting depth of a local class [C 0x10a45bf0]
    class_t GetFullSclassFromNonTag() const;         // 0x10a35500 (this in edi, result via esi)
};

class Type_t {                                       // 0x14 bytes [I]
public:
    unsigned short m_code;                           // +0x00 0x100 = derived (pointer/ref/array/function)
    unsigned short m_quals;                          // +0x02 cv and calling-convention bits
    Type_t const* m_base;                            // +0x04 what a derived type refers to
    u_ivalue m_v;                                    // +0x08 array size / flist / tag symbol / based symbol
    Symbol_t* m_typedef;                             // +0x0c typedef this type was spelled with
    unsigned int m_x10;                              // +0x10
    unsigned short getQualifiers() const;            // 0x10a05e10
    Type_t const* getMostBasicType() const;          // 0x10a05e80
    bool isGenericOrUDT() const;                     // 0x10a294b0
    Symbol_t* getUDTTag() const;                     // 0x10a265b0
    // Calling-convention keyword of the type's low three qualifier bits (statics inlined into zeegee)
    static char const* __fastcall pubGetCCString(unsigned short q)
    {
        static char const* const CCString[] = { "", "__cdecl ", "__fastcall ", "__stdcall ", "__thiscall ",
                                                "__clrcall ", "" };
        return CCString[q & 7];
    }
    char const* getLegalCCString() const
    {
        static char const* const LegalCCString[] = { "", "__cdecl ", "", "__fastcall ", "", "__stdcall ", "", "" };
        return LegalCCString[m_quals & 7];
    }
};

struct s_flist {                                     // a function type's formal list
    int m_count;                                     // +0x00
    unsigned int m_unk4;
    Type_t const* m_types[1];                        // +0x08 [C 0x10a46450]
};

struct DLLink {
    void* m_unk0;
    DLLink* m_next;                                  // +0x04
};
class DLSymbolList_t {                               // doubly linked list of symbols; links sit at Symbol_t+8
public:
    void* m_unk0;
    DLLink* m_head;                                  // +0x04 [C 0x10a46450]
};

struct ZGbuff {                                      // one scratch text buffer (0x18 bytes) [C 0x10a46700]
    unsigned int m_id;                               // +0x00 handle, 0 when free
    char* m_buf;                                     // +0x04
    int m_head;                                      // +0x08 index of the byte before the text's first char
    int m_tail;                                      // +0x0c index one past the last char
    unsigned int m_cap;                              // +0x10 allocated size
    int m_depth;                                     // +0x14 zgDepth at allocation; 0x7fffffff when unused
};
C1_SIZE(ZGbuff, 0x18);

struct PchC_s {                                      // precompiled-header state (PchC at 0x10a8b2e8)
    unsigned char m_unk0[4];
    bool m_fBased;                                   // +0x04 __based pointers are in use [C 0x10a45800]
};
extern PchC_s PchC;                                  // 0x10a8b2e8

template<int N> int sprintf(char (&buf)[N], char const* fmt, ...);                       // 0x10a2dee0
bool __cdecl warning(int level, int number, ...);                                        // 0x10a50aa0
extern bool Out_funcdef;                                                                 // 0x10ab1de3
extern DLSymbolList_t* XformedFormalList;                                                // 0x10ab5f24
extern Symbol_t* Current_function;                                                       // 0x10ab5f40
extern FILE* I_Eoutput;                                                                  // 0x10ab5f60
// Runtime-set spellings (bss; names ours)
extern Id_t* UnnamedId;                                                                  // 0x10a8ae60
extern char* ZgDeclspecKw;                                                               // 0x10a8c770 "__declspec"
extern char* ZgPrefixKw;                                                                 // 0x10a8c7c0 keyword before storage class
extern char* ZgScName1;                                                                  // 0x10a8c5e0 storage class 1
extern char* ZgScName3;                                                                  // 0x10a8c5dc storage class 3
extern char* ZgScName4;                                                                  // 0x10a8c5d8 storage class -4
extern char* ZgScName5;                                                                  // 0x10a8c5e4 storage class -3
extern char* ZgScName7;                                                                  // 0x10a8c5e8 storage class -1

// zeegee.obj
unsigned int __fastcall Merge(unsigned int id, char* s);                                 // 0x10a45350
unsigned int __fastcall Merge(char* pre, unsigned int id, char* post);                   // 0x10a45380
void __fastcall Append(unsigned int id, char const* const s);                            // 0x10a453c0
void __fastcall AppendChar(unsigned int id, char c);                                     // 0x10a45400
void __fastcall Prepend(unsigned int id, char const* const s);                           // 0x10a45420
char const* __fastcall ZgBTName(unsigned short code);                                    // 0x10a45470
void __fastcall ZgSymbol(Symbol_t* sym, FILE* out);                                      // 0x10a455c0
unsigned int __fastcall ZgDeclaratorWorker(Symbol_t* sym, Type_t const* type);           // 0x10a456f0
unsigned int __fastcall ZgDeclarator(Symbol_t* sym, Type_t const* type);                 // 0x10a457f0
unsigned int __fastcall ZgBased(unsigned short quals, u_ivalue iv);                      // 0x10a45800
unsigned int __fastcall ZgModifiers(unsigned int id, Symbol_t* sym,
                                    void (__fastcall* fn)(unsigned int, char const* const),
                                    unsigned short quals, u_ivalue iv, Type_t const* type);   // 0x10a458a0
unsigned int __fastcall ZgDeclarator1(Symbol_t* sym, Type_t const* type);                // 0x10a45970
unsigned int __fastcall ZgIndir1(unsigned int id, Type_t const* type, bool);             // 0x10a45a80
void __fastcall ZgClassName(unsigned int id, Symbol_t* sym);                             // 0x10a45bf0
unsigned int __fastcall ZgQualifiers(unsigned int id, unsigned short quals);             // 0x10a45ca0
unsigned int __fastcall ZgType(unsigned int id, Type_t const* type, bool space);         // 0x10a45d60
unsigned int __fastcall ZgGeneralizedDeclSpec(unsigned int id, class_t cls);             // 0x10a45fe0
void __fastcall ZgClass(class_t cls, FILE* out);                                         // 0x10a46290
unsigned int __fastcall ZgStorageClass(unsigned int, class_t cls);                       // 0x10a46310
unsigned int __fastcall ZgFunc(unsigned int id, s_flist* fl, Type_t const* type);        // 0x10a46450
unsigned int __fastcall ZgAttrs(unsigned int id, Type_t const* type);                    // 0x10a466a0
unsigned int __fastcall AllocateZGbuffer(void);                                          // 0x10a46700
void __fastcall DeallocZG(unsigned int id);                                              // 0x10a46830
void __fastcall DeallocAllZGbuffs(void);                                                 // 0x10a46880
void __fastcall ReallyDeallocAllZGbuffs(void);                                           // 0x10a468c0
char* __fastcall RedeemZG(unsigned int id);                                              // 0x10a46920
char* __fastcall RedeemAndFreeZG(unsigned int id);                                       // 0x10a46970
char* __fastcall PredictZG(unsigned int id, int cb, unsigned int fAppend);               // 0x10a46990
unsigned int __fastcall ZgXName(unsigned int id, Symbol_t* sym);                         // 0x10a46ad0
unsigned int __fastcall ZgXFormalList(unsigned int id, s_flist* fl, Type_t const* type); // 0x10a46b10
unsigned int __fastcall ZgXAppendInt(unsigned int id, int n);                            // 0x10a46c80
unsigned int __fastcall ZgXTypeSpecifier(unsigned int id, Type_t const* type);           // 0x10a46cf0
bool __fastcall ZgEmpty(unsigned int id);                                                // 0x10a477b0
unsigned int __fastcall ZgXType1(unsigned int id, Type_t const* type);                   // 0x10a47810

// ZgFlags bits (names ours)
enum {
    ZGF_NOTYPEDEF_A = 0x01, ZGF_BIT8 = 0x08, ZGF_LEGALCC = 0x10, ZGF_CONST_NAMES = 0x20, ZGF_HYPER = 0x100,
    ZGF_ELLIPSIS_ANGLE = 0x1000, ZGF_CLR = 0x4000
};
#define ZGF_TYPEDEF_MASK 0x320                       // keep the typedef's name instead of expanding it
#define ZGF_NOTAG_MASK 0x221                         // omit class/struct/enum keywords

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------- data
const char* Unnamed;                                 // 0x10a8a3a8 (original: PBDB)
int Use_formal_list;                                 // 0x10a8a3ac
unsigned int ZgFlags;                                // 0x10a8a3b0
unsigned int nAllocBuf;                              // 0x10a8a3b4
bool fUsedTypedef;                                   // 0x10a8a3b8
ZGbuff* bufflist;                                    // 0x10a8a3bc
int numZGBuffs;                                      // 0x10a8a3c0
unsigned int serial;                                 // 0x10a8a3c4
int zgDepth;                                         // 0x10a8a3c8

static __forceinline bool ZgIsAlpha(char c)
{
    return c >= 0 && (_pctype[c] & (_UPPER | _LOWER));
}

// The buffer with this handle (index kept as a short, as the original's loop does), or 0.
static ZGbuff* FindBuf(unsigned int id)
{
    unsigned short i = 0;
    while ((int)i < numZGBuffs) {
        if (bufflist[i].m_id == id)
            return &bufflist[i];
        i++;
    }
    return 0;
}

// @ 0x10a45350
// regs: id esi, s edi
unsigned int __fastcall Merge(unsigned int id, char* s)
{
    size_t n = strlen(s);
    memcpy(PredictZG(id, (int)n, 1), s, n);
    return id;
}

// @ 0x10a45380
// regs: id esi (pre and post fold to "(" and ")")
unsigned int __fastcall Merge(char* pre, unsigned int id, char* post)
{
    Merge(id, post);
    Prepend(id, pre);
    return id;
}

// @ 0x10a453c0
void __fastcall Append(unsigned int id, char const* const s)
{
    size_t n = strlen(s);
    memcpy(PredictZG(id, (int)n, 1), s, n);
}

// @ 0x10a45400
void __fastcall AppendChar(unsigned int id, char c)
{
    *PredictZG(id, 1, 1) = c;
}

// @ 0x10a45420
void __fastcall Prepend(unsigned int id, char const* const s)
{
    int n = (int)strlen(s);
    if (n != 0) {
        char* d = PredictZG(id, n, 0);
        char const* p = s + n - 1;
        for (; n != 0; n--)
            *d-- = *p--;
    }
}

// @ 0x10a45470
// regs: code ax
char const* __fastcall ZgBTName(unsigned short code)
{
    if (code & 0x10) {
        switch (code & 0x1f) {
        case 0x11: return "char";
        case 0x12: return "short";
        case 0x13: return "int";
        case 0x14: return "long";
        case 0x19: return (ZgFlags & ZGF_HYPER) ? "hyper" : "__int64";
        case 0x1a: return "__int128";
        }
    } else if (code & 0x400) {
        if (!(ZgFlags & ZGF_NOTAG_MASK)) {
            switch (code - 0x401) {
            case 0: return "class";
            case 1: return "struct";
            case 2: return "union";
            case 3: return "__interface";
            }
        }
    } else if (code & 0x20) {
        if (code == 0x26) return "float";
        if (code == 0x27) return "double";
        if (code == 0x28) return "long double";
    } else if (code & 0x200) {
        if (!(ZgFlags & ZGF_NOTAG_MASK))
            return "enum";
    } else if (code & 0x40) {
        return "void";
    } else if ((char)code < 0) {
        return "nullptr";
    } else if (code & 0x800) {
        return "__segment";
    } else if (code == 0x100d) {
        return (ZgFlags & ZGF_ELLIPSIS_ANGLE) ? "<ellipsis>" : "...";
    }
    return "";
}

// @ 0x10a455c0
// regs: sym and out fold to Current_function and I_Eoutput
void __fastcall ZgSymbol(Symbol_t* sym, FILE* out)
{
    if (!sym)
        return;
    Unnamed = 0;
    Use_formal_list = ((sym->m_kind & 0x1f) == 7 || (sym->m_kind & 0x1f) == 8);
    unsigned int id = ZgDeclarator(sym, 0);
    char* text = RedeemZG(id);
    if (Unnamed) {
        WriteMessageWorker("/* ", 3, out);
        WriteMessageWorker(text, (unsigned int)strlen(text), out);
        WriteMessageWorker("; */\n", 5, out);
        warning(1, 0x24, Unnamed);
        return;
    }
    ZgClass(sym->GetFullSclassFromNonTag(), out);
    WriteMessageWorker(text, (unsigned int)strlen(text), out);
    DeallocZG(id);
    WriteMessageWorker(";\n", 2, out);
}

// @ 0x10a456f0
unsigned int __fastcall ZgDeclaratorWorker(Symbol_t* sym, Type_t const* type)
{
    unsigned int id = AllocateZGbuffer();
    fUsedTypedef = false;
    if (!type) {
        if (sym && (sym->m_kind & 0x1f) >= 1 && (sym->m_kind & 0x1f) <= 0x12)
            type = sym->m_type;
        if (!type) {
            // no type to print: just the symbol's name
            Append(id, sym->m_id->m_name);
            return id;
        }
    }
    if (type->m_code != 0x100d || !Out_funcdef) {
        Type_t const* t = 0;
        if ((type->m_code & 0x100) && (!type->m_typedef || !(ZgFlags & ZGF_TYPEDEF_MASK)))
            t = type;
        bool space = (sym || t || (ZgFlags & ZGF_BIT8));
        ZgType(id, type, space);
    }
    if (sym && (sym->m_kind & 0x1f) == 4)
        return id;
    unsigned int id1 = ZgDeclarator1(sym, type);
    char* text = RedeemZG(id1);
    DeallocZG(id1);
    Append(id, text);
    return id;
}

// @ 0x10a457f0
unsigned int __fastcall ZgDeclarator(Symbol_t* sym, Type_t const* type)
{
    return ZgDeclaratorWorker(sym, type);
}

// @ 0x10a45800
// regs: quals [esp+8], iv [esp+0xc]
unsigned int __fastcall ZgBased(unsigned short quals, u_ivalue iv)
{
    unsigned int id = AllocateZGbuffer();
    Merge(id, "__based(");
    if ((quals & 0x18) == 8)
        Merge(id, "void");
    else
        Merge(id, iv.m_sym->m_id->m_name);
    Merge(id, ") ");
    return id;
}

// @ 0x10a458a0
// regs: sym eax, id ecx, fn ebx (the stack words are quals, iv, type)
unsigned int __fastcall ZgModifiers(unsigned int id, Symbol_t* sym,
                                    void (__fastcall* fn)(unsigned int, char const* const),
                                    unsigned short quals, u_ivalue iv, Type_t const* type)
{
    if (!(ZgFlags & ZGF_CLR)) {
        bool callconv = !(ZgFlags & ZGF_CONST_NAMES) &&
                        !(sym && (sym->m_kind & 0x1f) == 0xb && type->m_code == 0x106);
        bool ptr = false;
        if (type->m_code & 0x100) {
            unsigned short c = type->m_code & 0x10f;
            ptr = (c == 0x104 || c == 0x106 || c == 0x10e);
        }
        if (ptr || callconv) {
            char const* cc = (ZgFlags & ZGF_LEGALCC) ? type->getLegalCCString()
                                                     : Type_t::pubGetCCString(type->m_quals);
            fn(id, cc);
        }
        if (PchC.m_fBased && (quals & 8)) {
            unsigned int bid = ZgBased(quals, iv);
            char* text = RedeemZG(bid);
            DeallocZG(bid);
            fn(id, text);
        }
    }
    return id;
}

// @ 0x10a45970
// regs: sym eax (type is a stack word)
unsigned int __fastcall ZgDeclarator1(Symbol_t* sym, Type_t const* type)
{
    unsigned int id = AllocateZGbuffer();
    bool restoreBit8 = false;
    if (!sym) {
        if (ZgFlags & ZGF_BIT8) {
            *PredictZG(id, 1, 1) = '\v';
            ZgFlags &= ~ZGF_BIT8;
            restoreBit8 = true;
        }
    } else {
        Type_t const* st = sym->m_type;
        unsigned short q = 0;
        if (st->m_code & 0x100)
            q = st->m_quals;
        id = ZgModifiers(id, sym, Append, q, st->m_v, st);
        if (sym->m_id != UnnamedId)
            Append(id, sym->m_id->m_name);
    }
    if (type && (!type->m_typedef || !fUsedTypedef)) {
        Type_t const* p = (type->m_code & 0x100) ? type : 0;
        while (p && (p->m_code & 0x100) && (!p->m_typedef || !(ZgFlags & ZGF_TYPEDEF_MASK))) {
            id = ZgIndir1(id, p, false);
            p = p->m_base;
        }
    }
    if (restoreBit8)
        ZgFlags |= ZGF_BIT8;
    return id;
}

// @ 0x10a45a80
// regs: type ecx, id esi (the bool is dead)
unsigned int __fastcall ZgIndir1(unsigned int id, Type_t const* type, bool)
{
    if (!type)
        return id;
    switch (type->m_code & 0x10f) {
    case 0x103: {                                    // array: [n]
        *PredictZG(id, 1, 1) = '[';
        if (type->m_v.m_val) {
            char buf[0x50];
            format(buf, "%d", 0x50, type->m_v.m_val);
            Append(id, buf);
        }
        *PredictZG(id, 1, 1) = ']';
        return id;
    }
    case 0x101:
    case 0x105:                                      // function: (formals)
        *PredictZG(id, 1, 1) = '(';
        ZgFunc(id, (s_flist*)type->m_v.m_val, type);
        *PredictZG(id, 1, 1) = ')';
        return id;
    case 0x102:
    case 0x106:                                      // pointer or reference
        if (type->m_code == 0x8102) {
            *PredictZG(id, 1, 1) = '[';
            *PredictZG(id, 1, 1) = ']';
            return id;
        }
        id = ZgAttrs(id, type);
        {
            Type_t const* in = type->m_base;
            if (in && (in->m_code & 0x100)) {
                unsigned short c = in->m_code & 0x10f;
                if (c != 0x106 && c != 0x102 && c != 0x10a && c != 0x10e) {
                    AppendChar(id, ')');
                    *PredictZG(id, 1, 0) = '(';
                }
            }
        }
        return id;
    }
    return id;
}

// @ 0x10a45bf0
// regs: sym ecx, id edi
void __fastcall ZgClassName(unsigned int id, Symbol_t* sym)
{
    if (!sym)
        return;
    if (sym->m_depth >= 2 && Current_function) {
        char buf[16];
        Append(id, Current_function->m_id->m_name);
        Append(id, "::");
        sprintf<16>(buf, "%d::", sym->m_depth);
        Append(id, buf);
    }
    Append(id, sym->m_id->m_name);
}

// @ 0x10a45ca0
// regs: id esi, quals bx
unsigned int __fastcall ZgQualifiers(unsigned int id, unsigned short quals)
{
    if (quals == 0)
        return id;
    if (ZgFlags & ZGF_CLR) {
        if (quals & 0x20)
            Prepend(id, "!System.Runtime.CompilerServices.IsConst");
        if (quals & 0x40) {
            Prepend(id, "|System.Runtime.CompilerServices.IsVolatile");
            return id;
        }
    } else {
        if (quals & 0x20)
            Prepend(id, "const ");
        if ((quals & 0x40) && !(quals & 0x8000))
            Prepend(id, "volatile ");
        if (!(ZgFlags & ZGF_HYPER)) {
            if (quals & 0x100)
                Prepend(id, "__restrict ");
            if (quals & 0x400)
                Prepend(id, "__ptr32 ");
            if (quals & 0x4000)
                Prepend(id, "__w64 ");
        }
    }
    return id;
}

// @ 0x10a45d60
unsigned int __fastcall ZgType(unsigned int id, Type_t const* type, bool space)
{
    if (id == 0)
        id = AllocateZGbuffer();
    if (ZgFlags & ZGF_CLR)
        return ZgXType1(id, type);
    unsigned short code = type->m_code;
    fUsedTypedef = false;
    if (code == 0x100c || code == 0x100e) {
        if (code == 0x100c)
            Prepend(id, "overloaded-function");
        return id;
    }
    // a typedef name anywhere down the chain stands for the whole type
    for (Type_t const* p = type; p; p = p->m_base) {
        if (p->m_typedef) {
            Symbol_t* td = p->m_typedef;
            unsigned short q = p->getQualifiers();
            if (td && (ZgFlags & ZGF_TYPEDEF_MASK)) {
                unsigned short q2 = td->m_type->getQualifiers() ^ q;
                id = ZgQualifiers(id, q2);
                fUsedTypedef = true;
                Append(id, td->m_id->m_name);
                if (space)
                    *PredictZG(id, 1, 1) = ' ';
                return id;
            }
            break;
        }
    }
    Type_t const* b = type;
    while (b->m_code & 0x100)
        b = b->m_base;
    unsigned int bcode = b->m_code;
    b = type;
    while (b->m_code & 0x100)
        b = b->m_base;
    unsigned short bq = b->m_quals;
    if (!(bcode & 0x200)) {
        if (bcode & 0x4000)
            Prepend(id, "unsigned ");
        if (bcode & 0x2000)
            Prepend(id, "signed ");
    }
    id = ZgQualifiers(id, bq);
    char const* name = ZgBTName((unsigned short)bcode);
    Append(id, name);
    if (*name != '\0') {
        if (space || (type->isGenericOrUDT() && !(ZgFlags & ZGF_NOTYPEDEF_A)))
            *PredictZG(id, 1, 1) = ' ';
    }
    Type_t const* t = type;
    while (t->m_code & 0x100)
        t = t->m_base;
    if (((t->m_code & 0x400) || (t->m_code & 0x200)) && t->m_v.m_val != 0) {
        Type_t const* mb = type->getMostBasicType();
        Symbol_t* tag = ((mb->m_code & 0x400) || (mb->m_code & 0x200)) ? mb->m_v.m_sym : 0;
        if (tag->m_id->m_flags & 0x400000) {
            Unnamed = ZgBTName(type->getMostBasicType()->getUDTTag()->m_type->getMostBasicType()->m_code);
            return id;
        }
        Append(id, type->getMostBasicType()->getUDTTag()->m_id->m_name);
        if (space)
            AppendChar(id, ' ');
    }
    return id;
}

// @ 0x10a45fe0
unsigned int __fastcall ZgGeneralizedDeclSpec(unsigned int id, class_t cls)
{
    unsigned int tmp = AllocateZGbuffer();
    if ((cls.m_flags >> 0x11) & 1)
        Merge(tmp, "dllimport");
    if ((cls.m_flags >> 0x10) & 1)
        Merge(tmp, "dllexport");
    if ((cls.m_flags >> 0xe) & 1)
        Merge(tmp, "naked");
    if ((cls.m_flags >> 0xf) & 1)
        Merge(tmp, "thread");
    if ((cls.m_flags >> 0x16) & 1) {
        Merge(tmp, "allocate(\"");
        Merge(tmp, cls.m_seg->m_id->m_name);
        Merge(tmp, "\")");
    }
    if ((cls.m_flags >> 0x14) & 1)
        Merge(tmp, "selectany");
    if (cls.m_flags4 & 2)
        Merge(tmp, "noreturn");
    if ((cls.m_flags5 >> 0xf) & 1)
        Merge(tmp, "appdomain");
    if ((cls.m_flags5 >> 0x10) & 1)
        Merge(tmp, "process");
    char* text = RedeemZG(tmp);
    DeallocZG(tmp);
    if (*text != '\0') {
        Append(id, ZgDeclspecKw);
        AppendChar(id, '(');
        Append(id, text);
        AppendChar(id, ')');
    }
    return id;
}

// @ 0x10a46290
void __fastcall ZgClass(class_t cls, FILE* out)
{
    zgDepth++;
    unsigned int id = ZgStorageClass(0, cls);
    char* text = RedeemZG(id);
    DeallocZG(id);
    WriteMessageWorker(text, (unsigned int)strlen(text), out);
    DeallocAllZGbuffs();
}

// @ 0x10a46310
unsigned int __fastcall ZgStorageClass(unsigned int, class_t cls)
{
    unsigned int id = AllocateZGbuffer();
    if (cls.m_flags5 & 0x2000) {
        Append(id, ZgPrefixKw);
        *PredictZG(id, 1, 1) = ' ';
    }
    char const* sc;
    switch ((int)(cls.m_flags << 29) >> 29) {
    case 0: sc = ""; break;
    case 1: sc = ZgScName1; break;
    case 2: sc = "/*global*/"; break;
    case 3: sc = ZgScName3; break;
    case -4: sc = ZgScName4; break;
    case -3: sc = ZgScName5; break;
    case -2: sc = "/* unused */"; break;
    case -1: sc = ZgScName7; break;
    default: sc = "/*CLASS?*/"; break;
    }
    Append(id, sc);
    *PredictZG(id, 1, 1) = ' ';
    return ZgGeneralizedDeclSpec(id, cls);
}

// @ 0x10a46450
// regs: fl ecx, id on the stack, type dead
unsigned int __fastcall ZgFunc(unsigned int id, s_flist* fl, Type_t const* type)
{
    DLSymbolList_t* xl = Use_formal_list ? XformedFormalList : 0;
    Type_t const* const* types = fl->m_types;
    int n = fl->m_count;
    Use_formal_list = 0;
    DLLink* link = xl ? xl->m_head : 0;
    Symbol_t* sym = link ? (Symbol_t*)((char*)link - 8) : 0;
    if (!sym) {
        // no transformed symbols: print the formal types
        if (n < 1)
            return id;
        for (;;) {
            unsigned int b = ZgDeclaratorWorker(0, *types);
            Append(id, RedeemAndFreeZG(b));
            types++;
            if (--n < 1)
                return id;
            *PredictZG(id, 1, 1) = ',';
        }
    }
    for (;;) {
        unsigned int b = ZgDeclaratorWorker(sym, 0);
        Append(id, RedeemAndFreeZG(b));
        link = link->m_next;
        if (!link)
            return id;
        *PredictZG(id, 1, 1) = ',';
        sym = (Symbol_t*)((char*)link - 8);
    }
}

// @ 0x10a466a0
// regs: id eax
unsigned int __fastcall ZgAttrs(unsigned int id, Type_t const* type)
{
    unsigned short q = type->m_quals;
    id = ZgQualifiers(id, q);
    *PredictZG(id, 1, 0) = '*';
    if (PchC.m_fBased)
        return ZgModifiers(id, 0, Prepend, q, type->m_v, type);
    return id;
}

// @ 0x10a46700
unsigned int __fastcall AllocateZGbuffer(void)
{
    int n = numZGBuffs;
    int idx = 0;
    ZGbuff* list = bufflist;
    bool found = false;
    for (; idx < n; idx++) {
        if (list[idx].m_id == 0 && list[idx].m_depth == 0x7fffffff) {
            found = true;
            break;
        }
    }
    if (!found) {
        // out of buffers: 64 more
        list = (ZGbuff*)(bufflist ? realloc(bufflist, (n + 0x40) * sizeof(ZGbuff)) : malloc(0x600));
        if (!list)
            fatal(FATAL_NOMEM);
        bufflist = list;
        if (!bufflist)
            fatal(FATAL_NOMEM);
        memset(list + n, 0, 0x600);
        for (int i = 0; i < 0x40; i++)
            list[n + i].m_depth = 0x7fffffff;
        numZGBuffs = n + 0x40;
        idx = n;
    }
    ZGbuff* b = &list[idx];
    if (!b->m_buf) {
        b->m_cap = 0x400;
        char* p = (char*)malloc(0x400);
        if (!p)
            fatal(FATAL_NOMEM);
        b->m_buf = p;
    }
    b->m_id = serial++;
    b->m_head = 0x200;
    b->m_tail = 0x201;
    b->m_depth = zgDepth;
    memset(b->m_buf, 0, b->m_cap);
    nAllocBuf++;
    return b->m_id;
}

// @ 0x10a46830
// regs: id edi
void __fastcall DeallocZG(unsigned int id)
{
    ZGbuff* b = FindBuf(id);
    nAllocBuf--;
    b->m_id = 0;
}

// @ 0x10a46880
void __fastcall DeallocAllZGbuffs(void)
{
    for (int i = 0; i < numZGBuffs; i++) {
        if (bufflist[i].m_depth == zgDepth) {
            bufflist[i].m_depth = 0x7fffffff;
            bufflist[i].m_id = 0;
        }
    }
    zgDepth--;
}

// @ 0x10a468c0
void __fastcall ReallyDeallocAllZGbuffs(void)
{
    if (bufflist) {
        if (zgDepth != 0)
            DeallocAllZGbuffs();
        for (int i = 0; i < numZGBuffs; i++) {
            if (bufflist[i].m_buf)
                free(bufflist[i].m_buf);
        }
        free(bufflist);
        bufflist = 0;
        numZGBuffs = 0;
    }
}

// @ 0x10a46920
// regs: id edi
char* __fastcall RedeemZG(unsigned int id)
{
    ZGbuff* b = FindBuf(id);
    return b->m_buf + b->m_head + 1;
}

// @ 0x10a46970
// regs: id eax
char* __fastcall RedeemAndFreeZG(unsigned int id)
{
    char* s = RedeemZG(id);
    DeallocZG(id);
    return s;
}

// @ 0x10a46990
// Room for cb more characters at the tail (fAppend) or the head; returns where the new characters start (for the
// head, the address of the last one: callers fill backwards).
// regs: id eax, cb ebx
char* __fastcall PredictZG(unsigned int id, int cb, unsigned int fAppend)
{
    ZGbuff* b = FindBuf(id);
    if (fAppend) {
        if (b->m_cap <= (unsigned int)(b->m_tail + cb)) {
            size_t ncap = cb + 0x100 + b->m_cap;
            char* p = (char*)malloc(ncap);
            if (!p)
                fatal(FATAL_NOMEM);
            memset(p, 0, ncap);
            memcpy(p, b->m_buf, b->m_tail);
            free(b->m_buf);
            b->m_buf = p;
            b->m_cap = ncap;
        }
        int at = b->m_tail;
        b->m_tail = at + cb;
        return b->m_buf + at;
    }
    if ((unsigned int)b->m_head < (unsigned int)cb) {
        size_t ncap = b->m_cap + 0x100 + cb;
        char* p = (char*)malloc(ncap);
        if (!p)
            fatal(FATAL_NOMEM);
        memset(p, 0, ncap);
        memcpy(p + cb + 0x101, b->m_buf + 1 + b->m_head, b->m_tail - b->m_head - 1);
        free(b->m_buf);
        b->m_tail = b->m_tail + cb + 0x100;
        b->m_buf = p;
        b->m_head = cb + 0x100;
        b->m_cap = ncap;
    }
    int at = b->m_head;
    b->m_head = at - cb;
    return b->m_buf + at;
}

// @ 0x10a46ad0
// regs: sym eax, id edi
unsigned int __fastcall ZgXName(unsigned int id, Symbol_t* sym)
{
    if (sym->m_id)
        Merge(id, sym->m_id->m_name);
    return id;
}

// @ 0x10a46b10
// regs: type eax
unsigned int __fastcall ZgXFormalList(unsigned int id, s_flist* fl, Type_t const* type)
{
    if ((ZgFlags & ZGF_CLR) && ((type->m_quals >> 0xe) & 1))
        return id;
    int n = fl->m_count;
    *PredictZG(id, 1, 1) = '(';
    for (int i = 0; i < n; i++) {
        if (i != 0)
            *PredictZG(id, 1, 1) = ',';
        unsigned int b = AllocateZGbuffer();
        ZgXType1(b, fl->m_types[i]);
        Append(id, RedeemAndFreeZG(b));
    }
    *PredictZG(id, 1, 1) = ')';
    return id;
}

// @ 0x10a46c80
// regs: id esi
unsigned int __fastcall ZgXAppendInt(unsigned int id, int n)
{
    char buf[20];
    format(buf, "%d", 0x14, n);
    Merge(id, buf);
    return id;
}

// @ 0x10a46cf0
// The type specifier alone (no declarator); in CLR mode the metadata spellings.
unsigned int __fastcall ZgXTypeSpecifier(unsigned int id, Type_t const* type)
{
    char const* s = "";
    if (ZgFlags & ZGF_CLR) {
        ZgQualifiers(id, type->m_quals);
        unsigned short code = type->m_code;
        switch (code) {
        case 0x000: s = "BTundef"; break;
        case 0x010: s = "System.Boolean"; break;
        case 0x011: s = "System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte"; break;
        case 0x012: s = "System.Int16"; break;
        case 0x013: s = "System.Int32"; break;
        case 0x014: s = "System.Int32!System.Runtime.CompilerServices.IsLong"; break;
        case 0x015: s = "System.Char"; break;
        case 0x019: s = "System.Int64"; break;
        case 0x01a: s = "System.Int128"; break;
        case 0x026: s = "System.Single"; break;
        case 0x027: s = "System.Double"; break;
        case 0x028: s = "System.Double!System.Runtime.CompilerServices.IsLong"; break;
        case 0x040: s = "System.Void"; break;
        case 0x080: s = "nullptr"; break;
        case 0x1003: s = "BTarbint"; break;
        case 0x405: s = "BTtentative"; break;
        case 0x404: s = "interface"; break;
        case 0x406: s = "BTvaluetype"; break;
        case 0x802: s = "BTsegment"; break;
        case 0x2011: s = "System.SByte"; break;
        case 0x1004: s = "BTarbreal"; break;
        case 0x1005: s = "BTarbarith"; break;
        case 0x1006: s = "BTknownsize"; break;
        case 0x1007: s = "BTarbptr"; break;
        case 0x1008: {
            unsigned int b = AllocateZGbuffer();
            ZgXName(b, type->m_v.m_sym);
            Prepend(id, RedeemAndFreeZG(b));
            s = "BTunique-";
            break;
        }
        case 0x1009: s = "BTsame"; break;
        case 0x100a: s = "BTcsuptr"; break;
        case 0x100b: s = "BTmbrptr"; break;
        case 0x100c: s = "BTFunctionOverload"; break;
        case 0x100d: s = "BTEllipsis"; break;
        case 0x100e: s = "BTUnknown"; break;
        case 0x100f: s = "BTerror"; break;
        case 0x4011: s = "System.Byte"; break;
        case 0x4012: s = "System.UInt16"; break;
        case 0x4013: s = "System.UInt32"; break;
        case 0x4014: s = "System.UInt32!System.Runtime.CompilerServices.IsLong"; break;
        case 0x4019: s = "System.UInt64"; break;
        case 0x401a: s = "uSystem.UInt128"; break;
        default:
            if ((code >= 0x200 && code <= 0x205) || code == 0x209 || (code >= 0x401 && code <= 0x403)) {
                unsigned int b = AllocateZGbuffer();
                ZgClassName(b, type->m_v.m_sym);
                Prepend(id, RedeemAndFreeZG(b));
                s = "";
            } else {
                s = "<unknown type>";
            }
            break;
        }
        Prepend(id, s);
        return id;
    }
    unsigned short code = type->m_code;
    switch (code) {
    case 0x000: s = "BTundef"; break;
    case 0x010: s = "bool"; break;
    case 0x011: s = "char"; break;
    case 0x012: s = "short"; break;
    case 0x013: s = "int"; break;
    case 0x014: s = "long"; break;
    case 0x015: s = "wchar_t"; break;
    case 0x019: s = "__int64"; break;
    case 0x01a: s = "__int128"; break;
    case 0x026: s = "float"; break;
    case 0x027: s = "double"; break;
    case 0x028: s = "long double"; break;
    case 0x040: s = "void"; break;
    case 0x080: s = "nullptr"; break;
    case 0x200: s = "BTenumbool "; goto tag;
    case 0x201: s = "BTenumchar "; goto tag;
    case 0x202: s = "BTenumshort "; goto tag;
    case 0x203: s = "enum "; goto tag;
    case 0x204: s = "BTenumlong "; goto tag;
    case 0x205: s = "BTenumwchar_t "; goto tag;
    case 0x209: s = "BTenumint64 "; goto tag;
    case 0x401: s = "class "; goto tag;
    case 0x402: s = "struct "; goto tag;
    case 0x403: s = "union "; goto tag;
    case 0x404: s = "interface"; break;
    case 0x405: s = "BTtentative"; break;
    case 0x406: s = "BTvaluetype"; break;
    case 0x802: s = "BTsegment"; break;
    case 0x1003: s = "BTarbint"; break;
    case 0x1004: s = "BTarbreal"; break;
    case 0x1005: s = "BTarbarith"; break;
    case 0x1006: s = "BTknownsize"; break;
    case 0x1007: s = "BTarbptr"; break;
    case 0x1008: {
        unsigned int b = AllocateZGbuffer();
        ZgXName(b, type->m_v.m_sym);
        Prepend(id, RedeemAndFreeZG(b));
        s = "BTunique-";
        break;
    }
    case 0x1009: s = "BTsame"; break;
    case 0x100a: s = "BTcsuptr"; break;
    case 0x100b: s = "BTmbrptr"; break;
    case 0x100c: s = "BTFunctionOverload"; break;
    case 0x100d: s = "BTEllipsis"; break;
    case 0x100e: s = "BTUnknown"; break;
    case 0x100f: s = "BTerror"; break;
    case 0x2011: s = "signed char"; break;
    case 0x4011: s = "unsigned char"; break;
    case 0x4012: s = "unsigned short"; break;
    case 0x4013: s = "unsigned int"; break;
    case 0x4014: s = "unsigned long"; break;
    case 0x4019: s = "unsigned __int64"; break;
    case 0x401a: s = "unsigned __int128"; break;
    default: s = "<unknown type>"; break;
    }
    goto done;
tag:
    {
        unsigned int b = AllocateZGbuffer();
        if (type->m_v.m_sym->m_id)
            Merge(b, type->m_v.m_sym->m_id->m_name);
        Prepend(id, RedeemAndFreeZG(b));
    }
done:
    Prepend(id, s);
    ZgQualifiers(id, type->m_quals);
    return id;
}

// @ 0x10a477b0
// regs: id edi
bool __fastcall ZgEmpty(unsigned int id)
{
    ZGbuff* b = FindBuf(id);
    return !((unsigned int)(b->m_head + 1) < (unsigned int)b->m_tail);
}

// @ 0x10a47810
// A derived type in "X" form: the declarator text is built up in id (the specifier ends up in front).
unsigned int __fastcall ZgXType1(unsigned int id, Type_t const* type)
{
    if (!type)
        return id;
    unsigned short code = type->m_code;
    unsigned short quals = type->m_quals;
    Type_t const* base = type->m_base;
    int v = (int)type->m_v.m_val;
    if (!(code & 0x100)) {
        unsigned int b = AllocateZGbuffer();
        ZgXTypeSpecifier(b, type);
        Prepend(id, RedeemAndFreeZG(b));
        return id;
    }
    switch (code & 0x10f) {
    case 0x101:
    case 0x105: {                                    // function
        unsigned int b = AllocateZGbuffer();
        if (!ZgEmpty(id) && !ZgIsAlpha(*RedeemZG(id)))
            Merge("(", id, ")");
        Prepend(id, RedeemAndFreeZG(b));
        unsigned int fb = AllocateZGbuffer();
        ZgXFormalList(fb, (s_flist*)v, type);
        ZgQualifiers(fb, quals);
        Merge(id, RedeemAndFreeZG(fb));
        if (!ZgEmpty(id) && ZgIsAlpha(*RedeemZG(id)))
            *PredictZG(id, 1, 0) = ' ';
        return ZgXType1(id, base);
    }
    case 0x102: {                                    // pointer
        unsigned int b = AllocateZGbuffer();
        ZgQualifiers(b, quals);
        *PredictZG(b, 1, 0) = '*';
        Prepend(id, RedeemAndFreeZG(b));
        return ZgXType1(id, base);
    }
    case 0x103:                                      // array
        if (!ZgEmpty(id) && !ZgIsAlpha(*RedeemZG(id)))
            Merge("(", id, ")");
        if (code == 0x8103) {
            Merge(id, "[<DependentArray>]");
        } else if (code == 0x4103) {
            Merge(id, "[<NonConstArrayBound>]");
        } else if (code == 0x103) {
            if (v == 0) {
                Merge(id, "[]");
            } else {
                Merge(id, "[");
                ZgXAppendInt(id, v);
                Merge(id, "]");
            }
        } else {
            Merge(id, "[<LiteralArrayBound>]");
        }
        return ZgXType1(id, base);
    case 0x104:
    case 0x106: {                                    // reference or managed pointer
        unsigned int b = AllocateZGbuffer();
        Merge(b, (code & 0x10f) == 0x106 ? "*" : "&");
        ZgQualifiers(b, quals);
        Prepend(id, RedeemAndFreeZG(b));
        return ZgXType1(id, base);
    }
    case 0x10a:
    case 0x10e: {                                    // pointer to member
        unsigned int b = AllocateZGbuffer();
        ZgXName(b, type->m_v.m_sym);
        *PredictZG(b, 1, 0) = ' ';
        Merge(b, "::*");
        Prepend(id, RedeemAndFreeZG(b));
        return ZgXType1(id, base);
    }
    default:
        memcpy(PredictZG(id, 0x15, 1), "<unknown indirection>", 0x15);
        return ZgXType1(id, base);
    }
}
