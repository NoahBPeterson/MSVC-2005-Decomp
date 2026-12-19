// c2.dll coffemit.obj (F:\SP\vctools\compiler\utc\src\P2\coffemit.c): the COFF object file writer
// (sections, symbol table, string table, relocations, the buffered "ifile" streams, the LTCG tmp-file spill).
// Functions in original address order; status in coffemit.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly; every function is here, none is tuned for bytes.
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306 4311 4312 4018 4267)
#define ICE_FILE C2_SRCDIR L"coffemit.c"

// ---- c2.h "other modules" / il.h: types of the COFF writer (all offsets read in coffemit.obj) ----
#pragma pack(push, 1)

#pragma pack(pop)

#define FES_KEY(s)    (*(u32*)((char*)(s) + 0x28))     // relocation key (symbol index)
#define FES_KIND(s)   (*(u8*)((char*)(s) + 0x30))      // 4 = data/code
#define FES_FLAGS(s)  (*(u32*)((char*)(s) + 0x37))     // unaligned dword: 0x4000 own relocation list
#define FES_RELOCS(s) (*(struct RELOCNODE**)((char*)(s) + 0xa8))   // own relocation list head

// ---- local macros ----
#define COFFEMIT_FILE C2_SRCDIR L"coffemit.c"
#define CERR(line)  (*CoffErrorHandler)(0xe, COFFEMIT_FILE, (line))      // write error: code 0xe
#define HMEM(n)     ((*CoffMemoryHandler)(n))
#define BT_GET(t, k)    ((void*)*BtreeFindHelp((k), (t)))
#define BT_PUT(t, k, v) BtreeAdd((k), (int)(v), (t))
#define BT_FIRST(t)     BtreeForeach(1, (t))
#define BT_NEXT(t)      BtreeForeach(0, (t))
#define COFF_SYMSZ   (ECoff ? 0x14 : 0x12)
#define COFF_HDRSZ   (ECoff ? 0x38 : 0x14)
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())
// mspdb80's SigForPbCb is a __cdecl function (modules.h declares it __fastcall); the original
// pushes pb, cb and the seed and pops them itself.
#define SIGFORPBCB(pb, cb, seed) ((unsigned (__cdecl*)(const void*, unsigned, unsigned))SigForPbCb)((pb), (cb), (seed))

// the body of CoffUpdateChecksum, inlined at the call sites where c2 inlined it
static __forceinline void CoffChecksumBytes(char const* data, unsigned len)
{
    if (RecordChecksum == 1) {
        if (CurrentVirtSect != 0)
            CurrentVirtSect->checksum = SIGFORPBCB(data, len, CurrentVirtSect->checksum);
        return;
    }
    Nerrors++;
    fatal(1, ICE_FILE, 0x711);
}

/* ======== coffemit.obj ======== */

// 10b0a3e0 set up the writer from the caller's COFF_INIT; returns 0 if its version is not 1
int __fastcall CoffInit(COFF_INIT* ci)
{
    COFF_SYM* cs;
    COFF_SYM16* is;
    volatile unsigned feat;

    if (ci->version != 1)
        return 0;
    CoffTargetMachine = ci->machine;
    CoffFilename = ci->filename;
    CoffFileObj = ci->file;
    CoffMemoryThreshold = ci->memThreshold;
    CoffMemoryHandler = ci->memHandler;
    CoffErrorHandler = ci->errHandler;
    CoffTimeHandler = ci->timeHandler;
    CoffAttrib = ci->attrib;
    if (CilToObjPass == 0)
        CoffPreHeaderSize = 0;
    else
        CoffPreHeaderSize = (MainMod.flags454 & 0x80) ? 0x2c : 0x20;
    CoffStrTab = BtreeCreate(9, 9, 7);
    CoffStrTab->nextKey = 1;
    VirtSectTab = BtreeCreate(9, 8, 7);
    VirtSectTab->nextKey = 1;
    PhysSectTab = BtreeCreate(9, 8, 7);
    PhysSectTab->nextKey = 1;
    CoffSymTab = BtreeCreate(9, (Ltcg == 0) ? 10 : (Fcvtcil == 0 ? 14 : 10), 6);
    NMaxSections = 0;
    NOpenSections = 0;
    CurrentSectid = 0;
    CurrentVirtSect = 0;
    CoffEmitterMode = 1;
    IfileSymbols = 0;
    CurrentIfile = 0;
    IfileFreelist = 0;
    if (ci->featValue != 0) {                           // the @comp.id absolute symbol
        cs = (COFF_SYM*)HMEM(0x10);
        is = (COFF_SYM16*)HMEM(0x12);
        is->value = ci->featValue;
        is->sc = 3;
        cs->sec = 0xffffffff;
        is->naux = 0;
        is->type = 0;
        CoffWriteSymName("@comp.id", (char*)is, 0);
        cs->kind = 3;
        cs->payload = is;
        cs->sym = 0;
        BT_PUT(CoffSymTab, CoffSymTab->nextKey++, cs);
    }
    {                                                   // the @feat.00 flag word
        void* mod;
        feat = 1;
        for (mod = ModListHead; mod != 0; mod = *(void**)mod) {
            Modulename = ((void**)mod)[1];
            if ((*((u8*)mod + 0x454) & 0x40) == 0)
                goto nofeat;
        }
        feat = 3;
nofeat:
        for (mod = ModListHead; ; mod = *(void**)mod) {
            if (mod == 0) {
                feat |= 4;
                break;
            }
            Modulename = ((void**)mod)[1];
            if (*((u8*)mod + 0x444) & 8)
                break;
        }
        if (feat != 0) {
            cs = (COFF_SYM*)HMEM(0x10);
            is = (COFF_SYM16*)HMEM(0x12);
            is->value = feat;
            is->sc = 3;
            cs->sec = 0xffffffff;
            is->naux = 0;
            is->type = 0;
            memcpy(is, "@feat.00", 8);
            memset((char*)is + 8, 0, 8);
            cs->payload = is;
            cs->kind = 3;
            cs->sym = 0;
            BT_PUT(CoffSymTab, CoffSymTab->nextKey++, cs);
        }
    }
    return 1;
}

// 10b0a670 close and delete the LTCG tmp file
void __fastcall CoffEnd(void)
{
    if (Ltcg != 0) {
        FILE* f = CoffTmpFileStream;
        if (f != 0) {
            CoffTmpFileStream = 0;
            fclose(f);
            if (CoffTmpFile != 0) {
                wchar_t* p = CoffTmpFile;
                CoffTmpFile = 0;
                _wunlink(p);
            }
        }
    }
}

// 10b0a6c0 fix the number of sections (the file header size follows from it) and seek past the headers
void __fastcall CoffSetSectionTableSize(unsigned short unused)
{
    if (NMaxSections == 0) {
        NMaxSections = PhysSectTab->count;
        if (fseek(CoffFileObj, COFF_HDRSZ + CoffPreHeaderSize + NMaxSections * 0x28, 0) != 0)
            fatal(0x25, L"");
    }
}

// 10b0a720 more than 0xfeff sections is an error unless this is bigobj or a pure LTCG link
void __fastcall CoffCheckNumberOfSections(long n)
{
    if ((Ltcg == 0 || Fcvtcil != 0) && ECoff == 0 && n > 0xfeff)
        fatal(0x80);
}

