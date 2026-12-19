// c2.dll pogovalop.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogovalop.obj)
// PGO value-profile optimizations: switch expansion with profile counts (hot-case extraction, binary split),
// value probes (collect, read back, analyze), the speculative "value check" and virtual-call check insertion.
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <stdarg.h>
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146)
#define ICE_FILE C2_SRCDIR L"pogovalop.c"

// trial (depth-first PogoValReadValueCountsEx): call the DB helpers through unresolved

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define ATI64(p, o) (*(i64*)((char*)(p) + (o)))

// tuple field shorthands (all TUPLE kinds share the 0x0c header; instruction kinds add the rest) [il.h]
#define T_NEXT(t)   (*(TUPLE**)(t))                 // +0x00
#define T_OPC(t)    AT32(t, 4)                      // +0x04 opcode
#define T_KIND(t)   AT8(t, 8)                       // +0x08 TK_ kind
#define T_IFL(t)    AT8(t, 9)                       // +0x09 bit0 = instruction tuple
#define T_TYPE(t)   AT16(t, 10)                     // +0x0a type (0x1000 | size = unsigned int etc.)
#define T_PREV(t)   (*(TUPLE**)((char*)(t) + 0x10)) // +0x10 instruction: previous tuple
#define T_LINE(t)   AT16(t, 0x14)                   // +0x14 instruction: line offset
#define T_LFL(t)    AT8(t, 0x14)                    // +0x14 leaf flags (0x20 address component, 0x10 shared)
#define T_INFO(t)   ATP(t, 0x20)                    // +0x20 instruction: PGO record (OPPROBE/branch/call/switch)
#define T_SRC(t)    (*(TUPLE**)((char*)(t) + 0x28)) // +0x28 instruction: first source leaf
#define T_DST(t)    (*(TUPLE**)((char*)(t) + 0x2c)) // +0x2c instruction: first destination leaf
#define T_LSYM(l)   ATP(l, 0x18)                    // +0x18 leaf (TK_REG/TK_SYM): its SYM
#define SYM_DEF(s)  ATP(s, 0x14)                    // SYM +0x14: its defining tuple (SDSU)

// opcodes used here [il.h]
#define OPC_ICONST   0x275
#define OPC_REG      0x279
#define OPC_LOCAL    0x27a
#define OPC_ASSIGN   0x28d
#define OPC_MBASSIGN 0x29d
#define OPC_MBASSIGN2 0x29e
#define OPC_CMP      0x2b6
#define OPC_BRANCH   0x2bf
#define OPC_GOTO     0x2c0
#define OPC_SWITCH   0x2c9
#define OPC_PROBE    0x2f1
#define OPC_LABEL    0x2f2

/* prototypes of this module [opt.h] */

// list link helpers: the open-coded TupInsertBefore/After of the original
static void LinkBefore(TUPLE* x, TUPLE* p)
{
    T_PREV(p) = T_PREV(x); T_PREV(x) = p; T_NEXT(p) = x; T_NEXT(T_PREV(p)) = p;
}
static void LinkAfter(TUPLE* x, TUPLE* p)
{
    T_NEXT(p) = T_NEXT(x); T_NEXT(x) = p; T_PREV(p) = x; T_PREV(T_NEXT(p)) = p;
}
// an OPICONST leaf of type ty holding v truncated to the type (TupFixIval inlined)
static TUPLE* MakeIConst(TY ty, i64 v)
{
    TUPLE* c = TupAlloc(7);
    T_TYPE(c) = ty;
    T_OPC(c) = OPC_ICONST;
    ATI64(c, 0x18) = TupFixIval(v, ty);
    return c;
}
// a fresh OPPROBE tuple holding pi [opt.h]
static TUPLE* MakeProbeTuple(struct tagPROBEINFO* pi, unsigned short line, unsigned short type)
{
    TUPLE* p = TupAlloc(21);
    T_IFL(p) |= 1;
    T_OPC(p) = OPC_PROBE;
    T_TYPE(p) = type;
    T_LINE(p) = line;
    T_INFO(p) = pi;
    return p;
}
static struct tagPROBEINFO* NewInfo(int type)
{
    struct tagPROBEINFO* pi = (struct tagPROBEINFO*)getmem(0, 0x50);
    pi->type = type;
    pi->cs = (CALLSITE*)PogoCurCallSite;
    return pi;
}
// the leaf's SYM tuple is an address-taken/volatile one: it is copied before a flag is set on a shared leaf
static TUPLE* MarkLeafShared(TUPLE* l)
{
    if (((1 << T_KIND(l)) & 0x1ffe) != 0) {
        if ((T_LFL(l) & 0x10) != 0)
            l = TupCopy(l);
        T_LFL(l) |= 0x10;
    }
    return l;
}

/* 0x10cbac50 PogoSwMakeSwitch  regs: cases eax, deflt edx, where stack */
TUPLE* __fastcall PogoSwMakeSwitch(struct casenode_st* cases, TUPLE* deflt, TUPLE* where)
{
    TUPLE* sel = T_DST(where);
    POGOVALUEPROBE* vp;
    TUPLE* sw;
    int ncases;
    CASENODE* c;
    CASENODE* prev = 0;
    CASENODE* n = 0;
    int elt = 0;
    unsigned char* tab = 0;
    int idx = 0;
    unsigned* t4 = 0;

    FPogoHasSwitch = 1;
    vp = (POGOVALUEPROBE*)getmem(0, 0x2c);
    vp->tup = where;
    vp->isSwitch = 1;
    SwTidyCases(cases, 0);
    if (cases == 0)
        vp->noPgo = 1;
    sw = TupMakeSwitch(OPC_SWITCH, T_TYPE(sel), sel, cases->target, 0, TupInsertListAfter, where);
    ncases = 0;
    for (c = cases; c != 0; c = c->next)
        ncases++;
    if (PogoFlag == 1) {
        void* jt;
        elt = T_TYPE(sel) & 0xfff;
        if (elt < 4)
            elt = 4;
        jt = getmem(0, elt * ncases + 8);
        AT16(jt, 4) = (unsigned short)ncases;
        AT16(jt, 6) = (AT16(jt, 6) & ~1) | (elt == 8 ? 1 : 0);
        AT16(jt, 6) = (AT16(jt, 6) & ~2) | (((T_TYPE(sel) & 0xf000) == 0x1000) ? 2 : 0);
        tab = (unsigned char*)jt + 8;
        vp->jt = jt;
        idx = 0;
    } else {
        idx = -1;
    }
    do {
        n = (CASENODE*)getmem(0, 0x48);
        n->target = cases->target;
        n->lo = cases->lo;
        n->hi = cases->hi;
        if (prev == 0)
            vp->cases = n;
        else
            prev->next = n;
        n->prev = prev;
        if (PogoFlag == 1) {
            if (idx >= 0) {
                if (elt == 8) {
                    *(i64*)(tab + idx * 8) = n->lo;
                } else {
                    *(unsigned*)(tab + idx * 4) = (unsigned)n->lo;
                }
            }
            idx++;
        }
        cases = cases->next;
        prev = n;
    } while (cases != 0);
    n->next = 0;
    if (PogoValueProbes == 0) {
        PogoValueProbes = vp;
    } else {
        POGOVALUEPROBE* p = (POGOVALUEPROBE*)PogoValueProbes;
        while (p->next != 0)
            p = p->next;
        p->next = vp;
    }
    return sw;
}

/* 0x10cbae20 PogoSwMarkSwitch  regs: sw eax */
// the original inlines TupAlloc(21)'s two-free-list pool allocator at each site
static TUPLE* TupAlloc21Inline(void)
{
    TUPLE* t;
    void* f = TupSizeFreeList0;
    if (f != 0) {
        TupSizeFreeList0 = *(void**)f;
        memset(f, 0, 0x34);
        t = (TUPLE*)f;
    } else {
        f = TupSizeFreeList1;
        if (f != 0) {
            TupSizeFreeList1 = *(void**)f;
            memset(f, 0, 0x34);
            t = (TUPLE*)f;
        } else {
            t = (TUPLE*)getmem(0, 0x34);
        }
    }
    return t;
}
void __fastcall PogoSwMarkSwitch(TUPLE* sw)
{
    CALLSITE* cs = (CALLSITE*)PogoCurCallSite;
    POGOVALUEPROBE* vp;
    struct tagPROBEINFO* pi;
    TUPLE* probe;
    TUPLE* at;

    LineOffset = 0;
    for (vp = (POGOVALUEPROBE*)PogoValueProbes;
         vp != 0 && (vp->isSwitch == 0 || T_NEXT(vp->tup) != sw);
         vp = vp->next)
        ;
    vp->id = cs->vprobes++;                         // +0x28
    vp->off = cs->probes; cs->probes += 4;          // +0x24 (running counter byte offset)
    if (PogoFlag == 1) {
        CASENODE* c = vp->cases;
        CASENODE* prev = 0;
        CASENODE* n = 0;
        if (c != 0) {
            do {
                TUPLE* lab = (TUPLE*)c->target;
                TUPLE* p = T_NEXT(lab);
                if (T_KIND(p) != 0x15 || T_OPC(p) != OPC_PROBE || ((struct tagPROBEINFO*)T_INFO(p))->type != 5) {
                    struct tagPROBEINFO* ci = NewInfo(5);
                    p = TupAlloc21Inline();
                    T_IFL(p) |= 1;
                    T_INFO(p) = ci;
                    T_OPC(p) = OPC_PROBE;
                    T_TYPE(p) = 0x1004;
                    T_LINE(p) = (unsigned short)LineOffset;
                    ci->id = vp->id;
                    ci->f0c = 0;
                    ((struct tagPROBEINFO*)T_INFO(p))->cnts = (i64**)vp;    // +0x18: owning value probe
                    LinkAfter(lab, p);
                }
                n = (CASENODE*)getmem(0, 0x48);
                n->target = p;
                n->lo = c->lo;
                n->hi = c->hi;
                if (prev == 0)
                    vp->annot = n;
                else
                    prev->next = n;
                c = c->next;
                prev = n;
            } while (c != 0);
            n->next = 0;
        }
    }
    vp->annotCur = vp->annot;
    pi = NewInfo(9);
    pi->id = vp->id;
    probe = TupAlloc21Inline();
    T_IFL(probe) |= 1;
    T_TYPE(probe) = 0x1004;
    T_OPC(probe) = OPC_PROBE;
    T_LINE(probe) = (unsigned short)LineOffset;
    T_INFO(probe) = pi;
    T_TYPE(probe) = T_TYPE(vp->tup);
    if (PogoFlag == 1)
        TupAppendSrc(probe, T_SRC(T_NEXT(vp->tup)));  // the switch's selector leaf (10cbb05b)
    vp->probe = probe;
    at = T_PREV(vp->tup);
    {
        TUPLE* b = vp->tup;
        if (T_OPC(at) == 0x291)
            b = at;
        T_PREV(probe) = T_PREV(b);
        T_PREV(b) = probe;
        T_NEXT(probe) = b;
        T_NEXT(T_PREV(probe)) = probe;
    }
}

