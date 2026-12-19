// c2.dll omp.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\omp.obj): OpenMP lowering. First draft; per-function status
// in omp.md. The #pragma omp constructs reach c2 as intrinsics 0x5fd..0x607 and pragma tuples 0x30b..0x311 (OPBLKSTART
// style markers); OmpTransform rewrites each into calls of the vcomp runtime (__vcomp_*), outlining parallel regions.
// Functions in original address order.
#include "c2.h"
#include <stdio.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4028 4142 4244 4267 4101 4305 4311 4312 4018 4146 4189 4700 4701 4703 4020 4029 4098 4113 4054 4055 4056 4306)
#define ICE_FILE C2_SRCDIR L"omp.c"

// ---- omp.obj types and tables [c2.h "other modules" block, or a new omp.h] ----------------------------------------

#define TUP_SCOPES(t) (*(SCOPENODE**)&(t)->u.ins.x20.operand)

// ---- local accessors (il.h would name these) -------------------------------------------------------------------
#define T_NEXT(t)   ((t)->u.h.next)
#define T_PREV(t)   ((t)->u.ins.prev)
#define T_OP(t)     ((t)->u.h.opcode)
#define T_KIND(t)   ((t)->u.h.kind)
#define T_TY(t)     ((t)->u.h.type)
#define T_SRC(t)    ((t)->u.instr.src)
#define T_DST(t)    ((t)->u.instr.dst)
#define T_LINE(t)   ((t)->u.ins.line)
#define T_INTRIN(t) ((t)->u.intrin.intrin)
#define T_SEQ(t)    ((t)->u.ins.seqno)
#define L_SYM(l)    ((l)->u.sym.u.sym)
#define BYTEAT(p, o)  (*(u8*)((char*)(p) + (o)))
#define DWORDAT(p, o) (*(unsigned*)((char*)(p) + (o)))
#define PTRAT(p, o)   (*(void**)((char*)(p) + (o)))
// the leaf list of an omp intrinsic: each operand is a temp whose single def is `tmp = <real operand>`
#define LDEF(l)      (L_SYM(l)->def)
#define LDEFSRC(l)   (T_SRC(LDEF(l)))
#define LDEFSYM(l)   (L_SYM(LDEFSRC(l)))
#define LDEFIVAL(l)  (LDEFSRC(l)->u.icon.value)
#define SE_OPCODE(s) (SymExtractOpcode[(s)->kind])

#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// leaf for a SYM, as the sequence TupAlloc + SymExtractOpcode[kind] + sym is inlined all over this module
static TUPLE* SL(SYM* s) { return TupMakeSymSimple(s); }
// attach a leaf to an instruction: copy it if it is already attached (TupCopy 10bf1270 pattern, inlined many times)
static TUPLE* OmpAttach(TUPLE* leaf)
{
    if ((1 << T_KIND(leaf)) & TK_LEAF_MASK) {
        if (leaf->u.leaf.lflags & 0x10)
            leaf = TupCopy(leaf);
        leaf->u.leaf.lflags |= 0x10;
    }
    return leaf;
}
// insert an argument leaf after the call's first source (the target), so arguments end up in reverse order of addition
static void OmpPushArg(TUPLE* call, TUPLE* leaf)
{
    TUPLE* first = T_SRC(call);
    leaf = OmpAttach(leaf);
    T_NEXT(leaf) = T_NEXT(first);
    T_NEXT(first) = leaf;
}
static TUPLE* OmpNewLabelTuple(void) { return TupMakeLabel(newlabel()); }
static TUPLE* OmpCodeAddr(TUPLE* label) { return TupMakeCodeAddr(OPINTERNAL, label->u.ins.x24.label); }
static void OmpUnlink(TUPLE* t)         // prev->next = next; next->prev = prev
{
    T_NEXT(T_PREV(t)) = T_NEXT(t);
    T_PREV(T_NEXT(t)) = T_PREV(t);
}
static void OmpUnlinkFree(TUPLE* t) { OmpUnlink(t); TupFree(t); }
static TUPLE* OmpSkipPragma303(TUPLE* t) { while (t && T_OP(t) == 0x303) t = T_NEXT(t); return t; }
// the intrinsic pair that brackets the call of a helper that must not be moved (0x218 before, 0x5f9 after)
static void OmpFence(TUPLE* call)
{
    TUPLE* a = TupAlloc(TK_INTRINSIC);
    a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x218;
    TupAppendSrcInstrMemRefRegs(a);
    TupInsertBefore(call, a);
    T_LINE(a) = (u16)LineOffset;
    a = TupAlloc(TK_INTRINSIC);
    a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x5f9;
    TupAppendSrcInstrMemRefRegs(a);
    TupInsertAfter(call, a);
    T_LINE(a) = (u16)LineOffset;
}
// a fresh int temporary variable (SymAlloc(SK_TMP) filled in by hand, inlined in OmpDoSections/Single/Master/...)
static SYM* OmpNewIntTmp(void)
{
    SYM* s = SymAlloc(SK_TMP);
    s->ty = 0x1004; s->size = 4; s->kind = SK_TMP; s->base = s;
    BYTEAT(s, 0x2c) = 3;
    return s;
}
// cmp = (call result == 0); branch to `label` when cc holds
static TUPLE* OmpBranchIfZero(TUPLE* call, TUPLE* label, int cc)
{
    TUPLE* zero = TupMakeIntConst(0x1004, 0);
    TUPLE* cmp = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(call), zero, TupInsertAfter, call);
    return TupMakeBranch(OPBRANCH, cc, OmpCodeAddr(label), T_DST(cmp), cmp, TupInsertAfter, cmp);
}
// ---------------------------------------------------------------------------------------------------------------------

// 10baa7b0  OmpTransform
int __fastcall OmpTransform(FUNC* f)
{
    TUPLE* end;
    TUPLE* t;
    TUPLE* next;
    int found;
    int ret;

    NOINL;   // [codegen: inline] keep callees out of line (restore with INL before return)
    OtlPrepareOutlinePass(f);
    found = 0;   // [codegen 4] orig emits xor ebx,ebx after the call
    ret = 0;
    if (f->flags2 & 0x800000) {
        end = ((BLOCK*)f->fg->g.last)->end;
        for (t = T_NEXT(((BLOCK*)f->fg->g.first)->first); t != end; t = next) {
            next = T_NEXT(t);
            if (T_KIND(t) == TK_INTRINSIC) {
                switch (T_INTRIN(t)) {
                case 0x5fd:
                    next = OmpDoParallel(f, t);
                    break;
                case 0x5fe: case 0x600: case 0x601: case 0x603:
                case 0x604: case 0x605: case 0x606: case 0x607:
                    found = 1;
                }
            } else if (T_KIND(t) == TK_PRAGMA && T_OP(t) >= 0x30b && (T_OP(t) <= 0x30f || T_OP(t) == 0x311)) {
                found = 1;
            }
        }
        ret = OtlEnqueueOutlinedFuncs(f);
    }
    if (found) {
        end = ((BLOCK*)f->fg->g.last)->end;
        for (t = T_NEXT(((BLOCK*)f->fg->g.first)->first); t != end; t = next) {
            next = T_NEXT(t);
            if (T_KIND(t) == TK_INTRINSIC) {
                switch (T_INTRIN(t) - 0x5fe) {
                case 0: next = OmpDoLoop(t); break;
                case 1: next = OmpDoSections(t); break;
                case 2: next = OmpDoCritical(t); break;
                case 3: next = OmpDoAtomic(t); break;
                case 4: next = OmpDoFlush(t); break;
                case 6: next = OmpDoReduction(t); break;
                }
            } else if (T_KIND(t) == TK_PRAGMA) {
                switch (T_OP(t)) {
                case 0x30c: next = OmpDoSingle(t); break;
                case 0x30d: next = OmpDoBarrier(t); break;
                case 0x30e: next = OmpDoMaster(t); break;
                case 0x30f: next = OmpDoOrdered(t); break;
                }
            }
        }
    }
    if (!FromInlining)
        freememInl(7);
    INL;   // [codegen: inline] restore inline depth so the NOINL above stays local to this function
    return ret;
}

