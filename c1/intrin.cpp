// intrin.obj: compiler intrinsics (#pragma intrinsic / #pragma function): the table of intrinsic names
// (bucketed by the first letter after '_'), dflt_intrinsic (declares every default intrinsic in the global scope),
// is_intrinsic, ChangeToIntrin, IsPureIntrinsic, the pragmas' intrinsic()/function(), IsVarArgIntrinsic and
// Symbol_t::SetIntrinsicInfo. c1.dll 0x10a2bb10-0x10a2c340, 9 rows. Status: src/c1/intrin.md.
#include "c1.h"

#define C1_FILE "intrin.c"

/* local declarations: to merge into the shared headers */
enum WarningNumber { };

class Symbol_t;
class Type_t {                                       // 0x14 bytes, hash-consed by hash_type
public:
    unsigned short m_flags;                          // +0x00
    unsigned short m_quals;                          // +0x02
    Type_t const* m_sub;                             // +0x04
    unsigned long m_info;                            // +0x08
    unsigned long m_x0c;
    unsigned long m_x10;
};
struct Id_t {                                        // identifier table entry
    Id_t* m_next;                                    // +0x00
    char* m_name;                                    // +0x04
    unsigned long m_flags;                           // +0x08
};

struct symIntrin_t {                                 // what an intrinsic symbol remembers (attribute kind 9)
    int m_op;                                        // the intrinsic's code
    unsigned int m_flags;                            // bit 7 (0x80): always declared; bit 6; ...
};
struct s_attr {                                      // a symbol's attribute list entry, 0x10 bytes
    int m_kind;                                      // +0x00 (9: symIntrin_t)
    s_attr* m_next;                                  // +0x04
    symIntrin_t m_info;                              // +0x08
};
class Symbol_t {
public:
    unsigned char m_kind;                            // +0x00 low 5 bits: 6 function, 7, 8 ...
    unsigned char m_pad01[7];
    Id_t* m_id;                                      // +0x08
    Symbol_t* m_nextInBucket;                        // +0x0c
    s_attr* m_attrs;                                 // +0x10
    unsigned long m_pos;                             // +0x14
    Type_t const* m_type;                            // +0x18
    unsigned long m_key;                             // +0x1c low 24 bits: unique key
    unsigned long m_flags20;                         // +0x20 low 3 bits: storage class; 0x20: pragma function
    unsigned char m_pad24[9];
    unsigned char m_f2d;                             // +0x2d bit 2: always-declared intrinsic
    void SetIntrinsicInfo(symIntrin_t const& info);                                         // 0x10a2c2e0
};

// one row of the intrinsic table (0x10a78348, 12 bytes each, ordered by name)
struct IntrinInfo {
    int m_op;                                        // +0x00 (0xa7: returns the global void type)
    unsigned short m_ret;                             // +0x04 return type bits (0x1fff: basic type, 0x20: real, 0x2000)
    unsigned short m_mods;                           // +0x06 return type qualifiers
    unsigned int m_flags;                            // +0x08 0x80: always declared; 0x40: needs /Ze
};
extern IntrinInfo const rgIntrin[];                  // 0x10a78348
extern char const* const rgIntrinName[];             // 0x10a778f0 names without the leading '_'
extern unsigned int const rgIntrinFirst[];           // 0x10a782d0 first name for each first letter '_'..'z'

class GTBFormalList { public:                         // 0xc bytes
    int m_unk;                                       // +0x00
    int m_count;                                     // +0x04
    bool m_fVarArgs;                                 // +0x08
};
class GrammarTypeBuilder {                           // 0x48 bytes on the stack
public:
    void AddFunctionReturning(GTBFormalList*);                                              // 0x10a44b90
    void FinishType();                                                                      // 0x10a45220
    Type_t const* m_ret;                             // +0x00 the return type
    unsigned char m_unk04[4];
    int m_fFunc;                                     // +0x08
    int m_unk0c;                                     // +0x0c
    unsigned char m_unk10[0x24];
    Type_t const* m_result;                          // +0x34 the finished type
    unsigned char m_unk38[0x10];
};

