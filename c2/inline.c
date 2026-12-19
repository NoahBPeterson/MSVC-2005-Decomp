// c2.dll inline.obj (F:\SP\vctools\compiler\utc\src\P2\inline.c): the inliner. First draft; per-function status in inline.md.
// Spec: docs/c2/inline.md (cost model, candidates, what the inlined IL looks like). Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4028 4142 4244 4267 4101 4305 4311 4312 4018 4146)
#define ICE_FILE C2_SRCDIR L"inline.c"

// ---- raw field access for records il.h only partly maps ---------------------------------------------------------
// il.h SSR_FUNC: the function entry. Named accessors for the fields this module reads that il.h leaves in fNN.
#define IFLD(p, T, off) (*(T*)((char*)(p) + (off)))
#define EN_IRSIZE(e)     IFLD(e, u16, 0x54)       // il.h SSR_FUNC.ltcgProgress: IL size of the function (inline budget)
#define EN_NPARAMS(e)    IFLD(e, short, 0x56)       // il.h SSR_FUNC.f56: number of formal parameters
#define EN_PARAMS(e)     IFLD(e, void*, 0x3c)     // il.h SSR_FUNC: formal-parameter descriptor (MscHasStructParam arg)
#define EN_FRAMESIZE(e)  IFLD(e, u32, 0x60)       // il.h SSR_FUNC.frameSize (callee frame limit 0x2000 / 0x1000)
#define EN_CODESIZE(e)   IFLD(e, u32, 0x68)       // il.h SSR_FUNC: compiled code size in bytes (the cost model's size)
#define EN_MASTER(e)     IFLD(e, SSR_FUNC*, 0xac) // il.h SSR_FUNC: PGO master entry
#define EN_FLAGSB0(e)    IFLD(e, u32, 0xb0)       // il.h SSR_FUNC: second flag word (0x400 pogo-merged, 0x80, 0x8000)
#define EN_CALLEES(e)    IFLD(e, u32, 0x90)       // il.h SSR_FUNC: number of call sites of this static function
#define EN_FLAG8F(e)     IFLD(e, u8, 0x8f)        // il.h SSR_FUNC: bit 1 = was inlined somewhere
// FUNC fields
#define FN_MAXLIFE(f)    IFLD(f, u8, 0xa4)        // il.h FUNC: max life times (wvm register pressure estimate)
#define FN_HASLOOP(f)    IFLD(f, u32, 0xa8)       // il.h FUNC: [I]
// CGNODE overlays (il.h CGNODE is packed; flags at 0xb3 is a dword there). Names for what InlCollectInfo writes.
#define CGN_FLAGS(n)     IFLD(n, u32, 0xb3)       // il.h CGNODE.flags: 0x400 bottom-up eligible
#define CGN_BYTE(n, o)   IFLD(n, u8, o)

enum { IC_SIZELIMIT, IC_SPEEDLIMIT, IC_FOLDCMPWT, IC_FOLDINLOOPCMPWT, IC_LOOPDENOM, IC_DENOM, IC_NEWINNERNUMER,
       IC_NEWINNERDENOM, IC_NEWOUTERNUMER, IC_NEWOUTERDENOM, IC_NEWLOOPWEIGHTING, IC_ONECALLADJ1, IC_ONECALLADJ2,
       IC_ONECALLADJ3, IC_ONECALLADJ4, IC_CRMAX, IC_FEWCALLADJ, IC_17, IC_USERINLINEADJ, IC_NOBRANCHADJ, IC_20, IC_21,
       IC_22, IC_MAXLOOPSIZE, IC_CONSTARGWT, IC_DATAADDRARGWT, IC_CODEADDRARGWT, IC_27, IC_28, IC_29, IC_30, IC_31,
       IC_RPUNKNOWNHIGH, IC_LIFETIMESUNKNOWNMAX, IC_RPNONLEAFCALLEEADJ, IC_RPINLINE2GLOBOPTADJ,
       IC_RPINLINE2GLOBOPTLOOPADJ, IC_LIFETIMESCRITICAL, IC_LIFETIMESMONSTERDENOM, IC_LIFETIMESFACTOR,
       IC_LIFETIMESFACTOR2, IC_RPCRITICAL, IC_RPMONSTERDENOM, IC_RPFACTOR, IC_RPFACTOR2 };
INLINECONSTS InlCurConsts;          // 0x10d116d8
INLINECONSTS InlNativeConsts;       // 0x10d18440
INLINECONSTS InlNativeByteConsts;   // 0x10d18388
INLINECONSTS InlWvmConsts;          // 0x10d182d0
#define IC(i) (InlCurConsts.v[i])
// user overrides (-d2 switches in the p2tab)
int InlSizeLimitUsr, InlSpeedLimitUsr, InlFoldCmpSpeedWeightUsr, InlFoldInLoopCmpSpeedWeightUsr,
    InlOneCallSizeAdj1Usr, InlOneCallSizeAdj2Usr, InlOneCallSizeAdj3Usr, InlOneCallSizeAdj4Usr, InlFewCallSizeAdjUsr,
    InlUserInlineSizeAdjUsr, InlMaxLoopSizeAllowedUsr, InlConstArgSpeedWeightUsr, InlCodeAddrArgSpeedWeightUsr,
    InlDataAddrArgSpeedWeightUsr, InlNoBranchSizeAdjUsr, InlLoopDenomUsr, InlDenomUsr, InlNewInnerLoopNumerUsr,
    InlNewInnerLoopDenomUsr, InlNewOuterLoopNumerUsr, InlNewOuterLoopDenomUsr, InlNewLoopWeightingUsr, InlCRMaxUsr,
    InlRPUnknownHighUsr, InlLifeTimesUnknownMaxUsr, InlRPNonLeafCalleeAdjUsr, InlRPInline2GloboptAdjUsr,
    InlRPInline2GloboptLoopAdjUsr, InlLifeTimesCriticalUsr, InlLifeTimesMonsterDenomUsr, InlLifeTimesFactorUsr,
    InlLifeTimesFactor2Usr, InlRPCriticalUsr, InlRPMonsterDenomUsr, InlRPFactorUsr, InlRPFactor2Usr;

// ---- inliner state (opt.h, inline.obj) ---------------------------------------------------------------------------
int  InliningVolume = 3;                // 0x10d0d300 -vol# (default 3)
int  MaxInlineeSize;                // 0x10d0d304 [I address]
u32  FuncSize;                      // size of the function being compiled (IL size)
u32  InlFuncSize;                   // running size of the caller while inlining (-1 at start)
int  InlineeNOSWITCHFIBER;
int  FromInlining;
int  InlRecursiveCycleStartDepth;   // depth at which a recursion cycle began
int  InlPGODisableParent;
int  NewSyms;

INLWARN* InlWarnFree;               // 0x10d190c8
INLWARN** InlWarnTail = 0;          // 0x10d190cc
INLWARN* InlWarnHead;               // 0x10d190d0

#define CAND_FLAGS_LOOP 0x4

// tuple accessors used throughout (il.h TUPLE views)
#define K(t)    ((t)->u.h.kind)
#define OPC(t)  ((t)->u.h.opcode)
#define NEXT(t) ((t)->u.h.next)
#define SRC(t)  ((t)->u.instr.src)
#define DST(t)  ((t)->u.instr.dst)
#define ISSL(t) ((1u << (K(t))) & TK_SYMREF_MASK)    // leaf kinds 1, 2: +0x18 is a SYM*
#define LSYM(l) ((l)->u.reg.sym)
#define ISARGOP(o) ((o) == OPARG || (o) == OPMBARG)
// the SYM a call's callee operand names: TK_CODEADDR -> the function SSR; an indirect target -> its SYM's SSR
static __forceinline SSR_FUNC* CalleeOf(TUPLE* call)
{
    TUPLE* s = SRC(call);
    if (K(s) == TK_CODEADDR)
        return (SSR_FUNC*)s->u.sym.u.ssr;
    return (SSR_FUNC*)s->u.sym.u.sym->base->ssr;
}
// "this function is compiled bottom-up and its CGNODE is usable": entry->cg, own node, flag 0x400
static __forceinline int CgBottomUp(SSR_FUNC* e)
{
    CGNODE* cg = e->cg;
    return cg && (e == cg->entry || (PogoMasterFlag == 1 && EN_MASTER(e) == cg->entry)) && (cg->flags & 0x400);
}

// il.h: a recorded compare of a parameter against a constant (InlCollectBlockCmpInfo), 0x1f bytes, packed.
// Two arms: the compare true (nA entries at pA) or false (nB entries at pB); wTrue/wFalse = block weight of the arm
// (in 1/0xfffe of the callee size) saved when the compare folds.
#pragma pack(push, 1)

#pragma pack(pop)
IL_CHK(PARAMCMP, sizeof(PARAMCMP) == 0x1f);

#define DEFSRC(l) SRC(LSYM(l)->def)      // the operand a leaf's defining instruction reads
#define OWN_CG(e, cg) ((e) == (cg)->entry || (PogoMasterFlag == 1 && EN_MASTER(e) == (cg)->entry))

#define TPREV(t) ((t)->u.ins.prev)
#define TTY(t)   IFLD(t, u16, 0x0a)
#define TFL(t)   IFLD(t, u8, 0x09)
#define TLINE(t) IFLD(t, u16, 0x14)
#define FIRSTT(f)  (((BLOCK*)(f)->fg->g.first)->first)
#define LASTEND(f) (((BLOCK*)(f)->fg->g.last)->end)
#define PUSHBODY(t) FIRSTT(IFLD(IFLD(IFLD(t, char*, 0x30), char*, 4), FUNC*, 0x34))
#define RETFORMAL(f) IFLD(IFLD(f, char*, 4), SYM*, 0x10)
static __forceinline int SymIsAutoish(SYM* s) { return s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA; }

// ---- prototypes of other modules called here ---------------------------------------------------------------------------

u8 InlRPDefault;       // 0x10d11758 default callee register pressure (opt.h)
u8 InlLifeDefault;     // 0x10d1175c default callee max life times (opt.h)

// ---- forward declarations of this module

/* ---- module code ------------------------------------------------------------------------------------------------ */

// 10b685f0
void __fastcall InlCreateWarning(unsigned int level, int number, unsigned short* text)
{
    unsigned short* p = text;
    unsigned len;
    unsigned short* copy;
    INLWARN* w;
    volatile int slot;
    slot = 0;
    while (*p++ != 0) {}
    len = (unsigned)(p - (text + 1)) + 1;                    // wcslen + 1
    copy = (unsigned short*)getmem(7, len * 2);
    wcscpy_s(copy, len, text);
    if (InlWarnFree != 0) {
        w = InlWarnFree;
        InlWarnFree = w->next;
    } else {
        w = (INLWARN*)getmem(7, sizeof(INLWARN));
    }
    w->level = level;
    w->number = number;
    w->baseLine = BaseLineNumber;
    w->line = LineNumber;
    w->text = copy;
    w->module = Module;
    w->modname = Modulename;
    w->next = 0;
    *InlWarnTail = w;
    InlWarnTail = &w->next;
}

// 10b686a0
void __fastcall InlEmitAllWarnings(void)
{
    MODULE* savedModule = Module;
    u16* savedName = Modulename;
    int savedBase = BaseLineNumber;
    int savedLine = LineNumber;
    INLWARN* w;
    for (w = InlWarnHead; w; w = w->next) {
        BaseLineNumber = *(volatile int*)&w->baseLine;
        LineNumber = *(volatile int*)&w->line;
        Module = *(MODULE* volatile*)&w->module;
        Modulename = *(u16* volatile*)&w->modname;
        warning(w->level, w->number, w->text);
    }
    BaseLineNumber = savedBase;
    Module = savedModule;
    LineNumber = savedLine;
    Modulename = savedName;
    InlWarnHead = 0;
    InlWarnTail = &InlWarnHead;
}

// 10b68750
void __fastcall InlInit(unsigned __int64 nInstrs)
{
    if (InliningVolume < 7)
        MaxInlineeSize = 0x10 << InliningVolume;
    else
        MaxInlineeSize = 1000;
    InlInitNative();
    InlInitNativeByte();
    InlInitWvm();
    if (Ltcg != 0) {
        InlInitLtcgSetting(nInstrs);
        InlCurConsts = PogoMasterFlag != 0 ? InlNativeConsts : InlNativeByteConsts;
    }
}

// 10b687c0
__declspec(noinline) void __fastcall InlSetConsts(void)
{
    if (Module->flags454 & MODFLAG2_GIL) {
        InlCurConsts = InlWvmConsts;
        return;
    }
    InlCurConsts = PogoMasterFlag != 0 ? InlNativeConsts : InlNativeByteConsts;
}

// 10b68810: copies the user overrides (switch values) into a constant set; regs: set eax
void __fastcall InlInitUsrSetting(INLINECONSTS* c)
{
#define VG(x) (x)
    c->v[IC_SIZELIMIT] = VG(InlSizeLimitUsr);
    c->v[IC_SPEEDLIMIT] = VG(InlSpeedLimitUsr);
    c->v[IC_FOLDCMPWT] = VG(InlFoldCmpSpeedWeightUsr);
    c->v[IC_FOLDINLOOPCMPWT] = VG(InlFoldInLoopCmpSpeedWeightUsr);
    c->v[IC_ONECALLADJ1] = VG(InlOneCallSizeAdj1Usr);
    c->v[IC_ONECALLADJ2] = VG(InlOneCallSizeAdj2Usr);
    c->v[IC_ONECALLADJ3] = VG(InlOneCallSizeAdj3Usr);
    c->v[IC_ONECALLADJ4] = VG(InlOneCallSizeAdj4Usr);
    c->v[IC_FEWCALLADJ] = VG(InlFewCallSizeAdjUsr);
    c->v[IC_USERINLINEADJ] = VG(InlUserInlineSizeAdjUsr);
    c->v[IC_MAXLOOPSIZE] = VG(InlMaxLoopSizeAllowedUsr);
    c->v[IC_CONSTARGWT] = VG(InlConstArgSpeedWeightUsr);
    c->v[IC_CODEADDRARGWT] = VG(InlCodeAddrArgSpeedWeightUsr);
    c->v[IC_DATAADDRARGWT] = VG(InlDataAddrArgSpeedWeightUsr);
    c->v[IC_NOBRANCHADJ] = VG(InlNoBranchSizeAdjUsr);
    c->v[IC_LOOPDENOM] = VG(InlLoopDenomUsr);
    c->v[IC_DENOM] = VG(InlDenomUsr);
    c->v[IC_NEWINNERNUMER] = VG(InlNewInnerLoopNumerUsr);
    c->v[IC_NEWINNERDENOM] = VG(InlNewInnerLoopDenomUsr);
    c->v[IC_NEWOUTERNUMER] = VG(InlNewOuterLoopNumerUsr);
    c->v[IC_NEWOUTERDENOM] = VG(InlNewOuterLoopDenomUsr);
    c->v[IC_NEWLOOPWEIGHTING] = VG(InlNewLoopWeightingUsr);
    _ReadWriteBarrier();
    c->v[IC_CRMAX] = InlCRMaxUsr;
    c->v[IC_RPUNKNOWNHIGH] = InlRPUnknownHighUsr;
    c->v[IC_LIFETIMESUNKNOWNMAX] = InlLifeTimesUnknownMaxUsr;
    c->v[IC_RPNONLEAFCALLEEADJ] = InlRPNonLeafCalleeAdjUsr;
    c->v[IC_RPINLINE2GLOBOPTADJ] = InlRPInline2GloboptAdjUsr;
    c->v[IC_RPINLINE2GLOBOPTLOOPADJ] = InlRPInline2GloboptLoopAdjUsr;
    c->v[IC_LIFETIMESCRITICAL] = InlLifeTimesCriticalUsr;
    c->v[IC_LIFETIMESMONSTERDENOM] = InlLifeTimesMonsterDenomUsr;
    c->v[IC_LIFETIMESFACTOR] = InlLifeTimesFactorUsr;
    c->v[IC_LIFETIMESFACTOR2] = InlLifeTimesFactor2Usr;
    c->v[IC_RPCRITICAL] = InlRPCriticalUsr;
    c->v[IC_RPMONSTERDENOM] = InlRPMonsterDenomUsr;
    c->v[IC_RPFACTOR] = InlRPFactorUsr;
    c->v[IC_RPFACTOR2] = InlRPFactor2Usr;
}
#undef VG

// 10b68980: adjust the /O2 byte-code limits by the LTCG program size (in IL instructions)
void __fastcall InlInitLtcgSetting(unsigned __int64 nInstrs)
{
    if (nInstrs <= 0xc350) {
        InlNativeByteConsts.v[IC_SPEEDLIMIT] += 0xf;
        InlNativeByteConsts.v[IC_FOLDCMPWT] += 10;
        return;
    }
    if (nInstrs <= 0x186a0) {
        InlNativeByteConsts.v[IC_SPEEDLIMIT] += 10;
        InlNativeByteConsts.v[IC_FOLDCMPWT] += 5;
        return;
    }
    if (nInstrs <= 0x7a120) {
        InlNativeByteConsts.v[IC_SPEEDLIMIT] += 5;
        return;
    }
    if (nInstrs <= 0x16e360) {
        InlNativeByteConsts.v[IC_SPEEDLIMIT] -= 3;
        return;
    }
    if (nInstrs <= 0x2625a0) {
        InlNativeByteConsts.v[IC_SPEEDLIMIT] -= 5;
        return;
    }
    InlNativeByteConsts.v[IC_SPEEDLIMIT] -= 10;
}

void __fastcall InlInitNative(void)
{
    INLINECONSTS* c = &InlNativeConsts;
    InlInitUsrSetting(c);
    if (c->v[0] == 0) c->v[0] = 2;
    if (c->v[1] == 0) c->v[1] = 0x14;
    if (c->v[2] == 0) c->v[2] = 5;
    if (c->v[3] == 0) c->v[3] = 0;
    if (c->v[5] == 0) c->v[5] = 7;
    if (c->v[6] == 0) c->v[6] = 1;
    if (c->v[7] == 0) c->v[7] = 2;
    if (c->v[8] == 0) c->v[8] = 2;
    if (c->v[9] == 0) c->v[9] = 3;
    if (c->v[10] == 0) c->v[10] = 0;
    if (c->v[11] == 0) c->v[11] = 0xf;
    if (c->v[12] == 0) c->v[12] = 0;
    if (c->v[13] == 0) c->v[13] = 0;
    if (c->v[14] == 0) c->v[14] = 0xf;
    if (c->v[15] == 0) c->v[15] = 10;
    if (c->v[16] == 0) c->v[16] = 5;
    if (c->v[17] == 0) c->v[17] = -1;
    if (c->v[18] == 0) c->v[18] = 2;
    if (c->v[19] == 0) c->v[19] = 3;
    if (c->v[22] == 0) c->v[22] = 1;
    if (c->v[23] == 0) c->v[23] = 0xf;
    if (c->v[24] == 0) c->v[24] = 0;
    if (c->v[25] == 0) c->v[25] = 0;
    if (c->v[26] == 0) c->v[26] = 0;
    if (c->v[27] == 0) c->v[27] = 2;
    if (c->v[28] == 0) c->v[28] = 3;
    if (c->v[29] == 0) c->v[29] = 3;
    if (c->v[30] == 0) c->v[30] = 6;
    if (c->v[31] == 0) c->v[31] = 4;
    if (c->v[4] == 0) c->v[4] = 3;
    if (c->v[20] == 0) c->v[20] = 1;
    if (c->v[21] == 0) c->v[21] = 1;
}

void __fastcall InlInitNativeByte(void)
{
    INLINECONSTS* c = &InlNativeByteConsts;
    InlInitUsrSetting(c);
    if (c->v[0] == 0) c->v[0] = 9;
    if (c->v[1] == 0) c->v[1] = 0x4a;
    if (c->v[2] == 0) c->v[2] = 0x1e;
    if (c->v[3] == 0) c->v[3] = 0;
    if (c->v[11] == 0) c->v[11] = 0x2d;
    if (c->v[12] == 0) c->v[12] = 0;
    if (c->v[13] == 0) c->v[13] = 0;
    if (c->v[14] == 0) c->v[14] = 0x2d;
    if (c->v[16] == 0) c->v[16] = 0;
    if (c->v[17] == 0) c->v[17] = -4;
    if (c->v[18] == 0) c->v[18] = 7;
    if (c->v[19] == 0) c->v[19] = 10;
    if (c->v[20] == 0) c->v[20] = 2;
    if (c->v[21] == 0) c->v[21] = 5;
    if (c->v[23] == 0) c->v[23] = 0x1e;
    if (c->v[24] == 0) c->v[24] = 0;
    if (c->v[25] == 0) c->v[25] = 0;
    if (c->v[26] == 0) c->v[26] = 0;
    if (c->v[30] == 0) c->v[30] = 0x1e;
    if (c->v[31] == 0) c->v[31] = 0xf;
    if (c->v[4] == 0) c->v[4] = 3;
    if (c->v[5] == 0) c->v[5] = 7;
    if (c->v[6] == 0) c->v[6] = 1;
    if (c->v[7] == 0) c->v[7] = 2;
    if (c->v[8] == 0) c->v[8] = 2;
    if (c->v[9] == 0) c->v[9] = 3;
    if (c->v[10] == 0) c->v[10] = 0;
    if (c->v[15] == 0) c->v[15] = 10;
    if (c->v[16] == 0) c->v[16] = 5;
    if (c->v[22] == 0) c->v[22] = 1;
    if (c->v[27] == 0) c->v[27] = 2;
    if (c->v[28] == 0) c->v[28] = 3;
    if (c->v[29] == 0) c->v[29] = 3;
}

void __fastcall InlInitWvm(void)
{
    INLINECONSTS* c = &InlWvmConsts;
    InlInitUsrSetting(c);
    if (c->v[0] == 0) c->v[0] = 2;
    if (c->v[1] == 0) c->v[1] = 0x15;
    if (c->v[2] == 0) c->v[2] = 8;
    if (c->v[3] == 0) c->v[3] = 0;
    if (c->v[5] == 0) c->v[5] = 7;
    if (c->v[6] == 0) c->v[6] = 1;
    if (c->v[7] == 0) c->v[7] = 2;
    if (c->v[8] == 0) c->v[8] = 2;
    if (c->v[9] == 0) c->v[9] = 3;
    if (c->v[10] == 0) c->v[10] = 0;
    if (c->v[11] == 0) c->v[11] = 0xf;
    if (c->v[12] == 0) c->v[12] = 0;
    if (c->v[13] == 0) c->v[13] = 0;
    if (c->v[14] == 0) c->v[14] = 0xf;
    if (c->v[15] == 0) c->v[15] = 10;
    if (c->v[16] == 0) c->v[16] = 0;
    if (c->v[17] == 0) c->v[17] = -1;
    if (c->v[18] == 0) c->v[18] = 2;
    if (c->v[19] == 0) c->v[19] = 3;
    if (c->v[22] == 0) c->v[22] = 2;
    if (c->v[23] == 0) c->v[23] = 0xf;
    if (c->v[24] == 0) c->v[24] = 0;
    if (c->v[25] == 0) c->v[25] = 2;
    if (c->v[26] == 0) c->v[26] = 0;
    if (c->v[27] == 0) c->v[27] = 2;
    if (c->v[28] == 0) c->v[28] = 3;
    if (c->v[29] == 0) c->v[29] = 3;
    if (c->v[30] == 0) c->v[30] = 6;
    if (c->v[31] == 0) c->v[31] = 4;
    if (c->v[4] == 0) c->v[4] = 5;
    if (c->v[20] == 0) c->v[20] = 1;
    if (c->v[21] == 0) c->v[21] = 1;
    if (c->v[32] == 0) c->v[32] = 0x10;
    if (c->v[33] == 0) c->v[33] = 0x40;
    if (c->v[34] == 0) c->v[34] = 3;
    if (c->v[35] == 0) c->v[35] = 8;
    if (c->v[36] == 0) c->v[36] = 0xf;
    if (c->v[37] == 0) c->v[37] = 0x30;
    if (c->v[38] == 0) c->v[38] = 4;
    if (c->v[39] == 0) c->v[39] = 1;
    if (c->v[40] == 0) c->v[40] = 1;
    if (c->v[41] == 0) c->v[41] = 0xc;
    if (c->v[42] == 0) c->v[42] = 2;
    if (c->v[43] == 0) c->v[43] = 1;
    if (c->v[44] == 0) c->v[44] = 3;
}

// 10b69110
void __fastcall Inline(FUNC* f)
{
    int nodes;
    int budget;
    SYMPOOL* pool;
    SYM* s;
    TUPLE* t;
    TUPLE* end;

    if (MSILLowered != 0)
        return;
    if (MainMod.inlineLevel == 0) {
        // inlining off: just drop the OPINLINE pragma marker
        end = ((BLOCK*)f->fg->g.last)->end;
        for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = t->u.h.next) {
            if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == OPINLINE) {
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
                break;
            }
        }
        NewSyms = 0;
        return;
    }
    freemem(7);
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind != SK_FREE)
                s->assignVars = 0;
        }
    }
    FuncSize = EN_IRSIZE(f->entry);
    budget = 2 * (int)FuncSize;
    InlFuncSize = 0xffffffff;
    budget = (budget > 1000) ? ((budget < 35000) ? budget : 35000) : 1000;
    end = NEXT(((BLOCK*)f->fg->g.last)->end);
    for (t = FIRSTT(f); t != end; t = NEXT(t))
        ;
    InlineeNOSWITCHFIBER = (f->entry->attr >> 0x14) & 1;
    FromInlining = 1;
    InlRecursiveCycleStartDepth = 0;
    InlPGODisableParent = 0;
    InlWarnFree = 0;
    InlWarnHead = 0;
    InlWarnTail = &InlWarnHead;
    nodes = DoInline(f, 1, budget, 0, 100000000);
    if (InlPGODisableParent != 0) {
        char* name;
        PogoRemoveProbes(f);
        name = und_name_aux((SSR*)f->entry, 0, 1);
        MultiByteToWideChar(0xfde9, 0, name, -1, Tmp_wbufname, 0x1020);
        InlCreateWarning(1, 0x3b7, Tmp_wbufname);
        PogoPrint("ERR:\t%s has been edited; Pogo disabled\n", und_name_aux((SSR*)f->entry, 0, 1));
        InlPGODisableParent = 0;
    }
    if (PogoFlag == 2 && (FPogoNtoskrnl != 0 || FPogoKmode != 0))
        EN_FRAMESIZE(f->entry) = 0;
    InlEmitAllWarnings();
    FromInlining = 0;
    freememInl(7);
    BaseLineNumber = f->baseLine;
    if (nodes > 0 || Globopt_flag != 0) {
        for (pool = BESymTab->poolHead; pool; pool = pool->next) {
            for (s = pool->slot; s < pool->bump; s++) {
                if (s->kind != SK_FREE)
                    s->fl5 &= ~2;
            }
        }
    }
    LineOffset = 0;
    NewSyms = 0;
}

