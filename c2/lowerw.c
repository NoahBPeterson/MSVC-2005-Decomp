// c2.dll lowerw.obj (F:\SP\vctools\compiler\utc\src\p2\wvm\lowerw.c): the /clr (managed, MSIL) lowering path.
// Rewrites the optimized tuple IL of a function into a stream of MSIL-opcode tuples (opcodes 0x315..0x477, one
// per CEE instruction): WvmCodegen drives WvmLower over every statement, WvmLoExpr/WvmLoOperand/WvmLoUnary/
// WvmLoBinary/WvmLoCall/WvmLoBranch/WvmLoIntrin push operands and emit the instruction onto the stream at
// WvmStreamTail, then the stack-level, temp elimination and EH finishing passes run. FIRST DRAFT: written from
// the Ghidra decompilation; see lowerw.md for per-function status and the [I] (inferred) places.
// Built as C, /O2 /Gr, /GL + /LTCG.
#include "c2.h"

#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\p2\\wvm\\lowerw.c"

/* ---- lowerw.obj helpers: to merge into tuple.h / il.h ---- */
#define LSYM(t)  ((SYM*)(t)->u.sym.u.sym)          // the SYM of a TK_SYM/TK_REG leaf: leaf +0x18
#define SRC(t)   ((t)->u.instr.src)                // +0x28
#define DST(t)   ((t)->u.instr.dst)                // +0x2c
#define KIND(t)  ((t)->u.h.kind)
#define OPC(t)   ((t)->u.h.opcode)
#define TYP(t)   ((t)->u.h.type)
#define TF(p, off, type) (*(type*)((char*)(p) + (off)))      // raw field access where no struct member is known yet
#define TKBIT_TY(ty) (1u << TY_CLASS(ty))
#define WB_USE(b) (*(SBV**)&(b)->spIn)           // [I] this module reuses the RA dword slots as SBV* (use/def/in/out)
#define WB_DEF(b) (*(SBV**)&(b)->spOut)
#define WB_IN(b)  (*(SBV**)&(b)->spGen)
#define WB_OUT(b) (*(SBV**)&(b)->spUse)
// the WvmCodegen stages: each runs with the line state cleared, as in the original [I]
#define WVM_STEP(x)  do { LineOffset = 0; x; } while (0)
#define WVM_CTRLC()  do { if (HandlingControlC) OKToHandleCtrlC(); } while (0)
#define SYM_OF(t)    ((SYM*)(t)->u.sym.u.sym)
#define OP_FIRSTWVM  0x315
#define FIRSTBB(f)   ((BLOCK*)(f)->fg->g.first)
#define LASTBB(f)    ((BLOCK*)(f)->fg->g.last)

/* ---- lowerw.obj types: to merge into il.h ---- */

/* ---- lowerw.obj globals: to merge into c2.h ---- */

static const unsigned char WvmEhEndKind[27] = { 0, 5, 1, 5, 1, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 2, 5, 5, 5, 5, 5, 5, 5, 3, 5 };

enum { ELEMENT_TYPE_I1 = 4, ELEMENT_TYPE_U1, ELEMENT_TYPE_I2, ELEMENT_TYPE_U2, ELEMENT_TYPE_I4, ELEMENT_TYPE_U4,
       ELEMENT_TYPE_I8, ELEMENT_TYPE_U8, ELEMENT_TYPE_R4, ELEMENT_TYPE_R8, ELEMENT_TYPE_STRING = 0xe, ELEMENT_TYPE_BYREF = 0x10, ELEMENT_TYPE_CLASS = 0x12, ELEMENT_TYPE_FNPTR = 0x1b,
       ELEMENT_TYPE_CMOD_REQD = 0x1f };

/* ---- lowerw.obj's own functions: prototypes from c2sigs.py (to merge into c2.h where other modules call them) ---- */

/* ---- prototypes of other modules called from here: to merge into c2.h ---- */

// ======================================================================================================
// Functions, in address order
// ======================================================================================================

// 10c74f10
void WvmInit(void)
{
    MODULE* m;

    FWvmManagedNative = 0;
    WvmSetReferenceOpcodes();
    for (m = ModListHead; m; m = m->next) {
        Modulename = m->name;
        if (m->flags454 & 0x80) {       // the module with managed (MSIL) code
            int key;
            WvmCreateIndirCallSymbol();
            if (Key == 0)
                fatal(0x37);
            key = Key++;
            WvmFuncPtrRelocsKey = key;
            WvmFuncPtrRelocs = newseg(".rdata$ilfixup", "WVMFUNCPTRRELOCS", key, 0x18);
            SSR_FIELD(WvmFuncPtrRelocs, 0x4c, u8) = 0;
            WvmFuncPtrRelocs->seg = (SSR*)&NogroupRec;
            SSR_FIELD(WvmFuncPtrRelocs, 0x43, int) = 4;
            SSR_FIELD(WvmFuncPtrRelocs, 0x4b, u8) = 1;
            FWvmMbRequiresIndir = 0;
            return;
        }
    }
}

// 10c74fb0: the symbol "<indirect>" (data, key from _Key) calls through function pointers are made against
void WvmCreateIndirCallSymbol(void)
{
    int size = ssr_sizeof(1);
    SSR* s = SsrFreeList[1];
    char* name;

    if (s != 0) {
        SsrFreeList[1] = s->hashNext;
        memset(s, 0, size);
    } else {
        s = (SSR*)getmem(4, size);
    }
    s->cls = 1;
    s->module = Module;
    if (Key == 0)
        fatal(0x37);
    s->key = Key++;
    name = (char*)getmem(4, 11);
    strcpy(name, "<indirect>");
    s->fl32 |= 1;
    s->name = name;
    s->attr = (s->attr & 0xfffebe47) | 0x8047;
    SSR_FIELD(s, 0x58, u16) = 1;
    WvmIndirCallSymbol = s;
}

// 10c75070
void __fastcall WvmFuncInit(FUNC* f)
{
    SSR_FUNC* e;
    METAINFO* mi;

    if (MSILLowered == 0) {
        // two OPBLOCK sentinels the lowered MSIL stream is built between
        WvmStreamHead = TupMakeBlock();
        WvmStreamTail = TupMakeBlock();
        TupInsertAfter(WvmStreamHead, WvmStreamTail);
    }
    WvmEHLoInit();
    CoffTargetMachine = 0x14c;
    e = f->entry;
    mi = SSR_FIELD(e, 0x4c, METAINFO*);
    if ((Module->flags454 & MODFLAG2_CLRPURE) == 0 &&
        (mi == 0 || mi->kind < 0 || mi->kind > 5) && mi->f00 != 0 && mi->f04 == 0)
        CiEmitManagedToNativeEntryAddrData(mi);
    if ((Module->flags454 & MODFLAG2_CLRPURE) == 0 &&
        (mi == 0 || mi->kind < 0 || mi->kind > 5) && mi->sig != 0)
        SSR_FIELD(mi->sig, 0x50, u32) |= 0x20;
}

// 10c75150: fills the per-opcode encoding tables (3 bytes per opcode) from the 0x31 rows of WvmRefOpcodeTab.
// A row is six 12-byte entries {opcode, b0..b7}; each entry feeds a different mix of the tables [I names].
void WvmSetReferenceOpcodes(void)
{
    const WVMREFENT* e;
    int n;

    e = WvmRefOpcodeTab;
    n = 0x31;
    for (; n != 0; e += 6, n--) {
        int op;

        op = e[0].op;                                   // entry 0
        WvmTabA[op * 3 + 0] = e[0].b[0]; WvmTabA[op * 3 + 1] = e[0].b[1]; WvmTabA[op * 3 + 2] = e[0].b[2];
        WvmTabD[op * 3] = e[0].b[3];
        op -= OP_FIRSTWVM;
        WvmTabB[op * 3 + 0] = e[0].b[4];
        WvmTabB[op * 3 + 1] = e[0].b[5];

        op = e[1].op;                                   // entry 1
        WvmTabA[op * 3 + 0] = e[1].b[0]; WvmTabA[op * 3 + 1] = e[1].b[1]; WvmTabA[op * 3 + 2] = e[1].b[2];
        WvmTabD[op * 3] = e[1].b[3];
        WvmTabD[op * 3 + 1] = e[1].b[4];
        op -= OP_FIRSTWVM;
        WvmTabB[op * 3 + 1] = e[1].b[5];

        op = e[2].op;                                   // entry 2
        WvmTabA[op * 3 + 0] = e[2].b[0]; WvmTabA[op * 3 + 1] = e[2].b[1]; WvmTabA[op * 3 + 2] = e[2].b[2];
        WvmTabD[op * 3] = e[2].b[3];
        op -= OP_FIRSTWVM;
        WvmTabB[op * 3 + 0] = e[2].b[4];
        WvmTabB[op * 3 + 1] = e[2].b[5];

        op = e[3].op;                                   // entry 3
        WvmTabA[op * 3 + 0] = e[3].b[0]; WvmTabA[op * 3 + 1] = e[3].b[1]; WvmTabA[op * 3 + 2] = e[3].b[2];
        op -= OP_FIRSTWVM;
        WvmInstrEncodeStd[op * 3] = e[3].b[3];
        WvmTabB[op * 3 + 0] = e[3].b[4];
        WvmTabB[op * 3 + 1] = e[3].b[5];

        op = e[4].op;                                   // entry 4
        WvmTabA[op * 3 + 0] = e[4].b[0];
        op -= OP_FIRSTWVM;
        WvmInstrEncodeStd[op * 3 + 1] = e[4].b[1];
        WvmInstrEncodeStd[op * 3 + 2] = e[4].b[2];
        WvmInstrEncodeStd[op * 3] = e[4].b[3];
        WvmTabB[op * 3 + 0] = e[4].b[4];
        WvmTabB[op * 3 + 1] = e[4].b[5];

        op = e[5].op;                                   // entry 5
        op -= OP_FIRSTWVM;
        WvmInstrEncodeRef[op * 3] = e[5].b[0];
        WvmInstrEncodeStd[op * 3 + 1] = e[5].b[1];
        WvmInstrEncodeStd[op * 3 + 2] = e[5].b[2];
        WvmInstrEncodeStd[op * 3] = e[5].b[3];
        WvmTabB[op * 3 + 0] = e[5].b[4];
        WvmTabB[op * 3 + 1] = e[5].b[5];
    }
}

// 10c75330
void __fastcall WvmLowerSwitches(FUNC* f)
{
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* nx;

    while (t != end) {
        nx = t->u.h.next;
        if (t->u.h.opcode == OPSWITCH)
            WvmLoSwitch(f, t, 1);
        t = nx;
    }
}

// 10c75370
void __fastcall WvmLoCorrectCBranch(TUPLE* t)
{
    unsigned long r;
    if (t->u.h.opcode == 0x383 || t->u.h.opcode == 0x382) {     // brtrue / brfalse
        r = ((t->u.h.type & 0xf) != CC_EQ) + 0x382;
    } else {
        r = WvmMapCondcodeToOpcode(t, (u16)t->u.br.f38);
    }
    t->u.h.opcode = r;
}

// 10c753b0
void __fastcall WvmCodegen(FUNC* f)
{
    SSR_FUNC* e;
    void __declspec(noinline) __fastcall WvmLowerSwitches(FUNC* f);

    WvmFuncInit(f);
    if (MSILLowered == 0) {
        WVM_STEP(WvmCanon(f));
        WVM_STEP(WvmTypeTmps(f));
        WVM_STEP(WvmLower(f));
        SdsuIsValid = 0;
        WVM_CTRLC();
        if ((f->flags & FUNCF_NOOPT) == 0)
            FgDoLateFlowOpts(f, 0);
        LineOffset = 0;
        if (WvmHasSwitch) {
            WVM_STEP(WvmLowerSwitches(f));
        }
    } else {
        MSILLower(f);
    }
    if (FWvmSafe != 0 && (Module->flags444 & 4) == 0) {
        if (WvmFuncReturnsByRef((SSR*)f->entry)) {
            WVM_STEP(WvmStackAllocByRefReturnValues(f));
        }
    }
    WVM_STEP(WvmCalculateStackLevels(f));
    WVM_STEP(WvmEliminateTmps(f));
    e = f->entry;
    if ((e->flags & 0x1000) != 0 || (f->flags & 0x1c0000) != 0) {
        WVM_CTRLC();
        LineOffset = 0;
        WvmFinLowerExcept(f);
    }
    LineOffset = 0;
    WVM_STEP(WvmStackAlloc(f));
    WVM_CTRLC();
    LineOffset = 0;
    EncEmitFunc(f);
    LineOffset = 0;
    freememInl(14);
    freememInl(7);
}

// 10c75600
int __fastcall WvmFuncReturnsByRef(SSR* s)
{
    METAINFO* mi = SSR_FIELD(s, 0x4c, METAINFO*);
    int* sig = (int*)mi->sig;
    int off = IMetaSkipSigModifier(sig + 1, sig[0]);

    if (IMetaIsConstructor((char*)Module + 0x2dc, mi->token) == 0 && ((char*)sig)[4 + off] == 0x10)
        return 1;           // ELEMENT_TYPE_BYREF
    return 0;
}

// 10c75650: canonicalise the IL before lowering (MSIL side): float stores through a convert, struct temps
// promoted, returns funnelled to one exit (/Od), switches/branches fixed up.
void __fastcall WvmCanon(FUNC* f)
{
    TUPLE* sharedLabel = 0;         // local_20: label made for a OPGOTO-like branch (0x2c7) under /Od
    SBV* mbSyms = SbvCreateInl(8);  // bases already used by a struct copy that WvmTryMBCopyProp refused
    TUPLE* retTmp = 0;              // local_28: the return-value temp
    BLOCK* first = (BLOCK*)f->fg->g.first;
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t;
    TUPLE* nx;

    for (t = first->first->u.h.next; t != end; t = nx) {
        nx = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + t->u.ins.line;
        }
        switch (KIND(t)) {
        case TK_INSTR: {
            TUPLE* dst = DST(t);
            TUPLE* s;

            // a single-def temp assigned here and used by a compare/return later: keep the compare tree
            // next to its use
            if (dst && (TKBIT(dst) & TK_SYMREF_MASK) && LSYM(dst)->def != 0) {
                TUPLE* use = 0;
                TUPLE* hit = TupFindUseSym(t, LSYM(dst), &use);
                if (hit && (OPC(t) == OPCMP || OPC(hit) == OPRET)) {
                    TUPLE* p;
                    for (p = t->u.h.next; p != hit; p = p->u.h.next) {
                        if (TupIsStatementRoot(p)) {
                            WvmLowerSrcsToTmps(hit);
                            break;
                        }
                    }
                    if (OPC(t) == OPCMP && t->u.h.next != hit)
                        SduMoveTreeBefore(hit, t);
                }
            }
            dst = DST(t);
            if (dst) {
                // float (4 byte) result stored to a local/param/...: go through an explicit convert
                if (TY_CLASS(TYP(t)) == TYC_FLOAT && TY_SIZE(TYP(t)) == 4 &&
                    (Globopt_flag == 0 || (CurFunc->pragstat & 0x1000)) &&
                    KIND(dst) == TK_SYM &&
                    (LSYM(dst)->kind == SK_TMP || LSYM(dst)->kind == SK_AUTO ||
                     LSYM(dst)->kind == SK_PARAM || LSYM(dst)->kind == SK_TA)) {
                    if (OPC(t) == OPASSIGN) {
                        s = SRC(t);
                        if ((TKBIT(s) & TK_SYMREF_MASK) && LSYM(s)->def != 0 && OPC(LSYM(s)->def) != OPCONVERT) {
                            TUPLE* c = TupMakeTmpUnary(OPCONVERT, TYP(t), s, TupInsertBefore, t);
                            TupReplaceSrc(t, SRC(t), DST(c));
                        }
                    } else if (OPC(t) != OPCONVERT) {
                        TUPLE* r = TupMakeTmpReg(TYP(t));
                        TUPLE* c = TupMakeUnary(OPCONVERT, TYP(t), dst, r, TupInsertAfter, t);
                        if (TupHasVolatile(DST(t)))
                            TupVolatilize(c, 1);
                        TupReplaceDstMemOpt(t, DST(t), r);
                        LSYM(r)->def = t;
                    }
                }
            }
            if (OPC(t) == OPASSIGN) {
                // assign of a narrowing temp: fold the convert feeding it
                if ((TKBIT_TY(TYP(t)) & 0x1e) && TY_SIZE(TYP(t)) < 4) {
                    unsigned dk = TKBIT(DST(t));
                    if (dk & 0x7e) {
                        s = SRC(t);
                        if ((TKBIT(s) & TK_SYMREF_MASK) && LSYM(s)->def != 0 &&
                            ((dk & TK_SYMREF_MASK) == 0 || LSYM(DST(t))->def == 0)) {
                            TUPLE* d = LSYM(s)->def;
                            if (OPC(d) == OPCONVERT) {
                                TY st = SRC(d)->u.h.type;
                                if ((TKBIT_TY(st) & 0x1e) && TY_SIZE(TYP(d)) < TY_SIZE(st)) {
                                    TupReplaceSrcMemOpt(t, SRC(t), SRC(d));
                                    TupRemove(d);
                                }
                            }
                            goto lab_srcs;
                        }
                    }
                }
                if (KIND(SRC(t)) == TK_CODEADDR && KIND(DST(t)) != TK_INDIR) {
                    // address of a function stored to memory: the callee's signature decides the type
                    SYM* fs = LSYM(DST(t));
                    TUPLE* sr = SRC(t);
                    SSR* callee = sr->u.sym.u.ssr;
                    SSR* owner = fs->ssr;                   // the variable's symbol record: its own or its base's
                    if (owner == 0 || (owner->flags & 0x1000000) == 0) {
                        owner = fs->base->ssr;
                        if (owner == 0 || (fs != fs->base && (owner->attr & 0x40000) == 0))
                            break;
                    }
                    if (callee->flags & 0x2000000) {
                        CORSIG* cs = WvmGetNontrivialRetTypeFromSig(callee);
                        if (cs != 0 && (owner->flags & 0x2000000) != 0) {
                            CORSIG* os = (CORSIG*)ModGetCorSig(owner, (owner->attr >> 18) & 1);
                            if (*WvmCorsigSkipCMod(os) == 0x1b)
                                WvmGetRetTypeFromFnptrSig(os);
                            if (*WvmCorsigSkipCMod(cs) == 0x1b)
                                WvmGetRetTypeFromFnptrSig(cs);
                        }
                    }
                }
            } else if (OPC(t) == OPCONVERT) {
                if ((TKBIT_TY(TYP(t)) & 0x1e) && TY_SIZE(TYP(t)) < 4) {
                    TUPLE* sr = SRC(t);
                    if (TY_SIZE(sr->u.h.type) > TY_SIZE(TYP(t)) && (TKBIT_TY(sr->u.h.type) & 0x1e)) {
                        unsigned dk = TKBIT(DST(t));
                        if ((dk & 0x7e) && (TKBIT(sr) & TK_SYMREF_MASK) && LSYM(sr)->def != 0 &&
                            ((dk & TK_SYMREF_MASK) == 0 || LSYM(DST(t))->def == 0))
                            OPC(t) = OPASSIGN;
                    }
                }
            }
lab_srcs:
            // source temps that are tmp vars with no def and need an indirection
            for (s = SRC(t); s; s = s->u.h.next) {
                if (KIND(s) == TK_SYM && LSYM(s)->kind == SK_TMP && LSYM(s)->def == 0 && WvmSymRequiresIndir(LSYM(s)))
                    SymPromoteTmpvar(LSYM(s), 0);
            }
            break;
        }

        case TK_MBINSTR:
            if (OPC(t) == OPMBASSIGN) {
                TUPLE* dst = DST(t);
                if (WvmTryMBCopyProp(t, mbSyms, 1) == 0) {
                    unsigned dk = TKBIT(dst);
                    if ((dk & TK_SYMREF_MASK) && LSYM(dst)->def != 0) {
                        // single-def destination: the use takes the source instead, drop the copy
                        TUPLE* use = 0;
                        TUPLE* u = TupFindUseSym(DST(t), LSYM(dst), &use);
                        TupReplaceSrcMemOpt(u, use, SRC(t));
                        TupRemove(t);
                    } else {
                        if ((TKBIT(DST(t)) & TK_SYMREF_MASK) && LSYM(DST(t))->kind == SK_TMP)
                            WvmPromoteStructTemp(DST(t), WvmGetTypeSigSrc(t));
                        if ((TKBIT(SRC(t)) & TK_SYMREF_MASK) && LSYM(SRC(t))->kind == SK_TMP && LSYM(SRC(t))->def == 0)
                            WvmPromoteStructTemp(SRC(t), WvmGetTypeSigSrc(t));
                    }
                }
            }
            break;

        case TK_CALL:
            if ((t->u.call.callflags & 4) && (TKBIT(SRC(t)) & TK_SYMREF_MASK) && LSYM(SRC(t))->def != 0) {
                TUPLE* d = LSYM(SRC(t))->def;
                TupReplaceSrcMemOpt(t, SRC(t), SRC(d));
                TupRemove(d);
            }
            if (KIND(SRC(t)) == TK_INDIR) {
                TUPLE* c = TupMakeTmpUnary(OPCONVERT, 0, SRC(t), TupInsertBefore, t);
                TupReplaceSrc(t, SRC(t), DST(c));
            }
            if ((TY_CLASS(TYP(t)) == TYC_BLOCK || TY_CLASS(TYP(t)) == TYC_BLOCK7) && DST(t) != 0 &&
                KIND(DST(t)) != TK_SYMSET &&
                ((KIND(DST(t)) != TK_SYM && KIND(DST(t)) != TK_REG) || LSYM(DST(t))->base->def == 0) &&
                ((TKBIT(DST(t)) & TK_SYMREF_MASK) == 0 || LSYM(DST(t))->def == 0))
                WvmPromoteStructTemp(DST(t), WvmGetTypeSigCallSrc(t));
            break;

        case TK_RETURN:
            if (TY_CLASS(TYP(t)) == TYC_BLOCK || TY_CLASS(TYP(t)) == TYC_BLOCK7) {
                TUPLE* s = SRC(t);
                if ((KIND(s) == TK_INDIR &&
                     (s->u.mem.sym == 0 || (TKBIT(s->u.mem.base) & TK_SYMREF_MASK) == 0 ||
                      LSYM(s->u.mem.base)->def == 0 || KIND(LSYM(s->u.mem.base)->def) != TK_INTRINSIC ||
                      LSYM(s->u.mem.base)->def->u.intrin.intrin != 0x6ec)) ||
                    (KIND(s) == TK_SYM &&
                     ((OPC(s) == OPLOCAL + 0 && TY_CLASS(s->u.h.type) != TYC_BLOCK7) ||
                      WvmSymRequiresIndir(LSYM(s))))) {
                    WvmLowerSrcToTmp(t, SRC(t));
                    {
                        CORSIG* tsig = WvmGetTypeSigSrc(t);
                        if (tsig == 0) {
                            METAINFO* mi = SSR_FIELD(f->entry, 0x4c, METAINFO*);
                            tsig = (CORSIG*)mi->sig;
                        }
                        WvmPromoteStructTemp(SRC(t), tsig);
                    }
                }
            }
            if (Globopt_flag == 0) {
                METAINFO* mi = SSR_FIELD(f->entry, 0x4c, METAINFO*);
                void* sig = mi->sig;
                if (FWvmSafe != 0 && WvmFuncReturnsByRef((SSR*)f->entry))
                    break;
                if (KIND(t->u.h.next) != TK_EXIT) {
                    TUPLE* r;
                    if (retTmp == 0) {
                        retTmp = TupMakeTmpVar(TYP(t));
                        if ((TY_CLASS(TYP(retTmp)) == TYC_BLOCK || TY_CLASS(TYP(retTmp)) == TYC_BLOCK7) &&
                            TY_SIZE(TYP(retTmp)) == 0) {
                            TUPLE* s = SRC(t);
                            if ((TKBIT(s) & TK_SYMREF_MASK) && LSYM(s)->def != 0 &&
                                KIND(LSYM(s)->def) == TK_INTRINSIC && LSYM(s)->def->u.intrin.intrin == 0x21b) {
                                TUPLE* a = SRC(LSYM(s)->def);
                                TUPLE* src0 = SRC(LSYM(a)->def);
                                if (KIND(src0) == TK_REG)
                                    LSYM(retTmp)->size = LSYM(src0)->size;
                            }
                        }
                        SymPromoteTmpvar(LSYM(retTmp), 0);
                        SSR_FIELD(LSYM(retTmp)->ssr, 0x20, u32) |= 0x2000000;
                        SSR_FIELD(LSYM(retTmp)->ssr, 0x4f, void*) = sig;
                        if (FIsEntryPoint && TY_CLASS(TYP(t)) != TYC_NONE) {
                            // entry point returning a value: give the temp an initial 0 at the TK_ENTRY line
                            TUPLE* e;
                            int line = 0;
                            for (e = ((BLOCK*)f->fg->g.first)->first->u.h.next; e && KIND(e) != TK_ENTRY; e = e->u.h.next)
                                ;
                            for (; e; e = e->u.h.next) {
                                if (TUP_IS_INSTR(e) && e->u.ins.line != 0) {
                                    line = e->u.ins.line;
                                    LineOffset = line;
                                    LineNumber = f->baseLine + line;
                                    break;
                                }
                            }
                            TupMakeUnary(OPASSIGN, TYP(retTmp), retTmp, TupMakeIntConst(TYP(retTmp), 0),
                                         TupInsertBefore, e);
                            if (t->u.ins.line != 0) {
                                LineOffset = t->u.ins.line;
                                LineNumber = f->baseLine + t->u.ins.line;
                            }
                        }
                    }
                    if (TY_CLASS(TYP(t)) == TYC_BLOCK || TY_CLASS(TYP(t)) == TYC_BLOCK7)
                        r = TupMakeMbUnary(OPMBASSIGN, TYP(t), retTmp, SRC(t),
                                           TupMakeIntConst(TY_CLASS(TYP(t)) << 12, TY_SIZE(TYP(t))), TupInsertAfter, t);
                    else
                        r = TupMakeUnary(OPASSIGN, TYP(t), retTmp, SRC(t), TupInsertAfter, t);
                    // unlink and free the original return
                    t->u.ins.prev->u.h.next = t->u.h.next;
                    t->u.h.next->u.ins.prev = t->u.ins.prev;
                    TupFree(t);
                }
            }
            break;

        case TK_BRANCH:
            if (((t->u.br.x.dst == 0 && OPC(t) != OPPHI + 0x0 /* 0x2c6 */) &&
                 (OPC(t) < 0x316 || OPC(t) > 0x476 || OPC(t) == 0x381 || OPC(t) == 0x399 ||
                  OPC(t) == 0x408 || OPC(t) == 0x409)) ||
                ((TYP(t) & 0xf) != 0 && (TYP(t) & 0xf) <= 0x10) || OPC(t) == 0x2c6) {
                if (OPC(t) == 0x2c7) {
                    if (Globopt_flag == 0) {
                        TupRemove(t);
                        break;
                    }
                    if (sharedLabel == 0)
                        sharedLabel = TupMakeLabel(newlabel());
                    TupReplaceBranchTarget(t, sharedLabel, 0);
                }
            } else {
                // an unconditional MSIL branch with leftover operands: drop them and the instruction
                TupFreeList(DST(t));
                DST(t) = 0;
                TupRemove(t);
            }
            break;

        case TK_INTRINSIC: {
            if (t->u.intrin.intrin == 0x21b) {
                TUPLE* d = DST(t);
                if ((TKBIT(d) & TK_SYMREF_MASK) && LSYM(d)->def != 0) {
                    TUPLE* u = TupFindUseSym(LSYM(d)->def, LSYM(d), 0);
                    if (u && OPC(u) == OPMBASSIGN)
                        TupChangeSDSUtoSDMU(u);
                }
            }
            if (DST(t) != 0 && t->u.intrin.intrin == 0xd8) {
                TUPLE* d = DST(t);
                TUPLE* nr;
                if ((TKBIT(d) & TK_SYMREF_MASK) == 0 || LSYM(d)->def == 0) {
                    if (WvmLoIsIndirectStore(t) != 0) {
                        nr = TupMakeTmpVar(TYP(DST(t)));
                        TupMakeUnary(OPASSIGN, TYP(DST(t)), nr, DST(t), TupInsertAfter, t);
                        d = DST(t);
                        TupReplaceDst(t, d, nr);
                    }
                } else {
                    TUPLE* u = TupFindNextUseBB(LSYM(d)->def, LSYM(d));
                    TUPLE* s = TupFindSrcSym(u, LSYM(d));
                    nr = TupMakeTmpVar(0);
                    TupReplaceSrcMemOpt(u, s, nr);
                    TupReplaceDst(t, d, nr);
                }
            }
            WvmExpandIntrin(f, t);
            break;
        }

        case TK_EXIT:
            if (Globopt_flag == 0 && retTmp != 0)
                TupMakeReturn(OPRET, TYP(retTmp), 0, retTmp, TupInsertBefore, t);
            break;
        }
    }

    if (mbSyms->head != 0)
        WvmCanonLiveness(f, mbSyms);

    // second pass: struct copies again (they may have changed), multi-block copy checks, drop assumes
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next, end = ((BLOCK*)f->fg->g.last)->end; t != end; t = nx) {
        nx = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + t->u.ins.line;
        }
        switch (KIND(t)) {
        case TK_MBINSTR:
            if (mbSyms->head != 0 && OPC(t) == OPMBASSIGN)
                WvmTryMBCopyProp(t, mbSyms, 2);
            break;
        case TK_CALL: {
            TUPLE* s = SRC(t);
            if (KIND(s) == TK_SYM && t->u.call.descr != 0) {
                SYM* sy = LSYM(s);
                if ((sy->fl7 & 0x40) == 0 && t->u.call.descr != (void*)sy)
                    t->u.call.descr = 0;
            }
            break;
        }
        case TK_EHINSTR:
            if (OPC(t) == OPASSUME) {
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
            }
            break;
        }
    }

    if (sharedLabel != 0) {
        // put the shared label before the exit: after the last TK_EXIT-preceding instruction
        TUPLE* p;
        for (p = ((BLOCK*)f->fg->g.last)->end->u.ins.prev; p != 0 && KIND(p) != TK_EXIT; p = p->u.ins.prev)
            ;
        sharedLabel->u.ins.prev = p->u.ins.prev;
        p->u.ins.prev = sharedLabel;
        sharedLabel->u.h.next = p;
        sharedLabel->u.ins.prev->u.h.next = sharedLabel;
    }
}

