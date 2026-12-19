// c2.dll warn.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\warn.obj): the flow-graph based warnings the
// back end emits: C4700/C4701 (uninitialised locals), C4702 (unreachable code), C4715/C4716/C4722 (missing return),
// plus the pragma canonicalisation and the "virtual constant fold" of compare branches they need.
// FIRST DRAFT written from the Ghidra decompilation and the disassembly; per-function status in warn.md.
// Functions in original address order. [I] marks inferred places.
#include "c2.h"
#include <stdio.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4142 4005)
#define ICE_FILE C2_SRCDIR L"warn.c"

// ---- types / fields (il.h) ----------------------------------------------------------------------------------
// il.h SYM +0x34 (the vinfo/gflags union): this module numbers the automatic variables 1..n in it
// (EnumerateAutomatics; 0 = not tracked). Members of one equivalence chain (base/equivNext) get consecutive numbers.
#define WSYM_IDX(s)     (*(u32*)((char*)(s) + 0x34))
// il.h BLOCK 0x2c..0x4c: this module's dataflow sets (all SBV*, kind 8). Existing union members are named after other
// passes; this module's meaning: 0x2c defs in the block, 0x30 upward exposed uses (later: the uses still to report),
// 0x38/0x3c forward in/out sets ("definitely assigned"), 0x48/0x4c backward in/out sets ("may be used before set").
#define WBLK_DEF(b)     ((b)->gLiveIn)
#define WBLK_USE(b)     ((b)->gSet30)
#define WBLK_FIN(b)     ((b)->sjAvail)
#define WBLK_FOUT(b)    ((b)->sj3c)
#define WBLK_BIN(b)     ((b)->liveIn)
#define WBLK_BOUT(b)    ((b)->liveOut)
// il.h INSTRHDR.seqno (+0x1c/+0x1d, bytes): this module's per-instruction marks, cleared by WrnUninitGenKill:
//   +0x1c bit0 the instruction uses a tracked sym; +0x1d bit0 defines one (dst), bit1 takes the address of one
//   (data address), bit2 OPCATCH defines the catch object, bit3 kills everything (asm, intrinsic 0xdb)
#define WTUP_B1C(t)     (*((u8*)(t) + 0x1c))
#define WTUP_B1D(t)     (*((u8*)(t) + 0x1d))
// il.h GRNODE.flags (BLOCK.n.flags) bits as this module uses them: 0x01 reachable, 0x02 visited, 0x10 returns the
// function's own value (recursion), 0x20, 0x1000 no return (ends in exit/longjmp-like). ARC.f10 bits: 0x01 live arc,
// 0x40 ignored for the return analysis, 0x200 back arc, 0x10/0x20/0x1000 copied from the source block.
// tuple shorthands (used only here)
#define W_OPC(t)        ((t)->u.h.opcode)
#define W_KIND(t)       ((t)->u.h.kind)
#define W_NEXT(t)       ((t)->u.h.next)
#define W_PREV(t)       ((t)->u.ins.prev)
#define W_SRC(t)        ((t)->u.instr.src)
#define W_DST(t)        ((t)->u.instr.dst)
#define W_ISINS(t)      (((t)->u.h.iflags & 1) != 0)
#define W_LSYM(l)       ((l)->u.sym.u.sym)
#define W_INTRIN(t)     ((t)->u.intrin.intrin)
#define W_LINE(t)       ((t)->u.ins.line)
#define W_FIRSTBLK(f)   ((BLOCK*)(f)->fg->g.first)
#define W_LASTBLK(f)    ((BLOCK*)(f)->fg->g.last)
#define W_FIRSTTUP(b)   (W_NEXT((b)->first))
// warning-pragma opcodes (c2 IL pragma tuples, kind TK_PRAGMA): 0x305/0x306 push/pop of a warning disable, 0x309/0x30a
// the same for a second pragma, 0x310 a flag pragma (operand 0 = end, 1 = begin) [I names]
enum { WOP_DIS_BEGIN = 0x305, WOP_DIS_END = 0x306, WOP_DIS2_BEGIN = 0x309, WOP_DIS2_END = 0x30a, WOP_FLAG = 0x310,
       WOP_NOP = 0x2a4 };

// ---- file-scope helpers -----------------------------------------------------------------------------------------
// the "ordinary branch / goto" test c2 spells out in several places: a TK_BRANCH with no condition setter that is not
// OPONERROR and not one of the WVM (0x316..0x476) opcodes except 4 of them [I meaning]
__forceinline static int W_IsPlainGoto(TUPLE* t)
{
    u32 op = W_OPC(t);
    return W_KIND(t) == TK_BRANCH && t->u.br.ccsetters == 0 && op != 0x2c6 &&
           (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409);
}
// two byte ranges of one equivalence class overlap (the open-coded test in DstSym, HasDef, QuestionIsC4701 ...)
__forceinline static int W_Overlap(SYM* a, SYM* b)
{
    return a->offset < b->offset + b->size && b->offset < a->offset + a->size;
}
// the last instruction of a block, scanning back from end->prev; 0 when the block has none
__forceinline static TUPLE* W_LastInstr(BLOCK* b)
{
    TUPLE* t;
    for (t = W_PREV(b->end); t; t = W_PREV(t)) {
        if (W_ISINS(t))
            return t;
        if (W_KIND(t) == TK_BLOCK)
            break;
    }
    return 0;
}
// set the current source line from a tuple's line offset
__forceinline static void W_SetLine(FUNC* f, TUPLE* t)
{
    if (W_LINE(t) != 0) {
        LineOffset = (u16)W_LINE(t);
        LineNumber = f->baseLine + (u16)W_LINE(t);
    }
}
// MultiByteToWideChar(CP_UTF8, ...) of the symbol name into Tmp_wbufname, then warning(code, name) (inlined copies of
// c2's und_name_aux + MultiByteToWideChar + warning sequence)
__forceinline static void W_WarnName(unsigned level, int code, SSR* ssr, int a2, int a3)
{
    char* name = und_name_aux(ssr, a2, a3);
    MultiByteToWideChar(0xfde9, 0, name, -1, Tmp_wbufname, 0x1020);
    warning(level, code, Tmp_wbufname);
    return;
}
// unlink and free a tuple (the inlined list removal before TupFree)
__forceinline static void W_RemoveTuple(TUPLE* t)
{
    TUPLE* next = W_NEXT(t);
    W_NEXT(W_PREV(t)) = next;
    W_PREV(next) = W_PREV(t);
    TupFree(t);
}
// insert tuple t before / after tuple at in the stream (the inlined TupInsertBefore/After)
__forceinline static void W_InsBefore(TUPLE* at, TUPLE* t)
{
    W_PREV(t) = W_PREV(at);
    W_PREV(at) = t;
    W_NEXT(t) = at;
    W_NEXT(W_PREV(t)) = t;
}
__forceinline static void W_InsAfter(TUPLE* at, TUPLE* t)
{
    W_NEXT(t) = W_NEXT(at);
    W_NEXT(at) = t;
    W_PREV(t) = at;
    W_PREV(W_NEXT(t)) = t;
}
// the pragma tuples this module makes: TupAlloc(TK_PRAGMA), opcode, no line
__forceinline static TUPLE* W_MakePragma(int op)
{
    TUPLE* t = TupAlloc(TK_PRAGMA);
    W_OPC(t) = op;
    W_LINE(t) = 0;
    return t;
}

// 10bf7e00: entry point of the module: build a minimal flow graph for the function and run the warning passes
void __fastcall WrnEmitWarnings(FUNC* f)
{
    if (f->flags & FUNCF_NOOPT)
        return;
    WrnSymListFree = 0;
    if ((Module->flags444 & 4) && (f->flags2 & FUNCF2_WVMSAFE))
        return;
    FgFreeExistingGraph(f);
    WrnCanonicalizeWarnPragmas(f);
    FgBuildFlowGraphMinimal(f);
    if (FgNoFatalNumberBlocks(f) && FgBlockCount < 32000u) {
        WrnPrepareFlowGraph(f);
        WrnUnreachable(f);
        WrnVirtualConstantFoldCompareMarkArcs(f, 0);
        WrnVirtualConstantFoldComparePropagateVisited(f);
        WrnVirtualConstantFoldCompareMarkArcs(f, 1);
        WrnReturn(f);
        if (Wvm_flag != 0 && FuncHasScopeExitFlow(f)) {
            FgNaturalLoopRecog(f);
            WrnFixExitGotoArcs(f);
            WrnVirtualConstantFoldCompare(f);
        }
        WrnUninitSyms(f);
    }
    FgFreeExistingGraph(f);
    WrnRemoveWarnPragmas(f);
    freememInl(7);
    freememInl(8);
}

// 10bf7f50: C4700/C4701 driver: number the automatics, per-block gen/kill, backward then forward propagation, emit
void __fastcall WrnUninitSyms(FUNC* f)
{
    unsigned long n;
    BLOCK* first;
    SBV* bv;
    if ((Module->flags444 & 4) && (f->flags2 & FUNCF2_WVMSAFE))
        return;
    if ((FWvmManagedNative != 0 || Wvm_flag != 0) && ((f->flags & FUNCF_EH20) || (f->entry->flags & 0x1000)))
        WrnFixWVMEhFlow(f);
    n = EnumerateAutomatics();
    if (n == 0)
        return;
    WrnAutoSyms = (SYM**)getmem(7, n * 4 + 4);
    WrnUninitGenKill(f, n);
    PropagateSetsBackwards(W_LASTBLK(f));
    first = W_FIRSTBLK(f);
    if (WBLK_BIN(first)->head != 0) {
        PropagateSetsForwards(first, (int)WBLK_BIN(first));
        bv = SbvCreateFrom(WBLK_BIN(first));
        ComputeMinimalSets(first);
        LgFindReachableGraph(f->fg);
        EmitUninitWarnings(f, bv, n, 0);
        if (bv != 0) {
            SbvFreeList(bv);
            *(SBV**)bv = rgbvFreeList[bv->kind];
            rgbvFreeList[bv->kind] = bv;
        }
        LgFreeReachInfoGraph(f->fg);
    }
}

