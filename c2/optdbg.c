// c2.dll optdbg.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\optdbg.obj): debug information for optimized
// code. Source: P2\optdbg.cpp (+ optdbg.h). namespace OptDbgNameSpace: SymSet (a bit set plus a list of its ids),
// CControlBlock / CControlGraph (a flow graph of its own over the IL, with liveness and reaching-definition
// dataflow), CDbgSymbol (a variable and its live ranges), CDbgInfoGenerator (walks the graph and writes the CodeView
// S_LOCAL / S_DEFRANGE records into the function's DebugSOptimizedCodeSymbols), and the CPPCollectionClasses
// templates they instantiate (String, StringTable, BitSet, Array, Queue, HashedArray, Map, MapBuckets), written as C:
// a method is `Class_Method(Class* self, ...)`, a template instance a helper named after it.
// First draft: functions are in the original's address order, each with its VA. Parameter order follows the 15.00
// C++ signatures (tools/c2sigs.py optdbg.obj); `regs:` comments say what the original passed in registers.
// Field names marked [I] are inferred from use only.
#include "c2.h"
#include <stdlib.h>
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4005 4142 4214 4100)

// raw field access for fields il.h does not name [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
// SSR / SSR_FUNC fields optdbg reads [il.h SSR, SSR_FUNC]
#define SSR_TYPIND(s)   AT32(s, 0x2c)       // CodeView type index
#define SSR_CLS(s)      AT8(s, 0x30)        // class: 1 data, 3 label, 4 function
#define SSR_FLAGS37(s)  AT32(s, 0x37)       // unaligned dword of flag bits (0x1c000 == 0xc000: a parameter [I])
#define SSRF_LEN(s)     AT32(s, 0x64)       // SSR_FUNC: code length
#define SSRF_DBGSTART(s) AT32(s, 0x70)
#define SSRF_DBGEND(s)  AT32(s, 0x74)

// ---- CPPCollectionClasses::GrowableBuffer<PooledMemoryAllocator<0>> [new collections.h; same as dbg.c's GBUF] ----

// Array<T,N>: GrowableBuffer, N inline elements, element count
#define DEF_ARRAY(name, T, N) typedef struct name { GBUF b; T inl[N]; u32 count; } name

#pragma pack(push, 1)

#pragma pack(pop)

#define STATE_USED 0x55555555u
#define STATE_DEAD 0x5a5a5a5au
#define HA_NONE 0x80000000u

// grow + append helper: the part of GrowableBuffer::Append the compiler inlined everywhere (store when it fits)
static __forceinline void GbPush(GBUF* b, const void* p, unsigned n)
{
    if (b->cap >= b->len + n) { memcpy(b->ptr + b->len, p, n); b->len += n; }
    else GbAppend0(b, p, n, 0);
}
// the same where the growth was inlined too (one level of Append's recursion)
static __forceinline void GbPushGrow(GBUF* b, const void* p, unsigned n)
{
    if (b->len + n <= b->cap) { memcpy(b->ptr + b->len, p, n); b->len += n; }
    else {
        unsigned cap = b->cap;
        unsigned add = cap >> 1;
        unsigned char* q;
        if (add < n) add = n;
        cap += add;
        q = (unsigned char*)PMA0_AllocBytes(cap);
        b->cap = cap;
        memcpy(q, b->ptr, b->len);
        if (b->owned && b->ptr) b->ptr[-8] = 0;
        b->ptr = q;
        b->owned = 1;
        GbAppend0(b, p, n, 0);
    }
}
// Array<Relocation,16>::Append(const Relocation&) on a subsection (the compiler built the Relocation in registers)
static __forceinline void RelAppend(DBGSYMS* w, int kind, int off, void* sym)
{
    RELOC r;
    r.kind = kind; r.off = off; r.sym = sym; r.sym2 = 0;
    GbPush(&w->rel, &r, sizeof(RELOC));
    w->relCount++;
}
// the GrowableBuffer destructor: give a pool block back
#define GB_FREE(b) do { if ((b)->owned && (b)->ptr) (b)->ptr[-8] = 0; } while (0)
// initial state of an Array<T,N> that lives in the caller's frame / object
#define ARR_INIT(a) ((a)->b.ptr = (u8*)(a)->inl, (a)->b.len = 0, (a)->b.cap = sizeof((a)->inl), (a)->b.owned = 0, (a)->count = 0)

#define ICE_FILE C2_SRCDIR L"optdbg.cpp"

// the original keeps the FixedSizeArray constructors out of line when ExtendTable calls them
#define NOINL __declspec(noinline)

// ===================================================================================================================
// HashedArray / FixedSizeArray instances. One macro per template shape; each instance is emitted at its address below.
//   FIND: open addressing from SigForPbCb(key) % nrows; a hit copies the pair out and gives its row in *idx; a miss
//         gives the first free-or-deleted row seen (HA_NONE when the table is full). KEYPTR/KEYLEN say which bytes hash.
//   ADD:  grows (2x) when two thirds full, then stores the pair in the row *idx found by the preceding Find.
//   EXT:  ExtendTable(n): copy the rows aside (a FixedSizeArray), clear and enlarge, re-add every used row.
//   CTOR: FixedSizeArray<Row,N>(n, zero): n rows, using the pool when n exceeds the inline N.
// ===================================================================================================================
#define HA_FIND_BODY(HA, ROWTYPE, PAIRFIELD, KEYEXPR, KEYLEN, MATCH, OUTCOPY)                                        \
    unsigned i, start, n, r;                                                                                        \
    if (idx) *idx = HA_NONE;                                                                                        \
    start = SigForPbCb(KEYEXPR, KEYLEN, 0) % h->nrows;                                                              \
    n = h->nrows;                                                                                                   \
    for (i = start; i < n + start; i++) {                                                                           \
        ROWTYPE* row;                                                                                               \
        r = i % n;                                                                                                  \
        row = (ROWTYPE*)h->b.ptr + r;                                                                               \
        if (row->state == STATE_USED) {                                                                             \
            if (MATCH) {                                                                                            \
                OUTCOPY                                                                                             \
                if (idx) *idx = r;                                                                                  \
                return 1;                                                                                           \
            }                                                                                                       \
        } else {                                                                                                    \
            if (idx && *idx == HA_NONE) *idx = r;                                                                   \
            if (row->state != STATE_DEAD) return 0;                                                                 \
        }                                                                                                           \
        n = h->nrows;                                                                                               \
    }                                                                                                               \
    return 0;

#define FSA_CTOR_BODY(HA, ROWTYPE, N)                                                                               \
    unsigned bytes = nrows * sizeof(ROWTYPE);                                                                       \
    h->b.owned = 0; h->b.len = 0; h->b.cap = N * sizeof(ROWTYPE); h->b.ptr = (u8*)h->inl; h->nrows = 0;             \
    if (bytes > N * sizeof(ROWTYPE)) {                                                                              \
        void* p = PMA0_AllocBytes(bytes);                                                                           \
        h->b.cap = bytes;                                                                                           \
        GB_FREE(&h->b);                                                                                             \
        h->b.ptr = (u8*)p; h->b.owned = 1;                                                                          \
    }                                                                                                               \
    h->b.len = bytes;                                                                                               \
    h->nrows = nrows;

// ExtendTable(newN): FIND/ADD are the instance's own
#define HA_EXT_BODY(HA, ROWTYPE, N, FSA, FINDCALL, ADDCALL)                                                         \
    HA tmp;                                                                                                         \
    unsigned bytes, i, oldn;                                                                                        \
    unsigned where;                                                                                                 \
    FSA(&tmp, h->nrows, 0);                                                                                         \
    memcpy(tmp.b.ptr, h->b.ptr, h->nrows * sizeof(ROWTYPE));                                                        \
    bytes = newn * sizeof(ROWTYPE);                                                                                 \
    oldn = h->nrows;                                                                                                \
    if (h->b.cap < bytes) {                                                                                         \
        void* p = PMA0_AllocBytes(bytes);                                                                           \
        h->b.cap = bytes;                                                                                           \
        memset(p, 0, bytes);                                                                                        \
        GB_FREE(&h->b);                                                                                             \
        h->b.ptr = (u8*)p; h->b.owned = 1;                                                                          \
    } else memset(h->b.ptr, 0, bytes);                                                                              \
    h->b.len = bytes;                                                                                               \
    h->nrows = newn;                                                                                                \
    h->used = 0;                                                                                                    \
    for (i = 0; i < oldn; i++) {                                                                                    \
        ROWTYPE* row = (ROWTYPE*)tmp.b.ptr + i;                                                                     \
        if (row->state == STATE_USED) {                                                                             \
            FINDCALL                                                                                                \
            ADDCALL                                                                                                 \
        }                                                                                                           \
    }                                                                                                               \
    GB_FREE(&tmp.b);

#define HA_ADD_BODY(HA, ROWTYPE, EXT, FINDCALL, PAIRFIELD, PAIRARG)                                                 \
    if (h->nrows * 2 / 3 <= h->used) {                                                                              \
        EXT(h, h->nrows * 2);                                                                                       \
        FINDCALL                                                                                                    \
    }                                                                                                               \
    ((ROWTYPE*)h->b.ptr)[*idx].PAIRFIELD = PAIRARG;                                                                 \
    ((ROWTYPE*)h->b.ptr)[*idx].state = STATE_USED;                                                                  \
    h->used++;

// ===================================================================================================================
// OptDbgNameSpace::SymSet
// ===================================================================================================================

// @ 0x10cd0620
// regs: self eax. SymSet::SymSet(): a bit set sized for every symbol key of the function, no ids
SymSet* __fastcall SymSet_SymSet(SymSet* self)
{
    unsigned key = BESymTab->nextKey;
    self->bits.b.owned = 0;
    self->bits.b.cap = 0x400;
    self->bits.b.ptr = (u8*)self->bits.inl;
    self->bits.b.len = 0x400;
    self->bits.nwords = 0x100;
    BitSet_SetSize(&self->bits, key);
    self->ids.b.owned = 0;
    self->ids.b.len = 0;
    self->ids.b.ptr = (u8*)self->ids.inl;
    self->ids.count = 0;
    self->ids.b.cap = 0x100;
    self->nvalid = 0;
    self->clean = 1;
    return self;
}

// @ 0x10cd0690
// regs: self ebx, id ecx(?). SymSet::Add(unsigned id)
void __fastcall SymSet_Add(SymSet* self, unsigned id)
{
    unsigned bit = 1u << (id & 31);
    unsigned old = ((u32*)self->bits.b.ptr)[id >> 5];
    ((u32*)self->bits.b.ptr)[id >> 5] = old | bit;
    if ((old & bit) == 0) {
        Array_U32_64_Append(&self->ids, (const u32*)&id);
        self->nvalid++;
        if (self->nvalid < self->ids.count >> 1)
            SymSet_CompressRgSymIds(self);
    }
}

// @ 0x10cd0700
// regs: self esi. SymSet::Reset(): remove every id
void __fastcall SymSet_Reset(SymSet* self)
{
    unsigned i;
    for (i = 0; i < self->ids.count; i++) {
        unsigned id = ((u32*)self->ids.b.ptr)[i];
        ((u32*)self->bits.b.ptr)[id >> 5] &= ~(1u << (id & 31));
    }
    self->ids.b.len = 0;
    self->ids.count = 0;
    self->nvalid = 0;
}