// 10c76290: `dst = src` struct copy whose source was just produced by the previous instruction into an
// equivalent sym: make the previous instruction write straight into the copy's destination.
// mode 1: first pass (records bases that overlap in `bv` and gives up); mode 2: second pass.
int __fastcall WvmTryMBCopyProp(TUPLE* t, SBV* bv, int mode)
{
    TUPLE* src = SRC(t);
    TUPLE* dst = DST(t);

    if (Globopt_flag != 0 && FWvmSafe == 0 && KIND(src) == TK_SYM && KIND(dst) == TK_SYM) {
        TUPLE* prev = t->u.ins.prev;
        SYM* ssym = LSYM(src);

        if ((prev->u.h.iflags & 1) && DST(prev) != 0 && KIND(DST(prev)) == TK_SYM) {
            SYM* psym = LSYM(DST(prev));
            unsigned cls = TY_CLASS(psym->ty);
            if (cls != TYC_BLOCK && cls != TYC_BLOCK7) {
                int size = ssym->size;
                if (psym->size == size && LSYM(dst)->size == psym->size && ssym->base == psym->base &&
                    ssym->offset == psym->offset &&
                    (src->u.leaf.lflags & 0x40) == 0 && (src->u.leaf.lflags2 & 0x10) != 0) {
                    if (mode == 1) {
                        SYM* m;
                        for (m = ssym->base; m != 0; m = m->equivNext) {
                            if ((m == ssym || (m->offset < size + ssym->offset && ssym->offset < m->size + m->offset)) &&
                                m->size != size) {
                                if (ssym->fl5 & 2)
                                    return 0;
                                SbvSetBit(ssym->base->key, bv);
                                return 0;
                            }
                        }
                    }
                    LSYM(dst) = SymMakeEquiv(LSYM(dst)->base, psym->ty, psym->size, LSYM(dst)->offset);
                    TupUnlinkDst(t, dst);
                    TYP(dst) = psym->ty;
                    TupReplaceDstMemOpt(prev, DST(prev), dst);
                    TupRemove(t);
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* The two membership loops WvmCanonLiveness inlined: is `key` in the sparse set? */
__forceinline static int SbvCmpInl(SBV* a, SBV* b)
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
// 10c76410: liveness of the struct-copy bases recorded in `bv` (symbol-key bits): per block upward-exposed
// uses / defs, solved to a fixed point, then a backward pass clearing the "last use" bit (lflags2 0x10) on
// source leaves that are still live afterwards.
void __fastcall WvmCanonLiveness(FUNC* f, SBV* bv)
{
    SBV* tmp = SbvCreateInl(8);
    BLOCK* b;
    int changed;

    // WB_USE: bits [9], WB_DEF: [10], WB_IN: [11], WB_OUT: [12] (BLOCK 0x24.. dwords holding SBV*s here)
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        WB_USE(b) = SbvCreateInl(8);
        WB_DEF(b) = SbvCreateInl(8);
        WB_IN(b)  = SbvCreateInl(8);
        WB_OUT(b) = SbvCreateInl(8);
        for (t = b->end->u.ins.prev; t != b->first; t = t->u.ins.prev) {
            TUPLE* l;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            for (l = DST(t); l; l = l->u.h.next) {
                if (TKBIT(l) & TK_SYMREF_MASK) {
                    SYM* base = LSYM(l)->base;
                    if (SbvTestBitCInl(bv, base->key)) {
                        SYM* m;
                        for (m = base; m; m = m->equivNext) {
                            SYM* ls = LSYM(l);
                            if (ls->offset <= m->offset && m->offset + m->size <= ls->offset + ls->size) {
                                SbvClrBitInl(WB_USE(b), m->key);
                                SbvSetBitInl(m->key, WB_DEF(b));
                            }
                        }
                    }
                }
            }
            for (l = SRC(t); l; l = l->u.h.next) {
                if ((TKBIT(l) & TK_SYMREF_MASK) && (l->u.leaf.lflags2 & 0x10)) {
                    SYM* base = LSYM(l)->base;
                    if (SbvTestBitCInl(bv, base->key)) {
                        SYM* m;
                        for (m = base; m; m = m->equivNext) {
                            SYM* ls = LSYM(l);
                            if (m == ls || (m->offset < ls->offset + ls->size && ls->offset < m->offset + m->size))
                                SbvSetBitInl(m->key, WB_USE(b));
                        }
                    }
                }
            }
        }
        SbvCopy(WB_USE(b), WB_IN(b));
    }

    // backward dataflow to a fixed point: out = union of successors' in; in = use | (out - def)
    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            GREDGE* e;
            SbvFreeListInl(tmp);
            for (e = b->n.succs; e; e = e->next_succ)
                SbvOr(WB_IN((BLOCK*)e->dst), tmp);
            if (SbvCmpInl(WB_OUT(b), tmp)) {
                SbvCopy(tmp, WB_OUT(b));
                SbvMinus(WB_DEF(b), tmp);
                SbvOr(WB_USE(b), tmp);
                SbvCopy(tmp, WB_IN(b));
                changed = 1;
            }
        }
    } while (changed);

    // clear the last-use bit of sources whose symbol is still live afterwards
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        SbvCopy(WB_OUT(b), tmp);
        for (t = b->end->u.ins.prev; t != b->first; t = t->u.ins.prev) {
            TUPLE* l;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            for (l = DST(t); l; l = l->u.h.next) {
                if (TKBIT(l) & TK_SYMREF_MASK) {
                    SYM* base = LSYM(l)->base;
                    if (SbvTestBitCInl(bv, base->key)) {
                        SYM* m;
                        for (m = base; m; m = m->equivNext) {
                            SYM* ls = LSYM(l);
                            if (ls->offset <= m->offset && m->offset + m->size <= ls->offset + ls->size)
                                SbvClrBitInl(tmp, m->key);
                        }
                    }
                }
            }
            for (l = SRC(t); l; l = l->u.h.next) {
                if ((TKBIT(l) & TK_SYMREF_MASK) && (l->u.leaf.lflags2 & 0x10)) {
                    SYM* base = LSYM(l)->base;
                    if (SbvTestBitCInl(bv, base->key)) {
                        SYM* ls = LSYM(l);
                        SYM* m;
                        if (SbvTestBitCInl(tmp, ls->key)) {
                            l->u.leaf.lflags2 &= ~0x10;
                        } else {
                            for (m = base; m; m = m->equivNext)
                                if (m == ls || (m->offset < ls->offset + ls->size && ls->offset < m->offset + m->size))
                                    SbvSetBitInl(m->key, tmp);
                        }
                    }
                }
            }
        }
    }
    SbvFreeInl(tmp);
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        SbvFreeInl(WB_USE(b)); SbvFreeInl(WB_DEF(b)); SbvFreeInl(WB_IN(b)); SbvFreeInl(WB_OUT(b));
        WB_USE(b) = WB_DEF(b) = WB_IN(b) = WB_OUT(b) = 0;
    }
}

// 10c76e20: make the struct temp behind `leaf` a promoted temp var typed by `sig` (a CORSIG; one is made up
// from the size when there is none)
void __fastcall WvmPromoteStructTemp(TUPLE* leaf, CORSIG* sig)
{
    SYM* base;
    SSR* ssr;
    u16 ty;

    if ((TKBIT(leaf) & TK_SYMREF_MASK) && LSYM(leaf)->kind == SK_TMP && LSYM(leaf)->def == 0)
        SymPromoteTmpvar(LSYM(leaf), 1);
    base = LSYM(leaf)->base;
    ssr = base->ssr;
    ty = base->ty;
    if ((ssr->flags & 0x2000000) == 0 || SSR_FIELD(ssr, 0x4f, void*) == 0) {
        if (sig == 0) {
            sig = (CORSIG*)getmem(0, 9);
            IMetaCreateUniqStruct((CILMETASCOPE*)((char*)Module + 0x2dc), sig, TY_SIZE(ty), 0);
        }
        ssr->flags |= 0x2000000;
        SSR_FIELD(ssr, 0x4f, CORSIG*) = sig;
    }
}

// 10c76ea0: drop the OPSYMSET (kind 12) operands from an instruction's sources and destinations
void __fastcall WvmLoRemoveSymSets(TUPLE* t)
{
    TUPLE* l;
    TUPLE* nx;

    for (l = SRC(t); l; l = nx) {
        nx = l->u.h.next;
        if (KIND(l) == TK_SYMSET)
            TupUnlinkSrc(t, l);
    }
    for (l = DST(t); l; l = nx) {
        TUPLE* p;
        TUPLE* prev;
        nx = l->u.h.next;
        if ((int)l->u.h.kind != TK_SYMSET)
            continue;
        prev = 0;
        for (p = DST(t); p && p != l; prev = p, p = p->u.h.next)
            ;
        if (prev != 0)
            prev->u.h.next = nx;
        else
            DST(t) = nx;
        l->u.h.next = 0;
        if (TKBIT(l) & TK_LEAF_MASK)
            l->u.leaf.lflags &= ~0x10;
    }
}

// 10c76f10: put the source operand(s) of an expression into temps where the opcode wants them in registers
void __fastcall WvmLowerSrcsToTmps(TUPLE* t)
{
    TUPLE* s;
    unsigned k;

    switch (OPC(t)) {
    case OPARG: case OPASSIGN: case OPSTORE: case OPCONVERT: case OPNOT: case OPNEG: case OPPAREN: case OPLEA:
        s = SRC(t);
        break;
    case OPADD: case OPSUB: case OPMUL: case OPSHL: case OPAND: case OPOR: case OPXOR: case OPDIV: case OPREM:
    case OPSHR: case OPCMP: case OPEQ: case OPNE: case OPLT: case OPGT: case OPLE: case OPGE: {
        TUPLE* a = SRC(t);
        k = TKBIT(a);
        if ((k & 0x380) == 0) {
            if (KIND(a) == TK_INDIR)
                WvmLowerSrcIndir(t, a, 1);
            else if ((k & 0x18) == 0)
                WvmLowerSymToTmp(t, LSYM(a));
        }
        s = SRC(t)->u.h.next;
        break;
    }
    default:
        return;
    }
    k = TKBIT(s);
    if ((k & 0x380) == 0) {
        if (KIND(s) == TK_INDIR)
            WvmLowerSrcIndir(t, s, 1);
        else if ((k & 0x18) == 0)
            WvmLowerSymToTmp(t, LSYM(s));
    }
}

// 10c76fe0
void __fastcall WvmLowerSrcToTmp(TUPLE* t, TUPLE* src)
{
    unsigned k = TKBIT(src);

    if ((k & 0x380) == 0) {
        if (KIND(src) == TK_INDIR)
            WvmLowerSrcIndir(t, src, 1);
        else if ((k & 0x18) == 0) {
#pragma inline_depth(0)
            WvmLowerSymToTmp(t, LSYM(src));
#pragma inline_depth()
        }
    }
}

// the temp-reg leaf + copy WvmLowerSymToTmp and WvmLowerSrcIndir both build (inlined in both)
static void WvmLoCopyToTmp(TUPLE* t, TUPLE* src)
{
    TY ty = TYP(src);
    SYM* ts = SymMakeTmpReg(ty);
    TUPLE* r = TupMakeSym(OPLOCAL, ty, ts);

    if (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7)
        TupMakeMbUnary(OPMBASSIGN, ty, r, src, TupMakeIntConst(0x1004, TY_SIZE(ty)), TupInsertBefore, t);
    else
        TupMakeUnary(OPASSIGN, ty, r, src, TupInsertBefore, t);
    TupReplaceSrc(t, src, r);
}

// 10c77020
__declspec(noinline) void __fastcall WvmLowerSymToTmp(TUPLE* t, SYM* s)
{
    WvmLoCopyToTmp(t, TupFindSrcSym(t, s));
}

// 10c770f0: copy an indirect source into a temp (toTmp == 0: with TupMakeTmpUnary)
void __fastcall WvmLowerSrcIndir(TUPLE* t, TUPLE* leaf, int toTmp)
{
    TUPLE* c;
    TUPLE* volatile vc;

    if (toTmp != 0) {
        TY ty = TYP(leaf);
        TUPLE* r = TupMakeSym(OPLOCAL, ty, SymMakeTmpReg(ty));

        if (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) {
            TUPLE* ic = TupAlloc(TK_ICONST);

            ic->u.h.opcode = OPICONST;
            ic->u.h.type = 0x1004;
            ic->u.icon.value = TY_SIZE(ty);
            c = TupMakeMbUnary(OPMBASSIGN, ty, r, leaf, ic, TupInsertBefore, t);
        } else
            c = TupMakeUnary(OPASSIGN, ty, r, leaf, TupInsertBefore, t);
    } else {
        c = TupMakeTmpUnary(OPASSIGN, TYP(leaf), leaf, TupInsertBefore, t);
    }
    vc = c;
    TupReplaceSrc(t, leaf, DST(vc));
}

// 10c771e0: turn an intrinsic tuple into a call of its library function (+0x38 = the function SSR)
TUPLE* __fastcall WvmChangeIntrinToCall(TUPLE* t, unsigned char x)
{
    SSR* callee = (SSR*)t->u.intrin.f38;
    TUPLE* target;

    callee->flags |= 0x800;
    if ((Module->flags454 & 0x40) == 0)
        libentry(callee->name, 0, 0);
    if (Intrin_attrs[t->u.intrin.intrin].fc & 0x20)          // arguments in reverse order
        SRC(t) = TupReverseList(SRC(t));
    target = TupMakeCodeAddr(OPEXTERNAL, callee);
    return TupChangeToCall(t, OPCALL, target, 0);
}

// 10c772b0: rotate by `count` of `value`, built from two shifts and an OR before `where`
// (rotate right when isRight, else left)
TUPLE* __fastcall WvmGenerateRotate(TUPLE* value, TUPLE* count, TUPLE* where, int isRight)
{
    TY size = TY_SIZE(TYP(value));
    TY uty;
    TUPLE* r;
    TUPLE* c;
    TUPLE* first;
    TUPLE* second;
    unsigned op;

    if (size != 1 && size != 2 && size != 4 && size != 8)
        ICE(0x8b2);
    switch (size) {
    case 1: uty = 0x2001; break;
    case 2: uty = 0x2002; break;
    case 4: uty = 0x2004; break;
    case 8: uty = 0x2008; break;
    default: __assume(0);
    }

    if (KIND(count) != TK_ICONST) {
        TUPLE* def = LSYM(count)->def;
        count = SRC(def);
        if (KIND(count) == TK_ICONST) {
            TupUnlinkSrc(def, count);
            def->u.ins.prev->u.h.next = def->u.h.next;
            def->u.h.next->u.ins.prev = def->u.ins.prev;
            TupFree(def);
        } else {
            TUPLE* m = TupMakeTmpBinary(OPAND, uty, count,
                                        TupMakeIntConst(uty, (unsigned)(uty & 0xfff) * 8 - 1),
                                        TupInsertBefore, where);
            count = DST(m);
        }
    }
    if (KIND(count) == TK_ICONST) {
        count->u.icon.value &= (uty & 0xfff) * 8 - 1;
    }
    r = TupMakeSym(OPLOCAL, uty, SymMakeTmpReg(uty));
    TupMakeUnary(OPASSIGN, uty, r, value, TupInsertBefore, where);
    c = count;
    if (KIND(count) != TK_ICONST) {
        // unsigned 4-byte temp for the count
        SYM* ts = SymAlloc(SK_TMP);
        unsigned char k = 0;
        unsigned v = 3;
        ts->ty = 0x2004;
        ts->size = 4;
        ts->kind = SK_TMP;
        ts->base = ts;
        do { k++; v >>= 1; } while (v != 0);
        ts->alignCode = k + 1;
        c = TupAlloc(TK_SYM);
        c->u.h.opcode = OPLOCAL;
        c->u.h.type = 0x2004;
        c->u.sym.u.sym = ts;
        TupMakeUnary(OPASSIGN, 0x2004, c, count, TupInsertBefore, where);
    }
    op = isRight ? OPSHR : OPSHL;
    first = TupMakeTmpBinary(op, uty, r, c, TupInsertBefore, where);
    if (KIND(c) == TK_ICONST) {
        c = TupMakeIntConst(0x2004, size * 8 - (int)c->u.icon.value);
    } else {
        TUPLE* bits = TupAlloc(TK_ICONST);
        bits->u.h.opcode = OPICONST;
        bits->u.h.type = 0x2004;
        bits->u.icon.value = (uty & 0xfff) * 8;
        c = DST(TupMakeTmpBinary(OPSUB, 0x2004, bits, c, TupInsertBefore, where));
    }
    second = TupMakeTmpBinary(isRight ? OPSHL : OPSHR, uty, r, c, TupInsertBefore, where);
    return TupMakeTmpBinary(OPOR, uty, DST(first), DST(second), TupInsertBefore, where);
}

// 10c77590: `old` intrinsic is replaced by `n`: n takes old's destinations, and every destination sym (and its
// overlapping equivalents) now has n as its single def
void __fastcall WvmReplaceIntrinsic(TUPLE* old, TUPLE* n)
{
    TUPLE* l;

    DST(n) = DST(old);
    SRC(old) = 0;
    DST(old) = 0;
    for (l = DST(n); l; l = l->u.h.next) {
        if ((TKBIT(l) & TK_SYMREF_MASK) && LSYM(l)->def != 0) {
            SYM* s = LSYM(l);
            SYM* m = s->base;
            if (m->equivNext == 0) {
                s->def = n;
            } else {
                for (; m; m = m->equivNext) {
                    if (m == s || (m->offset < s->size + s->offset && s->offset < m->size + m->offset))
                        m->def = n;
                }
            }
        }
    }
    old->u.ins.prev->u.h.next = old->u.h.next;
    old->u.h.next->u.ins.prev = old->u.ins.prev;
    TupFree(old);
}

