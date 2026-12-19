// c2.dll main.obj (F:\SP\vctools\compiler\utc\src\P2\main.c): the driver. CallMain runs MainInit (switches, symbol
// tables), MainCont (read the global IL, dop2), MainEnd, MainFinal. dop2 walks the function list, calling the
// per-function pipeline dop2_* (read, initial opts, global opts, lower, register allocation, encode).
// Spec: docs/c2/il_pipeline.md. Status per function: main.md.
#define NOGDI           // wingdi.h CC_* macros clash with il.h enum CC
#include <windows.h>       // before c2.h: modules.h and types.h skip what windows.h declares (#ifndef _WINDOWS_)
#include "c2.h"
#include <stdlib.h>
#include <stdio.h>
#include <wchar.h>
#include <float.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4100 4101 4700 4033)
#define ICE_FILE C2_SRCDIR L"main.c"       // ICE(line): the original main.c's line numbers (0x540 in EmitFunction)
#define NOINL __pragma(inline_depth(0))
#define INL  __pragma(inline_depth())

// ---- lglobopt.obj

/* ---- file-scope helpers ---- */
// The driver wraps each phase in __try/__except(ExceptFilter) -> ExceptHandler. The 14.00 linker (LNK1000 in BuildImage)
// crashes on an /LTCG probe whose objects hold __try, so tools/ltcg.py checks the plain-call form; define C2_REAL_SEH
// for the real one (same code, frame registered with the SEH prolog).
#ifdef C2_REAL_SEH
#define MAIN_TRY       __try
#define MAIN_EXCEPT    __except (code = GetExceptionCode(), ep = GetExceptionInformation(), ExceptFilter(code, ep)) { ExceptHandler(code, ep); }
#else
#define MAIN_TRY
#define MAIN_EXCEPT
#endif
void __stdcall OKToHandleCtrlC(void);       // dll.c
#define CHK()  do { if (HandlingControlC) OKToHandleCtrlC(); LineOffset = 0; } while (0)   // poll Ctrl-C, reset the line state
#define LO0()  (LineOffset = 0)
#define ILM(k) ModGetILMap(&Module->il[k], Module->ltcgFile, Module->ltcgObj, (k))          // the IL stream of kind k
#define MODRAW(m, off, type) (*(type*)((char*)(m) + (off)))                                  // MODULE fields not named in il.h
#define EXC_FMT L"%s[0x%p:0x%p]"
static wchar_t ExceptFilterMsg[0x12c];      // 0x10d43758
static wchar_t ExceptHandlerMsg[0x12c];     // 0x10d43500

// 10c05620 GetDllName: the DLL name of a delay-load failure, widened into buf (0x103 wide characters)
void __fastcall GetDllName(struct _EXCEPTION_POINTERS* ep, unsigned short* buf)
{
    const char* dll = *(const char**)(*(char**)((char*)ep->ExceptionRecord + 0x14) + 0xc);   // DelayLoadInfo.szDll

    buf[0x103] = 0;
    MultiByteToWideChar(0, 0, dll, -1, buf, 0x103);
}

// 10c05650 ExceptFilter: turn a structured exception into a c2 fatal error; 1 = run the handler, 0 = keep looking
int __fastcall ExceptFilter(unsigned long code, struct _EXCEPTION_POINTERS* ep)
{
    wchar_t dll[0x103 + 1];

    if (DontTrapExceptions) {
        if (!Gpfscreen && code != 0x80000003 && code != 0xe06d5032) {
            if (code == 0xc0000005) {
                Nerrors++;
                swprintf_c(ExceptFilterMsg, 0x12c, EXC_FMT, C2_SRCDIR L"main.c",
                           ep->ExceptionRecord->ExceptionAddress, (void*)ep->ExceptionRecord->ExceptionInformation[1]);
                fatalnoexit(1, ExceptFilterMsg, 0xb6);
            } else if (code == 0xc00000fd)
                fatalnoexit(0x3f);
            else if (code == 0xc06d007e) {
                GetDllName(ep, dll);
                fatal(0x15e, dll);
            } else if (code == 0xc06d007f) {
                GetDllName(ep, dll);
                fatal(0x15f, dll);
            } else
                ICE(0xd8);
        }
        if (DontTrapExceptions)
            return 0;
    }
    if (Gpfscreen || code == 0xe06d5032 || code == 0x80000003)
        return 0;
    return 1;
}

// 10c057a0 ExceptHandler: the same fatal errors, reached when the filter said to unwind
__declspec(noinline) void __fastcall ExceptHandler(unsigned long code, struct _EXCEPTION_POINTERS* ep)
{
    struct C2D520_q { unsigned long a, b, c, d, e, f, g, h; };
    struct C2D520 { struct C2D520_q q0, q1, q2, q3, q4, q5, q6, q7, q8, q9, qa, qb, qc, qd, qe, qf; unsigned long t, u; } dll;

    if (code == 0xc0000005) {
        swprintf_c(ExceptHandlerMsg, 0x12c, EXC_FMT, C2_SRCDIR L"main.c",
                   ep->ExceptionRecord->ExceptionAddress, (void*)ep->ExceptionRecord->ExceptionInformation[1]);
        Nerrors++;
        fatal(1, ExceptHandlerMsg, 0xf3);
    }
    if (code == 0xc00000fd)
        fatal(0x3f);
    if (code == 0xc06d007e) {
        GetDllName(ep, (unsigned short*)&dll);
        fatal(0x15e, (wchar_t*)&dll);
    }
    if (code == 0xc06d007f) {
        GetDllName(ep, (unsigned short*)&dll);
        fatal(0x15f, (wchar_t*)&dll);
    }
    ICE(0x115);
}

