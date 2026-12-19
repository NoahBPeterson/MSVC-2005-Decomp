// c2.dll stack.obj (x86\stack.c): stack frame layout. Allocates locals, temps, the /GS cookie, EnC and RTC
// locals; packs stack elements by liveness (StackPacking: element lists, local liveness, live-on-def sets,
// colouring into shared slots, EBP-adjust for 8-bit displacements); overlay lists and pseudo stack syms.
// First draft (see stack.md): functions are in the original's address order; each carries its VA.
#define FSGetFrameInfo FSGetFrameInfo_hdrdecl
#include "c2.h"
#undef FSGetFrameInfo
#include <stdio.h>
#include <wchar.h>

#define ICE_FILE C2_SRCDIR L"stack.c"

/* ---- il.h: SYM overlays used while packing the stack (SYM 0x30..0x40 are phase dependent) ---- */
#define SYM_AT(s, off, T)   (*(T*)((char*)(s) + (off)))
#define STK_NEXT(s)    SYM_AT(s, 0x30, SYM*)    // stack-element list link (sorted by size); params: _symParams link
#define STK_PREV(s)    SYM_AT(s, 0x34, SYM*)    // stack-element list back link; StkGenPseudoStackSyms: pseudo sym
#define STK_PSEUDO(s)  SYM_AT(s, 0x34, SYM*)
#define STK_COUNT(s)   SYM_AT(s, 0x38, int)     // reference count (weight)
#define STK_INDEX(s)   SYM_AT(s, 0x3c, int)     // index into symNumToSym / bvLiveOnDef, -1 = none
#define STK_FLAGS(s)   SYM_AT(s, 0x40, u8)      // bit0 cleared by Init
#define SYM_FRAMEOFF(s) ((s)->u28.frameOff)
#define SSR_OFFSET(s)  ((s)->offset)
/* ---- il.h: SSR (data) fields used here ---- */
#define SSRF_ALLOCATED  0x800u                  // SSR.flags: frame offset assigned
#define SSR_ATTR_ARRAYBUF 0x40000u              // SSR.attr bit 18 (GS buffer candidate) [I]
#define SSR_AT63(s)    SSR_FIELD(s, 0x63, int)  // [I] element count / array size class (compared < 3)
/* ---- il.h: FUNC overlays ---- */
#define FUNC_ALIGN(f)     SSR_FIELD(f, 0x48, int)   // FUNC +0x48 required stack alignment (0 = default 4) [I]
#define FUNC_EBPADJ(f)    SSR_FIELD(f, 0x4c, int)   // FUNC +0x4c EBP adjust bias [C: TryEbpAdjust stores it]
#define FUNC_FRAMEFLAGS(f) SSR_FIELD(f, 0x52, u8)   // FUNC +0x52 bit0 = needs frame pointer / aligned frame [I]
#define FUNC_COOKIE(f)    SSR_FIELD(f, 0x5c, SSR*)  // FUNC +0x5c /GS security cookie SSR (0 = none)
#define FUNCF_RTCFLAG     0x00000100u               // FUNC.flags bit 8 [I]
#define SSRFUNC_ARGBYTES(e) SSR_FIELD(e, 0x44, int) // SSR_FUNC +0x44 [I]
#define SSRFUNC_PADSIZE(e)  SSR_FIELD(e, 0x40, int) // SSR_FUNC +0x40 EnC pad size (set once by AllocatePad)
#define SSRFUNC_FRAMESIZE(e) SSR_FIELD(e, 0x60, u32)// SSR_FUNC +0x60 (il.h SSR_FUNC.frameSize)
#define CGNODE_FLAGS_AT(e) SSR_FIELD((e)->cg, 0xb3, u32)
#define FUNCF_FPO         0x00000040u               // FUNC.flags bit 6: frame pointer omission [I]
#define FUNCF_EH20_       0x00100000u
#define FUNCF_CXXEH_      0x00040000u
#define REGSYM_EBP        (&RegSym[6])              // 0x10d0a1b0 [I name]
/* ---- il.h: BLOCK dataflow overlays used by the stack packer (0x24..0x3c, SBV*) ---- */
#define BLK_USE(b)     SSR_FIELD(b, 0x24, SBV*)     // elements read before written in the block
#define BLK_DEF(b)     SSR_FIELD(b, 0x28, SBV*)     // elements written in the block
#define BLK_KILL(b)    SSR_FIELD(b, 0x2c, SBV*)     // elements fully written before any read
#define BLK_LIVEIN(b)  SSR_FIELD(b, 0x30, SBV*)
#define BLK_LIVEOUT(b) SSR_FIELD(b, 0x34, SBV*)
#define BLK_DEFIN(b)   SSR_FIELD(b, 0x38, SBV*)     // elements defined on every path into the block [I]
#define BLK_DEFOUT(b)  SSR_FIELD(b, 0x3c, SBV*)
/* ---- il.h: leaf flags: LEAFHDR.lflags2 bit 7 = "first reference in the block" (stack packer); LEAFHDR +0x10 =
 *      per-leaf SBV of exposed stack elements for memory leaves ---- */
#define LF2_FIRST      0x80
#define LEAF_SBV(l)    SSR_FIELD(l, 0x10, SBV*)
/* ---- c2.h "stack.obj" block ---- */

IL_CHK(COLOR, sizeof(COLOR) == 0x1c);

/* stack.obj statics */
static SYM* symStackElements;            // list head, linked through STK_NEXT
static int  numOfStackElements, numOfParameters, numOfColors, EbpAdj, AlignPad;
static SYM** symNumToSym;                // index -> element
static SBV** bvLiveOnDef;                // index -> set of elements live where it is defined
static SBV* bvParameters;
static SYM* symParams;
static COLOR* Colort;
/* other modules */

/* ---- c2.h "stack.obj" block: this module's prototypes (14.00 VAs; sigs from tools/c2sigs.py) ---- */

/* iterate every live SYM of the function's back-end symbol table (SymAlloc pools) */
#define FOR_EACH_SYM(s) /* needs `SYMPOOL* pool_;` declared */ \
    for (pool_ = BESymTab->poolHead; pool_; pool_ = pool_->next) \
        for ((s) = pool_->slot; (s) < pool_->bump; (s)++) \
            if ((s)->kind != SK_FREE)

/* points-at-set walker: expands a one-level nested SK_12 entry the way every liveness loop here does it */

static void PasIterInit(PASITER* it, unsigned pas)
{
    if (pas >= NextPasIndex)
        pas = PASMap[pas - NextPasIndex].pas;
    it->cur = PointsAtSets[pas];
    it->outer = 0;
}
static SYM* PasIterNext(PASITER* it)
{
    for (;;) {
        PASNODE* n = it->cur;
        SYM* s;
        if (!n) {
            if (!it->outer) return 0;
            n = it->outer->next;
            it->outer = 0;
            it->cur = n;
            if (!n) return 0;
        }
        s = n->sym;
        if (s->kind == SK_12) {
            PASNODE* in;
            it->outer = n;
            in = s->pasList;
            if (!in) { it->cur = n->next; continue; }
            it->cur = in->next;
            s = in->sym;
        } else
            it->cur = n->next;
        return s;
    }
}
#define FOR_EACH_PAS_SYM(it, s, pas) \
    for (PasIterInit(&(it), (pas)); ((s) = PasIterNext(&(it))) != 0; )

#define LEAF_SYM(l)     ((l)->u.sym.u.sym)
#define LEAF_BASEIDX(l) STK_INDEX(LEAF_SYM(l)->base)
#define LEAF_PAS(l)     ((l)->u.h.kind == TK_INDIR ? (l)->u.mem.pas : (l)->u.set.value)
#define LEAF_LF2(l)     ((l)->u.leaf.lflags2)
#define IS_STK_KIND(k)  ((k) == SK_TMP || (k) == SK_AUTO || (k) == SK_PARAM)

// the new set of kind 8 every liveness pass allocates (rgbvFreeList[8] pop, else getmem)
#define NEWSET() SbvCreateInl(8)

