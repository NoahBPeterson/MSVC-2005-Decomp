// c2.dll pogo.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogo.obj)
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <stdarg.h>
#include <string.h>
#define SSRF_ORIGENTRY(e) (*(SSR_FUNC**)((char*)(e) + 0xac))     // the function this one was cloned from
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313)
#define ICE_FILE C2_SRCDIR L"pogo.c"

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)

const unsigned char PogoProbeCase1[15] = {0,0,1,1,0,2,3,7,4,4,4,5,7,6,6};
const unsigned char PogoProbeCase2[15] = {0,0,1,1,0,3,2,3,1,1,1,3,3,1,1};
const unsigned char PogoProbeCase3[15] = {0,0,1,2,0,6,3,6,4,4,4,6,6,5,5};

// NOINL / INL bracket functions in which the original inlines no pogo.c callee. Not original source: our probe
// has fewer call sites than c2, so LTCG inlines callees the original calls.
#define NOINL __pragma(inline_depth(0))
#define NOINL1 __pragma(inline_depth(1))
#define INL __pragma(inline_depth())

static int PogoLookupFuncRecFor(SSR_FUNC* callee, int flag);

// a 32-byte TK_REG/OPREG leaf bound to a physical register (inlined by the original at each use)
__forceinline static TUPLE* PogoRegTup(SYM* r)
{
    TUPLE* t = TupAlloc(TK_REG);
    t->u.reg.sym = r;
    t->u.reg.reg = r;
    t->u.h.opcode = OPREG;
    t->u.h.type = 0x1004;
    return t;
}

#define CURCS ((CALLSITE*)PogoCurCallSite)
#define PBI_OF(pi) PogoLookupBranchInfoFromData((pi)->cs, (pi)->id, AT8(pi, 0x14), AT32(pi, 0x10))
#define PogoCurCallSiteT CURCS

/* prototypes of this module (shared headers declare some of them) [c2.h] */

/* ===================================================================================================== */
/* 0x10c986d0 PogoDatabaseInit  regs: esi = open-for-write flag (PogoOpenDatabase's last argument) */
__declspec(noinline) void __fastcall PogoDatabaseInit(unsigned short* name)
{
    PogoOpenDatabase(name, name);
    if (FPogoOverride == 0 && name != 0) {
        PogoLogFile = 0;
        if (PogoLogFilename != 0) {
            if (_wfopen_s((FILE**)&PogoLogFile, (wchar_t*)PogoLogFilename, L"a") != 0)
                _wperror((wchar_t*)PogoLogFilename);
        }
    }
}

/* 0x10c98720 PogoModuleInit  regs: mod edi */
void __fastcall PogoModuleInit(MODULE* mod, unsigned short* name)
{
    PogoDatabaseInit(name);
    if (PogoDisableCompletely != 0) {
        PogoCloseDatabase();
        return;
    }
    PogoSavedFuncSpeedFlag = Speed;
    PogoFlag = PogoMasterFlag;
    if (Ltcg != 0) {
        unsigned short* mname = (unsigned short*)mod->objName;
        if (PogoDbSetLogicalModuleFromName(mname) == 0) {
            if (PogoIncrementalAllowed == 0)
                fatal(0x12e, mname, PogoPGDName);
            AT32(mod, 0x2d8) = 0;
            return;
        }
        AT32(mod, 0x2d8) = (unsigned)PogoDbGetLogicalModule();
    }
}

/* 0x10c987a0 PogoModuleDone  regs: esi = master-flag-1 "have functions" flag */
__declspec(noinline) void __fastcall PogoModuleDone(int haveFunc)
{
    if (PogoMasterFlag == 1) {
        if (haveFunc != 0) goto done;
        PogoCgWriteCallGraph();
    }
    if (PogoMasterFlag == 2 && haveFunc != 0)
        PogoDbCloseFunction();
done:
    if (PogoLogFile != 0)
        fclose((FILE*)PogoLogFile);
    PogoCloseDatabase();
}

/* 0x10c987e0 _PogoPrint */
int __cdecl PogoPrint(const char* fmt, ...)
{
    char buf[0x2080];
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = _vsnprintf_s(buf, 0x2080, (size_t)-1, fmt, ap);
    va_end(ap);
    PogoWriteLog("%s", buf);
    return r;
}

/* 0x10c98850 _PogoWriteLog */
int __cdecl PogoWriteLog(const char* fmt, ...)
{
    va_list ap;
    if (PogoLogFile == 0)
        return -1;
    va_start(ap, fmt);
    return vfprintf((FILE*)PogoLogFile, fmt, ap);
}

/* 0x10c98880 PogoSetFunctionSegment */
void __fastcall PogoSetFunctionSegment(SSR_FUNC* s)
{
    unsigned key = AT32(s, 4);
    unsigned* lm;
    PogoFuncRec = 0; PogoDataSetPtr = 0; PogoFuncRecFlag = 0; PogoFuncRecSave = 0;
    if (Ltcg == 0) {
        lm = (unsigned*)PogoDbGetLogicalModule();
    } else {
        lm = (unsigned*)AT32(s->module, 0x2d8);
        if (lm == 0)
            return;
        PogoDbSetLogicalModule(lm);
    }
    {
        int id = PogoDbLookupId(key, 0xfffff, *lm);
        if (id != 0 && PogoDbLocateFunctionRecord(id, &PogoFuncRec) != 0) {
            PogoFuncRecSave = PogoFuncRec;
            PogoDbOpenFunction(PogoFuncRec);
            if (PogoFuncRec != 0) {
                if (AT16(PogoFuncRec, 0x18) == 0 && (s->flags & 0x20) != 0) {
                    SSR* seg = s->seg;
                    if (AT8(seg, 0x4c) == 7 && AT8(seg, 0x5b) == 5)
                        seg = (SSR*)AT32(seg, 0x57);
                    s->seg = (SSR*)build_deadtext_segm(seg);
                }
                PogoDbCloseFunction();
            }
        }
    }
}

/* 0x10c98940 PogoFunctionInit */
NOINL
void __fastcall PogoFunctionInit(SSR_FUNC* s)
{
    unsigned* lm;
    PogoFlakyCounts = PogoUsingSweepData;
    PogoCurCallSite = &PogoCallSite;
    PogoCallSite0 = 0;
    PogoDat10d0ff9c = 0;
    PogoDat10d0ffa8 = 0;
    PogoFinishedLoopRecog = 0;
    PogoTuplesAnnotated = 0;
    FPogoScaleBreaksBlock = 0;
    FPogoHasLocalUnwind = 0;
    PogoScenarioDeadFunction = 0;
    PogoHaveCounts = 0;
    FPogoSeparatedCode = 0;
    PogoDontAnnotateFG = 0;
    PogoInt64Expanded = 0;
    PogoFromSplitting = 0;
    FPogoFreeWheelingProbeRemove = 0;
    FPogoFreeWheelingRemove = 0;
    PogoNonReturningBlocks = 0;
    FPogoProbabilitiesUsed = 0;
    FPogoProbabilitiesValid = 0;
    PogoScaleID = 0;
    PogoLoopMarkerID = 0;
    FPogoAnyLateIntrinsics = 0;
    FPogoAnyIntrinsics = 0;
    PogoNoConsistencyCheck = 0;
    PogoValueProbes = 0;
    FPogoHasSwitch = 0;
    FPogoHasScaledInlinee = 0;
    FPogoVCallSpeculation = 0;
    PogoNoPGDData = 0;
    PogoDat10d0ffb4 = 0;
    PogoDat10d0ffb8 = 0;
    PogoWriteLog("\n-------------------------------------------------\nCompiling: %s (%s)\n(Module %s)\n",
                 und_name_aux((SSR*)s, 0, 1), s->name, ((MODULE*)s->module)->name);
    if ((char)AT32(s, 0xb0) < 0) {
        if ((~AT32(s, 0xb0) & 0x400) != 0)
            PogoPrint("ERR:\t%s was not profiled; Pogo disabled\n", und_name_aux((SSR*)s, 0, 1));
        if (WpaBUPass != 0)
            s->cg->flags |= 0x20000;
        PogoFlag = 0;
        return;
    }
    PogoFlag = PogoMasterFlag;
    if (PogoMasterFlag == 1) {
        if (Ltcg != 0)
            PogoDbSetLogicalModule((void*)AT32(Module, 0x2d8));
        PogoDbStartNewFunction();
        return;
    }
    {
        unsigned key = s->key;
        PogoFuncRec = 0; PogoDataSetPtr = 0; PogoFuncRecFlag = 0; PogoFuncRecSave = 0;
        if (Ltcg == 0) {
            lm = (unsigned*)PogoDbGetLogicalModule();
        } else {
            lm = (unsigned*)AT32(s->module, 0x2d8);
            if (lm == 0) goto notprofiled;
            PogoDbSetLogicalModule(lm);
        }
        {
            int id = PogoDbLookupId(key, 0xfffff, *lm);
            if (id != 0 && PogoDbLocateFunctionRecord(id, &PogoFuncRec) != 0) {
                PogoFuncRecSave = PogoFuncRec;
                PogoDbOpenFunction(PogoFuncRec);
                if (PogoFuncRec != 0) {
                    if (NoCodeGenPass == 0)
                        Speed = AT16(PogoFuncRec, 0x16) & 1;
                    PogoPrint("OPT:\tOptimizing for %s\n", Speed == 0 ? "Size" : "Speed");
                    PogoLinkOrderIndex = AT16(PogoFuncRec, 0x18);
                    if (Ltcg != 0 && NoCodeGenPass == 0) {
                        PogoPrint("OPT:\tLink order %d\n", PogoLinkOrderIndex);
                        if (PogoLinkOrderIndex == 0 && (s->flags & 0x20) != 0) {
                            SSR* seg = s->seg;
                            if (AT8(seg, 0x4c) == 7 && AT8(seg, 0x5b) == 5)
                                seg = (SSR*)AT32(seg, 0x57);
                            s->seg = (SSR*)build_deadtext_segm(seg);
                            SsrSegmap((SSR*)s);
                        }
                    }
                    if ((~(AT32(s, 0xb0) >> 0xb) & 1) == 0) {
                        PogoPrint("WRN:\t%s was not probed; Pogo disabled\n", und_name_aux((SSR*)s, 0, 1));
                        PogoFlag = 0;
                    }
                    return;
                }
            }
        }
    }
notprofiled:
    if (Ltcg == 0 && (s->cg->flags & 0x1000) != 0) {
        PogoFlag = 0;
        return;
    }
    s->cg->flags |= 0x20000;
    PogoNoPGDData = 1;
    PogoPrint("ERR:\t%s was not profiled; Pogo disabled\n", und_name_aux((SSR*)s, 0, 1));
    PogoFlag = 0;
}

/* 0x10c98c70 PogoFunctionDone */
void __fastcall PogoFunctionDone(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    if ((AT8(e, 0xb0) & 0x10) != 0) {
        SSR_FUNC* orig = (SSR_FUNC*)AT32(e, 0xac);
        AT32(orig, 0xb4) = AT32(e, 0xb4);
        AT32(orig, 0xb8) = AT32(e, 0xb8);
        AT8(orig, 0x8e) ^= (AT8(e, 0x8e) ^ AT8(orig, 0x8e)) & 0x10;
        AT32(orig, 0xbc) = AT32(e, 0xbc);
        AT32(orig, 0xb0) |= AT32(e, 0xb0) & 0x200;
        AT32(orig, 0x20) |= AT32(e, 0x20) & 0x80;
        AT32(orig, 0x20) |= AT32(e, 0x20) & 0x800;
    }
    if (PogoMasterFlag == 1) {
        if ((AT8(e, 0xb0) & 0x80) == 0) {
            PogoDbFinishFunction();
            return;
        }
    } else if (PogoMasterFlag == 2) {
        PogoDbCloseFunction();
    }
}

/* 0x10c98d10 PogoNeedPathProfileEntry */
__declspec(noinline) int __fastcall PogoNeedPathProfileEntry(SSR_FUNC* s)
{
    if (s != 0 && s->cls == 4 && (s->attr & 0x4000) != 0) {
        int r;
        if ((AT32(s, 0xb0) & 0x500) != 0)
            r = 0;
        else
            r = AT16(s->cg, 0xa6);
        return r != 0;
    }
    return 0;
}

/* 0x10c98d60 PogoNeedPathProfile */
int __fastcall PogoNeedPathProfile(FUNC* f)
{
    int r;
    if ((AT32(f->entry, 0xb0) & 0x500) != 0)
        r = 0;
    else
        r = AT16(f->entry->cg, 0xa6);
    return r != 0;
}

/* 0x10c98da0 PogoProbeFlavor */
int __fastcall PogoProbeFlavor(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    CGNODE* cg = e->cg;
    if ((AT32(e, 0xb0) & 0x500) != 0)
        return 0;
    _ReadWriteBarrier();
    return AT16(cg, 0xa6);
}

/* 0x10c98dc0 PogoBottomUpExit  regs: lst eax (the final order list the pass builds) */
void __fastcall PogoBottomUpExit(SYMLIST** lst)
{
    CGNODE* n;
    SYMLIST* order;
    for (n = CGnodes; n != 0; n = n->next)
        n->flags &= 0xffffffcf;
    CgIdentifyRecursion();
    CgBottomUpOrder(PogoMasterFlag == 1 || FPogoAnyVirtualCallees == 0);
    if (PogoMasterFlag == 1)
        PogoCreateFinalOrder(lst);
    NoCodeGenPass = 0;
    PogoCgExamineCallGraph();
    NoCodeGenPass = 1;
    if (PogoMasterFlag == 2) {
        FPogoDataSetsRead = 1;
        PogoCgBottomUpVirtualCallees();
        PogoCreateFinalOrder(lst);
        order = *lst;
        for (n = CGnodes; n != 0; n = n->next) {
            CGEDGE* ed;
            for (ed = (CGEDGE*)n->callees; ed != 0; ed = ed->next) {
                CGNODE* callee = ed->node;
                if ((callee->flags & 0x400) == 0)
                    continue;
                if ((callee->wpa70 & 0x10) == 0) {
                    if ((callee->entry->flags50 & 0x2080) == 0) {
                        int a = n->wpa[4], b = callee->wpa[4];
                        if (a != -1 && b != -1) {
                            if (a == 0)
                                goto both;
                            if (b != 0 && wcscmp(*(wchar_t**)(a + 4), *(wchar_t**)(b + 4)) == 0)
                                goto both;
                        }
                    } else {
                    both:
                        if ((((AT8(n, 0x70) >> 5) & 2) == 0 || (callee->pragstat & 0x40000) != 0) &&
                            (((AT8(n, 0x70) >> 5) & 1) == 0 || (callee->pragstat & 0x40000) == 0))
                            continue;
                    }
                }
                PogoInlineUndoPartialInlinee(callee->entry);
            }
        }
        if (FPogoSkipPGOPT == 0) {
            AT16(PogoCurCallSite, 0x34) = 0x3d;
            PogoFlag = 2;
            AT32(PogoCurCallSite, 0x18) = (unsigned)getmem(0, 0xf4);
            if (PogoIncrementalAllowed == 0)
                PogoInlinePruneCallSites();
            PogoPrepDynamicInfo();
            for (; order != 0; order = order->next) {
                if ((((SSR_FUNC*)order->sym)->cg->flags & 0x20000) == 0)
                    PogoInlineDecisions(((SSR_FUNC*)order->sym)->cg);
            }
            freememInl(0);
            freememInl(7);
            PogoPrepDecideSizeSpeed();
            PogoLayoutPlaceProcedures();
            PogoPrepUpdateProfile();
        }
        PogoDbUpdateProfileBufs();
        PogoFuncRec = 0;
        freememInl(0x13);
        for (n = CGnodes; n != 0; n = n->next) {
            if ((n->flags & 0x400) != 0) {
                SSR_FUNC* e = n->entry;
                int id = PogoDbLookupId(e->key, 0xfffff, *(unsigned*)AT32(e->module, 0x2d8));
                if (id != 0 && PogoDbReadPartialInlinees(id) == 0 && BottomOpt != 0 && e->cg != 0 &&
                    (e == e->cg->entry || (PogoMasterFlag == 1 && SSRF_ORIGENTRY(e) == e->cg->entry)))
                    e->cg->flags &= 0xfffffbff;
            }
        }
    }
}

/* 0x10c99100 PogoCreateFinalOrder  regs: out in the third argument (stack) */
void __fastcall PogoCreateFinalOrder(SYMLIST** out)
{
    SSR_FUNC* e;
    SYMLIST* last = 0;
    if (Eentry_list != 0) {
        e = Eentry_list;
        do {
            SYMLIST* cell = last;
            if ((AT8(e->module, 0x444) & 4) == 0) {
                cell = (SYMLIST*)getmem(0x11, 8);
                cell->next = last;
                cell->sym = (SYM*)e;
                last = cell;
                e->cg->flags &= 0xffffffcf;
            }
            e = e->entryNext;
        } while (e != 0);
        *out = last;
        return;
    }
    *out = 0;
}