// 10b0a760 write the file: section data, symbol table, file header, section headers, string table
void __fastcall CoffTerm(void)
{
    COFF_FILEHDR fh;
    COFF_BIGHDR bh;
    COFF_VIRTSECT* v;
    int isMeta;
    long metaOff = 0;
    unsigned metaSize = 0;
    int nsect;
    int symptr;
    size_t n;

    if (NMaxSections == 0)
        CoffSetSectionTableSize(0);
    if (fseek(CoffFileObj, COFF_HDRSZ + CoffPreHeaderSize + NMaxSections * 0x28, 0) != 0)
        fatal(0x25, L"");
    BtreeForeach(1, VirtSectTab);
    while ((v = (COFF_VIRTSECT*)BtreeForeach(0, VirtSectTab)) != 0) {
        if ((v->flags16 & 1) && !(v->flags16 & 4)) {
            isMeta = 0;
            if (v->chars & 0x200) {
                if (strcmp(v->name, ".cormeta") == 0) {
                    isMeta = 1;
                    metaOff = ftell(CoffFileObj);
                }
            }
            FlushSection(v);
            if (isMeta)
                metaSize = v->last->size;
        }
    }
    nsect = PhysSectTab->count;
    if (ECoff == 0) {
        fh.machine = (u16)CoffTargetMachine;
        fh.nsections = (u16)nsect;
    } else {
        bh.machine = (u16)CoffTargetMachine;
        bh.nsections = nsect;
    }
    if (Ltcg == 0 || Fcvtcil != 0) {
        if (ECoff == 0 && nsect > 0xfeff)
            fatal(0x80);
    }
    if (ECoff == 0) {
        fh.time = (*CoffTimeHandler)();
        fh.optsize = 0;
        fh.chars = 0;
        fh.nsyms = CoffSymTab->count;
        fh.symptr = ftell(CoffFileObj) - CoffPreHeaderSize;
    } else {
        bh.time = (*CoffTimeHandler)();
        bh.classid[0] = 0xd1baa1c7; bh.classid[1] = 0x4ba9baee; bh.classid[2] = 0xf6fa20af; bh.classid[3] = 0xb8dca46a;
        bh.flags = (((MainMod.flags454 >> 2) & 0x20) | (MainMod.flags454 & 0x40)) >> 5 | (FWvmSafe != 0 ? 4 : 0);
        bh.metaOff = metaOff;
        bh.sig1 = 0;
        bh.sig2 = 0xffff;
        bh.version = 2;
        bh.sizeOfData = 0;
        bh.metaSize = metaSize;
        bh.nsyms = CoffSymTab->count;
        bh.symptr = ftell(CoffFileObj) - CoffPreHeaderSize;
    }
    CoffCurrentStringOffset = 4;
    BtreeWalkHelp(CoffSymTab, CoffSymTab->root, CoffSymTab->height, (void (*)(void))SymbolWrite);
    if (fseek(CoffFileObj, CoffPreHeaderSize, 0) != 0)
        fatal(0x25, L"");
    n = fwrite(ECoff == 0 ? (void*)&fh : (void*)&bh, COFF_HDRSZ, 1, CoffFileObj);
    if (n != 1)
        CERR(0x2af);
    ftell(CoffFileObj);
    BtreeWalkHelp(PhysSectTab, PhysSectTab->root, PhysSectTab->height, (void (*)(void))SectionWrite);
    if (fseek(CoffFileObj, 0, 2) != 0)
        fatal(0x25, L"");
    n = fwrite(&CoffCurrentStringOffset, 4, 1, CoffFileObj);
    if (n != 1)
        CERR(0x2c0);
    BtreeWalkHelp(CoffStrTab, CoffStrTab->root, CoffStrTab->height, (void (*)(void))StringWrite);
    if (IfileComments != 0) {
        if (fseek(CoffFileObj, 0, 2) != 0)
            fatal(0x25, L"");
        IfileWrite(IfileComments);
    }
}

// 10b0ab20 new virtual section; the caller's name pointer and characteristics are stored as given
long __fastcall CoffCreateSection(char* name, unsigned long chars, int spare)
{
    COFF_VIRTSECT* v = (COFF_VIRTSECT*)HMEM(0x24);
    long id;
    v->flags16 |= 8;
    v->chars = chars;
    id = VirtSectTab->nextKey++;
    BT_PUT(VirtSectTab, id, v);
    v->id = id;
    v->checksum = 0;
    v->f20 = 0;
    v->name = name;
    return id;
}

// 10b0ab70 new COMDAT virtual section
long __fastcall CoffCreateComdatSection(char* name, unsigned long chars, unsigned char selection, long assoc, int spare)
{
    COFF_VIRTSECT* v = (COFF_VIRTSECT*)HMEM(0x24);
    long id;
    v->flags16 |= 8;
    v->name = name;
    v->chars = chars;
    v->selection = selection;
    v->assoc = assoc;
    v->checksum = 0;
    v->f20 = 0;
    id = VirtSectTab->nextKey++;
    BtreeAdd(id, (int)v, VirtSectTab);
    v->id = id;
    return id;
}

// 10b0abd0 open virtual section `id`: make a new contribution (physical section) if it has none open; 0 if it cannot be opened
int __fastcall CoffOpenSection(long id, unsigned long attr, FESYM* sym)
{
    COFF_VIRTSECT* v = (COFF_VIRTSECT*)BT_GET(VirtSectTab, id);
    COFF_PHYSSECT* last;
    COFF_PHYSSECT* p;
    unsigned key;

    if (v == 0 || (v->flags16 & 2))
        return 0;
    if ((v->flags16 & 1) && ((v->chars & 0x1000) || NMaxSections != 0))
        return 0;
    if (CoffEmitterMode == 3 && NOpenSections >= 1)
        return 0;
    last = v->last;
    if (last == 0 || (last->flags & 1)) {
        p = (COFF_PHYSSECT*)HMEM(0x3c);
        p->flags = 0;
        p->ifile = IfileCreate(!((v->flags16 >> 2) & 1), (attr & 0xc0000080) == 0xc0000080);
        p->relocs = 0;
        p->virt = v;
        if (last != 0) {
            p->next = last->next;
            last->next = p;
            v->last = p;
            v->offset += last->size;
        } else {
            p->next = p;
            v->last = p;
            v->offset = 0;
        }
        EmitSectionSym(p, sym);
        key = PhysSectTab->nextKey++;
        BT_PUT(PhysSectTab, key, p);
        p->index = key;
        CoffCheckNumberOfSections(key);
    }
    v->flags16 |= 3;
    NOpenSections++;
    return 1;
}

// 10b0acf0 mark every virtual section closed
void __fastcall CoffCloseAllSections(void)
{
    COFF_VIRTSECT* v;
    BtreeForeach(1, VirtSectTab);
    while ((v = (COFF_VIRTSECT*)BtreeForeach(0, VirtSectTab)) != 0) {
        if (v->flags16 & 2) {
            v->flags16 &= ~2;
            NOpenSections--;
        }
    }
}

// 10b0ad40 add a symbol; sec = virtual section id (0 undefined, -1 absolute); returns its symbol index
unsigned long __fastcall CoffEmitSymbol(char* name, long sec, unsigned char sc, unsigned long value, unsigned short type, FESYM* sym)
{
    COFF_SYM* cs = (COFF_SYM*)HMEM(0x10);
    COFF_SYM16* is = (COFF_SYM16*)HMEM(0x12);
    unsigned long idx;

    is->value = value;
    is->sc = sc;
    if (sec == 0)
        cs->sec = 0;
    else if (sec == -1)
        cs->sec = 0xffffffff;
    else
        cs->sec = ((COFF_VIRTSECT*)BT_GET(VirtSectTab, sec))->last->index;
    is->naux = 0;
    is->type = type;
    CoffWriteSymName(name, (char*)is, sym);
    cs->payload = is;
    cs->sym = sym;
    cs->kind = 3;
    idx = CoffSymTab->nextKey++;
    BT_PUT(CoffSymTab, idx, cs);
    if (sym != 0)
        PatchReloc(sym, idx, 0);
    return idx;
}

