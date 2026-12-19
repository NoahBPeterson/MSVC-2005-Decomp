// c2.dll msil.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\msil.obj, source p2\wvm\msil.c): the MSIL (CIL) reader.
// Turns the CIL byte codes of a managed method into IL tuples. First draft: every function written from the Ghidra
// output and the disassembly, faithful in structure; not tuned for the byte match. Status: msil.md.
// Built as C, /O2 /Gr (__fastcall default), /GL + /LTCG.
#include "c2.h"

// ---- types (il.h) ---------------------------------------------------------------------------------------------

  
  
// offsets into FUNC not yet named in il.h: +0x08 is the FUNC's IL stream record (ex), see MSILBytesToTuples
#define FUNC_AT(f, off, type) (*(type*)((char*)(f) + (off)))
#define TUP_AT(t, off, type)  (*(type*)((char*)(t) + (off)))

// ---- msil.obj's own prototypes (for the c2.h "other modules" block, sorted by VA) ----

#define ICE_FILE C2_SRCDIR L"wvm\\msil.c"
// msil.obj calls _fatal_sz with the source line and the current function/module names; Nerrors is bumped
// inside fatal_sz, not here (codegen 4: statement spelling).
#define MSIL_ASSERT(e, line) do { if (!(e)) fatal_sz(line, CurFunc->entry->name, Module->name); } while (0)
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

/* end of local declarations */

// token -> value map of the module (Module+0x324: 0x400 buckets of {next, value, token}); 0 when absent
static void* MsilTokenMap(unsigned token)
{
    void*** tab = *(void****)((char*)Module + 0x324);
    void** e;
    if (tab)
        for (e = tab[token & 0x3ff]; e; e = (void**)e[0])
            if ((unsigned)e[2] == token)
                return e[1];
    return 0;
}

// shared: find the label of a CIL branch target in the sorted label list (msil.c line 0x798)
static __forceinline TUPLE* MsilFindLabel(LABELOFFSETLIST* l, unsigned offset)
{
    for (;; l = l->next) {
        C2_ASSERT(l != 0, 0x798);
        if (l->offset == offset)
            return l->label;
    }
}

// MSIL type words used below: 0x1004 int32, 0x2004 uint32?, 0x3004 pointer, 0x8000 void, class 5 = float
#define MTY_I4   0x1004
#define MTY_VOID 0x8000
#define MTY_MEMCLASS(t) (TY_CLASS(t) == 6 || TY_CLASS(t) == 7)    // struct / union: copied with OPMBASSIGN

// a fresh single-def temporary of type ty as an OPLOCAL leaf (kind 2) (SymMakeTmpReg inlined: SK_TMP, size, align)
static __forceinline TUPLE* MsilTmpLocal(TY ty)
{
    return TupMakeSym(OPLOCAL, ty, SymMakeTmpReg(ty));
}

// 10c8dc30
TUPLE* MSILLoweredBranch(unsigned long op, TUPLE* operand, TUPLE* where, unsigned int base, LABELOFFSETLIST* labels)
{
    int disp = TUP_AT(operand, 0x18, int);      // the branch displacement, an OPICONST
    TupFree(operand);
    return TupMakeBranch(op, 0, MsilFindLabel(labels, disp + base), 0, 0, TupInsertBefore, where);
}

// 10c8dc90 (stack frame 0x2038: alloca_probe)
TUPLE* MSILLoweredCall(unsigned long op, CILMETASCOPE* scope, TUPLE* operand, TUPLE* where, FUNC* f)
{
    CALLARG args[0x401];
    int isCalli = (op == 0x376);            // CALLI-like form: the operand is a symbol tuple, not a token
    unsigned token;
    TUPLE* target = 0;
    TUPLE* call;
    CALLDESCR* d;
    unsigned* kinds;
    unsigned* sizes;
    unsigned size;
    int cls, nargs, hasThis;
    TY rty;
    unsigned flags;

    if (!isCalli) {
        token = TUP_AT(operand, 0x10, unsigned);
    } else {
        SYM* s;
        token = *(unsigned*)(*(char**)TUP_AT(operand, 0x18, SSR**) + 0x47);
        s = SymMakeUserVar(TUP_AT(operand, 0x18, SSR*));
        target = TupAlloc(TK_INDIR);                     // TupMakeIndir inlined: align 0 recomputes the log2 arg
        TUP_AT(target, 4, unsigned) = OPBASED;
        TUP_AT(target, 0xa, TY) = TyPtrType;
        TUP_AT(target, 0x24, SYM*) = s;
        TUP_AT(target, 0x28, int) = 0;
        TUP_AT(target, 0x1c, unsigned) = 5;
        TUP_AT(target, 0x20, unsigned char) = MscRestrictAlign(TyPtrType,
            log2(TY_SIZE(TyPtrType) ? 2 * TY_SIZE(TyPtrType) - 1 : 8) + 1);
    }
    IMetaGetCallSiteInfo(scope, token, (int)&flags, &cls, &size, (int)&nargs, (int)&hasThis, (int)&kinds, (int)&sizes, 0, 7);
    if (op == 1000) {                       // newobj: the constructor's "this" is not an argument
        nargs--;
        rty = 0x3004;
    } else if (cls == 7) {
        rty = 0x8000;
    } else {
        rty = p2type(cls, size);
    }
    C2_ASSERT(nargs <= 0x401, 0x196);
    call = TupMakeCall(op, rty, 0, target, (unsigned char)flags, TupInsertBefore, where);
    memset(args, 0, nargs * 8);
    d = TupGetCallDescr(0, TupEnterCallSignature((unsigned char)flags, rty, 0, nargs, args));
    TUP_AT(call, 0x34, CALLDESCR*) = d;
    if (!isCalli) {
        d->f8 = (int)WvmHashLookupToken(token);
    } else {
        d->f8 = **(int**)TUP_AT(operand, 0x18, int*);
        if ((TUP_AT(operand, 0x14, unsigned char) & 0x10) == 0)
            TupFree(operand);
    }
    return call;
}

// 10c8deb0
__declspec(noinline) TUPLE* MSILLoweredLoadStoreAddr(unsigned long op, TUPLE* operand, TUPLE* where)
{
    TUPLE* t;
    SYM* s;

    operand->u.h.kind = (operand->u.h.kind != TK_DATAADDR) * 4 + TK_SYM;
    s = operand->u.sym.u.sym;
    operand->u.h.type = s->ty;
    if ((*(unsigned*)((char*)s->base->ssr + 0x37) & 0x1f) == 0xc) {
        operand->u.h.iflags |= 0x80;
        s->fl6 |= 0x40;
    }
    t = TupMakeUnaryNoDst(op, operand->u.h.type, operand, TupInsertBefore, where);
    t->u.h.iflags &= 0x7f;
    return t;
}

