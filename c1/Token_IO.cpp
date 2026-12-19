// Token_IO.obj: the token streams' reading side. The input stack (tokenInputStack: getToken / peekToken / pushStream,
// which runs the preprocessor-level tokens #include, #pragma, position markers and stream ends), TokenStream's
// capture of a balanced token run (captureTokenStream, its asm variant), FileTokenStream, the PositionMap's growth and
// lookup, and a few token constructors.
// c1.dll 0x10a0e960-0x10a0fe1f (+ static initializers at 0x10a6e1b0-0x10a6e244), 27 functions. Status: src/c1/Token_IO.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
// c1.h's TokenStreamStack (just a Position) is too small for this module: rename it for the include, then declare the
// real class below.
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#include "c1.h"
#undef TokenStreamStack
#undef tokenInputStack

#define C1_FILE "Token_IO.c"

/* local declarations: to merge into the shared headers */

enum e_token_t { TOK_NONE = 0 };
enum PushMode { PUSHMODE_NONE = 0 };
enum StopTokens { STOP_NONE = 0 };                   // bit 0: a closing token with nothing open is not an error;
                                                     // bit 1: leave the terminating token on the input; bit 2: stop at
                                                     // tokens whose Tokstrings_properties has 0x200 [I]
enum PRAGMA_TYPE { };
enum InitTypeKind { };
enum PchXState_t { PCHXSTATE_NONE = 0 };
enum ErrorNumber_Token { ERROR_TOKEN_NONE = 0 };

// token numbers [I from the switches below]
enum {
    TK_ASM = 10, TK_COMMA = 0x10, TK_LBRACK = 0x12, TK_RBRACK = 0x13, TK_RPAREN = 0x14, TK_LPAREN = 0x15,
    TK_LBRACE = 0x34, TK_RBRACE = 0x35, TK_SEMI = 0x36, TK_ASSIGNLIKE = 0x114, TK_EOF = 0xfb, TK_STOP2 = 0xd9,
    TK_INITTYPES = 0x1a6, TK_INCLUDE_NAME = 0x1a8, TK_NOMORE = 0x1a9, TK_POSITION = 0x1ab, TK_DIRECTIVE = 0x1ad,
    TK_STREAMEND = 0x1af, TK_DEBUGBREAK = 0x1b0, TK_MARKER = 0x1aa
};

#define ERR(n, ...) error((ErrorNumber)(n), ##__VA_ARGS__)
#define FATAL(n) fatal((FatalNumber)(n))
#define FATAL_UNMATCHED_DELIM ((FatalNumber)0x4b)

class Symbol_t;
class Type_t;
class Token;
class TokenStream;
class SymbolTableManager_t;
struct Id_t;
struct s_defn;

// Storage class / declspec attributes gathered for one declaration (0x18 bytes).
struct class_t {
    unsigned int m_flags;                            // +0x00
    unsigned char m_rest[0x14];
};
C1_SIZE(class_t, 0x18);

typedef void (SymbolTableManager_t::*EnterFn)(Symbol_t*) const;

union s_lextype {                                    // token value (token +8); Token::tmpValueme scratch copy
    unsigned long dw[10];
};

class LifetimeStack {
public:
    lifetime_e m_cur;                                // +0x00
    int m_unk4;
};

class Token : public SAClass<Token, 1> {
public:
    int m_kind;                                      // +0x00
    int m_unk4;
    union {                                          // +0x08 variable size (Tokstrings_size[kind] bytes)
        unsigned long m_pos;                         // kind 0x1ab: the position
        struct {                                     // type tokens
            class_t cls;                             // +0x08
            Type_t const* type;                      // +0x20
            Symbol_t* sym;                           // +0x24
            EnterFn enter;                           // +0x28
        } typeTok;
        unsigned long dw[10];
    };
    static LifetimeStack tokenLife;                  // 0x10a9c8b0
    static s_lextype tmpValueme;                     // 0x10a9c8b8
};

// Tokens are allocated with their real size (Tokstrings_size[kind] + 8, 4-aligned), not sizeof(Token). 0x10a05cf0
template<> void* __fastcall SAClass<Token, 1>::operator new(size_t cb, lifetime_e life)
{
    if (life == LIFE_0) {
        VirtualHeap::SubAllocator& a = m_allocator;
        char* p;
        if (a.m_left < cb) {
            unsigned int pages = (cb - 1) / systemInfo.dwPageSize + 1;
            if (a.m_minPages > pages)
                pages = a.m_minPages;
            p = (char*)a.m_heap->GetAlignedPages(pages, &a.m_left);
        } else {
            p = a.m_cur;
        }
        a.m_cur = p + cb;
        a.m_left -= cb;
        return p;
    }
    return HeapManager::ActiveHeaps[life].AllocEven(cb);
}

#define NEW_TOKEN(cb, life) ((Token*)SAClass<Token, 1>::operator new((cb), (life)))

