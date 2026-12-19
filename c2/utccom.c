// c2.dll utccom.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\utccom.obj): the COM front end of c2 under LTCG.
// 226 functions, 28,487 bytes: CC2 (IObjHandler2/IObjFile2/ICOFFObj the linker talks to), CCOFF/CCOFFSym/CCOFFAuxSym
// (COFF symbol table views), CObjectContrib, CPublicSym, CEnumExternalFilenames, CLinkData, CLinkError, and the
// free-lists ("recycled objects") they allocate from. Functions in original address order; status in utccom.md.
//
// Every COM method is __stdcall with `this` as the first stack argument. `this` is the address of the interface
// sub-object (a pointer to its vtable pointer); the object starts at `this - <offset of that interface>`.
// The C++ names of the 15.00 build give the class and interface; each function's comment names it.
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4100 4127 4702)
#define ICE_FILE C2_SRCDIR L"utccom.c"

// ---- types [new header: utccom.h; the object layouts are private to this module] -----------------------------

#define S_OK_           0
#define E_NOTIMPL_      ((HR)0x80004001)
#define E_NOINTERFACE_  ((HR)0x80004002)
#define E_ABORT_        ((HR)0x80004004)
#define E_FAIL_         ((HR)0x80004005)
#define E_OUTOFMEMORY_  ((HR)0x8007000e)
#define EXC_CPP_ABORT   0xe06d5032u                     // c2's own "abort the pass" exception (CheckForAbort)

// ---- recycled COM objects: five slots per class, 0x10d44e08 + 0x18 * k (FreeAllRecycledObjects clears 0xd8 bytes) ----

#define RECYC_NEW(k, size)  (ComRecycle[k].n > 0 ? ComRecycle[k].slot[--ComRecycle[k].n] : malloc(size))
#define RECYC_FREE(k, p, size) \
    do { if (ComRecycle[k].n < 5) { memset((p), 0, (size)); ComRecycle[k].slot[ComRecycle[k].n++] = (p); } else free(p); } while (0)

// ---- vtables and GUIDs (data in utccom.obj's neighbours) [c2.h] ----

                                // 0x10cd8460 0x10cd8488 0x10cd84b8 0x10cd84c8 0x10cd84e8 0x10cd84f8 0x10cd8508 0x10cd8520 0x10cd8538

// ---- callees in other modules [c2.h "other modules"]; argument registers read from the original ----

#define VCALL(T, obj, slot)  ((T)(*(void***)(obj))[(slot) / 4])        // method at byte offset `slot` of the vtable of interface pointer `obj`

// field overlays for records il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))

// ---- the SEH wrapper every COM entry point has: __try { body; CheckForAbort(); } __except (ComExceptFilter) ... ----

// The call reaches main.c's ExceptHandler (@8) as a function that link-time code generation does not know: one argument, in
// ecx, and it may return (the filter's `mov eax, 1; ret` stays, while MainInit's own call is followed by int3). [I] an
// alternate name (@4) resolved by the linker after code generation.
void __fastcall ExceptHandler_S1(void*);
#define COM_TRY    volatile unsigned long xc_; void* xi_; __try {
#define COM_EXCEPT } __except (ComExceptFilter(xc_ = _exception_code(), (struct _EXCEPTION_POINTERS*)(xi_ = _exception_info()))) { \
        if (xc_ != EXC_CPP_ABORT) { \
            __try { IsVirtualLineNumber = 0; __assume(0); } __except (ExceptHandler_S1(xi_), 1) { } \
        } \
        return E_ABORT_; }
// The handler: the abort exception becomes E_ABORT; anything else is an internal compiler error that ExceptHandler
// reports (its nested try never returns normally, the original's body there is unreachable) [I]

// ---- QueryInterface body shared by the nine ExternalQueryInterface functions: table lookup, then IUnknown
__forceinline static int ExtQI(char* base, const IFENTRY* tbl, long* refs, int unkOff, const COMGUID* riid, void** ppv)
{
    const IFENTRY* e;
    for (e = tbl; e->iid; e++)
        if (!memcmp(riid, e->iid, 16)) { *ppv = base + e->off; InterlockedIncrement(refs); return 1; }
    if (memcmp(riid, &IID_IUnknown_, 16)) { *ppv = 0; return 0; }
    *ppv = base + unkOff;
    InterlockedIncrement(refs);
    return 1;
}
// an interface pointer's owner
#define OBJ(T, self, off)   ((T*)((char*)(self) - (off)))

// ---- forward declarations of the non-method helpers ----

// a CLinkData made inline (operator new + constructor + QI) as most methods do; mode 1 = RO, 2 = RW
__forceinline static CLinkData* LinkDataNew(int mode, const COMGUID* iid, void** ppv)
{
    CLinkData* p = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (!p) return 0;
    p->vt[0] = vt_CLinkData_XLinkDataRO;
    p->vt[1] = vt_CLinkData_XLinkDataRW;
    p->refs = 0;
    p->data = 0; p->size = 0; p->owned = 0; p->mode = 0;
    p->mode = mode;
    CLinkData_ExternalQueryInterface(p, iid, ppv);
    return p;
}

/* ================================================================================================================ */
// c2 keeps every COM entry point and helper out of line (the Release thunks call the recycling destructors)
#pragma inline_depth(0)

// @ 0x10cc2be0 CObjectContrib_new  (CObjectContrib::operator new: pops the free list, else malloc(0xc))
void* __fastcall CObjectContrib_new(unsigned size)
{
    return RECYC_NEW(RC_CONTRIB, 0xc);
}

// @ 0x10cc2c10 CCOFFSym_new  (CCOFFSym::operator new)
void* __fastcall CCOFFSym_new(unsigned size)
{
    return RECYC_NEW(RC_COFFSYM, 0x1c);
}

// @ 0x10cc2c40 CLinkData_new  (CLinkData::operator new)
void* __fastcall CLinkData_new(unsigned size)
{
    return RECYC_NEW(RC_LINKDATA, 0x1c);
}

// @ 0x10cc2c70 ComExceptFilter  regs: code eax. The abort exception is always handled; a debugger or -d switch
// (DontTrapExceptions / Gpfscreen) and breakpoints / access violations are passed on, everything else is handled.
int __fastcall ComExceptFilter(unsigned long code, struct _EXCEPTION_POINTERS* info)
{
    if (code != EXC_CPP_ABORT &&
        (DontTrapExceptions || Gpfscreen || code == 0x80000003 || code == 0xc0000005))
        return 0;
    return 1;
}

// @ 0x10cc2ca0 UtcCOMWriteCilObjHeader  regs: f esi. Writes the 0x20/0x2c-byte header of a CIL object file in front
// of the data already in `f` (the data length is found with fseek/ftell and the file is rewound).
void __fastcall UtcCOMWriteCilObjHeader(FILE* f, unsigned long a, unsigned long b, unsigned long c, unsigned long d)
{
    struct {
        unsigned short sig1, sig2, nsect, machine;      // 0, 0xffff, 1 or 2, 0x14c
        unsigned long a;                                // 0x08
        unsigned long guid[4];                          // 0x0c  0x0cb3fe38 0x4dabd9a5 0xb6d69bac 0xc2532622
        unsigned long dataLen;                          // 0x1c
        unsigned long x;                                // 0x20 (only written with two sections)
        unsigned long y;                                // 0x24
        unsigned long total;                            // 0x28
    } h;
    size_t n;

    h.sig1 = 0;
    h.sig2 = 0xffff;
    h.machine = 0x14c;
    h.nsect = (b != 0) + 1;
    n = h.nsect == 1 ? 0x20 : 0x2c;
    h.y = c;
    h.total = n + d;
    h.guid[0] = 0x0cb3fe38; h.guid[1] = 0x4dabd9a5; h.guid[2] = 0xb6d69bac; h.guid[3] = 0xc2532622;
    h.a = a;
    h.x = b;
    if (fseek(f, 0, SEEK_END) != 0) fatal(0x25, L"");
    h.dataLen = ftell(f) - n;
    if (fseek(f, 0, SEEK_SET) != 0) fatal(0x25, L"");
    fwrite(&h, 1, n, f);
}

// @ 0x10cc2da0 UtcCOMReportError  Builds a CLinkError and hands it to the host's error sink (queried on first use).
void __fastcall UtcCOMReportError(int type, unsigned long long tk1, unsigned long long tk2, unsigned short* sz, unsigned long dw)
{
    void* iface;
    CLinkError* e = (CLinkError*)RECYC_NEW(RC_LINKERROR, 0x30);

    if (!e) return;
    e->vt = vt_CLinkError_XLinkError2;
    e->refs = 0;
    e->valid = 0;
    e->sz = 0;
    CLinkError_ExternalQueryInterface(e, &IID_ILinkError2, &iface);
    CLinkError_Set(e, type, tk1, sz);
    if (!ComErrSink)
        VCALL(long (__stdcall*)(void*, const COMGUID*, void**), ComHost, 0)(ComHost, &IID_ILinkErrorSink, (void**)&ComErrSink);
    VCALL(long (__stdcall*)(void*, void*), ComErrSink, 0xc)(ComErrSink, iface);
}

// @ 0x10cc2e50 TkHashAdd  Pushes (token, value) on bucket tk/4 % 41 of the token hash.
void __fastcall TkHashAdd(unsigned long long tk, void* val)
{
    unsigned b = (unsigned)((tk >> 2) % 0x29);
    TKHASHNODE* n = (TKHASHNODE*)getmem(4, 0x10);

    n->next = TkHash[b];
    TkHash[b] = n;
    n->tk = tk;
    n->val = val;
}

// @ 0x10cc2eb0 CC2_dtor  (CC2::~CC2) Unmaps the LTCG files, finishes the compilation, drops the COFF view, frees the
// saved command line and every recycled object.
void __fastcall CC2_dtor(CC2* c)
{
    LtcgUnmapAllFiles();
    MainFinal();
    if (c->coff)
        CCOFF_sdd(c->coff, 1);
    if (NoResetArgv) {
        unsigned short** p = NoResetArgv - 1;
        int n = NoResetArgc;
        while (n != 0) {
            void* arg = p[n];
            n--;
            free(arg);
        }
        NoResetArgc = --n;
        free(NoResetArgv);
    }
    FreeAllRecycledObjects();
}

// @ 0x10cc2f20 CCOFF_sdd  (CCOFF::`scalar deleting destructor') regs: c esi. Recycles the 0x18 bytes (up to 5 kept).
void* __fastcall CCOFF_sdd(void* c, unsigned flags)
{
    RECYC_FREE(RC_COFF, c, 0x18);
    return c;
}

// @ 0x10cc2f60 CC2_ExternalQueryInterface  regs: riid ebx
int __fastcall CC2_ExternalQueryInterface(CC2* c, const COMGUID* riid, void** ppv)
{
    return ExtQI((char*)c, ifaces_CC2, &c->refs, 0x18, riid, ppv);
}

// @ 0x10cc3100 CC2_XObjFile2_Release  (CC2::XObjFile2::Release) object = this - 0x10
void __cdecl msvcrt_operator_delete(void* p);    // MSVCRT.lib ??3@YAXPAX@Z (import thunk 0x10cd6cf8)
unsigned long __stdcall CC2_XObjFile2_Release(void* self)
{
    CC2* c = OBJ(CC2, self, 0x10);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CC2_dtor(c);
        msvcrt_operator_delete(c);              // operator delete
    }
    return 0;
}

// @ 0x10cc3140 CC2_XObjFile2_QueryInterface  (CC2::XObjFile2::QueryInterface)
HR __stdcall CC2_XObjFile2_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CC2_ExternalQueryInterface((void*)((char*)self - 0x10), riid, ppv);
}
// @ 0x10cc3160 CC2_XObjFile2_CContrib  (CC2::XObjFile2::CContrib) number of section contributions
HR __stdcall CC2_XObjFile2_CContrib(void* self, unsigned long* out)
{
    *out = AT32(SectTree, 0x2c);
    return S_OK_;
}

// @ 0x10cc3160 CC2_XCOFFObj_CContrib  (CC2::XCOFFObj::CContrib; folded with the one above)
HR __stdcall CC2_XCOFFObj_CContrib(void* self, unsigned long* out)
{
    *out = AT32(SectTree, 0x2c);
    return S_OK_;
}

// @ 0x10cc3180 CC2_XObjFile2_EnumPublics  (CC2::XObjFile2::EnumPublics) QI for IEnumPublics, then Reset it
HR __stdcall CC2_XObjFile2_EnumPublics(void* self, void** ppEnum, unsigned long long unused)
{
    HR hr = VCALL(HR (__stdcall*)(void*, const COMGUID*, void**), self, 0)(self, &IID_IEnumPublics, ppEnum);
    VCALL(long (__stdcall*)(void*), *ppEnum, 0x14)(*ppEnum);
    return hr;
}

