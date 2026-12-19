// c2.dll p2symtab.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\p2symtab.obj, source p2\p2symtab.c): the front-end
// symbol table. Reads the symbol records of the IL ('g' global and 's' per-function streams: readsym/getsym), the
// SSR hash tables (_Symtab0 module level, _Symtab per function; 0x400 buckets by key), name decoration (symnames,
// namestring2), segments/COMDATs (SsrSegmap), library entries (libname/libentry), file names, import twins
// ("__imp_"), and the initializer records ('i' stream: init_values/put_init) with their emit ordering.
// First draft: every function written from the Ghidra output and the disassembly, structurally faithful; not tuned
// for the byte match. Status: p2symtab.md. Built as C, /O2 /Gr (__fastcall default), /GL + /LTCG.
#define SsrFindInitializerSeg SsrFindInitializerSeg_hdr
#define share_namestring share_namestring_hdr
#include "c2.h"
#undef SsrFindInitializerSeg
#undef share_namestring
#include <wchar.h>
#include <stdlib.h>
#include <stdio.h>

#define ICE_FILE C2_SRCDIR L"p2symtab.c"
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())
// SsrFreeList (0x10d3eb98) is an array of free SSR lists by class (modules.h declares its first slot)
#define SSR_FREE(cls)  (SsrFreeList[cls])

#define SSR_AT(s, T, off)  (*(T*)((char*)(s) + (off)))      // il.h: SSR fields of the classes that have no struct yet
#define MOD_AT(m, T, off)  (*(T*)((char*)(m) + (off)))      // il.h: MODULE fields not named yet (0x10 init list, 0x20-0x38 emit lists...)
#define SSR_COR(s)         SSR_AT(s, COREXT*, 0x4c)         // il.h: SSR_FUNC.cor (managed-code extension), allocated when MODFLAG2 0x80

#pragma pack(push, 1)

#pragma pack(pop)

#pragma pack(push, 1)

#pragma pack(pop)

// ---- this module (prototypes the other headers lack) ----
    
    
    
  
  
  
    
    
    
    
    
    
    
  
  
  

  
  
  
  
    
    
  
  
  
  
    
    
    
  
  

    
  
/* ====================================================================================================== */

// 0x10bba4c0 SsrFindInitializerSeg regs: s stack. The segment of InitSegList whose (wide) name equals s's.
SSR* __fastcall SsrFindInitializerSeg(SSR* s)
{
    INITSEGNODE* n;
    for (n = InitSegList; n != 0; n = n->next)
        if (n->seg->name == s->name || wcscmp((wchar_t*)n->seg->name, (wchar_t*)s->name) == 0)
            return n->seg;
    return 0;
}

// 0x10bba520 putsym regs: s eax, table stack. Enter s in table (Symtab0 or a function's table); returns the
// symbol that stands for it (an existing one when it is a duplicate).
SSR* __fastcall putsym(SSR** table, SSR* s)
{
    s->module = Module;
    if (Ltcg == 0 || table != Symtab0) {
        if ((Module->flags444 & 1) &&
            ((s->cls == 1 && (s->attr & 0x1e0) == 0x40) || (s->cls == 4 && (s->attr & 0x4000) == 0))) {
            SSR* dup = symtablook(table, s->key);
            if (dup != 0) {
                SsrFree(s);
                return dup;
            }
        }
        if (Ltcg != 0 &&
            ((s->cls == 1 && (s->attr & 0x1e0) == 0x40) || (s->cls == 4 && (s->attr & 0x1e0) == 0x80))) {
            u32 key = s->key;
            SSR* other;
            u32 h = ModHashName(s->name);
            other = ModFindL2Ssr(s, h, 0);
            if (other != 0 && other != s) {
                // an alias (class 0x21) of the symbol the LTCG link already has
                u32 sz;
                NOINL
                sz = ssr_sizeof(0x21);
                INL
                s = (SSR*)getmem(0, sz);
                s->cls = 0x21;
                s->module = Module;
                if (table != Symtab0)
                    s->fl32 |= 0x10;
                s->key = key;
                s->aliasKey = other->key;
            }
        }
        s->hashNext = table[s->key & 0x3ff];
        table[s->key & 0x3ff] = s;
    } else {
        s = ModPutSsr(s);
    }
    SsrFixAaAddressed(s);
    if (s->cls == 4)
        SsrTryAddEntryPredefinedInfo(s);
    return s;
}

// 0x10bba650 SsrFixAaAddressed regs: s esi. Marks (flags |= 0x2000) symbols that must be emitted.
void __fastcall SsrFixAaAddressed(SSR* s)
{
    u32 fl;
    if (SsrEmitAll != 0)
        goto after_emit;
emit_all:
    s->flags |= 0x2000;
    return;
after_emit:
    if (s->cls == 1 || (s->cls == 4 && s->cls == 1)) {
        if ((s->attr & 0x40000) != 0 || (s->flags & 0x400) != 0)
            goto emit_all;
    } else if (s->cls != 4) {
        return;
    }
    if (s->cls == 4) {
        if ((s->attr & 0x8000) != 0) {
            SSR* t = symlook(((SSR_FUNC*)s)->flags50, s->module);
            t->flags |= 0x2000;
        }
        fl = s->flags;
        if ((fl & 0x200000) != 0) {
            s->flags = fl | 0x2000;
            return;
        }
    } else {
        fl = s->flags;
        if ((fl & 0x200000) != 0 && (fl & 0x1000000) != 0) {
            s->flags = fl | 0x2000;
            return;
        }
    }
    if ((s->attr & 0x200) == 0) {
        if (Ltcg != 0 && Fcvtcil == 0)
            return;
        if (s->cls != 1 || (s->attr & 0x1e0) == 0x80) {
            if (s->cls != 4)
                return;
            if ((s->attr & 0x1e0) == 0x60)
                return;
        }
    }
    s->flags = fl | 0x2000;
}

// 0x10bba720 getsym regs: f ecx (0 = module level). Reads symbol records from the 's' (or 'g') IL stream until
// readsym returns 0 and enters each in the symbol tables, allocating data and noting emit lists.
void __fastcall getsym(FUNC* f)
{
    SSR** table;
    int inl;
    SSR* rec;
    SSR* s;

    if (f == 0) {
        table = Symtab0;
        inl = 0;
    } else {
        table = f->symtab;
        inl = (NoCodeGenPass == 0) ? InlMightInlineEntry(f->entry, 0) : 0;
    }
    if ((Module->flags44c & 0x2000) != 0 && f != 0) {
        LineInfoCur = (LINEREC*)f->lineInfo;
    }
    rec = readsym(f == 0, inl);
    if (rec == 0)
        return;
    do {
        switch (rec->cls) {
        case 1: {
            u32 a, k;
            SsrBasemap(rec);
            rec->attr &= 0xfffdffff;
            if (inl == 0 || (rec->cls == 1 && ((k = (rec->attr >> 14) & 7) == 1 || k == 3)) ||
                (s = symtablook(Symtab0, rec->key)) == 0)
                s = putsym(table, rec);
            a = s->attr;
            if ((a & 0x1f) == 0xd) {
                switch (s->size) {          // 0x10bbad0c: by size
                case 0x8: case 0x10:  break;
                case 0x11:  a = (a & 0xfffffff2) | 0x12; s->size = 0x10; s->attr = a; break;
                case 0x12:  a = (a & 0xfffffff1) | 0x11; s->size = 0x10; s->attr = a; break;
                }
            }
            if (((s->attr >> 5) & 0xf) != 4 && ((s->attr >> 5) & 0xf) != 2 &&
                (((k = (s->attr >> 14) & 7) == 2) || k == 5 || k == 4 || k == 6) &&
                (s->flags & 0x480) == 0 && (s->flags & 0x60) != 0x20 &&
                ((s->flags & 0x200000) == 0 || (s->flags & 0x1000000) == 0) &&
                (s->cls != 1 || (s->flags & 0x4000) == 0))
                to_be_emitted(s);
            SsrSegmap(s);
            if ((s->attr & 0x1c000) == 0x4000 && (s->attr2 & 0x10) == 0 && AlignmentInfo != 0) {
                int n = 0;
                u32 al = MdmSizeBasedAlignment(1 << ((s->attr >> 25) & 0xf), s->size);
                while ((al >>= 1) != 0)
                    n++;
                s->attr = (s->attr & ~0x1e000000u) | ((n << 25) & 0x1e000000);
            }
            if (s->cls == 1 && (s->flags & 0x4000) != 0) {
                if (rec == s)
                    SsrAddToDynamicInit(s);
            } else {
                k = (s->attr >> 14) & 7;
                if (k == 6) {
                    if ((s->flags & 0x100) != 0 || (s->fl32 & 4) != 0)
                        datalloc(s);
                } else if (k == 3) {
                    SsrAlignParam(s);
                    MscGSMakeArrayPadIfNeeded(f, s);
                } else if ((s->flags & 0x480) == 0) {
                    datalloc(s);
                } else if (k == 3) {
                    SsrAlignParam(s);
                    MscGSMakeArrayPadIfNeeded(f, s);
                }
            }
            break;
        }
        case 3: case 5: case 7: case 8:
            s = putsym(table, rec);
            break;
        case 4: {
            SSR_FUNC* fn;
            s = putsym(table, rec);
            if (rec == s) {
                fn = (SSR_FUNC*)s;
                if (PogoFlag == 2 && Ltcg == 0)
                    PogoSetFunctionSegment(s);
                SsrSegmap(s);
                {
                    SSR_FUNC* head = PogoMasterList;
                    if (PogoMasterFlag != 0 && (s->attr & 0x4000) != 0 && (s->attr & 0x400) != 0) {
                        fn->entryNext = head;
                        fn->entryPprev = &PogoMasterList;
                        head = fn;
                        if (PogoMasterList != 0)
                            PogoMasterList->entryPprev = &fn->entryNext;
                    }
                    PogoMasterList = head;
                }
                if (s->cls == 4 && (s->attr & 0x4000) != 0 && (s->attr & 0x400) == 0) {
                    // insert into _Eentry_list, sorted by exOff
                    SSR_FUNC** pp;
                    if (((Ltcg == 0 && EentryCursor != 0 && (*EentryCursor)->exOff <= fn->exOff)) ||
                        (EentryCursor = &Eentry_list, Ltcg == 0)) {
                        SSR_FUNC* p = *EentryCursor;
                        while (p != 0 && p->exOff < fn->exOff) {
                            EentryCursor = &p->entryNext;
                            p = *EentryCursor;
                        }
                    }
                    pp = EentryCursor;
                    fn->entryNext = *pp;
                    fn->entryPprev = pp;
                    if (fn->entryNext != 0)
                        fn->entryNext->entryPprev = &fn->entryNext;
                    *pp = fn;
                }
                if ((s->attr & 0x4000) != 0) {
                    InlineLevelHandlers[Module->inlineLevel + 1](s);   // 0x10bbad20: by -Ob level (tail jump)
                    return;
                }
                if ((Module->flags454 & 0x80) != 0 && (s->flags & 0x200000) != 0) {
                    char k2 = *((char*)SSR_COR(s) + 0x14);
                    SSR* d1 = WvmSsrCallUnwindVecDtor;
                    SSR* d2 = WvmSsrCallUnwindDelDtor;
                    SSR* d3 = WvmSsrCallUnwindDtor;
                    if (k2 == 8) { d3 = s; }
                    else if (k2 == 9) { d2 = s; }
                    else if (k2 == 0x10) { d1 = s; }
                    if (k2 == 8 || k2 == 9 || k2 == 0x10) {
                        WvmSsrCallUnwindDtor = d3;
                        WvmSsrCallUnwindDelDtor = d2;
                        WvmSsrCallUnwindVecDtor = d1;
                        *((char*)SSR_COR(s) + 0x14) = 6;
                    }
                }
                if ((Module->flags454 & 0x80) != 0 && (Module->flags454 & 0x40) == 0 && (s->attr & 0x4000) != 0 &&
                    (SSR_COR(s) == 0 || *((char*)SSR_COR(s) + 0x14) < 0 ||
                     *((char*)SSR_COR(s) + 0x14) > 5) &&
                    (s->attr & 0x400) == 0)
                    CiEmitM2NandN2Mentries(s);
            }
            break;
        }
        case 9: {
            char sc = *((char*)rec + 0x4d);
            *(u32*)((char*)rec + 0x43) = 1;
            *((char*)rec + 0x4c) = 0;
            rec->seg = &NogroupRec;
            if (sc == 0 || sc == 0x1b || sc == 0x20 || sc == 0x1f)
                *(u32*)((char*)rec + 0x43) = Seg_align;
            s = symadd(rec, 0);
            if (rec == s)
                addsegment(s);
            break;
        }
        case 0xb:
            if (table != Symtab0) {
                s = putsym(table, rec);
                break;
            }
            rec->hashNext = GlobTypedefList;
            GlobTypedefList = rec;
            rec->module = Module;
            s = rec;
            break;
        case 0xd:
            if ((Module->flags44c & 0x2000) != 0) {
                LINEREC* lr = (LINEREC*)getmem(0, 0x18);
                LineInfoCur->lnext = lr;
                lr->f0c = 0;
                lr->f0e = 0;
                LineInfoCur = lr;
                lr->w0 = *((u8*)rec + 0x47);
            }
            if (ScopeMap != 0) {
                SCOPEMAP* sm = (SCOPEMAP*)getmem(0, 0xc);
                ScopeMap->next = sm;
                sm->prev = ScopeMap;
                ScopeMap = ScopeMap->next;
            }
            goto next;
        case 0x12: case 0x18: case 0x19: case 0x1b: case 0x20:
            goto next;
        default:
            ICE(0x30f);
        }
        if (LineInfoCur != 0 && (Module->flags44c & 0x2000) != 0)
            db_to_be_emitted(s, (void**)((char*)LineInfoCur + 0xc));
        if (ScopeMap != 0 && s->cls == 1) {
            SYMLIST* n = (SYMLIST*)getmem(0, 8);
            SCOPEMAP* sm = ScopeMap;
            n->sym = (SYM*)s;
            n->next = sm->syms;
            sm->syms = n;
        }
    next:
        rec = readsym(f == 0, inl);
    } while (rec != 0);
}

// 0x10bbad30 read_015 regs: s esi. Reads a type descriptor: base type, alignment, wvm flags.
void __fastcall read_015(SSR* s)
{
    u32 t = primtype_read();
    u8 bt = (u8)t & 0x1f;
    char al;
    if ((bt & 0x10) != 0) {
        bt &= 0xef;
        s->attr |= 0x80000;
    }
    {
        union { u32 w; struct { u32 base : 5; u32 rest : 27; } f; } *a = (void*)&s->attr;
        a->f.base = bt;
    }
    if (s->cls == 1) {
        u32 attr = s->attr;
        if ((t & 0x40000) != 0)
            attr |= 0x2000;
        s->attr = attr;
    }
    if (s->cls == 1) {
        al = (t >> 9) & 0xf;
        if ((t & 0x10000) != 0) {
            s->attr2 |= 0x10;
            FWvmAlignedTypesUsed = 1;
        }
        if (AlignmentInfo == 0)
            al = 0;
        s->attr = (s->attr & ~0x1e000000u) | (((al - 1) << 25) & 0x1e000000);
        s->attr2 = (s->attr2 & ~0xfu) | ((s->attr >> 25) & 0xf);
    }
}

// 0x10bbadc0 CreateSsrAlignment regs: s stack. Natural alignment code (attr bits 25-26) when no alignment info.
void __fastcall CreateSsrAlignment(SSR* s)
{
    u32 a;
    if (AlignmentInfo != 0)
        return;
    a = s->attr;
    if (((a & 0x1f) == 5 || (a & 0x1f) == 10) && s->size == 8) {
        s->attr = (a & 0xe7ffffff) | 0x6000000;
        return;
    }
    if (s->size >= 4) {
        s->attr = (a & 0xe5ffffff) | 0x4000000;
        return;
    }
    if (s->size == 2) {
        s->attr = (a & 0xe3ffffff) | 0x2000000;
        return;
    }
    s->attr = a & 0xe1ffffff;
}

// 0x10bbae30 read_024 regs: s stack. Reads a counted byte string into the record (length at +0x6b, bytes at +0x63).
void __fastcall read_024(SSR* s, int unused)
{
    char* p = (char*)PIlPtr->cur;
    signed char c = *p;
    int n = 0, len;
    u8* dst;
    PIlPtr->cur = (u8*)(p + 1);
    if (c == -0x80) {
        u8 b0, b1;
        b0 = *(u8*)PIlPtr->cur;
        PIlPtr->cur++;
        b1 = *(u8*)PIlPtr->cur;
        PIlPtr->cur++;
        len = (short)(b0 | ((u16)b1 << 8));
    } else {
        len = c;
    }
    *(short*)((char*)s + 0x6b) = (short)len;
    dst = (u8*)s + 0x63;
    while (n < (short)len) {
        *dst++ = *(*(u8**)PIlPtr)++;
        n++;
        len = *(short*)((char*)s + 0x6b);
    }
}

