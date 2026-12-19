// c2.dll misc.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\misc.obj)
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996)
#define ICE_FILE C2_SRCDIR L"misc.c"

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
// INITIL (getmem(4, 0x1e)): unaligned fields past types.h's aligned ones (cf. p2symtab IV_DATA/IV_CNT)
#define INITIL_SIZE   0x1e
#define INIT_DATA(i)  ((u8*)(i) + 0xe)          // inline value bytes
#define INIT_V0(i)    AT32(i, 0xe)
#define INIT_V1(i)    AT32(i, 0x12)
#define INIT_CNT(i)   AT32(i, 0x1a)             // repeat count
// TUPLE accessors [il.h]
#define T_NEXT(t)   ((t)->u.h.next)
#define T_PREV(t)   ((t)->u.ins.prev)
#define T_OP(t)     ((t)->u.h.opcode)
#define T_KIND(t)   ((t)->u.h.kind)
#define T_TY(t)     ((t)->u.h.type)
#define T_IFLAGS(t) ((t)->u.h.iflags)
#define T_SRC(t)    ((t)->u.instr.src)
#define T_DST(t)    ((t)->u.instr.dst)
#define T_LINE(t)   ((t)->u.ins.line)
#define T_BLOCK(t)  ((t)->u.ins.x20.bb)
#define L_SYM(l)    ((l)->u.sym.u.sym)
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
// an unconditional jump (no condition-code setters and no conditional opcode)
#define IS_JMP(t)   (T_KIND(t) == TK_BRANCH && AT32(t, 0x30) == 0 && T_OP(t) != 0x2c6 && \
                     (T_OP(t) <= 0x315 || T_OP(t) >= 0x477 || T_OP(t) == 0x381 || T_OP(t) == 0x399 || \
                      T_OP(t) == 0x408 || T_OP(t) == 0x409))
// control does not reach the next tuple: a jump, a switch, or (without SEH) an OPJMP-class instruction of kind 0x10
#define ENDS_FLOW(t) ((T_IFLAGS(t) & 1) != 0 && \
                      (IS_JMP(t) || T_KIND(t) == TK_SWITCH || (SdsuIsValid == 0 && T_KIND(t) == 0x10)))
#define LASTBLK(f)  ((BLOCK*)(f)->fg->g.last)
#define FOR_ALL_SYMS(sy) \
    for (pool_ = BESymTab->poolHead; pool_ != 0; pool_ = pool_->next) \
        for ((sy) = (SYM*)&pool_->slot[0]; (sy) < (SYM*)pool_->bump; (sy)++) \
            if ((sy)->kind != SK_FREE)

static SYMPOOL* pool_;                     // FOR_ALL_SYMS iterator

// 10b97df0  MscProcessSwitches: parse the p2 command line into MainMod and the option globals
void __fastcall MscProcessSwitches(void)
{
    wchar_t* path;
    wchar_t* cur;
    int rc;
    unsigned fl;
    unsigned __int64 diag;
    wchar_t* endp;
    wchar_t badopt[2];
    wchar_t badbuf[0x3fe];
    wchar_t baseName[0x100];
    wchar_t listName[0x104];

    badopt[0] = 0;
    badopt[1] = 0;
    memset(badbuf, 0, 0x7fc);
    memset(&MainMod, 0, 0x458);
    DAT_10d19460 = 0;
    DAT_10d19464 = 0;
    DAT_10d1946c = 0;
    DAT_10d19468 = 0;
    DAT_10d19478 = 0;
    DAT_10d19474 = 0;
    DAT_10d0d174 = 1;
    DAT_10d0d164 = 0;
    DAT_10d0d168 = 1;
    Synchronous_EH = 0;
    CodeInComdat = 0;
    DAT_10d1942c = 7;
    DAT_10d19480 = -1;
    DAT_10d1947c = 0;
    LibSrchFlg = 1;
    DAT_10d0d170 = 0;
    DAT_10d0d16c = 0;
    CodeBasedStrings = 0;
    ExtNamLen = 0x101e;
    ForceVC6Debug = 0;
    DAT_10d0d130 = 0;
    DAT_10d0d13c = 0;
    DAT_10d0d144 = 0;
    DAT_10d0d148 = 0;
    DAT_10d0d14c = 0;
    DAT_10d0d154 = 1;
    DAT_10d0d158 = 1;
    MnUnmRatioFileName = 0;
    CluiPath = 0;
    DAT_10d0d188 = 0;
    DAT_10d19448 = 0;
    DAT_10d19444 = 0;
    DAT_10d0d150 = 0;
    DAT_10d19440 = 0;
    DAT_10d1943c = 0;
    DAT_10d19430 = 0;
    LibLd = 0; LibL = 0; LibTd = 0; LibT = 0; LibDd = 0; LibD = 0;

    for (;;) {
        Argc--;
        if (Argc > 0)
            Argv++;
        rc = crack_cmd(p2tab, 0, 0, Argc > 0 ? *Argv : 0);
        if (rc == 0)
            break;
        if (rc == 6)
            wcsncpy_s(badopt, 0x400, DAT_10d0d178, (size_t)-1);
        if (DAT_10d0d120 != 0)
            MscProcessPchMap();
    }
    if (badopt[0] != 0)
        fatal(7, badopt, L"p2");
    if (ExtNamLen > 0x101e)
        ExtNamLen = 0x101e;
    // each name is limited to 0x104 characters (C1xxx 0x51)
    if (Basename != 0) {
        if (wcslen((wchar_t*)Basename) > 0x103) {
            ((wchar_t*)Basename)[0x103] = 0;
            fatal(0x51, Basename, 0x104);
        }
    }
    if (Obj_name != 0) {
        if (wcslen(Obj_name) > 0x103) {
            Obj_name[0x103] = 0;
            fatal(0x51, Obj_name, 0x104);
        }
    }
    if (DAT_10d19468 != 0) {
        if (wcslen(DAT_10d19468) > 0x103) {
            DAT_10d19468[0x103] = 0;
            fatal(0x51, DAT_10d19468, 0x104);
        }
    }
    if (DAT_10d19470 != 0) {
        path = DAT_10d19470;
        DAT_10d19470 = (wchar_t*)getmem(4, 0x208);
        _wfullpath(DAT_10d19470, path, 0x104);
        if (DAT_10d19470 != 0 && wcslen(DAT_10d19470) > 0x103) {
            DAT_10d19470[0x103] = 0;
            fatal(0x51, DAT_10d19470, 0x104);
        }
    }
    if (PDBName != 0) {
        if (wcslen(PDBName) > 0x103) {
            PDBName[0x103] = 0;
            fatal(0x51, PDBName, 0x104);
        }
    }
    if (DAT_10d1943c != 0)
        DAT_10d19440 = 0;
    PogoNoMDSThunks |= FPogoKmode;
    if (PogoDisableCompletely == 0) {
        if (DAT_10d1948c != 0) {
            PogoMasterFlag = 2;
            PogoFilename = DAT_10d1948c;
        } else if (DAT_10d19484 != 0) {
            PogoMasterFlag = 2;
            PogoIncrementalAllowed = 1;
            PogoFilename = DAT_10d19484;
        } else if (DAT_10d19488 != 0) {
            FPogoOverride = 1;
            PogoFilename = DAT_10d19488;
        } else if (DAT_10d19490 != 0) {
            PogoMasterFlag = 1;
            PogoFilename = DAT_10d19490;
        }
        check_filename(PogoFilename, 0);
        if (HaveOpenMP != 0 && PogoMasterFlag != 0)
            fatal(0x136);
    }
    if (CIl_List != 0)
        Ltcg = 1;
    if (DAT_10d0d164 == 0)
        ForceVC6Debug = 1;
    if (ForceVC6Debug != 0) {
        EnC_build = 0;
        EnC_rebuild = 0;
    }
    MainMod.listingName = DAT_10d19468;
    fl = ((((((((((LibSrchFlg & 1) * 2 | DAT_10d1947c & 1) * 2 | CodeInComdat & 1) * 2 |
                Synchronous_EH & 1) * 2 | DAT_10d0d168 & 1) * 2 | DAT_10d0d164 & 1) * 2 |
             DAT_10d19478 & 1) * 2 | DAT_10d19474 & 1) * 8 | DAT_10d0d174 & 7) * 8 |
          DAT_10d19460 & 1) << 5 |
         (MainMod.flags44c ^ (DAT_10d19464 * 2 ^ MainMod.flags44c) & 2) & 0xfff800df;
    fl = fl ^ (CodeBasedStrings << 0x16 ^ fl) & 0x400000;
    MainMod.objName = Obj_name;
    MainMod.extNameLen = ExtNamLen;
    if (PogoMasterFlag != 0)
        DAT_10d19480 = 2;
    MainMod.inlineLevel = DAT_10d19480;
    MainMod.optGlobal = DAT_10d0d15c;
    MainMod.flags44c = ((((DAT_10d0d140 & 1) * 2 | DAT_10d0d138 & 1) * 2 | DAT_10d0d134 & 1) * 2 |
                    DAT_10d0d130 & 1) << 0x19 |
                   (fl ^ ((unsigned)(ForceVC6Debug == 0) << 0x17 ^ fl) & 0x800000) & 0xe1ffffff;
    MainMod.arch = DAT_10d0d13c;
    if (DAT_10d0d13c == 3) {
        if (DAT_10d1942c < 8)
            DAT_10d1942c = 7;
    } else if (DAT_10d1942c < 7) {
        DAT_10d1942c = 6;
    }
    MainMod.cpuLevel = (u16)DAT_10d1942c;
    MainMod.flags454 = (((DAT_10d0d154 & 1) * 2 | DAT_10d0d158 & 1) * 4 | DAT_10d0d150 & 1) * 4 |
                   (((DAT_10d0d14c & 1) * 4 | DAT_10d0d148 & 1) * 2 | MainMod.flags454 & 0xfffffff4) &
                       0xffffffcb | DAT_10d0d144 & 1;
    MainMod.name = DAT_10d19470;
    if (LtcgModule == 0 || (LtcgModule->flags44c & MODFLAG_LIST) == 0) {
        if (DAT_10d1946c != 0) {
            MainMod.flags44c |= 2;
            if (wcspbrk(DAT_10d1946c, L"cC") != 0) MainMod.flags44c |= 4;
            if (wcspbrk(DAT_10d1946c, L"sS") != 0) MainMod.flags44c |= 0x10;
            if (wcspbrk(DAT_10d1946c, L"bB") != 0) MainMod.flags44c |= 8;
            if (wcspbrk(DAT_10d1946c, L"uU") != 0) MainMod.flags44c |= 0x40;
        }
    } else {
        unsigned m = LtcgModule->flags44c;
        fl = MainMod.flags44c ^ (m ^ MainMod.flags44c) & 2;
        fl = fl ^ (m ^ fl) & 4;
        fl = fl ^ (m ^ fl) & 0x10;
        fl = fl ^ (m ^ fl) & 8;
        MainMod.flags44c = fl ^ (m ^ fl) & 0x40;
    }
    if (MainMod.listingName == 0) {
        if ((MainMod.flags44c & 2) != 0) {
            if (MainMod.name != 0) {
                _wsplitpath_s(MainMod.name, 0, 0, 0, 0, baseName, 0x100, 0, 0);
                wcscpy_s(listName, 0x104, baseName);
                wcscat_s(listName, 0x104, (MainMod.flags44c & 4) == 0 ? L".asm" : L".cod");
                MainMod.listingName = _wcsdup(listName);
            }
            if ((MainMod.flags44c & 2) != 0)
                MainMod.flags44c |= 0x80;
        }
    } else {
        MainMod.flags44c |= 2;
        MainMod.flags44c |= 0x80;
    }
    fl = (DoCallCapProbes * 4 | DAT_10d0d16c) & 7 | (DAT_10d0d170 & 3) * 2;
    MainMod.flags44c = fl << 0x13 | (MainMod.flags44c >> 1 & 2 | MainMod.flags44c & 2) >> 1 | MainMod.flags44c & 0xffc7fffe;
    if (fl != 0)
        UserProbe_Flag = 1;
    MainMod.flags444 = MainMod.flags444 ^ ((unsigned)(DAT_10d19444 == 0) * 8 ^ MainMod.flags444) & 8;
    if (DAT_10d19444 != 0) {
        FWvmSafe = 1;
        DAT_10d0d188 = 1;
    }
    MainMod.flags454 = ((DAT_10d19430 & 1) * 2 | DAT_10d19440 & 1) << 8 |
                   ((DAT_10d19448 & 1) * 2 | DAT_10d0d188 & 1) << 6 | MainMod.flags454 & 0xfffffc3f;
    diag = ((unsigned __int64)MainMod.flags454 << 32) | DAT_10d0e5a0;
    MainMod.diag[0] = 0;
    MainMod.diag[1] = 0;
    MainMod.diag[2] = 0;
    if (DiagnosticMutexHandleName != 0) {
        endp = 0;
        diag = _wcstoui64(DiagnosticMutexHandleName, &endp, 0x10);
    }
    DAT_10d0e5a0 = (unsigned)diag;
}

// 10b986d0  MscProcessPchMap: record one "-:name=value" PCH path mapping in PchMap
void __fastcall MscProcessPchMap(void)
{
    wchar_t* str;
    wchar_t* eq;
    wchar_t* val;
    PCHMAP* m;

    if (DAT_10d0d120 != 0 && *DAT_10d0d120 != 0) {
        if (*DAT_10d0d120 == L':') {
            str = DAT_10d0d120 + 1;
            eq = wcschr(str, L'=');
            if (eq != 0 && str != eq && *(val = eq + 1) != 0) {
                for (m = PchMap; m != 0; m = m->next) {
                    if (wcscmp(val, m->to) == 0) {
                        if (wcsncmp(str, m->from, (val - str) - 1) == 0) {
                            *DAT_10d0d120 = 0;
                            DAT_10d0d120 = 0;
                            return;
                        }
                        Nerrors++;
                        fatal(1, C2_SRCDIR L"misc.c", 0x465);
                    }
                }
                m = (PCHMAP*)p2malloc(0xc);
                *eq = 0;
                m->from = p2wcsdup(str);
                *eq = L'=';
                m->to = p2wcsdup(val);
                m->next = PchMap;
                PchMap = m;
                *DAT_10d0d120 = 0;
            }
        }
        DAT_10d0d120 = 0;
    }
}

// 10b98800  MscPow
__declspec(noinline) unsigned long __fastcall MscPow(unsigned long n, int base)
{
    int r = 1;
    if ((long)n > 0) {
        do {
            r = r * base;
            n--;
        } while (n != 0);
    }
    return r;
}

// 10b98820  log2
int log2(unsigned n)
{
    int r = 0;
    while (n >>= 1)
        r++;
    return r;
}

// 10b98830  MscAlignedDataLength: byte size of an argument, rounded up to a dword
int __fastcall MscAlignedDataLength(TUPLE* t)
{
    while (T_OP(t) == OPARG)
        t = t->u.instr.dst;
    if (T_OP(t) == OPINTRINSIC && t->u.intrin.intrin == 0x6e5)
        return (AT32(AT32(AT32(AT32(*(void**)T_SRC(t), 0x18), 0x14), 0x28), 0x18) + 3) & ~3u;
    return (TY_SIZE(T_TY(t)) + 3) & ~3u;
}

// 10b98880  MscProcessWarnings: apply a -1 terminated list of {warning, level} pairs
void __fastcall MscProcessWarnings(struct warning_struct* w)
{
    short* p = (short*)w;
    short code;
    if (p != 0) {
        if (FromInlining == 0 && Entry != 0)
            LastWarnEntry = 0;
        code = *p;
        while (code != -1) {
            SetUserWarningLevel(p[1], code);
            p += 2;
            code = *p;
        }
    }
}

// 10b988d0  MscClearParamUsedAttrib: clear SSRF "param used" (0x100) on every formal of the entry tuple
void __fastcall MscClearParamUsedAttrib(TUPLE* entry)
{
    TUPLE* l;
    SYM* base;
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        for (l = (TUPLE*)entry->u.ins.x24.formals; l != 0; l = T_NEXT(l)) {
            base = L_SYM(l)->base;
            if ((base->fl5 & 2) == 0 && (base->fl6 & 0x10) == 0)
                base->ssr->flags &= ~0x100u;
        }
    }
}

// 10b98910  MscTrackParameterAndFunctionUsage: mark parameters that are referenced and callees that are used
__pragma(inline_depth(0))
void __fastcall MscTrackParameterAndFunctionUsage(FUNC* f)
{
    TUPLE* t;
    TUPLE* l;
    TUPLE* entry;
    SSR* s;
    int inDst;

    if ((*(unsigned char*)((char*)f + 0xae) & 1) == 0) {
        for (entry = T_NEXT(FIRSTBLK(f)->first); entry != 0 && T_KIND(entry) != TK_ENTRY; entry = T_NEXT(entry))
            ;
        MscClearParamUsedAttrib(entry);
    }
    for (t = T_NEXT(FIRSTBLK(f)->first); t != 0; t = T_NEXT(t)) {
        if ((t->u.h.iflags & 1) == 0 || T_KIND(t) == TK_ENTRY)
            continue;
        if (T_OP(t) == OPPUSHSTATE)
            MscTrackParameterAndFunctionUsage((FUNC*)AT32(ATP(t->u.eh.aux, 4), 0x34));
        inDst = 0;
        l = T_SRC(t);
        for (;;) {
            if (l == 0) {
                if (inDst)
                    break;
                l = T_DST(t);
                inDst++;
                if (l == 0)
                    break;
            }
            switch (T_KIND(l)) {
            case TK_EA: case TK_INDIR: {
                SYM* sym = l->u.mem.sym;
                if (sym == 0 || sym->base->kind != SK_PARAM) {
                    l = T_NEXT(l);
                } else if (inDst == 1 && T_OP(t) == OPSIDEEFFECT) {
                    l = T_NEXT(l);
                    MscNeedToCleanupParameterAppearances = inDst;
                } else {
                    sym->base->ssr->flags |= 0x100;
                    l = T_NEXT(l);
                }
                break;
            }
            case TK_REG: case TK_SYM: case TK_DATAADDR: {
                SYM* sym = L_SYM(l);
                if (sym == 0 || sym->base->kind != SK_PARAM) {
                    l = T_NEXT(l);
                } else if (inDst == 1 && T_OP(t) == OPSIDEEFFECT) {
                    l = T_NEXT(l);
                    MscNeedToCleanupParameterAppearances = inDst;
                } else {
                    sym->base->ssr->flags |= 0x100;
                    l = T_NEXT(l);
                }
                break;
            }
            default:
                l = T_NEXT(l);
            }
        }
        if (T_KIND(t) == TK_CALL ||
            (T_KIND(t) == TK_BRANCH &&
             (T_KIND(T_SRC(t)) != TK_CODEADDR || T_SRC(t)->u.sym.u.ssr->cls != 3 ||
              ((SSR_LABEL*)T_SRC(t)->u.sym.u.ssr)->tuple == 0))) {
            l = T_SRC(t);
            if (T_KIND(l) == TK_CODEADDR) {
                s = l->u.sym.u.ssr;
            } else {
                if (((1 << (T_KIND(l) & 0x1f)) & 0x1e) == 0)
                    continue;
                s = L_SYM(l)->base->ssr;
                if (s == 0 || (s->attr & 0x400) == 0)
                    continue;
            }
            if (s != 0 && s->cls == 4 && (s->attr & 0x4000) != 0)
                ((SSR_FUNC*)s)->flags50 |= 4;
        }
    }
    if (PogoMasterFlag != 0 && (AT8(f->entry, 0xb0) & 0x10) != 0 && (AT8(ATP(f->entry, 0xac), 0x50) & 4) != 0)
        f->entry->flags50 |= 4;
    __pragma(inline_depth(254))
}

// 10b98ab0  MscCleanupParameterAppearances: drop parameter references from OPSIDEEFFECT tuples that were only kept for tracking
void __fastcall MscCleanupParameterAppearances(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = T_NEXT(FIRSTBLK(f)->first);
    TUPLE* l;
    TUPLE* nx;
    SYM* sym;

    while (t != end) {
        TUPLE* cur = t;
        t = T_NEXT(t);
        if (T_OP(cur) == OPSIDEEFFECT && T_SRC(cur) == 0) {
            for (l = T_DST(cur); l != 0; l = nx) {
                nx = T_NEXT(l);
                switch (T_KIND(l)) {
                case TK_REG: case TK_SYM: case TK_DATAADDR:
                    sym = L_SYM(l);
                    if (sym != 0 && sym->base->kind == SK_PARAM && (sym->base->ssr->flags & 0x100) == 0)
                        TupRemoveDst(cur, l);
                }
            }
            if (T_DST(cur) == 0 && T_SRC(cur) == 0) {
                T_NEXT(T_PREV(cur)) = T_NEXT(cur);
                T_PREV(T_NEXT(cur)) = T_PREV(cur);
                TupFree(cur);
            }
        }
    }
}

// 10b98b90  MscAllowCallingConventionChange
__declspec(noinline) int __fastcall MscAllowCallingConventionChange(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    if (Globopt_flag != 0 && FWvmSafe == 0 && (e->flags & 0x2400) == 0 && (e->flags50 & 4) == 0)
        return MscInlineAsmAssumesCallingConvention(f, (SSR*)e) == 0;
    return 0;
}

// 10b98bd0  MscInlineAsmAssumesCallingConvention: the function body starts with an OPASM tuple list under a stack-convention
int __fastcall MscInlineAsmAssumesCallingConvention(FUNC* f, SSR* s)
{
    unsigned cc = s->flags & 0x1c;
    TUPLE* t;
    if (cc == 4 || cc == 0x14) {
        for (t = T_NEXT(FIRSTBLK(f)->first); t != 0 && (t->u.h.iflags & 1) == 0; t = T_NEXT(t))
            ;
        if (t != 0 && T_KIND(t) == TK_TUPLIST && T_OP(t) == OPASM)
            return 1;
    }
    return 0;
}

// 10b98c20  MscSetDeadParamMap: drop unused parameters from the entry's formals and build the per-function dead mask
void __fastcall MscSetDeadParamMap(FUNC* f)
{
    int dead;
    SSR_FUNC* e = f->entry;
    TUPLE* entry;
    TUPLE* prev;
    TUPLE* p;
    TUPLE* nx;
    SYM* base;
    int idx;
    void* n;

    if (Globopt_flag != 0 && FWvmSafe == 0 && (e->flags & 0x2400) == 0 && (e->flags50 & 4) == 0 &&
        MscInlineAsmAssumesCallingConvention(f, (SSR*)e) == 0) {
        AT32(e, 0xbc) = 0xffffffff;
        for (entry = T_NEXT(FIRSTBLK(f)->first); entry != 0 && T_KIND(entry) != TK_ENTRY; entry = T_NEXT(entry))
            ;
        prev = 0;
        idx = (f->retSym != 0) + 1;
        p = (TUPLE*)entry->u.ins.x24.formals;
        do {
            if (p == 0)
                return;
            base = L_SYM(p)->base;
            nx = T_NEXT(p);
            dead = 0;
            if ((base->ssr->flags & 0x100) == 0) {
                dead = 1;
            } else {
                for (n = AT32(f, 0x3c) ? (void*)AT32(f, 0x3c) : 0; n != 0; n = ATP(n, 4)) {
                    if (ATP(n, 0) == base->ssr) {
                        if (AT32(n, 8) != 0)
                            dead = 1;
                        break;
                    }
                }
            }
            if (dead) {
                unsigned short cls = TY_CLASS(T_TY(p));
                if ((cls != 6 && cls != 7) || (Wvm_flag != 0 && (e->flags50 & 0x10000) != 0)) {
                    AT32(e, 0xbc) &= ~(1u << idx);
                    if ((base->ssr->flags & 0x100) != 0) {
                        base->ssr->attr = (base->ssr->attr & 0xfffe7fff) | 0x4000;
                        do {
                            base->kind = SK_AUTO;
                            base = base->equivNext;
                        } while (base != 0);
                    }
                    if (prev == 0)
                        entry->u.ins.x24.formals = nx;
                    else
                        T_NEXT(prev) = nx;
                    TupFree(p);
                    p = prev;
                }
            }
            idx++;
            prev = p;
            p = nx;
        } while (idx != 0x20);
    }
}

// 10b98da0  MscRemoveDeadArguments: at calls to functions with a dead parameter mask, delete the corresponding arguments
void __fastcall MscRemoveDeadArguments(FUNC* f)
{
    TUPLE* t;
    TUPLE* callee;
    TUPLE* l;
    TUPLE* nx;
    TUPLE* argdef;
    TUPLE* a;
    SSR* s;
    int idx;

    for (t = T_NEXT(FIRSTBLK(f)->first); t != 0; t = T_NEXT(t)) {
        if (T_KIND(t) != TK_CALL)
            continue;
        callee = T_SRC(t);
        if (T_KIND(callee) == TK_CODEADDR) {
            s = callee->u.sym.u.ssr;
        } else {
            if (((1 << T_KIND(callee)) & 0x1e) == 0)
                continue;
            s = L_SYM(callee)->base->ssr;
            if (s == 0 || (s->attr & 0x400) == 0)
                continue;
        }
        if (s == 0 || s->cls != 4 || (s->attr & 0x4000) == 0 || (AT32(s, 0xbc) & 1) == 0)
            continue;
        idx = 1;
        nx = T_NEXT(callee);
        do {
            do {
                l = nx;
                if (l == 0)
                    goto next_call;
                nx = T_NEXT(l);
                argdef = (((1 << T_KIND(l)) & 6) != 0) ? L_SYM(l)->def : 0;
            } while (argdef == 0 || (T_OP(argdef) != OPARG && T_OP(argdef) != OPMBARG));
            if ((AT32(s, 0xbc) & (1u << idx)) == 0) {
                a = argdef->u.instr.src;
                if ((((1 << T_KIND(a)) & 6) != 0) && (a = L_SYM(a)->def) != 0 &&
                    T_KIND(a) == TK_INTRINSIC && a->u.intrin.intrin == 0xde) {
                    // an alloca-style block intrinsic feeding the dead argument: replace it by a fixed local
                    TUPLE* adst = a->u.instr.dst;
                    TUPLE* nt;
                    TUPLE* ref;
                    TUPLE* usesite;
                    TUPLE* bl;
                    SSR* ns = newnametab(Symtab, 6, (int)L_SYM(a->u.instr.src)->def->u.instr.src->u.icon.value, 1, 0, 4, 0, 0);
                    SYM* sym = SymMakeUserVar((SSR*)ns);
                    TUPLE* da = TupMakeDataAddr(OPLOCAL, sym);
                    TupUnlinkDst(a, adst);
                    nt = TupMakeUnary(OPASSIGN, T_TY(da), adst, da, 0, 0);
                    L_SYM(adst)->def = nt;
                    for (bl = (TUPLE*)MBAlloMap; AT32(bl, 4) != (unsigned)a; bl = (TUPLE*)AT32(bl, 0))
                        ;
                    ref = (TUPLE*)AT32(bl, 8);
                    usesite = TupFindUseSym(ref, L_SYM(ref->u.instr.dst), 0);
                    if ((AT8(f, 0xb2) & 1) != 0 && T_OP(usesite) == 0x2e5)
                        usesite = TupFindUseSym(usesite, L_SYM(usesite->u.instr.dst), 0);
                    {
                        TUPLE* src2 = L_SYM(ref->u.instr.src)->def->u.instr.src;
                        TupUnlinkSrc(ref, src2);
                        if (((1 << T_KIND(src2)) & 6) != 0 && L_SYM(src2)->def != 0)
                            SduRemoveNoEffectDef(src2);
                    }
                    TupReplaceSrc(usesite, usesite->u.instr.src, TupMakeSym(OPLOCAL, T_TY(da), sym));
                    MscUnlinkAndFreeArgs(ref);
                    TupRemove(ref);
                    MscUnlinkAndFreeArgs(a);
                    TupRemove(a);
                }
                TupUnlinkSrc(t, l);
                SduRemoveNoEffect(L_SYM(l)->def, 0);
                TupFree(l);
            }
            idx++;
        } while (idx != 0x20);
    next_call:;
    }
}

// 10b99080  MscParamIsDead: is the idx'th argument of this call's callee a dead parameter (idx in esi)
int __fastcall MscParamIsDead(TUPLE* call, int idx)
{
    TUPLE* callee;
    SSR* s;
    if (idx < 0x20) {
        callee = T_SRC(call);
        if (T_KIND(callee) == TK_CODEADDR) {
            s = callee->u.sym.u.ssr;
        } else {
            if (((1 << (T_KIND(callee) & 0x1f)) & 0x1e) == 0)
                return 0;
            s = L_SYM(callee)->base->ssr;
            if (s == 0 || (s->attr & 0x400) == 0)
                return 0;
        }
        if (s != 0 && s->cls == 4 && (s->attr & 0x4000) != 0 && (AT32(s, 0xbc) & 1) != 0 &&
            (AT32(s, 0xbc) & (1u << idx)) == 0)
            return 1;
    }
    return 0;
}

// 10b99100  MscProcessParams: assign frame homes to the incoming parameters
void __fastcall MscProcessParams(FUNC* f, int doLower)
{
    SSR_FUNC* e = f->entry;
    TUPLE* entry;
    TUPLE* p;
    SSR* ps;
    int total = 0;
    int pogo = 0;
    unsigned cc;
    int regs;
    TUPLE* leaf;

    for (entry = T_NEXT(FIRSTBLK(f)->first); entry != 0 && T_KIND(entry) != TK_ENTRY; entry = T_NEXT(entry))
        ;
    if (doLower != 0)
        MscStructParam(f, entry);
    if (PogoFlag == 1) {
        if (PogoNeedPathProfileEntry(e) != 0)
            pogo = 8;
    }
    Alloc_params = pogo + 8;
    if ((e->flags & 2) != 0)
        Alloc_params = pogo + 0xc;
    cc = e->flags & 0x1c;
    if (AT32(e, 0xb4) == 0) {
        if (MdmAllowFlexParams(f) == 0 && (regs = 0, cc == 4 || cc == 0x14)) {
            for (p = (TUPLE*)entry->u.ins.x24.formals; p != 0; p = T_NEXT(p))
                MdmAlloRegParams(f, (long*)&regs, p, entry, cc, 1);
        }
    }
    if (doLower != 0 && ((AT8(f, 0xb0) & 8) != 0 || (f->flags2 & 0x40000000) != 0)) {
        p = (TUPLE*)entry->u.ins.x24.formals;
        regs = 0;
        for (; p != 0; p = T_NEXT(p))
            MdmAlloXMMXRegParams(f, &regs, entry, p, 0);
    }
    for (p = (TUPLE*)entry->u.ins.x24.formals; p != 0; p = T_NEXT(p)) {
        ps = L_SYM(p)->base->ssr;
        if (T_KIND(p) == TK_REG && p->u.reg.reg->kind == SK_REG) {
            if (Globopt_flag != 0 && FWvmSafe == 0) {
                ps->attr |= 0x20000;
                AT32(ps, 0x5a) = (unsigned)p->u.reg.reg;
            }
            if ((ps->flags & 0x100) != 0 || Globopt_flag == 0 || FWvmSafe != 0) {
                SYM* b;
                ps->flags |= 0x100;
                ps->attr = (ps->attr & 0xfffe7fff) | 0x4000;
                for (b = L_SYM(p)->base; b != 0; b = b->equivNext)
                    b->kind = SK_AUTO;
                datalloc(0);
            }
        } else {
            total += datalloc(0);
        }
    }
    if (PogoFlag == 1 && ((SSR*)e)->cls == 4 && (e->attr & 0x4000) != 0) {
        int n;
        if ((AT32(e, 0xb0) & 0x500) == 0)
            n = AT16(e->cg, 0xa6);
        else
            n = 0;
        if (n != 0) {
            total += 8;
            Alloc_params += 8;
        }
    }
    AT32(e, 0x44) = total;
    if (doLower != 0)
        LoParameters(f, entry, cc);
}

// 10b99330  MscStructParam: add a hidden address leaf for the struct-return value in front of the formals
__declspec(noinline) void __fastcall MscStructParam(FUNC* f, TUPLE* entry)
{
    TY ty;
    SYM* sym;
    TUPLE* l;
    if (f->retSym != 0) {
        sym = SymMakeUserVar((SSR*)f->retSym);
        ty = TyPtrType;
        l = TupAlloc(TK_SYM);
        l->u.leaf.lflags |= 0x10;
        T_OP(l) = OPLOCAL;
        T_TY(l) = ty;
        l->u.sym.u.sym = sym;
        T_NEXT(l) = (TUPLE*)entry->u.ins.x24.formals;
        entry->u.ins.x24.formals = l;
    }
}

