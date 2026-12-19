// stmt.obj of c1.dll (0x10a31ba0 to 0x10a32940, 3,368 bytes): statement-level actions of the grammar that need the label
// stacks: return, do, switch/case and the structured-exception statements (__try, __except, __finally, __leave).
// Labels live on stacks of s_stack (Start/Continue/Break/Case/Default/Leave); the case list hangs off Case's label slot.
// Status: src/c1/stmt.md.
#define C1_FILE "stmt.c"
#include "c1.h"
#include <new>

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class TextBuffer;
enum e_token_t { };
enum OPTYPE { };
enum PRAGMA_TYPE { };
enum NA_TYPE { };
enum WarningNumber { WARNING_MAX = 0x7fffffff };
#define ERR(n) ((ErrorNumber)(n))
#define WARN(n) ((WarningNumber)(n))

class Type_t {
public:
    unsigned short m_code;                           // +0x00 bit 6 (0x40): void; 0x210: arithmetic; 0x200 struct, ...
    unsigned short m_quals;                          // +0x02 bits 3..4: far/based
    Type_t const* m_next;                            // +0x04
    Symbol_t* m_tag;                                 // +0x08
    unsigned long getSizeofBasicType() const;                                               // 0x10a43430
};
class Symbol_t {                                     // only the fields stmt.obj reads
public:
    unsigned char m_kind : 5;                        // +0x00
    unsigned char m_bits0 : 3;
    unsigned char m_flags1;                          // +0x01 bit 0: the label is used; bit 7: in a PCH
    unsigned char m_pad2[2];
    unsigned char m_flags4;                          // +0x04 bit 0: a function with a __try
    unsigned char m_pad5[3];
    struct Id_t* m_id;                               // +0x08
    unsigned char m_pad0c[0x0c];
    Type_t const* m_type;                            // +0x18
    unsigned long m_ordinal;                         // +0x1c bits 0..23
    unsigned long m_flags20;                         // +0x20 bits 0..2 storage class (4: auto), bit 14 (0x4000): __fastcall-ish
    unsigned long m_valueLo;                         // +0x24
    unsigned long m_valueHi;                         // +0x28 (a label: byte +0x28 = block scope)
    unsigned char m_pad2c;                           // +0x2c bit 1: has a naked/noreturn attribute
    unsigned char m_pad2d[3];
    struct Dict* m_members;                          // +0x30
    bool IsRealMain() const;                                                                // 0x10a28320
    void IncrementRefCount();                                                               // 0x10a352d0
};
struct s_tree {                                      // an expression node, 0x18 bytes
    unsigned short m_op;                             // +0x00
    unsigned char m_pad2[4];
    unsigned char m_flags;                           // +0x06 low 3 bits: node kind (1 unary, 2 binary, 3 constant, 4 symbol)
    unsigned char m_pad7;
    Type_t const* m_type;                            // +0x08
    unsigned long m_x0c;                             // +0x0c
    union {
        struct { unsigned long m_lo; unsigned long m_hi; } m_val;     // +0x10 a constant
        s_tree* m_operand;                           // +0x10
        Symbol_t* m_sym;                             // +0x10
    };
};
struct s_stack {                                     // label stacks
    s_stack* m_prev;                                 // +0x00
    s_tree* m_label;                                 // +0x04 (the Case stack: the head of the case list)
};
struct CaseNode {                                    // one case value, 0x18 bytes from heap 4 (0x10ab8990), kept sorted
    CaseNode* m_next;                                // +0x00
    unsigned long m_ordinal;                         // +0x04 the case label's symbol ordinal
    __int64 m_value;                                 // +0x08
    s_tree* m_label;                                 // +0x10 Cons_case
    unsigned long m_pad;
};
class CurrentTreeWalker {                            // 0x10abc5e0
public:
    s_tree* m_tree;                                  // +0x00
    int m_x4;
    unsigned char m_f8;                              // +0x08
};
struct Dict {                                        // the enumerators of an enum tag symbol (s_dict_t)
    unsigned char m_x0[0x0c];
    unsigned short m_nBuckets;                       // +0x0c
    unsigned char m_pad[2];
    Assoc_t** m_buckets;                             // +0x10
};
struct PchS_s {                                      // 0x10a8a4f0
    unsigned char m_x[0x94];
};
struct PchC_s {                                      // 0x10a8b2e8
    unsigned char m_x[8];
};
class Buffer {
public:
    int Append(unsigned char*, long, unsigned char**);                                      // 0x10a0e260
};
class TextBuffer : public Buffer {
public:
    TextBuffer(lifetime_e, long);                                                           // 0x10a0e700
};