// 10c77650: expand/replace an intrinsic tuple (switch on the intrinsic number; most become calls into
// System.Math / System.Threading.Interlocked or the CRT, rotates become shifts)
// keep WvmChangeToSystemMath out of line, as the original does (codegen 6.5).
__declspec(noinline) TUPLE* __fastcall WvmChangeToSystemMath(TUPLE* t, const u16* name, int nargs, int isFloat, int size, char* unused);
TUPLE* __fastcall WvmExpandIntrin(FUNC* f, TUPLE* t)
{
    unsigned short n = t->u.intrin.intrin;
    TUPLE* leaf;
    TUPLE* tmp;
    TUPLE* use;

    switch (n) {
    case 0x96: case 0x97: case 0xac: case 0xad:
        if (DST(t) == 0 || KIND(DST(t)) == TK_SYMSET)
            return t;
        use = LSYM(SRC(t))->def;
        WvmLowerSrcToTmp(SRC(t), use);
        TupCopy(SRC(use));
        tmp = TupMakeUnary(OPASSIGN, 0x2004, DST(t), SRC(use), TupInsertAfter, t);
        TupRemoveDst(t, DST(t));
        if ((TKBIT(DST(tmp)) & TK_SYMREF_MASK) && LSYM(DST(tmp))->def != 0) {
            SYM* s = LSYM(DST(tmp));
            if (s->base->equivNext == 0)
                s->def = tmp;
            else
                SymSetSyDef(s, tmp);
        }
        if (DST(tmp)->u.h.next == 0)
            return tmp;
        ICE(0xa57);

    case 0xf:   return WvmChangeToSystemMath(t, L"Abs", 1, 0, 4, "int32");
    case 0x11:  return WvmChangeToSystemMath(t, L"Abs", 1, 1, 8, "float64");
    case 0x32f: return WvmChangeToSystemMath(t, L"Abs", 1, 0, 8, "int64");
    case 0x5d:  return WvmChangeToSystemMath(t, L"Sqrt", 1, 1, 8, 0);
    case 0x61:  return WvmChangeToSystemMath(t, L"Exp", 1, 1, 8, 0);
    case 0x65:  return WvmChangeToSystemMath(t, L"Log", 1, 1, 8, 0);
    case 0x69:  return WvmChangeToSystemMath(t, L"Log10", 1, 1, 8, 0);
    case 0x6b:  return WvmChangeToSystemMath(t, L"Sin", 1, 1, 8, 0);
    case 0x6f:  return WvmChangeToSystemMath(t, L"Cos", 1, 1, 8, 0);
    case 0x73:  return WvmChangeToSystemMath(t, L"Tan", 1, 1, 8, 0);
    case 0x7f:  return WvmChangeToSystemMath(t, L"Asin", 1, 1, 8, 0);
    case 0x81:  return WvmChangeToSystemMath(t, L"Acos", 1, 1, 8, 0);
    case 0x83:  return WvmChangeToSystemMath(t, L"Atan", 1, 1, 8, 0);
    case 0x85:  return WvmChangeToSystemMath(t, L"Atan2", 2, 1, 8, 0);
    case 0xae:  return WvmChangeToSystemMath(t, L"Pow", 2, 1, 8, 0);
    case 0xc3:  return WvmChangeToSystemMath(t, L"Ceiling", 1, 1, 8, 0);
    case 0xc4:  return WvmChangeToSystemMath(t, L"Floor", 1, 1, 8, 0);

    case 0x11b: case 0xe2:
        return WvmChangeToInterlocked(t, L"Increment", 1, ELEMENT_TYPE_I4);
    case 0xe3: case 0x11c:
        return WvmChangeToInterlocked(t, L"Decrement", 1, ELEMENT_TYPE_I4);
    case 0xe4: case 0x11d:
        return WvmChangeToInterlocked(t, L"Exchange", 2, ELEMENT_TYPE_I4);
    case 0x13f:
        return WvmChangeToInterlocked(t, L"CompareExchange", 3, ELEMENT_TYPE_I4);

    // library calls
    case 0x10: case 0x17: case 0x60: case 100: case 0x68: case 0x6a: case 0x6e: case 0x72: case 0x7e:
    case 0x80: case 0x82: case 0x84: case 0x86: case 0x88: case 0x8a: case 0xa3: case 0xa4: case 0xa5:
    case 0xa6: case 0xa7: case 0xa8: case 0xa9: case 0xaa: case 0xaf: case 0xb0: case 0xe0: case 0xe1:
    case 0xe6: case 0xe7: case 0xe8: case 0x34b: case 0x150: case 0x34c: case 0x34d: case 0x34e: case 0x34f:
        return WvmChangeIntrinToCall(t, 0);
    case 0x87: case 0x89: case 0x8b:
        return WvmExpandIntrinAsCall(f, t);

    // intrinsics left as they are
    case 0x18: case 0xd8: case 0xdc: case 0xdd: case 0xe9: case 0xea: case 0xeb: case 0xec: case 0xed:
    case 0x17b: case 0x17e: case 0x21a: case 0x21c: case 0x21e: case 0x21f: case 0x221:
    case 0x608: case 0x610: case 0x689: case 0x6b0: case 0x6dc: case 0x6e5: case 0x6e6: case 0x6ed:
    case 0x6ee: case 0x6ef: case 0x6f0: case 0x6f1: case 0x6f7: case 0x6f8: case 0x6fc:
    case 0x340: case 0x535:
        return t;

    case 0x9f: case 0xa1: case 0x32d: case 0x5f7: case 0x5f8:           // rotate left
        leaf = SRC(t);
        tmp = WvmGenerateRotate(leaf, leaf->u.h.next, t, 0);
        WvmReplaceIntrinsic(t, tmp);
        return tmp;
    case 0xa0: case 0xa2: case 0x32e: case 0x5f5: case 0x5f6:           // rotate right
        leaf = SRC(t);
        tmp = WvmGenerateRotate(leaf, leaf->u.h.next, t, 1);
        WvmReplaceIntrinsic(t, tmp);
        return tmp;

    case 0x17a: case 0x17c: case 0x21b: case 0x21d:
        leaf = DST(t);
        if (leaf != 0) {
            if ((TKBIT(leaf) & TK_SYMREF_MASK) && LSYM(leaf)->def != 0) {
                TUPLE* u = TupFindUseSym(LSYM(leaf)->def, LSYM(leaf), &use);
                if (OPC(u) == OPASSIGN || OPC(u) == OPMBASSIGN)
                    leaf = DST(u);
            }
            if ((TKBIT(leaf) & TK_SYMREF_MASK) && LSYM(leaf)->kind == SK_TMP && LSYM(leaf)->def == 0)
                WvmPromoteStructTemp(leaf, WvmGetTypeSigIntrinsic(t, 0));
        }
        return t;

    case 0x218: case 0x219: case 0x5f9:
        TupRemove(t);
        return 0;

    case 0x5fd: case 0x6f9: {
        // call through a function pointer made from a ldftn: peel the pointer argument off
        TUPLE* a = SRC(t);
        TUPLE* last = a;
        TUPLE* p;
        TUPLE* ft;
        TUPLE* r;
        for (p = a->u.h.next; p != 0 && KIND(p) != TK_SYMSET; p = p->u.h.next)
            last = p;
        ft = SRC(LSYM(last)->def)->u.h.next;         // [I] the function pointer operand of the defining tuple
        TupUnlinkSrc(LSYM(last)->def, SRC(LSYM(last)->def));
        TupRemove(LSYM(last)->def);
        r = WvmChangeIntrinToCall(t, 0);
        r->u.call.descr = (int)ft;                    // [I] 0x34 of the new call
        return r;
    }

    case 0x6e7:
        tmp = WvmGenerateRotate(SRC(t), SRC(t)->u.h.next, t, 0);
        WvmReplaceIntrinsic(t, tmp);
        return tmp;

    case 0x6ec: {
        TUPLE* u = TupFindUseSym(LSYM(DST(t))->def, LSYM(DST(t)), &use);
        if (((use->u.leaf.lflags & 0x20) == 0 || OPC(u) == OPMBASSIGN) && (TYP(u) & 0xf000) != 0x7000)
            t->u.intrin.intrin = 0x6ed;
        if ((TYP(u) & 0xf000) != 0x7000) {
            TY ty = LSYM(SRC(t))->ty;
            if ((TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) && TYP(use) != ty)
                t->u.intrin.intrin = 0x6ed;
        }
        return t;
    }

    case 0x6f2:
        if (DST(t) == 0)
            return t;
        if ((TKBIT(DST(t)) & TK_SYMREF_MASK) && LSYM(DST(t))->def != 0)
            return t;
        ICE(0x9d6);

    case 0x6f3: case 0x6f4: {
        TUPLE* def = LSYM(SRC(t))->def;
        TUPLE* arg = SRC(def);
        if ((TKBIT(arg) & TK_SYMREF_MASK) == 0 || LSYM(arg)->def == 0) {
            TUPLE* p;
            for (p = def->u.ins.prev; p != 0; p = p->u.ins.prev) {
                if ((p->u.h.iflags & 1) && DST(p) != 0 && KIND(DST(p)) == TK_SYM && LSYM(DST(p)) == LSYM(arg))
                    break;
            }
            tmp = TupMakeTmpReg(TYP(t));
            LSYM(tmp)->def = p;
            TupReplaceDst(p, DST(p), tmp);
            TupReplaceSrc(def, SRC(def), tmp);
        }
        return t;
    }

    case 0x6fa: {
        TUPLE* d = DST(t);
        TUPLE* def;
        TUPLE* src0;
        if (d == 0 || KIND(d) == TK_SYMSET)
            return t;
        def = LSYM(SRC(t))->def;
        src0 = SRC(def);
        if ((TKBIT(d) & TK_SYMREF_MASK) == 0 || LSYM(d)->def == 0) {
            if (TY_CLASS(TYP(d)) == TYC_BLOCK || TY_CLASS(TYP(d)) == TYC_BLOCK7)
                TupMakeMbUnary(OPMBASSIGN, TYP(d), d, src0, TupMakeIntConst(0x1004, TY_SIZE(TYP(d))), TupInsertBefore, t);
            else
                TupMakeUnary(OPASSIGN, TYP(d), d, src0, TupInsertBefore, t);
        } else {
            TUPLE* u = TupFindUseSym(d, LSYM(d), &use);
            if ((use->u.leaf.lflags & 0x20) == 0 || KIND(src0) != TK_REG) {
                TupReplaceSrcMemOpt(u, use, src0);
            } else {
                TupUnlinkDst(def, DST(def));
                u = TupMakeUnary(OPASSIGN, TYP(d), d, src0, TupInsertBefore, t);
                if (LSYM(d)->base->equivNext == 0)
                    LSYM(d)->def = u;
                else
                    SymSetSyDef(LSYM(d), u);
            }
        }
        TupRemove(LSYM(SRC(t))->def);
        TupRemove(t);
        return 0;
    }

    case 0x6fb: {
        TUPLE* def = LSYM(SRC(t)->u.h.next)->def;
        TUPLE* use2 = LSYM(SRC(t))->def;
        TupReplaceDstMemOpt(use2, DST(use2), SRC(def));
        TupRemove(def);
        TupRemove(t);
        OPC(use2) = (OPC(use2) != OPEXITSAVE + 0 ? 0x28e : 0x29e);       // [I] 0x29d -> mb assign / assign
        return 0;
    }
    }
    ICE(0xbc9);
}

// 10c78200: intrinsic with no wrapper: call "_<name>" (the intrinsic's name from Intrin_attrs)
TUPLE* __fastcall WvmExpandIntrinAsCall(FUNC* f, TUPLE* t)
{
    char buf[0x40];

    if (strlen(IntrinNameTab[((TUPLE*)f)->u.intrin.intrin].name) >= 0x40)
        ICE(0xbdf);
    strcpy_s(buf, 0x40, "_");
    strcat_s(buf, 0x40, IntrinNameTab[((TUPLE*)f)->u.intrin.intrin].name);
    return WvmChangeIntrinToCall((TUPLE*)f, 0);
}

// a code-less temp sym of type ty/size as WvmChangeToInterlocked and WvmChangeToSystemMath build them
static SYM* WvmMakeTmpSymSized(TY ty, int size)
{
    SYM* s = SymAlloc(SK_TMP);
    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    s->alignCode = log2(size - 1) + 2;
    return s;
}

// 10c782a0: System.Threading.Interlocked.<name>(ref int, ...) call for an Interlocked intrinsic
TUPLE* __fastcall WvmChangeToInterlocked(TUPLE* t, const u16* name, int nargs, int elemType)
{
    unsigned char* retSig = (unsigned char*)getmem(0, 5);
    unsigned char* refSig = (unsigned char*)getmem(0, 5);
    SYM* refSym;
    SYM* intSym = 0;
    SSR* refSsr;
    SSR* method = 0;
    TUPLE* target;
    TUPLE* r;
    unsigned char alcnt;
    unsigned alv;

    retSig[4] = ELEMENT_TYPE_I4;     *(int*)retSig = 1;
    refSig[5] = ELEMENT_TYPE_I4;     refSig[4] = ELEMENT_TYPE_BYREF;     *(int*)refSig = 2;
    refSym = SymAlloc(SK_TMP);
    refSym->ty = 0x3004;
    refSym->size = 4;
    refSym->kind = SK_TMP;
    refSym->base = refSym;
    alv = 3; alcnt = 0;
    do { unsigned char prev = alcnt; alv >>= 1; alcnt = prev + 1; } while (alv != 0);
    refSym->alignCode = alcnt + 1;
    refSsr = (SSR*)getmem(0, ssr_sizeof(1));
    SSR_FIELD(refSsr, 0x4f, void*) = refSig;
    refSsr->cls = 1;
    refSsr->module = Module;
    refSsr->flags = 0x2000000;
    refSym->ssr = refSsr;
    refSsr->sym = refSym;
    if (nargs > 1) {
        intSym = SymAlloc(SK_TMP);
        intSym->ty = 0x1004;
        intSym->size = 4;
        intSym->kind = SK_TMP;
        intSym->base = intSym;
        alv = 3; alcnt = 0;
        do { unsigned char prev = alcnt; alv >>= 1; alcnt = prev + 1; } while (alv != 0);
        intSym->alignCode = alcnt + 1;
    }
    if (nargs == 1)
        method = GetCorMethodSym(name, L"System.Threading.Interlocked", 3, 0, retSig, 1, refSym);
    else if (nargs == 2)
        method = GetCorMethodSym(name, L"System.Threading.Interlocked", 3, 0, retSig, 2, refSym, intSym);
    else if (nargs == 3)
        method = GetCorMethodSym(name, L"System.Threading.Interlocked", 3, 0, retSig, 3, refSym, intSym, intSym);
    target = TupMakeCodeAddr(OPEXTERNAL, method);
    r = TupChangeToCall(t, OPCALL, target, 0xc);
    SymFree(refSym);
    if (nargs > 1)
        SymFree(intSym);
    return r;
}

// 10c78440: System.Math.<name>(args) call; isFloat selects a double signature, else an int of `size` bytes
static __forceinline SYM* WvmMakeTmpSymMath(TY ty, int size)
{
    SYM* s = SymAlloc(SK_TMP);
    unsigned x = size - 1;
    int n = 0;
    while (x >>= 1)
        n++;
    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    s->alignCode = n + 1;
    return s;
}
TUPLE* __fastcall WvmChangeToSystemMath(TUPLE* t, const u16* name, int nargs, int isFloat, int size, char* retName)
{
    unsigned char* sig = (unsigned char*)getmem(0, 5);
    SYM* ts;
    SSR* method;
    TUPLE* target;
    TUPLE* r;

    if (isFloat == 0) {
        if (size == 4) {
            ts = WvmMakeTmpSymMath(0x1004, 4);
            sig[4] = ELEMENT_TYPE_I4;
        } else {
            ts = WvmMakeTmpSymMath(0x1008, 8);
            sig[4] = ELEMENT_TYPE_I8;
        }
    } else {
        ts = WvmMakeTmpSymMath(0x5008, 8);
        sig[4] = ELEMENT_TYPE_R8;
    }
    *(int*)sig = 1;
    if (nargs == 1) {
        method = GetCorMethodSym(name, L"System.Math", 3, retName, sig, 1, ts);
    } else {
        method = GetCorMethodSym(name, L"System.Math", 3, retName, sig, 2, ts, ts);
        if (Intrin_attrs[t->u.intrin.intrin].fc & 0x20)
            SRC(t) = TupReverseList(SRC(t));
    }
    target = TupAlloc(4);                              // TupMakeCodeAddr inlined (codegen 10)
    *(unsigned*)((char*)target + 4) = OPEXTERNAL;
    *(unsigned short*)((char*)target + 0xa) = (unsigned short)TyPtrType;
    *(SSR**)((char*)target + 0x18) = method;
    r = TupChangeToCall(t, OPCALL, target, 0xc);
    SymFree(ts);
    return r;
}

// 10c785b0: lower the whole function to MSIL tuples
void __declspec(noinline) __fastcall WvmLoTerm(FUNC* f);

void __fastcall WvmLower(FUNC* f)
{
    TUPLE* t;
    TUPLE* end;
    TUPLE* nx;

    WvmHasSwitch = 0;
    WvmLoPreprocess(f);
    end = ((BLOCK*)f->fg->g.last)->end;
    t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    while (t != end) {
        nx = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        switch (KIND(t)) {
        case TK_LABEL:
            WvmLoLabel(t);
            break;
        case TK_ENTRY:
            WvmLoEntry(f, t);
            break;
        case TK_EXIT:
            WvmLoExit(f, t);
            break;
        case TK_TUPLIST: case 0x17: case TK_BLOCK:
            // stream markers move over to the WVM stream, before its tail
            if (t->u.ins.prev != 0)
                t->u.ins.prev->u.h.next = nx;
            if (t->u.h.next != 0)
                t->u.h.next->u.ins.prev = t->u.ins.prev;
            t->u.ins.prev = 0;
            t->u.h.next = 0;
            t->u.ins.prev = WvmStreamTail->u.ins.prev;
            WvmStreamTail->u.ins.prev = t;
            t->u.h.next = WvmStreamTail;
            t->u.ins.prev->u.h.next = t;
            break;
        case TK_EHINSTR:
            if (OPC(t) != 0x2ea) {
                WvmLoStatement(f, t);
                break;
            }
            // fall through
        case TK_INSTR: case 0xe: case TK_CALL: case 0x11: case TK_INTRINSIC:
            // an instruction defining a single-def temp is lowered with its use
            if (DST(t) == 0 || (TKBIT(DST(t)) & TK_SYMREF_MASK) == 0 || LSYM(DST(t))->def == 0)
                WvmLoStatement(f, t);
            break;
        case 0x10: case TK_BRANCH: case TK_SWITCH:
            WvmLoStatement(f, t);
            break;
        default:
            __assume(0);
        }
        t = nx;
    }
    WvmLoTerm(f);
}

// 10c786e0: drop the OPSYMSET operands everywhere
void __fastcall WvmLoPreprocess(FUNC* f)
{
    TUPLE* t;
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* nx;

    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = nx) {
        nx = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + t->u.ins.line;
        }
        switch (KIND(t)) {
        case TK_BRANCH:
            if (OPC(t) == 0x2c6)
                break;
            // fall through
        case TK_INSTR: case TK_MBINSTR: case TK_CALL: case TK_RETURN: case TK_QUESTION:
        case TK_INTRINSIC: case TK_SWITCH: case TK_EHINSTR:
            WvmLoRemoveSymSets(t);
            break;
        case TK_TUPLIST: case TK_PRAGMA: case TK_ENTRY: case TK_EXIT: case TK_BLOCK: case TK_LABEL: case TK_SPLITPOINT:
            break;
        default: __assume(0);
        }
    }
}

// 10c78770: rebuild the flow graph from the lowered stream and free what is left of the old one
void __fastcall WvmLoTerm(FUNC* f)
{
    TUPLE* head = ((BLOCK*)f->fg->g.first)->first;

    FgBuildNullFlowGraph(f, WvmStreamHead, WvmStreamTail, (((unsigned char*)&f->flags)[2] & 1) ? 0 : 3);
    WvmStreamHead = 0;
    WvmStreamTail = 0;
    FWvmInLoTerm = 1;
    TupFreeList(head);
    FWvmInLoTerm = 0;
}

// 10c787e0: delete the expression tree ending at t (its operands were pushed, `opcode` consumes `pops` of
// them); whatever stays on the stack gets explicit `pop`s
void __fastcall WvmDeleteExpression(TUPLE* t, unsigned long opcode)
{
    int pending = WvmStackPop[opcode - OP_FIRSTWVM];
    TUPLE* tail;
    TUPLE* p;

    while (t != 0 && pending != 0 && KIND(t) != TK_CALL && TupQuerySideEffectHelper(t, 1) == 0 &&
           KIND(t) != TK_LABEL && OPC(t) != 0x302) {
        TUPLE* prev = t->u.ins.prev;
        unsigned op = OPC(t);
        t->u.ins.prev->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
        pending += WvmStackPop[op - OP_FIRSTWVM] - WvmStackPush[op - OP_FIRSTWVM];
        t = prev;
    }
    tail = t->u.h.next;
    while (pending != 0) {
        pending--;
        p = TupMakeInstr(0x3cb, 0x8000, TupInsertBefore, tail);      // pop
        p->u.ins.line = (u16)LineOffset;
    }
    WvmStreamTail = 0;
}

// 10c78930: lower one statement: an OPSTATEMENT marker, then the expression and its store
void __fastcall WvmLoStatement(FUNC* f, TUPLE* t)
{
    TUPLE* st = TupMakePragma(0x302);
    TUPLE* dst;
    int viaFld = 0, viaArr = 0;
    TUPLE* base = 0;
    unsigned char align;

    st->u.ins.line = 0;
    TupInsertBefore(WvmStreamTail, st);

    dst = DST(t);
    if (dst == 0 || (OPC(t) == OPMBASSIGN && (TYP(t) & 0xf000) != 0x7000) ||
        (KIND(dst) != TK_INDIR && (KIND(dst) != TK_SYM || WvmSymRequiresIndir(LSYM(dst)) == 0))) {
        WvmLoExpr(f, t);
        if (DST(t) != 0 && OPC(t) != OPMBASSIGN) {
            WvmLoDst(f, DST(t));
            return;
        }
        if (OPC(t) == OPSIDEEFFECT && SRC(t) != 0)
            WvmMakeInstr(0x3cb, 0x8000);         // pop the unused value
        return;
    }

    // store through an indirection (field / array element / byref)
    if (KIND(dst) == TK_INDIR) {
        TUPLE* b = dst->u.mem.base;
        TUPLE* def = ((TKBIT(b) & TK_SYMREF_MASK) && LSYM(b)->def != 0) ? LSYM(b)->def : 0;
        if (def && KIND(def) == TK_INTRINSIC && def->u.intrin.intrin == 0x6ec) {
            viaFld = 1;
            base = b;
            if ((TYP(t) & 0xf000) == 0x7000)
                goto expr;
        } else if (def && KIND(def) == TK_INTRINSIC && def->u.intrin.intrin == 0x6ee) {
            viaArr = 1;
        }
        base = b;
        align = WvmLoIndirAddr(f, dst, 1);
    } else {
        WvmLoSymbolAddr(dst);
        align = TF(LSYM(DST(t)), 0x2c, unsigned char);
    }
expr:
    WvmLoExpr(f, t);
    dst = DST(t);
    if (viaFld) {
        TUPLE* def = LSYM(base)->def;
        if (dst->u.leaf.lflags & 0x40)
            WvmMakeInstr(0x404, 0x8000);         // volatile.
        TupMakeUnaryNoDst(0x3ec, TYP(dst), SRC(LSYM(SRC(def)->u.h.next)->def), TupInsertBefore, WvmStreamTail);   // stfld
        return;
    }
    if (viaArr) {
        int op;
        TUPLE* r;
        if ((TYP(dst) & 0xf000) == 0x7000)
            op = 0x3e6;                          // stelem
        else
            op = WvmLoStoreArrElemOpcode[TyGetIndex((dst->u.h.iflags & 0x80) ? 0x3004 : TYP(dst))];
        r = TupMakeInstr(op, TYP(dst), TupInsertBefore, WvmStreamTail);
        if (op == 0x3e6)
            TupAppendSrc(r, SRC(LSYM(SRC(LSYM(base)->def)->u.h.next->u.h.next)->def));
        return;
    }
    WvmMakeIndirLoadStore((dst->u.h.iflags & 0x80) ? 0x3004 : TYP(dst), align, (dst->u.leaf.lflags >> 6) & 1, 0);
}

// 10c78be0: ty is a struct type that fits the equivalence base's small struct (base is a user struct var)
unsigned char __fastcall WvmTypeIsSmallMbEquivBase(unsigned short ty, SYM* s)
{
    SYM* base = s->base;
    SSR* ssr = base->ssr;

    if ((TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) &&
        TY_CLASS(base->ty) != TYC_BLOCK && TY_CLASS(base->ty) != TYC_BLOCK7 &&
        ssr != 0 && (ssr->attr & 0x1f) == 6 &&
        (TY_SIZE(ty) == (unsigned)ssr->size || TY_SIZE(ty) == 0))
        return 1;
    return 0;
}

// 10c78c40: does the symbol have to be addressed through an indirection (it is part of a struct, a byref, an
// MB temp, or a global of a managed type) rather than as a plain local/argument?
unsigned char __fastcall WvmSymRequiresIndir(SYM* s)
{
    unsigned char k = s->kind;
    SYM* base = s->base;
    SSR* ssr;

    if ((k == SK_TMP || k == SK_AUTO || k == SK_PARAM || k == SK_TA) && s->def == 0) {
        if (s != base && !WvmTypeIsSmallMbEquivBase(s->ty, s))
            return 1;
        if (TY_CLASS(s->ty) != TYC_BLOCK && TY_CLASS(s->ty) != TYC_BLOCK7 &&
            base->ssr != 0 && (base->ssr->attr & 0x1f) == 6)
            return 1;
        if (FWvmMbRequiresIndir != 0) {
            if (TY_CLASS(base->ty) == TYC_BLOCK)
                return 1;
            if (TY_CLASS(base->ty) == TYC_BLOCK7)
                return 1;
        }
    }
    ssr = base->ssr;
    if (ssr == 0 || (k != SK_GLOBAL && k != SK_GLOBAL8))
        return 0;
    if ((ssr->flags & 0x1000000) == 0) {
        if (s != base && !WvmTypeIsSmallMbEquivBase(s->ty, s))
            return 1;
        if (TY_CLASS(s->ty) == TYC_BLOCK || TY_CLASS(s->ty) == TYC_BLOCK7 || (ssr->attr & 0x1f) != 6) {
            if (FWvmMbRequiresIndir == 0)
                return 0;
            if (TY_CLASS(base->ty) != TYC_BLOCK) {
                if (TY_CLASS(base->ty) != TYC_BLOCK7)
                    return 0;
            }
            return 1;
        }
    } else if ((ssr->attr & 0x40000) == 0 && base == s) {
        return 0;
    }
    return 1;
}

// 10c78d50
int __fastcall WvmLoIsIndirectStore(TUPLE* t)
{
    TUPLE* dst = DST(t);

    if (dst != 0 && (OPC(t) != OPMBASSIGN || (TYP(t) & 0xf000) == 0x7000)) {
        if (KIND(dst) == TK_INDIR)
            return 1;
        if (KIND(dst) == TK_SYM)
            return WvmSymRequiresIndir(LSYM(dst));
    }
    return 0;
}

// 10c78da0: labels move to the WVM stream unless they are unreferenced C++ EH ('V') labels
void __fastcall WvmLoLabel(TUPLE* t)
{
    SSR_LABEL* l = t->u.ins.x24.label;

    if ((SSR_FIELD(l, 0x43, u8) & 1) == 0 || l->subcls != 'V' || l->refCount != 0)
        WvmMoveTuple(t);
}

