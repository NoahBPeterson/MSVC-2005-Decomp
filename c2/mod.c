// c2.dll mod.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\mod.obj, source P2\mod.c): the module list and the
// level-2 (LTCG) symbol tables. A MODULE per input object; with /LTCG every global symbol of every module is
// merged into the L2 tables (_L2Symtab by key, _L2NameSymtab by name hash) and the "replaced" table remembers the
// symbol each merge dropped. Also the PCH list, the -Og transitive reference closure ("referenced" marking from the
// entry points), the per-module SSR list, and the managed (COR) signature table.
// First draft (see mod.md): functions in original address order, each with its VA. Prototypes follow c2sigs mod;
// c2 gave most of them custom register conventions (noted where read).
#include "c2.h"
#include <stdlib.h>
#include <wchar.h>
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996)
#define ICE_FILE C2_SRCDIR L"mod.c"

#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// ---- il.h: raw field access for SSR / MODULE fields il.h does not name yet ----
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define FN(s)       ((SSR_FUNC*)(s))
// SSR.attr (+0x37) bits 5-8 (mask 0x1e0): function 0x60 / 0x80 / 0xa0 = referenced / declared / defined [I];
// data 0x20 / 0x40 / 0x60 / 0x80 = defined / extern reference / common / import reference [I]. +0x20 flags bit 5
// = c2-visible LTCG symbol, bit 6 = referenced (data), bit 7 = has init refs. SSR_FUNC.flags50 bit 5 = referenced.
#define SA_CLASS(s)     ((s)->attr & 0x1e0)
#define SA_HASBODY(s)   (((s)->attr & 0x4000) != 0)
#define SA_IMPORT       0x400       // attr bit 10 dllimport
#define SA_IMPORTTHUNK  0x800       // attr bit 11: the import's thunk twin
#define SA_WEAK         0x8000      // attr bit 15 weak/alias entry
#define SF_REFD         0x20        // SSR_FUNC.flags50 bit 5

// ---- il.h: MODULE+0x2a4 pch (PCHFILELIST, 0x24 bytes; p2symtab.c calls it PCHFILE) ----

IL_CHK(PCHFILELIST, sizeof(PCHFILELIST) == 0x24);

// ---- il.h: lists of mod.obj ----

#define MODOFF_EMITHEAD 0x18        // MODULE: to-be-emitted list head
#define MODOFF_EMITTAIL 0x1c
#define MODOFF_PCHSIG   0x2a8       // MODULE: 8-byte PCH signature (ModCheckPchTimestamp)
#define MODOFF_PCHOFF   0x2b0       // MODULE: offset of the signature in the PCH IL
#define MODOFF_METASCOPE 0x2dc      // MODULE.metaView
#define MODOFF_CORSIGS  0x314       // MODULE: COR signature hash table (0x80 buckets)

// ---- il.h / c2.h: globals (VA in the comment) ----

// ModForeachSsr state (statics of mod.obj)
static SSR*      ForeachNextL2;                     // 0x10d19494 next SSR in the L2 chain
static SSRLNODE* ForeachNextNode;                   // 0x10d19498
static SSRLNODE* ForeachListNode;                   // 0x10d1949c
static int       ForeachListIx;                     // 0x10d194a0
static MODULE*   ForeachModule;                     // 0x10d194a4
static SSR*      ForeachCur;                        // 0x10d194a8
static int       ForeachL2Ix;                       // 0x10d194ac

// ---- this module's functions (declared once here until a header is made) ----

/* ===== functions, in original address order ===== */

// 10ba5470 ModRepointILPtrs: move every IL stream pointer of _Module from its old mapping base to `base`
void __fastcall ModRepointILPtrs(unsigned long base)
{
    MODULE* m = Module;
    int d = base - (unsigned long)m->ltcgILBase;
    m->il[0].base += d;  m->il[1].base += d;  m->il[2].base += d;  m->il[3].base += d;
    m->il[5].base += d;  m->il[4].base += d;  m->il[6].base += d;
    m->il[0].cur += d;   m->il[1].cur += d;   m->il[2].cur += d;   m->il[3].cur += d;
    m->il[5].cur += d;   m->il[4].cur += d;   m->il[6].cur += d;
    m->ltcgILBase = (void*)base;
}

// 10ba5510 ModGetILMap: map the IL stream of kind `kind` for _Module (LTCG only) into *map.
// regs: kind ecx, obj eax, map edi, file stack
ILMAP* __fastcall ModGetILMap(ILMAP* map, FILEMAPLIST* file, OBJMAPLIST* obj, int kind)
{
    if (Ltcg != 0) {
        if (file->mapped != 0) {
            if (((file->idflags << 8) >> 8) != Module->ltcgFileId) {
                ModRepointILPtrs((unsigned long)file);       // 14.00 passes the new base in ecx
                Module->ltcgFileId = (file->idflags << 8) >> 8;
            }
            LtcgPromoteFile(file);
            return map;
        }
        if (obj->state[kind] == -1) {
            int off = (int)map->cur - (int)map->base;
            unsigned size;
            unsigned char* base;
            LtcgPromoteObj(obj);
            size = obj->size[kind];
            if (obj->state[kind] == -1) {
                base = (unsigned char*)LtcgMapILSection(file->name, (tagOBJMAPLIST*)obj, kind, 0);
                map->base = base;
                map->cur = base + off;
                map->aux = size;
                return map;
            }
            base = obj->base[kind];
            map->base = base;
            map->cur = base + off;
            map->aux = size;
            return map;
        }
        {
            unsigned char* nb = obj->base[kind];
            int off = (int)map->cur - (int)map->base;
            map->base = nb;
            map->cur = nb + off;
            map->aux = obj->size[kind];
            LtcgPromoteObj(obj);
        }
    }
    return map;
}

// 10ba55f0 ModNew: a new MODULE (a copy of the command-line template, or an empty LTCG one) appended to the list
MODULE* __fastcall ModNew(unsigned short* name, int fromLtcg)
{
    MODULE* m = (MODULE*)getmem(4, 0x458);
    if (fromLtcg != 0) {
        m->symtab = getmem(4, 0x1000);
        m->flags444 |= 0x10;
    } else {
        memcpy(m, &MainMod, 0x458);
    }
    m->flags444 &= ~0x40u;
    m->name = name;
    m->next = 0;
    m->ltcgFile = 0;
    m->ltcgObj = 0;
    m->ltcgFileId = -1;
    m->il[0].cur = 0;  m->il[0].base = 0;
    m->il[1].cur = 0;  m->il[1].base = 0;
    m->il[2].cur = 0;  m->il[2].base = 0;
    m->il[3].cur = 0;  m->il[3].base = 0;
    m->il[4].cur = 0;  m->il[4].base = 0;
    m->il[5].cur = 0;  m->il[5].base = 0;
    m->il[6].cur = 0;  m->il[6].base = 0;
    m->pch = 0;
    if (ModListHead == 0) {
        ModListHead = m;
        ModListTail = m;
        return m;
    }
    ModListTail->next = m;
    ModListTail = m;
    return m;
}

// 10ba56f0 ModSaveLtcgModule: the module that holds the LTCG command-line state
void __fastcall ModSaveLtcgModule(void)
{
    if (LtcgModule == 0) {
        LtcgModule = (MODULE*)getmem(0, 0x458);
        ModSetModuleFlags(LtcgModule);
        return;
    }
    ICE(0xec);
}

// 10ba5730 ModSetModuleFlags: copy the command-line switch state into m (field by field, masked merges). regs: m eax
#define MERGE(dst, src, mask)  do { unsigned _mv = (dst); unsigned _m0 = _mv ^ (*(volatile unsigned*)&(src)); unsigned _m1 = _m0 & (mask); (dst) = _mv ^ _m1; } while (0)
void __fastcall ModSetModuleFlags(MODULE* m)
{
    if (MainMod.name != 0)
        m->name = MainMod.name;
    MERGE(m->flags44c, MainMod.flags44c, 1);
    m->listingName = MainMod.listingName;
    MERGE(m->flags44c, MainMod.flags44c, 2);
    MERGE(m->flags44c, MainMod.flags44c, 0x20);
    MERGE(m->flags44c, MainMod.flags44c, 4);
    MERGE(m->flags44c, MainMod.flags44c, 0x10);
    MERGE(m->flags44c, MainMod.flags44c, 8);
    MERGE(m->flags44c, MainMod.flags44c, 0x40);
    MERGE(m->flags44c, MainMod.flags44c, 0x80);
    MERGE(m->flags44c, MainMod.flags44c, 0x800);
    MERGE(m->flags44c, MainMod.flags44c, 0x700);
    MERGE(m->flags44c, MainMod.flags44c, 0x1000);
    MERGE(m->flags44c, MainMod.flags44c, 0x2000);
    MERGE(m->flags44c, MainMod.flags44c, 0x4000);
    MERGE(m->flags44c, MainMod.flags44c, 0x8000);
    MERGE(m->flags44c, MainMod.flags44c, 0x10000);
    MERGE(m->flags44c, MainMod.flags44c, 0x20000);
    MERGE(m->flags44c, MainMod.flags44c, 0x40000);
    m->objName = MainMod.objName;
    MERGE(m->flags44c, MainMod.flags44c, 0x380000);
    MERGE(m->flags44c, MainMod.flags44c, 0x400000);
    m->extNameLen = MainMod.extNameLen;
    MERGE(m->flags44c, MainMod.flags44c, 0x800000);
    m->inlineLevel = MainMod.inlineLevel;
    m->optGlobal = MainMod.optGlobal;
    MERGE(m->flags44c, MainMod.flags44c, 0x2000000);
    MERGE(m->flags44c, MainMod.flags44c, 0x4000000);
    MERGE(m->flags44c, MainMod.flags44c, 0x8000000);
    MERGE(m->flags44c, MainMod.flags44c, 0x10000000);
    m->arch = MainMod.arch;
    MERGE(m->flags454, MainMod.flags454, 1);
    MERGE(m->flags454, MainMod.flags454, 2);
    m->cpuLevel = MainMod.cpuLevel;
    MERGE(m->flags454, MainMod.flags454, 0x10);
    MERGE(m->flags454, MainMod.flags454, 0x20);
    MERGE(m->flags454, MainMod.flags454, 4);
    m->diag[0] = MainMod.diag[0];
    m->diag[1] = MainMod.diag[1];
    m->diag[2] = MainMod.diag[2];
    MERGE(m->flags444, MainMod.flags444, 8);
    MERGE(m->flags454, MainMod.flags454, 0x40);
    MERGE(m->flags454, MainMod.flags454, 0x80);
    MERGE(m->flags454, MainMod.flags454, 0x100);
    MERGE(m->flags454, MainMod.flags454, 0x200);
}