/* 0x10cbb090 PogoAddValueProbe  regs: t ecx, id edx */
void __fastcall PogoAddValueProbe(TUPLE* t, unsigned id)
{
    POGOVALUEPROBE* vp = (POGOVALUEPROBE*)getmem(0, 0x2c);
    vp->tup = t;
    vp->id = id;
    if (PogoValueProbes == 0) {
        PogoValueProbes = vp;
    } else {
        POGOVALUEPROBE* p = (POGOVALUEPROBE*)PogoValueProbes;
        while (p->next != 0)
            p = p->next;
        p->next = vp;
    }
}

/* 0x10cbb0d0 PogoValReadValueCounts */
int __fastcall PogoValReadValueCounts(FUNC* f)
{
    CALLSITE* cs = (CALLSITE*)PogoCurCallSite;
    unsigned short n = AT16(cs, 0x28);                 // original probe count field is at +0x28
    POGOVALUEPROBE* vp;
    struct tagPROBEINFO** table;

    cs->n32 = n;
    if (n != AT16(PogoFuncRec, 0xe)) {
        if (PogoIncrementalAllowed == 0)
            fatal(0x133, PogoPGDName);
        return 0;
    }
    table = (struct tagPROBEINFO**)getmem(7, n * 4);
    for (vp = (POGOVALUEPROBE*)PogoValueProbes; vp != 0; vp = vp->next) {
        TUPLE* t;
        int nsets;
        struct tagPROBEINFO* pi;
        if (vp->isSwitch == 0) {
            t = vp->tup;
            switch (T_OPC(t)) {
            case 0x2a5: case 0x2a6: case 0x2a7: case 0x2a9: case 0x2aa: case 0x2ab: case 0x2ac: case 0x2ad:
            case 0x2ae: case 0x2af: case 0x2b0: case 0x2b1: case 0x2b6: case 0x2b7: case 0x2b8: case 0x2b9:
            case 0x2ba: case 0x2bb: case 0x2bc:
                nsets = 2;
                break;
            default:
                nsets = 1;
                break;
            }
        } else {
            t = T_NEXT(vp->tup);
            nsets = 1;
        }
        if (T_KIND(t) == 0x0f) {
            // a call: virtual-call target profile
            // inline NewInfo with cs store before type to match orig's store order
            pi = (struct tagPROBEINFO*)getmem(0, 0x50);
            pi->cs = (CALLSITE*)PogoCurCallSite;
            pi->type = 0x15;
            pi->nvals = (unsigned*)getmem(0, nsets * 4);
            if (PogoFlag == 2) {
                pi->vals = (i64**)getmem(0, nsets * 4);
                pi->cnts = (i64**)getmem(0, nsets * 4);
                pi->total = (i64*)getmem(0, nsets * 8);
            }
            pi->nsets = 4;
            ATP(T_INFO(t), 0x18) = pi;
        } else {
            pi = PogoAnnotateValueOpFromPool(0, 0, 0, nsets);
        }
        pi->id = vp->id;
        {
            int k;
            struct tagPROBEINFO** d = table + vp->id;
            for (k = 0; k < nsets; k++)
                *d++ = pi;
        }
    }
    PogoValReadValueCountsEx(table);
    return 1;
}

/* 0x10cbb260 PogoValReadValueCountsEx  regs: table stack */
void __fastcall PogoValReadValueCountsEx(struct tagPROBEINFO** table)
{
    int rec = 0;
    unsigned* data;
    for (;;) {
        int count = PogoDat10d06988;
        struct tagPROBEINFO* pi;
        unsigned n;
        unsigned set;
        unsigned* rp = 0;
        i64 sum;
        if (count == 0) {
            if (PogoDataSetPtr == 0)
                count = (int)AT32(PogoFuncRec, 0x28);
            else
                count = (int)PogoDataSetPtr[1];
        }
        rec = (int)PogoDbReadValueProbeEx(rec, &data, PogoFuncRec, count);
        if (rec == 0)
            break;
        pi = table[AT16(rec, 2)];
        if (pi == 0)
            continue;
        set = AT16(rec, 2) - pi->id;
        if ((*data & 1) == 0) {
            n = *data >> 1;
        } else {
            *data &= ~1u;
            rp = (unsigned*)*data;
            *data = (unsigned)rp | 1;
            n = *rp;
            rp += 2;
        }
        pi->nvals[set] = n;
        pi->nsets = (AT32(rec, 4) >> 26) & 0xf;
        pi->vals[set] = (i64*)getmem(0, n * 8);
        pi->cnts[set] = (i64*)getmem(0, n * 8);
        sum = 0;
        if ((*data & 1) == 0) {
            i64* v = (i64*)PogoDbReadValueProbeData(0, data);
            unsigned k = 0;
            while (v != 0) {
                pi->vals[set][k] = v[0];
                pi->cnts[set][k] = v[1];
                if (v[1] != 0) {
                    sum += v[1];
                    if (FPogoDataSetsRead == 0 && (AT32(rec, 4) & 0x3c000000) == 0x24000000 && v[0] != 0) {
                        {
                            SYMBOL* callee = PogoGetVCallSymbol((int)v[0] - 1);
                            if (callee != 0)
                                CgAddVirtualCallee(Function->entry->cg, (SSR*)callee);
                        }
                    }
                }
                k++;
                v = (i64*)PogoDbReadValueProbeData(v, data);
            }
        } else if (n != 0) {
            unsigned k = 0;
            do {
                pi->vals[set][k] = *(i64*)rp;
                pi->cnts[set][k] = *(i64*)(rp + 2);
                sum += *(i64*)(rp + 2);
                k++;
                rp += 4;
            } while (k < n);
        }
        pi->total[set] = sum;
    }
}