// 10bf8050: number every automatic variable (SK_AUTO with a front-end symbol, not a compiler temp: ssr->subcls == 0) in
// WSYM_IDX, equivalence chains consecutively; everything else gets 0. Returns the count.
unsigned long __fastcall EnumerateAutomatics(void)
{
    WRNPOOL* p;
    unsigned long n = 0;
    for (p = (WRNPOOL*)BESymTab->poolHead; p != 0; p = p->next) {
        SYM* s;
        for (s = p->slots; s < p->end; s++) {
            SYM* base;
            if (s->kind == SK_FREE)
                continue;
            base = s->base;
            if (base == s) {
                SYM* m;
                if (base->ssr == 0 || s->ssr->subcls != 0 || s->kind != SK_AUTO) {
                    m = s;
                    do {
                        WSYM_IDX(m) = 0;
                        m = m->equivNext;
                    } while (m != 0);
                } else {
                    m = s;
                    do {
                        n++;
                        WSYM_IDX(m) = n;
                        m = m->equivNext;
                    } while (m != 0);
                }
            }
        }
    }
    return n;
}

// 10bf80c0: push sym on a WRNSYMLIST, reusing a node from the free list
void __fastcall WrnAddToSymList(WRNSYMLIST** head, SYM* s)
{
    WRNSYMLIST* n = WrnSymListFree;
    SYM* sym;
    TUPLE* oldhead;
    if (n != 0)
        WrnSymListFree = n->next;
    else
        n = (WRNSYMLIST*)getmem(7, 8);
    sym = s;
    oldhead = *head;
    n->sym = sym;
    n->next = oldhead;
    *head = n;
}

// 10bf8100: per block, walking the instructions backwards: build the def set (WBLK_DEF) and the upward exposed use set
// (WBLK_USE). depth counts the enclosing warning-disable pragmas (uses inside them are not tracked).
void __fastcall WrnUninitGenKill(FUNC* f, unsigned long nAutos)
{
    BLOCK* b;
    int depth = 0;
    for (b = W_LASTBLK(f); b != 0; b = (BLOCK*)b->n.prev) {
        SBV* def = SbvCreateInl(8);
        SBV* use = SbvCreateInl(8);
        WBLK_DEF(b) = def;
        WBLK_USE(b) = use;
        if (b->n.flags & 1) {
            WRNSYMLIST* list = 0;
            TUPLE* t;
            for (t = W_PREV(b->end); t != b->first; t = W_PREV(t)) {
                u32 op = W_OPC(t);
                u8 kind;
                TUPLE* l;
                if (op == WOP_DIS_BEGIN)
                    depth--;
                else if (op == WOP_FLAG) {
                    if (t->u.ins.x20.operand == 0)
                        depth++;
                    else
                        depth--;
                }
                else if (op == WOP_DIS_END)
                    depth++;
                if (!W_ISINS(t))
                    continue;
                kind = W_KIND(t);
                WTUP_B1C(t) = 0;
                WTUP_B1D(t) = 0;
                if (kind == TK_TUPLIST && op == OPASM) {
                    SbvSetAll(def, nAutos + 1);
                    SbvFreeList(use);
                    WTUP_B1D(t) |= 8;
                    continue;
                }
                if (op == OPCATCH && *(int*)(*(char**)t->u.eh.aux + 0x14) != 0) {
                    WrnUninitGenKillCatch(t, def, use);
                    continue;
                }
                if (kind == TK_INTRINSIC) {
                    if (WrnUninitGenKillIntrinsic(t, def, use, nAutos, &list) == 1)
                        continue;
                }
                for (l = W_DST(t); l != 0; l = W_NEXT(l)) {
                    if (W_KIND(l) == TK_SYM)
                        WrnUninitGenKillDstSym(l, t, def, use);
                }
                if (op == OPARG) {
                    TUPLE* s0 = W_SRC(t);
                    if (W_KIND(s0) == TK_DATAADDR) {
                        SYM* s = W_LSYM(s0);
                        if (WSYM_IDX(s) != 0) {
                            WRNSYMLIST* n;
                            for (n = list; n != 0; n = n->next)
                                if (n->sym == s)
                                    break;
                            if (n != 0) {
                                if (depth == 0)
                                    WrnUninitGenKillSrcSym(s0, t, def, use, 0);
                                goto after_srcs;
                            }
                        }
                    } else if (W_KIND(s0) == TK_SYM) {
                        TUPLE* scratch;
                        TUPLE* u = TupFindUseSym(t, W_LSYM(W_DST(t)), &scratch);
                        int skip = 0;
                        if (W_KIND(u) == TK_CALL && W_KIND(W_SRC(u)) == TK_CODEADDR) {
                            SSR_FUNC* callee = (SSR_FUNC*)W_LSYM(W_SRC(u));     // code-address leaf: +0x18 is an SSR
                            if (callee != 0 && (callee->attr & 0x4000) && callee->outlined != 0 &&
                                ((u8*)callee->outlined)[0x11] != 0)
                                skip = 1;
                        }
                        if (!skip && W_OPC(u) == OPINTRINSIC && W_INTRIN(u) == 0x5fd)
                            skip = 1;
                        if (skip)
                            goto after_srcs;
                    }
                }
                for (l = W_SRC(t); l != 0; l = W_NEXT(l)) {
                    if (W_KIND(l) == TK_SYM) {
                        if (depth == 0)
                            WrnUninitGenKillSrcSym(l, t, def, use, 0);
                    } else if (W_KIND(l) == TK_DATAADDR)
                        WrnUninitGenKillSrcDataAddr(l, t, def, use);
                }
after_srcs:
                // an OPARG of a data address ends the pending address list entry for that sym
                if (op == OPARG && W_KIND(W_SRC(t)) == TK_DATAADDR) {
                    SYM* s = W_LSYM(W_SRC(t));
                    if (WSYM_IDX(s) != 0 && list != 0) {
                        WRNSYMLIST* n;
                        for (n = list; n != 0; n = n->next)
                            if (n->sym == s)
                                break;
                        if (n != 0) {
                            if (list->sym != s) {
                                WRNSYMLIST* prev = list;
                                n = prev->next;
                                while (n->sym != s) {
                                    prev = n;
                                    n = n->next;
                                }
                                prev->next = n->next;
                            } else
                                list = n->next;
                            n->next = WrnSymListFree;
                            WrnSymListFree = n;
                        }
                    }
                }
            }
        }
    }
}

// 10bf8410: OPCATCH defines the catch object (its SYM): same as a dst sym
void __fastcall WrnUninitGenKillCatch(TUPLE* t, SBV* def, SBV* use)
{
    // t->u.eh.aux -> EHAUX.f00 = EHCATCH; EHCATCH.obj (+0x14) = the catch object's SSR; SSR.sym (+0x10)
    SSR* obj = *(SSR**)(*(char**)t->u.eh.aux + 0x14);
    SYM* s = obj->sym;
    SYM* m;
    u32 idx;
    if ((idx = *(volatile u32*)((char*)s + 0x34)) != 0) {
        for (m = s->base; m != 0; m = m->equivNext) {
            idx = WSYM_IDX(m);
            if (s == m || W_Overlap(s, m)) {
                SBVNODE* node = SbvGetOrAddNode(def, idx);
                node->bits |= BIT_masks[idx & 63];
                SbvClrBit(use, idx);
            }
        }
        WTUP_B1D(t) |= 4;
    }
}

// 10bf84a0: intrinsics: 0xdb (an unknown-effects intrinsic, [I]) kills everything; 0x21b records an address-taken
// local (a data-address argument) on the pending list. Returns 1 when the instruction is fully handled.
int __fastcall WrnUninitGenKillIntrinsic(TUPLE* t, SBV* def, SBV* use, unsigned long n, WRNSYMLIST** plist)
{
    int intrin = (int)W_INTRIN(t);
    if (intrin != 0xdb) {
        if (intrin == 0x21b) {
            // src[0]'s sym is defined by a tuple whose first src is the data address of the local
            TUPLE* d = W_LSYM(W_SRC(t))->def;
            TUPLE* a = W_SRC(d);
            if (W_KIND(a) == TK_DATAADDR) {
                SYM* s = W_LSYM(a);
                if (WSYM_IDX(s) != 0) {
                    if (s->base == s && WrnIsEmptyClass(s, s->ty))
                        return 0;
                    WrnAddToSymList(plist, s);
                }
            }
        }
        return 0;
    }
    SbvSetAll(def, n + 1);
    SbvFreeList(use);
    WTUP_B1D(t) |= 8;
    return 1;
}