/* 0x10c99160 PogoDecorateFG */
void __fastcall PogoDecorateFG(FUNC* f)
{
    i64 cnt;
    if (PogoNoPGDData != 0) {
        TUPLE* ent = ((BLOCK*)f->fg->g.first)->first;
        while (ent != 0 && ent->u.h.kind != TK_ENTRY)
            ent = ent->u.h.next;
        if (ent->u.ins.line != 0) {
            LineOffset = ent->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        MultiByteToWideChar(0xfde9, 0, und_name_aux((SSR*)f->entry, 0, 1), -1, Tmp_wbufname, 0x1020);
        warning(1, 0x3b8, Tmp_wbufname, PogoPGDName);
    }
    if ((Globopt_flag == 0 || FWvmSafe != 0) && PogoFlag == 2) {
        PogoPrint("ERR:\t%s has global optimizations turned off; Pogo defeated\n", und_name_aux((SSR*)f->entry, 0, 1));
        PogoFlag = 0;
        goto strip0;
    }
    if (PogoFlag == 0) {
    strip0:
        PogoExpandValueProbes(f);
        PogoRemoveProbes(f);
        NOINL
        PogoRemoveIllegalTuples(f);
        INL
        return;
    }
    if (PogoFlag == 2) {
        PogoDat10d0ff9c = f;
        PogoDat10d0ffac = AT32(f->entry->cg, 0x86);
    } else if ((AT32(f->entry, 0xb0) & 0x500) == 0 && AT16(f->entry->cg, 0xa6) != 0) {
        Fpo_flag = 0;
    }
    PogoAnyLateFixupBranches = 0;
    PogoAnnotateTuples(f);
    if (PogoFlag == 1) {
        unsigned cksum = f->pogoChecksum;
        if (cksum == 0) {
            cksum = PogoFgComputeChecksumHelper(0, ((BLOCK*)f->fg->g.first)->first);
            if (cksum == 0)
                cksum = (unsigned)-1;
            f->pogoChecksum = cksum;
        }
        PogoDbWriteFunctionChecksum(cksum);
        PogoExpandValueProbes(f);
        AT16(PogoCurCallSite, 0x30) = AT16(PogoCurCallSite, 0x24);
        AT16(PogoCurCallSite, 0x32) = AT16(PogoCurCallSite, 0x28);
        if ((~(AT32(f->entry, 0xb0) >> 0xb) & 1) != 0)
            f->flags |= 0x800;
        goto fin;
    }
    if (PogoFlag == 0) {
    bad:
        if (PogoMasterFlag == 1) {
            warning(4, 0x3c0, und_namew((SSR*)f->entry, 0));
            PogoPrint("INF:\t%s won't be profiled (too big)\n", und_name_aux((SSR*)f->entry, 0, 1));
        } else {
            warning(1, 0x3b7, und_namew((SSR*)f->entry, 0));
            PogoPrint("ERR:\t%s has been edited; Pogo disabled\n", und_name_aux((SSR*)f->entry, 0, 1));
        }
        PogoFlag = 0;
        PogoExpandValueProbes(f);
    } else {
        if (PogoReadFG(f) == 0)
            goto bad;
        if (PogoReadCounts(f) == 0) {
            PogoProbedTupleMismatch(f);
            return;
        }
        PogoExpandValueProbes(f);
        if (PogoGetProfileCount(0, &cnt) != 0) {
            if (Globopt_flag == 0 || FWvmSafe != 0)
                PogoHaveCounts = 1;
            goto fin;
        }
        if (NoCodeGenPass == 0) {
            warning(1, 0x3c3, und_name_aux((SSR*)f->entry, 0, 1));
            PogoPrint("ERR:\t%s was not probed; Pogo disabled\n", und_name_aux((SSR*)f->entry, 0, 1));
        }
        PogoFlag = 0;
    }
    PogoRemoveProbes(f);
fin:
    PogoRemoveIllegalTuples(f);
    PogoTuplesAnnotated = 1;
}

/* 0x10c99450 PogoProbedTupleMismatch  regs: f esi */
__declspec(noinline) void PogoRemoveIllegalTuples(FUNC* f);
void __fastcall PogoProbedTupleMismatch(FUNC* f)
{
    CGNODE* cg = f->entry->cg;
    if (NoCodeGenPass != 0) {
        cg->flags &= 0xffffbfff;
        PogoFlakyChecksums = 1;
        if (PogoIncrementalEngaged == 0)
            PogoIncrementalEngaged = 1;
    }
    PogoFlag = 0;
    PogoExpandValueProbes(f);
    PogoRemoveProbes(f);
    PogoRemoveIllegalTuples(f);
}

/* 0x10c994b0 PogoAlwaysInline  regs: s eax */
int __fastcall PogoAlwaysInline(SSR_FUNC* s)
{
    CGNODE* cg;
    if (NoCodeGenPass != 0)
        return 0;
    cg = s->cg;
    if (cg != 0) {
        if ((AT32(s, 0xb0) & 0x60) == 0x20 && (AT32(s, 0xb0) & 1) == 0) {
            int n = MscNumFormalParameters((SSR*)s);
            if ((int)AT32(cg, 0x8e) - n - 1 <= 0xa)
                return (unsigned char)~AT8(s, 0x20) >> 7;
        }
    }
    return 0;
}

/* 0x10c99510 PogoShouldSpeculativeInline  regs: cg eax */
int __fastcall PogoShouldSpeculativeInline(CGNODE* cg, i64 count)
{
    SSR_FUNC* s = cg->entry;
    int n;
    if ((s->flags50 & 0x2000) != 0)
        return 1;
    if ((AT8(s, 0xb0) & 1) == 0) {
        n = AT32(cg, 0x8e) - AT32(cg, 0x92);
        if (PogoAlwaysInline(s) != 0)
            return 1;
        if (n < 1)
            return 1;
        if ((AT8(s, 0x20) & 0x80) == 0 && InlMightInlineEntry(s, 0) != 0 && Speed != 0 && n <= 0x64) {
            i64 w = (i64)AT32(cg, 0x92) * count;
            i64 total = *(i64*)((char*)PogoDbHdr + 0x48);
            if (total / 15 <= w) {
                if (total / 50 <= w / n)
                    return 1;
            }
        }
    }
    return 0;
}

/* 0x10c99610 PogoShouldNormalInline  regs: s eax */
int __fastcall PogoShouldNormalInline(SSR_FUNC* s, PROBEINFO* pi, int* out)
{
    if ((s->flags50 & 0x2000) != 0) {
        *out = 1;
        return 1;
    }
    return 0;
}

/* 0x10c99630 PogoIsScaledInlinee  regs: pi eax */
int __fastcall PogoIsScaledInlinee(PROBEINFO* pi, SSR_FUNC* s, int x)
{
    if ((s->flags50 & 0x2000) != 0 && (AT8(PogoFuncRec, 0x14) & 1) == 0)
        return 1;
    if (pi == 0)
        return 0;
    return (AT8(pi, 0x4a) >> 1) & 1;
}

/* local helper: the PGD function-record lookup the original inlined at each use; returns the record or 0 */
static int PogoLookupFuncRecFor(SSR_FUNC* callee, int flag)
{
    unsigned key = callee->key;
    unsigned* lm;
    PogoFuncRec = 0; PogoDataSetPtr = 0; PogoFuncRecFlag = flag;
    if (Ltcg == 0) {
        lm = (unsigned*)PogoDbGetLogicalModule();
    } else {
        lm = (unsigned*)AT32(callee->module, 0x2d8);
        if (lm == 0) {
            PogoFuncRecFlag = flag; PogoDataSetPtr = 0; PogoFuncRec = 0;
            return 0;
        }
    }
    {
        int id = PogoDbLookupId(key, 0xfffff, *lm);
        if (id == 0)
            return 0;
        if (PogoDbLocateFunctionRecord(id, &PogoFuncRec) == 0)
            return 0;
    }
    return PogoFuncRec != 0;
}

/* 0x10c99660 PogoAllowInline  regs: callee via the call tuple; f ecx */
NOINL
int __fastcall PogoAllowInline(FUNC* f, TUPLE* call, int* out1, int* out2)
{
    SSR_FUNC* callee;
    CGNODE* cg;
    PROBEINFO* site;
    TUPLE* leaf;
    int linear;
    unsigned dsid;
    i64 dummy;

    *out1 = 0;
    leaf = call->u.instr.src;
    if (leaf->u.h.kind == TK_CODEADDR) {
        callee = (SSR_FUNC*)leaf->u.sym.u.ssr;
    } else if (((1 << leaf->u.h.kind) & 0x1e) == 0 ||
               (callee = (SSR_FUNC*)leaf->u.sym.u.sym->base->ssr) == 0 ||
               (callee->attr & 0x400) == 0) {
        callee = 0;
    }
    if (PogoAlwaysInline(callee) != 0)
        return 1;
    cg = callee->cg;
    if ((cg->flags & 0x4000) == 0) {
        if (cg == 0 || (callee->flags50 & 0x2000) == 0) {
            if (PogoLookupFuncRecFor(callee, 1) == 0)
                return 0;
            if ((callee->cg->flags & 0x8000) != 0)
                return 0;
            callee->cg->flags |= 0x8000;
            warning(1, 0x3b9, und_namew((SSR*)callee, 0));
            PogoPrint("\tERR:\tinline function %s has been edited; Inlinee not inlined\n",
                      und_name_aux((SSR*)callee, 0, 1));
            return 0;
        }
        *out1 = 1;
        return 1;
    }
    if (PogoFlag == 2 && (FPogoNtoskrnl != 0 || FPogoKmode != 0) && (callee->flags50 & 0x2000) == 0 &&
        Function->entry->frameSize + callee->frameSize > 0xfff) {
        PogoLookupFuncRecFor(callee, 1);
        return 0;
    }
    site = (PROBEINFO*)call->u.ins.x20.pogo;
    if (site == 0) {
        if (cg == 0 || (callee->flags50 & 0x2000) == 0) {
            PogoPrint("WRN:\t%s in ", und_name_aux((SSR*)callee, 0, 1));
            PogoPrint("%s not a candidate because the call site wasn't profiled\n",
                      und_name_aux((SSR*)f->entry, 0, 1));
            return 0;
        }
        *out1 = 1;
        return 1;
    }
    if ((AT8(callee, 0xb0) & 0x60) == 0x20) {
        if (PogoQueryLinearFlowInlinee((SYMBOL*)f->entry, site) != 0)
            return 1;
        *out1 = (callee->flags50 >> 13) & 1;
        return *out1;
    }
    if (PogoLookupFuncRecFor(callee, 1) == 0) {
        PogoPrint("ERR:\tinline candidate %s in ", und_name_aux((SSR*)callee, 0, 1));
        PogoPrint("%s (call site %d) was not profiled\n", und_name_aux((SSR*)f->entry, 0, 1), AT32(site, 0x10));
        return 0;
    }
    {
        int scaled, wasInl;
        dsid = 0;
        if ((AT8(site, 0x4a) & 4) != 0 && callee->cg != 0 && PogoShouldNormalInline(callee, 0, out1) != 0)
            return 1;
        wasInl = (callee->flags50 >> 13) & 1;
        *out1 = wasInl;
        dsid = scaled = PogoIsScaledInlinee(site, callee, 0);
        if (scaled == 0) {
            CGEDGE* node;
            void* cs;
            if ((AT32(callee, 0xb0) & 0x100) != 0) {
                PogoPrint("WRN:\t%s in ", und_name_aux((SSR*)callee, 0, 1));
                PogoPrint("%s not an inline candidate (EE_POGONEVERINLINE)\n", und_name_aux((SSR*)f->entry, 0, 1));
                return 0;
            }
            node = (CGEDGE*)PogoCgFindCallGraphCallee(f->entry->cg, callee);
            if (node == 0 || (cs = PogoCgFindCallGraphCallSite((PGEDGE*)node, AT32(site, 0x10))) == 0) {
                PogoPrint("WRN:\t%s in ", und_name_aux((SSR*)callee, 0, 1));
                PogoPrint("%s is not a Pogo inline candidate because the call graph is incomplete (copy prop due to other inlining?)\n",
                          und_name_aux((SSR*)f->entry, 0, 1));
                AT8(site, 0x4a) |= 4;
            } else {
                if (AT32(cs, 8) != -1) {
                    dsid = AT32(AT32(site, 0), 0x14) + AT32(cs, 8);
                    goto have;
                }
                PogoPrint("WRN:\t%s in ", und_name_aux((SSR*)callee, 0, 1));
                PogoPrint("%s is not a Pogo inline candidate (recursion?)\n", und_name_aux((SSR*)f->entry, 0, 1));
                AT8(site, 0x4a) |= 4;
            }
        } else {
        have:
            if (wasInl == 0)
                goto after;
        }
        if (callee->cg == 0 || PogoShouldNormalInline(callee, 0, out1) == 0) {
            AT8(site, 0x4a) &= 0xfb;
            return 0;
        }
    after:
        if ((AT8(PogoFuncRec, 0x14) & 1) == 0) {
            if (*out1 != 0)
                return 1;
        } else {
            if (PogoLocateDataSet(dsid) == 0) {
                if (*out1 == 0)
                    return 0;
                PogoLocateDataSet(0);
                AT8(site, 0x4a) |= 4;
                return 1;
            }
            {
                int partial = 0;
                CGNODE* c2n = callee->cg;
                if (BottomOpt != 0 && c2n != 0 &&
                    (callee == c2n->entry || (PogoMasterFlag == 1 && SSRF_ORIGENTRY(callee) == c2n->entry)) &&
                    ((c2n->flags >> 10) & 1) != 0 && PogoInlineReadPartialInlinee(callee, dsid) != 0)
                    partial = 1;
                *out2 = partial;
            }
            if (*out1 != 0)
                return 1;
            if (scaled != 0)
                return 1;
            scaled = (*PogoDataSetPtr & 0x40000000) != 0;
        }
        return scaled != 0;
    }
}
INL

/* 0x10c99bb0 PogoInlineWarn */
void __fastcall PogoInlineWarn(FUNC* f, TUPLE* call, char* why)
{
    TUPLE* leaf = call->u.instr.src;
    SSR* callee;
    if (leaf->u.h.kind == TK_CODEADDR)
        callee = leaf->u.sym.u.ssr;
    else if (((1 << leaf->u.h.kind) & 0x1e) != 0) {
        callee = leaf->u.sym.u.sym->base->ssr;
        if (callee == 0 || (callee->attr & 0x400) == 0)
            callee = 0;
    } else
        callee = 0;
    PogoPrint("ERR:\tPogo wants to inline %s into ", und_name_aux(callee, 0, 1));
    PogoPrint("%s but can't: %s\n", und_name_aux((SSR*)f->entry, 0, 1), why);
}

/* 0x10c99c20 PogoCreateCallSite  regs: inl eax (the inlinee) */
NOINL
int __fastcall PogoCreateCallSite(FUNC* inl, FUNC* caller, TUPLE* call)
{
    PROBEINFO* site;
    CALLSITE* ncs;
    TUPLE* t;
    TUPLE* entryT;
    TUPLE* exitT;
    CGNODE* cg;
    unsigned path;
    int scaled;

    for (exitT = ((BLOCK*)inl->fg->g.last)->end->u.ins.prev; exitT != 0 && exitT->u.h.kind != TK_EXIT;
         exitT = exitT->u.ins.prev)
        ;
    for (entryT = ((BLOCK*)inl->fg->g.first)->first->u.h.next; entryT != 0 && entryT->u.h.kind != TK_ENTRY;
         entryT = entryT->u.h.next)
        ;
    if ((AT8(inl->entry, 0xb0) & 0x60) == 0x20) {
        PogoPrint("INL:\tInlining %s (%d instrs) into ", und_name_aux((SSR*)inl->entry, 0, 1),
                  AT32(inl->entry->cg, 0x8e));
        PogoPrint("%s (linear flow)\n", und_name_aux((SSR*)caller->entry, 0, 1));
        goto probes;
    }
    cg = inl->entry->cg;
    site = (PROBEINFO*)call->u.ins.x20.pogo;
    if ((cg->flags & 0x4000) == 0) {
        PogoFlag = 0;
        InlPGODisableParent = 1;
        PogoExpandValueProbes(inl);
        PogoRemoveProbes(inl);
        PogoRemoveIllegalTuples(inl);
        return 1;
    }
    if ((AT8(site, 0x4a) & 4) == 0) {
        SSR_FUNC* fe = (SSR_FUNC*)TupGetCallFeSym(call);
        CGEDGE* node;
        CGSITE* cs;
        if (PogoIsScaledInlinee(site, fe, 0) != 0)
            goto scaledcase;
        node = (CGEDGE*)PogoCgFindCallGraphCallee(caller->entry->cg, fe);
        for (cs = (CGSITE*)AT32(node, 8); cs != 0; cs = cs->next)
            if (cs->id == AT32(site, 0x10))
                break;
        path = AT32(((CALLSITE*)site->cs), 0x14) + cs->count;
        scaled = 0;
    } else {
    scaledcase:
        path = AT32(cg, 0x86);
        scaled = 1;
        FPogoHasScaledInlinee = 1;
    }
    PogoPrint("INL:\tInlining %s (%d instrs) into ", und_name_aux((SSR*)inl->entry, 0, 1), AT32(inl->entry->cg, 0x8e));
    PogoPrint("%s at call site %d", und_name_aux((SSR*)caller->entry, 0, 1), AT32(site, 0x10));
    if ((inl->entry->flags50 & 0x2000) == 0) {
        if ((AT8(site, 0x4a) & 4) != 0 || (AT8(site->cs, 0x38) & 1) != 0)
            PogoPrint(" [normal inline]\n");
        else if ((AT8(site, 0x4a) & 2) != 0)
            PogoPrint(" [vcall inline]\n");
        else
            PogoPrint(" (path %u)\n", path);
    } else {
        PogoPrint(" [force inline]\n");
    }
    ncs = (CALLSITE*)getmem(0, 0x40);
    ncs->id = AT32(site, 0x10);
    ncs->func = inl;
    ncs->parent = site->cs;
    AT32(ncs, 0x14) = path;
    {
        unsigned fl = (scaled != 0 || (AT8(site->cs, 0x38) & 1) != 0) ? 1 : 0;
        AT32(ncs, 0x38) ^= (AT32(ncs, 0x38) ^ fl) & 1;
        scaled = fl;
    }
    PogoCurCallSite = ncs;
    PogoAnnotateTuples(inl);
    PogoProbeEntry(inl);
    if (PogoReadSimpleProbes() != 0 && PogoValReadValueCounts(inl) != 0)
        PogoReadPBI();
    PogoExpandValueProbes(inl);
    PogoRemoveIllegalTuples(inl);
    {
        unsigned lo = *(unsigned*)AT32(PogoCurCallSite, 0x1c);
        unsigned hi = ((unsigned*)AT32(PogoCurCallSite, 0x1c))[1];
        if ((lo & hi) != 0xffffffff) {
            AT32(ncs, 8) = lo;
            AT32(ncs, 0xc) = hi;
        }
    }
    if (scaled != 0)
        PogoPlaceScaleProbes(entryT, exitT->u.ins.prev);
probes:
    PogoInsertCallProbe(call, exitT, 1);
    PogoInsertCallProbe(call, entryT->u.h.next, 0);
    return 1;
}
INL

/* 0x10c99f00 PogoShouldAbortInline  regs: f esi */
NOINL
int __fastcall PogoShouldAbortInline(FUNC* f)
{
    if (PogoAlwaysInline(f->entry) != 0) {
        TUPLE* t;
        for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != 0; t = t->u.h.next)
            if (t->u.h.kind == TK_CALL)
                return 1;
    }
    return 0;
}
INL

/* 0x10c99f40 PogoInsertCallProbe  regs: call eax, which ebx (0 entry, 1 exit) */
int __fastcall PogoInsertCallProbe(TUPLE* call, TUPLE* before, int which)
{
    PROBEINFO* site = (PROBEINFO*)call->u.ins.x20.pogo;
    TUPLE* p;
    i64 cnt;
    if (site == 0 || (AT8(site, 0x4a) & 2) != 0 || (AT8(site, 0x49) & 0x20) != 0)
        return 0;
    PogoCurCallSite = site->cs;
    if (PogoGetCallInfoCount(site, 0, &cnt) == 0)
        return 0;
    p = (TUPLE*)TupMakeProbe(0);
    AT32(p->u.ins.x20.probe, 8) = AT32(site, 8) + AT8(site, 0x48) * 2 + which;
    p->u.ins.prev = before->u.ins.prev;
    before->u.ins.prev = p;
    p->u.h.next = before;
    p->u.ins.prev->u.h.next = p;
    if (which == 1)
        AT32(p->u.ins.x20.probe, 0x18) |= 2;
    return 1;
}

/* 0x10c99fd0 PogoLowerProbes */
void __fastcall PogoLowerProbes(FUNC* f)
{
    int canBind = 1;
    FPogoFreeWheelingProbeRemove = 1;
    if (PogoFlag == 1) {
        freememInl(7);
        PogoCheckBranches(f);
        PogoMdAddProbeInterf(f);
        FgBuildFlowGraphMinimal(f);
        if ((~(AT32(f->entry, 0xb0) >> 0xb) & 1) != 0) {
            PogoPlacePathProbes(f);
            if ((AT32(f, 0xac) & 0x100000) != 0 || (f->entry->flags & 0x1000) != 0) {
                BLOCK* b;
                FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
                FgFindDominatorsGraph(f->fg);
                LgFindLoops(f, 0);
                LgFindReachableGraph(f->fg);
                canBind = PogoCanBindProbesInLoops(f->loops, f);
                if (canBind != 0) {
                    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
                        AT32(b, 0x15c) = 0;
                }
            }
        }
        PogoFgWriteFinalFG(f);
        if ((~(AT32(f->entry, 0xb0) >> 0xb) & 1) == 0) {
            PogoWriteFunctionInfo(f, 0, 0);
        } else {
            FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
            PogoPlaceNonBranchProbes(f);
            if (canBind == 0) {
                PogoProbeBranches(f);
                PogoLowerProbeTuples(f);
            } else {
                PogoBindProbes(f);
                PogoLowerProbeTuples(f);
            }
        }
        FgFreeExistingGraph(f);
        freememInl(7);
    }
}

/* 0x10c9a160 PogoCanBindProbesInLoops */
int __fastcall PogoCanBindProbesInLoops(LOOP* l, FUNC* f)
{
    while (1) {
        unsigned n;
        if (l == 0)
            return 1;
        if (PogoCanBindProbesInLoops(l->child, f) == 0)
            break;
        if (Globopt_flag != 0 && FWvmSafe == 0 && LgCanMakeLandingPad(l, f) == 0)
            break;
        n = l->head->number;
        if ((l->tail->reach->bits[n >> 6] & BIT_masks[n & 0x3f]) == 0)
            break;
        l = l->next;
    }
    return 0;
}

