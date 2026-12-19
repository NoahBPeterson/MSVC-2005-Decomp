// c2.dll fpmodel.obj (F:\SP\vctools\compiler\utc\src\...\fpmodel.c): floating-point model decisions (/fp:precise,
// /fp:strict, /fp:fast) read from FUNC.pragstat: when a float value must be stored to round, which operations may
// be reassociated, whether two functions' models allow inlining. Status in fpmodel.md.
// c2.h declares FPMIsPowTwo __fastcall for its decorated name, but its own comment says the original takes c on
// the stack (entry has no register inputs, ret 4).  Shadow that one prototype so we can declare the real convention.
#define FPMIsPowTwo FPMIsPowTwoHdrProto
#include "c2.h"
#undef FPMIsPowTwo
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"fpmodel.c"

// FUNC.pragstat bits used here (il.h, next to FUNC) [I]
#define PRAG_FPSTRICT   0x00001000u     // /fp:strict: every float operation rounds to its type
#define PRAG_FP80       0x00000080u     // extended-precision doubles
#define PRAG_FPFAST     0x00010000u
#define PRAG_FP4        0x00000004u
#define FUNCF_FPSEEN    0x00000020u     // FUNC.flags: something with a different model was inlined [I]
#define FUNCF_FPMIXFLAG 0x00100000u     // FUNC.flags
#define SSRF8E_NOFPPROP 0x40            // byte at SSR_FUNC+0x8e: do not propagate/count the model [I]
#define SSRF8E(f)       (*(unsigned char*)((char*)(f)->entry + 0x8e))
#define fw(x)           (*(unsigned*)(void*)&(x))     // float bits
#define dw(x, i)        (((unsigned*)(void*)&(x))[i]) // double bits, word i

// a single: rounded unless the model keeps intermediates (c2: C2_WARN_FP_ROUND, a 3.13-class /fp:precise note)
static __forceinline unsigned char NeedToStore4(unsigned char strict)
{
    if (strict)
        warning(3, 0x2e2);
    return strict;
}

// 10b32c90 regs: t in eax (the tuple of the type: c2's call sites index a TUPLE dispatch, `add eax,0x18`, and the
// 16-bit type word is read at +0xa): does a value of type t have to be stored (rounded) to memory once computed
unsigned char __fastcall FPMNeedToStoreToRound(TUPLE* t)
{
    unsigned short ty = t->u.h.type;        // 16 bits: `movzx eax, word ptr [eax+0xa]`

    if ((ty >> 12) == 5 && (ty & 0xfff) == 4)
        return NeedToStore4((CurFunc->pragstat >> 12) & 1);
    if ((ty >> 12) == 5 && (ty & 0xfff) == 8) {
        unsigned char r = (CurFunc->pragstat >> 7) & 1;
        return r;
    }
    return 0;
}

// 10b32d00 regs: t edi: a float compare of two non-constant singles under a model that rounds: force both
// operands through memory so they compare at single precision
unsigned char __fastcall FPMNeedToStoreCmp(TUPLE* t)
{
    TUPLE* a = t->u.instr.src;
    unsigned ka = 1 << a->u.h.kind;
    TUPLE* b = a->u.h.next;
    unsigned kb = 1 << b->u.h.kind;

    if ((ka & 0x380) == 0 && (kb & 0x380) == 0
        && (a->u.h.type & 0xfff) == 4 && (b->u.h.type & 0xfff) == 4
        && (CurFunc->pragstat & PRAG_FPSTRICT) == 0) {
        unsigned char r = 0;
        if ((ka & 6) != 0 && a->u.reg.sym->kind == SK_TMP && a->u.reg.sym->def == 0) {
            a->u.leaf.lflags |= 0x40;
            TupVolatilize(t, 1);
            r = 1;
        }
        kb = 1 << b->u.h.kind;
        if ((kb & 6) != 0 && b->u.reg.sym->kind == SK_TMP && b->u.reg.sym->def == 0) {
            b->u.leaf.lflags |= 0x40;
            TupVolatilize(t, 1);
            r = 1;
        }
        return r;
    }
    return 0;
}