// 10c8df10: switch from a count + case list: emits the OPSWITCH of 'count' and one jmp per case
// tuple.obj helpers inlined into this caller by the original's LTCG (kept here, in-region).
static __forceinline TUPLE* SwTupAlloc(unsigned char kind)
{
    unsigned size = TupKindSize[kind];
    TUPLE* t = TupSizeFreeList[size];
    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
    } else if (size + 4 > 0x40 || (t = TupSizeFreeList[size + 4]) == 0) {
        t = (TUPLE*)getmem(0, size);
        t->u.h.kind = kind;
        return t;
    } else {
        TupSizeFreeList[size + 4] = t->u.h.next;
    }
    memset(t, 0, size);
    t->u.h.kind = kind;
    return t;
}
static __forceinline TUPLE* SwUseLeaf(TUPLE* l)
{
    if (TKBIT(l) & TK_LEAF_MASK) {
        if (l->u.leaf.lflags & 0x10)
            l = TupCopy(l);
        l->u.leaf.lflags |= 0x10;
    }
    return l;
}
static __forceinline void SwAddToBranchList(TUPLE* label, TUPLE* br)
{
    TUPLE* n = SwTupAlloc(TK_BRLIST);
    n->u.brl.tup = br;
    if (!label->u.label.refs)
        label->u.label.refs = n;
    else
        label->u.label.refs->u.brl.tail->u.h.next = n;
    label->u.label.refs->u.brl.tail = n;
    label->u.ins.x24.label->refCount++;
}
static __forceinline void SwInsertBefore(TUPLE* a, TUPLE* b)
{
    b->u.ins.prev = a->u.ins.prev;
    a->u.ins.prev = b;
    b->u.h.next = a;
    b->u.ins.prev->u.h.next = b;
}
static __forceinline TUPLE* SwMakeBranch(TUPLE* target, TUPLE* where)
{
    TUPLE* t = SwTupAlloc(TK_BRANCH);
    TUPLE* n;
    ((CCBITS*)&t->u.h.type)->cc = 0;
    t->u.h.iflags |= 1;
    t->u.h.opcode = 0x3c9;
    if (target->u.h.kind == TK_LABEL) {
        SwAddToBranchList(target, t);
        n = SwTupAlloc(TK_CODEADDR);
        n->u.h.opcode = OPINTERNAL;
        n->u.sym.u.ssr = (SSR*)target->u.ins.x24.label;
        target = n;
    }
    target = SwUseLeaf(target);
    t->u.instr.src = target;
    TupAppendSrcInstrMemRefRegs(t);
    SwInsertBefore(where, t);
    t->u.ins.line = LineOffset;
    return t;
}
static __forceinline TUPLE* SwMakeIntConst(TY ty, __int64 value)
{
    TUPLE* t = SwTupAlloc(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    t->u.icon.value = TupFixIval(value, ty);
    return t;
}
TUPLE* MSILLoweredSwitch(TUPLE* cases, TUPLE* where, FUNC* f, unsigned int base, LABELOFFSETLIST* labels)
{
    int n = 0;
    TUPLE* c;
    TUPLE* sw;

    for (c = cases; c; c = c->u.h.next)
        n++;
    sw = TupMakeUnaryNoDst(0x3c8, 0x8000, TupMakeIntConst(0x1004, n), TupInsertBefore, where);
    for (; n > 0; n--) {
        TUPLE* next = cases->u.h.next;
        int disp = TUP_AT(cases, 0x18, int);
        TUPLE* br;

        TupFree(cases);
        br = SwMakeBranch(MsilFindLabel(labels, base + disp), where);
        TupAppendSrc(br, SwMakeIntConst(0x1004, n));
        cases = next;
    }
    return sw;
}
// the operand-stack link of a CIL evaluation-stack entry (a leaf copy) is the leaf's +0x10 field
#define STK(t) TUP_AT(t, 0x10, TUPLE*)

// push the (copied) destination of 'instr' on the evaluation stack 'rest'
static TUPLE* MsilPush(TUPLE* instr, TUPLE* rest)
{
    TUPLE* c = TupCopy(instr->u.instr.dst);
    STK(c) = rest;
    return c;
}

// OPARG (0x28a): the value of 't' in a fresh temporary
static TUPLE* MsilArg(TUPLE* t, TUPLE* where)
{
    return TupMakeTmpUnary(OPARG, t->u.h.type, t, TupInsertBefore, where)->u.instr.dst;
}

// OPMBARG (0x29d): a struct/union value in a fresh temporary, size from the type
static TUPLE* MsilArgMb(TUPLE* t, TUPLE* where)
{
    return TupMakeTmpMbUnary(OPMBARG, t->u.h.type, t, TupMakeIntConst(0x1004, TY_SIZE(t->u.h.type)), TupInsertBefore, where)->u.instr.dst;
}

// intrinsic 'n' with result type ty into a fresh temporary
static TUPLE* MsilIntrin(TY ty, int n, TUPLE* s1, TUPLE* s2, TUPLE* s3, TUPLE* where)
{
    return TupMakeTmpIntrinsic(OPINTRINSIC, ty, s1, s2, s3, 0, (unsigned short)n, TupInsertBefore, where);
}

// mark the destination temporary of 'instr' volatile (iflags 0x80 and its SYM's fl6 0x40)
static void MsilMarkVolatile(TUPLE* leaf)
{
    leaf->u.h.iflags |= 0x80;
    leaf->u.reg.sym->fl6 |= 0x40;
}

// a SYM holding a plain 4-byte int temporary, as SymAlloc(SK_TMP) inlined (ty 0x1004, size 4)
#define MsilIntTmpLeaf() TupMakeTmpReg(0x1004)

// 10c8e200 (the stack-slot variables: stack = CIL evaluation stack top (list through leaf+0x10), where = insertion point)
void MSILBytesToTuples(CILMETASCOPE* scope, FUNC* f, unsigned char* code, unsigned int len, unsigned long nEh,
                       struct tagCOMEHMARKER* ehm, struct COMLINEINFO* lines, unsigned int nLines)
{
    COMEHMARKER* eh = (COMEHMARKER*)ehm;
    TUPLE* stack = 0;
    TUPLE* where;
    TUPLE* opnd;
    LABELOFFSETLIST* labels;
    LABELOFFSETLIST* nextLabel;
    TARGETFIXUPLIST* fix = 0;
    unsigned char unaligned = 0xff;
    int volatilePrefix = 0;
    int tryDepth = 0, pendingTry = 0, sawMkRefAny = 0;
    unsigned curOff = 0;
    unsigned initialLen = len;
    unsigned lastLine = 0;
    unsigned short* lastFile = (unsigned short*)0xffffffff;
    unsigned i;
    int anyKind3 = 0;

    labels = MSILBuildLabelOffsetList(scope, f, code, len);
    nextLabel = labels;
    if (nEh != 0) {
        // pick the EH flavour: kind 3 markers mean a catch-based (managed EH) function
        for (i = 0; i < nEh; i++)
            if (eh[i].t == (TUPLE*)3)
                anyKind3 = 1;
        if (!anyKind3)
            FUNC_AT(f, 0, SSR_FUNC*)->flags |= 0x1000;      // __try style EH
        else
            f->flags |= 0x8100000;
    } else {
        FUNC_AT(f, 0, SSR_FUNC*)->flags |= 0x1000;
    }
    where = FUNC_AT(FUNC_AT(FUNC_AT(FUNC_AT(f, 8, char*) + 4, 0, char*) + 0x20, 0, char*) + 0x10, 0, TUPLE*);
    where = TUP_AT(where, 0x10, TUPLE*);
    CurFunc = f;
    for (;;) {
        // EH markers whose offset has been reached become tuples in the stream
        for (; nEh != 0 && eh->offset <= (int)(initialLen - len); eh++, nEh--) {
            if (!(*(unsigned*)((char*)FUNC_AT(f, 0, SSR_FUNC*) + 0x20) & 0x1000) && eh->t->u.h.opcode != 0x312)
                TUP_AT(eh->t, 0x30, void*) = getmem(0, 0x18);
            switch (eh->t->u.h.opcode) {
            case 0x2cf: case 0x2df:
                tryDepth++;
                break;
            case 0x2d0: case 0x2e1:
                tryDepth--;
                break;
            case 0x2e0:
                if (pendingTry > 0) {
                    TUPLE* p = TupMakePragma(0x313);
                    pendingTry--;
                    p->u.ins.line = 0;
                    TupInsertBefore(where, p);
                }
                *TUP_AT(eh->t, 0x30, void**) = 0;
                TUP_AT(TUP_AT(eh->t, 0x30, char*), 4, void*) = MSILMakeTokenSym((CILMETASCOPE*)scope, eh->token, IMetaIsMethodToken(scope, eh->token));
                break;
            case 0x2ea:
                if (!MSILLowered) {
                    SYM* s = SymMakeTmpReg(0x1004);
                    TUPLE* r = TupMakeReg(OPREG, 0x1004, s, s);
                    s->fl5 |= 0;
                    TupAppendTmpregDst(eh->t, r);
                    stack = TupCopy(TUP_AT(eh->t, 0x2c, TUPLE*));
                    STK(stack) = 0;
                } else {
                    eh->t = TupMakeInstr(0x41b, 0x8000, TupInsertBefore, where);
                    continue;
                }
                break;
            case 0x312:
                pendingTry++;
                MSILHasTry = 1;
                break;
            }
            TupInsertBefore(where, eh->t);
        }
        if (len == 0) {
            // done: flag the function when a volatile prefix is found in the stream
            TUPLE* t;
            for (t = FUNC_AT(FUNC_AT(f, 8, char*), 0, TUPLE*)->u.h.next; t; t = t->u.h.next) {
                if ((t->u.h.iflags & 1) && TUP_AT(t, 0x2c, TUPLE*) && (TUP_AT(TUP_AT(t, 0x2c, TUPLE*), 9, unsigned char) & 0x80)) {
                    f->flags2 |= 0x4000;
                    break;
                }
            }
            if (sawMkRefAny)
                MSILFixMkRefAny(f);
            return;
        }
        // label for this offset?
        if (nextLabel && curOff == nextLabel->offset) {
            TUPLE* p = where->u.ins.prev;     // the label goes before any trailing EH pseudo-ops
            while (p->u.h.kind == TK_EHINSTR) {
                int o = p->u.h.opcode;
                if (o == 0x2e1 || o == 0x2d0 || o == 0x2d1 || o == 0x2e6 || o == 0x2e7) break;
                p = p->u.ins.prev;
            }
            TupInsertAfter(p, nextLabel->label);
            nextLabel = nextLabel->next;
        }
        // line numbers
        for (; nLines != 0 && lines->offset == (int)curOff; lines++, nLines--) {
            if ((unsigned)lines->line == lastLine && lines->file == lastFile)
                continue;                           // same line of the same document
            // TODO(disasm 10c8e84a): a new document also gets a 0x10-byte file record (getmem(4, 0x10), name copied)
            lastFile = lines->file;
            LineNumber = lines->line ? LinSetLinenum(lines->line) : 0;
            LineOffset = (unsigned)LineNumber < (unsigned)f->baseLine + 0x10000u ? (unsigned short)(LineNumber - f->baseLine) : 0xffff;
            lastLine = (unsigned)lines->line;
        }
        {
            int op;
            int before = len;
            if (code[0] == 0xfe) {
                len -= 2;
                op = MsilOpTabFE[code[1]];
                code += 2;
            } else {
                len -= 1;
                op = MsilOpTab[code[0]];
                code += 1;
            }
            MSIL_ASSERT(op != 0x315, 0x301);
            opnd = MsilReadTab[op - 0x314] ? MsilReadTab[op - 0x314](scope, &code, &len) : 0;
            curOff += before - len;
            if (MSILLowered) {
                switch (op) {
                case 0x321: case 0x32e: case 0x337: case 0x338: case 0x339: case 0x33a: case 0x33b: case 0x33c:
                case 0x33d: case 0x33e: case 0x33f: case 0x340: case 0x341: case 0x342: case 0x343: case 0x344:
                case 0x345: case 0x346: case 0x347: case 0x348: case 0x349: case 0x35d: case 0x365: case 0x366:
                case 0x368: case 0x369: case 0x36a: case 0x36b: case 0x36c: case 0x36d: case 0x36e: case 0x36f:
                case 0x370: case 0x371: case 0x372: case 0x373: case 0x374: case 0x378: case 0x37c: case 0x37d:
                case 0x37e: case 0x37f: case 0x380: case 0x39c: case 0x39d: case 0x39e: case 0x39f: case 0x3a0:
                case 0x3a1: case 0x3a2: case 0x3a3: case 0x3a4: case 0x3a5: case 0x3a6: case 0x3a7: case 0x3a8:
                case 0x3a9: case 0x3aa: case 0x3ab: case 0x3ac: case 0x3ad: case 0x3ae: case 0x3af: case 0x3b0:
                case 0x3b1: case 0x3b2: case 0x3b3: case 0x3b4: case 0x3b5: case 0x3b6: case 0x3b7: case 0x3b8:
                case 0x3b9: case 0x3ba: case 0x3bb: case 0x3bc: case 0x3bd: case 0x3be: case 0x3bf: case 0x3c0:
                case 0x3c1: case 0x3c2: case 0x3c5: case 0x3c6: case 0x3c7: case 0x3ca: case 0x3cb: case 0x3ce:
                case 0x3cf: case 0x3d0: case 0x3d1: case 0x3d2: case 0x3d3: case 0x3d4: case 0x3d5: case 0x3d6:
                case 0x3d7: case 0x3d8: case 0x3d9: case 0x3da: case 0x3db: case 0x3de: case 0x3df: case 0x3e0:
                case 0x3e1: case 0x3e2: case 0x3e3: case 0x3e4: case 0x3e5: case 0x3f8: case 0x3ff: case 0x404:
                case 0x41a: case 0x452: TupMakeInstr(op, MTY_VOID, TupInsertBefore, where); break;
                case 0x322: case 0x323: case 0x324: case 0x325: case 0x326: case 0x327: case 0x328: case 0x329: case 0x32a: case 0x32b: case 0x32c: case 0x32d: case 0x32f: case 0x330: case 0x331: case 0x332: case 0x333: case 0x334: case 0x335: case 0x336: case 0x3f1: case 0x3f6: case 0x3f7: case 0x3f9:
                    MSILLoweredLoadStoreAddr(op, opnd, where); break;
                case 0x34a: case 0x34b: case 0x34c: case 0x34d: case 0x34e: case 0x34f: case 0x350: case 0x351:
                case 0x352: case 0x353: case 0x354: case 0x355: case 0x356: case 0x357: case 0x358: case 0x359:
                case 0x35a: case 0x3dc: case 0x3dd: case 0x3e6: case 0x3ea: case 0x3eb: case 0x3ec: case 0x3ed:
                case 0x3ee: case 0x3ef: case 0x3f0: case 0x3f2: case 0x3f3: case 0x3f4: case 0x3f5: case 0x3fd:
                case 0x3fe: case 0x400: case 0x405: case 0x462: TupMakeUnaryNoDst(op, opnd->u.h.type, opnd, TupInsertBefore, where)->u.h.iflags &= 0x7f; break;
                case 0x35b: case 0x3cc: case 0x3cd: case 0x3e7: case 0x3fa: case 0x3fb: case 0x3fc: TupMakeUnaryNoDst(op, opnd->u.h.type, opnd, TupInsertBefore, where)->u.h.iflags |= 0x80; break;
                case 0x375: case 0x376: case 0x377: case 0x379: case 0x3e8: MSILLoweredCall(op, scope, opnd, where, 0); break;
                case 0x37b: TupMakeInstr(0x37b, MTY_VOID, TupInsertBefore, where); break;
                case 0x381: case 0x399: MSILLoweredBranch(0x381, opnd, where, curOff, labels); break;
                case 0x382: case 0x39a: MSILLoweredBranch(0x382, opnd, where, curOff, labels); break;
                case 0x383: case 0x39b: MSILLoweredBranch(0x383, opnd, where, curOff, labels); break;
                case 0x384: case 0x38e: MSILLoweredBranch(0x384, opnd, where, curOff, labels); break;
                case 0x385: case 0x38f: MSILLoweredBranch(0x385, opnd, where, curOff, labels); break;
                case 0x386: case 0x390: MSILLoweredBranch(0x386, opnd, where, curOff, labels); break;
                case 0x387: case 0x391: MSILLoweredBranch(0x387, opnd, where, curOff, labels); break;
                case 0x388: case 0x392: MSILLoweredBranch(0x388, opnd, where, curOff, labels); break;
                case 0x389: case 0x394: MSILLoweredBranch(0x389, opnd, where, curOff, labels); break;
                case 0x38a: case 0x395: MSILLoweredBranch(0x38a, opnd, where, curOff, labels); break;
                case 0x38b: case 0x396: MSILLoweredBranch(0x38b, opnd, where, curOff, labels); break;
                case 0x38c: case 0x397: MSILLoweredBranch(0x38c, opnd, where, curOff, labels); break;
                case 0x38d: case 0x398: MSILLoweredBranch(0x38d, opnd, where, curOff, labels); break;
                case 0x3c8: MSILLoweredSwitch(opnd, where, f, curOff, labels); break;
                case 0x406: {
                    TUPLE* p = TupMakeInstr(0x2d6, MTY_VOID, TupInsertAfter, where);   // (hand-built, no operands)
                    TupInsertBefore(where, p);
                    break;
                }
                case 0x408: case 0x409:
                    if (tryDepth == 0) {
                        MSILLoweredBranch(0x408, opnd, where, curOff, labels);
                    } else {
                        TUPLE* b = MSILLoweredBranch(0x2c0, opnd, where, curOff, labels);
                        b->u.h.iflags |= 8;      // non-local branch
                    }
                    break;
                }
                goto after_op;
            }
            MSIL_ASSERT(op - 0x321u < 0xfa, 0x6c4);
            {
                unsigned char ty = MsilArgType[op];
                (void)ty;
                switch (op) {
                case 0x321: case 0x378: case 0x407: case 0x40a: case 0x40b: case 0x40c: case 0x40d: case 0x410:
                case 0x412: case 0x413: case 0x414: case 0x415: case 0x416: case 0x41a:
                    break;
                case 0x322: case 0x323: case 0x324: case 0x325: case 0x326: case 0x327:
                case 0x32f: case 0x330: case 0x331: case 0x332: case 0x333: case 0x334:
                    stack = MSILLoadSym(opnd, stack, where); break;
                case 0x328: case 0x329: case 0x32a: case 0x32b: case 0x32c: case 0x32d: case 0x335: case 0x336:
                    stack = MSILStoreSym(opnd, stack, where); break;
                case 0x32e:
                    stack = MSILLocAlloc(stack, where);
                    f->flags |= 0x200;
                    break;
                case 0x337: case 0x33d: case 0x340: case 0x338: case 0x33f: case 0x339: case 0x33c:
                case 0x33a: case 0x33b: case 0x33e: case 0x341: {
                    int widen = (op == 0x337 || op == 0x338 || op == 0x33e || op == 0x33f);
                    stack = MSILAddrToIndir(stack, (unsigned short)ty, &unaligned, &volatilePrefix, where);
                    if (widen)
                        stack = MSILLengthenOpr(stack, where);
                    if (op == 0x341)
                        stack->u.h.iflags |= 0x80;
                    break;
                }
                case 0x342: case 0x343: case 0x344: case 0x345: case 0x346: case 0x347: case 0x348: case 0x349:
                    stack = MSILStoreIndir(stack, (unsigned short)ty, 0, &unaligned, &volatilePrefix, op == 0x347);
                    break;
                case 0x34b: stack = MSILLoadVirtFunc(opnd, stack, where); break;
                case 0x35b: stack = MSILLoadStr(opnd, stack, where); break;
                case 0x35d: stack = MSILLoadNull(stack); break;
                case 0x365: stack = MSILCpblk(stack, where, &unaligned, &volatilePrefix); break;
                case 0x366: stack = MSILInitblk(stack, where, &unaligned, &volatilePrefix); break;
                case 0x368: case 0x369: case 0x36a: case 0x36b: case 0x36c: case 0x36d: case 0x36e: case 0x36f:
                case 0x370: case 0x371: case 0x372: case 0x373: case 0x374: case 0x3be: case 0x3bf: case 0x3c0:
                    stack = MSILBinaryOp(stack, op, where, op >= 0x36a && op <= 0x36e && 0, 0); break;
                case 0x375: case 0x376: case 0x377:
                    stack = op == 0x375 ? MSILCall(scope, stack, opnd, where, 0, 0, 0, f, 1)
                          : op == 0x376 ? MSILCall(scope, stack, opnd, where, 1, 0, 0, f, -1)
                                        : MSILCall(scope, stack, opnd, where, 0, 1, 0, f, 2);
                    break;
                case 0x379: TupMakeBranch(0x2c0, 0, MsilFindLabel(labels, curOff + opnd->u.icon.value), 0, 0, TupInsertBefore, where); break;
                case 0x37a:
                    stack = STK(stack);
                    TupMakeBranch(0x2c0, 0, MsilFindLabel(labels, curOff + opnd->u.icon.value), 0, 0, TupInsertBefore, where);
                    break;
                case 0x37b: stack = MSILReturn(stack, where, f); break;
                case 0x37c: stack = MSILCmp(stack, CC_EQ, where, 1, f); break;
                case 0x37d: stack = MSILCmp(stack, CC_GT, where, 0, f); break;
                case 0x37e: stack = MSILCmp(stack, CC_GT, where, 1, f); break;
                case 0x37f: stack = MSILCmp(stack, CC_LT, where, 1, f); break;
                case 0x380: stack = MSILCmp(stack, CC_LT, where, 0, f); break;
                case 0x381: case 0x399: case 0x408: case 0x409:
                    if (stack) {
                        MSIL_ASSERT(opnd->u.icon.value >= 0, 0x4a0);
                        MSILHandleNonEmptyStack(stack, curOff + (unsigned)opnd->u.icon.value, &fix, where);
                        stack = 0;
                    }
                    MSILBranch(opnd, where, curOff, labels);
                    break;
                case 0x382: case 0x39a: stack = MSILBoolBranch(stack, 1, opnd, where, curOff, labels, &fix); break;
                case 0x383: case 0x39b: stack = MSILBoolBranch(stack, 2, opnd, where, curOff, labels, &fix); break;
                case 0x384: case 0x38e: stack = MSILCondBranch(stack, 1, opnd, where, curOff, labels, &fix, 0); break;
                case 0x385: case 0x38f: stack = MSILCondBranch(stack, 2, opnd, where, curOff, labels, &fix, 0); break;
                case 0x386: case 0x390: stack = MSILCondBranch(stack, 4, opnd, where, curOff, labels, &fix, 0); break;
                case 0x387: case 0x391: stack = MSILCondBranch(stack, 5, opnd, where, curOff, labels, &fix, 0); break;
                case 0x388: case 0x392: stack = MSILCondBranch(stack, 3, opnd, where, curOff, labels, &fix, 0); break;
                case 0x389: case 0x394: stack = MSILCondBranch(stack, 6, opnd, where, curOff, labels, &fix, 1); break;
                case 0x38a: case 0x395: stack = MSILCondBranch(stack, 4, opnd, where, curOff, labels, &fix, 1); break;
                case 0x38b: case 0x396: stack = MSILCondBranch(stack, 5, opnd, where, curOff, labels, &fix, 1); break;
                case 0x38c: case 0x397: stack = MSILCondBranch(stack, 3, opnd, where, curOff, labels, &fix, 1); break;
                case 0x38d: case 0x398: stack = MSILCondBranch(stack, 2, opnd, where, curOff, labels, &fix, 0); break;
                case 0x39c: case 0x3a0: case 0x39d: case 0x3a6: case 0x39e: case 0x39f: case 0x3a1: case 0x3a2:
                case 0x3a3: case 0x3a4: case 0x3a5: case 0x3a7: case 0x3bd:
                    stack = MSILConv(stack, (unsigned short)ty, where, 0, 0, 0); break;
                case 0x3a8: stack = MSILCkfinite(stack, where); break;
                case 0x3a9: case 0x3aa: case 0x3ab: case 0x3ac: case 0x3ad: case 0x3ae: case 0x3af: case 0x3b0:
                case 0x3b1: case 0x3b2: case 0x3b3: case 0x3b4: case 0x3b5: case 0x3b6: case 0x3b7: case 0x3b8:
                case 0x3b9: case 0x3ba: case 0x3bb: case 0x3bc: {
                    // conv.ovf.*: operand widened to unsigned for the .un forms, then an overflow-checked convert
                    TUPLE* rest = STK(stack);
                    TUPLE* x = stack;
                    TUPLE* c;
                    if (op >= 0x3b3 && TY_CLASS(x->u.h.type) != 2) {
                        TUPLE* nx = TupMakeTmpUnary(OPCONVERT, (x->u.h.type & 0xfff) | 0x2000, x, TupInsertBefore, where);
                        (void)nx;
                        RdrAddCvts(&x, (TY)((x->u.h.type & 0xfff) | 0x2000), &STK(where));
                    }
                    c = TupMakeTmpUnary(OPOVCONVERT, (TY)ty, x, TupInsertBefore, where);
                    stack = MsilPush(c, rest);
                    break;
                }
                case 0x3c1: case 0x3c2: stack = MSILUnaryOp(stack, op, where, 0, 0); break;
                case 0x3c5: case 0x3c6: case 0x3c7: stack = MSILShift(stack, op, where, op == 0x3c7); break;
                case 0x3c8: stack = MSILSwitch(where, opnd, stack, f, curOff, labels); break;
                case 0x3ca: stack = MSILDup(stack); break;
                case 0x3cb: stack = MSILPop(stack, where); break;
                case 0x3cc: stack = MSILCast(opnd, stack, where); break;
                case 0x3cd: stack = MSILIsInst(opnd, stack, where); break;
                case 0x3ce: stack = MSILLoadLen(stack, where); break;
                case 0x3cf: stack = MSILExceptSrc(stack, 0x2ef, where); break;
                case 0x3d0: {
                    TUPLE* x = TupMakeExcept(0x2f4, 0x8000);   // [I] opcode
                    TupInsertBefore(where, x);
                    break;
                }
                case 0x3d1: case 0x3d2: case 0x3d3: case 0x3d4: case 0x3d5: case 0x3d6: case 0x3d7: case 0x3d8:
                case 0x3d9: case 0x3da: case 0x3db:
                    stack = MSILLoadElem(stack, (unsigned short)ty, where, 0); break;
                case 0x3dc: {
                    TUPLE* rest = STK(STK(stack));
                    stack = MSILGenArrayElemAddress(STK(stack), stack, 0, where);
                    STK(stack) = rest;
                    break;
                }
                case 0x3de: case 0x3df: case 0x3e0: case 0x3e5: case 0x3e1: case 0x3e2: case 0x3e3: case 0x3e4:
                    stack = MSILStoreElem(stack, (unsigned short)ty, where, 0); break;
                case 0x3e7: stack = MSILNewArr(opnd, stack, where); break;
                case 0x3e8: stack = MSILNewObj(scope, opnd, stack, where, f); break;
                case 0x3ea: stack = MSILLoadToken(opnd, stack, where); break;
                case 0x3eb: stack = MSILLoadField(scope, opnd, stack, where); break;
                case 0x3ec: stack = MSILStoreField(scope, opnd, stack, where); break;
                case 0x3ed: stack = MSILLoadStaticField(scope, opnd, stack); break;
                case 0x3ee: stack = MSILStoreStaticField(scope, opnd, stack, where); break;
                case 0x3ef: {
                    TUPLE* rest = STK(stack);
                    stack = MSILGenFieldAddress(scope, opnd, stack, where, 0);
                    STK(stack) = rest;
                    break;
                }
                case 0x3f0:
                    opnd->u.h.kind = (opnd->u.h.kind != TK_SYM) * 2 + TK_DATAADDR;
                    // fall through
                case 0x34a: case 0x34c: case 0x34d: case 0x34e: case 0x34f: case 0x350: case 0x351: case 0x352:
                case 0x353: case 0x354: case 0x355: case 0x356: case 0x357: case 0x358: case 0x359: case 0x35a:
                case 0x35c: case 0x3f1: case 0x3f6: case 0x3f7: case 0x3f9:
                    STK(opnd) = stack;
                    stack = opnd;
                    break;
                case 0x3f2: stack = MSILLoadObj(scope, opnd, stack, where); break;
                case 0x3f3: stack = MSILCpObj(opnd, stack, where); break;
                case 0x3f4: stack = MSILStoreObj(opnd, stack, where); break;
                case 0x3f5: stack = MSILInitObj(opnd, stack, where); break;
                case 0x3f8: stack = MSILArglist(stack, where); break;
                case 0x3fa: stack = MSILBox(opnd, stack, where); break;
                case 0x3fb: stack = MSILUnbox(opnd, stack, where); break;
                case 0x3fd: stack = MSILMakeRefAny(opnd, stack, where); sawMkRefAny = 1; break;
                case 0x3fe: stack = MSILRefAnyVal(opnd, stack, where); break;
                case 0x3ff: stack = MSILRefAnyType(stack, where); break;
                case 0x400: stack = MSILSizeof(opnd, stack, where); break;
                case 0x404: volatilePrefix = 1; break;
                case 0x405: unaligned = TUP_AT(opnd, 0x18, unsigned char); TupFree(opnd); break;
                case 0x406: stack = MSILExceptSrc(stack, 0x2f0, where); break;
                case 0x40f: case 0x411: stack = STK(STK(stack)); break;
                default:
                    ICE(0x6c4);
                }
            }
        after_op:
            // stack-merge point: reconcile the stack with the temporaries recorded for this offset
            if (fix && curOff == fix->offset) {
                if (stack) {
                    TUPLE* tmp = fix->temps;
                    TUPLE* s = stack;
                    do {
                        if (s->u.h.kind != TK_SYM || s->u.sym.u.sym != tmp->u.sym.u.sym) {
                            if (MTY_MEMCLASS(tmp->u.h.type)) {
                                TUPLE* sz = TupMakeIntConst(0x1004, TY_SIZE(tmp->u.h.type));
                                TupMakeMbUnary(OPMBASSIGN, s->u.h.type, TupCopy(tmp), s, sz, TupInsertAfter, STK(where));
                            } else {
                                if (tmp->u.h.type != s->u.h.type) {
                                    TUPLE* cs = TupCopy(s);
                                    RdrAddCvts(&cs, tmp->u.h.type, &STK(where));
                                    STK(cs) = STK(s);
                                    s = cs;
                                }
                                TupMakeUnary(OPASSIGN, tmp->u.h.type, TupCopy(tmp), s, TupInsertAfter, STK(where));
                            }
                        }
                        s = STK(s);
                        tmp = STK(tmp);
                    } while (s);
                }
                stack = fix->temps;
                fix = fix->next;
            }
        }
    }
}

// 10c906c0: pre-pass over the CIL: a label for every branch/switch target
LABELOFFSETLIST* MSILBuildLabelOffsetList(CILMETASCOPE* scope, FUNC* f, unsigned char* code, unsigned int len)
{
    unsigned off = 0;
    LABELOFFSETLIST* list = 0;

    MSILInLabelScan = 1;
    while (len != 0) {
        unsigned before = len;
        int op;

        len--;
        if (*code == 0xfe) {
            unsigned char b = code[1];
            len--;
            C2_ASSERT(b <= 0x20, 0x722);
            op = MsilOpTabFE[b];
            code += 2;
        } else {
            op = MsilOpTab[*code];
            code += 1;
        }
        C2_ASSERT(op != 0x315, 0x728);
        switch (op) {
        case 0x381: case 0x382: case 0x383: case 0x384: case 0x385: case 0x386: case 0x387: case 0x388:
        case 0x389: case 0x38a: case 0x38b: case 0x38c: case 0x38d: case 0x408: {
            int disp = *(int*)code;
            code += 4;
            len -= 4;
            list = MSILAddLabelOffset(list, off + (before - len) + disp, f);
            break;
        }
        case 0x38e: case 0x38f: case 0x390: case 0x391: case 0x392: case 0x394: case 0x395: case 0x396:
        case 0x397: case 0x398: case 0x399: case 0x39a: case 0x39b: case 0x409: {
            signed char disp = *(signed char*)code;
            code += 1;
            len -= 1;
            list = MSILAddLabelOffset(list, off + (before - len) + disp, f);
            break;
        }
        case 0x3c8: {
            int n = *(int*)code;
            code += 4;
            len -= 4;
            for (; n != 0; n--) {
                int disp = *(int*)code;
                code += 4;
                len -= 4;
                list = MSILAddLabelOffset(list, off + (before - len) + disp, f);
            }
            break;
        }
        default:
            if (MsilReadTab[op - 0x314])
                MsilReadTab[op - 0x314](scope, &code, &len);
        }
        off += before - len;
    }
    MSILInLabelScan = 0;
    return list;
}

// 10c90920: insert (sorted, no duplicates) a label for 'offset'
LABELOFFSETLIST* MSILAddLabelOffset(LABELOFFSETLIST* list, unsigned int offset, FUNC* f)
{
    LABELOFFSETLIST** pp = &list;
    LABELOFFSETLIST* l;
    LABELOFFSETLIST* n;
    SSR* saved;
    SSR_LABEL* lab;

    for (l = list; l; l = l->next) {
        if (l->offset == offset)
            return list;
        if (l->offset > offset)
            break;
        pp = &l->next;
    }
    n = (LABELOFFSETLIST*)getmem(7, sizeof(LABELOFFSETLIST));
    n->offset = offset;
    saved = (SSR*)Symtab;
    Symtab = (SSR*)f->symtab;
    lab = newlabel();
    Symtab = (SSR*)saved;
    {
        unsigned size = 0x38;                    /* TupKindSize[TK_LABEL], folded by LTCG */
        TUPLE* t = TupSizeFreeList[size];
        if (t) {
            TupSizeFreeList[size] = t->u.h.next;
            memset(t, 0, size);
            goto label_init;
        } else if ((t = TupSizeFreeList[size + 4]) != 0) {
            TupSizeFreeList[size + 4] = t->u.h.next;
            memset(t, 0, size);
            goto label_init;
        } else {
            t = (TUPLE*)getmem(0, size);
        }
    label_init:
        t->u.h.kind = TK_LABEL;
        t->u.h.opcode = OPLABEL;
        lab->tuple = t;
        t->u.ins.line = 0;
        t->u.ins.x24.label = lab;
        n->label = t;
    }
    n->next = *pp;
    *pp = n;
    return list;
}

// 10c90a00: rewrite OPINTRINSIC 0x6f2 (mkrefany) uses so a typedref temporary is built in place
void MSILFixMkRefAny(FUNC* f)
{
    TUPLE* t = *(TUPLE**)(*(char**)(*(char**)((char*)f + 8)) + 0x1c);   // first tuple of the function [I]
    TUPLE* nextT;

    for (;;) {
        TUPLE* hit;
        TUPLE* use = 0;
        TUPLE* src;
        SYM* tmpSym;
        TUPLE* a;
        TUPLE* b;

        // find the next mkrefany intrinsic with a source
        for (;;) {
            hit = t;
            if (!hit)
                return;
            t = hit->u.h.next;
            if (hit->u.h.kind == TK_INTRINSIC && hit->u.intrin.intrin == 0x6f2 && hit->u.instr.dst)
                break;
        }
        src = hit->u.instr.dst;
        if ((TKBIT(src) & TK_SYMREF_MASK) && src->u.sym.u.sym->def) {
            use = TupFindUseSym(hit, src->u.sym.u.sym, 0);
            if (use->u.h.opcode != 0x29d) {
                src = use->u.instr.dst;
                if (t == use)
                    t = use->u.h.next;
            } else {
                use = 0;
            }
        }
        tmpSym = src->u.sym.u.sym;
        a = hit->u.instr.src->u.sym.u.sym->def;               // the defining instruction of the first source
        b = TUP_AT(a, 0x28, TUPLE*);
        if (!((TKBIT(b) & TK_SYMREF_MASK) && b->u.sym.u.sym->kind == SK_TMP && b->u.sym.u.sym->def == 0)) {
            TUPLE* r = TupAlloc(TK_SYM);
            r->u.reg.sym = SymMakeTmpReg(b->u.h.type);
            r->u.h.opcode = OPLOCAL;
            r->u.h.type = b->u.h.type;
            TupMakeUnary(OPASSIGN, r->u.h.type, r, b, TupInsertBefore, a);
        } else {
            TupCopy(b);
        }
        TupUnlink(a);
        TupFree(a);
        TupUnlink(hit);
        TupFree(hit);
        if (use) {
            TupUnlink(use);
            TupFree(use);
        }
        for (nextT = t; nextT; nextT = nextT->u.h.next) {
            TUPLE* s;
            if ((nextT->u.h.iflags & 1) && (s = TUP_AT(nextT, 0x28, TUPLE*)) && (TKBIT(s) & TK_SYMREF_MASK) &&
                s->u.sym.u.sym->kind == SK_TMP && s->u.sym.u.sym->def == 0 && (void*)s->u.sym.u.sym == (void*)tmpSym) {
                TUPLE* r = TupMakeTmpReg(0x6008);
                TUPLE* i1 = TupMakeTmpUnary(OPARG, 0x6008, TupMakeSymSimple(tmpSym), TupInsertBefore, nextT);
                TUPLE* i2 = TupMakeTmpUnary(OPARG, 0x6008, TupMakeSymSimple(tmpSym), TupInsertBefore, nextT);
                TUPLE* in = TupMakeIntrinsic(OPINTRINSIC, 0x6008, r, i1->u.instr.dst, i2->u.instr.dst, 0, 0, 0x6f2,
                                             TupInsertBefore, nextT);
                r->u.reg.sym->def = in;
                TupReplaceSrc(nextT, s, r);
            }
        }
    }
}

// 10c90ca0
TUPLE* MSILBinaryOp(TUPLE* stack, unsigned long op, TUPLE* where, int isUnsigned, int ovf)
{
    TUPLE* a = stack;
    TUPLE* b = STK(a);
    TUPLE* rest = STK(b);
    TY ta = a->u.h.type, tb = b->u.h.type;
    TY ty = type_aryth(ta, tb);
    TUPLE* t;
    TUPLE* r;

    if (isUnsigned)
        ty = (ty & 0xfff) | 0x2000;
    else if (TY_CLASS(ty) != 5)
        ty = (ty & 0xfff) | 0x1000;
    if (tb != ty)
        RdrAddCvts(&b, ty, &STK(where));
    if (ta != ty)
        RdrAddCvts(&a, ty, &STK(where));
    t = TupMakeTmpBinary(op, ty, b, a, TupInsertBefore, where);
    r = t->u.instr.dst;
    if (TY_CLASS(ty) == 5) {
        t = TupMakeTmpUnary(OPPAREN, ty, r, TupInsertBefore, where);
        r = t->u.instr.dst;
    }
    if (ovf) {
        t = TupMakeTmpUnary(OPOVCHECK, ty, r, TupInsertBefore, where);
        r = t->u.instr.dst;
    }
    r = TupCopy(r);
    STK(r) = rest;
    return r;
}

// 10c90dc0
TUPLE* MSILCondBranch(TUPLE* stack, unsigned char cc, TUPLE* operand, TUPLE* where, unsigned int base,
                      LABELOFFSETLIST* labels, TARGETFIXUPLIST** fix, int isUnsigned)
{
    TUPLE* a = stack;
    TUPLE* b = STK(a);
    TY ta = a->u.h.type, tb = b->u.h.type;
    TY ty;
    TUPLE* cmp;
    TUPLE* br;
    int disp;

    if (STK(b) != 0) {
        if (!(operand->u.icon.value >= 0))
            fatal_sz(1, "msil.c", 0x86d);
        MSILHandleNonEmptyStack(STK(b), base + (unsigned)operand->u.icon.value, fix, where);
    }
    ty = type_aryth(ta, tb);
    if (isUnsigned && TY_CLASS(ty) != 5)
        ty = (ty & 0xfff) | 0x2000;
    if (tb != ty)
        RdrAddCvts(&b, ty, &STK(where));
    if (ta != ty)
        RdrAddCvts(&a, ty, &STK(where));
    cmp = TupMakeTmpCompare(OPCMP, ty, b, a, TupInsertBefore, where);
    disp = (int)operand->u.icon.value;
    {
        unsigned target = base + disp;
        TupFree(operand);
        br = TupMakeBranch(OPBRANCH, cc, MsilFindLabel(labels, target), cmp->u.instr.dst, cmp, TupInsertBefore, where);
    }
    if (TY_CLASS(ty) == 5 && !isUnsigned)
        br->u.h.type |= 0x100;          // +0x0b bit 0: unordered-true
    {
        TUPLE* (* volatile copyStack)(TUPLE*) = MSILCopyStack;
        return copyStack(STK(STK(stack)));
    }
}

// 10c90f30
void MSILBranch(TUPLE* operand, TUPLE* where, unsigned int base, LABELOFFSETLIST* labels)
{
    int disp = operand->u.icon.value;
    TupFree(operand);
    TupMakeBranch(OPGOTO, 0, MsilFindLabel(labels, base + disp), 0, 0, TupInsertBefore, where);
}

// 10c90f90
TUPLE* MSILBoolBranch(TUPLE* stack, unsigned char cc, TUPLE* operand, TUPLE* where, unsigned int base,
                      LABELOFFSETLIST* labels, TARGETFIXUPLIST** fix)
{
    TY ty = stack->u.h.type;
    TUPLE* zero;
    TUPLE* cmp;
    int disp;

    if (STK(stack) != 0) {
        C2_ASSERT(operand->u.icon.value >= 0, 0x8ca);
        MSILHandleNonEmptyStack(STK(stack), base + (unsigned)operand->u.icon.value, fix, where);
    }
    zero = TupMakeIntConst(ty, 0);
    cmp = TupMakeTmpCompare(OPCMP, ty, stack, zero, TupInsertBefore, where);
    disp = operand->u.icon.value;
    {
        unsigned target = base + disp;
        TupFree(operand);
        TupMakeBranch(OPBRANCH, cc, MsilFindLabel(labels, target), cmp->u.instr.dst, cmp, TupInsertBefore, where);
    }
    {
        TUPLE* (* volatile copyStack)(TUPLE*) = MSILCopyStack;
        return copyStack(STK(stack));
    }
}

// 10c91090: the stack is not empty at a branch: make (once per target) temporaries for each entry and assign
TUPLE* MSILHandleNonEmptyStack(TUPLE* stack, unsigned int target, TARGETFIXUPLIST** fixes, TUPLE* where)
{
    TARGETFIXUPLIST* fx;
    TUPLE* temps = 0;
    TUPLE* last = 0;
    TUPLE* s;
    TUPLE* tmp;

    for (fx = *fixes; fx; fx = fx->next) {
        if (fx->offset == target) {
            temps = fx->temps;
            goto assign;
        }
        if (target <= fx->offset)
            break;
    }
    for (s = stack; s; s = STK(s)) {
        TY ty = s->u.h.type;
        SYM* sym = SymMakeTmpReg(ty);
        TUPLE* l = TupMakeSym(OPLOCAL, ty, sym);
        if (temps)
            STK(last) = l;
        else
            temps = l;
        last = l;
    }
    {
        TARGETFIXUPLIST* n = (TARGETFIXUPLIST*)getmem(7, sizeof(TARGETFIXUPLIST));
        TARGETFIXUPLIST** pp = fixes;
        n->offset = target;
        n->temps = temps;
        for (fx = *fixes; fx && fx->offset <= target; fx = fx->next)
            pp = &fx->next;
        n->next = *pp;
        *pp = n;
    }
assign:
    {
        TUPLE* before = STK(where);
        for (tmp = temps, s = stack; s; s = STK(s), tmp = STK(tmp)) {
            if (s->u.h.kind != TK_SYM || s->u.sym.u.sym != tmp->u.sym.u.sym) {
                TY ty = s->u.h.type;
                if (MTY_MEMCLASS(ty)) {
                    TUPLE* sz = TupAlloc(TK_ICONST);
                    sz->u.h.opcode = 0x275;
                    sz->u.h.type = 0x1004;
                    sz->u.icon.value = TY_SIZE(ty);
                    TupMakeMbUnary(OPMBASSIGN, s->u.h.type, TupCopy(tmp), s, sz, TupInsertAfter, before);
                } else {
                    if (tmp->u.h.type != ty) {
                        TUPLE* cs = TupCopy(s);
                        RdrAddCvts(&cs, tmp->u.h.type, &STK(where));
                        STK(cs) = STK(s);
                        s = cs;
                    }
                    if (s->u.h.iflags & 0x80) {
                        tmp->u.h.iflags |= 0x80;
                        tmp->u.sym.u.sym->fl6 |= 0x40;
                    }
                    TupMakeUnary(OPASSIGN, tmp->u.h.type, TupCopy(tmp), s, TupInsertAfter, before);
                }
            }
        }
    }
    return temps;
}

// 10c913a0
__declspec(noinline) TUPLE* MSILCopyStack(TUPLE* stack)
{
    TUPLE* head;
    TUPLE* tail;
    TUPLE* s;

    if (stack) {
        head = TupCopy(stack);
        tail = head;
        s = STK(stack);
        while (s) {
            TUPLE* c = TupCopy(s);
            STK(tail) = c;
            s = STK(s);
            tail = c;
        }
    } else {
        head = 0;
    }
    return head;
}

// 10c913e0: ceq/cgt/clt...: a 0/1 value from a compare
// LTCG inlines these small tuple.c constructors into this function in the original; tuple.c is external to the probe.
static __forceinline TUPLE* MsilCmpIConst(TY ty, __int64 value)
{
    TUPLE* t = TupAlloc(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    t->u.icon.value = value;                 /* TupFixIval(0/1, 0x1004) is the identity */
    return t;
}
static __forceinline TUPLE* MsilCmpSym(unsigned opcode, TY ty, SYM* sym)
{
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.sym.u.sym = sym;
    return t;
}
static __forceinline TUPLE* MsilCmpLabel(SSR_LABEL* s)
{
    TUPLE* t = TupAlloc(TK_LABEL);
    t->u.h.opcode = OPLABEL;
    t->u.ins.x24.label = s;
    s->tuple = t;
    t->u.ins.line = 0;
    return t;
}
TUPLE* MSILCmp(TUPLE* stack, unsigned char cc, TUPLE* where, int isUnsigned, FUNC* f)
{
    TUPLE* a = stack;
    TUPLE* b = STK(a);
    TUPLE* rest = STK(b);
    TY ta = a->u.h.type, tb = b->u.h.type;
    TY ty = type_aryth(ta, tb);
    TUPLE* cmp;
    TUPLE* res;
    TUPLE* s;
    TUPLE* tail = 0;
    TUPLE* newRest = rest;

    if (isUnsigned && TY_CLASS(ty) != 5)
        ty = (ty & 0xfff) | 0x2000;
    if (tb != ty)
        RdrAddCvts(&b, ty, &STK(where));
    if (ta != ty)
        RdrAddCvts(&a, ty, &STK(where));
    // what is left on the stack may read symbols the compare will not disturb; copy those to temporaries when
    // not lowered
    if (rest && !(Module->flags454 & 0x80)) {
        for (s = rest; s; s = STK(s)) {
            TUPLE* cur = s;
            if (((TKBIT(s) & TK_SYMREF_MASK) && s->u.sym.u.sym->def) ||
                (s->u.h.kind == TK_INDIR && (TKBIT(s->u.mem.base) & TK_SYMREF_MASK) && s->u.mem.base->u.sym.u.sym->def)) {
                TUPLE* l = MsilCmpSym(OPLOCAL, s->u.h.type, SymMakeTmpReg(s->u.h.type));
                TupMakeUnary(OPASSIGN, s->u.h.type, l, s, TupInsertBefore, where);
                cur = TupCopy(l);
                STK(cur) = STK(s);
                if (tail)
                    STK(tail) = cur;
                else
                    newRest = cur;
            }
            tail = cur;
            s = cur;
        }
    }
    cmp = TupMakeTmpCompare(OPCMP, ty, b, a, TupInsertBefore, where);
    if (!(Module->flags454 & 0x80)) {
        // branchy form: cc ? 1 : 0 through a temporary and two labels
        SSR* saved = (SSR*)Symtab;
        TUPLE *lTrue, *lEnd, *br;
        SYM* rs = SymMakeTmpReg(MTY_I4);
        TUPLE* r = MsilCmpSym(OPLOCAL, MTY_I4, rs);

        Symtab = (SSR*)f->symtab;
        lTrue = MsilCmpLabel(newlabel());
        Symtab = saved;
        TupInsertBefore(where, lTrue);
        Symtab = (SSR*)f->symtab;
        lEnd = MsilCmpLabel(newlabel());
        Symtab = saved;
        TupInsertBefore(where, lEnd);
        br = TupMakeBranch(OPBRANCH, cc, lTrue, cmp->u.instr.dst, cmp, TupInsertBefore, lTrue);
        if (TY_CLASS(ty) == 5 && !isUnsigned)
            br->u.h.type |= 0x100;
        TupMakeUnary(OPASSIGN, MTY_I4, TupCopy(r), MsilCmpIConst(MTY_I4, 0), TupInsertBefore, lTrue);
        TupMakeBranch(OPGOTO, 0, lEnd, 0, 0, TupInsertBefore, lTrue);
        TupMakeUnary(OPASSIGN, MTY_I4, TupCopy(r), MsilCmpIConst(MTY_I4, 1), TupInsertBefore, lEnd);
        res = TupCopy(r);
        STK(res) = newRest;
        return res;
    } else {
        SYM* rs = SymMakeTmpReg(MTY_I4);
        TUPLE* r = TupMakeTmpReg(MTY_I4);
        TUPLE* q = TupMakeQuestion(OPQUESTION, MTY_I4, r, cmp->u.instr.dst, MsilCmpIConst(MTY_I4, 1),
                                   MsilCmpIConst(MTY_I4, 0), cc, TupInsertBefore, where);
        (void)rs;
        r->u.reg.sym->def = q;
        res = TupCopy(r);
        STK(res) = newRest;
        return res;
    }
}

// 10c91820: call: pops the arguments (last first) into an OPCALL; pushes the result
TUPLE* MSILCall(CILMETASCOPE* scope, TUPLE* stack, TUPLE* operand, TUPLE* where, int isCalli, int a6, int first,
                FUNC* f, int vcall)
{
    unsigned token;
    unsigned flags;
    int cls, nargs;
    unsigned size;
    int hasThis;
    unsigned* kinds;
    unsigned* sizes;
    TY rty;
    TUPLE* result;
    TUPLE* call;
    TUPLE* target = operand;
    TUPLE* rest = stack;
    TUPLE* at;
    TUPLE* t;
    int i;

    if (!isCalli) {
        token = TUP_AT(operand, 0x10, unsigned);
    } else {
        token = *(unsigned*)(*(char**)TUP_AT(operand, 0x18, SSR**) + 0x47);
        target = stack;                                 // the function pointer is on top
        rest = STK(stack);
    }
    IMetaGetCallSiteInfo(scope, token, (int)&flags, &cls, &size, (int)&nargs, (int)&hasThis, (int)&kinds, (int)&sizes, 0, 7);
    if (cls == 7) {
        result = 0;
        rty = 0x8000;
    } else {
        rty = p2type(cls, size);
        result = TupMakeTmpReg(rty);
        if (cls == 0xc)
            MsilMarkVolatile(result);
    }
    call = TupMakeCall(OPCALL, rty, result, target, (unsigned char)flags, TupInsertBefore, where);
    if (a6)
        call->u.call.f3f |= 4;
    at = call;
    for (i = nargs - 1; i >= first; i--) {
        TUPLE* v = rest;
        TUPLE* nx;
        TUPLE* arg;
        TUPLE* c;
        TY ty;

        if (kinds[i] == 6) {
            if (sizes[i] == 0)
                sizes[i] = TY_SIZE(v->u.h.type);
            sizes[i] = (sizes[i] + 3) / 4 * 4;
        }
        ty = (flags & 0x40) ? v->u.h.type : p2type(kinds[i], sizes[i]);
        nx = STK(v);
        if (MTY_MEMCLASS(ty)) {
            arg = TupMakeTmpMbUnary(OPMBARG, ty, v, TupMakeIntConst(0x1004, (int)sizes[i]), TupInsertBefore, at);
        } else {
            if (ty != v->u.h.type) {
                TUPLE* last = at->u.ins.prev;
                RdrAddCvts(&v, ty, &last);
            }
            arg = TupMakeTmpUnary(OPARG, ty, v, TupInsertBefore, at);
        }
        if (kinds[i] == 0xc) {
            arg->u.instr.dst->u.h.iflags |= 0x80;
            arg->u.instr.dst->u.sym.u.sym->fl6 |= 0x40;
        }
        c = TupCopy(arg->u.instr.dst);
        c->u.leaf.lflags |= 0x10;
        c->u.h.next = call->u.instr.src->u.h.next;
        call->u.instr.src->u.h.next = c;
        if ((flags & 0x1c) == 0xc)                      // arguments evaluated the other way round
            at = arg;
        rest = nx;
    }
    if (isCalli) {
        TUP_AT(call, 0x34, void*) = *TUP_AT(operand, 0x18, void**);
        TupFree(operand);
    } else if (flags & 0x40)
        TUP_AT(call, 0x34, void*) = MsilTokenMap(token);
    if (result) {
        result->u.reg.sym->def = call;
        result = TupCopy(result);
        STK(result) = rest;
        rest = result;
    } else if (first == 0)
        rest = MSILUntangleExprs(call, rest);
    t = call->u.instr.src;
    {
        SSR* fn = 0;
        if (t->u.h.kind == TK_CODEADDR)
            fn = (SSR*)t->u.sym.u.sym;
        else if (((1 << t->u.h.kind) & 0x1e) && t->u.sym.u.sym->base->ssr
                 && (*(unsigned*)((char*)t->u.sym.u.sym->base->ssr + 0x37) & 0x400))
            fn = t->u.sym.u.sym->base->ssr;
        if (fn) {
            unsigned char* aux = *(unsigned char**)((char*)fn + 0x4c);
            if (aux[0x14] == 0xff)
                aux[0x14] = (unsigned char)vcall;
        }
    }
    return rest;
}

// 10c91c10: conv.*: convert the top of stack to 'ty'
__declspec(noinline) TUPLE* MSILConv(TUPLE* stack, unsigned short ty, TUPLE* where, int ovf, int isUnsigned, FUNC* f)
{
    TUPLE* rest = STK(stack);
    TUPLE* v = stack;

    if (isUnsigned && TY_CLASS(v->u.h.type) != 2)
        RdrAddCvts(&v, (v->u.h.type & 0xfff) | 0x2000, &STK(where));
    if (ovf) {
        TUPLE* c = TupMakeTmpUnary(OPOVCONVERT, ty, v, TupInsertBefore, where);
        return MsilPush(c, rest);
    }
    if (TY_CLASS(ty) == 2 && TY_CLASS(v->u.h.type) == 1 && TY_SIZE((unsigned)ty) > TY_SIZE((unsigned)v->u.h.type))
        RdrAddCvts(&v, (v->u.h.type & 0xfff) | 0x2000, &STK(where));
    RdrAddCvts(&v, ty, &STK(where));
    if (v->u.leaf.lflags & 0x10)
        v = TupCopy(v);
    STK(v) = rest;
    return v;
}

static __forceinline TUPLE* MsilTmpUnaryInl(unsigned long op, TY ty, TUPLE* src, TUPLE* where);

// 10c91d20
TUPLE* MSILCkfinite(TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(stack);
    TUPLE* i = MsilTmpUnaryInl(OPOVCHECK + 0, stack->u.h.type, stack, where);  // inlined at this site (codegen 10)
    return MsilPush(i, rest);
}

// 10c91d90: ldloc/ldarg: the symbol leaf becomes a value leaf of the symbol's type
TUPLE* MSILLoadSym(TUPLE* leaf, TUPLE* stack, TUPLE* where)
{
    SYM* s;

    leaf->u.h.kind = (leaf->u.h.kind != TK_DATAADDR) * 4 + TK_SYM;
    s = leaf->u.sym.u.sym;
    leaf->u.h.type = s->ty;
    if ((*(unsigned*)((char*)s->base->ssr + 0x37) & 0x1f) == 0xc) {
        leaf->u.h.iflags |= 0x80;
        s->fl6 |= 0x40;
    }
    if (TY_SIZE(leaf->u.h.type) < 4 && TY_CLASS(leaf->u.h.type) != 6 && TY_CLASS(leaf->u.h.type) != 7) {
        TUPLE* stk = STK(where);                // codegen 4: own the stack pointer, reuse where's dead home
        RdrAddCvts(&leaf, (leaf->u.h.type & 0xf004) | 4, &stk);
        leaf = TupCopy(leaf);
    }
    STK(leaf) = stack;
    return leaf;
}

// 10c91e40: turn the address on top of the stack into a memory reference of type ty
TUPLE* MSILAddrToIndir(TUPLE* addr, unsigned short ty, unsigned char* align, int* isVolatile, TUPLE* where)
{
    TUPLE* rest = STK(addr);

    if (addr->u.h.kind == TK_DATAADDR) {
        SYM* s;
        addr->u.h.kind = TK_SYM;
        addr->u.h.type = ty;
        s = SymMakeEquiv(addr->u.sym.u.sym, ty, TY_SIZE(ty), 0);
        addr->u.sym.u.sym = s;
        if ((*(unsigned*)((char*)s->base->ssr + 0x37) & 0x1f) == 0xc) {
            addr->u.h.iflags |= 0x80;
            s->fl6 |= 0x40;
        }
    } else {
        if (addr->u.h.kind == TK_INDIR)
            addr = TupMakeTmpUnary(OPASSIGN, addr->u.h.type, addr, TupInsertBefore, where)->u.instr.dst;
        addr = TupMakeIndir(OPBASED, ty, 0, 0, addr, 0, 0, *align);
    }
    addr->u.leaf.lflags ^= ((*isVolatile << 6) ^ addr->u.leaf.lflags) & 0x40;
    *align = 0xff;
    STK(addr) = rest;
    *isVolatile = 0;
    return addr;
}

// 10c91f00
__declspec(noinline) TUPLE* MSILLengthenOpr(TUPLE* v, TUPLE* where)
{
    TUPLE* stack = STK(v);
    TUPLE* at = STK(where);

    RdrAddCvts(&v, (v->u.h.type & 0xf004) | 4, &at);
    v = TupCopy(v);
    STK(v) = stack;
    return v;
}

// TupMakeTmpUnary as LTCG inlined it into MSILUnaryOp (codegen 4/10)
static __forceinline TUPLE* MsilTmpUnaryInl(unsigned long op, TY ty, TUPLE* src, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(ty);
    TUPLE* i = TupAlloc(TK_REG);
    TUPLE* ins;

    i->u.reg.sym = sym;
    i->u.reg.reg = sym;
    i->u.h.opcode = OPREG;
    i->u.h.type = ty;
    ins = TupMakeUnary(op, ty, i, src, TupInsertBefore, where);
    sym->def = ins;
    return ins;
}

// 10c91f40: neg / not
TUPLE* MSILUnaryOp(TUPLE* stack, unsigned long op, TUPLE* where, int unused1, int unused2)
{
    TUPLE* rest = STK(stack);
    TY ty = stack->u.h.type;
    TUPLE* ins = MsilTmpUnaryInl(op, ty, stack, where);
    TUPLE* r = ins->u.instr.dst;

    if (TY_CLASS(ty) == 5)
        r = TupMakeTmpUnary(OPPAREN, 0x5000, r, TupInsertBefore, where)->u.instr.dst;
    r = TupCopy(r);
    STK(r) = rest;
    return r;
}

// 10c91fe0
TUPLE* MSILReturn(TUPLE* stack, TUPLE* where, FUNC* f)
{
    if (stack) {
        TUPLE* v = stack;
        TY ty = p2type(*(unsigned*)((char*)FUNC_AT(f, 0, SSR*) + 0x37) & 0x1f, *(int*)((char*)FUNC_AT(f, 0, SSR*) + 0x3c));
        if (ty != v->u.h.type)
            RdrAddCvts(&v, ty, &STK(where));
        TupMakeReturn(OPRET, ty, 0, v, TupInsertBefore, where);
    }
    TupMakeBranch(OPGOTO, 0, 0, 0, 0, TupInsertBefore, where);      // jump to the exit label
    return 0;
}

// 10c92060: shl / shr / shr.un
TUPLE* MSILShift(TUPLE* stack, unsigned long op, TUPLE* where, int isUnsigned)
{
    TUPLE* count = stack;
    TUPLE* val = STK(stack);
    TUPLE* rest = STK(val);
    TUPLE* i;

    if (count->u.h.type != 0x2004)
        RdrAddCvts(&count, 0x2004, &STK(where));
    if (isUnsigned && TY_CLASS(val->u.h.type) != 2)
        RdrAddCvts(&val, (val->u.h.type & 0xfff) | 0x2000, &STK(where));
    i = TupMakeTmpBinary(op, val->u.h.type, val, count, TupInsertBefore, where);
    return MsilPush(i, rest);
}

// 10c92110: stloc/starg
TUPLE* MSILStoreSym(TUPLE* leaf, TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(stack);
    TUPLE* v = stack;
    SYM* s = leaf->u.sym.u.sym;
    TY ty;

    leaf->u.h.kind = (leaf->u.h.kind != TK_DATAADDR) * 4 + TK_SYM;
    leaf->u.h.type = s->ty;
    ty = s->ty;
    if ((*(unsigned*)((char*)s->base->ssr + 0x37) & 0x1f) == 0xc) {
        leaf->u.h.iflags |= 0x80;
        s->fl6 |= 0x40;
    }
    if (v->u.h.type != ty)
        RdrAddCvts(&v, ty, &STK(where));
    if (MTY_MEMCLASS(ty)) {
        TUPLE* sz = TupAlloc(TK_ICONST);
        sz->u.h.opcode = 0x275;
        sz->u.h.type = 0x1004;
        sz->u.icon.value = TY_SIZE(ty);
        TupMakeMbUnary(OPMBASSIGN, ty, leaf, v, sz, TupInsertBefore, where);
    } else
        TupMakeUnary(OPASSIGN, ty, leaf, v, TupInsertBefore, where);
    return MSILUntangleExprs(rest, where);
}

// 10c92220: stind.*
TUPLE* MSILStoreIndir(TUPLE* stack, unsigned short ty, TUPLE* where, unsigned char* align, int* isVolatile, int vol)
{
    TUPLE* v = stack;
    TUPLE* addr;
    TUPLE* rest;
    TY vty = v->u.h.type;

    if (vty != ty) {
        TUPLE* stk = STK(where);            // codegen 4: own the stack pointer for RdrAddCvts
        RdrAddCvts(&v, ty, &stk);
    }
    addr = MSILAddrToIndir(STK(stack), ty, align, isVolatile, where);
    rest = STK(addr);
    if (vol)
        addr->u.h.iflags |= 0x80;
    if (MTY_MEMCLASS(ty)) {
        TUPLE* ic = TupAlloc(TK_ICONST);
        ic->u.h.opcode = 0x275;
        ic->u.h.type = 0x1004;
        ic->u.icon.value = (__int64)(int)TY_SIZE(ty);
        TupMakeMbUnary(OPMBASSIGN, ty, addr, v, ic, TupInsertBefore, where);
    } else
        TupMakeUnary(OPASSIGN, ty, addr, v, TupInsertBefore, where);
    return MSILUntangleExprs(rest, where);
}

// 10c92320: pop
TUPLE* MSILPop(TUPLE* stack, TUPLE* where)
{
    TUPLE* rest;

    if (stack->u.h.kind == TK_SYM && (stack->u.sym.u.sym->fl6 & 0)) {
        // (never taken)
    }
    if (!(stack->u.h.kind == TK_SYM && (TUP_AT(stack->u.sym.u.sym, 0x34, unsigned char) & 2))) {
        if (((TKBIT(stack) & TK_SYMREF_MASK) && stack->u.sym.u.sym->def) ||
            (stack->u.h.kind == TK_INDIR && (TKBIT(stack->u.mem.base) & TK_SYMREF_MASK) && stack->u.mem.base->u.sym.u.sym->def))
            SduRemoveNoEffectDef(stack->u.h.kind == TK_INDIR ? stack->u.mem.base : stack);
        rest = STK(stack);
        TupFree(stack);
        return rest;
    }
    {
        TUPLE* t;
        for (t = STK(where); t; t = STK(t))
            if (t->u.h.iflags & 1)
                break;
        TupRemoveDst(t, t->u.instr.dst);
    }
    rest = STK(stack);
    TupFree(stack);
    return rest;
}

// 10c923c0: switch: the case labels of the operand list, last to first
TUPLE* MSILSwitch(TUPLE* where, TUPLE* cases, TUPLE* stack, FUNC* f, unsigned int base, LABELOFFSETLIST* labels)
{
    TUPLE* rest = STK(stack);
    SSR* saved = Symtab;
    TUPLE* dflt;
    TUPLE* sw;
    TUPLE* prev = 0;
    TUPLE* c;
    SSR_LABEL* lab;
    int n = 0;

    Symtab = (SSR*)f->symtab;
    lab = newlabel();
    Symtab = saved;
    dflt = TupAlloc(TK_LABEL);
    dflt->u.h.opcode = OPLABEL;
    TUP_AT(dflt, 0x24, SSR_LABEL*) = lab;
    TUP_AT(lab, 0x33, TUPLE*) = dflt;
    TUP_AT(dflt, 0x14, unsigned short) = 0;
    {
        TUPLE* nx = where->u.h.next;
        dflt->u.h.next = nx;
        where->u.h.next = dflt;
        TUP_AT(dflt, 0, TUPLE*) = where;
        TUP_AT(nx, 0, TUPLE*) = dflt;
    }
    sw = TupMakeSwitch(OPSWITCH, stack->u.h.type, stack, dflt, 0, TupInsertBefore, dflt);
    // reverse the case list in place, counting
    while (cases) {
        TUPLE* nx = cases->u.h.next;
        cases->u.h.next = prev;
        n++;
        prev = cases;
        cases = nx;
    }
    for (c = prev; --n >= 0;) {
        int disp = TUP_AT(c, 0x18, int);
        TUPLE* nx = c->u.h.next;
        TUPLE* lab;
        TUPLE* cs;
        TUPLE* node;

        TupFree(c);
        lab = MsilFindLabel(labels, base + disp);
        cs = TupMakeCaseListNext(sw, n, n, lab, sw->u.sw.cases);
        sw->u.sw.cases = cs;
        TupAddToBranchList(lab, cs);
        c = nx;
        (void)node;
    }
    return rest;
}

// 10c925b0
TUPLE* MSILNewArr(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(stack);
    SYM* sa;
    SYM* sb;
    TUPLE* ra;
    TUPLE* rb;
    TUPLE* ia;
    TUPLE* ib;
    TUPLE* i;

    sa = SymMakeTmpReg(operand->u.h.type);
    ra = TupAlloc(TK_REG);
    ra->u.h.opcode = OPREG;
    ra->u.h.type = operand->u.h.type;
    ra->u.reg.sym = sa;
    ra->u.reg.reg = sa;
    ia = TupMakeUnary(OPARG, operand->u.h.type, ra, operand, TupInsertBefore, where);
    sa->def = ia;

    sb = SymMakeTmpReg(stack->u.h.type);
    rb = TupAlloc(TK_REG);
    rb->u.h.opcode = OPREG;
    rb->u.h.type = stack->u.h.type;
    rb->u.reg.sym = sb;
    rb->u.reg.reg = sb;
    ib = TupMakeUnary(OPARG, stack->u.h.type, rb, stack, TupInsertBefore, where);
    sb->def = ib;

    {
        SYM* si = SymMakeTmpReg(TyPtrType);
        TUPLE* ri = TupAlloc(TK_REG);
        ri->u.h.opcode = OPREG;
        ri->u.h.type = TyPtrType;
        ri->u.reg.sym = si;
        ri->u.reg.reg = si;
        ri->u.h.iflags |= 0x80;
        si->fl6 |= 0x40;
        i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, ri, ia->u.instr.dst, ib->u.instr.dst, 0, 0, 0x17c, TupInsertBefore, where);
        si->def = i;
    }
    return MsilPush(i, rest);
}

// 10c926f0: newobj: a call whose result is the object; the "this" slot becomes the result
TUPLE* MSILNewObj(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where, FUNC* f)
{
    unsigned token = TUP_AT(operand, 0x10, unsigned);
    TUPLE* rest;
    TUPLE* call;
    TUPLE* r;

    rest = MSILCall(scope, stack, operand, where, 0, 0, 1, f, 5);
    call = where->u.ins.prev;
    TUP_AT(call, 0x3f, unsigned char) |= 8;
    TUP_AT(call, 0x34, void*) = MsilTokenMap(token);
    if (call->u.instr.dst) {
        TupRemoveDst(call, call->u.instr.dst);
        rest = STK(rest);
    }
    {
        SYM* s;
        s = SymMakeTmpReg(TyPtrType);
        r = TupAlloc(TK_REG);
        r->u.h.opcode = OPREG;
        r->u.h.type = TyPtrType;
        r->u.reg.sym = s;
        r->u.reg.reg = s;
        r->u.h.iflags |= 0x80;
        s->fl6 |= 0x40;
        s->def = call;
        TupAppendDst(call, r);
        call->u.h.type = TyPtrType;
    }
    r = TupCopy(r);
    STK(r) = rest;
    return r;
}

// 10c927f0
TUPLE* MSILLoadStr(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    // the original creates the intrinsic's destination temporary first and marks it volatile
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* arg;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    t->u.h.iflags |= 0x80;
    sym->fl6 |= 0x40;
    arg = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    // one source: the OPARG leaf (the original passes 0 for src2..src4)
    i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, t, arg->u.instr.dst, 0, 0, 0, 0x17a, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, STK(operand));
}

