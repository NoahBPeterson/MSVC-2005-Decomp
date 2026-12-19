// c2.dll pogocg.obj (F:\SP\vctools\compiler\utc\src\P2\pogocg.c): the profile-guided optimization call graph. Built
// from the CGNODEs of cg.obj when /LTCG /GL is used with PGO: every function gets a "path space" (the number of
// distinct acyclic call paths that reach it), the instrumented build writes the graph to the .pgd, and the
// optimizing build reads it back to decide what is worth inlining and what must not be profiled.
// First draft (see pogocg.md): functions in original address order, each with its VA. Prototypes follow c2sigs
// pogocg; c2 gave most of them custom register conventions (noted where read).
#include "c2.h"
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313)
#define ICE_FILE C2_SRCDIR L"pogocg.c"

// ---- il.h: raw field access for fields il.h does not name yet ----
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATI(p, o)   (*(int*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))

// ---- il.h: SSR_FUNC +0x90 / +0xac / +0xb0 (c2's PGO fields; past the 0xa0 il.h names) ----
#define F_NCALLERS(s)   ATI(s, 0x90)    // 0x90 number of call sites that reach this function [I]
#define F_TWIN(s)       ATP(s, 0xac)    // 0xac the duplicated (thunk/instantiated) twin symbol
#define F_PFLAGS(s)     AT32(s, 0xb0)   // 0xb0 PGO flags, PGF_*
#define PGF_LIVE        0x001           // [I]
#define PGF_DUP         0x008           // created by PogoCgDuplicateInternalSymbol
#define PGF_THUNKTARGET 0x010           // the symbol a thunk forwards to
#define PGF_ALWAYSINL   0x020           // always inline: linear flow, no probes (with PGF_NOPROFILE 0x80 and 0x100)
#define PGF_REDIRECTOR  0x040           // tiny function that only forwards
#define PGF_NOPROFILE   0x080           // never instrument
#define PGF_NOINLINE    0x100           // never inline
#define PGF_HASTHUNK    0x400           // got a thunk for intermodule calls
#define PGF_SKIP        0x800           // not part of the PGO call graph (PogoCgPrePassNoLTCG skips it)
#define PGF_OFF         0x980           // PGF_SKIP | PGF_NOINLINE | PGF_NOPROFILE: "not profiled"
// SSR_FUNC.attr bits (SSR.attr): 0x400 dllimport, 0x4000 has a body; bits 5-8 (0x1e0) 0x60 referenced, 0x80 declared, 0xa0 defined [I]
// SSR_FUNC.flags (+0x20): 0x20 -Gy, 0x40, 0x80, 0x400 naked, 0x1000, 0x2000 not code generated under _NoCodeGenPass, 0x400000

// ---- il.h: CGNODE PGO fields (offsets into the packed 0xb7-byte node; il.h only names to 0x7e) ----
#define CG_FLAGS(n)     AT32(n, 0xb3)   // 0x10 paths done, 0x20 paths in progress, 0x1000 hidden-linkage definition,
                                        // 0x2000 start path from .pgd, 0x4000 checksum matches the .pgd, 0x10000 too many
                                        // paths, 0x20000 not profiled, 0x40000 function changed since the .pgd was made
#define CGF_PATHSDONE   0x10
#define CGF_PATHSBUSY   0x20
#define CGF_TOOMANY     0x10000
#define CGF_NOTPROFILED 0x20000
#define CG_PATHNODE(n)  ATP(n, 0x48)    // 0x48 this function's PGEDGE in the root node's callee list
#define CG_VIRTCALLEES(n) ATP(n, 0x4c)  // 0x4c virtual callee list (PogoCgBottomUpVirtualCallees)
#define CG_INFO(n)      ATP(n, 0x5c)   // 0x5c getmem(0x13, 0x76): per-function PGO info (symbol table at +0x38, count at +0x18)
#define CG_SET68(n)     ATP(n, 0x68)   // 0x68 SBV of
#define CG_ORDER(n)     AT32(n, 0x7e)   // 0x7e position in the .pgd function order (PogoCgInitOrderList)
#define CG_PATHCOUNT(n) AT32(n, 0x82)   // 0x82 number of call paths through the function
#define CG_STARTOPT(n)  AT32(n, 0x86)   // 0x86 start path value (optimized build)
#define CG_STARTINST(n) AT32(n, 0x8a)   // 0x8a start path value (instrumented build)
#define CG_NINSTR(n)    ATI(n, 0x8e)    // 0x8e instruction count (PogoCgExamineFunc)
#define CG_NPARAMS(n)   AT32(n, 0x92)   // 0x92 parameter count + 1
#define CG_INLBENEFIT(n) AT32(n, 0x96)  // 0x96 number of inlinable callee sites that matter (PogoCgInlBenefit)
#define CG_LIVE(n)      AT32(n, 0x9a)   // 0x9a static instrumented live count from the .pgd
#define CG_ORDERIDX(n)  AT32(n, 0x9e)   // 0x9e cleared at the end of PogoCgInitOrderList
#define CG_INDEX(n)     AT32(n, 0xa2)   // 0xa2 node number written to the .pgd
#define CG_PROBEFLAV(n) AT16(n, 0xa6)   // 0xa6 probe flavour (index into PogoProbeFlavorNames)

// ---- other modules ----

// tuple access (il.h TUPHDR/INSTRHDR): next +0, opcode +4, kind byte +8, flag byte +9 (bit0: real instruction), first operand +0x28,
// intrinsic number +0x30
#define T_NEXT(t)       (*(TUPLE**)(t))
#define T_OPCODE(t)     AT32(t, 4)
#define T_KIND(t)       AT8(t, 8)
#define T_ISINSTR(t)    (AT8(t, 9) & 1)
#define T_OPND0(t)      ((TUPLE*)ATP(t, 0x28))
#define T_INTRIN(t)     AT16(t, 0x30)
// the tuple after a block's TK_BLOCK head
#define BLK_FIRSTTUP(b) T_NEXT(((BLOCK*)(b))->first)

// ---- this module (declared once here until a header is made) ----

/* ---- the code ---- */

// 10c9fc70 PogoCgDontProfile regs: s eax
__declspec(noinline) void __fastcall PogoCgDontProfile(SSR_FUNC* s)
{
    F_PFLAGS(s) |= PGF_OFF;
    if (PogoFlag == 2)
        PogoFlag = 0;
}

