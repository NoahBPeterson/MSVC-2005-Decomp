// c2.dll dbg.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\dbg.obj): CodeView debug information writer.
// Source files: P2\dbg.cpp and P2\dbgcpp.h. C++ classes of namespace DebugInfoClasses (DebugSSubsection, the
// V6/V7 section writers, DebugSSymbols, DebugSLines, DebugSFrameData, ModFileHash) and the CPPCollectionClasses
// templates they use (GrowableBuffer, Array, SymbolBuffer, StringTable, HashedArray, PooledMemoryAllocator),
// written as C: a method is `Class_Method(Class* self, ...)`, a template instance a `Name<N>`-style helper.
// First draft: functions are in the original's address order, each with its VA. Parameter names/order follow
// the 15.00 C++ signatures; the `regs:` comment names what the original passed in registers.
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <string.h>
// inline-asm alias: MASM cannot name the CRT intrinsic memcpy directly
extern void __cdecl DbgMemCall(void*, const void*, unsigned);
#pragma comment(linker, "/alternatename:_DbgMemCall=_memcpy")
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4005 4142)
#define ICE_FILE C2_SRCDIR L"dbg.cpp"
#define DBGH_ICE(line) (Nerrors++, fatal(1, L"f:\\sp\\vctools\\compiler\\utc\\src\\p2\\dbgcpp.h", (line)))

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))

// ---- CPPCollectionClasses templates, as laid out in dbg.obj [new dbg.h] ----

// MODULE fields dbg.obj reads [il.h MODULE]
#define MOD_STRTAB(m)    (*(STRTAB**)((char*)(m) + 0x434))      // StringTable<Pool4>*
#define MOD_FILEHASH(m)  (*(ModFileHash**)((char*)(m) + 0x438)) // ModFileHash*
#define MOD_DBGBUF(m)    (*(void**)((char*)(m) + 0x440))        // getmem(4, 0x1fc) zeroed in DbgInitModuleDebugInfo
#define MOD_FILELISTS(m) ((void**)((char*)(m) + 0x3c))          // 0x3c..0x237: per-kind lists of {next, ?, name(wide), hash*}
#define MOD_OBJSIG(m)    AT32(m, 0x32c)                         // object signature written into S_OBJNAME
#define MOD_MACHINE(m)   AT8(m, 0x414)                          // = glByte in il.h
// FUNC / SSR_FUNC fields [il.h FUNC, SSR_FUNC]
#define FUNC_SAVEDREGS(f)  AT32(f, 0x54)                        // FUNC+0x54: number of pushed registers (x4)
#define FUNC_COOKIE(f)     AT32(f, 0x5c)                        // FUNC+0x5c: /GS cookie slot present
#define FUNC_LOCBLK(f)     ATP(f, 0x24)                         // FUNC+0x24 = lineInfo / local block tree (_LocBlk)
#define FUNC_SEPSYM(f)     ((SSR*)ATP(f, 0xb4))                 // FUNC+0xb4 separate (cold) entry symbol
#define FUNC_SEPLEN(f)     AT32(f, 0xbc)
#define SSRF_FRAMEFLAGS(s) AT32(s, 0x78)                        // SSR_FUNC+0x78 the S_FRAMEPROC flags written
#define SSRF_FRAMEPOS(s)   AT32(s, 0x7c)                        // SSR_FUNC+0x7c offset of that DWORD in the section

 
 

// pad bytes the writers append (0x10cf7c00..) and string constants
static const u8 DbgPad[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };                  // 0x10cf7c00 (+4 = 0x10cf7c04)

/* ============================================================================================================
 * CPPCollectionClasses templates (instances in dbg.obj) -- see the VAs at the bottom of the file for the
 * out-of-line ones; the small ones are used from many places and are defined first here as helpers so every
 * method can call them. Out-of-line copies: AppendDWord/Append/Grow/AllocBytes at 0x10b227c0..0x10b23200.
 * ========================================================================================================== */

// inlined AppendWord / AppendByte / AppendBytes of DebugSSubsection (GrowableBuffer<Pool0>::Append + size++)
static void SubByte(DebugSSubsection* s, unsigned b)
{
    u8 v = (u8)b;
    GbAppend0(&s->sym.b, &v, 1, 0);
    s->sym.size++;
}
// AppendWord as its callers inline it: the word widened into a dword variable, its two low bytes appended from there
static void Sb1kWord(SB1K* sb, unsigned short w)
{
    unsigned v = w;
    GbAppend0(&sb->b, (u8*)&v, 1, 0);
    sb->size++;
    GbAppend0(&sb->b, (u8*)&v + 1, 1, 0);
    sb->size++;
}
static void Arr4kWord(ARR4K* a, unsigned short w)
{
    unsigned v = w;
    Array_U8_4096_Append(a, (const u8*)&v);
    Array_U8_4096_Append(a, (const u8*)&v + 1);
}
static void SubWord(DebugSSubsection* s, unsigned w) { Sb1kWord(&s->sym, (unsigned short)w); }
static void SubBytes(DebugSSubsection* s, const void* p, unsigned n)
{
    GbAppend0(&s->sym.b, p, n, 0);
    s->sym.size += n;
}
static void SubDWord(DebugSSubsection* s, unsigned long v) { Sb1kAppendDWord(&s->sym, v); }

// 15.00's Relocation initialiser `Relocation r = { kind, offset, sym, sym2 }` + Array::Append
static void SubReloc(DebugSSubsection* s, int kind, SSR* sym, SSR* sym2)
{
    RELOC r;
    r.kind = kind; r.off = s->sym.size; r.sym = sym; r.sym2 = sym2;
    RelAppend16(&s->rel, &r);
}

// the .debug$S section symbol (key 7) of a module, as LTCG inlined it into DbgEmitStringTable, EmitFileHashes,
// DbgGetDebugSSectionForSymbol, DbgCreateDebugSSectionForSymbol and DbgInitModuleDebugInfo
static __forceinline SSR* DbgSec7Inl(MODULE* m)
{
    SSR* s;
    if (!Ltcg) {
        for (s = Symtab0[7]; s; s = s->hashNext)
            if (s->key == 7) return s;
    } else {
        s = LtcgMods < 8 ? ModL2SymLook(7) : ModSymLook(7, m);
        if (s) return s;
        if (Entry && Entry->module != m) return 0;
    }
    return symlooklocal(7, 0, m);
}

/* ============================================================================================================
 * dbg.obj, address order
 * ========================================================================================================== */

// @ 0x10b1d730 DebugSSubsection_GenerateReloc
// DebugSSubsection::GenerateReloc(int kind, SYMBOL* sym, SYMBOL* sym2): regs: this eax, kind ecx, rest stack
void __fastcall DebugSSubsection_GenerateReloc(DebugSSubsection* self, int kind, SSR* sym, SSR* sym2)
{
    SubReloc(self, kind, sym, sym2);
}

// @ 0x10b1d770 DebugSSubsection_AppendWord
// DebugSSubsection::AppendWord(ushort): regs: this eax, word in a scratch
void __fastcall DebugSSubsection_AppendWord(DebugSSubsection* self, unsigned short w)
{
    SubWord(self, w);
}

// @ 0x10b1d7b0 V6DebugSSectionWriter_db_signature
// V6DebugSSectionWriter::db_signature: the DWORD 2 of a CV4 section, one byte at a time. regs: this eax
void __fastcall V6DebugSSectionWriter_db_signature(V6DebugSSectionWriter* self)
{
    Arr4kWord(&self->data, 2);
    Arr4kWord(&self->data, 0);
}

// @ 0x10b1d800 V7DebugSSectionWriter_ctor
// V7DebugSSectionWriter::V7DebugSSectionWriter(SYMBOL* sym): regs: this eax
V7DebugSSectionWriter* __fastcall V7DebugSSectionWriter_ctor(V7DebugSSectionWriter* self, SSR* sym)
{
    u8* p;
    self->sym = sym;
    self->data.b.owned = 0;
    self->data.b.len = 0;
    self->data.b.cap = 0x1000;
    p = self->data.inl;
    self->data.b.ptr = p;
    self->data.count = 0;
    p = (u8*)self->rel.inl;
    self->rel.b.owned = 0;
    self->rel.b.len = 0;
    self->rel.b.cap = 0x400;
    self->rel.b.ptr = p;
    self->rel.count = 0;
    self->lastSub = -1;
    return self;
}

// @ 0x10b1d850 V7DebugSSectionWriter_db_signature
// V7DebugSSectionWriter::db_signature: CV_SIGNATURE_C13 (4) once, at the start of the section. regs: this eax
void __fastcall V7DebugSSectionWriter_db_signature(V7DebugSSectionWriter* self)
{
    ARR4K* d = &self->data;
    if (d->count != 0) DBGH_ICE(0x99);
    if (self->lastSub != -1) DBGH_ICE(0x9a);
    Sb4kAppendDWord(d, 4);
}

// @ 0x10b1d8a0 DebugSLines_ctor
// DebugSLines::DebugSLines: type 0xf2, 0x400 symbol bytes, 0x100 relocation bytes, 0x800 line bytes, 0x400 columns
DebugSLines* __fastcall DebugSLines_ctor(DebugSLines* self)
{
    self->s.type = 0xf2;
    self->s.sym.b.owned = 0;
    self->s.sym.b.len = 0;
    self->s.sym.size = 0;
    self->s.sym.b.ptr = self->s.sym.inl;
    self->s.sym.b.cap = 0x400;
    self->s.rel.b.owned = 0;
    self->s.rel.b.len = 0;
    self->s.rel.b.cap = 0x100;
    self->s.rel.count = 0;
    self->s.rel.b.ptr = (u8*)self->s.rel.inl;
    self->lines.b.owned = 0;
    self->lines.b.len = 0;
    self->lines.b.cap = 0x800;
    self->lines.count = 0;
    self->lines.b.ptr = (u8*)self->lines.inl;
    self->cols.cap = 0x400;
    self->cols.owned = 0;
    self->cols.len = 0;
    self->cols.ptr = self->colsInl;
    self->colsCount = 0;
    return self;
}

// @ 0x10b1d940 DebugSOptimizedCodeSymbols_ctor
// DebugSOptimizedCodeSymbols::DebugSOptimizedCodeSymbols: same code as DebugSSymbols::DebugSSymbols (type 0xf1,
// 0x400 symbol bytes, 0x100 relocation bytes)
__declspec(noinline) DebugSSymbols* __fastcall DebugSOptimizedCodeSymbols_ctor(DebugSSymbols* self)
{
    self->s.type = 0xf1;
    self->s.sym.b.ptr = self->s.sym.inl;
    self->s.sym.b.owned = 0;
    self->s.sym.b.len = 0;
    self->s.sym.b.cap = 0x400;
    self->s.sym.size = 0;
    self->s.rel.b.owned = 0;
    self->s.rel.b.len = 0;
    self->s.rel.b.cap = 0x100;
    self->s.rel.b.ptr = (u8*)self->s.rel.inl;
    self->s.rel.count = 0;
    return self;
}

// @ 0x10b1d940 DebugSSymbols_ctor
// DebugSSymbols::DebugSSymbols (identical code; one address)
DebugSSymbols* __fastcall DebugSSymbols_ctor(DebugSSymbols* self)
{
    self->s.type = 0xf1;
    self->s.sym.b.ptr = self->s.sym.inl;
    self->s.sym.b.owned = 0;
    self->s.sym.b.len = 0;
    self->s.sym.b.cap = 0x400;
    self->s.sym.size = 0;
    self->s.rel.b.owned = 0;
    self->s.rel.b.len = 0;
    self->s.rel.b.cap = 0x100;
    self->s.rel.b.ptr = (u8*)self->s.rel.inl;
    self->s.rel.count = 0;
    return self;
}

// @ 0x10b1d990 DebugSSectionWriter_EmitSection
// DebugSSectionWriter::EmitSection: writes the collected bytes into the object's section, then applies the
// relocations; returns the section offset where this block starts.
unsigned long __fastcall DebugSSectionWriter_EmitSection(DebugSSectionWriter* self)
{
    MODULE* savedModule = Module;
    unsigned long start;
    unsigned i;
    if (self->sym == 0) return 0;
    obj_setcurrent(self->sym);
    start = self->sym->offset;
    obj_mbyte(self->data.b.ptr, self->data.count);
    self->sym->offset += self->data.count;
    for (i = 0; i < self->rel.count; i++) {
        RELOC* r = (RELOC*)self->rel.b.ptr + i;
        int off = r->off - self->data.count;
        Module = ((SSR*)r->sym)->module;
        switch (r->kind) {
        case 0: obj_fixfaroffset48(off, r->sym); break;
        case 1: obj_fix2faroffsets48(off, r->sym, r->sym2); break;
        case 2: obj_fixTokenOffset(off, r->sym, 1); break;
        case 3: obj_FPOfixoffset(off, r->sym); break;
        }
    }
    Module = savedModule;
    return start;
}