// 0x10be8640
void __fastcall StkStackAlloc(FUNC* f)
{
    SYMPOOL* pool_;
    SYM* s;
    int found = 0;
    LineNumber = 0;
    if (FUNC_COOKIE(f)) {
        FOR_EACH_SYM(s) {
            SSR* ssr;
            if (!((s->kind == SK_AUTO || s->kind == SK_TA) && (ssr = s->ssr) != 0)) continue;
            if (!(Globopt_flag == 0 || FWvmSafe != 0 || (s->fl5 & 2))) continue;
            if (f->entry->flags50 & 0x200000) {
                if ((ssr->flags & 0x2100) != 0x2100)
                    continue;
            } else {
                if (!((((ssr->attr & SSR_ATTR_ARRAYBUF) && SSR_AT63(ssr) <= 2) || (ssr->flags & 0x4000000))
                      && ssr->size > 4))
                    continue;
            }
            found = 1;
            if (Module->optGlobal != 0 && (Globopt_flag == 0 || FWvmSafe != 0))
                warning(3, 0x2ec);
            break;
        }
        if (!(f->flags & 0x200) && !found) {
            SymFree((SYM*)FUNC_COOKIE(f));
            FUNC_COOKIE(f) = 0;
        }
    }
    FNeedFreshStack = (RTC_StackVerify != 0 || EnC_rebuild != 0 || EnC_build != 0);
    OverlayList = 0;
    if (!FNeedFreshStack) {
        if (Globopt_flag == 0 || FWvmSafe != 0) {
            if (FUNC_FRAMEFLAGS(f) & 1) {
                LocalSyms = 0;
                EncTemps = 0;
                walk_syms_with_context(WALK_EACH, 1, initSymbolForCleanStackAlloc);
                StkInitAllocation(f);
            }
            StkAllocateLocals(f, 0);
        } else {
            StkDontPack = 0;
            StackPacking(f);
            if (f->flags & 0x100000)
                EhCatchObjectAlloc(f);
        }
    } else
        StkBuildFreshStack(f, 0);
    if (f->flags & 0x40000)
        EhFuncletStackAlloc(f);
    if (BvCantPackInScope) {
        SbvFreeList(BvCantPackInScope);
        *(SBV**)BvCantPackInScope = rgbvFreeList[(int)BvCantPackInScope->kind];
        rgbvFreeList[(int)BvCantPackInScope->kind] = BvCantPackInScope;
        BvCantPackInScope = 0;
    }
    freememInl(7);
    // 0x10d0d4cc, 0x10d0d53c, 0x10d0d5ac: rgsbvFreeLast/rgsbvFreeList/rgbvFreeList[7] (cleared by freememInl's tail)
}

// 0x10be8880 regs: none (reads _Function)
__declspec(noinline) void __fastcall StkAllocateSecurityCookie(void)
{
    SSR* c;
    if ((Module->flags44c & MODFLAG_GS) && (c = FUNC_COOKIE(Function)) != 0) {
        Alloc_local = -((3 - (Alloc_local - c->size)) & ~3);
        if (Alloc_local > 0)
            fatal(0x7e, L"2G");
        c->flags |= SSRF_ALLOCATED;
        c->offset = Alloc_local;
        c->sym->fl5 |= 0x20;
    }
}

// conditional-branch test as the flow code writes it (fgopt.c IS_CBRANCH)
#define CBR(t) ((t)->u.br.ccsetters || OPC(t) == 0x2c6 \
    || (OPC(t) > 0x315 && OPC(t) < 0x477 && OPC(t) != 0x381 && OPC(t) != 0x399 && OPC(t) != 0x408 && OPC(t) != 0x409))
#define K(t)   ((t)->u.h.kind)
#define OPC(t) ((t)->u.h.opcode)
#define NEXT(t) ((t)->u.h.next)

// 0x10be88e0 regs: f stack, doAuto ebx
void __fastcall StkAllocateLocals(FUNC* f, int doAuto)
{
    TUPLE* t;
    int save = Alloc_local;     // Alloc_local at entry
    int mark = Alloc_local;     // lowest Alloc_local seen at an OPBLKEND-like marker (0x303)
    int cur = Alloc_local;
    for (t = ((BLOCK*)f->fg->g.first)->first; ; t = NEXT(t)) {
        Alloc_local = cur;
        if (t == 0) {
            if (PogoFlag != 0 && PogoLocalStorage != 0 && !(SSR_FIELD(f, 0xae, u8) & 1)) {
                if (PogoLocalStorage->kind == SK_TMP)
                    StkAllocateTemp(PogoLocalStorage);
                else if (doAuto)
                    StkAllocateAutomatic((SSR*)PogoLocalStorage);
            }
            LineOffset = 0;
            if (mark <= Alloc_local)
                Alloc_local = mark;
            return;
        }
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (OPC(t) == 0x303 && (Alloc_local = save, cur < mark))
            mark = cur;
        if (!(t->u.h.iflags & 1)) {
            goto sublist;
        } else {
            char* pg;
            TUPLE* rec;
            StkAllocateInstrLocals(t, doAuto);
            if (OPC(t) == 0x2e0 && *(int*)((char*)*(void**)t->u.eh.aux + 0x14) != 0 && doAuto)
                StkAllocateAutomatic(*(SSR**)((char*)*(void**)t->u.eh.aux + 0x14));
            if (PogoFlag != 1) goto sublist;
            pg = (char*)t->u.ins.x20.pogo;
            if (K(t) == TK_BRANCH && CBR(t)) {
                if (!pg || *(int*)(pg + 0x28) == 0) goto sublist;
                rec = *(TUPLE**)(pg + 0x20);
            } else if (K(t) == TK_CALL && pg && *(int*)(pg + 0x20) != 0) {
                rec = *(TUPLE**)(pg + 0x28);
            } else
                goto sublist;
            if (*(SYM**)((char*)rec + 0x18) == 0) goto sublist;
            if ((*(SYM**)((char*)rec + 0x18))->kind == SK_TMP) {
                StkAllocateTemp(*(SYM**)((char*)rec + 0x18));
                StkAllocateTemp(*(SYM**)((char*)*(TUPLE**)(pg + 0x28) + 0x18));   // second counter [I]
                goto sublist;
            }
            if (doAuto) {
                StkAllocateAutomatic(*(SSR**)((char*)rec + 0x18));
                StkAllocateAutomatic(*(SSR**)((char*)*(TUPLE**)(pg + 0x28) + 0x18));
                goto sublist;
            }
            goto advance;
        }
sublist:
        if (doAuto && K(t) == TK_TUPLIST) {
            TUPLE* n;
            for (n = t->u.tl.list; n; n = NEXT(n))
                if (n->u.h.iflags & 1)
                    StkAllocateInstrLocals(n, doAuto);
        }
advance:
        cur = Alloc_local;
    }
}

// 0x10be8ac0 regs: t stack, doAuto ebx
void __fastcall StkAllocateInstrLocals(TUPLE* t, int doAuto)
{
    TUPLE* l = t->u.instr.src;
    int second = 0;
    for (;;) {
        SYM* s;
        unsigned km;
        if (l == 0) {
            int old = second;
            second++;
            if (old) return;
            l = t->u.instr.dst;
            if (l == 0) return;
        }
        if (OPC(l) == 0x27a || OPC(l) == 0x27e)
            l->u.leaf.stack_bias = 0;                    // +0x10
        km = (1u << K(l)) & 0xc;                         // TK_SYM / TK_DATAADDR leaves
        if (km == 0) {
            if (K(l) != TK_INDIR && K(l) != TK_EA) goto advance;
            if (l->u.mem.sym == 0) goto advance;
        }
        s = km ? LEAF_SYM(l)->base : l->u.mem.sym->base;
        if (s->fl5 & 0x20) goto advance;
        if (s->kind == SK_TMP) {
            StkAllocateTemp(s);
        } else if (doAuto && s->kind == SK_AUTO && !(s->ssr->flags & SSRF_ALLOCATED))
            StkAllocateAutomatic(s->ssr);
advance:
        l = NEXT(l);
    }
}

// 0x10be8b80
extern int _Alloc_local_10d0d730;   // 0x10d0d730: per-function flag used in the WorthitFPO argument
void __fastcall StackPacking(FUNC* f)
{
    int i, n, fflags, wfpArg;
    Init(f);
    CollectStackElements(f);
    symNumToSym = (SYM**)getmem(7, numOfStackElements * 4);
    n = EnumerateStackElements();
    wfpArg = (unsigned)(_Alloc_local_10d0d730 != 0) - n + numOfStackElements;
    fflags = f->flags;
    if ((fflags & FUNCF_FPO) && CalleeUsedEbp == 0 && Speed == 0 && fEBPisParam == 0 && WorthitFPO(f, wfpArg) == 0) {
        f->flags &= ~FUNCF_FPO;
        MdmSetFramePointerRegs(f);
        /* WorthitFPO's second arg is setne([0x10d0d730]) - n + numOfStackElements (n = Enumerate's return) */
    }
    if (numOfStackElements != numOfParameters) {
        ComputeLocalLiveness(f);
        bvLiveOnDef = (SBV**)getmem(7, numOfStackElements * 4);
        for (i = 0; i < numOfStackElements; i++)
            bvLiveOnDef[i] = NEWSET();
        ComputeLiveOnDef(f);
        ColorStackElements(f, n, numOfStackElements);
        for (i = 0; i < numOfColors; i++) {
            SbvFreeInl(Colort[i].live);
            SbvFreeInl(Colort[i].elems);
        }
        for (i = 0; i < numOfStackElements; i++)
            SbvFreeInl(bvLiveOnDef[i]);
        PostStackPack = 1;
    }
}

// 0x10be8e10
void __fastcall Init(FUNC* f)
{
    SYMPOOL* pool_;
    SYM* s;
    symStackElements = 0;
    numOfStackElements = 0;
    numOfParameters = 0;
    symNumToSym = 0;
    bvLiveOnDef = 0;
    numOfColors = 0;
    EbpAdj = 0;
    symParams = 0;
    walk_syms_with_context(WALK_EACH, 1, unalloc);
    StkInitAllocation(f);
    FOR_EACH_SYM(s) {
        STK_FLAGS(s) &= 0xfe;
        STK_INDEX(s) = -1;
        if (s->kind == SK_PARAM) {
            STK_NEXT(s) = symParams;
            symParams = s;
        }
    }
    bvParameters = SbvCreateInl(8);
}

