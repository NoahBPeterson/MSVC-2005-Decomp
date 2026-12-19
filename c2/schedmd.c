// schedmd.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\schedmd.obj, source P2\schedmd.c): the x86 side of the
// instruction scheduler. Per-function set-up (issue rate, functional unit table), keeping the prologue and epilogue
// markers out of the way of the scheduler, the P6 functional-unit pick, the dag latency and stall adjustments, and the
// dependence breaking for the address-generation interlock (AGI): an `add/sub/inc/dec/lea/mov` that feeds an address can
// be folded into the address when it is cheaper.
// Functions in original address order, each with its VA.
#include "c2.h"

/* ---- il.h: tuple / dag shorthands ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TYP(t)      ((t)->u.h.type)
#define TCLASS(t)   (TYP(t) & 0xf000)               // 0x5000 = floating point
#define IS_INSTR(t) ((t)->u.h.iflags & 1)
#define REGOF(l)    ((l)->u.reg.reg)                // TK_REG leaf: the (physical) register SYM at +0x1c
#define SYMOF(l)    ((l)->u.reg.sym)                // TK_REG / TK_SYM leaf: SYM at +0x18
#define EA_SYM(l)   ((l)->u.mem.sym)                // TK_EA / TK_INDIR: +0x24
#define EA_DISP(l)  ((l)->u.mem.disp)               // +0x28
#define EA_BASE(l)  ((l)->u.mem.base)               // +0x2c
#define EA_INDEX(l) ((l)->u.mem.index)              // +0x30
#define EA_SCALE(l) ((l)->u.leaf.lflags & 0xf)      // log2 of the index scale
// DAG: DAGNODE.n is the GRNODE (next 0, prev 4, preds 8 via next_pred, succs 0xc via next_succ, post_next 0x10 = ready list link)
#define DN_NEXT(x)  ((DAGNODE*)(x)->n.next)
#define DN_PREV(x)  ((DAGNODE*)(x)->n.prev)
#define DN_PREDS(x) ((DAGEDGE*)(x)->n.preds)
#define DN_SUCCS(x) ((DAGEDGE*)(x)->n.succs)
#define DN_READY(x) ((DAGNODE*)(x)->n.post_next)
#define DN_PRIO(n)  (*(int*)((char*)(n) + 0x2c))    // static priority
#define DN_DYN(n)   (*(int*)((char*)(n) + 0x30))    // dynamic priority (SchmdComputeDynamicPriority)
#define DN_STAMP(n) (*(int*)((char*)(n) + 0x34))
#define DE_SRC(x)   ((DAGNODE*)(x)->e.src)
#define DE_DST(x)   ((DAGNODE*)(x)->e.dst)
#define DE_NSUCC(x) ((DAGEDGE*)(x)->e.next_succ)
#define DE_NPRED(x) ((DAGEDGE*)(x)->e.next_pred)
#define DE_TYPE(e)  ((e)->f16 & 0x1f)               // dependence flavour (1..12 in SchmdBreakDep), 0x20 = not countable
#define DNF_NOBREAK 0x20                            // DAGNODE.flags (+0x40) bit 5: never touch this node
#define RSYM(i)     (&RegSym[i])                    // RegSym[]: 2 = ebx-like 0x10d0a030, 5 = 0x10d0a150 (stack pointer), 6 = 0x10d0a1b0 (frame), 0x75 = flags

/* the prologue / epilogue markers the scheduler moved out of the way (module statics) */
static TUPLE* TupProlog;
static TUPLE* TupEpilog;
static int    proLogNum;
static TUPLE* proLogList[10];

// doubly linked tuple stream helpers (the original inlined them): NEXT at +0, PREV at +0x10
static void StreamUnlink(TUPLE* t)
{
    if (PREV(t) != 0) NEXT(PREV(t)) = NEXT(t);
    if (NEXT(t) != 0) PREV(NEXT(t)) = PREV(t);
    NEXT(t) = 0;
    PREV(t) = 0;
}
static void StreamLinkAfter(TUPLE* a, TUPLE* t)
{
    NEXT(t) = NEXT(a);
    NEXT(a) = t;
    PREV(t) = a;
    PREV(NEXT(t)) = t;
}
static void StreamLinkBefore(TUPLE* a, TUPLE* t)
{
    PREV(t) = PREV(a);
    PREV(a) = t;
    NEXT(t) = a;
    NEXT(PREV(t)) = t;
}
// the frame-pointer / pseudo-register handling is skipped for managed code and -Gy style functions
static int SkipProEpi(FUNC* f)
{
    if (UseOldHandlers == 0) {
        unsigned u;
        if (Module == 0) {
            u = ~((unsigned)MainMod.flags44c >> 0x11) & 1;
        } else {
            u = Wvm_flag;
            if ((Module->flags44c & 0x20000) == 0)
                return 0;
        }
        if (u == 0) {
            if ((*(u32*)((char*)f->entry + 0x20) & 0x1000) != 0)
                return 1;
            if ((f->flags & 0x140000) != 0)
                return 1;
        }
    }
    return 0;
}
static __forceinline int SkipProEpiInl(FUNC* f)
{
    if (UseOldHandlers == 0) {
        unsigned u;
        if (Module == 0) {
            u = ~((unsigned)MainMod.flags44c >> 0x11) & 1;
        } else {
            u = Wvm_flag;
            if ((Module->flags44c & 0x20000) == 0)
                return 0;
        }
        if (u == 0) {
            if ((*(u32*)((char*)f->entry + 0x20) & 0x1000) != 0)
                return 1;
            if ((f->flags & 0x140000) != 0)
                return 1;
        }
    }
    return 0;
}

/* ---- module-private records: DAGEDGE seen as {u16 at +0x14, u16 at +0x16} by the stall adjustments
   (SchmdAdjustRegOutputDepStall keeps the short at +0x14 and compares the unsigned u16 field at +0x16) ---- */
typedef struct EDGE2W { int f0, f4, f8, f12; u16 u14; u16 u16a; } EDGE2W;
#define DE_LAT(e)   (*((u16*)((char*)(e) + 0x14)))  // +0x14: the same unsigned field DE_EXTRA writes
#define DE_LATS(e)  (*((short*)((char*)(e) + 0x16)))
#define DE_EXTRA(e) (*((short*)((char*)(e) + 0x14)))

/* 0x10c5eee0: per-function scheduler set-up: issue/retire rate, the unit table (P5 vs P6-preview capacities), the
   opcode table, and the FP-stack tracking state under the pre-schedule */
