// c2.dll ltcg.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\ltcg.obj, source P2\ltcg.c): the LTCG front end. Turns the
// IL object files the linker hands c2 into MODULEs (section by section: .cil$xx), maps their IL into memory under a
// 512 MB budget (OBJMAPLIST/FILEMAPLIST, LRU), answers the linker's callbacks (symbols, directives, COFF symbol
// enumeration, order list) and writes IL objects back out (LtcgCilToObj/CilToObj/CilWriteFlags).
// First draft (see ltcg.md): functions in original address order, each with its VA.
#include "c2.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <io.h>
#include <errno.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003 4048 4100 4127 4115)
#define ICE_FILE C2_SRCDIR L"ltcg.c"

// raw field access (SSR / MODULE fields not named yet)   [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))

// types.h's tagOBJMAPLIST has no field at 0x08, but the original layout has mapped[] at 0x0c
// (see LtcgNewObj: it stores -1 at 0xac, not 0xa8). Use a corrected copy for field access here.
typedef struct tagOBJMAPX {
    struct tagOBJMAPX* next;        // 0x00
    struct tagOBJMAPX* prev;        // 0x04
    void* f08;                      // 0x08
    char* mapped[8];                // 0x0c
    char* base[8];                  // 0x2c
    unsigned size[8];               // 0x4c
    unsigned offset[8];             // 0x6c
    unsigned viewSize[8];           // 0x8c
    int index[8];                   // 0xac
    void* file;                     // 0xcc
} OBJMAPX;

// COFF emit of raw bytes with the running checksum (coffemit.c's IfilePutBytes sequence, inlined by LTCG)
static __forceinline void CilEmit(const void* p, unsigned n)
{
    if (RecordChecksum != 0) {
        if (RecordChecksum != 1) {
            Nerrors++;
            fatal(1, C2_SRCDIR L"coffemit.c", 0x711);
        }
        if (CurrentVirtSect != 0)
            AT32(CurrentVirtSect, 0x1c) = (unsigned)SigForPbCb(p, n, AT32(CurrentVirtSect, 0x1c));
    }
    IfilePutNbytes((const char*)p, n);
}

// narrow a wide string to UTF-8 into a malloc'd buffer of at most 0x31e bytes, as LtcgCilToObj does per argument
static __forceinline char* WideToUtf8Dup(const wchar_t* w)
{
    _cpinfo ci;
    unsigned n;
    char* mb;
    const wchar_t* p;
    GetCPInfo(0xfde9, &ci);
    for (p = w; *p; p++) ;
    n = (unsigned)(p - w) * ci.MaxCharSize + 1;
    if ((int)n >= 0x31e) n = 0x31e;
    mb = (char*)malloc(n);
    if (mb == 0) fatal(2);
    WideCharToMultiByte(0xfde9, 0, w, -1, mb, n, 0, 0);
    return mb;
}

/* ---- functions ---------------------------------------------------------------------------------------------------- */

// 0x10b8b4d0
void __fastcall LtcgCilToObj(int argc, unsigned short** argv)
{
    char** mb;
    int pchSize;
    void* pchName;
    ILMAP il;
    unsigned char hdr[0x60];
    int i;
    FILE* f;
    void* seg;
    unsigned char b;

    mb = (char**)malloc(argc * 4);
    if (mb == 0) fatal(2);
    pchSize = 0;
    pchName = 0;
    ECoff = 0;
    ilmap_open(L"gl", Basename, &il);
    PIlPtr = &il;
    read_gloil_header();
    if (MainMod.flags454 & 0x100) {
        int j;
        unsigned short* p;
        int n;
        int s = PIlPtr->base + SsrTrailerOffset;
        PIlPtr->cur = (u8*)s;
        readsym(0, 1);
        PIlPtr = ModGetPchData((MODULE*)&MainMod);
        PIlPtr->cur = (u8*)PIlPtr->base;
        for (j = 0; j < 0x60; j++)
            hdr[j] = *PIlPtr->cur++;
        pchSize = AT32(hdr, 0x28) + AT32(hdr, 0x34) + AT32(hdr, 0x30) + AT32(hdr, 0x40);
        p = *(unsigned short**)((char*)DAT_10d1265c + 0x14);
        n = (int)((wcslen((wchar_t*)p)) * 2 + 2);
        pchName = p2malloc(n);
        memcpy(pchName, p, n);
        ModReleasePchs();
    }
    if (il.aux != 0)
        UnmapViewOfFile((const void*)il.base);
    il.cur = 0; il.base = 0; il.aux = 0;
    for (i = 0; i < argc; i++) {
        const wchar_t* w = (const wchar_t*)argv[i];
        wchar_t full[0x105];
        wchar_t fo[3];
        if (w[1] == L'F' && w[2] == L'o') {         // "-Fo<file>" -> "-Fo" + the full path
            _wfullpath(full, w + 3, 0x104);
            fo[0] = L'-'; fo[1] = L'F'; fo[2] = L'o';
            w = fo;
        }
        mb[i] = WideToUtf8Dup(w);
    }
    obj_start();
    coff_directive("-compiler:", mb[0], 0, 0);
    CilWriteFlags(argc, mb);
    for (i = 0; i < argc; i++)
        free(mb[i]);
    f = il_file(L"gl", Basename, 0);
    CilToObj(f, "gl", 0);
    fclose(f);
    f = il_file(L"in", Basename, 0);
    seg = CilToObj(f, "in", 0);
    fclose(f);
    b = 0xf;
    CilEmit(&b, 1);
    AT32(seg, 0x18)++;
    f = il_file(L"ex", Basename, 0);
    CilToObj(f, "ex", 0);
    fclose(f);
    f = il_file(L"sy", Basename, 0);
    CilToObj(f, "sy", 0);
    fclose(f);
    CilMdSeg = 0;
    if (IsCorModule != 0) {
        f = il_file(L"md", Basename, 0);
        CilMdSeg = CilToObj(f, "md", 0);
        fclose(f);
    }
    if (MainMod.flags44c & 0x2000) {
        f = il_file(L"db", Basename, 0);
        seg = CilToObj(f, "db", 0);
        fclose(f);
        b = 0xf;
        CilEmit(&b, 1);
        AT32(seg, 0x18)++;
    }
    if (MainMod.flags454 & 0x100) {
        f = il_file(L"", pchName, 0);
        CilToObj(f, "pch", pchSize);
        fclose(f);
        ModReleasePchs();
        free(pchName);
    }
}

