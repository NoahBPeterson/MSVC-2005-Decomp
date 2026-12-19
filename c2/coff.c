// c2.dll coff.obj (F:\SP\vctools\compiler\utc\src\P2\coff.c): the COFF object back end's front half. Turns symbols,
// initializers, fixups and linker directives into calls on coffemit.obj (CoffEmit*, CoffWrite*, Ifile*). It keeps the
// per-object state (.drectve, .debug$F, .sxdata sections, the section table, the symbol/segment association lists).
// First draft (see coff.md): functions in original address order, each with its VA. Prototypes follow c2sigs coff;
// c2 gave most of them custom register conventions (noted where read). Several functions are only reached through
// function pointers (obj_* / pob_* tables, filled in at 0x10c00000.c:8775) so Ghidra has no body for them: those
// were written from the disassembly.
#include "c2.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313)
#define ICE_FILE C2_SRCDIR L"coff.c"

// ---- il.h: raw field access for SSR (tagSYMBOL) fields il.h does not name yet ----
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))

// SSR +0x24: the COFF symbol-table index of the symbol once coff_symbol emitted it (0 = not yet / none)  [il.h SSR.f24]
#define S_SYMID(s)      AT32(s, 0x24)
// SSR cls 1 / 5 (data): +0x47 high byte = metadata token table (0x04 = field def, 0x2b = memberref);
// +0x4b = emitted token symbol index; +0x57 = token also used as the symbol id [I]  [il.h SSR]
#define S_TOKHI(s)      (AT32(s, 0x47) >> 24)
#define S_TOKSYM(s)     AT32(s, 0x4b)
#define S_TOKFLAG(s)    AT8(s, 0x57)
// SSR cls 4 (function): +0x4c = metadata record (TOKREC), +0x50 flags50 (SSRF_*, 0x20 = must be generated),
// +0x88 call-graph node, +0xa0 token, +0xa4 key of the entry/alias symbol  [il.h SSR_FUNC]
#define F_TOKREC(s)     ((TOKREC*)ATP(s, 0x4c))
#define F_FLAGS50(s)    AT32(s, 0x50)
#define F_CGNODE(s)     ATP(s, 0x88)
#define F_TOKEN(s)      AT32(s, 0xa0)
#define F_ALIASKEY(s)   AT32(s, 0xa4)
// SSR cls 9 (segment): +0x18 size so far, +0x43 alignment, +0x4b/+0x4c section flags, +0x4d segment class
// (1 = data, 5 = ..., 0x1d = initializer), +0x4e bit 0 = has an associative comdat, +0x4f COFF section id (0 = not
// created), +0x53 section attributes (0xf00000 = IMAGE_SCN_ALIGN mask)  [il.h SSR_SEG]
#define G_SIZE(s)       AT32(s, 0x18)
#define G_ALIGN(s)      AT32(s, 0x43)
#define G_CLASS(s)      ((signed char)AT8(s, 0x4d))
#define G_FLAGS4E(s)    AT8(s, 0x4e)
#define G_SECTID(s)     AT32(s, 0x4f)
#define G_ATTR(s)       AT32(s, 0x53)
#define G_SELECT(s)     AT8(s, 0x4c)        // comdat selection (7 = comdat segment)

enum {
    IK_ARRAY = 1,                   // repeat the element `count` times
    IK_ADDR = 2,                    // address of symbol `len` (+ addend size)
    IK_ALIGN = 4,                   // pad to alignment `len`
    IK_SPACE = 8,                   // zero fill `len` bytes
    IK_ONE = 0x10,                  // one element
    IK_RELOC = 0x14,                // 4-byte section-relative reloc of symbol key `len` (also 0x16)
    IK_RELOC2 = 0x16
};

#define IMAGE_REL_I386_DIR32    6
#define IMAGE_REL_I386_DIR32NB  7
#define IMAGE_REL_I386_SEG12    9
#define IMAGE_REL_I386_SECTION  0xa
#define IMAGE_REL_I386_SECREL   0xb
#define IMAGE_REL_I386_TOKEN    0xc
#define IMAGE_REL_I386_REL32    0x14

// ---- this module (declared once here until a header is made) ----

// One COFF relocation record at section offset `off` against COFF symbol index `symid` (the 5-line sequence c2
// repeats in every coff_fix* function: CoffGetOffset, CoffGetNextReloc, fill, HashRelocInsert when the target has no
// symbol yet, bump the section's reloc count). `target` is the SYMBOL HashRelocInsert files the record under.
__forceinline static void CoffAddReloc(unsigned off, unsigned symid, unsigned short type, SYMBOL* target)
{
    COFF_PHYSSECT* ps = CurrentVirtSect->phys;
    IMAGE_RELOC* r = CoffGetNextReloc(ps);
    r->VirtualAddress = off - CurrentVirtSect->base;
    r->SymbolTableIndex = symid;
    r->Type = type;
    if (symid == 0)
        HashRelocInsert(target, r);
    ps->nreloc++;
}

/* ---- the code ---- */

// 10b07b10 coff_start: open the object file, build the CoffInit block, create .drectve/.debug$F/.sxdata
void __fastcall coff_start(void)
{
    COFF_INIT* ci;
    int stamp;
    SYMBOL* seg;

    if (!P2IsCOM) {
        Obj = 0;
        if (_wfopen_s(&Obj, Obj_name, L"wb") != 0) {
            unsigned short* text = GetMsgW(0xd2);
            io_fatal(0x53, Obj_name, text);
        }
    }
    ObjDirty = 1;
    if (ModListHead->flags444 & 4) {
        stamp = 0x82;
    } else if (ModListHead->glByte == 0) {
        if (Fcvtcil) {
            stamp = 0x80;
        } else {
            if (!Ltcg)
                stamp = 0x6d;
            else if (PogoMasterFlag == 1)
                stamp = 0x73;
            else
                stamp = (PogoMasterFlag == 2) * 4 + 0x71;
        }
    } else if (ModListHead->glByte == 1) {
        if (Fcvtcil) {
            stamp = 0x81;
        } else {
            if (!Ltcg)
                stamp = 0x6e;
            else if (PogoMasterFlag == 1)
                stamp = 0x74;
            else
                stamp = (PogoMasterFlag == 2) * 4 + 0x72;
        }
    } else {
        stamp = 0;
    }
    ci = (COFF_INIT*)getmem(9, sizeof(COFF_INIT));
    ci->obj = Obj;
    ci->version = 1;
    ci->machine = (CilToObjPass ? 0xac7 : 0) + 0x14c;
    ci->f04 = -1;
    if (Modulename == 0) {
        ci->modname = L"";
    } else {
        int n = (int)(wcslen((const wchar_t*)Modulename) + 1) * 2;
        ci->modname = (wchar_t*)getmem(9, n);
        memcpy(ci->modname, Modulename, n);
    }
    ci->fatal = coff_fatal;
    ci->memallo = coff_memallo;
    ci->gettime = coff_gettime;
    ci->stamp = stamp ? (stamp << 16 | 0xc627) : 0;
    Module = ModListHead;
    while (Module) {
        Modulename = Module->name;
        if (Module->flags44c & 0x2000) {
            ci->ltcgmeta = 1;
            break;
        }
        Module = Module->next;
    }
    if (!CoffInit(ci))
        ICE(0x100);
    if (Key == 0)
        fatal(0x37);
    seg = newseg(".drectve", "DRECTVE", Key, 10);
    Key++;
    Drectve = seg;
    G_ALIGN(seg) = 1;
    G_SELECT(seg) = 0;
    AT8(seg, 0x4b) = 1;
    if (Key == 0)
        fatal(0x37);
    seg = newseg(".debug$F", "DEBFPO", Key, 9);
    Key++;
    Std_Fpo_table = seg;
    G_ALIGN(seg) = 1;
    G_SELECT(seg) = 0;
    AT8(seg, 0x4b) = 1;
    if (Key == 0)
        fatal(0x37);
    seg = newseg(".sxdata", "SXDATA", Key, 0x21);
    Key++;
    SXData = seg;
    G_ALIGN(seg) = 4;
    G_SELECT(seg) = 0;
    AT8(seg, 0x4b) = 1;
    obj_setcurrent(Drectve);
    obj_mbyte("   ", 3);     // three bytes reserved at the start of .drectve for the UTF-8 BOM (0x10cf798c); coff_directive patches them
    G_SIZE(Drectve) += 3;
    {
        COMMENT* c;
        for (c = Comment_list; c; c = c->next)
            pob_comment(c);
    }
}

