// cast.obj: type conversion flags and conversion of expression trees (c1.dll 0x10a599e0-0x10a5b6b8, 17 functions).
//
// GetTreeConvFlags/GetTypeConvFlags/GetIndirConvFlags rate a conversion (1 = identical, 0x10/0x20 = standard
// conversion, 0x2000 = impossible, 0x400 = no tree); ExplicitTypeConversion is the C cast operator; Convert,
// ConvertIndir, ChangeTreesType and ConvertConstantTree rewrite a tree to a new type (constants are converted in
// place with cast_const); CheckLossOfData reports narrowing. First draft: see src/c1/cast.md.
//
// Types are named by their fields: Type_t::m_flags low 5 bits = base type (0x13/0x14 = the 64-bit integer kinds),
// 0x10 integral, 0x20 floating, 0x40 void, 0x100 derived (pointer/array/function/reference: m_sub is the target),
// 0x200 (struct-like for derived: a reference), 0x400 class/tag, 0x4000 unsigned; m_bits holds qualifiers (0x18 = based
// pointer, 0x200 wide pointer, 0x4000 64-bit).
#include "c1.h"

#define C1_FILE "cast.c"

/* local declarations: to merge into the shared headers */

enum e_token_t { };
enum e_cf_t { };
enum WarningNumber { };

class Symbol_t;
struct Id_t;
struct s_tree;
class MetaDataEmitter;

struct s_realt {                                     // an extended real: 10 bytes of value, then its size in bytes
    unsigned char m_val[10];
    unsigned short m_cb;                             // +0x0a
};
C1_SIZE(s_realt, 12);

class Type_t {                                       // 0x14 bytes
public:
    unsigned short m_flags;                          // +0x00
    unsigned short m_bits;                           // +0x02
    Type_t const* m_sub;                             // +0x04 target of a derived type
    void* m_info;                                    // +0x08
    unsigned long m_x0c;                             // +0x0c
    unsigned long m_x10;                             // +0x10

    Type_t const* addUnsigned() const;                                         // 0x10a5b650
    unsigned long getSizeofBasicType() const;                                  // 0x10a43430
    unsigned long getSizeof() const;
    bool isUnsigned() const;                                                   // 0x10a1d780
    bool isPointer() const;                                                    // 0x10a24650
    bool isReference() const;                                                  // 0x10a2aec0
    bool isDataAddress() const;
    bool isSinglePointerToData() const;
    bool isSize_t() const;
    unsigned short getQualifiers() const;
    Type_t const* getMostBasicType() const;                                    // 0x10a05e80
};
C1_SIZE(Type_t, 0x14);

struct s_tree {                                      // an expression tree node, 0x18 bytes
    unsigned short m_op;                             // +0x00 operator token (0x20 cast, 0x21 constant ...)
    unsigned char m_x02[3];
    unsigned char m_b5;                              // +0x05 bit 0 size_t value, bits 1-3 value size code, bit 5
    unsigned char m_b6;                              // +0x06 low 3 bits: node kind (2 binary, 3 constant); 0x80 lvalue
    unsigned char m_x07;
    Type_t const* m_type;                            // +0x08
    s_tree* m_link;                                  // +0x0c
    union {
        struct {
            s_tree* m_left;                          // +0x10
            s_tree* m_right;                         // +0x14
        };
        __int64 m_ival;                              // +0x10 a constant's integer value
        s_realt* m_pReal;                            // +0x10 a constant's real value
    };
};
C1_SIZE(s_tree, 0x18);

struct PchC_s {                                      // client-side switches (0x10a8b2e8)
    unsigned char m_x00[4];
    bool m_fStrict;                                  // +0x04 [C 0x10a5a5f0]
    bool m_x05[3];
    bool m_fUnsignedChar;                            // +0x08 [C 0x10a5aef0]
    unsigned char m_x09[0x3b - 9];
    bool m_x3b;
};

// Symbol_t: only its type is read here
class Symbol_t {
public:
    unsigned char m_x00[0x18];
    Type_t const* m_type;                            // +0x18
};

bool __cdecl warning(int level, WarningNumber, ...);                                      // 0x10a50aa0

// data (unnamed in the PDB: names ours)
extern bool g_f64;                                   // 0x10a8bc88 compiling for the 64-bit target
extern Type_t const* g_typeVoid;                     // 0x10a8a5c0 (the type `void`)
extern Type_t const* g_typeInt;                      // 0x10a8a584
extern Type_t const* g_typeA4;                       // 0x10a8a5a4
extern Type_t const* g_typeA8;                       // 0x10a8a5a8
extern Type_t const* g_typeAC;                       // 0x10a8a5ac
extern int SizeOfDefaultPtr;                         // 0x10ab6438
extern unsigned long g_cmdFlags;                     // 0x10a8af8c bit 29: accept the extended-pointer conversions
extern bool g_fRoundR4;                              // 0x10a8af9d round single constants through the FPU
extern int** g_pWarnLevel;                           // 0x10a8ad48 **g_pWarnLevel is the /W level
extern signed char sizeof_bt[];                      // 0x10a7524c sizes by base type (low 4 bits)