// 10b693a0: index of the highest set bit (0 for 0)
int __fastcall PosOfHighBit(unsigned __int64 x)
{
    int n = -1;
    do {
        x >>= 1;
        n++;
    } while (x != 0);
    return n;
}

// 10b693d0: a*b/1e8 on 64-bit weights without overflow (shifts both down when the product would not fit); -1 = overflow.
// The third argument is the constant 1e8 every caller passes (LTCG folded it).
__declspec(noinline) int __fastcall PosOfHighBit(unsigned __int64 x);
unsigned __int64 __fastcall ApproxMulDiv(unsigned __int64 b, unsigned __int64 a, unsigned __int64 scale)
{
    unsigned __int64 x, y, r;
    unsigned hx, hy;
    unsigned sh;
    if (a == 0 || b == 0)
        return 0;
    if (a < b) { x = b; y = a; } else { x = a; y = b; }
    hx = PosOfHighBit(x);
    hy = PosOfHighBit(y);
    if (hx + hy > 0x3e) {
        sh = (hx + hy - 0x3d) >> 1;
        if (sh <= hy) {
            int k;
            r = (x >> sh) * (y >> sh);
            k = sh * 2;
            if (sh == 0)
                return r / 100000000;
            for (;;) {
                if (r & 0x8000000000000000ull)
                    break;
                r <<= 1;
                if (--k == 0)
                    return r / 100000000;
            }
        }
    }
    else
        return (x * y) / 100000000;
    return 0xffffffffffffffffull;
}

// 10b694e0: inline into f at depth `depth`. Collects f's candidate calls (GetInlineCandidates), scales each one's weight
// against the caller's, runs ConsiderCandidate on it, and queues/merges its warnings. Returns the budget consumed.
int __fastcall DoInline(FUNC* f, int depth, int budget, int flags, unsigned __int64 weight)
{
    int hasFg = 0, recStarted = 0, count, inheld, start = budget;
    unsigned char life = 0;
    unsigned wasMarked;
    CAND *list, *c;
    INLWARN** savedTail;
    INLWARN* savedHead;
    if (Globopt_flag != 0 && PogoFlag != 1) {
        FgBuildFlowGraphMinimal(f);
        FgNumberBlocksHelper(f->fg, f->entry, 1);
        FgNumberArcs(f);
        FgFindDominatorsGraph(f->fg);
        LgBuildLoopGraphMinimal(f, 0);
        FgNumberBlocksHelper(f->fg, f->entry, 1);
        FgWeightFlowGraph(f);
        hasFg = 1;
    }
    wasMarked = IFLD(f->entry, u32, 0x50) & 0x10;
    IFLD(f->entry, u32, 0x50) |= 0x10;
    if (wasMarked && InlRecursiveCycleStartDepth == 0) {
        recStarted = 1;
        InlRecursiveCycleStartDepth = depth;
    }
    inheld = ((flags & 1) || (IFLD(f->entry, u32, 0x20) & 0x1000)) ? 1 : 0;
    list = GetInlineCandidates(f, &count, inheld, hasFg);
    savedTail = InlWarnTail;
    savedHead = InlWarnHead;
    if (IFLD(Module, u8, 0x454) & 0x80) {
        if (list) {
            WvmComputeRegisterPressure(f, InlCollectCallRegPres);
            for (c = list; c; c = c->next)
                c->regPres = IFLD(c->call, u8, 0x1c);
        }
        life = WvmComputeMaxLifeTimes(f);
        FN_MAXLIFE(f) = life;
        savedTail = InlWarnTail;
        savedHead = InlWarnHead;
    }
    for (c = list; c; c = c->next) {
        SSR_FUNC* callee = CalleeOf(c->call);
        INLWARN** tailNow;
        InlWarnHead = 0;
        InlWarnTail = &InlWarnHead;
        if (TLINE(c->call) != 0) {
            LineOffset = TLINE(c->call);
            LineNumber = f->baseLine + LineOffset;
        }
        if (hasFg && (weight >> 32 != 0 || (unsigned)weight > 100000000 || (IFLD(callee, u32, 0x50) & 0x10))) {
            unsigned __int64 w = ((unsigned __int64)c->whi << 32) | c->wlo;
            unsigned __int64 r = ApproxMulDiv(w, weight, 100000000);
            c->wlo = (unsigned)r;
            c->whi = (unsigned)(r >> 32);
            if ((IFLD(callee, u32, 0x50) & 0x10) && r >= w)
                if (r > w || 1) {
                    // a recursive call never weighs more than half of what it had
                    c->wlo = (unsigned)(w >> 1);
                    c->whi = (unsigned)(w >> 33);
                }
        }
        if (ConsiderCandidate(c, f, depth, c->depth & 0xff, &budget, &life, flags, count, (__int64)c->wlo | ((__int64)c->whi << 32)) == 0) {
            // not inlined: drop the warnings queued meanwhile and report why
            while (InlWarnHead) {
                INLWARN* w = InlWarnHead;
                InlWarnHead = w->next;
                w->next = InlWarnFree;
                InlWarnFree = w;
            }
            InlWarnHead = savedHead;
            InlWarnTail = savedTail;
            WarnForFailedInline(callee, c->call);
        } else {
            INLWARN* newHead;
            IFLD(callee, u8, 0x8f) |= 2;
            newHead = InlWarnHead;
            tailNow = InlWarnTail;
            InlWarnHead = savedHead;
            if (newHead) {
                *savedTail = newHead;
                savedTail = tailNow;
            }
            InlWarnTail = savedTail;
            if ((IFLD(callee, u32, 0x50) & 0x2080) == 0) {
                SSR* nm = (SSR*)callee;
                const char* name;
                if (IFLD(callee, u32, 0x37) & 0x400)
                    nm = get_nonimport((SSR*)callee);
                name = und_name_aux(nm, 1, 1);
                MultiByteToWideChar(0xfde9, 0, name, -1, Tmp_wbufname, 0x1020);
                InlCreateWarning(6, 0x2c7, Tmp_wbufname);
            }
        }
        count--;
        savedTail = InlWarnTail;
        savedHead = InlWarnHead;
    }
    InlWarnTail = savedTail;
    InlWarnHead = savedHead;
    if (!wasMarked) {
        IFLD(f->entry, u32, 0x50) &= ~0x10u;
        return start - budget;
    }
    if (recStarted)
        InlRecursiveCycleStartDepth = 0;
    return start - budget;
}

// 10b69820 (regs: e esi)
int __fastcall ValidateInlineeSwitches(MODULE* m, SSR_FUNC* e)
{
    if (m != e->module) {
        u32 eflags = e->module->flags44c;
        u32 mflags = m->flags44c;
        u32 diff = mflags ^ eflags;
        if ((diff & MODFLAG_QIFIST) != 0)
            return 0;
        if ((e->flags50 & 0x300) != 0 && ((mflags ^ eflags) & MODFLAG_EHS) != 0)
            return 0;    }
    return 1;
}

// 10b69a80
__declspec(noinline) SSR_FUNC* __fastcall GetCandidateEntry(TUPLE* call)
{
    return CalleeOf(call);
}

// 10b69aa0 (regs: e eax)
void __fastcall WarnForFailedInline(SSR_FUNC* e, TUPLE* call)
{
    int force;
    u32 fl;
    char* name;
    if (PogoFlag == 2 && call->u.ins.x20.pogo != 0 && (IFLD(call->u.ins.x20.pogo, u8, 0x4a) & 2) != 0)
        call->u.ins.x20.pogo = 0;
    fl = e->flags50;
    force = (fl & 0x2040) == 0x2040;
    if (PogoMasterFlag == 1)
        force = 0;
    else if (!force && (s8)fl >= 0)
        return;
    if (e->attr & 0x400)
        e = (SSR_FUNC*)get_nonimport((SSR*)e);
    name = und_name_aux((SSR*)e, 1, 1);
    MultiByteToWideChar(0xfde9, 0, name, -1, Tmp_wbufname, 0x1020);
    InlCreateWarning(!force * 2 + 4, force * 4 + 0x2c6, Tmp_wbufname);
}

// 10b69b50 (regs: e eax)
int __fastcall InlMightInlineEntry(SSR_FUNC* e, FUNC* f)
{
    u32 fl = e->flags;
    u32 f50;
    if ((fl & 0x400) == 0 && ((f50 = e->flags50) & 0x80000) == 0 && (fl & 0x1000) == 0 && (f50 & 0x200) == 0 &&
        (fl & 0x40) == 0 && (fl & 0x100) == 0 && (f50 & 0x40) != 0 &&
        ((Module->flags454 & MODFLAG2_GIL) == 0 || WvmCanInlineEntry((SSR*)e, f ? (SSR*)Function->entry : 0) != 0))
        return 1;
    return 0;
}

// 10b69bd0
int __fastcall InlCallTupleIsCandidate(TUPLE* call, FUNC* f, int a3, int a4, int a5)
{
    SSR_FUNC* e = CalleeOf(call);
    CGNODE* cg;
    u32 fl;
    if (Wvm_flag != 0 && is_entrypoint_helper((SSR*)e, 0) != 0)
        return 0;
    if ((call->u.call.f30 & 1) != 0)
        return 0;
    if (BottomOpt == 0 || (cg = e->cg) == 0 ||
        (e != cg->entry && (PogoMasterFlag != 1 || EN_MASTER(e) != cg->entry)) ||
        (cg->flags & 0x400) == 0 || WpaBUPass != 0) {
        if (InlCallTupleIsPtInlCandidate(call, f, (SSR_FUNC*)e, a5) == 0)
            return 0;
    }
    if (PogoFlag == 1 && (EN_FLAGSB0(e) & 0x400) != 0)
        e = EN_MASTER(e);
    if (((e->flags50 & 0x10) == 0 || (a4 & 0xf00) != 0) && InlMightInlineEntry(e, f) != 0 &&
        (a3 == 0 || (e->flags50 & 0x100) == 0)) {
        fl = e->flags50;
        if ((fl & 0x2000) == 0 && (fl & 0x200) != 0 && Globopt_flag != 0 && FWvmSafe == 0) {
            if (PogoFlag == 2)
                PogoInlineWarn(f, call, "EH/Global opts conflict");
        } else if ((PogoFlag == 2 && (call->u.ins.x20.pogo == 0 || (IFLD(call->u.ins.x20.pogo, u8, 0x4a) & 4) == 0)) ||
                   ((Speed != 0 || (int)EN_IRSIZE(e) < MaxInlineeSize || (fl & 0x2000) != 0 ||
                     (Globopt_flag != 0 && e->cg != 0 && ((fl & 2) != 0 || NoCodeGenPass != 0) && (fl & 0x10) == 0)) &&
                    (Globopt_flag != 0 || (fl & 0x2080) != 0)))
            return 1;
    }
    return 0;
}

// 10b69d60
int __fastcall InlCallTupleIsPtInlCandidate(TUPLE* call, FUNC* f, SSR_FUNC* e, int a4)
{
    int nformals;
    if (DST(call) != 0) {
        unsigned ty = p2type(e->attr & 0x1f, IFLD(e, u32, 0x3c)) & 0xffff;
        unsigned short cty;
        if (MscHasStructParam(EN_PARAMS(e), e->flags & 0x1c, ty) != 0)
            ty = 0x3004;
        cty = call->u.h.type;
        if (TyCompatible((TY)cty, (TY)ty) == 0 &&
            (((1 << (cty >> 12)) & 0x1e) == 0 || ((1 << (ty >> 12)) & 0x1e) == 0)) {
            if ((cty & 0xf000) != 0x5000)
                return 0;
            if ((ty & 0xf000) != 0x5000)
                return 0;
        }
    }
    if (PogoFlag != 0) {
        if (PogoFlag == 1 && (EN_FLAGSB0(e) & 0x400) != 0)
            e = EN_MASTER(e);
        if (PogoAlwaysInline(e) == 0) {
            if (a4 == 0 && PogoFlag == 1)
                return 0;
            if ((EN_FLAGSB0(e) & 0x80) != 0)
                return 0;
        }
    }
    if (UsesMBArg(call) == 0) {
        void* params = EN_PARAMS(e);
        unsigned ty = p2type(e->attr & 0x1f, IFLD(e, u32, 0x3c));
        int n = EN_NPARAMS(e);
        if (MscHasStructParam(params, e->flags & 0x1c, ty) != 0)
            n++;
        if (MscNumActualParameters(call) == n)
            return InlBadSegmentCrossing(e, f) == 0;
    }
    return 0;
}

// 10b69e90 (regs: cand edi)
int __fastcall ShouldInlineCallTuple(CAND* cand, FUNC* f, int depth, int maxDepth, int budget, unsigned char life,
                                     __int64 weight)
{
    SSR_FUNC* e = CalleeOf(cand->call);
    CGNODE* cg;
    int forceInl;
    cg = e->cg;
    if (Globopt_flag == 0 || cg == 0 || ((e->flags50 & 2) == 0 && NoCodeGenPass == 0) || (e->flags50 & 0x10) != 0)
        cg = 0;
    if (PogoFlag != 0) {
        int skipCost, hot = 0;
        if (PogoFlag == 1)
            return 1;
        if (PogoAllowInline(f, cand->call, &skipCost, &hot) == 0)
            return 0;
        cand->flags = (((hot << 4) | cand->flags) ^ cand->flags) & 0x10 ^ cand->flags;
        if (skipCost == 0) {
            if (cg == 0)
                return 1;
            if (InlBadCandidate(cg, cand->call, (cand->flags >> 2) & 1, f) == 0)
                return 1;
            PogoPrint("INL:\t!!! InlBadCandidate said not to inline %s into %s", ((SSR*)e)->name, ((SSR*)f->entry)->name);
            return 0;
        }
    } else {
        if (PogoMasterFlag == 2 && PogoAlwaysInline(e) != 0)
            return 1;
    }
    forceInl = e->flags50 & 0x2000;
    if (InlRecursiveCycleStartDepth != 0 &&
        (depth - InlRecursiveCycleStartDepth > 0x10 || maxDepth < depth - InlRecursiveCycleStartDepth))
        return 0;
    if (forceInl == 0 && maxDepth != 0xff && maxDepth < depth)
        return 0;
    if (forceInl == 0) {
        if (cg == 0) {
            if ((int)FuncSize > 35000)
                return 0;
            if (budget < (int)EN_IRSIZE(e) && EN_IRSIZE(e) > 0x28)
                return 0;
            if ((e->attr & 0x400) != 0 && InlCanInlineDllImport((SSR_FUNC*)e, 1) == 0)
                return 0;
        } else if (InlCallGraphDecision(cg, cand, f, life) == 0)
            return 0;
    }
    return 1;
}

// 10b69860
int __fastcall ConsiderCandidate(CAND* cand, FUNC* f, int depth, int maxDepth, int* budget, unsigned char* life,
                                 int flags, int nRemain, __int64 weight)
{
    SSR_FUNC* e;
    FUNC* inlinee;
    TUPLE* entryTup;
    TUPLE* insertPt;
    int placeFlag;
    int pflags;
    int ok = 0;

    if (cand->call->u.ins.line != 0) {
        LineOffset = cand->call->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    e = CalleeOf(cand->call);
    if (ValidateInlineeSwitches(Module, e) &&
        ShouldInlineCallTuple(cand, f, depth, maxDepth, *budget, *life, weight) != 0) {
        ok = 1;
    } else {
        // not inlined now: leave it for the bottom-up pass when the callee is compiled first
        if (BottomOpt == 0 || !CgBottomUp(e))
            return 0;
        cand->flags |= 0x10;
        ok = 1;
    }
    insertPt = GetCandidateInsertionPoint(cand->call, f, &placeFlag);
    if (insertPt == 0)
        return 0;
    inlinee = GetInlinee(cand, f, budget, depth, nRemain, flags, placeFlag);
    if (inlinee != 0) {
        for (entryTup = ((BLOCK*)inlinee->fg->g.first)->first->u.h.next; entryTup && K(entryTup) != TK_ENTRY;
             entryTup = NEXT(entryTup))
            ;
        pflags = InlSetParentFlags(0, (e->flags >> 12) & 1, (f->flags >> 2) & 1, (cand->flags >> 2) & 1, cand->flags & 1,
                                   (cand->flags >> 3) & 1);
        if (ShouldInlineInlinee(inlinee, f, entryTup, cand->call, budget, flags, pflags) != 0 &&
            InlineInlinee(inlinee, f, entryTup, insertPt, cand->call, placeFlag, pflags) != 0) {
            if (Module->flags454 & MODFLAG2_GIL) {
                int sum = FN_MAXLIFE(inlinee) + *life;
                if (sum == -1)
                    sum = -1;
                *life = (u8)sum;
            }
            return 1;
        }
        RemoveBESyms(inlinee, depth);
    }
    return 0;
}

// 10b6a040 (cost model: docs/c2/inline.md rule 3)
int __fastcall InlCallGraphDecision(CGNODE* cg, CAND* cand, FUNC* f, unsigned char life)
{
    SSR_FUNC* e = cg->entry;
    int size, bloat, d, d2, v, nCalls;
    unsigned lifeX;
    INLSAVINGS* sav;
    int speedPath;
    unsigned __int64 w;

    if ((e->flags50 & 0x2000) == 0) {
        void* edge;
        if (EN_FRAMESIZE(e) > 0x2000)
            return 0;
        for (edge = f->entry->cg->callees; edge; edge = IFLD(edge, void*, 0)) {
            if (IFLD(edge, u8, 0xc) & 1) {
                if (EN_FRAMESIZE(e) > 0x1000)
                    return 0;
                break;
            }
        }
    }
    if (NoCodeGenPass == 0 && (Module->flags454 & MODFLAG2_GIL) == 0 && PogoFlag == 0)
        size = EN_CODESIZE(e);
    else
        size = cg->inlSize;
    if (IC(IC_SIZELIMIT) < size && (unsigned)(cg->inlSize + InlFuncSize) > 9000)
        bloat = (unsigned)((size / 2) * (cg->inlSize + InlFuncSize)) / 9000;
    else
        bloat = 0;
    sav = InlBenefit(cg, cand->call, f, 0);
    nCalls = EN_CALLEES(e);
    if ((unsigned)size < (unsigned)sav->b0)
        sav->b0 = size;
    d = ((size - sav->argCost) - sav->b0) + bloat;
    if (Module->flags454 & MODFLAG2_GIL) {
        u8 maxLife = InlGetCalleeMaxLifeTimes(cand->call);
        u8 pres = cand->regPres;
        u8 calleePres = InlGetCalleeRegPres(cand->call);
        u8 adj = (u8)IC(IC_RPINLINE2GLOBOPTADJ);
        u8 merged, rp;
        int a, b;
        if (IC(IC_NEWLOOPWEIGHTING) == 0 && (cand->whi != 0 || cand->wlo > 100000000))
            adj = (u8)IC(IC_RPINLINE2GLOBOPTLOOPADJ);
        pres = pres + (u8)((adj * pres) / 100) + calleePres;
        if (cg->callees != 0)
            pres = pres + (u8)IC(IC_RPNONLEAFCALLEEADJ);
        merged = InlMergeActualFormalPres(cand->call);
        rp = pres;
        if (merged <= pres)
            rp = InlMergeActualFormalPres(cand->call);
        lifeX = (u8)(maxLife + life);
        if ((int)lifeX < IC(IC_LIFETIMESCRITICAL))
            a = ((int)lifeX * IC(IC_LIFETIMESFACTOR)) / (IC(IC_LIFETIMESCRITICAL) - (int)lifeX);
        else
            a = ((int)lifeX * IC(IC_LIFETIMESFACTOR2)) / IC(IC_LIFETIMESMONSTERDENOM);
        lifeX = (u8)(pres - rp);
        if ((int)lifeX < IC(IC_RPCRITICAL))
            b = ((int)lifeX * IC(IC_RPFACTOR)) / (IC(IC_RPCRITICAL) - (int)lifeX);
        else
            b = ((int)lifeX * IC(IC_RPFACTOR2)) / IC(IC_RPMONSTERDENOM);
        d += a + b;
    }
    if (cg->flags & 0x80)
        d -= IC(IC_NOBRANCHADJ);
    speedPath = (Speed != 0 && (cand->flags & 2) == 0);
    if (((Wvm_flag != 0 && f->loops != 0 && (f->flags & 0x300000) == 0 && ((e->flags50 >> 10) & 1) != 0)) || !speedPath) {
        unsigned scale = cg->fae == 0 ? 1 : cg->fae;
        if (e->flags50 & 0x10)
            return 0;
        d -= sav->nPure * scale * IC(31);
        if ((s8)e->flags50 < 0)
            d -= IC(IC_USERINLINEADJ);
        if (cand->flags & 2)
            d -= IC(IC_17);
        if ((e->flags & 0x2000) == 0 && (e->flags & 0x20) != 0 && (Ltcg == 0 || OptRef != 0)) {
            if (nCalls == 1) {
                d -= IC(IC_ONECALLADJ1);
                if ((cand->whi != 0 || cand->wlo >= 25000000) && (d -= IC(IC_ONECALLADJ2), cand->whi != 0 || cand->wlo >= 50000000) &&
                    (d -= IC(IC_ONECALLADJ3), cand->whi != 0 || cand->wlo >= 100000000))
                    d -= IC(IC_ONECALLADJ4);
            } else if (nCalls < IC(IC_CRMAX) && nCalls > 1)
                d -= (IC(IC_FEWCALLADJ) + d) / nCalls;
        }
        return d < IC(IC_SIZELIMIT);
    }
    if (d > 0x1c2)
        return 0;
    {
        unsigned scale = cg->fae == 0 ? 1 : cg->fae;
        d2 = (d - (sav->nConst * IC(IC_CONSTARGWT) + sav->nDataAddr * IC(IC_DATAADDRARGWT) +
                   sav->nCodeAddr * IC(IC_CODEADDRARGWT) + sav->b3 * IC(IC_FOLDINLOOPCMPWT) + sav->ncmp * IC(IC_FOLDCMPWT))) -
             sav->nPure * scale * IC(30);
        d = d2;
        if (d2 >= 0 && (e->flags & 0x2000) == 0 && (e->flags & 0x20) != 0 && (Ltcg == 0 || OptRef != 0)) {
            if (nCalls == 1)
                d = d2 / 3;
            else if (nCalls != 0)
                d = d2 - d2 / (nCalls * 2);
        }
        if (d < IC(IC_SIZELIMIT) + 5)
            goto veto;
        if (e->flags & 0x80)
            return 0;
        if (cg->inlLoop == 0)
            size = 0;
        else
            size = ((unsigned)(cg->inlLoop * size) / 0xfe) & 0xff;
        d2 += size / IC(IC_22);
        w = ((unsigned __int64)cand->whi << 32) | cand->wlo;
        if (w == 0)
            return 0;
        if (IC(IC_NEWLOOPWEIGHTING) == 0) {
        small_w:
            {
                unsigned __int64 q = ((__int64)d2 * 100000000) / w;
                unsigned den = (cand->whi == 0 && cand->wlo < 100000001) ? IC(IC_DENOM) : IC(IC_LOOPDENOM);
                v = (unsigned)((unsigned)q + (den - 1) * d2) / den;
            }
        } else if (cand->whi < 3 && (cand->whi < 2 || cand->wlo < 0x540be401) &&
                   (cand->whi == 0 || (cand->whi < 2 && cand->wlo < 0x2a05f200))) {
            if (cand->whi == 0 && cand->wlo < 500000000)
                goto small_w;
            v = (IC(IC_NEWOUTERNUMER) * d2) / IC(IC_NEWOUTERDENOM);
        } else
            v = (IC(IC_NEWINNERNUMER) * d2) / IC(IC_NEWINNERDENOM);
        if (IC(IC_SPEEDLIMIT) <= v)
            return 0;
    }
veto:
    return InlBadCandidate(cg, cand->call, (cand->flags >> 2) & 1, f) == 0;
}

// 10b6a5d0: registers the actual arguments need that the formals already have (wvm register pressure)
unsigned char __fastcall InlMergeActualFormalPres(TUPLE* call)
{
    TUPLE* l;
    SSR_FUNC* e = CalleeOf(call);
    unsigned char n = 0;
    int i = 1;
    for (l = NEXT(SRC(call)); l; l = NEXT(l)) {
        TUPLE* d;
        if (ISSL(l) && (d = LSYM(l)->def) != 0 && ISARGOP(OPC(d))) {
            if (i < 9 && ((1 << (i - 1)) & e->cg->fb2) != 0) {
                u8 k = K(SRC(d));
                if (((1 << k) & 0x380) != 0 || k == 3 || WvmTupIsRPCandidate(SRC(d), 0) != 0)
                    n++;
            }
            i++;
        }
    }
    return n;
}

// 10b6a690 (regs: call eax, cg esi)
int __fastcall InlBadCandidate(CGNODE* cg, TUPLE* call, int inLoop, FUNC* f)
{
    if (DST(call) == 0 && ((cg->flags & 0x40) != 0 || cg->callees != 0) && TupQueryCallSideEffect(call) == 0)
        return 1;
    if (inLoop != 0 && (cg->flags & 0x80) == 0 && TupQueryCallSideEffect(call) == 0 && InlInvariantArgs(call) != 0)
        return 1;
    return 0;
}

// 10b6a6f0: a callee in a different PAGE* code section than the caller must not be inlined
int __fastcall InlBadSegmentCrossing(SSR_FUNC* e, FUNC* f)
{
    char callerName[0x101e];
    char calleeName[0x101e];
    SSR* callerSeg;
    SSR* calleeSeg;
    char *p, *q;
    if ((e->flags50 & 0x2080) != 0)
        return 0;
    callerSeg = Function->entry->seg;
    calleeSeg = e->seg;
    if ((Function->entry->flags & 0x20) != 0 && IFLD(callerSeg, u8, 0x4c) == 7)
        callerSeg = IFLD(callerSeg, SSR*, 0x57);
    if ((e->flags & 0x20) != 0 && IFLD(calleeSeg, u8, 0x4c) == 7)
        calleeSeg = IFLD(calleeSeg, SSR*, 0x57);
    if (strncmp(callerSeg->name, "PAGE", 4) != 0)
        return 0;
    strcpy_s(callerName, 0x101e, callerSeg->name);
    strcpy_s(calleeName, 0x101e, calleeSeg->name);
    p = strchr(callerName, '$');
    q = strchr(calleeName, '$');
    if (p) *p = 0;
    if (q) *q = 0;
    return strcmp(callerName, calleeName) != 0;
}

// 10b6a860: do all the call's arguments hold the same value on every iteration of the enclosing loop?
// docs/c2/inline.md rule 8a. cg+0x3c / cg+0x40 are per-parameter bit vectors of the callee's call-graph node.
#define CG_PARAMSET_A(cg) IFLD(cg, SBV*, 0x3c)   // il.h CGNODE.f24: parameters whose pointee the callee [I reads/writes]
#define CG_PARAMSET_B(cg) IFLD(cg, SBV*, 0x40)
int __fastcall InlInvariantArgs(TUPLE* call)
{
    TUPLE* l = SRC(call);
    TUPLE *a, *d, *d2, *t, *s;
    SSR_FUNC* e;
    CGNODE* cg;
    SYM* args[5];
    int nv = 0, idx = 0, i, depth;
    int escapes = 0;
    BLOCK *b, *bend;
    LOOP* loop;

    if (K(l) == TK_CODEADDR)
        e = (SSR_FUNC*)l->u.sym.u.ssr;
    else if (((1 << (K(l) & 0x1f)) & 0x1e) == 0 || (e = (SSR_FUNC*)l->u.sym.u.sym->base->ssr) == 0 || (e->attr & 0x400) == 0)
        e = 0;
    #define OWN(e, cg) ((e) == (cg)->entry || (PogoMasterFlag == 1 && EN_MASTER(e) == (cg)->entry))
    #define PS(e, cg, f) (OWN(e, cg) ? IFLD(cg, SBV*, f) : 0)
    for (; l; l = NEXT(l)) {
        if (!(ISSL(l) && (d = LSYM(l)->def) != 0 && ISARGOP(OPC(d))))
            continue;
        a = SRC(d);
        if (K(a) == TK_INDIR ||
            (ISSL(a) && (d2 = LSYM(a)->def) != 0 &&
             (K(d2) != TK_CALL || TupQueryCallSideEffect(d2) != 0 || InlInvariantArgs(d2) == 0)) ||
            (K(a) == TK_DATAADDR &&
             (e == 0 || BottomOpt == 0 || (cg = e->cg) == 0 || PS(e, cg, 0x3c) == 0 ||
              SbvTestBit(PS(e, cg, 0x3c), idx) != 0) &&
             (a->u.sym.u.sym->kind == SK_GLOBAL || BottomOpt == 0 || (cg = e->cg) == 0 || PS(e, cg, 0x40) == 0 ||
              SbvTestBit(PS(e, cg, 0x40), idx) != 0)))
            return 0;
        if (K(a) == TK_SYM ||
            (K(a) == TK_DATAADDR &&
             (e == 0 || BottomOpt == 0 || (cg = e->cg) == 0 || PS(e, cg, 0x40) == 0 ||
              SbvTestBit(PS(e, cg, 0x40), idx) != 0))) {
            if (a->u.sym.u.sym->kind == SK_GLOBAL)
                return 0;
            args[nv++] = a->u.sym.u.sym;
            if (nv >= 5)
                return 0;
        }
        idx++;
    }
    if (nv == 0)
        return 1;
    // find the block holding the call, then its innermost loop
    depth = 0;
    t = call;
    do {
        if (K(t) == TK_BLOCK && depth == 0)
            break;
        if (OPC(t) == OPINLINESTART)
            depth++;
        else if (OPC(t) == OPINLINEEND)
            depth--;
        t = t->u.ins.prev;
    } while (t);
    loop = t->u.ins.x20.bb->loop;
    bend = (BLOCK*)loop->tail->n.next;
    for (b = loop->head; b != bend; b = (BLOCK*)b->n.next) {
        for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
            TUPLE* dd;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            if (!escapes && (s = SRC(t)) != 0) {
                for (; s; s = NEXT(s)) {
                    if (K(s) == TK_DATAADDR) {
                        for (i = 0; i < nv; i++) {
                            if (args[i]->base == s->u.sym.u.sym->base) {
                                // follow the value the instruction defines to see whether the address escapes
                                TUPLE* cur = t;
                                TUPLE* leaf = 0;
                                TUPLE* use = t;
                                for (;;) {
                                    TUPLE* dst = DST(cur);
                                    TUPLE* mem;
                                    if (dst == 0 || !ISSL(dst) || LSYM(dst)->def == 0)
                                        break;
                                    use = TupFindUseSym(cur, LSYM(dst), &leaf);
                                    if (K(use) == TK_CALL) {
                                        escapes = 1;
                                        goto nextsrc;
                                    }
                                    if ((leaf->u.leaf.lflags & 0x20) == 0) {
                                        cur = use;
                                        continue;
                                    }
                                    TupFindMemRef(use, leaf, &mem);
                                    if (mem == DST(use))
                                        return 0;
                                    break;
                                }
                                if (K(use) == TK_CALL || (DST(use) != 0 && (leaf == 0 || (leaf->u.leaf.lflags & 0x20) == 0)))
                                    escapes = 1;
                                goto nextsrc;
                            }
                        }
                    }
                nextsrc:;
                }
            }
            if (K(t) == TK_CALL) {
                TUPLE* cs = SRC(t);
                SSR_FUNC* e2;
                unsigned pi = 0;
                if (K(cs) == TK_CODEADDR)
                    e2 = (SSR_FUNC*)cs->u.sym.u.ssr;
                else if (((1 << (K(cs) & 0x1f)) & 0x1e) == 0 || (e2 = (SSR_FUNC*)cs->u.sym.u.sym->base->ssr) == 0 ||
                         (e2->attr & 0x400) == 0)
                    e2 = 0;
                for (; cs; cs = NEXT(cs)) {
                    if (ISSL(cs) && (d = LSYM(cs)->def) != 0 && ISARGOP(OPC(d))) {
                        CGNODE* cg2;
                        if (e2 == 0 || (e2->attr & 0x4000) == 0 || BottomOpt == 0 || (cg2 = e2->cg) == 0 || PS(e2, cg2, 0x3c) == 0 ||
                            SbvTestBit(PS(e2, cg2, 0x3c), pi) != 0) {
                            if (K(SRC(d)) == TK_DATAADDR) {
                                for (i = 0; i < nv; i++)
                                    if (SRC(d)->u.sym.u.sym->base == args[i]->base)
                                        return 0;
                            } else if (escapes)
                                return 0;
                        }
                        pi++;
                    }
                }
            }
            for (dd = DST(t); dd; dd = NEXT(dd)) {
                if (K(dd) == TK_SYM && LSYM(dd)->def == 0 && LSYM(dd)->kind != SK_GLOBAL) {
                    SYM* ds = LSYM(dd);
                    for (i = 0; i < nv; i++) {
                        SYM* as = args[i];
                        if (as->base == ds->base) {
                            if (as == ds)
                                return 0;
                            if (as->offset < ds->offset + ds->size && ds->offset < as->size + as->offset)
                                return 0;
                        }
                    }
                }
                if (K(dd) == TK_INDIR && escapes)
                    return 0;
            }
        }
    }
    return 1;
}