// 0x10b8b9d0
__declspec(noinline) void __fastcall LtcgWriteCilObjHeader(FILE* f, unsigned a, unsigned b)
{
    if (CilMdSeg != 0) {
        void** slot = (void**)BtreeFindHelp(AT32(CilMdSeg, 0x4f), PhysSectTab);
        UtcCOMWriteCilObjHeader(Obj, a, b, AT32(CilMdSeg, 0x18), AT32(*slot, 0x20));
        return;
    }
    UtcCOMWriteCilObjHeader(Obj, a, b, 0, 0);
}

// 0x10b8ba30 (name = the ".cil$<name>" suffix, size 0 = copy to end of file)
void* __fastcall CilToObj(FILE* f, char* name, unsigned long size)
{
    char buf[0x400];
    char err[0x400];
    char* segname;
    char* seg;
    int key;
    size_t n;
    unsigned left;
    segname = pstrconcatdup(".cil$", name, 4);
    key = Key;
    if (key == 0) fatal(0x37);
    Key = key + 1;
    seg = (char*)newseg(segname, "ILFILE", key, 4);
    AT8(seg, 0x4c) = 0;
    ATP(seg, 0xc) = NogroupRec;
    AT8(seg, 0x4b) = 0;
    AT32(seg, 0x43) = 1;
    coff_setsection(seg);
    left = size == 0 ? 0xffffffff : size;
    do {
        unsigned cnt = left < 0x400 ? left : 0x400;
        n = fread(buf, 1, cnt, f);
        if (n != 0)
            CilEmit(buf, n);
        AT32(seg, 0x18) += n;
        left -= n;
    } while (n == 0x400 && left != 0);
    strerror_s(err, 0x400, *_errno());
    return seg;
}

// the class of one command-line argument for CilWriteFlags: 0 keep, 1 "-f" (the next argument is a path), 2 drop it,
// 3 drop it and the next argument ("-il" <x>)
static int CilArgClass(const char* a)
{
    if (*a == '-' && (a[1] != 'f' || a[2] != '\0')) {
        if (a[1] != 'i' || a[2] != 'l') {
            if (a[1] == 'l' && a[2] == 't' && a[3] == 'c')
                return 2;
            return 0;
        }
        return 3 - (a[3] != '\0') == 3 ? 3 : 2;
    }
    return 0;
}

// 0x10b8bb80
void __fastcall CilWriteFlags(unsigned int argc, char** argv)
{
    unsigned i;
    int count;
    char* seg;
    int key = Key;
    if (key == 0) fatal(0x37);
    Key = key + 1;
    seg = (char*)newseg(".cil$fg", "ILFILE", key, 4);
    AT8(seg, 0x4c) = 0;
    ATP(seg, 0xc) = NogroupRec;
    AT8(seg, 0x4b) = 0;
    AT32(seg, 0x43) = 1;
    coff_setsection(seg);
    count = 0;
    for (i = 1; i < argc; ) {
        int c = CilArgClass(argv[i]);
        if (c == 3) { i += 2; continue; }
        if (c == 2) { i += 1; continue; }
        count++;
        i++;
    }
    CoffWriteLong(count);
    for (i = 1; i < argc; ) {
        char* a = argv[i];
        int c = CilArgClass(a);
        switch (c) {
        case 0:
            CilEmit(a, (unsigned)strlen(a) + 1);
            i++;
            break;
        case 1: {
            char full[0x104];
            char* p;
            CilEmit(a, (unsigned)strlen(a) + 1);
            i++;
            if (i == argc) break;
            p = _fullpath(full, argv[i], 0x104);
            if (p == 0) p = argv[i];
            if (RecordChecksum)
                CoffUpdateChecksum((unsigned)strlen(p) + 1, p);
            IfilePutNbytes(p, (unsigned)strlen(p) + 1);
            i++;
            break;
        }
        case 2:
            i += 1;
            break;
        case 3:
            i += 2;
            break;
        }
    }
}

// 0x10b8be20
void* __fastcall LtcgProcessIlObj(unsigned short* name, unsigned long a, unsigned long b, unsigned __int64 id)
{
    MODULE* m;
    int fd;
    if (HandlingControlC != 0)
        OKToHandleCtrlC();
    m = ModNew(name, 1);
    Module = m;
    AT32(m, 0x2c0) = (unsigned)id;
    AT32(m, 0x2c4) = (unsigned)(id >> 32);
    if (P2IsCOM == 0) {
        fd = -1;
        if (_wsopen_s(&fd, (const wchar_t*)name, 0, 0x40, 0) != 0)
            return 0;
        _filelength(fd);
        _close(fd);
        m = Module;
    }
    AT32(m, 0x444) |= 2;
    IltcgInit(name, a, b);
    if (PogoMasterFlag == 2)
        PogoModuleInit(Module, 0);
    m = Module;
    AT32(ATP(m, 0x24c), 8) = AT32(m, 8);
    LastWarnEntry = 0;
    if (AT8(m, 0x454) & 0x80)
        CoffOpenMetaData();
    LtcgReadGlobals(m);
    if (Fcvtcil == 0 && (AT32(Module, 0x44c) & 0x20000) != 0 && (AT8(Module, 0x454) & 0x80) == 0 &&
        ModuleGeneratesCode != 0 && OpenedWmain234 == 0) {
        SSR* s = libentry("", 1, 0);        // [I] the name string was not read
        AT32(s, 0x20) |= 0x2000;
        OpenedWmain234 = 1;
    }
    PogoEmitWarnings();
    return Module;
}