// 10baa990  OmpDoParallel: outline one parallel region into its own function and replace it by a __vcomp_fork call
TUPLE* __fastcall OmpDoParallel(FUNC* f, TUPLE* t)
{
    TUPLE* flagsDef = LDEF(T_SRC(t));       // tmp = <flags constant>
    u32 flags = (u32)LDEFIVAL(T_SRC(t));
    TUPLE* flagsPrev = T_PREV(flagsDef);
    TUPLE* leaf0;
    BLKNEST* blk;
    TUPLE* n;
    TUPLE* endT;
    TUPLE* next;
    TUPLE* addr;
    TUPLE* call;
    SSR_FUNC* entry;
    FUNC* outl;
    int hasOther = 0;
    int nargs;
    TUPLE* arg;

    TupRemoveSrc(t, T_SRC(t));
    T_NEXT(flagsPrev) = T_NEXT(flagsDef);
    T_PREV(T_NEXT(flagsDef)) = flagsPrev;
    TupFree(flagsDef);
    leaf0 = T_SRC(t);                       // the optional num_threads / if operand
    if (!(flags & 0x40)) {
        SduRemoveNoEffectDef(leaf0);
        TupRemoveSrc(t, leaf0);
    } else {
        TupUnlinkSrc(t, leaf0);
        call = OmpMakeHelperCall(OMPH_SET_NUM_THREADS, TupInsertAfter, t);
        TupAppendSrc(call, leaf0);
    }
    for (n = T_NEXT(t); n && T_OP(n) == 0x303; n = T_NEXT(n))
        ;
    blk = BlkNestLookup[T_SEQ(n)];
    endT = blk->end;
    next = n;
    while (n != T_NEXT(endT)) {             // handle what is nested inside the region
        next = T_NEXT(n);
        if (T_KIND(n) == TK_INTRINSIC) {
            switch (T_INTRIN(n)) {
            case 0x5fd: next = OmpDoParallel(f, n); break;
            case 0x602: next = OmpDoFlush(n); break;
            case 0x603: break;
            case 0x604: OmpReductionDeadAssign(n, flagsPrev); hasOther = 1; break;
            default: hasOther = 1;
            }
        } else if (T_KIND(n) == TK_PRAGMA) {
            if (T_OP(n) > 0x30a) {
                if (T_OP(n) < 0x310) hasOther = 1;
                else if (T_OP(n) == 0x311) next = OmpDoCopyIn(n, t);
            }
        }
        n = next;
    }
    next = T_NEXT(endT);                    // what the replaced region returns to OmpTransform
    OutlineCount++;
    entry = OtlMakeOutlineEntry(f->entry, OutlineCount);
    if (OutlineList) {
        PTRAT(OutlineTail, 0x80) = entry;
        PTRAT(entry, 0x84) = (char*)OutlineTail + 0x80;
    } else {
        OutlineList = entry;
    }
    entry->flags |= 0x2000;
    OutlineTail = entry;
    outl = OtlMakeOutlineFunction(f, entry, blk, t);
    outl->flags2 = outl->flags2 ^ ((hasOther << 22 ^ outl->flags2) & FUNCF2_OMP);
    if (!Wvm_flag) {
        if (T_LINE(t) != 0) {
            LineOffset = T_LINE(t);
            LineNumber = f->baseLine + LineOffset;
        }
        addr = TupMakeUserAddr((SSR*)entry);
        arg = TupMakeTmpUnary(OPARG, T_TY(addr), addr, TupInsertBefore, t);
        OmpPushArg(t, T_DST(arg));
    } else {
        // /clr: the call goes through a managed member ref; build the signature blob, the helper SSR and its metadata
        struct { char* data; int len; int cap; }* sig = getmem(7, 12);
        char* p;
        unsigned long token;
        sig->len = 0; sig->cap = 0x10;
        sig->data = getmem(7, 0x10);
        for (n = T_SRC(t); n; n = T_NEXT(n)) {
            WvmCastArgumentToVoidPtr(L_SYM(n)->def);
        }
        token = WvmGetCorsigFromTupleList((SIGBUF*)sig, 0, T_SRC(t));
        T_SRC(t)->u.h.next = 0;             // [I] the helper-call result type slot
        DWORDAT(t, 0x38) = (unsigned)OmpLibHelper(OMPH_FORK);
        OmpGetCallSymbolInfo(OMPH_FORK);
        p = getmem(0, sig->len + 4);
        memcpy(p + 4, sig->data, sig->len);
        *(unsigned*)p = BYTEAT(sig, 4);
        OmpGetLibHelperMetadata((SSR*)DWORDAT(t, 0x38), OMPH_FORK, token, p);
        if ((entry->flags & 0xc) != 0xc || !is_entrypoint_helper((SSR*)entry, 0)) {
            SSR* ns;
            if (**(SSR***)((char*)entry + 0x4c) == 0)
                ns = CiCreateNativeEntrySymbol(entry, 0);
            else
                ns = **(SSR***)((char*)entry + 0x4c);
            if (DWORDAT(entry, 0x37) & 0x4000)
                PTRAT(ns, 0x94) = CiCreateUnmanagedEntryDataSymbol(entry, 0x16);
        }
        OutlineTail = (SSR_FUNC*)PTRAT(entry, 0x80);
        PTRAT(OutlineTail, 0xc0) = 0;
        // thread-count / entry-point arguments, built as temps ahead of the call
        addr = TupMakeUserAddr((SSR*)entry);
        arg = TupMakeTmpUnary(OPARG, T_TY(addr), addr, TupInsertBefore, t);
        {
            TUPLE* marker = TupAlloc(TK_INTRINSIC);
            TUPLE* tmp2;
            TUPLE* a2;
            marker->u.h.iflags |= 1; T_OP(marker) = OPINTRINSIC; T_TY(marker) = T_TY(arg); T_INTRIN(marker) = 0x6f8;
            tmp2 = TupMakeTmpUnary(OPARG, T_TY(T_DST(arg)), T_DST(arg), TupInsertBefore, t);
            marker->u.instr.dst = OmpAttach(T_DST(tmp2));
            TupAppendSrcInstrMemRefRegs(marker);
            TupInsertAfter(arg, marker);
            T_LINE(marker) = (u16)LineOffset;
            a2 = TupMakeTmpUnary(OPARG, T_TY(T_DST(tmp2)), SL(SymMakeUserVar((SSR*)entry)), TupInsertBefore, t);
            OmpPushArg(t, T_DST(a2));
        }
    }
    nargs = 0;
    for (n = T_SRC(t); n && !(n->u.leaf.lflags & 0x20); n = T_NEXT(n))
        nargs++;
    nargs -= Wvm_flag ? 3 : 2;
    OmpAddIntConstArg(t, 0x1004, nargs);
    SduMoveTreeBefore(t, LDEF(T_SRC(t)));
    OmpFence(t);
    return next;
}

// 10bab2d0  OmpDoLoop: "omp for"; picks the schedule from the flags operand
TUPLE* __fastcall OmpDoLoop(TUPLE* t)
{
    TUPLE* l0 = T_SRC(t);
    TUPLE* l1 = T_NEXT(l0);
    TUPLE* l2 = T_NEXT(l1);
    TUPLE* l3 = T_NEXT(l2);
    TUPLE* l4 = T_NEXT(l3);
    u32 flags = (u32)LDEFIVAL(l0);
    u32 hasChunk = (flags >> 14) & 1;
    SYM* chunkSym = 0;
    int chunkLo = 0, chunkHi = 0;
    unsigned char dir, cc;
    int adjust;
    SYM *s1, *s6, *s7, *s9;
    TY ty7;
    int cvt;
    TUPLE* n;
    BLKNEST* inner;
    BLKNEST* outer;
    TUPLE* innerEnd;
    TUPLE* outerStart;
    TUPLE* outerEnd;
    TUPLE* lab;
    TUPLE* labEnd;
    TUPLE* a;
    TUPLE* b;
    TUPLE* cmp;
    TUPLE* after;
    TUPLE* nextT;
    BLKNEST* sec = 0;
    TUPLE* afterSec;

    if (hasChunk) {
        TUPLE* c = LDEFSRC(l1);
        if (T_KIND(c) == TK_SYM) {
            chunkSym = L_SYM(c);
        } else {
            chunkLo = (int)c->u.icon.value;
            chunkHi = (int)(c->u.icon.value >> 32);
        }
    }
    switch (flags & 0x30) {
    case 0x00: cc = 6; dir = 4; adjust = 1; break;
    case 0x10: dir = 4; cc = dir; adjust = 0; break;
    case 0x30: dir = 3; cc = dir; adjust = 0; break;   // [codegen 8] case order = original block order
    case 0x20: cc = 5; dir = 3; adjust = 1; break;
    default: __assume(0);                              // [decomp lever] fully-covered switch: no bounds check
    }
    s1 = LDEFSYM(l1);
    s7 = LDEFSYM(l2);
    s9 = LDEFSYM(l3);
    s6 = LDEFSYM(l4);
    ty7 = s7->ty & 0xfff;
    cvt = (s1->ty & 0xfff) != ty7;
    n = T_NEXT(t);
    while (T_OP(n) != 0x2fa)                // OPBLKSTART of the loop body
        n = T_NEXT(n);
    inner = BlkNestLookup[T_SEQ(n)];
    innerEnd = inner->end;
    outer = inner->parent;
    outerStart = outer->start;
    outerEnd = outer->end;
    // landing label for the empty-loop test, after the enclosing block
    lab = OmpNewLabelTuple();
    TupInsertAfter(outerEnd, lab);
    // if (ub <cc> lb) goto lab
    a = SL(s9);
    b = SL(s6);
    cmp = TupMakeTmpCompare(OPCMP, s6->ty, b, a, TupInsertBefore, outerStart);
    TupMakeBranch(OPBRANCH, cc, OmpCodeAddr(lab), T_DST(cmp), cmp, TupInsertAfter, cmp);
    if (adjust) {                           // inclusive bound: lb += 1 / lb -= 1 first
        TUPLE* one = TupMakeIntConst(s9->ty, 1);
        TUPLE* bin = TupMakeTmpBinary((dir == 4) + OPADD, s9->ty, SL(s9), one, TupInsertBefore, outerStart);
        TupMakeUnary(OPASSIGN, s9->ty, SL(s9), T_DST(bin), TupInsertAfter, bin);
    }
    // move the tuple before the body block to after the loop's end, and the one after it in front of the block
    for (a = T_PREV(n); a && T_OP(a) == 0x303; a = T_PREV(a))
        ;
    OmpUnlink(a);
    TupInsertAfter(innerEnd, a);
    for (b = T_NEXT(n); b && T_OP(b) == 0x303; b = T_NEXT(b))
        ;
    OmpUnlink(b);
    TupInsertBefore(n, b);
    labEnd = OmpNewLabelTuple();
    TupInsertBefore(n, labEnd);
    if (!(flags & 0x800)) {
        afterSec = T_NEXT(a);
        sec = 0;
    } else {                                // a following "sections"-style region: hoist its start marker
        TUPLE* m = OmpSkipPragma303(T_NEXT(a));
        TUPLE* m2 = OmpSkipPragma303(T_NEXT(m));
        TUPLE* np;
        sec = BlkNestLookup[T_SEQ(m2)];
        T_OP(m) = 0x310 - 0x310 + T_OP(m);  // (unchanged opcode)
        m->u.ins.x20.operand = (void*)1;
        OmpUnlink(m);
        TupInsertAfter(m2, m);
        np = TupMakePragma(0x310);
        T_LINE(np) = 0;
        np->u.ins.x20.operand = 0;
        TupInsertBefore(sec->end, np);
        afterSec = T_NEXT(sec->end);
    }
    LineOffset = T_LINE(t);
    nextT = T_NEXT(t);
    SduRemoveNoEffect(t, 1);
    if ((flags & 0xf) != 1 || (flags & 0x2000)) {
        OmpDynamicSchedule(flags, 0, dir, nextT, labEnd, b, a, innerEnd, sec, afterSec, s1, s6, s9, s7, chunkSym,
                           chunkLo, chunkHi, ty7, cvt);
    } else if (!hasChunk) {
        OmpStaticScheduleNoChunkSize(s1, outer, sec, dir, nextT, labEnd, b, a, sec, afterSec, s6, s9, s7, ty7, cvt);
    } else if (chunkLo == 1 && chunkHi == 0) {
        OmpStaticScheduleChunkSizeOne(s1, outer, nextT, labEnd, b, a, sec, afterSec, s1, s6, s9, s7, ty7, cvt);
    } else {
        OmpStaticSchedule(s1, outer, sec, dir, nextT, labEnd, b, a, sec, afterSec, s1, s6, s9, s7, chunkLo, chunkHi,
                          ty7, cvt);
    }
    return T_NEXT(n);
}

