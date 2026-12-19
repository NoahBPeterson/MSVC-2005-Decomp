// c2.dll reader.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\reader.obj): the IL reader. Decodes the
// 'e' (expression) IL of one function into tuples, one IL node at a time on a stack of partially built
// expressions (TUPSTACK). FIRST DRAFT: written from the Ghidra decompilation; see reader.md for what is
// outlined / not transcribed. Built as C, /O2 /Gr, /GL + /LTCG.
#include "c2.h"

/* ---- reader.obj types: to merge into il.h (PART 3) ---- */

IL_CHK(TUPSTACK, sizeof(TUPSTACK) == 0x1c);

#define SYM_B34(s) (*(u8*)&(s)->vinfo)      // SYM+0x34 low byte: bit0 = pointer-typed temp [I]

/* ---- reader.obj globals: to merge into c2.h (driver globals) ---- */

/* ---- prototypes of other modules used here: to merge into c2.h "other modules" ---- */

/* ---- reader.obj prototypes: to merge into c2.h "reader (rdr.obj)" (or a new reader.h) ---- */
#define tagTUPSTACK TUPSTACK

static TUPLE* RdrNewLabelTuple(FUNC* f);

/* ---- declarations added by the second pass (RdrExtract .. const_cvt): to merge into the headers named ---- */

#define ICE_FILE C2_SRCDIR L"reader.c"
#define RDR_ICE_DUMMY 0

// not original: the inlined "recycle a TUPSTACK" idiom that every pop/free site of the original repeats
static void RdrTupStackPopFreeInl(TUPSTACK* p)
{
    if (p->freeList != 0)
        TupFreeList(p->freeList);
    p->head->u.h.next = 0;
    p->tail = p->head;
    p->next = TupStackFree;
    TupStackFree = p;
}
void __fastcall RdrTupStackPopFree(TUPSTACK* p) { RdrTupStackPopFreeInl(p); }

// 10bcb360
FUNC* __fastcall RdrReadProc(SSR_FUNC* ssr)
{
    FUNC* f;
    TUPLE* head;
    TUPLE* tail;
    TUPSTACK* stk = 0;
    SSR* savedSymtab;
    SSR_LABEL* lab;
    int local8;
    u32 flags;

    if (FromInlining == 0)
        FIsEntryPoint = is_entrypoint_helper(ssr, 0);
    f = (FUNC*)getmem(0, 0xc4);
    CurFunc = f;
    f->entry = ssr;
    f->symtab = (SSR**)getmem(0, 0x1000);
    // FUNC.flags are copied bit by bit from SSR_FUNC.flags50 and the module switches
    f->flags = (f->flags & ~FUNCF_CXXEH) | ((ssr->flags50 << 10) & FUNCF_CXXEH);
    f->flags = (f->flags & ~FUNCF_EH20) | ((ssr->flags50 << 11) & FUNCF_EH20);
    f->flags = (f->flags & ~FUNCF_EH21) | ((ssr->flags50 << 11) & FUNCF_EH21);
    f->flags = (f->flags & ~FUNCF_B22) | ((ssr->flags50 << 3) & FUNCF_B22);
    f->flags = (f->flags & ~FUNCF_EHS) | ((Module->flags44c >> 12) & FUNCF_EHS);
    if (FWvmSafe)
        f->flags2 |= FUNCF2_WVMSAFE;
    f->flags = (f->flags & ~FUNCF_B27) | ((ssr->flags50 << 12) & FUNCF_B27);
    if (Module->flags44c & MODFLAG_ZI)
        f->lineInfo = getmem(0, 0x18);
    IsVirtualLineNumber = 1;
    LineNumber = 0;
    LineOffset = 0;
    if (FromInlining == 0 && OutlinedCount == 0) {
        g_10d0eeec = 0;
        g_10d0eef8 = 0;
        g_10d0eef0 = 0;
    }
    BaseLineNumber = g_10d0eef0;
    g_10d0eee8 = 0;
    g_10d0eefc = 0;
    g_10d0eef4 = 1;
    f->baseLine = g_10d0eef0;

    // the instruction stream starts with two OPBLOCK markers
    head = TupAlloc(TK_BLOCK);
    head->u.h.opcode = OPBLOCK;
    head->u.ins.line = 0;
    tail = TupAlloc(TK_BLOCK);
    tail->u.h.opcode = OPBLOCK;
    tail->u.ins.line = 0;
    TupInsertAfter(head, tail);
    FgBuildNullFlowGraph(f, head, tail, FromInlining != 0 ? 7 : 3);

    if (SSR_FIELD(ssr, 0xb0, u32) & 0x400) {
        PogoGenerateThunk(f);
        return f;
    }
    if (ssr->attr & 0x10000) {
        if (Module->flags454 & MODFLAG2_CLRPURE) {
            Nerrors++;
            fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\reader.c", 0xb5);
        }
        RdrGenerateThunk(f, 0);
        return f;
    }
    ssr->attr |= 0x100000;
    ScopeMap = getmem(0, 0xc);
    if ((ssr->flags50 & SSRF_PCH) == 0)
        PIlPtr = ModGetILMap(&Module->il[IL_SY], Module->ltcgFile, Module->ltcgObj, IL_SY);
    else
        PIlPtr = ModGetPchData(Module);
    PIlPtr->cur = PIlPtr->base + ssr->syOff;
    getsym(f);
    while (ScopeMap->prev != 0)         // walk to the outermost scope
        ScopeMap = ScopeMap->prev;
    ScopeMap = ScopeMap->next;
    NewSyms = 0;
    if ((ssr->flags50 & SSRF_PCH) == 0)
        PIlPtr = ModGetILMap(&Module->il[IL_EX], Module->ltcgFile, Module->ltcgObj, IL_EX);
    else
        PIlPtr = ModGetPchData(Module);
    PIlPtr->cur = PIlPtr->base + ssr->exOff;
    savedSymtab = (SSR*)Symtab;
    Symtab = f->symtab;
    g_10d40c3c = 0;
    DontRemoveCalls = 1;
    lab = newlabel();
    Symtab = (SSR**)savedSymtab;
    ExitLabel = TupAlloc(TK_LABEL);
    ExitLabel->u.ins.x24.label = lab;
    ExitLabel->u.h.opcode = OPLABEL;
    lab->tuple = ExitLabel;
    ExitLabel->u.ins.line = 0;
    ExitLabel->u.ins.x24.label->subcls = 0x1f;
    TyPtrType = 0x3004;
    TyUPtrType = 0x4004;
    flags = f->flags;
    HasExitGoto = 0;
    MaxMustAlignSize = 0;
    if ((flags & FUNCF_B27) || ((flags & FUNCF_CXXEH) && Wvm_flag != 0))
        f->flags = flags & ~FUNCF_EHS;
    RdrGetTuples(f, &stk, head, -1, 1);
    LineNumber = 0;
    LineOffset = 0;
    if (Runtime_checks != 0)
        RtcEmitInitialization();
    TyPtrType = 0x1004;
    TyUPtrType = 0x2004;
    local8 = 1;
    RdrFinalCleanup(f, head, &local8);
    if (MaxMustAlignSize != 0 && MaxMustAlignSize > 4) {
        if ((f->entry->flags50 & SSRF_MUSTALIGN) == 0 && (f->flags & FUNCF_ASM) == 0) {
            Nerrors++;
            fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\reader.c", 0x125);
        }
        f->flags |= FUNCF_MUSTALIGN;
    }
    if (local8 != 0)
        SSR_FIELD(ssr, 0x8e, u8) |= 0x20;
    LineNumber = 0;
    // bit 6 of ssr+0x8e = !(FUNC.flags bit 1)
    SSR_FIELD(ssr, 0x8e, u8) ^= (~((u8)(f->flags >> 5) << 6) ^ SSR_FIELD(ssr, 0x8e, u8)) & 0x40;
    LineOffset = 0;
    if (FWvmManagedNative != 0 || Wvm_flag != 0)
        WvmConvertInlineAsm(f);
    RdrReadProcEnd();
    if (Module->flags44c & MODFLAG_ZI)
        RdrSetLocBlk(f);
    Allotemp_list = 0;
    DontRemoveCalls = 0;
    if (NoCodeGenPass == 0) {
        WpaGenConstGlobInfoUse(f);
        if (FromInlining == 0) {
            u32 saved = 0;
            int cleared = 0;
            if (BottomOpt != 0) {
                CGNODE* cg = f->entry->cg;
                if (cg != 0 && (f->entry == cg->entry || (PogoMasterFlag == 1 && SSR_FIELD(f->entry, 0xac, SSR_FUNC*) == cg->entry))
                    && (cg->flags & 0x400)) {
                    saved = f->entry->flags50;
                    f->entry->flags50 = saved & ~4u;
                    cleared = 1;
                }
            }
            WpaGenConstParamInfoUse(f);
            WpaGenRangeParamInfoUse(f);
            if (BottomOpt != 0) {
                CGNODE* cg = f->entry->cg;
                if (cg != 0 && (f->entry == cg->entry || (PogoMasterFlag == 1 && SSR_FIELD(f->entry, 0xac, SSR_FUNC*) == cg->entry))
                    && (cg->flags & 0x400))
                    f->entry->flags50 = saved;
            }
            (void)cleared;
            WpaMemorizeParamInfo(f);
        }
    }
    if (PogoFlag != 0 && f->pogoChecksum == 0) {
        u32 sum = PogoFgComputeChecksumHelper(0, ((BLOCK*)f->fg->g.first)->first);
        if (sum == 0)
            sum = 0xffffffffu;
        f->pogoChecksum = sum;
    }
    return f;
}

// 10bcb910 regs: f in edi (the second parameter is unused)
void __fastcall RdrGenerateThunk(FUNC* f, void (__fastcall* gen)(FUNC*, TUPLE*))
{
    TUPLE* t;
    TUPLE* entry;
    BLOCK* b;

    f->flags |= FUNCF_NOOPT;
    entry = TupAlloc(TK_ENTRY);
    t = entry;
    t->u.h.opcode = OPENTRY;
    t->u.ins.x20.operand = f;
    t->u.ins.line = LineOffset;
    {
        TUPLE* a = ((BLOCK*)f->fg->g.first)->first;
        t->u.h.next = a->u.h.next;
        a->u.h.next = t;
        t->u.ins.prev = a;
        t->u.h.next->u.ins.prev = t;
    }
    t = TupAlloc(TK_EXIT);
    t->u.ins.line = LineOffset;
    t->u.h.opcode = OPEXIT;
    t->u.exit.value = (int)f;
    b = (BLOCK*)f->fg->g.last;
    {
        TUPLE* a = b->end;
        t->u.ins.prev = a->u.ins.prev;
        a->u.ins.prev = t;
        t->u.h.next = a;
        t->u.ins.prev->u.h.next = t;
    }
    WvmMdMakeUnmanagedThunk(f, entry);
}

// 10bcb9a0 regs: instr in ebx, leaf in esi
TUPLE* __fastcall RdrAddVolatileAssignment(TUPLE* instr, TUPLE* leaf, int isSrc)
{
    unsigned op = instr->u.h.opcode;
    unsigned cls;
    TUPLE* t;
    TUPLE* reg;
    TUPLE* sz;

    if (op == OPMBVOLATILEASSIGN || op == OPVOLATILEASSIGN)
        return leaf;
    if (op == OPMBASSIGN) {
        instr->u.h.opcode = OPMBVOLATILEASSIGN;
        return leaf;
    }
    if (op == OPASSIGN) {
        instr->u.h.opcode = OPVOLATILEASSIGN;
        return leaf;
    }
    cls = TY_CLASS(leaf->u.h.type);
    if (isSrc) {
        if (cls != TYC_BLOCK && cls != TYC_BLOCK7) {
            t = TupMakeTmpUnary(OPVOLATILEASSIGN, leaf->u.h.type, leaf, TupInsertBefore, instr);
        } else {
            sz = TupMakeIntConst(0x1004, TY_SIZE(leaf->u.h.type));
            t = TupMakeTmpMbUnary(OPMBVOLATILEASSIGN, leaf->u.h.type, leaf, sz, TupInsertBefore, instr);
        }
        return TupReplaceSrc(instr, leaf, t->u.instr.dst);
    }
    reg = TupMakeTmpReg(leaf->u.h.type);
    if (cls == TYC_BLOCK || cls == TYC_BLOCK7) {
        sz = TupMakeIntConst(0x1004, TY_SIZE(leaf->u.h.type));
        TupMakeMbUnary(OPMBVOLATILEASSIGN, leaf->u.h.type, leaf, reg, sz, TupInsertAfter, instr);
    } else {
        TupMakeUnary(OPVOLATILEASSIGN, leaf->u.h.type, leaf, reg, TupInsertAfter, instr);
    }
    reg->u.reg.sym->def = instr;
    return TupReplaceDst(instr, leaf, reg);
}

// A fresh label tuple in f's symbol table (SSR_LABEL by newlabel, TK_LABEL tuple, as RdrReadProc builds ExitLabel).
static TUPLE* RdrNewLabelTuple(FUNC* f)
{
    SSR** saved = Symtab;
    SSR_LABEL* lab;
    TUPLE* t;

    Symtab = f->symtab;
    lab = newlabel();
    Symtab = saved;
    t = TupAlloc(TK_LABEL);
    t->u.ins.x24.label = lab;
    t->u.h.opcode = OPLABEL;
    lab->tuple = t;
    t->u.ins.line = 0;
    return t;
}

// 10bcbad0: expands memcmp(a, b, n) (fast version) into a word loop followed by an unrolled byte loop.
// The branch targets of the TupMakeBranch calls were not recoverable from the decompilation (marked [I]).
// The original inlines TupMakeTmpVar/TupMakeTmpReg (LTCG, cross-module); reproduce those bodies here.
static __forceinline TUPLE* RdrTmpVarInlined(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.type = ty;
    t->u.reg.sym = s;
    t->u.h.opcode = OPLOCAL;
    return t;
}
static __forceinline TUPLE* RdrTmpRegInlined(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.type = ty;
    t->u.reg.sym = s;
    t->u.reg.reg = s;
    t->u.h.opcode = OPREG;
    return t;
}
static __forceinline TUPLE* RdrUseLeafInlined(TUPLE* l)
{
    if (TKBIT(l) & TK_LEAF_MASK) {
        if (l->u.leaf.lflags & 0x10)
            l = TupCopy(l);
        l->u.leaf.lflags |= 0x10;
    }
    return l;
}
static __forceinline TUPLE* RdrIntConstInlined(TY ty, __int64 value)
{
    TUPLE* t = TupAlloc(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    t->u.icon.value = TupFixIval(value, ty);
    return t;
}
TUPLE* __fastcall RdrInlineMemcmpFastIntrinsic(FUNC* f, TUPLE* call)
{
    TUPLE* dstLeaf = call->u.instr.dst;
    TUPLE* a0 = call->u.instr.src;              // argument leaves, last-pushed first
    TUPLE* a1 = a0->u.h.next;
    TUPLE* a2 = a1->u.h.next;
    TUPLE* cA = TupCopy(a2->u.reg.sym->def->u.instr.src);
    TUPLE* cB = TupCopy(a1->u.reg.sym->def->u.instr.src);
    TUPLE* cN = TupCopy(a0->u.reg.sym->def->u.instr.src);
    TUPLE* tA = RdrTmpVarInlined(cA->u.h.type);
    TUPLE* tB = RdrTmpVarInlined(cB->u.h.type);
    TUPLE* tN = RdrTmpVarInlined(cN->u.h.type);
    TUPLE* res = RdrTmpVarInlined(0x1004);
    TUPLE* diff = RdrTmpVarInlined(0x1004);
    TUPLE* L1 = RdrNewLabelTuple(f);
    TUPLE* L2 = RdrNewLabelTuple(f);
    TUPLE* L3 = RdrNewLabelTuple(f);
    TUPLE* L4 = RdrNewLabelTuple(f);
    TUPLE* L5 = RdrNewLabelTuple(f);
    TUPLE* L6 = RdrNewLabelTuple(f);
    TUPLE* t;
    TUPLE* m1;
    TUPLE* m2;
    TUPLE* x1;
    TUPLE* x2;
    TUPLE* cmp;
    TUPLE* br;
    int i;

    // tA = a; tB = b; tN = n
    t = TupMakeUnary(OPASSIGN, tA->u.h.type, tA, cA, TupInsertAfter, call);
    t = TupMakeUnary(OPASSIGN, tB->u.h.type, tB, cB, TupInsertAfter, t);
    t = TupMakeUnary(OPASSIGN, tN->u.h.type, tN, cN, TupInsertAfter, t);
    br = TupMakeBranch(OPGOTO, 0, L1, 0, 0, TupInsertAfter, t);     // [I] target
    TupInsertAfter(br, L1);

    // word loop: if (*(int*)tB != *(int*)tN) goto bytes
    m1 = TupMakeIndir(OPBASED, 0x1004, 0, 0, RdrUseLeafInlined(tB), 0, 0, 1);
    m2 = TupMakeIndir(OPBASED, 0x1004, 0, 0, RdrUseLeafInlined(tN), 0, 0, 1);
    x1 = RdrTmpRegInlined(0x1004);
    x1->u.reg.sym->def = TupMakeUnary(OPASSIGN, 0x1004, x1, m1, TupInsertAfter, L1);
    x2 = RdrTmpRegInlined(0x1004);
    x2->u.reg.sym->def = TupMakeUnary(OPASSIGN, 0x1004, x2, m2, TupInsertAfter, x1->u.reg.sym->def);
    cmp = TupMakeTmpCompare(OPCMP, 0x1004, x1, x2, TupInsertAfter, x2->u.reg.sym->def);
    br = TupMakeBranch(OPBRANCH, CC_NE, L3, cmp->u.instr.dst, 0, TupInsertAfter, cmp);   // [I] target
    t = TupMakeBinary(OPSUB, tA->u.h.type, tA, tA, RdrIntConstInlined(0x2004, 4), TupInsertAfter, br);
    t = TupMakeBinary(OPADD, tB->u.h.type, tB, tB, RdrIntConstInlined(0x1004, 4), TupInsertAfter, t);
    t = TupMakeBinary(OPADD, tN->u.h.type, tN, tN, RdrIntConstInlined(0x1004, 4), TupInsertAfter, t);
    TupInsertAfter(t, L2);
    cmp = TupMakeTmpCompare(OPCMP, 0x2004, tA, RdrIntConstInlined(0x2004, 4), TupInsertAfter, L2);
    br = TupMakeBranch(OPBRANCH, CC_UGE, L1, cmp->u.instr.dst, 0, TupInsertAfter, cmp);   // [I] 2 = loop while >= 4
    cmp = TupMakeTmpCompare(OPCMP, tA->u.h.type, tA, RdrIntConstInlined(0x2004, 0), TupInsertAfter, br);
    br = TupMakeBranch(OPBRANCH, CC_EQ, L4, cmp->u.instr.dst, 0, TupInsertAfter, cmp);    // [I] 1 = EQ: nothing left
    TupInsertAfter(br, L3);

    // unrolled byte compare, up to 4 bytes
    for (i = 0; i < 4; i++) {
        m1 = TupMakeIndir(OPBASED, 0x2001, 0, 0, RdrUseLeafInlined(tB), 0, 0, 1);
        m2 = TupMakeIndir(OPBASED, 0x2001, 0, 0, RdrUseLeafInlined(tN), 0, 0, 1);
        x1 = RdrTmpRegInlined(0x1004);
        x1->u.reg.sym->def = TupMakeUnary(OPCONVERT, 0x1004, x1, m1, TupInsertAfter, br);
        x2 = RdrTmpRegInlined(0x1004);
        x2->u.reg.sym->def = TupMakeUnary(OPCONVERT, 0x1004, x2, m2, TupInsertAfter, x1->u.reg.sym->def);
        t = TupMakeBinary(OPSUB, 0x1004, diff, x1, x2, TupInsertAfter, x2->u.reg.sym->def);
        cmp = TupMakeTmpCompare(OPCMP, 0x1004, diff, RdrIntConstInlined(0x1004, 0), TupInsertAfter, t);
        br = TupMakeBranch(OPBRANCH, CC_NE, L5, cmp->u.instr.dst, 0, TupInsertAfter, cmp);  // [I] target
        if (i < 3) {
            t = TupMakeBinary(OPSUB, tA->u.h.type, tA, tA, RdrIntConstInlined(0x2004, 1), TupInsertAfter, br);
            t = TupMakeBinary(OPADD, tB->u.h.type, tB, tB, RdrIntConstInlined(tB->u.h.type, 1), TupInsertAfter, t);
            TupMakeBinary(OPADD, tN->u.h.type, tN, tN, RdrIntConstInlined(tN->u.h.type, 1), TupInsertAfter, t);
            cmp = TupMakeTmpCompare(OPCMP, tA->u.h.type, tA, RdrIntConstInlined(0x2004, 0), TupInsertAfter, t);
            br = TupMakeBranch(OPBRANCH, CC_EQ, L4, cmp->u.instr.dst, 0, TupInsertAfter, cmp);
        }
    }
    TupInsertAfter(br, L4);
    t = TupMakeUnary(OPASSIGN, 0x1004, res, RdrIntConstInlined(0x1004, 0), TupInsertAfter, L4);
    br = TupMakeBranch(OPGOTO, 0, L6, 0, 0, TupInsertAfter, t);                              // [I] jump over the sign code
    TupInsertAfter(br, L5);
    t = TupMakeUnary(OPASSIGN, 0x1004, res, RdrIntConstInlined(0x1004, 1), TupInsertAfter, L5);
    cmp = TupMakeTmpCompare(OPCMP, 0x1004, diff, RdrIntConstInlined(0x1004, 0), TupInsertAfter, t);
    br = TupMakeBranch(OPBRANCH, CC_GT, L6, cmp->u.instr.dst, 0, TupInsertAfter, cmp);
    t = TupMakeUnary(OPASSIGN, 0x1004, res, RdrIntConstInlined(0x1004, -1), TupInsertAfter, br);
    TupInsertAfter(t, L6);
    // the call's result: dst = res; the call and its argument setup go away
    TupCopy(dstLeaf);
    t = TupMakeUnary(OPASSIGN, dstLeaf->u.h.type, dstLeaf, res, TupInsertAfter, L6);
    MscUnlinkAndFreeArgs(call);
    TupUnlink(call);
    TupFree(call);
    return t;
}

// 10bccd00 regs: stack arguments. Walks the whole tuple stream once after RdrGetTuples: fixes operand types
// (pointers become integers), sets the symbol flags the later passes need, removes dead tuples and expands
// memcmp. The Wvm_flag (managed/MSIL) wrappers are not transcribed (marked below).
// The original inlines newlabel at both label-creation sites here (cross-module LTCG); do so locally.
static __forceinline SSR_LABEL* RdrNewLabelInl(void)
{
    SSR_LABEL* l = (SSR_LABEL*)getmem(0, ssr_sizeof(3));
    MODULE* m = Module;
    u32 k = Key;
    SSR** t = Symtab;
    l->fl32 |= 0x10;
    l->cls = 3;
    l->module = m;
    l->subcls = 0x20;
    if (k == 0)
        fatal(0x37);
    Key = k + 1;
    l->key = k;
    l->module = m;
    l->hashNext = t[k & 0x3ff];
    t[k & 0x3ff] = (SSR*)l;
    SsrFixAaAddressed((SSR*)l);
    if (l->cls == 4)
        SsrTryAddEntryPredefinedInfo((SSR*)l);
    l->number = LabelCounter++;
    return l;
}
void __fastcall RdrFinalCleanup(FUNC* f, TUPLE* first, int* pNoFpFlag)
{
    int skipping = 0;           // bVar5
    int depth = 0;              // local_38
    TUPLE* t = first;
    TUPLE* next;

    for (;;) {
        TUPLE* p;
        TY outTy;
        int sawDst;

        if (t == 0) {
            if (AsmDepth == 0) {
                SYMPOOL* pool;
                for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
                    SYM* s;
                    for (s = pool->slot; s < pool->bump; s++) {
                        if (s->kind != SK_FREE && (TY_CLASS(s->ty) == TYC_PTR || TY_CLASS(s->ty) == TYC_UPTR)) {
                            s->ty = (TY)s->size | 0x2000;
                            if ((SYM_B34(s) & 1) == 0) {
                                s->fl7 |= 0x20;
                                s->fl6 |= 8;
                            } else {
                                s->fl7 &= ~0x20;
                            }
                        }
                    }
                }
            }
            return;
        }
        next = t->u.h.next;
        if ((t->u.h.iflags & 1) == 0) {
            if (t->u.h.kind == TK_ENTRY) {          // the formal parameter list
                for (p = (TUPLE*)t->u.ins.x24.formals; p != 0; p = p->u.h.next) {
                    unsigned cls = TY_CLASS(p->u.h.type);
                    SYM* s = p->u.reg.sym;
                    if (cls == TYC_PTR || cls == TYC_UPTR) {
                        if ((SYM_B34(s) & 1) == 0) {
                            s->fl7 |= 0x20;
                            s->fl6 |= 8;
                        } else {
                            s->fl7 &= ~0x20;
                        }
                        p->u.h.type = (p->u.h.type & 0xfff) | (cls == TYC_UPTR ? 0x2000 : 0x1000);
                    } else if (cls == TYC_M64) {
                        f->flags |= 0xc0000000u;
                    } else if (cls == TYC_M128 || cls == TYC_M128A || cls == TYC_M128B) {
                        f->flags2 |= FUNCF2_XMMALIGN;
                    }
                    if (s->fl7 & 0x10) {
                        int k = s->kind;
                        if (k == SK_TMP || k == SK_AUTO || k == SK_PARAM || k == SK_TA) {
                            i64 al = (i64)1 << (s->alignCode - 1);
                            if (al >= MaxMustAlignSize)
                                MaxMustAlignSize = (int)al;
                        }
                    }
                }
            }
            t = next;
            continue;
        }
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        outTy = 0x1004;
        sawDst = 0;
        if (Wvm_flag == 0) {
            for (p = t->u.instr.src; p != 0; p = p->u.h.next)
                if ((TKBIT(p) & TK_SYMREF_MASK) && p->u.reg.sym->def != 0)
                    depth--;
            for (p = t->u.instr.dst; p != 0; p = p->u.h.next) {
                if ((TKBIT(p) & TK_SYMREF_MASK) && p->u.reg.sym->def != 0) {
                    sawDst = 1;
                    depth++;
                }
            }
            if (!sawDst) {
                if (!skipping) {
                    if (depth > 0)
                        skipping = 1;
                } else {
                    TUPLE* mv = t;
                    if (t->u.h.kind == TK_BRANCH) {
                        TUPLE* c = t->u.instr.src->u.h.next;
                        mv = 0;
                        if (c != 0 && (TKBIT(c) & TK_SYMREF_MASK) && c->u.reg.sym->def != 0)
                            mv = c->u.reg.sym->def;
                    }
                    if (mv != 0)
                        SduMoveExpr(mv);
                    if (depth == 0)
                        skipping = 0;
                }
            }
        }
        if (TY_CLASS(t->u.h.type) == TYC_FLOAT || (t->u.h.kind == TK_CALL && TupCallHasIEEE(t)))
            *pNoFpFlag = 0;

        switch (t->u.h.opcode) {
        case OPCMP:
            outTy = 0x2004;
            break;
        case OPEXITGOTO:                // 0x2c7: a branch around an __asm / cleanup region
            if (AsmDepth != 0) {
                TUPLE* last = t;
                TUPLE* lab;
                SSR** saved = Symtab;
                SSR_LABEL* l;
                while (last->u.h.next != 0)
                    last = last->u.h.next;
                Symtab = f->symtab;
                l = RdrNewLabelInl();
                Symtab = saved;
                lab = TupAlloc(TK_LABEL);
                lab->u.ins.x24.label = l;
                lab->u.h.opcode = OPLABEL;
                l->tuple = lab;
                lab->u.ins.line = 0;
                TupInsertAfter(last, lab);
                TupReplaceBranchTarget(t, lab, 0);
                if (t == last)
                    next = lab;
            }
            if (next != 0) {
                if (next->u.h.opcode == OPBRANCH && t->u.ins.prev->u.h.opcode == OPCMP) {
                    SduRemoveNoEffectDef(t->u.ins.prev->u.instr.src);
                    TupFreeList(next->u.instr.src->u.h.next);
                    next->u.instr.src->u.h.next = 0;
                    TupRemove(next);
                    next = t->u.h.next;
                } else if (next->u.h.kind == TK_RETURN && t->u.ins.prev->u.h.kind == TK_CALL
                           && t->u.ins.prev->u.instr.src != 0
                           && (TKBIT(t->u.ins.prev->u.instr.src) & TK_SYMREF_MASK)
                           && t->u.ins.prev->u.instr.src->u.reg.sym->def != 0) {
                    SduRemoveNoEffectDef(t->u.ins.prev->u.instr.src);
                    TupRemove(next);
                    next = t->u.h.next;
                }
            }
            break;
        case OPASM:
        case OPASSUME:
            AsmDepth++;
            RdrFinalCleanup(f, (TUPLE*)t->u.eh.aux, pNoFpFlag);
            AsmDepth--;
            break;
        case OPPUSHSTATE:
            AsmDepth++;
            RdrFinalCleanup(f, *(TUPLE**)t->u.eh.aux, pNoFpFlag);
            AsmDepth--;
            break;
        }

        {
            unsigned cls = TY_CLASS(t->u.h.type);
            if (cls == TYC_UPTR)
                outTy = 0x2004;
            if (cls == TYC_PTR || cls == TYC_UPTR)
                t->u.h.type = (t->u.h.type & 0xf000) ^ ((t->u.h.type ^ outTy) & 0xfff) ^ (outTy & 0xf000) ^ 0;   // keeps the size bits
            else if (cls == TYC_FLOAT && AsmDepth == 0)
                Fltused = 1;
        }

        // operands: src list then dst list
        {
            TUPLE* op = t->u.instr.src;
            int inDst = 0;
            for (;;) {
                unsigned c;
                TY nt;
                if (op == 0) {
                    if (inDst)
                        break;
                    op = t->u.instr.dst;
                    inDst = 1;
                    if (op == 0)
                        break;
                }
                p = op->u.h.next;
                c = TY_CLASS(op->u.h.type);
                if (c == TYC_PTR || c == TYC_UPTR) {
                    if (((t->u.h.kind != TK_CALL && t->u.h.kind != TK_INTRINSIC && t->u.h.opcode != OPCONVERT)
                         || op == t->u.instr.dst))
                        nt = outTy;
                    else
                        nt = 0x1004;
                    if (TY_CLASS(op->u.h.type) == TYC_UPTR) {
                        nt = (outTy & 0xfff) | 0x2000;
                        if (op->u.h.kind == TK_ICONST)
                            op->u.icon.value &= 0xffffffffu;
                    }
                    if ((op->u.leaf.lflags & 0x20) == 0) {
                        if (op->u.h.type == 0x8000 && op->u.h.kind == TK_ICONST) {
                            op->u.h.type = nt;
                        } else {
                            nt = (op->u.h.type ^ nt) & 0xfff ^ nt;
                            op->u.h.type = nt;
                            goto fixsym;
                        }
                    } else {
                        nt = (TY_CLASS(op->u.h.type) == TYC_UPTR) ? ((op->u.h.type & 0xfff) | 0x2000)
                                                                   : ((op->u.h.type & 0xfff) | 0x1000);
                        op->u.h.type = nt;
                    fixsym:
                        if (TKBIT(op) & TK_SYMREF_MASK) {
                            SYM* s = op->u.reg.sym;
                            s->fl6 |= 8;
                            if (TY_CLASS(s->ty) == TYC_PTR || TY_CLASS(s->ty) == TYC_UPTR) {
                                s->ty = nt;
                                if ((SYM_B34(s) & 1) == 0)
                                    s->fl7 |= 0x20;
                                else
                                    s->fl7 &= ~0x20;
                            } else if (!TyCompatible(s->ty, nt)) {
                                op->u.reg.sym = SymMakeEquiv(s, nt, 0, 0);
                            }
                        }
                    }
                    if (op->u.h.kind == TK_INDIR
                        && ((op->u.h.iflags & 0x80) != 0 || op->u.mem.hshVar == 0
                            || (((u8*)op->u.mem.hshVar)[0x16] & 1) == 0))
                        op->u.leaf.f0c = 1;         // [I] pointer-typed memory reference: alias class 1
                } else if (c == TYC_FLOAT) {
                    f->flags |= FUNCF_SSEPEEP;
                    if (op->u.h.kind == TK_INDIR
                        && (op->u.mem.hshVar == 0 || (((u8*)op->u.mem.hshVar)[0x16] & 1) == 0))
                        op->u.leaf.f0c = 2;
                    f->flags2 |= 1;
                } else if (c == TYC_M64) {
                    f->flags |= 0xc0000000u;
                } else if (c == TYC_M128 || c == TYC_M128A || c == TYC_M128B) {
                    f->flags2 |= FUNCF2_XMMALIGN;
                }
                if ((op->u.h.kind == TK_SYM || op->u.h.kind == TK_DATAADDR) && (op->u.reg.sym->fl7 & 0x10)) {
                    int k = op->u.reg.sym->kind;
                    if (k == SK_TMP || k == SK_AUTO || k == SK_PARAM || k == SK_TA) {
                        i64 al = (i64)1 << (op->u.reg.sym->alignCode - 1);
                        if (al >= MaxMustAlignSize)
                            MaxMustAlignSize = (int)al;
                    }
                }
                // copy propagation of a known initial value (constants) into scalar uses
                if (Globopt_flag != 0 && FWvmSafe == 0 && AsmDepth == 0 && !inDst
                    && op->u.h.kind == TK_SYM && (op->u.leaf.lflags & 0x40) == 0 && (op->u.reg.sym->fl7 & 0x80)) {
                    TUPLE* v = GoptFindCopyInitValue(f, op->u.reg.sym, op->u.h.type, 1);
                    if (v != 0) {
                        if (v->u.h.kind == TK_CODEADDR && PogoMasterFlag != 0) {
                            TupFree(v);
                        } else {
                            if (op->u.leaf.lflags & 0x20)
                                v = TupMakeTmpUnary(OPASSIGN, v->u.h.type, v, TupInsertBefore, t)->u.instr.dst;
                            TupReplaceSrc(t, op, v);
                        }
                    }
                }
                op = p;
            }
        }

        if (t->u.h.opcode == OPINTRINSIC) {
            unsigned in = t->u.intrin.intrin;
            if (in >= 0x65b && in < 0x65d) {         // 0x65b, 0x65c: remove the marker intrinsic
                next = t->u.h.next;
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
                t = next;
                continue;
            }
            if (in == 0x222) {                      // a label-list intrinsic: becomes an annotated label
                TUPLE* q;
                struct SYMLINK { struct SYMLINK* next; SYM* sym; }* head = 0;
                struct SYMLINK* tailp = 0;
                SSR_LABEL* l;
                TUPLE* lab;
                for (q = t->u.instr.src; q != 0; q = q->u.h.next) {
                    struct SYMLINK* n = (struct SYMLINK*)getmem(0, 8);
                    n->sym = (SYM*)q->u.reg.sym->def->u.instr.src->u.reg.sym;
                    if (head != 0)
                        tailp->next = n;
                    else
                        head = n;
                    tailp = n;
                }
                Symtab = f->symtab;
                l = RdrNewLabelInl();
                l->subcls = 'Z';
                l->sym = (SYM*)head;
                lab = TupAlloc(TK_LABEL);
                lab->u.h.opcode = OPLABEL;
                lab->u.ins.x24.label = l;
                l->tuple = lab;
                lab->u.ins.line = 0;
                lab->u.ins.prev = t->u.ins.prev;
                t->u.ins.prev = lab;
                lab->u.h.next = t;
                lab->u.ins.prev->u.h.next = lab;
                MscUnlinkAndFreeArgs(t);
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
                t = next;
                continue;
            }
            if (in == 0x6e4) {
                if (FromInlining == 0)
                    MdmAdjustTlsArrayBaseSafety(t, (f->entry->attr >> 20) & 1);
                else
                    MdmAdjustTlsArrayBaseSafety(t, InlineeNOSWITCHFIBER);
                t = next;
                continue;
            }
            if (in == 0xaa && Speed != 0 && t->u.intrin.f32 == 0 && PogoMasterFlag == 0) {
                t = RdrInlineMemcmpFastIntrinsic(f, t);
                t = next;
                continue;
            }
        }
        if (Module->flags454 & MODFLAG2_GIL) {      // managed code: note unsupported intrinsics / type-sig calls
            if (t->u.h.opcode == OPINTRINSIC) {
                u32 un = WvmGetUnsupportedIntrinsicFromMSIL(t);
                if (un != 0)
                    WvmUnsupportedCode |= un;
            } else if (t->u.h.kind == TK_CALL && t->u.instr.dst != 0) {
                SSR* callee = *(SSR**)t->u.instr.dst->u.sym.u.ssr;      // [I]
                if (callee != 0 && (callee->flags & 0x2000000) == 0) {
                    callee->flags |= 0x2000000;
                    SSR_FIELD(callee, 0x4f, u32) = WvmGetTypeSigCallSrc(t);
                }
            }
        }
        // each referenced local SYM leaf of a non-compare gets its address-taken mark (fl5 bit 1) down the equiv chain
        {
            TUPLE* q;
            for (q = t->u.instr.src; q != 0; q = q->u.h.next) {
                if (q->u.h.kind == TK_DATAADDR && t->u.h.opcode != OPCMP) {
                    SYM* b = q->u.reg.sym->base;
                    if (b->equivNext == 0) {
                        q->u.reg.sym->fl5 |= 2;
                    } else {
                        for (; b != 0; b = b->equivNext)
                            b->fl5 |= 2;
                    }
                }
            }
        }
        // [not transcribed] Wvm_flag: operands that are managed-class members get wrapped in the 0x6fa/0x6fb
        // intrinsics (IMetaGetClassFromMember path, two near-identical copies for dst then src), and
        // volatile TK_SYM / memref leaves go through RdrAddVolatileAssignment.
        for (p = t->u.instr.dst; p != 0; p = p->u.h.next)
            if (p->u.h.kind == TK_SYM || (TKBIT(p) & TK_MEMREF_MASK))
                if (p->u.leaf.lflags & 0x40)
                    RdrAddVolatileAssignment(t, p, 0);
        for (p = t->u.instr.src; p != 0; p = p->u.h.next)
            if (p->u.h.kind == TK_SYM || (TKBIT(p) & TK_MEMREF_MASK))
                if (p->u.leaf.lflags & 0x40)
                    RdrAddVolatileAssignment(t, p, 1);
        t = next;
    }
}