// 10c78df0: the function entry moves over and gets a call descriptor made from its signature
__declspec(noinline) void __fastcall WvmLoEntry(FUNC* f, TUPLE* t)
{
    CALLSIG* sig;
    CALLDESCR* d;

    WvmMoveTuple(t);
    sig = TupGetCallSignature(t);
    d = (CALLDESCR*)getmem(0, 0x10);
    d->b = sig;
    d->a = 0;
    t->u.entry.f28 = (int)d;
    d->f8 = *(int*)t->u.ins.x20.entryInfo;
}

// 10c78e60: the function exit: make sure a return value is on the stack, then a ret
#pragma inline_depth(0)
void __fastcall WvmLoExit(FUNC* f, TUPLE* t)
{
    TUPLE* prev = t->u.ins.prev;

    if (Globopt_flag == 0 && OPC(prev) == 0x2a1)
        goto move;
    if (WvmFuncReturnsByRef((SSR*)f->entry))
        goto move;
    if ((f->flags & FUNCF_NOOPT) == 0) {
        SSR_FUNC* e = f->entry;
        unsigned bt = e->attr & 0x1f;                   // front-end basetype of the return value

        if (bt != 7) {                                  // 7 = void
            if (bt == 6) {                              // struct return: a temp of that type
                int tok = SSR_FIELD(e, 0x3c, int);
                TY rty = p2type(bt, SSR_FIELD(e, 0x3c, int));
                TUPLE* tmp = TupMakeTmpVar(rty);
                if ((TY_CLASS(rty) == TYC_BLOCK || TY_CLASS(rty) == TYC_BLOCK7) && LSYM(tmp)->size == 0 && tok != 0)
                    LSYM(tmp)->size = tok;
                WvmPromoteStructTemp(tmp, *(CORSIG**)(SSR_FIELD(e, 0x4c, char*) + 8));
                TupMakeUnaryNoDst(0x322, rty, tmp, TupInsertBefore, WvmStreamTail);     // ldloc
                WvmMakeReturn(0x37b, rty);
                WvmMoveTuple(t);
                return;
            }
            if (bt == 0xc) {
                TupMakeInstr(0x35d, 0x3004, TupInsertBefore, WvmStreamTail);            // ldnull
                WvmMakeReturn(0x37b, 0x3004);
            } else {
                TY rty;
                if (bt == 0xe)
                    goto move;
                rty = p2type(bt, SSR_FIELD(e, 0x3c, int));
                if (MscHasStructParam(SSR_FIELD(e, 0x3c, int), e->flags & 0x1c, rty))
                    rty = 0x1004;
                switch (rty) {
                case 0x1001: case 0x1002: case 0x1004: case 0x2001: case 0x2002: case 0x2004: default:
                    if (rty > 0x2004 && rty != 0x5004) {
                        TupMakeUnaryNoDst(0x34f, 0x5008, TupMakeFloatConst(0x5008, (u32*)&Flzero), TupInsertBefore, WvmStreamTail);   // ldc.r8
                        break;
                    }
                    TupMakeUnaryNoDst(0x34c, 0x1004, TupMakeIntConst(0x1004, 0), TupInsertBefore, WvmStreamTail);   // ldc.i4
                    break;
                case 0x1008: case 0x2008:
                    TupMakeUnaryNoDst(0x34d, 0x1008, TupMakeIntConst(0x1008, 0), TupInsertBefore, WvmStreamTail);   // ldc.i8
                    break;
                case 0x5004:
                    TupMakeUnaryNoDst(0x34e, 0x5004, TupMakeFloatConst(0x5004, (u32*)&Flzero), TupInsertBefore, WvmStreamTail);   // ldc.r4
                    break;
                }
                WvmMakeReturn(0x37b, rty);
            }
        } else
            WvmMakeReturn(0x37b, 0x8000);
    } else if (OPC(prev) == OPCALL)
        WvmMakeReturn(0x37b, TYP(prev));
    else if (OPC(prev) == OPCALL + 2)
        WvmMakeReturn(0x37b, 0x8000);
move:
    WvmMoveTuple(t);
}
#pragma inline_depth(254)

// 10c79080 (the same code as WvmLoMoveOpcode's address): unlink t and put it before the WVM stream tail
__declspec(noinline) void __fastcall WvmMoveTuple(TUPLE* t)
{
    TUPLE* tail;

    if (t->u.ins.prev != 0)
        t->u.ins.prev->u.h.next = t->u.h.next;
    if (t->u.h.next != 0)
        t->u.h.next->u.ins.prev = t->u.ins.prev;
    tail = WvmStreamTail;
    t->u.ins.prev = 0;
    t->u.h.next = 0;
    t->u.ins.prev = tail->u.ins.prev;
    tail->u.ins.prev = t;
    t->u.h.next = tail;
    t->u.ins.prev->u.h.next = t;
}

// 10c79080: the second symbol at the same address (WvmLoMoveOpcode, FUNC* unused)
void __fastcall WvmLoMoveOpcode(FUNC* f, TUPLE* t)
{
    WvmMoveTuple(t);
}

// 10c790c0: lower one operand leaf: single-def temps via their defining expression, other leaves by kind
void __fastcall WvmLoOperand(FUNC* f, TUPLE* t)
{
    if ((TKBIT(t) & TK_SYMREF_MASK) && LSYM(t)->def != 0) {
        WvmLoExpr(f, LSYM(t)->def);
        return;
    }
    switch (KIND(t)) {
    case TK_SYM:
        WvmLoLoadSym(t);
        return;
    case TK_DATAADDR:
        WvmLoSymbolAddr(t);
        return;
    case TK_CODEADDR: {
        SYM* fs = SymMakeUserVar(t->u.sym.u.ssr);
        METAINFO* mi;
        if (OPC(t) != OPEXTERNAL)
            return;
        mi = SSR_FIELD(fs->ssr, 0x4c, METAINFO*);
        if (!ClrCallIL && (Module->flags454 & 0x40) == 0 && (mi == 0 || (signed char)mi->kind < 0 || (signed char)mi->kind > 5)) {
            if (mi->f04 == 0) {
                WvmLoGetFuncDescrSym((SSR*)fs->ssr, 0);
                mi = SSR_FIELD(fs->ssr, 0x4c, METAINFO*);
            }
            WvmMakeUnary(0x3ed, TYP(t), TupMakeUserVar((SSR*)mi->f04));     // ldsfld <function pointer cell>
            return;
        }
        TupMakeUnaryNoDst(0x34a, TYP(t), t, TupInsertBefore, WvmStreamTail);    // ldftn
        return;
    }
    case TK_INDIR: {
        TUPLE* base;
        TUPLE* def;
        TY ty;
        unsigned char align = WvmLoIndirAddr(f, t, 0);
        base = t->u.mem.base;
        ty = TYP(t);
        def = 0;
        if ((TKBIT(base) & TK_SYMREF_MASK) && LSYM(base)->def != 0)
            def = LSYM(base)->def;
        if (def && KIND(def) == TK_INTRINSIC && def->u.intrin.intrin == 0x6ec) {
            if (t->u.leaf.lflags & 0x40)
                WvmMakeInstr(0x404, 0x8000);                // volatile.
            WvmMakeUnary(0x3eb, ty, SRC(LSYM(SRC(def)->u.h.next)->def));   // ldfld
            return;
        }
        if (def && KIND(def) == TK_INTRINSIC && def->u.intrin.intrin == 0x6ee) {
            unsigned op;
            TUPLE* r;
            if ((ty & 0xf000) == 0x7000)
                op = 0x3dd;                                 // ldelem
            else
                op = WvmLoLoadArrElemOpcode[TyGetIndex((t->u.h.iflags & 0x80) ? 0x3004 : ty)];
            r = WvmMakeInstr(op, ty);
            if (op == 0x3dd)
                TupAppendSrc(r, SRC(LSYM(SRC(def)->u.h.next->u.h.next)->def));
            return;
        }
        WvmMakeIndirLoadStore((t->u.h.iflags & 0x80) ? 0x3004 : ty, align, (t->u.leaf.lflags >> 6) & 1, 1);
        return;
    }
    case TK_ICONST:
        WvmLoIntConst(t);
        return;
    case TK_FCONST:
        if (TYP(t) == 0x5004)
            TupMakeUnaryNoDst(0x34e, 0x5004, t, TupInsertBefore, WvmStreamTail);   // ldc.r4
        else
            TupMakeUnaryNoDst(0x34f, 0x5008, t, TupInsertBefore, WvmStreamTail);   // ldc.r8
        return;
    default: __assume(0);
    }
}

// 10c79370: store the result of an expression to its destination leaf
void __fastcall WvmLoDst(FUNC* f, TUPLE* t)
{
    if (KIND(t) != TK_SYM) {
        unsigned char align = WvmLoIndirAddr(f, t, 1);
        WvmMakeIndirLoadStore(TYP(t), align, (t->u.leaf.lflags >> 6) & 1, 0);
        return;
    }
    WvmLoStoreSym(t);
}

// 10c793b0: push the value of a symbol (ldloc/ldarg/ldsfld, or through its address)
void __fastcall WvmLoLoadSym(TUPLE* t)
{
    TY ty;
    SYM* sym = LSYM(t);
    SSR* ssr = sym->base->ssr;
    TUPLE* p = WvmStreamTail->u.ins.prev;
    ty = TYP(t);

    // the previous instruction stored this very symbol with a field/local/arg op: dup instead of reloading
    while (p != 0) {
        if (p->u.h.iflags & 1) {
            unsigned op = OPC(p);
            if ((op == 0x3eb || op == 0x322 || op == 0x3ed || op == 0x32f) && sym == LSYM(SRC(p))) {
                TupMakeInstr(0x3ca, 0x8000, TupInsertBefore, WvmStreamTail);           // dup
                return;
            }
            break;
        }
        if (KIND(p) == TK_BLOCK)
            break;
        p = p->u.ins.prev;
    }
    if (OPC(t) == OPLOCAL) {
        if (WvmSymRequiresIndir(sym) == 0 &&
            (ssr == 0 || (ssr->flags & 0x2000000) == 0 || ssr->subcls != '&' ||
             (ssr->attr & 0x200000) != 0 || (ssr->attr & 0x1f) == 6 ||
             *WvmCorsigSkipCMod(SSR_FIELD(ssr, 0x4f, CORSIG*)) != 0x11)) {
            TupMakeUnaryNoDst(sym->kind == SK_PARAM ? 0x32f : 0x322, ty, t, TupInsertBefore, WvmStreamTail);
            return;
        }
        WvmLoSymbolAddr(t);
        if (TF(sym, 6, unsigned char) & 0x40)
            ty = 0x3004;
    } else {
        if (sym->kind == SK_FUNC || ssr == 0 || (ssr->flags & 0x200000) == 0) {
            WvmLoSymbolAddr(t);
            if (TF(sym, 6, unsigned char) & 0x40)
                ty = 0x3004;
            WvmMakeIndirLoadStore(ty, TF(sym, 0x2c, unsigned char), (t->u.leaf.lflags >> 6) & 1, 1);
            return;
        }
        if (WvmSymRequiresIndir(sym) == 0) {
            if (t->u.leaf.lflags & 0x40)
                WvmMakeInstr(0x404, 0x8000);               // volatile.
            WvmMakeUnary(0x3ed, ty, t);                    // ldsfld
            return;
        }
        WvmLoSymbolAddr(t);
    }
    WvmMakeIndirLoadStore(ty, TF(sym, 0x2c, unsigned char), (t->u.leaf.lflags >> 6) & 1, 1);
}

// 10c79580: pop the stack top into a symbol
void __fastcall WvmLoStoreSym(TUPLE* t)
{
    SYM* sym = LSYM(t);
    TY ty = TYP(t);

    if (OPC(t) != OPLOCAL) {
        if (t->u.leaf.lflags & 0x40)
            WvmMakeInstr(0x404, 0x8000);                   // volatile.
        TupMakeUnaryNoDst(0x3ee, ty, t, TupInsertBefore, WvmStreamTail);               // stsfld
        return;
    }
    TupMakeUnaryNoDst(sym->kind != SK_PARAM ? 0x322 + 0x7 + 0x0 : 0x335, ty, t, TupInsertBefore, WvmStreamTail);   // stloc/starg
}

// 10c79600: push the address of a leaf
void __fastcall WvmLoAddr(FUNC* f, TUPLE* t)
{
    if (KIND(t) > 3) {
        if (KIND(t) != TK_CODEADDR) {
            WvmLoIndirAddr(f, t, 1);
            return;
        }
        {
            SYM* s = SymMakeUserVar(t->u.sym.u.ssr);
            unsigned op = OPC(t);
            op -= OPEXTERNAL;
            if (op != 0)
                ICE(0x11ff);
            WvmLoGetFuncDescrSym((SSR*)s->ssr, 0);
            ICE(0x11fa);
        }
        return;
    }
    WvmLoSymbolAddr(t);
}

// 10c79670: push the address of a local/argument/static (ldloca / ldarga / ldsflda), plus its offset
void __fastcall WvmLoSymbolAddr(TUPLE* t)
{
    SYM* sym = LSYM(t);

    if (OPC(t) - OPLOCAL == 0) {
        SYM* base = sym->base;
        TY ty = base->ty;
        TUPLE* a;
        if (KIND(t) == TK_DATAADDR)
            TupMakeSym(OPLOCAL, TYP(t), sym);
        a = TupMakeSym(OPLOCAL, ty, base);
        TupMakeUnaryNoDst(sym->kind == SK_PARAM ? 0x3f7 : 0x3f1, 0x1004, a, TupInsertBefore, WvmStreamTail);
        if (sym->offset == 0)
            return;
        TupMakeUnaryNoDst(0x34c, 0x1004, TupMakeIntConst(0x1004, sym->offset), TupInsertBefore, WvmStreamTail);
    } else {
        SYM* m = sym->base;
        if (m->equivNext == 0) {
            sym->fl5 |= 2;
        } else {
            for (; m != 0; m = m->equivNext)
                m->fl5 |= 2;
        }
        TupMakeUnaryNoDst(0x3f0, 0x2004, t, TupInsertBefore, WvmStreamTail);          // ldsflda
        if (sym->offset == 0)
            return;
        if (WvmSymRequiresIndir(sym) == 0)
            return;
        WvmLoIntConst(TupMakeIntConst(0x1004, sym->offset));
    }
    WvmMakeInstr(0x368, 0x1004);                                                     // add
}

// 10c797c0: push the address an indirection refers to (field of an object, array element, or base+index+disp)
__forceinline static TUPLE* LoIntConstInl(TY ty, __int64 value)
{
    TUPLE* t = TupAlloc(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    t->u.icon.value = TupFixIval(value, ty);
    return t;
}
unsigned char __fastcall WvmLoIndirAddr(FUNC* f, TUPLE* ind, int noFold)
{
    unsigned char align = ind->u.mem.align;
    TUPLE* base = ind->u.mem.base;

    if (base != 0) {
        if (TKBIT(base) & TK_SYMREF_MASK) {
            TUPLE* def = LSYM(base)->def;
            if (def != 0 && KIND(def) == TK_INTRINSIC) {
                unsigned n = def->u.intrin.intrin;
                if (n == 0x6ec) {                               // field address
                    TUPLE* obj;
                    obj = SRC(LSYM(SRC(def))->def);
                    if (noFold == 0) {
                        if (KIND(obj) == TK_DATAADDR &&
                            LSYM(obj)->kind != SK_TMP && LSYM(obj)->kind != SK_AUTO &&
                            LSYM(obj)->kind != SK_PARAM && LSYM(obj)->kind != SK_TA &&
                            WvmSymRequiresIndir(LSYM(obj)) == 0) {
                            KIND(obj) = TK_SYM;
                            TupChangeLeafType(obj, TYP(obj));
                            WvmLoLoadSym(obj);
                            return align;
                        }
                        if ((TKBIT(obj) & TK_SYMREF_MASK) && LSYM(obj)->def != 0 &&
                            KIND(LSYM(obj)->def) == TK_INTRINSIC && LSYM(obj)->def->u.intrin.intrin == 0x6ed) {
                            TUPLE* d2 = LSYM(obj)->def;
                            TUPLE* inner = SRC(LSYM(SRC(d2)->u.h.next)->def);
                            WvmLoOperand(f, SRC(LSYM(SRC(d2))->def));
                            if (SRC(d2)->u.leaf.lflags & 0x40)
                                WvmMakeInstr(0x404, 0x8000);
                            WvmMakeUnary(0x3eb, TYP(d2), inner);                                 // ldfld
                            return align;
                        }
                    }
                    WvmLoOperand(f, obj);
                    return align;
                }
                if (n == 0x6ed || n == 0x21e || n == 0x608 || n == 0x6f4) {
                    WvmLoIntrin(f, def);
                    return align;
                }
                if (n == 0x6ee) {                               // array element address: array, index
                    WvmLoOperand(f, SRC(LSYM(SRC(def))->def));
                    WvmLoOperand(f, SRC(LSYM(SRC(def)->u.h.next)->def));
                    return align;
                }
            }
        }
        WvmLoOperand(f, base);
    }
    if (ind->u.mem.index != 0) {
        WvmLoOperand(f, ind->u.mem.index);
        if (ind->u.mem.base != 0)
            WvmMakeInstr(0x368, TYP(ind->u.mem.base));              // add
    }
    if (ind->u.mem.sym != 0 || (ind->u.mem.base == 0 && ind->u.mem.index == 0)) {
        TY aty;
        WvmLoIntConst(LoIntConstInl(0x2004, (int)(intptr_t)ind->u.mem.f18));
        if (ind->u.mem.base == 0) {
            if (ind->u.mem.index == 0)
                return align;
            aty = TYP(ind->u.mem.index);
        } else {
            aty = TYP(ind->u.mem.base);
        }
        WvmMakeInstr(0x368, aty);                                   // add
    }
    return align;
}

// 10c79a50: unaligned. prefix with the alignment constant
void __fastcall WvmMakeUnaligned(unsigned short bits, int align)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = 0x2004;
    c->u.icon.value = (unsigned)align;
    TupMakeUnaryNoDst(0x405, 0x1004, c, TupInsertBefore, WvmStreamTail);
}

// 10c79aa0: ldind/stind of type ty (volatile. / unaligned. prefixes first)
__declspec(noinline) TUPLE* __fastcall WvmMakeIndirLoadStore(unsigned short ty, unsigned char align, int isVolatile, int isLoad)
{
    int bits = TY_SIZE(ty) * 8;
    int bytes = (int)((__int64)1 << (unsigned char)(align - 1));     // align: log2 of the alignment, plus 1

    if (bits > bytes * 8 && bytes > 0 && (bytes <= 2 || bytes == 4))
        WvmMakeUnaligned(bits, bytes);
    if (isVolatile)
        WvmMakeInstr(0x404, 0x8000);                // volatile.
    return TupMakeInstr(isLoad ? WvmLoLoadIndOpcode[TyGetIndex(ty)] : WvmLoStoreIndOpcode[TyGetIndex(ty)], ty,
                        TupInsertBefore, WvmStreamTail);
}

// 10c79b40: lower the expression tree of t (dispatch on the IL opcode)
void __fastcall WvmLoExpr(FUNC* f, TUPLE* t)
{
    switch (OPC(t)) {
    case 0x28a: case 0x28c: case 0x28d: case 0x28f: case 0x291: case 0x292: case 0x293: case 0x294: case 0x29a:
        WvmLoUnary(f, t); return;
    case 0x299: WvmLoOvCheck(f, t); return;
    case 0x29d: case 0x29e: WvmLoMBUnary(f, t); return;
    case 0x2a1: WvmLoOperand(f, SRC(t)); WvmMakeReturn(0x37b, TYP(t)); return;
    case 0x2a5: case 0x2a6: case 0x2a7: case 0x2a9: case 0x2aa: case 0x2ab: case 0x2ac: case 0x2ad: case 0x2ae: case 0x2b0:
        WvmLoBinary(f, t, 0); return;
    case 0x2b6: case 0x2b7: case 0x2b8: case 0x2b9: case 0x2ba: case 0x2bb: case 0x2bc:
        WvmLoOperand(f, SRC(t)); WvmLoOperand(f, SRC(t)->u.h.next); return;
    case 0x2be: WvmLoCall(f, t); return;
    case 0x2bf: case 0x2c0: case 0x2c7: WvmLoBranch(f, t); return;
    case 0x2c9: WvmLoSwitch(f, t, 0); return;
    case 0x2cb: WvmLoQuestion(f, t); return;
    case 0x2cc: WvmLoIntrin(f, t); return;
    case 0x2c2: case 0x2c3: case 0x2c4: case 0x2c5: case 0x2c6: case 0x2ca: case 0x2cf: case 0x2d0: case 0x2d1: case 0x2d2:
    case 0x2d3: case 0x2d4: case 0x2d5: case 0x2d7: case 0x2da: case 0x2db: case 0x2df: case 0x2e0: case 0x2e1: case 0x2e3:
    case 0x2e8: case 0x2e9: case 0x2eb:
        WvmMoveTuple(t); return;
    case 0x2dc: WvmLoPopState(f, t); return;
    case 0x2d6: case 0x2d9: case 0x2e2: case 0x2e6: case 0x2e7: case 0x2ea: WvmLoExcept(f, t); return;
    default: __assume(0);
    }
}

// 10c79cf0: ldc.i4 / ldc.i8 (an int64 that fits a signed int is loaded as ldc.i4 + conv.i8)
void __fastcall WvmLoIntConst(TUPLE* t)
{
    TY ty = TYP(t);
    unsigned size;

    if (t->u.h.iflags & 0x80)
        ty = 0x3004;
    size = TY_SIZE(ty);
    if (size == 8 && (TY_CLASS(ty) == 1 || TY_CLASS(ty) == 2 || TY_CLASS(ty) == 3 || TY_CLASS(ty) == 4)) {
        int hi = (int)(t->u.icon.value >> 32);
        unsigned lo = (unsigned)t->u.icon.value;
        if (hi == 0 && lo < 0x80000000u) {
            TupMakeUnaryNoDst(0x34c, 0x1004, t, TupInsertBefore, WvmStreamTail);   // ldc.i4
            WvmMakeInstr(0x3a1, 0x1008);                                           // conv.i8
            return;
        }
    }
    TupMakeUnaryNoDst(WvmLoLdcOpcode[TyGetIndex(ty)], ty, t, TupInsertBefore, WvmStreamTail);
}

// 10c79da0
void __fastcall WvmLoUnary(FUNC* f, TUPLE* t)
{
    TY ty = TYP(t);

    WvmLoOperand(f, SRC(t));
    switch (OPC(t)) {
    case 0x28c: case OPCONVERT: WvmLoConvert(t, 0); return;
    case OPNOT: WvmMakeInstr(0x3c1, ty); return;
    case OPNEG: WvmMakeInstr(0x3c2, ty); return;
    case 0x29a: WvmLoOvConvert(t); return;
    case 0x28a: case 0x28d: case 0x28f: case 0x294: case 0x2d6: return;
    default: __assume(0);
    }
}