// 10b0adf0 CLR token definition symbol named by the token in hex (storage class 0x6b), with an aux record when inside a function
NOINL
unsigned long __fastcall CoffEmitTokenDef(FESYM* sym, long sec, unsigned long token, unsigned long value, unsigned short type, unsigned long spare)
{
    char name[112];
    unsigned long id;
    unsigned long v;
    int fsid = FuncSymid;
    COFF_SYM16* aux;

    sprintf_s(name, 100, "%08X", token);
    v = value;
    if (fsid != 0) {
        id = CoffEmitSymAndAux(name, sec, 0x6b, v, type, (void**)&aux, sym);
        *(u8*)aux = 1;
        *(int*)((u8*)aux + 2) = fsid;
    } else {
        id = CoffEmitSymbol(name, sec, 0x6b, v, type, sym);
    }
    if (sym != 0)
        PatchReloc(sym, id, 1);
    return id;
}
INL

// 10b0ae90 CLR token field definition: the aux record carries the parent id
NOINL
unsigned long __fastcall CoffEmitTokenFieldDef(FESYM* sym, long sec, unsigned long token, unsigned long value, unsigned short type, unsigned long parent)
{
    char name[108];
    unsigned long id;
    unsigned long v;
    COFF_SYM16* aux;

    sprintf_s(name, 100, "%08X", token);
    v = value;
    if (parent != 0) {
        id = CoffEmitSymAndAux(name, sec, 0x6b, v, type, (void**)&aux, sym);
        *(u8*)aux = 1;
        *(int*)((u8*)aux + 2) = parent;
    } else {
        id = CoffEmitSymbol(name, sec, 0x6b, v, type, sym);
    }
    if (sym != 0)
        PatchReloc(sym, id, 1);
    return id;
}
INL

// 10b0af30 CLR token reference: an undefined symbol (storage class 0x6b) named by the token
NOINL
unsigned long __fastcall CoffEmitTokenRef(FESYM* sym, unsigned long token, unsigned short type, unsigned char spare)
{
    unsigned long id;
    char name[112];

    sprintf_s(name + 4, 100, "%08X", token);
    id = CoffEmitSymbol(name + 4, 0, 0x6b, 0, type, sym);
    if (sym != 0)
        PatchReloc(sym, id, 1);
    return id;
}
INL

// 10b0afa0 symbol for a function definition, named by coff_namestring
NOINL
__declspec(noinline) unsigned long __fastcall CoffEmitDefFuncEntry(FESYM* sym, long sec, unsigned char sc, unsigned long value, unsigned short type)
{
    char* name = coff_namestring(sym);
    unsigned long id = CoffEmitSymbol(name, sec, sc, value, type, sym);
    if (Ltcg == 0)
        PatchReloc(sym, id, 0);
    return id;
}
INL

// 10b0afe0 room for one more relocation in phys' chunk list (chunks double in size from 10 entries)
COFF_RELOC* __fastcall CoffGetNextReloc(COFF_PHYSSECT* phys)
{
    COFF_RELOCCHUNK* last = phys->relocs;
    COFF_RELOCCHUNK* c = last;
    int cap;
    int n;

    if (last != 0) {
        if (last->count != last->cap)
            goto have;
        cap = last->cap * 2;
    } else {
        cap = 10;
    }
    c = (COFF_RELOCCHUNK*)HMEM(cap * 10 + 0xc);
    c->count = 0;
    c->cap = cap;
    if (last == 0) {
        c->next = c;
    } else {
        c->next = last->next;
        last->next = c;
    }
    phys->relocs = c;
    last = c;
have:
    n = last->count;
    {
        COFF_RELOC* r = &last->r[n];
        last->count++;
        return r;
    }
}

// 10b0b040 offset of the end of what has been written to section `sectid` (0 = the current one)
unsigned long __fastcall CoffGetOffset(long sectid)
{
    COFF_VIRTSECT* v = CurrentVirtSect;
    IFILE* f;

    if (sectid == 0) {
        if (v != (COFF_VIRTSECT*)BT_GET(VirtSectTab, CurrentSectid)) {
            Nerrors++;
            fatal(1, ICE_FILE, 0x6b4);
        }
    } else {
        v = (COFF_VIRTSECT*)BT_GET(VirtSectTab, sectid);
    }
    if (v == 0) {
        Nerrors++;
        fatal(1, ICE_FILE, 0x6bd);
    }
    if ((v->flags16 & 1) == 0)
        return 0;
    f = v->last->ifile;
    if (f->tmp != 0)
        return f->cur + f->flushed + v->offset + f->tmp->size;
    return f->cur + f->flushed + v->offset;
}

// 10b0b0e0 append a string to the object comment stream
NOINL
void __fastcall CoffObjComment(char* s)
{
    unsigned n;
    if (IfileComments == 0)
        IfileComments = IfileCreate(1, 0);
    CurrentIfile = IfileComments;
    n = (unsigned)strlen(s) + 1;
    __assume(n != 0);
    IfilePutNbytes(s, n);
}
INL

// 10b0b120 start recording the checksum of the bytes written
void __fastcall CoffStartChecksum(void)
{
    if (RecordChecksum == 0) {
        RecordChecksum = 1;
        return;
    }
    Nerrors++;
    fatal(1, ICE_FILE, 0x6ea);
}

// 10b0b150 stop recording
void __fastcall CoffStopChecksum(void)
{
    if (RecordChecksum == 1) {
        RecordChecksum = 0;
        return;
    }
    Nerrors++;
    fatal(1, ICE_FILE, 0x6ff);
}

// 10b0b180 fold bytes into the current virtual section's checksum (regs: pb edx, cb ecx)
void __fastcall CoffUpdateChecksum(unsigned cb, char const* pb)
{
    if (RecordChecksum == 1) {
        if (CurrentVirtSect != 0)
            CurrentVirtSect->checksum = SIGFORPBCB((void*)pb, cb, CurrentVirtSect->checksum);
        return;
    }
    Nerrors++;
    fatal(1, ICE_FILE, 0x711);
}

// 10b0b1d0 write one byte
__declspec(noinline) void __fastcall CoffWriteChar(char c)
{
    if (RecordChecksum != 0) {
        if (RecordChecksum == 1) {
            if (CurrentVirtSect != 0)
                CurrentVirtSect->checksum = SIGFORPBCB(&c, 1, CurrentVirtSect->checksum);
        } else {
            Nerrors++;
            fatal(1, ICE_FILE, 0x711);
        }
    }
    IfilePutNbytes(&c, 1);
}

// 10b0b230 write a 16-bit value
void __cdecl CoffWriteShort(unsigned short v)
{
    if (RecordChecksum != 0) {
        if (RecordChecksum == 1) {
            if (CurrentVirtSect != 0)
                CurrentVirtSect->checksum = SIGFORPBCB((char*)&v, 2, CurrentVirtSect->checksum);
        } else {
            Nerrors++;
            fatal(1, ICE_FILE, 0x711);
        }
    }
    IfilePutNbytes((char*)&v, 2);
}

// 10b0b290 write a 32-bit value
void __cdecl CoffWriteLong(unsigned long v)
{
    if (RecordChecksum != 0) {
        if (RecordChecksum == 1) {
            if (CurrentVirtSect != 0)
                CurrentVirtSect->checksum = SIGFORPBCB((char*)&v, 4, CurrentVirtSect->checksum);
        } else {
            Nerrors++;
            fatal(1, ICE_FILE, 0x711);
        }
    }
    IfilePutNbytes((char*)&v, 4);
}