// 0x10bbaea0 readsym regs: isGlobal ecx, inl stack. Reads one symbol record from the 'g'/'s' IL stream
// (PIlPtr->cur), builds it with newsym and returns it (0 at the end marker). Records that aren't symbols
// (comments, pch, file names, warnings...) set LastRecKind and return 0 or go on to the next.
SSR* __fastcall readsym(int isGlobal, int inl)
{
    union { SSR s; SSR_FUNC f; u8 raw[0xc4]; } buf;     // the record is built here, then copied by newsym
    char kind = *(char*)PIlPtr->cur;
    char local = ((char*)PIlPtr->cur)[1];                   // > 0: local symbol
    int pool = (NoCodeGenPass != 0) ? 0 : 4;
    int sharedWithOther = 0;
    SSR* ns;
    SSR* r;
    u32 a, fl;

    PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
    switch (kind) {
    case 1: case 2: case 0x1a: {
        u32 k, feType;
        memset(&buf, 0, 0xc4);
        local = *(char*)PIlPtr->cur;
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        buf.s.cls = 1;
        buf.s.key = keyread();
        if (kind == 0x1a) {
            buf.s.attr |= 0 ;   // attr bits below
            SSR_AT(&buf, u32, 0x37) |= 0x200000;
            buf.s.subcls = 0x26;
            buf.s.name = 0;
            Tmp_bufname[0] = 0;
            read_015(&buf.s);
            buf.s.attr = (buf.s.attr & 0xfffe7e9f) | 0x4080;
        } else {
            buf.s.subcls = *(*(u8**)PIlPtr)++;
            zsread(Tmp_bufname, 0x1020);
            read_015(&buf.s);
            PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
            SSR_AT(&buf, char, 0x5e) = local;
            buf.s.attr = (buf.s.attr & ~0x1c000u) | (((int)*(*(char**)PIlPtr)++ << 14) & 0x1c000);
            buf.s.attr = (buf.s.attr & ~0x1e0u) | (((int)*(*(char**)PIlPtr)++ << 5) & 0x1e0);
        }
        a = buf.s.attr;
        buf.s.size = loread();
        fl = keyread();
        k = (a >> 5) & 0xf;
        if (k == 6 || k == 7) {
            a = (a & 0xfffffe3f) | 0x20 | 0x200;
        } else if (k == 9) {
            a = (a & 0xfffffe7f) | 0x60 | 0x200;
        } else if (k == 8) {
            a = (a & 0xfffffe5f) | 0x440;
        }
        buf.s.attr = a;
        buf.s.flags = fl;
        if ((fl & 0x200) == 0) {
            buf.s.seg = 0;
        } else {
            buf.s.seg = symlook(keyread(), Module);
        }
        if ((Module->flags44c & 0x400000) != 0 && (fl & 0x400) != 0 && Entry != 0) {
            buf.s.seg = Entry->seg;
            if ((Entry->flags & 0x20) != 0)
                fl |= 0x20;
            fl |= 0x200;
            a = (a & 0xfffebfff) | 0x8000;
            buf.s.flags = fl;
            buf.s.attr = a;
        }
        if ((fl & 0x1000) != 0) {
            if (buf.s.seg == 0) {
                fl |= 0x200;
                buf.s.flags = fl;
            } else if (strncmp(buf.s.seg->name, ".tls$", 5) != 0) {
                warning_sz(1, 0x31a, Tmp_bufname, SSGetUnameW(buf.s.seg), L".tls$");
                buf.s.seg = Tls;
            } else {
                buf.s.seg = Tls;
            }
            if (buf.s.seg != Tls) buf.s.seg = Tls;
        }
        feType = (LongTypeIndex == 0) ? (u32)(int)shread() : loread();
        buf.s.feType = feType;
        if ((fl & 0x2000000) != 0) {
            SSR_AT(&buf, CORSIG*, 0x4f) = ReadCorSig(isGlobal, pool);
            if (kind == 2)
                SSR_AT(&buf, CORSIG*, 0x6b) = ReadCorSig(isGlobal, pool);
        }
        if ((fl & 0x200000) != 0)
            SSR_AT(&buf, u32, 0x47) = loread();
        if (kind == 2) {
            u32 v = loread();
            if (v != 0) {
                buf.s.attr |= 0x40000;
                SSR_AT(&buf, u32, 0x63) = v;
            }
        }
        if ((inl == 0 || (buf.s.cls == 1 && (((buf.s.attr >> 14) & 7) == 1 || ((buf.s.attr >> 14) & 7) == 3))) &&
            local > 0)
            pool = 0;
        if (Tmp_bufname[0] != 0) {
            if (Ltcg != 0 && isGlobal != 0 && pool == 4)
                pool = 0x10;
            buf.s.name = symnames(&buf.s, Tmp_bufname, pool);
        }
        ns = newsym(1, pool, 1);
        memcpy(ns, &buf, ssr_sizeof(buf.s.cls));
        CreateSsrAlignment(ns);
        if ((ns->flags & 0x400000) != 0) {
            SSR* t = symlook(keyread(), Module);
            if ((t->flags & 0x20) != 0) {
                SSRLISTNODE* n;
                if (t->module != Module)
                    sharedWithOther = 1;
                n = (SSRLISTNODE*)MscListNew(4, 0xc, (void**)&DynInitFree);
                n->sym = ns;
                n->other = t;
                n->next = DynInitList;
                DynInitList = n;
            }
        }
        if (SsrHasRefs != 0 && (ns->flags & 0x80) != 0) {
            u32 cnt = (SsrLongRefs == 0) ? (u32)(unsigned short)shread() : loread();
            if (cnt != 0) {
                SSRREFS* head = 0;
                if (Entry != 0)
                    ICE(0x4d2);
                if (sharedWithOther == 0) {
                    head = (SSRREFS*)MscListNew(0, 0xc, (void**)&InitRefFreeList);
                    head->owner = ns;
                    head->next = InitRefList;
                    InitRefList = head;
                }
                do {
                    cnt--;
                    if (sharedWithOther == 0) {
                        SSRREFN* n = (SSRREFN*)MscListNew(0, 8, (void**)&SymKeyFreeList);
                        n->key = keyread();
                        shread();
                        n->next = head->refs;
                        head->refs = n;
                    } else {
                        keyread();
                        shread();
                    }
                } while (cnt != 0);
            }
        }
        if (sharedWithOther == 0) {
            if ((ns->attr & 0x400) != 0)
                add_import(ns);
        } else {
            ns->seg = 0;
            SsrFree(ns);
            LastRecKind = ' ';
        }
        return ns;
    }
    case 3:
        local = *(char*)PIlPtr->cur;
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        if (local > 0)
            pool = 0;
        r = newsym(3, pool, 1);
        r->cls = 3;
        SSR_AT(r, char, 0x47) = local;
        r->key = keyread();
        r->subcls = *(*(u8**)PIlPtr)++;
        zsread(Tmp_bufname, 0x1020);
        shread();
        SSR_AT(r, u32, 0x3b) = 0;
        SSR_AT(r, u32, 0x43) = (SSR_AT(r, u32, 0x43) & ~1u) | ((*(*(u8**)PIlPtr)++ >> 2) & 1);
        if (Tmp_bufname[0] == 0)
            SSR_AT(r, u32, 0x3f) = LabelCounter++;
        else
            r->name = symnames(r, Tmp_bufname, pool);
        return r;
    case 4: case 0xe: case 0x10: {
        u32 key = keyread();
        char subcls;
        u32 k;
        subcls = *(*(char**)PIlPtr)++;
        r = newsym(4, 4, 1);
        r->subcls = subcls;
        r->cls = 4;
        r->key = key;
        zsread(Tmp_bufname, 0x1020);
        read_015(r);
        r->attr = (r->attr & ~0x1e0u) | (((int)*(*(char**)PIlPtr)++ << 5) & 0x1e0);
        k = (r->attr >> 5) & 0xf;
        if (k == 7 || k == 9)
            r->attr = (r->attr & 0xfffffebf) | 0x2a0;
        else if (k == 10)
            r->attr = (r->attr & 0xfffffe9f) | 0x480;
        SSR_AT(r, u32, 0x3c) = loread();
        r->flags = keyread();
        if ((Module->flags454 & 0x80) != 0)
            SSR_AT(r, void*, 0x4c) = getmem(4, 0x1d);
        if ((r->flags & 0x200) == 0)
            r->seg = (SSR*)SSR_AT(Module, void*, 0x2cc);
        else
            r->seg = symlook(keyread(), Module);
        r->feType = (LongTypeIndex == 0) ? (int)shread() : (int)loread();
        if ((r->flags & 0x2000000) != 0)
            SSR_AT(SSR_COR(r), CORSIG*, 8) = ReadCorSig(isGlobal, pool);
        if ((r->flags & 0x200000) != 0) {
            SSR_AT(SSR_COR(r), u8, 0x14) = *(*(u8**)PIlPtr)++;
            SSR_AT(SSR_COR(r), u32, 0x10) = loread();
        }
        if (kind == 0xe) {
            SSR_FUNC* fn = (SSR_FUNC*)r;
            u32 n;
            r->attr |= 0x4000;
            if ((r->flags & 0x200000) != 0)
                fn->fa0 = loread();
            fn->exOff = loread();
            fn->syOff = loread();
            fn->ltcgProgress = shread();
            fn->flags50 = keyread() & 0xfffffffb;
            fn->f56 = shread();
            r->flags |= (Module->flags44c >> 0xb) & 0x20;
            if ((fn->flags50 & 0x1000) != 0) {
                CGNODE* cg = CgAddNode(r);
                n = (SsrLongRefs == 0) ? (u32)(unsigned short)shread() : loread();
                while (n != 0) {
                    CALLEE* c = (CALLEE*)getmem(4, 0xc);
                    n--;
                    c->key = keyread();
                    c->cnt = shread();
                    c->next = SSR_AT(cg, CALLEE*, 0x14);
                    SSR_AT(cg, CALLEE*, 0x14) = c;
                }
            }
            fn->ordinal = (u16)SsrOrdinal;
            SsrOrdinal++;
        } else if (kind == 0x10) {
            r->attr |= 0x8000;
            ((SSR_FUNC*)r)->flags50 = keyread();
        }
        r->name = symnames(r, Tmp_bufname, (Ltcg == 0) ? 4 : 0x10);
        if ((r->attr & 0x400) != 0)
            add_import(r);
        SsrTryAddEntryPredefinedInfo(r);
        return r;
    }
    case 5:
        r = newsym(5, pool, 1);
        SSR_AT(r, SSR*, 0x3b) = symlook(keyread(), Module);
        if (SSR_AT(r, SSR*, 0x3b) == 0)
            ICE(0x5cc);
        r->key = keyread();
        r->size = loread();
        r->subcls = *(*(u8**)PIlPtr)++;
        r->feType = (LongTypeIndex == 0) ? (int)shread() : (int)loread();
        return r;
    case 7:
        local = *(char*)PIlPtr->cur;
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        if (local > 0)
            pool = 0;
        r = newsym(7, pool, 1);
        r->key = keyread();
        zsread(Tmp_bufname, 0x1020);
        r->name = symnames(r, Tmp_bufname, pool);
        read_015(r);
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        r->size = loread();
        r->attr = (r->attr & ~0x1e0u) | (((int)*(*(char**)PIlPtr)++ << 5) & 0x1e0);
        r->offset = loread();
        r->feType = (LongTypeIndex == 0) ? (int)shread() : (int)loread();
        SSR_AT(r, u32, 0x5a) = keyread();
        {
            int v = loread();
            if (v != 0) {
                r->attr |= 0x40000;
                SSR_AT(r, int, 0x63) = v;
            }
        }
        CreateSsrAlignment(r);
        to_be_emitted(r);
        return r;
    case 8:
        local = *(char*)PIlPtr->cur;
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        if (local > 0)
            pool = 0;
        r = newsym(8, pool, 1);
        r->key = keyread();
        zsread(Tmp_bufname, 0x1020);
        r->name = symnames(r, Tmp_bufname, pool);
        r->feType = (LongTypeIndex == 0) ? (int)shread() : (int)loread();
        read_015(r);
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        r->size = loread();
        read_024(r, 0);
        CreateSsrAlignment(r);
        to_be_emitted(r);
        return r;
    case 9:
        r = newsym(9, pool, 1);
        r->key = keyread();
        zsread(Tmp_bufname, 0x1020);
        SSR_AT(r, u8, 0x4d) = *(*(u8**)PIlPtr)++;
        r->name = symnames(r, Tmp_bufname, 4);
        zsread(Tmp_bufname, 0x1020);
        SSR_AT(r, char*, 0x3b) = pstrdup(Tmp_bufname, 0);
        SSR_AT(r, u32, 0x53) = (SegHasAttrs == 0) ? 0 : long_read();
        SsrMapSectionAttributes(r, 0, 0);
        SSR_AT(r, u8, 0x4b) = (SSR_AT(r, char, 0x4d) != 1);
        return r;
    case 10: {
        int n;
        SSR_AT(Module, u32, 0x32c) = loread();
        zswread(Tmp_wbufname, 0x104);
        if (Tmp_wbufname[0] != 0) {
            u8* sig = 0;
            if (PchHasSig != 0) {
                int i;
                SSR_AT(Module, u32, 0x2b0) = loread();
                sig = (u8*)Module + 0x2a8;
                for (i = 0; i < 8; i++)
                    sig[i] = *(*(u8**)PIlPtr)++;
            }
            ModOpenPch(sig, Tmp_wbufname);
        }
        for (n = loread(); n != 0; n--) {
            char c = *(*(char**)PIlPtr)++;
            read_comment(c);
        }
        return 0;
    }
    case 6:
        return 0;
    case 0xb:
        local = *(char*)PIlPtr->cur;
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        if (local > 0)
            pool = 0;
        r = newsym(0xb, pool, 1);
        r->key = keyread();
        zsread(Tmp_bufname, 0x1020);
        r->name = symnames(r, Tmp_bufname, pool);
        PIlPtr->cur = (u8*)((char*)PIlPtr->cur + 1);
        r->feType = (LongTypeIndex == 0) ? (int)shread() : (int)loread();
        to_be_emitted(r);
        return r;
    case 0xd:
        LastRecKind = '\r';
        LastRecByte = *(*(u8**)PIlPtr)++;
        return 0;
    case 0x12: {
        u8 nlen = 0, hashlen = 0;
        u8 fhash[40];
        LastRecKind = kind;
        LastFileKey = keyread();
        zsread(Tmp_bufname, 0x30a);
        if (GetFileHash != 0) {
            nlen = *(*(u8**)PIlPtr)++;
            hashlen = *(*(u8**)PIlPtr)++;
            if (nlen != 0)
                nread(nlen, fhash);
        }
        LastFileName = Tmp_bufname;
        insertfilename(fhash, 0, nlen, hashlen);
        return 0;
    }
    case 0x18:
    {
        short warnings[0x72];
        ReadWarningInfo(warnings, 0);
        MscProcessWarnings((struct warning_struct*)warnings);
    }
        LastRecKind = 0x18;
        return 0;
    case 0x19: {
        MODULE* saved = Module;
        u32 v;
        keyread();
        zswread(Tmp_wbufname, 0x104);
        v = long_read();
        if ((v & 7) != 0) {
            if ((v & 5) != 0)
                Module->flags444 &= 0xfffffffd;
            Module = ModNew(saved->name, 0);
            Module->flags444 = (Module->flags444 & ~2u) | (((u32)v * 2) & 2) | 1;
            SSR_AT(Module, void*, 0x2c8) = InitializePDB(Tmp_wbufname, 0);
            ModGetILMap(&Module->il[IL_GL], Module->ltcgFile, Module->ltcgObj, IL_GL);
            BinHeaderGetIl("gl", &Module->il[IL_GL]);
            PIlPtr = ModGetILMap(&Module->il[IL_GL], Module->ltcgFile, Module->ltcgObj, IL_GL);
            read_gloil_header();
            getsym(0);
            Module = saved;
            PIlPtr = ModGetILMap(&saved->il[IL_GL], saved->ltcgFile, saved->ltcgObj, IL_GL);
        }
        LastRecKind = 0x19;
        return 0;
    }
    case 0x1b: {
        u32 key1 = loread();
        u32 key2 = loread();
        if (RefTIHashTable == 0)
            RefTIHashTable = (int)init_hashtab(4, 0x7f, RefTIHashTabFunc);
        put_hashtab((struct hashtab*)RefTIHashTable, key1, key2);
        LastRecKind = 0x1b;
        return 0;
    }
    default:
        ICE(0x6c8);
    }
}

// 0x10bbbd60 read_gloil_header regs: none. Checks the 'g' stream header written by the front end ("P1" version
// word, then the compiler build number) and sets the IL-format feature flags that build implies.
void __fastcall read_gloil_header(void)
{
    u8* p = (u8*)PIlPtr->cur;
    int ver;
    int hasFlags = 0, hasTrailer = 0;

    PIlPtr->cur = (u8*)(p + 1);
    if (p[0] != 0x11)
        fatal(900, L"P1", 0, L"P2", 0x130e21f);
    {
        u16 magic = p[1] | (p[2] << 8);
        PIlPtr->cur = (u8*)(p + 3);
        if (magic != 0x2386 && magic != 0x386)
            fatal(0x389);
    }
    ver = p[3] | (p[4] << 8) | (p[5] << 16) | (p[6] << 24);
    PIlPtr->cur = (u8*)(p + 7);
    GetFileHash = 0;
    ClrCallIL = 0;
    CorSigLenIsLong = 0;
    if (FirstILVersion == 0) {
        FirstILVersion = ver;
        FirstILModule = Module;
    } else if (ver < FirstILVersion) {
        fatal(0x2f, ((u32*)Module->ltcgFile)[2]);
    } else if (FirstILVersion < ver) {
        fatal(0x2f, ((u32*)FirstILModule->ltcgFile)[2]);
    }
    // Each front-end build that changed the IL format enables one more feature; later builds enable all earlier ones
    // (the original is a ladder of gotos entering this fall-through chain).
    switch (ver) {
    case 0x1309260:
        LongTypeIndex = 1;
        goto start_key;
    case 0x1302051:                                         goto f_long0;     // oldest: nothing but LongTypeIndex = 0
    case 0x130ba96:                                         goto f_wideasm;
    case 0x13109f2:                                         goto f_align;
    case 0x130e21f:                                         goto f_surface;
    case 0x1312f0b:                                         goto f_88;
    case 0x1312fcd: case 0x1313101:                         goto f_80;
    case 0x1317eb4: case 0x1317fdb: case 0x131a557: case 0x131a55d:
                                                            goto f_clrcall;
    case 0x131a5c3: case 0x131a62f:
        if (ver == 0x131a62f) goto f_corsiglong;
        goto f_filehash;
    case 0x131c9b8:                                         goto f_question;
    case 0x131c9be:                                         goto f_noextra;
    case 0x131ccc8:                                         goto f_trailer;
    case 0x131ccdc:                                         goto f_line32;
    case 0x131f0bd:                                         goto f_debugcs;
    case 0x131f123:                                         goto f_thunk;
    case 0x131f1eb: case 0x1321829:                         goto f_always;
    default:
        fatal(900, L"P1", ver, L"P2", 0x1321829);
    }
    goto start_key;
f_always:   AlwaysOPfunctionTI = 1;
f_thunk:    GeneralizedOPthunkx = 1;
f_debugcs:  DebugCallSiteInfo = 1;
f_line32:   LinenumbersAre32bit = 1;
f_trailer:  hasTrailer = 1;
f_noextra:  NoExtraOPextractOnOPmfunc = 1;
f_question: QuestionHasCorsig = 1;
            ExpectAssemblyLocations = 1;
f_corsiglong: CorSigLenIsLong = 1;
f_filehash: GetFileHash = 1;
f_clrcall:  ClrCallIL = 1;
f_80:       PchHasSig = 1;
            SsrLongRefs = 1;
f_88:       IlHas88 = 1;
f_surface:  SsrEmitAll = 1;
f_align:    AlignmentInfo = 1;
f_wideasm:  hasFlags = 1;
            WideAsmIL = 1;
f_long0:
    LongTypeIndex = 0;
start_key:
    P2_Start_Key = long_read();
    if (P2_Start_Key < Key)
        P2_Start_Key = Key;
    Key = P2_Start_Key;
    Module->glByte = *(*(char**)PIlPtr)++;
    if (hasFlags) {
        u32 fl = long_read();
        if ((fl & 2) != 0) LongTypeIndex = 1;
        if ((fl & 4) != 0) IsCorModule = 1;
        if ((fl & 0x10) != 0) SegHasAttrs = 1;
        if ((fl & 0x20) != 0) SsrHasRefs = 1;
        FeMajor = shread();
        FeMinor = shread();
        FeBuild = shread();
    } else {
        Module->glByte = 0;
    }
    if (hasTrailer)
        SsrTrailerOffset = long_read();
}