// 10c79e70: conv.* between the IL types of the source and destination (flag: force the conversion)
void __fastcall WvmLoConvert(TUPLE* t, unsigned char flag)
{
    TUPLE* src = SRC(t);
    TUPLE* dst = DST(t);
    TY sty = TYP(src);
    TY dty = TYP(dst);
    unsigned sc, dc;

    if ((src->u.h.iflags & 0x80) == 0 &&
        ((TKBIT(src) & TK_SYMREF_MASK) == 0 || (LSYM(src)->fl6 & 0x40) == 0)) {
        if (sty == dty && (sty & 0xf000) != 0x5000 && flag == 0)
            return;
    } else {
        TupMakeInstr(0x39c, 0x1004, TupInsertBefore, WvmStreamTail);   // conv.i
    }
    sc = TY_CLASS(sty);
    dc = TY_CLASS(dty);
    switch (WvmLoConversion[sc * 7 + dc]) {
    case 0:
        if (TY_SIZE(dty) <= TY_SIZE(sty) || TY_SIZE(dty) != 4 || flag != 0)
            TupMakeInstr(WvmLoConvOpcode[TyGetIndex(dty)], dty, TupInsertBefore, WvmStreamTail);
        break;
    case 1: case 2:
        if (TY_SIZE(sty) < TY_SIZE(dty)) {
            if (TY_SIZE(dty) == 4 && flag == 0)
                return;
            if (TY_SIZE(sty) < TY_SIZE(dty))
                TupMakeInstr(0x3a0 + (dty == 0x2008), 0x2004, TupInsertBefore, WvmStreamTail);   // conv.i4 / conv.i8
        }
        if (sty == 0x1008 && TY_SIZE(dty) < 8) {
            if (TY_SIZE(dty) != 4)
                ICE(0x1500);
            TupMakeInstr(0x3a0, 0x1004, TupInsertBefore, WvmStreamTail);                         // conv.i4
        }
        if (TY_SIZE(dty) < 4 || flag != 0)
            TupMakeInstr(WvmLoConvOpcode[TyGetIndex(dty)], dty, TupInsertBefore, WvmStreamTail);
        break;
    case 3: case 7: case 11:
        if (TY_SIZE(sty) < 4) {
            if (sc == 1) {
                TupMakeInstr(0x3a0, 0x1004, TupInsertBefore, WvmStreamTail);                     // conv.i4
            } else {
                TupMakeUnaryNoDst(0x34c, 0x1004, TupMakeIntConst(0x1004, dty != 0x2002 ? 0xff : 0xffff), TupInsertBefore, WvmStreamTail);
                TupMakeInstr(0x3bf, 0x1004, TupInsertBefore, WvmStreamTail);                     // and
            }
        }
        if (sc == 2)
            TupMakeInstr(0x3bd, 0x5008, TupInsertBefore, WvmStreamTail);                         // conv.r.un
        if (TY_SIZE(dty) == 4)
            TupMakeInstr(0x3a2, 0x5004, TupInsertBefore, WvmStreamTail);                         // conv.r4
        else
            TupMakeInstr(0x3a3, dty, TupInsertBefore, WvmStreamTail);                            // conv.r8
        break;
    case 4: case 5: case 6: case 8: case 9: case 10:
        if ((TY_SIZE(dty) > TY_SIZE(sty) || TY_SIZE(dty) != 4 || flag != 0) && (TY_SIZE(dty) != TY_SIZE(sty) || (TY_SIZE(dty) < 4 && sc != dc) || flag != 0)) {
            if (sc == 2 && TY_SIZE(dty) == 8) {
                TupMakeInstr(0x3a7, dty, TupInsertBefore, WvmStreamTail);                        // conv.u8
                return;
            }
            TupMakeInstr(WvmLoConvOpcode[TyGetIndex(dty)], dty, TupInsertBefore, WvmStreamTail);
        }
        break;
    case 12: case 13: case 14:
        if (TY_SIZE(sty) == 4)
            TupMakeInstr(0x3a3, 0x5008, TupInsertBefore, WvmStreamTail);                         // conv.r8
        if (TY_SIZE(dty) > 4) {
            TupMakeInstr(0x3a1, 0x1008, TupInsertBefore, WvmStreamTail);                         // conv.i8
            return;
        }
        TupMakeInstr(dc != 2 ? 0x3a0 : 0x3a6, dty, TupInsertBefore, WvmStreamTail);              // conv.i4 / conv.u4
        if (TY_SIZE(dty) < 4) {
            if (dc == 1) {
                TupMakeInstr(WvmLoConvOpcode[TyGetIndex(dty)], dty, TupInsertBefore, WvmStreamTail);
            } else {
                TupMakeUnaryNoDst(0x34c, 0x1004, TupMakeIntConst(0x1004, dty != 0x2002 ? 0xff : 0xffff), TupInsertBefore, WvmStreamTail);
                TupMakeInstr(0x3bf, 0x1004, TupInsertBefore, WvmStreamTail);
            }
        }
        break;
    case 15:
        TupMakeInstr(0x3a3 - (TY_SIZE(dty) != 8), dty, TupInsertBefore, WvmStreamTail);           // conv.r8 / conv.r4
        break;
    default: __assume(0);
    }
}

// 10c7a340: conv.ovf.*
void __fastcall WvmLoOvConvert(TUPLE* t)
{
    TY ty = TYP(t);
    unsigned op;

    if ((TYP(SRC(t)) & 0xf000) == 0x2000)
        op = ((unsigned int*)WvmLoOvConvUOpcode)[TyGetIndex(ty)];
    else
        op = ((unsigned int*)WvmLoOvConvOpcode)[TyGetIndex(ty)];
    TupMakeInstr(op, ty, TupInsertBefore, WvmStreamTail);
}

// 10c7a390: struct copy (`dst = src` of an MB type): cpblk/cpobj, ldobj/stobj, or field-wise through temps
static __forceinline int LoMBAlign(TUPLE* p)
{
    unsigned char k = (TKBIT(p) & TK_MEMREF_MASK) ? p->u.mem.align : LSYM(p)->alignCode;
    return 1 << (k - 1);
}
void __fastcall WvmLoMBUnary(FUNC* f, TUPLE* t)
{
    TUPLE* src;
    TUPLE* dst;

    if (OPC(t) == OPMBARG) {
        WvmLoOperand(f, SRC(t));
        return;
    }
    src = SRC(t);
    dst = DST(t);

    if ((TYP(src) & 0xf000) == 0x7000 && KIND(src) == TK_INDIR && (TKBIT(src->u.mem.base) & TK_SYMREF_MASK) &&
        LSYM(src->u.mem.base)->def != 0 && KIND(LSYM(src->u.mem.base)->def) == TK_INTRINSIC &&
        LSYM(src->u.mem.base)->def->u.intrin.intrin == 0x6ee) {
        WvmLoOperand(f, src);
        if (KIND(dst) == TK_SYM)
            WvmLoStoreSym(dst);
        return;
    }
    {
        unsigned sk = KIND(src);
        if (sk == TK_SYM && KIND(dst) == TK_SYM &&
            WvmSymRequiresIndir(LSYM(src)) == 0 && WvmSymRequiresIndir(LSYM(dst)) == 0) {
            WvmLoLoadSym(src);
            WvmLoStoreSym(dst);
            return;
        }
        if ((TKBIT(src) & TK_SYMREF_MASK) && LSYM(src)->def != 0 && (TYP(t) & 0xf000) != 0x7000) {
            SYM* s = LSYM(src);
            TUPLE* def;
            if (KIND(dst) == TK_SYM && WvmSymRequiresIndir(LSYM(dst)) == 0) {
                WvmLoOperand(f, src);
                WvmLoStoreSym(dst);
                return;
            }
            // the source temp is defined by a call/arg: give it a home first
            def = s->def;
            if (s->base->equivNext == 0)
                s->def = 0;
            else
                SymSetSyDef(s, 0);
            if (OPC(def) == OPCALL)
                WvmPromoteStructTemp(DST(def), WvmGetTypeSigCallSrc(def));
            else
                WvmPromoteStructTemp(DST(def), WvmGetTypeSigSrc(def));
            WvmLoStatement(f, def);
        }
    }
    if (TupIsStatementRoot(t) && (TYP(t) & 0xf000) != 0x7000)
        WvmLoAddr(f, dst);
    if ((TYP(t) & 0xf000) == 0x7000) {
        int viaFld = 0;
        if (dst != 0 && KIND(dst) == TK_INDIR && (TKBIT(dst->u.mem.base) & TK_SYMREF_MASK) &&
            LSYM(dst->u.mem.base)->def != 0 && KIND(LSYM(dst->u.mem.base)->def) == TK_INTRINSIC &&
            LSYM(dst->u.mem.base)->def->u.intrin.intrin == 0x6ec) {
            WvmLoAddr(f, dst);
            viaFld = 1;
        }
        WvmLoOperand(f, SRC(t));
        if (viaFld)
            return;
    } else {
        TUPLE* s2 = SRC(t);
        if ((TKBIT(s2) & TK_SYMREF_MASK) == 0 || LSYM(s2)->def == 0)
            WvmLoAddr(f, s2);
        else
            WvmLoOperand(f, s2);
    }
    if (TupIsStatementRoot(t)) {
        if ((TYP(t) & 0xf000) != 0x7000) {
            int sa, da, a;
            TUPLE* d2;
            WvmLoIntConst(TupMakeIntConst(0x1004, TY_SIZE(TYP(t))));
            sa = LoMBAlign(DST(t));                        // alignments of the two sides
            da = LoMBAlign(SRC(t));
            a = sa < da ? sa : da;
            if (a * 8 < 0x20 && a > 0 && (a < 3 || a == 4))
                WvmMakeUnaligned(a * 8, a);
            d2 = DST(t);
            if ((d2->u.leaf.lflags & 0x40) || (SRC(t)->u.leaf.lflags & 0x40))
                WvmMakeInstr(0x404, 0x8000);               // volatile.
            WvmMakeInstr(0x365, 0x8000);                   // cpblk
            return;
        }
        if (KIND(dst) == TK_SYM)
            WvmLoStoreSym(dst);
    }
}

// 10c7a710: binary operator: pick the MSIL opcode, push both operands, emit it. ovf: checked variant
void __fastcall WvmLoBinary(FUNC* f, TUPLE* t, int ovf)
{
    TY ty = TYP(t);
    unsigned op;
    TUPLE* b = SRC(t)->u.h.next;

    // The original's IL opcode space places DIV/REM next to MUL (0x2a8/0x2a9) and SHL/SHR at 0x2ad/0x2ae,
    // giving one contiguous 10-case jump table with no range check.
    switch (OPC(t)) {
    case 0x2a5: op = !ovf ? 0x368 : (((ty & 0xf000) - 0x2000) == 0 ? 0x36a : 0x369); break;
    case 0x2a6: op = !ovf ? 0x36b : (((ty & 0xf000) - 0x2000) == 0 ? 0x36d : 0x36c); break;
    case 0x2a7: op = !ovf ? 0x36e : (((ty & 0xf000) - 0x2000) == 0 ? 0x370 : 0x36f); break;
    case OPDIV:
        op = TY_CLASS(ty) == TYC_UINT ? 0x372 : 0x371;
        if (TY_CLASS(ty) == TYC_FLOAT) {
            if (KIND(b) == TK_FCONST && _FMcompare(&b->u.fcon.value, 1, &Flzero) != 0)
                warning(3, 0x2d3);                 // division by zero
        } else if (KIND(b) == TK_ICONST && b->u.icon.value == 0) {
            warning(3, 0x2d3);
        }
        break;
    case OPREM:
        op = TY_CLASS(ty) == TYC_UINT ? 0x374 : 0x373;
        if (KIND(b) == TK_ICONST && b->u.icon.value == 0)
            warning(3, 0x2d4);                     // remainder by zero
        break;
    case OPAND: op = 0x3bf; break;
    case OPOR: op = 0x3be; break;
    case OPXOR: op = 0x3c0; break;
    case OPSHL: op = 0x3c5; break;
    case OPSHR: op = TY_CLASS(ty) == TYC_UINT ? 0x3c7 : 0x3c6; break;
    default: __assume(0);
    }
    WvmLoOperand(f, SRC(t));
    WvmLoOperand(f, SRC(t)->u.h.next);
    TupMakeInstr(op, ty, TupInsertBefore, WvmStreamTail);
}

// 10c7a900: overflow-checked expression (OPOVCHECK)
void __fastcall WvmLoOvCheck(FUNC* f, TUPLE* t)
{
    TUPLE* s = SRC(t);

    if ((TYP(s) & 0xf000) == 0x5000) {
        WvmLoOperand(f, s);
        WvmMakeInstr(0x3a8, TYP(s));                    // ckfinite
        return;
    }
    if ((TKBIT(s) & TK_SYMREF_MASK) && LSYM(s)->def != 0) {
        TUPLE* d = LSYM(s)->def;
        if (OPC(d) - OPADD <= 2)
            WvmLoBinary(f, d, 1);
        else
            WvmLoExpr(f, d);
        return;
    }
    if (KIND(s) == TK_ICONST && (s->u.leaf.lflags2 & 0x40)) {
        WvmLoIntConst(TupMakeIntConst(0x1004, 0x100));
        WvmMakeInstr(0x3ad, 0x1001);                    // conv.ovf.i8 [I]
        WvmMakeInstr(0x3cb, 0x1001);                    // pop
    }
    WvmLoOperand(f, s);
}

// 10c7aa00: OPPOPSTATE: the frame's EH state is saved in a temp; spill struct sources of the consuming
// instruction into temps (typed from their signatures) and lower those statements first
void __fastcall WvmLoPopState(FUNC* f, TUPLE* t)
{
    TUPLE* use;
    TUPLE* l;
    TUPLE* hit = 0;
    TUPLE* u2;

    use = TupFindUseSym(t, LSYM(DST(t)), &hit);
    u2 = DST(t);
    TupRemoveSrc(use, hit);
    TupRemoveDst(t, u2);
    for (l = SRC(use); l; l = l->u.h.next) {
        if ((TKBIT(l) & TK_SYMREF_MASK) && LSYM(l)->def != 0) {
            TUPLE* def = LSYM(l)->def;
            TUPLE* s = SRC(def);
            if (((TKBIT(s) & TK_SYMREF_MASK) && LSYM(s)->def != 0) || KIND(s) == TK_INDIR) {
                TY ty = TYP(s);
                SYM* ts = SymMakeTmpReg(ty);
                TUPLE* r = TupMakeSym(OPLOCAL, ty, ts);
                CORSIG* sig;
                TUPLE* ni;
                SymPromoteTmpvar(ts, 0);
                sig = WvmGetTypeSigSrc(def);
                if (sig != 0) {
                    SSR* ssr = LSYM(r)->base->ssr;
                    ssr->flags |= 0x2000000;
                    SSR_FIELD(ssr, 0x4f, CORSIG*) = sig;
                }
                if (OPC(def) == OPARG)
                    ni = TupMakeUnary(OPASSIGN, TYP(s), r, s, TupInsertBefore, def);
                else {
                    TUPLE* sz = TupAlloc(TK_ICONST);
                    sz->u.h.opcode = OPICONST;
                    sz->u.h.type = 0x1004;
                    sz->u.icon.value = TY_SIZE(TYP(s));
                    ni = TupMakeMbUnary(OPMBASSIGN, TYP(s), r, s, sz, TupInsertBefore, def);
                }
                TupReplaceSrc(def, s, r);
                WvmLoStatement(f, ni);
            }
        }
    }
    WvmMoveTuple(t);
}

// 10c7abd0: call / calli / callvirt / newobj: push the arguments, then the call with its descriptor
static __forceinline TUPLE* LoCallInstr(unsigned opcode, unsigned short ty)
{
    TUPLE* tail = WvmStreamTail;
    unsigned size = TupKindSize[TK_INSTR];
    TUPLE* r = TupSizeFreeList[size];

    if (r) {
        TupSizeFreeList[size] = r->u.h.next;
        memset(r, 0, size);
    } else if (size + 4 > 0x40 || (r = TupSizeFreeList[size + 4]) == 0) {
        r = getmem(0, size);
    } else {
        TupSizeFreeList[size + 4] = r->u.h.next;
        memset(r, 0, size);
    }
    r->u.h.kind = TK_INSTR;
    r->u.h.iflags |= 1;
    r->u.h.opcode = opcode;
    r->u.h.type = ty;
    r->u.instr.dst = 0;
    r->u.instr.src = 0;
    TupAppendSrcInstrMemRefRegs(r);
    r->u.ins.prev = tail->u.ins.prev;
    tail->u.ins.prev = r;
    r->u.h.next = tail;
    *(TUPLE**)r->u.ins.prev = r;
    r->u.ins.line = (u16)LineOffset;
    return r;
}
static __forceinline TUPLE* LoCallMakeCall(unsigned op, unsigned short ty, TUPLE* target,
                                          unsigned char flags, CALLDESCR* d)
{
    TUPLE* tail = WvmStreamTail;
    unsigned size = TupKindSize[TK_CALL];
    TUPLE* t = TupSizeFreeList[size];

    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
        memset(t, 0, size);
    } else if (size + 4 > 0x40 || (t = TupSizeFreeList[size + 4]) == 0) {
        t = getmem(0, size);
    } else {
        TupSizeFreeList[size + 4] = t->u.h.next;
        memset(t, 0, size);
    }
    t->u.h.kind = TK_CALL;
    t->u.h.iflags |= 1;
    t->u.h.opcode = op;
    t->u.h.type = ty;
    t->u.call.callflags = flags;
    t->u.instr.dst = 0;
    if (TKBIT(target) & TK_LEAF_MASK) {
        if (target->u.leaf.lflags & 0x10)
            target = TupCopy(target);
        target->u.leaf.lflags |= 0x10;
    }
    t->u.instr.src = target;
    TupAppendSrcInstrMemRefRegs(t);
    t->u.ins.prev = tail->u.ins.prev;
    tail->u.ins.prev = t;
    t->u.h.next = tail;
    *(TUPLE**)t->u.ins.prev = t;
    t->u.ins.line = (u16)LineOffset;
    t->u.call.descr = d;
    return t;
}
void __fastcall WvmLoCall(FUNC* f, TUPLE* t)
{
    TY ty = TYP(t);
    TUPLE* target = SRC(t);
    int indirect = KIND(target) != TK_CODEADDR;
    int managed;
    unsigned op;
    CALLSIG* sig;
    CALLDESCR* d;
    void* dsym;
    TUPLE* a;
    TY retTy;
    TUPLE* call;

    if (indirect) {
        SYM* is = SymMakeUserVar(WvmIndirCallSymbol);
        managed = 0;
        op = 0x376;                                             // calli
        target = TupMakeIndir(OPBASED, 0x3004, is, 0, 0, 0, 5, log2(3) + 2);
    } else {
        SSR* ssr = target->u.sym.u.ssr;
        METAINFO* mi = SSR_FIELD(ssr, 0x4c, METAINFO*);
        if (mi == 0 || mi->kind < 0 || mi->kind > 5) {
            managed = 0;
            op = 0x375;                                         // call
        } else {
            managed = 1;
            op = (t->u.call.callflags & 8) ? 0x3e8              // newobj
                                          : (((t->u.call.callflags & 4) | 0x6ea) >> 1);   // callvirt / call
        }
    }
    sig = TupGetCallSignature(t);
    if (managed) {
        dsym = (void*)t->u.call.descr;
        if (dsym == 0)
            dsym = target->u.sym.u.ssr;
    } else if (indirect || SRC(t)->u.sym.u.ssr == 0) {
        dsym = (void*)t->u.call.descr;
    } else {
        dsym = SRC(t)->u.sym.u.ssr;
        if (t->u.call.descr != 0)
            dsym = (void*)t->u.call.descr;
    }
    d = (CALLDESCR*)getmem(0, 0x10);
    d->f8 = (int)dsym;
    d->b = sig;
    d->a = 0;

    for (a = SRC(t)->u.h.next; a != 0; a = a->u.h.next) {
        // a lone last argument made by the 0x6fc intrinsic makes it a callvirt
        if (a->u.h.next == 0 && (TKBIT(a) & TK_SYMREF_MASK) && LSYM(a)->def != 0 &&
            OPC(LSYM(a)->def) == OPINTRINSIC && LSYM(a)->def->u.intrin.intrin == 0x6fc)
            op = 0x377;
        WvmLoOperand(f, a);
    }
    if (indirect)
        WvmLoOperand(f, SRC(t));
    retTy = 0x8000;
    if (DST(t) == 0) {
        retTy = sig->rty;
        ty = 0x8000;
    }
    if (f->flags & FUNCF_NOOPT)
        LoCallInstr(0x378, 0x8000);                             // tail.
    Function->flags |= 0x800;
    call = LoCallMakeCall(op, ty, target, t->u.call.callflags, d);
    if (ty == 0x8000 && retTy != 0x8000)
        WvmMakeInstr(0x3cb, 0x8000);                            // pop the unused result
}

// 10c7af30: the descriptor symbol of a function (follows aliases; unmanaged thunks get their native entry)
SSR* __fastcall WvmLoGetFuncDescrSym(SSR* s, unsigned char make)
{
    SSR* d;

    if (make != 0 && (s->flags & 0x200000) == 0 && (SSR_FIELD(s, 0x39, u8) & 1) == 0)
        return s;
    d = CiGetFormalDescrSym((SSR_FUNC*)s, (s->attr >> 14) & 1);
    if (s->attr & 0x8000) {
        int key = SSR_FIELD(s, 0x50, int);
        MODULE* m = d->module;
        SSR* a;
        SSR_FIELD(d, 0x3f, int) = key;
        a = symlookglobal(key, m);
        if (a == 0) {
            if (Ltcg == 0 || (key != 0 && (Entry == 0 || Entry->module == m)))
                a = symlooklocal(key, 0, m);
        }
        WvmLoGetFuncDescrSym(a, 0);
    }
    if ((s->attr & 0x4000) && (s->flags & 0xc) != 0xc && (SSR_FIELD(d, 0x39, u8) & 1) &&
        (SSR_FIELD(d, 0x8e, u8) & 0x80)) {
        if (SSR_FIELD(d, 0x9c, SSR*) != 0)
            return SSR_FIELD(d, 0x9c, SSR*);
        if (make != 0) {
            WvmMdMakeUnmanagedThunkNativeEntry(d);
            d = SSR_FIELD(d, 0x9c, SSR*);
        }
    }
    return d;
}

// 10c7b010: conditional branch (OPBRANCH) or goto (OPGOTO, also tail jumps to other functions)
void __fastcall WvmLoBranch(FUNC* f, TUPLE* t)
{
    TUPLE* tail = WvmStreamTail;

    if (OPC(t) == OPGOTO) {
        SSR* ssr = SRC(t)->u.sym.u.ssr;
        if (ssr->cls != 3) {                                    // goto to another function: a tail jump
            METAINFO* mi = SSR_FIELD(ssr, 0x4c, METAINFO*);
            int managed = !(mi == 0 || mi->kind < 0 || mi->kind > 5);
            CALLSIG* sig = TupEnterCallSignature(0, 0x8000, 0, 0, 0);
            CALLDESCR* d;
            if (!managed)
                to_be_emitted_aux(ssr, 1);
            d = (CALLDESCR*)getmem(0, 0x10);
            d->a = 0;
            d->b = sig;
            d->f8 = (int)SRC(t)->u.sym.u.ssr;
            WvmMakeCall(0x379, 0x2004, SRC(t), 0, d);           // jmp
            return;
        } else {
            WvmMakeBranch(0x381, 0, 0, ((SSR_LABEL*)ssr)->tuple);       // br
        }
    } else if (OPC(t) == OPBRANCH) {
        TUPLE* cmp = LSYM(SRC(t))->def;                         // (the condition leaf is src[0]; target is src[1]?)
        unsigned cc = TYP(t) & 0xf;
        TY cty;
        unsigned bop;
        TUPLE* br;

        cmp = LSYM(SRC(t)->u.h.next)->def;
        if ((cc == CC_EQ || cc == CC_NE) && OPC(cmp) == OPCMP) {
            TUPLE* z = SRC(cmp)->u.h.next;
            if (KIND(z) == TK_ICONST && z->u.icon.value == 0 && TY_SIZE(TYP(z)) < 5) {
                WvmLoOperand(f, SRC(cmp));
                WvmMakeBranch((cc != CC_EQ) + 0x382, 0x1004, cc, SRC(t)->u.sym.u.ssr ? ((SSR_LABEL*)SRC(t)->u.sym.u.ssr)->tuple : 0);
                return;
            }
        }
        WvmLoOperand(f, SRC(t)->u.h.next);
        cty = TYP(cmp);
        bop = WvmMapCondcodeToOpcode(t, cty);
        br = TupMakeBranch(bop, cc, ((SSR_LABEL*)SRC(t)->u.sym.u.ssr)->tuple, 0, 0, TupInsertBefore, WvmStreamTail);
        br->u.br.f38 = cty;
    }
}

// 10c7b250: MSIL branch opcode for a condition code (signed / unsigned-or-unordered variants)
unsigned long __fastcall WvmMapCondcodeToOpcode(TUPLE* t, unsigned short ty)
{
    unsigned cc = (OPC(t) == OPQUESTION) ? t->u.q.cc : (TYP(t) & 0xf);
    int uns = (TY_CLASS(ty) == 2) || (TY_CLASS(ty) == 5 && (((unsigned char*)t)[0xb] & 1) == 0);

    switch (cc) {
    case CC_EQ: return 0x384;                       // beq
    case CC_NE: return 0x38d;                       // bne.un
    case CC_GT: return uns ? 0x38a : 0x386;         // bgt.un / bgt
    case CC_LE: return uns ? 0x38b : 0x387;         // ble.un / ble
    case CC_GE: return uns ? 0x389 : 0x385;         // bge.un / bge
    case CC_LT: return uns ? 0x38c : 0x388;         // blt.un / blt
    default: __assume(0);
    }
}

// a new TK_LABEL tuple (and its SSR_LABEL) with line number `line`
static TUPLE* WvmNewLabel(u16 line)
{
    TUPLE* l = TupMakeLabel(newlabel());

    l->u.ins.line = 0;
    l->u.ins.line = line;
    return l;
}

// 10c7b340: OPSWITCH. First call (from the statement lowering): push the selector, move the switch aside.
// Second call (WvmLowerSwitches, after flow opts): expand it into `switch` plus one `_case` branch per value
// (holes go to the default label) and a final br to the default.
__forceinline static TUPLE* SwAllocInl(unsigned char kind)
{
    unsigned size = TupKindSize[kind];
    TUPLE* t = TupSizeFreeList[size];
    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
    } else if ((t = TupSizeFreeList[size + 4]) != 0) {
        TupSizeFreeList[size + 4] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, size);
        t->u.h.kind = kind;
        return t;
    }
    memset(t, 0, size);
    t->u.h.kind = kind;
    return t;
}

__forceinline static TUPLE* SwIntConstInl(int value)
{
    TUPLE* t = SwAllocInl(TK_ICONST);

    t->u.h.opcode = OPICONST;
    t->u.h.type = 0x1004;
    t->u.icon.value = value;
    return t;
}

__forceinline static TUPLE* SwUseLeafInl(TUPLE* l)
{
    if (TKBIT(l) & TK_LEAF_MASK) {
        if (l->u.leaf.lflags & 0x10)
            l = TupCopy(l);
        l->u.leaf.lflags |= 0x10;
    }
    return l;
}

