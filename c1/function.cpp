// function.obj: function calls in the expression builder: finding the callee's symbol (funct, FindFuncSym), the stack
// of calls being checked (s_fcstack: get_functypelist, build_arg, check_actual, call_check) and the /clr call-site
// token for vararg and function-pointer calls (callsite_token_intrinsic). Also small Symbol_t / Type_t / s_tree
// accessors the module happens to hold. Status: src/c1/function.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

#define C1_FILE "function.c"

class Symbol_t;
class Type_t;
struct Id_t;
struct s_flist;
struct s_tree;
struct symIntrin_t;
class MetaDataEmitter;
enum e_token_t { };
enum WarningNumber { };
enum sk_t { };

class spId_t { public: Id_t* m_id; };                // an Id_t* handed around by value

void __cdecl error(ErrorNumber, ...);                                               // 0x10a50590
bool __cdecl warning(int level, int number, ...);                                   // 0x10a50aa0
#define ERRN(n) ((ErrorNumber)(n))

// ---------------------------------------------------------------------------------------------------- data
struct PchC_s {                                      // only the bytes read here
    unsigned char m_unk00[4];
    bool m_fCplusplus;                               // +0x04
    unsigned char m_unk05[0x36];
    bool m_fStrict;                                  // +0x3b: undeclared function is an error (else warning)
};
extern PchC_s PchC;                                                                 // 0x10a8b2e8
extern Symbol_t* Current_function;                                                  // 0x10ab5f40
extern enum lifetime_e currentTreeLife;                                             // 0x10a8a300
extern int iExceptBlockLevel;                                                       // 0x10a8bd30
extern int iFinallyBlockLevel;                                                      // 0x10a8bd34
extern int iParallelRegionLevel;                                                    // 0x10a8bd3c
extern unsigned long g_miscFlags;                                                   // 0x10a8af8c (bit 23: in an exception filter)
extern char* SourceBrowserExt;                                                      // 0x10ab5eac
extern char* SourceBrowserNam;                                                      // 0x10ab5eb0
extern unsigned char SymbolLevel;                                                   // 0x10aa9d16
extern int gIndirCount;                                                             // 0x10aa4934 (name ours: indirections FindFuncSym walked)
extern Id_t* gIdNoop;                                                               // 0x10a8ae58
extern Id_t* gIdSetjmp;                                                             // 0x10a8aea0
extern Id_t* gIdSize_t;                                                             // 0x10a8aec4
extern bool fPtr64;                                                                 // 0x10a8bc88 (name ours)
extern Symbol_t* gUnknownFunctionSym;                                               // 0x10a8ad5c
extern Type_t const* gTypeVarargFn;                                                 // 0x10a8a5bc
extern Type_t const* gTypeInt;                                                      // 0x10a8a584
extern Type_t const* gTypeDefaultFunc;                                              // 0x10a8a5c8
extern e_token_t const* const Tokstrings_token;                                     // 0x10a75868 (an array indexed by operator)
extern struct IncrParseMgr* pIPM;                                                   // 0x10aa4ac4
extern class SBR* pSbr;                                                             // 0x10a8bdac
extern class TokenStreamStack tokenInputStack;                                      // 0x10abb560
extern MetaDataEmitter mdEmitter;                                                   // 0x10abc698

// ---------------------------------------------------------------------------------------------------- types
struct DLLink {
    void* m_a;                                       // +0x00 (Id_t* in a symbol's link)
    DLLink* m_next;                                  // +0x04
};
struct AttrNode {                                    // Symbol_t's attribute list
    int m_kind;                                      // 9: intrinsic
    AttrNode* m_next;
    int m_number;                                    // +0x08 intrinsic number
    int m_flags;                                     // +0x0c intrinsic flags (low 5 bits: argument count)
};
class Symbol_t {
public:
    unsigned char m_kind : 5;                        // +0x00 6: function
    unsigned char m_bit5 : 1;
    unsigned char m_fDeprecated : 1;                 // +0x00 bit 6
    unsigned char m_bit7 : 1;
    unsigned char m_b1;                              // +0x01
    unsigned char m_b2;
    unsigned char m_b3;
    unsigned char m_b4;                              // +0x04 bit 2: implicitly declared; bit 1: calls setjmp; bit 5: size known
    unsigned char m_pad5[3];
    Id_t* m_id;                                      // +0x08
    void* m_f0c;
    AttrNode* m_attrs;                               // +0x10
    unsigned long m_f14;
    Type_t const* m_type;                            // +0x18
    unsigned long m_f1c;
    unsigned long m_flags20;                         // +0x20 bit 14: __declspec(naked)-like
    unsigned long m_size;                            // +0x24 recorded argument size
    struct RefList* m_refs;                          // +0x28
    unsigned char m_b2c;                             // +0x2c bit 5: warned
    unsigned char m_b2d;                             // +0x2d bit 2: reported
    unsigned char m_pad2e[2];