// 10c9fc90 PogoCgInitCallGraph: give every function a CGNODE and decide which ones PGO may profile / inline
void __fastcall PogoCgInitCallGraph(void)
{
    SSR_FUNC* s;
    MODULE* m;

    PogoCgAddImportEntries();
    if (Ltcg) {
        m = ModListHead;
        if (PogoMasterFlag == 1) {
            PGHIST hist = {0};

            hist.f[9] = 3;
            for (m = ModListHead; m; m = m->next) {
                Modulename = m->name;
                PogoDbSetLogicalModuleFromName(m->objName);
                PogoDbUpdateHistory(&hist, m->objName);
            }
            m = ModListHead;
        }
        for (; m; m = m->next) {
            Modulename = m->name;
            PogoModuleInit(m, 0);
        }
    }
    NoCodeGenPass = 1;
    EntryOrderList = 0;
    s = Eentry_list;
    do {
        CGNODE* cg;
        const char* msg;
        int notProfiled = 0, noInline = 0;

        Entry = s;
        if (s == 0) {
            if (PogoMasterFlag == 2)
                PogoCgBuildPogoSymIdToSsrMap();
            NoCodeGenPass = 0;
            return;
        }
        if (FPogoNtoskrnl) {
            if (strcmp(s->name, ".KeRaiseIrql") == 0 || strcmp(s->name, ".KfRaiseIrql") == 0 ||
                strcmp(s->name, ".KeLowerIrql") == 0) {
                if (PogoFlag == 2)
                    PogoFlag = 0;
                F_PFLAGS(s) |= PGF_OFF;
            }
        }
        if (FPogoKmode && s->seg && ((SSR*)ATP(s->seg, 0x57)) != 0) {
            const char* sn = ((SSR*)ATP(s->seg, 0x57))->name;

            if (strcmp(sn, "INITPTGD") == 0 || strcmp(sn, "INITKDBG") == 0) {
                if (PogoFlag == 2)
                    PogoFlag = 0;
                F_PFLAGS(s) |= PGF_OFF;
            }
        }
        cg = s->cg;
        if (cg == 0) {
            if (CgNodeFreeList == 0) {
                cg = (CGNODE*)getmem(4, 0xb7);
                s = Entry;
            } else {
                cg = CgNodeFreeList;
                CgNodeFreeList = *(CGNODE**)CgNodeFreeList;
                memset(cg, 0, 0xb7);
            }
            cg->entry = (SSR_FUNC*)s;
            s->cg = cg;
            cg->next = CGnodes;
            CGnodes = cg;
        }
        cg->orderNext = 0;
        cg->orderPrev = 0;
        msg = 0;
        if (!(s->flags50 & 0x20) || ((s->attr & 0x400) && F_NCALLERS(s) == 0)) {
            if (!Ltcg && (s->flags & 0x2000) && !(s->attr & 0x400))
                noInline = 1;
            else
                notProfiled = 1;
        } else {
            if (!(s->attr & 0x400)) {
                if (!(s->flags & 0x400000)) {
                    if (!(s->flags & 0x400)) {
                        if ((s->flags50 & 0x80200) || (s->flags & 0x1100) || (s->flags & 0x40) || !(s->flags50 & 0x40) ||
                            ((Module->flags454 & 0x80) && !WvmCanInlineEntry(s, 0)) || (s->flags & 0x80)) {
                            msg = "inlining prohibited";
                            noInline = 1;
                        }
                        goto allocinfo;
                    }
                    msg = "naked";
                }
                notProfiled = 1;
            } else {
                if (InlCanInlineDllImport(s, 1) && (Entry->fl32 & 4))
                    goto allocinfo;
                msg = "unreferenced import";
                s = Entry;
                notProfiled = 1;
            }
        }
        if (notProfiled) {
            CG_FLAGS(cg) |= CGF_NOTPROFILED;
            if (PogoFlag == 2)
                PogoFlag = 0;
            F_PFLAGS(s) |= PGF_OFF;
            if (msg)
                PogoPrint("WRN:\t%s (%s) not profiled\n", s->name, msg);
        } else if (noInline) {
            F_PFLAGS(s) |= PGF_NOINLINE;
            if (msg)
                PogoPrint("WRN:\t%s (%s) won't be inlined\n", s->name, msg);
        }
allocinfo:
        CG_INFO(cg) = getmem(0x13, 0x76);
        s = Entry->entryNext;
    } while (1);
}

// 10ca0040 PogoCgPrePass: per-function pass: checksum, examine, and the "not profiled" reasons
__declspec(noinline) void __fastcall PogoCgPrePass(int readPgd)
{
    CGNODE* cg = Entry->cg;
    int* pcsum = (int*)((char*)Function + 0xc0);
    int csum = *pcsum;
    unsigned fl;
    const char* msg;

    if (csum == 0) {
        csum = PogoFgComputeChecksumHelper(0, (TUPLE*)((BLOCK*)Function->fg->g.first)->first);
        if (csum == 0)
            csum = -1;
        *pcsum = csum;
    }
    if (readPgd == 0)
        return;
    if (PogoFlag == 2) {
        if (((int (__stdcall *)(PGDFUNC*))PogoDbReadFunctionChecksum)(PgdFuncRec) == csum) {
            CG_FLAGS(cg) |= 0x4000;
        } else {
            CG_FLAGS(cg) &= ~0x4000u;
            CG_FLAGS(cg) = (((unsigned)AT16(PgdFuncRec, 0x16) << 18 ^ CG_FLAGS(cg)) & 0x40000) ^ CG_FLAGS(cg);
            if (PogoIncrementalEngaged == 0)
                PogoIncrementalEngaged = 1;
        }
    }
    CgRemoveCallees(cg);
    NoCodeGenPass = 0;
    PogoCgExamineFunc(Function, cg);
    NoCodeGenPass = 1;
    if (Globopt_flag == 0 || FWvmSafe != 0) {
        if (PogoFlag == 2)
            PogoFlag = 0;
        F_PFLAGS(Entry) |= PGF_OFF;
        PogoPrint("WRN:\t%s not profiled (global opts disabled)\n", und_name_aux(Entry, 0, 1));
    }
    fl = Function->flags;
    if ((fl & 0x2000) != 0) {
        if (PogoFlag == 2)
            PogoFlag = 0;
        F_PFLAGS(Entry) |= PGF_OFF;
        msg = "WRN:\t%s not profiled (thunk)\n";
    } else if ((fl & 0x10) != 0 && MscCheckAsm(Function) != 0) {
        PogoCgDontProfile(Entry);
        msg = "WRN:\t%s has 'dangerous' inline asm, won't be profiled\n";
    } else {
        if (Wvm_flag == 0)
            goto done;
        if (PogoFlag == 2)
            PogoFlag = 0;
        F_PFLAGS(Entry) |= PGF_OFF;
        msg = "WRN:\t%s not profiled (WVM)\n";
    }
    PogoPrint(msg, und_name_aux(Entry, 0, 1));
done:
    CG_FLAGS(cg) &= 0xffffffcf;
}

