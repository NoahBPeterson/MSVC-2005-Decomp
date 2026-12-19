// c2.dll imeta.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\imeta.obj, source p2\imeta.cpp): the managed-code
// (CLR metadata) interface. COM calls into IMetaDataImport/Emit/AssemblyImport/Emit, ISymUnmanagedReader, ALink,
// CorSig* signature compression and the signature copy/skip walkers. First draft: every function written from the
// Ghidra output and the disassembly, structurally faithful; not tuned for the byte match. Status: imeta.md.
// Built as C, /O2 /Gr (__fastcall default), /GL + /LTCG.
#include "c2.h"
#include <wchar.h>
#include <stdlib.h>
#include <malloc.h>

#define ICE_FILE C2_SRCDIR L"imeta.cpp"

// ---- COM plumbing (private to this file) -----------------------------------------------------------------------

#define VT(p, off) ((COMFN)(*(void***)(p))[(off) / 4])
#define COMRELEASE(p) VT(p, 8)(p)

// ---- Win32 imports used here (declared by hand: no windows.h) -------------------------------------------------------

#define CP_UTF8_ 0xfde9

// ---- prototypes of this module (VA in each definition below; c2.h already declares six of them with void* types)

// 0x10d06488-ish table: CorSigUncompressToken's token type for the low two bits (TypeDef, TypeRef, TypeSpec, BaseType)
static const unsigned CorTokenTypeTab[4] = { 0x02000000, 0x01000000, 0x1b000000, 0x72000000 };   // 0x10cf6488

#define IMETA_FATAL(line) (Nerrors++, fatal(1, ICE_FILE, (line)))

//==============================================================================================================

// 10b60bb0 148 bytes: memcmp of two GUIDs (an inlined 4-dword compare loop plus byte tail); true when equal
int __fastcall IsEqualGUID(const GUID* a, const GUID* b)
{
    return memcmp(a, b, 16) == 0;
}

// 10b60c50 138 bytes: CorSigUncompressData (4-argument form: HRESULT, value and encoded length out)
// @ 0x10b60c50 CorSigUncompressDataEx
long __fastcall CorSigUncompressDataEx(const unsigned char* p, unsigned long* pOut, unsigned long* pcb)
{
    long hr = 0;
    if ((p[0] & 0x80) == 0) {
        *pOut = p[0];
        *pcb = 1;
    } else if ((p[0] & 0xc0) == 0x80) {
        *pOut = ((p[0] & 0x3f) << 8) | p[1];
        *pcb = 2;
    } else if ((p[0] & 0xe0) == 0xc0) {
        *pOut = ((((p[0] & 0x1f) << 8 | p[1]) << 8 | p[2]) << 8) | p[3];
        *pcb = 4;
    } else {
        *pOut = 0;
        *pcb = 0;
        hr = 0x80131192;      // META_E_BAD_SIGNATURE
    }
    return hr;
}

// 10b60ce0 35 bytes: CorSigUncompressData (2-argument form): value out, returns the encoded length or -1
// @ 0x10b60ce0 CorSigUncompressData
unsigned long __fastcall CorSigUncompressData(const unsigned char* p, unsigned long* pOut)
{
    unsigned long cb = 0;
    if (CorSigUncompressDataEx(p, pOut, &cb) < 0)
        return 0xffffffff;
    return cb;
}

// 10b60d10 124 bytes: CorSigUncompressSignedInt: rotated sign bit, sign-extended per encoded length
unsigned long __fastcall CorSigUncompressSignedInt(const unsigned char* p, int* pOut)
{
    unsigned long v;
    unsigned long n = CorSigUncompressData(p, &v);
    unsigned u, sign;
    if (n == 0xffffffff)
        return 0xffffffff;
    u = v >> 1;
    sign = v & 1;
    if (sign) {
        if (n == 1)
            u |= 0xffffffc0;
        else if (n == 2)
            u |= 0xffffe000;
        else
            u |= 0xf0000000;
    }
    *pOut = u;
    return n;
}

// 10b60d90 72 bytes: CorSigCompressData (2 or 4 byte forms; callers handle < 0x80 themselves), returns length or -1
unsigned long __fastcall CorSigCompressData(unsigned long val, void* p)
{
    unsigned char* o = (unsigned char*)p;
    if (val <= 0x3fff) {
        o[0] = (unsigned char)(val >> 8) | 0x80;
        o[1] = (unsigned char)val;
        return 2;
    }
    if (val <= 0x1fffffff) {
        o[0] = (unsigned char)(val >> 24) | 0xc0;
        o[1] = (unsigned char)(val >> 16);
        o[2] = (unsigned char)(val >> 8);
        o[3] = (unsigned char)val;
        return 4;
    }
    return 0xffffffff;
}

// 10b60de0 83 bytes: CorSigCompressToken: rid << 2 | (TypeRef 1, TypeSpec 2, BaseType 3), then compressed
unsigned long __fastcall CorSigCompressToken(unsigned int tk, void* p)
{
    unsigned rid = tk & 0xffffff;
    unsigned type = tk & 0xff000000;
    unsigned v;
    if (rid > 0x3ffffff)
        return 0xffffffff;
    v = rid * 4;
    if (type == 0x01000000)
        v |= 1;
    else if (type == 0x1b000000)
        v |= 2;
    else if (type == 0x72000000)
        v |= 3;
    if (v <= 0x7f) {
        *(unsigned char*)p = (unsigned char)v;
        return 1;
    }
    return CorSigCompressData(v, p);
}

// 10b60e40 51 bytes: COR_ILMETHOD_SECT::Next (this in eax): the next extra section, or 0
// @ 0x10b60e40 COR_ILMETHOD_SECT_Next
const unsigned char* __fastcall COR_ILMETHOD_SECT_Next(const unsigned char* sect)
{
    if ((signed char)sect[0] >= 0)          // CorILMethod_Sect_MoreSects (0x80)
        return 0;
    if (sect[0] & 0x40)                     // fat section: 3-byte size
        return (const unsigned char*)((unsigned)(sect + (*(unsigned*)sect >> 8) + 7) & ~3u);
    return (const unsigned char*)((unsigned)(sect + sect[1] + 5) & ~3u);
}

// 10b60e80 167 bytes: _DecoderInit@8: COR_ILMETHOD_DECODER from a tiny or fat method header (d in esi, hdr on stack)
void __fastcall DecoderInit(ILDECODER* d, const unsigned char* hdr)
{
    memset(d, 0, sizeof(*d));
    if ((hdr[0] & 3) == 2) {                // tiny header: code size in the top 6 bits
        d->maxStack = 8;
        d->code = hdr + 1;
        d->codeSize = hdr[0] >> 2;
        d->flagsHi &= 0xf0;
        d->flagsLo = 2;
        return;
    }
    if ((hdr[0] & 7) == 3) {                // fat header
        const unsigned* h = (const unsigned*)hdr;
        const unsigned char* sect;
        ((unsigned*)d)[0] = h[0];
        ((unsigned*)d)[1] = h[1];
        ((unsigned*)d)[2] = h[2];
        d->code = hdr + (hdr[1] >> 4) * 4;
        {
            unsigned char b1 = hdr[1];                                  // kept in al across the check
            if ((b1 & 0xf0) >= 0x30) {
                if ((hdr[0] & 8) == 0)          // CorILMethod_MoreSects
                    sect = 0;
                else
                    sect = (const unsigned char*)((unsigned)((h[1] + (b1 >> 4) * 4 + 3) + (unsigned)hdr) & ~3u);
                d->moreSect = sect;
                if (sect != 0 && (sect[0] & 0x3f) == 1) {      // CorILMethod_Sect_EHTable
                    d->ehSect = sect;
                    {
                        const unsigned char* (*next)(const unsigned char*) = COR_ILMETHOD_SECT_Next;
                        d->moreSect = next(sect);
                    }
                }
            }
        }
    }
}

//==============================================================================================================

// 10b60f30 276 bytes: open the metadata scope on a memory image (dispenser OpenScopeOnMemory) and get the emit and
// assembly-import interfaces; falls back to IMetaDataImport (v1) when v2 is not available
void __fastcall IMetaOpenScope(CILMETASCOPE* scope, char* data, unsigned cb)
{
    struct { unsigned short vt; unsigned short pad[3]; unsigned val; } var;
    unsigned char openFlag;
    long hr;
    const GUID* emitIid;
    void** pimp = &scope->import;

    var.vt = 0x13;                          // VT_UI4
    var.val = 4;                            // MDUpdateIncremental
    openFlag = ~scope->flags & 1;
    // IMetaDataDispenserEx::SetOption (+0x18)
    hr = VT(MetaDispenser, 0x18)(MetaDispenser, &MetaDataSetUpdate, &var);
    if (hr < 0)
        fatal(0x161);
    // OpenScopeOnMemory (+0x14)
    hr = VT(MetaDispenser, 0x14)(MetaDispenser, data, cb, openFlag, &IID_IMetaDataImport2, pimp);
    if (hr < 0) {
        hr = VT(MetaDispenser, 0x14)(MetaDispenser, data, cb, openFlag, &IID_IMetaDataImport, pimp);
        if (hr < 0)
            fatal(0x161);
        MetaV1 = 1;
        if (Ltcg != 0)
            fatal(0x17f);
        emitIid = &IID_IMetaDataEmit;
    } else if (MetaV1 == 0) {
        emitIid = &IID_IMetaDataEmit2;
    } else {
        emitIid = &IID_IMetaDataEmit;
    }
    // QueryInterface for the emit and assembly-import interfaces
    hr = VT(*pimp, 0)(*pimp, emitIid, &scope->emit);
    if (hr < 0)
        fatal(0x161);
    hr = VT(*pimp, 0)(*pimp, &IID_IMetaDataAssemblyImport, &scope->asmimport);
    if (hr < 0)
        fatal(0x161);
}

// 10b61050 120 bytes: load alink.dll, CreateALink, and attach it to the dispenser
__declspec(noinline) void __fastcall IMetaUnloadALink(void);
void __fastcall IMetaLoadALink(void)
{
    typedef long (__stdcall *CREATEALINK)(const GUID*, void**);
    long hr;
    CREATEALINK create;
    hr = LoadLibraryShim(L"alink.dll", 0, 0, &ALinkModule);
    if (hr < 0)
        fatal(0x6c, L"alink.dll");
    create = (CREATEALINK)GetProcAddress(ALinkModule, "CreateALink");
    hr = create(&IID_IALink, &ALink);
    if (hr < 0)
        fatal(0x66, hr);
    hr = VT(ALink, 0xc)(ALink, MetaDispenser, 0);       // IALink::Init
    if (hr < 0) {
        IMetaUnloadALink();
        fatal(0x66, hr);
    }
}

// 10b610d0 36 bytes
void __fastcall IMetaUnloadALink(void)
{
    VT(ALink, 8)(ALink);                    // Release
    ALink = 0;
    FreeLibrary(ALinkModule);
}

// 10b60f30's helper: the name of an import scope (two-call GetScopeProps)
static wchar_t* IMetaImportScopeName(void* imp)      // 10b61cf0 65 bytes (imp in esi)
{
    unsigned cch = 0;
    wchar_t* s;
    VT(imp, 0x28)(imp, 0, 0, &cch, 0);
    s = (wchar_t*)getmem(0x1b, cch * 2);
    VT(imp, 0x28)(imp, s, cch, &cch, 0);
    return s;
}

// 10b61100 593 bytes: open an imported assembly's scope (al in ebx): import interface, ALink assembly import, and the
// further modules of a multi-module assembly; records the display name in al->name
void __fastcall IMetaOpenImportedScope(ASSEMBLYLIST* al, unsigned short* path)
{
    long hr;
    unsigned i;
    IMPNODE* tail;
    unsigned short* opened = path;
    CILMETASCOPE* sc = &al->scope;
    void** pimp = &sc->import;
    const GUID* iid = MetaV1 ? &IID_IMetaDataImport : &IID_IMetaDataImport2;

    sc->others = 0;
    al->name = 0;
    if (MetaV1 == 0) {
        struct { unsigned short vt; unsigned short pad0, pad1, pad2; unsigned val; } var;
        var.vt = 0x13;
        var.val = 1;                        // MDUpdateExtension
        hr = VT(MetaDispenser, 0x18)(MetaDispenser, &MetaDataSetUpdate, &var);
        if (hr < 0)
            fatal(0x161);
    }
    hr = VT(MetaDispenser, 0x10)(MetaDispenser, path, 0, iid, pimp);        // OpenScope
    if (hr < 0) {
        if (SearchAltPathForScope != 0) {
            opened = IMetaGetAlternativeScopeName(path);
            hr = VT(MetaDispenser, 0x10)(MetaDispenser, opened, 0, iid, pimp);
        }
        if (hr < 0) {
            error(0x237, path, GetMsgW(hr == 0x8007000e ? 0xec : 0xeb));
            return;
        }
    }
    // IALink::...(+0x10): attach the assembly import of this file
    hr = VT(ALink, 0x10)(ALink, opened, 0, 0, &sc->f10, &sc->asmimport, &sc->f0c);
    if (hr < 0) {
        error(0x237, path, GetMsgW(hr == 0x8007000e ? 0xec : 0xeb));
        if (*pimp != 0) {
            COMRELEASE(*pimp);
            *pimp = 0;
        }
        return;
    }
    if (sc->asmimport == 0) {               // a plain module: its name is the scope name
        al->name = IMetaGetScopeName(sc, 0);
        return;
    }
    {   // an assembly: the display name is its strong name (version, culture, public key token)
        unsigned asmTok = 0;
        VT(sc->asmimport, 0x30)(sc->asmimport, &asmTok);                    // GetAssemblyFromScope
        al->name = IMetaGetStrongAssemblyName(sc, asmTok, 0);
    }
    tail = 0;
    for (i = 0; i < sc->f0c; i++) {         // the other modules of the assembly
        void* modImp = 0;
        hr = VT(ALink, 0x20)(ALink, 0x20000000, sc->f10, i, &modImp);       // enumerate module n
        if (hr != 1 && modImp != 0) {
            IMPNODE* n;
            if (MetaV1 == 0) {
                void* imp2 = 0;
                VT(modImp, 0)(modImp, &IID_IMetaDataImport2, &imp2);        // QueryInterface
                COMRELEASE(modImp);
                modImp = imp2;
            }
            n = (IMPNODE*)getmem(0x1b, 0x10);
            n->import = modImp;
            n->name = IMetaImportScopeName(modImp);
            n->next = 0;
            if (tail == 0)
                sc->others = n;
            else
                tail->next = n;
            tail = n;
        }
    }
}

// 10b61360 152 bytes: "<cwd>\<file part of path>" when the scope was not found where it was named
unsigned short* __fastcall IMetaGetAlternativeScopeName(unsigned short* path)
{
    wchar_t* p = (wchar_t*)path;
    wchar_t* q;
    unsigned long cwdLen;
    rsize_t n;
    wchar_t* out;
    q = wcsrchr(p, L':');
    if (q != 0) p = q + 1;
    q = wcsrchr(p, L'\\');
    if (q != 0) p = q + 1;
    q = wcsrchr(p, L'/');
    if (q != 0) p = q + 1;
    cwdLen = GetCurrentDirectoryW(0, 0);
    n = wcslen(p) + 2 + cwdLen;
    out = (wchar_t*)getmem(0x1b, n * 2);
    GetCurrentDirectoryW(cwdLen, out);
    wcscat_s(out, n, L"\\");
    wcscat_s(out, n, p);
    return (unsigned short*)out;
}

// 10b61400 100 bytes: open every imported scope: from the LTCG assembly list, else from the /comment records (kind 0xd)
void __fastcall IMetaGetImportedMetaData(void)
{
    if (Ltcg == 0) {
        COMMENT* c;
        for (c = Comment_list; c != 0; c = c->next) {
            if (c->kind == 0xd) {
                ASSEMBLYLIST* al;
                if (CoffAddAssembly(c->text, &al) != 0)     // newly listed: open its scope from the widened name
                    IMetaOpenImportedScope(al, (unsigned short*)al->path);
            }
        }
    } else {
        ASSEMBLYLIST* al;
        for (al = AssemblyList; al != 0; al = al->next)
            IMetaOpenImportedScope(al, (unsigned short*)al->path);
    }
}

// 10b61470 107 bytes: release every imported scope's interfaces
void __fastcall IMetaCloseImportedScopes(void)
{
    ASSEMBLYLIST* al;
    for (al = AssemblyList; al != 0; al = al->next) {
        IMPNODE* n;
        if (al->scope.import != 0) {
            if (al->alias == 0)
                COMRELEASE(al->scope.import);
            al->scope.import = 0;
        }
        if (al->scope.asmimport != 0) {
            if (al->alias == 0)
                COMRELEASE(al->scope.asmimport);
            al->scope.asmimport = 0;
        }
        for (n = al->scope.others; n != 0; n = n->next) {
            if (al->alias == 0)
                COMRELEASE(n->import);
            n->import = 0;
        }
        al->scope.others = 0;
    }
}

// 10b614e0 90 bytes: write val as a compressed unsigned into buf. Its one caller passes the global LocalsCount, so /LTCG drops
// the parameter and reads the global here (docs/c2/ltcg.md 2.4).
unsigned long __fastcall IMetaSigCompressData(unsigned long val, void* buf)
{
    unsigned long v = val;
    unsigned char* o = (unsigned char*)buf;
    if (v <= 0x7f) {
        o[0] = (unsigned char)v;
        return 1;
    }
    if (v <= 0x3fff) {
        o[1] = (unsigned char)v;
        o[0] = (unsigned char)(v >> 8) | 0x80;
        return 2;
    }
    if (v <= 0x1fffffff) {
        o[0] = (unsigned char)(v >> 24) | 0xc0;
        o[1] = (unsigned char)(v >> 16);
        o[3] = (unsigned char)v;
        o[2] = (unsigned char)(v >> 8);
        return 4;
    }
    return 0xffffffff;
}