// 0x10be8ef0 (identical bytes to WvmFreeLocal: folded by the linker)
void __fastcall unalloc(SSR* s)
{
    if (s->cls == 1 && (s->attr & 0x1c000) == 0x4000)
        s->flags &= ~SSRF_ALLOCATED;
}

// 0x10be8ef0 (mdmiscw.obj's name for the same code)
void __fastcall WvmFreeLocal(SSR* s)
{
    if (s->cls == 1 && (s->attr & 0x1c000) == 0x4000)
        s->flags &= ~SSRF_ALLOCATED;
}

// 0x10be8f10
void __fastcall CollectStackElements(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        for (t = b->first; t != b->end; t = NEXT(t)) {
            TUPLE* l;
            int second = 0;
            if (!(t->u.h.iflags & 1) || OPC(t) == 0x2d9)
                continue;
            for (l = t->u.instr.src; ; l = NEXT(l)) {
                if (l == 0) {
                    int old_second = second;
                    second = old_second + 1;
                    if (old_second) break;
                    l = t->u.instr.dst;
                    if (l == 0) break;
                }
                switch (K(l)) {
                case TK_SYM: case TK_DATAADDR: {
                    SYM* b2 = LEAF_SYM(l)->base;
                    if (b2->kind == SK_TMP || b2->kind == SK_AUTO || b2->kind == SK_PARAM)
                        AddStackElement(0, b2);
                    break;
                }
                case TK_EA: case TK_INDIR: {
                    SYM* m = l->u.mem.sym;
                    if (m && m->base && IS_STK_KIND(m->base->kind))
                        AddStackElement(0, m->base);
                    break;
                }
                case TK_SYMSET:
                    if (K(t) == TK_TUPLIST && OPC(t) == 0x2ce) {      // OPASM: every sym in the set
                        // PasIterInit/PasIterNext inlined with plain pointer locals; taking the
                        // address of a PASITER forces the original's simple frame into an
                        // `and esp,-8` / ebp-frame in our build.
                        unsigned pas = l->u.set.value;
                        PASNODE *cur, *outer = 0;
                        if (pas >= NextPasIndex)
                            pas = PASMap[pas - NextPasIndex].pas;
                        cur = PointsAtSets[pas];
                        for (;;) {
                            SYM* s;
                            if (!cur) {
                                if (!outer) break;
                                cur = outer->next;
                                outer = 0;
                                if (!cur) break;
                            }
                            s = cur->sym;
                            if (s->kind == SK_12) {
                                PASNODE* in = s->pasList;
                                outer = cur;
                                if (!in) { cur = cur->next; continue; }
                                cur = in->next;
                                s = in->sym;
                            } else
                                cur = cur->next;
                            {
                                SYM* bs = s->base;
                                if (IS_STK_KIND(bs->kind))
                                    AddStackElement(0, bs);
                            }
                        }
                    }
                    break;
                }
            }
            if (PogoFlag == 1) {
                char* pg;
                TUPLE* rec = 0;
                if (K(t) == TK_BRANCH && CBR(t)) {
                    pg = (char*)t->u.ins.x20.pogo;
                    if (pg && *(int*)(pg + 0x28)) rec = *(TUPLE**)(pg + 0x20);
                } else if (K(t) == TK_CALL) {
                    pg = (char*)t->u.ins.x20.pogo;
                    if (pg && *(int*)(pg + 0x20)) rec = *(TUPLE**)(pg + 0x28);
                }
                if (rec && *(SYM**)((char*)rec + 0x18)) {
                    AddStackElement(0, *(SYM**)((char*)rec + 0x18));
                    AddStackElement(0, *(SYM**)((char*)*(TUPLE**)(pg + 0x28) + 0x18));   // second counter [I]
                }
            }
        }
    }
    if (PogoFlag != 0 && PogoLocalStorage != 0 && !(SSR_FIELD(f, 0xae, u8) & 1))
        AddStackElement(0, PogoLocalStorage);
}

// 0x10be9190 regs: s edx (sym), count ecx
// the original tail-calls InsertStackElements; a redeclaration with noinline in this
// region keeps the LTCG inliner from folding it in.
__declspec(noinline) void __fastcall InsertStackElements(SYM* s, SYM* after);
void __fastcall AddStackElement(int unused, SYM* s)
{
    // s is the second (8-byte) argument, so the LTCG convention delivers it in edx (the
    // original's entry reads s from edx, ecx is dead). All callers are in CollectStackElements.
    SYM *p, *prev = 0;
    int size;
    if (s->ssr != 0 && s->ssr == CanonLocal)
        return;
    if (s->fl6 & 0x40)
        s->fl6 |= 4;
    size = s->size;
    for (p = symStackElements; p; p = STK_NEXT(p)) {
        if (size <= p->size) {
            if (p->size == size) goto samesize;
            break;
        }
        prev = p;
    }
    goto insert;
    for (;;) {
samesize:
        if (s == p) {
            // already present: bump its count and move it up past equal-size, lighter neighbours
            STK_COUNT(s)++;
            for (; prev && STK_COUNT(prev) < STK_COUNT(s) && prev->size == size; prev = STK_PREV(prev))
                ;
            if (prev == STK_PREV(s))
                return;
            if (STK_NEXT(s)) SYM_AT(STK_NEXT(s), 0x34, SYM*) = STK_PREV(s);
            if (STK_PREV(s)) SYM_AT(STK_PREV(s), 0x30, SYM*) = STK_NEXT(s);
            InsertStackElements(s, prev);
            return;
        }
        prev = p;
        p = STK_NEXT(p);
        if (!p || p->size != size) break;
    }
insert:
    STK_NEXT(s) = 0;
    STK_PREV(s) = 0;
    STK_COUNT(s) = 1;
    if (prev) {
        if (STK_NEXT(prev)) STK_PREV(STK_NEXT(prev)) = s;
        numOfStackElements++;
        STK_NEXT(s) = STK_NEXT(prev);
        STK_NEXT(prev) = s;
        STK_PREV(s) = prev;
        return;
    }
    if (symStackElements) STK_PREV(symStackElements) = s;
    numOfStackElements++;
    STK_NEXT(s) = symStackElements;
    STK_PREV(s) = 0;
    symStackElements = s;
}

// 0x10be9290 regs: s eax, after ecx
void __fastcall InsertStackElements(SYM* s, SYM* after)
{
    // splice s into the element list after `after` (head insertion when after == 0)
    if (after == 0) {
        if (symStackElements) STK_PREV(symStackElements) = s;
        STK_NEXT(s) = symStackElements;
        STK_PREV(s) = 0;
        symStackElements = s;
        return;
    }
    if (STK_NEXT(after)) STK_PREV(STK_NEXT(after)) = s;
    STK_NEXT(s) = STK_NEXT(after);
    STK_NEXT(after) = s;
    STK_PREV(s) = after;
}

// 0x10be92d0
int __fastcall EnumerateStackElements(void)
{
    SYM* s;
    unsigned n = 0;
    for (s = symStackElements; s; s = STK_NEXT(s)) {
        symNumToSym[n] = s;
        if (s->kind == SK_PARAM) {
            SbvSetBitInl(n, bvParameters);
            numOfParameters++;
        }
        STK_INDEX(s) = n;
        n++;
        if (StkDontPack != 0 && !(STK_FLAGS(s) & 1))
            s->fl6 |= 4;
    }
    return n;
}

// set bit idx of v (SbvSetBit's inlined shape: find/allocate the 64-bit node, or in the mask)
#define SETB(v, idx)  SbvSetBit((idx), (v))
#define TESTB(v, idx) SbvTestBit((v), (idx))