// 10c92950
TUPLE* MSILLoadToken(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* arg;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    arg = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, t, arg->u.instr.dst, 0, 0, 0, 0x340, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, STK(operand));
}

// 10c92aa0
TUPLE* MSILLoadVirtFunc(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest = STK(operand);
    TUPLE* a;
    TUPLE* b;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    a = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where);
    b = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, t, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x6f1, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c92be0: ldelem.*
TUPLE* MSILLoadElem(TUPLE* stack, unsigned short ty, TUPLE* where, int vol)
{
    TUPLE* arr = STK(stack);            // the index is on top
    TUPLE* rest = STK(arr);
    TUPLE* chk = 0;
    TUPLE* addr;
    TUPLE* mem;
    TUPLE* i;
    TUPLE* r;

    if (vol) {
        chk = TupAlloc(TK_ICONST);
        chk->u.h.opcode = 0x275;
        chk->u.h.type = 0x1004;
        chk->u.icon.value = -1;
    }
    addr = MSILGenArrayElemAddress(arr, stack, chk, where);

    if (MTY_MEMCLASS(ty)) {
        TUPLE* sz = TupAlloc(TK_ICONST);
        sz->u.h.opcode = 0x275;
        sz->u.h.type = 0x1004;
        sz->u.icon.value = TY_SIZE(ty);
        mem = TupMakeIndir(OPBASED, ty, 0, 0, addr, 0, 0, 0xff);
        i = TupMakeTmpMbUnary(0x29e, ty, mem, sz, TupInsertBefore, where);
    } else {
        mem = TupMakeIndir(OPBASED, ty, 0, 0, addr, 0, 0, 0xff);
        i = TupMakeTmpUnary(OPASSIGN, ty, mem, TupInsertBefore, where);
    }
    if (vol)
        TUP_AT(i, 0x28, TUPLE*)->u.h.iflags |= 0x80;
    r = TupCopy(i->u.instr.dst);
    if (TY_SIZE(ty) < 4) {
        TUPLE* last = STK(where);
        RdrAddCvts(&r, (ty & 0xf004) | 4, &last);
        r = TupCopy(r);
    }
    STK(r) = rest;
    return r;
}