// 10ba5aa0 ModPutSsr: enter a global symbol in the module tables; when no module is current, once per module.
// Returns the symbol that stays (the first module's L2 symbol).
SSR* __fastcall ModPutSsr(SSR* s)
{
    NOINL
    unsigned key = s->key;
    s->f14 = (void*)key;
    if (Module == 0) {
        int first = 1;
        for (Module = ModListHead; Module != 0; Module = Module->next) {
            Modulename = Module->name;
            if (first) {
                s = ModPutSsr(s);
                first = 0;
            } else {
                SSRMAP* n = ModNewMap(s, key);
                n->v.l2key = s->key;
            }
        }
        return s;
    }
    {
        SSRMAP* n = ModNewMap(s, key);
        SSR* r = ModPutL2Ssr(s);
        n->v.l2key = r->key;
        return r;
    }
}

// 10ba5b30 ModNewMap: a level-1 -> level-2 key map node in _Module.symtab[key & 0x3ff]. regs: key edi
SSRMAP* __fastcall ModNewMap(SSR* s, unsigned long key)
{
    SSRMAP* n = SsrMapFree;
    unsigned b = key & 0x3ff;
    if (n != 0) {
        SsrMapFree = n->next;
        memset(n, 0, sizeof *n);
    } else {
        n = (SSRMAP*)getmem(4, 0xc);
    }
    n->key = key;
    n->next = ((SSRMAP**)Module->symtab)[b];
    ((SSRMAP**)Module->symtab)[b] = n;
    return n;
}

// 10ba5b80 ModPutL2Ssr: merge s into the L2 tables, or give it a fresh L2 key (counting down from LtcgFirstKey)
SSR* __fastcall ModPutL2Ssr(SSR* s)
{
    NOINL
    unsigned long h = ModHashName(s->name);
    SSR* r = ModFindL2Ssr(s, h, 1);
    if (r == 0) {
        unsigned k = --LtcgFirstKey;
        if (k > Key) {
            unsigned* pk = &LtcgFirstKey;
            unsigned b = (((*pk) >> 16) ^ k) & 0x3fff;
            s->key = k;
            s->hashNext = L2Symtab[b];
            L2Symtab[b] = s;
            ModAddSsrInNameSymtab(s, h);
            if (Module == SsrListModule)
                ModAddToSsrList(s);
            return s;
        }
        ICE(0x1ac);
    }
    return r;
}

// 10ba5c10 ModFormatSsrTypeInfo: describe an SSR's FE type in words for warning 0x2e8 (0x80-wchar buffer)
void __fastcall ModFormatSsrTypeInfo(unsigned short* buf, unsigned int n, SSR* s)
{
    wchar_t* p = (wchar_t*)buf;
    int rem = 0x80;
    int size = s->size;
    int used = 0;
    int kind;
    int sk;
    if (s->attr2 & 0x10) {
        used = SsrSnwprintf(p, rem, L"__declspec(align(%u)) ", (unsigned __int64)1 << (s->attr2 & 0xf));
        p += used;
        rem -= used;
    }
    if (s->attr & 0x2000) {
        used += SsrSnwprintf(p, rem, L"__restrict ");
        p = (wchar_t*)buf + used;
        rem = 0x80 - used;
    }
    if (s->attr & 0x80000) {
        SsrSnwprintf(p, rem, L"union (%u bytes)", size);
        return;
    }
    if (s->attr & 0x40000) {
        if (size == 0)
            SsrSnwprintf(p, rem, L"array");
        else
            SsrSnwprintf(p, rem, L"array (%u bytes)", size);
        return;
    }
    kind = s->attr & 0x1f;
    sk = kind;
    if (kind == 1)
        sk = size == 1 ? 0xf : size == 2 ? 0x10 : size == 4 ? 0x12 : size == 8 ? 0x16 : 0x11;
    else if (kind == 2)
        sk = size == 1 ? 0x17 : size == 2 ? 0x18 : size == 4 ? 0x1a : size == 8 ? 0x1e : 0x19;
    switch (sk) {
    case 0:
        SsrSnwprintf(p, rem, L"undefined (%d bytes)", size);
        return;
    case 4:
        used = SsrSnwprintf(p, rem, L"unsigned ");
        p += used;
        rem -= used;
        // fall through
    case 3: case 0xb: case 0xc:
        used = SsrSnwprintf(p, rem, L"pointer");
        if (size != 4)
            SsrSnwprintf(p + used, rem - used, L" (%u bytes)", size);
        return;
    case 5:
        if (size == 4)
            SsrSnwprintf(p, rem, L"float");
        else if (size != 8)
            SsrSnwprintf(p, rem, L"real (%d bytes)", size);
        else
            SsrSnwprintf(p, rem, L"double");
        return;
    case 6:
        SsrSnwprintf(p, rem, L"struct (%d bytes)", size);
        return;
    case 7:
        used = SsrSnwprintf(p, rem, L"void");
        if (size != 0)
            SsrSnwprintf(p + used, rem - used, L" (%d bytes)", size);
        return;
    case 8:
        SsrSnwprintf(p, rem, L"complex (%d bytes)", size);
        return;
    case 9:
        if (size == 1)
            SsrSnwprintf(p, rem, L"bool");
        else
            SsrSnwprintf(p, rem, L"logical (%d bytes)", size);
        return;
    case 10:
        SsrSnwprintf(p, rem, L"real (%d bytes)", size);
        return;
    case 0xd:
        SsrSnwprintf(p, rem, L"packed (%d bytes)", size);
        return;
    case 0xe:
        SsrSnwprintf(p, rem, L"generic");
        return;
    case 0xf:
        SsrSnwprintf(p, rem, L"signed char");
        return;
    case 0x10:
        SsrSnwprintf(p, rem, L"short");
        return;
    case 0x12:
        SsrSnwprintf(p, rem, L"int");
        return;
    case 0x16:
        SsrSnwprintf(p, rem, L"__int64");
        return;
    case 0x17:
        SsrSnwprintf(p, rem, L"unsigned char");
        return;
    case 0x18:
        SsrSnwprintf(p, rem, L"unsigned short");
        return;
    case 0x19: case 0x1b: case 0x1c: case 0x1d:
        SsrSnwprintf(p, rem, L"unsigned integer (%d bytes)", size);
        return;
    case 0x1a:
        SsrSnwprintf(p, rem, L"unsigned int");
        return;
    case 0x1e:
        SsrSnwprintf(p, rem, L"unsigned __int64");
        return;
    default:
        SsrSnwprintf(p, rem, L"signed integer (%d bytes)", size);
        return;
    }
}