extern Type_t const* DefaultIntType;                                                       // 0x10a8a584
extern Type_t const* g_pReturnType;                                                        // 0x10a8a55c current function's return type
extern Symbol_t* g_idMain;                                                                 // 0x10a8ae6c
extern Symbol_t* g_idWMain;                                                                // 0x10a8ae78
extern bool g_fCxxComments;                                                                // 0x10a8b2ec
extern bool g_fFlagB2F0;                                                                   // 0x10a8b2f0
extern unsigned int LexState2;                                                             // 0x10a8af90
extern lifetime_e currentTreeLife;                                                         // 0x10a8a300
extern bool PchFileCreated;                                                                // 0x10a8bcbb
extern bool PchMustCreate;                                                                 // 0x10a8bccc
extern bool fVoidMainChanged;                                                              // 0x10a8bcd1
extern int iTryBlockLevel;                                                                 // 0x10a8bd2c
extern int iExceptBlockLevel;                                                              // 0x10a8bd30
extern int iFinallyBlockLevel;                                                             // 0x10a8bd34
extern unsigned char BlockScope;                                                           // 0x10aa54e2
extern int Stack_depth;                                                                    // 0x10ab5e74
extern s_tree* Exit_label;                                                                 // 0x10ab5ef4
extern s_tree* Cons_case;                                                                  // 0x10ab5f00
extern Symbol_t* SwitchLabel;                                                              // 0x10ab5f1c
extern Symbol_t* Current_function;                                                         // 0x10ab5f40
extern s_stack* Start;                                                                     // 0x10ab5f48
extern s_stack* Leave;                                                                     // 0x10ab5f4c
extern s_stack* Default;                                                                   // 0x10ab5f50
extern s_stack* Continue;                                                                  // 0x10ab5f54
extern s_stack* Case;                                                                      // 0x10ab5f58
extern s_stack* Break;                                                                     // 0x10ab5f5c
extern CurrentTreeWalker currentTreeWalker;                                                // 0x10abc5e0

void __cdecl error(ErrorNumber, ...);
bool __cdecl warning(int, WarningNumber, ...);                                             // 0x10a50aa0
__int64 __fastcall cast_const(e_token_t, __int64, Type_t const*, Type_t const*);           // 0x10a5aef0
s_tree* __fastcall skip_cast(s_tree*);                                                     // 0x10a30940
s_tree* __fastcall MakeMyLabel(NA_TYPE);                                                   // 0x10a29aa0
void __fastcall EHMarkLabels();                                                            // 0x10a29b90
s_tree* __fastcall ConvertToBased(Type_t const*, s_tree*);                                 // 0x10a21640
void __fastcall ttoil(s_tree*);                                                            // 0x10a3a250
void __fastcall ttoil_direct(s_tree*);                                                     // 0x10a3a2a0
void __fastcall ttoil_specific(OPTYPE, s_tree*);                                           // 0x10a3a2d0
void __fastcall ttoil_1(s_tree*);                                                          // 0x10a3a570
void __fastcall op_toil(OPTYPE, s_tree*);                                                  // 0x10a3b090
void __fastcall LabelToil(s_tree*);                                                        // 0x10a3b8b0
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
s_tree* __fastcall PerformIntegralPromotion(s_tree*);                                      // 0x10a3ebc0
s_tree* __fastcall PerformIntegralPromotionForEnumInSwitch(s_tree*);                       // 0x10a3ebf0
void __fastcall SetValueSizeFromType(s_tree*, Type_t const*);                              // 0x10a3f500
bool __fastcall tytr_type(e_token_t, Type_t const*, s_tree*, bool*);                       // 0x10a41d10
bool __fastcall TypesAreEqualFullCheck(Type_t const* const, Type_t const* const);          // 0x10a44220