// @ 0x10cc31b0 CC2_XObjFile2_Machine  (CC2::XObjFile2::Machine) IMAGE_FILE_MACHINE_I386
HR __stdcall CC2_XObjFile2_Machine(void* self, unsigned short* out)
{
    *out = 0x14c;
    return S_OK_;
}

// @ 0x10cc31c0 CC2_XObjFile2_PbDirectives  (CC2::XObjFile2::PbDirectives)
HR __stdcall CC2_XObjFile2_PbDirectives(void* self, void** ppData)
{
    CLinkData* d;
    COM_TRY
    d = LinkDataNew(1, &IID_ILinkDataRO, ppData);
    if (!d) return E_OUTOFMEMORY_;
    LtcgGetDirectives(OBJ(CC2, self, 0x10)->module, d);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc3310 CC2_XObjFile2_EnumExternalFilenames  (CC2::XObjFile2::EnumExternalFilenames)
HR __stdcall CC2_XObjFile2_EnumExternalFilenames(void* self, void** ppEnum)
{
    CEnumExternalFilenames* e = (CEnumExternalFilenames*)RECYC_NEW(RC_EXTFILES, 0x1c);
    if (e) {
        e->vt[0] = vt_CEnumExternalFilenames_XEnum;
        e->vt[1] = vt_CEnumExternalFilenames_XEnum2;
        e->f04 = 0; e->buf = 0; e->pos = 0; e->len = 0;
        e->refs = 0;
        if (!CEnumExternalFilenames_ExternalQueryInterface(e, &IID_IEnumExternalFilenames, ppEnum))
            return E_NOINTERFACE_;
        LtcgGetExternalFilenames(e);
        return S_OK_;
    }
    return E_OUTOFMEMORY_;
}

// @ 0x10cc33a0 CC2_XObjHandler2_Release  (CC2::XObjHandler2::Release) object = this - 0x14
void __cdecl msvcrt_operator_delete(void* p);    // MSVCRT.lib ??3@YAXPAX@Z (import thunk 0x10cd6cf8)
unsigned long __stdcall CC2_XObjHandler2_Release(void* self)
{
    CC2* c = OBJ(CC2, self, 0x14);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CC2_dtor(c);
        msvcrt_operator_delete(c);              // operator delete
    }
    return 0;
}

// @ 0x10cc33e0 CC2_XObjHandler2_QueryInterface
HR __stdcall CC2_XObjHandler2_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CC2_ExternalQueryInterface((void*)((char*)self - 0x14), riid, ppv);
}
// @ 0x10cc3400 CC2_XObjHandler2_CodeGen  (CC2::XObjHandler2::CodeGen) Runs the back end on the IL the linker hands
// over (argv, the IL blob as ILinkDataRO) and returns the order list as ILinkDataRO.
HR __stdcall CC2_XObjHandler2_CodeGen(void* self, int argc, unsigned short** argv, void* in, void** out)
{
    CLinkData* d;
    void** p;
    unsigned char* data;
    unsigned size;
    volatile unsigned long xc_;
    void* xi_;
    FDoingCodeGen = 1;
    Module = 0;
    LtcgCleanupPreviousModule();
    LtcgFlag194b0 = 1;
    Argc = argc + 1;
    Argv = (char*)argv - 4;
    MscProcessSwitches();
    if (VCALL(long (__stdcall*)(void*, unsigned char**, unsigned*), in, 0xc)(in, &data, &size) < 0)
        return E_FAIL_;
    size >>= 3;
    LtcgMarkExtRefSyms(data, size);
    __try {
    MainCont();
    ModReleasePchs();
    d = (CLinkData*)CLinkData_new(sizeof(CLinkData));
    if (d) {
        CLinkData_ctor(d);
        CLinkData_QI(d, out);
        LtcgGetOrderList(d);
        MainEnd();
        LtcgUnmapAllFiles();
        for (p = LtcgPending; p; ) {                // free the list of pending items
            void** next = (void**)*p;
            free(p);
            p = next;
        }
        LtcgPending = 0;
        CheckForAbort();
        OBJ(CC2, self, 0x14)->module = 0;
        return Nerrors != 0 ? E_FAIL_ : S_OK_;
    }
    return E_OUTOFMEMORY_;
    } __except (ComExceptFilter(xc_ = _exception_code(), (struct _EXCEPTION_POINTERS*)(xi_ = _exception_info()))) {
        if (xc_ != EXC_CPP_ABORT) {
            __try { IsVirtualLineNumber = 0; __assume(0); } __except (ExceptHandler_S1(xi_), 1) { }
        }
        return E_ABORT_;
    }
}

// @ 0x10cc35d0 CC2_XObjHandler2_Init  (CC2::XObjHandler2::Init) Makes the CCOFF view, remembers the host and the
// command line (copied unless this is the first use), and processes the switches.
HR __stdcall CC2_XObjHandler2_Init(void* self, void* host, int ltcg, int argc, unsigned short** argv)
{
    CCOFF* co;
    int i;
    COM_TRY
    co = (CCOFF*)RECYC_NEW(RC_COFF, 0x18);
    if (co) {
        co->vt[0] = vt_CCOFF_XEnumContrib;
        co->vt[1] = vt_CCOFF_XEnumCOFFSymRO;
        co->vt[2] = vt_CCOFF_XEnumCOFFSymRW;
        co->vt[3] = vt_CCOFF_XCOFFSymTabRO;
        co->vt[4] = vt_CCOFF_XCOFFSymTabRW;
        co->refs = 1;
    }
    OBJ(CC2, self, 0x14)->coff = co;
    if (!co) return E_OUTOFMEMORY_;
    ComHost = host;
    ComHostLtcg = ltcg != 0;
    xc_ = 0;
    Argc = argc + 1;
    Argv = (char*)argv - 4;
    NoResetArgc = argc;
    if (argc) {
        NoResetArgv = (unsigned short**)malloc(argc * 4);
        for (i = 0; i < argc; i++)
            NoResetArgv[i] = p2wcsdup(argv[i]);
    }
    MscProcessSwitches();
    ModSaveLtcgModule();
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc37a0 CC2_XObjHandler2_IObjFileForFile  (CC2::XObjHandler2::IObjFileForFile) Opens an IL object (kind 0) or
// an MSIL exe (kind 2) and returns the IObjFile2; the object is created on first use and cached in CC2.module-8.
HR __stdcall CC2_XObjHandler2_IObjFileForFile(void* self, unsigned short* name, unsigned short fl, unsigned long a,
                                              unsigned long b, unsigned long long tk, int kind, void** ppFile)
{
    CC2* c = OBJ(CC2, self, 0x14);
    unsigned mod;
    volatile unsigned long xc_; void* xi_;
    if (ComHostLtcg) {
        LtcgUnmapAllFiles();
        realfreeallpools();
        DllInitLtcg();
        Argc = NoResetArgc + 1;
        Argv = (char*)NoResetArgv - 4;
        MscProcessSwitches();
        if (!LtcgModule) {                          // mod.c
            LtcgModule = getmem(0, 0x458);
            ModSetModuleFlags(LtcgModule);
        } else
            ICE(0xec);
    }
    if (!c->objfile2) {
        HR hr = VCALL(HR (__stdcall*)(void*, const COMGUID*, void**), (char*)c + 0x14, 0)((char*)c + 0x14, &IID_IObjFile2, ppFile);
        if (hr < 0) return hr;
        c->objfile2 = *ppFile;
    } else
        *ppFile = c->objfile2;
    __try {
    if (tk != 0) {
        if (kind == 0)
            mod = LtcgProcessIlObj(name, b, a, tk);
        else if (kind == 2)
            mod = LtcgProcessMSIlExe(name, 0, 0, tk, 0);
        else
            return E_NOTIMPL_;
        CheckForAbort();
        TkHashAdd(tk, (void*)mod);
        c->module = mod;
    }
    return S_OK_;
    } __except (ComExceptFilter(xc_ = _exception_code(), (struct _EXCEPTION_POINTERS*)(xi_ = _exception_info()))) {
        if (xc_ != EXC_CPP_ABORT) {
            __try { IsVirtualLineNumber = 0; __assume(0); } __except (ExceptHandler_S1(xi_), 1) { }
        }
        return E_ABORT_;
    }
}

// @ 0x10cc3980 CC2_XObjHandler2_OnCtrlC  (CC2::XObjHandler2::OnCtrlC)
HR __stdcall CC2_XObjHandler2_OnCtrlC(void* self)
{
    AbortCompilerPass(0);
    return S_OK_;
}

// @ 0x10cc3990 CC2_XEnumPublics_Release  (CC2::XEnumPublics::Release) object = this - 0x18
void __cdecl msvcrt_operator_delete(void* p);    // MSVCRT.lib ??3@YAXPAX@Z (import thunk 0x10cd6cf8)
unsigned long __stdcall CC2_XEnumPublics_Release(void* self)
{
    CC2* c = OBJ(CC2, self, 0x18);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CC2_dtor(c);
        msvcrt_operator_delete(c);              // operator delete
    }
    return 0;
}