/* 0x10c9a1f0 PogoAnnotateTuples */
void __fastcall PogoAnnotateTuples(FUNC* f)
{
    CALLSITE* cs = CURCS;
    CGNODE* callerCg = f->entry->cg;
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    int callCount = 0;

    cs->probes = 1;
    cs->vprobes = 1;
    while (t != end) {
        TUPLE* cur = t;
        unsigned kind, op;
        t = cur->u.h.next;
        if (cur->u.ins.line != 0) {
            LineOffset = cur->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        kind = cur->u.h.kind;
        op = cur->u.h.opcode;
        cs = CURCS;
        if (kind == TK_BRANCH &&
            (cur->u.br.ccsetters != 0 || op == 0x2c6 ||
             (op > 0x315 && op < 0x477 && op != 0x381 && op != 0x399 && op != 0x408 && op != 0x409))) {
            if (op != 0x2c6) {
                TUPLE* def = cur->u.instr.src->u.h.next->u.sym.u.sym->def;
                TY ty = def->u.h.type;
                if (TY_SIZE(ty) == 8 && (TY_CLASS(ty) != 5 || def->u.instr.src->u.h.kind == TK_FCONST)) {
                    FPogoAnyIntrinsics = 1;
                    PogoAnyLateFixupBranches = 1;
                }
                {
                    int id = cs->probes;
                    cs->probes = id + 4;
                    PogoSetBranchInfo(cur, 0, id);
                }
            }
            continue;
        }
        if (op == 0x2c9) {
            PogoSwMarkSwitch(cur);
            continue;
        }
        if (op - 0x2ad <= 2) {
            if (((1 << TY_CLASS(cur->u.h.type)) & 0x1e) != 0 && TY_SIZE(cur->u.h.type) < 5) {
                PROBEINFO* pi;
                int id = cs->vprobes;
                cs->vprobes = id + 2;
                pi = (PROBEINFO*)getmem(0, 0x50);
                pi->cs = CURCS;
                pi->type = 0x14;
                cur->u.ins.x20.pogo = pi;
                pi->id = id;
                PogoAddValueProbe(cur, pi->id);
            }
            continue;
        }
        if (op == 0x2d1) {
            TUPLE* p = TupMakeProbe(4);
            TUPLE* n;
            AT32(p->u.ins.x20.probe, 8) = CURCS->probes++;
            n = cur->u.h.next;
            p->u.h.next = n->u.h.next;
            n->u.h.next = p;
            p->u.ins.prev = n;
            p->u.h.next->u.ins.prev = p;
            p = TupMakeProbe(4);
            AT32(p->u.ins.x20.probe, 8) = CURCS->probes++;
            p->u.h.next = cur->u.h.next;
            cur->u.h.next = p;
            p->u.ins.prev = cur;
            p->u.h.next->u.ins.prev = p;
            continue;
        }
        if (kind == TK_EHINSTR && (op == 0x2d5 || op == 0x2d0 || op == 0x2d3 || op == 0x2e0)) {
            PROBEINFO* pi;
            int id = cs->probes++;
            pi = (PROBEINFO*)getmem(0, 0x50);
            pi->cs = CURCS;
            pi->type = 4;
            cur->u.ins.x20.pogo = pi;
            pi->id = id;
            continue;
        }
        if (op == 0x2c1) {
            PogoAnnotateCatchRet(cur);
            continue;
        }
        if (kind == TK_CALL) {
            PROBEINFO* pi;
            SSR_FUNC* fe;
            int id;
            if (PogoIgnoreCallTuple(cur) != 0) {
                if (PogoFlag == 2)
                    PogoTupRemoveCallAndArgs(cur);
                continue;
            }
            id = cs->probes;
            cs->probes = id + 4;
            callCount++;
            pi = PogoSetCallIntrInfo(cur, id);
            pi->callNo = callCount;
            fe = (SSR_FUNC*)TupGetCallFeSym(cur);
            if (fe == 0) {
                int v = cs->vprobes++;
                pi->vprobe = v;
                PogoAddValueProbe(cur, v);
            } else if (PogoFlag == 1 && callerCg != 0) {
                CGEDGE* edge = (CGEDGE*)PogoCgFindCallGraphCallee(callerCg, fe);
                if (edge != 0) {
                    CGSITE* site = (CGSITE*)PogoCgFindCallGraphCallSite((PGEDGE*)edge, callCount);
                    unsigned sc;
                    if (PogoAlwaysInline(fe) == 0) {
                        AT8(pi, 0x49) ^= (((edge->node->flags >> 12) << 4) ^ AT8(pi, 0x49)) & 0x10;
                        sc = (fe->attr >> 5) & 0xf;
                        AT8(pi, 0x49) ^= ((((sc == 5 || sc == 3 || (fe->attr & 0x400) != 0) ? 1 : 0) * 4) ^ AT8(pi, 0x49)) & 4;
                        if (site->count != -1 && NoCodeGenPass == 0) {
                            if ((edge->node->flags & 0x2000) == 0 ||
                                InlCallTupleIsCandidate(cur, f, (f->entry->flags >> 12) & 1, 0, 1) == 0)
                                site->count = -1;
                            else
                                AT8(pi, 0x49) |= 8;
                        }
                    } else {
                        AT8(pi, 0x49) |= 0x20;
                    }
                }
            }
            continue;
        }
        if (op == 0x2c2) {
            int id = cs->probes;
            PROBEINFO* pi;
            cs->probes = id + 4;
            callCount++;
            pi = PogoSetCallIntrInfo(cur, id);
            AT8(pi, 0x49) |= 0x40;
            pi->callNo = callCount;
            continue;
        }
        if (PogoFlag == 2 && op == 0x2c3) {
            PROBEINFO* pi = PogoAllocProbeInfo(0x17);
            TRYREC* tr;
            cur->u.ins.x20.pogo = pi;
            for (tr = Trylist; tr != 0; tr = tr->next) {
                if (tr->type == 2 && tr->tuple == cur) {
                    pi->callNo = (int)tr->label->tuple;
                    break;
                }
            }
            continue;
        }
        if (kind == TK_INTRINSIC) {
            int produces;
            if (PogoMdIntrinIsCall(cur->u.intrin.intrin) != 0 || CgiIntrinProducesFlow(cur->u.intrin.intrin) != 0) {
                PROBEINFO* pi;
                int id;
                if (CgiIntrinProducesFlow(cur->u.intrin.intrin) != 0)
                    FPogoAnyIntrinsics = 1;
                id = CURCS->probes;
                CURCS->probes = id + 4;
                callCount++;
                pi = PogoSetCallIntrInfo(cur, id);
                pi->callNo = callCount;
            }
        }
    }
    cs = CURCS;
    AT16(cs, 0x34) = 0x3d;
    cs->table = (void**)getmem(0, 0xf4);
    if (PogoFlag == 1) {
        TUPLE* x;
        for (x = ((BLOCK*)f->fg->g.first)->first; x != 0; x = x->u.h.next) {
            PROBEINFO* pi;
            if ((x->u.h.iflags & 1) != 0 && (pi = (PROBEINFO*)x->u.ins.x20.pogo) != 0 && pi->type == 0x13) {
                CALLSITE* ics = pi->cs;
                unsigned id = pi->id;
                unsigned bucket = id % AT16(ics, 0x34);
                POGOBR* n = (POGOBR*)getmem(0, 0x18);
                n->f0c = 0;
                n->f14 = 0;
                n->id16 = (unsigned short)id;
                n->b10 = (unsigned char)pi->b14;
                n->f08 = pi->callNo;
                n->next = ics->table[bucket];
                ics->table[bucket] = n;
            }
        }
        cs = CURCS;
    }
    if ((unsigned)(unsigned short)cs->probes != (unsigned)cs->probes ||
        (unsigned)(unsigned short)cs->vprobes != (unsigned)cs->vprobes) {
        AT32(f->entry, 0xb0) |= 0x980;
        PogoFlag = 0;
    }
}

/* 0x10c9a790 PogoAnnotateCatchRet */
void __fastcall PogoAnnotateCatchRet(TUPLE* cr)
{
    TUPLE* lab = ((SSR_LABEL*)cr->u.instr.src->u.sym.u.ssr)->tuple;
    TUPLE* tgt = lab;
    TUPLE* ref = lab->u.label.refs;
    TUPLE* nxt;

    for (;;) {
        TUPLE* node;
        if (ref == 0)
            goto have;
        node = ref->u.brl.tup;
        if (node->u.h.kind == TK_CASE)
            node = node->u.cs.sw;
        if (node->u.h.opcode != 0x2c1)
            break;
        ref = ref->u.h.next;
    }
    {
        SSR_LABEL* nl = newlabel();
        TUPLE* nt;
        TUPLE* node;
        nt = (TUPLE*)TupSizeFreeList[0x38];
        if (nt != 0) {
            TupSizeFreeList[0x38] = AT32(nt, 0);
            memset(nt, 0, 0x38);
        } else {
            nt = (TUPLE*)TupSizeFreeList[0x3c];
            if (nt != 0) {
                TupSizeFreeList[0x3c] = AT32(nt, 0);
                memset(nt, 0, 0x38);
            } else {
                nt = (TUPLE*)getmem(0, 0x38);
            }
        }
        AT8(nt, 8) = TK_LABEL;
        AT32(nt, 4) = 0x2f2;
        AT32(nt, 0x24) = (unsigned)nl;
        AT32(nl, 0x33) = (unsigned)nt;
        AT16(nt, 0x14) = 0;
        AT32(nt, 0x10) = AT32(lab, 0x10);
        AT32(lab, 0x10) = (unsigned)nt;
        AT32(nt, 0) = (unsigned)lab;
        AT32(AT32(nt, 0x10), 0) = (unsigned)nt;
        ref = lab->u.label.refs;
        while (ref != 0) {
            TUPLE* nx = ref->u.h.next;
            node = ref->u.brl.tup;
            if (node->u.h.kind == TK_CASE)
                node = node->u.cs.sw;
            ref = nx;
            if (node->u.h.opcode == 0x2c1)
                TupReplaceBranchTarget(node, nt, 0);
        }
        tgt = nt;
    }
have:
    nxt = tgt->u.h.next;
    if (nxt->u.h.kind != TK_EHINSTR || nxt->u.h.opcode != OPPROBE || AT32(nxt->u.ins.x20.probe, 4) != 4) {
        PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
        TUPLE* p;
        pi->type = 4;
        pi->cs = CURCS;
        p = (TUPLE*)TupSizeFreeList[0x34];
        if (p != 0) {
            TupSizeFreeList[0x34] = AT32(p, 0);
            memset(p, 0, 0x34);
        } else {
            p = (TUPLE*)TupSizeFreeList[0x38];
            if (p != 0) {
                TupSizeFreeList[0x38] = AT32(p, 0);
                memset(p, 0, 0x34);
            } else {
                p = (TUPLE*)getmem(0, 0x34);
            }
        }
        AT8(p, 9) |= 1;
        AT16(p, 0x14) = (unsigned short)LineOffset;
        AT32(p, 0x20) = (unsigned)pi;
        AT8(p, 8) = TK_EHINSTR;
        AT32(p, 4) = OPPROBE;
        AT16(p, 0xa) = 0x1004;
        AT32(pi, 8) = CURCS->probes++;
        AT32(p, 0) = AT32(tgt, 0);
        AT32(tgt, 0) = (unsigned)p;
        AT32(p, 0x10) = (unsigned)tgt;
        AT32(AT32(p, 0), 0x10) = (unsigned)p;
    }
}

/* 0x10c9a960 PogoRemoveIllegalTuples */
void __fastcall PogoRemoveIllegalTuples(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    while (t != end) {
        TUPLE* cur = t;
        TUPLE* next = cur->u.h.next;
        if (cur->u.h.opcode == OPILLEGAL)
            SduRemoveTuple(cur);
        cur = next;
        t = cur;
    }
}

/* 0x10c9a9a0 PogoProbeEntry */
void __fastcall PogoProbeEntry(FUNC* f)
{
    TUPLE* t;
    TUPLE* p;
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != 0 && t->u.h.kind != TK_ENTRY; t = t->u.h.next)
        ;
    if (t->u.ins.line != 0) {
        LineOffset = t->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    for (t = t->u.h.next; t != 0 && t->u.h.kind != TK_PRAGMA; t = t->u.h.next)
        ;
    if (t->u.h.opcode == OPPOGOPROLOGEND) {
        TUPLE* prag = t;
        t = t->u.h.next;
        prag->u.ins.prev->u.h.next = prag->u.h.next;
        prag->u.h.next->u.ins.prev = prag->u.ins.prev;
        TupFree(prag);
    }
    if (PogoFlag == 1 && (AT32(f->entry, 0xb0) & 0x500) == 0 && AT16(f->entry->cg, 0xa6) != 0) {
        p = TupMakeProbe(2);
        AT32(p->u.ins.x20.probe, 8) = 0;
        p->u.ins.prev = t->u.ins.prev;
        t->u.ins.prev = p;
        p->u.h.next = t;
        p->u.ins.prev->u.h.next = p;
    }
    {
        PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
        pi->type = 0;
        pi->cs = CURCS;
        p = TupAlloc(TK_EHINSTR);
        p->u.h.iflags |= 1;
        p->u.ins.line = (unsigned short)LineOffset;
        p->u.ins.x20.probe = pi;
        p->u.h.opcode = OPPROBE;
        p->u.h.type = 0x1004;
        pi->id = 0;
        p->u.ins.prev = t->u.ins.prev;
        t->u.ins.prev = p;
        p->u.h.next = t;
        p->u.ins.prev->u.h.next = p;
    }
}

/* 0x10c9aad0 PogoPlacePathProbes */
NOINL
void __fastcall PogoPlacePathProbes(FUNC* f)
{
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first;
    CGNODE* cg = f->entry->cg;
    SSR* ret;
    for (; t != 0; t = t->u.h.next) {
        PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
        if (t->u.h.kind == TK_CALL && pi != 0 && pi->type != 4 && (AT8(pi, 0x49) & 8) != 0) {
            TUPLE* leaf = t->u.instr.src;
            SSR_FUNC* callee;
            CGEDGE* edge;
            CGSITE* site;
            TUPLE* p;
            if (leaf->u.h.kind == TK_CODEADDR) {
                callee = (SSR_FUNC*)leaf->u.sym.u.ssr;
            } else if (((1 << leaf->u.h.kind) & 0x1e) == 0 ||
                       (callee = (SSR_FUNC*)leaf->u.sym.u.sym->base->ssr) == 0 ||
                       (callee->attr & 0x400) == 0) {
                callee = 0;
            }
            edge = (CGEDGE*)PogoCgFindCallGraphCallee(cg, (SSR*)callee);
            for (site = (CGSITE*)AT32(edge, 8); site != 0; site = site->next)
                if (site->num == AT32(pi, 0x10))
                    break;
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            ret = (SSR*)PogoGenInternalCall(t, (SSR*)callee);
            p = TupMakeProbe(0xb);
            AT32(p->u.ins.x20.probe, 0x18) = (unsigned)ret;
            AT32(p->u.ins.x20.probe, 0x1c) = ~(cg->flags >> 13) & 1;
            AT32(p->u.ins.x20.probe, 0x24) = AT32(cg, 0x8a);
            AT32(p->u.ins.x20.probe, 0x20) = site->count;
            p->u.ins.prev = t->u.ins.prev;
            t->u.ins.prev = p;
            p->u.h.next = t;
            p->u.ins.prev->u.h.next = p;
        }
    }
}
INL

/* 0x10c9ac10 PogoGenInternalCall  regs: callee eax */
SSR* __fastcall PogoGenInternalCall(TUPLE* call, SSR* callee)
{
    SSR* internal = (SSR*)AT32(callee, 0xac);
    TUPLE* old = call->u.instr.src;
    TUPLE* n;
    if (old->u.h.kind == TK_CODEADDR) {
        old->u.sym.u.ssr = internal;
        return internal;
    }
    n = TupAlloc(TK_CODEADDR);
    n->u.h.opcode = OPEXTERNAL;
    n->u.h.type = TyPtrType;
    n->u.sym.u.ssr = internal;
    TupReplaceSrc(call, old, n);
    return internal;
}

/* 0x10c9ac70 PogoCallNeedsProbes */
int __fastcall PogoCallNeedsProbes(TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    if (pi != 0) {
        if (t->u.h.kind == TK_INTRINSIC) {
            if (t->u.intrin.intrin == 0x6d9)
                return 0;
        } else if (t->u.h.kind == TK_CALL && t->u.ins.x20.pogo != 0 && pi->type == 4 && (AT8(pi, 0x18) & 8) != 0) {
            return 0;
        }
        if ((AT8(pi, 0x49) & 0x20) == 0) {
            SSR_FUNC* callee;
            if ((Function->entry->flags & 0x1000) == 0 && (Function->flags & 0x140000) == 0 &&
                (callee = (SSR_FUNC*)TupGetCallFeSym(t), AT32(pi, 0x14) == 0 && callee != 0 &&
                 (callee->attr & 0x4000) != 0) &&
                (AT32(callee, 0xb0) & 0x200) != 0)
                return callee == Entry;
            return 1;
        }
    }
    return 0;
}

/* local macro: a branch tuple that carries a condition (the test that appears at the head of PogoAnnotateTuples):
   ccsetters, OPGOTO-like 0x2c6, or a machine-level jcc opcode that is not one of the four exceptions */
#define POGO_COND_BRANCH(t) \
    ((t)->u.br.ccsetters != 0 || (t)->u.h.opcode == 0x2c6 || \
     ((t)->u.h.opcode > 0x315 && (t)->u.h.opcode < 0x477 && (t)->u.h.opcode != 0x381 && \
      (t)->u.h.opcode != 0x399 && (t)->u.h.opcode != 0x408 && (t)->u.h.opcode != 0x409))

/* 0x10c9ad00 PogoPlaceNonBranchProbes  regs: f ebx */
void __fastcall PogoPlaceNonBranchProbes(FUNC* f)
{
    BLOCK* b;
    int n;
    PogoProbeEntry(f);
    for (b = (BLOCK*)f->fg->g.first; b != 0; ) {
        BLOCK* cur = b;
        TUPLE* t = cur->end->u.ins.prev;
        int split = 0;
        b = (BLOCK*)cur->n.next;
        if (t == cur->first)
            continue;
        do {
            unsigned char kind = t->u.h.kind;
            int doExcept = 0;
            if (kind == TK_EHINSTR) {
                if (t->u.h.opcode != OPPROBE)
                    doExcept = 1;
            } else if (kind == TK_INTRINSIC) {
                if (t->u.intrin.intrin == 0x6d9)
                    doExcept = 1;
            } else if (kind == TK_CALL) {
                PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
                if (pi != 0) {
                    if (pi->type == 4 && (AT8(pi, 0x18) & 8) != 0)
                        doExcept = 1;
                } else {
                    goto next;
                }
            } else {
                goto next;
            }
            if (doExcept && t->u.ins.x20.pogo != 0) {
                if (t->u.ins.line != 0) {
                    LineOffset = t->u.ins.line;
                    LineNumber = f->baseLine + LineOffset;
                }
                PogoProbeExcept(t, cur, f);
            } else if (kind == TK_CALL) {
                if (PogoCallNeedsProbes(t) != 0) {
                    split = 1;
                    if (t->u.ins.line != 0) {
                        LineOffset = t->u.ins.line;
                        LineNumber = f->baseLine + LineOffset;
                    }
                    PogoProbeCall(cur, t);
                }
            }
        next:
            t = t->u.ins.prev;
        } while (t != cur->first);
        if (split) {
            TUPLE* at = cur->end;
            BLOCK* nb;
            while (!(at->u.h.kind == TK_EHINSTR && at->u.h.opcode == OPPROBE && AT32(at->u.ins.x20.probe, 4) == 1))
                at = at->u.ins.prev;
            nb = FgSplitBlock(f, cur, at);
            nb->n.succs = cur->n.succs;
            cur->n.succs = 0;
            {
                GREDGE* e;
                for (e = nb->n.succs; e != 0; e = e->next_succ)
                    e->src = (GRNODE*)nb;
            }
            FgAddArc(f, cur, nb);
            cur->n.flags |= 0x10;
        }
    }
    n = 0;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->number = n++;
    if (n >= 0x7fffffff) {
        MultiByteToWideChar(0xfde9, 0, f->entry->name, -1, Tmp_wbufname, 0x1020);
        fatal(0x35, Tmp_wbufname);
    }
    FgBlockCount = n;
}

/* 0x10c9af00 PogoProbeExcept  regs: t eax */
void __fastcall PogoProbeExcept(TUPLE* t, BLOCK* b, FUNC* f)
{
    PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
    TUPLE* p;
    pi->type = 4;
    pi->cs = CURCS;
    p = TupAlloc(TK_EHINSTR);
    p->u.h.iflags |= 1;
    p->u.h.opcode = OPPROBE;
    p->u.h.type = 0x1004;
    p->u.ins.line = (unsigned short)LineOffset;
    p->u.ins.x20.pogo = pi;
    pi->id = AT32(t->u.ins.x20.pogo, 8);
    p->u.ins.region = Wvm_flag != 0 ? 0 : (REGION*)TupGetRegion(t);
    p->u.h.next = t->u.h.next;
    t->u.h.next = p;
    p->u.ins.prev = t;
    p->u.h.next->u.ins.prev = p;
    AT32(p->u.ins.x20.probe, 0x18) |= 1;
    switch (t->u.h.opcode) {
    case 0x2cf: case 0x2d1: case 0x2d3: case 0x2d5: case 0x2df: case 0x2e0:
        if ((AT32(f->entry, 0xb0) & 0x500) == 0 && AT16(f->entry->cg, 0xa6) != 0)
            PogoProbeExceptEntry(f, p);
    }
}

/* 0x10c9aff0 PogoProbeCall  regs: eax b, edi t (the call) */
void __fastcall PogoProbeCall(BLOCK* b, TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    TUPLE* p;
    TUPLE* where;
    PROBEINFO* pi2;
    TUPLE* q;
    if (AT32(pi, 0x14) != 0) {
        p = TupMakeProbe(8);
        AT32(p->u.ins.x20.probe, 8) = AT32(pi, 0x14);
        AT32(p->u.ins.x20.probe, 0x18) = 9;
        TupAppendSrc(p, t->u.instr.src);
    } else {
        p = TupMakeProbe(1);
        AT32(p->u.ins.x20.probe, 8) = pi->id + AT8(pi, 0x48) * 2;
    }
    where = t->u.ins.prev;
    if (where->u.h.kind == TK_EHINSTR && where->u.h.opcode == OPPROBE && AT32(where->u.ins.x20.probe, 4) == 0xb)
        where = where->u.ins.prev;
    p->u.h.next = where->u.h.next;
    where->u.h.next = p;
    p->u.ins.prev = where;
    p->u.h.next->u.ins.prev = p;
    pi2 = (PROBEINFO*)getmem(0, 0x50);
    pi2->cs = CURCS;
    pi2->type = 1;
    q = TupAlloc(TK_EHINSTR);
    q->u.h.iflags |= 1;
    q->u.ins.x20.pogo = pi2;
    q->u.h.opcode = OPPROBE;
    q->u.h.type = 0x1004;
    q->u.ins.line = (unsigned short)LineOffset;
    pi2->id = pi->id + 1 + AT8(pi, 0x48) * 2;
    q->u.h.next = t->u.h.next;
    t->u.h.next = q;
    q->u.ins.prev = t;
    q->u.h.next->u.ins.prev = q;
}

/* 0x10c9b0d0 PogoBindCallProbe  regs: t eax */
void __fastcall PogoBindCallProbe(BLOCK* b, TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    if (pi != 0) {
        TUPLE* callee = (TUPLE*)AT32(pi, 0x20);
        if (callee != 0 && (AT8(callee->u.ins.x20.probe, 0x16) & 0x80) != 0 && PogoCallNeedsProbes(t) != 0) {
            TUPLE* before;
            TUPLE* after;
            TUPLE* where;
            for (before = t->u.ins.prev; before != 0 && before->u.h.kind != TK_EHINSTR; before = before->u.ins.prev)
                ;
            for (after = t->u.h.next; after != 0 && after->u.h.kind != TK_EHINSTR; after = after->u.h.next)
                ;
            AT32(before->u.ins.x20.probe, 4) = 0xe;
            AT32(before->u.ins.x20.probe, 0x18) = AT32(pi, 0x28);
            AT16(before->u.ins.x20.probe, 0x24) = (short)(AT16(pi, 8) + 2);
            AT32(after->u.ins.x20.probe, 4) = 0xe;
            AT32(after->u.ins.x20.probe, 0x18) = AT32(pi, 0x2c);
            AT16(after->u.ins.x20.probe, 0x24) = (short)(AT16(pi, 8) + 3);
            where = PogoMdFallThroughProbeLoc(callee);
            NOINL
            PogoPlaceMultiProbeAssignments(0, where, before, callee);   // loop: unused, dropped by /LTCG; what was passed is not visible
            PogoPlaceMultiProbeAssignments(0, where, after, callee);
            INL
        }
    }
}
/* 0x10c9b1a0 PogoPlaceMultiProbeAssignments  regs: a eax */
PROBE_STATIC void __fastcall PogoPlaceMultiProbeAssignments(GLOOP* loop, TUPLE* a, TUPLE* probe, TUPLE* c)
{
    TUPLE* v = a;
    if (a != c)
        v = c;
    else if (AT32(probe->u.ins.x20.probe, 4) != 0xe)
        v = probe;
    AT32(probe->u.ins.x20.probe, 0x1c) = (unsigned)v;
    AT32(probe->u.ins.x20.probe, 0x20) = AT32(c->u.ins.x20.probe, 0x28);
}

/* 0x10c9b1e0 PogoComputeArcProbeTypes  regs: f eax; types is the third (stack) argument */
void __fastcall PogoComputeArcProbeTypes(FUNC* f, int* types)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* last = b->end->u.ins.prev;
        if (last->u.h.kind == TK_SWITCH ||
            (last->u.h.opcode == 0x10 &&
             (last->u.instr.src->u.h.kind != TK_CODEADDR ||
              last->u.instr.src->u.sym.u.ssr->cls != 3 ||
              ((SSR_LABEL*)last->u.instr.src->u.sym.u.ssr)->tuple == 0))) {
            GREDGE* e;
            for (e = b->n.succs; e != 0; e = e->next_succ)
                types[((ARC*)e)->number] = -1;
        } else if (last->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(last)) {
            ARC* e1 = (ARC*)b->n.succs;
            ARC* e2 = (ARC*)e1->e.next_succ;
            ARC* fall = e2;
            ARC* taken = e1;
            if ((BLOCK*)e2->e.dst != (BLOCK*)b->n.next) {
                fall = e1;
                taken = e2;
            }
            if (last->u.h.opcode == 0x2c6) {
                types[taken->number] = -1;
                types[fall->number] = 0;
            } else {
                PROBEINFO* pi = (PROBEINFO*)last->u.ins.x20.pogo;
                int kind = AT32(pi, 0x10);
                if (kind < 3) {
                    unsigned fl = AT16(pi, 0x16);
                    int ty;
                    if ((signed char)fl < 0) {
                        LOOP* lp = b->loop;
                        if (lp == 0 || b == lp->tail) {
                            AT16(pi, 0x16) = fl & 0xff7f;
                        } else {
                            TUPLE* x;
                            for (x = ((TUPLE*)AT32(pi, 0x28))->u.ins.prev; x != 0; x = x->u.ins.prev) {
                                if (x->u.h.kind == TK_BLOCK) {
                                    LOOP* l2 = x->u.ins.x20.bb->loop;
                                    if (l2 != 0) {
                                        if (l2 == lp || LgIsParentLoop(l2, lp) == 0)
                                            AT16(pi, 0x16) = fl & 0xff7f;
                                    }
                                    break;
                                }
                            }
                        }
                    }
                    fl = AT16(pi, 0x16);
                    if ((signed char)fl < 0) {
                        POGOBRANCHINFO* bi = PBI_OF(pi);
                        if (bi != 0)
                            AT32(bi, 0x14) = 1;
                        ty = 2;
                    } else if ((fl & 0x200) == 0) {
                        if ((fl & 4) == 0)
                            ty = (~fl & 1) * 4;
                        else
                            ty = 5;
                    } else {
                        ty = 2;
                    }
                    types[taken->number] = ty;
                    fl = AT16(pi, 0x16);
                    if ((fl & 0x400) == 0) {
                        if ((fl & 8) == 0)
                            types[fall->number] = (~fl & 2) * 2;
                        else
                            types[fall->number] = 5;
                    } else {
                        types[fall->number] = 2;
                    }
                } else {
                    LOOP* lp = b->loop;
                    ARC* x = fall;
                    ARC* y = taken;
                    if (lp != 0 && ((BLOCK*)taken->e.dst)->loop != lp &&
                        (((BLOCK*)taken->e.dst)->loop == 0 || LgIsParentLoop(((BLOCK*)taken->e.dst)->loop, lp) == 0) &&
                        lp->exits != 0 && lp->exits->next == 0) {
                        x = taken;
                        y = fall;
                    }
                    /* x gets the "-1" role below, y the other */
                    if (kind == 3) {
                        types[x->number] = -1;
                        types[y->number] = 0;
                    } else {
                        if ((AT8(pi, 0x16) & 1) != 0)
                            types[x->number] = -1;
                        if ((AT8(pi, 0x16) & 2) != 0)
                            types[y->number] = -1;
                    }
                }
            }
        }
        if ((b->n.flags & 0x10) != 0)
            types[((ARC*)b->n.succs)->number] = -1;
    }
}