// @ 0x10b1da70 V6DebugSSectionWriter_cpyname
// V6DebugSSectionWriter::cpyname(char* dst, uint cap, const char* name): length-prefixed (Pascal) copy, at most
// 0xff chars. regs: dst eax, name esi
int __fastcall V6DebugSSectionWriter_cpyname(V6DebugSSectionWriter* self, char* dst, unsigned cap, const char* name)
{
    int n;
    if (name == 0) n = 0;
    else {
        n = (int)strlen(name);
        if (n > 0xff) {
            if (Wrn4786) warning_sz(1, 0x312, name, 0xff);
            TruncStFromSz(dst, name, n);
            return 0xff;
        }
    }
    dst[0] = (char)n;
    strncpy_s(dst + 1, 0xff, name, n);
    return n;
}

// @ 0x10b1daf0 V6DebugSSectionWriter_AppendName
// V6DebugSSectionWriter::AppendName(const char* name): the Pascal string into the section. regs: this ebp, name
void __fastcall V6DebugSSectionWriter_AppendName(V6DebugSSectionWriter* self, const char* name)
{
    char buf[0x100];
    int n = V6DebugSSectionWriter_cpyname(self, buf, sizeof buf, name);
    buf[0] = (char)n;
    Array_U8_4096_Append(&self->data, (const u8*)buf);
    ArrAppend4K(&self->data, buf + 1, n);
}

// word/dword into the V6 writer, one byte per Append as the original does (Array<char,4096>::Append, 0x10cd3cb0)
static void V6Byte(V6DebugSSectionWriter* w, unsigned b) { u8 v = (u8)b; Array_U8_4096_Append(&w->data, (const u8*)&v); }
static void V6Word(V6DebugSSectionWriter* w, unsigned v) { Arr4kWord(&w->data, (unsigned short)v); }

// @ 0x10b1db50 V6DebugSSectionWriter_db_objname
// V6DebugSSectionWriter::db_objname(MOD*): S_OBJNAME (9) with the object's full path
void __fastcall V6DebugSSectionWriter_db_objname(V6DebugSSectionWriter* self, MODULE* mod)
{
    char path[0x30a];
    wchar_t wpath[0x106];
    wchar_t* src;
    unsigned len;
    u8 wb[8];
    if (!Self_build) {
        if (_wfullpath(wpath, (wchar_t*)mod->objName, 0x104) == 0) { Nerrors++; fatal(1, ICE_FILE, 0xf6); }
        src = wpath;
    } else
        src = (wchar_t*)mod->objName;
    WideCharToMultiByte(0, 0, src, -1, path, 0x30a, 0, 0);
    len = (unsigned)strlen(path);
    *(unsigned*)wb = (len + 7) & 0xffff;
    Array_U8_4096_Append(&self->data, (const u8*)wb); Array_U8_4096_Append(&self->data, (const u8*)(wb + 1));
    *(unsigned*)wb = 9;
    Array_U8_4096_Append(&self->data, (const u8*)wb); Array_U8_4096_Append(&self->data, (const u8*)(wb + 1));
    *(unsigned*)wb = MOD_OBJSIG(mod);
    Array_U8_4096_Append(&self->data, (const u8*)wb); Array_U8_4096_Append(&self->data, (const u8*)(wb + 1));
    Array_U8_4096_Append(&self->data, (const u8*)(wb + 2)); Array_U8_4096_Append(&self->data, (const u8*)(wb + 3));
    V6DebugSSectionWriter_AppendName(self, path);
}

// @ 0x10b1dcb0 V6DebugSSectionWriter_db_compile2
// V6DebugSSectionWriter::db_compile2(MOD*): S_COMPILE2 (0x1013): machine, flags, cpu, front-end version, the
// compiler name and, unless self-build, the enc_* environment values (cwd, cl, cmd, src, pdb) as key/value pairs.
void __fastcall V6DebugSSectionWriter_db_compile2(V6DebugSSectionWriter* self, MODULE* mod)
{
    char* enc_cwd = 0; char* enc_cl = 0; char* enc_cmd = 0; char* enc_src = 0; char* enc_pdb = 0;
    int lcwd = 0, lcl = 0, lcmd = 0, lsrc = 0, lpdb = 0;       // string length + 1
    int kcwd = 0, kcl = 0, kcmd = 0, ksrc = 0, kpdb = 0;       // 4 / 3 = length of "cwd"/"cl" + prefix, 0 when absent
    u8 flags, isCil;
    if (!Self_build) {
        _dupenv_s(&enc_cwd, 0, "enc_cwd"); if (enc_cwd) { kcwd = 4; lcwd = (int)strlen(enc_cwd) + 1; }
        _dupenv_s(&enc_cl, 0, "enc_cl");   if (enc_cl)  { kcl = 3;  lcl = (int)strlen(enc_cl) + 1; }
        _dupenv_s(&enc_cmd, 0, "enc_cmd"); if (enc_cmd) { kcmd = 4; lcmd = (int)strlen(enc_cmd) + 1; }
        _dupenv_s(&enc_src, 0, "enc_src"); if (enc_src) { ksrc = 4; lsrc = (int)strlen(enc_src) + 1; }
        _dupenv_s(&enc_pdb, 0, "enc_pdb"); if (enc_pdb) { kpdb = 4; lpdb = (int)strlen(enc_pdb) + 1; }
    }
    V6Word(self, (kcwd + lcwd + kcl + lcl + kcmd + lcmd + ksrc + lsrc + kpdb + lpdb + 0x38) & 0xffff);
    V6Word(self, 0x1013);
    flags = 0;
    if (EnC_build || EnC_rebuild) flags = 1;
    if ((mod->flags44c & 0x2000) == 0) flags |= 2;
    if (Fcvtcil) flags |= 0x80;
    else if (Ltcg) flags |= 4;
    if ((int)(char)(mod->flags454 & 0xff) < 0) flags |= 0x10;
    if (mod->flags44c & 0x20000) flags |= 0x20;
    if (mod->flags454 & 4) flags |= 0x40;
    isCil = (mod->flags444 & 4) != 0;
    V6Byte(self, MOD_MACHINE(mod));
    V6Byte(self, flags);
    V6Byte(self, isCil);
    V6Byte(self, 0);
    V6Word(self, mod->cpuLevel);
    V6Word(self, FeMajor);
    V6Word(self, FeMinor);
    V6Word(self, FeBuild);
    V6Word(self, 0xe);
    V6Word(self, 0);
    V6Word(self, 0xc627);
    V6DebugSSectionWriter_AppendName(self, "Microsoft (R) Optimizing Compiler");
    if (enc_cwd) { V6DebugSSectionWriter_AppendName(self, "cwd"); V6DebugSSectionWriter_AppendName(self, enc_cwd); free(enc_cwd); }
    if (enc_cl)  { V6DebugSSectionWriter_AppendName(self, "cl");  V6DebugSSectionWriter_AppendName(self, enc_cl);  free(enc_cl); }
    if (enc_cmd) { V6DebugSSectionWriter_AppendName(self, "cmd"); V6DebugSSectionWriter_AppendName(self, enc_cmd); free(enc_cmd); }
    if (enc_src) { V6DebugSSectionWriter_AppendName(self, "src"); V6DebugSSectionWriter_AppendName(self, enc_src); free(enc_src); }
    if (enc_pdb) { V6DebugSSectionWriter_AppendName(self, "pdb"); V6DebugSSectionWriter_AppendName(self, enc_pdb); free(enc_pdb); }
    V6Byte(self, 0);
    V6Byte(self, 0);
}

// @ 0x10b1e140 V7DebugSSectionWriter_AddSubsection
// V7DebugSSectionWriter::AddSubsection(DebugSSubsection&): appends the subsection (merging into the previous
// header when the type repeats, except 0xf0/0xf2) and its relocations; returns its offset in the section data.
unsigned long __fastcall V7DebugSSectionWriter_AddSubsection(V7DebugSSectionWriter* self, DebugSSubsection* sub)
{
    unsigned long pos;
    unsigned lastType;
    unsigned i;
    if (sub->sym.size == 0) return 0;
    pos = self->data.count;
    lastType = self->lastSub == -1 ? 0xf0 : *(u32*)(self->data.b.ptr + self->lastSub);
    if (lastType == sub->type && sub->type != 0xf0 && sub->type != 0xf2) {
        if (self->lastSub == -1) { Nerrors++; fatal(1, ICE_FILE, 0x1dd); }
        *(u32*)(self->data.b.ptr + self->lastSub + 4) += sub->sym.size;
    } else {
        if (self->lastSub != -1 && *(u32*)(self->data.b.ptr + self->lastSub) != 0xf0)
            ArrAppend4K(&self->data, DbgPad, (-(int)self->data.count) & 3);
        self->lastSub = self->data.count;
        pos = self->data.count + 8;
        if (pos & 3) { Nerrors++; fatal(1, ICE_FILE, 0x1fc); }
        Sb4kAppendDWord(&self->data, sub->type);
        Sb4kAppendDWord(&self->data, sub->sym.size);
    }
    ArrAppend4K(&self->data, sub->sym.b.ptr, sub->sym.size);
    for (i = 0; i < sub->rel.count; i++) {
        RELOC r = ((RELOC*)sub->rel.b.ptr)[i];
        r.off += pos;
        RelAppend64(&self->rel, &r);
    }
    return pos;
}

// @ 0x10b1e2a0 V7DebugSSectionWriter_WriteSubsection
// V7DebugSSectionWriter::WriteSubsection(int type, const void* data, uint size): writes one subsection straight
// into the object (header, data, padding), bypassing the buffered path. regs: size eax; this, type, data on stack
void __fastcall V7DebugSSectionWriter_WriteSubsection(unsigned size, V7DebugSSectionWriter* self, int type, const void* data)
{
    if (size == 0) return;
    ArrAppend4K(&self->data, DbgPad, (-(int)self->data.count) & 3);
    obj_setcurrent(self->sym);
    Sb4kAppendDWord(&self->data, type);
    Sb4kAppendDWord(&self->data, size);
    obj_mbyte(self->data.b.ptr, self->data.count);
    self->sym->offset += self->data.count;
    obj_mbyte(data, size);
    self->sym->offset += size;
    obj_mbyte(DbgPad + 4, (-(int)size) & 3);
    self->sym->offset += (-(int)size) & 3;
}

// @ 0x10b1e330 V7DebugSSectionWriter_EmitSection
// V7DebugSSectionWriter::EmitSection: pads the data to 4 and emits. regs: this esi
unsigned long __fastcall V7DebugSSectionWriter_EmitSection(V7DebugSSectionWriter* self)
{
    ArrAppend4K(&self->data, DbgPad, (-(int)self->data.count) & 3);
    return DebugSSectionWriter_EmitSection(self);
}

// @ 0x10b1e360 DbgEmitStringTable
// DbgEmitStringTable: writes the module's string table as subsection 0xf3 and drops it
void __fastcall DbgEmitStringTable(void)
{
    MODULE* m = Module;
    STRTAB** pst = &MOD_STRTAB(m);
    STRTAB* st = *pst;
    V7DebugSSectionWriter w;
    if (st->charsSize == 0) return;
    V7DebugSSectionWriter_ctor(&w, DbgSec7Inl(m));
    V7DebugSSectionWriter_WriteSubsection(st->charsSize, &w, 0xf3, st->chars.ptr);
    *pst = 0;
    if (w.rel.b.owned && w.rel.b.ptr) w.rel.b.ptr[-8] = 0;
    if (w.data.b.owned && w.data.b.ptr) w.data.b.ptr[-8] = 0;
}

// @ 0x10b1e470 DbgAddStringToStringTable
// DbgAddStringToStringTable(const char* s): offset of s in the module's string table (added when new). regs: s edi
unsigned __fastcall DbgAddStringToStringTable(const char* s)
{
    STRTAB* st = MOD_STRTAB(Module);
    unsigned idx = 0;
    if (StringTable_Find(st, s, &idx))
        return ((u32*)st->idx.ptr)[idx];
    return StringTable_Add(st, s);
}

// FUNC / SSR_FUNC fields used by dbg.obj [il.h]
#define SSRF_LEN(s)       AT32(s, 0x64)     // SSR_FUNC+0x64 code length
#define SSRF_DBGSTART(s)  AT32(s, 0x70)     // S_GPROC32 DbgStart
#define SSRF_DBGEND(s)    AT32(s, 0x74)
#define SSRF_PADSIZE(s)   AT32(s, 0x40)     // frame pad size

static int db_symbol_with_offset_Class;      // function-static of db_symbol_with_offset (0x10d...)