// 0x10bbc0a0 read_comment regs: kind stack. Reads one comment record (kind 7: counted bytes; else a string) and
// appends it to the end of Comment_list.
void __fastcall read_comment(int kind)
{
    char buf[0x20bc];
    char* copy;
    COMMENT** pp;
    COMMENT* c;

    if (kind == 7) {
        char ch = *(*(char**)PIlPtr)++;
        int n = ch;
        char* d;
        copy = (char*)getmem(0, n + 1);
        copy[0] = (char)n;
        d = copy;
        while (n != 0) {
            *++d = *(*(char**)PIlPtr)++;
            n--;
        }
    } else {
        int len;
        zsread(buf, 0x20bc);
        len = (int)strlen(buf) + 1;
        copy = (char*)getmem(0, len);
        memcpy(copy, buf, len);
    }
    pp = &Comment_list;
    while (*pp != 0)
        pp = &(*pp)->next;
    c = (COMMENT*)getmem(0, 0xc);
    *pp = c;
    c->kind = kind;
    c->text = copy;
}

// 0x10bbc190 newkey regs: none. Next front-end key (a fatal error if the counter wrapped to 0).
unsigned long __fastcall newkey(void)
{
    if (Key == 0)
        fatal(0x37);
    return Key++;
}

// 0x10bbc1b0 und_namew regs: s eax. The undecorated name of s as UTF-16 in Tmp_wbufname.
unsigned short* __fastcall und_namew(SSR* s, int a2)
{
    char* n = und_name_aux(s, a2, 1);
    MultiByteToWideChar(0xfde9, 0, n, -1, Tmp_wbufname, 0x1020);
    return Tmp_wbufname;
}

// 0x10bbc1e0 und_name_aux regs: s eax, a2/a3 stack. The name to show for s: C++ names are undecorated,
// C names lose their leading underscore / @n suffix.
char* __fastcall und_name_aux(SSR* s, int a2, int a3)
{
    MODULE* saved = Module;
    char* name;
    char* r;

    if (Module == 0)
        Module = s->module;
    name = s->name;
    if (name == 0)
        ICE(0x827);
    if (name[0] == '?') goto cpp_name;
    {
        u32 fl = s->flags;
        if ((fl & 0x200000) != 0 && (s->cls == 1 || (s->cls == 4 && (fl & 0xc) == 0xc)))
            goto done_name;
        if (s->cls == 4 && ((fl & 0x1c) == 0x10 || (fl & 0x1c) == 4)) {
            // __stdcall / __fastcall: strip the prefix and the @n suffix
            if ((Module->flags454 & 0x80) == 0) {
                if (strlen(name) > 0x101f)
                    ICE(0x8fc);
                name++;
            } else {
                if (strlen(name) > 0x101f)
                    ICE(0x8e3);
            }
            strcpy_s(Tmp_bufname, 0x1020, name);
            r = strchr(Tmp_bufname, '@');
            if (r == 0)
                ICE(0x901);
            *r = 0;
            Module = saved;
            return Tmp_bufname;
        }
        if (!((char)Module->flags454 < 0 && (Module->flags454 & 0x40) != 0)) {
            if (s->cls == 4 && (fl & 0x1c) == 0xc) {
                Module = saved;
                return name;
            }
            Module = saved;
            return name + 1;
        }
    done_name:
        Module = saved;
        return name;
    }
cpp_name:
    r = cxx_undname_aux(name, a2, a3);
    if (*r == 0)
        r = name;
    if (*r != '?' || (Module->flags444 & 4) == 0) {
        Module = saved;
        return r;
    }
    {
        // a managed-code decorated name ("?Name@Class@@..."): rebuild it as Class::Name
        int first = 0;
        size_t room = 0x1020;
        char* seg;
        char* cur;
        char* dot;
        char* next;
        if (strlen(name) > 0x101f)
            ICE(0x839);
        strcpy_s(Tmp_bufname, 0x1020, name + 1);
        r = strchr(Tmp_bufname, '@');
        if (r == 0)
            ICE(0x83c);
        *r = 0;
        Tmp_bufname2[0] = 0;
        cur = Tmp_bufname;
        for (;;) {
            dot = strchr(cur, '.');
            next = cur;
            seg = Tmp_bufname;
            if (dot != 0) {
                *dot = 0;
                next = dot + 1;
            }
            seg = cur;
            if (first) {
                if (room <= strlen(seg) + 2)
                    ICE(0x84c);
                strcat_s(Tmp_bufname2, room, "::");
                room -= 2;
            } else {
                if (room <= strlen(seg))
                    ICE(0x849);
                first = 1;
            }
            strcat_s(Tmp_bufname2, room, seg);
            room -= strlen(seg);
            if (dot == 0)
                break;
            if (*next == '.')
                next++;
            cur = next;
            if (room == 0)
                ICE(0x85e);
        }
        if (room == 0)
            ICE(0x85e);
        Module = saved;
        return Tmp_bufname2;
    }
}

// 0x10bbc560 undname_getmem (cdecl): the allocator handed to __unDName.
void* __cdecl undname_getmem(unsigned int n)
{
    return p2malloc(n);
}

// 0x10bbc570 undname_freemem (cdecl): the matching free (tail jump to CRT free).
void __cdecl undname_freemem(void* p)
{
    free(p);
}

// 0x10bbc580 cxx_undnamew regs: name eax. cxx_undname_aux(name, a2, 1) widened into Tmp_wbufname.
__declspec(noinline) unsigned short* __fastcall cxx_undnamew(char* name, int a2)
{
    char* n = cxx_undname_aux(name, 0, 1);
    MultiByteToWideChar(0xfde9, 0, n, -1, Tmp_wbufname, 0x1020);
    return Tmp_wbufname;
}

// 0x10bbc5b0 cxx_undname_aux regs: a2 eax, name stack. Undecorates name into Tmp_bufname; a "`adjustor{N}'" thunk
// gets "[thunk]:" in front of the undecorated target. a2 != 0 = listing form (shorter flags).
char* __fastcall cxx_undname_aux(char* name, int a2, int a3)
{
    char* adj = 0;
    char* out = Tmp_bufname;

    if (a2 == 0 && a3 != 0) {
        char* p;
        __unDName(Tmp_bufname, name, 0x1020, undname_getmem, undname_freemem, 0);
        p = strstr(Tmp_bufname, "`adjustor");
        if (p != 0) {
            adj = strchr(Tmp_bufname, '\'');
            if (adj == 0)
                goto ice952;
            adj[1] = 0;
            adj = p;
            if (strlen(p) >= 0x1020)
                goto ice956;
            strcpy_s(Tmp_bufname2, 0x1020, p);
            adj = Tmp_bufname2;
            strcpy_s(Tmp_bufname, 0x1020, "[thunk]:");
            out = Tmp_bufname + 8;
        }
    }
    __unDName(out, name, 0x1020, undname_getmem, undname_freemem, ((a2 != 0 ? 0xfffff080 : 0) + 0x1000) | 0x800);
    if (adj != 0) {
        if (strlen(Tmp_bufname) + strlen(adj) > 0x101e)
            goto ice968;
        strcat_s(Tmp_bufname, 0x1020, adj);
    }
    return Tmp_bufname;
ice956:
    ICE(0x956);
ice952:
    ICE(0x952);
ice968:
    ICE(0x968);
}

// 0x10bbc740 share_namestring regs: s ebx. 1 when the object-file name of s is the symbol name itself (no copy).
int __fastcall share_namestring(SSR* s, int unused)
{
    char* n = s->name;
    if (n == 0)
        return 0;
    if ((u32)Module->extNameLen <= 0) {
        /* no external-name limit */
    } else if (strlen(n) > (u32)Module->extNameLen) {
        return 0;
    }
    switch (s->cls) {
    case 1:
        if ((s->attr & 0x1e0) == 0x20 && n[0] == '?')
            return 1;
        break;
    case 4:
    case 9:
        return 1;
    }
    return 0;
}

// 0x10bbc7b0 coff_namestring regs: s eax. The name to put in the COFF symbol table (copied to module memory when it
// is longer than 8 characters).
NOINL
char* __fastcall coff_namestring(SSR* s)
{
    char* n;
    char* r;
    if (share_namestring(s, 0) != 0) {
        r = s->name;
    } else {
        n = namestring2(s, 0);
        r = n;
        if (strlen(r) > 8) {
            size_t len = strlen(n) + 1;
            r = (char*)getmem(4, len);
            memcpy(r, n, len);
        }
    }
    return r;
}
INL

// 0x10bbc820 list_segnamestring regs: s eax. A segment name for a listing: converted from UTF-8 to the ANSI code
// page when it has non-ASCII bytes.
char* __fastcall list_segnamestring(SSR* s)
{
    char* n = s->name;
    u8* p;
    if ((Module == 0 || (Module->flags44c & 0x40) == 0) && (p = (u8*)n) != 0 && *p != 0) {
        u8 c = *p;
        while (c != 0) {
            if (c >= 0x80) {
                MultiByteToWideChar(0xfde9, 0, n, -1, Tmp_wbufname, 0x1020);
                WideCharToMultiByte(0, 0, Tmp_wbufname, -1, Tmp_bufname2, 0x1020, 0, 0);
                n = Tmp_bufname2;
                break;
            }
            c = *(++p);
        }
    }
    return n;
}

// 0x10bbc8a0 list_namestring regs: s eax. namestring2(s, 1) converted from UTF-8 for listings.
char* __fastcall list_namestring(SSR* s)
{
    namestring2(s, 1);
    if (Module == 0 || (Module->flags44c & 0x40) == 0) {
        u8* p;
        if ((p = (u8*)Tmp_bufname2, *p != 0)) {
            u8 c = *p;
            while (c != 0) {
                if (c >= 0x80) {
                    MultiByteToWideChar(0xfde9, 0, Tmp_bufname2, -1, Tmp_wbufname, 0x1020);
                    WideCharToMultiByte(0, 0, Tmp_wbufname, -1, Tmp_bufname2, 0x1020, 0, 0);
                    break;
                }
                c = *(++p);
            }
        }
    }
    return Tmp_bufname2;
}

// 0x10bbc930 namestring2 regs: s edi, withHash stack. The object-file name of s in Tmp_bufname2: its own name
// (truncated to the module's -H length), or for unnamed symbols/labels a made-up one ($Snnn, $Lcnnn@hashlabel ...).
char* __fastcall namestring2(SSR* s, int withHash)       // c2.h declares the flag as int
{
    if (s->name != 0) {
        if (strlen(s->name) >= 0x1020)
            ICE(0x9e7);
        strcpy_s(Tmp_bufname2, 0x1020, s->name);
        if (Module != 0 && Module->extNameLen != 0) {
            if ((u32)Module->extNameLen >= 0x1020)
                ICE(0x9f1);
            Tmp_bufname2[Module->extNameLen] = 0;
        }
        if (Tmp_bufname2[0] == '?')
            return Tmp_bufname2;
    }
    switch (s->cls) {
    case 4:                                         // unnamed function: $E<key>
        if (s->name != 0)
            break;
        Tmp_bufname2[0] = '$';
        Tmp_bufname2[1] = 'E';
        our_ltoa(Tmp_bufname2 + 2, 0, s->key, 0x101e);
        break;
    case 1: {                                       // data
        int n;
        if (s->name == 0) {
            Tmp_bufname2[0] = '$';
            if (s->subcls == '$') {
                Tmp_bufname2[1] = 'S';
                n = 2;
            } else if (s->subcls == '%') {
                Tmp_bufname2[1] = 'S';
                Tmp_bufname2[2] = 'G';
                n = 3;
            } else {
                Tmp_bufname2[1] = 'T';
                n = 2;
            }
        } else {
            u32 k = (s->attr >> 14) & 7;
            size_t len;
            if (k != 1 && k != 3)
                break;
            len = strlen(Tmp_bufname2);
            if (len + 1 >= 0x1020)
                ICE(0xa19);
            strcat_s(Tmp_bufname2, 0x1020, "$");
            if (SSR_AT(s, char, 0x5e) <= 2)
                break;
            n = (int)strlen(Tmp_bufname2);
        }
        our_ltoa(Tmp_bufname2 + n, 0, s->key, 0x1020 - n);
        break;
    }
    case 3: {                                       // label
        char num[0x14];
        u32 sub = s->subcls;
        if (sub == 0) {
            if (strlen(Tmp_bufname2) >= 0x101f)
                ICE(0xa38);
            strcat_s(Tmp_bufname2, 0x1020, "$");
        } else if (sub == 'Z') {
            strcat_s(Tmp_bufname2, 0x1020, "__annotation$");
        } else {
            if (s->name != 0)
                break;
            strcpy_s(Tmp_bufname2, 0x1020, "$L");
            if ((SSR_AT(s, u32, 0x43) & 0x10) != 0)
                strcat_s(Tmp_bufname2, 0x1020, "C");
            else if ((SSR_AT(s, u32, 0x43) & 4) != 0)
                strcat_s(Tmp_bufname2, 0x1020, "L");
            else
                strcat_s(Tmp_bufname2, 0x1020, "N");
            our_ltoa(num, 0, SSR_AT(s, u32, 0x3f), 0x14);
            strcat_s(Tmp_bufname2, 0x1020, num);
            if (withHash != 0 && Function != 0) {
                SsrInitializeHashLabel(Function);
                strcat_s(Tmp_bufname2, 0x1020, "@");
                strcat_s(Tmp_bufname2, 0x1020, (char*)SSR_AT(Function, char*, 0x40));
            }
            break;
        }
        our_ltoa(Tmp_bufname2 + strlen(Tmp_bufname2), 0, s->key, 0x1020 - (int)strlen(Tmp_bufname2));
        break;
    }
    case 9:
        break;
    default:
        __assume(0);
    }
    return Tmp_bufname2;
}

// 0x10bbcc80 SsrInitializeHashLabel regs: f stack. Builds f's unique label suffix (FUNC+0x40): a hash of the
// function's name and the module name, as 8 hex digits; once per function.
static __forceinline char* CopyStringToPool(int pool, const char* s)
{
    size_t n = strlen(s) + 1;
    char* p = (char*)getmem(pool, n);
    memcpy(p, s, n);
    return p;
}

// the function's hash label: the first ten letters of its undecorated name, "@n" added from the second use on
__declspec(noinline) void __fastcall SsrInitializeHashLabel(FUNC* f)
{
    char num[0x14];
    char* s;
    char* p;
    char* e;
    int depth = 0;
    int n;

    if (SSR_AT(f, char*, 0x40) != 0)
        return;
    s = cxx_undname_aux(CopyStringToPool(7, f->entry->name), 0, 1);
    if (s == 0)
        s = CopyStringToPool(7, "Decorated");
    if (strlen(s) == 0)
        s = CopyStringToPool(7, "Decorated");
    e = s + strlen(s);                              // drop a trailing template argument list
    p = e;
    do {
        p--;
        if (*p == '>')
            depth++;
        else if (*p == '<')
            depth--;
    } while (depth > 0 && p != s);
    if (p != e - 1 && depth == 0)
        *p = 0;
    p = strrchr(s, ':');
    if (p != 0)
        s = p + 1;
    if (strchr(s, '?') != 0) {
        *s = 0;
    } else {
        while (*s == '`' || *s == ' ' || *s == '_' || *s == '.' || *s == '~')
            s++;
        for (p = s; isalnum((u8)*p) || *p == '_' || *p == '$'; p++)
            ;
        *p = 0;
    }
    n = strlen(s) < 10 ? strlen(s) : 10;
    if (n > 0) {
        size_t len;
        char* r;
        s[n] = 0;
        our_ltoa(num, 0, SsrLabelHashPut(s), 0x14);
        len = strlen(s) + strlen(num) + 2;
        r = (char*)getmem(7, len);
        strcpy_s(r, len, s);
        if (strlen(num) != 1 || num[0] != '1') {
            strcat_s(r, len, "@");
            strcat_s(r, len, num);
        }
        s = r;
    }
    SSR_AT(f, char*, 0x40) = CopyStringToPool(0, s);
}

// 0x10bbcf20 SsrLabelHashPut regs: name stack. Counts one more use of the name's hash bucket in LabelHashMap.
unsigned int __fastcall SsrLabelHashPut(char const* name)
{
    u32 h = ModHashName(name);
    u32 d = 0x3fff;
    u32 i = h % d;
    if ((u32)((int*)LabelHashMap)[i] < 0xffffffffu)
        return ++((int*)LabelHashMap)[i];
    ICE(0xaf2);
}

// 0x10bbcf60 symnames regs: s ebx?, name eax, pool stack. Copies name into pool memory with the object-file
// decoration: '_' prefix for C data and __cdecl functions, '@' for __fastcall, none for C++ names (?...), and
// "__imp_" in front of dllimport symbols.
char* __fastcall symnames(SSR* s, char* name, int pool)
{
    char* src = Tmp_bufname2 + 1;
    size_t len;
    char* r;

    if (strlen(name) + 2 > 0x1020)
        ICE(0xb1f);
    strcpy_s(Tmp_bufname2 + 1, 0x101f, name);
    if (name[0] != '?' &&
        ((s->flags & 0x200000) == 0 ||
         ((s->cls != 1 || (s->flags & 0x1000000) == 0) && (s->cls != 4 || (s->flags & 0xc) != 0xc)))) {
        int prefixed = 0;
        switch (s->cls) {
        case 0x2: case 0x5: case 0x6: case 0xa: case 0xc: case 0xd: case 0xe: case 0xf:
        case 0x10: case 0x11:
            break;
        default:
            __assume(0);
        case 0x1: case 0x7: case 0x8: case 0xb:
            if ((char)Module->flags454 < 0 && (Module->flags454 & 0x40) != 0)
                break;
            Tmp_bufname2[0] = '_';
            prefixed = 1;
            break;
        case 0x3:
            if (s->subcls != 0)
                return 0;
            Tmp_bufname2[0] = '$';
            prefixed = 1;
            break;
        case 0x4:
            switch (s->flags & 0x1c) {
            case 0:
                if (((char)Module->flags454 < 0 && (Module->flags454 & 0x40) != 0) || (s->flags & 0x100000) != 0)
                    break;
                Tmp_bufname2[0] = '_';
                prefixed = 1;
                break;
            case 4:
                Tmp_bufname2[0] = '@';
                prefixed = 1;
                break;
            }
            break;
        case 0x9: case 0x12:
            break;
        }
        if (prefixed)
            src = Tmp_bufname2;
    }
    if ((s->cls == 1 || (s->cls == 4 && (Module->flags454 & 0x80) == 0)) && (s->attr & 0x400) != 0) {
        len = strlen(src);
        if (len + 7 > 0x1020)
            ICE(0xb74);
        memmove(src + 6, src, len + 1);
        memcpy(src, "__imp_", 6);
    }
    len = strlen(src) + 1;
    r = (char*)getmem(pool, len);
    memcpy(r, src, len);
    return r;
}