    int GetIntrinsicFlags() const;                                                          // 0x10a29450
    symIntrin_t const& GetIntrinsicInfo() const;                                            // 0x10a29470
    int GetIntrinsicNumber() const;                                                         // 0x10a29500
    void pushRefdSym(class WorkListItem* item, sk_t kind);                                  // 0x10a29520
    bool IsRealMain() const;                                                                // 0x10a28320
};
struct RefList { unsigned long m_f0[4]; void* m_head; };   // +0x10 the head of the refd-symbol list
struct s_flist {
    int m_count;                                     // +0x00
    unsigned int m_f4;
    Type_t const* m_types[1];                        // +0x08
};
class Type_t {
public:
    unsigned short m_code;                           // +0x00
    unsigned short m_quals;                          // +0x02
    Type_t const* m_base;                            // +0x04
    union { Symbol_t* m_tag; s_flist* m_formals; unsigned long m_aux; };   // +0x08
    Symbol_t* m_chain;                               // +0x0c typedef / enum chain (isSize_t walks it)
    unsigned long m_d;                               // +0x10
    bool isGenericOrUDT() const;                                                            // 0x10a294b0
    bool isSize_t() const;                                                                  // 0x10a294d0
    Type_t const* SubstituteCallingConvention(unsigned short cc) const;                     // 0x10a43f90
    Type_t const* getMostBasicType() const;                                                 // 0x10a05e80
    bool isBased() const;                                                                   // 0x10a218b0
    bool isBasedPointerToData() const;                                                      // 0x10a24620
    unsigned long getSizeofBasicType() const;                                               // 0x10a43430
    unsigned long getSizeofAllocation() const;                                              // 0x10a31ac0
};
struct s_tree {                                      // an expression node, 0x18 bytes from the lifetime heaps
    unsigned short m_op;                             // +0x00
    unsigned char m_pad2[2];
    unsigned char m_flags4;                          // +0x04 bit 7: the call was checked
    unsigned char m_sizeBits;                        // +0x05 bit 0: size_t; bits 1..3: log2(size) + 1
    unsigned char m_flags;                           // +0x06 low 3 bits: kind (2: operator node); bit 7: constant zero
    unsigned char m_pad7;
    Type_t const* m_type;                             // +0x08
    s_tree* m_last;                                  // +0x0c argument lists: the last argument
    s_tree* m_left;                                  // +0x10
    s_tree* m_right;                                 // +0x14 (argument lists: the next argument)
    bool TypeIsBased() const;                                                               // 0x10a29490
};
C1_SIZE(s_tree, 0x18);

struct s_fcstack {                                   // one call being checked (0x24 bytes, LIFE_1)
    s_fcstack* m_prev;                               // +0x00
    Type_t const* const* m_pFormal;                  // +0x04 the next formal's type
    Symbol_t* m_sym;                                 // +0x08 the callee, when known
    char const* m_name;                              // +0x0c its name (for diagnostics)
    Type_t const* m_type;                            // +0x10 the function type
    int m_nFormals;                                  // +0x14 formals left
    int m_argNo;                                     // +0x18 actuals seen
    int m_nIndir;                                    // +0x1c indirections through the callee expression
    unsigned char m_flags;                           // +0x20 1 intrinsic; 2 no prototype; 4 varargs; 8 has formals; 0x10, 0x20 warned
    unsigned char m_pad21[3];
};
extern s_fcstack* Fcstack;                                                          // 0x10a8bd90

struct SymScope {
    virtual void v0();
    virtual void v1();
    virtual void v2();
    virtual void v3();
    virtual Symbol_t** LookupDecl(Id_t* id);         // slot 4
};
class SymbolTableManager_t {
public:
    SymScope* m_global;                              // +0x000
    SymScope* m_cur;                                 // +0x004
    SymScope* m_levels[0x80];                        // +0x008
    unsigned char m_level;                           // +0x208
};
extern SymbolTableManager_t* pSymTab;                                               // 0x10a8a5e0