// 10b61540 111 bytes: write the emit scope out through a CStream onto CoffWriteMeta, then release the interfaces
void __fastcall IMetaWrite(CILMETASCOPE* scope)
{
    CSTREAM* s = (CSTREAM*)operator_new(0x10);
    long hr;
    if (s != 0) {
        s->vtbl = CStream_vftable;
        s->refs = 1;
        s->write = (int (__fastcall*)(void*, unsigned))CoffWriteMeta;
        hr = VT(scope->emit, 0x14)(scope->emit, s, 0);      // IMetaDataEmit::SaveToStream
        if (hr >= 0) {
            COMRELEASE(scope->import);
            COMRELEASE(scope->emit);
            return;
        }
        Nerrors++;
        fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\imeta.cpp", 0x1c1);
    }
    fatal(2);
}

// 10b615b0 199 bytes: define a global field/method of the module (name UTF-8 -> wide) with the given signature
unsigned long __fastcall IMetaMakeGlobal(CILMETASCOPE* scope, const char* name, unsigned char* sig, int cbSig, int isMethod)
{
    unsigned len = (unsigned)strlen(name) + 1;
    wchar_t* w = (wchar_t*)_alloca(len * 2);
    unsigned long tok;
    long hr;
    if (MultiByteToWideChar(CP_UTF8_, 0, name, -1, w, len) >= 0) {
        unsigned long flags = 0x110;
        if (!isMethod) flags = 0x116;
        // IMetaDataEmit::DefineField (+0x9c): td 0, name, flags, sig, cbSig(4), no constant
        hr = VT(scope->emit, 0x9c)(scope->emit, 0, w, flags, sig, 4, 0, 0, 0, &tok);
        if (hr >= 0)
            return tok;
        IMETA_FATAL(0x1e6);
    }
    IMETA_FATAL(0x1d8);
}

// 10b61680 54 bytes: assemblyref token of Microsoft.VisualC
unsigned int __fastcall IMetaGetVisualCScope(CILMETASCOPE* scope)
{
    unsigned tok;
    if (GetAssemblyRefFromName(scope->emit, &tok, (const unsigned short*)L"Microsoft.VisualC") >= 0)
        return tok;
    IMETA_FATAL(0x200);
}

// 10b616c0 120 bytes: typeref in mscorlib by name
unsigned long __fastcall IMetaClassToken(CILMETASCOPE* scope, const unsigned short* name)
{
    unsigned tr;
    long hr;
    if (scope->mscorlib == 0) {
        unsigned t;
        if (GetAssemblyRefForMSCORLIB(scope->emit, &t) >= 0)
            scope->mscorlib = t;
        else
            IMETA_FATAL(0x1f5);
    }
    // IMetaDataEmit::DefineTypeRefByName (+0x30)
    hr = VT(scope->emit, 0x30)(scope->emit, scope->mscorlib, name, &tr);
    if (hr >= 0)
        return tr;
    IMETA_FATAL(0x20f);
}

// 10b61740 138 bytes: "Type.Method" into Tmp_bufname from two wide strings
char* __fastcall IMetaMakePrettyName(const unsigned short* type, const unsigned short* method)
{
    int n = WideCharToMultiByte(CP_UTF8_, 0, (const wchar_t*)type, -1, Tmp_bufname, 0x1020, 0, 0);
    int m;
    if (n == 0) {
        strcpy_s(Tmp_bufname, 0x1020, "UnknownType");
        n = 0xc;
    }
    Tmp_bufname[n - 1] = '.';
    m = WideCharToMultiByte(CP_UTF8_, 0, (const wchar_t*)method, -1, Tmp_bufname + n, 0x1020 - n, 0, 0);
    if (m == 0)
        strcpy_s(Tmp_bufname + n, 0x1020 - n, "UnknownMethod");
    return Tmp_bufname;
}

// 10b617d0 34 bytes (sig in eax): the element type after the modifiers is ELEMENT_TYPE_PTR (0xf) or BYREF (0x10)
__declspec(noinline) int __fastcall IMetaIsPtrOrByRef(void* sigv)
{
    CORSIG* sig = (CORSIG*)sigv;
    const unsigned char* data = sig->data;
    unsigned long n = IMetaSkipSigModifier(data, sig->len);
    unsigned char t = data[n];
    return t == 0x0f || t == 0x10;
}

// 10b61800 46 bytes (sig in edi): BYREF, or a pinned modifier somewhere in the signature
int __fastcall IMetaIsByRefOrPinned(void* sigv)
{
    CORSIG* sig = (CORSIG*)sigv;
    unsigned char* data = sig->data;
    unsigned long n = IMetaSkipSigModifier(data, sig->len);
    if (data[n] != 0x10 && IMetaFindPinnedInSigModifier(data, sig->len, 0, 0) == 0)
        return 0;
    return 1;
}

// 10b61830 177 bytes: delete every member def of a method def (EnumMemberRefs, DeleteToken)
void __fastcall IMetaDeleteMethodDef(CILMETASCOPE* scope, int unused1, int tok)
{
    unsigned henum;
    unsigned cur[1];
    unsigned c;
    long hr;
    hr = VT(scope->emit, 0x74)(scope->emit, tok);           // IMetaDataEmit::DeleteToken
    if (hr >= 0) {
        henum = 0;
        hr = VT(scope->import, 0x5c)(scope->import, &henum, tok, cur, 1, &c);   // EnumMemberRefs
        while (hr == 0 && c != 0) {
            hr = VT(scope->emit, 100)(scope->emit, cur[0], 0); // DeleteToken(cur)
            if (hr < 0)
                IMETA_FATAL(0x2de);
            hr = VT(scope->import, 0x5c)(scope->import, &henum, tok, cur, 1, &c);
        }
        return;
    }
    Nerrors++, fatal(1, ICE_FILE, 0x2d2);
}

// 10b618f0 435 bytes: the unique value-type "$VCls$NNNNNNNNNN" of a given size: find or define it, return its signature
void __fastcall IMetaCreateUniqStruct(CILMETASCOPE* scope, CORSIG* out, int size, unsigned int id)
{
    wchar_t name[16 + 1];
    unsigned td = 0, tr = 0, tkVT;
    wchar_t* d;
    unsigned v;
    unsigned long n;
    long hr;

    {   static const wchar_t initName[] = L"$VCls$0000000000";
        memcpy(name, initName, sizeof(name));   // aggregate init: rep movsd as in the original
    }
    if (FWvmSafe != 0)
        IMETA_FATAL(0x308);
    for (d = name + 15, v = size; ; d--) {                  // decimal digits of the size, right to left
        unsigned q = v / 10;
        *d = (wchar_t)(*d + (v - q * 10));
        v = q;
        if (q == 0)
            break;
    }
    // IMetaDataImport::FindTypeDefByName (+0x24)
    if (VT(scope->import, 0x24)(scope->import, name, 0, &td) != 0) {
        tkVT = IMetaClassToken(scope, (const unsigned short*)L"System.ValueType");
        if ((tkVT & 0xffffff) == 0)
            IMETA_FATAL(0x314);
        // IMetaDataEmit::DefineTypeDef (+0x1c): sealed, sequential layout
        hr = VT(scope->emit, 0x1c)(scope->emit, name, 0x108, tkVT, 0, &td);
        if (hr < 0)
            IMETA_FATAL(0x31c);
        // IMetaDataEmit::SetClassLayout (+0x44)
        hr = VT(scope->emit, 0x44)(scope->emit, td, 0, 0, size);
        if (hr < 0)
            IMETA_FATAL(0x320);
    }
    // IMetaDataEmit::DefineImportType (+0x34): a typeref to the typedef
    hr = VT(scope->emit, 0x34)(scope->emit, 0, 0, 0, scope->import, td, 0, &tr);
    if (hr < 0)
        IMETA_FATAL(0x327);
    out->data[0] = 0x11;                                     // ELEMENT_TYPE_VALUETYPE
    n = CorSigCompressToken(tr, &out->data[1]);
    if ((long)n < 0) {
        *(unsigned*)&out->data[1] = tr & 0xffffff;
        n = 4;
    }
    out->len = n + 1;
}

// 10b61ab0 247 bytes: is the method (def, memberref or methodspec) a constructor (.ctor)
int __fastcall IMetaIsConstructor(void* metav, unsigned token)
{
    CILMETASCOPE* scope = (CILMETASCOPE*)metav;
    wchar_t name[7];
    unsigned cch;
    unsigned parent;
    if ((token & 0xff000000) == 0x2b000000) {                // MethodSpec -> its generic method
        if (MetaV1 != 0)
            fatal(0x162);
        VT(scope->import, 0x10c)(scope->import, token, &parent, 0, 0);     // GetMethodSpecProps
        token = parent;
    }
    if ((token & 0xff000000) != 0x06000000)
        VT(scope->import, 0x7c)(scope->import, token, 0, name, 10, &cch, 0, 0);             // GetMemberRefProps
    else
        VT(scope->import, 0x78)(scope->import, token, 0, name, 10, &cch, 0, 0, 0, 0, 0);    // GetMethodProps
    return wcscmp(name, L".ctor") == 0;
}

// 10b61bb0 131 bytes: the typedef in this scope that a typeref (of scope 'from') names
unsigned int __fastcall IMetaResolveTypeRef(CILMETASCOPE* scope, unsigned token, CILMETASCOPE* from)
{
    wchar_t name[1000];
    unsigned scopeOut, td;                                              // resScope and cch share one slot in the original
    // GetTypeRefProps (+0x38)
    VT(from->import, 0x38)(from->import, token, &scopeOut, name, 1000, &scopeOut);
    // FindTypeDefByName (+0x24)
    return VT(scope->import, 0x24)(scope->import, name, 0, &td) >= 0 ? td : 0;
}

// 10b61c40 95 bytes (src in edi, dst in esi): lower-case hex of cb bytes into a wide string; returns the characters written
// @ 0x10b61c40 IMetaHexEncode
static int IMetaHexEncode(wchar_t* dst, const unsigned char* src, unsigned cb)
{
    int n = 0;
    unsigned i;
    for (i = 0; i < cb; i++) {
        unsigned char hi = src[i] >> 4, lo = src[i] & 0xf;
        dst[n] = hi < 10 ? hi + '0' : hi + 'a' - 10;
        dst[n + 1] = lo < 10 ? lo + '0' : lo + 'a' - 10;
        n += 2;
    }
    dst[n] = 0;
    return n;
}

// 10b61ca0 70 bytes: the scope's name (two-call GetScopeProps)
unsigned short* __fastcall IMetaGetScopeName(CILMETASCOPE* scope, int unused)
{
    void* imp = scope->import;
    unsigned cch;
    wchar_t* s;
    VT(imp, 0x28)(imp, 0, 0, &cch, 0);
    s = (wchar_t*)getmem(0x1b, cch * 2);
    VT(imp, 0x28)(imp, s, cch, &cch, 0);
    return (unsigned short*)s;
}

// 10b61d40 75 bytes: module-ref name (two-call GetModuleRefProps, +0xa8)
unsigned short* __fastcall IMetaGetModuleRefName(CILMETASCOPE* scope, unsigned token, int unused)
{
    unsigned cch;
    wchar_t* s;
    VT(scope->import, 0xa8)(scope->import, token, 0, 0, &cch);
    s = (wchar_t*)getmem(0x1b, cch * 2);
    VT(scope->import, 0xa8)(scope->import, token, s, cch, &cch);
    return (unsigned short*)s;
}

// 10b61d90 735 bytes: "Name, Version=a.b.c.d, Culture=..., PublicKeyToken=...[, Retargetable=Yes]" of an assembly(ref) token
unsigned short* __fastcall IMetaGetStrongAssemblyName(CILMETASCOPE* scope, unsigned token, int flag)
{
    wchar_t buf[0x1000];
    ASSEMBLYMETADATA md;
    const unsigned char* key = 0;
    unsigned cbKey, cch, flags, cbHash;
    unsigned long alg;
    unsigned len;
    int n;
    wchar_t* culture;
    wchar_t* out;

    if (LocaleBuf == 0) {
        LocaleBuf = (wchar_t*)getmem(0x1b, 0x3c);
        LocaleBufLen = 0x1e;
    }
    memset(&md, 0, sizeof(md));
    md.locale = LocaleBuf;
    md.cbLocale = LocaleBufLen;
    if ((token & 0xff000000) == 0x20000000) {
        // IMetaDataAssemblyImport::GetAssemblyProps (+0xc)
        VT(scope->asmimport, 0xc)(scope->asmimport, token, &key, &cbKey, &alg, buf, 0x1000, &cch, &md, &flags);
        cch--;
        if (md.cbLocale != 0 && LocaleBufLen < md.cbLocale) {
            LocaleBuf = (wchar_t*)getmem(0x1b, md.cbLocale * 2);
            LocaleBufLen = md.cbLocale;
        }
        md.locale = LocaleBuf;
        VT(scope->asmimport, 0xc)(scope->asmimport, token, &key, &cbKey, &alg, buf, 0x1000, &cch, &md, &flags);
    } else {
        // GetAssemblyRefProps (+0x10)
        VT(scope->asmimport, 0x10)(scope->asmimport, token, &key, &cbKey, buf, 0x1000, &cch, &md, 0, &cbHash, &flags);
        cch--;
        if (md.cbLocale != 0 && LocaleBufLen < md.cbLocale) {
            LocaleBuf = (wchar_t*)getmem(0x1b, md.cbLocale * 2);
            LocaleBufLen = md.cbLocale;
        }
        md.locale = LocaleBuf;
        VT(scope->asmimport, 0x10)(scope->asmimport, token, &key, &cbKey, buf, 0x1000, &cch, &md, 0, &cbHash, &flags);
    }
    culture = (md.locale == 0 || *md.locale == 0) ? L"neutral" : md.locale;
    n = _snwprintf_s(buf + cch, 0x1000 - cch, (size_t)-1,
                     key != 0 ? L", Version=%hu.%hu.%hu.%hu, Culture=%ws, PublicKeyToken="
                              : L", Version=%hu.%hu.%hu.%hu, Culture=%ws",
                     md.major, md.minor, md.build, md.revision, culture);
    len = cch + n;
    if (key != 0) {
        if ((flags & 1) == 0) {                             // already a token
            len += IMetaHexEncode(buf + len, key, cbKey);
        } else {
            unsigned char* tok = 0;
            unsigned cbTok = 0;
            StrongNameTokenFromPublicKey(key, cbKey, &tok, &cbTok);
            len += IMetaHexEncode(buf + len, tok, cbTok);
            StrongNameFreeBuffer(tok);
        }
    }
    if (flags & 0x100) {                                     // afRetargetable
        wcscat_s(buf + len, 0x1000 - len, L", Retargetable=Yes");
        len += (unsigned)wcslen(L", Retargetable=Yes");
    }
    len++;
    out = (wchar_t*)getmem(0x1b, len * 2);
    wcsncpy_s(out, len, buf, (size_t)-1);
    return (unsigned short*)out;
}

// 10b62070 152 bytes: first assembly whose name starts with the part of the strong name before the first comma;
// makes an alias copy of its entry keyed to this weak name
struct tagCILMETASCOPE* __fastcall IMetaFindAssemblyByWeakName(unsigned short* name, unsigned int token)
{
    ASSEMBLYLIST* al = AssemblyList;
    wchar_t* w = (wchar_t*)name;
    ASSEMBLYLIST* copy;
    int i = 0;
    while (w[i] != L',')
        i++;
    w[i] = L'\0';
    for (;; al = al->next) {
        wchar_t* s;
        if (al == 0)
            return 0;
        s = al->name;
        if (s != 0 && wcsstr(s, w) == s)
            break;
    }
    copy = (ASSEMBLYLIST*)getmem(0x1b, sizeof(ASSEMBLYLIST));
    memcpy(copy, al, sizeof(ASSEMBLYLIST));
    copy->name = w;
    copy->alias = 1;
    copy->token = token;
    al->next = copy;
    return &copy->scope;
}

// 10b62110 106 bytes: the assembly whose name equals 'name'; records the token it was asked for
struct tagCILMETASCOPE* __fastcall IMetaFindAssemblyByName(const unsigned short* name, unsigned int token)
{
    ASSEMBLYLIST* al;
    for (al = AssemblyList; al != 0; al = al->next) {
        if (al->name != 0 && wcscmp(al->name, (const wchar_t*)name) == 0) {
            al->token = token;
            return &al->scope;
        }
    }
    return 0;
}

// 10b62180 374 bytes: accessibility (low 3 bits of the flags) of a member as seen from the inlinee's class: walks the
// base classes of the caller, narrowing the flags
unsigned long __fastcall IMetaGetInlineeMemberFlags(CILMETASCOPE* scope, unsigned int member, unsigned int callerClass)
{
    unsigned flags;
    unsigned cls;
    void* imp = scope->import;
    // GetMemberProps (+0xe0)
    {
        unsigned callFlags = 0;
        VT(imp, 0xe0)(imp, member, 0, 0, 0, 0, &callFlags, 0, 0, 0, 0, 0, 0, 0);
        flags = callFlags;
    }
    if ((flags & 7) == 1 || (flags & 7) == 0)
        return flags;
    cls = IMetaGetClassFromMember(member, scope);
    if ((cls & 0xff000000) == 0x01000000)
        cls = IMetaResolveTypeRef(scope, cls, scope);
    if (cls == callerClass)
        return flags;
    for (;;) {
        unsigned cflags;
        unsigned v, f;
        if ((cls & 0xffffff) == 0 || (cls & 0xff000000) != 0x02000000)
            return flags;
        VT(scope->import, 0x30)(scope->import, cls, 0, 0, 0, &cflags, 0);           // GetTypeDefProps
        v = cflags & 7;
        if (v < 2)
            return flags;
        if (v == 3) {
            flags = (flags & 0xfffffff9) | 1;                // nested family-and-assembly handling
            return flags;
        }
        f = flags & 7;
        if (f != 2) {
            if (v == 6)
                flags = (flags & 0xfffffffa) | 2;
            else if (f != 4) {
                if (v == 4)
                    flags = (flags & 0xfffffffc) | 4;
                else if (f != 5 && v == 7)
                    flags = (flags & 0xfffffffd) | 5;
            }
        }
        if ((long)VT(scope->import, 0xf8)(scope->import, cls, &cls) < 0)  // GetNestedClassProps
            return flags;
        if ((cls & 0xff000000) == 0x01000000)
            cls = IMetaResolveTypeRef(scope, cls, scope);
        if (cls == callerClass)
            return flags;
    }
}