// 10bce230
void __fastcall RdrReadProcEnd(void)
{
    TUPSTACK* s;

    for (s = TupStackFree; s != 0; s = TupStackFree = s->next)
        TupFree(s->head);
    if (FromInlining == 0) {
        freememInl(7);
    }
}

// 10bce2a0: decodes the 'e' IL stream of one function into tuples. One iteration reads one IL node (getattrib)
// and handles it on the TUPSTACK of partially built expressions. Several cases are only outlined here (marked
// [outline]); see rdr.md.
TUPLE* __fastcall RdrGetTuples(FUNC* f, TUPSTACK** pstk, TUPLE* tail, int scopeDepth, int top)
{
    TUPSTACK* s = *pstk;            // local_84
    TUPLE* insTail = tail;          // local_7c
    TUPSTACK* sub;                  // local_78
    NODE n;                         // local_40..
    int stop = 0;                   // local_5c
    int kind = 0;                   // local_74: pending 0x99/0x9a/0xbb marker for the next entry
    int isCmpPtr = 0;               // local_70
    SSR* kindSsr = 0;               // local_4c
    TUPLE* v;
    TUPLE* t;
    TUPLE* push;
    TUPLE* result = 0;
    struct SWNODE { struct SWNODE* next; int f4, f8, fc, f10, f14; TUPLE* label; }* sw = 0;   // local_64

    for (;;) {
        push = 0;
        if (RdrRawMode == 0) {
            signed char c = *(signed char*)PIlPtr->cur++;
            if (c == -1)
                fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\reader.c", 0xba9);
            if (c == 'M') {
                RdrRawMode = 1;
            } else {
                n.rest = 0;
                getattrib(c, f, &n);
            }
        }
        if (((RTC_Uninit != 0 && n.op == 0x55) || (Expdat_nodeattrib[n.op] & 0x8000)) && s != 0 && s->post != 0
            && n.op != 0x3e && n.op != 0xbd)
            RdrEmitPostList(&s, &n);
        switch (n.op) {
        case 1: case 0x2a: case 0x2b: case 0x43:
            break;
        case 2: case 3: case 4: case 5: case 6: case 9: case 10: case 0xb: case 0xc: case 0xd:
            RdrBinaryOps(&s, n.op);
            break;
        default:
            Nerrors++;
            fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\reader.c", 0xaa2);
        case 8: case 0xe:
            RdrUnaryOp(&s, n.op);
            break;
        case 0xf: case 0x10: case 0x11: case 0x12: case 0x13: case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
            RdrOpEqs(&s, &n);
            break;
        case 0x1a:                                  // logical not
            if ((s->flags & 1) == 0) {
                u8 cc = RdrGetCondCode(&s);
                TUPLE* br = s->tail->u.instr.dst;
                ((u8*)br)[0x15] = TupCCInverse[cc] << 4 | (((u8*)br)[0x15] & 0xf);
                ((u8*)br)[0x14] ^= 1;
            } else {
                TUPLE* q = s->tail;
                s->flags ^= 2;
                while (q->u.h.kind == TK_LABEL)
                    q = q->u.ins.prev;
                ((u8*)q)[0xb] ^= 1;
            }
            break;
        case 0x1b: case 0x1c:                       // && || [not transcribed: two RdrShortCircuit calls around a
            break;                                  // RdrTopStackMerge, see the decompilation at 10bce2a0 case 0x1b]
        case 0x1f: case 0x20: case 0x21: case 0x22: case 0x23: case 0x24:
            RdrCompareOps(&s, n.op);
            break;
        case 0x26: case 0xba:
            RdrOpName(&s, &n, f);
            break;
        case 0x27:
            RdrOpField(&s, &n);
            break;
        case 0x28:
            RdrOpIndex(&s, &n);
            break;
        case 0x29:                                  // label reference
            t = n.label->tuple;
            if (t == 0)
                t = TupMakeLabel(n.label);
            if (AsmList != 0) {
                t->u.h.iflags |= 2;
                if (AsmListTail == 0) {
                    AsmListTail = t;
                    AsmList->u.eh.aux = t;
                } else {
                    AsmListTail->u.h.next = t;
                    t->u.ins.prev = AsmListTail;
                    AsmListTail = t;
                }
                break;
            }
            push = t;
            break;
        case 0x2c: case 0x34:                       // convert
            if (s->tail->u.h.kind != TK_BRANCH && ((1 << TY_CLASS(n.ty)) & 0x1e) != 0
                && TY_CLASS(n.ty) != TYC_PTR && TY_CLASS(n.ty) != TYC_UPTR)
                RdrCheckLongAddrAux(s->tail, 0);
            RdrTopStackCvts(s, n.ty, n.ty2, n.op);
            break;
        case 0x30: case 0x5a:                       // extract (bit-field read)
        case 0xb9:
            if (n.op == 0xb9)
                RdrOpName(&s, &n, f);
            RdrExtract(s, n.ty, n.f08, n.f06, n.f28);
            if (n.op == 0x5a) {
                t = s->tail;
                if ((TKBIT(t) & TK_LEAF_MASK) == 0)
                    t = t->u.instr.dst;
                ((u8*)t)[0x14] |= 0x80;
            }
            if (TY_CLASS(n.ty) == TYC_BLOCK || TY_CLASS(n.ty) == TYC_BLOCK7)
                g_10d40c38 = n.f08;
            break;
        case 0x32:                                  // assign
            RdrAssign(&s, &n);
            if (isCmpPtr != 0 && s->tail->u.h.opcode == OPASSIGN && s->tail->u.instr.dst->u.h.kind == TK_SYM)
                ((u8*)s->tail->u.instr.dst->u.sym.u.sym)[7] |= 1;
            break;
        case 0x33:                                  // constant
            if ((n.ty & 0xf000) == 0x5000) {
                push = TupMakeFloatConst(0x5000, (u32*)&n.f10);
            } else {
                push = TupMakeIntConst(n.ty & 0xf000, ((i64)n.f14 << 32) | n.f10);
                if (n.ty2 & 0x1000)
                    push->u.h.iflags |= 0x80;
            }
            break;
        case 0x35: case 0x36:                       // op= with a bit-field
            v = RdrTupStackPop(&s);
            v = RdrRegenTupVal(s);
            RdrTupStackPush(&s, v);
            if ((s->flags & 4) != 0) {
                s->post->flags = s->flags;
                if (s->freeList != 0)
                    s->post->freeList = TupCopyList(s->freeList);
            }
            RdrTupStackPush(&s, v);
            RdrOpEq(&s, n.op, (NODE*)&n);
            RdrExtract(s, n.ty, n.f08, n.f06, n.f28);
            s->flags |= 0x20;
            break;
        case 0x37:
            {
                TUPLE* a = RdrTupStackPop(&s);
                TUPLE* b = RdrTupStackPop(&s);
                s->freeList = a;
                TupInsertListAfter(a, b);
                s->flags |= 4;
            }
            break;
        case 0x38: case 0x39:                       // conditional branch on a label
            {
                TUPLE* lab = n.label->tuple;
                u8 cc;
                TUPLE* d;
                TUPLE* br;
                if (lab == 0)
                    lab = TupMakeLabel(n.label);
                cc = RdrGetCondCode(&s);
                if (n.op == 0x39)
                    cc = TupCCInverse[cc];
                RdrNoQuestion = 1;
                d = RdrTopStackDst(s);
                ((u8*)d)[0x15] &= 0xf;
                RdrNoQuestion = 0;
                br = TupMakeBranch(OPBRANCH, cc, lab, d, d->u.sym.u.sym->def, TupInsertListAfter, s->tail);
                ((u8*)br)[0xb] ^= (((u8*)br)[0xb] ^ ((u8*)d)[0x14]) & 1;
                ((u8*)d)[0x14] &= ~1;
                if (n.op == 0x39)
                    ((u8*)br)[0xb] ^= 1;
                s->tail = br;
            }
            break;
        case 0x3a:                                  // goto
            {
                TUPLE* lab = n.label->tuple;
                if (lab == 0)
                    lab = TupMakeLabel(n.label);
                push = TupMakeBranch(OPGOTO, 0, lab, 0, 0, TupInsertAfter, s->tail);
            }
            break;
        case 0x3b:                                  // switch: the selector, then the case list as a sub-stream
            {
                TUPLE* sel = RdrTopStackDst(s);
                TUPLE* blk;
                TUPLE* firstOfBody;
                int savedLine, bodyLine;
                TUPLE* bodyEnd;
                TUPLE* selTmp = TupMakeTmpVar(sel->u.h.type);
                s->tail = TupMakeUnary(OPASSIGN, sel->u.h.type, selTmp, sel, TupInsertListAfter, s->tail);
                savedLine = LineOffset & 0xffff;
                blk = TupAlloc(TK_BLOCK);
                blk->u.h.opcode = OPBLOCK;
                blk->u.ins.line = 0;
                sub = 0;
                bodyEnd = RdrGetTuples(f, &sub, blk, scopeDepth, 0);
                firstOfBody = blk->u.h.next;
                TupFree(blk);
                bodyLine = LineOffset & 0xffff;
                LineOffset = savedLine & 0xffff;
                firstOfBody->u.ins.prev = 0;
                if (PogoFlag == 0)
                    s->tail = SwGenSwitch((CASENODE*)RdrCaseLabelChain, s->tail);
                else
                    s->tail = PogoSwMakeSwitch((struct casenode_st*)RdrCaseLabelChain, 0, s->tail);
                TupInsertListAfter(s->tail, firstOfBody);
                LineOffset = bodyLine & 0xffff;
                s->tail = bodyEnd;
                sw = 0;
                RdrCaseLabelChain = 0;
            }
            break;
        case 0x3c:                                  // switch: begin case list
            TupFree(RdrTupStackPop(&s));
            sw = (struct SWNODE*)getmem(7, 0x1c);
            RdrCaseLabelChain = sw;
            sw->label = (TUPLE*)n.label->tuple;
            break;
        case 0x3d:                                  // switch: a case
            {
                TUPLE* c = RdrTupStackPop(&s);
                struct SWNODE* nn = (struct SWNODE*)getmem(7, 0x1c);
                sw->next = nn;
                nn->f10 = c->u.icon.l.f0c;
                nn->f14 = c->u.icon.l.f0c;
                nn->label = (TUPLE*)n.label->tuple;
                sw = nn;
                TupFree(c);
            }
            break;
        case 0x3e: case 0xbd:
            goto do_function;
        case 0x40:                                  // function pragma: option flags of FUNC
            {
                int id = n.f10;
                if (id < 0x5fe) {
                    if (id == 0x5fd) {
                        f->flags2 |= 0x800000;
                        f->flags2 |= 0x400000;
                    } else if (id == 0xd8) {
                        f->flags |= 0x200;
                        if ((Module->flags44c & MODFLAG_GS) && f->lineInfo == 0)
                            MscMakeArrayPad(f);
                    } else if (id == 0xdb || id == 0x11e || id == 0x14c) {
                        f->flags |= 0x100;
                    }
                } else if ((id >= 0x5fe && id <= 0x602) || (id >= 0x604 && id <= 0x607)) {
                    f->flags2 |= 0x400000;
                } else if (id == 0x65b || id == 0x65c) {
                    f->flags2 |= 0x1000000;
                } else if (id == 0x6c2 || id == 0x6c3) {
                    f->flags2 |= 0x40;
                }
            }
            goto do_function;
        case 0x41:
            RdrReturn(f, &s, &n);
            break;
        case 0x42:
            RdrQuestionOp(&s, s->tail, &n);
            break;
        case 0x44:                                  // end of statement
            {
                TUPSTACK* u = s->next;
                if (kind < 1) {
                    s->next = u->next;
                    s = u;
                } else {
                    u = u->next;
                    s->next->next = u->next;
                    s = u;
                }
                RdrEndOfExpr(s);
                if (s->pre != 0)
                    RdrInsertPrelist(s);
                t = TupAlloc(TK_BLOCK);
                t->u.h.opcode = OPBLOCK;
                t->u.ins.line = 0;
                v = RdrTupStackGen(s, t);
                if (t->u.h.next == 0) {
                    s->tail = s->head;
                } else {
                    TupInsertListAfter(s->head, t->u.h.next);
                    s->tail = v;
                }
                TupFree(t);
                if (s->post != 0)
                    RdrAppendPostList(s);
                if (RdrTupStackPop(&s) != 0)
                    push = (TUPLE*)1;
            }
            break;
        case 0x46:
            RdrEntry(f, &s, &n, (enum RDRFUNCTYPE)kind);
            kind = 0;
            break;
        case 0x47:
            push = TupMakeExit(0);
            if (HasExitGoto == 0) {
                TupFree(ExitLabel);
                ExitLabel = 0;
            } else {
                ExitLabel->u.ins.prev = s->tail->u.ins.prev;
                s->tail->u.ins.prev = ExitLabel;
                ExitLabel->u.h.next = s->tail;
                ExitLabel->u.ins.prev->u.h.next = ExitLabel;
            }
            break;
        case 0x4b:
            RdrEndOfExpr(s);
            break;
        case 0x4c:
            stop = 1;
            break;
        case 0x4f:
            RdrPragma(f, &s, &n, &insTail);
            break;
        case 0x53:                                  // scope begin
            scopeDepth++;
            if (scopeDepth > 1) {
                ScopeMap = ScopeMap->next;
                push = TupMakePragma(OPBLKSTART);
                push->u.ins.x20.operand = (void*)ScopeMap->syms;
            }
            break;
        case 0x54:                                  // scope end
            if (scopeDepth > 1) {
                t = TupMakePragma(OPBLKEND);
                t->u.ins.line = LineOffset;
                t->u.ins.x20.operand = (void*)ScopeMap->syms;
                RdrTupStackPush(&s, t);
                ScopeMap = ScopeMap->prev;
            }
            if (n.f10 == 0 && n.f14 == 0)
                stop = 1;
            scopeDepth--;
            break;
        case 0x55:
            RdrArgument(s, &n);
            break;
        case 0x56:                                  // line information: file name
            g_10d0eefc = (short*)n.ssr->name;
            g_10d0ef00 = *(int*)((u8*)n.ssr + 0xc);
            {
                short* p = g_10d0eefc;
                while (*p++ != 0) {}
                if ((unsigned)(p - (g_10d0eefc + 1)) > 0x103) {
                    Nerrors++;
                    fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\Common\\vlines.c", 0x76);
                }
            }
            LineNumber = 0;
            LineOffset = 0;
            g_10d40c3c = 1;
            break;
        case 0x59:                                  // parenthesised value
            v = RdrTopStackDst(s);
            if (s->head->u.h.next == 0) {
                TupInsertListAfter(s->tail, v);
                s->tail = v;
            } else {
                if (TupHasVolatile(v)) {
                    s->tail = TupMakeTmpUnary(OPASSIGN, v->u.h.type, v, TupInsertListAfter, s->tail);
                    v = s->tail->u.instr.dst;
                }
                s->tail = TupMakeTmpUnary(OPPAREN, v->u.h.type, v, TupInsertListAfter, s->tail);
            }
            break;
        case 0x5c:
            RdrOpPushState(&s, &n);
            break;
        case 0x5d: case 0x5e:
            push = TupMakeExcept(0, 0);
            ((TUPLE*)push)->u.eh.aux = getmem(0, 0x18);
            *(int*)push->u.eh.aux = n.f10;
            ((int*)push->u.eh.aux)[2] = n.f24;
            break;
        case 0x60: case 0x62:
            push = TupAlloc(TK_EHINSTR);
            push->u.h.iflags |= 1;
            push->u.ins.line = LineOffset;
            push->u.h.opcode = (n.op != 0x60) * 2 + OPEHTRY;
            push->u.h.type = 0x1004;
            push->u.eh.aux = getmem(0, 0x18);
            break;
        case 0x61:
            push = TupMakeExcept(0, 0);
            push->u.eh.aux = getmem(0, 0x18);
            *(int*)push->u.eh.aux = n.f10;
            ((SSR**)push->u.eh.aux)[1] = n.ssr;
            ((int*)push->u.eh.aux)[2] = n.f24;
            break;
        case 0x68:
            RdrAddrBased = 1;
            RdrBinaryOp(&s, n.op);
            v = s->tail->u.instr.dst;
            v->u.sym.u.sym->u28.freeNext = (SYM*)((u32)v->u.sym.u.sym->u28.freeNext);   // [I] SYM+0x34 |= 1 below
            ((u32*)((u8*)v->u.sym.u.sym + 0x34))[0] |= 1;
            RdrAddrBased = 0;
            if (TY_SIZE(v->u.h.type) == 4) {
                v->u.sym.u.sym->def->u.h.type = 0x3004;
                TupChangeLeafType(v, 0x3004);
            } else {
                RdrAddCvts(&v, 0x3004, &s->tail);
            }
            break;
        case 0x77:                                  // pointer compare: [outline] builds a question expression
            // [not transcribed] pointer compare: builds a compare + question expression (cases 0x77 of 10bce2a0)
            break;
        case 0x8b:                                  // pointer subtract
            // [not transcribed] pointer subtract (case 0x8b of 10bce2a0): RdrTopStackMerge, RdrAddCvts x2, OPSUB tuple
            break;
        case 0x8d: case 0x8e: case 0x8f: case 0x90:
            if (n.op == 0x8d) {
                TupMakeExcept(0, 0);
                RdrPreHoistTuples(s, 0);
                v = RdrTopStackDst(s);
                RdrAddCvts(&v, 0x1004, &s->tail);
                TupAppendSrc(TupMakeExcept(0, 0), v);
                RdrAppendTuple(s, v);
            } else {
                push = TupMakeExcept(0, 0);
                if (n.op == 0x8e && (f->flags & FUNCF_B27) != 0)
                    push->u.eh.aux = getmem(0, 0x18);
            }
            break;
        case 0x99:
            kind = 1;
            break;
        case 0x9a:
            kind = 2;
            break;
        case 0x9b:
            {
                int bt = iltype(n.ty);
                if (n.ty2 & 0x1000)
                    bt = 0xc;
                push = TupMakeUserAddr(do_allotemp(n.f24, bt, (n.ty >> 12) != 6 && (n.ty >> 12) != 7 ? n.ty & 0xfff : n.f08,
                                                   f, n.f28, n.ty2 & 0x2000));
            }
            break;
        case 0x9d:
            RdrOpThunkX(&s, scopeDepth, f);
            break;
        case 0xa0:
            // [not transcribed] case 0xa0: folds `if (x) ... ` into OPASSUME/exit-goto form (RdrQuestionOp, RdrTopStackMerge)
            break;
        case 0xa2:
            push = TupAlloc(TK_ICONST);
            push->u.h.opcode = 0x278;
            push->u.h.type = 0x1004;
            *(int*)((u8*)push + 0x18) = n.f10;
            break;
        case 0xbb:
            kindSsr = n.ssr;
            kind = 4;
            break;
        case 0xbc:
            if (Wvm_flag == 0) {
                TupFree(RdrTupStackPop(&s));
                if ((s->flags & 0x80) == 0) {
                    TUPLE* d = RdrTopStackDst(s);
                    TUPLE* def = d->u.sym.u.sym->def;
                    TUPLE* a = TupMakeTmpUnary(OPARG, def->u.instr.src->u.h.type, def->u.instr.src, TupInsertListAfter, s->tail);
                    TUPLE* b2 = TupMakeTmpUnary(OPARG, def->u.instr.src->u.h.type, def->u.instr.src->u.h.next, TupInsertListAfter, a);
                    TUPLE* k = TupMakeTmpUnary(OPARG, 0x1004, TupMakeIntConst(0x1004, 0), TupInsertListAfter, b2);
                    s->tail = TupMakeTmpIntrinsic(0, k->u.h.type, a->u.instr.dst, b2->u.instr.dst, k->u.instr.dst, 0, 0x6fd, TupInsertListAfter, k);
                    TupRemove(def);
                }
            } else {
                RdrOverflowcheck(&s);
            }
            break;
        do_function:
            RdrFunction(&s, &n, scopeDepth, f, kind, kindSsr);
            kindSsr = 0;
            kind = 0;
            break;
        }
        if (push != 0)
            RdrTupStackPush(&s, push);

        isCmpPtr = (n.op == 0x2c && (TY_CLASS(n.ty) == TYC_PTR || TY_CLASS(n.ty) == TYC_UPTR));
        if (n.op == 0x4b || (Expdat_nodeattrib[n.op] & 0x1000) != 0 || !isCmpPtr) {
            if (stop) {
                *pstk = s;
                return insTail;
            }
            if (s != 0) {
                TUPSTACK* p;
                if (NewSyms != 0 && top != 0) {
                    t = TupAlloc(TK_PRAGMA);
                    t->u.ins.x20.operand = (void*)NewSyms;
                    t->u.h.opcode = OPBLKSTART + 0;          // 0x2fa
                    t->u.ins.line = 0;
                    ((u8*)t)[0x1c] = 1;
                    TupInsertAfter(insTail, t);
                    insTail = t;
                }
                for (p = s->pre; p != 0;) {
                    TUPSTACK* nx;
                    insTail = RdrTupStackGen(p, insTail);
                    nx = p->next;
                    RdrTupStackPopFree(p);
                    p = nx;
                }
                s->pre = 0;
                insTail = RdrTupStackGen(s, insTail);
                for (p = s->post; p != 0;) {
                    TUPSTACK* nx;
                    insTail = RdrTupStackGen(p, insTail);
                    nx = p->next;
                    RdrTupStackPopFree(p);
                    p = nx;
                }
                s->post = 0;
                {
                    TUPSTACK* done = s;
                    s = s->next;
                    RdrTupStackPopFree(done);
                }
                if (NewSyms != 0 && top != 0) {
                    t = TupAlloc(TK_PRAGMA);
                    t->u.ins.x20.operand = (void*)NewSyms;
                    t->u.h.opcode = OPBLKEND;
                    t->u.ins.line = 0;
                    ((u8*)t)[0x1c] = 1;
                    TupInsertAfter(insTail, t);
                    NewSyms = 0;
                    insTail = t;
                }
                if (EnC_build != 0) {
                    t = TupAlloc(TK_PRAGMA);
                    t->u.h.opcode = 0x303;
                    t->u.ins.line = 0;
                    TupInsertAfter(insTail, t);
                    insTail = t;
                }
            }
        } else if (stop) {
            *pstk = s;
            return insTail;
        }
    }
}