// 10b07e20 coff_closesection regs: seg esi
void __fastcall coff_closesection(SYMBOL* seg)
{
    if ((G_ATTR(seg) & 0xf00000) == 0) {
        unsigned al = coff_scn_align(G_ALIGN(seg));
        COFF_VIRTSECT* v = (COFF_VIRTSECT*)*BtreeFindHelp(G_SECTID(seg), VirtSectTab);
        v->chars |= al;
    }
    if (G_SIZE(seg) != 0)
        coff_setsection(seg);
}

// 10b07e60 coff_end: flush .sxdata, pad and close every segment, close the file
void __fastcall coff_end(void)
{
    int i;
    SECTNODE* n;

    if (SehHandler) {
        coff_setsection(SXData);
        CoffWriteLong(S_SYMID(SehHandler));
        G_SIZE(SXData) += 4;
    }
    for (i = 0; i < 16; i++) {
        for (n = Section_table[i]; n; n = n->next) {
            SYMBOL* seg = n->seg;
            if ((G_ATTR(seg) & 0xf00000) == 0) {
                BTREE* b = VirtSectTab;
                unsigned key = G_SECTID(seg);
                unsigned* node = b->root;
                int shift = b->shift;
                unsigned h = b->height;
                COFF_VIRTSECT* v;
                unsigned al = coff_scn_align(G_ALIGN(seg));
                while (h > 1) {
                    unsigned idx;
                    h--;
                    idx = ((key - node[0]) >> shift) + 1;
                    node = (unsigned*)node[idx];
                    shift -= h < 2 ? b->leafBits : b->innerBits;
                }
                v = (COFF_VIRTSECT*)node[(key - node[0]) + 1];
                v->chars |= al;
            }
            if (G_SIZE(seg) != 0) {
                if (G_SECTID(seg) == 0)
                    coff_sectid(seg);
                coff_setsection(seg);
            }
        }
    }
    CoffCloseAllSections();
    if (!P2IsCOM) {
        CoffTerm();
        if (Ltcg) {
            if (CoffTmpFileStream) {
                FILE* f = CoffTmpFileStream;
                CoffTmpFileStream = 0;
                fclose(f);
                if (CoffTmpFile) {
                    wchar_t* nm = CoffTmpFile;
                    CoffTmpFile = 0;
                    _wunlink(nm);
                }
            }
        }
        if (CilToObjPass) {
            unsigned flags = (((MainMod.flags454 >> 2) & 0x20) | (MainMod.flags454 & 0x40)) >> 5;
            unsigned t;
            if (FWvmSafe)
                flags |= 4;
            if (Self_build) {
                t = 0;
            } else {
                __time64_t tt;
                _time64(&tt);
                t = (unsigned)tt;
            }
            LtcgWriteCilObjHeader(Obj, t, flags);
        }
        fclose(Obj);
    }
    ObjDirty = 0;
}

// 10b080b0 coff_initfunc: emit the function's symbol (and its .debug$F entry / metadata tokens)
void __fastcall coff_initfunc(SYMBOL* s, int stdFpo)
{
    unsigned sclass;
    unsigned value;
    unsigned secnum;
    unsigned type;
    SYMBOL* fpo;
    unsigned id;
    unsigned tokenval;

    coff_symbol(s);
    coff_sectid(s->seg);
    if (Module->flags44c & 0x2000)
        AT32(Module, 0x2d0) = (unsigned)DbgCreateDebugSSectionForSymbol(s);
    fpo = Fpo_table;
    if (stdFpo && (s->flags & 0x20)) {
        SYMBOL* std = Std_Fpo_table;
        unsigned k = Key;
        if (Key == 0)
            fatal(0x37);
        Key++;
        fpo = newcomdat(s->seg, 5, std->name, std->attr2, k, G_CLASS(std));
        G_ALIGN(fpo) = G_ALIGN(std);
        G_ATTR(fpo) = G_ATTR(std);
        if (G_CLASS(std) == 1)
            fpo->name = ".data";
        G_FLAGS4E(s->seg) |= 1;
    }
    Fpo_table = fpo;
    sclass = ((s->attr >> 5) & 0xf) == 3 ? 3 : 2;
    value = s->offset;
    tokenval = AT32(s->seg, 0x4f);
    if (FWvmSIAuthor && (s->flags & 0x200000)) {
        CoffEmitTokenRef(0, F_TOKREC(s)->token, 0, 0);
        s->flags &= ~0x200000u;
    }
    if (Wvm_flag && (s->flags & 0x200000)) {
        void** disp = *(void***)((char*)Module + 0x2f4);
        void** emit = *(void***)((char*)Module + 0x2f8);
        unsigned attrs;
        unsigned how;
        unsigned short extra = 0;
        ((void (__stdcall*)(void*, unsigned, void*, void*))(*(void***)disp)[0x9c / 4])(disp, F_TOKEN(s), &attrs, &how);
        how &= ~0x10u;
        if (Wvm_flag == 0)
            extra = (FWvmManagedNative == 0) * 4 + 1;
        how |= extra;
        ((void (__stdcall*)(void*, unsigned, unsigned))(*(void***)emit)[0xc0 / 4])(emit, F_TOKEN(s), how);
        FuncSymid = CoffEmitDefFuncEntry(s, tokenval, sclass, value, coff_type(s));
        id = CoffEmitTokenDef(s, tokenval, F_TOKEN(s), value, coff_type(s), 0);
        AT32(Function, 0xa8) = id;
        if (F_TOKREC(s)->token != F_TOKEN(s)) {
            id = CoffEmitTokenRef(s, F_TOKREC(s)->token, coff_type(s), 0);
        }
        F_TOKREC(s)->symid = id;
        {
            SYMBOL* alias = symlook(F_ALIASKEY(s), s->module);
            if (alias != 0)
                to_be_emitted_aux((SSR*)alias, 1);
        }
    } else {
        if (s->cls == 3 && (unsigned char)(s->subcls + 0xac) < 3) {
            type = 0x20;
        } else if (s->cls == 4) {
            if ((s->attr & 0x400) == 0)
                type = 0x20;
            else if (!(Module->flags454 & 0x80) || Wvm_flag == 0)
                type = 0;
            else
                type = 0x20;
        } else {
            type = 0;
        }
        secnum = tokenval;
        id = CoffEmitSymbol(coff_namestring(s), value, sclass, secnum, type, s);
        if (!Ltcg)
            PatchReloc(s, id, 0);
        FuncSymid = id;
    }
    if (S_SYMID(s) == 0) {
        s->fl32 |= 1;
        S_SYMID(s) = FuncSymid;
    }
}