// 0x10be9390
void __fastcall ComputeLocalLiveness(FUNC* f)
{
    SBV* tmp = NEWSET();
    BLOCK* b;
    int changed;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        BLK_LIVEIN(b) = NEWSET();    // 0x30
        BLK_LIVEOUT(b) = NEWSET();   // 0x34
        BLK_DEFIN(b) = NEWSET();     // 0x38
        BLK_DEFOUT(b) = NEWSET();    // 0x3c
        BLK_USE(b) = NEWSET();       // 0x24
        BLK_DEF(b) = NEWSET();       // 0x28
        BLK_KILL(b) = NEWSET();      // 0x2c
        if (b == (BLOCK*)f->fg->g.first) {      // entry block: the parameters are live-in and defined
            SbvCopy(bvParameters, BLK_LIVEIN(b));
            SbvCopy(bvParameters, BLK_DEF(b));
        }
        for (t = b->first; t != b->end; t = NEXT(t)) {
            TUPLE* l;
            if (!(t->u.h.iflags & 1)) continue;
            // sources
            for (l = t->u.instr.src; l; l = NEXT(l)) {
                if (K(l) == TK_SYM) {
                    int idx = LEAF_BASEIDX(l);
                    if (idx < 0) continue;
                    if (TESTB(BLK_KILL(b), idx)) continue;
                    SETB(BLK_USE(b), idx);
                    if (!TESTB(BLK_DEF(b), idx)) LEAF_LF2(l) |= LF2_FIRST;
                    else LEAF_LF2(l) &= 0x7f;
                } else if (K(l) == TK_INDIR || K(l) == TK_SYMSET) {
                    PASITER it; SYM* s;
                    LEAF_LF2(l) &= 0x7f;
                    FOR_EACH_PAS_SYM(it, s, LEAF_PAS(l)) {
                        int idx = STK_INDEX(s);
                        if (idx < 0) continue;
                        if (TESTB(BLK_KILL(b), idx)) continue;
                        SETB(BLK_USE(b), idx);
                        if (TESTB(BLK_DEF(b), idx)) continue;
                        if (!(LEAF_LF2(l) & LF2_FIRST)) {
                            LEAF_LF2(l) |= LF2_FIRST;
                            LEAF_SBV(l) = NEWSET();
                        }
                        SETB(LEAF_SBV(l), idx);
                    }
                }
            }
            // destinations
            for (l = t->u.instr.dst; l; l = NEXT(l)) {
                if (K(l) == TK_SYM) {
                    SYM* base = LEAF_SYM(l)->base;
                    int idx = STK_INDEX(base);
                    if (idx < 0) continue;
                    if (TESTB(BLK_DEF(b), idx)) LEAF_LF2(l) &= 0x7f;
                    else { LEAF_LF2(l) |= LF2_FIRST; SETB(BLK_DEF(b), idx); }
                    if (LEAF_SYM(l) == base && !TESTB(BLK_USE(b), idx) && !(LEAF_LF2(l) & 8)) {
                        if (!(BvCantPackInScope && SbvTestBit(BvCantPackInScope, base->key)))
                            SETB(BLK_KILL(b), idx);
                    }
                } else if (K(l) == TK_INDIR || K(l) == TK_SYMSET) {
                    PASITER it; SYM* s;
                    LEAF_LF2(l) &= 0x7f;
                    FOR_EACH_PAS_SYM(it, s, LEAF_PAS(l)) {
                        int idx = STK_INDEX(s);
                        if (idx < 0) continue;
                        if (TESTB(BLK_DEF(b), idx)) continue;
                        SETB(BLK_DEF(b), idx);
                        if (!(LEAF_LF2(l) & LF2_FIRST)) {
                            LEAF_LF2(l) |= LF2_FIRST;
                            LEAF_SBV(l) = NEWSET();
                        }
                        SETB(LEAF_SBV(l), idx);
                    }
                }
            }
        }
        SbvCopy(BLK_USE(b), BLK_LIVEIN(b));
        SbvCopy(BLK_DEF(b), BLK_DEFOUT(b));
    }
    // backward: liveOut = union of successors' liveIn; liveIn = (liveOut - kill) | use
    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.last; b; b = (BLOCK*)b->n.prev) {
            GREDGE* e;
            SBVNODE *p, *q;
            SbvFreeList(tmp);
            for (e = b->n.succs; e; e = e->next_succ)
                SbvOr(BLK_LIVEIN((BLOCK*)e->dst), tmp);
            q = BLK_LIVEOUT(b)->head;
            for (p = tmp->head; p; p = p->next) {
                if (!q || p->base != q->base || p->bits != q->bits) goto diff1;
                q = q->next;
            }
            if (q) {
diff1:
                changed = 1;
                SbvCopy(tmp, BLK_LIVEOUT(b));
                SbvCopy(BLK_LIVEOUT(b), BLK_LIVEIN(b));
                SbvMinus(BLK_KILL(b), BLK_LIVEIN(b));
                SbvOr(BLK_USE(b), BLK_LIVEIN(b));
            }
        }
    } while (changed);
    // forward: defIn = union of predecessors' defOut; defOut = defIn | def
    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            GREDGE* e;
            SBVNODE *p, *q;
            SbvFreeList(tmp);
            for (e = b->n.preds; e; e = e->next_pred)
                SbvOr(BLK_DEFOUT((BLOCK*)e->src), tmp);
            q = BLK_DEFIN(b)->head;
            for (p = tmp->head; p; p = p->next) {
                if (!q || p->base != q->base || p->bits != q->bits) goto diff2;
                q = q->next;
            }
            if (q) {
diff2:
                changed = 1;
                SbvCopy(tmp, BLK_DEFIN(b));
                SbvCopy(BLK_DEFIN(b), BLK_DEFOUT(b));
                SbvOr(BLK_DEF(b), BLK_DEFOUT(b));
            }
        }
    } while (changed);
    // keep only what is defined on the way in
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        SbvAnd(BLK_DEFIN(b), BLK_LIVEIN(b));
        SbvAnd(BLK_DEFOUT(b), BLK_LIVEOUT(b));
    }
    SbvFree(tmp);
}

// add every stack element a memory leaf can point at to the live set A
static void LiveOnDefAddPas(SBV* A, unsigned pas)
{
    PASITER it; SYM* s;
    FOR_EACH_PAS_SYM(it, s, pas) {
        int idx = STK_INDEX(s);
        if (idx >= 0) SETB(A, idx);
    }
}

// 0x10be9ed0
void __fastcall ComputeLiveOnDef(FUNC* f)
{
    SBV* A = NEWSET();      // elements live walking backwards
    SBV* B = NEWSET();      // upward-exposed uses not live into the block
    SBV* C = NEWSET();      // defs not defined on the way in
    BLOCK* b;
    SBVITER it;
    unsigned idx;
    // every parameter is live with every other parameter at entry
    for (idx = SbvNextEx(bvParameters, &it); idx != 0xffffffff; idx = SbvNextEx(0, &it)) {
        SbvOr(bvParameters, bvLiveOnDef[idx]);
        SbvClrBit(bvLiveOnDef[idx], idx);
    }
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        SbvCopy(BLK_LIVEOUT(b), A);
        SbvCopy(BLK_USE(b), B);   SbvMinus(BLK_LIVEIN(b), B);
        SbvCopy(BLK_DEF(b), C);   SbvMinus(BLK_DEFIN(b), C);
        for (t = b->end; t != b->first; t = t->u.ins.prev) {
            TUPLE* l;
            if (!(t->u.h.iflags & 1)) continue;
            if ((K(t) == TK_TUPLIST && OPC(t) == 0x2ce) || K(t) == TK_CALL || OPC(t) == 0x1bf) {
                // asm / call / 0x1bf: everything the sources can reach stays live
                for (l = t->u.instr.src; l; l = NEXT(l)) {
                    if (K(l) == TK_SYM) {
                        int ix = LEAF_BASEIDX(l);
                        if (ix >= 0) {
                            if (TESTB(B, ix) && (LEAF_LF2(l) & LF2_FIRST)) continue;
                            SETB(A, ix);
                        }
                    } else if (K(l) == TK_INDIR || K(l) == TK_SYMSET)
                        LiveOnDefAddPas(A, LEAF_PAS(l));
                }
                for (l = t->u.instr.dst; l; l = NEXT(l))
                    if (K(l) == TK_SYMSET)
                        LiveOnDefAddPas(A, l->u.set.value);
            }
            // definitions: they interfere with everything live across them, then end the live range
            for (l = t->u.instr.dst; l; l = NEXT(l)) {
                if (K(l) == TK_SYM) {
                    SYM* base = LEAF_SYM(l)->base;
                    int ix = STK_INDEX(base);
                    if (ix >= 0) {
                        SbvOr(A, bvLiveOnDef[ix]);
                        if (LEAF_SYM(l) == base
                            || ((LEAF_LF2(l) & LF2_FIRST) && TESTB(C, ix))) {
                            if (!(BvCantPackInScope && SbvTestBit(BvCantPackInScope, base->key)))
                                SbvClrBit(A, ix);
                        }
                    }
                } else if (K(l) == TK_INDIR || K(l) == TK_SYMSET) {
                    PASITER it2; SYM* s;
                    FOR_EACH_PAS_SYM(it2, s, LEAF_PAS(l)) {
                        int ix = STK_INDEX(s);
                        if (ix >= 0) {
                            SbvOr(A, bvLiveOnDef[ix]);
                            SETB(A, ix);
                        }
                    }
                    FOR_EACH_PAS_SYM(it2, s, LEAF_PAS(l)) {
                        int ix = STK_INDEX(s);
                        if (ix >= 0 && (LEAF_LF2(l) & LF2_FIRST) && TESTB(C, ix) && LEAF_SBV(l))
                            SbvClrBit(LEAF_SBV(l), ix);
                    }
                    if ((LEAF_LF2(l) & LF2_FIRST) && LEAF_SBV(l))
                        SbvFree(LEAF_SBV(l));
                }
            }
            // OP_LEA of a data address into a temp whose use is an add/sub/...: the address base interferes
            if (OPC(t) == 0x12 && K(t->u.instr.src) == TK_DATAADDR
                && ((1u << (K(t->u.instr.dst) & 0x1f)) & 6) && LEAF_SYM(t->u.instr.dst)->def != 0) {
                TUPLE* use = 0;
                TUPLE* u = TupFindUseSym(t, LEAF_SYM(t->u.instr.dst), &use);
                if (OPC(u) == 0x2f || OPC(u) == 0x33 || OPC(u) == 0x30) {
                    int ix = LEAF_BASEIDX(t->u.instr.src);
                    if (ix >= 0) SbvOr(A, bvLiveOnDef[ix]);
                }
            }
            // uses make the element live (unless first-reference and exposed in the block)
            for (l = t->u.instr.src; l; l = NEXT(l)) {
                if (K(l) == TK_SYM) {
                    int ix = LEAF_BASEIDX(l);
                    if (ix >= 0 && !(TESTB(B, ix) && (LEAF_LF2(l) & LF2_FIRST)))
                        SETB(A, ix);
                } else if (K(l) == TK_INDIR || K(l) == TK_SYMSET) {
                    PASITER it2; SYM* s;
                    FOR_EACH_PAS_SYM(it2, s, LEAF_PAS(l)) {
                        int ix = STK_INDEX(s);
                        if (ix < 0) continue;
                        if (TESTB(B, ix) && (LEAF_LF2(l) & LF2_FIRST) && LEAF_SBV(l)) {
                            SbvClrBit(LEAF_SBV(l), ix);
                            continue;
                        }
                        SETB(A, ix);
                    }
                    if ((LEAF_LF2(l) & LF2_FIRST) && LEAF_SBV(l))
                        SbvFree(LEAF_SBV(l));
                }
            }
        }
    }
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        SbvFreeInl(BLK_LIVEIN(b));
        SbvFreeInl(BLK_LIVEOUT(b));
        SbvFreeInl(BLK_DEFIN(b));
        SbvFreeInl(BLK_DEFOUT(b));
        SbvFreeInl(BLK_USE(b));
        SbvFreeInl(BLK_DEF(b));
        SbvFreeInl(BLK_KILL(b));
    }
    SbvFreeInl(A);
    SbvFreeInl(B);
    SbvFreeInl(C);
}