// 10b628d0 297 bytes: does the class derive from System.ValueType (but is not System.Enum)? (tk in ecx, import in esi)
// @ 0x10b628d0 IMetaIsValueTypeToken
static int IMetaIsValueTypeToken(CILMETASCOPE* scope, unsigned tk)
{
    wchar_t name[18];
    unsigned ext = 0;
    unsigned cch;
    if ((tk & 0xff000000) == 0x01000000)
        return 0;
    // GetTypeDefProps (+0x30): extends
    VT(scope->import, 0x30)(scope->import, tk, 0, 0, 0, 0, &ext);
    if ((ext & 0xffffff) == 0)
        return 0;
    if ((ext & 0xff000000) == 0x01000000)
        VT(scope->import, 0x38)(scope->import, ext, 0, name, 18, &cch);       // GetTypeRefProps
    else if ((ext & 0xff000000) == 0x02000000)
        VT(scope->import, 0x30)(scope->import, ext, name, 18, &cch, 0, 0);
    else
        return 0;
    if (wcscmp(name, L"System.ValueType") == 0)
        return 1;
    if (wcscmp(name, L"System.Enum") == 0)
        return 1;
    return 0;
}

// 10b62300 1486 bytes: set the OO type properties of a class from its metadata name: System.<primitive> maps to the
// primitive element type (byte at +0x30, flag bits at +0x34: bit1 value type, bit2 primitive)
void __fastcall IMetaSetTypeProperties(struct tagOONODE* node, unsigned int token, CILMETASCOPE* scopeIn, int scopeIdx)
{
    unsigned* flagsP = (unsigned*)((char*)node + 0x34);
    unsigned char* kindP = (unsigned char*)((char*)node + 0x30);
    wchar_t name[0x14];
    unsigned long resScope;
    void* imp;
    unsigned char kind;
    int isPrim;
    unsigned flags;
    CILMETASCOPE* scope = scopeIn;
    CILMETASCOPE* sc;

    if (scopeIdx == -1) {
        imp = scopeIn->import;
    } else {
        IMPNODE* n = scopeIn->others;
        for (; n != 0 && scopeIdx != 0; scopeIdx--)
            n = n->next;
        imp = n->import;
    }
    sc = scope;
    if ((token & 0xff000000) == 0x01000000)
        VT(imp, 0x38)(imp, token, &resScope, name, 0x14, 0);            // GetTypeRefProps
    else
        VT(imp, 0x30)(imp, token, name, 0x14, 0, 0, 0);                 // GetTypeDefProps
    if (wcsstr(name, L"System.") != name) {
        *flagsP &= 0xfffffffb;                                          // not a primitive
        *flagsP ^= ((IMetaIsValueTypeToken(sc, token) * 2) ^ *flagsP) & 2;
        return;
    }
    *flagsP |= 2;
    isPrim = 1;
    flags = *flagsP;
    if (wcscmp(name + 7, L"Void") == 0) { kind = 1; goto done; }
    if (wcscmp(name + 7, L"Boolean") == 0) { kind = 2; goto done; }
    if (wcscmp(name + 7, L"Char") == 0) { kind = 3; goto done; }
    if (wcscmp(name + 7, L"SByte") == 0) { kind = 4; goto done; }
    if (wcscmp(name + 7, L"Byte") == 0) { kind = 5; goto done; }
    if (wcscmp(name + 7, L"Int16") == 0) { kind = 6; goto done; }
    if (wcscmp(name + 7, L"UInt16") == 0) { kind = 7; goto done; }
    if (wcscmp(name + 7, L"Int32") == 0) { kind = 8; goto done; }
    if (wcscmp(name + 7, L"UInt32") == 0) { kind = 9; goto done; }
    if (wcscmp(name + 7, L"Int64") == 0) { kind = 10; goto done; }
    if (wcscmp(name + 7, L"UInt64") == 0) { kind = 11; goto done; }
    if (wcscmp(name + 7, L"Single") == 0) { kind = 12; goto done; }
    if (wcscmp(name + 7, L"Double") == 0) { kind = 13; goto done; }
    if (wcscmp(name + 7, L"String") == 0) { flags &= 0xfffffffd; kind = 14; goto stored; }
    if (wcscmp(name + 7, L"Object") == 0) { flags &= 0xfffffffd; kind = 0x1c; goto stored; }
    if (wcscmp(name + 7, L"IntPtr") == 0) { kind = 0x18; goto done; }
    if (wcscmp(name + 7, L"UIntPtr") == 0) { kind = 0x19; goto done; }
    isPrim = 0;                                                         // "ValueType": value type, not primitive
    if (wcscmp(name + 7, L"ValueType") == 0)
        flags |= 2;
    else
        flags ^= ((IMetaIsValueTypeToken(sc, token) * 2) ^ flags) & 2;
    *flagsP = flags;
    goto tail;
stored:
    *flagsP = flags;
done:
    ;
tail:
    *flagsP ^= ((isPrim * 4) ^ *flagsP) & 4;
    if (isPrim)
        *kindP = kind;
}

// 10b62a00 478 bytes: resolve a typeref of 'scope' to (assembly scope, typedef): by module, assembly or the scope itself
#pragma inline_depth(0)
int __fastcall IMetaResolveTypeRefImport(CILMETASCOPE* scope, unsigned int token, unsigned short** pName,
                                        CILMETASCOPE** pScope, unsigned short** pOwner, int* pIdx, unsigned int* pTd)
{
    wchar_t* name;
    unsigned resScope;
    unsigned cch;
    CILMETASCOPE* found = 0;
    ASSEMBLYLIST* al;
    int ret = 0;
    void* imp = scope->import;

    // GetTypeRefProps (+0x38): length then name
    VT(imp, 0x38)(imp, token, &resScope, 0, 0, &cch);
    name = (wchar_t*)getmem(4, (cch + 1) * 2);
    VT(imp, 0x38)(imp, token, &resScope, name, cch, 0);
    *pName = (unsigned short*)name;
    *pOwner = 0;
    *pScope = 0;
    switch (resScope & 0xff000000) {
    case 0x20000000:                                                    // this assembly
    case 0:                                                             // this module
        *pScope = scope;
        break;
    case 0x1a000000:                                                    // ModuleRef
        for (al = AssemblyList; al != 0; al = al->next)
            if (al->token == resScope) { found = &al->scope; break; }
        *pScope = found;
        if (found == 0) {
            *pOwner = IMetaGetModuleRefName(scope, resScope, 0);
            *pScope = IMetaFindAssemblyByName(*pOwner, resScope);
        }
        break;
    case 0x23000000:                                                    // AssemblyRef
        for (al = AssemblyList; al != 0; al = al->next)
            if (al->token == resScope) { found = &al->scope; break; }
        *pScope = found;
        if (found == 0) {
            *pOwner = IMetaGetStrongAssemblyName(scope, resScope, 0);
            *pScope = IMetaFindAssemblyByName(*pOwner, resScope);
            if (*pScope == 0) {
                *pScope = IMetaFindAssemblyByWeakName(*pOwner, resScope);
                if (*pScope == 0) {
                    *pScope = scope;
                    *pTd = IMetaFindTypeDefByName(scope, (const unsigned short*)name, resScope, pIdx);
                    return *pTd != 0;
                }
            }
        }
        break;
    case 0x01000000:                                                    // nested: the enclosing typeref's typedef becomes the scope token
        IMetaResolveTypeRefImport(scope, resScope, pName, pScope, pOwner, pIdx, &resScope);
        break;
    default:
        __assume(0);
    }
    if (*pScope != 0) {
        *pTd = IMetaFindTypeDefByName(*pScope, (const unsigned short*)name, resScope, pIdx);
        ret = 1;
    }
    return ret;
}
#pragma inline_depth()

// 10b62be0 157 bytes: typedef of the name in the scope's import or its further modules; *pIdx = module index (-1 = main)
unsigned int __fastcall IMetaFindTypeDefByName(CILMETASCOPE* scope, const unsigned short* name, unsigned int enclosing, int* pIdx)
{
    unsigned td = 0;
    IMPNODE* n;
    int i = -1;
    unsigned tbl = enclosing & 0xff000000;
    if (tbl != 0x02000000 && tbl != 0x01000000)
        enclosing = 0;                                                  // only a typedef or a typeref can enclose
    // FindTypeDefByName (+0x24)
    if (VT(scope->import, 0x24)(scope->import, name, enclosing, &td) >= 0) {
        *pIdx = i;
        return td;
    }
    i = 0;
    for (n = scope->others; n != 0; n = n->next, i++) {
        if (VT(n->import, 0x24)(n->import, name, enclosing, &td) >= 0) {
            *pIdx = i;
            return td;
        }
    }
    *pIdx = -1;
    return 0x02000000;                                                  // mdTypeDefNil
}

// 10b62c80 75 bytes: GetTypeDefProps flags of a typedef in the scope's module idx (-1 = main)
unsigned long __fastcall IMetaGetTypeDefFlags(CILMETASCOPE* scope, unsigned long idx, unsigned int token)
{
    void* imp;
    unsigned flags;
    if ((int)idx == -1) {
        imp = scope->import;
    } else {
        IMPNODE* n = scope->others;
        int i = (int)idx;
        for (; n != 0 && i != 0; i--)
            n = n->next;
        imp = n->import;
    }
    _ReadWriteBarrier();
    flags = 0;
    VT(imp, 0x30)(imp, token, 0, 0, 0, &flags, 0);
    return flags;
}

// 10b62cd0 193 bytes: is typedef 'ancestor' the direct base of typedef 'cls'
int __fastcall IMetaIsDirectAncestor(CILMETASCOPE* scope, unsigned int cls, CILMETASCOPE* scope2, unsigned int ancestor)
{
    unsigned ext;
    if ((ancestor & 0xffffff) != 0 && (cls & 0xffffff) != 0) {
        VT(scope->import, 0x30)(scope->import, cls, 0, 0, 0, 0, &ext);
        if ((ext & 0xff000000) == 0x1b000000) {
            unsigned long flags = 0;
            if (ooParentFromTypeSpec(scope->import, ext, &flags, &ext) < 0)
                IMETA_FATAL(0x618);
        }
        if ((ext & 0xffffff) != 0) {
            if ((ext & 0xff000000) == 0x01000000)
                ext = IMetaResolveTypeRef(scope, ext, scope2);
        }
        return ancestor == ext;
    }
    return 0;
}

// 10b62da0 106 bytes: the class token of a member (memberref/methoddef/fielddef)
unsigned int __fastcall IMetaGetClassFromMember(unsigned token, void* metav)
{
    CILMETASCOPE* scope = (CILMETASCOPE*)metav;
    unsigned cls;
    if ((token & 0xff000000) != 0x04000000 && (token & 0xff000000) != 0x06000000) {
        VT(scope->import, 0x7c)(scope->import, token, &cls, 0, 0, 0, 0, 0);          // GetMemberRefProps
        return cls;
    }
    VT(scope->import, 0xe0)(scope->import, token, &cls, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);  // GetMemberProps
    return cls;
}

// 10b62e10 180 bytes: find (in 'to') the typedef a type of 'from' names, falling back to ResolveTypeRef
unsigned int __fastcall IMetaFindTypeFromScope(CILMETASCOPE* to, CILMETASCOPE* from, unsigned int token)
{
    wchar_t name[0x1020];
    unsigned td;
    // from: GetTypeDefProps (+0x30)
    VT(from->import, 0x30)(from->import, token, name, 0x1020, 0, 0, 0);
    // to: FindTypeDefByName (+0x24), then ResolveTypeRef (+0xdc)
    if (VT(to->import, 0x24)(to->import, name, 0, &td) < 0) {
        if (VT(to->import, 0xdc)(to->import, 0, &name, &td) < 0)
            return 0;
    }
    return td;
}

// 10b62ed0 62 bytes: attribute flags of a member (GetMemberProps)
unsigned long __fastcall IMetaGetMemberFlags(CILMETASCOPE* scope, unsigned int member)
{
    unsigned flags = 0;
    VT(scope->import, 0xe0)(scope->import, member, 0, 0, 0, 0, &flags, 0, 0, 0, 0, 0, 0, 0);
    return flags;
}

// 10b62f10 559 bytes: the type signature that names a token (typedef/typeref/typespec/field/memberref) as a CORSIG,
// optionally prefixed by 'prefix' (a CorElementType modifier byte) when withPrefix
struct tagCORSIG* __fastcall IMetaGetTypeSigFromToken(struct tagMOD* mod, unsigned int token, int withPrefix, enum CorElementType prefix)
{
    unsigned type = token & 0xff000000;
    unsigned long len = 0;
    const unsigned char* sig = 0;
    unsigned cb = 0;
    unsigned long tmpWords[2];
    unsigned char* tmp = (unsigned char*)tmpWords;
    CORSIG* r;
    void* imp = *(void**)((char*)mod + 0x2f4);

    switch (type) {
    case 0x06000000:                                           // MethodDef: its signature
        VT(imp, 0x78)(imp, token, 0, 0, 0, 0, 0, &sig, &cb, 0, 0);
        len = cb;
        break;
    case 0x01000000:                                           // a class: ELEMENT_TYPE_CLASS/VALUETYPE + token
    case 0x02000000:
        {
            unsigned long n;
            if (ooTypeHasShortcut(*(OOHASH**)((char*)mod + 0x310), token, (unsigned*)tmp) != 0) {
                r = (CORSIG*)getmem(0, (withPrefix != 0) + 5);
                if (withPrefix != 0)
                    r->data[0] = (unsigned char)prefix;
                r->data[withPrefix != 0] = tmp[0];
                r->len = (withPrefix != 0) + 1;
                return r;
            }
            n = CorSigCompressToken(token, tmp);
            len = (withPrefix != 0) + 1 + n;
            r = (CORSIG*)getmem(0, len + 4);
            if (withPrefix != 0)
                r->data[0] = (unsigned char)prefix;
            r->data[withPrefix != 0] = (unsigned char)(0x12 - (ooTypeIsValueType(*(OOHASH**)((char*)mod + 0x310), token) != 0));
            memcpy(&r->data[(withPrefix != 0) + 1], tmp, n);
            r->len = len;
            return r;
        }
    case 0x04000000:                                           // FieldDef
        VT(imp, 0xe4)(imp, token, 0, 0, 0, 0, 0, &sig, &cb, 0, 0, 0);
        sig++;                                                 // skip the FIELD calling-convention byte
        len = 0xffffffff;
        break;
    case 0x0a000000:                                           // MemberRef
        VT(imp, 0x7c)(imp, token, 0, 0, 0, 0, &sig, &cb);
        if (*sig == 0x06)
            { sig++; len = 0xffffffff; }
        break;
    case 0x1b000000:                                           // TypeSpec
        VT(imp, 0xb0)(imp, token, &sig, &cb);
        break;
    default:
        return 0;
    }
    if (len == 0xffffffff)
        len = cb - 1;
    if (withPrefix != 0)
        len++;
    r = (CORSIG*)getmem(0, len + 4);
    if (withPrefix != 0)
        r->data[0] = (unsigned char)prefix;
    memcpy(&r->data[withPrefix != 0], sig, len - (withPrefix != 0));
    r->len = len;
    return r;
}

// 10b63140 120 bytes: CorElementType of a typespec (GENERICINST base: CLASS 0x12 / VALUETYPE 0x11 ... returned as 0x14/0x15)
enum CorElementType __fastcall IMetaGetBaseTypeFromTypeSpec(CILMETASCOPE* scope, unsigned int token, unsigned int* pBase)
{
    const unsigned char* sig;
    unsigned cb;
    unsigned long n;
    unsigned long e, d;
    long hr = VT(scope->import, 0xb0)(scope->import, token, &sig, &cb);  // GetTypeSpecFromToken
    if (hr >= 0) {
        n = IMetaSkipSigModifier(sig, cb);
        e = sig[n];
        d = e;
        d -= 0x14;
        if (d == 0 || (d - 1) != 0)                                        // compare by subtraction: sub/je/sub/jne
            return (enum CorElementType)0x14;
        CorSigUncompressToken(sig + n + 2, pBase);                       // ELEMENT_TYPE_GENERICINST
        return (enum CorElementType)0x15;
    }
    IMETA_FATAL(0x6f6);                                                 // rare case last
}

