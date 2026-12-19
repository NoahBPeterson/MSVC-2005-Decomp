// c2.dll codew.obj (F:\SP\vctools\compiler\utc\src\p2\wvm\codew.c): the "WVM" code writer: encodes managed-native
// (/clr, Wvm_flag) instructions from tuples into the byte buffer, writes the function header and the exception
// information table (EIT) records, and shortens opcodes whose immediate fits in a byte.
// Functions in original address order; status in codew.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly. WvmDecode's jump table (24 classes) is decoded from
// the table at 0x10c7470c; the per-opcode tables are the bytes at 0x10d06844 / 0x10d07d79 / 0x10d087d3.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4306 4702 4189 4101 4018)

#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\p2\\wvm\\codew.c"

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

// the code address of a label tuple (kind 0x1b: its label's address) or of a symbol operand
#define TUPADDR(t) ((t)->u.h.kind == 0x1b ? AT(AT(t, 0x24, void*), 0x18, int) : AT(AT(t, 0x18, void*), 0x18, int))
#define EMIT4(v) do { unsigned _v = (unsigned)(v); obj_mbyteTarget(&_v, 4); } while (0)

// 10c74420
int __fastcall WvmDecode(TUPLE* t, char* buf, long base, int fixup)
{
    int op = t->u.h.opcode;
    TUPLE* src = t->u.instr.src;
    int len;
    int cls;
    char* p = buf;

    if (op == 0x41b || op == 0x41c)
        return 0;
    cls = WvmOpClass[op];
    if (cls != 0x14 && cls != 0x16) {
        volatile short w = AT(WvmOpBytes[op], 0, short);
        len = AT(&w, 0, volatile unsigned char);
        if (len == 2)
            *p++ = AT(&w, 1, volatile unsigned char);
        *p++ = WvmOpBytes[op][2];
    } else
        len = 0;
    switch (cls) {
    case 1:                     // no operand
        return len;
    case 2:                     // imm8
        *p = (char)AT(src, 0x18, int);
        return len + 1;
    case 3:                     // imm16
        *(short*)p = (short)AT(src, 0x18, int);
        return len + 2;
    case 4:
    case 19:                    // imm32 or a symbol address with a fixup
        if ((Module->flags454 & 0x40) == 0 && src->u.h.kind == 4) {
            if (fixup != 0)
                WvmCoGenCallFixup(t, len);
            *(int*)p = 0;
            return len + 4;
        }
        if (src->u.h.kind != 7) {
            SYM* s;
            if (fixup != 0)
                WvmCoApplyFixup(src, len);
            s = AT(src, 0x18, SYM*);
            *(int*)p = s->offset - s->base->offset;
            return len + 4;
        }
        *(int*)p = AT(src, 0x18, int);
        return len + 4;
    case 5:                     // imm64
        *(int*)p = AT(src, 0x18, int);
        *(int*)(p + 4) = AT(src, 0x1c, int);
        return len + 8;
    case 6:                     // symbol offset, byte
        *p = (char)AT(AT(src, 0x18, SYM*), 0x24, int);
        return len + 1;
    case 7:                     // symbol offset, word
        *(short*)p = (short)AT(AT(src, 0x18, SYM*), 0x24, int);
        return len + 2;
    case 8: {                   // symbol offset, byte (checked)
        SYM* s = AT(src, 0x18, SYM*);
        if (s->offset > 0xff)
            ICE(0xd6);
        *p = (char)s->offset;
        return len + 1;
    }
    case 9: {                   // symbol offset, word (checked)
        SYM* s = AT(src, 0x18, SYM*);
        if (s->offset > 0xffff)
            ICE(0xe5);
        *(short*)p = (short)s->offset;
        return len + 2;
    }
    case 10:
    case 18:                    // address with a fixup, zero in the buffer
        if (fixup != 0)
            WvmCoApplyFixup(src, len);
        *(int*)p = 0;
        return len + 4;
    case 11:                    // branch, byte offset
        len += 1;
        *p = (char)CoGetBranchOffset(src, base + len);
        return len;
    case 12:                    // branch, dword offset
        len += 4;
        *(int*)p = CoGetBranchOffset(src, len + base);
        return len;
    case 13: {                  // float immediate
        int fbits;
        _FMrt_r4((REALT*)((char*)t->u.instr.src + 0x18), (float*)&fbits);
        *(int*)p = fbits;
        return len + 4;
    }
    case 14: {                  // double immediate
        struct { int lo, hi; } dbits;
        _FMrt_r8((REALT*)((char*)t->u.instr.src + 0x18), (double*)&dbits);
        *(int*)p = dbits.lo;
        *(int*)(p + 4) = dbits.hi;
        return len + 8;
    }
    case 15:
    case 16:
    case 17:                    // call fixup
        if (fixup != 0)
            WvmCoGenCallFixup(t, len);
        *(int*)p = 0;
        return len + 4;
    case 20:                    // switch table entry
        if (src->u.h.next->u.h.kind == 7) {
            *(int*)p = CoGetBranchOffset(src, base + AT(src->u.h.next, 0x18, int) * 4);
            return len + 4;
        }
        ICE(0x14e);
        break;
    default: __assume(0);
    }
    return len;
}