// 10ba5ff0 ModFindL2Ssr: look for an L2 symbol of the same name that s merges with. Returns that symbol (s is then
// merged into it, or replaces it) or 0 when s is new. regs: s ecx, hash edx, flag stack
SSR* __fastcall ModFindL2Ssr(SSR* s, unsigned long hash, int flag)
{
    volatile __int64 pad;
    NAMEENT* n;
    SSR* ex;
    (void)pad;
    if (s->name != 0 && ModDontMergeSymbol(s) == 0) {
        for (n = L2NameSymtab[((hash >> 16) ^ hash) % 0x3e81]; n != 0; n = n->next) {
            if (n->hash != hash)
                continue;
            ex = n->ssr;
            if (ModDontMergeSymbol(ex) != 0 || ModSymbolsNotCompatible(s, ex) != 0)
                continue;
            if (strcmp(s->name, ex->name) != 0)
                continue;
            if (s->cls == 4) {
                int keep;
                if (!SA_HASBODY(s) || SA_CLASS(s) != 0xa0) {
                    // a declaration or an import reference
                    if (SA_CLASS(s) == 0x80) {
                        if ((ex->attr & SA_IMPORTTHUNK) && !(s->attr & SA_IMPORT))
                            ex = get_import(ex);
                        if (SA_CLASS(ex) == 0x80 && ModKeepNewRef(s, ex) != 0) {
                            ex = ModReplaceL2Ssr(ex, s, 1);
                            n->ssr = ex;
                            return ex;
                        }
                    }
                    goto merge;
                }
                keep = ModKeepNewDef(s, ex);
                if (keep != 0 && SA_HASBODY(ex) && ex->seg != 0) {
                    SSR* t = s->seg;
                    MscSwapSsrToBeAllocatedSegs(s, ex);
                    s->seg = ex->seg;
                    ex->seg = t;
                }
                if (SA_CLASS(ex) == 0x80 || keep != 0) {
                    if (SA_HASBODY(ex) && !(ex->attr & SA_IMPORTTHUNK) && !(ex->module->flags454 & 0x80))
                        ICE(0x2c3);
                    ex = ModReplaceL2Ssr(ex, s, 1);
                    n->ssr = ex;
                    return ex;
                }
                if ((s->flags & 0x20) && (ex->flags & 0x20) && (FN(s)->flags50 & 0x880) && (FN(ex)->flags50 & 0x880))
                    goto merge;
            } else if (s->cls == 1) {
                int newsz = s->size;
                int oldsz = ex->size;
                int keep;
                unsigned ec;
                if (newsz != 0 && oldsz != 0) {
                    if ((s->attr2 & 0xf) != (ex->attr2 & 0xf) && s->subcls != '&' && ex->subcls != '&') {
                        warning(1, 0x2e6, und_namew(s, 0), s->module->name, ex->module->name,
                                1 << (s->attr2 & 0xf), 1 << (ex->attr2 & 0xf));
                    }
                    if (newsz != oldsz
                        && ((((s->attr & 0x1f) != 6 || (ex->attr & 0x1f) != 6) && (s->attr & 0x1f) != 0 && (ex->attr & 0x1f) != 0)
                            || (s->flags & 0x20) != 0 || (ex->flags & 0x20) != 0)
                        && (newsz <= oldsz || !(s->flags & 0x80000) || (ex->flags & 0x80000) || newsz != oldsz + 4)
                        && (oldsz <= newsz || !(ex->flags & 0x80000) || (s->flags & 0x80000) || oldsz != newsz + 4)) {
                        if ((s->flags & 0x20) == 0 || (ex->flags & 0x20) == 0) {
                            warning(1, 0x2e7, und_namew(s, 0), s->module->name, ex->module->name, newsz, oldsz);
                        } else {
                            DIFFSIZE* d = (DIFFSIZE*)getmem(0x10, 0xc);
                            d->a = s;
                            d->b = ex;
                            d->next = LtcgDifferentSizeSymbolList;
                            LtcgDifferentSizeSymbolList = d;
                        }
                    }
                    if ((s->attr & 0x1f) != 0) {
                        unsigned ea = ex->attr & 0x1f;
                        if (ea != 0
                            && ((s->attr & 0x1f) != ea || ((ex->attr ^ s->attr) & 0x80000) != 0
                                || ((s->attr2 ^ ex->attr2) & 0x10) != 0 || ((ex->attr ^ s->attr) & 0x40000) != 0
                                || ((ex->attr ^ s->attr) & 0x2000) != 0)) {
                            wchar_t bufA[0x80], bufB[0x80];
                            ModFormatSsrTypeInfo(bufA, 0x80, s);
                            ModFormatSsrTypeInfo(bufB, 0x80, ex);
                            warning(1, 0x2e8, und_namew(s, 0), s->module->name, ex->module->name, bufA, bufB);
                        }
                    }
                }
                ec = (s->attr >> 5) & 0xf;
                if (ec != 1 && ec != 3) {
                    // s is a reference
                    if (SA_CLASS(s) == 0x40) {
                        if ((ex->attr & SA_IMPORTTHUNK) && !(s->attr & SA_IMPORT))
                            ex = get_import(ex);
                        if (SA_CLASS(ex) == 0x40 && ModKeepNewRef(s, ex) != 0) {
                            ex = ModReplaceL2Ssr(ex, s, 1);
                            n->ssr = ex;
                            return ex;
                        }
                    }
                    goto merge;
                }
                keep = ModKeepNewDef(s, ex);
                if (keep != 0 && ex->seg != 0) {
                    SSR* t = s->seg;
                    MscSwapSsrToBeAllocatedSegs(s, ex);
                    s->seg = ex->seg;
                    ex->seg = t;
                }
                ec = (ex->attr >> 5) & 0xf;
                if (ec == 2 || (ec == 3 && (SA_CLASS(s) == 0x20 || ex->size < s->size)) || keep != 0) {
                    ex = ModReplaceL2Ssr(ex, s, 1);
                    n->ssr = ex;
                    return ex;
                }
                if (((s->flags & 0x20) && (ex->flags & 0x20)) || SA_CLASS(s) != 0x20 || ec != 1)
                    goto merge;
            } else if (s->cls != 9
                       || (AT8(s, 0x4c) != 7 && AT8(ex, 0x4c) != 7 && AT32(s, 0x53) == AT32(ex, 0x53))) {
                goto merge;
            }
            continue;
        merge:
            s->key = ex->key;
            ModMergeL2Ssr(ex, s);
            if (flag != 0) {
                if (s->module == ex->module) {
                    s->key = 0;
                    SsrFree(s);
                    return ex;
                }
                s->hashNext = L2ReplacedSymtab[s->key & 0x1ff];
                L2ReplacedSymtab[s->key & 0x1ff] = s;
            }
            return ex;
        }
    }
    return 0;
}

// 10ba6630 ModDontMergeSymbol: symbols that never merge (references to imports, static data, ...). regs: s eax
int __fastcall ModDontMergeSymbol(SSR* s)
{
    if (s->name == 0)
        return 1;
    switch (s->cls) {
    case 1:
        if (SA_CLASS(s) == 0x80)
            return 1;
        if ((s->flags & 0x200000) == 0)
            return 0;
        if ((s->flags & 0x1000000) == 0)
            return 0;
        if (AT8(s, 0x57) != 0)
            return 0;
        break;
    case 4:
        if (SA_CLASS(s) != 0x60)
            return 0;
        break;
    case 9:
        switch (*(char*)((char*)s + 0x4d)) {
        case 0: case 0x13: case 0x14: case 0x1a: case 0x1b: case ' ':
            return 1;
        default:
            if ((AT32(s, 0x53) & 0xa00) == 0)
                return 0;
            if (AT8(s, 0x4d) != 4)
                return 0;
        }
        break;
    default:
        return 0;
    }
    return 1;
}

// 10ba66f0 ModSymbolsNotCompatible: 1 when two same-named symbols cannot merge; also marks both with flag 0x2000
// when they are an import/definition pair. regs: a eax, b ecx (14.00)
int __fastcall ModSymbolsNotCompatible(SSR* a, SSR* b)
{
    unsigned char c = a->cls;
    unsigned battr, aattr, imp;
    unsigned aflag;
    if (c != b->cls)
        return 1;
    if (c != 1 && c != 4)
        return 0;
    battr = b->attr;
    aattr = a->attr;
    imp = (battr >> 11) & 1;
    if (((imp != 0 && (aattr & 0x800) == 0) || ((aattr & 0x800) != 0 && imp == 0))
        && ((c == 1 && (aattr & 0x1e0) == 0x40 && (battr & 0x1e0) == 0x40)
            || (c == 4 && (aattr & 0x1e0) == 0x80 && (battr & 0x1e0) == 0x80)))
        goto mark;
    if (c != 1) {
        aflag = a->flags & 0x200000;
        if (aflag == 0 || (aattr & 0x1e0) != 0x80) {
            if ((b->flags & 0x200000) == 0)
                return 0;
        } else if ((b->flags & 0x200000) == 0) {
            if ((battr & 0x1e0) == 0xa0)
                goto mark;
            if ((b->flags & 0x200000) == 0)
                return 0;
        }
        if ((battr & 0x1e0) != 0x80)
            return 0;
        if (aflag == 0x200000)
            return 0;
        if ((aattr & 0x1e0) != 0xa0)
            return 0;
        goto mark;
    }
    aflag = a->flags & 0x200000;
    if (aflag == 0 || (aattr & 0x1e0) != 0x40) {
        if ((b->flags & 0x200000) == 0)
            return 0;
    } else if ((b->flags & 0x200000) == 0) {
        unsigned bc = (battr >> 5) & 0xf;
        if (bc == 1 || bc == 3)
            goto mark;
        if ((b->flags & 0x200000) == 0)
            return 0;
    }
    if ((battr & 0x1e0) != 0x40 || aflag == 0x200000)
        return 0;
    {
        unsigned ac = (aattr >> 5) & 0xf;
        if (ac != 1 && ac != 3)
            return 0;
    }
mark:
    a->flags |= 0x2000;
    b->flags |= 0x2000;
    return 1;
}

// 10ba6880 ModKeepNewRef: should the new reference replace the old one? regs: a eax, b ecx
int __fastcall ModKeepNewRef(SSR* a, SSR* b)
{
    if ((a->flags & 0x200000) != 0 && (b->flags & 0x200000) == 0)
        return 1;
    if (a->cls == 4) {
        unsigned av = a->attr >> 15;
        unsigned bv = b->attr >> 15;
        if ((bv ^ av) & 1)
            return ~av & 1;
    }
    return 0;
}

// 10ba68c0 ModKeepNewDef: should the new definition replace the old one? regs: a eax, b esi
int __fastcall ModKeepNewDef(SSR* a, SSR* b)
{
    unsigned at;
    if ((a->cls == 1 && (at = a->attr, (at & 0x1e0) != 0x40))
        || (a->cls == 4 && (at = a->attr, (at & 0x1e0) == 0xa0))) {
        if (((a->flags & 0x200000) != 0 && (b->flags & 0x200000) == 0)
            || (b->cls == 4 && (AT8(b, 0x39) & 1) != 0 && (at & 0x10000) == 0))
            return 1;
    }
    if ((a->flags & 0x20000) != 0
        && (a->size > b->size || (a->size == b->size && (b->flags & 0x20000) == 0)))
        return 1;
    return 0;
}

// 10ba6940 ModFindL2GlobDefSymByName: the L2 global definition (data class 1/3, function 0xa0) with this name
SSR* __fastcall ModFindL2GlobDefSymByName(char* name)
{
    unsigned long h = ModHashName(name);
    NAMEENT* n;
    for (n = L2NameSymtab[((h >> 16) ^ h) % 0x3e81]; n != 0; n = n->next) {
        if (n->hash == h) {
            SSR* s = n->ssr;
            if (s->name != 0 && strcmp(s->name, name) == 0) {
                if (s->cls == 1) {
                    unsigned c = (s->attr >> 5) & 0xf;
                    if (c == 1 || c == 3)
                        return s;
                } else if (s->cls == 4 && SA_CLASS(s) == 0xa0) {
                    return s;
                }
            }
        }
    }
    return 0;
}