// 10c92d40: address of array element: intrinsic 0x6ed
TUPLE* MSILGenArrayElemAddress(TUPLE* arr, TUPLE* idx, TUPLE* extra, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* a;
    TUPLE* b;
    TUPLE* i;

    t->u.h.type = TyPtrType;
    t->u.h.opcode = OPREG;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    t->u.h.iflags = (t->u.h.iflags & 0x7f) | (arr->u.h.iflags & 0x80);
    sym->fl6 = (sym->fl6 & ~0x40) | ((arr->u.h.iflags & 0x80) >> 1);
    a = MsilTmpUnaryInl(OPARG, arr->u.h.type, arr, where);
    b = MsilTmpUnaryInl(OPARG, idx->u.h.type, idx, where);
    i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, t, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x6ee, TupInsertBefore, where);
    sym->def = i;
    if (extra) {
        TUPLE* e = TupMakeTmpUnary(OPARG, extra->u.h.type, extra, TupInsertBefore, i);
        TupAppendSrc(i, e->u.instr.dst);
    }
    return TupCopy(t);
}

// 10c92ea0: ldfld
TUPLE* MSILLoadField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(stack);
    unsigned token = *(unsigned*)(*(char**)TUP_AT(operand, 0x18, char**) + 0x47);
    TUPLE* addr = MSILGenFieldAddress(scope, operand, stack, where, 1);
    int cls, a;
    int* sig;
    TY ty;

    IMetaGetFieldInfo(scope, token, &cls, &a, &sig, 7);
    {
        unsigned sz = a;
        if (cls == 6)
            sz = (sz + 3) & ~3u;
        ty = p2type(cls, sz);
    }
    if (!MTY_MEMCLASS(ty)) {
        TUPLE* mem = TupMakeIndir(OPBASED, ty, 0, 0, addr, 0, 0, 0xff);
        TUPLE* i = TupMakeTmpUnary(OPASSIGN, ty, mem, TupInsertBefore, where);
        TUPLE* r;

        if (cls == 0xc) {
            MsilMarkVolatile(i->u.instr.dst);
            if (Module->flags454 & 0x80) {
                SSR* s = *(SSR**)TUP_AT(operand, 0x18, SSR**);
                if ((s->flags & 0x2000000) == 0) {
                    void* copy = getmem(4, *sig + 4);
                    memcpy(copy, sig, *sig + 4);
                    s->flags |= 0x2000000;
                }
            }
        }
        r = TupCopy(i->u.instr.dst);
        if (TY_SIZE(ty) < 4) {
            RdrAddCvts(&r, (ty & 0xf004) | 4, &STK(where));
            r = TupCopy(r);
        }
        STK(r) = rest;
        return r;
    }
    STK(addr) = rest;
    return MSILLoadObj(scope, MSILMakeSymTupleFromToken(scope, IMetaGetFieldTypeDefToken(scope, token)), addr, where);
}

