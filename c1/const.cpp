// const.obj: constant trees and constant folding: building integer / real / string constants, the folder for binary
// operators on two constants (crush_bcons), and float_op for real operands, plus a few Type_t / s_tree predicates.
// c1.dll 0x10a230e0-0x10a246b1, 21 functions. Status: src/c1/const.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
#include "c1.h"

#define C1_FILE "const.c"

/* local declarations: to merge into the shared headers */

enum WarningNumber { WARNING_NONE = 0 };

class Symbol_t;
struct s_string {                                    // a string constant's characters (token / tree value)
    unsigned char* m_chars;                          // +0x00 [I]
    unsigned short m_cb;                             // +0x04 length in bytes [C 0x10a23190]
    unsigned char m_flags;                           // +0x06 bit 0: wide
};

struct s_realt {                                     // a real constant: 12 bytes (80-bit extended + pad)
    unsigned long m_w[3];
};
struct rcon {                                        // a real constant on a lifetime heap
    unsigned long m_w[3];
};
struct u_value {                                     // a constant's value; real constants keep a pointer to an s_realt in m_lo
    unsigned long m_lo;                              // +0x00
    unsigned long m_hi;                              // +0x04
};

class Type_t {                                       // 0x14 bytes, hash-consed by hash_type
public:
    unsigned short m_flags;                          // +0x00 0x10 integer, 0x20 real, 0x100 derived (pointer/array/...), 0x10f kind
    unsigned short m_quals;                          // +0x02 0x18: based pointer bits [I]; 0x4000 unsigned
    Type_t const* m_sub;                             // +0x04 element / pointed-to type (derived types)
    unsigned long m_info;                            // +0x08 array length; tag symbol for classes
    unsigned long m_x0c;
    unsigned long m_x10;

    bool isDataAddress() const;                      // 0x10a24600 (in eax)
    bool isBasedPointerToData() const;               // 0x10a24620 (in eax)
    bool isPointer() const;                          // 0x10a24650 (in eax)
    static Type_t const* __fastcall createType(unsigned short flags, unsigned short quals, Symbol_t* tag);   // 0x10a24680
    bool isUnsigned() const;                         // 0x10a1d780 (other module)
    unsigned long getSizeofBasicType() const;        // 0x10a43430 (other module)
};
C1_SIZE(Type_t, 0x14);
Type_t const* __fastcall hash_type(Type_t*);                                               // 0x10a43640

struct s_tree {                                      // an expression node, 0x18 bytes from the lifetime heaps
    unsigned short m_op;                             // +0x00
    unsigned short m_w2;                             // +0x02 the op the constant was folded from
    unsigned char m_f4;                              // +0x04 bit 0: real constant is 0 or 1; bit 3: not foldable
    unsigned char m_f5;                              // +0x05 bits 1..3: ValueSize
    unsigned char m_kind;                            // +0x06 low 3 bits: 2 operator, 3 constant, 5 string; 0x80 zero; 0x40 div by 0
    unsigned char m_pad7;
    Type_t const* m_type;                            // +0x08
    s_tree* m_last;                                  // +0x0c
    union {
        struct { unsigned long m_lo; unsigned long m_hi; };         // +0x10 an integer constant
        s_realt* m_real;                                            // +0x10 a real constant
    };
    bool TypeIsPointer() const;                      // 0x10a245d0 (in eax)
};
C1_SIZE(s_tree, 0x18);
#define TK_MASK 7
#define TK_CONST 3
#define TK_STRING 5

// The program's basic types (PchS +0x88...: filled when the types are made)
struct PchS_s {
    unsigned char m_unk00[0x88];
    Type_t const* m_ty88;                            // 0x10a8a578 type of a 0x26 real
    Type_t const* m_ty8c;                            // 0x10a8a57c type of a 0x27 real
    Type_t const* m_ty90;                            // 0x10a8a580 the other real
    Type_t const* m_tyInt;                           // 0x10a8a584 int
    Type_t const* m_tyInt64;                         // 0x10a8a588 __int64
    unsigned char m_unk9c[0x2c];
    Type_t const* m_tySizeT;                         // 0x10a8a5b8
    unsigned char m_unkcc[0xf0 - 0xcc];
};
extern PchS_s PchS;                                  // 0x10a8a4f0