// 10c74760
int __fastcall WvmEmitFunctionHeader(FUNC* f, long base)
{
    SSR_FUNC* e = f->entry;
    unsigned zero = 0;
    unsigned hdr = (AT(f, 0x90, unsigned) << 16) | 0x3003;
    const unsigned short* name;

    if (WVM_eh_head != 0)
        hdr |= 8;
    if (f->flags2 & 0x1000)
        hdr |= 0x10;
    obj_mbyteTarget((unsigned char*)&hdr, 4);
    {
        unsigned tmp = AT(e, 0x64, unsigned);
        obj_mbyteTarget((unsigned char*)&tmp, 4);
    }
    name = AT(e, 0xa4, const unsigned short*);
    if (name != 0) {
        int id = AT(e, 8, int);
        SSR* s = symlookglobal((unsigned long)name, (MODULE*)id);
        if (s == 0) {
            if (Ltcg == 0 || (name != 0 && (Entry == 0 || AT(Entry, 8, int) == id)))
                s = symlooklocal((unsigned long)name, 0, (MODULE*)id);
            else
                s = 0;
        }
        AT(s, 0x32, unsigned char) |= 4;
        pob_outputsymbol(s);
        obj_fixup(0, s, 0xc);
    }
    obj_mbyteTarget((unsigned char*)&zero, 4);
    return 0xc;
}

// 10c74840
void __fastcall WvmEmitEITForSEH(FUNC* f, long base)
{
    WVMEH* e;

    EMIT4(((WvmEHClauseCount * 3 * 8 + 4) << 8) | 0x41);
    base += 0xc;
    for (e = WVM_eh_head; e != 0; e = e->next) {
        unsigned kind, start1, end1, start2, end2, token;

        if (e->kind != 0) {
            kind = 4;
            start1 = TUPADDR((TUPLE*)e->a) - base;
            end1 = TUPADDR((TUPLE*)e->b) - base;
            start2 = end1;
            end2 = TUPADDR((TUPLE*)e->c) - base;
            token = IMetaClassToken((char*)Module + 0x2dc, (const unsigned short*)L"System.ClassReferenceNull");
        } else {
            void* h = e->a;
            start1 = TUPADDR((TUPLE*)AT(h, 0x38, TUPLE*)) - base;
            end1 = TUPADDR((TUPLE*)AT(h, 0x78, TUPLE*)) - base;
            start2 = AT(AT(h, 0x1c, void*), 0x18, int) - base;
            end2 = AT(AT(h, 0x30, void*), 0x18, int) - base;
            if (AT(h, 4, int) == 1) {
                token = AT(AT(h, 0x28, void*), 0x18, int) - base;
                kind = 1;
            } else {
                token = IMetaClassToken((char*)Module + 0x2dc, (const unsigned short*)L"System.ClassReferenceNull");
                kind = (AT(h, 0x40, unsigned char) & 0x10) ? 4 : 2;
            }
        }
        // WvmEmitEITRecord, inlined by LTCG (no fixup in this caller)
        EMIT4(kind);
        EMIT4(start1);
        EMIT4(end1 - start1);
        EMIT4(start2);
        EMIT4(end2 - start2);
        EMIT4(token);
    }
}

// 10c74a40
void __fastcall WvmEmitEITForEH(FUNC* f, long base)
{
    WVMEH* e;

    EMIT4(((WvmEHClauseCount * 3 * 8 + 4) << 8) | 0x41);
    base += 0xc;
    for (e = WVM_eh_head; e != 0; e = e->next) {
        volatile unsigned kind;
        unsigned start1, end1, start2, end2, token;
        int hasToken;
        SSR* sym = 0;

        if (e->kind != 0) {
            kind = 4;
            start1 = TUPADDR((TUPLE*)e->a) - base;
            end1 = TUPADDR((TUPLE*)e->b) - base;
            start2 = end1;
            end2 = TUPADDR((TUPLE*)e->c) - base;
            token = IMetaClassToken((char*)Module + 0x2dc, (const unsigned short*)L"System.ClassReferenceNull");
            hasToken = 1;
        } else {
            void* rec = e->a;
            void* r = AT(rec, 0xc, void*);
            void* h = AT(rec, 0, void*);

            start1 = TUPADDR(AT(r, 0x34, TUPLE*)) - base;
            if (h != 0) {
                if (AT(h, 0x24, void*) != 0) {
                    token = AT(AT(AT(h, 0x24, void*), 0x24, void*), 0x18, int) - base;
                    hasToken = 0;
                    kind = 1;
                } else {
                    sym = AT(h, 0xc, SSR*);
                    token = 0;
                    hasToken = 1;
                    kind = 0;
                }
                start2 = AT(AT(h, 0x10, void*), 0x18, int) - base;
                end2 = AT(AT(AT(h, 0x1c, void*), 0x24, void*), 0x18, int) - base;
                end1 = TUPADDR(AT(r, 0x3c, TUPLE*)) - base;
            } else {
                // catch-all
                void* x = AT(rec, 8, void*);
                token = IMetaClassToken((char*)Module + 0x2dc, (const unsigned short*)L"System.ClassReferenceNull");
                start2 = AT(AT(x, 4, void*), 0x18, int) - base;
                end2 = AT(AT(AT(x, 0xc, void*), 0x24, void*), 0x18, int) - base;
                end1 = start2;
                kind = 2;
                hasToken = 1;
            }
        }
        WvmEmitEITRecord(end1, end2, kind, start1, start2, token, hasToken, sym);
    }
}

