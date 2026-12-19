// esutil.obj: the in-memory file (memfile_t: a chain of 2 KB chunks, used for the PCH validation data and inline
// function text) and struct-layout helpers (alignment padding members, #pragma pack arithmetic).
// c1.dll 0x10a269f0-0x10a271f0, 13 rows. Status: src/c1/esutil.md.
#include "c1.h"

#define C1_FILE "esutil.c"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };

struct mfchunk {                                     // 0x800 bytes
    unsigned char m_data[0x7f8];
    mfchunk* m_next;                                 // +0x7f8
    unsigned int m_used;                             // +0x7fc bytes used in the last chunk (0 in the others)
};
struct memfile_t {                                   // 0x10 bytes
    int m_used;                                      // +0x00 bytes used/consumed in the current chunk
    unsigned char* m_cur;                            // +0x04 the position in it
    mfchunk* m_tail;                                 // +0x08 the current chunk
    mfchunk* m_head;                                 // +0x0c the first chunk
};
extern memfile_t* PchValMfile;                       // 0x10a8a380
extern memfile_t* MF_inlinefunc;                     // 0x10aa54e4
extern unsigned char* pStringBuffer;                 // 0x10a8bd1c where mfwrite/mfputc go without a memfile
extern unsigned char StringBuffer[0x4000];           // 0x10ab1de8

struct Id_t {
    unsigned char m_unk00[8];
    unsigned long m_flags;                           // +0x08 bit 18 (0x40000): used as a member name
};
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 3 member
    unsigned char m_f1;                              // +0x01 bit 6: compiler-generated
    unsigned char m_pad02[6];
    Id_t* m_id;                                      // +0x08
    Symbol_t* m_next;                                // +0x0c next member (links through &m_id)
    unsigned char m_pad10[0x14];
    unsigned long m_size;                            // +0x24 an alignment member's byte count
    unsigned short get_align() const;                // 0x10a251c0
};
struct SymList {                                     // a struct's member list header (at symbol +0x30)
    unsigned long m_unk00;
    Id_t** m_head;                                   // +0x04 first member's link
    Id_t** m_tail;                                   // +0x08 last member's link
};
struct s_StunArray {                                 // one struct/union under construction, 0x18 bytes
    Symbol_t* m_sym;                                 // +0x00 the tag
    unsigned char m_pad04[8];
    int m_offset;                                    // +0x0c bytes laid out so far
    unsigned char m_btype;                           // +0x10 low 4 bits: basic type of the bitfield being laid out
    unsigned char m_pad11;
    unsigned short m_maxAlign;                       // +0x12
    unsigned char m_pad14;
    unsigned char m_flags;                           // +0x15 bit 0: warn on padding; bit 2: union
    unsigned char m_pad16[2];
};
extern s_StunArray* Stun_array;                      // 0x10aa4938
extern int StunDepth;                                // 0x10a8bd98
extern unsigned char BlockScope;                     // 0x10aa54e2
extern signed char sizeof_bt[16];                    // 0x10a7524c size of each basic type
extern unsigned int* sizeSymAlloc;                   // 0x10a8a3f0
extern Id_t* g_idAlign;                              // 0x10a8ae80 the name given to padding members
struct s_pack { int m_n; unsigned char m_pad[0x19e]; unsigned char m_btype; };   // [C 0x10a26fc1: +0x1a2]
extern s_pack** g_ppPack;                            // 0x10a8ad48
struct s_packstate { unsigned char m_pad[8]; unsigned int m_pack; };             // current #pragma pack
struct PchS_s {
    unsigned char m_unk00[0x2c];
    s_packstate*** m_cur;                            // +0x2c
};
extern PchS_s PchS;                                  // 0x10a8a4f0

bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
int __fastcall do_format(char* buf, char const* fmt, int cb, char* args);                  // 0x10a50eb0
Symbol_t* __fastcall AddAlignmentMember(unsigned long cb, bool fWarn);

// @ 0x10a269f0
// Makes a memfile, or empties the one *pp already points at
void __fastcall mfcreate(memfile_t** pp)
{
    memfile_t* mf = *pp;
    if (mf != 0) {
        mf->m_head->m_used = 0;
        mf->m_tail = mf->m_head;
        mf->m_used = 0;
        mf->m_cur = (unsigned char*)mf->m_head;
        return;
    }
    mf = (memfile_t*)malloc(0x10);
    if (mf == 0)
        fatal(FATAL_NOMEM);
    mfchunk* c = (mfchunk*)malloc(0x800);
    if (c == 0)
        fatal(FATAL_NOMEM);
    mf->m_head = c;
    c->m_next = 0;
    c->m_used = 0;
    *pp = mf;
    mf->m_tail = mf->m_head;
    mf->m_used = 0;
    mf->m_cur = (unsigned char*)mf->m_head;
}