struct PchC_s {                                      // compiler options (only the bytes used here)
    unsigned char m_unk0[4];
    bool m_f04;                                      // +0x04 0x10a8b2ec
    unsigned char m_unk05[3];
    bool m_f08;                                      // +0x08 0x10a8b2f0
    unsigned char m_unk09[0x42];
    bool m_fNoFold;                                  // +0x4b 0x10a8b333: no floating point folding
};
extern PchC_s PchC;                                  // 0x10a8b2e8

extern lifetime_e currentTreeLife;                   // 0x10a8a300
extern s_realt Realt_const0;                         // 0x10a8bd50
extern s_realt Realt_const1;                         // 0x10a8bd5c
extern u_value C_value;                              // 0x10ab5ef8
extern unsigned char FPPrecision;                    // 0x10a8af9d (the precision control the real ops take)

// other modules
bool __cdecl warning(int, WarningNumber, ...);                                             // 0x10a50aa0
int __fastcall ovachk(__int64, __int64, int, unsigned short);                              // 0x10a1d250
int __fastcall ovschk(__int64, __int64, int, unsigned short);                              // 0x10a1d3a0
int __fastcall ovmchk(__int64, __int64, int, unsigned short);                              // 0x10a1d0c0
s_tree* __fastcall skip_ptr_sized_casts(s_tree*);                                          // 0x10a309b0
// the real-number runtime (msvcrt-style helpers, register calling convention in the original)
extern "C" int __cdecl __FMcompare(s_realt const* a, s_realt const* b, int cc);            // 0x10a62f90
extern "C" int __cdecl __FMadd(s_realt* res, s_realt const* a, s_realt const* b, int prec);   // 0x10a62dc0
extern "C" int __cdecl __FMsub(s_realt* res, s_realt const* a, s_realt const* b, int prec);   // 0x10a62e30
extern "C" int __cdecl __FMmul(s_realt* res, s_realt const* a, s_realt const* b, int prec);   // 0x10a62ea0
extern "C" int __cdecl __FMdiv(s_realt* res, s_realt const* a, s_realt const* b, int prec);   // 0x10a62f10
extern "C" void __cdecl __FMrt_trunc(s_realt* res);                                        // 0x10a62cd0
extern "C" int __cdecl __FMs_rt(void);                                                     // 0x10a62ff0
s_realt __fastcall IntToReal(__int64* v, int kind, int fNegative);                         // 0x10a1d7c0

// prototypes of this module
s_tree* __fastcall build_const(Type_t const* type, u_value const& v, lifetime_e life);
s_tree* __fastcall BuildBigIntNoTTZero(__int64 v, int cb);
s_tree* __fastcall finish_constant(s_tree* node, Type_t const* type, __int64 v);
s_tree* __fastcall finish_constant(s_tree* node, Type_t const* type, s_realt& r);
s_tree* __fastcall crush_bcons_worker(s_tree* node, s_tree* right, s_tree* left);
s_tree* __fastcall crush_bcons_strlit_ne_null(s_tree* nullConst, s_tree* node, s_tree* other);
s_tree* __fastcall float_op(s_tree* node, s_realt* left, s_realt* right);

// the lifetime heap trees are allocated from
#define TREE_HEAP() HeapManager::ActiveHeaps[currentTreeLife]

// @ 0x10a230e0
// The size class of an integer constant's value: 1 fits a short, 2 an unsigned short, 3 a 32-bit pattern, 4 needs 64 bits.
unsigned char __fastcall ValueSize(__int64 v)
{
    if (v < 0) {
        if ((unsigned __int64)(v + 0x80) < 0x100)
            return 1;
        if ((unsigned __int64)(v + 0x8000) < 0x10000)
            return 2;
        if ((int)(v >> 32) + ((unsigned int)v > 0x7fffffff) != 0)
            return 4;
        return 3;
    }
    if ((v >> 32) == 0 && (unsigned int)v < 0x8000)
        return 1;
    if ((v >> 32) != 0)
        return 4;
    if ((unsigned int)v < 0x10000)
        return 2;
    return 3;
}