// give the freshly made loop variables to the enclosing scope (the scope lists live in the block pragmas' x20 operand)
static void OmpAttachNewSyms(BLKNEST* b, SCOPENODE* first)
{
    first->next = TUP_SCOPES(b->start);
    TUP_SCOPES(b->start) = NewSyms;
    TUP_SCOPES(b->end) = NewSyms;
}
// a new user variable of front-end type `fe` in the current function's symbol table
static SYM* OmpNewUserVar(int fe)
{
    SSR* s = newnametab(Symtab, 1, fe, 1, 0, 4, 0, 0);
    return SymMakeUserVar(s);
}
// leaf copy of `src` converted to `ty` when the loop var types differ; returns the leaf, `where` may move
static TUPLE* OmpLoadCvt(SYM* src, SYM* dstTy, int cvt, TUPLE** where)
{
    TUPLE* l = SL(src);
    if (cvt)
        RdrAddCvts(&l, dstTy->ty, where);
    return l;
}

// 10baba90  OmpStaticScheduleNoChunkSize
void __fastcall OmpStaticScheduleNoChunkSize(SYM* iv, void* p1, void* p2, unsigned char dir, TUPLE* p4, TUPLE* p5,
    TUPLE* p6, TUPLE* p7, BLKNEST* p8, TUPLE* p9, SYM* p10, SYM* p11, SYM* p12, int size, int cvt)
{
    SYM* lb;
    SYM* ub;
    SCOPENODE* first;
    TUPLE* call;
    TUPLE* l;
    TUPLE* w;
    TUPLE* r;
    TUPLE* cmp;
    int op;
    SSR* helper;

    NewSyms = 0;
    lb = OmpNewUserVar(size);
    ub = OmpNewUserVar(size);
    first = NewSyms;
    OmpAttachNewSyms((BLKNEST*)p1, first);
    helper = OmpLibHelper((size != 4) + OMPH_FOR_STATIC_SIMPLE_INIT);
    helper->flags |= 0x8000000;
    call = OmpMakeHelperCall((size != 4) + OMPH_FOR_STATIC_SIMPLE_INIT, TupInsertBefore, p4);
    OmpAddSymAddrArg(call, lb);
    OmpAddSymAddrArg(call, ub);
    OmpAddIntConstArg(call, 0x1004, 1);     // [I] chunk/step operand; the value is hidden in a register at the call
    OmpAddSymArg(call, p10);
    OmpAddSymArg(call, p11);
    OmpAddSymArg(call, p12);
    // iv = lb
    w = (TUPLE*)((TUPLE*)p6)->u.ins.prev;
    l = TupAlloc(TK_SYM);                   // [codegen: inline other modules' helpers] hand-built SL(lb)
    l->u.h.opcode = SE_OPCODE(lb); l->u.h.type = lb->ty; l->u.sym.u.sym = lb;
    if (cvt) RdrAddCvts(&l, iv->ty, &w);
    r = TupMakeUnary(OPASSIGN, iv->ty, SL(iv), l, TupInsertAfter, w);
    TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p5), 0, 0, TupInsertAfter, r);  // [I] cc/target of the first branch
    // p11 = ub + 1 (or - 1)
    w = p6;
    l = SL(p12);
    if (cvt) RdrAddCvts(&l, iv->ty, &w);
    op = (dir != 4) + OPADD;
    r = TupMakeTmpBinary(op, iv->ty, l, SL(iv), TupInsertAfter, w);
    TupMakeUnary(OPASSIGN, iv->ty, SL(iv), T_DST(r), TupInsertAfter, r);
    // if (iv >= ub) skip the loop
    w = (TUPLE*)p5;
    l = SL(iv);
    if (cvt) RdrAddCvts(&l, ub->ty, &w);
    cmp = TupMakeTmpCompare(OPCMP, ub->ty, l, SL(ub), TupInsertAfter, w);
    TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p5), T_DST(cmp), cmp, TupInsertAfter, cmp);
    TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p5), T_DST(cmp), cmp, TupInsertAfter, cmp);   // [I] original has two branches here
    if (p8) {
        TUPLE* lab = OmpNewLabelTuple();
        TUPLE* e;
        TupInsertAfter(p8->end, lab);
        e = TupMakeTmpCompare(OPCMP, ub->ty, SL(p11), SL(ub), TupInsertBefore, p8->start);
        TupMakeBranch(OPBRANCH, 2, OmpCodeAddr(lab), T_DST(e), e, TupInsertAfter, e);
        if (Globopt_flag && !FWvmSafe) {
            TUPLE* c2 = TupMakeTmpCompare(OPCMP, p12->ty, SL(ub), SL(p12), TupInsertBefore, p4);
            TupMakeBranch(OPBRANCH, dir, OmpCodeAddr(p5), T_DST(c2), c2, TupInsertAfter, c2);
        }
    }
    OmpMakeHelperCall(OMPH_FOR_STATIC_END, TupInsertBefore, p5);
}

// 10babf20  OmpStaticScheduleChunkSizeOne: chunk size 1, iterations dealt round robin
void __fastcall OmpStaticScheduleChunkSizeOne(SYM* chunk, void* p1, TUPLE* p3, TUPLE* p4, TUPLE* p5,
    TUPLE* p6, BLKNEST* p7, TUPLE* p8, SYM* p9, SYM* p10, SYM* p11, SYM* p12, int size, int cvt)
{
    SYM *tid, *nthr, *cur;
    SCOPENODE* first;
    TUPLE* call;
    TUPLE* w;
    TUPLE* l;
    TUPLE* r;
    TUPLE* cmp;
    TUPLE* one;
    SSR* helper;

    NewSyms = 0;
    tid = OmpNewUserVar(size);
    first = NewSyms;
    nthr = OmpNewUserVar(size);
    cur = OmpNewUserVar(size);
    first->next = TUP_SCOPES(((BLKNEST*)p1)->start);
    TUP_SCOPES(((BLKNEST*)p1)->start) = NewSyms;
    TUP_SCOPES(((BLKNEST*)p1)->end) = NewSyms;
    helper = OmpLibHelper((size != 4) + OMPH_FOR_STATIC_INIT);
    helper->flags |= 0x8000000;
    call = OmpMakeHelperCall((size != 4) + OMPH_FOR_STATIC_INIT, TupInsertBefore, p3);
    OmpAddIntConstArg(call, TyPtrType, 0);  // [codegen 10] orig pushes v=0 with ty=TyPtrType (0x10d0d6e0)
    OmpAddSymAddrArg(call, tid);
    OmpAddSymAddrArg(call, nthr);
    OmpAddIntConstArg(call, TyPtrType, 0);  // orig's fourth arg is the same pointer-typed zero
    OmpAddSymAddrArg(call, cur);
    OmpAddIntConstArg(call, 0x1004, 0);     // [I]
    OmpAddSymArg(call, p10);
    OmpAddSymArg(call, p11);
    OmpAddSymArg(call, p12);
    TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p5), 0, 0, TupInsertBefore, p3);   // [I]
    // nthr = nthr - 1
    one = TupMakeIntConst(tid->ty, 1);
    r = TupMakeTmpBinary(OPSUB, tid->ty, SL(tid), one, TupInsertAfter, p3);
    TupMakeUnary(OPASSIGN, tid->ty, SL(tid), T_DST(r), TupInsertAfter, r);
    // iv = nthr (converted)
    w = p3;
    l = SL(nthr);
    if (cvt) RdrAddCvts(&l, p9->ty, &w);
    TupMakeUnary(OPASSIGN, p9->ty, SL(p9), l, TupInsertAfter, w);
    // if (nthr >= 1) goto top
    one = TupMakeIntConst(tid->ty, 1);
    cmp = TupMakeTmpCompare(OPCMP, tid->ty, SL(tid), one, TupInsertAfter, p3);
    TupMakeBranch(OPBRANCH, CC_NE, OmpCodeAddr(p5), T_DST(cmp), cmp, TupInsertAfter, cmp);
    if (p7) {
        TUPLE* lab;
        TUPLE* e;
        OmpUnlink(p4);
        TupInsertAfter(p7->end, p4);
        lab = OmpNewLabelTuple();
        TupInsertAfter(p7->end, lab);
        e = TupMakeTmpCompare(OPCMP, p12->ty, SL(p10), SL(p12), TupInsertBefore, p7->start);
        TupMakeBranch(OPBRANCH, 2, OmpCodeAddr(lab), T_DST(e), e, TupInsertAfter, e);
        TupMakeBranch(OPGOTO, 0, OmpCodeAddr(p7->end), 0, 0, TupInsertBefore, p7->end);
    }
    one = TupMakeIntConst(cur->ty, 1);
    r = TupMakeTmpBinary(OPADD, cur->ty, SL(cur), one, TupInsertAfter, p3);
    TupMakeUnary(OPASSIGN, cur->ty, SL(cur), T_DST(r), TupInsertAfter, r);
    TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p5), 0, 0, TupInsertAfter, r);     // [I]
    OmpMakeHelperCall(OMPH_FOR_STATIC_END, TupInsertBefore, p5);
}

