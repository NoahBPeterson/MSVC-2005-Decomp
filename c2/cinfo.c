// c2.dll cinfo.obj (F:\SP\vctools\compiler\utc\src\P2\cinfo.c [path inferred]): CIL "entry info" for mixed
// managed/native code (/clr). A managed function that can be called from native code gets a native entry symbol
// (CiCreateNativeEntrySymbol, "<name>" with the managed body renamed "__t2m@<name>"), an unmanaged-entry data
// symbol ("__unep@"/"__mep@"/"__m2mep@<name>", CiCreateUnmanagedEntryDataSymbol) and a metadata global for the
// managed-to-native address (CiEmitManagedToNativeEntryAddrData). Status: src/c2/cinfo.md, work/fleet/cinfo.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"cinfo.c"

#define SF_INFO(s)      (*(CIINFO**)((char*)(s) + 0x4c))
#define SF_PARTNER(s)   (*(SSR_FUNC**)((char*)(s) + 0x94))   // native<->managed counterpart; the unmanaged data sym on a native entry
#define SF_F98(s)       (*(int*)((char*)(s) + 0x98))
#define SF_F8E(s)       (*(u8*)((char*)(s) + 0x8e))            // bit 7: name carries the "__t2m@" prefix
#define SF_FA0(s)       (*(int*)((char*)(s) + 0xa0))
#define SF_FA8(s)       (*(int*)((char*)(s) + 0xa8))
#define SF_OUTL(s)      (*(void**)((char*)(s) + 0xc0))
#define SSR_SEGKIND(sg) (*(u8*)((char*)(sg) + 0x5b))          // segment SSR: 1, 2 = kinds the code tests
#define SSR_FSEGKEY(sg) (*(int*)((char*)(sg) + 0x57))
#define SSR_SEGMAPW(s)  (*(int*)((char*)(s) + 0x5f))
#define SSR_W58(s)      (*(u16*)((char*)(s) + 0x58))
#define SSR_META(s)     (*(unsigned long*)((char*)(s) + 0x47))   // CIL metadata token of a data symbol
#define SSR_SEGCLASS_MASK 0x1e0u

// inline_depth brackets keep LTCG from inlining callees into these functions (docs/c2/decomp.md)
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// a zeroed INITIL node, from the free list or getmem(4, 0x1e) (new_init as LTCG inlined it here)
__forceinline static INITIL* NewInitNode(void)
{
    INITIL* n = InitFreeList;
    if (n == 0)
        return (INITIL*)getmem(4, 0x1e);
    InitFreeList = n->next;
    n->kind = 0;
    n->sub = 0;
    n->next = 0;
    n->f0c = 0;
    n->f10 = 0;
    n->f14 = 0;
    n->f18 = 0;
    n->f1c = 0;
    return n;
}

// 10b07390 regs: s eax, flag stack. The symbol to call for a managed function from native code: its native entry
// (created on first use), or s itself when the function needs none.
NOINL
SSR* __fastcall CiGetFormalDescrSym(SSR_FUNC* s, int flag)
{
    if ((s->module->flags454 & 0x80) && !(Module->flags454 & 0x40)) {
        if ((s->flags & 0xc) == 0xc && is_entrypoint_helper((SSR*)s, 0))
            return (SSR*)s;
        if (!(s->attr & 0x90000)) {
            if (SF_INFO(s)->nativeEntry == 0)
                CiCreateNativeEntrySymbol(s, flag);
            if (SF_INFO(s)->dataSym == 0)
                CiEmitManagedToNativeEntryAddrData(s);
            if ((s->attr & 0x4000) && !(s->attr & 0x400)) {
                s->flags50 |= 0x20;
                SF_INFO(s)->nativeEntry->flags50 |= 0x20;
            }
            return (SSR*)SF_INFO(s)->nativeEntry;
        }
    }
    return (SSR*)s;
}
INL

// 10b07430 regs: s eax
NOINL
void __fastcall CiEmitM2NandN2Mentries(SSR_FUNC* s)
{
    SSR_FUNC* n;
    if ((s->flags & 0xc) == 0xc && is_entrypoint_helper((SSR*)s, 0))
        return;
    if (SF_INFO(s)->nativeEntry == 0)
        n = (SSR_FUNC*)CiCreateNativeEntrySymbol(s, 0);
    else
        n = SF_INFO(s)->nativeEntry;
    if (s->attr & 0x4000)
        SF_PARTNER(n) = (SSR_FUNC*)CiCreateUnmanagedEntryDataSymbol(s, 0x16);
}
INL