__forceinline static void SwAddToBranchListInl(TUPLE* label, TUPLE* br)
{
    TUPLE* n = SwAllocInl(TK_BRLIST);

    n->u.brl.tup = br;
    if (label->u.label.refs) {
        label->u.label.refs->u.brl.tail->u.h.next = n;
    } else {
        label->u.label.refs = n;
        n->u.brl.tail = n;
    }
    label->u.label.refs->u.brl.tail = n;
    label->u.ins.x24.label->refCount++;
}

__forceinline static TUPLE* SwMakeBranchInl(unsigned opcode, TUPLE* target, TUPLE* where)
{
    TUPLE* t = SwAllocInl(TK_BRANCH);
    TUPLE* n;

    ((CCBITS*)&t->u.h.type)->cc = 0;
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    if (target->u.h.kind == TK_LABEL) {
        SwAddToBranchListInl(target, t);
        n = SwAllocInl(TK_CODEADDR);
        n->u.h.opcode = OPINTERNAL;
        n->u.sym.u.ssr = (SSR*)target->u.ins.x24.label;
        target = n;
    }
    target = SwUseLeafInl(target);
    t->u.instr.src = target;
    if (opcode >= 0x2c1 && (opcode <= 0x2c8 || opcode == 0x408))
        t->u.h.iflags |= 8;
    TupAppendSrcInstrMemRefRegs(t);
    TupInsertBefore(where, t);
    t->u.ins.line = (u16)LineOffset;
    return t;
}

void __fastcall WvmLoSwitch(FUNC* f, TUPLE* sw, unsigned char expand)
{
    TUPLE* c;
    TUPLE* tail;
    TUPLE* deflt;
    int count = 0;
    int cur = 0;
    int val;

    WvmHasSwitch = 1;
    if (expand == 0) {
        TUPLE* tail2;

        WvmLoOperand(f, SRC(sw));
        TupRemoveSrc(sw, SRC(sw));
        if (sw->u.ins.prev != 0)
            sw->u.ins.prev->u.h.next = sw->u.h.next;
        if (sw->u.h.next != 0)
            sw->u.h.next->u.ins.prev = sw->u.ins.prev;
        tail2 = WvmStreamTail;
        sw->u.ins.prev = 0;
        sw->u.h.next = 0;
        sw->u.ins.prev = tail2->u.ins.prev;
        tail2->u.ins.prev = sw;
        sw->u.h.next = tail2;
        sw->u.ins.prev->u.h.next = sw;
        return;
    }
    WvmStreamTail = sw;
    for (c = sw->u.sw.cases; c != 0; c = c->u.h.next)
        count = c->u.cs.v10 + 1;
    TupMakeUnaryNoDst(0x3c8, 0x8000, SwIntConstInl(count), TupInsertBefore, WvmStreamTail);   // switch
    deflt = sw->u.sw.deflt;
    tail = WvmStreamTail;
    val = count;
    c = sw->u.sw.cases;
    for (;;) {
        TUPLE* target;
        TUPLE* br;
        WvmStreamTail = tail;
        if (c == 0) {
            // the default: br <default>
            br = SwMakeBranchInl(0x381, deflt, tail);
            br->u.br.f38 = 0;
            WvmStreamTail = 0;
            TupFreeList(sw->u.sw.cases);
            sw->u.sw.cases = 0;
            TupRemove(sw);
            return;
        }
        target = (cur < c->u.cs.v0c) ? sw->u.sw.deflt : c->u.cs.label;
        br = SwMakeBranchInl(0x3c9, target, tail);      // _case <label>
        br->u.br.f38 = 0;
        TupAppendSrc(br, SwIntConstInl(val));
        cur++;
        val--;
        tail = WvmStreamTail;
        if (c->u.cs.v10 < cur)
            c = c->u.h.next;
    }
}

// 10c7b800: OPQUESTION (cond ? a : b): ceq/cgt/clt for 1/0 results, else branches around the two values
void __fastcall WvmLoQuestion(FUNC* f, TUPLE* q)
{
    TUPLE* cmp = LSYM(SRC(q))->def;
    TY cty = TYP(cmp);
    TY qty = TYP(q);
    TUPLE* a = SRC(q)->u.h.next;
    TUPLE* b = a->u.h.next;
    unsigned intq = (1u << TY_CLASS(qty)) & 0x1e;
    unsigned cc = q->u.q.cc;
    TUPLE* l1;
    TUPLE* l2;

    if (intq && KIND(a) == TK_ICONST && KIND(b) == TK_ICONST && TY_SIZE(TYP(a)) < 5 && TY_SIZE(TYP(b)) < 5 &&
        a->u.icon.value == 1 && b->u.icon.value == 0 && OPC(cmp) == OPCMP &&
        (cc == CC_EQ || cc == CC_GT || cc == CC_UGT || cc == CC_LT || cc == CC_ULT)) {
        int sgn = ((1u << (cty >> 12)) & 0x1e) == 0 || (cty & 0xf000) == 0x1000;
        WvmLoOperand(f, SRC(cmp));
        WvmLoOperand(f, SRC(cmp)->u.h.next);
        switch (cc) {
        case CC_EQ:  WvmMakeInstr(0x37c, qty); return;                        // ceq
        case CC_LT:  WvmMakeInstr(sgn ? 0x37f : 0x380, qty); return;          // clt / clt.un
        case CC_GT:  WvmMakeInstr(sgn ? 0x37d : 0x37e, qty); return;          // cgt / cgt.un
        case CC_ULT: WvmMakeInstr(0x380, qty); return;
        case CC_ULE: WvmMakeInstr(0x37e, qty); return;                        // [I] cgt.un
        default:     WvmMakeInstr(0x37e, qty); return;
        }
    }

    l1 = WvmNewLabel(q->u.ins.line);
    if (intq && KIND(a) == TK_ICONST && KIND(b) == TK_ICONST && TY_SIZE(TYP(a)) < 5 && TY_SIZE(TYP(b)) < 5) {
        int av = (int)a->u.icon.value, bv = (int)b->u.icon.value;
        if (av == -bv || av == ~bv) {
            // a == -b or ~b: load b-side constant, branch over a neg/not
            TupMakeUnaryNoDst(0x34c, 0x1004, TupMakeIntConst(0x1004, av), TupInsertBefore, WvmStreamTail);
            WvmLoOperand(f, SRC(q));
            WvmMakeBranch(WvmMapCondcodeToOpcode(q, cty), cty, (unsigned char)cc, l1);
            WvmMakeInstr(av == -bv ? 0x3c2 : 0x3c1, qty);                     // neg / not
            WvmLoLabel(l1);
            return;
        }
    }
    l2 = WvmNewLabel(q->u.ins.line);
    {
        TUPLE* br;
        WvmLoOperand(f, SRC(q));
        br = TupMakeBranch(WvmMapCondcodeToOpcode(q, cty), (unsigned char)cc, 0, 0, 0, TupInsertBefore, WvmStreamTail);
        br->u.br.f38 = cty;
    }
    WvmLoOperand(f, b);
    WvmMakeBranch(0x381, 0x1004, 0, l2);                                      // br l2
    WvmLoLabel(l1);
    WvmLoOperand(f, a);
    WvmLoLabel(l2);
}

// 10c7bc30: a copy of a varargs function symbol under its "converted" name (new SSR of class 4 with its own
// meta info record)
static SSR* __fastcall WvmLoVaIntrinConvertName(SSR* orig)
{
    int size = ssr_sizeof(4);
    SSR* s = SsrFreeList[4];
    int nlen;
    char* nm;
    int k;
    void* mod;

    if (s != 0) {
        SsrFreeList[4] = s->hashNext;
        memset(s, 0, size);
    } else {
        s = (SSR*)getmem(4, size);
    }
    mod = Module;
    s->cls = 4;
    SSR_FIELD(s, 0x8, void*) = mod;
    if (SSR_FIELD(mod, 0x454, char) & 0x80)
        SSR_FIELD(s, 0x4c, void*) = getmem(4, 0x1d);
    k = Key;
    s->cls = 4;
    if (k == 0)
        fatal(0x37);
    s->key = k;
    Key = k + 1;
    {
        char* oname = orig->name;
        nlen = (int)strlen(oname) + 1;
        nm = (char*)getmem(4, nlen);
        memcpy(nm, oname, nlen);
    }
    s->name = nm;
    TF(s, 0x20, int) = TF(orig, 0x20, int);
    s->fl32 &= 0xfc;
    s->attr = (s->attr & 0xfffffe87) | 0x2087;
    SSR_FIELD(SSR_FIELD(s, 0x4c, SSR*), 0xc, int) = SSR_FIELD(orig, 0x4b, int);
    {
        SSR* p = SSR_FIELD(s, 0x4c, SSR*);
        int v = SSR_FIELD(orig, 0x47, int);
        SSR_FIELD(p, 0x10, int) = v;
        orig->fl32 |= 1;
        SsrTryAddEntryPredefinedInfo(s);
    }
    return s;
}

// 10c7bd30: the defining tuple of the first source when it is a single-def temp, else t itself
TUPLE* __fastcall WvmGetIntrinArg(TUPLE* t)
{
    TUPLE* s = SRC(t);

    if (TKBIT(s) & TK_SYMREF_MASK) {
        TUPLE* def = LSYM(s)->def;
        return def ? def : t;
    }
    return t;
}

// 10c7bd50: do two (managed) field symbols have the same type signature (past modifiers)?
int __fastcall WvmMatchFieldType(SSR* a, SSR* b)
{
    unsigned* sa = (a->flags & 0x2000000) ? (unsigned*)ModGetCorSig(a, 0) : 0;
    unsigned* sb = (TF(b, 0x18, unsigned) & 0x2000000) ? (unsigned*)ModGetCorSig(b, 0) : 0;
    int na, nb, oa, ob;

    if (sa == 0 || sb == 0)
        return 0;
    if (a == b)
        return 1;
    na = (int)sa[0];
    nb = (int)sb[0];
    oa = IMetaSkipSigModifier(sa + 1, na);
    ob = IMetaSkipSigModifier(sb + 1, nb);
    if (na - oa != nb - ob)
        return 0;
    return memcmp((char*)(sa + 1) + oa, (char*)(sb + 1) + ob, na - oa) == 0;
}

// alignment (in bytes, as a log2-based power) of the pointer operand of a cpblk/initblk: the constant-address
// alignment recorded on its defining tuple, else 1 << align log2 as WvmLoIntrin computes it
static int WvmLoBlkAlign(TUPLE* p, int icline)
{
    if (p == 0 || KIND(p) == TK_SYMSET || LSYM(p)->def == 0) {
        return 1 << (p ? p->u.mem.align : 0);     // [I] the leaf's own alignment
    } else {
        TUPLE* c = SRC(LSYM(p)->def);
        unsigned v, a, b;
        if (KIND(c) != TK_ICONST)
            ICE(icline);
        v = (unsigned)c->u.icon.value >> 1;
        for (a = 0; v >> a; a++)
            ;
        for (b = 0; (2u >> b); b++)
            ;
        return (a + 1 < b + 1) ? (int)(a + 1) : (int)(b + 1);
    }
}

// 10c7be80: lower an intrinsic tuple to its MSIL instruction(s); `n` is the intrinsic number
void __fastcall WvmLoIntrin(FUNC* f, TUPLE* t)
{
    unsigned n = t->u.intrin.intrin;
    TY ty = TYP(t);
    TUPLE* a = SRC(t);
    TUPLE* b = a ? a->u.h.next : 0;
    TUPLE* c = b ? b->u.h.next : 0;
    TUPLE* r;
    unsigned op = 0;
    TY oty = 0;
    int flag80 = 0;

    switch (n) {
    case 0x17a:                                         // ldstr
        a = SRC(LSYM(a)->def);
        r = TupMakeUnaryNoDst(0x35b, 0x3004, (TKBIT(a) & TK_SYMREF_MASK) ? LSYM(a)->def : a, TupInsertBefore, WvmStreamTail);
        r->u.h.iflags |= 0x80;
        goto done;
    case 0x18:
        WvmLoOperand(f, a); WvmLoOperand(f, b);
        TupMakeInstr(0x373, ty, TupInsertBefore, WvmStreamTail);   // rem
        goto done;
    case 0x96: case 0xac: case 0x97: case 0xad: {       // cpblk / initblk
        int sa, da, al;
        WvmLoOperand(f, a); WvmLoOperand(f, b); WvmLoOperand(f, c);
        da = WvmLoBlkAlign(c->u.h.next ? 0 : (TUPLE*)0, (n == 0x96 || n == 0xac) ? 0x1b07 : 0x1b46);
        sa = (n == 0x96 || n == 0xac) ? WvmLoBlkAlign(b->u.h.next, 0x1b0f) : da;
        al = (n == 0x96 || n == 0xac) ? (da < sa ? da : sa) : da;
        if (al * 8 < 0x20 && al > 0 && (al < 3 || al == 4))
            WvmMakeUnaligned(al * 8, al);
        if ((n == 0x96 || n == 0xac) && ((a->u.leaf.lflags & 0x40) || (b->u.leaf.lflags & 0x40)))
            TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
        else if ((n == 0x97 || n == 0xad) && (a->u.leaf.lflags & 0x40))
            TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
        TupMakeInstr((n == 0x96 || n == 0xac) ? 0x365 : 0x366, ty, TupInsertBefore, WvmStreamTail);
        return;
    }
    case 0xd8:                                          // alloca
        WvmLoOperand(f, a);
        TupMakeInstr(0x32e, ty, TupInsertBefore, WvmStreamTail);          // localloc
        f->flags |= 0x200;
        goto done;
    case 0xdc: {                                        // va_start: call the converted-name helper
        SSR* h;
        TUPLE* tg;
        TUPLE* cl;
        TUPLE* leaf = SRC(LSYM(b ? a->u.h.next : a)->def);        // [I]
        CALLDESCR* d;
        void* sig;
        WvmLoOperand(f, a);
        h = WvmLoVaIntrinConvertName((SSR*)a);
        tg = TupMakeCodeAddr(OPEXTERNAL, h);
        cl = TupMakeCall(OPCALL, 0x2004, 0, tg, 0, TupInsertBefore, WvmStreamTail);
        TupAppendSrc(cl, TupCopy(SRC(t)));
        sig = TupGetCallSignature(cl);
        TupUnlinkSrc(cl, tg);
        TupRemove(cl);
        d = TupGetCallDescr(0, sig);
        d->f8 = (int)h;
        WvmMakeCall(OPCALL == 0 ? 0 : 0x375, 0x2004, tg, 0xc, d);
        TupMakeUnaryNoDst(0x3fe, 0x2004, leaf, TupInsertBefore, WvmStreamTail);
        goto done;
    }
    case 0xdd: case 0x221: {                            // va_arg / va_end style helper calls
        SSR* h;
        TUPLE* tg;
        TUPLE* cl;
        CALLDESCR* d;
        void* sig;
        WvmLoOperand(f, a);
        if (n == 0xdd) {
            TupMakeInstr(0x3ca, TYP(a), TupInsertBefore, WvmStreamTail);     // dup
            WvmLoOperand(f, b);
        }
        h = WvmLoVaIntrinConvertName((SSR*)a);
        tg = TupMakeCodeAddr(OPEXTERNAL, h);
        cl = TupMakeCall(OPCALL, 0x2004, 0, tg, 0, TupInsertBefore, WvmStreamTail);
        TupAppendSrc(cl, TupCopy(n == 0xdd ? b : a));
        if (n == 0xdd) {
            TUPLE* tmp = TupMakeTmpUnary(OPASSIGN, 0x1004, TupMakeIntConst(0x1004, 0), TupInsertBefore, WvmStreamTail);
            TupAppendSrc(cl, DST(tmp));
            TupAppendSrc(cl, TupCopy(a));
            sig = TupGetCallSignature(cl);
            TupUnlinkSrc(cl, tg);
            TupRemove(cl);
            TupFree(tmp);
        } else {
            sig = TupGetCallSignature(cl);
            TupUnlinkSrc(cl, tg);
            TupRemove(cl);
        }
        d = TupGetCallDescr(0, sig);
        d->f8 = (int)h;
        WvmMakeCall(0x375, 0x2004, TupMakeCodeAddr(OPEXTERNAL, h), 0xc, d);
        return;
    }
    case 0xe9: WvmLoOperand(f, a); WvmLoOperand(f, b); TupMakeInstr(0x3c5, ty, TupInsertBefore, WvmStreamTail); return;     // shl
    case 0xea: WvmLoOperand(f, a); WvmLoOperand(f, b); TupMakeInstr(0x3c7, ty, TupInsertBefore, WvmStreamTail); return;     // shr.un
    case 0xeb: WvmLoOperand(f, a); WvmLoOperand(f, b); TupMakeInstr(0x3c6, ty, TupInsertBefore, WvmStreamTail); return;     // shr
    case 0xec:                                                                              // 32x32->64 multiply
        WvmLoOperand(f, a); TupMakeInstr(0x3a1, ty, TupInsertBefore, WvmStreamTail);        // conv.i8
        WvmLoOperand(f, b); TupMakeInstr(0x3a1, ty, TupInsertBefore, WvmStreamTail);
        TupMakeInstr(0x36e, ty, TupInsertBefore, WvmStreamTail);                            // mul
        return;
    case 0xed:
        WvmLoOperand(f, a); TupMakeInstr(0x3a7, ty, TupInsertBefore, WvmStreamTail);        // conv.u8 [I]
        WvmLoOperand(f, b); TupMakeInstr(0x3a7, ty, TupInsertBefore, WvmStreamTail);
        TupMakeInstr(0x36e, ty, TupInsertBefore, WvmStreamTail);
        return;

    case 0x340:                                         // ldtoken
        {
            TUPLE* d = LSYM(SRC(a)->u.sym.u.sym ? a : a)->def;
            TUPLE* tk = SRC(LSYM(a)->def);
            TupMakeUnaryNoDst(0x3ea, 0x3004, (TKBIT(tk) & TK_SYMREF_MASK) ? LSYM(tk)->def : tk, TupInsertBefore, WvmStreamTail);
            (void)d;
        }
        return;

    // simple typed instructions on one operand: [op, type]
    case 0x17b: op = 0x3cc; oty = 0x3004; goto one_operand;                 // castclass
    case 0x17c: op = 0x3e7; oty = 0x3004; flag80 = 1; goto one_operand;     // newarr
    case 0x21d: op = 0x3fa; oty = 0x2004; goto one_operand;                 // box
    case 0x21e: op = 0x3fb; oty = 0x2004; goto one_operand;                 // unbox
    case 0x608: op = 0x3fc; oty = 0x2004; flag80 = 1; goto one_operand;     // unbox.any
    case 0x21a: op = 0x3f5; oty = 0x8000; goto one_operand_ret;             // initobj
    case 0x6ef: op = 0x3f3; oty = 0x2004; goto one_operand_ret;             // [I] cpobj
    case 0x6f1: op = 0x3fe; oty = 0x2004; goto one_operand_ret;             // [I] refanyval
    case 0x6f4: op = 0x3fe; oty = 0x2004; flag80 = 1; goto one_operand_ret; // [I]
    case 0x535: op = 0x400; oty = 0x2004; goto no_operand;                  // [I] sizeof
    case 0x6fc: op = 0x462; oty = 0x3004; goto no_operand_ret;              // [I] constrained.
one_operand:
        WvmLoOperand(f, a);
        WvmGetIntrinArg(t);
        r = TupMakeUnaryNoDst(op, oty, WvmGetIntrinArg(t), TupInsertBefore, WvmStreamTail);
        if (flag80)
            r->u.h.iflags |= 0x80;
        goto done;
one_operand_ret:
        WvmLoOperand(f, a);
        r = TupMakeUnaryNoDst(op, oty, WvmGetIntrinArg(t), TupInsertBefore, WvmStreamTail);
        if (flag80)
            r->u.h.iflags |= 0x80;
        goto done;
no_operand:
        TupMakeUnaryNoDst(op, oty, WvmGetIntrinArg(t), TupInsertBefore, WvmStreamTail);
        goto done;
no_operand_ret:
        TupMakeUnaryNoDst(op, oty, WvmGetIntrinArg(t), TupInsertBefore, WvmStreamTail);
        return;

    case 0x17e:                                         // isinst
        WvmLoOperand(f, a);
        TupMakeInstr(0x3cd, 0x1004, TupInsertBefore, WvmStreamTail);
        if (DST(t) != 0)
            return;
        goto pop;

    case 0x21b: {                                       // ldobj / ldfld through a typed address
        TUPLE* p = SRC(LSYM(a)->def);
        TUPLE* d = (TKBIT(p) & TK_SYMREF_MASK) ? LSYM(p)->def : 0;
        TUPLE* g;
        if (d == 0 || KIND(d) != TK_INTRINSIC) {
            if (KIND(p) == TK_DATAADDR && WvmSymRequiresIndir(LSYM(p)) == 0 &&
                (LSYM(p)->base->ty == ty || WvmTypeIsSmallMbEquivBase(ty, LSYM(p)))) {
                KIND(p) = TK_SYM;
                TupChangeLeafType(p, TYP(p));
                WvmLoLoadSym(p);
                goto after_ld;
            }
            goto ldobj;
        } else if (d->u.intrin.intrin == 0x6ed) {
            if (WvmMatchFieldType(LSYM(a)->base, ((SYM*)SRC(d)->u.sym.u.sym)->base) == 0)
                goto ldobj;
            WvmLoOperand(f, SRC(d));
            if (SRC(d)->u.h.next->u.leaf.lflags & 0x40)
                TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
            WvmMakeUnary(0x3eb, ty, SRC(LSYM(SRC(d)->u.h.next)->def));      // ldfld
            goto after_ld;
        } else if (d->u.intrin.intrin != 0x6ee || WvmMatchFieldType(LSYM(a)->base, ((SYM*)SRC(d)->u.sym.u.sym)->base) == 0) {
            goto ldobj;
        }
        WvmLoOperand(f, a);
        WvmStreamTail->u.ins.prev->u.h.opcode = 0x3dd;                       // the ldelema became ldelem
        goto after_ld;
ldobj:
        WvmLoOperand(f, a);
        g = WvmGetIntrinArg(t);
        if (a->u.leaf.lflags & 0x40)
            TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
        WvmMakeUnary(0x3f2, ty, SRC(g));                                    // ldobj
after_ld:
        if (DST(t) != 0)
            return;
        goto pop;
    }

    case 0x21c: {                                       // stobj / stfld through a typed address
        TUPLE* da = SRC(LSYM(a)->def);
        TUPLE* sv = SRC(LSYM(a->u.h.next)->def);
        if (KIND(da) == TK_DATAADDR && WvmSymRequiresIndir(LSYM(da)) == 0) {
            TY dty = LSYM(da)->ty;
            if (KIND(sv) == TK_DATAADDR && WvmSymRequiresIndir(LSYM(sv)) == 0) {
                KIND(da) = TK_SYM;
                TupChangeLeafType(da, TYP(da));
                WvmLoLoadSym(da);
                KIND(sv) = (KIND(sv) != TK_DATAADDR) * 4 + 2;
                TupChangeLeafType(sv, TYP(sv));
                if (sv->u.leaf.lflags & 0x40)
                    TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
                WvmLoStoreSym(sv);
                return;
            }
            if ((TKBIT(sv) & TK_SYMREF_MASK) && LSYM(sv)->def != 0 && KIND(LSYM(sv)->def) == TK_INTRINSIC &&
                LSYM(sv)->def->u.intrin.intrin == 0x6ed) {
                TUPLE* d2 = LSYM(sv)->def;
                WvmLoOperand(f, a);
                KIND(da) = (KIND(da) != TK_DATAADDR) * 4 + 2;
                TupChangeLeafType(da, TYP(da));
                WvmLoLoadSym(da);
                if (SRC(d2)->u.h.next->u.leaf.lflags & 0x40)
                    TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
                WvmMakeUnary(0x3ec, dty, SRC(LSYM(SRC(d2))->def));          // stfld
                return;
            }
        }
        WvmLoOperand(f, a);
        WvmLoOperand(f, b);
        TupMakeUnaryNoDst(0x3f4, 0x8000, WvmGetIntrinArg(t), TupInsertBefore, WvmStreamTail);   // stobj
        return;
    }

    case 0x689: {                                       // stobj / stfld by value
        TUPLE* d = SRC(LSYM(a)->def);
        TUPLE* dd = (TKBIT(d) & TK_SYMREF_MASK) ? LSYM(d)->def : 0;
        if (dd && KIND(dd) == TK_INTRINSIC && dd->u.intrin.intrin == 0x6ed) {
            WvmLoOperand(f, a);
            WvmLoOperand(f, b);
            if (SRC(dd)->u.h.next->u.leaf.lflags & 0x40)
                TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
            WvmMakeUnary(0x3ec, ty, SRC(WvmGetIntrinArg(t)));
            return;
        }
        WvmLoOperand(f, a);
        WvmLoOperand(f, b);
        if (a->u.leaf.lflags & 0x40)
            TupMakeInstr(0x404, 0x8000, TupInsertBefore, WvmStreamTail);
        WvmMakeUnary(0x3f4, ty, SRC(WvmGetIntrinArg(t)));
        return;
    }

    case 0x6b0:  WvmLoOperand(f, a); WvmLoConvert(t, 1); return;
    case 0x6e5:  WvmLoOperand(f, a); return;
    case 0x6e6:  return;
    case 0x610: case 0x21f:
        TupMakeInstr(0x321, 0x8000, TupInsertBefore, WvmStreamTail);      // break
        return;
    case 0x6ed:                                         // ldflda
        WvmLoOperand(f, a);
        TupMakeUnaryNoDst(0x3ef, 0x2004, SRC(LSYM(a->u.h.next)->def), TupInsertBefore, WvmStreamTail);
        return;
    case 0x6ee:                                         // ldelema
        WvmLoOperand(f, a);
        WvmLoOperand(f, b);
        TupMakeUnaryNoDst(0x3dc, 0x2004, SRC(LSYM(a->u.h.next)->def), TupInsertBefore, WvmStreamTail);
        return;
    case 0x6f0:                                         // arglist
        TupMakeInstr(0x3f8, 0x2004, TupInsertBefore, WvmStreamTail);
        if (DST(t) != 0)
            return;
        goto pop;
    case 0x6f2:                                         // mkrefany
        WvmLoOperand(f, a);
        if (DST(t) != 0) {
            WvmMakeUnary(0x3fd, ty, SRC(WvmGetIntrinArg(t)));
            return;
        }
        goto pop;
    case 0x6f3:
        WvmLoOperand(f, a);
        TupMakeInstr(0x3cb, 0x8000, TupInsertBefore, WvmStreamTail);
        if (DST(t) != 0)
            return;
        goto pop;
    case 0x6f8: {                                       // ldftn through a descriptor
        TUPLE* d = LSYM(a)->def;
        TUPLE* s0 = SRC(d);
        WvmLoGetFuncDescrSym(s0->u.sym.u.ssr, 0);
        WvmMakeUnary(0x3ed, TYP(s0), TupMakeUserVar(s0->u.sym.u.ssr));
        return;
    }
    case 0x6fa:
        WvmLoOperand(f, a);
        if (DST(t) != 0 && KIND(t) != TK_SYMSET)
            return;
        goto pop;
    default:
        ICE(0x1f97);
    }
done:
    if (DST(t) != 0)
        return;
pop:
    TupMakeInstr(0x3cb, 0x8000, TupInsertBefore, WvmStreamTail);          // pop the unused result
}