/* 0x10c9b4e0 PogoProbeBranches  regs: f ebx */
void __fastcall PogoProbeBranches(FUNC* f)
{
    BLOCK* b;
    int* types;
    FgBuildFlowGraph(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgNumberArcs(f);
    types = (int*)getmem(7, FgArcCount * 4);
    PogoComputeArcProbeTypes(f, types);
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* last = b->end->u.ins.prev;
        if (last->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(last) && last->u.h.opcode != 0x2c6) {
            ARC* e1 = (ARC*)b->n.succs;
            ARC* e2 = (ARC*)e1->e.next_succ;
            ARC* x = e1;
            ARC* y = e2;
            if ((BLOCK*)e2->e.dst != (BLOCK*)b->n.next) {
                x = e2;
                y = e1;
            }
            if (types[x->number] > 1)
                PogoProbeArc(f, b, last, 0);
            if (types[y->number] > 1)
                PogoProbeArc(f, b, last, 1);
        }
    }
    if (PogoAnyLateFixupBranches != 0)
        PogoBindLateBranchProbes(f);
    freememInl(7);
}

/* 0x10c9b620 PogoHandleTrivialCycle */
void __fastcall PogoHandleTrivialCycle(ARC* a, int* types)
{
    BLOCK* src = (BLOCK*)a->e.src;
    TUPLE* last = src->end->u.ins.prev;
    int n = a->number;
    if (last->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(last) && last->u.h.opcode != 0x2c6 &&
        AT32(last->u.ins.x20.pogo, 0x10) != 3) {
        types[n] = 2;
        return;
    }
    if (last->u.h.kind != TK_ENTRY) {
        TUPLE* t;
        GREDGE* e;
        for (t = src->first; (t = t->u.h.next) != src->end;)
            if (t->u.h.kind == TK_EHINSTR && t->u.h.opcode == OPPROBE)
                return;
        for (e = src->n.preds; e != 0; e = e->next_pred)
            PogoHandleTrivialCycle((ARC*)e, types);
    }
}

/* 0x10c9b6e0 PogoBindProbes */
NOINL
void __fastcall PogoBindProbes(FUNC* f)
{
    BLOCK* b;
    ARC** arcs;
    int* types;
    unsigned* order;
    int* uf;
    unsigned i, n;
    int sds;

    FgFindDominatorsGraph(f->fg);
    LgBuildLoopGraphMinimal(f, Globopt_flag != 0 && FWvmSafe == 0);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgNumberArcs(f);
    arcs = (ARC**)getmem(7, FgArcCount * 4);
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        GREDGE* e;
        for (e = b->n.succs; e != 0; e = e->next_succ)
            arcs[((ARC*)e)->number] = (ARC*)e;
    }
    types = (int*)getmem(7, FgArcCount * 4);
    PogoComputeArcProbeTypes(f, types);
    order = (unsigned*)getmem(7, FgArcCount * 4);
    FgWeightGraph(f, arcs, 1);
    n = FgArcCount;
    for (i = 0; i < n; i++) {
        order[i] = i;
        if (types[i] == 5)
            arcs[i]->count = 0x7fffffffffffffffLL;
    }
    PogoQuickSortArcs(&order, n, &arcs, n - 1);
    uf = (int*)getmem(7, FgBlockCount * 4);
    memset(uf, 0xff, FgBlockCount * 4);
    sds = SdsuIsValid;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t = b->end->u.ins.prev;
        int isRet;
        if (sds == 0) {
            while (t->u.h.kind == TK_PRAGMA || t->u.h.opcode == 0xa9)
                t = t->u.ins.prev;
            isRet = t->u.h.kind == TK_RETURN;
        } else {
            isRet = b->end->u.ins.prev->u.h.kind == TK_RETURN;
        }
        if (isRet)
            uf[b->number] = ((BLOCK*)f->fg->g.last)->number;
    }
    for (i = 0; i < FgArcCount; i++) {
        unsigned a = order[i];
        if (types[a] == 0) {
            ARC* arc = arcs[a];
            int x = ((BLOCK*)arc->e.src)->number, y = ((BLOCK*)arc->e.dst)->number;
            GREDGE* e;
            while (uf[x] != -1) x = uf[x];
            while (uf[y] != -1) y = uf[y];
            if (x == y) {
                for (e = arc->e.src->preds; e != 0; e = e->next_pred) {
                    int px = ((BLOCK*)e->src)->number, py = ((BLOCK*)e->dst)->number;
                    while (uf[px] != -1) px = uf[px];
                    while (uf[py] != -1) py = uf[py];
                    if (px != py)
                        PogoHandleTrivialCycle((ARC*)e, types);
                }
                for (e = arc->e.dst->preds; e != 0; e = e->next_pred) {
                    int px = ((BLOCK*)e->src)->number, py = ((BLOCK*)e->dst)->number;
                    while (uf[px] != -1) px = uf[px];
                    while (uf[py] != -1) py = uf[py];
                    if (px != py)
                        PogoHandleTrivialCycle((ARC*)e, types);
                }
            } else {
                uf[x] = y;
            }
        }
    }
    for (i = 0; i < FgArcCount; i++) {
        unsigned a = order[i];
        if (types[a] > 3) {
            ARC* arc = arcs[a];
            int x = ((BLOCK*)arc->e.src)->number, y = ((BLOCK*)arc->e.dst)->number;
            while (uf[x] != -1) x = uf[x];
            while (uf[y] != -1) y = uf[y];
            if (x != y) {
                uf[x] = y;
                types[a] = 0;
            }
        }
    }
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t = b->first->u.h.next;
        if (t != b->end) {
            do {
                if (t->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(t) && t->u.h.opcode != 0x2c6) {
                    ARC* e1 = (ARC*)b->n.succs;
                    ARC* e2 = (ARC*)e1->e.next_succ;
                    ARC* x = e1;
                    ARC* y = e2;
                    if ((BLOCK*)e2->e.dst != (BLOCK*)b->n.next) {
                        x = e2;
                        y = e1;
                    }
                    if (types[x->number] > 1)
                        PogoProbeArc(f, b, t, 0);
                    if (types[y->number] > 1)
                        PogoProbeArc(f, b, t, 1);
                } else if (t->u.h.kind == TK_CALL) {
                    PogoBindCallProbe(b, t);
                }
                t = t->u.h.next;
            } while (t != b->end);
        }
    }
    if (PogoAnyLateFixupBranches != 0)
        PogoBindLateBranchProbes(f);
    freememInl(7);
}

/* 0x10c9bb90 PogoQuickSortArcs  (the original wraps the body in a __try) */
void __fastcall PogoQuickSortArcs(unsigned** order, long n, ARC*** arcs, long hi)
{
    PogoQsArcs = (ARC**)getmem(7, FgArcCount * 4);
    PogoQsIdx = (unsigned*)getmem(7, FgArcCount * 4);
    memcpy(PogoQsArcs, *arcs, FgArcCount * 4);
    memcpy(PogoQsIdx, *order, FgArcCount * 4);
    PogoQuickSortArcsRec(0, hi);
    *arcs = PogoQsArcs;
    *order = PogoQsIdx;
}

/* 0x10c9bc90 PogoQuickSortArcsRec: sorts the index array by arc count, highest first */
void __fastcall PogoQuickSortArcsRec(long lo, long hi)
{
    long last, i, mid;
    unsigned* idx;
    unsigned tmp;
    while (lo >= 0 && lo < hi) {
        mid = (lo + hi) / 2;
        idx = PogoQsIdx;
        tmp = idx[lo];
        idx[lo] = idx[mid];
        idx[mid] = tmp;
        last = lo;
        for (i = lo + 1; i <= hi; i++) {
            if (PogoQsArcs[idx[i]]->count > PogoQsArcs[idx[lo]]->count) {
                last++;
                tmp = idx[last];
                idx[last] = idx[i];
                idx[i] = tmp;
            }
        }
        tmp = idx[lo];
        idx[lo] = idx[last];
        idx[last] = tmp;
        PogoQuickSortArcsRec(lo, last - 1);
        lo = last + 1;
    }
}

/* 0x10c9bd40 PogoProbeArc  regs: f ecx (the second argument is unused here) */
void __fastcall PogoProbeArc(FUNC* f, BLOCK* b, TUPLE* t, int which)
{
    PROBEINFO* info = (PROBEINFO*)t->u.ins.x20.pogo;
    PROBEINFO* pi;
    TUPLE* p;
    TUPLE* where;
    if (t->u.ins.line != 0) {
        LineOffset = t->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    pi = (PROBEINFO*)getmem(0, 0x50);
    pi->type = 0;
    pi->cs = CURCS;
    p = TupAlloc(TK_EHINSTR);
    p->u.h.iflags |= 1;
    p->u.h.opcode = OPPROBE;
    p->u.h.type = 0x1004;
    p->u.ins.line = (unsigned short)LineOffset;
    p->u.ins.x20.pogo = pi;
    if (which == 1) {
        where = PogoMdFallThroughProbeLoc(t);
    } else {
        GREDGE* e;
        TUPLE* lab = ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple;
        BLOCK* tb;
        BLOCK* want = lab->u.ins.prev->u.ins.x20.bb;
        for (e = b->n.succs; e != 0; e = e->next_succ)
            if ((BLOCK*)e->dst == want)
                break;
        tb = (BLOCK*)e->dst;
        if (tb->n.preds == 0 || tb->n.preds->next_pred != 0 || ((SSR*)lab->u.ins.x24.label)->subcls == 'S') {
            TUPLE* ins = tb->first->u.ins.prev;
            TUPLE* lastPrev = ((BLOCK*)tb->n.prev)->end->u.ins.prev;
            TUPLE* nt;
            SSR_LABEL* nl;
            if (((ins->u.h.kind != TK_BRANCH || POGO_COND_BRANCH(ins))) && ins->u.h.kind != TK_RETURN)
                ins = TupMakeBranch(Wvm_flag != 0 ? 0x2c0 : 0x10, 0, lab, 0, 0, TupInsertBefore, tb->first);
            nl = newlabel();
            nt = TupAlloc(TK_LABEL);
            nt->u.h.opcode = OPLABEL;
            nt->u.ins.x24.label = nl;
            nl->tuple = nt;
            nt->u.ins.line = 0;
            nt->u.h.next = ins->u.h.next;
            ins->u.h.next = nt;
            nt->u.ins.prev = ins;
            nt->u.h.next->u.ins.prev = nt;
            TupReplaceBranchTarget(t, nt, 0);
            ((BLOCK*)tb->n.prev)->end = lastPrev->u.h.next;
            where = ins;
        } else {
            where = lab;
        }
    }
    p->u.h.next = where->u.h.next;
    where->u.h.next = p;
    p->u.ins.prev = where;
    p->u.h.next->u.ins.prev = p;
    AT32(p->u.ins.x20.pogo, 8) = AT32(t->u.ins.x20.pogo, 8) + AT8(t->u.ins.x20.pogo, 0x14) * 2 + which;
    if ((AT8(info, 0x16) & 0x80) != 0) {
        TUPLE* v = t;
        AT32(p->u.ins.x20.pogo, 4) = 0xd;
        AT32(p->u.ins.x20.pogo, 0x18) = which == 0 ? AT32(info, 0x20) : AT32(info, 0x24);
        AT16(p->u.ins.x20.pogo, 0x24) = (short)(which + 2 + AT32(info, 8));
        if (where == t && AT32(p->u.ins.x20.pogo, 4) != 0xe)
            v = p;
        AT32(p->u.ins.x20.pogo, 0x1c) = (unsigned)v;
        AT32(p->u.ins.x20.pogo, 0x20) = AT32(t->u.ins.x20.pogo, 0x28);
    }
}

/* 0x10c9bf80 PogoBindLateBranchProbes */
void __fastcall PogoBindLateBranchProbes(FUNC* f)
{
    TUPLE* t;
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
        PROBEINFO* info;
        TUPLE* nextLab;
        TUPLE* tgtLab;
        TUPLE* prevBr;
        if (t->u.h.kind != TK_BRANCH || !POGO_COND_BRANCH(t) || t->u.h.opcode == 0x2c6)
            continue;
        info = (PROBEINFO*)t->u.ins.x20.pogo;
        if ((AT8(info, 0x16) & 0x20) == 0 || AT32(info, 0x10) != 0)
            continue;
        nextLab = TupFindNextLabelOrInstr(t);
        if (nextLab->u.h.kind != TK_LABEL) {
            SSR_LABEL* nl = newlabel();
            TUPLE* nt = TupAlloc(TK_LABEL);
            nt->u.h.opcode = OPLABEL;
            nt->u.ins.x24.label = nl;
            nl->tuple = nt;
            nt->u.ins.line = 0;
            nt->u.h.next = t->u.h.next;
            t->u.h.next = nt;
            nt->u.ins.prev = t;
            nt->u.h.next->u.ins.prev = nt;
            nextLab = nt;
        }
        tgtLab = ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple;
        for (prevBr = t->u.ins.prev; prevBr != 0 && prevBr->u.h.kind != TK_BRANCH; prevBr = prevBr->u.ins.prev)
            ;
        if (prevBr != 0 && prevBr->u.ins.x20.pogo != 0 &&
            AT32(prevBr->u.ins.x20.pogo, 8) == AT32(info, 8)) {
            PROBEINFO* pinfo = (PROBEINFO*)prevBr->u.ins.x20.pogo;
            int esi, edi, inv;
            unsigned char cc1, cc2;
            TUPLE* lab;
            TUPLE* probe;
            switch (AT8(pinfo, 0x14)) {
            case 0x5a: case 0x5c: esi = 1; break;
            case 0x5b: case 0x5d: esi = 0; break;
            default: esi = 0; break;
            }
            cc1 = AT8(pinfo, 0x15);
            cc2 = prevBr->u.h.type & 0xf;
            if (TupCCUnsigned[cc1] != 0) cc1 = TupCCUnsigned[cc1];
            if (TupCCUnsigned[cc2] != 0) cc2 = TupCCUnsigned[cc2];
            edi = cc1 != cc2;
            inv = PogoBranchInverted(t);
            if (inv != edi)
                esi = !esi;
            if ((AT8(info, 0x16) & 0x80) != 0) {
                if (esi == 0) {
                    TUPLE* ins = TupFindNextInstr(tgtLab);
                    if (ins->u.h.kind == TK_EHINSTR && ins->u.h.opcode == OPPROBE &&
                        AT32(ins->u.ins.x20.probe, 8) == AT32(t->u.ins.x20.pogo, 8) + AT8(t->u.ins.x20.pogo, 0x14) * 2 &&
                        AT32(ins->u.ins.x20.probe, 0x1c) == (unsigned)t) {
                        SSR_LABEL* nl = newlabel();
                        TUPLE* lt = TupMakeLabel(nl);
                        TUPLE* x = (TUPLE*)AT32(ins->u.ins.x20.probe, 0x1c);
                        lt->u.h.next = x->u.h.next;
                        x->u.h.next = lt;
                        lt->u.ins.prev = x;
                        lt->u.h.next->u.ins.prev = lt;
                        AT32(ins->u.ins.x20.probe, 0x1c) = (unsigned)lt;
                        TupReplaceBranchTarget(prevBr, lt, 0);
                        continue;
                    }
                    lab = nextLab;
                } else {
                    lab = tgtLab;
                }
            } else {
                lab = esi != 0 ? tgtLab : nextLab;
            }
            for (probe = lab->u.h.next; probe != 0 && (probe->u.h.iflags & 1) == 0; probe = probe->u.h.next)
                ;
            if (probe->u.h.kind == TK_EHINSTR && probe->u.h.opcode == OPPROBE &&
                (AT32(probe->u.ins.x20.probe, 4) == 0 || AT32(probe->u.ins.x20.probe, 4) == 0xd) &&
                AT32(probe->u.ins.x20.probe, 8) == AT32(t->u.ins.x20.pogo, 8) + AT8(t->u.ins.x20.pogo, 0x14) * 2 + !esi) {
                TUPLE* pbr = ((SSR_LABEL*)prevBr->u.instr.src->u.sym.u.ssr)->tuple;
                if (AT32(probe->u.ins.x20.probe, 4) == 0) {
                    TUPLE* cp;
                    SSR_LABEL* nl;
                    TUPLE* nt;
                    AT32(probe->u.ins.x20.probe, 0x18) |= 4;
                    cp = TupCopy(probe);
                    FgMakeGoto(pbr, pbr);
                    cp->u.ins.prev = pbr->u.ins.prev;
                    pbr->u.ins.prev = cp;
                    cp->u.h.next = pbr;
                    cp->u.ins.prev->u.h.next = cp;
                    nl = newlabel();
                    nt = TupAlloc(TK_LABEL);
                    nt->u.h.opcode = OPLABEL;
                    nt->u.ins.x24.label = nl;
                    nl->tuple = nt;
                    nt->u.ins.line = 0;
                    nt->u.ins.prev = cp->u.ins.prev;
                    cp->u.ins.prev = nt;
                    nt->u.h.next = cp;
                    nt->u.ins.prev->u.h.next = nt;
                    lab = nt;
                }
                TupReplaceBranchTarget(prevBr, lab, 0);
            }
        }
    }
    FgRemoveAllDeadCodeAfterBranchOrReturn(f);
}