// 10bf8520: a dst sym of the instruction defines it (and the overlapping members of its chain): into def, out of use
void __fastcall WrnUninitGenKillDstSym(TUPLE* leaf, TUPLE* t, SBV* def, SBV* use)
{
    SYM* s = W_LSYM(leaf);
    SYM* m;
    u32 idx;
    if ((idx = *(volatile u32*)((char*)s + 0x34)) != 0) {
        for (m = s->base; m != 0; m = m->equivNext) {
            idx = WSYM_IDX(m);
            if (s == m || W_Overlap(s, m)) {
                SBVNODE* node = SbvGetOrAddNode(def, idx);
                node->bits |= BIT_masks[idx & 63];
                SbvClrBit(use, idx);
            }
        }
        WTUP_B1D(t) |= 1;
    }
}

// 10bf85b0: a src sym is an upward exposed use (unless the type is an empty class of its own base)
void __fastcall WrnUninitGenKillSrcSym(TUPLE* leaf, TUPLE* t, SBV* def, SBV* use, int unused)
{
    unsigned short ty = leaf->u.h.type;
    SYM* s = W_LSYM(leaf);
    u32 idx;
    if ((s->base != s || !WrnIsEmptyClass(s, ty)) && (idx = WSYM_IDX(s)) != 0) {
        WrnAutoSyms[idx] = s;
        WrnAutoSyms[WSYM_IDX(s->base)] = s->base;
        {
            SBVNODE* node = SbvGetOrAddNode(use, idx);
            node->bits |= BIT_masks[idx & 63];
        }
        WTUP_B1C(t) |= 1;
    }
}

// 10bf8630: an "empty class": type 0x6001, or class 6/7 of size 1 (aggregate placeholder) [I]
int __fastcall WrnIsEmptyClass(SYM* s, unsigned short ty)
{
    if (ty == 0x6001)
        return 1;
    if (TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) {
        if (TY_SIZE(ty) == 1)
            return 1;
    }
    return 0;
}

// 10bf8660: the address of a sym is taken: every member of its chain becomes defined (into def, out of use)
void __fastcall WrnUninitGenKillSrcDataAddr(TUPLE* leaf, TUPLE* t, SBV* def, SBV* use)
{
    SYM* s = W_LSYM(leaf);
    SYM* m;
    if (WSYM_IDX(s) != 0) {
        for (m = s->base; m != 0; m = m->equivNext) {
            u32 idx = WSYM_IDX(m);
            SbvSetBitInl(idx, def);
            SbvClrBitInl(use, idx);
        }
        WTUP_B1D(t) |= 2;
    }
}

// 10bf8740: forward pass: per block 0x38 = in, 0x3c = out ("assigned on every path"), iterated to a fixed point,
// intersected with the backward result. Starts at the entry block.
// SbvCmp is noinline in bitvect.obj but the original inlines it here as a node-by-node compare
__forceinline static char WarnSbvCmp(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* y = b->head;
    while (y) {
        if (!x || y->base != x->base || y->bits != x->bits)
            return 0;
        y = y->next;
        x = x->next;
    }
    return x == 0;
}
void __fastcall PropagateSetsForwards(BLOCK* first, int x)
{
    BLOCK* b;
    SBV* tmp;
    int changed;
    for (b = first; b != 0; b = (BLOCK*)b->n.next) {
        SBV* o = SbvCreateInl(8);
        SBV* c;
        WBLK_FIN(b) = o;
        c = SbvCreateInl(WBLK_DEF(b)->kind);
        SbvCopy(WBLK_DEF(b), c);
        WBLK_FOUT(b) = c;
    }
    tmp = SbvCreateInl(8);
    do {
        changed = 0;
        for (b = (BLOCK*)first->n.next; b != 0; b = (BLOCK*)b->n.next) {
            ARC* a;
            SbvFreeListInl(tmp);
            for (a = (ARC*)b->n.preds; a != 0; a = (ARC*)a->e.next_pred) {
                BLOCK* src;
                if (!(a->f10 & 1))
                    continue;
                src = (BLOCK*)a->e.src;
                // skip the back arc of a loop whose header is this block (the loop is entered from inside)
                if (b->lploop != 0 && b->lploop->blocks->block == b && src->lploop != 0 &&
                    src->lploop == b->lploop)
                    continue;
                if (src->lploop != 0) {
                    LPLOOP* l;
                    for (l = b->lploop; l != 0; l = l->outer)
                        if (l == src->lploop)
                            break;
                    if (l == 0)
                        SbvOr(WBLK_FOUT(src->lploop->latch), tmp);      // leaving a loop: its exit state
                }
                SbvOr(WBLK_FOUT(src), tmp);
            }
            SbvAnd(WBLK_BIN(b), tmp);
            if (WarnSbvCmp(WBLK_FIN(b), tmp) == 0) {
                SbvCopy(tmp, WBLK_FIN(b));
                SbvCopy(tmp, WBLK_FOUT(b));
                SbvOr(WBLK_DEF(b), WBLK_FOUT(b));
                changed = 1;
            }
        }
    } while (changed);
    SbvFreeInl(tmp);
}

// 10bf89a0: backward pass: 0x48 = in ("may be used before set"), 0x4c = out; in = (out - def) | use
void __fastcall PropagateSetsBackwards(BLOCK* last)
{
    BLOCK* b;
    SBV* tmp;
    int changed;
    for (b = last; b != 0; b = (BLOCK*)b->n.prev) {
        SBV* in = SbvCreateInl(WBLK_USE(b)->kind);
        SbvCopy(WBLK_USE(b), in);
        WBLK_BIN(b) = in;
        WBLK_BOUT(b) = SbvCreateInl(8);
    }
    tmp = SbvCreateInl(8);
    do {
        changed = 0;
        for (b = (BLOCK*)last->n.prev; b != 0; b = (BLOCK*)b->n.prev) {
            ARC* a;
            SbvFreeListInl(tmp);
            for (a = (ARC*)b->n.succs; a != 0; a = (ARC*)a->e.next_succ) {
                if (a->f10 & 1)
                    SbvOr(WBLK_BIN((BLOCK*)a->e.dst), tmp);
            }
            {
                SBVNODE* x = tmp->head;
                SBVNODE* y = WBLK_BOUT(b)->head;
                int eq = 1;
                while (y) {
                    if (!x || y->base != x->base || y->bits != x->bits) { eq = 0; break; }
                    x = x->next;
                    y = y->next;
                }
                if (eq && x != 0)
                    eq = 0;
                if (!eq) {
                SbvCopy(tmp, WBLK_BOUT(b));
                SbvCopy(tmp, WBLK_BIN(b));
                SbvMinus(WBLK_DEF(b), WBLK_BIN(b));
                SbvOr(WBLK_USE(b), WBLK_BIN(b));
                changed = 1;
                }
            }
        }
    } while (changed);
    SbvFreeInl(tmp);
}

// 10bf8bc0: restrict the backward sets to what the forward pass left unassigned
void __fastcall ComputeMinimalSets(BLOCK* first)
{
    BLOCK* b;
    for (b = first; b != 0; b = (BLOCK*)b->n.next) {
        SBV* src = WBLK_FIN(b);
        _ReadWriteBarrier();
        SbvAnd(src, WBLK_BIN(b));
        src = WBLK_FOUT(b);
        _ReadWriteBarrier();
        SbvAnd(src, WBLK_BOUT(b));
    }
}

// 10bf8bf0: per reachable block: the syms of bv still used before set there -> C4700 (WalkBlockAndEmit4700); what is
// left in bv afterwards is reported as C4701 (maybe uninitialised) when that warning is on
void __fastcall EmitUninitWarnings(FUNC* f, SBV* bv, unsigned long n, int x)
{
    BLOCK* b;
    for (b = W_FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        if (b->n.flags & 1) {
            SBV* use = WBLK_USE(b);
            SbvAnd(bv, use);
            if (use->head != 0) {
                SbvMinus(WBLK_BIN(b), use);
                if (use->head != 0)
                    WalkBlockAndEmit4700(f, b, use, bv, 0);
            }
            if (bv->head == 0)
                return;
        }
    }
    if (bv->head != 0 && (WillEmitWarning(4, 0x2bd) != 0 || RTC_Uninit != 0))
        Emit4701(f, bv, n);
}

// 10bf8c70: walk a block's instructions; for each src sym still in use: when the use is not a false positive
// (False4700 / ApparentlyLegalUseBeforeDef) emit C4700 and clear the sym (and its chain) from both sets
void __fastcall WalkBlockAndEmit4700(FUNC* f, BLOCK* b, SBV* use, SBV* bv, int x)
{
    TUPLE* t;
    int inCatch = 0;
    SYM** tab = WrnAutoSyms;
    for (t = W_FIRSTTUP(b); t != b->end; t = W_NEXT(t)) {
        TUPLE* l;
        if (W_OPC(t) == WOP_DIS_BEGIN) {
            inCatch = 1;
            continue;
        }
        if (W_OPC(t) == WOP_DIS_END)
            inCatch = 0;
        else if (inCatch > 0)
            continue;
        if (!W_ISINS(t) || WTUP_B1C(t) == 0)
            continue;
        W_SetLine(f, t);
        for (l = W_SRC(t); l != 0; l = W_NEXT(l)) {
            u32 idx;
            if ((W_KIND(l) == TK_SYM || W_KIND(l) == TK_DATAADDR) && (idx = WSYM_IDX(W_LSYM(l))) != 0 &&
                SbvTestBit(use, idx)) {
                if (False4700(f, b, idx) || ApparentlyLegalUseBeforeDef(t, l)) {
                    SbvClrBit(use, idx);
                } else {
                    SYM* m;
                    if (RTC_Uninit != 0) {
                        RtcUninitAddSym(tab[idx]);
                        tab = WrnAutoSyms;
                    }
                    if ((W_LSYM(l)->fl6 & 0x40) && !(f->flags2 & 0x1000)) {
                        int lvl = GetWarnLevel(0x2bc);
                        SetUserWarningLevel(14, 0x2bc);
                        warning(1, 0x2bc, und_namew(tab[idx]->base->ssr, 1));
                        ResetUserWarningLevel(lvl, 0x2bc);
                    } else {
                        W_WarnName((f->flags2 & 0x1000) ? 4 : 1, 0x2bc, tab[idx]->base->ssr, 1, 1);
                    }
                    tab = WrnAutoSyms;
                    for (m = tab[idx]->base; m != 0; m = m->equivNext) {
                        SbvClrBit(use, WSYM_IDX(m));
                        SbvClrBit(bv, WSYM_IDX(m));
                    }
                }
            }
        }
        if (use->head == 0)
            return;
    }
}