// 10b08360 coff_setsection: make `seg` the current output section, padding it to its size so far
void __fastcall coff_setsection(SYMBOL* seg)
{
    COFF_VIRTSECT* v;
    unsigned id;
    unsigned off;

    if (G_SECTID(seg) == 0)
        coff_sectid(seg);
    id = G_SECTID(seg);
    v = (COFF_VIRTSECT*)*BtreeFindHelp(id, VirtSectTab);
    if (v && (v->flags & 2)) {
        CurrentVirtSect = v;
        CurrentSectid = id;
        CurrentIfile = (void*)v->phys->ifile;
    }
    off = CoffGetOffset(id);
    if (off < G_SIZE(seg))
        CoffWriteConstByte(G_SIZE(seg) - off, 0);
}

// 10b083c0 coff_entry: record the entry-point name in .drectve's signature (-entry): only when the SEH/EH flags are on
void __fastcall coff_entry(SYMBOL* s)
{
    char* name;
    unsigned n;

    if (!CoffEntryFlagA && !EnC_rebuild)
        return;
    name = s->name;
    n = (unsigned)strlen(name);
    if (CurrentVirtSect != 0)
        CurrentVirtSect->sig20 = (unsigned)(((unsigned (__cdecl*)(const void*, unsigned, unsigned))SigForPbCb)(name, n, CurrentVirtSect->sig20));
    else
        ICE(0x72b);
}

// 10b08430 coff_entryend: write the handler thunk's symbol index into .sxdata at the end of a function
void __fastcall coff_entryend(SYMBOL* s)
{
    SYMBOL* thunk;

    if ((s->flags & 0x400) || Wvm_flag)
        return;
    if (!(AT32(Function, 0xac) & 0x540000)) {
        if (((SYMBOL*)ATP(Function, 0))->flags & 0x1000)
            SehHandler = SehMDGetEhHandler();   // seh.obj 0x10c61360
        return;
    }
    thunk = get_handler_thunk_label();
    coff_setsection(SXData);
    CoffWriteLong(S_SYMID(thunk));
    G_SIZE(SXData) += 4;
}