// 10b631c0 287 bytes: the generic method token behind a memberref whose parent is a (generic instantiation) typespec
unsigned int __fastcall IMetaGetTokenFromMemberRef(CILMETASCOPE* scope, unsigned int token)
{
    wchar_t buf[0x101e];
    unsigned parent, found, base;
    const unsigned char* pSig;
    unsigned cb;
    unsigned type;
    long hr;
    // GetMemberRefProps (+0x7c)
    VT(scope->import, 0x7c)(scope->import, token, &parent, buf, 0x101e, 0, &pSig, &cb);
    type = parent & 0xff000000;
    switch (type) {
    case 0x06000000:
    case 0x04000000:
        return parent;
    case 0x01000000:
        return 0;
    case 0x1b000000:
        if (IMetaGetBaseTypeFromTypeSpec(scope, parent, &base) != 0x15)
            return parent;
        parent = base;
        break;
    }
    // FindMemberRef/FindMember by name (+0x68) in the base type
    hr = VT(scope->import, 0x68)(scope->import, parent, buf, 0, 0x101e, &cb, &found);
    return hr == 0x80131130 ? 0 : found;
}

// 10b632e0 35 bytes: typedef, typeref or typespec token
__declspec(noinline) int __fastcall IMetaIsTypeToken(unsigned int token)
{
    unsigned t = token & 0xff000000;
    return t == 0x01000000 || t == 0x02000000 || t == 0x1b000000;
}

// 10b63310 92 bytes: does the class (idx = module, -1 main) have a .cctor
int __fastcall IMetaTypeHasCCTor(CILMETASCOPE* scope, int idx, unsigned int td)
{
    void* imp;
    unsigned md = 0x06000000;
    if (idx == -1) {
        imp = scope->import;
    } else {
        IMPNODE* n = scope->others;
        for (; n != 0 && idx != 0; idx--)
            n = n->next;
        imp = n->import;
    }
    VT(imp, 0x6c)(imp, td, L".cctor", 0, 0, &md);                       // FindMethod
    return (md & 0xffffff) != 0;
}

// 10b63370 102 bytes: does the member's class carry a class-level security check (tdHasSecurity 0x40000)
int __fastcall IMetaHasClassSecurityCheckHelper(CILMETASCOPE* scope, unsigned int member)
{
    extern unsigned __fastcall IMetaGetClassFromMember(unsigned token, void* meta);
    unsigned cls = IMetaGetClassFromMember(member, scope);
    unsigned flags;
    if ((cls & 0xff000000) == 0x01000000)
        cls = IMetaResolveTypeRef(scope, cls, scope);
    if (cls != 0 && (cls & 0xff000000) == 0x02000000) {
        VT(scope->import, 0x30)(scope->import, cls, 0, 0, 0, &flags, 0);
        if (flags & 0x40000)
            return 1;
    }
    return 0;
}

// 10b633e0 49 bytes: method implementation flags miSecurityMitigations (0x4000)?
int __fastcall IMetaHasSecurityCheck(CILMETASCOPE* scope, unsigned int method)
{
    unsigned implFlags;
    VT(scope->import, 0x78)(scope->import, method, 0, 0, 0, 0, &implFlags, 0, 0, 0, 0);
    return implFlags & 0x4000;
}

// 10b63420 182 bytes: may the callee be inlined into the caller as far as declarative security is concerned
int __fastcall IMetaCanInlineSecurity(CILMETASCOPE* callerScope, unsigned int caller, CILMETASCOPE* calleeScope, unsigned int callee)
{
    unsigned attr = 0;
    VT(callerScope->import, 0x78)(callerScope->import, caller, 0, 0, 0, 0, &attr, 0, 0, 0, 0);
    if ((attr & 0x2004000) == 0 && IMetaHasClassSecurityCheckHelper(callerScope, caller) == 0) {
        unsigned attr2 = 0;
        VT(calleeScope->import, 0x78)(calleeScope->import, callee, 0, 0, 0, 0, &attr2, 0, 0, 0, 0);
        if (IMetaHasClassSecurityCheckHelper(calleeScope, callee) == 0) {
            CorSigUncompressData(0, 0);     // [uncertain] the original calls it for its side-effect-free length
            return 1;
        }
    }
    return 0;
}

//==============================================================================================================

// 10b634e0 205 bytes: scan leading custom modifiers (CMOD_OPT/REQD) for a PINNED (0x45) one; returns its position
#pragma inline_depth(0)
int __fastcall IMetaFindPinnedInSigModifier(const unsigned char* sig, unsigned long cb, const unsigned char** pEnd, unsigned long* pLen)
{
    unsigned long left = cb;
    unsigned long n;
    for (;;) {
        unsigned long val = 0;
        n = 0;
        if (CorSigUncompressDataEx(sig, &val, &n) < 0)
            n = 0xffffffff;
        if (val == 0x45)                                    // ELEMENT_TYPE_PINNED
            break;
        if (val & 0x40) {
            if (n > left)
                IMETA_FATAL(0x811);
        } else {
            unsigned tk;
            if (val != 0x1f && val != 0x20)                 // CMOD_REQD / CMOD_OPT
                return 0;
            n += CorSigUncompressToken(sig + n, &tk);
            if (n > left)
                IMETA_FATAL(0x81e);
        }
        left -= n;
        sig += n;
    }
    if (pEnd != 0)
        *pEnd = sig;
    if (pLen != 0)
        *pLen = n;
    return 1;
}
#pragma inline_depth()

// 10b635b0 194 bytes: length in bytes of the custom modifiers (CMOD_OPT/REQD with a token, or flagged 0x40) at the head
unsigned long __fastcall IMetaSkipSigModifier(const unsigned char* sig, unsigned long cb)
{
    unsigned long val = 0;
    unsigned long n = CorSigUncompressData(sig, &val);
    if ((val & 0x40) != 0) {
        if (n <= cb)
            return n + IMetaSkipSigModifier(sig + n, cb - n);
        IMETA_FATAL(0x830);
    }
    if (val != 0x1f && val != 0x20)
        return 0;
    {
        unsigned tk;
        n += CorSigUncompressToken(sig + n, &tk);
    }
    if (n <= cb)
        return n + IMetaSkipSigModifier(sig + n, cb - n);
    IMETA_FATAL(0x83f);
    return 0;
}

// 10b63680 108 bytes: the element type after the modifiers; *pOff = modifier length
enum CorElementType __fastcall IMetaPeekElementType(const unsigned char* sig, unsigned long cb, unsigned long* pOff)
{
    unsigned long et = 0;
    unsigned long n;
    unsigned long skip = IMetaSkipSigModifier(sig, cb);
    *pOff = skip;
    n = CorSigUncompressData(sig + skip, &et);
    if (skip + n > cb)
        IMETA_FATAL(0x84d);
    return (enum CorElementType)et;
}

// 10b636f0 620 bytes: length of one type (after its modifiers) in a signature
unsigned long __fastcall IMetaSkipSubSignature(const unsigned char* sig, unsigned long cb)
{
    unsigned long off;
    int et;
    unsigned long val = 0, n, rank;
    unsigned long pos;
    et = IMetaPeekElementType(sig, cb, &off);
    n = CorSigUncompressData(sig + off, &val);
    pos = off + n;
    if (cb < pos)
        IMETA_FATAL(0x85a);
    if (et < 0xf || et == 0x18 || et == 0x19 || et == 0x16 || et == 0x1c) {
        // primitive types: nothing follows
    } else {
        switch (et) {
        case 0x0f: case 0x10: case 0x1d:                    // PTR, BYREF, SZARRAY: one more type
            pos += IMetaSkipSubSignature(sig + pos, cb - pos);
            break;
        case 0x11: case 0x12: {                             // VALUETYPE, CLASS: a typedef-or-ref token
            unsigned tk;
            pos += CorSigUncompressToken(sig + pos, &tk);
            break;
        }
        case 0x13: case 0x1e: {                             // VAR, MVAR: a number
            int i;
            pos += CorSigUncompressSignedInt(sig + pos, &i);
            break;
        }
        case 0x14: {                                        // ARRAY: type, rank, sizes, lower bounds
            unsigned long k, sz;
            pos += IMetaSkipSubSignature(sig + pos, cb - pos);
            pos += CorSigUncompressData(sig + pos, &rank);
            if (rank == 0)
                IMETA_FATAL(0x895);
            pos += CorSigUncompressData(sig + pos, &k);     // number of sizes
            for (; k != 0; k--)
                pos += CorSigUncompressData(sig + pos, &sz);
            pos += CorSigUncompressData(sig + pos, &k);     // number of lower bounds
            for (; k != 0; k--) {
                int lb;
                pos += CorSigUncompressSignedInt(sig + pos, &lb);
            }
            break;
        }
        case 0x15: {                                        // GENERICINST: type, count, args
            unsigned long cnt;
            pos += IMetaSkipSubSignature(sig + pos, cb - pos);
            pos += CorSigUncompressData(sig + pos, &cnt);
            for (; cnt != 0; cnt--)
                pos += IMetaSkipSubSignature(sig + pos, cb - pos);
            break;
        }
        case 0x1b: {                                        // FNPTR: a method signature
            unsigned long cc, np;
            pos += CorSigUncompressData(sig + pos, &cc);
            pos += CorSigUncompressData(sig + pos, &np);
            pos += IMetaSkipSubSignature(sig + pos, cb - pos);
            for (; np != 0; np--)
                pos += IMetaSkipSubSignature(sig + pos, cb - pos);
            break;
        }
        default:
            IMETA_FATAL(0x865);
        }
    }
    if (pos <= cb)
        return pos;
    IMETA_FATAL(0x8c4);
    return 0;
}

// 10b63960 214 bytes: copy one type (with any pinned modifier in front) into a new CORSIG; returns the bytes consumed
unsigned long __fastcall IMetaGetTypeSig(const unsigned char* sig, unsigned long cb, CORSIG** out, int pool)
{
    const unsigned char* pin = 0;
    unsigned long pinLen = 0;
    int pinned = IMetaFindPinnedInSigModifier(sig, cb, &pin, &pinLen);
    unsigned long mod = IMetaSkipSigModifier(sig, cb);
    const unsigned char* body = sig + mod;
    unsigned long sub = IMetaSkipSubSignature(body, cb - mod);
    unsigned long total = sub + mod;
    CORSIG* r = (CORSIG*)getmem(pool, total + 4);
    unsigned long len;
    if (pinned == 0)
        pinLen = 0;
    else
        memcpy(r->data, pin, pinLen);
    len = sub + pinLen;
    r->len = len;
    if (len == 0)
        IMETA_FATAL(0x8e3);
    memcpy(r->data + pinLen, body, len - pinLen);
    *out = r;
    return total;
}

// 10b63a40 1832 bytes: translate a token of scope 'src' into the token naming the same thing in scope 'dst' (defining
// it there when needed): modules, typedefs/typerefs, methods/fields, memberrefs, assemblyrefs, methodspecs
unsigned int __fastcall IMetaGetTokenFromScope(CILMETASCOPE* src, CILMETASCOPE* dst, unsigned int tk)
{
    wchar_t name[0x1020 / 2];
    unsigned result = 0;
    unsigned type = tk & 0xff000000;
    long hr;

    if ((tk & 0xffffff) == 0)
        return 0;

    switch (type) {                                                     // [codegen 10] original's decision tree
    case 0x00000000:                                                    // Module -> ModuleRef
        // GetModuleRefProps (+0xa8) on src, DefineModuleRef (+0x60) on dst
        hr = VT(src->import, 0xa8)(src->import, tk, name, 0x1020, 0);
        if (hr < 0)
            IMETA_FATAL(0x900);
        hr = VT(dst->emit, 0x60)(dst->emit, name, &result);
        if (hr < 0)
            IMETA_FATAL(0x903);
        break;
    case 0x01000000: case 0x02000000: {                                 // TypeRef / TypeDef
        unsigned flags = 0, resScope = 0, newScope;
        if (type == 0x02000000) {
            hr = VT(src->import, 0x30)(src->import, tk, name, 0x1020, 0, &flags, 0);     // GetTypeDefProps
            if (hr < 0)
                IMETA_FATAL(0x90c);
            if ((flags & 7) < 2) {
                resScope = 0;
            } else {                                                    // nested: the enclosing class
                hr = VT(src->import, 0xf8)(src->import, tk, &resScope);
                if (hr < 0)
                    IMETA_FATAL(0x911);
            }
        } else {
            hr = VT(src->import, 0x38)(src->import, tk, &resScope, name, 0x1020, 0);      // GetTypeRefProps
            if (hr < 0)
                IMETA_FATAL(0x91c);
        }
        newScope = resScope;
        if (src != dst)
            newScope = IMetaGetTokenFromScope(src, dst, resScope);
        if (newScope != 0 && (newScope & 0xff000000) == 0x02000000) {
            unsigned tr2 = IMetaGetTokenFromScope(dst, dst, newScope);
            hr = VT(dst->emit, 0x30)(dst->emit, tr2, name, &newScope);          // DefineTypeRefByName
            if (hr < 0)
                IMETA_FATAL(0x935);
        }
        hr = VT(dst->emit, 0x30)(dst->emit, newScope, name, &result);
        if (hr < 0)
            IMETA_FATAL(0x939);
        break;
    }
    case 0x04000000: case 0x06000000: {                                 // FieldDef / MethodDef -> MemberRef
        unsigned cls = 0, cbSig = 0, tkNew;
        const unsigned char* sig = 0;
        const unsigned char* newSig = 0;
        unsigned long newCb = 0;
        // GetMemberProps (+0xe0)
        hr = VT(src->import, 0xe0)(src->import, tk, &cls, name, 0x1020, 0, 0, &sig, &cbSig, 0, 0, 0, 0, 0);
        if (hr < 0)
            IMETA_FATAL(0x97d);
        tkNew = IMetaGetTokenFromScope(src, dst, cls);
        IMetaCopyMethodSig(src, dst, sig, &newSig, cbSig, &newCb);
        hr = VT(dst->emit, 0x38)(dst->emit, tkNew, name, newSig, newCb, &result);      // DefineMemberRef
        if (hr < 0)
            IMETA_FATAL(0x986);
        break;
    }
    case 0x0a000000: {                                                  // MemberRef
        unsigned cls = 0, cbSig = 0, tkNew;
        const unsigned char* sig = 0;
        const unsigned char* newSig = 0;
        unsigned long newCb = 0;
        hr = VT(src->import, 0x7c)(src->import, tk, &cls, name, 0x1020, 0, &sig, &cbSig);   // GetMemberRefProps
        if (hr < 0)
            IMETA_FATAL(0x98c);
        tkNew = IMetaGetTokenFromScope(src, dst, cls);
        IMetaCopyMethodSig(src, dst, sig, &newSig, cbSig, &newCb);
        hr = VT(dst->emit, 0x38)(dst->emit, tkNew, name, newSig, newCb, &result);
        if (hr < 0)
            IMETA_FATAL(0x995);
        break;
    }
    case 0x23000000: {                                                  // AssemblyRef
        ASSEMBLYMETADATA md;
        const unsigned char* key = 0;
        const unsigned char* hash = 0;
        unsigned cbKey = 0, cbHash = 0, flags = 0, cch = 0;
        if (src->asmimport == 0) {
            hr = VT(src->import, 0)(src->import, &IID_IMetaDataAssemblyImport, &src->asmimport);
            if (hr < 0)
                IMETA_FATAL(0x948);
        }
        memset(&md, 0, sizeof(md));
        // first pass: sizes of the locale and name buffers (GetAssemblyRefProps, +0x10)
        hr = VT(src->asmimport, 0x10)(src->asmimport, tk, 0, 0, 0, 0, 0, &md, 0, 0, 0);
        if (hr < 0)
            IMETA_FATAL(0x956);
        md.locale = md.cbLocale ? (wchar_t*)_alloca(md.cbLocale * 2) : 0;
        hr = VT(src->asmimport, 0x10)(src->asmimport, tk, &key, &cbKey, name, 0x1020, &cch, &md, &hash, &cbHash, &flags);
        if (hr < 0)
            IMETA_FATAL(0x963);
        if (dst->asmemit == 0) {
            hr = VT(dst->emit, 0)(dst->emit, &IID_IMetaDataAssemblyEmit, &dst->asmemit);
            if (hr < 0)
                IMETA_FATAL(0x968);
        }
        // DefineAssemblyRef (+0x10)
        hr = VT(dst->asmemit, 0x10)(dst->asmemit, key, cbKey, name, &md, hash, cbHash, flags, &result);
        if (hr < 0)
            IMETA_FATAL(0x971);
        break;
    }
    case 0x2b000000: {                                                  // MethodSpec
        unsigned parent = 0, cbSig = 0, tkNew;
        const unsigned char* sig = 0;
        const unsigned char* newSig = 0;
        unsigned long newCb = 0;
        if (MetaV1 != 0)
            fatal(0x162);
        hr = VT(src->import, 0x10c)(src->import, tk, &parent, &sig, &cbSig);     // GetMethodSpecProps
        if (hr < 0)
            IMETA_FATAL(0x99e);
        tkNew = IMetaGetTokenFromScope(src, dst, parent);
        IMetaCopyMethodSig(src, dst, sig, &newSig, cbSig, &newCb);
        hr = VT(dst->emit, 0xd0)(dst->emit, tkNew, newSig, newCb, &result);      // DefineMethodSpec
        if (hr < 0)
            IMETA_FATAL(0x9a7);
        break;
    }
    default:
        IMETA_FATAL(0x9bf);
    }
    return result;
}

// 10b64170 129 bytes: copy a compressed typedef/ref token of a signature across scopes; appends to *outcb
unsigned long __fastcall IMetaCopySigToken(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out,
                                           unsigned long cb, unsigned long* outcb)
{
    unsigned long n, v = 0;
    unsigned long w;
    unsigned type;
    unsigned tk;
    if (CorSigUncompressDataEx(sig, &v, &n) < 0)                         // 4-arg form: no wrapper zero-local
        n = 0xffffffff;
    type = CorTokenTypeTab[v & 3];                                      // named: load table value into a register
    tk = (v >> 2) | type;
    if (n <= cb) {
        tk = IMetaGetTokenFromScope(src, dst, tk);
        w = CorSigCompressToken(tk, out + *outcb);
        *outcb += w;
        return n;
    }
    IMETA_FATAL(0x9d0);                                                 // rare case last
}

