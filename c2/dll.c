// c2.dll dll.obj (F:\SP\vctools\compiler\utc\src\P2\dll.cpp [path inferred]): the DLL's entry points and its
// start-up/abort plumbing. DoStartupInits re-initialises the back end's data/bss from a saved copy on every
// invocation (the DLL can be run many times in one process) and runs the static initialiser table;
// InvokeCompilerPass(W) run one compilation through CallMain; AbortCompilerPass/OKToHandleCtrlC implement Ctrl-C;
// DllInitLtcg/DllGetObjHandler start the LTCG COM object. First draft; status in dll.md.
#include "c2.h"
void* __cdecl _exception_info(void);
#define GetExceptionInformation _exception_info
#include <stdio.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"dll.cpp"

#define EXC_C2_EXIT 0xe06d5032      // c2's "leave the pass" exception code; info[0] = the exit code

// operator new[](n * size): -1 on overflow
__forceinline static unsigned ArrSize(unsigned n, unsigned size)
{
    unsigned __int64 t = (unsigned __int64)n * size;
    return (t >> 32) != 0 ? (unsigned)-1 : (unsigned)t;
}

// malloc(n), with malloc(0) turned into a NULL result (the original's inlined check on the size product)
__forceinline static void* newBlock(unsigned n)
{
    if (n == 0)
        return 0;
    return malloc(n);
}

// 10cc2460
int __stdcall DllMain(void* hinst, unsigned reason, void* reserved)
{
    P2Handle = hinst;
    if (reason == 1)                                // DLL_PROCESS_ATTACH
        DisableThreadLibraryCalls(hinst);
    return 1;
}

// 10cc2480: restore the back end's globals to their initial state and run the static initialisers. Returns
// non-zero if an initialiser raised an exception the filter took.
int __fastcall DoStartupInits(void)
{
    void (__cdecl **p)(void);
    unsigned n;
    int failed = 0;
    int saved;

    if (BackendDataSaved != 0) {                    // first run: save a copy of the initialised data
        n = (unsigned)(BackendDataEnd - BackendDataStart);
        BackendDataCopy = p2malloc(n);
        memcpy(BackendDataCopy, BackendDataStart, n);
    } else {                                        // later runs: put the saved data back, clear the bss
        n = (unsigned)(BackendDataEnd - BackendDataStart);
        memcpy(BackendDataStart, BackendDataCopy, n);
        memset(BackendBssStart, 0, (unsigned)(BackendBssEnd - BackendBssStart));
    }
    BackendDataSaved = 0;
    for (p = InitFuncStart; p < InitFuncEnd; p++) {
        if (*p == 0)
            continue;
        __try {
            (*p)();
        } __except (failed = 1, saved = (DontTrapExceptions == 0), saved) {
            failed = 1;
        }
    }
    return failed;
}

// 10cc25a0: run one compilation with a narrow command line; returns the pass's exit code
extern void* __cdecl c2_op_new(unsigned n);
extern void __cdecl c2_op_delete(void* p);
int __stdcall InvokeCompilerPass(int argc, char** argv, void* unused)
{
    int rc;
    int i;
    unsigned cp;
    unsigned short** wargv;
    EXPTRS* ep;
    unsigned code;

    rc = DoStartupInits();
    if (rc != 0)
        return rc;
    __try {
        wargv = (unsigned short**)c2_op_new(ArrSize(argc + 1, 4));
        cp = GetACP();
        for (i = 0; i < argc; i++) {
            unsigned n = (unsigned)strlen(argv[i]) * 2 + 2;     // worst case wide length plus the terminator
            wargv[i] = (unsigned short*)c2_op_new(ArrSize(n, 2));
            wargv[i][n - 1] = 0;
            MultiByteToWideChar(cp, 0, argv[i], -1, wargv[i], n - 1);
        }
        wargv[argc] = 0;
        rc = CallMain(argc, wargv);
        for (i = 0; i < argc; i++)
            c2_op_delete(wargv[i]);
        c2_op_delete(wargv);
    } __except (ep = (EXPTRS*)GetExceptionInformation(), code = ep->rec->code,
                 code == EXC_C2_EXIT) {
        EXREC* r = ep->rec;
        if (r->nparams != 1)
            ICE(0x17d);
        rc = r->info[0];
    }
    return rc;
}