// 10bac490  OmpStaticSchedule: static with an explicit chunk size
void __fastcall OmpStaticSchedule(SYM* iv, void* p1, void* p2, unsigned char dir, TUPLE* p4, TUPLE* p5,
    TUPLE* p6, TUPLE* p7, BLKNEST* p8, TUPLE* p9, SYM* p10, SYM* p11, SYM* p12, SYM* p13, int chunkLo, int chunkHi,
    int size, int cvt)
{
    SYM *lb, *ub, *last, *stride, *cnt;
    SCOPENODE* first;
    TUPLE *call, *labA, *labB, *w, *l, *r, *cmp, *one, *e;
    SSR* helper;

    NewSyms = 0;
    lb = OmpNewUserVar(size);
    first = NewSyms;
    ub = OmpNewUserVar(size);
    last = OmpNewUserVar(size);
    stride = OmpNewUserVar(size);
    cnt = OmpNewUserVar(size);
    OmpAttachNewSyms((BLKNEST*)p1, first);
    helper = OmpLibHelper((size != 4) + OMPH_FOR_STATIC_INIT);
    helper->flags |= 0x8000000;
    call = OmpMakeHelperCall((size != 4) + OMPH_FOR_STATIC_INIT, TupInsertBefore, p4);
    OmpAddSymAddrArg(call, lb);
    OmpAddSymAddrArg(call, ub);
    OmpAddSymAddrArg(call, last);
    OmpAddSymAddrArg(call, stride);
    OmpAddSymAddrArg(call, cnt);
    if (p13 == 0)
        OmpAddIntConstArg(call, 0x1004, ((__int64)chunkHi << 32) | (unsigned)chunkLo);
    else
        OmpAddSymArg(call, p13);
    OmpAddSymArg(call, p10);
    OmpAddSymArg(call, p11);
    OmpAddSymArg(call, p12);
    r = OmpMakeHelperCall(OMPH_FOR_STATIC_END, TupInsertBefore, p4);
    labA = OmpNewLabelTuple();
    labB = OmpNewLabelTuple();
    TupInsertBefore(p6, labA);
    // if (lb == 0) goto exit
    one = TupMakeIntConst(lb->ty, 0);
    cmp = TupMakeTmpCompare(OPCMP, lb->ty, SL(lb), one, TupInsertAfter, labA);
    TupMakeBranch(OPBRANCH, CC_EQ, OmpCodeAddr(labB), T_DST(cmp), cmp, TupInsertAfter, cmp);
    labA = OmpNewLabelTuple();
    TupInsertBefore(p6, labA);
    cmp = TupMakeTmpCompare(OPCMP, ub->ty, SL(cnt), SL(ub), TupInsertBefore, labA);
    TupMakeBranch(OPBRANCH, CC_NE, OmpCodeAddr(labA), T_DST(cmp), cmp, TupInsertAfter, cmp);
    // iv = last ...
    w = cmp;
    l = SL(last);
    TupMakeUnary(OPASSIGN, last->ty, SL(stride), l, TupInsertAfter, w);
    r = TupMakeTmpBinary(OPADD, stride->ty, SL(stride), SL(last), TupInsertBefore, r);
    TupMakeUnary(OPASSIGN, stride->ty, SL(stride), T_DST(r), TupInsertAfter, r);
    r = TupMakeTmpBinary(OPADD, ub->ty, SL(ub), SL(stride), TupInsertBefore, r);
    TupMakeUnary(OPASSIGN, ub->ty, SL(ub), T_DST(r), TupInsertAfter, r);
    one = TupMakeIntConst(lb->ty, 1);
    r = TupMakeTmpBinary(OPSUB, lb->ty, SL(lb), one, TupInsertBefore, r);
    TupMakeUnary(OPASSIGN, lb->ty, SL(lb), T_DST(r), TupInsertAfter, r);
    TupMakeBranch(OPGOTO, 0, OmpCodeAddr(labB), 0, 0, TupInsertAfter, r);
    TupInsertBefore(labB, labB);            // [I] the exit label sits after the call just made
    // iv = ub (converted)
    w = p6;
    l = SL(ub);
    if (cvt) RdrAddCvts(&l, p10->ty, &w);
    TupMakeUnary(OPASSIGN, p10->ty, SL(p10), l, TupInsertAfter, w);
    if (Globopt_flag && !FWvmSafe && !cvt) {
        TUPLE* assume = OmpMakeInnerLoopAssume(dir, ub, lb);   // [codegen 11] orig passes new ub/lb syms
        TupInsertBefore(w, assume);
    }
    w = p6;
    l = SL(p12);
    if (cvt) RdrAddCvts(&l, p10->ty, &w);
    r = TupMakeTmpBinary((dir != 4) + OPADD, p10->ty, l, SL(p10), TupInsertAfter, w);
    TupMakeUnary(OPASSIGN, p10->ty, SL(p10), T_DST(r), TupInsertAfter, r);
    w = p5;
    l = SL(p10);
    if (cvt) RdrAddCvts(&l, lb->ty, &w);
    cmp = TupMakeTmpCompare(OPCMP, lb->ty, l, SL(lb), TupInsertAfter, w);
    TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p5), T_DST(cmp), cmp, TupInsertAfter, cmp);
    TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p5), T_DST(cmp), cmp, TupInsertAfter, cmp);
    if (p8) {
        TUPLE* lab = OmpNewLabelTuple();
        TupInsertAfter(p8->end, lab);
        e = TupMakeTmpCompare(OPCMP, lb->ty, SL(p12), SL(lb), TupInsertBefore, p8->start);
        TupMakeBranch(OPBRANCH, 2, OmpCodeAddr(lab), T_DST(e), e, TupInsertAfter, e);
        TupMakeBranch(OPGOTO, 0, OmpCodeAddr(p8->end), 0, 0, TupInsertBefore, p8->end);
    }
}

// 10bace80  OmpDynamicSchedule: dynamic/guided/runtime schedules (and the ordered clause)
void __fastcall OmpDynamicSchedule(unsigned flags, void* p1, unsigned char dir, TUPLE* p3, TUPLE* p4, TUPLE* p5,
    TUPLE* p6, TUPLE* p7, BLKNEST* p8, TUPLE* p9, SYM* p10, SYM* p11, SYM* p12, SYM* p13, SYM* chunkSym,
    int chunkLo, int chunkHi, int size, int cvt)
{
    unsigned kind = flags & 0xf;
    unsigned ordered = flags & 0x2000;
    int schedKind;                          // [codegen 10] combined runtime kind word passed as last arg
    int simple;
    SYM *lb, *ub;
    SCOPENODE *first, *second;
    TUPLE *call, *w, *l, *r, *cmp, *zero, *nextCall, *br, *dst;
    SYM* res;
    SSR* helper;

    if (!(flags & 0x4000) && (kind == 2 || kind == 3)) {
        chunkLo = 1;
        chunkHi = 0;
    }
    schedKind = (int)kind;                       // [codegen 4] orig builds the kind word with branches
    if (ordered) schedKind |= 0x10;
    if (flags & 0x4000) schedKind |= 0x20;
    if (dir == 4) schedKind |= 0x40;
    simple = (!chunkSym && chunkLo == 1 && chunkHi == 0 && (kind == 2 || kind == 1)) ? 1 : 0;
    NewSyms = 0;
    lb = OmpNewUserVar(size);
    first = NewSyms;
    ub = OmpNewUserVar(size);
    second = NewSyms;
    first->next = TUP_SCOPES(((BLKNEST*)p1)->start);
    TUP_SCOPES(((BLKNEST*)p1)->start) = NewSyms;
    TUP_SCOPES(((BLKNEST*)p1)->end) = NewSyms;
    call = OmpMakeHelperCall((size != 4) + OMPH_FOR_DYNAMIC_INIT, TupInsertBefore, p3);
    if (!chunkSym)
        OmpAddIntConstArg(call, p10->ty, ((__int64)chunkHi << 32) | (unsigned)chunkLo);
    else
        OmpAddSymArg(call, chunkSym);
    OmpAddSymArg(call, p10);
    OmpAddSymArg(call, p11);
    OmpAddSymArg(call, p12);
    OmpAddIntConstArg(call, 0x1004, schedKind);
    helper = OmpLibHelper((size != 4) + OMPH_FOR_DYNAMIC_NEXT);
    helper->flags |= 0x8000000;
    // call __vcomp_for_dynamic_next(&lb, &ub): returns 0 when no more chunks
    nextCall = TupMakeUserAddr(helper);
    res = OmpNewIntTmp();
    dst = TupAlloc(TK_REG);                 // [codegen: inline helper] nextCall dst = the res temp leaf
    dst->u.h.opcode = OPREG;
    dst->u.h.type = 0x1004;
    dst->u.reg.sym = res;
    dst->u.reg.reg = res;
    nextCall = TupMakeCall(OPCALL, 0x1004, dst, nextCall, 0, TupInsertBefore, p4);
    OmpAddSymAddrArg(nextCall, lb);
    OmpAddSymAddrArg(nextCall, ub);
    zero = TupMakeIntConst(0x1004, 0);
    cmp = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(nextCall), zero, TupInsertAfter, nextCall);
    br = TupMakeBranch(OPBRANCH, CC_EQ, OmpCodeAddr(p5), T_DST(cmp), cmp, TupInsertAfter, cmp);
    if (p8) {
        TUPLE* lab = OmpNewLabelTuple();
        TUPLE* e;
        TupInsertAfter(p8->end, lab);
        e = TupMakeTmpCompare(OPCMP, lb->ty, SL(p12), SL(lb), TupInsertBefore, p8->start);
        TupMakeBranch(OPBRANCH, 2, OmpCodeAddr(lab), T_DST(e), e, TupInsertAfter, e);
        if (Globopt_flag && !FWvmSafe) {
            TUPLE* lab2 = OmpNewLabelTuple();
            TUPLE* ac;
            TUPLE* c2;
            TupInsertAfter(br, lab2);
            ac = TupMakeTmpCall(OPCALL, 0x1004, TupMakeUserAddr(helper), 0, TupInsertBefore, p4);
            OmpAddSymAddrArg(ac, lb);
            OmpAddSymAddrArg(ac, ub);
            c2 = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(ac), TupMakeIntConst(0x1004, 0), TupInsertAfter, ac);
            TupMakeBranch(OPBRANCH, CC_NE, OmpCodeAddr(lab), T_DST(c2), c2, TupInsertAfter, c2);
            TupMakeBranch(OPGOTO, 0, OmpCodeAddr(lab2), 0, 0, TupInsertAfter, c2);
        }
    }
    // iv = lb
    w = p4;
    l = SL(lb);
    if (cvt) RdrAddCvts(&l, p13->ty, &w);
    TupMakeUnary(OPASSIGN, p13->ty, SL(p13), l, TupInsertAfter, w);
    if (!simple) {
        if (Globopt_flag && !FWvmSafe && !cvt) {
            TUPLE* assume = OmpMakeInnerLoopAssume(dir, ub, lb);  // [codegen 11] orig passes new ub/lb syms
            TupInsertBefore(p4, assume);
        }
        // if (iv >= ub) goto next chunk
        w = p4;
        l = SL(p13);
        if (cvt) RdrAddCvts(&l, ub->ty, &w);
        cmp = TupMakeTmpCompare(OPCMP, ub->ty, l, SL(ub), TupInsertAfter, w);
        TupMakeBranch(OPBRANCH, 0, OmpCodeAddr(p4), T_DST(cmp), cmp, TupInsertAfter, cmp);
        // iv += step (the loop's own increment, converted)
        w = p6;
        l = SL(p12);
        if (cvt) RdrAddCvts(&l, p13->ty, &w);
        r = TupMakeTmpBinary((dir != 4) + OPADD, p13->ty, l, SL(p13), TupInsertAfter, w);
        TupMakeUnary(OPASSIGN, p13->ty, SL(p13), T_DST(r), TupInsertAfter, r);
    }
    TupMakeBranch(OPGOTO, 0, OmpCodeAddr(p4), 0, 0, TupInsertAfter, p7);
    if (ordered)
        OmpMakeHelperCall(OMPH_ORDERED_LOOP_END, TupInsertAfter, p7);
}