// alignment of an element: (1 << (alignCode - 1)), capped by the function's alignment (default 4)
static int StkElemAlign(SYM* s)
{
    int a = (int)(1i64 << (s->alignCode - 1));          // __allshl
    int fa = FUNC_ALIGN(Function);
    int lim = fa ? fa : 4;
    return a < lim ? a : lim;
}
#define GS_ACTIVE() ((((Module->flags44c & MODFLAG_GS) != 0) && FUNC_COOKIE(Function) != 0) || (Function->flags & 1))

// 0x10beaef0
void __fastcall ColorStackElements(FUNC* f, int unused, unsigned nbits)
{
    int isEbp = (f->localFrameReg == REGSYM_EBP);
    int nParamColors = 0, nShared = 0, total = 0;
    SYM* s;
    int i, cur, step;

    Colort = (COLOR*)getmem(7, numOfStackElements * sizeof(COLOR));
    for (s = symStackElements; s; s = STK_NEXT(s)) {
        COLOR* c;
        int idx;
        if (s->kind != SK_PARAM) continue;
        idx = STK_INDEX(s);
        if (s->fl6 & 4) SbvSetAll(bvLiveOnDef[idx], nbits);
        c = &Colort[numOfColors];
        c->live = NEWSET();
        c->elems = NEWSET();
        SbvCopy(bvLiveOnDef[idx], c->live);
        SETB(c->elems, idx);
        c->size = (s->ssr->size + 3) & ~3;
        c->weight = STK_COUNT(s);
        c->offset = s->ssr->offset;
        numOfColors++;
        nParamColors++;
    }
    if (nParamColors != numOfParameters)
        ICE(0x55c);
    if ((f->flags & FUNCF_RTCFLAG) || (FUNC_FRAMEFLAGS(f) & 1))
        nParamColors = 0;
    for (s = symStackElements; s; s = STK_NEXT(s)) {
        int idx;
        if (s->kind == SK_PARAM) continue;
        idx = STK_INDEX(s);
        if (s->fl6 & 4) SbvSetAll(bvLiveOnDef[idx], nbits);
        // try to share a parameter's slot
        for (i = 0; i < nParamColors; i++) {
            COLOR* c = &Colort[i];
            if (s->size <= c->size && !(((Module->flags44c & MODFLAG_GS) && FUNC_COOKIE(Function)) || (Function->flags & 1))) {
                if (TESTB(c->live, idx)) continue;
                if (!SbvAnyCommon(bvLiveOnDef[idx], c->elems)) {
                    SETB(c->elems, idx);
                    SbvOr(bvLiveOnDef[idx], c->live);
                    c->weight += STK_COUNT(s);
                    nShared++;
                    goto next_elem;
                }
            }
        }
        total = colorElemental(s, 0, total);
next_elem:;
    }
    if (!isEbp && nShared >= 1 && total >= 0x70) {
        // sharing with parameters did not pay: colour everything afresh without it
        for (i = 0; i < numOfColors; i++) {
            SbvFree(Colort[i].live);
            SbvFree(Colort[i].elems);
        }
        numOfColors = 0;
        numOfParameters = 0;
        for (s = symStackElements; s; s = STK_NEXT(s))
            if (s->kind != SK_PARAM)
                total = colorElemental(s, 0, total);
    }
    if (total > 0x80 || GS_ACTIVE())
        QSortColors(numOfParameters, numOfColors - 1, isEbp);
    if (total > 0x80)
        TryEbpAdjust(f, total);
    if (isEbp) { cur = 0; step = 1; }
    else { cur = numOfColors - 1; step = -1; }
    OverlayList = 0;
    for (i = 0; i < numOfColors; i++, cur += step) {
        COLOR* c = &Colort[cur];
        OVERLAY* ov;
        int off;
        unsigned idx;
        if (cur < numOfParameters) off = c->offset;
        else off = allotemp(c->size, c->align);
        ov = (OVERLAY*)getmem(0, sizeof(OVERLAY));
        ov->offset = off;
        ov->size = c->size;
        ov->next = OverlayList;
        OverlayList = ov;
        if (PogoFlag == 2) {
            SBVNODE* n;
            unsigned cnt = 0;
            for (n = c->elems->head; n; n = n->next)
                cnt += BvBitCount(n->bits);
            if (cnt > 1) {
                SBVITER it;
                unsigned x;
                ov->bv = SbvCreateInl(0);
                for (x = SbvNextEx(c->elems, &it); x != 0xffffffff; x = SbvNextEx(0, &it))
                    SETB(ov->bv, symNumToSym[x]->key);
            }
        }
        for (idx = SbvNext(c->elems); idx != 0xffffffff; idx = SbvNext(0)) {
            SYM* e = symNumToSym[idx];
            int o2 = off;
            SYMLIST* node;
            if (isEbp) {
                int a = (int)(1i64 << e->alignCode);           // __allshl
                if (cur < nParamColors) {
                    if (a > 3) a = 4;
                } else {
                    int fa = FUNC_ALIGN(f);
                    int lim = fa ? fa : 4;
                    if (lim <= a && (a = fa, fa == 0)) a = 4;
                }
                o2 = -(((e->size - c->size) - off - 1 + a) & ~(a - 1));
            }
            if (e->kind == SK_AUTO) {
                e->ssr->flags |= SSRF_ALLOCATED;
                e->ssr->offset = o2;
            } else
                e->u28.frameOff = o2;
            e->fl5 |= 0x20;
            node = (SYMLIST*)getmem(0, sizeof(SYMLIST));
            node->sym = e;
            node->next = ov->syms;
            ov->syms = node;
        }
    }
    if (EbpAdj != 0)
        FixOffsetsForEbpAdj(f);
}

// 0x10beb730 regs: s eax
u8 __fastcall StkGSBufferLevel(SSR* s)
{
    unsigned char b;
    if ((s->attr & SSR_ATTR_ARRAYBUF) && SSR_AT63(s) <= 2 && s->size > 4)
        return 3;
    b = (s->flags & 0x4000000) != 0;
    return b + 1;
}

// 0x10beb760
int __fastcall colorElemental(SYM* s, int unused, int total)
{
    int idx = STK_INDEX(s);
    int j;
    COLOR* c;
    for (j = numOfColors - 1; j >= numOfParameters; j--) {
        c = &Colort[j];
        if (s->size <= c->size * 2) {
            if (TESTB(c->live, idx)) continue;
            if (!SbvAnyCommon(bvLiveOnDef[idx], c->elems)) {
                int a, fa, lim;
                SbvSetBitGInl(idx, c->elems);
                SbvOr(bvLiveOnDef[idx], c->live);
                c->weight += STK_COUNT(s);
                if (c->size < s->size) {
                    total += ((s->size + 3) & ~3) - c->size;
                    c->size = s->size;
                }
                if (GS_ACTIVE() && s->ssr != 0 && MdmGSBufferCandidate(Function, s->ssr))
                    c->gslevel = StkGSBufferLevel(s->ssr);
                a = (int)(1i64 << (s->alignCode - 1));
                fa = FUNC_ALIGN(Function);
                lim = fa ? fa : 4;
                if (lim <= a && (a = fa, fa == 0)) a = 4;
                if (c->align < a) c->align = a;
                return total;
            }
        }
    }
    // a new colour
    c = &Colort[numOfColors];
    c->live = NEWSET();
    c->elems = NEWSET();
    SbvCopy(bvLiveOnDef[idx], c->live);
    SbvSetBitGInl(idx, c->elems);
    c->size = s->size;
    {
        int a = (int)(1i64 << (s->alignCode - 1));
        int fa = FUNC_ALIGN(Function);
        int lim = fa ? fa : 4;
        if (lim <= a && (a = fa, fa == 0)) a = 4;
        c->align = a;
    }
    numOfColors++;
    c->weight = STK_COUNT(s);
    if (GS_ACTIVE() && s->ssr != 0) {
        SSR* ssr = s->ssr;
        if (!(Function->entry->flags50 & 0x200000)) {
            if (!((((ssr->attr & SSR_ATTR_ARRAYBUF) && SSR_AT63(ssr) < 3) || (ssr->flags & 0x4000000)) && ssr->size > 4))
                return ((s->size + 3) & ~3) + total;
        } else if ((ssr->flags & 0x2100) != 0x2100)
            return ((s->size + 3) & ~3) + total;
        c->gslevel = StkGSBufferLevel(ssr);
    }
    return ((s->size + 3) & ~3) + total;
}