// 10b07480 regs: n eax, m ebx, emit stack. Make the managed function m the "unmanaged" one: n (its native entry)
// takes over m's role, m's call-graph node and its place in the entry list.
NOINL
SSR* __fastcall CiChangeManagedEntryToUnmanaged(SSR_FUNC* n, SSR_FUNC* m, int emit)
{
    if (!(Module->flags454 & 0x40)) {
        SF_PARTNER(m) = n;
        n->flags = (n->flags & 0xfeffffff) | 0x800000;
        if (n->attr & 0x10000) {
            n->attr = (n->attr & 0xfffeffff) | 0x80000;
            SF_F98(n) = 0;
            n->flags = m->flags & 0xffdfffff;
            n->flags50 = m->flags50 & 0xfffffffd;
            if ((s8)SF_F8E(n) < 0) {            // drop the "__t2m@" prefix again
                n->name += 6;
                SF_F8E(n) &= 0x7f;
            }
            if (Ltcg != 0 && NoCodeGenPass != 0) {
                SSR_FUNC* l2 = (SSR_FUNC*)ModFindL2Ssr((SSR*)n, ModHashName(n->name), 0);
                if (l2 != 0 && l2 != n && (l2->flags & 0x20) && SSR_SEGKIND(l2->seg) == 2) {
                    n->flags50 &= 0xffffffdf;
                    CgMoveCallees(l2->cg, n->cg);
                    l2->flags |= 0x2000;
                    n = l2;
                }
            }
        }
    }
    if (m->entryPprev != 0) {                   // unlink m from the entry list
        *m->entryPprev = m->entryNext;
        if (m->entryNext != 0)
            m->entryNext->entryPprev = m->entryPprev;
    }
    m->entryNext = 0;
    m->entryPprev = 0;
    if (m->cg != 0 && n != 0) {
        CgMoveCallees(m->cg, n->cg);
        CgRemoveNode(n->cg);
        n->cg = m->cg;
        n->cg->entry = n;
        m->cg = 0;
    }
    m->attr = (m->attr & 0xffffbe9f) | 0x40080;
    SsrSegmap((SSR*)m);
    if (emit != 0 && (!(m->fl32 & 1) || SF_INFO(m)->seg == 0)) {
        m->fl32 = (m->fl32 & 0xfe) | 4;
        coff_symbol((SSR*)m);
    }
    return (SSR*)m;
}
INL

// 10b07610 regs: s esi, flag stack. Create (once) the native entry symbol of the managed function s: a copy of s
// named by its undecorated-converted name; s itself is renamed "__t2m@<name>" when it has a segment.
NOINL
__declspec(noinline) SSR* __fastcall CiCreateNativeEntrySymbol(SSR_FUNC* s, int flag)
{
    SSR_FUNC* n;
    char* name;
    unsigned len;
    int hasBody;

    if (Module->flags454 & 0x40)
        return 0;
    hasBody = (s->attr >> 14) & 1;
    if (hasBody && SF_PARTNER(s) != 0)
        return (SSR*)SF_PARTNER(s);
    len = (unsigned)strlen(s->name) + 1;
    name = (char*)getmem(4, len);
    if (!(char)ConvertDName(s->name, name, 0x14c))
        strcpy_s(name, len, s->name);
    n = (SSR_FUNC*)dupsym((SSR*)s, 4);
    if (s->cls == 4 && (s->attr & 0x4000) && !(s->attr & 0x400)) {
        if (!(s->flags50 & 2)) {                // n goes right after s in the entry list
            n->entryNext = s->entryNext;
            if (s->entryNext != 0)
                s->entryNext->entryPprev = &n->entryNext;
            s->entryNext = n;
            n->entryPprev = &s->entryNext;
        } else {                                // or at the head
            n->entryNext = Eentry_list;
            Eentry_list = n;
            n->entryPprev = &n->entryNext;
        }
    }
    s->attr &= 0xfffffdff;
    if (Key == 0)
        fatal(0x37);
    n->fl32 &= 0xf8;
    n->key = Key++;
    n->flags = (n->flags & 0xffdfefff) | 0x420;
    n->name = name;
    SF_INFO(n)->f10 = 0;
    n->attr |= 0x10000;
    SF_INFO(n)->nativeEntry = s;
    if (s->attr & 0x400) {
        n->attr &= 0xffffbbff;
        hasBody = 0;
    }
    n->sym = 0;
    *(int*)((char*)n + 0x24) = 0;
    if (hasBody) {
        if (s->cg != 0) {
            CGNODE* cg = CgAddNode((SSR*)n);
            int* rec = (int*)getmem(4, 0xc);
            cg->rawCalls = (CGCALL*)rec;
            rec[1] = s->key;
            *(short*)&rec[2] = 1;
        } else {
            n->cg = 0;
        }
        n->flags50 &= 0xffff7cff;
        if (s->flags & 0x20)
            n->seg = (SSR*)(long)SSR_FSEGKEY(s->seg);
        SF_PARTNER(s) = n;
        n->flags50 &= 0xfffffffd;
        SF_FA0(n) = 0;
        SF_FA8(n) = 0;
        SsrSegmap((SSR*)n);
        if ((s->flags & 0x20) && SF_OUTL(s) == 0 && SSR_SEGKIND(n->seg) != 1) {
            SF_F8E(n) |= 0x80;
            n->name = pstrconcatdup("__t2m@", name, (int)n->seg);
        }
    }
    SF_INFO(s)->nativeEntry = n;
    if (hasBody && !(s->flags50 & 0x10000))
        CiChangeManagedEntryToUnmanaged(n, s, 0);
    return putsym(Symtab0, (SSR*)n);
}
INL