// Token buffers: 31 tokens and a link (0x80 bytes)
class TokenBuffer {
public:
    TokenBuffer* m_next;                             // +0x00
    Token const* m_tok[0x1f];                        // +0x04
};
C1_SIZE(TokenBuffer, 0x80);

struct TokenBufferHandle {                           // a position in a buffer chain (12 bytes)
    TokenBuffer* m_buf;                              // +0x00
    int m_idx;                                       // +0x04
    lifetime_e m_life;                               // +0x08
};

class TokenStream {                                  // 0x40 bytes
    LTCG_ROOTS;
public:
    TokenStream(lifetime_e life, bool f);            // 0x10a05660 (in eax,esi,edi)
    virtual Token const* getTokenWorker();           // slot 0, 0x10a056e0
    virtual Token const* peekToken();                // slot 1, 0x10a05780
    virtual void pushToken(Token const* t);          // slot 2, 0x10a057f0
    virtual void saveToken(Token const* t);          // slot 3, 0x10a05960
    virtual void unsaveToken();                      // slot 4, 0x10a0f8f0
    virtual void CleanUpStream();                    // slot 5, 0x10a05990
    virtual int GetStreamKind();                     // slot 6 (2 = injected text)
    virtual void rewind();                           // slot 7, 0x10a059b0
    bool needCopy();                                 // 0x10a0eb10
    Token const* captureTokenStream(StopTokens stop, unsigned long mask);   // 0x10a0eb30
protected:
    virtual ~TokenStream() {}                        // slot 8 (0x10a0fdb0)
private:
    void captureAsmTokenStream();                    // 0x10a0f650
public:
    Position m_posA;                                 // +0x04
    Position m_posB;                                 // +0x08
    TokenBuffer* m_head;                             // +0x0c start of the chain
    int m_headIdx;                                   // +0x10
    lifetime_e m_headLife;                           // +0x14
    TokenBufferHandle m_read;                        // +0x18
    TokenBufferHandle m_write;                       // +0x24
    lifetime_e m_life;                               // +0x30
    unsigned char m_flags;                           // +0x34 bit 0 = [I], bit 2 = pop on fpop
    unsigned char m_pad35[0x0b];
};
C1_SIZE(TokenStream, 0x40);

class FileTokenStream : public TokenStream {         // 0x58 bytes: the source file's stream, with 5 pushed-back tokens
public:
    FileTokenStream();                               // 0x10a0fce0 (life 1 in edi, flag 1 in al)
    virtual Token const* getTokenWorker();           // 0x10a0fd10
    virtual Token const* peekToken();                // 0x10a0fd30
    virtual void pushToken(Token const* t);          // 0x10a0fd50
    virtual void saveToken(Token const* t);          // 0x10a0fd70
    virtual void unsaveToken();                      // 0x10a0fd70
    virtual void CleanUpStream();                    // 0x10a0fd80
    virtual void rewind();                           // 0x10a0fd70
private:
    virtual ~FileTokenStream() {}                    // 0x10a0fdb0
public:
    int m_nPushed;                                   // +0x40
    Token const* m_pushed[5];                        // +0x44
};
C1_SIZE(FileTokenStream, 0x58);

struct StreamNode {                                  // 0x14 bytes: one stacked stream
    TokenStream* m_stream;                           // +0x00
    StreamNode* m_next;                              // +0x04
    unsigned long m_pos;                             // +0x08 the stack's position to restore
    int m_flag;                                      // +0x0c 1 = pop when it runs dry
    void (__fastcall* m_cleanup)(void);              // +0x10
};

class TokenStreamStack {                             // replaces c1.h's one-field class
public:
    TokenStreamStack();
    Position m_pos;                                  // +0x00
    StreamNode* m_top;                               // +0x04
    TokenStream* popStream();                        // 0x10a05c90
    Token const* getToken();                         // 0x10a0f930
    Token const* peekToken();                        // 0x10a0fb30
    void pushStream(TokenStream* s, lifetime_e life, PushMode mode, void (__fastcall* cleanup)(void),
                    Position const& pos);            // 0x10a0fbe0
};
extern TokenStreamStack tokenInputStack;             // 0x10abb560
extern TokenStreamStack tokenOutputStack;            // 0x10abb558

// the raw word of a Position (a line/column key into the position map)
#define POSRAW(p) (*(unsigned long*)&(p))
extern unsigned long DefaultPos;                     // 0x10a8b2b4 current line position

// the static initializers 0x10a6e1b0 / 0x10a6e1d0 / 0x10a6e1f0 build these at the default position
inline TokenStreamStack::TokenStreamStack() : m_top(0)
{
    POSRAW(m_pos) = DefaultPos;
}

