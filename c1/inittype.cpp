// inittype.obj: LoadInitTypes feeds the predefined type declarations (or the /clr ones) to the scanner as an
// in-memory file, via a FileTokenStream pushed on tokenInputStack.
// Status: src/c1/inittype.md.
#include "c1.h"

#define C1_FILE "inittype.c"

/* local declarations: to merge into the shared headers */
enum InitTypeKind { InitTypeKind_Predef = 0, InitTypeKind_Clr = 1, InitTypeKind_2 = 2, InitTypeKind_None = 3 };
struct memfile_t;
extern memfile_t* MF_inlinefunc;                                                           // 0x10aa54e4
void __fastcall mfcreate(memfile_t** ppmf);                                                // 0x10a269f0
void __cdecl mFwriteFormat(memfile_t* mf, char const* fmt, ...);                           // 0x10a26e90
void __fastcall UseInlineFile(bool);                                                       // 0x10a07df0
bool __fastcall LoadInitTypes(InitTypeKind);                                               // 0x10a630a0

extern char const* const InitTypesPredef[];          // 0x10a74a3c lines of the predefined C++ types, NULL-ended
extern char const* const InitTypesClr[];             // 0x10a751f8 same, for /clr (only when PchC.m_clr)
extern unsigned int PragmaFlagsLo;                   // 0x10a8af90 (bit 11: inline file pending, bit 17)
extern unsigned int PragmaFlagsHi;                   // 0x10a8af94 (bit 14: reading the inline file)
struct PchC_s {
    unsigned char m_x00[4];
    bool m_clr;                                      // +0x04 [C 0x10a630e0]
};
extern PchC_s PchC;                                                                        // 0x10a8b2e8

class TokenStream {
public:
    TokenStream(lifetime_e life, bool f);                                                  // 0x10a05660
    virtual void v0();
    void* m_x04;                                     // +0x04
    unsigned char m_x08[0x28];
    lifetime_e m_life;                               // +0x30
    unsigned char m_flags;                           // +0x34 bit 2: set here
    unsigned char m_x35[0x0b];
    void* m_x40;                                     // +0x40
    unsigned char m_x44[0x14];
};
class FileTokenStream : public TokenStream {         // 0x58 bytes, vtable 0x10a7dfac
public:
    FileTokenStream(lifetime_e life, bool f) : TokenStream(life, f) { m_x40 = 0; }
    virtual void v0();
};
struct TokenStreamEntry {                            // 0x14 bytes from the stream's heap
    TokenStream* m_stream;                           // +0x00
    TokenStreamEntry* m_next;                        // +0x04 the previous top of m_entries
    void* m_prev;                                    // +0x08 the previous current stream
    int m_x0c;
    int m_x10;
};
struct TokenInputStackRaw {                          // tokenInputStack's first two words
    void* m_cur;                                     // +0x00 the front stream's +4
    TokenStreamEntry* m_entries;                     // +0x04
};
#define tokenInputStackRaw (*(TokenInputStackRaw*)&tokenInputStack)

// @ 0x10a630a0
// regs: kind eax
bool __fastcall LoadInitTypes(InitTypeKind kind)
{
    if (kind == InitTypeKind_None) {
        PragmaFlagsHi &= ~0x4000u;
        PragmaFlagsLo = (PragmaFlagsLo & ~0x800u) | 0x20000;
        return false;
    }
    mfcreate(&MF_inlinefunc);
    char const* const* lines;
    if (kind == InitTypeKind_Predef) {
        lines = InitTypesPredef;
    } else {
        lines = PchC.m_clr ? InitTypesClr : 0;
        if (!lines)
            return false;
    }
    for (; *lines; lines++)
        mFwriteFormat(MF_inlinefunc, "%s\n", *lines);
    UseInlineFile(false);

    FileTokenStream* ts = new (LIFE_1) FileTokenStream(LIFE_1, true);
    ts->m_flags |= 4;
    TokenStreamEntry* e = new (ts->m_life) TokenStreamEntry;
    if (e) {
        e->m_stream = ts;
        e->m_next = tokenInputStackRaw.m_entries;
        e->m_prev = tokenInputStackRaw.m_cur;
        e->m_x0c = 0;
        e->m_x10 = 0;
    }
    tokenInputStackRaw.m_entries = e;
    PragmaFlagsHi |= 0x4000;
    PragmaFlagsLo |= 0x800;
    tokenInputStackRaw.m_cur = ts->m_x04;
    return true;
}