// @ 0x10cc39d0 CC2_XEnumPublics_QueryInterface
HR __stdcall CC2_XEnumPublics_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CC2_ExternalQueryInterface((void*)((char*)self - 0x18), riid, ppv);
}
// @ 0x10cc39f0 CC2_XEnumPublics_Next  (CC2::XEnumPublics::Next) Wraps the next `celt` LTCG symbols as CPublicSym.
HR __stdcall CC2_XEnumPublics_Next(void* self, unsigned long celt, void** rgelt, unsigned long* fetched)
{
    COM_TRY
    *fetched = 0;
    rgelt[0] = 0;
    while (*fetched < celt) {
        CPublicSym* s;
        void* iface;
        void* sym = (void*)LtcgGetNextSym(0);
        if (!sym) break;
        s = (CPublicSym*)RECYC_NEW(RC_PUBSYM, 0xc);
        if (s == 0) return E_OUTOFMEMORY_;
        s->vt = vt_CPublicSym_XPublicSym;
        s->sym = 0;
        s->refs = 0;
        s->sym = sym;
        CPublicSym_ExternalQueryInterface(s, &IID_IPublicSym, &iface);
        rgelt[*fetched] = iface;
        ++*fetched;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc3b70 CC2_XEnumPublics_Reset  (CC2::XEnumPublics::Reset) restarts the LTCG symbol walk
HR __stdcall CC2_XEnumPublics_Reset(void* self)
{
    COM_TRY
    LtcgGetNextSym(OBJ(CC2, self, 0x18)->module);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc3c50 CC2_XCOFFObj_Release  (CC2::XCOFFObj::Release) object = this - 0x1c
void __cdecl msvcrt_operator_delete(void* p);    // MSVCRT.lib ??3@YAXPAX@Z (import thunk 0x10cd6cf8)
unsigned long __stdcall CC2_XCOFFObj_Release(void* self)
{
    CC2* c = OBJ(CC2, self, 0x1c);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CC2_dtor(c);
        msvcrt_operator_delete(c);              // operator delete
    }
    return 0;
}

// @ 0x10cc3c90 CC2_XCOFFObj_QueryInterface
HR __stdcall CC2_XCOFFObj_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CC2_ExternalQueryInterface((void*)((char*)self - 0x1c), riid, ppv);
}
// @ 0x10cc3cb0 CC2_XCOFFObj_BeginOptCaching  (the two are one function after folding)
HR __stdcall CC2_XCOFFObj_BeginOptCaching(void* self) { return E_NOTIMPL_; }
// @ 0x10cc3cb0 CC2_XCOFFObj_EndOptCaching
HR __stdcall CC2_XCOFFObj_EndOptCaching(void* self) { return E_NOTIMPL_; }

// @ 0x10cc3cc0 CC2_XCOFFObj_EnumContrib  (CC2::XCOFFObj::EnumContrib) QI for IEnumContrib, then Reset it
HR __stdcall CC2_XCOFFObj_EnumContrib(void* self, void** ppEnum)
{
    HR hr;
    COM_TRY
    hr = CCOFF_ExternalQueryInterface(OBJ(CC2, self, 0x1c)->coff, &IID_IEnumContrib, ppEnum);
    VCALL(long (__stdcall*)(void*), *ppEnum, 0x14)(*ppEnum);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc3db0 CC2_XCOFFObj_GetContribForISec  (CC2::XCOFFObj::GetContribForISec)
HR __stdcall CC2_XCOFFObj_GetContribForISec(void* self, unsigned long isec, void** ppContrib)
{
    void* contrib;
    CObjectContrib* o;
    void* iface;
    COM_TRY
    contrib = *(void**)BtreeFindHelp(isec, SectTree);
    if (!contrib) return E_FAIL_;
    o = (CObjectContrib*)CObjectContrib_new(0xc);
    if (!o) return E_OUTOFMEMORY_;
    o->vt = vt_CObjectContrib_XObjectContrib;
    o->refs = 0;
    o->contrib = contrib;
    CObjectContrib_ExternalQueryInterface(o, &IID_IObjectContrib, &iface);
    *ppContrib = iface;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc3f10 CC2_XCOFFObj_GetSymbolTableRO  (CC2::XCOFFObj::GetSymbolTableRO)
HR __stdcall CC2_XCOFFObj_GetSymbolTableRO(void* self, void** ppTab)
{
    COM_TRY
    CCOFF_ExternalQueryInterface(OBJ(CC2, self, 0x1c)->coff, &IID_ICOFFSymTabRO, ppTab);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc4000 CC2_XCOFFObj_GetSymbolTableRW  (CC2::XCOFFObj::GetSymbolTableRW)
HR __stdcall CC2_XCOFFObj_GetSymbolTableRW(void* self, void** ppTab)
{
    CCOFF_ExternalQueryInterface(OBJ(CC2, self, 0x1c)->coff, &IID_ICOFFSymTabRW, ppTab);
    return S_OK_;
}

// @ 0x10cc4020 CC2_XCOFFObj_ObjtkFromSzSymbol  (CC2::XCOFFObj::ObjtkFromSzSymbol) looks the name up among the
// level-2 global definitions; -1 = not found, 0 = defined but without an owner.
HR __stdcall CC2_XCOFFObj_ObjtkFromSzSymbol(void* self, void* szData, unsigned long long* out)
{
    unsigned char* name;
    unsigned size;
    void* sym;
    void* owner;
    unsigned lo, hi;

    if (VCALL(long (__stdcall*)(void*, unsigned char**, unsigned*), szData, 0xc)(szData, &name, &size) < 0)
        return E_FAIL_;
    sym = ModFindL2GlobDefSymByName((char*)name);
    if (sym) {
        owner = (void*)AT32(sym, 8);
        if (owner) {
            lo = AT32(owner, 0x2c0);
            hi = AT32(owner, 0x2c4);
        } else {
            lo = hi = 0;
        }
    } else {
        lo = hi = 0xffffffff;
    }
    ((unsigned*)out)[1] = hi;
    ((unsigned*)out)[0] = lo;
    if ((lo & hi) == 0xffffffff)
        return E_FAIL_;
    return S_OK_;
}

// @ 0x10cc4090 CC2_XCOFFObj_SzRefForIsym  (CC2::XCOFFObj::SzRefForIsym) isym is a symbol pointer here; the data is
// its wide-character name (borrowed, not copied)
HR __stdcall CC2_XCOFFObj_SzRefForIsym(void* self, unsigned long long isym, void** ppData)
{
    CLinkData* d;
    unsigned short* name;
    unsigned short* e;
    volatile unsigned long xc_;
    void* xi_;
    d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (!d) return E_OUTOFMEMORY_;
    __try {
    d->vt[0] = vt_CLinkData_XLinkDataRO;
    d->vt[1] = vt_CLinkData_XLinkDataRW;
    d->refs = 0; d->data = 0; d->owned = 0; d->mode = 0;
    CLinkData_QI(d, ppData);
    name = (unsigned short*)AT32(ATP((void*)(unsigned)isym, 8), 4);
    for (e = name; *e; e++) ;
    d->data = (unsigned char*)name;
    d->size = (unsigned)(e - name) * 2 + 2;
    CheckForAbort();
    return S_OK_;
    } __except (ComExceptFilter(xc_ = _exception_code(), (struct _EXCEPTION_POINTERS*)(xi_ = _exception_info()))) {
        if (xc_ != EXC_CPP_ABORT) {
            __try { IsVirtualLineNumber = 0; __assume(0); } __except (ExceptHandler_S1(xi_), 1) { }
        }
        return E_ABORT_;
    }
}

// @ 0x10cc41f0 CCOFF_ExternalQueryInterface  regs: riid ebx. IUnknown answers with the +0x10 interface.
int __fastcall CCOFF_ExternalQueryInterface(CCOFF* c, const COMGUID* riid, void** ppv)
{
    unsigned i;
    char* base = (char*)c;
    for (i = 0; ifaces_CCOFF[i].iid != 0; ++i)
        if (!memcmp(riid, ifaces_CCOFF[i].iid, 16)) {
            *ppv = base + ifaces_CCOFF[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = base + 0x10;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// @ 0x10cc4370 CCOFF_XEnumContrib_Release  (CCOFF::XEnumContrib::Release)
unsigned long __stdcall CCOFF_XEnumContrib_Release(void* self)
{
    long* r = (long*)((char*)self - 4);
    if (*r != 0) {
        InterlockedDecrement(r);
        if (*r != 0) return *r;
        CCOFF_sdd((void*)((char*)self - 4), 1);
    }
    return 0;
}
// @ 0x10cc43a0 CCOFF_XEnumContrib_QueryInterface
HR __stdcall CCOFF_XEnumContrib_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFF_ExternalQueryInterface((void*)((char*)self - 4), riid, ppv);
}
// @ 0x10cc43c0 CCOFF_XEnumContrib_Next  (CCOFF::XEnumContrib::Next) next `celt` contributions from the section btree
HR __stdcall CCOFF_XEnumContrib_Next(void* self, unsigned long celt, void** rgelt, unsigned long* fetched)
{
    COM_TRY
    *fetched = 0;
    rgelt[0] = 0;
    while (*fetched < celt) {
        CObjectContrib* o;
        void* iface;
        void* contrib = BtreeForeach(0, SectTree);
        if (!contrib) break;
        o = (CObjectContrib*)CObjectContrib_new(0xc);
        if (!o) return E_OUTOFMEMORY_;
        o->vt = vt_CObjectContrib_XObjectContrib;
        o->refs = 0;
        o->contrib = contrib;
        CObjectContrib_ExternalQueryInterface(o, &IID_IObjectContrib, &iface);
        rgelt[*fetched] = iface;
        ++*fetched;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc4520 CCOFF_XEnumContrib_Skip  (CCOFF::XEnumContrib::Skip)
HR __stdcall CCOFF_XEnumContrib_Skip(void* self, unsigned long celt)
{
    COM_TRY
    while (celt != 0) {
        BtreeForeach(0, SectTree);
        celt--;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc4610 CCOFF_XEnumContrib_Reset  (CCOFF::XEnumContrib::Reset)
HR __stdcall CCOFF_XEnumContrib_Reset(void* self)
{
    COM_TRY
    BtreeForeach(1, SectTree);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc46f0 CCOFF_XEnumCOFFSymRO_Release  (CCOFF::XEnumCOFFSymRO::Release)
unsigned long __stdcall CCOFF_XEnumCOFFSymRO_Release(void* self)
{
    long* r = (long*)((char*)self - 8);
    if (*r != 0) {
        InterlockedDecrement(r);
        if (*r != 0) return *r;
        CCOFF_sdd((void*)((char*)self - 8), 1);
    }
    return 0;
}
// @ 0x10cc4720 CCOFF_XEnumCOFFSymRO_QueryInterface
HR __stdcall CCOFF_XEnumCOFFSymRO_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFF_ExternalQueryInterface((void*)((char*)self - 8), riid, ppv);
}
// @ 0x10cc4740 CCOFF_XEnumCOFFSymRO_Next  (CCOFF::XEnumCOFFSymRO::Next) next `celt` symbols from the COFF symbol walk
HR __stdcall CCOFF_XEnumCOFFSymRO_Next(void* self, unsigned long celt, void** rgelt, unsigned long* fetched)
{
    unsigned long isym;
    void* sym;
    HR hr;
    CCOFFSym* s;
    COM_TRY
    *fetched = 0;
    rgelt[0] = 0;
    for (;;) {
        CCOFFSym* t;
        void* iface;
        if (celt <= *fetched || (sym = (void*)CoffGetSym((void*)&CoffCursor, &isym)) == 0) {
            CheckForAbort();
            return S_OK_;
        }
        t = (CCOFFSym*)CCOFFSym_new(0x1c);
        if (!t) break;
        s = ((CCOFFSym* (__fastcall*)(CCOFFSym*))CCOFFSym_ctor)(t);
        if (!s) break;
        s->sym = sym;
        s->isym = isym;
        hr = CCOFFSym_ExternalQueryInterface(s, &IID_ICOFFSymRO, &iface);
        rgelt[*fetched] = iface;
        ++*fetched;
    }
    return E_OUTOFMEMORY_;
    COM_EXCEPT
}

// @ 0x10cc48b0 CCOFF_XEnumCOFFSymRO_Reset  (CCOFF::XEnumCOFFSymRO::Reset)
HR __stdcall CCOFF_XEnumCOFFSymRO_Reset(void* self)
{
    COM_TRY
    CoffCursor = 0;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// 0x10cc4990: nineteen two-argument methods that return E_NOTIMPL, one body after folding
// @ 0x10cc4990 CC2_XCOFFObj_COFFTimeStamp
HR __stdcall CC2_XCOFFObj_COFFTimeStamp(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFFSym_XEnumAuxSym_Clone
HR __stdcall CCOFFSym_XEnumAuxSym_Clone(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFF_XEnumCOFFSymRO_Clone
HR __stdcall CCOFF_XEnumCOFFSymRO_Clone(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFF_XEnumCOFFSymRW_Clone
HR __stdcall CCOFF_XEnumCOFFSymRW_Clone(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFF_XEnumContrib_Clone
HR __stdcall CCOFF_XEnumContrib_Clone(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CEnumExternalFilenames_XEnumExternalFilenames2_Clone
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames2_Clone(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CC2_XEnumPublics_Clone
HR __stdcall CC2_XEnumPublics_Clone(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CC2_XCOFFObj_Close
HR __stdcall CC2_XCOFFObj_Close(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CC2_XObjFile2_CloseCache
HR __stdcall CC2_XObjFile2_CloseCache(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFFAuxSym_XCOFFAuxSym_FcnPLineNo
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_FcnPLineNo(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFFAuxSym_XCOFFAuxSym_FcnPNextFcn
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_FcnPNextFcn(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CC2_XCOFFObj_GetStringTable
HR __stdcall CC2_XCOFFObj_GetStringTable(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFFAuxSym_XCOFFAuxSym_MiscSize
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_MiscSize(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFFSym_XCOFFSymRW_SetType
HR __stdcall CCOFFSym_XCOFFSymRW_SetType(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFFSym_XEnumAuxSym_Skip
HR __stdcall CCOFFSym_XEnumAuxSym_Skip(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFF_XEnumCOFFSymRO_Skip
HR __stdcall CCOFF_XEnumCOFFSymRO_Skip(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CCOFF_XEnumCOFFSymRW_Skip
HR __stdcall CCOFF_XEnumCOFFSymRW_Skip(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CC2_XEnumPublics_Skip
HR __stdcall CC2_XEnumPublics_Skip(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc4990 CC2_XCOFFObj_TimeStamp
HR __stdcall CC2_XCOFFObj_TimeStamp(void* self, void* a) { return E_NOTIMPL_; }
// @ 0x10cc49a0 CCOFF_XEnumCOFFSymRW_Release  (CCOFF::XEnumCOFFSymRW::Release)
unsigned long __stdcall CCOFF_XEnumCOFFSymRW_Release(void* self)
{
    long* r = (long*)((char*)self - 0xc);
    if (*r != 0) {
        InterlockedDecrement(r);
        if (*r != 0) return *r;
        CCOFF_sdd((void*)((char*)self - 0xc), 1);
    }
    return 0;
}
// @ 0x10cc49d0 CCOFF_XEnumCOFFSymRW_QueryInterface
HR __stdcall CCOFF_XEnumCOFFSymRW_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFF_ExternalQueryInterface((void*)((char*)self - 0xc), riid, ppv);
}
// @ 0x10cc49f0 CCOFF_XEnumCOFFSymRW_Next  (CCOFF::XEnumCOFFSymRW::Next) as the RO enumerator, handing out RW views
HR __stdcall CCOFF_XEnumCOFFSymRW_Next(void* self, unsigned long celt, void** rgelt, unsigned long* fetched)
{
    unsigned long isym;
    COM_TRY
    *fetched = 0;
    rgelt[0] = 0;
    for (;;) {
        volatile CCOFFSym* s;
        void* iface;
        volatile void* sym;
        volatile long hr_;
        if (*fetched >= celt || (sym = CoffGetSym(&CoffCursor, &isym)) == 0) {
            CheckForAbort();
            return S_OK_;
        }
        if (!(s = (CCOFFSym*)CCOFFSym_new(0x1c)) ||
            !(s = ((CCOFFSym* (__fastcall *)(CCOFFSym*))CCOFFSym_ctor)(s))) break;
        s->sym = (void*)sym;
        s->isym = isym;
        hr_ = CCOFFSym_ExternalQueryInterface(s, &IID_ICOFFSymRW, &iface);
        rgelt[*fetched] = iface;
        ++*fetched;
    }
    return E_OUTOFMEMORY_;
    COM_EXCEPT
}

// @ 0x10cc4b60 CCOFF_XEnumCOFFSymRW_Reset  (CCOFF::XEnumCOFFSymRW::Reset)
HR __stdcall CCOFF_XEnumCOFFSymRW_Reset(void* self)
{
    COM_TRY
    CoffCursor = 0;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc4c40 CC2_XCOFFObj_AddRef  (CC2::XCOFFObj::AddRef)
unsigned long __stdcall CC2_XCOFFObj_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 0x10);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc4c40 CCOFF_XCOFFSymTabRO_AddRef
unsigned long __stdcall CCOFF_XCOFFSymTabRO_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 0x10);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc4c60 CCOFF_XCOFFSymTabRO_Release  (CCOFF::XCOFFSymTabRO::Release)
unsigned long __stdcall CCOFF_XCOFFSymTabRO_Release(void* self)
{
    long* r = (long*)((char*)self - 0x10);
    if (*r != 0) {
        InterlockedDecrement(r);
        if (*r != 0) return *r;
        CCOFF_sdd((void*)((char*)self - 0x10), 1);
    }
    return 0;
}
// @ 0x10cc4c90 CCOFF_XCOFFSymTabRO_QueryInterface
HR __stdcall CCOFF_XCOFFSymTabRO_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFF_ExternalQueryInterface((void*)((char*)self - 0x10), riid, ppv);
}
// @ 0x10cc4cb0 CCOFF_XCOFFSymTabRO_CSymbols  (CCOFF::XCOFFSymTabRO::CSymbols) tail call to the RW interface (this + 4)
HR __stdcall CCOFF_XCOFFSymTabRO_CSymbols(void* self, unsigned long* out)
{
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned long*), rw, 0xc)(rw, out);
}

// @ 0x10cc4cd0 CCOFF_XCOFFSymTabRO_GetCOFFSymRO  (CCOFF::XCOFFSymTabRO::GetCOFFSymRO) read-only view of symbol isym
HR __stdcall CCOFF_XCOFFSymTabRO_GetCOFFSymRO(void* self, unsigned long isym, void** ppSym)
{
    HR hr = E_OUTOFMEMORY_;
    void* sym = *(void**)BtreeFindHelp(isym, SymTree);
    CCOFFSym* s = (CCOFFSym*)RECYC_NEW(RC_COFFSYM, 0x1c);
    if (s) {
        s->vt[0] = vt_CCOFFSym_XEnumAuxSym;
        s->vt[1] = vt_CCOFFSym_XCOFFSymRO;
        s->vt[2] = vt_CCOFFSym_XCOFFSymRW;
        s->refs = 0;
        s->mode = 0;
        s->sym = sym;
        s->isym = isym;
        s->mode = 1;
        CCOFFSym_ExternalQueryInterface(s, &IID_ICOFFSymRO, ppSym);
        hr = S_OK_;
    }
    return hr;
}

// @ 0x10cc4d60 CCOFF_XCOFFSymTabRO_ISYMNextCOFFSymRO  (CCOFF::XCOFFSymTabRO::ISYMNextCOFFSymRO) forwards to the RW table
HR __stdcall CCOFF_XCOFFSymTabRO_ISYMNextCOFFSymRO(void* self, void* sym, unsigned long* isym)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, void*, unsigned long*), rw, 0x14)(rw, sym, isym);
    COM_EXCEPT
}

// @ 0x10cc4e40 CCOFF_XCOFFSymTabRO_EmitCOFFSymbolTable  (CCOFF::XCOFFSymTabRO::EmitCOFFSymbolTable) forwards to the RW table
HR __stdcall CCOFF_XCOFFSymTabRO_EmitCOFFSymbolTable(void* self, unsigned char* buf, unsigned long cb)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned char*, unsigned long), rw, 0x18)(rw, buf, cb);
    COM_EXCEPT
}

// @ 0x10cc4f20 CCOFF_XCOFFSymTabRO_EnumCOFFSymRO  (CCOFF::XCOFFSymTabRO::EnumCOFFSymRO) QI for the enumerator, Reset it
HR __stdcall CCOFF_XCOFFSymTabRO_EnumCOFFSymRO(void* self, void** ppEnum)
{
    HR hr = VCALL(HR (__stdcall*)(void*, const COMGUID*, void**), self, 0)(self, &IID_IEnumCOFFSymRO, ppEnum);
    VCALL(long (__stdcall*)(void*), *ppEnum, 0x14)(*ppEnum);
    return hr;
}

// @ 0x10cc4f50 CCOFF_XCOFFSymTabRW_AddRef  (CCOFF::XCOFFSymTabRW::AddRef)
unsigned long __stdcall CCOFF_XCOFFSymTabRW_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 0x14);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc4f70 CCOFF_XCOFFSymTabRW_Release
unsigned long __stdcall CCOFF_XCOFFSymTabRW_Release(void* self)
{
    long* r = (long*)((char*)self - 0x14);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CCOFF_sdd((void*)r, 1);
    }
    return 0;
}
// @ 0x10cc4fa0 CCOFF_XCOFFSymTabRW_QueryInterface
HR __stdcall CCOFF_XCOFFSymTabRW_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFF_ExternalQueryInterface((void*)((char*)self - 0x14), riid, ppv);
}
// @ 0x10cc4fc0 CC2_XCOFFObj_CSymbols  (CC2::XCOFFObj::CSymbols) number of COFF symbols
HR __stdcall CC2_XCOFFObj_CSymbols(void* self, unsigned long* out)
{
    *out = AT32(SymTree, 0x2c);
    return S_OK_;
}
// @ 0x10cc4fc0 CCOFF_XCOFFSymTabRW_CSymbols
HR __stdcall CCOFF_XCOFFSymTabRW_CSymbols(void* self, unsigned long* out)
{
    *out = AT32(SymTree, 0x2c);
    return S_OK_;
}

// @ 0x10cc4fe0 CCOFF_XCOFFSymTabRW_GetCOFFSymRW  (CCOFF::XCOFFSymTabRW::GetCOFFSymRW) read-write view of symbol isym
HR __stdcall CCOFF_XCOFFSymTabRW_GetCOFFSymRW(void* self, unsigned long isym, void** ppSym)
{
    void* sym;
    CCOFFSym* s;
    COM_TRY
    sym = *(void**)BtreeFindHelp(isym, SymTree);
    if (!(s = (CCOFFSym*)CCOFFSym_new(0x1c)) ||
        !(s = ((CCOFFSym* (__fastcall*)(CCOFFSym*))CCOFFSym_ctor)(s)))
        return E_OUTOFMEMORY_;
    s->sym = sym;
    s->isym = isym;
    s->mode = 2;
    CCOFFSym_ExternalQueryInterface(s, &IID_ICOFFSymRW, ppSym);
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc5120 CCOFF_XCOFFSymTabRW_ISYMNextCOFFSymRW  (CCOFF::XCOFFSymTabRW::ISYMNextCOFFSymRW) isym of `sym`, advanced
HR __stdcall CCOFF_XCOFFSymTabRW_ISYMNextCOFFSymRW(void* self, void* sym, unsigned long* isym)
{
    COM_TRY
    VCALL(HR (__stdcall*)(void*, unsigned long*), sym, 0x14)(sym, isym);
    LtcgGetNextCOFFSym(isym, 1);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc5210 CCOFF_XCOFFSymTabRW_EmitCOFFSymbolTable  (CCOFF::XCOFFSymTabRW::EmitCOFFSymbolTable) the body is
// unreachable in the shipped build: the try block falls straight into its filter
HR __stdcall CCOFF_XCOFFSymTabRW_EmitCOFFSymbolTable(void* self, unsigned char* buf, unsigned long cb)
{
    COM_TRY
    __assume(0);
    COM_EXCEPT
}

// @ 0x10cc52c0 CCOFF_XCOFFSymTabRW_EnumCOFFSymRW  (CCOFF::XCOFFSymTabRW::EnumCOFFSymRW)
HR __stdcall CCOFF_XCOFFSymTabRW_EnumCOFFSymRW(void* self, void** ppEnum)
{
    HR hr = VCALL(HR (__stdcall*)(void*, const COMGUID*, void**), self, 0)(self, &IID_IEnumCOFFSymRW, ppEnum);
    VCALL(long (__stdcall*)(void*), *ppEnum, 0x14)(*ppEnum);
    return hr;
}

// @ 0x10cc52f0 CObjectContrib_sdd  (CObjectContrib::`scalar deleting destructor') regs: c edi
void* __fastcall CObjectContrib_sdd(void* c, unsigned flags)
{
    RECYC_FREE(RC_CONTRIB, c, 0xc);
    return c;
}

// @ 0x10cc5330 CObjectContrib_ExternalQueryInterface  regs: riid ebx
int __fastcall CObjectContrib_ExternalQueryInterface(CObjectContrib* c, const COMGUID* riid, void** ppv)
{
    unsigned i;
    char* base = (char*)c;
    for (i = 0; ifaces_CObjectContrib[i].iid != 0; ++i)
        if (!memcmp(riid, ifaces_CObjectContrib[i].iid, 16)) {
            *ppv = base + ifaces_CObjectContrib[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = base + 8;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// @ 0x10cc54d0 CObjectContrib_XObjectContrib_Release  (CObjectContrib::XObjectContrib::Release)
unsigned long __stdcall CObjectContrib_XObjectContrib_Release(void* self)
{
    void* obj = (char*)self - 8;
    long* r = (long*)((char*)obj + 4);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CObjectContrib_sdd(obj, 1);
    }
    return 0;
}
// @ 0x10cc5500 CObjectContrib_XObjectContrib_QueryInterface
HR __stdcall CObjectContrib_XObjectContrib_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CObjectContrib_ExternalQueryInterface((void*)((char*)self - 8), riid, ppv);
}
// the contribution wrapper a CObjectContrib holds: +4 section (+4 name, +8 characteristics), +0xc payload item
// (+4/+8 sizes, +0x34 optional appended block with its size at +4), +0x18 virtual address, +0x28 section index,
// +0x30 relocation count
#define CONTRIB(self)       (OBJ(CObjectContrib, self, 8)->contrib)
#define CONTRIB_ITEM(w)     ATP(w, 0xc)
#define ITEM_EXTRA(it)      (AT32(it, 0x34) ? AT32(AT32(it, 0x34), 4) : 0)
#define ITEM_SIZE(it)       (AT32(it, 8) + AT32(it, 4) + ITEM_EXTRA(it))

// @ 0x10cc5520 CObjectContrib_XObjectContrib_CbContents  (CObjectContrib::XObjectContrib::CbContents)
HR __stdcall CObjectContrib_XObjectContrib_CbContents(void* self, unsigned long* out)
{
    void* it = CONTRIB_ITEM(CONTRIB(self));
    *out = ITEM_SIZE(it);
    return S_OK_;
}

// @ 0x10cc5560 CObjectContrib_XObjectContrib_Characteristics  (CObjectContrib::XObjectContrib::Characteristics)
HR __stdcall CObjectContrib_XObjectContrib_Characteristics(void* self, unsigned long* out)
{
    *out = AT32(AT32(CONTRIB(self), 4), 8);
    return S_OK_;
}

// 0x10cc5580: four one-line methods that store 0 and return S_OK
// @ 0x10cc5580 CObjectContrib_XObjectContrib_CLineNo
HR __stdcall CObjectContrib_XObjectContrib_CLineNo(void* self, unsigned long* out) { *out = 0; return S_OK_; }
// @ 0x10cc5580 CC2_XObjFile2_Characteristics
HR __stdcall CC2_XObjFile2_Characteristics(void* self, unsigned long* out) { *out = 0; return S_OK_; }
// @ 0x10cc5580 CC2_XCOFFObj_FImportObj
HR __stdcall CC2_XCOFFObj_FImportObj(void* self, int* out) { *out = 0; return S_OK_; }
// @ 0x10cc5580 CC2_XObjFile2_FNative
HR __stdcall CC2_XObjFile2_FNative(void* self, int* out) { *out = 0; return S_OK_; }

// @ 0x10cc5590 CObjectContrib_XObjectContrib_CRelocs  (CObjectContrib::XObjectContrib::CRelocs) a count of 0xffff or
// more is stored with an extra overflow relocation
HR __stdcall CObjectContrib_XObjectContrib_CRelocs(void* self, unsigned long* out)
{
    unsigned n = AT32(CONTRIB(self), 0x30);
    if (n >= 0xffff) {
        *out = n + 1;
        return S_OK_;
    }
    *out = n;
    return S_OK_;
}

// @ 0x10cc55c0 CObjectContrib_XObjectContrib_ISection  (CObjectContrib::XObjectContrib::ISection)
HR __stdcall CObjectContrib_XObjectContrib_ISection(void* self, unsigned long* out)
{
    *out = AT32(CONTRIB(self), 0x28);
    return S_OK_;
}

// @ 0x10cc55e0 CObjectContrib_XObjectContrib_PbContents  (CObjectContrib::XObjectContrib::PbContents) copies the
// contents into the caller's buffer
HR __stdcall CObjectContrib_XObjectContrib_PbContents(void* self, unsigned char* buf, unsigned long cb, unsigned long* out)
{
    COM_TRY
    void* it = CONTRIB_ITEM(CONTRIB(self));
    void* extra = ATP(it, 0x34);
    unsigned size = AT32(it, 8) + AT32(it, 4) + (extra ? AT32(extra, 4) : 0);
    IfileCopy((IFILE*)it, (char*)buf, 0);
    *out = size;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc56e0 CObjectContrib_XObjectContrib_PbContentsRO  (CObjectContrib::XObjectContrib::PbContentsRO) a read-only
// ILinkData over a fresh copy of the contents
HR __stdcall CObjectContrib_XObjectContrib_PbContentsRO(void* self, void** ppData)
{
    CLinkData* d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (d) {
        d->vt[0] = vt_CLinkData_XLinkDataRO;
        d->vt[1] = vt_CLinkData_XLinkDataRW;
        d->refs = 0; d->data = 0; d->owned = 0; d->mode = 0;
        d->mode = 1;
        CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRO, ppData);
        {
            void* w = CONTRIB(self);         // first use after the QI call
            void* it = CONTRIB_ITEM(w);      // named: keep the item pointer in one register
            d->owned = 1;
            d->size = ITEM_SIZE(it);
            d->data = (unsigned char*)p2malloc(d->size);
            IfileCopy((IFILE*)it, (char*)d->data, 0);
        }
        return S_OK_;
    }
    return E_OUTOFMEMORY_;
}

// @ 0x10cc5790 CObjectContrib_XObjectContrib_PbContentsRW  (CObjectContrib::XObjectContrib::PbContentsRW)
HR __stdcall CObjectContrib_XObjectContrib_PbContentsRW(void* self, void** ppData)
{
    CLinkData* d;
    COM_TRY
    d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (d) {
        d->vt[0] = vt_CLinkData_XLinkDataRO;
        d->vt[1] = vt_CLinkData_XLinkDataRW;
        d->refs = 0; d->data = 0; d->owned = 0; d->mode = 0;
        d->mode = 2;
        CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRW, ppData);
        LtcgGetContribContentsRW(CONTRIB(self), d);
        CheckForAbort();
        return S_OK_;
    }
    return E_OUTOFMEMORY_;
    COM_EXCEPT
}

// @ 0x10cc58e0 CObjectContrib_XObjectContrib_RgLineNo  (CObjectContrib::XObjectContrib::RgLineNo) empty line table
HR __stdcall CObjectContrib_XObjectContrib_RgLineNo(void* self, void** ppData)
{
    CLinkData* d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (d != 0) {
        d->vt[0] = vt_CLinkData_XLinkDataRO;
        d->vt[1] = vt_CLinkData_XLinkDataRW;
        d->refs = 0; d->data = 0; d->owned = 0; d->mode = 0;
        d->mode = 1;
        CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRO, ppData);
        d->owned = 1;
        d->size = 0;
        d->data = (unsigned char*)p2malloc(0);
        return S_OK_;
    }
    return E_OUTOFMEMORY_;
}

// @ 0x10cc5970 CObjectContrib_XObjectContrib_RgRelocs  (CObjectContrib::XObjectContrib::RgRelocs) ten bytes per relocation
HR __stdcall CObjectContrib_XObjectContrib_RgRelocs(void* self, void** ppData)
{
    CLinkData* d;
    void* w;
    unsigned n;
    COM_TRY
    d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (!d) return E_OUTOFMEMORY_;
    d->vt[0] = vt_CLinkData_XLinkDataRO;
    d->vt[1] = vt_CLinkData_XLinkDataRW;
    d->refs = 0; d->data = 0; d->owned = 0; d->mode = 0;
    d->mode = 1;
    CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRO, ppData);
    w = CONTRIB(self);
    n = AT32(w, 0x30);
    if (n >= 0xffff) n++;
    d->owned = 1;
    d->size = n * 10;
    d->data = (unsigned char*)p2malloc(d->size);
    WriteReloc((COFF_PHYSSECT*)w, 0, (char*)d->data);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc5af0 CObjectContrib_XObjectContrib_RgRelocsEx  (CObjectContrib::XObjectContrib::RgRelocsEx)
HR __stdcall CObjectContrib_XObjectContrib_RgRelocsEx(void* self, unsigned char* buf, unsigned long cb)
{
    COM_TRY
    WriteReloc((COFF_PHYSSECT*)CONTRIB(self), 0, (char*)buf);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc5bd0 CObjectContrib_XObjectContrib_SzSectionName  (CObjectContrib::XObjectContrib::SzSectionName) borrowed name
HR __stdcall CObjectContrib_XObjectContrib_SzSectionName(void* self, void** ppData)
{
    CLinkData* d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    char* name;
    char* e;
    if (d) {
        d->vt[0] = vt_CLinkData_XLinkDataRO;
        d->vt[1] = vt_CLinkData_XLinkDataRW;
        d->refs = 0; d->data = 0; d->owned = 0; d->mode = 0;
        d->mode = 1;
        CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRO, ppData);
        name = (char*)AT32(AT32(CONTRIB(self), 4), 4);
        e = name;
        while (*e++) ;
        d->size = (unsigned)(e - (name + 1));
        d->data = (unsigned char*)name;
        return S_OK_;
    }
    return E_OUTOFMEMORY_;
}

// @ 0x10cc5c70 CObjectContrib_XObjectContrib_TkFile  (CObjectContrib::XObjectContrib::TkFile) object token of the file
// that defines the contribution's symbol; 0 when there is none
HR __stdcall CObjectContrib_XObjectContrib_TkFile(void* self, unsigned long long* out)
{
    unsigned lo, hi;
    COM_TRY
    void* sym = *(void**)BtreeFindHelp(AT32(CONTRIB(self), 8), SymTree);
    void* owner = ATP(sym, 8);
    if (!owner || !AT32(owner, 8)) {
        lo = 0;
        hi = 0;
    } else {
        lo = AT32(AT32(owner, 8), 0x2c0);
        hi = AT32(AT32(owner, 8), 0x2c4);
    }
    ((unsigned*)out)[0] = lo;
    ((unsigned*)out)[1] = hi;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc5d90 CObjectContrib_XObjectContrib_VirtualAddress  (CObjectContrib::XObjectContrib::VirtualAddress)
HR __stdcall CObjectContrib_XObjectContrib_VirtualAddress(void* self, unsigned long* out)
{
    COM_TRY
    *out = AT32(CONTRIB(self), 0x18);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc5e70 CCOFFSym_ctor  (CCOFFSym::CCOFFSym) regs: c eax
void __fastcall CCOFFSym_ctor(CCOFFSym* c)
{
    c->vt[0] = vt_CCOFFSym_XEnumAuxSym;
    c->vt[1] = vt_CCOFFSym_XCOFFSymRO;
    c->refs = 0;
    c->vt[2] = vt_CCOFFSym_XCOFFSymRW;
    c->mode = 0;
}

// @ 0x10cc5e90 CCOFFSym_sdd  (CCOFFSym::`scalar deleting destructor') regs: c esi
void* __fastcall CCOFFSym_sdd(void* c, unsigned flags)
{
    RECYC_FREE(RC_COFFSYM, c, 0x1c);
    return c;
}

// @ 0x10cc5ee0 CCOFFSym_ExternalQueryInterface  regs: riid ebx. IUnknown answers with the RO interface (+0x14).
int __fastcall CCOFFSym_ExternalQueryInterface(CCOFFSym* c, const COMGUID* riid, void** ppv)
{
    unsigned i;
    char* base = (char*)c;
    for (i = 0; ifaces_CCOFFSym[i].iid != 0; ++i)
        if (!memcmp(riid, ifaces_CCOFFSym[i].iid, 16)) {
            *ppv = base + ifaces_CCOFFSym[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = base + 0x14;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// @ 0x10cc6080 CCOFFSym_XEnumAuxSym_Release  (CCOFFSym::XEnumAuxSym::Release)
unsigned long __stdcall CCOFFSym_XEnumAuxSym_Release(void* self)
{
    void* obj = (char*)self - 0x10;
    long* r = (long*)((char*)obj + 0xc);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CCOFFSym_sdd(obj, 1);
    }
    return 0;
}
// @ 0x10cc60b0 CCOFFSym_XEnumAuxSym_QueryInterface
HR __stdcall CCOFFSym_XEnumAuxSym_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFFSym_ExternalQueryInterface((void*)((char*)self - 0x10), riid, ppv);
}
// @ 0x10cc60d0 CCOFFSym_XEnumAuxSym_Next  (CCOFFSym::XEnumAuxSym::Next) next `celt` aux records of the symbol
HR __stdcall CCOFFSym_XEnumAuxSym_Next(void* self, unsigned long celt, void** rgelt, unsigned long* fetched)
{
    COM_TRY
    *fetched = 0;
    rgelt[0] = 0;
    while (*fetched < celt) {
        CCOFFAuxSym* a;
        void* iface;
        void* aux = CoffGetNextAuxSym(&AuxCursor);
        if (!aux) break;
        a = (CCOFFAuxSym*)RECYC_NEW(RC_AUXSYM, 0xc);
        if (a == 0) return E_OUTOFMEMORY_;
        a->vt = vt_CCOFFAuxSym_XCOFFAuxSym;
        a->refs = 0;
        a->aux = aux;
        CCOFFAuxSym_ExternalQueryInterface(a, &IID_ICOFFAuxSym, &iface);
        rgelt[*fetched] = iface;
        ++*fetched;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc6250 CCOFFSym_XEnumAuxSym_Reset  (CCOFFSym::XEnumAuxSym::Reset)
HR __stdcall CCOFFSym_XEnumAuxSym_Reset(void* self)
{
    COM_TRY
    LtcgGetNextCOFFAuxSym(OBJ(CCOFFSym, self, 0x10)->isym);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc6330 CCOFFSym_XCOFFSymRO_Release  (CCOFFSym::XCOFFSymRO::Release)
unsigned long __stdcall CCOFFSym_XCOFFSymRO_Release(void* self)
{
    void* obj = (char*)self - 0x14;
    long* r = (long*)((char*)obj + 0xc);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CCOFFSym_sdd(obj, 1);
    }
    return 0;
}
// @ 0x10cc6360 CCOFFSym_XCOFFSymRO_QueryInterface
HR __stdcall CCOFFSym_XCOFFSymRO_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFFSym_ExternalQueryInterface((void*)((char*)self - 0x14), riid, ppv);
}
// The read-only symbol view forwards every call to the read-write interface (this + 4) inside the SEH wrapper.
// @ 0x10cc6380 CCOFFSym_XCOFFSymRO_CAuxSym
HR __stdcall CCOFFSym_XCOFFSymRO_CAuxSym(void* self, unsigned char* out)
{
    COM_TRY
    return VCALL(HR (__stdcall*)(void*, unsigned char*), (char*)self + 4, 0xc)((char*)self + 4, out);
    COM_EXCEPT
}
// @ 0x10cc6460 CCOFFSym_XCOFFSymRO_ISection
HR __stdcall CCOFFSym_XCOFFSymRO_ISection(void* self, int* out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, int*), rw, 0x10)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc6540 CCOFFSym_XCOFFSymRO_ISym
HR __stdcall CCOFFSym_XCOFFSymRO_ISym(void* self, unsigned long* out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned long*), rw, 0x14)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc6620 CCOFFSym_XCOFFSymRO_StorageClass
HR __stdcall CCOFFSym_XCOFFSymRO_StorageClass(void* self, unsigned char* out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned char*), rw, 0x18)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc6700 CCOFFSym_XCOFFSymRO_SzFile
HR __stdcall CCOFFSym_XCOFFSymRO_SzFile(void* self, void** out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, void**), rw, 0x1c)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc67e0 CCOFFSym_XCOFFSymRO_SzName
HR __stdcall CCOFFSym_XCOFFSymRO_SzName(void* self, void** out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, void**), rw, 0x20)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc68c0 CCOFFSym_XCOFFSymRO_TkFile
HR __stdcall CCOFFSym_XCOFFSymRO_TkFile(void* self, unsigned long long* out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned long long*), rw, 0x24)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc69a0 CCOFFSym_XCOFFSymRO_Type
HR __stdcall CCOFFSym_XCOFFSymRO_Type(void* self, unsigned short* out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned short*), rw, 0x28)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc6a80 CCOFFSym_XCOFFSymRO_Value
HR __stdcall CCOFFSym_XCOFFSymRO_Value(void* self, unsigned long* out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned long*), rw, 0x2c)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc6b60 CCOFFSym_XCOFFSymRO_EnumAuxSym
HR __stdcall CCOFFSym_XCOFFSymRO_EnumAuxSym(void* self, void** out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, void**), rw, 0x30)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc6c40 CCOFFSym_XCOFFSymRO_FCOMSymbol
HR __stdcall CCOFFSym_XCOFFSymRO_FCOMSymbol(void* self, int* out)
{
    COM_TRY
    void* rw = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, int*), rw, 0x40)(rw, out);
    COM_EXCEPT
}
// @ 0x10cc6d20 CCOFFSym_XCOFFSymRW_AddRef  (CCOFFSym::XCOFFSymRW::AddRef)
unsigned long __stdcall CCOFFSym_XCOFFSymRW_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 0xc);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc6d20 CCOFF_XEnumCOFFSymRW_AddRef
unsigned long __stdcall CCOFF_XEnumCOFFSymRW_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 0xc);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc6d20 CC2_XEnumPublics_AddRef
unsigned long __stdcall CC2_XEnumPublics_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 0xc);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc6d40 CCOFFSym_XCOFFSymRW_Release
unsigned long __stdcall CCOFFSym_XCOFFSymRW_Release(void* self)
{
    void* obj = (char*)self - 0x18;
    long* r = (long*)((char*)obj + 0xc);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CCOFFSym_sdd(obj, 1);
    }
    return 0;
}
// @ 0x10cc6d70 CCOFFSym_XCOFFSymRW_QueryInterface
HR __stdcall CCOFFSym_XCOFFSymRW_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFFSym_ExternalQueryInterface((void*)((char*)self - 0x18), riid, ppv);
}
// the symbol record a CCOFFSym views: +0 kind (1 = file, 2 = section, else a plain symbol), +4 section, +0xc payload
#define SYMREC(self)    ((int*)OBJ(CCOFFSym, self, 0x18)->sym)

// @ 0x10cc6d90 CCOFFSym_XCOFFSymRW_CAuxSym  (CCOFFSym::XCOFFSymRW::CAuxSym) number of aux records: a file name needs
// ceil-ish (len / 18 or 20) + 1, a section one, else the count stored in the symbol
HR __stdcall CCOFFSym_XCOFFSymRW_CAuxSym(void* self, unsigned char* out)
{
    int n;
    COM_TRY
    int* s = SYMREC(self);
    switch (*s) {
    case 1: {
        char* name = *(char**)s[3];
        char* e = name;
        while (*e++) ;
        n = (unsigned)((e - (name + 1)) / ((ECoff != 0) * 2 + 0x12)) + 1;
        break;
    }
    case 2:
        n = 1;
        break;
    default:
        n = AT8(s[3], 0x11);
        break;
    }
    *out = n;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc6ec0 CCOFFSym_XCOFFSymRW_ISection  (CCOFFSym::XCOFFSymRW::ISection)
HR __stdcall CCOFFSym_XCOFFSymRW_ISection(void* self, int* out)
{
    int v;
    COM_TRY
    int* s = SYMREC(self);
    switch (*s) {
    case 1: v = -2; break;
    case 2: v = AT32(s[3], 0x28); break;
    default: v = s[1]; break;
    }
    *out = v;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc6fc0 CCOFFSym_XCOFFSymRW_ISym  (CCOFFSym::XCOFFSymRW::ISym)
HR __stdcall CCOFFSym_XCOFFSymRW_ISym(void* self, unsigned long* out)
{
    unsigned long isym = (*out = OBJ(CCOFFSym, self, 0x18)->isym);
    COM_TRY
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc70a0 CCOFFSym_XCOFFSymRW_StorageClass  (CCOFFSym::XCOFFSymRW::StorageClass) 0x67 = C_FILE, 3 = C_STATIC
HR __stdcall CCOFFSym_XCOFFSymRW_StorageClass(void* self, unsigned char* out)
{
    unsigned char v;
    COM_TRY
    int* s = SYMREC(self);
    switch (*s) {
    case 1: v = 0x67; break;
    case 2: v = 3; break;
    default: v = AT8(s[3], 0x10); break;
    }
    *out = v;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc71a0 CCOFFSym_XCOFFSymRW_SzFile  (CCOFFSym::XCOFFSymRW::SzFile) S_OK when the symbol has a file name
HR __stdcall CCOFFSym_XCOFFSymRW_SzFile(void* self, void** ppData)
{
    CLinkData* d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (d) {
        d->vt[0] = vt_CLinkData_XLinkDataRO;
        d->vt[1] = vt_CLinkData_XLinkDataRW;
        d->refs = 0; d->data = 0; d->owned = 0;
        *(volatile int*)&d->mode = 0;
        d->mode = 1;
        CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRO, ppData);
        return LtcgGetCOFFFileName(OBJ(CCOFFSym, self, 0x18)->sym, d) != 0 ? S_OK_ : E_FAIL_;
    }
    return E_OUTOFMEMORY_;
}

// @ 0x10cc7240 CCOFFSym_XCOFFSymRW_SzName  (CCOFFSym::XCOFFSymRW::SzName)
HR __stdcall CCOFFSym_XCOFFSymRW_SzName(void* self, void** ppData)
{
    CLinkData* d;
    COM_TRY
    d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (!d) return E_OUTOFMEMORY_;
    d->vt[0] = vt_CLinkData_XLinkDataRO;
    d->vt[1] = vt_CLinkData_XLinkDataRW;
    d->refs = 0; d->data = 0; d->owned = 0; d->mode = 0;
    d->mode = 1;
    CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRO, ppData);
    LtcgGetCOFFSymName(OBJ(CCOFFSym, self, 0x18)->sym, d);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc7390 CCOFFSym_XCOFFSymRW_TkFile  (CCOFFSym::XCOFFSymRW::TkFile)
HR __stdcall CCOFFSym_XCOFFSymRW_TkFile(void* self, unsigned long long* out)
{
    unsigned lo, hi;
    void* owner;
    COM_TRY
    owner = (void*)AT32(OBJ(CCOFFSym, self, 0x18)->sym, 8);
    if (owner && AT32(owner, 8)) {
        lo = AT32(AT32(owner, 8), 0x2c0);
        hi = AT32(AT32(owner, 8), 0x2c4);
    } else {
        lo = 0;
        hi = 0;
    }
    ((unsigned*)out)[0] = lo;
    ((unsigned*)out)[1] = hi;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc7490 CCOFFSym_XCOFFSymRW_Type  (CCOFFSym::XCOFFSymRW::Type) only plain symbols have a type
HR __stdcall CCOFFSym_XCOFFSymRW_Type(void* self, unsigned short* out)
{
    unsigned long v;
    COM_TRY
    int* s = SYMREC(self);
    v = *s > 2 ? AT16(s[3], 0xe) : 0;
    *out = (unsigned short)v;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc7580 CCOFFSym_XCOFFSymRW_Value  (CCOFFSym::XCOFFSymRW::Value)
HR __stdcall CCOFFSym_XCOFFSymRW_Value(void* self, unsigned long* out)
{
    unsigned long v;
    COM_TRY
    int* s = SYMREC(self);
    switch (*s) {
    case 1: v = AT32(s[3], 4); break;
    case 2: v = AT32(s[3], 0x38); break;
    default: v = AT32(s[3], 8); break;
    }
    *out = v;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc7680 CCOFFSym_XCOFFSymRW_EnumAuxSym  (CCOFFSym::XCOFFSymRW::EnumAuxSym) QI for the enumerator, Reset it
HR __stdcall CCOFFSym_XCOFFSymRW_EnumAuxSym(void* self, void** ppEnum)
{
    HR hr = VCALL(HR (__stdcall*)(void*, const COMGUID*, void**), self, 0)(self, &IID_IEnumAuxSym, ppEnum);
    VCALL(long (__stdcall*)(void*), *ppEnum, 0x14)(*ppEnum);
    return hr;
}

// @ 0x10cc76b0 CCOFFSym_XCOFFSymRW_SetISection  (CCOFFSym::XCOFFSymRW::SetISection)
HR __stdcall CCOFFSym_XCOFFSymRW_SetISection(void* self, int isec)
{
    COM_TRY
    int* s = SYMREC(self);
    switch (*s) {
    case 2:
        AT32(s[3], 0x28) = isec;
        CheckForAbort();
        return S_OK_;
    default:
        s[1] = isec;
        CheckForAbort();
        return S_OK_;
    }
    COM_EXCEPT
}

// @ 0x10cc77c0 CCOFFSym_XCOFFSymRW_SetValue  (CCOFFSym::XCOFFSymRW::SetValue)
HR __stdcall CCOFFSym_XCOFFSymRW_SetValue(void* self, unsigned long v)
{
    COM_TRY
    int* s = SYMREC(self);
    switch (*s) {
    case 1:
        AT32(s[3], 4) = v;
        break;
    case 2:
        AT32(s[3], 0x38) = v;
        break;
    default:
        AT32(s[3], 8) = v;
        break;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc7900 CCOFFSym_XCOFFSymRW_FCOMSymbol  (CCOFFSym::XCOFFSymRW::FCOMSymbol)
HR __stdcall CCOFFSym_XCOFFSymRW_FCOMSymbol(void* self, int* out)
{
    COM_TRY
    return E_NOTIMPL_;
    COM_EXCEPT
}

// @ 0x10cc7950 CCOFFAuxSym_sdd  (CCOFFAuxSym::`scalar deleting destructor') regs: c edi
void* __fastcall CCOFFAuxSym_sdd(void* c, unsigned flags)
{
    RECYC_FREE(RC_AUXSYM, c, 0xc);
    return c;
}

// @ 0x10cc7990 CCOFFAuxSym_ExternalQueryInterface  regs: riid ebx
int __fastcall CCOFFAuxSym_ExternalQueryInterface(CCOFFAuxSym* c, const COMGUID* riid, void** ppv)
{
    unsigned i;
    char* base = (char*)c;
    for (i = 0; ifaces_CCOFFAuxSym[i].iid != 0; ++i)
        if (!memcmp(riid, ifaces_CCOFFAuxSym[i].iid, 16)) {
            *ppv = base + ifaces_CCOFFAuxSym[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = base + 8;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// 0x10cc7b30: AddRef of an interface whose refcount is the dword before it; nine classes share the body
// @ 0x10cc7b30 CCOFFAuxSym_XCOFFAuxSym_AddRef
unsigned long __stdcall CCOFFAuxSym_XCOFFAuxSym_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CCOFFSym_XEnumAuxSym_AddRef
unsigned long __stdcall CCOFFSym_XEnumAuxSym_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CCOFF_XEnumContrib_AddRef
unsigned long __stdcall CCOFF_XEnumContrib_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CEnumExternalFilenames_XEnumExternalFilenames_AddRef
unsigned long __stdcall CEnumExternalFilenames_XEnumExternalFilenames_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CLinkData_XLinkDataRO_AddRef
unsigned long __stdcall CLinkData_XLinkDataRO_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CLinkError_XLinkError2_AddRef
unsigned long __stdcall CLinkError_XLinkError2_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CC2_XObjFile2_AddRef
unsigned long __stdcall CC2_XObjFile2_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CObjectContrib_XObjectContrib_AddRef
unsigned long __stdcall CObjectContrib_XObjectContrib_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b30 CPublicSym_XPublicSym_AddRef
unsigned long __stdcall CPublicSym_XPublicSym_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 4);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc7b50 CCOFFAuxSym_XCOFFAuxSym_Release
unsigned long __stdcall CCOFFAuxSym_XCOFFAuxSym_Release(void* self)
{
    void* obj = (char*)self - 8;
    long* r = (long*)((char*)obj + 4);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CCOFFAuxSym_sdd(obj, 1);
    }
    return 0;
}
// @ 0x10cc7b80 CCOFFAuxSym_XCOFFAuxSym_QueryInterface
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CCOFFAuxSym_ExternalQueryInterface((void*)((char*)self - 8), riid, ppv);
}
// the aux record holder: +4 section, +8 owner symbol, +0xc payload (the raw 18-byte aux record)
#define AUXREC(self)    (OBJ(CCOFFAuxSym, self, 8)->aux)
#define AUXPAY(self)    ATP(AUXREC(self), 0xc)

// @ 0x10cc7ba0 CCOFFAuxSym_XCOFFAuxSym_TkFile  (CCOFFAuxSym::XCOFFAuxSym::TkFile)
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_TkFile(void* self, unsigned long long* out)
{
    unsigned lo, hi;
    void* owner;
    COM_TRY
    owner = (void*)AT32(AUXREC(self), 8);
    if (owner && AT32(owner, 8)) {
        lo = AT32(AT32(owner, 8), 0x2c0);
        hi = AT32(AT32(owner, 8), 0x2c4);
    } else {
        lo = 0;
        hi = 0;
    }
    ((unsigned*)out)[0] = lo;
    ((unsigned*)out)[1] = hi;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// the four aux-record accessors whose body is unreachable in the shipped build (the try block falls into its filter)
// @ 0x10cc7ca0 CCOFFAuxSym_XCOFFAuxSym_ImgAuxSym
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_ImgAuxSym(void* self, unsigned char* out)
{
    COM_TRY
    __assume(0);
    COM_EXCEPT
}
// @ 0x10cc7d50 CCOFFAuxSym_XCOFFAuxSym_Length
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_Length(void* self, unsigned long* out)
{
    COM_TRY
    __assume(0);
    COM_EXCEPT
}
// @ 0x10cc7e00 CCOFFAuxSym_XCOFFAuxSym_CRelocs
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_CRelocs(void* self, unsigned long* out)
{
    COM_TRY
    __assume(0);
    COM_EXCEPT
}
// @ 0x10cc7eb0 CCOFFAuxSym_XCOFFAuxSym_CLineNo
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_CLineNo(void* self, unsigned long* out)
{
    COM_TRY
    __assume(0);
    COM_EXCEPT
}

// the field readers: one dword/byte of the payload, inside the SEH wrapper
// @ 0x10cc7f60 CCOFFAuxSym_XCOFFAuxSym_CheckSum  (CCOFFAuxSym::XCOFFAuxSym::CheckSum)
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_CheckSum(void* self, unsigned long* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        self = (void*)(unsigned long)AT32(ATP(aux, 0xc), 8);
        *out = (unsigned long)self;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc8050 CCOFFAuxSym_XCOFFAuxSym_ISection
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_ISection(void* self, int* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        self = (void*)(unsigned long)AT32(aux, 4);
        *out = (int)self;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc8130 CCOFFAuxSym_XCOFFAuxSym_SelType
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_SelType(void* self, unsigned char* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        unsigned char v = AT8(ATP(aux, 0xc), 0xe);
        ((unsigned char*)&self)[3] = v;
        *out = v;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc8220 CCOFFAuxSym_XCOFFAuxSym_TagIndex
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_TagIndex(void* self, unsigned long* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        self = (void*)(unsigned long)AT32(ATP(aux, 0xc), 0);
        *out = (unsigned long)self;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc8310 CCOFFAuxSym_XCOFFAuxSym_MiscLineNo
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_MiscLineNo(void* self, unsigned long* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        *out = (unsigned long)AT16(ATP(aux, 0xc), 4);
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc83f0 CCOFFAuxSym_XCOFFAuxSym_MiscTotalSize
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_MiscTotalSize(void* self, unsigned long* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        self = (void*)(unsigned long)AT32(ATP(aux, 0xc), 4);
        *out = (unsigned long)self;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc84e0 CCOFFAuxSym_XCOFFAuxSym_AryDim  (CCOFFAuxSym::XCOFFAuxSym::AryDim) not implemented
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_AryDim(void* self, unsigned long* a, unsigned long i)
{
    return E_NOTIMPL_;
}

// @ 0x10cc84f0 CCOFFAuxSym_XCOFFAuxSym_NewSymCrc
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_NewSymCrc(void* self, unsigned long* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        self = (void*)(unsigned long)AT32(ATP(aux, 0xc), 8);
        *out = (unsigned long)self;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc85e0 CCOFFAuxSym_XCOFFAuxSym_AuxType
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_AuxType(void* self, unsigned char* out)
{
    COM_TRY
    {
        void* aux = ATP(self, -8);
        unsigned char v = AT8(ATP(aux, 0xc), 0);
        ((unsigned char*)&self)[3] = v;
        *out = v;
    }
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc86d0 CCOFFAuxSym_XCOFFAuxSym_Tocid
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_Tocid(void* self, unsigned char* out)
{
    unsigned char v;
    COM_TRY
    void* aux = AUXREC(self);
    v = (unsigned char)(AT8(ATP(aux, 0xc), 1));
    *out = v;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc87c0 CCOFFAuxSym_XCOFFAuxSym_TokenDef
HR __stdcall CCOFFAuxSym_XCOFFAuxSym_TokenDef(void* self, unsigned long* out)
{
    unsigned long v;
    COM_TRY
    void* aux = AUXREC(self);
    v = (unsigned long)(AT32(ATP(aux, 0xc), 2));
    *out = v;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}
// @ 0x10cc88b0 CPublicSym_sdd  (CPublicSym::`scalar deleting destructor') regs: c edi
void* __fastcall CPublicSym_sdd(void* c, unsigned flags)
{
    RECYC_FREE(RC_PUBSYM, c, 0xc);
    return c;
}

// @ 0x10cc88f0 CPublicSym_ExternalQueryInterface  regs: riid ebx
int __fastcall CPublicSym_ExternalQueryInterface(CPublicSym* c, const COMGUID* riid, void** ppv)
{
    int i;
    for (i = 0; ifaces_CPublicSym[i].iid; i++) {
        if (!memcmp(riid, ifaces_CPublicSym[i].iid, 16)) {
            *ppv = (char*)c + ifaces_CPublicSym[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = (char*)c + 8;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// @ 0x10cc8a90 CPublicSym_XPublicSym_Release
unsigned long __stdcall CPublicSym_XPublicSym_Release(void* self)
{
    void* obj = (char*)self - 8;
    long* r = (long*)((char*)obj + 4);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CPublicSym_sdd(obj, 1);
    }
    return 0;
}
// @ 0x10cc8ac0 CPublicSym_XPublicSym_QueryInterface
HR __stdcall CPublicSym_XPublicSym_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CPublicSym_ExternalQueryInterface((void*)((char*)self - 8), riid, ppv);
}
#define PUBSYM(self)    (OBJ(CPublicSym, self, 8)->sym)

// @ 0x10cc8ae0 CPublicSym_XPublicSym_FComdat  (CPublicSym::XPublicSym::FComdat) *pf = is a COMDAT; *pc = selection type
// (2 for an any-size-associative style symbol, else the byte stored in the definition)
HR __stdcall CPublicSym_XPublicSym_FComdat(void* self, int* pf, unsigned char* pc)
{
    COM_TRY
    void* s = PUBSYM(self);
    if (AT8(s, 0x20) & 0x20) {
        *pf = 1;
        if (!(AT32(s, 0x20) & 0x20000000)) {
            *pc = AT8(AT32(s, 0xc), 0x5b);
            CheckForAbort();
            return S_OK_;
        }
        *pc = 2;
        CheckForAbort();
        return S_OK_;
    }
    *pf = 0;
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc8c30 CPublicSym_XPublicSym_ISym  (CPublicSym::XPublicSym::ISym) the symbol pointer, sign-extended to 64 bits
HR __stdcall CPublicSym_XPublicSym_ISym(void* self, long long* out)
{
    COM_TRY
    *out = (long long)(int)(unsigned)PUBSYM(self);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc8d10 CPublicSym_XPublicSym_TkFile  (CPublicSym::XPublicSym::TkFile)
HR __stdcall CPublicSym_XPublicSym_TkFile(void* self, unsigned long long* out)
{
    COM_TRY
    void* sym = PUBSYM(self);
    void* owner = (void*)AT32(sym, 8);
    ((unsigned*)out)[0] = AT32(owner, 0x2c0);
    ((unsigned*)out)[1] = AT32(owner, 0x2c4);
    CheckForAbort();
    return S_OK_;
    COM_EXCEPT
}

// @ 0x10cc8e00 CPublicSym_XPublicSym_SzName  (CPublicSym::XPublicSym::SzName) borrowed name, NUL included
HR __stdcall CPublicSym_XPublicSym_SzName(void* self, void** ppData)
{
    CLinkData* d;
    char* name;
    volatile unsigned long xc_; void* xi_;
    d = (CLinkData*)RECYC_NEW(RC_LINKDATA, 0x1c);
    if (d) {
        d->vt[0] = vt_CLinkData_XLinkDataRO;
        d->vt[1] = vt_CLinkData_XLinkDataRW;
        d->refs = 0; d->data = 0; d->owned = 0;
        *(volatile int*)&d->mode = 0;
        d->mode = 1;
        CLinkData_ExternalQueryInterface(d, &IID_ILinkDataRO, ppData);
        __try {
        name = (char*)AT32(PUBSYM(self), 4);
        d->data = (unsigned char*)name;
        d->size = (unsigned)strlen(name) + 1;
        CheckForAbort();
        return S_OK_;
        } __except (ComExceptFilter(xc_ = _exception_code(), (struct _EXCEPTION_POINTERS*)(xi_ = _exception_info()))) {
            if (xc_ != EXC_CPP_ABORT) {
                __try { IsVirtualLineNumber = 0; __assume(0); } __except (ExceptHandler_S1(xi_), 1) { }
            }
            return E_ABORT_;
        }
    }
    return E_OUTOFMEMORY_;
}

// @ 0x10cc8f60 CPublicSym_XPublicSym_SymType  (CPublicSym::XPublicSym::SymType) maps the LTCG symbol class to the
// SYM_TYPE enumeration (1 code, 2 data, 3 and 4 comdat/other, 7 default-named)
HR __stdcall CPublicSym_XPublicSym_SymType(void* self, int* out)
{
    int a, b;
    void* s;
    COM_TRY
    s = PUBSYM(self);
    LtcgGetSymType(s, &a, &b);
    switch (b) {                                // two-level table, no range check (default is unreachable)
    case 4:
        *out = 1;
        return S_OK_;
    case 14:
        switch (a) {                            // direct table on a-2: 2,4 -> 1; 3,5 -> 2
        case 2:
        case 4:
            *out = 1;
            return S_OK_;
        case 3:
        case 5:
            *out = 2;
            return S_OK_;
        default:
            __assume(0);
        }
    case 16:
        *out = 7;
        return S_OK_;
    case 0:                                     // the a-based classification
        if (a == 1) {
            if (!(AT32(s, 0x20) & 0x20000000)) {
                *out = 2;
                return S_OK_;
            }
        } else {
            if (a == 2) {
                *out = 1;
                return S_OK_;
            }
            if (!(AT32(s, 0x20) & 0x20000000)) {
                *out = 4;
                return S_OK_;
            }
        }
        *out = 3;
        return S_OK_;
    default:
        __assume(0);
    }
    COM_EXCEPT
}

// @ 0x10cc9190 CPublicSym_XPublicSym_SzNameDefaultSym  (CPublicSym::XPublicSym::SzNameDefaultSym) only for class 7
HR __stdcall CPublicSym_XPublicSym_SzNameDefaultSym(void* self, void** ppData)
{
    int kind;
    HR hr;
    CLinkData* d;
    COM_TRY
    hr = VCALL(HR (__stdcall*)(void*, int*), self, 0x1c)(self, &kind);
    if (hr < 0) return hr;
    if (kind != 7) return E_FAIL_;
    d = (CLinkData*)CLinkData_new(sizeof(CLinkData));
    if (d) {
        CLinkData_ctor(d);
        CLinkData_QI(d, ppData);
        LtcgGetSymDefaultName(d, PUBSYM(self));
        CheckForAbort();
        return S_OK_;
    }
    return E_OUTOFMEMORY_;
    COM_EXCEPT
}

// @ 0x10cc92e0 CEnumExternalFilenames_sdd  (CEnumExternalFilenames::`scalar deleting destructor') regs: c esi
void* __fastcall CEnumExternalFilenames_sdd(void* c, unsigned flags)
{
    RECYC_FREE(RC_EXTFILES, c, 0x1c);
    return c;
}

// @ 0x10cc9330 CEnumExternalFilenames_ExternalQueryInterface  regs: riid ebx
int __fastcall CEnumExternalFilenames_ExternalQueryInterface(CEnumExternalFilenames* c, const COMGUID* riid, void** ppv)
{
    int i;
    for (i = 0; ifaces_CEnumExternalFilenames[i].iid; i++) {
        if (!memcmp(riid, ifaces_CEnumExternalFilenames[i].iid, 16)) {
            *ppv = (char*)c + ifaces_CEnumExternalFilenames[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = (char*)c + 0x14;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// @ 0x10cc94d0 CEnumExternalFilenames_XEnumExternalFilenames_Release
unsigned long __stdcall CEnumExternalFilenames_XEnumExternalFilenames_Release(void* self)
{
    void* obj = (char*)self - 0x14;
    long* r = (long*)((char*)obj + 0x10);
    long c;
    if (*r != 0) {
        InterlockedDecrement(r);
        c = *r;
        if (c != 0) return c;
        CEnumExternalFilenames_sdd(obj, 1);
    }
    return 0;
}
// @ 0x10cc9500 CEnumExternalFilenames_XEnumExternalFilenames_QueryInterface
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CEnumExternalFilenames_ExternalQueryInterface((void*)((char*)self - 0x14), riid, ppv);
}
// @ 0x10cc9520 CEnumExternalFilenames_XEnumExternalFilenames2_Release
unsigned long __stdcall CEnumExternalFilenames_XEnumExternalFilenames2_Release(void* self)
{
    CEnumExternalFilenames* c = OBJ(CEnumExternalFilenames, self, 0x18);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CEnumExternalFilenames_sdd(c, 1);
    }
    return 0;
}
// @ 0x10cc9550 CEnumExternalFilenames_XEnumExternalFilenames2_QueryInterface
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames2_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CEnumExternalFilenames_ExternalQueryInterface((void*)((char*)self - 0x18), riid, ppv);
}
// @ 0x10cc9570 CEnumExternalFilenames_XEnumExternalFilenames_Next  (the old interface forwards to the "2" one, which
// returns each entry's type as well; the type goes into a scratch slot)
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames_Next(void* self, unsigned long celt, unsigned short** names, unsigned long* fetched)
{
    void* v2 = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned long, unsigned long*, unsigned short**, unsigned long*), v2, 0xc)(v2, celt, (unsigned long*)&self, names, fetched);
}

// @ 0x10cc95a0 CEnumExternalFilenames_XEnumExternalFilenames_Skip
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames_Skip(void* self, unsigned long celt)
{
    void* v2 = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, unsigned long), v2, 0x10)(v2, celt);
}

// @ 0x10cc95c0 CEnumExternalFilenames_XEnumExternalFilenames_Reset
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames_Reset(void* self)
{
    void* v2 = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*), v2, 0x14)(v2);
}

// @ 0x10cc95e0 CEnumExternalFilenames_XEnumExternalFilenames_Clone
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames_Clone(void* self, void** ppEnum)
{
    void* v2 = (char*)self + 4;
    return VCALL(HR (__stdcall*)(void*, void**), v2, 0x18)(v2, ppEnum);
}

#define EXTF(self)  OBJ(CEnumExternalFilenames, self, 0x18)

// @ 0x10cc9600 CEnumExternalFilenames_XEnumExternalFilenames2_Next  (CEnumExternalFilenames::XEnumExternalFilenames2::Next)
// The buffer holds {type dword, NUL-terminated wide string} entries; one is returned per call (BSTR copy).
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames2_Next(void* self, unsigned long celt, int* type, unsigned short** name, unsigned long* fetched)
{
    CEnumExternalFilenames* e = EXTF(self);
    unsigned short* s;
    if (!e->buf) return E_FAIL_;
    if (e->pos < e->len && celt != 0) {
        s = SysAllocString(e->buf + e->pos + 2);
        *name = s;
        if (!s) {
            *fetched = 0;
            return E_OUTOFMEMORY_;
        }
        *type = *(int*)(e->buf + e->pos);
        *fetched = 1;
        e->pos += 2;
        while (e->buf[e->pos] != 0)
            e->pos++;
        e->pos++;
        return S_OK_;
    }
    *fetched = 0;
    return S_OK_;
}

// @ 0x10cc96a0 CEnumExternalFilenames_XEnumExternalFilenames2_Skip
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames2_Skip(void* self, unsigned long celt)
{
    CEnumExternalFilenames* e = EXTF(self);
    if (!(celt > 0)) return S_OK_;
    do {
        celt--;
        if (e->pos >= e->len) return S_OK_;
        e->pos += 2;
        while (e->buf[e->pos] != 0)
            e->pos++;
        e->pos++;
    } while (celt > 0);
    return S_OK_;
}

// @ 0x10cc96f0 CEnumExternalFilenames_XEnumExternalFilenames2_Reset
HR __stdcall CEnumExternalFilenames_XEnumExternalFilenames2_Reset(void* self)
{
    EXTF(self)->pos = 0;
    return S_OK_;
}

// @ 0x10cc9700 CLinkData_ctor  (CLinkData::CLinkData) regs: c eax
void __fastcall CLinkData_ctor(CLinkData* c)
{
    {
        const void** p = c->vt;
        *p++ = vt_CLinkData_XLinkDataRO;
        *p = vt_CLinkData_XLinkDataRW;
    }
    c->refs = 0;
    c->data = 0;
    c->owned = 0;
    c->mode = 0;
}

// @ 0x10cc9720 CLinkData_QI  (CLinkData::QI) regs: c eax, ppv ecx. Makes it the read-only view and queries it.
void __fastcall CLinkData_QI(CLinkData* c, void** ppv)
{
    c->mode = 1;
    CLinkData_ExternalQueryInterface(c, &IID_ILinkDataRO, ppv);
}

// @ 0x10cc9740 CLinkData_sdd  (CLinkData::`scalar deleting destructor') regs: c esi. Frees owned data first.
void* __fastcall CLinkData_sdd(void* p, unsigned flags)
{
    CLinkData* c = (CLinkData*)p;
    if (c->owned != 0 && c->data != 0)
        free(c->data);
    RECYC_FREE(RC_LINKDATA, c, 0x1c);
    return c;
}

// @ 0x10cc97a0 CLinkData_ExternalQueryInterface  regs: riid ebx
int __fastcall CLinkData_ExternalQueryInterface(CLinkData* c, const COMGUID* riid, void** ppv)
{
    int i;
    for (i = 0; ifaces_CLinkData[i].iid; i++) {
        if (!memcmp(riid, ifaces_CLinkData[i].iid, 16)) {
            *ppv = (char*)c + ifaces_CLinkData[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = (char*)c + 0x14;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// @ 0x10cc9940 CLinkData_XLinkDataRO_Release
unsigned long __stdcall CLinkData_XLinkDataRO_Release(void* self)
{
    CLinkData* c = OBJ(CLinkData, self, 0x14);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CLinkData_sdd(c, 1);
    }
    return 0;
}
// @ 0x10cc9970 CLinkData_XLinkDataRO_QueryInterface
HR __stdcall CLinkData_XLinkDataRO_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CLinkData_ExternalQueryInterface((void*)((char*)self - 0x14), riid, ppv);
}
// @ 0x10cc9990 CLinkData_XLinkDataRO_GetDataPointer  (CLinkData::XLinkDataRO::GetDataPointer)
HR __stdcall CLinkData_XLinkDataRO_GetDataPointer(void* self, unsigned char** ppData, int* pcb)
{
    CLinkData* c = OBJ(CLinkData, self, 0x14);
    if (!c->data) return E_FAIL_;
    *ppData = c->data;
    *pcb = c->size;
    return S_OK_;
}

// 0x10cc99c0: AddRef of an interface whose refcount is two dwords before it; five classes share the body
// @ 0x10cc99c0 CCOFFSym_XCOFFSymRO_AddRef
unsigned long __stdcall CCOFFSym_XCOFFSymRO_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 8);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc99c0 CCOFF_XEnumCOFFSymRO_AddRef
unsigned long __stdcall CCOFF_XEnumCOFFSymRO_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 8);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc99c0 CEnumExternalFilenames_XEnumExternalFilenames2_AddRef
unsigned long __stdcall CEnumExternalFilenames_XEnumExternalFilenames2_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 8);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc99c0 CLinkData_XLinkDataRW_AddRef
unsigned long __stdcall CLinkData_XLinkDataRW_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 8);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc99c0 CC2_XObjHandler2_AddRef
unsigned long __stdcall CC2_XObjHandler2_AddRef(void* self)
{
    volatile long* r = (volatile long*)((char*)self - 8);
    InterlockedIncrement(r);
    return *r;
}
// @ 0x10cc99e0 CLinkData_XLinkDataRW_Release
unsigned long __stdcall CLinkData_XLinkDataRW_Release(void* self)
{
    CLinkData* c = OBJ(CLinkData, self, 0x18);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CLinkData_sdd(c, 1);
    }
    return 0;
}
// @ 0x10cc9a10 CLinkData_XLinkDataRW_QueryInterface
HR __stdcall CLinkData_XLinkDataRW_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CLinkData_ExternalQueryInterface((void*)((char*)self - 0x18), riid, ppv);
}
// @ 0x10cc9a30 CLinkData_XLinkDataRW_GetDataPointer
HR __stdcall CLinkData_XLinkDataRW_GetDataPointer(void* self, unsigned char** ppData, int* pcb)
{
    CLinkData* c = OBJ(CLinkData, self, 0x18);
    if (!c->data) return E_FAIL_;
    *ppData = c->data;
    *pcb = c->size;
    return S_OK_;
}

// @ 0x10cc9a60 CLinkError_Set  (CLinkError::Set) regs: e esi, type eax. The 14.00 build takes (type, token, text).
void __fastcall CLinkError_Set(CLinkError* e, int type, unsigned long long tk1, unsigned short* sz)
{
    e->errType = type;
    e->objtk1 = tk1;
    e->objtk2 = 0;
    SysFreeString(e->sz);
    e->sz = SysAllocString(sz);
    e->dwInfo = 0;
    e->valid = 1;
}

// @ 0x10cc9ab0 CLinkError_sdd  (CLinkError::`scalar deleting destructor') regs: c esi
void* __fastcall CLinkError_sdd(void* c, unsigned flags)
{
    RECYC_FREE(RC_LINKERROR, c, 0x30);
    return c;
}

// @ 0x10cc9af0 CLinkError_ExternalQueryInterface  regs: riid ebx
int __fastcall CLinkError_ExternalQueryInterface(CLinkError* c, const COMGUID* riid, void** ppv)
{
    int i;
    for (i = 0; ifaces_CLinkError[i].iid; i++) {
        if (!memcmp(riid, ifaces_CLinkError[i].iid, 16)) {
            *ppv = (char*)c + ifaces_CLinkError[i].off;
            InterlockedIncrement(&c->refs);
            return 1;
        }
    }
    if (!memcmp(riid, &IID_IUnknown_, 16)) {
        *ppv = (char*)c + 0x28;
        InterlockedIncrement(&c->refs);
        return 1;
    }
    *ppv = 0;
    return 0;
}

// @ 0x10cc9c90 CLinkError_XLinkError2_Release
unsigned long __stdcall CLinkError_XLinkError2_Release(void* self)
{
    CLinkError* c = OBJ(CLinkError, self, 0x28);
    if (c->refs != 0) {
        InterlockedDecrement(&c->refs);
        if (c->refs != 0) return c->refs;
        CLinkError_sdd(c, 1);
    }
    return 0;
}
// @ 0x10cc9cc0 CLinkError_XLinkError2_QueryInterface
HR __stdcall CLinkError_XLinkError2_QueryInterface(void* self, const COMGUID* riid, void** ppv)
{
    return CLinkError_ExternalQueryInterface((void*)((char*)self - 0x28), riid, ppv);
}
#define LERR(self)  OBJ(CLinkError, self, 0x28)

// @ 0x10cc9ce0 CLinkError_XLinkError2_ErrorType  (CLinkError::XLinkError2::ErrorType)
HR __stdcall CLinkError_XLinkError2_ErrorType(void* self, int* out)
{
    CLinkError* e = LERR(self);
    if (!e->valid) return E_FAIL_;
    *out = e->errType;
    return S_OK_;
}

// @ 0x10cc9d00 CLinkError_XLinkError2_Objtk1
HR __stdcall CLinkError_XLinkError2_Objtk1(void* self, unsigned long long* out)
{
    CLinkError* e = LERR(self);
    if (!e->valid) return E_FAIL_;
    *out = e->objtk1;
    return S_OK_;
}

// @ 0x10cc9d30 CLinkError_XLinkError2_Objtk2
HR __stdcall CLinkError_XLinkError2_Objtk2(void* self, unsigned long long* out)
{
    CLinkError* e = LERR(self);
    if (!e->valid) return E_FAIL_;
    *out = e->objtk2;
    return S_OK_;
}

// @ 0x10cc9d60 CLinkError_XLinkError2_Sz  (CLinkError::XLinkError2::Sz) hands out the BSTR (the caller's old one is freed)
HR __stdcall CLinkError_XLinkError2_Sz(void* self, unsigned short** out)
{
    CLinkError* e = LERR(self);
    if (!e->valid) return E_FAIL_;
    if (*out)
        SysFreeString(*out);
    *out = e->sz;
    return S_OK_;
}

// @ 0x10cc9da0 CLinkError_XLinkError2_DwInfo
HR __stdcall CLinkError_XLinkError2_DwInfo(void* self, unsigned long* out)
{
    CLinkError* e = LERR(self);
    if (!e->valid) return E_FAIL_;
    *out = e->dwInfo;
    return S_OK_;
}

// @ 0x10cc9dc0 FreeAllRecycledObjects  Frees every kept object of every class and clears the free lists.
void __fastcall FreeAllRecycledObjects(void)
{
    RECYC* r;
    for (r = ComRecycle; (int)r < (int)(ComRecycle + RC_COUNT); r++) {
        int i;
        for (i = 0; i < r->n; i++)
            free(r->slot[i]);
    }
    memset(ComRecycle, 0, sizeof(ComRecycle));
}