// 10c05870 CallMain: the c2 entry point reached from DllMain's caller; returns the error count
NOINL
int __cdecl CallMain(int argc, unsigned short** argv)
{
    // c2's MainInit takes its arguments on the stack (stdcall @8), not in fastcall registers (header is wrong).
    MainInit(argc, argv);
    LurUnrollWhileLoopCnt = 0;
    LurUnrollWhileLoopMaxCnt = 10000;
    if (!P2IsCOM) {
        if (!CilToObjPass)
            MainCont();
        MainEnd();
        MainFinal();
    }
    return Nerrors;
}
INL

// 10c058c0 MainInit: switches (MSC_CMD_FLAGS first), floating-point control word, the module template, predefs
void __fastcall MainInit(int argc, unsigned short** argv)
{
    unsigned long code;
    struct _EXCEPTION_POINTERS* ep;

    MAIN_TRY {
        ExecutionState = 1;
        Argc = argc;
        Argv = argv;
        if (!P2IsCOM) {
            wchar_t* env = 0;
            _wdupenv_s(&env, 0, L"MSC_CMD_FLAGS");
            unconcat(env);
            free(env);
        }
        MscProcessSwitches();
        _controlfp_s(0, 0x8001f, 0x8001f);
        if (!CilToObjPass) {
            if (!Ltcg) {
                Module = (MODULE*)&MainMod;
                ModListHead = (MODULE*)&MainMod;
                ((MODULE*)&MainMod)->flags444 |= 2;              // the main module
            }
            memset(Symtab0, 0, 0x1000);
            MscFltInit();
            Callees = 0x1d0;
            Callers = 0xe;
            Seg_align = 0x10;
            FASMHasFlow = 0;
            FASMEBXMod = 0;
            FASMEBPMod = 0;
            LiInit();
            build_predef();
        } else {
            Module = (MODULE*)&MainMod;
            ModListHead = (MODULE*)&MainMod;
            LtcgCilToObj(argc, argv);
            Module = 0;
            ModListHead = 0;
        }
    } MAIN_EXCEPT
}

// 10c05a90 MainContReal: read the global IL, then run dop2 over every function
void __fastcall MainContReal(void)
{
    MODULE* m;

    if ((!Module || !(Module->flags444 & 4)) && !P2IsCOM) {
        ilmap_open(L"gl", Basename, ILM(IL_GL));
        PIlPtr = ILM(IL_GL);
        read_gloil_header();
    }
    if (CilToObjPass)
        return;
    CilToObjPass = 0;
    for (m = ModListHead; m; m = m->next) {
        Modulename = m->name;
        if (m->listingName)
            _wremove(m->listingName);
    }
    if (PogoMasterFlag || FPogoOverride) {
        if (HandlingControlC)
            OKToHandleCtrlC();
        LineOffset = 0;
        PogoModuleInit(ModListHead, ModListHead->objName);
        LineOffset = 0;
    }
    WvmInit();
    m = ModListHead;
    if (!P2IsCOM) {
        read_globsym();
        m = ModListHead;
        Module = ModListHead;
        if (!Ltcg) {
            for (; m = ModListHead, Module; Module = Module->next) {
                Modulename = Module->name;
                IlOpen("in", ILM(IL_IN));
            }
        }
    }
    while ((Module = m) != 0) {
        Modulename = Module->name;
        if (Module->pch)
            ModCheckPchTimestamp(0);
        m = Module->next;
    }
    read_initil();
    dop2();
}

// 10c05c40 MainCont
__declspec(noinline) void __fastcall MainCont(void)
{
    unsigned long code;
    struct _EXCEPTION_POINTERS* ep;

    MAIN_TRY {
        MainContReal();
    } MAIN_EXCEPT
}

// 10c05cd0 MainEnd: finish the object file, unmap metadata modules
void __fastcall MainEnd(void)
{
    unsigned long code;
    struct _EXCEPTION_POINTERS* ep;

    MAIN_TRY {
        if (!CilToObjPass && (PogoMasterFlag || FPogoOverride))
            PogoModuleDone(0);
        ExecutionState = 4;
        obj_end();
        LiModuleEnd();
        for (Module = ModListHead; Module; Module = Module->next) {
            Modulename = Module->name;
            if (Module->flags444 & 4) {
                IMetaExeReadFinish(&MODRAW(Module, 0x2dc, void*));
                UnmapViewOfFile(Module->metaView);
            }
        }
    } MAIN_EXCEPT
}

// 10c05dd0 MainFinal
__declspec(noinline) void __fastcall MainFinal(void)
{
    unsigned long code;
    struct _EXCEPTION_POINTERS* ep;

    MAIN_TRY {
        if (!HandlingControlC && P2IsCOM)
            CoffEnd();
    } MAIN_EXCEPT
    ExitCleanup(0);
}