/* 0x10cbb460 PogoSwExpandSwitches  regs: f eax */
void __fastcall PogoSwExpandSwitches(FUNC* f)
{
    int mode = PogoFlag;
    int sawEnd = 0;
    POGOVALUEPROBE* vp;

    FromInlining++;
    for (vp = (POGOVALUEPROBE*)PogoValueProbes; vp != 0; vp = vp->next) {
        TUPLE* sw;
        CASENODE* hot;
        if (vp->isSwitch == 0)
            continue;
        sw = T_NEXT(vp->tup);
        if (T_LINE(sw) != 0) {
            LineOffset = T_LINE(sw);
            LineNumber = f->baseLine + LineOffset;
        }
        hot = 0;
        if (vp->noPgo == 0 && mode != 0 && mode == 2) {
            hot = PogoSwUseProfileInfo(vp, sw);
            if (PogoFlag == 0)
                sawEnd = 1;
            else
                PogoCurCallSite = *(void**)T_INFO(vp->probe);
        }
        PogoExpandSwitchMethod = 0;
        PogoCurrentSwitch = vp;
        SwGenSwitch(vp->cases, vp->tup);
        if (PogoFlag == 1) {
            if (vp->noPgo == 0)
                ATP(T_INFO(vp->probe), 0x18) = (void*)PogoExpandSwitchMethod;
        } else if (PogoFlag == 2) {
            TUPLE* where = vp->tup;
            TUPLE* sel = T_DST(where);
            CASENODE* h;
            for (h = hot; h != 0; h = h->next) {
                TY ty = T_TYPE(sel);
                unsigned fl = h->flags;
                TUPLE* cmp;
                TUPLE* br;
                if ((fl & 1) == 0) {
                    // an extracted single value: compare for equality
                    cmp = TupMakeTmpCompare(OPC_CMP, ty, sel, MakeIConst(ty, h->lo), TupInsertListAfter, where);
                    br = TupMakeBranch(OPC_BRANCH, 1, h->target, T_DST(cmp), cmp, TupInsertListAfter, cmp);
                    where = br;
                    PogoAnnotateValueBranch(br, h->count, h->after);
                } else if ((fl & 2) == 0) {
                    // default node for values <= hi
                    cmp = TupMakeTmpCompare(OPC_CMP, ty, sel, MakeIConst(ty, h->hi + 1), TupInsertListAfter, where);
                    br = TupMakeBranch(OPC_BRANCH, 3, h->target, T_DST(cmp), cmp, TupInsertListAfter, cmp);
                    where = br;
                    PogoAnnotateValueBranch(br, h->count, h->after);
                } else if ((fl & 4) == 0) {
                    // default node for values >= lo
                    cmp = TupMakeTmpCompare(OPC_CMP, ty, sel, MakeIConst(ty, h->lo - 1), TupInsertListAfter, where);
                    br = TupMakeBranch(OPC_BRANCH, 4, h->target, T_DST(cmp), cmp, TupInsertListAfter, cmp);
                    where = br;
                    PogoAnnotateValueBranch(br, h->count, h->before);
                } else {
                    // default node for lo..hi: two compares around a new label
                    TUPLE* lab;
                    TUPLE* br2;
                    TUPLE* c2;
                    {
                        void* savedSymtab = Symtab;
                        SSR_LABEL* l;
                        Symtab = CurFunc->symtab;
                        l = newlabel();
                        Symtab = savedSymtab;
                        lab = TupAlloc(0x1b);
                        AT32(lab, 0x24) = (unsigned)l;
                        T_OPC(lab) = OPC_LABEL;
                        ATP(l, 0x33) = lab;
                        T_LINE(lab) = 0;
                    }
                    cmp = TupMakeTmpCompare(OPC_CMP, ty, sel, MakeIConst(ty, h->lo), TupInsertListAfter, where);
                    br = TupMakeBranch(OPC_BRANCH, 3, lab, T_DST(cmp), cmp, TupInsertListAfter, cmp);
                    PogoAnnotateValueBranch(br, h->before, h->after + h->count);
                    c2 = TupMakeTmpCompare(OPC_CMP, ty, sel, MakeIConst(ty, h->hi + 1), TupInsertListAfter, br);
                    br2 = TupMakeBranch(OPC_BRANCH, 3, h->target, T_DST(c2), c2, TupInsertListAfter, c2);
                    PogoAnnotateValueBranch(br2, h->count, h->after);
                    LinkAfter(br2, lab);
                    where = br2;
                }
            }
        }
        TupFreeList((TUPLE*)AT32(sw, 0x34));
        AT32(sw, 0x34) = 0;
        TupRemove(sw);
        mode = PogoFlag;
        if (vp->noPgo == 0 && PogoFlag != 0) {
            TUPLE* p = vp->probe;
            TUPLE* tb = vp->tup;
            if (T_PREV(p) != 0)
                T_NEXT(T_PREV(p)) = T_NEXT(p);
            if (T_NEXT(p) != 0)
                T_PREV(T_NEXT(p)) = T_PREV(p);
            T_NEXT(p) = 0;
            T_PREV(p) = 0;
            T_NEXT(p) = T_NEXT(tb);
            T_NEXT(tb) = p;
            T_PREV(p) = tb;
            T_PREV(T_NEXT(p)) = p;
        } else {
            TUPLE* p = vp->probe;
            if (p != 0 && T_KIND(p) == 0x15 && T_OPC(p) == OPC_PROBE) {
                T_NEXT(T_PREV(p)) = T_NEXT(p);
                T_PREV(T_NEXT(p)) = T_PREV(p);
                TupFree(p);
                mode = PogoFlag;
            }
        }
    }
    FromInlining--;
    if (sawEnd) {
        TUPLE* end;
        TUPLE* t;
        PogoValueProbes = 0;
        if (NoCodeGenPass != 0) {
            AT32(AT32(f->entry, 0x88), 0xb3) &= 0xffffbfff;
            PogoFlakyChecksums = 1;
            if (PogoIncrementalEngaged == 0)
                PogoIncrementalEngaged = 1;
        }
        PogoFlag = 0;
        PogoExpandValueProbes(f);
        PogoRemoveProbes(f);
        end = ((BLOCK*)f->fg->g.last)->end;
        t = T_NEXT(((BLOCK*)f->fg->g.first)->first);
        while (t != end) {
            TUPLE* cur = t;
            t = T_NEXT(t);
            if (T_OPC(cur) == 0x274)
                SduRemoveTuple(cur);
        }
    }
}

/* 0x10cbbb10 PogoSwDeadSwitch  regs: sw eax */
TUPLE* __fastcall PogoSwDeadSwitch(TUPLE* sw)
{
    struct tagPROBEINFO* swpi = (struct tagPROBEINFO*)T_INFO(sw);
    struct tagPROBEINFO* pi = NewInfo(0x0c);
    TUPLE* probe = TupAlloc(21);
    i64* tot;
    T_IFL(probe) |= 1;
    T_INFO(probe) = pi;
    T_OPC(probe) = OPC_PROBE;
    T_TYPE(probe) = 0x1004;
    T_LINE(probe) = (unsigned short)LineOffset;
    // the counts of the switch's profile record are copied into the dead-switch probe (+0x18/+0x1c)
    tot = swpi->total;
    *(i64*)((char*)pi + 0x18) = *tot;
    T_PREV(probe) = T_PREV(sw);
    T_PREV(sw) = probe;
    T_NEXT(probe) = sw;
    T_NEXT(T_PREV(probe)) = probe;
    return probe;
}

/* 0x10cbbb90 PogoSwUseProfileInfo  regs: vp stack, sw eax */
struct casenode_st* __fastcall PogoSwUseProfileInfo(struct tagPOGOVALUEPROBE* vp, TUPLE* sw)
{
    struct tagPROBEINFO* pi = (struct tagPROBEINFO*)T_INFO(sw);
    CASENODE* hot = PogoSwUseTemplatedProfileInfo(vp, sw);
    if (PogoFlag == 0)
        return 0;
    if (PogoLogFile != 0 && hot != 0) {
        i64 total = pi->total[0] + pi->w30;
        void* dflt;
        CASENODE* h;
        for (h = hot; h != 0; h = h->next)
            total += h->count;
        PogoWriteLog("OPT:\tOptimized switch on line %u\n", LineNumber);
        dflt = ((CASENODE*)vp->cases)->target;
        for (h = hot; h != 0; h = h->next) {
            unsigned fl = h->flags;
            if ((fl & 1) != 0) {
                if ((fl & 2) == 0) {
                    PogoWriteLog("OPT:\tCreated default node for values <= %I64d (%u%%)\n", h->hi, (unsigned)(h->count * 100 / total));
                } else if ((fl & 4) == 0) {
                    PogoWriteLog("OPT:\tCreated default node for values >= %I64d (%u%%)\n", h->lo, (unsigned)(h->count * 100 / total));
                } else {
                    PogoWriteLog("OPT:\tCreated default node for values %I64d..%I64d (%u%%)\n", h->lo, h->hi, (unsigned)(h->count * 100 / total));
                }
            } else {
                if (h->target == dflt)
                    PogoWriteLog("OPT:\tCreated default node for %I64d (%u%%)\n", h->lo, (unsigned)(h->count * 100 / total));
                else
                    PogoWriteLog("OPT:\tPulled out node %I64d for early comparison (%u%%)\n", h->lo, (unsigned)(h->count * 100 / total));
            }
        }
    }
    return hot;
}

/* 0x10cbbd20 PogoSwUseTemplatedProfileInfo  regs: vp stack, sw eax */
struct casenode_st* __fastcall PogoSwUseTemplatedProfileInfo(struct tagPOGOVALUEPROBE* vp, TUPLE* sw)
{
    struct tagPROBEINFO* pi = (struct tagPROBEINFO*)T_INFO(sw);
    i64 total = pi->total[0];
    CASENODE* dflt = vp->cases;
    CASENODE* cur = dflt;
    CASENODE* nxt = cur->next;
    TUPLE* dtarget = dflt->target;
    CASENODE* hotHead = 0;
    int newNodes = 0;
    i64 ndLeft = 0;                 // local_30/local_2c: count of the gap nodes, later what is left without the default
    int idx = 1;                    // local_48
    unsigned i;
    unsigned nleft;
    i64 before, remaining, remND;
    CASENODE* n;
    CASENODE* first;
    i64 left = total;               // local_38/local_34: count left in the switch

    if (pi->nvals[0] != 0) {
        for (i = 0; i < pi->nvals[0]; i++) {
            i64 cnt = pi->cnts[0][i];
            unsigned val = (unsigned)pi->vals[0][i];
            unsigned j;
            CASENODE* prev = cur;
            for (j = idx * 2; cur = nxt, j < val; j += 2) {
                if (cur == 0) {
                    PogoFlag = 0;
                    return 0;
                }
                idx++;
                nxt = cur->next;
                prev = cur;
            }
            if ((val & 1) == 0) {
                if (cur == 0) {
                    PogoFlag = 0;
                    return 0;
                }
                idx++;
                cur->valIdx = val;
                cur->count = cnt;
                nxt = cur->next;
            } else {
                CASENODE* g;
                ndLeft += cnt;
                g = (CASENODE*)getmem(0, 0x48);
                g->target = dtarget;
                g->count = cnt;
                g->flags = (g->flags & ~2u) | ((prev != vp->cases) ? 2u : 0);
                if ((g->flags & 2) == 0)
                    g->lo = cur->lo - 1;
                else
                    g->lo = prev->hi + 1;
                g->flags = (g->flags & ~4u) | ((cur != 0) ? 4u : 0);
                if ((g->flags & 4) == 0)
                    g->hi = prev->hi + 1;
                else
                    g->hi = cur->lo - 1;
                if ((g->flags & 2) == 0 || (g->flags & 4) == 0 || g->lo != g->hi)
                    g->flags |= 1;
                g->next = cur;
                if (cur != 0)
                    cur->prev = g;
                newNodes++;
                g->prev = prev;
                prev->next = g;
                g->valIdx = val;
                nxt = cur;
                cur = g;
            }
        }
    }
    nleft = idx - 1;
    for (; nxt != 0; nxt = nxt->next)
        nleft++;

