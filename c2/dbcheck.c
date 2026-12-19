// c2.dll dbcheck.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\dbcheck.obj): debug-build check for the
// single-def/single-use pass (sdsu): over a range of tuples, every temporary defined must be used again before
// the range ends. Final state: both functions MATCH the original byte-for-byte (see work/fleet/dbcheck.md).
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

// the kinds of leaf operand that name a register or temporary: bits 1 and 2 of (1 << kind)
#define DB_IS_TMP_LEAF(l) (((1 << (l)->u.h.kind) & 6) != 0 && (l)->u.reg.sym->def != 0)

// 10b1d510 removetmp: take the entry for this temporary out of the pending table (same base, same def)
int __fastcall removetmp(void* unused, SYM* sym)
{
    DBTMPREGS* t = dbTmpregs;
    SYM* base = sym->base;
    DBTMPNODE** pp;
    DBTMPNODE* n;
    DBTMPNODE* prev;

    if (t->count == 0)
        return 0;
    pp = &t->bucket[base->key & 0x3fc];
    n = *pp;
    if (n == 0)
        return 0;
    if (n->sym->base == base && n->sym->def == sym->def) {
        *pp = n->next;
        n->next = DbTmpFreeList;
        DbTmpFreeList = n;
        t->count--;
        return 1;
    }
    for (prev = n; prev->next != 0; prev = n) {
        n = prev->next;
        if (n->sym->base == base && n->sym->def == sym->def) {
            prev->next = n->next;
            n->next = DbTmpFreeList;
            DbTmpFreeList = n;
            t->count--;
            return 1;
        }
    }
    return 0;
}

// 10b1d5b0 DbCheckSdsuRange: 1 when every temporary defined in [first..last] is also used in it
int __fastcall DbCheckSdsuRange(TUPLE* first, TUPLE* last)
{
    int ok = 0;
    TUPLE* t;
    TUPLE* l;
    DBTMPNODE* free;

    dbTmpregs = (DBTMPREGS*)getmem(0x14, 0xff8);
    DbTmpFreeList = 0;
    free = 0;
    t = first;
    if (t != last->u.h.next) {
        do {
            if (t->u.h.iflags & 1) {
                for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                    if (DB_IS_TMP_LEAF(l) && !removetmp(0, l->u.reg.sym))
                        goto done;
                    free = DbTmpFreeList;
                }
                for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                    if (DB_IS_TMP_LEAF(l)) {
                        SYM* s = l->u.reg.sym;
                        unsigned short bucket = (unsigned short)(s->base->key & 0x3fc);
                        DBTMPREGS* tbl = dbTmpregs;
                        DBTMPNODE* n = free;
                        if (n == 0) {
                            n = (DBTMPNODE*)getmem(0x14, 8);
                        } else {
                            DbTmpFreeList = n->next;
                            n->next = 0;
                            n->sym = 0;
                        }
                        n->sym = s;
                        n->next = tbl->bucket[bucket];
                        tbl->bucket[bucket] = n;
                        tbl->count++;
                        free = DbTmpFreeList;
                    }
                }
                if (((1 << t->u.h.kind) & 0x140000) != 0 && dbTmpregs->count != 0)
                    goto done;
            } else if (dbTmpregs->count != 0) {
                goto done;
            }
            t = t->u.h.next;
        } while (t != last->u.h.next);
    }
    if (dbTmpregs->count == 0)
        ok = 1;
done:
    freememInl(0x14);
    return ok;
}