// @ 0x10b1e4c0 ModFileHash_AddSourceFile
// ModFileHash::AddSourceFile(const char* name, uchar hashLen, uchar hashType, uchar* hash): the offset of the
// file's record {nameOff, len, type, hash, pad to 4} in the hash data; the same name+hash returns the same
// record. regs: name eax. Entries with the same name are told apart by a probe counter in the map key.
unsigned long __fastcall ModFileHash_AddSourceFile(ModFileHash* self, const char* name, unsigned char hashLen, unsigned char hashType, unsigned char* hash)
{
    STRTAB* st = MOD_STRTAB(Module);
    unsigned idx = 0;
    unsigned nameOff;
    unsigned probe;
    if (StringTable_Find(st, name, &idx))
        nameOff = ((u32*)st->idx.ptr)[idx];
    else
        nameOff = StringTable_Add(st, name);
    for (probe = 0; ; probe++) {
        HPAIR p;
        unsigned rec, pad, n;
        u8* r;
        p.keyLo = probe; p.keyHi = nameOff; p.value = 0; p.pad = 0;
        if (!HashedArray_Find(&self->hash, &p, &p, 0)) {
            rec = self->dataSize;
            if (rec & 3) { Nerrors++; fatal(1, ICE_FILE, 0x280); }
            GbAppend4(&self->data, &nameOff, 4, 0); self->dataSize += 4;
            GbAppend4(&self->data, &hashLen, 1, 0); self->dataSize += 1;
            GbAppend4(&self->data, &hashType, 1, 0); self->dataSize += 1;
            n = hashLen;
            GbAppend4(&self->data, hash, n, 0); self->dataSize += n;
            pad = (-(int)(n - 2)) & 3;
            GbAppend4(&self->data, DbgPad + 8, pad, 0); self->dataSize += pad;      // 0x10cf7c08
            p.keyLo = probe; p.keyHi = nameOff; p.value = rec;
            HashedArray_AppendHashed(&self->hash, &p, 0);
            return rec;
        }
        rec = p.value;
        r = self->data.ptr + rec;
        if (r[4] == hashLen && r[5] == hashType && memcmp(r + 6, hash, hashLen) == 0)
            return rec;
    }
}

// @ 0x10b1e900 ModFileHash_EmitFileHashes
// ModFileHash::EmitFileHashes: writes the file records as subsection 0xf4
void __fastcall ModFileHash_EmitFileHashes(ModFileHash* self)
{
    V7DebugSSectionWriter w;
    SSR* sec = DbgSec7Inl(Module);
    V7DebugSSectionWriter_ctor(&w, sec);
    V7DebugSSectionWriter_WriteSubsection(self->dataSize, &w, 0xf4, self->data.ptr);
    if (w.rel.b.owned && w.rel.b.ptr) w.rel.b.ptr[-8] = 0;
    if (w.data.b.owned && w.data.b.ptr) w.data.b.ptr[-8] = 0;
}

// @ 0x10b1ea50 ModFileHash_ctor
// ModFileHash::ModFileHash: empty data buffer and a 256-row hash table
ModFileHash* __fastcall ModFileHash_ctor(ModFileHash* self)
{
    u8* inl = self->inl;
    HASHARR* h = &self->hash;
    self->data.owned = 0;
    self->data.len = 0;
    self->data.cap = 0x1000;
    self->data.ptr = inl;
    self->dataSize = 0;
    FixedSizeArray_ctor(h, 0x100, 0);
    memset(h->b.ptr, 0, h->nrows * 0x18);
    h->used = 0;
    return self;
}

// the callback FpoGenerateFuncFPO gets: one 0x20-byte record into the subsection (inlined there)
static void __fastcall DebugSFrameData_append(void* self, FRAMEDATA* fd)
{
    DebugSFrameData* d = (DebugSFrameData*)self;
    GbAppend0(&d->s.sym.b, fd, 0x20, 0);
    AT32(d, 0x414) += 0x20;
}

// @ 0x10b1eab0 DebugSFrameData_db_framedata
// DebugSFrameData::db_framedata(FUNC*, int, SHRUNKREGSTRUCT*, long): one FPO subsection (type 0xf5) for the
// function: a relocation at the start of the record, a zero DWORD, then FpoGenerateFuncFPO fills in the rest
void __fastcall DebugSFrameData_db_framedata(DebugSFrameData* self, FUNC* f, int n, void* shrunk, long x)
{
    self->func = f;
    SubReloc(&self->s, 3, f->entry, 0);
    SubDWord(&self->s, 0);
    FpoGenerateFuncFPO(f, n, shrunk, x, DebugSFrameData_append, self);
    self->func = 0;
}

// @ 0x10b1eb30 DebugSLines_ResetFileBlock
// DebugSLines::ResetFileBlock(ulong fileId): starts an empty block (header = 0xc bytes)
void __fastcall DebugSLines_ResetFileBlock(DebugSLines* self, unsigned long fileId)
{
    unsigned long cbBlock = 0xc;
    self->fileId = fileId;
    self->nLines = 0;
    self->cbBlock = cbBlock;
    self->lines.b.len = 0;
    self->lines.count = 0;
    self->cols.len = 0;
    self->colsCount = 0;
    if (self->cbBlock != cbBlock) { Nerrors++; fatal(1, ICE_FILE, 0x2d3); }
}

// @ 0x10b1eb90 DebugSLines_InitLineNumbersForCon
// DebugSLines::InitLineNumbersForCon(FUNC*, int cbCon, int, ulong): the CV_LineSection header (offCon with a
// relocation against the function, segCon, flags, cbCon), then an empty file block
void __fastcall DebugSLines_InitLineNumbersForCon(DebugSLines* self, FUNC* f, int cbCon, int a3, unsigned long a4)
{
    self->offCon = 0;
    self->segCon = 0;
    self->cbCon = cbCon;
    self->flags = 0;
    SubReloc(&self->s, 0, f->entry, 0);
    SubDWord(&self->s, Wvm_flag ? 0xc : 0);
    SubWord(&self->s, 0);
    SubWord(&self->s, 0);
    SubDWord(&self->s, cbCon);
    DebugSLines_ResetFileBlock(self, 0);
}

// @ 0x10b1ec80 DebugSLines_StartNewFileBlock
void __fastcall DebugSLines_StartNewFileBlock(DebugSLines* self, const unsigned short* wname, unsigned char hashLen, unsigned char hashType, unsigned char* hash)
{
    int n = WideCharToMultiByte(65001, 0, (const wchar_t*)wname, -1, 0, 0, 0, 0);
    char* buf = (char*)_alloca(n);
    unsigned long id;
    WideCharToMultiByte(65001, 0, (const wchar_t*)wname, -1, buf, n, 0, 0);
    id = ModFileHash_AddSourceFile(MOD_FILEHASH(Module), buf, hashLen, hashType, hash);
    if (self->fileId != id)
        DebugSLines_FlushFileBlock(self);
    DebugSLines_ResetFileBlock(self, id);
}

// @ 0x10b1ed20 DebugSLines_FlushFileBlock
// DebugSLines::FlushFileBlock: appends the current block (file id, line count, size, lines, columns) to the
// subsection when it has lines
void __fastcall DebugSLines_FlushFileBlock(DebugSLines* self)
{
    self->nLines = self->lines.count;
    if (self->lines.count != 0) {
        SubDWord(&self->s, self->fileId);
        SubDWord(&self->s, self->nLines);
        SubDWord(&self->s, self->cbBlock);
        SubBytes(&self->s, self->lines.b.ptr, self->lines.count * 8);
        if (self->colsCount != 0)
            SubBytes(&self->s, self->cols.ptr, self->colsCount * 4);
    }
}

// @ 0x10b1edb0 DebugSLines_db_lines
// DebugSLines::db_lines(FUNC*, ulong): the line numbers of the function: walks the tuple stream, and for each
// instruction that starts a source line adds {offset, line | 0x80000000 (statement)} to the block of the file
// LinVirtualToPhysicalExtended maps it to. (Approximate: the control flow of the original is followed, the
// bookkeeping variables are named by role.)
void __fastcall DebugSLines_db_lines(DebugSLines* self, FUNC* f, unsigned long x)
{
    BLOCK* first = (BLOCK*)f->fg->g.first;
    LINEREC* t = *(LINEREC**)first->first;          // first tuple after the block's TK_BLOCK marker
    LINEREC* p;
    int lastLine = 0;
    int off = 0;                                    // byte offset of the current instruction in the function
    int newFile = 0;
    u16* file = 0;
    u16* lastFile = 0;
    unsigned char* hash = 0;
    CVLINE cl;
    unsigned phys;
    DebugSLines_InitLineNumbersForCon(self, f, AT32(f->entry, 0x64), 0, x);
    if (!Wvm_flag) {
        for (p = t; p; p = p->next) {
            if (p->line != 0) {
                lastLine = p->line + f->baseLine;
                hash = 0;
                phys = LinVirtualToPhysicalExtended(lastLine, &file, (struct tagSOURCEHASH**)&hash);
                newFile = 0;
                DebugSLines_StartNewFileBlock(self, file, hash[0], hash[1], hash + 2);
                cl.off = 0;
                cl.line = (phys & 0xffffff) | 0x80000000;
                LineAppend256(&self->lines, &cl);
                self->cbBlock += 8;
                break;
            }
        }
    }
    for (; t && (t->kind != OPSEGMENT || AT8(AT32(t, 0x20), 0x4d) != ' '); t = t->next) {
        if (AT8(t, 9) & 1) {
            if (t->line != 0 && lastLine != (int)t->line + f->baseLine) {
                int line = (int)t->line + f->baseLine;
                hash = 0;
                file = 0;
                phys = LinVirtualToPhysicalExtended(line, &file, (struct tagSOURCEHASH**)&hash);
                if (file != lastFile) {
                    lastFile = file;
                    DebugSLines_StartNewFileBlock(self, file, hash[0], hash[1], hash + 2);
                }
                lastLine = line;
                newFile = 0;
                if (off >= 0) {
                    cl.off = off;
                    cl.line = (phys & 0xffffff) | 0x80000000;
                    LineAppend256(&self->lines, &cl);
                    self->cbBlock += 8;
                }
            }
            off += (u8)t->cnt;
        }
    }
    DebugSLines_FlushFileBlock(self);
    if (self->s.sym.size == 0xc) {                  // only the header: drop it
        self->s.sym.b.len = 0;
        self->s.sym.size = 0;
        self->s.rel.b.len = 0;
        self->s.rel.count = 0;
    }
}

// @ 0x10b1ef70 DebugSSymbols_db_entry
// DebugSSymbols::db_entry(FUNC*, bool first): all symbol records of one function: S_GPROC32/LPROC32 (or the
// managed variant), S_FRAMEPROC, the /GS cookie, locals, call-site info, S_END, then the separated (cold) part
void __fastcall DebugSSymbols_db_entry(DebugSSymbols* self, FUNC* f, int first)
{
    SSR_FUNC* fn = f->entry;
    unsigned cls;
    if ((fn->module->flags44c & 0x2000) == 0) return;
    if (fn->cls != 4 || ((cls = (fn->attr >> 5) & 0xf) != 5 && cls != 3)) { Nerrors++; fatal(1, ICE_FILE, 0x3fe); }
    if (first) {
        if (Wvm_flag != 0) DebugSSymbols_wmdb_procstart(self, fn);
        else DebugSSymbols_db_procstart(self, fn);
    }
    DebugSSymbols_db_frameproc(self, fn);
    if ((Module->flags44c & 0x20000) && FUNC_COOKIE(f) != 0 && Wvm_flag == 0)
        DebugSSymbols_db_framecookie(self, 0, 0);
    if (UseOldHandlers == 0 && (Module->flags44c & 0x20000) && Wvm_flag == 0
        && ((fn->flags & 0x1000) || (f->flags & 0x140000)))
        DebugSSymbols_db_framecookie(self, 0, FUNC_SAVEDREGS(f) * -4 - fn->frameSize + EbpAdj);
    LocBlk = FUNC_LOCBLK(Function);
    DebugSSymbols_db_locals(self, fn);
    DebugSSymbols_db_funcwalk(self, f);
    DebugSSymbols_db_blockend(self);
    if (FUNC_SEPSYM(Function) != 0) {
        DebugSSymbols_db_sepstart(self, FUNC_SEPSYM(Function), fn, FUNC_SEPLEN(Function), 0);
        DebugSSymbols_db_blockend(self);
    }
}

// @ 0x10b1f0d0 DebugSSymbols_db_procstart
// DebugSSymbols::db_procstart(SYMBOL* fn): S_GPROC32 (0x1110) / S_LPROC32 (0x110f) with the undecorated name;
// functions in comdat-less/thunk modules get S_THUNK32 instead
void __fastcall DebugSSymbols_db_procstart(DebugSSymbols* self, SSR_FUNC* fn)
{
    char* name;
    unsigned len;
    if ((Function->flags & 0x2000) == 0 && ((Module->flags454 & 0x80) == 0 || (AT8(fn, 0x39) & 1) == 0)) {
        name = und_name_aux((SSR*)fn, 0, 0);
        len = (unsigned)strlen(name);
        SubWord(&self->s, (len + 0x26) & 0xffff);
        SubWord(&self->s, (0x1110 - ((fn->attr & 0x1e0) != 0xa0)) & 0xffff);
        SubDWord(&self->s, 0);                      // pParent
        SubDWord(&self->s, 0);                      // pEnd
        SubDWord(&self->s, 0);                      // pNext
        SubDWord(&self->s, SSRF_LEN(fn));
        SubDWord(&self->s, SSRF_DBGSTART(fn));
        SubDWord(&self->s, SSRF_DBGEND(fn));
        DebugSSymbols_db_procinfo(self, fn);
        SubBytes(&self->s, name, len + 1);
    } else
        DebugSSymbols_db_thunk(self, fn);
}