// 10b084a0 coff_symbol: emit the COFF symbol (and token) for a front-end symbol, once
void __fastcall coff_symbol(SYMBOL* s)
{
    unsigned char sclass;
    unsigned value;
    unsigned secnum;
    unsigned id;
    unsigned short type;
    struct { void* p; unsigned pad; } aux_s;

    if (s->fl32 & 1)
        return;
    s->fl32 |= 1;

    if (s->cls == 4) {                  // function
        SYMBOL* alias;
        unsigned t;

        type = coff_type(s);
        if (s->attr & 0x200)
            coff_directive("/EXPORT:", namestring2(s, 0), 0, 0);
        if (s->attr & 0x8000) {         // alias / weak external: emit the target first
            alias = symlook(F_ALIASKEY(s), s->module);
            alias->fl32 |= 4;
            if ((alias->attr & 0x4000) && !(F_FLAGS50(alias) & 0x20)) {
                if (!Ltcg) {
                    void* n;
                    F_FLAGS50(alias) |= 0x20;
                    if (CGnodes && F_CGNODE(alias)) {
                        for (n = *(void**)((char*)F_CGNODE(alias) + 0xc); n; n = *(void**)n) {
                            SYMBOL* c = *(SYMBOL**)((char*)((void**)n)[1] + 4);
                            if (!(c->attr & 0x400) && !(F_FLAGS50(c) & 0x20))
                                CgMarkInstantiateAndPropagate(c, 0);
                        }
                    }
                } else if (F_TOKREC(alias) && (alias->attr & 0x10000)) {
                    F_FLAGS50(alias) |= 0x20;
                }
            }
            coff_symbol(alias);
            if (S_SYMID(alias) == 0) {
                coff_type(alias);
                S_SYMID(alias) = CoffEmitSymbol(coff_namestring(alias), 0, 2, 0, coff_type(alias), alias);
            }
            if ((s->flags & 0x200000) &&
                (F_TOKREC(s) == 0 || F_TOKREC(s)->kind != 6 || (F_TOKREC(s)->token & 0xff000000) == 0x2b000000)) {
                coff_type(s);
                F_TOKREC(s)->symid = CoffEmitTokenRef(s, F_TOKREC(s)->token, coff_type(s), 0);
                S_SYMID(s) = 0;
                return;
            }
            t = S_SYMID(alias);
            type = coff_type(s);
            id = CoffEmitSymAndAux(coff_namestring(s), s->offset, 0x69, 0, type, &aux_s.p, s);
            ((unsigned*)aux_s.p)[0] = t;        // IMAGE_AUX_SYMBOL.Sym.TagIndex of a weak external
            ((unsigned*)aux_s.p)[1] = 2;        // IMAGE_WEAK_EXTERN_SEARCH_ALIAS
            S_SYMID(s) = id;
            if (s->flags & 0x200000)
                F_TOKREC(s)->symid = CoffEmitTokenRef(s, F_TOKREC(s)->token, coff_type(s), 0);
            return;
        }
        if ((s->attr & 0x1e0) != 0x80)  // not an external reference
            return;
        if ((s->flags & 0x200000) &&
            (F_TOKREC(s) == 0 || F_TOKREC(s)->kind != 6 || (F_TOKREC(s)->token & 0xff000000) == 0x2b000000)) {
            F_TOKREC(s)->symid = CoffEmitTokenRef(s, F_TOKREC(s)->token, coff_type(s), 0);
            S_SYMID(s) = 0;
            return;
        }
        S_SYMID(s) = CoffEmitSymbol(coff_namestring(s), 0, 2, 0, type, s);
        if (s->flags & 0x200000)
            F_TOKREC(s)->symid = CoffEmitTokenRef(s, F_TOKREC(s)->token, coff_type(s), 0);
        return;
    }

    if (s->cls == 3) {                  // code label
        type = coff_type(s);
        if (s->subcls == 2 || (type & 0x30) == 0x20)
            sclass = 3;
        else
            sclass = 6;
        value = s->offset;
        secnum = coff_sectid(s->seg);
        S_SYMID(s) = CoffEmitSymbol(coff_namestring(s), value, sclass, secnum, type, is_globsym(s) ? s : 0);
        return;
    }

    if (s->cls != 1)
        return;

    // data symbol
    if ((s->flags & 0x200000) && (s->flags & 0x1000000)) {
        id = CoffEmitTokenRef(s, AT32(s, 0x47), coff_type(s), 0);
        S_TOKSYM(s) = id;
        S_SYMID(s) = S_TOKFLAG(s) ? id : 0;
        return;
    }
    {
        unsigned storage = (s->attr >> 14) & 7;
        if (storage == 1 || storage == 3)       // auto / parameter: no symbol
            return;
    }
    if (s->attr & 0x200)
        coff_directive("/EXPORT:", namestring2(s, 0), ",DATA", 0);

    switch ((s->attr >> 5) & 0xf) {     // 1 defined, 2 extern ref, 3 common, 4 static
    case 1:
        sclass = 2;
        value = (s->flags & 0x80000) ? 4 : s->offset;
        if ((s->flags & 0x200000) && S_TOKHI(s) == 4 && (s->flags & 0x20000000) &&
            strncmp(s->name, "__unep@", 7) != 0) {
            value = s->size;
            secnum = (unsigned)-1;
            s->seg = 0;
            goto emit;
        }
        secnum = coff_sectid(s->seg);
        break;
    case 2:
        value = 0;
        sclass = 2;
        secnum = 0;
        goto emit;
    case 3:
        value = s->size;
        sclass = 2;
        if ((s->flags & 0x200000) && S_TOKHI(s) == 4 && (s->flags & 0x20000000)) {
            secnum = (unsigned)-1;
            s->seg = 0;
        } else {
            secnum = 0;
        }
        goto emit;
    case 4:
        value = s->offset;
        sclass = 3;
        if ((s->flags & 0x200000) && (s->flags & 0x20000000) && S_TOKHI(s) == 4) {
            value = s->size;
            secnum = (unsigned)-1;
            s->seg = 0;
            goto emit;
        }
        if ((s->flags & 0x200000) == 0x200000 && Entry && F_ALIASKEY(Entry) &&
            s == symlook(F_ALIASKEY(Entry), Entry->module)) {
            secnum = (unsigned)-1;
            goto emit;
        }
        secnum = coff_sectid(s->seg);
        break;
    default:
        __assume(0);
    }
emit:
    type = coff_type(s);
    if (!(s->flags & 0x20000000)) {
        id = CoffEmitSymbol(coff_namestring(s), value, sclass, secnum, type, is_globsym(s) ? s : 0);
    } else {
        unsigned* a;
        is_globsym(s);
        id = CoffEmitSymAndAux(coff_namestring(s), value, sclass, secnum, type, (void**)&a, is_globsym(s) ? s : 0);
        a[0] = 0; a[1] = 0; a[2] = 0; a[3] = 0;
        *(unsigned short*)(a + 4) = 0;
        *((unsigned char*)a + 0xe) = ((s->flags & 0x20) != 0) + 1;     // comdat selection: 1 no duplicates, 2 any
    }
    S_SYMID(s) = id;
    if (s->flags & 0x200000) {
        if (S_TOKHI(s) == 4) {
            S_TOKSYM(s) = CoffEmitTokenFieldDef(s, secnum, AT32(s, 0x47), value, coff_type(s), id);
            return;
        }
        id = CoffEmitTokenRef(s, AT32(s, 0x47), coff_type(s), 0);
        S_TOKSYM(s) = id;
        if (S_TOKFLAG(s))
            S_SYMID(s) = id;
    }
}

// 10b08a40 coff_fixup: relocation of `type` at off against s
__declspec(noinline) void __fastcall coff_fixup(unsigned long off, SYMBOL* s, unsigned short type)
{
    unsigned symid;
    unsigned at = CoffGetOffset(0);

    if (type == IMAGE_REL_I386_TOKEN) {
        if (s->cls == 4)
            symid = F_TOKREC(s)->symid;
        else
            symid = S_TOKSYM(s);
    } else {
        symid = S_SYMID(s);
    }
    CoffAddReloc(at + off, symid, type, s);
}

// 10b08ab0 coff_fixup_helper: coff_fixup with the managed-function-entry override (flag)
void __fastcall coff_fixup_helper(unsigned long off, SYMBOL* s, unsigned short type, unsigned char flag)
{
    unsigned symid;

    off += CoffGetOffset(0);

    if (type == IMAGE_REL_I386_TOKEN) {
        if (s->cls == 4) {
            if (flag == 0 || (symid = AT32(Function, 0xa8)) == 0)
                symid = F_TOKREC(s)->symid;
        } else {
            symid = S_TOKSYM(s);
        }
    } else {
        symid = S_SYMID(s);
    }
    CoffAddReloc(off, symid, type, s);
}

// 10b08b40 coff_fixbase: SEG12 relocation
void __fastcall coff_fixbase(unsigned long off, SYMBOL* s)
{
    off += CoffGetOffset(0);
    CoffAddReloc(off, S_SYMID(s), IMAGE_REL_I386_SEG12, s);
}

// 10b08b90 coff_fixrelative: REL32 relocation
void __fastcall coff_fixrelative(unsigned long off, SYMBOL* s)
{
    off += CoffGetOffset(0);
    CoffAddReloc(off, S_SYMID(s), IMAGE_REL_I386_REL32, s);
}

// 10b08be0 coff_fixfaroffset48: 6-byte far pointer: 32-bit SECREL offset then 16-bit SECTION (c2 emits the same
// sequence in both the managed and native branches)
void __fastcall coff_fixfaroffset48(unsigned long off, SYMBOL* s)
{
    unsigned at;

    if (Wvm_flag) {
        at = CoffGetOffset(0);
        CoffAddReloc(at + off, S_SYMID(s), IMAGE_REL_I386_SECREL, s);
    } else {
        unsigned symid;
        at = CoffGetOffset(0);
        symid = S_SYMID(s);
        CoffAddReloc(at + off, symid, IMAGE_REL_I386_SECREL, s);
    }
    at = CoffGetOffset(0);
    CoffAddReloc(off + 4 + at, S_SYMID(s), IMAGE_REL_I386_SECTION, s);
}

// 10b08ce0 coff_FPOfixoffset: DIR32NB relocation
void __fastcall coff_FPOfixoffset(unsigned long off, SYMBOL* s)
{
    off += CoffGetOffset(0);
    CoffAddReloc(off, S_SYMID(s), IMAGE_REL_I386_DIR32NB, s);
}