// 10bd0030 regs: stk eax, node edi
__declspec(noinline) void __fastcall RdrTupStackPush(TUPSTACK** pstk, TUPLE* v);
void __fastcall RdrOpName(TUPSTACK** stk, NODE* n, FUNC* f)
{
    SSR* s = n->ssr;
    TUPLE* leaf;
    int cls;

    if (s->cls == 4) {
        SSR_FUNC* fs = (SSR_FUNC*)s;
        if (FWvmMapSsrEntrys == 0 || (SSR_FIELD(s, 0x4c, SSR*) != 0
            && (s8)SSR_FIELD(SSR_FIELD(s, 0x4c, SSR*), 0x14, s8) >= 0
            && (s8)SSR_FIELD(SSR_FIELD(s, 0x4c, SSR*), 0x14, s8) <= 5)) {
            if (SSR_FIELD(s, 0x4c, SSR*) != 0
                && (s8)SSR_FIELD(SSR_FIELD(s, 0x4c, SSR*), 0x14, s8) >= 0
                && (s8)SSR_FIELD(SSR_FIELD(s, 0x4c, SSR*), 0x14, s8) <= 5)
                WvmUnsupportedCode |= 0x800;
            if (s->flags & 0x20000000)
                WvmUnsupportedCode |= 0x10000;
            if ((fs->attr & 0x4000) && (fs->flags50 & 0x20000))
                WvmUnsupportedCode |= 0x1000;
        } else {
            n->ssr = (SSR*)WvmMdMapSsrEntry(s, f);
        }
    }
    leaf = TupMakeUserAddr(n->ssr);
    if (n->op == 0x26 && ClrCallIL != 0 && (s8)Module->flags454 < 0 && (Module->flags454 & MODFLAG2_CLRPURE) == 0
        && Wvm_flag != 0 && n->ssr->cls == 4 && (f->entry->flags50 & 0x10000) != 0) {      // [I] test of (**stk)+0x50
        TUPLE* a = TupMakeTmpUnary(OPARG, 0x3004, leaf, 0, 0);
        TupMakeTmpIntrinsic(OPINTRINSIC, 0x3004, a->u.instr.dst, 0, 0, 0, 0x6f8, TupInsertListAfter, a);
        leaf = a;
    }
    RdrTupStackPush(stk, leaf);
    cls = n->ssr->cls;
    if ((cls == 1 || cls == 4) && (SSR_FIELD(n->ssr, 0x37, u32) & 0x400)
        && (cls == 1 || (Module->flags454 & 0x80) == 0))
        RdrExtract(*stk, TyPtrType, 0, 0, 0xff);
    if (Wvm_flag != 0 && n->ssr->cls == 1 && (n->ssr->flags & 8))
        RdrExtract(*stk, leaf->u.reg.sym->ty, 0, 0, 0xff);
    if (n->ssr->cls == 1 && (n->ssr->flags & 0x1000))
        RdrTLSAccess(*stk);
}