// @ 0x10a26a90
// regs: pp in ebx
void __fastcall mffree(memfile_t** pp)
{
    if (*pp != 0) {
        mfchunk* c = (*pp)->m_head;
        while (c != 0) {
            mfchunk* next = c->m_next;
            free(c);
            c = next;
        }
        free(*pp);
        *pp = 0;
    }
}

// @ 0x10a26ad0
// regs: c in ebx; mf is always PchValMfile (folded). With no memfile the byte goes to the string buffer.
int __fastcall mfputc(int c, memfile_t* mf)
{
    mf = PchValMfile;
    if (mf == 0) {
        if (pStringBuffer >= StringBuffer + 0x4000)
            fatal_varargs((FatalNumber)0x40);
        *pStringBuffer++ = (unsigned char)c;
        return c;
    }
    unsigned char* p = mf->m_cur;
    if (mf->m_used >= 0x7f8) {
        mfchunk* n = mf->m_tail->m_next;
        if (n == 0) {
            n = (mfchunk*)malloc(0x800);
            if (n == 0)
                fatal(FATAL_NOMEM);
            n->m_next = 0;
            mf->m_tail->m_next = n;
        }
        mf->m_tail = n;
        n->m_used = 0;
        mf->m_used = 0;
        p = (unsigned char*)n;
    }
    *p = (unsigned char)c;
    mf->m_used++;
    mf->m_cur = p + 1;
    return c;
}

// @ 0x10a26b70
// regs: buf in eax; mf is always MF_inlinefunc (folded). Reads up to cb bytes, returns the count.
int __fastcall mfread(memfile_t* mf, void* buf, unsigned int cb)
{
    mf = MF_inlinefunc;
    unsigned char* dst = (unsigned char*)buf;
    mfchunk* c = mf->m_tail;
    unsigned int total = 0;
    if (c == 0)
        return 0;
    for (;;) {
        unsigned char* src = mf->m_cur;
        unsigned int n;
        bool fLast;
        if (c->m_used == 0) {
            int pos = mf->m_used;
            if (cb <= (unsigned int)(0x7f8 - pos)) {
                mf->m_used = pos + cb;
                mf->m_cur = src + cb;
                n = cb;
                fLast = true;
            } else {
                n = 0x7f8 - pos;
                mf->m_used = 0;
                c = mf->m_tail->m_next;
                cb -= n;
                mf->m_tail = c;
                mf->m_cur = (unsigned char*)c;
                fLast = false;
            }
        } else {
            n = c->m_used - mf->m_used;
            if (cb <= n)
                n = cb;
            mf->m_used += n;
            mf->m_cur = src + n;
            fLast = true;
        }
        total += n;
        for (int i = (int)n; i > 0; i--)
            *dst++ = *src++;
        if (fLast)
            return total;
    }
}

// @ 0x10a26c20
// regs: size in eax, p/count/mf on the stack. Writes size*count bytes to mf (or the string buffer).
void __fastcall mfwrite(void const* p, unsigned int size, unsigned int count, memfile_t* mf)
{
    unsigned int n = size * count;
    if (mf == 0) {
        memcpy(pStringBuffer, p, n);
        pStringBuffer += n;
        return;
    }
    unsigned int room = 0x7f8 - mf->m_used;
    mfchunk* c = mf->m_tail;
    if (room >= n) {
        memcpy(mf->m_cur, p, n);
        mf->m_cur += n;
        mf->m_used += n;
        return;
    }
    memcpy(mf->m_cur, p, room);
    n -= room;
    while (n != 0) {
        if (c->m_next == 0) {
            mfchunk* nc = (mfchunk*)malloc(0x800);
            if (nc == 0)
                fatal(FATAL_NOMEM);
            nc->m_next = 0;
            c->m_next = nc;
        }
        c = c->m_next;
        c->m_used = 0;
        if (n <= 0x7f8) {
            memcpy(c, (unsigned char const*)p + room, n);
            mf->m_tail = c;
            mf->m_cur = (unsigned char*)c + n;
            mf->m_used = n;
            return;
        }
        n -= 0x7f8;
        memcpy(c, (unsigned char const*)p + room, 0x7f8);
    }
}

// @ 0x10a26d20
// regs: mf in eax, f and dst on the stack. Rewinds mf and copies its contents to f (or to dst); returns the length.
unsigned int __fastcall mfflush(memfile_t* mf, FILE* f, memfile_t* dst)
{
    unsigned int total = 0;
    mfchunk* c = mf->m_head;
    mf->m_tail = c;
    mf->m_used = 0;
    mf->m_cur = (unsigned char*)c;
    for (; c != 0; c = c->m_next) {
        unsigned short n = 0x7f8;
        if (c->m_used != 0)
            n = (unsigned short)c->m_used;
        if (f != 0)
            fwrite(c, 1, n, f);
        else if (dst != 0)
            mfwrite(c, 1, n, dst);
        total += n;
    }
    return total;
}