// 10bad520  OmpMakeInnerLoopAssume: OPASSUME (lb <= ub) so the loop optimizer knows the inner loop runs
TUPLE* __fastcall OmpMakeInnerLoopAssume(unsigned char dir, SYM* lb, SYM* ub)
{
    TUPLE* assume = TupAlloc(TK_EHINSTR);
    TUPLE* list;
    TUPLE* cmp;
    TUPLE* q;
    TUPLE* anchor;
    unsigned char cc;
    TUPLE* tail;
    TUPLE* a2;
    TUPLE* ubLeaf;                  // [codegen 11] the original inlines TupMakeSymSimple/TupMakeIntConst
    TUPLE* lbLeaf;
    TUPLE* zero;
    TUPLE* one;

    assume->u.h.iflags |= 1;
    T_OP(assume) = OPASSUME;
    T_TY(assume) = 0x1004;
    T_LINE(assume) = (u16)LineOffset;
    list = TupAlloc(TK_BLOCK);
    T_OP(list) = OPBLOCK;                   // 0x2f3: the assume list's head marker [I]
    T_LINE(list) = 0;
    assume->u.eh.aux = list;
    ubLeaf = TupAlloc(TK_SYM);
    ubLeaf->u.h.opcode = SE_OPCODE(ub);
    ubLeaf->u.h.type = ub->ty;
    ubLeaf->u.sym.u.sym = ub;
    lbLeaf = TupAlloc(TK_SYM);
    lbLeaf->u.h.opcode = SE_OPCODE(lb);
    lbLeaf->u.h.type = lb->ty;
    lbLeaf->u.sym.u.sym = lb;
    cmp = TupMakeTmpCompare(OPCMP, ub->ty, ubLeaf, lbLeaf, TupInsertListAfter, list);
    zero = TupAlloc(TK_ICONST);
    zero->u.h.opcode = OPICONST;
    zero->u.h.type = 0x1004;
    zero->u.icon.value = 0;
    one = TupAlloc(TK_ICONST);
    one->u.h.opcode = OPICONST;
    one->u.h.type = 0x1004;
    one->u.icon.value = 1;
    q = TupMakeTmpQuestion(OPQUESTION, 0x1004, T_DST(cmp), one, zero,
                           (unsigned char)((dir != 4) + 5), TupInsertListAfter, cmp);   // [codegen 4] cc at use site
    a2 = TupAlloc(TK_EHINSTR);
    a2->u.h.iflags |= 1;
    T_OP(a2) = OPASSUMEEXPR;
    T_TY(a2) = 0x1004;
    T_LINE(a2) = (u16)LineOffset;
    TupAppendSrc(a2, T_DST(q));
    tail = T_NEXT(q);
    T_NEXT(q) = a2;
    T_PREV(a2) = q;
    if (tail) {
        TUPLE* last = a2;
        do {
            last = T_NEXT(last);
        } while (T_NEXT(last));              // [codegen 8] original's advance-then-test loop
        T_NEXT(last) = tail;
        T_PREV(tail) = last;
    }
    return assume;
}

// 10bad680  OmpDoOrdered
TUPLE* __fastcall OmpDoOrdered(TUPLE* t)
{
    TUPLE* n = OmpSkipPragma303(T_NEXT(t));
    TUPLE* endT = BlkNestLookup[T_SEQ(n)]->end;
    OmpUnlinkFree(t);
    OmpMakeHelperCall(OMPH_ORDERED_BEGIN, TupInsertBefore, n);
    OmpMakeHelperCall(OMPH_ORDERED_END, TupInsertAfter, endT);
    return n;
}

// 10bad6f0  OmpDoSections: "sections" becomes a loop of __vcomp_sections_next feeding a switch
TUPLE* __fastcall OmpDoSections(TUPLE* t)
{
    TUPLE* n = T_NEXT(t);                    // [codegen 11] inline OmpSkipPragma303
    TUPLE* endT;
    TUPLE* head;
    TUPLE* call;
    TUPLE* sel;
    TUPLE* lab2;
    TUPLE* p;
    TUPLE* nx;
    TUPLE* g;
    SSR* helper;
    SYM* selSym;
    OMPSECTION* chain;
    OMPSECTION* cur;
    int idx = 0;

    while (n && T_OP(n) == 0x303) n = T_NEXT(n);
    endT = BlkNestLookup[T_SEQ(n)]->end;
    head = TupMakeLabel(newlabel());         // [codegen 11] inline OmpNewLabelTuple
    TupInsertAfter(t, head);
    helper = OmpLibHelper(OMPH_SECTIONS_NEXT);
    call = TupMakeTmpCall(OPCALL, 0x1004, TupMakeUserAddr(helper), 0, TupInsertBefore, n);
    selSym = SymAlloc(SK_TMP);               // [codegen 11] inline OmpNewIntTmp
    selSym->ty = 0x1004; selSym->size = 4; selSym->kind = SK_TMP; selSym->base = selSym;
    BYTEAT(selSym, 0x2c) = 3;
    sel = TupMakeUnary(OPASSIGN, 0x1004, TupMakeSym(OPLOCAL, 0x1004, selSym), T_DST(call), TupInsertAfter, call);
    lab2 = TupMakeLabel(newlabel());          // [codegen 11] inline OmpNewLabelTuple
    TupInsertAfter(endT, lab2);
    chain = getmem(7, 0x1c);
    chain->label = lab2;                    // default case: past the last section
    cur = chain;
    for (p = T_NEXT(n); p != T_PREV(endT) ; p = nx) {
        nx = T_NEXT(p);
        if (T_KIND(p) == TK_PRAGMA && T_OP(p) == 0x30b) {   // start of one "section"
            TUPLE* lab = TupMakeLabel(newlabel());   // [codegen 11] inline OmpNewLabelTuple
            OMPSECTION* c;
            TupInsertBefore(p, lab);
            T_NEXT(T_PREV(p)) = T_NEXT(p);            // [codegen 11] inline OmpUnlinkFree
            T_PREV(T_NEXT(p)) = T_PREV(p);
            TupFree(p);
            c = getmem(7, 0x1c);
            cur->next = c;
            c->hi2 = idx >> 31;
            c->lo2 = idx;
            c->lo = idx;
            c->hi = c->hi2;
            c->label = lab;
            if (idx > 0)                    // fall out of the previous section at its end
                TupMakeBranch(OPGOTO, 0, TupMakeCodeAddr(OPINTERNAL, lab2->u.ins.x24.label), 0, 0, TupInsertBefore, lab);
            idx++;
            cur = c;
        }
    }
    g = TupMakeBranch(OPGOTO, 0, TupMakeCodeAddr(OPINTERNAL, head->u.ins.x24.label), 0, 0, TupInsertBefore, endT);
    call = OmpMakeHelperCall(OMPH_SECTIONS_INIT, TupInsertAfter, t);
    OmpAddIntConstArg(call, 0x1004, idx);
    SduRemoveNoEffect(t, 1);
    if (PogoFlag)
        PogoSwMakeSwitch(sel, chain, 0);
    else
        SwGenSwitch(sel, chain);
    return n;
}