void __fastcall SchmdInitialize(FUNC* f)
{
    int pre;
    int i;
    int cc;

    pre = preSched;
    HasFloat = (f->flags >> 5) & 1;
    SchPId = 0;
    SchmdIssueRate = 3;
    SchmdRetireRate = 0;
    SchmdNumOfUnits = 4;
    SchmdHWT = SchmdHWTPost;
    if (pre == 0)
        SchmdHWT = SchmdHWTPre;
    for (i = 0; i < 4; i++) {
        SchmdUnits[i].cap = ((short*)SchmdUnitsInit)[i * 2];
        SchmdUnits[i].x = ((short*)SchmdUnitsInit)[i * 2 + 1];
        SchmdUnits[i].y = 0;
        SchmdUnits[i].used = 0;
    }
    funcfpo = (f->flags >> 6) & 1;
    OpSchedInfo = OpSchedInfoP5;
    SchmdGetFuncUnit = (void*)SchmdGetP6FuncUnit;
    if (funcfpo == 0 || ((cc = *(u32*)((char*)Entry + 0x20) & 0x1c) != 4 && cc != 0x10))
        needAdjCallAgi = 0;
    else
        needAdjCallAgi = 1;
    if (pre != 0) {
        fpTop = 8;
        MaxFpPressure = 2;
        fpStack = 0;
        for (i = 0; i < 7; i++)
            fpWork[i] = 0;
    }
}

/* 0x10c5f000: move the prologue-end marker (OP 0x2f7) up behind the frame set-up and the epilogue marker (0x2f9) down in front of
   the frame tear-down, remembering what was between so SchmdRestoreProEpi can put it back */
void __fastcall SchmdAdjustProEpi(FUNC* f)
{
    TUPLE* last;
    TUPLE* t;
    TUPLE* p;
    int stackdef;
    int n;
    SYM* par;
    SYM* loc;

    if (PogoFlag == 1)
        return;
    if (SkipProEpi(f))
        return;
    par = f->paramFrameReg;
    loc = f->localFrameReg;
    last = NEXT(((BLOCK*)f->fg->g.first)->first);
    while (K(last) != TK_ENTRY)
        last = NEXT(last);
    t = NEXT(last);
    stackdef = SchmdStackDefInFirstBlk(t);
    {
        unsigned pop = OPC(t);
        while (pop != 0x2f7) {
        int mark = 0;
        TUPLE* d;
        TUPLE* s;
        switch (pop) {
        case 1:
            d = DST(t);
            if (K(d) == TK_REG) {
                SYM* r = REGOF(d);
                if (r == par || r == loc
                    || (r == RSYM(6) && K(SRC(t)) == TK_REG && REGOF(SRC(t)) == RSYM(5)))
                    mark = 1;
            }
            if (!mark && K(d) == TK_SYM && SYMOF(d)->ssr != 0 && SYMOF(d)->ssr == *(struct SSR**)((char*)f + 0x5c))
                mark = 1;
            break;
        case 4:
            mark = 1;
            break;
        case 0xd: case 0xba:
            s = SRC(t);
            if (K(s) == TK_REG && REGOF(s) == RSYM(2))
                mark = 1;
            break;
        case 0x12:
            d = DST(t);
            if (K(d) == TK_REG && (REGOF(d) == par || REGOF(d) == loc))
                mark = 1;
            break;
        case 0x2e:
            d = DST(t);
            if (K(d) == TK_REG && REGOF(d) == RSYM(5) && K(NEXT(SRC(t))) == TK_ICONST)
                mark = 1;
            break;
        case 0x32:
            d = DST(t);
            if (K(d) == TK_REG && REGOF(d) == RSYM(5) && stackdef != 0)
                mark = 1;
            break;
        }
        if (mark)
            last = t;
        t = NEXT(t);
        pop = OPC(t);
        }
    }
    // t is the prologue-end marker; the instructions between `last` and it are remembered, the marker moves up behind `last`
    TupProlog = PREV(t);
    proLogNum = 0;
    p = PREV(t);
    n = 0;
    if (p != last) {
        do {
            if (n > 9)
                break;
            proLogList[n++] = p;
            p = PREV(p);
        } while (p != last);
        proLogNum = n;
        if (n == 10)
            last = p;
    }
    StreamUnlink(t);
    StreamLinkAfter(last, t);

    // epilogue: find the exit marker of the last block, scan back for the frame tear-down
    last = ((BLOCK*)f->fg->g.last)->end;
    while (K(last) != TK_EXIT)
        last = PREV(last);
    p = PREV(last);
    for (;;) {
        TUPLE* d;
        int mark = 0;
        if (p == 0) {
            TupEpilog = 0;
            return;
        }
        if (OPC(p) == 0x2f9) {
            TupEpilog = NEXT(p);
            StreamUnlink(p);
            StreamLinkBefore(last, p);
            return;
        }
        switch (OPC(p)) {
        case 1:
            d = SRC(p);
            if (K(d) == TK_REG && (REGOF(d) == par || REGOF(d) == loc))
                mark = 1;
            break;
        case 0xc: case 0xb9:
            d = DST(p);
            if (K(d) == TK_REG && (REGOF(d) == RSYM(2) || REGOF(d) == par || REGOF(d) == loc))
                mark = 1;
            break;
        case 0x12:
            d = DST(p);
            if (K(d) == TK_REG && REGOF(d) == RSYM(5))
                mark = 1;
            break;
        case 0x2d:
            d = DST(p);
            if (K(d) == TK_REG && (REGOF(d) == RSYM(5) || REGOF(d) == RSYM(6)))
                mark = 1;
            break;
        case 0xa7:
            mark = 1;
            break;
        }
        if (mark)
            last = p;
        p = PREV(p);
    }
}

/* 0x10c5f490: is there an instruction that defines a frame location before the first branch / block end? */
int __fastcall SchmdStackDefInFirstBlk(TUPLE* t)
{
    while (t != 0) {
        switch (K(t)) {
        case TK_BRANCH: case TK_SWITCH: case TK_EXIT: case TK_LABEL:
            return 0;
        default: {
            TUPLE* d;
            if (IS_INSTR(t) && (d = DST(t)) != 0 && K(d) == TK_SYM) {
                u8 kind = SYMOF(d)->kind;
                if (((kind == 3 || kind == 4) || (kind != 5 && kind == 6)) && kind != 5)
                    return 1;
            }
            t = NEXT(t);
        }
        }
    }
    return 0;
}