// 10b32dd0 regs: c ecx: is the float constant a power of two (a float or double whose mantissa is all zero)
unsigned char __fastcall FPMIsPowTwo(TUPLE* c)
{
    double d;

    switch (c->u.h.type & 0xfff) {
    case 4: {
        float f;

        _FMget(&d, c->u.fcon.value);
        f = (float)d;
        if ((fw(f) & 0x7fffff) == 0)
            return 1;
        break;
    }
    case 8:
        _FMget(&d, c->u.fcon.value);
        if ((dw(d, 0) | (dw(d, 1) & 0xfffff)) == 0)
            return 1;
        break;
    default:
        if ((c->u.fcon.value[0] | (c->u.fcon.value[1] & 0x7fffffff)) == 0)
            return 1;
        break;
    }
    return 0;
}

// 10b32eb0 regs: opcode eax: may the operation be reassociated under the current model
__declspec(noinline) unsigned char __fastcall FPMIsTupAssociative(unsigned long opcode)
{
    switch (opcode) {
    case 0x2a5:
    case 0x2a7: {
        unsigned char strict = (CurFunc->pragstat >> 12) & 1;   // add and multiply: only when not strict
        return (unsigned char)(!strict);
    }
    case 0x2aa:
    case 0x2ab:
    case 0x2ac:
    case 0x2b7:
    case 0x2b8:
        return 1;
    default:
        return 0;
    }
}

// 10b32f00 regs: a eax, b edx, site stack
__declspec(noinline) unsigned char __fastcall FPMInliningIsAllowed(FUNC* a, FUNC* b, TUPLE* site)
{
    if (!(SSRF8E(b) & SSRF8E_NOFPPROP)) {
        if (a->entry == 0 || !(SSRF8E(a) & SSRF8E_NOFPPROP))
            return FPMPrecisionsMatch(&a[0], &b[0], &site[0]);
    }
    return 1;
}

// 10b32f40 regs: to eax, from esi: the callee's model flags move into the function it was inlined into
void __fastcall FPMPropagateFlags(FUNC* to, FUNC* from)
{
    if (!(SSRF8E(from) & SSRF8E_NOFPPROP)) {
        unsigned* p = &to->pragstat;
        *p |= from->pragstat & PRAG_FPSTRICT;
        *p |= from->pragstat & PRAG_FPFAST;
        *p |= from->pragstat & PRAG_FP4;
        to->flags |= FUNCF_FPSEEN;
        *p |= from->pragstat & PRAG_FP80;
        SSRF8E(to) &= ~SSRF8E_NOFPPROP;
    }
}

// 10b32fa0 regs: a esi, b edx, site stack: do the two functions agree on the model bits
unsigned char __fastcall FPMPrecisionsMatch(FUNC* a, FUNC* b, TUPLE* site)
{
    unsigned ap = a->pragstat, bp = b->pragstat;
    if ((ap ^ bp) & PRAG_FPSTRICT)
        goto warn;
    if (((ap ^ bp) & PRAG_FPFAST)
        && ((b->flags & FUNCF_FPMIXFLAG) || (a->flags & FUNCF_FPMIXFLAG)))
        goto warn;
    if ((ap ^ bp) & PRAG_FP80)
        goto warn;
    return 1;
warn:
    if (PogoFlag == 2)
        PogoInlineWarn(b, site, "Precisions don't match");
    return 0;
}

// 10b33000 regs: t eax: does t need an fwait after it (a float result of an arithmetic op)
unsigned char __fastcall FPMShouldFWait(TUPLE* t, int* unused)
{
    switch (t->u.h.opcode) {
    case 0x291:
    case 0x2a5:
    case 0x2a6:
    case 0x2a7:
    case 0x2ad:
        return (t->u.instr.dst->u.h.type & 0xf000) == 0x5000;
    default:
        return 0;
    }
}