// 10c93050: ldsfld: the static's symbol leaf, retyped to the field type
TUPLE* MSILLoadStaticField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack)
{
    int size, cls;
    int* sig;
    TY ty;
    TUPLE* l = operand;
    unsigned sz;

    IMetaGetFieldInfo(scope, *(unsigned*)(*(char**)operand->u.sym.u.sym->ssr + 0x47), &cls, &size, &sig, 7);
    sz = size;
    if (cls == 6)
        sz = (sz + 3) & ~3u;
    ty = p2type(cls, sz);
    if (operand->u.h.type != ty) {
        SYM* e = SymMakeEquiv(operand->u.sym.u.sym, ty, sz, 0);
        l = TupMakeSym(OPGLOBAL, ty, e);
        TupFree(operand);
    }
    if (cls == 0xc) {
        l->u.h.iflags |= 0x80;
        if (Module->flags454 & 0x80) {
            SSR* s = operand->u.sym.u.sym->ssr;
            if ((s->flags & 0x2000000) == 0) {
                void* copy = getmem(4, *sig + 4);
                memcpy(copy, sig, *sig + 4);
                s->flags |= 0x2000000;
            }
        }
    }
    STK(l) = stack;
    return l;
}

// 10c93170: address of a field: intrinsic 0x6ed / 0x6ec
TUPLE* MSILGenFieldAddress(CILMETASCOPE* scope, TUPLE* operand, TUPLE* obj, TUPLE* where, int isLoad)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* d = TupAlloc(TK_REG);
    TUPLE* b;
    TUPLE* c;
    TUPLE* ins;

    d->u.h.opcode = OPREG;
    d->u.h.type = TyPtrType;
    d->u.reg.sym = sym;
    d->u.reg.reg = sym;
    if (TKBIT(obj) & TK_SYMREF_MASK || obj->u.h.kind == TK_INDIR) {
        d->u.h.iflags = (d->u.h.iflags & 0x7f) | (obj->u.h.iflags & 0x80);
        d->u.reg.sym->fl6 = (d->u.reg.sym->fl6 & ~0x40) | ((obj->u.h.iflags & 0x80) >> 1);
    } else if (obj->u.h.kind != TK_DATAADDR) {
        d->u.h.iflags |= 0x80;
        d->u.reg.sym->fl6 = (d->u.reg.sym->fl6 & ~0x40) | ((d->u.h.iflags & 0x80) >> 1);
    }
    b = MsilTmpUnaryInl(OPARG, obj->u.h.type, obj, where);
    c = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where);
    ins = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, d, b->u.instr.dst, c->u.instr.dst, 0, 0,
                           (unsigned short)(0x6ed - (isLoad != 0)), TupInsertBefore, where);
    d->u.reg.sym->def = ins;
    return TupCopy(d);
}

// 10c932f0: stelem.*
TUPLE* MSILStoreElem(TUPLE* stack, unsigned short ty, TUPLE* where, int vol)
{
    TUPLE* v = stack;
    TUPLE* idx;
    TUPLE* arr;
    TUPLE* rest;
    TUPLE* chk = 0;
    TUPLE* addr;
    TUPLE* mem;
    TUPLE* i;

    if (vol) {
        chk = TupAlloc(TK_ICONST);
        chk->u.h.opcode = 0x275;
        chk->u.h.type = 0x1004;
        chk->u.icon.value = -1;
    }
    idx = STK(v);
    arr = STK(idx);
    rest = STK(arr);
    addr = MSILGenArrayElemAddress(arr, idx, chk, where);

    if (ty != v->u.h.type)
        RdrAddCvts(&v, ty, &STK(where));
    mem = TupMakeIndir(OPBASED, ty, 0, 0, addr, 0, 0, 0xff);
    if (MTY_MEMCLASS(ty)) {
        TUPLE* sz = TupAlloc(TK_ICONST);
        sz->u.h.opcode = 0x275;
        sz->u.h.type = 0x1004;
        sz->u.icon.value = TY_SIZE(ty);
        i = TupMakeMbUnary(OPMBASSIGN, ty, mem, v, sz, TupInsertBefore, where);
    } else
        i = TupMakeUnary(OPASSIGN, ty, mem, v, TupInsertBefore, where);
    if (vol)
        i->u.instr.dst->u.h.iflags |= 0x80;
    return MSILUntangleExprs(rest, where);
}

// 10c93430: stfld
TUPLE* MSILStoreField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* v = stack;
    TUPLE* rest = STK(STK(stack));
    unsigned token = *(unsigned*)(*(char**)TUP_AT(operand, 0x18, char**) + 0x47);
    TUPLE* addr = MSILGenFieldAddress(scope, operand, STK(stack), where, 1);
    int cls, a;
    TY ty;

    IMetaGetFieldInfo(scope, token, &cls, &a, 0, 7);
    ty = p2type(cls, a);
    if (ty != v->u.h.type && cls != 6)
        RdrAddCvts(&v, ty, &STK(where));
    if (!MTY_MEMCLASS(ty)) {
        TupMakeUnary(OPASSIGN, ty, TupMakeIndir(OPBASED, ty, 0, 0, addr, 0, 0, 0xff), v, TupInsertBefore, where);
        return MSILUntangleExprs(rest, where);
    }
    STK(addr) = rest;
    STK(v) = addr;
    return MSILStoreObj(MSILMakeSymTupleFromToken(scope, IMetaGetFieldTypeDefToken(scope, token)), v, where);
}

// 10c93550: stsfld
TUPLE* MSILStoreStaticField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* v = stack;
    TUPLE* rest = STK(stack);
    int size, cls;
    TY ty;
    TUPLE* l = operand;

    IMetaGetFieldInfo(scope, *(unsigned*)(*(char**)operand->u.sym.u.sym->ssr + 0x47), &cls, &size, 0, 7);
    ty = p2type(cls, size);
    if (ty != v->u.h.type && cls != 6)
        RdrAddCvts(&v, ty, &STK(where));
    if (operand->u.h.type != ty) {
        SYM* e = SymMakeEquiv(operand->u.sym.u.sym, ty, size, 0);
        l = TupMakeSym(OPGLOBAL, ty, e);
        TupFree(operand);
    }
    if (!MTY_MEMCLASS(ty))
        TupMakeUnary(OPASSIGN, ty, l, v, TupInsertBefore, where);
    else {
        TUPLE* sz = TupAlloc(TK_ICONST);
        sz->u.h.opcode = 0x275;
        sz->u.h.type = 0x1004;
        sz->u.icon.value = size;
        TupMakeMbUnary(OPMBASSIGN, ty, l, v, sz, TupInsertBefore, where);
    }
    return MSILUntangleExprs(rest, where);
}

// 10c936b0: cpblk dst, src, count
TUPLE* MSILCpblk(TUPLE* stack, TUPLE* where, unsigned char* align, int* isVolatile)
{
    TUPLE* cnt = stack;
    TUPLE* src = STK(cnt);
    TUPLE* dst = STK(src);
    TUPLE* rest = STK(dst);
    TUPLE* a = MsilTmpUnaryInl(OPARG, cnt->u.h.type, cnt, where);
    TUPLE* b = MsilTmpUnaryInl(OPARG, src->u.h.type, src, where);
    TUPLE* c = MsilTmpUnaryInl(OPARG, dst->u.h.type, dst, where);
    TUPLE* al = MsilTmpUnaryInl(OPARG, 0x1004, TupMakeIntConst(0x1004, *align), where);
    TUPLE* vo = MsilTmpUnaryInl(OPARG, 0x1004, TupMakeIntConst(0x1004, *align), where);
    TUPLE* i = TupMakeIntrinsic(OPINTRINSIC, 0x8000, 0, c->u.instr.dst, b->u.instr.dst, a->u.instr.dst,
                                al->u.instr.dst, 0xac, TupInsertBefore, where);

    (void)vo;
    TupAppendSrc(i, 0);
    *align = 0xff;
    *isVolatile = 0;
    return MSILUntangleExprs(rest, where);
}

// 10c93980: dup: the two copies must not share a pending definition
TUPLE* MSILDup(TUPLE* stack)
{
    TUPLE* leaf = 0;
    TUPLE* def = 0;

    if ((TKBIT(stack) & TK_SYMREF_MASK) && stack->u.sym.u.sym->def) {
        leaf = stack;
    } else if (stack->u.h.kind == TK_INDIR && (TKBIT(stack->u.mem.base) & TK_SYMREF_MASK) &&
               stack->u.mem.base->u.sym.u.sym->def) {
        leaf = stack->u.mem.base;
    }
    if (leaf) {
        def = leaf->u.sym.u.sym->def;
        leaf->u.sym.u.sym->def = 0;
        if (leaf->u.h.kind == TK_REG) {
            TUPLE* d;
            TUP_AT(leaf, 0x1c, int) = 0;
            leaf->u.h.kind = TK_SYM;
            leaf->u.h.opcode = SymExtractOpcode[leaf->u.sym.u.sym->kind];
            d = def->u.instr.dst;
            TUP_AT(d, 0x1c, int) = 0;
            d->u.h.kind = TK_SYM;
            d->u.h.opcode = SymExtractOpcode[d->u.sym.u.sym->kind];
        }
    }
    {
        TUPLE* c = TupCopy(stack);
        STK(c) = stack;
        return c;
    }
}

// 10c93a30: initblk addr, value, count
TUPLE* MSILInitblk(TUPLE* stack, TUPLE* where, unsigned char* align, int* isVolatile)
{
    TUPLE* cnt = stack;
    TUPLE* val = STK(cnt);
    TUPLE* dst = STK(val);
    TUPLE* rest = STK(dst);
    TUPLE* a = MsilArg(cnt, where);
    TUPLE* b = MsilArg(val, where);
    TUPLE* c = MsilArg(dst, where);
    TUPLE* al = MsilArg(TupMakeIntConst(0x1004, *align), where);

    TupMakeIntrinsic(OPINTRINSIC, 0x8000, 0, c->u.instr.dst, b->u.instr.dst, a->u.instr.dst, al->u.instr.dst, 0xad,
                     TupInsertBefore, where);
    *align = 0xff;
    *isVolatile = 0;
    return MSILUntangleExprs(rest, where);
}

// 10c93c40: ldnull
__declspec(noinline) TUPLE* MSILLoadNull(TUPLE* stack)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = TyPtrType;
    c->u.icon.value = TupFixIval(0, TyPtrType);
    c->u.h.iflags |= 0x80;
    STK(c) = stack;
    return c;
}