// 10ca0200 PogoCgExamineFunc: count the function's instructions and classify its flow ("linear flow", "redirector")
void __fastcall PogoCgExamineFunc(FUNC* f, CGNODE* cg)
{
    SSR_FUNC* fs = (SSR_FUNC*)f->entry;
    int hasStruct;
    int nparams;
    unsigned attr = fs->attr;
    TUPLE* end;
    TUPLE* t;
    TUPLE* next;
    TUPLE* o;
    TUPLE* p;
    SSR* tg;
    unsigned op;
    unsigned k;
    int gi;
    int kind;                   // 0 nothing yet, 1 calls only so far, 2 ends in a return after calls, 4 other flow
    int sawFlow;                // c2's bVar6: some tuple needs a probe
    int allInline = 1;          // c2's bVar5: every call so far goes to an always-inline function
    int sawVirtual;             // c2's bVar7
    int ncalls;
    int count;
    int nret;

    hasStruct = MscHasStructParam(AT32(fs, 0x3c), fs->flags & 0x1c, p2type(fs->attr & 0x1f, AT32(fs, 0x3c)));
    nparams = (short)fs->f56 + (hasStruct != 0);
    CG_NPARAMS(cg) = nparams + 1;
    attr = fs->attr;
    end = (TUPLE*)((BLOCK*)f->fg->g.last)->end;
    kind = 0;
    sawFlow = 0;
    sawVirtual = 0;
    ncalls = 0;
    count = 0;
    nret = 0;
    t = T_NEXT(((BLOCK*)f->fg->g.first)->first);
    for (; t != end; t = next) {
        next = T_NEXT(t);               // t may be unlinked below
        if (!T_ISINSTR(t))
            continue;
        op = T_OPCODE(t);
        k = T_KIND(t);
        if (k == 0x15)
            goto counted;
        gi = 0;
        switch (op) {
        case 0x291: case 0x2c6: case 0x2c7: case 0x2ef:
            gi = 1;
            break;
        case 0x2a1: {
            TUPLE* n = TupFindNextLabelOrInstr(t);
            if (n && T_KIND(n) == 0x12)
                gi = 1;
            break;
        }
        case 0x2c0:
            o = T_OPND0(t);
            if (T_KIND(o) == 4 && ((SSR*)ATP(o, 0x18))->cls == 3 && ((SSR_LABEL*)ATP(o, 0x18))->tuple != 0) {
                p = t;
                do {
                    p = T_NEXT(p);
                    while (p && !T_ISINSTR(p) && T_KIND(p) != 0x1b)
                        p = T_NEXT(p);
                } while (p != 0 && T_KIND(p) == 0x15);
                if (p != 0 && T_KIND(p) == 0x1b && (TUPLE*)((SSR_LABEL*)ATP(o, 0x18))->tuple == p)
                    gi = 1;
            }
            break;
        }
        if (!gi)
            count++;
counted:
        if (k == 0xf) {                         // call
            o = T_OPND0(t);
            tg = 0;
            if (T_KIND(o) != 2 || ((SSR**)ATP(o, 0x18))[0] == 0 ||
                strstr(((SSR**)ATP(o, 0x18))[0]->name, "PogoAutoSweep") == 0) {
                ncalls++;
                tg = 0;
                if (T_KIND(o) == 4) {
                    tg = (SSR*)ATP(o, 0x18);
                } else if ((1 << (T_KIND(o) & 0x1f)) & 0x1e) {
                    tg = **(SSR***)((char*)ATP(o, 0x18) + 8);
                    if (!(tg != 0 && (tg->attr & 0x400)))
                        tg = 0;
                }
                if (tg == 0) {
                    if (PogoFlag == 2)
                        sawVirtual = 1;
                } else {
                    if (tg->cls == 4 && (tg->attr & 0x4000)) {
                        CgAddCallee(cg, (SSR_FUNC*)tg, ncalls);
                        if (PogoAlwaysInline((SSR_FUNC*)tg)) {
                            unsigned callee = CG_NINSTR(((SSR_FUNC*)tg)->cg) - 1;
                            count += (((int)callee < 0) - 1 & callee) + (-1 - MscNumFormalParameters((SSR_FUNC*)tg));
                            count = (count < 0) - 1 & count;
                        }
                    }
                }
                if (allInline && (tg == 0 || tg->cls != 4 || !(tg->attr & 0x4000) ||
                                  !PogoAlwaysInline((SSR_FUNC*)tg)))
                    allInline = 0;
                kind = ((kind ? -1 : 0) & 3) + 1;
                goto classify;
            }
            if (PogoFlag == 2)
                PogoTupRemoveCallAndArgs(t);
            continue;
        }
        if (k == 0x13 && (PogoMdIntrinIsCall(T_INTRIN(t)) || CgiIntrinProducesFlow(T_INTRIN(t)))) {
            ncalls++;
            goto classify;
        }
        if (op == 0x2c2) {
            ncalls++;
            goto classify;
        }
        if (k == 0x12 && AT32(t, 0x30) == 0 && op != 0x2c6 &&
            (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409))
            continue;
        if (kind == 4)
            goto classify;
        if (op == 0x28a || op == 0x29d) {
            nret++;
            if (kind == 0)
                goto classify;
        } else {
            if (k == 0x10) {
                int bi = kind != 1;
                kind = bi * 2 + 2;
                goto classify;
            }
            if (!((1 << (k & 0x1f)) & 0x140000) &&
                ((k != 0x13 || (!CgiIntrinProducesFlow(T_INTRIN(t)) && !PogoMdIntrinIsCall(T_INTRIN(t)))) &&
                 k != 0x15))
                goto classify;
        }
        kind = 4;
classify:
        if (!sawFlow &&
            ((k == 0x12 && (AT32(t, 0x30) != 0 || op == 0x2c6 ||
                            (op > 0x315 && op < 0x477 && op != 0x381 && op != 0x399 && op != 0x408 && op != 0x409))) ||
             k == 0x14 ||
             (k == 0x13 && (CgiIntrinProducesFlow(T_INTRIN(t)) || PogoMdIntrinIsCall(T_INTRIN(t)))) ||
             k == 0x15 || PogoMdValueProfileOpcode(op) || (k == 0xf && !allInline)))
            sawFlow = 1;
    }
    p2type(fs->attr & 0x1f, AT32(fs, 0x3c));
    if (!((attr >> 12) & 1)) {
        if (!(sawFlow || FPogoCodeCoverage)) {
            PogoPrint("INF:\t%s has linear flow\n", und_name_aux(fs, 0, 1));
            F_PFLAGS(fs) |= PGF_ALWAYSINL;
            CgRemoveCallees(cg);
        } else {
            if ((kind == 1 || kind == 2) && count - nret <= 5) {
                int np2;

                hasStruct = MscHasStructParam(AT32(fs, 0x3c), fs->flags & 0x1c, p2type(fs->attr & 0x1f, AT32(fs, 0x3c)));
                np2 = (short)fs->f56 + (hasStruct != 0);
                if (nret <= np2) {
                    PogoPrint("INF:\t%s is a redirector function\n", und_name_aux(fs, 0, 1));
                    F_PFLAGS(fs) |= PGF_REDIRECTOR;
                }
            }
        }
    }
    CG_NINSTR(cg) = count;
    if ((int)count >= 0xffff) {
        int pf;

        if (PogoFlag == 2)
            PogoFlag = 0;
        pf = PogoFlag;
        F_PFLAGS(fs) |= PGF_OFF;
        if (pf == 1) {
            PogoPrint("INF:\t%s won't be profiled (too big)\n", und_name_aux(fs, 0, 1));
            MultiByteToWideChar(65001, 0, und_name_aux(Entry, 0, 1), -1, Tmp_wbufname, 0x1020);
            warning(4, 0x3c0, Tmp_wbufname);
        }
    } else {
        if ((F_PFLAGS(fs) & 0xffffff60 & 0xff) == 0x20) {
            if (PogoFlag == 2)
                PogoFlag = 0;
            F_PFLAGS(fs) |= 0x900;
        } else {
            if (count > 0x96) {
                PogoPrint("INF:\t%s won't be inlined (too big)\n", und_name_aux(fs, 0, 1));
                F_PFLAGS(fs) |= PGF_NOINLINE;
            }
        }
    }
    if (sawVirtual) {
        if ((~(F_PFLAGS(fs) >> 11)) & 1)
            FPogoAnyVirtualCallees = 1;
    }
    if (!Ltcg && (fs->attr & 0x1e0) == 0xa0 && (fs->flags & 0x20) && AT8(fs->seg, 0x5b) == 2)
        CG_FLAGS(cg) |= 0x1000;
}