// other modules
bool __fastcall TypesAreEqualFullCheck(Type_t const*, Type_t const*);                    // 0x10a44220
bool __fastcall FSameBT(Type_t const*, Type_t const*);                                    // 0x10a36320
Type_t const* __fastcall hash_type(Type_t*);                                              // 0x10a43640
Type_t const* __fastcall pTypeArrayToPointer(s_tree*);                                    // 0x10a40590
unsigned short __fastcall CanonModifiers(unsigned short, unsigned short);
bool __fastcall tytr_type(e_token_t, Type_t const*, s_tree*, bool*);                      // 0x10a41d10
s_tree* __fastcall ConvertToBased(Type_t const*, s_tree*);                                // 0x10a21640
s_tree* __fastcall DeBase(s_tree*);                                                       // 0x10a21750
unsigned char __fastcall EncodeValueSize(unsigned long);                                  // 0x10a3eb50
unsigned char __fastcall ValueSize(__int64);                                              // 0x10a230e0
void __fastcall SetValueSizeFromType(s_tree*, Type_t const*);                             // 0x10a3f500
s_tree* __fastcall skip_cast(s_tree*);                                                    // 0x10a30940
s_tree* __fastcall InternalAddressOf(s_tree*, int);                                       // 0x10a40fb0
s_tree* __fastcall BuildIdent(Symbol_t*, bool);                                           // 0x10a2abb0
Id_t* __fastcall GetIdForTypeDname(Type_t const*, char const*, bool);                     // 0x10a2de30
void __fastcall LiteralInt2Real_helper(e_token_t, s_tree*, Type_t const*, s_realt*, bool);   // 0x10a1d520
void __fastcall LiteralReal2Real_helper(e_token_t, s_tree*, Type_t const*);               // 0x10a1d680
int __fastcall ovassignchk(unsigned short, int, int, __int64);                            // 0x10a1d410
int __fastcall _IMrt_bigint(s_realt&, __int64&);                                          // 0x10a1d900
void __fastcall Int2Real(s_realt*, __int64*, int, int);                                   // 0x10a1d7c0
bool __cdecl __FMs_rt(void);                                                              // 0x10a62ff0
void __cdecl __FMrt_r4(s_realt*, float*);                                                 // 0x10a62d10
class MetaDataEmitter {                              // the front end's CLR metadata emitter (not drafted)
public:
    Symbol_t* GetArbMultibyteTagForType(Id_t*, Type_t const*, bool);                      // 0x10a661b0
    Symbol_t* GetTokenSymFor_va_arg(Type_t const*);                                       // 0x10a67310
};

// forward declarations of this file's functions
void __fastcall CheckLossOfData(e_token_t, s_tree*, Type_t const*);
s_tree* __fastcall ExplicitTypeConversion(e_token_t, Type_t const*, s_tree*);
s_tree* __fastcall ChangeTreesType(e_token_t, Type_t const*, s_tree*);
s_tree* __fastcall ConvertConstantTree(e_token_t, Type_t const*, s_tree*);
s_tree* __fastcall AddCastNode(Type_t const*, s_tree*);
void __fastcall warning_truncate(e_token_t);
__int64 __fastcall cast_const(e_token_t, __int64, Type_t const*, Type_t const*);
s_tree* __fastcall ConvertIndir(e_token_t, Type_t const*, s_tree*);
s_tree* __fastcall Convert(e_token_t, Type_t const*, s_tree*, int);

// token numbers seen here (names ours)
#define TK_CAST 0x20
#define TK_CAST_BASED 0x86
#define TK_PTRCAST 0x1c
#define TK_CONST 0x21

// the size in bytes of a pointer with these qualifier bits (0x200: wide)
#define PTRSZ(bits) ((unsigned char)((((bits) & 0x200) ? 4 : 0) + 4))
// "unsigned" for the purposes of constants: the flag, or plain char when it defaults to unsigned
#define IS_UNSIGNED_FLAGS(f) (((f) & 0x4000) || (!PchC.m_fStrict && ((f) & 0x1fff) == 0x11 && !((f) & 0x2000) && \
                                                 PchC.m_fUnsignedChar))
extern PchC_s PchC;                                  // 0x10a8b2e8 ?PchC@@3UPchC_s@@A
extern lifetime_e currentTreeLife;              // 0x10a8a300