// 10b08d30 coff_fixManagedOffset regs: s eax, flag stack
void __fastcall coff_fixManagedOffset(unsigned long off, SYMBOL* s, SYMBOL* a, SYMBOL* b, int flag)
{
    if (flag != 0) {
        unsigned at = CoffGetOffset(0);
        CoffAddReloc(at, S_SYMID(s), IMAGE_REL_I386_DIR32NB, s);
    } else {
        unsigned kind = IMAGE_REL_I386_DIR32;
        if (s->cls == 1 && (s->flags & 0x1000))
            kind = (s->seg == STls) * 2 + IMAGE_REL_I386_SECREL;
        coff_fixup(0, s, kind);
    }
}

// 10b08dc0 coff_fixWvmoffset regs: s edx, flag stack
void __fastcall coff_fixWvmoffset(unsigned long off, SYMBOL* s, SYMBOL* a, SYMBOL* b, int flag)
{
    unsigned short type;

    if (flag == 0 && s->cls == 4)
        type = (Module->flags454 & 0x40) ? IMAGE_REL_I386_TOKEN : IMAGE_REL_I386_DIR32;
    else
        type = IMAGE_REL_I386_DIR32;
    coff_fixup(0, s, type);
}

// 10b08e10 coff_fixTokenOffset
void __fastcall coff_fixTokenOffset(unsigned long off, SYMBOL* s, unsigned char flag)
{
    coff_fixup_helper(off, s, IMAGE_REL_I386_TOKEN, flag);
}

// 10b08e30 coff_initrec: write one initializer record into the current section; returns the bytes it covered
// (or, for IK_ALIGN/IK_SPACE, the pad it wrote). regs: rec ecx, s edx, seg stack, arg stack
long __fastcall coff_initrec(initil* rec, SYMBOL* s, SYMBOL* seg, int arg)
{
    long ret = 0;
    int n;

    if (G_CLASS(seg) == 0x1d && (s->flags & 0x20)) {
        SYMBOL* is = SsrFindInitializerSeg(seg);
        if (is && G_SIZE(is) > 0) {
            coff_closesection(is);
            G_SECTID(is) = 0;
            coff_sectid(is);
        }
    }
    coff_setsection(seg);

    switch ((unsigned char)rec->kind) {
    case IK_ARRAY:
        for (n = rec->count; n > 0; n--) {
            if (rec->len == 6) {            // raw bytes
                unsigned cb = rec->size;
                unsigned char* p = rec->v.ptr;
                if (RecordChecksum)
                    CoffUpdateChecksum(cb, (const char*)p);
                IfilePutNbytes((const char*)p, cb);
            } else {
                switch (rec->size) {
                case 1:
                    CoffWriteConstByte(n, rec->v.b[0]);
                    if (n > 1)
                        ret += (n - 1) * rec->size;
                    n = 0;
                    break;
                case 2:
                    CoffWriteShort(*(unsigned short*)&rec->v.b[0]);
                    break;
                case 4:
                    if (rec->len == 5)
                        CoffWriteMbyte((const char*)&rec->v.b[0], 4);
                    else
                        CoffWriteLong(rec->v.d.lo);
                    break;
                case 8:
                    if (rec->len == 5) {
                        CoffWriteMbyte((const char*)&rec->v.b[0], 8);
                    } else {
                        CoffWriteLong(rec->v.d.lo);
                        CoffWriteLong(rec->v.d.hi);
                    }
                    break;
                case 10:
                    CoffWriteMbyte((const char*)&rec->v.b[0], 10);
                    break;
                default:
                    __assume(0);
                }
            }
            ret += rec->size;
        }
        return ret;
    case IK_ONE:
        switch (rec->size) {
        case 1:
            CoffWriteConstByte(1, rec->v.b[0]);
            break;
        case 2:
            CoffWriteShort(*(unsigned short*)&rec->v.b[0]);
            break;
        case 4:
            CoffWriteLong(rec->v.d.lo);
            break;
        case 8:
            CoffWriteLong(rec->v.d.lo);
            CoffWriteLong(rec->v.d.hi);
            break;
        default:
            __assume(0);
        }
        return rec->size;
    case IK_ADDR: {
        SYMBOL* t = symlook(rec->len, Module);
        unsigned addend;
        signed char sz = rec->asize;

        ret = sz;
        if ((t->cls == 4 || t->cls == 1) && (t->attr & 0x400))
            t = get_nonimport(t);
        addend = (t->cls == 3) ? 0 : rec->size32;
        if (sz < 4)
            fatal(0x137, cxx_undnamew(s->name, sz));
        if (Wvm_flag)
            coff_fixWvmoffset(0, t, 0, 0, arg);
        else if (FWvmManagedNative)
            coff_fixManagedOffset(0, t, 0, 0, arg);
        else
            coff_fixoffset(0, t);
        CoffWriteLong(addend);
        if (rec->asize > 4)
            CoffWriteConstByte(rec->asize - 4, 0);
        return ret;
    }
    case IK_ALIGN: {
        unsigned off = CoffGetOffset(0);
        ret = off % (signed char)rec->len;
        if (ret != 0)
            CoffWriteConstByte(1, 0);
        return ret;
    }
    case IK_SPACE:
        ret = rec->len;
        CoffWriteConstByte(rec->len, 0);
        return ret;
    case IK_RELOC:
    case IK_RELOC2: {
        SYMBOL* t = symlook(rec->len, Module);
        unsigned at;
        unsigned symid;

        ret = 4;
        at = CoffGetOffset(0);
        if (t->cls == 4)
            symid = F_TOKREC(t)->symid;
        else
            symid = S_TOKSYM(t);
        CoffAddReloc(at, symid, IMAGE_REL_I386_TOKEN, t);
        CoffWriteLong(0);
        return ret;
    }
    default:
        __assume(0);
    }
}

// 10b09220 coff_tokenfuncptrreloc: one 8-byte entry of the managed function-pointer table: DIR32NB reloc to target,
// the offset difference, then two shorts
static __forceinline SYMBOL* coff_symlook_fp(unsigned long key, MODULE* mod)
{
    SYMBOL* r = symlookglobal(key, mod);
    if (r)
        return r;
    if (Ltcg && (key == 0 || (Entry != 0 && Entry->module != mod)))
        return 0;
    return symlooklocal(key, 0, mod);
}
void __fastcall coff_tokenfuncptrreloc(SYMBOL* seg, SYMBOL* target, int a, unsigned b)
{
    SYMBOL* fp;
    unsigned at;
    unsigned diff;

    if (G_SELECT(seg) == 7) {               // comdat segment: make a private copy of the table segment
        unsigned k;
        SYMBOL* oldfp = coff_symlook_fp(FuncPtrSegKey, Module);
        if (Key == 0)
            fatal(0x37);
        k = Key++;
        fp = newcomdat(seg, 5, oldfp->name, AT32(oldfp, 0x3b), k, G_CLASS(oldfp));
        G_ALIGN(fp) = G_ALIGN(oldfp);
        G_ATTR(fp) = G_ATTR(oldfp);
        if (G_CLASS(oldfp) == 1)
            fp->name = ".data";
        G_FLAGS4E(seg) |= 1;
    } else {
        fp = coff_symlook_fp(FuncPtrSegKey, Module);
    }
    FuncPtrSeg = fp;
    coff_setsection(fp);
    at = CoffGetOffset(0);
    CoffAddReloc(at, S_SYMID(target), IMAGE_REL_I386_DIR32NB, target);
    diff = seg->offset - target->offset;
    if (target->flags & 0x80000)
        diff -= 4;
    CoffWriteLong(diff);
    CoffWriteShort(a);
    CoffWriteShort(b | 1);
    G_SIZE(FuncPtrSeg) += 8;
}