// @ 0x10a23190
// regs: s esi
// The type of a string literal: array of char (or wchar_t when wide), as long as the string.
Type_t const* __fastcall create_type_for_string_constant(s_string* s)
{
    unsigned short code;
    if (s->m_flags & 1)
        code = 0x4012;
    else if (PchC.m_f04 && PchC.m_f08)
        code = 0x4011;
    else
        code = 0x11;
    Type_t t;
    memset(&t, 0, sizeof(t));
    t.m_flags = code;
    Type_t const* elem = hash_type(&t);
    unsigned int width = (s->m_flags & 1) ? 2 : 1;
    memset(&t, 0, sizeof(t));
    t.m_flags = 0x103;
    t.m_sub = elem;
    t.m_info = s->m_cb / width;
    return hash_type(&t);
}

// @ 0x10a23230
// regs: type edi, v ebx
// A constant tree of the type holding the value (integers inline, a real by pointer in v.m_lo).
s_tree* __fastcall build_const(Type_t const* type, u_value const& v, lifetime_e)
{
    s_tree* t = (s_tree*)TREE_HEAP().AllocEven(sizeof(s_tree));
    t->m_kind = TK_CONST;
    t->m_op = 0x21;
    Type_t const* base = type;
    while (base->m_flags & 0x100)
        base = base->m_sub;
    if (base->m_flags & 0x10) {
        t->m_lo = v.m_lo;
        t->m_hi = v.m_hi;
        if ((v.m_lo | v.m_hi) == 0)
            t->m_kind = 0x83;
        t->m_f5 ^= ((ValueSize(*(__int64*)&v) * 2) ^ t->m_f5) & 0xe;
        t->m_type = type;
        return t;
    }
    base = type;
    while (base->m_flags & 0x100)
        base = base->m_sub;
    if (base->m_flags & 0x20) {
        s_realt* r = (s_realt*)v.m_lo;
        t->m_real = r;
        if (__FMcompare(&Realt_const0, r, 1) || __FMcompare(&Realt_const1, r, 1))
            t->m_f4 |= 1;
    }
    t->m_type = type;
    return t;
}

// @ 0x10a23300
// regs: v on the stack, cb on the stack
s_tree* __fastcall BuildBigIntNoTTZero(__int64 v, int cb)
{
    s_tree* t = (s_tree*)TREE_HEAP().AllocEven(sizeof(s_tree));
    t->m_kind = TK_CONST;
    switch (cb) {
    case 1:
    case 2:
    case 4:
        t->m_op = 0x21;
        t->m_type = PchS.m_tyInt;
        break;
    case 8:
        t->m_op = 0x21;
        t->m_type = PchS.m_tyInt64;
        break;
    }
    *(__int64*)&t->m_lo = v;
    t->m_f5 ^= ((ValueSize(v) * 2) ^ t->m_f5) & 0xe;
    return t;
}

// @ 0x10a233a0
s_tree* __fastcall BuildBigInt(__int64 v, int cb)
{
    s_tree* t = BuildBigIntNoTTZero(v, cb);
    if (v == 0)
        t->m_kind |= 0x80;
    return t;
}

// @ 0x10a233d0
s_tree* __fastcall BuildSizetInt(__int64 v)
{
    s_tree* t = (s_tree*)TREE_HEAP().AllocEven(sizeof(s_tree));
    t->m_kind = TK_CONST;
    t->m_op = 0x21;
    t->m_type = PchS.m_tySizeT;
    *(__int64*)&t->m_lo = v;
    if (v == 0)
        t->m_kind = 0x83;
    t->m_f5 = (((ValueSize(v) * 2) ^ t->m_f5) & 0xe) ^ t->m_f5 | 1;
    return t;
}