// 10cc2720: the same with a wide command line; *pUIHandle carries the message DLL handle in and out
extern void __fastcall hidden_callers(void);
void __stdcall InvokeCompilerPassW(int argc, unsigned short** argv, void* unused, void** pUIHandle)
{
    int hidden = 0;         // always 0: the branch goes away, its calls still count (hidden.c)
    int rc;
    EXPTRS* ep;
    const unsigned char* code;

    if (hidden != 0)
        hidden_callers();
    rc = DoStartupInits();
    UIHandle = *pUIHandle;
    if (rc != 0)
        return;
    __try {
        rc = CallMain(argc, argv);
    } __except (ep = (EXPTRS*)GetExceptionInformation(), code = (const unsigned char*)&ep->rec->code,
                *code == EXC_C2_EXIT) {
        EXREC* r = ep->rec;
        if (r->nparams != 1)
            ICE(0x1a3);
        rc = r->info[0];
    }
    if (*pUIHandle == 0)
        *pUIHandle = UIHandle;
}

// 10cc2800 regs: s edi: the message to stderr
void __stdcall WriteMessage(const char* s)
{
    fwrite(s, strlen(s), 1, stderr);
}

// 10cc2830: Ctrl-C arrived and the pass is at a safe point: clean up and unwind with the exit exception
void __stdcall OKToHandleCtrlC(void)
{
    unsigned code;
    if (ExecutionState != 4) {
        if (ExecutionState == 3)
            return;
        ExecutionState = 3;
        ExitCleanup(0x80);
        ExecutionState = 4;
    }
    if (hSemaphore != 0)
        ReleaseSemaphore(hSemaphore, 1, 0);
    Sleep(0);
    code = 0x80;
    ExitCleanup(0x80);
    RaiseException(EXC_C2_EXIT, 0xc0000025, 1, &code);
}

// 10cc28b0
void __fastcall CheckForAbort(void)
{
    if (HandlingControlC != 0)
        OKToHandleCtrlC();
}

// 10cc28d0: called from the controlling thread: ask the pass to stop, waiting up to 4 s, then 2 s at a time
// (up to 30 times, printing a message each time) before killing the process
void __stdcall AbortCompilerPass(int unused)
{
    int i;

    if (hSemaphore != 0)
        return;
    hSemaphore = CreateSemaphoreW(0, 0, 1, 0);
    if (hSemaphore == 0)
        return;
    HandlingControlC = 1;
    if (ExecutionState != 4) {
        if (WaitForSingleObject(hSemaphore, 4000) == 0x102) {
            WriteMessage("Waiting for compiler to abort...");    // [I text] 0x10d01504
            i = 0;
            for (; ExecutionState != 4 && WaitForSingleObject(hSemaphore, 2000) == 0x102 && i < 30; i++) {
                WriteMessage(".");                              // [I text] 0x10d01528
            }
            fwrite(" Abort complete.\n", 17, 1, stderr);
            if (i >= 30)
                ExitProcess(0x8000);
        }
    }
    CloseHandle(hSemaphore);
    hSemaphore = 0;
}

// 10cc29b0: set up the back end for use as the LTCG COM object
void __fastcall DllInitLtcg(void)
{
    // SYSTEM_INFO (0x24 bytes) as scalar fields: a struct, not an array, so /GS adds no cookie
    struct { unsigned a, b, c, d, e, f, g, h, i; } si;

    DoStartupInits();
    if (AllocationGranularity == 0) {
        GetSystemInfo(&si);
        AllocationGranularity = *(int*)((unsigned char*)&si + 0x1c);
    }
    Ltcg = 1;
    P2IsCOM = 1;
    MainInit(0, 0);  // original: push 0;push 0;call, no caller cleanup
    LurUnrollWhileLoopCnt = 0;
    LurUnrollWhileLoopMaxCnt = 10000;
    if (P2IsCOM == 0) {
        if (CilToObjPass == 0)
            MainCont();
        MainEnd();
        MainFinal();
    }
    Obj_name = L"__ltcg.obj";
}

// 10cc2a30: COM entry: hand out the LTCG object (CC2 with its four interfaces) for the c2 class ids
long __stdcall DllGetObjHandler(const void* clsid, const void* riid, void** out)
{
    CC2* obj;
    int zero = 0;
    int rc;

    if (memcmp(CLSID_C2A, clsid, 16) != 0 && memcmp(CLSID_C2B, clsid, 16) != 0)
        return 0x80040111;                      // CLASS_E_CLASSNOTAVAILABLE
    obj = (CC2*)newBlock(0x20);
    if (obj == 0) {
        DllObject = 0;
        return 0x8007000e;                      // E_OUTOFMEMORY
    }
    obj->module = zero;
    obj->refs = zero;
    obj->coff = 0;
    obj->objfile2 = 0;
    obj->vt[0] = XObjFile2_vftable;
    obj->vt[1] = XObjHandler2_vftable;
    obj->vt[2] = XEnumPublics_vftable;
    obj->vt[3] = XCOFFObj_vftable;
    DllObject = obj;
    rc = CC2_ExternalQueryInterface(obj, riid, out);
    if (!rc)
        return 0x80004002;                      // E_NOINTERFACE
    DllInitLtcg();
    return 0;
}