// 0x10bbd190 add_import regs: s esi. For a dllimport symbol s (data or function), makes its "__imp_" twin: a copy
// with a fresh key whose name is the imported one; returns the twin (or an equal one already there).
SSR* __fastcall add_import(SSR* s)
{
    SSR* d;
    SSR* r;

    if ((Module->flags454 & 0x80) != 0 && s->cls == 4)
        return 0;
    d = dupsym(s, 4);
    if (Key == 0)
        fatal(0x37);
    d->key = Key++;
    d->fl32 &= 0xfb;
    d->name = s->name + 6;
    if (s->cls == 1 || s->cls == 2 || s->cls == 8) {
        u32 delta;
        u8 n = 0;
        u32 v = 2;
        s->attr2 &= 0xffffffef;
        do { n++; v >>= 1; } while (v != 0);
        delta = (((u32)n << 25) ^ s->attr) & 0x1e000000;
        s->attr ^= delta;
        if (s->sym != 0)
            SymChangeAlignment(s->sym->base, (u8)(((s->attr >> 25) & 0xf) + 1));
    }
    if (d->cls == 4 && (d->attr & 0x4000) != 0) {
        SSR_AT(d, u32, 0x88) = 0;
        SSR_AT(d, u32, 0x80) = 0;
        SSR_AT(d, u32, 0x84) = 0;
    }
    r = putsym(Symtab0, d);                         // [I] the table: the current one
    if (r != d) {
        if ((r->attr & 0x800) == 0 && (s->cls != 4 || (s->attr & 0x2000) == 0)) {
            s->attr &= 0xfffffbff;
            s->name += 6;
        }
        return r;
    }
    {
        IMPORTNODE* n;
        r->attr |= 0x800;
        n = ImportFree;
        if (n != 0) {
            ImportFree = n->next;
            memset(n, 0, sizeof *n);
        } else {
            n = (IMPORTNODE*)getmem(4, 0xc);
        }
        n->imp = s;
        n->twin = r;
        n->next = ImportList;
        ImportList = n;
    }
    return r;
}

// 0x10bbd2f0 get_nonimport regs: s eax. The symbol that s is the import twin of (s itself when it is none).
__declspec(noinline) SSR* __fastcall get_nonimport(SSR* s)
{
    IMPORTNODE* n;
    if (Module != 0 && (Module->flags454 & 0x80) != 0 && s->cls == 4)
        return s;
    for (n = ImportList; n != 0; n = n->next)
        if (n->imp == s)
            return n->twin;
    return 0;
}

// 0x10bbd330 get_import regs: s stack. The dllimport symbol whose "__imp_" twin is s.
SSR* __fastcall get_import(SSR* s)
{
    IMPORTNODE* n = ImportList;
    if (n->twin == s)
        return n->imp;
    do {
        n = n->next;
        if (n == 0)
            return 0;
    } while (n->twin != s);
    return n->imp;
}

// 0x10bbd360 remove_import regs: s esi. Unlinks s's entry from ImportList (to the free list); returns its twin.
SSR* __fastcall remove_import(SSR* s)
{
    IMPORTNODE** pp = &ImportList;
    IMPORTNODE* n;
    for (n = ImportList; n != 0; pp = &n->next, n = n->next) {
        if (n->imp == s) {
            *pp = n->next;
            n->next = ImportFree;
            ImportFree = n;
            return n->twin;
        }
    }
    return 0;
}

// 0x10bbd3a0 symadd regs: s eax, local stack. Enters s in Symtab0 (module level, or through the LTCG table)
// or, when local != 0, in the current function's table.
__declspec(noinline) SSR* __fastcall symadd(SSR* s, int local)
{
    u32 b;
    s->module = Module;
    b = s->key & 0x3ff;
    if (local == 0) {
        if (Ltcg != 0) {
            s = ModPutSsr(s);
        } else {
            s->hashNext = Symtab0[b];
            Symtab0[b] = s;
        }
    } else {
        SSR** t = Symtab;
        s->hashNext = t[b];
        t[b] = s;
    }
    SsrFixAaAddressed(s);
    if (s->cls == 4)
        SsrTryAddEntryPredefinedInfo(s);
    return s;
}

// 0x10bbd410 symmove regs: s stack, from edi, to ebx. Moves s from one symbol table to another.
void __fastcall symmove(SSR* s, SSR** from, SSR** to)
{
    u32 b = s->key & 0x3ff;
    SSR* p = from[b];
    SSR* prev = 0;
    if (p != 0) {
        SSR* q;
        do {
            q = p;
            if (q == s)
                break;
            p = q->hashNext;
            prev = q;
        } while (q->hashNext != 0);
        if (prev != 0) {
            prev->hashNext = s->hashNext;
            s->hashNext = to[b];
            to[b] = s;
            return;
        }
    }
    from[b] = s->hashNext;
    s->hashNext = to[b];
    to[b] = s;
}

// 0x10bbd450 ssr_sizeof regs: cls eax. Size in bytes of an SSR record of class cls.
__declspec(noinline) int __fastcall ssr_sizeof(enum tagSSR_TYPE cls)
{
    switch (cls) {
    case 1: case 0xb: case 0x1a:    return 99;
    case 2: case 7:                 return 0x6f;
    case 3:                         return 0x48;
    case 4:                         return 0x50;
    case 5:                         return 0x43;
    case 8:                         return 0x6d;
    case 9:                         return 0x60;
    case 0xe:                       return 0xc4;
    case 0x10:                      return 0x54;
    case 0x21:                      return 0x37;
    case 0xd: case 0x13:            return 0;
    default:                        ICE(0xdb1);
    }
}

// 0x10bbd520 SsrFree regs: s stack. Takes s out of every list it is on and puts it on its class's free list.
// Returns 1 when it also freed s's private (COMDAT) segment.
int __fastcall SsrFree(SSR* s)
{
    u32 type = s->cls;
    int ret = 0;
    SSR* seg;
    SSR** list;

    if (type == 4) {
        if ((s->attr & 0x4000) != 0)
            type = 0xe;
        else if ((s->attr & 0x8000) != 0)
            type = 0x10;
    } else if (type == 1 && (s->attr & 0x40000) != 0) {
        type = 2;
    }
    if (Ltcg != 0 && LtcgFirstKey <= s->key) {
        ModRemoveFromSsrList(s);
        if (ModRevertReplacedSymbol(s) == 0) {
            ModDeleteSsrInNameSymtab(s);
            ModDeleteSsrInL2Symtab(s);
        } else {
            LtcgRemoveFromDifferentSizeSymbolList(s);
        }
    }
    seg = (s->cls == 9) ? 0 : s->seg;
    MscRemoveSsrFromToBeAllocated(s);
    if ((s->cls == 1 || s->cls == 4) && (s->attr & 0x400) != 0 && (s->attr & 0x800) == 0) {
        SSR* imp = remove_import(s);
        if (imp != 0)
            SsrFree(imp);
    }
    if (s->cls == 4 && (s->attr & 0x2000) != 0)
        remove_libentry(s);
    if (type == 0xe) {
        if (SSR_AT(s, void*, 0x88) != 0)
            CgRemoveNode(SSR_AT(s, CGNODE*, 0x88));
        ModRemoveFromEeList(s);
    } else if (type == 9) {
        SEGNODE** pp = &SegList;
        SEGNODE* n = SegList;
        while (n != 0) {
            SEGNODE* nx = *pp;
            if (nx->seg == s) {
                *pp = nx->next;
                break;
            }
            pp = &nx->next;
            n = nx->next;
        }
        remove_segment(s);
    }
    if (s->cls == 1 && (s->flags & 0x4000) != 0) {
        s->flags &= 0xffffbfff;
        list = (SSR**)((char*)s->module + 0x20);
        SsrRemoveFromGAllocSymList(s, (SYMLIST**)list);
    } else if (seg != 0 && SSR_AT(seg, u8, 0x4d) == 0x1d) {
        list = (SSR**)((char*)s->module + 0x24);
        SsrRemoveFromGAllocSymList(s, (SYMLIST**)list);
    }
    if ((s->fl32 & 4) != 0)
        ModRemoveFromToBeEmitted(s);
    if (type == 1 && (s->flags & 0x480) != 0 && SSR_AT(s, void*, 0x33) != 0) {
        SSR_AT(SSR_AT(s, char*, 0x33), u32, 0x18) |= 1;
        remove_processed_initializers(Module, 0);
    }
    if ((s->flags & 0x20) != 0 && seg != 0 && SSR_AT(seg, u8, 0x4c) == 7 && (s->flags & 0x200) == 0 &&
        ((s->cls == 4 && (s->attr & 0x4000) != 0 && (s->attr & 0x1e0) != 0x80) || s->cls == 1)) {
        SsrFree(seg);
        ret = 1;
    }
    if (s == WvmSsrCallUnwindDtor)
        WvmSsrCallUnwindDtor = 0;
    else if (s == WvmSsrCallUnwindDelDtor)
        WvmSsrCallUnwindDelDtor = 0;
    else if (s == WvmSsrCallUnwindVecDtor)
        WvmSsrCallUnwindVecDtor = 0;
    if (s->cls == 4 && (s->attr & 0x4000) != 0 && (s->module->flags454 & 0x80) != 0) {
        COREXT* c = SSR_COR(s);
        if (c->other != 0)
            SsrFree((SSR*)c->other);
        if ((s->attr & 0x10000) != 0) {
            if (c->owner != 0)
                *(u32*)SSR_COR(c->owner) = 0;
        } else if ((s->attr & 0x80000) == 0 && c->owner != 0) {
            *(u32*)SSR_COR(c->owner) = 0;
        }
    }
    s->hashNext = SSR_FREE(type);
    SSR_FREE(type) = s;
    return ret;
}

// 0x10bbd7b0 SsrSetAlignment regs: s esi. Data with a segment (or of base kind 2/3): alignment code from MdmDataAlignment.
void __fastcall SsrSetAlignment(SSR* s)
{
    if (s->cls == 1 && (s->seg != 0 || ((s->attr >> 5) & 0xf) == 3 || ((s->attr >> 5) & 0xf) == 2)) {
        u32 al = MdmDataAlignment(s);
        unsigned char n = 0;
        while ((al >>= 1) != 0)
            n++;
        s->attr ^= (((u32)n << 25) ^ s->attr) & 0x1e000000;
    }
}

// 0x10bbd800 SsrAlignParam regs: s stack. Alignment code of a parameter / auto from its size (4 when not a
// block), and tells the back-end SYM.
void __fastcall SsrAlignParam(SSR* s)
{
    u32 a = s->attr;
    u32 sz = 4;
    int n = 0;
    if ((a & 0x1f) == 0xd || (a & 0x1f) - 0x11 < 2)
        sz = s->size;
    if ((s->attr2 & 0x10) == 0) {
        u32 delta;
        while ((sz >>= 1) != 0)
            n++;
        delta = (((u32)n << 25) ^ a) & 0x1e000000;
        s->attr ^= delta;
        if (s->sym != 0)
            SymChangeAlignment(s->sym->base, delta);
    } else {
        u32 t;
        sz >>= 1;
        for (t = sz; t != 0; t >>= 1)
            n++;
        s->attr = ((((u32)n << 25) ^ a) & 0x1e000000) ^ a;
        if (s->sym != 0)
            SymChangeAlignment(s->sym->base, 0);
    }
}

// 0x10bbd8c0 SsrMapSectionAttributes regs: seg eax, name edi, flags stack. The COFF section name and
// characteristics of segment seg (a COMDAT's name is its own), by segment type.
int __fastcall SsrMapSectionAttributes(SSR* seg, char** pname, unsigned long* pflags)
{
    int type = GetSegmentType(seg);
    SSR* base = seg;
    char* name;
    long fl;

    if (SSR_AT(seg, u8, 0x4c) == 7 && SSR_AT(seg, u8, 0x5b) != 5)
        base = SSR_AT(seg, SSR*, 0x57);
    switch (type) {
    case 0x0:
        if (base == SSR_AT(Module, SSR*, 0x2cc) || (SSR_AT(seg, u8, 0x4c) == 7 && SSR_AT(seg, u8, 0x5b) == 5))
            name = ".text";
        else
            name = base->name;
        fl = 0x60000020;
        break;
    case 0x1:
        name = ".data";
        if (base != Data)
            name = base->name;
        fl = -0x3fffffc0;
        break;
    case 0x3:
        name = base->name;
        if (name == BssName)
            name = ".bss";
        fl = -0x3fffff80;
        break;
    case 0x4:
        name = base->name;
        if (name == ConstName)
            name = ".rdata";
        fl = 0x40000040;
        break;
    case 0x9:
        fl = 0x42000040;
        name = seg->name;
        break;
    case 0xa:
        fl = 0xa00;
        name = seg->name;
        break;
    case 0xb:
        name = base->name;
        if (name == "_TLS")
            name = ".tls$";
        fl = -0x3fffffc0;
        break;
    case 0x11:
        name = ".xdata$x";
        fl = 0x40000040;
        break;
    case 0x12: case 0x1b: case 0x20:
        name = base->name;
        fl = 0x60000020;
        break;
    case 0x13:
        name = base->name;
        if (name == "$$SYMBOLS")
            name = ".debug$S";
        fl = 0x42000040;
        break;
    case 0x14:
        name = base->name;
        if (name == "$$TYPES" && ((name = ".debug$P"), (Module->flags444 & 0x20) == 0))
            name = ".debug$T";
        fl = 0x42000040;
        break;
    case 0x18:
        name = base->name;
        fl = 0x40000040;
        break;
    case 0x19:
        fl = 0x40000040;
        name = seg->name;
        break;
    case 0x1a: case 0x21:
        fl = 0x200;
        name = seg->name;
        break;
    case 0x1d:
        name = seg->name;
        fl = 0x40000040;
        break;
    case 0x1f:
        fl = 0x60000020;
        name = seg->name;
        break;
    default:
        __assume(0);
    }
    if (SSR_AT(seg, u32, 0x53) != 0)
        fl = SSR_AT(seg, u32, 0x53);
    if (pname != 0)
        *pname = name;
    if (pflags != 0)
        *pflags = fl;
    return 1;
}

// 0x10bbdab0 SsrBasemap regs: s esi. Marks data whose segment is not set yet as based/near: attr bit 14/15 (the
// storage-class field) for kinds 1 and 4 of base type 2.
void __fastcall SsrBasemap(SSR* s)
{
    if (s->cls == 1 && s->seg == 0) {
        u32 a = s->attr;
        u32 k = (a >> 14) & 7;
        switch (k) {
        case 1: case 3: case 6: case 7:
            break;
        case 2: case 4: {
            u32 b = (a >> 5) & 0xf;
            if ((b == 1 || b == 4) && k != 4) {
                if ((s->flags & 0x480) != 0)
                    s->attr = (a & 0xfffebfff) | 0x8000;
                else
                    s->attr = (a & 0xffffbfff) | 0x18000;
            }
            break;
        }
        default: __assume(0);
        }
    }
}


// 0x10bbdb30 SsrSegmap regs: s eax. Gives data and functions that have no segment yet their default one (_DATA,
// _CONST, the EH data segment...), and, under -Gy, a private COMDAT segment of their own.
void __fastcall SsrSegmap(SSR* s)
{
    SSR* dataSeg = Data;
    SSR* c;
    u32 align = 1;
    u32 k, b;
    const char* what;
    int type;
    u8 cls;

    SsrBasemap(s);
    cls = s->cls;
    if (cls == 1 && s->seg == 0) {
        k = (s->attr >> 14) & 7;
        switch (k) {
        case 1: case 3: s->seg = 0; break;
        case 7:  s->seg = EHDataSeg; break;
        case 6:  s->seg = Bss; break;
        case 2: case 4:
            b = (s->attr >> 5) & 0xf;
            switch (b) {
            case 1:  s->seg = (k == 4) ? Const : Data; break;
            case 2:  break;
            case 3:
                s->flags &= 0xffffffdf;
                s->seg = dataSeg;
                break;
            case 4:  s->seg = (k == 4) ? Const : Data; break;
            default: __assume(0);
            }
            break;
        default: __assume(0);
        }
    }
    {
        SSR* seg = s->seg;
        if ((s->flags & 0x20) == 0 || SSR_AT(seg, u8, 0x4c) == 7 || (s->flags & 0x20000000) != 0) {
            SsrSetAlignment(s);
            return;
        }
        if (cls == 4) {
            u32 key;
            if (SSR_AT(seg, char, 0x4d) != 0x1b)
                align = Seg_align;
            key = newkey();
            c = newcomdat(seg, ((((SSR_FUNC*)s)->flags50 & 0x880) != 0) + 1, s->name, "CODE", key, SSR_AT(seg, char, 0x4d));
            SSR_AT(c, u32, 0x43) = align;
            if (Ltcg != 0 && PogoFlag != 2)
                CgAddToOrderList(c);
            goto finish;
        }
    }
    {
        u32 key = newkey();
        int sel = (s->flags & 0x20000) ? 6 : (s->flags & 0x40000) ? 7 : 2;
        switch (SSR_AT(s->seg, char, 0x4d)) {
        case 0:  c = newcomdat(s->seg, sel, s->name, "CODE", key, 0); align = Seg_align; break;
        case 1:  type = 1;    what = "DATA";    break;
        case 0x3:  type = 3;    what = "BSS";     break;
        case 0x4:  type = 4;    what = "CONST";   break;
        case 0xb:  type = 0xb;  what = "TLS";     break;
        case 0x16:  type = 4;    what = "CALLSIG"; break;
        case 0x17:  type = 4;    what = "DESCR";   break;
        case 0x18:  type = 0x18; what = "RELWVM";  break;
        case 0x19:  type = 0x19; what = "IPMAP";   break;
        case 0x1d:
            if ((s->flags & 0x400000) != 0) {
                SSRLISTNODE* n = DynInitList;
                SSRLISTNODE** pp = &DynInitList;
                while (n->sym != s) {
                    pp = &n->next;
                    n = *pp;
                }
                s->seg = get_assocseg(n->other, s);
                if (n == DynInitList) {
                    DynInitList = n->next;
                    n->next = 0;
                } else {
                    MscListUnlink(&DynInitList, (void**)n);
                }
                n->next = DynInitFree;
                DynInitFree = n;
                SsrSetAlignment(s);
                return;
            }
            type = 0x1d;
            what = SSR_AT(s->seg, char*, 0x3b);
            break;
        case 0x1f: type = 0x1f; what = "NEP";     break;
        default: __assume(0);
        }
        c = newcomdat(s->seg, sel, s->name, what, key, type);
        if (c == 0) {
            SsrSetAlignment(s);
            return;
        }
        SSR_AT(c, u32, 0x43) = align;
    finish:
        SSR_AT(c, u8, 0x4b) = 1;
        {
            void* m = getmem(4, 8);
            c->seg = (SSR*)m;
            ((u32*)m)[1] = 0;
        }
        s->seg = c;
    }
    SsrSetAlignment(s);
}