    // per node: 'before' = summed counts ahead of it, 'after' = what is left behind it, 'afterND' = same without default-bound nodes
    before = 0;
    remaining = total;
    remND = ndLeft;
    for (n = dflt->next; n != 0; n = n->next) {
        i64 c = n->count;
        n->before = before;
        before += c;
        remaining -= c;
        n->after = remaining;
        if (n->target == dtarget)
            remND -= c;
        n->afterND = remND;
    }
    first = dflt->next;
    if (SzoWantInt64Switch(first, T_PREV(sw)) != 0) {
        i64 loCnt, loAfter, hiCnt, hiX;
        int r;
        if ((T_TYPE(sw) & 0xf000) == 0x1000 && (first->flags & 1) != 0) {
            // signed switch whose first node is a default-like range: peel it off
            CASENODE* p;
            loAfter = first->after;
            loCnt = first->count;
            ndLeft -= loCnt;
            for (p = first->prev; p->prev != 0; p = p->prev) {
                p->after -= loCnt;
                p->afterND -= loCnt;
            }
            for (n = first->next; n != 0; n = n->next)
                n->before -= loCnt;
            first->prev->next = first->next;
            if (first->next != 0)
                first->next->prev = first->prev;
            pi->cnts[0][0] = 0;
            left = total - loCnt;
        } else {
            loAfter = first->after + first->count;
            loCnt = 0;
        }
        for (n = first->next; n != 0; n = n->next)
            first = n;                      // the last node
        if ((first->flags & 1) == 0) {
            hiCnt = 0;
            hiX = first->count + first->before;
        } else {
            CASENODE* p;
            hiCnt = first->count;
            hiX = first->before;
            left -= hiCnt;
            ndLeft -= hiCnt;
            for (p = first->prev; p->prev != 0; p = p->prev) {
                p->after -= hiCnt;
                p->afterND -= hiCnt;
            }
            for (n = first->next; n != 0; n = n->next)
                n->before -= hiCnt;
            first->prev->next = first->next;
            if (first->next != 0)
                first->next->prev = first->prev;
            pi->cnts[0][pi->nvals[0] - 1] = 0;
        }
        r = SzoInt64Switch(vp->cases->next, sw, dtarget, loCnt, loAfter, hiCnt, hiX);   // cases: [[vp+0x14]] (disasm 10cbc1bc)
        vp->cases->count = (i64)r;          // sign-extended
    }

    // choose the hot cases to pull out in front of the switch
    if (!(left == 0 || Globopt_flag == 0 || FWvmSafe != 0 || Speed == 0 || nleft < 3)) {
        unsigned limit = nleft / 3;
        unsigned nv = pi->nvals[0];
        i64 avg = left / (nleft + newNodes);
        int go = 1;
        if (limit > 5)
            limit = 5;
        if (nv == 1) {
            avg = 0;
        } else if (pi->nsets == 2) {
            i64 mx = 0;
            unsigned k;
            for (k = 0; k < nv; k++)
                if (pi->cnts[0][k] > mx)
                    mx = pi->cnts[0][k];
            if (mx - avg < avg || mx * 10000 / left < 0x1389)
                go = 0;
            else
                limit = 1;
        }
        if (go) {
            i64 taken = 0;
            unsigned k = 0;
            CASENODE* h = 0;
            PogoSwQuickSortCounts(pi, 0, nv - 1);
            while (limit != 0 && k < pi->nvals[0]) {
                i64 c = pi->cnts[0][k];
                CASENODE* e;
                CASENODE* nn;
                int toDflt;
                if (c - avg < avg || c * 10000 / total < 0x3e9)
                    break;
                e = vp->cases->next;
                while (e->valIdx != (int)pi->vals[0][k])
                    e = e->next;
                left -= c;
                toDflt = (e->target == dtarget);
                if (toDflt)
                    ndLeft -= c;
                PogoSwAdjustForRemovedCase(e, toDflt);
                nn = PogoSwFrequentCase(e, pi, toDflt);
                if (h != 0)
                    h->next = nn;
                else
                    hotHead = nn;
                nn->prev = h;
                if ((nn->flags & 1) == 0) {
                    nn->before = taken;
                    nn->after = left;
                }
                taken += c;
                k++;
                limit--;
                h = nn;
            }
            if (h != 0)
                h->next = 0;
        }
    }
    pi->w30 = ndLeft;
    pi->total[0] = left;
    for (n = vp->cases->next; n != 0; n = n->next) {
        if (n->target == dtarget) {
            n->prev->next = n->next;
            if (n->next != 0)
                n->next->prev = n->prev;
        }
    }
    pi->u28.cases = vp->cases;
    PogoSwExpandTemplate(pi, vp->cases);
    return hotHead;
}

/* 0x10cbc500 PogoSwAdjustForRemovedCase  regs: c esi, both edi (the removed node and whether it goes to the default) */
__declspec(noinline) void __fastcall PogoSwAdjustForRemovedCase(struct casenode_st* c, int both)
{
    CASENODE* p;
    i64 cnt = c->count;
    for (p = c->prev; p->prev != 0; p = p->prev) {
        p->after -= cnt;
        if (both != 0)
            p->afterND -= cnt;
    }
    for (p = c->next; p != 0; p = p->next)
        p->before -= cnt;
}

/* 0x10cbc540 PogoSwFrequentCase  regs: c eax, pi ebx, hot stack */
struct casenode_st* __fastcall PogoSwFrequentCase(struct casenode_st* c, struct tagPROBEINFO* pi, int hot)
{
    // returns the node the caller chains into the hot list: a copy of c when c is a range edge worth splitting, else c itself
    CASENODE* copy;
    if (hot == 0) {
        if (pi->nsets != 2) {
            CASENODE* p;
            i64 below = 1;
            i64 above;
            for (p = c->prev;
                 p != 0 && p->target == c->target && p->hi == c->lo - below;
                 p = p->prev)
                below++;
            above = 1;
            for (p = c->next;
                 p != 0 && p->target == c->target && p->lo == c->hi + above;
                 p = p->next)
                above++;
            below -= 1;
            above -= 1;
            if (below != 0 && above != 0) {
                if (below + above > 0)
                    goto copyit;
            }
        } else {
            goto copyit;
        }
    }
    c->prev->next = c->next;
    if (c->next != 0)
        c->next->prev = c->prev;
    return c;
copyit:
    copy = (CASENODE*)getmem(0, 0x48);
    memcpy(copy, c, 0x48);
    c->count = 0;
    return copy;
}

/* 0x10cbc660 PogoSwQuickSortCounts  regs: pi ecx, lo/hi stack; sorts the counts descending, the values alongside */
void __fastcall PogoSwQuickSortCounts(struct tagPROBEINFO* pi, long lo, long hi)
{
    long last, i;
    i64* cnt;
    i64* val;
    if (hi <= lo)
        return;
    do {
        PogoSwSwapPC(pi, (lo + hi) / 2, lo);
        last = lo;
        for (i = lo + 1; i <= hi; i++) {
            cnt = pi->cnts[0];
            if (cnt[i] > cnt[lo]) {
                i64 t;
                last++;
                t = cnt[last]; cnt[last] = cnt[i]; cnt[i] = t;
                val = pi->vals[0];
                t = (int)val[last]; val[last] = val[i]; val[i] = (int)t;
            }
        }
        cnt = pi->cnts[0];
        { i64 t = cnt[lo]; cnt[lo] = cnt[last]; cnt[last] = t; }
        val = pi->vals[0];
        { i64 t = (int)val[lo]; val[lo] = val[last]; val[last] = (int)t; }
        if (lo >= 0)
            PogoSwQuickSortCounts(pi, lo, last - 1);
        lo = last + 1;
    } while (lo < hi);
}

/* 0x10cbc790 PogoSwSwapPC  regs: pi edi, a/b stack; swaps entries a and b of the count and value arrays */
__declspec(noinline) void __fastcall PogoSwSwapPC(struct tagPROBEINFO* pi, long a, long b)
{
    i64 t;
    t = pi->cnts[0][b];
    pi->cnts[0][b] = pi->cnts[0][a];
    pi->cnts[0][a] = t;
    t = (int)pi->vals[0][b];
    pi->vals[0][b] = pi->vals[0][a];
    pi->vals[0][a] = (int)t;
}

/* 0x10cbc7e0 PogoSwExpandTemplate  regs: pi esi, cases stack; refills the profile arrays from the case chain */
void __fastcall PogoSwExpandTemplate(struct tagPROBEINFO* pi, struct casenode_st* cases)
{
    int k = 0;
    if (pi->nvals[0] != 0) {
        CASENODE* c;
        for (c = cases->next; c != 0; c = c->next) {
            if (c->count != 0) {
                pi->vals[0][k] = c->lo;
                pi->cnts[0][k] = c->count;
                k++;
            }
        }
    }
    pi->nvals[0] = k;
    pi->type = 0x14;
}