// @ 0x10a26da0
// regs: none; mf is always PchValMfile (folded). Does the memfile's contents equal data (cb bytes available)?
bool __fastcall mfcompare(memfile_t* mf, unsigned char* data, unsigned long cb)
{
    mf = PchValMfile;
    mfchunk* c = mf->m_head;
    mf->m_tail = c;
    mf->m_used = 0;
    mf->m_cur = (unsigned char*)c;
    for (; c != 0; c = c->m_next) {
        unsigned int n = 0x7f8;
        if (c->m_used != 0)
            n = (unsigned short)c->m_used;
        if (cb < n)
            return false;
        if (memcmp(c, data, n) != 0)
            return false;
        cb -= n;
    }
    return true;
}

// @ 0x10a26e90
void __cdecl mFwriteFormat(memfile_t* mf, char const* fmt, ...)
{
    char buf[0x400];
    do_format(buf, fmt, 0x400, (char*)(&fmt + 1));
    mfwrite(buf, strlen(buf), 1, mf);
}

// @ 0x10a26f00
// Starts a new bitfield storage unit: pad out to the unit's size
void __fastcall FixOffsetOfBitfield()
{
    s_StunArray& s = Stun_array[StunDepth];
    if ((s.m_flags & 4) == 0)
        AddAlignmentMember(sizeof_bt[s.m_btype & 0xf], false);
    else
        s.m_offset += sizeof_bt[s.m_btype & 0xf];
}

// @ 0x10a26f50
// Appends an unnamed padding member of cb bytes to the struct under construction
Symbol_t* __fastcall AddAlignmentMember(unsigned long cb, bool fWarn)
{
    Symbol_t* sym = (Symbol_t*)HeapManager::ActiveHeaps[BlockScope ? 2 : 0].AllocEven((sizeSymAlloc[3] + 3) & ~3);
    if (sym != 0) {
        sym->m_kind = (sym->m_kind & 0xe3) | 3;
        sym->m_id = g_idAlign;
        sym->m_next = 0;
    }
    sym->m_f1 |= 0x40;
    if (fWarn) {
        unsigned int t = (*g_ppPack)->m_btype & 0xf;
        if (t == 0 || t == 5)
            t = 4;
        int m = (*g_ppPack)->m_n;
        if (((m < (int)t) - 1 & t) != 0) {
            SymList* members = *(SymList**)((char*)Stun_array[StunDepth].m_sym + 0x30);
            warning(4, (WarningNumber)0x334, Stun_array[StunDepth].m_sym, cb, 0x17e, (char*)members->m_tail - 8);
        }
    }
    sym->m_size = cb;
    if (sym->m_id != 0)
        sym->m_id->m_flags |= 0x40000;
    s_StunArray& s = Stun_array[StunDepth];
    SymList* list = *(SymList**)((char*)s.m_sym + 0x30);
    Id_t** link = &sym->m_id;
    sym->m_next = 0;
    if (list->m_tail == 0)
        list->m_head = link;
    else
        *(Id_t***)((char*)list->m_tail + 4) = link;
    list->m_tail = link;
    s.m_offset += cb;
    return sym;
}

// @ 0x10a270b0
// regs: align in esi, pad in edi, orig on the stack
bool __fastcall salign_common(unsigned long align, unsigned long pad, unsigned long orig)
{
    s_StunArray& s = Stun_array[StunDepth];
    if (s.m_maxAlign <= (unsigned short)align)
        s.m_maxAlign = (unsigned short)align;
    if (pad == 0)
        return false;
    if (align != orig) {
        s_StunArray& t = Stun_array[StunDepth];
        if (t.m_sym->get_align() == 0)
            warning(4, (WarningNumber)0x79, t.m_sym);
        else
            warning(4, (WarningNumber)0x144, t.m_sym);
    }
    AddAlignmentMember(pad, (Stun_array[StunDepth].m_flags & 1) != 0);
    return true;
}

// @ 0x10a27150
// regs: a in ecx, b in eax
bool __fastcall salign(unsigned short a, unsigned long b)
{
    unsigned int pack = (**PchS.m_cur)->m_pack;
    unsigned int m = (pack < 8 && pack < b) ? pack : b;
    unsigned int align = a > m ? a : m;
    unsigned int rem = Stun_array[StunDepth].m_offset % align;
    unsigned int pad = 0;
    if (rem != 0)
        pad = align - rem;
    return salign_common(align, pad, b);
}

// @ 0x10a271b0
// regs: sym in eax. Appends sym to the struct under construction's member list
void __fastcall member_insert(Symbol_t* sym)
{
    Id_t** link = &sym->m_id;
    if (sym->m_id != 0)
        sym->m_id->m_flags |= 0x40000;
    SymList* list = *(SymList**)((char*)Stun_array[StunDepth].m_sym + 0x30);
    sym->m_next = 0;
    if (list->m_tail == 0)
        list->m_head = link;
    else
        *(Id_t***)((char*)list->m_tail + 4) = link;
    list->m_tail = link;
}