class SymTabScope {
public:
    virtual bool HasSymbols() const = 0;
    virtual void EnterSymbol(Symbol_t*) = 0;
    virtual void* SearchScope(Id_t*) const = 0;
    virtual void* SearchScopeForTag(Id_t*) const = 0;
    virtual Symbol_t** GetSymbol(Id_t*) const = 0;   // slot 4: a pointer to the symbol's slot, or 0
};
struct SymTabMgr {
    SymTabScope* m_global;                           // +0x00
    SymTabScope* m_cur;                              // +0x04
    SymTabScope* m_stack[0x80];                      // +0x08
    unsigned char m_level;                           // +0x208
};
class SBR {
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4(); virtual void v5();
    virtual void v6(); virtual void v7();
    virtual void DefineSymbol(Symbol_t*);            // slot 8 (+0x20)
};
struct PchS_s {                                      // only the fields used here
    unsigned char m_unk00[0xc8];
    Type_t const* m_pVoid;                           // +0xc8 the global void type
    unsigned char m_unk[0x24];
    SymTabMgr* m_symtab;                             // +0xf0
};
struct PchC_s {
    unsigned char m_unk00[4];
    bool m_f04;                                      // +0x04 (Microsoft extensions)
    unsigned char m_unk05[3];
    bool m_f08;                                      // +0x08
    unsigned char m_unk09[0x1d - 9];
    bool m_f1d;                                      // +0x1d
    unsigned char m_unk1e[0x4b - 0x1e];
    bool m_f4b;                                      // +0x4b
};
extern PchS_s PchS;                                  // 0x10a8a4f0
extern PchC_s PchC;                                  // 0x10a8b2e8
extern unsigned int* sizeSymAlloc;                   // 0x10a8a3f0 bytes of a symbol, per kind
extern unsigned long g_nextKey;                      // 0x10a8af64 the unique-key counter (new_key, inlined)
extern char* SourceBrowserNam;                       // 0x10ab5eb0
extern SBR* pSbr;                                    // 0x10a8bdac
extern Id_t* g_idVaIntrin[3];                        // 0x10a8aea8 the three variadic intrinsics' ids

bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
Id_t* __fastcall GetIdForString(char const* s);                                            // 0x10a06de0
Type_t const* __fastcall hash_type(Type_t* t);                                             // 0x10a43640
unsigned short __fastcall CanonModifiers(unsigned short a, unsigned short b);              // 0x10a2a150

// @ 0x10a2bb10
// regs: i in eax
Type_t const* __fastcall get_intrin_return_type(int i)
{
    IntrinInfo const& e = rgIntrin[i];
    unsigned short bits = e.m_ret;
    if ((bits & 0x1fff) == 0x11 && PchC.m_f04 && PchC.m_f08 && !(bits & 0x2000))
        bits |= 0x4000;
    Type_t const* t;
    if (e.m_op == 0xa7) {
        t = PchS.m_pVoid;
    } else {
        Type_t tmp;
        memset(&tmp, 0, sizeof(tmp));
        tmp.m_flags = bits;
        t = hash_type(&tmp);
    }
    if (e.m_mods == 0)
        return t;
    unsigned short mods = e.m_mods & 0x10f;
    Type_t q;
    memset(&q, 0, sizeof(q));
    q.m_flags = mods;
    q.m_quals = CanonModifiers(mods, 0);
    q.m_sub = t;
    return hash_type(&q);
}

// @ 0x10a2bbf0
// Declares every default intrinsic as a function in the global scope
void __fastcall dflt_intrinsic()
{
    for (int letter = 0; letter < 0x1c; letter++) {
        for (unsigned int i = rgIntrinFirst[letter]; i != rgIntrinFirst[letter + 1]; i++) {
            IntrinInfo const& e = rgIntrin[i];
            if ((e.m_flags & 0x80) != 0x80) {
                if (!PchC.m_f1d)
                    continue;
                if (!PchC.m_f04 && (e.m_flags & 0x40))
                    continue;
                if (PchC.m_f4b && (e.m_ret & 0x20))
                    continue;
            }
            char name[0x400];
            name[0] = (char)(letter + '_');
            strcpy_s(name + 1, 0x3ff, rgIntrinName[i]);
            Id_t* id = GetIdForString(name);
            Symbol_t* sym = (Symbol_t*)HeapManager::ActiveHeaps[LIFE_0].AllocEven((sizeSymAlloc[6] + 3) & ~3);
            if (sym != 0) {
                sym->m_kind = (sym->m_kind & 0xe6) | 6;
                sym->m_id = id;
                sym->m_nextInBucket = 0;
            }
            if (g_nextKey >= 0x7fffffff)
                fatal((FatalNumber)0x37);
            unsigned long key = g_nextKey++;
            sym->m_key ^= (sym->m_key ^ key) & 0xffffff;
            sym->m_kind = (sym->m_kind & 0xe6) | 6;
            sym->m_flags20 = 1;                      // storage class 1, nothing else
            symIntrin_t info;
            info.m_op = e.m_op;
            info.m_flags = e.m_flags;
            sym->SetIntrinsicInfo(info);
            Type_t const* ret = get_intrin_return_type(i);
            GrammarTypeBuilder b;
            memset(&b, 0, 0x48);
            b.m_ret = ret;
            GTBFormalList* formals = (GTBFormalList*)HeapManager::ActiveHeaps[LIFE_5].AllocEven(0xc);
            if (formals != 0) {
                formals->m_unk = 0;
                formals->m_count = 1;
                formals->m_fVarArgs = false;
            }
            b.AddFunctionReturning(formals);
            b.m_fFunc = 1;
            b.m_unk0c = 0;
            b.FinishType();
            sym->m_type = b.m_result;
            PchS.m_symtab->m_global->EnterSymbol(sym);
            if (SourceBrowserNam != 0)
                pSbr->DefineSymbol(sym);
            if ((e.m_flags & 0x80) == 0x80)
                sym->m_f2d |= 4;
        }
    }
}