// stack_T and the position generator: the "counts lines" flag stack
template<class T, int N> class stack_T {
public:
    T* m_top;                                        // +0x00 top element, or 0 when empty
};
class PositionGenerator_t {
public:
    class PositionMap_t {
    public:
        struct PositionMapItem_t {                   // 12 bytes
            unsigned long m_first;                   // +0x00 key: first position
            unsigned long m_second;                  // +0x04
            unsigned long m_third;                   // +0x08
        };
        PositionMapItem_t* m_items;                  // +0x00
        unsigned long m_count;                       // +0x04
        unsigned long m_cap;                         // +0x08
        PositionMapItem_t m_cache;                   // +0x0c the item the last lookup found (0x10a8b2c4)
        PositionMapItem_t* AllocItem();              // 0x10a0e960 (in edi)
        PositionMapItem_t* findPosition(unsigned long key) const;       // 0x10a0e9d0 (in eax, key in ebx)
    };
    static stack_T<bool, 0> m_state;                 // 0x10a9c8e0
};
extern PositionGenerator_t::PositionMap_t gPositionMap;                                    // 0x10a8b2b8
typedef PositionGenerator_t::PositionMap_t::PositionMapItem_t PositionMapItem_t;

// A stack of the open (, [ or { seen by captureTokenStream: where each was (for the "no matching" error)
struct DelimNode {
    DelimNode* m_next;                               // +0x00
    Position m_pos;                                  // +0x04
};
class DelimitterStack {                              // 0x10 bytes
public:
    DelimNode* m_top;                                // +0x00
    int m_msg;                                       // +0x04 message number for the unmatched error
    bool m_fOpen;                                    // +0x08 an opener was pushed
    bool m_fSeen;                                    // +0x09 something was pushed or closed
    int m_count;                                     // +0x0c
    void push(Position const& pos);                  // 0x10a0ea50 (in esi)
    void reset();                                    // 0x10a0eaa0 (in edi)
};
C1_SIZE(DelimitterStack, 0x10);

// buffers
class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;       // slot 0
    virtual unsigned char* AllocZeroed(long cb) = 0; // slot 1
    virtual void DeAlloc(unsigned char* p) = 0;      // slot 2
};
class BufferDefaultAllocator : public BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb);
    virtual unsigned char* AllocZeroed(long cb);     // 0x10a0fd70
    virtual void DeAlloc(unsigned char* p);
};

struct PchC_s {                                      // compiler options (only the bytes used here)
    unsigned char m_unk0[0x1a];
    bool m_f1a;                                      // +0x1a 0x10a8b302
    unsigned char m_unk1b[0x9c8 - 0x1b];
};
extern PchC_s PchC;                                  // 0x10a8b2e8

extern unsigned int LexState;                        // 0x10a8af8c
extern unsigned int LexState2;                       // 0x10a8af90
extern Token* HardToken[];                           // 0x10a8a668 one preallocated token per hard token number
extern Token* HardTokenEOF;                          // 0x10a8a880 (the "macro expanded" hard token, used by getToken)
extern unsigned int const Tokstrings_properties[];   // 0x10a760f8
extern unsigned int const Tokstrings_size[];         // 0x10a77058
extern bool BdFlg;                                   // 0x10ab5deb
extern _iobuf* I_Eoutput;                            // 0x10ab5f60
extern PchXState_t PchXState;                        // 0x10ab66f0
extern s_filelist* Ftop;                             // 0x10a8bdf4 (its first int is -2 for a pushed text stream)
extern enum lifetime_e currentTreeLife;              // 0x10a8a300

// message text and the "already loaded" flag (error.obj)
char* __fastcall __NMSG_TEXT(unsigned int n);        // 0x10a50550 (in esi)

Token* __fastcall AllocToken(Token const& t, lifetime_e life);                              // 0x10a0fdd0

// functions of other modules
Token const* __fastcall GetTokenFromCurrentChar();                                         // 0x10a03f50
void __fastcall skip_NLonly();                                                             // 0x10a16d90
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
void __fastcall fe_fputc(int, _iobuf*);                                                    // 0x10a08c00
int __fastcall fpop();                                                                     // 0x10a07f00
Token const* __fastcall HandleDirective(Token const*);                                     // 0x10a101e0
Token const* __fastcall MakeP0IncludeDirective();                                          // 0x10a15330
int __fastcall OpenIncludeFile(unsigned char*, bool, unsigned char*, unsigned int);        // 0x10a15100
bool __fastcall LoadInitTypes(InitTypeKind);                                               // 0x10a630a0

// ---------------------------------------------------------------------------------------------------- statics

// @ 0x10a6e1b0 (static initializer: tokenOutputStack), @ 0x10a6e1d0 (tokenInputStack), @ 0x10a6e1f0 (tokenSavedStacks)
TokenStreamStack tokenOutputStack;                   // 0x10abb558
TokenStreamStack tokenInputStack;                    // 0x10abb560 (0x10a6e1d0)
TokenStreamStack tokenSavedStacks[7];                // 0x10abb568 (0x10a6e1f0): seven more, all at the default position [I]