// @ 0x10cd0760
// regs: self edi, rhs stack. SymSet::operator!=(const SymSet&): the sizes differ or an id of this is not in rhs
unsigned char __fastcall SymSet_NotEqual(SymSet* self, const SymSet* rhs)
{
    unsigned i;
    if (self->nvalid != rhs->nvalid) return 1;
    for (i = 0; i < self->ids.count; i++) {
        unsigned id = ((u32*)self->ids.b.ptr)[i];
        if ((self->clean || (((u32*)self->bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0) &&
            (((u32*)rhs->bits.b.ptr)[id >> 5] & (1u << (id & 31))) == 0)
            return 1;
    }
    return 0;
}

// @ 0x10cd0800
// regs: self stack, rhs edi. SymSet::operator|=(const SymSet&): self += every valid id of rhs
SymSet* __fastcall SymSet_OrAssign(SymSet* self, const SymSet* rhs)
{
    unsigned i;
    for (i = 0; i < rhs->ids.count; i++) {
        unsigned id = ((u32*)rhs->ids.b.ptr)[i];
        if (rhs->clean || (((u32*)rhs->bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0)
            SymSet_Add(self, ((u32*)rhs->ids.b.ptr)[i]);
    }
    return self;
}

// @ 0x10cd0870
// regs: self stack, rhs stack. SymSet::operator-=(const SymSet&): remove every valid id of rhs from self
SymSet* __fastcall SymSet_MinusAssign(SymSet* self, const SymSet* rhs)
{
    unsigned i;
    for (i = 0; i < rhs->ids.count; i++) {
        unsigned id = ((u32*)rhs->ids.b.ptr)[i];
        if (rhs->clean || (((u32*)rhs->bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0) {
            unsigned w, bit, old;
            id = ((u32*)rhs->ids.b.ptr)[i];
            bit = 1u << (id & 31);
            w = id >> 5;
            old = ((u32*)self->bits.b.ptr)[w];
            ((u32*)self->bits.b.ptr)[w] = ~bit & old;
            if ((old & bit) != 0) {
                self->nvalid--;
                self->clean = 0;
            }
        }
    }
    return self;
}

// @ 0x10cd0920
// regs: self eax, arr edx. SymSet::operator-=(const Array<Operand,64>&): remove the ids of the operands
SymSet* __fastcall SymSet_MinusAssignOperands(SymSet* self, const ARR_OPERAND_64* arr)
{
    unsigned i;
    for (i = 0; i < arr->count; i++) {
        unsigned id = ((Operand*)arr->b.ptr)[i].id;
        unsigned w = id >> 5;
        unsigned old = ((u32*)self->bits.b.ptr)[w];
        unsigned bit = 1u << (id & 31);
        ((u32*)self->bits.b.ptr)[w] = ~bit & old;
        if ((old & bit) != 0) {
            self->nvalid--;
            self->clean = 0;
        }
    }
    return self;
}

// @ 0x10cd0990
// regs: it esi. SymSet::Iterator::operator++(int): the next valid id
void __fastcall SymSet_Iterator_Next(SymSetIterator* it)
{
    SymSet* s = it->set;
    for (;;) {
        unsigned id;
        it->pos++;
        if (s->ids.count <= it->pos) return;
        id = ((u32*)s->ids.b.ptr)[it->pos];
        if (s->clean) return;
        if ((((u32*)s->bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0) return;
    }
}

// @ 0x10cd09d0
// regs: it eax, set edi, start ecx. SymSet::Iterator::Iterator(const SymSet&, unsigned): at the first valid id from start
SymSetIterator* __fastcall SymSet_Iterator_Iterator(SymSetIterator* it, SymSet* set, unsigned start)
{
    it->pos = start;
    it->set = set;
    while (it->pos < set->ids.count) {
        unsigned id = ((u32*)set->ids.b.ptr)[it->pos];
        if (set->clean) break;
        if ((((u32*)set->bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0) break;
        it->pos++;
    }
    return it;
}

// @ 0x10cd0a30
// regs: self eax. SymSet::CompressRgSymIds(): drop the ids that were removed from the bits (and the repeats)
void __fastcall SymSet_CompressRgSymIds(SymSet* self)
{
    unsigned i, j = 0;
    for (i = 0; i < self->ids.count; i++) {
        unsigned id = ((u32*)self->ids.b.ptr)[i];
        if (self->clean || (((u32*)self->bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0) {
            id = ((u32*)self->ids.b.ptr)[i];
            ((u32*)self->ids.b.ptr)[j++] = id;
            ((u32*)self->bits.b.ptr)[id >> 5] &= ~(1u << (id & 31));
        }
    }
    self->ids.b.len = self->nvalid * 4;
    self->ids.count = self->nvalid;
    for (i = 0; i < self->ids.count; i++) {
        unsigned id = ((u32*)self->ids.b.ptr)[i];
        ((u32*)self->bits.b.ptr)[id >> 5] |= 1u << (id & 31);
    }
    self->clean = 1;
}

// ===================================================================================================================
// OptDbgNameSpace::CDbgSymbol
// ===================================================================================================================

// @ 0x10cd0b10
// regs: self edi, symid eax. CDbgSymbol::CDbgSymbol(id, name, type, flags, parent, offset)
CDbgSymbol* __fastcall CDbgSymbol_CDbgSymbol(CDbgSymbol* self, unsigned symid, const char* name, unsigned type,
                                             unsigned flags, CDbgSymbol* parent, unsigned offset)
{
    self->symid = symid;
    self->name.b.owned = 0;
    self->name.b.len = 0;
    self->name.b.cap = 0x100;
    self->name.b.ptr = (u8*)self->name.inl;
    self->name.count = 0;
    String_Append(&self->name, "");
    self->type = type;
    self->flags = (u16)flags;
    self->parent = parent;
    self->offset = offset;
    HA_LI_FixedSizeArray(&self->live, 0x40, 0);
    memset(self->live.b.ptr, 0, self->live.nrows * 0x14);
    self->live.used = 0;
    self->children.b.owned = 0;
    self->children.b.len = 0;
    self->children.b.cap = 0x400;
    self->children.b.ptr = (u8*)self->children.inl;
    self->children.count = 0;
    String_Append(&self->name, name);
    return self;
}

// @ 0x10cd0be0
// regs: strId ecx, sym eax(?), start edx; self, end on the stack. CDbgSymbol::AddLiveRanges: record that
// `sym` held the value named by program string strId over [start,end), widening an instance already recorded
void __fastcall CDbgSymbol_AddLiveRanges(CDbgSymbol* self, unsigned strId, SYMBOL* sym, unsigned start, unsigned end)
{
    LiveInstance inst;
    unsigned idx;
    LIROW* row;
    inst.sym = sym;
    inst.strId = strId;
    inst.start = start;
    inst.end = end;
    if (!HA_LI_Find(&self->live, &inst, &idx))
        HA_LI_Add(&self->live, &inst, &idx);
    row = (LIROW*)self->live.b.ptr + idx;
    if (strId == row->v.strId && start <= row->v.start && row->v.end <= end)
        row->v = inst;
}

// ===================================================================================================================
// OptDbgNameSpace::CControlBlock / CControlGraph
// ===================================================================================================================

// @ 0x10cd0c80
// regs: self esi, id eax, first ecx, last edx, cb stack. CControlBlock::CControlBlock(id, first, last, cb)
CControlBlock* __fastcall CControlBlock_CControlBlock(CControlBlock* self, unsigned id, TUPLE* first, TUPLE* last,
                                                      ISymIdCallback* cb)
{
    self->id = id;
    self->first = first;
    self->last = last;
    ARR_INIT(&self->preds);
    ARR_INIT(&self->succs);
    SymSet_SymSet(&self->use);
    SymSet_SymSet(&self->kill);
    SymSet_SymSet(&self->liveOut);
    SymSet_SymSet(&self->liveIn);
    self->cb = cb;
    SymSet_SymSet(&self->reach);
    self->outDefs.b.owned = 0;
    self->outDefs.b.len = 0x100;
    self->outDefs.b.cap = 0x100;
    self->outDefs.b.ptr = (u8*)self->outDefs.inl;
    self->outDefs.nrows = 0x10;
    memset(self->outDefs.inl, 0, 0x100);
    self->outDefs.used = 0;
    self->inDefs.b.owned = 0;
    self->inDefs.b.len = 0x100;
    self->inDefs.b.cap = 0x100;
    self->inDefs.b.ptr = (u8*)self->inDefs.inl;
    self->inDefs.nrows = 0x10;
    memset(self->inDefs.inl, 0, 0x100);
    self->inDefs.used = 0;
    return self;
}

// @ 0x10cd0d90
// regs: self ecx, f eax. CControlGraph::CControlGraph(FUNC*, ISymIdCallback*)
CControlGraph* __fastcall CControlGraph_CControlGraph(CControlGraph* self, FUNC* f, ISymIdCallback* cb)
{
    self->func = f;
    self->blocks.b.ptr = (u8*)self->blocks.inl;
    self->blocks.b.cap = 0x40;
    self->blocks.b.len = 0x40;
    self->blocks.b.owned = 0;
    self->blocks.count = 0x10;
    self->instrs.b.owned = 0;
    self->instrs.b.len = 0x4000;
    self->instrs.b.cap = 0x4000;
    self->instrs.b.ptr = (u8*)self->instrs.inl;
    self->instrs.nrows = 0x400;
    memset(self->instrs.inl, 0, 0x4000);
    self->instrs.used = 0;
    self->cb = cb;
    CControlGraph_Init(self);
    return self;
}

// @ 0x10cd0e00
// regs: this ecx(?), f eax, edi. DebugSOptimizedCodeSymbols::db_entry(FUNC*): build the analysis of the
// optimized function and write its local and def-range symbols into this subsection
void __fastcall DebugSOptimizedCodeSymbols_db_entry(DBGSYMS* self, FUNC* f)
{
    CDbgInfoGenerator* gen = (CDbgInfoGenerator*)getmem(7, 0xa81c);
    if (gen) gen = CDbgInfoGenerator_CDbgInfoGenerator(gen, f, self);
    CDbgInfoGenerator_GenerateProcSym(gen);
    CControlGraph_SetBlockOffsets(&gen->graph);
    CControlGraph_AnalyzeLiveVars(&gen->graph);
    CControlGraph_ProcessFunc(&gen->graph, (ILivenessCallback*)gen);
    CDbgInfoGenerator_GenerateSLocalSyms(gen);
    CDbgInfoGenerator_GenerateSDefRangeSyms(gen);
    DebugSSymbols_db_entry(self, (FUNC*)0, 0);
}

// @ 0x10cd0e70
// regs: self ?, pred stack. CControlBlock::AddPredecessor(CControlBlock* pred): self->preds += pred (once),
// and pred->succs += self unless it is the block itself
void __fastcall CControlBlock_AddPredecessor(CControlBlock* self, CControlBlock* pred)
{
    unsigned i;
    for (i = 0; i < self->preds.count; i++)
        if (((CControlBlock**)self->preds.b.ptr)[i] == pred) return;
    GbPushGrow(&self->preds.b, &pred, 4);
    self->preds.count++;
    if (pred->id != self->id) {
        GbPushGrow(&pred->succs.b, &self, 4);
        pred->succs.count++;
    }
}

// @ 0x10cd0fd0
// regs: self (esi). CControlBlock::GenerateGenKillSets(): walk the instructions backwards, keeping the
// upward-exposed uses and the defs not preceded by a use
void __fastcall CControlBlock_GenerateGenKillSets(CControlBlock* self)
{
    ARR_OPERAND_64 defs, uses;
    TUPLE* t;
    unsigned i;
    ARR_INIT(&defs);
    ARR_INIT(&uses);
    for (t = self->last; t != self->first; t = t->u.instr.i.prev) {
        defs.count = 0; defs.b.len = 0;
        uses.count = 0; uses.b.len = 0;
        if ((t->u.h.iflags & 1) != 0 || t->u.h.kind == TK_ENTRY) {
            self->cb->vt->GetDefsAndUsesForInstruction(self->cb, t, &defs, &uses);
            for (i = 0; i < defs.count; i++) {
                unsigned id = ((Operand*)defs.b.ptr)[i].id;
                unsigned bit = 1u << (id & 31);
                unsigned old = ((u32*)self->kill.bits.b.ptr)[id >> 5];
                ((u32*)self->kill.bits.b.ptr)[id >> 5] = old | bit;
                if ((old & bit) == 0) {
                    GbPushGrow(&self->kill.ids.b, &id, 4);
                    self->kill.ids.count++;
                    self->kill.nvalid++;
                    if (self->kill.nvalid < self->kill.ids.count >> 1)
                        SymSet_CompressRgSymIds(&self->kill);
                }
            }
            SymSet_MinusAssignOperands(&self->use, &defs);
            for (i = 0; i < uses.count; i++) {
                unsigned id = ((Operand*)uses.b.ptr)[i].id;
                unsigned bit = 1u << (id & 31);
                unsigned old = ((u32*)self->use.bits.b.ptr)[id >> 5];
                ((u32*)self->use.bits.b.ptr)[id >> 5] = old | bit;
                if ((old & bit) == 0) {
                    GbPushGrow(&self->use.ids.b, &id, 4);
                    self->use.ids.count++;
                    self->use.nvalid++;
                    if (self->use.nvalid < self->use.ids.count >> 1)
                        SymSet_CompressRgSymIds(&self->use);
                }
            }
            SymSet_MinusAssignOperands(&self->kill, &uses);
        }
    }
    defs.count = 0; defs.b.len = 0;
    uses.count = 0; uses.b.len = 0;
    SymSet_CompressRgSymIds(&self->use);
    SymSet_CompressRgSymIds(&self->kill);
    GB_FREE(&uses.b);
    GB_FREE(&defs.b);
}

// @ 0x10cd1380
// regs: self ebx. CControlBlock::UpdateLiveSetsFromSuccessors(): liveOut = union of the successors' liveIn,
// liveIn = (liveOut - kill) + use; true when liveOut changed
#pragma inline_depth(0)
unsigned char __fastcall CControlBlock_UpdateLiveSetsFromSuccessors(CControlBlock* self)
{
    SymSet tmp;
    unsigned i;
    unsigned char changed;
    SymSet_SymSet(&tmp);
    for (i = 0; i < self->succs.count; i++)
        SymSet_OrAssign(&tmp, &((CControlBlock**)self->succs.b.ptr)[i]->liveIn);
    changed = SymSet_NotEqual(&self->liveOut, &tmp);
    if (changed) {
        BitSet_SetSize(&self->liveOut.bits, tmp.bits.nwords << 5);
        self->liveOut.ids.b.len = 0;
        self->liveOut.ids.count = 0;
        self->liveOut.nvalid = 0;
        SymSet_OrAssign(&self->liveOut, &tmp);
        BitSet_SetSize(&self->liveIn.bits, self->liveOut.bits.nwords << 5);
        self->liveIn.ids.b.len = 0;
        self->liveIn.ids.count = 0;
        self->liveIn.nvalid = 0;
        SymSet_OrAssign(&self->liveIn, &self->liveOut);
        SymSet_MinusAssign(&self->liveIn, &self->kill);
        SymSet_OrAssign(&self->liveIn, &self->use);
    }
    GB_FREE(&tmp.ids.b);
    GB_FREE(&tmp.bits.b);
    return changed;
}
#pragma inline_depth()

// @ 0x10cd14c0
// regs: self ?. CControlBlock::ComputeOutgoingDefns(): the definitions made in the block (last one wins)
// of symbols that are live out, kept in outDefs; reach = the symbols defined
#pragma inline_depth(0)
void __fastcall CControlBlock_ComputeOutgoingDefns(CControlBlock* self)
{
    SymSet seen;
    ARR_OPERAND_64 defs, uses;
    TUPLE* t;
    unsigned i;
    SymSet_SymSet(&seen);
    ARR_INIT(&defs);
    ARR_INIT(&uses);
    for (t = self->last; t != self->first && seen.nvalid != self->liveOut.nvalid; t = t->u.instr.i.prev) {
        defs.count = 0; defs.b.len = 0;
        uses.count = 0; uses.b.len = 0;
        if ((t->u.h.iflags & 1) != 0 || t->u.h.kind == TK_ENTRY) {
            self->cb->vt->GetDefsAndUsesForInstruction(self->cb, t, &defs, &uses);
            for (i = 0; i < defs.count; i++) {
                unsigned id = ((Operand*)defs.b.ptr)[i].id;
                unsigned bit = 1u << (id & 31);
                unsigned word = id >> 5;
                if ((((u32*)seen.bits.b.ptr)[word] & bit) == 0 &&
                    (((u32*)self->liveOut.bits.b.ptr)[word] & bit) != 0) {
                    DEFPAIR p;
                    unsigned where;
                    p.key = id;
                    p.tuple = t;
                    p.aux = ((Operand*)defs.b.ptr)[i].f4;
                    if (!HA_DEF_Find(&self->outDefs, &p, 0, &where))
                        HA_DEF_Add(&self->outDefs, &p, &where);
                    SymSet_Add(&seen, id);
                }
            }
        }
    }
    defs.count = 0; defs.b.len = 0;
    uses.count = 0; uses.b.len = 0;
    BitSet_SetSize(&self->reach.bits, seen.bits.nwords << 5);
    self->reach.ids.b.len = 0;
    self->reach.ids.count = 0;
    self->reach.nvalid = 0;
    SymSet_OrAssign(&self->reach, &seen);
    GB_FREE(&uses.b);
    GB_FREE(&defs.b);
    GB_FREE(&seen.ids.b);
    GB_FREE(&seen.bits.b);
}
#pragma inline_depth()

// @ 0x10cd1720
// regs: self ebx. CControlBlock::PropagateReachingDefinitions(): for each symbol still in `reach`, find the
// definition the first predecessor has for it; it becomes an incoming definition, and (when the symbol is live out
// and not defined here) an outgoing one. true when an outgoing definition was added
unsigned char __fastcall CControlBlock_PropagateReachingDefinitions(CControlBlock* self)
{
    unsigned char changed = 0;
    SymSetIterator it;
    SymSet_Iterator_Iterator(&it, &self->reach, 0);
    while (it.pos < self->reach.ids.count) {
        unsigned id = ((u32*)self->reach.ids.b.ptr)[it.pos];
        unsigned p;
        for (p = 0; p < self->preds.count; p++) {
            CControlBlock* pred = ((CControlBlock**)self->preds.b.ptr)[p];
            DEFPAIR found;
            unsigned where;
            found.key = id;
            found.tuple = 0;
            found.aux = 0;
            if (HA_DEF_Find(&pred->outDefs, &found, &found, 0)) {
                DEFPAIR inp;
                unsigned w2;
                inp = found;
                if (!HA_DEF_Find(&self->inDefs, &inp, 0, &w2))
                    HA_DEF_Add(&self->inDefs, &inp, &w2);
                {
                    unsigned bit = 1u << (id & 31);
                    unsigned old = ((u32*)self->reach.bits.b.ptr)[id >> 5];
                    ((u32*)self->reach.bits.b.ptr)[id >> 5] = ~bit & old;
                    if ((old & bit) != 0) {
                        self->reach.nvalid--;
                        self->reach.clean = 0;
                    }
                }
                if ((((u32*)self->liveOut.bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0) {
                    DEFPAIR chk;
                    chk.key = id;
                    chk.tuple = 0;
                    chk.aux = 0;
                    if (!HA_DEF_Find(&self->outDefs, &chk, &chk, 0)) {
                        DEFPAIR outp;
                        outp = found;
                        if (!HA_DEF_Find(&self->outDefs, &outp, 0, &where))
                            HA_DEF_Add(&self->outDefs, &outp, &where);
                        changed = 1;
                    }
                }
                break;
            }
        }
        SymSet_Iterator_Next(&it);
        SymSet_Iterator_Iterator(&it, &self->reach, it.pos);
    }
    SymSet_CompressRgSymIds(&self->reach);
    return changed;
}

// @ 0x10cd1910
// regs: stack self. CControlGraph::FreeExistingFlowGraph(): delete the TK_BLOCK tuples (kind 0x1a) of the
// function's flow graph from the stream and build a null flow graph in its place
void __fastcall CControlGraph_FreeExistingFlowGraph(CControlGraph* self)
{
    FGRAPH* fg = self->func->fg;
    TUPLE* end = ((BLOCK*)fg->g.last)->end;
    TUPLE* t = ((BLOCK*)fg->g.first)->first->u.h.next;
    while (t != end) {
        TUPLE* next = t->u.h.next;
        if (t->u.h.kind == TK_BLOCK) {
            if (t->u.instr.i.prev) t->u.instr.i.prev->u.h.next = next;
            if (t->u.h.next) t->u.h.next->u.instr.i.prev = t->u.instr.i.prev;
            t->u.instr.i.prev = 0;
            t->u.h.next = 0;
            TupFree(t);
        }
        t = next;
    }
    fg = self->func->fg;
    // original (10cd1977..10cd1981): eax=heap(3), ebx=first tuple of fg->g.first, stack=f, stack=end.
    // modules.h declares this as __fastcall (FUNC*,TUPLE*,TUPLE*,int) — wrong; see work/fleet/optdbg.md.
    // Pass the four semantic values in the header's order so no C2_MISSING_ARG remains.
    FgBuildNullFlowGraph(self->func, ((BLOCK*)fg->g.first)->first, ((BLOCK*)fg->g.last)->end, 3);
}

// @ 0x10cd1990
// regs: self edi. CControlGraph::Init(): rebuild the function's basic blocks (ignoring pragmas), one
// CControlBlock per block, and link each to the blocks that fall into it or branch to it
void __fastcall CControlGraph_Init(CControlGraph* self)
{
    HA_TUP targets;                 // label tuple -> the indexes of the blocks that branch to it
    BLOCK* blk;
    unsigned n, i, bytes;
    unsigned char falls;
    ISymIdCallback* cb = self->cb;
    FgIgnorePragmas = 1;
    CControlGraph_FreeExistingFlowGraph(self);
    FgBuildBasicBlocks(self->func);
    n = 0;
    for (blk = (BLOCK*)self->func->fg->g.first; blk; blk = (BLOCK*)blk->n.next)
        n++;
    bytes = n * 4;
    if (self->blocks.b.cap < bytes) {
        void* p = PMA0_AllocBytes(bytes);
        self->blocks.b.cap = bytes;
        GB_FREE(&self->blocks.b);
        self->blocks.b.ptr = (u8*)p;
        self->blocks.b.owned = 1;
    }
    self->blocks.b.len = bytes;
    self->blocks.count = n;
    targets.b.ptr = (u8*)targets.inl;
    targets.b.len = 0x3000;
    targets.b.cap = 0x3000;
    targets.b.owned = 0;
    targets.nrows = 0x400;
    memset(targets.inl, 0, 0x3000);
    targets.used = 0;
    i = 0;
    for (blk = (BLOCK*)self->func->fg->g.first; blk; blk = (BLOCK*)blk->n.next) {
        TUPLE* last = blk->end->u.instr.i.prev;
        CControlBlock* cbk;
        if (last->u.h.kind == TK_BRANCH && last->u.instr.src->u.h.kind == TK_CODEADDR &&
            SSR_CLS(last->u.instr.src->u.sym.u.ssr) == 3 &&
            ((SSR_LABEL*)last->u.instr.src->u.sym.u.ssr)->tuple != 0) {
            TUPLE* lab = ((SSR_LABEL*)last->u.instr.src->u.sym.u.ssr)->tuple;
            MapBuckets_Add(&targets, &lab, &i);
        } else if (last->u.h.kind == TK_SWITCH) {
            TUPLE* c;
            for (c = last->u.sw.cases; c; c = c->u.h.next) {
                TUPLE* lab = c->u.cs.label;
                MapBuckets_Add(&targets, &lab, &i);
            }
        }
        cbk = (CControlBlock*)getmem(0, 0x1e60);
        if (cbk) cbk = CControlBlock_CControlBlock(cbk, i, blk->first, last, cb);
        ((CControlBlock**)self->blocks.b.ptr)[i] = cbk;
        i++;
    }
    falls = 0;
    for (i = 0; i < self->blocks.count; i++) {
        CControlBlock* cur = ((CControlBlock**)self->blocks.b.ptr)[i];
        TUPLE* lastt;
        TUPLE* firstt;
        if (falls)
            CControlBlock_AddPredecessor(cur, ((CControlBlock**)self->blocks.b.ptr)[i - 1]);
        firstt = cur->first->u.h.next;
        if (firstt->u.h.kind == TK_LABEL) {
            TUPPAIR p;
            unsigned k;
            p.key = firstt;
            p.arr = 0;
            if (HA_TUP_Find(&targets, &p, &p, 0) && p.arr != 0) {
                for (k = 0; k < p.arr->count; k++)
                    CControlBlock_AddPredecessor(cur, ((CControlBlock**)self->blocks.b.ptr)[((u32*)p.arr->b.ptr)[k]]);
            }
        }
        lastt = cur->last;
        switch (lastt->u.h.kind) {
        default:
            falls = 1;
            break;
        case TK_BRANCH:
            if (lastt->u.br.ccsetters != 0 || lastt->u.h.opcode == 0x2c6 ||
                (lastt->u.h.opcode > 0x315 && lastt->u.h.opcode < 0x477 && lastt->u.h.opcode != 0x381 &&
                 lastt->u.h.opcode != 0x399 && lastt->u.h.opcode != 0x408 && lastt->u.h.opcode != 0x409)) {
                falls = 1;
                break;
            }
            // a plain unconditional branch does not fall through
            falls = 0;
            break;
        case TK_RETURN:
        case TK_SWITCH:
        case TK_EXIT:
            falls = 0;
            break;
        case TK_PRAGMA:
            falls = !(lastt->u.h.opcode == 0x301);
            break;
        }
    }
    GB_FREE(&targets.b);
}

// @ 0x10cd1c90
// regs: self ?. CControlGraph::SetBlockOffsets(): for every tuple of the function the symbol of its
// enclosing entry/segment and the byte offset in it, so live ranges can be written as offsets
void __fastcall CControlGraph_SetBlockOffsets(CControlGraph* self)
{
    SYMBOL* sym;
    TUPLE* t;
    unsigned off;
    sym = (SYMBOL*)self->func->entry;
    off = 0;
    for (t = ((BLOCK*)self->func->fg->g.first)->first; t; t = t->u.h.next) {
        INSTRPAIR p;
        unsigned idx;
        if (t->u.h.kind == TK_ENTRY) {
            sym = *(SYMBOL**)t->u.instr.i.x20.entryInfo;
            off = 0;
        } else if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == 0x301) {
            TUPLE* l;
            for (l = t->u.h.next; l && l->u.h.kind != TK_LABEL; l = l->u.h.next) {}
            sym = (SYMBOL*)l->u.instr.i.x24.label;
            off = 0;
        }
        p.key = t;
        p.sym = sym;
        p.off = off;
        if (!HA_INSTR_Find(&self->instrs, &p, 0, &idx)) {
            INSTRROW* row;
            if (self->instrs.nrows * 2 / 3 <= self->instrs.used) {
                HA_INSTR_ExtendTable(&self->instrs, self->instrs.nrows * 2);
                HA_INSTR_Find(&self->instrs, &p, 0, &idx);
            }
            row = (INSTRROW*)self->instrs.b.ptr + idx;
            row->p = p;
            row->state = STATE_USED;
            self->instrs.used++;
        }
        if ((t->u.h.iflags & 1) != 0)
            off += t->u.instr.i.seqno & 0xff;       // the encoded length (EncSetOffsets) [I]
    }
}

// @ 0x10cd1d90
// regs: self eax, t/sym/off stack. CControlGraph::GetOffsetForInstruction(TUPLE*, SYMBOL**, unsigned*)
unsigned char __fastcall CControlGraph_GetOffsetForInstruction(CControlGraph* self, TUPLE* t, SYMBOL** sym, unsigned* off)
{
    INSTRPAIR p;
    p.key = t;
    p.sym = 0;
    p.off = 0;
    if (HA_INSTR_Find(&self->instrs, &p, &p, 0)) {
        *sym = p.sym;
        *off = p.off;
        return 1;
    }
    return 0;
}

// @ 0x10cd1de0
// regs: self stack. CControlGraph::InitLiveVarAnalysis(): the globals and statics are live out of every
// block that has no successor
void __fastcall CControlGraph_InitLiveVarAnalysis(CControlGraph* self)
{
    SymSet globals;
    SBVITER it;
    unsigned id;
    unsigned i;
    SymSet_SymSet(&globals);
    for (id = SbvNextEx(GdfModifiableGlobalsAndStatics, &it); id != 0xffffffff; id = SbvNextEx(0, &it)) {
        if (id < BESymTab->nextKey)
            SymSet_Add(&globals, id);
    }
    for (i = 0; i < self->blocks.count; i++) {
        CControlBlock* b = ((CControlBlock**)self->blocks.b.ptr)[i];
        if (b->succs.count == 0) {
            BitSet_SetSize(&b->liveOut.bits, globals.bits.nwords << 5);
            b->liveOut.ids.b.len = 0;
            b->liveOut.ids.count = 0;
            b->liveOut.nvalid = 0;
            SymSet_OrAssign(&b->liveOut, &globals);
        }
    }
    GB_FREE(&globals.ids.b);
    GB_FREE(&globals.bits.b);
}

// @ 0x10cd1f50
// regs: self esi. CControlGraph::AnalyzeLiveVars(): gen/kill per block, liveness to a fixed point (depth
// first), outgoing definitions per block, reaching definitions to a fixed point (breadth first)
void __fastcall CControlGraph_AnalyzeLiveVars(CControlGraph* self)
{
    unsigned i;
    unsigned char changed;
    CControlGraph_InitLiveVarAnalysis(self);
    for (i = 0; i < self->blocks.count; i++)
        CControlBlock_GenerateGenKillSets(((CControlBlock**)self->blocks.b.ptr)[i]);
    do {
        changed = 0;
        CControlGraph_DepthFirstSearch_ProcessBlockForLiveVars(self, &changed);
    } while (changed);
    for (i = 0; i < self->blocks.count; i++)
        CControlBlock_ComputeOutgoingDefns(((CControlBlock**)self->blocks.b.ptr)[i]);
    do {
        changed = 0;
        CControlGraph_BreadthFirstSearch_ProcessBlockForReachingDefs(self, &changed);
    } while (changed);
}

// @ 0x10cd1fd0
// regs: self ecx(?), cb stack. CControlGraph::ProcessFunc(ILivenessCallback*): for each block, tell the
// callback the live-out set, then every instruction backwards (with its defs, uses and the set before it), then the
// set at the block's start
void __fastcall CControlGraph_ProcessFunc(CControlGraph* self, ILivenessCallback* cb)
{
    ARR_OPERAND_64 defs, uses;
    unsigned bi;
    ARR_INIT(&defs);
    ARR_INIT(&uses);
    for (bi = 0; bi < self->blocks.count; bi++) {
        CControlBlock* b = ((CControlBlock**)self->blocks.b.ptr)[bi];
        TUPLE* t;
        cb->vt->ProcessBlockEnd(cb, b, &b->liveOut);
        for (t = b->last; t != b->first; t = t->u.instr.i.prev) {
            if ((t->u.h.iflags & 1) != 0 || t->u.h.kind == TK_ENTRY) {
                unsigned i;
                self->cb->vt->GetDefsAndUsesForInstruction(self->cb, t, &defs, &uses);
                cb->vt->ProcessLiveVars(cb, b, t, &defs, &uses, &b->liveOut);
                SymSet_MinusAssignOperands(&b->liveOut, &defs);
                for (i = 0; i < uses.count; i++) {
                    unsigned id = ((Operand*)uses.b.ptr)[i].id;
                    unsigned bit = 1u << (id & 31);
                    unsigned old = ((u32*)b->liveOut.bits.b.ptr)[id >> 5];
                    ((u32*)b->liveOut.bits.b.ptr)[id >> 5] = old | bit;
                    if ((old & bit) == 0) {
                        GbPush(&b->liveOut.ids.b, &id, 4);
                        b->liveOut.ids.count++;
                        b->liveOut.nvalid++;
                        if (b->liveOut.nvalid < b->liveOut.ids.count >> 1)
                            SymSet_CompressRgSymIds(&b->liveOut);
                    }
                }
                defs.b.len = 0; defs.count = 0;
                uses.b.len = 0; uses.count = 0;
            }
        }
        cb->vt->ProcessBlockStart(cb, b, &b->liveOut);
    }
    GB_FREE(&uses.b);
    GB_FREE(&defs.b);
}

// @ 0x10cd22c0
// regs: t eax, self ecx, out edi. CSymIdCallbackDefault::GetOperandsFromTuple(TUPLE*, Array<Operand,64>&):
// the symbols a leaf stands for (a points-at set stands for all its members)
#pragma inline_depth(0)
void __fastcall CSymIdCallbackDefault_GetOperandsFromTuple(CSymIdCallbackDefault* self, TUPLE* t, ARR_OPERAND_64* out)
{
    unsigned char k = t->u.h.kind;
    if (k == TK_SYMSET) {
        unsigned pas = t->u.set.value;
        PASNODE* p;
        PASNODE* outer;
        if (pas >= NextPasIndex)
            pas = PASMap[pas - NextPasIndex].pas;
        p = PointsAtSets[pas];
        outer = 0;
        while (p) {
            SYM* s = p->sym;
            PASNODE* cur = p;
            if (s->kind == SK_12) {
                cur = s->pasList;
                if (!cur) { p = p->next; continue; }
                s = cur->sym;
                outer = p;
            }
            if (s->key < BESymTab->nextKey) {
                Operand o;
                o.id = s->key; o.f4 = 0;
                Array_Operand_64_Append(out, &o);
            }
            p = cur->next;
            if (!p) {
                if (!outer) return;
                p = outer->next;
                outer = 0;
            }
        }
    } else if (k != TK_CODEADDR && ((1 << k) & 0x380) == 0 && k != TK_EA && k != TK_INDIR && k != TK_REGSET &&
               (k != TK_REG || t->u.reg.sym != t->u.reg.reg)) {
        SYM* s = t->u.sym.u.sym;
        if (s->key < BESymTab->nextKey) {
            Operand o;
            o.id = s->key; o.f4 = 0;
            Array_Operand_64_Append(out, &o);
        }
    }
}
#pragma inline_depth()

// @ 0x10cd23c0
// regs: self ecx, t stack. CSymIdCallbackDefault::GetDefsAndUsesForInstruction(t, defs, uses): the entry
// tuple defines its parameters; an instruction defines its dst leaves and uses its src leaves
void __fastcall CSymIdCallbackDefault_GetDefsAndUsesForInstruction(ISymIdCallback* self, TUPLE* t, ARR_OPERAND_64* defs, ARR_OPERAND_64* uses)
{
    CSymIdCallbackDefault* me = (CSymIdCallbackDefault*)self;
    TUPLE* l;
    if (t->u.h.kind == TK_ENTRY) {
        for (l = (TUPLE*)AT32(t, 0x24); l; l = l->u.h.next)
            CSymIdCallbackDefault_GetOperandsFromTuple(me, l, defs);
    } else if ((t->u.h.iflags & 1) != 0) {
        for (l = t->u.instr.dst; l; l = l->u.h.next)
            CSymIdCallbackDefault_GetOperandsFromTuple(me, l, defs);
        for (l = t->u.instr.src; l; l = l->u.h.next)
            CSymIdCallbackDefault_GetOperandsFromTuple(me, l, uses);
    }
}

// ===================================================================================================================
// OptDbgNameSpace::CDbgInfoGenerator
// ===================================================================================================================

// @ 0x10cd2440
// regs: self edi, f eax, out ecx. CDbgInfoGenerator::CDbgInfoGenerator(FUNC*, DebugSOptimizedCodeSymbols*)
CDbgInfoGenerator* __fastcall CDbgInfoGenerator_CDbgInfoGenerator(CDbgInfoGenerator* self, FUNC* f, DBGSYMS* out)
{
    self->out = out;
    self->vt = &CDbgInfoGenerator_vftable;
    self->func = f;
    CControlGraph_CControlGraph(&self->graph, f, (ISymIdCallback*)&self->defcb);
    StringTable_StringTable(&self->strtab);
    HA_SYM_FixedSizeArray(&self->syms, 0x100, 0);
    memset(self->syms.b.ptr, 0, self->syms.nrows * 0xc);
    self->syms.used = 0;
    SymSet_SymSet(&self->curLive);
    FSA_TUP4096_FixedSizeArray(&self->lastUse, BESymTab->nextKey, 0);
    self->defcb.vt = &CSymIdCallbackDefault_vftable;
    self->defcb.scratch.b.owned = 0;
    self->defcb.scratch.b.len = 0;
    self->defcb.scratch.count = 0;
    self->defcb.scratch.b.cap = 0x200;
    self->defcb.scratch.b.ptr = (u8*)self->defcb.scratch.inl;
    return self;
}

// @ 0x10cd24f0
// regs: self ?. ProcessBlockEnd(block, liveOut): the walk of the block starts: everything live out is live
// at the block's last tuple
// [codegen 5] the original keeps Reset/Add/Iterator ctor/Next out of line; stop LTCG inlining them here
#pragma inline_depth(0)
void __fastcall CDbgInfoGenerator_ProcessBlockEnd(ILivenessCallback* cbp, unsigned dummy, const CControlBlock* b, const SymSet* live)
{
    CDbgInfoGenerator* self = (CDbgInfoGenerator*)cbp;
    SymSetIterator it, end;
    SymSet_Reset(&self->curLive);
    SymSet_Iterator_Iterator(&it, (SymSet*)live, 0);
    for (;;) {
        SymSet_Iterator_Iterator(&end, (SymSet*)live, ((SymSet*)live)->ids.count);
        if (it.pos >= end.pos) break;
        {
            unsigned id = ((u32*)((SymSet*)live)->ids.b.ptr)[it.pos];
            SymSet_Add(&self->curLive, id);
            ((TUPLE**)self->lastUse.b.ptr)[id] = b->last;
        }
        SymSet_Iterator_Next(&it);
    }
}
#pragma inline_depth()

// @ 0x10cd2590
// regs: self ?. ProcessBlockStart(block, liveIn): the walk of the block ended: every symbol live here that is
// still live in the set closes an instance from the block's start to where it was last seen
// [codegen 5] keep Reset/iterator ctor/Next and GenerateLiveInstance out of line as in the original
#pragma inline_depth(0)
void __fastcall CDbgInfoGenerator_ProcessBlockStart(ILivenessCallback* cbp, unsigned dummy, const CControlBlock* b, const SymSet* live)
{
    CDbgInfoGenerator* self = (CDbgInfoGenerator*)cbp;
    SymSet* cur = &self->curLive;
    SymSet* in = (SymSet*)live;
    SymSetIterator it, end;
    SymSet_Iterator_Iterator(&it, cur, 0);
    for (;;) {
        SymSet_Iterator_Iterator(&end, cur, cur->ids.count);
        if (it.pos >= end.pos) break;
        {
            unsigned id = ((u32*)cur->ids.b.ptr)[it.pos];
            if ((((u32*)in->bits.b.ptr)[id >> 5] & (1u << (id & 31))) != 0) {
                Operand op;
                op.id = ((u32*)self->curLive.ids.b.ptr)[it.pos];
                op.f4 = 0;
                CDbgInfoGenerator_GenerateLiveInstance(self, b, &op, b->first, ((TUPLE**)self->lastUse.b.ptr)[op.id]);
            }
        }
        SymSet_Iterator_Next(&it);
    }
}
#pragma inline_depth()

// @ 0x10cd2680
// regs: self ?. ProcessLiveVars(block, t, defs, uses, live): a def of a symbol that is live closes the
// instance at t; a use of a symbol not live starts one (remembering t)
void __fastcall CDbgInfoGenerator_ProcessLiveVars(ILivenessCallback* cbp, const CControlBlock* b, TUPLE* t,
                                                  const ARR_OPERAND_64* defs, const ARR_OPERAND_64* uses, const SymSet* live)
{
    CDbgInfoGenerator* self = (CDbgInfoGenerator*)cbp;
    unsigned i;
    for (i = 0; i < defs->count; i++) {
        Operand* d = &((Operand*)defs->b.ptr)[i];
        unsigned id = d->id;
        unsigned bit = 1u << (id & 31);
        if ((((u32*)live->bits.b.ptr)[id >> 5] & bit) != 0) {
            unsigned old;
            CDbgInfoGenerator_GenerateLiveInstance(self, b, d, t, ((TUPLE**)self->lastUse.b.ptr)[id]);
            old = ((u32*)self->curLive.bits.b.ptr)[id >> 5];
            ((u32*)self->curLive.bits.b.ptr)[id >> 5] = ~bit & old;
            if ((old & bit) != 0) {
                self->curLive.clean = 0;
                self->curLive.nvalid--;
            }
        }
    }
    for (i = 0; i < uses->count; i++) {
        unsigned id = ((Operand*)uses->b.ptr)[i].id;
        unsigned bit = 1u << (id & 31);
        if ((((u32*)live->bits.b.ptr)[id >> 5] & bit) == 0) {
            unsigned old = ((u32*)self->curLive.bits.b.ptr)[id >> 5];
            ((u32*)self->curLive.bits.b.ptr)[id >> 5] = old | bit;
            if ((old & bit) == 0) {
                GbPush(&self->curLive.ids.b, &id, 4);
                self->curLive.ids.count++;
                self->curLive.nvalid++;
                if (self->curLive.nvalid < self->curLive.ids.count >> 1)
                    SymSet_CompressRgSymIds(&self->curLive);
            }
            ((TUPLE**)self->lastUse.b.ptr)[id] = t;
        } else if ((((u32*)self->curLive.bits.b.ptr)[id >> 5] & bit) == 0) {
            SymSet_Add(&self->curLive, id);
            ((TUPLE**)self->lastUse.b.ptr)[id] = t;
        }
    }
}

// @ 0x10cd28d0
// regs: self ecx(blk), t1/t2 stack. CDbgInfoGenerator::GenerateLiveInstance(block, operand, t1, t2): the
// symbol is live from t1 to t2 (t1 is the later one when walking backwards); record it, named by its defining
// definition's program string
void __fastcall CDbgInfoGenerator_GenerateLiveInstance(CDbgInfoGenerator* self, const CControlBlock* b, const Operand* op,
                                                       TUPLE* t1, TUPLE* t2)
{
    TUPLE* def;
    SYM* base;
    SSR* ssr;
    STR256 prog;
    unsigned strId;
    unsigned char ok;
    SYMBOL* sym1;
    SYMBOL* sym2;
    unsigned off1, off2;
    CDbgSymbol* ds;

    if (op->f4 == 0) {
        DEFPAIR p;
        if (t1 != b->first) return;
        p.key = op->id;
        p.tuple = 0;
        p.aux = 0;
        if (!(unsigned char)HA_DEF_Find((HA_DEF*)&b->inDefs, &p, &p, 0) || p.aux == 0) return;
        def = (TUPLE*)(unsigned)p.aux;      // the definition's operand aux word is the tuple's leaf [I]
    } else
        def = (TUPLE*)(unsigned)op->f4;
    base = ((SYM*)AT32(def, 0x18))->base;
    ssr = base ? base->ssr : 0;
    if (!ssr || AT32(ssr, 4) == 0) return;   // orig tests ssr+4 (name), not feType +0x2c
    if (!(AT8(ssr, 0x31) == 0 || AT8(ssr, 0x31) == '$')) return;
    prog.b.ptr = (u8*)prog.inl;
    prog.b.len = 0;
    prog.b.cap = 0x100;
    prog.b.owned = 0;
    prog.count = 0;
    String_Append(&prog, "");
    ok = CDbgInfoGenerator_GetProgramStringForDefn(self, def, &prog);
    if (ok) {
        strId = DbgAddStringToStringTable((const char*)prog.b.ptr);
        if (CControlGraph_GetOffsetForInstruction(&self->graph, t1, &sym1, &off1) &&
            CControlGraph_GetOffsetForInstruction(&self->graph, t2, &sym2, &off2)) {
            unsigned a, e;
            a = off1;
            if ((t1->u.h.iflags & 1) != 0) a += t1->u.instr.i.seqno & 0xff;
            e = off2;
            if ((t2->u.h.iflags & 1) != 0) e += t2->u.instr.i.seqno & 0xff;
            if (a == e) e = a + 1;
            ds = CDbgInfoGenerator_GetDbgSymbolForSymid(self, op->id);
            CDbgSymbol_AddLiveRanges(ds, strId, sym1, a, e);
        }
    }
    GB_FREE(&prog.b);
}

// @ 0x10cd2a70
// regs: self edi?, s esi. GetProgramStringForDefn(t, String&): the "$V1 <n> =" / "$V2 $TO <n> + =" program
// that tells the debugger where the value lives (a register-relative or stack-relative frame offset)
unsigned char __fastcall CDbgInfoGenerator_GetProgramStringForDefn(CDbgInfoGenerator* self, TUPLE* leaf, STR256* s)
{
    char buf[32];
    // try: switch spelling (codegen 6.4) for the TK_SYM/TK_DATAADDR and TK_REG cases
    switch (leaf->u.h.kind) {
    case 2: case 3: {                                   // a frame slot
        int o;
        String_Append(s, "$V2 $TO ");                     // orig appends before loading the offset
        o = leaf->u.sym.u.sym->offset;
        if (o < 0) {
            _itoa_s(-o, buf, 0x20, 10);
            String_Append(s, buf);
            String_Append(s, " - =");
        } else {
            _itoa_s(o, buf, 0x20, 10);
            String_Append(s, buf);
            String_Append(s, " + =");
        }
        return 1;
    }
    case 1: {                                          // a register
        unsigned v = (unsigned short)(((SYM*)leaf->u.reg.reg)->key + 0x10);
        if (v != 0) {
            _itoa_s(v, buf, 0x20, 10);
            String_Append(s, "$V1 ");
            String_Append(s, buf);
            String_Append(s, " =");
            return 1;
        }
        break;
    }
    }
    return 0;
}

// @ 0x10cd2b80
// regs: ty eax. CVTypeForBEType(unsigned): the CodeView basic type of a back-end type's size class
unsigned long __fastcall CVTypeForBEType(unsigned ty)
{
    switch (ty & 0xfff) {
    case 1:  return 0x69;       // T_UCHAR-ish (1 byte)
    case 2:  return 0x73;       // 2 bytes
    default: return 0x75;       // T_UINT4
    case 6:  return 0x575;      // 6 bytes
    case 8:  return 0x77;       // 8 bytes
    }
}

// @ 0x10cd2be0
// regs: self ebp(ecx), symid stack. CDbgInfoGenerator::GetDbgSymbolForSymid(symid): the CDbgSymbol of a
// back-end symbol, created (with its base symbol as parent when it is a member of an equivalence class) on first use
#pragma inline_depth(0)
CDbgSymbol* __fastcall CDbgInfoGenerator_GetDbgSymbolForSymid(CDbgInfoGenerator* self, unsigned symid)
{
    SYM* sym = &BESymTab->keyMap[symid >> 5]->slot[symid & 31];
    SYM* base = sym->base;
    SSR* ssr = base->ssr;
    char* name;
    SYMPAIR p;
    unsigned idx;
    unsigned type;
    unsigned flags;
    CDbgSymbol* parent;
    unsigned offset;
    CDbgSymbol* ds;

    if (ssr == 0) name = SymName(base);
    else name = und_name_aux(ssr, 0, 1);
    p.key = symid;
    p.sym = 0;
    if (HA_SYM_Find(&self->syms, &p, &p, 0))
        return p.sym;
    if (ssr == 0) { type = 0x75; flags = 0; }
    else {
        type = SSR_TYPIND(ssr);
        if (type == 0) type = 0x75;
        flags = (SSR_CLS(ssr) == 1 && (SSR_FLAGS37(ssr) & 0x1c000) == 0xc000) ? 1 : 0;
    }
    flags = (ssr == 0) << 2 | (flags & 1);
    parent = 0;
    offset = 0;
    if (symid != base->key) {
        parent = CDbgInfoGenerator_GetDbgSymbolForSymid(self, base->key);
        flags |= 0x10;
        parent->flags |= 8;
        offset = sym->offset - base->offset;
        type = CVTypeForBEType(sym->ty);
    }
    ds = (CDbgSymbol*)getmem(0, 0xa54);
    if (ds) ds = CDbgSymbol_CDbgSymbol(ds, symid, name, type, flags, parent, offset);
    p.key = symid;
    p.sym = ds;
    if (!HA_SYM_Find(&self->syms, &p, 0, &idx))
        HA_SYM_Add(&self->syms, &p, &idx);
    if (parent != 0)
        Array_U32_256_Append(&parent->children, (const u32*)&ds);
    return ds;
}
#pragma inline_depth()

// @ 0x10cd2dc0
// regs: self stack. GenerateSLocalSyms(): an S_LOCAL record for every variable met
void __fastcall CDbgInfoGenerator_GenerateSLocalSyms(CDbgInfoGenerator* self)
{
    unsigned i;
    for (i = 0; i < self->syms.nrows; i++) {
        SYMROW* row = (SYMROW*)self->syms.b.ptr + i;
        CDbgSymbol* s;
        if (row->state != STATE_USED) continue;
        s = row->p.sym;
        if (s->parent == 0)
            CDbgInfoGenerator_GenerateLocalSym(self, row->p.key, s->type, s->flags, 0, 0, (const char*)s->name.b.ptr);
        else
            CDbgInfoGenerator_GenerateLocalSym(self, row->p.key, s->type, s->flags, s->parent->symid, s->offset,
                                               (const char*)s->name.b.ptr);
    }
}

// @ 0x10cd2ed0
// regs: self ?. GenerateSDefRangeSyms(): per variable, sort its live instances by program string and write a
// DEFRANGE record per string (S_DEFRANGE for one range, S_DEFRANGE2 for several)
void __fastcall CDbgInfoGenerator_GenerateSDefRangeSyms(CDbgInfoGenerator* self)
{
    unsigned si;
    for (si = 0; si < self->syms.nrows; si++) {
        SYMROW* srow = (SYMROW*)self->syms.b.ptr + si;
        CDbgSymbol* ds;
        unsigned symid;
        GBUF sorted;
        u8 sortedInl[0x400];
        unsigned nsorted;
        GBUF cur;
        u8 curInl[0x280];
        unsigned i, ncur;
        unsigned strId;
        SYMBOL* sym;
        if (srow->state != STATE_USED) continue;
        ds = srow->p.sym;
        symid = srow->p.key;
        sorted.ptr = sortedInl; sorted.len = 0; sorted.cap = 0x400; sorted.owned = 0;
        nsorted = 0;
        for (i = 0; i < ds->live.nrows; i++) {
            LIROW* row = (LIROW*)ds->live.b.ptr + i;
            LIVERANGE r;
            if (row->state != STATE_USED) continue;
            r.sym = row->v.sym; r.strId = row->v.strId; r.start = row->v.start; r.end = row->v.end;
            GbPush(&sorted, &r, 16);
            nsorted++;
        }
        qsort(sorted.ptr, nsorted, 16, SortedArray_LiveRange_Compare);
        cur.ptr = curInl; cur.len = 0; cur.cap = 0x280; cur.owned = 0;
        ncur = 0;
        strId = 0;
        sym = 0;
        for (i = 0; i < nsorted; i++) {
            LIVERANGE* r = (LIVERANGE*)sorted.ptr + i;
            CVRANGE10 cv;
            if (strId != r->strId) {
                if (ncur >= 2)
                    CDbgInfoGenerator_GenerateDefRange2Sym(self, ncur, symid, (CVRANGE10*)cur.ptr, strId, sym);
                else if (ncur == 1) {
                    CVRANGE10* c0 = (CVRANGE10*)cur.ptr;
                    CV_lvar_addr_range rg;
                    rg.offStart = c0->offStart; rg.isectStart = c0->isectStart; rg.cbRange = c0->cbRange;
                    CDbgInfoGenerator_GenerateDefRangeSym(self, symid, rg, strId, sym);
                }
                cur.len = 0;
                ncur = 0;
            }
            sym = r->sym;
            strId = r->strId;
            cv.offStart = r->start;
            cv.isectStart = 0;
            cv.cbRange = r->end - r->start;
            GbPush(&cur, &cv, 10);
            ncur++;
        }
        if (nsorted != 0) {
            if (ncur >= 2)
                CDbgInfoGenerator_GenerateDefRange2Sym(self, ncur, symid, (CVRANGE10*)cur.ptr, strId, sym);
            else if (ncur == 1) {
                CVRANGE10* c0 = (CVRANGE10*)cur.ptr;
                CV_lvar_addr_range rg;
                rg.offStart = c0->offStart; rg.isectStart = c0->isectStart; rg.cbRange = c0->cbRange;
                CDbgInfoGenerator_GenerateDefRangeSym(self, symid, rg, strId, sym);
            }
            GB_FREE(&cur);
        }
        GB_FREE(&sorted);
    }
}

// @ 0x10cd33d0
// regs: self esi. GenerateProcSym(): the S_GPROC32 / S_LPROC32 record of the function itself
void __fastcall CDbgInfoGenerator_GenerateProcSym(CDbgInfoGenerator* self)
{
    SSR_FUNC* e = self->func->entry;
    char* name = und_name_aux((SSR*)e, 0, 1);
    unsigned n = (unsigned)strlen(name) + 1;
    PROC_REC rec;
    u32 offv = 0;
    u8 tail[3];
    unsigned flags10;
    DBGSYMS* w = self->out;
    rec.pParent = 0; rec.pEnd = 0; rec.pNext = 0;
    rec.len = (u16)(n + 0x25);
    rec.type = (u16)(0x1110 - ((SSR_FLAGS37(e) & 0x1e0) != 0xa0));
    rec.cbProc = SSRF_LEN(e);
    rec.dbgStart = SSRF_DBGSTART(e);
    rec.dbgEnd = SSRF_DBGEND(e);
    rec.typind = SSR_TYPIND(e);
    flags10 = ((u8)~(u8)(self->func->flags >> 10) & 0xff01) << 16 | 0x800000;
    GbPush(&w->sym, &rec, 0x20);
    w->symSize += 0x20;
    RelAppend(w, 0, w->symSize, e);
    tail[0] = 0; tail[1] = 0; tail[2] = (u8)(flags10 >> 16);
    GbPush(&w->sym, &offv, 4);
    GbPush(&w->sym, tail, 3);
    w->symSize += 7;
    GbPush(&w->sym, name, n);
    w->symSize += n;
}

// @ 0x10cd3550
// regs: self ebp, 7 stack dwords. GenerateLocalSym(symid, type, flags, parentId, offset, name): the
// S_LOCAL-style record (0x1133) with the variable's name
void __fastcall CDbgInfoGenerator_GenerateLocalSym(CDbgInfoGenerator* self, unsigned symid, unsigned type, unsigned flags,
                                                   unsigned parentId, unsigned off, const char* name)
{
    LOCAL_REC rec;
    unsigned n = (unsigned)strlen(name) + 1;
    DBGSYMS* w = self->out;
    memset(&rec, 0, sizeof(rec));
    rec.len = (u16)(n + 0x20);
    rec.type = 0x1133;
    rec.a = type;
    rec.b = symid;
    rec.flags = (u16)flags;
    rec.c = parentId;
    rec.d = off;
    GbPush(&w->sym, &rec, 0x22);
    w->symSize += 0x22;
    GbPush(&w->sym, name, n);
    w->symSize += n;
}

// @ 0x10cd3630
// regs: self esi, symid/range/strId/sym stack. GenerateDefRangeSym: one S_DEFRANGE (0x1134) record
void __fastcall CDbgInfoGenerator_GenerateDefRangeSym(CDbgInfoGenerator* self, unsigned symid, CV_lvar_addr_range range,
                                                      unsigned strId, SYMBOL* sym)
{
    DEFRANGE_REC rec;
    CVRANGE10 cv;
    DBGSYMS* w = self->out;
    rec.len = 0x14;
    rec.type = 0x1134;
    rec.symid = symid;
    rec.strId = strId;
    GbPush(&w->sym, &rec, 0xc);
    w->symSize += 0xc;
    RelAppend(w, 0, w->symSize, sym);
    cv.offStart = range.offStart; cv.isectStart = range.isectStart; cv.cbRange = range.cbRange;
    GbPush(&w->sym, &cv, 10);
    w->symSize += 10;
}

// @ 0x10cd3700
// regs: self ?, count eax. GenerateDefRange2Sym: one S_DEFRANGE2 (0x1135) record followed by `count` ranges,
// each with a section-relative relocation against sym
void __fastcall CDbgInfoGenerator_GenerateDefRange2Sym(CDbgInfoGenerator* self, unsigned count, unsigned symid,
                                                       CVRANGE10* ranges, unsigned strId, SYMBOL* sym)
{
    DEFRANGE2_REC rec = {0};
    DBGSYMS* w = self->out;
    unsigned i;
    rec.len = (u16)(count * 10 + 0xc);
    rec.type = 0x1135;
    rec.symid = symid;
    rec.strId = strId;
    rec.count = (u16)count;
    GbAppend0(&w->sym, &rec, 0xe, 0);
    w->symSize += 0xe;
    for (i = 0; i < count; i++) {
        RelAppend(w, 0, w->symSize, sym);
        GbAppend0(&w->sym, ranges + i, 10, 0);
        w->symSize += 10;
    }
}

// ===================================================================================================================
// CPPCollectionClasses templates instantiated in optdbg.obj
// ===================================================================================================================

// @ 0x10cd3870
// regs: self esi, s stack. String<Pool0>::Append(const char*): append, keeping one trailing NUL
void __fastcall String_Append(STR256* self, const char* s)
{
    char c;
    if (self->count != 0 && self->b.ptr[self->b.len - 1] == 0) {
        self->b.len = self->count - 1;
        self->count = self->count - 1;
    }
    while ((c = *s) != 0) {
        GbPush(&self->b, &c, 1);
        self->count++;
        s++;
    }
    c = 0;
    GbPush(&self->b, &c, 1);
    self->count++;
}

// @ 0x10cd39f0
// regs: self esi. StringTable<Pool0>::StringTable(): one empty string (a NUL) and offset 0
#pragma inline_depth(0)
STRTAB0* __fastcall StringTable_StringTable(STRTAB0* self)
{
    u8 zero8 = 0;
    u32 zero32 = 0;
    self->chars.owned = 0;
    self->chars.len = 0;
    self->chars.cap = 0x1000;
    self->charsSize = 0;
    self->chars.ptr = self->cinl;
    self->idx.b.owned = 0;
    self->idx.b.len = 0;
    self->idx.b.cap = 0x400;
    self->idx.b.ptr = (u8*)self->idx.inl;
    self->idx.count = 0;
    Array_U8_4096_Append((ARR4K*)&self->chars, &zero8);
    Array_U32_256_Append(&self->idx, &zero32);
    return self;
}
#pragma inline_depth()

// @ 0x10cd3a60
// regs: self esi, nbits eax. BitSet<unsigned long,256>::SetSize(nbits): clear, resized to hold nbits
void __fastcall BitSet_SetSize(BITSET* self, unsigned nbits)
{
    unsigned nwords = (nbits + 31) >> 5;
    unsigned bytes = nwords * 4;
    unsigned cap = self->b.cap;
    if (cap >= bytes) {
        memset(self->b.ptr, 0, bytes);
        self->b.len = bytes;
        self->nwords = nwords;
        return;
    } else {
        void* p = PMA0_AllocBytes(bytes);
        self->b.cap = bytes;
        memset(p, 0, bytes);
        GB_FREE(&self->b);
        self->b.len = bytes;
        self->b.ptr = (u8*)p;
        self->nwords = nwords;
        self->b.owned = 1;
    }
}

// the Array<T,N>::Append all four sizes share: store when it fits, else grow (GrowableBuffer::Grow + Append)
#define ARRAY_APPEND_BODY(self, v, T)                                                                               \
    if ((self)->b.len + sizeof(T) <= (self)->b.cap) {                                                               \
        memcpy((self)->b.ptr + (self)->b.len, (v), sizeof(T));                                                      \
        (self)->b.len += sizeof(T);                                                                                 \
        (self)->count++;                                                                                            \
        return;                                                                                                     \
    }                                                                                                               \
    GbGrow0(&(self)->b, sizeof(T));                                                                                 \
    GbAppend0(&(self)->b, (v), sizeof(T), 0);                                                                       \
    (self)->count++;

// @ 0x10cd3ad0
// regs: self eax, v edi. Array<unsigned long,64>::Append(const unsigned long&)
void __fastcall Array_U32_64_Append(ARR_U32_64* self, const u32* v)
{
    ARRAY_APPEND_BODY(self, v, u32)
}

// @ 0x10cd3b30
// regs: self eax, v edi. Array<Operand,64>::Append(const Operand&)
void __fastcall Array_Operand_64_Append(ARR_OPERAND_64* self, const Operand* v)
{
    ARRAY_APPEND_BODY(self, v, Operand)
}

// @ 0x10cd3b90
// regs: self eax, v edi. Array<unsigned int,256>::Append(const unsigned int&); the same code is
// Array<CDbgSymbol*,256>::Append(CDbgSymbol* const&) (identical COMDAT folded)
void __fastcall Array_U32_256_Append(ARR_U32_256* self, const u32* v)
{
    ARRAY_APPEND_BODY(self, v, u32)
}

// @ 0x10cd3bf0
// regs: self eax, key ?, value ?. MapBuckets<TUPLE*,unsigned,1024,16>::Add(key, value): append value to the
// bucket (an Array<unsigned,16>) of key, creating it
#pragma inline_depth(0)
void __fastcall MapBuckets_Add(HA_TUP* self, TUPLE* const* key, const u32* value)
{
    TUPPAIR p;
    unsigned idx;
    ARR_U32_16* arr;
    p.key = *key;
    p.arr = 0;
    if (HA_TUP_Find(self, &p, &p, 0)) {
        Array_U32_16_Append(p.arr, value);
        return;
    }
    arr = (ARR_U32_16*)getmem(0, 0x54);
    if (arr) {
        arr->b.owned = 0;
        arr->b.len = 0;
        arr->b.cap = 0x40;
        arr->b.ptr = (u8*)arr->inl;
        arr->count = 0;
    }
    p.key = *key;
    p.arr = arr;
    if (!HA_TUP_Find(self, &p, 0, &idx))
        HA_TUP_Add(self, &p, &idx);
    Array_U32_16_Append(arr, value);
}
#pragma inline_depth()

// @ 0x10cd3cb0
// regs: self eax, v edi. Array<unsigned char,4096>::Append(const unsigned char&); the same code is
// Array<char,4096>::Append(const char*, unsigned) (identical COMDAT folded, so n == 1 here)
__declspec(noinline) void __fastcall Array_U8_4096_Append(ARR4K* self, const u8* v)
{
    const u8 c = *v;
    if (self->b.len + sizeof(u8) <= self->b.cap) {
        memcpy(self->b.ptr + self->b.len, &c, sizeof(u8));
        self->b.len += sizeof(u8);
        self->count++;
        return;
    }
    GbGrow0(&self->b, sizeof(u8));
    GbAppend0(&self->b, &c, sizeof(u8), 0);
    self->count++;
}

// @ 0x10cd3d00
// regs: this eax, key stack, idx stack. HashedArray<LiveInstance,64,CRCHash>::Find(const LiveInstance&, unsigned* idx)
// (the 15.00 name has a third parameter that every caller passes as 0); hash = the two words at +4 of the instance,
// rows match on the first three
unsigned char __fastcall HA_LI_Find(HA_LI* h, const LiveInstance* key, unsigned* idx)
{
    static unsigned (__cdecl *pfnSig)(const void*, unsigned, unsigned) =
        (unsigned (__cdecl*)(const void*, unsigned, unsigned))SigForPbCb;
    unsigned i, start, n, r;
    if (idx) *idx = HA_NONE;
    start = pfnSig(&key->strId, 8, 0) % h->nrows;
    n = h->nrows;
    for (i = start; i < n + start; i++) {
        LIROW* row;
        r = i % n;
        row = (LIROW*)h->b.ptr + r;
        if (row->state == STATE_USED) {
            if (row->v.sym == key->sym && row->v.strId == key->strId && row->v.start == key->start) {
                if (idx) *idx = r;
                return 1;
            }
        } else {
            if (idx && *idx == HA_NONE) *idx = r;
            if (row->state != STATE_DEAD) return 0;
        }
        n = h->nrows;
    }
    return 0;
}

// @ 0x10cd3dd0
// regs: this eax, inst edi, idx ebx. HashedArray<LiveInstance,64,CRCHash>::Add(const LiveInstance&, unsigned* idx)
void __fastcall HA_LI_Add(HA_LI* h, const LiveInstance* inst, unsigned* idx)
{
    HA_ADD_BODY(HA_LI, LIROW, HA_LI_ExtendTable, HA_LI_Find(h, inst, idx);, v, *inst)
}

// @ 0x10cd3e40 HA_LI_FixedSizeArrayR
// regs: this esi. FixedSizeArray<HashedArray<LiveInstance,64>::Row,64>::FixedSizeArray(unsigned n, bool)
NOINL HA_LI* __fastcall HA_LI_FixedSizeArrayR(HA_LI* h, unsigned nrows, int zero)
{
    FSA_CTOR_BODY(HA_LI, LIROW, 64)
    return h;
}

// @ 0x10cd3eb0
// regs: this eax. HashedArray<Map<ulong,DefinitionInfo,16>::Pair,16,PairHash>::Find(key, out, idx)
unsigned char __fastcall HA_DEF_Find(HA_DEF* h, const DEFPAIR* key, DEFPAIR* out, unsigned* idx)
{
    HA_FIND_BODY(HA_DEF, DEFROW, p, key, 4, (row->p.key == key->key), if (out) *out = row->p;)
}

// @ 0x10cd3f80
// regs: this eax. HashedArray<Map<TUPLE*,CInstrInfo,1024>::Pair,1024,PairHash>::Find(key, out, idx)
unsigned char __fastcall HA_INSTR_Find(HA_INSTR* h, const INSTRPAIR* key, INSTRPAIR* out, unsigned* idx)
{
    unsigned i, start, n, r;
    if (idx) *idx = HA_NONE;
    start = ((unsigned (__cdecl*)(const void*, unsigned, unsigned))SigForPbCb)(key, 4, 0) % h->nrows;
    n = h->nrows;
    for (i = start; i < n + start; i++) {
        INSTRROW* row;
        r = i % n;
        row = (INSTRROW*)h->b.ptr + r;
        if (row->state == STATE_USED) {
            if (row->p.key == key->key) {
                if (out) *out = row->p;
                if (idx) *idx = r;
                return 1;
            }
        } else {
            if (idx && *idx == HA_NONE) *idx = r;
            if (row->state != STATE_DEAD) return 0;
        }
        n = h->nrows;
    }
    return 0;
}

// @ 0x10cd4050
// regs: this eax. HashedArray<Map<ulong,CDbgSymbol*,256>::Pair,256,PairHash>::Find(key, out, idx)
unsigned char __fastcall HA_SYM_Find(HA_SYM* h, const SYMPAIR* key, SYMPAIR* out, unsigned* idx)
{
    static unsigned (__cdecl *pfnSig)(const void*, unsigned, unsigned) =
        (unsigned (__cdecl*)(const void*, unsigned, unsigned))SigForPbCb;
    unsigned i, start, n, r;
    if (idx) *idx = HA_NONE;
    start = pfnSig(key, 4, 0);
    _ReadWriteBarrier();
    start %= h->nrows;
    n = h->nrows;
    for (i = start; i < n + start; i++) {
        SYMROW* row;
        r = i % n;
        row = (SYMROW*)h->b.ptr + r;
        if (row->state == STATE_USED) {
            if (row->p.key == key->key) {
                if (out) *out = row->p;
                if (idx) *idx = r;
                return 1;
            }
        } else {
            if (idx && *idx == HA_NONE) *idx = r;
            if (row->state != STATE_DEAD) return 0;
        }
        n = h->nrows;
    }
    return 0;
}

void __fastcall HA_SYM_begin(HA_SYM* h, HA_SYM_ITER* it)
{
    SYMROW* rows = (SYMROW*)h->b.ptr;
    int n = h->nrows;
    it->pos = 0;
    it->nrows = n;
    it->rows = rows;
    while (rows[it->pos].state != STATE_USED) {
        it->pos++;
        if (n <= it->pos) break;
    }
}

// @ 0x10cd4160
// regs: this esi. FixedSizeArray<TUPLE*,4096>::FixedSizeArray(unsigned n, bool)
void __fastcall FSA_TUP4096_FixedSizeArray(FSA_TUP4096* h, unsigned n, int zero)
{
    unsigned bytes = n * 4;
    h->b.owned = 0;
    h->b.len = 0;
    h->b.cap = 0x4000;
    h->b.ptr = (u8*)h->inl;
    h->count = 0;
    if (bytes > 0x4000) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p;
        h->b.owned = 1;
    }
    h->b.len = bytes;
    h->count = n;
}

// @ 0x10cd41d0
// regs: self eax, v edi. Array<unsigned int,16>::Append(const unsigned int&)
void __fastcall Array_U32_16_Append(ARR_U32_16* self, const u32* v)
{
    ARRAY_APPEND_BODY(self, v, u32)
}

// @ 0x10cd4220
// SortedArray<LiveRange,64>::Compare(const void*, const void*): order by the program string id (+4)
int __cdecl SortedArray_LiveRange_Compare(const void* a, const void* b)
{
    if (((const LIVERANGE*)a)->strId < ((const LIVERANGE*)b)->strId) return -1;
    return ((const LIVERANGE*)a)->strId != ((const LIVERANGE*)b)->strId;
}

// @ 0x10cd4240
// regs: this ?, newn stack. HashedArray<LiveInstance,64,CRCHash>::ExtendTable(unsigned)
void __fastcall HA_LI_ExtendTable(HA_LI* h, unsigned newn)
{
    HA_LI tmp;
    unsigned bytes, i, oldn;
    unsigned where;
    LIROW* row;
    oldn = h->nrows;                          // try: capture oldn before the FSA call (codegen 4 order)
    HA_LI_FixedSizeArray(&tmp, oldn, 0);
    memcpy(tmp.b.ptr, h->b.ptr, oldn * sizeof(LIROW));
    bytes = newn * sizeof(LIROW);
    if (h->b.cap < bytes) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        memset(p, 0, bytes);
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p; h->b.owned = 1;
    } else memset(h->b.ptr, 0, bytes);
    h->b.len = bytes;
    h->nrows = newn;
    h->used = 0;
    for (i = 0; i < oldn; i++) {
        row = (LIROW*)tmp.b.ptr + i;
        if (row->state == STATE_USED) {
            if (!HA_LI_Find(h, &row->v, &where))
                HA_LI_Add(h, &row->v, &where);
        }
    }
    GB_FREE(&tmp.b);
}

// @ 0x10cd4380
// regs: this eax, pair edi, idx ?. HashedArray<Map<ulong,DefinitionInfo,16>::Pair,...>::Add(pair, idx)
void __fastcall HA_DEF_Add(HA_DEF* h, const DEFPAIR* p, unsigned* idx)
{
    HA_ADD_BODY(HA_DEF, DEFROW, HA_DEF_ExtendTable, HA_DEF_Find(h, p, 0, idx);, p, *p)
}

// @ 0x10cd4400 HA_DEF_FixedSizeArrayR
// regs: this esi. FixedSizeArray<HashedArray<Map<ulong,DefinitionInfo,16>::Pair,...>::Row,16>(unsigned n, bool)
NOINL HA_DEF* __fastcall HA_DEF_FixedSizeArrayR(HA_DEF* h, unsigned nrows, int zero)
{
    unsigned bytes;
    h->b.owned = 0; h->b.len = 0; h->b.cap = 16 * sizeof(DEFROW); h->b.ptr = (u8*)h->inl; h->nrows = 0;
    bytes = nrows * sizeof(DEFROW);
    if (bytes > 16 * sizeof(DEFROW)) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p; h->b.owned = 1;
    }
    h->b.len = bytes;
    h->nrows = nrows;
    return h;
}

// @ 0x10cd4460
// regs: this eax. HashedArray<Map<TUPLE*,CInstrInfo,1024>::Pair,...>::Add(pair, idx)
void __fastcall HA_INSTR_Add(HA_INSTR* h, const INSTRPAIR* p, unsigned* idx)
{
    HA_ADD_BODY(HA_INSTR, INSTRROW, HA_INSTR_ExtendTable, HA_INSTR_Find(h, p, 0, idx);, p, *p)
}

// @ 0x10cd44d0 HA_INSTR_FixedSizeArrayR
// regs: this esi. FixedSizeArray<HashedArray<Map<TUPLE*,CInstrInfo,1024>::Pair,...>::Row,1024>(unsigned n, bool)
NOINL HA_INSTR* __fastcall HA_INSTR_FixedSizeArrayR(HA_INSTR* h, unsigned nrows, int zero)
{
    unsigned bytes;
    h->b.owned = 0; h->b.len = 0; h->b.cap = 1024 * sizeof(INSTRROW); h->b.ptr = (u8*)h->inl; h->nrows = 0;
    bytes = nrows * sizeof(INSTRROW);
    if (bytes > 1024 * sizeof(INSTRROW)) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p; h->b.owned = 1;
    }
    h->b.len = bytes;
    h->nrows = nrows;
    return h;
}

// @ 0x10cd4530
// regs: this eax. HashedArray<Map<ulong,CDbgSymbol*,256>::Pair,...>::Add(pair, idx)
void __fastcall HA_SYM_Add(HA_SYM* h, const SYMPAIR* p, unsigned* idx)
{
    HA_ADD_BODY(HA_SYM, SYMROW, HA_SYM_ExtendTable, HA_SYM_Find(h, p, 0, idx);, p, *p)
}

// @ 0x10cd4590 HA_SYM_FixedSizeArrayR
// regs: this esi. FixedSizeArray<HashedArray<Map<ulong,CDbgSymbol*,256>::Pair,...>::Row,256>(unsigned n, bool)
NOINL HA_SYM* __fastcall HA_SYM_FixedSizeArrayR(HA_SYM* h, unsigned nrows, int zero)
{
    FSA_CTOR_BODY(HA_SYM, SYMROW, 256)
    return h;
}

// @ 0x10cd4600
// regs: this eax. HashedArray<Map<TUPLE*,Array<unsigned,16>*,1024>::Pair,1024,PairHash>::Find(key, out, idx)
unsigned char __fastcall HA_TUP_Find(HA_TUP* h, const TUPPAIR* key, TUPPAIR* out, unsigned* idx)
{
    static unsigned (__cdecl *pfnSig)(const void*, unsigned, unsigned) =
        (unsigned (__cdecl*)(const void*, unsigned, unsigned))SigForPbCb;
    unsigned i, start, n, r;
    if (idx) *idx = HA_NONE;
    start = pfnSig(key, 4, 0);
    _ReadWriteBarrier();
    start %= h->nrows;
    n = h->nrows;
    for (i = start; i < n + start; i++) {
        TUPROW* row;
        r = i % n;
        row = (TUPROW*)h->b.ptr + r;
        if (row->state == STATE_USED) {
            if (row->p.key == key->key) {
                if (out) *out = row->p;
                if (idx) *idx = r;
                return 1;
            }
        } else {
            if (idx && *idx == HA_NONE) *idx = r;
            if (row->state != STATE_DEAD) return 0;
        }
        n = h->nrows;
    }
    return 0;
}

// @ 0x10cd46d0
// regs: this esi. FixedSizeArray<HashedArray<Map<TUPLE*,Array<unsigned,16>*,1024>::Pair,...>::Row,1024>(unsigned n, bool)
NOINL void __fastcall HA_TUP_FixedSizeArray(HA_TUP* h, unsigned nrows, int zero)
{
    FSA_CTOR_BODY(HA_TUP, TUPROW, 1024)
}

// @ 0x10cd4740
// regs: this edi, newn stack. HashedArray<Map<ulong,DefinitionInfo,16>::Pair,...>::ExtendTable(unsigned)
void __fastcall HA_DEF_ExtendTable(HA_DEF* h, unsigned newn)
{
    HA_DEF tmp;
    unsigned bytes, i, oldn;
    unsigned where;
    DEFROW* row;
    oldn = h->nrows;                          // try: capture oldn before the FSA call (codegen 4 order)
    HA_DEF_FixedSizeArray(&tmp, oldn, 0);
    memcpy(tmp.b.ptr, h->b.ptr, oldn * sizeof(DEFROW));
    bytes = newn * sizeof(DEFROW);
    if (h->b.cap < bytes) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        memset(p, 0, bytes);
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p; h->b.owned = 1;
    } else memset(h->b.ptr, 0, bytes);
    h->b.len = bytes;
    h->nrows = newn;
    h->used = 0;
    for (i = 0; i < oldn; i++) {
        row = (DEFROW*)tmp.b.ptr + i;
        if (row->state == STATE_USED) {
            if (!(unsigned char)HA_DEF_Find(h, &row->p, 0, &where))
                HA_DEF_Add(h, &row->p, &where);
        }
    }
    GB_FREE(&tmp.b);
}

// @ 0x10cd4870
// regs: this ?, newn stack. HashedArray<Map<TUPLE*,CInstrInfo,1024>::Pair,...>::ExtendTable(unsigned)
void __fastcall HA_INSTR_ExtendTable(HA_INSTR* h, unsigned newn)
{
    HA_INSTR tmp;
    unsigned bytes, i, oldn;
    unsigned where;
    INSTRROW* row;
    oldn = h->nrows;                          // try: capture oldn before the FSA call (codegen 4 order)
    HA_INSTR_FixedSizeArray(&tmp, oldn, 0);
    memcpy(tmp.b.ptr, h->b.ptr, oldn * sizeof(INSTRROW));
    bytes = newn * sizeof(INSTRROW);
    if (h->b.cap < bytes) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        memset(p, 0, bytes);
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p; h->b.owned = 1;
    } else memset(h->b.ptr, 0, bytes);
    h->b.len = bytes;
    h->nrows = newn;
    h->used = 0;
    for (i = 0; i < oldn; i++) {
        row = (INSTRROW*)tmp.b.ptr + i;
        if (row->state == STATE_USED) {
            if (!HA_INSTR_Find(h, &row->p, 0, &where))
                HA_INSTR_Add(h, &row->p, &where);
        }
    }
    GB_FREE(&tmp.b);
}

// @ 0x10cd49b0
// regs: this ?, newn stack. HashedArray<Map<ulong,CDbgSymbol*,256>::Pair,...>::ExtendTable(unsigned)
void __fastcall HA_SYM_ExtendTable(HA_SYM* h, unsigned newn)
{
    HA_SYM tmp;
    unsigned bytes, i, oldn;
    unsigned where;
    SYMROW* row;
    oldn = h->nrows;                          // try: capture oldn before the FSA call (codegen 4 order)
    HA_SYM_FixedSizeArray(&tmp, oldn, 0);
    memcpy(tmp.b.ptr, h->b.ptr, oldn * sizeof(SYMROW));
    bytes = newn * sizeof(SYMROW);
    if (h->b.cap < bytes) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        memset(p, 0, bytes);
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p; h->b.owned = 1;
    } else memset(h->b.ptr, 0, bytes);
    h->b.len = bytes;
    h->nrows = newn;
    h->used = 0;
    for (i = 0; i < oldn; i++) {
        row = (SYMROW*)tmp.b.ptr + i;
        if (row->state == STATE_USED) {
            if (!HA_SYM_Find(h, &row->p, 0, &where))
                HA_SYM_Add(h, &row->p, &where);
        }
    }
    GB_FREE(&tmp.b);
}

// @ 0x10cd4ae0
// regs: this eax. HashedArray<Map<TUPLE*,Array<unsigned,16>*,1024>::Pair,...>::Add(pair, idx)
void __fastcall HA_TUP_Add(HA_TUP* h, const TUPPAIR* p, unsigned* idx)
{
    HA_ADD_BODY(HA_TUP, TUPROW, HA_TUP_ExtendTable, HA_TUP_Find(h, p, 0, idx);, p, *p)
}

// @ 0x10cd4b40
// regs: this ?, newn stack. HashedArray<Map<TUPLE*,Array<unsigned,16>*,1024>::Pair,...>::ExtendTable(unsigned)
void __fastcall HA_TUP_ExtendTable(HA_TUP* h, unsigned newn)
{
    HA_TUP tmp;
    unsigned bytes, i, oldn;
    unsigned where;
    TUPROW* row;
    oldn = h->nrows;                          // try: capture oldn before the FSA call (codegen 4 order)
    HA_TUP_FixedSizeArray(&tmp, oldn, 0);
    memcpy(tmp.b.ptr, h->b.ptr, oldn * sizeof(TUPROW));
    bytes = newn * sizeof(TUPROW);
    if (h->b.cap < bytes) {
        void* p = PMA0_AllocBytes(bytes);
        h->b.cap = bytes;
        memset(p, 0, bytes);
        GB_FREE(&h->b);
        h->b.ptr = (u8*)p; h->b.owned = 1;
    } else memset(h->b.ptr, 0, bytes);
    h->b.len = bytes;
    h->nrows = newn;
    h->used = 0;
    for (i = 0; i < oldn; i++) {
        row = (TUPROW*)tmp.b.ptr + i;
        if (row->state == STATE_USED) {
            if (!HA_TUP_Find(h, &row->p, 0, &where))
                HA_TUP_Add(h, &row->p, &where);
        }
    }
    GB_FREE(&tmp.b);
}

// @ 0x10cd4c70
// regs: this ?, changed stack. CControlGraph::DepthFirstSearch<bool, ProcessBlockForLiveVars>(bool*): a
// depth-first walk along successors from each block without predecessors; each block is updated (liveness from its
// successors) after its successors
void __fastcall CControlGraph_DepthFirstSearch_ProcessBlockForLiveVars(CControlGraph* self, unsigned char* changed)
{
    ARR_DFS_64 stack;
    BITSET visited;
    unsigned bi;
    unsigned sp;
    ARR_INIT(&stack);
    visited.b.ptr = (u8*)visited.inl;
    visited.b.len = 0x400;
    visited.b.cap = 0x400;
    visited.b.owned = 0;
    visited.nwords = 0x100;
    BitSet_SetSize(&visited, self->blocks.count);
    sp = 0;
    for (bi = 0; bi < self->blocks.count; bi++) {
        CControlBlock* root = ((CControlBlock**)self->blocks.b.ptr)[bi];
        DFSENT e;
        if (root->preds.count != 0) continue;
        e.id = root->id; e.next = 0;
        GbPush(&stack.b, &e, 8);
        sp++;
        while (sp != 0) {
            DFSENT* top = (DFSENT*)stack.b.ptr + (sp - 1);
            CControlBlock* b = ((CControlBlock**)self->blocks.b.ptr)[top->id];
            if (top->next < b->succs.count) {
                unsigned sid = ((CControlBlock**)b->succs.b.ptr)[top->next]->id;
                if ((((u32*)visited.b.ptr)[sid >> 5] & (1u << (sid & 31))) == 0) {
                    DFSENT n;
                    n.id = sid; n.next = 0;
                    GbPush(&stack.b, &n, 8);
                    ((u32*)visited.b.ptr)[sid >> 5] |= 1u << (sid & 31);
                    sp++;
                } else
                    top->next++;
            } else {
                unsigned char r = CControlBlock_UpdateLiveSetsFromSuccessors(b);
                *changed = (unsigned char)(*changed | r);
                sp--;
                stack.b.len = sp * 8;
                if (sp == 0) break;
                ((DFSENT*)stack.b.ptr + (sp - 1))->next++;
            }
        }
    }
    GB_FREE(&visited.b);
    GB_FREE(&stack.b);
}

// @ 0x10cd4fa0
// regs: this ?, changed stack. CControlGraph::BreadthFirstSearch<bool, ProcessBlockForReachingDefs>(bool*):
// a breadth-first walk from each block without predecessors, propagating reaching definitions block by block
void __fastcall CControlGraph_BreadthFirstSearch_ProcessBlockForReachingDefs(CControlGraph* self, unsigned char* changed)
{
    QUEUE_U32 q;
    BITSET visited;
    unsigned bi;
    q.b.ptr = (u8*)q.inl;
    q.b.len = 0x100;
    q.b.cap = 0x100;
    q.b.owned = 0;
    q.cap = 0x40;
    q.head = 0;
    q.tail = 0;
    q.count = 0;
    visited.b.ptr = (u8*)visited.inl;
    visited.b.len = 0x400;
    visited.b.cap = 0x400;
    visited.b.owned = 0;
    visited.nwords = 0x100;
    BitSet_SetSize(&visited, 0x100);
    for (bi = 0; bi < self->blocks.count; bi++) {
        CControlBlock* root = ((CControlBlock**)self->blocks.b.ptr)[bi];
        if (root->preds.count != 0) continue;
        if (q.count == q.cap) Queue_U32_Grow(&q);
        ((u32*)q.b.ptr)[q.tail] = root->id;
        q.count++;
        q.tail++;
        if (q.tail == q.cap) q.tail = 0;
        while (q.count != 0) {
            unsigned id = ((u32*)q.b.ptr)[q.head];
            q.count--;
            q.head++;
            if (q.head == q.cap) q.head = 0;
            if ((((u32*)visited.b.ptr)[id >> 5] & (1u << (id & 31))) == 0) {
                CControlBlock* b = ((CControlBlock**)self->blocks.b.ptr)[id];
                unsigned char r = CControlBlock_PropagateReachingDefinitions(b);
                unsigned k;
                *changed = (unsigned char)(*changed | r);
                ((u32*)visited.b.ptr)[id >> 5] |= 1u << (id & 31);
                for (k = 0; k < b->succs.count; k++) {
                    unsigned sid = ((CControlBlock**)b->succs.b.ptr)[k]->id;
                    if (q.count == q.cap) Queue_U32_Grow(&q);
                    ((u32*)q.b.ptr)[q.tail] = sid;
                    q.count++;
                    q.tail++;
                    if (q.tail == q.cap) q.tail = 0;
                }
            }
        }
    }
    GB_FREE(&visited.b);
    GB_FREE(&q.b);
}

// @ 0x10cd5220
// regs: self eax. Queue<unsigned int,64>::Grow(): double the ring buffer, moving the part from head to the old end up
void __fastcall Queue_U32_Grow(QUEUE_U32* self)
{
    unsigned oldcap = self->cap;
    unsigned bytes = oldcap << 3;
    unsigned oldhead;
    if (self->b.cap < bytes) {
        void* p = PMA0_AllocBytes(bytes);
        self->b.cap = bytes;
        memcpy(p, self->b.ptr, self->b.len);
        GB_FREE(&self->b);
        self->b.ptr = (u8*)p;
        self->b.owned = 1;
    }
    self->cap = oldcap * 2;
    oldhead = self->head;
    self->b.len = bytes;
    self->head = oldhead + oldcap;
    memcpy(self->b.ptr + (oldhead + oldcap) * 4, self->b.ptr + oldhead * 4, (oldcap - oldhead) * 4);
}

// vftables (.rdata 0x10d01a98 / 0x10d01aa8)
const struct ILivenessCallbackVtbl CDbgInfoGenerator_vftable = {
    CDbgInfoGenerator_ProcessBlockEnd, CDbgInfoGenerator_ProcessBlockStart, CDbgInfoGenerator_ProcessLiveVars
};
const struct ISymIdCallbackVtbl CSymIdCallbackDefault_vftable = {
    CSymIdCallbackDefault_GetDefsAndUsesForInstruction
};