// 10c7d4e0: lower the terminator/exit/EH-return opcodes (OPEXTRA classes: 0 ret, 1 return-struct-by-value ...)
void __fastcall WvmLoExcept(FUNC* f, TUPLE* t)
{
    TUPLE* s;

    switch (t->u.h.opcode) {
    case 0x2d9: {                                   // OPCORRETHROW-ish: copy a struct operand with ldind/stind pairs
        TY sty;
        unsigned size;
        unsigned char align;
        int volat;
        s = SRC(t);
        if (s == 0)
            return;
        sty = TYP(s);
        if (!((TY_CLASS(sty) == TYC_BLOCK || TY_CLASS(sty) == TYC_BLOCK7) &&
              (KIND(s) == TK_INDIR || (KIND(s) == TK_SYM && WvmSymRequiresIndir(LSYM(s)))))) {
            WvmLoOperand(f, s);
            return;
        }
        volat = (s->u.leaf.lflags >> 6) & 1;
        size = TY_SIZE(sty);
        if (KIND(s) == TK_SYM) {
            WvmLoSymbolAddr(s);
            align = TF(LSYM(SRC(t)), 0x2c, unsigned char);
        } else {
            TUPLE* ix = s->u.mem.index;
            if (ix != 0 && (TKBIT(ix) & TK_SYMREF_MASK) && LSYM(ix)->def != 0 && KIND(LSYM(ix)->def) == TK_INTRINSIC) {
                WvmLoIntrin(f, LSYM(ix)->def);
                align = SRC(t)->u.mem.align;
            } else {
                align = WvmLoIndirAddr(f, s, 1);
            }
        }
        for (; size >= 8; size -= 8) {
            if (size > 8)
                WvmMakeInstr(0x3ca, 0x8000);    // dup
            WvmMakeIndirLoadStore(0x1008, align, volat, 1);
            if (size > 8) {
                WvmMakeInstr(0x3cb, 0x8000);    // pop
                WvmMakeInstr(0x35a, 0x1004);
                WvmMakeInstr(0x368, 0x1004);    // add
            }
        }
        if (size >= 4) {
            if (size > 4)
                WvmMakeInstr(0x3ca, 0x8000);
            WvmMakeIndirLoadStore(0x1004, align, volat, 1);
            if (size > 4) {
                WvmMakeInstr(0x3cb, 0x8000);
                WvmMakeInstr(0x356, 0x1004);
                WvmMakeInstr(0x368, 0x1004);
            }
            size -= 4;
        }
        if (size >= 2) {
            if (size & 1)
                WvmMakeInstr(0x3ca, 0x8000);
            WvmMakeIndirLoadStore(0x1002, align, volat, 1);
            if (size & 1) {
                WvmMakeInstr(0x3cb, 0x8000);
                WvmMakeInstr(0x354, 0x1004);
                WvmMakeInstr(0x368, 0x1004);
            }
            size -= 2;
        }
        if (size != 0)
            WvmMakeIndirLoadStore(0x1001, align, volat, 1);
        return;
    }
    case 0x2e2:
        if (SRC(t) == 0) {
            WvmMakeReturn(0x407, 0x8000);       // endfinally/leave-style return
            return;
        }
        // fall through
    case 0x2d6:
        WvmLoOperand(f, SRC(t));
        WvmMakeReturn(0x406, 0x8000);
        return;
    case 0x2e6:
        WvmLoOperand(f, SRC(t));
        WvmMakeInstr(0x3cf, TYP(SRC(t)));       // throw
        return;
    case 0x2e7:
        WvmMakeInstr(0x3d0, 0x8000);            // rethrow
        return;
    case 0x2ea:
        WvmMakeStackAdjust(0);
        if (DST(t) == 0) {
            WvmMakeInstr(0x3cb, 0x8000);
            return;
        }
        if (SRC(t) != 0)
            TupMakeUnaryNoDst(0x3fc, 0x2004, SRC(t), TupInsertBefore, WvmStreamTail);
        return;
    default: __assume(0);
    }
}

// 10c7d8d0: after the stream has been laid back into the flow graph: turn the structured EH markers into
// labelled clauses (WVM_eh list) and leave-style branches
void __fastcall WvmFinLowerExcept(FUNC* f)
{
    TUPLE* t;
    TUPLE* end = LASTBB(f)->end;
    TUPLE* next;
    TCF* retstubs = 0;
    TCF* prevcf = 0;

    if ((f->flags & 0x140000) && !(Module->flags444 & 4))
        WvmEhStatesToTryFaults(f);
    TCFfree = 0;
    TCFstack = 0;
    for (t = FIRSTBB(f)->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        switch (t->u.h.opcode) {
        case OPEXITSAVE + 0x0:                  // 0x2c6: dropped
            TupFreeList(t->u.instr.src);
            t->u.instr.src = 0;
            TupRemove(t);
            break;
        case 0x2ca: {                           // end-of-handler: add the leave/branch and bind the label
            TUPLE* p1 = TupFindPrevInstr(t);
            TUPLE* p2 = TupFindPrevInstr(p1);
            TUPLE* lab;
            unsigned po = p1->u.h.opcode;
            if (po != 0x2d2 && po != 0x2e9 && po != 0x2ee && p2->u.h.opcode != 0x408) {
                TUPLE* br = TupMakeBranch(0x408, 0, 0, 0, 0, TupInsertAfter, t);
                br->u.br.f38 = 0;
            }
            lab = TupFindOrMakeAnAdjacentLabel(t);
            TF(lab->u.ins.x24.label, 0x43, unsigned) |= 1;
            switch (po) {
            case 0x2d0: TF(p1->u.instr.dst, 0x78, TUPLE*) = lab; break;
            case 0x2d2: case 0x2d4: TF(p1->u.instr.dst, 0x30, SSR_LABEL*) = lab->u.ins.x24.label; break;
            case 0x2e1: TF(TF(p1->u.instr.dst, 0xc, void*), 0x3c, TUPLE*) = lab; break;
            case 0x2e9: TF(TF(p1->u.instr.dst, 0x8, void*), 0xc, TUPLE*) = lab; break;
            case 4: TF(*(void**)p1->u.instr.dst, 0x1c, TUPLE*) = lab; break;
            }
            break;
        }
        case 0x2cf: {                           // __try (SEH)
            TCFREC* r = (TCFREC*)t->u.instr.dst;
            TUPLE* pl = TupFindPrevLabelOrInstr(t);
            TUPLE* lab;
            if (pl != 0 && KIND(pl) == TK_LABEL && pl->u.ins.x24.label->refCount > 0)
                TupMakeInstr(0x41a, 0x8000, TupInsertBefore, pl);
            lab = TupFindOrMakeAnAdjacentLabel(t);
            TF(r, 0x38, TUPLE*) = lab;
            TF(lab->u.ins.x24.label, 0x43, unsigned) |= 1;
            TF(r, 0x78, int) = 0;
            TCFpushSEH(r);
            break;
        }
        case 0x2d1: case 0x2d3: {
            TUPLE* lab;
            TupFindPrevLabelOrInstr(t);
            lab = TupFindOrMakeAnAdjacentLabel(t);
            TF(t->u.instr.dst, 0x1c, SSR_LABEL*) = lab->u.ins.x24.label;
            TF(lab->u.ins.x24.label, 0x43, unsigned) |= 1;
            break;
        }
        case 0x2d2: case 0x2e9: case 0x2ee: {   // end of try/except/finally: marker + pop
            TUPLE* m;
            if (t->u.h.opcode != 0x2ee) {
                m = TupAlloc(TK_INSTR);
                m->u.h.iflags |= 1;
                m->u.h.opcode = 0x407;
                m->u.h.type = 0x8000;
                TupAppendSrcInstrMemRefRegs(m);
                m->u.ins.prev = t->u.ins.prev;
                t->u.ins.prev = m;
                m->u.h.next = t;
                *(TUPLE**)m->u.ins.prev = m;
                m->u.ins.line = (u16)LineOffset;
                if (t->u.h.opcode != 0x2d2 && t->u.h.opcode != 0x2e9)
                    break;
                {
                    // record the clause
                    EHCLAUSE* c = (EHCLAUSE*)getmem(0, 0x14);
                    c->handler = (TUPLE*)t->u.instr.dst;
                    c->next = 0;
                    if (WVM_eh_tail != 0) {
                        WVM_eh_tail->next = c;
                    } else {
                        WVM_eh_head = c;
                    }
                    WvmEHClauseCount++;
                    WVM_eh_tail = c;
                }
            }
            {
                TCF* n = TCFstack;
                TCFstack = n->next;
                n->next = TCFfree;
                TCFfree = n;
            }
            break;
        }
        case 0x2d4: case 0x2eb: {
            EHCLAUSE* c = (EHCLAUSE*)getmem(0, 0x14);
            c->handler = (TUPLE*)t->u.instr.dst;
            c->next = 0;
            if (WVM_eh_tail != 0)
                WVM_eh_tail->next = c;
            else
                WVM_eh_head = c;
            WvmEHClauseCount++;
            WVM_eh_tail = c;
            {
                TCF* n = TCFstack;
                TCFstack = n->next;
                n->next = TCFfree;
                TCFfree = n;
            }
            break;
        }
        case 0x2d5: TF(t->u.instr.dst, 0x40, unsigned) |= 4; break;
        case 0x2d7: TF(t->u.instr.dst, 0x40, unsigned) &= ~4u; break;
        case 0x2da: {                           // goto out of a scope: branch to its scope label
            TUPLE* bb = TupFindNextBB(t, 0x12);
            SSR_LABEL* sl;
            TUPLE* br;
            TUPLE* tgt;
            if (bb->u.h.opcode != 0x2c5) {
                TUPLE* p;
                TUPLE* from = ((SSR_LABEL*)bb->u.instr.src->u.sym.u.ssr)->tuple;
                for (p = from->u.h.next; p != 0; p = p->u.h.next) {
                    unsigned o = p->u.h.opcode;
                    if (o == 0x2d0 || o == 0x2d4 || o == 0x2e1 || o == 0x2eb)
                        break;
                }
                if (bb->u.ins.line != 0) {
                    LineOffset = bb->u.ins.line;
                    LineNumber = f->baseLine + LineOffset;
                }
                sl = SehGetScopeGotoLabel(from, bb, TF(t, 0x30, int), 0)->u.ins.x24.label;
                tgt = sl->tuple;
                br = TupAlloc(TK_BRANCH);
                br->u.h.iflags |= 1;
                br->u.h.opcode = 0x408;
                if (KIND(tgt) == TK_LABEL) {
                    TupAddToBranchList(tgt, br);
                    tgt = TupAlloc(TK_CODEADDR);
                    tgt->u.h.opcode = OPINTERNAL;
                    tgt->u.sym.u.ssr = (SSR*)tgt->u.ins.x24.label;
                }
                if (TKBIT(tgt) & TK_LEAF_MASK) {
                    if (tgt->u.leaf.lflags & 0x10)
                        tgt = TupCopy(tgt);
                    tgt->u.leaf.lflags |= 0x10;
                }
                br->u.h.iflags |= 8;
                br->u.instr.src = tgt;
                TupAppendSrcInstrMemRefRegs(br);
                br->u.h.next = bb->u.h.next;
                bb->u.h.next = br;
                br->u.ins.prev = bb;
                br->u.h.next->u.ins.prev = br;
                br->u.ins.line = (u16)LineOffset;
            }
            break;
        }
        case 0x2df: {                           // __try (C++)
            TCFREC* r = (TCFREC*)TF(t->u.instr.dst, 0xc, void*);
            TUPLE* pl = TupFindPrevLabelOrInstr(t);
            TUPLE* lab;
            if (pl != 0 && KIND(pl) == TK_LABEL && pl->u.ins.x24.label->refCount > 0)
                TupMakeInstr(0x41a, 0x8000, TupInsertBefore, pl);
            lab = TupFindOrMakeAnAdjacentLabel(t);
            TF(r, 0x34, TUPLE*) = lab;
            TF(lab->u.ins.x24.label, 0x43, unsigned) |= 1;
            TCFpushTry(r);
            break;
        }
        case 0x2e0:
            TCFpushCatch((TCFREC*)t->u.instr.dst);
            break;
        case 0x2e1:
            {
                TCF* n = TCFstack;
                TCFstack = n->next;
                n->next = TCFfree;
                TCFfree = n;
            }
            break;
        case 0x2e8:
            TCFpushFinally((TCFREC*)TF(t->u.instr.dst, 8, void*));
            break;
        case 0x2ec:
        case 0x2ed:
            {
                TCF* n = TCFstack;
                TCFstack = n->next;
                n->next = TCFfree;
                TCFfree = n;
            }
            break;
        case 0x37b:
            if (TCFstack == 0)
                retstubs = (TCF*)t;
            else
                prevcf = (TCF*)t;
            break;
        }
    }
    if (retstubs != 0)
        WvmEhCreateRetStubs(retstubs, f, prevcf);
    for (t = FIRSTBB(f)->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (t->u.h.opcode >= 0x409 || (KIND(t) == TK_BRANCH && t->u.br.f38 != 0 && t->u.h.opcode != 0x408))
            WvmFinLoEhBranches(t);
        else if (t->u.h.opcode == 0x2ca) {
            TupFreeList(t->u.instr.dst);
            TupRemove(t);
        } else {
            switch (t->u.h.opcode) {
            case 0x2df: case 0x2e0: case 0x2e8: case 0x2ed:
                t->u.h.opcode = 0x274;
                // fall through
            case 0x2c4: case 0x2c5: case 0x2cf: case 0x2d0: case 0x2d1: case 0x2d2: case 0x2d3:
            case 0x2d4: case 0x2d5: case 0x2d7: case 0x2da: case 0x2db: case 0x2e1: case 0x2e3:
            case 0x2e9: case 0x2eb: case 0x2ee:
                TupRemove(t);
                break;
            case 0x2c0:
                WvmFinLoEhBranches(t);
                break;
            }
        }
    }
    for (t = FIRSTBB(f)->first; t != 0; t = t->u.h.next)
        if (KIND(t) == TK_LABEL)
            *(u8*)&t->u.ins.seqno = 0;
    // delete the trailing scaffolding of the finally clauses and give empty functions a ret
    for (t = FIRSTBB(f)->first; t != 0; t = t->u.h.next) {
        if (t->u.h.opcode == 0x2ec) {
            TUPLE* m = t->u.h.next;
            while (m->u.h.opcode != 0x407)
                m = m->u.h.next;
            for (t = m->u.h.next; t != 0; t = t->u.h.next)
                if ((t->u.h.iflags & 1) || KIND(t) == TK_LABEL)
                    break;
            TupRemove(t);
        }
    }
}

// 10c7e830: a branch out of an EH region: leave (0x2c0 -> br) or invert the condition and branch around a leave
#define IS_CBRANCH(b) ((b)->u.br.ccsetters || OPC(b) == 0x2c6 \
    || (OPC(b) > 0x315 && OPC(b) < 0x477 && OPC(b) != 0x381 && OPC(b) != 0x399 && OPC(b) != 0x408 && OPC(b) != 0x409))
void __fastcall WvmFinLoEhBranches(TUPLE* br)
{
    unsigned op = br->u.h.opcode;
    TUPLE *tgt, *p, *nb, *lab;

    if (op == 0x2c0) {
        br->u.h.opcode = 0x381;
        return;
    }
    tgt = ((SSR_LABEL*)SRC(br)->u.sym.u.ssr)->tuple;                    // the label the branch goes to
    for (p = tgt->u.h.next; p != 0; p = p->u.h.next)
        if (p->u.h.iflags & 1) {
            if (br->u.ins.x24.bb == p->u.ins.x24.bb)
                return;
            break;
        }
    if (KIND(br) == TK_BRANCH && !IS_CBRANCH(br)) {
        br->u.h.opcode = 0x408;                                         // br -> leave
        return;
    }
    if (op == 0x3c9) {
        // a switch case: put the leave after the run of cases, behind a branch around it
        for (p = br->u.h.next; p != 0 && p->u.h.opcode == 0x3c9; p = p->u.h.next)
            ;
        if (KIND(p) != TK_BRANCH || IS_CBRANCH(p)) {
            if (p->u.ins.line != 0) {
                LineOffset = p->u.ins.line;
                LineNumber = Function->baseLine + LineOffset;
            }
            lab = TupFindOrMakeAnAdjacentLabel(p->u.ins.prev);
            p = TupMakeBranch(0x2c0, 0, lab, 0, 0, TupInsertBefore, lab);
        }
        if (br->u.ins.line != 0) {
            LineOffset = br->u.ins.line;
            LineNumber = Function->baseLine + LineOffset;
        }
        lab = TupMakeLabel(newlabel());
        TupInsertAfter(p, lab);
        TupMakeBranch(0x408, 0, ((SSR_LABEL*)SRC(br)->u.sym.u.ssr)->tuple, 0, 0, TupInsertAfter, lab);
        TupReplaceBranchTarget(br, lab, 1);
        return;
    }
    // a conditional branch: invert it around a new leave
    if (PogoFlag != 0)
        PogoTupInvertCBranch(br);
    TupInvertCBranchCondCode(br);
    if (br->u.ins.line != 0) {
        LineOffset = br->u.ins.line;
        LineNumber = Function->baseLine + LineOffset;
    }
    nb = TupMakeBranch(0x408, 0, tgt, 0, 0, TupInsertAfter, br);
    lab = TupFindOrMakeAnAdjacentLabel(nb);
    TupReplaceBranchTarget(br, lab, 1);
}

// 10c7eb80: append an instruction to the WVM stream
TUPLE* __fastcall WvmMakeInstr(unsigned long opcode, unsigned short ty)
{
    return TupMakeInstr(opcode, ty, TupInsertBefore, WvmStreamTail);
}

// 10c7eba0: append a one-source instruction
TUPLE* __fastcall WvmMakeUnary(unsigned long opcode, unsigned short ty, TUPLE* src)
{
    /* original call order: src, type, opcode, insert-before callback, stream tail */
    return TupMakeUnaryNoDst(opcode, ty, src, TupInsertBefore, WvmStreamTail);
}

// 10c7ebc0: append a branch; the extra argument is stored at br+0x38
TUPLE* __fastcall WvmMakeBranch(unsigned long opcode, unsigned short ty, unsigned char cc, TUPLE* target)
{
    TUPLE* br = TupMakeBranch(opcode, cc, target, 0, 0, TupInsertBefore, WvmStreamTail);

    *(unsigned short*)&br->u.br.f38 = ty;
    return br;
}

// 10c7ebf0: append a call, flagging the function as containing calls
__declspec(noinline) TUPLE* __fastcall WvmMakeCall(unsigned long opcode, unsigned short ty, TUPLE* target, unsigned char flags, CALLDESCR* d)
{
    TUPLE* c;

    Function->flags |= 0x800;
    c = TupMakeCall(opcode, ty, 0, target, flags, TupInsertBefore, WvmStreamTail);
    c->u.call.descr = d;
    return c;
}

// 10c7ec30: append a return-like instruction before the stream tail
__declspec(noinline) void __fastcall WvmMakeReturn(unsigned long opcode, unsigned short ty)
{
    TUPLE* tail = WvmStreamTail;
    TUPLE* r = TupAlloc(TK_RETURN);

    r->u.h.iflags |= 1;
    r->u.h.type = ty;
    r->u.h.opcode = opcode;
    TupAppendSrcInstrMemRefRegs(r);
    if (TupInsertBefore) {
        r->u.ins.prev = tail->u.ins.prev;
        tail->u.ins.prev = r;
        r->u.h.next = tail;
        *(TUPLE**)r->u.ins.prev = r;
    }
    r->u.ins.line = (u16)LineOffset;
}

// 10c7eca0: append the stack-adjust marker (opcode 0x41b) before the stream tail
__declspec(noinline) void __fastcall WvmMakeStackAdjust(int unused)
{
    TUPLE* tail = WvmStreamTail;
    TUPLE* m = TupAllocInstrZeroed();

    m->u.h.iflags |= 1;
    m->u.h.kind = TK_INSTR;
    m->u.h.opcode = 0x41b;
    m->u.h.type = 0x8000;
    m->u.instr.dst = 0;
    m->u.instr.src = 0;
    TupAppendSrcInstrMemRefRegs(m);
    m->u.ins.prev = tail->u.ins.prev;
    tail->u.ins.prev = m;
    m->u.h.next = tail;
    *(TUPLE**)m->u.ins.prev = m;
    m->u.ins.line = (u16)LineOffset;
}

// 10c7ed60: a copy of a signature with the leading byref/pinned marker (0x10 or 0xf) inserted after any custom mods
CORSIG* __fastcall WvmGetAddrOfSig(CORSIG* sig, int pinned)
{
    CORSIG* r = (CORSIG*)getmem(0, sig->len + 5);
    unsigned char* skip;
    int n;

    r->len = sig->len + 1;
    skip = WvmCorsigSkipCMod(sig);
    n = (int)(skip - (unsigned char*)sig) - 4;
    r->data[n] = (pinned != 0) + 0xf;
    if (n > 0)
        memcpy(r->data, sig->data, n);
    memcpy(r->data + n + 1, skip, sig->len - n);
    return r;
}

// 10c7edd0: the signature of a symbol's type unless it is a plain primitive/valuetype return
CORSIG* __fastcall WvmGetNontrivialRetTypeFromSig(SSR* s)
{
    CORSIG* sig = ModGetCorSig(s, 0);

    if ((SSR_FIELD(s, 0x37, unsigned) & 0x1f) != 6 && sig != 0) {
        unsigned char* p = WvmCorsigSkipCMod(sig);
        switch (*p) {
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12:
        case 13: case 0x18: case 0x19:
            return 0;
        }
    }
    return sig;
}

// 10c7ee40: the return type element(s) of a function-pointer signature, as a new signature
#pragma inline_depth(0)
CORSIG* __fastcall WvmGetRetTypeFromFnptrSig(CORSIG* sig)
{
    unsigned char* limit = (unsigned char*)sig + sig->len + 4;
    unsigned char* p = WvmCorsigSkipCMod(sig);

    while (*p == 0x1b) {                        // ELEMENT_TYPE_FNPTR
        unsigned char* q = WvmCorsigGetNextElement(p);
        unsigned char* start;
        CORSIG* r;
        int n;

        {
            unsigned char c = q[1];
            int n;
            q += 1;
            if (!(c & 0x80))
                n = 1;
            else {
                n = ((c & 0xc0) != 0x80) ? 1 : 0;
                n = n + n + 2;
            }
            q += n;
        }
        start = q;
        for (;;) {
            int ret = 1;
            if (q >= limit)
                break;
            switch (*q) {
            case 0xf: case 0x10: case 0x1f: case 0x20:
                ret = 0;
                break;
            case 0x1b:
                n = (int)(limit - q);
                r = (CORSIG*)getmem(0, n + 5);
                r->len = n;
                memcpy(r->data, q, n);
                limit = r->data + r->len;
                p = WvmCorsigSkipCMod(r);
                goto again;
            default:
                break;
            }
            q = WvmCorsigGetNextElement(q);
            if (ret)
                break;
        }
        n = (int)(q - start);
        r = (CORSIG*)getmem(0, n + 5);
        r->len = n;
        memcpy(r->data, start, n);
        return r;
again:
        ;
    }
    return 0;
}
#pragma inline_depth()

