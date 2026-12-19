// c2.dll getattr.obj (F:\SP\vctools\compiler\utc\src\P2\getattr.c): reading the attributes of one front-end
// expression node from the IL stream. getattrib dispatches on the node's attribute class (_Expdat_ilattrib[op]);
// do_type reads the node's primitive type, p2type/iltype convert between the front end's type numbers and c2's
// TY words. Status in work/fleet/getattr.md.
// 14.00 p2type returns a 32-bit int (its case bodies zero-extend ax before ret); 15.00's C++ name says
// unsigned short. Hide the header's 15.00-typed declaration so getattr.c can define the 14.00 signature.
#define p2type p2type_hdr_decl_hidden
#include "c2.h"
#undef p2type
unsigned long __fastcall p2type(unsigned int feType, unsigned long size);
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"getattr.c"

// types.h's FENODE has i64 (8-byte aligned) in its v union, which pads the union from 12 to 16 bytes and puts
// sym/x/align 4 bytes too high. c2's own FENODE has a 4-byte-aligned 12-byte v union (sym 0x20, x 0x24, align
// 0x28, verified at 10b33060/10b334b0). Use a local packed overlay for every field access; keep the shared
// FENODE* only as the opaque pointer in the prototypes. Header problem recorded in work/fleet/getattr.md.
#pragma pack(push, 4)
struct GAFENODE {
    int   op;                   // 0x00
    TY    ty;                   // 0x04
    u16   fl;                   // 0x06
    int   size;                 // 0x08
    int   f0c;                  // 0x0c
    union {                     // 0x10, 12 bytes
        i64   ival;
        u32   fval[3];
        int   lo;
        void* p;
    } v;
    int   f1c;                  // 0x1c
    SSR*  sym;                  // 0x20
    union {                     // 0x24
        u8    b; short s; int i; SSR* sym2;
    } x;
    u8    align;                // 0x28
};
#pragma pack(pop)
#define FN(p) ((struct GAFENODE*)(p))

// 14.00 p2type: feType in ecx, size in eax (see the macro above for the declaration we hide).

// 10b33060 regs: op ecx, f edx, n on the stack
FENODE* __fastcall getattrib(int op, FUNC* f, FENODE* n)
{
    FN(n)->op = op;
    switch (Expdat_ilattrib[op]) {
    case 0:
        break;
    case 1:
        do_type(n);
        break;
    case 2:
        if (QuestionHasCorsig != 0 || op != 0x42) {
            FN(n)->sym = symtablook(f->symtab, keyread());
            if (FN(n)->sym != 0 && FN(n)->sym->name != 0 && strstr(FN(n)->sym->name, "__ImageBase") != 0)
                f->flags2 |= 0x2000;
        }
        break;
    case 3:
        FN(n)->sym = symtablook(f->symtab, keyread());
        do_type(n);
        PIlPtr->cur += 2;
        break;
    case 4:
        FN(n)->sym = symtablook(f->symtab, keyread());
        PIlPtr->cur += 1;
        break;
    case 5:
        do_type(n);
        PIlPtr->cur += 1;
        break;
    case 6:                                     // constant
        do_type(n);
        if ((FN(n)->ty & 0xf000) == 0x5000 || 0) {
            REALT v;
            TY ty = FN(n)->ty;
            double d;
            if (ty == 0x500a) {                 // long double: 12 bytes as stored
                v = rtread();
                ty = ((short)(v.w[2] >> 16) == 10) ? 0x500a : (TY)((v.w[2] >> 16) | 0x5000);
            } else {                            // float / double: a double, then the size
                __int64 b = doread();
                _FMputrt(&v, 8, *(double*)&b);
                ty = short_read() | 0x5000;
            }
            FN(n)->ty = ty;
            if (ty == 0x5004) {                 // round to float and back
                float fl;
                if (_FMrt_r4(&v, &fl) != 0 && FromInlining == 0)
                    warning(2, 0x2f4);
                _FMr4_rt(&fl, &v);
            } else {                            // round to double and back
                if (_FMrt_r8(&v, &d) != 0 && FromInlining == 0)
                    warning(2, 0x2f4);
                _FMputrt(&v, 8, d);
            }
            FN(n)->v.fval[0] = v.w[0];
            FN(n)->v.fval[1] = v.w[1];
            FN(n)->v.fval[2] = v.w[2];
            break;
        }
        if ((FN(n)->ty & 0xfff) == 8) {
            FN(n)->v.ival = int64read_return();
            break;
        }
        // other sizes: a long, sign-extended
        FN(n)->v.lo = loread();
        FN(n)->v.ival = (__int64)FN(n)->v.lo;
        break;
    case 7:
        do_type(n);
        // fall through
    case 8:
        FN(n)->sym = symtablook(f->symtab, keyread());
        break;
    case 9:
        do_type(n);
        // fall through
    case 10:
        FN(n)->x.b = *PIlPtr->cur++;
        break;
    case 0xb:
        ICE(299);
    case 0xc:
        FN(n)->x.s = shread();
        read_pragma_info(n);
        break;
    case 0xd:
    case 0x11:
        FN(n)->v.lo = loread();
        FN(n)->v.ival = (__int64)(long)FN(n)->v.lo;
        break;
    case 0xe:
        do_type(n);
        FN(n)->sym = symtablook(f->symtab, keyread());
        FN(n)->x.sym2 = symtablook(f->symtab, keyread());
        break;
    case 0xf:
        shread();
        break;
    default:
        ICE(0x1bd);
    case 0x12:
        do_type(n);
        FN(n)->x.i = keyread();
        break;
    case 0x13:
        do_type(n);
        FN(n)->x.i = loread();
        break;
    case 0x14:
        FN(n)->v.lo = loread();
        FN(n)->x.i = loread();
        break;
    case 0x15:
        FN(n)->v.p = symtablook(f->symtab, keyread());
        FN(n)->sym = symtablook(f->symtab, keyread());
        FN(n)->x.i = shread();
        break;
    case 0x17: {
        int len = loread();
        char* s = (char*)getmem(0, len + 1);
        zsread(s, len + 1);   // original reads len+1 bytes, then overwrites s[len]
        s[len] = 0;
        FN(n)->v.p = s;
        break;
    }
    case 0x18:
        FN(n)->sym = symtablook(f->symtab, keyread());
        do_type(n);
        break;
    case 0x19:
        do_type(n);
        FN(n)->x.b = *PIlPtr->cur++;
        FN(n)->sym = (SSR*)(long)(LongTypeIndex == 0 ? (int)shread() : loread());
        break;
    }
    return n;
}