// 10b09390 coff_funcptrreloc: as above for native code (Wvm: coff_fixup with DIR32)
void __fastcall coff_funcptrreloc(SYMBOL* seg, SYMBOL* target, int a, unsigned b)
{
    SYMBOL* fp;

    if (G_SELECT(seg) == 7) {
        unsigned k;
        SYMBOL* oldfp = coff_symlook_fp(FuncPtrSegKey, Module);
        if (Key == 0)
            fatal(0x37);
        k = Key++;
        fp = newcomdat(seg, 5, oldfp->name, AT32(oldfp, 0x3b), k, G_CLASS(oldfp));
        G_ALIGN(fp) = G_ALIGN(oldfp);
        G_ATTR(fp) = G_ATTR(oldfp);
        if (G_CLASS(oldfp) == 1)
            fp->name = ".data";
        G_FLAGS4E(seg) |= 1;
    } else {
        fp = coff_symlook_fp(FuncPtrSegKey, Module);
    }
    FuncPtrSeg = fp;
    coff_setsection(fp);
    if (Wvm_flag) {
        coff_fixup(0, target, IMAGE_REL_I386_DIR32);
    } else {
        unsigned at = CoffGetOffset(0);
        CoffAddReloc(at, S_SYMID(target), IMAGE_REL_I386_DIR32NB, target);
    }
    CoffWriteLong(seg->offset - target->offset);
    CoffWriteShort(a);
    CoffWriteShort(b | 1);
    G_SIZE(FuncPtrSeg) += 8;
}

// 10b09510 CoffAddAssembly regs: name ebx (stack: out); returns 1 if the assembly was added, 0 if already listed
int __fastcall CoffAddAssembly(char* name, ASSEMBLYLIST** out)
{
    ASSEMBLYLIST* prev = 0;
    ASSEMBLYLIST* p;

    for (p = AssemblyList; p; prev = p, p = p->next) {
        if (strcmp(p->name8, name) == 0) {
            if (out)
                *out = p;
            return 0;
        }
    }
    {
        int len = (int)strlen(name);
        unsigned short* w = (unsigned short*)getmem(4, len * 2 + 2);
        ASSEMBLYLIST* a;
        MultiByteToWideChar(65001, 0, name, -1, w, len + 1);
        a = (ASSEMBLYLIST*)getmem(4, 0x4c);
        a->name8 = name;
        a->wname = w;
        a->next = 0;
        a->f44 = 0;
        if (prev)
            prev->next = a;
        else
            AssemblyList = a;
        if (out)
            *out = a;
    }
    return 1;
}

// 10b095e0 coff_comment: a #pragma comment record
void __fastcall coff_comment(COMMENT* c)
{
    switch (c->kind) {
    case 1:                                 // compiler version string
        CoffObjComment("Microsoft (R) Optimizing Compiler Version 14.00.50727.762");
        break;
    case 3:
        coff_directive("/COMMENT:", c->text, 0, 1);
        break;
    case 4:
        coff_directive("/DEFAULTLIB:", c->text, 0, 1);
        break;
    case 6:
        CoffObjComment(c->text);
        break;
    case 7:
        Module->flags444 |= 0x20;
        break;
    case 9:
        coff_directive("/NODEFAULTLIB:", c->text, 0, 1);
        break;
    case 10:
        coff_directive("", c->text, 0, 0);
        break;
    default:
        __assume(0);
    }
}

// 10b096a0 coff_directive regs: prefix eax, quote stack. Append `prefix name extra` + NUL to .drectve, as UTF-8 with
// a BOM the first time a non-ASCII byte is seen.
void __fastcall coff_directive(const char* prefix, const char* name, const char* extra, int quote)
{
    int n;
    const char* p;

    if (memcmp(prefix, "/EXPORT:", 9) == 0 && IsMSILSymbol(name))
        return;
    if (memcmp(prefix, "/EXPORT:", 9) == 0 && strstr(name, "__t2m@") == name)
        name += 6;
    coff_setsection(Drectve);
    n = (int)strlen(prefix);
    if (RecordChecksum)
        CoffUpdateChecksum(n, prefix);
    IfilePutNbytes(prefix, n);
    G_SIZE(Drectve) += n;
    if (!DirectivesAreUTF8) {
        int nonascii = 0;
        if (prefix)
            for (p = prefix; *p; p++)
                if ((unsigned char)*p > 0x7f) { nonascii = 1; break; }
        if (!nonascii && name)
            for (p = name; *p; p++)
                if ((unsigned char)*p > 0x7f) { nonascii = 1; break; }
        if (!nonascii && extra)
            for (p = extra; *p; p++)
                if ((unsigned char)*p > 0x7f) { nonascii = 1; break; }
        if (nonascii) {
            unsigned bom = 0xbfbbef;        // UTF-8 BOM, patched in at the start of .drectve
            DirectivesAreUTF8 = 1;
            if (RecordChecksum) {
                if (RecordChecksum != 1)
                    fatal(1, C2_SRCDIR L"coffemit.c", 0x711);
                if (CurrentVirtSect)
                    CurrentVirtSect->sig1c = (unsigned)SigForPbCb(&bom, 3, CurrentVirtSect->sig1c);
            }
            IfilePatchNbytes((char*)&bom, 3, ((IFILE*)CurrentIfile)->cur + ((IFILE*)CurrentIfile)->flushed +
                                 (((IFILE*)CurrentIfile)->tmp ? ((IFILE*)CurrentIfile)->tmp->size : 0));   // in front of everything
        }
    }
    if (quote == 0) {
        n = (int)strlen(name);
        if (RecordChecksum)
            CoffUpdateChecksum(n, name);
        IfilePutNbytes(name, n);
    } else {
        CoffWriteChar('"');
        n = (int)strlen(name);
        if (RecordChecksum)
            CoffUpdateChecksum(n, name);
        IfilePutNbytes(name, n);
        CoffWriteChar('"');
        n += 2;
    }
    G_SIZE(Drectve) += n;
    if (extra) {
        n = (int)strlen(extra);
        if (RecordChecksum)
            CoffUpdateChecksum(n, extra);
        IfilePutNbytes(extra, n);
        G_SIZE(Drectve) += n;
    }
    CoffWriteChar(' ');
    G_SIZE(Drectve) += 1;
}

// 10b09910 coff_memallo: getmem(9, n)
void* __fastcall coff_memallo(unsigned n)
{
    return getmem(9, n);
}