// 0x10bebb30 regs: i eax, j stack, desc edi
int __fastcall StkColorCmp(int i, int j, int desc)
{
    COLOR* c2 = &Colort[i];
    COLOR* c1 = &Colort[j];
    if (c2->gslevel != c1->gslevel) {
        if (c2->gslevel >= c1->gslevel)
            return (desc != 0) * 2 - 1;
        return (desc == 0) * 2 - 1;
    }
    {
        int w1 = (c2->weight * 1000) / c2->size;
        int w2 = (c1->weight * 1000) / c1->size;
        if (w1 == w2) return 0;
        return (w1 >= w2) ? 1 : -1;
    }
}

// 0x10bebbb0
// the original calls StkColorCmp out of line here (it is a MATCH on its own at 0x10bebb30);
// a redeclaration with noinline in this region keeps the inliner from folding it in.
__declspec(noinline) int __fastcall StkColorCmp(int i, int j, int desc);
__declspec(noinline) void __fastcall SwapColors(int i, int j);
void __fastcall QSortColors(int left, int right, int desc)
{
    // a 7-int POD of COLOR's 0x1c layout, but with no array member: `COLOR tmp`
    // has u8 pad19[3] and so pulls in a /GS cookie the original lacks.
    struct C28 { int a, b, c, d, e, f, g; };
    while (left < right) {
        int i, last;
        SwapColors(left, (left + right) / 2);
        last = left;
        for (i = left + 1; i <= right; i++) {
            if (StkColorCmp(left, i, desc) < 0) {
                struct C28 tmp;
                last++;
                tmp = *(struct C28*)&Colort[last];
                *(struct C28*)&Colort[last] = *(struct C28*)&Colort[i];
                *(struct C28*)&Colort[i] = tmp;
            }
        }
        {
            struct C28 tmp = *(struct C28*)&Colort[left];
            *(struct C28*)&Colort[left] = *(struct C28*)&Colort[last];
            *(struct C28*)&Colort[last] = tmp;
        }
        QSortColors(left, last - 1, desc);
        left = last + 1;
    }
}

// 0x10bebcf0 regs: i eax
void __fastcall SwapColors(int i, int j)
{
    // a 7-int POD of the same 0x1c layout, but with no array member: `COLOR tmp`
    // has u8 pad19[3] and so pulls in a /GS cookie that the original lacks.
    struct C28 { int a, b, c, d, e, f, g; } tmp;
    tmp = *(struct C28*)&Colort[i];
    *(struct C28*)&Colort[i] = *(struct C28*)&Colort[j];
    *(struct C28*)&Colort[j] = tmp;
}

// 0x10bebd40 regs: total eax, f stack
void __fastcall TryEbpAdjust(FUNC* f, int total)
{
    EbpAdj = 0x78 - SSRFUNC_ARGBYTES(f->entry);
    if (EbpAdj > 0 && EbpAdjIsLegal(f) && WorthitEbpAdj(f))
        goto store;
    if ((((Module->flags44c & MODFLAG_GS) && FUNC_COOKIE(Function)) || (Function->flags & 1)) && EbpAdjIsLegal(f)) {
        int sum = 0, a, b, i;
        for (i = numOfParameters; i < numOfColors; i++) {
            sum += (Colort[i].size + 3) & ~3;
            if (Colort[i].gslevel == 0) break;
        }
        a = (sum - Alloc_local) + 0x80;
        b = (total - Alloc_local) - 0x80;
        if (a >= b) a = b;
        EbpAdj = (a + 3) & ~3;
        if (sum != 0 && WorthitEbpAdj(f))
            goto store;
    }
    EbpAdj = 0;
    return;
store:
    FUNC_EBPADJ(f) = EbpAdj;
}

// 0x10bebe50 regs: f eax
int __fastcall EbpAdjIsLegal(FUNC* f)
{
    if (PogoFlag != 1 && Fpo_flag != 0 && FASMEBPMod == 0
        && !(Function->flags & 0x20000000) && !(Function->entry->flags & 0x400)
        && f->localFrameReg == REGSYM_EBP && FUNC_ALIGN(f) == 0 && f->paramFrameReg == REGSYM_EBP)
        return 1;
    return 0;
}

// 0x10bebeb0
int __fastcall WorthitEbpAdj(FUNC* f)
{
    int w1 = 0, w2 = 0, i;
    unsigned adj;
    int pos;
    AlignPad = MDCanonLocalPad;
    if (CanonLocal != 0) {
        unsigned a5 = 0, a6;
        int first = 1;
        if ((FUNC_FRAMEFLAGS(Function) & 1) && Function->paramFrameReg != REGSYM_EBP
            && ((Function->entry->flags & 0x1000) || (Function->flags & 0x140000)))
            AlignPad = MDCanonLocalPad + 4;
        if ((Module->flags44c & MODFLAG_GS) && FUNC_COOKIE(Function))
            a5 = FUNC_COOKIE(Function)->size;
        a6 = -Alloc_local;
        for (i = numOfParameters; i < numOfColors; i++) {
            int need = StkCheckIfDummyColorNeeded(i - 1);
            int end = (need ? 4 : 0) + Colort[i].size + a5;
            int al, t;
            unsigned mask;
            if (EbpAdj < end) {
                EbpAdj = a5;
                if (need) {
                    StkInsertDummyColor(end, i - 1);
                    EbpAdj += 4;
                }
                if (Colort[i].gslevel == 0) break;
            }
            al = Colort[i].align;
            mask = ~(al - 1);
            t = al + ((Colort[i].size - 1 + al) & mask);
            a6 = (t - 1 + a6) & mask;
            a5 = (t - 1 + a5) & mask;
            if (a6 - a5 != (unsigned)(CanonLocal->size + AlignPad)) {
                if (!first) return 0;
                AlignPad = (a6 - CanonLocal->size) - a5;
                if (AlignPad < 0) return 0;
            }
            first = 0;
        }
        if ((EbpAdj % 4) != 0) return 0;
    }
    adj = EbpAdj;
    pos = -Alloc_local;                                 // [I] running end position of each colour
    for (i = 0; i < numOfColors; i++) {
        if (i >= numOfParameters) pos += (Colort[i].size + 3) & ~3;
        else pos = Colort[i].offset + Colort[i].size;
        w1 += StkColorWeightForEBPAdj(i, pos, 0);
        w2 += StkColorWeightForEBPAdj(i, pos, adj);
    }
    if (Globopt_flag != 0 && FWvmSafe == 0 && (Function->entry->flags & 0x1000) && Speed == 0
        && !(FUNC_FRAMEFLAGS(Function) & 1) && StackCheck == 0
        && SSRFUNC_FRAMESIZE(Function->entry) < StackThreshold && FUNC_EBPADJ(Function) == 0)
        w1 += 0xf;
    return w2 >= w1 + 3;
}

// 0x10bec120 regs: i ecx, pos ebx [I], adj stack
int __fastcall StkColorWeightForEBPAdj(int i, int pos, int adj)
{
    int lo = SSRFUNC_ARGBYTES(Function->entry) + adj;
    int hi = lo + 0x80;
    int sum = 0, start, size;
    COLOR* c = &Colort[i];
    lo -= 0x80;
    if (CanonLocal != 0)
        hi -= CanonLocal->size + AlignPad;
    size = c->size;
    start = pos - size;
    if (hi <= start || pos <= lo)
        return 0;
    if (start < lo)
        return ((pos - lo) * c->weight) / size;
    if (hi < pos) {
        SBVITER32 it;
        unsigned x;
        for (x = SbvNextEx(c->elems, (SBVITER*)&it); x != 0xffffffff; x = SbvNextEx(0, (SBVITER*)&it)) {
            SYM* e = symNumToSym[x];
            if (e->ssr == 0 || !(e->ssr->attr & SSR_ATTR_ARRAYBUF))
                sum += (((e->size - pos) + hi) * STK_COUNT(e)) / e->size;
        }
        return (sum * 3) / 4;
    }
    return c->weight;
}

static int FixFrameOff(int off, int bias)
{
    if (bias != 0) {
        if (CanonLocal == 0 || off > 0 || bias + off < CanonLocal->offset - AlignPad)
            off += bias;
        else
            off += CanonLocal->size + bias + AlignPad;
    }
    return off;
}

// 0x10bec220
void __fastcall FixOffsetsForEbpAdj(FUNC* f)
{
    SYMPOOL* pool_;
    SYM* s;
    OVERLAY* ov;
    FOR_EACH_SYM(s) {
        if (s->base != s) continue;
        if (s->kind == SK_PARAM)
            s->ssr->offset = FixFrameOff(s->ssr->offset, FUNC_EBPADJ(Function));
        else if (s->fl5 & 0x20) {
            if (s->kind == SK_AUTO) {
                if (s->ssr != CanonLocal)
                    s->ssr->offset = StkEbpAdjustFixOffset(s->ssr->offset);
            } else
                s->u28.frameOff = FixFrameOff(s->u28.frameOff, FUNC_EBPADJ(Function));
        }
    }
    for (ov = OverlayList; ov; ov = ov->next)
        ov->offset = FixFrameOff(ov->offset, FUNC_EBPADJ(Function));
}