// 10b0b2f0 overwrite len bytes at `back` bytes before the end of the current stream (regs: data ebx, len edi)
NOINL
void __fastcall CoffPatchMbyte(char* data, unsigned len, unsigned back)
{
    IFILE* f = CurrentIfile;
    unsigned tmpsz = f->tmp != 0 ? f->tmp->size : 0;
    unsigned pos = f->cur + f->flushed - back + tmpsz;
    if (RecordChecksum != 0)
        CoffUpdateChecksum(len, (char const*)data);
    IfilePatchNbytes(data, len, pos);
}
INL

// 10b0b330 write len bytes
NOINL
__declspec(noinline) void __fastcall CoffWriteMbyte(char const* data, unsigned len)
{
    if (RecordChecksum != 0)
        CoffUpdateChecksum(len, (char const*)data);
    IfilePutNbytes(data, len);
}
INL

// 10b0b360 symbol plus one aux record; *aux = the new aux record
unsigned long __fastcall CoffEmitSymAndAux(char* name, long sec, unsigned char sc, unsigned long value, unsigned short type, void** aux, FESYM* sym)
{
    unsigned long id = CoffEmitSymbol(name, sec, sc, value, type, sym);
    COFF_SYM* base = (COFF_SYM*)BT_GET(CoffSymTab, id);
    COFF_SYM* cs;
    unsigned key;

    ((COFF_SYM16*)base->payload)->naux++;
    cs = (COFF_SYM*)HMEM(0x10);
    cs->kind = 5;
    cs->payload = HMEM(0x12);
    *aux = cs->payload;
    key = CoffSymTab->nextKey++;
    BT_PUT(CoffSymTab, key, cs);
    return id;
}

// 10b0b3e0 remember a relocation against sym's symbol index (regs: sym edi)
void __fastcall HashRelocInsert(FESYM* sym, COFF_RELOC* reloc)
{
    unsigned key = FES_KEY(sym);
    RELOCNODE* n = (RELOCNODE*)HMEM(0xc);
    n->key = key;
    n->reloc = reloc;
    if (FES_KIND(sym) == 4 && (FES_FLAGS(sym) & 0x4000)) {
        n->next = FES_RELOCS(sym);
        FES_RELOCS(sym) = n;
        return;
    }
    n->next = RelocHashTable[key & 0x3ff];
    RelocHashTable[key & 0x3ff] = n;
}

// 10b0b440 the symbol now has index `newIndex`: patch every remembered relocation whose type matches and forget it (regs: sym eax)
void __fastcall PatchReloc(FESYM* sym, unsigned long newIndex, int isType0xc)
{
    unsigned key = FES_KEY(sym);
    RELOCNODE** link;
    RELOCNODE* n;

    if (FES_KIND(sym) == 4 && (FES_FLAGS(sym) & 0x44000))
        link = &FES_RELOCS(sym);
    else
        link = &RelocHashTable[key & 0x3ff];
    n = *link;
    while (n != 0) {
        if (n->key == key && ((n->reloc->type == 0xc) == (unsigned)isType0xc)) {
            n->reloc->symidx = newIndex;
            *link = n->next;
        } else {
            link = &n->next;
        }
        n = *link;
    }
}

// 10b0b4b0 forget every remembered relocation of the symbol (regs: sym eax)
__declspec(noinline) void __fastcall RemoveReloc(FESYM* sym)
{
    unsigned key = FES_KEY(sym);
    RELOCNODE** link;
    RELOCNODE* n;

    if (FES_KIND(sym) == 4 && (FES_FLAGS(sym) & 0x4000))
        link = &FES_RELOCS(sym);
    else
        link = &RelocHashTable[key & 0x3ff];
    n = *link;
    while (n != 0) {
        if (n->key == key)
            *link = n->next;
        else
            link = &n->next;
        n = *link;
    }
}

// 10b0b500 write one virtual section's last contribution: raw data, then its relocations (regs: v eax)
void __fastcall FlushSection(COFF_VIRTSECT* v)
{
    COFF_PHYSSECT* p = v->last;
    IFILE* f = p->ifile;
    unsigned tmpsz = f->tmp != 0 ? f->tmp->size : 0;
    unsigned size = f->flushed + f->cur + tmpsz;

    if (f->flags & 4)
        p->rawptr = 0;
    else
        p->rawptr = ftell(CoffFileObj) - CoffPreHeaderSize;
    p->f18 = 0;
    p->f1c = 0;
    p->size = size;
    IfileWrite(p->ifile);
    if (p->nrelocs != 0) {
        p->relocptr = ftell(CoffFileObj) - CoffPreHeaderSize;
        WriteReloc(p, (unsigned long)p->f18, 0);
        p->flags |= 1;
        return;
    }
    p->flags |= 1;
    p->relocptr = 0;
}

// 10b0b5a0 create the section symbol of a contribution (regs: phys ebx)
void __fastcall EmitSectionSym(COFF_PHYSSECT* phys, FESYM* sym)
{
    COFF_SYM* cs = (COFF_SYM*)HMEM(0x10);
    char* name;
    int len;
    unsigned idx;
    COFF_STI* sti;
    unsigned key;

    cs->kind = 2;
    cs->payload = phys;
    cs->sym = sym;
    key = CoffSymTab->nextKey++;
    BtreeAdd(key, (int)cs, CoffSymTab);
    phys->symidx = key;
    name = phys->virt->name;
    len = (int)strlen(name);
    if (len > 8) {
        sti = CoffAllocSTI(&idx);
        sti->len = (u16)(len + 1);
        sti->str = name;
        phys->stiIdx = idx;
    }
    cs = (COFF_SYM*)HMEM(0x10);
    cs->kind = 6;
    key = CoffSymTab->nextKey++;
    BtreeAdd(key, (int)cs, CoffSymTab);
    if (EnC_build != 0 || EnC_rebuild != 0) {
        cs = (COFF_SYM*)HMEM(0x10);
        cs->kind = 6;
        key = CoffSymTab->nextKey++;
        BtreeAdd(key, (int)cs, CoffSymTab);
    }
}

// 10b0b680 checksum of a contribution's relocations (symbol name, address, type), for EnC (regs: seed eax)
static __forceinline void* CoffBtreeFindInline(unsigned key, BTREE* b)
{
    unsigned shift = b->shift;
    unsigned* node = b->root;
    unsigned h = b->height;
    while (h > 1) {
        h--;
        node = (unsigned*)node[((key - node[0]) >> shift) + 1];
        shift -= (h > 1) ? b->innerBits : b->leafBits;
    }
    return *(void**)(node + (key - node[0]) + 1);
}

unsigned long __fastcall CalculateTargetChecksum(COFF_PHYSSECT* phys, unsigned long seed)
{
    static unsigned (__cdecl *pfnSig)(const void*, unsigned, unsigned) =
        (unsigned (__cdecl*)(const void*, unsigned, unsigned))SigForPbCb;
    unsigned (__cdecl *pSig)(const void*, unsigned, unsigned) = pfnSig;
    COFF_RELOCCHUNK* first = phys->relocs;
    COFF_RELOCCHUNK* c = first;
    COFF_RELOC* r;
    int n;

    if (first != 0) {
        do {
            c = c->next;
            n = c->count;
            r = &c->r[0] + n;
            do {
                COFF_SYM* cs;
                COFF_SYM16* is;
                n--;
                r--;
                cs = (COFF_SYM*)CoffBtreeFindInline(r->symidx, CoffSymTab);
                is = (COFF_SYM16*)cs->payload;
                if (is->name0 == 0) {
                    COFF_STI* sti = (COFF_STI*)CoffBtreeFindInline(is->name1, CoffStrTab);
                    seed = pSig(sti->str, sti->len - 1, seed);
                } else {
                    seed = pSig(is, 8, seed);
                }
                seed = pSig(&r->addr, 4, seed);
                seed = pSig(&r->type, 2, seed);
            } while (n != 0);
        } while (c != first);
    }
    return seed;
}