// 10ca08c0 PogoCgExamineCallGraph: pre-pass every function, order the call graph, compute paths, make thunks
void __fastcall PogoCgExamineCallGraph(void)
{
    SSR_FUNC* s;
    CGNODE* n;
    CGNODE** link;

    Speed = 1;
    PogoFlag = PogoMasterFlag;
    for (s = Eentry_list; s; s = (SSR_FUNC*)ATP(s, 0x80)) {
        if (!Ltcg)
            PogoCgPrePassNoLTCG(s);
        if ((F_PFLAGS(s) & 0x60) == 0x40 && !(F_PFLAGS(s) & PGF_NOINLINE) && ((PGEDGE*)s->cg->callees) != 0 &&
            PogoAlwaysInline(((PGEDGE*)s->cg->callees)->node->entry)) {
            PogoPrint("INF:\t%s (redirector) is always inline by transitivity\n", und_name_aux(s, 0, 1));
            F_PFLAGS(s) = (F_PFLAGS(s) & 0xffffffbf) | PGF_ALWAYSINL;
            if (PogoFlag == 2)
                PogoFlag = 0;
            F_PFLAGS(s) |= 0x900;
            CgRemoveCallees(s->cg);
        }
    }
    if (!Ltcg) {
        CgIdentifyRecursion();
        CgBottomUpOrder(PogoMasterFlag == 1 || FPogoAnyVirtualCallees == 0);
    }
    CGnodes = 0;
    link = &CGnodes;
    for (s = Eentry_list; s; s = (SSR_FUNC*)ATP(s, 0x80)) {
        if (s->cg) {
            *link = s->cg;
            link = &s->cg->next;
        }
    }
    *link = 0;
    if (PogoMasterFlag == 2 && (Ltcg || PogoIncrementalAllowed))
        PogoCgReadPGDCallgraphInfo();
    if (!PogoIncrementalAllowed || PogoMasterFlag == 1) {
    PogoCgEnumCallGraphPaths();
    if (PogoMasterFlag != 0) {
        int instrumented = PogoMasterFlag == 1;

        for (n = CGnodes; n; n = n->next) {
            SSR_FUNC* e = (SSR_FUNC*)n->entry;
            unsigned pf = F_PFLAGS(e);

            Module = e->module;
            if ((~(pf >> 11)) & 1) {
                if (F_NCALLERS(e) == 0) {
                    F_PFLAGS(e) |= PGF_NOINLINE;
                } else if (!(pf & PGF_NOINLINE) && instrumented) {
                    CG_FLAGS(n) |= 0x2000;
                    if ((e->attr & 0x400) == 0) {
                        PogoCgCreateThunk(e);
                    } else {
                        SSR_FUNC* dup;
                        PogoPrint("\t%s (IMPORT) to be instantiated for internal calls\n", und_name_aux(e, 0, 1));
                        dup = PogoCgDuplicateInternalSymbol(e);
                        dup->flags50 |= 0x20;
                        n->entry = dup;
                        CG_STARTOPT(n) = 0xffffffff;
                        dup->attr &= 0xfffffbff;
                    }
                }
            }
        }
        PogoPrint("\n%u call graph paths after duplication\n\n", CG_PATHCOUNT(PogoRootNode));
        PogoCgDetermineAttributes();
    }
    }
}

// 10ca0b20 PogoCgPrePassNoLTCG regs: s eax
__declspec(noinline) void __fastcall PogoCgPrePassNoLTCG(SSR_FUNC* s)
{
    Entry = s;
    if ((~(F_PFLAGS(s) >> 11)) & 1) {
        Module = s->module;
        Modulename = Module->name;
        startproc();
        PogoFunctionInit(Entry);
        dop2_GetInitialTuples();
        PogoCgPrePass(1);
        if (PogoMasterFlag == 2)
            PogoDbCloseFunction();
        AT32(Module, 0x18) = 0;     // MODULE+0x18, +0x1c: the per-function lists, cleared
        AT32(Module, 0x1c) = 0;
        endproc();
        resetMD();
    }
}

// 10ca0b90 PogoCgCreateThunk regs: s eax: give a function with intermodule callers a thunk twin
void __fastcall PogoCgCreateThunk(SSR_FUNC* s)
{
    CGNODE* cg = s->cg;
    PGSITE* site0 = ((PGEDGE*)CG_PATHNODE(cg))->sites;
    unsigned base;
    unsigned sum;
    SSR_FUNC* dup;

    if (site0->pathval != 0xffffffff) {
        base = CG_PATHCOUNT(PogoRootNode);
        sum = CG_PATHCOUNT(cg) + base;
        if (sum < base || sum >= 0x3fffffff) {
            site0->pathval = 0xffffffff;
            return;
        }
        CG_STARTINST(cg) = base;
        CG_PATHCOUNT(PogoRootNode) = sum;
    }
    PogoPrint("\t%s to receive a thunk for intermodule calls\n", und_name_aux(s, 0, 1));
    dup = PogoCgDuplicateInternalSymbol(s);
    cg->entry = (SSR_FUNC*)dup;
    cg->f08 = (int)s;
    F_PFLAGS(s) |= PGF_HASTHUNK;
    if (PogoFlag == 2)
        PogoFlag = 0;
    s->flags |= 0x400;
    {
        unsigned f = F_PFLAGS(s);
        f |= PGF_OFF;
        F_PFLAGS(s) = f;
    }
    F_PFLAGS(dup) |= PGF_THUNKTARGET;
    dup->attr &= 0xfffffdff;
    if (s->flags & 0x20) {
        unsigned k = Key;
        SSR_FUNC* seg;

        if (k == 0)
            fatal(0x37);
        Key = k + 1;
        seg = newseg(".text", "CODE", k, 0);
        AT8(seg, 0x4c) = 0;
        seg->seg = (SSR*)NogroupRec;
        AT32(seg, 0x43) = Seg_align;
        AT8(seg, 0x4b) = 0;
        dup->flags &= 0xffffffdf;
        dup->seg = (SSR*)seg;
    }
    ATP(s, 0x80) = ATP(dup, 0x80);
    ATP(dup, 0x80) = s;
    if (ATP(s, 0x80))
        ATP(ATP(s, 0x80), 0x84) = (char*)s + 0x80;
    ATP(s, 0x84) = (char*)dup + 0x80;
}

// 10ca0cd0 PogoCgDuplicateInternalSymbol regs: s edi
SSR_FUNC* __fastcall PogoCgDuplicateInternalSymbol(SSR_FUNC* s)
{
    SSR_FUNC* d = (SSR_FUNC*)dupsym(s, 4);

    *(SSR_FUNC**)ATP(d, 0x84) = d;
    if (ATP(d, 0x80))
        ATP(ATP(d, 0x80), 0x84) = (char*)d + 0x80;
    F_TWIN(d) = s;
    F_TWIN(s) = d;
    F_PFLAGS(d) = (F_PFLAGS(d) & 0xfffffffe) | PGF_DUP;
    if (Key == 0)
        fatal(0x37);
    d->key = Key++;
    AT32(d, 0xa8) = 0;
    d->attr = (d->attr & 0xfffffe7f) | 0x60;
    SsrSegmap(d);
    putsym(Symtab0, d);
    return d;
}