// @ 0x10a23440
s_tree* __fastcall BuildCintNoTTZero(long v)
{
    s_tree* t = (s_tree*)TREE_HEAP().AllocEven(sizeof(s_tree));
    t->m_kind = TK_CONST;
    t->m_op = 0x21;
    t->m_type = PchS.m_tyInt;
    t->m_lo = v;
    t->m_hi = v >> 31;
    t->m_f5 ^= ((ValueSize((__int64)v) * 2) ^ t->m_f5) & 0xe;
    return t;
}

// @ 0x10a234a0
// regs: v esi
s_tree* __fastcall BuildCint(long v)
{
    s_tree* t = BuildCintNoTTZero(v);
    if (v == 0)
        t->m_kind |= 0x80;
    return t;
}

// @ 0x10a234c0
// regs: type edi; node, v on the stack
// Makes the folded constant of type `type` and remembers which operator it came from.
s_tree* __fastcall finish_constant(s_tree* node, Type_t const* type, __int64 v)
{
    C_value.m_lo = (unsigned long)v;
    C_value.m_hi = (unsigned long)(v >> 32);
    s_tree* t = build_const(type, C_value, currentTreeLife);
    t->m_w2 = node->m_op;
    return t;
}

// @ 0x10a234f0
// regs: type edi; node, r on the stack
s_tree* __fastcall finish_constant(s_tree* node, Type_t const* type, s_realt& r)
{
    s_realt* copy = (s_realt*)TREE_HEAP().AllocEven(sizeof(s_realt));
    *copy = r;
    C_value.m_lo = (unsigned long)copy;
    return build_const(type, C_value, currentTreeLife);
}

// @ 0x10a23540
// regs: node eax, left ecx, right edx
s_tree* __fastcall crush_bcons(s_tree* node, s_tree* left, s_tree* right)
{
    if (!node)
        return 0;
    if (!(left->m_f4 & 8) && !(right->m_f4 & 8))
        return crush_bcons_worker(node, right, left);
    node->m_f4 |= 8;
    return node;
}

// Is the type's value signed negative (hi word set) for the unsigned-aware tests below
static __forceinline bool NegativeSigned(Type_t const* t, long hi)
{
    return !t->isUnsigned() && hi < 0;
}