// 10b99380  MscProcessIntrinsic: lower or retype one OPINTRINSIC tuple (many cases; returns the tuple to continue from)
// first draft: hidden register arguments of the Tup* makers are approximated
TUPLE* __fastcall MscProcessIntrinsic(FUNC* f, TUPLE* t)
{
    unsigned in = t->u.intrin.intrin;
    TUPLE* r = t;
    TUPLE* l;
    TUPLE* a;
    TUPLE* b;
    TUPLE* nt;
    TUPLE* nu;
    SSR* ssr;

    if (in < 0x151) {
        if (in != 0x150) {
            switch (in) {
            case 0x10: case 0x17: case 0x60: case 100: case 0x68: case 0x6a: case 0x6e: case 0x72:
            case 0x7e: case 0x80: case 0x82: case 0x84: case 0xe6: case 0xe7: case 0xe8:
                break;
            default:
                goto generic;
            case 0xa8:
                MscTypeIntrinArgs(t);
                CgiIntrin(f, t);
                {
                    TUPLE* dst = T_DST(t);
                    return RdrAddCvts(&dst, 0x1004, &t);
                }
            case 0xac: {
                // block fill/copy with a small constant size: becomes an OPMBASSIGN through a pointer temp
                TUPLE* leaf3;
                TUPLE* leaf4;
                TUPLE* leaf5;
                TUPLE* cnt;
                TUPLE* ptrdef;
                TUPLE* oa;
                TUPLE* ob;
                int b1, b2;
                MscTypeIntrinArgs(t);
                leaf3 = T_NEXT(T_NEXT(T_SRC(t)));
                cnt = L_SYM(leaf3)->def->u.instr.src;
                if (((1 << T_KIND(cnt)) & 0x380) == 0)
                    goto cgi;
                if (cnt->u.icon.value == 0 || cnt->u.icon.value > 0xffffffffLL ||
                    (cnt->u.icon.value >= 0 && (unsigned)cnt->u.icon.value > 0xfff))
                    goto cgi;
                leaf4 = T_NEXT(leaf3);
                leaf5 = 0;
                if (leaf4 != 0) {
                    if (T_KIND(leaf4) != TK_SYMSET)
                        leaf5 = T_NEXT(leaf4);
                    else
                        leaf4 = 0;
                }
                nu = TupMakeTmpVar(TyPtrType);
                ptrdef = L_SYM(T_SRC(t))->def;
                TupMakeUnary(OPASSIGN, TyPtrType, ptrdef->u.instr.src, ptrdef->u.instr.src, TupInsertBefore, ptrdef);
                TupReplaceSrc(ptrdef, ptrdef->u.instr.src, nu);
                TupRemoveDst(t, T_DST(t));
                if (leaf4 == 0 || leaf5 == 0) {
                    b1 = -1;
                    b2 = -1;
                } else {
                    TUPLE* c1 = L_SYM(leaf4)->def->u.instr.src;
                    unsigned v;
                    int n;
                    if (T_KIND(c1) != TK_ICONST)
                        ICE(0x8aa);
                    v = (unsigned)c1->u.icon.value;
                    if (c1->u.icon.value < 0 || (c1->u.icon.value < 1 && v < 2))
                        v = 0;
                    n = log2(v);
                    b1 = (n < 2 ? n : 2) + 1;
                    c1 = L_SYM(leaf5)->def->u.instr.src;
                    if (T_KIND(c1) != TK_ICONST)
                        ICE(0x8b4);
                    v = (unsigned)c1->u.icon.value;
                    if (c1->u.icon.value < 0 || (c1->u.icon.value < 1 && v < 2))
                        v = 0;
                    n = log2(v);
                    b2 = (n < 2 ? n : 2) + 1;
                }
                oa = MscOpcodeAddr((TUPLE*)(unsigned)cnt->u.icon.value, b1, 0);
                ob = MscOpcodeAddr((TUPLE*)(unsigned)cnt->u.icon.value, b2, 0);
                nt = TupMakeMbUnary(OPMBASSIGN, T_TY(oa), t, oa, ob, TupInsertListAfter, t);
                MscUnlinkAndFreeArgs(t);
                TupRemove(t);
                r = TupCopy(nu);
                TupInsertListAfter(nt, r);
                return r;
            }
            case 0xdc:
            case 0xdd:
                goto cgi;
            case 0xde: {
                TUPLE* argsym = T_NEXT(T_SRC(t));
                TUPLE* argdef = L_SYM(argsym)->def;
                TUPLE* leaf = argdef->u.instr.src;
                TUPLE* def2;
                if (T_KIND(leaf) == TK_REG && L_SYM(leaf)->kind == SK_TMP && (def2 = L_SYM(leaf)->def) != 0) {
                    SYM* sy = L_SYM(def2->u.instr.src);
                    nt = TupMakeSym(OPLOCAL, sy->ty, sy);
                    TupReplaceSrc(argdef, leaf, nt);
                    TupRemove(def2);
                    return t;
                }
                nt = TupMakeSym(OPLOCAL, L_SYM(leaf)->ty, L_SYM(leaf));
                TupReplaceSrc(argdef, leaf, nt);
                return t;
            }
            case 0xdf:
                if (Wvm_flag == 0 || (Entry->flags50 & 0x10000) == 0) {
                    TUPLE* s0;
                    TUPLE* di;
                    TUPLE* tmp;
                    SYM* rs;
                    TY ty;
                    T_TY(t) = TyPtrType;
                    s0 = T_SRC(t);
                    if (*(TUPLE**)T_NEXT(s0) != 0) {
                        TupUnlinkSrc(t, s0);
                        SduRemoveNoEffect(s0, 0);
                    }
                    ty = TyPtrType;
                    l = T_SRC(t);
                    T_TY(l) = TyPtrType;
                    di = L_SYM(l)->def;
                    tmp = TupMakeTmpUnary(OPARG, ty, di->u.instr.src, 0, 0);
                    TupReplace(di, tmp);
                    TupReplaceSrc(t, l, T_DST(tmp));
                    l = T_SRC(tmp);
                    di = L_SYM(l)->def;
                    SymFree(L_SYM(l));
                    if (T_TY(T_DST(t)) != T_TY(T_DST(di))) {
                        T_TY(T_DST(t)) = T_TY(T_DST(di));
                        L_SYM(T_DST(t))->ty = T_TY(T_DST(di));
                    }
                    a = T_DST(di);
                    T_TY(di) = TyPtrType;
                    T_TY(a) = TyPtrType;
                    rs = SymMakeTmpReg(TyPtrType);
                    rs->def = di;
                    a->u.reg.sym = rs;
                    a->u.reg.reg = rs;
                    T_TY(l) = TyPtrType;
                    l->u.reg.sym = rs;
                    l->u.reg.reg = rs;
                }
                if (Wvm_flag != 0)
                    return t;
            cgi:
                CgiIntrin(f, t);
                return t;
            }
        }
        if (Wvm_flag != 0 && (Module->flags454 & 0x40) != 0) {
            MscTypeIntrinArgs(t);
            return WvmRetypeSingleFloatAsDouble(t);
        }
    } else if (in < 0x609) {
        if (in == 0x608)
            return t;
        if (in - 0x151 < 0xd5) {
            switch (in) {
            case 0x151: {
                TUPLE* d;
                SYM* eh;
                TUPLE* callee;
                TUPLE* nc;
                MscTypeIntrinArgs(t);
                d = T_DST(t);
                l = T_SRC(t);
                if (T_NEXT(l) != 0)
                    l = T_NEXT(l);
                a = L_SYM(l)->def->u.instr.dst;
                if (T_KIND(a) == TK_DATAADDR) {
                    FUNC* ff = Function != 0 ? Function : f;
                    SYM* base = a->u.sym.u.sym->base;
                    base->fl6 = (base->fl6 & ~4) | ((ff->flags2 >> 0x14 & 1) * 4);
                }
                callee = t;
                if (T_NEXT(T_SRC(t)) != 0) {
                    callee = (TUPLE*)ATP(L_SYM(T_SRC(t))->def->u.instr.dst, 0x18);
                    TupUnlink(T_SRC(t)->u.sym.u.sym->def);
                    TupFree(T_SRC(t)->u.sym.u.sym->def);
                }
                if (Wvm_flag == 0)
                    callee = (TUPLE*)libentry("__CxxThrowException@8", 0, 0);
                AT32(callee, 0x20) = (AT32(callee, 0x20) & 0xfffff7ffu) | 0x80;
                nc = TupMakeCodeAddr(OPEXTERNAL, (SSR*)callee);
                r = TupMakeCall(OPCALL, T_TY(t), d, nc, 0x10, TupInsertBefore, t);
                if (T_NEXT(T_SRC(t)) == 0)
                    T_SRC(r)->u.h.next = T_SRC(t);
                else
                    T_SRC(r)->u.h.next = T_NEXT(T_SRC(t));
                T_SRC(t) = 0;
                break;
            }
            case 0x152: {
                TUPLE* def = L_SYM(T_SRC(t))->def;
                TY ty = T_TY(def->u.instr.dst);
                r = TupMakeExcept(0x2e6, ty);
                TupAppendSrc(r, T_SRC(t));
                T_PREV(r) = T_PREV(t);
                T_PREV(t) = r;
                T_NEXT(r) = t;
                T_NEXT(T_PREV(r)) = r;
                TupUnlink(def);
                TupFree(def);
                break;
            }
            default:
                goto generic;
            case 0x178: case 0x17d: case 0x224: case 0x225: {
                int isWvm = (in == 0x178 || in == 0x17d);
                int rev = 0;
                TUPLE* defi = L_SYM(T_SRC(t))->def;
                TUPLE* fl = (TUPLE*)ATP(defi->u.instr.dst, 0x18);
                SSR* tgt = (SSR*)fl;
                TupRemoveSrc(t, T_SRC(t));
                TupRemove(defi);
                if (in == 0x17d || in == 0x224 || in == 0x225) {
                    T_SRC(t) = TupReverseList(T_SRC(t));
                    nu = TupMakeBlock();
                    T_NEXT(t) = nu;
                    T_NEXT(nu) = 0;
                    nt = TupMakeBlock();
                    T_NEXT(nt) = T_NEXT(t);
                    T_NEXT(t) = nt;
                    T_PREV(nt) = t;
                    T_PREV(T_NEXT(nt)) = nt;
                    SduMoveTreeAfter(nt, t);
                    TupUnlink(nt);
                    TupFree(nt);
                    nt = T_NEXT(t);
                    T_NEXT(t) = 0;
                    T_PREV(nt) = 0;
                    TupFree(nt);
                    if (in != 0x17d && *(unsigned char*)(AT32(tgt, 0x4c) + 0x14) == 2)
                        rev = 1;
                }
                if (t->u.intrin.intrin == 0x178 && T_SRC(t) != 0 && T_NEXT(T_SRC(t)) != 0) {
                    TUPLE* s0 = T_SRC(t);
                    TUPLE* v = L_SYM(s0)->def->u.instr.dst;
                    TUPLE* n1 = T_NEXT(s0);
                    TUPLE* d1 = L_SYM(n1)->def;
                    TUPLE* tg = d1->u.instr.dst;
                    if (T_KIND(tg) == TK_CODEADDR && *(unsigned char*)(AT32(tg->u.sym.u.ssr, 0x4c) + 0x14) == 2 &&
                        T_KIND(v) != TK_ICONST) {
                        TUPLE* dd = T_DST(d1);
                        TY vty = T_TY(v);
                        TUPLE* tmp;
                        if (T_KIND(v) != TK_SYM || L_SYM(v)->def != 0) {
                            SYM* ps = L_SYM(s0);
                            TUPLE* pd = (TUPLE*)ps->def;
                            unsigned cls = vty & 0xf000;
                            if (cls == 0x7000) {
                                TupMakeIntConst(0x7000, 0);
                                tmp = TupMakeTmpMbUnary(OPASSIGN, 0x7000, (TUPLE*)ps, 0, TupInsertBefore, (TUPLE*)pd);
                            } else {
                                tmp = TupMakeTmpUnary(OPASSIGN, (TY)cls, v, TupInsertBefore, (TUPLE*)pd);
                            }
                            TupChangeToSym(v);
                            TupReplaceSrc((TUPLE*)pd, v, T_DST(tmp));
                            v = T_DST(tmp);
                            L_SYM(v)->def = 0;
                        }
                        vty &= 0xf000;
                        if (vty == 0x7000) {
                            TupMakeIntConst(0x7000, 0);
                            tmp = TupMakeTmpMbUnary(OPARG, 0x7000, v, 0, TupInsertBefore, t);
                        } else {
                            tmp = TupMakeTmpUnary(OPARG, vty, v, TupInsertBefore, t);
                        }
                        tmp = TupMakeTmpIntrinsic(OPINTRINSIC, T_TY(T_DST(tmp)), T_DST(tmp), dd, 0, 0, 0x6f1, TupInsertBefore, t);
                        tmp = TupMakeTmpUnary(OPARG, T_TY(T_DST(tmp)), T_DST(tmp), TupInsertBefore, t);
                        TupReplaceSrc(t, T_SRC(t), T_DST(tmp));
                        tgt = (SSR*)fl;
                        rev = rev;
                    }
                }
                {
                    unsigned cf = (unsigned char)((SSR*)tgt)->flags & 0x1c;
                    TUPLE* ca = TupMakeCodeAddr(OPEXTERNAL, tgt);
                    r = TupChangeToCall(t, OPCALL, ca, (unsigned char)cf);
                }
                if (isWvm) {
                    AT8(r, 0x3f) |= 8;
                    WvmUnsupportedCode |= 0x2000;
                }
                AT8(r, 0x3f) ^= ((rev << 2) ^ AT8(r, 0x3f)) & 4;
                return r;
            }
            case 0x17a: case 0x17c: case 0x17e: case 0x21a: case 0x21c: case 0x21d: case 0x21e:
                return t;
            case 0x17b: {
                TUPLE* v = 0;
                if (T_SRC(t) != 0 && *(TUPLE**)T_SRC(t) != 0 &&
                    (v = L_SYM((TUPLE*)ATP(*(TUPLE**)T_SRC(t), 0x18))->def->u.instr.dst, v->u.icon.value == 1))
                    return t;
                t->u.intrin.intrin = 0x6ef;
                if (v == 0)
                    return t;
                {
                    TUPLE* a0 = *(TUPLE**)T_SRC(t);
                    TupUnlinkSrc(t, a0);
                    SduRemoveNoEffect(a0, 1);
                }
                return t;
            }
            case 0x21b: {
                TUPLE* i1;
                TUPLE* d1;
                TUPLE* v;
                TUPLE* ptr;
                TUPLE* nv;
                unsigned cls;
                if ((Module->flags454 & 0x40) != 0)
                    return t;
                if ((((SSR*)f->entry)->attr & 0x80000) == 0)
                    return t;
                i1 = ((TUPLE**)T_SRC(t))[6];
                d1 = L_SYM(i1)->def;
                v = d1->u.instr.dst;
                a = L_SYM((TUPLE*)ATP(*(TUPLE**)T_SRC(t), 0x18))->def;
                if (((1 << T_KIND(v)) & 6) != 0 && (ptr = L_SYM(v)->def) != 0 &&
                    ((cls = TY_CLASS(T_TY(v))) == 6 || cls == 7)) {
                    TupUnlink(d1); TupFree(d1);
                    TupUnlink(a); TupFree(a);
                    TupUnlink(t); TupFree(t);
                    return ptr;
                }
                cls = TY_CLASS(T_TY(v));
                if (cls != 6 && cls != 7) {
                    TupMakeTmpUnary(OPASSIGN, (TY)cls, v, TupInsertBefore, t);
                    v = TupMakeIndir(OPBASED, T_TY(t), 0, 0, 0, 0, 0, 0xff);
                }
                nv = TupMakeTmpVar(T_TY(t));
                SymPromoteTmpvarInSymtab(L_SYM(nv), (SSR**)CurFunc->symtab);
                nt = TupMakeMbUnary(OPMBASSIGN, T_TY(t), nv, v, TupMakeIntConst(0, 0), TupInsertBefore, t);
                TupUnlink(d1); TupFree(d1);
                TupUnlink(a); TupFree(a);
                TupUnlink(t); TupFree(t);
                return nt;
            }
            case 0x221:
                goto cgi2;
            case 0x223:
                r = TupMakeExcept(0x2e7, 0x8000);
                T_PREV(r) = T_PREV(t);
                T_PREV(t) = r;
                T_NEXT(r) = t;
                T_NEXT(T_PREV(r)) = r;
                break;
            }
            TupUnlink(t);
            TupFree(t);
            return r;
        }
    } else if (in == 0x689) {
        return t;
    }
generic:
    MscTypeIntrinArgs(t);
cgi2:
    return (TUPLE*)CgiIntrin(f, t);
}

// 10b9a100  MscStringCopy: expand a strcpy/wcscpy intrinsic into a byte/word copy loop; returns the tuple of the result copy
// first draft: constructor arguments reconstructed from the call order, not byte-checked
TUPLE* __fastcall MscStringCopy(FUNC* f, TUPLE* t, int wide)
{
    TY ty = wide ? 0x1002 : 0x1001;
    int sz = wide ? 2 : 1;
    TUPLE* dstArg = T_SRC(t);              // destination pointer leaf
    TUPLE* srcArg = T_NEXT(dstArg);        // source pointer leaf
    TUPLE* res;
    TUPLE* tmp;
    TUPLE* top;
    TUPLE* p;
    TUPLE* c;
    TUPLE* ld;
    TUPLE* a1;
    TUPLE* r1;
    TUPLE* i1;
    TUPLE* i2;
    TUPLE* resultCopy;

    L_SYM(srcArg)->def->u.h.opcode = OPASSIGN;
    TupChangeSDSUtoSDMU(L_SYM(srcArg)->def);
    L_SYM(dstArg)->def->u.h.opcode = OPASSIGN;
    TupChangeSDSUtoSDMU(L_SYM(dstArg)->def);
    i1 = TupMakeUnaryNoDst(OPASSIGN, T_TY(t), T_DST(t), TupInsertBefore, t);   // keeps the result: dst pointer
    res = T_DST(t);
    T_DST(i1) = res;
    T_DST(t) = 0;
    tmp = TupMakeTmpVar(ty);
    top = TupMakeLabel(newlabel());
    TupInsertBefore(t, top);
    ld = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 0xff, 0);
    p = TupMakeUnary(OPASSIGN, ty, tmp, ld, TupInsertBefore, t);
    ld = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 0xff, 0);
    p = TupMakeUnary(OPASSIGN, ty, ld, T_DST(p), TupInsertBefore, t);
    c = TupMakeIntConst(T_TY(dstArg), sz);
    r1 = TupMakeTmpReg(T_TY(dstArg));
    i2 = TupMakeBinary(OPADD, T_TY(dstArg), r1, dstArg, c, TupInsertBefore, t);
    L_SYM(r1)->def = i2;
    TupMakeUnary(OPASSIGN, T_TY(dstArg), T_DST(i2), T_DST(i2), TupInsertBefore, t);
    c = TupMakeIntConst(T_TY(srcArg), sz);
    a1 = TupMakeTmpReg(T_TY(srcArg));
    i2 = TupMakeBinary(OPADD, T_TY(srcArg), a1, srcArg, c, TupInsertBefore, t);
    L_SYM(a1)->def = i2;
    TupMakeUnary(OPASSIGN, T_TY(srcArg), T_DST(i2), T_DST(i2), TupInsertBefore, t);
    c = TupMakeIntConst(ty, 0);
    i2 = TupMakeTmpCompare(OPCMP, ty, tmp, c, TupInsertBefore, t);
    TupMakeBranch(OPBRANCH, CC_NE, top, T_DST(i2), i2, TupInsertBefore, t);
    resultCopy = TupCopy(T_DST(i1));
    TupInsertBefore(t, resultCopy);
    TupUnlink(t);
    TupFree(t);
    return resultCopy;
}

// 10b9a460  MscStringSet: expand a memset-style intrinsic (byte or word fill) into a loop
TUPLE* __fastcall MscStringSet(FUNC* f, TUPLE* t, int wide)
{
    TY ty = wide ? 0x1002 : 0x1001;
    TUPLE* dstArg = T_SRC(t);
    TUPLE* res;
    TUPLE* valTmp;
    TUPLE* top;
    TUPLE* done;
    TUPLE* c;
    TUPLE* i;
    TUPLE* cnt;
    TUPLE* resultCopy;
    TUPLE* st;

    L_SYM(T_NEXT(dstArg))->def->u.h.opcode = OPASSIGN;
    TupChangeSDSUtoSDMU(L_SYM(T_NEXT(dstArg))->def);
    L_SYM(dstArg)->def->u.h.opcode = OPASSIGN;
    i = TupMakeUnaryNoDst(OPASSIGN, T_TY(t), L_SYM(dstArg)->def->u.instr.src, TupInsertBefore, t);
    res = T_DST(t);
    T_DST(i) = res;
    T_DST(t) = 0;
    valTmp = TupMakeUnaryNoDst(OPASSIGN, ty, 0, TupInsertBefore, t);
    c = TupMakeTmpVar(ty);
    if ((T_KIND(c) & 0x1f) < 32 && ((1 << (T_KIND(c) & 0x1f)) & TK_LEAF_MASK) != 0) {
        if ((c->u.leaf.lflags & 0x10) != 0)
            c = TupCopy(c);
        c->u.leaf.lflags |= 0x10;
    }
    T_DST(valTmp) = c;
    if (Wvm_flag == 0) {
        TupChangeLeafType(T_SRC(valTmp), ty);
    } else {
        TUPLE* cv = TupMakeTmpUnary(OPCONVERT, ty, T_SRC(valTmp), TupInsertBefore, valTmp);
        TupReplaceSrc(valTmp, T_SRC(valTmp), T_DST(cv));
    }
    done = TupMakeLabel(newlabel());
    top = TupMakeLabel(newlabel());
    TupInsertBefore(t, top);
    c = TupMakeIntConst(ty, 0);
    cnt = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 0xff, 0);
    TupMakeTmpCompare(OPCMP, ty, cnt, c, TupInsertBefore, t);
    TupMakeBranch(OPBRANCH, CC_EQ, done, 0, 0, TupInsertBefore, t);
    st = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 0xff, 0);
    TupMakeUnary(OPASSIGN, ty, st, T_DST(valTmp), TupInsertBefore, t);
    c = TupMakeIntConst(T_TY(T_SRC(t)), 1);
    i = TupMakeTmpReg(T_TY(T_SRC(t)));
    i->u.reg.sym->def = TupMakeBinary(OPADD, T_TY(T_SRC(t)), i, T_SRC(t), c, TupInsertBefore, t);
    TupMakeUnary(OPASSIGN, T_TY(T_SRC(t)), T_DST(i->u.reg.sym->def), T_DST(i->u.reg.sym->def), TupInsertBefore, t);
    TupMakeBranch(OPGOTO, 0, top, 0, 0, TupInsertBefore, t);
    TupInsertBefore(t, done);
    resultCopy = TupCopy(res);
    TupInsertBefore(t, resultCopy);
    TupUnlink(t);
    TupFree(t);
    return resultCopy;
}

// 10b9a7d0  MscStringCat: expand strcat/wcscat into a find-end loop followed by a copy loop
static __forceinline TUPLE* catIntConst(TY cty, __int64 v)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = cty;
    c->u.icon.value = TupFixIval(v, cty);
    return c;
}
TUPLE* __fastcall MscStringCat(FUNC* f, TUPLE* t)
{
    TY ty = t->u.intrin.intrin == 0xa6 ? 0x1001 : 0x1002;
    TUPLE* defA = L_SYM(T_SRC(t))->def;       // definition of the source argument
    TUPLE* srcPtr;
    TUPLE* lastOp;
    TUPLE* c0;
    TUPLE* c1;
    TUPLE* anchor;
    TUPLE* l1;
    TUPLE* l2;
    TUPLE* l3;
    TUPLE* i;
    TUPLE* cmp;
    TUPLE* nt;
    TUPLE* tmp;
    TUPLE* direct;
    TY pty;

    defA->u.h.opcode = OPASSIGN;
    TupChangeSDSUtoSDMU(defA);
    lastOp = T_DST(defA);
    direct = T_SRC(defA);
    if (((((1 << (T_KIND(direct) & 0x1f)) & 6) != 0) && L_SYM(direct)->def != 0) || T_KIND(direct) != TK_SYM)
        direct = 0;
    L_SYM(T_NEXT(T_SRC(t)))->def->u.h.opcode = OPASSIGN;
    TupChangeSDSUtoSDMU(L_SYM(T_NEXT(T_SRC(t)))->def);
    pty = T_TY(lastOp);
    c0 = catIntConst(pty, ty & 0xfff);
    srcPtr = T_DST(t);
    if (((1 << (T_KIND(srcPtr) & 0x1f)) & 6) != 0 && L_SYM(srcPtr)->def != 0)
        TupChangeSDSUtoSDMU(L_SYM(srcPtr)->def);
    TupUnlinkDst(t, srcPtr);
    c1 = catIntConst(ty, 0);
    if (direct == 0)
        anchor = TupMakeUnary(OPASSIGN, pty, t, lastOp, TupInsertBefore, t);
    else
        anchor = T_PREV(t);
    l1 = TupMakeLabel(newlabel());
    TupInsertAfter(anchor, l1);
    cmp = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 0xff, 0);
    cmp = TupMakeTmpCompare(OPCMP, ty, cmp, c1, TupInsertAfter, l1);
    l2 = TupMakeLabel(newlabel());
    nt = TupMakeBranch(OPBRANCH, CC_NE, l2, T_DST(cmp), cmp, TupInsertAfter, cmp);
    TupMakeBinary(OPADD, pty, lastOp, c0, 0, TupInsertAfter, nt);
    i = TupMakeBranch(OPGOTO, 0, l1, 0, 0, TupInsertAfter, nt);
    TupInsertAfter(i, l2);
    tmp = TupMakeTmpVar(ty);
    TupMakeUnary(OPASSIGN, ty, tmp, TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 0xff, 0), TupInsertAfter, l2);
    TupMakeUnary(OPASSIGN, ty, TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 0xff, 0), tmp, TupInsertAfter, l2);
    TupMakeTmpCompare(OPCMP, ty, tmp, c1, TupInsertAfter, l2);
    l3 = TupMakeLabel(newlabel());
    TupMakeBranch(OPBRANCH, CC_EQ, l3, 0, 0, TupInsertAfter, l2);
    TupMakeBinary(OPADD, pty, lastOp, c0, 0, TupInsertAfter, l2);
    TupMakeBinary(OPADD, pty, lastOp, c0, 0, TupInsertAfter, l2);
    i = TupMakeBranch(OPGOTO, 0, l2, 0, 0, TupInsertAfter, l2);
    TupInsertAfter(i, l3);
    if (direct != 0)
        l3 = TupMakeUnary(OPASSIGN, pty, t, direct, TupInsertBefore, t);
    if (T_PREV(t) != 0)
        T_NEXT(T_PREV(t)) = T_NEXT(t);
    if (T_NEXT(t) != 0)
        T_PREV(T_NEXT(t)) = T_PREV(t);
    T_PREV(t) = 0;
    T_NEXT(t) = 0;
    TupFree(t);
    return l3;
}

// 10b9abf0  MscCompare: expand memcmp/strcmp/wcscmp (intrinsics 0xa5, 0xaa, others) into compare loops
static __forceinline TUPLE* cmpIntConst(TY cty, __int64 v)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = cty;
    c->u.icon.value = TupFixIval(v, cty);
    return c;
}
TUPLE* __fastcall MscCompare(FUNC* f, TUPLE* t)
{
    TY ty;
    TY pty;
    TY rty;
    TUPLE* cntDst = 0;
    TUPLE* a;
    TUPLE* b;
    TUPLE* c;
    TUPLE* res;
    TUPLE* top;
    TUPLE* l2;
    TUPLE* l3;
    TUPLE* l4;
    TUPLE* i;
    TUPLE* x;
    TUPLE* y;
    TUPLE* cmp;
    TUPLE* anchor;
    unsigned in = t->u.intrin.intrin;

    if (in != 0xa5) {
        if (in != 0xaa) {
            ty = 0x1002;
            goto common;
        }
        a = L_SYM(T_NEXT(T_NEXT(T_SRC(t))))->def;
        a->u.h.opcode = OPASSIGN;
        TupChangeSDSUtoSDMU(a);
        cntDst = T_DST(a);
    }
    ty = 0x1001;
common:
    a = L_SYM(T_SRC(t))->def;
    a->u.h.opcode = OPASSIGN;
    TupChangeSDSUtoSDMU(a);
    x = T_DST(a);
    L_SYM(T_NEXT(T_SRC(t)))->def->u.h.opcode = OPASSIGN;
    TupChangeSDSUtoSDMU(L_SYM(T_NEXT(T_SRC(t)))->def);
    pty = T_TY(x);
    c = cmpIntConst(pty, 0);
    res = T_DST(t);
    rty = T_TY(res);
    if (((1 << (T_KIND(res) & 0x1f)) & 6) != 0 && L_SYM(res)->def != 0)
        TupChangeSDSUtoSDMU(L_SYM(res)->def);
    TupUnlinkDst(t, res);
    top = TupMakeLabel(newlabel());
    TupInsertBefore(t, top);
    c = cmpIntConst(rty, 0);
    TupMakeUnary(OPASSIGN, rty, res, c, TupInsertBefore, t);      // result = 0
    if (in == 0xaa) {
        c = cmpIntConst(T_TY(cntDst), 0);
        cmp = TupMakeTmpCompare(OPCMP, T_TY(cntDst), cntDst, c, TupInsertBefore, t);
        TupMakeBranch(OPBRANCH, CC_EQ, 0, T_DST(cmp), cmp, TupInsertBefore, t);
    }
    l2 = TupMakeLabel(newlabel());
    TupInsertAfter(top, l2);
    x = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 1, 0);
    y = TupMakeTmpVar(ty);
    i = TupMakeUnary(OPASSIGN, ty, y, x, TupInsertBefore, top);
    x = T_DST(i);
    a = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 1, 0);
    y = TupMakeTmpVar(ty);
    i = TupMakeUnary(OPASSIGN, ty, y, a, TupInsertBefore, top);
    b = T_DST(i);
    l3 = TupMakeLabel(newlabel());
    cmp = TupMakeTmpCompare(OPCMP, ty, x, b, TupInsertBefore, top);
    TupMakeBranch(OPBRANCH, CC_NE, l3, T_DST(cmp), cmp, TupInsertBefore, top);
    c = cmpIntConst(rty, 0);
    TupMakeUnary(OPASSIGN, rty, res, c, TupInsertBefore, top);
    TupMakeBranch(OPGOTO, 0, l2, 0, 0, TupInsertBefore, top);
    TupInsertAfter(top, l3);
    l4 = TupMakeLabel(newlabel());
    TupMakeTmpCompare(OPCMP, ty, b, x, TupInsertBefore, top);
    TupMakeBranch(OPBRANCH, CC_UGT, l4, 0, 0, TupInsertBefore, top);
    c = cmpIntConst(rty, 1);
    TupMakeUnary(OPASSIGN, rty, res, c, TupInsertBefore, top);
    TupMakeBranch(OPGOTO, 0, l2, 0, 0, TupInsertBefore, top);
    TupInsertAfter(top, l4);
    if (in == 0xaa) {
        c = cmpIntConst(T_TY(cntDst), 1);
        cmp = TupMakeTmpCompare(OPCMP, T_TY(cntDst), cntDst, c, TupInsertBefore, top);
        TupMakeBranch(OPBRANCH, CC_NE, 0, T_DST(cmp), cmp, TupInsertBefore, top);
        TupMakeBinary(OPSUB, T_TY(cntDst), cntDst, c, 0, TupInsertBefore, top);
        c = cmpIntConst(pty, 1);
        TupMakeBinary(OPADD, pty, x, c, 0, TupInsertBefore, top);
    } else {
        l4 = TupMakeLabel(newlabel());
        c = cmpIntConst(ty, 0);
        cmp = TupMakeTmpCompare(OPCMP, ty, x, c, TupInsertBefore, top);
        TupMakeBranch(OPBRANCH, CC_NE, l4, T_DST(cmp), cmp, TupInsertBefore, top);
        TupMakeBinary(OPADD, pty, x, c, 0, TupInsertBefore, top);
    }
    TupMakeBinary(OPADD, pty, x, c, 0, TupInsertBefore, top);
    anchor = TupMakeBranch(OPGOTO, 0, top, 0, 0, TupInsertBefore, top);
    if (T_PREV(t) != 0)
        T_NEXT(T_PREV(t)) = T_NEXT(t);
    if (T_NEXT(t) != 0)
        T_PREV(T_NEXT(t)) = T_PREV(t);
    T_PREV(t) = 0;
    T_NEXT(t) = 0;
    TupFree(t);
    return top;
}

// 10b9b280  MscStringLen: expand strlen/wcslen into a scan loop; returns the instruction computing the length
TUPLE* __fastcall MscStringLen(FUNC* f, TUPLE* t)
{
    TY ty;
    int sz;
    TUPLE* d = L_SYM(T_SRC(t))->def;
    TUPLE* arg = d->u.instr.src;
    TUPLE* done;
    TUPLE* top;
    TUPLE* ptr;
    TUPLE* c;
    TUPLE* cmp;
    TUPLE* i;
    TUPLE* res;
    TUPLE* len;
    TY pty;
    int isSym;

    if (t->u.intrin.intrin == 0xa7) {
        ty = 0x1001;
        sz = 1;
    } else {
        ty = 0x1002;
        sz = 2;
    }
    isSym = ((1 << T_KIND(arg)) & 6);

    if ((isSym == 0 || L_SYM(arg)->def == 0) && isSym != 0) {
        TupUnlinkSrc(d, arg);
        if (T_PREV(d) != 0)
            T_NEXT(T_PREV(d)) = T_NEXT(d);
        if (T_NEXT(d) != 0)
            T_PREV(T_NEXT(d)) = T_PREV(d);
        T_PREV(d) = 0;
        T_NEXT(d) = 0;
        TupFree(d);
    } else {
        d->u.h.opcode = OPASSIGN;
        TupChangeSDSUtoSDMU(d);
        arg = T_DST(d);
    }
    pty = T_TY(arg);
    TupUnlinkDst(t, T_DST(t));
    done = TupMakeLabel(newlabel());
    ptr = TupMakeTmpVar(T_TY(arg));
    i = TupMakeUnary(OPASSIGN, T_TY(arg), ptr, arg, TupInsertBefore, t);
    top = TupMakeLabel(newlabel());
    TupInsertAfter(i, top);
    i = TupMakeIndir(OPBASED, ty, 0, 0, 0, 0, 1, 0);
    c = TupMakeIntConst(ty, 0);
    cmp = TupMakeTmpCompare(OPCMP, ty, i, c, TupInsertAfter, t);
    i = TupMakeBranch(OPBRANCH, CC_EQ, done, T_DST(cmp), cmp, TupInsertAfter, cmp);
    c = TupMakeIntConst(T_TY(ptr), sz);
    TupMakeBinary(OPADD, T_TY(ptr), ptr, ptr, c, TupInsertAfter, i);
    i = TupMakeBranch(OPGOTO, 0, top, 0, 0, TupInsertAfter, i);
    TupInsertAfter(i, done);
    res = TupMakeTmpReg(pty);
    len = TupMakeBinary(OPSUB, pty, res, ptr, arg, TupInsertAfter, done);
    res->u.reg.sym->def = len;
    if (sz - 2 == 0) {
        c = TupMakeIntConst(0x1004, 1);
        TupMakeTmpBinary(OPSHR, pty, T_DST(len), c, TupInsertAfter, len);
    }
    TyCompatible(T_TY(t), pty);
    i = TupMakeUnary(OPASSIGN, T_TY(t), 0, 0, TupInsertBefore, t);
    if (T_PREV(t) != 0)
        T_NEXT(T_PREV(t)) = T_NEXT(t);
    if (T_NEXT(t) != 0)
        T_PREV(T_NEXT(t)) = T_PREV(t);
    T_PREV(t) = 0;
    T_NEXT(t) = 0;
    TupFree(t);
    return i;
}