// 10b0b7c0 write one symbol-table slot (callback of BtreeWalkHelp over CoffSymTab)
void __fastcall SymbolWrite(void* slot)
{
    COFF_SYM* cs = (COFF_SYM*)slot;
    COFF_SYM16 r16;
    COFF_SYM20 r20;
    char auxbuf[0x14];
    size_t n;

#define REC_PTR (ECoff ? (void*)&r20 : (void*)&r16)
    switch (cs->kind) {
    case 1: {                                           // .file: the name follows in aux records
        char** fr = (char**)cs->payload;                // { name, line }
        unsigned len;
        unsigned naux;
        unsigned padn;
        memcpy(REC_PTR, ".file", 8);
        if (ECoff == 0) {
            r16.value = ((u32*)fr)[1];
            r16.sec = 0xfffe; r16.type = 0; r16.sc = 0x67;
        } else {
            r20.value = ((u32*)fr)[1];
            r20.sec = 0xfffffffe; r20.type = 0; r20.sc = 0x67;
        }
        len = (unsigned)strlen(*fr);
        if (ECoff == 0) {
            r16.naux = (u8)(len / 0x12) + 1;
            naux = r16.naux;
        } else {
            r20.naux = (u8)(len / 0x14) + 1;
            naux = r20.naux;
        }
        n = fwrite(REC_PTR, COFF_SYMSZ, 1, CoffFileObj);
        if (n != 1)
            CERR(0x97d);
        n = fwrite(*fr, len + 1, 1, CoffFileObj);
        if (n != 1)
            CERR(0x981);
        for (padn = COFF_SYMSZ * naux - len; --padn != 0; )
            fputc(0, CoffFileObj);
        break;
    }
    case 2: {                                           // section symbol + its aux record
        COFF_PHYSSECT* phys = (COFF_PHYSSECT*)cs->payload;
        COFF_VIRTSECT* v = phys->virt;
        unsigned secnum;
        if (phys->stiIdx == 0) {
            CoffWriteSymName(v->name, (char*)REC_PTR, 0);
        } else if (ECoff == 0) {
            r16.name0 = 0; r16.name1 = phys->stiIdx;
            CoffEmitSymbolString((void*)&r16);
        } else {
            r20.name0 = 0; r20.name1 = phys->stiIdx;
            CoffEmitSymbolString((void*)&r20);
        }
        secnum = phys->index;
        if (ECoff == 0) r16.value = 0; else r20.value = 0;
        CoffCheckNumberOfSections(secnum);
        if (ECoff == 0) { r16.sec = (u16)secnum; r16.type = 0; r16.sc = 3; }
        else { r20.sec = secnum; r20.type = 0; r20.sc = 3; }
        {
            u8 na = (EnC_build == 0 && EnC_rebuild == 0) ? 1 : 2;
            if (ECoff == 0) r16.naux = na; else r20.naux = na;
        }
        n = fwrite(REC_PTR, COFF_SYMSZ, 1, CoffFileObj);
        if (n != 1)
            CERR(0x9a8);
        CoffGetSectionAuxSym((void*)auxbuf, cs);
        n = fwrite(auxbuf, COFF_SYMSZ, 1, CoffFileObj);
        if (n != 1)
            CERR(0x9ab);
        if (EnC_build != 0 || EnC_rebuild != 0) {
            unsigned chk = v->f20;
            int pad;
            n = fwrite(&chk, 4, 1, CoffFileObj);
            if (n != 1)
                CERR(0x9b3);
            for (pad = COFF_SYMSZ - 4; pad != 0; pad--)
                fputc(0, CoffFileObj);
        }
        break;
    }
    case 3: {                                           // ordinary symbol
        COFF_SYM16* is = (COFF_SYM16*)cs->payload;
        u32 name0 = is->name0;
        if (ECoff == 0) {
            r16.name0 = name0; r16.name1 = is->name1; r16.value = is->value;
            r16.type = is->type; r16.sc = is->sc; r16.naux = is->naux; r16.sec = (u16)cs->sec;
        } else {
            r20.name0 = name0; r20.name1 = is->name1; r20.value = is->value;
            r20.type = is->type; r20.sc = is->sc; r20.naux = is->naux; r20.sec = cs->sec;
        }
        if (name0 == 0)
            CoffEmitSymbolString((COFF_SYM16*)REC_PTR);
        n = fwrite(REC_PTR, COFF_SYMSZ, 1, CoffFileObj);
        if (n != 1)
            CERR(0x9cf);
        break;
    }
    case 5: {                                           // aux record
        COFF_SYM16* is = (COFF_SYM16*)cs->payload;
        char tmp[0x14];
        *(u16*)((char*)is + 0xc) = (u16)cs->sec;
        memcpy(tmp, is, 0x12);
        if (ECoff != 0)
            *(u16*)(tmp + 0x12) = (u16)(cs->sec >> 16);
        n = fwrite(tmp, COFF_SYMSZ, 1, CoffFileObj);
        if (n != 1)
            CERR(0x9e1);
        break;
    }
    case 6:
        break;
    default:
        Nerrors++;
        fatal(1, ICE_FILE, 0x9e9);
    }
#undef REC_PTR
}

// 10b0bd00 fill the section aux symbol for sym; returns the associated section (0 if not COMDAT) (regs: sym eax, out ecx)
long __fastcall CoffGetSectionAuxSym(COFF_AUX* out, COFF_SYM* sym)
{
    COFF_PHYSSECT* phys;
    COFF_VIRTSECT* v;
    long r;
    unsigned nrel;

    memset(out, 0, 0x12);
    phys = (COFF_PHYSSECT*)sym->payload;
    v = phys->virt;
    r = 0;
    out->length = phys->size;
    nrel = phys->nrelocs;
    if (nrel >= 0xffff)
        nrel = 0xffff;
    out->nreloc = (u16)nrel;
    out->nline = 0;
    out->checksum = v->checksum;
    if (v->chars & 0x1000) {
        out->selection = v->selection;
        r = v->assoc;
        out->number = (u16)r;
        if (ECoff != 0 || out->selection == 8)
            out->numberHi = (u16)(r >> 16);
    }
    return r;
}

// 10b0bd70 write one section header (callback of BtreeWalkHelp over PhysSectTab)
void __fastcall SectionWrite(void* slot)
{
    COFF_PHYSSECT* p = (COFF_PHYSSECT*)slot;
    COFF_VIRTSECT* v = p->virt;
    COFF_SECHDR h;
    unsigned nrel;
    size_t n;

    CoffWriteSectionName(h.name, v->name);
    h.vaddr = p->f18;
    h.vsize = p->f1c;
    h.rawsize = p->size;
    h.rawptr = p->rawptr;
    h.relocptr = p->relocptr;
    nrel = p->nrelocs;
    h.lineptr = 0;
    h.nreloc = (u16)nrel;
    if (nrel >= 0xffff)
        h.nreloc = 0xffff;
    h.nline = 0;
    h.chars = v->chars;
    if (nrel >= 0xffff)
        h.chars |= 0x1000000;                           // IMAGE_SCN_LNK_NRELOC_OVFL
    n = fwrite(&h, 0x28, 1, CoffFileObj);
    if (n != 1)
        CERR(0xa42);
}