// ---------------------------------------------------------------------------------------------------- positions

// @ 0x10a0e960
// regs: this edi
PositionMapItem_t* PositionGenerator_t::PositionMap_t::AllocItem()
{
    if (m_count >= m_cap) {
        PositionMapItem_t* old = m_items;
        unsigned int cb = m_cap * sizeof(PositionMapItem_t) * 2;
        void* p = HeapManager::ActiveHeaps[LIFE_0].AllocEven(cb);
        unsigned int cbOld = m_cap * sizeof(PositionMapItem_t);
        memcpy(p, old, cb < cbOld ? cb : cbOld);
        m_items = (PositionMapItem_t*)p;
        m_cap = m_cap * 2;
    }
    return &m_items[m_count++];
}

// @ 0x10a0e9d0
// regs: this eax, key ebx
PositionMapItem_t* PositionGenerator_t::PositionMap_t::findPosition(unsigned long key) const
{
    PositionMapItem_t* items = m_items;
    PositionMapItem_t* last = &items[m_count - 1];
    if (key >= last->m_first)
        return last;
    unsigned int lo = 0;
    unsigned int hi = m_count;
    unsigned int mid = hi >> 1;
    if (mid != 0) {
        do {
            if (key < items[mid].m_first) {
                hi = mid;
            } else {
                if (key < items[mid + 1].m_first)
                    break;
                lo = mid;
            }
            mid = ((hi - lo) >> 1) + lo;
        } while (mid != lo);
    }
    return &items[mid];
}

// The map entry for a position (the one-item cache first), as the callers inline it.
static __forceinline PositionMapItem_t* LookupPosition(unsigned long pos)
{
    if (gPositionMap.m_cache.m_first == pos)
        return &gPositionMap.m_cache;
    return gPositionMap.findPosition(pos);
}

// @ 0x10a0ea20
Token const* __fastcall CurrentPositionToken(lifetime_e life)
{
    Token::tmpValueme.dw[0] = POSRAW(tokenInputStack.m_pos);
    Token* t = NEW_TOKEN(0xc, life);
    t->m_kind = TK_POSITION;
    t->m_pos = Token::tmpValueme.dw[0];
    return t;
}

// @ 0x10a0ea50
// regs: this esi
void DelimitterStack::push(Position const& pos)
{
    DelimNode* n = (DelimNode*)HeapManager::ActiveHeaps[LIFE_2].AllocEven(8);
    if (n) {
        n->m_next = m_top;
        n->m_pos = pos;
        m_top = n;
    } else {
        m_top = 0;
    }
    m_count++;
    m_fSeen = true;
    m_fOpen = true;
}

// @ 0x10a0eaa0
// regs: this edi
void DelimitterStack::reset()
{
    if (m_top) {
        unsigned long pos = POSRAW(m_top->m_pos);
        PositionMapItem_t* it = LookupPosition(pos);
        unsigned long line = (it->m_second - it->m_first) + pos;
        char* text = __NMSG_TEXT(m_msg);
        error((ErrorNumber)0xb8e, text, m_top->m_pos.getFileName(), line, line);
        m_count = 0;
        m_top = 0;
    }
    m_fSeen = false;
    m_fOpen = false;
}

// ---------------------------------------------------------------------------------------------------- capture

// @ 0x10a0eb10
// A token read from the input stack must be copied when this stream outlives the one it came from.
bool TokenStream::needCopy()
{
    TokenStream* top = tokenInputStack.m_top->m_stream;
    if (!(top->m_flags & 1) && m_life < top->m_life)
        return true;
    return false;
}

// Inject a hard token (a synthesized closer) in front of the input
#define PUSH_INPUT(tok) tokenInputStack.m_top->m_stream->pushToken(tok)

// Copy a token the input stack handed out when needed (a stream with a shorter life than the one that gets it)
static __forceinline Token* CopyToken(Token const* t, lifetime_e life)
{
    unsigned int cb = (Tokstrings_size[t->m_kind] + 0xb) & ~3u;
    Token* c = NEW_TOKEN(cb, life);
    if (c) {
        c->m_kind = t->m_kind;
        memcpy(&c->dw[0], &t->dw[0], Tokstrings_size[t->m_kind]);
    }
    return c;
}