// 10c05e70 read_globsym: read each module's global symbols (getsym(0)); a non-LTCG module's gl stream is dropped after
void __fastcall read_globsym(void)
{
    if (Ltcg) {
        for (Module = ModListHead; Module; Module = Module->next) {
            Modulename = Module->name;
            LastWarnEntry = 0;
            PIlPtr = ILM(IL_GL);
            getsym(0);
        }
    } else {
        ILMAP* gl;
        MODULE* m;

        LastWarnEntry = 0;
        if ((Module->flags454 & MODFLAG2_GIL) && !(Module->flags444 & 4))
            CoffOpenMetaData();
        PIlPtr = ILM(IL_GL);
        getsym(0);
        gl = ILM(IL_GL);
        if (gl->aux)
            UnmapViewOfFile(gl->base);
        m = Module;
        gl->cur = 0;
        gl->base = 0;
        gl->aux = 0;
        if (!(m->flags444 & 3)) {           // neither IL-from-PDB nor the main module: unlink it from the list
            if (m == ModListHead) {
                ModListHead = m->next;
                m->next = 0;
                return;
            } else {
                MODULE* prev = ModListHead;
                while (prev->next != m)
                    prev = prev->next;
                prev->next = m->next;
                m->next = 0;
            }
        }
    }
}

// the LTCG progress sink (a COM object; method 4 takes the done and total counts)
#define PROGRESS_NOTIFY()                                                                                      \
    do {                                                                                                       \
        void* (__stdcall** vt)() ;                                                                             \
        if (!PdbProgress)                                                                                      \
            (*(int (__stdcall**)(void*, const GUID*, void**))(*(void***)ComHost))(ComHost, &IID_ProgressSink, &PdbProgress); \
        (*(int (__stdcall**)(void*, i64, i64))(*(char***)PdbProgress + 4))(PdbProgress, LtcgProgressDone, LtcgProgressTotal); \
    } while (0)

// 10c05fb0 dop2: open the per-function IL streams, build the call graph, run WPA (LTCG), then compile every function
void __fastcall dop2(void)
{
    int metaLoaded = 0;
    MODULE* m;
    SYMLIST* wpaUnused = 0;
    SYMLIST* l;
    SSR_FUNC** pp;
    SSR_FUNC* e;
    FUNC* f;


    if (!Ltcg) {
        for (m = ModListHead; (Module = m) != 0; m = Module->next) {
            Modulename = Module->name;
            if (!(Module->flags444 & 4)) {
                IlOpen("ex", ILM(IL_EX));
                IlOpen("sy", ILM(IL_SY));
            }
        }
    }
    if (!LabelHashMap)
        LabelHashMap = getmem(4, 0xfffc);
    if (HandlingControlC)
        OKToHandleCtrlC();
    LineOffset = 0;
    Module = ModListHead;
    if (ModListHead) {
        do {
            Modulename = Module->name;
            if ((Module->flags454 & MODFLAG2_GIL) && !(Module->flags444 & 4)) {
                if (!metaLoaded) {
                    IMetaLoadALink();
                    IMetaGetImportedMetaData();
                    metaLoaded = 1;
                }
                ooBuildInheritanceGraph(Module);
            }
            Module = Module->next;
        } while (Module);
        if (metaLoaded) {
            IMetaCloseImportedScopes();
            (*(void (__stdcall**)(void*))(*(char***)ALink + 2))(ALink);     // ->Release()
            ALink = 0;
            FreeLibrary(ImportedMetaDll);
            (*(void (__stdcall**)(void*))(*(char***)MetaDispenser + 2))(MetaDispenser);
            MetaDispenser = 0;
            freememInl(0x1b);
        }
    }
    LineOffset = 0;
    if (Ltcg)
        for (l = UnitSymList; l; l = l->next)
            SsrFree((SSR*)l->sym);
    if (!CGnodes)
        SsrOrderInitializer();
    else {
        if (HandlingControlC)
            OKToHandleCtrlC();
        LineOffset = 0;
        CgBuildCallGraph();
        LineOffset = 0;
    }
    if (HandlingControlC)
        OKToHandleCtrlC();
    LineOffset = 0;
    EncInit();
    LineOffset = 0;
    InlInit(LtcgInlClassify());
    if (Ltcg && !Fcvtcil) {
        struct CGNODE* n;
        if (HandlingControlC)
            OKToHandleCtrlC();
        LineOffset = 0;
        if (Eentry_list) {
            WpaBottomUp(&wpaUnused);
            WpaTopDown((ENTRYLIST*)wpaUnused);
        }
        LineOffset = 0;
        for (n = CGnodes; n; n = n->next) {
            int i;
            for (i = 0; i < 8; i++)
                n->wpa[i] = 0;
            n->wpa70 = 0;
        }
    }
    if (PogoMasterFlag) {
        if (PogoMasterFlag == 2)
            PogoCgInitOrderList();
        if (PogoMasterFlag == 1)
            PogoCgEstimateRunTimeConstraints();
    }
    if (Ltcg) {
        PROGRESS_NOTIFY();
        if (PogoMasterFlag == 1 && !FAnyGloboptEnabled)
            warning(1, 0x3c4);
    }
    totalNumberOfMnFunc = 0;
    totalNumberOfFunc = 0;
    for (;;) {
        pp = &Eentry_list;
        e = Eentry_list;
        for (;;) {
            Entry = e;
            if (!e) {
                MscStoreMnUnmRatio();
                RtcInitEmitted = 0;
                return;
            }
            if ((e->flags50 & 0x20) && !(e->flags50 & 2))
                break;
            pp = &e->entryNext;
            e = *pp;
        }
        e->flags50 |= 2;
        *pp = e->entryNext;
        f = ReadFunction((SSR*)e);
        if (!f) {
            int i;
            Alloc_local = 0;
            Alloc_params = 8;
            CanonLocal = 0;
            EH_CondVar = 0;
            CanonLocalManual = 0;
            MDCanonLocalPad = 0;
            NeedAFrame = 0;
            for (i = 0; i < 8; i++)
                Dop2ResetBlock[i] = 0;
            FASMHasFlow = 0;
            FASMEBXMod = 0;
            FASMEBPMod = 0;
        } else {
            if (!(f->flags & FUNCF_DELETED)) {
                int direct = dop2_Codegen(f);
                f->flags ^= (direct << 25 ^ f->flags) & FUNCF_DIRECTCG;
            }
            EmitFunction(f);
            if (HandlingControlC)
                OKToHandleCtrlC();
            LineOffset = 0;
            WpaRestoreRestrictness();
            endproc();
            if (Ltcg)
                PROGRESS_NOTIFY();
        }
    }
}