// 0x10bec370 regs: off eax
__declspec(noinline) int __fastcall StkEbpAdjustFixOffset(int off)
{
    int bias = FUNC_EBPADJ(Function);
    if (bias != 0) {
        if (CanonLocal != 0 && off <= 0) {
            if (bias + off >= CanonLocal->offset - AlignPad)
                return CanonLocal->size + bias + AlignPad + off;
        }
        off += bias;
    }
    return off;
}

// 0x10bec3c0 regs: after stack
void __fastcall StkInsertDummyColor(int unused, int after)
{
    COLOR* nt;
    COLOR* d;
    int i;
    numOfColors++;
    nt = (COLOR*)getmem(7, numOfColors * sizeof(COLOR));
    for (i = 0; i <= after; i++)
        nt[i] = Colort[i];
    d = &nt[after + 1];
    d->live = NEWSET();
    d->elems = NEWSET();
    d->size = 4;
    d->weight = 0;
    d->offset = 0;
    for (i = after + 1; i < numOfColors - 1; i++)
        nt[i + 1] = Colort[i];
    Colort = nt;
}

// 0x10bec500 regs: idx esi
int __fastcall StkCheckIfDummyColorNeeded(int idx)
{
    char* t;
    if (idx >= 0 && (Function->flags & 0x100000)) {
        t = (char*)EH_TryList;
        while (t && (SSR_FIELD(SSR_FIELD(t, 8, char*), 0x10, u32) & 0x400)) t = SSR_FIELD(t, 0, char*);
        while (t) {
            char* n;
            for (n = SSR_FIELD(t, 0x20, char*); n; n = SSR_FIELD(n, 0, char*)) {
                SSR* ssr = SSR_FIELD(n, 0x14, SSR*);
                if (ssr != 0 && TESTB(Colort[idx].elems, STK_INDEX(ssr->sym)))
                    return 1;
            }
            t = SSR_FIELD(t, 0, char*);
            while (t && (SSR_FIELD(SSR_FIELD(t, 8, char*), 0x10, u32) & 0x400)) t = SSR_FIELD(t, 0, char*);
        }
    }
    return 0;
}

// 0x10bec5f0 regs: s eax
SYMLIST* __fastcall StkGetOverlayedSyms(SYM* s)
{
    SYM* base = s->base;
    int off = base->kind == SK_TMP ? base->u28.frameOff : base->ssr->offset;
    int baseSize = base->size;
    OVERLAY* ov;
    for (ov = OverlayList; ov; ov = ov->next) {
        if (off < ov->size + ov->offset && ov->offset < baseSize + off) {
            SYMLIST* n;
            for (n = ov->syms; n; n = n->next)
                if (n->sym == base)
                    return ov->syms;
        }
    }
    return 0;
}

// 0x10bec650 regs: s eax
int __fastcall StkIsOverlayedWithAddrTakenSyms(SYM* s)
{
    SYMLIST* n;
    for (n = StkGetOverlayedSyms(s); n; n = n->next)
        if (n->sym->fl5 & 2)
            return 1;
    return 0;
}

// 0x10bec680
// SymKeyToSym (sym.obj) as LTCG-inlined: keyMap[key >> 5]->slot[key & 31]
__forceinline static SYM* SymKeyToSymInl(u32 key)
{
    return BESymTab->keyMap[key >> 5]->slot[key & 31].base;
}
// the continuation of an SbvNextEx walk (the first element comes from the real SbvNextEx call)
__forceinline static unsigned SbvNextExInl(SBVITER* it)
{
    unsigned lo, add;
    unsigned long i;
    unsigned r;
    if (it->bits == 0) {
        if (!it->node || !(it->node = it->node->next))
            return (unsigned)-1;
        it->bits = it->node->bits;
    }
    lo = (unsigned)it->bits;
    add = 0;
    if (lo == 0) {
        add = 32;
        lo = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, lo))
        return (unsigned)-1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall StkGenPseudoStackSyms(void)
{
    SYMPOOL* pool_;
    SYM* s;
    OVERLAY* ov;
    SBVITER it;
    unsigned key;
    SYM* p;
    FOR_EACH_SYM(s)
        STK_PSEUDO(s) = s;
    for (ov = OverlayList; ov; ov = ov->next) {
        if (ov->bv == 0) continue;
        p = SymAlloc(SK_TMP);
        p->ty = (TY)(ov->size | 0x6000);
        p->size = ov->size;
        p->base = p;
        p->alignCode = (u8)(log2(4) + 1);
        for (key = SbvNextEx(ov->bv, &it); key != 0xffffffff; key = SbvNextExInl(&it)) {
            SYM* e = SymKeyToSymInl(key);
            int off = e->kind == SK_TMP ? e->u28.frameOff : e->ssr->offset;
            for (; e; e = e->equivNext)
                STK_PSEUDO(e) = SymMakeEquiv(p, (TY)(e->size | 0x6000), e->size, e->offset + (off - ov->offset));
        }
    }
}

// 0x10bec820 (/GS and an SEH scope in the original: the ObjectCode lookup)
struct ObjectCode* __fastcall GetEnCFile(void)
{
    unsigned short* name;
    FILE* fp;
    struct ObjectCode* oc;
    if (Obj_name == 0)
        fatal(0x25, L"");
    name = GetEnCFileName(0);
    fp = _wfsopen((const wchar_t*)name, L"r", 0x40);
    if (fp == 0) {
        io_fatal(0x53, (wchar_t*)name, (wchar_t*)GetMsgW(0xd2));
    }
    fclose(fp);
    if (ObjectCodeGetW(&oc, 0x14c, name) == 0)
        fatal(0x25, name);
    return oc;
}

// 0x10bec910: "<Obj_name>.enc"
unsigned short* __fastcall GetEnCFileName(unsigned short* unused)
{
    const wchar_t* name = (const wchar_t*)Obj_name;
    size_t n = wcslen(name) + 5;
    wchar_t* dst = (wchar_t*)getmem(0, n * 2);
    wcscpy_s(dst, n, name);
    wcscat_s(dst, n, L".enc");
    return (unsigned short*)dst;
}

// 0x10bec960 regs: f eax
void __fastcall AllocatePad(FUNC* f, int size, TEMPLIST* temps)
{
    if (size >= 0) {
        if (SSRFUNC_PADSIZE(f->entry) == 0) {
            Alloc_local -= size;
            SSRFUNC_PADSIZE(f->entry) = size;
            for (; temps; temps = temps->next) {
                SYM* s = temps->sym;
                if (s->kind == SK_TMP) s->u28.frameOff -= size;
                else s->ssr->offset -= size;
            }
            return;
        } else
            ICE(0x9e6);
    }
    ICE(0x9e5);
}

// 0x10bec9d0 regs: f esi
__declspec(dllimport) int __cdecl FSGetFrameInfo(FunctionSymbols* fs, unsigned* total, int* a, int* b);
__declspec(noinline) static void __fastcall CalculatePadSize(FunctionSymbols* fs, FUNC* f, TEMPLIST* unused)
{
    TEMPLIST* temps = EncTemps;
    unsigned total;
    unsigned size;
    int a, b;
    SSRFUNC_FRAMESIZE(f->entry) = ((3 - Alloc_local) & ~3) + f->frameExtra;
    if (FSGetFrameInfo(fs, &total, &a, &b) != 0) {
        size = SSRFUNC_FRAMESIZE(f->entry);
        if (size > total) {
            size = (RTC_StackVerify != 0 ? 0x80 : 0) + 0x40;
        } else {
            size = total - size;
            if (EnCForceStaleCode != 0) {
                unsigned min;
                size += 4;
                min = (RTC_StackVerify != 0 ? 0x80 : 0) + 0x40;
                if (size <= min) {
                    AllocatePad(f, min, temps);
                    return;
                }
            }
        }
        AllocatePad(f, size, temps);
    } else {
        ICE(0xa0d);
    }
}

// 0x10beca90
__declspec(noinline) void __fastcall AllocatePreviousLocals(FunctionSymbols* fs)
{
    char namebuf[260];
    void* en;
    void* v;
    int savedLocal = Alloc_local;
    if (FSGetEnumLocals(fs, &en) == 0)
        return;
    while (ESVNext(en) != 0) {
        TEMPLIST* n;
        SSR* found = 0;
        int typeIdx, off;
        ESVGet(en, &v);
        SVName(v, namebuf);
        typeIdx = SVTypeIndex(v);
        off = SVOffBP(v);
        SVRelease(v);
        if (Alloc_local >= off)
            Alloc_local = off;
        for (n = LocalSyms; n && !found; n = n->next) {
            SSR* ssr = (SSR*)n->sym;
            if (ssr->feType == typeIdx && ssr->name != 0) {
                if (strcmp(namebuf, und_name_aux(ssr, 0, 0)) == 0) {
                    if (!(ssr->flags & SSRF_ALLOCATED))
                        found = ssr;
                    else if (ssr->offset < off) {
                        int old = ssr->offset;
                        ssr->offset = off;
                        off = old;
                    }
                }
            }
        }
        if (found == 0)
            continue;
        if (savedLocal < found->size + off) {
            if (FUNC_COOKIE(Function) != 0)
                EnCForceStaleCode = 1;
        } else {
            found->flags |= SSRF_ALLOCATED;
            found->offset = off;
            if (found->sym)
                found->sym->fl5 |= 0x20;
            if (RTC_StackVerify != 0)
                RtcReallocateLocal(found);
        }
    }
    ESVRelease(en);
}