/* 0x10c5f510: undo SchmdAdjustProEpi once scheduling is done */
void __fastcall SchmdRestoreProEpi(FUNC* f)
{
    TUPLE* prolog;
    TUPLE* epilog;
    int n;
    TUPLE* first;
    TUPLE* marker;
    TUPLE* p;
    int cnt = 0;
    int found = 0;
    int i;

    if (PogoFlag == 1)
        return;
    if (SkipProEpiInl(f))
        return;
    first = NEXT(((BLOCK*)f->fg->g.first)->first);
    marker = first;
    while (OPC(marker) != 0x2f7)
        marker = NEXT(marker);
    prolog = TupProlog;
    epilog = TupEpilog;
    n = proLogNum;
    if (first != prolog) {
        p = first;
        do {
            cnt++;
            if (TupEpilog == p) {
                found = 1;
                break;
            }
            p = NEXT(p);
        } while (p != TupProlog);
        if (cnt > 0x1d || found) {
            // the scheduler moved things around too much: put the remembered instructions back behind the marker
            TUPLE* at = PREV(marker);
            for (i = 0; i < n; i++) {
                TUPLE* x = proLogList[i];
                StreamUnlink(x);
                StreamLinkAfter(at, x);
            }
            goto epilog;
        }
    }
    TupUnlink(marker);
    StreamLinkAfter(prolog, marker);
epilog:
    if (epilog != 0) {
        p = PREV(((BLOCK*)f->fg->g.last)->end);
        while (p != 0 && OPC(p) != 0x2f9)
            p = PREV(p);
        StreamUnlink(p);
        StreamLinkBefore(epilog, p);
    }
}

/* 0x10c5f6a0: latency of the node: the stall adjustment plus the opcode's table latency */
int __fastcall SchmdDagLatency(DAGNODE* n)
{
    TUPLE* t = n->tup;
    int lat;
    int extra;

    if (t == 0)
        return 0;
    lat = SchmdAdjustDagLatency(n);
    if (OPC(t) < 0x273)
        extra = OpSchedInfo[OPC(t)].latency;
    else
        extra = 0;
    return lat + extra;
}

/* 0x10c5f6e0: functional unit of the opcode (low byte of the table entry; 3 for out-of-range opcodes) */
int __fastcall SchmdInstrFuncUnitID(TUPLE* t)
{
    int v;
    if (OPC(t) < 0x273)
        v = OpSchedInfo[OPC(t)].unit;
    else
        v = 0x300;
    return v & 0xff;
}

/* 0x10c5f710: pick the P6 unit for n among the ones still free this cycle: its own unit, 0 for "any", -1 for "not now" */
short __fastcall SchmdGetP6FuncUnit(DAGNODE* n, DAGNODE** ready, int nready)
{
    int i;
    int fu = (unsigned short)n->func_unit;

    if (preSched != 0) {
        short f = fpsd;
        if (f > 6) {
            char over = (LfFPRegsPressure(n->tup) + f > 8);
            if (over)
                goto fail;
        }
    }
    if (fu >= SchmdNumOfUnits) {
        // an instruction that can use any unit: needs one with room
        for (i = 0; i < SchmdNumOfUnits; i++) {
            if (SchmdUnits[i].used >= SchmdUnits[i].cap)
                goto fail;
        }
        return 0;
    }
    for (i = 0; i < nready; i++) {
        unsigned rfu = (unsigned short)ready[i]->func_unit;
        if (rfu == fu)
            goto fail;
    }
    if (SchmdUnits[fu].used < SchmdUnits[fu].cap)
        return (short)fu;
fail:
    return -1;
}

/* 0x10c5f7c0: under FP register pressure the ready list is ordered by the dynamic priority only */
void __fastcall SchmdComputeDynamicPriority(DAGNODE* n, unsigned int stamp)
{
    DAGNODE* r;
    int i;

    if (readyHead != 0 && DN_READY(readyHead) != 0 && preSched != 0) {
        if (MaxFpPressure + fpsd >= 8) {
            if (DN_DYN(readyHead) != 0) {
                r = readyHead;
                do {
                    if (r->tup != 0) {
                        DN_DYN(r) = 0;
                        DN_STAMP(r) = stamp;
                    }
                    r = DN_READY(r);
                } while (r != 0);
                for (i = 0; i < SchmdNumOfUnits; i++)
                    SchmdUnits[i].used = 0;
                return;
            }
        } else if (DN_DYN(readyHead) != 0) {
            return;
        }
        if (fpsd + 2 < 8) {
            r = readyHead;
            do {
                if (r->tup != 0)
                    DN_DYN(r) = DN_PRIO(r);
                r = DN_READY(r);
            } while (r != 0);
        }
    }
}

/* 0x10c5f870: false when the true dependence on the flags / register is only apparent (cmp with -1 against a constant, xor reg,reg) */
int __fastcall SchmdNeedToCheckTrueDep(TUPLE* t)
{
    TUPLE* s;

    switch (OPC(t)) {
    case 0x30:
        s = SRC(t);
        if (K(s) == TK_REG && K(NEXT(s)) == TK_ICONST && TupCmpIval(NEXT(s), -1) == 0)
            return 0;
        break;
    case 0x34: {
        TUPLE* ns;
        s = SRC(t);
        ns = NEXT(s);
        if (K(s) == TK_REG && K(ns) == TK_REG && REGOF(s) == REGOF(ns) && REGOF(SRC(t)) != (SYM*)&DummyGlobreg)
            return 0;
        break;
    }
    case 0x5f:
        return 0;
    }
    return 1;
}

/* 0x10c5f8e0: stall of a register true dependence: the producer's latency, plus a partial-register stall (writing a narrower
   register than the one read) */
void __fastcall SchmdAdjustRegTrueDepStall(DAGEDGE* e, SYM* a, SYM* b)
{
    int lat = DE_SRC(e)->latency;
    int stall = (b->size < a->size) ? SchDefStall[SchPId] : 0;
    lat += stall;

    if (OPC(DE_SRC(e)->tup) == 0x294) {
        DE_EXTRA(e) = 0;
        return;
    }
    if (lat > DE_LAT(e))
        DE_EXTRA(e) = lat;
}

/* 0x10c5f930: can this dependence be removed by changing an addressing mode? The edge goes src -> dst; flags bit0 = dst reads what
   src's address register wrote (the AGI), bit1 = dst writes a register src's address used; the opcode of the adjusting instruction
   picks how the displacement changes. Records the flavour in e->f16 (low 5 bits) and the displacement in the SchmdBreakDep input */