// 10b6ae90
INLSAVINGS* __fastcall InlBenefit(CGNODE* cg, TUPLE* call, FUNC* f, int flag)
{
    SSR_FUNC* e = cg->entry;
    int size;
    INLSAVINGS* sav;
    TUPLE* args[0xff];
    TUPLE* l;
    int i = 0, nArgs = 0, hasConst = 0;

    if (NoCodeGenPass == 0 && (Module->flags454 & MODFLAG2_GIL) == 0 && PogoFlag == 0)
        size = EN_CODESIZE(e);
    else
        size = cg->inlSize;
    sav = (INLSAVINGS*)getmem(7, cg->inlAA * 4 + 0x20);
    sav->argCost = 1;
    sav->b0 = 0;
    sav->ncmp = 0;
    sav->b3 = 0;
    sav->nCodeAddr = 0;
    sav->nDataAddr = 0;
    sav->nConst = 0;
    for (l = NEXT(SRC(call)); l; l = NEXT(l)) {
        TUPLE* d;
        if (!ISSL(l))
            continue;
        d = LSYM(l)->def;
        if (d == 0 || !ISARGOP(OPC(d)) || i >= 0xfe)
            continue;
        {
            TUPLE* a;
            u8 val;
            if (flag != 0) {
                while (WpaWpaParamIsConst(i + 1, (SSR*)e, &val) != 0 || MscParamIsDead(e, i + 1) != 0)
                    i++;
            } else if (WpaWpaParamIsConst(i + 1, (SSR*)e, &val) != 0 || MscParamIsDead(e, i + 1) != 0) {
                args[i++] = 0;
                continue;
            }
            a = SRC(d);
            if (K(a) == TK_CODEADDR) {
                sav->nCodeAddr++;
                if (TupQueryCallSsrSideEffect(TupGetFeSym(a)) == 0)
                    sav->nPure++;
            } else {
                u32 bit = 1u << K(a);
                if ((bit & 0x380) != 0)
                    sav->nConst++;
                else if ((bit & 0x18) != 0) {
                    sav->nDataAddr++;
                    if (a->u.sym.u.sym != 0) {
                        u8 sk = a->u.sym.u.sym->kind;
                        if (sk == 8 || ((sk == 3 || sk == 4 || sk == 5 || sk == 6) && sk != 5))
                            sav->nDataAddr++;
                    }
                }
            }
            {
                if (nArgs > -1) {
                    u32 bit = 1u << K(a);
                    if ((bit & 0x380) == 0 && (bit & 0x18) == 0)
                        sav->argCost += IC(20);
                    else
                        sav->argCost += IC(21);
                } else if (nArgs % 2 != 0) {
                    sav->argCost += IC(20);
                }
            }
            if (K(a) == TK_ICONST) {
                args[i] = a;
                hasConst = 1;
            } else
                args[i] = 0;
            i++;
            nArgs++;
        }
    }
    if ((Function->flags2 & FUNCF2_CTOR) != 0) {
        unsigned w = cg->inlAC;
        sav->argCost += w == 0 ? 0 : (unsigned)((w * size) / 0xfffe) & 0xffff;
    }
    if (hasConst)
        InlBenefitForScope((PARAMCMP*)cg->inlInfo20, cg->inlA8, args, sav, size);
    if ((cg->flags & 0x200) != 0 && DST(call) != 0 && ISSL(DST(call)) && LSYM(DST(call))->def != 0) {
        TUPLE* leaf = 0;
        TUPLE* use = TupFindUseSym(call, LSYM(DST(call)), &leaf);
        if (OPC(use) == OPCMP) {
            TUPLE* o = SRC(use);
            if (o == leaf)
                o = NEXT(o);
            if (((1u << K(o)) & 0x380) != 0)
                sav->b0 += IC(29);
        }
    }
    return sav;
}

// 10b6b1d0
void __fastcall InlBenefitForScope(PARAMCMP* tab, unsigned long n, TUPLE** args, INLSAVINGS* sav, unsigned long size)
{
    unsigned long i;
    for (i = 0; i < n; i++) {
        PARAMCMP* p = &tab[i];
        TUPLE* leaf = args[p->param];
        PARAMCMP* subTab;
        unsigned subN;
        if (leaf == 0) {
            InlBenefitForScope(p->pB, p->nB, args, sav, size);
            subN = p->nA;
            subTab = p->pA;
        } else if ((p->flags & 1) == 0) {
            InlBenefitForScope(p->pB, p->nB, args, sav, size);
            subN = p->nA;
            subTab = p->pA;
        } else {
            sav->cmps[sav->ncmp++] = p;
            if (p->flags & 8)
                sav->b3++;
            if (p->flags & 4)
                sav->b3++;
            if (GoptIntCmpEval(leaf->u.icon.value, (__int64)p->value, leaf->u.h.type & 0xfff, (p->flags >> 1) & 1, p->cc) != 0) {
                if (p->wTrue != 0)
                    sav->b0 += (unsigned short)((unsigned)(p->wTrue * size) / 0xfffe);
                subN = p->nA;
                subTab = p->pA;
            } else {
                if (p->wFalse != 0)
                    sav->b0 += (unsigned short)((unsigned)(p->wFalse * size) / 0xfffe);
                subN = p->nB;
                subTab = p->pB;
            }
        }
        InlBenefitForScope(subTab, subN, args, sav, size);
    }
}

// 10b6b310 (regs: f ebx)
TUPLE* __fastcall GetCandidateInsertionPoint(TUPLE* call, FUNC* f, int* flag)
{
    TUPLE* root;
    TUPLE* top;
    *flag = (f->flags2 >> 16) & 1;
    if (SduHasMballo(call, 0) != 0) {
        root = SduTreeRoot(call);
        top = SduTreeTop(root);
        TupNumberTuplesInRange(top, root);
        if (SduHoistArgs(root, call) != 0) {
            f->flags2 |= 0x10000;
            SduMoveExpr(root);
        }
        *flag = 1;
    }
    return SduTreeTop(SduTreeRoot(call));
}

// 10b6b380: the hidden "___$ReturnUdt" parameter among the first two formals, if any
SYM* __fastcall EntryHasReturnUDT(TUPLE* entry)
{
    TUPLE* p = (TUPLE*)entry->u.ins.x24.formals;
    int n = 0;
    do {
        if (p != 0) {
            const char* name = ((SYM*)p->u.sym.u.sym)->base->ssr->name;
            if (name != 0) {
                const char* hit = strstr("___$ReturnUdt", name);
                if (hit != 0 && (hit - "___$ReturnUdt") <= 1 && strlen(name) >= 0xc)
                    return ((SYM*)p->u.sym.u.sym)->base;
                p = NEXT(p);
            }
        }
        n++;
    } while (n < 2);
    return 0;
}

// 10b6b3f0
int __fastcall PrepareInlinee(FUNC* inlinee, FUNC* f, CAND* cand, int* budget, int depth, int p8, int pflags, int placeFlag)
{
    int nAddr;
    TUPLE* entryTup;
    SSR_FUNC* e;
    u32 fl;
    int flags;
    TUPLE* savedInits;
    int nodes;

    for (entryTup = ((BLOCK*)inlinee->fg->g.first)->first->u.h.next; entryTup && K(entryTup) != TK_ENTRY;
         entryTup = NEXT(entryTup))
        ;
    e = CalleeOf(cand->call);
    flags = pflags;
    if (f->entry->flags & 0x1000)
        flags |= 1;
    if (f->flags & 4)
        flags |= 0x10;
    fl = cand->flags;
    if (fl & 4)
        flags |= 2;
    if (fl & 1)
        flags |= 4;
    if (fl & 8)
        flags |= 8;
    if ((inlinee->flags & FUNCF_ASM) == 0 || Globopt_flag == 0 || MscCheckAsm(inlinee) == 0) {
        if ((fl & 0x10) == 0 &&
            InlCheckInlineeAttribs(e, 0, (inlinee->flags >> 9) & 1, p8, (inlinee->flags >> 1) & 1, flags) == 0)
            return 0;
    } else if ((fl & 0x10) == 0) {
        if (PogoFlag == 2)
            PogoInlineWarn(f, cand->call, "asm");
        return 0;
    }
    if ((Module->flags454 & MODFLAG2_GIL) != 0 &&
        (WvmCanInlineFunc(inlinee) == 0 ||
         (Wvm_flag != 0 && (fl & 2) != 0 && (WvmContainsSecurityCheckedCall(inlinee) != 0 || (WvmUnsupportedCode & 0x3000) != 0))))
        return 0;
    if ((e->flags50 & 0x2000) == 0 && (cand->flags & 0x10) == 0 &&
        (((inlinee->flags & 0x80000000u) != 0 && (f->flags2 & 1) != 0) ||
         ((f->flags & 0x80000000u) != 0 && (inlinee->flags2 & 1) != 0))) {
        if (PogoFlag == 2)
            PogoInlineWarn(f, cand->call, "SEH/EH conflict");
        return 0;
    }
    if ((inlinee->flags2 & 0x400000) != 0) {
        if ((inlinee->flags2 & 0x800000) != 0)
            return 0;
        OmpTransform(inlinee);
    }
    MscRVO(inlinee);
    savedInits = EH_FlagInits;
    if ((inlinee->flags & 0x300000) != 0) {
        SSR_FUNC* ce = f->entry;
        TUPLE *tmp = 0, *tmp2;
        TUPLE* savedRoot;
        int savedCond = 0;
        if ((ce->flags & 0x1000) != 0 && (cand->flags & 0x10) == 0) {
            CGNODE* cg;
            if (BottomOpt != 0 && (cg = inlinee->entry->cg) != 0 && OWN_CG(inlinee->entry, cg) && (cg->flags & 0x400) != 0) {
                cand->flags |= 0x10;
            } else {
                if (PogoFlag == 2)
                    PogoInlineWarn(f, cand->call, "SEH/EH conflict");
                return 0;
            }
        }
        precanon_CxxEH(inlinee, (cand->flags >> 4) & 1, 1);
        savedRoot = EH_FlagsRoot;
        if (cand->flags & 0x10) {
            savedCond = EH_CondVar;
            EH_FlagsRoot = 0;
            tmp = TupAlloc(TK_BLOCK);
            tmp->u.h.opcode = OPBLOCK;
            tmp->u.ins.line = 0;
            EH_FlagInits = tmp;
            tmp2 = TupAlloc(TK_BLOCK);
            tmp2->u.h.opcode = OPBLOCK;
            tmp2->u.ins.line = 0;
            tmp->u.h.next = tmp2;
            tmp2->u.ins.prev = tmp;
        }
        CxxEH_canons(inlinee, 1);
        postprocess_CxxEH(inlinee, 1);
        savedInits = EH_FlagInits;
        if (cand->flags & 0x10) {
            while (tmp) {
                TUPLE* n = NEXT(tmp);
                TupFree(tmp);
                tmp = n;
            }
            EH_FlagsRoot = savedRoot;
            EH_CondVar = savedCond;
            savedInits = EH_SaveFlagInits;
        }
    }
    EH_FlagInits = savedInits;
    if (PogoFlag == 2) {
        if (PogoCreateCallSite(inlinee, f, cand->call) == 0)
            return 0;
    } else if (PogoFlag == 1) {
        PogoPrint("INL:\tInlining %s (%d instrs) into ", und_name_aux((SSR*)inlinee->entry, 1, 1),
                  IFLD(inlinee->entry->cg, u32, 0x8e));
        PogoPrint("%s (linear flow)\n", und_name_aux((SSR*)f->entry, 1, 1));
    }
    if ((cand->flags & 0x10) == 0 || (PtInlGetInlinee(inlinee, cand->call), (cand->flags & 0x10) == 0)) {
        u32 ifl = inlinee->flags;
        SYM* udt = EntryHasReturnUDT(entryTup);
        if ((ifl & 0x140000) != 0 && udt != 0) {
            if (NoCodeGenPass == 0 && PogoFlag == 2)
                PogoInlineWarn(f, cand->call, "EH/UDT conflict");
            return 0;
        }
    }
    nAddr = NumActualAddresses(f, cand->call, entryTup);
    if (nAddr > 0 && NumCanSubstituteActualAddresses(entryTup, nAddr) > 0)
        SubstituteActualAddresses(entryTup, placeFlag);
    nodes = DoInline(inlinee, depth + 1, *budget, flags, ((unsigned __int64)cand->whi << 32) | cand->wlo);
    nodesFromInlining = nodes;
    if ((e->flags50 & 0x2000) == 0) {
        *budget -= nodes;
        FuncSize += nodes;
    }
    return 1;
}

// 10b6b880: base | 1 (a) | 0x10 (b) | 2 (c) | 4 (d) | 8 (e); regs: base eax
__declspec(noinline) int __fastcall InlSetParentFlags(int base, int a, int b, int c, int d, int e)
{
    if (a) base |= 1;
    if (b) base |= 0x10;
    if (c) base |= 2;
    if (d) base |= 4;
    if (e) base |= 8;
    return base;
}

// 10b6b8c0 (regs: e ecx)
__declspec(noinline) int __fastcall InlCheckInlineeAttribs(SSR_FUNC* e, int unused, int a3, int a4, int a5, int a6)
{
    if ((a6 & 0x10) != 0) {
        if (a5 != 0)
            return 0;
    }
    if ((a3 == 0 || ((a6 & 4) == 0 &&
                     (((PogoFlag == 2 || (e->flags50 & 0x80) != 0) && (a6 & 2) == 0) || (e->flags50 & 0x2000) != 0) &&
                     a4 == 0)))
        return 1;
    return 0;
}

// 10b6b910
__declspec(noinline) int __fastcall InlCheckInlineeAttribsPostCanon(FUNC* f, TUPLE* t, int a3, int udt)
{
    if (udt != 0) {
        if (NoCodeGenPass == 0 && PogoFlag == 2)
            PogoInlineWarn(f, t, "EH/UDT conflict");
        return 0;
    }
    return 1;
}