// 10c74c10
void __fastcall WvmEmitEITRecord(unsigned end1, unsigned end2, unsigned kind, unsigned start1, unsigned start2,
                                 unsigned token, int hasToken, SSR* sym)
{
    unsigned diff;

    obj_mbyteTarget((unsigned char*)&kind, 4);
    obj_mbyteTarget((unsigned char*)&start1, 4);
    diff = end1 - start1;
    obj_mbyteTarget((unsigned char*)&diff, 4);
    obj_mbyteTarget((unsigned char*)&start2, 4);
    diff = end2 - start2;
    obj_mbyteTarget((unsigned char*)&diff, 4);
    if (hasToken != 0 && sym != 0) {
        AT(sym, 0x32, unsigned char) |= 4;
        pob_outputsymbol(sym);
        obj_fixup(0, sym, 0xc);
    }
    obj_mbyteTarget((unsigned char*)&token, 4);
}

// 10c74cb0
void __fastcall WvmCoApplyFixup(TUPLE* operand, long volatile off)
{
    int rel = 0;
    SSR* sym;

    if (((1 << operand->u.h.kind) & 0x60) != 0) {
        if (AT(operand, 0x24, void*) == 0)
            return;
        sym = *(SSR**)AT(AT(operand, 0x24, void*), 8, void*);
    } else {
        if (operand->u.h.kind == 4)
            sym = AT(operand, 0x18, SSR*);
        else {
            sym = *(SSR**)AT(AT(operand, 0x18, void*), 8, void*);
            if ((operand->u.leaf.lflags2 & 7) == 5)
                rel = 1;
        }
    }
    if (sym != 0) {
        if ((AT(sym, 0x20, unsigned) & 0x200000) != 0) {
            obj_fixup(off, sym, 0xc);
            return;
        }
        obj_fixup(off, sym, 7 - rel);
    }
}

// 10c74d30
void __fastcall WvmCoGenCallFixup(TUPLE* t, long off)
{
    TUPLE* src = t->u.instr.src;
    int is4 = (src->u.h.kind == 4);
    int isCall = (t->u.h.opcode == 0x34a || t->u.h.opcode == 0x34b);

    if (is4) {
        SYM* s = AT(src, 0x18, SYM*);
        void* info = AT(s, 0x4c, void*);
        int c;
        if (info == 0 || (c = (signed char)AT(info, 0x14, char)) < 0 || c > 5) {
            if (!isCall) {
                obj_fixup(off, AT(AT(t, 0x34, void*), 8, SSR*), 0xc);
                return;
            }
        } else if (!isCall)
            goto other;
        obj_fixup(off, (SSR*)s, 0xc);
        return;
    }
other:
    obj_fixup(off, AT(AT(t, 0x34, void*), 8, SSR*), 0xc);
}

// 10c74db0
long __fastcall CoGetBranchOffset(TUPLE* t, long base)
{
    return TUPADDR(t) - base;
}

// 10c74dd0
void __fastcall WvmOptimizeOpcodes(FUNC* f)
{
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
        int op;
        int value;
        TUPLE* src;
        WVMSHORTMAP* m;

        if (!(t->u.h.iflags & 1) || t->u.h.kind == 0x12)
            continue;
        op = t->u.h.opcode;
        if ((WvmOpFlags[op] & 1) == 0)
            continue;
        src = t->u.instr.src;
        value = -2;
        switch (WvmOpClass[op]) {
        case 0:
        case 1:
        case 12:
            break;
        case 3:
            value = (short)AT(src, 0x18, int);
            break;
        case 4: {
            if (src->u.h.kind != 7) {
                SYM* s = AT(src, 0x18, SYM*);
                value = s->offset - s->base->offset;
            } else
                value = AT(src, 0x18, int);
            break;
        }
        case 7:
            value = AT(AT(src, 0x18, SYM*), 0x24, int);
            break;
        case 9:
            value = AT(AT(src, 0x18, SYM*), 0x24, int);
            if (value > 0xffff)
                ICE(0x439);
            break;
        default:
            __assume(0);
        }
        if ((value & 0xffffff80) == 0 || (value & 0xffffff80) == 0xffffff80) {
            WVMSHORTPAIR* p;
            m = WvmShortOpcodeMap;
            while (m->opcode != 0x315 && m->opcode != op)
                m++;
            t->u.h.opcode = m->shortOpcode;
            p = m->pairs;
            if (p != 0) {
                while (p->opcode != 0x315) {
                    if (p->value == value) {
                        t->u.h.opcode = p->opcode;
                        break;
                    }
                    p++;
                }
            }
        }
    }
}