// 10badbd0  OmpDoSingle
TUPLE* __fastcall OmpDoSingle(TUPLE* t)
{
    TUPLE* n = OmpSkipPragma303(T_NEXT(t));
    BLKNEST* blk = BlkNestLookup[T_SEQ(n)];
    TUPLE* endT = blk->end;
    TUPLE* barrier = 0;                     // the "barrier" pragma closing the construct, when there is no nowait
    int copypriv = 0;
    TUPLE* p;
    TUPLE* q;
    TUPLE* call;
    TUPLE* lab;
    TUPLE* addr;
    TUPLE* bcast = 0;
    int count = 0;
    void* sig = 0;                          // /clr: accumulated signature blob {data, len, cap}
    SSR* helper;
    SYM* tmp;
    TUPLE* reg;
    TUPLE* zero;
    TUPLE* cmp;
    SSR_LABEL* labsym;
    TUPLE* nx;

    OmpUnlinkFree(t);
    for (p = T_PREV(blk->parent->end); p != endT; p = T_PREV(p)) {
        if (T_OP(p) == 0x30d) {
            for (q = T_PREV(p); q && T_OP(q) == 0x303; q = T_PREV(q))
                ;
            barrier = p;
            if (T_KIND(q) == TK_INTRINSIC && T_INTRIN(q) == 0x606)
                copypriv = 1;
            break;
        }
    }

    // [codegen: inline other modules' helpers] orig hand-inlines TupMakeTmpCall, OmpNewLabelTuple, OmpBranchIfZero
    helper = OmpLibHelper(OMPH_SINGLE_BEGIN);
    addr = TupMakeUserAddr(helper);
    tmp = SymAlloc(SK_TMP);
    tmp->ty = 0x1004; tmp->size = 4; tmp->kind = SK_TMP; tmp->base = tmp;
    { unsigned m = SK_TMP; unsigned char k = 0; do { k++; m >>= 1; } while (m); tmp->alignCode = (u8)(k + 1); }
    reg = TupAlloc(TK_REG);
    T_OP(reg) = OPREG; T_TY(reg) = 0x1004;
    reg->u.reg.sym = tmp; reg->u.reg.reg = tmp;
    call = TupMakeCall(OPCALL, 0x1004, reg, addr, 0, TupInsertBefore, n);
    tmp->def = call;
    // [codegen: inline other modules' helpers] orig inlines OmpAddIntConstArg's field stores for copypriv
    {
        TUPLE* c = TupAlloc(TK_ICONST);
        TUPLE* arg2;
        SYM* t;
        c->u.h.opcode = OPICONST; c->u.h.type = 0x1004;
        c->u.icon.value = TupFixIval(copypriv, 0x1004);
        t = SymMakeTmpReg(0x1004);
        arg2 = TupAlloc(TK_REG);
        arg2->u.h.opcode = OPREG; arg2->u.h.type = 0x1004;
        arg2->u.reg.sym = t; arg2->u.reg.reg = t;
        arg2 = TupMakeUnary(OPARG, 0x1004, arg2, c, TupInsertBefore, call);
        t->def = arg2;
        OmpPushArg(call, T_DST(arg2));
    }

    labsym = newlabel();
    lab = TupAlloc(TK_LABEL);
    lab->u.ins.x24.label = labsym;
    T_OP(lab) = OPLABEL;
    DWORDAT(labsym, 0x33) = (unsigned)lab;
    T_LINE(lab) = 0;
    nx = T_NEXT(endT);
    T_NEXT(lab) = nx; T_NEXT(endT) = lab; T_PREV(lab) = endT; T_PREV(nx) = lab;

    zero = TupAlloc(TK_ICONST);
    T_OP(zero) = OPICONST; T_TY(zero) = 0x1004; zero->u.icon.value = 0;
    cmp = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(call), zero, TupInsertAfter, call);
    TupMakeBranch(OPBRANCH, CC_EQ, lab, T_DST(cmp), cmp, TupInsertAfter, cmp);
    if (!copypriv) {
        OmpMakeHelperCall(OMPH_SINGLE_END, TupInsertAfter, endT);
        return n;
    }
    helper = OmpLibHelper(OMPH_COPYPRIVATE_BROADCAST);
    helper->flags |= 0x8000000;
    bcast = OmpMakeHelperCall(OMPH_COPYPRIVATE_BROADCAST, TupInsertBefore, barrier);
    OmpLibHelper(OMPH_COPYPRIVATE_RECEIVE);
    if (Wvm_flag) {
        struct { char* data; int len; int cap; }* s = getmem(7, 12);
        s->len = 0; s->cap = 0x10;
        s->data = getmem(7, 0x10);
        sig = s;
    }
    for (p = T_NEXT(lab); p != T_PREV(barrier); p = q) {
        q = T_NEXT(p);
        if (T_KIND(p) != TK_INTRINSIC) continue;
        if (T_INTRIN(p) == 0x606) {         // copyprivate(var): becomes an argument of the broadcast call
            TUPLE* def = T_SRC(p);
            TupUnlinkSrc(p, def);
            TupAppendSrc(bcast, def);
            SduMoveTreeBefore(T_NEXT(endT), LDEF(def));
            OmpUnlinkFree(p);
            if (Wvm_flag) {
                unsigned* cs = WvmGetCorsigFromLeafTuple(def);
                struct { char* data; int len; int cap; }* s = sig;
                char* nd;
                while ((unsigned)(s->cap - s->len) < *cs) s->cap *= 2;
                nd = getmem(7, s->cap);
                memcpy(nd, s->data, s->len);
                s->data = nd;
                memcpy(s->data + s->len, cs + 1, *cs);
                s->len += *cs;
            }
            count++;
        } else if (T_INTRIN(p) == 0x607) {  // copyprivate receive: the thread picks the broadcast values up
            TupChangeToCall(p, OPCALL, TupMakeUserAddr(OmpLibHelper(OMPH_COPYPRIVATE_RECEIVE)), 0);
        }
    }
    // [codegen: inline other modules' helpers] orig inlines OmpAddIntConstArg's field stores for count
    {
        TUPLE* c = TupAlloc(TK_ICONST);
        TUPLE* arg2;
        SYM* t;
        c->u.h.opcode = OPICONST; c->u.h.type = 0x1004;
        c->u.icon.value = TupFixIval(count, 0x1004);
        t = SymMakeTmpReg(0x1004);
        arg2 = TupAlloc(TK_REG);
        arg2->u.h.opcode = OPREG; arg2->u.h.type = 0x1004;
        arg2->u.reg.sym = t; arg2->u.reg.reg = t;
        arg2 = TupMakeUnary(OPARG, 0x1004, arg2, c, TupInsertBefore, bcast);
        t->def = arg2;
        OmpPushArg(bcast, T_DST(arg2));
    }
    {
        TUPLE* lab3 = OmpNewLabelTuple();
        TupInsertAfter(barrier, lab3);
        TupMakeBranch(OPGOTO, 0, OmpCodeAddr(lab3), 0, 0, TupInsertBefore, lab);
        if (Wvm_flag) {
            SSR* ssr = OmpGetCallSymbolInfo(OMPH_COPYPRIVATE_BROADCAST);
            struct { char* data; int len; int cap; }* s = sig;
            unsigned* blob = getmem(0, s->len + 4);
            memcpy(blob + 1, s->data, s->len);
            *blob = BYTEAT(s, 4);
            OmpGetLibHelperMetadata(ssr, OMPH_COPYPRIVATE_BROADCAST, count, blob);
            DWORDAT(bcast, 0x34) = (unsigned)ssr;
        }
    }
    return n;
}

// 10bae2e0  OmpDoCopyIn: "copyin" of a threadprivate variable, done by the master's copy
TUPLE* __fastcall OmpDoCopyIn(TUPLE* t, TUPLE* par)
{
    TUPLE* n = OmpSkipPragma303(T_NEXT(par));
    BLKNEST* blk = BlkNestLookup[T_SEQ(n)];
    TUPLE* p0 = OmpSkipPragma303(T_NEXT(t));
    TUPLE* start = BlkNestLookup[T_SEQ(p0)]->end;
    TUPLE* call;
    TUPLE* lab;
    TUPLE* end2;
    TUPLE* p;
    TUPLE* nx;
    TUPLE* firstSym = 0;
    int count = 0;
    SCOPENODE* firstNode = 0;
    SSR* helper;
    SYM* tmp;
    TUPLE* reg;
    TUPLE* zero;
    TUPLE* cmp;
    SSR_LABEL* labsym;
    TUPLE* addr;

    {
        TUPLE* prev = T_PREV(t);                // [codegen: inline other modules' helpers] OmpUnlinkFree inlined
        TUPLE* nx = T_NEXT(t);
        T_NEXT(prev) = nx;
        T_PREV(nx) = prev;
        TupFree(t);
    }

    // [codegen: inline other modules' helpers] orig hand-inlines TupMakeTmpCall, OmpNewLabelTuple, OmpBranchIfZero
    addr = TupMakeUserAddr(OmpLibHelper(OMPH_GET_THREAD_NUM));
    tmp = SymAlloc(SK_TMP);
    tmp->ty = 0x1004;
    tmp->size = 4;
    tmp->kind = SK_TMP;
    tmp->base = tmp;
    { unsigned m = SK_TMP; unsigned char k = 0; do { k++; m >>= 1; } while (m); tmp->alignCode = (u8)(k + 1); }
    reg = TupAlloc(TK_REG);
    T_OP(reg) = OPREG;
    T_TY(reg) = 0x1004;
    reg->u.reg.sym = tmp;
    reg->u.reg.reg = tmp;
    call = TupMakeCall(OPCALL, 0x1004, reg, addr, 0, TupInsertBefore, p0);
    tmp->def = call;

    labsym = newlabel();
    lab = TupAlloc(TK_LABEL);
    lab->u.ins.x24.label = labsym;
    T_OP(lab) = OPLABEL;
    DWORDAT(labsym, 0x33) = (unsigned)lab;
    T_LINE(lab) = 0;
    nx = T_NEXT(start);
    T_NEXT(lab) = nx;
    T_NEXT(start) = lab;
    T_PREV(lab) = start;
    T_PREV(nx) = lab;

    zero = TupAlloc(TK_ICONST);
    T_OP(zero) = OPICONST;
    T_TY(zero) = 0x1004;
    zero->u.icon.value = 0;
    cmp = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(call), zero, TupInsertAfter, call);
    TupMakeBranch(OPBRANCH, CC_EQ, lab, T_DST(cmp), cmp, TupInsertAfter, cmp);
    OmpMakeHelperCall(OMPH_MASTER_BARRIER, TupInsertAfter, call);
    end2 = T_NEXT(start);
    NewSyms = 0;
    for (p = p0; p != end2; p = nx) {
        nx = T_NEXT(p);
        if (T_KIND(p) == TK_INTRINSIC && T_INTRIN(p) == 0x605) {    // copyin(var)
            TUPLE* def = LDEF(T_SRC(p));
            SSR* ssr;
            SYM* v;
            TUPLE* leaf;
            TUPLE* old;
            count++;
            T_OP(def) = OPASSIGN;
            ssr = newnametab(Symtab, iltype(T_TY(T_SRC(def))), 4, 1, 0, 4, 0, 0);
            v = SymMakeUserVar(ssr);
            leaf = SL(v);
            TupReplaceDst(def, T_DST(def), leaf);
            SduMoveTreeBefore(par, def);
            if (Wvm_flag) {
                DWORDAT(ssr, 0x20) |= 0x2000000;
                PTRAT(ssr, 0x4f) = WvmGetCorsigFromLeafTuple(leaf);
            }
            if (count == 1)
                firstNode = NewSyms;
            old = TupFindUseSym(T_NEXT(T_SRC(p)), L_SYM(T_SRC(p)->u.leaf.pair), 0);
            TupReplaceSrc(p, old, leaf);
            OmpUnlinkFree(p);
        }
    }
    firstNode->next = TUP_SCOPES(blk->parent->start);
    TUP_SCOPES(blk->parent->start) = NewSyms;
    TUP_SCOPES(blk->parent->end) = NewSyms;
    return n;
}

// 10bae600  OmpReductionDeadAssign: the reduction variable's initializing assignment is dead in the outlined body
void __fastcall OmpReductionDeadAssign(TUPLE* t, TUPLE* where)
{
    SYM* red = LDEFSYM(T_SRC(t));
    SYM* v = SymMakeUserVar((SSR*)red->ssr);
    TUPLE* dst;
    TUPLE* tmp;
    dst = TupAlloc(TK_SYM);
    dst->u.h.opcode = SE_OPCODE(v);
    dst->u.h.type = v->ty;
    dst->u.sym.u.sym = v;
    tmp = TupMakeTmpReg(red->ty);
    T_OP(tmp) = OPLOCAL;                    // [I] 0x27a leaf
    TupMakeUnary(OPASSIGN, red->ty, dst, tmp, TupInsertAfter, where);
}