// 10b9b620  MscGSShadowPtrParams: /GS: copy vulnerable pointer parameters to protected locals
void __fastcall MscGSShadowPtrParams(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    TUPLE* entry;
    TUPLE* l;
    TUPLE* eff;
    TUPLE* where;
    SYM* sy;
    SYM* b;
    unsigned noRet = e->flags & 0x40;
    GSNODE* n;

    f->flags &= ~1u;
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        FOR_ALL_SYMS(sy) {
            if ((sy->fl7 & 0x20) != 0)
                sy->fl6 |= 8;
        }
        if ((Module->flags44c & MODFLAG_GS) != 0 && MscGSIsPtrParamCandidateFunction(f) != 0) {
            for (entry = T_NEXT(FIRSTBLK(f)->first); entry != 0 && T_KIND(entry) != TK_ENTRY; entry = T_NEXT(entry))
                ;
            MscGSInitShadowParams(f, entry);
            MscGSVisitAllAppearancesFwd(f, entry, T_NEXT(FIRSTBLK(f)->first), MscGSMarkParamCands);
            MscGSPropagateVulnerable();
            for (l = (TUPLE*)entry->u.ins.x24.formals; l != 0; l = T_NEXT(l)) {
                b = L_SYM(l)->base;
                if ((b->ssr->attr & 0x1f) == 6 && (b->ssr->flags & 0x40000000) == 0)
                    AT32(b, 0x38) = 0;
                if (noRet != 0 && T_NEXT(l) == 0)
                    AT32(b, 0x38) = 0;
            }
            where = T_NEXT(entry);
            eff = 0;
            for (l = (TUPLE*)entry->u.ins.x24.formals; l != 0; l = T_NEXT(l)) {
                if (AT32(L_SYM(l)->base, 0x38) != 0)
                    MscGSMakeProtectedCopy(f, where, L_SYM(l)->base, l, 0, &eff);
            }
            if (f->retSym != 0 && f->retSym->u28.leaf != 0 && 0) { }
            if (f->retSym != 0 && AT32(f->retSym, 0x10) != 0 && AT32(L_SYM((TUPLE*)AT32(f->retSym, 0x10))->base, 0x38) != 0) {
                SYM* rs = SymMakeUserVar((SSR*)f->retSym);
                TUPLE* rl = TupAlloc(TK_SYM);
                T_OP(rl) = OPLOCAL;
                T_TY(rl) = TyPtrType;
                rl->u.sym.u.sym = rs;
                MscGSMakeProtectedCopy(f, where, rs, rl, 0, &eff);
            }
            if ((f->flags & 1) != 0) {
                if (eff != 0) {
                    T_PREV(eff) = T_PREV(where);
                    T_PREV(where) = eff;
                    T_NEXT(eff) = where;
                    T_NEXT(T_PREV(eff)) = eff;
                }
                MscGSVisitAllAppearancesFwd(f, entry, where, MscGSReplaceVulnerableAppearances);
            }
            MscGSCleanupShadowParams();
        }
    }
}

// 10b9b820  MscGSInitShadowParams: reset the per-SYM /GS state and collect the pointer-like parameters
void __fastcall MscGSInitShadowParams(FUNC* f, TUPLE* entry)
{
    unsigned flags = f->entry->flags;
    TUPLE* l;
    SYM* sy;
    SYM* b;
    SBV* bv;
    GSNODE* n;

    FOR_ALL_SYMS(sy) {
        AT32(sy, 0x38) = 0;
        AT32(sy, 0x34) = 0;
        AT32(sy, 0x40) = 0;
        AT32(sy, 0x3c) = 1;
    }
    MscGSPtrParamSymList = 0;
    for (l = (TUPLE*)entry->u.ins.x24.formals;; l = T_NEXT(l)) {
        if (l == 0 || ((flags & 0x40) != 0 && T_NEXT(l) == 0)) {
            MscGSVulnerableSymKeysBv = SbvCreateInl(7);
            return;
        }
        b = L_SYM(l)->base;
        if ((b->fl6 & 8) != 0 ||
            (b->ssr != 0 && ((b->ssr->attr & 0x1f) == 3 || (b->ssr->attr & 0x1f) == 4 || (b->ssr->attr & 0x1f) == 0xc))) {
            bv = SbvCreateInl(7);
            AT32(b, 0x40) = (unsigned)bv;
            SbvSetBitInl(b->key, bv);
            n = (GSNODE*)getmem(7, 8);
            n->next = MscGSPtrParamSymList;
            n->sym = b;
            MscGSPtrParamSymList = n;
        }
    }
}

// 10b9b9d0  MscGSCleanupShadowParams: free the /GS bit vectors
void __fastcall MscGSCleanupShadowParams(void)
{
    SYM* sy;
    if (MscGSVulnerableSymKeysBv != 0) {
        SbvFreeHInl(MscGSVulnerableSymKeysBv);
    }
    MscGSVulnerableSymKeysBv = 0;
    FOR_ALL_SYMS(sy) {
        if (AT32(sy, 0x40) != 0) {
            SbvFreeHInl((SBV*)AT32(sy, 0x40));
            AT32(sy, 0x40) = 0;
        }
    }
}

// 10b9ba60  MscGSPropagateVulnerable: a pointer parameter that shares a bit with a vulnerable key is itself vulnerable
void __fastcall MscGSPropagateVulnerable(void)
{
    GSNODE* n;
    for (n = MscGSPtrParamSymList; n != 0; n = n->next) {
        if (SbvAnyCommon((SBV*)AT32(n->sym, 0x40), MscGSVulnerableSymKeysBv) != 0)
            AT32(n->sym, 0x38) = 1;
    }
}

// 10b9baa0  MscGSMakeProtectedCopy: make a local "<name>$GSCopy" and copy the parameter into it
void __fastcall MscGSMakeProtectedCopy(FUNC* f, TUPLE* where, SYM* sym, TUPLE* leaf, TUPLE* unused, TUPLE** effect)
{
    unsigned attrLow = sym->ssr->attr & 0x1f;
    unsigned cls = TY_CLASS(T_TY(leaf));
    int size;
    SSR* cs;
    SYM* cp;
    SYM* eq;
    TUPLE* src;
    TY ty;
    char* nm;
    TY lty;
    (void)unused;

    f->flags |= 1;
    if (cls == 6 || cls == 7)
        size = sym->size;
    else
        size = TY_SIZE(T_TY(leaf));
    cs = newnametabwithname(0, (SSR**)f->symtab, attrLow, size, 1, 0, 1, sym->ssr->flags & 0x44000000, 0);
    if (sym->ssr->name != 0) {
        char* suffix = "GSCopy";
        int n = (int)strlen(sym->ssr->name) + (int)strlen(suffix) + 2;
        nm = (char*)getmem(0, n);
        sprintf_s(nm, n, "%s$%s", sym->ssr->name, suffix);
        cs->name = nm;
    }
    cp = SymMakeUserVar(cs);
    AT32(sym, 0x34) = (unsigned)cp;
    ty = cp->ty;
    eq = SymMakeEquiv(cp, ty, ty & 0xfff, 0);
    src = TupAlloc(TK_SYM);
    T_OP(src) = SymExtractOpcode[eq->kind];
    T_TY(src) = ty;
    src->u.sym.u.sym = eq;
    if (TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) {
        if (size < 0x1000) {
            TUPLE* sz = TupAlloc(TK_ICONST);
            sz->u.icon.value = ty & 0xfff;
            T_OP(sz) = OPICONST;
            T_TY(sz) = 0x2004;
            TupMakeMbUnary(OPMBASSIGN, ty, src, leaf, sz, TupInsertBefore, where);
        } else {
            TUPLE* a1;
            TUPLE* a2;
            TUPLE* a3;
            TUPLE* sl;
            TUPLE* call;
            src = TupAlloc(TK_SYM);
            T_OP(src) = SymExtractOpcode[eq->kind];
            T_TY(src) = TyPtrType;
            src->u.sym.u.sym = eq;
            a1 = TupMakeTmpUnary(OPARG, TyPtrType, src, TupInsertBefore, where);
            sl = TupAlloc(TK_SYM);
            T_OP(sl) = SymExtractOpcode[sym->kind];
            T_TY(sl) = TyPtrType;
            sl->u.sym.u.sym = sym;
            a2 = TupMakeTmpUnary(OPARG, TyPtrType, sl, TupInsertBefore, where);
            sl = TupAlloc(TK_ICONST);
            sl->u.icon.value = size;
            T_OP(sl) = OPICONST;
            T_TY(sl) = 0x2004;
            a3 = TupMakeTmpUnary(OPARG, 0, sl, TupInsertBefore, where);
            call = TupMakeIntrinsic(OPINTRINSIC, TyPtrType, 0, T_DST(a1), T_DST(a2), T_DST(a3), 0, 0xac, TupInsertBefore, where);
            if (PogoFlag != 0 && (PogoMdIntrinIsCall(0xac) != 0 || CgiIntrinProducesFlow(0xac) != 0)) {
                FPogoAnyIntrinsics = 1;
                AT8(PogoSetCallIntrInfo(call, 0), 0x49) |= 0x20;
            }
        }
    } else {
        TupMakeUnary(OPASSIGN, ty, src, leaf, TupInsertBefore, where);
    }
    lty = T_TY(leaf);
    if (TyPtrType != lty) {
        TUPLE* ef = TupAlloc(TK_EHINSTR);
        ef->u.h.iflags |= 1;
        AT8(ef, 0x30) |= 2;
        ef->u.ins.line = LineOffset;
        T_OP(ef) = OPSIDEEFFECT;
        T_TY(ef) = lty;
        TupAppendDst(ef, leaf);
        T_PREV(ef) = T_PREV(where);
        T_PREV(where) = ef;
        T_NEXT(ef) = where;
        T_NEXT(T_PREV(ef)) = ef;
        return;
    }
    if (*effect == 0) {
        TUPLE* ef = TupAlloc(TK_EHINSTR);
        ef->u.h.iflags |= 1;
        T_OP(ef) = OPSIDEEFFECT;
        T_TY(ef) = TyPtrType;
        ef->u.ins.line = LineOffset;
        AT8(ef, 0x30) |= 2;
        *effect = ef;
    }
    TupAppendDst(*effect, leaf);
}

// 10b9be40  MscGSIsPtrParamCandidateFunction: /GS pointer shadowing applies (esi = FUNC)
int __fastcall MscGSIsPtrParamCandidateFunction(FUNC* f)
{
    if (AT8(f, 0xae) & 1)
        return 0;
    if (Wvm_flag != 0)
        return 0;
    if ((f->entry->flags & 0x400) != 0)
        return 0;
    if (MscInlineAsmAssumesCallingConvention(f, (SSR*)f->entry) != 0)
        return 0;
    MscGSHasUnsafeBuffers = 0;
    walk_syms_with_context(MscGSLookForUnsafeBuffersHelper, 1, f);
    return MscGSHasUnsafeBuffers;
}

// 10b9be90  MscGSLookForUnsafeBuffersHelper: walk_syms_with_context callback; the function has an array that /GS would pad
void __fastcall MscGSLookForUnsafeBuffersHelper(void* ctx, SSR* s)
{
    if (MscGSHasUnsafeBuffers == 0 && s->sym != 0 && s->cls == 1) {
        unsigned sclass = (s->attr >> 14) & 7;
        if (sclass == 1 || sclass == 3) {
            if (MdmGSBufferCandidate(ctx, s) != 0)
                MscGSHasUnsafeBuffers = 1;
        }
    }
}

// 10b9bed0  MscGSReplaceVulnerableAppearances: rewrite parameter leaves of one tuple to their protected copies
void __fastcall MscGSReplaceVulnerableAppearances(FUNC* f, TUPLE* entry, TUPLE* t)
{
    TUPLE* cur = T_SRC(t);
    TUPLE* l;
    int inDst = 0;
    SYM* sym;
    SYM* eq;
    (void)f; (void)entry;
    for (;;) {
        if (cur == 0) {
            if (inDst++)
                return;
            cur = T_DST(t);
            if (cur == 0)
                return;
        }
        l = T_NEXT(cur);
        switch (T_KIND(cur)) {
        case TK_REG: case TK_SYM: case TK_DATAADDR:
            sym = L_SYM(cur);
            break;
        case TK_EA: case TK_INDIR:
            sym = cur->u.mem.sym;
            break;
        default:
            goto next;
        }
        if (sym != 0 && sym->base->kind == SK_PARAM && (eq = (SYM*)AT32(sym->base, 0x34)) != 0) {
            eq = SymMakeEquiv(eq, sym->ty, sym->size, sym->offset);
            if (eq != 0) {
                if (T_KIND(cur) > TK_DATAADDR)
                    cur->u.mem.sym = eq;
                else
                    cur->u.reg.sym = eq;
            }
        }
    next:
        cur = l;
    }
}

// 10b9bf70  MscGSVisitAllAppearancesFwd: call fn on every instruction, descending into inline functions and asm lists
void __fastcall MscGSVisitAllAppearancesFwd(FUNC* f, TUPLE* entry, TUPLE* t, void (__fastcall* fn)(FUNC*, TUPLE*, TUPLE*))
{
    FUNC* f2;
    for (; t != 0; t = T_NEXT(t)) {
        unsigned char k = T_KIND(t);
        if (k != TK_ENTRY && (t->u.h.iflags & 1) != 0) {
            unsigned op = T_OP(t);
            if (op == OPPUSHSTATE) {
                f2 = (FUNC*)AT32(ATP(t->u.eh.aux, 4), 0x34);
                if (f2 != 0)
                    MscGSVisitAllAppearancesFwd(f2, entry, ((BLOCK*)f2->fg->g.first)->first, fn);
            } else if (k == TK_TUPLIST && op == OPASM) {
                MscGSVisitAllAppearancesFwd(f, entry, t->u.tl.list, fn);
            } else if (op == OPASSUME) {
                MscGSVisitAllAppearancesFwd(f, entry, (TUPLE*)t->u.eh.aux, fn);
            }
            fn(f, entry, t);
        }
    }
}

// 10b9c000  MscGSMarkPtrSym: set the leaf's symbol in the vulnerable-key set
void __fastcall MscGSMarkPtrSym(TUPLE* l)
{
    SYM* sym;
    if (T_KIND(l) == TK_REG && l->u.reg.reg->kind == SK_REG)
        return;
    switch (T_KIND(l)) {
    case TK_REG: case TK_SYM: case TK_DATAADDR:
        sym = L_SYM(l);
        break;
    case TK_EA: case TK_INDIR:
        sym = l->u.mem.sym;
        break;
    default:
        sym = 0;
    }
    if (sym != 0 && sym->base != 0)
        SbvSetBitGInl(sym->base->key, MscGSVulnerableSymKeysBv);
}

// 10b9c080  MscGSPropagatePtrUse: if a source's symbol is tracked by a pointer parameter, the destination joins its key set
void __fastcall MscGSPropagatePtrUse(TUPLE* t)
{
    TUPLE* d;
    TUPLE* s;
    SYM* ds;
    SYM* ss;
    GSNODE* n;

    for (d = T_DST(t); d != 0; d = T_NEXT(d)) {
        switch (T_KIND(d)) {
        case TK_REG: case TK_SYM: case TK_DATAADDR: ds = L_SYM(d); break;
        case TK_EA: case TK_INDIR: ds = d->u.mem.sym; break;
        default: ds = 0;
        }
        if (ds == 0 || (ds = ds->base) == 0)
            continue;
        for (s = T_SRC(t); s != 0; s = T_NEXT(s)) {
            switch (T_KIND(s)) {
            case TK_REG: case TK_SYM: case TK_DATAADDR: ss = L_SYM(s); break;
            case TK_EA: case TK_INDIR: ss = s->u.mem.sym; break;
            default: ss = 0;
            }
            if (ss == 0 || (ss = ss->base) == 0)
                continue;
            for (n = MscGSPtrParamSymList; n != 0; n = n->next) {
                SBV* bv = (SBV*)AT32(n->sym, 0x40);
                if (SbvTestBit(bv, ss->key))
                    SbvSetBit(ds->key, bv);
            }
        }
    }
}

// 10b9c250  MscGSMarkParamCands: visitor for MscGSShadowPtrParams: mark pointer symbols a tuple stores or passes
void __fastcall MscGSMarkParamCands(FUNC* f, TUPLE* entry, TUPLE* t)
{
    __declspec(noinline) void __fastcall MscGSMarkPtrSym(TUPLE* l);
    TUPLE* l;
    TUPLE* d;
    SYM* sym;
    SYM* b;
    int inDst;
    unsigned op;
    int idx;
    (void)f; (void)entry;

    // forget the "visited" mark (+0x3c) on every equivalent of a data-address operand
    l = T_SRC(t);
    inDst = 0;
    for (;; l = T_NEXT(l)) {
        if (l == 0) {
            if (inDst++ != 0)
                break;
            l = T_DST(t);
            if (l == 0)
                break;
        }
        if (T_KIND(l) == TK_DATAADDR) {
            for (b = L_SYM(l)->base; b != 0; b = b->equivNext)
                AT32(b, 0x3c) = 0;
        }
    }
    MscGSPropagatePtrUse(t);
    op = T_OP(t);
    if (op > 0 && op < 0x273) {
        inDst = 0;
        for (l = T_SRC(t);; l = T_NEXT(l)) {
            if (l == 0) {
                if (inDst++ != 0)
                    break;
                l = T_DST(t);
                if (l == 0)
                    break;
            }
            MscGSMarkPtrSym(l);
        }
    } else if ((op == OPASSIGN || op == OPMBASSIGN) && T_KIND(T_DST(t)) == TK_INDIR) {
        d = T_DST(t);
        if (d->u.mem.base != 0)
            MscGSMarkPtrSym(d->u.mem.base);
        if (d->u.mem.index != 0)
            MscGSMarkPtrSym(d->u.mem.index);
        sym = d->u.mem.sym;
        if (sym != 0 && sym->kind == SK_PARAM) {
            if ((sym->fl6 & 8) != 0 ||
                (sym->base->ssr != 0 && ((sym->base->ssr->attr & 0x1f) == 3 || (sym->base->ssr->attr & 0x1f) == 4 ||
                                         (sym->base->ssr->attr & 0x1f) == 0xc)))
                AT32(sym->base, 0x38) = 1;
        }
    } else if (T_KIND(t) == TK_CALL) {
        MscGSMarkPtrSym(T_SRC(t));
        idx = 0;
        for (l = T_NEXT(T_SRC(t)); l != 0; l = T_NEXT(l)) {
            if (MscGSCallArgIsVulnerable(t, idx))
                MscGSMarkPtrSym(l);
            idx++;
        }
    } else if (T_KIND(t) == TK_INTRINSIC) {
        if ((Intrin_attrs[t->u.intrin.intrin].flags & 0xc800) != 0)
            for (l = T_SRC(t); l != 0; l = T_NEXT(l))
                MscGSMarkPtrSym(l);
    }
    // a vulnerable /GS buffer parameter that is aliased by a pointer-typed equivalent is itself vulnerable
    inDst = 0;
    for (l = T_SRC(t);; l = T_NEXT(l)) {
        if (l == 0) {
            if (inDst++ != 0)
                break;
            l = T_DST(t);
            if (l == 0)
                break;
        }
        switch (T_KIND(l)) {
        case TK_REG: case TK_SYM: case TK_DATAADDR: sym = L_SYM(l); break;
        case TK_EA: case TK_INDIR: sym = l->u.mem.sym; break;
        default: sym = 0;
        }
        b = sym != 0 ? sym->base : 0;
        if (b != 0 && b->kind == SK_PARAM && (b->ssr->attr & 0x1f) == 6 && (b->ssr->flags & 0x40000000) != 0) {
            int hit = 0;
            if ((b->ssr->flags & 0x4000000) != 0)
                hit = 1;
            else {
                SYM* e;
                for (e = b; e != 0; e = e->equivNext)
                    if ((e->fl6 & 8) != 0)
                        hit = 1;
            }
            if (hit)
                AT32(b, 0x38) = 1;
        }
    }
}

// 10b9c480  MscMakeArrayPad: create the "__$ArrayPad" local (edi = FUNC)
void __fastcall MscMakeArrayPad(FUNC* f)
{
    SSR* s = newnametab(f->symtab, 1, 4, 1, 0, 1, 0, 0);
    SYM* sym;
    s->name = "__$ArrayPad";
    AT32(s, 0x5f) = 1;
    sym = SymMakeUserVar(s);
    sym->fl6 |= 4;
    f->flags |= 2;
    AT32(f, 0x5c) = (unsigned)s;
}

// 10b9c4c0  MscGSMakeArrayPadIfNeeded: first buffer candidate in a /GS function gets the array pad
void __fastcall MscGSMakeArrayPadIfNeeded(FUNC* f, SSR* s)
{
    unsigned sclass;
    if (s->cls == 1 && ((sclass = (s->attr >> 14) & 7) == 1 || sclass == 3) && (Module->flags44c & MODFLAG_GS) != 0 &&
        AT32(f, 0x5c) == 0 && (CurFunc->entry->flags & 0x480) == 0) {
        if (MdmGSBufferCandidate(f, s) != 0)
            MscMakeArrayPad(f);
    }
}

// 10b9c520  MscGSRecordVulnerableParameters: save the mask of non-vulnerable parameters in the call-graph node
void __fastcall MscGSRecordVulnerableParameters(FUNC* f)
{
    SSR_FUNC* e;
    TUPLE* entry;
    TUPLE* l;
    unsigned mask = 0;
    unsigned idx;
    SSR* ret;

    for (entry = T_NEXT(FIRSTBLK(f)->first); entry != 0 && T_KIND(entry) != TK_ENTRY; entry = T_NEXT(entry))
        ;
    e = f->entry;
    MscGSInitShadowParams(f, entry);
    MscGSVisitAllAppearancesFwd(f, entry, T_NEXT(FIRSTBLK(f)->first), MscGSMarkParamCands);
    MscGSPropagateVulnerable();
    ret = (SSR*)f->retSym;
    idx = (ret != 0);
    for (l = (TUPLE*)entry->u.ins.x24.formals; l != 0; l = T_NEXT(l)) {
        if (AT32(L_SYM(l)->base, 0x38) == 0)
            mask |= 1u << idx;
        idx++;
        if (idx == 0x20)
            break;
    }
    if (ret != 0 && ret->sym != 0 && AT32(ret->sym->base, 0x38) == 0)
        mask |= 1;
    if (BottomOpt != 0 && e->cg != 0 &&
        ((SSR_FUNC*)e == (SSR_FUNC*)e->cg->entry || (PogoMasterFlag == 1 && AT32(e, 0xac) == (unsigned)e->cg->entry)))
        AT32(e->cg, 0x6c) = mask;
    MscGSCleanupShadowParams();
}

// 10b9c5f0  MscGSCallArgIsVulnerable: argument idx (edi) of a call: is it passed to a parameter the callee treats as unsafe
int __fastcall MscGSCallArgIsVulnerable(TUPLE* call, unsigned idx)
{
    TUPLE* callee;
    SSR_FUNC* s;
    CGNODE* cg;
    unsigned mask;

    if (idx < 0x20) {
    callee = T_SRC(call);
    if (T_KIND(callee) == TK_CODEADDR) {
        s = (SSR_FUNC*)callee->u.sym.u.ssr;
    } else {
        if (((1 << T_KIND(callee)) & 0x1e) == 0)
            return 1;
        s = (SSR_FUNC*)L_SYM(callee)->base->ssr;
        if (s == 0 || (s->attr & 0x400) == 0)
            return 1;
    }
    if (s != 0 && s->cls == 4 && (s->attr & 0x4000) != 0 && BottomOpt != 0 && (cg = s->cg) != 0 &&
        ((void*)s == (void*)cg->entry || (PogoMasterFlag == 1 && AT32(s, 0xac) == (unsigned)cg->entry)) &&
        (mask = AT32(cg, 0x6c)) != 0) {
        if ((void*)s != (void*)cg->entry && (PogoMasterFlag != 1 || AT32(s, 0xac) != (unsigned)cg->entry))
            mask = 0;
        return ((1u << idx) & mask) == 0;
    }
    }
    return 1;
}

// 10b9c6c0  MscTypeIntrinArgs: make every argument an OPARG of the intrinsic's declared argument type
void __fastcall MscTypeIntrinArgs(TUPLE* t)
{
    unsigned in = t->u.intrin.intrin;
    u16* at;
    TUPLE* l;
    TUPLE* nx;
    TUPLE* def;
    TUPLE* tmp;
    TUPLE* cur;
    TUPLE* prev;
    int i = 0;
    u16 ty;

    switch (in) {
    case 0xb1: case 0xdb: case 0x220:
        return;
    }
    {
        at = MscGetIntrinArgType(in);
        for (l = T_SRC(t); l != 0; l = nx) {
            def = L_SYM(l)->def;
            nx = T_NEXT(l);
            if (T_OP(def) != OPARG) {
                TupChangeLeafType(def->u.instr.src, T_TY(def->u.instr.src));
                tmp = TupMakeTmpUnary(OPARG, T_TY(def->u.instr.src), def->u.instr.src, TupInsertBefore, def);
                T_NEXT(T_PREV(def)) = T_NEXT(def);
                T_PREV(T_NEXT(def)) = T_PREV(def);
                TupFree(def);
                l = TupReplaceSrc(t, l, T_DST(tmp));
            }
            ty = at[i < 8 ? i : 7];
            if (i > 7 && (Intrin_attrs[in].flags & 0x10) != 0)
                ICE(0x1455);
            def = L_SYM(l)->def;
            cur = def->u.instr.src;
            if (ty != 0 && ty != T_TY(cur)) {
                TupUnlinkSrc(def, cur);
                RdrAddCvts(&cur, ty, &cur);
                TupAppendSrc(def, cur);
                T_TY(def) = ty;
                T_TY(T_DST(def)) = ty;
                T_TY(l) = T_TY(T_DST(def));
                L_SYM(l)->ty = ty;
                L_SYM(l)->size = L_SYM(l)->ty & 0xfff;
            }
            i++;
        }
    }
}

// 10b9c870  MscGetIntrinArgType: the 8 argument types of an intrinsic (static buffer)
unsigned short* __fastcall MscGetIntrinArgType(int intrin)
{
    int i;
    if ((Intrin_attrs[intrin].flags & 0x10) == 0) {
        u16 t = (u16)Intrin_attrs[intrin].f4;
        IntrinArgTypeBuf[0] = t;
        IntrinArgTypeBuf[1] = t;
        IntrinArgTypeBuf[2] = t;
        IntrinArgTypeBuf[3] = t;
        IntrinArgTypeBuf[4] = t;
        IntrinArgTypeBuf[5] = t;
        IntrinArgTypeBuf[6] = t;
        IntrinArgTypeBuf[7] = t;
        return IntrinArgTypeBuf;
    }
    i = 0;
    {
        short code = 0x5f2;
        do {
            if (code == intrin)
                break;
            i++;
            code = Diff_arg_intrinsics[i].intrin;
        } while (code != 0);
    }
    {
        short final_code = Diff_arg_intrinsics[i].intrin;
        if (final_code == intrin) {
            int k;
            for (k = 0; k < 8; k++)
                IntrinArgTypeBuf[k] = Diff_arg_intrinsics[i].args[k];
            return IntrinArgTypeBuf;
        }
    }
    ICE(0x1481);
}

// 10b9c990  MscGetIntrinReturnType
unsigned short __fastcall MscGetIntrinReturnType(int intrin)
{
    int i;
    if (Wvm_flag != 0 || intrin == 0x21b || intrin == 0x220)
        return 0;
    if ((Intrin_attrs[intrin].flags & 0x10) == 0)
        return (u16)Intrin_attrs[intrin].f4;
    i = 0;
    {
        short code = 0x5f2;
        do {
            if (code == intrin)
                break;
            i++;
            code = Diff_arg_intrinsics[i].intrin;
        } while (code != 0);
    }
    if (Diff_arg_intrinsics[i].intrin == intrin)
        return Diff_arg_intrinsics[i].ret;
    ICE(0x14ad);
}

// 10b9ca20  MscUnlinkAndFreeArgs: unlink and free the argument definitions of an instruction
__declspec(noinline) void __fastcall MscUnlinkAndFreeArgs(TUPLE* t)
{
    TUPLE* l;
    TUPLE* def;
    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        if (T_KIND(l) != TK_SYMSET) {
            def = L_SYM(l)->def;
            T_NEXT(T_PREV(def)) = T_NEXT(def);
            T_PREV(T_NEXT(def)) = T_PREV(def);
            TupFree(def);
        }
    }
}

// 10b9ca60  MscOpcodeAddr: memory operand of block type (0x6000|size) addressed by the first source of an instruction
TUPLE* __fastcall MscOpcodeAddr(TUPLE* t, int size, unsigned char pas)
{
    TUPLE* src = T_SRC(t);
    TY ty = (TY)(size | 0x6000);
    SYM* eq;
    TUPLE* l;
    TUPLE* base = src;

    switch (T_KIND(src)) {
    case TK_REG:
    case TK_SYM:
        break;                                   // use the leaf itself as the base
    case TK_DATAADDR:
        eq = SymMakeEquiv(src->u.sym.u.sym, ty, size, 0);
        l = TupAlloc(TK_SYM);
        T_OP(l) = T_OP(src);
        T_TY(l) = ty;
        l->u.sym.u.sym = eq;
        return l;
    case TK_CODEADDR:
        base = T_DST(TupMakeTmpUnary(OPASSIGN, T_TY(t), src, TupInsertBefore, t));
        break;
    case TK_INDIR:
    case TK_ICONST:
    case TK_8:
    case TK_FCONST:
        base = T_DST(TupMakeTmpUnary(OPASSIGN, T_TY(t), src, TupInsertBefore, t));
        break;
    default: __assume(0);
    }
    return TupMakeIndir(OPBASED, ty, 0, 0, base, 0, pas, 0);
}

// 10b9cb10  MscHasStructParam: does a parameter of this type/size need the struct-param path
enum struct_param_size { SPS_0 = 0, SPS_4 = 4, SPS_8 = 8, SPS_12 = 12, SPS_16 = 16, SPS_20 = 20 };
int __fastcall MscHasStructParam(int argNum, enum struct_param_size size, unsigned long ty)
{
    switch (size) {
    case SPS_0: case SPS_4: case SPS_8: case SPS_12: case SPS_16: case SPS_20: {
        unsigned cls = (u16)ty >> 12;
        switch (cls) {
        case 5: return size == 8;
        case 6:
            if ((unsigned)argNum == 0 || (unsigned)argNum > 8 || ((unsigned)argNum & ((unsigned)argNum - 1)) != 0) {
                if (Wvm_flag == 0)
                    return 1;
            }
            break;
        case 7:
        default:
            return 0;
        }
        return 0;
    }
    default: __assume(0);
    }
}

// 10b9cbc0  MscFltInit: build the constants Flzero, Flone, ... in long-double (FM) form
void __fastcall MscFltInit(void)
{
    FUNC* cf = CurFunc;
    unsigned char ud;
    REALT tmp;
    double d;
    int i;
    unsigned u = 0x80000000u;
    _FMu4_rt(&u, &tmp);
    ud = cf == 0 ? 1 : (unsigned char)((cf->pragstat >> 12) & 1);
    _FMadd(&tmp, &tmp, &Fltwopow32, ud);
    i = 0;
    _FMi4_rt(&i, &Flzero);
    i = 1;
    _FMi4_rt(&i, &Flone);
    i = -1;
    _FMi4_rt(&i, &Flneg1);
    i = 2;
    _FMi4_rt(&i, &Fltwo);
    ud = cf == 0 ? 1 : (unsigned char)((cf->pragstat >> 12) & 1);
    _FMneg(&Flzero, &Flnegzero, ud);
    d = 1.4426950408889634;
    _FMr8_rt(&d, &Fl2PowE);
    _FMqnan();
}

// 10b9ccd0  MscMemCpyWarning: warn (C4789-style 0x315) when a constant copy size exceeds the destination object
void __fastcall MscMemCpyWarning(TUPLE* dst, TUPLE* size)
{
    SSR* s;
    if (T_KIND(dst) == TK_DATAADDR && T_KIND(size) == TK_ICONST && (s = L_SYM(dst)->base->ssr) != 0 &&
        (s->attr & 0x1e0) != 0x40) {
        if ((int)s->size < size->u.icon.value)
            warning(1, 0x315);
    }
}