// 10ca0d70 PogoCgInitOrderList: place each node at its .pgd order slot (PogoDb function records)
void __fastcall PogoCgInitOrderList(void)
{
    CGNODE* n;
    unsigned i;
    void* lm;
    int id;
    int* pOrd;
    char* name;
    void* module;

    PogoStaInstLiveCount = 0;
    PogoOrderN = AT32(PogoLogicalModule, 0x3c) + 1;
    PogoOrderTab = (CGNODE**)getmem(4, PogoOrderN * 4);
    PogoOrderMax = 0;
    for (n = CGnodes; n; n = n->next) {
        if (!(CG_FLAGS(n) & CGF_NOTPROFILED)) {
            pOrd = (int*)((char*)n + 0x7e);
            PgdFuncRec = 0;
            PgdFuncW1 = 0;
            PogoFuncRecFlag = 0;
            PgdFuncRec2 = 0;
            name = n->entry->name;
            module = n->entry->module;
            if (!Ltcg) {
                lm = PogoDbGetLogicalModule();
            } else {
                lm = ATP(module, 0x2d8);
                if (lm == 0)
                    goto noorder;
                ((void (__stdcall *)(void*))PogoDbSetLogicalModule)(lm);
            }
            id = ((int (__stdcall *)(unsigned, unsigned, unsigned))PogoDbLookupId)(name, 0xfffff, *(void**)lm);
            if (id != 0 && ((int (__stdcall *)(int, void**))PogoDbLocateFunctionRecord)(id, &PgdFuncRec) != 0) {
                PgdFuncRec2 = PgdFuncRec;
                ((void (__stdcall *)(void*))PogoDbOpenFunction)(PgdFuncRec);
                if (PgdFuncRec != 0) {
                    if (FPogoSkipPGOPT) {
                        *pOrd = AT16(PgdFuncRec, 0x18);
                        CG_LIVE(n) = AT32(PgdFuncRec, 0x44);
                    }
                    if (*pOrd != 0) {
                        PogoStaInstLiveCount += CG_LIVE(n);
                        if ((unsigned)*pOrd > PogoOrderMax)
                            PogoOrderMax = *pOrd;
                        PogoOrderTab[*pOrd] = (CGNODE*)n->entry->cg;
                    }
                    ((void (__stdcall *)(void))PogoDbCloseFunction)();
                    continue;
                }
            }
noorder:
            *pOrd = 0;
        }
    }
    for (i = 1; i <= PogoOrderMax; i++)
        CG_ORDERIDX(PogoOrderTab[i]) = 0;
    PogoStaInstLiveCount = 0;
}

// 10ca0f00 PogoCgGenerateLTCGOrderList: chain the order table into EntryOrderList; returns the count placed
unsigned __fastcall PogoCgGenerateLTCGOrderList(void)
{
    unsigned i = 1;
    void** link = (void**)&EntryOrderList;

    if (PogoOrderN > 1) {
        do {
            CGNODE* n = PogoOrderTab[i];
            if (n == 0)
                break;
            i++;
            *link = n;
            link = (void**)&n->orderNext;
        } while (i < PogoOrderN);
    }
    *link = 0;
    return i - 1;
}

// 10ca0f40 PogoCgWriteCallGraph: write every profiled node, its callees and inline savings to the .pgd
void __fastcall PogoCgWriteCallGraph(void)
{
    CGNODE* n;
    CGNODE* cur;
    SSR_FUNC* e;
    SSR_FUNC* sym;
    PGEDGE* ed;
    PGSITE* st;
    INLSAVINGS* is;
    int idx = 0;
    int started;
    unsigned ref;
    unsigned char fl;
    int ncallees;
    int hs;
    int np;
    unsigned i;

    for (n = CGnodes; n; n = n->next) {
        if ((n->entry->flags50 & 2) && !(F_PFLAGS(n->entry) & 0x80)) {
            CG_INDEX(n) = idx;
            idx++;
        }
    }
    PogoDbWriteCallGraphStart(idx);
    if (CGnodes == 0)
        goto end;
    for (cur = CGnodes; cur; cur = cur->next) {
        e = (SSR_FUNC*)cur->entry;
        started = 0;
        if (!(e->flags50 & 2))
            continue;
        if ((signed char)F_PFLAGS(e) < 0) {
            if ((F_PFLAGS(e) & 0x60) != 0x20)
                continue;
        }
        if (Ltcg) {
            Module = e->module;
            Modulename = Module->name;
            PogoDbSetLogicalModule(ATP(Module, 0x2d8));
        }
        sym = e;
        if (cur->f08 != 0)
            sym = (SSR_FUNC*)cur->f08;
        ref = 0;
        if (CG_FLAGS(cur) & 0x1000) {
            ref = 0x40000000;
        } else if ((sym->attr & 0x1e0) == 0x60) {
            ref = 0x80000000;
        }
        ref = PogoDbLookupFunctionRef(sym->name, 1, ref);
        if ((sym->flags & 0x2000) && (sym->attr & 0x1e0) == 0xa0)
            PogoDbWriteVCallTarget(ref);
        if (F_PFLAGS(e) & 0x80)
            continue;
        fl = 0;
        if (CG_FLAGS(cur) & 0x2000)
            fl = 1;
        if ((F_PFLAGS(sym) & 0x60) == 0x40)
            fl |= 2;
        else if ((F_PFLAGS(sym) & 0x60) == 0x20)
            fl |= 4;
        ncallees = 0;
        for (ed = (PGEDGE*)cur->callees; ed; ed = ed->next) {
            SSR_FUNC* ce = (SSR_FUNC*)ed->node->entry;

            for (st = ed->sites; st; st = st->next) {
                if (st->pathval == 0xffffffff && (F_PFLAGS(ce) & 0x60) == 0x20) {
                    if (!NoCodeGenPass && ce->cg && !(F_PFLAGS(ce) & 1)) {
                        hs = MscHasStructParam(AT32(ce, 0x3c), ce->flags & 0x1c, p2type(ce->attr & 0x1f, AT32(ce, 0x3c)));
                        np = (short)ce->f56 + hs;
                        if (CG_NINSTR(ce->cg) - np - 1 < 0xb && (signed char)ce->flags >= 0)
                            continue;
                    }
                }
                ncallees++;
            }
        }
        PogoDbWriteCallGraphNode(ref, fl, CG_STARTOPT(cur), CG_STARTINST(cur), ncallees, CG_NPARAMS(cur),
                                 CG_INLBENEFIT(cur));
        for (ed = (PGEDGE*)cur->callees; ed; ed = ed->next) {
            SSR_FUNC* ce = (SSR_FUNC*)ed->node->entry;

            for (st = ed->sites; st; st = st->next) {
                if (st->pathval == 0xffffffff && (F_PFLAGS(ce) & 0x60) == 0x20) {
                    if (!NoCodeGenPass && ce->cg && !(F_PFLAGS(ce) & 1)) {
                        hs = MscHasStructParam(AT32(ce, 0x3c), ce->flags & 0x1c, p2type(ce->attr & 0x1f, AT32(ce, 0x3c)));
                        np = (short)ce->f56 + hs;
                        if (CG_NINSTR(ce->cg) - np - 1 < 0xb && (signed char)ce->flags >= 0)
                            continue;
                    }
                }
                PogoDbWriteCallGraphCallee(CG_INDEX(ed->node), st->callno, st->pathval, 0);
                is = st->inl;
                if (is == 0) {
                    PogoDbWriteCallGraphCalleeInlineSavings(0, 0);
                } else {
                    if (is->benefit == 0) {
                        PogoDbWriteCallGraphCalleeInlineSavings(0, 0);
                    } else {
                        PogoDbWriteCallGraphCalleeInlineSavings(is->benefit, is->n);
                        for (i = 0; i < is->n; i++)
                            PogoDbWriteCallGraphCalleeFoldedCmp(AT32(is->ent[i], 7), AT32(is->ent[i], 0xb));
                    }
                    if (F_NCALLERS(ed->node->entry) == 1 && !(ed->node->entry->flags & 0x2000) &&
                        ((is->extra[0] && InlWeightA) || (is->extra[1] && InlWeightLocalAddr) || (is->extra[2] && InlWeightConst) ||
                         (is->extra[3] && InlWeightAddr) || (is->extra[4] && InlWeightE))) {
                        if (!started) {
                            PogoDbWriteExtraInlSavingsStart(CG_INDEX(cur));
                            started = 1;
                        }
                        PogoDbWriteExtraInlSavings(CG_INDEX(ed->node), (short)is->extra[0], (short)is->extra[1],
                                                   (short)is->extra[2], (short)is->extra[3], (short)is->extra[4]);
                    }
                }
            }
        }
        if (started) {
            PogoDbWriteExtraInlSavingsEnd();
            started = 0;
        }
    }
end:
    PogoDbWriteCallGraphEnd();
}