class WorkListItem {
public:
    virtual void AddToWorkList() = 0;
    virtual void DoTheWork() = 0;
    virtual Symbol_t* GetSymbol() = 0;
};
class WorkListUnknownFunction : public WorkListItem {
public:
    virtual void AddToWorkList();                                                           // 0x10a22390 (nbrowser)
    virtual void DoTheWork();                                                               // 0x10a22390 (nbrowser)
    virtual Symbol_t* GetSymbol();                                                          // 0x10a29440
};

class MetaDataEmitter {
public:
    Symbol_t* GetTokenSymForVarargCall(Symbol_t* fn, s_tree* args);                         // 0x10a674a0
    Symbol_t* GetTokenSymForFuncPtrCall(Type_t const* type, s_tree* callee);                // 0x10a675b0
};

// other modules
s_tree* __fastcall term_funct(s_tree*);
void __fastcall get_functypelist(Type_t const*);
s_tree* __fastcall check_actual(s_tree*, int);
unsigned long __fastcall cbActuals(s_tree*);
void __fastcall callsite_token_intrinsic(s_tree*);
s_tree* __fastcall NoOpTree();                                                      // 0x10a3ee00
Symbol_t* __fastcall DefaultFunction(spId_t id, unsigned char, unsigned char, Type_t const* ret);   // 0x10a280e0 (funcs.obj)
s_tree* __fastcall build_snode(Symbol_t*, bool);                                    // 0x10a42e40
s_tree* __fastcall build_extract(s_tree*);                                          // 0x10a3f430
s_tree* __fastcall BuildCintNoTTZero(long);                                         // 0x10a23440
s_tree* __fastcall BinaryTreeLeft(e_token_t, s_tree*, s_tree*);                     // 0x10a42d80
void __fastcall ReportDeprecated(Symbol_t*, class Position);                        // 0x10a52c90
bool __fastcall IsVarArgIntrinsic(Symbol_t*);                                       // 0x10a2c2a0
int __fastcall void_ptr(Type_t const*);                                             // 0x10a29be0
bool __fastcall tytr_type(e_token_t, Type_t const*, s_tree*, bool*);                // 0x10a41d10
s_tree* __fastcall ConvertToBased(Type_t const*, s_tree*);                          // 0x10a21640
s_tree* __fastcall DeBase(s_tree*);                                                 // 0x10a21750
unsigned long __fastcall cbFormals(s_flist*);                                       // 0x10a33550
bool __fastcall IsPureIntrinsic(int);                                               // 0x10a2bfc0
s_tree* __fastcall BuildIdent(Symbol_t*, bool);                                     // 0x10a2abb0
Type_t const* __fastcall pTypeAddPFunc(Type_t const*);                              // 0x10a43940 (types.obj)
Type_t const* __fastcall hash_type(Type_t*);                                        // 0x10a43640 (types.obj)
bool __fastcall TypesAreEqualFullCheck(Type_t const* const, Type_t const* const);   // 0x10a44220 (types.obj)
void __fastcall CheckForDeclspecAligned(Type_t const*);                             // 0x10a43b30 (types.obj)
char* __fastcall __NMSG_TEXT(unsigned int);                                         // 0x10a50550 (error.obj)

// the vtable slots called through pSbr / pIPM
static inline void SbrSymref(Symbol_t* s) { ((void (__thiscall*)(void*, Symbol_t*))(*(void***)pSbr)[0x1c / 4])(pSbr, s); }
static inline void SbrSymdef(Symbol_t* s) { ((void (__thiscall*)(void*, Symbol_t*))(*(void***)pSbr)[0x20 / 4])(pSbr, s); }
static inline void IpmNoteFunctionSize() { ((void (__thiscall*)(void*))(*(void***)pIPM)[0x5c / 4])(pIPM); }
#define TREE_HEAP() HeapManager::ActiveHeaps[currentTreeLife]
#define SBR_ON() (SourceBrowserNam != 0 && (SymbolLevel == 0 || SourceBrowserExt != 0))

// ---------------------------------------------------------------------------------------------------- functions