// 10b07840 regs: s eax (ebx). Make the "__unep@" data symbol of s and a metadata global for it.
NOINL
void __fastcall CiEmitManagedToNativeEntryAddrData(SSR_FUNC* s)
{
    unsigned char sig[4];
    SSR* d;
    int isSeg80;

    sig[0] = 6;
    sig[1] = 0xf;
    sig[2] = 0xf;
    sig[3] = 8;
    d = CiCreateUnmanagedEntryDataSymbol(s, 2);
    SF_INFO(s)->dataSym = d;
    {
        isSeg80 = (d->attr & SSR_SEGCLASS_MASK) == 0x80;
        SSR_META(d) = IMetaMakeGlobal(&Module->metaView, d->name, sig, 4, isSeg80);
    }
    d->flags |= 0x200000;
}
INL

// 10b078b0 regs: s ebx, kind stack. Create the data symbol "<prefix><name>" (2: "__unep@" in .const; 0x14:
// "__m2mep@"; else "__mep@", in .data) and its initializer record.
NOINL
SSR* __fastcall CiCreateUnmanagedEntryDataSymbol(SSR_FUNC* s, int kind)
{
    const char* prefix;
    int isConst = 0;
    unsigned size;
    char* name;
    SSR* p;
    int sz;
    INITIL* i1;
    INITIL* i2;

    switch (kind) {
    case 2:
        prefix = "__unep@";
        isConst = 1;
        break;
    case 0x14:
        prefix = "__m2mep@";
        break;
    default:
        prefix = "__mep@";
        break;
    }
    size = (unsigned)strlen(prefix) + (unsigned)strlen(s->name) + 1;
    name = (char*)getmem(4, size);
    strcpy_s(name, size, prefix);
    strcat_s(name, size, s->name);
    sz = ssr_sizeof(1);
    p = SsrFreeList[1];
    if (p != 0) {
        SsrFreeList[1] = *(SSR**)p;
        memset(p, 0, sz);
    } else {
        p = (SSR*)getmem(4, sz);
    }
    p->cls = 1;
    p->module = Module;
    if (Key == 0)
        fatal(0x37);
    p->fl32 &= 0xfc;
    p->key = Key++;
    p->attr = (p->attr & 0xfffebfe3) | 0x8003;
    SSR_SEGMAPW(p) = 5;
    p->flags = 0x1a0;
    SSR_W58(p) = 1;
    p->name = name;
    p->size = 4;
    p->subcls = 0x26;
    p->attr ^= (p->attr ^ ((((s->attr & SSR_SEGCLASS_MASK) != 0xa0 ? 3 : 0) + 1) << 5))
               & SSR_SEGCLASS_MASK;
    p->seg = isConst ? Const : Data;
    SsrSegmap(p);
    p->module = Module;
    if (Ltcg != 0) {
        p = ModPutSsr(p);
    } else {
        p->hashNext = Symtab0[p->key & 0x3ff];
        Symtab0[p->key & 0x3ff] = p;
    }
    SsrFixAaAddressed(p);
    if (p->cls == 4)
        SsrTryAddEntryPredefinedInfo(p);
    i1 = NewInitNode();
    i1->kind = 0;
    i1->f10 = p->key;
    i1->f0c = 0;
    i2 = NewInitNode();
    i2->kind = kind;
    i2->next = (INITIL*)(long)s->key;           // +0x08 holds the key of the function the entry is for
    i2->f0c = 0;
    *(unsigned char*)&i2->f10 = 4;
    i1->sub = i2;
    put_init(i1);
    return p;
}
INL