// 10bae6a0  OmpDoReduction: the reduction intrinsic becomes a __vcomp_reduction_<type> call
TUPLE* __fastcall OmpDoReduction(TUPLE* t)
{
    TUPLE* l = T_SRC(t);
    TUPLE* d = LDEFSRC(l);
    int id;

    // [codegen 10] every value 1..0x44 is an explicit case; default unreachable -> no range check
    switch ((int)(d->u.icon.value & 0xff)) {
    case 0x01: id = OMPH_REDUCTION_I1 + 0; break;
    case 0x02: id = OMPH_REDUCTION_I1 + 1; break;
    case 0x04: id = OMPH_REDUCTION_I1 + 2; break;
    case 0x08: id = OMPH_REDUCTION_I1 + 3; break;
    case 0x21: id = OMPH_REDUCTION_I1 + 4; break;
    case 0x22: id = OMPH_REDUCTION_I1 + 5; break;
    case 0x24: id = OMPH_REDUCTION_I1 + 6; break;
    case 0x28: id = OMPH_REDUCTION_I1 + 7; break;
    case 0x44: id = OMPH_REDUCTION_I1 + 8; break;
    case 0x03: case 0x05: case 0x06: case 0x07: case 0x09: case 0x0a: case 0x0b: case 0x0c:
    case 0x0d: case 0x0e: case 0x0f: case 0x10: case 0x11: case 0x12: case 0x13: case 0x14:
    case 0x15: case 0x16: case 0x17: case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c:
    case 0x1d: case 0x1e: case 0x1f: case 0x20: case 0x23: case 0x25: case 0x26: case 0x27:
    case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d: case 0x2e: case 0x2f: case 0x30:
    case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37: case 0x38:
    case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f: case 0x40:
    case 0x41: case 0x42: case 0x43: id = OMPH_REDUCTION_I1 + 9; break;
    default: __assume(0);
    }
    return TupChangeToCall(t, OPCALL, TupMakeUserAddr(OmpLibHelper(id)), 0);
}

// 10bae7a0  OmpDoCritical: enter/leave critical section around the call
TUPLE* __fastcall OmpDoCritical(TUPLE* t)
{
    TUPLE* n = OmpSkipPragma303(T_NEXT(t));
    TUPLE* endT = BlkNestLookup[T_SEQ(n)]->end;    // [codegen 11] orig 10bae7bf..7cc: computes and spills endT
    TUPLE* call;

    call = TupChangeToCall(t, OPCALL, TupMakeUserAddr(OmpLibHelper(OMPH_ENTER_CRITSECT)), 0);
    {
        TUPLE* a = TupAlloc(TK_INTRINSIC);  // [codegen: inline other modules' helpers] orig 10bae806..10bae894
        a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x218;
        TupAppendSrcInstrMemRefRegs(a);
        if (TupInsertBefore) { TUPLE* prev = T_PREV(call);   // orig keeps a dead null check + inlined insert
            T_PREV(a) = prev; T_PREV(call) = a; T_NEXT(a) = call; T_NEXT(prev) = a; }
        T_LINE(a) = (u16)LineOffset;
        a = TupAlloc(TK_INTRINSIC);
        a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x5f9;
        TupAppendSrcInstrMemRefRegs(a);
        if (TupInsertAfter) { TUPLE* nx = T_NEXT(call);
            T_NEXT(a) = nx; T_NEXT(call) = a; T_PREV(a) = call; T_PREV(nx) = a; }
        T_LINE(a) = (u16)LineOffset;
    }
    OmpMakeHelperCall(OMPH_LEAVE_CRITSECT, TupInsertAfter, endT);   // [codegen 11] orig inserts leave after endT, not call
    // [codegen 11] orig 10bae7cf..7df: resolve the real lock sym via the call's preserved operand list
    OmpAddSymArg(call, L_SYM(T_SRC(LDEF(T_NEXT(T_SRC(call))))));
    return n;
}

// 10bae8c0  OmpDoMaster
TUPLE* __fastcall OmpDoMaster(TUPLE* t)
{
    TUPLE* n = OmpSkipPragma303(T_NEXT(t));
    TUPLE* endT = BlkNestLookup[T_SEQ(n)]->end;
    TUPLE* call;
    TUPLE* lab;
    TUPLE* addr;
    SYM* tmp;
    TUPLE* reg;
    TUPLE* zero;
    TUPLE* cmp;
    SSR_LABEL* labsym;
    TUPLE* nx;

    OmpUnlinkFree(t);

    // orig computes the helper address before the result temporary
    addr = TupMakeUserAddr(OmpLibHelper(OMPH_MASTER_BEGIN));

    // [codegen: inline other modules' helpers] orig hand-inlines TupMakeTmpCall: SymAlloc(3)+stores, TupAlloc(TK_REG)+stores, TupMakeCall@28
    tmp = SymAlloc(SK_TMP);
    tmp->ty = 0x1004;
    tmp->size = 4;
    tmp->kind = SK_TMP;
    tmp->base = tmp;
    {   // orig's inlined log2(SK_TMP)+1 computes alignCode with a shift loop
        unsigned m = SK_TMP;
        unsigned char k = 0;
        do { k++; m >>= 1; } while (m);
        tmp->alignCode = (u8)(k + 1);
    }
    reg = TupAlloc(TK_REG);
    T_OP(reg) = OPREG;
    T_TY(reg) = 0x1004;
    reg->u.reg.sym = tmp;
    reg->u.reg.reg = tmp;
    call = TupMakeCall(OPCALL, 0x1004, reg, addr, 0, TupInsertBefore, n);
    ((SYM*)reg->u.reg.sym)->def = call;   // [codegen 6] orig reloads tmp from reg->sym for tmp->def

    // orig inlines TupMakeLabel(newlabel()) and TupInsertAfter(endT, lab)
    labsym = newlabel();
    lab = TupAlloc(TK_LABEL);
    lab->u.ins.x24.label = labsym;
    T_OP(lab) = OPLABEL;
    DWORDAT(labsym, 0x33) = (unsigned)lab;
    T_LINE(lab) = 0;
    nx = T_NEXT(endT);
    T_NEXT(lab) = nx;
    T_NEXT(endT) = lab;
    T_PREV(lab) = endT;
    T_PREV(nx) = lab;

    // orig inlines OmpBranchIfZero: TupAlloc(TK_ICONST) for the const 0, TupMakeTmpCompare@24, TupMakeBranch@28
    zero = TupAlloc(TK_ICONST);
    T_OP(zero) = OPICONST;
    T_TY(zero) = 0x1004;
    zero->u.icon.value = 0;
    cmp = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(call), zero, TupInsertAfter, call);
    TupMakeBranch(OPBRANCH, CC_EQ, lab, T_DST(cmp), cmp, TupInsertAfter, cmp);

    OmpMakeHelperCall(OMPH_MASTER_END, TupInsertBefore, lab);
    return n;
}

// 10baea40  OmpDoAtomic: pick the __vcomp_atomic_* helper from the operation/type flags
TUPLE* __fastcall OmpDoAtomic(TUPLE* t)
{
    TUPLE* next = T_NEXT(t);
    TUPLE* def = LDEF(T_SRC(t));
    u32 f;                                 // [codegen 6] signed `int f` is neutral here (sar but and 0xf follows)
    unsigned kind;
    unsigned lowbits;
    unsigned hi;
    int id;

    f = (u32)LDEFIVAL(T_SRC(t));

    TupRemoveSrc(t, T_SRC(t));            // [codegen 4/6] orig extracts kind/lowbits/hi AFTER the two calls, f kept in ebx
    OmpUnlinkFree(def);
    kind = f & 0x60;
    lowbits = f & 0x1f;
    hi = (f & 0xf00) >> 8;
    if (kind == 0x40) {
        id = OmpAtomicTab1[(lowbits == 8) + hi * 2];
    } else {
        int lg = 0;
        while (lowbits >>= 1) lg++;
        id = OmpAtomicTab2[lg + ((kind == 0x20) + hi * 2) * 4];
    }
    TupChangeToCall(t, OPCALL, TupMakeUserAddr(OmpLibHelper(id)), 0);
    return next;
}

// 10baeb00  OmpDoFlush: pass each flushed variable's size, count first
TUPLE* __fastcall OmpDoFlush(TUPLE* t)
{
    TUPLE* l;
    TUPLE* nx;
    int count = 0;
    TUPLE* next;
    TUPLE* c;
    TUPLE* tmp;

    T_INTRIN(t) = 0x6f9;
    l = T_SRC(t);
    if (!l) {
        // [codegen: inline other modules' helpers] orig inlines OmpFence's two TK_INTRINSIC tuples
        TUPLE* a = TupAlloc(TK_INTRINSIC);
        a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x218;
        TupAppendSrcInstrMemRefRegs(a);
        if (TupInsertBefore) { TUPLE* prev = T_PREV(t);
            T_PREV(a) = prev; T_PREV(t) = a; T_NEXT(a) = t; T_NEXT(prev) = a; }
        T_LINE(a) = (u16)LineOffset;
        a = TupAlloc(TK_INTRINSIC);
        a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x5f9;
        TupAppendSrcInstrMemRefRegs(a);
        if (TupInsertAfter) { TUPLE* nx2 = T_NEXT(t);
            T_NEXT(a) = nx2; T_NEXT(t) = a; T_PREV(a) = t; T_PREV(nx2) = a; }
        T_LINE(a) = (u16)LineOffset;
    } else {
        do {
            TUPLE* def = LDEF(l);
            u32 sz = (u32)L_SYM(LDEFSRC(l))->size;
            TUPLE* k;
            __int64 v = TupFixIval(sz, TyPtrType);
            TUPLE* ic;
            TUPLE* a;
            SYM* t1;
            nx = T_NEXT(l);
            ic = TupMakeIntConst(TyPtrType, v);
            // orig inlines TupMakeTmpUnary(OPARG): SymMakeTmpReg + TK_REG leaf + TupMakeUnary@24 + tmp->def
            t1 = SymMakeTmpReg(TyPtrType);
            a = TupAlloc(TK_REG);
            T_OP(a) = OPREG; T_TY(a) = TyPtrType;
            a->u.reg.sym = t1; a->u.reg.reg = t1;
            a = TupMakeUnary(OPARG, TyPtrType, a, ic, TupInsertBefore, def);
            t1->def = a;
            k = OmpAttach(T_DST(a));
            T_NEXT(k) = T_NEXT(l);
            T_NEXT(l) = k;
            count++;
            l = nx;
        } while (l);
    }
    c = TupMakeIntConst(0x1004, count);
    {   // orig inlines TupMakeTmpUnary for the count argument
        SYM* t2 = SymMakeTmpReg(0x1004);
        tmp = TupAlloc(TK_REG);
        T_OP(tmp) = OPREG; T_TY(tmp) = 0x1004;
        tmp->u.reg.sym = t2; tmp->u.reg.reg = t2;
        tmp = TupMakeUnary(OPARG, 0x1004, tmp, c, TupInsertBefore, t);
        t2->def = tmp;
    }
    TupPrependSrc(t, OmpAttach(T_DST(tmp)));
    next = T_NEXT(t);
    if (Wvm_flag) {
        struct { char* data; int len; int cap; }* s = getmem(7, 12);
        SSR* helper;
        SYM* v;
        TUPLE* u;
        char* blob;
        unsigned long token;
        OmpGetCallSymbolInfo(OMPH_FLUSH);
        s->len = 0; s->cap = 0x10;
        s->data = getmem(7, 0x10);
        token = WvmGetCorsigFromTupleList((SIGBUF*)s, 0, T_SRC(t));
        helper = OmpLibHelper(OMPH_FLUSH);
        DWORDAT(t, 0x38) = (unsigned)helper;
        blob = getmem(0, s->len + 4);
        memcpy(blob + 4, s->data, s->len);
        *(unsigned*)blob = BYTEAT(s, 4);
        OmpGetLibHelperMetadata(helper, OMPH_FLUSH, token, blob);
        v = SymMakeUserVar((SSR*)helper);
        // [codegen: inline other modules' helpers] orig inlines this last TupMakeTmpUnary too
        {
            SYM* t3 = SymMakeTmpReg(v->ty);
            TUPLE* reg3 = TupAlloc(TK_REG);
            T_OP(reg3) = OPREG; T_TY(reg3) = v->ty;
            reg3->u.reg.sym = t3; reg3->u.reg.reg = t3;
            u = TupMakeUnary(OPARG, v->ty, reg3, SL(v), TupInsertBefore, t);
            t3->def = u;
        }
        TupAppendSrc(t, OmpAttach(T_DST(u)));
    }
    return next;
}