// 0x10b8bf70
void* __fastcall LtcgProcessMSIlExe(unsigned short* name, unsigned long a, unsigned long b, unsigned __int64 id,
                                    unsigned short flag)
{
    MODULE* m;
    void** tail;
    void** p;
    void* node;
    m = ModNew(name, 1);
    AT32(m, 0x444) |= 2;
    Module = m;
    AT32(m, 0x2c0) = (unsigned)id;
    AT32(m, 0x2c4) = (unsigned)(id >> 32);
    ModSetModuleFlags(m);
    AT32(m, 0x444) |= 4;
    AT32(m, 0x454) |= 0xc0;
    AT32(m, 0x44c) &= 0xfffbffff;
    MSILLowered = 1;
    AT32(m, 8) = AT32(m, 4);
    build_Text_seg();
    build_Symbols_seg();
    if (AT32(Module, 0x44c) & 0x2000)
        build_Types_seg();
    {
        void* info = 0;
        MSILInit((MODULE*)name, 0, &info, 0);
        if (info != 0) {
            const char* entry = (const char*)ATP(info, 4);   // -entry: symbol name from MSILInit
            if (strlen(entry) + 7 > 0x101f) {
                Nerrors++;
                fatal(1, ICE_FILE, 0x2f6);
            }
            strcpy_s(Tmp_bufname, 0x1020, "-entry:");
            strcat_s(Tmp_bufname, 0x1020, entry);
            add_comment(10, (const char*)Tmp_bufname);
        }
    }
    tail = (void**)&Comment_list;
    for (p = (void**)Comment_list; p != 0; p = (void**)*p)
        tail = p;
    node = getmem(0, 0xc);
    *tail = node;
    AT32(node, 4) = 4;
    ATP(*tail, 8) = "mscoree.lib";
    return Module;
}

// 0x10b8c0c0 regs: m on the stack
tagOBJMAPLIST* __fastcall LtcgNewObj(MODULE* m)
{
    int i;
    tagOBJMAPLIST* head;
    MODULE* mm = Module;            // the argument is unused: c2 reads the Module global
    OBJMAPX* o = (OBJMAPX*)getmem(4, 0xd0);
    for (i = 0; i < 8; i++)
        o->index[i] = -1;
    for (i = 0; i < 8; i++) {
        o->base[i] = 0;
        o->mapped[i] = 0;
    }
    head = ObjMapList;
    o->next = (OBJMAPX*)head;
    o->prev = 0;
    if (head != 0) {
        ((OBJMAPX*)head)->prev = o;
        ObjMapList = (tagOBJMAPLIST*)o;
        ATP(mm, 0x24c) = o;
        o->file = (tagFILEMAPLIST*)ATP(mm, 0x248);
        return (tagOBJMAPLIST*)o;
    }
    ObjMapList = (tagOBJMAPLIST*)o;
    ATP(mm, 0x24c) = o;
    ObjMapListEnd = (tagOBJMAPLIST*)o;
    o->file = (tagFILEMAPLIST*)ATP(mm, 0x248);
    return (tagOBJMAPLIST*)o;
}

// 0x10b8c180 regs: name eax(?), data/size on the stack
void __fastcall LtcgProcessSection(char* name, unsigned char* data, unsigned int size)
{
    MODULE* m = Module;
    ILMAP il;
    char buf[0x802];
    if (strncmp(".cil$", name, 5) == 0) {
        switch (name[5]) {      // the letter after ".cil$" picks the case (byte table at 0x10b8c38c)
        case 'd':               // case 0: .cil$db  (MODULE.il[IL_DB])
            AT32(m, 0x280) = (unsigned)data; AT32(m, 0x284) = (unsigned)data; AT32(m, 0x288) = size;
            break;
        case 'e':               // case 1: .cil$ex  (il[IL_EX])
            AT32(m, 0x268) = (unsigned)data; AT32(m, 0x26c) = (unsigned)data; AT32(m, 0x270) = size;
            break;
        case 'f': {             // case 2: .cil$fg (the compiler switches)
            int i;
            il.cur = data; il.base = data; il.aux = size;
            PIlPtr = &il;
            Argc = long_read() + 1;
            Argv = (unsigned short**)getmem(4, Argc * 4);
            Argv[0] = 0;
            for (i = 1; i < Argc; i++) {
                unsigned short w[0x401];
                int n;
                void* copy;
                zswread(w, 0x400);
                n = (int)(wcslen((wchar_t*)w) * 2 + 2);
                copy = getmem(4, n);
                memcpy(copy, w, n);
                Argv[i] = (unsigned short*)copy;
            }
            MscProcessSwitches();
            ModSetModuleFlags(Module);
            build_Text_seg();
            build_Symbols_seg();
            if (AT32(Module, 0x44c) & 0x2000)
                build_Types_seg();
            break;
        }
        case 'g':               // case 3: .cil$gl  (il[IL_GL]); the global IL is read right away
            AT32(m, 0x250) = (unsigned)data; AT32(m, 0x254) = (unsigned)data; AT32(m, 0x258) = size;
            PIlPtr = ModGetILMap(&il, ATP(m, 0x248), ATP(m, 0x24c), 0);
            read_gloil_header();
            break;
        case 'i':               // case 4: .cil$in  (il[IL_IN])
            AT32(m, 0x274) = (unsigned)data; AT32(m, 0x278) = (unsigned)data; AT32(m, 0x27c) = size;
            break;
        case 'm':               // case 5: .cil$md  (il[IL_MD])
            AT32(m, 0x28c) = (unsigned)data; AT32(m, 0x290) = (unsigned)data; AT32(m, 0x294) = size;
            break;
        case 'p':               // case 6: .cil$pch (il[IL_F]); flags444 |= 0x40
            AT32(m, 0x444) |= 0x40;
            AT32(m, 0x298) = (unsigned)data; AT32(m, 0x29c) = (unsigned)data; AT32(m, 0x2a0) = size;
            break;
        case 's':               // case 7: .cil$sy  (il[IL_SY])
            AT32(m, 0x25c) = (unsigned)data; AT32(m, 0x260) = (unsigned)data; AT32(m, 0x264) = size;
            break;
        }
    } else if (memcmp(name, ".drectve", 9) != 0) {
        Nerrors++;
        fatal(1, ICE_FILE, 0x395);
    }
}