int __fastcall SchmdDepIsBreakable(DAGEDGE* e)
{
    DAGNODE* sn = DE_SRC(e);
    DAGNODE* dn = DE_DST(e);
    TUPLE* st = sn->tup;
    TUPLE* dt = dn->tup;
    unsigned kind = e->kind;
    SYM* reg;
    TUPLE* agi;
    TUPLE* ea;
    int disp = 0;

    if ((sn->flags & DNF_NOBREAK) || (dn->flags & DNF_NOBREAK))
        return 0;
    if (kind & 1) {
        // src writes a register that dst's memory operand uses (the AGI proper)
        TUPLE* d;
        int cnt;

        switch (OPC(st)) {
        case 0x12:      // lea
            agi = SchmdFindAGI(st, dt, &reg);
            if (agi == 0)
                return 0;
            if (EA_SYM(agi) != 0)
                return 0;
            ea = SRC(st);
            if (ea == 0)
                return 0;
            while (K(ea) != TK_EA) {
                ea = NEXT(ea);
                if (ea == 0)
                    return 0;
            }
            if (Speed == 0)
                return 0;
            if (OPC(agi) == 0x27c || (OPC(agi) == 0x27f && EA_SCALE(agi) == 0)) {
                e->f16 = (e->f16 & 0xe5) | 5;
            } else if (EA_BASE(agi) == 0 || REGOF(EA_BASE(agi)) != reg) {
                unsigned a = (OPC(ea) == 0x27c) ? 0 : (OPC(ea) == 0x27f ? EA_SCALE(ea) : 99);
                if (a + EA_SCALE(agi) > 3)
                    return 0;
                e->f16 = (e->f16 & 0xe9) | 9;
            } else {
                if (OPC(ea) != 0x27c) {
                    if (OPC(ea) != 0x27f)
                        return 0;
                    if (EA_SCALE(ea) != 0)
                        return 0;
                }
                e->f16 = (e->f16 & 0xe7) | 7;
            }
            disp = EA_DISP(ea);
            break;
        case 0x1e:      // inc
            agi = SchmdFindAGI(st, dt, &reg);
            if (agi == 0)
                return 0;
            if (K(DST(st)) == TK_REG && REGOF(DST(st))->key == 5)
                return 0;
            e->f16 = (e->f16 & 0xec) | 0xc;
            disp = -1;
            break;
        case 0x21:      // dec
            agi = SchmdFindAGI(st, dt, &reg);
            if (agi == 0)
                return 0;
            e->f16 = (e->f16 & 0xeb) | 0xb;
            disp = 1;
            break;
        case 0x22:      // shl reg, imm: becomes a scale on the index
            agi = SchmdFindAGI(st, dt, &reg);
            if (agi == 0)
                return 0;
            if (K(NEXT(SRC(st))) != TK_ICONST)
                return 0;
            cnt = (int)NEXT(SRC(st))->u.icon.value;
            if (EA_INDEX(agi) == 0 && (cnt == 1 || cnt == 2 || cnt == 4 || cnt == 8)) {
                e->f16 = (e->f16 & 0xe4) | 4;
            } else {
                if (EA_BASE(agi) != 0)
                    return 0;
                cnt = (1 << EA_SCALE(agi)) * cnt;
                if (cnt == 1 || cnt == 2 || cnt == 4 || cnt == 8)
                    e->f16 = (e->f16 & 0xe4) | 4;
            }
            break;
        case 0x2d:      // add reg, imm / reg
            agi = SchmdFindAGI(st, dt, &reg);
            if (agi == 0)
                return 0;
            d = SRC(st);
            if (K(NEXT(d)) == TK_ICONST) {
                e->f16 = (e->f16 & 0xe1) | 1;
                disp = (int)NEXT(d)->u.icon.value;
            } else {
                if (K(NEXT(d)) != TK_REG)
                    return 0;
                disp = 0;
                if (OPC(agi) == 0x27c) {
                    e->f16 = (e->f16 & 0xe2) | 2;
                } else {
                    if (OPC(agi) != 0x27f)
                        return 0;
                    if (EA_SCALE(agi) != 0)
                        return 0;
                    e->f16 = (e->f16 & 0xe2) | 2;
                }
            }
            break;
        case 0x32:      // sub reg, imm
            agi = SchmdFindAGI(st, dt, &reg);
            if (agi == 0)
                return 0;
            if (K(DST(st)) == TK_REG && REGOF(DST(st))->key == 5)
                return 0;
            if (K(NEXT(SRC(st))) != TK_ICONST)
                return 0;
            e->f16 = (e->f16 & 0xe3) | 3;
            disp = -(int)NEXT(SRC(st))->u.icon.value;
            break;
        default:
            return 0;
        }
        if (Speed == 0) {
            if ((e->f16 & 0x1f) == 2 || (EA_SYM(agi) == 0 && EA_DISP(agi) == 0 && disp != 0)) {
                e->f16 &= 0xe0;
                return 0;
            }
        }
        e->f16 &= 0xdf;
        if ((kind & 6) != 0) {
            // memory-operand case: the new dependence goes to the instruction that sets the address register
            if (OPC(st) == 0x12) {
                TUPLE* b = EA_BASE(SRC(st));
                if ((b == 0 || REGOF(b) != reg) && ((b = EA_INDEX(SRC(st))) == 0 || REGOF(b) != reg)) {
                    DAGEDGE* ne = DagMakeDep(sn, dn, kind & ~1u);
                    if (ne->kind & 4)
                        ne->f14 = 1;
                    dn->nctl++;
                    e->kind = 1;
                    e->f16 = (e->f16 & 0xe0) | ((e->f16 + 1) & 0x1f);
                    return 1;
                }
            }
            e->f16 &= 0xe0;
            return 0;
        } else {
            // keep the other dependences of src alive on dst
            DAGEDGE* p;
            for (p = DN_PREDS(sn); p; p = DE_NPRED(p)) {
                unsigned pk = p->kind;
                if ((pk & 1) == 0) {
                    if (pk & 0x80000)
                        DagMakeOrUpdateDep(DE_SRC(p), dn, 0x80000);
                } else {
                    DAGEDGE* q;
                    for (q = DN_PREDS(dn); q; q = DE_NPRED(q))
                        if (DE_SRC(q) == DE_SRC(p))
                            break;
                    if (q == 0 || (pk & 0x80000) != 0) {
                        if (q == 0) {
                            DAGEDGE* ne = DagMakeDep(DE_SRC(p), dn, 1);
                            ne->f14 = e->f14;
                        } else {
                            DagMakeOrUpdateDep(DE_SRC(p), dn, 0x80000);
                        }
                    }
                }
            }
            dn->nctl++;
            return 1;
        }
    } else {
        if ((kind & 2) == 0)
            return 0;
        // dst writes a register that src's memory operand used
        if (OPC(dt) - 0x12u > 0x20)
            return 0;
        switch (OPC(dt)) {
        case 0x12:      // lea
            agi = SchmdFindAGI(dt, st, &reg);
            if (agi == 0)
                return 0;
            ea = SRC(dt);
            if (ea == 0)
                return 0;
            while (K(ea) != TK_EA) {
                ea = NEXT(ea);
                if (ea == 0)
                    return 0;
            }
            if (EA_SYM(ea) != 0)
                return 0;
            if (OPC(ea) == 0x27c && REGOF(EA_BASE(ea)) == reg) {
                e->f16 = (e->f16 & 0xf3) | 0x13;
                disp = -EA_DISP(ea);
            } else {
                if (OPC(ea) != 0x27f)
                    return 0;
                if (REGOF(EA_INDEX(ea)) != reg)
                    return 0;
                if (EA_SCALE(ea) != 0)
                    return 0;
                e->f16 = (e->f16 & 0xf4) | 0x14;
                disp = -EA_DISP(ea);
            }
            break;
        case 0x1e:      // inc
            agi = SchmdFindAGI(dt, st, &reg);
            if (agi == 0)
                return 0;
            e->f16 = (e->f16 & 0xf6) | 0x16;
            disp = 1;
            break;
        case 0x21:      // dec
            agi = SchmdFindAGI(dt, st, &reg);
            if (agi == 0)
                return 0;
            if (K(DST(dt)) == TK_REG && REGOF(DST(dt))->key == 5)
                return 0;
            e->f16 = (e->f16 & 0xf5) | 0x15;
            disp = -1;
            break;
        case 0x2d:      // add reg, imm
            agi = SchmdFindAGI(dt, st, &reg);
            if (agi == 0)
                return 0;
            if (K(DST(dt)) == TK_REG && REGOF(DST(dt))->key == 5)
                return 0;
            if (K(NEXT(SRC(dt))) != TK_ICONST)
                return 0;
            e->f16 = (e->f16 & 0xf0) | 0x10;
            disp = -(int)NEXT(SRC(dt))->u.icon.value;
            break;
        case 0x32:      // sub reg, imm
            agi = SchmdFindAGI(dt, st, &reg);
            if (agi == 0)
                return 0;
            if (K(NEXT(SRC(dt))) != TK_ICONST)
                return 0;
            disp = (int)NEXT(SRC(dt))->u.icon.value;
            e->f16 = (e->f16 & 0xf1) | 0x11;
            break;
        default:
            return 0;
        }
        if (reg == RSYM(5) && EA_DISP(agi) + disp < 0)
            return 0;
        if (Speed != 0
            || ((e->f16 & 0x1f) != 0x12
                && (EA_SYM(agi) != 0 || EA_DISP(agi) != 0 || disp == 0))) {
            if (kind & 4) {
                e->f16 &= 0xe0;
                return 0;
            }
            e->f16 &= 0xdf;
            dn->nctl++;
            return 1;
        }
        e->f16 &= 0xe0;
        return 0;
    }
}