// @ 0x10a28390
// regs: the identifier (spId_t) on the stack (ret 4)
s_tree* __fastcall funct(spId_t id)
{
    SymbolTableManager_t* st = pSymTab;
    unsigned char level = st->m_level;
    Symbol_t* sym;
    for (;;) {
        Symbol_t** p = st->m_levels[level]->LookupDecl(id.m_id);
        if (p) {
            sym = *p;
            break;
        }
        bool more = level != 0;
        sym = 0;
        level--;
        if (!more)
            break;
    }
    if (sym == 0) {
        if (id.m_id == gIdNoop)
            return NoOpTree();
        if (PchC.m_fStrict)
            error(ERRN(0xa84), *(char**)((char*)id.m_id + 4));
        else
            warning(3, 0xd, id.m_id);
        sym = DefaultFunction(id, PchC.m_fCplusplus ? 0 : 2, 0, gTypeDefaultFunc);
        sym->m_b4 |= 4;
        sym->m_b2d |= 4;
        if (SBR_ON())
            SbrSymdef(sym);
    } else if (sym->m_kind == 6) {
        Type_t const* t = sym->m_type->m_base;
        if ((t->m_code & 0x400) && t->m_tag == 0)
            error(ERRN(0x874), sym);
    }
    if (SBR_ON())
        SbrSymref(sym);
    Type_t const* ft = sym->m_type;
    if ((ft->m_code & 0x103) != 0x101 && (ft->m_code & 0x10f) != 0x106) {
        error(ERRN(0x80f), sym);
        return 0;
    }
    s_tree* node = build_snode(sym, false);
    if ((ft->m_code & 0x10f) == 0x106) {
        build_extract(node);
        return term_funct(node);
    }
    Type_t t;
    t.m_code = 0x106;
    t.m_quals = ft->m_quals & 0x1f;
    t.m_base = node->m_type;
    t.m_aux = 0;
    t.m_chain = 0;
    t.m_d = 0;
    node->m_type = hash_type(&t);
    return term_funct(node);
}

// @ 0x10a28580
// regs: the tree in eax
Symbol_t* __fastcall FindFuncSym(s_tree* node)
{
    while ((&Tokstrings_token)[node->m_op] == (e_token_t const*)0xac)
        node = node->m_left;
    gIndirCount = 1;
    for (;;) {
        switch (node->m_op) {
        case 4:
            return (Symbol_t*)node->m_left;
        case 0x11:
            if (node->m_type == node->m_right->m_type || TypesAreEqualFullCheck(node->m_type, node->m_right->m_type))
                node = node->m_right;
            else
                node = node->m_left;
            break;
        case 0xfe:
            gIndirCount++;
            // fall through
        case 0x14:
        case 0xf2:
        case 0xf9:
            node = node->m_left;
            break;
        default:
            return 0;
        }
    }
}