// 10b9cd20  do_allotemp: find or create a module-level temp SSR for the given key (cached in Allotemp_list)
SSR* __fastcall do_allotemp(unsigned long key0, int bt, unsigned size, FUNC* f, unsigned char align, int dyn)
{
    ALLOTEMP* n;
    SSR* s;
    SSR* r;

    for (n = Allotemp_list; n != 0; n = n->next) {
        if ((u32)AT32(n, 8) == key0)
            return (SSR*)AT32(n, 4);
    }
    n = (ALLOTEMP*)getmem(0, 0xc);
    n->next = Allotemp_list;
    AT32(n, 8) = key0;
    Allotemp_list = n;
    r = (SSR*)symtablook(f->symtab, key0);
    if (r == 0) {
        int key;
        int a = 0;
        s = (SSR*)getmem(0, ssr_sizeof(1));
        key = Key;
        s->fl32 |= 0x10;
        s->module = Module;
        s->cls = 1;
        s->name = 0;
        if (key == 0)
            fatal(0x37);
        s->flags |= 0x2000;
        Key = key + 1;
        s->attr = (s->attr & 0xfffe7e80) | (bt & 0x1f) | 0x204080;
        s->key = key;
        s->subcls = 0x26;
        s->size = size;
        if (AlignmentInfo == 0) {
            unsigned v = size;
            if ((int)v >= 8)
                v = 8;
            while (v >>= 1)
                a++;
            s->attr = ((a << 0x19) ^ s->attr) & 0x1e000000 ^ s->attr;
        } else {
            s->attr = (((unsigned)(unsigned char)(align - 1) << 0x19) ^ s->attr) & 0x1e000000 ^ s->attr;
        }
        if (dyn != 0)
            s->attr2 |= 0x10;
        SsrSegmap(s);
        datalloc(s);
        r = putsym(f->symtab, s);
    }
    AT32(n, 4) = (int)r;
    {
        SYMLISTNODE* ns = (SYMLISTNODE*)getmem(0, 8);
        ns->ssr = r;
        ns->next = NewSyms;
        NewSyms = ns;
    }
    return r;
}

// 10b9ce90  init_hashtab: new hash table of 0x7f buckets keyed through hashfn
struct hashtab* __fastcall init_hashtab(int heap, int unused, unsigned long (__fastcall* hashfn)(unsigned long))
{
    struct hashtab* h = (struct hashtab*)getmem(4, 0x10);
    (void)heap; (void)unused; (void)hashfn;
    h->heap = 4;
    h->nbuckets = 0x7f;
    h->hash = RefTIHashTabFunc;
    h->buckets = (HASHENT**)getmem(4, 0x1fc);
    return h;
}

// 10b9ced0  get_hashtab: look up a key (edi) in the RefTI hash table; *found = 1 when present
unsigned long __fastcall get_hashtab(struct hashtab* h, unsigned long key, int* found)
{
    HASHENT* e;
    unsigned long v;
    h = RefTIHashTable;
    e = h->buckets[h->hash(key) % h->nbuckets];
    for (;; e = e->next) {
        if (e == 0) {
            *found = 0;
            return 0;
        }
        if (e->key == key)
            break;
    }
    v = e->value;
    *found = 1;
    return v;
}

// 10b9cf10  put_hashtab: insert (key in ebx, value) into the RefTI hash table
void __fastcall put_hashtab(struct hashtab* h, unsigned long key, unsigned long value)
{
    HASHENT* e;
    unsigned b;
    h = RefTIHashTable;
    e = (HASHENT*)getmem(h->heap, 0xc);
    b = h->hash(key) % h->nbuckets;
    e->next = h->buckets[b];
    e->key = key;
    e->value = value;
    h->buckets[b] = e;
}

// 10b9cf50  MscFindFloatConst: find an existing float constant of the same size; returns its SYM (value in ebx)
SYM* __fastcall MscFindFloatConst(struct s_realt* value, int size)
{
    FLOATREC* r;
    for (r = Floathead; r != 0; r = r->next) {
        if (size == r->size && memcmp(value, &r->value, 10) == 0) {
            SYM* eq = SymMakeUserVar(r->ssr);
            return SymMakeEquiv(eq, (r->size & 0xffff) | 0x5000, r->size, r->offset);
        }
    }
    return 0;
}

// 10b9d040  MscFindFloatValue: the stored value of the float constant SSR (esi) with this offset and size
struct s_realt* __fastcall MscFindFloatValue(SSR* s, long size, int offset)
{
    FLOATREC* r;
    for (r = Floathead; r != 0; r = r->next) {
        if (s == (SSR*)r->ssr && r->offset == offset && r->size == size)
            return (struct s_realt*)&r->value;
    }
    return 0;
}

// 10b9d070  MscAddFloatConstSsr: remember (value in esi) -> SSR for later lookups
void __fastcall MscAddFloatConstSsr(struct s_realt* value, SSR* s, int size, long offset)
{
    FLOATREC* r = (FLOATREC*)getmem(4, sizeof(FLOATREC));
    r->next = Floathead;
    r->value[0] = ((u32*)value)[0];
    r->value[1] = ((u32*)value)[1];
    r->value[2] = ((u32*)value)[2];
    r->size = size;
    Floathead = r;
    r->ssr = s;
    r->offset = offset;
}

// 10b9d0c0  MscFloatConst: the SYM of a read-only data constant holding an OPFCONST value (leaf in edi)
SYM* __fastcall MscFloatConst(TUPLE* c)
{
    SYM* sym;
    SSR* s;
    SYM* eq;
    int size;
    char* nm;
    unsigned nameLen;
    double dv;
    float fv;
    FLOATREC* r;
    INITIL* ii;
    INITIL* d;

    MscRoundFloatToSize(c);
    sym = MscFindFloatConst((struct s_realt*)c->u.fcon.value, TY_SIZE(T_TY(c)));
    if (sym == 0) {
        s = newnametab(&Symtab0, 5, TY_SIZE(T_TY(c)), 4, 4, 1, 0x80, 0);
        r = (FLOATREC*)getmem(4, sizeof(FLOATREC));
        r->next = Floathead;
        r->value[0] = c->u.fcon.value[0];
        r->value[1] = c->u.fcon.value[1];
        r->value[2] = c->u.fcon.value[2];
        r->size = TY_SIZE(T_TY(c));
        r->ssr = s;
        r->offset = 0;
        Floathead = r;
        nameLen = TY_SIZE(T_TY(c)) * 2 + 9;
        nm = (char*)getmem(4, nameLen);
        size = TY_SIZE(T_TY(c));
        if (size == 8) {
            if (_FMrt_r8((REALT*)c->u.fcon.value, &dv) != 0)
                warning(2, 0x2f4);
            sprintf_s(nm, nameLen, "__real@%.8x%.8x", ((unsigned*)&dv)[1], ((unsigned*)&dv)[0]);
        } else {
            if (size != 4)
                ICE(0x173f);
            if (_FMrt_r4((REALT*)c->u.fcon.value, &fv) != 0)
                warning(2, 0x2f4);
            sprintf_s(nm, nameLen, "__real@%.8x", *(unsigned*)&fv);
        }
        AT32(s, 0xc) = 0;
        s->name = nm;
        s->flags = 0x1a0;
        AT16(s, 0x58) = 1;
        SsrSegmap(s);
        d = InitFreeList;                     // new_init, inlined twice
        if (d == 0) {
            d = (INITIL*)getmem(4, INITIL_SIZE);
            ii = InitFreeList;
        } else {
            ii = d->next;
            memset(d, 0, INITIL_SIZE);
            InitFreeList = ii;
        }
        d->kind = 0;
        d->f10 = s->key;
        d->f0c = 0;
        if (ii == 0) {
            ii = (INITIL*)getmem(4, INITIL_SIZE);
        } else {
            InitFreeList = ii->next;
            memset(ii, 0, INITIL_SIZE);
        }
        ii->kind = 1;
        d->sub = ii;
        INIT_CNT(ii) = 1;
        d->sub->type = 5;
        d->sub->size16 = (u16)TY_SIZE(T_TY(c));
        memcpy(INIT_DATA(d->sub), size == 4 ? (void*)&fv : (void*)&dv, TY_SIZE(T_TY(c)));
        put_init(d);
        sym = SymMakeUserVar(s);
    } else {
        AT16(AT32(sym->base->ssr, 0), 0x58)++;
    }
    return SymMakeEquiv(sym, T_TY(c), TY_SIZE(T_TY(c)), 0);
}

// 10b9d370  MscRoundFloatToSize: round an FCONST to its float/double precision
void __fastcall MscRoundFloatToSize(TUPLE* c)
{
    double v;
    unsigned short size = TY_SIZE(T_TY(c));
    if (size == 4) {
        _FMget(&v, c->u.fcon.value);
        _FMputrt((REALT*)c->u.fcon.value, 4, (double)(float)v);
    } else if (size == 8) {
        _FMget(&v, c->u.fcon.value);
        _FMputrt((REALT*)c->u.fcon.value, 8, v);
    }
}

// 10b9d3f0  MscGetDstPasIndex: the PAS index of the SYMSET leaf among the destinations
unsigned int __fastcall MscGetDstPasIndex(TUPLE* t)
{
    TUPLE* l = T_DST(t);
    for (;; l = T_NEXT(l)) {
        if (l == 0)
            ICE(0x17b0);
        if (T_KIND(l) == TK_SYMSET)
            break;
    }
    return l->u.set.value;
}

// 10b9d430  MscGetSrcPasIndex: the PAS index of the first SYMSET leaf among the sources
unsigned int __fastcall MscGetSrcPasIndex(TUPLE* t)
{
    TUPLE* l = T_SRC(t);
    for (;; l = T_NEXT(l)) {
        if (l == 0)
            ICE(0x17bf);
        if (T_KIND(l) == TK_SYMSET)
            break;
    }
    return l->u.set.value;
}

// 10b9d470  MscGetSrc2PasIndex: the PAS index of the second SYMSET leaf among the sources
unsigned int __fastcall MscGetSrc2PasIndex(TUPLE* t)
{
    TUPLE* l = T_SRC(t);
    int seen = 0;
    for (;; l = T_NEXT(l)) {
        if (l == 0)
            ICE(0x17d3);
        if (T_KIND(l) == TK_SYMSET) {
            if (seen)
                return l->u.set.value;
            seen = 1;
        }
    }
}

// 10b9d4b0  MscMergeSort: bottom-up merge sort of a singly linked list (next at offset 0)
void* __fastcall MscMergeSort(void* list, int (__fastcall* cmp)(void*, void*))
{
    void** a = (void**)list;
    int width = 1;
    void** runA;
    void** runB;
    void** rest;
    void** p;
    void** q;
    void** prevEnd = 0;
    void** last = 0;
    void* head = list;
    void** tailp;
    int i;

    if (a != 0) {
        do {
            if (prevEnd == a)
                return head;
            tailp = (void**)&head;
            if (a != 0) {
                for (;;) {
                    last = a;
                    runA = a;
                    p = runA;
                    for (i = 1; *p != 0 && i < width; i++)
                        p = (void**)*p;
                    runB = (void**)*p;
                    prevEnd = runB;
                    if (runB == 0)
                        break;
                    *p = 0;
                    q = runB;
                    for (i = 1; *q != 0 && i < width; i++)
                        q = (void**)*q;
                    rest = (void**)*q;
                    *q = 0;
                    *tailp = merge(runA, runB, (int (__fastcall*)(void**, void**))cmp);
                    a = (void**)head;
                    if (rest == 0)
                        goto next_pass;
                    i = width * 2;
                    a = rest;
                    while (i > 0) {
                        i--;
                        tailp = (void**)*tailp;
                    }
                }
                *tailp = last;
                prevEnd = 0;
                a = (void**)head;
            }
        next_pass:
            width *= 2;
        } while (last != a);
    }
    return head;
}

// 10b9d590  merge: merge two sorted lists (cmp(a,b) <= 0 takes from a)
void** __fastcall merge(void** a, void** b, int (__fastcall* cmp)(void**, void**))
{
    void* head;
    void** tail = (void**)&head;
    while (a != 0) {
        if (b == 0)
            break;
        if (cmp(a, b) <= 0) {
            *tail = a;
            tail = a;
            a = (void**)*a;
        } else {
            *tail = b;
            tail = b;
            b = (void**)*b;
        }
    }
    if (a == 0 && b != 0) {
        *tail = b;
        return (void**)head;
    }
    *tail = a;
    return (void**)head;
}

// 10b9d5f0  MscRevList
__declspec(noinline) LIST* MscRevList(LIST* l)
{
    LIST* r = 0;
    while (l) {
        LIST* n = l->next;
        l->next = r;
        r = l;
        l = n;
    }
    return r;
}

// 10b9d610  MscListNew: take a zeroed node from the free list (eax) or allocate one
void* __fastcall MscListNew(int heap, int size, void** freelist)
{
    void** n;
    if (freelist != 0 && (n = (void**)*freelist) != 0) {
        *freelist = *n;
        memset(n, 0, size);
        return n;
    }
    return getmem(heap, size);
}

// 10b9d640  MscListUnlink: unlink node from the list whose first element is *list
__declspec(noinline) void __fastcall MscListUnlink(void* list, void** node)
{
    void** prev = *(void***)list;
    void** cur;
    for (cur = (void**)*prev; cur != node;) {
        prev = cur;
        cur = (void**)*prev;
    }
    *prev = *node;
    *node = 0;
}

// 10b9d660  MscIsAsmOnly: the function body holds nothing but asm lists and branches
int __fastcall MscIsAsmOnly(FUNC* f)
{
    TUPLE* t = FIRSTBLK(f)->first;
    if (t != 0) {
        while ((t->u.h.iflags & 1) == 0 || (T_KIND(t) == TK_TUPLIST && T_OP(t) == OPASM) || T_KIND(t) == TK_BRANCH) {
            t = T_NEXT(t);
            if (t == 0)
                return 1;
        }
        return 0;
    }
    return 1;
}

// helper for MscCheckAsm
static int AsmListHas(TUPLE* head, TUPLE* x)
{
    for (; head != 0; head = T_NEXT(head))
        if (head == x)
            return 1;
    return 0;
}

// 10b9d6a0  MscCheckAsm: does any asm block branch into or out of itself (returns 1 when it does)
int __fastcall MscCheckAsm(FUNC* f)
{
    TUPLE* t;
    TUPLE* head;
    TUPLE* n;
    TUPLE* l;
    TUPLE* r;
    int res = 0;

    for (t = FIRSTBLK(f)->first; t != 0; t = T_NEXT(t)) {
        if (T_KIND(t) != TK_TUPLIST || T_OP(t) != OPASM)
            continue;
        head = t->u.tl.list;
        for (n = head; n != 0; n = T_NEXT(n)) {
            if (T_KIND(n) == TK_BRANCH) {
                l = T_SRC(n);
                if (T_KIND(l) == TK_CODEADDR) {
                    SSR* s = l->u.sym.u.ssr;
                    if (s->cls != 3 || ((SSR_LABEL*)s)->tuple == 0)
                        continue;
                    if (AsmListHas(head, ((SSR_LABEL*)s)->tuple))
                        continue;
                }
                res = 1;
            } else if (T_KIND(n) == TK_LABEL) {
                for (r = n->u.label.refs; r != 0; r = T_NEXT(r)) {
                    if (!AsmListHas(head, r->u.brl.tup)) {
                        res = 1;
                        break;
                    }
                }
                if ((AT8(n->u.ins.x24.label, 0x43) & 1) != 0) {
                    res = 1;
                    break;
                }
            } else if ((n->u.h.iflags & 1) != 0) {
                for (l = T_SRC(n); l != 0; l = T_NEXT(l)) {
                    if (T_KIND(l) == TK_EA) {
                        if (l->u.mem.sym != 0 && l->u.mem.sym->kind == SK_LABEL)
                            res = 1;
                    } else if (T_KIND(l) == TK_CODEADDR && l->u.sym.u.ssr != 0 && l->u.sym.u.ssr->cls == 3) {
                        res = 1;
                    }
                }
            }
        }
    }
    return res;
}

// 10b9d7c0  MscIsCopyConstructorForRVO: t copies/passes the return-value temp sym; *src = the single other object (ebx)
int __fastcall MscIsCopyConstructorForRVO(TUPLE* t, SYM* sym, SYM** src)
{
    TUPLE* l;
    TUPLE* base;
    SYM* cand;
    int found;

    *src = 0;
    if (T_OP(t) == OPMBASSIGN && T_KIND(T_DST(t)) == TK_INDIR) {
        base = T_DST(t)->u.mem.base;
        if (T_KIND(base) == TK_SYM && base->u.sym.u.sym == sym) {
            if (T_KIND(T_SRC(t)) == TK_SYM) {
                SYM* s = T_SRC(t)->u.sym.u.sym;
                if ((s->kind == SK_TMP || s->kind == SK_AUTO) && s->offset == 0 && (unsigned)s->base->size == TY_SIZE(T_TY(t)))
                    *src = s->base;
            }
            return 1;
        }
    } else if (T_KIND(t) == TK_CALL) {
        cand = 0;
        found = 0;
        for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
            if (((1 << T_KIND(l)) & 6) != 0 && L_SYM(l)->def != 0 &&
                (T_OP(L_SYM(l)->def) == OPARG || T_OP(L_SYM(l)->def) == OPMBARG)) {
                TUPLE* a = L_SYM(l)->def->u.instr.src;
                if (T_KIND(a) == TK_SYM && sym == a->u.sym.u.sym) {
                    found = 1;
                } else {
                    if (T_KIND(a) != TK_DATAADDR)
                        return found;
                    if (cand != 0)
                        return found;
                    cand = a->u.sym.u.sym;
                    if (cand->kind != SK_TMP && cand->kind != SK_AUTO)
                        return found;
                    if (cand->offset != 0)
                        return found;
                }
            }
        }
        if (found != 0 && cand != 0)
            *src = cand->base;
        return found;
    }
    return 0;
}

// 10b9d8d0  MscNewLeafForLVO: a leaf that refers to oldSym's object, rewritten to refer to newSym (eax) instead
TUPLE* __fastcall MscNewLeafForLVO(SYM* newSym, SYM* oldSym, int create, TUPLE* inst, TUPLE* leaf)
{
    TUPLE* r = 0;
    if (T_KIND(leaf) == TK_SYM && leaf->u.sym.u.sym->base == oldSym) {
        TY ty;
        int off;
        if (create == 0)
            return leaf;
        ty = newSym->ty;
        r = TupAlloc(TK_SYM);
        T_OP(r) = SymExtractOpcode[newSym->kind];
        T_TY(r) = ty;
        r->u.sym.u.sym = newSym;
        off = leaf->u.sym.u.sym->offset;
        if (off != 0)
            TupMakeTmpBinary(OPADD, ty, r, TupMakeIntConst(ty, off), TupInsertBefore, inst);
        r = TupMakeIndir(OPBASED, T_TY(leaf), 0, 0, r, 0, 0, leaf->u.sym.u.sym->alignCode);
        if ((leaf->u.leaf.lflags & 0x20) != 0) {
            r = TupMakeTmpUnary(OPASSIGN, T_TY(leaf), r, TupInsertBefore, inst);
            return T_DST(r);
        }
    } else if (T_KIND(leaf) == TK_DATAADDR && leaf->u.sym.u.sym->base == oldSym) {
        int off;
        if (create == 0)
            return leaf;
        r = TupMakeSym(SymExtractOpcode[newSym->kind], T_TY(leaf), newSym);
        off = leaf->u.sym.u.sym->offset;
        if (off != 0) {
            r = TupMakeTmpBinary(OPADD, T_TY(leaf), r, TupMakeIntConst(T_TY(leaf), off), TupInsertBefore, inst);
            r = T_DST(r);
        }
    }
    return r;
}

// 10b9da30  MscReplaceLeafsForLVO: replace every leaf of inst that refers to oldSym's object by one for newSym
int __fastcall MscReplaceLeafsForLVO(TUPLE* inst, SYM* oldSym, SYM* newSym)
{
    TUPLE* l;
    TUPLE* nx;
    TUPLE* r;
    int changed = 0;

    for (l = T_SRC(inst); l != 0; l = nx) {
        nx = T_NEXT(l);
        r = MscNewLeafForLVO(newSym, oldSym, 1, inst, l);
        if (r != 0) {
            TupReplaceSrc(inst, l, r);
            changed = 1;
        }
    }
    for (l = T_DST(inst); l != 0; l = nx) {
        nx = T_NEXT(l);
        r = MscNewLeafForLVO(newSym, oldSym, 1, inst, l);
        if (r != 0) {
            TupReplaceDst(inst, l, r);
            changed = 1;
        }
    }
    return changed;
}

// 10b9dac0  MscTupListFindSym: first instruction of the list that has sym among its sources or destinations
TUPLE* __fastcall MscTupListFindSym(TUPLE* t, SYM* sym)
{
    while (t != 0 && ((t->u.h.iflags & 1) == 0 || (TupFindSrcSym(t, sym) == 0 && TupFindDstSym(t, sym) == 0)))
        t = T_NEXT(t);
    return t;
}

// 10b9db00  MscDestructorForSym: the last instruction of the list is a call whose first argument is sym (esi)
int __fastcall MscDestructorForSym(TUPLE* list, SYM* sym)
{
    TUPLE* last = 0;
    TUPLE* a;
    TUPLE* def;
    if (list != 0) {
        for (; list != 0; list = T_NEXT(list))
            if ((list->u.h.iflags & 1) != 0)
                last = list;
        if (last != 0 && T_KIND(last) == TK_CALL && T_SRC(last) != 0 && T_NEXT(T_SRC(last)) == 0 && 0) { }
        if (last != 0 && T_KIND(last) == TK_CALL && (a = *(TUPLE**)T_SRC(last)) != 0 &&
            ((1 << T_KIND(a)) & 6) != 0 && (def = L_SYM(a)->def) != 0 &&
            (T_OP(def) == OPARG || T_OP(def) == OPMBARG)) {
            a = def->u.instr.src;
            if (!((T_KIND(a) == TK_SYM && L_SYM(a)->base == sym) || (T_KIND(a) == TK_DATAADDR && L_SYM(a)->base == sym)))
                a = 0;
            return a != 0;
        }
    }
    return 0;
}

// 10b9db90  MscIsConstructorForRVO: t is a call to a constructor (internal, flagged) taking &sym as its first argument
int __fastcall MscIsConstructorForRVO(TUPLE* t, SYM* sym)
{
    TUPLE* callee;
    TUPLE* arg;
    TUPLE* def;
    if (T_KIND(t) == TK_CALL && (callee = T_SRC(t), T_KIND(callee) == TK_CODEADDR) &&
        (((SSR_LABEL*)callee->u.sym.u.ssr)->refCount & 1) != 0 && (arg = T_NEXT(callee)) != 0 &&
        ((1 << T_KIND(arg)) & 6) != 0 && (def = L_SYM(arg)->def) != 0 &&
        (T_OP(def) == OPARG || T_OP(def) == OPMBARG) && T_KIND(def->u.instr.src) == TK_DATAADDR &&
        L_SYM(def->u.instr.src)->base == sym)
        return 1;
    return 0;
}

// 10b9dc00  MscRVO: return-value optimisation: construct the returned object directly in the hidden return slot
void __fastcall MscRVO(FUNC* f)
{
    SYM* retv;
    SYM* obj = 0;
    SYM* cand;
    TUPLE* t;
    TUPLE* nx;
    TUPLE* entry;
    TUPLE* last = 0;
    TUPLE* lastc;
    TUPLE* nl;
    TUPLE* endt;
    TUPLE* l;
    int n = 0;
    int sawSeh = 0;

    if (Globopt_flag == 0 || FWvmSafe != 0)
        return;
    if (f->retSym == 0) {
        if ((f->entry->flags50 & 0x100000) == 0)
            return;
        for (entry = T_NEXT(FIRSTBLK(f)->first); entry != 0 && T_KIND(entry) != TK_ENTRY; entry = T_NEXT(entry))
            ;
        retv = EntryHasReturnUDT(entry);
        if (retv == 0)
            return;
    } else {
        retv = SymMakeUserVar((SSR*)f->retSym)->base;
    }
    for (t = T_NEXT(FIRSTBLK(f)->first); t != 0; t = T_NEXT(t)) {
        if ((t->u.h.iflags & 1) == 0)
            continue;
        AT8(t, 0x1c) = 0;
        if (MscIsCopyConstructorForRVO(t, retv, &cand) != 0) {
            if (cand == 0)
                return;
            if (obj == 0)
                obj = cand;
            else if (obj != cand)
                return;
            n++;
            AT8(t, 0x1c) = 1;
            if (n > 1 && (f->flags & 0x340000) != 0)
                return;
        }
    }
    if (obj == 0)
        return;
    if ((f->flags & 0x10) != 0) {
        for (t = T_NEXT(FIRSTBLK(f)->first); t != 0; t = T_NEXT(t))
            if ((t->u.h.iflags & 1) != 0 && T_OP(t) == OPASM && MscTupListFindSym((TUPLE*)t->u.eh.aux, obj) != 0)
                return;
    }
    if ((f->flags & 0x340000) != 0) {
        lastc = 0;
        for (t = T_NEXT(FIRSTBLK(f)->first); t != 0; t = T_NEXT(t)) {
            nl = lastc;
            if ((t->u.h.iflags & 1) != 0) {
                if (MscIsConstructorForRVO(t, obj) == 0) {
                    if (T_OP(t) == OPPUSHSTATE) {
                        if ((AT8(t->u.eh.aux, 8) & 7) == 4)
                            sawSeh = 1;
                        if (MscDestructorForSym((TUPLE*)t->u.eh.aux, obj) != 0) {
                            nl = t;
                            last = t;
                            if (lastc != 0)
                                return;
                        }
                    }
                } else {
                    if (T_OP(T_NEXT(t)) == OPPUSHSTATE && MscDestructorForSym((TUPLE*)T_NEXT(t)->u.eh.aux, obj) != 0) {
                        /* the destructor call follows: this constructor is not a candidate */
                    } else {
                        nl = t;
                        last = t;
                        if (lastc != 0 && T_OP(lastc) == OPPUSHSTATE)
                            return;
                    }
                }
            }
            lastc = nl;
        }
        if (sawSeh && (lastc == 0 || T_OP(lastc) != OPPUSHSTATE))
            return;
    }
    f->flags2 |= 0x100000;
    endt = LASTBLK(f)->end;
    t = T_NEXT(FIRSTBLK(f)->first);
    LineOffset = 0;
    for (nx = T_NEXT(FIRSTBLK(f)->first); (t = nx) != endt;) {
        nx = T_NEXT(t);
        if ((t->u.h.iflags & 1) == 0)
            continue;
        if (T_OP(t) == OPPUSHSTATE) {
            if (MscDestructorForSym((TUPLE*)t->u.eh.aux, obj) == 0) {
                for (l = (TUPLE*)t->u.eh.aux; l != 0; l = T_NEXT(l))
                    if ((l->u.h.iflags & 1) != 0)
                        MscReplaceLeafsForLVO(l, obj, retv);
            } else {
                AT32(t->u.eh.aux, 8) |= 0x10;
                if (*(TUPLE**)t->u.eh.aux != 0) {
                    TupFreeList(*(TUPLE**)t->u.eh.aux);
                    l = TupAlloc(TK_EHINSTR);
                    l->u.h.iflags |= 1;
                    T_OP(l) = OPSIDEEFFECT;
                    T_TY(l) = 0x8000;
                    l->u.ins.line = LineOffset;
                    *(TUPLE**)t->u.eh.aux = l;
                }
            }
        } else if (AT8(t, 0x1c) == 0) {
            MscReplaceLeafsForLVO(t, obj, retv);
        } else {
            if (T_OP(nx) == OPPUSHSTATE) {
                TUPLE* pd = T_SRC(nx);
                nl = nx;
                nx = T_NEXT(nx);
                if (pd != 0 && ((1 << T_KIND(pd)) & 6) != 0 && L_SYM(pd)->def != 0)
                    TupChangeSDSUtoSDMU(L_SYM(pd)->def);
                if (T_PREV(nl) != 0)
                    T_NEXT(T_PREV(nl)) = T_NEXT(nl);
                if (T_NEXT(nl) != 0)
                    T_PREV(T_NEXT(nl)) = T_PREV(nl);
                T_PREV(nl) = 0;
                T_NEXT(nl) = 0;
                T_PREV(nl) = T_PREV(last);
                T_PREV(last) = nl;
                T_NEXT(nl) = last;
                T_NEXT(T_PREV(nl)) = nl;
            }
            for (l = T_SRC(t); l != 0; l = T_NEXT(l))
                if (((1 << T_KIND(l)) & 6) != 0 && L_SYM(l)->def != 0)
                    SduRemoveNoEffect(L_SYM(l)->def, 0);
            T_NEXT(T_PREV(t)) = T_NEXT(t);
            T_PREV(T_NEXT(t)) = T_PREV(t);
            TupFree(t);
        }
    }
}

// 10b9dfe0  MscBuildQuestion: turn eligible conditional branches into OPQUESTION tuples
void __fastcall MscBuildQuestion(FUNC* f)
{
    TUPLE* t;
    int probe = 1;
    if (DoFastCapProbes != 0) {
        t = FIRSTBLK(f)->first;
        while (t != 0 && ((t->u.h.iflags & 1) == 0 || T_KIND(t) != TK_CALL || T_DST(t) == 0 || T_KIND(T_DST(t)) == TK_SYMSET))
            t = T_NEXT(t);
        if (t != 0)
            probe = 0;
    }
    for (t = FIRSTBLK(f)->first; t != 0; t = T_NEXT(t)) {
        if (T_KIND(t) == TK_BRANCH &&
            ((t->u.br.ccsetters != 0 || T_OP(t) == 0x2c6) ||
             (T_OP(t) > 0x315 && T_OP(t) < 0x477 && T_OP(t) != 0x381 && T_OP(t) != 0x399 && T_OP(t) != 0x408 && T_OP(t) != 0x409)) &&
            (t->u.h.iflags & 8) == 0)
            t = BuildQuestion(f, t, probe);
    }
}

// 10b9e090  FindTreeRoot: follow single uses of a value up to the root instruction of its expression tree
TUPLE* __fastcall FindTreeRoot(TUPLE* t)
{
    TUPLE* d;
    TUPLE* u;
    SYM* use;
    while (t != 0) {
        d = T_DST(t);
        if (d == 0 || T_NEXT(d) != 0 || ((1 << T_KIND(d)) & 6) == 0)
            break;
        if (L_SYM(d)->def == 0)
            break;
        u = TupFindUseSym(t, L_SYM(d), &use);
        if (u == 0)
            break;
        t = u;
    }
    return t;
}

// 10b9e0e0  MscIsQuestionable: would "cond ? a : b" built from this compare need no jumps (flag in eax)
int __fastcall MscIsQuestionable(TUPLE* a, int flag, unsigned short ty, TUPLE* cmp, TUPLE* b, unsigned char cc)
{
    unsigned cls = ty >> 12;
    TUPLE* p;
    TUPLE* q;
    TUPLE* q1;
    TUPLE* q2;
    TUPLE* q3;
    TUPLE* qt;
    int r;

    if (cls != 6 && cls != 7 && cls != 5) {
        if (flag != 0 && TupCmpLeafs(b, a) == 0)
            return 1;
        if (T_OP(cmp) == OPCMP) {
            p = T_SRC(cmp);
            if (((1 << (T_KIND(p) & 0x1f)) & 0x380) == 0 || ((1 << (T_KIND(T_NEXT(p)) & 0x1f)) & 0x380) == 0) {
                if (flag != 0 && (cc == 1 || cc == 2)) {
                    q = p;
                    if (T_KIND(p) == TK_ICONST && p->u.icon.value == 0) {
                        p = T_NEXT(p);
                    } else {
                        q = T_NEXT(p);
                        if (T_KIND(q) != TK_ICONST || q->u.icon.value != 0)
                            goto build;
                    }
                    if (p != 0) {
                        if (T_KIND(a) == TK_ICONST && a->u.icon.value == 0 && TupCmpLeafs(p, b) == 0)
                            return 1;
                        if (T_KIND(b) == TK_ICONST && b->u.icon.value == 0 && TupCmpLeafs(p, a) == 0)
                            return 1;
                    }
                }
            build:
                q1 = TupCopy(a);
                q2 = TupCopy(b);
                q3 = TupCopy(T_DST(cmp));
                qt = TupMakeTmpQuestion(OPQUESTION, ty, q1, q2, q3, cc, 0, 0);
                r = QuesNoJumpsNeeded(qt);
                SymFree(L_SYM(T_DST(qt)));
                TupFree(qt);
                return r;
            }
        }
    }
    return 0;
}

// 10b9e250  MscCmpToSubLegalSrc: the compare's operands are narrow values that may be compared at the narrower size
// first draft: the constant range checks of the original are approximated
int __fastcall MscCmpToSubLegalSrc(TUPLE* cmp, unsigned char cc, TUPLE* before)
{
    TUPLE* l;
    TUPLE* def;
    TUPLE* d;
    TUPLE* w;
    SYM* sym;
    (void)cc;

    for (l = T_SRC(cmp); l != 0; l = T_NEXT(l)) {
        if (((1 << T_KIND(l)) & 6) != 0 && L_SYM(l)->def != 0) {
            def = L_SYM(l)->def;
            if (T_OP(def) != OPCONVERT)
                return 0;
            if (((T_TY(def->u.instr.src) ^ T_TY(def)) & 0xf000) != 0)
                return 0;
            if (TY_SIZE(T_TY(def)) <= TY_SIZE(T_TY(def->u.instr.src)))
                return 0;
        } else if (T_KIND(l) == TK_ICONST) {
            unsigned cls = TY_CLASS(T_TY(l));
            __int64 v = l->u.icon.value;
            __int64 lim = (__int64)1 << (TY_SIZE(T_TY(l)) * 8 - 2);
            if (cls == 1) {
                if (v >= lim || v < -lim)
                    return 0;
            } else if (v >= lim * 2 || v < 0) {
                return 0;
            }
        } else {
            if (T_KIND(l) != TK_SYM)
                return 0;
            sym = l->u.sym.u.sym;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) != 0)
                return 0;
            if (sym->size != sym->base->size)
                return 0;
            w = before;
            if (w == 0)
                return 0;
            for (;;) {
                if (T_KIND(w) == TK_PRAGMA && T_OP(w) == 0x2fa)
                    return 0;
                if (T_KIND(w) == TK_BLOCK)
                    return 0;
                if (T_KIND(w) != TK_INSTR)
                    return 0;
                d = T_DST(w);
                if (d != 0 && ((1 << T_KIND(d)) & 6) != 0 && d->u.sym.u.sym == sym)
                    break;
                w = T_PREV(w);
                if (w == 0)
                    return 0;
            }
            if (((1 << TY_CLASS(T_TY(d))) & 0x1e) == 0)
                return 0;
            if (TY_SIZE(T_TY(d)) > 4)
                return 0;
            if (T_OP(w) == OPASSIGN && ((1 << T_KIND(T_SRC(w))) & 6) != 0 && L_SYM(T_SRC(w))->def != 0) {
                TUPLE* cv = L_SYM(T_SRC(w))->def;
                if (T_OP(cv) != OPCONVERT)
                    return 0;
                if (((T_TY(cv->u.instr.src) ^ T_TY(cv)) & 0xf000) != 0)
                    return 0;
                if (TY_SIZE(T_TY(cv)) <= TY_SIZE(T_TY(cv->u.instr.src)))
                    return 0;
            } else {
                if (T_OP(w) != OPCONVERT)
                    return 0;
                if (((T_TY(T_SRC(w)) ^ T_TY(w)) & 0xf000) != 0)
                    return 0;
                if (TY_SIZE(T_TY(w)) <= TY_SIZE(T_TY(T_SRC(w))))
                    return 0;
            }
        }
    }
    return 1;
}