// 0x10bbde50 newsym regs: cls ebx, pool eax, notC2 stack. A zeroed record of class cls, from the per-class free
// list when pool is 4. notC2 == 0 marks it c2-created (fl32 |= 0x10).
__declspec(noinline) SSR* __fastcall newsym(enum tagSSR_TYPE cls, enum tagMEMPOOL pool, int notC2)
{
    int sz = ssr_sizeof(cls);
    SSR* s;

    if (pool == 4 && SSR_FREE(cls) != 0) {
        s = SSR_FREE(cls);
        SSR_FREE(cls) = s->hashNext;
        if (cls == 2) {
            u16* keep = SSR_AT(s, u16*, 0x67);
            memset(s, 0, sz);
            SSR_AT(s, u16*, 0x67) = keep;
            if (keep != 0)
                *keep = 0;
        } else {
            memset(s, 0, sz);
        }
    } else {
        s = (SSR*)getmem(pool, sz);
    }
    s->cls = (u8)cls;
    s->module = Module;
    if (notC2 == 0)
        s->fl32 |= 0x10;
    if ((cls == 4 || cls == 0xe || cls == 0x10) && (Module->flags454 & 0x80) != 0)
        SSR_AT(s, void*, 0x4c) = getmem(4, 0x1d);
    return s;
}

// 0x10bbdef0 dupsym regs: s stack, pool edx. A copy of s (and of a function's COR extension) in the given pool.
SSR* __fastcall dupsym(SSR* s, enum tagMEMPOOL pool)
{
    u32 cls = s->cls;
    void* cor = 0;
    SSR* d;
    if (cls == 4) {
        if ((s->attr & 0x4000) != 0)
            cls = 0xe;
        else if ((s->attr & 0x8000) != 0)
            cls = 0x10;
    } else if (cls == 1 && (s->attr & 0x40000) != 0) {
        cls = 2;
    }
    d = newsym(cls, pool, 0);
    if (cls == 4 || cls == 0xe || cls == 0x10)
        cor = SSR_AT(d, void*, 0x4c);
    memcpy(d, s, ssr_sizeof(cls));
    if (cls == 4 || cls == 0xe || cls == 0x10)
        SSR_AT(d, void*, 0x4c) = cor;
    if (s->cls == 4 && SSR_AT(s, void*, 0x4c) != 0)
        memcpy(SSR_AT(d, void*, 0x4c), SSR_AT(s, void*, 0x4c), 0x1d);
    d->fl32 = (d->fl32 & ~0x10) | (s->fl32 & 0x10);
    return d;
}

// 0x10bbdfb0 symtablook regs: table ecx, key eax. Looks key up in table; an alias record (class 0x21) is resolved to
// the real symbol; with LTCG the module level goes through ModSymLook / the level-2 table. A miss in a
// function table retries the module table.
SSR* __fastcall symtablook(SSR** table, u32 key)
{
    u32 base = LtcgFirstKey;
    for (;;) {
        if (Ltcg == 0 || table != Symtab0) {
            SSR* p;
            for (p = table[key & 0x3ff]; p != 0; p = p->hashNext) {
                if (p->key == key) {
                    SSR* q;
                    u32 k2;
                    if (p->cls != 0x21)
                        return p;
                    k2 = p->aliasKey;
                    if (Ltcg != 0) {
                        if (k2 == 0) {
                            q = 0;
                        } else if (k2 < base) {
                            q = ModSymLook(k2, Module);
                        } else {
                            for (q = L2Symtab[((k2 >> 16) ^ k2) & 0x3fff]; q != 0 && q->key != k2; q = q->hashNext)
                                ;
                        }
                    } else {
                        for (q = Symtab0[k2 & 0x3ff]; q != 0 && q->key != k2; q = q->hashNext)
                            ;
                    }
                    if (q != 0)
                        return q;
                    if (Ltcg == 0 || (k2 != 0 && (Entry == 0 || Module == Entry->module))) {
                        if (Symtab != 0) {
                            for (q = Symtab[k2 & 0x3ff]; q != 0; q = q->hashNext) {
                                if (q->key == k2) {
                                    if (q->cls == 0x21)
                                        return symlook(q->aliasKey, Module);
                                    return q;
                                }
                            }
                        }
                    }
                    return 0;
                }
            }
        } else {
            SSR* q = (key >= base) ? ModL2SymLook(key) : ModSymLook(key, Module);
            if (q != 0)
                return q;
        }
        if (table == Symtab0)
            return 0;
        table = Symtab0;
    }
}

// 0x10bbe110 symlookglobal regs: key ecx, mod edx. Module-level lookup (through the LTCG tables under -LTCG).
SSR* __fastcall symlookglobal(unsigned long key, MODULE* mod)
{
    SSR* p;
    if (Ltcg == 0) {
        for (p = Symtab0[key & 0x3ff]; p != 0; p = p->hashNext)
            if (p->key == key)
                return p;
    } else if (key != 0) {
        if (LtcgFirstKey <= key)
            return ModL2SymLook(key);
        p = ModSymLook(key, mod);
        if (p != 0)
            return p;
    }
    return 0;
}

// 0x10bbe170 symlooklocal regs: table ecx, key edx, mod stack. The current function's table; an alias resolves
// through symlook.
SSR* __fastcall symlooklocal(unsigned long key, unsigned long unused, MODULE* mod)
{
    SSR* p;
    if (Symtab != 0) {
        for (p = Symtab[key & 0x3ff]; p != 0; p = p->hashNext) {
            if (p->key == key) {
                if (p->cls != 0x21)
                    return p;
                return symlook(p->aliasKey, mod);
            }
        }
    }
    return 0;
}

// 0x10bbe1b0 symlook regs: key ecx, mod edx. Global lookup, then the function's table (not for LTCG modules
// other than the one being compiled).
NOINL
__declspec(noinline) SSR* __fastcall symlook(unsigned long key, MODULE* mod)
{
    SSR* r = symlookglobal(key, mod);
    if (r == 0) {
        if (Ltcg != 0 && (key == 0 || (Entry != 0 && Entry->module != mod)))
            return 0;
        r = symlooklocal(key, 0, mod);
    }
    return r;
}
INL

// 0x10bbe1f0 SsrInitSymLookup regs: f esi, s ecx, key eax. Looks key up in f's table, or, when s belongs to
// another module, in the module table with Module switched to that module.
__declspec(noinline) SSR* __fastcall SsrInitSymLookup(FUNC* f, SSR* s, int key)
{
    SSR* r;
    if (Module == s->module)
        return symtablook(f->symtab, key);
    Module = s->module;
    r = symtablook(Symtab0, key);
    Module = f->entry->module;
    return r;
}

// 0x10bbe220 is_inlocalsymtab regs: s esi. 1 when s's key is in the current function's table (and not a global).
int __fastcall is_inlocalsymtab(SSR* s)
{
    SSR* p;
    SSR* isGlobal;
    if (Ltcg != 0)
        isGlobal = (SSR*)(LtcgFirstKey <= s->key);
    else
        isGlobal = symtablook(Symtab0, s->key);
    if (isGlobal == 0) {
        for (p = Symtab[s->key & 0x3ff]; p != 0; p = p->hashNext)
            if (p->key == s->key)
                return 1;
    }
    return 0;
}

// 0x10bbe280 newlabel. A fresh label SSR (c2-created, subclass ' ') in the current function's table, numbered
// from LabelCounter.
SSR_LABEL* __fastcall newlabel(void)
{
    SSR_LABEL* l = (SSR_LABEL*)getmem(0, ssr_sizeof(3));
    MODULE* m = Module;
    u32 k;
    SSR** t;

    l->fl32 |= 0x10;
    l->cls = 3;
    l->module = m;
    l->subcls = 0x20;
    k = Key;
    if (k == 0)
        fatal(0x37);
    Key = k + 1;
    l->key = k;
    t = Symtab;
    l->module = m;
    l->hashNext = t[k & 0x3ff];
    t[k & 0x3ff] = (SSR*)l;
    SsrFixAaAddressed((SSR*)l);
    if (l->cls == 4)
        SsrTryAddEntryPredefinedInfo((SSR*)l);
    l->number = LabelCounter++;
    return l;
}

// 0x10bbe310 funcnewlabel regs: f eax. newlabel in f's symbol table.
__declspec(noinline) SSR_LABEL* __fastcall funcnewlabel(FUNC* f)
{
    SSR** saved = Symtab;
    SSR_LABEL* l;
    Symtab = f->symtab;
    l = newlabel();
    Symtab = saved;
    return l;
}

// 0x10bbe330 newnametab: newnametabwithname with no name.
__declspec(noinline) SSR* __fastcall newnametab(SSR** tab, int basetype, int size, int sclass, int pool, int segclass, int flags, int align)
{
    return newnametabwithname(0, tab, basetype, size, (unsigned short)sclass, segclass, (enum tagMEMPOOL)pool, flags,
                              (unsigned char)align);
}

// 0x10bbe360 newnametabwithname. Makes a c2-created data symbol (name may be 0) with the given base type, size,
// storage class (3 = parameter), segment class, and alignment (0 = natural), and enters it in tab.
__declspec(noinline) SSR* __fastcall newnametabwithname(char* name, SSR** tab, unsigned int basetype, long size, unsigned short sclass,
                                   enum tagMEMPOOL pool, int segclass, unsigned long flags, unsigned char align)
{
    int sz;
    SSR* s;
    SSR* r;
    u32 a;
    NOINL
    sz = ssr_sizeof(1);
    INL

    if (pool == 4 && SSR_FREE(1) != 0) {
        s = SSR_FREE(1);
        SSR_FREE(1) = s->hashNext;
        memset(s, 0, sz);
    } else {
        s = (SSR*)getmem(pool, sz);
    }
    s->name = name;
    s->module = Module;
    a = (((((u32)sclass & 7) << 9) | ((u32)segclass & 0xf)) << 5) | (basetype & 0x1f) | (s->attr & 0xfffc3e00);
    s->cls = 1;
    s->subcls = 0x26;
    s->size = size;
    s->attr = a;
    s->flags = flags | 0x2000;
    if (Key == 0)
        fatal(0x37);
    s->key = Key++;
    SSR_AT(s, u16, 0x58) = 1;
    if (align == 0) {
        int n = 0;
        u32 sz2 = size;
        if ((int)sz2 >= 8)
            sz2 = 8;
        while ((sz2 >>= 1) != 0)
            n++;
        s->attr = ((((u32)n << 25) ^ a) & 0x1e000000) ^ a;
    } else {
        s->attr2 |= 0x10;
        s->attr = ((((u32)(u8)(align - 1)) << 25 ^ a) & 0x1e000000) ^ a;
    }
    r = putsym(tab, s);
    if (sclass != 3) {
        SsrSegmap(r);
        if ((r->flags & 0x480) == 0)
            datalloc(r);
    } else {
        SsrAlignParam(r);
    }
    if (tab != Symtab0 && sclass != 3) {
        SSRLISTNODE* n = (SSRLISTNODE*)getmem(0, 8);
        n->sym = r;
        n->next = NewSyms;
        NewSyms = n;
    }
    r->module = Module;
    return r;
}

// 0x10bbe4f0 LookupFilenameString regs: name stack. The unique record for a (wide) file name in the 0x7ff-bucket
// FileNameTab, made on first use.
FILENAMESTRINGITEM* __fastcall LookupFilenameString(unsigned short* name)
{
    u32 h = ModHashFileName(name);
    FILENAMESTRINGITEM** pp = &FileNameTab[h % 0x7ff];
    FILENAMESTRINGITEM* p;

    for (p = *pp; p != 0; pp = &p->next, p = *pp) {
        if (p->hash == h && wcscmp((wchar_t*)name, (wchar_t*)p->name) == 0)
            return p;
    }
    p = (FILENAMESTRINGITEM*)getmem(4, 0x10);
    *pp = p;
    {
        int n = ((int)wcslen((wchar_t*)name) + 1) * 2;
        unsigned short* copy = (unsigned short*)getmem(4, n);
        memcpy(copy, name, n);
        p->name = copy;
    }
    p->hash = h;
    p->bytes = 0;
    return p;
}

// 0x10bbe5e0 insertfilename regs: hash ecx, len/kind stack. Enters the file name just read (Tmp_bufname, key
// LastFileKey) in the module's 0x7f-bucket file table; the (len, kind, bytes) hash blob is shared by every
// file of the same name.
void __fastcall insertfilename(unsigned char* hash, SSR* unused, unsigned char len, unsigned char kind)
{
    unsigned short wname[0x108];
    FILEENT* e = (FILEENT*)getmem(4, 0x10);
    FILENAMESTRINGITEM* item;
    unsigned char* b;
    u32 bucket;

    e->key = LastFileKey;
    MultiByteToWideChar(0xfde9, 0, Tmp_bufname, -1, wname, 0x104);
    item = LookupFilenameString(wname);
    e->name = item->name;
    b = item->bytes;
    if (b != 0 && b[0] == len && b[1] == kind && memcmp(hash, b + 2, len) == 0) {
        e->hash = b;
    } else {
        b = (unsigned char*)getmem(4, len + 2);
        memcpy(b + 2, hash, len);
        b[0] = len;
        b[1] = kind;
        e->hash = b;
        item->bytes = b;
    }
    {
        const u32 nbuckets = 0x7f;
        bucket = LastFileKey % nbuckets;
    }
    e->next = MOD_AT(Module, FILEENT*, 0x3c + bucket * 4);
    MOD_AT(Module, FILEENT*, 0x3c + bucket * 4) = e;
}

// 0x10bbe780 getfilename regs: key ecx. The current module's file entry with that key (must exist).
FILEENT* __fastcall getfilename(unsigned long key)
{
    FILEENT* e = MOD_AT(Module, FILEENT**, 0x3c)[key % 0x7f];
    while (e->key != key)
        e = e->next;
    return e;
}

// 0x10bbe7c0 libname regs: name stack. The library-reference data symbol for a (wide) name: found in LibTab (0x80
// slots, open addressing by ModHashName) or made in Symtab0 and entered.
SSR* __fastcall libname(char* name, unsigned int basetype, long size)
{
    u32 h = ModHashName(name) & 0x7f;
    u32 i = h;
    for (;;) {
        SSR* s = LibTab[i];
        if (s == 0) {
            size_t len;
            char* copy;
            s = newnametabwithname(name, Symtab0, basetype, size, 2, 4, 2, 0, 0);
            if ((s->attr & 0x1e0) != 0x40)
                s->flags |= 0x2000;
            LibTab[i] = s;
            len = strlen(name) + 1;
            copy = (char*)getmem(4, len);
            memcpy(copy, name, len);
            s->name = copy;
            s->subcls = 0x59;
            to_be_emitted_aux(s, 0);
            return s;
        }
        if (wcscmp((wchar_t*)s->name, (wchar_t*)name) == 0) {
            to_be_emitted_aux(s, 1);
            return s;
        }
        i = (i + 1) & 0x7f;
        if (i == h)
            ICE(0x137f);
    }
}

// 0x10bbe910 libentry regs: name stack. The function SSR for a library entry point name: found in LibTab or made
// (class 4, external, in Symtab0). A new one that is not defined in this link is an error under LTCG (C1: unresolved
// external) and otherwise gets instantiated in the call graph.
#pragma inline_depth(0)
SSR* __fastcall libentry(char const* name, enum tagSSR_TYPE type, int a3)
{
    u32 h = ModHashName(name) & 0x7f;
    u32 i = h;
    for (;;) {
        u32 off = i * 4;
        SSR* s = *(SSR**)((char*)LibTab + off);
        if (s == 0) {
            size_t len;
            char* copy;
            u32 a;
            s = newsym(4, 4, 1);
            s->cls = 4;
            if (Key == 0)
                fatal(0x37);
            s->key = Key++;
            len = strlen(name) + 1;
            copy = (char*)getmem(4, len);
            memcpy(copy, name, len);
            s->fl32 &= 0xfc;
            s->module = Module;
            s->name = copy;
            s->flags = 0;
            s->attr = (s->attr & 0xfffffe87) | 0x80087;
            if (Ltcg != 0) {
                s = ModPutSsr(s);
            } else {
                s->hashNext = Symtab0[s->key & 0x3ff];
                Symtab0[s->key & 0x3ff] = s;
            }
            SsrFixAaAddressed(s);
            if (s->cls == 4)
                SsrTryAddEntryPredefinedInfo(s);
            a = s->attr;
            if ((a & 0x1e0) != 0x80) {
                if ((((SSR_FUNC*)s)->flags50 & 2) == 0) {
                    if (Ltcg != 0 && (((SSR_FUNC*)s)->flags50 & 0x20) == 0 && a3 == 0) {
                        SSR* t = ((a & 0x400) != 0) ? get_nonimport(s) : s;
                        error(0x10c, und_namew(t, 0), s->module->objName);
                    }
                    CgMarkInstantiateAndPropagate(s, 1);
                    s->flags |= 0x2000;
                } else if ((s->flags & 0x2000) == 0) {
                    SSR* t = ((a & 0x400) != 0) ? get_nonimport(s) : s;
                    error(0x10c, und_namew(t, 0), s->module->objName);
                }
            }
            s->attr |= 0x2000;
            if ((s->attr & 0x400) == 0)
                *(SSR**)((char*)LibTab + off) = s;
            else
                *(SSR**)((char*)LibTab + off) = get_nonimport(s);
            to_be_emitted(s);
            return s;
        }
        if (strcmp(s->name, name) == 0) {
            if ((s->attr & 0x800) == 0)
                return s;
            return get_import(s);
        }
        i = (i + 1) & 0x7f;
        if (i == h)
            ICE(0x13cd);
    }
}
#pragma inline_depth()

// 0x10bbeb80 remove_libentry regs: s eax. Clears s's slot in LibTab.
void __fastcall remove_libentry(SSR* s)
{
    u32 i;
    if ((s->attr & 0x400) != 0)
        s = get_nonimport(s);
    for (i = 0; i < 0x80; i++) {
        if (LibTab[i] == s) {
            LibTab[i] = 0;
            return;
        }
    }
}