// @ 0x10a28730
// regs: the call's function designator on the stack (ret 4)
s_tree* __fastcall term_funct(s_tree* t)
{
    s_tree* call = 0;
    if (t == 0)
        return 0;
    Type_t const* ft = t->m_type;
    if ((ft->m_code & 0x103) == 0x101) {
        t->m_type = pTypeAddPFunc(ft);
    } else {
        if ((ft->m_code & 0x10f) != 0x106) {
            error(ERRN(0x810));
            return 0;
        }
        if (Current_function && ft->m_code == 0x4106) {
            WorkListUnknownFunction* item = new (LIFE_0) WorkListUnknownFunction;
            Current_function->pushRefdSym(item, (sk_t)0);
        }
    }
    get_functypelist(t->m_type->m_base);
    Symbol_t* sym = FindFuncSym(t);
    s_fcstack* fc = Fcstack;
    if (sym == 0) {
        fc->m_name = __NMSG_TEXT(0x17a);
    } else {
        fc->m_sym = sym;
        if (sym->m_kind == 6) {
            AttrNode* a = sym->m_attrs;
            while (a && a->m_kind != 9)
                a = a->m_next;
            int n = a->m_number;
            if (sym->m_fDeprecated)
                ReportDeprecated(sym, *(Position*)&tokenInputStack);
            bool fFilter = (g_miscFlags & 0x800000) != 0;
            if (n == 0xd9) {
                if (!fFilter && iExceptBlockLevel == 0)
                    error(ERRN(0xa93));
            } else {
                if (n == 0xda) {
                    if (!fFilter)
                        error(ERRN(0xa93));
                } else if (n == 0xd7) {
                    if (iFinallyBlockLevel == 0)
                        error(ERRN(0xa93));
                }
                if (n == 0xd8) {
                    if (Current_function->m_flags20 & 0x4000)
                        error(ERRN(0x9ba), 0x53, sym);
                    if (iFinallyBlockLevel != 0 || fFilter)
                        error(ERRN(0x9be));
                }
            }
            if (iParallelRegionLevel != 0 && (n == 0xe5 || n == 0x153))
                error(ERRN(0xbc4), sym);
            if (*(Id_t**)&sym->m_id == gIdSetjmp) {
                if (Current_function->m_flags20 & 0x4000)
                    error(ERRN(0x9ba), 0x53, sym);
                else
                    Current_function->m_b4 |= 2;
                if (PchC.m_fStrict && !(Current_function->m_b2c & 0x20)) {
                    warning(3, 0x319, "setjmp", Current_function);
                    Current_function->m_b2c |= 0x20;
                }
            } else if (IsVarArgIntrinsic(sym) && PchC.m_fStrict && !(Current_function->m_b2c & 0x20)) {
                warning(3, 0x319, *(char**)((char*)sym->m_id + 4), Current_function);
                Current_function->m_b2c |= 0x20;
            }
            call = BuildCintNoTTZero(n);
            if (n == 0)
                call->m_flags |= 0x80;
            call = BinaryTreeLeft((e_token_t)0xfe, call, 0);
            fc = Fcstack;
            fc->m_flags |= 1;
        }
        fc->m_name = *(char**)((char*)sym->m_id + 4);
        fc->m_nIndir = gIndirCount;
    }
    if (PchC.m_fStrict && !(fc->m_flags & 8) && (sym == 0 || (!(sym->m_b2d & 4) && !sym->IsRealMain()))) {
        error(ERRN(0xa84));
        fc = Fcstack;
        if (sym)
            sym->m_b2d |= 4;
    }
    if (call == 0) {
        Type_t const* ty = t->m_type;
        call = (s_tree*)TREE_HEAP().AllocEven(0x18);
        call->m_right = 0;
        call->m_type = ty;
        fc = Fcstack;
        call->m_flags = 2;
        call->m_op = 0xfc;
        call->m_left = t;
    }
    Type_t const* rt = fc->m_type->m_base;
    call->m_type = rt;
    unsigned int c = rt->m_code;
    if ((c & 0x10f) == 0x103 || (c & 0x10f) == 0x102 || (c & 0x10f) == 0x106 || (c & 0x10f) == 0x100
        || (c & 0x10f) == 0x104 || (c & 0xa30)) {
        unsigned int size;
        if (!fPtr64 || !(rt->m_quals & 0x4000))
            size = rt->getSizeofBasicType();
        else
            size = 8;
        int lg = 0;
        while ((size >>= 1) != 0)
            lg++;
        call->m_sizeBits = (call->m_sizeBits & ~0xe) | ((lg + 1) * 2);
        call->m_sizeBits &= ~1;
        if (rt->isSize_t())
            call->m_sizeBits |= 1;
    }
    return call;
}

// @ 0x10a28b20
// regs: the function type in eax
void __fastcall get_functypelist(Type_t const* ft)
{
    s_fcstack* f = (s_fcstack*)HeapManager::ActiveHeaps[LIFE_1].AllocEven(0x24);
    f->m_prev = Fcstack;
    f->m_type = ft;
    int n = ft->m_formals->m_count;
    f->m_nFormals = n;
    f->m_pFormal = ft->m_formals->m_types;
    if (n == 0)
        f->m_flags &= ~8;
    else
        f->m_flags |= 8;
    if (ft->m_quals & 0x4000) {
        f->m_flags |= 2;
        Fcstack = f;
        return;
    }
    if ((short)ft->m_quals < 0)
        f->m_flags |= 4;
    Fcstack = f;
}

// @ 0x10a28b90
// regs: the actual in ecx, the list so far in esi
s_tree* __fastcall build_arg(s_tree* actual, s_tree* list, int mode)
{
    if (actual == 0)
        return list;
    s_tree* node = check_actual(actual, mode);
    if (node == 0)
        return 0;
    node->m_right = list;
    if (list == 0) {
        node->m_last = node;
        return node;
    }
    node->m_last = list->m_last;
    list->m_last = node;
    return node;
}