// 10b9e540  MscCmpToSubIsLegal: a 4-byte int compare (esi) that can become a subtract; cc in bl, before in edi
int __fastcall MscCmpToSubIsLegal(TUPLE* cmp, unsigned char cc, TUPLE* before)
{
    TUPLE* a;
    TUPLE* b;
    if (before != 0 && T_OP(cmp) == OPCMP) {
        if (((1 << TY_CLASS(T_TY(cmp))) & 0x1e) != 0 && TY_SIZE(T_TY(cmp)) == 4) {
            a = T_SRC(cmp);
            b = T_NEXT(a);
            if ((T_KIND(a) != TK_ICONST || (T_KIND(b) != TK_ICONST && a->u.icon.value != 0)) &&
                (T_KIND(b) != TK_ICONST || b->u.icon.value != 0)) {
                if (cc != 1 && cc != 2)
                    return MscCmpToSubLegalSrc(cmp, cc, before) != 0;
                return 1;
            }
        }
    }
    return 0;
}

// 10b9e5c0  BuildQuestion: rewrite  if (c) goto L1; x = a; goto L2; L1: x = b; L2:  as  x = c ? b : a
TUPLE* __fastcall BuildQuestion(FUNC* f, TUPLE* br, int flag)
{
    TUPLE* target;
    TUPLE* lab;
    TUPLE* t1;
    TUPLE* t2;
    TUPLE* arm1;
    TUPLE* arm2;
    TUPLE* ltup;
    TUPLE* join;
    TUPLE* nx;
    TUPLE* q;
    TUPLE* last;
    TUPLE* cur;
    TUPLE* stop;
    TUPLE* dst1 = 0;
    TUPLE* skip = 0;
    unsigned char inv;
    unsigned op;
    TUPLE* l;

    target = T_SRC(br);
    if (T_KIND(target) == TK_CODEADDR && target->u.sym.u.ssr->cls == 3 &&
        (lab = ((SSR_LABEL*)target->u.sym.u.ssr)->tuple) != 0 && (inv = TupCCInverse[T_TY(br) & 0xf], 1) &&
        L_SYM(T_NEXT(target))->def == br->u.ins.prev &&
        (PogoFlag != 2 || Speed == 0 || PogoBiasedBranch(br, 0x5a) == 0)) {
        for (t1 = T_PREV(lab); T_KIND(t1) == TK_BLOCK || T_KIND(t1) == TK_PRAGMA; t1 = T_PREV(t1))
            ;
        if (T_KIND(t1) == TK_BRANCH && t1->u.br.ccsetters == 0 && (op = T_OP(t1)) != 0x2c6 &&
            (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409)) {
            for (l = lab->u.label.refs; l != 0; l = T_NEXT(l))
                if (l->u.brl.tup != br)
                    return br;
            ltup = (TUPLE*)((SSR_LABEL*)T_SRC(t1)->u.sym.u.ssr)->tuple;
            for (t2 = T_PREV(t1); T_KIND(t2) == TK_BLOCK || T_KIND(t2) == TK_PRAGMA; t2 = T_PREV(t2))
                ;
            if (T_OP(t2) == OPASSIGN)
                dst1 = T_DST(t2);
            else if (T_OP(t2) != OPRET)
                return br;
            arm1 = T_SRC(t2);
            do {
                do {
                    t2 = T_PREV(t2);
                } while (T_KIND(t2) == TK_BLOCK);
            } while (T_KIND(t2) == TK_PRAGMA);
            if (t2 == br) {
                nx = lab;
                do {
                    do {
                        nx = T_NEXT(nx);
                    } while (T_KIND(nx) == TK_BLOCK);
                } while (T_KIND(nx) == TK_PRAGMA);
                if (T_OP(nx) == OPASSIGN) {
                    if (dst1 == 0 || TupCmpLeafs(dst1, T_DST(nx)) != 0)
                        return br;
                } else {
                    if (T_OP(nx) != OPRET || dst1 != 0)
                        return br;
                }
                arm2 = T_SRC(nx);
                for (join = T_NEXT(nx); T_KIND(join) == TK_BLOCK || T_KIND(join) == TK_PRAGMA; join = T_NEXT(join))
                    ;
                stop = ltup;
                if (join == ltup ||
                    (T_KIND(join) == TK_BRANCH && join->u.br.ccsetters == 0 && (op = T_OP(join)) != 0x2c6 &&
                     (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409) &&
                     (stop = join, skip = join, ((SSR_LABEL*)T_SRC(join)->u.sym.u.ssr)->tuple == ltup))) {
                    if (MscUnsafeQuestionArmLeaf(arm1) == 0 && MscUnsafeQuestionArmLeaf(arm2) == 0) {
                        if (T_TY(arm1) != T_TY(arm2))
                            TupChangeLeafType(arm2, T_TY(arm1));
                        if (br->u.ins.line != 0) {
                            LineOffset = br->u.ins.line;
                            LineNumber = f->baseLine + LineOffset;
                        }
                        if (MscIsQuestionable(arm2, (int)dst1, T_TY(arm1), L_SYM(T_NEXT(T_SRC(br)))->def, arm1, inv) != 0) {
                            TUPLE* cond = T_SRC(br);
                            TUPLE* res;
                            q = TupMakeTmpQuestion(OPQUESTION, T_TY(cond), cond, arm1, arm2, inv, TupInsertBefore, br);
                            if (dst1 == 0) {
                                TupMakeReturn(OPRET, T_TY(arm1), 0, T_DST(q), TupInsertAfter, q);
                            } else {
                                res = TupMakeUnary(OPASSIGN, T_TY(arm1), dst1, T_DST(q), TupInsertAfter, q);
                                if (TupReadsVolatile(res) != 0)
                                    TupVolatilize(res, 0);
                            }
                            TupTransferAnnotationsInRange(T_NEXT(br), T_PREV(stop), br, 0);
                            cur = T_NEXT(br);
                            stop = T_NEXT(stop);
                            TupFreeList(T_SRC(br));
                            br->u.br.ccsetters = 0;
                            TupRemove(br);
                            TupFreeList(T_SRC(t1));
                            t1->u.br.ccsetters = 0;
                            TupRemove(t1);
                            while (cur != stop) {
                                last = cur;
                                cur = T_NEXT(cur);
                                if (T_KIND(last) != TK_BLOCK && T_KIND(last) != TK_LABEL && last != skip)
                                    TupRemove(last);
                            }
                            if (flag != 0) {
                                TUPLE* nq = T_NEXT(q);
                                if (T_PREV(q) == L_SYM(T_SRC(q))->def)
                                    OptExpr(FindTreeRoot(q));
                                return T_PREV(nq);
                            }
                            return q;
                        }
                    }
                }
            }
        }
    }
    return br;
}

// 10b9e970  MscUnsafeQuestionArmLeaf: the leaf cannot be evaluated unconditionally as an OPQUESTION arm
unsigned char __fastcall MscUnsafeQuestionArmLeaf(TUPLE* l)
{
    if (Wvm_flag != 0) {
        if ((l->u.h.iflags & 0x80) != 0)
            return 1;
        if (TY_CLASS(T_TY(l)) == 6 || TY_CLASS(T_TY(l)) == 7)
            return 1;
    }
    {
        unsigned char k = T_KIND(l);
        switch (k) {
        case TK_REG: case TK_SYM: case TK_DATAADDR: case TK_CODEADDR:
            if (RTC_Uninit == 0 || (k != 2 && k != 1) || L_SYM(l)->base->ssr == 0 || L_SYM(l)->kind != 4)
                return (unsigned char)((l->u.leaf.lflags >> 6) & 1);
            break;
        case TK_EA: case TK_INDIR:
            break;
        case TK_ICONST: case TK_8: case TK_FCONST: case TK_REGSET: case TK_SYMSET:
            return 0;
        default: __assume(0);
        }
    }
    return 1;
}

// 10b9ea00  MscMakeStoreInstOpr: the memory/leaf operand a store of type ty writes through
TUPLE* __fastcall MscMakeStoreInstOpr(TUPLE* leaf, TY ty, int offset, unsigned pas, unsigned char align)
{
    SYM* eq;
    TUPLE* n;
    unsigned op;
    if (((1 << T_KIND(leaf)) & 6) != 0)
        return TupMakeIndir(OPBASED, ty, 0, offset, leaf, 0, pas, align);
    eq = SymMakeEquiv(L_SYM(leaf), ty, 0, offset);
    op = T_OP(leaf);
    n = TupAlloc(TK_SYM);
    T_OP(n) = op;
    n->u.sym.u.sym = eq;
    T_TY(n) = ty;
    return n;
}

// 10b9ea60  MscHandleBlockIntrinsic: normalise a memcpy/memset-style block intrinsic (0x96/0x97) to a legal element size
// first draft: structure follows the original, constructor arguments approximated
void __fastcall MscHandleBlockIntrinsic(TUPLE* t, unsigned short ty)
{
    unsigned short in = t->u.intrin.intrin;
    TUPLE* a1 = T_SRC(t);
    TUPLE* a2 = T_NEXT(a1);
    TUPLE* a3 = T_NEXT(a2);
    int align = (int)L_SYM(a3)->def->u.instr.src->u.icon.value;
    int size = ty & 0xfff;
    unsigned cls = ty >> 12;
    unsigned char alog = (unsigned char)(log2(align) + 1);
    TUPLE* d1 = L_SYM(a1)->def;
    TUPLE* d2 = L_SYM(a2)->def;
    TUPLE* d3 = L_SYM(a3)->def;
    int chunk;
    unsigned __int64 fbits = 0;
    TUPLE* c;
    TUPLE* tmp;

    if (cls == 5 && in == 0x97 && T_KIND(d2->u.instr.src) == TK_FCONST) {
        if (size == 4) {
            _FMrt_r4((REALT*)d2->u.instr.src->u.fcon.value, (float*)&fbits);
            c = TupMakeIntConst(0x1004, (unsigned)fbits);
            TupReplaceSrc(d2, d2->u.instr.src, c);
            T_TY(d2) = 0x1004;
            TupChangeLeafType(T_DST(d2), 0x1004);
        } else if (size == 8 && _FMcompare(d2->u.instr.src->u.fcon.value, 1, &Flzero) != 0) {
            size = 4;
            c = TupMakeIntConst(0x1004, 0);
            TupReplaceSrc(d2, d2->u.instr.src, c);
            TupChangeLeafType(d2->u.instr.src, 0x1004);
            T_TY(d2) = 0x1004;
            TupChangeLeafType(T_DST(d2), 0x1004);
        } else {
            goto no_fconst;
        }
        T_DST(d2)->u.reg.reg = T_DST(d2)->u.reg.sym;
        L_SYM(a1)->def = L_SYM(a1)->def;
        a1->u.reg.reg = a1->u.reg.sym;
    }
no_fconst:
    if (Wvm_flag == 0 && (size == 0 || (size & (size - 1)) != 0 || size > 4)) {
        if (in == 0x97) {
            if (size < 4)
                AT16(t, 0x36) = 1;
            if (T_KIND(d1->u.instr.src) == TK_REG && L_SYM(d1->u.instr.src)->kind == SK_TMP && L_SYM(d1->u.instr.src)->def != 0)
                TupChangeSDSUtoSDMU(L_SYM(d1->u.instr.src)->def);
            c = MscMakeStoreInstOpr(d1->u.instr.src, ty, 0, (unsigned)L_SYM(T_DST(t)), alog);
            if (cls == 6 || cls == 7)
                TupMakeMbUnary(OPMBASSIGN, ty, c, d2->u.instr.src, TupMakeIntConst(ty, size), TupInsertBefore, t);
            else
                TupMakeUnary(OPASSIGN, ty, c, d2->u.instr.src, TupInsertBefore, t);
            tmp = TupMakeTmpBinary(OPADD, TyPtrType, d1->u.instr.src, TupMakeIntConst(0x1004, size), TupInsertBefore, t);
            TupReplaceSrc(d2, d2->u.instr.src, d1->u.instr.src);
            T_TY(d2) = TyPtrType;
            TupChangeLeafType(T_DST(d2), TyPtrType);
            TupChangeLeafType(a2, TyPtrType);
            T_DST(d2)->u.reg.reg = T_DST(d2)->u.reg.sym;
            T_SRC(t)->u.reg.reg = T_SRC(t)->u.reg.sym;
            TupReplaceSrc(d1, d1->u.instr.src, T_DST(tmp));
            if (T_OP(d2) == OPMBARG) {
                TUPLE* cp = TupMakeUnary(OPARG, T_TY(d2), d2->u.instr.src, d2->u.instr.src, TupInsertAfter, d2);
                if (T_KIND(T_DST(cp)) == TK_REG && L_SYM(T_DST(cp))->def != 0)
                    L_SYM(T_DST(cp))->def = cp;
                T_NEXT(T_PREV(T_PREV(cp))) = T_NEXT(T_PREV(cp));
                TupFree(T_PREV(cp));
            }
            TupAppendSrc(t, 0);
            t->u.intrin.intrin = 0x96;
            in = 0x96;
            tmp = TupMakeTmpBinary(OPADD, T_TY(d3), d3->u.instr.src, TupMakeIntConst(0x1004, size), TupInsertBefore, t);
            TupReplaceSrc(d3, d3->u.instr.src, T_DST(tmp));
        }
        chunk = 4;
        do {
            if (size % chunk == 0)
                break;
            chunk = (int)chunk >> 1;
        } while (chunk != 0);
        if (chunk == 0)
            chunk = size;
        size = chunk;
    }
    if (in == 0x97) {
        unsigned short ety = T_TY(d2);
        unsigned ecls = ety >> 12;
        if (ecls == 5 || (ecls == 1 && size != (ety & 0xfff)) || (ecls == 2 && size != (ety & 0xfff))) {
            if (T_KIND(d2->u.instr.src) == TK_REG && L_SYM(d2->u.instr.src)->kind == SK_TMP && L_SYM(d2->u.instr.src)->def != 0)
                TupChangeSDSUtoSDMU(L_SYM(d2->u.instr.src)->def);
            TupChangeLeafType(d2->u.instr.src, (TY)(size | 0x1000));
            T_TY(d2) = (TY)(size | 0x1000);
            TupChangeLeafType(T_DST(d2), (TY)(size | 0x1000));
            TupChangeLeafType(a2, (TY)(size | 0x1000));
            T_DST(d2)->u.reg.reg = T_DST(d2)->u.reg.sym;
            T_SRC(t)->u.reg.reg = T_SRC(t)->u.reg.sym;
        }
    }
    if (Wvm_flag == 0) {
        TUPLE* sd;
        if (size < 2) {
            AT16(t, 0x34) = (u16)size;
            return;
        }
        if (size != 0 && (size & (size - 1)) == 0 && ((1 << T_KIND(d3->u.instr.src)) & 6) != 0 &&
            (sd = L_SYM(d3->u.instr.src)->def) != 0 && T_OP(sd) == OPSHL && T_KIND(sd->u.instr.src) == TK_ICONST &&
            sd->u.instr.src->u.icon.value == log2(size)) {
            c = TupCopy(sd->u.instr.src->u.h.next);
            TupRemove(sd);
        } else {
            TUPLE* r;
            c = TupMakeIntConst(0x1004, size);
            r = TupMakeTmpReg(T_TY(d3));
            sd = TupMakeBinary(OPDIV, T_TY(d3), r, d3->u.instr.src, c, TupInsertBefore, d3);
            r->u.reg.sym->def = sd;
            c = T_DST(sd);
        }
        TupReplaceSrc(d3, d3->u.instr.src, c);
        AT16(t, 0x34) = (u16)size;
    } else {
        AT16(t, 0x34) = 1;
    }
}

// 10b9f010  MscFindGroup: is group g reachable from group list a via the +0x30 chain (a and its +0x34 siblings)
__declspec(noinline) SYM* __fastcall MscFindGroup(SYM* a, SYM* g)
{
    SYM* p;
    while (a != 0) {
        for (p = a; p != 0; p = p->hshIndirNext)
            if (p == g)
                return a;
        a = (SYM*)AT32(a, 0x34);
    }
    return 0;
}

// 10b9f040  MscClean: forward copy/immediate/memory-load cleanup inside each basic block, tracking "groups" of
// registers that hold the same value (SYM +0x30 chain = group, +0x34 next group, +0x38 member leaves via leaf +0x10)
// first draft: outline of the original's control flow (about 3 KB of code); the group bookkeeping is condensed
void __fastcall MscClean(FUNC* f)
{
    TUPLE* t;
    TUPLE* nx;
    TUPLE* l;
    TUPLE* d;
    SYM* groups = 0;            // local_40
    SYM* g;
    int merge = 0;              // local_18
    unsigned op;

    MdmInitClean();
    for (t = T_NEXT(FIRSTBLK(f)->first); t != 0; t = nx) {
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        nx = T_NEXT(t);
        if ((t->u.h.iflags & 1) == 0) {
            if (T_KIND(t) == TK_LABEL)
                groups = 0;                 // a label ends the extended block
            continue;
        }
        op = T_OP(t);
        // a register copy between members of one group is redundant
        if ((op == 1 || op == 0x11f || op == 0x1fd || op == 0x17f || op == 0x181 || op == 0x125 || op == 0x189) &&
            T_KIND(T_DST(t)) == TK_REG && T_KIND(T_SRC(t)) == TK_REG) {
            SYM* sr = (SYM*)T_SRC(t)->u.reg.reg;
            SYM* dr = (SYM*)T_DST(t)->u.reg.reg;
            SYM* gs = MscFindGroup(groups, sr);
            SYM* gd = MscFindGroup(groups, dr);
            if (gs == gd && gs != 0) {
                if (FWvmManagedNative == 0 || Wvm_flag != 0 || ((sr->base->fl6 ^ dr->base->fl6) & 0x40) == 0)
                    TupRemove(t);
                continue;
            }
            merge = 1;
        }
        if (groups != 0) {
            // replace a memory / address / immediate source by a register already holding it
            for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
                SYM* gp;
                switch (T_KIND(l)) {
                case TK_SYM: case TK_INDIR:
                    if ((l->u.leaf.lflags & 0x40) != 0)
                        break;
                    for (gp = groups; gp != 0; gp = (SYM*)AT32(gp, 0x34)) {
                        TUPLE* m;
                        for (m = (TUPLE*)AT32(gp, 0x38); m != 0; m = (TUPLE*)m->u.leaf.pair) {
                            int same = T_KIND(l) == TK_SYM
                                           ? (T_KIND(m) == TK_SYM && m->u.sym.u.sym->base == l->u.sym.u.sym->base &&
                                              m->u.sym.u.sym->offset == l->u.sym.u.sym->offset)
                                           : (T_KIND(m) == TK_INDIR && T_SRC(m) == 0 && l->u.mem.sym != 0 &&
                                              SymCmpSym(l->u.mem.sym, m->u.mem.sym) == 0 &&
                                              TupCmpLeafs(l->u.mem.base, m->u.mem.base) == 0 &&
                                              TupCmpLeafs(l->u.mem.index, m->u.mem.index) == 0);
                            if (same && MdmCanReplaceMemWithReg(t, l, gp) != 0) {
                                TUPLE* r = TupAlloc(TK_REG);
                                T_OP(r) = OPREG;
                                T_TY(r) = T_TY(l);
                                r->u.reg.sym = gp;
                                r->u.reg.reg = gp;
                                TupReplaceSrc(t, l, r);
                                MdmFixOpcodeForMemToReg(t, m);
                                goto next_tuple;
                            }
                        }
                    }
                    break;
                case TK_DATAADDR:
                    for (gp = groups; gp != 0; gp = (SYM*)AT32(gp, 0x34)) {
                        TUPLE* m;
                        for (m = (TUPLE*)AT32(gp, 0x38); m != 0; m = (TUPLE*)m->u.leaf.pair) {
                            if (T_KIND(m) == TK_DATAADDR && m->u.sym.u.sym == l->u.sym.u.sym) {
                                TUPLE* r = TupAlloc(TK_REG);
                                T_OP(r) = OPREG;
                                T_TY(r) = T_TY(l);
                                r->u.reg.sym = gp;
                                r->u.reg.reg = gp;
                                TupReplaceSrc(t, l, r);
                                if (T_OP(t) == OP_JCC)
                                    T_OP(t) = OP_MOV;
                                goto next_tuple;
                            }
                        }
                    }
                    break;
                case TK_ICONST:
                    for (gp = groups; gp != 0; gp = (SYM*)AT32(gp, 0x34)) {
                        TUPLE* m;
                        for (m = (TUPLE*)AT32(gp, 0x38); m != 0; m = (TUPLE*)m->u.leaf.pair) {
                            if (T_KIND(m) == TK_ICONST && m->u.icon.value == l->u.icon.value &&
                                MdmReplaceImmedWithReg(t, gp, l) != 0)
                                goto next_tuple;
                        }
                    }
                    break;
                }
            }
            // kill: drop group members that this instruction's destinations or register sets interfere with
            {
                SYM* gp;
                SYM* gprev = 0;
                for (gp = groups; gp != 0;) {
                    SYM* gnext = (SYM*)AT32(gp, 0x34);
                    TUPLE* m;
                    TUPLE* mprev = 0;
                    for (m = (TUPLE*)AT32(gp, 0x38); m != 0;) {
                        TUPLE* mn = (TUPLE*)m->u.leaf.pair;
                        int kill = 0;
                        for (d = T_DST(t); d != 0 && !kill; d = T_NEXT(d))
                            if (T_KIND(d) != TK_REG ? ItfPartialInterf(d, m) != 0 : 0)
                                kill = 1;
                        if (kill) {
                            if (mprev == 0)
                                AT32(gp, 0x38) = (unsigned)mn;
                            else
                                mprev->u.leaf.pair = mn;
                        } else {
                            mprev = m;
                        }
                        m = mn;
                    }
                    if (AT32(gp, 0x38) == 0 && gp->hshIndirNext == 0) {
                        if (gprev == 0)
                            groups = gnext;
                        else
                            AT32(gprev, 0x34) = (unsigned)gnext;
                    } else {
                        gprev = gp;
                    }
                    gp = gnext;
                }
            }
            if (merge == 0) {
                // a load of memory or an immediate into a register: remember it as a group member
                if ((op == 1 || op == 0x125 || op == 0x1fd || op == 0x189) && T_KIND(T_DST(t)) == TK_REG &&
                    (T_KIND(T_SRC(t)) == TK_SYM || T_KIND(T_SRC(t)) == TK_INDIR) &&
                    (T_SRC(t)->u.leaf.lflags & 0x40) == 0) {
                    SYM* gr = (SYM*)T_DST(t)->u.reg.reg;
                    gr->hshIndirNext = 0;
                    AT32(gr, 0x34) = (unsigned)groups;
                    T_SRC(t)->u.leaf.pair = 0;
                    AT32(gr, 0x38) = (unsigned)T_SRC(t);
                    groups = gr;
                }
                continue;
            }
            merge = 0;
        }
        if (merge != 0) {
            // join the group of the copy's source with the destination register
            SYM* sr = (SYM*)T_SRC(t)->u.reg.reg;
            SYM* dr = (SYM*)T_DST(t)->u.reg.reg;
            groups = AddToGroups(dr, groups, T_SRC(t));
            (void)sr;
            merge = 0;
        }
    next_tuple:;
    }
    for (l = (TUPLE*)ZeroOpnd; l != 0; l = T_NEXT(l))
        TupFree(l);
    for (l = (TUPLE*)OneOpnd; l != 0; l = T_NEXT(l))
        TupFree(l);
}

// 10b9fcf0  AddToGroups: put leaf (esi) into group g's member list; groups = list head (ebx); returns the new head
SYM* __fastcall AddToGroups(SYM* g, SYM* groups, TUPLE* leaf)
{
    SYM* p;
    SYM* q;
    for (p = groups; p != 0; p = (SYM*)AT32(p, 0x34)) {
        for (q = p; q != 0 && q != g; q = q->hshIndirNext)
            ;
        if (q != 0) {
            leaf->u.leaf.pair = (TUPLE*)AT32(p, 0x38);
            for (; p != 0; p = p->hshIndirNext)
                AT32(p, 0x38) = (unsigned)leaf;
            return groups;
        }
    }
    AT32(g, 0x34) = (unsigned)groups;
    g->hshIndirNext = 0;
    leaf->u.leaf.pair = 0;
    AT32(g, 0x38) = (unsigned)leaf;
    return g;
}

// 10b9fd50  MscFixOpexitGoto: route every OPEXITGOTO block to the label that ends the function
void __fastcall MscFixOpexitGoto(FUNC* f)
{
    TUPLE* lab = ((BLOCK*)f->fg->g.last)->end;
    BLOCK* b;
    TUPLE* br;
    BLOCK* exitBlk;

    if (lab != 0) {
        while (T_KIND(lab) != TK_LABEL) {
            lab = T_PREV(lab);
            if (lab == 0)
                return;
        }
        exitBlk = (BLOCK*)lab->u.ins.x20.bb;
        for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
            br = T_PREV(b->end);
            if (T_OP(br) == OPEXITGOTO) {
                TupReplaceBranchTarget(br, lab, 0);
                FgChangeSink((ARC*)b->n.succs, exitBlk, f);
            }
        }
    }
}

// 10b9fdc0  MscShrinkWrap: shrink-wrap callee-saved register saves/restores around the blocks that use them
// first draft: outline of the original (2.7 KB); the flow-graph surgery at the start and the exit-edge fix-up at the
// end follow the original, the per-register save/restore placement is condensed into the MscSW* helpers
TUPLE* __fastcall MscShrinkWrap(FUNC* f, TUPLE* ret)
{
    SWREC saves[9];             // local_6c[1..8]
    SWREC restores[9];          // local_6c[10..17]
    int pinned[9];              // MscExpandRestoreLoc: the restore of this register stays on its edges
    unsigned changed;
    unsigned mask = 0;
    TUPLE* t;
    BLOCK* b;
    int n;
    int reg;
    FBV* exitBv;
    FBV* tmpBv;
    BLOCK* exitRep = 0;
    BLOCK* exitBlk = 0;
    int moved = ((SYM*)AT32(f, 0x64) != &RegSym[5]);       // the frame is not addressed through esp

    MscFixOpexitGoto(f);
    GrInitDFOWalk(&f->fg->g);
    if ((f->fg->g.last->flags & 1) == 0)
        return ret;
    DAT_10d19458 = 0;
    if (EbxModified != 0) mask = 0x10;
    if (CalleeUsedEbp != 0) mask |= 0x40;
    if (CalleeUsedEsi != 0) mask |= 0x80;
    if (CalleeUsedEdi != 0) mask |= 0x100;
    if (FASMEBXMod != 0) mask &= ~0x10u;
    DAT_10d19458 = mask;
    if (mask == 0)
        return ret;
    if ((f->flags & 0x10) != 0) {
        for (t = T_NEXT(FIRSTBLK(f)->first); t != 0; t = T_NEXT(t))
            if (T_KIND(t) == TK_TUPLIST && T_OP(t) == OPASM && TupFindDstRegInterf(t, &RegSym[5]) != 0)
                return ret;
    }
    FgBuildFlowGraphMinimal(f);
    FgThreadDFOAndFreeDeadCode(f);
    FgFlowOpts(f);
    n = 0;
    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next)
        b->number = n++;
    if (n > 0x7ffffffe) {
        MultiByteToWideChar(0xfde9, 0, f->entry->name, -1, Tmp_wbufname, 0x1020);
        fatal(0x35, Tmp_wbufname);
    }
    FgBlockCount = n;
    FgFindDominatorsGraph(f->fg);
    if (PogoFlag == 2) {
        POGOSESEREGION tr;
        tr.next = 0;
        tr.entry = (BLOCK*)FIRSTBLK(f)->n.next;
        tr.exit = (BLOCK*)LASTBLK(f)->n.prev;
        tr.nblocks = 0;
        tr.flags = 2;
        PogoOptSESETrace(f, &tr);
        if ((tr.flags & 0x10) != 0) {
            MscFixOpexitGoto(f);
            FgFreeDomInfoGraph(f->fg);
            FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
            FgFindDominatorsGraph(f->fg);
        }
    }
    LgBuildLoopGraphMinimal(f, 1);
    LineOffset = 0;
    GrInitDFOWalk(&f->fg->g);
    n = 0;
    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next)
        b->number = n++;
    FgBlockCount = n;
    exitBv = FbvCreate(7, n);
    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        if (T_OP(T_PREV(b->end)) == OPEXITGOTO) {
            GREDGE* e = b->n.succs;
            FbvSetBit(b->number, exitBv);
            if (exitRep == 0)
                exitBlk = exitRep = (BLOCK*)e->dst;
            if (moved)
                GrDeleteEdge(&f->fg->g, e);     // detach: re-attached to the shared exit at the end
        }
    }
    if (moved && exitRep != 0) {
        // the shared exit only jumps on: cut that edge too
        t = TupFindNextInstrBB(exitRep->first);
        if (t != 0 && IS_JMP(t)) {
            GREDGE* e = exitRep->n.succs;
            exitBlk = (BLOCK*)e->dst;
            GrDeleteEdge(&f->fg->g, e);
        }
        if ((BLOCK*)f->fg->g.last->preds->src == exitBlk && exitBlk->n.preds == 0)
            goto reattach;
    }
    if (Speed != 0) {
        // /Ot: the only block that falls into the exit, placed after a block that does not fall into it, gets a jump
        // to its own label
        GREDGE* e = f->fg->g.last->preds;
        if (e != 0 && e->next_pred == 0) {
            TUPLE* bt = ((BLOCK*)e->src)->first;
            TUPLE* pt = T_PREV(bt);
            if (((T_IFLAGS(pt) & 1) == 0 || TupHasFallThrough(pt)) && ((1 << T_KIND(pt)) & 0x140000) == 0 &&
                T_KIND(T_NEXT(bt)) == TK_LABEL && T_OP(T_NEXT(T_NEXT(bt))) == 0x2f9)
                TupMakeBranch(Wvm_flag != 0 ? 0x2c0 : 0x10, 0, T_NEXT(bt), 0, 0, TupInsertBefore, bt);
        }
    }
    FgFreeDomInfoGraph(f->fg);
    FgFindDominatorsGraph(f->fg);
    LgFindReachableGraph(f->fg);
    FgFindPostDominators2(f);
    tmpBv = FbvCreate(7, FgBlockCount);
    changed = MscSWGatherLiveness(f, ret, mask);
    if (changed != 0) {
        do {
            for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
                b->n.flags &= ~3u;
                b->spGen = b->spIn;
                b->spOut = b->spIn;
            }
            MscSWReachOut(f);
            MscSWReachIn(f);
            for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
                b->spOut &= b->spGen;
                b->spIn = b->spOut;
            }
            memset(saves, 0, sizeof(saves));
            memset(restores, 0, sizeof(restores));
            memset(pinned, 0, sizeof(pinned));
            MscSWSaveRestoreLoc(f, (SHRINKLOC**)saves, (SHRINKLOC**)restores, moved ? exitBv : 0);
            changed = 0;
            for (reg = 1; reg < 9; reg++) {
                if ((RegAttrib[reg] & 3) == 1) {
                    SHRINKLOC* sv = ((SHRINKLOC**)saves)[reg];
                    SHRINKLOC* rs = ((SHRINKLOC**)restores)[reg];
                    if ((sv == 0 || rs != 0) && MscSaveLocationsDontReachExit(f, (SHRINKLOC**)saves, reg) == 0) {
                        if (sv != 0 && (sv->next != 0 || sv->block == 0))
                            changed |= MscExpandSaveLoc(f, (struct tagBV*)tmpBv, (SHRINKLOC**)saves, (SHRINKLOC**)restores, reg);
                        rs = ((SHRINKLOC**)restores)[reg];
                        if (rs != 0 &&
                            (rs->next != 0 ||
                             (rs->block == 0 && !ENDS_FLOW(TupFindPrevInstr(((BLOCK*)((GREDGE*)rs->edge)->dst)->first)))))
                            changed |= MscExpandRestoreLoc(f, (struct tagBV*)tmpBv, (SHRINKLOC**)saves, (SHRINKLOC**)restores, pinned, reg);
                    } else {
                        unsigned bit = 1u << (reg & 0x1f);
                        if ((AT32(f, 0x80) & bit) == 0) {
                            AT32(f, 0x84)++;
                            AT32(f, 0x80) |= bit;
                        }
                        ((SHRINKLOC**)restores)[reg] = 0;
                        ((SHRINKLOC**)saves)[reg] = 0;
                    }
                }
            }
        } while (changed != 0);
        MscSWPrepRestoreAirlocks(f, pinned, (SHRINKLOC**)saves, (SHRINKLOC**)restores);
        MscSWEqualize(f, (SHRINKLOC**)saves, (SHRINKLOC**)restores);
        for (reg = 8; reg != 0; reg--) {
            if ((RegAttrib[reg] & 3) == 1) {
                SHRINKLOC* p;
                for (p = ((SHRINKLOC**)saves)[reg]; p != 0; p = p->next) {
                    AT32(f, 0x80) |= 1u << (reg & 0x1f);
                    {
                        BLOCK* sb = (BLOCK*)p->block;
                        TUPLE* where;
                        if (p->edge != 0)
                            where = sb->end->u.ins.prev;
                        else if (sb->number == 1)
                            where = ret;
                        else {
                            TUPLE* q;
                            where = sb->first;
                            for (q = T_NEXT(where); q != 0; q = T_NEXT(q)) {
                                if ((T_IFLAGS(q) & 1) != 0 || T_KIND(q) == TK_LABEL) {
                                    if (T_KIND(q) == TK_LABEL)
                                        where = q;
                                    break;
                                }
                                if (T_KIND(q) == TK_BLOCK)
                                    break;
                            }
                        }
                        MdmGenRegSave(f, reg, where);
                    }
                }
                for (p = ((SHRINKLOC**)restores)[reg]; p != 0; p = p->next) {
                    TUPLE* where;
                    if (p->edge == 0)
                        where = MscSWRestoreAtEndOfBlock((BLOCK*)p->block, reg);
                    else {
                        where = T_PREV(((BLOCK*)p->block)->end);
                        if (IS_JMP(where))
                            where = T_PREV(where);
                    }
                    while ((T_IFLAGS(where) & 1) == 0 && T_KIND(where) != TK_LABEL && T_KIND(where) != TK_BLOCK)
                        where = T_PREV(where);
                    MdmGenRegRestore(0, reg, where);
                }
            }
        }
    }