// stmt.obj
void __fastcall CheckForTakingAddressOfLocalVariable(s_tree*);
void __fastcall ReturnStmt(s_tree*, int);
void __fastcall push_labs(s_stack**, NA_TYPE);
void __fastcall do_stmt();
void __fastcall switch_stmt(s_tree*);
void __fastcall end_switch();
Symbol_t* __fastcall FindUniqueEnumerator(Symbol_t*, __int64);
void __fastcall DuplicateCaseValueError(s_tree*, Type_t const*);
void __fastcall case_statement(s_tree*);
void __fastcall EHleave_stmt();
void __fastcall EHexcept(s_tree*);
void __fastcall EHfinally();
void __fastcall SEHEnterTryBlock();
void __fastcall SEHLeaveTryBlock();
void __fastcall EHLeaveExceptBlock();
void __fastcall EHLeaveFinallyBlock();

// op_toil / ttoil_1 with the tree walker pointed at `walker` and its flag cleared (the original's save/restore)
struct WalkerScope {
    s_tree* m_saved;
    unsigned char m_savedFlag;
    WalkerScope(s_tree* walker)
    {
        m_saved = currentTreeWalker.m_tree;
        m_savedFlag = currentTreeWalker.m_f8;
        currentTreeWalker.m_tree = walker;
        currentTreeWalker.m_f8 = 0;
    }
    ~WalkerScope()
    {
        currentTreeWalker.m_tree = m_saved;
        currentTreeWalker.m_f8 = m_savedFlag;
    }
};

static __forceinline s_stack* PushLabel(s_stack** stack, NA_TYPE kind)
{
    s_stack* e = (s_stack*)new (LIFE_4) char[sizeof(s_stack)];
    e->m_prev = *stack;
    *stack = e;
    s_tree* label = MakeMyLabel(kind);
    Stack_depth++;
    e->m_label = label;
    return e;
}

// @ 0x10a31ba0
void __fastcall CheckForTakingAddressOfLocalVariable(s_tree* t)
{
    s_tree* e = skip_cast(t);
    if (e && (e->m_flags & 7) == 4 && e->m_sym && (e->m_sym->m_flags20 & 7) == 4)
        warning(1, WARN(0xac));
}

// @ 0x10a31be0
// regs: value eax
void __fastcall ReturnStmt(s_tree* value, int)
{
    if (g_pReturnType == 0)
        return;
    if (Current_function->m_flags20 & 0x4000) {
        error(ERR(0x9ba), 0x4c, 0x33);
        return;
    }
    if (Current_function->m_pad2c & 2)
        warning(3, WARN(0x285));
    Symbol_t* fn = Current_function;
    bool retVoid = (g_pReturnType->m_code >> 6) & 1;
    if (value == 0) {
        if (!retVoid && !(fn->m_flags20 & 0x4000) && !fn->IsRealMain()) {
            warning(1, WARN(0x21), fn);
        } else {
            goto leave;
        }
    } else {
        Symbol_t* fnType = (Symbol_t*)fn->m_id;
        if ((((unsigned long)((int*)fnType)[2] & 0x20000000) && (Symbol_t*)fnType == g_idMain) ||
            (Symbol_t*)fnType == g_idWMain) {
            if (fVoidMainChanged && !((value->m_type->m_code >> 6) & 1))
                warning(1, WARN(0x62), fn);
        }
        Type_t const* rt = g_pReturnType;
        if (retVoid) {
            warning(1, WARN(0x62), fn);
            ttoil(value);
            goto leave;
        }
        if (!fn->IsRealMain() || (fVoidMainChanged && ((value->m_type->m_code >> 6) & 1)))
            tytr_type((e_token_t)0, rt, value, 0);
        CheckForTakingAddressOfLocalVariable(value);
        if ((g_pReturnType->m_quals & 0x18) == 0x18 || (g_pReturnType->m_quals & 0x18) == 8)
            value = ConvertToBased(rt, value);
        op_pragma((PRAGMA_TYPE)1);
        if (((value->m_type->m_code >> 6) & 1) && ((g_pReturnType->m_code >> 6) & 1)) {
            ttoil(value);
        } else {
            ttoil_direct(value);
            value->m_type = rt;
            ttoil_specific((OPTYPE)0x41, value);
        }
    }
    LexState2 |= 0x80;
leave:
    {
        WalkerScope w(Exit_label);
        op_toil((OPTYPE)0x3a, 0);
    }
}