/* local: node of the per-probe-type tuple lists PogoLowerProbeTuples builds */

/* 0x10c9c2b0 PogoLowerProbeTuples */
void __fastcall PogoLowerProbeTuples(FUNC* f)
{
    PROBELNODE* head[0x1c];
    PROBELNODE* tail[0x1c];
    unsigned* arrA;
    unsigned* arrB;
    int pathFlag, entryId, seen;
    TUPLE* lastA;
    TUPLE* lastB;
    TUPLE* t;
    TUPLE* end;
    TUPLE* x;
    unsigned k;
    PROBELNODE* n;
    int flavor;

    arrA = (unsigned*)getmem(7, AT16(PogoCurCallSite, 0x30) * 4);
    arrB = (unsigned*)getmem(7, AT16(PogoCurCallSite, 0x30) * 4);
    PogoLineNumber_funcBaseLine = LinVirtualToPhysicalLine(f->baseLine + 1) - 1;
    flavor = (AT32(f->entry, 0xb0) & 0x500) != 0 ? 0 : AT16(f->entry->cg, 0xa6);
    pathFlag = flavor == 1;
    entryId = 0;
    if (pathFlag) {
        entryId = 1;
        if (f->paramFrameReg == &RegSym[4])
            entryId = 2;
    }
    FUsedXmm = 0;
    for (x = ((BLOCK*)f->fg->g.first)->first; x != 0; x = x->u.h.next) {
        if ((x->u.h.iflags & 1) != 0) {
            TUPLE* o = x->u.instr.dst;
            int pass = 0;
            for (;;) {
                if (o == 0) {
                    if (pass != 0) break;
                    o = x->u.instr.src;
                    pass = 1;
                    if (o == 0) break;
                }
                if (o->u.h.kind == TK_REG && o->u.reg.sym->key > 0x53 && o->u.reg.sym->key < 0x74) {
                    FUsedXmm = 1;
                    goto doneXmm;
                }
                o = o->u.h.next;
            }
        }
    }
doneXmm:
    PogoDbInitOffsetAllocation(pathFlag);
    {
        int zi;
        for (zi = 0; zi < 0x1c; zi++) {
            head[zi] = 0;
            tail[zi] = 0;
        }
    }
    lastA = 0;
    lastB = 0;
    seen = 0;
    end = ((BLOCK*)f->fg->g.last)->end;
    t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    while (t != end) {
        TUPLE* next = t->u.h.next;
        PROBEINFO* info;
        int type;
        if (!(t->u.h.kind == TK_EHINSTR && t->u.h.opcode == OPPROBE)) {
            if (t->u.h.kind == TK_CALL || ((1 << t->u.h.kind) & 0x140000) != 0 || t->u.h.kind == TK_LABEL ||
                t->u.h.kind == TK_RETURN) {
                lastA = 0;
                lastB = 0;
            } else if ((t->u.h.iflags & 1) != 0) {
                seen = 1;
            }
            t = next;
            continue;
        }
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        info = (PROBEINFO*)t->u.ins.x20.pogo;
        type = info->type;
        switch (type) {
        case 0x6: case 0x7: case 0xc:
            break;
        default:
            __assume(0);
        case 0x0: case 0x1: case 0x4:
            if ((AT8(info, 0x18) & 1) == 0 || !seen) {
                if (lastA != 0) {
                    AT32(info, 0x10) = AT32(lastA->u.ins.x20.pogo, 0x10);
                    arrB[AT32(t->u.ins.x20.pogo, 8)] = 1;
                    break;
                }
            } else {
                lastA = 0;
                lastB = 0;
            }
            if (AT32(info, 0x10) == 0)
                AT32(info, 0x10) = PogoDbAllocSimpleProbeId();
            break;
        case 0x2: case 0x3:
            if (entryId == 0)
                entryId = PogoDbAllocEntryProbeId();
            AT32(t->u.ins.x20.pogo, 0x10) = entryId;
            break;
        case 0x5:
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
            t = next;
            continue;
        case 0x8: case 0x9: case 0xa:
            AT32(info, 0x10) = PogoDbAllocValueProbeId();
            break;
        case 0xb:
            PogoMdLowerPathProbe(f, t);
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
            t = next;
            continue;
        case 0xd: case 0xe: {
            TUPLE* c;
            AT32(info, 0x10) = PogoDbAllocSimpleProbeId();
            AT32(info, 0x28) = PogoDbAllocSimpleProbeId();
            c = TupMakeIntConst(0x1004, (i64)AT32(info, 0x10) * 8);
            TupMakeUnary(OP_MOV, 0x1004, (TUPLE*)AT32(info, 0x18), c, TupInsertAfter, (TUPLE*)AT32(info, 0x1c));
            c = TupMakeIntConst(0x1004, (i64)AT32(info, 0x28) * 8);
            TupMakeUnary(OP_MOV, 0x1004, (TUPLE*)AT32(info, 0x18), c, TupInsertAfter, (TUPLE*)AT32(info, 0x20));
            break;
        }
        }
        switch (type) {
        case 0x5: case 0x7: case 0xb: case 0xc: case 0x6:
            break;
        default:
            __assume(0);
        case 0x0: case 0x1: case 0x4:
            lastA = t;
            lastB = t;
            break;
        case 0x2: case 0x3: case 0x8: case 0x9: case 0xa: case 0xd: case 0xe:
            lastA = 0;
            lastB = 0;
            break;
        }
        n = (PROBELNODE*)getmem(7, 8);
        n->tup = t;
        n->next = 0;
        type = ((PROBEINFO*)t->u.ins.x20.pogo)->type;
        if (tail[type] == 0) {
            head[type] = n;
            tail[type] = n;
        } else {
            tail[type]->next = n;
            tail[type] = n;
        }
        seen = 0;
        t = next;
    }
    PogoDbWriteProbeInfoStart();
    for (k = 0; k < 0x1c; k++) {
        if (k == 0 || k == 1 || k == 4 || k == 0xd || k == 0xe) {
            for (n = head[k]; n != 0; n = n->next) {
                TUPLE* p = n->tup;
                unsigned fl, line;
                int a, b;
                if ((k == 0 || k == 1 || k == 4) && (AT8(p->u.ins.x20.pogo, 0x18) & 4) != 0) {
                    int id = AT32(p->u.ins.x20.pogo, 8);
                    if (arrB[id] != 0)
                        continue;
                    arrB[id] = 1;
                }
                fl = 0;
                if (arrA[AT32(p->u.ins.x20.pogo, 8)] != 0)
                    fl = 0x40000000;
                if (k == 1 || k == 0xe)
                    fl |= 0x20000000;
                if (p->u.ins.line == 0)
                    line = 0;
                else
                    line = LinVirtualToPhysicalLine(p->u.ins.line + f->baseLine) - PogoLineNumber_funcBaseLine;
                if (k == 0 || k == 1 || k == 4) {
                    a = AT32(p->u.ins.x20.pogo, 0x10);
                    b = AT16(p->u.ins.x20.pogo, 8);
                } else {
                    PogoDbWriteSimpleProbeInfo(line & 0xffff, AT16(p->u.ins.x20.pogo, 8), AT32(p->u.ins.x20.pogo, 0x10), fl);
                    a = AT32(p->u.ins.x20.pogo, 0x28);
                    b = AT16(p->u.ins.x20.pogo, 0x24);
                }
                PogoDbWriteSimpleProbeInfo(line & 0xffff, b, a, fl);
            }
        }
    }
    for (k = 0; k < 0x1c; k++) {
        if (k == 8 || k == 9 || k == 10 || k == 0x14 || k == 0x15) {
            for (n = head[k]; n != 0; n = n->next) {
                TUPLE* p = n->tup;
                unsigned fl = k == 9 ? 0x40000000 : 0;
                unsigned line;
                if (p == 0) {
                    line = LinVirtualToPhysicalLine(f->baseLine + 1) - 1;
                    PogoLineNumber_funcBaseLine = line;
                } else if (p->u.ins.line == 0) {
                    line = 0;
                } else {
                    line = LinVirtualToPhysicalLine(p->u.ins.line + f->baseLine) - PogoLineNumber_funcBaseLine;
                }
                PogoDbWriteValueProbeInfo(line & 0xffff, AT16(p->u.ins.x20.pogo, 8), AT32(p->u.ins.x20.pogo, 0x10),
                                          AT16(p->u.ins.x20.pogo, 0x18), fl);
            }
        }
    }
    PogoDbWriteProbeInfoEnd();
    for (k = 0; k < 0x1c; k++) {
        for (n = head[k]; n != 0; n = n->next) {
            TUPLE* p = n->tup;
            int lowerKind, a3 = 0;
            void* a1 = 0;
            int a2 = 0;
            if (p->u.ins.line != 0) {
                LineOffset = p->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            switch (k) {
            case 0x5: case 0x7: case 0xb: case 0xc:
                break;
            default:
                __assume(0);
            case 0x0: case 0x1: case 0x4: {
                int id = AT32(p->u.ins.x20.pogo, 8);
                if (arrA[id] != 0)
                    continue;
                if (pathFlag != 0 && id == 0)
                    continue;
                lowerKind = 0;
                break;
            }
            case 0x2: lowerKind = 3; break;
            case 0x3: lowerKind = 0x15; break;
            case 0x6: continue;
            case 0x8: case 0x9: case 0xa:
                if (k == 8) {
                    lowerKind = 6;
                } else if (k == 9) {
                    PROBELNODE* vp;
                    for (vp = (PROBELNODE*)PogoValueProbes; AT32(vp, 0xc) != AT32(p->u.ins.x20.pogo, 8); vp = vp->next)
                        ;
                    lowerKind = 9;
                    a1 = (void*)AT32(vp, 0x20);
                } else {
                    lowerKind = 0xc;
                }
                a2 = PogoMdLowerValueProbe(p, p, (enum POGO_VECTOR_ENUM)lowerKind);
                break;
            case 0xd: case 0xe:
                lowerKind = 0;
                break;
            }
            PogoMdLowerProbe(p, (TUPLE*)a2, a1, lowerKind + entryId);
        }
    }
    PogoDbWriteBranchInfoStart();
    if (AT16(PogoCurCallSite, 0x34) != 0) {
        unsigned i;
        for (i = 0; i < AT16(PogoCurCallSite, 0x34); i++) {
            POGOBR* b;
            for (b = CURCS->table[i]; b != 0; b = b->next)
                PogoDbWriteBranchInfo(b->id16, b->f08, b->b10, AT16(b, 0xc), b->f14);
        }
    }
    PogoDbWriteBranchInfoEnd();
    PogoWriteFunctionInfo(f, entryId, pathFlag);
    for (k = 0; k < 0x1c; k++) {
        for (n = head[k]; n != 0; n = n->next) {
            TUPLE* p = n->tup;
            p->u.ins.prev->u.h.next = p->u.h.next;
            p->u.h.next->u.ins.prev = p->u.ins.prev;
            TupFree(p);
        }
    }
}

/* 0x10c9cc60 PogoWriteFunctionInfo */
void __fastcall PogoWriteFunctionInfo(FUNC* f, long entryId, int x)
{
    CGNODE* cg = f->entry->cg;
    unsigned flags = 0;
    int uVar8 = 0, uVar9 = 0;
    SSR_FUNC* e;
    CGNODE* c;
    unsigned* lst;
    unsigned dbl;

    if ((cg->flags & 0x1000) == 0) {
        SSR_FUNC* s = f->entry;
        if (AT32(cg, 8) != 0)
            s = (SSR_FUNC*)AT32(cg, 8);
        if ((s->attr & 0x1e0) == 0x60)
            flags = 0x80000000;
    } else {
        flags = 0x40000000;
    }
    e = cg->entry;
    dbl = CgDoubleAlignCollectInfo(f);
    if (BottomOpt != 0 && (c = e->cg) != 0 &&
        (e == c->entry || (PogoMasterFlag == 1 && SSRF_ORIGENTRY(e) == c->entry)) && ((c->flags >> 1) & 1) != 0) {
        lst = (unsigned*)AT32(c, 0x40);
        if (*lst == 0)
            uVar8 = 1;
    }
    if (BottomOpt != 0 && (c = e->cg) != 0 &&
        (e == c->entry || (PogoMasterFlag == 1 && SSRF_ORIGENTRY(e) == c->entry)) && (c->flags & 1) != 0) {
        lst = (unsigned*)AT32(c, 0x3c);
        if (*lst == 0)
            uVar9 = 1;
    }
    PogoLineNumber_funcBaseLine = LinVirtualToPhysicalLine(f->baseLine + 1) - 1;
    PogoDbWriteFunctionInfo(PogoLineNumber_funcBaseLine, AT16(PogoCurCallSite, 0x30), AT16(PogoCurCallSite, 0x32),
                            entryId, e->name, flags, x, (cg->flags >> 6) & 1, (cg->flags >> 7) & 1, uVar9, uVar8, dbl);
}

/* 0x10c9cdf0 PogoRemoveProbes  regs: f eax */
void __fastcall PogoRemoveProbes(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    int flag;
    FPogoFreeWheelingProbeRemove = 1;
    flag = PogoFlag;
    while (t != end) {
        TUPLE* cur = t;
        if ((cur->u.h.iflags & 1) != 0) {
            if (cur->u.h.kind == TK_EHINSTR && cur->u.h.opcode == OPPROBE &&
                (flag == 0 || (AT32(cur->u.ins.x20.probe, 4) != 4 && AT32(cur->u.ins.x20.probe, 4) != 6))) {
                cur->u.ins.prev->u.h.next = t;
                cur->u.h.next->u.ins.prev = cur->u.ins.prev;
                TupFree(cur);
                flag = PogoFlag;
            } else if (flag == 0) {
                cur->u.ins.x20.pogo = 0;
            }
        }
    }
}

/* 0x10c9ce80 PogoReadCounts */
__declspec(noinline) int __fastcall PogoReadCounts(FUNC* f)
{
    if (PogoReadSimpleProbes() == 0)
        return 0;
    if (PogoValReadValueCounts(f) == 0)
        return 0;
    PogoReadPBI();
    return 1;
}

/* 0x10c9ceb0 PogoReadSimpleProbes */
int __fastcall PogoReadSimpleProbes(void)
{
    unsigned short n = (unsigned short)CURCS->probes;
    AT16(CURCS, 0x30) = n;
    if (n == AT16(PogoFuncRec, 10)) {
        int idx;
        CURCS->counts = (i64*)getmem(0, n * 8);
        memset(CURCS->counts, 0xff, AT16(CURCS, 0x30) * 8);
        CURCS->ids = (unsigned*)getmem(0, AT16(CURCS, 0x30) * 4);
        idx = 0;
        for (;;) {
            i64* cnt;
            unsigned char* rec;
            int ctx = PogoDat10d06988;
            if (ctx == 0)
                ctx = PogoDataSetPtr == 0 ? AT32(PogoFuncRec, 0x28) : PogoDataSetPtr[1];
            rec = (unsigned char*)PogoDbReadSimpleProbeEx(idx, &cnt, PogoFuncRec, ctx);
            idx = (int)rec;
            if (rec == 0)
                return 1;
            if ((unsigned)(CURCS->counts[AT16(rec, 2)] & 0xffffffffu) == 0xffffffffu &&
                (unsigned)((CURCS->counts[AT16(rec, 2)] >> 32) & 0xffffffffu) == 0xffffffffu) {
                CURCS->counts[AT16(rec, 2)] = *cnt;
                CURCS->ids[AT16(rec, 2)] = AT32(rec, 4);
                continue;
            }
            break;
        }
        if (PogoIncrementalAllowed == 0)
            fatal(0x133, PogoPGDName);
    } else if (PogoIncrementalAllowed == 0) {
        fatal(0x133, PogoPGDName);
    }
    return 0;
}

/* 0x10c9cff0 PogoReadPBI */
void __fastcall PogoReadPBI(void)
{
    unsigned short* p = (unsigned short*)PogoDbReadBranchDataEx(0, PogoFuncRec);
    CALLSITE* cs = CURCS;
    while (p != 0) {
        unsigned short fl = p[1];
        unsigned short id = p[0];
        unsigned bucket = (unsigned)id % (unsigned)AT16(cs, 0x34);
        POGOBR* n;
        PogoCurCallSite = cs;
        n = (POGOBR*)getmem(0, 0x18);
        n->b10 = (unsigned char)((fl >> 4) & 0xf);
        n->id16 = id;
        n->f08 = fl & 0xf;
        n->f0c = (fl >> 8) & 0xf;
        n->f14 = (fl >> 12) & 1;
        n->next = cs->table[bucket];
        cs->table[bucket] = n;
        p = (unsigned short*)PogoDbReadBranchDataEx(p, PogoFuncRec);
    }
    PogoCurCallSite = cs;
}

/* 0x10c9d0b0 PogoCheckBranches */
void __fastcall PogoCheckBranches(FUNC* f)
{
    TUPLE* t;
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
        if (t->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(t) && t->u.h.opcode != 0x2c6 &&
            (int)AT32(t->u.ins.x20.pogo, 0x10) < 2) {
            unsigned char a = AT8(t->u.ins.x20.pogo, 0x15);
            unsigned char b = (unsigned char)(t->u.h.type & 0xf);
            if (TupCCUnsigned[a] != 0)
                a = TupCCUnsigned[a];
            if (TupCCUnsigned[b] != 0)
                b = TupCCUnsigned[b];
            if (a != b)
                PogoSetBranchStatus((PROBEINFO*)t->u.ins.x20.pogo, 1);
        }
    }
}

/* 0x10c9d160 PogoAllowZeroTripTest */
int __fastcall PogoAllowZeroTripTest(TUPLE* t)
{
    u8 kind = t->u.h.kind;
    u32 op2;
    if (kind == TK_EHINSTR && t->u.h.opcode == OPPROBE &&
        (AT32(t->u.ins.x20.probe, 4) == 9 || AT32(t->u.ins.x20.probe, 4) == 4)) {
        PogoPrint("INF:\tZero trip test thwarted due to switch/except probe\n");
        return 0;
    }
    op2 = t->u.h.opcode;
    if (kind == TK_EHINSTR && (op2 == 0x2d5 || op2 == 0x2d0 || op2 == 0x2d3 || op2 == 0x2e0)) {
        PogoPrint("INF:\tZero trip test thwarted due to EH\n");
        return 0;
    }
    if (kind == TK_INTRINSIC && t->u.ins.x20.pogo != 0 && PogoMdIntrinIsCall(t->u.intrin.intrin) != 0) {
        PogoPrint("INF:\tZero trip test thwarted due to intrinsic\n");
        return 0;
    }
    if (kind == TK_CALL && t->u.ins.x20.pogo != 0 &&
        ((AT8(t->u.ins.x20.pogo, 0x49) & 8) != 0 || AT32(t->u.ins.x20.pogo, 0x14) != 0))
        return 0;
    return 1;
}

/* 0x10c9d210 PogoPreProbeZeroTripTest  regs: b stack */
int __fastcall PogoPreProbeZeroTripTest(BLOCK* b)
{
    TUPLE* t;
    int ret = 1;
    for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
        PROBEINFO* pi;
        if (t->u.h.kind == TK_CALL && (pi = (PROBEINFO*)t->u.ins.x20.pogo) != 0) {
            TUPLE* leaf = t->u.instr.src;
            SSR_FUNC* callee;
            if (leaf->u.h.kind == TK_CODEADDR) {
                callee = (SSR_FUNC*)leaf->u.sym.u.ssr;
            } else if (((1 << leaf->u.h.kind) & 0x1e) == 0 ||
                       (callee = (SSR_FUNC*)leaf->u.sym.u.sym->base->ssr) == 0 ||
                       (callee->attr & 0x400) == 0) {
                continue;
            }
            if (callee != 0) {
                if (callee->cls == 4 && (callee->attr & 0x4000) != 0 && callee->cg != 0) {
                    CGEDGE* e;
                    CGSITE* site = 0;
                    SSR_FUNC* caller = Entry;
                    if (pi->cs->func != 0)
                        caller = pi->cs->func;
                    for (e = (CGEDGE*)caller->cg->callees; e != 0; e = e->next) {
                        if (e->node == callee->cg) {
                            for (site = (CGSITE*)AT32(e, 8); site != 0; site = site->next)
                                if (site->num == AT32(pi, 0x10))
                                    break;
                            if (NoCodeGenPass == 0 && site != 0) {
                                site->count = -1;
                                if ((AT8(pi, 0x49) & 8) != 0) {
                                    AT8(pi, 0x49) &= 0xf7;
                                    ret = 0;
                                }
                            }
                            break;
                        }
                    }
                }
            }
        }
    }
    return ret;
}