// 10b64200 283 bytes: copy the custom modifiers at the head of a type, translating tokens
unsigned long __fastcall IMetaCopySigModifier(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out,
                                              unsigned long cb, unsigned long* outcb)
{
    unsigned long val;
    int n = (int)CorSigUncompressData(sig, &val);
    if ((val & 0x40) != 0) {
        memcpy(out + *outcb, sig, n);
        *outcb += n;
        if (cb < n)
            IMETA_FATAL(0x9ec);
    } else {
        if (val != 0x1f && val != 0x20)
            return 0;
        memcpy(out + *outcb, sig, n);
        *outcb += n;
        n += IMetaCopySigToken(src, dst, sig + n, out, cb - n, outcb);
        if (cb < n)
            IMETA_FATAL(0xa00);
    }
    return n + IMetaCopySigModifier(src, dst, sig + n, out, cb - n, outcb);
}

// 10b64320 128 bytes: copy the modifiers and the element-type byte of a type; the element type goes out in *pEt
unsigned long __fastcall IMetaCopyElementType(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out,
                                              unsigned long cb, unsigned long* outcb, enum CorElementType* pEt)
{
    unsigned long m = IMetaCopySigModifier(src, dst, sig, out, cb, outcb);
    unsigned long n = CorSigUncompressData(sig + m, (unsigned long*)pEt);
    memcpy(out + *outcb, sig + m, n);
    *outcb += n;
    if (m + n > cb)
        IMETA_FATAL(0xa18);
    return m + n;
}

// 10b643a0 1020 bytes: copy one type (the sub-signature walker's twin: copies bytes, translating tokens)
unsigned long __fastcall IMetaCopySubSignature(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out,
                                               unsigned long cb, unsigned long* outcb)
{
    int et = 0;
    unsigned long pos = IMetaCopyElementType(src, dst, sig, out, cb, outcb, (enum CorElementType*)&et);
    if (et < 0xf || et == 0x18 || et == 0x19 || et == 0x16 || et == 0x1c) {
        // primitive: done
    } else {
        switch (et) {
        case 0x0f: case 0x10: case 0x1d:
            pos += IMetaCopySubSignature(src, dst, sig + pos, out, cb - pos, outcb);
            break;
        case 0x11: case 0x12:
            pos += IMetaCopySigToken(src, dst, sig + pos, out, cb - pos, outcb);
            break;
        case 0x13: case 0x1e: {
            int i;
            unsigned long n = CorSigUncompressSignedInt(sig + pos, &i);
            memcpy(out + *outcb, sig + pos, n);
            pos += n;
            *outcb += n;
            break;
        }
        case 0x14: {                                        // ARRAY
            unsigned long rank, k, n, v;
            pos += IMetaCopySubSignature(src, dst, sig + pos, out, cb - pos, outcb);
            n = CorSigUncompressData(sig + pos, &rank);
            if (rank == 0)
                IMETA_FATAL(0xa64);
            memcpy(out + *outcb, sig + pos, n);
            *outcb += n;
            pos += n;
            n = CorSigUncompressData(sig + pos, &k);        // number of sizes
            memcpy(out + *outcb, sig + pos, n);
            *outcb += n;
            pos += n;
            for (; k != 0; k--) {
                n = CorSigUncompressData(sig + pos, &v);
                memcpy(out + *outcb, sig + pos, n);
                *outcb += n;
                pos += n;
            }
            n = CorSigUncompressData(sig + pos, &k);        // number of lower bounds
            memcpy(out + *outcb, sig + pos, n);
            *outcb += n;
            pos += n;
            for (; k != 0; k--) {
                int lb;
                n = CorSigUncompressSignedInt(sig + pos, &lb);
                memcpy(out + *outcb, sig + pos, n);
                *outcb += n;
                pos += n;
            }
            break;
        }
        case 0x15: {                                        // GENERICINST
            unsigned long cnt = 0, n;
            pos += IMetaCopySubSignature(src, dst, sig + pos, out, cb - pos, outcb);
            n = CorSigUncompressData(sig + pos, &cnt);
            memcpy(out + *outcb, sig + pos, n);
            *outcb += n;
            pos += n;
            for (; cnt != 0; cnt--)
                pos += IMetaCopySubSignature(src, dst, sig + pos, out, cb - pos, outcb);
            break;
        }
        case 0x1b: {                                        // FNPTR
            unsigned long cc = 0, np, n;
            n = CorSigUncompressData(sig + pos, &cc);
            memcpy(out + *outcb, sig + pos, n);
            *outcb += n;
            pos += n;
            n = CorSigUncompressData(sig + pos, &np);
            memcpy(out + *outcb, sig + pos, n);
            *outcb += n;
            pos += n;
            pos += IMetaCopySubSignature(src, dst, sig + pos, out, cb - pos, outcb);
            for (; np != 0; np--)
                pos += IMetaCopySubSignature(src, dst, sig + pos, out, cb - pos, outcb);
            break;
        }
        default:
            IMETA_FATAL(0xa30);
        }
    }
    if (pos <= cb)
        return pos;
    IMETA_FATAL(0xab6);
    return 0;
}

// 10b647a0 81 bytes: modifiers, then the type
unsigned long __fastcall IMetaCopyTypeSig(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, const unsigned char* out,
                                          unsigned long cb, unsigned long* outcb)
{
    unsigned long m = IMetaCopySigModifier(src, dst, sig, (unsigned char*)out, cb, outcb);
    return m + IMetaCopySubSignature(src, dst, sig + m, (unsigned char*)out, cb - m, outcb);
}

// 10b64800 177 bytes: copy a whole type signature of 'cb' bytes into a getmem'd buffer (<= 1000 bytes); *pOut = the copy
#pragma inline_depth(0)
unsigned long __fastcall IMetaCopySig(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, const unsigned char** pOut,
                                       unsigned long cb, unsigned long* outcb)
{
    unsigned char tmp[2008];
    unsigned long n;
    if (cb > 1000)
        IMETA_FATAL(0xad0);
    *outcb = 0;
    n = IMetaCopyTypeSig(src, dst, sig, tmp, cb, outcb);
    if (n != cb)
        IMETA_FATAL(0xad6);
    *pOut = (const unsigned char*)getmem(7, *outcb);
    memcpy((void*)*pOut, tmp, *outcb);
    return n;
}
#pragma inline_depth()

// 10b648c0 651 bytes: copy a method signature (calling convention, [generic count], parameter count, return type,
// parameters), translating every token; the copy goes to a getmem'd buffer in *pOut
#pragma inline_depth(0)
unsigned long __fastcall IMetaCopyMethodSig(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, const unsigned char** pOut,
                                            unsigned long cb, unsigned long* outcb)
{
    unsigned char tmp[2008];
    unsigned long pos, cc = 0, np = 0, gen = 0, n;
    if (cb <= 1000) {
        *outcb = 0;
        n = CorSigUncompressData(sig, &cc);
        pos = n;
        if (cc < 0x80)
            tmp[0] = (unsigned char)cc, *outcb = 1;
        else
            *outcb = CorSigCompressData(cc, tmp);
        if (cc & 0x10) {                                    // generic parameter count
            n = CorSigUncompressData(sig + pos, &gen);
            pos += n;
            if (gen < 0x80)
                tmp[*outcb] = (unsigned char)gen, *outcb += 1;
            else
                *outcb += CorSigCompressData(gen, tmp + *outcb);
        }
        if (cc == 0x0a) {                                   // LOCAL_SIG: count then types
            unsigned long cnt = 0;
            n = CorSigUncompressData(sig + pos, &cnt);
            pos += n;
            tmp[*outcb] = 0x0a;
            *outcb += 1;
            for (; cnt != 0; cnt--)
                pos += IMetaCopyTypeSig(src, dst, sig + pos, tmp, cb - pos, outcb);
            np = 0xffffffff;
        }
        n = CorSigUncompressData(sig + pos, &np);           // parameter count
        pos += n;
        if (np < 0x80)
            tmp[*outcb] = (unsigned char)np, *outcb += 1;
        else
            *outcb += CorSigCompressData(np, tmp + *outcb);
        if (cc != 0x07) {                                   // not a field/local-var signature: a return type
            pos += IMetaCopyTypeSig(src, dst, sig + pos, tmp, cb - pos, outcb);
        }
        for (; np != 0; np--)
            pos += IMetaCopyTypeSig(src, dst, sig + pos, tmp, cb - pos, outcb);
        if (pos != cb)
            IMETA_FATAL(0xb13);
        *pOut = (const unsigned char*)getmem(7, *outcb);
        memcpy((void*)*pOut, tmp, *outcb);
        return cb;
    }
    IMETA_FATAL(0xae7);
}
#pragma inline_depth()

// 10b64b50 83 bytes: copy a CORSIG (length-prefixed) into scope 'dst'; returns the new CORSIG in the given pool
struct tagCORSIG* __fastcall IMetaCopyCorSigToScope(CILMETASCOPE* src, CILMETASCOPE* dst, struct tagCORSIG* sig, int pool)
{
    const unsigned char* copy;
    volatile unsigned long cb;
    struct tagCORSIG* r;
    IMetaCopySig(src, dst, sig->data, &copy, sig->len, (unsigned long*)&cb);
    r = (struct tagCORSIG*)getmem(pool, cb + 4);
    memcpy(r->data, copy, cb);
    r->len = cb;
    return r;
}

// 10b64bb0 160 bytes: CorCallingConvention -> c2 calling-convention code (0/10 default 0xc, 5 vararg 0x4c, C 0, stdcall 0x10,
// thiscall 0x14, fastcall 4)
// @ 0x10b64bb0 IMetaMapCallConv
static unsigned IMetaMapCallConv(unsigned cc)
{
    switch (cc) {
    case 0: case 10:
        return 0xc;
    case 5:
        return 0x4c;
    case 6: case 7: case 8:
        IMETA_FATAL(0xb3c);
    }
    switch (cc) {
    case 1: return 0;
    case 2: return 0x10;
    case 3: return 0x14;
    case 4: return 4;
    default:
        IMETA_FATAL(0xb4b);
    }
    return 0;
}

// 10b64c50 800 bytes: c2 type class and size of a signature's element type; returns 1 when it is a scalar
int __fastcall IMetaConvertCorElemType(CILMETASCOPE* scope, const unsigned char* sig, unsigned long cb, unsigned int* pKind, unsigned int* pSize)
{
    unsigned long skip = IMetaSkipSigModifier(sig, cb);
    unsigned long et = 0, n;
    n = CorSigUncompressData(sig + skip, &et);
    switch (et) {                                       // [codegen 10] case order/values from the original jump table
    case 0x01: *pKind = 7;   *pSize = 0; return 1;      // VOID
    case 0x02: *pKind = 2; *pSize = 1; return 1;        // BOOLEAN
    case 0x03: *pKind = 2; *pSize = 2; return 1;        // CHAR
    case 0x04: *pKind = 1; *pSize = 1; return 1;        // I1
    case 0x05: *pKind = 1; *pSize = 2; return 1;
    case 0x06: *pKind = 1; *pSize = 4; return 1;
    case 0x07: *pKind = 2; *pSize = 4; return 1;
    case 0x08: *pKind = 1; *pSize = 8; return 1;
    case 0x09: *pKind = 2; *pSize = 8; return 1;
    case 0x0a: case 0x18: *pKind = 1; *pSize = 4; return 1; // I8, I
    case 0x0b: case 0x19: *pKind = 2; *pSize = 4; return 1; // U8, U
    case 0x0c: *pKind = 5; *pSize = 4; return 1;        // R4
    case 0x0d: *pKind = 5; *pSize = 8; return 1;        // R8
    case 0x0e: *pKind = 0xc; *pSize = 4; return 0;      // STRING
    case 0x0f: case 0x10: case 0x1b: *pKind = 3; *pSize = 4; return 0;  // PTR, BYREF, FNPTR
    case 0x13: case 0x15: case 0x1e: *pKind = 0xe; *pSize = 0; return 0; // VAR, GENERICINST, MVAR
    case 0x12: case 0x14: case 0x1c: case 0x1d:        // CLASS, ARRAY, OBJECT, SZARRAY
        *pKind = 0xc; *pSize = 4; return 0;
    case 0x11: {                                        // VALUETYPE
        unsigned tk;
        *pKind = 6;
        CorSigUncompressToken(sig + skip + n, &tk);
        *pSize = IMetaGetClassSize(scope, tk);
        return 0;
    }
    case 0x16: *pKind = 6; *pSize = 8; return 0;        // TYPEDBYREF
    default:
        IMETA_FATAL(0xbc7);
    }
    return 0;
}

// 10b64f70 616 bytes: parse a method signature header: calling convention, argument count, this flag, and the return
// type (as a CORSIG, kind and size)
#pragma inline_depth(0)
unsigned long __fastcall IMetaGetSigInfo(CILMETASCOPE* scope, const unsigned char* sig, unsigned long cb, unsigned int* pKind,
                                         unsigned int* pSize, CORSIG** pRet, unsigned int* pCC, int* pNArgs, int* pHasThis, int pool)
{
    unsigned long cc = 0, np = 0, n;
    unsigned long pos, left;
    unsigned hasThis;
    n = CorSigUncompressData(sig, &cc);
    if (cb < n)
        IMETA_FATAL(0xc56);
    pos = n;
    left = cb - n;
    if (pCC != 0)
        *pCC = IMetaMapCallConv(cc & 0xf);
    hasThis = (cc >> 5) & 1;
    if (pHasThis != 0)
        *pHasThis = hasThis;
    if (cc & 0x10) {                                        // generic parameter count: skip
        unsigned long g = 0;
        n = CorSigUncompressData(sig + pos, &g);
        if (left < n)
            IMETA_FATAL(0xc65);
        pos += n;
        left -= n;
    }
    if (cc == 0x0a) {                                       // LOCAL_SIG: skip the locals
        unsigned long cnt = 0;
        n = CorSigUncompressData(sig + pos, &cnt);
        if (left < n)
            IMETA_FATAL(0xc6e);
        pos += n;
        left -= n;
        while (cnt != 0) {
            unsigned long m, t;
            cnt--;
            m = IMetaSkipSigModifier(sig + pos, left);
            if (left < m)
                IMETA_FATAL(0xc76);
            left -= m;
            t = IMetaSkipSubSignature(sig + pos + m, left);
            if (left < t)
                IMETA_FATAL(0xc7b);
            pos += m + t;
            left -= t;
        }
        np = 0xffffffff;
    }
    n = CorSigUncompressData(sig + pos, &np);
    if (left < n)
        IMETA_FATAL(0xc83);
    left -= n;
    pos += n;
    if (pNArgs != 0)
        *pNArgs = (int)np + (hasThis != 0);
    if (cc != 7) {                                          // return type
        CORSIG* ret = 0;
        unsigned long t = IMetaGetTypeSig(sig + pos, pool, &ret, pool);   // [uncertain: cb argument]
        if (left < t)
            IMETA_FATAL(0xc8e);
        pos += t;
        if (pKind != 0 && pSize != 0)
            IMetaConvertCorElemType(scope, ret->data, ret->len, pKind, pSize);
        if (pRet != 0)
            *pRet = ret;
    }
    return pos;
}
#pragma inline_depth()

// 10b651e0 467 bytes: size of a valuetype: the explicit class layout when it has one, else the sum of its instance fields
unsigned int __fastcall IMetaGetClassSize(CILMETASCOPE* scope, unsigned long token)
{
    unsigned total = 0;
    unsigned flags = 0, classSize;
    unsigned henum = 0, count = 0, idx = 0;
    unsigned fields[100];
    void* imp;
    if ((token & 0xff000000) != 0x06000000 && (token & 0xff000000) != 0x02000000)
        return 1;
    imp = scope->import;
    VT(imp, 0x30)(imp, token, 0, 0, 0, &flags, 0);          // GetTypeDefProps
    if ((flags & 0x18) != 0 &&
        VT(imp, 0x94)(imp, token, 0, 0, 0, &classSize) >= 0)    // GetClassLayout
        return classSize;
    for (;;) {
        if (henum == 0 || idx >= count) {
            if (VT(imp, 0x50)(imp, &henum, token, fields, 100, &count) < 0)       // EnumFields
                IMETA_FATAL(0xcca);
            if (count == 0) {
                if (henum != 0)
                    VT(imp, 0xc)(imp, henum);               // CloseEnum
                return total;
            }
            idx = 0;
        }
        {
            unsigned fld = fields[idx++];
            unsigned attr = 0, cbSig = 0;
            const unsigned char* sig = 0;
            unsigned long dummy = 0;
            unsigned long n, m;
            unsigned kind = 0, size = 0;
            if (VT(imp, 0xe4)(imp, fld, 0, 0, 0, 0, &attr, &sig, &cbSig, 0, 0, 0) < 0)   // GetFieldProps
                IMETA_FATAL(0xcd4);
            n = CorSigUncompressData(sig, &dummy);          // skip the FIELD calling-convention byte
            m = IMetaSkipSigModifier(sig + n, cbSig - n);
            if ((attr & 0x10) == 0) {                       // instance field
                IMetaConvertCorElemType(scope, sig + n + m, cbSig - n - m, &kind, &size);
                total += size;
            }
        }
    }
}

// 10b653c0 70 bytes: CorSigUncompressToken
unsigned long __fastcall CorSigUncompressToken(const unsigned char* p, unsigned int* pOut)
{
    unsigned long v = 0;
    unsigned long n = CorSigUncompressData(p, &v);
    *pOut = (v >> 2) | CorTokenTypeTab[v & 3];
    return n;
}