// 10c06480 ReadFunction: read one function (dop2_GetInitialTuples), set it up and run the pre-lowering global opts
FUNC* __fastcall ReadFunction(SSR* s)
{
    FUNC* f;
    int deleted;
    SSR_FUNC* e = Entry;

    Module = e->module;
    Modulename = Module->name;
    if (Ltcg)
        LtcgProgressDone += e->ltcgProgress;
    startproc();
    if (PogoMasterFlag)
        PogoFunctionInit(e);
    f = dop2_GetInitialTuples();
    if (!f) {
        if (!Function || !(Function->flags2 & 0x200000))
            EmitClearEmitList();
        WpaRestoreRestrictness();
        endproc();
        return 0;
    }
    dop2_InitialOptsAndSetup(f);
    deleted = Globopt_flag ? dop2_PreLowerGlobalOpts(f) : 0;
    f->flags ^= (deleted << 24 ^ *(volatile int*)&f->flags) & FUNCF_DELETED;
    if (f->regionTree)
        RgnRemoveOpleave(f, 0);
    return f;
}

// 10c06540 EmitFunction: lowering done; register allocation, frame, flow opts, scheduling, encoding
void __fastcall EmitFunction(FUNC* f)
{
    if (f->flags & (FUNCF_DELETED | FUNCF_DIRECTCG))
        return;
    if (f->flags2 & FUNCF2_XMMALIGN) {
        if (HandlingControlC)
            OKToHandleCtrlC();
        MdmFixupXMMAlignment(f);
        LineOffset = 0;
    }
    if (!Globopt_flag || FWvmSafe) {
        if (FWvmManagedNative && !Wvm_flag) {
            CHK();
            if (f->flags & FUNCF_ASM) {
                if (MscCheckAsm(f))
                    ICE(0x540);
            }
            FgBuildFlowGraph(f);
            LO0();
        }
    } else {
        dop2_PostLowerPreRegAllocGlobalOpts(f);
        dop2_GlobalRegAlloc(f);
    }
    dop2_CodegenUpdate(f);
    dop2_PostCodegenFlowOpts(f);
    dop2_CodegenFinish(f);
    if (Globopt_flag && !FWvmSafe) {
        MdmClearStackLevels(f);
        dop2_FinalFlowOpts(f);
    }
    if (f->flags & FUNCF_MMXWARN) {
        CHK();
        MdmWrnMMXFloatMixing(f);
        LO0();
    }
    dop2_PreEncode(f);
    dop2_EncodeAndRelated(f);
    if (PogoMasterFlag)
        PogoFunctionDone(f);
}

// 10c06670 dop2_GetInitialTuples: read the function body (native IL, managed IL or an outlined copy) and canonicalize
FUNC* __fastcall dop2_GetInitialTuples(void)
{
    FUNC* f;

    WvmInitFuncFlags((SSR*)Entry);
    MSILLowered = 0;
    CHK();
    if (!Entry->outlined || !((int*)Entry->outlined)[1]) {
        if (!(Module->flags444 & 4))
            f = RdrReadProc((SSR*)Entry);
        else {
            MSILLowered = 1;
            f = MSILReadProc((MODULE*)Module, (SSR*)Entry);
        }
    } else
        f = OtlRetrieveOutlinedProc((SSR*)Entry);
    if ((Module->flags454 & MODFLAG2_GIL) && !WvmCheckFunc(f))
        return 0;
    Symtab = f->symtab;
    LO0();
    if (f->flags & FUNCF_NOOPT) {
        BottomOpt = 0;
        Globopt_flag = 0;
    }
    Function = f;
    if (!NoCodeGenPass) {
        MscUpdateMnUnmRatio(f);
        if (!(f->flags2 & FUNCF2_OMPDONE)) {
            if (f->flags2 & FUNCF2_OMP) {
                int failed;
                CHK();
                failed = OmpTransform(f);
                LO0();
                if (failed) {
                    LO0();
                    return 0;
                }
            }
        } else
            f->flags2 &= ~FUNCF2_OMPDONE;
    }
    EH_CondVar = 0;
    if (PogoFlag)
        DontRemoveCalls = 1;
    CHK();
    MscRVO(f);
    LO0();
    if (f->flags & (FUNCF_EH20 | FUNCF_EH21)) {
        CHK();
        EH_CondVar = 0;
        init_ehinfo();
        preprocess_EH(f, 0);    // eh.obj: both args on the stack
        CxxEH_canons(f, 0);     // eh.obj: both args on the stack
        postprocess_CxxEH(f, 0);
    }
    LO0();
    if (f->entry->flags & 0x1000) {
        CHK();
        canon_SEH(f);
    }
    LO0();
    if (PogoFlag)
        DontRemoveCalls = 0;
    if (Globopt_flag && !FWvmSafe && (f->flags & FUNCF_ASM) && MscCheckAsm(f)) {
        if (!MscIsAsmOnly(f))
            warning(4, 0x2e4);
        BottomOpt = 0;
        Globopt_flag = 0;
    }
    LO0();
    return f;
}