/* 0x10c9d330 PogoZTripBranchIsDead  regs: t eax */
__declspec(noinline) int __fastcall PogoZTripBranchIsDead(TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    int ty = AT32(pi, 0x10);
    if (ty > 2)
        return 0;
    if (AT8(pi, 0x14) != 0)
        return 0;
    if (ty != 0)
        return 0;
    {
        POGOBRANCHINFO* bi = PogoLookupZTripBranchInfo(pi);
        if (bi == 0)
            return 0;
        if (AT32(bi, 0xc) == 0 || AT32(bi, 0xc) == 1)
            return 0;
    }
    return 1;
}

/* 0x10c9d370 PogoProbeZeroTripTest */
NOINL
void __fastcall PogoProbeZeroTripTest(FUNC* f, TUPLE* t1, TUPLE* t2)
{
    int flag = PogoFlag;
    PROBEINFO* info = (PROBEINFO*)t1->u.ins.x20.pogo;
    TUPLE* cur;
    if (t2 == 0) goto no_t2;
    {
        PROBEINFO* info2;
        int collect = PogoFlag == 1;
        AT8(info, 0x14) = 1;
        info2 = (PROBEINFO*)t2->u.ins.x20.pogo;
        AT8(info2, 0x15) = AT8(info, 0x15);
        if (collect || PogoLookupZTripBranchInfo(info2) == 0) {
            if (AT32(info2, 0x10) != 5 && (int)AT32(info2, 0x10) < 3)
                PBI_OF(info2);
            PogoSetBranchStatus(info2, 0);
            flag = PogoFlag;
        }
        if (flag == 1) {
            AT16(info2, 0x16) |= 0x200;
            AT16(info, 0x16) |= 0x404;
            AT16(info2, 0x16) |= 8;
        } else if ((AT8(info, 0x16) & 0x40) != 0) {
            CALLSITE* cs = info2->cs;
            int idx = info2->id + AT8(info2, 0x14) * 2;
            PogoCurCallSite = cs;
            cs->counts[idx] = 0;
        }
        for (;;) {
            t1 = t1->u.ins.prev;
            if (t1 == 0)
                return;
            while (t1->u.h.kind != TK_CALL) {
                if (t1->u.h.kind == TK_BLOCK)
                    return;
                t1 = t1->u.ins.prev;
                if (t1 == 0)
                    return;
            }
            for (t2 = t2->u.ins.prev; t2 != 0 && t2->u.h.kind != TK_BLOCK; t2 = t2->u.ins.prev)
                if (t2->u.h.kind == TK_CALL)
                    goto found;
            t2 = 0;
        found:
            {
                PROBEINFO* pi = (PROBEINFO*)t1->u.ins.x20.pogo;
                if (pi != 0 && (AT8(pi, 0x49) & 0x20) == 0) {
                    PogoCurCallSite = pi->cs;
                    if (flag == 2 && (CURCS->ids[pi->id + 2 + AT8(pi, 0x48) * 2] & 0x20000000) == 0)
                        t2->u.ins.x20.pogo = 0;
                    else
                        AT8(pi, 0x48) = 1;
                }
            }
        }
    }
no_t2:
    cur = t1;
    if (PogoFlag == 1) {
        TUPLE* lab;
        TUPLE* probe;
        TUPLE* after;
        for (lab = t1->u.ins.prev; lab != 0; lab = lab->u.ins.prev) {
            if (lab->u.h.kind == TK_BLOCK) { lab = 0; break; }
            if (lab->u.h.kind == TK_LABEL) break;
        }
        if (t1->u.ins.line != 0) {
            LineOffset = t1->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        probe = TupMakeProbe(6);
        AT32(probe->u.ins.x20.probe, 8) = ++PogoLoopMarkerID;
        after = lab->u.ins.prev;
        probe->u.ins.prev = after->u.ins.prev;
        after->u.ins.prev = probe;
        probe->u.h.next = after;
        probe->u.ins.prev->u.h.next = probe;
        PogoSetBranchStatus((PROBEINFO*)probe->u.ins.x20.probe, 0);
        AT32(info, 0x28) = (unsigned)probe;
        AT32(info, 0x20) = (unsigned)PogoMakeProbeTmpVar(0);
        AT32(info, 0x24) = (unsigned)PogoMakeProbeTmpVar(0);
    } else {
        if (AT32(info, 0x10) > 2 || AT8(info, 0x14) != 0 || AT32(info, 0x10) != 0)
            return;
        if (PogoZTripBranchIsDead(t1) != 0)
            AT16(info, 0x16) |= 0x80;
        goto scan;
    }
    AT16(info, 0x16) |= 0x80;
scan:
    for (;;) {
        PROBEINFO* pi;
        for (;;) {
            cur = cur->u.ins.prev;
            if (cur == 0)
                return;
            while ((cur->u.h.iflags & 1) == 0) {
                if (cur->u.h.kind == TK_BLOCK)
                    return;
                cur = cur->u.ins.prev;
                if (cur == 0)
                    return;
            }
            pi = (PROBEINFO*)cur->u.ins.x20.pogo;
            if (pi != 0)
                break;
        }
        if (pi->type != 0x14) {
            if (PogoFlag == 1) {
                if (pi->type == 0x12 && (AT8(pi, 0x49) & 0x20) == 0 && PogoAllowZeroTripTest(cur) != 0) {
                    AT32(pi, 0x28) = (unsigned)PogoMakeProbeTmpVar(0);
                    AT32(pi, 0x2c) = (unsigned)PogoMakeProbeTmpVar(0);
                    AT32(pi, 0x20) = (unsigned)t1;
                }
            } else {
                AT32(pi, 0x20) = (unsigned)t1;
            }
        } else {
            cur->u.ins.x20.pogo = 0;
        }
    }
}

/* 0x10c9d620 PogoMakeProbeTmpVar  (the argument is not read) */
TUPLE* __fastcall PogoMakeProbeTmpVar(unsigned short unused)
{
    SYM* s = SymAlloc(SK_TMP);
    TUPLE* t;
    unsigned v;
    int n;
    s->ty = 0x1004;
    s->size = 4;
    s->kind = SK_TMP;
    s->base = s;
    n = 0;
    v = 3;
    do {
        n++;
        v >>= 1;
    } while (v != 0);
    s->alignCode = (u8)(n + 1);
    t = TupAlloc(TK_SYM);
    t->u.reg.sym = s;
    t->u.h.opcode = OPLOCAL;
    t->u.h.type = 0x1004;
    s->fl6 |= 4;
    return t;
}

/* 0x10c9d680 PogoGetBranchInfoCount  regs: pi eax, out esi */
int __fastcall PogoGetBranchInfoCount(PROBEINFO* pi, int which, i64* out)
{
    int idx = pi->id + AT8(pi, 0x14) * 2 + which;
    i64 v = CURCS->counts[idx];
    if (v != -1) {
        *out = v;
        return 1;
    }
    return 0;
}

/* 0x10c9d6c0 PogoGetZTripBranchInfoCount  regs: pi eax, out esi */
int __fastcall PogoGetZTripBranchInfoCount(PROBEINFO* pi, int which, i64* out)
{
    i64 v = CURCS->counts[pi->id + 2 + which];
    if (v != -1) {
        *out = v;
        return 1;
    }
    return 0;
}

/* 0x10c9d6f0 PogoGetProfileCount  regs: out esi */
int __fastcall PogoGetProfileCount(unsigned idx, i64* out)
{
    i64 v = CURCS->counts[idx];
    if (v != -1) {
        *out = v;
        return 1;
    }
    return 0;
}

/* 0x10c9d720 PogoGetCallInfoCount  regs: pi ecx, out edi */
int __fastcall PogoGetCallInfoCount(PROBEINFO* pi, int type, i64* out)
{
    int idx = pi->id + AT8(pi, 0x48) * 2 + type;
    i64 v = CURCS->counts[idx];
    if (v != -1) {
        unsigned char fl = AT8(pi, 0x4a);
        *out = v;
        if (fl & 0x10) {
            i64 w = *(i64*)((char*)pi + 0x40);
            if (w == -1)
                return 0;
            *out = w;
        }
        return 1;
    }
    return 0;
}

/* 0x10c9d780 PogoGetZTripCallInfoCount  regs: pi eax, out esi */
int __fastcall PogoGetZTripCallInfoCount(PROBEINFO* pi, int type, i64* out)
{
    int idx = pi->id + 2 + AT8(pi, 0x48) * 2 + type;
    i64 v = CURCS->counts[idx];
    if (v != -1) {
        *out = v;
        return 1;
    }
    return 0;
}

/* 0x10c9d7c0 PogoSetCallInfoCount  regs: pi eax */
void __fastcall PogoSetCallInfoCount(PROBEINFO* pi, int type, i64 count)
{
    CURCS->counts[pi->id + AT8(pi, 0x48) * 2 + type] = count;
}

/* 0x10c9d7f0 PogoSetBranchInfoCount  regs: pi eax */
void __fastcall PogoSetBranchInfoCount(PROBEINFO* pi, int which, i64 count)
{
    CURCS->counts[pi->id + AT8(pi, 0x14) * 2 + which] = count;
}

/* 0x10c9d820 PogoSetBranchProb  regs: t eax */
void __fastcall PogoSetBranchProb(TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    i64 total = *(i64*)((char*)pi + 0x20) + *(i64*)((char*)pi + 0x28);
    if (total == 0) {
        *(i64*)((char*)pi + 0x30) = 0;
        return;
    }
    *(i64*)((char*)pi + 0x30) = *(i64*)((char*)pi + 0x20) * (i64)100000000 / total;
}

/* 0x10c9d870 PogoAnnotateValueOpFromPool  regs: t ebx */
__declspec(noinline) PROBEINFO* __fastcall PogoAnnotateValueOpFromPool(TUPLE* t, unsigned pool, i64 count, unsigned nsets)
{
    PROBEINFO* pi;
    if (t != 0) {
        pi = (PROBEINFO*)t->u.ins.x20.pogo;
        if (pi != 0)
            goto have;
    } else {
        pi = 0;
    }
    pi = (PROBEINFO*)getmem(pool, 0x50);
    pi->type = 0x15;
    pi->cs = CURCS;
    if (t != 0 && t->u.h.kind == TK_SWITCH)
        t->u.ins.x20.pogo = pi;
have:
    AT32(pi, 0x10) = (unsigned)getmem(pool, nsets * 4);
    if (PogoFlag == 2) {
        AT32(pi, 0x14) = (unsigned)getmem(pool, nsets * 4);
        AT32(pi, 0x18) = (unsigned)getmem(pool, nsets * 4);
        AT32(pi, 0x1c) = (unsigned)getmem(pool, nsets * 8);
    }
    AT32(pi, 0x20) = 4;
    if (t != 0 && t->u.h.kind == TK_SWITCH && PogoFlag == 2)
        *(i64*)((char*)pi + 0x30) = count;
    return pi;
}

/* 0x10c9d920 PogoAnnotateBranches */
NOINL
void __fastcall PogoAnnotateBranches(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* last = b->end->u.ins.prev;
        PROBEINFO* pi;
        if (last->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(last) && last->u.h.opcode != 0x2c6 &&
            (AT8((pi = (PROBEINFO*)last->u.ins.x20.pogo), 0x16) & 0x10) == 0) {
            i64 taken, other;
            ARC* e1;
            {
                POGOBRANCHINFO* bi = PBI_OF(pi);
                if (AT32(pi, 0x10) == 5 ||
                    ((int)AT32(pi, 0x10) <= 2 && bi != 0 &&
                     AT32(bi, 0xc) == 4)) {
                e1 = (ARC*)b->n.succs;
                if (e1->e.next_succ == 0) {
                    taken = 0;
                    other = e1->count;
                    AT32(pi, 0x24) = 0;
                    goto set;
                }
                }
            }
            {
                ARC* t1 = (ARC*)b->n.succs;
                ARC* t2 = (ARC*)t1->e.next_succ;
                ARC* fall;
                ARC* tk;
                if (t2 == 0) {
                    fall = 0;
                    tk = t1;
                } else {
                    fall = t2;
                    tk = t1;
                    if ((BLOCK*)t2->e.dst != (BLOCK*)b->n.next) {
                        fall = t1;
                        tk = t2;
                    }
                }
                if (tk->count_valid == 0)
                    PogoCountCheckFailed = 1;
                taken = tk->count;
                if (fall == 0) {
                    if (b->has_count == 0)
                        PogoCountCheckFailed = 1;
                    other = b->count - taken;
                } else {
                    if (fall->count_valid == 0)
                        PogoCountCheckFailed = 1;
                    other = fall->count;
                }
            }
        set:
            AT16(pi, 0x16) |= 0x10;
            *(i64*)((char*)pi + 0x28) = other;
            *(i64*)((char*)pi + 0x20) = taken;
        }
    }
}
INL

/* 0x10c9da90 PogoAnnotateValueBranch */
NOINL
void __fastcall PogoAnnotateValueBranch(TUPLE* t, i64 c1, i64 c2)
{
    PROBEINFO* pi = PogoSetBranchInfo(t, 4, 0);
    *(i64*)((char*)pi + 0x20) = c1;
    *(i64*)((char*)pi + 0x28) = c2;
    if (FPogoProbabilitiesValid != 0 && c1 + c2 != 0)
        *(i64*)((char*)pi + 0x30) = c1 * 100000000 / (c1 + c2);
    AT16(pi, 0x16) |= 0x10;
}
INL

/* 0x10c9db00 PogoProbeExceptEntry */
void __fastcall PogoProbeExceptEntry(FUNC* f, TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
    TUPLE* p;
    pi->type = 3;
    pi->cs = CURCS;
    p = TupAlloc(TK_EHINSTR);
    p->u.h.iflags |= 1;
    p->u.ins.line = (unsigned short)LineOffset;
    p->u.h.opcode = OPPROBE;
    p->u.h.type = 0x1004;
    p->u.ins.x20.pogo = pi;
    pi->id = 0;
    p->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = p;
    p->u.h.next = t;
    p->u.ins.prev->u.h.next = p;
    if (((1 << t->u.h.kind) & 0x5fffe000) != 0)
        p->u.ins.region = Wvm_flag == 0 ? (REGION*)TupGetRegion(t) : 0;
}

/* 0x10c9db90 PogoBranchInverted  regs: t eax */
int __fastcall PogoBranchInverted(TUPLE* t)
{
    unsigned char a = AT8(t->u.ins.x20.pogo, 0x15);
    unsigned char b = t->u.h.type & 0xf;
    if (TupCCUnsigned[a] != 0)
        a = TupCCUnsigned[a];
    if (TupCCUnsigned[b] != 0)
        b = TupCCUnsigned[b];
    return a != b;
}

/* 0x10c9dbd0 PogoTupInvertCBranch  regs: t eax */
__declspec(noinline) void __fastcall PogoTupInvertCBranch(TUPLE* t)
{
    if (PogoFlag == 2 && t->u.ins.x20.pogo != 0) {
        PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
        i64 a = *(i64*)((char*)pi + 0x20);
        i64 b = *(i64*)((char*)pi + 0x28);
        *(i64*)((char*)pi + 0x20) = b;
        *(i64*)((char*)pi + 0x28) = a;
        *(i64*)((char*)pi + 0x30) = 100000000 - *(i64*)((char*)pi + 0x30);
    }
}

/* 0x10c9dc20 PogoTupReverseCBranch  regs: t eax */
void __fastcall PogoTupReverseCBranch(TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    if (pi != 0) {
        unsigned char a = AT8(pi, 0x15);
        unsigned char b = t->u.h.type & 0xf;
        if (TupCCUnsigned[a] != 0)
            a = TupCCUnsigned[a];
        if (TupCCUnsigned[b] != 0)
            b = TupCCUnsigned[b];
        if (a != b)
            AT8(pi, 0x15) = TupCCReverse[TupCCInverse[t->u.h.type & 0xf]];
        else
            AT8(pi, 0x15) = TupCCReverse[t->u.h.type & 0xf];
    }
}

/* 0x10c9dc80 PogoFixCBranch  regs: t eax, cc bl */
void __fastcall PogoFixCBranch(TUPLE* t, unsigned char cc)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    unsigned char b = t->u.h.type & 0xf;
    unsigned char a = AT8(pi, 0x15);
    if (TupCCUnsigned[a] != 0)
        a = TupCCUnsigned[a];
    if (TupCCUnsigned[b] != 0)
        b = TupCCUnsigned[b];
    if (a != b)
        AT8(pi, 0x15) = TupCCInverse[cc];
    else
        AT8(pi, 0x15) = cc;
}

/* 0x10c9dcd0 PogoRemoveLoopBranchReferences */
void __fastcall PogoRemoveLoopBranchReferences(TUPLE* br)
{
    if (POGO_COND_BRANCH(br)) {
        TUPLE* t;
        for (t = br->u.ins.prev; t != 0 && t->u.h.kind != TK_BLOCK && t->u.h.kind != TK_LABEL; t = t->u.ins.prev) {
            if (t->u.h.kind == TK_CALL && t->u.ins.x20.pogo != 0 &&
                AT32(t->u.ins.x20.pogo, 0x20) == (unsigned)br)
                AT32(t->u.ins.x20.pogo, 0x20) = 0;
        }
    }
}

/* 0x10c9dd40 PogoTupCondToUncondBranch */
#pragma inline_depth(0)
void __fastcall PogoTupCondToUncondBranch(TUPLE* br, int taken)
{
    PROBEINFO* pi = (PROBEINFO*)br->u.ins.x20.pogo;
    if ((int)AT32(pi, 0x10) > 2) {
        br->u.ins.x20.pogo = 0;
        return;
    }
    {
        POGOBRANCHINFO* bi;
        PogoCurCallSite = pi->cs;
        bi = PBI_OF(pi);
        if (bi != 0) {
            unsigned char a = AT8(pi, 0x15);
            unsigned char b = br->u.h.type & 0xf;
            if (TupCCUnsigned[a] != 0)
                a = TupCCUnsigned[a];
            if (TupCCUnsigned[b] != 0)
                b = TupCCUnsigned[b];
            if ((a != b) ^ (AT32(bi, 0xc) == 1))
                taken = (taken == 0);
        }
        if (PogoFlag == 1) {
            PogoSetBranchStatus(pi, taken ? 2 : 3);
        } else if (PogoFlag == 2 && PogoHaveCounts == 0) {
            i64 cnt;
            if (PogoGetBranchInfoCount(pi, taken == 0, &cnt) != 0) {
                TUPLE* p = TupMakeProbe(0xc);
                *(i64*)((char*)p->u.ins.x20.probe + 0x18) = cnt;
                p->u.ins.prev = br->u.ins.prev;
                br->u.ins.prev = p;
                p->u.h.next = br;
                p->u.ins.prev->u.h.next = p;
            }
        }
        PogoRemoveLoopBranchReferences(br);
    }
    br->u.ins.x20.pogo = 0;
}
#pragma inline_depth()

/* 0x10c9de60 PogoTupRemove  regs: t esi */
void __fastcall PogoTupRemove(TUPLE* t)
{
    if ((t->u.h.iflags & 1) != 0 && t->u.ins.x20.pogo != 0) {
        int ty = AT32(t->u.ins.x20.pogo, 4);
        if (ty == 0x13) {
            PogoTupRemoveBranch(t);
        } else if (ty == 0x12) {
            PogoTupRemoveCall(t);
        } else if (t->u.h.kind == TK_EHINSTR && t->u.h.opcode == OPPROBE) {
            PogoTupRemoveProbe(t);
        }
        t->u.ins.x20.pogo = 0;
    }
}

/* 0x10c9dec0 PogoTupRemoveBranch  regs: br stack */
void __fastcall PogoTupRemoveBranch(TUPLE* br)
{
    PROBEINFO* pi = (PROBEINFO*)br->u.ins.x20.pogo;
    if (PogoFlag == 1) {
        if (pi->id != 0) {
            PogoSetBranchStatus(pi, 4);
            PogoRemoveLoopBranchReferences(br);
            return;
        }
    } else if (PogoFlag == 2 && PogoHaveCounts == 0 && FPogoFreeWheelingRemove == 0 &&
               br->u.h.kind == TK_BRANCH &&
               ((int)AT32(pi, 0x10) < 2 || (AT32(pi, 0x10) == 4 && (AT8(pi, 0x16) & 0x10) != 0))) {
        i64 c1, c2;
        TUPLE* p;
        PogoCurCallSite = pi->cs;
        if ((int)AT32(pi, 0x10) < 2) {
            if (PogoGetBranchInfoCount(pi, 0, &c1) == 0)
                return;
            if (PogoGetBranchInfoCount(pi, 1, &c2) == 0)
                return;
        } else {
            c1 = *(i64*)((char*)pi + 0x20);
            c2 = *(i64*)((char*)pi + 0x28);
        }
        p = TupMakeProbe(0xc);
        *(i64*)((char*)p->u.ins.x20.probe + 0x18) = c1 + c2;
        p->u.h.next = br->u.ins.prev->u.h.next;
        br->u.ins.prev->u.h.next = p;
        p->u.ins.prev = br->u.ins.prev;
        p->u.h.next->u.ins.prev = p;
    }
    PogoRemoveLoopBranchReferences(br);
}