// 0x10b8c400
unsigned __int64 __fastcall LtcgInlClassify(void)
{
    unsigned __int64 acc = 0;
    void* e;
    CilInlLo = 0;
    CilInlHi = 0;
    for (e = Eentry_list; e != 0; e = ATP(e, 0x80)) {
        if (AT8(e, 0x50) & 0x20) {
            acc += AT16(e, 0x54);
            CilInlLo = (unsigned)acc;
            CilInlHi = (unsigned)(acc >> 32);
        }
    }
    return acc;
}

// 0x10b8c450 regs: severity code esi(?), message on the stack
void __fastcall LtcgReportMessage(int code, unsigned short* msg)
{
    unsigned __int64 tk = Module == 0 ? 0 : *(unsigned __int64*)((char*)Module + 0x2c0);
    if (code == 1000)
        UtcCOMReportError(5, tk, 0, msg, 0);
    else if (code == 2000)
        UtcCOMReportError(4, tk, 0, msg, 0);
    else if (code != 4000)
        UtcCOMReportError(2, tk, 0, msg, 0);
    else
        UtcCOMReportError(3, tk, 0, msg, 0);
}

// 0x10b8c4c0 regs: s eax
void __fastcall LtcgMarkExtRef_OneSym(SSR* s)
{
    for (;;) {
        unsigned char cls = AT8(s, 0x30);
        if (cls - 1 != 0 && (AT32(s, 0x37) & 0x4000) == 0)
            return;
        AT32(s, 0x37) |= 0x1000;
        if (cls == 1 && (AT32(s, 0x37) & 0x1e0) == 0x40)
            break;
        AT32(s, 0x20) |= 0x2000;
        if (cls != 1)
            return;
        if ((AT8(s, 0x3b) & 0x80) == 0)
            return;
        s = (SSR*)ATP(s, 0x43);
        if (s == 0)
            return;
    }
}

// 0x10b8c510 regs: n eax, list edi (8-byte entries, [0] = SSR*)
void __fastcall LtcgMarkExtRefSyms(unsigned __int64* list, int n)
{
    unsigned __int64* p = list - 1;
    SSR* r;
    while (n != 0) {
        SSR* s = (SSR*)(unsigned)p[n];
        char cls = AT8(s, 0x30);
        n--;
        r = s;
        if (cls == 1 || cls == 4) {
            unsigned attr = AT32(s, 0x37);
            unsigned flag = (cls == 4) ? ((attr >> 0x15) & 1) : ((attr >> 0x17) & 1);
            if (flag)
                r = ModFindL2GlobDefSymByName((char*)ATP(s, 4));
        }
        LtcgMarkExtRef_OneSym(r);
    }
}

// 0x10b8c560 regs: first eax (non-zero = start a new enumeration of that module)
SSR* __fastcall LtcgGetNextSym(MODULE* first)
{
    SSR* s;
    if (first != 0) {
        ModForeachSsr(first);
        CurModForSym = first;
        return 0;
    }
    s = ModForeachSsr(0);
    for (; s != 0; s = ModForeachSsr(0)) {
        unsigned typ = AT8(s, 0x30);
        if (typ - 1 == 0) {
            unsigned attr = AT32(s, 0x37);
            unsigned k;
            if (attr & 0x800) continue;
            k = (attr >> 5) & 0xf;
            if (k == 1 || k == 3) {
                unsigned fl = AT32(s, 0x20);
                if ((fl & 0x60) != 0x20) {
                    if ((fl & 0x200000) == 0 || (fl & 0x1000000) == 0) {
                        ATP(s, 0x14) = 0;
                        return s;
                    }
                    continue;
                }
            } else if (k != 2) {
                continue;
            }
            if ((AT8(CurModForSym, 0x444) & 4) == 0) {
                if ((AT8(s, 0x32) & 4) == 0) {
                    if ((AT32(s, 0x20) & 0x1000000) == 0 || (AT32(s, 0x20) & 0x200000) == 0)
                        SsrFree(s);
                } else {
                    ATP(s, 0x14) = 0;
                    if (k != 4)
                        return s;
                }
            }
        } else if (typ - 4 == 0) {
            unsigned attr = AT32(s, 0x37);
            unsigned k = (attr >> 5) & 0xf;
            switch (k) {
            case 3:
            case 5:
                if ((((attr & 0x4000) == 0 || (AT8(s, 0x50) & 0x20) != 0 || (AT8(CurModForSym, 0x444) & 4) != 0)) &&
                    ((attr & 0x8000) == 0 || (AT8(s, 0x32) & 4) != 0)) {
                    ATP(s, 0x14) = 0;
                    if (k == 5)
                        return s;
                } else {
                    SsrFree(s);
                }
                break;
            case 2:
            case 4:
                if ((attr & 0x800) == 0 && (AT8(CurModForSym, 0x444) & 4) == 0) {
                    if ((AT8(s, 0x32) & 4) == 0) {
                        if (s != WvmSsrCallUnwindDtor && s != WvmSsrCallUnwindVecDtor && s != WvmSsrCallUnwindDelDtor)
                            SsrFree(s);
                    } else {
                        void* r = ATP(s, 0x4c);
                        if (((AT32(s, 0x20) & 0x200000) == 0 ||
                             (r != 0 && AT8(r, 0x14) == 6 && (AT32(r, 0x10) & 0xff000000) != 0x2b000000)) &&
                            (ATP(s, 0x14) = 0, k == 4))
                            return s;
                    }
                }
                break;
            }
        }
    }
    return 0;
}