// 10bf8ee0: is the use of sym idx a false C4700: some other block that can reach this one (reach set of b) defines
// it (or this block can reach itself through a loop containing a question)
// FbvTestBit is noinline in bitvect.obj but the original inlines both tests here
__forceinline static unsigned char WarnFbvTestBit(unsigned n, FBV* v)
{
    return (unsigned char)((v->bits[n >> 6] & BIT_masks[n & 63]) != 0);
}
int __fastcall False4700(FUNC* f, BLOCK* b, unsigned long idx)
{
    SYM* s = WrnAutoSyms[idx];
    BLOCK* o;
    for (o = W_FIRSTBLK(f); o != 0; o = (BLOCK*)o->n.next) {
        int num = o->number;
        if (num == -1 || !WarnFbvTestBit(num, b->reach))
            continue;
        if (o != b) {
            if (!WarnFbvTestBit(b->number, o->dom)) {
                TUPLE* t;
                for (t = W_FIRSTTUP(o); t != o->end; t = W_NEXT(t)) {
                    if (W_ISINS(t) && WTUP_B1D(t) != 0 && WrnHasDefOfAutoSym(s, t) != 0)
                        return 1;
                }
            }
        } else if (o->lploop != 0 && WrnQuestionIsC4701(o, s))
            return 1;
    }
    return 0;
}