/* 0x10c9dfd0 PogoTupRemoveProbe  regs: t eax */
void __fastcall PogoTupRemoveProbe(TUPLE* t)
{
    if (FPogoFreeWheelingProbeRemove == 0 && AT32(t->u.ins.x20.probe, 4) == 5) {
        unsigned p = AT32(t->u.ins.x20.probe, 0x18);
        if (PogoFlag == 1) {
            POGOBR* n = (POGOBR*)AT32(p, 0x18);
            while (n != 0) {
                while (n != 0 && AT32(n, 0x18) != (unsigned)t)
                    n = (POGOBR*)AT32(n, 0);
                if (n != 0)
                    AT32(n, 0x18) = 0;
            }
        }
    }
}

/* 0x10c9e010 PogoTupRemoveCall  regs: t eax */
void __fastcall PogoTupRemoveCall(TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    if (t->u.h.kind != TK_CALL)
        return;
    if (PogoFlag == 1) {
        TUPLE* leaf = t->u.instr.src;
        SSR_FUNC* callee;
        if (leaf->u.h.kind == TK_CODEADDR) {
            callee = (SSR_FUNC*)leaf->u.sym.u.ssr;
        } else {
            if (((1 << leaf->u.h.kind) & 0x1e) == 0)
                return;
            callee = (SSR_FUNC*)leaf->u.sym.u.sym->base->ssr;
            if (callee == 0 || (callee->attr & 0x400) == 0)
                return;
        }
        if (callee != 0) {
            PGEDGE* e = PogoCgFindCallGraphCallee(Entry->cg, callee);
            if (e != 0) {
                PGSITE* s = PogoCgFindCallGraphCallSite(e, AT32(pi, 0x10));
                if (s != 0 && NoCodeGenPass == 0)
                    s->pathval = -1;
            }
        }
    } else if (PogoHaveCounts == 0 && FPogoFreeWheelingRemove == 0) {
        i64 c0, c1;
        PogoCurCallSite = pi->cs;
        if (PogoGetCallInfoCount(pi, 0, &c0) != 0) {
            TUPLE* p;
            PogoGetCallInfoCount(pi, 1, &c1);
            p = TupMakeProbe(0);
            AT32(p->u.ins.x20.probe, 8) = pi->id + AT8(pi, 0x48) * 2;
            {
                TUPLE* prev = t->u.ins.prev;
                p->u.h.next = prev->u.h.next;
                prev->u.h.next = p;
                p->u.ins.prev = prev;
                p->u.h.next->u.ins.prev = p;
            }
            if (c0 != c1) {
                TUPLE* next;
                p = TupMakeProbe(0);
                AT32(p->u.ins.x20.probe, 8) = pi->id + 1 + AT8(pi, 0x48) * 2;
                next = t->u.h.next;
                p->u.ins.prev = next->u.ins.prev;
                next->u.ins.prev = p;
                p->u.h.next = next;
                p->u.ins.prev->u.h.next = p;
            }
        }
    }
}

/* 0x10c9e170 PogoTupChangeSDSUtoSDMU  regs: t stack */
void __fastcall PogoTupChangeSDSUtoSDMU(TUPLE* t)
{
    {
    SYMLIST* l;
    for (l = (SYMLIST*)AT32(t, 0x2c); l != 0; l = l->next) {
        if (((1 << AT8(l, 8)) & 6) != 0) {
            SYM* s = (SYM*)AT32(l, 0x18);
            if (AT32(s, 0x14) != 0) {
                SYM* o = (SYM*)AT32(s, 8);
                if (AT32(o, 0xc) == 0) {
                    AT32(s, 0x14) = 0;
                } else {
                    {
                        SYM* p = (SYM*)AT32(s, 8);
                        while (p != 0) {
                            if (p == s ||
                                ((int)AT32(p, 0x24) < (int)(AT32(s, 0x20) + AT32(s, 0x24)) &&
                                 (int)AT32(s, 0x24) < (int)(AT32(p, 0x20) + AT32(p, 0x24))))
                                AT32(p, 0x14) = 0;
                            p = (SYM*)AT32(p, 0xc);
                        }
                    }
                }
            }
        }
    }
    }
    {
    SYMLIST* l;
        for (l = (SYMLIST*)AT32(t, 0x28); l != 0; l = l->next) {
        if (((1 << AT8(l, 8)) & 6) != 0) {
            SYM* s = (SYM*)AT32(l, 0x18);
            if (AT32(s, 0x14) != 0) {
                SYM* o = (SYM*)AT32(s, 8);
                if (AT32(o, 0xc) == 0) {
                    AT32(s, 0x14) = 0;
                } else {
                    {
                        SYM* p = (SYM*)AT32(s, 8);
                        while (p != 0) {
                            if (p == s ||
                                ((int)AT32(p, 0x24) < (int)(AT32(s, 0x20) + AT32(s, 0x24)) &&
                                 (int)AT32(s, 0x24) < (int)(AT32(p, 0x20) + AT32(p, 0x24))))
                                AT32(p, 0x14) = 0;
                            p = (SYM*)AT32(p, 0xc);
                        }
                    }
                }
            }
        }
        }
    }
}

/* 0x10c9e250 PogoLoopRecogDone */
void __fastcall PogoLoopRecogDone(FUNC* f)
{
    int r;
    PogoFinishedLoopRecog = 1;
    PogoFirstAnnotation = 1;
    PogoHaveCounts = 1;
    if (PogoFgCheckZeroTripTestsAndCalls(f, 0) == 0) {
        PogoProbedTupleMismatch(f);
        return;
    }
    PogoCountCheckFailed = 0;
    if (PogoDontAnnotateFG == 0) {
        FIntrinsicBranchRedirection = 0;
        r = PogoFgAnnotationPropagation(f);
    } else {
        r = 0;
    }
    PogoFirstAnnotation = 0;
    PogoRemoveProbes(f);
    if (r != 0)
        PogoFixOPEXITGOTOs(f);
}

/* 0x10c9e2d0 PogoFixOPEXITGOTOs  regs: f eax */
void __fastcall PogoFixOPEXITGOTOs(FUNC* f)
{
    BLOCK* exitb = (BLOCK*)f->fg->g.last;
    TUPLE* t = exitb->end->u.ins.prev;
    TUPLE* lab;
    SSR_LABEL* target;
    BLOCK* b;
    volatile int changed = 0;
    for (; t != 0; t = t->u.ins.prev) {
        if ((t->u.h.iflags & 1) != 0 || t->u.h.kind == TK_LABEL)
            break;
    }
    if (t != 0 && t->u.h.kind == TK_LABEL) {
        lab = t;
        target = (SSR_LABEL*)AT32(t, 0x24);
    } else {
        SSR_LABEL* l = (SSR_LABEL*)newlabel();
        lab = TupAlloc(TK_LABEL);
        lab->u.h.opcode = OPLABEL;
        AT32(lab, 0x24) = (unsigned)l;
        l->tuple = lab;
        lab->u.ins.line = 0;
        AT32(lab, 0x20) = (unsigned)exitb;
        target = l;
        t = exitb->end->u.ins.prev;
        lab->u.ins.prev = t->u.ins.prev;
        t->u.ins.prev = lab;
        lab->u.h.next = t;
        lab->u.ins.prev->u.h.next = lab;
    }
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* last = b->end->u.ins.prev;
        if (last->u.h.opcode == 0x2c7) {
            FgChangeSink(b->n.succs, exitb, f);
            TupReplaceBranchTarget(last, (TUPLE*)lab, 0);
            changed = 1;
        }
    }
    if (changed) {
        TUPLE* cur;
        TUPLE* stop;
        int n = 0;
        PogoDontAnnotateFG = 1;
        FgFreeExistingGraph(f);
        stop = FIRSTBLK(f)->first;
        for (cur = exitb->end->u.ins.prev; cur != stop;) {
            TUPLE* nx = cur->u.ins.prev;
            if (cur->u.h.opcode == 0x2c7)
                FgRemoveDeadCodeAfterBranchOrReturn(f, cur);
            else if (cur->u.h.kind == TK_LABEL && FgCanRemoveLabel(cur))
                TupRemoveLabel(cur);
            cur = nx;
        }
        FgBuildFlowGraph(f);
        for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
            b->number = n++;
        if (n > 0x7ffffffe) {
            MultiByteToWideChar(0xfde9, 0, f->entry->name, -1, Tmp_wbufname, 0x1020);
            fatal(0x35, Tmp_wbufname);
        }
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
    }
}

/* 0x10c9e4d0 PogoTupNeedsSimpleProbe  regs: t esi */
int __fastcall PogoTupNeedsSimpleProbe(TUPLE* t)
{
    if (t->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(t) && t->u.h.opcode != 0x2c6)
        return 1;
    if (t->u.h.opcode == 0x2d1)
        return 1;
    if (t->u.h.kind == TK_EHINSTR && (t->u.h.opcode == 0x2d5 || t->u.h.opcode == 0x2d0 ||
        t->u.h.opcode == 0x2d3 || t->u.h.opcode == 0x2e0))
        return 1;
    if (t->u.h.opcode == 0x2c1)
        return 1;
    if (t->u.h.kind == TK_CALL && PogoIgnoreCallTuple(t) == 0)
        return 1;
    if (t->u.h.opcode == 0x2c2)
        return 1;
    if (t->u.h.kind != TK_INTRINSIC)
        return 0;
    {
        unsigned intrin = t->u.intrin.intrin;
        if (PogoMdIntrinIsCall((u16)intrin) == 0 && CgiIntrinProducesFlow((u16)intrin) == 0)
            return 0;
    }
    return 1;
}

/* 0x10c9e590 PogoTupNeedsValueProbe  regs: t esi */
int __fastcall PogoTupNeedsValueProbe(TUPLE* t)
{
    if (t->u.h.kind == TK_SWITCH)
        goto ret1;
    if ((unsigned)(t->u.h.opcode - 0x2ad) <= 2 && ((1 << (t->u.h.type >> 12)) & 0x1e) != 0 &&
        (t->u.h.type & 0xfff) <= 4)
        goto ret1;
    if (t->u.h.kind != TK_CALL)
        goto ret0;
    {
        TUPLE* fn = t->u.instr.src;
        if (fn->u.h.kind == TK_ICONST && fn->u.sym.u.sym != 0 && 0) {}
        if (AT8(AT32(t, 0x28), 8) == 2 && AT32(AT32(AT32(t, 0x28), 0x18), 0) != 0 &&
            strstr(*(char**)(AT32(AT32(AT32(t, 0x28), 0x18), 0) + 4), "PogoAutoSweep") != 0)
            goto ret0;
        if (TupGetCallFeSym(t) != 0)
            goto ret0;
    }
    goto ret1;
ret0:
    return 0;
ret1:
    return 1;
}

/* 0x10c9e610 PogoAllocProbeInfo */
__declspec(noinline) PROBEINFO* __fastcall PogoAllocProbeInfo(int type)
{
    PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
    pi->type = type;
    pi->cs = CURCS;
    return pi;
}

/* 0x10c9e630 PogoSetBranchInfo  regs: t esi */
PROBEINFO* __fastcall PogoSetBranchInfo(TUPLE* t, int type, int id)
{
    PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
    pi->cs = CURCS;
    pi->type = 0x13;
    t->u.ins.x20.pogo = pi;
    AT32(pi, 0x10) = type;
    pi->id = id;
    if (t->u.h.kind == TK_BRANCH) {
        unsigned char cc = t->u.h.type & 0xf;
        AT16(pi, 0x16) &= 0xffef;
        AT8(pi, 0x15) = cc;
    } else {
        AT8(pi, 0x15) = 0;
        AT16(pi, 0x16) &= 0xffef;
    }
    return pi;
}

/* 0x10c9e690 PogoSetSwitchBranchInfo  regs: t esi */
__declspec(noinline) void __fastcall PogoSetSwitchBranchInfo(TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
    unsigned char cc;
    pi->type = 0x13;
    pi->cs = CURCS;
    t->u.ins.x20.pogo = pi;
    AT32(pi, 0x10) = 4;
    cc = t->u.h.type & 0xf;
    AT16(pi, 0x16) |= 3;
    AT8(pi, 0x15) = cc;
}

/* 0x10c9e6d0 PogoSetCallIntrInfo */
PROBEINFO* __fastcall PogoSetCallIntrInfo(TUPLE* t, int id)
{
    PROBEINFO* pi = (PROBEINFO*)getmem(0, 0x50);
    pi->cs = CURCS;
    pi->type = 0x12;
    t->u.ins.x20.pogo = pi;
    AT8(pi, 0x49) &= 0xfe;
    pi->id = id;
    return pi;
}

/* 0x10c9e710 PogoLookupZTripBranchInfo  regs: pi esi */
POGOBR* __fastcall PogoLookupZTripBranchInfo(PROBEINFO* pi)
{
    POGOBR* n = pi->cs->table[(unsigned)pi->id % (unsigned)AT16(pi->cs, 0x34)];
    for (; n != 0; n = n->next)
        if (n->id16 == pi->id && n->b10 == 1 && n->f08 == AT32(pi, 0x10))
            return n;
    return 0;
}

/* 0x10c9e750 PogoLookupBranchInfoFromData  regs: id esi, kind bl, f08 edi */
POGOBR* __fastcall PogoLookupBranchInfoFromData(CALLSITE* cs, unsigned id, unsigned kind, unsigned f08)
{
    POGOBR* n = cs->table[id % AT16(cs, 0x34)];
    for (; n != 0; n = n->next)
        if (n->id16 == id && n->b10 == kind && n->f08 == f08)
            return n;
    return 0;
}

/* 0x10c9e790 PogoSetBranchStatus, also PogoSetBranchStatusDammit (same address)  regs: pi eax */
NOINL
void __fastcall PogoSetBranchStatus(PROBEINFO* pi, int status)
{
    if ((int)AT32(pi, 0x10) <= 2) {
        POGOBR* n = PogoLookupBranchInfoFromData(pi->cs, pi->id, AT8(pi, 0x14), AT32(pi, 0x10));
        if (n != 0)
            n->f0c = status;
        else
            PogoAddBranchStatus(pi->cs, pi->id, AT8(pi, 0x14), AT32(pi, 0x10), status, 0);
    }
}
INL

/* 0x10c9e7e0 PogoAddBranchStatus  regs: cs esi, id ebx */
void __fastcall PogoAddBranchStatus(CALLSITE* cs, unsigned id, unsigned char kind, unsigned f08, unsigned f0c, unsigned f14)
{
    unsigned bucket = id % AT16(cs, 0x34);
    POGOBR* n = (POGOBR*)getmem(0, 0x18);
    n->b10 = kind;
    n->f08 = f08;
    n->id16 = (unsigned short)id;
    n->f0c = f0c;
    n->f14 = f14;
    n->next = cs->table[bucket];
    cs->table[bucket] = n;
}

/* 0x10c9e830 PogoBranchStatusIsLive  regs: status eax */
__declspec(noinline) int __fastcall PogoBranchStatusIsLive(int status)
{
    return status == 0 || status == 1;
}

/* 0x10c9e850 PogoBranchIsLive  regs: t eax */
int __fastcall PogoBranchIsLive(TUPLE* t)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    int ty = AT32(pi, 0x10);
    POGOBR* n;
    if (ty == 5)
        goto no;
    if (ty > 2)
        goto yes;
    n = PogoLookupBranchInfoFromData(pi->cs, pi->id, AT8(pi, 0x14), ty);
    if (n == 0)
        goto no;
    if (n->f0c == 0 || n->f0c == 1)
        goto yes;
no:
    return 0;
yes:
    return 1;
}

/* 0x10c9e890 PogoGetBranchStatus  regs: pi eax */
int __fastcall PogoGetBranchStatus(PROBEINFO* pi)
{
    POGOBR* n;
    if (AT32(pi, 0x10) == 5)
        return 4;
    if ((int)AT32(pi, 0x10) > 2)
        return 0;
    n = PogoLookupBranchInfoFromData(pi->cs, pi->id, AT8(pi, 0x14), AT32(pi, 0x10));
    if (n == 0)
        return 6;
    return n->f0c;
}

/* 0x10c9e8d0 PogoTupCopy  regs: from esi (jump table on the probe-info type) */
void __fastcall PogoTupCopy(int unique, TUPLE* to, TUPLE* from)
{
    PROBEINFO* pi = (PROBEINFO*)from->u.ins.x20.pogo;
    if (pi == 0)
        return;
    switch (pi->type) {
    case 18:
        PogoDuplicateCallIntrin(from, to, unique);
        return;
    case 19:
        PogoDuplicateBranch(from, to, unique);
        return;
    case 0: case 23:
        break;
    default: __assume(0);
    case 20:
        if (PogoFlag == 1) {
            if (PogoMdValueProfileOpcode(to->u.h.opcode) != 0) {
                to->u.ins.x20.pogo = 0;
                from->u.ins.x20.pogo = 0;
            }
        }
        break;
    }
}

/* 0x10c9e950 PogoDuplicateBranch  regs: from eax, to edx, unique ecx */
NOINL
void __fastcall PogoDuplicateBranch(TUPLE* from, TUPLE* to, int unique)
{
    PROBEINFO* pi;
    PROBEINFO* n;
    if (PogoFromSplitting != 0)
        unique = 0;
    pi = (PROBEINFO*)from->u.ins.x20.pogo;
    to->u.ins.x20.pogo = 0;
    PogoCurCallSite = pi->cs;
    n = PogoSetBranchInfo(to, AT32(pi, 0x10), pi->id);
    if (unique == 0) {
        AT16(n, 0x16) = (AT16(n, 0x16) & ~0x10) | (AT16(pi, 0x16) & 0x10);
        *(i64*)((char*)n + 0x20) = *(i64*)((char*)pi + 0x20);
        *(i64*)((char*)n + 0x28) = *(i64*)((char*)pi + 0x28);
    }
}
INL

/* 0x10c9e9b0 PogoDuplicateCallIntrin  regs: to edi */
void __fastcall PogoDuplicateCallIntrin(TUPLE* from, TUPLE* to, int unique)
{
    PROBEINFO* src = (PROBEINFO*)from->u.ins.x20.pogo;
    PROBEINFO* n;
    unsigned id;
    PogoCurCallSite = src->cs;
    id = src->id;
    to->u.ins.x20.pogo = 0;
    n = (PROBEINFO*)getmem(0, 0x50);
    n->cs = CURCS;
    n->type = 0x12;
    to->u.ins.x20.pogo = n;
    AT8(n, 0x49) &= 0xfe;
    n->id = id;
    AT32(n, 0x10) = AT32(src, 0x10);
    AT8(n, 0x49) = (AT8(n, 0x49) & ~4) | (AT8(src, 0x49) & 4);
    if (PogoFlag == 1) {
        if (from->u.h.kind == TK_INTRINSIC) {
            AT8(n, 0x49) |= 0x20;
            AT8(src, 0x49) |= 0x20;
        }
    } else if (PogoFromSplitting != 0 || unique == 0) {
        AT8(n, 0x49) = (AT8(n, 0x49) & ~1) | (AT8(src, 0x49) & 1);
        AT8(n, 0x49) = (AT8(n, 0x49) & ~2) | (AT8(src, 0x49) & 2);
        *(i64*)((char*)n + 0x28) = *(i64*)((char*)src + 0x28);
        AT8(n, 0x49) = (AT8(n, 0x49) & ~0x20) | (AT8(src, 0x49) & 0x20);
    }
}

/* 0x10c9ea70 PogoNonReturnCount  regs: from eax, end ecx; sums the "not taken" counts of the call probes in [from, end) */
i64 __fastcall PogoNonReturnCount(TUPLE* from, TUPLE* end)
{
    i64 n = 0;
    TUPLE* stop = end->u.h.next;
    while (from != stop) {
        PROBEINFO* pi;
        if ((from->u.h.iflags & 1) != 0 && (pi = (PROBEINFO*)from->u.ins.x20.pogo) != 0 &&
            AT32(pi, 4) == 0x12 && (AT8(pi, 0x49) & 0x20) == 0)
            n += *(i64*)((char*)pi + 0x28);
        from = from->u.h.next;
    }
    return n;
}

/* 0x10c9eab0 PogoRecordDynInstr */
void __fastcall PogoRecordDynInstr(FUNC* f)
{
    if (PogoLogFilename != 0 || (AT8(Module, 0x44c) & 2) != 0) {
        FgBuildFlowGraphMinimal(f);
        PogoFuncDynamicInstr = PogoFgDynamicInstrCount(f);
        PogoWriteLog("CNT:\tDynamic instruction count: %I64d\n", PogoFuncDynamicInstr);
        FgFreeExistingGraph(f);
    }
}

/* 0x10c9eb00 PogoBiasedBranch  regs: t eax, pct ebx */
int __fastcall PogoBiasedBranch(TUPLE* t, int pct)
{
    PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
    i64 total = *(i64*)((char*)pi + 0x20) + *(i64*)((char*)pi + 0x28);
    int p;
    if (total == 0)
        return 0;
    p = (int)(*(i64*)((char*)pi + 0x20) * 100 / total);
    if (p < pct && (100 - p) < pct)
        return 0;
    return 1;
}