// 0x10b8c740 regs: s eax, out ebx
void __fastcall LtcgGetSymDefaultName(SSR* s, void* out)
{
    MODULE* m = (MODULE*)ATP(s, 8);
    int key = AT32(s, 0x50);
    SSR* r;
    char* name;
    Module = m;
    r = symlookglobal(key, m);
    if (r == 0) {
        if (Ltcg == 0 || (key != 0 && (Entry == 0 || ATP(Entry, 8) == m)))
            r = symlooklocal(key, 0, m);
        else
            r = 0;
    }
    name = (char*)ATP(r, 4);
    {
        unsigned len = (unsigned)strlen(name) + 1;
        ((char**)out)[0] = name;
        ((unsigned*)out)[1] = len;
    }
}

// 0x10b8c7a0 regs: s on the stack, out2 esi
void __fastcall LtcgGetSymType(SSR* s, int* kind, int* storage)
{
    unsigned t = AT8(s, 0x30);
    if (t == 4) {
        if (AT32(s, 0x37) & 0x4000)
            t = 0xe;
        else if (AT32(s, 0x37) & 0x8000)
            t = 0x10;
    } else if (t == 1 && (AT32(s, 0x37) & 0x40000)) {
        t = 2;
    }
    *kind = t;
    if (AT8(s, 0x30) - 1 != 0)
        *storage = (AT32(s, 0x37) >> 5) & 0xf;
    else
        *storage = (AT32(s, 0x37) >> 5) & 0xf;
}

// 0x10b8c810
void __fastcall LtcgCleanupPreviousModule(void)
{
    LtcgWarnAboutDifferentSizeSymbols();
    LtcgDifferentSizeSymbolList = 0;
    ModResetSsrList();
    ModResetReplacedSymtab();
    freememInl(16);                         // the module-scope heap (kind 16 pool + its bit-vector free lists)
}

// 0x10b8c870 regs: m on the stack
#pragma inline_depth(0)
void __fastcall LtcgReadGlobals(MODULE* m)
{
    PIlPtr = ModGetILMap(&Module->il[0], ATP(Module, 0x248), ATP(Module, 0x24c), 0);
    LtcgCleanupPreviousModule();
    ModuleGeneratesCode = 0;
    if ((AT8(Module, 0x444) & 4) == 0) {
        getsym(0);
        ModTransitiveReferenceClosure();
    }
}
#pragma inline_depth()

// 0x10b8c8c0 regs: m eax, out on the stack
// Keep a C body with named globals: LTCG sees the DirectivesLen/Buf accesses, so the
// inlined LtcgWriteMbyte's register allocation stays exact. obj_ltcg_comments takes
// its flag on the stack in the original, so call it through a __stdcall pointer.
void __fastcall LtcgGetDirectives(void* a, void* out)
{
    int* o = (int*)out;
    SSR* s;
    void** tail;
    void** p;
    void* node;
    Module = (MODULE*)a;
    obj_add_comments();
    LtcgGetNextSym((MODULE*)a);
    s = LtcgGetNextSym(0);
    while (s != 0) {
        if (ATP(s, 8) == Module) {
            switch (AT8(s, 0x30)) {
            case 1:
                if (AT32(s, 0x37) & 0x200) {
                    tail = (void**)&Comment_list;
                    for (p = (void**)Comment_list; p != 0; p = (void**)*p)
                        tail = p;
                    node = getmem(0, 0xc);
                    *tail = node;
                    AT32(node, 4) = 0xc;
                    ATP(*tail, 8) = s;
                }
                break;
            case 4:
                if (AT32(s, 0x37) & 0x200) {
                    tail = (void**)&Comment_list;
                    for (p = (void**)Comment_list; p != 0; p = (void**)*p)
                        tail = p;
                    node = getmem(0, 0xc);
                    *tail = node;
                    AT32(node, 4) = 0xb;
                    ATP(*tail, 8) = s;
                }
                break;
            }
        }
        s = LtcgGetNextSym(0);
    }
    DirectivesLen = 0;
    DirectivesWrite = 0;
    obj_ltcg_comments(0);          // measuring pass
    DirectivesAreUTF8 = 0;
    o[1] = DirectivesLen + 1;
    o[2] = 1;
    {
        unsigned short* db = (unsigned short*)p2malloc(DirectivesLen + 1);
        o[0] = (int)db;
        DirectivesBuf = db;
    }
    DirectivesLen = 0;
    DirectivesWrite = 1;
    obj_ltcg_comments(1);          // writing pass
    if (DirectivesWrite != 0)
        ((char*)DirectivesBuf)[DirectivesLen] = *(const char*)"";
    DirectivesLen++;
}
// 0x10b8ca20 regs: prefix eax, name/extra/quote on the stack
#pragma inline_depth(0)
void __fastcall LtcgDirective(const char* prefix, char* name, const char* extra, int quote)
{
    int writing;
    unsigned short* buf;
    {
        const char* e = "/EXPORT:";
        int k = 0;
        while (k < 9 && prefix[k] == e[k]) k++;
        if (k == 9 && IsMSILSymbol(name))
            return;
    }
    {
        const char* e = "/EXPORT:";
        int k = 0;
        while (k < 9 && prefix[k] == e[k]) k++;
        if (k == 9 && strstr(name, "__t2m@") == name)
            name += 6;
    }
    LtcgWriteMbyte(prefix, (int)strlen(prefix) + 1 - 1);
    writing = DirectivesWrite;
    buf = DirectivesBuf;
    if (writing != 0 && DirectivesAreUTF8 == 0) {
        const unsigned char* q;
        int hi = 0;
        for (q = (const unsigned char*)prefix; *q; q++) if (*q >= 0x80) { hi = 1; break; }
        if (!hi)
            for (q = (const unsigned char*)name; *q; q++) if (*q >= 0x80) { hi = 1; break; }
        if (!hi && extra != 0 && UncStrIsUTF8(extra))
            hi = 1;
        if (hi) {
            unsigned char bom[3];
            unsigned short w;
            unsigned char c;
            bom[0] = 0xef; bom[1] = 0xbb; bom[2] = 0xbf;
            w = *(unsigned short*)bom;
            c = bom[2];
            *buf = w;
            DirectivesAreUTF8 = 1;
            ((unsigned char*)buf)[2] = c;
        }
    }
    if (quote != 0) {
        if (writing != 0) ((char*)buf)[DirectivesLen] = '"';
        DirectivesLen++;
        LtcgWriteMbyte(name, (int)strlen(name));
        if (writing == 0) {
            DirectivesLen++;
        } else {
            ((char*)buf)[DirectivesLen] = '"';
            DirectivesLen++;
        }
    } else {
        LtcgWriteMbyte(name, (int)strlen(name));
    }
    if (extra != 0)
        LtcgWriteMbyte(extra, (int)strlen(extra));
    if (writing != 0) {
        ((char*)buf)[DirectivesLen] = ' ';
        DirectivesLen++;
        return;
    }
    DirectivesLen++;
}
#pragma inline_depth()