// 10bf8fe0: C4701: for the remaining syms (one per base, unless /RTCu covers it) find a use with no def reaching it
#include <intrin.h>
#pragma intrinsic(_BitScanForward)
// the original inlines SbvNextEx(0,&it); its body lives in bitvect.obj, which marks it noinline here
__forceinline static u32 WarnNextEx0(SBVITER* it)
{
    u32 lo = (u32)it->bits, hi = (u32)(it->bits >> 32);
    unsigned long i;
    int add, bit;
    SBVNODE* n;
    u32 r;
    if ((lo | hi) == 0) {
        n = it->node;
        if (!n) return (u32)-1;
        n = n->next;
        it->node = n;
        if (!n) return (u32)-1;
        lo = (u32)n->bits;
        hi = (u32)(n->bits >> 32);
        it->bits = n->bits;
    }
    if (lo != 0) {
        add = 0;
    } else {
        add = 32;
        lo = hi;
    }
    if (!_BitScanForward(&i, lo)) return (u32)-1;
    bit = (int)i + add;
    r = it->node->base + bit;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall Emit4701(FUNC* f, SBV* bv, unsigned long n)
{
    u32* byBase = (u32*)getmem(7, n * 4 + 4);       // base index -> index of the sym to report
    SBV* bases = SbvCreateInl(8);
    SBVITER it;
    unsigned i;
    u32 var;
    for (i = SbvNextEx(bv, &it); i != (unsigned)-1; i = WarnNextEx0(&it)) {
        SYM* s = WrnAutoSyms[i];
        SYM* base = s->base;
        if (!(base->ssr->attr & 0x40000) || RTC_Uninit != 0) {
            var = WSYM_IDX(s);
            SbvSetBitInl(WSYM_IDX(base), bases);
            byBase[WSYM_IDX(base)] = var;
        }
    }
    for (i = SbvNextEx(bases, &it); i != (unsigned)-1; i = WarnNextEx0(&it)) {
        BLOCK* b;
        for (b = W_FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next)
            b->n.flags &= ~2u;
        RecursivelyFindUseWithoutDef(f, W_FIRSTBLK(f), byBase[i]);
    }
    SbvFreeInl(bases);
}

// 10bf9270: depth first search from block b for the instruction that reads sym idx before any def: emits C4701 (701)
// there. Returns 1 when it found (and reported) one or must stop, 0 to keep looking
int __fastcall RecursivelyFindUseWithoutDef(FUNC* f, BLOCK* b, unsigned long idx)
{
    TUPLE* t;
    int depth = 0;
    ARC* a;
    b->n.flags |= 2;
    for (t = W_FIRSTTUP(b); t != b->end; t = W_NEXT(t)) {
        u32 op = W_OPC(t);
        if (op == WOP_DIS_BEGIN)
            depth++;
        else if (op == WOP_DIS_END)
            depth--;
        else if (op == WOP_FLAG) {
            if (t->u.ins.x20.operand != 0)
                depth++;
            else
                depth--;
        }
        if (depth <= 0 && W_ISINS(t) && (WTUP_B1C(t) != 0 || WTUP_B1D(t) != 0)) {
            TUPLE* l;
            W_SetLine(f, t);
            if (WTUP_B1C(t) != 0 || (WTUP_B1D(t) != 0 && (WTUP_B1D(t) & 2))) {
                for (l = W_SRC(t); l != 0; l = W_NEXT(l)) {
                    u8 k = W_KIND(l);
                    int check93fc = 0;
                    if (k == TK_SYM)
                        goto sym_use;
                    else if (k == TK_DATAADDR) {
                        if (!(WTUP_B1D(t) & 2))
                            goto sym_use;
                        check93fc = 1;
                    } else
                        continue;
                    goto data_addr;
sym_use:
                    if (WSYM_IDX(W_LSYM(l)) != 0) {
                        if (WSYM_IDX(W_LSYM(l)) == idx) {
                            SYM* base = WrnAutoSyms[idx]->base;
                            u32 baseIdx = WSYM_IDX(base);
                            if (ApparentlyLegalUseBeforeDef(t, l))
                                return 1;
                            if (RTC_Uninit != 0) {
                                RtcUninitAddSym(WrnAutoSyms[idx]);
                                if (WrnAutoSyms[baseIdx]->base->ssr->attr & 0x40000)
                                    return 1;
                            }
                            W_WarnName(4, 0x2bd, WrnAutoSyms[baseIdx]->ssr, 1, 1);
                            return 1;
                        }
                    } else
                        check93fc = 1;
data_addr:
                    if (check93fc && k == TK_DATAADDR && WSYM_IDX(W_LSYM(l)) != 0) {
                        SYM* s = W_LSYM(l);
                        SYM* target;
                        if (RTC_Uninit != 0 && (s->base->ssr->attr & 0x40000))
                            return 1;
                        target = WrnAutoSyms[idx];
                        if (s->base == target->base) {
                            if (s == target)
                                return 0;
                            if (s->offset < target->offset + target->size && target->offset < s->offset + s->size)
                                return 0;
                        }
                    }
                }
            }
            if (WTUP_B1D(t) != 0) {
                SYM* target = WrnAutoSyms[idx];
                u8 fl = WTUP_B1D(t);
                if (fl & 8)
                    return 0;
                if (!(fl & 4)) {
                    if (fl & 1) {
                        for (l = W_DST(t); l != 0; l = W_NEXT(l)) {
                            if (W_KIND(l) == TK_SYM) {
                                SYM* s = W_LSYM(l);
                                if (WSYM_IDX(s) != 0 && s->base == target->base) {
                                    if (s == target)
                                        return 0;
                                    if (s->offset < target->size + target->offset && target->offset < s->size + s->offset)
                                        return 0;
                                }
                            }
                        }
                    }
                } else {
                    SSR* obj = *(SSR**)(*(char**)t->u.eh.aux + 0x14);
                    SYM* s = obj->sym;
                    if (s->base == target->base) {
                        if (s == target)
                            return 0;
                        if (s->offset < target->size + target->offset && target->offset < s->size + s->offset)
                            return 0;
                    }
                }
            }
        }
    }
    // not found here: continue into the live successors, lowest block number first
    for (;;) {
        BLOCK* best = 0;
        int bestNum = 100000;
        for (a = (ARC*)b->n.succs; a != 0; a = (ARC*)a->e.next_succ) {
            BLOCK* d = (BLOCK*)a->e.dst;
            if (d->number != -1 && !(d->n.flags & 2) && (a->f10 & 1) && d->number < bestNum) {
                bestNum = d->number;
                best = d;
            }
        }
        if (best == 0)
            break;
        if (RecursivelyFindUseWithoutDef(f, best, idx) == 1)
            return 1;
    }
    return 0;
}

// 10bf9580: C4700 false positive: the use is an and/or/xor feeding straight back into the same variable (x &= x style
// idiom of the wvm/mm code), directly or through single-def temps, or the mm intrinsic variant below
int __fastcall ApparentlyLegalUseBeforeDef(TUPLE* t, TUPLE* leaf)
{
    SYM* ls;
    u8 found;
    TUPLE* cur;
    TUPLE* scratch;
    if (!(leaf->u.leaf.lflags & 0x20)) {
        ls = W_LSYM(leaf);
        found = (W_OPC(t) == OPAND || W_OPC(t) == OPOR || W_OPC(t) == OPXOR);
        cur = t;
        while (W_DST(cur) != 0 && ((1 << W_KIND(W_DST(cur))) & 6) && W_LSYM(W_DST(cur))->def != 0) {
            cur = TupFindUseSym(cur, W_LSYM(W_DST(cur)), &scratch);
            if (W_OPC(cur) == OPAND || W_OPC(cur) == OPOR || W_OPC(cur) == OPXOR)
                found = 1;
        }
        if (found && W_DST(cur) != 0 && W_KIND(W_DST(cur)) == TK_SYM) {
            SYM* d = W_LSYM(W_DST(cur));
            if (d->base == ls->base && (d == ls || (d->offset < ls->offset + ls->size && ls->offset < d->offset + d->size)))
                return 1;
        }
        return WrnIsMMIntrinApparentlyLegalUseBeforeDef(t, leaf) != 0;
    }
    return 0;
}

// 10bf9680: the intrinsic defines its first argument (these 6 mm intrinsics store through their arg)
int __fastcall WrnIsMMIntrinProvidesDefOfArg(TUPLE* t, TUPLE* leaf)
{
    if (W_KIND(t) == TK_INTRINSIC) {
        switch (W_INTRIN(t)) {
        case 0x1e8: case 0x1e9: case 0x257: case 0x295: case 0x296: case 0x297:
            return leaf == W_SRC(t);
        }
    }
    return 0;
}

// 10bf9770: the packed-bitfield (mm shift/pack) intrinsics 0x1c8..0x1cb, 0x268..0x26b, 0x2d7..0x2da [I names]
__declspec(noinline) int __fastcall WrnIsPackedBitfieldIntrin(TUPLE* t)
{
    if (W_KIND(t) == TK_INTRINSIC) {
        switch (W_INTRIN(t)) {
        case 0x1c8: case 0x1c9: case 0x1ca: case 0x1cb:
        case 0x268: case 0x269: case 0x26a: case 0x26b:
        case 0x2d7: case 0x2d8: case 0x2d9: case 0x2da:
            return 1;
        }
    }
    return 0;
}

// 10bf97b0: the mm intrinsic variant of the false-positive test: instr is an OPARG/0x29d of a 64..128 bit mm type
// whose single-def temp feeds a packed-bitfield intrinsic that writes the same variable
int __fastcall WrnIsMMIntrinApparentlyLegalUseBeforeDef(TUPLE* t, TUPLE* leaf)
{
    TUPLE* useLeaf = leaf;
    TUPLE* u;
    TUPLE* v;
    TUPLE* scratch;
    u8 found;
    u8 cls;
    if ((W_OPC(t) != OPARG && W_OPC(t) != 0x29d) ||
        ((cls = TY_CLASS(t->u.h.type)) != 0xc && cls != 0xd && cls != 0xe && cls != 0xf))
        return 0;
    u = TupFindUseSym(t, W_LSYM(W_DST(t)), &useLeaf);
    if (W_KIND(u) != TK_INTRINSIC)
        return 0;
    found = WrnIsPackedBitfieldIntrin(u);
    v = u;
    while (W_DST(v) != 0 && ((1 << W_KIND(W_DST(v))) & 6) && W_LSYM(W_DST(v))->def != 0) {
        v = TupFindUseSym(v, W_LSYM(W_DST(v)), 0);
        if (WrnIsPackedBitfieldIntrin(v))
            found = 1;
    }
    if (found && W_DST(v) != 0 && W_KIND(W_DST(v)) == TK_SYM) {
        SYM* d = W_LSYM(W_DST(v));
        SYM* ls = W_LSYM(leaf);
        if (d->base == ls->base && (d == ls || (d->offset < ls->offset + ls->size && ls->offset < d->offset + d->size)))
            return 1;
    }
    return WrnIsMMIntrinProvidesDefOfArg(u, useLeaf) != 0;
}

// 10bf9920: build the graph state the warning passes need: loops, exit goto arcs, DFO numbering, and for WVM/SEH
// functions the scope-goto flow and dominators
void __fastcall WrnPrepareFlowGraph(FUNC* f)
{
    int fix;
    FgNaturalLoopRecog(f);
    WrnFixExitGotoArcs(f);
    fix = (f->entry->flags & 0x1000)
          ? (Wvm_flag != 0 || FWvmManagedNative != 0)
          : ((Wvm_flag != 0 || FWvmManagedNative != 0) && (f->flags & 0x140000) != 0);
    if (fix) {
        FgFixScopeGotoFlow(f);
        GrInitDFOWalk(&f->fg->g);
        FgNumberBlocksDFO(f);
        FgFindDominatorsGraph(f->fg);
    } else
        FgNumberBlocksDFO(f);
}

// 10bf99a0: under PGO: every block ending in an exit-goto (0x2c7) is redirected to the block before the exit
void __fastcall WrnFixExitGotoArcs(FUNC* f)
{
    if (PogoFlag == 2) {
        BLOCK* b = W_FIRSTBLK(f);
        BLOCK* target = (BLOCK*)W_LASTBLK(f)->n.preds->src;       // the block of the exit's first in-arc
        for (; b != 0; b = (BLOCK*)b->n.next) {
            if (W_OPC(W_PREV(b->end)) == 0x2c7)
                FgChangeSink((ARC*)b->n.succs, target, f);
        }
    }
}

// 10bf99f0: WVM EH functions: fix the scope-goto flow, then drop the false flow out of try/EH markers
void __fastcall WrnFixWVMEhFlow(FUNC* f)
{
    TUPLE* t;
    FgFixScopeGotoFlow(f);
    for (t = W_FIRSTBLK(f)->first; t != 0; t = W_NEXT(t)) {
        TUPLE* a;
        switch (W_OPC(t)) {
        case OPTRY: {
            char* aux = (char*)t->u.eh.aux;
            a = *(TUPLE**)(aux + 0x70);
            if (a != 0)
                WrnRemoveFalseWVMFlow(f, a);
            a = *(TUPLE**)(aux + 0x74);
            if (a != 0)
                WrnRemoveFalseWVMFlow(f, a);
            break;
        }
        case OPEHTRY:
            a = *(TUPLE**)(*(char**)((char*)t->u.eh.aux + 0xc) + 0x38);
            if (a != 0)
                WrnRemoveFalseWVMFlow(f, a);
            break;
        }
    }
}

// 10bf9a50: delete the arcs into the label t's block whose source ends in a transfer to t of kind 0x2c6/0x2ca
void __fastcall WrnRemoveFalseWVMFlow(FUNC* f, TUPLE* t)
{
    BLOCK* b = (BLOCK*)t->u.ins.x20.bb;
    GREDGE* e = b->n.preds;
    while (e != 0) {
        GREDGE* next = e->next_pred;
        TUPLE* last = W_PREV(((BLOCK*)e->src)->end);
        if (last != 0 && FgIsTransferTarget(last, t) != 0) {
            u32 op = W_OPC(last);
            if (op == 0x2c6 || op == 0x2ca)
                GrDeleteEdge(&f->fg->g, e);
        }
        e = next;
    }
}

// 10bf9ab0: C4702 unreachable code: in each unreachable block the first real instruction (once per source line) that
// reads a global, has side effects or defines something gets a warning
void __fastcall WrnUnreachable(FUNC* f)
{
    SBV* seen = SbvCreateInl(7);
    BLOCK* b;
    int inTry = 0, inDis2 = 0, asmChecked = 0;
    for (b = W_FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        if ((b->n.flags & 1) || W_FIRSTTUP(b) == b->end)
            continue;
        for (t = W_FIRSTTUP(b); t != b->end; t = W_NEXT(t)) {
            u32 op = W_OPC(t);
            u8 kind;
            switch (op) {
            case WOP_DIS_BEGIN:
                inTry = 1;
                continue;
            case WOP_DIS_END:
                inTry = 0;
                break;
            case WOP_DIS2_BEGIN:
                inDis2 = 1;
                break;
            case WOP_DIS2_END:
                inDis2 = 0;
                break;
            }
            if (inTry || inDis2)
                continue;
            kind = W_KIND(t);
            if (!W_ISINS(t) || op == WOP_NOP || ((1 << kind) & 0x140000) != 0 || kind == TK_EHINSTR ||
                op == OPARG || op == 0x29d)
                continue;
            W_SetLine(f, t);
            if ((f->flags & FUNCF_ASM) && !asmChecked) {
                TUPLE* p;
                for (p = W_FIRSTBLK(f)->first; p != 0; p = W_NEXT(p)) {
                    if (W_KIND(p) == TK_TUPLIST && W_OPC(p) == OPASM) {
                        TUPLE* q;
                        for (q = p->u.tl.list; q != 0; q = W_NEXT(q))
                            if ((1 << W_KIND(q)) & 0x140000)
                                return;
                    }
                }
                asmChecked = 1;
            }
            if (f->entry->flags & 0x1000) {
                TUPLE* p = W_FIRSTBLK(f)->first;
                int inFilter = 0;
                if (p != 0) {
                    u32 fop;
                    do {
                        fop = W_OPC(p) - 0x2d5;
                        if (fop == 0)
                            inFilter = 1;
                        else if (fop == 2)
                            inFilter = 0;
                    } while (p != t && (p = W_NEXT(p)) != 0);
                    if (inFilter)
                        break;
                }
            }
            if (kind != TK_INTRINSIC || W_INTRIN(t) != 0x6e6) {
                TUPLE* l;
                int second = 0;
                int hit = 0;
                for (l = W_SRC(t);;) {
                    for (; l != 0; l = W_NEXT(l)) {
                        if (W_KIND(l) == TK_SYM && W_LSYM(l)->base->ssr != 0) {
                            hit = 1;
                            break;
                        }
                    }
                    if (hit || second)
                        break;
                    l = W_DST(t);
                    second = 1;
                }
                if (!hit && !TupQuerySideEffectHelper(t, 1))
                    continue;
                if (!SbvTestAndSetBit(LineNumber, seen)) {
                    warning(4, 0x2be);
                    break;
                }
            }
        }
    }
}

// 10bf9d40: C4715/C4716/C4720 missing return value: classify the return blocks, warn, or inject "return 0" for main
void __fastcall WrnReturn(FUNC* f)
{
    BLOCK* exitb = W_LASTBLK(f);
    FBV* bv;
    u8 r;
    if (!(exitb->n.flags & 1))
        return;
    bv = FbvCreate(8, FgBlockCount);
    r = WrnMarkReturnBlocks(f, bv);
    if ((exitb->n.flags & 0x11) == 0x11) {
        WrnReturnEmitWarning(f, 0x2cd);
        f->entry->flags50 &= 0xffffdfbf;
    }
    if (r != 0 && (exitb->n.flags & 0x1000))
        return;
    if (FIsEntryPoint != 0) {
        if ((exitb->n.flags & 1) && Wvm_flag == 0)
            WrnInjectReturn0(f, exitb, r, bv);
    } else {
        GREDGE* e;
        if ((f->entry->attr & 0x1f) == 7 || DefaultInt != 0) {
            TUPLE* p = W_FIRSTBLK(f)->first;
            for (p = W_NEXT(p); p != 0 && W_KIND(p) != TK_ENTRY; p = W_NEXT(p))
                ;
            if (EntryHasReturnUDT(p) == 0)
                return;
        }
        if (Wrn4715 == 0 && r != 0)
            return;
        e = exitb->n.preds;
        if (e == 0)
            return;
        while (((ARC*)e)->f10 & 0x40) {
            e = e->next_pred;
            if (e == 0)
                return;
        }
        WrnReturnEmitWarning(f, r ? 0x2cb : 0x2cc);
    }
}

// 10bf9e50: classify the blocks that end the function: sets the 0x10/0x20/0x1000 return-path flags of blocks and arcs,
// FbvSetBit(number, bv) for blocks ending in an exit goto / longjmp-like transfer. Returns 1 when some block ends in a
// no-return transfer (call to a noreturn function, return, asm, exitgoto)
int __fastcall WrnMarkReturnBlocks(FUNC* f, FBV* bv)
{
    int ret = 0;
    TUPLE* p;
    SYM* udt;
    BLOCK* b;
    for (p = W_NEXT(W_FIRSTBLK(f)->first); p != 0 && W_KIND(p) != TK_ENTRY; p = W_NEXT(p))
        ;
    udt = EntryHasReturnUDT(p);
    for (b = W_FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        u32 flags, bits = 0;
        TUPLE* last;
        GREDGE* e;
        b->n.flags &= ~2u;
        flags = b->n.flags;
        last = 0;
        {
            TUPLE* q;
            for (q = W_PREV(b->end); q != 0; q = W_PREV(q)) {
                if (W_ISINS(q)) {
                    last = q;
                    break;
                }
                if (W_KIND(q) == TK_BLOCK)
                    break;
            }
        }
        if (last == 0) {
            b->n.flags = flags | 2;
        } else {
            TUPLE* a = last;
            u8 cc;
            if (W_KIND(last) == TK_BRANCH && last->u.br.ccsetters == 0 && W_OPC(last) != 0x2c6 &&
                (W_OPC(last) < 0x316 || W_OPC(last) > 0x476 || W_OPC(last) == 0x381 || W_OPC(last) == 0x399 ||
                 W_OPC(last) == 0x408 || W_OPC(last) == 0x409) && !(last->u.h.iflags & 8))
                a = TupFindPrevInstrBB(last);
            if (a == 0) {
                b->n.flags = flags | 2;
            } else {
                int bail = 0;
                u32 o;
                while (W_KIND(a) == TK_EHINSTR || (o = W_OPC(a)) == 0x2c6 || o == 0x2da || o == 0x2c4 || o == 0x2ca) {
                    a = W_PREV(a);
                    for (;;) {
                        if (a == 0 || W_KIND(a) == TK_BLOCK && !W_ISINS(a)) {
                            bail = 1;
                            break;
                        }
                        if (W_ISINS(a))
                            break;
                        a = W_PREV(a);
                    }
                    if (bail)
                        break;
                }
                if (bail) {
                    b->n.flags = flags | 2;
                } else {
                    cc = W_KIND(a);
                    while (cc != TK_BLOCK) {
                        if (cc == TK_CALL) {
                            SSR* s = TupGetFeSym(a);
                            if (s != 0 && s->cls == 4 && (s->flags & 0x80)) {
                                bits |= 0x1020;
                                ret = 1;
                            }
                            if (s == (SSR*)f->entry) {
                                bits |= 0x10;
                                *((u8*)f->entry + 0x8e) |= 1;
                            } else if ((FWvmManagedNative != 0 || Wvm_flag != 0) && s != 0 && s->cls == 4 &&
                                       (s->flags & 0x200000)) {
                                u32 tok = *(u32*)(*(char**)((char*)s + 0x4c) + 0x10);
                                if ((tok & 0xff000000) == 0x2b000000 &&
                                    IMetaTokenIsDefOfMethodSpec((char*)Module + 0x2dc, *(u32*)((char*)f->entry + 0xa0),
                                                                tok) != 0) {
                                    bits |= 0x10;
                                    *((u8*)f->entry + 0x8e) |= 1;
                                }
                            }
                        } else if (cc == TK_RETURN || (cc == TK_TUPLIST && W_OPC(a) == OPASM) ||
                                   (udt != 0 && W_ISINS(a) && TupFindSrcSym(a, udt) != 0) || W_OPC(a) == 0x2c7 ||
                                   (cc == TK_INTRINSIC && W_INTRIN(a) == 0x6d9)) {
                            u32 lop = W_OPC(last);
                            bits |= 0x1000;
                            ret = 1;
                            if ((lop == 0x2c4 ||
                                 (W_KIND(last) == TK_BRANCH && last->u.br.ccsetters == 0 && lop != 0x2c6 &&
                                  (lop < 0x316 || lop > 0x476 || lop == 0x381 || lop == 0x399 || lop == 0x408 ||
                                   lop == 0x409) && !(last->u.h.iflags & 8))) &&
                                b->number != -1)
                                bv->bits[(unsigned)b->number >> 6] |= BIT_masks[b->number & 63];
                        }
                        a = W_PREV(a);
                        cc = W_KIND(a);
                    }
                }
            }
        }
        b->n.flags = (b->n.flags & 0xffffefcf) | bits;
        for (e = b->n.succs; e != 0; e = e->next_succ) {
            ARC* arc = (ARC*)e;
            u32 v;
            arc->f10 &= 0xffffef0f;
            v = arc->f10;
            if (!(v & 1) || (v & 0x200))
                v |= 0x1030;
            else
                v |= b->n.flags & 0x1030;
            arc->f10 = v;
        }
        WrnIgnoreArcs(last, b);
    }
    // second pass: arcs ignored (0x40) by all predecessors propagate to the block's out arcs
    for (b = W_FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        GREDGE* e;
        u32 flags;
        if (b->n.preds == 0 || !((flags = b->n.flags) & 1))
            continue;
        {
            int allIgnored = 1, allNoRet = 1;
            u32 mask = 0xb0;
            for (e = b->n.preds; e != 0; e = e->next_pred) {
                u32 v = ((ARC*)e)->f10;
                mask &= v;
                if (!(v & 0x40)) {
                    allIgnored = 0;
                    if (!(v & 0x1000))
                        allNoRet = 0;
                }
            }
            if (allIgnored) {
                TUPLE* q = b->first;
                do {
                    q = W_NEXT(q);
                    for (;;) {
                        if (q == 0)
                            goto after_search;
                        if (W_ISINS(q))
                            break;
                        if (W_KIND(q) == TK_SPLITPOINT)
                            goto after_search;
                        q = W_NEXT(q);
                    }
                } while (W_OPC(q) == 0x2e3);
                if (W_OPC(q) == 0x2e0 || W_OPC(q) == 0x2d3)
                    mask = 0;
            }
after_search:
            if ((mask & 0x10) && !(flags & 0x10)) {
                b->n.flags = flags | 0x10;
                for (e = b->n.succs; e != 0; e = e->next_succ)
                    ((ARC*)e)->f10 |= 0x10;
            }
            if ((mask & 0x20) && !(b->n.flags & 0x20)) {
                b->n.flags |= 0x20;
                for (e = b->n.succs; e != 0; e = e->next_succ)
                    ((ARC*)e)->f10 |= 0x20;
            }
            if (!allIgnored) {
                if (allNoRet && !(b->n.flags & 0x1000)) {
                    b->n.flags |= 0x1000;
                    for (e = b->n.succs; e != 0; e = e->next_succ)
                        ((ARC*)e)->f10 |= 0x1000;
                }
            } else if ((b->n.flags & 2) || (char)mask < 0) {
                for (e = b->n.succs; e != 0; e = e->next_succ) {
                    u32 v = ((ARC*)e)->f10;
                    if (!(v & 0x40)) {
                        ((ARC*)e)->f10 = v | 0x40;
                        if ((char)mask < 0)
                            ((ARC*)e)->f10 = v | 0xc0;
                    }
                }
            }
        }
    }
    return ret;
}

// 10bfa330: mark the arc a block's final transfer takes as ignored (0x40): the goto to its label's block, the exit
// goto's only arc, or the scope-exit goto's arc
void __fastcall WrnIgnoreArcs(TUPLE* t, BLOCK* b)
{
    u32 op;
    if (t == 0 || !(t->u.h.iflags & 8))
        return;
    op = W_OPC(t);
    if (op == 0x2c6) {
        GREDGE* e = b->n.succs;
        BLOCK* target = ((SSR_LABEL*)W_LSYM(W_SRC(t)))->tuple->u.ins.x20.bb;     // label SSR -> tuple -> block
        if (e == 0)
            return;
        while (e != 0 && (BLOCK*)e->dst != target)
            e = e->next_succ;
        ((ARC*)e)->f10 |= 0x40;
    } else if (op == 0x2c7) {
        ((ARC*)b->n.succs)->f10 |= 0x40;
    } else if (op == 0x2c5) {
        TUPLE* p;
        TUPLE* lab;
        ARC* a;
        for (p = W_PREV(t); p != 0 && W_OPC(p) != 0x2da; p = W_PREV(p))
            ;
        lab = (TUPLE*)SehGetScopeGotoLabel(((SSR_LABEL*)W_LSYM(W_SRC(t)))->tuple, 0, p->u.eh.aux, 0);
        a = FgFindArc(b, lab->u.ins.x20.bb);
        a->f10 |= 0x40;
    }
}

// 10bfa3e0: emit warning code (C4715 .. C4716 / C4720 family) for the function, at the line of its exit tuple
void __fastcall WrnReturnEmitWarning(FUNC* f, int code)
{
    TUPLE* p;
    for (p = W_PREV(W_LASTBLK(f)->end); p != 0 && W_KIND(p) != TK_EXIT; p = W_PREV(p))
        ;
    W_SetLine(f, p);
    W_WarnName(1, code, (SSR*)f->entry, 0, 1);
    return;
}

// 10bfa460: "main" without a return: put a "return 0" (constant of the function's return type) in the last block, or, when
// that block is empty and has other arcs in, a new label/return block that the return-less arcs jump to
void __fastcall WrnInjectReturn0(FUNC* f, BLOCK* exitb, int r, FBV* bv)
{
    BLOCK* lastb = (BLOCK*)((GREDGE*)exitb->n.preds)->src;
    TUPLE* p;
    TUPLE* instr;
    TY ty;
    TUPLE* end;
    for (p = W_PREV(W_LASTBLK(f)->end); p != 0 && W_KIND(p) != TK_EXIT; p = W_PREV(p))
        ;
    W_SetLine(f, p);
    ty = p2type(f->entry->attr & 0x1f, *(int*)((char*)f->entry + 0x3c));
    if (ty == 0x8000)
        ty = 0x1004;
    else if (!((1 << TY_CLASS(ty)) & 0x1e))
        return;
    end = lastb->end;
    for (p = W_PREV(end); p != 0; p = W_PREV(p)) {
        if (W_ISINS(p)) {
            instr = p;
            goto have_instr;
        }
        if (W_KIND(p) == TK_BLOCK)
            break;
    }
    instr = 0;
have_instr:
    if (r == 0 || instr != 0) {
        TUPLE* where = W_PREV(end);
        TUPLE* c;
        if ((1 << W_KIND(where)) & 0x140000) {
            BLOCK* nb = FgSplitBlock(f, lastb, end);
            where = nb->first;
        }
        c = TupAlloc(TK_ICONST);
        W_OPC(c) = OPICONST;
        c->u.h.type = ty;
        c->u.icon.value = TupFixIval(0, ty);
        TupMakeReturn(OPRET, ty, 0, c, TupInsertAfter, where);
    } else {
        BLOCK* b1 = FgSplitBlock(f, lastb, end);
        BLOCK* b2 = FgSplitBlock(f, b1, b1->end);
        SSR_LABEL* lab1 = newlabel();
        TUPLE* t1 = TupAlloc(TK_LABEL);
        SSR_LABEL* lab2;
        TUPLE* t2;
        TUPLE* c;
        ARC* a;
        W_OPC(t1) = OPLABEL;
        t1->u.ins.x24.label = lab1;
        lab1->tuple = t1;
        W_LINE(t1) = 0;
        W_InsAfter(b2->first, t1);
        TupMakeBranch(OPGOTO, 0, t1, 0, 0, TupInsertAfter, W_PREV(lastb->end));
        lab2 = newlabel();
        t2 = TupAlloc(TK_LABEL);
        W_OPC(t2) = OPLABEL;
        t2->u.ins.x24.label = lab2;
        lab2->tuple = t2;
        W_LINE(t2) = 0;
        W_InsAfter(b1->first, t2);
        c = TupMakeIntConst(ty, 0);
        TupMakeReturn(OPRET, ty, 0, c, TupInsertAfter, t2);
        WrnFixUpReturnGotoLabels(f, bv, t1);
        for (a = (ARC*)exitb->n.preds; a != 0; a = (ARC*)a->e.next_pred) {
            if (!(a->f10 & 0x40) && !(a->f10 & 0x1000)) {
                TUPLE* last = W_PREV(((BLOCK*)a->e.src)->end);
                if ((1 << W_KIND(last)) & 0x140000)
                    TupReplaceBranchTarget(last, t2, 0);
                else
                    TupMakeBranch(OPGOTO, 0, t2, 0, 0, TupInsertAfter, last);
            }
        }
    }
}

// 10bfa6d0: for each block of bv (the blocks that end in a "no return" transfer): redirect its final scope goto /
// goto to the new return label instead of the exit
void __fastcall WrnFixUpReturnGotoLabels(FUNC* f, FBV* bv, TUPLE* retLabel)
{
    FBVITER it;
    unsigned n = FbvNextEx(bv, &it);
    BLOCK* b;
    if (n == (unsigned)-1)
        return;
    b = FgFindBlock2(n, W_FIRSTBLK(f));
    for (;;) {
        int level = SehDefaultTryLevel;
        TUPLE* l;
        BLOCK* sb;
        for (l = W_PREV(b->end); l != b->first; l = W_PREV(l)) {
            if (W_ISINS(l) && (W_IsPlainGoto(l) || W_OPC(l) == 0x2c4))
                break;
        }
        sb = (BLOCK*)((ARC*)b->n.succs)->e.dst;
        if (W_OPC(l) == 0x2c4) {
            long lvl = *(long*)((char*)W_PREV(l) + 0x30);
            TUPLE* cur = ((SSR_LABEL*)W_LSYM(W_SRC(l)))->tuple;
            TUPLE* out = 0;
            int seh = SehDefaultTryLevel;
            while (lvl != seh)
                FgGetNextScopeExit(&cur, &lvl, 0, &out);
            TupReplaceBranchTarget(out, retLabel, 0);
        } else {
            if (sb->n.flags & 2) {
                while (sb != W_LASTBLK(f) && sb->n.succs != 0 && sb->n.succs->next_succ == 0) {
                    sb = (BLOCK*)sb->n.succs->dst;
                    if (!(sb->n.flags & 2))
                        break;
                }
            }
            if (sb == W_LASTBLK(f))
                TupReplaceBranchTarget(l, retLabel, 0);
        }
        n = FbvNextEx(0, &it);
        if (n == (unsigned)-1)
            return;
        // advance to the block with this number (blocks are in number order)
        for (; b != 0; b = (BLOCK*)b->n.next) {
            if (b->number == (int)n)
                goto found;
            if (b->number > (int)n)
                break;
        }
        for (b = W_FIRSTBLK(Function); b != 0 && b->number != (int)n; b = (BLOCK*)b->n.next)
            ;
found:
        ;
    }
}

// 10bfa850: mark arcs the virtual constant fold can prove untaken: a block ending in a branch on a compare of two
// constants takes only one arc. second = 0: the first marking pass (arcs back to earlier blocks are dropped too)
void __fastcall WrnVirtualConstantFoldCompareMarkArcs(FUNC* f, int second)
{
    BLOCK* b;
    for (b = W_FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        ARC* never = 0;
        TUPLE* t = W_PREV(b->end);
        GREDGE* e;
        u32 bflags;
        if (t != 0) {
            while (!W_ISINS(t)) {
                if (W_KIND(t) == TK_BLOCK || (t = W_PREV(t)) == 0)
                    goto marked;
            }
            if (W_KIND(t) == TK_BRANCH &&
                (t->u.br.ccsetters != 0 || W_OPC(t) == 0x2c6 ||
                 (W_OPC(t) > 0x315 && W_OPC(t) < 0x477 && W_OPC(t) != 0x381 && W_OPC(t) != 0x399 &&
                  W_OPC(t) != 0x408 && W_OPC(t) != 0x409)) &&
                !(t->u.h.iflags & 8)) {
                TUPLE* srcs = W_SRC(t);
                TUPLE* cmp = W_LSYM(W_NEXT(srcs))->def;      // the condition operand's defining tuple
                if (W_OPC(cmp) == OPCMP && W_KIND(W_SRC(cmp)) == TK_ICONST && W_KIND(W_NEXT(W_SRC(cmp))) == TK_ICONST) {
                    TUPLE* l0 = W_SRC(cmp);
                    TUPLE* l1 = W_NEXT(l0);
                    int res = GoptIntCmpEval(l0->u.icon.value, l1->u.icon.value, TY_SIZE(cmp->u.h.type),
                                             TY_CLASS(cmp->u.h.type) == 1, t->u.h.type & 0xf);
                    BLOCK* to;
                    if (res == 0)
                        to = ((SSR_LABEL*)W_LSYM(srcs))->tuple->u.ins.x20.bb;   // taken target
                    else
                        to = (BLOCK*)b->n.next;                                  // falls through
                    never = FgFindArc(b, to);
                }
            }
        }
marked:
        bflags = b->n.flags;
        for (e = b->n.succs; e != 0; e = e->next_succ) {
            ARC* a = (ARC*)e;
            int back = ((BLOCK*)e->dst)->number <= b->number;
            if (!(bflags & 1) || a == never || (second == 0 && back))
                a->f10 &= ~1u;
            else
                a->f10 |= 1;
            if (back && (bflags & 1))
                a->f10 |= 0x200;
            else
                a->f10 &= ~0x200u;
        }
    }
}

// 10bfaa00: a reachable block with no live in arc becomes unreachable (and its out arcs dead); repeat to a fixed point
void __fastcall WrnVirtualConstantFoldComparePropagateVisited(FUNC* f)
{
    int changed;
    do {
        BLOCK* b;
        changed = 0;
        for (b = W_FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
            if ((b->n.flags & 1) && b->n.preds != 0) {
                u32 live = 0;
                GREDGE* e;
                for (e = b->n.preds; e != 0; e = e->next_pred)
                    live |= ((ARC*)e)->f10 & 1;
                if (live == 0) {
                    changed = 1;
                    b->n.flags &= ~1u;
                    for (e = b->n.succs; e != 0; e = e->next_succ)
                        ((ARC*)e)->f10 &= ~1u;
                }
            }
        }
    } while (changed);
}

// 10bfaa70
__declspec(noinline) void __fastcall WrnVirtualConstantFoldCompare(FUNC* f)
{
    WrnVirtualConstantFoldCompareMarkArcs(f, 0);
    WrnVirtualConstantFoldComparePropagateVisited(f);
    WrnVirtualConstantFoldCompareMarkArcs(f, 1);
}

// 10bfaa90: drop nested warning-disable pragma pairs (keep the outermost), then re-insert them around transfers
void __fastcall WrnCanonicalizeWarnPragmas(FUNC* f)
{
    TUPLE* stop = W_LASTBLK(f)->end;
    TUPLE* t = W_FIRSTBLK(f)->first->u.h.next;
    int a = 0, c = 0;
    while (t != stop) {
        TUPLE* next = W_NEXT(t);
        switch (W_OPC(t)) {
        case WOP_DIS_BEGIN:
            a++;
            if (a > 1)
                W_RemoveTuple(t);
            break;
        case WOP_DIS_END:
            if (a > 1)
                W_RemoveTuple(t);
            a--;
            break;
        case WOP_DIS2_BEGIN:
            c++;
            if (c > 1)
                W_RemoveTuple(t);
            break;
        case WOP_DIS2_END:
            if (c > 1)
                W_RemoveTuple(t);
            c--;
            break;
        }
        t = next;
    }
    WrnInsertWarnPragmas(f);
}

// 10bfab70: around each branch/switch/label inside one disable region: close it before and reopen it after, so the flow
// graph blocks do not span a pragma change
void __fastcall WrnInsertWarnPragmas(FUNC* f)
{
    TUPLE* stop = W_LASTBLK(f)->end;
    TUPLE* t = W_FIRSTBLK(f)->first->u.h.next;
    int a = 0, c = 0, w = 0;
    while (t != stop) {
        TUPLE* cur = t;
        t = W_NEXT(cur);
        switch (W_OPC(cur)) {
        case WOP_DIS_BEGIN:
            a++;
            break;
        case WOP_DIS_END:
            a = 0;
            break;
        case WOP_DIS2_BEGIN:
            c++;
            break;
        case WOP_DIS2_END:
            c = 0;
            break;
        case WOP_FLAG:
            if (cur->u.ins.x20.operand == 0)
                w = 0;
            else
                w++;
            break;
        default:
            if (((1 << W_KIND(cur)) & 0x140000) || W_KIND(cur) == TK_LABEL) {
                TUPLE* p = 0;
                if (a == 1) {
                    p = W_MakePragma(WOP_DIS_END);
                    W_InsBefore(cur, p);
                    p = W_MakePragma(WOP_DIS_BEGIN);
                    W_InsAfter(cur, p);
                }
                if (c == 1) {
                    p = W_MakePragma(WOP_DIS2_END);
                    W_InsBefore(cur, p);
                    p = W_MakePragma(WOP_DIS2_BEGIN);
                    W_InsAfter(cur, p);
                }
                if (w == 1) {
                    p = W_MakePragma(WOP_FLAG);
                    p->u.ins.x20.operand = 0;
                    W_InsBefore(cur, p);
                    p = W_MakePragma(WOP_FLAG);
                    p->u.ins.x20.operand = (void*)1;
                    W_InsAfter(cur, p);
                }
            }
            break;
        }
    }
}

// 10bfad30: remove every pragma tuple this module's passes saw (0x2a4 and the 0x305/0x306/0x309/0x30a ones)
void __fastcall WrnRemoveWarnPragmas(FUNC* f)
{
    TUPLE* stop = W_LASTBLK(f)->end;
    TUPLE* t = W_FIRSTBLK(f)->first->u.h.next;
    while (t != stop) {
        TUPLE* next = W_NEXT(t);
        switch (W_OPC(t)) {
        case WOP_NOP:
        case WOP_DIS_BEGIN:
        case WOP_DIS_END:
        case WOP_DIS2_BEGIN:
        case WOP_DIS2_END:
            W_RemoveTuple(t);
        }
        t = next;
    }
}

// 10bfae00: does instruction t define (a member overlapping) sym s? Per the marks WrnUninitGenKill left in t:
// +0x1d bit3 (kills everything) yes; bit1 (address taken): its data-address srcs; bit2 (catch): the catch object;
// bit0: its dst syms
int __fastcall WrnHasDefOfAutoSym(SYM* s, TUPLE* t)
{
    u8 fl = WTUP_B1D(t);
    TUPLE* l;
    if (fl & 8)
        return 1;
    if (fl & 2) {
        for (l = W_SRC(t); l != 0; l = W_NEXT(l)) {
            if (W_KIND(l) == TK_DATAADDR) {
                SYM* m = W_LSYM(l);
                if (WSYM_IDX(m) != 0 && m->base == s->base) {
                    if (m == s)
                        return 1;
                    if (m->offset < s->size + s->offset && s->offset < m->size + m->offset)
                        return 1;
                    if (m->size == 0 && m->offset <= s->offset)
                        return 1;
                }
            }
        }
    } else if (fl & 4) {
        SSR* obj = *(SSR**)(*(char**)t->u.eh.aux + 0x14);
        SYM* m = obj->sym;
        if (m->base == s->base) {
            if (m != s) {
                if (m->offset >= s->size + s->offset)
                    return 0;
                if (s->offset >= m->size + m->offset)
                    return 0;
            }
            return 1;
        }
    } else if (fl & 1) {
        for (l = W_DST(t); l != 0; l = W_NEXT(l)) {
            if (W_KIND(l) == TK_SYM) {
                SYM* m = W_LSYM(l);
                if (WSYM_IDX(m) != 0 && m->base == s->base) {
                    if (m == s)
                        return 1;
                    if (m->offset < s->size + s->offset && s->offset < m->size + m->offset)
                        return 1;
                }
            }
        }
    }
    return 0;
}

// 10bfaef0: is the block's use of sym s the condition of a C4701 "question" (an OPQUESTION): every overlapping use in
// the block is by an OPQUESTION, and the block has (after the uses) an instruction that defines s
int __fastcall WrnQuestionIsC4701(BLOCK* b, SYM* sym)
{
    TUPLE* t;
    int found = 0;
    for (t = W_FIRSTTUP(b); t != b->end; t = W_NEXT(t)) {
        if (W_ISINS(t)) {
            TUPLE* l;
            for (l = W_SRC(t); l != 0; l = W_NEXT(l)) {
                if (W_KIND(l) == TK_SYM) {
                    SYM* m = W_LSYM(l);
                    if (WSYM_IDX(m) != 0 && m->base == sym->base) {
                        if (m != sym && (m->offset >= sym->offset + sym->size || sym->offset >= m->offset + m->size))
                            continue;
                        if (W_OPC(t) != OPQUESTION)
                            return 0;
                        found = 1;
                    }
                }
            }
            if (WrnHasDefOfAutoSym(sym, t) != 0)
                return found;
        }
    }
    return 0;
}

// 10bfafa0: C4722 noreturn function that returns: warn at the exit tuple's line
void __fastcall WrnNoReturn(FUNC* f)
{
    if ((f->entry->attr2 & 2) && (f->entry->flags & 0x80)) {
        TUPLE* p;
        for (p = W_PREV(W_LASTBLK(f)->end); p != 0 && W_KIND(p) != TK_EXIT; p = W_PREV(p))
            ;
        W_SetLine(f, p);
        W_WarnName(1, 0x2d2, (SSR*)f->entry, 0, 1);
    }
}