/* 0x10c9eb50 PogoGenerateThunk */
void __fastcall PogoGenerateThunk(FUNC* unused2)
{
    FUNC* f = (FUNC*)unused2;
    SSR_FUNC* callee = (SSR_FUNC*)AT32(f->entry, 0xac);
    TUPLE *entry, *exit_, *a, *b, *c, *probe, *ins;
    PROBEINFO* pi;
    AT32(f, 0xac) |= 0x2000;
    entry = TupAlloc(TK_ENTRY);
    entry->u.h.opcode = 0x2f4;
    AT32(entry, 0x20) = (unsigned)f;
    entry->u.ins.line = (unsigned short)LineOffset;
    {
        TUPLE* first = FIRSTBLK(f)->first;
        entry->u.h.next = first->u.h.next;
        first->u.h.next = entry;
        entry->u.ins.prev = first;
        entry->u.h.next->u.ins.prev = entry;
    }
    exit_ = TupAlloc(TK_EXIT);
    exit_->u.h.opcode = 0x2f5;
    AT32(exit_, 0x20) = (unsigned)f;
    exit_->u.ins.line = (unsigned short)LineOffset;
    {
        TUPLE* last = ((BLOCK*)f->fg->g.last)->end;
        exit_->u.ins.prev = last->u.ins.prev;
        last->u.ins.prev = exit_;
        exit_->u.h.next = last;
        exit_->u.ins.prev->u.h.next = exit_;
    }
    a = TupAlloc(TK_CODEADDR);
    a->u.h.opcode = OPEXTERNAL;
    a->u.h.type = TyPtrType;
    a->u.sym.u.sym = (SYM*)callee;
    b = PogoRegTup(&RegSym[5]);
    c = PogoRegTup(&RegSym[1]);
    ins = TupMakeUnary(0xc, 0x1004, c, a, TupInsertAfter, entry);
    TupAppendDst(ins, PogoRegTup(&RegSym[5]));
    {
        TUPLE* d = PogoRegTup(&RegSym[1]);
        TUPLE* p = TupMakeUnary(0xd, 0x1004, PogoRegTup(&RegSym[5]), d, TupInsertAfter, ins);
        TupAppendSrc(p, PogoRegTup(&RegSym[5]));
    }
    pi = (PROBEINFO*)getmem(0, 0x50);
    pi->cs = CURCS;
    pi->type = 0xb;
    probe = TupAlloc(TK_EHINSTR);
    AT32(probe, 0x20) = (unsigned)pi;
    probe->u.ins.line = (unsigned short)LineOffset;
    probe->u.h.opcode = OPPROBE;
    probe->u.h.type = 0x1004;
    probe->u.h.iflags |= 1;
    AT32(pi, 0x1c) = 1;
    AT32(probe->u.ins.x20.probe, 0x24) = AT16(callee->cg, 0x8a);
    AT32(probe->u.ins.x20.probe, 8) = 0;
    probe->u.h.next = ins->u.h.next;
    ins->u.h.next = probe;
    probe->u.ins.prev = ins;
    probe->u.h.next->u.ins.prev = probe;
    PogoMdLowerPathProbe(f, probe);
    probe->u.ins.prev->u.h.next = probe->u.h.next;
    probe->u.h.next->u.ins.prev = probe->u.ins.prev;
    TupFree(probe);
    TupMakeBranch(0x10, 0, a, 0, 0, TupInsertBefore, exit_);
}

/* 0x10c9edd0 PogoProbeIntrinsicFuncPre  regs: out eax, t stack */
TUPLE* __fastcall PogoProbeIntrinsicFuncPre(PROBEINFO** out, TUPLE* t)
{
    PROBEINFO* pi;
    TUPLE* p;
    SBV* sbv;
    TUPLE* u;
    pi = (PROBEINFO*)t->u.ins.x20.pogo;
    if (t->u.h.kind == TK_INTRINSIC) {
        if (t->u.intrin.intrin == 0x6d9)
            return 0;
    } else if (t->u.h.kind == TK_CALL && pi != 0 && AT32(pi, 4) == 4 &&
               (AT8(pi, 0x18) & 8) != 0) {
        return 0;
    }
    *out = pi;
    if (pi == 0 || pi->type == 0x11)
        return 0;
    p = TupMakeProbe(7);
    AT32(pi, 0x1c) = (unsigned)p;
    AT32(p->u.ins.x20.probe, 8) = pi->id;
    p->u.h.next = t->u.h.next;
    t->u.h.next = p;
    p->u.ins.prev = t;
    p->u.h.next->u.ins.prev = p;
    sbv = SbvCreate(0);
    for (u = (TUPLE*)AT32(t, 0x28); u != 0; u = u->u.h.next) {
        if (((1 << u->u.h.kind) & 6) != 0 && AT32(AT32(u, 0x18), 0x14) != 0) {
            int op = AT32(AT32(AT32(u, 0x18), 0x14), 4);
            if (op == 0x28a || op == 0x29d)
                SbvSetBitGInl(AT32(AT32(u, 0x1c), 0x1c), sbv);
        }
    }
    while (sbv->head != 0) {
        for (t = t->u.ins.prev; t != 0; t = t->u.ins.prev)
            if (t->u.h.opcode == 0x28a)
                break;
        if (t == 0)
            break;
        SbvTestAndClrBit(AT32(AT32(t, 0x2c), 0x1c), sbv);
    }
    SbvFreeList(sbv);
    return p->u.ins.prev;
}

/* 0x10c9ef30 PogoProbeIntrinsicFunc  regs: t stack, pi stack
   Splits the block around an expanded intrinsic call and fills in branch counts. */
__declspec(noinline) i64 __fastcall PogoNonReturnCount(TUPLE* from, TUPLE* end);
__declspec(noinline) PROBEINFO* __fastcall PogoSetBranchInfo(TUPLE* t, int type, int id);
__declspec(noinline) void __fastcall PogoSetBranchStatus(PROBEINFO* pi, int status);
void __fastcall PogoProbeIntrinsicFunc(TUPLE* unused, TUPLE* start, PROBEINFO* pi)
{
    TUPLE* p;
    TUPLE* cur;
    TUPLE* end;
    TUPLE* probe;
    BLOCK* blk;
    int nb = 0;
    i64 total = 0, rest = 0;
    unsigned id;
    if (start == 0)
        return;
    PogoCurCallSite = pi->cs;
    id = PogoFlag == 1 ? 0 : pi->id;
    for (p = start; p != 0 && p->u.h.kind != TK_BLOCK; p = p->u.ins.prev)
        ;
    blk = (BLOCK*)AT32(p, 0x20);
    if (PogoFlag == 2)
        rest = *(i64*)((char*)blk + 400) - PogoNonReturnCount(p, start);
    probe = (TUPLE*)AT32(pi, 0x1c);
    end = probe;
    while (end->u.h.kind != TK_LABEL && ((1 << end->u.h.kind) & 0x140000) == 0 && end->u.h.kind != TK_CALL &&
           end->u.h.opcode != 0x298 && end != start->u.h.next)
        end = end->u.ins.prev;
    if (end->u.h.kind == TK_CALL || (end->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(end)))
        end = end->u.h.next;
    total = rest;
    for (p = start->u.h.next; p != end;) {
        TUPLE* nx = p->u.h.next;
        int k = p->u.h.kind;
        if (k == TK_BRANCH) {
            FPogoProbabilitiesUsed = 1;
            blk = (BLOCK*)FgSplitBlock(Function, blk, nx);
            if (nx->u.h.kind == TK_LABEL)
                AT32(nx, 0x20) = 0;
            if (POGO_COND_BRANCH(p)) {
                PROBEINFO* bi = PogoSetBranchInfo(p, 3, id);
                AT8(bi, 0x14) = nb++;
                if (PogoFlag == 2) {
                    PogoSetBranchStatus(bi, 0);
                    if (nb == 1 && (AT8(pi, 0x4a) & 1) != 0) {
                        i64 half = total / 2;
                        total -= half;
                        *(i64*)((char*)bi + 0x20) = half;
                    } else {
                        *(i64*)((char*)bi + 0x20) = 0;
                    }
                    AT16(bi, 0x16) |= 0x10;
                    *(i64*)((char*)bi + 0x28) = total;
                    {
                        void* lp = (void*)AT32(AT32(AT32(AT32(p, 0x28), 0x18), 0x33), 0x20);
                        if (lp != 0)
                            PogoProbeIntrinsicLoop(lp, blk, total, 0);
                    }
                }
            }
        } else if (k == TK_LABEL) {
            if (p->u.ins.prev->u.h.kind != TK_BLOCK)
                blk = (BLOCK*)FgSplitBlock(Function, blk, p);
            AT32(p, 0x20) = (unsigned)blk;
            if (PogoFlag == 2 && (AT8(AT32(p, 0x24), 0x43) & 4) == 0) {
                rest = 0;
                total = 0;
                while (p->u.h.kind != TK_BRANCH) {
                    if (p->u.h.kind == TK_LABEL) {
                        i64 c = PogoIntrinBranchFromCount(p, start, *(i64*)((char*)blk + 400));
                        total = c;
                        rest += c;
                    }
                    p = p->u.ins.prev;
                    if (p == start) {
                        rest = *(i64*)((char*)blk + 400);
                        break;
                    }
                }
                total = rest;
                if (p->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(p))
                    total += *(i64*)((char*)AT32(p, 0x20) + 0x28);
            }
        } else if (k == TK_CALL) {
            if (pi->type == 0x12 && AT32(p, 0x20) == (unsigned)pi)
                pi = 0;
        } else if (p->u.h.opcode == 0x298) {
            pi = 0;
        }
        p = nx;
    }
    probe->u.ins.prev->u.h.next = probe->u.h.next;
    probe->u.h.next->u.ins.prev = probe->u.ins.prev;
    TupFree(probe);
}

/* 0x10c9f300 PogoIntrinBranchFromCount */
i64 __fastcall PogoIntrinBranchFromCount(TUPLE* lab, TUPLE* stop, i64 cnt)
{
    i64 sum = 0;
    ARC* e;
    for (e = (ARC*)AT32(lab, 0x28); e != 0; e = e->e.next_succ) {
        TUPLE* t = (TUPLE*)AT32(e, 0xc);
        if (t->u.h.kind == TK_BRANCH && !POGO_COND_BRANCH(t)) {
            for (t = t->u.ins.prev; t != 0; t = t->u.ins.prev) {
                if (t == stop) {
                    sum += cnt;
                    break;
                }
                if (t->u.h.kind == TK_LABEL) {
                    if ((AT8(AT32(t, 0x24), 0x43) & 4) != 0)
                        break;
                    sum += PogoIntrinBranchFromCount(t, stop, cnt);
                } else if (((1 << t->u.h.kind) & 0x140000) != 0) {
                    break;
                }
            }
            if (t == stop || t->u.h.kind == TK_LABEL)
                continue;
            if (t->u.h.kind == TK_BRANCH && !POGO_COND_BRANCH(t))
                continue;
        }
        if (t->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(t))
            sum += *(i64*)((char*)AT32(t, 0x20) + 0x20);
        else
            sum += **(i64**)((char*)t + 0x1c);
    }
    return sum;
}

/* 0x10c9f4a0 PogoProbeIntrinsicLoop  regs: first ebx?, last edi? */
void __fastcall PogoProbeIntrinsicLoop(BLOCK* first, BLOCK* last, i64 count, int flag)
{
    TUPLE* tail = ((TUPLE*)AT32(last, 0x20))->u.ins.prev;
    int n = 0;
    BLOCK* b;
    i64 ten;
    i64 rest = count;
    i64 share = 0;
    i64* one;
    for (b = first; b != last; b = (BLOCK*)b->n.next) {
        TUPLE* br = b->end->u.ins.prev;
        unsigned char* cp = (unsigned char*)AT32(AT32(AT32(br, 0x28), 0x18), 0x33);
        if (br->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(br) && AT32(cp, 0x20) == 0)
            n++;
    }
    ten = count * 10;
    if (n != 0) {
        int left = n;
        if (flag == 0)
            rest = count * 5 / 100;
        share = rest / n;
        count -= rest;
        for (b = first; b != last; b = (BLOCK*)b->n.next) {
            TUPLE* br = b->end->u.ins.prev;
            unsigned char* cp = (unsigned char*)AT32(AT32(AT32(br, 0x28), 0x18), 0x33);
            if (br->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(br) && AT32(cp, 0x20) == 0) {
                PROBEINFO* pi = (PROBEINFO*)br->u.ins.x20.pogo;
                if (left == 1)
                    share = rest;
                rest -= share;
                ten -= share;
                left--;
                AT16(pi, 0x16) |= 0x10;
                *(i64*)((char*)pi + 0x28) = ten;
                *(i64*)((char*)pi + 0x20) = share;
                PogoSetBranchProb(br);
            }
        }
    }
    if (tail->u.h.kind == TK_BRANCH && POGO_COND_BRANCH(tail)) {
        PROBEINFO* pi = (PROBEINFO*)tail->u.ins.x20.pogo;
        AT16(pi, 0x16) |= 0x10;
        *(i64*)((char*)pi + 0x20) = ten - count;
        *(i64*)((char*)pi + 0x28) = count;
        PogoSetBranchProb(tail);
    }
    one = (i64*)getmem(0, 8);
    AT32(*(TUPLE**)((char*)first + 0x1c), 0x30) = (unsigned)one;
    *one = 1000000000;
}

/* 0x10c9f7c0 PogoPlaceScaleProbes  regs: where esi, after edi */
void __fastcall PogoPlaceScaleProbes(TUPLE* where, TUPLE* after)
{
    if (FPogoProbabilitiesValid != 0)
        FPogoProbabilitiesUsed = 1;
    if (where->u.h.kind != TK_EHINSTR || where->u.h.opcode != OPPROBE || AT32(where->u.ins.x20.probe, 4) != 0xf) {
        TUPLE* p = TupMakeProbe(0xf);
        TUPLE* q;
        AT32(p->u.ins.x20.probe, 8) = ++PogoScaleID;
        p->u.h.next = where->u.h.next;
        where->u.h.next = p;
        p->u.ins.prev = where;
        p->u.h.next->u.ins.prev = p;
        q = TupMakeProbe(0x10);
        AT32(q->u.ins.x20.probe, 8) = PogoScaleID;
        q->u.h.next = after->u.h.next;
        after->u.h.next = q;
        q->u.ins.prev = after;
        q->u.h.next->u.ins.prev = q;
    }
}

/* 0x10c9f840 PogoHandleLateIntrinsicBranch  regs: t eax */
NOINL
void __fastcall PogoHandleLateIntrinsicBranch(TUPLE* br, int id, int taken)
{
    PROBEINFO* pi = PogoSetBranchInfo(br, 3, 0);
    if (PogoFlag == 2) {
        TUPLE* p;
        BLOCK* blk;
        for (p = br->u.ins.prev; p != 0 && p->u.h.kind != TK_BLOCK; p = p->u.ins.prev)
            ;
        blk = (BLOCK*)AT32(p, 0x20);
        if (taken != 0) {
            *(i64*)((char*)pi + 0x28) = 0;
            *(i64*)((char*)pi + 0x20) = *(i64*)((char*)blk + 400);
        } else {
            *(i64*)((char*)pi + 0x20) = 0;
            *(i64*)((char*)pi + 0x28) = *(i64*)((char*)blk + 400);
        }
        AT16(pi, 0x16) |= 0x10;
    }
}
INL

/* 0x10c9f8c0 PogoOverridePragStat */
void __fastcall PogoOverridePragStat(SSR* s)
{
    unsigned entryFlags = AT32(Entry, 4);
    wchar_t modname[260];
    unsigned ovr;
    if (PogoDbGenerateModuleName(PogoPGDName, AT32(Module, 8), modname, 0x104) != 0) {
        if (PogoDbSetModule(modname) != 0) {
            if (PogoDbSetFunction(entryFlags, 0) != 0) {
                if (PogoDbReadFunctionOverride(&ovr) != 0 && (entryFlags & 1) != 0)
                    Speed = ovr & 1;
                PogoDbCloseFunction();
            }
            PogoDbCloseModule();
        }
    }
}

/* 0x10c9f970 PogoEmitTemplateData  regs: rec ebx */
SSR* __fastcall PogoEmitTemplateData(PGDREC* rec)
{
    signed char parity = -(signed char)(AT8(rec, 6) & 1);
    int size = ((parity & 4) + 4) * AT16(rec, 4) + 8;
    SSR* s = newnametab(Symtab, 6, size, 4, 0, 4, 0x80, 0);
    int n = 0;
    unsigned v = 4;
    DATAINIT* d;
    DATAINIT* e;
    DATAINIT* nx;
    do {
        n++;
        v >>= 1;
    } while (v != 0);
    AT32(s, 0x37) ^= (n * 0x2000000 ^ AT32(s, 0x37)) & 0x1e000000;
    d = (DATAINIT*)DAT_10d397f8;
    if (d != 0) {
        nx = (DATAINIT*)AT32(d, 8);
        memset(d, 0, 0x1e);
        DAT_10d397f8 = nx;
    } else {
        d = (DATAINIT*)getmem(4, 0x1e);
        nx = (DATAINIT*)DAT_10d397f8;
    }
    AT32(d, 0) = 0;
    AT32(d, 0x10) = AT32(s, 0x28);
    if (nx != 0) {
        DAT_10d397f8 = (void*)AT32(nx, 8);
        e = nx;
        memset(e, 0, 0x1e);
    } else {
        e = (DATAINIT*)getmem(4, 0x1e);
    }
    AT32(e, 0) = 1;
    AT32(d, 4) = (unsigned)e;
    AT32(e, 0x1a) = 1;
    AT16(e, 0xc) = (unsigned short)size;
    AT32(e, 8) = 6;
    AT32(e, 0xe) = (unsigned)rec;
    put_init(d);
    to_be_emitted_aux(s, 1);
    return s;
}
#undef put_init
#undef to_be_emitted_aux

/* 0x10c9faa0 PogoPreLower  regs: f edi */
void __fastcall PogoPreLower(FUNC* f)
{
    if (PogoFlag == 2) {
        BLOCK* b;
        if (FPogoAnyIntrinsics == 0)
            return;
        PogoSetDontExpandIntrin(f);
        FgBuildFlowGraphMinimal(f);
        if (PogoFlag != 0) {
            GrInitDFOWalk(&f->fg->g);
            for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
                AT32(b, 0x178) = -1;
            FgNumberBlocksDFO(f);
            PogoFgGenProbabilities(f);
        }
    }
    if (PogoFlag != 1)
        return;
    PogoLowerValueProbes(f);
}

/* 0x10c9fb10 PogoSetDontExpandIntrin  regs: f eax */
void __fastcall PogoSetDontExpandIntrin(FUNC* f)
{
    BLOCK* b;
    i64 thresh = *(i64*)((char*)f->fg->g.first + 400) / 100;
    b = (BLOCK*)f->fg->g.first;
    if (b == 0)
        return;
    do {
        if (*(i64*)((char*)b + 400) < thresh) {
            TUPLE* t = b->first->u.h.next;
            for (; t != b->end; t = t->u.h.next)
                if (t->u.h.kind == TK_INTRINSIC) {
                    TUPLE* p = (TUPLE*)AT32(t, 0x20);
                    if (p != 0)
                        AT8(p, 0x4a) |= 8;
                }
        }
        b = (BLOCK*)b->n.next;
    } while (b != 0);
}

/* 0x10c9fb80 PogoTupRemoveCallAndArgs  regs: call edi */
void __fastcall PogoTupRemoveCallAndArgs(TUPLE* call)
{
    TUPLE* a = ((TUPLE*)AT32(call, 0x28))->u.h.next;
    for (; a != 0; a = a->u.h.next) {
        if (((1 << a->u.h.kind) & 6) != 0) {
            TUPLE* d = (TUPLE*)AT32(AT32(a, 0x18), 0x14);
            d->u.ins.prev->u.h.next = d->u.h.next;
            d->u.h.next->u.ins.prev = d->u.ins.prev;
            TupFree(d);
        }
    }
    call->u.ins.prev->u.h.next = call->u.h.next;
    call->u.h.next->u.ins.prev = call->u.ins.prev;
    TupFree(call);
}

/* 0x10c9fbe0 PogoIgnoreCallTuple  regs: t eax */
int __fastcall PogoIgnoreCallTuple(TUPLE* t)
{
    TUPLE* fn = (TUPLE*)AT32(t, 0x28);
    if (AT8(fn, 8) != 2)
        return 0;
    if (AT32(AT32(fn, 0x18), 0) == 0)
        return 0;
    return strstr(*(char**)(AT32(AT32(fn, 0x18), 0) + 4), "PogoAutoSweep") != 0;
}

/* 0x10c9fc10 PogoEmitWarnings */
void __fastcall PogoEmitWarnings(void)
{
    if (PogoDisableCompletely != 0 && PogoDisableCompletelyAlreadyWarned == 0) {
        if (WillEmitWarning(0x3c1, 1) != 0) {
            const char* saved = Filename;
            Filename = PogoPGDName;
            warning(1, 0x3c1, PogoPGDName);
            PogoDisableCompletelyAlreadyWarned = 1;
            Filename = saved;
        }
    }
}