// 10b0be40 put a symbol name into the 8 name bytes at dest, or into the string table (regs: name ebx, dest edi)
__declspec(noinline) void __fastcall CoffWriteSymName(char* name, char* dest, FESYM* sym)
{
    int len = (int)strlen(name);
    unsigned idx[2];
    COFF_STI* sti;

    if (len < 9) {
        memcpy(dest, name, len);
        memset(dest + len, 0, 8 - len);
        return;
    }
    sti = CoffAllocSTI(&idx[1]);
    sti->len = (u16)(len + 1);
    sti->str = name;
    ((u32*)dest)[0] = 0;
    ((u32*)dest)[1] = idx[1];
}

// 10b0beb0 section name field: the name itself, or "/nnnnnnn" (decimal) / "//xxxxxx" (base 64) offset into the string table
void __fastcall CoffWriteSectionName(char* dest, char* name)
{
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int len;
    char tmp[16];
    static unsigned idx;

    ((u32*)dest)[0] = 0;
    ((u32*)dest)[1] = 0;
    len = (int)strlen(name);
    if (len >= 9) {
        COFF_STI* sti;
        unsigned off, noff;
        dest[0] = '/';
        sti = CoffAllocSTI(&idx);
        sti->str = name;
        sti->len = (u16)(len + 1);
        sti = (COFF_STI*)BT_GET(CoffStrTab, idx);
        sti->flags |= 1;
        off = CoffCurrentStringOffset;
        noff = off + sti->len;
        if (off >= 10000000) {
            CoffCurrentStringOffset = noff;
            dest[1] = '/';
            dest[7] = b64[off & 0x3f];
            dest[6] = b64[(off >> 6) & 0x3f];
            dest[5] = b64[(off >> 12) & 0x3f];
            dest[4] = b64[(off >> 18) & 0x3f];
            dest[3] = b64[(off >> 24) & 0x3f];
            dest[2] = b64[off >> 30];
            return;
        }
        memset(tmp, 0, 8);
        CoffCurrentStringOffset = noff;
        our_ltoa(tmp, noff, off, 8);
        len = 7;
        name = tmp;
        dest = dest + 1;
    }
    memcpy(dest, name, len);
}

// 10b0bff0 new stream; a = flag bit 0 (not bss data), b = flag bit 2 (no data at all)
IFILE* __fastcall IfileCreate(int a, int b)
{
    IFILE* f = (IFILE*)HMEM(0x40);
    f->flags = (u8)(((b & 1) * 4) | (f->flags & 0xf8) | (a & 1));
    f->flushed = 0;
    f->cur = 0;
    f->tail = 0;
    f->tmp = 0;
    if (CoffIfileListHead == 0)
        CoffIfileListTail = f;
    f->next = CoffIfileListHead;
    CoffIfileListHead = f;
    return f;
}

// 10b0c050 a 500-byte buffer: from the free list, else new
COFF_BUF* __fastcall IfileAllocBuf(void)
{
    if (IfileFreelist != 0) {
        COFF_BUF* b = IfileFreelist;
        IfileFreelist = b->next;
        return b;
    }
    return (COFF_BUF*)HMEM(0x1f8);
}

// 10b0c070 write n copies of byte c to the current stream
void __fastcall CoffWriteConstByte(unsigned long n, char c)
{
    IFILE* f = CurrentIfile;
    unsigned m;

    if ((f->flags & 4) == 0) {
        if (f->flushed < 0x28) {
            m = 0x28 - f->cur;
            if (n < m)
                m = n;
            n -= m;
            memset(f->inl + f->cur, c, m);
            if (RecordChecksum != 0)
                CoffUpdateChecksum(m, (char const*)(f->inl + f->cur));
            f->cur += m;
            if (f->cur == 0x28) {
                COFF_BUF* b;
                f->flushed = 0x28;
                f->cur = 0;
                b = IfileAllocBuf();
                CoffTotalBufferSize += 500;
                f->tail = b;
                b->next = b;
            }
        }
        m = 500 - f->cur;
        if (m < n) {
            do {
                COFF_BUF* b;
                n -= m;
                if (m != 0) {
                    memset(f->tail->data + f->cur, c, m);
                    if (RecordChecksum != 0)
                        CoffUpdateChecksum(m, (char const*)(f->tail->data + f->cur));
                    f->cur += m;
                }
                if (f->cur != 500) {
                    Nerrors++;
                    fatal(1, ICE_FILE, 0xb66);
                }
                b = IfileAllocBuf();
                b->next = f->tail->next;
                f->tail->next = b;
                f->flushed += f->cur;
                CoffTotalBufferSize += 500;
                f->tail = b;
                f->cur = 0;
                m = 500 - f->cur;
            } while (m < n);
        }
        if (n == 0)
            goto done;
        memset(f->tail->data + f->cur, c, n);
        if (RecordChecksum != 0)
            CoffUpdateChecksum(n, (char const*)(f->tail->data + f->cur));
    }
    f->cur += n;
done:
    if (Ltcg != 0 && CoffTotalBufferSize > 150000000)
        CoffSpillIfilesToTmpFiles();
}

// 10b0c270 append n bytes to the current stream
__declspec(noinline) void __fastcall IfilePutNbytes(char const* p, unsigned n)
{
    IFILE* f = CurrentIfile;
    unsigned m;

    if (n == 0)
        return;
    if ((f->flags & 4) == 0) {
        if (f->flushed < 0x28) {
            m = 0x28 - f->cur;
            if (n < m)
                m = n;
            n -= m;
            CoffSmallMemcpy((char*)(f->inl + f->cur), p, m);
            f->cur += m;
            p += m;
            if (f->cur == 0x28) {
                COFF_BUF* b;
                f->flushed = 0x28;
                f->cur = 0;
                b = IfileAllocBuf();
                CoffTotalBufferSize += 500;
                f->tail = b;
                b->next = b;
            }
        }
        m = 500 - f->cur;
        if (m < n) {
            do {
                COFF_BUF* b;
                n -= m;
                if (m != 0) {
                    char* d = (char*)(f->tail->data + f->cur);
                    if (m <= 8) {
                        unsigned k = m;
                        const char* s = p;
                        do { *d++ = *s++; } while (--k != 0);
                    } else {
                        memcpy(d, p, m);
                    }
                    f->cur += m;
                    p += m;
                }
                if (f->cur != 500) {
                    Nerrors++;
                    fatal(1, ICE_FILE, 0xbee);
                }
                if (IfileFreelist != 0) {
                    b = IfileFreelist;
                    IfileFreelist = b->next;
                } else {
                    b = (COFF_BUF*)HMEM(0x1f8);
                }
                CoffTotalBufferSize += 500;
                b->next = f->tail->next;
                f->tail->next = b;
                f->flushed += f->cur;
                f->tail = b;
                f->cur = 0;
                m = 500 - f->cur;
            } while (m < n);
        }
        if (n == 0)
            goto done;
        CoffSmallMemcpy((char*)(f->tail->data + f->cur), p, n);
    }
    f->cur += n;
done:
    if (Ltcg != 0 && CoffTotalBufferSize > 150000000)
        CoffSpillIfilesToTmpFiles();
}

// 10b0c3f0 name of a new temporary file (getmem'd); 0 if there is no temp path
unsigned short* __fastcall CoffGetTmpFileName(void)
{
    static unsigned long (__stdcall *pGetTempPath)(unsigned long, wchar_t*) = GetTempPathW;
    static unsigned int (__stdcall *pGetTempName)(const wchar_t*, const wchar_t*, unsigned, wchar_t*) = GetTempFileNameW;
    wchar_t* dir = (wchar_t*)_alloca(0x1f0);
    wchar_t* out;
    if (pGetTempPath(0xf7, dir) == 0)
        return 0;
    out = (wchar_t*)getmem(9, 0x208);
    return pGetTempName(dir, L"c2", 0, out) ? (unsigned short*)out : 0;
}