// 10ba69f0 ModReplaceL2Ssr: nw takes old's place in the L2 tables. regs: old ecx, nw edx, flag stack
SSR* __fastcall ModReplaceL2Ssr(SSR* old, SSR* nw, int flag)
{
    SSR** link;
    unsigned imp;
    ModMergeL2Ssr(nw, old);
    imp = (old->attr >> 11) & 1;
    if (imp == 0 || (nw->attr & SA_IMPORT) != 0) {
        if ((old->attr & SA_IMPORT) != 0 && imp == 0 && (nw->attr & SA_IMPORT) != 0)
            remove_import(old);
    } else {
        IMPORTNODE* p = ImportList;
        for (;;) {
            if (p == 0)
                break;
            if (p->twin == old) {
                SSR* imp2 = p->imp;
                if (imp2 != 0) {
                    remove_import(old);
                    if (old->module != nw->module) {
                        char* t = old->name;
                        old->name = nw->name;
                        nw->name = t;
                        ModPatchSegmentName(nw);
                    }
                    ModDeleteSsrInNameSymtab(old);
                    ModReplaceL2Ssr(imp2, nw, 1);
                    ModRemoveFromSsrList(old);
                    old->attr &= ~0x800u;
                    ModDeleteSsrInL2Symtab(old);
                    old->key = 0;
                    SsrFree(old);
                    return nw;
                }
                break;
            }
            p = p->next;
        }
    }
    link = &L2Symtab[((old->key >> 16) ^ old->key) & 0x3fff];
    while (*link != old)
        link = &(*link)->hashNext;
    *link = nw;
    nw->hashNext = old->hashNext;
    nw->key = old->key;
    if (old->module != nw->module) {
        if (flag != 0) {
            char c = old->cls;
            old->hashNext = L2ReplacedSymtab[old->key & 0x1ff];
            L2ReplacedSymtab[old->key & 0x1ff] = old;
            if ((c == 1 || c == 4) && (nw->flags & 0x200000) != 0 && (old->flags & 0x200000) == 0) {
                if (c == 4)
                    old->attr |= 0x200000;
                else
                    old->attr |= 0x800000;
                nw->name = old->name;
            }
        }
        if ((((nw->attr ^ old->attr) & SA_IMPORT) == 0)
            || ((old->module->flags454 & 0x80) != 0 && old->cls == 4)) {
            char* t = old->name;
            old->name = nw->name;
            nw->name = t;
            ModPatchSegmentName(nw);
        }
    } else {
        if (old->module == SsrListModule) {
            SSRLNODE* n;
            for (n = SsrListBuckets[old->key & 0x3f]; n != 0; n = n->next) {
                if (n->ssr == old) {
                    n->ssr = 0;
                    break;
                }
            }
        }
        old->key = 0;
        SsrFree(old);
    }
    if (nw->module == SsrListModule)
        ModAddToSsrList(nw);
    return nw;
}

// 10ba6be0 ModRevertReplacedSymbol: put the symbol s replaced back (undo a merge). regs: s eax
int __fastcall ModRevertReplacedSymbol(SSR* s)
{
    SSR** link = &L2ReplacedSymtab[s->key & 0x1ff];
    SSR* r = *link;
    unsigned long h;
    for (;;) {
        if (r == 0)
            return 0;
        if (r->key == s->key)
            break;
        link = &r->hashNext;
        r = r->hashNext;
    }
    if (((s->cls == 1 && SA_CLASS(s) == 0x20 && SA_CLASS(r) == 0x20)
         || (s->cls == 4 && SA_CLASS(s) == 0xa0 && SA_CLASS(r) == 0xa0))
        && s->seg != 0) {
        SSR* rseg = r->seg;
        if (s->seg != rseg) {
            SEGLIST* p;
            for (p = (SEGLIST*)ATP(s->seg, 0x47); p != 0; p = p->next) {
                if (p->ssr == s) {
                    p->ssr = r;
                    break;
                }
            }
            MscRemoveSsrFromToBeAllocated(r);
        }
        r->seg = s->seg;
        s->seg = rseg;
    }
    *link = r->hashNext;
    ModReplaceL2Ssr(s, r, 0);
    if (r->cls == 1 || r->cls == 4) {
        if (r->cls == 4)
            r->attr &= 0xffdfffff;
        else
            r->attr &= 0xff7fffff;
    }
    if ((r->attr & SA_IMPORT) != 0 && (r->attr & SA_IMPORTTHUNK) == 0) {
        ModDeleteSsrInNameSymtab(s);
        add_import(r);
        h = ModHashName(r->name);
        ModAddSsrInNameSymtab(r, h);
        return 1;
    }
    {
        NAMEENT* n;
        h = ModHashName(r->name);
        for (n = L2NameSymtab[((h >> 16) ^ h) % 0x3e81]; n->ssr != s; n = n->next)
            ;
        n->ssr = r;
    }
    return 1;
}

// 10ba6d30 ModGetReplacedSymbol: the symbol that merging dropped in favour of s (same class, key and name). regs: s edi
SSR* __fastcall ModGetReplacedSymbol(SSR* s)
{
    unsigned char c = s->cls;
    SSR* p;
    if (c == 1) {
        if (SA_CLASS(s) == 0x80)
            return 0;
    } else if (c == 4 && SA_CLASS(s) == 0x60) {
        return 0;
    }
    for (p = L2ReplacedSymtab[s->key & 0x1ff]; p != 0; p = p->hashNext) {
        if (p->cls == c && p->key == s->key && strcmp(p->name, s->name) == 0)
            return p;
    }
    return 0;
}

// 10ba6dd0 ModDeleteSsrInNameSymtab: unlink s from _L2NameSymtab and free the node. regs: s esi
NOINL
void __fastcall ModDeleteSsrInNameSymtab(SSR* s)
{
    unsigned long h = ModHashName(s->name);
    NAMEENT** link = &L2NameSymtab[((h >> 16) ^ h) % 0x3e81];
    NAMEENT* n = *link;
    if (n != 0) {
        do {
            if (n->ssr == s) {
                *link = n->next;
                n->next = NameEntFree;
                NameEntFree = n;
                break;
            }
            link = &n->next;
            n = n->next;
        } while (n != 0);
    }
}

// 10ba6e20 ModAddSsrInNameSymtab: enter s in _L2NameSymtab under `hash`. regs: hash eax, s stack
void __fastcall ModAddSsrInNameSymtab(SSR* s, unsigned long hash)
{
    NAMEENT* n = NameEntFree;
    unsigned b;
    if (n != 0) {
        NameEntFree = n->next;
        memset(n, 0, sizeof *n);
    } else {
        n = (NAMEENT*)getmem(4, 0xc);
    }
    n->ssr = s;
    n->hash = hash;
    b = ((hash >> 16) ^ hash) % 0x3e81;
    n->next = L2NameSymtab[b];
   L2NameSymtab[b] = n;
}

// 10ba6e80 ModResetReplacedSymtab: free the replaced symbols (those with the keep flag go on KeptReplacedList)
void __fastcall ModResetReplacedSymtab(void)
{
    int i;
    for (i = 0; i < 0x200; i++) {
        SSR* p = L2ReplacedSymtab[i];
        L2ReplacedSymtab[i] = 0;
        while (p != 0) {
            SSR* next = p->hashNext;
            unsigned keep;
            p->key = 0;
            if (p->cls == 1) {
                keep = p->attr >> 0x17;
            } else if (p->cls == 4) {
                keep = p->attr >> 0x15;
            } else {
                keep = 0;
            }
            if ((keep & 1) == 0) {
                SsrFree(p);
            } else {
                KEPTNODE* k = (KEPTNODE*)getmem(4, 8);
                k->next = KeptReplacedList;
                k->ssr = p;
                KeptReplacedList = k;
            }
            p = next;
        }
    }
}

// 10ba6f10 ModDeleteSsrInL2Symtab: drop s from its module's level-1 map and from _L2Symtab
void __fastcall ModDeleteSsrInL2Symtab(SSR* s)
{
    SSR** link;
    SSR* p;
    if (SsrListModule != 0) {
        SSRMAP** l1 = &((SSRMAP**)s->module->symtab)[(unsigned)(size_t)s->f14 & 0x3ff];
        SSRMAP* n;
        for (n = *l1; n != 0; l1 = &n->next, n = n->next) {
            if (n->v.l2key == s->key) {
                *l1 = n->next;
                n->next = SsrMapFree;
                SsrMapFree = n;
                break;
            }
        }
    }
    link = &L2Symtab[((s->key >> 16) ^ s->key) & 0x3fff];
    p = *link;
    while (p != 0) {
        if (p == s) {
            *link = s->hashNext;
            return;
        }
        link = &p->hashNext;
        p = p->hashNext;
    }
}