// @ 0x10a28bd0
// regs: the actual in ecx, mode in eax
s_tree* __fastcall check_actual(s_tree* actual, int mode)
{
    s_tree* node = (s_tree*)TREE_HEAP().AllocEven(0x18);
    node->m_flags = 2;
    node->m_op = 0xf9;
    node->m_left = actual;
    s_fcstack* fc = Fcstack;
    if (mode != 0) {
        node->m_type = mode == 1 ? gTypeVarargFn : actual->m_type;
        return node;
    }
    if (fc == 0)
        return 0;
    fc->m_argNo++;
    Type_t const* at = actual->m_type;
    if (at->m_code & 0x40) {
        if (fc->m_nIndir > 1)
            error(ERRN(0x87e), fc->m_name, fc->m_argNo, fc->m_nIndir);
        else
            error(ERRN(0x82f), fc->m_name, fc->m_argNo);
        node->m_type = gTypeInt;
        return node;
    }
    if (fc->m_nFormals < 1 || (*fc->m_pFormal)->m_code == 0x100d || (fc->m_flags & 2)) {
        if (fc->m_flags & 1) {
            if ((at->m_code & 0x400) || (at->m_code & 0x200)) {
                error(ERRN(0x8ec), fc->m_name, fc->m_argNo);
                fc = Fcstack;
            }
        }
        unsigned char fl = fc->m_flags;
        if (!(fl & 2) || !(fl & 8)) {
            if (fc->m_nFormals < 1 && !(fl & 4) && (fl & 8) && !(fl & 0x20)) {
                if (!PchC.m_fCplusplus || PchC.m_fStrict)
                    error(ERRN(0x895), 0x73, fc->m_name);
                else
                    warning(1, 0x14, fc->m_name);
                fc = Fcstack;
                fc->m_flags |= 0x20;
            }
        } else if (PchC.m_fStrict) {
            error(ERRN(0x895), 0x73, fc->m_name);
            fc = Fcstack;
        } else if (!(fl & 0x10)) {
            warning(1, 0x57, fc->m_name);
            fc = Fcstack;
            fc->m_flags |= 0x10;
        }
        if ((actual->m_type->m_code & 0x100) && actual->TypeIsBased()) {
            if (!(fc->m_flags & 8))
                warning(1, 0x17, fc->m_name, fc->m_argNo);
            else if (fc->m_flags & 4)
                warning(1, 0x19, fc->m_name, fc->m_argNo);
        }
        CheckForDeclspecAligned(at);
        node->m_type = gTypeVarargFn;
        return node;
    }
    if ((*fc->m_pFormal)->isBased()) {
        node->m_left = ConvertToBased(*fc->m_pFormal, actual);
        fc = Fcstack;
    }
    bool fAmbig;
    if (void_ptr(*fc->m_pFormal) == 0) {
        bool fWarn = false;
        if (tytr_type((e_token_t)0, *fc->m_pFormal, actual, &fWarn) && !fWarn) {
            fc = Fcstack;
        } else {
            fc = Fcstack;
            if (fc->m_nIndir > 1)
                warning(1, 0x59, fc->m_name, fc->m_argNo, fc->m_nIndir);
            else
                warning(1, 0x18, fc->m_name, fc->m_argNo);
            fc = Fcstack;
        }
    } else if (!(actual->m_type->m_code & 0x100)) {
        if (!(actual->m_flags & 0x80)) {
            Type_t const* b = actual->m_type->getMostBasicType();
            if (!(b->m_code & 0x10)) {
                if (fc->m_nIndir < 2)
                    error(ERRN(0x87c), fc->m_name, fc->m_argNo);
                else
                    error(ERRN(0x87d), fc->m_name, fc->m_argNo, fc->m_nIndir);
            } else if (fc->m_nIndir > 1) {
                warning(1, 0x58, fc->m_name, fc->m_argNo, fc->m_nIndir);
            } else {
                warning(1, 0x16, fc->m_name, fc->m_argNo);
            }
            fc = Fcstack;
        }
    } else {
        bool fWarn = false;
        if (tytr_type((e_token_t)0, *fc->m_pFormal, actual, &fWarn) && !fWarn) {
            fc = Fcstack;
        } else if (fc->m_nIndir > 1) {
            warning(1, 0x58, fc->m_name, fc->m_argNo, fc->m_nIndir);
            fc = Fcstack;
        } else {
            warning(1, 0x16, fc->m_name, fc->m_argNo);
            fc = Fcstack;
        }
    }
    (void)fAmbig;
    node->m_type = *fc->m_pFormal;
    if ((*fc->m_pFormal)->m_code == 0x100d)
        return node;
    fc->m_nFormals--;
    fc->m_pFormal++;
    return node;
}