// 10c06890 dop2_InitialOptsAndSetup: PGO decoration, inlining, EH/SEH region setup, warnings, flow graph, interference
void __fastcall dop2_InitialOptsAndSetup(FUNC* f)
{
    u32 fl;
    CGNODE* cg;

    if (PogoMasterFlag) {
        CHK();
        PogoDecorateFG(f);
        LO0();
    }
    if (BottomOpt) {
        SSR_FUNC* e = f->entry;
        cg = e->cg;
        if (cg && (e == cg->entry || (PogoMasterFlag == 1 && *(SSR_FUNC**)((char*)e + 0xac) == cg->entry)) &&
            (cg->flags >> 10 & 1)) {
            CHK();
            PtInlGetRemainder(f);
            LO0();
        }
    }
    if (f->entry->flags & 0x400000) {
        CHK();
        MscGlobalCtorPrePass(f);
        LO0();
    }
    CHK();
    Inline(f);
    fl = f->flags;
    fl = ((fl * 2 ^ fl) & FUNCF_EHB19) ^ fl;
    LO0();
    f->flags = fl;
    if (Wvm_flag && !FWvmSafe && !(Module->flags444 & 4))
        WvmInsertMPtrInit(f, 0);
    CurFunc = f;
    if (Module->flags44c & MODFLAG_GS) {
        CHK();
        MscGSShadowPtrParams(f);
        LO0();
    }
    if (!(f->entry->flags & 0x1000)) {
        if (!Wvm_flag && (f->flags & (FUNCF_CXXEH | FUNCF_EH20)))
            RgnCreateRegionTree(f);
    } else {
        postprocess_SEH(f);
        if (!Wvm_flag && Globopt_flag && !FWvmSafe)
            RgnCreateRegionTree(f);
    }
    fl = f->flags;
    if (!(fl & FUNCF_CXXEH) && !(fl & (FUNCF_EH20 | 0x400000))) {
        if (f->entry->flags & 0x1000) {
            CHK();
            ComputeAddressTaken(f, ((BLOCK*)f->fg->g.first)->first);
            SehAddOptConstraints(f);
        } else
            goto afterEh;
    } else {
        if ((fl & FUNCF_EHS) && ((fl & FUNCF_CXXEH) || (f->flags & FUNCF_EH20))) {
            CHK();
            if ((f->flags & FUNCF_CXXEH) && EhSyncWalk(f, 0))
                EhSyncWalk(f, 1);
            LO0();
        }
        if (f->flags & (FUNCF_CXXEH | FUNCF_EH20 | 0x400000)) {
            CHK();
            EhStateNumbering(f);
        }
    }
    LO0();
afterEh:
    if (!MSILLowered) {
        CHK();
        WrnEmitWarnings(f);
        LO0();
        MscFixGotoLinenumber(f);
        if (RTC_Uninit) {
            CHK();
            RtcUninitMakeChecks(f);
            LO0();
        }
        if (RTC_StackVerify || RTC_GZFlag) {
            CHK();
            RtcInsertAllocaChecks(f);
            LO0();
        }
        if (((f->entry->flags & 0x1000) || (f->flags & (FUNCF_CXXEH | FUNCF_EH20))) && f->regions) {
            CHK();
            RgnCleanupInitialEh(f);
            LO0();
        }
        if (Globopt_flag) {
            CHK();
            FgSimpleFoldCmps(f);
            if (PogoFlag == 2)
                FPogoScaleBreaksBlock = 1;
            FgBuildFlowGraph(f);
            LO0();
            CHK();
            ItfBuildInterference(f);
            LO0();
        }
        CHK();
        MscRemoveDeadArguments(f);
        LO0();
        if (Globopt_flag) {
            if (PogoFlag != 1) {
                CHK();
                FgEliminateTailRecursions(f);
            }
            LO0();
            CHK();
            FgDFOReorderLoopRecog(f, 0);
            MscRemoveAcyclicScopeEntryKills(f);
            LO0();
            MdmFlagUnsafeForStackPackParams(f);
            CHK();
            OptFuncExpr(1, f);     // c2: pass 1 in eax, f pushed; header argument order is reversed
            LO0();
            SymGarbageCollection(f);
            LO0();
        }
    }
}

// 10c06cc0 dop2_PreLowerGlobalOpts: the global optimizer and its neighbours; returns 1 when the function was folded away
int __fastcall dop2_PreLowerGlobalOpts(FUNC* f)
{
    if (!Wvm_flag) {
        CHK();
        MscAvoidStoreForwardStalls(f);
        LO0();
    }
    CHK();
    GlobalOptimize(f);
    LO0();
    SymGarbageCollection(f);
    LO0();
    CHK();
    OptFuncExpr(2, f);     // c2: pass 2 in eax, f pushed; header argument order is reversed
    LO0();
    if (PogoFlag == 2)
        PogoOptimizeValueProbes(f);
    if (!(f->flags2 & FUNCF2_CTOR) || (Module->flags454 & MODFLAG2_CLRPURE))
        MscUpdateSeenDynInitializers(f);
    else {
        int folded;
        CHK();
        folded = MscGlobalCtorOpt(f);
        LO0();
        if (folded) {
            CHK();
            ItfFuncInterf2(f);
            LO0();
            EncAllocInitSymbols(f, 0);
            EncEmitSymbols(0);
            EmitResetEmitLists();
            LiFuncTable = Wvm_flag ? LiMdWvmFuncTable : LiMdNativeFuncTable;
            return 1;
        }
    }
    CHK();
    ItfFuncInterf2(f);
    LO0();
    if (!Wvm_flag) {
        CHK();
        Half(f);
        LO0();
        if (!Wvm_flag) {
            if (HandlingControlC)
                OKToHandleCtrlC();
            GrgIdentifyCandidates(f);
        }
    }
    LO0();
    CHK();
    Opeq(f);
    LO0();
    if (!Wvm_flag) {
        CHK();
        SizeOpt(f);
        LO0();
        if (!Wvm_flag) {
            CHK();
            Mul2Shift(f);
        }
    }
    LO0();
    if (DoCapProbes || DoFastCapProbes) {
        CHK();
        CapInsertProbes(f);
    }
    LO0();
    CHK();
    MscConvertVolatileOps(f);
    VolatileOpsConverted = 1;
    LO0();
    if (!Wvm_flag) {
        CHK();
        AddrModes(f);
    }
    LO0();
    CHK();
    while (FgDoEarlyLateFlowOptsOnce(f))
        ;
    LO0();
    if (PogoFlag != 1) {
        CHK();
        MscBuildQuestion(f);
    }
    LO0();
    return 0;
}