// @ 0x10a23570
// Folds `left op right` when both are constants (integers through 64-bit arithmetic, reals through float_op).
// node is the operator tree; the result is a new constant tree (or node itself when it can't be folded).
s_tree* __fastcall crush_bcons_worker(s_tree* node, s_tree* right, s_tree* left)
{
    int op = (short)node->m_op;
    bool fSizeFlag = false;                           // local_7d: a 32-bit unsigned int operand was seen
    Type_t const* lt;
    Type_t const* rt;

    if ((left->m_kind & 7) != TK_CONST) {
        if (op == 0xe0)
            return crush_bcons_strlit_ne_null(right, node, left);
        return node;
    }
    lt = left->m_type;
    rt = right->m_type;
    if ((right->m_kind & 7) != TK_CONST) {
        if (op == 0xd || op == 0x19) {
            // constant && / || non-constant: the constant decides it when it is the short-circuit value
            unsigned int nz;
            if (!(lt->m_flags & 0x20)) {
                nz = (left->m_lo != 0 || left->m_hi != 0);
            } else {
                nz = __FMcompare(&Realt_const0, left->m_real, 6);
            }
            if ((nz != 0) != (op == 0xd))
                return finish_constant(node, PchS.m_tyInt, (__int64)nz);
        } else if (op == 0xe0) {
            return crush_bcons_strlit_ne_null(left, node, right);
        }
        return node;
    }

    if ((lt->m_flags & 0x20) || (rt->m_flags & 0x20)) {
        // a real operand: both sides to reals, then float_op
        s_realt lr, rr;
        if (!(lt->m_flags & 0x20)) {
            lr = IntToReal((__int64*)&left->m_lo, 10, NegativeSigned(lt, left->m_hi));
            if (__FMs_rt())
                warning(2, (WarningNumber)0x38);
        } else {
            lr = *left->m_real;
        }
        if (!(rt->m_flags & 0x20)) {
            rr = IntToReal((__int64*)&right->m_lo, 10, NegativeSigned(rt, right->m_hi));
            if (__FMs_rt())
                warning(2, (WarningNumber)0x38);
        } else {
            rr = *right->m_real;
        }
        return float_op(node, &lr, &rr);
    }

    // integer operands
    Type_t const* resType = 0;                        // local_7c: forced result type
    unsigned long sizeL = lt->getSizeofBasicType();   // local_60
    unsigned long sizeR = rt->getSizeofBasicType();   // local_54
    unsigned long resSize;                            // local_70
    bool unsignedRes;                                 // local_84
    unsigned int lflags = lt->m_flags;                // local_64

    if (!(lt->m_flags & 0x100) && !(rt->m_flags & 0x100)) {
        if (sizeL == sizeR) {
            if (sizeL == 1) {
                unsignedRes = false;
                resSize = 4;
            } else {
                unsignedRes = lt->isUnsigned() || rt->isUnsigned();
                if (sizeL < 4)
                    resSize = 4;
                else
                    resSize = sizeL;
            }
            if (resSize == 4)
                fSizeFlag = ((lflags & 0x1f) == 0x14) || ((rt->m_flags & 0x1f) == 0x14);
        } else {
            if (sizeR < sizeL) {
                unsignedRes = lt->isUnsigned();
                resSize = sizeL;
            } else {
                unsignedRes = rt->isUnsigned();
                resSize = sizeR;
            }
            if (resSize == 4)
                fSizeFlag = ((lflags & 0x1f) == 0x14) || ((rt->m_flags & 0x1f) == 0x14);
        }
    } else {
        unsignedRes = true;
        resSize = lt->getSizeofBasicType();
    }

    unsigned long llo = left->m_lo, lhi = left->m_hi;     // local_50, local_4c
    unsigned long rlo = right->m_lo, rhi = right->m_hi;   // pTVar2, pTVar14

    switch (op) {
    case 0xd:
    case 0x19:
        break;
    case 0xee:
    case 0xef:
        unsignedRes = lt->isUnsigned();
        break;
    default:
        // signed/unsigned mismatch with a negative operand
        if (unsignedRes && !(lt->m_flags & 0x100) && !(rt->m_flags & 0x100) &&
            ((!(lt->m_quals & 0x4000) && (long)lhi < 0) || (!(rt->m_quals & 0x4000) && (long)rhi < 0)) &&
            op != 0xc && op != 0x18 && op != 0x1d)
            warning(2, (WarningNumber)0x134);
        break;
    }
    if (sizeL < 5)
        lhi = unsignedRes ? 0 : (unsigned long)((long)llo >> 31);
    if (sizeR < 5)
        rhi = unsignedRes ? 0 : (unsigned long)((long)rlo >> 31);

    __int64 lv = ((__int64)lhi << 32) | llo;
    __int64 rv = ((__int64)rhi << 32) | rlo;
    unsigned __int64 ulv = (unsigned __int64)lv;
    unsigned __int64 urv = (unsigned __int64)rv;
    __int64 res = 0;

    switch (op) {
    case 0xc:
        res = lv & rv;
        break;
    case 0xd:
        res = (lv != 0 && rv != 0) ? 1 : 0;
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0x16:
        res = lv - rv;
        if (!(lt->m_flags & 0x100) && !(rt->m_flags & 0x100)) {
            if (!unsignedRes && ovschk(lv, rv, (int)resSize, 0))
                warning(2, (WarningNumber)0x133, (short)op);
        } else {
            unsignedRes = false;
            if (!((lt->m_flags & 0x100) && (rt->m_flags & 0x100) && ((Type_t*)lt)->isDataAddress()))
                return node;
        }
        break;
    case 0x17:
        res = lv * rv;
        if (ovmchk(lv, rv, (int)lv, unsignedRes))
            warning(2, (WarningNumber)0x133, (short)op);
        break;
    case 0x18:
        res = lv | rv;
        break;
    case 0x19:
        res = (lv == 0 && rv == 0) ? 0 : 1;
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0x1a:
    case 0xf1:
        res = lv + rv;
        if (ovachk(lv, rv, (int)resSize, unsignedRes))
            warning(2, (WarningNumber)0x133, (short)op);
        break;
    case 0x1d:
        res = lv ^ rv;
        break;
    case 0x23:
        if (rv == 0) {
            node->m_kind = 0x40;
            return node;
        }
        res = unsignedRes ? (__int64)(ulv / urv) : lv / rv;
        break;
    case 0x24:
        if (rv == 0) {
            node->m_kind = 0x40;
            return node;
        }
        res = unsignedRes ? (__int64)(ulv % urv) : lv % rv;
        break;
    case 0xdf:
        res = (lv == rv);
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0xe0:
        res = (lv != rv);
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0xe1:
        res = unsignedRes ? (urv < ulv) : (rv < lv);
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0xe2:
        res = unsignedRes ? (urv <= ulv) : (rv <= lv);
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0xe3:
        res = unsignedRes ? (ulv < urv) : (lv < rv);
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0xe4:
        res = unsignedRes ? (ulv <= urv) : (lv <= rv);
        resType = PchS.m_tyInt;
        unsignedRes = false;
        break;
    case 0xee:
        res = lv << (rlo & 0xff);
        resType = node->m_type;
        unsignedRes = resType->isUnsigned();
        break;
    case 0xef:
        res = unsignedRes ? (__int64)(ulv >> (rlo & 0xff)) : (lv >> (rlo & 0xff));
        resType = node->m_type;
        unsignedRes = resType->isUnsigned();
        break;
    default:
        return node;
    }

    if ((op == 0x1a || op == 0x16) && node->TypeIsPointer()) {
        *(__int64*)&left->m_lo = res;
        return node;
    }
    unsigned long size;
    if (resType)
        size = resType->getSizeofBasicType();
    else
        size = resSize;
    Type_t const* ty = resType ? resType : node->m_type;
    if (size == 8)
        return finish_constant(node, ty, res);
    __int64 v = res;
    if (!unsignedRes)
        v = (__int64)(int)res;
    else
        v = (__int64)(unsigned int)res;
    if (!resType) {
        if (fSizeFlag)
            return finish_constant(node, ty, v);
    } else {
        if (size == 4 && (resType->m_flags & 0x1f) != 0x13)
            return finish_constant(node, ty, v);
    }
    return finish_constant(node, ty, v);
}