// @ 0x10a28f90
// regs: the call in eax
unsigned long __fastcall cbActuals(s_tree* call)
{
    unsigned long total = 0;
    if (call == 0)
        return 0;
    for (s_tree* arg = call->m_right; arg; arg = arg->m_right) {
        Type_t const* t = arg->m_type;
        if (t == gTypeVarargFn || TypesAreEqualFullCheck(t, gTypeVarargFn))
            t = arg->m_left->m_type;
        unsigned long size;
        if (!(t->m_code & 0x100)) {
            if (t->m_code == 0x26)
                size = 8;
            else
                size = t->getSizeofAllocation();
        } else if ((t->m_code & 0x10f) == 0x103) {
            size = (-(unsigned int)((t->m_quals & 0x200) != 0) & 4) + 4;
        } else {
            size = t->getSizeofAllocation();
        }
        total += (size + 3) & ~3u;
    }
    return total;
}

// @ 0x10a29020
// regs: the call tree on the stack (ret 4)
s_tree* __fastcall call_check(s_tree* call)
{
    s_fcstack* fc = Fcstack;
    if (call == 0)
        return 0;
    s_tree* result = call;
    if (!(call->m_flags4 & 0x80) && fc != 0) {
        if (!(fc->m_flags & 1)) {
            if (fc->m_nFormals > 0 && (*fc->m_pFormal)->m_code != 0x100d && !(fc->m_flags & 2)) {
                error(ERRN(0x896), 0x73, fc->m_name);
                fc = Fcstack;
            }
        } else {
            unsigned int want = fc->m_sym->GetIntrinsicFlags() & 0x1f;
            int have = fc->m_argNo;
            if ((int)want != have && (char)want != 0x1f) {
                if ((int)want < have)
                    error(ERRN(0x877), fc->m_name);
                else
                    error(ERRN(0x878), fc->m_name);
                fc = Fcstack;
            }
        }
        if (call->m_type->isBasedPointerToData()) {
            result = DeBase(call);
            fc = Fcstack;
        }
        Symbol_t* sym = fc->m_sym;
        if (sym) {
            Type_t const* ft = sym->m_type;
            Type_t const* f = (ft->m_code & 0x100) ? ft : 0;
            if ((ft->m_code & 0x100) && (ft->m_code & 0x103) == 0x101
                && ((f->m_quals & 7) == 3 || (f->m_quals & 7) == 2)) {
                unsigned long cb;
                if ((sym->m_b4 & 4) == 0 && !((ft->m_quals >> 13) & 1))
                    cb = cbFormals(ft->m_formals);
                else
                    cb = cbActuals(call);
                fc = Fcstack;
                sym = fc->m_sym;
                if (!(sym->m_b4 & 0x20)) {
                    if (sym->m_kind != 6) {
                        sym->m_size = cb;
                        fc->m_sym->m_b4 |= 0x20;
                        IpmNoteFunctionSize();
                        fc = Fcstack;
                    }
                } else if (((sym->m_b4 & 4) || ((ft->m_quals >> 13) & 1)) && cb != sym->m_size) {
                    error(ERRN(0xa94), sym);
                    fc = Fcstack;
                }
            }
        }
        if (PchC.m_fStrict) {
            Symbol_t* s2 = fc->m_sym;
            bool a = call->m_op == 0xfc
                     && ((fc->m_flags & 4) || s2 == 0 || (s2->m_type->m_code & 0x103) != 0x101 || fc->m_nIndir > 1);
            if (a || call->m_left->m_type->m_code == 0x4106 || call->m_op == 0xfe) {
                callsite_token_intrinsic(call);
                fc = Fcstack;
            }
        }
        Fcstack = fc->m_prev;
    }
    return result;
}