// @ 0x10a0eb30
// Reads tokens off the input stack into this stream until a statement/expression terminator at nesting depth 0.
// `mask` says which terminators count: 1 '(' 2 ')' 4 '{' 8 '}' 0x10 '[' 0x20 ']' 0x40 ';' 0x80 ',' 0x100 / 0x200
// the two tokens 0xf / 0xe [I].
// regs: stop eax, this on the stack
Token const* TokenStream::captureTokenStream(StopTokens stop, unsigned long mask)
{
    LexState2 |= 0x80000;
    bool st0 = ((unsigned)stop & 1) != 0;           // [esp+0x17]
    bool st1 = ((unsigned)stop & 2) != 0;           // [esp+0x19]
    bool st2 = ((unsigned)stop & 4) != 0;           // [esp+0x1b]

    DelimitterStack A = { 0, 0x168, false, false, 0 };   // ( )
    DelimitterStack C = { 0, 0x169, false, false, 0 };   // { }
    DelimitterStack B = { 0, 0x16a, false, false, 0 };   // [ ]
    bool done = false;                                // [esp+0x16]
    bool inInit = false;                              // [esp+0x1a]
    bool extra;                                       // [esp+0x18]
    Token const* tok = 0;                             // [esp+0x1c]

    currentTreeLife = (lifetime_e)3;
    if (tokenInputStack.m_top->m_stream->GetStreamKind() != 2) {
        Token::tmpValueme.dw[0] = POSRAW(tokenInputStack.m_pos);
        Token* p = NEW_TOKEN(0xc, this->m_life);
        p->m_kind = TK_POSITION;
        p->m_pos = Token::tmpValueme.dw[0];
        this->saveToken(p);
    }

    for (;;) {
        if (done && !C.m_top && !B.m_top && !A.m_top)
            break;

        tok = tokenInputStack.getToken();
        if (needCopy() && !HardToken[tok->m_kind])
            tok = CopyToken(tok, Token::tokenLife.m_cur);
        extra = false;
        int kind = tok->m_kind;

        if (kind > TK_ASSIGNLIKE) {
            if (kind == TK_MARKER) {
                if (!needCopy() && this->m_life > tokenInputStack.m_top->m_stream->m_life)
                    tok = AllocToken(*tok, Token::tokenLife.m_cur);
            } else if (kind == TK_STREAMEND) {
                done = true;
            }
        } else if (kind == TK_ASSIGNLIKE) {
            inInit = true;
        } else {
            switch (kind) {
            case TK_ASM:
                this->saveToken(tok);
                LexState |= 0x80000;
                captureAsmTokenStream();
                LexState &= ~0x80000u;
                continue;
            case 0xe:
                if ((mask & 0x200) && !A.m_top && !C.m_top && !B.m_top)
                    done = true;
                break;
            case 0xf:
                if ((mask & 0x100) && !A.m_top && !C.m_top && !B.m_top)
                    done = true;
                break;
            case TK_COMMA:
                if (!C.m_top && !B.m_top) {
                    if ((mask & 0x80) && !A.m_top)
                        done = true;
                    else if (st1)
                        extra = true;
                }
                break;
            case TK_LBRACK:
                if ((mask & 0x10) && !B.m_top && !C.m_top && !A.m_top)
                    done = true;
                else
                    B.push(tokenInputStack.m_pos);
                break;
            case TK_RBRACK:
                if (!B.m_top) {
                    if (!(mask & 0x20)) {
                        ERR(0x80b, 0x4c, 0x13);
                        if (C.m_top) {
                            PUSH_INPUT(HardToken[0x35]);
                            continue;
                        }
                        if (A.m_top) {
                            PUSH_INPUT(HardToken[0x14]);
                            continue;
                        }
                    }
                } else {
                    B.m_top = B.m_top->m_next;
                    B.m_count--;
                }
                B.m_fSeen = true;
                if (B.m_top)
                    break;
                if ((mask & 0x20) && !C.m_top && !A.m_top && B.m_fOpen == st0)
                    done = true;
                B.reset();
                break;
            case TK_RPAREN:
                if (!A.m_top) {
                    if (!(mask & 2)) {
                        ERR(0x80b, 0x4c, 0x14);
                        if (C.m_top) {
                            PUSH_INPUT(HardToken[0x35]);
                            continue;
                        }
                        if (B.m_top) {
                            PUSH_INPUT(HardToken[0x13]);
                            continue;
                        }
                    }
                } else {
                    A.m_top = A.m_top->m_next;
                    A.m_count--;
                }
                A.m_fSeen = true;
                if (A.m_top) {
                    if (st1)
                        extra = true;
                } else {
                    if ((mask & 2) && A.m_fOpen == st0)
                        done = true;
                    A.reset();
                }
                C.reset();
                B.reset();
                break;
            case TK_LPAREN:
                if ((mask & 1) && !A.m_top)
                    done = true;
                else
                    A.push(tokenInputStack.m_pos);
                break;
            case TK_LBRACE:
                if ((mask & 4) && !C.m_top && !A.m_top && !B.m_top && !inInit)
                    done = true;
                else
                    C.push(tokenInputStack.m_pos);
                break;
            case TK_RBRACE:
                if (!C.m_top) {
                    if (!(mask & 8)) {
                        ERR(0x80b, 0x4c, 0x35);
                        if (B.m_top) {
                            PUSH_INPUT(HardToken[0x13]);
                            continue;
                        }
                        if (A.m_top) {
                            PUSH_INPUT(HardToken[0x14]);
                            continue;
                        }
                    }
                } else {
                    C.m_top = C.m_top->m_next;
                    C.m_count--;
                }
                C.m_fSeen = true;
                if (C.m_top)
                    break;
                if ((mask & 8) && !B.m_top && !A.m_top && C.m_fOpen == st0)
                    done = true;
                C.reset();
                inInit = false;
                break;
            case TK_SEMI:
                if ((mask & 0x40) && !A.m_top && !C.m_top) {
                    done = true;
                    B.reset();
                } else {
                    if (st1)
                        extra = true;
                    B.reset();
                }
                break;
            case TK_STOP2:
                done = true;
                break;
            default:
                break;
            }
        }

        // after the token: is it one the caller wants to stop at, and does it go on the output or back on the input
        if (st2 && (Tokstrings_properties[tok->m_kind] & 0x200))
            done = true;
        if (done && !st0) {
            PUSH_INPUT(tok);
        } else {
            if (tok->m_kind == TK_EOF && tokenInputStack.m_top->m_stream->GetStreamKind() == 2)
                goto after;
            this->saveToken(tok);
            if (extra) {
                Token const* t2 = tokenInputStack.getToken();
                if (t2->m_kind == TK_POSITION) {
                    if (needCopy())
                        t2 = CopyToken(t2, Token::tokenLife.m_cur);
                    this->saveToken(t2);
                } else {
                    PUSH_INPUT(t2);
                    unsigned long pos = DefaultPos;
                    PositionMapItem_t* it = LookupPosition(pos);
                    unsigned long second = it->m_second - it->m_first + pos;
                    unsigned long third = it->m_third;
                    if (PositionGenerator_t::m_state.m_top && *PositionGenerator_t::m_state.m_top) {
                        DefaultPos = ++pos;
                        PositionMapItem_t* ni = gPositionMap.AllocItem();
                        ni->m_first = pos;
                        ni->m_second = second;
                        ni->m_third = third;
                        pos = DefaultPos;
                    }
                    POSRAW(tokenInputStack.m_pos) = pos;
                    Token::tmpValueme.dw[0] = pos;
                    Token* p = NEW_TOKEN(0xc, this->m_life);
                    p->m_kind = TK_POSITION;
                    p->m_pos = Token::tmpValueme.dw[0];
                    this->saveToken(p);
                }
            }
        }
    after:
        if (done) {
            // report each delimiter still open
            C.reset();
            A.reset();
            B.reset();
        } else if (tok->m_kind != TK_EOF) {
            continue;
        } else {
            break;
        }
    }

    // finish
    if (tokenInputStack.m_top->m_stream->GetStreamKind() != 2) {
        Token::tmpValueme.dw[0] = POSRAW(tokenInputStack.m_pos);
        Token* p = NEW_TOKEN(0xc, this->m_life);
        p->m_kind = TK_POSITION;
        p->m_pos = Token::tmpValueme.dw[0];
        this->saveToken(p);
    }
    unsigned int st = LexState2;
    LexState2 &= ~0x80000u;
    currentTreeLife = (lifetime_e)3;
    if (B.m_count > 0 && !(st & 0x800))
        fatal_varargs(FATAL_UNMATCHED_DELIM, __NMSG_TEXT(B.m_msg), POSRAW(B.m_top->m_pos));
    if (C.m_count > 0 && !(st & 0x800))
        fatal_varargs(FATAL_UNMATCHED_DELIM, __NMSG_TEXT(C.m_msg), POSRAW(C.m_top->m_pos));
    if (A.m_count > 0 && !(st & 0x800))
        fatal_varargs(FATAL_UNMATCHED_DELIM, __NMSG_TEXT(A.m_msg), POSRAW(A.m_top->m_pos));
    return tok;
}