// 10ca13d0 PogoCgEnumCallGraphPaths: number the acyclic call paths: each edge gets the sum of the path counts before it
void __fastcall PogoCgEnumCallGraphPaths(void)
{
    CGNODE* n;
    CGNODE** tail;
    unsigned count;
    unsigned avg;
    int slack;
    unsigned hash;
    CGNODE* root;
    PGEDGE* e;
    PGSITE* s;
    unsigned total;
    unsigned sub;
    unsigned next;

    PogoCgInitCallGraphPaths();
    count = 0;
    tail = &CGnodes;
    for (n = CGnodes; n; n = n->next) {
        count++;
        tail = &n->next;
    }
    if (CgNodeFreeList != 0) {
        root = CgNodeFreeList;
        CgNodeFreeList = *(CGNODE**)CgNodeFreeList;
        memset(root, 0, 0xb7);
    } else {
        root = (CGNODE*)getmem(4, 0xb7);
    }
    PogoRootNode = root;
    for (n = CGnodes; n; n = n->next) {
        if (!((F_PFLAGS(n->entry) >> 11) & 1)) {
            CG_FLAGS(n) &= 0xffffffcf;
            if (CgEdgeFreeList != 0) {
                e = (PGEDGE*)CgEdgeFreeList;
                CgEdgeFreeList = e->next;
                e->next = 0;
                e->node = 0;
                e->sites = 0;
                e->flags = 0;
            } else {
                e = (PGEDGE*)getmem(4, 0x10);
            }
            e->node = n;
            e->next = (PGEDGE*)root->callees;
            root->callees = e;
            CG_PATHNODE(n) = e;
            if (CgSiteFreeList != 0) {
                s = (PGSITE*)CgSiteFreeList;
                CgSiteFreeList = s->next;
                s->next = 0;
                s->inl = 0;
                s->pathval = 0;
                s->callno = 0;
            } else {
                s = (PGSITE*)getmem(4, 0x10);
            }
            e->sites = s;
        } else {
            CG_FLAGS(n) = (CG_FLAGS(n) & 0xffffffdf) | CGF_PATHSDONE;
        }
    }
    *tail = root;
    avg = 0x1fffffff / (count + 1);
    slack = 0;
    hash = 0;
    PogoPrint("%d call graph nodes; %u average path space\n", count, avg);
    n = CGnodes;
    do {
        if (n == 0) {
            PogoPrint("%u call graph paths before duplication\n", CG_PATHCOUNT(PogoRootNode));
            if (PogoMasterFlag == 1) {
                PogoDbWriteModuleChecksum(hash);
                *tail = 0;
                return;
            }
            if (PogoDbReadModuleChecksum() != hash) {
                Module = ModListHead;
                fatal(0x133, PogoPGDName);
            }
            *tail = 0;
            return;
        }
        if (!(CG_FLAGS(n) & (CGF_PATHSDONE | CGF_PATHSBUSY))) {
            total = 1;
            for (e = (PGEDGE*)n->callees; e; e = e->next) {
                if (e->flags & 1)
                    continue;
                sub = CG_PATHCOUNT(e->node);
                for (s = e->sites; s; s = s->next) {
                    next = total;
                    if (s->pathval != 0xffffffff) {
                        next = sub + total;
                        if ((unsigned)(slack + avg) < next && n != PogoRootNode) {
                            CG_FLAGS(n) |= CGF_TOOMANY;
                            break;
                        }
                        if (total >= 0x3fffffff)
                            ICE(0x94b);
                        s->pathval = total;
                    }
                    total = next;
                }
                if (AT8(n, 0xb5) & 1)
                    break;
            }
            if (AT8(n, 0xb5) & 1) {
                PogoPrint("Warning: Too many paths from %s; cutting call graph\n", und_name_aux((SSR_FUNC*)n->entry, 0, 1));
                for (e = (PGEDGE*)n->callees; e; e = e->next) {
                    for (s = e->sites; s; s = s->next)
                        s->pathval = 0xffffffff;
                }
                total = 1;
            }
            if (avg >= total)
                slack += avg - total;
            else
                slack -= total - avg;
            hash = (hash << 5 | hash >> 27) ^ total;
            CG_PATHCOUNT(n) = total;
            CG_FLAGS(n) = (CG_FLAGS(n) & 0xffffffdf) | CGF_PATHSDONE;
        }
        n = n->next;
    } while (1);
}

// 10ca16e0 PogoCgDetermineAttributes: copy each root path value into its node (and the probe flavour)
void __fastcall PogoCgDetermineAttributes(void)
{
    PGEDGE* e;
    CGNODE* n;

    e = (PGEDGE*)PogoRootNode->callees;
    if (e) {
        int mf = PogoMasterFlag;
        for (; e; e = e->next) {
            CGNODE* en = e->node;
            unsigned v = e->sites->pathval;

            CG_STARTOPT(en) = v;
            if (mf == 1) {
                unsigned b = CG_FLAGS(en) >> 13;
                if (!(b & 1))
                    CG_STARTINST(en) = v;
                CG_PROBEFLAV(en) = (unsigned short)(b & 1);
            }
            CG_PATHNODE(e->node) = 0;
        }
    }
    if (PogoLogFile) {
        for (n = CGnodes; n; n = n->next) {
            char* name = und_name_aux((SSR_FUNC*)n->entry, 0, 1);
            PogoPrint("%s (%d instrs)", name, CG_NINSTR(n));
            if (CG_STARTOPT(n) != 0)
                PogoPrint("; Start path val (opt) %u; Start path val (inst) %u", CG_STARTOPT(n), CG_STARTINST(n));
            if (PogoMasterFlag == 1)
                PogoPrint("; %s probes", PogoProbeFlavorNames[CG_PROBEFLAV(n)]);
            PogoPrint("\n");
        }
    }
}