// 0x10bbebc0 foreach_ssr regs: cur eax, table stack. Iterator over a symbol table: cur == 0 starts, otherwise
// returns the symbol after cur (must be the one last returned from the same table), 0 at the end.
SSR* __fastcall foreach_ssr(SSR** table, SSR* cur)
{
    if (cur == 0) {
        foreach_ssr_ix = -1;
        foreach_ssr_saved_ssr = 0;
        foreach_ssr_saved_symtab = table;
    } else {
        SSR* n;
        if (foreach_ssr_saved_ssr != cur || foreach_ssr_saved_symtab != table)
            ICE(0x14aa);
        n = cur->hashNext;
        if (n != 0) {
            foreach_ssr_saved_ssr = n;
            return n;
        }
    }
    for (;;) {
        int ix = ++foreach_ssr_ix;
        if (ix >= 0x400)
            return 0;
        if (table[ix] != 0) {
            foreach_ssr_saved_ssr = table[ix];
            return foreach_ssr_saved_ssr;
        }
    }
}

// 0x10bbec50 (static, unnamed) walk_syms_call_adaptor: the callback that turns walk_syms_with_context's (ctx, sym) call
// into fn(sym) when ctx is itself a function pointer.
// @ 0x10bbec50 walk_syms_call_adaptor
void __fastcall walk_syms_call_adaptor(void (__fastcall *fn)(SSR*), SSR* s)
{
    fn(s);
}

// 0x10bbec60 walk_syms_with_context regs: local eax. Calls fn(ctx, sym) for every symbol of the module table
// (local == 0; through the level-2 tables under LTCG) or of the current function's table.
__declspec(noinline) void __fastcall walk_syms_with_context(void (__fastcall *fn)(void*, SSR*), int local, void* ctx)
{
    SSR** tab;
    SSR* cur;
    if (Ltcg != 0 && local == 0) {
        ModWalkL2SymsWithContext(fn, ctx);
        return;
    }
    if (local == 0) {
        tab = Symtab0;
    } else {
        tab = Symtab;
        if (tab == 0)
            return;
    }
    foreach_ssr_saved_ssr = 0;
    foreach_ssr_saved_symtab = tab;
    foreach_ssr_ix = 0;
    do {
        if (tab[foreach_ssr_ix] != 0) {
            cur = foreach_ssr_saved_ssr = tab[foreach_ssr_ix];
            while (cur != 0) {
                SSR* next = foreach_ssr(tab, cur);
                fn(ctx, cur);
                cur = next;
            }
            return;
        }
        foreach_ssr_ix++;
    } while (foreach_ssr_ix < 0x400);
}

// 0x10bbed10 read_initil regs: none. Reads the 'i' (initializer) IL stream of every module that has one.
void __fastcall read_initil(void)
{
    for (Module = ModListHead; Module != 0; Module = Module->next) {
        Modulename = Module->name;
        if ((Module->flags444 & 4) == 0) {
            ILMAP* m = ModGetILMap(&Module->il[3], Module->ltcgFile, Module->ltcgObj, 3);
            process_initil(m);
        }
    }
}

// 0x10bbed80 process_initil regs: m stack. Reads the records of the initializer stream: 0/0x15 = an initializer
// (key, size, value nodes) -> put_init, 10 = a code initializer -> obj_initializer, 0x13 = switch to another
// stream (PCH / LTCG section), 9/0xc skipped, 0xf/-1 = end.
void __fastcall process_initil(ILMAP* m)
{
    PIlPtr = (ILMAP*)m;
    while (m->cur < m->base + m->aux) {
        int rec = *(char*)m->cur;
        INITIL* i;
        PIlPtr = (ILMAP*)m;
        m->cur++;
        switch (rec) {
        case 0: case 0x15: {
            signed char c;
            i = new_init((enum INIT_TYPE)rec);
            i->key = keyread();
            c = *(signed char*)m->cur++;
            if (c == -0x80) {
                i->size = *(int*)m->cur;
                m->cur += 4;
            } else {
                i->size = c;
            }
            init_values(i);
            put_init(i);
            break;
        }
        case 9:
            keyread();
            break;
        case 10:
            i = new_init((enum INIT_TYPE)rec);
            i->key = 0;
            i->size = loread();
            init_values(i);
            obj_initializer(i);
            free_init(i);
            break;
        case 0xc:
            m->cur++;
            break;
        case 0x13: {
            // switch streams: the next records are at offset `off` in the module's PCH/LTCG file
            signed char c = *(signed char*)m->cur++;
            u32 off;
            PCHFILE* pf;
            if (c == -0x80) {
                off = *(u32*)m->cur;
                m->cur += 4;
            } else {
                off = c;
            }
            pf = SSR_AT(Module, PCHFILE*, 0x2a4);
            if (pf->mod != 0) {
                MODULE* saved = Module;
                Module = pf->mod;
                m = ModGetILMap(&Module->il[6], Module->ltcgFile, Module->ltcgObj, 7);
                m->cur = m->base + off;
                Module = saved;
            } else {
                if (pf->il.base == 0) {
                    ModPchAdjustPath((PCHFILELIST*)pf);
                    if (Ltcg == 0) {
                        ilmap_open(L"", (unsigned short*)pf->name, &pf->il);
                    } else {
                        pf->il.base = (u8*)LtcgMapFile((unsigned short*)pf->name, (unsigned*)&pf->il.aux, 1);
                        pf->il.cur = pf->il.base;
                        if (pf->il.base == 0) {
                            ilmap_error((unsigned short*)pf->name, GetLastError());
                            ilmap_open(L"", (unsigned short*)pf->name, &pf->il);
                        }
                    }
                }
                pf->il.cur = pf->il.base + off;
                m = &pf->il;
            }
            continue;
        }
        case -1: case 0xf:
            return;
        default:
            ICE(0x155a);
        }
    }
}

// 0x10bbed80's helper view: INITIL node access. Value nodes (kind 1-5, 8, 0x10, 0x14) share the record layout:
// +8 form/key, +0xc length (short) or offset, +0xe data (inline bytes, or a pointer when form == 6), +0x1a count.
#define IV_LEN(n)   (*(short*)((char*)(n) + 0xc))
#define IV_DATA(n)  ((u8*)(n) + 0xe)
#define IV_DATAP(n) (*(u8**)((char*)(n) + 0xe))
#define IV_CNT(n)   (*(u32*)((char*)(n) + 0x1a))

// reads a length that is one signed byte, or 0x80 + a 16-bit value
static int InitReadLen16(void)
{
    char* p = (char*)PIlPtr->cur;
    signed char c = *p;
    PIlPtr->cur = (u8*)(p + 1);
    if (c == -0x80) {
        int v = (short)((u8)p[1] | ((u8)p[2] << 8));
        PIlPtr->cur = (u8*)(p + 3);
        return v;
    }
    return c;
}

// 0x10bbf080 init_values regs: head stack. Reads the value records of one initializer (up to kind 7) and chains
// them as head's value nodes: 1/3/5 scalar or byte-string data, 2/0x14 address of a symbol + offset, 4/8 small
// values, 0xb counted string, 0x10 bit-field pairs, 6 closes a run of adjacent string pieces (5) that are joined.
#pragma inline_depth(1)
void __fastcall init_values(INITIL* head)
{
    INITIL* owner = head;       // node whose `next` the next value node is linked to
    INITIL* run = 0;            // the first string piece (kind 5 run) being joined
    int joining = 0;
    int kind = *(*(char**)PIlPtr)++;

    if (kind == 7)
        return;
    for (;;) {
        INITIL* n;
        if (kind == 6) {
            joining = 0;
            owner->child = run;
            owner = run;
            run = 0;
            goto next_kind;
        }
        n = new_init((enum INIT_TYPE)kind);
        switch (kind) {
        case 1:
            IV_CNT(n) = 1;
            goto scalar;
        case 2: case 0x14:
            *(u32*)((char*)n + 8) = keyread();
            *(u32*)((char*)n + 0xc) = loread();
            *((u8*)n + 0x10) = *(*(u8**)PIlPtr)++;
            break;
        case 3:
            IV_CNT(n) = 1;
            goto string;
        case 4:
            *((u8*)n + 8) = *(*(u8**)PIlPtr)++;
            break;
        case 5: {
            char c;
            IV_CNT(n) = loread();
            c = *(*(char**)PIlPtr)++;
            joining = 1;
            if (c != 1 && c != 3)
                ICE(0x157c);
            n->kind = 1;
            if (c != 1)
                goto string;
            goto scalar;
        }
        case 8:
            *(u32*)((char*)n + 8) = loread();
            break;
        case 0xb: {
            int len;
            u8* d;
            n->kind = 1;
            IV_CNT(n) = 1;
            *(u32*)((char*)n + 8) = 6;
            len = InitReadLen16();
            IV_LEN(n) = (short)(len + 2);
            d = (u8*)getmem(7, len + 2);
            IV_DATAP(n) = d;
            d[0] = (u8)len;
            d[1] = (u8)(len >> 8);
            nread(len, d + 2);
            break;
        }
        case 0x10: {
            // bit-field: a list of (byte, byte) pairs ended by kind 0x11, then the usual form/size record
            INITIL** pp = (INITIL**)((char*)n + 0x1a);
            int k = 0x10;
            while (k != 0x11) {
                INITIL* pr = (INITIL*)getmem(4, 0x1e);
                *pp = pr;
                *((u8*)pr + 4) = *(*(u8**)PIlPtr)++;
                *((u8*)pr + 5) = *(*(u8**)PIlPtr)++;
                k = *(*(char**)PIlPtr)++;
                pp = (INITIL**)pr;
            }
            goto scalar;
        }
        default:
            ICE(0x1633);
        scalar:
            *(u32*)((char*)n + 8) = *(*(char**)PIlPtr)++;
            IV_LEN(n) = (short)*(*(char**)PIlPtr)++;
            switch (IV_LEN(n)) {
            case 1: *IV_DATA(n) = *(*(u8**)PIlPtr)++; break;
            case 2: *(u16*)IV_DATA(n) = shread(); break;
            case 4: *(u32*)IV_DATA(n) = loread(); break;
            case 8: ((u32*)IV_DATA(n))[0] = loread(); ((u32*)IV_DATA(n))[1] = loread(); break;
            default: __assume(0);
            }
            break;
        string: {
            int pool = 4;
            INITIL* m;
            int len;
            u8* d;
            u32 i;
            for (m = SSR_AT(Module, INITIL*, 0x38); m != 0; m = (INITIL*)m->child) {
                INITIL* v;
                for (v = m->child; v != 0; v = v->child)
                    if (*(u32*)((char*)v + 8) == head->key) {
                        pool = 7;
                        goto got_pool;
                    }
            }
        got_pool:
            n->kind = 1;
            len = InitReadLen16();
            IV_LEN(n) = (short)len;
            d = (u8*)getmem(pool, (short)len);
            IV_DATAP(n) = d;
            for (i = (u16)IV_LEN(n); i != 0; i--)
                *d++ = *(*(u8**)PIlPtr)++;
            *(u32*)((char*)n + 8) = 6;
            break;
        }
        }
        if (joining) {
            if (run != 0) {
                // join this piece onto the run's first piece
                u8* src1;
                u8* src2;
                u8* buf;
                int len1, len2;
                if (run->kind != 1)
                    ICE(0x1640);
                src1 = (*(int*)((char*)run + 8) == 6) ? IV_DATAP(run) : IV_DATA(run);
                src2 = (*(int*)((char*)n + 8) == 6) ? IV_DATAP(n) : IV_DATA(n);
                len1 = IV_LEN(run);
                len2 = (u16)IV_LEN(n);
                buf = (u8*)getmem(4, len2 + len1);
                memcpy(buf, src1, len1);
                memcpy(buf + len1, src2, IV_LEN(n));
                IV_LEN(run) = (short)(IV_LEN(run) + IV_LEN(n));
                *(u32*)((char*)run + 8) = 6;
                IV_DATAP(run) = buf;
                free_init(n);
            } else {
                run = n;
            }
        } else {
            owner->child = n;
            owner = n;
            if (run != 0)
                ICE(0x1638);
        }
    next_kind:
        kind = *(*(char**)PIlPtr)++;
        if (kind == 7)
            return;
    }
}
#pragma inline_depth()

// 0x10bbf5c0 find_initil regs: key eax, mod stack. The initializer record for symbol key (every record is on the
// module's list, sorted by offset); a fatal error when there is none. Under LTCG a record keyed by a level-1 key is
// rekeyed to its level-2 key when that is what is asked for.
INITIL* __fastcall find_initil(unsigned long key, MODULE* mod)
{
    INITIL** tab;
    INITIL* p;
    u32 base = LtcgFirstKey;

    if (Ltcg == 0) {
        tab = &InitListHead;
    } else if (key < base) {
        SSR* s = ModSymLook(key, mod);
        tab = (INITIL**)((char*)mod + 0x10);
        if (s != 0)
            key = s->key;
    } else {
        SSR* s;
        for (s = L2Symtab[((key >> 16) ^ key) & 0x3fff]; s != 0; s = s->hashNext)
            if (s->key == key)
                break;
        tab = (INITIL**)((char*)s->module + 0x10);
    }
    for (p = *tab;; p = (INITIL*)p->link) {
        u32 k2;
        if (p == 0)
            ICE(0x1693);
        if (p->key == key)
            return p;
        if (Ltcg != 0 && base <= key && p->key < base && (k2 = ModGetL2KeyFromL1Key(p->key, mod)) != 0 && k2 == key) {
            p->key = k2;
            return p;
        }
    }
}

// 0x10bbf690 put_init regs: i stack. Enters initializer i in the module's list (sorted by offset, skipping runs of
// non-initializer records); binds it to its symbol (SSR+0x33). Segments (class 9) collect their initializers on
// Module+0x38; initializers of function-typed symbols (class 8) are dropped (returns 0).
INITIL* __fastcall put_init(INITIL* i)
{
    MODULE* mod = Module;
    int ltcg = Ltcg;
    INITIL** head;
    INITIL** tail;
    SSR* s;
    INITIL* p;
    u32 key;

    if (ltcg == 0) {
        head = &InitListHead;
        tail = &InitListTail;
    } else {
        tail = (INITIL**)((char*)mod + 0x14);
        head = (INITIL**)((char*)mod + 0x10);
    }
    key = i->key;
    s = symlookglobal(key, mod);
    if (s == 0) {
        if (ltcg == 0 || (key != 0 && (Entry == 0 || Entry->module == mod))) {
            s = symlooklocal(key, 0, mod);
            ltcg = Ltcg;
        } else {
            s = 0;
        }
    }
    if (s != 0) {
        if (s->cls == 9) {
            INITIL* q = SSR_AT(Module, INITIL*, 0x38);
            if (q != 0) {
                while (q->link != 0)
                    q = (INITIL*)q->link;
                q->link = (void*)i;
            } else {
                SSR_AT(Module, INITIL*, 0x38) = i;
            }
            SSR_AT(s, INITIL*, 0x33) = i;
            return i;
        }
        if (s->cls == 8) {
            free_init(i);
            return 0;
        }
    }
    if (ltcg != 0) {
        if (s != 0) {
            if (s->module != Module) {
                free_init(i);
                return 0;
            }
            i->key = s->key;
            goto have_sym;
        }
        goto from_tail;
    }
have_sym:
    if (s == 0 || SSR_AT(s, INITIL*, 0x33) == 0)
        goto from_tail;
    for (p = *head; p != 0; p = *head) {
        if (p->key == i->key)
            goto insert;
        head = (INITIL**)&p->link;
    }
    goto link_tail;
from_tail:
    if (*tail != 0)
        head = (INITIL**)&(*tail)->link;
insert:
    p = *head;
    if (p != 0) {
        void* afterp = p->link;
        int off = i->size;
        int poff = p->size;
        while ((*head)->size <= off) {
            INITIL* q;
            head = (INITIL**)&(*head)->child;
            for (q = *head; q != 0; q = q->child) {
                if (q->kind == 0 || q->kind == 0x15)
                    break;
                head = &q->child;
            }
            if (*head == 0)
                break;
        }
        if (*head != 0) {
            INITIL* last = i->child;
            INITIL* q;
            for (q = last->child; q != 0; q = q->child)
                last = q;
            last->child = *head;
        }
        if (off < poff) {
            i->link = afterp;
            (*head)->link = 0;
        }
    }
link_tail:
    *head = i;
    if (s == 0 || SSR_AT(s, INITIL*, 0x33) == 0) {
        INITIL* q;
        *tail = i;
        for (q = (INITIL*)i->link; q != 0; q = (INITIL*)q->link)
            *tail = (INITIL*)(*tail)->link;
    }
    if (s != 0) {
        SSR_AT(s, INITIL*, 0x33) = i;
        s->module = Module;
        if (s->seg != 0 && SSR_AT(s->seg, u8, 0x4d) == 0x1d)
            SsrAddInitializerSyms(s);
    }
    return i;
}

// 0x10bbf8c0 new_init regs: kind esi. A zeroed initializer record (from the free list, else getmem(4, 0x1e)).
INITIL* __fastcall new_init(enum INIT_TYPE kind)
{
    INITIL* n = InitFreeList;
    if (n != 0) {
        InitFreeList = (INITIL*)n->link;
        memset(n, 0, 0x1e);
    } else {
        n = (INITIL*)getmem(4, 0x1e);
    }
    n->kind = kind;
    return n;
}

// 0x10bbf900 free_init regs: i eax. Returns i and everything chained from it (via the child links) to the free list.
void __fastcall free_init(INITIL* i)
{
    INITIL* n;
    if (i == 0)
        return;
    n = (INITIL*)InitFreeList;
    do {
        INITIL* cur = i;
        i = i->child;
        cur->link = (void*)n;
        n = cur;
    } while (i != 0);
    InitFreeList = n;
}

// 0x10bbf930 is_globsym regs: s eax. 1 when s is a module-level symbol.
int __fastcall is_globsym(SSR* s)
{
    if (Ltcg != 0)
        return LtcgFirstKey <= s->key;
    return symtablook(Symtab0, s->key) != 0;
}

// 0x10bbf960 is_entrypoint_helper regs: s eax, wide stack. 1 when the function s (defined) is named like one of the
// entry points: main/WinMain/... (list MainNames), or wmain/wWinMain/... (WideMainNames) when wide is set.
int __fastcall is_entrypoint_helper(SSR* s, int wide)
{
    typedef unsigned char (__stdcall* cdn_fn)(const char*, char*, unsigned);
    int i;
    char** list;
    char* name;

    if (s->cls != 4 || (s->attr & 0x4000) == 0)
        return 0;
    if ((s->flags & 0x200000) != 0) {
        char* buf = (char*)getmem(7, (int)strlen(s->name) + 1);
        if (((cdn_fn)ConvertDName)(s->name, buf, 0x14c))
            name = buf;
        else
            name = s->name;
    } else {
        name = s->name;
    }
    list = (wide == 0) ? MainNames : WideMainNames;
    for (i = 0; list[i] != 0; i++)
        if (strcmp(name, list[i]) == 0)
            return 1;
    return 0;
}