// 10ba6f90 ModMergeL2Ssr: fold src's attributes into dst (the symbol that stays). regs: dst esi, src stack
void __fastcall ModMergeL2Ssr(SSR* dst, SSR* src)
{
    if ((src->flags & 0x2000) != 0)
        dst->flags |= 0x2000;    if (dst->cls == 1) {
        unsigned short sum;
        if ((src->attr & 0x1000) != 0)
            dst->attr |= 0x1000;
        sum = AT16(src, 0x58) + AT16(dst, 0x58);          // reference count, saturating
        if (sum < AT16(dst, 0x58) || sum < AT16(src, 0x58))
            AT16(dst, 0x58) = 0xffff;
        else
            AT16(dst, 0x58) = sum;
    } else if (dst->cls == 9 && AT8(src, 0x4d) == 0x1d) {
        AT8(dst, 0x4d) = 0x1d;
    }
    if ((src->flags & 0x2000000) != 0 && dst->module != src->module)
        ModAddCorSig(src);
    if (src->cls == 4) {
        COREXT* ex = (COREXT*)ATP(src, 0x4c);
        SSR* o;
        if ((AT8(src, 0x39) & 1) != 0 && (o = ex->owner) != 0) {
            ((COREXT*)ATP(o, 0x4c))->owner = dst;
            if (SA_HASBODY(o) && ATP(o, 0x94) == src)
                ATP(o, 0x94) = dst;
            if (ATP(dst, 0x4c) == 0) {
                COREXT* e2 = (COREXT*)getmem(4, 0x1d);
                ATP(dst, 0x4c) = e2;
                e2->owner = o;
            }
        }
        ex = (COREXT*)ATP(src, 0x4c);
        if (ex != 0 && ex->owner != 0 && (o = *(SSR* volatile*)ex) != 0) {
            if (ATP(o, 0x4c) == 0)
                ATP(o, 0x4c) = getmem(4, 0x1d);
            ((COREXT*)ATP(o, 0x4c))->owner = dst;
        }
    }
}
// 10ba7080 ModSymLook: the L2 symbol of level-1 key `key` in module m. regs: key eax, m ecx
SSR* __fastcall ModSymLook(unsigned long key, MODULE* m)
{
    SSRMAP** tab;
    SSRMAP* n;
    SSR* p = 0;
    unsigned l2;
    if (m == 0)
        return 0;
    tab = (SSRMAP**)m->symtab;
    for (n = tab[key & 0x3ff]; n != 0; n = n->next) {
        if ((n->key & 0x7fffffff) == key)
            break;
    }
    if (!n)
        return 0;
    if (n->key & 0x80000000u)
        return n->v.ssr;
    l2 = n->v.l2key;
    p = L2Symtab[((l2 >> 16) ^ l2) & 0x3fff];
    for (; p != 0; p = p->hashNext) {
        if (p->key == l2)
            break;
    }
    if (p == 0)
        p = 0;
    if (LtcgFlag194b0 != 0) {
        n->key |= 0x80000000;
        n->v.ssr = p;
    }
    return p;
}

// 10ba7110 ModGetL2KeyFromL1Key. regs: key ecx, m eax
unsigned long __fastcall ModGetL2KeyFromL1Key(unsigned long key, MODULE* m)
{
    SSRMAP* n;
    if (m == 0)
        return 0;
    for (n = ((SSRMAP**)m->symtab)[key & 0x3ff]; n != 0; n = n->next) {
        if ((n->key & 0x7fffffff) == key) {
            unsigned long v = n->v.l2key;
            if ((n->key & 0x80000000) != 0)
                v = n->v.ssr->key;
            return v;
        }
    }
    return 0;
}

// 10ba7160 ModGetL1KeyFromL2Key: reverse lookup in _Module's map. regs: key edi
unsigned long __fastcall ModGetL1KeyFromL2Key(unsigned long key)
{
    SSRMAP** tab = (SSRMAP**)Module->symtab;
    int i;
    for (i = 0; i < 0x400; i++, tab++) {
        SSRMAP* n;
        for (n = *tab; n != 0; n = n->next) {
            unsigned long v = n->v.l2key;
            if ((n->key & 0x80000000) != 0)
                v = n->v.ssr->key;
            if (v == key)
                return n->key & 0x7fffffff;
        }
    }
    return 0;
}

// 10ba71b0 ModL2SymLook: the L2 symbol with this key
SSR* __fastcall ModL2SymLook(unsigned long key)
{
    SSR* p = L2Symtab[((key >> 16) ^ key) & 0x3fff];
    for (; p != 0; p = p->hashNext) {
        if (p->key == key)
            return p;
    }
    return 0;
}

// 10ba71e0 ModWalkL2SymsWithContext: call fn(ctx, sym) for every L2 symbol with _Module set to the symbol's module.
// regs: ctx eax, fn ebx
__declspec(noinline) void __fastcall ModWalkL2SymsWithContext(void (__fastcall* fn)(void*, SSR*), void* ctx)
{
    MODULE* save = Module;
    int i;
    for (i = 0; i < 0x4000; i++) {
        SSR* p;
        for (p = L2Symtab[i]; p != 0; p = p->hashNext) {
            Module = p->module;
            fn(ctx, p);
        }
    }
    Module = save;
}

// 10ba7230 ModRemoveFromToBeEmitted: unlink s from its module's to-be-emitted list
int __fastcall ModRemoveFromToBeEmitted(SSR* s)
{
    MODULE* m = s->module;
    MODEMIT* p = (MODEMIT*)ATP(m, MODOFF_EMITHEAD);
    MODEMIT* next;
    if (p == 0)
        return 0;
    if (p->ssr == s) {
        next = p->next;
        ATP(m, MODOFF_EMITHEAD) = next;
        if (next == 0) {
            ATP(m, MODOFF_EMITTAIL) = 0;
            return 1;
        }
    } else {
        MODEMIT* cur;
        while (p->next != 0 && p->next->ssr != s)
            p = p->next;
        next = p->next;
        if (next == 0)
            return 0;
        cur = next->next;
        p->next = cur;
        if (cur == 0)
            ATP(m, MODOFF_EMITTAIL) = p;
    }
    return 1;
}

// 10ba7290 ModHashFileName: hash of a wide file name (0 for none)
unsigned long __fastcall ModHashFileName(unsigned short* name)
{
    unsigned long h = 0;
    unsigned short c, first;
    if (name == 0)
        return h;
    c = *name;
    first = c;
    if (c != 0) {
        do {
            name++;
            h = (unsigned short)c ^ ((h >> 14) & 0x3fe00) ^ (h << 9);
            c = *name;
        } while (c != 0);
        if (h != 0)
            return h;
    }
    return (unsigned short)first;
}

// 10ba72d0 ModHashName: hash of a symbol name (0 for none)
unsigned long __fastcall ModHashName(char const* name)
{
    unsigned long h = 0;
    char c, first;
    if (name == 0)
        return h;
    c = *name;
    first = c;
    if (c != 0) {
        do {
            name++;
            h = (int)c ^ ((h >> 14) & 0x3fe00) ^ (h << 9);
            c = *name;
        } while (c != 0);
        if (h != 0)
            return h;
    }
    return (int)first;
}

// 10ba7310 ModGetPchData: the mapped PCH IL stream of module m. regs: m eax
ILMAP* __fastcall ModGetPchData(MODULE* m)
{
    PCHFILELIST* pch = (PCHFILELIST*)m->pch;
    MODULE* owner = pch->owner;
    if (owner != 0) {
        OBJMAPLIST* obj = (OBJMAPLIST*)owner->ltcgObj;
        FILEMAPLIST* file = (FILEMAPLIST*)owner->ltcgFile;
        MODULE* save = Module;
        ILMAP* map;
        Module = owner;
        map = ModGetILMap(&owner->il[6], file, obj, 7);
        Module = save;
        return map;
    }
    if (pch->map.base != 0)
        return &pch->map;
    return ModMapPch(pch);
}

// 10ba7370 ModPchMatches: does PCH p carry this 8-byte signature (both absent also matches). regs: p eax, id ecx
int __fastcall ModPchMatches(PCHFILELIST* p, unsigned char* id)
{
    if ((id == 0) != (p->id == 0))
        return 0;
    if (id == 0)
        return 1;
    return memcmp(p->id, id, 8) == 0;
}

// 10ba7430 ModPchAdjustPath: apply the -pchmap table to the PCH name
void __fastcall ModPchAdjustPath(PCHFILELIST* p)
{
    wchar_t cur[260];
    wchar_t tmp[260];
    if (p->owner == 0 && p->name == p->path) {
        PCHMAPENT* e;
        wcscpy_s(cur, 0x104, p->name);
        for (e = PchMap; e != 0; e = e->next) {
            if (_wcsicmp(e->from, cur) == 0) {
                int n;
                void* copy;
                if (wcslen(e->to) < 0x104) {
                    wcscpy_s(tmp, 0x104, e->to);
                    n = (wcslen(tmp) + 1) * 2;
                    copy = p2malloc(n);
                    memcpy(copy, tmp, n);
                    p->path = (wchar_t*)copy;
                    break;
                }
                ICE(0x900);
            }
        }
    }
}

// 10ba7550 ModMapPch: map the PCH file (LTCG: LtcgMapFile, else ilmap_open) and return its ILMAP
ILMAP* __fastcall ModMapPch(PCHFILELIST* p)
{
    ModPchAdjustPath(p);
    if (Ltcg != 0) {
        void* v = LtcgMapFile((unsigned short*)p->path, (unsigned*)&p->map.aux, 1);
        p->map.base = (u8*)v;
        p->map.cur = (u8*)v;
        if (v != 0)
            return &p->map;
        GetLastError();
        ilmap_error((unsigned short*)p->path, GetLastError());
    }
    ilmap_open(L"", (unsigned short*)p->path, &p->map);
    return &p->map;
}

// 10ba75b0 ModOpenPch: find or create the PCH record for `name` with signature `id` and attach it to _Module
void __fastcall ModOpenPch(unsigned short* name, char* id)
{
    PCHFILELIST* p;
    size_t len;
    void* copy;
    for (p = PchList; p != 0; p = p->next) {
        if (wcscmp((wchar_t*)name, p->name) == 0 && ModPchMatches(p, (unsigned char*)id) != 0) {
            MODULE* m = Module;
            m->pch = p;
            if ((m->flags444 & 0x40) == 0)
                return;
            if (p->owner == 0) {
                p->owner = m;
                return;
            }
            warning(1, 0x2d7, name, m->objName, p->owner->objName);
            return;
        }
    }
    p = (PCHFILELIST*)malloc(0x24);
    if (p == 0)
        fatal(2);
    len = (wcslen((wchar_t*)name) + 1) * 2;
    copy = p2malloc(len);
    memcpy(copy, name, len);
    p->name = (wchar_t*)copy;
    p->path = (wchar_t*)copy;
    p->next = 0;
    p->owner = 0;
    p->id = 0;
    p->f18 = 0;
    p->map.cur = 0;
    p->map.base = 0;
    p->map.aux = 0;
    Module->pch = p;
    if (Ltcg == 0) {
        void* v;
        ModPchAdjustPath(p);
        if (Ltcg != 0) {
            v = LtcgMapFile((unsigned short*)p->path, (unsigned*)&p->map.aux, 1);
            p->map.base = (u8*)v;
            p->map.cur = (u8*)v;
            if (v == 0)
                ilmap_error(p->path, GetLastError());
        } else {
            ilmap_open(L"", (unsigned short*)p->path, &p->map);
        }
    }
    if ((Module->flags444 & 0x40) != 0)
        p->owner = Module;
    if (id != 0) {
        p->id = (unsigned char*)malloc(8);
        if (p->id == 0)
            fatal(2);
        memcpy_s(p->id, 8, id, 8);
    }
    p->next = PchList;
    PchList = p;
}