static __forceinline s_tree* NewTreeNode()
{
    return (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(sizeof(s_tree));
}

/* end of local declarations */

// @ 0x10a599e0
// regs: flags edi, from-bits eax, to-bits edx
int __fastcall GetMemFlags(int flags, unsigned short from, unsigned short to, Type_t const*)
{
    if ((from & 8) == (to & 8)) {
        if ((from ^ to) & 0x200)
            flags |= 0x20;
        return flags;
    }
    if ((from & 8) == 0 && (to & 0x18) != 8)
        return flags | 0x10;
    return 0x2000;
}

// @ 0x10a59a20
// regs: flags eax
int __fastcall GetCVFlags(e_cf_t, int flags, unsigned short from, unsigned short to)
{
    if ((from & 0x20) == 0) {
        if (to & 0x20)
            return 0x2005;
    } else if ((to & 0x20) == 0) {
        flags |= 8;
    }
    if ((from & 0x40) == 0) {
        if (to & 0x40)
            return 0x2006;
    } else if ((to & 0x40) == 0) {
        flags |= 8;
    }
    return flags;
}

// @ 0x10a59a60
int __fastcall GetIndirConvFlags(Type_t const* t1, Type_t const* t2, e_cf_t cf)
{
    Type_t const* p1 = (t1->m_flags & 0x100) ? t1 : 0;
    Type_t const* p2 = (t2->m_flags & 0x100) ? t2 : 0;
    if (!p1 && !p2)
        return 0;
    Type_t const* b1 = t1;
    while (b1->m_flags & 0x100)
        b1 = b1->m_sub;
    Type_t const* b2 = t2;
    while (b2->m_flags & 0x100)
        b2 = b2->m_sub;
    unsigned int flags = 1;
    if (!p1)
        return 0x2000;
    unsigned int f1 = p1->m_flags;
    if ((b1->m_flags & 0x40) && (f1 & 0x103) != 0x101) {
        if (!p2)
            return 0x2000;
        if ((f1 & 0x10f) == 0x102 && !(p1->m_sub->m_flags & 0x100))
            flags = 0x100;
    }
    if (!p2)
        return 0x2000;
    unsigned int f2 = p2->m_flags;
    if (flags != 0x100) {
        Type_t const* e2 = (p2->m_sub->m_flags & 0x100) ? p2->m_sub : 0;
        Type_t const* e1 = (p1->m_sub->m_flags & 0x100) ? p1->m_sub : 0;
        if (e1 != e2 && !TypesAreEqualFullCheck(e1, e2))
            return 0x2000;
    }
    if (!(p1->m_flags & 0x100) || (p1->m_sub->m_flags & 0x100)) {
        Type_t const* m1 = t1->getMostBasicType();
        Type_t const* m2 = t2->getMostBasicType();
        if ((m1->m_bits ^ m2->m_bits) & 0x7e0)
            return 0x2000;
    } else {
        Type_t const* m2;
        if (flags == 0x100 && (t2->m_flags & 0x100) && (t2->m_sub->m_flags & 0x100))
            m2 = t2->m_sub;
        else
            m2 = t2->getMostBasicType();
        unsigned short bits2 = m2->m_bits;
        unsigned short bits1 = t1->getMostBasicType()->m_bits;
        if (bits1 != bits2)
            flags = GetCVFlags(cf, flags, bits1, bits2);
        if (flags & 0x2000) {
            if (!(g_cmdFlags & 0x20000000))
                return 0x2000;
            if ((flags & 0x1fff) != 5 && (flags & 0x1fff) != 6)
                return 0x2000;
            flags = 1;
        }
    }
    flags = GetMemFlags(flags, p1->m_bits, p2->m_bits, 0);
    if (flags & 0x2000)
        return 0x2000;
    unsigned int k2 = f2 & 0x10f;
    unsigned int k1 = f1 & 0x10f;
    if (k1 == k2) {
        if (k1 == 0x103 && p1->m_info && p1->m_info != p2->m_info)
            return 0x2000;
    } else if ((k1 == 0x102 && k2 == 0x103) || (k2 == 0x102 && k1 == 0x103)) {
        if (flags == 1)
            flags = 2;
        else
            flags |= 2;
    } else {
        if (k1 == 0x102 && k2 == 0x106 && (flags & 0x100))
            return 0x2000;
        if (k1 != 0x104)
            return 0x2000;
        if (t2->m_flags != 0x4106)
            return 0x2000;
    }
    if (k1 == 0x106 || (t1->m_flags & 0x103) == 0x101) {
        if (k2 == 0x106 || (t2->m_flags & 0x103) == 0x101) {
            if (k1 == 0x106)
                p1 = p1->m_sub;
            Type_t const* q2 = (k2 == 0x106) ? p2->m_sub : p2;
            if ((char*)q2->m_info + 8 != (char*)p1->m_info + 8)
                return 0x2000;
            if (p1->m_bits != q2->m_bits)
                return 0x2000;
        }
    }
    if (FSameBT(t1, t2) || (flags & 0x100))
        return flags;
    return 0x2000;
}

// @ 0x10a59da0
// regs: a edi, b eax
int __fastcall GetTypeConvFlags(Type_t const* a, Type_t const* b, e_cf_t cf)
{
    if (a == b || TypesAreEqualFullCheck(a, b))
        return 1;
    int r = GetIndirConvFlags(a, b, cf);
    if (r)
        return r;
    unsigned int fa = a->m_flags;
    unsigned int fb = b->m_flags;
    if ((fa & 0x9f0) == 0 || (fb & 0x9f0) == 0) {
        if (fb & 0x200) {
            if (fa & 0x200)
                return (a->m_info != b->m_info ? 0x1fff : 0) + 1;
            if ((fa & 0x1f) == 0x13)
                return 0x10;
            if (fa & 0x30)
                return 0x20;
        }
        return FSameBT(a, b) ? 1 : 0x2000;
    }
    if (fb == fa)
        return 1;
    if (fb & 0x40)
        return 0x2000;
    if ((fb & 0x10) && (fa & 0x10)) {
        if ((fa & 0x1f) == 0x13 && !(fa & 0x4000)) {
            signed char s = sizeof_bt[fb & 0xf];
            if (s == sizeof_bt[fa & 0xf] && !((fb ^ fa) & 0x6000))
                return 0x10;
            if (s < 4)
                return 0x10;
        }
        return 0x20;
    }
    if ((fb & 0x20) && (fa & 0x20)) {
        signed char s1 = sizeof_bt[fb & 0xf];
        signed char s2 = sizeof_bt[fa & 0xf];
        if (s1 == s2) {
            if (((fb & 0x28) == 0x28) == ((fa & 0x28) == 0x28))
                return 1;
        }
        if (s1 < s2 && s2 <= 8)
            return 0x10;
        return 0x20;
    }
    return 0x20;
}

// @ 0x10a59f70
// regs: tree eax, type [esp+4]
int __fastcall GetTreeConvFlags(Type_t const* type, s_tree* tree, e_cf_t cf)
{
    if (tree) {
        if (!type)
            return 0x400;
        Type_t const* from = tree->m_type;
        if (!(from->m_flags & 0x400) && !(type->m_flags & 0x400)) {
            if ((tree->m_b6 & 0x80) && (type->m_flags & 0x100) && !type->isReference())
                return 1;
            if ((type->m_flags & 0x10f) == 0x102 && (from->m_flags & 0x10f) == 0x103)
                from = pTypeArrayToPointer(tree);
            return GetTypeConvFlags(type, from, cf);
        }
    }
    return 0x2000;
}

// @ 0x10a5a020
s_tree* __fastcall ExplicitConversion(e_token_t tok, Symbol_t* sym, s_tree* tree)
{
    if (sym && tree) {
        Type_t const* type = sym->m_type;
        if (type->m_bits & 0x40)
            warning(3, (WarningNumber)0xc5, type);
        return ExplicitTypeConversion(tok, type, tree);
    }
    return 0;
}

// @ 0x10a5a050
// regs: tree eax, type ecx (the token is always 0x20, folded)
s_tree* __fastcall ExplicitTypeConversion(e_token_t tok, Type_t const* type, s_tree* tree)
{
    unsigned int tf = type->m_flags;
    if ((tf & 0x103) == 0x101) {
        error((ErrorNumber)0x812);
        return 0;
    }
    if ((tf & 0x10f) == 0x103) {
        error((ErrorNumber)0x813);
        return 0;
    }
    Type_t const* from = tree->m_type;
    unsigned int cf = GetTreeConvFlags(type, tree, (e_cf_t)tok);
    if (cf < 0x400)
        return Convert((e_token_t)TK_CAST, type, tree, 1);
    if (type == g_typeVoid || TypesAreEqualFullCheck(type, g_typeVoid))
        return ChangeTreesType((e_token_t)TK_CAST, type, tree);
    unsigned int ff = from->m_flags;
    if (ff & 0x40) {
        error((ErrorNumber)0x815);
        return ChangeTreesType((e_token_t)TK_CAST, type, tree);
    }
    int level;
    int wn;
    if (!(ff & 0x100)) {
        // from a non-derived type
        if (!(tf & 0x100)) {
            if (!(tf & 0x400) && !(ff & 0x400))
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
            error((ErrorNumber)0x988, TK_CAST, from, type);
            return 0;
        }
        // scalar to pointer
        if (!(ff & 0x210)) {
            error((ErrorNumber)0x988, TK_CAST, from, type);
            return 0;
        }
        unsigned int cbPtr;
        unsigned int cbFrom;
        if (!g_f64) {
            cbPtr = PTRSZ(type->m_bits);
            cbFrom = from->getSizeofBasicType();
        } else {
            cbPtr = SizeOfDefaultPtr;
            if (!(from->m_bits & 0x4000))
                cbFrom = from->getSizeofBasicType();
            else
                cbFrom = 8;
        }
        if (cbFrom <= cbPtr) {
            if (cbPtr <= cbFrom)
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
            if (!g_f64 || ((ff & 0x1f) != 0x13 && (ff & 0x1f) != 0x14)) {
                warning(4, (WarningNumber)0x132, TK_CAST, from, type);
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
            }
            if ((tree->m_b6 & 7) == 3 &&
                (!from->isUnsigned() || (tree->m_ival >> 32 == 0 && (unsigned long)tree->m_ival < 0x80000000u)))
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
            level = 1;
            wn = 0x138;
        } else {
            level = 4;
            wn = 0x131;
        }
        warning(level, (WarningNumber)wn, TK_CAST, from, type);
        return ChangeTreesType((e_token_t)TK_CAST, type, tree);
    }
    // from a derived type
    if (!(tf & 0x100)) {
        // pointer to scalar
        if (!(tf & 0x210))
            error((ErrorNumber)0x988, TK_CAST, from, type);
        unsigned int cbPtr;
        unsigned int cbTo;
        if (!g_f64) {
            cbPtr = PTRSZ(from->m_bits);
            cbTo = type->getSizeofBasicType();
        } else {
            cbPtr = SizeOfDefaultPtr;
            if (!(type->m_bits & 0x4000))
                cbTo = type->getSizeofBasicType();
            else
                cbTo = 8;
        }
        if (cbPtr <= cbTo)
            return ChangeTreesType((e_token_t)TK_CAST, type, tree);
        if (g_f64 && ((tf & 0x1f) == 0x13 || (tf & 0x1f) == 0x14)) {
            warning(1, (WarningNumber)0x137, TK_CAST, from, type);
            return ChangeTreesType((e_token_t)TK_CAST, type, tree);
        }
    } else if ((ff & 0x10f) == 0x106) {
        unsigned char a;
        unsigned char b;
        if ((tf & 0x10f) == 0x106) {
            a = PTRSZ(from->m_bits);
            b = PTRSZ(type->m_bits);
        } else {
            if (!from->isDataAddress())
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
            warning(PchC.m_fStrict ? 4 : 1, (WarningNumber)0x36, TK_CAST, from, type);
            a = PTRSZ(from->m_bits);
            b = PTRSZ(type->m_bits);
        }
        if (a <= b)
            return ChangeTreesType((e_token_t)TK_CAST, type, tree);
    } else {
        if (!from->isDataAddress())
            return ChangeTreesType((e_token_t)TK_CAST, type, tree);
        if ((tf & 0x10f) == 0x106) {
            warning(PchC.m_fStrict ? 4 : 1, (WarningNumber)0x37, TK_CAST, from, type);
            unsigned char a = PTRSZ(from->m_bits);
            unsigned char b = PTRSZ(type->m_bits);
            if (a <= b)
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
        } else {
            if (!type->isDataAddress())
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
            if (PTRSZ(from->m_bits) <= PTRSZ(type->m_bits)) {
                if ((type->m_bits & 0x18) == 0x18 && (tree->m_b6 & 7) == 5) {
                    warning(1, (WarningNumber)0x78);
                    return ChangeTreesType((e_token_t)TK_CAST, type, tree);
                }
                if (tree->m_op == 3 && type->isSinglePointerToData()) {
                    Type_t const* p = from;
                    if (from->isPointer())
                        p = from->m_sub;
                    Type_t const* tAlt = (PchC.m_fStrict && PchC.m_fUnsignedChar) ? g_typeAC : g_typeA8;
                    if (p->m_sub == g_typeA4 || TypesAreEqualFullCheck(p->m_sub, g_typeA4)) {
                        if (type->m_sub == g_typeA8 || TypesAreEqualFullCheck(type->m_sub, g_typeA8)) {
                            warning(1, (WarningNumber)0x389, type);
                            return ChangeTreesType((e_token_t)TK_CAST, type, tree);
                        }
                    } else if (p->m_sub == tAlt || TypesAreEqualFullCheck(p->m_sub, tAlt)) {
                        if (type->m_sub == g_typeA4 || TypesAreEqualFullCheck(type->m_sub, g_typeA4)) {
                            warning(1, (WarningNumber)0x38a, type);
                            return ChangeTreesType((e_token_t)TK_CAST, type, tree);
                        }
                    }
                }
                return ChangeTreesType((e_token_t)TK_CAST, type, tree);
            }
        }
    }
    warning(4, (WarningNumber)0x131, TK_CAST, from, type);
    return ChangeTreesType((e_token_t)TK_CAST, type, tree);
}

// @ 0x10a5a570  (static; reached with the tree in eax, the target type in ecx)
// An int-sized `1 << n` stored into a 64-bit integer overflows before the widening: warn (4-byte shift of the
// constant 1, widened to 8 bytes).
static void __fastcall CheckShiftWidening(s_tree* tree, Type_t const* type)
{
    if (type->m_flags & 0x10) {
        if (type->getSizeof() == 8 && (tree->m_type->m_flags & 0x10)) {
            if (tree->m_type->getSizeof() == 4 && (tree->m_b6 & 7) == 2 && tree->m_op == 0xee &&
                (tree->m_right->m_b6 & 7) != 3) {
                s_tree* l = tree->m_left;
                if ((l->m_b6 & 7) == 3 && l->m_ival == 1)
                    warning(3, (WarningNumber)0x14e, 0xee);
            }
        }
    }
}

// @ 0x10a5a5f0
// regs: tree eax; tok and type on the stack
void __fastcall CheckLossOfData(e_token_t tok, s_tree* tree, Type_t const* type)
{
    CheckShiftWidening(tree, type);
    if (**g_pWarnLevel < 2)
        return;
    if (!(type->m_flags & 0x30))
        return;
    switch ((int)tok) {
    case 0xe: case 0x2e: case 0x33: case 0xde: case 0xe7: case 0xe9: case 0xeb: case 0xfc:
        break;
    default:
        return;
    }
    if (!tree)
        return;
    Type_t const* from = tree->m_type;
    if (!(from->m_flags & 0x30))
        return;
    if (!(tree->m_b5 & 0xe) && (from->m_flags & 0x10)) {
        unsigned char e = EncodeValueSize(from->getSizeofBasicType());
        tree->m_b5 ^= (e * 2 ^ tree->m_b5) & 0xe;
        bool sz = from->isSize_t();
        tree->m_b5 ^= (tree->m_b5 ^ (unsigned char)sz) & 1;
    }
    bool fWarned = false;
    unsigned long cbTo;
    unsigned long cbFrom;
    if (!g_f64 || !(type->m_bits & 0x4000))
        cbTo = type->getSizeofBasicType();
    else
        cbTo = 8;
    if (!g_f64 || !(from->m_bits & 0x4000))
        cbFrom = from->getSizeofBasicType();
    else
        cbFrom = 8;
    unsigned int ft = type->m_flags;
    unsigned int ff = from->m_flags;
    int sFrom = sizeof_bt[ff & 0xf];
    unsigned long sTo = sizeof_bt[ft & 0xf];
    int level;
    if (!(ff & 0x20)) {
        if (!(ft & 0x20)) {
            if ((tree->m_b6 & 7) == 3) {
                int hi = (int)(tree->m_ival >> 32);
                if (type->isUnsigned() && !from->isUnsigned() && hi < 0)
                    warning(4, (WarningNumber)0xf5, tok, from, type);
                if (type->m_flags == from->m_flags)
                    return;
                bool fu1 = type->isUnsigned();
                bool fu2 = from->isUnsigned();
                if (ovassignchk(fu1, (int)cbTo, fu2, tree->m_ival) == 0) {
                    if (!g_f64)
                        return;
                    sTo = cbTo;
                    if (!(type->m_bits & 0x4000) && !(from->m_bits & 0x4000))
                        return;
                }
                if (((tree->m_b5 >> 1) & 7) <= EncodeValueSize(sTo))
                    return;
                warning(2, (WarningNumber)0x131, tok, from, type);
                return;
            }
            bool fCheck = false;
            if (sTo < (unsigned long)sFrom) {
                if (((tree->m_b5 >> 1) & 7) <= EncodeValueSize(sTo))
                    fCheck = true;
            } else {
                fCheck = true;
            }
            if (fCheck) {
                if (!g_f64)
                    return;
                if (cbFrom <= cbTo)
                    return;
                if (((tree->m_b5 >> 1) & 7) <= EncodeValueSize(cbTo))
                    return;
            }
            if ((type->isSize_t() || (tree->m_b5 & 1)) && g_f64) {
                if (!warning(3, (WarningNumber)0x10b, tok, type))
                    return;
                fWarned = true;
            } else if ((ff & 0x210) &&
                       (tree->m_op == 0xfc || tree->m_op == 0xfe || tree->m_op == 0xac || sFrom == 8) &&
                       warning(3, (WarningNumber)0xf2, tok, from, type)) {
                fWarned = true;
            }
            if (!g_f64 || cbFrom != 8 || sFrom == 8) {
                level = 3;
                if ((ff & 0x1f) == 0x13 || (ff & 0x200))
                    level = 4;
            } else {
                level = 3;
            }
            if (fWarned)
                return;
            warning(level, (WarningNumber)0xf4, tok, from, type);
            return;
        }
        // integer to real
        unsigned long cbI = from->getSizeofBasicType();
        unsigned long cbR = type->getSizeofBasicType();
        if (cbI < cbR)
            return;
        if ((tree->m_b6 & 7) == 3) {
            LiteralInt2Real_helper(tok, tree, type, 0, false);
            return;
        }
    } else if (!(ft & 0x10)) {
        // real to real
        if ((tree->m_b6 & 7) == 3) {
            LiteralReal2Real_helper(tok, tree, type);
            return;
        }
        unsigned long cbF = from->getSizeofBasicType();
        unsigned long cbT = type->getSizeofBasicType();
        if (cbT < cbF) {
            level = 3;
        } else {
            cbF = from->getSizeofBasicType();
            cbT = type->getSizeofBasicType();
            if (cbT != cbF)
                return;
            if ((ff & 0x28) != 0x28)
                return;
            if ((ft & 0x28) == 0x28)
                return;
            level = 4;
        }
        warning(level, (WarningNumber)0xf4, tok, from, type);
        return;
    }
    warning(2, (WarningNumber)0xf4, tok, from, type);
}

// @ 0x10a5ab40
// regs: tree eax, type ecx, tok edx
s_tree* __fastcall ChangeTreesType(e_token_t tok, Type_t const* type, s_tree* tree)
{
    if (!tree)
        return 0;
    unsigned short q = type->m_bits & 0x18;
    if (q != 0x18 && q != 8) {
        if ((tree->m_b6 & 7) != 3) {
            if (tok != TK_CAST && tok != TK_CAST_BASED)
                tytr_type(tok, type, tree, 0);
            return AddCastNode(type, tree);
        }
        CheckLossOfData(tok, tree, type);
        return ConvertConstantTree(tok, type, tree);
    }
    return DeBase(ConvertToBased(type, tree));
}

// @ 0x10a5abc0
// regs: type ebx, tree esi, tok [esp+4]
s_tree* __fastcall ConvertConstantTree(e_token_t tok, Type_t const* type, s_tree* tree)
{
    s_realt r;
    int status;
    if ((tree->m_type->m_flags & 0x200) && !(type->m_flags & 0x200))
        tree->m_type = g_typeInt;
    Type_t const* from = tree->m_type;
    unsigned int ff = from->m_flags;
    if (!(ff & 0x10) && !(ff & 0x100)) {
        // the constant is a real
        if (ff & 0x20) {
            if (type->m_flags & 0x10) {
                __int64 iv;
                if (_IMrt_bigint(*tree->m_pReal, iv))
                    warning(2, (WarningNumber)0x38);
                tree->m_op = TK_CONST;
                tree->m_ival = iv;
            } else if (type->m_flags & 0x20) {
                r = *tree->m_pReal;
            }
        }
    } else {
        unsigned int tf = type->m_flags;
        if (!(tf & 0x10) && !(tf & 0x100)) {
            // integer constant to a real
            if (tf & 0x20) {
                int fNeg = (!from->isUnsigned() && (int)(tree->m_ival >> 32) < 0) ? 1 : 0;
                Int2Real(&r, &tree->m_ival, 10, fNeg);
                if (__FMs_rt())
                    warning(2, (WarningNumber)0x38);
            }
        } else {
            tree->m_ival = cast_const(tok, tree->m_ival, from, type);
            if (IS_UNSIGNED_FLAGS(type->m_flags) && !IS_UNSIGNED_FLAGS(from->m_flags))
                tree->m_type = from->addUnsigned();
        }
    }
    if (type->m_flags & 0x20) {
        unsigned long cb = type->getSizeofBasicType();
        if (g_fRoundR4 && cb != 8 && cb == 4) {
            float f;
            __FMrt_r4(&r, &f);
            *(double*)&r = (double)f;
        }
        r.m_cb = (unsigned short)type->getSizeofBasicType();
        tree->m_op = TK_CONST;
        s_realt* p = (s_realt*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(sizeof(s_realt));
        *p = r;
        tree->m_pReal = p;
    }
    tree->m_type = type;
    return tree;
}

// @ 0x10a5ae20
// regs: tree eax, type ecx
s_tree* __fastcall AddCastNode(Type_t const* type, s_tree* tree)
{
    s_tree* n = NewTreeNode();
    n->m_b6 = 1;
    n->m_op = TK_CAST;
    n->m_left = tree;
    n->m_type = type;
    SetValueSizeFromType(n, type);
    unsigned long cbFrom;
    if (!(tree->m_type->m_bits & 0x4000))
        cbFrom = tree->m_type->getSizeofBasicType();
    else
        cbFrom = 8;
    if (g_f64 && tree->m_op == TK_PTRCAST && (tree->m_type->m_flags & 0x4000)) {
        unsigned long cbTo = type->getSizeofBasicType();
        if (cbFrom < cbTo)
            warning(1, (WarningNumber)0x13f, TK_PTRCAST, tree->m_type, type);
    }
    return n;
}

// @ 0x10a5aec0
// regs: tok eax
void __fastcall warning_truncate(e_token_t tok)
{
    if (tok != TK_CAST && tok != 0x1a1) {
        warning(2, (WarningNumber)0x135);
        return;
    }
    warning(4, (WarningNumber)0x136);
}

// @ 0x10a5aef0
// The 64-bit value v of a constant of type `from`, converted to type `to` (zero- or sign-extended per the
// destination's size and signedness); warns when bits are lost.
__int64 __fastcall cast_const(e_token_t tok, __int64 v, Type_t const* from, Type_t const* to)
{
    if ((to->m_flags & 0x100) && ((to->m_flags & 0x10f) == 0x106 || (to->m_flags & 0x10f) == 0x102)) {
        unsigned int sh = (8 - to->getSizeofBasicType()) * 8;
        v <<= sh;
        sh = (8 - to->getSizeofBasicType()) * 8;
        return (unsigned __int64)v >> sh;
    }
    unsigned long cbTo = to->getSizeofBasicType();
    if (from->m_flags & 0x210) {
        unsigned long cbFrom = from->getSizeofBasicType();
        if (cbFrom < cbTo) {
            __int64 w = v;
            switch (cbFrom) {
            case 2:
                w = from->isUnsigned() ? (__int64)(unsigned short)v : (__int64)(short)v;
                break;
            case 4:
                w = from->isUnsigned() ? (__int64)(unsigned int)v : (__int64)(int)v;
                break;
            case 8:
            case 16:
                break;
            default:
                w = from->isUnsigned() ? (__int64)(unsigned char)v : (__int64)(signed char)v;
                break;
            }
            if (w != v)
                warning_truncate(tok);
            v = w;
        }
    }
    int fSrc;
    int fDst;
    if (PchC.m_fStrict && from->getSizeofBasicType() == to->getSizeofBasicType()) {
        fSrc = (from->isUnsigned() || from->isPointer()) ? 1 : 0;
        fDst = 1;
    } else {
        unsigned int f = from->m_flags;
        fSrc = ((f & 0x4000) || (!PchC.m_fStrict && (f & 0x1fff) == 0x11 && !(f & 0x2000) && PchC.m_fUnsignedChar) ||
                ((f & 0x100) && ((f & 0x10f) == 0x106 || (f & 0x10f) == 0x102))) ? 1 : 0;
        unsigned int g = to->m_flags;
        fDst = ((g & 0x4000) || (!PchC.m_fStrict && (g & 0x1fff) == 0x11 && !(g & 0x2000) && PchC.m_fUnsignedChar)) ? 1 : 0;
    }
    if (ovassignchk((unsigned short)fSrc, (int)to->getSizeofBasicType(), fDst, v)) {
        if (tok == TK_CAST || tok == 0x1a1)
            warning(4, (WarningNumber)0x136);
        else
            warning(2, (WarningNumber)0x135, (int)tok);
    }
    switch (cbTo) {
    case 2:
        return to->isUnsigned() ? (__int64)(unsigned short)v : (__int64)(short)v;
    case 4:
        return to->isUnsigned() ? (__int64)(unsigned int)v : (__int64)(int)v;
    case 8:
    case 16:
        return v;
    default:
        if (IS_UNSIGNED_FLAGS(to->m_flags))
            return (__int64)(unsigned char)v;
        return (__int64)(signed char)v;
    }
}

// @ 0x10a5b280
// regs: tree eax, type ecx, tok edx
s_tree* __fastcall ConvertIndir(e_token_t tok, Type_t const* type, s_tree* tree)
{
    unsigned int tf = type->m_flags;
    if ((tf & 0x100) && (tree->m_b6 & 0x80)) {
        if ((type->m_bits & 0x18) == 0x18) {
            Type_t t;
            t.m_flags = 0x102;
            t.m_bits = CanonModifiers(0x102, (unsigned short)tf);
            t.m_sub = type->m_sub;
            t.m_info = 0;
            t.m_x0c = 0;
            t.m_x10 = 0;
            tree->m_type = hash_type(&t);
        } else {
            tree->m_type = type;
        }
        if ((tree->m_type->m_flags & 0x10f) != 0x102 || !(tree->m_type->m_sub->m_flags & 0x40))
            tree->m_b6 &= 0x7f;
        return tree;
    }
    if (!(tree->m_type->m_flags & 0x100)) {
        unsigned short q = type->m_bits & 0x18;
        if (q == 0x18 || q == 8)
            return DeBase(ConvertToBased(type, tree));
        if ((tree->m_b6 & 7) != 3)
            return AddCastNode(type, tree);
    } else {
        unsigned short q = type->m_bits & 0x18;
        if (q == 0x18 || q == 8)
            return DeBase(ConvertToBased(type, tree));
        if (!(tf & 0x40) && !FSameBT(type, tree->m_type)) {
            q = type->m_bits & 0x18;
            if (q == 0x18 || q == 8)
                return DeBase(ConvertToBased(type, tree));
            if ((tree->m_b6 & 7) != 3)
                return AddCastNode(type, tree);
        } else {
            return AddCastNode(type, tree);
        }
    }
    CheckShiftWidening(tree, type);
    return ConvertConstantTree((e_token_t)TK_CAST_BASED, type, tree);
}

// @ 0x10a5b400
// regs: tree ebx, type esi
s_tree* __fastcall Convert(e_token_t tok, Type_t const* type, s_tree* tree, int fNoWarn)
{
    if (!tree)
        return 0;
    Type_t const* from = tree->m_type;
    if (!fNoWarn)
        CheckShiftWidening(tree, type);
    if ((type->m_flags & 0x100) || (from->m_flags & 0x100)) {
        if (type == from || TypesAreEqualFullCheck(type, from))
            return tree;
        return ConvertIndir(tok, type, tree);
    }
    if ((type == from || TypesAreEqualFullCheck(type, from)) && !(from->m_bits & 0x4000) &&
        !(type->m_bits & 0x4000)) {
        tree->m_b6 &= 0x7f;
        return tree;
    }
    if (FSameBT(from, type)) {
        if (from->getQualifiers() == type->getQualifiers() && !(from->m_bits & 0x4000) &&
            !(type->m_bits & 0x4000)) {
            tree->m_type = type;
            tree->m_b6 &= 0x7f;
            return tree;
        }
    }
    return ChangeTreesType(tok, type, tree);
}

// @ 0x10a5b4d0
// Builds the tree that loads a CLR object through the $MultiByteTokenSym$ token for tree's type (va_arg).
s_tree* __fastcall BuildCorLDObj(s_tree* tree)
{
    Type_t const* t = tree->m_type;
    s_tree* addr = InternalAddressOf(skip_cast(tree), 2);
    Symbol_t* tag;
    MetaDataEmitter* mde = (MetaDataEmitter*)t;       // the emitter's `this` is unused (the original passes the type)
    if (!(t->m_flags & 0x400)) {
        Id_t* id = GetIdForTypeDname(t, "$MultiByteTokenSym$", false);
        tag = mde->GetArbMultibyteTagForType(id, t, true);
    } else {
        tag = (t->m_flags & 0x400) ? (Symbol_t*)t->m_info : 0;
    }
    Symbol_t* tok = mde->GetTokenSymFor_va_arg(tag->m_type);
    addr->m_b5 |= 0x20;
    s_tree* n1 = NewTreeNode();
    n1->m_b6 = 2;
    n1->m_op = 0xf9;
    n1->m_left = addr;
    n1->m_type = addr->m_type;
    n1->m_right = 0;
    n1->m_link = n1;
    s_tree* last = n1;
    s_tree* id = BuildIdent(tok, false);
    if (id) {
        s_tree* n2 = NewTreeNode();
        n2->m_b6 = 2;
        n2->m_op = 0xf9;
        n2->m_left = id;
        n2->m_type = id->m_type;
        n2->m_right = n1;
        n2->m_link = n1->m_link;
        n1->m_link = n2;
        last = n2;
    }
    s_tree* c = NewTreeNode();
    c->m_b6 = 3;
    c->m_op = TK_CONST;
    c->m_type = g_typeInt;
    c->m_ival = 0x21b;
    c->m_b5 ^= (ValueSize(0x21b) * 2 ^ c->m_b5) & 0xe;
    s_tree* r = NewTreeNode();
    r->m_left = c;
    r->m_right = last;
    r->m_b6 = 2;
    r->m_op = 0xfe;
    r->m_type = t;
    return r;
}

// @ 0x10a5b650
Type_t const* Type_t::addUnsigned() const
{
    if (!(m_flags & 0x4000) &&
        (PchC.m_fStrict || (m_flags & 0x1fff) != 0x11 || (m_flags & 0x2000) || !PchC.m_fUnsignedChar)) {
        Type_t t = *this;
        *(unsigned long*)&t |= 0x4000;
        return hash_type(&t);
    }
    return this;
}