// 10baf080  OmpDoBarrier
TUPLE* __fastcall OmpDoBarrier(TUPLE* t)
{
    TUPLE* call = OmpMakeHelperCall(OMPH_BARRIER, TupInsertBefore, t);
    OmpUnlinkFree(t);
    return T_NEXT(call);
}

// 10baf0c0  OmpMakeHelperCall: a call to the helper's library entry, fenced when the helper must not be reordered
TUPLE* __fastcall OmpMakeHelperCall(enum OMPHELPER_ENUM id, TUPINSERTFN insert, TUPLE* where)
{
    SSR* helper = OmpLibHelper(id);
    TUPLE* addr = TupMakeUserAddr(helper);
    TUPLE* call = TupMakeCall(OPCALL, 0x8000, 0, addr, 0, insert, where);   // [I] void-typed call, no result
    if (OmpHelperArray[id].fenceCall) {
        TUPLE* a = TupAlloc(TK_INTRINSIC);  // [codegen: inline other modules' helpers] orig builds fence inline
        a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x218;
        TupAppendSrcInstrMemRefRegs(a);
        if (insert) { TUPLE* prev = T_PREV(call);   // orig: dead `if (insert)` + inlined TupInsertBefore
            T_PREV(a) = prev; T_PREV(call) = a; T_NEXT(a) = call; T_NEXT(prev) = a; }
        T_LINE(a) = (u16)LineOffset;
        a = TupAlloc(TK_INTRINSIC);
        a->u.h.iflags |= 1; T_OP(a) = OPINTRINSIC; T_TY(a) = 0x8000; T_INTRIN(a) = 0x5f9;
        TupAppendSrcInstrMemRefRegs(a);
        if (insert) { TUPLE* nx = T_NEXT(call);   // orig: dead `if (insert)` + inlined TupInsertAfter
            T_NEXT(a) = nx; T_NEXT(call) = a; T_PREV(a) = call; T_PREV(nx) = a; }
        T_LINE(a) = (u16)LineOffset;
    }
    return call;
}

// 10baf190  OmpLibHelper: the library entry SSR of a helper; /clr marks it and attaches metadata once
SSR* __fastcall OmpLibHelper(enum OMPHELPER_ENUM id)
{
    const char* name = Wvm_flag ? OmpHelperArray[id].wvmName : OmpHelperArray[id].name;
    SSR* s = libentry((char*)name, 0, 0);

    if (Wvm_flag) {
        if (!(s->flags & 0x200000)) {
            if (!OmpHelperArray[id].managed) {
                OmpGetLibHelperMetadata(s, id, 0, 0);
                return s;
            }
        } else if (!OmpHelperArray[id].managed) {
            return s;
        }
        s->flags |= 0x40;
    }
    return s;
}

// 10baf200  OmpGetLibHelperMetadata: /clr member ref + DecoratedNameAttribute for a helper
void __fastcall OmpGetLibHelperMetadata(SSR* ssr, enum OMPHELPER_ENUM id, unsigned long token, void* sig)
{
    OMPHELPERINFO* h = &OmpHelperArray[id];
    int enc = WvmEncodeOmpArg(h->argEnc);
    int params = WvmEncodeOmpParams((char*)h->params, h->nargs);
    int ref = IMetaAddNewMemberRef((char*)Module + 0x2dc, (char*)h->name, h->nargs, token,
                                   h->managed ? sig : 0, enc, params, (char*)Module + 0x318, 0, 1, 0);
    IMetaAddCustomAttribute((CILMETASCOPE*)((char*)Module + 0x2dc), ref, (unsigned*)((char*)Module + 0x31c), (char*)h->wvmName, L"Microsoft.VisualC.DecoratedNameAttribute", 1);
    if (h->managed) {
        DWORDAT(ssr, 0x47) = ref;
        ssr->flags |= 0x1200000;
        return;
    }
    DWORDAT(*(void**)((char*)ssr + 0x4c), 0x10) = ref;
    BYTEAT(*(void**)((char*)ssr + 0x4c), 0x14) = 6;
    ssr->flags |= 0x1200000;
}

// 10baf2e0  OmpGetCallSymbolInfo: a fresh "<name>$VarArgs$<n>" label-class SSR holding the call's name
SSR* __fastcall OmpGetCallSymbolInfo(enum OMPHELPER_ENUM id)
{
    extern const char OmpVarArgsSuffix[];   // [codegen 12.5] an extern array, not a literal: LTCG keeps the strlen loop
    char buf[0x20];                         // [I] size: the original uses alloca for the formatted name
    char* name;
    SSR* s;
    size_t len;
    char* copy;

    len = strlen(OmpHelperArray[id].name) + strlen(OmpVarArgsSuffix) + 16;
    name = (char*)_alloca(len);
    sprintf_s(name, len, "%s%s$%d", OmpVarArgsSuffix, OmpHelperArray[id].name, OmpVarArgsCounter++);
    s = newnametab(Symtab0, 3, 4, 2, 4, 1, 0, 0);
    BYTEAT(s, 0x31) = 0;
    len = strlen(name) + 1;
    copy = getmem(4, (int)len);
    memcpy(copy, name, len);
    PTRAT(s, 4) = copy;
    return s;
}

// 10baf3d0  OmpAddSymArg: pass the value of `s` as the next argument
void __fastcall OmpAddSymArg(TUPLE* call, SYM* s)
{
    // [codegen 11: inline TupMakeSymSimple + TupMakeTmpUnary] the original builds both leaves by hand
    TUPLE* leaf = TupAlloc(TK_SYM);
    TUPLE* arg;
    SYM* tmp;
    leaf->u.h.opcode = SE_OPCODE(s);
    leaf->u.h.type = s->ty;
    leaf->u.sym.u.sym = s;
    tmp = SymMakeTmpReg(s->ty);
    arg = TupAlloc(TK_REG);
    arg->u.h.opcode = OPREG;
    arg->u.h.type = s->ty;
    arg->u.reg.sym = tmp;
    arg->u.reg.reg = tmp;
    arg = TupMakeUnary(OPARG, s->ty, arg, leaf, TupInsertBefore, call);
    tmp->def = arg;
    OmpPushArg(call, T_DST(arg));
}

// 10baf480  OmpAddSymAddrArg: pass the address of `s` (a pointer-typed argument)
void __fastcall OmpAddSymAddrArg(TUPLE* call, SYM* s)
{
    // [codegen: inline other modules' helpers] orig builds the arg tuple by hand: DATAADDR leaf, SymMakeTmpReg,
    // TK_REG leaf, then TupMakeUnary@24 and tmp->def (not TupMakeTmpUnary)
    TUPLE* leaf = TupAlloc(TK_DATAADDR);
    TUPLE* arg;
    SYM* tmp;
    TUPLE* reg;
    T_OP(leaf) = SE_OPCODE(s);
    T_TY(leaf) = TyPtrType;
    L_SYM(leaf) = s;
    tmp = SymMakeTmpReg(TyPtrType);
    reg = TupAlloc(TK_REG);
    T_OP(reg) = OPREG;
    T_TY(reg) = TyPtrType;
    reg->u.reg.sym = tmp;
    reg->u.reg.reg = tmp;
    arg = TupMakeUnary(OPARG, TyPtrType, reg, leaf, TupInsertBefore, call);
    tmp->def = arg;
    BYTEAT(L_SYM(T_DST(arg)), 7) |= 0x20;
    OmpPushArg(call, T_DST(arg));
}

// 10baf550  OmpAddIntConstArg: pass an integer constant of type `ty` as the next argument
void __fastcall OmpAddIntConstArg(TUPLE* call, unsigned short ty, __int64 v)
{
    // [codegen 11: inline TupMakeIntConst + TupMakeTmpUnary] the original builds both leaves by hand
    TUPLE* c = TupAlloc(TK_ICONST);
    TUPLE* arg;
    SYM* tmp;
    __int64 fixed = TupFixIval(v, ty);
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = fixed;
    tmp = SymMakeTmpReg(ty);
    arg = TupAlloc(TK_REG);
    arg->u.h.opcode = OPREG;
    arg->u.h.type = ty;
    arg->u.reg.sym = tmp;
    arg->u.reg.reg = tmp;
    arg = TupMakeUnary(OPARG, ty, arg, c, TupInsertBefore, call);
    tmp->def = arg;
    OmpPushArg(call, T_DST(arg));
}