// 10ba7790 ModCheckPchTimestamp: the signature stored in the PCH IL must equal the one the module recorded
void __fastcall ModCheckPchTimestamp(MODULE* m)
{
    MODULE* mm = Module;
    PCHFILELIST* pch = (PCHFILELIST*)mm->pch;
    u8** savedPtr = PIlPtr;
    ILMAP* map;
    unsigned char sig[8];
    u8* p;
    int i;
    map = ModGetPchData(mm);
    p = map->base + AT32(mm, MODOFF_PCHOFF);
    map->cur = p;
    for (i = 0; i < 8; i++)
        sig[i] = *map->cur++;
    PIlPtr = savedPtr;
    if (memcmp((char*)mm + MODOFF_PCHSIG, sig, 8) != 0)
        fatal(0x17e, pch->name, mm->objName);
}

// 10ba78e0 ModEnumerateExternalFilenames: the external files this compile depends on (PCHs, the pogo database, the
// metadata symbol store, comment-lib type 0xd), as records { dword kind; wchar name[] } written to buf; with
// buf == 0 only the size in wchars is returned. kind 0 pch, 1 pogo, 2 symbol store, 3 comment.
unsigned long __fastcall ModEnumerateExternalFilenames(unsigned short* buf, unsigned int size)
{
    PCHFILELIST* p;
    COMMENT* c = Comment_list;
    unsigned* rec = (unsigned*)buf;
    unsigned long total = 0;
    for (p = PchList; p != 0; p = p->next) {
        if (rec != 0) {
            *rec = 0;
            rec++;
            size -= 2;
            wcscpy_s((wchar_t*)rec, size, p->name);
            rec = (unsigned*)((char*)rec + wcslen(p->name) * 2 + 2);
            size += -1 - wcslen(p->name);
        } else {
            total += wcslen(p->name) + 3;
        }
    }
    if (PogoMasterFlag == 2) {
        if (rec != 0) {
            *rec = 1;
            size -= 2;
            rec++;
            wcscpy_s((wchar_t*)rec, size, PogoFilename);
            rec = (unsigned*)((char*)rec + wcslen(PogoFilename) * 2 + 2);
        } else {
            total += wcslen(PogoFilename) + 3;
        }
    }
    if (Module != 0) {
        int len;
        unsigned short* out = rec != 0 ? (unsigned short*)(rec + 1) : 0;
        if (IMetaGetSymbolStoreFileName(out, &len, (char*)Module + MODOFF_METASCOPE) != 0) {
            if (rec != 0) {
                *rec = 2;
                rec = (unsigned*)((char*)rec + len * 2 + 4);
            } else {
                total += len + 2;
            }
        }
    }
    for (; c != 0; c = c->next) {
        if (c->kind == 0xd) {
            int n = (int)strlen(c->text);
            if (rec != 0) {
                *rec = 3;
                rec++;
                MultiByteToWideChar(0xfde9, 0, c->text, -1, (unsigned short*)rec, n + 1);
                rec = (unsigned*)((char*)rec + n * 2 + 2);
            } else {
                total += n + 3;
            }
        }
    }
    return total;
}

// 10ba7ac0 ModReleasePchs: unmap and free the PCH records; under LTCG also trim _FileMapList
void __fastcall ModReleasePchs(void)
{
    FILEMAPLIST* last = 0;
    PCHFILELIST* p = PchList;
    FILEMAPLIST* e;
    while (p != 0) {
        PCHFILELIST* next;
        if (Ltcg == 0) {
            if (p->map.aux != 0)
                UnmapViewOfFile(p->map.base);
            p->map.cur = 0;
            p->map.base = 0;
            p->map.aux = 0;
        }
        next = p->next;
        free(p->name);
        if (p->path != 0 && p->path != p->name)
            free(p->path);
        free(p);
        p = next;
    }
    if (Ltcg != 0) {
        void (__cdecl *ff)(void*) = free;
        e = FileMapList;
        if (e != 0) {
            FILEMAPLIST* next;
            do {
                FILEMAPLIST* head;
                next = e->next;
                if ((e->idflags & 0x1000000) == 0) {
                    e->prev = last;
                    e->next = 0;
                    head = e;
                    if (last != 0) {
                        last->next = e;
                        head = FileMapList;
                    }
                } else {
                    if (e->mapped != 0) {
                        unsigned sz;
                        UnmapViewOfFile(e->mapped);
                        sz = e->size;
                        if (sz % AllocationGranularity != 0)
                            sz = (AllocationGranularity - sz % AllocationGranularity) + sz;
                        mappedILSize -= sz;
                        e->mapped = 0;
                    }
                    ff(e->name);
                    ff(e);
                    head = FileMapList;
                    e = last;
                }
                last = e;
                FileMapList = head;
                e = next;
            } while (next != 0);
            if (last != 0) {
                PchList = 0;
                FileMapListEnd = last;
                return;
            }
        }
        FileMapListEnd = 0;
        FileMapList = 0;
    }
    PchList = 0;
}

// 10ba7bf0 ModTransitiveReferenceClosure: from the entry points mark every symbol they reach as referenced
void __fastcall ModTransitiveReferenceClosure(void)
{
    SSRREFS* r;
    SSR* s;
    SSR** b;
    for (r = InitRefList; r != 0; r = r->next) {
        if ((r->owner->flags & 0x60) != 0x20)
            ModMarkSymKeyListAsReferenced(r->refs);
    }
    ModForeachSsr(Module);
    while ((s = ModForeachSsr(0)) != 0) {
        if (s->cls != 4)
            continue;
        if (SA_HASBODY(s) && (FN(s)->flags50 & SF_REFD) != 0) {
            ModMarkExtEntryReferenced(s, 0);
        } else if ((s->attr & SA_WEAK) != 0 && (s->fl32 & 4) != 0) {
            ModMarkWeakEntryReferenced(s, 1);
        }
    }
    {
        int bi;
        for (bi = 0; bi < 0x200; bi++) {
            b = &L2ReplacedSymtab[bi];
            for (s = *b; s != 0; s = s->hashNext) {
                if (s->module != Module || s->cls != 4)
                    continue;
                if (SA_HASBODY(s) && (FN(s)->flags50 & SF_REFD) != 0) {
                    ModMarkExtEntryReferenced(s, 1);
                } else if ((s->attr & SA_WEAK) != 0 && (s->fl32 & 4) != 0) {
                    ModMarkWeakEntryReferenced(s, 1);
                }
            }
        }
    }
    if (InitRefList != 0) {
        SSRREFS* head = InitRefList;
        SSRREFS* tail;
        r = InitRefList;
        while (r != 0) {
            SSRREFN* refs = r->refs;
            SSRREFN* k = refs;
            SSRREFN* kt;
            SSRREFN* old = SymKeyFreeList;
            do {
                kt = k;
                k = k->next;
            } while (k != 0);
            kt->next = old;
            SymKeyFreeList = refs;
            r = r->next;
        }
        {
            SSRREFS* p = head;
            do {
                tail = p;
                p = p->next;
            } while (p != 0);
        }
        tail->next = InitRefFreeList;
        InitRefFreeList = head;
        InitRefList = 0;
    }
}

// 10ba7d50 ModCheckReplacedSymtabReferences: s was referenced n times; count it and mark it (or its replacement)
// regs: s ecx, n dx
void __fastcall ModCheckReplacedSymtabReferences(SSR* s, unsigned short n)
{
    SSR* t = s;
    char c = t->cls;
    if (c == 1) {
        unsigned short sum = AT16(t, 0x58) + n;
        if (sum < AT16(t, 0x58) || sum < n)
            AT16(t, 0x58) = 0xffff;
        else
            AT16(t, 0x58) = sum;
    }
    if (t->module == Module || ((c != 1 || (t->flags & 0x20) == 0) && c != 4)) {
        if ((t->fl32 & 4) == 0 && t->module == Module)
            ModMarkSymAsReferenced(t, 0);
    } else {
        SSR* r = ModGetReplacedSymbol(t);
        if (r != 0) {
            c = r->cls;
            if (c == 4) {
                if (SA_CLASS(r) == 0xa0 && SA_HASBODY(r) && (FN(r)->flags50 & SF_REFD) == 0)
                    goto mark;
                if ((r->attr & SA_WEAK) != 0 && (r->fl32 & 4) == 0)
                    goto mark;
            } else if (c == 1 && SA_CLASS(r) == 0x20 && (r->flags & 0x40) == 0) {
            mark:
                r->fl32 |= 1;
                ModMarkSymAsReferenced(r, 0);
            }
        }
    }
}