/* 0x10cbc840 PogoSwAnnotateJumpTable  regs: sw eax, src ebx, dst edi, lo/hi stack */
void __fastcall PogoSwAnnotateJumpTable(TUPLE* sw, struct tagPROBEINFO* src, struct tagPROBEINFO* dst, long lo, long hi)
{
    TY ty = T_TYPE(sw);
    int isSigned = (ty & 0xf000) == 0x1000;
    unsigned n = src->nvals[0];
    if (n != 0) {
        unsigned k;
        int out = 0;
        dst->vals[0] = (i64*)getmem(0, n * 8);
        dst->cnts[0] = (i64*)getmem(0, n * 8);
        for (k = 0; k < n; k++) {
            int v = (int)src->vals[0][k];
            if (isSigned) {
                if (lo > v)
                    continue;
                if (hi < v)
                    break;
            } else {
                if ((unsigned)lo > (unsigned)v)
                    continue;
                if ((unsigned)v > (unsigned)hi)
                    break;
            }
            if (src->cnts[0][k] != 0) {
                dst->vals[0][out] = (i64)(v - lo);
                dst->cnts[0][out] = src->cnts[0][k];
                out++;
            }
        }
        dst->nvals[0] = out;
    }
}

/* 0x10cbc950 PogoSwAdjustBinarySplit  regs: c eax; cuts the case chain at c and rebases the counts of both halves */
void __fastcall PogoSwAdjustBinarySplit(struct casenode_st* c)
{
    CASENODE* p = c->next;
    CASENODE* q;
    i64 sub;
    if (p != 0)
        p->prev = 0;
    c->prev->next = 0;
    sub = c->after + c->count;
    for (q = c->prev; q != 0; q = q->prev) {
        q->after -= sub;
        q->afterND -= c->afterND;
    }
    sub = c->before + c->count;
    for (; p != 0; p = p->next)
        p->before -= sub;
}

/* 0x10cbc9c0 PogoLowerValueProbes  regs: f eax */
void __fastcall PogoLowerValueProbes(FUNC* f)
{
    TUPLE* t;
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = T_NEXT(t)) {
        struct tagPROBEINFO* pi;
        TUPLE* l;
        int k;
        if ((T_IFL(t) & 1) == 0 || (pi = (struct tagPROBEINFO*)T_INFO(t)) == 0 || pi->type != 0x14
            || T_KIND(t) == 0x14 || T_OPC(t) - 0x2ad >= 3)
            continue;
        // a power-of-two constant operand is not worth profiling (division/modulo by constants)
        if (T_OPC(t) == 0x2a7) {
            TUPLE* s = T_SRC(t);
            if (T_KIND(s) == 7) {
                i64 v = ATI64(s, 0x18);
                if (v == 0 || (v > 0 && (v & (v - 1)) == 0))
                    continue;
            }
        }
        {
            TUPLE* s = T_SRC(t);
            if (T_KIND(s) == 7) {
                i64 v = ATI64(s, 0x18);
                if (v == 0 || (v > 0 && (v & (v - 1)) == 0))
                    continue;
            }
        }
        // memory/symbol operands are first assigned to temporaries
        for (l = T_SRC(t); l != 0;) {
            unsigned kb = 1u << T_KIND(l);
            TUPLE* nx;
            if (((kb & 6) != 0 && ATP(T_LSYM(l), 0x14) != 0) || (nx = T_NEXT(l), (kb & 0x60) != 0)) {
                TY ty = T_TYPE(l);
                SYM* tmp = SymMakeTmpReg(ty);
                TUPLE* v = TupAlloc(2);
                TUPLE* as;
                T_OPC(v) = OPC_LOCAL;
                T_TYPE(v) = ty;
                T_LSYM(v) = tmp;
                as = TupMakeUnary(OPC_ASSIGN, T_TYPE(l), v, l, TupInsertBefore, t);
                TupReplaceSrc(t, l, T_DST(as));
                l = T_SRC(t);
            } else {
                l = nx;
            }
        }
        k = -1;
        for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
            k++;
            if ((((1u << T_KIND(l)) & 0x380) == 0) && (T_LFL(l) & 0x20) == 0) {
                TUPLE* probe = TupMakeProbe(10);
                int kind;
                AT32(T_INFO(probe), 8) = pi->id + k;
                switch (T_OPC(t) - 0x2a7) {
                case 0: kind = 8; break;            // 0x2a7
                case 6: kind = 5; break;            // 0x2ad
                case 7: kind = 6; break;            // 0x2ae
                case 8: kind = 7; break;            // 0x2af
                default: kind = 7; break;
                }
                AT32(T_INFO(probe), 0x18) = kind;
                TupAppendSrc(probe, l);
                LinkBefore(t, probe);
            }
        }
    }
}

/* 0x10cbcbe0 PogoExpandValueProbes  regs: f eax */
void __fastcall PogoExpandValueProbes(FUNC* f)
{
    POGOVALUEPROBE* vp;
    PogoSwExpandSwitches(f);
    vp = (POGOVALUEPROBE*)PogoValueProbes;
    if (PogoFlag == 2) {
        POGOVALUEPROBE* p = vp;
        while (p != 0 && p->isSwitch != 0)
            p = p->next;
        if (p != 0) {
            SduUnnestTrees(f);
            for (; vp != 0; vp = vp->next) {
                if (vp->isSwitch == 0) {
                    if (T_KIND(vp->tup) == 0x0f)
                        PogoAnalyzeVCallProbe(f, vp->tup);
                    else
                        PogoAnalyzeValueProbe(f, vp->tup);
                }
            }
        }
        PogoValueProbes = 0;
    }
}

/* 0x10cbcc60 PogoAnalyzeValueProbe  regs: f stack, t stack; picks the dominant value of the probe and stores it in t's record */
void __fastcall PogoAnalyzeValueProbe(FUNC* f, TUPLE* t)
{
    struct tagPROBEINFO* pi = (struct tagPROBEINFO*)T_INFO(t);
    i64 bestCnt;
    unsigned bestSet, bestIdx;
    int bestSetV = 0, bestIdxV = 0;

    T_INFO(t) = 0;
    if (Speed == 0)
        return;
    bestCnt = 0;
    if (T_OPC(t) != 0x2a7) {
        unsigned k;
        for (k = 0; k < pi->nvals[0]; k++) {
            if (pi->vals[0][k] == 0) {
                bestCnt = pi->cnts[0][k];
                bestSetV = 0;
                bestIdxV = k;
                break;
            }
        }
        for (k = 0; k < pi->nvals[1]; k++) {
            i64 v = pi->vals[1][k];
            if (v != 0x7fffffff && v != 0) {
                i64 c = pi->cnts[1][k];
                if (c > bestCnt) {
                    bestSetV = 1;
                    bestIdxV = k;
                    bestCnt = c;
                }
            }
        }
    } else {
        unsigned s;
        for (s = 0; s < 2; s++) {
            unsigned k;
            for (k = 0; k < pi->nvals[s]; k++) {
                i64 v = pi->vals[s][k];
                if ((v != 0x7fffffff) &&
                    (v == 0 || (v > 0 && (v & (v - 1)) == 0))) {
                    i64 c = pi->cnts[s][k];
                    if (c > bestCnt) {
                        bestSetV = s;
                        bestIdxV = k;
                        bestCnt = c;
                    }
                }
            }
        }
    }
    if (bestCnt != 0) {
        i64 ratio = bestCnt * 100000000 / pi->total[bestSetV];
        if (ratio != 0 && ratio * 100 / 100000000 > 0x21) {
            pi->u28.best.bestSet = bestSetV;
            pi->u28.best.bestIdx = bestIdxV;
            pi->w30 = ratio;
            T_INFO(t) = pi;
        }
    }
}

/* 0x10cbce80 PogoOptimizeValueProbes  regs: f stack */
void __fastcall PogoOptimizeValueProbes(FUNC* f)
{
    BLOCK* b0 = (BLOCK*)f->fg->g.first;
    TUPLE* t = b0->first;
    i64 freq = *(i64*)((char*)b0 + 0x190);
    int changed = 0;
    if (t == 0)
        return;
    do {
        struct tagPROBEINFO* pi;
        if (T_KIND(t) == 0x1a && ATP(t, 0x20) != 0)
            freq = *(i64*)((char*)ATP(t, 0x20) + 0x190);    // TK_BLOCK tuple +0x20 is its BLOCK; +0x190 its count
        if ((T_IFL(t) & 1) != 0 && (pi = (struct tagPROBEINFO*)T_INFO(t)) != 0 && pi->type == 0x14
            && T_KIND(t) != 0x14 && T_OPC(t) - 0x2ad < 3) {
            i64 cnt;
            T_INFO(t) = 0;
            cnt = pi->w30 * freq / 10000000;
            cnt = (cnt + 5) / 10;
            if (Speed != 0 && cnt >= *(i64*)((char*)PogoDbHdr + 0x48) / 0x32) {
                int set = pi->u28.best.bestSet;
                i64 value = pi->vals[set][pi->u28.best.bestIdx];
                PogoInsertValueCheck(f, t, pi, set, value, cnt, freq);
                changed = 1;
            }
        }
        t = T_NEXT(t);
    } while (t != 0);
    if (changed) {
        BLOCK* b;
        int n;
        PogoDontAnnotateFG = 1;
        FgBuildFlowGraph(f);
        FgThreadDFOAndFreeDeadCode(f);
        n = 0;
        for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
            b->number = n++;
        FgBlockCount = n;
        FgFindDominatorsGraph(f->fg);
        LgBuildLoopGraph(f, 0);
        PogoDontAnnotateFG = 0;
        PogoCountCheckFailed = 0;
        if (PogoHaveCounts != 0) {
            if (PogoFirstAnnotation != 0)
                FIntrinsicBranchRedirection = 0;
            PogoFgAnnotationPropagation(f);
        }
        if (n > 0x7ffffffe) {
            MultiByteToWideChar(0xfde9, 0, *(const char**)((char*)f->entry + 4), -1, Tmp_wbufname, 0x1020);
            fatal(0x35, Tmp_wbufname);
        }
    }
}