// 10b334b0 regs: n edi. Read the node's primitive type record: bits 0-3 front-end base type, 4-8 size/alignment
// field, 9-11 log2 alignment (when the file has alignment info), 12 flag, 16 aligned.
void __fastcall do_type(FENODE* n)
{
    unsigned rec = primtype_read();
    char bt = (char)(rec & 0xf);            // original keeps bt as a byte, movsx at the p2type call
    unsigned size;
    unsigned al;                           // original keeps the alignment count in a 32-bit register

    if ((rec & 0x1000) && (Expdat_nodeattrib[FN(n)->op] & 0x400))
        FN(n)->fl |= 0x800;
    if (FN(n)->op == 0x27)
        FN(n)->fl |= 0x4000;
    if (bt == 0xc) {                            // managed type
        FN(n)->fl |= 0x1000;
        FWvmMgdTypesUsed = 1;
    }
    size = rec >> 4 & 0x1f;
    if (bt == 6 && size == 0)
        size = loread();
    if (FN(n)->op != 0x27) {
        if (AlignmentInfo == 0) {
            unsigned short ai = 0;
            unsigned t = size;
            while ((t >>= 1) != 0)
                ai++;
            al = ai;
        } else {
            al = (unsigned char)(rec >> 9) & 7;
        }
        FN(n)->ty = p2type(bt, size);
        FN(n)->align = al;
        if (rec & 0x10000) {
            FN(n)->fl |= 0x2000;
            FWvmAlignedTypesUsed = 1;
        }
        if ((Module->flags454 & 0x80) && (bt == 3 || bt == 4) && size == 8)
            FWvmNonNativePtrUsed = 1;
        if (FN(n)->ty >> 12 == 6 || FN(n)->ty >> 12 == 7)
            FN(n)->size = size;
    }
}

// 10b335c0 regs: ty ax. c2 type class -> the front end's type number
int __fastcall iltype(TY ty)
{
    switch (ty >> 12) {
    // case bodies emitted in this order by the original (jump table by class value)
    case 0: return 0;
    case 1: return 1;
    case 2: return 2;
    case 8: return 7;
    case 4: return 4;
    case 3: return 3;
    case 5: return 5;
    case 7: return 0xe;
    case 6: return 6;
    case 0xc:
    case 0xd: return 0xd;
    case 0xe: return 0x12;
    case 0xf: return 0x11;
    default: ICE(0x269);
    }
}

// 10b33670 regs: feType ecx, size eax. Front-end type number and size -> c2 type word
unsigned long __fastcall p2type(unsigned int feType, unsigned long size)
{
    unsigned r = size;
    switch (feType) {
    // case bodies emitted in this order by the original
    case 0:
        return 0;
    case 5:
    case 10:
        if (r == 10)
            return 0x500a;
        return (unsigned short)(r | 0x5000);
    case 7:
        if (r != 0)
            return (unsigned short)(r | 0x6000);
        return 0x8000;
    case 1:
        return (unsigned short)(r | 0x1000);
    case 2:
        return (unsigned short)(r | 0x2000);
    case 3:
    case 0xb:
    case 0xc:
        return (unsigned short)((TyPtrType & 0xf000) | r);
    case 4:
        return (unsigned short)((TyUPtrType & 0xf000) | r);
    case 6:
        return (unsigned short)((r < 0x1000 ? r : 0) | 0x6000);
    case 0xe:
        return 0x7000;
    case 0xd:                                   // SIMD: by the size/variant code
        switch (r) {
        case 0: return 0xc008;
        case 1: return 0xd010;
        case 3: return 0xf010;
        default: return 0xe010;
        }
    case 0x11:
        return 0xf010;
    case 0x12:
        return 0xe010;
    default:
        ICE(0x323);
    }
}