// 10b653c0 70 bytes: the same code, second name (identical COMDAT)
__declspec(noinline) unsigned long __fastcall IMetaCorSigUncompressToken(unsigned char* p, unsigned int* pOut)
{
    return CorSigUncompressToken(p, pOut);
}

//==============================================================================================================

// 10b65410 270 bytes: initialize COM, create the dispenser, open the scope, create the symbol reader
void __fastcall IMetaExeReadInit(CILMETASCOPE* scope, unsigned short* path, void* data, unsigned long cb)
{
    void* reader;
    long hr;
    unsigned asmTok;
    scope->flags |= 1;
    if (CoInitialize(0) < 0)
        fatal(0x161);
    if (CoCreateInstance(&CLSID_CorMetaDataDispenser, 0, 1, &IID_IMetaDataDispenserEx, &MetaDispenser) < 0)
        fatal(0x161);
    IMetaOpenScope(scope, (char*)data, cb);
    if (CoCreateInstance(&CLSID_CorSymReader, 0, 1, &IID_ISymUnmanagedReader, &reader) < 0)
        fatal(0x161);
    // ISymUnmanagedReader::Initialize (+0xc) with the import interface
    hr = VT(reader, 0xc)(reader, scope->import, path, 0, &scope->symreader);
    if (hr < 0 && scope->symreader != 0) {
        COMRELEASE(scope->symreader);
        scope->symreader = 0;
    }
    COMRELEASE(reader);
    if (VT(scope->import, 0)(scope->import, &IID_IMetaDataAssemblyImport, &scope->asmimport) >= 0) {
        hr = VT(scope->asmimport, 0x30)(scope->asmimport, &asmTok);
        if (hr < 0)
            return;
        fatal(0x134, path);
    }
    IMETA_FATAL(0xd7a);
}

// 10b65520 152 bytes: the symbol store's file name (ISymUnmanagedReader::GetSymbolStoreFileName, +0x40); *pLen = length or 0
int __fastcall IMetaGetSymbolStoreFileName(CILMETASCOPE* scope, unsigned short* buf, unsigned long* pLen)
{
    wchar_t tmp[260];
    unsigned long n;
    if (scope->symreader != 0 && VT(scope->symreader, 0x40)(scope->symreader, 260, &n, tmp) >= 0) {
        if (buf != 0)
            wcsncpy_s((wchar_t*)buf, n, tmp, (size_t)-1);
        *pLen = n;
        return 1;
    }
    *pLen = 0;
    return 0;
}

// 10b655c0 100 bytes: release everything the scope holds, CoUninitialize
void __fastcall IMetaExeReadFinish(CILMETASCOPE* scope)
{
    if (scope->import != 0) { COMRELEASE(scope->import); scope->import = 0; }
    if (scope->emit != 0) { COMRELEASE(scope->emit); scope->emit = 0; }
    if (scope->symreader != 0) { COMRELEASE(scope->symreader); scope->symreader = 0; }
    if (scope->asmimport != 0) { COMRELEASE(scope->asmimport); scope->asmimport = 0; }
    if (scope->asmemit != 0) { COMRELEASE(scope->asmemit); scope->asmemit = 0; }
    CoUninitialize();
}

// 10b65630 87 bytes: save the emit scope to a CStream that writes through CoffWriteMeta
void __fastcall IMetaEmit(CILMETASCOPE* scope, unsigned long (__fastcall* write)(unsigned char*, unsigned long))
{
    CSTREAM* s = (CSTREAM*)operator_new(0x10);
    long hr;
    if (s != 0) {
        s->vtbl = CStream_vftable;
        s->refs = 1;
    } else {
        s = 0;
    }
    s->write = (int (__fastcall*)(void*, unsigned))write;
    hr = VT(scope->emit, 0x14)(scope->emit, s, 0);          // SaveToStream
    if (hr < 0)
        IMETA_FATAL(0xdc5);
}

// 10b65690 41 bytes: qsort callback: EH clauses by try offset, then try length (descending)
int __cdecl MSILEHClauseSort(const void* a, const void* b)
{
    const COMEHCLAUSE* x = (const COMEHCLAUSE*)a;
    const COMEHCLAUSE* y = (const COMEHCLAUSE*)b;
    if (x->tryOff != y->tryOff)
        return (int)(x->tryOff - y->tryOff);
    if (x->tryLen != y->tryLen)
        return (int)(x->tryLen - y->tryLen);
    return (int)(x->handlerOff - y->handlerOff);
}

// 10b656c0 73 bytes: qsort callback: EH markers by IL offset, then marker kind
int __cdecl MSILEHMarkerSort(const void* a, const void* b)
{
    const COMEHMARK* x = (const COMEHMARK*)a;
    const COMEHMARK* y = (const COMEHMARK*)b;
    if (x->offset != y->offset)
        return (int)(x->offset - y->offset);
    if (x->kind == 7 || y->kind == 0)
        return -1;
    if (y->kind == 7 || x->kind == 0)
        return 1;
    return y->kind == 5 ? -1 : 1;
}

// 10b65710 450 bytes: turn n fat EH clauses into a sorted marker array (try begin/end, handler begin/end, filter...)
void __fastcall IMetaBuildEHMarkers(unsigned short n, void* clauses, unsigned int* outCount, void** outMarks, int unused)
{
    int count = n;
    COMEHMARK* m = (COMEHMARK*)getmem(7, count * 0x48);
    COMEHCLAUSE* c = (COMEHCLAUSE*)clauses;
    int i;
    *outMarks = m;
    *outCount = 0;
    qsort(c, count, 0x18, MSILEHClauseSort);
    for (i = 0; i < count; i++, c++) {
        if ((c->flags & 1) != 0) {                          // filter clause
            m[0].offset = c->tryOff; m[0].kind = 0; m[0].extra = c->token;   // [uncertain field mapping]
            m[1].offset = c->token; m[1].kind = 1;
            m[2].offset = c->token; m[2].kind = 5;
            m[3].offset = c->handlerOff; m[3].kind = 5;
            m[4].offset = c->handlerLen + c->handlerOff; m[4].kind = 7;
            m += 5;
            *outCount += 5;
        } else if ((c->flags & 6) != 0) {                   // finally / fault
            m[0].offset = c->tryOff; m[0].kind = 0;
            m[1].offset = c->handlerOff; m[1].kind = (~c->flags & 2) | 4;
            m[2].offset = c->handlerLen + c->handlerOff; m[2].kind = 7;
            m += 3;
            *outCount += 3;
        } else {                                            // catch
            unsigned char* mm = (unsigned char*)m;
            if (i == 0 || c[-1].tryOff != c->tryOff || c[-1].tryLen != c->tryLen) {
                m->offset = c->tryOff; m->kind = 0;
                (*outCount)++;
                mm += 0xc;
                if (c->tryOff + c->tryLen != c->handlerOff) {
                    ((COMEHMARK*)mm)->offset = c->tryOff + c->tryLen;
                    ((COMEHMARK*)mm)->kind = 8;
                    mm += 0xc;
                    (*outCount)++;
                }
            }
            ((COMEHMARK*)mm)->offset = c->handlerOff; ((COMEHMARK*)mm)->kind = 3;
            ((COMEHMARK*)mm)->extra = c->token;
            ((COMEHMARK*)(mm + 0xc))->offset = c->handlerOff; ((COMEHMARK*)(mm + 0xc))->kind = 5;
            *outCount += 2;
            mm += 0x18;
            if (i == count - 1 || c[1].tryOff != c->tryOff || c[1].tryLen != c->tryLen) {
                ((COMEHMARK*)mm)->offset = c->handlerLen + c->handlerOff;
                ((COMEHMARK*)mm)->kind = 7;
                mm += 0xc;
                (*outCount)++;
            }
            m = (COMEHMARK*)mm;
        }
    }
    qsort(*outMarks, *outCount, 0xc, MSILEHMarkerSort);
}

//==============================================================================================================

// 10b658e0 305 bytes: create the SSR entry of one defined method and run the IL pre-pass over its body
void __fastcall IMetaGetDefdFuncSyms(CILMETASCOPE* scope, unsigned long methodTok, int unused)
{
    unsigned rva, implFlags;
    unsigned cbSig, cc;
    CORSIG* ret;
    char mtype;
    const unsigned char* sig;
    unsigned kind, size;
    ILDECODER d;
    char* name;
    char* owner;
    void* ssr;
    int nargs, hasThis;
    long hr;
    // GetMethodProps (+0x78): attr, sig, rva, implflags
    hr = VT(scope->import, 0x78)(scope->import, methodTok, 0, 0, 0, 0, 0, &sig, &cbSig, &rva, &implFlags);
    if (hr < 0)
        IMETA_FATAL(0xebd);
    if ((implFlags & 3) == 0 && rva != 0) {                  // IL method with a body
        name = IMetaGetName(scope, methodTok, &owner);
        IMetaGetSigInfo(scope, sig, cbSig, &kind, &size, &ret, &cc, &nargs, &hasThis, 4);
        ssr = MSILRvaToVa(scope, rva);
        MSILAddRVA(rva, 0);
        mtype = (char)IMetaGetMethodType(scope, methodTok);
        MSILCreateSsrExtEntry(owner, name, cc, kind, size, (struct tagCORSIG*)ret, nargs, methodTok, ssr, hasThis, mtype, sig, cbSig);
        DecoderInit(&d, (const unsigned char*)ssr);
        MSILByteCodesPrePass(scope, (unsigned char*)d.code, d.codeSize);
    }
}

// 10b65a20 317 bytes: enumerate the methods of every typedef and of the global scope, calling IMetaGetDefdFuncSyms
void __fastcall IMetaEnumerateDefdMethods(CILMETASCOPE* scope, unsigned long unused, int current)
{
    unsigned henumM, henumT;
    unsigned meths[100], types[100];
    unsigned cntM, cntT, iM, iT;
    unsigned td;
    td = 0x02000000;
    for (;;) {
        henumM = 0;
        for (;;) {                                           // methods of 'td'
            if (henumM == 0 || iM >= cntM) {
                if (VT(scope->import, 0x48)(scope->import, &henumM, td, meths, 100, &cntM) < 0)       // EnumMethods
                    IMETA_FATAL(0xef5);
                if (cntM == 0)
                    break;
                iM = 0;
            }
            {
                unsigned m = meths[iM++];
                if (m == (unsigned)current)
                    CurTypeDefToken = td;
                IMetaGetDefdFuncSyms(scope, m, 0);
            }
        }
        if (henumM != 0) {
            VT(scope->import, 0xc)(scope->import, henumM);    // CloseEnum
            henumM = 0;
        }
        if (td == 0x02000000 || iT >= cntT) {                // next typedef
            if (VT(scope->import, 0x18)(scope->import, &henumT, types, 100, &cntT) < 0)                // EnumTypeDefs
                IMETA_FATAL(0xf0c);
            if (cntT == 0) {
                if (henumT != 0)
                    VT(scope->import, 0xc)(scope->import, henumT);
                return;
            }
            iT = 0;
        }
        td = types[iT++];
    }
}

// 10b65b60 327 bytes: method kind: 6 = ctor-less/static member of a type, 0 static, 1 normal, 2 virtual, 3 constructor
char __fastcall IMetaGetMethodType(CILMETASCOPE* scope, unsigned long token)
{
    unsigned attr, extends, cls;
    unsigned char flagsLo;
    long hr;
    if ((token & 0xff000000) == 0x2b000000) {                // MethodSpec -> its generic method
        if (MetaV1 != 0)
            fatal(0x162);
        hr = VT(scope->import, 0x10c)(scope->import, token, &token, 0, 0);
        if (hr < 0)
            IMETA_FATAL(0xf28);
    }
    if ((token & 0xff000000) == 0x0a000000)
        return -1;
    hr = VT(scope->import, 0x78)(scope->import, token, &cls, 0, 0, 0, &attr, 0, 0, 0, 0);
    if (hr >= 0) {
        if (cls != 0x02000000) {
            hr = VT(scope->import, 0x30)(scope->import, cls, 0, 0, 0, &extends, 0);
            if (hr >= 0) {
                flagsLo = (unsigned char)attr;
                if ((attr & 0x60) == 0x20)
                    return 0;
                if ((flagsLo & 0x10) == 0)
                    return ((flagsLo & 0x40) != 0) + 1;
                return 3;
            }
            IMETA_FATAL(0xf39);
        }
        return 6;
    }
    IMETA_FATAL(0xf34);
}

// 10b65cb0 1328 bytes: everything the code generator needs about one method: IL body, EH markers, argument and local
// kinds, sizes and signatures
void __fastcall IMetaGetFuncData(CILMETASCOPE* scope, void* ilHdr, unsigned long token, unsigned int** argKinds, unsigned int** argSizes,
                                 CORSIG*** argSigs, unsigned int** locKinds, unsigned int** locSizes, CORSIG*** locSigs,
                                 unsigned int* p10, unsigned char** p11, unsigned int* initLocals, int* p13, unsigned int* nEhMarks,
                                 void** ehMarks, int flag)
{
    ILDECODER d;
    const unsigned char* sig;
    unsigned cbSig;
    unsigned long cc, np, n, pos, left;
    unsigned long locTok;
    long hr;
    unsigned sizeEh;

    DecoderInit(&d, (const unsigned char*)ilHdr);
    *p10 = d.codeSize;
    *p11 = (unsigned char*)d.code;
    *initLocals = (d.flagsLo >> 4) & 1;
    if (d.ehSect != 0) {
        unsigned cnt;
        cnt = ((d.ehSect[0] & 0x40) != 0) ? (*(unsigned*)d.ehSect >> 8) / 0x18 : d.ehSect[1] / 0xc;
        cnt &= 0xffff;
        if (cnt != 0) {
            COMEHCLAUSE* cl = (COMEHCLAUSE*)getmem(7, cnt * 0x18);
            unsigned i;
            for (i = 0; i < cnt; i++) {
                if ((d.ehSect[0] & 0x40) == 0) {            // widen a small clause to the fat layout
                    const unsigned char* s = d.ehSect + 4 + i * 12;
                    cl[i].flags = *(unsigned short*)s;
                    cl[i].tryOff = *(unsigned short*)(s + 2);
                    cl[i].tryLen = s[4];
                    cl[i].handlerOff = *(unsigned short*)(s + 5);
                    cl[i].handlerLen = s[7];
                    cl[i].token = *(unsigned*)(s + 8);
                } else {
                    memcpy(&cl[i], d.ehSect + 4 + i * 0x18, 0x18);
                }
            }
            IMetaBuildEHMarkers((unsigned short)cnt, cl, nEhMarks, ehMarks, 0);
            goto have_eh;
        }
    }
    *nEhMarks = 0;
    *ehMarks = 0;
have_eh:
    // the method's own signature: GetMethodProps (+0x78)
    hr = VT(scope->import, 0x78)(scope->import, token, 0, 0, 0, 0, 0, &sig, &cbSig, 0, 0);
    if (hr < 0)
        IMETA_FATAL(0xf90);
    n = CorSigUncompressData(sig, &cc);
    if (cbSig < n)
        IMETA_FATAL(0xf94);
    pos = n;
    left = cbSig - n;
    if (cc & 0x10) {
        unsigned long g;
        pos += CorSigUncompressData(sig + pos, &g);
    }
    n = CorSigUncompressData(sig + pos, &np);
    if (left < n)
        IMETA_FATAL(0xfa2);
    if (cc & 0x20)
        np++;
    if ((int)np < 1) {
        *argKinds = 0;
        *argSizes = 0;
        *argSigs = 0;
    } else {
        IMetaGetCallSiteInfo(scope, token, 0, 0, 0, 0, 0, (int)argKinds, (int)argSizes, (int)argSigs, 7);
    }
    locTok = d.localVarSigTok;
    if (locTok == 0) {
        *locKinds = 0;
        *locSizes = 0;
        *locSigs = 0;
        return;
    }
    // GetSigFromToken (+0xa4): the locals signature
    hr = VT(scope->import, 0xa4)(scope->import, locTok, &sig, &cbSig);
    if (hr < 0)
        IMETA_FATAL(0xfba);
    n = CorSigUncompressData(sig, &cc);
    if (cbSig < n)
        IMETA_FATAL(0xfc0);
    left = cbSig - n;
    pos = n;
    n = CorSigUncompressData(sig + pos, &np);               // number of locals
    if (left < n)
        IMETA_FATAL(0xfc9);
    left -= n;
    pos += n;
    if ((int)np > 0) {
        unsigned* kinds = (unsigned*)getmem(7, np * 4);
        unsigned* sizes = (unsigned*)getmem(7, np * 4);
        CORSIG** sigs = (CORSIG**)getmem(7, np * 4);
        unsigned long i;
        for (i = 0; i < np && left != 0; i++) {
            CORSIG* t = 0;
            unsigned long u = IMetaGetTypeSig(sig + pos, left, &t, 7);
            if (left < u)
                IMETA_FATAL(0xfda);
            left -= u;
            pos += u;
            IMetaConvertCorElemType(scope, t->data, t->len, &kinds[i], &sizes[i]);
            if (sigs != 0)
                sigs[i] = t;
        }
        if (i == np && left == 0) {
            *locKinds = kinds;
            *locSigs = sigs;
            *locSizes = sizes;
            return;
        }
        IMETA_FATAL(0xfe3);
    }
    *locKinds = 0;
    *locSizes = 0;
    *locSigs = 0;
}