// 0x10b8cbf0 regs: n eax, p ecx(?)
void __fastcall LtcgWriteMbyte(const char* p, int n)
{
    if (DirectivesWrite != 0) {
        if (n != 0) {
            char* buf = (char*)DirectivesBuf;
            do {
                n--;
                buf[DirectivesLen] = *p;
                DirectivesLen++;
                p++;
            } while (n != 0);
        }
    } else {
        DirectivesLen += n;
    }
}

// 0x10b8cc40 regs: out edi
void __fastcall LtcgGetExternalFilenames(void* out)
{
    unsigned* o = (unsigned*)out;
    int n = ModEnumerateExternalFilenames(0, 0);
    void* buf;
    o[1] = 1;
    o[2] = n;
    buf = malloc(n * 2);
    if (buf == 0) fatal(2);
    o[0] = (unsigned)buf;
    ModEnumerateExternalFilenames((unsigned short*)buf, n);
}

// 0x10b8cc90 regs: out eax
void __fastcall LtcgGetOrderList(void* out)
{
    unsigned* o = (unsigned*)out;
    void* e;
    unsigned* p;
    int n = 0;
    if (PogoMasterFlag == 2) {
        n = PogoCgGenerateLTCGOrderList();
    } else {
        CgReverseOrderList();
        for (e = EntryOrderList; e != 0; e = ATP(e, 0x18)) {
            void* s = ATP(e, 4);
            if ((AT8(s, 0x32) & 1) && (AT8(s, 0x50) & 2))
                n++;
        }
    }
    o[2] = 1;
    o[1] = n * 0xc;
    o[0] = (unsigned)p2malloc(n * 0xc);
    p = (unsigned*)o[0];
    _ReadWriteBarrier();
    for (e = EntryOrderList; e != 0; e = ATP(e, 0x18)) {
        void* s = ATP(e, 4);
        if ((AT8(s, 0x32) & 1) && (AT8(s, 0x50) & 2)) {
            void* m = ATP(s, 8);
            p[0] = AT32(m, 0x2c0);
            p[1] = AT32(m, 0x2c4);
            p += 2;
            *p++ = AT32(ATP(s, 0xc), 0x4f);
        }
    }
}

// 0x10b8cd30 regs: idx eax, out on the stack
void* __fastcall LtcgGetNextCOFFSym(unsigned long* isym, unsigned int after)
{
    if (after == 0)
        return CoffGetSym((unsigned*)&CoffSymCursor, (unsigned*)isym);
    if (isym == 0) {
        CoffSymCursor = 0;
        return 0;
    }
    after = *isym + 1;
    return CoffGetSym(&after, (unsigned*)isym);
}

// 0x10b8cd70 regs: name ecx(?), out edi
void __fastcall LtcgGetCOFFSymName(void* name, void* out)
{
    unsigned* o = (unsigned*)out;
    char* slot;
    int n = CoffGetSymName(name, &slot);
    if (n > 0) {
        o[0] = (unsigned)slot;
        o[1] = n;
        return;
    }
    n = -n;
    o[2] = 1;
    o[1] = n;
    slot = (char*)p2malloc(n);
    o[0] = (unsigned)slot;
    CoffCopySymName(name, slot, n);
}

// 0x10b8cdb0 regs: idx eax
void* __fastcall LtcgGetNextCOFFAuxSym(unsigned long idx)
{
    if (idx != (unsigned long)-1) {
        void** slot;
        CoffGetNextAuxSym_lastIndex = 0xffffffff;
        slot = (void**)BtreeFindHelp(idx, SymTree);
        if (**(int**)slot != 2)
            idx++;
        CoffAuxSymIndex = idx;
        return 0;
    }
    return CoffGetNextAuxSym(&CoffAuxSymIndex);
}

// 0x10b8ce00 regs: sym ebx, out edi
int __fastcall LtcgGetCOFFFileName(void* sym, void* out)
{
    int* s = (int*)sym;
    unsigned* o = (unsigned*)out;
    if (*s == 1) {
        const char* name;
        unsigned n;
        char* buf;
        name = *(const char**)s[3];
        n = (unsigned)strlen(name);
        n = n + 1;
        o[2] = 1;
        o[1] = n;
        buf = (char*)p2malloc(n);
        o[0] = (unsigned)buf;
        strcpy_s(buf, n, *(const char**)s[3]);
        return 1;
    }
    return 0;
}

// 0x10b8ce50 regs: out esi, contrib edi
void __fastcall LtcgGetContribContentsRW(void* contrib, void* out)
{
    unsigned* o = (unsigned*)out;
    void* c = ATP(contrib, 0xc);
    int extra = (ATP(c, 0x34) == 0) ? 0 : AT32(ATP(c, 0x34), 4);
    void* buf;
    unsigned total = AT32(c, 8) + AT32(c, 4);
    o[2] = 1;
    o[1] = total + extra;
    buf = p2malloc(o[1]);
    o[0] = (unsigned)buf;
    IfileCopy((IFILE*)ATP(contrib, 0xc), buf, (unsigned)ATP(contrib, 0xc));
}