static void AsmUnmatched(DelimNode* s, int depth)
{
    if (depth < 1)
        return;
    if (LexState2 & 0x800)
        return;
    fatal_varargs(FATAL_UNMATCHED_DELIM, __NMSG_TEXT(0x168), POSRAW(s->m_pos));
}

// @ 0x10a0f650
// Captures the body of an __asm block: a '(' stack for balanced parentheses, stops at a new line that does not
// continue with '('.
void TokenStream::captureAsmTokenStream()
{
    bool first = true;                                // [esp+0x17]
    bool afterNL = false;                             // [esp+0x16]
    DelimNode* stack = 0;
    int depth = 0;

    for (;;) {
        Token const* t = tokenInputStack.getToken();
        Token* c = NEW_TOKEN(sizeof(Token), LIFE_0);
        if (c) {
            c->m_kind = t->m_kind;
            memcpy(&c->dw[0], &t->dw[0], Tokstrings_size[t->m_kind]);
        }
        if (afterNL && c->m_kind != TK_LPAREN) {
            PUSH_INPUT(c);
            AsmUnmatched(stack, depth);
            return;
        }
        afterNL = false;
        int kind = c->m_kind;
        if (kind > TK_SEMI) {
            if (kind == TK_EOF) {
                AsmUnmatched(stack, depth);
            return;
            }
            if (kind == TK_POSITION) {
                if (first) {
                    afterNL = true;
                } else if (!stack) {
                    this->saveToken(c);
                    AsmUnmatched(stack, depth);
            return;
                }
                POSRAW(tokenInputStack.m_pos) = c->m_pos;
            }
        } else if (kind == TK_SEMI) {
            if (tokenInputStack.m_top->m_stream->GetStreamKind() == 1) {
                skip_NLonly();
            } else {
                Token const* p;
                do {
                    p = tokenInputStack.getToken();
                } while (p->m_kind != TK_POSITION);
                this->saveToken(p);
            }
            first = false;
            continue;
        } else if (kind == TK_RPAREN) {
            if (!stack) {
                PUSH_INPUT(c);
                AsmUnmatched(stack, depth);
            return;
            }
            stack = stack->m_next;
            depth--;
            if (!stack) {
                this->saveToken(c);
                AsmUnmatched(stack, depth);
            return;
            }
        } else if (kind == TK_LPAREN) {
            DelimNode* n = (DelimNode*)HeapManager::ActiveHeaps[LIFE_2].AllocEven(8);
            if (!n) {
                depth++;
                stack = 0;
                this->saveToken(c);
                first = false;
                continue;
            }
            n->m_next = stack;
            POSRAW(n->m_pos) = POSRAW(tokenInputStack.m_pos);
            depth++;
            this->saveToken(c);
            first = false;
            stack = n;
            continue;
        }
        this->saveToken(c);
        first = false;
    }
}