// 10bd01f0 regs: stk eax
void __fastcall RdrEmitPostList(TUPSTACK** pstk, NODE* n)
{
    TUPSTACK* s = *pstk;
    TUPLE* v;
    TY ty;
    unsigned op2;
    TY ty2;

    if (RTC_Uninit == 0 && (n->op == 0x38 || n->op == 0x39)) {
        RdrGetCondCode(&s);
        RdrNoQuestion = 1;
    }
    v = RdrTopStackDst(s);
    RdrNoQuestion = 0;
    if ((RTC_Uninit != 0 || n->op == 0x3b || n->op == 0x3e || n->op == 0xbd || n->op == 0x40 || n->op == 0x41)
        && (((TKBIT(v) & TK_SYMREF_MASK) == 0) || v->u.reg.sym->kind != SK_TMP || v->u.reg.sym->def != 0)) {
        ty = v->u.h.type;
        if (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) {
            SYM* sym;
            TUPLE* var;
            TUPLE* sz;
            unsigned op;
            TUPLE* st;
            newnametabwithname(0, (SSR**)CurFunc->symtab, 6, ty & 0xfff, 1, 0, 4, 0, 0);
            sym = SymMakeUserVar(0);
            op2 = SymExtractOpcode[sym->kind];
            ty2 = sym->ty;
            var = TupAlloc(TK_SYM);
            var->u.h.opcode = op2;
            var->u.h.type = ty2;
            var->u.reg.sym = sym;
            op = VolatileOpsConverted != 0 ? OPMBASSIGN : (TupHasVolatile(v) ? OPMBVOLATILEASSIGN : OPMBASSIGN);
            sz = TupMakeIntConst(0x1004, ty & 0xfff);
            st = TupMakeMbUnary(op, ty, var, v, sz, TupInsertListAfter, s->tail);
            s->tail = st;
            v = var;
        } else {
            SYM* sym = SymMakeTmpReg(ty);
            TUPLE* var = TupAlloc(TK_SYM);
            var->u.h.type = ty;
            var->u.h.opcode = OPLOCAL;
            var->u.reg.sym = sym;
            sym->fl7 |= 4;
            s->tail = TupMakeUnary(OPASSIGN, v->u.h.type, var, v, TupInsertListAfter, s->tail);
            v = var;
        }
    }
    if ((TKBIT(v) & TK_SYMREF_MASK) == 0 || v->u.reg.sym->kind != SK_TMP) {
        ty = v->u.h.type;
        if (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) {
            TUPLE* var;
            TUPLE* sz;
            TUPLE* st;
            if ((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && Wvm_flag == 0) {
                SYM* sym = SymMakeTmpReg(ty);
                var = TupAlloc(TK_REG);
                var->u.h.opcode = OPREG;
                var->u.h.type = ty;
                var->u.reg.reg = sym;
                var->u.reg.sym = sym;
            } else {
                SYM* sym;
                newnametabwithname(0, (SSR**)CurFunc->symtab, 6, ty & 0xfff, 1, 0, 4, 0, 0);
                sym = SymMakeUserVar(0);
                op2 = SymExtractOpcode[sym->kind];
                ty2 = sym->ty;
                var = TupAlloc(TK_SYM);
                var->u.h.opcode = op2;
                var->u.h.type = ty2;
                var->u.reg.sym = sym;
            }
            sz = TupMakeIntConst(0x1004, ty & 0xfff);
            st = TupMakeMbUnary(OPMBASSIGN, ty, var, v, sz, TupInsertListAfter, s->tail);
            v = st->u.instr.dst;
            if ((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && Wvm_flag == 0)
                v->u.reg.sym->def = st;
            s->tail = st;
        } else {
            s->tail = TupMakeTmpUnary(OPASSIGN, ty, v, TupInsertListAfter, s->tail);
            v = s->tail->u.instr.dst;
        }
    }
    RdrAppendPostList(s);
    TupInsertAfter(s->tail, v);
    s->tail = v;
}

// 10bd05b0 regs: stk eax. Pops the top expression and returns its leaf (the entry symbol).
TUPLE* __fastcall RdrGetEntrySymbol(TUPSTACK** pstk)
{
    TUPLE* t = RdrTupStackPop(pstk);

    if ((TKBIT(t) & TK_LEAF_MASK) == 0) {
        TUPLE* src = t->u.instr.src;
        TupUnlinkSrc(t, src);
        TupFree(t->u.h.next);
        TupFree(t);
        return src;
    }
    return t;
}

// 10bd0630
void __fastcall RdrEntry(FUNC* f, TUPSTACK** pstk, NODE* n, enum RDRFUNCTYPE type)
{
    TUPSTACK* s = *pstk;
    TUPLE* retParam;
    TUPLE* thisParam;
    TUPLE* entry;
    int count = 0;

    if (type == 0) {
        thisParam = RdrGetEntrySymbol(pstk);
        retParam = 0;
    } else {
        retParam = RdrTupStackPop(pstk);
        thisParam = RdrGetEntrySymbol(pstk);
    }
    entry = TupAlloc(TK_ENTRY);
    entry->u.h.opcode = OPENTRY;
    entry->u.ins.x20.operand = f;
    entry->u.ins.line = LineOffset;
    TupFree(thisParam);
    RdrTupStackPush(pstk, entry);

    // formal parameters: one IL node each until the end marker
    for (;;) {
        int got;
        if (RdrRawMode == 0) {
            unsigned char c = *(unsigned char*)PIlPtr->cur++;
            if (c == 0xff)
                fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\reader.c", 0xba9);
            if (c == 'M') {
                RdrRawMode = 1;
                break;
            }
            n->rest = 0;
            got = getattrib(c, f, n);
            if (got == 0 || n->op == 0x4c)
                break;
            entry = s->head->u.h.next;
            if (entry->u.ins.x24.formals == 0) {
                // TupAlloc(TK_SYM) inlined (orig 10bd0630 formal-param loop)
                SYM* sym = SymMakeUserVar(n->ssr);
                TUPLE* leaf;
                {   unsigned sz = 0x20;   // TupKindSize[TK_SYM]
                    TUPLE* t = TupSizeFreeList[sz];
                    if (t) { TupSizeFreeList[sz] = t->u.h.next; }
                    else if (sz + 4 > 0x40 || (t = TupSizeFreeList[sz + 4]) == 0) { t = getmem(0, sz); }
                    else { TupSizeFreeList[sz + 4] = t->u.h.next; }
                    memset(t, 0, sz);
                    t->u.h.kind = TK_SYM;
                    leaf = t;
                }
                leaf->u.h.type = sym->ty;
                leaf->u.h.opcode = SymExtractOpcode[sym->kind];
                leaf->u.reg.sym = sym;
                entry->u.ins.x24.formals = leaf;
            } else {
                // TupAlloc(TK_SYM) inlined (second copy, as in the original)
                SYM* sym = SymMakeUserVar(n->ssr);
                TUPLE* leaf;
                {   unsigned sz = 0x20;
                    TUPLE* t = TupSizeFreeList[sz];
                    if (t) { TupSizeFreeList[sz] = t->u.h.next; }
                    else if (sz + 4 > 0x40 || (t = TupSizeFreeList[sz + 4]) == 0) { t = getmem(0, sz); }
                    else { TupSizeFreeList[sz + 4] = t->u.h.next; }
                    memset(t, 0, sz);
                    t->u.h.kind = TK_SYM;
                    leaf = t;
                }
                leaf->u.h.type = sym->ty;
                leaf->u.h.opcode = SymExtractOpcode[sym->kind];
                leaf->u.reg.sym = sym;
                {
                    TUPLE* l = (TUPLE*)entry->u.ins.x24.formals;
                    TUPLE* last = leaf;
                    leaf->u.h.next = l;
                    l->u.ins.prev = leaf;
                    while (last->u.h.next != 0)
                        last = last->u.h.next;
                    last->u.h.next = l;
                    l->u.ins.prev = last;
                    entry->u.ins.x24.formals = leaf;
                }
            }
            ((u8*)entry->u.ins.x24.formals)[0x14] |= 0x10;
            continue;
        }
        break;
    }
    // hidden struct-return parameter
    {
        SSR_FUNC* fs = f->entry;
        SSR* e = (SSR*)fs;
        if (MscHasStructParam(SSR_FIELD(e, 0x3c, u32), e->flags & 0x1c, p2type(fs->attr & 0x1f, SSR_FIELD(e, 0x3c, u32)))) {
            SYM* rs = newnametabwithname(0, (SSR**)f->symtab, 3, TyPtrType & 0xfff, 3, 0, 4, 0x100, 0);
            ((u8*)rs)[0x5e] = 1;
            rs->ssr = 0;
            f->retSym = rs;
            rs->u28.freeNext = 0;
            *(u32*)((u8*)rs + 0x20) &= ~0x2000u;
        }
        // reorder the parameters of internal functions (8-byte aligned types first) for the interprocedural pass
        if ((fs->cg != 0 && (fs->cg->flags & 0x200000)) || PogoMasterFlag != 0) {
            SSR* e2 = e;
            if (PogoMasterFlag == 1 && (SSR_FIELD(e, 0xb0, u32) & 0x400))
                e2 = SSR_FIELD(e, 0xac, SSR*);
            if ((e2->flags & 0x2440) == 0) {
                TUPLE* p;
                TUPLE* prev = 0;
                TUPLE* nxt;
                TUPLE* list;
                int idx = 1;
                if (f->retSym != 0)
                    idx = 2;
                if (retParam != 0)
                    idx++;
                idx--;
                for (p = entry->u.ins.x24.formals; p != 0; p = p->u.h.next)
                    idx++;
                for (p = entry->u.ins.x24.formals; p != 0; p = nxt) {      // reverse the list
                    nxt = p->u.h.next;
                    p->u.h.next = prev;
                    prev = p;
                }
                list = prev;
                {
                    TUPLE* lastAligned = 0;
                    TUPLE* before = 0;          // the parameter in front of cur in the list being built
                    TUPLE* cur;
                    int to = 0;
                    int i = idx;
                    for (cur = list; cur != 0; cur = nxt, i--) {
                        TY ty = cur->u.h.type;
                        nxt = cur->u.h.next;
                        if ((ty == 0x5008 || ((TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) && TY_SIZE(ty) > 7
                             && (ty & 7) == 0))) {
                            if (cur == list) {
                                lastAligned = cur;
                                before = cur;
                                to = i;
                                continue;
                            }
                            // move it behind the aligned ones found so far, or to the front
                            before->u.h.next = nxt;
                            if (lastAligned != 0) {
                                to--;
                                cur->u.h.next = lastAligned->u.h.next;
                                lastAligned->u.h.next = cur;
                                if (PogoMasterFlag == 0)
                                    WpaShuffleParamNum(f, i, to);
                                if (lastAligned == before)
                                    before = cur;
                                lastAligned = cur;
                            } else {
                                cur->u.h.next = list;
                                lastAligned = cur;
                                list = cur;
                                if (PogoMasterFlag == 0)
                                    WpaShuffleParamNum(f, i, idx);
                                to = idx;
                            }
                        } else
                            before = cur;
                    }
                }
                prev = 0;
                for (p = list; p != 0; p = nxt) {                           // reverse back
                    nxt = p->u.h.next;
                    p->u.h.next = prev;
                    prev = p;
                }
                entry->u.ins.x24.formals = prev;
            }
        }
        if (retParam != 0) {
            TUPLE* ent2 = (*(TUPLE**)((u8*)s->next->head))->u.h.next;      // [I]
            TUPLE* fl = ent2->u.ins.x24.formals;
            if (fl != 0)
                TupInsertListAfter(retParam, fl);
            ent2->u.ins.x24.formals = retParam;
            retParam->u.leaf.lflags |= 0x10;
            retParam->u.reg.sym->fl5 |= 1;
        }
    }
    *pstk = s;
}

// 10bd0b00 regs: f eax (second pointer on the stack)
void __fastcall RdrReturn(FUNC* f, TUPSTACK** pstk, NODE* n)
{
    TUPSTACK* s = *pstk;
    TUPLE* v = RdrTopStackDst(s);
    SSR* e = (SSR*)f->entry;
    TY ty = n->ty;
    TUPLE* src2;
    TUPLE** where;
    TUPLE* before;

    if (v->u.h.kind == 1 && v->u.reg.sym->kind == SK_TMP && v->u.reg.sym->def != 0 && (TUPLE*)v->u.reg.sym->def != s->tail)
        before = v->u.reg.sym->def, where = &before;
    else
        where = &s->tail;
    RdrAddCvts(&v, ty, where);
    if (!MscHasStructParam(SSR_FIELD(e, 0x3c, u32), e->flags & 0x1c, p2type(SSR_FIELD(e, 0x37, u32) & 0x1f, SSR_FIELD(e, 0x3c, u32)))) {
        if (ty == 0x5008 && (TKBIT(v) & 6) && v->u.reg.sym->kind == SK_TMP) {
            if (CurFunc->pragstat & 0x80) {
                TUPLE* tv = TupMakeTmpVar(0x5008);
                SymPromoteTmpvarInSymtab(tv->u.reg.sym, (SSR**)CurFunc->symtab);
                s->tail = TupMakeUnary(OPASSIGN, 0x5008, 0, v, TupInsertListAfter, s->tail);
                v = s->tail->u.instr.dst;
            }
        }
        s->tail = TupMakeReturn(OPRET, ty, 0, v, TupInsertListAfter, s->tail);
    } else {
        SYM* rs;
        TUPLE* leaf;
        if (f->retSym == 0)
            ICE(0xd0a);
        f->retSym->ssr = (SSR*)((u32)f->retSym->ssr);       // (struct-return flag bits below)
        SSR_FIELD(f->retSym, 0x37, u32) = (SSR_FIELD(f->retSym, 0x37, u32) & 0xffffffe3) | 3;
        rs = SymMakeUserVar((SSR*)f->retSym);
        leaf = TupAlloc(TK_SYM);
        leaf->u.h.opcode = SymExtractOpcode[rs->kind];
        leaf->u.h.type = rs->ty;
        leaf->u.reg.sym = rs;
        if (n->f08 < 0x1000 || (Wvm_flag != 0 && s->tail != 0 && s->tail->u.h.kind == TK_CALL)) {
            TUPLE* m = TupMakeIndir(OPBASED, (TY)(n->f08 | 0x6000), 0, 0, 0, 0, 0, n->f28);
            TUPLE* sz = TupMakeIntConst(0x1004, n->f08);
            s->tail = TupMakeMbUnary(OPMBASSIGN, m->u.h.type, m, v, sz, TupInsertListAfter, s->tail);
        } else {
            RdrAppendTuple(s, v);
            RdrTupStackPush(pstk, leaf);
            s = *pstk;
            RdrMemcpy(pstk, n);
            RdrTopStackDst(*pstk);
            s = *pstk;
        }
        g_10d40c38 = n->f08;
        if (g_10d40c38 > 0xfff && Wvm_flag != 0)
            g_10d40c38 = 0;
        s->tail = TupMakeReturn(OPRET, 0x3004, 0, TupCopy(leaf), TupInsertListAfter, s->tail);
    }
    if (FromInlining == 0)
        DefaultInt = 0;
    *pstk = s;
}

// 10bd0dd0
__forceinline static TUPLE* RdrMakeRegForPushState(SYM* a, TY ty)
{
    TUPLE* t = TupSizeFreeList[0x20];
    if (t) {
        TupSizeFreeList[0x20] = t->u.h.next;
        memset(t, 0, 0x20);
    } else if ((t = TupSizeFreeList[0x24]) != 0) {
        TupSizeFreeList[0x24] = t->u.h.next;
        memset(t, 0, 0x20);
    } else {
        t = (TUPLE*)getmem(0, 0x20);
    }
    t->u.h.kind = TK_REG;
    t->u.h.opcode = OPREG;
    t->u.h.type = ty;
    t->u.reg.sym = a;
    t->u.reg.reg = a;
    return t;
}
void __fastcall RdrOpPushState(TUPSTACK** pstk, NODE* n)
{
    TUPSTACK* s = *pstk;
    TUPLE* ps = TupAlloc(TK_EHINSTR);
    TUPLE* blk;
    TUPSTACK* p;
    TUPLE* v;
    TUPLE* tmp;
    TUPLE* leaf;
    TUPLE* t;
    SYM* a;
    SYM* b;

    ps->u.h.iflags |= 1;
    ps->u.ins.line = LineOffset;
    ps->u.h.opcode = OPPUSHSTATE;
    ps->u.h.type = 0x1004;
    ps->u.eh.aux = getmem(0, 0x18);
    ((int*)ps->u.eh.aux)[2] = n->f24;
    blk = TupAlloc(TK_BLOCK);
    blk->u.h.opcode = OPBLOCK;
    blk->u.ins.line = 0;
    for (p = s->pre; p != 0; p = s->pre = p->next) {          // the state's pre-list becomes its aux stream
        RdrTupStackGen(p, blk);
        RdrTupStackPopFree(p);
    }
    RdrTupStackGen(s, blk);
    for (p = s->post; p != 0; p = p->next) {
        RdrTupStackGen(p, blk);
        RdrTupStackPopFree(p);
    }
    RdrTupStackPopFree(s);
    s = s->next;
    if (blk->u.h.next == 0) {
        *(TUPLE**)ps->u.eh.aux = 0;
        TupFree(blk);
    } else {
        *(TUPLE**)ps->u.eh.aux = blk;
    }
    if (*(TUPLE**)ps->u.eh.aux != 0)
        (*(TUPLE**)ps->u.eh.aux)->u.ins.prev = 0;
    v = RdrTopStackDst(s);
    if (v->u.leaf.lflags & 0x10)
        v = TupCopy(v);
    t = TupAppendSrc(ps, v);
    ps->u.instr.src = t;
    ps->u.h.type = t->u.h.type;
    if ((((u8*)ps->u.eh.aux)[8] & 7) == 2
        && ((t->u.h.iflags & 0x80) || (((TKBIT(t) & 6) && t->u.reg.sym->def != 0
              && ((t->u.reg.sym->def->u.h.iflags & 0x80) || (t->u.reg.sym->def->u.instr.src->u.h.iflags & 0x80)))
            || (t->u.h.kind == TK_ICONST && t->u.icon.value == 0))))
        ((u8*)ps->u.eh.aux)[0xc] |= 1;
    a = SymMakeTmpReg(ps->u.instr.src->u.h.type);
    leaf = RdrMakeRegForPushState(a, ps->u.instr.src->u.h.type);
    ps->u.instr.dst = leaf;
    b = leaf->u.reg.sym;
    for (tmp = (TUPLE*)(b->base); tmp != 0; tmp = (TUPLE*)((SYM*)tmp)->equivNext) {
        if ((SYM*)tmp == b || (((SYM*)tmp)->offset < b->size + b->offset && b->offset < ((SYM*)tmp)->size + ((SYM*)tmp)->offset))
            ((SYM*)tmp)->def = ps;
    }
    leaf->u.leaf.lflags |= 0x10;
    TupInsertAfter(s->tail, ps);
    s->tail = ps;
    if (v->u.h.kind == TK_INDIR) {
        RdrExtract(s, v->u.h.type, g_10d40c38, 0, 0xff);
        v->u.mem.base = 0;
        TupFree(v);
    }
    *pstk = s;
}

// 10bd1150: IL pragma node
void __fastcall RdrPragma(FUNC* f, TUPSTACK** pstk, NODE* n, TUPLE** pTail)
{
    TUPLE* saved = *pTail;
    TUPLE* t;
    unsigned op;

    switch (n->pragmaKind) {
    case 1: case 0x24:
        if (n->f10 != 0) {
            LineNumber = LinSetLinenum(n->f10);
            if ((u32)LineNumber < (u32)(f->baseLine + 0x10000))
                LineOffset = (u16)(LineNumber - f->baseLine);
            else
                LineOffset = 0xffff;
        }
        break;
    case 0xf:
        t = TupMakePragma(0x2fa);
        RdrTupStackPush(pstk, t);
        break;
    case 0x10:
        t = TupMakePragma(0x2fb);
        RdrTupStackPush(pstk, t);
        t->u.ins.line = LineOffset;
        break;
    case 0x11: case 0x12:
        break;
    case 0x16:
        t = (TUPLE*)InaExpandAsm(f, (unsigned char*)n->f10, (SYMTAB*)f->symtab);
        goto asmlist;
    case 0x18:
        t = TupMakePragma(0x2fe);
        t->u.ins.x20.operand = (void*)(u32)(u16)n->f10;
    asmlist:
        t->u.h.iflags |= 2;
        if (AsmListTail != 0) {
            AsmListTail->u.h.next = t;
            t->u.ins.prev = AsmListTail;
            AsmListTail = t;
        } else {
            AsmListTail = t;
            AsmList->u.eh.aux = t;
        }
        break;
    case 0x19:                                      // __asm begin
        if (*pTail != 0 && (*pTail)->u.h.opcode == OPASM) {
            TUPLE* a = *pTail;
            AsmList = a;
            *pTail = a->u.ins.prev;
            TupUnlink(a);
            AsmListTail = (TUPLE*)a->u.eh.aux;
            while (AsmListTail->u.h.next != 0)
                AsmListTail = AsmListTail->u.h.next;
        } else {
            AsmList = TupMakeTupList(OPASM, 0x1004);
        }
        f->flags |= FUNCF_ASM;
        break;
    case 0x1a:                                      // __asm end
        if (AsmListTail != 0) {
            RdrTupStackPush(pstk, AsmList);
        } else {
            TupFree(AsmList);
        }
        AsmList = 0;
        AsmListTail = 0;
        break;
    case 0x1f:
        f->pragstat = n->f10;
        if (FromInlining == 0) {
            MscProcessPragstat((TUPLE*)f);
            KeepLoopLabels = (Globopt_flag != 0 && FWvmSafe == 0);
        }
        break;
    case 0x20:
        t = TupMakePragma(0x2fc);
        t->u.ins.x20.operand = (void*)n->f10;
        RdrTupStackPush(pstk, t);
        break;
    case 0x23:
        f->warnState = n->f20;
        MscProcessWarnings((struct warning_struct*)n->f20);
        break;
    case 0x28:
        f->pragma28 = n->f10;
        break;
    case 0x29:
        RdrTupStackPush(pstk, TupMakePragma(0x309));
        break;
    case 0x2a:
        RdrTupStackPush(pstk, TupMakePragma(0x30a));
        break;
    case 0x2b: case 0x2c: case 0x2d: case 0x2e: case 0x2f: case 0x30: case 0x31:
        op = 0x30b + (n->pragmaKind - 0x2b);
        RdrTupStackPush(pstk, TupMakePragma(op));
        f->flags2 |= 0x400000;
        break;
    default:
        Nerrors++;
        fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\reader.c", 0xe92);
    }
    *pTail = saved;
}

// 10bd1540
void __fastcall RdrOpIndex(TUPSTACK** pstk, NODE* n)
{
    TUPSTACK* s = *pstk;
    TUPLE* idx = s->next->head->u.h.next;       // the index operand's leaf (second from top)
    TUPLE* a;
    TUPLE* b;

    if (idx->u.h.iflags & 0x80) {               // a safe-array style index: bounds check via intrinsic 0x6ee
        TUPLE* t1;
        TUPLE* t2;
        TUPLE* extra = 0;
        TUPLE* last;
        TY ty;
        RdrTopStackMerge(pstk, &a, &b, 0);
        ty = type_aryth(a->u.h.type, b->u.h.type);
        RdrAddCvts(&b, ty, &s->tail);
        if (a->u.h.type != 0x1004)
            RdrAddCvts(&a, 0x1004, &s->tail);
        t1 = TupMakeTmpUnary(OPARG, ty, b, TupInsertListAfter, s->tail);
        b = t1->u.instr.dst;
        t2 = TupMakeTmpUnary(OPARG, a->u.h.type, a, TupInsertListAfter, t1);
        a = t2->u.instr.dst;
        last = t2;
        if (n->ssr != 0) {
            SYM* sym = SymMakeUserVar(n->ssr);
            TUPLE* var = TupAlloc(TK_SYM);
            var->u.h.opcode = SymExtractOpcode[sym->kind];
            var->u.h.type = sym->ty;
            var->u.reg.sym = sym;
            last = TupMakeTmpUnary(OPARG, var->u.h.type, var, TupInsertListAfter, t2);
            extra = last->u.instr.dst;
        }
        s->tail = TupMakeTmpIntrinsic(OPINTRINSIC, 0, b, a, extra, 0, 0x6ee, TupInsertListAfter, last);
        *pstk = s;
        return;
    }
    RdrBinaryOp(pstk, OPADD);
}

// 10bd16b0: x.field. [partial transcription: the OPBASED (0x2a5 add) and intrinsic paths follow the decompilation,
// the bit-field / unextract tail is in RdrUnextract's callers]
void __fastcall RdrOpField(TUPSTACK** pstk, NODE* n)
{
    int mcls, mtok;
    MODULE* mmod;
    TUPSTACK* s = *pstk;
    TUPSTACK* base = s->next;
    TUPLE* off;
    TUPLE* a;
    TUPLE* b;
    TUPLE* leaf;
    u8 flag;

    s->next = base->next;
    base->next = s;
    off = base->tail;
    if ((TKBIT(off) & TK_LEAF_MASK) == 0)
        off = off->u.instr.dst;
    if (TY_CLASS(off->u.h.type) == TYC_BLOCK || TY_CLASS(off->u.h.type) == TYC_BLOCK7)
        off = RdrUnextract(base, &flag, &flag);
    {
        TUPSTACK* top = base->next;
        TUPLE* ov = top->tail;
        base->next = top->next;
        top->next = base;
        if (ov->u.h.opcode == OPICONST) {
            if (off->u.h.kind == TK_DATAADDR) {
                SYM* eq;
                RdrTopStackMerge(&top, &a, &b, 0);
                eq = SymMakeEquiv(a->u.sym.u.sym, 0x6000, 0, (int)b->u.sym.u.sym);
                TupFree(a);
                TupFree(b);
                leaf = TupAlloc(TK_DATAADDR);
                leaf->u.h.opcode = SymAddressOpcode[eq->kind];
                leaf->u.h.type = TyPtrType;
                leaf->u.reg.sym = eq;
                TupInsertAfter(top->tail, leaf);
                top->tail = leaf;
            } else {
                RdrBinaryOp(&top, OPADD);
            }
        } else {
            RdrTopStackMerge(&top, &a, &b, 0);
            a = TupMakeTmpUnary(OPARG, a->u.h.type, a, TupInsertListAfter, top->tail);
            b = TupMakeTmpUnary(OPARG, b->u.h.type, b, TupInsertListAfter, a);
            top->tail = TupMakeTmpIntrinsic(OPINTRINSIC, 0x3004, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x6ec, TupInsertListAfter, b);
        }
        s = top;
    }
    if (n->f06 & 0x4000) {                          // managed field: mark the memory reference
        TUPLE* t = s->tail;
        if (t->u.h.kind == TK_INTRINSIC && ItfManagedParseObjectField(t, &mcls, &mtok, &mmod)) {
            if (!IMetaIsSafeLayout((char*)mmod + 0x2dc, (unsigned long)mcls))
                t = t->u.instr.dst;
        } else if (t->u.h.iflags & 1) {
            TUPLE* d = t->u.instr.dst;
            ((u8*)d)[0x16] |= 1;
            goto done;
        }
        ((u8*)t)[0x16] |= 1;
    }
done:
    *pstk = s;
}

// 10bd1990 [I: the jump table maps the six compare opcodes 0x1f..0x24 to CC values 2,3,5,4,6,1]
void __fastcall RdrCompareOps(TUPSTACK** pstk, unsigned op)
{
    TUPSTACK* s = *pstk;
    TUPLE *a, *b, *t;
    TY ty;
    int bothPtr = 0;
    unsigned cc = 1;
    switch (op) {
    case 0x1f: cc = 2; break;
    case 0x20: cc = 3; break;
    case 0x21: cc = 5; break;
    case 0x22: cc = 4; break;
    case 0x23: cc = 6; break;
    case 0x24: cc = 1; break;
    default: __assume(0);
    }

    RdrTopStackMerge(&s, &a, &b, 0);
    ty = type_aryth(a->u.h.type, b->u.h.type);
    bothPtr = (TY_CLASS(a->u.h.type) == TYC_PTR || TY_CLASS(a->u.h.type) == TYC_UPTR)
              && (TY_CLASS(b->u.h.type) == TYC_PTR || TY_CLASS(b->u.h.type) == TYC_UPTR);
    if (TY_CLASS(ty) == TYC_PTR || TY_CLASS(ty) == TYC_UPTR || bothPtr)
        ty = (ty & 0xfff) | 0x2000;
    RdrAddCvts(&a, ty, &s->tail);
    RdrAddCvts(&b, ty, &s->tail);
    if (((a->u.h.type ^ b->u.h.type) & 0xfff) != 0)
        ICE(0x1040);
    t = TupMakeTmpCompare(OPCMP, ty, a, b, TupInsertListAfter, s->tail);
    RdrCheckBasedComp(a, b, bothPtr);
    s->tail = t;
    t->u.instr.dst->u.leaf.lflags2 = (t->u.instr.dst->u.leaf.lflags2 & 0xf) | (cc << 4);
    *pstk = s;
}

// 10bd1b10 [I: jump table indexed by op - 2]
void __fastcall RdrBinaryOps(TUPSTACK** pstk, enum p1opcodes_e op)
{
    switch (op) {
    case 11: RdrBinaryOp(pstk, OPAND); break;
    case 12: RdrBinaryOp(pstk, OPOR); break;
    case 13: RdrBinaryOp(pstk, OPXOR); break;
    case 4: RdrBinaryOp(pstk, OPMUL); break;
    case 5: RdrBinaryOp(pstk, OPDIV); break;
    case 6: RdrBinaryOp(pstk, OPREM); break;
    case 9: RdrBinaryOp(pstk, OPSHL); break;
    case 10: RdrBinaryOp(pstk, OPSHR); break;
    case 2: RdrBinaryOp(pstk, OPADD); break;
    case 3: RdrBinaryOp(pstk, OPSUB); break;
    default: __assume(0);
    }
}

// 10bd1c10
__declspec(noinline) void __fastcall RdrBinaryOp(TUPSTACK** pstk, unsigned opcode)
{
    TUPLE* a;
    TUPLE* b;
    TY ty;
    int bothPtr = 0;
    TUPSTACK* s;
    TUPLE* t;

    RdrTopStackMerge(pstk, &a, &b, 0);
    s = *pstk;
    if (opcode == OPSHR || opcode == OPSHL) {
        ty = a->u.h.type;
        if (Wvm_flag == 0) {
            TY bt = b->u.h.type;
            if (TY_SIZE(bt) <= 4) {
                if (TY_SIZE(ty) > 4)
                    RdrAddCvts(&b, (bt & 0xf000) != 0x2000 ? 0x1004 : 0x2004, &s->tail);
                else
                    RdrAddCvts(&b, ty, &s->tail);
            } else {
                RdrAddCvts(&b, (bt & 0xf000) != 0x2000 ? 0x1004 : 0x2004, &s->tail);
            }
        } else {
            TY bt = b->u.h.type;
            if (TY_SIZE(bt) > 4)
                RdrAddCvts(&b, (bt & 0xf000) != 0x2000 ? 0x1004 : 0x2004, &s->tail);
        }
        RdrAddCvts(&a, ty, &s->tail);
    } else {
        ty = type_aryth(a->u.h.type, b->u.h.type);
        bothPtr = (TY_CLASS(a->u.h.type) == TYC_PTR || TY_CLASS(a->u.h.type) == TYC_UPTR)
                  && (TY_CLASS(b->u.h.type) == TYC_PTR || TY_CLASS(b->u.h.type) == TYC_UPTR);
        if (opcode == OPCMP && (TY_CLASS(ty) == TYC_PTR || TY_CLASS(ty) == TYC_UPTR || bothPtr))
            ty = (ty & 0xfff) | 0x2000;
        RdrAddCvts(&a, ty, &s->tail);
        RdrAddCvts(&b, ty, &s->tail);
        if (((a->u.h.type ^ b->u.h.type) & 0xfff) != 0)
            ICE(0x1040);
    }
    if (a->u.h.kind == TK_ICONST) {                         // constant on the left: commute where legal
        switch (opcode) {
        case OPADD: case OPMUL: case OPAND: case OPOR: case OPXOR: case OPEQ: case OPNE:
            if (RdrAddrBased == 0) {
                t = a;
                a = b;
                b = t;
            }
        }
    }
    if (b->u.h.kind == TK_ICONST && RdrAddrBased == 0) {      // fold identities with a constant right operand
        int ident = 0;
        switch (opcode) {
        case OPADD:
            if ((TKBIT(a) & 6) && a->u.reg.sym->def != 0 && a->u.reg.sym->def->u.h.kind == TK_INTRINSIC
                && a->u.reg.sym->def->u.intrin.intrin == 0x6ec)
                a->u.reg.sym->def->u.intrin.intrin = 0x6ed;
            while ((TKBIT(a) & 6) && a->u.reg.sym->def != 0 && a->u.reg.sym->def->u.h.opcode == OPADD
                   && a->u.reg.sym->def->u.instr.src->u.h.kind == TK_ICONST) {
                TUPLE* d = a->u.reg.sym->def;
                if ((a->u.leaf.lflags & 0x10) == 0)
                    TupFree(a);
                a = TupCopy(d->u.instr.src);
                b->u.icon.value += d->u.instr.src->u.icon.value;
                b->u.icon.value = TupFixIval(b->u.icon.value, ty);
                if (a->u.h.type != ty)
                    a->u.h.type = ty;
                if (s->tail == d)
                    s->tail = d->u.ins.prev;
                TupUnlink(d);
                TupFree(d);
            }
            // fall through
        case OPSUB: case OPSHR: case OPSHL:
            ident = (b->u.icon.value == 0);
            break;
        case OPMUL: case OPDIV:
            ident = (b->u.icon.value == 1);
            break;
        case OPAND:
            ident = (b->u.icon.value == ((i64)-1 >> (64 - TY_SIZE(ty) * 8)) || 0);
            break;
        case OPOR:
            if (b->u.icon.value == 0)
                ident = 1;
            break;
        }
        if (ident) {
            if ((b->u.leaf.lflags & 0x10) == 0)
                TupFree(b);
            if (a->u.leaf.lflags & 0x10)
                a = TupCopy(a);
            RdrAppendTuple(s, a);
            s->flags |= 0x80;
            return;
        }
    }
    if (opcode != OPCMP) {
        s->tail = TupMakeTmpBinary(opcode, ty, a, b, TupInsertListAfter, s->tail);
        return;
    }
    t = TupMakeTmpCompare(OPCMP, ty, a, b, TupInsertListAfter, s->tail);
    RdrCheckBasedComp(a, b, 0);
    s->tail = t;
}

// 10bd21c0 regs: a esi, b edi
void __fastcall RdrCheckBasedComp(TUPLE* a, TUPLE* b, int skipTypes)
{
    if (a->u.h.kind == TK_ICONST)
        RdrCheckLongAddrAux(b, 0);
    if (b->u.h.kind == TK_ICONST)
        RdrCheckLongAddrAux(a, 0);
    if (skipTypes == 0) {
        if (((1 << TY_CLASS(a->u.h.type)) & 0x1e) != 0
            && TY_CLASS(a->u.h.type) != TYC_PTR && TY_CLASS(a->u.h.type) != TYC_UPTR)
            RdrCheckLongAddrAux(b, 0);
        if (((1 << TY_CLASS(b->u.h.type)) & 0x1e) != 0
            && TY_CLASS(b->u.h.type) != TYC_PTR && TY_CLASS(b->u.h.type) != TYC_UPTR)
            RdrCheckLongAddrAux(a, 0);
    }
}

// 10bd2250
void __fastcall RdrUnaryOp(TUPSTACK** pstk, unsigned opcode)
{
    TUPSTACK* s = *pstk;
    TUPLE* v = RdrTopStackDst(s);
    TY ty = type_aryth(0x1004, v->u.h.type);
    SYM* sym;
    TUPLE* r;

    RdrAddCvts(&v, ty, &s->tail);
    sym = SymMakeTmpReg(v->u.h.type);
    r = TupAlloc(TK_REG);
    r->u.reg.sym = sym;
    r->u.reg.reg = sym;
    r->u.h.opcode = OPREG;
    r->u.h.type = v->u.h.type;
    s->tail = TupMakeUnary(opcode, v->u.h.type, r, v, TupInsertListAfter, s->tail);
    r->u.reg.sym->def = s->tail;
}

// 10bd2300 [I: jump table indexed by op - 0xf]
void __fastcall RdrOpEqs(TUPSTACK** pstk, NODE* n)
{
    switch (n->op) {
    case 0x17: RdrOpEq(pstk, OPAND, n); break;
    case 0x12: RdrOpEq(pstk, OPDIV, n); break;
    case 0x15: RdrOpEq(pstk, OPSHL, n); break;
    case 0x10: RdrOpEq(pstk, OPSUB, n); break;
    case 0x11: RdrOpEq(pstk, OPMUL, n); break;
    case 0x19: RdrOpEq(pstk, OPOR, n); break;
    case 0xf: RdrOpEq(pstk, OPADD, n); break;
    case 0x13: RdrOpEq(pstk, OPREM, n); break;
    case 0x16: RdrOpEq(pstk, OPSHR, n); break;
    case 0x18: RdrOpEq(pstk, OPXOR, n); break;
    default: __assume(0);
    }
}

// 10bd2400: a op= b: evaluate the lvalue once, then assign (lhs op rhs) to it
void __fastcall RdrOpEq(TUPSTACK** pstk, unsigned opcode, NODE* n)
{
    TUPSTACK* s = *pstk;
    TUPSTACK* top = s->next;
    TUPLE* lhs;
    TUPLE* lhs2;
    TUPLE* rhs;

    *pstk = top;
    rhs = RdrRegenTupVal(top);
    RdrTupStackPush(pstk, rhs);
    if (top->flags & 4) {
        ((u8*)*pstk)[0x0c] = (u8)top->flags;
        if (top->freeList != 0)
            (*pstk)->freeList = TupCopyList(top->freeList);
    }
    top = *pstk;
    *pstk = top->next;
    RdrExtract(*pstk, n->ty, n->f08, n->f06, n->f28);
    if ((n->ty & 0xff00) == 0x8000)
        g_10d40c38 = n->f08;
    lhs = RdrTopStackDst(*pstk);
    *pstk = (*pstk)->next;
    lhs2 = RdrTopStackDst(*pstk);
    TupInsertAfter((*pstk)->next->tail, lhs);
    (*pstk)->next->tail = lhs;
    TupInsertAfter((*pstk)->tail, lhs2);
    (*pstk)->tail = lhs2;
    RdrBinaryOp(pstk, opcode);
    RdrAssign(pstk, n);
    (*pstk)->flags |= 0x40;
}

// 10bd2530
void __fastcall RdrBitAssign(TUPSTACK** pstk, NODE* n);
void __fastcall RdrAssign(TUPSTACK** pstk, NODE* n)
{
    TUPSTACK* s = *pstk;
    TUPLE* dst;
    TUPLE* a;
    TUPLE* b;
    TUPLE* sz;
    unsigned cls = TY_CLASS(n->ty);

    if ((cls == TYC_BLOCK || cls == TYC_BLOCK7) && (g_10d40c38 = n->f08, (unsigned)g_10d40c38 >= 0x1000)) {
        if (Wvm_flag == 0 || s->tail == 0 || s->tail->u.h.kind != TK_CALL) {
            RdrMemcpy(pstk, n);
            (*pstk)->flags &= ~0x40;
            return;
        }
        g_10d40c38 = 0;
    }
    dst = RdrTopStackDst(s);
    if (dst->u.h.kind == TK_INDIR && (cls == TYC_BLOCK || cls == TYC_BLOCK7)) {
        sz = TupAlloc(TK_ICONST);
        sz->u.h.opcode = OPICONST;
        sz->u.h.type = 0x1004;
        sz->u.icon.value = g_10d40c38;
        s->tail = TupMakeTmpMbUnary(OPMBASSIGN, dst->u.h.type, dst, sz, TupInsertListAfter, s->tail);
    } else {
        if (dst->u.leaf.lflags & 0x10)
            dst = TupCopy(dst);
        if ((dst->u.h.kind == TK_SYM || dst->u.h.kind == TK_INDIR) && (n->f06 & 0x1000))
            dst->u.h.iflags |= 0x80;
        RdrAppendTuple(s, dst);
    }
    {
        TUPSTACK* top = *pstk;
        TUPSTACK* nxt = top->next;
        *pstk = nxt;
        top->next = nxt->next;
        nxt->next = top;
    }
    if ((*pstk)->flags & 4) {
        RdrBitAssign(pstk, n);
        (*pstk)->flags &= ~0x40;
        return;
    }
    RdrExtract(*pstk, n->ty, n->f08, n->f06, n->f28);
    RdrTopStackMerge(pstk, &a, &b, 0);
    if (cls != TYC_BLOCK && cls != TYC_BLOCK7) {
        SSR* ssr;
        if (a->u.h.kind == TK_SYM && (ssr = a->u.sym.u.sym->ssr) != 0
            && ssr->size < (a->u.h.type & 0xfff))
            warning(1, 0x2e3, und_namew(ssr, 0));
        RdrAddCvts(&a, n->ty, &s->tail);
        s->tail = TupMakeUnary(OPASSIGN, a->u.h.type, a, b, TupInsertListAfter, s->tail);
        if ((1 << b->u.h.kind) & 0x380) {
            b = TupCopy(b);
            RdrAppendTuple(s, b);
        }
    } else {
        sz = TupAlloc(TK_ICONST);
        sz->u.h.opcode = OPICONST;
        sz->u.h.type = 0x1004;
        sz->u.icon.value = g_10d40c38;
        s->tail = TupMakeMbUnary(0x29e, a->u.h.type, a, b, sz, TupInsertListAfter, s->tail);
        if (CgiIntrinProducesFlow(0xac)) {
            RdrHoistMbAssign(pstk);
            (*pstk)->flags &= ~0x40;
            return;
        }
    }
    (*pstk)->flags &= ~0x40;
}

// 10bd2850 regs: t esi, store edx
TUPLE* __fastcall RdrFixVolatileStore(TUPLE* t, TUPLE* store)
{
    if (t->u.h.kind == TK_INDIR) {
        if (TupQuerySideEffectHelper(t->u.mem.base, 1)) {
            TY bty = t->u.mem.base->u.h.type;
            SYM* s = SymMakeTmpVar(bty);
            TUPLE* var = TupAlloc(TK_SYM);
            TUPLE* ind;
            var->u.reg.sym = s;
            var->u.h.opcode = OPLOCAL;
            var->u.h.type = bty;
            TupMakeUnary(OPASSIGN, bty, var, t->u.mem.base, TupInsertBefore, store);
            ind = TupMakeIndir(t->u.h.opcode, t->u.h.type, 0, 0, var, 0, t->u.mem.pas, t->u.mem.align);
            TupReplaceDst(store, t, ind);
            return ind;
        }
    }
    return t;
}

// 10bd28f0 regs: t edi, f eax
int __fastcall RdrProcessPushState(TUPLE* t, int* pFlag, FUNC* f)
{
    if (pFlag != 0)
        *pFlag = 0;
    if ((t->u.h.iflags & 1) && t->u.h.opcode == OPPUSHSTATE) {
        u8* aux = (u8*)t->u.eh.aux;
        if (aux[0xc] & 1) {
            if ((aux[8] & 0x10) != 0) {
                if (pFlag != 0) {
                    aux[0xc] &= ~1;
                    *pFlag = 1;
                    return 1;
                }
            } else if ((f->flags & FUNCF_EHS)
                       && ((((f->entry->flags & 0x800) != 0) && (f->flags & FUNCF_EH20) == 0)
                           || (Function != 0 && (Function->entry->flags & 0x800) && (Function->flags & FUNCF_EH20) == 0))) {
                if (pFlag != 0)
                    *pFlag = 1;
                aux[8] |= 0x10;
            }
            aux[0xc] &= ~1;
            return 1;
        }
    }
    return 0;
}

// 10bd2990
__declspec(noinline) void __fastcall RdrHoistTupStack(TUPSTACK* s);
__declspec(noinline) void __fastcall RdrHoistMbAssign(TUPSTACK** pstk)
{
    TUPSTACK* s = *pstk;
    TUPLE* asg = s->tail;
    TUPLE* v;
    TUPLE* first;
    TUPLE* last;
    TUPLE* src;

    RdrHoistTupStack(s);
    src = asg->u.instr.dst;
    if (src->u.h.kind == TK_INDIR)
        src = src->u.mem.base;
    if (!((TKBIT(src) & TK_SYMREF_MASK) && src->u.reg.sym->def != 0)) {
        v = RdrFixVolatileStore(src, asg);
        if (v->u.leaf.lflags & 0x10)
            v = TupCopy(v);
    } else {
        v = SduReplicateDeftree(asg->u.instr.dst, asg, &first, &last);
        if ((v->u.h.kind == TK_INDIR ? v->u.mem.base : v)->u.reg.sym->kind == SK_TMP
            && (v->u.h.kind == TK_INDIR ? v->u.mem.base : v)->u.reg.sym->def == 0) {
            TupInsertListAfter(asg->u.ins.prev, first);
            goto append;
        }
        {
            TUPLE* a = s->tail;
            TUPLE* old = a->u.h.next;
            a->u.h.next = first;
            first->u.ins.prev = a;
            if (old != 0) {
                TUPLE* p;
                for (p = first->u.h.next; p->u.h.next != 0; p = p->u.h.next) {}
                p->u.h.next = old;
                old->u.ins.prev = p;
            }
        }
        s->tail = last;
    }
append:
    {
        TUPLE* a = s->tail;
        TUPLE* old = a->u.h.next;
        a->u.h.next = v;
        v->u.ins.prev = a;
        if (old != 0) {
            TUPLE* p;
            for (p = v->u.h.next; p->u.h.next != 0; p = p->u.h.next) {}
            p->u.h.next = old;
            old->u.ins.prev = p;
        }
    }
    s->tail = v;
    s->flags |= 0x20;
}

// not original: ghidra's inlined idioms of the expression-stack code
#define RB(t, off) (*(u8*)((u8*)(t) + (off)))
#define RW(t, off) (*(u16*)((u8*)(t) + (off)))
#define RD(t, off) (*(int*)((u8*)(t) + (off)))
#define SYMOF(l)   ((l)->u.reg.sym)
#define IS_SYMLEAF(l) ((TKBIT(l) & TK_SYMREF_MASK) != 0)
// the top two expressions of the stack swap places
static void RdrSwapTop2Inl(TUPSTACK** pstk)
{
    TUPSTACK* a = *pstk;
    TUPSTACK* b = a->next;
    *pstk = b;
    a->next = b->next;
    (*pstk)->next = a;
}

// 10bd2ab0: pops the top value's destination as a memory reference of type ty (a load through the value)
TUPLE* __fastcall RdrExtract(TUPSTACK* s, TY ty, u32 size, TY flags, u8 align)
{
    int vol = flags & 0x800;
    int fl1000 = (flags & 0x1000) == 0x1000;
    TUPLE* v;

    if (s->flags & 4) {
        s->flags &= ~4;
        RdrExtract(s, ty, 0, flags, align);
        return RdrBitAccess(s, ty);
    }
    v = RdrTopStackDst(s);
    RdrAddCvts(&v, 0x3004, &s->tail);
    if (v->u.leaf.lflags & 0x10)
        v = TupCopy(v);
    switch (v->u.h.kind) {
    case TK_INDIR:                               // load the pointer first
        s->tail = TupMakeTmpUnary(OPASSIGN, v->u.h.type, v, TupInsertListAfter, s->tail);
        v = s->tail->u.instr.dst;
        // fall through
    case 1: {
        int doneSym = 0;
        if ((1 << v->u.h.kind) & 6) {
            TUPLE* d = SYMOF(v)->def;
            TUPLE* src;
            if (d != 0 && d->u.h.opcode == OPADD && (src = d->u.instr.src, src->u.h.kind == TK_DATAADDR)
                && src->u.h.next->u.h.kind == TK_ICONST && (int)src->u.h.next->u.icon.value >= 0
                && (src->u.sym.u.sym->fl6 & 0x40) == 0) {
                SYM* eq;
                TupFree(v);
                eq = SymMakeEquiv(src->u.sym.u.sym, ty, size, (int)src->u.h.next->u.icon.value);
                v = TupMakeSym(SymExtractOpcode[eq->kind], ty, eq);
                if (s->tail == d)
                    s->tail = d->u.ins.prev;
                TupUnlink(d);
                TupFree(d);
                doneSym = 1;
            }
        }
        if (doneSym)
            break;
    }
        // fall through
    case 2:
        v = TupMakeIndir(OPBASED, ty, 0, 0, v, 0, 0, align);
        break;
    case 3:
        if (Wvm_flag == 0 || ty == v->u.sym.u.sym->ty || (v->u.sym.u.sym->fl6 & 0x40) == 0) {
            v->u.h.kind = (v->u.h.kind != 3) * 4 + 2;
            v->u.h.type = ty;
            if (v->u.h.kind == 2) {
                SYM* base = v->u.sym.u.sym->base;
                v->u.sym.u.sym = SymMakeEquiv(base, ty, size, v->u.sym.u.sym->offset - base->offset);
            }
        } else {
            TUPLE* t = TupMakeTmpUnary(OPASSIGN, v->u.h.type, v, TupInsertListAfter, s->tail);
            v = TupMakeIndir(OPBASED, ty, 0, 0, t->u.instr.dst, 0, 0, align);
            s->tail = t;
        }
        break;
    case 4: {
        TUPLE* t = TupMakeTmpUnary(OPASSIGN, v->u.h.type, v, TupInsertListAfter, s->tail);
        v = TupMakeIndir(OPBASED, ty, 0, 0, t->u.instr.dst, 0, 0, align);
        s->tail = t;
        break;
    }
    case TK_ICONST: {
        TUPLE* t = TupMakeTmpUnary(OPASSIGN, v->u.h.type, v, TupInsertListAfter, s->tail);
        if (align == 0xff) {                     // unknown: the address's own alignment, at most 4
            unsigned n = (unsigned)v->u.icon.value | 4;
            unsigned b = (~(n - 1) >> 1) & (n >> 1);
            int k = 0;
            while (b != 0) {
                k++;
                b >>= 1;
            }
            align = (u8)(k + 1);
        }
        v = TupMakeIndir(OPBASED, ty, 0, 0, t->u.instr.dst, 0, 0, align);
        s->tail = t;
        break;
    }
    default: __assume(0);
    }
    RdrAppendTuple(s, v);
    if (vol)
        v->u.leaf.lflags |= 0x40;
    if (fl1000)
        v->u.h.iflags |= 0x80;
    return v;
}

// 10bd2da0: the inverse: a memory reference on top of the stack becomes the address it names
TUPLE* __fastcall RdrUnextract(TUPSTACK* s, u8* pAlign, u8* pAlign2)
{
    TUPLE* v = RdrTopStackDst(s);
    TUPLE* r;

    for (;;) {
        if ((u8)v->u.h.kind <= 0)
            ICE(0x133b);
        if (v->u.h.kind > 2) {
            if (v->u.h.kind != TK_INDIR)
                ICE(0x133b);
            if (v->u.mem.base == 0) {
                r = TupMakeIntConst(TyPtrType, (int)v->u.mem.disp);
                *pAlign = v->u.mem.align;
                TupFree(v);
                *pAlign2 = *pAlign;
            } else {
                r = TupCopy(v->u.mem.base);
                *pAlign = v->u.mem.align;
                if ((v->u.leaf.lflags & 0x10) == 0)
                    TupFree(v);
                r->u.leaf.lflags &= ~0x20;
                *pAlign2 = *pAlign;
            }
            break;
        } else {
            TUPLE* def;
            if (v->u.h.kind != 1 || v->u.reg.sym->kind != SK_TMP || (def = v->u.reg.sym->def) == 0) {
                if (v->u.h.kind != 1 && v->u.reg.sym->kind == SK_TMP && v->u.reg.sym->def == 0)
                    SymPromoteTmpvarInSymtab(v->u.reg.sym, (SSR**)CurFunc->symtab);
                goto fc6;
            }
            if (TY_CLASS(v->u.h.type) == TYC_BLOCK || TY_CLASS(v->u.h.type) == TYC_BLOCK7) {
                TUPLE* tmp;
                newnametabwithname(0, (SSR**)CurFunc->symtab, 6, g_10d40c38, 1, 0, 4, 0, 0);
                tmp = TupMakeUserVar(0);
                s->tail = TupMakeMbUnary(OPMBASSIGN, v->u.h.type & 0xfff, tmp, v,
                                         TupMakeIntConst(v->u.h.type & 0xfff, v->u.h.type & 0xfff), TupInsertListAfter, s->tail);
                v = tmp;
            fc6:
                r = v;
                if (v->u.leaf.lflags & 0x10)
                    r = TupCopy(v);
                r->u.h.kind = (r->u.h.kind != 2) * 2 + 3;
                *pAlign = r->u.reg.sym->alignCode;
                if (r->u.reg.sym->ssr == 0)
                    *pAlign2 = *pAlign;
                else
                    *pAlign2 = (RB(r->u.reg.sym->ssr, 0x3b) & 0xf) + 1;
                r->u.h.type = TyPtrType;
                break;
            }
            if (def->u.h.opcode != OPASSIGN && def->u.h.opcode != OPCONVERT && def->u.h.opcode != OPVOLATILEASSIGN)
                ICE(0x1309);
            if (v->u.h.type != def->u.instr.dst->u.h.type)
                ICE(0x130a);
            TupFree(v);
            r = TupCopy(def->u.instr.src);
            s->tail = def->u.ins.prev;
            TupUnlink(def);
            TupFree(def);
            RdrAppendTuple(s, r);
            v = RdrTopStackDst(s);
            continue;
        }
    }
    RdrAppendTuple(s, r);
    return r;
}

// 10bd3050: one OPCALL / OPINTRINSIC node. [first draft: written from the disassembly (Ghidra lost the jump table);
// the setjmp / OPTHROW-like special cases and the aggregate-return paths are condensed]
// kind (jump table 10bd4814): 0 callee is on the stack (direct), 1 / 4 callee is an expression (indirect, 4 = by symbol), 2 callee leaf
void __fastcall RdrFunction(TUPSTACK** pstk, NODE* n, int depth, FUNC* f, int kind, SSR* ssr)
{
    TUPSTACK* s = *pstk;
    TY retTy = n->ty;
    int vol = (n->flags6 & 0x1000) == 0x1000;
    TUPLE* popState = 0;
    TUPLE* callee = 0;
    TUPLE* call = 0;
    TUPSTACK* args = 0;
    TUPLE* retDst = 0;
    u32 intrin = 0;
    u32 retSize;
    int hoist = 0, noRet = 0, hasMb = 0, flag34 = 0;
    u8 al1 = 0, al2 = 0;
    TUPLE* top;

    if (s->pre != 0 && (s->pre->tail->u.h.iflags & 1) && s->pre->tail->u.h.opcode == OPPOPSTATE
        && s->pre->head->u.h.next == s->pre->tail)
        popState = RdrTupStackPop(&s->pre);

    switch (kind) {
    case 0:                                         // 10bd30da
        if ((RTC_Uninit != 0 && n->op == 0x55) || (Expdat_nodeattrib[n->op] & 0x8000)) {
            if (s->post != 0)
                RdrEmitPostList(&s, n);
        }
        callee = RdrTopStackDst(s);
        break;
    case 1:                                         // 10bd3115: callee is a value; make it a plain operand
    case 4: {
        TY cty;
        u8 dummy[2];
        top = RdrTopStackDst(s);
        cty = top->u.h.type;
        RdrAppendTuple(s, top);
        if (NoExtraOPextractOnOPmfunc == 0)
            RdrUnextract(s, &al1, &dummy[0]);
        if (s->post != 0)
            RdrEmitPostList(&s, n);
        {
            TUPLE* a;
            TUPLE* b;
            RdrTopStackMerge(&s, &a, &b, 0);
            RdrAddCvts(&a, cty, &s->tail);
            callee = TupMakeTmpUnary(OPARG, a->u.h.type, a, TupInsertListAfter, s->tail);
            retDst = callee->u.instr.dst;
            retDst->u.h.iflags = (retDst->u.h.iflags & 0x80) | (s->tail->u.h.iflags & 0x7f);   // [I] bit copy
            callee = retDst;
            s->tail = callee->u.sym.u.sym->def;
        }
        break;
    }
    case 2: {                                       // 10bd31ec: callee is an address expression; load it
        TUPLE* a;
        TUPLE* b;
        TUPLE* p;
        TY t1, t2;
        u8 al3;
        p = RdrTopStackDst(s);
        t1 = p->u.h.type;
        RdrAppendTuple(s, p);
        RdrUnextract(s, &al1, &al2);
        p = RdrTopStackDst(s);
        t2 = RdrGetUnextractType(p);
        RdrAppendTuple(s, p);
        RdrUnextract(s, &al3, &al2);
        p = RdrTopStackDst(s);
        t1 = p->u.h.type;
        RdrAppendTuple(s, p);
        if (s->post != 0)
            RdrEmitPostList(&s, n);
        a = RdrRegenTupVal(s);
        RdrTupStackPush(&s, a);
        RdrTopStackMerge(&s, &a, &b, 0);
        RdrAddCvts(&a, t1, &s->tail);
        RdrAppendTuple(s, a);
        RdrExtract(s, t2, 0, 0, al3);
        RdrBinaryOp(&s, OPADD);
        RdrExtract(s, t1, 0, 0, al1);
        callee = RdrTopStackDst(s);
        callee->u.leaf.lflags |= 0x80;
        callee = TupMakeTmpUnary(OPARG, callee->u.h.type, callee, TupInsertListAfter, s->tail);
        s->tail = callee;
        callee = callee->u.instr.dst;
        break;
    }
    default:
        __assume(0);
    }

    // 10bd331d: common part
    intrin = n->op == 0x40 ? (u16)callee->u.icon.value : 0;
    if (TY_CLASS(n->ty) == TYC_BLOCK || TY_CLASS(n->ty) == TYC_BLOCK7)
        retSize = g_10d40c38 = n->f08;
    else
        retSize = n->ty & 0xfff;

    if (n->op == 0x40) {                            // an intrinsic call
        TY rt;
        if (intrin >= 0x6d7)
            ICE(0x25a);
        TupFree(callee);
        if (retTy == 0x8000) {
            TUPLE* at = s->tail;
            call = TupAlloc(TK_INTRINSIC);
            call->u.h.iflags |= 1;
            call->u.h.opcode = OPINTRINSIC;
            call->u.h.type = 0x8000;
            call->u.intrin.intrin = (u16)intrin;
            TupAppendSrcInstrMemRefRegs(call);
            TupInsertListAfter(at, call);
            call->u.ins.line = LineOffset;
            s->tail = call;
            retTy = 0;
            noRet = 1;
            goto build_args;
        }
        rt = MscGetIntrinReturnType((u16)intrin);
        if (rt == 0)
            rt = retTy;
        call = TupMakeTmpIntrinsic(0, rt, 0, 0, 0, 0, (u16)intrin, TupInsertListAfter, s->tail);
        s->tail = call;
        if (CgiIntrinProducesFlow((u16)intrin)) {
            if (intrin == 0xde || intrin == 0xdf) {         // alloca-like: the result is a named block-address variable
                if ((rt & 0xfff) == 0)
                    newnametabwithname(0, (SSR**)CurFunc->symtab, 6, n->f08, 1, 0, 4, 0, 0);
                else
                    newnametabwithname(0, (SSR**)CurFunc->symtab, 6, rt & 0xfff, 1, 0, 4, 0, 0);
                retDst = TupMakeUserVar(0);
            } else {
                retDst = TupMakeTmpVar(rt);
                retDst->u.reg.sym->fl7 |= 6;
                if (vol) {
                    retDst->u.h.iflags |= 0x80;
                    retDst->u.reg.sym->fl6 |= 0x40;
                }
            }
            TupReplaceDst(call, call->u.instr.dst, retDst);
        }
        goto build_args;
    }

    // a real call
    if (callee->u.h.kind == TK_CODEADDR) {
        SSR* callSsr = callee->u.sym.u.ssr;
        if (((Module->flags44c & 0x20000) != 0 || FromInlining != 0) && (CurFunc->flags & 4) == 0 && callSsr->name != 0
            && memcmp(callSsr->name, "_setjmp\0\0\0\0", 11) == 0)      // [I] 11 bytes at 0x10cfbe10
            CurFunc->flags |= 4;
        if (SSR_FIELD(callSsr, 0x20, u32) & 0x400)
            WvmUnsupportedCode |= 0x4000;
        if (SSR_FIELD(callSsr, 0x20, u32) & 0x200000) {
            if (n->f24 & 3) {
                n->f24 &= ~3;
                flag34 = 0;
            } else {
                switch ((signed char)RB(RD(CurFunc, 0x4c), 0x14)) {
                case 0:
                case 2: {
                    TUPLE* at = s->tail;
                    TUPLE* tv = TupMakeTmpVar(retTy);
                    call = TupMakeIntrinsic(OPINTRINSIC, callee->u.h.type, 0, callee, 0, 0, 0, 0x6f7, TupInsertListAfter, at);
                    tv->u.reg.sym->def = call;
                    s->tail = call;
                    callee = call->u.instr.dst;
                    flag34 = 1;
                    break;
                }
                default:
                    flag34 = 0;
                    break;
                }
            }
        }
    }
    if (retTy == 0x8000) {
        call = TupMakeCall(OPCALL, 0x8000, 0, callee, n->f28, TupInsertListAfter, s->tail);
        s->tail = call;
        retTy = 0;
        noRet = 1;
    } else {
        TY rt = retTy;
        if (TY_CLASS(rt) == TYC_BLOCK || TY_CLASS(rt) == TYC_BLOCK7) {
            if (g_10d40c38 == 0 || g_10d40c38 > 8 || (g_10d40c38 & (g_10d40c38 - 1)) != 0)
                if (Wvm_flag == 0)
                    rt = 0x3004;              // struct returned through a hidden pointer
        }
        if (hoist == 0 && Wvm_flag != 0 && TY_CLASS(rt) == TYC_BLOCK && 0) {}
        {
            // call through a tmp result
            retDst = 0;
            if (Wvm_flag != 0 && (TY_CLASS(rt) == TYC_BLOCK || TY_CLASS(rt) == TYC_BLOCK7) && TY_CLASS(rt) != TYC_BLOCK7) {
                SYM* sm = SymMakeTmpReg(rt);
                retDst = TupAlloc(TK_SYM);
                retDst->u.h.opcode = OPLOCAL;
                retDst->u.h.type = rt;
                retDst->u.sym.u.sym = sm;
                if (sm->size == 0 && g_10d40c38 != 0)
                    sm->size = g_10d40c38;
                sm->fl7 |= 6;
                if (vol) {
                    retDst->u.h.iflags |= 0x80;
                    sm->fl6 |= 0x40;
                }
                call = TupMakeCall(OPCALL, rt, retDst, callee, n->f28, TupInsertListAfter, s->tail);
                s->tail = call;
            } else {
                call = TupMakeTmpCall(OPCALL, rt, callee, n->f28, TupInsertListAfter, s->tail);
                s->tail = call;
                retDst = call->u.instr.dst;
            }
        }
    }
    {
        SSR* fn = (SSR*)f;    // *(f) is the function's SSR record
        if (SSR_FIELD(*(SSR**)f, 0x37, u32) & 0x100000) {
            if (!RdrIsFiberSafeCall(call))
                SSR_FIELD(*(SSR**)f, 0x37, u32) &= 0xffefffff;
        }
        (void)fn;
        call->u.call.callflags = (call->u.call.callflags & ~4) | ((flag34 << 2) & 4);
    }

build_args:
    if (retDst != 0 && noRet == 0 && 0)
        TupAppendSrc(call, retDst);
    {
        TUPLE* endMark = TupAlloc(TK_PRAGMA);
        TUPLE* argTuples = 0;
        TUPLE* argList;
        endMark->u.h.opcode = 0x2f3;           // OPEXITSAVE-like arg-list marker [I]
        endMark->u.ins.line = 0;
        RdrGetTuples(f, (TUPSTACK**)&argTuples, endMark, depth, 0);
        if (g_10d0d3c8 != 0 && Wvm_flag == 0 && (Module->flags44c & 0x2000) && n->op == 0xbd) {
            call->u.call.f38 = RB(call->u.instr.src, 8) == 4 ? 0 : (int)n->f20;
        }
        if (call->u.h.opcode == OPINTRINSIC && (IntrinInfo[call->u.intrin.intrin][0xc] & 0x20))
            argTuples = (TUPLE*)RdrRevArgs((TUPSTACK*)argTuples);
        TupFree(endMark);
        argList = argTuples;
        if (argList != 0) {
            TUPLE* tok = (TUPLE*)RdrGetCallsiteToken((TUPSTACK**)&argList);
            if (call->u.h.kind == TK_CALL)
                call->u.call.descr = tok;
            else {
                call->u.call.f38 = (int)tok;
                if ((Module->flags454 & 0x40) == 0 && tok != 0 && 1) {}
            }
            if (call->u.h.kind == TK_INTRINSIC && call->u.intrin.intrin == 0x21b && Wvm_flag != 0)
                RdrFixLdObjArgs((TUPSTACK*)argList);
            if (argList != 0) {
                TUPSTACK* as = (TUPSTACK*)argList;
                if (call->u.h.kind == TK_CALL && MscMustReorderParamsForDblAlign(TupGetFeSym(call->u.instr.src))) {
                    // dbl-aligned parameters move to the front of the argument list
                    as = RdrRevArgs(as);
                    as = RdrRevArgs(as);
                }
                TupAppendSrc(call, as->tail->u.instr.dst);
                if (call->u.h.kind == TK_CALL && call->u.call.callflags == 0 && as->tail->u.instr.dst->u.h.iflags != 0)
                    call->u.call.callflags = 0x1c;
                while (as->next != 0) {
                    TUPSTACK* nx = as;
                    TUPLE* a;
                    RdrTopStackMerge(&nx, &a, &a, 0);
                    TupAppendSrc(call, a);
                }
                if (as->pre != 0) {
                    if (call->u.h.kind != TK_CALL) {
                        RdrAppendPostList(as);
                    }
                }
                as->next = *pstk;
                *pstk = as;
                {
                    TUPLE* a;
                    RdrTopStackMerge(pstk, &a, &a, 1);
                }
            }
        }
    }

    // the result of the call
    if (TY_CLASS(n->ty) == TYC_BLOCK || TY_CLASS(n->ty) == TYC_BLOCK7)
        g_10d40c38 = retSize;
    if (call->u.h.kind == TK_CALL && Wvm_flag != 0 && (TY_CLASS(n->ty) == TYC_BLOCK || TY_CLASS(n->ty) == TYC_BLOCK7))
        hoist = 1;
    else if (call->u.h.kind == TK_INTRINSIC && CgiIntrinProducesFlow((u16)intrin))
        hoist = 1;
    else
        hoist = 0;

    s = *pstk;
    if (call->u.h.opcode == OPINTRINSIC) {
        // intrinsic: hoist, then let Msc* process it
        hasMb = 0;
        if (Wvm_flag != 0 && (RD(CurFunc->entry, 0x50) & 0x10000) != 0 && (u16)call->u.intrin.intrin == 0xdf) {
            RdrProcessMbArg((TUPSTACK*)s, f);
        } else if ((u16)call->u.intrin.intrin == 0xdf && Wvm_flag == 0)
            hasMb = RdrFixupBrokenMbarg(call, s);
        call = MscProcessIntrinsic(f, call);
        s->tail = call;
        if (hasMb)
            RdrFixupBrokenMballo(s);
        if (call->u.h.opcode == OPMBASSIGN)
            RdrHoistMbAssign(&s);
        if (intrin == 0x151 || intrin == 0x152 || intrin == 0x223) {
            // an OPEHRET-style exit that ends the block: builds a TK_EXIT-like tuple list [condensed]
            TUPLE* exitT = TupAlloc(TK_BRANCH);
            exitT->u.h.iflags |= 1;
            exitT->u.h.opcode = 0x2c7;
            s->tail = call;
            RdrAppendTuple(s, exitT);
            HasExitGoto = 1;
        }
    } else {
        // plain call: struct parameters, popstate fix-ups
        if (MscHasStructParam((u32)flag34, n->f24 & 0xff, retTy)) {
            s->tail = RdrStrParam(f, call, retSize, n);
        }
        call->u.call.callflags = (call->u.call.callflags & ~1) | (RdrCallHasMbArg(call) & 1);
        if (popState != 0) {
            if (Wvm_flag != 0 && (RD(f->entry, 0x50) & 0x10000)) {
                int cnt = 0;
                TUPSTACK* p;
                for (p = (TUPSTACK*)s->pre; p != 0; p = p->next) {
                    int fl = 0;
                    if (RdrProcessPushState(p->tail, &fl, f) && fl)
                        cnt++;
                }
                popState = fix_function_popstate_early_ivmbarg(popState, call->u.ins.prev, 0, cnt, f);
            } else {
                popState = fix_function_popstate(popState, call, f);
            }
            if (popState != 0) {
                SYM* ps = SymMakeTmpReg(popState->u.h.type);
                TUPLE* d = TupAlloc(TK_REG);
                SYM* b;
                d->u.h.type = popState->u.h.type;
                d->u.h.opcode = OPREG;
                d->u.reg.sym = ps;
                d->u.reg.reg = ps;
                for (b = ps->base; b != 0; b = b->equivNext) {
                    if (b != ps && !(ps->offset >= b->offset + b->size || b->offset >= ps->offset + ps->size))
                        b->def = popState;
                }
                TupAppendDst(popState, d);
                TupInsertListAfter(s->tail, popState);
            }
        }
    }
    if (hoist) {
        RdrHoistTupStack(s);
        if (noRet == 0) {
            TUPLE* rd = retDst;
            if (rd == 0) {
                SYM* sm = SymAlloc(SK_TMP);
                sm->ty = 0x1004;
                sm->size = 4;
                sm->base = sm;
                rd = TupAlloc(TK_SYM);
                rd->u.h.opcode = OPLOCAL;
                rd->u.h.type = 0x1004;
                rd->u.sym.u.sym = sm;
                if (vol) {
                    rd->u.h.iflags |= 0x80;
                    sm->fl6 |= 0x40;
                }
                if (rd->u.h.kind == TK_INDIR)
                    SYMOF(rd->u.mem.base)->fl7 |= 6;
                else
                    SYMOF(rd)->fl7 |= 6;
            }
            RdrAppendTuple(s, TupCopy(rd));
            s->tail = s->head->u.h.next;
        }
    } else if (noRet != 0) {
        TUPLE* z = TupAlloc(TK_ICONST);
        z->u.h.opcode = OPICONST;
        z->u.h.type = 0x1004;
        z->u.icon.value = 0;
        RdrAppendTuple(s, z);
    }
    if (vol && (call->u.h.kind == TK_CALL || call->u.h.kind == TK_INTRINSIC))
        call->u.h.iflags |= 0x80;
    if (kind == 4) {
        SYM* us = SymMakeUserVar(ssr);
        TUPLE* uv = TupAlloc(TK_SYM);
        TUPLE* rr = TupMakeTmpReg(us->ty);
        TUPLE* asg;
        uv->u.h.opcode = SymExtractOpcode[us->kind];
        uv->u.h.type = us->ty;
        uv->u.sym.u.sym = us;
        asg = TupMakeUnary(OPARG, us->ty, rr, uv, TupInsertBefore, call);
        rr->u.reg.sym->def = asg;
        {
            TUPLE* tmp2 = TupMakeTmpReg(us->ty);
            TUPLE* tmp3 = TupMakeIntrinsic(OPINTRINSIC, us->ty, tmp2, rr, 0, 0, 0, 0x6fc, TupInsertBefore, call);
            tmp2->u.reg.sym->def = tmp3;
        }
        TupAppendSrc(call, call->u.instr.dst);
    }
    *pstk = s;
}

// 10bd4830: the type of the value an OPASSIGN chain of a stack top ends in (regs: tuple eax, type ecx)
TY __fastcall RdrGetUnextractType(TUPLE* t)
{
    for (;;) {
        TUPLE* def;
        SYM* sym;
        if (t->u.h.kind <= 0 || t->u.h.kind > 2 && t->u.h.kind != 6)
            ICE(0x17ab);
        if (t->u.h.kind > 2)
            return t->u.h.type;
        if (t->u.h.kind != 1 || (sym = SYMOF(t))->kind != SK_TMP || (def = sym->def) == 0)
            return t->u.h.type;
        if (!TyCompatible(t->u.h.type, def->u.instr.dst->u.h.type))
            ICE(0x17a0);
        if (def->u.h.opcode != OPASSIGN && def->u.h.opcode != OPCONVERT)
            return t->u.h.type;
        t = def->u.instr.src;
    }
}

// 10bd48d0: a block-typed ldobj argument is loaded through a pointer temp
void __fastcall RdrFixLdObjArgs(TUPSTACK* s)
{
    TUPLE* top = s->tail;

    if (TY_CLASS(top->u.h.type) == TYC_BLOCK || TY_CLASS(top->u.h.type) == TYC_BLOCK7) {
        TUPLE* src = top->u.instr.src;
        TUPLE* r;
        TUPLE* v;
        TY ty;
        u8 al;
        s->tail = top->u.ins.prev;
        if (s->tail != 0)
            s->tail->u.h.next = top->u.h.next;
        if (top->u.h.next != 0)
            top->u.h.next->u.ins.prev = top->u.ins.prev;
        top->u.ins.prev = 0;
        top->u.h.next = 0;
        TupUnlinkSrc(top, src);
        TupFree(top);
        RdrAppendTuple(s, src);
        RdrUnextract(s, &al, &al);
        v = RdrTopStackDst(s);
        ty = v->u.h.type;
        {
            SYM* sym = SymMakeTmpReg(ty);
            r = TupAlloc(TK_REG);
            r->u.reg.sym = sym;
            r->u.reg.reg = sym;
            r->u.h.opcode = OPREG;
            r->u.h.type = ty;
        }
        {
            TUPLE* made = TupMakeUnary(OPARG, ty, r, v, TupInsertListAfter, s->tail);
            r->u.reg.sym->def = made;
            s->tail = made;
        }
    }
}

// 10bd49e0
TUPLE* __fastcall RdrFindDefSymFromTheInstr(TUPLE* t, SYM* sym)
{
    do {
        if ((t->u.h.iflags & 1) && TupFindDstSym(t, sym) != 0)
            return t;
        t = t->u.ins.prev;
    } while (t != 0);
    return 0;
}

// 10bd4a10: an OPMBARG: moves the block copy into the argument temp (WVM managed blocks)
void __fastcall RdrProcessMbArg(TUPSTACK* s, FUNC* f)
{
    TUPLE* top = s->tail;
    TUPLE* call = top->u.instr.src;                 // [I] the intrinsic's operand tree
    TUPLE* first;
    TUPLE* intr;
    TUPLE* tmpLeaf;
    TUPLE* src;
    TUPLE* defI = 0;
    int isNull = 0;
    int bHoisted = 0;
    TUPLE* mb;
    TUPLE* p;

    first = call->u.h.next == 0 ? call : call;
    intr = first;
    {
        int flow = CgiIntrinProducesFlow(RW(first, 0x30));
        TUPLE* site = 0;
        if (flow == 0) {
            site = (TUPLE*)RD(RD(RD(RD(RD(RD(f, 0x18), 0x14), 0x28), 0x18), 0x14), 0);   // [I] chain through the entry tuple
        } else {
            for (p = s->pre != 0 ? s->pre->tail : 0; p != 0; p = p->u.h.next) {
                TUPLE* i = p->u.ins.prev;
                if (i->u.h.opcode == OPINTRINSIC && (i->u.intrin.intrin == 0xde || i->u.intrin.intrin == 0x6e5))
                    break;
            }
        }
        (void)site;
    }
    src = intr->u.instr.src;
    if (intr->u.intrin.intrin == 0xde) {
        TUPLE* nv;
        if (CgiIntrinProducesFlow(0xde) == 0) {
            newnametabwithname(0, (SSR**)CurFunc->symtab, 6, intr->u.instr.dst->u.h.type & 0xfff, 1, 0, 4, 0, 0);
            nv = TupMakeUserAddr(0);
        } else
            nv = TupCopy(intr->u.instr.dst);
        mb = nv;
    } else
        mb = (TUPLE*)RD(RD(RD(intr->u.instr.src->u.reg.sym, 0x14), 0x28), 0);
    (void)mb; (void)isNull; (void)bHoisted; (void)defI; (void)tmpLeaf; (void)src;
    // [not transcribed in detail: the 0x6e5 / 0xde pairing, the 0x2db (OPPUSHSTATE) rewiring and the
    // SymSetSyDef bookkeeping of the original's last 100 lines; see reader.md]
    if (Wvm_flag != 0 && s->tail->u.instr.dst != 0 && IS_SYMLEAF(s->tail->u.instr.dst)) {
        TUPLE* d = s->tail->u.instr.dst;
        SYM* ds = SYMOF(d);
        if (ds->def != 0) {
            d->u.reg.reg = 0;
            d->u.h.kind = TK_SYM;
            d->u.h.opcode = SymExtractOpcode[ds->def->u.h.kind];
            if (ds->def->u.instr.src->u.h.next == 0)
                ds->def = 0;
            else
                SymSetSyDef(ds, 0);
        }
    }
}

// 10bd4fa0: the call-site token of an argument list (regs: pstk edi)
SSR* __fastcall RdrGetCallsiteToken(TUPSTACK** pstk)
{
    SSR* tok = 0;
    TUPLE* t = (*pstk)->tail->u.instr.src;

    if (IS_SYMLEAF(t) && (t = SYMOF(t)->def) != 0 && t->u.h.kind == TK_INTRINSIC
        && (t->u.intrin.intrin == 0x216 || t->u.intrin.intrin == 0x217 || t->u.intrin.intrin == 0x220)) {
        t = t->u.instr.src->u.reg.sym->def->u.instr.src;
        if (IS_SYMLEAF(t) && SYMOF(t)->def != 0)
            t = SYMOF(t)->def->u.instr.src;
        if (t->u.h.kind == TK_SYM) {
            tok = *(SSR**)t->u.sym.u.sym;
            RdrTupStackPop(pstk);
            return tok;
        }
        tok = (SSR*)t->u.sym.u.ssr;
        RdrTupStackPop(pstk);
    }
    return tok;
}

// 10bd5030: reverses the stack of arguments; under /clr:oldSyntax's calling form 0x220 only the part after the first (regs: s eax)
TUPSTACK* __fastcall RdrRevArgs(TUPSTACK* s)
{
    TUPSTACK* from;
    TUPSTACK* keep = 0;
    TUPSTACK* rev = 0;

    if (s->next != 0) {
        if (RD(Module, 0x454) & 0x80) {
            TUPLE* t;
            for (t = s->tail->u.ins.prev; t != 0; t = t->u.ins.prev) {
                if (t->u.h.kind == TK_INTRINSIC) {
                    if (t->u.intrin.intrin == 0x220) {
                        from = s->next;
                        keep = s;
                        goto reverse;
                    }
                    break;
                }
            }
        }
        from = s;
    reverse:
        while (from != 0) {
            TUPSTACK* nx = from->next;
            from->next = rev;
            rev = from;
            from = nx;
        }
        if (keep != 0)
            keep->next = rev;
    } else
        return s;
    return keep != 0 ? keep : rev;
}

// 10bd50a0: one call argument
void __fastcall RdrArgument(TUPSTACK* s, NODE* n)
{
    u8 al = 0, al2 = 0;
    TUPLE* v = RdrTopStackDst(s);
    TY vt = v->u.h.type;
    TY want = n->ty;
    TUPLE* r;

    if (n->ty == 0) {
        u32 c = TY_CLASS(vt);
        if (c == 3 || c == 4) {
            want = (vt & 0xf000) | ((vt & 0xfff) < 5 ? 4 : (vt & 0xfff));
        } else if (((1 << c) & 0x1e) != 0) {
            want = (vt & 0xfff) < 5 ? ((vt & 0xf000) | 4) : vt;
        } else if (c == 5) {
            want = (vt & 0xfff) < 9 ? ((vt & 0xf000) | 8) : vt;
        } else {
            want = vt;
            if (c == 6 || c == 7)
                n->f08 = g_10d40c38;
        }
    }
    if ((Wvm_flag == 0 || (RD(Entry, 0x50) & 0x10000) == 0) && (TY_CLASS(vt) == 6 || TY_CLASS(vt) == 7)
        && (TY_CLASS(want) == 3 || TY_CLASS(want) == 4)) {
        n->f08 = vt & 0xfff;
        want = vt;
    }
    if (TY_CLASS(want) == 6 || TY_CLASS(want) == 7) {          // an aggregate argument
        g_10d40c38 = n->f08;
        if (s->pre != 0) {
            RdrAppendTuple(s, v);
            RdrUnextract(s, &al, &al2);
            v = RdrTopStackDst(s);
            r = TupMakeTmpReg(TyPtrType);
            r->u.reg.sym->fl7 |= 4;
            s->tail = TupMakeUnary(OPASSIGN, TyPtrType, r, v, TupInsertListAfter, s->tail);
            RdrExtract(s, want, g_10d40c38, 0, al);
            v = RdrTopStackDst(s);
        }
        {
            TUPLE* def;
            if (!IS_SYMLEAF(v) || (def = SYMOF(v)->def) == 0 || def->u.h.kind != TK_INTRINSIC
                || (def->u.intrin.intrin != 0xde && def->u.intrin.intrin != 0xdf)) {
                if (g_10d40c38 > 0xfff) {
                    TUPLE* sz;
                    TUPLE* big = 0;
                    TUPLE* last;
                    TUPLE* in;
                    TUPLE* tmp;
                    if (Wvm_flag == 0) {
                        TUPSTACK* p;
                        for (p = s->pre; p != 0; p = p->next) {
                            TUPLE* d = p->tail;
                            if (d->u.h.kind == TK_INTRINSIC && d->u.intrin.intrin == 0xde
                                && d->u.instr.dst->u.reg.sym == SYMOF(v)) {
                                big = TupCopy(d->u.instr.src->u.reg.sym->def->u.instr.src);   // [I]
                                break;
                            }
                        }
                        RdrAppendTuple(s, v);
                        RdrUnextract(s, &al, &al2);
                        in = TupMakeTmpUnary(OPASSIGN, TyPtrType, RdrTopStackDst(s), TupInsertListAfter, s->tail);
                    } else {
                        al = 0;
                        in = TupMakeTmpMbUnary(OPMBASSIGN, 0x1004, RdrTopStackDst(s), TupMakeIntConst(0x1004, g_10d40c38),
                                               TupInsertListAfter, s->tail);
                    }
                    s->tail = in;
                    sz = TupMakeIntConst(0x1004, g_10d40c38);
                    tmp = TupMakeTmpReg(0x1004);
                    last = TupMakeUnary(OPARG, 0x1004, tmp, sz, TupInsertListAfter, s->tail);
                    tmp->u.reg.sym->def = last;
                    s->tail = last;
                    if (big == 0)
                        in = TupMakeTmpIntrinsic(0, last->u.instr.dst->u.h.type, in, last->u.instr.dst, 0, 0, 0x6e5, TupInsertListAfter, last);
                    else
                        in = TupMakeIntrinsic(OPINTRINSIC, in->u.instr.dst->u.h.type, in, in->u.instr.dst, last->u.instr.dst, 0, 0, 0x6e5, TupInsertListAfter, last);
                    s->tail = in;
                    if (big != 0) {
                        if (s->head->u.h.next != 0) s->head->u.h.next->u.ins.prev = 0;
                        if (s->freeList != 0) TupFreeList(s->freeList);
                        s->head->u.h.next = 0;
                        s->tail = s->head;
                        s->next = TupStackFree;
                        TupStackFree = s;
                        s->pre = 0;
                        RdrHoistTupStack(s);
                    }
                    {
                        TUPLE* dst = in->u.instr.dst;
                        TUPLE* a2 = TupMakeTmpReg(TyPtrType);
                        r = TupMakeUnary(OPARG, TyPtrType, a2, dst, TupInsertListAfter, s->tail);
                        a2->u.reg.sym->def = r;
                    }
                    goto done;
                }
            } else if (g_10d40c38 > 0xfff)
                g_10d40c38 = 0;
        }
        r = TupMakeTmpMbUnary(OPMBARG, 0x1004, v, TupMakeIntConst(0x1004, g_10d40c38), TupInsertListAfter, s->tail);
    } else {
        RdrAddCvts(&v, want, &s->tail);
        if (s->pre != 0) {
            if (!IS_SYMLEAF(v) || SYMOF(v)->kind != SK_TMP || SYMOF(v)->def != 0) {
                TUPLE* tv = TupMakeTmpVar(v->u.h.type);
                tv->u.reg.sym->fl7 |= 4;
                s->tail = TupMakeUnary(OPASSIGN, want, tv, v, TupInsertListAfter, s->tail);
                v = tv;
            } else
                SYMOF(v)->fl7 |= 4;
        }
        r = TupMakeTmpUnary(OPARG, v->u.h.type, v, TupInsertListAfter, s->tail);
    }
done:
    s->tail = r;
    if (n->ty != 0)
        s->tail->u.ins.seqno = 0;
    else
        s->tail->u.ins.seqno = 1;
}

// 10bd5730: does any argument come from an OPARG / OPMBARG of a 0xdf (mballo) intrinsic
int __fastcall RdrCallHasMbArg(TUPLE* call)
{
    TUPLE* a;

    for (a = call->u.instr.src; a != 0; a = a->u.h.next) {
        TUPLE* def;
        TUPLE* d2;
        if (IS_SYMLEAF(a) && (def = SYMOF(a)->def) != 0 && (def->u.h.opcode == OPARG || def->u.h.opcode == OPMBARG)
            && IS_SYMLEAF(def->u.instr.src) && (d2 = SYMOF(def->u.instr.src)->def) != 0 && d2->u.h.kind == TK_INTRINSIC
            && d2->u.intrin.intrin == 0xdf)
            return 1;
    }
    return 0;
}

// 10bd57b0: the end of an expression statement
void __fastcall RdrEndOfExpr(TUPSTACK* s)
{
    TUPLE* last;
    TUPLE* t;
    TUPSTACK* p;

    if (s->flags & 1) {
        TUPLE* hold = s->freeList;
        TUPLE* l;
        TUPLE* nxt = s->tail->u.h.next;
        s->tail->u.h.next = hold;
        hold->u.ins.prev = s->tail;
        if (nxt != 0) {
            for (l = hold; l->u.h.next != 0; l = l->u.h.next) {}
            l->u.h.next = nxt;
            nxt->u.ins.prev = l;
        }
        s->flags &= ~1;
        for (l = s->tail; l->u.h.next != 0; l = l->u.h.next) {}
        s->tail = l;
        s->freeList = 0;
    }
    last = s->tail;
    if (IS_SYMLEAF(last) && SYMOF(last)->kind == SK_TMP && (t = last->u.ins.prev) != 0 && t->u.h.opcode == OPMBASSIGN
        && t->u.instr.dst->u.h.kind == TK_INDIR && SYMOF(t->u.instr.dst->u.mem.base) == SYMOF(last)) {
        // [I] a trailing "tmp = *p" load of a block just assigned: fold it
        TUPLE* a = t->u.ins.prev;
        if (a->u.h.opcode == OPASSIGN && ((1 << a->u.instr.src->u.h.kind) & 0x1e) != 0
            && SYMOF(a->u.instr.dst) == SYMOF(last)) {
            TUPLE* cp;
            TUPLE* ex;
            cp = TupCopy(a->u.instr.src);
            a->u.ins.prev->u.h.next = 0;
            TupInsertListAfter(a->u.ins.prev, cp);
            s->tail = cp;
            ex = RdrExtract(s, TY_SIZE(t->u.h.type), 0, 0, t->u.instr.dst->u.mem.align);
            TupReplaceDst(t, t->u.instr.dst, TupCopy(ex));
            TupFree(a);
            TupFree(t->u.h.next);
            t->u.h.next = 0;
            TupInsertListAfter(ex->u.ins.prev, t);
            t->u.h.next = 0;
            s->tail = t;
            TupFree(ex);
        }
    }
    p = s->pre;
    if (p != 0) {
        TUPSTACK* lastPre = p;
        TUPLE* v;
        while (lastPre->next != 0)
            lastPre = lastPre->next;
        v = s->tail;
        if (s->head->u.h.next == v && (TKBIT(v) & TK_LEAF_MASK) != 0 && (v->u.h.kind == TK_SYM
            || (v->u.h.kind == TK_INDIR && v->u.mem.base->u.h.kind == TK_SYM))) {
            SYM* sym = v->u.h.kind == TK_SYM ? SYMOF(v) : SYMOF(v->u.mem.base);
            if (sym != 0 && sym->kind == SK_TMP && sym->def == 0) {
                TUPLE* ins = lastPre->tail;
                if (TKBIT(ins) & TK_LEAF_MASK)
                    ins = ins->u.ins.prev;
                if ((ins->u.h.kind == TK_CALL || ins->u.h.kind == TK_INTRINSIC) && ins->u.instr.dst != 0
                    && SYMOF(ins->u.instr.dst) == sym) {
                    TupRemoveDst(ins, ins->u.instr.dst);
                    if (ins != lastPre->tail) {
                        TupUnlink(lastPre->tail);
                        TupFree(lastPre->tail);
                        lastPre->tail = ins;
                    }
                    TupUnlink(s->tail);
                    TupFree(s->tail);
                    s->tail = s->head;
                    RdrInsertPrelist(s);
                }
            }
        }
    }
}

// 10bd5a00: a ?: arm that is an empty / unreachable statement (regs: s edi)
int __fastcall RdrQOpArmShouldBeNull(TUPSTACK* s)
{
    TUPLE* t = s->tail;
    TUPLE* call;
    int fromPre;

    if ((t->u.h.iflags & 1) && (t->u.h.type == 0x8000 || t->u.h.opcode == OPASSUME))
        return 1;
    if (t->u.h.kind == TK_ICONST && t->u.icon.value == 0) {
        call = t->u.ins.prev;
        if (call == 0 || call->u.h.kind != TK_CALL) {
            if (s->pre == 0 || s->pre->next == 0 || (call = s->pre->next->tail) == 0 || call->u.h.kind != TK_CALL)
                return 0;
            fromPre = 1;
        } else
            fromPre = 0;
        if (call->u.instr.src->u.h.kind == TK_CODEADDR
            && ((SSR_FIELD(call->u.instr.src->u.sym.u.ssr, 0x20, u32) & 0x80) || (call->u.call.callflags & 0x80))) {
            if (fromPre)
                call = t->u.ins.prev;
            TupFree(t);
            s->tail = call;
            call->u.h.next = 0;
            return 1;
        }
    }
    return 0;
}

// 10bd5aa0: x + c / x - c overflow-checked expression: (x > MAX - c) ? 0 : x + c
void __fastcall RdrOverflowcheck(TUPSTACK** pstk)
{
    TUPLE* v;
    TUPLE* base;
    TY ty;
    TUPLE* a;
    TUPLE* b;
    TUPLE* ins;
    TUPLE* c;
    int op;
    TUPLE* nonc;
    __int64 lim;
    TUPLE* nv;
    TY t2;
    int ptrArith;

    v = RdrTupStackPop(pstk);                      // the constant operand
    ty = v->u.h.type;
    ins = (*pstk)->tail;
    if (TKBIT(ins) & TK_LEAF_MASK) {
        TupFree(v);
        return;
    }
    op = ins->u.h.opcode;
    c = ins->u.instr.src;
    nonc = c->u.h.next;
    if (IS_SYMLEAF(c) && SYMOF(c)->def != 0 && SYMOF(c)->def->u.h.opcode == OPCONVERT
        && ((1 << TY_CLASS(SYMOF(c)->def->u.instr.src->u.h.type)) & 0x1e)
        && (SYMOF(c)->def->u.instr.src->u.h.type & 0xf000) == 0x2000
        && (SYMOF(c)->def->u.instr.src->u.h.type & 0xfff) < (ty & 0xfff)) {
        if ((unsigned __int64)nonc->u.icon.value < ((unsigned __int64)1 << ((ty & 0xfff) - (SYMOF(c)->def->u.instr.src->u.h.type & 0xfff)) * 8)) {
            TupFree(v);
            return;
        }
    }
    TupUnlinkSrc(ins, nonc);
    ins->u.h.opcode = OPASSIGN;
    nv = TupMakeTmpReg(ty);
    nv->u.h.opcode = OPLOCAL;
    TupReplaceDst(ins, ins->u.instr.dst, nv);
    lim = TupFixIval(v->u.icon.value, ty);
    if (op == OPMUL)
        lim = lim / nonc->u.icon.value;
    else
        lim = lim - nonc->u.icon.value;
    RdrTupStackPush(pstk, TupCopy(nv));
    RdrSwapTop2Inl(pstk);
    b = TupAlloc(TK_ICONST);
    b->u.h.opcode = OPICONST;
    b->u.h.type = ty;
    b->u.icon.value = TupFixIval(lim, ty);
    RdrTupStackPush(pstk, b);
    RdrTopStackMerge(pstk, &a, &base, 0);
    t2 = type_aryth(a->u.h.type, base->u.h.type);
    ptrArith = (TY_CLASS(a->u.h.type) == 3 || TY_CLASS(a->u.h.type) == 4) && (TY_CLASS(base->u.h.type) == 3 || TY_CLASS(base->u.h.type) == 4);
    if (TY_CLASS(t2) == 3 || TY_CLASS(t2) == 4 || ptrArith)
        t2 = (t2 & 0xfff) | 0x2000;
    RdrAddCvts(&a, t2, &(*pstk)->tail);
    RdrAddCvts(&base, t2, &(*pstk)->tail);
    if ((a->u.h.type ^ base->u.h.type) & 0xfff)
        ICE(0x1040);
    (*pstk)->tail = TupMakeTmpCompare(OPCMP, t2, a, base, TupInsertListAfter, (*pstk)->tail);
    RdrCheckBasedComp(a, base, 0);
    (*pstk)->tail->u.instr.dst->u.leaf.lflags2 = ((*pstk)->tail->u.instr.dst->u.leaf.lflags2 & 0xf) | 0x40;
    {
        void* post = (*pstk)->post;
        (*pstk)->post = 0;
        RdrSwapTop2Inl(pstk);
        RdrTupStackPush(pstk, TupAlloc(TK_ICONST));   // [I] the 0 arm
        RdrBinaryOp(pstk, 0);
        RdrTupStackPush(pstk, 0);
        RdrQuestionOp(pstk, 0, 0);
        (*pstk)->post = post;
    }
}

// 10bd5e30: a ? b : c. [first draft; the arm-type unification and the two arms' blocks follow the decompilation]
void __fastcall RdrQuestionOp(TUPSTACK** pstk, TUPLE* t, NODE* n)
{
    TUPSTACK* cond;
    TUPSTACK* arm1;
    TUPSTACK* arm2;
    TUPLE* dst1 = 0;
    TUPLE* dst2 = 0;
    TUPLE* res = 0;
    TUPLE* cmp;
    TUPLE* cmp2;
    TUPLE* lblElse = 0;
    TUPLE* lblEnd;
    TUPLE* detached;
    TUPLE* saved;
    TUPLE* sub;
    TY ty;
    u8 cc = 0;
    int unsafe = 0, isBlk;
    u8 a1 = 0, a2 = 0, a3 = 0, a4 = 0;
    int vol;

    cond = *pstk;
    arm1 = cond->next;
    if ((arm1->head->u.h.next == 0 ? 0 : 0) || ((arm1->flags & 1) && (arm1->flags & 2))) {}
    {
        TUPSTACK* c0 = cond->next;
        if ((c0->flags & 1) && (c0->flags & 2)) {
            *pstk = c0;
            cond->next = c0->next;
            (*pstk)->next = cond;
            arm1 = *pstk;
        }
    }
    sub = RdrCmpToSub(pstk, t);
    cond = *pstk;                                       // arm 1 (true arm)
    dst1 = RdrQOpArmShouldBeNull(cond) == 0 ? RdrTopStackDst(cond) : 0;
    if (cond->pre != 0 || cond->post != 0 || RdrUnsafeQuestionArm(dst1) || RdrUnsafeQuestionArm(cond->tail))
        unsafe = 1;
    arm2 = cond->next;                                   // arm 2
    dst2 = RdrQOpArmShouldBeNull(arm2) == 0 ? RdrTopStackDst(arm2) : 0;
    if (arm2->pre != 0 || arm2->post != 0 || RdrUnsafeQuestionArm(dst2) || RdrUnsafeQuestionArm(arm2->tail))
        unsafe = 1;
    cond = arm2->next;                                   // the condition
    if ((cond->flags & 1) == 0) {
        cc = RdrGetCondCode(&cond);
        arm2->next = cond;
        RdrNoQuestion = 1;
        cmp = RdrTopStackDst(cond);
        RdrNoQuestion = 0;
        if (cond->post != 0) {
            unsafe = 1;
            RdrAppendPostList(cond);
        }
        detached = 0;
    } else {
        detached = cond->freeList;
        cmp = 0;
        cond->freeList = 0;
        if (cond->post != 0)
            ICE(0x1c85);
    }
    // unify the arm types
    if (dst2 == 0) {
        ty = dst1 == 0 ? 0x8000 : dst1->u.h.type;
    } else if (dst1 == 0) {
        ty = dst2->u.h.type;
    } else if (dst2->u.h.type == 0x8000 || dst1->u.h.type == 0x8000) {
        ty = 0x8000;
    } else if (dst2->u.h.type == dst1->u.h.type) {
        ty = dst2->u.h.type;
    } else {
        ty = type_aryth(dst2->u.h.type, dst1->u.h.type);
        RdrAddCvts(&dst1, ty, &(*pstk)->tail);
        RdrSwapTop2Inl(pstk);
        RdrAddCvts(&dst2, ty, &(*pstk)->tail);
        RdrSwapTop2Inl(pstk);
    }
    if (unsafe == 0 && cmp != 0 && ty != 0x8000
        && ((Wvm_flag != 0 || RdrNoQuestion == 0 || 1) && (Wvm_flag != 0 || PogoMasterFlag == 0))
        && (Wvm_flag != 0 || MscIsQuestionable(dst1, 0, ty, cmp->u.sym.u.sym->def, dst2, cc))) {
        // the cheap form: one OPQUESTION tuple
        TUPLE* x;
        TUPLE* y;
        TUPLE* at;
        x = RdrTupStackPop(pstk);
        y = 0;
        if (x == 0) {
            at = (*pstk)->tail;
            x = RdrTupStackPop(pstk);
        } else {
            at = (*pstk)->tail;
            if ((*pstk)->head->u.h.next == at) {
                RdrTupStackPop(pstk);
            } else {
                TupInsertListAfter(at, x);
                x = RdrTupStackPop(pstk);
            }
        }
        if (x != 0)
            TupInsertListAfter((*pstk)->tail, x);
        else
            at = (*pstk)->tail;
        (*pstk)->tail = TupMakeTmpQuestion(OPQUESTION, ty, dst1, dst2, cmp, TupCCInverse[cc], TupInsertListAfter, at);
        res = cmp;
        goto fixup;
    }
    // the general form: if (cond) tmp = a; else tmp = b
    isBlk = TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7;
    if (!((isBlk) && !(((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && Wvm_flag == 0)
                      || (dst2 != 0 && IS_SYMLEAF(dst2) && SYMOF(dst2)->kind == SK_TMP)
                      || (dst1 != 0 && IS_SYMLEAF(dst1) && SYMOF(dst1)->kind == SK_TMP) || Wvm_flag != 0)))
        isBlk = 0;
    vol = (dst2 != 0 && (dst2->u.leaf.lflags & 0x40)) || (dst1 != 0 && (dst1->u.leaf.lflags & 0x40));
    if (!(QuestionHasCorsig != 0 && Wvm_flag != 0 && n != 0 && n->ssr != 0 && !ooTypeIsVoid((OOHASH*)RD(Module, 0x310), SSR_FIELD(n->ssr, 0x47, unsigned)))) {
        if (isBlk == 0) {
            if (((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && Wvm_flag == 0)) {
                newnametabwithname(0, (SSR**)CurFunc->symtab, 6, ty & 0xfff, 1, 0, 4, 0, 0);
                res = TupMakeUserVar(0);
            } else if (ty == 0x8000)
                res = 0;
            else
                res = TupMakeTmpVar(ty);
        } else {
            SYM* sm = SymAlloc(SK_TMP);
            sm->ty = 0x3004;
            sm->size = 4;
            sm->base = sm;
            res = TupAlloc(TK_SYM);
            res->u.h.opcode = OPLOCAL;
            res->u.h.type = 0x3004;
            res->u.sym.u.sym = sm;
        }
    } else {
        newnametabwithname(0, (SSR**)CurFunc->symtab, iltype(ty), ty & 0xfff, 1, 0, 4, 0, 0);
        res = TupMakeUserVar(0);
        SSR_FIELD(SYMOF(res)->ssr, 0x20, u32) |= 0x2000000;
    }
    // arm 1
    if (dst1 != 0) {
        if (isBlk) {
            if (IS_SYMLEAF(dst1) && SYMOF(dst1)->kind == SK_TMP)
                ICE(0x1d01);
            RdrTupStackPush(pstk, dst1);
            RdrUnextract(*pstk, &a1, &a2);
            dst1 = RdrTupStackPop(pstk);
        }
        if (res == 0) {
            TUPLE* e = TupMakeExcept(OPSIDEEFFECT, 0x8000);
            TupAppendSrc(e, dst1);
            RdrAppendTuple(*pstk, e);
        } else if (TY_CLASS(res->u.h.type) == 6 || TY_CLASS(res->u.h.type) == 7)
            (*pstk)->tail = TupMakeMbUnary(OPMBASSIGN, res->u.h.type, res, dst1, TupMakeIntConst(0, g_10d40c38), TupInsertListAfter, (*pstk)->tail);
        else
            (*pstk)->tail = TupMakeUnary(OPASSIGN, res->u.h.type, res, dst1, TupInsertListAfter, (*pstk)->tail);
    }
    if ((*pstk)->pre != 0)
        RdrInsertPrelist(*pstk);
    if ((*pstk)->post != 0)
        RdrAppendPostList(*pstk);
    lblElse = RdrNewLabelTuple(CurFunc);
    {
        TUPLE* first = (*pstk)->head->u.h.next;
        TUPLE* l = lblElse;
        if (first != 0) {
            while (l->u.h.next != 0)
                l = l->u.h.next;
            (void)l;
            TupInsertAfter(l, first);
        } else
            (*pstk)->tail = l;
    }
    (*pstk)->head->u.h.next = lblElse;
    lblEnd = RdrNewLabelTuple(CurFunc);
    RdrAppendTuple(*pstk, lblEnd);
    saved = RdrTupStackPop(pstk);
    // arm 2
    if (dst2 != 0) {
        if (isBlk) {
            if (IS_SYMLEAF(dst2) && SYMOF(dst2)->kind == SK_TMP)
                ICE(0x1d42);
            RdrTupStackPush(pstk, dst2);
            RdrUnextract(*pstk, &a3, &a4);
            dst2 = RdrTupStackPop(pstk);
        }
        if (res == 0) {
            TUPLE* e = TupMakeExcept(OPSIDEEFFECT, 0x8000);
            TupAppendSrc(e, dst2);
            RdrAppendTuple(*pstk, e);
        } else if (TY_CLASS(res->u.h.type) == 6 || TY_CLASS(res->u.h.type) == 7)
            (*pstk)->tail = TupMakeMbUnary(OPMBASSIGN, res->u.h.type, res, dst2, TupMakeIntConst(0, g_10d40c38), TupInsertListAfter, (*pstk)->tail);
        else
            (*pstk)->tail = TupMakeUnary(OPASSIGN, res->u.h.type, res, dst2, TupInsertListAfter, (*pstk)->tail);
    }
    if ((*pstk)->pre != 0)
        RdrInsertPrelist(*pstk);
    if ((*pstk)->post != 0)
        RdrAppendPostList(*pstk);
    (*pstk)->tail = TupMakeBranch(OPGOTO, 0, lblEnd, 0, 0, TupInsertListAfter, (*pstk)->tail);
    RdrTopStackDst(0);   // [not transcribed: the else-arm block is relinked here]
    (void)saved; (void)detached; (void)cmp2; (void)vol;
fixup:
    if (sub != 0) {
        TUPSTACK* p;
        TUPLE* tgt = RdrTopStackDst(*pstk);
        if (tgt == 0 || !IS_SYMLEAF(tgt) || SYMOF(tgt)->def == 0)
            ICE(0x1dac);
        for (p = *pstk;; p = p->next) {
            if (p == 0)
                ICE(0x1dbb);
            if (p->pre != 0 && p->pre->head->u.h.next == SYMOF(tgt)->def) {
                p = p->pre;
                break;
            }
            if (p->head->u.h.next == SYMOF(tgt)->def)
                break;
        }
        sub->u.h.next = SYMOF(tgt)->def;
        sub->u.ins.prev = SYMOF(tgt)->def->u.ins.prev;
        SYMOF(tgt)->def->u.ins.prev = sub;
        p->head->u.h.next = sub;
    }
}

// 10bd6a20 (regs: t eax)
unsigned char __fastcall RdrUnsafeQuestionArm(TUPLE* t)
{
    if (t != 0 && g_10d0d068 == 0) {
        if (TKBIT(t) & TK_LEAF_MASK) {
            if (MscUnsafeQuestionArmLeaf(t))
                return 1;
        } else {
            do {
                if (RdrUnsafeQuestionArm1(t))
                    return 1;
                t = t->u.ins.prev;
            } while (t != 0);
        }
    }
    return 0;
}

// 10bd6a70 (regs: t eax)
unsigned char __fastcall RdrUnsafeQuestionArm1(TUPLE* t)
{
    switch (t->u.h.kind) {
    case TK_INSTR:
    case TK_QUESTION:
        if (t->u.h.opcode == OPASSIGN || t->u.h.opcode == 0x2ad || t->u.h.opcode == 0x2ae)
            return 1;
        {
            TUPLE* l;
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next)
                if (MscUnsafeQuestionArmLeaf(l))
                    return 1;
            for (l = t->u.instr.src; l != 0; l = l->u.h.next)
                if (RdrUnsafeQuestionArm(l))
                    return 1;
        }
        break;
    case TK_MBINSTR: case TK_PRAGMA: case TK_ENTRY: case TK_EXIT: case TK_BLOCK: case TK_LABEL: case TK_SPLITPOINT:
        break;
    case TK_CALL: case TK_RETURN: case TK_BRANCH: case TK_INTRINSIC: case TK_SWITCH: case TK_EHINSTR: case TK_TUPLIST:
        return 1;
    default: __assume(0);
    }
    return 0;
}

// 10bd6b00: the OPTHUNK node: thunk body generated from the stack (jump table 10bd7384 by thunk kind)
void __fastcall RdrOpThunkX(TUPSTACK** pstk, int depth, FUNC* f)
{
    TUPSTACK* s = *pstk;
    TUPLE* first;
    TUPLE* endMark;
    TUPLE* args = 0;
    TUPLE* thisReg;
    int kind;
    TUPSTACK* st[1];

    RD(f, 0xac) |= 0x2000;
    first = s->head->u.h.next;
    if (first != 0)
        first->u.ins.prev = 0;
    if (s->freeList != 0)
        TupFreeList(s->freeList);
    s->head->u.h.next = 0;
    s->tail = s->head;
    s->next = TupStackFree;
    kind = RD(first, 0x18);
    TupStackFree = s;
    TupFree(first);
    endMark = TupAlloc(TK_PRAGMA);
    endMark->u.h.opcode = 0x2f3;
    endMark->u.ins.line = 0;
    st[0] = 0;
    RdrGetTuples(f, st, endMark, depth, 0);
    TupFree(endMark);
    args = (TUPLE*)st[0];
    thisReg = Wvm_flag == 0 ? md_create_this(0) : WvmMdCreateParam(f, WvmThisName, 0);
    s = (TUPSTACK*)st[0];
    switch (kind) {
    case 1: {                                       // 10bd6bd2: this += adjust; goto target
        TUPLE* tgt = RdrPopArgSrc((TUPSTACK**)&st[0]);
        TUPLE* adj = RdrPopArgSrc((TUPSTACK**)&st[0]);
        TUPLE* sub = TupMakeBinary(OPSUB, thisReg->u.h.type, thisReg, adj, 0, 0, 0);
        TupMakeBranch(OPGOTO, 0, tgt, 0, 0, TupInsertListAfter, sub);
        RdrTupStackPush(&s, sub);
        *pstk = s;
        return;
    }
    case 4:
    case 6: {                                       // 10bd6c31: adjusted this via a vtable displacement
        TUPLE* c1 = RdrPopArgSrc((TUPSTACK**)&st[0]);
        TUPLE* a2;
        TUPLE* a3;
        TUPLE* a4;
        TUPLE* a5;
        TUPLE* vt;
        TUPLE* adj;
        TUPLE* ind;
        TUPLE* sum;
        u8 sh = 0xff;
        int vcall = 0;
        TupFree(c1);
        a2 = RdrPopArgSrc((TUPSTACK**)&st[0]);
        a3 = RdrPopArgSrc((TUPSTACK**)&st[0]);
        a4 = RdrPopArgSrc((TUPSTACK**)&st[0]);
        if (kind == 6) {
            a5 = RdrPopArgSrc((TUPSTACK**)&st[0]);
            a5->u.icon.value = -a5->u.icon.value;
        } else if (a4->u.icon.value != 0)
            ICE(0x1ec2);
        if (st[0] != 0) {
            TUPLE* p = RdrPopArgSrc((TUPSTACK**)&st[0]);
            u32 v = p->u.icon.value;
            int lg = 0;
            while ((v >>= 1) != 0)
                lg++;
            sh = (u8)(lg + 1);
            TupFree(p);
        }
        (void)adj; (void)vt; (void)ind; (void)sum; (void)a2; (void)a3; (void)vcall; (void)sh;
        // [not transcribed in detail: the this-adjust arithmetic (OPADD / OPCONVERT / OPINTRINSIC 0x6fe) and its
        // final OPGOTO / OPRET with the WVM variant]
        if (thisReg->u.h.kind != 1 && Wvm_flag == 0) {
            TUPLE* z = TupAlloc(TK_REG);
            z->u.h.opcode = OPREG;
            z->u.h.type = 0x1004;
            z->u.reg.sym = &RegSym[2];      // [I] the physical register this-holder
            TupMakeUnary(OPASSIGN, 0x1004, z, thisReg, TupInsertListAfter, 0);
        }
        TupMakeIndir(OPBASED, 0x3004, 0, 0, thisReg, 0, 0, sh);
        break;
    }
    case 3:
    case 5: {                                       // 10bd6f82: simple forwarding thunk (WVM: via the meta signature)
        TUPLE* tgt = RdrPopArgSrc((TUPSTACK**)&st[0]);
        TUPLE* disp;
        TUPLE* retv;
        if (tgt->u.h.kind != TK_SYM)
            tgt = 0;
        disp = RdrPopArgSrc((TUPSTACK**)&st[0]);
        (void)disp;
        if (Wvm_flag == 0) {
            TUPLE* sc = md_create_scratch_thunk_reg();
            TUPLE* ld = TupMakeUnary(OPASSIGN, sc->u.h.type, sc, thisReg, TupInsertListAfter, 0);
            RdrTupStackPush(&s, ld);
            TupMakeBranch(OPGOTO, 0, TupMakeIndir(OPBASED, 0x3004, 0, 0, sc, 0, 0, 0xff), 0, 0, TupInsertListAfter, s->tail);
            WvmUnsupportedCode |= 0x400;
        } else {
            // WVM: IMetaGetSigInfo on the target, then OPCALL with the parameter shuttle (0x14 flags)
            retv = TupMakeCall(OPCALL, 0x8000, 0, tgt, 0x14, TupInsertListAfter, s->tail);
            s->tail = retv;
        }
        *pstk = s;
        return;
    }
    default:
        ICE(0x1ec2);
    }
    *pstk = s;
}

// 10bd73a0: pops one argument: its source operand (regs: pstk eax)
TUPLE* __fastcall RdrPopArgSrc(TUPSTACK** pstk)
{
    TUPLE* t = RdrTupStackPop(pstk);
    TUPLE* v;

    if (t->u.h.opcode != OPARG && t->u.h.opcode != OPMBARG)
        TupFree(t->u.h.next);
    v = t->u.instr.src;
    t->u.instr.src = 0;
    v->u.leaf.lflags &= ~0x10;
    TupFree(t);
    return v;
}

// 10bd7420: && and ||
void __fastcall RdrShortCircuit(TUPSTACK** pstk, TUPLE* t, NODE* n)
{
    TUPSTACK* s = *pstk;

    if ((s->flags & 1) != 0) {
        u8 inv = s->flags & 2;
        if ((!inv && n->op == 0x1b) || (inv && n->op == 0x1c)) {
            TUPLE* bl = s->tail;
            TUPLE* lbl;
            TUPLE* last;
            if (bl->u.h.kind == TK_BRANCH) {
                if (t == 0)
                    lbl = TupMakeLabel(funcnewlabel(CurFunc));
                else
                    lbl = t;
            } else {
                do
                    bl = bl->u.ins.prev;
                while (bl->u.h.kind == TK_LABEL);
                lbl = bl->u.h.next;
                bl->u.h.next = 0;
                lbl->u.ins.prev = 0;
                if (t != 0) {
                    TupInsertListAfter(t, lbl);
                    lbl = t;
                }
            }
            last = bl;
            if (last->u.h.opcode != OPBRANCH || (*pstk)->post != 0)
                ICE(0x2117);
            TupInvertCBranch(last);
            TupReplaceBranchTarget(last, lbl, 0);
            TupInsertListAfter(last, (*pstk)->freeList);
            {
                TUPLE* l;
                TUPLE* b = 0;
                for (l = (*pstk)->freeList; l != 0; l = l->u.h.next)
                    b = l;
                (*pstk)->tail = b;
            }
            (*pstk)->freeList = lbl;
            (*pstk)->flags ^= 2;
        }
        if (s->pre != 0)
            RdrInsertPrelist(s);
    } else {
        u8 cc = RdrGetCondCode(pstk);
        TUPLE* cmp;
        TUPLE* br;
        RdrNoQuestion = 1;
        cmp = RdrTopStackDst(*pstk);
        RdrNoQuestion = 0;
        if (t == 0) {
            TUPLE* l = RdrNewLabelTuple(CurFunc);
            (*pstk)->freeList = l;
        } else
            (*pstk)->freeList = t;
        if ((*pstk)->pre != 0)
            RdrInsertPrelist(*pstk);
        if ((*pstk)->post != 0)
            RdrAppendPostList(*pstk);
        if (n->op == 0x1b) {
            cc = TupCCInverse[cc];
            (*pstk)->flags |= 2;
        } else
            (*pstk)->flags &= ~2;
        cmp->u.leaf.lflags2 &= 0xf;
        br = TupMakeBranch(OPBRANCH, cc, cmp->u.sym.u.sym->def->u.instr.src, cmp, cmp->u.sym.u.sym->def, TupInsertListAfter, (*pstk)->tail);
        (*pstk)->tail = br;
        (*pstk)->flags |= 1;
        RB(br, 0xb) = (RB(br, 0xb) & ~1) | (cmp->u.leaf.lflags & 1);
        cmp->u.leaf.lflags &= ~1;
        if (n->op == 0x1b)
            RB(br, 0xb) ^= 1;
    }
}

// 10bd7650: a bit-field read: shift and mask the loaded word (regs: s ecx, ty edx)
TUPLE* __fastcall RdrBitAccess(TUPSTACK* s, TY ty)
{
    int bits = (ty & 0xfff) * 8;
    int bitPos, bitSize;
    TUPLE* v;
    TUPLE* sh;
    TY wty = ty;

    if (Wvm_flag != 0 && (ty & 0xfff) < 4)
        bits = 0x20;
    bitSize = s->freeList->u.mem.pas == 0 ? 0 : 0;         // [I] placeholder: the field's size lives in the pending tuple
    bitPos = RD(s->freeList, 0x18);
    bitSize = RD(s->freeList->u.h.next, 0x18) ? 0 : 0;
    bitPos = RD(s->freeList, 0x18);
    bitSize = RD(*(TUPLE**)s->freeList, 0x18);
    s->flags &= ~4;
    if (Wvm_flag != 0 && (ty & 0xfff) < 4) {
        RdrTopStackDst(s);
        wty = (ty & 0xf004) | 4;
        s->tail = TupMakeTmpUnary(OPCONVERT, wty, RdrTopStackDst(s), TupInsertListAfter, s->tail);
    }
    v = RdrTopStackDst(s);
    if ((wty & 0xf000) == 0x1000) {                 // signed: shift left then arithmetic shift right
        TUPLE* c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = 0x1004;
        c->u.icon.value = (bits - bitSize) - bitPos;
        sh = TupMakeTmpBinary(OPSHL, wty, v, c, TupInsertListAfter, s->tail);
        s->tail = sh;
        v = sh->u.instr.dst;
        c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = 0x1004;
        c->u.icon.value = bits - bitSize;
        s->tail = TupMakeTmpBinary(OPSHR, wty, v, c, TupInsertListAfter, s->tail);
    } else {
        TUPLE* c;
        if (bitSize != 0) {
            TUPLE* sc = *(TUPLE**)s->freeList;
            sc->u.h.next = 0;
            sh = TupMakeTmpBinary(OPSHR, wty, v, (TUPLE*)sc, TupInsertListAfter, s->tail);
            s->tail = sh;
            v = sh->u.instr.dst;
        }
        c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = wty;
        c->u.icon.value = TupFixIval((unsigned __int64)(-1) >> (64 - bitPos), wty);
        s->tail = TupMakeTmpBinary(OPAND, wty, v, c, TupInsertListAfter, s->tail);
    }
    if ((s->freeList->u.h.next == 0 || (RB(*(TUPLE**)s->freeList, 0x14) & 0x10) == 0))
        TupFree(*(TUPLE**)s->freeList);
    if ((RB(s->freeList, 0x14) & 0x10) == 0)
        TupFree(s->freeList);
    s->freeList = 0;
    if (Wvm_flag != 0 && (ty & 0xfff) < (wty & 0xfff))
        s->tail = TupMakeTmpUnary(OPCONVERT, ty & 0xfff, s->tail->u.instr.dst, TupInsertListAfter, s->tail);
    return v;
}

// 10bd7880: assignment to a bit-field: read the word, mask in the new bits, write it back
void __fastcall RdrBitAssign(TUPSTACK** pstk, NODE* n)
{
    TY ty = n->ty;
    TUPSTACK* sv;
    TUPLE* lv;
    TUPLE* val;
    TUPLE* a;
    TUPLE* b;
    TUPLE* masked;
    TUPLE* shifted;
    int bitSize, bitPos;
    int constZero = 0;
    TUPLE* t2;
    __int64 mask;

    RdrSwapTop2Inl(pstk);
    RdrTopStackHoistCalls((*pstk)->tail, *pstk);
    RdrSwapTop2Inl(pstk);
    lv = (*pstk)->freeList;
    (*pstk)->freeList = 0;
    bitPos = RD(lv, 0x18);
    bitSize = RD(*(TUPLE**)lv, 0x18);
    val = RdrRegenTupVal(*pstk);
    (*pstk)->flags &= ~4;
    RdrExtract(*pstk, ty, n->ty & 0xfff, n->ty2, n->f28);
    RdrTopStackMerge(pstk, &a, &b, 0);
    RdrAddCvts(&a, ty, &(*pstk)->tail);
    mask = 0xffffffffffffffffULL >> (0x40 - bitPos);
    (void)sv; (void)val; (void)t2; (void)masked; (void)shifted; (void)constZero;
    if (a->u.h.kind == TK_ICONST) {
        a->u.icon.value = TupFixIval((a->u.icon.value & mask) << bitPos, ty);
        if (a->u.icon.value == 0) {
            constZero = 1;
        }
    } else {
        TUPLE* c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = ty;
        c->u.icon.value = TupFixIval(mask, ty);
        masked = TupMakeTmpBinary(OPAND, ty, a, c, TupInsertListAfter, (*pstk)->tail);
        (*pstk)->tail = masked;
        a = masked->u.instr.dst;
        if (bitSize != 0) {
            TUPLE* sc = TupAlloc(TK_ICONST);
            sc->u.h.opcode = OPICONST;
            sc->u.h.type = 0x1004;
            sc->u.icon.value = bitSize;
            (*pstk)->tail = TupMakeTmpBinary(OPSHL, ty, a, sc, TupInsertListAfter, masked);
            a = (*pstk)->tail->u.instr.dst;
        }
    }
    {
        TUPLE* m = TupAlloc(TK_ICONST);
        m->u.h.opcode = OPICONST;
        m->u.h.type = ty;
        m->u.icon.value = TupFixIval(~(mask << bitSize), ty);
        t2 = TupMakeTmpBinary(OPAND, ty, b, m, TupInsertListAfter, (*pstk)->tail);
        b = t2->u.instr.dst;
    }
    if (!constZero)
        (*pstk)->tail = TupMakeTmpBinary(OPOR, ty, a, b, TupInsertListAfter, t2);
    else
        (*pstk)->tail = t2;
    RdrTupStackPush(pstk, 0);
    RdrSwapTop2Inl(pstk);
    RdrAssign(pstk, n);
    if (a->u.h.kind == TK_ICONST) {
        if (a->u.leaf.lflags & 0x10)
            a = TupCopy(a);
        if ((ty & 0xf000) == 0x1000)
            a->u.icon.value = a->u.icon.value << (0x40 - bitPos);
        a->u.icon.value = a->u.icon.value >> (0x40 - bitPos);
        RdrAppendTuple(*pstk, a);
        TupFree(*(TUPLE**)lv);
        TupFree(lv);
        (*pstk)->flags &= ~4;
        (*pstk)->freeList = 0;
        return;
    }
    (*pstk)->flags |= 4;
    (*pstk)->freeList = lv;
}

// 10bd7bf0: block assignment larger than 4095 bytes: a memcpy intrinsic (0xac) call
void __fastcall RdrMemcpy(TUPSTACK** pstk, NODE* n)
{
    TUPLE* dstv;
    TUPLE* srcv;
    TUPLE* sizeT;
    TUPLE* rd;
    TUPLE* rs;
    TUPLE* rn;
    TUPLE* call;
    TUPLE* lastSaved;
    TUPLE* top;
    u8 al1, al2;
    TUPSTACK* s;

    RdrUnextract(*pstk, &al1, &al2);
    dstv = RdrTopStackDst(*pstk);
    s = *pstk;
    rd = TupMakeTmpReg(0x1004);
    s->tail = TupMakeUnary(OPARG, 0x1004, rd, TupMakeIntConst(0x1004, 0), TupInsertListAfter, s->tail);
    rd->u.reg.sym->def = s->tail;
    RdrSwapTop2Inl(pstk);
    top = RdrRegenTupVal(*pstk);                       // [I] the source address
    srcv = RdrTopStackDst(*pstk);
    rs = TupMakeTmpReg(0x1004);
    (*pstk)->tail = TupMakeUnary(OPARG, 0x1004, rs, srcv, TupInsertListAfter, (*pstk)->tail);
    rs->u.reg.sym->def = (*pstk)->tail;
    RdrTopStackMerge(pstk, 0, 0, 1);
    sizeT = TupMakeIntConst(0x1004, g_10d40c38);
    rn = TupMakeTmpReg(0x1004);
    (*pstk)->tail = TupMakeUnary(OPARG, 0x1004, rn, sizeT, TupInsertListAfter, (*pstk)->tail);
    rn->u.reg.sym->def = (*pstk)->tail;
    {
        TUPLE* d = TupMakeTmpReg(dstv->u.h.type);
        (*pstk)->tail = TupMakeUnary(OPARG, dstv->u.h.type, d, dstv, TupInsertListAfter, (*pstk)->tail);
        d->u.reg.sym->def = (*pstk)->tail;
        (void)lastSaved;
    }
    call = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, 0, (*pstk)->tail->u.instr.dst, rd, rn->u.reg.sym->def->u.instr.dst, 0, 0xac,
                            TupInsertListAfter, (*pstk)->tail);
    TupAppendSrc(call, rd);
    TupAppendSrc(call, rs);
    (*pstk)->tail = MscProcessIntrinsic(CurFunc, call);
    RdrHoistTupStack(*pstk);
    TupInsertAfter((*pstk)->tail, top);
    {
        TUPLE* l = top;
        while (l->u.h.next != 0)
            l = l->u.h.next;
        (*pstk)->tail = l;
    }
    RdrExtract(*pstk, n->ty, g_10d40c38, n->f06, n->f28);
}

// 10bd8030: hoists the calls out of a tree (regs: t eax, s ecx)
void __fastcall RdrTopStackHoistCalls(TUPLE* t, TUPSTACK* s)
{
    while (TKBIT(t) & TK_LEAF_MASK) {
        if (!(TKBIT(t) & TK_SYMREF_MASK))
            return;
        t = SYMOF(t)->def;
        if (t == 0)
            return;
    }
    if (t->u.h.kind == TK_CALL) {
        SduHoistTuple(t);
        if (s->tail == t) {
            TUPLE* c = TupCopy(t->u.instr.dst);
            TupInsertListAfter(t, c);
            s->tail = t->u.h.next;
        } else {
            TUPLE* l;
            do {
                l = t;
                t = t->u.h.next;
            } while (t != 0);
            s->tail = l;
        }
    } else {
        TUPLE* a = t->u.instr.src;
        while (a != 0) {
            TUPLE* nx = a->u.h.next;
            if ((TKBIT(a) & TK_SYMREF_MASK) && SYMOF(a)->def != 0)
                RdrTopStackHoistCalls(SYMOF(a)->def, s);
            a = nx;
        }
    }
}

// 10bd80f0: a __declspec(thread) access: tls array base + tls index * 4 + offset
void __fastcall RdrTLSAccess(TUPSTACK* s)
{
    TY pt = TyPtrType;
    TUPLE* off;
    TUPLE* idx;
    TUPLE* addr;
    TUPLE* base;
    TUPLE* scaled;

    if ((RD(Module, 0x454) & 0x80) && Wvm_flag != 0) {
        libname("__tls_index", 2, 4);
        libname("__tls_array", 3, pt & 0xfff);
        return;
    }
    off = RdrTopStackDst(s);
    addr = s->tail;
    libname("__tls_index", 2, 4);
    idx = TupMakeUserVar(0);
    if (GenApplication == 0) {
        idx->u.leaf.lflags |= 0x80;
        SYMOF(idx)->fl5 |= 4;
        RdrAddCvts(&idx, pt, &addr);
        {
            TUPLE* c4 = TupAlloc(TK_ICONST);
            c4->u.h.opcode = OPICONST;
            c4->u.h.type = (u16)pt;
            c4->u.icon.value = TupFixIval(4, pt);
            addr = TupMakeTmpBinary(OPMUL, pt, idx, c4, TupInsertListAfter, addr);
        }
        scaled = addr->u.instr.dst;
        base = MdmGetTlsArrayBase(&addr);
        addr = TupMakeTmpBinary(OPADD, scaled->u.h.type, base, scaled, TupInsertListAfter, addr);
        base = addr->u.instr.dst;
    } else
        base = MdmGetTlsArrayBase(&addr);
    base = TupMakeIndir(OPBASED, pt, 0, 0, base, 0, 0, 0xff);
    base->u.leaf.lflags |= 0x80;
    s->tail = TupMakeTmpBinary(OPADD, base->u.h.type, base, off, TupInsertListAfter, addr);
}

// 10bd82a0: turns the top expression into a condition code (compares it with 0 if it is not a compare already)
u8 __fastcall RdrGetCondCode(TUPSTACK** pstk)
{
    TUPSTACK* s = *pstk;
    TUPLE* t;
    TUPLE* zero;
    TUPLE* a;
    TUPLE* b;
    TY ty, rt;

    if ((s->flags & 0x40) == 0) {
        t = s->tail;
        if ((TKBIT(t) & TK_LEAF_MASK) && !((TKBIT(t) & 6) && SYMOF(t)->kind == SK_TMP) && t->u.h.kind != TK_INDIR && t->u.ins.prev != 0)
            t = t->u.ins.prev;
        if ((t->u.h.iflags & 1) && t->u.h.opcode == OPASSIGN
            && (t->u.instr.src->u.h.kind != TK_REG || SYMOF(t->u.instr.src)->kind != SK_TMP || SYMOF(t->u.instr.src)->def == 0)
            && FromInlining == 0)
            warning(4, 0x2c2);
    }
    t = s->tail;
    if (t->u.h.iflags & 1)
        t = t->u.instr.dst;
    if (t != 0 && (TKBIT(t) & TK_LEAF_MASK) && t->u.h.type == 0x9000)
        return t->u.leaf.lflags2 >> 4;
    a = RdrTopStackDst(s);
    ty = a->u.h.type;
    if ((ty & 0xf000) == 0x5000) {
        zero = TupAlloc(TK_FCONST);
        zero->u.h.opcode = OPFCONST;
        zero->u.h.type = ty;
        memcpy(zero->u.fcon.value, &Flzero, 12);
    } else {
        zero = TupAlloc(TK_ICONST);
        zero->u.h.opcode = OPICONST;
        zero->u.h.type = 0x1004;
        zero->u.icon.value = 0;
        zero->u.h.iflags = (zero->u.h.iflags & 0x80) | (a->u.h.iflags & 0x7f);   // [I] bit-merge of the volatile bit
    }
    RdrAppendTuple(s, a);
    RdrTupStackPush(pstk, zero);
    RdrTopStackMerge(pstk, &a, &b, 0);
    rt = type_aryth(a->u.h.type, b->u.h.type);
    if ((TY_CLASS(a->u.h.type) == 3 || TY_CLASS(a->u.h.type) == 4) && (TY_CLASS(b->u.h.type) == 3 || TY_CLASS(b->u.h.type) == 4))
        rt = (rt & 0xfff) | 0x2000;
    else if (TY_CLASS(rt) == 3 || TY_CLASS(rt) == 4)
        rt = (rt & 0xfff) | 0x2000;
    RdrAddCvts(&a, rt, &(*pstk)->tail);
    RdrAddCvts(&b, rt, &(*pstk)->tail);
    // Rare case last: the original places ICE(0x1040) after the common path's return.
    if (((a->u.h.type ^ b->u.h.type) & 0xfff) == 0) {
        // TupMakeTmpCompare's real convention is stack-only (10bf5120), not the __fastcall in tuple.h.
        (*pstk)->tail = TupMakeTmpCompare(OPCMP, rt, a, b, TupInsertListAfter, (*pstk)->tail);
        RdrCheckBasedComp(a, b, 0);
        (*pstk)->tail->u.instr.dst->u.leaf.lflags2 = ((*pstk)->tail->u.instr.dst->u.leaf.lflags2 & 0xf) | 0x10;
        return 1;
    }
    ICE(0x1040);
}

// 10bd8530: the value of the top expression as a fresh operand, hoisting side effects out of it
// The original inlines TupInsertAfter(last,r) and TupUnlink here (cross-module LTCG).
static __forceinline void RdrInsertAfterInl(TUPLE* a, TUPLE* b)
{
    b->u.h.next = a->u.h.next;
    a->u.h.next = b;
    b->u.ins.prev = a;
    b->u.h.next->u.ins.prev = b;
}
TUPLE* __fastcall RdrRegenTupVal(TUPSTACK* s)
{
    TUPLE* top = s->tail;
    TUPLE* v = top;
    TUPLE* ins = 0;
    TUPLE* chk;

    if (!(TKBIT(top) & TK_LEAF_MASK)) {
        v = top->u.instr.dst;
        ins = top;
    }
    chk = v;
    if (v->u.h.kind == TK_INDIR)
        chk = v->u.mem.base;
    if ((TKBIT(chk) & TK_SYMREF_MASK) && SYMOF(chk)->def != 0) {
        TUPLE* first;
        TUPLE* last;
        TUPLE* r = SduReplicateDeftree(v, ins, &first, &last);
        TUPLE* l;
        TUPLE* sy;
        RdrInsertAfterInl(last, r);
        (void)l;
        sy = r->u.h.kind == TK_INDIR ? r->u.mem.base : r;
        if (SYMOF(sy)->kind == SK_TMP && SYMOF(sy)->def == 0) {
            if (TKBIT(s->tail) & TK_LEAF_MASK) {
                TUPLE* p = s->tail->u.ins.prev;
                s->tail = p;
                {
                    TupUnlink(s->tail);
                }
            }
            {
                TUPLE* nx = s->tail->u.h.next;
                s->tail->u.h.next = first;
                first->u.ins.prev = s->tail;
                if (nx) {
                    TUPLE* l = first;
                    while (l->u.h.next)
                        l = l->u.h.next;
                    l->u.h.next = nx;
                    nx->u.ins.prev = l;
                }
            }
            s->tail = r;
            return TupCopy(r);
        }
        return first;
    }
    if (chk->u.h.kind == TK_SYM && (SYMOF(chk)->fl7 & 2))
        goto copy;
    if (TupQuerySideEffectHelper(v, 1)) {
        TUPLE* saved = s->tail;
        SYM* sm;
        TUPLE* tv;
        TUPLE* a;
        if (!(TKBIT(saved) & TK_LEAF_MASK))
            saved = 0;
        else {
            s->tail = saved->u.ins.prev;
            if (saved->u.ins.prev != 0)
                saved->u.ins.prev->u.h.next = saved->u.h.next;
            if (saved->u.h.next != 0)
                saved->u.h.next->u.ins.prev = saved->u.ins.prev;
            saved->u.ins.prev = 0;
            saved->u.h.next = 0;
        }
        sm = SymMakeTmpReg(v->u.h.type);
        tv = TupAlloc(TK_SYM);
        tv->u.h.opcode = OPLOCAL;
        tv->u.h.type = v->u.h.type;
        tv->u.sym.u.sym = sm;
        if (TY_CLASS(v->u.h.type) == 6 || TY_CLASS(v->u.h.type) == 7)
            a = TupMakeMbUnary(OPMBASSIGN, v->u.h.type, tv, v, TupMakeIntConst(0x1004, v->u.h.type & 0xfff), TupInsertListAfter, s->tail);
        else
            a = TupMakeUnary(OPASSIGN, v->u.h.type, tv, v, TupInsertListAfter, s->tail);
        s->tail = a;
        if (saved != 0 && (saved->u.leaf.lflags & 0x10) == 0)
            TupFree(saved);
        v = tv;
    }
copy:
    return TupCopy(v);
}

// 10bd8780: the common arithmetic type of two types (a ax, b stack)
TY __fastcall type_aryth(TY a, TY b)
{
    u16 ca = TY_CLASS(a);
    u16 cb = TY_CLASS(b);

    if (ca == 3 || ca == 4) {
        if (cb == 3 || cb == 4) {
            if ((b & 0xfff) < (a & 0xfff))
                return (a & 0xfff) | 0x1000;
            a = (b & 0xfff) | 0x1000;
        }
    } else {
        if (cb == 3 || cb == 4)
            return b;
        if (((RD(CurFunc, 0x1c) >> 12) & 1) && ca == 5 && cb == 5)
            return 0x5008;
        if (a != b) {
            if (ca != 5) {
                if (cb != 5) {
                    u32 sa = a & 0xfff, sb = b & 0xfff;
                    if (sb < sa)
                        return a;
                    if (sb <= sa) {
                        if (ca == 2)
                            return a;
                        if ((RB(Module, 0x444) & 4) && sa == sb && ca != 6 && ca != 7)
                            return a;
                    }
                }
                return b;
            }
            if (cb == 5 && (a & 0xfff) < (b & 0xfff))
                return b;
        }
    }
    return a;
}

// 10bd88b0 (regs: s ecx, from ax)
void __fastcall RdrTopStackCvts(TUPSTACK* s, TY ty, TY flags, enum p1opcodes_e op)
{
    TUPLE* v;

    g_10d0d06c = 1;
    g_10d40c30 = ty;
    v = RdrTopStackDst(s);
    g_10d0d06c = 0;
    if (((v->u.h.iflags & 0x80) == 0 && ((TKBIT(v) & 6) == 0 || (SYMOF(v)->fl6 & 0x40) == 0)) || (flags & 0x1000) != 0)
        RdrAddCvts(&v, ty, &s->tail);
    else {
        s->tail = TupMakeTmpUnary(0x28c, ty, v, TupInsertListAfter, s->tail);
        v = s->tail->u.instr.dst;
    }
    if ((v->u.leaf.lflags & 0x10) == 0)
        RdrAppendTuple(s, v);
}

// 10bd8970: inserts the conversions that take *pv to type ty (pv ecx, ty edx, where stack)
TUPLE* __fastcall RdrAddCvts(TUPLE** pv, TY ty, TUPLE** where)
{
    TUPLE* res = 0;
    TUPLE* v = *pv;
    TY vt;
    u32 cty, cvt;

    if ((TKBIT(v) & 0x380) != 0) {                      // a constant operand: fold
        TUPLE* c = const_cvt(v, ty, 0);
        if (c != 0) {
            *pv = c;
            return 0;
        }
    }
    if (TKBIT(v) & 0x7e) {
        if (v->u.leaf.lflags & 0x40)
            goto vol;
    } else if ((v->u.h.iflags & 1) && (TupHasVolatileSrc(v) || TupHasVolatileDst(v))) {
    vol:
        vt = (*pv)->u.h.type;
        if (TY_CLASS(vt) == 6 || TY_CLASS(vt) == 7) {
            TUPLE* sz = TupAlloc(TK_ICONST);
            sz->u.h.opcode = OPICONST;
            sz->u.h.type = 0x2004;
            sz->u.icon.value = vt & 0xfff;
            res = TupMakeTmpMbUnary(OPMBVOLATILEASSIGN, vt, *pv, sz, TupInsertListAfter, *where);
        } else
            res = TupMakeTmpUnary(OPVOLATILEASSIGN, vt, *pv, TupInsertListAfter, *where);
        *where = res;
        *pv = res->u.instr.dst;
    }
    v = *pv;
    vt = v->u.h.type;
    if (ty == vt)
        return 0;
    if ((RB(Module, 0x444) & 4) && (TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7 || TY_CLASS(vt) == 6 || TY_CLASS(vt) == 7)) {
        if (v->u.leaf.lflags & 0x10)
            *pv = TupCopy(v);
        (*pv)->u.h.type = ty;
        if (TKBIT(*pv) & 6)
            (*pv)->u.sym.u.sym = SymMakeEquiv((*pv)->u.sym.u.sym, ty, ty & 0xfff, 0);
        return 0;
    }
    cty = TY_CLASS(ty);
    cvt = TY_CLASS(vt);
    if (cty == 5 || cty == 0xd || cty == 0xe || cty == 0xf) {            // to float
        if (cvt == 5 || cvt == 0xd || cvt == 0xe || cvt == 0xf) {
            if (((vt ^ ty) & 0xfff) == 0)
                return res;
            *where = TupMakeTmpUnary(OPCONVERT, ty, *pv, TupInsertListAfter, *where);
            *pv = (*where)->u.instr.dst;
            return *where;
        }
        if ((vt & 0xfff) < 4) {
            res = TupMakeTmpUnary(OPCONVERT, 0x1004, *pv, TupInsertListAfter, *where);
            *where = res;
            *pv = res->u.instr.dst;
        }
        *where = TupMakeTmpUnary(OPCONVERT, ty, *pv, TupInsertListAfter, *where);
        *pv = (*where)->u.instr.dst;
        return res != 0 ? res : *where;
    }
    if (cvt == 5) {                                                   // float to int
        TUPLE* c = TupMakeTmpUnary(OPCONVERT, vt, *pv, TupInsertListAfter, *where);
        *where = c;
        if ((*pv)->u.h.kind == TK_REG && (*pv)->u.reg.sym->kind == SK_TMP && (*pv)->u.reg.sym->def != 0
            && (*pv)->u.reg.sym->def->u.h.opcode == OPPAREN && (RB(Module, 0x444) & 4) == 0) {
            TUPLE* pd = (*pv)->u.reg.sym->def;
            TupReplaceSrc(c, c->u.instr.src, pd->u.instr.src);
            TupUnlink(pd);
            TupFree(pd);
        }
        *pv = c->u.instr.dst;
        return c;
    }
    if ((*pv)->u.h.kind == TK_REG && (*pv)->u.reg.sym->kind == SK_TMP && (*pv)->u.reg.sym->def != 0
        && (*pv)->u.reg.sym->def->u.h.opcode == OPCONVERT) {
        TUPLE* cd = (*pv)->u.reg.sym->def;
        TY st = cd->u.instr.src->u.h.type;
        if ((ty & 0xfff) <= (vt & 0xfff) && (ty & 0xfff) <= (st & 0xfff) && ((1 << TY_CLASS(st)) & 0x1e) && (st & 0xfff) < 5) {
            TUPLE* next = (*where)->u.ins.prev;
            if (((*pv)->u.leaf.lflags & 0x10) == 0)
                TupFree(*pv);
            *pv = TupCopy(cd->u.instr.src);
            (*pv)->u.leaf.lflags &= ~0x10;
            TupUnlink(cd);
            if (*where == cd)
                *where = next;
            SymFree(cd->u.instr.dst->u.reg.sym);
            TupFree(cd);
            goto narrow;
        }
        if ((st & 0xfff) <= (vt & 0xfff) && (cvt != 2 || (st & 0xf000) != 0x1000)
            && (((1 << cvt) & 0x1e) == 0 || (st & 0xf000) != 0x5000)
            && (Wvm_flag == 0 || (vt & 0xfff) != (st & 0xfff) || (vt & 0xfff) > 3 || ((cvt == 1) == ((st & 0xf000) == 0x1000)))) {
            SYM* sm;
            if (((*pv)->u.leaf.lflags & 0x10) == 0) {
                TupFree(*pv);
                *pv = cd->u.instr.dst;
            }
            SymFree(cd->u.instr.dst->u.reg.sym);
            sm = SymMakeTmpReg(ty);
            (*pv)->u.reg.sym = sm;
            SymSetSyDef(sm, cd);
            (*pv)->u.reg.reg = (*pv)->u.reg.sym;
            (*pv)->u.h.type = ty;
            cd->u.h.type = ty;
            cd->u.instr.dst->u.h.type = ty;
            return res;
        }
    }
narrow:
    {
        TY vt2 = (*pv)->u.h.type;
        u32 sv = vt2 & 0xfff, st = ty & 0xfff;
        TY via;
        if (st <= sv) {
            if (st < sv) {
                if (sv < 5 && MdmPutShorteningConverts() == 0)
                    goto widen;
            } else {
            widen:
                if (Wvm_flag == 0 || st != sv || st > 3 || (cty == 1) == ((vt2 & 0xf000) == 0x1000)) {
                    if ((*pv)->u.leaf.lflags & 0x10)
                        *pv = TupCopy(*pv);
                    (*pv)->u.h.type = ty;
                    if (TKBIT(*pv) & 6)
                        (*pv)->u.sym.u.sym = SymMakeEquiv((*pv)->u.sym.u.sym, ty, ty & 0xfff, 0);
                    return res;
                }
            }
        }
        if (st >= 5 && sv <= 3) {
            via = 0x1004;
            res = RdrAddCvts(pv, via, where);
        } else if (Wvm_flag != 0 && sv >= 5 && st <= 3) {
            via = (vt2 & 0xf000) != 0x1000 ? 0x2004 : 0x1004;
            res = RdrAddCvts(pv, via, where);
        }
        *where = TupMakeTmpUnary(OPCONVERT, ty, *pv, TupInsertListAfter, *where);
        *pv = (*where)->u.instr.dst;
        return res != 0 ? res : *where;
    }
}

// 10bd8fe0: drops the base component of an OPADD address (the first source) and replaces it by a 0 (regs: t eax)
void __fastcall RdrRemoveBaseComp(TUPLE* t)
{
    TUPLE* b = t->u.instr.src->u.h.next;
    TUPLE* z;
    TY zty;

    if (IS_SYMLEAF(b) && SYMOF(b)->def != 0)
        SduRemoveNoEffectDef(b);
    else if (b->u.h.kind == TK_INDIR
             && (b->u.mem.base == 0 || (IS_SYMLEAF(b->u.mem.base) && SYMOF(b->u.mem.base)->def != 0))
             && (b->u.mem.index == 0 || (IS_SYMLEAF(b->u.mem.index) && SYMOF(b->u.mem.index)->def != 0)))
        SduRemoveNoEffectDef(b->u.mem.base);
    zty = (t->u.instr.src->u.h.next->u.h.type & 0xfff) | 0x1000;
    z = TupAlloc(TK_ICONST);
    z->u.h.opcode = OPICONST;
    z->u.h.type = zty;
    z->u.icon.value = TupFixIval(0, zty);
    TupReplaceSrc(t, t->u.instr.src->u.h.next, z);
}

// 10bd90a0 (regs: t eax, flag edx)
void __fastcall RdrCheckLongAddrAux(TUPLE* t, int flag)
{
    TUPLE* def;
    for (;;) {
        if (t->u.h.iflags & 1)
            t = t->u.instr.dst;
        if (!(TKBIT(t) & TK_LEAF_MASK))
            return;
        if (!(TKBIT(t) & 6) || (def = SYMOF(t)->def) == 0)
            break;
        if (def->u.h.opcode == OPADD && (RB(SYMOF(t), 0x34) & 1)) {
            RdrRemoveBaseComp(def);
            *(u32*)((u8*)SYMOF(t) + 0x34) &= ~1u;
            flag = 1;
        }
        if (def->u.h.opcode != OPCONVERT) {
            if (def->u.h.opcode <= OPADD - 1 || def->u.h.opcode > OPSUB)
                return;
            RdrCheckLongAddrAux(def->u.instr.src, flag);
            t = *(TUPLE**)def->u.instr.src;   // [I] the second operand, Ghidra: **(iVar3 + 0x28)
        } else {
            t = def->u.instr.src;
        }
    }
    if (flag != 0 && t->u.h.kind == TK_SYM)
        *(u32*)((u8*)SYMOF(t) + 0x34) |= 1;
}

// 10bd9140: folds a constant operand to the type ty (v ecx, ty edx, where stack)
TUPLE* __fastcall const_cvt(TUPLE* v, TY ty, TUPLE* where)
{
    TY vt = v->u.h.type;
    TUPLE* nc;
    REALT r;

    if (((1 << TY_CLASS(ty)) & 0x1e) != 0 || TY_CLASS(ty) == 3 || TY_CLASS(ty) == 4) {
        // to an integer / pointer type
        int iv;
        int bad;
        if (((1 << TY_CLASS(vt)) & 0x1e) != 0 || TY_CLASS(vt) == 3 || TY_CLASS(vt) == 4) {
            v->u.icon.value = TupFixIval(v->u.icon.value, ty);
            v->u.h.type = ty;
            return v;
        }
        if ((ty & 0xfff) == 8)
            return 0;
        if ((ty & 0xf000) == 0x1000) {
            double d;
            bad = _FMget(&d, v->u.fcon.value);
            iv = (int)d;
        } else
            bad = _FMrt_u4((REALT*)v->u.fcon.value, (unsigned*)&iv);
        if (bad != 0 && FromInlining == 0)
            warning(2, 0x2f4);
        nc = TupMakeIntConst(ty, iv);
    } else if (((1 << TY_CLASS(vt)) & 0x1e) != 0) {
        // integer to float
        int iv;
        if ((vt & 0xfff) == 8)
            return 0;
        iv = (int)v->u.icon.value;
        if ((vt & 0xf000) == 0x1000)
            _FMputrt(&r, 4, (double)iv);
        else
            _FMu4_rt((unsigned*)&iv, &r);
        _FMrt_trunc(&r, ty & 0xfff);
        nc = TupMakeFloatConst(ty, r.w);
    } else {
        // float to float: only under a strict model
        if (RD(CurFunc, 0x1c) & 0x1000) {
            if (ty == vt)
                return v;
            if (RD(CurFunc, 0x1c) & 0x80)
                return 0;
            if (ty == 0x5004) {
                float f;
                if (_FMrt_r4((REALT*)v->u.fcon.value, &f) != 0 && FromInlining == 0)
                    warning(2, 0x2f4);
                _FMr4_rt(&f, (REALT*)v->u.fcon.value);
            } else {
                double d;
                if (_FMrt_r8((REALT*)v->u.fcon.value, &d) != 0 && FromInlining == 0)
                    warning(2, 0x2f4);
                _FMputrt((REALT*)v->u.fcon.value, 8, d);
            }
        }
        v->u.h.type = ty;
        return v;
    }
    if (where == 0)
        TupFree(v);
    else
        TupReplaceSrc(where, v, nc);
    nc->u.h.type = ty;
    return nc;
}

// 10bd9410
__declspec(noinline) TUPSTACK* __fastcall RdrNewTupStack(void)
{
    TUPSTACK* s = TupStackFree;

    if (s == 0) {
        TUPLE* t;
        s = (TUPSTACK*)getmem(7, 0x1c);
        t = TupAlloc(TK_BLOCK);
        t->u.h.opcode = OPBLOCK;
        t->u.ins.line = 0;
        s->tail = t;
        s->head = t;
        return s;
    }
    TupStackFree = s->next;
    *(u32*)((u8*)s + 0) = 0;
    *(u32*)((u8*)s + 0xc) = 0;
    *(u32*)((u8*)s + 0x10) = 0;
    *(u32*)((u8*)s + 0x14) = 0;
    *(u32*)((u8*)s + 0x18) = 0;
    s->tail = s->head;
    return s;
}

// 10bd9470 regs: v eax, stk ebx
void __fastcall RdrTupStackPush(TUPSTACK** pstk, TUPLE* v)
{
    TUPSTACK* s = RdrNewTupStack();
    TUPLE* a = s->tail;
    TUPLE* n = a->u.h.next;
    TUPLE* p;
    TUPLE* last;

    a->u.h.next = v;
    v->u.ins.prev = a;
    if (n) {
        last = v;
        for (p = v->u.h.next; p; p = p->u.h.next)
            last = p;
        last->u.h.next = n;
        n->u.ins.prev = last;
    }
    for (last = v; last->u.h.next; last = last->u.h.next) {}
    s->tail = last;
    s->next = *pstk;
    *pstk = s;
}

// 10bd94c0 regs: pstk eax
TUPLE* __fastcall RdrTupStackPop(TUPSTACK** pstk)
{
    TUPSTACK* s = *pstk;
    TUPLE* v = s->head->u.h.next;

    if (v != 0)
        v->u.ins.prev = 0;
    *pstk = s->next;
    if (s->freeList != 0)
        TupFreeList(s->freeList);
    s->head->u.h.next = 0;
    s->tail = s->head;
    s->next = TupStackFree;
    TupStackFree = s;
    return v;
}

// 10bd9510 regs: pstk edi
void __fastcall RdrTopStackMerge(TUPSTACK** pstk, TUPLE** a, TUPLE** b, int keepList)
{
    TUPSTACK* s;
    TUPLE* tail;
    TUPLE* fl;
    TUPSTACK* pre;
    TUPSTACK* old;
    TUPLE* oldHead;
    TUPLE* l;

    if (keepList == 0)
        *b = RdrTopStackDst(*pstk);
    s = *pstk;
    tail = s->tail;
    fl = s->pre;
    s->pre = 0;
    pre = s->post;
    s->post = 0;
    old = *pstk;
    oldHead = old->head->u.h.next;
    if (oldHead != 0)
        oldHead->u.ins.prev = 0;
    *pstk = old->next;
    if (old->freeList != 0)
        TupFreeList(old->freeList);
    old->head->u.h.next = 0;
    old->tail = old->head;
    old->next = TupStackFree;
    TupStackFree = old;
    if (keepList == 0)
        *a = RdrTopStackDst(*pstk);
    if ((*pstk)->pre == 0) {
        (*pstk)->pre = fl;
    } else if (fl != 0) {
        for (l = (*pstk)->pre; l->u.h.next != 0; l = l->u.h.next) {}
        l->u.h.next = fl;
    }
    if (pre != 0) {
        TUPSTACK* p = (TUPSTACK*)(*pstk)->post;
        (*pstk)->post = pre;
        if (p != 0) {
            TUPSTACK* last = pre;
            TUPSTACK* nx;
            while ((nx = last->next) != 0)
                last = nx;
            last->next = p;
        }
    }
    if (oldHead != 0) {
        TUPLE* at = (*pstk)->tail;
        TUPLE* e = oldHead;
        TupInsertAfter(at, oldHead);
        (void)e;
        (*pstk)->tail = tail;
    }
}

// 10bd9620
TUPLE* __fastcall RdrTopStackDst(TUPSTACK* s)
{
    TUPLE* t;
    TUPLE* v;
    TUPLE* a;
    TUPLE* b;
    TUPLE* first;
    TUPLE* last;
    TUPSTACK* sp = s;

    s->flags &= 0x5f;
    if (s->flags & 4) {
        RdrBitAccess(s, s->tail->u.h.type);
        return RdrTopStackDst(s);
    }
    t = s->tail;
    if (TKBIT(t) & TK_LEAF_MASK) {
        s->tail = t->u.ins.prev;
        t->u.ins.prev = 0;
        s->tail->u.h.next = 0;
        return t;
    }
    if ((s->flags & 1) || (RdrNoQuestion == 0 && t->u.h.opcode == OPCMP)) {
        TY qty = g_10d0d06c != 0 && ((1 << TY_CLASS(g_10d40c30)) & 0x1e) != 0 ? g_10d40c30 : 0x1004;
        RdrTupStackPush(&sp, TupMakeIntConst(qty, 1));
        RdrTupStackPush(&sp, TupMakeIntConst(qty, 0));
        g_10d0d06c = 0;
        RdrQuestionOp(&sp, 0, 0);
        if (sp != s)
            ICE(0x26ce);
        return RdrTopStackDst(s);
    }
    a = t->u.instr.dst;
    if (a->u.h.kind != 6) {                 // cl 14 TK_BRANCH
    fix:
        return RdrFixVolatileStore(t, 0);
    }
    b = a->u.instr.dst;
    if (b != 0 && !((TKBIT(b) & TK_SYMREF_MASK) && b->u.reg.sym->def != 0))
        goto fix;
    b = a->u.instr.src ? a->u.instr.src->u.h.next : 0;
    if (b != 0 && !((TKBIT(b) & TK_SYMREF_MASK) && b->u.reg.sym->def != 0))
        goto fix;
    v = SduReplicateDeftree(a->u.instr.dst, t, &first, &last);
    if (!((v->u.h.kind == TK_SYM && v->u.sym.u.sym->kind == SK_TMP && v->u.sym.u.sym->def == 0)
          || (v->u.h.kind == 6 && v->u.instr.dst->u.h.kind == TK_SYM   // cl 14 TK_BRANCH
              && v->u.instr.dst->u.sym.u.sym->kind == SK_TMP && v->u.instr.dst->u.sym.u.sym->def == 0))) {
        TupInsertListAfter(s->tail, first);
        s->tail = last;
        return v;
    }
    TupInsertListAfter(s->tail->u.ins.prev, first);
    return v;
}

// 10bd9830 regs: s esi, tail edi
__declspec(noinline) TUPLE* __fastcall RdrTupStackGen(TUPSTACK* s, TUPLE* tail)
{
    TUPLE* l;
    TUPLE* nt;

    if (s->flags & 0x20) {
        SduRemoveTree(s->tail);
        l = s->head;
        nt = 0;
        while (l != 0) {
            nt = l;
            l = l->u.h.next;
        }
        s->tail = nt;
    } else {
        s->tail = SduRemoveNoEffect(s->tail, 0);
    }
    if (s->head->u.h.next != 0) {
        nt = s->head->u.h.next;
        {
            TUPLE* old = tail->u.h.next;
            TUPLE* last = nt;
            tail->u.h.next = nt;
            nt->u.ins.prev = tail;
            if (old != 0) {
                for (last = nt->u.h.next; last->u.h.next != 0; last = last->u.h.next) {}
                last->u.h.next = old;
                old->u.ins.prev = last;
            }
        }
        l = s->tail;
        s->head->u.h.next = 0;
        s->tail = s->head;
        return l;
    }
    return tail;
}

// 10bd98b0 regs: s on the stack
void __fastcall RdrInsertPrelist(TUPSTACK* s)
{
    TUPLE* t = TupAlloc(TK_BLOCK);
    TUPLE* last = t;
    TUPSTACK* p;
    TUPSTACK* nx;

    t->u.h.opcode = OPBLOCK;
    t->u.ins.line = 0;
    for (p = s->pre; p != 0; p = nx) {
        nx = p->next;
        last = RdrTupStackGen(p, last);
        if (p->freeList != 0)
            TupFreeList(p->freeList);
        p->head->u.h.next = 0;
        p->tail = p->head;
        p->next = TupStackFree;
        TupStackFree = p;
    }
    if (t->u.h.next != 0) {
        if (s->head->u.h.next != 0) {
            TUPLE* n = last->u.h.next;
            TUPLE* p;
            TUPLE* lend = s->head->u.h.next;
            last->u.h.next = lend;
            lend->u.ins.prev = last;
            if (n) {
                for (p = lend->u.h.next; p; p = p->u.h.next)
                    lend = p;
                lend->u.h.next = n;
                n->u.ins.prev = lend;
            }
        } else
            s->tail = last;
        s->head->u.h.next = t->u.h.next;
        s->head->u.h.next->u.ins.prev = 0;
    }
    s->pre = 0;
    TupFree(t);
}

// 10bd9970 regs: s eax
void __fastcall RdrMergePrelists(TUPSTACK* s)
{
    TUPSTACK* first = s->pre;
    TUPLE* last = first->tail;
    TUPSTACK* p;
    TUPSTACK* nx;

    for (p = first->next; p != 0; p = nx) {
        nx = p->next;
        last = RdrTupStackGen(p, last);
        if (p->freeList != 0)
            TupFreeList(p->freeList);
        p->head->u.h.next = 0;
        p->tail = p->head;
        p->next = TupStackFree;
        TupStackFree = p;
    }
    first->tail = last;
    first->next = 0;
}

// 10bd99d0
void __fastcall RdrAppendPostList(TUPSTACK* s)
{
    TUPLE* last = s->tail;
    TUPSTACK* p;
    TUPSTACK* nx;

    for (p = s->post; p != 0; p = nx) {
        nx = p->next;
        last = RdrTupStackGen(p, last);
        if (p->freeList != 0)
            TupFreeList(p->freeList);
        p->head->u.h.next = 0;
        p->tail = p->head;
        p->next = TupStackFree;
        TupStackFree = p;
    }
    s->tail = last;
    s->post = 0;
}

// 10bd9a30: moves the stack's tuples into a fresh stack appended to its pre-list
void __fastcall RdrHoistTupStack(TUPSTACK* s)
{
    TUPSTACK** pp = &s->pre;
    TUPSTACK* n;
    TUPLE* t;

    while (*pp != 0)
        pp = &(*pp)->next;
    n = TupStackFree;
    if (n == 0) {
        unsigned size = TupKindSize[TK_BLOCK];
        n = (TUPSTACK*)getmem(7, 0x1c);
        t = TupSizeFreeList[size];
        if (t) {
            TupSizeFreeList[size] = t->u.h.next;
        } else if (size + 4 > 0x40 || (t = TupSizeFreeList[size + 4]) == 0) {
            t = getmem(0, size);
        } else {
            TupSizeFreeList[size + 4] = t->u.h.next;
        }
        memset(t, 0, size);
        t->u.h.kind = TK_BLOCK;
        t->u.h.opcode = OPBLOCK;
        t->u.ins.line = 0;
        n->tail = t;
        n->head = t;
    } else {
        TupStackFree = n->next;
        *(u32*)((u8*)n + 0) = 0;
        *(u32*)((u8*)n + 0xc) = 0;
        *(u32*)((u8*)n + 0x10) = 0;
        *(u32*)((u8*)n + 0x14) = 0;
        *(u32*)((u8*)n + 0x18) = 0;
        n->tail = n->head;
    }
    *pp = n;
    TupInsertAfter(n->head, s->head->u.h.next);
    n->tail = s->tail;
    s->head->u.h.next = 0;
    s->tail = s->head;
}

// 10bd9b30 regs: s eax, t esi
void __fastcall RdrPreHoistTuples(TUPSTACK* s, TUPLE* t)
{
    TUPSTACK* n = RdrNewTupStack();
    TUPLE* l;

    n->next = s->pre;
    s->pre = n;
    {
        TUPLE* head = n->head;
        TUPLE* old = head->u.h.next;
        TUPLE* last = t;
        head->u.h.next = t;
        t->u.ins.prev = head;
        if (old != 0) {
            for (last = t->u.h.next; last->u.h.next != 0; last = last->u.h.next) {}
            last->u.h.next = old;
            old->u.ins.prev = last;
        }
    }
    for (l = t; l->u.h.next != 0; l = l->u.h.next) {}
    n->tail = l;
}

// 10bd9b80
void __fastcall RdrFreePreList(TUPSTACK* s)
{
    TUPSTACK* p = s->pre;
    TUPSTACK* nx;

    if (p == 0)
        return;
    do {
        nx = p->next;
        TupFreeList(p->head->u.h.next);
        p->tail = 0;
        p->head->u.h.next = 0;
        if (p->freeList != 0)
            TupFreeList(p->freeList);
        p->head->u.h.next = 0;
        p->tail = p->head;
        p->next = TupStackFree;
        TupStackFree = p;
        p = nx;
    } while (p != 0);
    s->pre = 0;
}

// 10bd9bf0
void __fastcall RdrFreePostList(TUPSTACK* s)
{
    TUPSTACK* p = s->post;
    TUPSTACK* nx;

    if (p == 0)
        return;
    do {
        nx = p->next;
        TupFreeList(p->head->u.h.next);
        p->tail = 0;
        p->head->u.h.next = 0;
        if (p->freeList != 0)
            TupFreeList(p->freeList);
        p->head->u.h.next = 0;
        p->tail = p->head;
        p->next = TupStackFree;
        TupStackFree = p;
        p = nx;
    } while (p != 0);
    s->post = 0;
}

// 10bd9c60: a struct passed by value: copy it to a temp and pass its address (f ecx, call edx, size stack, n eax)
TUPLE* __fastcall RdrStrParam(FUNC* f, TUPLE* call, u32 size, NODE* n)
{
    TUPLE* addr;
    TUPLE* tmpAddr;
    TUPLE* asg;
    TUPLE* last = call;
    SYM* sm;

    addr = TupMakeUserAddr(
        (SSR*)newnametabwithname(0, (SSR**)f->symtab, 6, size, 1, 0, 4, 0, (n->flags6 & 0x2000) ? n->f28 : 0));
    SSR_FIELD(*(SSR**)addr->u.sym.u.sym, 0x37, u32) |= 0x100000;
    {   // TupMakeTmpReg(0x3004) inlined, with SymMakeTmpReg inlined (orig 10bd9c60)
        SYM* s = SymAlloc(SK_TMP);
        u32 tmpSize = 0x3004 & 0xfff;
        u32 v2;
        int k2 = 0;
        s->ty = 0x3004;
        s->size = tmpSize;
        s->kind = SK_TMP;
        s->base = s;
        v2 = tmpSize * 2 - 1;
        while ((v2 >>= 1) != 0)
            k2++;
        s->alignCode = (unsigned char)(k2 + 1);   // MscRestrictAlign(0x3004,k2+1) == k2+1
        tmpAddr = TupAlloc(TK_REG);
        tmpAddr->u.h.opcode = OPREG;
        tmpAddr->u.h.type = 0x3004;
        tmpAddr->u.reg.sym = s;
        tmpAddr->u.reg.reg = s;
    }
    asg = TupMakeUnary(OPARG, 0x3004, tmpAddr, addr, TupInsertListAfter, call->u.ins.prev);
    tmpAddr->u.reg.sym->def = asg;
    TupInsertAfterLeaf(call, 0, TupCopy(asg->u.instr.dst));
    call->u.instr.dst->u.h.type = 0x3004;
    sm = 0;
    (void)sm;
    {
        TUPLE* ind = TupMakeIndir(OPBASED, call->u.instr.dst->u.h.type, 0, 0, TupCopy(call->u.instr.dst), 0, 0, SYMOF(addr)->alignCode);
        {
            TUPLE* old = call->u.h.next;
            TUPLE* last = ind;
            call->u.h.next = ind;
            ind->u.ins.prev = call;
            if (old != 0) {
                for (last = ind->u.h.next; last->u.h.next != 0; last = last->u.h.next) {}
                last->u.h.next = old;
                old->u.ins.prev = last;
            }
        }
        return ind;
    }
}

// 10bd9dc0 regs: f eax. Links the OPBLKSTART/OPBLKEND pragmas of the function (-Zi) to the line-info blocks.
void __fastcall RdrSetLocBlk(FUNC* f)
{
    TUPLE* blk = *(TUPLE**)((u8*)f->lineInfo + 0x14);    // [I]
    TUPLE* cur = 0;
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
        switch (t->u.h.opcode) {
        case 0x2fa:
            if (((u8*)t)[0x1c] == 0) {
                blk = *(TUPLE**)((u8*)blk + 0x14);
                *(TUPLE**)((u8*)t + 0x24) = blk;
                *(TUPLE**)((u8*)blk + 0x10) = cur;
                cur = blk;
            }
            break;
        case 0x2fb:
            if (((u8*)t)[0x1c] == 0) {
                *(TUPLE**)((u8*)t + 0x24) = cur;
                cur = *(TUPLE**)((u8*)cur + 0x10);
            }
            break;
        }
    }
}

// 10bd9e10 regs: s edi, t on the stack
void __fastcall RdrAppendTuple(TUPSTACK* s, TUPLE* t)
{
    TUPLE* a = s->tail;
    TUPLE* n = a->u.h.next;
    TUPLE* p;
    TUPLE* last = t;
    a->u.h.next = t;
    t->u.ins.prev = a;
    if (n) {
        for (p = t->u.h.next; p; p = p->u.h.next)
            last = p;
        last->u.h.next = n;
        n->u.ins.prev = last;
    }
    s->tail = t;
}

// 10bd9e40: a < b ? .. as (a - b) ... : rewrites cmp(sub(x, y), 0) pairs into a subtract (pstk eax, t stack)
TUPLE* __fastcall RdrCmpToSub(TUPSTACK** pstk, TUPLE* t)
{
    TUPSTACK* s = *pstk;
    TUPLE* sub;
    TUPLE* cmp;

    if (Globopt_flag != 0 && FWvmSafe == 0 && Speed != 0 && s != 0 && s->head != 0
        && (sub = s->head->u.h.next, 1) && sub->u.h.next == 0 && sub != 0 && sub->u.h.kind == TK_ICONST
        && (s = s->next) != 0 && s->head != 0 && (cmp = s->head->u.h.next, cmp->u.h.next == 0) && cmp != 0
        && cmp->u.h.opcode == OPSUB && s->next != 0 && (s = s->next->head ? (TUPSTACK*)s->next->head->u.h.next : 0) != 0) {
        TUPLE* c = (TUPLE*)s;
        if (c->u.h.next == 0 && c->u.h.opcode == OPCMP) {
            if (TupCmpLeafs(c->u.instr.src, cmp->u.instr.src) == 0 && TupCmpLeafs(c->u.instr.src->u.h.next, cmp->u.instr.src->u.h.next) == 0
                && MscCmpToSubIsLegal(c, (unsigned char)(*((u8*)c->u.instr.dst + 0x15) >> 4), t)) {
                TY ty = c->u.h.type;
                TUPLE* nv = TupMakeTmpVar(ty);
                TUPLE* d = TupMakeBinary(OPSUB, ty, nv, c->u.instr.src, c->u.instr.src->u.h.next, 0, 0);
                RdrSwapTop2Inl(pstk);
                RdrTupStackPop(pstk);
                TupFree(cmp);
                RdrTupStackPush(pstk, TupCopy(d->u.instr.dst));
                RdrSwapTop2Inl(pstk);
                if ((c->u.h.type & 0xf000) == 0x2000) {
                    TY st = (ty & 0xfff) | 0x1000;
                    SYM* eq = SymMakeEquiv(SYMOF(d->u.instr.dst), st, ty & 0xfff, 0);
                    TUPLE* sy = TupMakeSym(OPLOCAL, st, eq);
                    TupReplaceSrc(c, c->u.instr.src, sy);
                    c->u.h.type = st;
                    ty = st;
                } else
                    TupReplaceSrc(c, c->u.instr.src, d->u.instr.dst);
                TupReplaceSrc(c, c->u.instr.src->u.h.next, TupMakeIntConst(ty, 0));
                return d;
            }
        }
    }
    return 0;
}

// 10bda060 regs: s eax, t on the stack. A parameter assigned from an OPARG of a still-untouched tmp: moves the
// pre-list's last stack into the main stream.
int __fastcall RdrFixupBrokenMbarg(TUPLE* call, TUPSTACK* s)
{
    TUPLE* a;

    for (a = call->u.instr.src; a != 0; a = a->u.h.next) {
        TUPLE* def = a->u.reg.sym->def;
        TUPLE* u;
        if (def->u.h.opcode == OPARG && (TKBIT(def->u.instr.src) & TK_SYMREF_MASK)
            && def->u.instr.src->u.reg.sym->kind == SK_TMP && def->u.instr.src->u.reg.sym->def == 0) {
            int hit = 0;
            for (u = def->u.ins.prev; u != 0; u = u->u.ins.prev)
                if ((u->u.h.iflags & 1) && TupFindDstSym(u, def->u.instr.src->u.reg.sym)) {
                    hit = 1;
                    break;
                }
            if (hit)
                continue;
            {
                TUPSTACK* p = s->pre;
                TUPSTACK* prev = 0;
                TUPSTACK* last = p;
                while (last->next != 0) {
                    prev = last;
                    last = last->next;
                }
                if (prev == 0)
                    s->pre = 0;
                else
                    prev->next = 0;
                {
                    TUPLE* n = last->head->u.h.next;
                    TUPLE* old = s->head->u.h.next;
                    TUPLE* p = n;
                    s->head->u.h.next = n;
                    n->u.ins.prev = s->head;
                    if (old) {
                        while (p->u.h.next)
                            p = p->u.h.next;
                        p->u.h.next = old;
                        old->u.ins.prev = p;
                    }
                }
            }
            return 1;
        }
    }
    return 0;
}

// 10bda130 regs: call eax
void __fastcall RdrFixupBrokenMballo(TUPSTACK* s)
{
    TUPLE* t;
    TUPLE* m;
    SYM* dstsym;

    for (t = s->tail->u.ins.prev; t != 0 && (t->u.h.kind != TK_INTRINSIC || t->u.intrin.intrin != 0xde); t = t->u.ins.prev) {}
    m = t;
    dstsym = t->u.instr.dst->u.reg.sym;
    for (t = t->u.ins.prev; t != 0 && (t->u.h.opcode != OPARG || (TKBIT(t->u.instr.src) & TK_SYMREF_MASK) == 0
                                       || t->u.instr.src->u.reg.sym != dstsym); t = t->u.ins.prev) {}
    SduMoveTreeBefore(t, m);
}

// 10bda1a0 regs: call eax
int __fastcall RdrIsFiberSafeCall(TUPLE* call)
{
    TUPLE* target = call->u.instr.src;
    SSR* s;
    u8 k2;

    if (target->u.h.kind != TK_CODEADDR)
        return 0;
    k2 = *(volatile u8*)&target->u.h.kind;
    if (k2 == TK_CODEADDR) {
        s = target->u.sym.u.ssr;
    } else {
        if (((1u << k2) & 0x1e) == 0)
            return 0;
        s = **(SSR***)((u8*)target->u.sym.u.sym + 8);
        if (s == 0 || (SSR_FIELD(s, 0x37, u32) & 0x400) == 0)
            return 0;
    }
    if (s != 0 && s->cls == 4) {
        u32 flags = SSR_FIELD(s, 0x37, u32);
        if ((flags & 0x4000) && (flags & 0x400) == 0 && (flags & 0x100000))
            return 1;
    }
    return 0;
}