// 10b09920 coff_fatal: coffemit's fatal hook; only code 0xe (write error) is expected
void __fastcall coff_fatal(int code, unsigned short* const msg, int x)
{
    unsigned short* text;

    if (code != 0xe)
        ICE(0x754);
    if (Ltcg) {
        text = GetMsgW(0xd2);
        io_fatal(0x55, CoffTmpFile, text);
    }
    text = GetMsgW(0xd2);
    io_fatal(0x55, Obj_name, text);
    __assume(0);
}

// 10b09980 coff_sectid: create (once) the COFF section of segment `seg` and register it in the section table
long __fastcall coff_sectid(SYMBOL* seg)
{
    if (G_SECTID(seg) == 0) {
        long id;
        SECTNODE* n;
        unsigned h;
        struct { char* name; unsigned long flags; } sec;

        G_ALIGN(seg) = GetSegmentAlign(GetSegmentType(seg), seg);
        SsrMapSectionAttributes(seg, &sec.name, &sec.flags);
        if (G_SELECT(seg) == 7) {           // comdat
            unsigned assoc = 0;
            SYMBOL* other = *(SYMBOL**)((char*)seg + 0x57);
            if (AT8(seg, 0x5b) == 5) {
                if (G_SECTID(other) == 0)
                    coff_sectid(other);
                assoc = G_SECTID(other);
            } else if (AT8(seg, 0x5b) == 8) {
                assoc = S_SYMID(other);
            }
            id = CoffCreateComdatSection(sec.name, sec.flags | 0x1000, coff_comdat_type(AT8(seg, 0x5b)), assoc, 0);
        } else {
            id = CoffCreateSection(sec.name, sec.flags, 0);
        }
        G_SECTID(seg) = id;
        CoffOpenSection(id, sec.flags, seg);
        n = (SECTNODE*)getmem(9, sizeof(SECTNODE));
        n->seg = seg;
        h = seg->key & 0xf;
        n->next = Section_table[h];
        Section_table[h] = n;
    }
    return G_SECTID(seg);
}

// 10b09a60 coff_gettime: object time stamp (0 for self-builds)
unsigned long __fastcall coff_gettime(void)
{
    __time64_t t;

    if (Self_build)
        return 0;
    _time64(&t);
    return (unsigned long)t;
}

// 10b09a90 coff_comdat_type regs: t eax. Segment comdat kind -> IMAGE_COMDAT_SELECT_* (identity for 1..8)
unsigned char __fastcall coff_comdat_type(unsigned char t)
{
    switch (t) {
    case 2: return 2;
    case 1: return 1;
    case 3: return 3;
    case 4: return 4;
    case 5: return 5;
    case 6: return 6;
    case 7: return 7;
    case 8: return 8;
    default: __assume(0);
    }
}

// 10b09ae0 coff_type: COFF symbol type: 0x20 (function) for code labels 'T'..'V' and for function symbols that are
// defined natively (or all functions when compiling managed code)
__declspec(noinline) unsigned short __fastcall coff_type(SYMBOL* s)
{
    unsigned char cls = s->cls;
    if (cls == 3) {
        if ((unsigned char)(s->subcls + 0xac) <= 2)
            return 0x20;
    } else if (cls == 4) {
        if ((s->attr & 0x400) == 0 || ((Module->flags454 & 0x80) && Wvm_flag))
            return 0x20;
    }
    return 0;
}

// 10b09b20 coff_scn_align regs: a eax. Alignment in bytes -> IMAGE_SCN_ALIGN_* field
unsigned long __fastcall coff_scn_align(unsigned a)
{
    if (a <= 0x80) {
        if (a == 0x80)
            goto align80;           // shared return is outlined after the jump table's case bodies
        __assume(a <= 0x40);        // the table covers 0..0x40; MSVC omits the range guard as in the original
        switch (a) {                // jump table by power of two: 1 -> ALIGN_1BYTES ... 0x40 -> ALIGN_64BYTES
        case 0:
        case 1:
            return 0x100000;
        case 2:
            return 0x200000;
        case 4:
            return 0x300000;
        case 8:
            return 0x400000;
        case 0x10:
            return 0x500000;
        case 0x20:
            return 0x600000;
        case 0x40:
            return 0x700000;
        default:
            break;
        }
    align80:
        return 0x800000;
    }
    if (a <= 0x800) {
        if (a != 0x800) {           // inverted form: the returns become out-of-line je targets
            if (a != 0x100) {
                return (a != 0x200 ? 0x100000 : 0) + 0xa00000;
            }
            return 0x900000;
        }
        return 0xc00000;
    }
    return (a != 0x1000 ? 0x100000 : 0) + 0xd00000;
}

// 10b09c10 align_from_coff_scn_align regs: a eax. IMAGE_SCN_ALIGN_* field -> bytes
unsigned long __fastcall align_from_coff_scn_align(unsigned long a)
{
    unsigned long f = a & 0xf00000;

    if (f <= 0x800000) {
        if (f != 0x800000) {
            if (f <= 0x400000) {
                if (f != 0x400000) {
                    if (f != 0x100000)
                        return (f != 0x200000) ? 4 : 2;
                    else
                        return 1;
                } else
                    return 8;
            }
            if (f != 0x500000)
                return f != 0x600000 ? 0x40 : 0x20;
            else
                return 0x10;
        } else
            return 0x80;
    }
    if (f <= 0xc00000) {
        if (f != 0xc00000) {
            if (f != 0x900000)
                return f != 0xa00000 ? 0x400 : 0x200;
            else
                return 0x100;
        } else
            return 0x800;
    }
    return f != 0xd00000 ? 0x2000 : 0x1000;
}

// 10b09cc0 new_assocseg regs: sel eax, src esi, assoc edi. A comdat copy of `src` associated with `assoc`
SYMBOL* __fastcall new_assocseg(int sel, SYMBOL* src, SYMBOL* assoc)
{
    unsigned k = Key;
    SYMBOL* c;

    if (Key == 0)
        fatal(0x37);
    Key++;
    c = newcomdat(assoc, sel, src->name, AT32(src, 0x3b), k, G_CLASS(src));
    G_ALIGN(c) = G_ALIGN(src);
    G_ATTR(c) = G_ATTR(src);
    if (G_CLASS(src) == 1)
        c->name = ".data";
    if (sel == 5)
        G_FLAGS4E(assoc) |= 1;
    return c;
}