/* 0x10cbd080 PogoInsertValueCheck  regs: f stack, t stack, srcIdx, value, hits, total on the stack */
void __fastcall PogoInsertValueCheck(FUNC* f, TUPLE* t, struct tagPROBEINFO* pi, unsigned srcIdx, i64 value, i64 hits, i64 total)
{
    TUPLE* operand;
    TUPLE* kc;
    TUPLE* lab;
    TUPLE* cmp;
    TUPLE* br;
    TUPLE* copy;
    TUPLE* after;
    TUPLE* g;
    TUPLE* l;
    TY ty;

    operand = (srcIdx == 0) ? T_SRC(t) : *(TUPLE**)T_SRC(t);
    ty = T_TYPE(operand);
    kc = TupAlloc(7);
    T_OPC(kc) = OPC_ICONST;
    T_TYPE(kc) = ty;
    ATI64(kc, 0x18) = TupFixIval(value, ty);
    if (T_KIND(operand) == 7)
        return;
    // the destination's definition must not stay single-use (SDSU -> SDMU)
    if ((((1u << (T_KIND(T_DST(t)) & 0x1f)) & 6) != 0) && ATP(T_LSYM(T_DST(t)), 0x14) != 0) {
        TUPLE* root = SduTreeRoot(t);
        TUPLE* top = (TUPLE*)SduTreeTop(root);
        TupChangeSDSUtoSDMU(root);
        SduMoveTreeAfter(top, t);
    }
    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        if (((1u << (T_KIND(l) & 0x1f)) & 6) != 0 && ATP(T_LSYM(l), 0x14) != 0)
            TupChangeSDSUtoSDMU(l);
    }
    if (T_LINE(t) != 0) {
        LineOffset = T_LINE(t);
        LineNumber = f->baseLine + LineOffset;
    }
    {
        SSR_LABEL* nl = newlabel();
        // inline TupAlloc(0x1b): kind-size 0x38 free-list pool (as in the original)
        lab = TupSizeFreeList[0x38];
        if (lab != 0) {
            TupSizeFreeList[0x38] = lab->u.h.next;
            memset(lab, 0, 0x38);
        } else if ((lab = TupSizeFreeList[0x3c]) != 0) {
            TupSizeFreeList[0x3c] = lab->u.h.next;
            memset(lab, 0, 0x38);
        } else {
            lab = (TUPLE*)getmem(0, 0x38);
        }
        T_KIND(lab) = 0x1b;
        T_OPC(lab) = OPC_LABEL;
        AT32(lab, 0x24) = (unsigned)nl;
        ATP(nl, 0x33) = lab;
        T_LINE(lab) = 0;
        LinkBefore(t, lab);
    }
    // the first instruction after t (or the first label) is where the unprobed copy goes
    for (after = T_NEXT(t); after != 0; after = T_NEXT(after)) {
        if ((T_IFL(after) & 1) != 0 || T_KIND(after) == 0x1b)
            break;
    }
    g = after;
    if (T_KIND(after) != 0x1b) {
        SSR_LABEL* nl = newlabel();
        after = TupAlloc(0x1b);
        AT32(after, 0x24) = (unsigned)nl;
        T_OPC(after) = OPC_LABEL;
        ATP(nl, 0x33) = after;
        T_LINE(after) = 0;
        T_NEXT(after) = T_NEXT(t);
        T_NEXT(t) = after;
        g = T_NEXT(after);
        T_PREV(after) = t;
        T_PREV(g) = after;
        g = after;
    }
    cmp = TupMakeTmpCompare(OPC_CMP, T_TYPE(operand), operand, kc, TupInsertBefore, lab);
    br = TupMakeBranch(OPC_BRANCH, 2, g, T_DST(cmp), cmp, TupInsertAfter, cmp);
    PogoAnnotateValueBranch(br, total - hits, hits);
    // the specialised copy of t goes after the branch with the operand replaced by the constant
    copy = TupCopy(t);
    T_INFO(copy) = 0;
    LinkAfter(br, copy);
    TupReplaceSrc(copy, (srcIdx == 0) ? T_SRC(copy) : *(TUPLE**)T_SRC(copy), kc);
    if (T_OPC(t) == 0x2af) {
        TUPLE* c2;
        T_OPC(copy) = 0x2ad;
        c2 = TupCopy(copy);
        LinkAfter(copy, c2);
        TupRemoveDst(copy, *(TUPLE**)T_DST(copy));
        OptInstrExpr(copy);
        T_OPC(T_NEXT(copy)) = 0x2ae;
        TupRemoveDst(T_NEXT(copy), T_DST(T_NEXT(copy)));
        TupReplaceSrc(T_NEXT(copy), (srcIdx == 0) ? T_SRC(T_NEXT(copy)) : *(TUPLE**)T_SRC(T_NEXT(copy)), kc);
    }
    OptInstrExpr(copy);
    // jump from the specialised copy over the generic one
    {
        TUPLE* jmp;
        TUPLE* tgt;
        // inline TupAlloc(0x12): kind-size 0x3c free-list pool
        jmp = TupSizeFreeList[0x3c];
        if (jmp != 0) {
            TupSizeFreeList[0x3c] = jmp->u.h.next;
            memset(jmp, 0, 0x3c);
        } else if ((jmp = TupSizeFreeList[0x40]) != 0) {
            TupSizeFreeList[0x40] = jmp->u.h.next;
            memset(jmp, 0, 0x3c);
        } else {
            jmp = (TUPLE*)getmem(0, 0x3c);
        }
        T_KIND(jmp) = 0x12;
        T_IFL(jmp) |= 1;
        AT8(jmp, 10) &= 0xf0;
        T_OPC(jmp) = OPC_GOTO;
        tgt = g;
        if (T_KIND(g) == 0x1b) {
            TUPLE* br1 = TupAlloc(0x1d);
            ATP(br1, 0xc) = jmp;
            if (T_SRC(g) == 0)
                T_SRC(g) = br1;
            else
                *(TUPLE**)ATP(T_SRC(g), 0x14) = br1;
            ATP(T_SRC(g), 0x14) = br1;
            AT32(ATP(g, 0x24), 0x3b)++;
            tgt = TupAlloc(4);
            T_OPC(tgt) = 0x284;
            ATP(tgt, 0x18) = ATP(g, 0x24);
        }
        tgt = MarkLeafShared(tgt);
        T_SRC(jmp) = tgt;
        TupAppendSrcInstrMemRefRegs(jmp);
        LinkAfter(copy, jmp);                       // placed after the specialised copy [I]
        T_LINE(jmp) = (unsigned short)LineOffset;
    }
    PogoWriteLog("OPT:\tAdded value check on %u of src %d for value %d (%I64d out of %I64d)\n",
                 LineNumber, srcIdx, (int)value, hits, total);
}

/* 0x10cbd4a0 PogoAnalyzeVCallProbe  regs: f stack, call stack */
void __fastcall PogoAnalyzeVCallProbe(FUNC* f, TUPLE* call)
{
    struct tagPROBEINFO* pi = (struct tagPROBEINFO*)T_INFO(call);
    struct tagPROBEINFO* vi = (struct tagPROBEINFO*)pi->cnts;      // +0x18: the value profile record [I]
    i64 total;
    int doneAny = 1;
    int slot;

    if (vi != 0 && (vi->type == 8 || vi->type == 9 || vi->type == 10 || vi->type == 0x14 || vi->type == 0x15)) {
        pi->vals = 0;                                      // +0x14/+0x18 cleared
        pi->cnts = 0;
        if (vi->nsets == 4)
            return;
        total = *vi->total;
        if (NoCodeGenPass == 0) {
            TUPLE* s = T_SRC(call);
            int ok = 0;
            unsigned char k = T_KIND(s);
            if (k == 6 || k == 2 || (k == 1 && AT8(T_LSYM(s), 4) == 3 && ATP(T_LSYM(s), 0x14) != 0))
                ok = 1;
            if (ok) {
                for (; s != 0; s = T_NEXT(s)) {
                    if (((1u << T_KIND(s)) & 6) != 0) {
                        TUPLE* st = (TUPLE*)ATP(T_LSYM(s), 0x14);
                        if (st != 0 && (T_OPC(st) == 0x2dc
                            || (T_TYPE(s) >> 12) == 6 || (T_TYPE(s) >> 12) == 7)) {
                            ok = 0;
                            break;
                        }
                    }
                }
            }
            if (ok) {
                unsigned k2;
                i64 rest = total;
                if (T_LINE(call) != 0) {
                    LineOffset = T_LINE(call);
                    LineNumber = f->baseLine + LineOffset;
                }
                PogoSwQuickSortCounts(vi, 0, (long)vi->nvals[0] - 1);
                doneAny = 1;
                for (k2 = 0; k2 < vi->nvals[0]; k2++) {
                    int v = (int)vi->vals[0][k2];
                    if (v != 0) {
                        struct tagSYMBOL* callee = (struct tagSYMBOL*)PogoGetVCallSymbol(v - 1);
                        if (callee != 0) {
                            i64 c = vi->cnts[0][k2];
                            if (*(i64*)((char*)PogoDbHdr + 0x48) / 0xf < c && (AT8(callee, 0x50) & 0x20) != 0) {
                                rest -= c;
                                FPogoVCallSpeculation = 1;
                                PogoInsertVCallCheck(call, pi, callee, c, rest, doneAny);
                                doneAny = 0;
                                PogoWriteLog("OPT:\tAdded VCall check on line %u for '%s' (%I64d out of %I64d; %d instrs)\n",
                                             LineNumber, (char*)ATP(callee, 4), c, total, AT32(ATP(callee, 0x88), 0x8e));
                            }
                        }
                    }
                }
                if (doneAny == 0)
                    return;
            }
        }
    }
    {
        // no check was inserted: the counts are still recorded in the call site's table
        struct tagPROBEINFO* p2 = (struct tagPROBEINFO*)T_INFO(call);
        CALLSITE* cs = p2->cs;
        int ix = p2->id + 1 + (int)AT8(p2, 0x48) * 2;
        unsigned* cnt32 = (unsigned*)cs->counts;
        PogoCurCallSite = cs;
        if (cnt32[ix * 2 + 1] == 0xffffffffu && cnt32[ix * 2] == 0xffffffffu
            || ((AT8(p2, 0x4a) & 0x10) != 0 && (unsigned)(AT32(p2, 0x40) & AT32(p2, 0x44)) == 0xffffffffu))
            PogoCountCheckFailed = 1;
        slot = pi->id + (int)AT8(pi, 0x48) * 2;
        cs->ids[slot] |= 0x20000000;
        cs->counts[slot] = total;
    }
}