// 10c93c90: localloc
static __forceinline TUPLE* MsilIntrinInlLocAlloc(TY ty, unsigned short n, TUPLE* dst, TUPLE* s1, TUPLE* where)
{
    TUPLE* i = TupAlloc(TK_INTRINSIC);

    i->u.h.iflags |= 1;
    i->u.h.opcode = OPINTRINSIC;
    i->u.h.type = ty;
    i->u.intrin.intrin = n;
    if (dst) {
        if (TKBIT(dst) & TK_LEAF_MASK) {
            if (dst->u.leaf.lflags & 0x10)
                dst = TupCopy(dst);
            dst->u.leaf.lflags |= 0x10;
        }
        i->u.instr.dst = dst;
    }
    if (s1) {
        if (TKBIT(s1) & TK_LEAF_MASK) {
            if (s1->u.leaf.lflags & 0x10)
                s1 = TupCopy(s1);
            s1->u.leaf.lflags |= 0x10;
        }
        i->u.instr.src = s1;
    }
    TupAppendSrcInstrMemRefRegs(i);
    TupInsertBefore(where, i);
    i->u.ins.line = LineOffset;
    return i;
}
TUPLE* MSILLocAlloc(TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest = STK(stack);
    TUPLE* a;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    a = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = MsilIntrinInlLocAlloc(TyPtrType, 0xd8, t, a->u.instr.dst, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c93e00: box
TUPLE* MSILBox(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest;
    TUPLE* a;
    TUPLE* b;
    TUPLE* i;

    // field order from the original's inlined TupMakeTmpReg
    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    t->u.h.opcode = OPREG;
    t->u.h.iflags |= 0x80;
    sym->fl6 |= 0x40;
    rest = STK(operand);
    if (MTY_MEMCLASS(operand->u.h.type))
        a = MsilArgMb(operand, where);
    else
        a = MsilArg(operand, where);
    b = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, t, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x21d, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c93f60
TUPLE* MSILUnbox(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(stack);
    TUPLE* a;
    TUPLE* b;
    TUPLE* r;
    TUPLE* i;
    SYM* s;

    s = SymMakeTmpReg(stack->u.h.type);
    a = TupAlloc(TK_REG);
    a->u.h.opcode = OPREG;
    a->u.h.type = stack->u.h.type;
    a->u.reg.sym = s;
    a->u.reg.reg = s;
    a->u.reg.sym->def = TupMakeUnary(OPARG, stack->u.h.type, a, stack, TupInsertBefore, where);
    a->u.h.iflags |= 0x80;
    a->u.reg.sym->fl6 |= 0x40;

    s = SymMakeTmpReg(operand->u.h.type);
    b = TupAlloc(TK_REG);
    b->u.h.opcode = OPREG;
    b->u.h.type = operand->u.h.type;
    b->u.reg.sym = s;
    b->u.reg.reg = s;
    b->u.reg.sym->def = TupMakeUnary(OPARG, operand->u.h.type, b, operand, TupInsertBefore, where);

    s = SymMakeTmpReg(TyPtrType);
    i = TupAlloc(TK_REG);
    i->u.h.opcode = OPREG;
    i->u.h.type = TyPtrType;
    i->u.reg.sym = s;
    i->u.reg.reg = s;
    i->u.reg.sym->def = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, i, a, b, 0, 0, 0x21e, TupInsertBefore, where);

    r = TupCopy(i);
    STK(r) = rest;
    return r;
}

// 10c94090
TUPLE* MSILCast(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    // the original builds the intrinsic's destination temporary first (codegen 11.4 / 10):
    // SymMakeTmpReg + TupAlloc inlined, fields in opcode/type/sym/reg order, then volatile
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest;
    TUPLE* a;
    TUPLE* b;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    t->u.h.iflags |= 0x80;
    sym->fl6 |= 0x40;
    rest = STK(operand);
    a = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where);
    b = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, t, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x17b, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c941c0: cpobj
TUPLE* MSILCpObj(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(STK(stack));
    TUPLE* c = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where)->u.instr.dst;
    TUPLE* a = MsilTmpUnaryInl(OPARG, STK(stack)->u.h.type, STK(stack), where)->u.instr.dst;
    TUPLE* b = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where)->u.instr.dst;

    MsilIntrin(TyPtrType, 0x21c, a, b, c, where);
    return MSILUntangleExprs(rest, where);
}

// 10c94310: stobj
TUPLE* MSILStoreObj(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* v = stack;
    TUPLE* a = MsilTmpUnaryInl(OPARG, STK(stack)->u.h.type, STK(stack), where);
    TUPLE* b;
    TUPLE* c;
    TUPLE* rest = STK(STK(stack));

    if (MTY_MEMCLASS(v->u.h.type))
        b = MsilArgMb(v, where);
    else
        b = MsilArg(v, where);
    c = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where);
    TupMakeIntrinsic(OPINTRINSIC, TyPtrType, 0, a->u.instr.dst, b->u.instr.dst, c->u.instr.dst, 0, 0x689, TupInsertBefore, where);
    return MSILUntangleExprs(rest, where);
}

// 10c94490
TUPLE* MSILIsInst(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(MTY_I4);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest = STK(operand);
    TUPLE* a;
    TUPLE* b;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = MTY_I4;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    a = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where);
    b = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = TupMakeIntrinsic(OPINTRINSIC, MTY_I4, t, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x6ef, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c945d0: ldlen
static __forceinline SYM* MsilSymTmpRegLdlen(TY ty)
{
    SYM* s = SymAlloc(SK_TMP);
    unsigned size = ty & 0xfff;
    unsigned v;
    int k = 0;

    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    if (size != 0) {
        v = size * 2 - 1;
        while ((v >>= 1) != 0) k++;
    } else {
        v = 4;
        do { k++; } while (v >>= 1);
    }
    s->alignCode = (u8)(k + 1);
    return s;
}
static __forceinline TUPLE* MsilArgLdlen(TY ty, TUPLE* src, TUPLE* where)
{
    SYM* sym = MsilSymTmpRegLdlen(ty);
    TUPLE* a = TupAlloc(TK_REG);
    TUPLE* ins;

    a->u.reg.sym = sym;
    a->u.reg.reg = sym;
    a->u.h.opcode = OPREG;
    a->u.h.type = ty;
    ins = TupMakeUnary(OPARG, ty, a, src, TupInsertBefore, where);
    sym->def = ins;
    return ins;
}
TUPLE* MSILLoadLen(TUPLE* stack, TUPLE* where)
{
    SYM* sym = MsilSymTmpRegLdlen(0x2004);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest = STK(stack);
    TUPLE* a = MsilArgLdlen(stack->u.h.type, stack, where);
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = 0x2004;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    i = TupMakeIntrinsic(OPINTRINSIC, 0x2004, t, a->u.instr.dst, 0, 0, 0, 0x17e, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c94750: ldobj
TUPLE* MSILLoadObj(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    unsigned token = *(unsigned*)(*(char**)TUP_AT(stack, 0x18, char**) + 0x47);
    TUPLE* rest = STK(operand);
    short sz = IMetaGetClassSize(scope, token);
    TY ty = (TY)((sz + 3) & 0xfffc) | 0x6000;
    SYM* sym = SymMakeTmpReg(ty);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* a;
    TUPLE* b;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = ty;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    a = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where);
    b = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = TupMakeIntrinsic(OPINTRINSIC, ty, t, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x21b, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c948a0: mkrefany
TUPLE* MSILMakeRefAny(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(stack);
    TUPLE* a;
    TUPLE* b;
    TUPLE* r;
    TUPLE* i;
    SYM* s;
    TY ty = 0x6008;

    s = SymMakeTmpReg(stack->u.h.type);
    a = TupAlloc(TK_REG);
    a->u.h.opcode = OPREG;
    a->u.h.type = stack->u.h.type;
    a->u.reg.sym = s;
    a->u.reg.reg = s;
    a->u.reg.sym->def = TupMakeUnary(OPARG, stack->u.h.type, a, stack, TupInsertBefore, where);

    s = SymMakeTmpReg(operand->u.h.type);
    b = TupAlloc(TK_REG);
    b->u.h.opcode = OPREG;
    b->u.h.type = operand->u.h.type;
    b->u.reg.sym = s;
    b->u.reg.reg = s;
    b->u.reg.sym->def = TupMakeUnary(OPARG, operand->u.h.type, b, operand, TupInsertBefore, where);

    s = SymMakeTmpReg(ty);
    i = TupAlloc(TK_REG);
    i->u.h.opcode = OPREG;
    i->u.h.type = ty;
    i->u.reg.sym = s;
    i->u.reg.reg = s;
    i->u.reg.sym->def = TupMakeIntrinsic(OPINTRINSIC, ty, i, a, b, 0, 0, 0x6f2, TupInsertBefore, where);

    r = TupCopy(i);
    STK(r) = rest;
    return r;
}

// 10c949d0: refanytype
static __forceinline TUPLE* MsilIntrinInlRefAnyType(TY ty, unsigned short n, TUPLE* dst, TUPLE* s1, TUPLE* where)
{
    TUPLE* i = TupAlloc(TK_INTRINSIC);

    i->u.h.iflags |= 1;
    i->u.h.opcode = OPINTRINSIC;
    i->u.h.type = ty;
    i->u.intrin.intrin = n;
    if (TKBIT(dst) & TK_LEAF_MASK) {
        if (dst->u.leaf.lflags & 0x10)
            dst = TupCopy(dst);
        dst->u.leaf.lflags |= 0x10;
    }
    i->u.instr.dst = dst;
    if (TKBIT(s1) & TK_LEAF_MASK) {
        if (s1->u.leaf.lflags & 0x10)
            s1 = TupCopy(s1);
        s1->u.leaf.lflags |= 0x10;
    }
    i->u.instr.src = s1;
    TupAppendSrcInstrMemRefRegs(i);
    TupInsertBefore(where, i);
    i->u.ins.line = LineOffset;
    return i;
}
TUPLE* MSILRefAnyType(TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest = STK(stack);
    TUPLE* a = MsilArgMb(stack, where);
    TUPLE* i;

    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    t->u.h.opcode = OPREG;
    i = MsilIntrinInlRefAnyType(TyPtrType, 0x6f3, t, a->u.instr.dst, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c94b40: refanyval
TUPLE* MSILRefAnyVal(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(TyPtrType);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* rest = STK(operand);
    TUPLE* a;
    TUPLE* b;
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = TyPtrType;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    t->u.h.iflags |= 0x80;
    sym->fl6 |= 0x40;
    a = MsilArgMb(operand, where);
    b = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    i = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, t, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x6f4, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, rest);
}

// 10c94c70: sizeof
TUPLE* MSILSizeof(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    SYM* sym = SymMakeTmpReg(0x2004);
    TUPLE* t = TupAlloc(TK_REG);
    TUPLE* a = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    TUPLE* i;

    t->u.h.opcode = OPREG;
    t->u.h.type = 0x2004;
    t->u.reg.sym = sym;
    t->u.reg.reg = sym;
    i = TupMakeIntrinsic(OPINTRINSIC, 0x2004, t, a->u.instr.dst, 0, 0, 0, 0x535, TupInsertBefore, where);
    sym->def = i;
    return MsilPush(i, operand);
}

// 10c94de0: arglist
TUPLE* MSILArglist(TUPLE* stack, TUPLE* where)
{
    TY ty = TyPtrType;
    SYM* s;
    SYM* ds;
    TUPLE* a;
    TUPLE* d;
    TUPLE* i;
    TUPLE* r;

    s = SymMakeTmpReg(ty);
    a = TupAlloc(TK_REG);
    a->u.h.opcode = OPREG;
    a->u.h.type = ty;
    a->u.reg.sym = s;
    a->u.reg.reg = s;

    ds = SymMakeTmpReg(ty);
    d = TupAlloc(TK_REG);
    d->u.h.opcode = OPREG;
    d->u.h.type = ty;
    d->u.reg.sym = ds;
    d->u.reg.reg = ds;

    i = TupMakeIntrinsic(OPINTRINSIC, ty, d, a, 0, 0, 0, 0x6f0, TupInsertBefore, where);
    TupAppendSrcInstrMemRefRegs(i);

    r = TupCopy(i);
    STK(r) = stack;
    return r;
}

// 10c94eb0: initobj
TUPLE* MSILInitObj(TUPLE* operand, TUPLE* stack, TUPLE* where)
{
    TUPLE* rest = STK(stack);
    TUPLE* a = MsilTmpUnaryInl(OPARG, stack->u.h.type, stack, where);
    TUPLE* b = MsilTmpUnaryInl(OPARG, operand->u.h.type, operand, where);

    TupMakeIntrinsic(OPINTRINSIC, TyPtrType, 0, a->u.instr.dst, b->u.instr.dst, 0, 0, 0x21a, TupInsertBefore, where);
    return MSILUntangleExprs(rest, where);
}

// 10c95030: an EH pseudo-instruction that consumes the top of stack (exception object)
__declspec(noinline) TUPLE* MSILExceptSrc(TUPLE* stack, unsigned long op, TUPLE* where)
{
    TY ty = stack->u.h.type;                 // spilled before TupAlloc, written back late (codegen 4)
    TUPLE* t = TupAlloc(TK_EHINSTR);

    t->u.h.iflags |= 1;
    t->u.h.opcode = op;
    t->u.ins.line = LineOffset16;
    t->u.h.type = ty;
    TupAppendSrc(t, stack);
    TupInsertBefore(where, t);
    return STK(stack);
}

// 10c95090: values left on the stack that read variables are copied to temporaries so later stores can't change them
__declspec(noinline) TUPLE* MSILUntangleExprs(TUPLE* stack, TUPLE* where)
{
    TUPLE* s;
    TUPLE* prev = 0;
    TUPLE* head = stack;

    for (s = stack; s;) {
        TUPLE* cur = s;
        TUPLE* nxt;

        if (!((TKBIT(s) & TK_SYMREF_MASK) && s->u.sym.u.sym->def)) {
            if ((s->u.h.kind == TK_SYM && s->u.sym.u.sym->kind != SK_TMP) || s->u.h.kind == TK_INDIR) {
                TY ty = s->u.h.type;
                SYM* ns = SymMakeTmpReg(ty);
                // original's inlined TupMakeSym writes opcode OPLOCAL=0x27a, not OPLOCAL+1
                TUPLE* l = TupMakeSym(OPLOCAL, ty, ns);
                TUPLE* c;

                ns->fl7 |= 4;
                if (MTY_MEMCLASS(ty)) {
                    TUPLE* sz = TupMakeIntConst(0x1004, TY_SIZE(ty));
                    TupMakeMbUnary(OPMBASSIGN, s->u.h.type, l, s, sz, TupInsertAfter, STK(where));
                } else {
                    TupMakeUnary(OPASSIGN, ty, l, s, TupInsertAfter, STK(where));
                    if (s->u.h.iflags & 0x80)
                        MsilMarkVolatile(l);
                }
                c = TupCopy(l);
                STK(c) = STK(s);
                cur = c;
                if (prev)
                    STK(prev) = c;
                else
                    head = c;
            }
        } else {
            TUPLE* def = s->u.sym.u.sym->def;
            s->u.sym.u.sym->def = 0;
            if (s->u.h.kind == TK_REG) {
                TUPLE* d = def->u.instr.dst;
                TUP_AT(s, 0x1c, int) = 0;
                s->u.h.kind = TK_SYM;
                s->u.h.opcode = SymExtractOpcode[s->u.sym.u.sym->kind];
                TUP_AT(d, 0x1c, int) = 0;
                d->u.h.kind = TK_SYM;
                d->u.h.opcode = SymExtractOpcode[d->u.sym.u.sym->kind];
            }
            s->u.sym.u.sym->fl7 |= 4;
        }
        nxt = STK(cur);
        prev = cur;
        s = nxt;
    }
    return head;
}

// 10c95230: pre-pass over the CIL (readers run with MSILInLabelScan clear so operands are consumed only)
void MSILByteCodesPrePass(CILMETASCOPE* scope, unsigned char* code, unsigned int len)
{
    while (len != 0) {
        int op;

        len--;
        if (*code == 0xfe) {
            unsigned char b = code[1];
            len--;
            if (b >= 0x21) C2_ICE(ICE_FILE, 0x125b);
            op = MsilOpTabFE[b];
            code += 2;
        } else {
            op = MsilOpTab[*code];
            code += 1;
        }
        if (op == 0x315) C2_ICE(ICE_FILE, 0x1261);
        if (MsilReadTab[op - 0x314])
            MsilReadTab[op - 0x314](scope, &code, &len);
    }
}

// ---- operand readers: each returns the operand tuple (0 while scanning labels) and advances the stream ---------

#define MSIL_LOCNUM(va, nm, fetch, advance, bits)                                            \
    TUPLE* nm(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)                  \
    {                                                                                        \
        unsigned n = fetch;                                                                  \
        if (MSILInLabelScan)                                                                 \
            return 0;                                                                        \
        MSIL_ASSERT(n < FUNC_AT(CurFunc, 0x98, unsigned), 0x160);                            \
        *remaining -= advance;                                                               \
        *pp += advance;                                                                      \
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0x9c, SSR**)[n]);                           \
    }

// 10c952e0
MSIL_LOCNUM(0x10c952e0, MSILReadLocNum, *(unsigned short*)*pp, 2, 16)
// 10c95340
MSIL_LOCNUM(0x10c95340, MSILReadLocNum_S, **pp, 1, 8)

#define MSIL_GENLOC(nm, k)                                                                   \
    TUPLE* nm(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)                  \
    {                                                                                        \
        if (MSILInLabelScan)                                                                 \
            return 0;                                                                        \
        MSIL_ASSERT(FUNC_AT(CurFunc, 0x98, unsigned) > k, 0x160);                            \
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0x9c, SSR**)[k]);                           \
    }
// 10c953a0, 10c953f0, 10c95440, 10c95490
int MSILInLabelScan;  // local definition keeps the label-scan check as cmp [mem],0 (codegen 11.4)
__declspec(noreturn) static __forceinline void msil_genloc0_fatal(void)
{
    fatal_sz(0x160, CurFunc->entry->name, Module->name);
}
TUPLE* MSILGenLocNum0(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    if (!MSILInLabelScan) {
        if (!(FUNC_AT(CurFunc, 0x98, unsigned) > 0))
            msil_genloc0_fatal();
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0x9c, SSR**)[0]);
    }
    return 0;
}
MSIL_GENLOC(MSILGenLocNum1, 1)
MSIL_GENLOC(MSILGenLocNum2, 2)
MSIL_GENLOC(MSILGenLocNum3, 3)

#define MSIL_ARGNUM(nm, fetch, advance)                                                      \
    TUPLE* nm(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)                  \
    {                                                                                        \
        unsigned n = fetch;                                                                  \
        *remaining -= advance;                                                               \
        *pp += advance;                                                                      \
        if (MSILInLabelScan)                                                                 \
            return 0;                                                                        \
        MSIL_ASSERT((int)FUNC_AT(FUNC_AT(CurFunc, 0, char*), 0x56, short) > (int)n, 0x160);  \
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0xa0, SSR**)[n]);                           \
    }
// 10c954e0
TUPLE* MSILReadArgNum(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    unsigned n = *(unsigned short*)*pp;
    *remaining -= 2;
    *pp += 2;
    if (!MSILInLabelScan) {
        if (!((unsigned)FUNC_AT(FUNC_AT(CurFunc, 0, char*), 0x56, short) > n))
            msil_genloc0_fatal();
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0xa0, SSR**)[n]);
    }
    return 0;
}
// 10c95540
TUPLE* MSILReadArgNum_S(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    unsigned n = **pp;
    *remaining -= 1;
    *pp += 1;
    if (!MSILInLabelScan) {
        if (!((unsigned)FUNC_AT(FUNC_AT(CurFunc, 0, char*), 0x56, short) > n))
            msil_genloc0_fatal();
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0xa0, SSR**)[n]);
    }
    return 0;
}

#define MSIL_GENARG(nm, k)                                                                   \
    TUPLE* nm(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)                  \
    {                                                                                        \
        if (MSILInLabelScan)                                                                 \
            return 0;                                                                        \
        MSIL_ASSERT((unsigned short)FUNC_AT(FUNC_AT(CurFunc, 0, char*), 0x56, short) > k, 0x160); \
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0xa0, SSR**)[k]);                           \
    }