// 0x10b8ce90 regs: name ecx(?), size ptr/pch flag on the stack
void* __fastcall LtcgMapFile(unsigned short* name, unsigned int* sizeOut, int pch)
{
    tagFILEMAPLIST* f;
    for (f = FileMapList; f != 0; f = f->next) {
        if (wcscmp((const wchar_t*)f->name, (const wchar_t*)name) == 0) {
            // found: promote to the front
            unsigned sz;
            MODULE* m;
            if (f->prev != 0) {
                f->prev->next = f->next;
                if (f->next == 0) {
                    FileMapListEnd = FileMapListEnd->prev;
                    FileMapListEnd->next = 0;
                } else {
                    f->next->prev = f->prev;
                }
                f->next = FileMapList;
                f->prev = 0;
                FileMapList->prev = f;
                FileMapList = f;
            }
            m = Module;
            *sizeOut = f->size;
            if (pch == 0)
                ATP(m, 0x248) = f;
            if (f->mapped == 0) {
                unsigned rem;
                LtcgCachePolicy(f->size, 1);
                f->mapped = FMapFile(name, &sz, 0, 0);
                rem = sz % AllocationGranularity;
                if (rem != 0) sz = (AllocationGranularity - rem) + sz;
                mappedILSize += sz;
                f->id = mapCtr;
                mapCtr++;
                m = Module;
            }
            if (pch == 0) {
                AT32(m, 0x244) = (int)(f->id << 8) >> 8;
                ATP(m, 0x240) = f->mapped;
            }
            return f->mapped;
        }
    }
    {
        unsigned sz;
        void* view = FMapFile(name, &sz, 0, 0);
        unsigned rem;
        tagFILEMAPLIST* n;
        int len;
        void* copy;
        MODULE* m;
        LtcgCachePolicy(sz, 0);
        n = (tagFILEMAPLIST*)p2malloc(0x18);
        len = (int)(wcslen((const wchar_t*)name) * 2 + 2);
        copy = p2malloc(len);
        memcpy(copy, name, len);
        n->name = (unsigned short*)copy;
        m = Module;
        n->mapped = view;
        if (pch == 0) {
            n->id = mapCtr;
            AT32(m, 0x244) = (int)(n->id << 8) >> 8;
            mapCtr++;
            ATP(m, 0x240) = n->mapped;
        }
        n->size = sz;
        n->next = FileMapList;
        n->prev = 0;
        if (FileMapList != 0) {
            FileMapList->prev = n;
            FileMapList = n;
        } else {
            FileMapList = n;
            FileMapListEnd = n;
        }
        n->pch = pch & 1;
        *sizeOut = sz;
        rem = sz % AllocationGranularity;
        if (rem != 0) sz = (AllocationGranularity - rem) + sz;
        mappedILSize += sz;
        if (pch == 0)
            ATP(m, 0x248) = n;
        return view;
    }
}

// 0x10b8d100 regs: idx eax, obj ebx
int __fastcall LtcgFindMappingIndex(tagOBJMAPLIST* op, int idx)
{
    OBJMAPX* o = (OBJMAPX*)op;
    int i;
    for (i = 0; i < 8; i++) {
        if (i != idx && o->index[i] != -1) {
            unsigned want = o->offset[idx];
            unsigned start = (unsigned)(o->base[i] - o->mapped[i]) + o->offset[i];     // file offset the view starts at
            if (want < start)
                continue;
            if (o->size[idx] + want <= o->viewSize[i] + start)
                return i;
        }
    }
    return idx;
}

// 0x10b8d150 regs: o eax
void __fastcall LtcgPromoteObj(tagOBJMAPLIST* op)
{
    OBJMAPX* o = (OBJMAPX*)op;
    if (o->prev != 0) {
        o->prev->next = o->next;
        if (o->next != 0)
            o->next->prev = o->prev;
        else
            ObjMapListEnd = (tagOBJMAPLIST*)((OBJMAPX*)ObjMapListEnd)->prev;
        o->next = (OBJMAPX*)ObjMapList;
        o->prev = 0;
        ((OBJMAPX*)ObjMapList)->prev = o;
        ObjMapList = (tagOBJMAPLIST*)o;
    }
}

// 0x10b8d190 regs: f eax
void __fastcall LtcgPromoteFile(tagFILEMAPLIST* f)
{
    if (f->prev != 0) {
        f->prev->next = f->next;
        if (f->next != 0) {
            f->next->prev = f->prev;
        } else {
            FileMapListEnd = FileMapListEnd->prev;
            FileMapListEnd->next = 0;
        }
        f->next = FileMapList;
        f->prev = 0;
        FileMapList->prev = f;
        FileMapList = f;
    }
}

// 0x10b8d1e0 regs: obj eax, idx esi, name on the stack
char* __fastcall LtcgMapILSection(unsigned short* name, tagOBJMAPLIST* op, int idx, int* unused)
{
    OBJMAPX* o = (OBJMAPX*)op;
    int j = LtcgFindMappingIndex((tagOBJMAPLIST*)o, idx);
    unsigned sz;
    if (j != idx) {
        // section idx lies inside section j's view: share it
        unsigned start = o->offset[j];
        char* m = o->mapped[j];
        char* b = o->base[j];
        o->index[idx] = j;
        o->mapped[idx] = (char*)((o->offset[idx] - ((start - (unsigned)m) + (unsigned)b)) + (unsigned)o->base[j]);
        o->base[idx] = o->base[j];
        return o->mapped[idx];
    } else {
        unsigned off = o->offset[idx];
        unsigned aligned = off - off % AllocationGranularity;
        unsigned len = (o->size[idx] - aligned) + off;
        unsigned rem = len % AllocationGranularity;
        char* view;
        if (rem != 0) len = (AllocationGranularity - rem) + len;
        view = (char*)FMapFile(name, &sz, aligned, len);
        if (idx != 7)
            LtcgCachePolicy(len, 0);
        o->base[idx] = view;
        o->mapped[idx] = view - aligned + off;
        o->index[idx] = idx;
        o->viewSize[idx] = sz;
        rem = sz % AllocationGranularity;
        mappedILSize += (rem == 0) ? sz : (AllocationGranularity - rem) + sz;
        return o->mapped[idx];
    }
}