// 10ca17d0 PogoCgInitCallGraphPaths: mark the edges to always-inline or never-inline callees as cut (-1)
void __fastcall PogoCgInitCallGraphPaths(void)
{
    CGNODE* n;

    for (n = CGnodes; n; n = n->next) {
        PGEDGE* e;
        unsigned pf;
        PGSITE* s;

        for (e = (PGEDGE*)n->callees; e; e = e->next) {
            pf = F_PFLAGS(e->node->entry);
            if ((pf & 0x60) == 0x20 || (pf & PGF_NOINLINE)) {
                for (s = e->sites; s; s = s->next)
                    s->pathval = 0xffffffff;
            }
        }
    }
}

// 10ca1830 PogoCgAddImportEntries: splice the import entries list in front of Eentry_list
void __fastcall PogoCgAddImportEntries(void)
{
    if (PogoImportEntries) {
        SSR_FUNC* nx = (SSR_FUNC*)ATP(PogoImportEntries, 0x80);
        SSR_FUNC* last = PogoImportEntries;

        while (nx) {
            last = nx;
            nx = (SSR_FUNC*)ATP(nx, 0x80);
        }
        ATP(last, 0x80) = Eentry_list;
        ATP(Eentry_list, 0x84) = (char*)last + 0x80;
        ATP(last, 0x84) = &Eentry_list;
        Eentry_list = PogoImportEntries;
    }
}

// 10ca1880 PogoCgBottomUpVirtualCallees: add the virtual callee lists to the node callees and reorder
void __fastcall PogoCgBottomUpVirtualCallees(void)
{
    CGNODE* n;
    PGEDGE* v;
    PGEDGE* e;

    if (FPogoAnyVirtualCallees) {
        for (n = CGnodes; n; n = n->next) {
            v = (PGEDGE*)CG_VIRTCALLEES(n);
            CG_FLAGS(n) &= 0xffffffcf;
            if (v) {
                e = (PGEDGE*)n->callees;
                if (!e) {
                    n->callees = v;
                } else {
                    for (; e->next != 0; e = (PGEDGE*)e->next)
                        ;
                    e->next = v;
                }
            }
        }
        CgIdentifyRecursion();
        CgBottomUpOrder(1);
    }
}

// 10ca18e0 PogoCgFindCallGraphCallee regs: callee eax (stack: node)
PGEDGE* __fastcall PogoCgFindCallGraphCallee(CGNODE* node, SSR_FUNC* callee)
{
    PGEDGE* e;

    if (callee->cls != 4 || !(callee->attr & 0x4000) || callee->cg == 0)
        return 0;
    for (e = (PGEDGE*)node->callees; e && e->node != callee->cg; e = e->next)
        ;
    return e;
}

// 10ca1920 PogoCgFindCallGraphCallSite regs: edge eax
PGSITE* __fastcall PogoCgFindCallGraphCallSite(PGEDGE* edge, unsigned callno)
{
    PGSITE* s;

    for (s = edge->sites; s && s->callno != callno; s = s->next)
        ;
    return s;
}