// 10b6b950 (regs: cand ebx)
FUNC* __fastcall GetInlinee(CAND* cand, FUNC* f, int* budget, int depth, int p8, int flags, int placeFlag)
{
    MODULE* savedMod = Module;
    TUPLE* call = cand->call;
    SSR_FUNC* e = CalleeOf(call);
    int first = (ModuleOfInliner == 0);
    int savedSpeed = 0;
    FUNC* inlinee;
    WVMFUNCFLAGSSTATE st;
    if (first)
        ModuleOfInliner = Module;
    Module = e->module;
    Modulename = Module->name;
    if (PogoFlag == 0 && ((cand->flags & 0x10) != 0 || (BottomOpt != 0 && CgBottomUp(e)))) {
        savedSpeed = Speed;
        Speed = IFLD(e->cg, u32, 0x72) & 0x800000;
    }
    st.wvmFlag = Wvm_flag;
    st.canCompile = FWvmCanCompileFunc;
    st.mapSsrEntrys = FWvmMapSsrEntrys;
    st.mgdTypesUsed = FWvmMgdTypesUsed;
    st.appDomainVarUsed = FWvmAppDomainVarUsed;
    st.alignedTypesUsed = FWvmAlignedTypesUsed;
    st.nonNativePtrUsed = FWvmNonNativePtrUsed;
    st.unsupportedCode = WvmUnsupportedCode;
    WvmInitFuncFlags((SSR*)e);
    inlinee = RdrReadProc(e);
    if (call->u.ins.line != 0) {
        LineOffset = call->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    if (PogoFlag == 0 && ((cand->flags & 0x10) != 0 || (BottomOpt != 0 && CgBottomUp(e))))
        Speed = savedSpeed;
    if (Ltcg != 0) {
        Modulename = savedMod->name;
        Module = savedMod;
    }
    if (first)
        ModuleOfInliner = 0;
    if ((e->flags50 & 0x2000) == 0) {
        if (EN_IRSIZE(e) > 0x28)
            *budget -= EN_IRSIZE(e);
        FuncSize += EN_IRSIZE(e);
    }
    if (PrepareInlinee(inlinee, f, cand, budget, depth, p8, flags, placeFlag) != 0) {
        WvmAddFuncFlagState(&st);
        return inlinee;
    }
    if (BottomOpt != 0 && CgBottomUp(e) && (cand->flags & 0x10) == 0) {
        cand->flags |= 0x10;
        PrepareInlinee(inlinee, f, cand, budget, depth, p8, flags, placeFlag);
        return inlinee;
    }
    RemoveBESyms(inlinee, depth);
    if (PogoFlag == 2)
        PogoValueProbes = 0;
    WvmSetFuncFlagState(&st);
    return 0;
}

// 10b6bc10: the actual argument is not narrower than the formal
int __fastcall InlArgumentsTypeMatch(TUPLE* formal, TUPLE* actual)
{
    unsigned a = formal->u.h.type;
    unsigned b = actual->u.h.type;
    if ((a >> 12 == 5) != (b >> 12 == 5))
        return 0;
    if ((a >> 12 != 5 || b >> 12 != 5) && (((1 << (a >> 12)) & 0x1e) == 0 || ((1 << (b >> 12)) & 0x1e) == 0))
        return (a & 0xfff) <= (b & 0xfff);
    return 1;
}

// 10b6bca0 (regs: inlinee eax)
int __fastcall ShouldInlineInlinee(FUNC* inlinee, FUNC* f, TUPLE* entryTup, TUPLE* call, int* budget, int p6, int flags)
{
    int pogo;
    TUPLE* l = SRC(call);
    SSR_FUNC* e = CalleeOf(call);
    TUPLE* formal;
    TUPLE* actual;
    INLWARN* w;
    int gopt;
    u32 fl;

    if (BottomOpt != 0) {
        CGNODE* cg = inlinee->entry->cg;
        if (cg && (inlinee->entry == cg->entry ||
                   (PogoMasterFlag == 1 && EN_MASTER(inlinee->entry) == cg->entry)) &&
            ((CGN_FLAGS(cg) >> 10) & 1) != 0)
            return 1;
    }
    pogo = PogoFlag;
    if ((inlinee->flags & 0x200) != 0) {
        if ((flags & 4) != 0)
            return 0;
        if (((PogoFlag != 2 && (e->flags50 & 0x80) == 0) || (flags & 2) != 0) && (e->flags50 & 0x2000) == 0)
            return 0;
        if (p6 != 0)
            return 0;
    }
    actual = NEXT(l);
    formal = (TUPLE*)entryTup->u.ins.x24.formals;
    if (inlinee->retSym != 0) {
        if (actual == 0)
            return 0;
        if ((actual->u.h.type & 0xf000) == 0x5000)
            return 0;
        if ((actual->u.h.type & 0xfff) != 4)
            return 0;
        actual = NEXT(actual);
    }
    for (; actual; actual = NEXT(actual)) {
        if (ISSL(actual) && LSYM(actual)->def != 0 && ISARGOP(OPC(LSYM(actual)->def))) {
            if (formal == 0)
                return 0;
            if (InlArgumentsTypeMatch(formal, actual) == 0)
                return 0;
            formal = NEXT(formal);
        }
    }
    fl = e->flags50;
    if ((fl & 0x2000) == 0) {
        gopt = Globopt_flag;
        if (pogo != 2 && (gopt == 0 || e->cg == 0 || ((fl & 2) == 0 && NoCodeGenPass == 0) || (fl & 0x10) != 0)) {
            if (InlineeIsTooBig(call, inlinee, (SSR_FUNC*)entryTup) != 0) {
                *budget += nodesFromInlining;
                FuncSize -= nodesFromInlining;
                return 0;
            }
        }
        if (gopt == 0) {
            if ((inlinee->pragstat & 0x200000) != 0) {
                if (pogo == 2)
                    PogoInlineWarn(f, call, "Global opts off");
                return 0;
            }
        } else if ((inlinee->pragstat & 0x200000) == 0) {
            if (pogo == 2)
                PogoInlineWarn(f, call, "Global opts off");
            return 0;
        }
        if (FPMInliningIsAllowed(inlinee, f, call) == 0)
            return 0;
        {
            u32 conv = e->flags & 0x1c;
            if (conv == 4 || conv == 0x14) {
                TUPLE* n = TupFindNextInstr(entryTup);
                if (n != 0 && K(n) == TK_TUPLIST && OPC(n) == OPASM)
                    return 0;
            }
        }
        pogo = PogoFlag;
        if (PogoFlag != 0 && PogoShouldAbortInline(inlinee) != 0)
            return 0;
    }
    if (inlinee->entry->cg != 0 && (inlinee->entry->cg->flags & 0x80000) != 0 && f->entry->cg != 0 &&
        (f->entry->cg->flags & 0x800000) != 0)
        return 0;
    if ((e->flags50 & 0x2000) == 0) {
        for (w = InlWarnHead; w; w = w->next) {
            if (w->number == 0x2ca) {
                if (pogo == 2)
                    PogoInlineWarn(f, call, "will cause C4714");
                return 0;
            }
        }
    }
    return 1;
}

// 10b6bfa0: inlinee (eax) -> parent f (edi)
void __fastcall PropagateFlags(FUNC* from, FUNC* to)
{
    to->flags |= from->flags & 0x10;
    to->flags |= from->flags & 0x20;
    to->flags |= from->flags & 0x100;
    to->flags |= from->flags & 0x200;
    to->flags |= from->flags & 0x40000;
    to->flags |= from->flags & 0x200000;
    to->flags |= from->flags & 0x1000;
    to->flags2 |= from->flags2 & 0x10000;
    FPMPropagateFlags(from, to);
    to->flags |= from->flags & 0x40000000;
    to->flags |= from->flags & 0x80000000;
    to->flags2 |= from->flags2 & 1;
    to->flags2 |= from->flags2 & 8;
    to->flags |= from->flags & 0x20000000;
    if (from->entry->cg != 0 && (from->entry->cg->flags & 0x80000) != 0)
        to->entry->cg->flags |= 0x80000;
    if (from->entry->cg != 0 && (from->entry->cg->flags & 0x400000) != 0)
        to->entry->cg->flags |= 0x400000;
    if (IFLD(to, int, 0x5c) == 0)
        IFLD(to, int, 0x5c) = IFLD(from, int, 0x5c);
    if ((from->flags & 8) == 0)
        to->flags &= ~8u;
    to->flags2 |= from->flags2 & 0x1000000;
    to->flags2 |= from->flags2 & 0x2000;
}

// 10b6c140: turn an OPMBARG whose source is an address-of intrinsic 0x21b (ldobj) into a plain symbol operand
void __fastcall InlFixLDOBJ(TUPLE* call)
{
    TUPLE* l;
    for (l = SRC(call); l; l = NEXT(l)) {
        TUPLE *d, *a, *e2;
        if (!(ISSL(l) && (d = LSYM(l)->def) != 0 && OPC(d) == OPMBARG))
            continue;
        a = SRC(d);
        e2 = 0;
        if (ISSL(a) && (e2 = LSYM(a)->def) != 0) {
        } else if (ISSL(a) && LSYM(a)->kind == SK_TMP && LSYM(a)->def == 0) {
            TUPLE* dummy;
            TUPLE* dd = TupFindDefSym(a, LSYM(a), &dummy);
            e2 = SRC(dd) ? LSYM(SRC(dd))->def : 0;
            TupRemove(dd);
            if (e2 == 0)
                continue;
        } else
            continue;
        if (K(e2) == TK_INTRINSIC && e2->u.intrin.intrin == 0x21b) {
            TUPLE* z = SRC(LSYM(SRC(e2))->def);
            if (K(z) == TK_DATAADDR) {
                K(z) = TK_SYM;
                TupChangeLeafType(z, z->u.h.type);
                TupReplaceSrc(d, SRC(d), z);
                SduRemoveNoEffect(e2, 1);
            }
        }
    }
}

// 10b6c250: allocas (_MBAlloMap) passed as by-value struct arguments become locals of the caller
TUPLE* __fastcall InlFixMBAllocs(TUPLE* call, ARGMAP* map, FUNC* f, TUPLE* ip)
{
    ARGLINK *stack = 0, *n;
    TUPLE *l, *d, *a, *m, *firstPrag;
    SYMLINK *newHead = 0, *newTail = 0;

    for (l = NEXT(SRC(call)); l; l = NEXT(l)) {
        n = (ARGLINK*)getmem(7, 8);
        n->next = stack;
        n->t = l;
        stack = n;
    }
    firstPrag = 0;
    for (n = stack; n; n = n->next) {
        l = n->t;
        if (!(ISSL(l) && (d = LSYM(l)->def) != 0 && OPC(d) == OPMBARG))
            continue;
        a = SRC(d);
        if (ISSL(a) && (m = LSYM(a)->def) != 0) {
        } else if (ISSL(a) && LSYM(a)->kind == SK_TMP && LSYM(a)->def == 0) {
            TUPLE* x;
            TUPLE* dd = TupFindDefSym(a, LSYM(a), &x);
            m = DEFSRC(dd) ? LSYM(SRC(dd))->def : 0;
            dd->u.ins.prev->u.h.next = NEXT(dd);
            NEXT(dd)->u.ins.prev = dd->u.ins.prev;
            TupFree(dd);
        } else
            continue;
        if (m != 0 && K(m) == TK_INTRINSIC && m->u.intrin.intrin == 0xdf) {
            MBALLO* mn;
            TUPLE *mb, *sizeDef, *leafNew, *mbArg, *cp;
            SYM* sizeSym;
            SYM* nv;
            SSR* ssr;
            TUPLE* op;
            for (mn = MBAlloMap; mn->intrin != m; mn = mn->next)
                ;
            mb = mn->alloc;
            if (f->flags2 & 0x10000)
                ip = EhLowerArgplaceArgs(m, ip);
            sizeDef = NEXT(SRC(mb));
            sizeSym = sizeDef ? (SYM*)DEFSRC(sizeDef)->u.sym.u.sym : 0;
            ssr = newnametab(Symtab, 6, (int)DEFSRC(SRC(mb))->u.sym.u.sym, 1, 0, 4, 0, 0);
            nv = SymMakeUserVar(ssr);
            leafNew = TupAlloc(TK_SYM);
            OPC(leafNew) = OPLOCAL;
            leafNew->u.h.type = TyPtrType;
            leafNew->u.sym.u.sym = nv;
            op = DST(mb);
            TupUnlinkDst(mb, op);
            cp = TupMakeUnary(OPASSIGN, m->u.h.type, leafNew, 0, TupInsertBefore, mb);
            LSYM(op)->def = cp;
            for (firstPrag = cp->u.ins.prev; firstPrag; firstPrag = firstPrag->u.ins.prev)
                if (K(firstPrag) == TK_PRAGMA)
                    break;
            if (Globopt_flag != 0) {
                SYMLINK* sn = (SYMLINK*)getmem(0, 8);
                sn->key = nv->key;
                sn->next = newHead;
                if (newHead == 0)
                    newTail = sn;
                newHead = sn;
            }
            MscUnlinkAndFreeArgs(mb);
            if (mb == ip)
                ip = mb->u.ins.prev;
            mb->u.ins.prev->u.h.next = NEXT(mb);
            NEXT(mb)->u.ins.prev = mb->u.ins.prev;
            TupFree(mb);
            mbArg = SRC(LSYM(SRC(m))->def);
            if (sizeSym != 0 && (f->flags & 0x40000) != 0) {
                TUPLE* dd2 = 0;
                TUPLE* sd = SRC(mbArg);
                if (ISSL(sd) && LSYM(sd)->def != 0)
                    dd2 = LSYM(sd)->def;
                else if (ISSL(sd) && LSYM(sd)->kind == SK_TMP && LSYM(sd)->def == 0) {
                    TUPLE* x2;
                    dd2 = TupFindDefSym(sd, LSYM(sd), &x2);
                }
                if (dd2 != 0 && OPC(dd2) == OPPUSHSTATE) {
                    // the EH state record's saved-argument stream: retarget the operand naming the size symbol [I chain]
                    void* B = IFLD(dd2->u.eh.aux, void*, 4);
                    void* T = *(void**)IFLD(B, void*, 0x34);
                    TUPLE* t2;
                    for (t2 = IFLD(IFLD(T, void*, 8), TUPLE*, 0x1c); t2; t2 = NEXT(t2)) {
                        if ((OPC(t2) == OPARG || OPC(t2) == OPMBARG) && K(SRC(t2)) == TK_SYM &&
                            (SYM*)SRC(t2)->u.sym.u.sym == sizeSym) {
                            TupReplaceSrc(t2, SRC(t2), leafNew);
                            break;
                        }
                    }
                }
            }
            TupUnlinkSrc(mbArg, SRC(mbArg));
            if (ISSL(SRC(mbArg)) && LSYM(SRC(mbArg))->def != 0) {
                TUPLE* cur = ip->u.ins.prev;
                TupMoveBefore(SRC(mbArg), ip);
                SduMoveExpr(SRC(mbArg));
                SduRemoveNoEffectDef(SRC(mbArg));
                (void)cur;
            }
            {
                TUPLE* r = TupAlloc(TK_SYM);
                OPC(r) = OPLOCAL;
                r->u.h.type = nv->ty;
                r->u.sym.u.sym = nv;
                TupReplaceSrc(d, SRC(d), r);
            }
            MscUnlinkAndFreeArgs(m);
            if (m == ip)
                ip = m->u.ins.prev;
            m->u.ins.prev->u.h.next = NEXT(m);
            NEXT(m)->u.ins.prev = m->u.ins.prev;
            TupFree(m);
            {
                ARGMAP* am;
                for (am = map; am; am = am->next) {
                    if (am->actual == l) {
                        TUPLE* r2 = TupAlloc(TK_SYM);
                        OPC(r2) = OPLOCAL;
                        r2->u.h.type = nv->ty;
                        r2->u.sym.u.sym = nv;
                        am->repl = r2;
                        break;
                    }
                }
            }
        }
    }
    if (newHead != 0) {
        // register the new sym keys with the enclosing OPBLKSTART/OPBLKEND pair of the first MB allocation
        int depth = 0, skip = 0, past = 0;
        TUPLE* t;
        for (t = call->u.ins.prev; t; t = t->u.ins.prev) {
            if (t == firstPrag)
                past = 1;
            if (OPC(t) == OPBLKSTART) {
                if (depth == 0) {
                    if (past)
                        break;
                    skip++;
                } else
                    depth--;
            } else if (OPC(t) == OPBLKEND)
                depth++;
        }
        for (t = NEXT(call); t; t = NEXT(t)) {
            if (OPC(t) == OPBLKEND) {
                if (skip == 0)
                    break;
                skip--;
            } else if (OPC(t) == OPBLKSTART)
                skip++;
        }
        newTail->next = (SYMLINK*)IFLD(t, void*, 0x20);
        IFLD(t, void*, 0x20) = newHead;
    }
    return ip;
}

// 10b6c770: splice the inlinee body (already copied into `inl`) in front of the call's insertion point `ip`: merge the
// symbol tables, turn the actuals into formals' values (BuildArgMap / ActualsToFormals), connect the return value to the
// call's result (SubstituteReturnExpr, UseCallDst, or a new temp), bracket the body with OPINLINESTART/OPINLINEEND and
// delete the call. Always returns 1.
static __forceinline TUPLE* InlAllocPragmaInl(u32 op)
{
    TUPLE* t = TupSizeFreeList[0x28];
    if (t)
        TupSizeFreeList[0x28] = t->u.h.next;
    else if ((t = TupSizeFreeList[0x2c]) != 0)
        TupSizeFreeList[0x2c] = t->u.h.next;
    else
        t = (TUPLE*)getmem(0, 0x28);
    memset(t, 0, 0x28);
    t->u.h.kind = TK_PRAGMA;
    t->u.h.opcode = op;
    return t;
}
static __forceinline void InlTupFreeInl(TUPLE* t)
{
    u32 size = TupKindSize[t->u.h.kind];
    t->u.h.next = TupSizeFreeList[size];
    TupSizeFreeList[size] = t;
}
int __fastcall InlineInlinee(FUNC* inl, FUNC* f, TUPLE* entryTup, TUPLE* ip, TUPLE* call, int placeFlag, int pflags)
{
    SSR_FUNC* callee = (K(SRC(call)) == TK_CODEADDR) ? (SSR_FUNC*)SRC(call)->u.sym.u.ssr
                                                       : (SSR_FUNC*)SRC(call)->u.sym.u.sym->base->ssr;
    TUPLE *marker, *firstRet, *retVal = 0, *retLeaf = 0, *startp, *endp, *bodyFirst, *rest;
    ARGMAP *map, *m;
    SYM *retSym = 0, *chain = 0;
    int nret, haveRepl = 0, structRet = 0;
    PROBEINFO* probe;

    if (TLINE(call) != 0) {
        LineNumber = f->baseLine + TLINE(call);
        LineOffset = TLINE(call);
    }
    if ((IFLD(inl, u32, 0xac) & 0x200) && (pflags & 2) && NoCodeGenPass == 0 && f == Function) {
        // [I] warning for a forced-inline of a function that needs unwinding; the number is not checked
        SSR* nm = (SSR*)callee;
        if (IFLD(callee, u32, 0x37) & 0x400)
            nm = get_nonimport(nm);
        InlCreateWarning(1, 0x2cb, (u16*)und_namew(nm, 1));
    }
    MergeSymTab(f->symtab, inl->symtab);
    if (IFLD(inl->entry, u32, 0x50) & 0x200000)
        IFLD(f->entry, u32, 0x50) |= 0x200000;
    if (IFLD(f, u8, 0xb2) & 1)
        ip = EhLowerArgplaceArgs(call, ip);
    marker = CreateOpInlineArg(call);
    if (Wvm_flag)
        InlFixLDOBJ(call);
    map = BuildArgMap(inl, entryTup, call);
    nret = ExamineInlinee(entryTup, map, &firstRet);
    ip = InlFixMBAllocs(call, map, f, ip);
    for (m = map; m; m = m->next)
        if (m->repl) {
            RewriteFormals(FIRSTT(inl));
            break;
        }
    if (Wvm_flag && IFLD(Entry, int, 8) != (int)IFLD(inl->entry, int, 8) && IFLD(Function->entry, int, 8) != IFLD(inl->entry, int, 8))
        WvmFixLocalCorSigsTups(Function, inl, FIRSTT(inl));
    ip = ActualsToFormals(call, map, ip, LASTEND(inl), &chain, placeFlag);
    IFLD(entryTup, void*, 0x24) = 0;

    // the call's result
    {
        TUPLE* dst = IFLD(call, TUPLE*, 0x2c);
        int dstIsStruct = 0;
        retSym = 0;
        if (dst) {
            int isTmpDef = ((1u << (K(dst) & 0x1f)) & 6) && LSYM(dst)->kind == SK_TMP && (TTY(dst) & 0xf000) == 0x5000 &&
                           !(IFLD(CurFunc, u32, 0x1c) & 0x80);
            dstIsStruct = isTmpDef;
            if (((1u << (K(dst) & 0x1f)) & 6) && LSYM(dst)->kind == SK_TMP && (LSYM(dst)->fl7 & 4))
                LSYM(dst)->fl7 &= ~4;
            if (nret == 1 && !(IFLD(inl, u32, 0xac) & 0x10)) {
                if (!dstIsStruct) {
                    if (CanMoveReturnExpr(firstRet, call, ip) == 0)
                        goto useCallDst;
                    {
                        TUPLE* v = SRC(firstRet);
                        if (((1u << (K(v) & 0x1f)) & 6) && LSYM(v)->def) {
                            SRC(firstRet) = 0;
                            IFLD(v, u8, 0x14) &= ~0x10;
                            retVal = v;
                        } else
                            retVal = TupCopy(v);
                    }
                    goto haveRet;
                }
            } else if (!dstIsStruct) {
            useCallDst:
                retSym = UseCallDst(call, &ip, entryTup);
                if (retSym)
                    goto haveRet;
            }
            {
                SSR_FUNC* ce = (SSR_FUNC*)callee;
                int cls = IFLD(ce, u32, 0x37) & 0x1f;
                TY ty;
                SSR* ns;
                if (MscHasStructParam(IFLD(ce, void*, 0x3c), IFLD(ce, u32, 0x20) & 0x1c, p2type(cls, IFLD(ce, u32, 0x3c))) == 0) {
                    if (cls == 7) {
                        ty = TTY(dst);
                        cls = iltype(ty);
                    } else
                        ty = p2type(cls, IFLD(ce, u32, 0x3c));
                } else {
                    ty = TTY(dst);
                    cls = 3;
                }
                ns = newnametab(Symtab, cls, ty & 0xfff, 1, 0, 4, 0, 0);
                if (Wvm_flag) {
                    void* sig = WvmGetNontrivialRetTypeFromSig(ce);
                    if (sig) {
                        IFLD(ns, u32, 0x20) |= 0x2000000;
                        IFLD(ns, void*, 0x4f) = sig;
                    }
                }
                retSym = TupMakeUserVar(ns)->u.sym.u.sym;
                if (0) goto haveRet;
            }
        }
    haveRet:;
    }
    probe = CleanupInlinee(inl, f, retSym, call, chain);
    PropagateFlags(inl, f);
    {
        TUPLE* dst = IFLD(call, TUPLE*, 0x2c);
        if (dst) {
            TUPLE* last;
            if (retSym) {
                retLeaf = TupAlloc(TK_SYM);
                OPC(retLeaf) = 0x27a;
                TTY(retLeaf) = retSym->ty;
                retLeaf->u.sym.u.sym = retSym;
                retVal = retLeaf;
            }
            if (!(((1u << (K(dst) & 0x1f)) & 6) && LSYM(dst)->def) || structRet || CanAvoidTempCopy(call, retVal) == 0) {
                TUPLE* ni;
                TY dty = TTY(dst);
                IFLD(call, TUPLE*, 0x2c) = 0;
                IFLD(dst, u8, 0x14) &= ~0x10;
                if (((1 << (dty >> 12)) & 0x1e) && ((1 << (TTY(retVal) >> 12)) & 0x1e) &&
                    (((Wvm_flag != 0 || RTC_ShorteningConvert != 0) && (TTY(retVal) & 0xfff) > (dty & 0xfff)) ||
                     (TTY(retVal) & 0xfff) < (dty & 0xfff)))
                    RdrAddCvts(&retVal, dty, &TPREV(call));
                else if (dty != TTY(retVal)) {
                    TTY(dst) = TTY(retVal);
                    LSYM(dst) = SymMakeEquiv(LSYM(dst), TTY(retVal), 0, 0);
                }
                if (!((1u << (K(retVal) & 0x1f)) & 6) || LSYM(retVal)->def == 0 || LSYM(dst)->def == 0) {
                    TY t2 = TTY(dst);
                    if (((t2 >> 12) == 6 || (t2 >> 12) == 7) && Wvm_flag) {
                        TUPLE* sz = TupMakeIntConst(0x1004, t2 & 0xfff);
                        ni = TupMakeMbUnary(0x29e, TTY(dst), call, retVal, sz, TupInsertAfter, call);
                        IFLD(ni, void*, 0x20) = (void*)probe;
                    } else
                        ni = TupMakeUnary(0x28d, t2, dst, retVal, TupInsertAfter, call);
                } else {
                    // the value's defining tuple now defines the call's destination, moved to the call site
                    SYM* ds = LSYM(dst);
                    ni = LSYM(retVal)->def;
                    if (TTY(DST(ni)) != TTY(dst)) {     // give the destination leaf the defining tuple's type
                        SYM* eq = SymMakeEquiv(ds, TTY(DST(ni)), TTY(DST(ni)) & 0xfff, 0);
                        TY nty = TTY(DST(ni));
                        TUPLE* nl = TupAlloc(TK_REG);
                        OPC(nl) = 0x279;
                        TTY(nl) = nty;
                        nl->u.reg.sym = eq;
                        nl->u.reg.reg = ds;
                        TupFree(dst);
                        dst = nl;
                    }
                    TupReplaceDst(ni, DST(ni), dst);
                    if (TPREV(ni)) NEXT(TPREV(ni)) = NEXT(ni);
                    if (NEXT(ni)) TPREV(NEXT(ni)) = TPREV(ni);
                    NEXT(ni) = call;
                    TPREV(ni) = TPREV(call);
                    NEXT(TPREV(call)) = ni;
                    TPREV(call) = ni;
                }
                TLINE(ni) = TLINE(call);
                IFLD(ni, u16, 0x1c) = IFLD(call, u16, 0x1c);
                if (((1u << (K(dst) & 0x1f)) & 6) && LSYM(dst)->def)
                    SymSetSyDef(LSYM(dst), ni);
                if (((1u << (K(retVal) & 0x1f)) & 6) && LSYM(retVal)->def)
                    MoveExpr(ni, IFLD(ni, u16, 0x1c));
                last = ni;
                if (retSym != 0)
                    goto place;
            } else
                last = SubstituteReturnExpr(call, retVal);
            if (Globopt_flag)
                MoveBlkends(entryTup, last, f);
        }
    }
place:
    // OPINLINESTART .. body .. OPINLINEEND, then drop the callee's skeleton and the call itself
    startp = InlAllocPragmaInl(0x305);
    NEXT(startp) = NEXT(ip);
    NEXT(ip) = startp;
    TPREV(startp) = ip;
    TPREV(NEXT(startp)) = startp;
    IFLD(startp, void*, 0x20) = inl->entry;
    if (marker) {
        TPREV(marker) = TPREV(startp);
        TPREV(startp) = marker;
        NEXT(marker) = startp;
        NEXT(TPREV(marker)) = marker;
    }
    endp = InlAllocPragmaInl(0x306);
    NEXT(endp) = NEXT(startp);
    NEXT(startp) = endp;
    TPREV(endp) = startp;
    TPREV(NEXT(endp)) = endp;
    IFLD(endp, void*, 0x20) = inl->entry;
    rest = NEXT(startp);
    bodyFirst = FIRSTT(inl);
    NEXT(startp) = bodyFirst;
    TPREV(bodyFirst) = startp;
    if (rest) {
        TUPLE* last = bodyFirst;
        while (NEXT(last))
            last = NEXT(last);
        NEXT(last) = rest;
        TPREV(rest) = last;
    }
    {
        TUPLE *t = FIRSTT(inl), *stop = NEXT(entryTup);
        while (t != stop) {
            TUPLE* nx = NEXT(t);
            NEXT(TPREV(t)) = nx;
            TPREV(nx) = TPREV(t);
            InlTupFreeInl(t);
            t = nx;
        }
    }
    {
        TUPLE* t = LASTEND(inl)->u.h.next ? 0 : 0;
        TUPLE* x = (TUPLE*)IFLD(LASTEND(inl), TUPLE*, 0x20);
        t = x;
        while (t) {
            TUPLE* nx = K(t) == 0x19 ? 0 : TPREV(t);
            NEXT(TPREV(t)) = NEXT(t);
            TPREV(NEXT(t)) = TPREV(t);
            InlTupFreeInl(t);
            t = nx;
        }
    }
    if (PogoFlag)
        IFLD(call, void*, 0x20) = 0;
    if (PogoFlag == 2 && (FPogoNtoskrnl || FPogoKmode))
        IFLD(Function->entry, u32, 0x60) += IFLD(inl->entry, u32, 0x60);
    NEXT(TPREV(call)) = NEXT(call);
    TPREV(NEXT(call)) = TPREV(call);
    InlTupFreeInl(call);
    return 1;
}

// 10b6d040: collect the by-value struct actuals' addresses into one OPASM-like marker (opcode 0x2a4) the call keeps
// [I] TupUnlinkSrc / the marker's real purpose is not checked against 14.00's callers.
TUPLE* __fastcall CreateOpInlineArg(TUPLE* call)
{
    TUPLE* l;
    TUPLE* marker = 0;
    for (l = SRC(call); l; l = NEXT(l)) {
        TUPLE* d = LSYM(l)->def;
        if (OPC(d) == 0x2dc) {
            TUPLE *x, *p = 0, *q;
            TupUnlinkSrc(call, l);
            x = IFLD(d, TUPLE*, 0x2c);
            for (q = x; q; q = NEXT(q)) {
                if (q == x)
                    break;
                p = q;
            }
            if (p)
                NEXT(p) = NEXT(x);
            else
                IFLD(d, TUPLE*, 0x2c) = NEXT(x);
            if (((1u << (K(x) & 0x1f)) & 0x60) != 0)
                TupRemoveMemRefRegs(d, x);
            TupFree(x);
        } else {
            TUPLE* a;
            for (a = SRC(d); a; a = NEXT(a)) {
                if ((((1u << (K(a) & 0x1f)) & 6) || K(a) == TK_DATAADDR)) {
                    SYM* b = LSYM(a)->base;
                    if (IFLD(b->ssr, void*, 8) != 0 && IFLD(b->ssr, int, 0) != 0 && b->kind == SK_AUTO) {
                        if (marker == 0) {
                            marker = TupAlloc(TK_INSTR);
                            TFL(marker) |= 1;
                            OPC(marker) = 0x2a4;
                            TTY(marker) = 0x8000;
                            IFLD(marker, void*, 0x2c) = 0;
                            SRC(marker) = 0;
                            TupAppendSrcInstrMemRefRegs(marker);
                            IFLD(marker, u16, 0x14) = LineOffset;
                        }
                        TupAppendSrc(marker, a);
                    }
                }
            }
        }
    }
    return marker;
}

// 10b6d180: is this call tuple a plain direct call (or a call through a dllimport'd stub) to a function with a body?
int __fastcall InlIsNormalCall(TUPLE* call)
{
    TUPLE* s = SRC(call);
    SSR_FUNC* e;
    if (Wvm_flag && s) {
        TUPLE* last = s;
        while (NEXT(last))
            last = NEXT(last);
        if (((1u << K(last)) & 6) && LSYM(last)->def && K(LSYM(last)->def) == TK_INTRINSIC &&
            LSYM(last)->def->u.intrin.intrin == 0x6fc)
            return 0;
    }
    if ((K(s) == TK_CODEADDR && IFLD(s->u.sym.u.ssr, u8, 0x30) == 4 && (IFLD(s->u.sym.u.ssr, u32, 0x37) & 0x4000)) ||
        (K(s) == TK_SYM && (e = (SSR_FUNC*)s->u.sym.u.sym->base->ssr) != 0 &&
         IFLD(e, u8, 0x30) == 4 && (IFLD(e, u32, 0x37) & 0x4000) && (IFLD(e, u32, 0x37) & 0x400)))
        return 1;
    if (Wvm_flag && K(s) == TK_CODEADDR && IFLD(s->u.sym.u.ssr, u8, 0x30) == 4 &&
        !(IFLD(s->u.sym.u.ssr, u32, 0x37) & 0x4000) && (IFLD(s->u.sym.u.ssr, u32, 0x37) & 0x40000))
        WarnForFailedInline((SSR_FUNC*)s->u.sym.u.ssr, call);
    return 0;
}

// 10b6d240: does the call pass an OPARG whose value is the result of intrinsic 0x6e5 (a hidden struct temp)?
int __fastcall UsesMBArg(TUPLE* call)
{
    TUPLE* l;
    TUPLE* v;
    for (l = SRC(call); l; l = NEXT(l)) {
        if (ISSL(l) && LSYM(l)->def && ISARGOP(OPC(LSYM(l)->def))) {
            TUPLE* d;
            v = SRC(LSYM(l)->def);
            d = 0;
            if (ISSL(v) && LSYM(v)->def)
                d = LSYM(v)->def;
            else if (ISSL(v) && LSYM(v)->kind == SK_TMP && LSYM(v)->def == 0 && (LSYM(v)->fl7 & 4))
                d = TupFindDefSym(v, LSYM(v), &v);
            if (d && K(d) == TK_INTRINSIC && d->u.intrin.intrin == 0x6e5)
                return 1;
        }
    }
    return 0;
}

// 10b6d2f0: scan f's tuples for calls worth considering. Each OPINLINE pragma (0x2fc) supplies the #pragma inline_depth
// that applies to the calls after it. Returns the list of CANDs (in program order); *count = how many.
// Also stamps each real tuple with the running operand-stack depth (u16 at +0x1c) and, for recursive callees, the
// number of times the callee has been seen on this scan (CAND.f18).
CAND* __fastcall GetInlineCandidates(FUNC* f, int* count, int inlineFlag, int hasFg)
{
    CAND *head = 0, *tail = 0, *c;
    SYMLINK* recSeen = 0;           // {key = callee, +8 byte = times seen}
    TUPLE *t, *nx;
    int pragDepth = 0, stack = 0, inTry = 0, inHandler = 0, inCatch = 0, nReal = 0, wantInLoop = 0;
    short loopCnt = 0;
    unsigned wlo = 0xffffffff, whi = 0xffffffff;
    *count = 0;
    for (t = FIRSTT(f); ; t = nx) {
        if (t == 0) {
            if (InlFuncSize == (u32)-1)
                InlFuncSize = nReal;
            for (c = head; c; c = c->next) {
                SSR_FUNC* e = CalleeOf(c->call);
                if (IFLD(e, u32, 0x50) & 0x10) {
                    SYMLINK* s;
                    for (s = recSeen; s; s = s->next)
                        if (s->key == (u32)e) {
                            c->f18 = IFLD(s, u8, 8);
                            break;
                        }
                }
            }
            return head;
        }
        if (TLINE(t) != 0) {
            LineNumber = f->baseLine + TLINE(t);
            LineOffset = TLINE(t);
        }
        nx = NEXT(t);
        if (!(TFL(t) & 1)) goto nonreal;
        {
            TUPLE* l;
            int any = 0;
            nReal++;
            for (l = SRC(t); l; l = NEXT(l))
                if (ISSL(l) && LSYM(l)->def != 0)
                    stack--;
            for (l = IFLD(t, TUPLE*, 0x2c); l; l = NEXT(l))
                if (ISSL(l) && LSYM(l)->def != 0) {
                    any = 1;
                    stack++;
                }
            IFLD(t, u16, 0x1c) = (u16)stack;
            if (!any) {
                if (nReal == 0 || stack <= 0) {
                    if (wantInLoop == 0 && stack > 0)
                        wantInLoop = 1;
                } else if (wantInLoop == 0)
                    ;
            }
            if (wantInLoop == 0) {
                if (stack > 0)
                    wantInLoop = 1;
            } else {
                TUPLE* root = t;
                if (K(t) == 0x12) {
                    if (SRC(t) && ((1u << (K(SRC(t)) & 0x1f)) & 6) && LSYM(SRC(t))->def)
                        root = LSYM(SRC(t))->def;
                    else
                        root = 0;
                }
                if (root)
                    SduMoveExpr(root);
                if (stack == 0)
                    wantInLoop = 0;
            }
        }
        if (K(t) == TK_CALL) {
            int ok, bottomUpLeaf;
            SSR_FUNC* e;
            if (TLINE(t) != 0) {
                LineOffset = TLINE(t);
                LineNumber = f->baseLine + LineOffset;
            }
            if (InlIsNormalCall(t) && !(IFLD(t, u8, 0x30) & 1)) {
                TUPLE* s = SRC(t);
                if (K(s) == TK_CODEADDR)
                    e = (SSR_FUNC*)s->u.sym.u.ssr;
                else
                    e = (SSR_FUNC*)s->u.sym.u.sym->base->ssr;
                ok = InlCallTupleIsCandidate(t, f, inlineFlag, pragDepth, 0);
                if (ok == 0 && BottomOpt && e->cg && OWN_CG(e, e->cg) && (CGN_FLAGS(e->cg) & 0x400))
                    bottomUpLeaf = 1;
                else {
                    bottomUpLeaf = 0;
                    if (ok == 0) {
                        WarnForFailedInline(e, t);
                        continue;
                    }
                }
                c = (CAND*)getmem(7, 0x20);
                c->call = t;
                IFLD(t, u16, 0x1c) = 0;
                c->depth = pragDepth;
                c->f18 = 1;
                c->flags = (c->flags & ~0x1fu) | (inHandler != 0) | (loopCnt != 0) << 2 | (inCatch != 0) << 3 | bottomUpLeaf << 4;
                c->flags = (c->flags & ~2u) |
                           ((inTry == 0 || ((IFLD(f, u8, 0xac) & 8) && inlineFlag == 0) || (IFLD(e, u32, 0x50) & 0x2000)) ? 0 : 2);
                if ((wlo & whi) == 0xffffffff)
                    wlo = whi = 0;
                c->wlo = wlo;
                c->whi = whi;
                if (tail)
                    tail->next = c;
                else
                    head = c;
                tail = c;
                (*count)++;
                if (IFLD(e, u32, 0x50) & 0x10) {
                    SYMLINK* s2;
                    for (s2 = recSeen; s2; s2 = s2->next)
                        if (s2->key == (u32)e) {
                            if (IFLD(s2, u8, 8) != 0xff)
                                IFLD(s2, u8, 8)++;
                            goto seen;
                        }
                    s2 = (SYMLINK*)getmem(7, 0xc);
                    s2->key = (u32)e;
                    IFLD(s2, u8, 8) = 1;
                    s2->next = recSeen;
                    recSeen = s2;
                seen:;
                }
            }
        } else if (K(t) == TK_TUPLIST && OPC(t) == OPASM) {
            FlagAsmAliasedVars(IFLD(t, TUPLE*, 0x30));
        } else if (K(t) == TK_PRAGMA - 2) {
            switch (OPC(t)) {
            case 0x2cf: case 0x2df:
                inTry++;
                break;
            case 0x2e0:
                if (IFLD(IFLD(t, char*, 0x30), int, 0) != IFLD(IFLD(IFLD(t, char*, 0x30), char*, 0xc), int, 0x20))
                    break;
                // fall through
            case 0x2d1: case 0x2d5: case 0x2e8:
                inHandler++;
                inTry--;
                if (OPC(t) == 0x2d1)
                    inCatch++;
                break;
            case 0x2d2: case 0x2d7: case 0x2e1:
                inHandler--;
                if (OPC(t) == 0x2d2)
                    inCatch--;
                break;
            }
        }
        nonreal:
        if (K(t) == TK_PRAGMA) {
            if (OPC(t) == 0x2fc) {                      // OPINLINE: set the inline depth
                pragDepth = IFLD(t, int, 0x20);
                TPREV(t)->u.h.next = nx;
                TPREV(nx) = TPREV(t);
                TupFree(t);
            }
        } else if (K(t) == 0x1b) {                      // a label: skip the compiler-generated "T" region
            if (IFLD(IFLD(t, char*, 0x24), char, 0x31) == 'T') {
                while (OPC(nx) != 0x2e2)
                    nx = NEXT(nx);
                nx = NEXT(nx);
            }
        } else if (K(t) == TK_BLOCK && IFLD(t, char*, 0x20) != 0 && hasFg) {
            char* b = IFLD(t, char*, 0x20);
            loopCnt = IFLD(b, short, 0x17e);
            wlo = IFLD(b, u32, 400);
            whi = IFLD(b, u32, 0x194);
        }
    }
}

// 10b6d830: free the symbols of the (dead) tuples between f's entry and `maxLine` and the tuples themselves
void __fastcall RemoveBESyms(FUNC* f, int minWeight)
{
    TUPLE *t, *nx;
    MBALLO* root = EH_FlagsRoot;
    for (t = FIRSTT(f); t; t = nx) {
        nx = NEXT(t);
        if (TFL(t) & 1) {
            TUPLE* l;
            for (l = IFLD(t, TUPLE*, 0x2c); l; l = NEXT(l)) {
                if (ISSL(l)) {
                    SYM* s = LSYM(l);
                    if (s->kind != SK_FREE && SymIsAutoish(s)) {
                        MBALLO* k;
                        for (k = root; k; k = k->next)
                            if ((SYM*)k->alloc == s)
                                goto skipd;
                        {
                            int w = IFLD(s->base, int, 0x40);
                            if (w == 0 || w > minWeight)
                                SymFree(s);
                        }
                    }
                }
            skipd:;
            }
            for (l = SRC(t); l; l = NEXT(l)) {
                if (((1u << K(l)) & 0xc) != 0) {
                    SYM* s = LSYM(l);
                    if (s->kind != SK_FREE && SymIsAutoish(s)) {
                        MBALLO* k;
                        for (k = root; k; k = k->next)
                            if ((SYM*)k->alloc == s)
                                goto skips;
                        {
                            int w = IFLD(s->base, int, 0x40);
                            if (w == 0 || w > minWeight)
                                SymFree(s);
                        }
                    }
                }
            skips:;
            }
        }
        if (K(t) != 0x1b) {
            if (PogoFlag == 2 && (TFL(t) & 1))
                IFLD(t, void*, 0x20) = 0;
            TupFree(t);
        }
    }
}

// 10b6d970: give every symbol of the inlinee's symbol table (0x400 hash buckets) a fresh key in the caller's table and
// hand it to putsym; the bucket is emptied
void __fastcall MergeSymTab(SSR** to, SSR** from)
{
    int i;
    int k;
    for (i = 0; i < 0x400; i++) {
        SSR* s = from[i];
        while (s) {
            SSR* nx = IFLD(s, SSR*, 0);
            if (IFLD(s, u8, 0x30) != 1 || (IFLD(s, u32, 0x37) & 0x1c000) != 0xc000) {
                SSR* old;
                if (Key == 0)
                    fatal(0x37);
                k = Key;
                Key++;
                IFLD(s, int, 0x28) = k;
                if (IFLD(s, u8, 0x30) == 1 && (IFLD(s, u32, 0x37) & 0x1c000) == 0x4000)
                    IFLD(s, u8, 0x5e)++;
                old = IFLD(s, SSR*, 8);
                putsym((SSR**)to, s);
                if (IFLD(s, u32, 0x20) & 0x2000000)
                    IFLD(s, SSR*, 8) = old;
            }
            if (IFLD(s, u8, 0x30) == 1) {
                unsigned v;
                if (Ltcg != 0)
                    v = IFLD(s, u32, 0x28) >= LtcgFirstKey;
                else
                    v = symtablook(Symtab0, IFLD(s, u32, 0x28));
                if (v == 0)
                    IFLD(s, u32, 0x37) &= ~0x2000u;
            }
            s = nx;
        }
        from[i] = 0;
    }
}

// 10b6da60: one ARGMAP node per formal of the inlinee `inl` (entry tuple `ent`) for the actuals of `call`. repl = a copy
// of the actual when it may replace the formal outright (same type, no overlap with an aliasing formal, the formal's
// address is not taken, and nothing between the actual's evaluation and the call can change it), else 0.
// A hidden struct-return operand gets the first node (formal = FUNC.retSym's symbol).
ARGMAP* __fastcall BuildArgMap(FUNC* inl, TUPLE* ent, TUPLE* call)
{
    ARGMAP *head = 0, *prev = 0, *n;
    TUPLE* a;
    TUPLE* fl;
    if (inl->retSym == 0)
        a = SRC(call);
    else {
        TUPLE* d;
        head = n = (ARGMAP*)getmem(7, 0x10);
        d = LSYM(SRC(call))->def;
        n->actual = d;
        n->repl = TupCopy(SRC(d));
        TPREV(n->repl) = 0;
        n->formal = (TUPLE*)RETFORMAL(inl);
        ((SYM*)n->formal)->hshIndirNext = (SYM*)n;
        ((SYM*)n->formal)->base->hsh = (struct HSH*)inl;
        a = NEXT(SRC(call));
        prev = n;
    }
    fl = IFLD(ent, TUPLE*, 0x24);
    a = NEXT(a);                    // skip the callee operand (or the struct-return operand)
    for (;;) {
        TUPLE *d, *v, *use;
        SYM *fs, *c;
        int plain;
        if (a == 0 || !(((1u << (K(a) & 0x1f)) & 6) && LSYM(a)->def && ISARGOP(OPC(LSYM(a)->def))))
            return head;
        d = LSYM(a)->def;
        n = (ARGMAP*)getmem(7, 0x10);
        n->actual = d;
        fs = LSYM(fl);
        n->formal = (TUPLE*)fs;
        fs->base->hshIndirNext = (SYM*)n;
        fs->base->hsh = (struct HSH*)inl;
        v = SRC(d);
        if (Wvm_flag && K(v) == TK_CODEADDR && (IFLD(LSYM(v), u32, 0x20) & 0x40))
            goto link;                          // a wvm function pointer is never substituted
        if (!TyCompatible(TTY(a), TTY(fl)))
            goto link;
        plain = !(ISSL(v) && LSYM(v)->def) && K(v) == TK_SYM;
        for (c = fs->base; c; c = c->equivNext) {
            int bad = 0;
            if (c == fs)
                bad = 1;
            else if (c->offset < fs->size + fs->offset && fs->offset < c->size + c->offset)
                bad = 1;
            if (!bad)
                continue;
            if (!plain || ((c->ty >> 12) != 0xd && (c->ty >> 12) != 0xe && (c->ty >> 12) != 0xf)) {
                if ((c->ty >> 12) == 5) {
                    if ((fs->ty & 0xf000) != 0x5000)
                        goto link;
                } else {
                    if ((fs->ty & 0xf000) == 0x5000)
                        goto link;
                }
                if (fs->size < c->size)
                    goto link;
            }
        }
        if (fs->fl5 & 2)
            goto link;                          // address taken
        n->repl = v;
        {
            int killed = 0;
            u32 k = 1u << (K(v) & 0x1f);
            if (!(k & 6) || LSYM(v)->def == 0) {
                if (K(v) == TK_SYM) {
                    if (!(IFLD(v, u8, 0x14) & 0x40))
                        killed = KilledBetween(v, d, call);
                    else
                        killed = 1;
                } else if (K(v) == TK_INDIR) {
                    if ((IFLD(inl, u32, 0xac) & 0x10) || (IFLD(v, u8, 0x14) & 0x40) || KilledBetween(v, d, call))
                        killed = 1;
                    else {
                        TUPLE* ad = IFLD(v, TUPLE*, 0x2c);
                        if (ISSL(ad) && LSYM(ad)->def)
                            killed = TreeKilledBetween(LSYM(ad)->def, d, call);
                        else if (K(ad) == TK_SYM)
                            killed = (IFLD(ad, u8, 0x14) & 0x40) ? 1 : KilledBetween(ad, d, call);
                    }
                }
            } else {
                TUPLE* tree = LSYM(v)->def;
                if (OPC(tree) == 0x2cc && tree->u.intrin.intrin == 0xde) {
                    // alloca result: its allocation must stay where it is; hoist the call's own temp and flag the sym
                    TUPLE* cl = call;
                    TUPLE* dd;
                    do {
                        cl = TupFindUseSym(cl, IFLD(IFLD(cl, TUPLE*, 0x2c), SYM*, 0x18), 0);
                    } while (K(cl) != TK_CALL);
                    dd = IFLD(cl, TUPLE*, 0x2c);
                    if (dd) {
                        if (ISSL(dd) && LSYM(dd)->def) {
                            TUPLE* root = (TUPLE*)SduTreeRoot(cl);
                            SduHoistTuple(LSYM(dd)->def);
                            if (K(root) != 0x12 ||
                                (SRC(root) && ((1u << (K(SRC(root)) & 0x1f)) & 6) && LSYM(SRC(root))->def))
                                SduMoveExpr(root);
                        }
                        LSYM(dd)->fl7 |= 4;
                    }
                }
                tree = LSYM(n->repl)->def;
                if (!(OPC(tree) == 0x2cc && tree->u.intrin.intrin == 0x21b) && !(IFLD(inl, u32, 0xac) & 0x10))
                    killed = TreeKilledBetween(tree, d, call);
            }
            if (killed)
                n->repl = 0;
        }
        if (n->repl) {
            n->repl = TupCopy(n->repl);
            TPREV(n->repl) = 0;
        }
    link:
        if (prev)
            prev->next = n;
        else
            head = n;
        prev = n;
        a = NEXT(a);
        fl = NEXT(fl);
    }
}

// 10b6de70: scan the inlinee body: count its OPRETs (+1 if it has two or more exit labels after the first), return the
// first in *firstRet, and drop the substitutes (ARGMAP.repl) that a tuple of the body would invalidate: a write to the
// leaf, a side effect, a formal that is written, address-taken or used at another size
int __fastcall ExamineInlinee(TUPLE* body, ARGMAP* map, TUPLE** firstRet)
{
    int nrepl = 0, nret = 0, labels = 0, labelsAfterRet = 0;
    TUPLE *first = 0, *resume = 0, *t = body;
    ARGMAP* m;
    for (m = map; m; m = m->next)
        if (m->repl)
            nrepl++;
    for (;;) {
        if (!(TFL(t) & 1)) {
            if (K(t) == 0x1b) {
                labels++;
                if (first)
                    labelsAfterRet++;
            }
        } else {
            unsigned o = OPC(t);
            int rescan = 0;
            if (o == 0x2a1) {
                nret++;
                if (!first)
                    first = t;
            } else if (o == OPASM) {
                resume = NEXT(t);
                t = IFLD(t, TUPLE*, 0x30);
                if (!(TFL(t) & 1)) {
                    if (K(t) == 0x1b) { labels++; if (first) labelsAfterRet++; }
                    goto advance;
                }
            } else if (o == OPPUSHSTATE || o == 0x2ef) {
                int dummy;
                ExamineInlinee(o == OPPUSHSTATE ? PUSHBODY(t) : IFLD(t, TUPLE*, 0x30), map, (TUPLE**)&dummy);
                rescan = 1;
            }
            if (rescan) {
                nrepl = 0;
                for (m = map; m; m = m->next)
                    if (m->repl)
                        nrepl++;
                goto advance;
            }
            if (nrepl > 0) {
                TUPLE* l;
                for (m = map; m; m = m->next) {
                    TUPLE* r = m->repl;
                    int k;
                    if (!r)
                        continue;
                    if (K(r) == TK_REG)
                        k = RecursiveInstrKills(t, r);
                    else if (K(r) == TK_SYM)
                        k = InstrKills(r, t);
                    else if (K(r) == TK_INDIR) {
                        k = InstrKills(r, t);
                        if (!k) {
                            TUPLE* ad = IFLD(r, TUPLE*, 0x2c);
                            if (ISSL(ad) && LSYM(ad)->def)
                                k = RecursiveInstrKills(t, ad);
                            else
                                goto side;
                        }
                    } else
                        goto side;
                    if (k) {
                        TupFree(m->repl);
                        nrepl--;
                        m->repl = 0;
                        continue;
                    }
                side:
                    r = m->repl;
                    if (r && (labels > 0 || TPREV(r) != 0) &&
                        (TupQuerySideEffectHelper(r, 1) || SduTreeQuerySideEffect2(r))) {
                        TupFree(m->repl);
                        m->repl = 0;
                        nrepl--;
                    }
                }
                // formals written (dst list) or referenced (src list) by this tuple
                for (l = IFLD(t, TUPLE*, 0x2c); l; l = NEXT(l)) {
                    SYM* fs = 0;
                    if (K(l) == TK_SYM && LSYM(l)->kind == SK_PARAM)
                        fs = LSYM(l)->base;
                    else if (K(l) == TK_INDIR && (IFLD(l, u8, 0x14) & 0x40) && K(IFLD(l, TUPLE*, 0x2c)) == TK_SYM &&
                             LSYM(IFLD(l, TUPLE*, 0x2c))->kind == SK_PARAM)
                        fs = LSYM(IFLD(l, TUPLE*, 0x2c))->base;
                    if (fs && fs->hsh) {
                        ARGMAP* mm = (ARGMAP*)fs->hshIndirNext;
                        if (mm->repl) {
                            TupFree(mm->repl);
                            nrepl--;
                            mm->repl = 0;
                        }
                    }
                }
                for (l = SRC(t); l; l = NEXT(l)) {
                    if (K(l) == TK_SYM && LSYM(l)->kind == SK_PARAM && LSYM(l)->base->hsh) {
                        ARGMAP* mm = (ARGMAP*)LSYM(l)->base->hshIndirNext;
                        TUPLE* r = mm->repl;
                        if (r) {
                            int drop = 0;
                            if (IFLD(l, u8, 0x14) & 0x40)
                                mm->repl = 0;       // volatile use: the substitute is simply not used
                            else {
                                u32 rk = 1u << (K(r) & 0x1f);
                                int isDst = (IFLD(l, u8, 0x14) >> 5) & 1;
                                if (isDst && K(r) == TK_CODEADDR)
                                    drop = 1;
                                else if (rk & 0x380) {
                                    if (((((TTY(l) >> 12) >= 1 && (TTY(l) >> 12) <= 4)) != (((TTY(r) >> 12) >= 1 && (TTY(r) >> 12) <= 4))) || l->u.sym.u.sym->offset != 0)
                                        drop = 1;
                                    else if (resume == 0 || (TTY(t) & 0xf000) == 0x5000)
                                        drop = resume != 0;
                                    else
                                        switch (OPC(t)) {
                                        case 1: case 0xd: break;
                                        case 0x2c: case 0x2d: case 0x2e: case 0x2f: case 0x30: case 0x31: case 0x32: case 0x34:
                                            if (l != SRC(t)) drop = 1;
                                            break;
                                        default: drop = 1;
                                        }
                                } else if (rk & 0x18) {
                                    if ((((TTY(l) >> 12) >= 1 && (TTY(l) >> 12) <= 4) == 0) || (TTY(l) & 0xfff) != 4) {
                                        TupFree(r);
                                        mm->repl = 0;
                                        nrepl--;
                                    }
                                    if (resume && mm->repl && (OPC(t) != 1 || (K(mm->repl) == TK_DATAADDR && SymIsAutoish(LSYM(mm->repl)))))
                                        drop = 1;
                                } else if (K(r) != TK_SYM &&
                                           (TPREV(r) != 0 || LSYM(l)->offset != 0 || (isDst && K(r) == TK_INDIR)))
                                    drop = 1;
                                if (drop) {
                                    TupFree(mm->repl);
                                    mm->repl = 0;
                                    nrepl--;
                                } else if (mm->repl)
                                    TPREV(mm->repl) = (TUPLE*)1;
                            }
                        }
                    } else if (K(l) == TK_INDIR && (IFLD(l, u8, 0x14) & 0x40) && K(IFLD(l, TUPLE*, 0x2c)) == TK_SYM &&
                               LSYM(IFLD(l, TUPLE*, 0x2c))->kind == SK_PARAM) {
                        ARGMAP* mm = (ARGMAP*)LSYM(IFLD(l, TUPLE*, 0x2c))->base->hshIndirNext;
                        if (mm && mm->repl) {
                            TupFree(mm->repl);
                            mm->repl = 0;
                            nrepl--;
                        }
                    }
                }
                for (l = SRC(t); l; l = NEXT(l))
                    if (K(l) == TK_DATAADDR && LSYM(l)->kind == SK_PARAM && LSYM(l)->base->hsh) {
                        ARGMAP* mm = (ARGMAP*)LSYM(l)->base->hshIndirNext;
                        TUPLE* r = mm->repl;
                        if (r) {
                            u32 rk = 1u << (K(r) & 0x1f);
                            if (((rk & 6) && LSYM(r)->kind == SK_TMP) || (rk & 0x380) || K(r) == TK_INDIR) {
                                TupFree(r);
                                mm->repl = 0;
                                nrepl--;
                            }
                        }
                    }
            }
        }
    advance:
        t = NEXT(t);
        if (t == 0) {
            if (resume == 0) {
                *firstRet = first;
                if (labelsAfterRet > 1)
                    nret++;
                return nret;
            }
            t = resume;
            resume = 0;
        }
    }
}

// 10b6e3e0: can the value returned by `ret` be moved to the call site (nothing between anchor and the call changes it)?
int __fastcall CanMoveReturnExpr(TUPLE* ret, TUPLE* call, TUPLE* anchor)
{
    TUPLE* v = SRC(ret);
    u32 k = 1u << K(v);
    if ((k & 0x380) || (k & 0x18))
        return 1;
    if (K(v) == TK_SYM) {
        TUPLE* root;
        if (IFLD(call, TUPLE*, 0x2c)) {
            root = (TUPLE*)SduTreeRoot(call);
            if (root == call)
                root = 0;
        } else {
            root = 0;
        }
        if (KilledBetween(v, anchor, call) || (root && KilledBetween(v, call, root)))
            return 0;
        return 1;
    }
    if ((k & 6) && LSYM(v)->def) {
        TUPLE* root = 0;
        if (IFLD(call, TUPLE*, 0x2c) && (root = (TUPLE*)SduTreeRoot(call)) == call)
            root = 0;
        if (TreeKilledBetween(LSYM(v)->def, LSYM(v)->def, 0) == 0 &&
            TreeKilledBetween(LSYM(v)->def, anchor, call) == 0) {
            if (root && TreeKilledBetween(LSYM(v)->def, call, root))
                return 0;
            return 1;
        }
    }
    return 0;
}

// 10b6e4d0: when the call's result is only assigned to a plain variable, let the inlined return write that variable
// directly. Returns the variable's symbol (0 = no).
SYM* __fastcall UseCallDst(TUPLE* call, TUPLE** anchor, TUPLE* entry)
{
    TUPLE *dst = IFLD(call, TUPLE*, 0x2c), *use, *leaf;
    if (ISSL(dst) && LSYM(dst)->def) {
        use = TupFindUseSym(call, LSYM(dst), &leaf);
        if (!(IFLD(leaf, u8, 0x14) & 0x20) && OPC(use) == 0x28d) {
            TUPLE* tgt = IFLD(use, TUPLE*, 0x2c);
            if (K(tgt) == TK_SYM && TTY(dst) == TTY(use)) {
                SYM* ts = LSYM(tgt);
                if ((ts->fl5 & 2) || (ts->kind != SK_TMP && ts->kind != SK_AUTO && ts->kind != SK_PARAM && ts->kind != SK_TA))
                    if (KilledOrRefdBetween(tgt, entry, 0))
                        return 0;
                if (KilledOrRefdBetween(tgt, *anchor, call) == 0 && KilledOrRefdBetween(tgt, call, use) == 0) {
                    if (ts->kind == SK_TMP && ts->base->equivNext == 0) {
                        u16 ty = TTY(tgt);
                        TUPLE* var;
                        if ((ty & 0xf000) == 0x5000)
                            var = TupMakeFloatConst(ty, (const u32*)&Flqnan);
                        else
                            var = TupMakeUserVar((SSR*)newnametab(Symtab, iltype(ty), ty & 0xfff, 1, 0, 4, 0, 0));
                        *anchor = TupMakeUnary(0x28d, ty, tgt, var, TupInsertAfter, *anchor);
                    }
                    SymFree(LSYM(leaf));
                    TupFree(IFLD(call, TUPLE*, 0x2c));
                    IFLD(call, TUPLE*, 0x2c) = 0;
                    TupRemove(use);
                    return ts;
                }
            }
        }
    }
    return 0;
}

// ---- 10b6e670 .. 10b6fb60: moving the actuals onto the formals, cleaning up the copied inlinee -------------------

// unlink the leaf l from the call's operand list and free it with its symbol (the chunk ActualsToFormals repeats)
static void DropActualLeaf(TUPLE* call, TUPLE* l)
{
    TUPLE *p = 0, *q;
    for (q = SRC(call); q && q != l; q = NEXT(q))
        p = q;
    if (q) {
        if (p)
            NEXT(p) = NEXT(l);
        else
            SRC(call) = NEXT(l);
    }
    if (((1u << (K(l) & 0x1f)) & 0x60) != 0) {      // kinds 5, 6: free the pieces hanging off the leaf
        TUPLE* x = IFLD(l, TUPLE*, 0x2c);
        if (x) {
            IFLD(x, u8, 0x14) &= ~0x20;
            if (IFLD(l, u8, 0x15) & 0x20)
                TupFree(x);
            else
                TupRemoveSrc(call, x);
            IFLD(l, TUPLE*, 0x2c) = 0;
        }
        x = IFLD(l, TUPLE*, 0x30);
        if (x) {
            IFLD(x, u8, 0x14) &= ~0x20;
            if (IFLD(l, u8, 0x15) & 0x20)
                TupFree(x);
            else
                TupRemoveSrc(call, x);
            IFLD(l, TUPLE*, 0x30) = 0;
        }
    }
    TupFree(l);
}

// 10b6e670: give every formal its value: where BuildArgMap found no substitute, the OPARG becomes an assignment to a
// fresh caller temporary (hoisted in front of the inlined body); otherwise the OPARG is dropped. *out gets the
// symbol whose scope information the xmm pass needs. Returns the (possibly moved) insertion anchor.
TUPLE* __fastcall ActualsToFormals(TUPLE* call, ARGMAP* map, TUPLE* anchor, TUPLE* end, SYM** out, int noReverse)
{
    TUPLE* first = anchor;
    SYMLINK* newSyms = 0;
    SYM* xmm = 0;
    ARGMAP* n;
    *out = 0;
    if (!noReverse) {
        // two or more struct-by-value actuals: they are evaluated in the opposite order
        int seen = 0;
        ARGMAP* p;
        for (p = map; p; p = p->next) {
            if ((TTY(p->actual) & 0xf000) == 0x5000) {
                if (!seen)
                    seen = 1;
                else {
                    ARGMAP *prev = 0, *cur = map, *nx;
                    while (cur) {
                        nx = cur->next;
                        cur->next = prev;
                        prev = cur;
                        cur = nx;
                    }
                    map = prev;
                    break;
                }
            }
        }
    }
    for (n = map; n; n = n->next) {
        SYM* formal = n->formal;
        TUPLE* act = n->actual;
        TUPLE* repl = n->repl;
        formal->base->hshIndirNext = 0;
        if (repl == 0) {
            // no substitute: a new local takes the formal's place
            TY aty = TTY(act);
            SYM* fe;
            SYM* eq;
            SSR* ns;
            if (!(((1u << (aty >> 12)) & 0x1e) != 0 && ((1u << (formal->ty >> 12)) & 0x1e) != 0) ||
                (MdmPutShorteningConverts(), (int)(aty & 0xfff) == formal->size))
                eq = SymMakeEquiv(formal, aty, aty & 0xfff, 0);
            else
                eq = formal;
            fe = eq->base;
            n->formal = fe;
            ns = newnametab(Symtab, fe->ssr->attr & 0x1f, eq->size, 1, 0, 4, 0, 0);
            if (Globopt_flag) {
                SYMLINK* l = (SYMLINK*)getmem(0, 8);
                l->key = (u32)ns;
                l->next = newSyms;
                newSyms = l;
            }
            // the new caller-side symbol takes over the formal's equivalence chain
            {
                SYM* nv = (SYM*)ns;
                nv->ssr = fe->ssr;
                IFLD(nv, SYM*, 0x10) = fe;
                if (fe->ssr) IFLD(fe->ssr, SYM*, 0x10) = 0;
                for (eq = fe; eq; eq = eq->equivNext)
                    eq->kind = SK_AUTO;
            }
            // hoist the OPARG in front of the inlined body and make it an assignment
            TupUnlink(act);
            NEXT(act) = NEXT(first);
            NEXT(first) = act;
            TPREV(act) = first;
            if (NEXT(act)) TPREV(NEXT(act)) = act;
            if (first == anchor) anchor = act;
            MoveExpr(act, 0);
            OPC(act) = (OPC(act) != OPARG ? 0x11 : 0) + 0x28d;
            DropActualLeaf(call, TupFindSrcSym(call, (SYM*)act));
            if (OPC(act) == 0x29e && ISSL(SRC(act)) && LSYM(SRC(act))->def &&
                K(LSYM(SRC(act))->def) == TK_INTRINSIC && LSYM(SRC(act))->def->u.intrin.intrin == 0x21b) {
                // an ldobj becomes a block copy: ldobj -> the "ldobj done" form (0x21c) and the OPMBARG goes away
                TUPLE* ld = LSYM(SRC(act))->def;
                ld->u.intrin.intrin = 0x21c;
                TupRemoveDst(ld, DST(ld));
                if (anchor == act) anchor = TPREV(act);
                NEXT(TPREV(act)) = NEXT(act);
                TPREV(NEXT(act)) = TPREV(act);
                TupFree(act);
                n->actual = 0;
            } else {
                TupReplaceDst(act, DST(act), TupMakeSym(0x27a, TTY(act), formal));
            }
            if (n->actual)
                xmm = InlXmmfyCollectInlinerInfo(act, xmm);
        } else {
            // substituted: the formal's definition is the replacement
            if (formal->def == 0 && K(repl) == TK_INDIR)
                repl = IFLD(repl, TUPLE*, 0x2c);
            if (ISSL(repl) && LSYM(repl)->def) {
                TUPLE* d = LSYM(repl)->def;
                if (SduTreeHasSideEffect(d) == 0 || anchor == d)
                    SduRemoveNoEffect(d, 0);
                else {
                    SduMoveTreeAfter(anchor, d);
                    anchor = SduRemoveNoEffect(d, 0);
                }
            } else if (formal->def != 0 && K(repl) == TK_SYM && LSYM(repl)->kind == SK_TMP && LSYM(repl)->def == 0)
                SymPromoteTmpvar(LSYM(repl), 0);
            if (anchor == act)
                anchor = TPREV(act);
            DropActualLeaf(call, TupFindSrcSym(call, (SYM*)act));
            NEXT(TPREV(act)) = NEXT(act);
            TPREV(NEXT(act)) = TPREV(act);
            TupFree(act);
            SymFree(formal);
            if (!(IFLD(n->repl, u8, 0x14) & 0x10))
                TupFree(n->repl);
        }
    }
    *out = xmm;
    if (OPC(NEXT(anchor)) == OPPUSHSTATE && SRC(NEXT(anchor)) == 0)
        anchor = NEXT(anchor);
    if (newSyms) {
        // the new symbols are announced to globopt with a begin/end scope pragma pair
        TUPLE *b = TupAlloc(TK_PRAGMA), *e;
        OPC(b) = 0x2fa;
        IFLD(b, void*, 0x20) = (void*)newSyms;
        TLINE(b) = TLINE(call);
        IFLD(b, u16, 0x1c) = 1;
        NEXT(b) = NEXT(first);
        NEXT(first) = b;
        TPREV(b) = first;
        TPREV(NEXT(b)) = b;
        if (first == anchor)
            anchor = b;
        e = TupAlloc(TK_PRAGMA);
        OPC(e) = 0x2fb;
        IFLD(e, void*, 0x20) = (void*)newSyms;
        TLINE(e) = TLINE(call);
        IFLD(e, u16, 0x1c) = 1;
        while (OPC(end) != 0x2f5)
            end = TPREV(end);
        TPREV(e) = TPREV(end);
        TPREV(end) = e;
        NEXT(e) = end;
        NEXT(TPREV(e)) = e;
    }
    return anchor;
}

// 10b6f040: rewrite one use of the formal l in the copied inlinee: put the actual (found through the formal's
// hshIndirNext/hsh link set up by BuildArgMap) in its place, adjusting its type to the use's.
void __fastcall RewriteFormal(TUPLE* instr, TUPLE* l, TUPLE* (__fastcall* repl)(TUPLE*, TUPLE*, TUPLE*))
{
    SYM* base = LSYM(l)->base;
    TUPLE* r;
    TUPLE* a;
    TY ty;
    if (IFLD(base, u32, 0x18) == 0)
        return;
    r = IFLD(IFLD(base, TUPLE*, 0x30), TUPLE*, 0xc);       // ARGMAP.repl of the formal's map node
    if (r == 0)
        return;
    if (IFLD(l, u8, 0x14) & 0x20) {                         // the leaf is a destination
        u32 k = 1u << (K(r) & 0x1f);
        if (k & 0x18) {
            TUPLE* mr = 0;
            TUPLE* ref = TupFindMemRef(instr, l, &mr);
            unsigned op = SymIsAutoish(LSYM(r)) ? 0x27a : 0x27b;
            TUPLE* nl = TupMakeSym(op, TTY(ref), SymMakeEquiv(LSYM(r), TTY(ref), TTY(ref) & 0xfff, 0));
            (mr != DST(instr) ? TupReplaceSrc : TupReplaceDst)(instr, ref, nl);
            return;
        }
        if (K(r) == TK_ICONST) {
            TupChangeLeafType(r, TTY(l));
            repl(instr, l, DST(TupMakeTmpUnary(0x28d, TTY(r), r, TupInsertBefore, instr)));
            return;
        }
    }
    if (K(l) == TK_DATAADDR) {
        SYM* eq = SymMakeEquiv(LSYM(r), LSYM(l)->ty, LSYM(l)->size, LSYM(l)->offset);
        TUPLE* da = TupMakeDataAddr(SymIsAutoish(LSYM(r)) ? 0x27a : 0x27b, eq);
        SYM* b2 = eq->base;
        if (b2->equivNext == 0)
            eq->fl5 |= 2;
        else
            for (; b2; b2 = b2->equivNext)
                b2->fl5 |= 2;
        r = da;
    }
    ty = TTY(l);
    a = r;
    if (TTY(r) == ty) {
        repl(instr, l, r);
    } else {
        switch (K(r)) {
        case TK_REG:
        case TK_SYM: {
            SYM* eq = SymMakeEquiv(LSYM(r), ty, ty & 0xfff, LSYM(l)->offset);
            a = K(r) == TK_SYM ? TupMakeSym(OPC(r), ty, eq) : TupMakeReg(0x279, ty, eq, eq->base);
            break;
        }
        case TK_DATAADDR:
        case TK_CODEADDR:
            a = repl(instr, l, r);
            TTY(a) = ty;
            goto hoist;
        case TK_INDIR:
            TTY(r) = ty;
            a = r;
            break;
        case TK_ICONST:
            a = TupMakeIntConst(ty, r->u.icon.value);
            break;
        case TK_FCONST:
            a = TupMakeFloatConst(ty, (u32*)&r->u.fcon);
            break;
        default:
            Nerrors++;
            fatal(1, ICE_FILE, 0x18c5);
        }
        repl(instr, l, a);
    }
hoist:
    if (ISSL(r) && LSYM(r)->def) {
        TUPLE* d = LSYM(r)->def;
        TupUnlink(d);
        TPREV(d) = TPREV(instr);
        TPREV(instr) = d;
        NEXT(d) = instr;
        NEXT(TPREV(d)) = d;
        MoveExpr(d, 0);
    } else if (K(r) == TK_INDIR && ISSL(IFLD(r, TUPLE*, 0x2c)) && LSYM(IFLD(r, TUPLE*, 0x2c))->def) {
        TUPLE* d = LSYM(IFLD(r, TUPLE*, 0x2c))->def;
        TupUnlink(d);
        TPREV(d) = TPREV(instr);
        TPREV(instr) = d;
        NEXT(d) = instr;
        NEXT(TPREV(d)) = d;
        MoveExpr(d, 0);
    }
}

// 10b6f320: RewriteFormal over every operand of every tuple of a (copied) body, recursing into asm and pushstate bodies
void __fastcall RewriteFormals(TUPLE* t)
{
    do {
        if (TFL(t) & 1) {
            unsigned o = OPC(t);
            TUPLE *l, *nx;
            if (o == OPASM)
                RewriteFormals(IFLD(t, TUPLE*, 0x30));
            else if (o == OPPUSHSTATE) {
                TUPLE* b;
                RewriteFormals(PUSHBODY(t));
                b = PUSHBODY(t);
                do {
                    TLINE(b) = 0;
                } while ((b = NEXT(b)) != 0);
            } else if (o == 0x2ef)
                RewriteFormals(IFLD(t, TUPLE*, 0x30));
            for (l = SRC(t); l; l = nx) {
                nx = NEXT(l);
                if ((((1u << K(l)) & 0xc) != 0) && LSYM(l)->kind == SK_PARAM)
                    RewriteFormal(t, l, TupReplaceSrc);
            }
            for (l = DST(t); l; l = nx) {
                nx = NEXT(l);
                if ((((1u << K(l)) & 0xc) != 0) && LSYM(l)->kind == SK_PARAM)
                    RewriteFormal(t, l, TupReplaceDst);
            }
        }
    } while ((t = NEXT(t)) != 0);
}

// 10b6f410: finish the copied inlinee body: stamp the caller's line, count its size, turn the OPRET (0x2a1) into an
// assignment to the call's result `retSym` (or a conversion when the types differ), keep the globopt scope pragmas.
// Returns the PGO call-site info of the removed return, if any.
PROBEINFO* __fastcall CleanupInlinee(FUNC* inl, FUNC* f, SYM* retSym, TUPLE* call, SYM* retSym2)
{
    TUPLE *t, *nx;
    PROBEINFO* probe = 0;
    int keepDbg = 1;
    unsigned dstop;
    if (retSym && (retSym->kind == SK_TMP || retSym->kind == SK_AUTO || retSym->kind == SK_PARAM || retSym->kind == SK_TA))
        dstop = 0x27a;
    else
        dstop = 0x27b;
    if (Ltcg && DebugCallSiteInfo && !Wvm_flag && (Module->flags44c & 0x2000)) {
        if (f->entry->module != inl->entry->module &&
            ((f->entry->module->flags44c & 0x4000) || (inl->entry->module->flags44c & 0x4000)))
            keepDbg = 0;
    }
    for (t = FIRSTT(inl); t; t = nx) {
        nx = NEXT(t);
        TLINE(t) = TLINE(call);
        if ((TFL(t) & 1) && !(K(t) == TK_PRAGMA - 2 && OPC(t) == 0x2f1))
            InlFuncSize++;
        if (!keepDbg) {
            if (OPC(t) == 0x2be) {
                if (IFLD(t, int, 0x38)) IFLD(t, int, 0x38) = 0;
            } else if (OPC(t) == OPPUSHSTATE) {
                TUPLE* b;
                for (b = IFLD(IFLD(IFLD(IFLD(t, TUPLE*, 0x30), TUPLE*, 4), TUPLE*, 0x34), TUPLE*, 0); b; b = NEXT(b))
                    if (OPC(b) == 0x2be && IFLD(b, int, 0x38)) IFLD(b, int, 0x38) = 0;
            }
        }
        if (OPC(t) == 0x2a1) {                      // the callee's return
            if (retSym == 0) {
                TUPLE* l;
                for (l = SRC(t); l; l = NEXT(l))
                    if (ISSL(l) && LSYM(l)->def)
                        SduRemoveNoEffect(LSYM(l)->def, 0);
                if (PogoFlag == 2)
                    probe = (PROBEINFO*)IFLD(t, void*, 0x20);
            } else {
                TUPLE* v = SRC(t);
                TUPLE* ni;
                if (!(ISSL(v) && LSYM(v)->def)) {
                    TY vty = TTY(t);
                    if (((vty >> 12) != 6 && (vty >> 12) != 7) || Wvm_flag == 0) {
                        if (TyCompatible(0, retSym->ty)) {
                            TUPLE* ds = TupMakeSym(dstop, vty, retSym);
                            ni = TupMakeUnary(0x28d, vty, ds, v, TupInsertBefore, t);
                        } else {
                            TUPLE* cv = v;
                            TUPLE* ds;
                            RdrAddCvts(&cv, retSym->ty, &TPREV(t));
                            ds = TupMakeSym(dstop, retSym->ty, retSym);
                            ni = TupMakeUnary(0x28d, retSym->ty, ds, cv, TupInsertBefore, t);
                        }
                    } else {
                        TUPLE* sz = TupMakeIntConst(0x1004, vty & 0xfff);
                        TUPLE* d = TupMakeSym(dstop, vty, retSym);
                        ni = TupMakeMbUnary(0x29e, vty, d, v, sz, TupInsertBefore, t);
                        if (PogoFlag) {
                            IFLD(ni, void*, 0x20) = IFLD(t, void*, 0x20);
                            IFLD(t, void*, 0x20) = 0;
                        }
                    }
                } else {
                    TY vty = TTY(t);
                    TUPLE* d = LSYM(v)->def;
                    if (((vty >> 12) == 6 || (vty >> 12) == 7) && !(vty == 0x6001 || vty == 0x6002 || vty == 0x6004 || vty == 0x6008) || Wvm_flag) {
                        TUPLE* sz = TupMakeIntConst(0x1004, vty & 0xfff);
                        TUPLE* dd = TupMakeSym(dstop, vty, retSym);
                        ni = TupMakeMbUnary(0x29e, vty, dd, v, sz, TupInsertBefore, t);
                        if (PogoFlag) {
                            IFLD(ni, void*, 0x20) = IFLD(t, void*, 0x20);
                            IFLD(t, void*, 0x20) = 0;
                        }
                    } else
                        ni = TupMakeUnary(0x28d, vty, TupMakeSym(dstop, vty, retSym), v, TupInsertAfter, d);
                }
                TLINE(ni) = TLINE(t);
            }
            NEXT(TPREV(t)) = NEXT(t);
            TPREV(NEXT(t)) = TPREV(t);
            TupFree(t);
            continue;
        }
        if (OPC(t) == OPASM) {
            TUPLE* l;
            if (retSym && AsmReachesExit(t)) {
                TY rt = retSym->ty;
                if ((rt >> 12) == 3 || (rt >> 12) == 4)
                    rt = (rt & 0xfff) | 0x1000;
                if ((rt & 0xfff) < 5 || (rt >> 12) == 5 || ((rt >> 12) >= 0xc && (rt >> 12) <= 0xf)) {
                    TUPLE* nl = TupAlloc(TK_SYM);
                    OPC(nl) = dstop;
                    TTY(nl) = rt;
                    nl->u.sym.u.sym = retSym;
                    TupAppendDst(t, nl);
                } else {
                    TY r2 = (rt & 0xf004) | 4;
                    TUPLE* ex;
                    SymMakeEquiv(retSym, r2, 4, 0);
                    TupAppendDst(t, TupMakeSym(dstop, r2, SymMakeEquiv(retSym, r2, 4, 0)));
                    ex = TupMakeExcept(0, 0);
                    NEXT(ex) = NEXT(t);
                    NEXT(t) = ex;
                    TPREV(ex) = t;
                    TPREV(NEXT(ex)) = ex;
                    TupAppendSrc(ex, TupMakeSym(dstop, r2, SymMakeEquiv(retSym, r2, 4, 4)));
                }
            }
            for (l = IFLD(t, TUPLE*, 0x30); l; l = NEXT(l))
                TLINE(l) = TLINE(call);
        } else if (K(t) == TK_PRAGMA) {
            if (Globopt_flag && (OPC(t) == 0x2fa || OPC(t) == 0x2fb)) {
                IFLD(t, u16, 0x1c) = 1;
            } else {
                NEXT(TPREV(t)) = NEXT(t);
                TPREV(NEXT(t)) = TPREV(t);
                TupFree(t);
                continue;
            }
        } else if (OPC(t) == 0x2c7 && (PogoFlag != 2 || FPogoHasScaledInlinee == 0)) {
            // a branch back into the inlinee's own epilogue label: make sure the label exists
            TUPLE* lab = TupFindPrevLabelOrInstrBB(t);
            if (lab == 0 || K(lab) != TK_LABEL) {
                SSR_LABEL* nlab = newlabel();
                TUPLE* nl = TupAlloc(TK_LABEL);
                OPC(nl) = 0x2f2;
                IFLD(nl, void*, 0x24) = nlab;
                IFLD(nlab, TUPLE*, 0x33) = nl;
                TLINE(nl) = 0;
                {
                    TUPLE* at = TPREV(LASTEND(f));   // [I] the original reaches the label's insertion point through the entry tuple
                    TPREV(nl) = TPREV(at);
                    TPREV(at) = nl;
                    NEXT(nl) = at;
                    NEXT(TPREV(nl)) = nl;
                }
                lab = nl;
            }
            TupReplaceBranchTarget(t, lab, 0);
        }
        if (retSym2)
            InlXmmfyCollectInlineeInfo(t, retSym2);
    }
    if (retSym2)
        SseInlXfy(retSym2, call);
    return probe;
}

// 10b6fa20: after an expression tree has been moved, move its operand trees (the defining tuples of its temporaries)
// in front of it too, adding `delta` to their weight
TUPLE* __fastcall MoveExpr(TUPLE* t, int delta)
{
    TUPLE* l;
    for (l = SRC(t); l; l = NEXT(l)) {
        if (ISSL(l) && LSYM(l)->def) {
            TUPLE* d = LSYM(l)->def;
            if (TPREV(d)) NEXT(TPREV(d)) = NEXT(d);
            if (NEXT(d)) TPREV(NEXT(d)) = TPREV(d);
            IFLD(d, u16, 0x1c) += delta;
            TPREV(d) = 0;
            NEXT(d) = 0;
            TPREV(d) = TPREV(t);
            TPREV(t) = d;
            NEXT(d) = t;
            NEXT(TPREV(d)) = d;
            t = MoveExpr(d, delta);
        }
    }
    return t;
}

// 10b6faa0: may the returned value go straight into the call's destination (no temp copy)?
// ebx = the value leaf `v`, esi = the OPRET-like instruction `dst` whose result leaf must accept it
int __fastcall CanAvoidTempCopy(TUPLE* dst, TUPLE* v)
{
    TUPLE* use;
    TupFindUseSym(dst, (SYM*)IFLD(IFLD(dst, TUPLE*, 0x2c), TUPLE*, 0x18), (TUPLE**)&use);
    {
        u32 k = 1u << K(v);
        if ((k & 0x18) != 0) {
            if (Wvm_flag == 0 || K(v) != TK_CODEADDR || (IFLD(LSYM(v), u32, 0x20) & 0x440) == 0)
                return ((TTY(use) ^ TTY(v)) & 0xfff) == 0;
        } else {
            if ((k & 0x380) == 0) {
                if (K(v) == TK_SYM)
                    return KilledBetween(v, (TUPLE*)2, (TUPLE*)4) == 0;
                if ((k & 6) && LSYM(v)->def)
                    return TreeKilledBetween(LSYM(v)->def, 0, 0) == 0;
            } else if (((1u << (K(use) & 0x1f)) & 0x1ffe) == 0 || !(IFLD(use, u8, 0x14) & 0x20))
                return 1;
        }
    }
    return 0;
}

// 10b6fb60: put the value `v` of the callee's return where the call used its result
TUPLE* __fastcall SubstituteReturnExpr(TUPLE* instr, TUPLE* v)
{
    TUPLE* use;
    TUPLE* base = IFLD(IFLD(instr, TUPLE*, 0x2c), TUPLE*, 0x18);
    TUPLE* owner = TupFindUseSym(instr, (SYM*)base, (TUPLE**)&use);
    switch (K(v)) {
    case TK_REG:
    case TK_SYM: {
        TUPLE* r;
        if (TTY(v) == TTY(use))
            r = TupReplaceSrc(owner, use, v);
        else {
            SYM* eq = SymMakeEquiv(LSYM(v), TTY(use), TTY(use) & 0xfff, 0);
            TUPLE* nl = K(v) == TK_SYM ? TupMakeSym(OPC(v), TTY(use), eq) : TupMakeReg(0x279, TTY(use), eq, eq->base);
            r = TupReplaceSrc(owner, use, nl);
            TupFree(v);
        }
        if (ISSL(r) && LSYM(r)->def) {
            TUPLE* d = LSYM(r)->def;
        TupUnlink(d);
            IFLD(d, u16, 0x1c) += IFLD(owner, u16, 0x1c);
            TPREV(d) = TPREV(owner);
            TPREV(owner) = d;
            NEXT(d) = owner;
            NEXT(TPREV(d)) = d;
            MoveExpr(d, IFLD(owner, u16, 0x1c));
        }
        return owner;
    }
    case TK_DATAADDR:
        if (IFLD(use, u8, 0x14) & 0x20) {
            TUPLE* mr = 0;
            TUPLE* ref = TupFindMemRef(owner, use, &mr);
            unsigned op = SymIsAutoish(LSYM(v)) ? 0x27a : 0x27b;
            TUPLE* nl = TupMakeSym(op, TTY(ref), SymMakeEquiv(LSYM(v), TTY(ref), TTY(ref) & 0xfff, 0));
            (mr != DST(owner) ? TupReplaceSrc : TupReplaceDst)(owner, ref, nl);
            TupFree(v);
            return owner;
        }
        break;
    case TK_CODEADDR:
        TupReplaceSrc(owner, use, v);
        return owner;
    case TK_ICONST:
        if (TTY(v) != TTY(use)) {
            TupReplaceSrc(owner, use, TupMakeIntConst(TTY(use), v->u.icon.value));
            TupFree(v);
            return owner;
        }
        TupReplaceSrc(owner, use, v);
        return owner;
    case TK_FCONST:
        if (TTY(v) != TTY(use)) {
            TupReplaceSrc(owner, use, TupMakeFloatConst(TTY(use), (u32*)&v->u.fcon));
            TupFree(v);
            return owner;
        }
        break;
    default:
        Nerrors++;
        fatal(1, ICE_FILE, 0x1aa7);
    }
    TupReplaceSrc(owner, use, v);
    return owner;
}

// 10b6fdb0 (also MovingTreeKilledBetween, folded): does anything between `a` and `b` write what the tree `root` reads?
__declspec(noinline) int __fastcall TreeKilledBetween(TUPLE* root, TUPLE* a, TUPLE* b)
{
    TUPLE* l;
    if ((K(root) == TK_CALL || K(root) == TK_INTRINSIC) && CallKilledBetween(a, b))
        return 1;
    for (l = SRC(root); l; l = NEXT(l)) {
        int r;
        if (ISSL(l) && LSYM(l)->def)
            r = TreeKilledBetween(LSYM(l)->def, a, b);
        else if (K(l) == TK_SYM || K(l) == TK_INDIR)
            r = KilledBetween(l, a, b);
        else
            continue;
        if (r)
            return 1;
    }
    return 0;
}
__declspec(noinline) int __fastcall MovingTreeKilledBetween(TUPLE* root, TUPLE* a, TUPLE* b)
{
    TUPLE* l;
    if ((K(root) == TK_CALL || K(root) == TK_INTRINSIC) && CallKilledBetween(a, b))
        return 1;
    for (l = SRC(root); l; l = NEXT(l)) {
        int r;
        if (ISSL(l) && LSYM(l)->def)
            r = MovingTreeKilledBetween(LSYM(l)->def, a, b);
        else if (K(l) == TK_SYM || K(l) == TK_INDIR)
            r = KilledBetween(l, a, b);
        else
            continue;
        if (r)
            return 1;
    }
    return 0;
}

// 10b6fe30: does any real instruction between a and b (other than OPARGs) write what the leaf reads?
int __fastcall KilledBetween(TUPLE* leaf, TUPLE* a, TUPLE* b)
{
    TUPLE* t;
    for (t = NEXT(a); t != b; t = NEXT(t))
        if ((TFL(t) & 1) && OPC(t) != OPARG && InstrKills(leaf, t))
            return 1;
    return 0;
}

// 10b6fe80: can the instruction `ins` change the value of the leaf (a variable or a memory reference)?
int __fastcall InstrKills(TUPLE* leaf, TUPLE* ins)
{
    TUPLE* d;
    if (K(leaf) == TK_SYM) {
        SYM* s = LSYM(leaf);
        if ((K(ins) == TK_INTRINSIC || (K(ins) == TK_CALL && TupQueryCallSideEffect(ins))) &&
            ((s->fl5 & 2) || !SymIsAutoish(s)))
            return 1;
        for (d = IFLD(ins, TUPLE*, 0x2c); d; d = NEXT(d)) {
            if (K(d) == TK_SYM) {
                SYM* x = LSYM(d);
                if (x->base == s->base) {
                    if (x == s)
                        return 1;
                    if (x->offset < s->size + s->offset && s->offset < x->offset + x->size)
                        return 1;
                }
            } else if (K(d) == TK_INDIR) {
                if (s->fl5 & 2)
                    return 1;
                if (!SymIsAutoish(s))
                    return 1;
            }
        }
        return 0;
    }
    if (K(ins) == TK_INTRINSIC)
        return 1;
    if (K(ins) == TK_CALL && TupQueryCallSideEffect(ins))
        return 1;
    for (d = IFLD(ins, TUPLE*, 0x2c); d; d = NEXT(d)) {
        if (K(d) == TK_SYM) {
            if ((LSYM(d)->fl5 & 2) || !SymIsAutoish(LSYM(d)))
                return 1;
        } else if (K(d) == TK_INDIR)
            return 1;
    }
    return 0;
}

// 10b6ff90: InstrKills against everything the tree under `leaf`'s defining tuple reads
int __fastcall RecursiveInstrKills(TUPLE* ins, TUPLE* leaf)
{
    TUPLE* def = LSYM(leaf)->def;
    TUPLE* l;
    if (K(def) == TK_CALL || K(def) == TK_INTRINSIC) {
        if (K(ins) == TK_CALL || K(ins) == TK_INTRINSIC)
            return 1;
        for (l = IFLD(ins, TUPLE*, 0x2c); l; l = NEXT(l)) {
            if (K(l) == TK_SYM) {
                if ((LSYM(l)->fl5 & 2) || !SymIsAutoish(LSYM(l)))
                    return 1;
            } else if (K(l) == TK_INDIR)
                return 1;
        }
    }
    for (l = SRC(def); l; l = NEXT(l)) {
        int r;
        if (ISSL(l) && LSYM(l)->def)
            r = RecursiveInstrKills(ins, l);
        else if (K(l) == TK_SYM || K(l) == TK_INDIR)
            r = InstrKills(l, ins);
        else
            continue;
        if (r)
            return 1;
    }
    return 0;
}
// 10b70040: does any real instruction between a and b write or read the leaf?
int __fastcall KilledOrRefdBetween(TUPLE* leaf, TUPLE* a, TUPLE* b)
{
    TUPLE* t;
    for (t = NEXT(a); t != b; t = NEXT(t))
        if ((TFL(t) & 1) && InstrKillsOrRefs(leaf, t))
            return 1;
    return 0;
}

// 10b70080: can ins read or write the leaf (a variable, or any memory when the leaf is not a variable)?
int __fastcall InstrKillsOrRefs(TUPLE* ins, TUPLE* leaf)
{
    int pass;
    TUPLE* l;
    if (K(ins) == TK_SYM) {
        SYM* s = LSYM(ins);
        if ((K(leaf) == TK_CALL || K(leaf) == TK_INTRINSIC) && !(!(s->fl5 & 2) && SymIsAutoish(s)))
            return 1;
        for (pass = 0; pass < 2; pass++) {
            for (l = pass == 0 ? IFLD(leaf, TUPLE*, 0x2c) : SRC(leaf); l; l = NEXT(l)) {
                if (K(l) == TK_SYM) {
                    SYM* x = LSYM(l);
                    if (x->base == s->base) {
                        if (x == s)
                            return 1;
                        if (x->offset < s->size + s->offset && s->offset < x->offset + x->size)
                            return 1;
                    }
                } else if (K(l) == TK_INDIR) {
                    if (s->fl5 & 2)
                        return 1;
                    if (!SymIsAutoish(s))
                        return 1;
                }
            }
        }
        return 0;
    }
    if (K(leaf) != TK_CALL && K(leaf) != TK_INTRINSIC) {
        for (pass = 0; pass < 2; pass++) {
            for (l = pass == 0 ? IFLD(leaf, TUPLE*, 0x2c) : SRC(leaf); l; l = NEXT(l)) {
                if (K(l) == TK_SYM) {
                    if ((LSYM(l)->fl5 & 2) || !SymIsAutoish(LSYM(l)))
                        return 1;
                } else if (K(l) == TK_INDIR)
                    return 1;
            }
        }
        return 0;
    }
    return 1;
}

// 10b701a0: is there a call/intrinsic, or a write to memory, among the real instructions between a and b?
int __fastcall CallKilledBetween(TUPLE* a, TUPLE* b)
{
    TUPLE* t;
    for (t = NEXT(a); t != b; t = NEXT(t)) {
        if (TFL(t) & 1) {
            int pass;
            TUPLE* l;
            if (K(t) == TK_CALL || K(t) == TK_INTRINSIC)
                return 1;
            if (K(t) == TK_PRAGMA - 2 && OPC(t) == 0x2f1 && IFLD(IFLD(t, TUPLE*, 0x20), int, 4) == 0x10)
                return 1;
            for (pass = 0; pass < 2; pass++)
                for (l = pass == 0 ? IFLD(t, TUPLE*, 0x2c) : SRC(t); l; l = NEXT(l)) {
                    if (K(l) == TK_SYM) {
                        if ((LSYM(l)->fl5 & 2) || !SymIsAutoish(LSYM(l)))
                            return 1;
                    } else if (K(l) == TK_INDIR)
                        return 1;
                }
        }
    }
    return 0;
}

// 10b70240: move the block-end pragmas (0x2fb) of the inlined body to the end of the caller's pragma list
void __fastcall MoveBlkends(TUPLE* t, TUPLE* to, FUNC* f)
{
    TUPLE* tail = (TUPLE*)SduTreeRoot(to);
    TUPLE* u = t;
    while (OPC(u) != 0x2f5) {
        TUPLE* nx = NEXT(u);
        if (OPC(u) == 0x2fb) {
            if (TPREV(u)) NEXT(TPREV(u)) = NEXT(u);
            if (NEXT(u)) TPREV(NEXT(u)) = TPREV(u);
            NEXT(u) = 0;
            TPREV(u) = 0;
            NEXT(u) = NEXT(tail);
            NEXT(tail) = u;
            TPREV(u) = tail;
            TPREV(NEXT(u)) = u;
            tail = u;
        }
        u = nx;
    }
}

// 10b702b0: how many of the call's actuals are addresses (data address, constant or code address) that may replace the
// formal outright? Records each candidate on its formal symbol (SYM+0x30 = the actual) or clears it.
int __fastcall NumActualAddresses(FUNC* inl, TUPLE* call, SSR_FUNC* entry)
{
    int n = 0;
    TUPLE *a, *f;
    if (IFLD(inl, u8, 0xac) & 0x10)
        return 0;
    if (IFLD(inl, void*, 4) != 0) {
        a = SRC(call);
        // the hidden-return-value operand comes first: skip to the first OPARG
        while (a && !(((1u << K(a)) & 6) != 0 && LSYM(a)->def != 0 &&
                      (OPC(LSYM(a)->def) == 0x28a || OPC(LSYM(a)->def) == 0x29d)))
            a = NEXT(a);
        {
            TUPLE* v = SRC(LSYM(a)->def);
            if (K(v) == TK_DATAADDR)
                IFLD(RETFORMAL(inl), TUPLE*, 0x30) = v;
        }
        a = NEXT(a);
    } else
        a = SRC(call);
    for (f = IFLD(entry, TUPLE*, 0x24); a; a = NEXT(a)) {
        if (((1u << K(a)) & 6) && LSYM(a)->def &&
            (OPC(LSYM(a)->def) == 0x28a || OPC(LSYM(a)->def) == 0x29d)) {
            TUPLE* v = SRC(LSYM(a)->def);
            SYM* fs = LSYM(f);
            if (((1u << K(v)) & 0x18) == 0 && !(K(v) == TK_ICONST))
                IFLD(fs, TUPLE*, 0x30) = 0;
            else if (Wvm_flag == 0 || K(v) != TK_CODEADDR || !(IFLD(LSYM(v), u8, 0x20) & 0x40)) {
                n++;
                IFLD(fs, TUPLE*, 0x30) = v;
            } else
                IFLD(fs, TUPLE*, 0x30) = 0;
            f = NEXT(f);
        }
    }
    return n;
}

// 10b703d0: walk the inlinee body and drop (clear SYM+0x30 of, and count off) every formal whose address-actual cannot
// be substituted: it is written, has its address taken, or is used at a different type
int __fastcall NumCanSubstituteActualAddresses(TUPLE* body, int n)
{
    TUPLE* t;
    for (t = NEXT(body); t; t = NEXT(t)) {
        if (TFL(t) & 1) {
            TUPLE* l;
            for (l = IFLD(t, TUPLE*, 0x28); l; l = NEXT(l)) {
                SYM* b = 0;
                TUPLE* c = 0;
                if (K(l) == TK_DATAADDR && LSYM(l)->kind == SK_PARAM && IFLD(LSYM(l)->base, TUPLE*, 0x30)) {
                    IFLD(LSYM(l)->base, TUPLE*, 0x30) = 0;
                    n--;
                }
                if (!(((1u << K(l)) & 0x7e) && (IFLD(l, u8, 0x14) & 0x40))) {
                    if ((IFLD(l, u8, 0x14) & 0x20) && LSYM(l)->kind == SK_PARAM) {
                        b = LSYM(l)->base;
                        if (IFLD(b, TUPLE*, 0x30) && K(IFLD(b, TUPLE*, 0x30)) == TK_CODEADDR) {
                            IFLD(b, TUPLE*, 0x30) = 0;
                            n--;
                        }
                    }
                } else {
                    if (K(l) == TK_SYM && LSYM(l)->kind == SK_PARAM) {
                        b = LSYM(l)->base;
                        c = IFLD(b, TUPLE*, 0x30);
                    } else if (K(l) == TK_INDIR && LSYM(IFLD(l, TUPLE*, 0x2c))->kind == SK_PARAM) {
                        b = LSYM(IFLD(l, TUPLE*, 0x2c))->base;
                        c = IFLD(b, TUPLE*, 0x30);
                    }
                    if (c) {
                        IFLD(b, TUPLE*, 0x30) = 0;
                        n--;
                    }
                }
                if (K(l) == TK_SYM && LSYM(l)->kind == SK_PARAM) {
                    c = IFLD(LSYM(l)->base, TUPLE*, 0x30);
                    if (c && TTY(l) != TTY(c)) {
                        IFLD(LSYM(l)->base, TUPLE*, 0x30) = 0;
                        n--;
                    }
                }
            }
            if (OPC(t) != OPCMP) {
                for (l = IFLD(t, TUPLE*, 0x2c); l; l = NEXT(l))
                    if (K(l) == TK_SYM && LSYM(l)->kind == SK_PARAM && IFLD(LSYM(l)->base, TUPLE*, 0x30)) {
                        IFLD(LSYM(l)->base, TUPLE*, 0x30) = 0;
                        n--;
                    }
            }
        }
    }
    return n;
}

// 10b70520: replace the uses of each formal by the address/constant recorded on it (SYM+0x30), through the inlinee body
void __fastcall SubstituteActualAddresses(TUPLE* t, int weight)
{
    for (t = NEXT(t); t; t = NEXT(t)) {
        TUPLE *l, *nx;
        if (!(TFL(t) & 1))
            continue;
        if (OPC(t) == OPPUSHSTATE) {
            SubstituteActualAddresses(PUSHBODY(t), weight);
            continue;
        }
        if (OPC(t) == 0x2ef) {
            SubstituteActualAddresses(IFLD(t, TUPLE*, 0x30), weight);
            continue;
        }
        for (l = IFLD(t, TUPLE*, 0x28); l; l = nx) {
            TUPLE* v;
            nx = NEXT(l);
            if (!(K(l) == TK_SYM && LSYM(l)->kind == SK_PARAM && (v = IFLD(LSYM(l)->base, TUPLE*, 0x30)) != 0))
                continue;
            if (K(v) == TK_DATAADDR) {
                SYM* b = LSYM(v)->base;
                if (IFLD(b, int, 0x40) == 0 || IFLD(b, int, 0x40) > weight)
                    IFLD(b, int, 0x40) = weight;
                if (b->ssr && (IFLD(b->ssr, u32, 0x37) & 0x100000))
                    IFLD(b->ssr, u32, 0x37) &= ~0x100000;
            }
            if (IFLD(l, u8, 0x14) & 0x20) {
                if (((1u << (K(v) & 0x1f)) & 0x18) == 0) {
                    TUPLE* tmp = TupMakeTmpUnary(0x28d, TTY(v), v, TupInsertBefore, t);
                    TupReplaceSrc(t, l, IFLD(tmp, TUPLE*, 0x2c));
                } else {
                    TUPLE* mr = 0;
                    TUPLE* ref = TupFindMemRef(t, l, &mr);
                    unsigned op = SymIsAutoish(LSYM(v)) ? 0x27a : 0x27b;
                    TUPLE* nl = TupMakeSym(op, TTY(ref), SymMakeEquiv(LSYM(v), TTY(ref), TTY(ref) & 0xfff, 0));
                    IFLD(nl, u8, 0x14) = (IFLD(nl, u8, 0x14) & ~0x40) | ((u8)TupHasVolatile(ref) << 6);
                    (mr != IFLD(t, TUPLE*, 0x2c) ? TupReplaceSrc : TupReplaceDst)(t, ref, nl);
                }
            } else {
                if (PogoFlag == 2 && K(t) == TK_CALL && K(v) == TK_CODEADDR)
                    IFLD(IFLD(t, u8*, 0x20), u8, 0x4a) |= 4;
                TupReplaceSrc(t, l, v);
            }
            if (PogoFlag == 2 && K(v) == TK_ICONST && OPC(t) == OPCMP) {
                TUPLE* c = TupFindUseSym(t, IFLD(IFLD(t, TUPLE*, 0x2c), SYM*, 0x18), 0);
                if (K(c) == 0x12 && (IFLD(c, int, 0x30) != 0 || OPC(c) == 0x2c6 ||
                                     (OPC(c) > 0x315 && OPC(c) < 0x477 && OPC(c) != 0x381 && OPC(c) != 0x399 &&
                                      OPC(c) != 0x408 && OPC(c) != 0x409)) &&
                    (IFLD(IFLD(c, char*, 0x20), u8, 0x38) & 1))
                    IFLD(IFLD(c, char*, 0x20), u16, 0x16) |= 0x1000;
            }
        }
    }
}

// 10b70780: is the asm block `t` followed (ignoring pragmas) by the exit tuple, so that its eax is the return value?
int __fastcall AsmReachesExit(TUPLE* t)
{
    TUPLE* p = NEXT(t);
    if (K(p) == 0x19)
        goto yes;
    do {
        if (p == t)
            goto no;
        if (TFL(p) & 1) {
            if (OPC(p) == 0x2c0)
                p = IFLD(IFLD(SRC(p), char*, 0x18), TUPLE*, 0x33);
            else if (K(p) != 0x15 || OPC(p) != 0x2f1 || PogoFlag != 2)
                goto no;
        }
        p = NEXT(p);
    } while (K(p) != 0x19);
    goto yes;
no:
    return 0;
yes:
    return 1;
}

// 10b707e0: mark the symbols an asm block (or any tuple list) takes the address of as address-taken
static __forceinline void MarkAsmAliasEquiv(SYM* s, int mask)
{
    SYM* b = s->base;
    if (b->equivNext == 0)
        s->fl5 |= mask;
    else
        for (; b; b = b->equivNext)
            b->fl5 |= mask;
}
void __fastcall FlagAsmAliasedVars(TUPLE* t)
{
    for (; t; t = NEXT(t)) {
        TUPLE* l;
        if (!(TFL(t) & 1))
            continue;
        for (l = SRC(t); l; l = NEXT(l)) {
            if ((u8)(K(l) - 5) < 2 && IFLD(l, SYM*, 0x24) != 0) {
                SYM* s = IFLD(l, SYM*, 0x24);
                MarkAsmAliasEquiv(s, 2);
            } else if (K(l) == TK_DATAADDR) {
                MarkAsmAliasEquiv(LSYM(l), 2);
            }
        }
    }
}

// 10b70870: would the inlinee's body cost more tuples than the caller's budget allows once its compares fold away?
// (budget = (number of actuals + 2 + speed) * InliningVolume, +2 volumes for a function with eh and a try; calls and
// intrinsics count 2, a compare of a formal against a constant that the actual decides is skipped with its arm)
int __fastcall InlineeIsTooBig(TUPLE* call, FUNC* inl, SSR_FUNC* entry)
{
    int nact = 0, limit, cost = 0, tryAdj = 0;
    TUPLE *a0 = SRC(call), *a, *t;
    for (a = a0; a; a = NEXT(a))
        if (((1u << K(a)) & 6) && LSYM(a)->def)
            nact++;
    limit = (nact + 2) * InliningVolume;
    if (Speed)
        limit += InliningVolume;
    if ((IFLD(Function, u32, 0xac) & 0x140000) && (IFLD(Function, u32, 0xac) & 8)) {
        limit += InliningVolume * 2;
        tryAdj = 1;
    }
    t = FIRSTT(inl);
    if (t != 0) do {
        switch (K(t)) {
        case 0xd:                                           // a compare-and-branch
            cost++;
            if (OPC(t) == OPCMP) {
                TUPLE* s = IFLD(t, TUPLE*, 0x28);
                if (K(s) == TK_SYM && LSYM(s)->kind == SK_PARAM && K(NEXT(s)) == TK_ICONST &&
                    OPC(NEXT(t)) == 0x2bf && LSYM(s)->base->equivNext == 0) {
                    TUPLE* act = a0;
                    TUPLE* fl = IFLD(entry, TUPLE*, 0x24);
                    if (IFLD(inl, int, 4) != 0)
                        act = NEXT(a0);
                    for (; act; act = NEXT(act)) {
                        while (((1u << K(act)) & 6) && LSYM(act)->def && ISARGOP(OPC(LSYM(act)->def))) {
                            if (LSYM(fl) == LSYM(s)) {
                                TUPLE* v = SRC(LSYM(act)->def);
                                if (K(v) == TK_ICONST && TTY(v) == TTY(t) &&
                                    GoptIntCmpEval(v->u.icon.value,
                                                   NEXT(s)->u.icon.value, TTY(t) & 0xfff,
                                                   (TTY(t) & 0xf000) == 0x1000, TTY(NEXT(t)) & 0xf) != 0) {
                                    // folded: skip to the end of the taken arm
                                    TUPLE* tl = IFLD(IFLD(IFLD(NEXT(t), char*, 0x28), char*, 0x18), TUPLE*, 0x33);
                                    TUPLE* lab = IFLD(IFLD(NEXT(t), TUPLE*, 0x28), TUPLE*, 0x2c);
                                    for (; lab; lab = NEXT(lab))
                                        if (lab == tl) {
                                            t = lab;
                                            break;
                                        }
                                }
                                goto next;
                            }
                            act = NEXT(act);
                            fl = NEXT(fl);
                            if (!act)
                                goto next;
                        }
                    }
                }
            }
            break;
        case TK_CALL:
            if (tryAdj) {
                limit -= InliningVolume * 2;
                tryAdj = 0;
            }
            /* fall through */
        case TK_INTRINSIC:
            cost += 2;
            break;
        }
    next:
        if (cost > limit)
            return 1;
        t = NEXT(t);
    } while (t != 0);
    return 0;
}

// 10b70ad0: the most real tuples in any one (non-nested) loop of f, or MaxLoopSize + 1 as soon as one exceeds it
unsigned char __fastcall InlGetMaxLoopSize(FUNC* f)
{
    char* lp;
    unsigned char best = 0;
    for (lp = IFLD(f, char*, 0xc); lp; lp = IFLD(lp, char*, 0)) {
        if (IFLD(lp, int, 8) == 0) {
            char* b = IFLD(lp, char*, 0x14);
            unsigned char n = 0;
            while (b != *IFLD(lp, char**, 0x18)) {
                TUPLE* t;
                for (t = NEXT(IFLD(b, TUPLE*, 0x1c)); t != IFLD(b, TUPLE*, 0x20); t = NEXT(t))
                    if ((TFL(t) & 1) && (u8)++n > InlMaxLoopSizeAllowedUsr)
                        return InlMaxLoopSizeAllowedUsr + 1;
                b = IFLD(b, char*, 0);
            }
            if ((u8)n > best)
                best = (u8)n;
        }
    }
    return best;
}

// 10b70b50: record on the function's call-graph node what callers need to cost an inline of it: its size, the
// parameter compares (PARAMCMP table), whether it is straight-line, has a loop, the loop share, register pressure
void __fastcall InlCollectInfo(FUNC* f)
{
    int hasSideEffect = 0;
    SSR_FUNC* e;
    if (PogoFlag == 1)
        PogoCgInlBenefit(f);
    else {
        int skip = 0;
        if (BottomOpt) {
            CGNODE* cg = f->entry->cg;
            if (cg && (f->entry == cg->entry || (PogoMasterFlag == 1 && EN_MASTER(f->entry) == cg->entry)) &&
                (CGN_FLAGS(cg) & 0x400))
                skip = 1;
        }
        if (!skip && MscCheckNoReturnBlock((BLOCK*)f->fg->g.last) != 0) {
            IFLD(f->entry, u32, 0x20) |= 0x80;
            WrnNoReturn(f);
        }
    }
    e = f->entry;
    if ((IFLD(e, u32, 0x50) & 0x40) && Globopt_flag && e->cg && ((IFLD(e, u32, 0x50) & 2) || NoCodeGenPass) &&
        !(IFLD(e, u32, 0x50) & 0x10)) {
        TUPLE* ent;
        TUPLE* l;
        CGNODE* cg = e->cg;
        PARAMCMP* tab;
        unsigned short ncmp = 0, nsub = 0;
        unsigned sz, loopMax;
        GRNODE* b;
        for (ent = FIRSTT(f); ent && K(ent) != TK_ENTRY; ent = NEXT(ent))
            ;
        InlFuncSize = 0;
        for (l = IFLD(ent, TUPLE*, 0x24); l; l = NEXT(l))
            IFLD(LSYM(l)->base, u32, 0x34) &= ~1u;
        FgFreeDomInfoGraph(f->fg);
        FgNumberBlocksHelper(f->fg, f->entry, 1);
        FgFindDominatorsGraph(f->fg);
        FgFindDominatedGraph(f->fg);
        for (b = f->fg->g.first; b; b = b->next)
            b->flags &= ~1u;
        InlCollectBlockCmpInfo(f, (BLOCK*)f->fg->g.first, ent, &tab, &ncmp, &nsub, (unsigned*)&hasSideEffect);
        sz = InlFuncSize;
        IFLD(cg, PARAMCMP*, 0x20) = tab;
        IFLD(cg, u32, 0x7a) = (int)sz < 1 ? 1 : sz;
        IFLD(cg, u16, 0xa8) = ncmp;
        IFLD(cg, u16, 0xaa) = nsub;
        CGN_FLAGS(cg) = (CGN_FLAGS(cg) & ~0x80u) | ((hasSideEffect == 0) << 7);
        CGN_FLAGS(cg) = (CGN_FLAGS(cg) & ~0x40u) | ((IFLD(f, void*, 0xc) != 0) << 6);
        loopMax = InlGetMaxLoopSize(f);
        IFLD(cg, u8, 0xaf) = loopMax == 0 ? 0 : (u8)((loopMax * 0xfe) / sz) + 1;
        InlFixRelativeCmpSize(tab, ncmp, sz);
        IFLD(cg, u16, 0xac) = IFLD(cg, u16, 0xac) == 0 ? 0 : (u16)((IFLD(cg, u16, 0xac) * 0xfffe) / sz) + 1;
        if (IFLD(Module, u8, 0x454) & 0x80) {
            IFLD(cg, u8, 0xb0) = WvmComputeRegisterPressure(f, 0);
            IFLD(cg, u8, 0xb1) = WvmComputeMaxLifeTimes(f);
            WvmCollectDirectSubstCandidates(f);
        }
        freemem(0);
        FgFreeDomInfoGraph(f->fg);
        LgFreeReachInfoGraph(f->fg);
    }
}

// 10b70de0: walk the blocks reachable from `bb` recording every "compare a formal against a constant" (and each case
// of a switch on a formal) with the size of the code under each arm, as a PARAMCMP tree. Returns the size seen.
// *tab = new table (or 0), *cnt = number of entries, *subCnt accumulates nested entries, *sideEffect set on stores/calls
unsigned __fastcall InlCollectBlockCmpInfo(FUNC* f, BLOCK* bb, TUPLE* ent, PARAMCMP** tab, unsigned short* cnt,
                                           unsigned short* subCnt, unsigned* sideEffect)
{
    unsigned size = 0;
    int n = 0;
    PARAMCMPLIST* list = 0;
    BLOCK* b;
    FBVITER it;
    int bn;
    // mark bb in its own reach set so FbvNextEx visits it first
    {
        u32* w = (u32*)(**IFLD(bb, u32**, 0x164) + (IFLD(bb, u32, 0x178) >> 6) * 8);
        u32 bit = IFLD(bb, u32, 0x178) & 0x3f;
        u32* masks = (u32*)BIT_masks;
        w[0] |= masks[bit * 2];
        w[1] |= masks[bit * 2 + 1];
    }
    b = bb;                             // the search for each block starts at the one before it
    for (bn = FbvNextEx(IFLD(bb, FBV*, 0x164), &it); bn != -1; bn = FbvNextEx(IFLD(bb, FBV*, 0x164), &it)) {
        TUPLE* t;
        b = (BLOCK*)FgFindBlock2(bn, b);
        if (IFLD(b, u32, 0x18) & 1)
            continue;
        IFLD(b, u32, 0x18) |= 1;
        for (t = NEXT(IFLD(b, TUPLE*, 0x1c)); t != IFLD(b, TUPLE*, 0x20); t = NEXT(t)) {
            if (!(TFL(t) & 1))
                continue;
            if (OPC(t) == OPCMP) {
                // formal <cc> constant (either operand order) with a following branch
                SYM* param = 0;
                int inv = 0, isConst = 0, sideSet = 0;
                TUPLE *lhs = SRC(t), *c = 0;
                if (ISSL(lhs) && InlParamBasedLeafHelper(lhs, t, &param, &sideSet) && param) {
                    c = NEXT(lhs);
                } else if (ISSL(NEXT(lhs)) && InlParamBasedLeafHelper(NEXT(lhs), t, &param, &sideSet) && param) {
                    c = lhs;
                    inv = 1;
                }
                if (c && param && !(IFLD(param->base, u8, 0x34) & 1)) {
                    int pn;
                    PARAMCMPLIST* node;
                    TUPLE* br;
                    if (K(c) == TK_ICONST)
                        isConst = 1;
                    else if (!(ISSL(c) && LSYM(c)->kind == SK_PARAM && !(IFLD(LSYM(c)->base, u8, 0x34) & 1)))
                        goto after;
                    pn = InlGetSymParamNumber(ent, param);
                    if (pn != -1) {
                        br = TupFindUseSym(t, IFLD(IFLD(t, TUPLE*, 0x2c), SYM*, 0x18), 0);
                        n++;
                        node = (PARAMCMPLIST*)getmem(7, 0x2d);
                        IFLD(node, void*, 0) = list;
                        IFLD(node, u8, 0x1a) = pn;
                        IFLD(node, u8, 0x19) = (IFLD(node, u8, 0x19) & ~2) | (((TTY(t) & 0xf000) == 0x1000) << 1);
                        list = node;
                        if (isConst) {
                            IFLD(node, u8, 0x19) |= 1;
                            IFLD(node, u32, 0x1b) = (u32)c->u.icon.value;
                        } else
                            IFLD(node, u8, 0x1b) = InlGetParamNumber(c, ent);
                        if (K(br) == 0x11) {
                            IFLD(node, u8, 0x18) = IFLD(br, u8, 0x30);
                            IFLD(node, u16, 0x29) = IFLD(node, u16, 0x27) = (u16)IC(28);
                        } else {
                            BLOCK* tgt;
                            IFLD(node, u8, 0x18) = TTY(br) & 0xf;
                            IFLD(node, TUPLE*, 4) = IFLD(IFLD(IFLD(br, TUPLE*, 0x28), char*, 0x18), TUPLE*, 0x33);
                            if (PogoFlag == 1) {
                                char* pi = IFLD(br, char*, 0x20);
                                IFLD(node, u32, 0x1f) = IFLD(pi, u32, 8);
                                IFLD(node, u32, 0x23) = IFLD(pi, u8, 0x14);
                                IFLD(pi, u16, 0x16) |= 0x800;
                            }
                            tgt = IFLD(IFLD(node, TUPLE*, 4), BLOCK*, 0x20);
                            if (IFLD(b, int, 0x178) < IFLD(tgt, int, 0x178)) {
                                int s1, s2;
                                if (IFLD(b, u16, 0x17e) != 0) {
                                    IFLD(node, u8, 0x19) |= 8;
                                    if (IFLD(b, u16, 0x17e) > 1)
                                        IFLD(node, u8, 0x19) |= 4;
                                }
                                s1 = InlCollectBlockCmpInfo(f, IFLD(IFLD(t, TUPLE*, 0x20), BLOCK*, 0), ent,
                                                            (PARAMCMP**)((char*)node + 0x33), (u16*)((char*)node + 0x2d), subCnt, sideEffect);
                                size += s1;
                                IFLD(node, u16, 0x29) = (u16)s1 + (u16)IC(27);
                                {
                                    TUPLE* pv = TupFindPrevInstr(t);
                                    if (pv == 0 || TupHasFallThrough(pv) == 0) {
                                        s2 = InlCollectBlockCmpInfo(f, tgt, ent, (PARAMCMP**)((char*)node + 0x2f),
                                                                    (u16*)((char*)node + 0x2b), subCnt, sideEffect);
                                        size += s2;
                                        IFLD(node, u16, 0x27) = (u16)s2 + (u16)IC(27);
                                    } else
                                        IFLD(node, u16, 0x27) = 2;
                                }
                                if (!sideSet) {
                                    u16 m = IFLD(node, u16, 0x27);
                                    if (IFLD(node, u16, 0x29) <= m)
                                        m = IFLD(node, u16, 0x29);
                                    IFLD(node, u16, 0x27) = m;
                                    IFLD(node, u16, 0x29) = m;
                                }
                            } else {
                                IFLD(node, u8, 0x19) |= 4;
                                IFLD(node, u16, 0x29) = IFLD(node, u16, 0x27) = (u16)IC(27);
                            }
                        }
                        if (inv)
                            IFLD(node, u8, 0x18) = TupCCInverse[IFLD(node, u8, 0x18)];
                    }
                }
            } else if (OPC(t) == 0x2c9) {
                // a switch on a formal: one entry per case value, chained through the "true" arm
                TUPLE* sel = IFLD(t, TUPLE*, 0x28);
                int base = 0, pn;
                if (((1u << (K(sel) & 0x1f)) & 6) && LSYM(sel)->kind == SK_TMP && LSYM(sel)->def == 0) {
                    TUPLE* d = TupFindDefSym(sel, LSYM(sel), &sel);
                    TUPLE* v = d ? IFLD(d, TUPLE*, 0x28) : 0;
                    if (v && K(v) == 5) {
                        sel = IFLD(v, TUPLE*, 0x2c);
                        base = (int)IFLD(v, TUPLE*, 0x28);
                    }
                }
                if (sel && ((1u << (K(sel) & 0x1f)) & 6) && LSYM(sel)->kind == SK_PARAM &&
                    (pn = InlGetParamNumber(sel, ent)) != -1) {
                    TUPLE* c;
                    PARAMCMPLIST *prev = 0, *node = 0;
                    unsigned last = 0;
                    for (c = IFLD(t, TUPLE*, 0x34); c; c = NEXT(c)) {
                        unsigned v = IFLD(c, unsigned, 0xc), hi = IFLD(c, unsigned, 0x10);
                        int rel = v - base;
                        for (;;) {
                            node = (PARAMCMPLIST*)getmem(7, 0x2d);
                            if (v == IFLD(c, unsigned, 0xc)) {
                                last = InlCollectBlockCmpInfo(f, IFLD(IFLD(c, TUPLE*, 0x14), BLOCK*, 0x20), ent,
                                                              (PARAMCMP**)((char*)node + 0x2f), (u16*)((char*)node + 0x2b), subCnt, sideEffect);
                                size += last;
                            }
                            IFLD(node, u8, 0x19) |= 3;
                            IFLD(node, int, 0x1b) = rel;
                            IFLD(node, u16, 0x27) = 0;
                            IFLD(node, u16, 0x29) = (u16)last;
                            IFLD(node, u8, 0x18) = 1;
                            IFLD(node, u8, 0x1a) = pn;
                            if (prev == 0) {
                                n++;
                                IFLD(node, void*, 0) = list;
                                list = node;
                            } else {
                                IFLD(prev, void*, 0x10) = node;
                                IFLD(prev, u16, 0x16) = 1;
                                (*subCnt)++;
                            }
                            if (hi <= v)
                                break;
                            v++;
                            rel++;
                            prev = node;
                        }
                        prev = node;
                    }
                }
            } else {
                TUPLE* d = IFLD(t, TUPLE*, 0x2c);
                if (d && ((1u << (K(d) & 0x1f)) & 6) && LSYM(d)->kind == SK_PARAM)
                    IFLD(LSYM(d)->base, u32, 0x34) |= 1;
            }
        after:
            if (K(t) == TK_CALL && ISSL(SRC(t)) && LSYM(SRC(t))->kind == SK_PARAM)
                IFLD(IFLD(IFLD(Function, SSR_FUNC*, 0), char*, 0x88), u8, 0xae)++;
        }
        // size accounting for every real tuple
        for (t = NEXT(IFLD(b, TUPLE*, 0x1c)); t != IFLD(b, TUPLE*, 0x20); t = NEXT(t)) {
            if (TFL(t) & 1) {
                if (!(K(t) == 0x10 && NEXT(t) && K(NEXT(t)) == 0x12)) {
                    size++;
                    InlFuncSize++;
                }
                if (K(t) == 0x12 || K(t) == 0x14 || (K(t) == TK_CALL && TupQueryCallSideEffect(t)))
                    *sideEffect = 1;
                if (Function->fg->g.first == (GRNODE*)bb) {   // top-level scan only
                    if (size >= 0x1c2) {
                        *tab = 0;
                        *cnt = 0;
                        InlFuncSize = 9000;
                        return 0;
                    }
                }
            }
        }
    }
    if (n > 0)
        *tab = InlNewParamCmpTable(list, n);
    else
        *tab = 0;
    *cnt = (short)n;
    *subCnt += (short)n;
    return size;
}

// 10b71690: flatten the PARAMCMPLIST chain (and its true/false sub-chains) into one PARAMCMP array of n entries
PARAMCMP* __fastcall InlNewParamCmpTable(PARAMCMPLIST* l, unsigned short n)
{
    PARAMCMP* t = (PARAMCMP*)getmem(NoCodeGenPass ? 0x11 : 4, n * sizeof(PARAMCMP));
    unsigned i;
    for (i = 0; i < n; i++, l = IFLD(l, PARAMCMPLIST*, 0)) {
        memcpy(&t[i], (char*)l + 0x18, 0x1f);
        if (IFLD(l, void*, 0x10)) {
            t[i].pB = InlNewParamCmpTable(IFLD(l, PARAMCMPLIST*, 0x10), IFLD(l, u16, 0x16));
            t[i].nB = IFLD(l, u16, 0x16);
        }
        if (IFLD(l, void*, 0xc)) {
            t[i].pA = InlNewParamCmpTable(IFLD(l, PARAMCMPLIST*, 0xc), IFLD(l, u16, 0x14));
            t[i].nA = IFLD(l, u16, 0x14);
        }
    }
    return t;
}

// 10b71730: is the leaf a function of one formal parameter and constants? *param = that formal; *single = 1 when this
// call is the one that found it
int __fastcall InlParamBasedLeafHelper(TUPLE* l, TUPLE* ins, SYM** param, int* single)
{
    SYM* s;
    TUPLE* d;
    if (ISSL(l)) {
    *single = 0;
    s = LSYM(l);
    if (s->kind == SK_PARAM) {
        if (*param == 0) {
            *param = s;
            *single = 1;
            return 1;
        }
        return *param == s;
    }
    d = s->def;
    if (d == 0) {
        TUPLE* p = TPREV(ins);
        int guard = 0x7fffffff;
        if (p) {
            while (K(p) != TK_BLOCK) {
                if ((TFL(p) & 1) && (d = TupFindDstSym(p, s)) != 0)
                    goto found;
                if (--guard == 0 || (p = TPREV(p)) == 0)
                    break;
            }
        }
        d = 0;
    }
found:
    if (d) {
        int dummy;
        switch (OPC(d)) {
        case 0x28d: case 0x292: case 0x293:
            return InlParamBasedLeafHelper(SRC(d), d, param, &dummy);
        case 0x2a5: case 0x2a6: case 0x2a7: case 0x2a9: case 0x2aa: case 0x2ab: case 0x2ac: case 0x2ad: case 0x2ae:
        case 0x2b0:
            if (InlParamBasedLeafHelper(SRC(d), d, param, &dummy))
                return InlParamBasedLeafHelper(NEXT(SRC(d)), d, param, &dummy) != 0;
        }
    }
    return 0;
    }
    return K(l) == TK_ICONST || K(l) == TK_FCONST;
}

// 10b71890: InlParamBasedLeafHelper from scratch: 1 only if it found a formal
int __fastcall InlParamBasedSrc(TUPLE* l, TUPLE* ins, SYM** param, int* single)
{
    *param = 0;
    return InlParamBasedLeafHelper(l, ins, param, single) && *param != 0;
}

// 10b718b0: 1-based position of the formal's base among the entry's formals, or -1
int __fastcall InlGetSymParamNumber(TUPLE* ent, SYM* s)
{
    TUPLE* l;
    int i = 1;
    for (l = IFLD(ent, TUPLE*, 0x24); l; l = NEXT(l), i++)
        if (s->base == LSYM(l)->base)
            return i;
    return -1;
}

// 10b718e0: the same for a leaf (the original inlined InlGetSymParamNumber's body here)
int __fastcall InlGetParamNumber(TUPLE* leaf, TUPLE* ent)
{
    SYM* sb = LSYM(leaf)->base;
    TUPLE* l;
    int i = 1;
    for (l = IFLD(ent, TUPLE*, 0x24); l; l = NEXT(l), i++)
        if (sb == LSYM(l)->base)
            return i;
    return -1;
}

// 10b71910: can the dllimport'd function (and, with `deep`, everything it calls) be inlined across the module boundary?
int __fastcall InlCanInlineDllImport(SSR_FUNC* e, int deep)
{
    CGNODE* cg = e->cg;
    if (!(IFLD(e, u32, 0x37) & 0x400))
        return 0;
    if (IFLD(e, u32, 0x50) & 0x2000)
        return 1;
    if (cg && (IFLD(e, u32, 0x50) & 0x40) && !(CGN_FLAGS(cg) & 0x100)) {
        if (!deep) {
            char* c = IFLD(cg, char*, 0x14);
            CGN_FLAGS(cg) = (CGN_FLAGS(cg) & ~0x20u) | 0x10;
            for (; c; c = IFLD(c, char*, 0)) {
                SSR_FUNC* x = (IFLD(c, u8, 0xa) & 1) ? IFLD(c, SSR_FUNC*, 4) : (SSR_FUNC*)symlook(IFLD(c, void*, 4), e->module);
                unsigned ok;
                if (x == 0)
                    break;
                if (IFLD(x, u8, 0x30) == 4) {
                    if (!(IFLD(x, u32, 0x37) & 0x4000) || x->cg == 0 || (CGN_FLAGS(x->cg) & 0x30))
                        break;
                    ok = InlCanInlineDllImport(x, 0);
                } else
                    ok = IFLD(x, u32, 0x37) & 0x400;
                if (!ok)
                    break;
            }
            CGN_FLAGS(cg) &= ~0x30u;
            if (c)
                return 0;
        } else {
            char* c;
            for (c = IFLD(cg, char*, 0xc); c; c = IFLD(c, char*, 0)) {
                if (IFLD(c, u8, 0xc) & 1)
                    return 0;
                if (!InlCanInlineDllImport(IFLD(IFLD(c, CGNODE*, 4), SSR_FUNC*, 4), deep))
                    return 0;
            }
        }
        return 1;
    }
    return 0;
}

// 10b71a20: rescale the saved-size weights of a PARAMCMP tree from tuples to 1/0xfffe of the function size
void __fastcall InlFixRelativeCmpSize(PARAMCMP* t, unsigned long n, unsigned long size)
{
    unsigned long k;
    if (n <= 0)
        return;
    k = n;
    do {
        t->wTrue = t->wTrue == 0 ? 0 : (u16)(((t->wTrue * 0xfffeu) / size) + 1);
        t->wFalse = t->wFalse == 0 ? 0 : (u16)(((t->wFalse * 0xfffeu) / size) + 1);
        InlFixRelativeCmpSize(t->pB, t->nB, size);
        InlFixRelativeCmpSize(t->pA, t->nA, size);
        t++;
    } while (--k != 0);
}

// 10b71aa0: xmm pass: remember on each variable (of the chain `chain`) which inlinee tuples reference it
void __fastcall InlXmmfyCollectInlineeInfo(TUPLE* t, SYM* chain)
{
    TUPLE* l;
    if (!(TFL(t) & 1))
        return;
    for (l = IFLD(t, TUPLE*, 0x28); l; l = NEXT(l)) {
        if (K(l) == TK_SYM) {
            SYM* b = LSYM(l)->base;
            SYM* c;
            for (c = chain; c; c = IFLD(c, SYM*, 0x34))
                if (c == b) {
                    SYMLINK* n = (SYMLINK*)getmem(7, 8);
                    n->key = (u32)t;
                    n->next = IFLD(b, SYMLINK*, 0x3c);
                    IFLD(b, SYMLINK*, 0x3c) = n;
                    break;
                }
        }
    }
}

// 10b71b00: xmm pass: the caller-side variable the OPARG assignment `t` defines joins the chain; returns the new chain head
SYM* __fastcall InlXmmfyCollectInlinerInfo(TUPLE* t, SYM* chain)
{
    TUPLE* d = IFLD(t, TUPLE*, 0x2c);
    SYM* b;
    SYM* c;
    if (K(d) == TK_SYM && ((u16)(TTY(t) >> 12) != 0xd && (u16)(TTY(t) >> 12) != 0xe && (u16)(TTY(t) >> 12) != 0xf) &&
        (b = LSYM(d)->base, b->def == 0) &&
        (b->kind == SK_TMP || b->kind == SK_TMP + 1 || b->kind == SK_TMP + 2 || b->kind == SK_TA)) {
        SYMLINK* n;
        u16 ty;
        for (c = b; (ty = c->ty >> 12, ty != 0xd && ty != 0xe && ty != 0xf); ) {
            c = c->equivNext;
            if (c == 0)
                return chain;
        }
        for (c = chain; c; c = IFLD(c, SYM*, 0x34))
            if (c == b)
                goto have;
        IFLD(b, SYM*, 0x34) = chain;
        IFLD(b, void*, 0x38) = 0;
        IFLD(b, void*, 0x3c) = 0;
        chain = b;
    have:
        n = (SYMLINK*)getmem(7, 8);
        n->key = (u32)t;
        n->next = IFLD(b, SYMLINK*, 0x38);
        IFLD(b, SYMLINK*, 0x38) = n;
    }
    return chain;
}

// 10b71bd0
void __fastcall InlCollectCallRegPres(BLOCK* b, TUPLE* t, unsigned char pres)
{
    if (K(t) == TK_CALL)
        IFLD(t, u16, 0x1c) = pres;
}

// 10b71bf0: the register pressure recorded for the callee of this call (or the default)
unsigned char __fastcall InlGetCalleeRegPres(TUPLE* call)
{
    TUPLE* s = SRC(call);
    SSR_FUNC* e = K(s) == TK_CODEADDR ? (SSR_FUNC*)s->u.sym.u.ssr : (SSR_FUNC*)s->u.sym.u.sym->base->ssr;
    if (e && Globopt_flag && e->cg && ((IFLD(e, u32, 0x50) & 2) || NoCodeGenPass) && !(IFLD(e, u32, 0x50) & 0x10))
        return IFLD(e->cg, u8, 0xb0);
    return InlRPDefault;
}

// 10b71c40
unsigned char __fastcall InlGetCalleeMaxLifeTimes(TUPLE* call)
{
    TUPLE* s = SRC(call);
    SSR_FUNC* e = K(s) == TK_CODEADDR ? (SSR_FUNC*)s->u.sym.u.ssr : (SSR_FUNC*)s->u.sym.u.sym->base->ssr;
    if (e && Globopt_flag && e->cg && ((IFLD(e, u32, 0x50) & 2) || NoCodeGenPass) && !(IFLD(e, u32, 0x50) & 0x10))
        return IFLD(e->cg, u8, 0xb1);
    return InlLifeDefault;
}