// 10b09d20 get_assocseg regs: s eax. The comdat segment that holds the data/code of `seg` for function/data `s`
SYMBOL* __fastcall get_assocseg(SYMBOL* s, SYMBOL* seg)
{
    FUNC* fn = Function;
    unsigned k = Key;
    unsigned char cls = seg->cls;
    SYMBOL* target = seg;
    SYMBOL* fseg;
    int sclass;
    SYMBOL* c;

    if (cls != 9)
        target = seg->seg;
    fseg = s->seg;
    if (s->cls == 4) {
        int how;
        sclass = G_CLASS(target);
        how = sclass;
        if (cls != 9 && (seg->attr & 0x1c000) == 0x1c000)
            how = 0x11;
        switch (how) {
        default:
            if (Key == 0)
                fatal(0x37);
            break;
        case 0x11:
            if (cls == 9 || (seg->attr & 0x1c000) != 0x1c000)
                return new_assocseg(5, target, fseg);
            // fall through
        case 1: case 3: case 4: case 0xb: case 0x12: case 0x1b: case 0x20: {
            ASSOCNODE* n;
            for (n = *(ASSOCNODE**)((char*)fn + 0x38); n; n = n->next)
                if (n->seg == target)
                    return n->comdat;
            n = (ASSOCNODE*)getmem(0, sizeof(ASSOCNODE));
            k = Key;
            n->seg = target;
            if (Key == 0)
                fatal(0x37);
            Key++;
            c = newcomdat(fseg, 5, target->name, AT32(target, 0x3b), k, G_CLASS(target));
            G_ALIGN(c) = G_ALIGN(target);
            G_ATTR(c) = G_ATTR(target);
            if (G_CLASS(target) == 1)
                c->name = ".data";
            G_FLAGS4E(fseg) |= 1;
            n->comdat = c;
            n->next = *(ASSOCNODE**)((char*)fn + 0x38);
            *(ASSOCNODE**)((char*)fn + 0x38) = n;
            return n->comdat;
        }
        }
    } else {
        if (s->flags & 0x20000000) {
            if (Key == 0)
                fatal(0x37);
            Key++;
            c = newcomdat(target, 8, target->name, AT32(target, 0x3b), k, G_CLASS(target));
            G_ALIGN(c) = G_ALIGN(target);
            G_ATTR(c) = G_ATTR(target);
            if (G_CLASS(target) == 1)
                c->name = ".data";
            return c;
        }
        if (Key == 0)
            fatal(0x37);
        sclass = G_CLASS(target);
    }
    Key++;
    c = newcomdat(fseg, 5, target->name, AT32(target, 0x3b), k, sclass);
    G_ALIGN(c) = G_ALIGN(target);
    G_ATTR(c) = G_ATTR(target);
    if (G_CLASS(target) == 1)
        c->name = ".data";
    G_FLAGS4E(fseg) |= 1;
    return c;
}

// 10b09f70 CoffWriteMeta: coffemit callback that writes metadata bytes to the object (with checksum)
unsigned long __fastcall CoffWriteMeta(unsigned char* p, unsigned long n)
{
    if (RecordChecksum)
        CoffUpdateChecksum(n, (const char*)p);
    IfilePutNbytes((const char*)p, n);
    return n;
}

// 10b09fa0 CoffOpenMetaData: open the module's CIL metadata through the CLR dispenser
void __fastcall CoffOpenMetaData(void)
{
    if (!Ltcg)
        ilmap_open(L"md", Basename, ModGetILMap(&Module->il[5], Module->ltcgFile, Module->ltcgObj, 5));
    if (CoInitialize(0) < 0)
        fatal(0x161);
    if (CoCreateInstance(&CLSID_CorMetaDataDispenser, 0, 1, &IID_IMetaDataDispenserEx, &MetaDispenser) < 0)
        fatal(0x161);
    {
        ILMAP* im = ModGetILMap(&Module->il[5], Module->ltcgFile, Module->ltcgObj, 5);
        IMetaOpenScope((CILMETASCOPE*)((char*)Module + 0x2dc), (char*)im->base, im->aux);
    }
    if (!Ltcg) {
        ILMAP* im = ModGetILMap(&Module->il[5], Module->ltcgFile, Module->ltcgObj, 5);
        if (im->aux)
            UnmapViewOfFile(im->base);
        im->cur = 0;
        im->base = 0;
        im->aux = 0;
    }
}

// 10b0a0e0 CoffCloseMetaData: emit .cormeta and write the metadata
void __fastcall CoffCloseMetaData(void)
{
    SYMBOL* seg;
    unsigned k = Key;

    if (Key == 0)
        fatal(0x37);
    Key++;
    seg = newseg(".cormeta", "CORMETA", k, 0x1a);
    G_SELECT(seg) = 0;
    seg->seg = (SYMBOL*)&NogroupRec;
    AT8(seg, 0x4b) = 0;
    G_ALIGN(seg) = 1;
    obj_setcurrent(seg);
    if (!(Module->flags444 & 4) && !FWvmAmbientManaged) {
        if (Module->objName)
            IMetaWrite((CILMETASCOPE*)((char*)Module + 0x2dc));
        CoUninitialize();
        return;
    }
    if (Module->objName)
        IMetaEmit((CILMETASCOPE*)((char*)Module + 0x2dc), CoffWriteMeta);
}

// 10b0a170 coff_ltcg_comment: the LTCG-mode pragma comment handler: directives go to the LTCG directive list, not
// to .drectve
void __fastcall coff_ltcg_comment(COMMENT* c)
{
    switch (c->kind) {
    case 1:
    case 6:
        break;
    case 3:
        LtcgDirective("/COMMENT:", c->text, 0, 1);
        break;
    case 4:
        LtcgDirective("/DEFAULTLIB:", c->text, 0, 0);
        break;
    case 7:
        Module->flags444 |= 0x20;
        break;
    case 9:
        LtcgDirective("/NODEFAULTLIB:", c->text, 0, 0);
        break;
    case 10:
        LtcgDirective("", c->text, 0, 0);
        break;
    case 11:
        LtcgDirective("/EXPORT:", namestring2((SYMBOL*)c->text, 0), 0, 0);
        break;
    case 12:
        LtcgDirective("/EXPORT:", namestring2((SYMBOL*)c->text, 0), ",DATA", 0);
        break;
    case 13:
        CoffAddAssembly(c->text, 0);
        break;
    default:
        __assume(0);
    }
}

// 10b0a260 coff_fix2faroffsets48: two adjacent 6-byte far pointers (a at off, b at off+6... as laid out: SECREL a, SECREL
// b (+4), SECTION a (+8), SECTION b (+0xa))
void __fastcall coff_fix2faroffsets48(unsigned long off, SYMBOL* a, SYMBOL* b)
{
    unsigned at;

    if (a->seg && G_SECTID(a->seg) == 0)
        coff_sectid(a->seg);
    if (b->seg && G_SECTID(b->seg) == 0)
        coff_sectid(b->seg);
    at = CoffGetOffset(0);
    CoffAddReloc(at + off, S_SYMID(a), IMAGE_REL_I386_SECREL, a);
    at = CoffGetOffset(0);
    CoffAddReloc(off + 4 + at, S_SYMID(b), IMAGE_REL_I386_SECREL, b);
    at = CoffGetOffset(0);
    CoffAddReloc(off + 8 + at, S_SYMID(a), IMAGE_REL_I386_SECTION, a);
    at = CoffGetOffset(0);
    CoffAddReloc(off + 0xa + at, S_SYMID(b), IMAGE_REL_I386_SECTION, b);
}