// 0x10b8d2d0 regs: size ecx(?), keep on the stack
void __fastcall LtcgCachePolicy(unsigned size, int keep)
{
    tagFILEMAPLIST* f;
    tagOBJMAPLIST* o;
    if (size % AllocationGranularity != 0)
        size += AllocationGranularity - size % AllocationGranularity;
    f = FileMapListEnd;
    o = ObjMapListEnd;
    if (NoMoreMapping == 0) {
        while (o = ObjMapListEnd, 0x20000000 < mappedILSize + size) {
            if (f == 0) goto no_room;
            if (f->mapped != 0) {
                unsigned sz;
                UnmapViewOfFile(f->mapped);
                sz = f->size;
                if (sz % AllocationGranularity != 0)
                    sz += AllocationGranularity - sz % AllocationGranularity;
                mappedILSize -= sz;
                f->mapped = 0;
            }
            if (f->pch && PchList != 0) {
                int* p = (int*)PchList;
                do {
                    if (wcscmp((const wchar_t*)f->name, (const wchar_t*)p[5]) == 0) {
                        p[2] = 0;
                        p[3] = 0;
                        break;
                    }
                    p = (int*)*p;
                } while (p != 0);
            }
            f = f->prev;
        }
        if (f == 0) {
        no_room:
            if (0x20000000 < mappedILSize + size && keep == 0)
                NoMoreMapping = 1;
        }
    }
    for (; 0x20000000 < mappedILSize + size && o != 0; o = o->prev)
        LtcgUnmapAnObj(o);
}

// 0x10b8d430 regs: o eax
void __fastcall LtcgUnmapAnObj(tagOBJMAPLIST* op)
{
    OBJMAPX* o = (OBJMAPX*)op;
    int i;
    if (((tagFILEMAPLIST*)o->file)->mapped == 0) {
        for (i = 0; i < 8; i++) {
            if (o->index[i] == i) {
                unsigned sz;
                UnmapViewOfFile(o->base[i]);
                sz = o->viewSize[i];
                {
                    unsigned rem = sz % AllocationGranularity;
                    unsigned rounded;
                    if (rem == 0)
                        rounded = sz;
                    else
                        rounded = (AllocationGranularity - rem) + sz;
                    mappedILSize -= rounded;
                }
            }
            if (o->index[i] != -1)
                o->index[i] = -1;
        }
    }
}

// 0x10b8d4a0
void __fastcall LtcgUnmapAllFiles(void)
{
    tagOBJMAPLIST* o = ObjMapList;
    tagFILEMAPLIST* f;
    tagFILEMAPLIST* nx;
    tagFILEMAPLIST* last = 0;
    while (o != 0) {
        tagOBJMAPLIST* nx = o->next;
        LtcgUnmapAnObj(o);
        o = nx;
    }
    f = FileMapList;
    ObjMapListEnd = 0;
    ObjMapList = 0;
    FileMapListEnd = 0;
    FileMapList = 0;
    for (; f != 0; f = nx) {
        nx = f->next;
        if ((AT32(f, 0x14) & 0x1000000) == 0) {
            if (f->mapped != 0) {
                unsigned sz;
                UnmapViewOfFile(f->mapped);
                sz = f->size;
                {
                    unsigned rem = sz % AllocationGranularity;
                    unsigned rounded;
                    if (rem == 0)
                        rounded = sz;
                    else
                        rounded = (AllocationGranularity - rem) + sz;
                    mappedILSize -= rounded;
                }
                f->mapped = 0;
            }
            free(f->name);
            free(f);
            if (last != 0)
                last->next = nx;
            if (nx != 0)
                nx->prev = last;
        } else {
            if (last == 0)
                FileMapList = f;
            else
                last->next = f;
            f->prev = last;
            f->next = 0;
            FileMapListEnd = f;
            last = f;
        }
    }
}

// 0x10b8d580 regs: s eax(?)
void __fastcall LtcgRemoveFromDifferentSizeSymbolList(SSR* s)
{
    tagDIFFSIZE* prev = 0;
    tagDIFFSIZE* n;
    for (n = LtcgDifferentSizeSymbolList; n != 0; n = n->next) {
        if (s == n->a || s == n->b)
            break;
        prev = n;
    }
    if (n != 0) {
        if (prev != 0) {
            prev->next = n->next;
            return;
        }
        LtcgDifferentSizeSymbolList = n->next;
    }
}

// 0x10b8d5c0
void __fastcall LtcgWarnAboutDifferentSizeSymbols(void)
{
    MODULE* saved = Module;
    tagDIFFSIZE* n = LtcgDifferentSizeSymbolList;
    while (n != 0) {
        SSR* a = n->a;
        SSR* b = n->b;
        Module = (MODULE*)ATP(a, 8);
        if ((AT8(a, 0x20) & 0x40) && (AT8(b, 0x20) & 0x40)) {
            char* nm = und_name_aux(a, 1, 1);
            MultiByteToWideChar(0xfde9, 0, nm, -1, Tmp_wbufname, 0x1020);
            warning(1, 0x2e7, Tmp_wbufname, ATP(ATP(a, 8), 4), ATP(ATP(b, 8), 4), ATP(a, 0x1c), ATP(b, 0x1c));
        }
        n = n->next;
    }
    Module = saved;
}