// @ 0x10b1f210 DebugSSymbols_db_procinfo
// DebugSSymbols::db_procinfo(SYMBOL* fn): the tail of a procedure record: type, offset+segment (relocated), flags
void __fastcall DebugSSymbols_db_procinfo(DebugSSymbols* self, SSR_FUNC* fn)
{
    u8 flags;
    SubDWord(&self->s, fn->feType);
    SubReloc(&self->s, Wvm_flag == 0 ? 0 : 2, (SSR*)fn, 0);
    SubDWord(&self->s, 0);                          // offset
    SubWord(&self->s, 0);                           // segment
    flags = (Function->flags & 0x400) == 0;         // CV_PFLAG_NOFPO
    if (fn->fl32 & 0x80) flags |= 8;                // CV_PFLAG_NEVER? (noreturn)
    SubByte(&self->s, flags);
}

// @ 0x10b1f2f0 DebugSSymbols_db_thunk
// DebugSSymbols::db_thunk(SYMBOL* fn): S_THUNK32 (0x1102) for a thunk function
void __fastcall DebugSSymbols_db_thunk(DebugSSymbols* self, SSR_FUNC* fn)
{
    char* name = und_name_aux((SSR*)fn, 0, 1);
    unsigned len = (unsigned)strlen(name);
    SubWord(&self->s, (len + 0x18) & 0xffff);
    SubWord(&self->s, 0x1102);
    SubDWord(&self->s, 0);                          // pParent
    SubDWord(&self->s, 0);                          // pEnd
    SubDWord(&self->s, 0);                          // pNext
    SubReloc(&self->s, 0, (SSR*)fn, 0);
    SubDWord(&self->s, 0);                          // offset
    SubWord(&self->s, 0);                           // segment
    SubWord(&self->s, (unsigned short)SSRF_LEN(fn));    // length
    SubByte(&self->s, 3);                           // ordinal: CV_THUNK_ORDINAL_TRAMPINCREMENTAL-ish
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b1f470 DebugSSymbols_db_frameproc
// DebugSSymbols::db_frameproc(SYMBOL* fn): S_FRAMEPROC (0x1012): frame size, pad, the flags word (also stored in
// fn+0x78 with its position in fn+0x7c so db_frameproc_update can patch it)
void __fastcall DebugSSymbols_db_frameproc(DebugSSymbols* self, SSR_FUNC* fn)
{
    u32 ff = Function->flags;
    u32 flags;
    int offPad;
    flags = (ff & 0x200) != 0;
    if (ff & 0x100) flags |= 2;
    if (ff & 0x10) flags |= 8;
    if (ff & 0x540000) flags |= 0x10;
    if (fn->flags50 & 0x2080) flags |= 0x20;
    if (Function->entry->flags & 0x1000) flags |= 0x40;
    if (Function->entry->flags & 0x400) flags |= 0x80;
    if ((Module->flags44c & 0x20000) && FUNC_COOKIE(Function) != 0) {
        flags |= 0x100;
        if (PostStackPack == 0) flags |= 0x500;
    }
    if ((ff & 8) == 0) flags |= 0x200;
    if (AT8(fn, 0x8f) & 2) flags |= 0x800;
    if (fn->flags50 & 0x200000) flags |= 0x1000;
    offPad = fn->frameSize - SSRF_PADSIZE(fn);
    if (FWvmManagedNative != 0 && Wvm_flag == 0)
        offPad -= *(int*)((char*)ATP(fn, 0x4c) + 0x15);
    if (EnC_build == 0 && EnC_rebuild == 0) offPad = 0;
    SubWord(&self->s, 0x1c);
    SubWord(&self->s, 0x1012);
    SubDWord(&self->s, fn->frameSize);              // cbFrame
    SubDWord(&self->s, SSRF_PADSIZE(fn));           // cbPad
    SubDWord(&self->s, offPad);                     // offPad
    SubDWord(&self->s, FUNC_SAVEDREGS(Function) * 4);   // cbSaveRegs
    if (Wvm_flag == 0) {
        if ((Function->flags & 0x540000) == 0) {
            if (Function->entry->flags & 0x1000)
                DebugSSubsection_GenerateReloc(&self->s, 0, (SSR*)Scope_table, 0);
        } else {
            RELOC r;
            r.kind = 0; r.off = self->s.sym.size; r.sym = get_handler_thunk_label(); r.sym2 = 0;
            RelAppend16(&self->s.rel, &r);
        }
    }
    SubDWord(&self->s, 0);                          // offExHdlr
    SubWord(&self->s, 0);                           // sectExHdlr
    SSRF_FRAMEFLAGS(fn) = flags;
    SSRF_FRAMEPOS(fn) = self->s.sym.size;
    SubDWord(&self->s, flags);
}

// @ 0x10b1f6f0 DebugSSymbols_db_frameproc_update
// DebugSSymbols::db_frameproc_update(SYMBOL* fn): when the function turned out to need the 0x800 flag after its
// S_FRAMEPROC was written, patches that DWORD in the object. regs: fn esi
void __fastcall DebugSSymbols_db_frameproc_update(DebugSSymbols* self, SSR_FUNC* fn)
{
    unsigned flags;
    if (SSRF_FRAMEPOS(fn) != 0 && (AT8(fn, 0x8f) & 2) && ((flags = SSRF_FRAMEFLAGS(fn)) | 0x800) != flags) {
        flags |= 0x800;
        obj_setcurrent(DbgGetDebugSSectionForSymbol((SSR*)fn));
        CoffPatchMbyte(&flags, 4, SSRF_FRAMEPOS(fn));
    }
}

// @ 0x10b1f740 DebugSSymbols_db_stacksym
// DebugSSymbols::db_stacksym(SYMBOL* sym, int off): S_BPREL32 (0x110b), or S_REGREL32 (0x1111) when the frame is
// addressed through another register; under /clr (Wvm_flag) the attribute-slot form
void __fastcall DebugSSymbols_db_stacksym(DebugSSymbols* self, SSR* sym, int off)
{
    char* name;
    unsigned len;
    int isRegRel, wide;
    int frameOff;
    if (Wvm_flag != 0) {
        DebugSSymbols_db_attrSlotSym(self, sym);
        return;
    }
    if ((Module->flags44c & 0x800000) == 0 || (ATP(Function, 0x4c) == 0 && (Function->flags & 0x20000000) == 0)) {
        wide = 0;
        isRegRel = ((sym->attr & 0x1c000) == 0xc000 && (void*)Function->paramFrameReg != (void*)Function->localFrameReg) ? 2 : 0;
    } else {
        wide = 1;
        isRegRel = 2;
    }
    name = und_name_aux(sym, 0, 0);
    len = (unsigned)strlen(name);
    SubWord(&self->s, (len + isRegRel + 0xb) & 0xffff);
    SubWord(&self->s, (0x110b + (isRegRel != 0 ? 6 : 0)) & 0xffff);
    frameOff = sym->offset + off;
    if (sym->offset != 0 && (void*)Function->paramFrameReg == (void*)&RegSymFrame)
        frameOff -= 4;
    SubDWord(&self->s, frameOff);
    SubDWord(&self->s, sym->feType);
    if (wide || isRegRel != 0)
        SubWord(&self->s, ((SYM*)((sym->attr & 0x1c000) == 0xc000 ? Function->paramFrameReg : Function->localFrameReg))->u28.hwReg + 0x11);
    SubBytes(&self->s, name, len + 1);
}

// helper at 0x10b1f920 (not a listed function): pointer past the leading digits of p, 0 when there are none
// @ 0x10b1f920 DbgSkipDigits
static char* DbgSkipDigits(char* p)
{
    char* q = p;
    while (isdigit((unsigned char)*q)) q++;
    return q != p ? q : 0;
}

// @ 0x10b1f960 DebugSSymbols_db_locsym
// DebugSSymbols::db_locsym(SYMBOL* sym, long off): S_LDATA32 (0x110c) for a function-local static, with the
// "`anonymous namespace'::" / "`func'::`N'::" prefixes stripped; token form 0x111c for managed data
void __fastcall DebugSSymbols_db_locsym(DebugSSymbols* self, SSR* sym, long off)
{
    char* name = und_name_aux(sym, 0, 0);
    unsigned len;
    if (strncmp(name, "`anonymous namespace'::", 0x17) == 0)
        name += 0x17;
    else {
        char* p = strrchr(name, '`');
        if (p != 0)
            name = DbgSkipDigits(p + 1) + 3;
    }
    len = (unsigned)strlen(name);
    SubWord(&self->s, (len + 0xd) & 0xffff);
    if ((Module->flags454 & 0x80) == 0 && ((sym->flags & 0x200000) == 0 || (sym->flags & 0x1000000) == 0)) {
        SubWord(&self->s, 0x110c);
        SubDWord(&self->s, sym->feType);
        SubReloc(&self->s, 0, sym, 0);
    } else {
        SubWord(&self->s, 0x111c);
        SubReloc(&self->s, 2, sym, 0);
        SubDWord(&self->s, AT32(sym, 0x47));
    }
    SubDWord(&self->s, off);
    SubWord(&self->s, 0);
    SubBytes(&self->s, name, len + 1);
    if (sym->cls == 1) sym->attr |= 0x20000000;
}

// @ 0x10b1fb80 DebugSSymbols_db_regsym
// DebugSSymbols::db_regsym(SYMBOL* sym): S_REGISTER (0x1106): a variable living in a register
void __fastcall DebugSSymbols_db_regsym(DebugSSymbols* self, SSR* sym)
{
    char* name = und_name_aux(sym, 0, 0);
    unsigned len = (unsigned)strlen(name);
    SubWord(&self->s, (len + 9) & 0xffff);
    SubWord(&self->s, 0x1106);
    SubDWord(&self->s, sym->feType);
    SubWord(&self->s, MdmDebugReg(sym) & 0xffff);
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b1fc80 DebugSSymbols_db_locals
void __fastcall DebugSSymbols_db_locals(DebugSSymbols* self, SSR_FUNC* fn)
{
    int depth0;
    int merged;
    if (LocBlk == 0) return;
    merged = Globopt_flag != 0 && FWvmSafe == 0;
    depth0 = (short)((LOCBLK*)LocBlk)->depth;
    do {
        LOCBLK* b = (LOCBLK*)LocBlk;
        LOCSYMNODE* n;
        int opened;
        if ((short)b->depth < depth0) return;
        if (b->syms == 0 || (short)b->depth < 3 || merged)
            opened = 0;
        else {
            opened = 1;
            DebugSSymbols_db_blockstart(self, (SSR*)fn, b->start, b->end - b->start);
        }
        for (n = b->syms; n != 0; n = n->next)
            DebugSSymbols_db_symbol_with_offset(self, n->sym, 0);
        LocBlk = b->next;
        if (LocBlk != 0 && depth0 < (short)((LOCBLK*)LocBlk)->depth)
            DebugSSymbols_db_locals(self, fn);
        if (opened)
            DebugSSymbols_db_blockend(self);
    } while (LocBlk != 0);
}

// @ 0x10b1fd70 DebugSSymbols_db_symbol_with_offset
// DebugSSymbols::db_symbol_with_offset(SYMBOL* sym, long off): dispatches a symbol to the record writer for its
// class (data, label, function, alias, constant, typedef)
void __fastcall DebugSSymbols_db_symbol_with_offset(DebugSSymbols* self, SSR* sym, long off)
{
    int anonNs = 0;
    unsigned sclass;
    if (!((sym->fl32 & 4) != 0 ||
          (sym->cls == 1 && ((sym->attr & 0x1c000) == 0xc000 ||
                             ((sym->attr & 0x1c000) == 0x4000 && ((sym->flags & 0x800) != 0 || (sym->attr & 0x20000) != 0))))))
        return;
    if (sym->cls == 1 && sym->name == 0) {
        if ((sym->module->flags44c & 0x400000) != 0 && (sym->flags & 0x600) == 0x600 && sym->seg != 0) {
            char c = (char)AT8(sym->seg, 0x4d);
            if (c == 0 || c == 0x1b || c == ' ' || c == 0x1f) {
                DebugSSymbols_db_cconst(self, sym);
                return;
            }
        }
        return;
    }
    switch (sym->cls) {
    case 1:
        if (sym->name[0] == '?') {
            char* p = und_name_aux(sym, 0, 1);
            if (p == 0) return;
            if (strncmp(p, "`anonymous namespace'::", 0x17) == 0)
                anonNs = 1;
            else {
                char* q;
                if (*p == 0) return;
                q = strrchr(p, '`');
                if (q != 0) {
                    if (q <= p) return;
                    if (q[-1] != ':') return;
                    p = DbgSkipDigits(q);
                    if (p == 0) return;
                    if (*p != '\'') return;
                }
            }
        }
        if (db_symbol_with_offset_Class == 0)
            db_symbol_with_offset_Class = (sym->attr >> 5) & 0xf;
        if (sym->subcls == 0 || sym->subcls == 0x24) {
            sclass = (sym->attr >> 14) & 7;
            if (sym->cls == 1 && (sclass == 1 || sclass == 3)) {
                if ((sym->attr & 0x20000) == 0) {
                    DebugSSymbols_db_stacksym(self, sym, off);
                    db_symbol_with_offset_Class = 0;
                    return;
                }
                if ((sym->attr & 0x1f) == 6) {
                    db_symbol_with_offset_Class = 0;
                    return;
                }
                DebugSSymbols_db_regsym(self, sym);
                db_symbol_with_offset_Class = 0;
                return;
            }
            if ((db_symbol_with_offset_Class != 4 && !anonNs) ||
                ((sclass = (sym->attr >> 14) & 7) != 6 && sclass != 2 && sclass != 4)) {
                DebugSSymbols_db_globsym(self, sym, off);
                db_symbol_with_offset_Class = 0;
                return;
            }
            DebugSSymbols_db_locsym(self, sym, off);
        }
        db_symbol_with_offset_Class = 0;
        return;
    case 3:
        if (sym->subcls != 0) {
            if (sym->subcls == 2) { DebugSSymbols_db_cconst(self, sym); return; }
            if (sym->subcls == 0x5a) { DebugSSymbols_db_annotation(self, sym); return; }
            if ((AT8(sym, 0x43) & 1) == 0) return;
        }
        DebugSSymbols_db_label(self, sym);
        return;
    case 4:
        if (sym->attr & 0x4000)
            DebugSSymbols_db_frameproc_update(self, (SSR_FUNC*)sym);
        break;
    case 7: {
        SSR* real = symlook(AT32(sym, 0x5a), sym->module);
        if (real->fl32 & 4) {
            int off2 = sym->offset;
            char* oldName = real->name;
            int oldType = real->feType;
            real->name = sym->name;
            real->feType = sym->feType;
            if ((real->attr & 0x80000) && real->subcls == 0x26)
                real->subcls = sym->subcls;
            db_symbol_with_offset_Class = (sym->attr >> 5) & 0xf;
            DebugSSymbols_db_symbol_with_offset(self, real, off2 + off);
            real->name = oldName;
            real->feType = oldType;
            real->subcls = 0x26;
            db_symbol_with_offset_Class = 0;
            return;
        }
        break;
    }
    case 8:
        DebugSSymbols_db_constant(self, sym);
        return;
    case 0xb:
        DebugSSymbols_db_typedef(self, sym);
        return;
    }
}

// @ 0x10b200e0 DebugSSymbols_db_sepstart
// DebugSSymbols::db_sepstart(SYMBOL* sepSym, SYMBOL* entry, long len, long): S_SEPCODE (0x1132) for the
// separated cold part of a function (relocation kind 1: both far offsets)
void __fastcall DebugSSymbols_db_sepstart(DebugSSymbols* self, SSR* sepSym, SSR* entry, long len, long unused)
{
    SubWord(&self->s, 0x1e);
    SubWord(&self->s, 0x1132);
    SubDWord(&self->s, 0);                          // pParent
    SubDWord(&self->s, 0);                          // pEnd
    SubDWord(&self->s, len);                        // length
    SubDWord(&self->s, 0);                          // flags
    SubReloc(&self->s, 1, sepSym, entry);
    SubDWord(&self->s, 0);                          // off
    SubDWord(&self->s, 0);                          // offParent
    SubWord(&self->s, 0);                           // sect
    SubWord(&self->s, 0);                           // sectParent
}

// @ 0x10b20210 DebugSSymbols_db_blockstart
// DebugSSymbols::db_blockstart(SYMBOL* fn, long off, long len): S_BLOCK32 (0x1103), anonymous
void __fastcall DebugSSymbols_db_blockstart(DebugSSymbols* self, SSR* fn, long off, long len)
{
    SubWord(&self->s, 0x15);
    SubWord(&self->s, 0x1103);
    SubDWord(&self->s, 0);                          // pParent
    SubDWord(&self->s, 0);                          // pEnd
    SubDWord(&self->s, len);
    SubReloc(&self->s, 0, fn, 0);
    SubDWord(&self->s, off - fn->offset);
    SubWord(&self->s, 0);                           // segment
    SubByte(&self->s, 0);                           // empty name
}

// @ 0x10b20330 DebugSSymbols_db_blockend
// DebugSSymbols::db_blockend: S_END (6)
void __fastcall DebugSSymbols_db_blockend(DebugSSymbols* self)
{
    SubWord(&self->s, 2);
    SubWord(&self->s, 6);
}

// @ 0x10b203b0 DebugSSymbols_db_globsym
// DebugSSymbols::db_globsym(SYMBOL* sym, long off): S_GDATA32 (0x110d) / S_GTHREAD32 (0x1113) for a global
void __fastcall DebugSSymbols_db_globsym(DebugSSymbols* self, SSR* sym, long off)
{
    char* name = und_name_aux(sym, 0, 0);
    unsigned len = (unsigned)strlen(name);
    unsigned type = 0x110d;
    SubWord(&self->s, (len + 0xd) & 0xffff);
    if (sym->cls == 1 && (sym->flags & 0x1000)) type = 0x1113;
    if ((sym->flags & 0x200000) == 0 || (sym->flags & 0x1000000) == 0) {
        SubWord(&self->s, type);
        SubDWord(&self->s, sym->feType);
        SubReloc(&self->s, 0, sym, 0);
    } else {
        SubWord(&self->s, type);
        SubReloc(&self->s, 2, sym, 0);
        SubDWord(&self->s, 0);
    }
    SubDWord(&self->s, off);
    SubWord(&self->s, 0);
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b20550 DebugSSymbols_db_label
// DebugSSymbols::db_label(SYMBOL* sym): S_LABEL32 (0x1105)
void __fastcall DebugSSymbols_db_label(DebugSSymbols* self, SSR* sym)
{
    u8 flags = 0;
    char* name;
    unsigned len;
    if (AT8(sym, 0x43) & 2) flags = 0x10;
    if (sym->subcls == 0) name = und_name_aux(sym, 0, 1);
    else name = namestring2(sym, 0);
    len = (unsigned)strlen(name);
    SubWord(&self->s, (len + 10) & 0xffff);
    SubWord(&self->s, 0x1105);
    SubReloc(&self->s, 0, sym, 0);
    SubDWord(&self->s, 0);                          // offset
    SubWord(&self->s, 0);                           // segment
    SubByte(&self->s, flags);
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b206b0 DebugSSymbols_db_annotation
// DebugSSymbols::db_annotation(SYMBOL* sym): S_ANNOTATION (0x1019): the label's list of annotation strings
void __fastcall DebugSSymbols_db_annotation(DebugSSymbols* self, SSR* sym)
{
    typedef struct STRNODE { struct STRNODE* next; char* s; } STRNODE;
    STRNODE* n;
    unsigned count = 0;
    unsigned total = 10;
    for (n = (STRNODE*)sym->sym; n != 0; n = n->next) {     // SSR+0x10 is the annotation list of a 'Z' label
        total += (unsigned)strlen(n->s) + 1;
        count++;
    }
    SubWord(&self->s, total & 0xffff);
    SubWord(&self->s, 0x1019);
    SubReloc(&self->s, 0, sym, 0);
    SubDWord(&self->s, 0);                          // offset
    SubWord(&self->s, 0);                           // segment
    SubWord(&self->s, count & 0xffff);
    for (n = (STRNODE*)sym->sym; n != 0; n = n->next)
        SubBytes(&self->s, n->s, (unsigned)strlen(n->s) + 1);
}

// @ 0x10b208c0 DebugSSymbols_db_cconst
// DebugSSymbols::db_cconst(SYMBOL* sym): S_LDATA32 (0x110c) of an empty constant (the address-taken string/label
// placeholders): zero type, zero name
void __fastcall DebugSSymbols_db_cconst(DebugSSymbols* self, SSR* sym)
{
    SubWord(&self->s, 0xd);
    SubWord(&self->s, 0x110c);
    SubDWord(&self->s, 0);                          // typind
    SubReloc(&self->s, 0, sym, 0);
    SubDWord(&self->s, 0);                          // offset
    SubWord(&self->s, 0);                           // segment
    SubByte(&self->s, 0);                           // empty name
    if (sym->cls == 1) sym->attr |= 0x20000000;
}

// @ 0x10b209d0 DebugSSymbols_db_typedef
// DebugSSymbols::db_typedef(SYMBOL* sym): S_UDT (0x1108)
void __fastcall DebugSSymbols_db_typedef(DebugSSymbols* self, SSR* sym)
{
    char* name = und_name_aux(sym, 0, 0);
    unsigned len = (unsigned)strlen(name);
    SubWord(&self->s, (len + 7) & 0xffff);
    SubWord(&self->s, 0x1108);
    SubDWord(&self->s, sym->feType);
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b20a90 DebugSSymbols_db_numeric
// DebugSSymbols::db_numeric(char* out, __int64 v): the CodeView "numeric leaf" encoding of v; returns its length.
// Small non-negative values are stored as is, the rest as LF_CHAR/SHORT/USHORT/LONG/ULONG/QUADWORD/UQUADWORD
int __fastcall DebugSSymbols_db_numeric(DebugSSymbols* self, char* out, __int64 v)
{
    u8* o = (u8*)out;
    unsigned lo = (unsigned)v;
    int hi = (int)(v >> 32);
    if (hi < 0) {
        if (v >= -0x80) { o[0] = 0; o[1] = 0x80; o[2] = (u8)lo; return 3; }
        if (v >= -0x8000) { o[0] = 1; o[1] = 0x80; o[2] = (u8)lo; o[3] = (u8)(lo >> 8); return 4; }
        if (v >= -0x7fffffffLL - 1) {
            o[0] = 3; o[1] = 0x80; o[2] = (u8)lo; o[3] = (u8)(lo >> 8); o[4] = (u8)(lo >> 16); o[5] = (u8)(lo >> 24);
            return 6;
        }
        o[0] = 9; o[1] = 0x80;
        o[2] = (u8)lo; o[3] = (u8)(lo >> 8); o[4] = (u8)(lo >> 16); o[5] = (u8)(lo >> 24);
        o[6] = (u8)hi; o[7] = (u8)(hi >> 8); o[8] = (u8)(hi >> 16); o[9] = (u8)(hi >> 24);
        return 10;
    }
    if (hi == 0 && lo < 0x8000) { o[0] = (u8)lo; o[1] = (u8)(lo >> 8); return 2; }
    if (hi == 0 && lo < 0x10000) { o[0] = 2; o[1] = 0x80; o[2] = (u8)lo; o[3] = (u8)(lo >> 8); return 4; }
    if (hi == 0) {
        o[0] = 4; o[1] = 0x80; o[2] = (u8)lo; o[3] = (u8)(lo >> 8); o[4] = (u8)(lo >> 16); o[5] = (u8)(lo >> 24);
        return 6;
    }
    o[0] = 10; o[1] = 0x80;
    o[2] = (u8)lo; o[3] = (u8)(lo >> 8); o[4] = (u8)(lo >> 16); o[5] = (u8)(lo >> 24);
    o[6] = (u8)hi; o[7] = (u8)(hi >> 8); o[8] = (u8)(hi >> 16); o[9] = (u8)(hi >> 24);
    return 10;
}

// @ 0x10b20c70 DebugSSymbols_db_constant
// DebugSSymbols::db_constant(SYMBOL* sym): S_CONSTANT (0x1107): type, value as a numeric leaf, name. The
// value (1, 2, 4 or 8 bytes by the symbol's size field) is stored in the SSR at +0x63
void __fastcall DebugSSymbols_db_constant(DebugSSymbols* self, SSR* sym)
{
    char leaf[0x104];
    __int64 val;
    char* name;
    unsigned len;
    int n;
    switch ((int)(short)AT16(sym, 0x6b) - 1) {
    case 0: val = (signed char)AT8(sym, 0x63); break;
    case 1: val = (short)AT16(sym, 0x63); break;
    case 3: val = (int)AT32(sym, 0x63); break;
    case 7: val = (__int64)(((unsigned __int64)AT32(sym, 0x67) << 32) | AT32(sym, 0x63)); break;
    default: Nerrors++; fatal(1, ICE_FILE, 0xa4a);
    }
    name = und_name_aux(sym, 0, 1);
    len = (unsigned)strlen(name);
    n = DebugSSymbols_db_numeric(self, leaf, val);
    SubWord(&self->s, (len + n + 7) & 0xffff);
    SubWord(&self->s, 0x1107);
    SubDWord(&self->s, sym->feType);
    SubBytes(&self->s, leaf, n);
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b20e60 DebugSSymbols_db_compile2
// DebugSSymbols::db_compile2(MOD*): S_COMPILE2 (0x1116) as a CV8 record: flags, machine, front end/back end
// version, the compiler name and, unless self-build, the enc_* environment (cwd, cl, cmd, src, pdb) as
// zero-terminated key/value pairs (UTF-8)
void __fastcall DebugSSymbols_db_compile2(DebugSSymbols* self, MODULE* mod)
{
    char* vcwd = 0; char* vcl = 0; char* vcmd = 0; char* vsrc = 0; char* vpdb = 0;
    int lcwd = 0, lcl = 0, lcmd = 0, lsrc = 0, lpdb = 0;       // value length incl. NUL
    int kcwd = 0, kcl = 0, kcmd = 0, ksrc = 0, kpdb = 0;       // key length incl. NUL
    u8 flags;
    u8 b[4];
    u16 w;
    if (!Self_build) {
        wchar_t* e;
        e = 0; _wdupenv_s(&e, 0, L"enc_cwd");
        if (e) { lcwd = WideCharToMultiByte(65001, 0, e, -1, 0, 0, 0, 0); vcwd = (char*)_alloca(lcwd);
                 WideCharToMultiByte(65001, 0, e, -1, vcwd, lcwd, 0, 0); kcwd = 4; free(e); }
        e = 0; _wdupenv_s(&e, 0, L"enc_cl");
        if (e) { lcl = WideCharToMultiByte(65001, 0, e, -1, 0, 0, 0, 0); vcl = (char*)_alloca(lcl);
                 WideCharToMultiByte(65001, 0, e, -1, vcl, lcl, 0, 0); kcl = 3; free(e); }
        e = 0; _wdupenv_s(&e, 0, L"enc_cmd");
        if (e) { lcmd = WideCharToMultiByte(65001, 0, e, -1, 0, 0, 0, 0); vcmd = (char*)_alloca(lcmd);
                 WideCharToMultiByte(65001, 0, e, -1, vcmd, lcmd, 0, 0); kcmd = 4; free(e); }
        e = 0; _wdupenv_s(&e, 0, L"enc_src");
        if (e) { lsrc = WideCharToMultiByte(65001, 0, e, -1, 0, 0, 0, 0); vsrc = (char*)_alloca(lsrc);
                 WideCharToMultiByte(65001, 0, e, -1, vsrc, lsrc, 0, 0); ksrc = 4; free(e); }
        e = 0; _wdupenv_s(&e, 0, L"enc_pdb");
        if (e) { lpdb = WideCharToMultiByte(65001, 0, e, -1, 0, 0, 0, 0); vpdb = (char*)_alloca(lpdb);
                 WideCharToMultiByte(65001, 0, e, -1, vpdb, lpdb, 0, 0); kpdb = 4; free(e); }
    }
    SubWord(&self->s, (kcwd + lcwd + kcl + lcl + kcmd + lcmd + ksrc + lsrc + kpdb + lpdb + 0x37) & 0xffff);
    SubWord(&self->s, 0x1116);
    flags = 0;
    if (EnC_build != 0 || EnC_rebuild != 0) flags = 1;
    if ((mod->flags44c & 0x2000) == 0) flags |= 2;
    if (Fcvtcil == 0) { if (Ltcg != 0) flags |= 4; }
    else flags |= 0x80;
    if ((char)(mod->flags454 & 0xff) < 0) flags |= 0x10;
    if (mod->flags44c & 0x20000) flags |= 0x20;
    if (mod->flags454 & 4) flags |= 0x40;
    SubByte(&self->s, MOD_MACHINE(mod));
    SubByte(&self->s, flags);
    SubByte(&self->s, (mod->flags444 & 4) != 0);
    SubByte(&self->s, 0);
    SubWord(&self->s, mod->cpuLevel);
    SubWord(&self->s, FeMajor);
    SubWord(&self->s, FeMinor);
    SubWord(&self->s, FeBuild);
    SubWord(&self->s, 0xe);
    SubWord(&self->s, 0);
    SubWord(&self->s, 0xc627);
    SubBytes(&self->s, "Microsoft (R) Optimizing Compiler", 0x22);
    if (vcwd) { SubBytes(&self->s, "cwd", kcwd); SubBytes(&self->s, vcwd, lcwd); }
    if (vcl)  { SubBytes(&self->s, "cl", kcl);   SubBytes(&self->s, vcl, lcl); }
    if (vcmd) { SubBytes(&self->s, "cmd", kcmd); SubBytes(&self->s, vcmd, lcmd); }
    if (vsrc) { SubBytes(&self->s, "src", ksrc); SubBytes(&self->s, vsrc, lsrc); }
    if (vpdb) { SubBytes(&self->s, "pdb", kpdb); SubBytes(&self->s, vpdb, lpdb); }
    b[0] = 0;
    GbAppend0(&self->s.sym.b, b, 1, 0);             // terminating NUL: the original does not count it in size
}

// @ 0x10b214b0 DebugSSymbols_db_objname
// DebugSSymbols::db_objname(MOD*): S_OBJNAME (0x1101): signature and the object's full path (UTF-8)
void __fastcall DebugSSymbols_db_objname(DebugSSymbols* self, MODULE* mod)
{
    char path[0x30a];
    wchar_t wpath[0x106];
    wchar_t* src;
    unsigned len;
    if (!Self_build) {
        if (_wfullpath(wpath, (wchar_t*)mod->objName, 0x104) == 0) { Nerrors++; fatal(1, ICE_FILE, 0xb2e); }
        src = wpath;
    } else
        src = (wchar_t*)mod->objName;
    WideCharToMultiByte(65001, 0, src, -1, path, 0x30a, 0, 0);
    len = (unsigned)strlen(path);
    SubWord(&self->s, (len + 7) & 0xffff);
    SubWord(&self->s, 0x1101);
    SubDWord(&self->s, MOD_OBJSIG(mod));
    SubBytes(&self->s, path, len + 1);
}

// @ 0x10b21610 DebugSSymbols_wmdb_procstart
// DebugSSymbols::wmdb_procstart(SYMBOL* fn): the managed (/clr, Wvm_flag) form of db_procstart:
// S_GMANPROC/S_LMANPROC (0x112a/0x112b)
void __fastcall DebugSSymbols_wmdb_procstart(DebugSSymbols* self, SSR_FUNC* fn)
{
    char* name = und_name_aux((SSR*)fn, 0, (Function->flags >> 13) & 1);
    unsigned len = (unsigned)strlen(name);
    u8 flags;
    SubWord(&self->s, (len + 0x28) & 0xffff);
    SubWord(&self->s, ((fn->attr & 0x1e0) != 0xa0) + 0x112a);
    SubDWord(&self->s, 0);                          // pParent
    SubDWord(&self->s, 0);                          // pEnd
    SubDWord(&self->s, 0);                          // pNext
    SubDWord(&self->s, SSRF_LEN(fn));
    SubDWord(&self->s, SSRF_DBGSTART(fn));
    SubDWord(&self->s, SSRF_DBGEND(fn));
    SubReloc(&self->s, 2, (SSR*)fn, 0);             // token
    SubDWord(&self->s, 0);
    SubReloc(&self->s, 0, (SSR*)fn, 0);             // offset + segment
    SubDWord(&self->s, 0xc);
    SubWord(&self->s, 0);
    flags = (Function->flags & 0x400) == 0;
    if (fn->fl32 & 0x80) flags |= 8;
    SubByte(&self->s, flags);
    SubWord(&self->s, 0);                           // return register
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b21820 DebugSSymbols_db_attrSlotSym
// DebugSSymbols::db_attrSlotSym(SYMBOL* sym): S_MANSLOT-style record (0x1120) for a managed local/param slot
void __fastcall DebugSSymbols_db_attrSlotSym(DebugSSymbols* self, SSR* sym)
{
    char* name = und_name_aux(sym, 0, 1);
    unsigned len = (unsigned)strlen(name);
    SubWord(&self->s, (len + 0x13) & 0xffff);
    SubWord(&self->s, 0x1120);
    SubDWord(&self->s, sym->offset);                // slot index
    SubReloc(&self->s, 2, sym, 0);
    SubDWord(&self->s, 0);
    SubDWord(&self->s, 0);
    SubWord(&self->s, 0);
    SubWord(&self->s, (((sym->flags >> 13) & 1) * 2) | ((sym->attr & 0x1c000) == 0xc000));
    SubBytes(&self->s, name, len + 1);
}

// @ 0x10b219b0 DebugSSymbols_db_funcwalk
// DebugSSymbols::db_funcwalk(FUNC* f): when call-site info is on, walks the first block's instruction stream and
// writes an S_CALLSITEINFO for every call that has a signature type
void __fastcall DebugSSymbols_db_funcwalk(DebugSSymbols* self, FUNC* f)
{
    SSR_FUNC* fn;
    LINEREC* t;
    int off = 0;
    if (Wvm_flag != 0 || DebugCallSiteInfo == 0) return;
    fn = f->entry;
    t = *(LINEREC**)((BLOCK*)f->fg->g.first)->first;
    for (; t != 0; t = t->next) {
        if (AT8(t, 9) & 1) {
            if (AT32(t, 0x28) != 0 && AT8(AT32(t, 0x28), 8) != 4) {
                unsigned long ty = 0;
                int kind = t->b8;
                if (kind == 0x12 && TupHasBranchLabel((TUPLE*)t) == 0) ty = AT32(t, 0x34);
                else if (kind == 0x0f) ty = AT32(t, 0x38);
                if (ty != 0)
                    DebugSSymbols_db_callsiteinfo(self, (SSR*)fn, ty, off);
            }
            off += (u8)t->cnt;
        }
    }
}

// @ 0x10b21a30 DebugSSymbols_db_callsiteinfo
// DebugSSymbols::db_callsiteinfo(SYMBOL* fn, ulong typeIdx, int off): S_CALLSITEINFO (0x1139)
void __fastcall DebugSSymbols_db_callsiteinfo(DebugSSymbols* self, SSR* fn, unsigned long typeIdx, int off)
{
    SubWord(&self->s, 0xe);
    SubWord(&self->s, 0x1139);
    SubReloc(&self->s, 0, fn, 0);
    SubDWord(&self->s, off);
    SubWord(&self->s, 0);                           // section
    SubWord(&self->s, 0);                           // padding
    SubDWord(&self->s, typeIdx);
}

// @ 0x10b21b40 DebugSSymbols_db_framecookie
// DebugSSymbols::db_framecookie(SYMBOL* sym, long off): S_FRAMECOOKIE (0x113a): the /GS cookie's frame offset
// (from the cookie symbol when there is one), the frame register and the cookie type
void __fastcall DebugSSymbols_db_framecookie(DebugSSymbols* self, SSR* sym, long off)
{
    unsigned short reg = (unsigned short)(((SYM*)Function->localFrameReg)->u28.hwReg + 0x11);
    char type = 0;
    unsigned long v = off;
    if (sym != 0) {
        v = sym->offset;
        type = (reg != 0x15) + 1;
    }
    SubWord(&self->s, 10);
    SubWord(&self->s, 0x113a);
    SubDWord(&self->s, v);
    SubWord(&self->s, reg);
    SubByte(&self->s, type);
    SubByte(&self->s, 0);
}

// @ 0x10b21c60 DbgGetDebugSSectionForSymbol
// DbgGetDebugSSectionForSymbol(SYMBOL* sym): the debug section symbol whose subsections belong with sym's code:
// the comdat section's own one when sym lives in a comdat (-Gy) section, else the module's .debug$S. regs: sym eax
SSR* __fastcall DbgGetDebugSSectionForSymbol(SSR* sym)
{
    SSR* seg;
    int comdat = 0;
    if ((sym->flags & 0x20) != 0 && (sym->flags & 0x20000000) == 0)
        comdat = 1;
    else if (sym->cls == 9) {
        if (AT8(sym, 0x4c) == 7) comdat = 1;
    } else if (sym->seg != 0 && AT8(sym->seg, 0x4c) == 7)
        comdat = 1;
    if (comdat) {
        seg = sym->cls != 9 ? sym->seg : sym;
        if (AT8(seg, 0x5b) == 5) seg = (SSR*)AT32(seg, 0x57);
        if (AT8(seg, 0x4c) == 7 && AT32(seg, 0x4f) != 0)
            return (SSR*)AT32(seg, 0x5c);
        return (SSR*)AT32(sym->module, 0x2d0);
    }
    return DbgSec7Inl(sym->module);
}

// @ 0x10b21d30 DbgCreateDebugSSectionForSymbol
// DbgCreateDebugSSectionForSymbol(SYMBOL* sym): for a symbol in a comdat section without a debug section yet,
// creates the section (a comdat copy of the module's template) and writes its CV signature. regs: sym ecx
SSR* __fastcall DbgCreateDebugSSectionForSymbol(SSR* sym)
{
    SSR* seg;
    SSR* tmpl;
    SSR* n;
    int oldKey = Key;
    int comdat = 0;
    if ((sym->flags & 0x20) == 0) {
        if (sym->cls == 9) { if (AT8(sym, 0x4c) == 7) comdat = 1; }
        else if (sym->seg != 0 && AT8(sym->seg, 0x4c) == 7) comdat = 1;
    } else
        comdat = 1;
    if (comdat && (sym->flags & 0x20000000) == 0) {
        seg = sym->cls != 9 ? sym->seg : sym;
        if (AT8(seg, 0x5b) == 5) seg = (SSR*)AT32(seg, 0x57);
        if (AT32(seg, 0x5c) != 0)
            return (SSR*)AT32(seg, 0x5c);
        {
            V7DebugSSectionWriter w;
            tmpl = (SSR*)AT32(sym->module, 0x2d0);
            if (Key == 0) fatal(0x37);
            Key++;
            n = newcomdat(seg, 5, tmpl->name, AT32(tmpl, 0x3b), oldKey, (char)AT8(tmpl, 0x4d));
            AT32(n, 0x43) = AT32(tmpl, 0x43);
            AT32(n, 0x53) = AT32(tmpl, 0x53);
            if (AT8(tmpl, 0x4d) == 1) n->name = ".data";
            AT8(seg, 0x4e) |= 1;
            AT32(seg, 0x5c) = (unsigned)n;
            V7DebugSSectionWriter_ctor(&w, n);
            V7DebugSSectionWriter_db_signature(&w);
            ArrAppend4K(&w.data, DbgPad, (-(int)w.data.count) & 3);
            DebugSSectionWriter_EmitSection(&w);
            if (w.rel.b.owned && w.rel.b.ptr) w.rel.b.ptr[-8] = 0;
            if (w.data.b.owned && w.data.b.ptr) w.data.b.ptr[-8] = 0;
            return n;
        }
    }
    return DbgSec7Inl(sym->module);
}

// @ 0x10b21f40 DbgInitModuleDebugInfo
// DbgInitModuleDebugInfo: per-module setup: the string table, the file hash table and a scratch buffer, then the
// module's own debug$S section: CV signature, S_OBJNAME and S_COMPILE2 (V6 records for -Z7, else V7 subsections)
void __fastcall DbgInitModuleDebugInfo(void)
{
    MODULE* m = Module;
    SSR* sec;
    PMA0_pblkStart = 0;
    PMA0_pblkEnd = 0;
    {
        STRTAB* st = (STRTAB*)getmem(4, 0x1428);
        MOD_STRTAB(m) = st ? StringTable_ctor(st) : 0;
    }
    {
        ModFileHash* fh = (ModFileHash*)getmem(4, 0x282c);
        MOD_FILEHASH(m) = fh ? ModFileHash_ctor(fh) : 0;
    }
    MOD_DBGBUF(Module) = getmem(4, 0x1fc);
    memset(MOD_DBGBUF(Module), 0, 0x1fc);
    sec = DbgSec7Inl(m);
    if ((m->flags44c & 0x2000) == 0) {
        V6DebugSSectionWriter w;
        V7DebugSSectionWriter_ctor(&w, sec);        // same layout; V6 writer's own init is this
        V6DebugSSectionWriter_db_signature(&w);
        V6DebugSSectionWriter_db_objname(&w, m);
        V6DebugSSectionWriter_db_compile2(&w, m);
        DebugSSectionWriter_EmitSection(&w);
        if (w.rel.b.owned && w.rel.b.ptr) w.rel.b.ptr[-8] = 0;
        if (w.data.b.owned && w.data.b.ptr) w.data.b.ptr[-8] = 0;
    } else {
        V7DebugSSectionWriter w;
        DebugSSymbols syms;
        V7DebugSSectionWriter_ctor(&w, sec);
        DebugSSymbols_ctor(&syms);
        DebugSSymbols_db_objname(&syms, m);
        DebugSSymbols_db_compile2(&syms, m);
        if (m->flags44c & 0x2000)
            DbgEmitAllFileNames();
        V7DebugSSectionWriter_db_signature(&w);
        V7DebugSSectionWriter_AddSubsection(&w, &syms.s);
        ArrAppend4K(&w.data, DbgPad, (-(int)w.data.count) & 3);
        DebugSSectionWriter_EmitSection(&w);
        if (syms.s.rel.b.owned && syms.s.rel.b.ptr) syms.s.rel.b.ptr[-8] = 0;
        if (syms.s.sym.b.owned && syms.s.sym.b.ptr) syms.s.sym.b.ptr[-8] = 0;
        if (w.rel.b.owned && w.rel.b.ptr) w.rel.b.ptr[-8] = 0;
        if (w.data.b.owned && w.data.b.ptr) w.data.b.ptr[-8] = 0;
    }
}

// @ 0x10b22280 DbgEmitAllFileNames
// DbgEmitAllFileNames: registers every source file of the module (the ten-odd per-kind lists at MODULE+0x3c..0x237,
// nodes {next, ?, wide name, hash record {len, type, bytes}}) with the file hash table
void __fastcall DbgEmitAllFileNames(void)
{
    int k;
    for (k = 0x3c; k < 0x238; k += 4) {
        void** p;
        for (p = *(void***)((char*)Module + k); p != 0; p = (void**)*p) {
            int n = WideCharToMultiByte(65001, 0, (const wchar_t*)p[2], -1, 0, 0, 0, 0);
            char* buf = (char*)_alloca(n);
            u8* h = (u8*)p[3];
            WideCharToMultiByte(65001, 0, (const wchar_t*)p[2], -1, buf, n, 0, 0);
            ModFileHash_AddSourceFile(MOD_FILEHASH(Module), buf, h[0], h[1], h + 2);
        }
    }
}

// @ 0x10b22340 DbgGenerateDebugInfoForFunc
// DbgGenerateDebugInfoForFunc(FUNC* f): one function's symbol and line subsections into its debug section. regs: f ecx
void __fastcall DbgGenerateDebugInfoForFunc(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    PMA0_pblkStart = 0;
    PMA0_pblkEnd = 0;
    if (e->module->flags44c & 0x2000) {
        V7DebugSSectionWriter w;
        DebugSSymbols syms;
        DebugSLines lines;
        unsigned long off;
        V7DebugSSectionWriter_ctor(&w, DbgGetDebugSSectionForSymbol((SSR*)e));
        if (Globopt_flag == 0 || FWvmSafe != 0 || Wvm_flag != 0 || OptCodeDebug == 0) {
            DebugSSymbols_ctor(&syms);
            DebugSSymbols_db_entry(&syms, f, 1);
        } else {
            DebugSSymbols_ctor(&syms);
            DebugSOptimizedCodeSymbols_db_entry(&syms, f);
        }
        off = V7DebugSSectionWriter_AddSubsection(&w, &syms.s);
        if (syms.s.rel.b.owned && syms.s.rel.b.ptr) syms.s.rel.b.ptr[-8] = 0;
        if (syms.s.sym.b.owned && syms.s.sym.b.ptr) syms.s.sym.b.ptr[-8] = 0;
        if (off == 0) SSRF_FRAMEPOS(e) = 0;
        else if (SSRF_FRAMEPOS(e) != 0) SSRF_FRAMEPOS(e) += off;
        DebugSLines_ctor(&lines);
        DebugSLines_db_lines(&lines, f, 0);
        V7DebugSSectionWriter_AddSubsection(&w, &lines.s);
        ArrAppend4K(&w.data, DbgPad, (-(int)w.data.count) & 3);
        off = DebugSSectionWriter_EmitSection(&w);
        if (off == 0) SSRF_FRAMEPOS(e) = 0;
        else if (SSRF_FRAMEPOS(e) != 0) SSRF_FRAMEPOS(e) += off;
        DebugSLines_dtor(&lines);
        if (w.rel.b.owned && w.rel.b.ptr) w.rel.b.ptr[-8] = 0;
        if (w.data.b.owned && w.data.b.ptr) w.data.b.ptr[-8] = 0;
    }
}

// @ 0x10b225a0 DebugSLines_dtor
// DebugSLines::~DebugSLines: releases the pool blocks of the four growable buffers
void __fastcall DebugSLines_dtor(DebugSLines* self)
{
    if (self->cols.owned && self->cols.ptr) self->cols.ptr[-8] = 0;
    if (self->lines.b.owned && self->lines.b.ptr) self->lines.b.ptr[-8] = 0;
    if (self->s.rel.b.owned && self->s.rel.b.ptr) self->s.rel.b.ptr[-8] = 0;
    if (self->s.sym.b.owned && self->s.sym.b.ptr) self->s.sym.b.ptr[-8] = 0;
}

// @ 0x10b22600 DbgWriteFrameDataForFunc
// DbgWriteFrameDataForFunc(FUNC* f, SHRUNKREGSTRUCT* shrunk, int n, long x): the FPO frame-data subsection (0xf5)
// of a function into its debug section. regs: f ecx, shrunk edx
__forceinline void __fastcall DbgWriteFrameDataForFunc(FUNC* f, void* shrunk, int n, long x)
{
    V7DebugSSectionWriter w;
    DebugSFrameData fd;
    PMA0_pblkStart = 0;
    PMA0_pblkEnd = 0;
    V7DebugSSectionWriter_ctor(&w, DbgGetDebugSSectionForSymbol((SSR*)f->entry));
    fd.s.type = 0xf5;
    fd.s.sym.b.ptr = fd.s.sym.inl; fd.s.sym.b.owned = 0; fd.s.sym.b.len = 0; fd.s.sym.b.cap = 0x400; fd.s.sym.size = 0;
    fd.s.rel.b.ptr = (u8*)fd.s.rel.inl; fd.s.rel.b.owned = 0; fd.s.rel.b.len = 0; fd.s.rel.b.cap = 0x100; fd.s.rel.count = 0;
    DebugSFrameData_db_framedata(&fd, f, n, shrunk, x);
    V7DebugSSectionWriter_AddSubsection(&w, &fd.s);
    ArrAppend4K(&w.data, DbgPad, (-(int)w.data.count) & 3);
    DebugSSectionWriter_EmitSection(&w);
    if (fd.s.rel.b.owned && fd.s.rel.b.ptr) fd.s.rel.b.ptr[-8] = 0;
    if (fd.s.sym.b.owned && fd.s.sym.b.ptr) fd.s.sym.b.ptr[-8] = 0;
    if (w.rel.b.owned && w.rel.b.ptr) w.rel.b.ptr[-8] = 0;
    if (w.data.b.owned && w.data.b.ptr) w.data.b.ptr[-8] = 0;
}

/* ============================================================================================================
 * CPPCollectionClasses template instances (out of line)
 * ========================================================================================================== */

// @ 0x10b227c0 Sb1kAppendDWord
// SymbolBuffer<1024>::AppendDWord(ulong): four single bytes, each counted in size. regs: this esi
void __fastcall Sb1kAppendDWord(SB1K* sb, unsigned long v)
{
    Sb1kWord(sb, (unsigned short)v);
    Sb1kWord(sb, (unsigned short)(v >> 16));
}

// @ 0x10b22830 RelAppend16
// Array<Relocation,16,PooledMemoryAllocator<0>>::Append(const Relocation&). regs: this eax, element edi
__declspec(noinline) void __fastcall RelAppend16(RELARR16* a, const RELOC* r)
{
    if (a->b.len + sizeof(RELOC) <= a->b.cap) {
        *(RELOC*)(a->b.ptr + a->b.len) = *r;
        a->b.len += sizeof(RELOC);
        a->count++;
        return;
    }
    GbGrow0(&a->b, sizeof(RELOC));
    GbAppend0(&a->b, r, sizeof(RELOC), 0);
    a->count++;
}

// @ 0x10b228a0 Sb4kAppendDWord
// SymbolBuffer<4096>::AppendDWord(ulong): four bytes into the V7 writer's Array<uchar,4096>
void __fastcall Sb4kAppendDWord(ARR4K* a, unsigned long v)
{
    Arr4kWord(a, (unsigned short)v);
    Arr4kWord(a, (unsigned short)(v >> 16));
}

// @ 0x10b228f0 ArrAppend4K
// Array<unsigned char,4096,PooledMemoryAllocator<0>>::Append(const uchar*, uint). regs: this ecx, n eax, p edi
__declspec(noinline) void __fastcall ArrAppend4K(ARR4K* a, const void* p, unsigned n)
{
    if (a->b.len + n <= a->b.cap) {
        memcpy(a->b.ptr + a->b.len, p, n);
        a->b.len += n;
        a->count += n;
        return;
    }
    GbGrow0(&a->b, n);
    GbAppend0(&a->b, p, n, 0);
    a->count += n;
}

// @ 0x10b22950 RelAppend64
// Array<Relocation,64,PooledMemoryAllocator<0>>::Append(const Relocation&)
__declspec(noinline) void __fastcall RelAppend64(RELARR64* a, const RELOC* r)
{
    if (a->b.len + sizeof(RELOC) <= a->b.cap) {
        *(RELOC*)(a->b.ptr + a->b.len) = *r;
        a->b.len += sizeof(RELOC);
        a->count++;
        return;
    }
    GbGrow0(&a->b, sizeof(RELOC));
    GbAppend0(&a->b, r, sizeof(RELOC), 0);
    a->count++;
}

// @ 0x10b229c0 LineAppend256
// Array<CV_Line_t,256,PooledMemoryAllocator<0>>::Append(const CV_Line_t&)
void __fastcall LineAppend256(CVLINEARR* a, const CVLINE* l)
{
    if (a->b.len + sizeof(CVLINE) <= a->b.cap) {
        *(CVLINE*)(a->b.ptr + a->b.len) = *l;
        a->b.len += sizeof(CVLINE);
        a->count++;
        return;
    }
    GbGrow0(&a->b, sizeof(CVLINE));
    GbAppend0(&a->b, l, sizeof(CVLINE), 0);
    a->count++;
}

// @ 0x10b22a20 StringTable_ctor
// StringTable<PooledMemoryAllocator<4>>::StringTable: chars buffer (0x1000 inline) holding the empty string at
// offset 0, and the sorted index (0x100 inline entries) holding it
STRTAB* __fastcall StringTable_ctor(STRTAB* st)
{
    u8 nul = 0;
    u32 zero = 0;
    st->chars.len = 0;
    st->chars.cap = 0x1000;
    st->chars.owned = 0;
    st->charsSize = 0;
    st->chars.ptr = st->inl;
    st->idx.ptr = (u8*)st->idxInl;
    st->idx.owned = 0;
    st->idx.len = 0;
    st->idx.cap = 0x400;
    st->nstr = 0;
    if (st->chars.cap < st->chars.len + 1) {
        GbGrow4(&st->chars, 1);
        GbAppend4(&st->chars, &nul, 1, 0);
    } else {
        st->chars.ptr[st->chars.len] = 0;
        st->chars.len++;
    }
    st->charsSize++;
    if (st->idx.len + 4 <= st->idx.cap) {
        *(u32*)(st->idx.ptr + st->idx.len) = 0;
        st->idx.len += 4;
        st->nstr++;
        return st;
    }
    GbGrow4(&st->idx, 4);
    GbAppend4(&st->idx, &zero, 4, 0);
    st->nstr++;
    return st;
}

// @ 0x10b22b00 GbAppend0
// GrowableBuffer<PooledMemoryAllocator<0>>::Append(const void* p, uint n, void** where). regs: this eax, n ebx
__declspec(noinline) void __fastcall GbAppend0(GBUF* b, const void* p, unsigned n, void** where)
{
    unsigned char* old;
    unsigned oldLen;
    while (b->len + n > b->cap)
        GbGrow0(b, n);
    old = b->ptr;
    oldLen = b->len;
    memcpy(old + oldLen, p, n);
    b->len += n;
    if (where) *where = old + oldLen;
}

// @ 0x10b22b50 GbAppend4
// GrowableBuffer<PooledMemoryAllocator<4>>::Append(const void* p, uint n, void** where)
void __fastcall GbAppend4(GBUF* b, const void* p, unsigned n, void** where)
{
    unsigned char* old;
    unsigned oldLen;
    while (b->cap < b->len + n)
        GbGrow4(b, n);
    old = b->ptr;
    oldLen = b->len;
    memcpy(old + oldLen, p, n);
    b->len += n;
    if (where) *where = old + oldLen;
}

// @ 0x10b22ba0 HashedArray_AppendHashed
// HashedArray<Map<u64,u32>::Pair,256,...>::AppendHashed(const Pair&, uint*): adds the pair when not present
void __fastcall HashedArray_AppendHashed(HASHARR* h, const HPAIR* p, unsigned* idx)
{
    unsigned where[2];
    if (!HashedArray_Find(h, p, 0, where))
        HashedArray_Add(h, p, where);
}

// @ 0x10b22bd0 HashedArray_Find
// HashedArray::Find(const Pair& key, Pair* out, uint* idx) const: open addressing over rows of 0x18 bytes, hash =
// SigForPbCb of the 8-byte key. *idx = the row found, or the first free/deleted row seen. regs: this eax
unsigned char __fastcall HashedArray_Find(HASHARR* h, const HPAIR* key, HPAIR* out, unsigned* idx)
{
    unsigned start, i, n;
    if (idx) *idx = 0x80000000;
    // original: push 0; push 8; push key; call SigForPbCb; add esp,0xc (cdecl import)
    start = ((unsigned (__cdecl *)(const void*, unsigned, unsigned))SigForPbCb)(key, 8, 0) % h->nrows;
    n = h->nrows;
    for (i = start; i < n + start; i++) {
        unsigned j = i % n;
        HROW* row = (HROW*)h->b.ptr + j;
        if (row->state == 0x55555555) {
            if (row->keyLo == key->keyLo && row->keyHi == key->keyHi) {
                if (out) *out = *(HPAIR*)&row->keyLo;
                if (idx) *idx = j;
                return 1;
            }
        } else {
            if (idx && *idx == 0x80000000) *idx = j;
            if (row->state != 0x5a5a5a5a) return 0;
        }
        n = h->nrows;
    }
    return 0;
}

// @ 0x10b22cc0 StringTable_Add
// StringTable::Add(const char* s): appends s to the character buffer and inserts its offset into the sorted
// index (strcmp order); returns the offset. regs: this eax
#pragma inline_depth(0)
unsigned __fastcall StringTable_Add(STRTAB* st, const char* s)
{
    unsigned len = (unsigned)strlen(s) + 1;
    unsigned off = st->charsSize;
    unsigned pos = 0;
    u32* idx;
    if (st->chars.len + len > st->chars.cap) {
        GbGrow4(&st->chars, len);
        GbAppend4(&st->chars, s, len, 0);
    } else {
        memcpy(st->chars.ptr + st->chars.len, s, len);
        st->chars.len += len;
    }
    st->charsSize += len;
    idx = (u32*)st->idx.ptr;
    for (pos = 0; pos < st->nstr; pos++)
        if (strcmp((char*)st->chars.ptr + idx[pos], s) >= 0) break;
    if (st->idx.len + 4 > st->idx.cap) {
        GbGrow4(&st->idx, 4);
        GbAppend4(&st->idx, &off, 4, 0);
    } else {
        *(u32*)(st->idx.ptr + st->idx.len) = off;
        st->idx.len += 4;
    }
    st->nstr++;
    idx = (u32*)st->idx.ptr;
    memmove(idx + pos + 1, idx + pos, (st->nstr - 1 - pos) * 4);
    idx[pos] = off;
    return off;
}
#pragma inline_depth()

// @ 0x10b22e20 StringTable_Find
// StringTable::Find(const char* s, uint* idx) const: binary search of the sorted index
int __fastcall StringTable_Find(STRTAB* st, const char* s, unsigned* idx)
{
    int lo = 0, hi = (int)st->nstr - 1;
    while (lo <= hi) {
        unsigned mid = (unsigned)(hi + lo) / 2;
        int c = strcmp((char*)st->chars.ptr + ((u32*)st->idx.ptr)[mid], s);
        if (c < 0) lo = mid + 1;
        else if (c > 0) hi = mid - 1;
        else { *idx = mid; return 1; }
    }
    return 0;
}

// @ 0x10b22eb0 GbGrow0
// GrowableBuffer<PooledMemoryAllocator<0>>::Grow(uint need): cap += max(cap/2, need), copy to a new pool block
void __fastcall GbGrow0(GBUF* b, unsigned need)
{
    unsigned cap = b->cap;
    unsigned add = cap >> 1;
    void* p;
    if (add < need) add = need;
    p = PMA0_AllocBytes(cap + add);
    b->cap = cap + add;
    memcpy(p, b->ptr, b->len);
    if (b->owned && b->ptr) b->ptr[-8] = 0;
    b->ptr = (u8*)p;
    b->owned = 1;
}

// @ 0x10b22f00 GbGrow4
// GrowableBuffer<PooledMemoryAllocator<4>>::Grow(uint need)
void __fastcall GbGrow4(GBUF* b, unsigned need)
{
    unsigned cap = b->cap;
    unsigned add = cap >> 1;
    void* p;
    if (add < need) add = need;
    p = PMA4_AllocBytes(cap + add);
    b->cap = cap + add;
    memcpy(p, b->ptr, b->len);
    if (b->owned && b->ptr) b->ptr[-8] = 0;
    b->ptr = (u8*)p;
    b->owned = 1;
}

// @ 0x10b22f50 HashedArray_Add
// HashedArray::Add(const Pair&, uint* idx): grows the table at 2/3 load, then fills row *idx
void __fastcall HashedArray_Add(HASHARR* h, const HPAIR* p, unsigned* idx)
{
    HROW* row;
    if ((h->nrows * 2) / 3 <= h->used) {
        HashedArray_ExtendTable(h, h->nrows * 2);
        HashedArray_Find(h, p, 0, idx);
    }
    row = (HROW*)h->b.ptr + *idx;
    *(HPAIR*)&row->keyLo = *p;
    row->state = 0x55555555;
    h->used++;
}

// @ 0x10b22fd0 FixedSizeArray_ctor
// FixedSizeArray<HashedArray<...>::Row,256,PooledMemoryAllocator<4>>::FixedSizeArray(uint n, bool): n rows of 0x18
// bytes, inline up to 0x1800, else a pool block
HASHARR* __fastcall FixedSizeArray_ctor(HASHARR* h, unsigned n, int zero)
{
    unsigned bytes = n * 0x18;
    h->b.owned = 0;
    h->b.len = 0;
    h->b.cap = 0x1800;
    h->b.ptr = h->inl;
    h->nrows = 0;
    if (bytes > 0x1800) {
        void* p = PMA4_AllocBytes(bytes);
        h->b.cap = bytes;
        if (h->b.owned && h->b.ptr) h->b.ptr[-8] = 0;
        h->b.ptr = (u8*)p;
        h->b.owned = 1;
    }
    h->b.len = bytes;
    h->nrows = n;
    return h;
}

// @ 0x10b23040 HashedArray_ExtendTable
// HashedArray::ExtendTable(uint n): rehashes into n rows (a temporary copy of the old rows is kept on the stack)
#pragma inline_depth(0)
void __fastcall HashedArray_ExtendTable(HASHARR* h, unsigned n)
{
    HASHARR old;
    unsigned bytes, i;
    FixedSizeArray_ctor(&old, h->nrows, 0);
    memcpy(old.b.ptr, h->b.ptr, h->nrows * 0x18);
    bytes = n * 0x18;
    if (h->b.cap >= bytes)
        memset(h->b.ptr, 0, bytes);
    else {
        void* p = PMA4_AllocBytes(bytes);
        h->b.cap = bytes;
        memset(p, 0, bytes);
        if (h->b.owned && h->b.ptr) h->b.ptr[-8] = 0;
        h->b.ptr = (u8*)p;
        h->b.owned = 1;
    }
    h->nrows = n;
    h->b.len = bytes;
    h->used = 0;
    for (i = 0; i < old.nrows; i++) {
        HROW* row = (HROW*)old.b.ptr + i;
        if (row->state == 0x55555555) {
            unsigned idx;
            if (!HashedArray_Find(h, (HPAIR*)&row->keyLo, 0, &idx))
                HashedArray_Add(h, (HPAIR*)&row->keyLo, &idx);
        }
    }
    if (old.b.owned && old.b.ptr) old.b.ptr[-8] = 0;
}
#pragma inline_depth()

// @ 0x10b23180 PMA4_AllocBytes
// PooledMemoryAllocator<4>::AllocBytes(uint n): first free block of the same size among the last 256 allocated,
// else a new getmem(4) block {next, prev, inUse, size} + data, 8-byte rounded. regs: n eax
void* __fastcall PMA4_AllocBytes(unsigned n)
{
    unsigned sz = (n + 7) & ~7u;
    unsigned tries = 0;
    MemoryAllocationBlock* b = (MemoryAllocationBlock*)PMA4_pblkEnd;
    for (;;) {
        if (b == 0 || tries >= 0x100) {
            b = (MemoryAllocationBlock*)getmem(4, sz + 0x10);
            b->size = sz;
            b->next = 0;
            b->prev = (MemoryAllocationBlock*)PMA4_pblkEnd;
            b->inUse = 1;
            if (PMA4_pblkEnd) ((MemoryAllocationBlock*)PMA4_pblkEnd)->next = b;
            PMA4_pblkEnd = b;
            if (PMA4_pblkStart == 0) PMA4_pblkStart = b;
            return (char*)b + 0x10;
        }
        if (b->inUse == 0 && b->size == sz) break;
        b = b->prev;
        tries++;
    }
    b->inUse = 1;
    return (char*)b + 0x10;
}

// @ 0x10b23200 PMA0_AllocBytes
// PooledMemoryAllocator<0>::AllocBytes(uint n): as PMA4_AllocBytes, blocks from getmem(0) (per function)
void* __fastcall PMA0_AllocBytes(unsigned n)
{
    unsigned sz = (n + 7) & ~7u;
    unsigned tries = 0;
    MemoryAllocationBlock* b = (MemoryAllocationBlock*)PMA0_pblkEnd;
    for (;;) {
        if (b == 0 || tries >= 0x100) {
            b = (MemoryAllocationBlock*)getmem(0, sz + 0x10);
            b->size = sz;
            b->next = 0;
            b->prev = (MemoryAllocationBlock*)PMA0_pblkEnd;
            b->inUse = 1;
            if (PMA0_pblkEnd) ((MemoryAllocationBlock*)PMA0_pblkEnd)->next = b;
            PMA0_pblkEnd = b;
            if (PMA0_pblkStart == 0) PMA0_pblkStart = b;
            return (char*)b + 0x10;
        }
        if (b->inUse == 0 && b->size == sz) break;
        b = b->prev;
        tries++;
    }
    b->inUse = 1;
    return (char*)b + 0x10;
}
