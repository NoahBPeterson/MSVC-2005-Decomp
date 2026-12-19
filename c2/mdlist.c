// c2.dll mdlist.obj (F:\SP\vctools\compiler\utc\src\P2\x86\mdlist.c): the x86 assembly-listing writer (/FA): the
// module header and trailer (TITLE / .686P / include listing.inc / .model flat / INCLUDELIB ... END), segment
// SEGMENT / ENDS lines, PROC / ENDP with the sorted "name = offset" local equates, and the instruction text
// (mnemonic with its size suffix, operands in MASM syntax: `dword ptr [ebp-4]`, `OFFSET sym`, `$+n`, ...). Output
// goes through list.obj's LiPrint with the column bookkeeping `colCur += LiPrint(...)`. The routines are reached
// through LiMdNativeFuncTable (list.c). FIRST DRAFT: written from Ghidra's output and the disassembly; byte
// matching not attempted. Status per function in mdlist.md. Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4703 4146 4020 4028 4029 4098 4113 4054 4055 4056 4306 4996 4715 4313 4100 4003 4005 4142 4214 4057 4127)
#define ICE_FILE C2_SRCDIR L"x86\\mdlist.c"

// ---- raw field access for SSR / SYM / tuple fields il.h does not name yet (-> il.h) ----
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATI(p, o)   (*(int*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define TSRC(t)     ((TUPLE*)ATP(t, 0x28))            // instruction first source operand
#define TDST(t)     ((TUPLE*)ATP(t, 0x2c))            // instruction destination
#define SSR_SEG(s)  ((SSR*)ATP(s, 0x0c))              // SSR +0x0c: its segment
#define SSR_CLS(s)  AT8(s, 0x30)                      // SSR +0x30: class (1 data, 4 function, ...)
#define SSR_FL31(s) AT8(s, 0x31)
#define SYM_OFFSET(s) ATI(s, 0x24)                    // SYM +0x24 frame offset
#define SYM_BASE(s)   ((SYM*)ATP(s, 0x08))            // SYM +0x08 equivalence-class root
#define SYM_REGNO(s)  ATI(s, 0x1c)                    // SYM +0x1c register number / key
#define SYM_KIND(s)   AT8(s, 0x04)
#define REGSYM_TY(n)  AT16(RegSym, (n) * 0x60 + 0x10) // &RegSym[n].ty
#define OPCODE_NOPERANDS(op) ((signed char)Opcode_oprnum[op])

// ---- prototypes of this module (-> c2.h) ----

#define NL() do { colCur = 0; LiPrint(szNewline); } while (0)
#define PR(...) (colCur += LiPrint(__VA_ARGS__))

// 10c4fc70: the listing's first lines and the INCLUDELIB lines
void __fastcall MdModuleBegin(unsigned short* name)
{
    char* lib;
    LiPrintW(L"\tTITLE\t%s\n\t.686P\n\t.XMM", name);
    NL();
    LiPrint("\tinclude listing.inc");
    NL();
    LiPrint("\t.model\tflat");
    NL();
    NL();
    lib = default_lib();
    if (lib)
        LiPrint("INCLUDELIB %s\n", lib);
    if (AnsiFlg == 0)
        LiPrint("INCLUDELIB OLDNAMES\n");
    NL();
    symSegCur = 0;
}

// 10c4fd20: the segment's name as MASM wants it: ".text" is "_TEXT", the leading dot of any other is dropped
char* __fastcall MdGetSegName(SSR* seg)
{
    char* n = list_segnamestring(seg);
    if (strcmp(n, ".text") == 0)
        return "_TEXT";
    if (*n == '.')
        return n + 1;
    return n;
}

// 10c4fd50: close the current segment and print END
void __fastcall MdModuleEnd(void)
{
    SSR* seg = symSegCur;
    if (seg == 0 || seg->module == Module)
        seg = LiFuncTable->SegEnd(seg);
    symSegCur = seg;
    LiPrint("END");
    NL();
}

// 10c4fda0: before a function: switch to its segment, collect and print the "name = offset" equates for its
// locals and temporaries, then the "name PROC" line (with the demangled name as a comment and COMDAT)
void __fastcall LiMdFuncBegin(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    SSR* seg = SSR_SEG(e);
    int first = 1;
    TUPLE* t;
    void* chunk;

    if (seg == 0)
        seg = symSegCur;
    else if (seg->module == Module)
        seg = LiFuncTable->SegDef(seg, 0);
    symSegCur = seg;
    // the entry tuple's parameter list: mark the register parameters in their SYMs
    t = (TUPLE*)ATP(f->fg, 0);                              // first block
    t = *(TUPLE**)((char*)ATP(t, 0x1c));
    while (t && K(t) != 0x18)
        t = NEXT(t);
    for (t = (TUPLE*)ATP(t, 0x24); t; t = NEXT(t)) {
        unsigned char* p = &AT8(SYM_BASE((SYM*)ATP(t, 0x18)), 5);
        *p ^= ((K(t) != 1) << 5 ^ *p) & 0x20;
    }
    MdLocalList = 0;
    for (chunk = ATP(BESymTab, 0x10); chunk; chunk = ATP(chunk, 0)) {
        char* p;
        for (p = (char*)chunk + 0xc; p < (char*)ATP(chunk, 4); p += 0x60)
            if (AT8(p, 4) != 0x10)
                MdPrintLocal((SYM*)p);
    }
    MdPrintLocals();
    PR("%s", list_namestring((SSR*)e));
    LiSetColumn(8);
    PR("PROC");
    if (e->name[0] == '?')
        first = LiUndnameComment(1, (SSR*)e);
    if (e->flags & 0x20) {                                   // COMDAT
        if (first) {
            LiSetColumn(0x38);
            PR("%c", CommentChar);
            PR(" ");
        } else {
            PR(", ");
        }
        LiPrint("COMDAT");
    }
    NL();
}

// 10c4ff30: "name ENDP"
void __fastcall MdFuncEnd(FUNC* f)
{
    SSR* e = (SSR*)f->entry;
    if (e)
        PR("%s", list_namestring(e));
    LiSetColumn(8);
    PR("ENDP");
    if (e->name[0] == '?')
        LiUndnameComment(1, e);
    NL();
}

// 10c4ffa0: one instruction: mnemonic and its operands (destination first when the opcode says so)
int __fastcall MdPrintInstr(TUPLE* t, char* unused)
{
    int n;
    TUPLE* l;
    LiSetColumn(8);
    if (MdPrintSpecial(t))
        return 1;
    MdPrintOpcode(t);
    n = OPCODE_NOPERANDS(OPC(t));
    if (n > 0) {
        l = (Opcode_dope[OPC(t)] & 0x800) ? TDST(t) : TSRC(t);
        MdPrintOperand(l, l->u.h.type & 0xfff, t);
        if (n > 1) {
            PR(", ");
            l = (l == TDST(t)) ? TSRC(t) : NEXT(l);
            MdPrintOperand(l, l->u.h.type & 0xfff, t);
            for (n -= 2; n != 0; n--) {
                PR(", ");
                l = NEXT(l);
                MdPrintOperand(l, l->u.h.type & 0xfff, t);
            }
        }
    }
    return 1;
}

// 10c50080: insert a local variable / temporary SYM into the list MdPrintLocals prints, sorted by frame offset
void __fastcall MdPrintLocal(SYM* s)
{
    SYM* cur;
    SYM* prev = 0;
    int listed;
    if (SYM_BASE(s) != s)
        return;
    if (SYM_KIND(s) != 3 && SYM_KIND(s) != 4 && SYM_KIND(s) != 5 && SYM_KIND(s) != 6)
        return;
    if (SYM_KIND(s) != 5 && *(SSR**)s != 0)
        listed = AT8(*(SSR**)s, 0x32) & 4;                  // the SSR is listed here
    else
        listed = AT8(s, 5) & 0x20;
    if (!listed)
        return;
    cur = MdLocalList;
    if (cur) {
        for (;;) {
            if (SYM_OFFSET(s) <= SYM_OFFSET(cur))
                break;
            prev = cur;
            cur = (SYM*)ATP(cur, 0x28);
            if (cur == 0)
                break;
        }
    }
    ATP(s, 0x28) = cur;
    if (prev) {
        ATP(prev, 0x28) = s;
        return;
    }
    MdLocalList = s;
}

// 10c500f0: the sorted equates: "tv%d = %ld ; size = %ld" for temporaries, "name = %ld ; size = %ld" otherwise
void __fastcall MdPrintLocals(void)
{
    SYM* s;
    for (s = MdLocalList; s; s = (SYM*)ATP(s, 0x28)) {
        int size;
        if (SYM_KIND(s) == 3) {
            PR("tv%d = %ld", ATI(s, 0x1c), ATI(s, 0x24));
            LiSetColumn(0x20);
            PR("%c", CommentChar);
            PR(" ");
            size = ATI(s, 0x20);
        } else {
            SSR* ssr = *(SSR**)s;
            PR("%s = %ld", list_namestring((SSR*)ATP(ssr, 0x18)), ATI(s, 0x24));
            LiSetColumn(0x20);
            PR("%c", CommentChar);
            PR(" ");
            size = ATI(ssr, 0x1c);
        }
        LiPrint("size = %ld", size);
        NL();
    }
}

// 10c501f0: MASM data directive for an element size
char* __fastcall MdGetSymStorageSz(int size)
{
    switch (size) {
    case 1:  return "DB";
    case 2:  return "DW";
    case 4:  return "DD";
    case 6:  return "DF";
    case 8:  return "DQ";
    case 10: return "DT";
    default:
        Nerrors++;
        fatal(1, ICE_FILE, 0x173);
    }
}

// 10c50270: instructions with their own operand layout; returns 1 when printed here, 0 for the generic path
unsigned char __fastcall MdPrintSpecial(TUPLE* t)
{
    TUPLE* dst = TDST(t);
    TUPLE* src = TSRC(t);
    TUPLE* src2 = 0;
    int dstreg = 0;
    unsigned op;
    if (dst && K(dst) == 1)
        dstreg = SYM_REGNO(ATP(dst, 0x1c));
    if (src)
        src2 = NEXT(src);
    op = OPC(t);
    if (op > 0x1a5) {
        if (op == 0x1c6 || op == 0x1c8) {
            MdPrintOpcode(t);
            PR("SHORT ");
            MdPrintOperand(src, 4, t);
            return 1;
        }
        goto generic;
    }
    if (op == 0x1a5) {
        MdPrintOpcode(t);
        MdPrintOperand(dst, dst->u.h.type & 0xfff, t);
        return 1;
    }
    switch (op) {
    case 0xa9:
        MdPrintOpcode(t);
        PR("%d", AT8(t, 0x1c));
        return 1;
    case 0x21:
        return 0;
    case 0xca: case 0xcb:
        MdPrintOpcode(t);
        MdPrintOperand(src, src->u.h.type & 0xfff, t);
        PR(", ");
        MdPrintOperand(src2, src2->u.h.type & 0xfff, t);
        PR(", ");
        MdPrintOperand(NEXT(src2), NEXT(src2)->u.h.type & 0xfff, t);
        return 1;
    case 0x56: case 0x60:
        MdPrintOpcode(t);
        MdPrintOperand(src, src->u.h.type & 0xfff, t);
        return 1;
    case 0x52: case 0x53: case 0x5c: case 0x5d: case 0xd1: case 0xd2:
    case 0x107: case 0x108: case 0x109: case 0x10a:
        MdPrintOpcode(t);
        MdPrintOperand(src2, src2->u.h.type & 0xfff, t);
        return 1;
    case 0xa3:
        MdPrintOpcode(t);
        PR("%s, ", RegName[dstreg]);
        MdPrintOperand(src, src->u.h.type & 0xfff, t);
        PR(", ");
        MdPrintOperand(src2, src2->u.h.type & 0xfff, t);
        return 1;
    case 0x5a: case 0x5b: case 0x62: case 0x63:
        break;
    default:
        goto generic;
    }
    MdPrintOpcode(t);
    MdPrintOperand(dst, dst->u.h.type & 0xfff, t);
    return 1;
generic:
    if ((Opcode_dope[op] & 1) == 0)
        return 0;
    if (OPCODE_NOPERANDS(op) != 2)
        return 0;
    if (OPC(src2) == 0x279)
        return 0;
    MdPrintOpcode(t);
    MdPrintOperand(src2, src2->u.h.type & 0xfff, t);
    return 1;
}

// 10c505b0: the mnemonic (conditional jumps: "j" + condition; size-suffixed opcodes get b/w/d/q), then
// padding to column 8 past its start
void __fastcall MdPrintOpcode(TUPLE* t)
{
    unsigned op = OPC(t);
    char* suffix = 0;
    char* name;
    int start;
    if (op < 0x1bf) {
        switch (op) {
        case 0xf:
            suffix = CondCodeName[t->u.h.type & 0xf];
            name = "j";
            break;
        case 0x35: case 0x36: case 0x37: case 0x38: case 0x39: case 0x3a: case 0x3b:
            suffix = MdGetOpcodeSuffix(t->u.h.type & 0xfff);
            name = (char*)Opcode_name[op];
            break;
        case 0xa3: case 0xc1:
            name = "imul";
            break;
        case 0xa5: case 0xaa: case 0xab: case 0xac: case 0xad:
            if ((t->u.h.type & 0xfff) == 4)
                suffix = "d";
            name = (char*)Opcode_name[op];
            break;
        case 0x21: case 0xb6:
            name = (char*)Opcode_name[op];
            break;
        case 0xa9:
            name = "npad";
            break;
        case 0xbb:
            name = MdGetSymStorageSz(t->u.h.type & 0xfff);
            break;
        case 0xc3:
            name = "movzx";
            break;
        case 0xc5:
            name = "movsx";
            break;
        case 0xd0:
            name = "mov";
            break;
        default:
            name = (char*)Opcode_name[op];
            break;
        }
    } else if (op <= 0x1c5) {
        suffix = MdGetOpcodeSuffix(t->u.h.type & 0xfff);
        name = (char*)Opcode_name[op];
    } else if (op != 0x1c6) {
        name = (char*)Opcode_name[op];
    } else {
        suffix = CondCodeName[t->u.h.type & 0xf];
        name = "j";
    }
    start = colCur;
    PR("%s", name);
    if (suffix)
        PR("%s", suffix);
    op = OPC(t);
    if (OPCODE_NOPERANDS(op) > 0 || (Opcode_dope[op] & 0x100) || op == 0xa9) {
        int pad = 8 - (colCur - start);
        if (pad <= 0)
            PR(" ");
        else
            LiIndent(pad);
    }
}

// 10c507f0: "BYTE PTR " / "DWORD PTR " and the segment override for a memory operand
void __fastcall MdPrintPrefix(TUPLE* l, TUPLE* instr, int size)
{
    unsigned char seg;
    switch (OPC(l)) {
    case 0x27a: case 0x27c: case 0x27d: case 0x27e: case 0x27f: case 0x282:
        break;
    case 0x27b:
        if (K(l) != 2)
            return;
        break;
    default:
        return;
    }
    {
        unsigned ty = iltype(l->u.h.type);
        char* sz = ((unsigned)(size - 1) <= 0xf) ? LiSizeToMasmSz(ty, size - 1) : 0;
        PR("%s PTR ", sz);
    }
    seg = AT8(l, 0x15) & 7;
    if (seg)
        PR("%s:", RegName[(unsigned short)(seg + 0x18)]);
}

// 10c50890: one operand, by its leaf opcode (0x275 .. 0x284)
void __fastcall MdPrintOperand(TUPLE* l, int size, TUPLE* instr)
{
    int disp;
    int sc;
    MdPrintPrefix(l, instr, size);
    // case bodies in the order of the original's jump table at 0x10c50cd8 (0x275..0x284)
    switch (OPC(l)) {
    case 0x279: {                                   // register
        SYM* r = (SYM*)ATP(l, 0x1c);
        int n = SYM_REGNO(r);
        unsigned ty = REGSYM_TY(n) >> 12;
        if (ty == 0xd || ty == 0xe || ty == 0xf)
            n = SYM_REGNO(SYM_BASE(r));
        PR(RegName[n]);
        return;
    }
    case 0x275:                                     // integer constant
        PR("%ld", ATI(l, 0x18));
        return;
    case 0x276:                                     // constant held in an SSR
        PR("%ld", ATI(ATP(l, 0x18), 0x24));
        return;
    case 0x281:                                     // SEG sym+disp
        PR("SEG ");
        LiPrintBeSym((SYM*)ATP(l, 0x24));
        MdPrintOffset(ATI(l, 0x28), 0);
        return;
    case 0x282:                                     // [absolute] / sym+disp
        if (ATP(l, 0x24) == 0) {
            if ((AT8(l, 0x15) & 7) == 0)
                PR("ds:");
            PR("%ld", ATI(l, 0x28));
            return;
        }
        LiPrintBeSym((SYM*)ATP(l, 0x24));
        MdPrintOffset(ATI(l, 0x28), 0);
        return;
    case 0x27b:                                     // offset of a symbol
        if (K(l) != 2)
            PR("OFFSET ");
        LiPrintBeSym((SYM*)ATP(l, 0x18));
        MdPrintOffset(SYM_OFFSET(ATP(l, 0x18)) - SYM_OFFSET(SYM_BASE((SYM*)ATP(l, 0x18))), 0);
        return;
    case 0x280:                                     // OFFSET sym+disp, or $+disp
        PR("OFFSET ");
        if (ATP(l, 0x24)) {
            LiPrintBeSym((SYM*)ATP(l, 0x24));
            MdPrintOffset(ATI(l, 0x28), 0);
        } else {
            PR("$");
            MdPrintOffset(ATI(l, 0x28), 0);
        }
        return;
    case 0x283:                                     // code address: OFFSET unless it is a call / jump target
        if (SSR_CLS(ATP(l, 0x18)) == 4 && K(instr) != 0xf && K(instr) != 0x12)
            PR("OFFSET ");
        /* fall through */
    case 0x284:
        if (ATP(l, 0x18))
            PR("%s", list_namestring((SSR*)ATP(l, 0x18)));
        return;
    case 0x27d: case 0x27f:                         // [sym + base + index*scale] / [sym + index*scale]
        LiPrintBeSym((SYM*)ATP(l, 0x24));
        PR("[");
        if (OPC(l) == 0x27d) {
            PR("%s", RegName[SYM_REGNO((SYM*)ATP(ATP(l, 0x2c), 0x1c))]);
            PR("+%s", RegName[SYM_REGNO((SYM*)ATP(ATP(l, 0x30), 0x1c))]);
        } else {
            PR("%s", RegName[SYM_REGNO((SYM*)ATP(ATP(l, 0x30), 0x1c))]);
        }
        sc = AT8(l, 0x14) & 0xf;
        if (sc)
            PR("*%d", 1 << sc);
        disp = ATI(l, 0x28);
        break;
    case 0x27c:                                     // [sym + base + disp]
        LiPrintBeSym((SYM*)ATP(l, 0x24));
        PR("[%s", RegName[SYM_REGNO((SYM*)ATP(ATP(l, 0x2c), 0x1c))]);
        disp = ATI(l, 0x28);
        break;
    case 0x27e: {                                   // [sym + frame reg + index*scale + disp]
        SYM* s = (SYM*)ATP(l, 0x24);
        LiPrintBeSym(s);
        PR("[");
        PR("%s", RegName[SYM_REGNO((SYM*)ATP(Function, SYM_KIND(s) == 5 ? 0x60 : 0x64))]);
        PR("+%s", RegName[SYM_REGNO((SYM*)ATP(ATP(l, 0x30), 0x1c))]);
        disp = ATI(l, 0x28) - ATI(l, 0x10);
        sc = AT8(l, 0x14) & 0xf;
        if (sc)
            PR("*%d", 1 << sc);
        break;
    }
    case 0x27a: {                                   // frame slot: sym[ebp+off]
        SYM* s = (SYM*)ATP(l, 0x18);
        LiPrintBeSym(s);
        PR("[");
        PR("%s", RegName[SYM_REGNO((SYM*)ATP(Function, SYM_KIND(s) == 5 ? 0x60 : 0x64))]);
        MdPrintOffset(SYM_OFFSET(s) - SYM_OFFSET(SYM_BASE(s)) - ATI(l, 0x10), 0);
        PR("]");
        return;
    }
    default:
        __assume(0);
    }
    // the common tail of the memory forms: fold the symbol's offset into the displacement, print it, close the bracket
    if (ATP(l, 0x24))
        disp += SYM_OFFSET(ATP(l, 0x24)) - SYM_OFFSET(SYM_BASE((SYM*)ATP(l, 0x24)));
    if (disp)
        PR("%-+ld", disp);
    PR("]");
}

// 10c50d20: instruction size suffix
char* __fastcall MdGetOpcodeSuffix(int size)
{
    switch (size) {
    case 1: return "b";
    case 2: return "w";
    case 4: return "d";
    case 8: return "q";
    default:
        Nerrors++;
        fatal(1, ICE_FILE, 0x2f1);
    }
}

// 10c50d80: a signed offset ("+8", "-4"), nothing for 0
void __fastcall MdPrintOffset(long off, int unused)
{
    if (off != 0)
        PR("%-+ld", off);
}

// 10c50da0: the comment after an instruction: the byte count (/FAc) and the demangled names of the symbols it names,
// large constants in hex
void __fastcall MdPrintComment(TUPLE* t, char* unused, int n)
{
    TUPLE* l = 0;
    int first = 1;
    int i;
    int count;
    if ((Module->flags44c & 8) && n > 0) {
        first = LiNextComment(0);
        PR("bytes=%d", n);
    }
    count = OPCODE_NOPERANDS(OPC(t));
    for (i = 0; i < count; i++) {
        SSR* ssr = 0;
        if (l == 0)
            l = (Opcode_dope[OPC(t)] & 0x800) ? TDST(t) : TSRC(t);
        else if (l == TDST(t))
            l = TSRC(t);
        else
            l = NEXT(l);
        switch (OPC(l)) {
        case 0x275: {
            int v = ATI(l, 0x18);
            if (v > 9 || v < -1) {
                if (first)
                    first = LiNextComment(0);
                else {
                    PR(", ");
                    first = 0;
                }
                PR("%.8lxH", v);
            }
            break;
        }
        case 0x27b:
            ssr = *(SSR**)ATP(l, 0x18);
            break;
        case 0x280:
            ssr = *(SSR**)ATP(l, 0x24);
            break;
        case 0x283: case 0x284:
            ssr = (SSR*)ATP(l, 0x18);
            break;
        default:
            break;
        }
        if (ssr && (SSR_CLS(ssr) == 4 || SSR_CLS(ssr) == 1) && SSR_FL31(ssr) == 0 && ssr->name[0] == '?')
            first = LiUndnameComment(first, ssr);
    }
}

// 10c50f00: "name SEGMENT [align para 'class']"
void __fastcall LiMdX86PrintSegDefHelper(SSR* seg, char* attr, int flag)
{
    char* name = list_segnamestring(seg);
    if (memcmp(name, ".text", 6) == 0)
        name = "_TEXT";
    else if (*name == '.')
        name++;
    PR("%s\tSEGMENT", name);
    if (flag) {
        unsigned char cls = AT8(seg, 0x4d);
        unsigned minAlign = (cls == 0x13 || cls == 0x14) ? 0 : 4;
        unsigned align = AT32(seg, 0x43);
        char* a;
        if (align < minAlign)
            align = minAlign;
        if (align == 1)
            a = "BYTE";
        else if (align == 2)
            a = "WORD";
        else if (align == 4)
            a = "DWORD";
        else
            a = "PARA";
        PR("\t%s%s '%s'", a, attr, (char*)ATP(seg, 0x3b));
    }
}

// 10c50fd0: "name ENDS"
SSR* __fastcall LiMdX86PrintSegEnd(SSR* seg)
{
    if (seg) {
        char* name = list_segnamestring(seg);
        if (memcmp(name, ".text", 6) == 0)
            name = "_TEXT";
        else if (*name == '.')
            name++;
        LiPrint("%s\tENDS", name);
        NL();
    }
    return 0;
}