// @ 0x10a31dc0
// regs: stack edi, kind [esp+4]
void __fastcall push_labs(s_stack** stack, NA_TYPE kind)
{
    PushLabel(stack, kind);
}

// @ 0x10a31df0
void __fastcall do_stmt()
{
    PushLabel(&Start, (NA_TYPE)5);
    PushLabel(&Continue, (NA_TYPE)7);
    PushLabel(&Break, (NA_TYPE)6);
    LabelToil(Start->m_label);
}

// @ 0x10a31e90
// regs: value [esp+4]
void __fastcall switch_stmt(s_tree* value)
{
    PushLabel(&Start, (NA_TYPE)0x11);
    PushLabel(&Break, (NA_TYPE)0x12);
    PushLabel(&Case, (NA_TYPE)0x13);
    Case->m_label = 0;                               // the case list starts empty
    PushLabel(&Default, (NA_TYPE)0x14);
    Default->m_label = 0;
    if (value == 0) {
        Start->m_label->m_type = DefaultIntType;
        return;
    }
    if ((value->m_flags & 7) == 1) {
        if (value->m_op == 0x11)
            warning(1, WARN(0x90), 0x11);
    } else if ((value->m_flags & 7) == 2) {
        short op = (short)value->m_op;
        switch (op) {
        case 0xd:
        case 0x19:
        case 0xdf:
            warning(1, WARN(0x91), op, op == 0xd ? 0xc : (op != 0x19 ? 0x12 : 0x18));
            break;
        case 0xe0:
        case 0xe1:
        case 0xe2:
        case 0xe3:
        case 0xe4:
            warning(1, WARN(0x90), op);
            break;
        }
    }
    Type_t const* t;
    if ((value->m_type->m_code & 0x210) == 0) {
        error(ERR(0x802));
        t = DefaultIntType;
    } else {
        if (!((value->m_type->m_code >> 9) & 1))
            value = PerformIntegralPromotion(value);
        else
            value = PerformIntegralPromotionForEnumInSwitch(value);
        t = value->m_type;
    }
    Start->m_label->m_type = t;
    Type_t const* vt = value->m_type;
    s_tree* sw = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
    sw->m_flags = 1;
    sw->m_op = 0xff;
    sw->m_operand = value;
    sw->m_type = vt;
    SetValueSizeFromType(sw, vt);
    SwitchLabel = Start->m_label->m_sym;
    op_pragma((PRAGMA_TYPE)(int)Start);
    {
        WalkerScope w(sw);
        ttoil_1(sw);
    }
}