// @ 0x10a0f8f0
void TokenStream::unsaveToken()
{
    if (m_write.m_idx != 0) {
        m_write.m_idx--;
        m_write.m_buf->m_tok[m_write.m_idx] = 0;
        return;
    }
    TokenBuffer* b = m_head;
    if (b != m_write.m_buf) {
        do {
            b = b->m_next;
        } while (b != m_write.m_buf);
    }
    m_write.m_buf = b;
    m_write.m_idx = 0x1e;
    b->m_tok[0x1e] = 0;
}

// ---------------------------------------------------------------------------------------------------- the input stack

// @ 0x10a0f930
Token const* TokenStreamStack::getToken()
{
    Token const* t = m_top->m_stream->getTokenWorker();
    while (t->m_kind > 0x1a2) {
        int kind = t->m_kind;
        if (kind == TK_POSITION) {
            POSRAW(m_pos) = t->m_pos;
            if (LexState & 0x80000)
                return t;
            if ((LexState & 0x4000) && !(LexState & 0x10))
                op_pragma((PRAGMA_TYPE)1);
        } else if (kind == TK_STREAMEND) {
            StreamNode* n = m_top;
            if (n->m_flag != 1)
                return t;
            if (n) {
                m_top = n->m_next;
                POSRAW(m_pos) = n->m_pos;
                if (n->m_cleanup)
                    n->m_cleanup();
            }
        } else {
            switch (kind) {
            case TK_INITTYPES:
                LoadInitTypes((InitTypeKind)t->dw[0]);
                break;
            case TK_INCLUDE_NAME:
                if (!PchC.m_f1a && I_Eoutput)
                    fe_fputc('\n', I_Eoutput);
                {
                    int r = OpenIncludeFile((unsigned char*)t->dw[0], false, 0, 0);
                    t = HardTokenEOF;
                    if (r > -1)
                        t = MakeP0IncludeDirective();
                }
                if (t->m_kind != 0x86) {
                    if (t->m_kind != TK_DIRECTIVE)
                        return t;
                    FileTokenStream* fs = new (LIFE_1) FileTokenStream;
                    if (fs)
                        ;
                    fs->m_flags |= 4;
                    pushStream(fs, (lifetime_e)7, PUSHMODE_NONE, 0, m_pos);
                    goto directive;
                }
                break;
            case TK_NOMORE:
                return t;
            case TK_DIRECTIVE:
            directive:
                do {
                    if (t->m_kind != TK_DIRECTIVE) {
                        if (t->m_kind != 0x8e)
                            return t;
                        if (PchXState == 0)
                            return t;
                        if (*(int*)Ftop != -2)
                            return t;
                        fpop();
                        return t;
                    }
                    t = HandleDirective(t);
                } while (t != 0);
                break;
            case TK_DEBUGBREAK:
                if (BdFlg || GetEnvironmentVariableW(L"_CL_DEBUGBREAK", 0, 0))
                    __debugbreak();
                break;
            default:
                return t;
            }
        }
        t = m_top->m_stream->getTokenWorker();
    }
    return t;
}