// @ 0x10a2bed0
// regs: id in eax. The index of the intrinsic named "_<name>", or -1
int __fastcall is_intrinsic(Id_t* id)
{
    char c = id->m_name[0];
    if (c > 'z' || c < '_')
        return -1;
    for (unsigned int i = rgIntrinFirst[c - '_']; i != rgIntrinFirst[c - '_' + 1]; i++) {
        if (strcmp(rgIntrinName[i], id->m_name + 1) == 0)
            return i;
    }
    return -1;
}

// @ 0x10a2bf60
// regs: sym in eax, i in ecx
void __fastcall ChangeToIntrin(Symbol_t* sym, int i)
{
    sym->m_kind = (sym->m_kind & 0xe6) | 6;
    sym->m_flags20 = 1;
    symIntrin_t info;
    info.m_op = rgIntrin[i].m_op;
    info.m_flags = rgIntrin[i].m_flags;
    sym->SetIntrinsicInfo(info);
}

// @ 0x10a2bfc0
// regs: i in eax. Intrinsics with no side effects the optimizer may fold
bool __fastcall IsPureIntrinsic(int i)
{
    switch (i) {
    case 0xf: case 0x10: case 0x11: case 0x17: case 0x5d: case 0x60: case 0x61: case 0x64: case 0x65:
    case 0x68: case 0x69: case 0x6a: case 0x6b: case 0x6e: case 0x6f: case 0x72: case 0x73: case 0x7e:
    case 0x7f: case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87:
    case 0x88: case 0x89: case 0x8a: case 0x8b: case 0xa8: case 0xa9: case 0xaa: case 0xae: case 0xaf:
    case 0xb0: case 0xc3: case 0xc4: case 0xdb: case 0xe0: case 0xe1: case 0xe6: case 0xe7: case 0xe8:
    case 0x150: case 0x32f: case 0x347: case 0x348: case 0x349:
        return false;
    default:
        return true;
    }
}

// the innermost scope's symbol for id, searching outward
static __forceinline Symbol_t* FindSymbol(Id_t* id)
{
    SymTabMgr* mgr = PchS.m_symtab;
    unsigned char level = mgr->m_level;
    do {
        Symbol_t** p = mgr->m_stack[level]->GetSymbol(id);
        if (p != 0)
            return *p;
    } while (level-- != 0);
    return 0;
}

// @ 0x10a2c0f0
// regs: id in ecx (#pragma intrinsic(name))
void __fastcall intrinsic(Id_t* id)
{
    int i = is_intrinsic(id);
    if (i == -1) {
        warning(1, (WarningNumber)0xa3, id);
        return;
    }
    Symbol_t* sym = FindSymbol(id);
    if (sym == 0) {
        warning(1, (WarningNumber)0xa4, id);
        return;
    }
    unsigned char k = sym->m_kind & 0x1f;
    if (k != 7 && k != 8 && k != 6) {
        error((ErrorNumber)0x87a, id);
        return;
    }
    ChangeToIntrin(sym, i);
}

// @ 0x10a2c1a0
// (#pragma function(name))
void __fastcall function(Id_t* id)
{
    int i = is_intrinsic(id);
    if (i == -1) {
        warning(1, (WarningNumber)0xa3, id);
        return;
    }
    Symbol_t* sym = FindSymbol(id);
    if (sym == 0) {
        warning(1, (WarningNumber)0xa4, id);
        return;
    }
    unsigned char k = sym->m_kind & 0x1f;
    if (k == 7 || k == 8)
        return;
    if (k != 6) {
        error((ErrorNumber)0x87a, id);
        return;
    }
    s_attr* a = sym->m_attrs;
    while (a != 0 && a->m_kind != 9)
        a = a->m_next;
    if ((a->m_info.m_flags & 0x80) != 0x80) {
        sym->m_kind = (sym->m_kind & 0xe7) | 7;
        sym->m_flags20 = 1;
        sym->m_flags20 |= 0x20;
    } else {
        warning(1, (WarningNumber)0xa7, id);
    }
}

// @ 0x10a2c2a0
// regs: sym in eax
bool __fastcall IsVarArgIntrinsic(Symbol_t* sym)
{
    if ((sym->m_kind & 0x1f) != 6)
        return false;
    Id_t* id = sym->m_id;
    return id == g_idVaIntrin[0] || id == g_idVaIntrin[1] || id == g_idVaIntrin[2];
}

// @ 0x10a2c2e0
// regs: this in esi, info in edi
void Symbol_t::SetIntrinsicInfo(symIntrin_t const& info)
{
    for (s_attr* a = m_attrs; a != 0; a = a->m_next) {
        if (a->m_kind == 9) {
            a->m_info = info;
            return;
        }
    }
    s_attr* a = (s_attr*)HeapManager::ActiveHeaps[LIFE_0].AllocEven(0x10);
    if (a != 0) {
        a->m_kind = 9;
        a->m_next = 0;
    }
    a->m_info = info;
    a->m_next = m_attrs;
    m_attrs = a;
}