// 10c06fa0 dop2_Codegen: the lowering stage; returns 1 when the function was generated directly (WvmCodegen)
int __fastcall dop2_Codegen(FUNC* f)
{
    CGNODE* cg;

    if ((!Globopt_flag || FWvmSafe) && (DoCapProbes || DoFastCapProbes)) {
        CHK();
        CapInsertProbes(f);
        LO0();
    }
    MscConvertVolatileOps(f);
    VolatileOpsConverted = 1;
    if ((!Globopt_flag || FWvmSafe) && !Wvm_flag) {
        CHK();
        AddrModes(f);
        LO0();
    }
    if (f->entry->flags & 0x1000) {
        EhgStartupSehCodegen(f);
        LO0();
    }
    if (Globopt_flag) {
        CHK();
        cg = f->entry->cg;
        if (!BottomOpt || !cg ||
            (f->entry != cg->entry && (PogoMasterFlag != 1 || *(SSR_FUNC**)((char*)f->entry + 0xac) != cg->entry)) ||
            !(cg->flags >> 10 & 1))
            InlCollectInfo(f);
        LO0();
    }
    if (Wvm_flag) {
        if (Globopt_flag) {
            CHK();
            WvmUndoCSEs(f);
            LO0();
        }
        CHK();
        GCPropogateGCRefs(f);
        WvmCodegen(f);
        return 1;
    }
    if (Globopt_flag && !FWvmSafe) {
        CHK();
        FgReturnValueMerge(f);
        LO0();
    }
    CHK();
    MscNeedToCleanupParameterAppearances = 0;
    MscTrackParameterAndFunctionUsage(f);
    if (MscNeedToCleanupParameterAppearances)
        MscCleanupParameterAppearances(f);
    LO0();
    if ((Module->arch == 3 || Module->arch == 2) && !Wvm_flag) {
        CHK();
        SseFloatToXmm(f);
    }
    LO0();
    if (Globopt_flag) {
        if (!FWvmSafe) {
            cg = f->entry->cg;
            if (!(BottomOpt && cg &&
                  (f->entry == cg->entry || (PogoMasterFlag == 1 && *(SSR_FUNC**)((char*)f->entry + 0xac) == cg->entry)) &&
                  (cg->flags >> 10 & 1))) {
                CHK();
                MscSetDeadParamMap(f);
            }
        }
        LO0();
        if (Globopt_flag && !FWvmSafe) {
            CHK();
            MscGSRecordVulnerableParameters(f);
        }
    }
    LO0();
    CHK();
    FgInsertPragmas(f);
    if (PogoFlag)
        PogoPreLower(f);
    Lower(f);
    if (GlobMemSym)
        MscVolatileCleanup(f);
    LO0();
    CHK();
    MscProcessParams(f, 1);
    LO0();
    return 0;
}