// 10ba7e50 ModMarkExtEntryReferenced: mark what the function entry s calls / owns as referenced. regs: s ecx, x edx
void __fastcall ModMarkExtEntryReferenced(SSR* s, int x)
{
    CGNODE* cg;
    ModuleGeneratesCode = 1;
    if (ATP(s, 0x4c) != 0) {
        SSR* t = (SSR*)ATP(s, 0x94);
        if (t != 0 && t->module == Module && ModMarkSymAsReferenced(t, 0) != 0)
            ModAddNotReadyList(t);
        t = (SSR*)ATP(s, 0x98);
        if (t != 0 && t->module == Module && ModMarkSymAsReferenced(t, 0) != 0)
            ModAddNotReadyList(t);
    }
    if (SA_HASBODY(s))
        ModMarkSubsidiariesAsReferenced(s);
    cg = FN(s)->cg;
    if (cg != 0 && ((s->attr & SA_IMPORT) == 0 || InlCanInlineDllImport(s, 0) != 0)) {
        CGCALL* e = cg->rawCalls;
        for (;;) {
            SSR* t;
            if (e == 0)
                break;
            if ((e->flags & 1) == 0) {
                MODULE* m = s->module;
                unsigned key = (unsigned)(size_t)e->keyOrSym;
                t = symlookglobal(key, m);
                if (t == 0) {
                    if (Ltcg == 0 || (key != 0 && (Entry == 0 || Entry->module == m)))
                        t = symlooklocal(key, 0, m);
                }
            } else {
                t = (SSR*)e->keyOrSym;
            }
            if (t != 0) {
                int r = ModUpdateSsrFromCall(s, t);
                ModCheckReplacedSymtabReferences(t, e->count);
                if (r != 0)
                    ModMarkSubsidiariesAsReferenced(t);
            }
            e = e->next;
        }
    }
}

// 10ba7f80 ModUpdateSsrFromCall: a call from function a to function b whose inlined/forwarded copy is in the LTCG
// symbol (0x200000 flag): refresh the descriptor symbols. regs: a ecx, b ebx
int __fastcall ModUpdateSsrFromCall(SSR* a, SSR* b)
{
    SSR* ext;
    unsigned extRef;
    unsigned oldb;
    SSR* formal;
    if (b->cls != 4 || !SA_HASBODY(b) || a->cls != 4 || !SA_HASBODY(a) || (a->attr & 0x10000) != 0
        || (a->flags & 0x200000) != 0 || (b->flags & 0x200000) == 0)
        return 0;
    if (ATP(b, 0x4c) == 0) {
        ext = 0;
    } else {
        ext = ((COREXT*)ATP(b, 0x4c))->owner;
    }
    if (ext != 0 && SA_HASBODY(ext))
        extRef = FN(ext)->flags50 & SF_REFD;
    else
        extRef = 0;
    oldb = FN(b)->flags50;
    formal = CiGetFormalDescrSym(b, 0);
    if ((b->attr & SA_WEAK) != 0) {
        unsigned key = FN(b)->flags50;
        MODULE* m = formal->module;
        SSR* t;
        AT32(formal, 0x3f) = key;
        t = symlookglobal(key, m);
        if (t == 0) {
            if (Ltcg == 0 || (key != 0 && (Entry == 0 || Entry->module == m)))
                t = symlooklocal(key, 0, m);
            else
                t = 0;
        }
        WvmLoGetFuncDescrSym(t, 0);
    }
    if (SA_HASBODY(b) && (b->flags & 0xc) != 0xc && (formal->attr & 0x10000) != 0
        && (AT8(formal, 0x8e) & 0x80) != 0 && ATP(formal, 0x9c) == 0)
        WvmMdMakeUnmanagedThunkNativeEntry(formal);
    if ((oldb & SF_REFD) == 0)
        FN(b)->flags50 &= ~SF_REFD;
    if (ext != 0 && SA_HASBODY(ext) && extRef == 0)
        FN(ext)->flags50 &= ~SF_REFD;
    return 1;
}

// 10ba80f0 ModMarkSubsidiariesAsReferenced: the owner / thunk symbols hanging off s's managed extension
void __fastcall ModMarkSubsidiariesAsReferenced(SSR* s)
{
    COREXT* ex = (COREXT*)ATP(s, 0x4c);
    if (ex != 0) {
        SSR* t = ex->other;
        SSR* o;
        if (t != 0 && t->module == Module) {
            if (ModMarkSymAsReferenced(t, 0) != 0)
                ModAddNotReadyList(ex->other);
        }
        o = ex->owner;
        if (o != 0) {
            if (o->module == Module) {
                if (ModMarkSymAsReferenced(o, 0) != 0)
                    ModAddNotReadyList(o);
            }
            if (SA_HASBODY(o)) {
                t = (SSR*)ATP(o, 0x94);
                if (t != 0 && t->module == Module && ModMarkSymAsReferenced(o, 0) != 0)
                    ModAddNotReadyList(t);
                t = (SSR*)ATP(o, 0x98);
                if (t != 0 && t->module == Module && ModMarkSymAsReferenced(o, 0) != 0)
                    ModAddNotReadyList(t);
                t = (SSR*)ATP(o, 0x9c);
                if (t != 0 && t->module == Module && ModMarkSymAsReferenced(o, 0) != 0)
                    ModAddNotReadyList(t);
            }
        }
    }
}

// 10ba81e0 ModMarkSymAsReferenced: mark s referenced; 1 when it was newly marked. regs: s eax
int __fastcall ModMarkSymAsReferenced(SSR* s, int x)
{
    if (s->cls == 4) {
        unsigned attr = s->attr;
        int ret = 0;
        if ((attr & SA_WEAK) == 0 || (s->fl32 & 4) != 0) {
            if ((attr & 0x1e0) == 0x80) {
                SSR* ext = 0;
                if (ATP(s, 0x4c) != 0)
                    ext = ((COREXT*)ATP(s, 0x4c))->owner;
                to_be_emitted_aux(s, 1);
                ret = 1;
                if (ext != 0 && SA_HASBODY(ext) && (ext->attr & 0x10000) == 0 && (s->attr & 0x40000) != 0)
                    s = ext;
            }
        } else {
            ModMarkWeakEntryReferenced(s, 1);
            ret = 1;
        }
        if (!SA_HASBODY(s))
            return ret;
        if ((FN(s)->flags50 & SF_REFD) != 0)
            return ret;
        to_be_emitted_aux(s, 1);
        if ((s->attr & SA_IMPORT) == 0 || (s->attr & SA_IMPORTTHUNK) != 0)
            FN(s)->flags50 |= SF_REFD;
        ModMarkExtEntryReferenced(s, 0);
    } else if (s->cls == 1) {
        unsigned f = s->flags;
        if ((f & 0x20) == 0 || (f & 0x40) != 0) {
            if ((s->attr & 0x1e0) != 0x40)
                return 0;
            to_be_emitted_aux(s, 1);
            return 1;
        }
        f |= 0x40;
        s->flags = f;
        if ((char)f < 0 && InitRefList != 0) {
            SSRREFS* r;
            for (r = InitRefList; r != 0; r = r->next) {
                if (r->owner == s) {
                    ModMarkSymKeyListAsReferenced(r->refs);
                    return 1;
                }
            }
            return 1;
        }
    }
    return 1;
}

// 10ba8320 ModMarkWeakEntryReferenced: a weak entry s: emit it, find the entry it forwards to (key at +0x50) and mark
// that one referenced. regs: s eax
#pragma optimize("y", off)
void __fastcall ModMarkWeakEntryReferenced(SSR* s, int doRefs)
{
    MODULE* m;
    unsigned key;
    SSR* t;
    to_be_emitted_aux(s, 1);
    m = s->module;
    key = FN(s)->flags50;                 // +0x50: the key of the symbol this weak entry resolves to
    t = symlookglobal(key, m);
    if (t == 0) {
        if (Ltcg == 0 || (key != 0 && (Entry == 0 || Entry->module == m)))
            t = symlooklocal(key, 0, m);
        else
            t = 0;
    }
    to_be_emitted_aux(t, 1);
    FN(t)->flags50 |= SF_REFD;
    if (doRefs != 0) {
        if (t->module == Module) {
            ModMarkExtEntryReferenced(t, 0);
            return;
        }
        ModCheckReplacedSymtabReferences(t, 1);
    }
}
#pragma optimize("y", on)

// 10ba83b0 ModMarkSymKeyListAsReferenced: resolve each key of the list to a symbol and count a reference. regs: list eax
void __fastcall ModMarkSymKeyListAsReferenced(SSRREFN* list)
{
    MODULE* m = Module;
    for (; list != 0; list = list->next) {
        unsigned key = list->key;
        SSR* found = 0;
        SSR* p;
        int tryLocal = 0;
        if (Ltcg == 0) {
            for (p = Symtab0[key & 0x3ff]; p != 0; p = p->hashNext) {
                if (p->key == key) {
                    found = p;
                    break;
                }
            }
            if (found == 0)
                tryLocal = 1;
        } else if (key == 0) {
            tryLocal = (Ltcg == 0);
        } else {
            if (key < LtcgFirstKey) {
                found = ModSymLook(key, m);
            } else {
                for (p = L2Symtab[((key >> 16) ^ key) & 0x3fff]; p != 0; p = p->hashNext) {
                    if (p->key == key) {
                        found = p;
                        break;
                    }
                }
            }
            if (found == 0 && (Entry == 0 || Entry->module == m))
                tryLocal = 1;
        }
        if (found == 0 && tryLocal && Symtab != 0) {
            for (p = Symtab[key & 0x3ff]; p != 0; p = p->hashNext) {
                if (p->key == key) {
                    if (p->cls == '!')
                        found = symlook(AT32(p, 0x33), m);
                    else
                        found = p;
                    break;
                }
            }
            m = Module;
        }
        if (found != 0) {
            if (found->cls == 4 && SA_CLASS(found) == 0x80 && (char)m->flags454 < 0
                && ((m->flags454 & 0x40) != 0 || (found->attr & 0x90000) == 0)) {
                SSR* d = WvmLoGetFuncDescrSym(found, 0);
                ModCheckReplacedSymtabReferences(d, 1);
            }
            ModCheckReplacedSymtabReferences(found, 1);
            m = Module;
        }
    }
}

// 10ba8530 ModRemoveFromEeList: unlink a function from the _Eentry_list. regs: f eax
__declspec(noinline) void __fastcall ModRemoveFromEeList(SSR_FUNC* f)
{
    if (f->entryPprev == 0) {
        f->entryPprev = 0;
        f->entryNext = 0;
    } else {
        *f->entryPprev = f->entryNext;
        if (f->entryNext != 0)
            f->entryNext->entryPprev = f->entryPprev;
        f->entryPprev = 0;
        f->entryNext = 0;
    }
}