// @ 0x10a29250
// regs: the call tree on the stack (ret 4)
void __fastcall callsite_token_intrinsic(s_tree* call)
{
    s_tree* args = call->m_right;
    s_fcstack* fc = Fcstack;
    Symbol_t* fn = fc->m_sym;
    Symbol_t* tok;
    int kind;
    if (fn == 0 || (fn->m_type->m_code & 0x103) != 0x101 || fc->m_nIndir > 1 || call->m_left->m_type->m_code == 0x4106) {
        tok = mdEmitter.GetTokenSymForFuncPtrCall(call->m_left->m_type->m_base, call->m_left);
        kind = 0x217;
    } else if (call->m_op == 0xfc) {
        tok = mdEmitter.GetTokenSymForVarargCall(fn, args);
        kind = 0x216;
    } else {
        kind = 0x220;
        tok = fn;
        if (IsPureIntrinsic(fn->GetIntrinsicNumber()))
            return;
    }
    if (tok == 0)
        return;
    s_tree* id = BuildIdent(tok, false);
    if (kind == 0x220) {
        Type_t const* t = id->m_type->m_base->SubstituteCallingConvention(5);
        Type_t key;
        key.m_code = 0x4106;
        key.m_quals = t->m_quals & 0x1f;
        key.m_base = t;
        key.m_aux = 0;
        key.m_chain = 0;
        key.m_d = 0;
        id->m_type = hash_type(&key);
    }
    s_tree* a1 = 0;
    if (id) {
        a1 = (s_tree*)TREE_HEAP().AllocEven(0x18);
        a1->m_flags = 2;
        a1->m_op = 0xf9;
        a1->m_left = id;
        a1->m_type = id->m_type;
        a1->m_right = 0;
        a1->m_last = a1;
    }
    s_tree* cint = BuildCintNoTTZero(kind);
    if (kind == 0)
        cint->m_flags |= 0x80;
    Type_t const* tInt = gTypeInt;
    s_tree* n = (s_tree*)TREE_HEAP().AllocEven(0x18);
    n->m_flags = 2;
    n->m_op = 0xfe;
    n->m_left = cint;
    n->m_right = a1;
    n->m_type = tInt;
    s_tree* arg = (s_tree*)TREE_HEAP().AllocEven(0x18);
    arg->m_flags = 2;
    arg->m_op = 0xf9;
    arg->m_left = n;
    arg->m_type = n->m_type;
    arg->m_right = 0;
    arg->m_last = arg;
    if (args == 0) {
        call->m_right = arg;
        return;
    }
    arg->m_last = args->m_last;
    args->m_last->m_right = arg;
    args->m_last = arg;
}

// @ 0x10a29440
Symbol_t* WorkListUnknownFunction::GetSymbol()
{
    return gUnknownFunctionSym;
}

// @ 0x10a29450
// regs: this eax
int Symbol_t::GetIntrinsicFlags() const
{
    AttrNode* a = m_attrs;
    while (a && a->m_kind != 9)
        a = a->m_next;
    return a->m_flags;
}

// @ 0x10a29470
// regs: this eax
symIntrin_t const& Symbol_t::GetIntrinsicInfo() const
{
    AttrNode* a = m_attrs;
    while (a && a->m_kind != 9)
        a = a->m_next;
    return *(symIntrin_t const*)&a->m_number;
}

// @ 0x10a29490
// regs: this eax
bool s_tree::TypeIsBased() const
{
    unsigned short b = m_type->m_quals & 0x18;
    return b == 0x18 || b == 8;
}

// @ 0x10a294b0
// regs: this eax
bool Type_t::isGenericOrUDT() const
{
    return (m_code & 0x400) || (m_code & 0x200);
}

// @ 0x10a294d0
// regs: this eax
bool Type_t::isSize_t() const
{
    if (m_code == 0x4013) {
        for (Symbol_t* s = m_chain; s; s = (Symbol_t*)s->m_type->m_chain) {
            if (s->m_id == gIdSize_t)
                return true;
        }
    }
    return false;
}

// @ 0x10a29500
// regs: this eax
int Symbol_t::GetIntrinsicNumber() const
{
    AttrNode* a = m_attrs;
    while (a && a->m_kind != 9)
        a = a->m_next;
    return a->m_number;
}

// @ 0x10a29520
// regs: this eax
void Symbol_t::pushRefdSym(WorkListItem* item, sk_t)
{
    struct RefNode { WorkListItem* m_item; RefNode* m_next; };
    RefNode** head = (RefNode**)&m_refs->m_head;
    RefNode* n = (RefNode*)HeapManager::ActiveHeaps[LIFE_0].AllocEven(8);
    n->m_item = item;
    n->m_next = *head;
    *head = n;
}