// 0x10becc50 regs: f esi
void __fastcall StkInitAllocation(FUNC* f)
{
    Alloc_local = 0;
    if (CanonLocal != 0) {
        u8 fl;
        CanonLocal->offset = allotemp(CanonLocal->size, 1u << ((CanonLocal->attr >> 25) & 0xf));
        CanonLocal->flags |= SSRF_ALLOCATED;
        CanonLocal->sym->fl5 |= 0x20;
        fl = FUNC_FRAMEFLAGS(f) & 1;
        if (fl && f->paramFrameReg != REGSYM_EBP && ((f->entry->flags & 0x1000) || (f->flags & 0x140000))) {
            Alloc_local = -((3 - (Alloc_local - 4)) & ~3);
            if (Alloc_local > 0)
                fatal(0x7e, L"2G");
        }
        if (fl) {
            MDCanonLocalPad = Alloc_local;
            allotemp(0, 4);
            MDCanonLocalPad -= Alloc_local;
        }
    }
    StkAllocateSecurityCookie();
}

// 0x10becd20 regs: s ecx. Callback of walk_syms_with_context: on EnC rebuild collects the front-end locals sorted
// by key (LocalSyms), otherwise just forgets the frame home of an auto
void __fastcall initSymbolForCleanStackAlloc(SSR* s)
{
    if (s->cls == 1 && (s->attr & 0x1c000) == 0x4000) {
        if (EnCRebuildFile) {                           // 0x10d0fab8 [I name]
            TEMPLIST* n;
            TEMPLIST** pp;
            s->flags &= ~SSRF_ALLOCATED;
            if (EnC_build && s->subcls == 0x26 && s->name == 0) {
                if (s->sym) StkAddEncTemp(s->sym);
                return;
            }
            n = (TEMPLIST*)getmem(7, sizeof(TEMPLIST));
            n->sym = (SYM*)s;
            pp = &LocalSyms;
            if (*pp != 0) {
                u32 key = s->key;
                do {
                    if (((SSR*)(*pp)->sym)->key >= key) break;
                    pp = &(*pp)->next;
                } while (*pp != 0);
            }
            n->next = *pp;
            *pp = n;
        } else if (s->sym) {
            s->flags &= ~SSRF_ALLOCATED;
            s->sym->base->fl5 &= 0xdf;
        }
    }
}

// 0x10becde0 regs: s esi
__declspec(noinline) void __fastcall StkAllocateTemp(SYM* s)
{
    // StkElemAlign inlined as the original spelled it: the cap ternary is written twice
    // (two `test ecx` / `mov reg,fa` / `mov reg,4` blocks), and alignCode-1 stays in a byte.
    unsigned char b = (unsigned char)(s->alignCode - 1);
    int a = (int)(1i64 << b);
    int fa = FUNC_ALIGN(Function);
    if (a >= (fa ? fa : 4))
        a = fa ? fa : 4;
    s->u28.frameOff = allotemp(s->size, a);
    s->fl5 |= 0x20;
    if (EnC_build != 0) {
        TEMPLIST* n = (TEMPLIST*)getmem(7, sizeof(TEMPLIST));
        n->sym = s;
        n->next = EncTemps;
        EncTemps = n;
    }
}

// 0x10bece50
__declspec(noinline) void __fastcall StkAddEncTemp(SYM* s)
{
    TEMPLIST* n = (TEMPLIST*)getmem(7, sizeof(TEMPLIST));
    n->sym = s;
    n->next = EncTemps;
    EncTemps = n;
}

// 0x10bece80 regs: s eax
__declspec(noinline) void __fastcall StkAllocateAutomatic(SSR* s)
{
    if (RTC_StackVerify == 0)
        goto alloc;
    if (!EnC_build && !EnC_rebuild) {
        if (s->name != 0) {
            SYM* sym = s->sym;
            if (sym == 0) {
                if ((s->flags & 0x2000) || (s->attr & 0x1f) == 6) goto addrtaken;
            } else if (sym->base->ssr != 0) {
                if ((sym->fl5 & 2) || TY_CLASS(sym->ty) == 6) goto addrtaken;
                if (TY_CLASS(sym->ty) == 7) {
                    RtcAllocateAddrTaken(s);
                    goto fin;
                }
            }
        }
        if ((SYM*)s != RtcAllocaListHead) goto alloc;
    }
addrtaken:
    RtcAllocateAddrTaken(s);
    goto fin;
alloc:
    {
        int size = s->sym ? s->sym->base->size : s->size;
        int align = 1 << ((s->attr >> 25) & 0xf);
        int cap = FUNC_ALIGN(Function);
        s->flags |= SSRF_ALLOCATED;
        if (align >= (cap ? cap : 4))
            align = cap ? cap : 4;
        s->offset = allotemp(size, align);
    }
fin:
    if (s->sym)
        s->sym->fl5 |= 0x20;
}

// 0x10becf60
void __fastcall AllocateAutomatics(FUNC* f)
{
    TEMPLIST* n;
    for (n = LocalSyms; n; n = n->next)
        if (!(((SSR*)n->sym)->flags & SSRF_ALLOCATED))
            StkAllocateAutomatic((SSR*)n->sym);
    for (n = EncTemps; n; n = n->next)
        if (!(n->sym->ssr->flags & SSRF_ALLOCATED))
            StkAllocateAutomatic(n->sym->ssr);
}

// 0x10becfb0
__declspec(noinline) void __fastcall StkBuildFreshStack(FUNC* f, int encRebuild)
{
    FunctionSymbols* fs;
    if (encRebuild != 0) {
        if (FuncSymsGet(SSR_FIELD(f->entry, 4, void*), EncFile, &fs) == 0) {
            StkBuildFreshStack(f, 0);
            return;
        }
    }
    LocalSyms = 0;
    EncTemps = 0;
    walk_syms_with_context(WALK_EACH, 1, initSymbolForCleanStackAlloc);
    StkInitAllocation(f);
    if (encRebuild != 0) {
        EnCForceStaleCode = 0;
        AllocatePreviousLocals(fs);
    }
    AllocateAutomatics(f);
    StkAllocateLocals(f, 0);
    if (EnC_build != 0) {
        if (encRebuild == 0) {
            AllocatePad(f, (RTC_StackVerify != 0 ? 0x80 : 0) + 0x40, EncTemps);
            return;
        }
    } else if (encRebuild == 0)
        return;
    CalculatePadSize(fs, f, 0);
    if (encRebuild != 0)
        FSRelease(fs);
}

// 0x10bed0a0
void __fastcall StkSetStackAlignment(FUNC* f)
{
    SYMPOOL* pool_;
    int a = 4;
    CGNODE* cg = f->entry->cg;
    SYM* s;
    if (cg == 0 || !(cg->flags & 0x200000))
        FUNC_ALIGN(f) = 4;
    else
        a = FUNC_ALIGN(f);
    if (f->flags & FUNCF_MUSTALIGN) {
        int cur;
        FOR_EACH_SYM(s) {
            if (s->base == s && (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA)
                && (s->fl7 & 0x10)) {
                u8 ac = s->alignCode - 1;
                int al = (int)(1i64 << ac);
                if (a <= al) a = al;
            }
        }
        cur = FUNC_ALIGN(f);
        if (cur < a) {
            FUNC_FRAMEFLAGS(f) |= 1;
            FUNC_ALIGN(f) = a;
            return;
        }
        if (f->entry->cg != 0 && (f->entry->cg->flags & 0x80000) && a != 0) {
            FUNC_FRAMEFLAGS(f) |= 1;
            if (cur <= 8) cur = 8;
            FUNC_ALIGN(f) = cur;
        }
    }
}

// 0x10bed1a0 regs: delta edi
void __fastcall StkUpdateOverlayOffsets(int unused, int delta)
{
    OVERLAY** pp = &OverlayList;
    OVERLAY* ov;
    for (ov = OverlayList; ov; ov = ov->next) {
        if (delta == 0) {
            if (ov->syms != 0) {
                SYM* e = ov->syms->sym;
                ov->offset = e->kind == SK_TMP ? e->u28.frameOff : e->ssr->offset;
            } else if (ov->bv != 0) {
                SBVITER32 it;
                unsigned key = SbvNextEx(ov->bv, (SBVITER*)&it);
                if (key != 0xffffffff) {
                    SYM* e = BESymTab->keyMap[key >> 5]->slot[key & 0x1f].base;
                    ov->offset = e->kind == SK_TMP ? e->u28.frameOff : e->ssr->offset;
                } else { pp = &ov->next; continue; }
            } else {
                *pp = ov->next;             // empty overlay: unlink
                continue;
            }
        } else if (ov->offset < 0)
            ov->offset -= delta;
        pp = &ov->next;
    }
}