// 10ca1940 PogoCgInlBenefit: count the callee-call sites with a known inlining benefit and cache InlBenefit per site
void __fastcall PogoCgInlBenefit(FUNC* f)
{
    SSR_FUNC* fs = (SSR_FUNC*)f->entry;
    CGNODE* cg = fs->cg;
    SBV* bv;
    int local = 0;
    TUPLE* t;

    if (SbvFree8 != 0) {
        bv = SbvFree8;
        SbvFree8 = *(SBV**)SbvFree8;
        *(SBV**)bv = 0;
    } else {
        bv = (SBV*)getmem(8, 8);
    }
    bv->kind = 8;
    if (BottomOpt && cg && (fs == (SSR_FUNC*)cg->entry || (PogoMasterFlag == 1 && F_TWIN(fs) == (void*)cg->entry)) &&
        CG_SET68(cg) != 0) {
        int num;
#define CGSBV(off) ((fs == (SSR_FUNC*)cg->entry || (PogoMasterFlag == 1 && F_TWIN(fs) == (void*)cg->entry)) \
                    ? (SBV*)ATP(cg, off) : 0)
        SbvCopy(CGSBV(0x68), bv);
        SbvAnd(CGSBV(0x3c), bv);
        local = SbvCount(bv);
        SbvCopy(CGSBV(0x40), bv);
        SbvAnd(CGSBV(0x3c), bv);
#undef CGSBV
        num = (f->retSym == 0 || AT32(f->retSym, 0x10) == 0) ? 0 : 1;
        for (t = BLK_FIRSTTUP(f->fg->g.first); t && T_KIND(t) != 0x18; t = T_NEXT(t))
            ;
        for (t = (TUPLE*)ATP(t, 0x24); t; t = T_NEXT(t)) {
            AT32(ATP(ATP(t, 0x18), 8), 0x38) = num;       // ((TENTRY)->sym)->ssr's argument number
            num++;
        }
    }
    t = ((BLOCK*)f->fg->g.first)->first;
    for (;;) {
        if (t == 0)
            break;
        if (T_ISINSTR(t)) {
            TUPLE* o;

            if (bv->head) {
                for (o = T_OPND0(t); o; o = T_NEXT(o)) {
                    if (((1 << (T_KIND(o) & 0x1f)) & 6) && AT8(ATP(o, 0x18), 4) == 5) {
                        unsigned n = AT32(ATP(ATP(o, 0x18), 8), 0x38);
                        SBVNODE* p;

                        {
                            unsigned nb = n & 0xffffffc0;

                            for (p = bv->head; p; p = p->next) {
                                if (nb <= p->base) {
                                    if (p->base == nb && (BIT_masks[n & 63] & p->bits) != 0)
                                        local++;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            if (T_KIND(t) == 0x0f && ATP(t, 0x20) != 0 && (AT8(ATP(t, 0x20), 0x49) & 8)) {
                TUPLE* o2 = T_OPND0(t);
                SSR* target;
                PGEDGE* edge;
                PGSITE* site;
                INLSAVINGS* is;

                if (T_KIND(o2) == 4) {
                    target = (SSR*)ATP(o2, 0x18);
                } else {
                    target = 0;
                    if ((1 << (T_KIND(o2) & 0x1f)) & 0x1e) {
                        SSR* tg = **(SSR***)((char*)ATP(o2, 0x18) + 8);
                        if (tg && (tg->attr & 0x400))
                            target = tg;
                    }
                }
                edge = PogoCgFindCallGraphCallee(cg, (SSR_FUNC*)target);
                site = PogoCgFindCallGraphCallSite(edge, AT16(ATP(t, 0x20), 0x10));
                is = InlBenefit(cg, t, f, 1);
                if (is->n != 0) {
                    unsigned i, j = 0;
                    for (i = 0; i < is->n; i++) {
                        if (AT32(is->ent[i], 7) != 0) {
                            if (i != j)
                                is->ent[j] = is->ent[i];
                            j++;
                        }
                    }
                    is->n = j;
                }
                if (is->n != 0 ||
                    (F_NCALLERS(edge->node->entry) == 1 && !(edge->node->entry->flags & 0x2000) &&
                     ((is->extra[1] && InlWeightLocalAddr) || (is->extra[2] && InlWeightConst) || (is->extra[3] && InlWeightAddr)))) {
                    int sz = is->n * 4 + 0x20;
                    site->inl = (INLSAVINGS*)getmem(4, sz);
                    memcpy(site->inl, is, sz);
                }
            }
        }
        t = T_NEXT(t);
    }
    CG_INLBENEFIT(cg) = local;
}

// 10ca1d30 PogoCgBuildPogoSymIdToSsrMap: .pgd symbol id -> SSR table; returns the number of entries filled
unsigned long __fastcall PogoCgBuildPogoSymIdToSsrMap(void)
{
    unsigned n;
    unsigned prime;
    unsigned i;
    int* rec;
    SSR_FUNC* s;

    n = 0;
    prime = PogoDbGetSymbolHashPrime();
    for (i = 0; i < prime; i++) {
        int idx;

        rec = PogoDbGetSymtabRecord(i);
        idx = *rec;
        while (idx != 0) {
            int* r2 = PogoDbGetSymtabRecord(idx);
            do {
                n++;
                rec = PogoDbGetSymtabRecord(idx);
                idx = rec[1];
            } while (idx != 0);
            idx = *r2;
        }
    }
    PogoSymIdToSsr = (SSR_FUNC**)getmem(4, n * 4);
    n = 0;
    for (s = Eentry_list; (Entry = s) != 0; s = (SSR_FUNC*)ATP(Entry, 0x80)) {
        void* lm;
        int id;

        PgdFuncRec = 0;
        PgdFuncW1 = 0;
        PogoFuncRecFlag = 0;
        PgdFuncRec2 = 0;
        if (Ltcg) {
            lm = ATP(s->module, 0x2d8);
            if (lm == 0)
                goto next;
            PogoDbSetLogicalModule(lm);
        } else {
            lm = PogoDbGetLogicalModule();
        }
        id = PogoDbLookupId(s->name, 0xfffff, *(void**)lm);
        if (id != 0 && PogoDbLocateFunctionRecord(id, &PgdFuncRec) != 0) {
            PgdFuncRec2 = PgdFuncRec;
            PogoDbOpenFunction(PgdFuncRec);
            if (PgdFuncRec != 0) {
                prime = PogoDbGetSymbolHashPrime();
                *(SSR_FUNC**)((char*)PogoSymIdToSsr + ((AT32(PgdFuncRec, 0x34) - prime) & 0xfffffffc)) = Entry;
                n++;
            }
        }
next:
        PogoDbCloseFunction();
    }
    return n;
}

// 10ca1e90 PogoCgReadPGDCallgraphInfo: read the call graph back from the .pgd into the CGNODEs
void __fastcall PogoCgReadPGDCallgraphInfo(void)
{
    char hdr[4];
    PGDCGNODE* p;
    SSR_FUNC* s;
    CGNODE* cg;
    PGDCALLEE* c;
    PGEDGE* e;
    unsigned maxcall;
    unsigned no;
    SSR_FUNC* callee;

    PogoDbOpenCallGraph(hdr);
    for (p = PogoDbReadCallGraphNode(0); p; p = PogoDbReadCallGraphNode(p)) {
        s = PogoSymIdToSsr[(p->sym - PogoDbGetSymbolHashPrime() & 0xfffffffc) / 4];
        maxcall = 0;

        if (s == 0 || !(s->attr & 0x4000) || (cg = s->cg) == 0 || (~(CG_FLAGS(cg) >> 17) & 1) == 0 ||
            !(CG_FLAGS(cg) & 0x4000))
            continue;
        {
            if (Ltcg) {
                CG_NPARAMS(cg) = p->nparams;
                CG_INLBENEFIT(cg) = p->benefit;
                if (p->flags & 2)
                    F_PFLAGS(s) |= PGF_REDIRECTOR;
                if (p->flags & 4)
                    F_PFLAGS(s) |= PGF_ALWAYSINL;
                CG_STARTINST(cg) = p->startinst;
                CG_FLAGS(cg) ^= (p->flags << 13 ^ CG_FLAGS(cg)) & 0x2000;
                for (c = PogoDbReadCallGraphCallee(0, p); c; c = PogoDbReadCallGraphCallee(c, p)) {
                    no = c->callno;

                    if ((int)(no - 1) >= 0 && no - 1 < AT32(CG_INFO(cg), 0x18) &&
                        (callee = ((SSR_FUNC**)ATP(CG_INFO(cg), 0x38))[no - 1]) != 0 && callee->cls == 4 &&
                        (callee->attr & 0x4000) && callee->cg != 0) {
                        for (e = (PGEDGE*)cg->callees; e && e->node != callee->cg; e = e->next)
                            ;
                        if (e) {
                            PGSITE* st;

                            for (st = e->sites; st && st->callno != no; st = st->next)
                                ;
                            if (st) {
                                if (c->sav == 0) {
                                    st->inl = 0;
                                } else {
                                    PGDSAV* sv = c->sav;
                                    INLSAVINGS* is = (INLSAVINGS*)getmem(0x13, sv->n * 8 + 0x20);
                                    is->extra[0] = sv->a;
                                    is->extra[1] = sv->b;
                                    is->extra[2] = sv->c;
                                    is->extra[3] = sv->d;
                                    is->extra[4] = sv->e;
                                    is->benefit = sv->f;
                                    is->n = sv->n;
                                    if (sv->n)
                                        memcpy(&is->ent[0], sv->ent, sv->n * 8);
                                    st->inl = is;
                                }
                            }
                        }
                    }
                }
            }
            if (PogoIncrementalAllowed) {
                PGEDGE* e2;
                PGSITE* st;

                CG_STARTOPT(cg) = p->startopt;
                for (e2 = (PGEDGE*)cg->callees; e2; e2 = e2->next)
                    for (st = e2->sites; st; st = st->next)
                        if (st->callno > maxcall)
                            maxcall = st->callno;
                if ((CG_FLAGS(cg) & 0x4000) && maxcall != 0) {
                    PGDCALLEE** tab = (PGDCALLEE**)getmem(7, maxcall * 4 + 4);

                    for (c = PogoDbReadCallGraphCallee(0, p); c; c = PogoDbReadCallGraphCallee(c, p))
                        if (c->callno <= maxcall)
                            tab[c->callno] = c;
                    for (e2 = (PGEDGE*)cg->callees; e2; e2 = e2->next) {
                        for (st = e2->sites; st; st = st->next) {
                            PGDCALLEE* pc = tab[st->callno];
                            st->pathval = pc ? pc->pathval : 0xffffffff;
                        }
                    }
                    freememInl(7);
                }
            }
        }
    }
    if (PogoIncrementalAllowed)
        PogoDbCloseCallGraph();
}

// 10ca2200 PogoCgEstimateRunTimeConstraints: flag modules whose path space is dominated by one function
void __fastcall PogoCgEstimateRunTimeConstraints(void)
{
    CGNODE* n;
    unsigned max = 0;
    unsigned long long sum = 0;
    long long cnt = 0;
    int heavy;

    heavy = 0;
    if (Ltcg) {
        for (n = CGnodes; n; n = n->next) {
            unsigned pc;
            if ((~(F_PFLAGS(n->entry) >> 11)) & 1) {
                pc = CG_PATHCOUNT(n);
                if (max < pc)
                    max = pc;
                sum += pc;
                cnt++;
            }
        }
        if (sum != 0) {
            if (cnt < 1000) {
                heavy = ((long long)(max * 100) / (long long)sum) > (long long)(OptRef ? 0x5f : 0x59);
            } else {
                heavy = 0;
            }
        }
        if (PogoLogicalModule) {
            if (heavy)
                AT32(PogoLogicalModule, 0x10) |= 0x8000000;
            else
                AT32(PogoLogicalModule, 0x10) &= 0xf7ffffff;
        }
    }
}