// 10c072b0 dop2_PostLowerPreRegAllocGlobalOpts
void __fastcall dop2_PostLowerPreRegAllocGlobalOpts(FUNC* f)
{
    CHK();
    Peeps(f);
    LO0();
    CHK();
    FgBuildFlowGraph(f);
    LO0();
    CHK();
    FgThreadDFOAndFreeDeadCode(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgFindDominatorsGraph(f->fg);
    LgBuildLoopGraph(f, 0);
    FgRemoveDuplicateArcs(f);
    MscRemoveAcyclicScopeEntryKills(f);
    LO0();
}

// 10c07350 dop2_GlobalRegAlloc
void __fastcall dop2_GlobalRegAlloc(FUNC* f)
{
    if (Speed && (!FWvmManagedNative || Wvm_flag) && PogoFlag != 1) {
        CHK();
        FgEarlyTailDup(f);
        LO0();
    }
    CHK();
    Globregs(f);
    LO0();
    CHK();
    MdmDetermineDoubleAlignAndFpo(f);
    MdmFixEbxIntrinsics(f);
    LO0();
    CHK();
    Color(f);
    LO0();
}

// 10c07400 dop2_CodegenUpdate: register assignment, frame layout, entry/exit code
void __fastcall dop2_CodegenUpdate(FUNC* f)
{
    CHK();
    preRegAssignEBPUsed = CalleeUsedEbp;
    if (MdmMustUseEbpForLocalReg(f))
        CalleeUsedEbp = 1;
    RegSimpleAssignBody(f);
    if (MdmMustUseEbpForLocalReg(f))
        CalleeUsedEbp = preRegAssignEBPUsed;
    LO0();
    if (Globopt_flag && !FWvmSafe && Speed) {
        CHK();
        Sizeext(f);
        LO0();
    }
    if (Globopt_flag && !FWvmSafe && PogoFlag == 2) {
        CHK();
        PogoSbRemoveDummyDests(f);
        PogoSbDefPush(f);
        LO0();
    }
    if (Globopt_flag && !FWvmSafe) {
        CHK();
        MdmFlexParams(f);
        LO0();
    }
    if (HandlingControlC)
        OKToHandleCtrlC();
    StkSetStackAlignment(f);
    MdmInitFrameInfo(f);
    if (HandlingControlC)
        OKToHandleCtrlC();
    LO0();
    MdmSaveAndRestoreCallees(f);
    LO0();
    CHK();
    StkStackAlloc(f);
    LO0();
    CHK();
    f->entry->frameSize = f->frameExtra + (3u - Alloc_local & 0xfffffffc);
    CHK();
    MdmInsertEntryExit(f);
    LO0();
    CHK();
    if ((f->entry->flags & 0x1000) && !Wvm_flag) {
        emit_scopetable();
        to_be_emitted_aux((SSR*)Scope_table, 1);
    }
    LO0();
    if (Module->flags44c & MODFLAG_MAPX87) {
        CHK();
        X87MapGFxToSTx(f);
        LO0();
    }
}

// 10c07630 dop2_PostCodegenFlowOpts
void __fastcall dop2_PostCodegenFlowOpts(FUNC* f)
{
    KeepLoopLabels = 0;
    CHK();
    if (Globopt_flag && !FWvmSafe) {
        FgSimpleBranchPredict(f);
        FgFreeExistingGraph(f);   // fg.obj: stdcall @4, argument on the stack
    }
    if (!(f->flags & FUNCF_NOOPT))
        FgDoLateFlowOpts(f, 0);
    LO0();
}

// 10c07690 dop2_CodegenFinish
void __fastcall dop2_CodegenFinish(FUNC* f)
{
    CHK();
    if (PogoFlag == 2 && FPogoAnyLateIntrinsics)
        FgBuildFlowGraph(f);
    LoFinalLower(f);
    LO0();
    if (Globopt_flag && !FWvmSafe) {
        CHK();
        FgRemoveAllDeadCodeAfterBranchOrReturn(f);
        FgBuildFlowGraph(f);
        LateGlobalOptimize(f, 0, 0, 0);
        FgFreeExistingGraph(f);
    }
    LO0();
    SdsuIsValid = 0;
    if (PogoFlag == 2 && FPogoAnyLateIntrinsics) {
        CHK();
        FgBuildFlowGraphMinimal(f);
        FgFreeExistingGraph(f);
    }
    LO0();
    if (f->entry->flags & 0x1000)
        SehFixFinallyFlow(f);
    CHK();
    LoFinishFinalLower(f);
    LO0();
}

// 10c07780 dop2_FinalFlowOpts
void __fastcall dop2_FinalFlowOpts(FUNC* f)
{
    CHK();
    if (!FWvmManagedNative || Wvm_flag)
        FgDoLateFlowOpts(f, 2);
    LO0();
    if (PogoFlag == 2) {
        CHK();
        PogoOptCodeMotion(f);
    }
    LO0();
    CHK();
    if (!FWvmManagedNative || Wvm_flag)
        FgCodeMotion(f);
    LO0();
    CHK();
    FgCoalesceLabels(f);
    LO0();
    FgRemoveAllDeadCodeAfterBranchOrReturn(f);
    LO0();
}

// 10c07850 dop2_PreEncode: PGO probe lowering, cleanup, scheduling, SSE peepholes
void __fastcall dop2_PreEncode(FUNC* f)
{
    if (PogoMasterFlag) {
        CHK();
        PogoLowerProbes(f);
        LO0();
    }
    if (Globopt_flag && !FWvmSafe) {
        CHK();
        MscClean(f);
        LO0();
        if (PogoFlag == 2) {
            CHK();
            PogoSbCopyElim(f);
            LO0();
        }
    }
    if (f->flags & FUNCF_EH20)
        EhRemoveExceptNodes(f);
    if (Globopt_flag && !FWvmSafe) {
        if (!(f->entry->flags & 0x1000) && (!(f->flags & FUNCF_EH20) || (f->flags & FUNCF_EHS))) {
            CHK();
            Schedule(f, 0);
            LO0();
        }
        CHK();
        MdmSuperHack(f);
        LO0();
        if ((Module->arch == 3 || Module->arch == 2) && (f->flags & FUNCF_SSEPEEP)) {
            CHK();
            SsePeep(f);
            LO0();
        }
    }
}

// 10c079a0 dop2_EncodeAndRelated
void __fastcall dop2_EncodeAndRelated(FUNC* f)
{
    if (PogoFlag == 2)
        PogoRecordDynInstr(f);
    CHK();
    FgLowerSwitches(f);
    LO0();
    if (Module->flags44c & MODFLAG_PROBES) {
        CHK();
        MdmInsertProfileCode(f);
    }
    LO0();
    if (BottomOpt)
        MscRecordInterProcRegInfo(f);
    if ((Globopt_flag && !FWvmSafe) || (f->entry->flags & 0x400))
        MdmEnsureNotEndInCall(f);
    CHK();
    EncEmitFunc(f);
    LO0();
}

// 10c07a60 startproc: reset per-function state
void __fastcall startproc(void)
{
    SSR_FUNC* e = Entry;

    { int* p = RegUsed; int i; for (i = 0; i < 0x81; i++) p[i] = 0; }   // c2: inlined rep stosd
    if (!e->outlined || !((int*)e->outlined)[1]) {
        SymInit();
        LabelCounter = 1;
        e = Entry;
    }
    memset(TupSizeFreeList, 0, 0x104);
    *((u8*)e + 0x8e) &= 0xfe;
    FFgEHFlowIsSpecial = 0;
    SdsuIsValid = 1;
    Fltused = 0;
    Function = 0;
    InterfIsBuilt = 0;
    PostStackPack = 0;
    tuFDlab = 0;
    sbvVars = 0;
    RtcUninitSyms = 0;
    RtcUninitCount = 0;
    RtcUninitMaxKey = 0;
    RtcFuncFrameDesc = 0;
    RtcAllocaListHead = 0;
    RtcInitSeg();
    ReturnAddr = 0;
    GlobMemSym = 0;
    VolatileOpsConverted = 0;
    fEBPisParam = 0;
    ExecutionState = 2;
    InlSetConsts();
}

// 10c07b40 endproc: free the per-function pools
void __fastcall endproc(void)
{
    ItfFinalCleanup();
    init_ehinfo();
    remove_processed_initializers(Module, 1);
    SymTerm();
    Symtab = 0;
    Function = 0;
    freememInl(3);
    freememInl(1);
    freememInl(8);
    freememInl(7);
    freememInl(10);
    if (!OutlinedCount) {
        freememInl(0);
        if (!OutlinedCount)
            MBAlloMap = 0;
    }
    if (!FromInlining && !OutlinedCount) {
        g_10d0eeec = 0;               // 0x10d0eeec.. state kept across inlinees
        g_10d0eef8 = 0;
        g_10d0eef0 = 0;
    }
    g_10d0eee8 = 0;
    g_10d0eefc = 0;
    Module = 0;
    Modulename = 0;
    Function = 0;
    g_10d0eef4 = 1;
}

// 10c07d30 ExitCleanup: close streams and files, free all pools (runs once)
void __cdecl ExitCleanup(int final)
{
    MODULE* m;

    if (ExitCleanupDone)
        return;
    ExitCleanupDone = 1;
    if (!Ltcg) {
        void (__fastcall *closeIl)(ILMAP*) = IlClose;
        void (__cdecl *pdbclose)(void*) = (void (__cdecl*)(void*))PDBClose;
        for (m = ModListHead; (Module = m) != 0; m = Module->next) {
            Modulename = Module->name;
            if (Module->flags444 & 1)
                pdbclose(*(void**)MODRAW(Module, 0x2c8, void*));
            closeIl(ILM(IL_EX));
            closeIl(ILM(IL_SY));
            closeIl(ILM(IL_IN));
        }
        if (ObjDirty || Nerrors) {
            if (Obj)
                fclose((FILE*)Obj);
            if (Obj_name)
                _wremove((wchar_t*)Obj_name);
        }
    }
    m = ModListHead;
    if (final && !CilToObjPass) {
        if (!PogoMasterFlag) {
            if (!FPogoOverride)
                goto skipPogo;
        } else if (PogoMasterFlag == 2)
            PogoDbCloseFunction();
        if (PogoLogFile)
            fclose((FILE*)PogoLogFile);
        PogoCloseDatabase();
        m = ModListHead;
    }
skipPogo:
    for (; m; m = m->next) {
        Modulename = m->name;
        if (MODRAW(m, 0x2b4, char*))
            remove(MODRAW(m, 0x2b4, char*));
    }
    fflush(0);
    if (Ltcg)
        LtcgUnmapAllFiles();
    ModReleasePchs();
    realfreeallpools();
    if (Ltcg && CoffTmpFileStream) {
        int s = CoffTmpFileStream;
        CoffTmpFileStream = 0;
        fclose((FILE*)s);
        if (CoffTmpFile) {
            int n = CoffTmpFile;
            CoffTmpFile = 0;
            _wunlink((wchar_t*)n);
        }
    }
}

// 10c07f30 ExitP2: a fatal error leaves through here: unwind as an exception (so the SEH frames run), or exit
void __fastcall ExitP2(int unwind)
{
    struct { int pad; ULONG_PTR arg; } s;   // c2 places args[0] in the frame's upper slot

    if (unwind) {
        s.arg = 1;
        ExitCleanup(1);
        RaiseException(0xe06d5032, 0xc0000025, 1, &s.arg);
        return;
    }
    Nerrors++;
    exit(Nerrors);
}

// 10c07f80 IlOpen: open an IL stream: a PDB stream (GetMoreIL) or the "<Basename><suffix>" file (ilmap_open)
void __fastcall IlOpen(char* suffix, ILMAP* map)
{
    unsigned size;
    unsigned short wsuffix[4];

    if (Module->flags444 & 1) {
        char* p = GetMoreIL(MODRAW(Module, 0x2c8, tagILPDB*), suffix, &size);
        map->cur = (u8*)p;
        map->base = (u8*)p;
        map->aux = size;
        return;
    }
    MultiByteToWideChar(0, 0, suffix, -1, wsuffix, 4);
    ilmap_open(wsuffix, Basename, map);
}

// 10c08010 IlClose: release an IL stream (free the PDB copy, or unmap the file view)
void __fastcall IlClose(ILMAP* m)
{
    if (m->base) {
        if (Module->flags444 & 1) {
            free(m->base);
        } else {
            if (m->aux)
                UnmapViewOfFile(m->base);
            m->base = 0;
            m->cur = 0;
            m->aux = 0;
        }
        m->base = 0;
        m->cur = 0;
    }
}