/* 0x10cbd750 PogoInsertVCallCheck  regs: call stack, pi stack, callee/hits/rest/first on the stack */
// inlined TupAlloc for the 32-byte leaf kinds (orig's size-0x20 pool: pop + explicit zero dwords + getmem)
static __forceinline TUPLE* PivcAlloc20(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[0x20];
    if (t != 0) {
        TupSizeFreeList[0x20] = t->u.h.next;
        AT32(t,0)=AT32(t,4)=AT32(t,8)=AT32(t,0xc)=0;
        AT32(t,0x10)=AT32(t,0x14)=AT32(t,0x18)=AT32(t,0x1c)=0;
    } else if ((t=TupSizeFreeList[0x24]) != 0) {
        TupSizeFreeList[0x24] = t->u.h.next;
        AT32(t,0)=AT32(t,4)=AT32(t,8)=AT32(t,0xc)=0;
        AT32(t,0x10)=AT32(t,0x14)=AT32(t,0x18)=AT32(t,0x1c)=0;
    } else {
        t = (TUPLE*)getmem(0, 0x20);
    }
    T_KIND(t) = kind;
    return t;
}
void __fastcall PogoInsertVCallCheck(TUPLE* call, struct tagPROBEINFO* pi, struct tagSYMBOL* callee, i64 hits, i64 rest, int first)
{
    TUPLE* target = T_SRC(call);        // the call target operand
    TY ty;
    TUPLE* before;                      // local_20: where the check code goes
    TUPLE* done;                        // local_18: label after the call
    TUPLE* res = 0;                     // local_24: temporary holding the result
    TUPLE* oldDst = 0;                  // local_10: the call's original destination
    unsigned dty = 0;                   // local_1c
    TUPLE* cmp;
    TUPLE* addr;
    TUPLE* lab;                         // local_14: label of the generic call
    TUPLE* direct;                      // puVar8: the speculated direct call
    TUPLE* l;
    TUPLE* dstLeaf;

    TupUnlinkSrc(call, target);
    ty = T_TYPE(target);
    if (first == 0) {
        TUPLE** top = SduTreeTop(call);
        before = *top;
        for (done = T_NEXT(call); done != 0 && T_KIND(done) != 0x1b; done = T_NEXT(done))
            ;
    } else {
        SSR_LABEL* nl = newlabel();
        TUPLE* tmpv;
        before = call;
        done = TupAlloc(0x1b);
        T_OPC(done) = OPC_LABEL;
        AT32(done, 0x24) = (unsigned)nl;
        ATP(nl, 0x33) = done;
        T_LINE(done) = 0;
        for (l = T_SRC(call); l != 0; l = T_NEXT(l)) {
            if (((1u << (T_KIND(l) & 0x1f)) & 6) != 0 && ATP(T_LSYM(l), 0x14) != 0) {
                TUPLE* def = (TUPLE*)ATP(T_LSYM(l), 0x14);
                TupChangeSDSUtoSDMU(def);
                if (T_OPC(def) == 0x28a) {
                    T_OPC(def) = OPC_ASSIGN;
                } else {
                    T_OPC(def) = OPC_MBASSIGN2;
                    SymPromoteTmpvar(T_LSYM(T_DST(def)), 0);
                }
            }
        }
        // inline TupAlloc(2): kind-size 0x20 pool, explicit zeroing (as in the original)
        tmpv = TupSizeFreeList[0x20];
        if (tmpv != 0) {
            TupSizeFreeList[0x20] = tmpv->u.h.next;
            AT32(tmpv, 0) = AT32(tmpv, 4) = AT32(tmpv, 8) = AT32(tmpv, 0xc) = 0;
            AT32(tmpv, 0x10) = AT32(tmpv, 0x14) = AT32(tmpv, 0x18) = AT32(tmpv, 0x1c) = 0;
        } else if ((tmpv = TupSizeFreeList[0x24]) != 0) {
            TupSizeFreeList[0x24] = tmpv->u.h.next;
            AT32(tmpv, 0) = AT32(tmpv, 4) = AT32(tmpv, 8) = AT32(tmpv, 0xc) = 0;
            AT32(tmpv, 0x10) = AT32(tmpv, 0x14) = AT32(tmpv, 0x18) = AT32(tmpv, 0x1c) = 0;
        } else {
            tmpv = (TUPLE*)getmem(0, 0x20);
        }
        T_KIND(tmpv) = 2;
        T_OPC(tmpv) = OPC_LOCAL;
        T_TYPE(tmpv) = ty;
        ATP(tmpv, 0x18) = SymMakeTmpReg(ty);
        target = T_DST(TupMakeUnary(OPC_ASSIGN, ty, tmpv, target, TupInsertBefore, call));
    }
    dstLeaf = T_DST(call);
    if (dstLeaf != 0) {
        if ((((1u << (T_KIND(dstLeaf) & 0x1f)) & 6) == 0) || ATP(T_LSYM(dstLeaf), 0x14) == 0) {
            dty = T_TYPE(dstLeaf);
            TupUnlinkDst(call, dstLeaf);
            res = dstLeaf;
        } else {
            TupUnlinkDst(call, dstLeaf);
            oldDst = dstLeaf;
            if (first == 0) {
                dty = T_TYPE(T_DST(T_NEXT(call)));
                res = T_DST(T_NEXT(call));
            } else {
                TUPLE* tv;
                dty = T_TYPE(dstLeaf);
                tv = PivcAlloc20(2);
                T_TYPE(tv) = (TY)dty;
                T_OPC(tv) = OPC_LOCAL;
                ATP(tv, 0x18) = SymMakeTmpReg((TY)dty);
                res = tv;
            }
        }
    }
    // the comparison of the target pointer against the speculated callee's address
    addr = PivcAlloc20(4);
    T_OPC(addr) = 0x283;
    T_TYPE(addr) = TyPtrType;
    ATP(addr, 0x18) = callee;
    cmp = TupMakeTmpCompare(OPC_CMP, ty, target, addr, TupInsertBefore, before);
    {
        SSR_LABEL* nl = newlabel();
        // inline TupAlloc(0x1b): size-0x38 pool
        lab = TupSizeFreeList[0x38];
        if (lab != 0) {
            TupSizeFreeList[0x38] = lab->u.h.next;
            memset(lab, 0, 0x38);
        } else if ((lab = TupSizeFreeList[0x3c]) != 0) {
            TupSizeFreeList[0x3c] = lab->u.h.next;
            memset(lab, 0, 0x38);
        } else {
            lab = (TUPLE*)getmem(0, 0x38);
        }
        T_KIND(lab) = 0x1b;
        T_OPC(lab) = OPC_LABEL;
        AT32(lab, 0x24) = (unsigned)nl;
        ATP(nl, 0x33) = lab;
        T_LINE(lab) = 0;
    }
    {
        TUPLE* br = TupMakeBranch(OPC_BRANCH, 2, lab, T_DST(cmp), cmp, TupInsertBefore, before);
        PogoAnnotateValueBranch(br, rest, hits);
    }
    AT32(call, 0x20) = 0;
    direct = TupCopy(call);
    if (PogoShouldSpeculativeInline((CGNODE*)ATP(callee, 0x88), hits) != 0) {
        struct tagPROBEINFO* ci = NewInfo(0x12);
        T_INFO(direct) = ci;
        AT8(ci, 0x4a) |= 2;
        *(i64*)((char*)ci + 0x40) = hits;
        ci->nvals = (unsigned*)AT32(pi, 0x10);
    }
    addr = MarkLeafShared(addr);
    T_NEXT(addr) = T_SRC(direct);
    T_SRC(direct) = addr;
    LinkBefore(before, direct);
    // every pointer-type source of the direct call that is still the old leaf is re-read from a temporary
    for (l = T_NEXT(T_SRC(direct)); ; ) {
        TUPLE* nx;
        unsigned kb;
        TUPLE* tmp;
        if (l == 0) {
            if (res != 0) {
                SYM* rs = SymMakeTmpReg((TY)dty);
                TUPLE* rl = PivcAlloc20(1);
                T_OPC(rl) = OPC_REG;
                T_TYPE(rl) = (TY)dty;
                ATP(rl, 0x18) = rs;
                ATP(rl, 0x1c) = rs;
                TupAppendDst(direct, rl);
                ATP(ATP(T_DST(direct), 0x18), 0x14) = direct;
                if ((dty >> 12) == 6 || (dty >> 12) == 7) {
                    TUPLE* sz = PivcAlloc20(7);
                    ATP(sz, 0x18) = (void*)(T_TYPE(res) & 0xfff);
                    T_OPC(sz) = OPC_ICONST;
                    T_TYPE(sz) = 0x1004;
                    ATP(sz, 0x1c) = 0;
                    TupMakeMbUnary(OPC_MBASSIGN2, (TY)dty, res, T_DST(direct), sz, TupInsertBefore, before);
                } else {
                    TupMakeUnary(OPC_ASSIGN, (TY)dty, res, T_DST(direct), TupInsertBefore, before);
                }
            }
            break;
        }
        nx = T_NEXT(l);
        kb = 1u << (T_KIND(l) & 0x1f) & 6;
        if (kb != 0 && AT8(T_LSYM(l), 4) == 3) {
            goto temp;
        }
        if (kb != 0 && **(void***)ATP(T_LSYM(l), 8) != 0) {
            void* s0 = **(void***)ATP(T_LSYM(l), 8);
            if (AT8(s0, 0x30) == 1 && (AT32(s0, 0x37) & 0x1c000) == 0x4000 && AT32(s0, 4) == 0)
                goto temp;
        }
        l = nx;
        continue;
temp:
        {
            TY lty = T_TYPE(l);
            TUPLE* src = l;
            if (ATP(T_LSYM(l), 0x14) != 0)
                src = *(TUPLE**)((char*)ATP(T_LSYM(l), 0x14) + 0x28);
            if ((lty >> 12) != 6 && (lty >> 12) != 7) {
                SYM* ts = SymMakeTmpReg(lty);
                TUPLE* tl = PivcAlloc20(1);
                T_LSYM(tl) = ts;
                ATP(tl, 0x1c) = ts;
                T_OPC(tl) = OPC_REG;
                T_TYPE(tl) = lty;
                tmp = TupMakeUnary(OPC_ASSIGN, lty, tl, src, TupInsertBefore, direct);
                ATP(T_LSYM(tl), 0x14) = tmp;
            } else {
                TUPLE* sz = PivcAlloc20(7);
                SYM* ts;
                TUPLE* tl;
                ATP(sz, 0x18) = (void*)(lty & 0xfff);
                T_OPC(sz) = OPC_ICONST;
                T_TYPE(sz) = 0x1004;
                ATP(sz, 0x1c) = 0;
                ts = SymMakeTmpReg(lty);
                tl = PivcAlloc20(1);
                T_OPC(tl) = OPC_REG;
                T_TYPE(tl) = lty;
                ATP(tl, 0x18) = ts;
                ATP(tl, 0x1c) = ts;
                tmp = TupMakeMbUnary(OPC_MBASSIGN, lty, tl, src, sz, TupInsertBefore, direct);
                ATP(T_LSYM(T_DST(tmp)), 0x14) = tmp;
            }
            TupReplaceSrc(call, l, T_DST(tmp));
        }
        l = nx;
    }
    {
        // the jump around the generic call to the label after it
        TUPLE* jmp;
        TUPLE* tgt = done;
        // inline TupAlloc(0x12): size-0x3c pool
        jmp = TupSizeFreeList[0x3c];
        if (jmp != 0) {
            TupSizeFreeList[0x3c] = jmp->u.h.next;
            memset(jmp, 0, 0x3c);
        } else if ((jmp = TupSizeFreeList[0x40]) != 0) {
            TupSizeFreeList[0x40] = jmp->u.h.next;
            memset(jmp, 0, 0x3c);
        } else {
            jmp = (TUPLE*)getmem(0, 0x3c);
        }
        T_KIND(jmp) = 0x12;
        T_IFL(jmp) |= 1;
        AT8(jmp, 10) &= 0xf0;
        T_OPC(jmp) = OPC_GOTO;
        if (T_KIND(done) == 0x1b) {
            TUPLE* br1;
            // inline TupAlloc(0x1d): size-0x18 pool
            br1 = TupSizeFreeList[0x18];
            if (br1 != 0) {
                TupSizeFreeList[0x18] = br1->u.h.next;
                memset(br1, 0, 0x18);
            } else if ((br1 = TupSizeFreeList[0x1c]) != 0) {
                TupSizeFreeList[0x1c] = br1->u.h.next;
                memset(br1, 0, 0x18);
            } else {
                br1 = (TUPLE*)getmem(0, 0x18);
            }
            T_KIND(br1) = 0x1d;
            ATP(br1, 0xc) = jmp;
            if (T_SRC(done) == 0)
                T_SRC(done) = br1;
            else
                *(TUPLE**)ATP(T_SRC(done), 0x14) = br1;
            ATP(T_SRC(done), 0x14) = br1;
            AT32(ATP(done, 0x24), 0x3b)++;
            tgt = PivcAlloc20(4);
            T_OPC(tgt) = 0x284;
            ATP(tgt, 0x18) = ATP(done, 0x24);
        }
        tgt = MarkLeafShared(tgt);
        T_SRC(jmp) = tgt;
        TupAppendSrcInstrMemRefRegs(jmp);
        LinkBefore(before, jmp);
        T_LINE(jmp) = (unsigned short)LineOffset;
    }
    LinkBefore(before, lab);
    if (first != 0)
        LinkAfter(before, done);
    target = MarkLeafShared(target);
    T_NEXT(target) = T_SRC(call);
    T_SRC(call) = target;
    if (first == 0) {
        if (oldDst != 0)
            TupAppendDst(call, oldDst);
        return;
    }
    // first check on this call: the generic call writes a fresh temporary that is copied back to the old destination
    if (res != 0) {
        TY rty = (TY)dty;
        SYM* ts = SymAlloc(3);
        unsigned size = rty & 0xfff;
        unsigned v;
        char lg = 0;
        TUPLE* rl;
        TUPLE* cp;
        AT16(ts, 0x10) = rty;
        AT32(ts, 0x20) = size;
        AT8(ts, 4) = 3;
        ATP(ts, 8) = ts;
        if (size == 0) {
            v = 4;
            do { lg++; v >>= 1; } while (v != 0);
        } else {
            v = size * 2 - 1;
            lg = 0;
            while (v >>= 1, v != 0)
                lg++;
        }
        lg++;
        if (((rty >> 12) == 6 || (rty >> 12) == 7) && (i64)size > 8) {
            char c = 0;
            v = 4;
            do { lg = c; v >>= 1; c = lg + 1; } while (v != 0);
            lg += 2;
        }
        AT8(ts, 0x2c) = lg;
        rl = PivcAlloc20(1);
        T_OPC(rl) = OPC_REG;
        T_TYPE(rl) = rty;
        ATP(rl, 0x18) = ts;
        ATP(rl, 0x1c) = ts;
        TupAppendDst(call, rl);
        ATP(ATP(T_DST(call), 0x18), 0x14) = call;
        if ((rty >> 12) == 6 || (rty >> 12) == 7) {
            TUPLE* sz = PivcAlloc20(7);
            ATP(sz, 0x18) = (void*)(T_TYPE(res) & 0xfff);
            ATP(sz, 0x1c) = 0;
            T_OPC(sz) = OPC_ICONST;
            T_TYPE(sz) = 0x1004;
            TupMakeMbUnary(OPC_MBASSIGN2, rty, T_DST(call), res, sz, TupInsertAfter, before);
        } else {
            TupMakeUnary(OPC_ASSIGN, rty, T_DST(call), res, TupInsertAfter, before);
        }
    }
    if (oldDst == 0)
        return;
    {
        TUPLE* cp;
        TUPLE* sym = (TUPLE*)ATP(oldDst, 0x18);
        TY rty = (TY)dty;
        if ((rty >> 12) != 6 && (rty >> 12) != 7) {
            cp = TupMakeUnary(OPC_ASSIGN, rty, res, res, TupInsertAfter, done);
        } else {
            TUPLE* sz = PivcAlloc20(7);
            ATP(sz, 0x18) = (void*)(T_TYPE(res) & 0xfff);
            ATP(sz, 0x1c) = 0;
            T_OPC(sz) = OPC_ICONST;
            T_TYPE(sz) = 0x1004;
            cp = TupMakeMbUnary(OPC_MBASSIGN2, rty, res, res, sz, TupInsertAfter, done);
        }
        // every other leaf of the symbol's tree is repointed at the copy
        {
            void* tree = ATP(sym, 8);
            void* it;
            for (it = tree;; it = ATP(it, 0xc)) {
                if (it == 0) {
                    SduMoveExpr(SduTreeRoot(cp));
                    return;
                }
                if (it == sym
                    || (AT32(it, 0x24) < AT32(sym, 0x20) + AT32(sym, 0x24) && AT32(sym, 0x24) < AT32(it, 0x20) + AT32(it, 0x24)))
                    ATP(it, 0x14) = cp;
            }
        }
    }
}