/* 0x10c60050: the memory operand of `consumer` whose base or index register is the register `producer` writes (the AGI); *reg = that
   register. 0 when producer writes none, or the flags register is involved */
TUPLE* __fastcall SchmdFindAGI(TUPLE* producer, TUPLE* consumer, SYM** volatile reg)
{
    TUPLE* d;
    TUPLE* mem;
    TUPLE* s;
    SYM* r;

    d = DST(producer);
    *reg = 0;
    while (d != 0) {
        if (K(d) == TK_INDIR)
            break;
        if (K(d) == TK_REG && REGOF(d)->base != RSYM(0x75)) {
            r = REGOF(d);
            *reg = r;
            if (r != 0) {
                s = SRC(consumer);
                for (mem = s; mem != 0; mem = NEXT(mem))
                    if (K(mem) == TK_INDIR)
                        break;
                if (mem == 0) {
                    for (mem = DST(consumer); mem != 0; mem = NEXT(mem))
                        if (K(mem) == TK_INDIR)
                            break;
                }
                if (mem != 0) {
                    TUPLE* idx = EA_INDEX(mem);
                    TUPLE* l;

                    if ((idx != 0 && REGOF(idx) == r) ||
                        (EA_BASE(mem) != 0 && REGOF(EA_BASE(mem)) == r)) {
                        for (l = s; l != 0; l = NEXT(l))
                            if (K(l) == TK_REG && REGOF(l)->base == RSYM(0x75))
                                return 0;
                        if (K(s) != TK_REG || REGOF(s)->base != *reg) {
                            if (K(NEXT(s)) != TK_REG)
                                return mem;
                            if (REGOF(NEXT(s))->base != *reg)
                                return mem;
                            if (NEXT(s) == EA_BASE(mem))
                                return mem;
                            if (NEXT(s) == idx)
                                return mem;
                        }
                    }
                }
            }
            break;
        }
        d = NEXT(d);
    }
    return 0;
}

/* 0x10c60150: scheduling a float load/op next to an integer one that comes earlier in the pre-schedule is bad for the FP stack */
int __fastcall SchmdBadForFPSch(DAGNODE* n, int unused, DAGNODE* m, TUPLE* t)
{
    DAGNODE* p;

    if (preSched != 0) {
        for (p = DN_READY(n); p != 0; p = DN_READY(p)) {
            if (p->tup == 0 && (unsigned short)n->lex > (unsigned short)p->lex) {
                if (((1 << (TCLASS(t) >> 12)) & 0x1e) != 0 && TCLASS(n->tup) == 0x5000)
                    return 1;
                if (TCLASS(t) == 0x5000 && ((1 << (TCLASS(n->tup) >> 12)) & 0x1e) != 0)
                    return 1;
            }
        }
    }
    return 0;
}

/* 0x10c601e0: carry out the change SchmdDepIsBreakable planned: rewrite the memory operand of the consumer according to e->f16 & 0x1f,
   then delete the edge and fix the counts */