reattach:
    if (exitRep != 0) {
        if (moved) {
            t = TupFindNextInstrBB(exitRep->first);
            if (t != 0 && IS_JMP(t))
                FgAddArc(f, exitRep, T_BLOCK(*(TUPLE**)((char*)L_SYM(T_SRC(t)) + 0x33)));
            for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next)
                if (T_OP(T_PREV(b->end)) == OPEXITGOTO)
                    FgAddArc(f, b, exitRep);
        } else {
            for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next)
                if (T_OP(T_PREV(b->end)) == OPEXITGOTO && ((BLOCK*)b->n.succs->dst) != exitRep) {
                    FgRedirectTransfer(f, b->n.succs, exitRep);
                    FgChangeSink(b->n.succs, exitRep, f);
                }
        }
    }
    return ret;
}

// 10ba0850  MscSWGatherLiveness: per-block set of callee-saved regs used; returns 0 if a frame-pointer copy blocks shrink-wrapping
int __fastcall MscSWGatherLiveness(FUNC* f, TUPLE* ret, unsigned mask)
{
    BLOCK* b;
    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t = ret;
        if (b->number != 1)
            t = T_NEXT(b->first);
        for (; t != b->end; t = T_NEXT(t)) {
            if (T_IFLAGS(t) & 1) {
                unsigned op;
                MdmAddToGenSet(t, (GENSET*)b);
                if (T_KIND(t) == TK_SWITCH) {
                    GREDGE* e;
                    for (e = b->n.succs; e != 0; e = e->next_succ)
                        MdmAddToGenSet(t, (GENSET*)AT32(e, 0xc));
                }
                op = T_OP(t);
                if ((op == 1 || op == 0x11f || op == 0x1fd || op == 0x17f || op == 0x181 || op == 0x125 || op == 0x189) &&
                    T_KIND(T_SRC(t)) == TK_REG && ((SYM*)T_SRC(t)->u.reg.reg)->base == &RegSym[5] &&
                    (T_KIND(T_DST(t)) != TK_REG || ((SYM*)T_DST(t)->u.reg.reg)->base != (SYM*)AT32(f, 0x60)))
                    return 0;
            }
        }
        b->spIn &= DAT_10d19458;
        if (b->loop != 0) {
            GREDGE* e;
            for (e = (GREDGE*)AT32(b->loop, 8); e != 0; e = (GREDGE*)AT32(e, 8))
                AT32(AT32(e, 0x14), 0x24) |= b->spIn;
        }
    }
    return 1;
}

// 10ba0980  MscSWReachOut: propagate "needs save" backward over the flow graph (bit-vector fixpoint per loop nest)
void __fastcall MscSWReachOut(FUNC* f)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    GREDGE* e;
    BLOCK* last;
    BLOCK* p;
    BLOCK* q;
    BLOCK* stop;
    int simple;
    int again;
    while (b != 0) {
        last = b;
        simple = 1;
        for (e = b->n.preds; e != 0; e = e->next_pred) {
            last = (BLOCK*)e->src;
            if ((last->n.flags & 1) == 0 && last != b) {
                simple = 0;
                break;
            }
            b->spGen |= last->spGen;
            last = b;
        }
        if (!simple) {
            p = b;
            for (;;) {
                p->n.flags |= 1;
                for (e = p->n.preds; e != 0; e = e->next_pred) {
                    q = (BLOCK*)e->src;
                    if ((q->n.flags & 1) == 0 && last->number < q->number)
                        last = q;
                }
                if (p == last)
                    break;
                p = (BLOCK*)p->n.next;
            }
            do {
                stop = (BLOCK*)last->n.next;
                q = b;
                again = 0;
                if (q == stop)
                    break;
                do {
                    unsigned old = q->spGen;
                    for (e = q->n.preds; e != 0; e = e->next_pred)
                        q->spGen |= ((BLOCK*)e->src)->spGen;
                    if (old != q->spGen)
                        again = 1;
                    q = (BLOCK*)q->n.next;
                } while (q != stop);
            } while (again);
        }
        last->n.flags |= 1;
        b = (BLOCK*)last->n.next;
    }
}

// 10ba0a60  MscSWReachIn: the forward twin of MscSWReachOut, over predecessors (flag bit 2)
void __fastcall MscSWReachIn(FUNC* f)
{
    BLOCK* b = (BLOCK*)f->fg->g.last;
    while (b != 0) {
        GREDGE* e;
        BLOCK* last = b;
        BLOCK* p;
        BLOCK* q;
        int simple = 1;
        for (e = b->n.succs; e != 0; e = e->next_succ) {
            last = (BLOCK*)e->dst;
            if ((last->n.flags & 2) == 0 && last != b) {
                simple = 0;
                break;
            }
            b->spOut |= last->spOut;
            last = b;
        }
        if (!simple) {
            int again;
            p = b;
            for (;;) {
                p->n.flags |= 2;
                for (e = p->n.succs; e != 0; e = e->next_succ) {
                    q = (BLOCK*)e->dst;
                    if ((q->n.flags & 2) == 0 && q->number < last->number)
                        last = q;
                }
                if (p == last)
                    break;
                p = (BLOCK*)p->n.prev;
            }
            do {
                BLOCK* stop = (BLOCK*)last->n.prev;
                q = b;
                again = 0;
                if (q == stop)
                    break;
                do {
                    unsigned old = q->spOut;
                    for (e = q->n.succs; e != 0; e = e->next_succ)
                        q->spOut |= ((BLOCK*)e->dst)->spOut;
                    if (old != q->spOut)
                        again = 1;
                    q = (BLOCK*)q->n.prev;
                } while (q != stop);
            } while (again);
        }
        last->n.flags |= 2;
        b = (BLOCK*)last->n.prev;
    }
}

// 10ba0b40  MscExpandSaveLoc: move a save location to the common dominator of the current ones
int __fastcall MscExpandSaveLoc(FUNC* f, FBV* tmp, SHRINKLOC** saves, SHRINKLOC** restores, int reg)
{
    SHRINKLOC* s = saves[reg];
    SHRINKLOC* p;
    BLOCK* b;
    FbvSetAll(tmp, 0);
    for (p = s; p != 0; p = p->next) {
        BLOCK* blk = p->block;
        if (blk == 0)
            blk = (BLOCK*)((GREDGE*)p->edge)->src;
        {
            unsigned n = (blk->dom->nbits + 63) >> 6;
            unsigned __int64* d = tmp->bits;
            unsigned __int64* v = blk->dom->bits;
            do {
                *d++ &= *v++;
            } while (--n);
        }
    }
    for (b = (BLOCK*)f->fg->g.post_first; b != 0; b = (BLOCK*)b->n.post_next) {
        if (FbvTestBit(b->number, tmp) && (b->spIn & (1u << reg)) == 0) {
            b->spIn |= 1u << reg;
            s->block = b;
            return 1;
        }
    }
    return 1;
}

// 10ba0c20  MscSaveLocationsDontReachExit
// inlined FbvTestBit (the original LTCG-inlines it here; BIT_masks is bitvect.obj's 0x10cf65e8 table)
#define FBV_TEST2(n, v) (((v)->bits[(unsigned)(n) >> 6] & BIT_masks[(unsigned)(n) & 63]) != 0)
__declspec(noinline) int __fastcall MscSaveLocationsDontReachExit(FUNC* f, SHRINKLOC** saves, int reg)
{
    SHRINKLOC* p = saves[reg];
    FBV* pdom;
    if (p == 0)
        return 0;
    pdom = ((BLOCK*)f->fg->g.last)->reach;
    for (; p != 0; p = p->next) {
        BLOCK* b = p->block;
        if (b == 0)
            b = (BLOCK*)((GREDGE*)p->edge)->dst;
        if (FBV_TEST2(b->number, pdom))
            return 0;
    }
    return 1;
}

// 10ba0c90  MscExpandRestoreLoc: move a restore location to the common post-dominator of the current ones
int __fastcall MscExpandRestoreLoc(FUNC* f, FBV* tmp, SHRINKLOC** saves, SHRINKLOC** restores, int* pinned, int reg)
{
    SHRINKLOC* r = restores[reg];
    SHRINKLOC* p;
    BLOCK* b;
    int grew = 0;
    unsigned bit = 1u << (reg & 0x1f);
    FbvSetAll(tmp, 0);
    for (p = r; p != 0; p = p->next) {
        BLOCK* blk = p->block;
        if (blk == 0)
            blk = (BLOCK*)((GREDGE*)p->edge)->dst;
        FbvAnd3(tmp, tmp, blk->pdom);
    }
    for (b = (BLOCK*)f->fg->g.first->next; b != 0; b = (BLOCK*)b->n.u14.dfo_next)
        if (FbvTestBit(b->number, tmp))
            break;
    if (pinned[reg] == 0) {
        int cnt = 0;
        GREDGE* e;
        for (p = r; p != 0; p = p->next) {
            GREDGE* pe = (GREDGE*)p->edge;
            if (pe == 0) {
                pe = ((BLOCK*)p->block)->n.succs;
                if (pe == 0 || pe->next_succ != 0)
                    goto done_count;
            }
            if (pe->dst != (void*)b)
                goto done_count;
            cnt++;
        }
        for (e = b->n.preds; e != 0; e = e->next_pred)
            cnt--;
        if (cnt < 0) {
            TUPLE* t = TupFindPrevLabelOrInstr(b->first);
            if (ENDS_FLOW(t))
                pinned[reg] = 1;
            else {
                for (p = r; p != 0; p = p->next)
                    if (p->block == b->n.prev) {
                        pinned[reg] = 1;
                        break;
                    }
            }
        }
    }
done_count:
    if (pinned[reg] != 0 || (r->next == 0 && r->block != 0))
        return 0;
    for (p = r; p != 0; p = p->next) {
        BLOCK* blk = p->edge != 0 ? (BLOCK*)((GREDGE*)p->edge)->src : (BLOCK*)p->block;
        if ((blk->spIn & bit) == 0) {
            blk->spIn |= bit;
            grew = 1;
        } else {
            GREDGE* e;
            for (e = blk->n.succs; e != 0; e = e->next_succ) {
                BLOCK* d = (BLOCK*)e->dst;
                if (d != b && (d->spIn & bit) == 0) {
                    d->spIn |= bit;
                    grew = 1;
                }
            }
        }
    }
    if (grew)
        return 1;
    for (b = (BLOCK*)f->fg->g.first->next; b != 0; b = (BLOCK*)b->n.u14.dfo_next) {
        if (FbvTestBit(b->number, tmp) && (b->spIn & bit) == 0) {
            b->spIn |= bit;
            return 1;
        }
    }
    return 1;
}

// 10ba0f60  MscCreateAirlock: new block holding a label + jump, spliced on the edge into dst
BLOCK* __fastcall MscCreateAirlock(FUNC* f, GREDGE* edge, BLOCK* dst)
{
    TUPLE* t;
    BLOCK* nb;
    TUPLE* lab;
    TUPLE* old;
    t = TupAlloc(TK_BLOCK);
    T_OP(t) = 0x2f3;
    T_LINE(t) = 0;
    TupInsertBefore(dst->first, t);
    old = dst->first;
    nb = (BLOCK*)GrInsertNode(&f->fg->g, (GRNODE*)dst);
    nb->first = t;
    nb->end = old;
    nb->number = -1;
    nb->f17e = 0;
    nb->eh_depth = -1;
    T_BLOCK(t) = nb;
    if (nb->n.prev != 0)
        ((BLOCK*)nb->n.prev)->end = t;
    nb->f17e = dst->f17e;
    nb->eh_depth = dst->eh_depth;
    FgAddArc(f, nb, dst);
    nb->spIn = 0;
    lab = TupMakeLabel(newlabel());
    T_LINE(lab) = 0;
    TupInsertAfter(nb->first, lab);
    T_BLOCK(lab) = nb;
    TupMakeBranch(Wvm_flag != 0 ? 0x2c0 : 0x10, 0, T_NEXT(dst->first), 0, 0, TupInsertBefore, nb->end);
    return nb;
}

// 10ba10b0  MscSWPrepRestoreAirlocks: give each restore-edge group its own airlock block, ordered by dominance
// inlined FbvTestBit (the original LTCG-inlines it here; BIT_masks is bitvect.obj's 0x10cf65e8 table)
#define FBV_TEST_SW(n, v) (((v)->bits[(unsigned)(n) >> 6] & BIT_masks[(unsigned)(n) & 63]) != 0)
void __fastcall MscSWPrepRestoreAirlocks(FUNC* f, int* pinned, SHRINKLOC** saves, SHRINKLOC** restores)
{
    int order[4];
    int cnt = 0;
    unsigned reg;
    int i, j;
    int used[9];
    SHRINKLOC* p;

    memset(used, 0, sizeof(used));
    for (reg = 1; reg < 9; reg++) {
        p = restores[reg];
        if ((RegAttrib[reg] & 3) == 1 && p != 0 && (pinned[reg] != 0 || p->block == 0)) {
            used[reg] = 1;
            do {
                if (p->edge == 0)
                    p->edge = (void*)((BLOCK*)p->block)->n.succs;
                ((BLOCK*)((GREDGE*)p->edge)->src)->spIn |= 1u << reg;
                p = p->next;
            } while (p != 0);
        }
    }
    if (used[4] != 0) order[cnt++] = 4;
    if (used[6] != 0) order[cnt++] = 6;
    if (used[7] != 0) order[cnt++] = 7;
    if (used[8] != 0) order[cnt++] = 8;
    // selection sort by dominance of the save blocks
    for (i = 0; i < cnt - 1; i++) {
        int best = order[i];
        int bi = i;
        for (j = i + 1; j < cnt; j++)
            if (FBV_TEST_SW(((BLOCK*)saves[order[j]]->block)->number, ((BLOCK*)saves[best]->block)->dom)) {
                best = order[j];
                bi = j;
            }
        if (best != order[i]) {
            order[bi] = order[i];
            order[i] = best;
        }
    }
    for (i = 0; i < cnt; i++) {
        BLOCK* dst;
        BLOCK* prev;
        BLOCK* nb = 0;
        p = restores[order[i]];
        dst = (BLOCK*)((GREDGE*)p->edge)->dst;
        prev = (BLOCK*)dst->n.prev;
        if (prev->number == -1) {
            // an airlock already sits before dst: go in front of the one whose register is saved first
            for (j = i - 1; j >= 0; j--)
                if (FBV_TEST_SW(((BLOCK*)saves[order[j]]->block)->number, ((BLOCK*)saves[order[i]]->block)->dom)) {
                    nb = MscCreateAirlock(f, 0, (BLOCK*)restores[order[j]]->block);
                    break;
                }
        } else {
            TUPLE* last = T_PREV(prev->end);
            if (!ENDS_FLOW(last))
                TupMakeBranch(Wvm_flag != 0 ? 0x2c0 : 0x10, 0, T_NEXT(dst->first), 0, 0, TupInsertBefore, T_NEXT(last));
        }
        if (nb == 0)
            nb = MscCreateAirlock(f, 0, dst);
        restores[order[i]]->block = (void*)nb;
        nb->spIn |= (((BLOCK*)((GREDGE*)p->edge)->src)->spIn & ((BLOCK*)nb->n.succs->dst)->spIn) | (1u << order[i]);
    }
    for (i = 0; i < cnt; i++) {
        BLOCK* nb;
        p = restores[order[i]];
        nb = (BLOCK*)p->block;
        for (; p != 0; p = p->next) {
            ARC* e = (ARC*)p->edge;
            if ((BLOCK*)e->e.dst != nb) {
                FgRedirectTransfer(f, e, nb);
                FgChangeSink(e, nb, f);
            }
        }
        restores[order[i]]->edge = 0;
        restores[order[i]]->next = 0;
    }
}

// 10ba1490  MscSWEqualize: make saves/restores of different registers share blocks where legal (non-RISC-callee only)
void __fastcall MscSWEqualize(FUNC* f, SHRINKLOC** saves, SHRINKLOC** restores)
{
    BLOCK* b;
    unsigned r, s;
    int any;
    if (fRiscCallees != 0)
        return;
    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next)
        b->n.flags &= ~1u;
    for (r = 1; r < 9; r++) {
        SHRINKLOC* sv = saves[r];
        if ((RegAttrib[r] & 3) == 1 && sv != 0) {
            unsigned bit = 1u << r;
            SHRINKLOC* rs;
            if (sv->edge != 0) {
                if ((((BLOCK*)sv->block)->n.next->flags & 1) == 0) {
                    BLOCK* ab = FgInsertAirlockBlock((ARC*)sv->edge, f, (BLOCK*)((GREDGE*)sv->edge)->src, (BLOCK*)((GREDGE*)sv->edge)->dst);
                    sv->block = ab;
                    ab->n.flags |= 1;
                    ab->spIn = ((BLOCK*)ab->n.prev)->spIn;
                    ab->spIn &= ((BLOCK*)ab->n.next)->spIn;
                } else
                    sv->block = ((BLOCK*)sv->block)->n.next;
                sv->edge = 0;
            }
            ((BLOCK*)sv->block)->spIn |= bit;
            rs = restores[r];
            if (rs->edge != 0) {
                if ((((BLOCK*)rs->block)->n.next->flags & 1) == 0) {
                    BLOCK* ab = FgInsertAirlockBlock((ARC*)rs->edge, f, (BLOCK*)((GREDGE*)rs->edge)->src, (BLOCK*)((GREDGE*)rs->edge)->dst);
                    rs->block = ab;
                    ab->n.flags |= 1;
                    ab->spIn = ((BLOCK*)ab->n.prev)->spIn;
                    ab->spIn &= ((BLOCK*)ab->n.next)->spIn;
                } else
                    rs->block = ((BLOCK*)rs->block)->n.next;
                rs->edge = 0;
            }
            ((BLOCK*)rs->block)->spIn |= bit;
        }
    }
    do {
        any = 0;
        for (r = 1; r < 9; r++) {
            if ((RegAttrib[r] & 3) != 1 || saves[r] == 0)
                continue;
            for (s = 1; s < 9; s++) {
                SHRINKLOC* o = saves[s];
                int moved = 0;
                unsigned sbit;
                if ((RegAttrib[s] & 3) != 1 || s == r || o == 0)
                    continue;
                sbit = 1u << s;
                if ((((BLOCK*)saves[r]->block)->spIn & sbit) == 0 && (((BLOCK*)restores[r]->block)->spIn & sbit) != 0) {
                    o->block = saves[r]->block;
                    o->edge = saves[r]->edge;
                    moved = 1;
                }
                if ((((BLOCK*)restores[r]->block)->spIn & sbit) == 0 && (((BLOCK*)saves[r]->block)->spIn & sbit) != 0) {
                    restores[s]->block = restores[r]->block;
                    restores[s]->edge = restores[r]->edge;
                    moved = 1;
                }
                if (moved) {
                    any = 1;
                    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next)
                        if (b->spIn & (1u << r))
                            b->spIn |= sbit;
                }
            }
        }
    } while (any);
    if ((SYM*)AT32(f, 0x64) == &RegSym[5]) {
        for (r = 1; r < 9; r++) {
            if ((RegAttrib[r] & 3) == 1 && saves[r] != 0) {
                BLOCK* sb = (BLOCK*)restores[r]->block;
                if (sb->number == -1 && (sb->n.flags & 2) == 0) {
                    sb->n.flags |= 2;
                    MscInsertOpSpAdjust(sb);
                }
            }
        }
    }
}

// 10ba1790  MscInsertOpSpAdjust: add an esp adjustment (4 bytes per saved register) before each exit branch of the block
void __fastcall MscInsertOpSpAdjust(BLOCK* b)
{
    GREDGE* e;
    for (e = b->n.preds; e != 0; e = e->next_pred) {
        TUPLE* last = T_PREV(((BLOCK*)e->src)->end);
        unsigned op = T_OP(last);
        if (op == 0x2c7) {
            int n = 0, r;
            for (r = 1; r < 9; r++)
                if ((RegAttrib[r] & 3) == 1 && (b->spIn & (1u << (r & 0x1f))) != 0)
                    n++;
            TupMakeBinary(0x2bd, 0x1004, TupMakeReg(OPREG, 0x1004, &RegSym[5], &RegSym[5]),
                          TupMakeReg(OPREG, 0x1004, &RegSym[5], &RegSym[5]), TupMakeIntConst(0x1004, n * 4), TupInsertBefore,
                          last);
        } else if (IS_JMP(last)) {
            TUPLE* p = TupFindPrevLabelOrInstr(last);
            if (T_KIND(p) == TK_LABEL)
                MscInsertOpSpAdjust((BLOCK*)T_BLOCK(p));
        }
    }
}

// a restore of reg in block blk, or on edge e; not in (or into) a block of the exit set
static __forceinline void MscAddRestoreLoc(SHRINKLOC** restores, int reg, BLOCK* blk, GREDGE* e, FBV* exitBv)
{
    SHRINKLOC* next = restores[reg];
    BLOCK* at = blk;
    SHRINKLOC* n;

    if (exitBv != 0) {
        if (at == 0)
            at = (BLOCK*)e->dst;
        if (FBV_TEST_SW(at->number, exitBv))
            return;
    }
    n = (SHRINKLOC*)getmem(7, 0x14);
    n->next = next;
    n->block = blk;
    n->edge = e;
    restores[reg] = n;
}

// 10ba19e0  MscSWSaveRestoreLoc: for each block, add a save location where a callee-saved register becomes needed
// (some but not all predecessors need it) and a restore location where it stops being needed
void __fastcall MscSWSaveRestoreLoc(FUNC* f, SHRINKLOC** saves, SHRINKLOC** restores, FBV* exitBv)
{
    BLOCK* b;
    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        GREDGE* e;
        unsigned orPreds = 0, andPreds = 0;
        int reg;
        if (b->n.preds != 0) {
            andPreds = 0xffffffff;
            for (e = b->n.preds; e != 0; e = e->next_pred) {
                unsigned m = ((BLOCK*)e->src)->spIn;
                orPreds |= m;
                andPreds &= m;
            }
        }
        for (reg = 1; reg < 9; reg++) {
            unsigned bit = 1u << (reg & 0x1f);
            if ((RegAttrib[reg] & 3) == 1 && (b->spIn & bit) != 0 && (andPreds & bit) == 0) {
                SHRINKLOC* n;
                if ((orPreds & bit) == 0) {
                    n = (SHRINKLOC*)getmem(7, 0x14);
                    n->next = saves[reg];
                    n->block = b;
                    n->edge = 0;
                    saves[reg] = n;
                } else {
                    for (e = b->n.preds; e != 0; e = e->next_pred) {
                        BLOCK* p = (BLOCK*)e->src;
                        if ((p->spIn & bit) != 0)
                            continue;
                        n = (SHRINKLOC*)getmem(7, 0x14);
                        n->next = saves[reg];
                        if (p->n.succs == 0 || p->n.succs->next_succ != 0)
                            n->block = (p->number == b->number - 1) ? (void*)p : 0, n->edge = e;
                        else
                            n->block = p, n->edge = 0;
                        saves[reg] = n;
                    }
                }
            }
        }
        orPreds = 0;
        andPreds = 0;
        e = b->n.succs;
        if (e == 0 && exitBv != 0 && FBV_TEST_SW(b->number, exitBv))
            continue;           // an exit block: nothing to restore
        if (e != 0) {
            andPreds = 0xffffffff;
            for (; e != 0; e = e->next_succ) {
                unsigned m = ((BLOCK*)e->dst)->spIn;
                orPreds |= m;
                andPreds &= m;
            }
        }
        for (reg = 1; reg < 9; reg++) {
            unsigned bit = 1u << (reg & 0x1f);
            if ((RegAttrib[reg] & 3) == 1 && (b->spIn & bit) != 0 && (andPreds & bit) == 0) {
                if ((orPreds & bit) == 0) {
                    if (b->n.succs == 0 && b != (BLOCK*)f->fg->g.last)
                        continue;
                    if (MscSWRestoreAtEndOfBlock(b, reg) != 0) {
                        MscAddRestoreLoc(restores, reg, b, 0, exitBv);
                        continue;
                    }
                }
                for (e = b->n.succs; e != 0; e = e->next_succ) {
                    BLOCK* s = (BLOCK*)e->dst;
                    GREDGE* pe;
                    if ((s->spIn & bit) != 0 || (s->n.succs == 0 && s != (BLOCK*)f->fg->g.last))
                        continue;
                    pe = s->n.preds;
                    if (pe != 0 && pe->next_pred == 0 && MscSWRestoreAtEndOfBlock(s, reg) != 0)
                        MscAddRestoreLoc(restores, reg, (BLOCK*)e->dst, 0, exitBv);
                    else if (((BLOCK*)e->src)->number == ((BLOCK*)e->dst)->number - 1)
                        MscAddRestoreLoc(restores, reg, (BLOCK*)e->src, e, exitBv);
                    else
                        MscAddRestoreLoc(restores, reg, 0, e, exitBv);
                }
            }
        }
    }
}

// 10ba1ef0  MscSWRestoreAtEndOfBlock: the tuple a restore at the end of block b goes before (0 if it cannot go there)
TUPLE* __fastcall MscSWRestoreAtEndOfBlock(BLOCK* b, int reg)
{
    TUPLE* end = b->end;
    TUPLE* last = TupFindPrevLabelOrInstrBB(end);
    TUPLE* at;
    if (last == 0)
        return T_PREV(end);
    at = last;
    if (T_KIND(last) == TK_BRANCH && (AT32(last, 0x30) != 0 || T_OP(last) == 0x2c6 ||
                                      (T_OP(last) > 0x315 && T_OP(last) < 0x477 && T_OP(last) != 0x381 &&
                                       T_OP(last) != 0x399 && T_OP(last) != 0x408 && T_OP(last) != 0x409))) {
        // a conditional branch: usable only when the branch's own operands do not use the register
        unsigned kind = 1u << (T_KIND((TUPLE*)*(unsigned*)AT32(last, 0x28)) & 0x1f);
        TUPLE* p;
        GENSET used;
        if ((kind & 6) == 0)
            return 0;
        p = (TUPLE*)AT32(AT32(*(unsigned*)AT32(last, 0x28), 0x18), 0x14);      // the temp's definition
        if (p == 0)
            return 0;
        at = T_PREV(p);
        used.regmask = 0;
        while (T_KIND(p) != TK_BLOCK) {
            if ((T_IFLAGS(p) & 1) != 0)
                MdmAddToGenSet(p, &used);
            p = T_NEXT(p);
        }
        if ((fRiscCallees == 0 && (used.regmask & DAT_10d19458) != 0) || (used.regmask & DAT_10d19458 & (1u << reg)) != 0)
            return T_PREV(last);
    }
    if (T_KIND(at) == 0x10 || ((1u << T_KIND(at)) & 0x140000) != 0)
        at = T_PREV(at);
    return at;
}

// 10ba2030  MscCollectUsedRegs: scan the function for calls/asm/volatile register use; *flag = 2 when it cannot be summarized
SBV* __fastcall MscCollectUsedRegs(FUNC* f, int* flag)
{
    SBV* sbv = SbvCreateInl(4);
    TUPLE* t;
    for (t = (TUPLE*)FIRSTBLK(f)->first; t != 0; t = T_NEXT(t)) {
        TUPLE* l;
        unsigned op;
        if ((T_IFLAGS(t) & 1) == 0)
            continue;
        op = T_OP(t);
        if (T_KIND(t) == TK_CALL && T_KIND(T_SRC(t)) == TK_CODEADDR && T_SRC(t)->u.sym.u.sym == (SYM*)f->entry) {
            // direct recursion: no new information
        } else if (op < 0x7f) {
            switch (op) {
            case 0xe: case 0x10: {
                TUPLE* s = T_SRC(t);
                unsigned k = T_KIND(s);
                if (k == TK_CODEADDR && AT8(s->u.sym.u.sym, 0x30) == 4) {
                    if ((AT32(s->u.sym.u.sym, 0x37) & 0x4000) == 0 || (AT32(s->u.sym.u.sym, 0x20) & 0x10000) == 0)
                        *flag = 2;
                } else if (((1u << (k & 0x1f)) & 6) != 0) {
                    *flag = 2;
                } else if (k == 6 && (s->u.mem.sym == 0 || T_KIND((TUPLE*)s->u.mem.sym) != 0xb)) {
                    *flag = 2;
                }
                break;
            }
            case 0x56: case 0x60:
                *flag += 1;
                break;
            }
        } else if (op <= 0x84) {
            *flag += 1;
        } else if (op == 0x88 || op == 0x90 || op == 0x94) {
            *flag += 1;
        } else if (op == 0x2ce) {
            *flag = 2;
        } else if (T_KIND(t) != TK_BRANCH && (T_TY(t) & 0xf000) == 0xc000) {
            *flag = 2;
        }
        for (l = T_DST(t); l != 0; l = T_NEXT(l)) {
            switch (T_KIND(l)) {
            case TK_REG:
                SbvSetBit(AT32(AT32(AT32(l, 0x1c), 8), 0x1c) & 0x3f, sbv);
                break;
            case TK_REGSET:
                SbvOr((SBV*)l, sbv);
                break;
            }
        }
    }
    return sbv;
}

// 10ba2290  MscRecordInterProcRegInfo: record which registers a function clobbers for its callers
void __fastcall MscRecordInterProcRegInfo(FUNC* f)
{
    SYM* e = f->entry;
    unsigned flag;
    SBV* used;
    int i;
    if ((AT32(f, 0xac) & 0x100000) == 0 && (AT32(e, 0x20) & 0x1000) == 0 &&
        ((AT32(e, 0x37) & 0x1e0) != 0xa0 || (AT8(e, 0x20) & 0x20) == 0 || AT8(AT32(e, 0xc), 0x5b) != 2)) {
        flag = (AT32(e, 0x20) >> 15) & 2;
        used = MscCollectUsedRegs(f, (int*)&flag);
        if (BottomOpt != 0 && AT32(e, 0x88) != 0 &&
            (e == (SYM*)AT32(AT32(e, 0x88), 4) || (PogoMasterFlag == 1 && AT32(e, 0xac) == AT32(AT32(e, 0x88), 4))))
            AT32(AT32(e, 0x88), 0x60) = (unsigned)used;
        if (flag == 0 || (flag == 1 && (AT32(e, 0x37) & 0x1f) == 5))
            AT32(e, 0x20) |= 0x10000;
        else
            AT32(e, 0x20) &= 0xfffeffff;
        if (flag != 0 && (AT32(Module, 0x44c) & 0x8000000) != 0) {
            SbvGetOrAddNode(used, 0x1f)->bits |= 1ull << 31;
            SbvGetOrAddNode(used, 0x20)->bits |= 1ull << (32 + 0);
            SbvGetOrAddNode(used, 0x21)->bits |= 1ull << (32 + 1);
            SbvGetOrAddNode(used, 0x22)->bits |= 1ull << (32 + 2);
            SbvGetOrAddNode(used, 0x23)->bits |= 1ull << (32 + 3);
            SbvGetOrAddNode(used, 0x24)->bits |= 1ull << (32 + 4);
            SbvGetOrAddNode(used, 0x25)->bits |= 1ull << (32 + 5);
            SbvGetOrAddNode(used, 0x26)->bits |= 1ull << (32 + 6);
        }
        if (PogoFlag == 1) {
            SbvGetOrAddNode(used, 0x54)->bits |= 0x100000ull << 0;
            SbvGetOrAddNode(used, 0x55)->bits |= 0x100000ull << 1;
            SbvGetOrAddNode(used, 0x56)->bits |= 0x100000ull << 2;
            SbvGetOrAddNode(used, 0x57)->bits |= 0x100000ull << 3;
            SbvGetOrAddNode(used, 0x58)->bits |= 0x100000ull << 4;
            SbvGetOrAddNode(used, 0x59)->bits |= 0x100000ull << 5;
            SbvGetOrAddNode(used, 0x5a)->bits |= 0x100000ull << 6;
            SbvGetOrAddNode(used, 0x5b)->bits |= 0x100000ull << 7;
        }
    }
}

