// p0id.obj: the preprocessor's identifier scanner and the identifier table: GetId reads an identifier at
// Current_char, GetIdRare handles the ones with trigraphs, line continuations, quotes or multibyte characters,
// LookupId / LookupHashedString intern a name in the hash table (PchS+0x24, 4096 buckets, move-to-front chains).
// c1.dll 0x10a069e0-0x10a07290, 7 rows. Status: src/c1/p0id.md.
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack

#define C1_FILE "p0id.c"

/* local declarations: to merge into the shared headers */

extern unsigned int Contmap[256];                    // 0x10a8bf10 character class bits (1,2: identifier chars, 0x100: rare)
extern unsigned char Charmap[256];                   // 0x10a8be10 per-character scanner class (0: end of buffer, 0x29: quote)
extern bool Prep;                                    // 0x10a8bcdd preprocess-only
extern int cAtExitFuncs;                             // 0x10ab643c
extern void (__cdecl* AtExitList[0x80])(void);       // 0x10ab6440

struct Id_t {                                        // an identifier-table entry, from the SAClass<Id_t,1> pool
    Id_t* m_next;                                    // +0x00 next in the bucket
    char* m_name;                                    // +0x04 NUL-terminated name, lifetime-0 heap
    unsigned short m_tag;                            // +0x08 (hash >> 16) ^ hash, low 16 bits
    unsigned short m_unk0a;                          // +0x0a (flags word's high half)
    unsigned long m_unk0c;                           // +0x0c
};                                                   // 0x10 bytes; GetId-with-flag entries take 0x14
extern Id_t* pCurId;                                 // 0x10ab5f44 the id the last lookup found or made

// SAClass<Id_t,1>'s pool, written out: the hash lookups allocate 0x10 or 0x14 bytes from it
template<> class SAClass<Id_t, 1> {
    friend Id_t* __fastcall AllocIdBytes(unsigned int cb);
    static VirtualHeap::SubAllocator m_allocator;    // 0x10abec94
};
VirtualHeap::SubAllocator SAClass<Id_t, 1>::m_allocator;

struct PchS_s {
    unsigned char m_unk00[0x24];
    Id_t** m_idTable;                                // +0x24 4096 buckets
};
extern PchS_s PchS;                                  // 0x10a8a4f0

class CScratchBuffer {                               // p0macros.obj's reservation; see unicode.cpp
public:
    unsigned long m_cbReserve;                       // +0x00
    unsigned long m_cbCommit;                        // +0x04
    unsigned char* m_base;                           // +0x08
    unsigned char m_fOk;                             // +0x0c
    unsigned char m_fLive;                           // +0x0d
    CScratchBuffer() { m_fLive = false; }            // 0x10a704a0 is its destructor, registered by the static initializer 0x10a6e0f0
    void Create(unsigned int cbReserve, unsigned int cbCommit);                             // 0x10a0e800
    ~CScratchBuffer()
    {
        if (m_fLive) {
            m_fLive = false;
            int i = 0;
            while (m_buffers[i] != this)
                i++;
            m_buffers[i] = 0;
            VirtualFree(m_base, 0, MEM_RELEASE);
        }
    }
private:
    template<class C, int A, int B> friend class NameBuffer_t;
    static CScratchBuffer** m_buffers;               // 0x10a9c7b0
};
template<class C, int A, int B> class NameBuffer_t {
public:
    C* m_cur;                                        // +0x00
    CScratchBuffer m_scratch;                        // +0x04
    void Release();                                  // 0x10a06990 (unicode.obj)
};
template<> void NameBuffer_t<unsigned char, 4096, 4096>::Release();

// the token streams: the stack's top stream has a virtual at slot 6 that reports its kind (2: a pasted/pragma stream)
class TokenStream {
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4(); virtual void v5();
    virtual int GetKind();                           // slot 6 (+0x18)
};
class TokenStreamStack {
public:
    Position m_pos;                                  // +0x00
    TokenStream** m_top;                             // +0x04 the current stream
};
extern TokenStreamStack tokenInputStack;             // 0x10abb560