// @ 0x10a24100
// regs: nullConst ecx, node esi, other on the stack
// `ptr != "string"` where one side is a null pointer constant and the other a string literal is always true.
s_tree* __fastcall crush_bcons_strlit_ne_null(s_tree* nullConst, s_tree* node, s_tree* other)
{
    if ((nullConst->m_kind & 7) == TK_CONST &&
        (((nullConst->m_type->m_flags & 0x10f) == 0x102) || (nullConst->m_type->m_flags & 0x10)) &&
        nullConst->m_lo == 0 && nullConst->m_hi == 0) {
        s_tree* s = skip_ptr_sized_casts(other);
        if ((s->m_kind & 7) == TK_STRING) {
            u_value one;
            one.m_lo = 1;
            one.m_hi = 0;
            s_tree* t = build_const(node->m_type, one, currentTreeLife);
            t->m_f4 |= 1;
            return t;
        }
    }
    return node;
}

// @ 0x10a24180
// regs: node ecx, left edx, right esi
// Folds a binary operator on two real constants.
s_tree* __fastcall float_op(s_tree* node, s_realt* left, s_realt* right)
{
    s_realt res;
    res.m_w[0] = res.m_w[1] = res.m_w[2] = 0;
    if (PchC.m_fNoFold)
        return node;
    int cc;
    switch ((short)node->m_op) {
    case 0xd: {
        bool v = __FMcompare(&Realt_const0, left, 6) && __FMcompare(&Realt_const0, right, 6);
        return finish_constant(node, PchS.m_tyInt, v ? 1 : 0);
    }
    case 0x19: {
        bool v = !__FMcompare(&Realt_const0, left, 6) && !__FMcompare(&Realt_const0, right, 6);
        return finish_constant(node, PchS.m_tyInt, v ? 0 : 1);
    }
    case 0x16:
        if (__FMsub(&res, left, right, FPPrecision))
            warning(2, (WarningNumber)0x38);
        break;
    case 0x17:
        if (__FMmul(&res, left, right, FPPrecision))
            warning(2, (WarningNumber)0x38);
        break;
    case 0x1a:
        if (__FMadd(&res, left, right, FPPrecision))
            warning(2, (WarningNumber)0x38);
        break;
    case 0x23:
        if (__FMcompare(&Realt_const0, right, 6)) {
            if (__FMdiv(&res, left, right, FPPrecision))
                warning(2, (WarningNumber)0x38);
            break;
        }
        node->m_kind = 0x40;
        return node;
    case 0xdf:
        cc = 1;
        goto compare;
    case 0xe0:
        cc = 6;
        goto compare;
    case 0xe1:
        cc = 2;
        goto compare;
    case 0xe2:
        cc = 3;
        goto compare;
    case 0xe3:
        cc = 4;
        goto compare;
    case 0xe4:
        cc = 5;
    compare:
        return finish_constant(node, PchS.m_tyInt, (__int64)__FMcompare(right, left, cc));
    default:
        return node;
    }
    if (FPPrecision)
        __FMrt_trunc(&res);
    unsigned short code = node->m_type->m_flags & 0x1fff;
    if (code == 0x27)
        return finish_constant(node, PchS.m_ty8c, res);
    if (code == 0x26)
        return finish_constant(node, PchS.m_ty88, res);
    return finish_constant(node, PchS.m_ty90, res);
}