// 10c955a0, 10c955f0, 10c95640, 10c95690
TUPLE* MSILGenArgNum0(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    if (!MSILInLabelScan) {
        char* entry = FUNC_AT(CurFunc, 0, char*);
        if (!((unsigned short)FUNC_AT(entry, 0x56, short) > 0))
            msil_genloc0_fatal();
        return TupMakeUserAddr(FUNC_AT(CurFunc, 0xa0, SSR**)[0]);
    }
    return 0;
}
MSIL_GENARG(MSILGenArgNum1, 1)
MSIL_GENARG(MSILGenArgNum2, 2)
MSIL_GENARG(MSILGenArgNum3, 3)

// ldc-style operand: an integer constant leaf of the given type; 'bytes' consumed
#define MSIL_READ_INT(nm, ctype, ty, bytes)                                                  \
    TUPLE* nm(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)                  \
    {                                                                                        \
        TUPLE* t = 0;                                                                        \
        if (!MSILInLabelScan) {                                                              \
            t = TupAlloc(TK_ICONST);                                                         \
            t->u.h.opcode = 0x275;                                                           \
            t->u.h.type = ty;                                                                \
            t->u.icon.value = (__int64)*(ctype*)*pp;                                         \
        }                                                                                    \
        *remaining -= bytes;                                                                 \
        *pp += bytes;                                                                        \
        return t;                                                                            \
    }
// 10c956e0
MSIL_READ_INT(MSILReadI1, signed char, 0x1004, 1)
// 10c95750
MSIL_READ_INT(MSILReadI4, int, 0x1004, 4)
// 10c957c0
MSIL_READ_INT(MSILReadI8, __int64, 0x1008, 8)
// 10c95830
MSIL_READ_INT(MSILReadU1, unsigned char, 0x2004, 1)
// 10c958a0
MSIL_READ_INT(MSILReadU2, unsigned short, 0x2004, 2)
// 10c95910 (the original builds the constant and drops it: the result register is not set)
void MSILReadU4(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    if (!MSILInLabelScan) {
        TUPLE* t = TupAlloc(TK_ICONST);
        t->u.h.opcode = OPICONST;
        t->u.h.type = 0x2004;
        t->u.icon.value = *(unsigned*)*pp;
    }
    *remaining -= 4;
    *pp += 4;
}

// 10c95960
void MSILReadR4(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    if (!MSILInLabelScan) {
        REALT v;
        TUPLE* t;
        _FMr4_rt((const float*)*pp, &v);
        t = TupAlloc(TK_FCONST);          // TupMakeFloatConst inlined (codegen 10)
        TUP_AT(t, 0x18, unsigned) = v.w[0];
        TUP_AT(t, 0x1c, unsigned) = v.w[1];
        TUP_AT(t, 4, unsigned) = OPFCONST;
        TUP_AT(t, 0xa, unsigned short) = 0x5004;
        TUP_AT(t, 0x20, unsigned) = v.w[2];
    }
    *remaining -= 4;
    *pp += 4;
}

// 10c959e0
void MSILReadR8(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    if (!MSILInLabelScan) {
        double d = *(double*)*pp;                    // explicit double home (codegen 7)
        REALT v;
        TUPLE* t;
        _FMputrt(&v, 8, d);
        t = TupAlloc(TK_FCONST);              // TupMakeFloatConst inlined (codegen 10)
        TUP_AT(t, 0x18, unsigned) = v.w[0];
        TUP_AT(t, 0x1c, unsigned) = v.w[1];
        TUP_AT(t, 4, unsigned) = OPFCONST;
        TUP_AT(t, 0xa, unsigned short) = 0x5008;
        TUP_AT(t, 0x20, unsigned) = v.w[2];
    }
    *remaining -= 8;
    *pp += 8;
}

// 10c95a70
TUPLE* MSILReadToken(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    unsigned token = *(unsigned*)*pp;
    TUPLE* t;

    if (!MSILInLabelScan) {
        NOINL
        t = MSILMakeSymTupleFromToken(scope, token);   // out-of-line call in the original (codegen 41/46)
        INL
    } else {
        unsigned rva;
        if (!Entry && (token & 0xff000000) == 0x4000000 && (rva = IMetaGetFieldRVA(scope, token)) != 0)
            MSILAddRVA(rva, token);     // a static field with initial data
        t = 0;
    }
    *remaining -= 4;
    *pp += 4;
    return t;
}

// 10c95af0
TUPLE* MSILMakeSymTupleFromToken(CILMETASCOPE* scope, unsigned token)
{
    SYM* s;
    TUPLE* t;
    SSR* ssr = (SSR*)MSILMakeTokenSym(scope, token, IMetaIsMethodToken(scope, token));

    if (ssr->cls == 4) {
        t = TupAlloc(4);                                   // TupMakeCodeAddr inlined (codegen 10)
        TUP_AT(t, 4, unsigned) = OPEXTERNAL;
        TUP_AT(t, 0xa, unsigned short) = TyPtrType;
        TUP_AT(t, 0x10, unsigned) = token;
        TUP_AT(t, 0x18, SSR*) = ssr;
        return t;
    }
    s = SymMakeUserVar(ssr);
    t = TupAlloc(2);                                       // TupMakeSym inlined
    TUP_AT(t, 0xa, unsigned short) = TyPtrType;
    TUP_AT(t, 4, unsigned) = OPGLOBAL;
    TUP_AT(t, 0x18, SYM*) = s;
    return t;
}

// 10c95b60: the SSR (class 1 data / class 4 function) standing for a metadata token, created on first use
SSR* MSILMakeTokenSym(CILMETASCOPE* scope, unsigned token, int isMethod)
{
    char buf[0x1140];
    const char* name;
    const char* owner = 0;
    SSR* s;
    SSR* found;
    unsigned* pflags;

    found = (SSR*)MsilTokenMap(token);
    if (found)
        return found;
    if (isMethod) {
        unsigned sigflags, sigtype, a, flags;
        void* sig;
        SSR_FUNC* fs;

        name = (const char*)IMetaGetMethodInfo(scope, token, &sigflags, &sigtype, (int*)&sig, &flags, (char**)&owner, 4);
        {
            int ssz = ssr_sizeof(4);
            fs = (SSR_FUNC*)SsrFreeList[4];
            if (fs != 0) {
                SsrFreeList[4] = fs->hashNext;
                memset(fs, 0, ssz);
            } else {
                fs = (SSR_FUNC*)getmem(4, ssz);
            }
        }
        fs->cls = 4;
        fs->module = Module;
        if (Module->flags454 & 0x80)
            *(void**)((char*)fs + 0x4c) = getmem(4, 0x1d);
        if (!Key)
            fatal(0x37);
        {
            unsigned k = Key++;
            fs->key = k;
        }
        fs->subcls = 0;
        fs->attr = (fs->attr & ~0x1fu) | (sigflags & 0x1f);
        fs->feType = sigtype;
        fs->flags = flags;
        if (sig) {
            *(void**)(*(char**)((char*)fs + 0x4c) + 8) = sig;
            fs->flags |= 0x2000000;
        }
        fs->seg = *(SSR**)((char*)Module + 0x2cc);
        fs->attr = (fs->attr & 0xfffffe9f) | 0x80;
        *(unsigned*)(*(char**)((char*)fs + 0x4c) + 0x10) = token;
        *(unsigned char*)(*(char**)((char*)fs + 0x4c) + 0x14) = IMetaGetMethodType(scope, token);
        s = putsym(Symtab0, (SSR*)fs);
        if (s != (SSR*)fs)
            return s;
        SsrSegmap(s);
        pflags = &s->flags;
    } else {
        name = (const char*)IMetaGetName(scope, token, (char**)&owner);
        s = newnametab(Symtab0, 3, 4, 2, 4, 1, 0, 0);
        s->subcls = 0;
        if (!name) {
            sprintf_s(buf, 0x1130, "U%x", s->key);
            name = buf;
            owner = 0;
        }
        s->flags |= 0x1000000;
        pflags = &s->flags;
        *(unsigned*)((char*)s + 0x47) = token;
    }
    *pflags |= 0x200000;
    WvmHashStoreToken(token, s);
    if (owner && *owner && strcmp(owner, "GlobalFunction") != 0 && strcmp(owner, "<UNKNOWN>") != 0)
        sprintf_s(buf, 0x1130, "%s::%s", owner, name);
    s->name = symnames(s, (char*)name, 4);
    return s;
}

// 10c95df0: ldsfld address operand of a static with initial data: look the RVA up in the map
TUPLE* MSILReadRVA(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    unsigned rva = *(unsigned*)*pp;

    if (!MSILInLabelScan) {
        RVAMapStruct* e;
        TUPLE* t;
        for (e = (RVAMapStruct*)MsilRvaList; e && e->rva != rva; e = e->next)
            ;
        t = TupMakeUserAddr(*(SSR**)((char*)e + 0xc));   // va is at +0xc in the original layout
        *remaining -= 4;
        *pp += 4;
        return t;
    }
    MSILAddRVA(rva, 0);
    *remaining -= 4;
    *pp += 4;
    return 0;
}

// 10c95e50: record 'rva' (sorted, no duplicates) with the section it falls in
static RVAMapStruct* MsilRvaLast;         // cached tail node (0x10d43b1c in the original)
void MSILAddRVA(unsigned long rva, int token)
{
    RVAMapStruct* n;
    RVAMapStruct** pp;
    RVAMapStruct* e;

    if (MsilRvaLast != 0 && rva >= MsilRvaLast->rva) {
        pp = (RVAMapStruct**)MsilRvaLast;    // start after the cached tail
    } else {
        pp = (RVAMapStruct**)&MsilRvaList;
        e = (RVAMapStruct*)MsilRvaList;
        for (;;) {
            if (!e)
                break;
            if (rva <= e->rva)
                break;
            pp = &e->next;
            e = e->next;
        }
    }
    if (*pp && rva == (*pp)->rva)
        return;
    n = (RVAMapStruct*)getmem(0, 0x14);
    n->rva = rva;
    NOINL
    n->va = MSILGetRvaMapElem(rva);       // original calls it out of line (codegen 41/46)
    INL
    ((int*)n)[4] = token;
    n->next = *pp;
    *pp = n;
    if (n->next == 0)
        MsilRvaLast = n;
}

// 10c95ec0: switch operand: a count and that many displacements, as a list of constants
TUPLE* MSILReadSwitch(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    int n = *(int*)*pp;
    TUPLE* head = 0;
    TUPLE* tail = 0;

    *remaining -= 4;
    *pp += 4;
    if (MSILInLabelScan) {
        *remaining -= n * 4;
        *pp += n * 4;
        return 0;
    }
    while (n != 0) {
        TUPLE* t;
        NOINL
        t = MSILReadI4(scope, pp, remaining);   // original calls it out of line (codegen 11)
        INL
        n--;
        if (tail)
            tail->u.h.next = t;
        else
            head = t;
        tail = t;
    }
    return head;
}

#define MSIL_GENCONST(nm, v)                                                                 \
    TUPLE* nm(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)                  \
    {                                                                                        \
        if (MSILInLabelScan)                                                                 \
            return 0;                                                                        \
        return TupMakeIntConst(0x1004, v);                                                   \
    }
// 10c95f40, 10c95f80, 10c95fd0, 10c96020, 10c96070, 10c960c0, 10c96110, 10c96160, 10c961b0, 10c96200
TUPLE* MSILGenConstM1(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    TUPLE* t;
    if (MSILInLabelScan)
        return 0;
    t = TupAlloc(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = 0x1004;
    t->u.icon.value = -1;
    return t;
}
MSIL_GENCONST(MSILGenConst0, 0)
MSIL_GENCONST(MSILGenConst1, 1)
MSIL_GENCONST(MSILGenConst2, 2)
MSIL_GENCONST(MSILGenConst3, 3)
MSIL_GENCONST(MSILGenConst4, 4)
MSIL_GENCONST(MSILGenConst5, 5)
MSIL_GENCONST(MSILGenConst6, 6)
MSIL_GENCONST(MSILGenConst7, 7)
MSIL_GENCONST(MSILGenConst8, 8)

// 10c96250: annotation phi: skips a length byte and 'n' pairs
TUPLE* MSILReadAnnPhi(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining)
{
    unsigned n = **pp * 2;
    *remaining -= 1 + n;
    *pp += 1 + n;
    return 0;
}

// 10c96270: map the PE image of the managed module, read relocations, create the entry points and globals
void MSILInit(struct tagMOD* mod, unsigned short* path, struct tagSYMBOL** firstEntry, unsigned short flags)
{
    unsigned short full[262];
    unsigned short* filePart;
    HANDLE hFile, hMap;
    char* base;
    char* nt;
    char* cor;
    void* metaData;
    MODULE* m = Module;

    if (P2StartKey == 0)
        P2StartKey = Key = 100;
    m->flags44c ^= ((MSILDebug << 13) ^ m->flags44c) & 0x2000;
    LongTypeIndex = 1;
    MSILEntryRva = 0;
    MSILFirstEntry = 0;
    C2_ASSERT(GetFullPathNameW(path, 0x104, full, &filePart) != 0, 0x154c);
    hFile = CreateFileW(full, 0x80000000, 1, 0, 3, 0, 0);
    if (hFile == (HANDLE)-1)
        io_fatal(0x53, (wchar_t*)path, L"Unable to open file");
    hMap = CreateFileMappingW(hFile, 0, 2, 0, 0, 0);
    C2_ASSERT(hMap != 0, 0x1554);
    base = (char*)MapViewOfFile(hMap, 4, 0, 0, 0);
    C2_ASSERT(base != 0, 0x1557);
    m->metaView = base;
    nt = base + *(int*)(base + 0x3c);
    *(char**)((char*)m + 0x2e4) = nt + *(unsigned short*)(nt + 0x14) + 0x18;     // first section header
    if (*(short*)(nt + 0x18) == 0x10b)
        MsilMapNTHeader32To64((struct _IMAGE_NT_HEADERS*)nt, (struct _IMAGE_NT_HEADERS64*)nt);   // [I] 64-bit copy
    *(char**)((char*)m + 0x2e0) = nt;
    cor = (char*)MSILRvaToVa(m->metaView, *(unsigned*)(nt + 0x88 + 0x70));     // CLR header
    if (!(*(unsigned char*)(cor + 0x10) & 2) && *(short*)(nt + 4) == 0x14c)
        m->flags444 &= ~8u;
    else {
        m->flags444 |= 8;
        FWvmSafe = 0;
    }
    C2_ASSERT(*(unsigned char*)(cor + 0x10) & 1, 0x158b);
    {
        int entry = *(int*)(cor + 0x14);
        unsigned i;
        char* sect;

        if (entry == -0x33333334)
            entry = 0;
        else if (entry)
            MSILEntryRva = entry;
        metaData = (void*)MSILRvaToVa(m->metaView, *(unsigned*)(cor + 8));
        C2_ASSERT(metaData != 0, 0x1596);
        MSILRvaCount = *(unsigned short*)(nt + 6);
        MSILRvaMap = getmem(4, MSILRvaCount << 5);
        MSILInitRvaMapElem(m->metaView);
        MsilRvaList = 0;
        MSILAddRVA(0, 0);
        sect = nt;
        for (i = 0; i < *(unsigned*)(sect + 0x84); i++)
            if (*(int*)(sect + 0x88 + i * 8 + 4))
                MSILAddRVA(*(int*)(sect + 0x88 + i * 8), 0);
        IMetaExeReadInit((CILMETASCOPE*)((char*)m + 0x2dc), full, metaData, *(unsigned*)(cor + 0xc));
        // base relocations and the vtable fixups become RVA map entries (details elided in this draft: see md)
        TyPtrType = 0x1004;
        FilenameG = MainMod.name;
        m->glByte = IMetaExtractLanguage((CILMETASCOPE*)((char*)m + 0x2dc));
        MSILInLabelScan = 1;
        IMetaEnumerateDefdMethods((CILMETASCOPE*)((char*)m + 0x2dc), 0, entry);
        MSILCreateGlobalVars(mod);
        MSILInLabelScan = 0;
        CloseHandle(hMap);
        CloseHandle(hFile);
        *firstEntry = (struct tagSYMBOL*)MSILFirstEntry;
        *(void**)((char*)m + 0x2e0) = 0;
    }
}

// 10c96750: copy a PE32 optional header (and the rest of the NT headers) into the PE32+ layout
void MsilMapNTHeader32To64(struct _IMAGE_NT_HEADERS* from, struct _IMAGE_NT_HEADERS64* to)
{
    unsigned* d = (unsigned*)to;
    unsigned* s = (unsigned*)from;
    int i;

    d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5];
    *(unsigned short*)(d + 6) = *(unsigned short*)(s + 6);
    *((unsigned char*)d + 0x1a) = *((unsigned char*)s + 0x1a);
    *((unsigned char*)d + 0x1b) = *((unsigned char*)s + 0x1b);
    d[7] = s[7]; d[8] = s[8]; d[9] = s[9]; d[10] = s[10]; d[11] = s[11];
    d[12] = s[13];                  // ImageBase (low); the 32-bit BaseOfData at s[12] is dropped
    d[13] = 0;
    d[14] = s[14]; d[15] = s[15];
    *(unsigned short*)(d + 16) = *(unsigned short*)(s + 16);
    *(unsigned short*)((char*)d + 0x42) = *(unsigned short*)((char*)s + 0x42);
    *(unsigned short*)(d + 17) = *(unsigned short*)(s + 17);
    *(unsigned short*)((char*)d + 0x46) = *(unsigned short*)((char*)s + 0x46);
    *(unsigned short*)(d + 18) = *(unsigned short*)(s + 18);
    *(unsigned short*)((char*)d + 0x4a) = *(unsigned short*)((char*)s + 0x4a);
    d[19] = s[19]; d[20] = s[20]; d[21] = s[21]; d[22] = s[22];
    *(unsigned short*)((char*)d + 0x5e) = *(unsigned short*)((char*)s + 0x5e);
    d[24] = s[24];
    d[25] = 0; d[26] = s[25]; d[27] = 0; d[28] = s[26]; d[29] = 0; d[30] = s[27]; d[31] = 0;
    d[32] = s[28];
    d[33] = s[29];
    memcpy(d + 0x22, s + 0x1e, 0x20 * sizeof(unsigned));   // the 16 data directories
    (void)i;
}

// 10c96860: "?name@@<sig>" or "?type.name@@<sig>" mangled name
void MSILCreateSymbolName(char* const buf, unsigned long cap, char* typeName, char* name, unsigned char const* sig,
                          unsigned long sigLen)
{
    unsigned n = (unsigned)strlen(name) + 3;

    if (typeName != 0) {
        n += (unsigned)strlen(typeName) + 1;
        if (n < 0x101f)
            sprintf_s(buf, 0x101f, "?%s.%s@@", typeName, name);
        else { Nerrors++; fatal(1, ICE_FILE, 0x1678); }
    } else {
        if (n < 0x101f)
            sprintf_s(buf, 0x101f, "?%s@@", name);
        else { Nerrors++; fatal(1, ICE_FILE, 0x167e); }
    }
    MSILCreateNameFromSig(buf + n, 0x101f - n, sig, sigLen);
}