int __fastcall checknl();                                                                  // 0x10a197a0
int __fastcall io_eob();                                                                   // 0x10a08310
int __fastcall iTrigraphEOS();                                                             // 0x10a0dd20
bool __fastcall isLineContinuation(bool* pfBare);                                          // 0x10a198b0
bool __fastcall IsCompleteUCN();                                                           // 0x10a19a70
unsigned int __fastcall GetMultiByteIdInBuffer(unsigned char* buf, unsigned int off);      // 0x10a064c0 (unicode.obj)
void __fastcall LookupId(unsigned int hash, char const* name, unsigned int cb, bool fExtra);
bool __fastcall LookupHashedString(unsigned int hash, char const* name, unsigned int cb);
bool __fastcall GetIdRare(char* start, unsigned char c);

// hash of a name's bytes (inlined at every caller)
static __forceinline unsigned int HashBytes(unsigned char const* p, unsigned int cb)
{
    unsigned int h = 0xb170a1bf;
    if (cb >= 4) {
        unsigned int n = cb >> 2;
        unsigned int const* w = (unsigned int const*)p;
        for (unsigned int i = 0; i < n; i++) {
            h = (h + *w++) * 0x401;
            h ^= h >> 6;
        }
        p = (unsigned char const*)w;
        cb &= 3;
    }
    while (cb > 0) {
        h = (h + (int)(signed char)*p++) * 0x401;
        h ^= h >> 6;
        cb--;
    }
    return h * 0x19660d + 0x3c6ef35f;
}

// a block of cb bytes from the Id_t pool (lifetime 0)
Id_t* __fastcall AllocIdBytes(unsigned int cb)
{
    VirtualHeap::SubAllocator& a = SAClass<Id_t, 1>::m_allocator;
    char* p;
    if (a.m_left < cb) {
        unsigned int pages = (cb - 1) / systemInfo.dwPageSize + 1;
        if (a.m_minPages > pages)
            pages = a.m_minPages;
        p = (char*)a.m_heap->GetAlignedPages(pages, &a.m_left);
    } else {
        p = a.m_cur;
    }
    a.m_left -= cb;
    a.m_cur = p + cb;
    return (Id_t*)p;
}

// The scratch buffer GetIdRare spells an identifier in (made on the first call)
static NameBuffer_t<unsigned char, 4096, 4096> s_idBuf;       // 0x10abb51c
// @ 0x10a704e0
static void __cdecl ReleaseIdBuf()
{
    s_idBuf.Release();
}

// @ 0x10a069e0
// regs: none (the first character is already consumed: Current_char[-1])
bool __fastcall GetId()
{
    unsigned char* start = Current_char - 1;
    while ((Contmap[*Current_char] & 3) != 0)
        Current_char++;
    unsigned char c = *Current_char;
    unsigned int len = Current_char - start;
    if (len >= 0x1000)
        fatal((FatalNumber)0x40);
    if ((Contmap[c] & 0x100) != 0) {
        Current_char++;
        return GetIdRare((char*)start, c);
    }
    LookupId(HashBytes(start, len), (char const*)start, len, false);
    return false;
}

// @ 0x10a06ac0
// regs: c in eax, start on the stack
// An identifier containing a rare character: copy it to the scratch buffer and go on character by character.
// Returns whether the byte noted at a quote (Charmap 0x29) equals the identifier's length (a string prefix).
bool __fastcall GetIdRare(char* start, unsigned char c)
{
    unsigned int len = Current_char - (unsigned char*)start - 1;
    unsigned char chQuote = 0;
    bool fBare = false;
    static bool fInit;                               // 0x10abec50 (bit 0 of the guard)
    if (!fInit) {
        fInit = true;
        s_idBuf.m_scratch.Create(0x1000, 0x1000);
        s_idBuf.m_cur = s_idBuf.m_scratch.m_base;
        s_idBuf.m_scratch.m_fOk = true;
        if (cAtExitFuncs >= 0x80)
            fatal_varargs(FATAL_ICE, C1_SRCDIR "main.c", 0x10c2);
        AtExitList[cAtExitFuncs++] = ReleaseIdBuf;
    }
    unsigned char* buf = s_idBuf.m_cur;
    memcpy(buf, start, len);
    unsigned char* out = buf + len;
    for (;;) {
        bool fMulti = false;
        bool fDone = false;
        if (c == 0) {
            int kind = (**tokenInputStack.m_top).GetKind();
            if ((kind == 2 && *Current_char == 'I') || Macro_depth > 0)
                fDone = true;
            else if (io_eob() != 0)
                fatal((FatalNumber)4);
        } else if (Charmap[c] == 0x29) {
            chQuote = *Current_char;
            Current_char++;
        } else if (c == '?') {
            if ((iTrigraphEOS() & ~0x40) == 0)
                fDone = true;
        } else if (c == '\\' && isLineContinuation(&fBare)) {
            if (!Prep || fBare)
                checknl();
            else
                fDone = true;
        } else if ((signed char)c < 0 || (c == '\\' && IsCompleteUCN())) {
            fMulti = true;
        } else {
            fDone = true;
        }
        if (fMulti) {
            GetMultiByteIdInBuffer(s_idBuf.m_cur, out - s_idBuf.m_cur);
            break;
        }
        if (fDone) {
            Current_char--;
            unsigned int n = out - s_idBuf.m_cur;
            LookupId(HashBytes(s_idBuf.m_cur, n), (char const*)s_idBuf.m_cur, n, false);
            break;
        }
        // take the next run of identifier characters
        c = *Current_char++;
        while (out < s_idBuf.m_cur + 0x1000) {
            if ((Contmap[c] & 3) == 0)
                break;
            *out++ = c;
            c = *Current_char++;
        }
        if (out >= s_idBuf.m_cur + 0x1000)
            fatal((FatalNumber)0x40);
    }
    return chQuote == (unsigned int)(out - s_idBuf.m_cur);
}