// @ 0x10a0fb30
Token const* TokenStreamStack::peekToken()
{
    Token const* t = m_top->m_stream->peekToken();
    while ((unsigned)(t->m_kind - TK_DIRECTIVE) < 5) {
        switch (t->m_kind) {
        case TK_DIRECTIVE + 0:                        // 0x1ad: a directive: read it through
            do {
                t = getToken();
            } while (t->m_kind == TK_DIRECTIVE);
            m_top->m_stream->pushToken(t);
            return t;
        case 0x1ae:
            t = getToken();
            m_top->m_stream->pushToken(t);
            return t;
        case TK_STREAMEND:
            if (m_top->m_flag != 1)
                return t;
            popStream();
            t = m_top->m_stream->peekToken();
            break;
        default:
            return t;
        }
    }
    return t;
}

// @ 0x10a0fbe0
// regs: life eax, stream esi, this edi
void TokenStreamStack::pushStream(TokenStream* s, lifetime_e life, PushMode mode, void (__fastcall* cleanup)(void),
                                  Position const& pos)
{
    if (life == (lifetime_e)7)
        life = s->m_life;
    StreamNode* n = (StreamNode*)HeapManager::ActiveHeaps[life].AllocEven(sizeof(StreamNode));
    if (n) {
        n->m_next = m_top;
        n->m_stream = s;
        n->m_pos = POSRAW(pos);
        n->m_flag = (int)mode;
        n->m_cleanup = 0;
        m_top = n;
    } else {
        m_top = 0;
    }
    POSRAW(m_pos) = POSRAW(s->m_posA);
}

#ifndef C1_SKIP_MTT   // tools/ltcgcpp.py cannot write a forwarder for a pointer-to-member parameter: build with /DC1_SKIP_MTT
// @ 0x10a0fc50
// regs: kind ebx
Token const* __fastcall MakeTypeToken(e_token_t kind, Type_t const* type, class_t* cls, Symbol_t* sym, EnterFn enter)
{
    s_lextype v;
    memset(&v, 0, Tokstrings_size[kind]);
    class_t c;
    memset(&c, 0, sizeof(c));
    c.m_flags = (cls->m_flags | 0x20) & ~7u;
    Token t;
    memcpy(&t.dw[0], &c, sizeof(c));
    t.typeTok.type = type;
    t.typeTok.sym = sym;
    t.typeTok.enter = enter;
    unsigned int cb = (Tokstrings_size[kind] + 0xb) & ~3u;
    Token* p = NEW_TOKEN(cb, Token::tokenLife.m_cur);
    p->m_kind = kind;
    memcpy(&p->dw[0], &t.dw[0], Tokstrings_size[kind]);
    return p;
}
#endif

// ---------------------------------------------------------------------------------------------------- FileTokenStream

// @ 0x10a0fce0
// regs: this eax(esi)
FileTokenStream::FileTokenStream() : TokenStream(LIFE_1, true)
{
    m_nPushed = 0;
}

// @ 0x10a0fd10
Token const* FileTokenStream::getTokenWorker()
{
    if (m_nPushed == 0)
        return GetTokenFromCurrentChar();
    return m_pushed[--m_nPushed];
}

// @ 0x10a0fd30
Token const* FileTokenStream::peekToken()
{
    Token const* t = getTokenWorker();
    tokenInputStack.m_top->m_stream->pushToken(t);
    return t;
}

// @ 0x10a0fd50
void FileTokenStream::pushToken(Token const* t)
{
    m_pushed[m_nPushed] = t;
    m_nPushed++;
}

// @ 0x10a0fd70 (ICF: one `int3`)
unsigned char* BufferDefaultAllocator::AllocZeroed(long)
{
    __assume(0);
}

// @ 0x10a0fd70
void FileTokenStream::rewind()
{
    __assume(0);
}

// @ 0x10a0fd70
void FileTokenStream::saveToken(Token const*)
{
    __assume(0);
}

// @ 0x10a0fd70
void FileTokenStream::unsaveToken()
{
    __assume(0);
}

// @ 0x10a0fd80
void FileTokenStream::CleanUpStream()
{
    for (TokenBuffer* b = m_head; b; b = b->m_next) {
        // clears the buffer header's 4 words after the link
        ((unsigned long*)b)[1] = 0;
        ((unsigned long*)b)[2] = 0;
        ((unsigned long*)b)[3] = 0;
        ((unsigned long*)b)[4] = 0;
    }
    m_nPushed = 0;
}

// @ 0x10a0fdb0 (the four deleting destructors: FileTokenStream and TokenStream, scalar and vector, are one function)
// ~FileTokenStream / ~TokenStream are defined inline in their classes above.

// @ 0x10a0fdd0
Token* __fastcall AllocToken(Token const& t, lifetime_e life)
{
    unsigned int cb = (Tokstrings_size[t.m_kind] + 0xb) & ~3u;
    Token* p = NEW_TOKEN(cb, life);
    if (p) {
        p->m_kind = t.m_kind;
        memcpy(&p->dw[0], &t.dw[0], Tokstrings_size[t.m_kind]);
    }
    return p;
}