// 10b0c470 move a stream's bytes to the tmp file (regs: f esi)
void __fastcall CoffSpillIfileToTmpFile(IFILE* f)
{
    COFF_BUF* tail;
    size_t n;

    f->flags |= 2;
    if ((f->flags & 4) == 0) {
        COFF_TMPREC* t = (COFF_TMPREC*)getmem(9, 8);
        f->tmp = t;
        t->offset = CoffTmpFileSize;
        t->size = 0;
        n = 0x28;
        if (f->flushed < 0x28)
            n = f->cur;
        if (fwrite(f->inl, n, 1, CoffTmpFileStream) != 1)
            CERR(0xc46);
        f->tmp->size += n;
        tail = f->tail;
        if (tail != 0) {
            COFF_BUF* b = tail->next;
            while (b != tail) {
                if (fwrite(b->data, 500, 1, CoffTmpFileStream) != 1)
                    CERR(0xc51);
                b = b->next;
                f->tmp->size += 500;
                CoffTotalBufferSize -= 500;
            }
            if (f->cur != 0) {
                if (fwrite(b->data, f->cur, 1, CoffTmpFileStream) != 1)
                    CERR(0xc58);
                f->tmp->size += f->cur;
                CoffTotalBufferSize -= 500;
            }
        }
        CoffTmpFileSize += f->cur + f->flushed;
        if (tail != 0) {                                // give the chain back to the free list
            COFF_BUF* head = f->tail->next;
            f->tail->next = IfileFreelist;
            IfileFreelist = head;
        }
        f->cur = 0;
        f->flushed = 0;
        f->tail = 0;
    }
}

// 10b0c5c0 spill streams (in creation order) until the buffered total is under 75 MB
void __fastcall CoffSpillIfilesToTmpFiles(void)
{
    IFILE* f = CoffIfileListHead;
    if (CoffTmpFile != 0)
        fclose(CoffTmpFileStream);
    else
        CoffTmpFile = (wchar_t*)CoffGetTmpFileName();
    if (CoffTmpFile != 0) {
        CoffTmpFileStream = 0;
        if (_wfopen_s(&CoffTmpFileStream, CoffTmpFile, L"ab") == 0) {
            while ((f->flags & 2) == 0 && CoffTotalBufferSize > 75000000) {
                if (f->cur + f->flushed != 0)
                    CoffSpillIfileToTmpFile(f);
                if (f->next != 0) {
                    CoffIfileListTail->next = f;
                    CoffIfileListTail = f;
                    CoffIfileListHead = f->next;
                    f->next = 0;
                }
                f = CoffIfileListHead;
            }
            fclose(CoffTmpFileStream);
            CoffTmpFileStream = 0;
            _wfopen_s(&CoffTmpFileStream, CoffTmpFile, L"rb");
        }
    }
}

// 10b0c6a0 byte copy for short blocks (<= 8), memcpy otherwise (regs: n eax)
__declspec(noinline) void __fastcall CoffSmallMemcpy(char* dst, char const* src, unsigned n)
{
    if (n <= 8) {
        while (n != 0) {
            n--;
            *dst++ = *src++;
        }
    } else {
        memcpy(dst, src, n);
    }
}

// 10b0c6d0 overwrite len bytes of the current stream; `back` is the distance from the end including the tmp part
void __fastcall IfilePatchNbytes(char* data, unsigned len, unsigned back)
{
    IFILE* f = CurrentIfile;
    COFF_BUF* b;
    COFF_BUF* tail;
    COFF_TMPREC* t;
    unsigned p, m, acc;

    if ((f->flags & 4) == 0) {
        t = f->tmp;
        p = (f->cur - back) + f->flushed + (t != 0 ? t->size : 0);
        tail = f->tail;
        if (t != 0 && p < t->size) {                    // the patch starts inside the spilled part
            fclose(CoffTmpFileStream);
            CoffTmpFileStream = 0;
            if (_wfopen_s(&CoffTmpFileStream, CoffTmpFile, L"r+b") == 0) {
                m = f->tmp->size - p;
                if (m > len)
                    m = len;
                fseek(CoffTmpFileStream, f->tmp->offset + p, 0);
                if (fwrite(data, m, 1, CoffTmpFileStream) != 1)
                    CERR(0xcd4);
                fclose(CoffTmpFileStream);
                p = 0;
                CoffTmpFileStream = 0;
                _wfopen_s(&CoffTmpFileStream, CoffTmpFile, L"rb");
                len -= m;
                data += m;
            } else {
                CERR(0xcdc);
            }
        }
        if (len != 0) {
            if (p < 0x28) {
                m = 0x28 - p;
                if (m > len)
                    m = len;
                CoffSmallMemcpy((char*)(f->inl + p), data, m);
                data += m;
                len -= m;
                p += m;
            }
            acc = f->flushed;
            b = tail;
            if (p < acc) {
                unsigned u;
                b = tail->next;
                acc = 0x28;
                if (p >= 0x21c) {
                    u = 0x21c;
                    do {
                        b = b->next;
                        u += 500;
                        acc += 500;
                    } while (u <= p);
                }
            }
            for (; len != 0; len -= m) {
                m = (acc - p) + 500;
                if (m >= len)
                    m = len;
                memcpy((char*)b + p + (4 - acc), data, m);
                data += m;
                p += m;
                acc += 500;
                b = b->next;
            }
        }
        return;
    }
    f->cur += len;
}

// 10b0c8c0 copy a whole stream (tmp part, inline bytes, buffers) to dst
void __fastcall IfileCopy(IFILE* f, char* dst, unsigned size)
{
    COFF_BUF* tail;
    COFF_BUF* b;
    unsigned n;
    const char* s;
    volatile unsigned bufsz = 500;

    if (f->tmp != 0) {
        size_t sz = f->tmp->size;
        if (CoffTmpFileStream == 0)
            (*CoffErrorHandler)(0xe, COFFEMIT_FILE, 0xd3b);
        fseek(CoffTmpFileStream, f->tmp->offset, 0);
        fread(dst, sz, 1, CoffTmpFileStream);
        dst += sz;
    }
    n = 0x28;
    if (f->flushed < 0x28)
        n = f->cur;
    s = (const char*)f->inl;
    if (n <= 8) {
        unsigned k = n;
        while (k != 0) {
            k--;
            *dst++ = *s++;
        }
    } else {
        memcpy(dst, s, n);
        dst += n;
    }
    tail = f->tail;
    if (tail != 0) {
        for (b = tail->next; b != tail; b = b->next) {
            memcpy(dst, b->data, bufsz);
            dst += 500;
        }
        if (f->cur != 0)
            CoffSmallMemcpy(dst, (const char*)b->data, f->cur);
    }
}

// 10b0c9b0 write one string-table string if it is used (callback of BtreeWalkHelp over CoffStrTab)
void __fastcall StringWrite(COFF_STI* sti)
{
    if (sti->flags & 1) {
        if (fwrite(sti->str, sti->len, 1, CoffFileObj) != 1)
            CERR(0xd63);
    }
}