// @ 0x10a06d60
// regs: s in ebx, cb in edi, pfNew on the stack
Id_t* __fastcall GetIdForString(char const* s, unsigned int cb, bool* pfNew)
{
    *pfNew = LookupHashedString(HashBytes((unsigned char const*)s, cb), s, cb);
    return pCurId;
}

// @ 0x10a06de0
// regs: s in ebx
Id_t* __fastcall GetIdForString(char const* s)
{
    unsigned int cb = strlen(s);
    LookupId(HashBytes((unsigned char const*)s, cb), s, cb, false);
    return pCurId;
}

// @ 0x10a06e70
// regs: s in ebx
void __fastcall GetIdForKeyword(char* s)
{
    unsigned int cb = strlen(s);
    LookupId(HashBytes((unsigned char const*)s, cb), s, cb, false);
}

// @ 0x10a06f00
// regs: hash in eax, name and cb on the stack. Returns true when the name was new.
bool __fastcall LookupHashedString(unsigned int hash, char const* name, unsigned int cb)
{
    unsigned short tag = (unsigned short)((hash >> 16) ^ hash);
    Id_t** bucket = &PchS.m_idTable[hash & 0xfff];
    Id_t** link = bucket;
    for (Id_t* e = *bucket; e != 0; link = &e->m_next, e = e->m_next) {
        if (e->m_tag == tag && memcmp(name, e->m_name, cb) == 0 && e->m_name[cb] == '\0') {
            *link = e->m_next;                       // move to the front
            e->m_next = *bucket;
            *bucket = e;
            pCurId = e;
            return false;
        }
    }
    Id_t* id = AllocIdBytes(0x10);
    id->m_next = *bucket;
    *bucket = id;
    id->m_name = (char*)HeapManager::ActiveHeaps[LIFE_0].AllocEven((cb + 4) & ~3);
    memcpy(id->m_name, name, cb);
    id->m_name[cb] = '\0';
    id->m_tag = tag;
    pCurId = id;
    return true;
}

// @ 0x10a070c0
// regs: hash in eax, name, cb and fExtra on the stack (fExtra: the entry gets 4 more bytes)
void __fastcall LookupId(unsigned int hash, char const* name, unsigned int cb, bool fExtra)
{
    unsigned short tag = (unsigned short)((hash >> 16) ^ hash);
    Id_t** bucket = &PchS.m_idTable[hash & 0xfff];
    Id_t** link = bucket;
    for (Id_t* e = *bucket; e != 0; link = &e->m_next, e = e->m_next) {
        if (e->m_tag == tag && memcmp(name, e->m_name, cb) == 0 && e->m_name[cb] == '\0') {
            *link = e->m_next;                       // move to the front
            e->m_next = *bucket;
            *bucket = e;
            pCurId = e;
            return;
        }
    }
    Id_t* id = AllocIdBytes(fExtra ? 0x14 : 0x10);
    id->m_next = *bucket;
    *bucket = id;
    id->m_name = (char*)HeapManager::ActiveHeaps[LIFE_0].AllocEven((cb + 4) & ~3);
    memcpy(id->m_name, name, cb);
    id->m_name[cb] = '\0';
    pCurId = id;
    id->m_tag = tag;
}