// 0x10bbfa30 remove_processed_initializers regs: mod esi, clear stack. Drops the entries of mod's emit list whose
// initializer has been done (flags bit 0) or whose symbol has been emitted; with clear, forgets the symbol of the rest.
void __fastcall remove_processed_initializers(MODULE* mod, unsigned char clear)
{
    EMITNODE* n;
    for (n = MOD_AT(mod, EMITNODE*, 0x28); n != 0; n = n->next) {
        INITIL* i = n->init;
        if ((i->flags & 1) == 0 && (i->sym == 0 || (i->sym->fl32 & 3) == 0)) {
            if (clear != 0)
                i->sym = 0;
        } else {
            if (n->prev != 0)
                n->prev->next = n->next;
            else
                MOD_AT(mod, EMITNODE*, 0x28) = n->next;
            if (n->next != 0)
                n->next->prev = n->prev;
            else
                MOD_AT(mod, EMITNODE*, 0x2c) = n->prev;
        }
    }
}

// marks a defined, still-unemitted function reachable (and its callees) the way the initializer scan needs
static void InitMarkFuncWanted(SSR* f)
{
    SSR_FUNC* fn = (SSR_FUNC*)f;
    if (Ltcg == 0) {
        CGNODE* cg;
        fn->flags50 |= 0x20;
        cg = (CGNODE*)fn->cg;
        if (CGnodes != 0 && cg != 0) {
            CGEDGE* e;
            for (e = SSR_AT(cg, CGEDGE*, 0xc); e != 0; e = e->next) {
                SSR* callee = (SSR*)SSR_AT(e->node, SSR_FUNC*, 4);
                if ((callee->attr & 0x400) == 0 && (((SSR_FUNC*)callee)->flags50 & 0x20) == 0)
                    CgMarkInstantiateAndPropagate(callee, 0);
            }
        }
    } else if (SSR_AT(f, void*, 0x4c) != 0 && (f->attr & 0x10000) != 0) {
        fn->flags50 |= 0x20;
    }
}

// 0x10bbfa90 initializers_available regs: s stack. 1 when every symbol that s's initializer refers to (kind
// 2/0x14/0x16 value nodes) can be emitted before it: refs to defined functions of the initializer segment mark the
// function wanted; other refs are checked recursively (and queued with to_be_emitted).
int __fastcall initializers_available(SSR* s)
{
    INITIL* init;
    MODULE* mod;
    SSR* seg;
    INITIL* v;

    if (s->cls != 1 || (s->flags & 0x480) == 0)
        return 1;
    init = SSR_AT(s, INITIL*, 0x33);
    mod = s->module;
    if (init == 0) {
        init = find_initil(s->key, mod);
        SSR_AT(s, INITIL*, 0x33) = init;
    }
    seg = s->seg;
    for (v = init->child; v != 0; v = v->child) {
        if (v->kind == 2 || v->kind == 0x14 || v->kind == 0x16) {
            u32 key = *(u32*)((char*)v + 8);
            SSR* r = symlookglobal(key, mod);
            if (r == 0) {
                if (Ltcg != 0) {
                    if (key == 0)
                        return 0;
                    if (Entry != 0 && Entry->module != mod)
                        return 0;
                }
                r = symlooklocal(key, 0, mod);
            }
            if (r == 0)
                return 0;
            if ((r->cls == 4 || r->cls == 1) && (r->attr & 0x400) != 0)
                r = get_nonimport(r);
            if (r->cls == 4 && (r->attr & 0x4000) != 0 && (((SSR_FUNC*)r)->flags50 & 2) == 0 &&
                SSR_AT(seg, char, 0x4d) == 0x1d) {
                if ((((SSR_FUNC*)r)->flags50 & 0x20) == 0)
                    InitMarkFuncWanted(r);
                return 0;
            }
            if ((r->fl32 & 4) == 0) {
                int ok;
                r->fl32 |= 4;
                ok = initializers_available(r);
                r->fl32 &= 0xfb;
                if (ok == 0)
                    return 0;
                to_be_emitted(r);
                if (r->cls == 4 && (r->attr & 0x4000) != 0 && (r->attr & 0x400) == 0 &&
                    (((SSR_FUNC*)r)->flags50 & 0x20) == 0)
                    InitMarkFuncWanted(r);
            }
        }
    }
    return 1;
}

// 0x10bbfcb0 consider_initializer regs: s stack, mod edx. Called for a symbol that has to be emitted: marks it
// (to_be_emitted_aux) and follows the symbols its initializer refers to (kinds 2/0x14/0x16); under managed code a
// function ref is replaced by the descriptor / unmanaged thunk symbol. A defined function gets its
// "wanted" flag and its callees are instantiated.
void __fastcall consider_initializer(SSR* s, MODULE* mod)
{
    if ((s->fl32 & 3) != 0)
        return;
    to_be_emitted_aux(s, 0);
    if (s->cls == 1) {
        INITIL* init;
        INITIL* v;
        int ikind;
        if ((s->flags & 0x480) == 0)
            return;
        init = SSR_AT(s, INITIL*, 0x33);
        if (init == 0) {
            init = find_initil(s->key, mod);
            SSR_AT(s, INITIL*, 0x33) = init;
        }
        ikind = init->kind;
        for (v = init->child; v != 0; v = v->child) {
            if (v->kind == 2 || v->kind == 0x14 || v->kind == 0x16) {
                SSR* r = symlook(*(u32*)((char*)v + 8), mod);
                SSR* t = r;
                if (r->cls == 4 && ikind != 0x15 && v->kind != 0x16 &&
                    (((char)Module->flags454 < 0) || (FWvmManagedNative != 0 && Wvm_flag == 0)) &&
                    v->kind != 0x14 && ((Module->flags454 & 0x40) != 0 || (r->attr & 0x90000) == 0)) {
                    if ((r->flags & 0x200000) != 0 || (SSR_AT(r, u8, 0x39) & 1) != 0) {
                        SSR* d = CiGetFormalDescrSym((SSR_FUNC*)r, (r->attr >> 14) & 1);
                        if ((r->attr & 0x8000) != 0) {
                            u32 k2 = ((SSR_FUNC*)r)->flags50;
                            SSR_AT(d, u32, 0x3f) = k2;
                            WvmLoGetFuncDescrSym(symlookglobal(k2, d->module), 0);
                        }
                        t = d;
                        if ((r->attr & 0x4000) != 0 && (r->flags & 0xc) != 0xc && (SSR_AT(d, u8, 0x39) & 1) != 0 &&
                            (SSR_AT(d, u8, 0x8e) & 0x80) != 0 && (t = SSR_AT(d, SSR*, 0x9c)) == 0) {
                            WvmMdMakeUnmanagedThunkNativeEntry(d);
                            t = SSR_AT(d, SSR*, 0x9c);
                        }
                    }
                    *(u32*)((char*)v + 8) = t->key;
                }
                if ((t->cls == 4 || t->cls == 1) && (t->attr & 0x400) != 0)
                    t = get_nonimport(t);
                if ((t->fl32 & 4) == 0)
                    consider_initializer(t, t->module);
            }
        }
    } else if (s->cls == 4 && (s->attr & 0x4000) != 0 && (s->attr & 0x400) == 0 &&
               (((SSR_FUNC*)s)->flags50 & 0x20) == 0) {
        InitMarkFuncWanted(s);
    }
}

// 0x10bbff70 init_object_is_zero regs: v stack. 1 when the value node v (form 1-4 scalar, 5 inline bytes, 6 pointer to
// bytes) is all zero; never for managed-code modules.
int __fastcall init_object_is_zero(INITIL* v)
{
    int i;
    int acc;
    if ((Module->flags444 & 4) != 0)
        return 0;
    switch (*(int*)((char*)v + 8)) {
    case 1: case 2: case 3: case 4:
        switch ((u16)IV_LEN(v)) {
        case 1: return *IV_DATA(v) == 0;
        case 2: return *(short*)IV_DATA(v) == 0;
        case 4: return *(int*)IV_DATA(v) == 0;
        case 8:
            if (((int*)IV_DATA(v))[0] == 0 && ((int*)IV_DATA(v))[1] == 0)
                return 1;
        }
        break;
    case 5:
        acc = 0;
        for (i = 0; i < (u16)IV_LEN(v); i++)
            acc |= (char)IV_DATA(v)[i];
        return acc == 0;
    case 6:
        acc = 0;
        for (i = 0; i < (u16)IV_LEN(v); i++)
            acc |= (char)IV_DATAP(v)[i];
        return acc == 0;
    }
    return 0;
}

// 0x10bc0080 identify_initsyms regs: none. Finds which initializers are ready: per module (all modules under LTCG,
// in two passes) marks their syms used and builds the ready-symbol list.
SYMLIST* __fastcall identify_initsyms(SYMLIST* list)
{
    MODULE* m = ModListHead;
    if (Ltcg != 0) {
        for (Module = m; Module != 0; Module = Module->next) {
            Modulename = Module->name;
            InitMarkReadySymsWasUsed();
        }
        for (Module = ModListHead; Module != 0; Module = Module->next) {
            Modulename = Module->name;
            list = InitBuildReadySymList(list);
        }
    } else {
        InitMarkReadySymsWasUsed();
        return InitBuildReadySymList(list);
    }
    return list;
}

// 0x10bc0110 InitAddToEmitList regs: mod esi, i edi. Appends initializer i to mod's emit list (once).
void __fastcall InitAddToEmitList(INITIL* i, MODULE* mod)
{
    EMITNODE* n;
    if ((i->flags & 2) != 0)
        return;
    n = (EMITNODE*)getmem(4, 0x10);
    if (MOD_AT(mod, EMITNODE*, 0x2c) != 0)
        MOD_AT(mod, EMITNODE*, 0x2c)->next = n;
    if (MOD_AT(mod, EMITNODE*, 0x28) == 0)
        MOD_AT(mod, EMITNODE*, 0x28) = n;
    n->init = i;
    n->prev = MOD_AT(mod, EMITNODE*, 0x2c);
    n->next = 0;
    n->f0c = 0;
    MOD_AT(mod, EMITNODE*, 0x2c) = n;
    i->flags |= 2;
}

// 0x10bc0160 InitFindGlobalReadySyms regs: none. For each initializer of the module not done yet: binds it to its
// symbol, and either queues the symbol for emission (when its own initializers are available) or considers it.
#pragma inline_depth(0)
void __fastcall InitFindGlobalReadySyms(void)
{
    INITIL* i = (Ltcg == 0) ? InitListHead : MOD_AT(Module, INITIL*, 0x10);
    MODULE* mod = Module;
    while (i != 0) {
        Module = mod;
        if ((i->flags & 1) == 0) {
            SSR* s;
            if (i->sym != 0)
                ICE(0x1a34);
            s = symlookglobal(i->key, mod);
            if (s == 0) {
                if (Ltcg != 0 && (i->key == 0 || (Entry != 0 && Entry->module != mod)))
                    goto next;
                s = symlooklocal(i->key, 0, mod);
            }
            if (s != 0) {
                i->sym = s;
                if ((s->cls == 4 || s->cls == 1) && (s->attr & 0x400) != 0)
                    s = get_nonimport(s);
                if ((s->fl32 & 4) == 0) {
                    if ((s->flags & 0x60) != 0x20) {
                        int ok;
                        s->fl32 |= 4;
                        ok = initializers_available(s);
                        s->fl32 &= 0xfb;
                        if (ok == 0) {
                            InitAddToEmitList(i, Module);
                            goto next;
                        }
                        goto consider;
                    }
                } else {
                consider:
                    if (SSR_AT(s->seg, char, 0x4d) != 0x1d && (s->cls != 1 || (s->flags & 0x4000) == 0))
                        consider_initializer(s, s->module);
                }
            }
        }
    next:
        i = (INITIL*)i->link;
        mod = Module;
    }
    Module = mod;
}
#pragma inline_depth()

// 0x10bc0280 InitMarkReadySymsWasUsed regs: none. For each entry of the module's emit list not done yet, finds its
// symbol and (when not yet emitted/queued and its initializers are available) considers it.
#pragma inline_depth(0)
void __fastcall InitMarkReadySymsWasUsed(void)
{
    EMITNODE* n;
    for (n = MOD_AT(Module, EMITNODE*, 0x28); n != 0; n = n->next) {
        INITIL* i = n->init;
        SSR* s;
        if ((i->flags & 1) != 0)
            continue;
        s = i->sym;
        if (s == 0) {
            s = symlookglobal(i->key, Module);
            if (s == 0) {
                if (Ltcg != 0 && (i->key == 0 || (Entry != 0 && Entry->module != Module)))
                    continue;
                s = symlooklocal(i->key, 0, Module);
            }
            if (s == 0)
                continue;
            i->sym = s;
        }
        if ((s->cls == 4 || s->cls == 1) && (s->attr & 0x400) != 0)
            s = get_nonimport(s);
        if ((s->fl32 & 3) == 0) {
            if ((s->fl32 & 4) == 0) {
                if ((s->flags & 0x60) != 0x20) {
                    int ok;
                    s->fl32 |= 4;
                    ok = initializers_available(s);
                    s->fl32 &= 0xfb;
                    if (ok == 0)
                        continue;
                } else {
                    continue;
                }
            }
            if (s->cls != 1 || (s->flags & 0x4000) == 0)
                consider_initializer(s, s->module);
        }
    }
}

// 0x10bc0370 InitBuildReadySymList regs: tail stack. Builds the list of symbols whose initializers are ready to be
// emitted (appended to *tail). All-zero initializers of plain data are dropped and the symbol goes back to .bss.
#pragma inline_depth(0)
SYMLIST* __fastcall InitBuildReadySymList(SYMLIST* tail)
{
    MODULE* mod = Module;
    SYMLIST** last = &tail;
    EMITNODE* n;

    for (n = MOD_AT(mod, EMITNODE*, 0x28); n != 0; n = n->next) {
        INITIL* i = n->init;
        SSR* s;
        Module = mod;
        if ((i->flags & 1) != 0)
            goto next;
        s = i->sym;
        if (s == 0) {
            s = symlookglobal(i->key, mod);
            if (s == 0) {
                if (Ltcg != 0 && (i->key == 0 || (Entry != 0 && Entry->module != mod)))
                    goto next;
                s = symlooklocal(i->key, 0, mod);
            }
            if (s == 0)
                goto next;
        }
        if (s->cls == 1 && (s->flags & 0x4000) != 0)
            goto next;
        if ((s->cls == 4 || s->cls == 1) && (s->attr & 0x400) != 0)
            s = get_nonimport(s);
        if ((s->fl32 & 4) != 0 && (s->fl32 & 3) == 0) {
            u32 b = (s->attr >> 5) & 0xf;
            if ((b == 1 || b == 4) && (s->attr & 0x1c000) != 0x10000 && (s->flags & 0x1200) == 0 &&
                ((s->flags & 0x20) == 0 || (SSR_AT(s->seg, u8, 0x4e) & 1) == 0)) {
                INITIL* v;
                for (v = i->child; v != 0; v = v->child) {
                    switch (v->kind) {
                    case 1: case 0x10:
                        if (init_object_is_zero(v) == 0)
                            goto not_zero;
                        break;
                    case 4: case 8:
                        break;
                    default:
                        goto not_zero;
                    }
                }
                s->flags &= 0xfffffb7f;
                s->seg = 0;
                SsrSegmap(s);
                datalloc(s);
                i->flags |= 1;
                goto next;
            }
        not_zero: {
                SYMLIST* nd = (SYMLIST*)getmem(7, 8);
                nd->sym = (SYM*)s;
                nd->next = *last;
                *last = nd;
                last = &nd->next;
            }
        }
    next:;
        mod = Module;
    }
    Module = mod;
    return tail;
}
#pragma inline_depth()

// 0x10bc0530 BinHeaderGetIl regs: out esi. Maps the named IL section ("gl", ...) of the current module's PDB into *out.
void __fastcall BinHeaderGetIl(const char* name, ILMAP* out)
{
    u32 size;
    u8* p = (u8*)GetMoreIL(SSR_AT(Module, tagILPDB*, 0x2c8), (char*)name, &size);
    out->cur = p;
    out->base = p;
    out->aux = size;
}

// 0x10bc0560 ProcessSegmentInits regs: none. For a module whose segments carry initializers (Module+0x38: records
// bound to class-9 symbols): writes the bytes of each referenced initializer into the object file at the
// segment symbol's current offset (padding with zeros), then retires the record.
void __fastcall ProcessSegmentInits(void)
{
    INITIL* n = SSR_AT(Module, INITIL*, 0x38);
    while (n != 0) {
        INITIL* next = (INITIL*)n->link;
        SSR* seg = symlook(n->key, Module);
        INITIL* c;
        INITIL* top;
        INITIL* it;
        for (c = n->child; c != 0; c = c->child) {
            it = find_initil(*(u32*)((char*)c + 8), Module);
            if (Obj_name != 0) {
                u32 len = (u16)IV_LEN(it->child);
                u8* data = IV_DATAP(it->child);
                u32 sectid;
                VIRTSECT* vs;
                u32 off;
                if (SSR_AT(seg, u32, 0x4f) == 0)
                    coff_sectid(seg);
                sectid = SSR_AT(seg, u32, 0x4f);
                vs = VirtSectLookup(sectid);        // radix lookup in VirtSectTab (inlined in c2)
                if (vs != 0 && (vs->flags & 2) != 0) {
                    CurrentIfile = vs->parent->ifile;
                    CurrentVirtSect = vs;
                    CurrentSectid = sectid;
                }
                off = CoffGetOffset(sectid);
                if (off < (u32)seg->offset)
                    CoffWriteConstByte(seg->offset - off, 0);
                if (RecordChecksum != 0) {
                    if (RecordChecksum != 1)
                        fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\coffemit.c", 0x711);
                    if (CurrentVirtSect != 0)
                        CurrentVirtSect->checksum = SigForPbCb(data, len, CurrentVirtSect->checksum);
                }
                IfilePutNbytes(data, len);
                seg->offset += len;
            }
        }
        free_init(SSR_AT(Module, INITIL*, 0x38));
        top = it;
        {
            SSR* s2 = symlook(top->key, Module);
            top->flags |= 1;
            top->sym = s2;
        }
        SSR_AT(Module, INITIL*, 0x38) = next;
        n = next;
    }
}