// 10b661e0 853 bytes: argument kinds, sizes and signatures of a call site (method def, memberref, methodspec); outputs may be 0
void __fastcall IMetaGetCallSiteInfo(void* metav, int token, int a3, int* a4, unsigned* a5, int a6, int a7, int a8, int a9, int a10, int a11)
{
    CILMETASCOPE* scope = (CILMETASCOPE*)metav;
    CORSIG* ret;
    int* pNArgs = (int*)a6;
    int* pHasThis = (int*)a7;
    unsigned** pKinds = (unsigned**)a8;
    unsigned** pSizes = (unsigned**)a9;
    CORSIG*** pSigs = (CORSIG***)a10;
    int pool = a11;
    unsigned parent;
    unsigned cbSig;
    const unsigned char* sig;
    unsigned tkParent;
    int nargs, hasThis;
    unsigned long used;
    unsigned long left;
    long hr;

    if (IMetaIsMethodToken(scope, token) != 0) {
        unsigned type = (unsigned)token & 0xff000000;
        if (type == 0x06000000) {
            hr = VT(scope->import, 0x78)(scope->import, token, &tkParent, 0, 0, 0, 0, &sig, &cbSig, 0, 0);
            if (hr < 0)
                IMETA_FATAL(0x1008);
        } else if (type == 0x0a000000) {
            hr = VT(scope->import, 0x7c)(scope->import, token, &tkParent, 0, 0, 0, &sig, &cbSig);
            if (hr < 0)
                IMETA_FATAL(0x100e);
        } else {                                             // MethodSpec: the call site of its generic method
            unsigned generic;
            if (MetaV1 != 0)
                fatal(0x162);
            hr = VT(scope->import, 0x10c)(scope->import, token, &generic, 0, 0);
            if (hr < 0)
                IMETA_FATAL(0x1018);
            IMetaGetCallSiteInfo(metav, (int)generic, a3, a4, a5, a6, a7, a8, a9, a10, a11);
            return;
        }
    } else {
        // not a method token: a standalone signature (StandAloneSig, GetSigFromToken +0xa4)
        hr = VT(scope->import, 0xa4)(scope->import, token, &sig, &cbSig);
        if (hr < 0)
            IMETA_FATAL(0x1028);
    }
    used = IMetaGetSigInfo(scope, sig, cbSig, (unsigned*)a4, a5, &ret, (unsigned*)a3, &nargs, &hasThis, pool);
    left = cbSig - used;
    if (pNArgs != 0)
        *pNArgs = nargs;
    if (pHasThis != 0)
        *pHasThis = hasThis;
    if (pKinds != 0 && pSizes != 0) {
        int first = 0;
        int i;
        *pKinds = (unsigned*)getmem(pool, (hasThis + nargs) * 4);
        *pSizes = (unsigned*)getmem(pool, (hasThis + nargs) * 4);
        if (pSigs != 0)
            *pSigs = (CORSIG**)getmem(pool, (hasThis + nargs) * 4);
        if (hasThis != 0) {                                  // the 'this' slot: a reference (kind 0xc, 4 bytes)
            (*pKinds)[0] = 0xc;
            (*pSizes)[0] = 4;
            if (pSigs != 0) {
                CORSIG* t = (CORSIG*)getmem(pool, 10);
                t->data[0] = IMetaIsValueTypeToken(scope, tkParent) == 0 ? 0x12 : 0x11;
                t->len = CorSigCompressToken(tkParent, &t->data[1]) + 1;
                (*pSigs)[0] = t;
            }
            first = 1;
        }
        for (i = first; i < nargs && left != 0; i++) {
            CORSIG* t = 0;
            unsigned long u = IMetaGetTypeSig(sig + used, left, &t, pool);
            if (left < u)
                IMETA_FATAL(0x1057);
            left -= u;
            used += u;
            IMetaConvertCorElemType(scope, t->data, t->len, &(*pKinds)[i], &(*pSizes)[i]);
            if (pSigs != 0)
                (*pSigs)[i] = t;
        }
        if (i != nargs || left != 0)
            IMETA_FATAL(0x1060);
    }
}

//==============================================================================================================

// 10b66540 68 bytes: grow the builder's buffer (doubling) until 'need' more bytes fit
__declspec(noinline) void __fastcall IMetaCheckSize(CORSIGBUILDER* b, unsigned long need)
{
    unsigned char* nb;
    while (b->cap - b->used < need)
        *(volatile unsigned*)&b->cap *= 2;
    nb = (unsigned char*)getmem(7, b->cap);
    memcpy(nb, b->buf, b->used);
    b->buf = nb;
}

// 10b66590 34 bytes
void __fastcall IMetaEncodeElementType(CORSIGBUILDER* b, enum CorElementType et)
{
    IMetaCheckSize(b, 1);
    b->buf[b->used] = (unsigned char)et;
    b->used++;
}

// 10b665c0 121 bytes: append an unsigned in compressed form
__declspec(noinline) void __fastcall IMetaEncodeULong(CORSIGBUILDER* b, unsigned long v)
{
    unsigned char* p;
    unsigned n;
    IMetaCheckSize(b, 4);
    p = b->buf + b->used;
    if (v <= 0x7f) {
        p[0] = (unsigned char)v;
        n = 1;
    } else if (v <= 0x3fff) {
        p[0] = (unsigned char)(v >> 8) | 0x80;
        p[1] = (unsigned char)v;
        n = 2;
    } else if (v <= 0x1fffffff) {
        p[0] = (unsigned char)(v >> 24) | 0xc0;
        p[1] = (unsigned char)(v >> 16);
        p[2] = (unsigned char)(v >> 8);
        p[3] = (unsigned char)v;
        n = 4;
    } else {
        n = (unsigned)-1;
    }
    b->used += n;
}

// 10b66640 179 bytes: custom attribute blob: prolog 0x0001, one SerString (name) or none, no named args (0x0000)
unsigned long __fastcall IMetaGetCustomAttributeData(char* name, char* out)
{
    int n;
    out[0] = 1;
    out[1] = 0;
    n = 2;
    if (name != 0) {
        unsigned len = (unsigned)strlen(name);
        if ((int)len < 0x80) {
            out[2] = (char)len;
            n = 3;
        } else if ((int)len < 0x4000) {
            unsigned short s = (unsigned short)(len | 0x8000);
            *(unsigned short*)(out + 2) = (unsigned short)((s << 8) | (s >> 8));
            n = 4;
        } else {
            unsigned v = len | 0xc0000000;
            *(unsigned int*)(out + 2) = ((v & 0xff) << 24) | ((v & 0xff00) << 8) | ((v & 0xff0000) >> 8) | (v >> 24);
            n = 6;
        }
        memcpy(out + n, name, len);
        n += len;
    }
    out[n] = 0;
    n++;
    out[n] = 0;
    return n + 1;
}

// 10b66700 145 bytes: typeref (in mscorlib or Microsoft.VisualC) of a type name, cached in *cache
unsigned int __fastcall IMetaGetTypeRefToken(CILMETASCOPE* scope, unsigned int* cache, const unsigned short* name, int visualc)
{
    if (*cache == 0) {
        unsigned res;
        if (visualc != 0) {
            res = IMetaGetVisualCScope(scope);
        } else {
            unsigned t;
            if (GetAssemblyRefForMSCORLIB(scope->emit, &t) < 0)
                IMETA_FATAL(0x1f5);
            res = t;
        }
        // FindTypeRef (+0xdc: ResolveTypeRef style) then DefineTypeRefByName (+0x30)
        if (VT(scope->import, 0xdc)(scope->import, res, name) < 0 &&
            VT(scope->emit, 0x30)(scope->emit, res, name, cache) < 0)
            IMETA_FATAL(0x1144);
    }
    return *cache;
}

// 10b667a0 82 bytes: the class token (parent) of a method def
__declspec(noinline) unsigned int __fastcall IMetaGetMethodParentToken(CILMETASCOPE* scope, unsigned int method)
{
    unsigned cls = 0;
    if (VT(scope->import, 0x78)(scope->import, method, &cls, 0, 0, 0, 0, 0, 0, 0, 0) >= 0)
        return cls;
    IMETA_FATAL(0x1158);
}

// 10b66800 183 bytes: DefineMethod (+0x28) in the global scope: name UTF-8 -> wide
unsigned long __fastcall IMetaDefineMemberDef(CILMETASCOPE* scope, char* name, unsigned long flags, const unsigned char* sig,
                                              unsigned long cb, unsigned int cplus)
{
    wchar_t w[0x101e];
    unsigned long tok;
    if (MultiByteToWideChar(CP_UTF8_, 0, name, -1, w, 0x101e) >= 0) {
        if (VT(scope->emit, 0x28)(scope->emit, cplus, w, 0x13, sig, cb, 0, 0, &tok) >= 0)  // DefineMethod
            return tok;
        IMETA_FATAL(0x1173);
    }
    IMETA_FATAL(0x116e);
}

// 10b668c0 177 bytes: DefineMemberRef (+0x38)
unsigned long __fastcall IMetaDefineMemberRef(CILMETASCOPE* scope, char* name, unsigned char* sig, unsigned long cb, unsigned int parent)
{
    wchar_t w[0x101e];
    unsigned long tok;
    if (MultiByteToWideChar(CP_UTF8_, 0, name, -1, w, 0x101e) >= 0) {
        if (VT(scope->emit, 0x38)(scope->emit, parent, w, sig, cb, &tok) >= 0)
            return tok;
        IMETA_FATAL(0x118c);
    }
    IMETA_FATAL(0x1188);
}

// 10b66980 179 bytes: define a method with the given return and parameter signatures
unsigned long __fastcall IMetaAddNewMemberDef(CILMETASCOPE* scope, char* name, unsigned long nparams, unsigned char flags,
                                              struct tagCORSIG* ret, struct tagCORSIG* params, unsigned long dflags,
                                              unsigned char hasThis, unsigned int cplus)
{
    CORSIGBUILDER* b = (CORSIGBUILDER*)getmem(7, sizeof(CORSIGBUILDER));
    b->used = 0;
    b->cap = 0x10;
    b->buf = (unsigned char*)getmem(7, 0x10);
    IMetaCheckSize(b, 1);
    b->buf[b->used++] = 0;                                   // calling convention: default
    IMetaEncodeULong(b, nparams);
    IMetaCheckSize(b, ret->len);
    memcpy(b->buf + b->used, ret->data, ret->len);
    b->used += ret->len;
    IMetaCheckSize(b, params->len);
    memcpy(b->buf + b->used, params->data, params->len);
    b->used += params->len;
    return IMetaDefineMemberDef(scope, name, dflags, b->buf, b->used, cplus);
}

// 10b66a40 545 bytes: define a member reference (method with optional this/vararg and parameter list)
unsigned long __fastcall IMetaAddNewMemberRef(CILMETASCOPE* scope, char* name, unsigned long nparams, unsigned long hasVarargs,
                                              struct tagCORSIG* ret, struct tagCORSIG* varargSig, struct tagCORSIG** params,
                                              unsigned int* retParent, unsigned char hasThis, unsigned char explicitThis,
                                              unsigned int parent)
{
    CORSIGBUILDER* b = (CORSIGBUILDER*)getmem(7, sizeof(CORSIGBUILDER));
    unsigned char cc = 0;
    unsigned long n;
    b->used = 0;
    b->cap = 0x10;
    b->buf = (unsigned char*)getmem(7, 0x10);
    if (hasThis != 0)
        cc = 0x20;
    if (retParent != 0)
        cc |= 5;
    IMetaCheckSize(b, 1);
    b->buf[b->used++] = cc;
    IMetaEncodeULong(b, nparams + hasVarargs);
    if (explicitThis != 0) {
        unsigned tk;
        IMetaCheckSize(b, 1);
        b->buf[b->used++] = 0x20;                            // CMOD_REQD
        tk = IMetaGetTypeRefToken(scope, retParent, (const unsigned short*)L"", 0);
        IMetaCheckSize(b, 4);
        n = CorSigCompressToken(tk, b->buf + b->used);
        b->used += n;
    }
    IMetaCheckSize(b, ret->len);
    memcpy(b->buf + b->used, ret->data, ret->len);
    b->used += ret->len;
    for (; nparams != 0; nparams--, params++) {
        CORSIG* p = *params;
        IMetaCheckSize(b, p->len);
        memcpy(b->buf + b->used, p->data, p->len);
        b->used += p->len;
    }
    if (hasVarargs != 0) {
        IMetaCheckSize(b, 1);
        b->buf[b->used++] = 0x41;                            // ELEMENT_TYPE_SENTINEL
        IMetaCheckSize(b, varargSig->len);
        memcpy(b->buf + b->used, varargSig->data, varargSig->len);
        b->used += varargSig->len;
    }
    return IMetaDefineMemberRef(scope, name, b->buf, b->used, parent);
}

// 10b66c70 380 bytes: attach a custom attribute (a .ctor of a typeref, one string argument) to a token
unsigned long __fastcall IMetaAddCustomAttribute(CILMETASCOPE* scope, unsigned int target, unsigned int* ctorCache, char* arg,
                                                 const unsigned short* typeName, int visualc)
{
    unsigned long blobLen;
    unsigned long len;
    char* blob;
    char* p;
    if (*ctorCache == 0) {
        CORSIG* voidSig = (CORSIG*)getmem(7, 5);
        unsigned parent;
        voidSig->data[0] = 1;                                // ELEMENT_TYPE_VOID
        voidSig->len = 1;
        parent = IMetaGetTypeRefToken(scope, ctorCache, typeName, visualc);
        // FindMethod (+0x74: FindMemberRef): look for an existing .ctor
        if (VT(scope->import, 0x74)(scope->import, 0, L".ctor", 0, 0, ctorCache) < 0) {
            CORSIGBUILDER* b = (CORSIGBUILDER*)getmem(7, sizeof(CORSIGBUILDER));
            b->used = 0;
            b->cap = 0x10;
            b->buf = (unsigned char*)getmem(7, 0x10);
            IMetaCheckSize(b, 1);
            b->buf[b->used++] = 0x20;                        // HASTHIS
            IMetaEncodeULong(b, 0);
            IMetaCheckSize(b, voidSig->len);
            memcpy(b->buf + b->used, voidSig->data, voidSig->len);
            b->used += voidSig->len;
            *ctorCache = (unsigned)IMetaDefineMemberRef(scope, ".ctor", b->buf, b->used, parent);
        }
    }
    if (arg != 0)
        len = (unsigned long)strlen(arg);
    blob = (char*)getmem(7, len + 8);
    blobLen = IMetaGetCustomAttributeData(arg, blob);
    p = blob;
    // DefineCustomAttribute (+0x94)
    if (VT(scope->emit, 0x94)(scope->emit, target, *ctorCache, p, blobLen, &len) < 0)
        IMETA_FATAL(0x1251);
    return blobLen;
}

//==============================================================================================================

// 10b66df0 262 bytes: field (or memberref) info: class kind/size and the type signature
#pragma inline_depth(0)
void __fastcall IMetaGetFieldInfo(CILMETASCOPE* scope, unsigned long field, unsigned int* pCls, unsigned int* pSize,
                                  struct tagCORSIG** pSig, int pool)
{
    const unsigned char* sig;
    unsigned cbSig;
    unsigned long n, cc;
    CORSIG* t;
    void* imp = scope->import;
    if ((field & 0xff000000) == 0x04000000) {
        if (VT(imp, 0xe4)(imp, field, 0, 0, 0, 0, 0, &sig, &cbSig, 0, 0, 0) < 0)      // GetFieldProps
            IMETA_FATAL(0x1269);
    } else {
        if (VT(imp, 0x7c)(imp, field, 0, 0, 0, 0, &sig, &cbSig) < 0)                 // GetMemberRefProps
            IMETA_FATAL(0x1274);
    }
    n = CorSigUncompressData(sig, &cc);                      // FIELD calling convention byte
    IMetaGetTypeSig(sig + n, cbSig - n, &t, pool);
    if (pSig != 0)
        *pSig = t;
    if (pCls != 0 && pSize != 0)
        IMetaConvertCorElemType(scope, t->data, t->len, pCls, pSize);
}
#pragma inline_depth()

// 10b66f00 123 bytes (token in eax, meta ecx): value class with sequential/auto layout (ok to copy bytewise)
int __fastcall IMetaIsSafeLayout(void* metav, unsigned long token)
{
    CILMETASCOPE* scope = (CILMETASCOPE*)metav;
    unsigned flags;
    if ((token & 0xff000000) == 0x01000000)
        token = IMetaResolveTypeRef(scope, token, scope);
    if ((token & 0xff000000) == 0x02000000) {
        if (VT(scope->import, 0x30)(scope->import, token, 0, 0, 0, &flags, 0) >= 0 &&
            ((flags & 0x18) == 0 || (flags & 0x18) == 8))    // auto or sequential layout
            return 1;
        IMETA_FATAL(0x1296);
    }
    return 0;
}

// 10b66f80 128 bytes: the type token of a field (FieldDef or MemberRef signature parent)
unsigned long __fastcall IMetaGetFieldTypeDefToken(CILMETASCOPE* scope, unsigned long field)
{
    unsigned cls;
    void* imp = scope->import;
    if ((field & 0xff000000) == 0x04000000) {
        if (VT(imp, 0xe4)(imp, field, &cls, 0, 0, 0, 0, 0, 0, 0, 0, 0) < 0)
            IMETA_FATAL(0x12aa);
    } else {
        if (VT(imp, 0x7c)(imp, field, &cls, 0, 0, 0, 0, 0) >= 0)
            return cls;
        IMETA_FATAL(0x12b3);
    }
    return cls;
}

// 10b67000 143 bytes: RVA of a field with a static initializer image (fdHasFieldRVA, 0x100)
unsigned long __fastcall IMetaGetFieldRVA(CILMETASCOPE* scope, unsigned long field)
{
    unsigned attr;
    unsigned long rva;
    if (VT(scope->import, 0xe4)(scope->import, field, 0, 0, 0, 0, &attr, 0, 0, 0, 0, 0) >= 0) {
        if ((attr & 0x100) != 0) {
            if (VT(scope->import, 0x9c)(scope->import, field, &rva, 0) >= 0)  // GetRVA
                return rva;
            IMETA_FATAL(0x12ca);
        }
        return 0;
    }
    IMETA_FATAL(0x12c5);
}