int __fastcall SchmdBreakDep(DAGEDGE* e)
{
    DAGNODE* sn = DE_SRC(e);
    DAGNODE* dn = DE_DST(e);
    TUPLE* st = sn->tup;
    TUPLE* dt = dn->tup;
    TUPLE* user = dt;               // the instruction whose memory operand is rewritten
    TUPLE* mem;
    TUPLE* adj;
    unsigned char flavour = DE_TYPE(e);
    int d;

    if (flavour >= 0x10)
        user = st;
    for (mem = SRC(user); mem; mem = NEXT(mem))
        if (K(mem) == TK_INDIR)
            break;
    if (mem == 0) {
        for (mem = DST(user); mem && K(mem) != TK_INDIR; mem = NEXT(mem))
            ;
    }
    switch (flavour) {
    case 1:         // add reg, imm folded into the address
        d = (int)NEXT(SRC(st))->u.icon.value;
        if (EA_BASE(mem) != 0 && REGOF(DST(st)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) += d;
        if (EA_INDEX(mem) == 0 || REGOF(DST(st)) != REGOF(EA_INDEX(mem)))
            goto done;
        d = (1 << EA_SCALE(mem)) * d;
        break;
    case 2: {       // add reg, reg: the second register becomes the index
        TUPLE* r = TupCopy(NEXT(SRC(st)));
        TupAppendSrc(dt, r);
        if (EA_INDEX(mem) == 0) {
            mem->u.leaf.lflags &= 0xf0;
            EA_INDEX(mem) = r;
            OPC(mem) = 0x27d;
        } else {
            EA_BASE(mem) = r;
            OPC(mem) = 0x27d;
        }
        goto done;
    }
    case 3:         // sub reg, imm
        d = (int)NEXT(SRC(st))->u.icon.value;
        if (EA_BASE(mem) != 0 && REGOF(DST(st)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) -= d;
        if (EA_INDEX(mem) == 0 || REGOF(DST(st)) != REGOF(EA_INDEX(mem)))
            goto done;
        d = (-1 << EA_SCALE(mem)) * d;
        break;
    case 4:         // shl reg, imm: the register becomes the index with the matching scale
        d = (int)NEXT(SRC(st))->u.icon.value;
        if (EA_INDEX(mem) == 0) {
            EA_INDEX(mem) = EA_BASE(mem);
            mem->u.leaf.lflags = (mem->u.leaf.lflags & 0xf0) | (d == 1 ? 0 : d == 2 ? 1 : (d != 4) + 2);
            EA_BASE(mem) = 0;
        } else {
            int s = (1 << EA_SCALE(mem)) * d;
            mem->u.leaf.lflags = (mem->u.leaf.lflags & 0xf0) | (s == 1 ? 0 : s == 2 ? 1 : (s != 4) + 2);
        }
        /* fall through */
    case 5: case 6:
        for (adj = SRC(st); adj && K(adj) != TK_EA; adj = NEXT(adj))
            ;
        goto replace;
    case 7: case 8: case 9: case 10:
        for (adj = SRC(st); adj && K(adj) != TK_EA; adj = NEXT(adj))
            ;
        if (flavour <= 8) {
            if (EA_BASE(adj) == 0) {
                SYMOF(EA_BASE(mem)) = SYMOF(EA_INDEX(adj));
                REGOF(EA_BASE(mem)) = REGOF(EA_INDEX(adj));
            } else {
                SYMOF(EA_BASE(mem)) = SYMOF(EA_BASE(adj));
                REGOF(EA_BASE(mem)) = REGOF(EA_BASE(adj));
            }
            EA_SYM(mem) = EA_SYM(adj);
            d = EA_DISP(adj);
            break;
        }
        EA_SYM(mem) = EA_SYM(adj);
        EA_DISP(mem) += (1 << EA_SCALE(mem)) * EA_DISP(adj);
        if (EA_BASE(adj) == 0) {
            SYMOF(EA_INDEX(mem)) = SYMOF(EA_INDEX(adj));
            REGOF(EA_INDEX(mem)) = REGOF(EA_INDEX(adj));
            mem->u.leaf.lflags = (mem->u.leaf.lflags & 0xf0) | (((adj->u.leaf.lflags & 0xf) + EA_SCALE(mem)) & 0xf);
        } else {
            SYMOF(EA_INDEX(mem)) = SYMOF(EA_BASE(adj));
            REGOF(EA_INDEX(mem)) = REGOF(EA_BASE(adj));
        }
        goto done;
    case 0xb:
        if (EA_BASE(mem) != 0 && REGOF(DST(st)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) += 1;
        if (EA_INDEX(mem) == 0 || REGOF(DST(st)) != REGOF(EA_INDEX(mem)))
            goto done;
        d = 1 << EA_SCALE(mem);
        EA_DISP(mem) += d;
        goto done;
    case 0xc:
        if (EA_BASE(mem) != 0 && REGOF(DST(st)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) -= 1;
        if (EA_INDEX(mem) == 0 || REGOF(DST(st)) != REGOF(EA_INDEX(mem)))
            goto done;
        d = -1 << EA_SCALE(mem);
        EA_DISP(mem) += d;
        goto done;
    // 0x10 and up: the later instruction sets the register; it moves before the memory operand, whose address is corrected
    case 0x10:      // add reg, imm
        d = (int)NEXT(SRC(dt))->u.icon.value;
        if (EA_BASE(mem) != 0 && REGOF(DST(dt)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) -= d;
        if (EA_INDEX(mem) == 0 || REGOF(DST(dt)) != REGOF(EA_INDEX(mem)))
            goto done;
        d = (-1 << EA_SCALE(mem)) * d;
        break;
    case 0x11:      // sub reg, imm
        d = (int)NEXT(SRC(dt))->u.icon.value;
        if (EA_BASE(mem) != 0 && REGOF(DST(dt)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) += d;
        if (EA_INDEX(mem) == 0 || REGOF(DST(dt)) != REGOF(EA_INDEX(mem)))
            goto done;
        d = (1 << EA_SCALE(mem)) * d;
        break;
    case 0x12: {    // add reg, reg
        TUPLE* r = TupCopy(NEXT(SRC(dt)));
        TupAppendSrc(user, r);
        if (EA_INDEX(mem) == 0) {
            mem->u.leaf.lflags &= 0xf0;
            EA_INDEX(mem) = r;
        } else
            EA_BASE(mem) = r;
        OPC(mem) = 0x27d;
        goto done;
    }
    case 0x13:      // lea reg, [reg + disp]
        for (adj = SRC(dt); adj && K(adj) != TK_EA; adj = NEXT(adj))
            ;
        EA_DISP(mem) -= EA_DISP(adj);
        goto done;
    case 0x14:      // lea of the index register
        for (adj = SRC(dt); adj && K(adj) != TK_EA; adj = NEXT(adj))
            ;
        EA_DISP(mem) += (-1 << EA_SCALE(mem)) * EA_DISP(adj);
        goto done;
    case 0x15:      // inc's and dec's counterparts
        if (EA_BASE(mem) != 0 && REGOF(DST(dt)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) -= 1;
        if (EA_INDEX(mem) == 0 || REGOF(DST(dt)) != REGOF(EA_INDEX(mem)))
            goto done;
        EA_DISP(mem) += -1 << EA_SCALE(mem);
        goto done;
    case 0x16:
        if (EA_BASE(mem) != 0 && REGOF(DST(dt)) == REGOF(EA_BASE(mem)))
            EA_DISP(mem) += 1;
        if (EA_INDEX(mem) == 0 || REGOF(DST(dt)) != REGOF(EA_INDEX(mem)))
            goto done;
        EA_DISP(mem) += 1 << EA_SCALE(mem);
        goto done;
    default:
        __assume(0);
    }
    EA_DISP(mem) += d;
    goto done;
replace:
    // replace the register operands of the memory operand by copies of the adjuster's, then take over its form
    if (EA_BASE(mem) != 0) {
        TUPLE* l = EA_BASE(mem);
        l->u.leaf.lflags &= 0xdf;
        TupUnlinkSrc(dt, l);
        TupFree(l);
        EA_BASE(mem) = 0;
    }
    if (EA_INDEX(mem) != 0) {
        TUPLE* l = EA_INDEX(mem);
        l->u.leaf.lflags &= 0xdf;
        TupUnlinkSrc(dt, l);
        TupFree(l);
        EA_INDEX(mem) = 0;
    }
    if (EA_BASE(adj) != 0) {
        EA_BASE(mem) = TupCopy(EA_BASE(adj));
        EA_BASE(mem)->u.leaf.lflags |= 0x20;
        TupAppendSrc(dt, EA_BASE(mem));
        EA_BASE(mem)->u.leaf.lflags |= 0x10;
    }
    if (EA_INDEX(adj) != 0) {
        EA_INDEX(mem) = TupCopy(EA_INDEX(adj));
        EA_INDEX(mem)->u.leaf.lflags |= 0x20;
        TupAppendSrc(dt, EA_INDEX(mem));
        EA_INDEX(mem)->u.leaf.lflags |= 0x10;
    }
    OPC(mem) = OPC(adj);
    mem->u.leaf.lflags = (mem->u.leaf.lflags & 0xf0) | (adj->u.leaf.lflags & 0xf);
    EA_SYM(mem) = EA_SYM(adj);
    EA_DISP(mem) += EA_DISP(adj);
done:
    // delete the edge: counts, both lists, back to the free list
    sn->nsucc--;
    dn->npred--;
    if (DE_TYPE(e) != 0)
        dn->nctl--;
    {
        GREDGE** pp = (GREDGE**)&sn->n.succs;
        while (*pp != 0 && *pp != &e->e)
            pp = &(*pp)->next_succ;
        *pp = e->e.next_succ;
        pp = (GREDGE**)&dn->n.preds;
        while (*pp != 0 && *pp != &e->e)
            pp = &(*pp)->next_pred;
        Dag_EdgeCount--;
        *pp = e->e.next_pred;
        e->e.next_succ = *(GREDGE**)((char*)DagGraph + 0x20);
        *(GREDGE**)((char*)DagGraph + 0x20) = &e->e;
    }
    if ((e->f16 & 0x20) == 0) {
        if (sn->nsucc == 0)
            DagMakeForwardControlDep(sn);
    } else {
        SchRemoveDag(sn);
    }
    dt->u.h.iflags &= 0xfb;
    st->u.h.iflags &= 0xfb;
    return 1;
}

/* 0x10c608f0: output dependence stall, except through the flags register and the fp-stack/call pseudo ops */
void __fastcall SchmdAdjustRegOutputDepStall(SYM* sym, DAGEDGE* e)
{
    int st = SchOutStall[SchPId];
    int sop = OPC(DE_SRC(e)->tup);

    if (sop == 0xe)
        return;
    if (OPC(DE_DST(e)->tup) == 0x5f)
        return;
    if (sym->base == RSYM(0x75))
        return;
    if (sop == 0x294)
        return;
    if (st > *(u16*)((char*)e + 0x14))
        e->f14 = st;
}

/* 0x10c60940: is the flags register defined (before being read) between startPrev and endPrev? 1 when a later tuple writes it
   without any earlier one reading it */
int __fastcall SchmdPseudoCCDef(TUPLE* leaf, TUPLE* endPrev, TUPLE* startPrev)
{
    TUPLE* t;
    TUPLE* l;

    if (REGOF(leaf) != &RegSym[0x75])
        return 0;
    if (SYMOF(leaf) != &RegSym[0x75])
        return 0;
    for (t = NEXT(startPrev); t != 0; t = NEXT(t)) {
        if (t == NEXT(endPrev))
            return 0;
        if (!IS_INSTR(t))
            return 0;
        if (K(t) == TK_BRANCH)
            return 0;
        for (l = SRC(t); l != 0; l = NEXT(l)) {
            if (K(l) == TK_REG && REGOF(l)->base == RSYM(0x75))
                return 0;
        }
        for (l = DST(t); l != 0; l = NEXT(l)) {
            if (K(l) == TK_REG && REGOF(l)->base == RSYM(0x75))
                return 1;
        }
    }
    return 0;
}

/* 0x10c609d0: tie the flag-setting predecessors of a conditional branch to it (mark them so the scheduler keeps the cmp next to the jcc) */
void __fastcall SchmdFindCBranchDep(DAGNODE* a, DAGNODE* b)
{
    DAGNODE* br = DN_PREV(a);
    unsigned op = OPC(br->tup);
    DAGEDGE* e;

    if (op <= 0x1c6) {
        if (op != 0x1c6 && op != 0xf && op != 0x16)
            return;
    } else if (op != 0x1d2) {
        return;
    }
    for (e = DN_PREDS(br); e; e = DE_NPRED(e)) {
        if (e->kind & 1) {
            DE_SRC(e)->flags |= 2;
        } else if (e->kind & 0x80000) {
            TUPLE* p = DE_SRC(e)->tup;
            if (IS_INSTR(p)) {
                TUPLE* c = NEXT(SRC(br->tup));
                TUPLE* l = DST(p);
                for (; l; l = NEXT(l)) {
                    int same;
                    if (K(c) == TK_REG) {
                        same = K(l) == TK_REG && REGOF(c)->base == REGOF(l)->base;
                    } else if (K(c) == TK_SYM) {
                        same = K(l) == TK_SYM && SYMOF(c)->base == SYMOF(l)->base;
                    } else {
                        same = 0;
                    }
                    if (same) {
                        DE_SRC(e)->flags |= 2;
                        e->kind |= 1;
                        e->f14 = 1;
                        break;
                    }
                }
            }
        }
    }
}

/* 0x10c60ab0: extra latency of a node beyond the table: address generation interlocks (flags bit 3: a dst is a memory operand, bit 2:
   a src is) and the fixed costs of shifts, multiplies and fp loads */
int __fastcall SchmdAdjustDagLatency(DAGNODE* t)
{
    TUPLE* n = t->tup;
    unsigned op = OPC(n);
    int extra = 0;

    if (op > 0x1e2)
        goto done;
    if (op >= 0x1d3)
        goto flagcost;
    switch (op) {
    case 0xc: case 0xd: case 0x1e: case 0x21: case 0x23: case 0x24: case 0x2c: case 0x2d: case 0x2e:
    case 0x2f: case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0xb9: case 0xba:
        if (t->flags & 8) { extra = 2; goto done; }
        extra = (t->flags & 4) != 0;
        break;
    case 0x1f: case 0x20: {
        unsigned sz = TYP(DST(n)) & 0xfff;
        switch (sz) {
        case 2: extra = 8; break;
        case 1: extra = 0; break;
        default: extra = 0x18; break;
        }
        break;
    }
    case 0x25: case 0x26: {
        TUPLE* c = NEXT(SRC(n));
        if (t->flags & 8)
            extra = 2;
        if (K(c) == TK_REG) { extra += 6; goto done; }
        if (c->u.icon.value != 1) { extra += 7; goto done; }
        break;
    }
    case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b:
        if (K(NEXT(SRC(n))) == TK_REG) { extra = 3; goto done; }
        if (t->flags & 8)
            extra = 2;
        break;
    case 0x62: case 0x63: case 0xd9:
        goto flagcost;
    case 0xcc:
        if ((t->flags & 8) && K(SRC(n)) == TK_REG) { extra = 5; goto done; }
        break;
    case 0xcd: case 0xce: case 0xcf:
        extra = (t->flags & 8) != 0;
        if (K(SRC(n)) == TK_REG) { extra += 5; goto done; }
        break;
    }
    goto done;
flagcost:
    extra = (t->flags & 8) ? 1 : 0;
done:
    return extra;
}

/* 0x10c60cb0: where the pre-schedule of a block should stop: at its branch, after the pragma marker 0x2fb, at a label, or once 80
   instructions went by without any fp register pressure */
TUPLE* __fastcall SchmdBlockTailForPreSched(TUPLE* t, TUPLE* unused)
{
    int pressure = 0;
    TUPLE* hit = 0;
    int n = 0;

again:
    switch (K(t)) {
    case TK_BRANCH:
    case TK_LABEL:
        return t;
    case TK_PRAGMA:
        if (OPC(t) == 0x2fb)
            return PREV(t);
        break;
    default:
        pressure += LfFPRegsPressure(t);
        break;
    }
    if (n >= 0x50 && pressure == 0) {
        hit = t;
        goto done;
    }
    t = NEXT(t);
    n++;
    if (t != 0)
        goto again;
done:
    return hit;
}

/* 0x10c60d20: a block is worth pre-scheduling when more than half of its instructions are fp and some fp op has an issue interval
   longer than its latency (fxch-style ops) */
int __fastcall SchmdBlockNeedPreSchedule(TUPLE* start, TUPLE* end)
{
    int ninstr = 0;
    int nfp = 0;
    int slow = 0;

    if (start != end) {
        do {
            if (IS_INSTR(start)) {
                ninstr++;
                if (TCLASS(start) == 0x5000) {
                    unsigned op = OPC(start);
                    int a = 0, b = 0;
                    nfp++;
                    if (op < 0x273)
                        a = OpSchedInfo[op].f4;
                    else
                        a = 0;
                    if (op < 0x273)
                        b = OpSchedInfo[op].latency;
                    else
                        b = 0;
                    if (a < b)
                        slow++;
                }
            }
            start = NEXT(start);
        } while (start != end);
        if (slow >= 1 && nfp > ninstr * 0.5)
            return 1;
    }
    return 0;
}

/* 0x10c60dd0: in the post-register-allocation schedule, add the true dependences between fp stack operations (fld result -> its users) */
void __fastcall SchmdBuildFPTrueDep(DAGNODE* start, DAGNODE* end)
{
    DAGNODE* n = start;

    if (preSched != 0 || HasFloat == 0)
        return;
    for (; n != end; n = DN_NEXT(n)) {
        TUPLE* t = n->tup;
        TUPLE* d;
        SYM* base;

        if (t == 0 || !IS_INSTR(t))
            continue;
        d = DST(t);
        if (d == 0 || TCLASS(d) != 0x5000 || K(d) != TK_REG || OPC(t) == 0xe)
            continue;
        base = SYMOF(d)->base;
        if (OPC(t) == 0x294) {
            DAGNODE* m;
            SchmdShiftOPParenDep(n, base);
            if (n->n.succs == 0) {
                for (m = DN_NEXT(n); m != 0; m = DN_NEXT(m))
                    if (m->flags & 0x20)
                        break;
                DagMakeOrUpdateDep(n, m, 0x80000);
            }
        } else {
            DAGNODE* m;
            for (m = DN_NEXT(n); m != end; m = DN_NEXT(m)) {
                TUPLE* mt = m->tup;
                if (TCLASS(mt) == 0x5000 || K(mt) == TK_CALL) {
                    TUPLE* l;
                    for (l = SRC(mt); l != 0; l = NEXT(l))
                        if (K(l) == TK_REG && SYMOF(l)->base == base)
                            break;
                    if (l != 0) {
                        DAGEDGE* (__fastcall *mkdep)(DAGNODE*, DAGNODE*, unsigned) = (void*)DagMakeOrUpdateDep;
                        DAGEDGE* dep = mkdep(n, m, 1);
                        SchmdAdjustRegTrueDepStall(dep, base, base);
                        goto nextnode;
                    }
                }
            }
        }
    nextnode:;
    }
}

/* 0x10c60f00: after a 0x294 (fp parenthesis) op on register s, successors that are fp ops not reading s no longer have to wait for it:
   hand their dependences to the node's predecessors */
void __fastcall SchmdShiftOPParenDep(DAGNODE* n, SYM* s)
{
    DAGEDGE* e = DN_SUCCS(n);
    DAGEDGE* next;
    DAGNODE* dn;
    DAGEDGE* p;
    DAGEDGE* q;
    unsigned pk;
    TUPLE* t;
    TUPLE* src;

    for (e = DN_SUCCS(n); e != 0; e = next) {
        next = DE_NSUCC(e);
        dn = DE_DST(e);
        t = dn->tup;
        if (t == 0 || K(t) == TK_CALL || TCLASS(t) != 0x5000 || (src = SRC(t)) == 0
            || (K(src) == TK_REG && s == SYMOF(src))
            || (NEXT(src) != 0 && K(NEXT(src)) == TK_REG && s == SYMOF(NEXT(src))))
            continue;
        {
            DAGEDGE* cur = e;
            DagRemoveDep(cur);
        }
        for (p = DN_PREDS(n); p != 0; p = DE_NPRED(p)) {
            DAGNODE* ps = DE_SRC(p);
            pk = p->kind;
            for (q = DN_PREDS(dn); q != 0; q = DE_NPRED(q))
                if (DE_SRC(q) == ps)
                    break;
            if (q == 0)
                DagMakeDep(ps, dn, pk);
            else
                q->kind |= pk;
        }
    }
}