// 10ba8580 ModResetSsrList: give the listed symbols private copies of their names, run the not-ready list, clear
void __fastcall ModResetSsrList(void)
{
    int i;
    for (i = 0; i < 0x40; i++) {
        SSRLNODE* n;
        for (n = SsrListBuckets[i]; n != 0; n = n->next) {
            if (n->ssr != 0 && n->ssr->name != 0 && ModGetReplacedSymbol(n->ssr) == 0) {
                char* name = n->ssr->name;
                int len = (int)strlen(name) + 1;
                char* copy = (char*)getmem(4, len);
                memcpy(copy, name, len);
                n->ssr->name = copy;
                ModPatchSegmentName(n->ssr);
            }
        }
    }
    ModProcessNotReadyList();
    memset(SsrListBuckets, 0, sizeof(SsrListBuckets));
    SsrListModule = Module;
}

// 10ba8630 ModAddToSsrList: record a function or data symbol of the module being listed. regs: s esi
void __fastcall ModAddToSsrList(SSR* s)
{
    unsigned b;
    if (s->module == SsrListModule && (s->cls == 4 || s->cls == 1)) {
        SSRLNODE* n = SsrLNodeFree;
        if (n != 0) {
            SsrLNodeFree = n->next;
            n->next = 0;
            n->ssr = 0;
        } else {
            n = (SSRLNODE*)getmem(0x10, 8);
        }
        n->ssr = s;
        b = s->key & 0x3f;
        n->next = SsrListBuckets[b];
        SsrListBuckets[b] = n;
    }
    return;
}

// 10ba8690 ModRemoveFromSsrList: blank s's entry in the list
void __fastcall ModRemoveFromSsrList(SSR* s)
{
    if (s->module == SsrListModule) {
        SSRLNODE* n;
        for (n = SsrListBuckets[s->key & 0x3f]; n != 0; n = n->next) {
            if (n->ssr == s) {
                n->ssr = 0;
                return;
            }
        }
    }
}

// 10ba86d0 ModForeachSsr: iterate the symbols of module m. ModForeachSsr(m) starts (returns 0); ModForeachSsr(0)
// returns the next symbol, then 0 at the end. The module being listed iterates SsrListBuckets (skipping blanked
// nodes), any other module scans _L2Symtab for its symbols. regs: m eax
SSR* __fastcall ModForeachSsr(MODULE* m)
{
    SSRLNODE* node;
    if (m != 0) {
        ForeachL2Ix = -1;
        ForeachCur = 0;
        ForeachModule = m;
        if (m != SsrListModule) {
            ForeachListNode = 0;
            ForeachListIx = 0x40;
            return 0;
        }
        ForeachListIx = 0;
        do {
            ForeachListNode = SsrListBuckets[ForeachListIx];
            if (ForeachListNode != 0) {
                ForeachCur = 0;
                ForeachL2Ix = -1;
                return 0;
            }
            ForeachListIx++;
        } while (ForeachListIx < 0x40);
        return 0;
    }
    if (ForeachListNode == 0) {
        SSR* p;
        if (ForeachCur == 0)
            goto advance;
        p = ForeachNextL2;
        goto l2check;
    l2chain:
        p = ForeachNextL2;
    l2check:
        ForeachCur = p;
        if (p == 0)
            goto advance;
        ForeachNextL2 = p->hashNext;
        if (p->module == ForeachModule)
            return p;
        goto l2chain;
    advance:
        ForeachL2Ix++;
        if (ForeachL2Ix > 0x3fff)
            return 0;
        p = L2Symtab[ForeachL2Ix];
        goto l2check;
    }
    if (ForeachCur != 0)
        ForeachListNode = ForeachNextNode;
    for (;;) {
        for (node = ForeachListNode; node != 0; node = node->next) {
            if (node->ssr != 0)
                goto found;
        }
        do {
            ForeachListIx++;
            if (ForeachListIx == 0x40) {
                if (node == 0)
                    return 0;
                break;
            }
            node = SsrListBuckets[ForeachListIx];
        } while (node == 0);
        ForeachListNode = node;
        if (node->ssr != 0)
            goto found;
    }
found:
    ForeachListNode = node;
    ForeachNextNode = node->next;
    ForeachCur = node->ssr;
    return node->ssr;
}

// 10ba8810 ModPatchSegmentName: a symbol with its own comdat segment (flags 0x20): make the segment's name follow
// the symbol's name. regs: s eax
void __fastcall ModPatchSegmentName(SSR* s)
{
    SSR* seg;
    char* nm = s->name;
    unsigned fl = s->flags;
    if ((fl & 0x20) != 0 && (seg = s->seg) != 0 && AT8(seg, 0x4c) == 7) {
        if ((fl & 0x200) == 0 && strcmp(seg->name, nm) == 0) {
            seg->name = nm;
            return;
        }
        seg->name = pstrdup(seg->name, 4);
    }
}

// 10ba8880 ModAddNotReadyList: remember s until ModProcessNotReadyList
void __fastcall ModAddNotReadyList(SSR* s)
{
    SSRLNODE* n = SsrLNodeFree;
    if (n != 0) {
        SsrLNodeFree = n->next;
        memset(n, 0, sizeof(*n));
    } else {
        n = (SSRLNODE*)getmem(0x10, 8);
    }
    n->ssr = s;
    n->next = NotReadyList;
    NotReadyList = n;
}

// 10ba88c0 ModProcessNotReadyList: undo the provisional "referenced" marks of the not-ready list
void __fastcall ModProcessNotReadyList(void)
{
    SSRLNODE* n = NotReadyList;
    SSR* s;
    SSRLNODE* next;
    while (n != 0) {
        s = n->ssr;
        next = n->next;
        if (s->cls == 1) {
            AT32(s, 0x20) &= ~0x40u;
        } else {
            if (SA_HASBODY(s))
                AT32(s, 0x50) &= ~SF_REFD;
            ModRemoveFromToBeEmitted(n->ssr);
            n->ssr->fl32 &= ~4;
        }
        n = next;
    }
    NotReadyList = 0;
}

// 10ba8920 ModAddCorSig: enter s's managed signature(s) in its module's COR signature table. regs: s eax
void __fastcall ModAddCorSig(SSR* s)
{
    if (s->cls == 1) {
        MODULE* m = s->module;
        if ((s->attr & 0x40000) != 0)
            ModAddCorSigToMod(s, ATP(s, 0x4f), ATP(s, 0x6b), m);
        else
            ModAddCorSigToMod(s, ATP(s, 0x4f), 0, m);
    } else if (s->cls == 4) {
        MODULE* m = s->module;
        ModAddCorSigToMod(s, ((COREXT*)ATP(s, 0x4c))->sig, 0, m);
    }
}

// 10ba8980 ModAddCorSigToMod: add { key, sigA[, sigB] } to module m's COR signature table (unless present).
// regs: s ebx, m edi, sigA/sigB stack
void __fastcall ModAddCorSigToMod(SSR* s, void* sigA, void* sigB, MODULE* m)
{
    if ((s->flags & 0x2000000) != 0) {
        CORSIGNODE** tab;
        CORSIGNODE* n;
        unsigned idx;
        if (ATP(m, MODOFF_CORSIGS) == 0)
            ATP(m, MODOFF_CORSIGS) = getmem(4, 0x200);
        tab = (CORSIGNODE**)ATP(m, MODOFF_CORSIGS);
        idx = s->key & 0x7f;
        if (tab != 0) {
            for (n = tab[idx]; n != 0; n = n->next) {
                if (s->key == n->key) {
                    if (n->sigA != 0)
                        return;
                    break;
                }
            }
        }
        if (s->cls == 1 && (s->attr & 0x40000) != 0) {
            n = (CORSIGNODE*)getmem(4, 0x10);
            n->sigB = sigB;
        } else {
            n = (CORSIGNODE*)getmem(4, 0xc);
        }
        n->sigA = sigA;
        n->key = s->key;
        tab = (CORSIGNODE**)ATP(m, MODOFF_CORSIGS);
        n->next = tab[idx];
        tab[idx] = n;
    }
}

// 10ba8a40 ModGetCorSig: s's managed signature as seen from _Module (copied into its scope when needed). regs: s eax,
// flag edx (1 = the second signature of an array)
void* __fastcall ModGetCorSig(SSR* s, int flag)
{
    void* sig;
    MODULE* sm = s->module;
    if ((s->flags & 0x2000000) == 0)
        return 0;
    if (s->cls == 1) {
        sig = flag ? ATP(s, 0x6b) : ATP(s, 0x4f);
    } else {
        sig = ((COREXT*)ATP(s, 0x4c))->sig;
    }
    if (Module != sm) {
        if (s->cls != 1 || (((s->attr >> 14) & 7) != 1 && ((s->attr >> 14) & 7) != 3)) {
            void* t = ModGetCorSigInTable(s, flag, Module);
            if (t != 0)
                return t;
            return IMetaCopyCorSigToScope((char*)sm + MODOFF_METASCOPE, (char*)Module + MODOFF_METASCOPE, sig, 4);
        }
    }
    return sig;
}

// 10ba8ac0 ModGetCorSigInTable: look s's signature up in module m's table. regs: s eax, m ecx, flag stack
void* __fastcall ModGetCorSigInTable(SSR* s, int flag, MODULE* m)
{
    unsigned key = s->key;
    CORSIGNODE** tab = (CORSIGNODE**)ATP(m, MODOFF_CORSIGS);
    if (tab != 0) {
        CORSIGNODE* n;
        for (n = tab[key & 0x7f]; n != 0; n = n->next) {
            if (key == n->key) {
                if (flag != 0)
                    return n->sigB;
                return n->sigA;
            }
        }
    }
    return 0;
}