// 10ba24f0  MscCheckNoReturnBlock: 1 when every path out of the block ends in a no-return exit (0x2c6/0x2c7)
int __fastcall MscCheckNoReturnBlock(BLOCK* b)
{
    GREDGE* e;
    for (e = b->n.preds; e != 0; e = e->next_pred) {
        TUPLE* t = T_PREV(((BLOCK*)e->src)->end);
        if (T_KIND(t) == TK_LABEL) {
            if (MscCheckNoReturnBlock((BLOCK*)e->src) == 0)
                return 0;
        } else if (T_OP(t) != 0x2c7 && T_OP(t) != 0x2c6) {
            return 0;
        }
    }
    return 1;
}

// 10ba2540  MscRemoveAcyclicScopeEntryKills
void __fastcall MscRemoveAcyclicScopeEntryKills(FUNC* f)
{
    BLOCK* b;
    if ((AT32(f, 0xac) & 0x4000000) == 0)
        return;
    AT32(f, 0xac) &= 0xfbffffff;
    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        if (b->loop == 0) {
            TUPLE* end = b->end;
            t = (TUPLE*)T_NEXT(b->first);
            while (t != end) {
                TUPLE* nx = T_NEXT(t);
                if (T_OP(t) == OPSIDEEFFECT && (AT8(t, 0x30) & 1) != 0) {
                    T_PREV(t)->u.h.next = nx;      /* TupUnlink 10bf0e70 inlined (no null tests) */
                    T_NEXT(t)->u.ins.prev = T_PREV(t);
                    TupFree(t);
                }
                t = nx;
            }
        } else if ((AT32(f, 0xac) & 0x4000000) == 0) {
            for (t = T_NEXT(b->first); t != b->end; t = T_NEXT(t))
                if (T_OP(t) == OPSIDEEFFECT && (AT8(t, 0x30) & 1) != 0) {
                    AT32(f, 0xac) |= 0x4000000;
                    break;
                }
        }
    }
}

// 10ba2620  MscWantToCSEIntrin
int __fastcall MscWantToCSEIntrin(TUPLE* t)
{
    unsigned short id = AT16(t, 0x30);
    if (id != 0x6eb && (Intrin_attrs[id].flags & 0x1000000) != 0)
        return TupCallReferenceTooBigPasIndex(t) == 0;
    return 1;
}

// 10ba2650  MscCanCSEIntrin
int __fastcall MscCanCSEIntrin(unsigned short id, TUPLE* t)     // t unused in 14.00
{
    switch (id) {
    case 0x140:
        return GenFiber == 0;
    case 0x17b:
        return 0;
    }
    return 0;
}

// 10ba2670  MscCorManagedMemAccessIntrin
int __fastcall MscCorManagedMemAccessIntrin(unsigned short id)
{
    switch (id) {
    case 0x21a:
    case 0x21b:
    case 0x21c:
    case 0x21d:
    case 0x21e:
    case 0x608:
    case 0x6ec:
    case 0x6ed:
    case 0x6ee:
    case 0x6f4:
        return 1;
    default:
        return 0;
    }
}

// 10ba26b0  MscProcessPragstat: translate the pragma-state word into the global optimization flags
void __fastcall MscProcessPragstat(TUPLE* p)
{
    int noCodeGen = NoCodeGenPass;
    unsigned v = AT32(p, 0x1c);
    int g;
    if (NoCodeGenPass != 0 && AT32(AT32(p, 0), 0x88) != 0)
        AT32(AT32(AT32(p, 0), 0x88), 0x72) = v;
    DefaultInt = (v >> 8) & 1;
    StackCheck = v >> 31;
    if (PogoFlag == 2 || (noCodeGen != 0 && PogoMasterFlag == 2))
        PogoSavedFuncSpeedFlag = (v >> 23) & 1;
    else
        Speed = (v >> 23) & 1;
    if ((v & 0x40000) != 0)
        AT32(p, 0x1c) |= 0x1000;
    Precision_flag = 1;
    BottomOpt = (CGnodes != 0 && (v & 0x200000) != 0) ? 1 : 0;
    g = (v >> 21) & 1;
    Globopt_flag = g;
    if (noCodeGen != 0 && (v & 0x200000) == 0)
        AT32(Entry, 0x20) |= 0x2000;
    Fpo_flag = (v >> 11) & 1;
    RTC_Uninit = (v >> 5) & 1;
    RTC_StackVerify = (v >> 3) & 1;
    RTC_ShorteningConvert = (v >> 6) & 1;
    Runtime_checks = RTC_Uninit | RTC_StackVerify | RTC_ShorteningConvert;
    if (FPogoOverride != 0) {
        PogoOverridePragStat((SSR*)Entry);
        g = Globopt_flag;
    }
    if (Runtime_checks != 0 || RTC_GZFlag != 0) {
        g = 0;
        BottomOpt = 0;
        Globopt_flag = 0;
        Fpo_flag = 0;
    }
    if (EnC_build != 0) {
        g = 0;
        BottomOpt = 0;
        Globopt_flag = 0;
        Fpo_flag = 0;
    }
    WvmMdInitEntry();
    if (g != 0 && FWvmSafe == 0)
        Loop_flag = 1;
    if (DAT_10d0d17c != 0 && (AT32(Entry, 0x50) & 0x100) != 0) {
        BottomOpt = 0;
        Globopt_flag = 0;
        Loop_flag = 0;
    }
}

// 10ba2860  default_lib: name of the default runtime library for the /M* switches
char* __fastcall default_lib(void)
{
    int mf = AT32(Module, 0x454);
    if ((mf & 0x80) == 0)
        goto shared;
    if ((mf & 0x40) != 0)
        return 0;
    if (LibLd != 0)
        return "LIBCMTD";
    if (LibL != 0)
        return "LIBCMT";
shared:
    if (LibDd != 0)
        return "MSVCRTD";
    if (LibTd != 0)
        return "LIBCMTD";
    if (LibLd != 0)
        return "LIBCD";
    if (LibD != 0)
        return "MSVCRT";
    if (LibT != 0)
        return "LIBCMT";
    return LibL != 0 ? "LIBC" : 0;   // the default-library name string in .rdata
}

// 10ba28e0  MscSwapSsrToBeAllocatedSegs: move ssr (a) onto the segment of ssr (b), fixing the segments' lists
void __fastcall MscSwapSsrToBeAllocatedSegs(SSR* a, SSR* b)
{
    SYM* seg = (SYM*)AT32(a, 0xc);
    if (seg == (SYM*)AT32(b, 0xc))
        return;
    if (seg != 0 && AT32(seg, 0x47) != 0) {
        TUPLE* n = (TUPLE*)AT32(seg, 0x47);
        do {
            if (AT32(n, 4) == (unsigned)a)
                break;
            n = (TUPLE*)AT32(n, 0);
        } while (n != 0);
        if (n == 0) {
            MscRemoveSsrFromToBeAllocated(b);
            return;
        }
        AT32(n, 4) = (unsigned)b;
    }
    MscRemoveSsrFromToBeAllocated(b);
}

// 10ba2910  MscRemoveSsrFromToBeAllocated: unlink ssr from its segment's to-be-allocated list
void __fastcall MscRemoveSsrFromToBeAllocated(SSR* ssr)
{
    SYM* seg;
    TUPLE* n;
    if (AT8(ssr, 0x30) == 1 && (AT32(ssr, 0x20) & 0x800) != 0) {
        unsigned k = (AT32(ssr, 0x37) >> 5) & 0xf;
        if (k != 1 && (k <= 2 || k > 4))
            return;
        seg = (SYM*)AT32(ssr, 0xc);
        if (seg == 0)
            return;
        n = (TUPLE*)AT32(seg, 0x47);
        if (n == 0)
            return;
        {
            TUPLE* cur;
            if (AT32(n, 4) == (unsigned)ssr) {
                AT32(seg, 0x47) = AT32(n, 0);
                return;
            }
            cur = (TUPLE*)AT32(n, 0);
            while (cur != 0) {
                if (AT32(cur, 4) == (unsigned)ssr) {
                    AT32(n, 0) = AT32(cur, 0);
                    return;
                }
                n = cur;
                cur = (TUPLE*)AT32(cur, 0);
            }
        }
    }
}

// 10ba2970  MscAddToSegment: queue ssr on its segment for sorted allocation, else allocate it now  (ssr in edi)
void __fastcall MscAddToSegment(SSR* ssr)
{
    SYM* seg = (SYM*)AT32(ssr, 0xc);
    unsigned idx = ++DAT_10d0d1ac;
    int al;
    if (AT8(seg, 0x4d) != 0x1d && (AT32(ssr, 0x20) & 0x400000) == 0 &&
        ((AT32(ssr, 0x20) & 0x20) == 0 || AT8(seg, 0x4d) != 0xb) &&
        (MdmGetShortSegment(ssr, (SSR*)seg) != 0 || (NoDataSort == 0 && idx <= DataSortHigh && idx >= DataSortLow))) {
        TUPLE* n;
        if (AT32(seg, 0x47) == 0) {
            n = (TUPLE*)getmem(0, 8);
            AT32(n, 4) = (unsigned)seg;
            AT32(n, 0) = (unsigned)DAT_10d1945c;
            DAT_10d1945c = n;
        }
        n = (TUPLE*)getmem(0, 8);
        AT32(n, 4) = (unsigned)ssr;
        AT32(n, 0) = AT32(seg, 0x47);
        AT32(seg, 0x47) = (unsigned)n;
        return;
    }
    if (((AT32(ssr, 0x37) >> 0) & 0x1e0) == 0x60)
        return;
    al = MdmDataAlignment(ssr);
    if (al > (int)AT32(seg, 0x43))
        AT32(seg, 0x43) = al;
    AT32(ssr, 0x18) = (AT32(seg, 0x18) - 1 + al) & ~(al - 1);
    AT32(seg, 0x18) = AT32(ssr, 0x1c) + AT32(ssr, 0x18);
}

// 10ba2a40  MscDeleteUnrefSsr: under /LTCG /OPT:REF free an unreferenced ssr (other than __fltused); returns 1 if freed
unsigned char __fastcall MscDeleteUnrefSsr(SSR* ssr)
{
    if (Ltcg != 0 && OptRef != 0 && AT16(ssr, 0x58) == 0 && (AT32(ssr, 0x20) & 0x2000) == 0 &&
        ((AT8(Module, 0x454) & 0x80) == 0 || (AT32(ssr, 0x20) & 0x2000000) == 0) && (AT8(ssr, 0x3b) & 0x80) == 0 &&
        strcmp((char*)AT32(ssr, 4), "__fltused") != 0)
        return SsrFree(ssr);
    return 0;
}

// 10ba2ab0  MscAllocateSegments: lay out the queued ssrs of every segment, size-sorted to fill alignment gaps; returns the
// list of ssrs that must be placed later (appended to the input list)
#pragma inline_depth(0)
TUPLE* __fastcall MscAllocateSegments(TUPLE* pending)
{
    TUPLE* tail = 0;
    TUPLE* p;
    TUPLE* segnode = DAT_10d1945c;
    for (p = pending; p != 0; p = (TUPLE*)AT32(p, 0))
        tail = p;
    if (segnode == 0)
        return pending;
    for (; segnode != 0; segnode = (TUPLE*)AT32(segnode, 0)) {
        SYM* seg = (SYM*)AT32(segnode, 4);
        TUPLE* list = (TUPLE*)AT32(seg, 0x47);
        if (list == 0)
            continue;
        if (Ltcg != 0 && OptRef != 0) {
            unsigned freed = 0;
            TUPLE* q = list;
            while (q != 0 && freed == 0) {
                SSR* s = (SSR*)AT32(q, 4);
                q = (TUPLE*)AT32(q, 0);
                freed = MscDeleteUnrefSsr(s) & 0xff;
            }
            if (q == 0 && freed != 0)
                continue;
        }
        {
            char kind = AT8(seg, 0x4d);
            TUPLE* sorted;
            unsigned gap = 0xffffffff;
            int deferred = 0;
            if (kind == 1 || (kind > 2 && kind < 5)) {
                TUPLE* n = (TUPLE*)AT32(seg, 0x47);
                TUPLE* prev = 0;
                while (n != 0) {
                    TUPLE* nx = (TUPLE*)AT32(n, 0);
                    AT32(n, 0) = (unsigned)prev;
                    prev = n;
                    n = nx;
                }
                sorted = prev;
            } else {
                sorted = MscMergeSort((void*)AT32(seg, 0x47), (int (__fastcall*)(void*, void*))MscCompareSymPriority);
            }
            while (sorted != 0) {
                TUPLE* cur = sorted;
                SSR* s = (SSR*)AT32(cur, 4);
                int al = MdmDataAlignment(s);
                int done;
                sorted = (TUPLE*)AT32(cur, 0);
                if ((AT32(seg, 0x18) & (al - 1)) != 0) {
                    // fill the gap in front of an aligned ssr with a smaller one that fits
                    while (gap == 0xffffffff || gap <= (unsigned)(al - (AT32(seg, 0x18) & (al - 1)))) {
                        TUPLE* prev = cur;
                        TUPLE* c;
                        unsigned off = AT32(seg, 0x18);
                        gap = 0xffffffff;
                        if ((TUPLE*)AT32(cur, 0) == 0)
                            break;
                        for (c = (TUPLE*)AT32(cur, 0); c != 0; prev = c, c = (TUPLE*)AT32(c, 0)) {
                            SSR* cs = (SSR*)AT32(c, 4);
                            unsigned ca = MdmDataAlignment(cs);
                            unsigned sz = AT32(cs, 0x1c);
                            unsigned mx = sz;
                            if ((int)sz <= (int)ca)
                                mx = ca;
                            if (mx <= gap) {
                                gap = sz;
                                if ((int)sz <= (int)ca)
                                    gap = ca;
                            }
                            if ((off & (ca - 1)) == 0 && (off & (al - 1)) <= ((sz - 1 + off) & (al - 1))) {
                                SSR* done_s;
                                AT32(prev, 0) = AT32(c, 0);
                                done_s = (SSR*)allocateSortedSsr(c, cs);
                                if (done_s != 0 && (AT32(done_s, 0x20) & 0x480) != 0 && pending != 0) {
                                    AT32(tail, 0) = (unsigned)c;
                                    tail = c;
                                } else if (done_s != 0 && (AT32(done_s, 0x20) & 0x480) != 0) {
                                    pending = c;
                                    tail = c;
                                }
                                AT32(c, 0) = 0;
                                break;
                            }
                        }
                        if (c == 0)
                            break;
                        if ((AT32(seg, 0x18) & (al - 1)) == 0)
                            break;
                    }
                }
                done = (AT32(s, 0x20) & 0x20) != 0 && AT8(seg, 0x4c) == 7 && (AT32(s, 0x20) & 0x200) == 0;
                {
                    SSR* r = (SSR*)allocateSortedSsr(cur, s);
                    if (done && r == 0) {
                        deferred = 1;
                    } else {
                        deferred = 0;
                        if (r != 0 && (AT32(r, 0x20) & 0x480) != 0) {
                            if (pending != 0)
                                AT32(tail, 0) = (unsigned)cur;
                            else
                                pending = cur;
                            tail = cur;
                        }
                    }
                }
                AT32(cur, 0) = 0;
            }
            if (deferred)
                continue;
            AT32(seg, 0x47) = 0;
        }
    }
    DAT_10d1945c = 0;
    return pending;
}

// 10ba2d40  allocateSortedSsr: give one queued ssr its offset in its segment (or free it when unreferenced); 0 if freed
int __fastcall allocateSortedSsr(TUPLE* node, SSR* ssr)
{
    int seg, al;
    SYM* sg;
    if ((char)MscDeleteUnrefSsr(ssr) != 0)
        return 0;
    seg = MdmGetShortSegment(ssr, (SSR*)AT32(ssr, 0xc));
    if (seg != 0 && (AT8(ssr, 0x20) & 0x20) == 0)
        AT32(ssr, 0xc) = seg;
    if ((AT32(ssr, 0x37) & 0x1e0) != 0x60 && (AT8(ssr, 0x30) != 1 || (AT32(ssr, 0x20) & 0x4000) == 0)) {
        al = MdmDataAlignment(ssr);
        sg = (SYM*)AT32(ssr, 0xc);
        if (al > (int)AT32(sg, 0x43))
            AT32(sg, 0x43) = al;
        AT32(ssr, 0x18) = (AT32(sg, 0x18) - 1 + al) & ~(al - 1);
        AT32(sg, 0x18) = AT32(ssr, 0x1c) + AT32(ssr, 0x18);
    }
    return (int)ssr;
}

// 10ba2dc0  MscCompareSymPriority: order two ssr nodes by (refcount * 1000000 + 10000) / size, descending priority
int __fastcall MscCompareSymPriority(TUPLE* a, TUPLE* b)
{
    SSR* sa = (SSR*)AT32(a, 4);
    SSR* sb = (SSR*)AT32(b, 4);
    unsigned qa = (int)((unsigned short)AT32(sa, 0x58) * 1000000 + 10000) / (int)AT32(sa, 0x1c);
    unsigned qb = (int)((unsigned short)AT32(sb, 0x58) * 1000000 + 10000) / (int)AT32(sb, 0x1c);
    if (qa == qb)
        return 0;
    return qa < qb ? 1 : -1;
}

// 10ba2e00  MscConvertVolatileOps: fold volatile load/store pairs (0x28e / 0x2a0) into the neighbouring memory op
void __fastcall MscConvertVolatileOps(FUNC* f)
{
    __pragma(inline_depth(0))
    TUPLE* end;
    TUPLE* t = T_NEXT(FIRSTBLK(f)->first);
    end = (TUPLE*)AT32(((BLOCK*)f->fg->g.last), 0x20);
    if (t == end)
        return;
    do {
        TUPLE* nx = T_NEXT(t);
        if ((T_IFLAGS(t) & 1) != 0) {
            unsigned op = T_OP(t);
            if (op == 0x28e || op == 0x2a0) {
                TUPLE* src2 = T_DST(t);                     // t->+0x2c
                int isReg = ((1u << (T_KIND(t) & 0x1f)) & 0x4000) != 0;
                unsigned nop = (isReg ? 0x11 : 0) + OPASSIGN;
                T_OP(t) = nop;
                if (((1u << (T_KIND(src2) & 0x1f)) & 6) == 0 || AT32(src2->u.sym.u.sym, 0x14) == 0) {
                    TUPLE* s = T_SRC(t);
                    if (((1u << (T_KIND(s) & 0x1f)) & 6) != 0) {
                        SYM* sy = s->u.sym.u.sym;
                        TUPLE* use = (TUPLE*)AT32(sy, 0x14);
                        if (use != 0 && (T_OP(use) == nop || op == nop)) {
                            TUPLE* ty = (TUPLE*)AT32(use, 0x2c);
                            if (TyCompatible(T_TY(s), T_TY(ty)) != 0 && MscMovableInRange(T_NEXT(use), T_PREV(t), t) != 0) {
                                TupReplaceDstMemOpt(use, ty, src2);
                                TupRemove(t);
                            }
                        }
                    }
                } else {
                    TUPLE* idx;
                    TUPLE* use = TupFindUseSym(t, src2->u.sym.u.sym, &idx);
                    unsigned uop = T_OP(use);
                    if ((uop == T_OP(t) || uop == op || uop == 0x2a1 || uop == (isReg ? 0x13 : 0) + OPARG) &&
                        idx == T_SRC(use)) {
                        TUPLE* s = T_SRC(t);
                        if (TyCompatible(T_TY(idx), T_TY(s)) != 0 && MscMovableInRange(T_NEXT(t), T_PREV(use), t) != 0) {
                            TupReplaceSrcMemOpt(use, idx, s);
                            TupRemove(t);
                        }
                    }
                }
            }
        }
        t = nx;
    } while (t != end);
    __pragma(inline_depth(254))
}

// 10ba2f70  MscMovableInRange: nonzero when the tuple can be moved across the range (esi = range start)
int __fastcall MscMovableInRange(TUPLE* from, TUPLE* to, TUPLE* t)
{
    if (from == T_NEXT(to))
        return 1;
    if (Globopt_flag != 0 && FWvmSafe == 0)
        return ItfMovableInRange(from, to, t);
    return 0;
}

// 10ba2fa0  MscVolatileCleanup: where only one side of a tuple is volatile, volatilize it (or drop the global-memory sym)
void __fastcall MscVolatileCleanup(FUNC* f)
{
    TUPLE* t;
    for (t = (TUPLE*)FIRSTBLK(f)->first; t != 0; t = T_NEXT(t)) {
        TUPLE* l;
        int srcVol = 0, dstVol = 0, srcMemSet = 0, dstMemSet = 0;
        if ((T_IFLAGS(t) & 1) == 0)
            continue;
        for (l = T_DST(t); l != 0; l = T_NEXT(l)) {
            if (((1u << (T_KIND(l) & 0x1f)) & 0x7e) != 0) {
                if ((AT8(l, 0x14) & 0x40) != 0)
                    dstVol = 1;
            } else if ((T_IFLAGS(l) & 1) != 0) {
                TUPLE* m;
                for (m = T_SRC(l); m != 0; m = T_NEXT(m))
                    if (TupHasVolatile(m) != 0)
                        dstVol = 1;
                if (TupHasVolatileDst(l) != 0)
                    dstVol = 1;
            }
            if (T_KIND(l) == TK_SYMSET && (AT8(l, 0x14) & 0x40) != 0)
                dstMemSet = 1;
        }
        for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
            if (((1u << (T_KIND(l) & 0x1f)) & 0x7e) != 0) {
                if ((AT8(l, 0x14) & 0x40) != 0)
                    srcVol = 1;
            } else if ((T_IFLAGS(l) & 1) != 0) {
                if (TupHasVolatileSrc(l) != 0)
                    srcVol = 1;
                for (l = T_DST(l); l != 0; l = T_NEXT(l))
                    if (TupHasVolatile(l) != 0)
                        srcVol = 1;
                break;
            }
            if (T_KIND(l) == TK_SYMSET && (AT8(l, 0x14) & 0x40) != 0)
                srcMemSet = 1;
        }
        if ((dstVol || srcVol) && (dstVol && srcVol ? 0 : 1)) {
            if ((dstVol && !srcMemSet) || (srcVol && !dstMemSet)) {
                TupVolatilize(t, 0);
                continue;
            }
        }
        if (GlobMemSym != 0) {
            TUPLE* n;
            for (l = T_SRC(t); l != 0; l = n) {
                n = T_NEXT(l);
                if (T_KIND(l) == TK_SYMSET && (AT8(l, 0x14) & 0x40) != 0)
                    TupRemoveSrc(t, l);
            }
        }
        for (l = T_DST(t); l != 0; l = T_NEXT(l)) {
            if (T_KIND(l) == TK_SYMSET && (AT8(l, 0x14) & 0x40) != 0) {
                if (TupHasVolatile(t) == 0 && GlobMemSym != 0) {
                    TUPLE* n;
                    for (l = T_DST(t); l != 0; l = n) {
                        n = T_NEXT(l);
                        if (T_KIND(l) == TK_SYMSET && (AT8(l, 0x14) & 0x40) != 0)
                            TupRemoveDst(t, l);
                    }
                }
                break;
            }
        }
    }
}

// 10ba31f0  MscRestrictAlign: alignment log2 for a type, restricted for large aggregates (type in eax)
unsigned char __fastcall MscRestrictAlign(TY ty, unsigned char align)
{
    if ((unsigned short)(ty >> 12) == 6 || (unsigned short)(ty >> 12) == 7) {
        long long sz = (long long)1 << (unsigned char)(align - 1);
        if (sz > 8) {
            int n = 0;
            unsigned v = 4;
            do {
                n++;
                v >>= 1;
            } while (v != 0);
            return n + 1;
        }
    }
    return align;
}

// 10ba3240  CacheString: remember a string initializer's length (and bytes) in the symbol (sym in edi, text in ebx)
void __fastcall CacheString(SYM* sym, short* text)
{
    unsigned len;
    if (AT8(sym, 0x30) == 1 && (AT8(sym, 0x31) == '%' || (AT8(sym, 0x31) == 0 && (AT32(sym, 0x20) & 0x480) == 0x480))) {
        if (AT32(sym, 99) != 2)
            len = (int)(strlen((char*)text) + 1);
        else
            len = (int)(wcslen((wchar_t*)text) * 2 + 2);
        if (AT32(sym, 0x67) == 0)
            AT32(sym, 0x67) = (unsigned)getmem(4, 4);
        *(short*)AT32(sym, 0x67) = (short)len;
        memcpy((char*)AT32(sym, 0x67) + 2, text, len < 2 ? len : 2);
    }
}

// 10ba32d0  GetCachedString: fetch the cached string length of a string-literal symbol (out in esi); 1 if it is one
int __fastcall GetCachedString(SYM* sym, char** outStr, unsigned long* outLen)     // outStr: no use left in 14.00
{
    if (AT8(sym, 0x30) == 1 && (AT8(sym, 0x31) == '%' || (AT8(sym, 0x31) == 0 && (AT32(sym, 0x20) & 0x480) == 0x480))) {
        if (AT32(sym, 0x67) == 0 || *(short*)AT32(sym, 0x67) == 0) {
            INITIL* il = find_initil(AT32(sym, 0x28), (void*)AT32(sym, 8));
            CacheString(sym, (short*)INIT_V0(il->sub));
        }
        if (outLen != 0)
            *outLen = *(unsigned short*)AT32(sym, 0x67);
        return 1;
    }
    return 0;
}

// 10ba3340  MscMustReorderParamsForDblAlign (eax = function symbol)
int MscMustReorderParamsForDblAlign(SYM* fn)
{
    if (fn != 0 && AT8(fn, 0x30) == 4 && (AT32(fn, 0x37) & 0x4000) != 0 && (AT32(fn, 0x37) & 0x400) == 0 &&
        AT32(fn, 0x88) != 0 && ((AT32(AT32(fn, 0x88), 0xb3) & 0x200000) != 0 || PogoMasterFlag != 0) &&
        MscCanReorderParams(fn) != 0)
        return 1;
    return 0;
}

// 10ba3390  MscCanReorderParams
__declspec(noinline) int __fastcall MscCanReorderParams(SYM* fn)
{
    if (PogoMasterFlag == 1 && (AT32(fn, 0xb0) & 0x400) != 0)
        fn = (SYM*)AT32(fn, 0xac);
    return (AT32(fn, 0x20) & 0x2440) == 0;
}

// 10ba33c0  MscIsDblParam (eax = leaf): 8-byte double-aligned type
int MscIsDblParam(TUPLE* leaf)
{
    unsigned short ty = T_TY(leaf);
    if (ty == 0x5008 || ((ty >> 12 == 6 || ty >> 12 == 7) && (ty & 0xfff) >= 8 && (ty & 0xfff) % 8 == 0))
        return 1;
    return 0;
}

// 10ba3410  MscNumActualParameters: count OPARG / OPMBARG instructions among the entry's operands
int __fastcall MscNumActualParameters(TUPLE* call)
{
    TUPLE* l;
    int n = 0;
    for (l = T_NEXT((TUPLE*)AT32(call, 0x28)); l != 0; l = T_NEXT(l)) {
        TUPLE* p;
        if (((1u << T_KIND(l)) & 6) != 0 && (p = (TUPLE*)AT32(AT32(l, 0x18), 0x14)) != 0) {
            unsigned op = T_OP(p);
            if (op == OPARG || op == OPMBARG)
                n++;
        }
    }
    return n;
}

// 10ba3460  MscNumFormalParameters (esi = function symbol)
__declspec(noinline) int __fastcall MscHasStructParam(int argNum, unsigned short size, unsigned long ty);
int __fastcall MscNumFormalParameters(SYM* fn)
{
    int argNum = AT32(fn, 0x3c);
    unsigned p2ty = (unsigned)p2type(AT32(fn, 0x37) & 0x1f, argNum);
    unsigned flags = *(volatile unsigned*)((char*)fn + 0x20);
    if (MscHasStructParam((void*)argNum, flags & 0x1c, p2ty) != 0)
        return (short)AT16(fn, 0x56) + 1;
    return (short)AT16(fn, 0x56);
}

// 10ba3490  MscGetFirstFormalParameterPos (eax = function symbol): 1 when the first formal is the managed 'this'
__declspec(noinline) int __fastcall MscGetFirstFormalParameterPos(SYM* fn)
{
    typedef struct { unsigned x; } MetaTok4;
    extern int __fastcall IMetaIsConstructor(void*, MetaTok4);
    MetaTok4 tok;
    if (Wvm_flag != 0 && fn != 0) {
        tok.x = *(unsigned*)(AT32(fn, 0x4c) + 0x10);
        if (IMetaIsConstructor((char*)AT32(fn, 8) + 0x2dc, tok) != 0)
            return 1;
    }
    return 0;
}

// 10ba34d0  MscGlobalCtorPrePass: for a function that initializes globals of this module, build the list of
// pending-initializer arg copies (DAT_10d19450) and record the single object whose constructor is called (DAT_10d1944c)
void __fastcall MscGlobalCtorPrePass(FUNC* f)
{
    int key = AT32(f->entry, 0x28);
    TUPLE* g;
    TUPLE* t;
    TUPLE* ctorObj;
    TUPLE* prevObj;
    DAT_10d1944c = 0;
    if (Ltcg != 0)
        key = ModGetL1KeyFromL2Key(key);
    {
        TUPLE* m = (TUPLE*)AT32(Module, 0x24);
        for (; m != 0; m = (TUPLE*)AT32(m, 0)) {
            TUPLE* ssym = (TUPLE*)AT32(AT32(m, 4), 0x33);
            if (ssym != 0 && AT32(AT32(ssym, 4), 8) == (unsigned)key)
                break;
        }
        if (m == 0)
            return;
    }
    AT32(f, 0xb0) |= 0x8000;
    DAT_10d19450 = 0;
    for (g = (TUPLE*)DAT_10d19454; g != 0; g = (TUPLE*)AT32(g, 0)) {
        // one OPARG-like instruction per already-initialized global, passing its address
        TUPLE* addr;
        TUPLE* ins;
        unsigned short ty;
        addr = TupSizeFreeList[0x20];
        if (addr)
            TupSizeFreeList[0x20] = addr->u.h.next;
        else if ((addr = TupSizeFreeList[0x24]) != 0)
            TupSizeFreeList[0x24] = addr->u.h.next;
        else {
            addr = (TUPLE*)getmem(0, 0x20);
            goto haveAddr;
        }
        memset(addr, 0, 0x20);
    haveAddr:
        addr->u.h.kind = TK_CODEADDR;
        T_OP(addr) = 0x283;
        T_TY(addr) = TyPtrType;
        addr->u.sym.u.sym = (SYM*)AT32(g, 4);
        ty = p2type(AT32(AT32(g, 4), 0x37) & 0x1f, AT32(AT32(g, 4), 0x3c));
        if (((ty >> 12) == 6 || (ty >> 12) == 7) &&
            ((ty != 0x6001 && ty != 0x6002 && ty != 0x6004 && ty != 0x6008) || Wvm_flag != 0))
            ty = p2type(AT32(AT32(g, 4), 0x37) & 0x1f, 1);
        ins = TupSizeFreeList[0x40];
        if (ins) {
            TupSizeFreeList[0x40] = ins->u.h.next;
            memset(ins, 0, 0x40);
        } else {
            ins = (TUPLE*)getmem(0, 0x40);
        }
        ins->u.h.kind = TK_CALL;
        T_IFLAGS(ins) |= 1;
        T_OP(ins) = 0x2be;
        T_TY(ins) = ty;
        AT8(ins, 0x3e) = AT8(AT32(g, 4), 0x20) & 0x1c;
        if (((1u << (T_KIND(addr) & 0x1f)) & 0x1ffe) != 0) {
            if ((AT8(addr, 0x14) & 0x10) == 0)
                AT8(addr, 0x14) |= 0x10;
            else {
                addr = TupCopy(addr);
                AT8(addr, 0x14) |= 0x10;
            }
        }
        AT32(ins, 0x28) = (unsigned)addr;
        TupAppendSrcInstrMemRefRegs(ins);
        AT16(ins, 0x14) = (unsigned short)LineOffset;
        if (DAT_10d19450 == 0)
            DAT_10d19450 = (TUPLE*)ins;
        else {
            TUPLE* tailN = (TUPLE*)DAT_10d19450;
            TUPLE* after = (TUPLE*)AT32(tailN, 0);
            AT32(tailN, 0) = (unsigned)ins;
            AT32(ins, 0x10) = (unsigned)tailN;
            if (after != 0) {
                while (AT32(ins, 0) != 0)
                    ins = (TUPLE*)AT32(ins, 0);
                AT32(ins, 0) = (unsigned)after;
                AT32(after, 0x10) = (unsigned)ins;
            }
        }
    }
    // find the one object whose constructor this function calls
    prevObj = 0;
    for (t = (TUPLE*)FIRSTBLK(f)->first; t != 0; t = T_NEXT(t)) {
        switch (T_OP(t)) {
        case OPASSIGN:
        case OPMBASSIGN: {
            TUPLE* d = T_DST(t);
            TUPLE* obj = 0;
            if (T_KIND(d) == TK_INDIR) {
                TUPLE* a = (TUPLE*)d->u.mem.base;
                TUPLE* b = (TUPLE*)d->u.mem.index;
                if ((a == 0 || (((1u << (T_KIND(a) & 0x1f)) & 6) != 0 && AT32(AT32(a, 0x18), 0x14) != 0)) &&
                    (b == 0 || (((1u << (T_KIND(b) & 0x1f)) & 6) != 0 && AT32(AT32(b, 0x18), 0x14) != 0))) {
                    TUPLE* def = (TUPLE*)AT32(AT32(a, 0x18), 0x14);
                    if (T_KIND(def) == TK_INTRINSIC) {
                        TUPLE* inner = (TUPLE*)AT32(AT32(AT32(AT32(def, 0x28), 0x18), 0x14), 0x28);
                        if (T_KIND(inner) == TK_DATAADDR)
                            obj = (TUPLE*)inner->u.sym.u.sym;
                    }
                }
            } else if (T_KIND(d) == TK_SYM) {
                obj = (TUPLE*)d->u.sym.u.sym;
            }
            if (obj != 0 && (AT8(obj, 4) == 7 || AT8(obj, 4) == 8) && *(unsigned*)AT32(obj, 8) != 0 &&
                (AT32(*(unsigned*)AT32(obj, 8), 0x20) & 0x4000) != 0) {
                if (DAT_10d1944c != 0 && AT32(obj, 8) != AT32(DAT_10d1944c, 8)) {
                    DAT_10d1944c = 0;
                    return;
                }
                DAT_10d1944c = (TUPLE*)obj;
            }
            break;
        }
        case OPARG:
            if (T_KIND(T_SRC(t)) == TK_DATAADDR) {
                TUPLE* obj = (TUPLE*)T_SRC(t)->u.sym.u.sym;
                int idx;
                TUPLE* use;
                if ((AT8(obj, 4) == 7 || AT8(obj, 4) == 8) && *(unsigned*)AT32(obj, 8) != 0 &&
                    (AT32(*(unsigned*)AT32(obj, 8), 0x20) & 0x4000) != 0 &&
                    (use = (TUPLE*)TupFindUseSym(t, T_DST(t)->u.sym.u.sym, &idx)) != 0 &&
                    (unsigned)idx == *(unsigned*)AT32(use, 0x28)) {
                    int isCtor = WpaTupIsCtorCall(use);
                    if (isCtor != 0) {
                        if (DAT_10d1944c != 0 && AT32(obj, 8) != AT32(DAT_10d1944c, 8)) {
                            DAT_10d1944c = 0;
                            return;
                        }
                        DAT_10d1944c = (TUPLE*)obj;
                    }
                }
            }
            break;
        default:
            break;
        }
        (void)ctorObj;
        (void)prevObj;
    }
}