// @ 0x10a24540
// regs: life ecx, r on the stack
rcon* __fastcall newreal(s_realt* r, lifetime_e life)
{
    rcon* p = (rcon*)HeapManager::ActiveHeaps[life].AllocEven(sizeof(rcon));
    p->m_w[0] = r->m_w[0];
    p->m_w[1] = r->m_w[1];
    p->m_w[2] = r->m_w[2];
    return p;
}

// @ 0x10a24580
rcon* __fastcall copy_real_with_life(s_realt r, lifetime_e life)
{
    rcon* p = (rcon*)HeapManager::ActiveHeaps[life].AllocEven(sizeof(rcon));
    p->m_w[0] = r.m_w[0];
    p->m_w[1] = r.m_w[1];
    p->m_w[2] = r.m_w[2];
    return p;
}

// @ 0x10a245d0
// regs: this eax
bool s_tree::TypeIsPointer() const
{
    if ((m_type->m_flags & 0x100) && ((m_type->m_flags & 0x10f) == 0x106 || (m_type->m_flags & 0x10f) == 0x102))
        return true;
    return false;
}

// @ 0x10a24600
bool Type_t::isDataAddress() const
{
    if ((m_flags & 0x10f) != 0x102 && (m_flags & 0x10f) != 0x103)
        return false;
    return true;
}

// @ 0x10a24620
bool Type_t::isBasedPointerToData() const
{
    if ((m_flags & 0x10f) == 0x102 && ((m_quals & 0x18) == 0x18 || (m_quals & 0x18) == 8))
        return true;
    return false;
}

// @ 0x10a24650
bool Type_t::isPointer() const
{
    if ((m_flags & 0x100) && ((m_flags & 0x10f) == 0x106 || (m_flags & 0x10f) == 0x102))
        return true;
    return false;
}

// @ 0x10a24680
Type_t const* __fastcall Type_t::createType(unsigned short flags, unsigned short quals, Symbol_t* tag)
{
    Type_t t;
    memset(&t, 0, sizeof(t));
    t.m_flags = flags;
    t.m_quals = quals;
    t.m_info = (unsigned long)tag;
    return hash_type(&t);
}