// 10b67090 141 bytes: method def, methodspec, or a memberref whose signature is a method (not a field)
int __fastcall IMetaIsMethodToken(CILMETASCOPE* scope, unsigned long token)
{
    unsigned t = token & 0xff000000;
    const unsigned char* sig;
    unsigned cb;
    unsigned long cc;
    if (t == 0x06000000)
        return 1;
    if (t == 0x2b000000)
        return 1;
    if (t != 0x0a000000)
        return 0;
    if (VT(scope->import, 0x7c)(scope->import, token, 0, 0, 0, 0, &sig, 0) < 0)
        IMETA_FATAL(0x12fb);
    CorSigUncompressData(sig, &cc);
    return (cc & 0xf) - 6 > 2;                               // not FIELD (6), LOCAL_SIG (7) or PROPERTY (8)
}

// 10b67120 355 bytes: name, class, signature info of a method (def, memberref or methodspec)
char* __fastcall IMetaGetMethodInfo(CILMETASCOPE* scope, unsigned long token, unsigned int* pKind, unsigned int* pSize,
                                    struct tagCORSIG** pRet, unsigned int* pCC, char** pOwner, int pool)
{
    const unsigned char* sig;
    unsigned cbSig, parent;
    char* name;
    if ((token & 0xff000000) == 0x0a000000) {
        if (VT(scope->import, 0x7c)(scope->import, token, &parent, 0, 0, 0, &sig, &cbSig) < 0)
            IMETA_FATAL(0x131c);
    } else if ((token & 0xff000000) == 0x06000000) {
        if (VT(scope->import, 0x78)(scope->import, token, &parent, 0, 0, 0, 0, &sig, &cbSig, 0, 0) < 0)
            IMETA_FATAL(0x1322);
    } else {                                                 // methodspec: the generic method's info
        unsigned generic;
        if (MetaV1 != 0)
            fatal(0x162);
        if (VT(scope->import, 0x10c)(scope->import, token, &generic, &sig, &cbSig) < 0)
            IMETA_FATAL(0x132a);
        return IMetaGetMethodInfo(scope, generic, pKind, pSize, pRet, pCC, pOwner, pool);
    }
    name = IMetaGetName(scope, token, pOwner);
    IMetaGetSigInfo(scope, sig, cbSig, pKind, pSize, pRet, pCC, 0, 0, pool);
    return name;
}

// 10b67290 344 bytes: "Namespace.Outer.Class" into buf (UTF-8); returns the length
int __fastcall IMetaGetFullClassName(CILMETASCOPE* scope, unsigned int token, char* buf, int cap)
{
    wchar_t name[1000];
    unsigned enclosing;
    int off;
    off = 0;
    if ((token & 0xff000000) != 0x01000000) {                // typedef: nested class props
        if (VT(scope->import, 0xf8)(scope->import, token, &enclosing) >= 0)
            goto haveEnclosing;
    } else {                                                 // typeref: its resolution scope is the enclosing type
        if (VT(scope->import, 0x38)(scope->import, token, &enclosing, 0, 0, 0) >= 0 &&
            ((enclosing & 0xff000000) == 0x01000000 || (enclosing & 0xff000000) == 0x02000000))
            goto haveEnclosing;
    }
    goto noEnclosing;
haveEnclosing:
    off = IMetaGetFullClassName(scope, enclosing, buf, cap);
    buf[off] = '.';
    off++;
noEnclosing:
    if ((token & 0xff000000) == 0x02000000) {
        if (VT(scope->import, 0x30)(scope->import, token, name, 1000, 0, 0, 0) < 0)
            IMETA_FATAL(0x1380);
    } else {
        if (VT(scope->import, 0x38)(scope->import, token, 0, name, 1000, 0) < 0)
            IMETA_FATAL(4999);
    }
    return off + WideCharToMultiByte(CP_UTF8_, 0, name, -1, buf + off, cap - off, 0, 0) - 1;
}

// 10b673f0 683 bytes: the name of a token's member (UTF-8 in Tmp_bufname2); *pOwner = the owning class' full name
char* __fastcall IMetaGetName(CILMETASCOPE* scope, unsigned long token, char** pOwner)
{
    unsigned type = token & 0xff000000;
    unsigned cls = 0;
    *pOwner = 0;
    switch (type) {                                 // [codegen 10] original's decision tree (ja/je on 0x06000000)
    case 0x01000000:                                // a class: its own name is the member name
    case 0x02000000:
        break;
    case 0x04000000:
        if (VT(scope->import, 0xe4)(scope->import, token, &cls, 0, 0, 0, 0, 0, 0, 0, 0, 0) < 0)
            IMETA_FATAL(0x13ae);
        break;
    case 0x06000000:
        if (VT(scope->import, 0x78)(scope->import, token, &cls, 0, 0, 0, 0, 0, 0, 0, 0) < 0)
            IMETA_FATAL(0x13b4);
        break;
    case 0x0a000000:
        if (VT(scope->import, 0x7c)(scope->import, token, &cls, 0, 0, 0, 0, 0) < 0)
            IMETA_FATAL(0x13a3);
        if ((cls & 0xff000000) == 0x04000000 || (cls & 0xff000000) == 0x06000000)
            return IMetaGetName(scope, cls, pOwner);
        break;
    case 0x2b000000:                                // methodspec: the generic method
        {   unsigned generic = 0;
            if (MetaV1 != 0)
                fatal(0x162);
            if (VT(scope->import, 0x10c)(scope->import, token, &generic, 0) < 0)
                IMETA_FATAL(0x13bc);
            return IMetaGetName(scope, generic, pOwner);
        }
    default:
        return 0;
    }
    {   // the name of the class the member belongs to (GetNameFromToken +0xb4)
        unsigned parentTok = cls;
        const unsigned char* sig = 0;
        unsigned cb = 0;
        if (VT(scope->import, 0xb4)(scope->import, token, &parentTok) < 0)
            IMETA_FATAL(0x13c7);
        if ((parentTok & 0xffffff) == 0) {
            *pOwner = 0;
            return (char*)(unsigned long)cls;
        }
        if ((parentTok & 0xff000000) != 0x1b000000) {
            IMetaGetFullClassName(scope, parentTok, Tmp_bufname2, 0x1020);
            *pOwner = Tmp_bufname2;
            return (char*)(unsigned long)cls;
        }
        if (VT(scope->import, 0xb0)(scope->import, parentTok, &sig, &cb) < 0) // GetTypeSpecFromToken
            IMETA_FATAL(0x13d5);
        MSILCreateNameFromSig(Tmp_bufname2, 0x101e, sig, cb);
        *pOwner = Tmp_bufname2;
        return (char*)(unsigned long)cls;
    }
}

//==============================================================================================================

// 10b676a0 8 bytes: CMapToken::AddRef (no real refcount: statically allocated)
unsigned long __stdcall CMapToken_AddRef(void* self)
{
    return 1;
}

// 10b676a0 8 bytes: CMapToken::Release (same code as AddRef)
unsigned long __stdcall CMapToken_Release(void* self)
{
    return 1;
}

// 10b676b0 84 bytes: CMapToken::QueryInterface: IUnknown and IMapToken
long __stdcall CMapToken_QueryInterface(void* self, const GUID* riid, void** ppv)
{
    *ppv = 0;
    if (IsEqualGUID(riid, &IID_IUnknown) != 0) {
        *ppv = self;
        return 0;
    }
    if (IsEqualGUID(riid, &IID_IMapToken) != 0) {
        *ppv = self;
        return 0;
    }
    return 0x80004002;                                       // E_NOINTERFACE
}

// 10b67710 97 bytes: CMapToken::Map: record the old->new token pair in both hash tables (chained, 256 buckets)
long __stdcall CMapToken_Map(void* self, unsigned from, unsigned to)
{
    unsigned* n = (unsigned*)getmem(4, 12);
    n[2] = to;
    n[1] = from;
    n[0] = (unsigned)TokenMapFrom[from & 0xff];
    TokenMapFrom[from & 0xff] = n;
    n = (unsigned*)getmem(4, 12);
    n[2] = from;
    n[1] = to;
    n[0] = (unsigned)TokenMapTo[to & 0xff];
    TokenMapTo[to & 0xff] = n;
    return 0;
}

// 10b67780 598 bytes: recursively list the namespaces/documents of a symbol-reader's children (ISymUnmanagedReader
// style tree): copies each child's name into names[], then recurses into the grandchildren
// @ 0x10b67780 IMetaCollectSymNames
__declspec(noinline) static void IMetaCollectSymNames(void* node, char** names)
{
    unsigned cnt = 0;
    void** kids;
    unsigned i;
    void** subs = 0;
    unsigned nsub = 0;
    wchar_t wname[0x101e];
    char name[0x101e];
    unsigned cch;
    int namePos = 0;

    // GetNamespaces (+0x20 count, +0x24 fetch)
    if (VT(node, 0x20)(node, 0, &cnt, 0) < 0)
        IMETA_FATAL(0x146d);
    if (cnt != 0) {
        kids = (void**)getmem(7, cnt * 4);
        if (VT(node, 0x24)(node, cnt, &cnt, kids) < 0)
            IMETA_FATAL(0x1479);
        for (i = 0; i < cnt; i++) {
            void* k = kids[i];
            int len;
            if (VT(k, 0xc)(k, 0x101e, &cch, wname) < 0)         // GetName
                IMETA_FATAL(0x147e);
            len = WideCharToMultiByte(CP_UTF8_, 0, wname, -1, name, 0x101e, 0, 0);
            if (len < 0)
                IMETA_FATAL(0x1483);
            if (VT(k, 0x1c)(k, &namePos) < 0)                   // GetVariables-like count
                IMETA_FATAL(0x1488);
            names[namePos] = (char*)getmem(7, strlen(name) + 1);
            strcpy_s(names[namePos], strlen(name) + 1, name);
            COMRELEASE(k);
        }
    }
    // GetSubNamespaces-like (+0x14): recurse
    if (VT(node, 0x14)(node, 500, &nsub, &subs) < 0)
        IMETA_FATAL(0x1495);
    for (i = 0; i < nsub; i++) {
        IMetaCollectSymNames(((void**)&subs)[i], names);
        COMRELEASE(((void**)&subs)[i]);
    }
}

// 10b679e0 1031 bytes: line-number data of a method: documents (file names with checksum kind), sequence points, and the
// local-variable names of its scopes (from the ISymUnmanagedReader)
void __fastcall IMetaExtractDebugInfo(CILMETASCOPE* scope, unsigned long method, COMLINEINFO** pLines, unsigned int* pCount,
                                      char*** pNames, unsigned int nLocals, int flag)
{
    void* meth = 0;
    unsigned nSeq = 0;
    void* sym = scope->symreader;
    unsigned* offsets;
    unsigned* lines;
    unsigned* endLines;
    unsigned* cols;
    unsigned* endCols;
    void** docs;
    unsigned i;
    wchar_t* prevName = (wchar_t*)L"";
    unsigned cch;
    unsigned cchName;
    wchar_t wname[0x100];
    unsigned char url[0x100];
    unsigned guid[4];
    void* nsRoot = 0;

    if (sym == 0 || VT(sym, 0x18)(sym, method, &meth) < 0) {      // ISymUnmanagedReader::GetMethod
        meth = 0;
        nSeq = 0;
        nLocals = 0;
        *pLines = 0;
        *pCount = 0;
    } else {
        if (VT(meth, 0x10)(meth, &nSeq) < 0)                       // GetSequencePointCount
            IMETA_FATAL(0x14b8);
        if (nSeq > 0) {
            *pLines = (COMLINEINFO*)getmem(7, nSeq << 4);
            *pCount = nSeq;
            offsets = (unsigned*)getmem(7, nSeq * 4);
            lines = (unsigned*)getmem(7, nSeq * 4);
            docs = (void**)getmem(7, nSeq * 4);
            endLines = (unsigned*)getmem(7, nSeq * 4);
            cols = (unsigned*)getmem(7, nSeq * 4);
            endCols = (unsigned*)getmem(7, nSeq * 4);
            // GetSequencePoints (+0x30)
            if (VT(meth, 0x30)(meth, nSeq, &cch, offsets, docs, lines, cols, endLines, endCols) < 0)
                IMETA_FATAL(0x14d3);
            for (i = 0; i < nSeq; i++) {
                void* doc = docs[i];
                unsigned urlLen = 0;
                COMLINEINFO* li = &(*pLines)[i];
                // ISymUnmanagedDocument::GetURL (+0xc)
                if (VT(doc, 0xc)(doc, 0x104, &urlLen, wname) < 0)
                    IMETA_FATAL(0x14d9);
                if (wcscmp(prevName, wname) != 0) {                // a new document: copy its URL
                    cchName = wcslen(wname) + 1;
                    prevName = (wchar_t*)getmem(7, cchName * 2);
                    wcscpy_s(prevName, cchName, wname);
                }
                li->file = (unsigned short*)prevName;
                li->line = (int)lines[i];
                li->offset = (int)offsets[i];
                // GetCheckSum (+0x20) and GetChecksumAlgorithmId (+0x1c)
                if (VT(doc, 0x20)(doc, 0xff, &urlLen, url) < 0)
                    IMETA_FATAL(0x14ea);
                li->chksum = (unsigned char*)getmem(4, urlLen + 2);
                if (urlLen != 0) {
                    memcpy(li->chksum + 2, url, urlLen);
                    li->chksum[0] = (unsigned char)urlLen;
                    if (VT(doc, 0x1c)(doc, guid) < 0)
                        IMETA_FATAL(0x14f3);
                    li->chksum[1] = IMetaMapGuidToChksum((GUID*)guid);
                }
                COMRELEASE(doc);
            }
        } else {
            *pLines = 0;
            *pCount = 0;
        }
    }
    *pNames = 0;
    if (nLocals != 0) {
        // ISymUnmanagedMethod::GetRootScope (+0x14)
        if (VT(meth, 0x14)(meth, &nsRoot) < 0)
            IMETA_FATAL(0x1503);
        if (nsRoot != 0) {
            *pNames = (char**)getmem(7, nLocals * 4);
            IMetaCollectSymNames(nsRoot, *pNames);
            COMRELEASE(nsRoot);
        }
    }
    if (meth != 0)
        COMRELEASE(meth);
}

// 10b67df0 303 bytes: checksum algorithm id of a document: MD5 -> 1, SHA1 -> 2, otherwise 0
unsigned char __fastcall IMetaMapGuidToChksum(GUID* g)
{
    if (memcmp(g, &ChecksumAlgMD5, 16) == 0)
        return 1;
    if (memcmp(g, &ChecksumAlgSHA1, 16) == 0)
        return 2;
    return 0;
}

// 10b67f20 176 bytes: the language of the scope's first document (ISymUnmanagedReader::GetDocuments -> GetLanguage)
int __fastcall IMetaExtractLanguage(CILMETASCOPE* scope)
{
    unsigned n = 0;
    void* docs[2];
    GUID lang;
    long hr;
    docs[0] = 0;
    if (scope->symreader != 0) {
        // GetDocuments (+0x10)
        hr = VT(scope->symreader, 0x10)(scope->symreader, 1, &n, docs);
        if (hr >= 0 && docs[0] != 0) {
            hr = VT(docs[0], 0x14)(docs[0], &lang);                // GetLanguage
            if (hr >= 0) {
                COMRELEASE(docs[0]);
                return IMetaMapGuidToLanguage(&lang);
            }
            IMETA_FATAL(0x153a);                                   // rare case last
        }
    }
    return 15;
}

// 10b67fd0 1457 bytes: CorSym language GUID -> c2 language code: C 0, C++ 1, C# 10, Basic 11, Java 13, Cobol 6, Pascal 4,
// IL assembler 12, JScript 14, managed C++ 15; unknown 1
int __fastcall IMetaMapGuidToLanguage(GUID* g)
{
    if (memcmp(g, &CorSym_LanguageType_C, 16) == 0) return 0;
    if (memcmp(g, &CorSym_LanguageType_CPlusPlus, 16) == 0) return 1;
    if (memcmp(g, &CorSym_LanguageType_CSharp, 16) == 0) return 10;
    if (memcmp(g, &CorSym_LanguageType_Basic, 16) == 0) return 11;
    if (memcmp(g, &CorSym_LanguageType_Java, 16) == 0) return 13;
    if (memcmp(g, &CorSym_LanguageType_Cobol, 16) == 0) return 6;
    if (memcmp(g, &CorSym_LanguageType_Pascal, 16) == 0) return 4;
    if (memcmp(g, &CorSym_LanguageType_ILAssembly, 16) == 0) return 12;
    if (memcmp(g, &CorSym_LanguageType_JScript, 16) == 0) return 14;
    if (memcmp(g, &CorSym_LanguageType_MCPlusPlus, 16) != 0) return 15;
    return 1;
}

// 10b68590 96 bytes: is 'method' the generic method that the methodspec 'spec' instantiates
__declspec(noinline) int __fastcall IMetaTokenIsDefOfMethodSpec(CILMETASCOPE* scope, unsigned long method, unsigned long spec)
{
    unsigned generic;
    if (MetaV1 != 0)
        fatal(0x162);
    if (VT(scope->import, 0x10c)(scope->import, spec, &generic, 0, 0) >= 0)
        return generic == method;
    IMETA_FATAL(0x1576);
}

// 10cd7ba0 11 bytes: static initializer: the CMapToken instance's vftable pointer
void __cdecl imeta_static_init(void)
{
    CMapTokenVtblSlot = CMapToken_vftable;
}