// @ 0x10a321a0
void __fastcall end_switch()
{
    s_tree* label = Start->m_label;
    Type_t const* type = label->m_type;
    s_tree* cases = Case->m_label;
    s_tree* sw = (s_tree*)HeapManager::ActiveHeaps[currentTreeLife].AllocEven(0x18);
    sw->m_type = type;
    sw->m_flags = 2;
    sw->m_op = 0x3a;
    sw->m_operand = label;
    sw->m_x0c = 0;
    ((s_tree**)sw)[5] = cases;                       // +0x14: the case list
    sw->m_type = Start->m_label->m_type;
    Symbol_t* ls = Start->m_label->m_sym;
    ls->m_flags1 |= 1;
    if (PchMustCreate && !PchFileCreated)
        ls->m_flags1 |= 0x80;
    *(unsigned char*)&Start->m_label->m_sym->m_valueHi = BlockScope;
    if (Default->m_label == 0)
        SwitchLabel = Break->m_label->m_sym;
    else
        SwitchLabel = Default->m_label->m_sym;
    {
        WalkerScope w(sw);
        ttoil_1(sw);
    }
    LabelToil(0);
}

// @ 0x10a322a0
// regs: tag eax, value [esp+4]
Symbol_t* __fastcall FindUniqueEnumerator(Symbol_t* tag, __int64 value)
{
    Assoc_t* a = 0;
    int n = 0;
    Symbol_t* found = 0;
    unsigned int i = 0;
    for (;;) {
        Symbol_t* sym;
        do {
            if (a == 0) {
                do {
                    if (tag->m_members->m_nBuckets <= i)
                        return found;
                    a = tag->m_members->m_buckets[i++];
                } while (a == 0);
            }
            sym = (Symbol_t*)a->value;
            a = a->next;
        } while ((__int64)(((unsigned __int64)sym->m_valueHi << 32) | sym->m_valueLo) != value);
        n++;
        found = sym;
        if (n >= 2)
            return 0;
    }
}

// @ 0x10a32310
// regs: caseTree eax, type [esp+4]
void __fastcall DuplicateCaseValueError(s_tree* c, Type_t const* switchType)
{
    __int64 value = *(__int64*)&c->m_val;
    TextBuffer* buf = (TextBuffer*)HeapManager::ActiveHeaps[2].AllocEven(0x24);
    if (buf)
        new (buf) TextBuffer(LIFE_0, 0x1000);
    Type_t const* ct = c->m_type;
    Symbol_t* en;
    if (!((ct->m_code >> 9) & 1) ||
        (switchType != ct && !TypesAreEqualFullCheck(switchType, ct)) ||
        (en = FindUniqueEnumerator((Symbol_t*)switchType, value)) == 0) {
        if ((ct->m_code & 0x1fff) != 0x11) {
            error(ERR(0x894), (ct->m_code & 0x4000) ? 0x75 : 0x65, (int)value, (int)(value >> 32));
            return;
        }
        error(ERR(0x894), 99, (int)(char)value);
        return;
    }
    unsigned char* name = *(unsigned char**)(*(int*)((char*)en + 8) + 4);
    unsigned char* p = name;
    while (*p++ != 0) {}
    if (buf->Append(name, (long)(p - name - 1), 0) != 0) {
        error(ERR(0x894), 0x53, en);
        return;
    }
    fatal(FATAL_NOMEM);
}