// 10ba3880  MscInterferesWithInitializers (eax = tuple leaf): the leaf's symbol may be touched by pending initializers
int __fastcall MscInterferesWithInitializers(TUPLE* leaf)
{
    if (Ltcg != 0) {
        void* x;
        if (((1u << T_KIND(leaf)) & 0x60) != 0)
            x = (void*)AT32(AT32(leaf, 0x2c), 0x18);
        else {
            if (T_KIND(leaf) != 2)
                goto no_wpa;
            x = (void*)AT32(leaf, 0x18);
        }
        if (x != 0) {
            SBV* sbv = (SBV*)AT32(x, 8);
            if (*(unsigned*)sbv != 0 &&
                (WpaModConservativeSummarySideEffect == 0 || AT32(WpaModConservativeSummarySideEffect, 4) == 0 ||
                 SbvTestBit(sbv, AT32(*(unsigned*)sbv, 0x28)) != 0))
                return 1;
        }
    }
no_wpa:
    if (DAT_10d19450 == 0)
        return 0;
    {
        TUPLE* t = DAT_10d19450;
        while (T_NEXT(t) != 0)
            t = T_NEXT(t);
        return ItfDefInRange(DAT_10d19450, t, leaf) != 0;
    }
}

// 10ba3910  MscUpdateSeenDynInitializers: remember (non-LTCG) functions that run dynamic initializers
void __fastcall MscUpdateSeenDynInitializers(FUNC* f)
{
    SYM* e = f->entry;
    unsigned k;
    if (Ltcg == 0 && (k = AT32(e, 0x37) & 0x1e0) != 0x60 && is_entrypoint_helper(e, 1) == 0) {
        TUPLE* n;
        if (FreeGAllocSymList != 0) {
            n = (TUPLE*)FreeGAllocSymList;
            FreeGAllocSymList = (TUPLE*)AT32(n, 0);
            AT32(n, 0) = 0;
            AT32(n, 4) = 0;
        } else
            n = (TUPLE*)getmem(4, 8);
        AT32(n, 4) = (unsigned)e;
        AT32(n, 0) = (unsigned)DAT_10d19454;
        DAT_10d19454 = n;
    }
}

// 10ba3980  MscGlobalCtorOpt: a function that only runs static initializers (stores of constants/addresses into
// globals) is folded into the data: each store becomes an init record (new_init / MscDoInitIl / put_init) on the
// destination, and the stores are deleted.  Returns 1 when every instruction was consumed (the function is dead).
// first draft: the init-list splice code for partially-initialized aggregates is condensed
int __fastcall MscGlobalCtorOpt(FUNC* f)
{
    SYM* e = f->entry;
    TUPLE* t;
    TUPLE* end;
    TUPLE* last;
    int left = 0;
    TUPLE* n;
    if ((AT32(e, 0x50) & 0x400000) != 0)
        return 0;
    DbCtors++;
    n = FreeGAllocSymList != 0 ? (TUPLE*)FreeGAllocSymList : (TUPLE*)getmem(4, 8);
    if (FreeGAllocSymList != 0) {
        FreeGAllocSymList = (TUPLE*)AT32(n, 0);
        AT32(n, 4) = 0;
    }
    AT32(n, 4) = (unsigned)e;
    AT32(n, 0) = (unsigned)DAT_10d19454;
    DAT_10d19454 = n;
    last = 0;                              // the last of the instructions already run by earlier constructors
    for (n = DAT_10d19450; n != 0; n = T_NEXT(n))
        last = n;
    end = (TUPLE*)AT32(((BLOCK*)f->fg->g.last), 0x20);
    for (t = (TUPLE*)FIRSTBLK(f)->first; t != end;) {
        TUPLE* nx = T_NEXT(t);
        if (T_KIND(t) != TK_BLOCK && (T_IFLAGS(t) & 1) != 0) {
            unsigned op = T_OP(t);
            DbCtorInstrs++;
            left++;
            if (op == OPASSIGN || op == OPMBASSIGN || (T_KIND(t) == TK_INTRINSIC && AT16(t, 0x30) == 0xad)) {
                TUPLE* dst;
                TUPLE* src;
                SYM* gsym = 0;
                int count = 1;
                unsigned size;
                if (T_KIND(t) == TK_INTRINSIC && AT16(t, 0x30) == 0xad) {
                    // memcpy intrinsic: destination/source are the arg uses
                    TUPLE* a0 = (TUPLE*)AT32(T_SRC(t), 0);
                    dst = (TUPLE*)AT32(AT32(AT32(a0, 0x18), 0x14), 0x28);
                    src = (TUPLE*)((TUPLE*)AT32(AT32(AT32(AT32(*(unsigned*)AT32(a0, 0), 0x18), 0x14), 0x28), 0x18), 0);
                    size = 1;
                    (void)src;
                    (void)dst;
                } else {
                    dst = T_DST(t);
                    src = T_SRC(t);
                    size = T_TY(dst) & 0xfff;
                    if (T_KIND(dst) == TK_SYM && (Wvm_flag == 0 || T_KIND(src) != TK_CODEADDR))
                        gsym = dst->u.sym.u.sym;
                }
                if (gsym != 0 && (AT32(gsym, 0x20) & 0x20000000) == 0 && (AT32(gsym, 0x20) & 0x800) == 0 &&
                    FbvTestBit(LASTBLK(f)->number, LASTBLK(f)->dom) != 0 &&
                    (DAT_10d19450 == 0 || ItfMovableInRange(DAT_10d19450, last, t) != 0)) {
                    // the store becomes a static initializer of gsym
                    INITIL* in = new_init(0);
                    in->f10 = AT32(gsym, 0x28);
                    in->f0c = AT32(dst, 0x24);
                    AT32(gsym, 0x20) |= 0x80;
                    if (count * size != 0)
                        MscDoInitIl(src, size, &in->sub, count);
                    Module = (void*)AT32(gsym, 8);
                    put_init(in);
                    Module = (void*)AT32(e, 8);
                    if ((AT32(gsym, 0x20) & 0x200) == 0 || (AT8(AT32(gsym, 0xc), 0x53) & 0x80) != 0) {
                        if ((AT32(gsym, 0x20) & 0x20) != 0 && Ltcg != 0)
                            SsrFree((SSR*)AT32(gsym, 0xc));
                        AT32(gsym, 0x37) = (AT32(gsym, 0x37) & 0xfffebfff) | 0x8000;
                        AT32(gsym, 0xc) = 0;
                        SsrSegmap((SSR*)gsym);
                    }
                    if (AT8(gsym, 0x30) == 1 && (AT32(gsym, 0x20) & 0x4000) != 0) {
                        AT32(gsym, 0x20) &= 0xffffbfff;
                        SsrRemoveFromGAllocSymList((SSR*)gsym, (SYMLIST**)((char*)AT32(gsym, 8) + 0x20));
                    }
                    to_be_emitted(gsym);
                    left -= (op == OPASSIGN) ? 1 : (op != OPMBASSIGN ? 4 : 1);
                    DbCtorDeadInstrs += (op == OPASSIGN) ? 1 : 1;
                    if (T_DST(t) != 0)
                        TupRemoveDst(t, T_DST(t));
                    SduRemoveNoEffect(t, 1);
                }
            }
        }
        t = nx;
        if (nx == end)
            break;
    }
    if (left != 0)
        return left == 0;
    {
        int key = AT32(e, 0x28);
        TUPLE* m;
        if (Ltcg != 0)
            key = ModGetL1KeyFromL2Key(key);
        m = (TUPLE*)AT32(Module, 0x24);
        while (m != 0 && (AT32(AT32(m, 4), 0x33) == 0 || AT32(AT32(AT32(AT32(m, 4), 0x33), 4), 8) != (unsigned)key))
            m = (TUPLE*)AT32(m, 0);
        DbDeadCtors++;
        if ((AT8(AT32(m, 4), 0x32) & 3) == 0) {
            TUPLE* h;
            AT8(AT32(m, 4), 0x32) |= 1;
            AT8(AT32(m, 4), 0x32) |= 2;
            h = (TUPLE*)AT32(Module, 0x24);
            if (m == h)
                AT32(Module, 0x24) = AT32(m, 0);
            else {
                TUPLE* p = (TUPLE*)AT32(h, 0);
                for (; p != m; p = (TUPLE*)AT32(p, 0))
                    h = p;
                AT32(h, 0) = AT32(m, 0);
            }
            AT32(m, 0) = 0;
            AT32(m, 0) = (unsigned)FreeGAllocSymList;
            FreeGAllocSymList = m;
            if (AT32(e, 0x88) != 0) {
                TUPLE* cg = (TUPLE*)AT32(e, 0x88);
                if (AT32(cg, 0x1c) != 0) {
                    *(unsigned*)AT32(cg, 0x1c) = AT32(cg, 0x18);
                    if (AT32(cg, 0x18) != 0)
                        AT32(AT32(cg, 0x18), 0x1c) = AT32(cg, 0x1c);
                }
                AT32(cg, 0x18) = 0;
                AT32(cg, 0x1c) = 0;
            }
            if (AT32(e, 0x94) != 0 && (AT32(e, 0x37) & 0x80000) == 0) {
                TUPLE* o = (TUPLE*)AT32(e, 0x94);
                AT32(o, 0x50) &= 0xffffffdf;
                if (AT32(o, 0x88) != 0) {
                    TUPLE* cg = (TUPLE*)AT32(o, 0x88);
                    if (AT32(cg, 0x1c) != 0) {
                        *(unsigned*)AT32(cg, 0x1c) = AT32(cg, 0x18);
                        if (AT32(cg, 0x18) != 0)
                            AT32(AT32(cg, 0x18), 0x1c) = AT32(cg, 0x1c);
                    }
                    AT32(cg, 0x18) = 0;
                    AT32(cg, 0x1c) = 0;
                }
            }
            AT8(e, 0x32) &= 0xfc;
            return left == 0;
        }
    }
    return 0;
}

// 10ba4210  MscDoInitIl: append the init-list records describing initializer leaf (esi) to *tail; returns the new tail
INITIL** __fastcall MscDoInitIl(TUPLE* leaf, int count, INITIL** tail, int size)
{
    unsigned short ty = (unsigned short)count;     // ax: type word of the stored value
    char k = T_KIND(leaf);
    INITIL* in;
    if (k == TK_ICONST) {
        in = InitFreeList != 0 ? InitFreeList : (INITIL*)getmem(4, INITIL_SIZE);     // new_init, inlined
        if (InitFreeList != 0) {
            InitFreeList = in->next;
            memset(in, 0, INITIL_SIZE);
        }
        in->kind = 1;
        *tail = in;
        INIT_CNT(in) = size;
        in->size16 = ty;
        in->type = iltype(T_TY(leaf));
        INIT_V0(in) = (unsigned)leaf->u.icon.value;
        INIT_V1(in) = (unsigned)(leaf->u.icon.value >> 32);
        return &in->sub;
    }
    if (k == TK_FCONST) {
        in = new_init(1);
        *tail = in;
        INIT_CNT(in) = size;
        in->size16 = ty;
        in->type = iltype(T_TY(leaf));
        if ((T_TY(leaf) & 0xfff) == 4)
            _FMrt_r4((REALT*)leaf->u.fcon.value, (float*)INIT_DATA(in));
        else
            _FMrt_r8((REALT*)leaf->u.fcon.value, (double*)INIT_DATA(in));
        return &in->sub;
    }
    if (k == TK_CODEADDR) {
        in = new_init(2);
        *tail = in;
        in->f0c = 0;
        AT8(in, 0x10) = (u8)ty;
        in->type = AT32(leaf->u.sym.u.sym, 0x28);
        return &in->sub;
    }
    if (k == TK_DATAADDR) {
        SYM* s = leaf->u.sym.u.sym;
        in = new_init(2);
        *tail = in;
        in->f0c = AT32(s, 0x24);
        AT8(in, 0x10) = (u8)ty;
        in->type = AT32(*(unsigned*)AT32(s, 8), 0x28);
        return &in->sub;
    }
    {
        SYM* s = (SYM*)**(unsigned**)&leaf->u.sym.u.sym;
        if ((AT32(s, 0x20) & 0x480) == 0) {
            in = new_init(1);
            *tail = in;
            INIT_CNT(in) = size;
            in->size16 = ty;
            INIT_V0(in) = (unsigned)getmem(4, 8);
            memset((void*)INIT_V0(in), 0, 0);
            in->type = 6;
            return &in->sub;
        } else {
            INITIL* src = ((INITIL*)AT32(s, 0x33))->sub;
            for (; src != 0; src = src->sub) {
                INITIL* c = new_init(src->kind);
                *tail = c;
                memcpy(c, src, INITIL_SIZE);
                if (Module != (void*)AT32(s, 8) && (c->kind == 2 || c->kind == 0x14) && c->type < DAT_10d0d118)
                    c->type = AT32(symlook(c->type, (MODULE*)AT32(s, 8)), 0x28);
                c->sub = 0;
                tail = &c->sub;
            }
        }
    }
    return tail;
}

// 10ba44d0  MscAvoidStoreForwardStalls: after a store of a narrow value, a wider reload of the same bytes stalls the
// store forwarder; rewrite such a load into a shift/mask of the stored register where the pieces fit.
// first draft: tracks the last store tuple per symbol (SYM +0x34) and patches loads that overlap more than one store
void __fastcall MscAvoidStoreForwardStalls(FUNC* f)
{
    SYMPOOL* pool;
    TUPLE* t;
    unsigned idx = 0;
    unsigned lastCall = 0;
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        SYM* s;
        for (s = (SYM*)&pool->slot[0]; s < (SYM*)pool->bump; s++)
            if (s->kind != SK_FREE)
                AT32(s, 0x34) = 0;
    }
    for (t = (TUPLE*)FIRSTBLK(f)->first; t != 0; t = T_NEXT(t)) {
        if ((T_IFLAGS(t) & 1) == 0) {
            if (T_KIND(t) == TK_PRAGMA) {
                TUPLE* l;
                for (l = (TUPLE*)AT32(t, 0x24); l != 0; l = (TUPLE*)AT32(l, 0))
                    AT32(AT32(l, 0x18), 0x34) = (unsigned)t;
            } else if (T_KIND(t) == TK_LABEL && (AT8(AT32(t, 0x24), 0x43) & 4) != 0) {
                MscAvoidBackArcStoreForwardStall(t, idx);
                lastCall = idx;
            }
            continue;
        }
        idx++;
        if (T_KIND(t) == TK_CALL)
            lastCall = idx;
        {
            TUPLE* d = T_DST(t);
            TUPLE* l;
            if (d != 0) {
                if (T_KIND(d) == TK_SYM) {
                    AT32(d->u.sym.u.sym, 0x34) = (unsigned)t;
                    AT32(d, 0x10) = idx;
                } else if (T_KIND(d) == TK_INDIR) {
                    SYM* base = (SYM*)ItfSimplePasIndex(AT32(d, 0x1c));
                    if (base != 0)
                        for (l = (TUPLE*)AT32(base, 8); l != 0; l = (TUPLE*)AT32(l, 0xc))
                            AT32(l, 0x34) = 0;
                }
            }
            for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
                SYM* s;
                TUPLE* st;
                unsigned sz;
                if (T_KIND(l) != TK_SYM || (T_TY(l) & 0xf000) == 0x5000 || (AT8(l, 0x14) & 0x40) != 0)
                    continue;
                s = l->u.sym.u.sym;
                // a store-forward hazard exists when a narrow store to s is followed by a wider/misaligned load
                st = (TUPLE*)AT32(s, 0x34);
                if (st != 0 && (T_IFLAGS(st) & 1) != 0) {
                    unsigned lastIdx = AT32(AT32(st, 0x2c), 0x10);
                    sz = T_TY(l) & 0xfff;
                    if (lastCall <= lastIdx && sz - 1 < 3 && (sz & (sz - 1)) == 0) {
                        // the load overlaps an earlier narrower store: reload through a shifted equivalent symbol
                        SYM* eq = SymMakeEquiv(s, T_TY(l) | 0x2000, sz, 0);
                        AT8(eq, 7) |= 4;
                        TupMakeSym(SymExtractOpcode[AT8(eq, 4)], T_TY(l), eq);
                        if (T_LINE(t) != 0) {
                            LineOffset = T_LINE(t);
                            LineNumber = f->baseLine + LineOffset;
                        }
                        TupMakeIntConst(0x1004, (long long)(sz * 8));
                        {
                            TUPLE* tmp = TupMakeTmpBinary(0x2b7, T_TY(l), T_SRC(t), 0, TupInsertBefore, t);
                            SYM* e2 = SymMakeEquiv(((TUPLE*)AT32(tmp, 0x2c))->u.sym.u.sym, T_TY(l), T_TY(l) & 0xfff, 0);
                            TUPLE* r = TupMakeReg(0x279, T_TY(l), e2, e2);
                            TupReplaceSrc(t, l, r);
                        }
                    }
                }
            }
        }
    }
}

// 10ba49c0  MscAvoidBackArcStoreForwardStall: for a loop-header label, seed the last-store records from the loop tail
void __fastcall MscAvoidBackArcStoreForwardStall(TUPLE* t, unsigned idx)
{
    BLOCK* loop;
    TUPLE* p;
    TUPLE* q;
    int n;
    while (T_KIND(t) != TK_BLOCK)
        t = T_PREV(t);
    loop = (BLOCK*)AT32(AT32(t, 0x20), 0x16c);
    if (loop == 0 || (AT8(loop, 0x4c) & 1) != 0)
        return;
    p = T_PREV((TUPLE*)((BLOCK*)AT32(loop, 0x18))->end);
    q = p;
    if ((T_IFLAGS(p) & 1) == 0)
        return;
    n = 0;
    do {
        if (T_KIND(q) == TK_CALL || ++n > 10)
            break;
        q = T_PREV(q);
    } while ((T_IFLAGS(q) & 1) != 0);
    if ((T_IFLAGS(q) & 1) == 0)
        q = T_NEXT(q);
    for (; q != p; q = T_NEXT(q)) {
        TUPLE* d = T_DST(q);
        if (d != 0) {
            if (T_KIND(d) == TK_SYM) {
                AT32(d->u.sym.u.sym, 0x34) = (unsigned)q;
                AT32(d, 0x10) = idx;
            } else if (T_KIND(d) == TK_INDIR) {
                SYM* base = (SYM*)ItfSimplePasIndex(AT32(d, 0x1c));
                if (base != 0) {
                    TUPLE* l;
                    for (l = (TUPLE*)AT32(base, 8); l != 0; l = (TUPLE*)AT32(l, 0xc))
                        AT32(l, 0x34) = 0;
                }
            }
        }
    }
}

// 10ba4a70  BtreeCreate (ebx = bits per leaf level, edi = bits per inner level)
BTREE* __fastcall BtreeCreate(int heap, unsigned innerBits, unsigned leafBits)
{
    BTREE* b = (BTREE*)getmem(9, sizeof(BTREE));   // every caller passes heap 9; the original holds the constant
    b->height = 1;
    b->innerSize = 1 << innerBits;
    b->count_hi = 0;
    b->innerBits = innerBits;
    b->leafBits = leafBits;
    b->leafSize = 1 << leafBits;
    b->heap = 9;
    b->root = (unsigned*)getmem(9, b->leafSize * 4 + 4);
    return b;
}

// 10ba4ad0  BtreeAdd (esi = tree): store value at key, growing the tree height as needed
void __fastcall BtreeAdd(unsigned key, int value, BTREE* b)
{
    unsigned* node;
    unsigned h, span, idx;
    int shift;
    if (key >= b->maxKey)
        b->maxKey = key + 1;
    h = b->height;
    shift = b->shift;
    node = b->root;
    span = h > 1 ? b->innerSize : b->leafSize;
    for (;;) {
        for (;;) {
            idx = (key - node[0]) >> shift;
            if (idx < span)
                break;
            {
                unsigned* nn = (unsigned*)getmem(b->heap, b->innerSize * 4 + 4);
                nn[0] = node[0];
                nn[1] = (unsigned)node;
                b->shift += h < 2 ? b->leafBits : b->innerBits;
                b->height++;
                shift = b->shift;
                h = b->height;
                b->root = nn;
                span = b->innerSize;
                node = nn;
            }
        }
        if (h < 2)
            break;
        {
            unsigned* child = (unsigned*)node[idx + 1];
            if (child == 0) {
                child = (unsigned*)getmem(b->heap, (h > 2 ? b->innerSize : b->leafSize) * 4 + 4);
                child[0] = (idx << shift) + node[0];
                node[idx + 1] = (unsigned)child;
            }
            h--;
            node = child;
            if (h > 1) {
                span = b->innerSize;
                shift -= b->innerBits;
            } else {
                span = b->leafSize;
                shift -= b->leafBits;
            }
        }
    }
    node[idx + 1] = value;
    b->count++;
}

// 10ba4bd0  BtreeFindHelp (eax = key, edi = tree): address of the leaf slot for key
int* __fastcall BtreeFindHelp(unsigned key, BTREE* b)
{
    int shift = b->shift;
    unsigned* node = b->root;
    unsigned h = b->height;
    while (h > 1) {
        h--;
        node = (unsigned*)node[((key - node[0]) >> shift) + 1];
        shift -= h < 2 ? b->leafBits : b->innerBits;
    }
    return (int*)(node + (key - node[0]) + 1);
}

// 10ba4c10  BtreeWalkHelp: call cb on every non-null slot below node
void __fastcall BtreeWalkHelp(BTREE* b, unsigned* node, int level, void (*cb)(void))
{
    unsigned n;
    if (level > 1) {
        for (n = b->innerSize; n > 0; n--) {
            node++;
            if (*node != 0)
                BtreeWalkHelp(b, (unsigned*)*node, level - 1, cb);
        }
    } else {
        for (n = b->leafSize; n > 0; n--) {
            node++;
            if (*node != 0)
                cb();
        }
    }
}

// 10ba4c80  BtreeForeach (edi = tree): iterator; reset != 0 rewinds, else returns the next non-null value (0 at the end)
int __fastcall BtreeForeach(unsigned reset, BTREE* b)
{
    unsigned level;
    if (reset != 0) {
        BTNODE* top = b->stack;
        if (top != 0) {
            BTNODE* last = top;
            while (last->next != 0)
                last = last->next;
            last->next = b->freeNodes;
            b->freeNodes = top;
            b->stack = 0;
        }
        {
            BTNODE* n = b->freeNodes != 0 ? b->freeNodes : (BTNODE*)getmem(b->heap, 0xc);
            if (n == b->freeNodes) {
                b->freeNodes = n->next;
                memset(n, 0, 0xc);
            }
            n->node = b->root;
            n->next = 0;
            b->stack = n;
            b->level = b->height;
        }
        return 0;
    }
    level = b->level;
    for (;;) {
        BTNODE* top = b->stack;
        unsigned i = top->pos;
        unsigned limit = level < 2 ? b->leafSize : b->innerSize;
        if (i < limit) {
            unsigned* p = top->node + 1 + i;
            if (level < 2) {
                while (i < limit) {
                    int v = *p++;
                    i++;
                    if (v != 0) {
                        b->level = 1;
                        top->pos = i;
                        return v;
                    }
                }
            } else {
                for (; i < limit; i++, p++) {
                    if (*p != 0) {
                        BTNODE* n = b->freeNodes != 0 ? b->freeNodes : (BTNODE*)getmem(b->heap, 0xc);
                        if (n == b->freeNodes) {
                            b->freeNodes = n->next;
                            memset(n, 0, 0xc);
                        }
                        level--;
                        n->node = (unsigned*)*p;
                        n->next = b->stack;
                        b->stack = n;
                        break;
                    }
                }
            }
        }
        if (i == limit) {
            BTNODE* n = b->stack;
            b->stack = n->next;
            n->next = b->freeNodes;
            b->freeNodes = n;
            if (b->stack == 0) {
                b->level = 0;
                return 0;
            }
            level++;
            b->stack->pos++;
        }
    }
}

// 10ba4e10  SsrTreeFindTreeInTree (eax = tree a, ecx = tree b): 1 when every sym of b is in a
int __fastcall SsrTreeFindTreeInTree(SSRTREE* a, SSRTREE* b)
{
    SBV* va = SbvCreateInl(7);
    SBV* vb = SbvCreateInl(7);
    SSRTREE* c;
    int r;
    if (a != 0) {
        if (a->bv != 0)
            SbvOr(a->bv, va);
        for (c = a->children; c != 0; c = c->next)
            SsrTreePopulateBvSyms(c->tree, va);
    }
    if (b != 0) {
        if (b->bv != 0)
            SbvOr(b->bv, vb);
        for (c = b->children; c != 0; c = c->next)
            SsrTreePopulateBvSyms(c->tree, vb);
    }
    r = SbvIsSubset(vb, va);
    SbvFreeHInl(va);
    SbvFreeHInl(vb);
    return r;
}

// 10ba4f20  SsrTreeFindAddTreeInTreeBv (eax = tree, edi = bv): 1 if tree's syms are already in bv, else add them
int __fastcall SsrTreeFindAddTreeInTreeBv(SSRTREE* tree, SBV* bv)
{
    SBV* v = SbvCreateInl(7);
    int r;
    if (tree != 0) {
        SSRTREE* c;
        if (tree->bv != 0)
            SbvOr(tree->bv, v);
        for (c = tree->children; c != 0; c = c->next)
            SsrTreePopulateBvSyms(c->tree, v);
    }
    r = SbvIsSubset(bv, v);
    if (r == 0)
        SbvOr(v, bv);
    SbvFreeHInl(v);
    return r;
}

// 10ba4fc0  SsrTreeAddTreeToTree (edi = tree to add, eax = bv of syms already known, ecx = root)
void* __fastcall SsrTreeAddTreeToTree(void* dst, SBV* known, void* src, int pool)
{
    SSRTREE* root = (SSRTREE*)dst;
    SSRTREE* add = (SSRTREE*)src;
    SSRTREE* n;
    if (add == 0)
        return root;
    if (root == 0) {
        root = (SSRTREE*)getmem(4, 8);
        if (known != 0)
            SsrTreePopulateBvSyms(add, (SBV*)known);
    } else {
        int found = known == 0 ? SsrTreeFindTreeInTree(root, add) : SsrTreeFindAddTreeInTreeBv(add, known);
        if (found != 0)
            return root;
    }
    n = (SSRTREE*)getmem(4, 8);
    n->next = root->children;
    root->children = n;
    n->tree = add;
    return root;
}

// 10ba5020  SsrTreeAddSymToTree (eax = tree, ebx = sym, param = optional bv to also set)
void* __fastcall SsrTreeAddSymToTree(void* t_, SBV* alsoBv, SSR* ssr, int pool)
{
    SSRTREE* tree = (SSRTREE*)t_;
    SYM* sym = (SYM*)ssr;
    if (tree == 0)
        tree = (SSRTREE*)getmem(4, 8);
    else if (SsrTreeFindSymInTree(tree, sym) != 0)
        return tree;
    if (tree->bv == 0)
        tree->bv = SbvCreateInl(4);
    SbvSetBitGInl(AT32(sym, 0x28), tree->bv);
    if (alsoBv != 0)
        SbvSetBitGInl(AT32(sym, 0x28), alsoBv);
    return tree;
}

// 10ba50e0  SsrTreeFindSymInTree
int __fastcall SsrTreeFindSymInTree(SSRTREE* tree, SYM* sym)
{
    SSRTREE* c;
    if (tree == 0)
        return 0;
    if (tree->bv != 0 && SbvTestBit(tree->bv, AT32(sym, 0x28)) != 0)
        return 1;
    for (c = tree->children; c != 0; c = c->next)
        if (SsrTreeFindSymInTree(c->tree, sym) != 0)
            return 1;
    return 0;
}

// 10ba5130  SsrTreeCardinality (eax = tree)
int __fastcall SsrTreeCardinality(SSRTREE* tree)
{
    SBV* v;
    int n;
    if (tree == 0)
        return 0;
    v = SbvCreateInl(7);
    SsrTreePopulateBvSyms(tree, v);
    n = SbvCount(v);
    SbvFreeHInl(v);
    return n;
}

// 10ba51a0  SsrTreePopulateBvSyms: OR every bit vector in the tree into bv
__declspec(noinline) void __fastcall SsrTreePopulateBvSyms(SSRTREE* tree, SBV* bv)
{
    SSRTREE* c;
    if (tree == 0)
        return;
    if (tree->bv != 0)
        SbvOr(tree->bv, bv);
    for (c = tree->children; c != 0; c = c->next)
        SsrTreePopulateBvSyms(c->tree, bv);
}

// 10ba51e0  SsrTreeCompressTree (esi = tree): collapse a single-child / small tree into its bit vector
void* __fastcall SsrTreeCompressTree(void* t_, SBV* bv0, int pool)
{
    SBV** listHead = (SBV**)bv0;
    SSRTREE* tree = (SSRTREE*)t_;
    SSRTREE* c;
    SBV* bv;
    unsigned depth;
    SBV* n;
    if (tree == 0)
        return 0;
    c = tree->children;
    if (c == 0)
        return tree;
    bv = tree->bv;
    if ((bv == 0 || SbvCount(bv) == 0) && c->next == 0)
        return c->tree;
    depth = 0;
    for (n = *listHead; n != 0; n = (SBV*)AT32(n, 0xc))
        depth++;
    if (depth > 2)
        return tree;
    if (bv == 0)
        tree->bv = SbvCreate(4);
    SbvCopy(bv0, tree->bv);
    tree->children = 0;
    return tree;
}

// 10ba5260  MscFixGotoLinenumber: a goto with the same line as its successor instruction gets the previous line
void __fastcall MscFixGotoLinenumber(FUNC* f)
{
    TUPLE* t;
    if ((AT32(Module, 0x44c) & 0x2000) == 0 && (AT32(Module, 0x44c) & 1) == 0)
        return;
    for (t = (TUPLE*)((BLOCK*)f->fg->g.last)->end; t != 0; t = T_PREV(t)) {
        unsigned op = T_OP(t);
        if (T_KIND(t) == TK_BRANCH && AT32(t, 0x30) == 0 && op != 0x2c6 &&
            (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409)) {
            TUPLE* nx;
            for (nx = T_NEXT(t); nx != 0; nx = T_NEXT(nx)) {
                if ((T_IFLAGS(nx) & 1) != 0) {
                    if (T_LINE(t) == T_LINE(nx) && T_LINE(t) != 0)
                        T_LINE(t) = TupFindPrevLineOffset(t);
                    break;
                }
            }
        }
    }
}

// 10ba5310  MscStoreMnUnmRatio: accumulate the managed / total function counts into the ratio file
void __fastcall MscStoreMnUnmRatio(void)
{
    FILE* fp = 0;
    if (MnUnmRatioFileName == 0)
        return;
    if (_wfopen_s(&fp, (wchar_t*)MnUnmRatioFileName, L"r+") == 0) {
        unsigned long long total = 0, managed = 0;
        fscanf_s(fp, "total %I64d managed %I64d", &total, &managed);
        totalNumberOfFunc += total;
        totalNumberOfMnFunc += managed;
        rewind(fp);
    } else if (_wfopen_s(&fp, (wchar_t*)MnUnmRatioFileName, L"w") != 0) {
        fprintf(stderr, "Cannot open managed-unmanaged ratio file\n");
        return;
    }
    fprintf(fp, "total %I64d managed %I64d", totalNumberOfFunc, totalNumberOfMnFunc);
    fclose(fp);
}

// 10ba5420  MscUpdateMnUnmRatio (eax = FUNC)
void __fastcall MscUpdateMnUnmRatio(FUNC* f)
{
    if ((AT32(f, 0xac) & 0x2000) == 0 && ((AT8(Module, 0x454) & 0x80) == 0 || (AT8(f->entry, 0x39) & 1) == 0)) {
        totalNumberOfFunc++;
        if (Wvm_flag != 0)
            totalNumberOfMnFunc++;
    }
}