// 10c7ef50: the signature of a call's return type
CORSIG* __fastcall WvmGetTypeSigCallSrc(TUPLE* call)
{
    TUPLE* tgt = SRC(call);
    SSR* s;
    CORSIG* sig;
    int isCode = (KIND(tgt) == TK_CODEADDR);

    if (!isCode) {
        sig = WvmGetTypeSigOperand(tgt);
        if (sig != 0 && *WvmCorsigSkipCMod(sig) == 0x1b)
            return WvmGetRetTypeFromFnptrSig(sig);
        return sig;
    }
    {
        unsigned char k2 = *(volatile unsigned char*)((char*)tgt + 8);
        if (k2 == TK_CODEADDR) {
            s = tgt->u.sym.u.ssr;
        } else if ((1u << k2) & 0x1e) {
            SYM* b = LSYM(tgt)->base;
            s = b->ssr;
            if (s == 0 || (s->attr & 0x400) == 0)
                return 0;
        } else {
            return 0;
        }
    }
    if (s != 0 && (SSR_FIELD(s, 0x20, unsigned) & 0x2000000) &&
        ((SSR_FIELD(s, 0x37, unsigned) & 0x1f) != 7 || (TF(call, 0x3f, unsigned char) & 8)))
        return WvmGetNontrivialRetTypeFromSig(s);
    return 0;
}

// 10c7f000: the signature of a symbol operand's type
CORSIG* __fastcall WvmGetTypeSigSymSrc(TUPLE* leaf)
{
    SSR* b = *(SSR**)leaf->u.sym.u.ssr;

    if (b != 0 && (SSR_FIELD(b, 0x20, unsigned) & 0x2000000))
        return ModGetCorSig(b, 0);
    return 0;
}

// 10c7f020: the signature produced by a managed-intrinsic tuple
CORSIG* __fastcall WvmGetTypeSigIntrinsic(TUPLE* t, int viaPtr)
{
    int n = t->u.intrin.intrin;
    TUPLE* v;

    if (n < 0x21e) {
        if (n == 0x21d) {
            CORSIG* r = (CORSIG*)getmem(0, 9);
            unsigned tok = IMetaClassToken((CILMETASCOPE*)((char*)Module + 0x2dc), L"System.ValueType");
            unsigned long c;
            r->data[0] = 0x12;                  // ELEMENT_TYPE_CLASS
            c = CorSigCompressToken(tok, r->data + 1);
            if ((int)c < 0) {
                *(unsigned*)(r->data + 1) = (unsigned)tok & 0xffffff;
                r->len = 5;
                return r;
            }
            r->len = (c & 0xff) + 1;
            return r;
        }
        switch (n) {
        case 0x17a: {
            CORSIG* r = (CORSIG*)getmem(0, 5);
            r->data[0] = 0xe;                   // ELEMENT_TYPE_STRING
            r->len = 1;
            return r;
        }
        case 0x17b: case 0x21b:
            return WvmGetCorsigFromSymbol(LSYM(SRC(LSYM(SRC(t)->u.h.next)->def)), 0);
        case 0x17c: {
            TUPLE* d = LSYM(SRC(t))->def;
            void* ssr = *(void**)TF(SRC(d), 0x18, void*);
            return IMetaGetTypeSigFromToken(TF(ssr, 8, void*), TF(ssr, 0x47, unsigned), 1, 0x1d);
        }
        default:
            return 0;
        }
    }
    switch (n) {
    case 0x6ec: case 0x6ed:
        v = SRC(LSYM(SRC(t)->u.h.next)->def);
        if (KIND(v) == TK_DATAADDR || KIND(v) == TK_SYM)
            break;
        return 0;
    case 0x6ee:
        v = SRC(LSYM(SRC(t)->u.h.next->u.h.next)->def);
        if (KIND(v) == TK_SYM)
            break;
        return 0;
    case 0x6ef:
        return WvmGetCorsigFromSymbol(LSYM(SRC(LSYM(SRC(t)->u.h.next)->def)), 0);
    default:
        return 0;
    }
    return WvmGetCorsigFromSymbol(LSYM(v), viaPtr);
}

// 10c7f230: signature of a symbol's type; byref-wrapped when `addr` is set
CORSIG* __fastcall WvmGetCorsigFromSymbol(SYM* s, unsigned char addr)
{
    SSR* b = *(SSR**)s;
    CORSIG* r = 0;

    if (b != 0) {
        unsigned fl = SSR_FIELD(b, 0x20, unsigned);
        if (fl & 0x2000000) {
            r = ModGetCorSig(b, 0);
            if (addr) {
                if (!(((unsigned char*)s)[6] & 0x40) && !(SSR_FIELD(b, 0x20, unsigned) & 0x1000000))
                    return WvmGetAddrOfSig(r, 0);
                return WvmGetAddrOfSig(r, 1);
            }
        } else {
            if (SSR_FIELD(b, 0x30, unsigned char) == 1 && (fl & 0x200000)) {
                int k = 0;
                if ((((unsigned char*)s)[6] & 0x40) || (k = 0xf, fl & 0x1000000))
                    k = 0x10;
                r = IMetaGetTypeSigFromToken(SSR_FIELD(b, 8, void*), SSR_FIELD(b, 0x47, unsigned), addr, k);
            }
        }
    }
    return r;
}

// 10c7f2c0: the signature for a leaf operand (defaults to the CEE type of its tuple type)
CORSIG* __fastcall WvmGetCorsigFromLeafTuple(TUPLE* leaf)
{
    int isaddr = 0;
    CORSIG* r;

    if ((TKBIT(leaf) & TK_SYMREF_MASK) && LSYM(leaf)->def != 0)
        leaf = SRC(LSYM(leaf)->def);
    if ((TKBIT(leaf) & 0x380) == 0) {
        isaddr = KIND(leaf) == TK_DATAADDR;
        r = WvmGetCorsigFromSymbol(LSYM(leaf), isaddr);
        if (r != 0)
            return r;
    }
    r = (CORSIG*)getmem(0, 7);
    r->len = 1;
    WvmWriteCEEType(r->data, 0, TYP(leaf));
    if (!isaddr)
        return r;
    return WvmGetAddrOfSig(r, 0);
}

// 10c7f350: the managed signature of an operand, when known
CORSIG* __fastcall WvmGetTypeSigOperand(TUPLE* t)
{
    unsigned char k = KIND(t);
    TUPLE* d;

    if (TKBIT(t) & TK_SYMREF_MASK) {
        d = LSYM(t)->def;
        if (d != 0) {
            unsigned op = d->u.h.opcode;
            if (op == OPCALL)
                return WvmGetTypeSigCallSrc(d);
            if (op == OPINTRINSIC)
                return WvmGetTypeSigIntrinsic(d, 1);
            if (op == 0x2a5 || op == 0x2a6 || op == OPASSIGN || op == OPMBASSIGN)
                return WvmGetTypeSigSrc(d);
            return 0;
        }
    }
    if (k == TK_INDIR) {
        TUPLE* ix = t->u.mem.index;
        if (ix != 0) {
            if (!((TKBIT(ix) & TK_SYMREF_MASK) && LSYM(ix)->def != 0))
                goto notintrin;
        }
        {
            TUPLE* b = t->u.mem.base;
            if (b != 0 && (TKBIT(b) & TK_SYMREF_MASK) && LSYM(b)->def != 0) {
                TUPLE* ib = LSYM(b)->def;
                if (ib->u.h.opcode == OPINTRINSIC && (ib->u.intrin.intrin == 0x6ee || ib->u.intrin.intrin == 0x6ec))
                    return WvmGetTypeSigIntrinsic(ib, 0);
            }
            return 0;
        }
    }
notintrin:
    if (k == TK_SYM) {
        if (LSYM(t)->base != 0 && (SSR_FIELD(LSYM(t)->base, 0x20, unsigned) & 0x2000000))
            return ModGetCorSig(LSYM(t)->base, 0);
        return 0;
    }
    if (k == TK_INDIR && (t->u.h.iflags & 0x80)) {
        CORSIG* s = WvmGetTypeSigSymSrc(t);
        unsigned char* p;
        int n;
        CORSIG* r;
        if (s == 0)
            return 0;
        p = WvmCorsigSkipCMod(s);
        n = (int)((unsigned char*)s + s->len + 3 - p);
        r = (CORSIG*)getmem(0, n + 4);
        memcpy(r->data, p + 1, n);
        r->len = n;
        return r;
    }
    if (k == TK_CODEADDR)
        return (CORSIG*)IMetaGetTypeSigFromToken((struct tagMOD*)Module, SSR_FIELD(SSR_FIELD(LSYM(t), 0x4c, char*), 0x10, unsigned), 1, 0x1b);
    if (k == TK_DATAADDR) {
        SSR* b = *(SSR**)t->u.sym.u.ssr;
        if (b != 0 && (SSR_FIELD(b, 0x37, unsigned) & 0x40000)) {
            CORSIG* cs = ModGetCorSig(b, 1);
            if (cs->len == 1 || (SSR*)t->u.sym.u.ssr != ((SSR**)t->u.sym.u.ssr)[2]) {
                if (cs->len != 1)
                    return 0;
            }
        }
        if (WvmGetTypeSigSymSrc(t) != 0) {
            unsigned fl = SSR_FIELD(*(SSR**)t->u.sym.u.ssr, 0x20, unsigned) & 0x1000000;
            return WvmGetAddrOfSig((CORSIG*)*(SSR**)t->u.sym.u.ssr, fl);
        }
    }
    if (k == TK_ICONST && (t->u.h.iflags & 0x80) && t->u.icon.value == 0)
        return 0;
    return 0;
}

// 10c7f590: the managed signature of an instruction's result
CORSIG* __fastcall WvmGetTypeSigSrc(TUPLE* t)
{
    unsigned op = t->u.h.opcode;
    CORSIG* r = 0;

    if (op == OPASSIGN || op == OPMBASSIGN || op == 0x28a || op == 0x29d) {
        r = WvmGetTypeSigOperand(SRC(t));
        goto done;
    }
    if (op == 0x2a5 || op == 0x2a6) {
        CORSIG* a = WvmGetTypeSigOperand(SRC(t));
        CORSIG* b = WvmGetTypeSigOperand(SRC(t)->u.h.next);
        if (a == 0) {
            r = b;
            goto done;
        }
        if (b == 0)
            r = a;
        goto done;
    }
    if (op == OPCALL) {
        r = WvmGetTypeSigCallSrc(t);
        goto done;
    }
    if (op == OPINTRINSIC)
        r = WvmGetTypeSigIntrinsic(t, 1);
done:
    return r;
}

// 10c7f620: warn (when requested) about a verifiability problem
__declspec(noinline) static void __fastcall WvmEmitVerifiableByrefError(const u16* msg, int emit)
{
    if (emit)
        warning(1, 0x321, msg);
}

// message 0xef/0xee/0xf1/0xf0 lookup helper (the original inlines preload_msgs + a __MSGTAB scan)
static const u16* WvmVerifMsg(int id)
{
    return GetMsgW(id);
}

// 10c7f640: is the instruction chain starting at t a verifiable "generating" sequence? 1 yes, 2 no (warned)
static __forceinline const u16* WvmVerifMsgInl(int id)
{
    MSGENT* m;
    preload_msgs();
    for (m = MSGTAB; m->id != 0; m++)
        if ((unsigned)m->id == id)
            break;
    return m->str ? m->str : (const u16*)L"";
}
int __fastcall WvmCheckGeneratingInstruction(TUPLE* t, volatile int warn)
{
    volatile int r = 1;
    volatile int again = 1;   // both in stack slots, as in the original (r ebp / again [esp+0x14])
    const u16* msg;

    if (t == 0 || !(t->u.h.iflags & 1)) {
        msg = WvmVerifMsgInl(0xef);
        if (warn)
            warning(1, 0x321, msg);
        return 2;
    }
    while (again) {
        again = 0;
        switch (t->u.h.opcode) {
        case 0x322:
            r = WvmProcessFindDef(t, warn);
            break;
        case 0x32f:
            msg = WvmVerifMsg(0xf2);
            goto bad;
        case 0x375: case 0x376: case 0x377: case 0x3dc: case 0x3f0: case 0x3fb: case 0x3fc:
            r = 1;
            break;
        case 0x3ca:
            again = 1;
            t = t->u.ins.prev;
            while (t != 0 && !(t->u.h.iflags & 1)) {
                if (KIND(t) == TK_BLOCK) {
                    t = 0;
                    break;
                }
                t = t->u.ins.prev;
            }
            if (t == 0) {
                msg = WvmVerifMsg(0xef);
                if (warn)
                    warning(1, 0x321, msg);
                return 2;
            }
            break;
        case 0x3ef: {
            SSR* fs = *(SSR**)LSYM(SRC(t));
            unsigned tok = IMetaGetFieldTypeDefToken((CILMETASCOPE*)((char*)fs->module + 0x2dc), SSR_FIELD(fs, 0x47, unsigned));
            if (!ooTypeIsValueType(SSR_FIELD(fs->module, 0x310, OOHASH*), tok)) {
                r = 1;
            } else {
                r = WvmCheckGeneratingInstruction(t->u.ins.prev, 0);
                if (r == 2)
                    WvmEmitVerifiableByrefError(GetMsgW(0xf7), warn);
            }
            break;
        }
        case 0x3f1: case 0x3f7:
            msg = WvmVerifMsg(0xf3);
            goto bad;
        default:
            msg = WvmVerifMsgInl(0xef);
        bad:
            if (warn)
                warning(1, 0x321, msg);
            r = 2;
            break;
        }
    }
    return r;
}

// 10c7f940: for an `ldloc x` generating a byref, find the matching `stloc` and check what fed it
int __fastcall WvmProcessFindDef(TUPLE* ld, int warn)
{
    TUPLE* p;
    SYM* sy = LSYM(SRC(ld));
    int r = 2;
    int seen = 0;

    if (((unsigned char*)sy)[5] & 2) {
        if (warn)
            warning(1, 0x321, WvmVerifMsgInl(0xee));
    }
    for (p = ld->u.ins.prev; p != 0; p = p->u.ins.prev) {
        if (KIND(p) == TK_BLOCK)
            break;
        if (p->u.h.opcode == 0x322) {
            if (LSYM(SRC(p)) == sy)
                seen = 1;
        } else if (p->u.h.opcode == 0x328 && LSYM(SRC(p)) == sy) {
            TUPLE* feeder = p->u.ins.prev;
            if (feeder->u.h.opcode == 0x322) {
                sy = LSYM(SRC(feeder));
                seen = 1;
                if (((unsigned char*)sy)[5] & 2) {
                    if (warn)
                        warning(1, 0x321, GetMsgW(0xee));
                    r = 2;
                }
                continue;
            }
            r = WvmCheckGeneratingInstruction(feeder, warn);
            if (KIND(p) == TK_BLOCK)
                break;
            if (r != 1)
                return r;
            {
                TUPLE* q;
                TUPLE* nq;
                for (q = p; q != ld->u.h.next; q = nq) {
                    nq = q->u.h.next;
                    if (q->u.h.opcode == 0x302) {
                        *(TUPLE**)q->u.ins.prev = nq;
                        q->u.h.next->u.ins.prev = q->u.ins.prev;
                        TupFree(q);
                    }
                }
            }
            if (p->u.ins.line != 0) {
                LineOffset = p->u.ins.line;
                LineNumber = Function->baseLine + LineOffset;
            }
            if (seen) {
                TupMakeInstr(0x3ca, 0x8000, TupInsertBefore, p);
            } else {
                *(TUPLE**)p->u.ins.prev = p->u.h.next;
                p->u.h.next->u.ins.prev = p->u.ins.prev;
                TupFree(p);
            }
            *(TUPLE**)ld->u.ins.prev = ld->u.h.next;
            ld->u.h.next->u.ins.prev = ld->u.ins.prev;
            TupFree(ld);
            return 1;
        }
    }
    if (warn)
        warning(1, 0x321, WvmVerifMsgInl(0xf1));
    return r;
}

// 10c7fb70: find the byref-returning tail positions, flowing the SEH/EH nesting stack through the blocks
void __fastcall WvmStackAllocByRefReturnValues(FUNC* f)
{
    BLOCK* b;
    TCF* stk = 0;
    TCF* fre = 0;

    FgBuildFlowGraphMinimal(f);
    /* First pass: mark every block reachable from the first block through ordinary
       successors or through the target of an SEH scope-goto in the block terminator. */
    {
        struct WLNODE { BLOCK* blk; struct WLNODE* next; } *wl = 0;
        BLOCK* cur = FIRSTBB(f);
        BLOCK* found = 0;
        void* ed;

        cur->n.flags |= 1;
        for (;;) {
            TUPLE* ti = cur->end->u.ins.prev;
            switch (ti->u.h.opcode) {
            default: {
                GREDGE* e;
                for (e = cur->n.succs; e != 0; e = e->next_succ) {
                    BLOCK* dst = (BLOCK*)e->dst;
                    if ((dst->n.flags & 1) == 0) {
                        dst->n.flags |= 1;
                        if (found == 0)
                            found = dst;
                        else {
                            struct WLNODE* n = (struct WLNODE*)getmem(7, 7);
                            n->blk = dst; n->next = wl; wl = n;
                        }
                    }
                }
                break;
            }
            case 0x2ca: {
                TUPLE* q = TF(ti, 0x30, TUPLE*);
                BLOCK* dst;
                if (q == 0)
                    break;
                q = q->u.ins.prev;
                while (q != 0 && KIND(q) != TK_BLOCK)
                    q = q->u.ins.prev;
                dst = (BLOCK*)q->u.ins.x20.bb;
                if ((dst->n.flags & 1) == 0) {
                    dst->n.flags |= 1;
                    found = dst;
                }
                break;
            }
            case 0x2c4: case 0x2c5: case 0x2c6: case 0x2c7: case 0x2c8: case 0x2c9: {
                TUPLE* lab = TF(LSYM(SRC(ti)), 0x33, TUPLE*);
                TUPLE* sc = ti->u.ins.prev;
                TUPLE* q;
                BLOCK* dst;
                int level = 0;
                while (sc != 0 && OPC(sc) != 0x2da)
                    sc = sc->u.ins.prev;
                if (sc != 0)
                    level = TF(sc, 0x30, int);
                q = SehGetScopeGotoLabel(lab, 0, level, 0);
                q = q->u.ins.prev;
                while (q != 0 && KIND(q) != TK_BLOCK)
                    q = q->u.ins.prev;
                dst = (BLOCK*)q->u.ins.x20.bb;
                if ((dst->n.flags & 1) == 0) {
                    dst->n.flags |= 1;
                    found = dst;
                }
                break;
            }
            }
            if (found == 0) {
                if (wl == 0)
                    break;
                cur = wl->blk; wl = wl->next;
            } else {
                cur = found; found = 0;
            }
        }
    }
    TCFfree = 0;
    TCFstack = 0;
    for (b = FIRSTBB(f); b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        TUPLE* e = b->end;
        int hadret = 0;

        if ((f->flags & 0x100000) || (f->entry->flags & 0x1000)) {
            for (t = b->first; t != e; t = t->u.h.next) {
                if (KIND(t) != TK_EHINSTR)
                    continue;
                switch (t->u.h.opcode) {
                case 0x2cf: {
                    TCF* n = TCFfree;
                    if (n != 0) TCFfree = n->next; else n = getmem(7, 12);
                    n->next = TCFstack; TCFstack = n; n->kind = 3; n->rec = t->u.instr.dst;
                    break;
                }
                case 0x2d2: case 0x2d4: case 0x2e1: case 0x2e9: case 0x2eb: {
                    TCF* n = TCFstack;
                    TCFstack = n->next; n->next = TCFfree; TCFfree = n;
                    break;
                }
                case 0x2df: {
                    TCF* n = TCFfree;
                    if (n != 0) TCFfree = n->next; else n = getmem(7, 12);
                    n->next = TCFstack; TCFstack = n; n->kind = 0; n->rec = TF(t->u.instr.dst, 0xc, void*);
                    break;
                }
                case 0x2e0: {
                    TCF* n = TCFfree;
                    if (n != 0) TCFfree = n->next; else n = getmem(7, 12);
                    n->next = TCFstack; TCFstack = n; n->kind = 1; n->rec = t->u.instr.dst;
                    break;
                }
                case 0x2e8: case 0x2ed: {
                    TCF* n = TCFfree;
                    if (n != 0) TCFfree = n->next; else n = getmem(7, 12);
                    n->next = TCFstack; TCFstack = n; n->kind = 2; n->rec = TF(t->u.instr.dst, 8, void*);
                    break;
                }
                }
            }
        }
        if (TF(b, 0x18, unsigned) & 1) {
            TUPLE* last = 0;
            int st = 0;
            for (t = e->u.ins.prev; t != b->first; t = t->u.ins.prev) {
                if (t->u.h.iflags & 1) {
                    if (st != 0)
                        break;
                    if (t->u.h.opcode == 0x37b) {
                        if (t->u.ins.line != 0) {
                            LineOffset = t->u.ins.line;
                            LineNumber = f->baseLine + LineOffset;
                        }
                        if (TCFstack == 0) {
                            if (t->u.ins.prev != 0 && (t->u.ins.prev->u.h.iflags & 1)) {
                                st = WvmCheckGeneratingInstruction(t->u.ins.prev, 1);
                                if (st > 0)
                                    break;
                            }
                        } else {
                            warning(1, 0x321, WvmVerifMsg(0xf0));
                        }
                    }
                    break;
                }
            }
            (void)last;
            hadret = 1;
        }
        (void)hadret; (void)stk; (void)fre;
    }
}

// 10c7ff80: clear the "typed" mark (sym +6 bit 1) on every stream temp without a definition
void __fastcall WvmClearVisitedSym(FUNC* f)
{
    TUPLE* t;
    TUPLE* l;

    for (t = *(TUPLE**)FIRSTBB(f)->first->u.h.next ? FIRSTBB(f)->first : FIRSTBB(f)->first; t != 0; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                if (KIND(l) == TK_SYM && LSYM(l)->def == 0)
                    ((unsigned char*)LSYM(l))[6] &= ~2;
            }
        }
    }
}

// 10c7ffc0: record managed signatures on the compiler temps from the instructions that define them
void __declspec(noinline) __fastcall WvmClearVisitedSym(FUNC* f);

void __fastcall WvmTypeTmps(FUNC* f)
{
    TUPLE* t;
    TUPLE* l;

    WvmClearVisitedSym(f);
    for (t = FIRSTBB(f)->first; t != 0; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        for (l = DST(t); l != 0; l = l->u.h.next) {
            SYM* sy;
            SSR* b;
            if (KIND(l) != TK_SYM)
                continue;
            sy = LSYM(l);
            if (sy->def != 0)
                continue;
            b = sy->base;
            if (!(sy->kind == 3 || (b != 0 && SSR_FIELD(b, 0x31, unsigned char) == '&')))
                continue;
            if (b != 0 && (SSR_FIELD(b, 0x20, unsigned) & 0x2000000) && !(((unsigned char*)sy)[6] & 2))
                continue;
            if ((((unsigned char*)sy)[6] & 2) && b != 0 && !((SSR_FIELD(b, 0x20, unsigned) & 0x2000000) && SSR_FIELD(b, 0x4f, int) == 0))
                continue;
            ((unsigned char*)sy)[6] |= 2;
            {
                CORSIG* sig = WvmGetTypeSigSrc(t);
                if (sig == 0) {
                    TUPLE* s0 = t->u.instr.src;
                    if (t->u.h.opcode == OPASSIGN && KIND(s0) == TK_ICONST && s0->u.icon.value == 0)
                        ((unsigned char*)sy)[6] &= ~2;
                } else {
                    if (b == 0) {
                        SymPromoteTmpvar(sy, 0);
                        b = sy->base;
                    }
                    SSR_FIELD(b, 0x20, unsigned) |= 0x2000000;
                    SSR_FIELD(b, 0x4f, CORSIG*) = sig;
                }
            }
        }
    }
    WvmClearVisitedSym(f);
}

// 10c80100: skip ELEMENT_TYPE_CMOD_REQD/OPT (0x1f/0x20) prefixes of a signature, returning the element start
unsigned char* __fastcall WvmCorsigSkipCMod(CORSIG* sig)
{
    unsigned char left = (unsigned char)sig->len;
    unsigned char* p = sig->data;

    while (left > 0 && (*p == 0x1f || *p == 0x20)) {
        int n = (p[1] & 0x80) == 0 ? 1 : (((p[1] & 0xc0) != 0x80) * 2 + 2);
        int m = n + 1;
        left -= (unsigned char)m;
        p += m;
    }
    return p;
}

// 10c80150: size in bytes of a compressed unsigned integer
__declspec(noinline) int __fastcall WvmCorsigCompressedDataSize(unsigned char* p)
{
    if (!(*p & 0x80))
        return 1;
    return ((*p & 0xc0) != 0x80) * 2 + 2;
}

// 10c80170: the element following the one at p (simple elements are one byte, the rest carry a compressed token)
unsigned char* __fastcall WvmCorsigGetNextElement(unsigned char* p)
{
    switch (*p) {
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07: case 0x08: case 0x09:
    case 0x0a: case 0x0b: case 0x0c: case 0x0d: case 0x0e: case 0x0f: case 0x10: case 0x14: case 0x16: case 0x18:
    case 0x19: case 0x1b: case 0x1c: case 0x45:
        return p + 1;
    case 0x11: case 0x12: case 0x13: case 0x1d: case 0x1e: case 0x1f: case 0x20:
        break;
    default: __assume(0);
    }
    if (!(p[1] & 0x80))
        return p + 2;
    return p + ((p[1] & 0xc0) != 0x80) * 2 + 3;
}