// @ 0x10a32430
// regs: tree [esp+4]
void __fastcall case_statement(s_tree* t)
{
    if ((t->m_flags & 7) != 3) {
        error(ERR(0x803));
        return;
    }
    Type_t const* ct = t->m_type;
    if (!(ct->m_code & 0x210) &&
        (!g_fCxxComments || !(ct->m_code & 0x100) ||
         ((ct->m_code & 0x10f) != 0x106 && (ct->m_code & 0x10f) != 0x102))) {
        error(ERR(0x804), ct);
        return;
    }
    Type_t const* st = Start->m_label->m_type;
    __int64 v = *(__int64*)&t->m_val;
    unsigned __int64 mag = v < 0 ? (unsigned __int64)-v : (unsigned __int64)v;
    unsigned __int64 limit = ~((unsigned __int64)-1 << (st->getSizeofBasicType() * 8 - 1)) * 2 |
                             ~((unsigned __int64)-1 << (st->getSizeofBasicType() * 8 - 1)) >> 63 | 1;
    if (mag > limit)
        warning(1, WARN(0xb2), (int)v, (int)(v >> 32));
    __int64 cv = cast_const((e_token_t)0x3b, v, st, st);
    CaseNode* n = (CaseNode*)HeapManager::ActiveHeaps[4].AllocEven(0x18);
    n->m_value = cv;
    if (Cons_case == 0) {
        Cons_case = MakeMyLabel((NA_TYPE)0x13);
        LabelToil(Cons_case);
    }
    n->m_ordinal = Cons_case->m_sym->m_ordinal & 0xffffff;
    Cons_case->m_sym->IncrementRefCount();
    n->m_label = Cons_case;
    // insert into the sorted list (unsigned order for unsigned/char switch types)
    unsigned short code = st->m_code;
    bool useUnsigned = (code & 0x4000) ||
                       (!g_fCxxComments && (code & 0x1fff) == 0x11 && !(code & 0x2000) && g_fFlagB2F0);
    CaseNode* prev = 0;
    CaseNode* cur = (CaseNode*)Case->m_label;
    while (cur) {
        bool less;
        bool equal = cur->m_value == cv;
        if (useUnsigned)
            less = (unsigned __int64)cv < (unsigned __int64)cur->m_value;
        else
            less = cv < cur->m_value;
        if (equal) {
            DuplicateCaseValueError((s_tree*)prev, st);
            return;
        }
        if (less)
            break;
        prev = cur;
        cur = cur->m_next;
    }
    n->m_next = cur;
    if (prev)
        prev->m_next = n;
    else
        Case->m_label = (s_tree*)n;
}

// @ 0x10a32690
void __fastcall EHleave_stmt()
{
    if (Leave == 0) {
        error(ERR(0xa8f));
        return;
    }
    WalkerScope w(Leave->m_label);
    op_toil((OPTYPE)0x3a, Leave->m_label);
}

// @ 0x10a326e0
// regs: tree esi
void __fastcall EHexcept(s_tree* filter)
{
    if (iFinallyBlockLevel > 0) {
        error(ERR(0xa8e));
        iExceptBlockLevel++;
        return;
    }
    if (filter != 0) {
        if ((filter->m_type->m_code & 0x210) == 0)
            error(ERR(0x888), filter->m_type);
        op_pragma((PRAGMA_TYPE)1);
        unsigned char saved = currentTreeWalker.m_f8;
        currentTreeWalker.m_f8 = 0;
        ttoil_1(filter);
        currentTreeWalker.m_f8 = 0;
        op_toil((OPTYPE)0x8d, 0);
        currentTreeWalker.m_f8 = saved;
    }
    iExceptBlockLevel++;
}

// @ 0x10a32780
void __fastcall EHfinally()
{
    WalkerScope w(0);
    op_toil((OPTYPE)0x8e, 0);
    iFinallyBlockLevel++;
}

// @ 0x10a327c0
void __fastcall SEHEnterTryBlock()
{
    if (Current_function->m_flags20 & 0x4000)
        error(ERR(0x9ba), 0x4c, 0x4b);
    Current_function->m_flags4 |= 1;
    {
        WalkerScope w(0);
        iTryBlockLevel++;
        op_toil((OPTYPE)0x8f, 0);
    }
    PushLabel(&Leave, (NA_TYPE)0x1a);
}

// @ 0x10a32860
void __fastcall SEHLeaveTryBlock()
{
    EHMarkLabels();
    iTryBlockLevel--;
    LabelToil(Leave->m_label);
    Stack_depth--;
    Leave = Leave->m_prev;
    if (Stack_depth == 0)
        HeapManager::ActiveHeaps[4].Reset();
}

// @ 0x10a328a0
void __fastcall EHLeaveExceptBlock()
{
    EHMarkLabels();
    WalkerScope w(0);
    iExceptBlockLevel--;
    op_toil((OPTYPE)0x90, 0);
}

// @ 0x10a328f0
void __fastcall EHLeaveFinallyBlock()
{
    EHMarkLabels();
    WalkerScope w(0);
    iFinallyBlockLevel--;
    op_toil((OPTYPE)0x90, 0);
}