// 10b0c9f0 write a stream to the object file and recycle its buffers (regs: f eax)
void __fastcall IfileWrite(IFILE* f)
{
    COFF_BUF* tail;
    COFF_BUF* b;
    size_t n;

    if (f != 0 && (f->flags & 4) == 0) {
        if (f->tmp != 0) {                              // read the spilled part back
            void* buf;
            n = f->tmp->size;
            buf = malloc(n);
            if (CoffTmpFileStream == 0)
                CERR(0xd80);
            fseek(CoffTmpFileStream, f->tmp->offset, 0);
            fread(buf, n, 1, CoffTmpFileStream);
            if (fwrite(buf, n, 1, CoffFileObj) != 1)
                CERR(0xd89);
            free(buf);
            f->tmp = 0;
        }
        n = f->cur;
        if (f->flushed + n != 0) {
            if (f->flushed >= 0x28)
                n = 0x28;
            if (fwrite(f->inl, n, 1, CoffFileObj) != 1)
                CERR(0xd92);
            tail = f->tail;
            if (tail != 0) {
                for (b = tail->next; b != tail; b = b->next) {
                    if (fwrite(b->data, 500, 1, CoffFileObj) != 1)
                        CERR(0xd99);
                }
                if (f->cur != 0 && fwrite(b->data, f->cur, 1, CoffFileObj) != 1)
                    CERR(0xd9e);
                {
                    COFF_BUF* head = f->tail->next;
                    COFF_BUF* q = IfileFreelist;
                    IfileFreelist = head;
                    f->tail->next = q;
                }
            }
        }
    }
}

// 10b0cb80 write (dst == 0) or copy (dst != 0) a contribution's relocations, each moved by delta; returns bytes copied
unsigned long __fastcall WriteReloc(COFF_PHYSSECT* phys, unsigned long delta, char* dst)
{
    COFF_RELOCCHUNK* first = phys->relocs;
    COFF_RELOCCHUNK* c;
    unsigned copied = 0;
    size_t n;

    if (first == 0)
        return 0;
    if (EnC_build != 0 || EnC_rebuild != 0)
        phys->virt->f20 = CalculateTargetChecksum(phys, phys->virt->f20);
    c = first;
    if (phys->nrelocs >= 0xffff) {                      // overflow count record
        COFF_RELOC ov;
        ov.addr = phys->nrelocs + 1;
        ov.symidx = 0;
        ov.type = 0;
        if (dst != 0) {
            memcpy(dst, &ov, 10);
            dst += 10;
            copied = 10;
        } else {
            n = fwrite(&ov, 10, 1, CoffFileObj);
            if (n != 1)
                CERR(0xdf9);
        }
    }
    do {
        int k;
        COFF_RELOC* r;
        c = c->next;
        k = c->count;
        r = &c->r[0] + k;
        do {
            r--;
            r->addr += delta;
            k--;
        } while (k != 0);
        if (dst != 0) {
            memcpy(dst, &c->r[0], c->count * 10);
            dst += c->count * 10;
            copied += c->count * 10;
        } else {
            n = fwrite(&c->r[0], 10, c->count, CoffFileObj);
            if (n != c->count)
                CERR(0xe0c);
        }
    } while (c != first);
    return copied;
}

// 10b0ccc0 new string-table item (items come 512 to a getmem block); *idx = its key
COFF_STI* __fastcall CoffAllocSTI(unsigned long* idx)
{
    unsigned key = CoffStrTab->nextKey;
    COFF_STI* r;
    *idx = key;
    if ((key & 0x1ff) == 1)
        CoffAllocSTI_pSTI = (COFF_STI*)getmem(4, 0x1000);
    key = CoffStrTab->nextKey++;
    BtreeAdd(key, (int)CoffAllocSTI_pSTI, CoffStrTab);
    r = CoffAllocSTI_pSTI++;
    return r;
}

// 10b0cd20 point a symbol's long name at its string-table offset: rec->name1 = string index in, offset out (regs: rec esi)
void __fastcall CoffEmitSymbolString(COFF_SYM16* rec)
{
    COFF_STI* sti = (COFF_STI*)BT_GET(CoffStrTab, rec->name1);
    unsigned off;
    sti->flags |= 1;
    off = CoffCurrentStringOffset;
    CoffCurrentStringOffset += sti->len;
    rec->name1 = off;
}

// 10b0cd50 next real symbol (kind <= 4) at or after *pos; *outIdx = its index
void* __fastcall CoffGetSym(unsigned int* pos, unsigned int* outIdx)
{
    COFF_SYM* cs;
    unsigned j = *pos;
    unsigned shift;
    unsigned* node;
    unsigned h;
    unsigned* slot;

    while (j < CoffSymTab->count) {
        shift = CoffSymTab->shift;
        node = CoffSymTab->root;
        h = CoffSymTab->height;
        while (h > 1) {
            h--;
            node = (unsigned*)node[((j - node[0]) >> shift) + 1];
            shift -= (h < 2) ? CoffSymTab->leafBits : CoffSymTab->innerBits;
        }
        slot = node + (j - node[0]) + 1;
        cs = *(COFF_SYM**)slot;
        *pos = ++j;
        if ((int)cs->kind <= 4) {
            *outIdx = j - 1;
            return cs;
        }
    }
    return 0;
}

// 10b0cdd0 name of a symbol slot: *out = pointer, returns the length (-9: 8 characters without a NUL) (regs: out esi)
int __fastcall CoffGetSymName(void* slot, char** out)
{
    COFF_SYM* cs = (COFF_SYM*)slot;
    COFF_SYM16* is;
    int n;

    switch (cs->kind) {
    case 1: {
        char* name = ".file";
        *out = name;
        return (int)strlen(name);
    }
    case 2: {
        char* name = ((COFF_PHYSSECT*)cs->payload)->virt->name;
        *out = name;
        return (int)strlen(name);
    }
    }
    is = (COFF_SYM16*)cs->payload;
    if (is->name0 == 0) {
        COFF_STI* sti = (COFF_STI*)BT_GET(CoffStrTab, is->name1);
        *out = sti->str;
        return sti->len;
    }
    n = 0;
    *out = (char*)is;
    if (*(char*)is != 0) {
        do {
            if (n >= 8)
                break;
            n++;
        } while (((char*)is)[n] != 0);
        if (n == 8)
            return -9;
    }
    return n + 1;
}

// 10b0ce60 copy a symbol's name (with its NUL) to dst; returns the length copied
int __fastcall CoffCopySymName(void* slot, char* dst, int unused)
{
    COFF_SYM* cs = (COFF_SYM*)slot;
    COFF_SYM16* is = (COFF_SYM16*)cs->payload;
    int n;
    const char* s;

    if (is->name0 == 0) {
        COFF_STI* sti = (COFF_STI*)BT_GET(CoffStrTab, is->name1);
        n = sti->len;
        memcpy(dst, sti->str, n);
        return n;
    }
    n = 1;
    s = (const char*)is;
    do {
        char c;
        *dst++ = c = *s++;
        if (c == 0)
            break;
    } while (n++ < 8);
    *dst = 0;
    return n;
}

// 10b0cec0 iterate the aux slots after a symbol: *pos = next slot index (regs: pos ebx); a section symbol's aux is built on the fly
void* __fastcall CoffGetNextAuxSym(unsigned long* pos)
{
    unsigned i;
    COFF_SYM* cs;

    if (pos == 0) {
        CoffGetNextAuxSym_lastIndex = 0xffffffff;
        return 0;
    }
    i = *pos;
    cs = (COFF_SYM*)BT_GET(CoffSymTab, i);
    if (cs->kind - 2 != 0) {
        *pos = i + 1;
        return cs;
    }
    if (CoffGetNextAuxSym_lastIndex == i)
        return 0;
    CoffGetNextAuxSym_lastIndex = i;
    CoffGetNextAuxSym_sym_wrap.sec = CoffGetSectionAuxSym(&CoffAuxBuf, cs);
    CoffAuxBuf.nline = 0xffff;
    CoffGetNextAuxSym_sym_wrap.kind = 5;
    CoffGetNextAuxSym_sym_wrap.payload = &CoffAuxBuf;
    return &CoffGetNextAuxSym_sym_wrap;
}