// 0x10bc08c0 SsrAddToDynamicInit regs: s stack. Pushes s on the module's list of data with dynamic initializers
// (Module+0x20, list nodes from FreeGAllocSymList).
void __fastcall SsrAddToDynamicInit(SSR* s)
{
    SYMLIST* n = FreeGAllocSymList;
    if (n != 0) {
        FreeGAllocSymList = n->next;
        n->next = 0;
        n->sym = 0;
    } else {
        n = (SYMLIST*)getmem(4, 8);
    }
    n->sym = (SYM*)s;
    n->next = MOD_AT(Module, SYMLIST*, 0x20);
    MOD_AT(Module, SYMLIST*, 0x20) = n;
}

// 0x10bc0900 SsrEmitDelayedInit regs: none. At the end of the compile: joins every module's delayed emit list
// (+0x30) onto its emit list (+0x28), runs the "start code, data cache opt, symbols, initializers, print" sequence for
// the dynamic initializers, then per module for the data initialised dynamically and last EncEmitGlobalInitializers.
void __fastcall SsrEmitDelayedInit(void)
{
    MODULE* m;
    SYMLIST* l;
    SYMLIST* it;
    int hasDyn;

    for (m = ModListHead; m != 0; m = m->next) {
        Modulename = m->name;
        if (MOD_AT(m, void*, 0x28) == 0) {
            MOD_AT(m, void*, 0x28) = MOD_AT(m, void*, 0x30);
        } else {
            *(void**)MOD_AT(m, void*, 0x2c) = MOD_AT(m, void*, 0x30);
        }
        if (MOD_AT(m, void*, 0x30) != 0)
            MOD_AT(m, void*, 0x2c) = MOD_AT(m, void*, 0x34);
    }
    Module = ModListHead;
    if (Module != 0) {
        l = EncAllocInitSymbols(0, 0);
        obj_startcode();
        data_cache_opt(MOD_AT(Module, DATALIST*, 0x18));
        obj_symbols();
        for (it = l; it != 0; it = it->next)
            obj_initializer(SSR_AT(it->sym, INITIL*, 0x33));
        LiPrintInitSyms(l);
        obj_stopcode();
        for (m = ModListHead; m != 0; m = m->next) {
            Modulename = m->name;
            MOD_AT(m, u32, 0x18) = 0;
            MOD_AT(m, u32, 0x1c) = 0;
        }
    }
    Module = ModListHead;
    if (Module != 0) {
        do {
            SYMLIST* n;
            Modulename = Module->name;
            hasDyn = 0;
            for (n = MOD_AT(Module, SYMLIST*, 0x20); n != 0; n = n->next) {
                SSR* s = (SSR*)n->sym;
                s->flags &= 0xffffbfff;
                if ((s->flags & 0x80) == 0)
                    datalloc(s);
                else
                    hasDyn = 1;
                to_be_emitted(s);
            }
            MscAllocateSegments(0);
            m = Module;
            MOD_AT(m, void*, 0x20) = 0;
            if (Nerrors == 0) {
                for (n = MOD_AT(m, SYMLIST*, 0x24); n != 0; n = n->next)
                    ;
            }
            if (MOD_AT(m, void*, 0x24) != 0 || hasDyn) {
                l = EncAllocInitSymbols(0, 0);
                obj_startcode();
                data_cache_opt(MOD_AT(Module, DATALIST*, 0x18));
                obj_symbols();
                for (it = l; it != 0; it = it->next)
                    obj_initializer(SSR_AT(it->sym, INITIL*, 0x33));
                LiPrintInitSyms(l);
                obj_stopcode();
                for (m = ModListHead; m != 0; m = m->next) {
                    Modulename = m->name;
                    MOD_AT(m, u32, 0x18) = 0;
                    MOD_AT(m, u32, 0x1c) = 0;
                }
                m = Module;
            }
            MOD_AT(m, void*, 0x24) = 0;
            Module = m->next;
        } while (m->next != 0);
        Module = 0;
    }
    EncEmitGlobalInitializers();
}

// 0x10bc0ad0 SsrAddInitializerSyms regs: s eax. For data of this module with a dynamic initializer (flags 0x400000):
// records its segment in InitSegList (unless it is a -Gy COMDAT) and inserts s in the module's initializer list
// (Module+0x24), ordered so that symbols whose first symbolic reference is a function that is not yet "wanted"
// go last.
void __fastcall SsrAddInitializerSyms(SSR* s)
{
    SYMLIST* n;
    SYMLIST** pp;

    if (s->module != Module || s->cls != 1 || (s->flags & 0x400000) == 0)
        return;
    if ((s->flags & 0x20) == 0) {
        SSR* seg = s->seg;
        if (SsrFindInitializerSeg(seg) == 0) {
            INITSEGNODE* is = (INITSEGNODE*)getmem(4, 8);
            is->seg = seg;
            is->next = InitSegList;
            InitSegList = is;
        }
    }
    n = FreeGAllocSymList;
    if (n != 0) {
        FreeGAllocSymList = n->next;
        n->next = 0;
        n->sym = 0;
    } else {
        n = (SYMLIST*)getmem(4, 8);
    }
    n->sym = (SYM*)s;
    if (MOD_AT(Module, SYMLIST*, 0x24) == 0) {
        MOD_AT(Module, SYMLIST*, 0x24) = n;
        return;
    }
    {
        SSR* fs = SsrInitGetFirstSymbolic(s);
        SYMLIST* last = 0;
        if (((SSR_FUNC*)fs)->flags50 & 1) {
            pp = (SYMLIST**)((char*)Module + 0x24);
            while (*pp != 0) {
                SYMLIST* cur = *pp;
                fs = SsrInitGetFirstSymbolic((SSR*)cur->sym);
                if (((SSR_FUNC*)fs)->flags50 & 1) {
                    last = cur;
                    pp = &cur->next;
                } else {
                    n->next = cur;
                    *pp = n;
                    return;
                }
            }
            n->next = last->next;
            last->next = n;
        } else {
            // append at the end
            for (last = MOD_AT(Module, SYMLIST*, 0x24); last->next != 0; last = last->next)
                ;
            n->next = last->next;
            last->next = n;
        }
    }
}

// 0x10bc0c00 SsrInitGetFirstSymbolic regs: s stack. The symbol that s's initializer starts by pointing at (first value
// node of kind 2/0x14), or 0.
SSR* __fastcall SsrInitGetFirstSymbolic(SSR* s)
{
    INITIL* init = SSR_AT(s, INITIL*, 0x33);
    INITIL* v;
    MODULE* mod;
    u32 key;
    SSR* r;
    if (init == 0)
        return 0;
    v = init->child;
    if (v->kind != 2 && v->kind != 0x14)
        return 0;
    mod = s->module;
    key = *(u32*)((char*)v + 8);
    r = symlookglobal(key, mod);
    if (r == 0) {
        if (Ltcg != 0 && (key == 0 || (Entry != 0 && Entry->module != mod)))
            return 0;
        r = symlooklocal(key, 0, mod);
    }
    return r;
}

// 0x10bc0c60 SsrSortInitializerEvalOrder regs: first stack, last stack. Puts the functions that are dynamic
// initializers (chain `first`, linked through SSR_FUNC.entryNext) after `last` in Eentry_list in the order of the
// modules' initializer lists, sorted by segment name.
void __fastcall SsrSortInitializerEvalOrder(SSR* first, SSR* last)
{
    MODULE* saved = Module;
    ORDERNODE* head = 0;        // sorted list of (sym) nodes
    ORDERNODE* ins = 0;         // where the last node went in
    SSR_FUNC* chain = (SSR_FUNC*)first;
    SSR_FUNC* tail = (SSR_FUNC*)last;

    for (Module = ModListHead; Module != 0; Module = Module->next) {
        SYMLIST* n;
        Modulename = Module->name;
        for (n = MOD_AT(Module, SYMLIST*, 0x24); n != 0; n = n->next) {
            ORDERNODE* at = ins;
            ORDERNODE* nn;
            if (ins != 0) {
                char* name = (char*)((SSR*)n->sym)->seg->name;
                while (((SSR*)at->sym)->seg->name != name) {
                    int c = strcmp((char*)((SSR*)at->sym)->seg->name, name);
                    if (c <= 0 || (at = at->prev) == 0)
                        break;
                }
            }
            nn = (ORDERNODE*)getmem(7, 0xc);
            nn->sym = (SSR*)n->sym;
            nn->prev = at;
            if (at == 0) {
                if (head != 0) {
                    nn->next = head;
                    head->prev = nn;
                }
                head = nn;
            } else {
                nn->next = at->next;
                if (at->next != 0)
                    at->next->prev = nn;
                at->next = nn;
            }
            if (at == ins)
                ins = nn;
        }
    }
    Module = saved;
    for (; head != 0; head = head->next) {
        INITIL* init = SSR_AT(head->sym, INITIL*, 0x33);
        if (init != 0) {
            INITIL* v = init->child;
            if (v->kind == 2 || v->kind == 0x14) {
                MODULE* mod = head->sym->module;
                u32 key = *(u32*)((char*)v + 8);
                SSR* t = symlookglobal(key, mod);
                if (t == 0) {
                    if (Ltcg != 0 && (key == 0 || (Entry != 0 && Entry->module != mod)))
                        continue;
                    t = symlooklocal(key, 0, mod);
                    if (t == 0)
                        continue;
                }
                {
                    SSR_FUNC* f = (SSR_FUNC*)t;
                    SSR_FUNC* p;
                    if (f == chain) {
                        chain = chain->entryNext;
                        p = f;
                    } else {
                        SSR_FUNC* prev = chain;
                        do {
                            p = prev;
                            prev = p->entryNext;
                        } while (prev != f);
                        p->entryNext = f->entryNext;
                        if (f->entryNext != 0)
                            f->entryNext->entryPprev = &p->entryNext;
                    }
                    if (Eentry_list == 0) {
                        Eentry_list = f;
                        f->entryPprev = &Eentry_list;
                    } else {
                        tail->entryNext = f;
                        f->entryPprev = &tail->entryNext;
                    }
                    tail = f;
                }
            }
        }
    }
    if (chain != 0) {
        if (Eentry_list != 0) {
            tail->entryNext = chain;
            chain->entryPprev = &tail->entryNext;
        } else {
            Eentry_list = chain;
            chain->entryPprev = &Eentry_list;
        }
    }
}

// 0x10bc0f50 SsrOrderInitializer regs: none. When the first module has initializers: moves the dynamic-initializer
// functions (flags 0x400000) of Eentry_list to a chain of their own and has them sorted back in by
// SsrSortInitializerEvalOrder.
void __fastcall SsrOrderInitializer(void)
{
    SSR_FUNC** link;
    SSR_FUNC* cur;
    SSR_FUNC* first = 0;
    SSR_FUNC* lastInit = 0;
    SSR_FUNC* lastReg = 0;

    if (Eentry_list == 0 || (ModListHead->flags444 & 4) != 0 || ModListHead->initList == 0)
        return;
    link = &Eentry_list;
    cur = Eentry_list;
    while (cur != 0) {
        if ((cur->flags & 0x400000) != 0) {
            *link = cur->entryNext;                 // out of Eentry_list, onto the initializer chain
            if (first != 0)
                lastInit->entryNext = cur;
            else
                first = cur;
            lastInit = cur;
        } else {
            link = &cur->entryNext;
            lastReg = cur;
        }
        cur = cur->entryNext;
    }
    lastInit->entryNext = 0;
    SsrSortInitializerEvalOrder((SSR*)first, (SSR*)lastReg);
}

// 0x10bc0fd0 SsrRemoveFromSymList regs: list ecx, s edx. Unlinks the node of s from the list; returns it.
SYMLIST* __fastcall SsrRemoveFromSymList(SYMLIST** list, SSR* s)
{
    SYMLIST* n = *list;
    if (n == 0)
        goto done;
    do {
        if (n->sym == (SYM*)s)
            break;
        list = &n->next;
        n = n->next;
    } while (n != 0);
    if (n == 0)
        return 0;
    n = *list;
    *list = n->next;
    n->next = 0;
done:
    return n;
}

// 0x10bc1000 SsrRemoveFromGAllocSymList regs: s stack, list ecx. Unlinks the node of s and frees it to
// FreeGAllocSymList; 1 when it was there.
int __fastcall SsrRemoveFromGAllocSymList(SSR* s, SYMLIST** list)
{
    SYMLIST* n = *list;
    SYMLIST* cur;
    if (n == 0)
        return 0;
    for (;;) {
        cur = n;
        if (cur->sym == (SYM*)s)
            break;
        n = cur->next;
        list = &cur->next;
        if (n == 0)
            return 0;
    }
    n = *list;
    *list = n->next;
    n->next = 0;
    if (cur != 0) {
        cur->next = FreeGAllocSymList;
        FreeGAllocSymList = cur;
        return 1;
    }
    return 0;
}

// 0x10bc1040 GetCorMethodSym (cdecl). The library entry for a managed-code helper method name ("Class::name(sig)"),
// defining the method in the module's metadata emitter the first time (token stored in the entry's COR extension).
SSR* __cdecl GetCorMethodSym(unsigned short const* name, unsigned short const* cls, char kind, char* a4,
                             CORSIG* sig, int nargs, ...)
{
    char pretty[0x400 + 4];
    char* nm;
    SSR* e;
    int *va = &nargs;

    nm = IMetaMakePrettyName(cls, name);
    if (a4 != 0) {                      // a suffix that tells overloads apart
        if (_snprintf_s(pretty, 0x400, -1, "%s(%s)", nm, a4) < 1)
            ICE(0x1d7c);
        nm = pretty;
    }
    e = libentry(nm, 0, 0);
    if ((e->flags & 0x200000) == 0) {
        u8* blob = (u8*)_alloca(0x400);
        int n, k;
        int token;
        long hr;
        blob[0] = 0;
        switch (kind) {
        case 0: case 1: case 2: case 4: case 5:
            blob[0] = 0x20;
        }
        blob[1] = (u8)nargs;
        if ((u32)sig->len + 2 > 0x3ff)
            ICE(0x1da3);
        memcpy(blob + 2, sig->data, sig->len);
        n = sig->len + 2;
        for (k = 0; k < nargs; k++)
            n += WvmWriteSig(blob + n, (SYM*)va[1 + k], 0x3ff - n);
        hr = (*(long (__stdcall **)(void*, int, const unsigned short*, void*, int, int*))
              (*(char**)SSR_AT(Module, void*, 0x2f8) + 0x38))(SSR_AT(Module, void*, 0x2f8),
                                                               IMetaClassToken((CILMETASCOPE*)((char*)Module + 0x2dc), cls), name, blob, n, &token);
        if (hr < 0)
            fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\imeta.cpp", 0x222);
        e->flags |= 0x20000c;
        SSR_AT(e, void*, 0x4c) = getmem(4, 0x1d);
        SSR_AT(SSR_COR(e), u8, 0x14) = kind;
        SSR_AT(SSR_COR(e), int, 0x10) = token;
    }
    return e;
}

// 0x10bc1220 ReadCorSig regs: isGlobal stack?, pool stack. Reads a signature (length byte, or 32-bit when
// CorSigLenIsLong, then the bytes) into pool memory. In a function (isGlobal == 0) with the shared-signature IL
// format, the key read names a module symbol whose signature is reused.
CORSIG* __fastcall ReadCorSig(int pool, int isGlobal)
{
    int n;
    CORSIG* c;
    u8* d;
    if (isGlobal == 0 && SsrSharedCorSig != 0) {
        SSR* s = symtablook(Symtab0, keyread());
        c = SSR_AT(s, CORSIG*, 0x4f);
    } else {
        if (CorSigLenIsLong != 0)
            n = loread();
        else {
            signed char* q = (signed char*)PIlPtr->cur;
            signed char v = *q;
            PIlPtr->cur = (u8*)(q + 1);
            n = v;
        }
        c = (CORSIG*)getmem(pool, n + 4);
        c->len = n;
        d = c->data;
        if (n > 0) {
            int i = n;
            do {
                u8 ch = *(*(u8**)PIlPtr)++;
                *d++ = ch;
            } while (--i);
        }
    }
    return c;
}

// 0x10bc12b0 SsrTryAddEntryPredefinedInfo regs: s stack. Looks the function's name up in DecNameInfoTbl (7 entries:
// exact or prefix, case-sensitive or not) and ORs in the flags the entry carries (known runtime/CRT functions).
void __fastcall SsrTryAddEntryPredefinedInfo(SSR* s)
{
    DECNAMEINFO* e;
    char* name;
    if (s->cls != 4)
        return;
    name = s->name;
    if (name == 0)
        return;
    for (e = DecNameInfoTbl; e < DecNameInfoTbl + 7; e++) {
        int match;
        if (e->prefix == 0) {
            if (e->caseSens == 0)
                match = (_stricmp(e->name, name) == 0);
            else
                match = (strcmp(e->name, name) == 0);
        } else {
            size_t n = strlen(e->name);
            if (e->caseSens == 0)
                match = (_strnicmp(e->name, name, n) == 0);
            else
                match = (strncmp(e->name, name, n) == 0);
        }
        if (match) {
            if (e->orFlags != 0)
                s->flags |= e->orFlags;
            if (e->orAttr2 != 0)
                SSR_AT(s, u8, 0x3b) |= e->orAttr2;
            if (e->stop != 0)
                return;
        }
    }
}

// 0x10bc13e0 findsym regs: name stack. The function SSR (class 4) called name: scan of the module table, or the
// level-2 name table under LTCG.
SSR* __fastcall findsym(char const* name)
{
    u32 h = ModHashName(name);
    if (Ltcg != 0) {
        NAMENODE* n;
        for (n = L2NameSymtab[((h >> 16) ^ h) % 0x3e81]; n != 0; n = n->next)
            if (n->sym->cls == 4 && strcmp(n->sym->name, name) == 0)
                return n->sym;
        return 0;
    } else {
        SSR** b;
        for (b = Symtab0; (int)b < (int)(Symtab0 + SSR_BUCKETS); b++) {
            SSR* p;
            for (p = *b; p != 0; p = p->hashNext)
                if (p->cls == 4 && strcmp(p->name, name) == 0)
                    return p;
        }
        return 0;
    }
}

// 0x10bc14d0 SSGetUnameW regs: s eax. The name of s (UTF-8) as UTF-16 in Tmp_wbufname.
__declspec(noinline) unsigned short* __fastcall SSGetUnameW(SSR* s)
{
    MultiByteToWideChar(0xfde9, 0, s->name, -1, Tmp_wbufname, 0x1020);
    return Tmp_wbufname;
}

// 0x10bc1500 RefTIHashTabFunc regs: x ecx. The identity hash of the referenced-type-index table.
unsigned long __fastcall RefTIHashTabFunc(unsigned long x)
{
    return x;
}