// 10c96930: hex-encode the signature (uppercase hex digits; 'A'-based letters) after the name, with a
// running counter appended when it was truncated
static unsigned short MsilNameCounter;     // 0x10d06a24

void MSILCreateNameFromSig(char* const out, unsigned long cap, unsigned char const* sig, unsigned long sigLen)
{
    unsigned n = sigLen;
    int truncated = cap <= n * 2 + 1;
    char* p = out;

    if (truncated)
        n = (cap >> 1) - 6;
    for (; n != 0; n--, sig++, p += 2) {
        unsigned char hi = *sig >> 4;
        p[0] = hi < 10 ? hi + '0' : hi + 'A';
        {
            unsigned char lo = *sig & 0xf;
            p[1] = lo < 10 ? lo + '0' : lo + 'A';
        }
        p[2] = 0;
    }
    if (!truncated) {
        *p = 0;
        return;
    }
    {
        unsigned char b0 = (unsigned char)MsilNameCounter, b1 = (unsigned char)(MsilNameCounter >> 8);
        unsigned char h0 = b0 >> 4, l0 = b0 & 0xf, h1 = b1 >> 4, l1 = b1 & 0xf;
        p[0] = h0 < 10 ? h0 + '0' : h0 + 'A';
        p[1] = l0 < 10 ? l0 + '0' : l0 + 'A';
        p[2] = h1 < 10 ? h1 + '0' : h1 + 'A';
        p[3] = l1 < 10 ? l1 + '0' : l1 + 'A';
        p[4] = 0;
        MsilNameCounter++;
    }
}

// 10c96a00: define a function SSR for a method of the managed image
void MSILCreateSsrExtEntry(char* typeName, char* name, unsigned int flags, unsigned int sigType, unsigned int nargs,
                           struct tagCORSIG* sig, int sigRet, unsigned long rva, void* meta, int bodySize,
                           char callconv, unsigned char const* sigBytes, unsigned long sigLen)
{
    int size = ssr_sizeof(0xe);
    SSR_FUNC* s = (SSR_FUNC*)SsrFreeList[0xe];

    if (s != 0) {
        SsrFreeList[0xe] = s->hashNext;
        memset(s, 0, size);
    } else {
        s = (SSR_FUNC*)getmem(4, size);
    }
    s->cls = 0xe;
    s->module = Module;
    if (Module->flags454 & 0x80)
        *(void**)((char*)s + 0x4c) = getmem(4, 0x1d);
    s->cls = 4;
    if (!Key)
        fatal(0x37);
    s->key = Key++;
    s->attr = (s->attr & ~0x1fu) | (sigType & 0x1f);
    s->subcls = 0;
    s->feType = (int)nargs;
    s->flags = flags | 0x200000;
    if (sig) {
        *(struct tagCORSIG**)(*(char**)((char*)s + 0x4c) + 8) = sig;
        s->flags |= 0x2000000;
    }
    s->seg = *(SSR**)((char*)Module + 0x2cc);
    s->attr = (s->attr & 0xfffffebf) | 0x40a0;
    s->f56 = (unsigned short)sigRet;
    ((unsigned*)s)[0x14] = 0x10024;
    ((unsigned*)s)[0x28] = rva;
    *(unsigned long*)(*(char**)((char*)s + 0x4c) + 0x10) = rva;
    ((unsigned*)s)[0x16] = (unsigned)meta;
    *(unsigned char*)(*(char**)((char*)s + 0x4c) + 0x14) = (unsigned char)callconv;
    *((unsigned char*)s + 0x8e) ^= (bodySize * 8 ^ *((unsigned char*)s + 0x8e)) & 8;
    MSILCreateSymbolName((char*)TmpBufName, 0, typeName, name, sigBytes, sigLen);
    s->name = symnames((SSR*)s, (char*)TmpBufName, 4);
    MsilEntryCount++;
    if (putsym(Symtab0, (SSR*)s) == (SSR*)s) {
        SsrSegmap((SSR*)s);
        WvmHashStoreToken(rva, (SSR*)s);
        if (MsilLastEntry == 0) {
            s->entryNext = Eentry_list;
            Eentry_list = s;
        } else {
            s->entryNext = MsilLastEntry->entryNext;
            MsilLastEntry->entryNext = s;
        }
        MsilLastEntry = s;
        if ((int)rva == MSILEntryRva)
            MSILFirstEntry = s;
    }
}

// 10c96bd0: one SSR "GlobalVar<n>" per data RVA-map entry, with its initial bytes and relocation records, then
// the cross references between them (draft: the init-record list surgery is summarised, see msil.md)
void MSILCreateGlobalVars(struct tagMOD* mod)
{
    RVAMapStruct* e;
    int n = 0;
    char name[260];

    for (e = (RVAMapStruct*)MsilRvaList; e; e = e->next, n++) {
        SSR* v;
        unsigned size;
        char* copy;

        if (((int*)e)[4] == 0)
            continue;
        size = 0;           // distance to the next map entry in the same section (or the section end)
        v = newnametab(Symtab0, 6, size, 2, 4, 4, 0x900, 0);
        v->flags &= ~0x800u;
        v->subcls = 0;
        sprintf_s(name, sizeof(name), "GlobalVar%d", n);
        v->name = (char*)getmem(4, (int)strlen(name) + 1);
        strcpy_s(v->name, strlen(name) + 1, name);
        e->f0c = (int)v;
        v->flags |= 0x200000;
        *(unsigned*)((char*)v + 0x47) = ((unsigned*)e)[4];
        datalloc(v);
        to_be_emitted_aux(v, 1);
        (void)copy;
    }
    freelst(&Pools[7]);
    MsilClearInitLists();
}

// 10c97260: build the FUNC and tuple stream of one managed method
FUNC* MSILReadProc(struct tagMOD* mod, struct tagSYMBOL* entry)
{
    SSR_FUNC* ent = (SSR_FUNC*)Entry;
    int lowered = (ent == 0);
    FUNC* f;
    unsigned nLocals = 0, nEh = 0;
    unsigned localFlags = 0;
    void *body = 0, *lines = 0, *ehm = 0;
    int nBody = 0, nLines = 0;
    char** names = 0;
    TUPLE *b0, *b1, *entryT, *exitT, *lab;
    SSR* savedSymtab;
    LABELOFFSETLIST* dummy;

    MSILHasTry = 0;
    if (!lowered) {
        // method body, local signature, EH table and line table of the entry from the metadata
        IMetaGetFuncData(ent->exOff, 0, &Module->metaView, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        IMetaExtractDebugInfo((CILMETASCOPE*)((char*)Module + 0x2dc), *(unsigned long*)(*(char**)((char*)ent + 0x4c) + 0x10),
                              (COMLINEINFO**)&lines, (unsigned*)&nLines, &names, nLocals, 0);
    }
    f = (FUNC*)getmem(0, 0xc4);
    CurFunc = f;
    FUNC_AT(f, 0, SSR_FUNC*) = ent;
    f->symtab = (SSR**)getmem(0, 0x1000);
    f->flags2 ^= (localFlags << 12 ^ f->flags2) & 0x1000;
    if (Module->flags44c & 0x2000) {
        f->lineInfo = getmem(0, 0x18);
        *(unsigned short*)getmem(0, 0x18) = 1;
    }
    if (!lowered) {
        nLocals = MSILBuildLocalSyms(f, 0, 0, 0, 0, nLocals, 0);
        MSILBuildLocalSyms(f, 0, 0, 0, 0, ent->f56, 0);
    }
    IsVirtualLineNumber = 1;
    LineNumber = 0;
    LineOffset = 0;
    f->baseLine = 0;
    b0 = TupMakePragma(OPBLOCK);
    b0->u.ins.line = 0;
    b1 = TupMakePragma(OPBLOCK);
    b1->u.ins.line = 0;
    b0->u.h.next = b1;
    FgBuildNullFlowGraph(f, b0, b1, 3);
    entryT = TupAlloc(TK_ENTRY);
    entryT->u.ins.line = LineOffset16;
    entryT->u.h.opcode = OPENTRY;
    exitT = TupMakeExit(0);
    TupInsertBefore(b1, exitT);
    // formals
    if (ent->f56 > 0) {
        int i;
        for (i = 0; i < ent->f56; i++) {
            SYM* s = SymMakeUserVar(FUNC_AT(f, 0xa0, SSR**)[i]);
            TUPLE* l = TupAlloc(TK_REG + 0);
            l->u.h.opcode = SymExtractOpcode[s->kind];
            l->u.h.type = s->ty;
            l->u.sym.u.sym = s;
            l->u.leaf.lflags |= 0x10;
            (void)l;
        }
    }
    TyPtrType = 0x1004;
    savedSymtab = Symtab;
    Symtab = (SSR*)f->symtab;
    lab = TupMakeLabel(newlabel());
    Symtab = savedSymtab;
    TupInsertBefore(exitT, lab);
    if (!lowered) {
        MSILBytesToTuples((CILMETASCOPE*)&Module->metaView, f, (unsigned char*)body, nBody, nEh,
                          (struct tagCOMEHMARKER*)ehm, (struct COMLINEINFO*)lines, nLines);
    } else {
        TUPLE* tgt = TupMakeCodeAddr(OPEXTERNAL, (SSR*)MSILFirstEntry);
        TupMakeBranch(OPGOTO, 0, lab, 0, 0, TupInsertBefore, exitT);
        (void)tgt;
    }
    // prolog-end / epilog markers carrying the local list
    {
        TUPLE* pe = TupMakePragma(0x2fa);
        TUPLE* ee = TupMakePragma(0x2fb);
        TupInsertAfter(entryT, pe);
        TupInsertBefore(lab, ee);
    }
    // optimisation settings
    if (!MSILOptSize && !MSILOptSpeed) {
        BottomOpt = 0;
        Globopt_flag = 0;
        Fpo_flag = 0;
        Speed = 1;
    } else {
        if (!(f->flags & 0x8100000) && !(ent->flags & 0x1000)) {
            BottomOpt = CGnodes != 0;
            Globopt_flag = 1;
            Fpo_flag = 1;
        } else {
            BottomOpt = 0;
            Globopt_flag = 0;
            Fpo_flag = 0;
        }
        Speed = MSILOptSize ? 0 : 1;
    }
    if (nLocals > 40000 || (f->flags2 & 0x4000))
        Fpo_flag = 0;
    f->pragstat |= 0x11080;
    PrecisionFlag = 1;
    if (MSILHasTry)
        MSILReorderEh(f);
    (void)dummy;
    return f;
}

// 10c98180: move each outermost OPPUSHSTATE (0x312) ... OPPOPSTATE (0x313) pair so the pop sits at the end
void MSILReorderEh(FUNC* f)
{
    TUPLE* end = *(TUPLE**)((char*)(*(char***)((char*)f + 8))[1] + 0x20);
    TUPLE* tail = end->u.ins.prev->u.ins.prev;          // (the tuple before the exit's predecessor)
    TUPLE* t = **(TUPLE***)(**(char***)((char*)f + 8) + 0x1c);
    TUPLE* push = 0;
    int depth = 0;
    TUPLE* nx;

    for (; t != end; t = nx) {
        nx = t->u.h.next;
        if (t->u.h.kind != TK_PRAGMA)
            continue;
        if (t->u.h.opcode == 0x312) {
            if (depth == 0) {
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
                push = nx;
            }
            depth++;
        } else if (t->u.h.opcode == 0x313) {
            if (depth == 1) {
                TUPLE* prev = t->u.ins.prev;
                TUPLE* before = tail;
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
                if (push->u.ins.prev)
                    push->u.ins.prev->u.h.next = prev->u.h.next;
                if (prev->u.h.next)
                    prev->u.h.next->u.ins.prev = push->u.ins.prev;
                t->u.ins.prev = before->u.ins.prev;
                before->u.ins.prev = t;
                t->u.h.next = before;
                t->u.ins.prev->u.h.next = t;
                push = 0;
            }
            depth--;
        }
    }
}

// 10c98260: one SSR per local (isLocal) or parameter, named Auto<n>/Param<n>; the frame offsets accumulate
unsigned int MSILBuildLocalSyms(FUNC* f, unsigned int* names, unsigned int* sizes, struct tagCORSIG** sigs, int size0,
                                int count, char** nameTab)
{
    SSR** out = (SSR**)getmem(7, count * 4);
    int i;
    int isLocal = (nameTab != 0);
    unsigned total = 0;
    char nm[20];

    if (!isLocal) {
        FUNC_AT(f, 0xa0, SSR**) = out;
    } else {
        FUNC_AT(f, 0x9c, SSR**) = out;
        FUNC_AT(f, 0x98, int) = count;
    }
    for (i = 0; i < count; i++) {
        SSR* s = (SSR*)getmem(0, ssr_sizeof(1));
        const char* fmt = 0;

        s->fl32 |= 0x10;
        s->module = Module;
        s->cls = 1;
        if (!Key)
            fatal(0x37);
        s->key = Key++;
        s->subcls = 0;
        if (!isLocal) {
            s->attr = (s->attr & 0xfffeffff) | 0xc000;
            ((unsigned char*)s)[0x5e] = 1;
            fmt = "Param%d";
        } else {
            s->attr = (s->attr & 0xfffe7fff) | 0x4000;
            ((unsigned char*)s)[0x5e] = 2;
            if (!names || !names[i])
                fmt = "Auto%d";
        }
        if (fmt)
            sprintf_s(nm, sizeof(nm), fmt, i);
        s->name = symnames(s, nm, 0);
        s->attr = (s->attr & ~0x1fu) | ((unsigned)(size_t)sigs & 0x1f);
        s->size = sizes ? (int)sizes[i] : 0;
        s->attr = (s->attr & 0xfffffe9f) | 0x80;
        if (((s->attr & 0x1f) == 5) && s->size == 8)
            s->attr = (s->attr & 0xe7fffe9f) | 0x6000080;
        else if (s->size < 4)
            s->attr = s->size == 2 ? (s->attr & 0xe3fffe9f) | 0x2000080 : (s->attr & 0xe1fffe9f) | 0x80;
        else
            s->attr = (s->attr & 0xe5fffe9f) | 0x4000080;
        out[i] = putsym(f->symtab, s);
        if (isLocal)
            datalloc(out[i]);
        total += s->size;
    }
    return total;
}

// 10c984c0: copy the PE section headers into the RVA map (32 bytes per section)
void MSILInitRvaMapElem(CILMETASCOPE* scope)
{
    int i;
    char* sect = *(char**)((char*)scope + 8) + 0x14;

    for (i = 0; i < MSILRvaCount; i++, sect += 0x28) {
        size_t n;
        *(unsigned*)((char*)MSILRvaMap + i * 0x20 + 4) = *(unsigned*)(sect - 8);    // VirtualAddress
        *(unsigned*)((char*)MSILRvaMap + i * 0x20 + 8) = *(unsigned*)sect;          // PointerToRawData
        *(unsigned*)((char*)MSILRvaMap + i * 0x20 + 0xc) = *(unsigned*)(sect - 4);  // SizeOfRawData
        *(unsigned*)((char*)MSILRvaMap + i * 0x20 + 0x10) = *(unsigned*)(sect - 0xc);
        n = strlen(sect - 0x14) + 1;
        *(char**)((char*)MSILRvaMap + i * 0x20 + 0x14) = (char*)getmem(4, n);
        strcpy_s(*(char**)((char*)MSILRvaMap + i * 0x20 + 0x14), n, sect - 0x14);
        *(unsigned*)((char*)MSILRvaMap + i * 0x20 + 0x18) = *(unsigned*)(sect + 0x10);
    }
}

// 10c98560: the section (map entry) containing rva: the one with the largest start <= rva
struct RVAMapStruct* MSILGetRvaMapElem(unsigned long rva)
{
    unsigned bestStart = 0;
    int best = -1, i = 0;
    unsigned* p;

    if (MSILRvaCount > 0) {
        p = (unsigned*)((char*)MSILRvaMap + 4);
        do {
            if (*p <= rva && *p > bestStart) {
                bestStart = *p;
                best = i;
            }
            i++;
            p += 8;
        } while (i < MSILRvaCount);
    }
    return (RVAMapStruct*)((char*)MSILRvaMap + best * 0x20);
}

// 10c985b0: index of the section header containing rva (and the header through *out), -1 when none
int MSILRvaToSection(struct _IMAGE_SECTION_HEADER* sect, struct _IMAGE_NT_HEADERS64* nt, void* unused, unsigned long rva,
                     struct _IMAGE_SECTION_HEADER** out)
{
    unsigned i;
    unsigned nsect = *(unsigned short*)((char*)nt + 6);

    for (i = 0; i < nsect; i++, sect = (struct _IMAGE_SECTION_HEADER*)((char*)sect + 0x28)) {
        unsigned va = *(unsigned*)((char*)sect + 0xc), size = *(unsigned*)((char*)sect + 0x10);
        if (rva >= va && rva < va + size) {
            if (out)
                *out = sect;
            return (int)i;
        }
    }
    return -1;
}

// 10c985f0: map an RVA to its address in the mapped image
void* MSILRvaToVa(CILMETASCOPE* scope, unsigned long rva)
{
    struct _IMAGE_SECTION_HEADER* sect;
    char* m = (char*)scope;
    int i;
    NOINL
    i = MSILRvaToSection(*(struct _IMAGE_SECTION_HEADER**)(m + 8), *(struct _IMAGE_NT_HEADERS64**)(m + 4), 0, rva, &sect);
    INL

    if (i < 0)
        return 0;
    return *(char**)m + (rva - *(unsigned*)((char*)sect + 0xc)) + *(unsigned*)((char*)sect + 0x14);
}

// 10c98620: OPASM-style marker 0x2d6 becomes 0x406 in __try functions
void MSILLower(FUNC* f)
{
    TUPLE* end;
    TUPLE* t;
    TUPLE* nx;

    if (!(FUNC_AT(f, 0, SSR_FUNC*)->flags & 0x1000))
        return;
    end = *(TUPLE**)((char*)(*(char***)((char*)f + 8))[1] + 0x20);
    for (t = **(TUPLE***)(**(char***)((char*)f + 8) + 0x1c); t != end; t = nx) {
        nx = t->u.h.next;
        if (t->u.h.opcode == 0x2d6) {
            TUPLE* n = TupAlloc(16);
            TUPLE* p = t->u.ins.prev;
            n->u.h.iflags |= 1;
            n->u.h.opcode = 0x406;
            n->u.h.type = 0x8000;
            TupAppendSrcInstrMemRefRegs(n);
            n->u.ins.prev = p;
            t->u.ins.prev = n;
            n->u.h.next = t;
            if (p) p->u.h.next = n;
            n->u.ins.line = LineOffset16;
            n->u.h.next = t->u.h.next;
            if (t->u.h.next) t->u.h.next->u.ins.prev = n;
            TupFree(t);
        }
    }
}
